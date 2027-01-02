#!/usr/bin/env python3
r"""openpacks and putloops on made-up packs: what goes into the zips, and that the apps' own reader (ipad/core) finds it.
SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

  python3 tools/openpacks/test.py            needs numpy, ffmpeg and Node; writes only to a temporary folder

Every sound here is made up: sines with a few overtones, and one set of random bytes behind a WAV's header, as scrambled
data comes."""
import csv, hashlib, json, os, pathlib, re, shutil, struct, subprocess, sys, tempfile, zipfile
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import openpacks as op
fails = 0
def ok(c, text):
    global fails
    print('ok  ' if c else 'FAIL', text); fails += not c

def put(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'wb') as f: f.write(data if isinstance(data, bytes) else data.encode())
def wav(x, rate, raw=None):
    ch = 1 if x.ndim == 1 else x.shape[1]; b = raw or np.round(x * 32767).astype('<i2').tobytes()
    return b'RIFF' + struct.pack('<I', 36 + len(b)) + b'WAVEfmt ' + struct.pack('<IHHIIHH', 16, 1, ch, rate, rate * ch * 2, ch * 2, 16) + b'data' + struct.pack('<I', len(b)) + b
def tone(frames, period, fall=0., ch=1, rate=44100):
    """a tone whose period is a whole number of frames (so that it can go round without a seam), with a soft start"""
    t = np.arange(frames); x = sum(np.sin(2 * np.pi * k * t / period + k) / k for k in (1, 2, 3, 5)) * .3
    x = x * np.minimum(1, t / 400.) * np.exp(-fall * t / rate)
    return x if ch == 1 else np.stack([x, x[::-1] * .5], 1)

ID = {n: hashlib.md5(n.encode()).hexdigest() for n in ('Hall', 'Low', 'Ramp', 'Factory', 'Static', 'Organ', 'Bell', 'Choir', 'Old', 'Nobody')}
dash = lambda i: '-'.join((i[:8], i[8:12], i[12:16], i[16:20], i[20:])).upper()
def keymap(root, folder, name, zones, waves):
    d = os.path.join(root, folder, name)
    put(os.path.join(d, name + '.sfz'), '// made up\n' + '\n'.join('<region> sample=%s.wav\n%s' % z for z in zones) + '\n')
    put(os.path.join(d, name + '.roliinstrument'), b'ROLI\1\0\0\0' + ID[name].encode() + b'\0' + b'the rest is not read')
    for n, b in waves.items(): put(os.path.join(d, n + '.wav'), b)
TABLES = {n: hashlib.md5(('table ' + n).encode()).hexdigest() for n in ('Open', 'Loud', 'Unasked', 'Odd', 'Static', 'Locked')}
def cycles(k, loud=.8):
    """k waves of 2048 samples, each a little brighter than the one before"""
    t = np.arange(2048) / 2048.; x = np.concatenate([np.sin(2 * np.pi * t) + (i + 1.) / k * .4 * np.sin(6 * np.pi * t) for i in range(k)])
    return x / np.abs(x).max() * loud
def saws(k):
    """k waves again, saws at full level: their bytes are spread as evenly as static's"""
    return np.concatenate([(np.arange(2048) / 1024. - 1) * (.99 - .01 * (i % 8)) for i in range(k)])
def table(*ids):
    """a preset's list of wavetables, its tag spelled as the original spells it; a source that plays none names a shape"""
    return '<WAVETABlE>' + ''.join('<SLOT%d id="%s"/>' % (k, i) for k, i in enumerate(ids)) + '</WAVETABlE>'
def v2(*sources, waves=''):
    return '<EQUATOR_PRESET version="2.0" name="x" tags="Keys"><PARAMS>' + ''.join('<PARAM id="Source %d Enabled" value="1"/><PARAM id="Source %d Type" value="%d"/><PARAM id="Source %d Level" value="0.5"/>' % (k + 1, k + 1, t, k + 1) for k, (t, n) in enumerate(sources)) + \
        '</PARAMS><SAMPLER>' + ''.join('<MODULE%d><INSTRUMENT name="%s" uuid="%s"/></MODULE%d>' % (k, n + ' as it was called', dash(ID[n]), k) for k, (t, n) in enumerate(sources) if n) + '</SAMPLER>' + waves + '</EQUATOR_PRESET>'
def v1(name, uuid):
    return '<EQUATOR_PRESET name="x" uuid="%s" tags="Lead"><PARAM id="Sampler 1Enabled" value="1"/><Module_0><Instrument UUID="%s" Name="%s"/></Module_0></EQUATOR_PRESET>' % (uuid, dash(ID[name]) if name in ID else '', name)
def pack(root, name, presets, more=''):
    rows = ''; root = root if name != 'Beta' else os.path.join(root, name)      # (Beta's manifest lies a folder further in)
    for n, (engine, text, attr) in presets.items():
        path = 'Equator%s/Presets/%s.equatorpreset' % (engine, n); put(os.path.join(root, name, *path.split('/')), text)
        put(os.path.join(root, name, 'Equator' + engine, 'Presets', 'Standard', n + '.equatorpreset'), text)
        rows += '<Preset engine="Equator%s" name="%s" path="%s"%s/>\n<Preset engine="Equator%s" name="%s" path="Equator%s/Presets/Standard/%s.equatorpreset"/>\n' % (engine, n, path, attr, engine, n, engine, n)
    rows += rows[:rows.index('\n') + 1]           # (and the first preset is listed twice)
    put(os.path.join(root, name, name + '.manifest'), '<?xml version="1.0"?>\n<SoundPack name="%s &amp; Co">\n%s%s</SoundPack>\n' % (name, more, rows))

PAGES = '''import fs from 'fs'; import zlib from 'zlib';
import { openZip } from 'ROOT/ipad/core/zip.js'; import { scanZip } from 'ROOT/ipad/core/packs.js'; import { decodeFlac } from 'ROOT/ipad/core/flac.js';
const out = {};
for (const f of process.argv.slice(1)) {
  const b = fs.readFileSync(f), zip = await openZip({ size: b.length, read: async (o, n) => new Uint8Array(b.buffer, b.byteOffset + o, Math.min(n, b.length - o)) }, async (x) => new Uint8Array(zlib.inflateRawSync(x)));
  const packs = await scanZip(zip, 'x'), flacs = {};
  for (const n of zip.names) if (n.endsWith('.flac')) { const a = decodeFlac(await zip.bytes(n)), x = new Int16Array(a.length * a.numberOfChannels); for (let c = 0; c < a.numberOfChannels; c++) a.getChannelData(c).forEach((v, i) => { x[i * a.numberOfChannels + c] = Math.round(v * 32768); }); flacs[n] = [a.sampleRate, a.numberOfChannels, Buffer.from(x.buffer).toString('base64')]; }
  out[f] = { names: zip.names, flacs, packs: packs.map((p) => ({ name: p.name, sounds: p.sounds.map((s) => ({ name: s.name, zones: s.zones })), skipped: p.skipped })) };
}
console.log(JSON.stringify(out));'''

def library(t, root, out, run):
    """a factory library that lies somewhere else, whose set and wavetable two of the packs' sounds were waiting for"""
    lib, out2 = os.path.join(t, 'elsewhere', 'Factory Library'), out + '2'; W = 'wavetables/Made up'; low = v2((1, 'Hall'))
    keymap(lib, 'samples/sampler/Keys/Some Synth', 'Nobody', [('no', 'lokey=0 hikey=127 pitch_keycenter=60')], {'no': wav(tone(9000, 90, 4), 44100)})
    keymap(lib, 'samples/granular', 'Hall', [('other', 'lokey=0 hikey=127 pitch_keycenter=60')], {'other': wav(tone(9000, 90, 4), 44100)})
    put(os.path.join(lib, W, 'Two In One_2.wav'), wav(cycles(3), 44100))
    put(os.path.join(lib, 'some_wavetable_index.csv'), 'relative_path,file,block_index,uuid,wav_file\r\n%s/Two In One.equatorwavetable,x,1,%s,Two In One_2.wav\r\n' % (W, dash(TABLES['Locked']).lower()))
    for f, u, text in (('A/MPE/Glass', 'e1', low), ('A/Standard/Glass', 'e2', low), ('A/Standard/Only For Keys', 'e3', low), ('B/Standard/Hall Keys', 'e4', low), ('B/MPE/Glass', 'e5', v2((3, 'Nobody'))), ('../Preset Templates/Blank', 'e6', low)):
        put(os.path.join(lib, 'Presets', *f.split('/')) + '.equatorpreset', text.replace(' name="x"', ' uuid="%s"' % (u * 16)))
    r = run(os.path.join(HERE, 'openpacks.py'), root, out2, '--loose', lib + '=The Library', '--only', 'Equator2 packs', '--jobs', '2'); path = os.path.join(out2, 'Equator2 packs.zip')
    ok(r.returncode == 0 and os.path.exists(path), 'with a library that lies elsewhere: ' + ' '.join(x for x in r.stdout.split('\n') if 'play wavetables' in x).strip() + r.stderr[-300:])
    if not os.path.exists(path): return
    with zipfile.ZipFile(path) as f:
        names = f.namelist(); sets = dict(x.split(' ', 1) for x in f.read('glowsets.txt').decode().strip().split('\n')); tabs = dict(x.split(' ', 1) for x in f.read('glowtables.txt').decode().strip().split('\n'))
        md5 = f.read(tabs[TABLES['Locked']])[26:42] if TABLES['Locked'] in tabs else b''; man = f.read('The Library/The Library.manifest').decode()
    ok(sets.get(ID['Nobody']) == 'The Library/Equator2/Samples/Nobody/Nobody.sfz' and sets[ID['Hall']] == 'Alpha/Equator2/Samples/Hall/Hall.sfz' and not any('other' in n for n in names), "the set that nobody had is the library's; one that a pack has too is the pack's")
    ok(tabs.get(TABLES['Locked']) == 'The Library/Equator2/Wavetables/Two In One_2.flac' and md5 == hashlib.md5(wav(cycles(3), 44100)[44:]).digest(), 'and so is the wavetable, found through its one long list')
    ok([x.split('"')[0] for x in man.split(' name="')[2:]] == ['Glass', 'Only For Keys', 'Glass 2'], 'its presets: the 5D ones, and those for plain keys that have no 5D twin here or in a pack; no templates')

def covers_late(t, run):
    """pictures for packs that are on the phone already, in a zip of their own"""
    d = os.path.join(t, 'pictures'); os.makedirs(d)
    def draw(name, side): subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 'lavfi', '-i', 'color=c=teal:s=%dx%d' % (side, side), '-frames:v', '1', os.path.join(d, name)], check=True)
    draw('low-end.jpg', 1024); draw('air.jpg', 512); tool = os.path.join(HERE, 'covers.py'); to = os.path.join(d, 'Covers.zip'); r = run(tool, d)
    ok(r.returncode != 0 and 'air.jpg: 512 x 512' in r.stdout and not os.path.exists(to), 'covers: a picture of another size is said, and nothing is written')
    draw('air.jpg', 1024); put(os.path.join(d, 'covers.json'), json.dumps({'air': {'cover': 'air.jpg', 'colours': ['#112233', '#AABBCC'], 'style': 'x'}})); r = run(tool, d); z = zipfile.ZipFile(to); say = json.loads(z.read('glowpack.json'))
    ok(r.returncode == 0 and z.namelist()[0] == 'glowpack.json' and (say['kind'], say['covers']) == ('covers', {'air': {'cover': 'air.jpg', 'colours': ['#112233', '#AABBCC']}, 'low-end': {'cover': 'low-end.jpg'}}), 'covers: what it is stands first, and which pack each is for')
    ok(z.read('air.jpg') == open(os.path.join(d, 'air.jpg'), 'rb').read() and say['version'] > 0, 'covers: the pictures as they were, and a newer one later has a higher version')

def own_library(t, run):
    """a library of one's own (library.py): three packs that share a sound, single recordings, wavetables, kits, modules"""
    lib, lists, out = (os.path.join(t, x) for x in ('library', 'lists', 'libzips')); src = os.path.join(t, 'originals'); T = {k: [] for k in ('set_ids', 'wavetable_ids', 'preset_map', 'sample_map')}
    def sound(p, name, i, x, more='loop_mode=no_loop', bad=None):
        f = os.path.join(lib, p); put(os.path.join(f, name + '.sfz'), '<region> sample=samples/%s/s001.wav\nlokey=0 hikey=127 pitch_keycenter=60 %s\n' % (name, more)); put(os.path.join(f, 'samples', name, 's001.wav'), wav(x, 44100, bad))
        if i: T['set_ids'].append((i, p[:5], name + '.sfz'))
        T['sample_map'].append((p[:5], name, 'samples/%s/s001.wav' % name, 'C:\\of\\old\\Ahh C3.wav'))
        return dict(id='s', name=name, sfz=name + '.sfz')
    def preset(p, n, name, text, two=True):
        f = os.path.join(src, p, name + ('.equatorpreset.json' if n == 1 else '.json')); put(re.sub(r'(\.equatorpreset)?\.json$', '.equatorpreset', f), text); T['preset_map'].append((p[:5], 'p%d' % n, name, 'synth2' if two else 'synth1', f)); return dict(id='p%d' % n, name=name, file='presets/p%d.json' % n)
    def tab(p, n, name, ids, x):
        put(os.path.join(lib, p, 'wavetables', 'wt%d.wav' % n), wav(x, 44100)); T['wavetable_ids'] += [(i, p[:5], 'wavetables/wt%d.wav' % n) for i in ids]; return dict(id='w%d' % n, name=name, file='wavetables/wt%d.wav' % n)
    hall, low = tone(9000, 90, 4), tone(9000, 300, 6); A, B, C = 'MP-01 Air', 'MP-02 Bells: More', 'MP-03 Rest'; B = B.replace(':', '')
    put(os.path.join(lib, A, 'pack.json'), json.dumps(dict(id='MP-01', name='Air', sounds=[sound(A, 'Hall', ID['Hall'], hall), sound(A, 'Choir', ID['Choir'], tone(40000, 200))], wavetables=[tab(A, 1, 'Open', [TABLES['Open'], TABLES['Loud']], cycles(3))],
        presets=[preset(A, 1, 'Both', v2((1, 'Hall'), (1, 'Low'))), preset(A, 2, 'Wave (Standard)', v2((0, None), (0, None), waves=table(TABLES['Loud'], TABLES['Odd']))), preset(A, 3, 'By name', v2((0, None), (0, None), waves=table('digital_7', 'Odd')))])))
    put(os.path.join(lib, B, 'pack.json'), json.dumps(dict(id='MP-02', name='Bells: More', sounds=[sound(B, 'Hall', ID['Hall'], hall), sound(B, 'Low', ID['Low'], low), sound(B, 'Old', ID['Old'], low), sound(B, 'Static', ID['Static'], low, bad=np.random.default_rng(2).integers(0, 256, 18000, dtype='u1').tobytes())],
        wavetables=[tab(B, 1, 'Same', [], cycles(3)), tab(B, 2, 'Odd', [TABLES['Odd']], cycles(4))],
        presets=[preset(B, 1, 'One Of Before', v1('Hall', 'a1' * 16), False), preset(B, 2, 'Lost', v2((1, 'Nobody'))), preset(B, 3, 'By Name', v2((1, 'Old')).replace(dash(ID['Old']), dash('9' * 32)).replace('Old as it was called', 'old')), preset(B, 4, 'Broken', v2((1, 'Static')))])))
    put(os.path.join(lib, C, 'pack.json'), json.dumps(dict(id='MP-03', name='Rest', sounds=[sound(C, 'Hall', ID['Hall'], tone(40000, 200) * .5), sound(C, 'Basement', ID['Low'], low)],
        presets=[preset(C, 1, 'By A Copy', v2((1, 'Low')).replace(dash(ID['Low']), dash('8' * 32)).replace('Low as it was called', 'basement'))], extras=[dict(id='x1', name='Thud', file='samples/x1.wav')], modules=[dict(id='m1', name='Room', kind='effect', file='modules/m1.json'), dict(id='m2', name='Bad', kind='effect', file='modules/m2.json')], kits=[dict(id='k1', name='Kit', folder='samples/Kit')])))
    put(os.path.join(lib, C, 'samples', 'x1.wav'), wav(low, 44100)); put(os.path.join(lib, C, 'modules', 'm1.json'), json.dumps(dict(kind='effect', name='Room\tof\none', data={'@categoryId': '8', '@version': '2.0.7', 'PARAM': [{'@id': 'Reverb Size', '@value': '0.25'}]}))); put(os.path.join(lib, C, 'modules', 'm2.json'), '{}'); put(os.path.join(lib, C, 'samples', 'Kit', 'p01.wav'), wav(low, 44100)); put(os.path.join(lib, C, 'renders.json'), json.dumps({'Kit': dict(folder='samples/Kit', pads=[dict(pad=1, part='Kick', file='p01.wav')])}))
    for n, h in (('set_ids', 'id,pack_id,sfz'), ('wavetable_ids', 'id,pack_id,file'), ('preset_map', 'pack_id,preset_id,new_name,engine,source_file'), ('sample_map', 'pack_id,sound,new_sample,source_sample')): put(os.path.join(lists, n + '.csv'), b'\xef\xbb\xbf' + '\r\n'.join([h] + [','.join(r) for r in T[n]]).encode())
    r = run(os.path.join(HERE, 'library.py'), lib, lists, '--check')
    ok(r.returncode == 0 and '3 packs; 8 presets, 5 with all they play; 9 sounds, 6 to pack; 3 wavetables, 2 to pack' in r.stdout and all(x in r.stdout for x in ('sound Static: scrambled', 'preset Lost: nobody', 'preset Broken: nobody', 'preset By name: nobody')) and not os.path.exists(out), "a library of one's own, looked at: " + r.stdout.split('\n')[0] + r.stderr[-400:])
    own = os.path.join(t, 'own waves'); put(os.path.join(own, 'digital_7.wav'), wav(cycles(1), 44100)); BY = [(x.encode().hex() + '0' * 32)[:32] for x in ('odd', 'digital7')]
    r = run(os.path.join(HERE, 'library.py'), lib, lists, out, '--noise', os.path.join(t, 'noise'), '--jobs', '2', '--waves', own); zips = [os.path.join(out, x + '.zip') for x in (A, B, C)]
    ok(r.returncode == 0 and all(map(os.path.exists, zips)), 'a zip a pack ' + r.stderr[-400:])
    if r.returncode: return
    f = [zipfile.ZipFile(z) for z in zips]; lines = lambda k, n: dict(x.split(' ', 1) for x in f[k].read(n).decode().strip().split('\n')) if n in f[k].namelist() else {}
    ok(lines(0, 'glowsets.txt') == {ID['Choir']: 'Sounds/Choir/Choir.sfz'} and lines(0, 'glowneeds.txt') == {ID['Hall']: B, ID['Low']: B, TABLES['Odd']: B, BY[0]: B, BY[1]: 'Built-in Waves'} and lines(0, 'glowtables.txt') == {TABLES['Open']: 'Wavetables/Open.flac', TABLES['Loud']: 'Wavetables/Open.flac'}, 'what a pack plays of another is named with its zip; one wave of two ids lies there once')
    ok(lines(1, 'glowsets.txt') == {ID['Low']: 'Sounds/Low/Low.sfz', ID['Old']: 'Sounds/Old/Old.sfz', '9' * 32: 'Sounds/Old/Old.sfz', '8' * 32: 'Sounds/Low/Low.sfz', ID['Hall']: 'Sounds/Hall/Hall.sfz'} and not lines(1, 'glowneeds.txt') and lines(1, 'glowtables.txt') == {TABLES['Odd']: 'Wavetables/Odd.flac', BY[0]: 'Wavetables/Odd.flac'}, 'an Equator preset has its set beside it, and an id nobody has is found by its name')
    ok('Sounds/Hall/Hall.sfz' in f[2].namelist() and not lines(2, 'glowsets.txt') and 'Modules/m1.json' in f[2].namelist() and f[1].read('Bells_ More/Equator2/Presets/p2.equatorpreset').decode() == v2((1, 'Nobody')), 'another sound under the same id is there by its name; presets are the originals')
    ok(f[2].read('glowmodules.txt').decode() == 'module\tm1\teffect\tRoom of one\nslot\t1\t8\t1\nset\tRoom Reverb Damping\t0.5\nset\tRoom Reverb Delay\t0\nset\tRoom Reverb Size\t0.25\nset\tRoom Reverb Dry / Wet\t0.5\n', 'an effect is listed by today\'s names, with what its format left out; a broken one is not')
    ok(lines(2, 'glowneeds.txt') == {'8' * 32: B} and not any('Basement' in n for n in f[2].namelist()), 'a preset that names a copy that is not packed is sent to the one that is')
    ends = [int((re.search(r'loop_end=(\d+)', f[k].read('Sounds/Hall/Hall.sfz').decode()) or [0, 0])[1]) for k in (1, 2)]
    ok(ends[0] < 9000 < ends[1] < 40000, 'two sounds of one id have each a loop found in their own samples (they end at %d and %d)' % tuple(ends))
    ok('loop_start=4000 loop_end=35999' in f[0].read('Sounds/Choir/Choir.sfz').decode(), "a lost loop is taken from NOISE by the sample's old name")
    [x.close() for x in f]
    with zipfile.ZipFile(os.path.join(out, 'Built-in Waves.zip')) as z: ok(z.read('glowtables.txt').decode() == BY[1] + ' Wavetables/digital_7.flac\n', "a wave of the synth's own, called by its name, lies in a zip of its own")
    n = subprocess.run(['node', '--input-type=module', '-e', PAGES.replace('ROOT', pathlib.Path(HERE).parents[1].as_uri()), *zips], capture_output=True, text=True); P = [[(p['name'], [s['name'] for s in p['sounds']]) for p in z['packs']] for z in json.loads(n.stdout).values()] if not n.returncode else n.stderr[-400:]
    ok(not n.returncode and P[1][0] == ('Bells: More', ['One Of Before', 'By Name']) and sorted(P[1][1][1]) == ['Hall', 'Low', 'Old'] and sorted(s for p in P[2] for s in p[1]) == ['Hall', 'Kit', 'Thud'], "the apps' reader finds the presets, every sound by itself, and the kit: %s" % (P,))
    own_packs(t, run, zips); old_waves(t, run, zips); checked(t, run, zips)

def own_packs(t, run, zips):
    """packs of one's own out of the library's zips: what shares a set, what is complete, what is said of the rest"""
    jpeg = lambda w, h: b'\xff\xd8\xff\xe0\0\x10JFIF' + bytes(10) + b'\xff\xc0\0\x11\x08' + struct.pack('>HH', h, w) + bytes(12) + b'\xff\xd9'
    d = os.path.join(t, 'own'); out = os.path.join(d, 'out'); put(os.path.join(d, 'a.jpg'), jpeg(1024, 1024)); put(os.path.join(d, 'b.jpg'), jpeg(900, 1024))
    put(os.path.join(d, 'packs.csv'), 'id,name,line,version,colour1,colour2,cover\none,First & Last,"Low, and lower",2,#112233,#445566,a.jpg\ntwo,Second,,1,#112233,nothing,b.jpg\nNo Id,Third,,,,,\n')
    names = [os.path.basename(z) for z in zips]; A, B, C = names[:3]
    row = lambda zip, name, pack, kind, engine, more='': '%s,"%s",%s,%s,%s,warm; low,12,%s\n' % (zip, name, pack, kind, engine, more)
    put(os.path.join(d, 'roster.csv'), '\ufeffzip,name,pack,category,engine,tags,memory_mb,shown\n' + row(A, 'Both', 'one', 'Pads', 'Equator2') + row(B, 'By Name', 'one', 'bass', 'Equator2', 'Old Friend') + row(A, 'Choir', 'one', 'Voices', 'Samples')
        + row(B, 'One Of Before', 'two', 'Keys', 'Equator') + row(C[:-4], 'Kit', 'two', 'Drums', 'Kit') + row(B, 'Lost', 'two', 'Keys', 'Equator2') + row(B, 'Nobody', 'two', 'Keys', 'Equator2') + row(A, 'Both', 'two', 'Kazoo', 'Equator2') + row(A, 'Both', '', 'Pads', 'Equator2'))
    args = [os.path.join(HERE, 'ownpacks.py'), os.path.join(d, 'roster.csv'), os.path.join(d, 'packs.csv'), os.path.dirname(zips[0])]
    r = run(*args, '--check'); ok(r.returncode == 0 and not os.path.exists(out) and all(x in r.stdout for x in ('No Id', 'pack two: its colours', 'Lost: left out, nobody has 1', 'Nobody: it is not in that zip', "no category 'Kazoo'", 'its cover is 900 x 1024')), "own packs: what is wrong with a list is said " + r.stdout + r.stderr[-400:])
    put(os.path.join(d, 'shapes.json'), json.dumps({'one/Choir': [[7] * 40] * 7}).encode()); r = run(*args, out, '--shapes', os.path.join(d, 'shapes.json')); made = sorted(os.listdir(out)) if r.returncode == 0 else []
    shared = 'shared-' + re.sub('[^a-z0-9]+', '-', B[:-4].lower()).strip('-')
    ok(made == sorted(['First & Last.zip', 'Second.zip', shared + '.zip']), 'a zip a pack, and one for the sets that two of them play: ' + ', '.join(made) + r.stderr[-400:])
    if len(made) != 3: return
    z = {n: zipfile.ZipFile(os.path.join(out, n)) for n in made}; say = {n: json.loads(f.read('glowpack.json')) for n, f in z.items()}; one, two, both = say['First & Last.zip'], say['Second.zip'], say[shared + '.zip']
    ok([i.filename for i in z['First & Last.zip'].infolist()[:2]] == ['glowpack.json', 'cover.jpg'] and z['First & Last.zip'].infolist()[0].compress_type == 0, 'what it is stands first, as it is')
    ok((one['id'], one['name'], one['line'], one['version'], one['kind'], one['needs'], one['cover']) == ('one', 'First & Last', 'Low, and lower', 2, 'sounds', [shared], 'cover.jpg') and both['kind'] == 'samples' and not both['sounds'] and two['needs'] == [shared], 'and says what the pack is and needs')
    ok([(s['id'], s['category'], s['engine'], s['tags'], s['memory_mb']) for s in one['sounds']] == [('one/Both', 'Pads', 'Equator2', ['warm', 'low'], 12), ('one/Old Friend', 'Bass', 'Equator2', ['warm', 'low'], 12), ('one/Choir', 'Voices', 'Samples', ['warm', 'low'], 12)], 'its sounds in their order, by the names they get')
    ids = {n: dict(l.split(' ', 1) for l in f.read('glowsets.txt').decode().split('\n') if l) if 'glowsets.txt' in f.namelist() else {} for n, f in z.items()}; have = lambda n: {**ids[n], **ids[shared + '.zip']}
    ok([s.get('shape') for s in one['sounds']] == [None, None, [[7] * 40] * 7], 'and the picture of the one that has one')
    ok(ID['Hall'] in ids[shared + '.zip'] and ID['Hall'] not in ids['First & Last.zip'] and not ids['Second.zip'] and ID['Low'] in ids['First & Last.zip'], 'a set of two packs lies in the shared one alone, a set of one pack with it')
    asked = {n: [i.lower() for p in f.namelist() if p.endswith('.equatorpreset') for i, _ in op.asks(f.read(p).decode())[1]] for n, f in z.items()}
    ok(all(i in have(n) for n in z for i in asked[n]) and sum(map(len, asked.values())) == 4, 'every set that a preset plays is in its pack or in the one it needs')
    ok(all(p in f.namelist() for n, f in z.items() for p in ids[n].values()) and all(f.testzip() is None for f in z.values()), 'and where the list says')
    lib = zipfile.ZipFile(os.path.join(os.path.dirname(zips[0]), B)); hall = ids[shared + '.zip'][ID['Hall']]; lie = lambda f, sfz: {x.split('/')[-1]: f.read(x) for x in f.namelist() if x.startswith(sfz.rsplit('/', 1)[0] + '/')}
    ok(lie(z[shared + '.zip'], hall) == lie(lib, 'Sounds/Hall/Hall.sfz') and len(lie(lib, 'Sounds/Hall/Hall.sfz')) > 1, 'its samples to the last bit')
    lib.close(); [f.close() for f in z.values()]
    n = subprocess.run(['node', '--input-type=module', '-e', PAGES.replace('ROOT', pathlib.Path(HERE).parents[1].as_uri()), *[os.path.join(out, x) for x in made]], capture_output=True, text=True); P = {os.path.basename(k): {p['name']: [s['name'] for s in p['sounds']] for p in v['packs']} for k, v in json.loads(n.stdout or '{}').items()}
    ok(n.returncode == 0 and 'two' in P['Second.zip'] and ['Kit'] in P['Second.zip'].values() and sorted(s for v in P['First & Last.zip'].values() for s in v) == ['Choir', 'Old Friend'], "and the apps' reader finds them " + str(P) + n.stderr[-300:])

def old_waves(t, run, zips):
    """an Equator (1) preset calls the synth's own waves by number: they go into its pack, or the preset stays out and one hears why"""
    d = os.path.join(t, 'old'); lib = os.path.join(d, 'lib'); out = os.path.join(d, 'out'); head = '<SoundPack name="Old">\n%s</SoundPack>\n'
    def old(*waves): return '<EQUATOR_PRESET version="1.9.1" uuid="%s" tags="Lead">' % ('c3' * 16) + ''.join('<PARAM id="OSC %dEnabled" value="%d"/><PARAM id="OSC %dLevel" value="0.5"/><PARAM id="OSC %dWaveform" value="%d"/><PARAM id="OSC %dFilter 1" value="1"/>' % (k, on, k, k, n, k) for k, (on, n) in enumerate(waves, 1)) + \
        ''.join('<PARAM id="%s" value="%s"/>' % x for x in (('Filter 1Enabled', 1), ('Filter 1CutOff', 1), ('Input 1 to Output', 1), ('Amp EnvelopeSustain', 1), ('Amp EnvelopeLevel', 0.5))) + '<MODMATRIX><CONNECTION source="Amp Envelope:0" dest="Oscillator Level:0" weight="1" mapping="0"/></MODMATRIX></EQUATOR_PRESET>'
    made = {'Seventh': old((1, 11), (1, 1), (0, 12)), 'Eighth': old((1, 12)), 'Plain': old((1, 4))}
    os.makedirs(lib); shutil.copy(os.path.join(os.path.dirname(zips[0]), 'Built-in Waves.zip'), lib)
    with zipfile.ZipFile(os.path.join(lib, 'Old.zip'), 'w') as z:
        for n, x in made.items(): z.writestr('Old/Equator/Presets/%s.equatorpreset' % n, x)
        z.writestr('Old/Old.manifest', head % ''.join('<Preset engine="Equator" name="%s" path="Equator/Presets/%s.equatorpreset"/>\n' % (n, n) for n in made))
    put(os.path.join(d, 'packs.csv'), 'id,name,line,version,colour1,colour2,cover\none,One,,1,#112233,#445566,\n'); put(os.path.join(d, 'roster.csv'), 'zip,name,pack,category,engine\n' + ''.join('Old,%s,one,Leads,Equator\n' % n for n in made))
    r = run(os.path.join(HERE, 'ownpacks.py'), os.path.join(d, 'roster.csv'), os.path.join(d, 'packs.csv'), lib, out)
    ok(r.returncode == 0 and 'Eighth: left out' in r.stdout and 'digital_8' in r.stdout and 'Built-in Waves.zip' in r.stdout and 'Seventh: ' not in r.stdout, "an old preset's wave that nobody has is named: " + r.stdout.strip().replace('\n', ' | ')[-300:] + r.stderr[-400:])
    with zipfile.ZipFile(os.path.join(out, 'One.zip')) as z:
        have = dict(l.split(' ', 1) for l in z.read('glowtables.txt').decode().split('\n') if l) if 'glowtables.txt' in z.namelist() else {}
        ok([s['name'] for s in json.loads(z.read('glowpack.json'))['sounds']] == ['Seventh', 'Plain'] and list(have) == [(b'digital7'.hex() + '0' * 32)[:32]] and all(p in z.namelist() for p in have.values()), 'and the one that is there goes with it: %s' % have)
    if not (shutil.which('clang') and shutil.which('clang++')): return
    for folder, want in ((out, {}), (lib, {'Eighth'})):
        r = run(os.path.join(HERE, 'soundcheck.py'), folder, folder + ' checked', '--jobs', '1')
        with open(os.path.join(folder + ' checked', 'sounds.csv'), encoding='utf-8') as f: got = list(csv.DictReader(f))
        heard = {s['name'] for s in got if s['preset'] == '1' and not s['wrong'] and not s['instead']}; lost = {s['name'] for s in got if s['preset'] == '1' and (s['wrong'] or s['instead'])}
        ok(heard >= {'Seventh', 'Plain'} and lost == set(want), 'played by the engine: %s as they were made, %s not' % (sorted(heard), sorted(lost)))

def checked(t, run, zips):
    """every sound of a library played by the apps' engine: what does not play, two that are one, and the list filled in"""
    if not (shutil.which('clang') and shutil.which('clang++')): return print('--   soundcheck: no clang here')
    d = os.path.join(t, 'check'); lib = os.path.dirname(zips[0]); names = [os.path.basename(z) for z in zips]; A, B, C = names[:3]
    put(os.path.join(d, 'roster.csv'), 'zip,name,pack,shown\n%s,Choir,one,\n%s,Kit,two,My Kit\n%s,Nobody,two,\n' % (A, C, B))
    r = run(os.path.join(HERE, 'soundcheck.py'), lib, os.path.join(d, 'all'), '--jobs', '2'); ok(r.returncode == 0, 'soundcheck plays a whole library: ' + (r.stdout.split('\n')[0] if r.returncode == 0 else r.stdout[-300:] + r.stderr[-900:]))
    if r.returncode: return
    with open(os.path.join(d, 'all', 'sounds.csv'), encoding='utf-8') as f: all_ = {(s['zip'], s['name']): s for s in csv.DictReader(f)}
    ok(float(all_[(A, 'Choir')]['peak']) > 0.01 and float(all_[(A, 'Choir')]['memory_mb']) > 0 and all_[(C, 'Kit')]['kit'] == '1' and not all_[(A, 'Choir')]['wrong'], 'and says what each is like')
    r = run(os.path.join(HERE, 'soundcheck.py'), lib, os.path.join(d, 'some'), '--roster', os.path.join(d, 'roster.csv'), '--jobs', '2')
    with open(os.path.join(d, 'some', 'roster.csv'), encoding='utf-8') as f: got = list(csv.DictReader(f))
    shapes = json.load(open(os.path.join(d, 'some', 'shapes.json'), encoding='utf-8'))
    ok('Nobody is not in that zip' in r.stdout and [bool(x['memory_mb']) for x in got] == [True, True, False] and sorted(shapes) == ['one/Choir', 'two/My Kit'] and all(len(s) == 7 and {len(x) for x in s} == {40} and max(map(max, s)) == 99 for s in shapes.values()), 'a list of picked sounds comes back with what they take, and their pictures')
    put(os.path.join(d, 'twice', 'a.zip'), open(zips[0], 'rb').read()); put(os.path.join(d, 'twice', 'b.zip'), open(zips[0], 'rb').read())
    run(os.path.join(HERE, 'soundcheck.py'), os.path.join(d, 'twice'), os.path.join(d, 'pairs'), '--jobs', '1')
    with open(os.path.join(d, 'pairs', 'twins.csv'), encoding='utf-8') as f: ok(any((x['name'], x['name2'], x['zip'], x['zip2'], x['apart_db']) == ('Choir', 'Choir', 'a.zip', 'b.zip', '0.00') for x in csv.DictReader(f)), 'and two sounds that are one are told')

def main():
    with tempfile.TemporaryDirectory() as t:
        root, out, noise = os.path.join(t, 'packs'), os.path.join(t, 'out'), os.path.join(t, 'noise')
        rng = np.random.default_rng(1); R = 44100
        # two Equator2 packs that share their sets, a set of static, sets that lost their loops, one that rings out
        hall = tone(30000, 100, ch=2, rate=48000)
        keymap(root, 'Alpha/Equator2/Samples', 'Hall', [('hall one', 'lokey=0 hikey=127 pitch_keycenter=60 loop_mode=loop_continuous loop_start=5000 loop_end=25001')], {'hall one': wav(hall, 48000)})   # (a frame longer than its whole turns)
        keymap(root, 'Alpha/Equator2/Samples', 'Static', [('noise', 'lokey=0 hikey=127')], {'noise': wav(hall, R, rng.integers(0, 256, 80000, dtype='u1').tobytes())})
        keymap(root, 'Beta/Beta/Equator2/Samples', 'Low', [('low %d' % k, 'lokey=0 hikey=127 pitch_keycenter=36 seq_length=2 seq_position=%d loop_mode=one_shot' % k) for k in (1, 2)], {'low %d' % k: wav(tone(9000 + k, 300, 6), R) for k in (1, 2)})
        keymap(root, 'Beta/Beta/Equator2/Samples', 'Organ', [('organ', 'lokey=0 hikey=127 pitch_keycenter=60 loop_mode=no_loop')], {'organ': wav(tone(2 * R, 168), R)})
        keymap(root, 'Beta/Beta/Equator2/Samples', 'Bell', [('bell', 'lokey=0 hikey=127 pitch_keycenter=60 loop_mode=no_loop')], {'bell': wav(tone(2 * R, 168, 1.6) * (1 + .2 * np.sin(np.arange(2 * R) / 3000.)), R)})
        pack(root, 'Alpha', {'Hall Keys': ('2', v2((1, 'Hall')), ''), 'Hall And Low': ('2', v2((1, 'Hall'), (1, 'Low')), ''), 'Grains': ('2', v2((3, 'Low')), ''), 'Broken': ('2', v2((1, 'Static')), ''), 'Lost': ('2', v2((1, 'Nobody')), ''), 'Wave': ('2', v2((0, None), (0, None), (0, None), waves=table(TABLES['Open'], dash(TABLES['Loud']), 'sawtooth')), ''),
            'Waves And Hall': ('2', v2((1, 'Hall'), (0, None), waves=table(TABLES['Unasked'], TABLES['Open'])), ''), 'Locked Wave': ('2', v2((0, None), (0, None), waves=table(TABLES['Locked'], TABLES['Static'])), ''), 'Odd Wave': ('2', v2((0, None), waves=table(TABLES['Odd'])), '')})
        # its open wavetables, with the list that says their ids: one as loud as can be, one no preset asks for (a source
        # that samples names it), one that is no whole number of waves, one of static, one whose file is not there
        T = os.path.join(root, 'Alpha/Equator2/Samples/Wavetables-WAV'); tabs = {'Open': cycles(5), 'Loud': saws(256), 'Unasked': cycles(2), 'Odd': cycles(3)[:-7]}
        for n, x in tabs.items(): put(os.path.join(T, n + ' Table.wav'), wav(x, R))
        ok(op.evenness(os.path.join(T, 'Loud Table.wav'), op.wav_head(os.path.join(T, 'Loud Table.wav'))) is None, "(the loud wavetable's bytes are as even as static's: told apart by its neighbours)")
        put(os.path.join(T, 'Static Table.wav'), wav(cycles(8), R, rng.integers(0, 256, 8 * 4096, dtype='u1').tobytes()))
        put(os.path.join(T, 'index.csv'), b'\xef\xbb\xbfwav,source,category,id\r\n' + ''.join('%s Table.wav,"a, b",Made up,%s\r\n' % (n, i) for n, i in TABLES.items()).encode())
        # a sound whose bytes are spread as evenly as static's, and which is none: a ramp at full level, up and down
        ramp = np.abs((np.arange(60000) * 7 / 1300.) % 2 - 1) * 2 - 1
        keymap(root, 'Beta/Beta/Equator2/Samples', 'Ramp', [('ramp', 'lokey=0 hikey=127 pitch_keycenter=60 loop_mode=one_shot')], {'ramp': wav(ramp, R)})
        pack(root, 'Beta', {'Organ': ('2', v2((1, 'Organ')), ''), 'Bell': ('2', v2((1, 'Bell')), ''), 'Ramp': ('2', v2((1, 'Ramp')), '')})
        # an Equator pack, whose choir has its loop in a NOISE pack still; presets that lie loose; a folder that is no pack
        keymap(root, 'Gamma/Equator/Samples', 'Choir', [('Ahh C3', 'lokey=0 hikey=127 pitch_keycenter=48 loop_mode=no_loop')], {'Ahh C3': wav(tone(40000, 200), R)})
        keymap(root, 'Gamma/Equator/Samples', 'Old', [('old', 'lokey=0 hikey=127 pitch_keycenter=60')], {'old': wav(tone(20000, 90, 3), R)})
        pack(root, 'Gamma', {'Ahhs': ('', v1('Choir', 'a1' * 16), ' uuid="%s" colours="Colours/One.colours"' % ('a1' * 16)), 'By Name': ('', v1('Old', 'b2' * 16), '')}, '<CoverArt path="CoverArt/front.png"/>\n')
        put(os.path.join(root, 'Gamma', 'Colours', 'One.colours'), '<Colours><Colour argb="ff112233"/></Colours>'); put(os.path.join(root, 'Gamma', 'CoverArt', 'front.png'), b'a picture')
        put(os.path.join(root, 'Loose Ones', 'A', 'Ahhs.equatorpreset'), v1('Choir', 'a1' * 16)); put(os.path.join(root, 'Loose Ones', 'A', 'New.equatorpreset'), v1('Choir', 'c3' * 16)); put(os.path.join(root, 'Loose Ones', 'B', 'New.equatorpreset'), v1('Factory', 'd4' * 16))
        keymap(root, 'Loose Ones/Samples', 'Factory', [('f', 'lokey=0 hikey=127 pitch_keycenter=60')], {'f': wav(tone(9000, 70, 4), R)})
        keymap(root, 'Tools of somebody/Samples', 'Old', [('trap', 'key=60')], {'trap': wav(tone(9000, 90), R)})
        os.makedirs(noise)
        with zipfile.ZipFile(os.path.join(noise, 'n.zip'), 'w') as z:
            z.writestr('N/Choir/Choir.uuid', ID['Choir']); z.writestr('N/Choir/Choir.sfz', '<group> loop_mode=loop_continuous\n<region> sample=Ahh C3.flac loop_start=4000 loop_end=36000\n')
        # where a loop ends, of the number its .sfz gives: the first frame no longer played, but never past the last frame
        x = np.round(tone(30000, 100) * 32767).astype('<i2').reshape(-1, 1); y = np.round(rng.normal(0, 4000, 30000)).astype('<i2').reshape(-1, 1)
        ok(op.loop_last(x, 5000, 25000) == (24999, None) and op.loop_last(x, 5000, 25001) == (25000, 24999) and op.loop_last(x, 5000, 24999) == (24998, 24999), 'a loop ends the frame before its number; one that is a frame off stays so, and the end that fits is told')
        ok(op.loop_last(y, 5000, 25000) == (24999, None), 'one whose ends say nothing: no other is told')
        x1 = np.round(tone(30001, 100) * 32767).astype('<i2').reshape(-1, 1)
        ok(op.loop_last(x, 5000, 29999) == op.loop_last(x, 5000, 30000) == op.loop_last(x1, 5000, 30000) == op.loop_last(y, 5000, 29999) == (29999, None), 'one whose number is the last frame, where the .sfz cut it: that frame, or the one before where that fits')
        run = lambda *a: subprocess.run([sys.executable, *a], capture_output=True, text=True)
        loops = os.path.join(t, 'loops.json')

        r = run(os.path.join(HERE, 'openpacks.py'), root, '--check', '--loose', 'Loose Ones=Loose')
        ok(r.returncode == 0 and 'left out: 1 sets of Alpha: scrambled data, not sound' in r.stdout and r.stdout.count('left out: 1 sets') == r.stdout.count('sets of') == 1 and not os.path.exists(out), 'what is there: the set of static is named (and not a loud ramp, whose bytes are as even), and nothing is written')
        ok('4 packs, 16 presets, 9 sample sets' in r.stdout, 'each preset once (its twin for plain keys is not another), and a folder without a manifest is not looked into: ' + r.stdout.split('\n')[0] + r.stderr[-300:])
        ok(all('the wavetable %s Table of Alpha: %s' % w in r.stdout for w in (('Odd', 'not whole waves of 2048 samples'), ('Static', 'scrambled data, not sound'), ('Locked', 'missing, or no 16-bit .wav'))) and r.stdout.count('left out: the wavetable') == 3 and
           '4 play wavetables: 2 of the 5 they ask for are here; 8 presets have all their samples and wavetables, 2 lack only a wavetable' in r.stdout, 'its wavetables: the three that are none are named, and what the presets lack is counted: ' + ' '.join(x for x in r.stdout.split('\n') if 'play wavetables' in x).strip())
        r = run(os.path.join(HERE, 'putloops.py'), root, loops, '--noise', noise, '--jobs', '2'); L = json.load(open(loops)) if r.returncode == 0 else {}
        ok(set(L) == {ID['Organ'], ID['Choir']}, 'lost loops: the organ and the choir get one; what has a loop, plays once or rings out does not' + r.stderr[-300:])
        ok(L.get(ID['Choir'], {}).get('Ahh C3.wav', [0])[:3] == [4000, 35999, 0], "the choir's is NOISE's own, its end counted our way")
        s, e, fade = (L.get(ID['Organ'], {}).get('organ.wav') or [0, 0, 1])[:3]
        ok(s and (e + 1 - s) % 168 == 0 and fade == 0 and e - s > R // 2, 'the organ\'s is found in its sound: whole turns of it (%d), over %.1f s, with nothing to fade' % ((e + 1 - s) // 168, (e - s) / R))

        r = run(os.path.join(HERE, 'openpacks.py'), root, out, '--loops', loops, '--loose', 'Loose Ones=Loose', '--jobs', '2')
        zips = sorted(f for f in os.listdir(out) if f.endswith('.zip')) if r.returncode == 0 else []
        ok(zips == ['Equator2 packs.zip', 'Gamma & Co.zip', 'Loose.zip'] and not any(f.endswith('.part') for f in os.listdir(out)), 'a zip for all the Equator2 packs, and one for each other: ' + ', '.join(zips) + r.stderr[-300:])
        n = subprocess.run(['node', '--input-type=module', '-e', PAGES.replace('ROOT', pathlib.Path(HERE).parents[1].as_uri()), *[os.path.join(out, z) for z in zips]], capture_output=True, text=True)
        ok(n.returncode == 0, "the pages' reader reads them " + n.stderr[-400:])
        if n.returncode or len(zips) != 3: return
        two, gamma, loose = json.loads(n.stdout).values()
        P = {p['name']: p for p in two['packs']}; S = {s['name']: s for p in two['packs'] + gamma['packs'] + loose['packs'] for s in p['sounds']}; why = {k['name']: k['why'] for k in P['Alpha & Co']['skipped']}
        ok(sorted(P) == ['Alpha & Co', 'Beta & Co'] and {'Hall Keys', 'Hall And Low', 'Organ', 'Bell', 'Ramp', 'Ahhs', 'By Name', 'New', 'New 2'} == set(S), 'they find every sound that is all samples: ' + ', '.join(sorted(S)))
        ok('not in this pack' in why['Broken'] and 'not in this pack' in why['Lost'] and 'Equator2 engine' in why['Grains'] and 'Equator2 engine' in why['Wave'], 'and say of the others why not')
        ok(sum(x.endswith('.sfz') for x in two['names']) == 5 and len(set(two['names'])) == len(two['names']) and not any('Static' in x or 'noise' in x for x in two['names']), 'a set that two packs play lies in the zip once, the static not at all')
        ok([p['name'] for p in loose['packs']] == ['Loose'] and len(loose['packs'][0]['sounds']) == 2, 'the loose presets: only those no pack has, two of one name told apart')
        ok('Gamma/CoverArt/front.png' in gamma['names'] and 'Gamma/Colours/One.colours' in gamma['names'], 'a pack keeps its picture and its colours')
        z = {k: S[k]['zones'][0] for k in S}
        with zipfile.ZipFile(os.path.join(out, zips[0])) as f: said = f.read('Alpha/Equator2/Samples/Hall/Hall.sfz').decode()
        ok((z['Hall Keys']['ls'], z['Hall Keys']['le']) == (5000, 25001) and 'loop_end=25000\n// (a smoother turn than the original\'s: loop_end=24999)\n' in said, 'a loop goes round as in the original, and a smoother end is told in a comment, which the reader passes over')
        ok((z['Ahhs']['ls'], z['Ahhs']['le']) == (4000, 36000) and (z['Organ']['ls'], z['Organ']['le']) == (s, e + 1) and z['Bell']['ls'] is None, 'the lost loops are in their zones')
        import base64
        wt = {n: two['flacs'].pop(n) for n in list(two['flacs']) if '/Wavetables/' in n}
        with zipfile.ZipFile(os.path.join(out, zips[0])) as f: said = f.read('glowtables.txt').decode(); rest = [z for z in zips[1:] if 'glowtables.txt' in zipfile.ZipFile(os.path.join(out, z)).namelist()]
        ok(not rest and said == ''.join(sorted('%s Alpha/Equator2/Wavetables/%s Table.flac\n' % (TABLES[n], n) for n in ('Open', 'Loud'))) and set(wt) == {l.split(' ', 1)[1] for l in said.strip().split('\n')}, 'the two open wavetables that presets play lie in the zip, and glowtables.txt says where: the loud one is no static, the one nobody asks for stays out')
        ok(all(v[:2] == [R, 1] and base64.b64decode(v[2]) == wav(tabs[n.split('/')[-1][:-11]], R)[44:] for n, v in wt.items()), 'and hold the .wav files to the last bit')
        flacs = {**two['flacs'], **gamma['flacs'], **{n: v for n, v in loose['flacs'].items() if '/Factory/' in n}}; same = good = 0
        for name, (rate, ch, x) in flacs.items():
            parts = name.replace('Beta/', 'Beta/Beta/').replace('Loose/Equator/', 'Loose Ones/').split('/'); w = os.path.join(root, *parts)[:-5] + '.wav'; h = op.wav_head(w)
            same += (rate, ch) == (h['rate'], h['ch']) and base64.b64decode(x) == op.pcm_of(w, h).tobytes()
            with zipfile.ZipFile(os.path.join(out, zips[0] if name in two['flacs'] else zips[1] if name in gamma['flacs'] else zips[2])) as f: b = f.read(name); how = f.getinfo(name).compress_type
            k = int.from_bytes(b[43:46], 'big') // 18; first = 46 + 18 * k; at = [struct.unpack('>QQH', b[46 + 18 * i:64 + 18 * i]) for i in range(k)]
            good += how == 0 and b[42] == 0x83 and k == -(-h['frames'] // at[0][2]) and all(b[first + o:first + o + 2] == b'\xff\xf8' and p == i * at[0][2] for i, (p, o, c) in enumerate(at)) and sum(c for p, o, c in at) == h['frames']
        ok(same == len(flacs) == 9, 'its samples, decoded by the pages, are the .wav files to the last bit (%d of %d)' % (same, len(flacs)))
        ok(good == len(flacs), 'and each has a seek point for every block of it')
        ids = dict(l.split(' ', 1) for l in zipfile.ZipFile(os.path.join(out, zips[0])).read('glowsets.txt').decode().strip().split('\n'))
        ok(ids == {ID['Hall']: 'Alpha/Equator2/Samples/Hall/Hall.sfz', ID['Low']: 'Beta/Equator2/Samples/Low/Low.sfz', ID['Organ']: 'Beta/Equator2/Samples/Organ/Organ.sfz', ID['Bell']: 'Beta/Equator2/Samples/Bell/Bell.sfz', ID['Ramp']: 'Beta/Equator2/Samples/Ramp/Ramp.sfz'}, 'glowsets.txt says where each set lies')
        before = {f: os.stat(os.path.join(out, '_work', ID['Hall'], f)).st_mtime_ns for f in os.listdir(os.path.join(out, '_work', ID['Hall']))}
        tab = os.path.join(out, '_work', 'tables', TABLES['Open'] + '.flac'); was = os.stat(tab).st_mtime_ns
        put(os.path.join(T, 'Loud Table.wav'), wav(cycles(4, .5), R))
        r = run(os.path.join(HERE, 'openpacks.py'), root, out, '--loops', loops, '--only', 'Equator2 packs')
        with zipfile.ZipFile(os.path.join(out, zips[0])) as f: new = f.read('Alpha/Equator2/Wavetables/Loud Table.flac')
        ok(was == os.stat(tab).st_mtime_ns and new[26:42] == hashlib.md5(wav(cycles(4, .5), R)[44:]).digest(), 'made again: a wavetable that changed is made anew, the other not')
        library(t, root, out, run); own_library(t, run); covers_late(t, run)
        ok(r.returncode == 0 and before == {f: os.stat(os.path.join(out, '_work', ID['Hall'], f)).st_mtime_ns for f in before}, 'made again: a set that has not changed is not made twice')

main()
print('openpacks: %d FAILED' % fails if fails else 'openpacks: all passed'); sys.exit(1 if fails else 0)
