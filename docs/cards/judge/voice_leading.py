#!/usr/bin/env python3
"""docs/cards/judge/voice_leading.py: how often a chord change moves two voices in parallel fifths or octaves, over the same
4000 random changes between the seven triads of C major (seeded, so every run prints the same). It compares
  ours     app/ag_mods.h voice_lead (nearest inversion by total distance), ported line for line
  ranked   four parts under ranked rules, the idea read in KordsKontrol Light 1.1 (music card), written afresh
A judge of the rule sets, not of the C code: if voice_lead changes, change ours() with it."""
import itertools, random

MAJOR = [0, 2, 4, 5, 7, 9, 11]
CHANGES = 4000

def triad(degree):
    return [60 + MAJOR[(degree + k) % 7] + 12 * ((degree + k) // 7) for k in (0, 2, 4)]

def ours(degree, prev):
    v = triad(degree)
    if not prev: return v
    m, centre, best, best_cost = len(v), sum(v) / len(v), None, 1e9
    for inv in range(m):
        for octave in (-1, 0, 1):
            c = [v[(j + inv) % m] + (12 if j + inv >= m else 0) + 12 * octave for j in range(m)]
            off = abs(sum(c) / m - centre)
            if off > 9: continue
            cost = 0.6 * off + sum(min(abs(x - p) for p in prev) for x in c) + sum(min(abs(x - p) for x in c) for p in prev)
            if cost < best_cost: best, best_cost = c, cost
    return sorted(best or v)

def together(prev, now, a, b):
    """voices a and b arrive on a fifth or an octave moving the same way"""
    return abs(now[a] - now[b]) in (7, 12) and (now[a] - prev[a]) * (now[b] - prev[b]) > 0

def parallel(prev, now):
    return any(together(prev, now, a, b) and abs(prev[a] - prev[b]) in (7, 12)
               for a, b in itertools.combinations(range(len(now)), 2))

def ranked(degree, prev):
    root, third, fifth = triad(degree)
    doubled = [root + 12] + ([fifth + 12] if fifth - root == 7 else []) + ([third + 12] if third - root == 3 else [])
    best = None
    for fourth in doubled:
        for s in itertools.product((-12, 0, 12), repeat=4):
            bass, upper = root + s[0], sorted((third + s[1], fifth + s[2], fourth + s[3]))
            t = [bass] + upper
            if min(s[1:]) < s[0] or len(set(t)) < 4: continue
            if upper[1] - upper[0] > 12 or upper[2] - upper[1] > 12 or not 3 <= upper[0] - bass <= 12: continue
            if not prev: return t
            moves = [abs(t[i] - prev[i]) for i in (1, 2, 3)]
            leap = any(x > 8 and x != 12 for x in moves)
            overlap = any(t[i] >= prev[i + 1] or t[i + 1] <= prev[i] for i in range(3))
            bad = parallel(prev, t)
            similar = any(together(prev, t, a, b) for a, b in itertools.combinations(range(4), 2)) and not bad
            rank = (8 * bad + 3 * overlap + 2 * similar + leap, sum(moves))
            if best is None or rank < best[0]: best = (rank, t)
    return best[1]

def walk(name, voicing):
    random.seed(1)
    degree, prev = 0, voicing(0, None)
    bad = moved = 0
    low, high = min(prev), max(prev)
    for _ in range(CHANGES):
        degree = random.choice([d for d in range(7) if d != degree])
        now = voicing(degree, prev)
        bad += parallel(prev, now)
        moved += sum(abs(a - b) for a, b in zip(prev, now)) / len(now)
        prev, low, high = now, min(low, *now), max(high, *now)
    print('%-28s parallel fifth or octave in %4.1f%% of changes, %.2f semitones a voice, notes %d..%d'
          % (name, 100 * bad / CHANGES, moved / CHANGES, low, high))

walk('root position', lambda d, p: triad(d))
walk('ours (3 notes)', ours)
walk('ranked rules (4 parts)', ranked)
