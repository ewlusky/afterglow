#!/usr/bin/env python3
"""Prints what an effect tells its face: the numbers its `render` writes to `view`, while a made-up sound goes through it.

    python modules/kit/seen.py modules/<id> 128 8                               numbers 128 to 135, ten times a second for two seconds
    python modules/kit/seen.py modules/<id> 137 48 --input tap-left lengthL=300  with another sound in, and a knob turned
    python modules/kit/seen.py modules/<id> 128 8 --seconds 4 --every 0.5 --quiet 2 --away 1:1.5

The sounds are silence, taps, tap-left, tone, rise, noise and two: seen.c says what is in each. The knobs stand where module.json
puts them, then as the key=value say (a row's key and a value in its own unit). --quiet tells the module at that second to stop
everything; from --away FROM:TO nobody looks. A face you draw yourself reads these numbers in `now->view`: a module's src/seen.h
says what each one means. It plays nothing aloud.
SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky).
"""
import argparse, contextlib, io, os, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import check  # noqa: E402

INPUTS = ('silence', 'taps', 'tap-left', 'tone', 'rise', 'noise', 'two')


class Seen:
    """One effect, built once: look(...) plays it and gives [(seconds, [numbers])]. A word on why not is raised as ValueError."""

    def __init__(self, folder, tmp):
        p = check.Problems()
        with contextlib.redirect_stdout(io.StringIO()) as said:
            main = check.check_files(folder, p)
            d = check.check_module_json(folder, p)
            sounds = check.check_sounds(folder, d, p) if d else []
        if not (main and d and sounds): raise ValueError('its files are not in order (run check.py on it):\n' + said.getvalue())
        cc, zig = check.compiler()
        if not cc: raise ValueError('no C compiler. Install clang or gcc, or: python -m pip install ziglang')
        cpp = main.endswith('.cpp')
        mcc = cc[:-1] + ['c++'] if zig and cpp else cc
        std = ['-x', 'c++', '-std=c++17', '-fno-exceptions', '-fno-rtti', '-fno-threadsafe-statics'] if cpp else ['-std=c11']
        flags = ['-O2', '-ffp-contract=off', '-w', '-I', check.MODULES]
        out = os.path.join(tmp, os.path.basename(os.path.normpath(folder))); os.makedirs(out)
        with open(os.path.join(out, 'gen.h'), 'w', encoding='utf-8') as f: f.write(check.gen_h(d, sounds))
        o1, o2, self.exe = os.path.join(out, 'm.o'), os.path.join(out, 's.o'), os.path.join(out, 'seen.exe')
        for r in (check.run(mcc + std + flags + ['-c', main, '-o', o1]),
                  check.run(cc + ['-std=c11'] + flags + ['-I', out, '-c', os.path.join(HERE, 'seen.c'), '-o', o2]),
                  check.run(cc + [o1, o2, '-o', self.exe] + ([] if os.name == 'nt' else ['-lm']))):
            if r.returncode: raise ValueError('it does not build:\n' + r.stdout)

    def look(self, first, count, sound='taps', seconds=2.0, every=0.1, quiet=None, away=None, **knobs):
        more = [f'{k}={v}' for k, v in knobs.items()] + ([f'quiet={quiet}'] if quiet is not None else []) + ([f'away={away}'] if away else [])
        try: r = check.run([self.exe, sound, str(seconds), str(every), str(first), str(count)] + more, timeout=600)
        except subprocess.TimeoutExpired: raise ValueError('not finished after ten minutes')
        if r.returncode: raise ValueError(r.stdout.strip() or 'it could not be played')
        return [(float(w[0]), [float(x) for x in w[1:]]) for w in (line.split() for line in r.stdout.splitlines()) if len(w) == count + 1]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('module', help="the effect's folder"); ap.add_argument('first', type=int); ap.add_argument('count', type=int)
    ap.add_argument('knobs', nargs='*', metavar='key=value')
    ap.add_argument('--input', default='taps', choices=INPUTS); ap.add_argument('--seconds', type=float, default=2.0)
    ap.add_argument('--every', type=float, default=0.1); ap.add_argument('--quiet', type=float); ap.add_argument('--away', metavar='FROM:TO')
    a = ap.parse_args()
    if not os.path.isdir(a.module): sys.exit(f'seen.py: no such folder: {a.module}')
    if any('=' not in k for k in a.knobs): sys.exit('seen.py: a knob is key=value, with a row\'s key from module.json')
    with tempfile.TemporaryDirectory() as tmp:
        try:
            rows = Seen(os.path.abspath(a.module), tmp).look(a.first, a.count, a.input, a.seconds, a.every, a.quiet, a.away, **dict(k.split('=', 1) for k in a.knobs))
        except ValueError as e: sys.exit(f'seen.py: {e}')
    print('seconds ' + ' '.join(f'{n:5d}' for n in range(a.first, a.first + a.count)))
    for t, v in rows: print(f'{t:7.2f} ' + ' '.join(f'{x:5.3f}' for x in v))


if __name__ == '__main__':
    main()
