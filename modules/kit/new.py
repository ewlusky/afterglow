#!/usr/bin/env python3
"""A new module to start from: a small finished one under your own name, which passes the check at once.

    python modules/kit/new.py atelier.syn.glass "Glass"        an instrument (atelier.drum.<name>: a drum machine)
    python modules/kit/new.py atelier.eff.rust "Rust"          an effect
    python modules/kit/new.py ... --into DIR                   the folder goes into DIR and not beside the other modules

Change it piece by piece and run the check after each: then you always know which change broke it.
SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky)."""
import argparse, json, os, re, shutil, sys
HERE = os.path.dirname(os.path.abspath(__file__)); MODULES = os.path.dirname(HERE)
FROM = {'syn': 'atelier.syn.example', 'drum': 'atelier.syn.example', 'eff': 'kit/start/atelier.eff.start'}
SPEC = '''# {name}

One sentence: what it is good for, and what nothing else in Atelier does.

## What the fingers do

{touch}

## How the sound is made

The parts and their order, in words, with the formulas that matter.

## Where it comes from

The source of every idea, piece of code, wave and picture, with its licence. No GPL code, no recordings, no other maker's names.
This folder began as a copy of `{old}` (MIT): say what is left of it.

## What it looks like

The one idea behind its face, and what in it moves with the sound.

## What is unfinished

What you know is missing, what you could not test, and your questions.
'''
TOUCH = {'eff': 'Which knobs one plays while the music runs, and what they do at both ends. Say so if it takes notes.',
         'syn': 'Strike, press, slide, bend and lift: what each one does, in every sound.'}


def change(path, *pairs):
    with open(path, encoding='utf-8') as f: s = f.read()
    for old, new in pairs:
        s, n = re.subn(old, lambda m: new, s)
        if not n: sys.exit(f'new.py: {os.path.basename(path)} of the example is not as expected: {old}')
    with open(path, 'w', encoding='utf-8', newline='\n') as f: f.write(s)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('id'); ap.add_argument('name'); ap.add_argument('--into', default=MODULES, metavar='DIR')
    a = ap.parse_args()
    m = re.fullmatch(r'atelier\.(syn|drum|eff)\.[a-z0-9][a-z0-9-]*', a.id)
    if not m: sys.exit('new.py: the id is atelier.syn.<name>, atelier.drum.<name> or atelier.eff.<name>, in small letters, digits and dashes')
    name = a.name.strip()
    if not 0 < len(name) <= 24: sys.exit('new.py: a name of at most 24 letters')
    kind, to = m.group(1), os.path.join(a.into, a.id)
    if os.path.exists(to) or os.path.exists(os.path.join(MODULES, a.id)): sys.exit(f'new.py: there is a module {a.id} already')
    old = os.path.basename(FROM[kind]); c = lambda i: re.sub('[.-]', '_', i)
    shutil.copytree(os.path.join(MODULES, FROM[kind]), to, ignore=shutil.ignore_patterns('test', '__pycache__', 'SPEC.md'))
    with open(os.path.join(to, 'module.json'), encoding='utf-8') as f: family = 'drums' if kind == 'drum' else json.load(f)['family']
    q = lambda key, v: (rf'"{key}":\s*"[^"]*"', f'"{key}": {json.dumps(v, ensure_ascii=False)}')
    # (only the first of each: rows, sockets and pages have names too)
    path = os.path.join(to, 'module.json')
    with open(path, encoding='utf-8') as f: s = f.read()
    for old_, new in (q('id', a.id), q('name', name), q('about', 'Not described yet.'), q('family', family), (r'"version":\s*\d+', '"version": 1')):
        s = re.sub(old_, lambda _: new, s, count=1)
    d = json.loads(s)
    if (d['id'], d['name'], d['family'], d['version']) != (a.id, name, family, 1): sys.exit('new.py: module.json of the example is not as expected')
    with open(path, 'w', encoding='utf-8', newline='\n') as f: f.write(s)
    change(os.path.join(to, 'src', 'module.c'), (re.escape(f'AGM_EXPORT({c(old)})'), f'AGM_EXPORT({c(a.id)})'), (re.escape(f'"{old}"'), f'"{a.id}"'))
    with open(os.path.join(to, 'SPEC.md'), 'w', encoding='utf-8', newline='\n') as f: f.write(SPEC.format(name=name, old=old, touch=TOUCH.get(kind, TOUCH['syn'])))
    here = os.path.relpath(to).replace(os.sep, '/') if os.path.splitdrive(os.path.abspath(to))[0] == os.path.splitdrive(os.getcwd())[0] else to
    print(f'''{here} is there, and passes the check. Now:
  1. write its SPEC.md, one page
  2. describe it in module.json: about, tags, rows. A row's key and place can never change once the module is in the app
  3. make the sound in src/module.c, the sounds in sounds.json, and a face of its own in art/ and module.json's look
     python modules/kit/check.py {here}
     python modules/kit/check.py {here} --wav OUT
     python modules/kit/face.py {here} face.html
  4. when it says OK, write the page that goes with it, and fill in its last three lists
     python modules/kit/check.py {here} --report report.md''')


if __name__ == '__main__': main()
