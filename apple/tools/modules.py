#!/usr/bin/env python3
"""The modules that are built into Atelier: writes apple/Core/modules, one small file for each module of modules/ and the list,
and apple/Atelier/ModuleArt.xcassets, their drawings.

  python3 apple/tools/modules.py           writes them (after a module came in, or left)
  python3 apple/tools/modules.py --check   writes nothing; fails when the ones in the tree are not what it would write
  python3 apple/tools/modules.py --into DIR [Debug]
                                           what the modules say of themselves (module.json, sounds.json, art) into DIR/<id>:
                                           Xcode runs it when it builds Atelier (apple/project.yml)

The example (a folder whose name ends in .example) is in debug builds only: the tests and the pictures of the screens have it.
SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky)."""
import json, os, re, shutil, sys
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

# A module's drawings (.svg) as Xcode's store of pictures has them: iOS draws no .svg from a plain file.
ART = os.path.join(ROOT, 'apple', 'Atelier', 'ModuleArt.xcassets')
INFO = {'info': {'author': 'xcode', 'version': 1}}
def drawings():
    out = {'Contents.json': json.dumps(INFO, indent=2) + '\n'}
    for i in IDS:
        for at, _, names in sorted(os.walk(os.path.join(SRC, i, 'art'))):
            for n in sorted(names):
                if not n.endswith('.svg'): continue
                rel = os.path.relpath(os.path.join(at, n), os.path.join(SRC, i)).replace(os.sep, '/')
                name = re.sub('[^A-Za-z0-9]', '_', i + '_' + rel[:-4])        # (GlowInstrument.drawing)
                with open(os.path.join(at, n), encoding='utf-8') as f: out[f'{name}.imageset/{n}'] = f.read()
                out[f'{name}.imageset/Contents.json'] = json.dumps({'images': [{'filename': n, 'idiom': 'universal'}], **INFO, 'properties': {'preserves-vector-representation': True}}, indent=2) + '\n'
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

def there(folder):
    have = {}
    for at, _, names in os.walk(folder):
        for n in names:
            p = os.path.join(at, n)
            with open(p, encoding='utf-8') as f: have[os.path.relpath(p, folder).replace(os.sep, '/')] = f.read()
    return have
def write(folder, want):
    for n in set(there(folder)) - set(want):
        os.remove(os.path.join(folder, n))
        if '/' in n and not os.listdir(os.path.dirname(os.path.join(folder, n))): os.rmdir(os.path.dirname(os.path.join(folder, n)))
    for n, t in want.items():
        os.makedirs(os.path.dirname(os.path.join(folder, n)), exist_ok=True)
        with open(os.path.join(folder, n), 'w', encoding='utf-8', newline='\n') as f: f.write(t)

want, art = files(), drawings()
if '--check' in sys.argv:
    if want != there(OUT) or art != there(ART): sys.exit('apple/Core/modules or Atelier/ModuleArt.xcassets is not what modules/ asks for: run python3 apple/tools/modules.py')
    print(f'ok   the list of modules is up to date ({len(want) - 1})')
else:
    write(OUT, want); write(ART, art)
    print(f'{len(want) - 1} modules')
