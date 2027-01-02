#!/usr/bin/env python3
"""Does a change that should change nothing a player hears change any code? What is in the tree now against a commit:
   python3 tools/same_code.py [COMMIT]        (where this branch left origin/main when none is given; half a minute)

Every C file of the apps' core, of SOLO, TRIO, RACK and band, and the engine as the FM-1 has it, goes through clang's
optimizer in both; each function and table that comes out is compared as text, and engine.wasm is built from both and
compared whole. Nothing is inlined, so that each function stands by its own name with its own code. "The same" is proof:
the same code makes the same sound. A function that differs is not proof of another sound (moving code from one
function to another changes both), only a reason to look and to test.
Not covered: TROPIC (C++), the synth, Swift, and app.c, which needs fm1-base. pad/same.py does the like for the
Lightpad's program. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky)."""
import hashlib, os, re, shutil, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CORE = 'apple/Core'
NATIVE = ['-std=c11', '-I', CORE, '-I', CORE + '/include', '-I', 'app', '-I', 'ipad/core']
FM1 = ['-std=c99', '-I', 'app']
HEADERS = ['modules/agm.h', 'modules/kit/list.h']
FOLDERS = [(CORE, 'glow', NATIVE), (CORE + '/copies', 'glow0', NATIVE), ('app', 'ag_', FM1)] + [
    (f'{CORE}/{d}', '', NATIVE) for d in ('touch', 'solo', 'trio', 'rack', 'band')]


def c_files(tree):
    return {f'{d}/{f}': flags for d, start, flags in FOLDERS for f in os.listdir(f'{tree}/{d}') if f.endswith('.c') and f.startswith(start)}


def pieces(tree, file, flags):
    """{function or table: its optimized code}, with the running numbers of strings, attributes and notes put away"""
    ir = subprocess.run(['clang', *flags, '-O2', '-fno-inline', '-ffp-contract=off', '-w', '-S', '-emit-llvm', file, '-o', '-'], cwd=tree, capture_output=True, text=True, check=True).stdout
    unnamed = dict(re.findall(r'^(@(?:\.str|switch\.table)[\w.]*) = (.*)$', ir, flags=re.M))

    def plain(s):
        s = re.sub(r'@(?:\.str|switch\.table)[\w.]*', lambda m: unnamed.get(m[0], m[0]), s)
        return re.sub(r'#\d+', '#', re.sub(r'!\d+', '!', re.sub(r', !\S+ !\d+', '', s)))
    out = {m[1]: plain(m[0]) for m in re.finditer(r'^define [^\n]*?@([\w.$]+)\([^\n]*\{\n.*?^\}', ir, flags=re.M | re.S)}
    out.update({m[1]: plain(m[2]) for m in re.finditer(r'^@(\w[\w.$]*) = ([^\n]*)', ir, flags=re.M) if not m[1].startswith(('switch.', 'llvm.'))})
    return out


def wasm(tree):
    subprocess.run(['sh', 'ipad/build.sh'], cwd=tree, capture_output=True, check=True)
    return hashlib.sha256(open(f'{tree}/ipad/dist/engine.wasm', 'rb').read()).hexdigest()


def git(*words):
    return subprocess.run(['git', *words], cwd=ROOT, capture_output=True, check=True).stdout


commit = sys.argv[1] if len(sys.argv) > 1 else git('merge-base', 'origin/main', 'HEAD').decode().strip()[:10]
with tempfile.TemporaryDirectory() as tmp, ThreadPoolExecutor(os.cpu_count()) as pool:
    old, new = tmp + '/old', tmp + '/new'
    os.mkdir(old)
    # (the modules' host in the core reads two headers of modules/: those of each tree that it has)
    had = git('ls-tree', '-r', '--name-only', commit, *HEADERS).decode().split()
    subprocess.run(['tar', '-x', '-C', old], input=git('archive', commit, 'app', CORE, 'ipad', *had), check=True)
    for d in ('app', CORE, 'ipad'):
        shutil.copytree(f'{ROOT}/{d}', f'{new}/{d}', ignore=shutil.ignore_patterns('dist', 'build', 'node_modules'))
    for h in HEADERS:
        if os.path.isfile(f'{ROOT}/{h}'):
            os.makedirs(os.path.dirname(f'{new}/{h}'), exist_ok=True)
            shutil.copy(f'{ROOT}/{h}', f'{new}/{h}')
    was, now = c_files(old), c_files(new)
    before = dict(zip(was, pool.map(lambda f: pieces(old, f, was[f]), was)))
    after = dict(zip(now, pool.map(lambda f: pieces(new, f, now[f]), now)))
    same, other = 0, []
    for f in sorted(was | now):
        a, b = before.get(f, {}), after.get(f, {})
        for name in sorted(a.keys() | b.keys()):
            if a.get(name) == b.get(name): same += 1
            else: other.append(f"  {'gone   ' if name not in b else 'new    ' if name not in a else 'DIFFERS'}  {name}  ({f})")
    print(f'against {commit}: {same} functions and tables the same, {len(other)} not')
    print('\n'.join(other) + '\n' * bool(other), end='')
    a, b = wasm(old), wasm(new)
    print('engine.wasm: the same to the last byte' if a == b else f'engine.wasm DIFFERS ({a[:12]} -> {b[:12]})')
    sys.exit(a != b or any('DIFFERS' in o for o in other))
