#!/usr/bin/env python3
"""The modules that are built into Atelier: writes apple/Core/modules, one small file for each module of modules/ and the list.

  python3 apple/tools/modules.py           writes them (after a module came in, or left)
  python3 apple/tools/modules.py --check   writes nothing; fails when the ones in the tree are not what it would write
  python3 apple/tools/modules.py --into DIR [Debug]
                                           what the modules say of themselves (module.json, sounds.json, art) into DIR/<id>:
                                           Xcode runs it when it builds Atelier (apple/project.yml)

The example (a folder whose name ends in .example) is in debug builds only: the tests and the pictures of the screens have it.
SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky)."""
import os, re, shutil, sys
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SRC, OUT = os.path.join(ROOT, 'modules'), os.path.join(ROOT, 'apple', 'Core', 'modules')
NOTE = '/* Written by apple/tools/modules.py: not by hand. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */\n'

IDS = sorted(n for n in os.listdir(SRC) if os.path.isfile(os.path.join(SRC, n, 'module.json')))
def example(i): return i.endswith('.example')
def when(i, text): return f'#ifdef DEBUG\n{text}#endif\n' if example(i) else text

def files():
    ids, out, names = IDS, {}, []
    for i in ids:
        ext = 'c' if os.path.isfile(os.path.join(SRC, i, 'src', 'module.c')) else 'cpp'
        name = re.sub('[.-]', '_', i); names.append(name)
        out[f'{name}.{ext}'] = NOTE + when(i, f'#include "../../../modules/{i}/src/module.{ext}"\n')
    out['glow_modules.c'] = (NOTE + '#include "glow_agm.h"\n' + ''.join(when(i, f'extern const agm_module agm_{n};\n') for i, n in zip(ids, names))
        + 'static const agm_module *const ALL[] = {\n' + ''.join(when(i, f'  &agm_{n},\n') for i, n in zip(ids, names)) + '  0 };   /* (0: the end) */\n'
        + 'int glow_agm_count(void) { return (int)(sizeof ALL / sizeof *ALL) - 1; }\n'
        + 'const agm_module *glow_agm_at(int i) { return i >= 0 && i < glow_agm_count() ? ALL[i] : 0; }\n')
    return out

if '--into' in sys.argv:
    to, debug = sys.argv[sys.argv.index('--into') + 1], sys.argv[-1] == 'Debug'
    if os.path.basename(to) != 'modules': sys.exit('--into: the folder is to be called modules')
    shutil.rmtree(to, ignore_errors=True)
    for i in IDS:
        if example(i) and not debug: continue
        os.makedirs(os.path.join(to, i))
        for n in ('module.json', 'sounds.json'):
            if os.path.isfile(os.path.join(SRC, i, n)): shutil.copy(os.path.join(SRC, i, n), os.path.join(to, i, n))
        if os.path.isdir(os.path.join(SRC, i, 'art')): shutil.copytree(os.path.join(SRC, i, 'art'), os.path.join(to, i, 'art'))
    sys.exit()

want = files()
have = {}
if os.path.isdir(OUT):
    for n in os.listdir(OUT):
        with open(os.path.join(OUT, n), encoding='utf-8') as f: have[n] = f.read()
if '--check' in sys.argv:
    if want != have: sys.exit('apple/Core/modules is not what modules/ asks for: run python3 apple/tools/modules.py')
    print(f'ok   the list of modules is up to date ({len(want) - 1})')
else:
    os.makedirs(OUT, exist_ok=True)
    for n in set(have) - set(want): os.remove(os.path.join(OUT, n))
    for n, t in want.items():
        with open(os.path.join(OUT, n), 'w', encoding='utf-8', newline='\n') as f: f.write(t)
    print(f'{len(want) - 1} modules')
