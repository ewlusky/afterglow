#!/usr/bin/env python3
r"""putloops - loops for sample sets that lost theirs, for openpacks.py (tools/openpacks/README.md).
SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

  python3 putloops.py PACKS loops.json [--noise FOLDER ...] [--loose "FOLDER=Name" ...] [--jobs 4] [--only NAME]

In many Equator sets a sample's loop was written inside its sound file, not in the key map, and a converted .sfz says
no_loop. Held, an organ or a string pad then stops dead after two seconds. A set needs a loop when its files end while they
are still loud. Its loop is taken, in this order:

  1. from the same set's .sfz in a NOISE pack (FOLDER holds the zips), whose makers wrote it down: found by the set's id;
  2. from the sound itself: the longest stretch whose end is like its start, its end faded over into its start so that
     neither the level nor the tone jumps. Only for a set whose sound is still held at its files' ends, or whose ends are
     so alike that they were a loop once: a piano that rings out is left to.

loops.json: {set id: {sample: [first frame, last frame, frames of crossfade, where from]}}. Numbers only, but numbers of a
person's own packs: it stays with them."""
import argparse, collections, concurrent.futures, glob, json, os, re, sys, zipfile
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import openpacks as op

LOUD, SHARE = -20., .3                            # a set may lack a loop: so many of its files end above this (dB under their loudest)
HELD, ALIKE = -7., .02                            # one of ours is put in: files that end above this, or ends no more unlike than this

def tail(x, rate):
    """a file's last 50 ms (the very last 10 left out: a fade) against its loudest 50 ms, dB"""
    k, g = int(.05 * rate), int(.01 * rate)
    if len(x) < 4 * k: return None
    r = lambda p: float(np.sqrt((x[p:p + k].astype(float) ** 2).mean()))
    return 20 * np.log10(max(r(len(x) - g - k), .01) / max(max(r(int(p)) for p in np.linspace(0, len(x) - k, 24)), .01))

def find_loop(x, rate):
    """-> (first frame, last frame, crossfade, how unlike the ends were before it) or None. A stretch that ends near the
    file's end and starts after the attack; of those whose ends are nearly as alike as the best, the longest."""
    x = x.astype(float); keep = min(len(x), 12 * rate); base = len(x) - keep; y = x[base:]; n = len(y)
    w = 4096 if n > 1.2 * rate else 1024 if n > .4 * rate else 512
    if n < 6 * w: return None
    first = max(w, int(.12 * len(x)) - base)      # (the attack is no part of a loop)
    N = 1 << int(np.ceil(np.log2(n + w))); F = [np.fft.rfft(y[:, c], N) for c in range(y.shape[1])]
    cs = np.concatenate([[0], np.cumsum((y ** 2).sum(1))]); cand = []
    least = max(2 * w, int(.25 * rate) if n > 2 * rate else 0)
    ends = np.unique(np.linspace(n - min(int(.3 * rate), n // 6), n - 1, 48).astype(int))
    for e in ends:
        T = y[e - w:e]; m = e - w - least
        if m <= first: continue
        c = sum(np.fft.irfft(F[k] * np.conj(np.fft.rfft(T[:, k], N)), N) for k in range(y.shape[1]))[:m]
        en, et = cs[w:w + m] - cs[:m], (T ** 2).sum() + 1.
        err = (en + et - 2 * c) / np.maximum(np.maximum(en, et), 1.); err[:max(0, first - w)] = 9
        for p in np.argpartition(err, min(8, m - 1))[:8]: cand.append((float(err[p]), int(p) + w, int(e)))
    if not cand: return None
    best = min(cand)[0]; good = [c for c in cand if c[0] <= max(1.5 * best, .002)]
    v, s, e = max(good, key=lambda c: (c[2] - c[1]) * (1 - c[0]))
    fade = 0 if v < 1e-4 else min(w, s, (e - s) // 2)
    return s + base, e + base - 1, fade, v

def noise_loops(folders):
    """{set id: {sample's name, without its ending, small letters: (first, last frame)}} from the .sfz of NOISE's packs"""
    out = {}
    for d in folders:
        for z in sorted(glob.glob(os.path.join(d, '*.zip'))):
            f = zipfile.ZipFile(z); names = f.namelist()
            for u in [n for n in names if n.lower().endswith('.uuid')]:
                i = re.sub(r'[^0-9a-f]', '', f.read(u).decode('latin1').lower())[:32]; folder = os.path.dirname(u) + '/'
                for s in [n for n in names if n.startswith(folder) and n.lower().endswith('.sfz')]:
                    t = re.sub(r'//[^\n]*', ' ', f.read(s).decode('utf-8', 'replace')); g, r, sec = {}, None, ''
                    for m in re.finditer(r'<(\w+)>|([A-Za-z0-9_]+)=((?:(?!\s+[A-Za-z0-9_]+=|<).)*)', t, re.S):
                        if m[1]:
                            sec = m[1]
                            if sec == 'group': g = {}
                            if sec == 'region': r = dict(g); out.setdefault(i, {}).setdefault('_', []).append(r)
                        elif sec == 'region': r[m[2]] = m[3].strip()
                        else: g[m[2]] = m[3].strip()
    for i, d in out.items():
        for r in d.pop('_', []):
            if r.get('loop_start') and r.get('loop_end') and r.get('sample'):   # (they write a loop's end one past its last frame)
                d[re.sub(r'\.\w+$', '', r['sample'].replace('\\', '/').split('/')[-1]).lower()] = (int(r['loop_start']), int(r['loop_end']) - 1)
    return out

def one(job):
    path, h, known = job; x = op.pcm_of(path, h)
    t = tail(x, h['rate'])
    if known:
        s, e = known[0], min(known[1], len(x) - 1)
        if 0 <= s < e - 16: return t, [s, e, 0, "taken from NOISE's own .sfz"], None
    if t is None or t < LOUD - 15: return t, None, None
    q = find_loop(x, h['rate'])
    return t, None if not q else [q[0], q[1], q[2], 'this one is ours, found in the sound'], None if not q else q[3]

def put(sets, known, jobs, only=None):
    """{set id: {sample: its loop}} for the sets that need one; by its `key` where it has one, for two sounds may share an id. (a set's `was`: {sample: what NOISE calls it}, where that is another name)"""
    out = {}; seen = set()
    with concurrent.futures.ProcessPoolExecutor(jobs) as ex:
        for s in sets:
            i = s.get('key') or s['id']
            if s['bad'] or not s['id'] or i in seen or (only and only not in s['name']): continue
            seen.add(i); d = os.path.dirname(s['sfz'])
            dry = [w for w in s['wavs'] if not any(z['sample'] == w and z.get('loop_start') for z in s['zones'])]
            if not dry or any(z.get('loop_mode') == 'one_shot' for z in s['zones']): continue
            pick = [dry[int(i)] for i in np.unique(np.linspace(0, len(dry) - 1, 12).round())]
            t = [tail(op.pcm_of(os.path.join(d, w), s['wavs'][w]), s['wavs'][w]['rate']) for w in pick]; t = [v for v in t if v is not None]
            k = known.get(i, {})
            if not k and (not t or sum(v > LOUD for v in t) < max(1, SHARE * len(t))): continue
            if not k and max(s['wavs'][w]['frames'] / s['wavs'][w]['rate'] for w in dry) > 38 and len(dry) == 1: continue   # (one long recording: an effect, not a held note)
            r = dict(zip(dry, ex.map(one, [(os.path.join(d, w), s['wavs'][w], k.get(s.get('was', {}).get(w, w[:-4]).lower())) for w in dry])))
            got = {w: v[1] for w, v in r.items() if v[1]}
            if not got: continue
            e = [v[2] for v in r.values() if v[2] is not None]
            if e and np.median([v[0] for v in r.values() if v[0] is not None]) < HELD and np.median(e) > ALIKE:
                print('%-22s %-28s left as it is: it rings out' % (s['pack'][:22], s['name'][:28]), flush=True); continue
            out[i] = got
            print('%-22s %-28s %3d of %3d files looped, %3d from NOISE%s' % (s['pack'][:22], s['name'][:28], len(got), len(dry), sum('NOISE' in v[3] for v in got.values()), ('; found: ends unlike by %.4f (middle), %.3f (worst)' % (np.median(e), max(e))) if e else ''), flush=True)
    return out

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('packs'); ap.add_argument('out'); ap.add_argument('--noise', action='append', default=[]); ap.add_argument('--jobs', type=int, default=4); ap.add_argument('--only')
    ap.add_argument('--loose', action='append', default=[])
    a = ap.parse_args(); sets = op.find_sets(a.packs, [x.split('=', 1) for x in a.loose]); op.test_sound(sets, 8); out = put(sets, noise_loops(a.noise), a.jobs, a.only)
    json.dump(out, open(a.out, 'w', encoding='utf-8'), indent=0, sort_keys=True)
    print('%d sets, %d files' % (len(out), sum(len(v) for v in out.values())))

if __name__ == '__main__': main()
