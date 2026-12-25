#!/usr/bin/env python3
r"""library - a sound library of a person's own (a folder a pack, each with a pack.json) made into zips that AFTERGLOW and
ATELIER read (tools/openpacks/README.md, "A library").
SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

  python3 library.py LIBRARY LISTS OUT [--noise FOLDER ...] [--only NL-001 ...] [--ffmpeg PATH] [--jobs 4]
  python3 library.py LIBRARY LISTS --check       what is there and what is missing: nothing is written

LIBRARY holds a folder a pack: pack.json, the sounds (.sfz, their .wav under samples/), wavetables/, presets/, modules/.
LISTS holds what the library's folders do not say, as tables:
  set_ids.csv         id, pack_id, sfz           the id by which presets ask for a sound
  wavetable_ids.csv   id, pack_id, file          the same for a wavetable
  preset_map.csv      pack_id, preset_id, new_name, engine, source_file      the original each preset was read from
  sample_map.csv      pack_id, sound, new_sample, source_sample              (for loops that a NOISE pack still has)

OUT gets a zip a pack. A sound that several packs hold lies in one zip only, but for Equator (1) presets, whose zip has
every set they play; glowneeds.txt names, for each set or wavetable a pack's presets play that lies in another zip, that
zip. Every sound is there to be played by itself too. A preset goes in as the original it was read from.

What it reads and writes is a person's own: it never goes into a repository, a build or a release."""
import argparse, collections, concurrent.futures, csv, hashlib, json, os, re, shutil, sys, zipfile
from xml.sax.saxutils import quoteattr
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import openpacks as op, putloops, modules

def rows(lists, name):
    p = os.path.join(lists, name)
    if not os.path.exists(p): return []
    with open(p, encoding='utf-8-sig', newline='') as f: return list(csv.DictReader(f))

def original(path):
    """the preset a source file was read from: x.json or x.equatorpreset.json beside x.equatorpreset"""
    p = path[:-5] if path.lower().endswith('.json') else path
    return p if p.lower().endswith('.equatorpreset') else p + '.equatorpreset'

OWN = 'Built-in Waves'
def one_set(folder, pack, name, sfz, i):
    """a sound as openpacks has a set; its samples lie in one folder, and are named from there"""
    s = dict(pack=pack, name=name, id=i, zones=[], wavs={}, bad=None, sfz=os.path.join(folder, *sfz.replace('\\', '/').split('/')))
    zones = op.parse_sfz(open(s['sfz'], encoding='utf-8', errors='replace').read()); at = {os.path.dirname(z['sample'].replace('\\', '/')) for z in zones}
    if not zones: s['bad'] = 'no zones'; return s
    if len(at) > 1: s['bad'] = 'its samples lie in several folders'; return s
    for z in zones: z['sample'] = z['sample'].replace('\\', '/').split('/')[-1]
    s['zones'] = zones; s['sfz'] = os.path.join(os.path.dirname(s['sfz']), *at.pop().split('/'), 'x.sfz')
    for w in sorted({z['sample'] for z in zones}):
        p = os.path.join(os.path.dirname(s['sfz']), w); h = op.wav_head(p) if os.path.exists(p) else None
        if not h: s['bad'] = 'a sample is missing or no 16-bit .wav'; break
        s['wavs'][w] = h
    return s

def same(a, b):
    """two sounds are one: the same zones, and the same bytes in each sample"""
    if a['zones'] != b['zones'] or a['wavs'].keys() != b['wavs'].keys() or any({**a['wavs'][w], 'even': 0} != {**b['wavs'][w], 'even': 0} for w in a['wavs']): return False
    md = lambda s, w: hashlib.md5(op.pcm_of(os.path.join(os.path.dirname(s['sfz']), w), s['wavs'][w])).digest()
    return all(md(a, w) == md(b, w) for w in a['wavs'])


def read(lib, lists, own=None):
    """[{id, name, folder, presets, sets, tables, modules}] and {id: set}, {id: table}, what is missing"""
    packs, byid, tabs, lost = [], {}, {}, []
    sid = {(r['pack_id'], r['sfz']): r['id'].lower() for r in rows(lists, 'set_ids.csv')}; tid = collections.defaultdict(list)
    for r in rows(lists, 'wavetable_ids.csv'): tid[r['pack_id'], r['file']].append(r['id'].lower())
    pm = {(r['pack_id'], r['preset_id']): r for r in rows(lists, 'preset_map.csv')}; was = collections.defaultdict(dict)
    for r in rows(lists, 'sample_map.csv'): was[r['pack_id'], r['sound']][r['new_sample'].split('/')[-1]] = re.split(r'[\\/]', r['source_sample'])[-1][:-4]
    for x in sorted(os.listdir(lib)):
        d = os.path.join(lib, x)
        if not os.path.exists(os.path.join(d, 'pack.json')): continue
        j = json.load(open(os.path.join(d, 'pack.json'), encoding='utf-8')); k = dict(id=j['id'], name=j['name'], folder=d, zip=x, presets=[], sets=[], tables=[], j=j); packs.append(k)
        for s in j.get('sounds') or []:
            q = one_set(d, x, s['name'], s['sfz'], sid.get((j['id'], s['sfz']))); q['was'] = was.get((j['id'], s['name']), {}); k['sets'].append(q)
        for e in j.get('extras') or []:              # (single recordings: each a sound of its own, over all keys)
            p = os.path.join(d, *e['file'].split('/')); h = op.wav_head(p) if os.path.exists(p) else None; w = os.path.basename(p)
            k['sets'].append(dict(pack=x, name=e['name'], id=None, zones=[dict(sample=w, lokey='0', hikey='127', pitch_keycenter='60', loop_mode='no_loop')], wavs={w: h} if h else {}, bad=None if h else 'missing, or no 16-bit .wav', sfz=os.path.join(os.path.dirname(p), 'x.sfz')))
        for t in j.get('wavetables') or []:
            p = os.path.join(d, *t['file'].split('/')); h = op.wav_head(p) if os.path.exists(p) else None
            bad = 'missing, or no 16-bit .wav' if not h else 'not whole waves of %d samples' % op.CYCLE if h['ch'] != 1 or not h['frames'] or h['frames'] % op.CYCLE else None
            if not bad and (op.evenness(p, h) or 99) < op.EVEN: bad = 'scrambled data, not sound'
            q = dict(id='%s-%s' % (j['id'], t['id']), ids=tid.get((j['id'], t['file']), []), pack=x, name=t['name'], path=p, head=h, bad=bad); k['tables'].append(q)
            if bad: lost.append((x, 'wavetable ' + t['name'], bad))
        for p in j.get('presets') or []:
            m = pm.get((j['id'], p['id'])); f = original(m['source_file']) if m else ''
            if not os.path.exists(f): lost.append((x, 'preset ' + p['name'], 'its original is not there')); continue
            text = open(f, encoding='utf-8-sig', errors='replace').read(); ver, want = op.asks(text)
            k['presets'].append(dict(pid=p['id'], name=p['name'], file=f, two=ver.startswith('2'), asks=want, waves=op.waves(text)))
    if own:                                          # the synth's own waves, which presets call by name
        ts = []
        for f in sorted(os.listdir(own)):
            if f.lower().endswith('.wav'): p = os.path.join(own, f); ts.append(dict(id='own-' + f[:-4], ids=[op.spelled(f[:-4])], pack=OWN, name=f[:-4], path=p, head=op.wav_head(p), bad=None))
        packs.append(dict(id='OWN', name=OWN, folder=own, zip=OWN, presets=[], sets=[], tables=ts, j={}))
    return packs, lost

def share(packs, lost):
    """which zip each sound and wavetable lies in. A pack's own `ship` and `wave` get what its zip holds; -> the packs' needs"""
    byid, home, names = {}, {}, collections.defaultdict(list)
    for k in packs:
        k['ship'] = []; k['wave'] = []; k['ids'] = {}; k['tids'] = {}
        for s in k['sets']:
            if s['bad']: lost.append((k['zip'], 'sound ' + s['name'], s['bad'])); continue
            names[op.flat(s['name'])].append(s)
            if s['id'] and s['id'] not in byid: byid[s['id']] = s
            # what its files and its loops go by: its id, but for one that shares its id with another sound
            s['key'] = s['id'] if s['id'] and byid[s['id']] is s else hashlib.md5((s['pack'] + '/' + s['name']).encode()).hexdigest()
    def find(i, n):
        if i in byid: return byid[i]
        own = names.get(op.flat(n), []) if n else []
        if not own: return None
        t = byid.get(own[0]['id'], own[0]); return t if t is own[0] or same(t, own[0]) else own[0]   # (a copy that is not packed: the one that is)
    for k in packs:                                  # the sets Equator (1) presets play lie beside them
        for p in k['presets']:
            for i, n in p['asks']:
                s = find(i, n)
                if not s: lost.append((k['zip'], 'preset ' + p['name'], 'nobody has its samples (%s)' % n)); p['lacks'] = 1; continue
                p.setdefault('sets', []).append((i or s['id'], s))
                if not p['two']:
                    k['ids'][i or s['id']] = s
                    if s not in k['ship']: k['ship'].append(s); home.setdefault(id(s), k)
    for k in packs:
        for s in k['sets']:
            if s['bad']: continue
            t = byid.get(s['id'], s)
            if t is not s and not same(t, s): t = s   # (one id, but another sound: it is there by its name)
            if id(t) not in home: home[id(t)] = k; k['ship'].append(t)
            if t['id'] and byid[t['id']] is t: home[id(t)]['ids'][t['id']] = t
    tab, md = {}, {}
    for k in packs:
        for t in k['tables']:
            if t['bad']: continue
            h = hashlib.md5(op.pcm_of(t['path'], t['head'])).digest()
            if h not in md: md[h] = (k, t); k['wave'].append(t)
            for i in t['ids']:
                if i not in tab: tab[i] = md[h]; md[h][0]['tids'][i] = md[h][1]
    want = {i for k in packs for p in k['presets'] for i in p['waves']}
    for k in packs:                                  # (an old preset calls a wavetable by its name)
        for t in k['tables']:
            i = op.spelled(t['name'])
            if not t['bad'] and i in want and i not in tab: tab[i] = md[hashlib.md5(op.pcm_of(t['path'], t['head'])).digest()]; tab[i][0]['tids'][i] = tab[i][1]
    for k in packs:
        k['needs'] = {}
        for p in k['presets']:
            for i, s in p.get('sets', []):
                if i in k['ids']: continue
                if i != s['id']: home[id(s)]['ids'][i] = s   # (an id nobody has any more, found by its name)
                if home[id(s)] is not k: k['needs'][i] = home[id(s)]['zip']
            for i in p['waves']:
                if i not in tab: lost.append((k['zip'], 'preset ' + p['name'], 'nobody has its wavetable (%s)' % i)); p['lacks'] = 1
                elif i not in k['tids']: k['needs'][i] = tab[i][0]['zip']

def write(path, k, made, waves):
    part = path + '.part'; used = set(); at = {}; n = 0
    def place(name, end):
        name = re.sub(r'[\\/:*?"<>|]', '_', name).strip(' .') or 'x'; q, i = name, 1
        while (q + end).lower() in used: i += 1; q = '%s %d' % (name, i)
        used.add((q + end).lower()); return q
    with zipfile.ZipFile(part, 'w', allowZip64=True) as z:
        def put(arc, data, stored=False):
            i = zipfile.ZipInfo(arc, (1980, 1, 1, 0, 0, 0)); i.compress_type = zipfile.ZIP_STORED if stored else zipfile.ZIP_DEFLATED; i.external_attr = 0o644 << 16; z.writestr(i, data)
        for s in k['ship']: q = place(s['name'], '.sfz'); at[id(s)] = 'Sounds/%s/%s.sfz' % (q, q)
        for t in k['wave']: at[id(t)] = 'Wavetables/%s.flac' % place(t['name'], '.flac')
        for f, ids in (('glowsets.txt', k['ids']), ('glowtables.txt', k['tids'])):
            if ids: put(f, ''.join('%s %s\n' % (i, at[id(s)]) for i, s in sorted(ids.items())))
        if k['needs']: put('glowneeds.txt', ''.join('%s %s\n' % x for x in sorted(k['needs'].items())))
        if k['presets']:
            f = re.sub(r'[\\/:*?"<>|]', '_', k['name']); tag = lambda p: 'Equator%s/Presets/%s.equatorpreset' % ('2' if p['two'] else '', p['pid'])
            put('%s/%s.manifest' % (f, f), '<?xml version="1.0" encoding="UTF-8"?>\n\n<SoundPack name=%s>\n%s\n</SoundPack>\n' % (quoteattr(k['name']), '\n'.join('<Preset engine="Equator%s" name=%s path="%s"/>' % ('2' if p['two'] else '', quoteattr(p['name']), tag(p)) for p in k['presets'])))
            for p in k['presets']:
                with open(p['file'], 'rb') as g: put(f + '/' + tag(p), g.read())
        for s in k['ship']:
            d = made[id(s)]; to = os.path.dirname(at[id(s)]) + '/'
            with open(os.path.join(d, 'set.sfz'), 'rb') as g: put(at[id(s)], g.read())
            for w in sorted(s['wavs']):
                with open(os.path.join(d, w[:-4] + '.flac'), 'rb') as g: put(to + w[:-4] + '.flac', g.read(), True)
                n += 1
        for t in k['wave']:
            with open(waves[id(t)], 'rb') as g: put(at[id(t)], g.read(), True)
        if k['j'].get('kits'):                       # (drum kits are taken as they are: the apps read a renders.json)
            for d, ds, fs in os.walk(k['folder']):
                for g in sorted(fs):
                    a = op.slashes(os.path.relpath(os.path.join(d, g), k['folder']))
                    if a == 'renders.json' or a.lower().endswith('.wav') and any(a.startswith(q['folder'] + '/') for q in k['j']['kits']):
                        with open(os.path.join(d, g), 'rb') as h: put(a, h.read())
        for m in k['j'].get('modules') or []:
            with open(os.path.join(k['folder'], *m['file'].split('/')), 'rb') as g: put('Modules/' + os.path.basename(m['file']), g.read())
        mods = [l for m in k['j'].get('modules') or [] for l in modules.of_file(m['id'], os.path.join(k['folder'], *m['file'].split('/')))]
        if mods: put('glowmodules.txt', '\n'.join(mods) + '\n')
    os.replace(part, path); return n

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('library'); ap.add_argument('lists'); ap.add_argument('out', nargs='?'); ap.add_argument('--check', action='store_true'); ap.add_argument('--noise', action='append', default=[]); ap.add_argument('--waves', help='a folder of .wav files, waves of 2048 samples: those the synth has by itself, by their names')
    ap.add_argument('--only', action='append'); ap.add_argument('--ffmpeg', default=shutil.which('ffmpeg') or 'ffmpeg'); ap.add_argument('--jobs', type=int, default=4)
    a = ap.parse_args()
    if not a.check and not a.out: ap.error('where to? (or --check)')
    packs, lost = read(a.library, a.lists, a.waves); op.test_sound([s for k in packs for s in k['sets']], max(8, a.jobs)); share(packs, lost)
    todo = [k for k in packs if not a.only or k['id'] in a.only]; P = [p for k in packs for p in k['presets']]
    print('%d packs; %d presets, %d with all they play; %d sounds, %d to pack; %d wavetables, %d to pack' % (len(packs), len(P), sum('lacks' not in p for p in P), sum(len(k['sets']) for k in packs), sum(len(k['ship']) for k in packs), sum(len(k['tables']) for k in packs), sum(len(k['wave']) for k in packs)))
    print('%.1f GB of samples as PCM' % (sum(h['frames'] * h['ch'] * 2 for k in packs for s in k['ship'] for h in s['wavs'].values()) / 1e9))
    for x in lost: print('  %s: %s: %s' % x)
    if a.check: return
    work = os.path.join(a.out, '_work'); os.makedirs(work, exist_ok=True); lp = os.path.join(work, 'loops.json')
    every = list({id(s): s for k in todo for s in k['ship']}.values())
    if os.path.exists(lp): loops = json.load(open(lp, encoding='utf-8'))
    else:
        loops = putloops.put([s for k in packs for s in k['ship']], putloops.noise_loops(a.noise), a.jobs)
        with open(lp, 'w', encoding='utf-8') as f: json.dump(loops, f)
    made, waves = {}, {}
    with concurrent.futures.ThreadPoolExecutor(a.jobs) as ex:
        fs = {ex.submit(op.make_set, {**s, 'id': s['key']}, loops.get(s['key'], {}), work, a.ffmpeg): s for s in every}
        for n, f in enumerate(concurrent.futures.as_completed(fs)):
            made[id(fs[f])] = f.result()
            if n % 25 == 24: print('  %d of %d sounds made' % (n + 1, len(fs)), flush=True)
    for k in todo:
        for t in k['wave']: waves[id(t)] = op.make_table(t, work, a.ffmpeg)
        path = os.path.join(a.out, k['zip'] + '.zip'); n = write(path, k, made, waves)
        print('%-48s %4d presets, %5d samples, %3d wavetables, needs %d other zips, %.0f MB' % (k['zip'][:48], len(k['presets']), n, len(k['wave']), len(set(k['needs'].values())), os.path.getsize(path) / 1e6), flush=True)

if __name__ == '__main__': main()
