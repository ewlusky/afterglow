#!/usr/bin/env python3
"""Says whether a module still sounds the same to the last bit after a change that should change nothing a player hears.

    python modules/kit/same.py modules/<id>                   the folder as it is, against the last commit
    python modules/kit/same.py modules/<id> --from main       against another commit or branch
    python modules/kit/same.py modules/<id> --old FOLDER      against another folder that holds the module

Both are built here with the same compiler and played through the same sixteen made-up seconds nine times (same.c says what is
in them): in blocks of 256, of 32 and of mixed sizes, each with nobody looking at the face, somebody looking all the time, and
somebody looking now and then. It also says when what is heard depends on whether somebody looks. What a module writes to
`view` and `light` is left out: that may change. It plays nothing aloud.
SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky).
"""
import argparse, contextlib, io, os, subprocess, sys, tarfile, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import check  # noqa: E402

BLOCKS = {'256': 'blocks of 256', '32': 'blocks of 32', 'mixed': 'blocks of mixed sizes'}
LOOKED = {'never': 'nobody looking', 'always': 'somebody looking', 'sometimes': 'somebody looking now and then'}


def played(folder, modules, tmp, name):
    """Builds the module in `folder` with the agm.h of `modules` and plays it: { (blocks, looked): (sums, loudest) }, or a word on why not."""
    p = check.Problems()
    with contextlib.redirect_stdout(io.StringIO()) as said:
        main = check.check_files(folder, p)
        d = check.check_module_json(folder, p)
        sounds = check.check_sounds(folder, d, p) if d else []
    if not (main and d and sounds): return 'its files are not in order (run check.py on it):\n' + said.getvalue()
    cc, zig = check.compiler()
    if not cc: return 'no C compiler. Install clang or gcc, or: python -m pip install ziglang'
    cpp = main.endswith('.cpp')
    mcc = cc[:-1] + ['c++'] if zig and cpp else cc
    std = ['-x', 'c++', '-std=c++17', '-fno-exceptions', '-fno-rtti', '-fno-threadsafe-statics'] if cpp else ['-std=c11']
    flags = ['-O2', '-ffp-contract=off', '-w', '-I', modules]
    out = os.path.join(tmp, name); os.makedirs(out)
    with open(os.path.join(out, 'gen.h'), 'w', encoding='utf-8') as f: f.write(check.gen_h(d, sounds))
    o1, o2, exe = os.path.join(out, 'm.o'), os.path.join(out, 's.o'), os.path.join(out, 'same.exe')
    for r in (check.run(mcc + std + flags + ['-c', main, '-o', o1]),
              check.run(cc + ['-std=c11'] + flags + ['-I', out, '-c', os.path.join(HERE, 'same.c'), '-o', o2]),
              check.run(cc + [o1, o2, '-o', exe] + ([] if os.name == 'nt' else ['-lm']))):
        if r.returncode: return 'it does not build:\n' + r.stdout
    try: r = check.run([exe], timeout=600)
    except subprocess.TimeoutExpired: return 'not finished after ten minutes'
    ways = {}
    for line in r.stdout.splitlines():
        w = line.split()
        if len(w) > 4 and w[0] in BLOCKS and w[1] in LOOKED and w[-2] == 'loudest': ways[w[0], w[1]] = (w[2:-2], float(w[-1]))
    if r.returncode or len(ways) != 9: return 'it could not be played:\n' + r.stdout[-2000:]
    return ways


def apart(a, b):
    """the first tenth of a second in which two runs differ, or None"""
    return next((i for i, (x, y) in enumerate(zip(a[0], b[0])) if x != y), None if len(a[0]) == len(b[0]) else min(len(a[0]), len(b[0])))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('module', help="the module's folder")
    ap.add_argument('--from', dest='rev', default='HEAD', help='the commit or branch that has the old one (HEAD)')
    ap.add_argument('--old', help='a folder with the old one, in place of a commit')
    a = ap.parse_args()
    new = os.path.abspath(a.module)
    if not os.path.isdir(new): sys.exit(f'same.py: no such folder: {a.module}')
    with tempfile.TemporaryDirectory() as tmp:
        if a.old:
            old = os.path.abspath(a.old); against = a.old
            if not os.path.isdir(old): sys.exit(f'same.py: no such folder: {a.old}')
            theirs = os.path.dirname(old) if os.path.isfile(os.path.join(os.path.dirname(old), 'agm.h')) else check.MODULES
        else:
            top = check.run(['git', '-C', new, 'rev-parse', '--show-toplevel'])
            if top.returncode: sys.exit('same.py: this folder is in no git repository: name the old one with --old FOLDER')
            top = top.stdout.strip(); rel = os.path.relpath(new, top).replace(os.sep, '/'); against = a.rev
            tar = os.path.join(tmp, 'old.tar')
            r = subprocess.run(['git', '-C', top, 'archive', '--format=tar', '-o', tar, a.rev, '--', rel, 'modules/agm.h'], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            if r.returncode: sys.exit(f'same.py: {a.rev} does not have {rel}:\n{r.stdout.strip()}')
            with tarfile.open(tar) as t: t.extractall(os.path.join(tmp, 'tree'))
            old, theirs = os.path.join(tmp, 'tree', *rel.split('/')), os.path.join(tmp, 'tree', 'modules')
        print(f'== {os.path.basename(new)}, against {against}')
        was, now = played(old, theirs, tmp, 'old'), played(new, check.MODULES, tmp, 'new')
        for which, got in (('the old one', was), ('the new one', now)):
            if isinstance(got, str): print(f'NOT KNOWN: {which}: {got}'); return 2
        bad = 0
        for (b, l), run in now.items():
            at = apart(was[b, l], run)
            if at is not None: bad += 1; print(f'NOT the same, {BLOCKS[b]}, {LOOKED[l]}: from {at / 10:.1f} s on')
        for which, got, counts in (('the old one', was, False), ('the new one', now, True)):
            for b in BLOCKS:
                at = min((x for x in (apart(got[b, 'never'], got[b, l]) for l in ('always', 'sometimes')) if x is not None), default=None)
                if at is not None:
                    print(f'{"NOT OK" if counts else "note"}: what is heard of {which} depends on whether somebody looks at its face ({BLOCKS[b]}, from {at / 10:.1f} s on)')
                    bad += counts
        loudest = max(v[1] for v in now.values())
        if not loudest: print('warn  nothing came out of it at all, so this says little')
        if bad: print('NOT the same'); return 1
        print(f'the same to the last bit: 9 ways of playing it, 16 s each, loudest {loudest:g}')
        return 0


if __name__ == '__main__':
    sys.exit(main())
