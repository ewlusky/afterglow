#!/usr/bin/env python3
"""Chops' own tests, its parts side by side: python3 test/run.py [--asan]. With --demo FILE.wav it writes the demo instead. Plays nothing.
SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky)."""
import os, pathlib, subprocess, sys, tempfile
here = pathlib.Path(__file__).resolve().parent.parent
subprocess.run([sys.executable, str(here / "test/gen.py"), "--check"], check=True)
with tempfile.TemporaryDirectory() as tmp:
    exe = os.path.join(tmp, "test")
    san = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-g"] if "--asan" in sys.argv else []
    subprocess.run([*os.environ.get("CC", "cc").split(), "-std=c11", "-O2", "-ffp-contract=off", "-Wall", "-Wextra", "-Werror", *san, "-I", str(here.parent),
                    str(here / "src/module.c"), str(here / "test/test.c"), "-o", exe, "-lm"], check=True)
    if "--demo" in sys.argv: sys.exit(subprocess.run([exe, "demo", sys.argv[sys.argv.index("--demo") + 1]]).returncode)
    runs = [subprocess.Popen([exe, p], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True) for p in ("rates", "knobs", "remix", "squares", "chance", "hands")]
    for r in runs: print(r.communicate()[0], end="")
sys.exit(any(r.returncode for r in runs))
