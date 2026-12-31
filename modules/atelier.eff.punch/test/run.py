#!/usr/bin/env python3
"""The punch-ins' own tests, side by side: python3 test/run.py [--asan]. They play nothing.
SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky)."""
import os, pathlib, subprocess, sys, tempfile
here = pathlib.Path(__file__).resolve().parent.parent
subprocess.run([sys.executable, str(here / 'test/make.py'), '--check'], check=True)
with tempfile.TemporaryDirectory() as tmp:
    exe = os.path.join(tmp, 'test')
    san = ['-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-g'] if '--asan' in sys.argv else []
    subprocess.run([*os.environ.get('CC', 'cc').split(), '-std=gnu11', '-O2', '-ffp-contract=off', '-Wall', '-Wextra', '-Werror', *san, '-I', str(here.parent),
                    str(here / 'src/module.c'), str(here / 'test/test.c'), '-o', exe, '-lm'], check=True)
    runs = [subprocess.Popen([exe, p], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True) for p in ('home', 'grid', 'stays', 'echoes', 'knobs', 'clean', 'dice', 'hands')]
    for r in runs: print(r.communicate()[0], end='')
sys.exit(any(r.returncode for r in runs))
