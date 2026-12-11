#!/usr/bin/env python3
"""AFTERGLOW: sets every sound's gain in app/ag_sounds.h from the bench, so each measures the same loudness.
   python3 tools/setgains.py TARGET_LUFS  (builds and runs build/bench gains TARGET until every sound is within 0.2 LU)"""
import re, subprocess, sys
TARGET = sys.argv[1] if len(sys.argv) > 1 else "-11"
H = "app/ag_sounds.h"
CC = ["gcc", "-O2", "-ffp-contract=off", "-std=c99", "-D_POSIX_C_SOURCE=199309L", "-w", "-I", "app", "-o", "build/bench", "bench/bench.c", "app/ag_bank.c", "-lm"]
for it in range(6):
    subprocess.run(CC, check=True)
    out = subprocess.run(["build/bench", "gains", TARGET], check=True, capture_output=True, text=True).stdout
    src = open(H).read()
    worst = 0.0
    for line in out.strip().splitlines():
        i, g, m, ng, name = line.split(" ", 4)
        want = float(TARGET) - (1.0 if "KIT" in name or "808" in name else 0.0)
        worst = max(worst, abs(float(m) - want))
        k = src.index('.name = "%s"' % name)
        j = src.index(".gain = ", k)
        e = src.index("f", j)
        src = src[:j] + ".gain = %.3f" % float(ng) + src[e:]
    open(H, "w").write(src)
    print("pass %d: worst %.2f LU off" % (it + 1, worst))
    if worst < 0.2:
        break
