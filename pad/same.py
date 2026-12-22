#!/usr/bin/env python3
# AFTERGLOW GRID – two builds of the program held against each other in ROLI's own VM (lfc sim, lfc/build.sh).
# SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
#
#   python3 pad/same.py OLD.bin NEW.bin [RUNS]      (LFC: where lfc is, /tmp/ag-lfc/lfc if not said)
#
# For a change that should change nothing a person or a host can tell (room made, a function rewritten): the same
# things are done to both, RUNS times (400) from seeds 0, 1, 2 ..., and every line each says (notes, bends, messages
# to the host, settings written) and every LED each shows must be the same. What is done: touches of five fingers,
# words written into the heap as a host paints, the settings a host changes, every program event the host sends
# (with numbers past their ranges), the side button, the clock, frames. An event that one of the two no longer
# knows is not sent: add or take one in MSG when the program's list changes.
# It ends 1 when a run differs, and says the first line of up to three such runs.
import os, random, subprocess, sys

LFC = os.environ.get('LFC', os.path.join(os.environ.get('TMPDIR', '/tmp'), 'ag-lfc', 'lfc'))
MSG = {'COLR': 0x434F4C52, 'SCRN': 0x5343524E, 'SENS': 0x53454E53, 'GLOW': 0x474C4F57, 'BTNM': 0x42544E4D,
       'MODE': 0x4D4F4445, 'PING': 0x50494E47}


def ops(r):
    o = ['cfg:20=%d' % r.choice([1, 2, 4, 5, 5, 5]), 'cfg:3=48', 'cfg:6=74', 'cfg:12=64', 'cfg:22=%d' % r.randrange(19),
         'cfg:23=%d' % r.randrange(2), 'cfg:4=%d' % r.randrange(-2, 3), 'cfg:5=%d' % r.randrange(-3, 4), 'init', 'repaint']
    down = set()
    for _ in range(r.randrange(20, 60)):
        k = r.random()
        if k < 0.22:                                  # a finger: down, moved or up
            t = r.randrange(5); x, y = r.random() * 2, r.random() * 2; z = r.random(); vz = r.random()
            if t in down:
                if r.random() < 0.6: o.append('move:%d,%.3f,%.3f,%.3f,%.3f' % (t, x, y, z, vz))
                else: o.append('end:%d,%.3f,%.3f,0,%.3f' % (t, x, y, vz)); down.discard(t)
            else: o.append('touch:%d,%.3f,%.3f,%.3f,%.3f' % (t, x, y, z, vz)); down.add(t)
        elif k < 0.40:                                # a pad's word in the heap, and mostly the redraw count after it
            pad = r.randrange(25)
            w = r.getrandbits(32) if r.random() < 0.5 else (r.choice([0, 0x80]) << 24 | r.randrange(8) << 24 | r.getrandbits(24))
            o.append('heap:%d=%s' % (124 + 4 * pad, w.to_bytes(4, 'little').hex().upper()))
            if r.random() < 0.7: o.append('heap:224=%02X' % r.randrange(256))
        elif k < 0.55:                                # a program event
            n = r.choice(sorted(MSG))
            a = r.randrange(4) if n == 'COLR' else r.randrange(0, 5) if n == 'MODE' else r.randrange(-3, 130)
            b = r.getrandbits(24) if n == 'COLR' else r.randrange(-5, 110)
            o.append('msg:%d,%d,%d' % (MSG[n], a, b))
        elif k < 0.62:                                # a setting
            o.append('cfg:%d=%d' % r.choice([(20, r.choice([1, 2, 4, 5])), (4, r.randrange(-2, 3)), (5, r.randrange(-3, 4)),
                                             (22, r.randrange(19)), (23, r.randrange(2))]))
        elif k < 0.67: o.append(r.choice(['btn:0', 'btnup:0']))
        elif k < 0.72: o.append('wait:%d' % r.randrange(1, 400))
        elif k < 0.86: o.append('repaint')
        else: o.extend(['repaint', 'dump'])
    o.extend(['repaint', 'dump'])
    return o


def main():
    if len(sys.argv) < 3: sys.exit('same.py OLD.bin NEW.bin [RUNS]')
    a, b, runs = sys.argv[1], sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 400
    bad = lines = 0
    for seed in range(runs):
        o = ops(random.Random(seed))
        said = [subprocess.run([LFC, 'sim', p] + o, capture_output=True, text=True).stdout.split('\n')[1:] for p in (a, b)]
        if len(said[0]) < 20: sys.exit('same.py: %s said nothing (is lfc at %s?)' % (a, LFC))   # (line 0 is the program's size)
        lines += len(said[0])
        if said[0] != said[1]:
            bad += 1
            if bad <= 3:
                for i, (x, y) in enumerate(zip(said[0], said[1])):
                    if x != y: print('seed %d, line %d:\n  old %s\n  new %s' % (seed, i, x.strip(), y.strip())); break
                else: print('seed %d: one says more than the other (%d and %d lines)' % (seed, len(said[0]), len(said[1])))
    print('same.py: %d runs, %d lines held against each other, %d runs differ' % (runs, lines, bad))
    sys.exit(1 if bad else 0)


if __name__ == '__main__': main()
