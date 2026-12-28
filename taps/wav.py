#!/usr/bin/env python3
"""What is in a recording the iPhone's app made: how loud each stretch of 100 ms is, and where something starts.

python3 -I taps/wav.py FILE.wav      (24-bit stereo at 48 kHz, as the app writes them)

One drum and then silence for some bars, while the click is heard: a start in that silence is the click, in the file.
SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
"""
import math
import sys
import wave


def main(path):
    with wave.open(path) as w:
        rate, wide, chans, n = w.getframerate(), w.getsampwidth(), w.getnchannels(), w.getnframes()
        raw = w.readframes(n)
    step = rate // 100
    size = wide * chans
    levels = []
    for a in range(0, n - step, step):
        top = 0
        for i in range(a, a + step, 2):
            top = max(top, abs(int.from_bytes(raw[i * size:i * size + wide], "little", signed=True)))
        levels.append(top / float(1 << (8 * wide - 1)))
    db = [20 * math.log10(max(x, 1e-6)) for x in levels]
    # (a start: 12 dB over the loudest of the 60 ms before it, and heard at all)
    starts = [i for i in range(6, len(db)) if db[i] > -60 and db[i] > max(db[i - 6:i]) + 12]
    starts = [i for k, i in enumerate(starts) if k == 0 or i - starts[k - 1] > 8]
    print("%s: %.2f s, %d Hz, %d bit, peak %.1f dB" % (path.rsplit("/", 1)[-1], n / rate, rate, 8 * wide, max(db) if db else -120))
    print("  starts at " + ", ".join("%.2f s (%.0f dB)" % (i / 100, max(db[i:i + 5])) for i in starts))
    print("  loudest in each half second: " + " ".join("%.0f" % max(db[i:i + 50]) for i in range(0, len(db), 50)))


main(sys.argv[1])
