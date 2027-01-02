#!/usr/bin/env python3
r"""openpacks - a person's own Equator and Equator2 packs, whose samples lie open beside the originals, made into zips
that AFTERGLOW and ATELIER read (tools/openpacks/README.md).
SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

  python3 openpacks.py PACKS OUT [--loops loops.json] [--loose "FOLDER=Name"] [--only NAME ...] [--ffmpeg PATH] [--jobs 4]
  python3 openpacks.py PACKS --check            what is there: nothing is written

PACKS holds a folder a pack: its .manifest (in it, or one folder further in), its presets, and its sample sets, each a folder with an .sfz, the .wav files
that names, and the original key map (.roliinstrument), of which only the first 40 bytes are read: they say the set's id,
by which presets ask for it. A pack's wavetables, where they lie open, are a folder of .wav files and an index.csv that
gives each its id. No locked file is opened.

--loose names a folder without a manifest, in PACKS or anywhere: a synthesizer's factory library. Its presets make a pack
of that name (those no pack has already), and its sets and wavetables are there for every pack that asks for them.

OUT gets the zips. Packs of Equator presets alone get a zip each, with every set their presets ask for. Packs of Equator2
presets share sets (a piano of one is played by a dozen others), so all of them go into one zip and each set lies in it
once. In a zip: the pack's manifest (its 5D presets), the presets, NOISE's colours, the pictures, each set's .sfz and its
samples as FLAC (the same sound to the last bit, about a third of the size: every file is checked against its MD5), and
glowsets.txt, a line a set: its id and where its .sfz lies. The wavetables its presets play go in the same way, and into
glowtables.txt.

A set goes in only when all its files hold sound, a wavetable the same. A file whose bytes are spread evenly is no sound, whatever its header
says: played, it is noise at full level. Such a set is left out and named.

Nothing here plays anything. What it writes is audio of a person's own packs: it stays on their own machines and never
goes into a repository, a build or a release."""
import argparse, collections, concurrent.futures, csv, hashlib, json, os, re, shutil, struct, subprocess, zipfile
from xml.sax.saxutils import quoteattr, unescape
import numpy as np

HEAD = 32768                                      # bytes looked at, twice a file, to tell sound from scrambled data
EVEN = 4.5                                        # chi-square a degree of freedom of the bytes: scrambled 1..4, sound over 5
CYCLE = 2048                                      # samples of one wave of a wavetable
NEXT = .2                                         # how a frame goes with the next one: scrambled 0; a sound so loud that its bytes are even, near 1

# ---------------------------------------------------------------- what is there ----------------------------------
def slashes(p): return p.replace(os.sep, '/')
def flat(s): return re.sub(r'[^a-z0-9]', '', re.sub(r'\s+sfz$', '', s.lower()))      # a name, spelling aside

def parse_sfz(text):
    """a converted .sfz's zones: [{opcode: value}] (one <region> a zone, no groups: what the converter writes)"""
    out = []
    for part in re.sub(r'//[^\n]*', ' ', text).split('<region>')[1:]:
        t = re.split(r'(?:^|\s)([a-z_0-9]+)=', part)
        out.append({k: v.strip() for k, v in zip(t[1::2], t[2::2])})
    return [r for r in out if r.get('sample')]

def wav_head(path):
    """{ch, rate, frames, at} of a 16-bit PCM .wav, or None"""
    with open(path, 'rb') as f:
        b = f.read(4096); size = os.fstat(f.fileno()).st_size
    if b[:4] != b'RIFF' or b[8:12] != b'WAVE': return None
    o, fmt = 12, None
    while o + 8 <= len(b):
        k, n = b[o:o + 4], struct.unpack('<I', b[o + 4:o + 8])[0]
        if k == b'fmt ': fmt = struct.unpack('<HHIIHH', b[o + 8:o + 24])
        elif k == b'data':
            if not fmt or fmt[0] != 1 or fmt[5] != 16 or fmt[1] not in (1, 2): return None
            return dict(ch=fmt[1], rate=fmt[2], frames=min(n, size - o - 8) // (2 * fmt[1]), at=o + 8)
        o += 8 + n + (n & 1)
    return None

def evenness(path, h):
    """how evenly the bytes of a sample are spread: about 1 for scrambled data, far more for sound (None: too short, or
    even but a wave all the same: a loud ramp takes every value as often as any other)"""
    size, low = h['frames'] * h['ch'] * 2, None
    with open(path, 'rb') as f:
        for at in {0, size // 2}:
            f.seek(h['at'] + at); b = f.read(min(HEAD, size - at)); n = len(b)
            if n < 2560: continue
            e = n / 256; v = float(((np.bincount(np.frombuffer(b, 'u1'), minlength=256) - e) ** 2).sum() / e / 255)
            x = np.frombuffer(b[:n - n % (2 * h['ch'])], '<i2').reshape(-1, h['ch']).astype(float); a, c = x[:-1] - x.mean(0), x[1:] - x.mean(0)
            if v < EVEN and (a * c).sum() > NEXT * np.sqrt((a * a).sum() * (c * c).sum()): continue
            low = v if low is None else min(low, v)
    return low

def set_id(path):
    """the id a key map carries after its 8-byte head: 32 hex digits"""
    try:
        with open(path, 'rb') as f: m = re.match(rb'ROLI.{4}([0-9a-f]{32})\0', f.read(48), re.S)
    except OSError: return None
    return m[1].decode() if m else None

def manifests(d): return [f for f in sorted(os.listdir(d)) if f.lower().endswith('.manifest')] if os.path.isdir(d) else []

def roots(root):
    """the packs' folders: {name: where its manifest lies}, which is in it or one folder further in. One without is no pack."""
    out = {}
    for x in sorted(os.listdir(root)):
        d = os.path.join(root, x)
        if not os.path.isdir(d): continue
        for q in [d] + [os.path.join(d, y) for y in sorted(os.listdir(d))]:
            if manifests(q): out[x] = q; break
    return out

def tops(root, loose):
    """where sounds may lie: [(pack, folder)], the packs first (what lies in two places is taken from the first)"""
    return [(x, os.path.join(root, x)) for x in sorted(roots(root))] + [(n, os.path.join(root, f)) for f, n in loose]

def find_sets(root, loose=()):
    """every sample set of a pack: {pack, name, dir, sfz, id, zones, wavs {name: header}, bad: why it is left out, or None}"""
    out = []
    for pack, top, d, ds, fs in ((k, t, *w) for k, t in tops(root, loose) for w in os.walk(t)):
        ds.sort()
        for f in sorted(fs):
            if not f.lower().endswith('.sfz'): continue
            p = os.path.join(d, f); rel = pack + '/' + slashes(os.path.relpath(d, top))
            zones = parse_sfz(open(p, encoding='utf-8', errors='replace').read())
            s = dict(pack=pack, name=f[:-4], dir=rel, sfz=p, id=set_id(p[:-4] + '.roliinstrument'), zones=zones, wavs={}, bad=None)
            for w in sorted({z['sample'] for z in zones}):
                q = os.path.join(d, w.replace('\\', os.sep))
                h = wav_head(q) if os.path.exists(q) else None
                if not h: s['bad'] = 'a sample is missing or no 16-bit .wav'; break
                s['wavs'][w] = h
            if not zones: s['bad'] = 'no zones'
            out.append(s)
    return out

def find_tables(root, loose=()):
    """every wavetable that lies open: {id: {id, pack, name, path, head, bad: why it is left out, or None}}, by the lists
    that say each one's wave file and id: an index.csv beside the files (wav, id), or one list over many folders
    (...index.csv: wav_file, uuid, and in relative_path the original it was made from, which it lies beside)"""
    out = {}
    for pack, top in tops(root, loose):
        for d, ds, fs in os.walk(top):
            ds.sort()
            for f in (f for f in sorted(fs) if f.lower().endswith('index.csv')):
                with open(os.path.join(d, f), encoding='utf-8-sig', errors='replace', newline='') as g: rows = list(csv.DictReader(g))
                for r in rows:
                    i, w = re.sub('[^0-9a-f]', '', (r.get('id') or r.get('uuid') or '').lower()), r.get('wav') or r.get('wav_file') or ''
                    if len(i) != 32 or not w or i in out and not out[i]['bad']: continue
                    p = os.path.join(d, *(r.get('relative_path') or '').replace('\\', '/').split('/')[:-1], os.path.basename(w.replace('\\', '/')))
                    h = wav_head(p) if os.path.exists(p) else None; bad = None
                    if not h: bad = 'missing, or no 16-bit .wav'
                    elif h['ch'] != 1 or not h['frames'] or h['frames'] % CYCLE: bad = 'not whole waves of %d samples' % CYCLE
                    else:
                        v = evenness(p, h)
                        if v is not None and v < EVEN: bad = 'scrambled data, not sound'
                    if i not in out or not bad: out[i] = dict(id=i, pack=pack, name=os.path.basename(p)[:-4], path=p, head=h, bad=bad)
    return out

def test_sound(sets, jobs):
    """a set of which any file is not sound is left out"""
    todo = [(s, w) for s in sets if not s['bad'] for w in s['wavs']]
    with concurrent.futures.ThreadPoolExecutor(jobs) as ex:
        for (s, w), v in zip(todo, ex.map(lambda t: evenness(os.path.join(os.path.dirname(t[0]['sfz']), t[1]), t[0]['wavs'][t[1]]), todo)):
            s['wavs'][w]['even'] = v
            if v is not None and v < EVEN: s['scrambled'] = s.get('scrambled', 0) + 1
    for s in sets:
        if s.get('scrambled'): s['bad'] = 'scrambled data, not sound (%d of %d files)' % (s['scrambled'], len(s['wavs']))

def asks(text):
    """the sample sets a preset plays: (its version, [(id, name)])"""
    head = re.search(r'<EQUATOR_PRESET[^>]*?\sversion="([^"]*)"', text); ver = head[1] if head else '1'
    P = dict(re.findall(r'<PARAM\s+id="([^"]*)"\s+value="([^"]*)"', text)); out = []
    num = lambda k: float(P.get(k) or 0)
    if ver.startswith('2'):
        block = re.search(r'<SAMPLER>(.*?)</SAMPLER>', text, re.S)
        for n, tag in re.findall(r'<MODULE(\d+)>\s*<INSTRUMENT([^>]*)>', block[1] if block else ''):
            k = int(n) + 1                        # (MODULEn belongs to source n + 1, which samples as type 1, in grains as 3)
            if num('Source %d Enabled' % k) > 0 and int(num('Source %d Type' % k)) in (1, 3): out.append(tag)
    else:
        for n in (0, 1):
            m = re.search(r'<Module_%d>[\s\S]*?<Instrument([^>]*)>' % n, text) if num('Sampler %dEnabled' % (n + 1)) > .5 else None
            if m: out.append(m[1])
    got = []
    for tag in out:
        i = re.search(r'\buuid="([^"]*)"', tag, re.I); n = re.search(r'\bname="([^"]*)"', tag, re.I)
        got.append((re.sub(r'[^0-9a-f]', '', i[1].lower()) if i else '', unescape(n[1], {'&quot;': '"', '&apos;': "'"}) if n else ''))
    return ver, got

PLAIN = ('sine', 'sawtooth', 'square', 'triangle', 'pulse')
def spelled(name):
    """the id that a wave known by its name alone goes by in our zips: its first 16 letters and digits as hex"""
    return ''.join('%02x' % ord(c) for c in re.sub('[^0-9a-z]', '', name.lower())[:16]).ljust(32, '0')

def waves(text):
    """the wavetables an Equator2 preset plays, by their ids (a slot may name a plain shape in place of one: that is the
    engine's own; or another wave the synth has by itself: `spelled`)"""
    P = dict(re.findall(r'<PARAM\s+id="([^"]*)"\s+value="([^"]*)"', text)); block = re.search(r'<WAVETABLE>(.*?)</WAVETABLE>', text, re.S | re.I); out = []
    num = lambda k: float(P.get(k) or 0)
    for n, i in re.findall(r'<SLOT(\d+)\s[^>]*?\bid="([^"]*)"', block[1] if block else '', re.I):
        if not i or i.lower() in PLAIN: continue
        i = i.lower().replace('-', '') if re.fullmatch('[0-9a-fA-F-]{32,36}', i) else spelled(unescape(i)); k = int(n) + 1      # (SLOTn belongs to source n + 1, which plays a table as type 0)
        if re.fullmatch('[0-9a-f]{32}', i) and num('Source %d Enabled' % k) > 0 and int(num('Source %d Type' % k)) == 0 and i not in out: out.append(i)
    return out

def old_waves(text):
    """the waves of the synth's own that an Equator (1) preset plays, by name: it calls them by number, the plain five first, and then
    those that Equator2 calls digital_1 and on (apple/Core/tropic/tropic.cpp, plainId)"""
    head = re.search(r'<EQUATOR_PRESET[^>]*?\sversion="([^"]*)"', text); P = dict(re.findall(r'<PARAM\s+id="([^"]*)"\s+value="([^"]*)"', text)); out = []
    if head and head[1].startswith('2'): return out
    for k in (1, 2, 3):
        n = P.get('OSC %dWaveform' % k, '')
        if float(P.get('OSC %dEnabled' % k) or 0) > 0 and re.fullmatch('[0-9]{1,2}', n) and int(n) >= len(PLAIN):
            w = 'digital_%d' % (int(n) + 1 - len(PLAIN))
            if w not in out: out.append(w)
    return out

def attrs(tag): return {k: unescape(v, {'&quot;': '"', '&apos;': "'"}) for k, v in re.findall(r'\b([A-Za-z0-9_]+)="([^"]*)"', tag)}

def find_packs(root, loose):
    """every pack with Equator presets: {name, dir, presets [{name, engine, path, colours, uuid, ver, asks}], head, art}"""
    out = []
    for pack, d in roots(root).items():
        mans = manifests(d); seen = set()
        t = open(os.path.join(d, mans[0]), encoding='utf-8-sig', errors='replace').read(); P = []
        for tag in re.findall(r'<Preset\b[^>]*>', t):
            a = attrs(tag); path = a.get('path', '').replace('\\', '/')
            # (each is there for a 5D player and, under Standard or 2D, once more for plain keys: these apps play 5D)
            if not re.match(r'equator', a.get('engine', ''), re.I) or re.search(r'/(Standard|2D)/', path): continue
            p = os.path.join(d, *path.split('/'))
            if not os.path.exists(p) or path.lower() in seen: continue      # (some manifests list a preset twice)
            seen.add(path.lower()); text = open(p, encoding='utf-8-sig', errors='replace').read(); ver, want = asks(text)
            P.append(dict(name=a.get('name', '?'), engine=a['engine'], path=path, file=p, uuid=re.sub('[^0-9a-f]', '', a.get('uuid', '').lower()), ver=ver, asks=want, waves=waves(text), more={k: a[k].replace('\\', '/') for k in ('colours', 'learn') if a.get(k)}))
        head = re.search(r'<SoundPack\b[^>]*>', t); art = re.search(r'<CoverArt\b[^>]*?/>|<CoverArt\b.*?</CoverArt>', t, re.S)
        if P: out.append(dict(name=attrs(head[0]).get('name', pack) if head else pack, folder=pack, dir=d, presets=P, art=art[0] if art else ''))
    have = {p['uuid'] for k in out for p in k['presets'] if p['uuid']}
    five = {flat(p['name']) for k in out for p in k['presets']}
    for folder, name in loose:                    # presets without a manifest: those the packs do not have already (and no templates: blank starts)
        P = []; seen = collections.Counter(); top = os.path.join(root, folder); files = []
        for d, ds, fs in os.walk(top):
            ds[:] = sorted(x for x in ds if x != 'Preset Templates'); keys = bool(re.search('/(Standard|2D)/', '/' + slashes(os.path.relpath(d, top)) + '/'))
            files += [(d, f, keys) for f in sorted(fs) if f.lower().endswith('.equatorpreset')]
        mine = five | {flat(f[:-14]) for d, f, keys in files if not keys}
        for d, f, keys in files:
            if keys and flat(f[:-14]) in mine: continue     # (for plain keys, and there for a 5D player too)
            t = open(os.path.join(d, f), encoding='utf-8-sig', errors='replace').read(); ver, want = asks(t)
            u = re.search(r'<EQUATOR_PRESET[^>]*?\suuid="([^"]*)"', t); u = re.sub('[^0-9a-f]', '', u[1].lower()) if u else ''
            if u and u in have: continue
            if u: have.add(u)
            n = f[:-14]; seen[n.lower()] += 1
            if seen[n.lower()] > 1: n += ' %d' % seen[n.lower()]
            P.append(dict(name=n, engine='Equator2' if ver.startswith('2') else 'Equator', path='Equator%s/Presets/%s.equatorpreset' % ('2' if ver.startswith('2') else '', n), file=os.path.join(d, f), uuid=u, ver=ver, asks=want, waves=waves(t), more={}))
        if P: out.append(dict(name=name, folder=name, dir=top, presets=P, art=''))      # (a folder may hold sets alone)
    return out

# ---------------------------------------------------------------- one sample --------------------------------------
def pcm_of(path, h):
    with open(path, 'rb') as f: f.seek(h['at']); return np.frombuffer(f.read(h['frames'] * h['ch'] * 2), '<i2').reshape(-1, h['ch'])

def seam(x, s, e, w=512):
    """how unlike a loop's two ends are: the w frames before e (its first frame out) and before s, and as many after"""
    a = min(w, s); b = min(w, len(x) - e)
    if a < 16: return None
    d = ((x[e - a:e].astype(float) - x[s - a:s]) ** 2).sum(); t = (x[e - a:e].astype(float) ** 2).sum()
    if b >= 16: d += ((x[e:e + b].astype(float) - x[s:s + b]) ** 2).sum(); t += (x[e:e + b].astype(float) ** 2).sum()
    return d / (t + 1)

def best_end(x, s, last, sure=4.):
    """a loop's last frame: `last`, or the one before or after it where that fits clearly better. (Some sets were made a
    frame off: a small step at every turn.)"""
    v = {k: seam(x, s, last + 1 + k) for k in (0, -1, 1) if s + 16 < last + 1 + k <= len(x)}
    if v.get(0) is None: return last
    k = min(v, key=lambda q: 9 if v[q] is None else v[q])
    return last + k if v[k] * sure < v[0] else last

def loop_last(x, s, end):
    """(the last frame of a loop, of the end its .sfz gives; one that would go round more smoothly, or None). The number is
    the key map's own, the first frame that is not played any more (measured: the original goes round after end - start
    frames), but cut to the file's last frame: one that stands there may be either, and the one that fits is taken."""
    if end >= len(x) - 1: return best_end(x, s, len(x) - 1, 1.25), None
    b = best_end(x, s, end - 1)
    return end - 1, b if b != end - 1 else None

def crossfade(x, s, e, n):
    """the n frames before e turned gradually into those before s, their level held (however alike the two are)"""
    a = x[e - n:e].astype(float); b = x[s - n:s].astype(float); g = (np.arange(n) + 1.) / n
    r = float((a * b).sum() / np.sqrt((a ** 2).sum() * (b ** 2).sum() + 1)); r = max(-.9, min(1., r))
    q = 1 / np.sqrt((1 - g) ** 2 + g ** 2 + 2 * r * g * (1 - g))
    y = x.copy(); y[e - n:e] = np.clip(np.round((a * (1 - g)[:, None] + b * g[:, None]) * q[:, None]), -32768, 32767)
    return y

def flac_frames(b):
    """where each frame of a FLAC of one block size lies: (first byte of the first, block size, [offsets])"""
    if b[:4] != b'fLaC': raise ValueError('not a FLAC')
    o, last = 4, 0
    while not last: last = b[o] >> 7; o += 4 + int.from_bytes(b[o + 1:o + 4], 'big')
    lo, hi = struct.unpack('>HH', b[8:12]); total = (b[21] & 15) << 32 | int.from_bytes(b[22:26], 'big')
    if lo != hi: raise ValueError('blocks of several sizes')
    at, out, k = o, [], 0
    while k * lo < total:
        i = b.find(b'\xff\xf8', at)
        if i < 0: raise ValueError('a frame is missing')
        at = i + 1; n, c = b[i + 4], b[i + 4:i + 5]     # (the frame's number, written as UTF-8 writes a letter)
        if n < 0x80: v = n; w = 1
        elif 0xC0 <= n < 0xFE:
            w = 2 if n < 0xE0 else 3 if n < 0xF0 else 4 if n < 0xF8 else 5 if n < 0xFC else 6
            v = n & (0x7F >> w)
            for q in b[i + 5:i + 4 + w]: v = v << 6 | (q & 63)
        else: continue
        if v != k: continue
        z = i + 4 + w + {6: 1, 7: 2}.get(b[i + 2] >> 4, 0) + {12: 1, 13: 2, 14: 2}.get(b[i + 2] & 15, 0)
        crc = 0
        for q in b[i:z]:
            crc ^= q
            for _ in range(8): crc = (crc << 1 ^ 7) & 255 if crc & 128 else crc << 1
        if crc != b[z]: continue
        out.append(i - o); k += 1
    return o, lo, out

def flac(pcm, ch, rate, ffmpeg, tmp):
    """16-bit PCM as a FLAC: checked against its own MD5, and with a seek point for every frame, so that a player can
    start anywhere in it without reading what comes before"""
    # (into a file, not a pipe: ffmpeg goes back to the head at the end, to write the length and the MD5 there)
    r = subprocess.run([ffmpeg, '-v', 'error', '-y', '-f', 's16le', '-ar', str(rate), '-ac', str(ch), '-i', '-', '-c:a', 'flac', '-compression_level', '8', '-f', 'flac', tmp], input=pcm, capture_output=True)
    if r.returncode: raise RuntimeError('ffmpeg: ' + r.stderr.decode('utf-8', 'replace')[:200])
    with open(tmp, 'rb') as f: b = f.read()
    os.remove(tmp)
    frames = len(pcm) // (2 * ch)
    if b[26:42] != hashlib.md5(pcm).digest(): raise RuntimeError('the FLAC does not hold the same sound')
    first, size, at = flac_frames(b)
    pts = b''.join(struct.pack('>QQH', k * size, o, min(size, frames - k * size)) for k, o in enumerate(at))
    return b[:4] + b'\x00' + b[5:8] + b[8:42] + b'\x83' + len(pts).to_bytes(3, 'big') + pts + b[first:]

def keep_flac(path, pcm, ch, rate, ffmpeg, tmp):
    """a FLAC of this sound at `path`: one that is there and holds it (by the MD5 it carries) stays"""
    if os.path.exists(path):
        with open(path, 'rb') as f:
            if f.read(42)[26:] == hashlib.md5(pcm).digest(): return
    b = flac(pcm, ch, rate, ffmpeg, tmp)
    with open(path, 'wb') as f: f.write(b)

LAWS = 3                                          # (one more when a set is to be written another way: those made before are made again)
ORDER = ('lokey', 'hikey', 'pitch_keycenter', 'lovel', 'hivel', 'seq_length', 'seq_position', 'loop_mode', 'loop_start', 'loop_end')

def make_set(s, loops, work, ffmpeg):
    """a set's files, made once: {name in the zip: path}. loops: {sample: [start, last frame, crossfade, from]}"""
    d = os.path.join(work, s['id'] or flat(s['name'])); done = os.path.join(d, 'done.json'); src = os.path.dirname(s['sfz'])
    mark = json.dumps([LAWS, s['zones'], sorted(s['wavs'].items()), loops], sort_keys=True)
    if os.path.exists(done) and open(done, encoding='utf-8').read() == mark: return d
    os.makedirs(d, exist_ok=True); ends = {}
    for w, h in s['wavs'].items():
        x = pcm_of(os.path.join(src, w), h); put = loops.get(w)
        for z in s['zones']:
            if z['sample'] == w and z.get('loop_start') and z.get('loop_end'):
                a, e = int(float(z['loop_start'])), int(float(z['loop_end']))
                ends[w, a, z['loop_end']] = loop_last(x, a, e) if min(e, len(x)) > a + 17 else (min(e, h['frames'] - 1), None)
        if put and put[2]: x = crossfade(x, put[0], put[1] + 1, put[2])
        keep_flac(os.path.join(d, w[:-4] + '.flac'), x.tobytes(), h['ch'], h['rate'], ffmpeg, os.path.join(d, 'part'))
    t = ['// %s' % s['name']] + (['// id %s' % s['id']] if s['id'] else [])
    for z in s['zones']:
        w = z['sample']; z = dict(z); last, smooth = ends.get((w, int(float(z.get('loop_start') or 0)), z.get('loop_end')), (None, None))
        if last is not None: z['loop_end'] = str(last)
        elif loops.get(w) and z.get('loop_mode') != 'one_shot':
            z.update(loop_mode='loop_continuous', loop_start=str(loops[w][0]), loop_end=str(loops[w][1]))
            t.append('// (its loop was lost; %s)' % loops[w][3])
        keys = [k for k in ORDER if k in z] + sorted(k for k in z if k not in ORDER and k != 'sample')
        t.append('<region> sample=%s.flac\n%s' % (w[:-4], ' '.join('%s=%s' % (k, z[k]) for k in keys)))
        if smooth is not None: t.append('// (a smoother turn than the original\'s: loop_end=%d)' % smooth)
    with open(os.path.join(d, 'set.sfz'), 'w', encoding='utf-8', newline='\n') as f: f.write('\n'.join(t) + '\n')
    with open(done, 'w', encoding='utf-8') as f: f.write(mark)
    return d

def make_table(t, work, ffmpeg):
    """a wavetable as a FLAC, made once: its path"""
    d = os.path.join(work, 'tables'); p = os.path.join(d, t['id'] + '.flac'); os.makedirs(d, exist_ok=True)
    keep_flac(p, pcm_of(t['path'], t['head']).tobytes(), 1, t['head']['rate'], ffmpeg, os.path.join(d, 'part'))
    return p

# ---------------------------------------------------------------- the zips ----------------------------------------
def plan(packs, sets):
    """[(zip name, [pack], {id asked for: set}, {id: the pack it lies under})]"""
    byid, byname = {}, collections.defaultdict(list)
    for s in sets:
        if s['id'] and not (s['id'] in byid and not byid[s['id']]['bad']): byid[s['id']] = s
        byname[flat(s['name'])].append(s)
    def find(i, name):
        if i in byid: return byid[i]
        own = [s for s in byname.get(flat(name), []) if not s['bad']]   # (an id nobody has: a set of the same name)
        return own[0] if name and own else None
    out, groups = [], collections.OrderedDict()
    for p in packs: groups.setdefault('Equator2 packs' if any(q['ver'].startswith('2') for q in p['presets']) else p['name'], []).append(p)
    for name, ps in sorted(groups.items()):
        need, under, folders = collections.OrderedDict(), {}, {p['folder'] for p in ps}
        for p in ps:
            for q in p['presets']:
                for i, n in q['asks']:
                    s = find(i, n)
                    if not s: q.setdefault('lost', []).append((n, 'nobody has it')); continue
                    if s['bad']: q.setdefault('lost', []).append((n, s['bad'])); continue
                    need[i or flat(n)] = s; key = s['id'] or flat(s['name'])
                    if key not in under: under[key] = s['pack'] if s['pack'] in folders else p['folder']
        out.append((name, ps, need, under))
    return out

def manifest(p):
    more = lambda q: ''.join(' %s=%s' % (k, quoteattr(v)) for k, v in sorted(q['more'].items()))
    rows = ['<Preset engine=%s name=%s path=%s uuid=%s%s/>' % (quoteattr(q['engine']), quoteattr(q['name']), quoteattr(q['path']), quoteattr(q['uuid']), more(q)) for q in p['presets']]
    return '<?xml version="1.0" encoding="UTF-8"?>\n\n<SoundPack name=%s>\n%s%s\n</SoundPack>\n' % (quoteattr(p['name']), p['art'] + '\n' if p['art'] else '', '\n'.join(rows))

def write_zip(path, name, packs, need, under, made, tables):
    """tables: [(a wavetable, its FLAC)]"""
    two = any(q['ver'].startswith('2') for p in packs for q in p['presets']); part = path + '.part'; sets = {}; used = set(); n = 0; at = []; folders = {p['folder'] for p in packs}
    def put(z, arc, data, stored):
        i = zipfile.ZipInfo(arc, (1980, 1, 1, 0, 0, 0)); i.compress_type = zipfile.ZIP_STORED if stored else zipfile.ZIP_DEFLATED; i.external_attr = 0o644 << 16
        z.writestr(i, data)
    with zipfile.ZipFile(part, 'w', allowZip64=True) as z:
        for key, s in need.items():
            k = s['id'] or flat(s['name'])
            if k not in sets:
                m = re.search('/(Equator2?)/', s['dir'] + '/'); eng = m[1] if m else 'Equator2' if two else 'Equator'
                d, q = '%s/%s/Samples/%s' % (under[k], eng, s['name']), 1
                while (d if q < 2 else '%s %d' % (d, q)).lower() in used: q += 1      # (another set of the same name)
                sets[k] = (d if q < 2 else '%s %d' % (d, q)) + '/'; used.add(sets[k][:-1].lower())
        put(z, 'glowsets.txt', ''.join('%s %s%s.sfz\n' % (key, sets[s['id'] or flat(s['name'])], s['name']) for key, s in sorted(need.items())), False)
        for t, f in tables:
            d, q = '%s/Equator2/Wavetables/%s' % (t['pack'] if t['pack'] in folders else packs[0]['folder'], t['name']), 1
            while (d if q < 2 else '%s %d' % (d, q)).lower() in used: q += 1
            at.append((d if q < 2 else '%s %d' % (d, q)) + '.flac'); used.add(at[-1][:-5].lower())
        if at: put(z, 'glowtables.txt', ''.join('%s %s\n' % x for x in sorted((t['id'], a) for (t, f), a in zip(tables, at))), False)
        for p in packs:
            put(z, '%s/%s.manifest' % (p['folder'], p['folder']), manifest(p), False)
            for q in p['presets']:
                with open(q['file'], 'rb') as f: put(z, p['folder'] + '/' + q['path'], f.read(), False)
                for v in q['more'].values():
                    g = os.path.join(p['dir'], *v.split('/'))
                    if os.path.exists(g):
                        with open(g, 'rb') as f: put(z, p['folder'] + '/' + v, f.read(), False)
            art = os.path.join(p['dir'], 'CoverArt')
            for f in sorted(os.listdir(art)) if os.path.isdir(art) else []:
                if re.search(r'\.(jpe?g|png)$', f, re.I):
                    with open(os.path.join(art, f), 'rb') as g: put(z, '%s/CoverArt/%s' % (p['folder'], f), g.read(), True)
        for key, s in need.items():
            k = s['id'] or flat(s['name'])
            if sets[k] is None: continue
            d = made[k]
            with open(os.path.join(d, 'set.sfz'), 'rb') as f: put(z, sets[k] + s['name'] + '.sfz', f.read(), False)
            for w in sorted(s['wavs']):
                with open(os.path.join(d, w[:-4] + '.flac'), 'rb') as f: put(z, sets[k] + w[:-4].replace('\\', '/') + '.flac', f.read(), True)
                n += 1
            sets[k] = None
        for (t, f), a in zip(tables, at):
            with open(f, 'rb') as g: put(z, a, g.read(), True)
    os.replace(part, path)
    return n

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('packs'); ap.add_argument('out', nargs='?'); ap.add_argument('--check', action='store_true'); ap.add_argument('--loops')
    ap.add_argument('--loose', action='append', default=[]); ap.add_argument('--only', action='append'); ap.add_argument('--ffmpeg', default=shutil.which('ffmpeg') or 'ffmpeg'); ap.add_argument('--jobs', type=int, default=4)
    a = ap.parse_args()
    if not a.check and not a.out: ap.error('where to? (or --check)')
    loose = [tuple(x.split('=', 1)) for x in a.loose]
    packs = find_packs(a.packs, loose); sets = find_sets(a.packs, loose)
    test_sound(sets, max(4, a.jobs)); tables = find_tables(a.packs, loose)
    bad = collections.defaultdict(list)
    for s in sets:
        if s['bad']: bad[s['pack'], re.sub(r' \(.*', '', s['bad'])].append(s['name'])
    print('%d packs, %d presets, %d sample sets' % (len(packs), sum(len(p['presets']) for p in packs), len(sets)))
    for (p, why), v in sorted(bad.items()): print('  left out: %d sets of %s: %s' % (len(v), p, why))
    for t in tables.values():
        if t['bad']: print('  left out: the wavetable %s of %s: %s' % (t['name'], t['pack'], t['bad']))
    good = {i for i, t in tables.items() if not t['bad']}
    todo = [x for x in plan(packs, sets) if not a.only or x[0] in a.only]
    loops = json.load(open(a.loops, encoding='utf-8')) if a.loops else {}
    for name, ps, need, under in todo:
        q = [r for p in ps for r in p['presets']]; u = {id(s): s for s in need.values()}.values()
        print('%-32s %3d presets: %3d with all their samples, %3d without samples, %3d lack some; %3d sets, %.0f MB as PCM' % (name, len(q), sum(bool(r['asks']) and not r.get('lost') for r in q), sum(not r['asks'] for r in q), sum(bool(r.get('lost')) for r in q), len(u), sum(h['frames'] * h['ch'] * 2 for s in u for h in s['wavs'].values()) / 1e6))
        w = {i for r in q for i in r['waves']}
        if w: print('%-32s %3d play wavetables: %d of the %d they ask for are here; %d presets have all their samples and wavetables, %d lack only a wavetable' % ('', sum(bool(r['waves']) for r in q), len(w & good), len(w), sum(not r.get('lost') and good.issuperset(r['waves']) for r in q), sum(not r.get('lost') and not good.issuperset(r['waves']) for r in q)))
    if a.check: return
    work = os.path.join(a.out, '_work'); os.makedirs(work, exist_ok=True)
    every = collections.OrderedDict((s['id'] or flat(s['name']), s) for x in todo for s in x[2].values()); made = {}
    with concurrent.futures.ThreadPoolExecutor(a.jobs) as ex:
        fs = {ex.submit(make_set, s, loops.get(k, {}), work, a.ffmpeg): k for k, s in every.items()}
        for n, f in enumerate(concurrent.futures.as_completed(fs)):
            made[fs[f]] = f.result()
            if n % 25 == 24: print('  %d of %d sets made' % (n + 1, len(fs)), flush=True)
    for name, ps, need, under in todo:
        path = os.path.join(a.out, re.sub(r'[\\/:*?"<>|]', '_', name) + '.zip')
        its = [(tables[i], make_table(tables[i], work, a.ffmpeg)) for i in sorted({i for p in ps for r in p['presets'] for i in r['waves']} & good)]
        n = write_zip(path, name, ps, need, under, made, its)
        print('%-32s %5d samples, %s%.0f MB' % (os.path.basename(path), n, '%d wavetables, ' % len(its) if its else '', os.path.getsize(path) / 1e6), flush=True)

if __name__ == '__main__': main()
