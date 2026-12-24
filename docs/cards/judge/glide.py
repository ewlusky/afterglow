#!/usr/bin/env python3
"""docs/cards/judge/glide.py: how stepped a finger's glide is when it reaches the engine as messages, and what smoothing buys.
The finger moves on a raised cosine; its place is sent every GAP ms; the engine takes the bend once every 32 frames at
48 kHz. For each way of following the messages it prints
  step    the biggest jump of the pitch from one block of 32 frames to the next, in cents
  off     how far the pitch is from the finger (cents rms) at the delay where it fits best
  delay   that delay, ms
A model of the control path only (seeded, no engine). The raw way was also run through the native engine: an octave in
250 ms, a message every 28 ms evenly, jumped 209.8 cents in its own picture of the voice (glow_snapshot); the model says
209.9. If ag_engine.c changes how it follows a bend, add that way here."""
import math, random

BLOCK = 32 / 48.0                                            # ms

def finger(t, semis, ms):
    x = min(1.0, max(0.0, (t - 200) / ms))
    return semis * (0.5 - 0.5 * math.cos(math.pi * x))

def follow(way, tau, semis, ms, gap, jitter):
    rnd = random.Random(1)
    now = target = step = 0.0
    left, due, path = 0, 0.0, []
    for k in range(int((ms + 400) / BLOCK)):
        t = k * BLOCK
        if t >= due:
            due += gap * (1 + jitter * (rnd.random() * 2 - 1))
            if finger(t, semis, ms) != target:
                target = finger(t, semis, ms)
                left = max(1, round(tau / BLOCK))
                step = (target - now) / left
        if way == 'raw': now = target
        elif way == 'one-pole': now += (target - now) * (1 - math.exp(-BLOCK / tau))
        elif left:
            now += step; left -= 1
            if not left: now = target
        path.append(now)
    biggest = max(abs(a - b) for a, b in zip(path, path[1:]))
    best = (9e9, 0)
    for d in (i * 0.25 for i in range(240)):
        e = [(p - finger(k * BLOCK - d, semis, ms)) ** 2 for k, p in enumerate(path) if 200 <= k * BLOCK <= 200 + ms + d]
        best = min(best, (math.sqrt(sum(e) / len(e)), d))
    return 100 * biggest, 100 * best[0], best[1]

WAYS = (('raw', 0), ('one-pole', 10), ('line', 20), ('line', 28))
for semis, ms in ((12, 250), (2, 150)):
    for gap, jitter, who in ((28, 0.3, 'Lightpad'), (16.7, 0.1, 'a 60 Hz screen'), (8.3, 0.1, 'a 120 Hz screen')):
        for way, tau in WAYS:
            a = follow(way, tau, semis, ms, gap, jitter)
            print('%2d semitones in %d ms, a message every %4.1f ms (%s), %-8s %2d ms: step %6.1f, off %5.1f, delay %5.2f'
                  % (semis, ms, gap, who, way, tau, *a))
