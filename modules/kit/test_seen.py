#!/usr/bin/env python3
"""Holds what four effects tell their faces against what is true of the sound: python modules/kit/test_seen.py

A face that a module draws itself shows only what `render` writes to `view` (each module's src/seen.h says which number is
what). Here each of those effects is played with a made-up sound whose answer is known beforehand: a short tone that must be
found in the delay's line where its age puts it, a tone that grows until the gate must open, two tones that must stand in
their two bands of the reverb, grains that must say the pitch and the way the knobs give them. seen.py plays them; nothing is
played aloud.
SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky).
"""
import os, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import check, seen  # noqa: E402

said = []


def ok(what, yes, found=''):
    said.append(bool(yes)); print(f'{"ok  " if yes else "FAIL"} {what}' + (f': {found}' if found and not yes else ''))


def at(rows, t):
    """the numbers of the row printed at second t"""
    return next(v for s, v in rows if abs(s - t) < 0.01)


def near(a, b, by): return abs(a - b) <= by


def simple_delay(m):
    """A tone of 80 ms on the left, 6 dB under full, with echoes 300 ms late of which half comes round again."""
    k = dict(lengthL=300, feedbackL=0.5)
    r = m.look(128, 105, 'tap-left', 0.8, **k); v = at(r, 0.5); left, right = v[9:57], v[57:105]
    ok('Simple Delay: an echo of 300 ms is 0.125 of the longest, on both sides while they are linked', near(v[0], 0.125, 0.002) and near(v[1], 0.125, 0.002), v[:2])
    ok('Simple Delay: half of it comes round again', near(v[2], 0.5, 0.001), v[2])
    ok('Simple Delay: what was played 0.4 to 0.5 s ago lies in the line at that age, at its loudness',
       near(left[8], 0.9, 0.01) and near(left[9], 0.9, 0.01) and max(left[10:]) == 0, left[:12])
    ok('Simple Delay: its echo went in 0.3 s after it, 6 dB lower', near(left[2], 0.8, 0.01) and near(left[3], 0.8, 0.01), left[:12])
    ok('Simple Delay: nothing was played on the right, and nothing is in the right line', max(right) == 0 and max(x[7] for _, x in r) == 0, max(right))
    ok('Simple Delay: the level going in rises at once and falls in about a tenth of a second', 0.7 < at(r, 0.1)[6] < 0.9 and at(r, 0.4)[6] < 0.1, [x[6] for _, x in r])
    v = at(m.look(137, 96, 'tap-left', 0.8, cross=1, **k), 0.5)
    ok('Simple Delay: with Ping-pong what is played goes in on the left as both sides together (3 dB lower), and its echo on the right',
       near(v[8], 0.85, 0.01) and max(v[2:4]) == 0 and near(v[48 + 2], 0.75, 0.01) and near(v[48 + 3], 0.75, 0.01) and max(v[48 + 6:]) == 0, v[:10] + v[48:58])
    r = m.look(137, 96, 'tap-left', 0.8, quiet=0.55, **k)
    ok('Simple Delay: told to stop everything, the picture of the line is as empty as the line', max(at(r, 0.6) + at(r, 0.7) + at(r, 0.8)) == 0, max(at(r, 0.7)))
    r = m.look(137, 96, 'tap-left', 0.8, away='0.25:0.45', **k)
    ok('Simple Delay: the line is not kept while nobody looks, and shows what goes in from then on', max(at(r, 0.5)) == 0 and near(at(r, 0.7)[0], 0.7, 0.01), at(r, 0.7)[:4])
    ok('Simple Delay: silence in, no level and nothing in the line', max(max(v[:2] + v[3:]) for _, v in m.look(134, 99, 'silence', 0.5)) == 0)


def noise_gate(m):
    """300 Hz that grows 14 dB a second from 70 dB under full: it passes the threshold of -30 dB after 2.86 seconds."""
    r = m.look(68, 9, 'rise', 5, 0.25, threshold=-30)
    ok('Noise Gate: where it opens is the Threshold, and it shuts lower', all(near(v[7], 0.5, 0.002) and v[8] < v[7] - 0.05 for _, v in r), r[0][1][7:])
    ok('Noise Gate: the level as the gate hears it is the level that goes in', all(near(v[5], (14 * t - 10) / 60, 0.02) for t, v in r if 1.5 <= t <= 4.5),
       [(t, v[5]) for t, v in r if 1.5 <= t <= 4.5 and not near(v[5], (14 * t - 10) / 60, 0.02)])
    ok('Noise Gate: what it keeps follows it', all(near(v[6], v[5], 0.02) for _, v in r))
    ok('Noise Gate: it is shut until the level has passed where it opens, and open from then on',
       all(v[0] == 0 and v[1] == 0 for t, v in r if t <= 2.75) and all(v[0] > 0.95 and v[1] > 0.95 for t, v in r if t >= 3.0), [(t, v[0]) for t, v in r])
    ok('Noise Gate: never open while the level is under where it shuts', all(v[0] == 0 for _, v in r if v[5] < v[8]))
    ok('Noise Gate: open, what comes through is as loud as what went in; shut, it is not louder', all(near(v[2], v[4], 0.02) for t, v in r if t >= 3.25) and all(v[2] <= v[4] + 0.001 for _, v in r))
    ok('Noise Gate: silence in, every level at nothing', max(max(v[:7]) for _, v in m.look(68, 9, 'silence', 0.5)) == 0)


def big_reverb(m):
    """200 Hz on the left and 3 kHz on the right for a second. Band n is round 40 * 400^(n / 19) Hz: 200 Hz is band 5, 3 kHz band 14."""
    r = m.look(128, 40, 'two', 1.5, 0.5); v = at(r, 0.5)
    for name, b in (('left', v[:20]), ('right', v[20:])):
        ok(f'Big Reverb: the {name} side has its two tones in bands 5 and 14, and a valley between them',
           b[5] > max(b[4], b[6]) and b[14] > max(b[13], b[15]) and b[9] < min(b[5], b[14]) - 0.25 and b[19] < 0.1 and b[5] > 0.4, [round(x, 2) for x in b])
    ok('Big Reverb: after the sound has ended the bands show its tail, and it falls', 0.3 < at(r, 1.5)[5] < at(r, 1.0)[5] and 0.3 < at(r, 1.5)[14] < at(r, 1.0)[14], (at(r, 1.0)[5], at(r, 1.5)[5]))
    dry = at(m.look(128, 40, 'two', 0.5, 0.5, mix=0), 0.5)
    ok('Big Reverb: the bands are the reverb alone, whatever Mix lets through', all(near(a, b, 0.002) for a, b in zip(v, dry)), max(abs(a - b) for a, b in zip(v, dry)))
    ok('Big Reverb: silence in, every band at nothing', max(max(x) for _, x in m.look(128, 40, 'silence', 0.5)) == 0)


def grain_delay(m):
    """A steady tone. A place is seven numbers: which grain, how long ago, pitch, loudness, side, way, life."""
    def places(v): return [v[i:i + 7] for i in range(0, 105, 7)]
    r = m.look(128, 105, 'tone', 1.5, 0.25); held = [p for _, v in r for p in places(v) if p[0] > 0]
    ok('Grain Delay: grains are shown, and no more places are in use than there are', 2 <= max(sum(p[0] > 0 for p in places(v)) for _, v in r) <= 15, len(held))
    ok('Grain Delay: each says the pitch its knob gives it (an octave up as it comes)', held and all(near(p[2], (12 + 36) / 72, 0.02) for p in held), sorted({round(p[2], 3) for p in held}))
    ok('Grain Delay: each plays backwards as it comes', held and all(p[5] == 0 for p in held))
    over = [now[3] for (_, a), (_, b) in zip(r, r[1:]) for was, now in zip(places(a), places(b)) if was[0] == now[0] > 0 and was[6] == now[6] == 1]
    ok('Grain Delay: a grain that sounds is as loud as the tone makes it, and one that has been over for a quarter of a second is silent',
       any(0 < p[6] < 1 and p[3] > 0.3 for p in held) and over and max(over) < 0.02, (max(over) if over else None, [(round(p[6], 2), round(p[3], 2)) for p in held][:12]))
    ok('Grain Delay: a place counts its grains', at(r, 1.5)[0] > at(r, 0.5)[0] > 0 and all(near(p[0] * 256, round(p[0] * 256), 0.01) for p in held), (at(r, 0.5)[0], at(r, 1.5)[0]))
    held = [p for _, v in m.look(128, 105, 'tone', 1.5, 0.25, pitch=0, detune=0, forward=1) for p in places(v) if p[0] > 0]
    ok('Grain Delay: Pitch at nothing and Forward: every grain says so', held and all(near(p[2], 0.5, 0.002) and p[5] == 1 for p in held), sorted({(round(p[2], 3), p[5]) for p in held}))
    ok('Grain Delay: silence in, no grain is loud', max(p[3] for _, v in m.look(128, 105, 'silence', 1.0, 0.25) for p in places(v)) == 0)


def main():
    with tempfile.TemporaryDirectory() as tmp:
        for name, test in (('simple-delay', simple_delay), ('noise-gate', noise_gate), ('big-reverb', big_reverb), ('grain-delay', grain_delay)):
            try: test(seen.Seen(os.path.join(check.MODULES, 'atelier.eff.' + name), tmp))
            except (ValueError, StopIteration, IndexError) as e: ok(f'{name}: it could be played and read', False, str(e) or type(e).__name__)
    bad = said.count(False)
    print(f'{len(said) - bad} of {len(said)} things the four effects tell their faces are true' + (f': {bad} NOT' if bad else ''))
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
