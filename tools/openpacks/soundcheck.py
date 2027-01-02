#!/usr/bin/env python3
"""What the sounds of a library are like, played by the apps' own engine: which do not play, what each takes, and which are all but the same.

  python3 soundcheck.py ZIPS OUT [--roster roster.csv] [--jobs N]

ZIPS    the folder of zips (library.py makes them); with --roster only the sounds that it lists are played, otherwise every one
OUT     a folder: sounds.csv (a sound a line), shapes.json (their pictures, for ownpacks.py --shapes), twins.csv (pairs that are hard to tell
        apart), and with --roster the same list again with memory_mb and load filled in

It builds soundcheck.c with clang and clang++ (or what CC and CXX name) the first time, into build/soundcheck. Linux, a Mac or WSL. Half a second
a sound, or as long as its samples take to unpack.
SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
"""
import argparse, collections, concurrent.futures, csv, glob, json, os, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(os.path.dirname(HERE)); CORE = os.path.join(ROOT, 'apple', 'Core')
sys.path.insert(0, HERE)
SAME = 3.0          # nearer than this, in dB, two sounds are twins: of the engine's own the nearest two are 2.4 apart, and half of all pairs more than 12

def build():
    """the program, made again when a file it is made of is newer"""
    out = os.path.join(ROOT, 'build', 'soundcheck'); exe = os.path.join(out, 'soundcheck'); c = lambda *p: sorted(glob.glob(os.path.join(CORE, *p)))
    plain = [os.path.join(CORE, 'glow_%s.c' % n) for n in ('tropic', 'store', 'zip', 'audio', 'packs', 'preset', 'synth', 'agm')] + [os.path.join(CORE, 'glowcore.c'), os.path.join(HERE, 'soundcheck.c')]
    plain += c('solo', '*.c') + c('trio', '*.c') + c('rack', '*.c') + c('band', '*.c') + c('copies', '*.c') + c('modules', '*.c')
    plus = [os.path.join(CORE, 'tropic', 'tropic.cpp')] + [p for p in c('tropic', 'engine', '*.cpp') if os.path.basename(p) != 'EffectRack.cpp']   # (EffectRackModulation.cpp has it in it)
    made = os.path.getmtime(exe) if os.path.exists(exe) else 0
    if made > max(os.path.getmtime(p) for p in plain + plus + glob.glob(os.path.join(ROOT, 'app', '*')) + c('include', '*')): return exe
    os.makedirs(out, exist_ok=True); inc = [x for d in (CORE, os.path.join(CORE, 'include'), os.path.join(ROOT, 'app'), os.path.join(ROOT, 'ipad', 'core'), os.path.join(ROOT, 'modules')) for x in ('-I', d)]
    def one(p):
        o = os.path.join(out, os.path.basename(os.path.dirname(p)) + '_' + os.path.basename(p) + '.o'); cpp = p.endswith('.cpp')
        cmd = [os.environ.get('CXX', 'clang++'), '-std=c++17', '-I', os.path.join(CORE, 'tropic', 'engine')] if cpp else [os.environ.get('CC', 'clang'), '-std=gnu11']
        r = subprocess.run(cmd + ['-O2', '-ffp-contract=off', '-w', *inc, '-c', p, '-o', o], capture_output=True, text=True)
        if r.returncode: raise SystemExit('%s does not compile:\n%s' % (p, r.stderr[-1500:]))
        return o
    with concurrent.futures.ThreadPoolExecutor(os.cpu_count() or 2) as pool: objects = list(pool.map(one, plain + plus))
    subprocess.run([os.environ.get('CXX', 'clang++'), *objects, '-o', exe, '-lm', '-lpthread'], check=True)
    return exe

def apart(a, b):
    """how unlike two pictures are, in dB: the mean over the places where either has something (a letter is 2 dB)"""
    n = d = 0
    for x, y in zip(a, b):
        if x > 97 or y > 97: n += 1; d += abs(x - y)
    return 2.0 * d / n if n else 0.0

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('zips'); ap.add_argument('out'); ap.add_argument('--roster'); ap.add_argument('--jobs', type=int, default=max(1, (os.cpu_count() or 2) // 2))
    a = ap.parse_args(); exe = build(); os.makedirs(a.out, exist_ok=True); picked = None; extra = []
    with tempfile.TemporaryDirectory() as t:
        if a.roster:
            import ownpacks
            picked = ownpacks.rows(a.roster); extra = [os.path.join(t, 'list')]
            with open(extra[0], 'w', encoding='utf-8') as f:
                for r in picked: f.write('%s\t%s\n' % (r['zip'] if r['zip'].lower().endswith('.zip') else r['zip'] + '.zip', r.get('id') or r.get('name')))
        # (the engine's own sounds too: a picked one that is like one of them adds nothing)
        own = [json.loads(l) for l in subprocess.run([exe, 'own', '0', '1'], capture_output=True, text=True, check=True).stdout.split('\n') if l]
        runs = [subprocess.Popen([exe, a.zips, str(i), str(a.jobs), *extra], stdout=open(os.path.join(t, str(i)), 'wb')) for i in range(a.jobs)]
        codes = [p.wait() for p in runs]; found = []
        for i, code in enumerate(codes):
            lines = open(os.path.join(t, str(i)), encoding='utf-8', errors='replace').read().split('\n')
            for l in lines:
                try: found.append(json.loads(l))
                except ValueError:
                    if l: print('it ended in the middle of: ' + l[:200])
            if code: print('one of the runs ended early (%d)' % code)
    found.sort(key=lambda s: (s['zip'], s['id'])); good = [s for s in found if 'wrong' not in s]
    for s in good:
        if s['peak'] < 0.003: s['wrong'] = 'nothing is heard of it'
    good = [s for s in good if 'wrong' not in s]; cols = ['zip', 'id', 'name', 'pack', 'kit', 'preset', 'memory_mb', 'load', 'load_6', 'seconds', 'level', 'peak', 'strike', 'width', 'bright', 'instead', 'wrong']
    with open(os.path.join(a.out, 'sounds.csv'), 'w', newline='', encoding='utf-8') as f:
        w = csv.DictWriter(f, cols, extrasaction='ignore'); w.writeheader(); w.writerows(found)
    all_ = own + good; pics = [s['fine'].encode() for s in all_]; twins = []
    if len(good) <= 3000:       # (of a whole library there would be millions of pairs: pick first)
        for i in range(len(own), len(all_)):
            for j in range(i):
                if all_[i]['kit'] == all_[j]['kit']:
                    d = apart(pics[i], pics[j])
                    if d < SAME: twins.append((d, all_[j], all_[i]))
    twins.sort(key=lambda t: t[0])
    with open(os.path.join(a.out, 'twins.csv'), 'w', newline='', encoding='utf-8') as f:
        w = csv.writer(f); w.writerow(['apart_db', 'zip', 'name', 'zip2', 'name2']); w.writerows(['%.2f' % d, x['zip'], x['name'], y['zip'], y['name']] for d, x, y in twins)
    shapes = {}; by = {}
    for s in found:
        for k in (s['id'], s['name']): by.setdefault((s['zip'].lower(), k.lower()), s)
    if picked is not None:
        for r in picked:
            z = r['zip'].lower(); z = z if z.endswith('.zip') else z + '.zip'; s = by.get((z, (r.get('id') or '').lower())) or by.get((z, (r.get('name') or '').lower()))
            if s is None: print('%s: %s is not in that zip' % (r['zip'], r.get('id') or r.get('name'))); continue
            if 'wrong' in s: print('%s: %s does not play: %s' % (r['zip'], s['name'], s['wrong'])); continue
            if s.get('instead'): print('%s: %s plays, but not as it was made: %s' % (r['zip'], s['name'], s['instead']))
            r['memory_mb'] = '%.1f' % s['memory_mb']; r['load'] = '%.4f' % s['load']
            if r.get('pack'): shapes['%s/%s' % (r['pack'], r.get('shown') or s['name'])] = s['shape']
        keys = list(collections.OrderedDict((k, 1) for r in picked for k in r if k)); keys += [k for k in ('memory_mb', 'load') if k not in keys]
        with open(os.path.join(a.out, os.path.basename(a.roster)), 'w', newline='', encoding='utf-8') as f: w = csv.DictWriter(f, keys, extrasaction='ignore'); w.writeheader(); w.writerows(picked)
    else: shapes = {s['zip'] + '/' + s['id']: s['shape'] for s in good}
    with open(os.path.join(a.out, 'shapes.json'), 'w', encoding='utf-8') as f: json.dump(shapes, f, separators=(',', ':'))
    print('%d sounds played, %d that do not play, %d that something else stands in for, %d pairs all but the same' % (len(good), len(found) - len(good), sum('instead' in s for s in good), len(twins)))
    for d, x, y in twins[:20]: print('  %.1f dB apart: %s and %s' % (d, x['name'], y['name']))

if __name__ == '__main__': main()
