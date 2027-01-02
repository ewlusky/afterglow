#!/usr/bin/env python3
"""The modules that are built into the apps: writes apple/Core/modules, one small file for each module of modules/ and the list,
and apple/Atelier/ModuleArt.xcassets, their drawings.

  python3 apple/tools/modules.py           writes them (after a module came in, or left)
  python3 apple/tools/modules.py --check   writes nothing; fails when the ones in the tree are not what it would write
  python3 apple/tools/modules.py --into DIR [Debug]
                                           what the modules say of themselves (module.json, sounds.json, art) into DIR/<id>:
                                           Xcode runs it when it builds either app (apple/project.yml)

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
    # (a module that draws its own face shows a second name: module.json, look.face.draw)
    def draws(i):
        with open(os.path.join(SRC, i, 'module.json'), encoding='utf-8') as f: look = json.load(f).get('look') or {}
        return isinstance(look.get('face'), dict) and 'draw' in look['face']
    out['glow_modules.c'] = (NOTE + '#include "glow_agm.h"\n' + ''.join(when(i, f'extern const agm_module agm_{n};\n' + (f'extern const agm_face agm_face_{n};\n' if draws(i) else '')) for i, n in zip(ids, names))
        + 'static const agm_module *const ALL[] = {\n' + ''.join(when(i, f'  &agm_{n},\n') for i, n in zip(ids, names)) + '  0 };   /* (0: the end) */\n'
        + 'static const agm_face *const FACES[] = {   /* the face each draws itself, in the same order (0: it draws none) */\n' + ''.join(when(i, f'  &agm_face_{n},\n' if draws(i) else '  0,\n') for i, n in zip(ids, names)) + '  0 };\n'
        + 'int glow_agm_count(void) { return (int)(sizeof ALL / sizeof *ALL) - 1; }\n'
        + 'const agm_module *glow_agm_at(int i) { return i >= 0 && i < glow_agm_count() ? ALL[i] : 0; }\n'
        + 'const agm_face *glow_agm_face_at(int i) { return i >= 0 && i < glow_agm_count() ? FACES[i] : 0; }\n')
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

# Chains of effects that are ready to use (chains.json), by the modules' own names: what is wrong with them, in words.
CHAINS = os.path.join(SRC, 'chains.json')
def chains():
    with open(CHAINS, encoding='utf-8') as f: all = json.load(f)['chains']
    def read(i, n):
        with open(os.path.join(SRC, i, n), encoding='utf-8') as f: return json.load(f)
    bad, had = [], set()
    for c in all:
        say = lambda t: bad.append(f"chains.json, {c.get('id')}: {t}")
        if not re.fullmatch('[a-z0-9]+(-[a-z0-9]+)*', c.get('id', '')) or c['id'] in had: say('an id of its own, in small letters')
        had.add(c.get('id'))
        if not 0 < len(c.get('name', '')) <= 24 or not 0 < len(c.get('about', '')) <= 90: say('a name of at most 24 letters, and about of at most 90')
        if c.get('for') not in ('drums', 'bass', 'any', 'everything'): say('for is drums, bass, any or everything')
        if not 1 <= len(c.get('effects', [])) <= 4: say('one to four effects')
        for e in c.get('effects', []):
            i = e.get('module')
            if i not in IDS or example(i) or read(i, 'module.json')['kind'] != 'effect': say(f'no effect here is called {i}'); continue
            if e.get('sound') not in [s['name'] for s in read(i, 'sounds.json')['sounds']]: say(f"{i} has no sound {e.get('sound')}")
            rows = {r['key']: r for r in read(i, 'module.json')['rows']}
            knobs = e.get('knobs', {})
            if not isinstance(knobs, dict): say(f'{i}: knobs is a list of names with a number each'); continue
            for k, v in knobs.items():
                if k not in rows: say(f'{i} has no knob {k}')
                elif type(v) not in (int, float): say(f'{i}: {k} takes a number')
                elif not rows[k]['min'] <= v <= rows[k]['max']: say(f"{i}: {k} goes from {rows[k]['min']} to {rows[k]['max']}")
                elif rows[k].get('unit') in ('bool', 'enum', 'count') and v != int(v): say(f'{i}: {k} takes whole numbers')
    return bad
bad = chains()
if bad: sys.exit('\n'.join(bad))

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
    shutil.copy(CHAINS, os.path.join(to, 'chains.json'))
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
