#!/usr/bin/env python3
"""Checks a module the way the app's side does. It plays nothing aloud.

    python modules/kit/check.py modules/atelier.syn.example             everything
    python modules/kit/check.py modules/<id> --wav OUT                  and writes each sound's phrase as a wav file
    python modules/kit/check.py modules/<id> --pack FOLDER              with the files of its pack from a folder
    python modules/kit/check.py modules/<id> --report PAGE.md           and writes the page that goes with the module
    python modules/kit/check.py modules/<id> --numbers NUMBERS.md       only measures it: loudness, brightness, each knob at five places
    python modules/kit/check.py modules/<id> --asan                     memory checks too (clang or gcc on Linux or a Mac)
    python modules/kit/check.py --all                                   every module in the folder, a few at a time (--part 2/3: a third)

It needs Python 3.9 and a C compiler: clang or gcc, or on any computer `python -m pip install ziglang`. CC=... chooses one.
SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
"""
import argparse, concurrent.futures, io, json, math, os, platform, re, shutil, struct, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
MODULES = os.path.dirname(HERE)
KINDS = ['sound', 'effect', 'control', 'generator']
FAMILIES = ['keys', 'pluck', 'bass', 'lead', 'pad', 'strings', 'winds', 'voice', 'drums', 'loops', 'texture',
            'dynamics', 'tone', 'space', 'echo', 'motion', 'dirt', 'sequence', 'chords', 'utility']
UNITS = ['norm', 'pan', 'bool', 'enum', 'count', 'gain', 's', 'ms', 'hz', 'db', 'ratio', 'semis', 'deg', 'beats', 'percent']
STEPS = ('bool', 'enum', 'count')         # whole numbers only
VIEW = 256                               # AGM_VIEW in agm.h
PORTS = ['sound', 'notes', 'control']
HEADERS = set('math.h string.h stdint.h stddef.h stdbool.h float.h limits.h tgmath.h assert.h stdalign.h cmath cstring cstdint '
              'cstddef cfloat climits algorithm array utility type_traits limits new initializer_list complex numeric '
              'immintrin.h emmintrin.h xmmintrin.h arm_neon.h'.split())
MATHS = ('sin cos tan asin acos atan atan2 sinh cosh tanh asinh acosh atanh exp exp2 expm1 log log2 log10 log1p pow sqrt cbrt '
         'hypot floor ceil round trunc rint nearbyint lrint lround llrint llround fmod remainder modf frexp ldexp scalbn copysign fabs fmin fmax '
         'fma fdim erf erfc sincos').split()
ALLOWED = {m + s for m in MATHS for s in ('', 'f')} | set(
    'memcpy memmove memset memcmp strlen strcmp strncmp strchr strncpy __memcpy_chk __memset_chk __memmove_chk '
    '__stack_chk_fail __stack_chk_guard _GLOBAL_OFFSET_TABLE_ __assert_fail __muldc3 __mulsc3 __divdc3 __divsc3 '
    'bzero __bzero memset_pattern4 memset_pattern8 memset_pattern16 __sincos_stret __sincosf_stret __exp10 __exp10f'.split())   # (the last line: what a Mac's compiler makes of the ones above)
TEXT = {'.json', '.md', '.c', '.h', '.cpp', '.hpp', '.py', '.txt'}
ART = {'.svg': b'', '.png': b'\x89PNG\r\n\x1a\n', '.jpg': b'\xff\xd8\xff'}
CONTROLS = ('knob', 'switch', 'choice', 'envelope', 'steps', 'field', 'pad')
LETTERS = ('plain', 'round', 'serif', 'mono', 'wide', 'narrow')


class Problems:
    def __init__(self): self.fails, self.warns = [], []
    def fail(self, m): self.fails.append(m); print('FAIL ', m)
    def warn(self, m): self.warns.append(m); print('warn ', m)


def number(x): return isinstance(x, (int, float)) and not isinstance(x, bool) and math.isfinite(x)
def text(x, most): return isinstance(x, str) and 0 < len(x.strip()) and len(x) <= most


def read_json(path, p):
    def twice(pairs):
        d = {}
        for k, v in pairs:
            if k in d: raise ValueError(f'"{k}" is there twice')
            d[k] = v
        return d
    try:
        with open(path, encoding='utf-8') as f: return json.load(f, object_pairs_hook=twice)
    except (OSError, ValueError, RecursionError) as e:
        p.fail(f'{os.path.basename(path)}: {e}')


def check_files(folder, p):
    art = 0
    for d, dirs, files in os.walk(folder):
        dirs[:] = [x for x in dirs if x != '__pycache__']
        for n in files:
            f = os.path.join(d, n); rel = os.path.relpath(f, folder).replace(os.sep, '/')
            if os.path.islink(f): p.fail(f'{rel} is a link'); continue
            ext = os.path.splitext(n)[1].lower()
            if rel.startswith('art/') and ext in ART:
                art += os.path.getsize(f)
                with open(f, 'rb') as h: b = h.read()
                if len(b) > 2 << 20: p.fail(f'{rel} is over 2 MB')
                if not b.startswith(ART[ext]): p.fail(f'{rel} is not a {ext[1:]} file inside')
                if ext == '.svg' and (b'<svg' not in b or re.search(rb'<script|<foreignObject|<!ENTITY|\son\w+\s*=|(href|src)\s*=\s*["\'](?!#|data:image/)|url\(\s*["\']?(?!#)', b, re.I)):
                    p.fail(f'{rel}: a plain drawing only, with no scripts and nothing loaded from elsewhere')
                elif ext == '.svg' and re.search(rb'<(filter|text|style|mask|animate)\b|\bclass\s*=', b): p.warn(f'{rel}: iOS may not draw filters, text, style sheets, masks or animation in an svg. Draw words as paths, and put soft glows in a png')
            elif ext not in TEXT: p.fail(f'{rel}: only text files belong here ({" ".join(sorted(TEXT))}), and pictures in art. Recordings and waves go in a pack')
            elif os.path.getsize(f) > 1 << 20: p.fail(f'{rel} is over 1 MB')
    if art > 10 << 20: p.fail(f'art is {art / 1048576:.1f} MB; at most 10')
    if not os.path.isfile(os.path.join(folder, 'SPEC.md')): p.fail('SPEC.md is missing')
    src = os.path.join(folder, 'src')
    mains = [m for m in ('module.c', 'module.cpp') if os.path.isfile(os.path.join(src, m))]
    if len(mains) != 1: p.fail('src needs one file named module.c or module.cpp'); return None
    root = os.path.realpath(src)
    for d, _, files in os.walk(src):
        for n in files:
            f = os.path.join(d, n)
            with open(f, encoding='utf-8', errors='replace') as h: code = h.read()
            code = code.replace('\\\n', '')
            # comments become a space, as the compiler makes them, so that none can hide an include
            code = re.sub(r'//[^\n]*|/\*.*?(?:\*/|\Z)|("(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\')', lambda m: m.group(1) or ' ', code, flags=re.S)
            if re.search(r'\?\?[=/]|\bR"', code): p.fail(f'src/{n}: no trigraphs or raw strings')
            for m in re.finditer(r'^\s*(?:#|%:)\s*(include\w*|import|embed)\b\s*(.*)$', code, re.M):
                what = m.group(2).strip()
                a, q = re.match(r'<([^>]+)>', what), re.match(r'"([^"]+)"', what)
                if m.group(1) != 'include' or not (a or q): p.fail(f'src/{n}: write includes plainly, with "" or <>: {what[:60]}')
                elif a and a.group(1) not in HEADERS: p.fail(f'src/{n}: <{a.group(1)}> is not on the list of headers a module may use')
                elif q and q.group(1) != 'agm.h':
                    t = os.path.realpath(os.path.join(d, q.group(1)))
                    if not t.startswith(root + os.sep) or not os.path.isfile(t): p.fail(f'src/{n}: "{q.group(1)}" is not in src')
            if re.search(r'\b(__)?asm(__)?\b|\.incbin', code): p.fail(f'src/{n}: no assembler')
    return os.path.join(src, mains[0])


def light(c):
    v = [int(c[i:i + 2], 16) / 255 for i in (1, 3, 5)]
    v = [x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4 for x in v]
    return 0.2126 * v[0] + 0.7152 * v[1] + 0.0722 * v[2]


def look_moves(face, p):
    """What a face of items does with the sound, in words: a picture that only comes and goes is a lamp, and a face of lamps flashes."""
    items = [it for it in face['items'] if isinstance(it, dict)]
    heard = [it for it in items if it.get('as') == 'picture' and 'by' in it]
    lamps = [it for it in heard if it.get('move') in ('show', 'fade')]
    live = len(heard) - len(lamps) + sum(1 for it in items if it.get('as') == 'curve')
    if lamps and not live: p.warn(f'look.face: {len(lamps)} pictures follow the sound and all of them only show or fade: the face blinks, and nothing on it moves. Let the sound move something: a picture that turns, goes somewhere or grows, a curve, or a face the module draws itself')
    elif len(lamps) > 12 and len(lamps) > 3 * live: p.warn(f'look.face: of what follows the sound, {len(lamps)} pictures only show or fade and {live} things move. A face says more when what is heard moves')
    large = sorted((it for it in lamps if it['w'] * it['h'] > 34000), key=lambda it: -it['w'] * it['h'])       # (a quarter of what the eye takes in at once on an iPad)
    if large: p.warn(f'look.face: {len(large)} large pictures only show or fade with the sound (the largest, {large[0].get("file")}, is {large[0]["w"]:g} by {large[0]["h"]:g}). A part of the screen this large that goes light and dark more than three times a second is a flash, and a flash harms some people (WCAG 2.3.1): let them move instead, or make them small, or slow')
    drawn = {it.get('row') for it in items if it.get('as') in ('picture', 'value') and 'row' in it}
    for it in items:
        if it.get('as') in ('knob', 'switch', 'choice') and it.get('style') == 'none' and it.get('row') not in drawn: p.warn(f'look.face, {it["as"]} {it.get("row")}: its style is none, and no picture or value follows {it.get("row")}: nothing shows where it stands')


def check_look(folder, look, keys, p, plays=True):
    """The module's own style: colours, letters, knobs, and if it likes a face with its own artwork."""
    if look is None: return
    if not isinstance(look, dict): p.fail('look is an object'); return
    col = look.get('colors', {}); hexes = lambda c: isinstance(c, str) and re.fullmatch(r'#[0-9a-fA-F]{6}', c)
    if not isinstance(col, dict) or set(col) != {'back', 'panel', 'ink', 'accent', 'glow'} or not all(map(hexes, col.values())): p.fail('look.colors: back, panel, ink, accent and glow, each like "#102030"'); return
    for ground in ('back', 'panel'):
        a, b = sorted((light(col['ink']), light(col[ground]))); r = (b + 0.05) / (a + 0.05)
        if r < 4.5: p.fail(f'look.colors: ink on {ground} has a contrast of {r:.1f}; 4.5 is the least that can be read on a stage')
    if look.get('knob', 'arc') not in ('arc', 'cap', 'dot', 'bar'): p.fail('look.knob: arc, cap, dot or bar')
    if look.get('letters', 'plain') not in LETTERS: p.fail(f'look.letters: one of {", ".join(LETTERS)}')
    face = look.get('face')
    if face is None: return
    def picture(f): 
        if not isinstance(f, str) or not re.fullmatch(r'art/[A-Za-z0-9_-]+\.(svg|png|jpg)', f) or not os.path.isfile(os.path.join(folder, f)): p.fail(f'look.face: no picture {f!r} (art/name.svg, .png or .jpg)')
    try:
        h = face['height']
        if not number(h) or not 200 <= h <= 1000: p.fail('look.face.height: 200 to 1000 (the width is always 1000)'); return
        if 'art' in face: picture(face['art'])
        if 'draw' in face:                       # the module draws it itself (agm.h): the code is held to it when it runs
            dr = face['draw']; ok = isinstance(dr, dict) and not set(dr) - {'pictures', 'words'}
            pics, wds = (dr.get('pictures', []), dr.get('words', [])) if ok else ([], [])
            if 'items' in face: p.fail('look.face: a face is listed (items) or drawn by the module (draw), not both'); return
            if not ok or not isinstance(pics, list) or not isinstance(wds, list) or len(pics) > 256 or len(wds) > 256: p.fail('look.face.draw: { "pictures": [ up to 256 of art/name.svg, .png or .jpg ], "words": [ up to 256 texts ] }'); return
            for f in pics: picture(f)
            for w in wds:
                if not text(w, 60): p.fail(f'look.face.draw.words: each a text of 1 to 60 characters, not {w!r}'[:200])
            return
        touch = []
        for it in face['items']:
            kind = it['as']; at = f'look.face, {kind} {it.get("row") or it.get("rows") or it.get("text") or it.get("file") or ""}'
            x, y, w, t = (it[k] for k in ('x', 'y', 'w', 'h'))
            if not all(map(number, (x, y, w, t))) or x < 0 or y < 0 or w <= 0 or t <= 0 or x + w > 1000 or y + t > h: p.fail(f'{at}: it does not lie inside the face (1000 by {h})'); continue
            if 'color' in it and not hexes(it['color']): p.fail(f'{at}: color like "#102030"')
            if it.get('align', 'left') not in ('left', 'center', 'right') or it.get('letters', 'plain') not in LETTERS or it.get('blend', 'add') != 'add': p.fail(f'{at}: align is left, center or right; letters one of {", ".join(LETTERS)}; blend only "add"')
            if kind in CONTROLS:
                if w < 60 or t < 60: p.fail(f'{at}: at least 60 by 60, so that a finger hits it')
                for (o, a, b, c, d) in touch:
                    if x < a + c and a < x + w and y < b + d and b < y + t: p.fail(f'{at} lies over {o}')
                touch.append((at, x, y, w, t))
                rs = [] if kind == 'pad' else [it['x_row'], it['y_row']] if kind == 'field' else it['rows'] if kind in ('envelope', 'steps') else [it['row']]
                for k in rs:
                    if k not in keys: p.fail(f'{at}: no row {k!r}')
                    elif kind in ('switch', 'choice') and keys[k].get('unit') != {'switch': 'bool', 'choice': 'enum'}[kind]: p.fail(f'{at}: {k} is not a {kind}')
                if 'flip' in it and (kind != 'knob' or not isinstance(it['flip'], bool)): p.fail(f'{at}: flip is true or false, on a knob')
                if it.get('style', 'arc') not in ('arc', 'cap', 'dot', 'bar', 'none'): p.fail(f'{at}: style is arc, cap, dot, bar or none')
                if kind == 'pad':
                    if not isinstance(it.get('note'), int) or not 0 <= it['note'] <= 127 or not text(it.get('name'), 12): p.fail(f'{at}: note 0 to 127, and a name of 1 to 12 characters')
                    if not plays: p.fail(f'{at}: a pad plays a note, but there is no notes input')
            elif kind == 'text':
                if not text(it.get('text'), 60) or not number(it.get('size')) or it['size'] < 16: p.fail(f'{at}: text up to 60 characters, size 16 or more')
            elif kind == 'value':
                if it['row'] not in keys: p.fail(f'{at}: no row {it["row"]!r}')
                if not number(it.get('size')) or it['size'] < 16: p.fail(f'{at}: size 16 or more')
            elif kind == 'picture':
                picture(it['file'])
                r = keys.get(it.get('row'))
                if 'row' in it and (r is None or 'by' in it): p.fail(f'{at}: no row {it["row"]!r}' if r is None else f'{at}: it moves by a view number or with a row, not both')
                if 'at' in it and (r is None or r.get('unit') not in ('bool', 'enum', 'count') or not number(it['at']) or not r['min'] <= it['at'] <= r['max']): p.fail(f'{at}: at is one value of a switch, a choice or a count')
                if ('by' in it or 'row' in it) and (not isinstance(it.get('by', 0), int) or not 0 <= it.get('by', 0) < VIEW or it.get('move') not in ('turn', 'fade', 'show', 'right', 'up', 'grow') or not number(it.get('to'))): p.fail(f'{at}: by (a view number 0 to {VIEW - 1}) or row, move (turn, fade, show, right, up, grow) and to (how far)')
            elif kind == 'curve':
                a, c = it['view']
                if not isinstance(a, int) or not isinstance(c, int) or a < 0 or c < 2 or a + c > VIEW: p.fail(f'{at}: view is [first, count] inside 0 to {VIEW - 1}')
                if it.get('draw', 'line') not in ('line', 'fill', 'mirror', 'bars', 'dots', 'ring') or not number(it.get('line', 4)) or not 1 <= it.get('line', 4) <= 40: p.fail(f'{at}: draw is line, fill, mirror, bars, dots or ring, and line (how thick) 1 to 40')
            else: p.fail(f'look.face: as {kind!r} is not {", ".join(CONTROLS)}, text, value, picture or curve')
        if not touch: p.fail('look.face: put some controls on it')
        look_moves(face, p)
    except (KeyError, TypeError, ValueError, AttributeError) as e: p.fail(f'look.face: {{ height, art, items: [ {{ as, x, y, w, h, ... }} ] }} ({type(e).__name__}: {e})')


def check_module_json(folder, p):
    m = read_json(os.path.join(folder, 'module.json'), p)
    if m is None: return None
    if not isinstance(m, dict): p.fail('module.json must be one object'); return None
    mid = m.get('id'); start = len(p.fails)
    if mid != os.path.basename(os.path.normpath(os.path.abspath(folder))): p.fail(f'id {mid!r} is not the folder\'s name')
    if not isinstance(mid, str) or not re.fullmatch(r'[a-z][a-z0-9]*(\.[a-z0-9][a-z0-9-]*)+', mid): p.fail('id: lower case with dots, like atelier.syn.name')
    if m.get('kind') not in KINDS: p.fail(f'kind must be one of {", ".join(KINDS)}')
    if m.get('family') not in FAMILIES: p.fail(f'family must be one of {", ".join(FAMILIES)}')
    if not text(m.get('name'), 20): p.fail('name: 1 to 20 characters')
    if not text(m.get('about'), 120): p.fail('about: one sentence that says what it is good for, up to 120 characters')
    if not isinstance(m.get('version'), int) or m['version'] < 1: p.fail('version: a whole number from 1')
    tags = m.get('tags', [])
    if not isinstance(tags, list) or len(tags) > 8 or not all(text(t, 20) and t == t.lower() for t in tags): p.fail('tags: up to 8 words in lower case')
    caps = m.get('caps') if isinstance(m.get('caps'), dict) else {}
    if caps.get('abi') != 1: p.fail('caps.abi must be 1')
    q8 = caps.get('loadQ8')
    if not isinstance(q8, int) or not 0 < q8 <= 256: p.fail('caps.loadQ8: 1 to 256')
    elif q8 > 38: p.warn(f'caps.loadQ8 {q8} is over the ceiling of 38 (15 % of a core)')
    if not text(caps.get('loadFrom'), 80): p.fail('caps.loadFrom: "guess", or the device and date it was measured on')

    rows = m.get('rows')
    if not isinstance(rows, list) or not 1 <= len(rows) <= 512: p.fail('rows: 1 to 512 knobs'); return None
    keys = {}
    for i, r in enumerate(rows):
        if not isinstance(r, dict): p.fail(f'rows[{i}] is not an object'); return None
        k = r.get('key'); at = f'row {k!r}'
        if not isinstance(k, str) or not re.fullmatch(r'[a-z][A-Za-z0-9.]{0,39}', k): p.fail(f'{at}: key is letters, digits and dots, from a lower-case letter'); continue
        if k in keys: p.fail(f'{at} is there twice')
        keys[k] = r
        if r.get('index') != i: p.fail(f'{at}: index must be {i}')
        if not text(r.get('name'), 16): p.fail(f'{at}: name, 1 to 16 characters')
        if r.get('unit') not in UNITS: p.fail(f'{at}: unit must be one of {", ".join(UNITS)}')
        if not all(number(r.get(x)) for x in ('min', 'def', 'max')) or not r['min'] <= r['def'] <= r['max'] or r['min'] == r['max']:
            p.fail(f'{at}: numbers with min <= def <= max, and min < max'); r.update(min=0, max=1); r['def'] = 0; continue
        if r.get('curve', 'lin') not in ('lin', 'log'): p.fail(f'{at}: curve is lin or log')
        if r.get('curve') == 'log' and r['min'] <= 0: p.fail(f'{at}: a log curve needs min above 0')
        if r['unit'] == 'count' and any(r[x] != int(r[x]) for x in ('min', 'def', 'max')): p.fail(f'{at}: count goes in whole numbers')
        if r['unit'] in ('bool', 'enum'):
            if any(r[x] != int(r[x]) for x in ('min', 'def', 'max')) or r['min'] != 0: p.fail(f'{at}: {r["unit"]} counts in whole numbers from 0')
            if r['unit'] == 'bool' and r['max'] != 1: p.fail(f'{at}: bool goes from 0 to 1')
            if r['unit'] == 'enum':
                c = r.get('choices')
                if not isinstance(c, list) or len(c) != int(r['max']) + 1 or not all(text(x, 16) for x in c): p.fail(f'{at}: choices, a name for each number from 0 to max')
    if sum(r.get('main') is True for r in rows) > 8: p.fail('at most 8 rows are main')
    elif not any(r.get('main') is True for r in rows): p.fail('mark the best knobs to play with as main, up to 8')

    ports, seen = m.get('ports'), set()
    if not isinstance(ports, list) or not ports: p.fail('ports: the list of sockets'); return None
    n = {(k, d): 0 for k in PORTS for d in ('in', 'out')}
    for q in ports:
        if not isinstance(q, dict): p.fail(f'port {q!r}: an object with key, name, kind and dir'); continue
        wrong = [w for w, bad in ((f'kind is one of {", ".join(PORTS)}', q.get('kind') not in PORTS), ('dir is in or out', q.get('dir') not in ('in', 'out')),
                                  ('name has 1 to 16 characters', not text(q.get('name'), 16)), ('key is a word that no other port has', not isinstance(q.get('key'), str) or q['key'] in seen)) if bad]
        if wrong: p.fail(f'port {q.get("key")!r}: {"; ".join(wrong)}'); continue
        seen.add(q['key']); n[q['kind'], q['dir']] += 1
        if q['kind'] == 'control' and q['dir'] == 'in': p.fail(f'port {q["key"]}: every knob is a control input already, leave it out')
        if q['kind'] == 'control' and q.get('min') not in (0, -1): p.fail(f'port {q["key"]}: min is 0 or -1, for 0..1 or -1..1')
    if max(n.values()) > 8: p.fail('at most 8 sockets of one kind and direction')
    if n['notes', 'in'] > 1: p.fail('one notes input at most in version 1')
    need = {'sound': [('notes', 'in'), ('sound', 'out')], 'effect': [('sound', 'in'), ('sound', 'out')], 'control': [('control', 'out')], 'generator': [('notes', 'out')]}
    for k in need.get(m.get('kind'), []):
        if not n[k]: p.fail(f'a module of kind {m["kind"]} needs a {k[0]} {k[1]}put')

    def row(where, key):
        if key not in keys: p.fail(f'{where}: no row {key!r}')
    faces = m.get('faces') if isinstance(m.get('faces'), dict) else {}
    pages, shown = faces.get('panel'), set()
    if not isinstance(pages, list) or not pages: p.fail('faces.panel: at least one page')
    try:
        for pg in pages or []:
            if not text(pg.get('name'), 12): p.fail('faces.panel: a page needs a name of 1 to 12 characters')
            for sec in pg['sections']:
                if 'name' in sec and not text(sec['name'], 16): p.fail('faces.panel: a section\'s name has 1 to 16 characters')
                for it in sec['items']:
                    kind = it.get('as'); rs = it.get('rows') if kind in ('envelope', 'steps') else [it.get('row')]
                    if kind not in ('knob', 'switch', 'choice', 'envelope', 'steps'): p.fail(f'faces.panel: as {kind!r} is not knob, switch, choice, envelope or steps')
                    if kind == 'envelope' and len(rs or []) != 4: p.fail('faces.panel: an envelope has four rows: attack, decay, sustain, release')
                    if kind == 'steps' and not 2 <= len(rs or []) <= 32: p.fail('faces.panel: steps have 2 to 32 rows')
                    for k in rs or []:
                        row('faces.panel', k); shown.add(k)
                        if k in keys and kind in ('switch', 'choice') and keys[k].get('unit') != {'switch': 'bool', 'choice': 'enum'}[kind]: p.fail(f'faces.panel: {k} is not a {kind}')
    except (KeyError, TypeError, AttributeError): p.fail('faces.panel: pages, each { name, sections: [ { name, items: [ { as, row } ] } ] }')
    for k in keys:
        if k not in shown: p.warn(f'row {k} is on no page of the panel')
    pad = faces.get('lightpad'); notes = []
    try:
        if pad['as'] == 'field':
            row('faces.lightpad x', pad['x']); row('faces.lightpad y', pad['y'])
            if 'press' in pad: row('faces.lightpad press', pad['press'])
        elif pad['as'] == 'squares':
            if len(pad['squares']) != 25: p.fail('faces.lightpad: 25 squares, null for an empty one')
            for i, sq in enumerate(pad['squares']):
                if sq is None: continue
                at = f'square {i}'; kind = sq['as']
                if kind == 'note':
                    if not isinstance(sq['note'], int) or not 0 <= sq['note'] <= 127: p.fail(f'{at}: note 0 to 127')
                    else: notes.append(sq['note'])
                    if not n['notes', 'in']: p.fail(f'{at}: a note, but there is no notes input')
                elif kind in ('hold', 'knob', 'switch', 'choice'):
                    row(at, sq['row']); r = keys.get(sq['row'])
                    v = sq.get('to') if kind == 'hold' else sq.get('value') if kind == 'choice' else None
                    if kind in ('hold', 'choice') and r and not (number(v) and r['min'] <= v <= r['max']): p.fail(f'{at}: {"to" if kind == "hold" else "value"} must be inside the row\'s min and max')
                else: p.fail(f'{at}: as {kind!r} is not note, hold, knob, switch or choice')
                if kind in ('note', 'hold') and not text(sq.get('name'), 12): p.fail(f'{at}: a name of 1 to 12 characters')
        else: p.fail('faces.lightpad: as is squares or field')
    except (KeyError, TypeError): p.fail('faces.lightpad: { as: "field", x, y } or { as: "squares", squares: [25] }')

    pen = faces.get('pencil')
    if pen is not None:
        if not isinstance(pen, dict): p.fail('faces.pencil: { press, tilt, roll, squeeze, assign }'); pen = {}
        for k, v in pen.items():
            at = f'faces.pencil {k}'
            if k == 'assign':
                if not isinstance(v, bool): p.fail(f'{at}: true or false')
                continue
            if k not in ('press', 'tilt', 'roll', 'squeeze'): p.fail(f'{at}: only press, tilt, roll, squeeze and assign'); continue
            r = v.get('row') if isinstance(v, dict) else None
            if not isinstance(r, str) or r not in keys: p.fail(f'{at}: no row {r!r}'); continue
            if r not in shown: p.fail(f'{at}: {r} is on no page of the panel, so it could be reached only with a Pencil')
            unit = keys[r].get('unit')
            if k == 'squeeze':
                if unit not in ('bool', 'enum'): p.fail(f'{at}: {r} is not a switch or a choice')
            else:
                if unit in STEPS: p.fail(f'{at}: {r} goes in steps; it needs a knob that glides')
                if not number(v.get('amount')) or not -1 <= v['amount'] <= 1 or v['amount'] == 0: p.fail(f'{at}: amount is -1 to 1, and not 0')

    check_look(folder, m.get('look'), keys, p, n['notes', 'in'] > 0)

    phrase = m.get('phrase', [])
    if n['notes', 'in'] and not phrase: p.fail('phrase: a few notes that show it off')
    if not isinstance(phrase, list) or len(phrase) > 64: p.fail('phrase: up to 64 notes'); phrase = []
    for q in phrase:
        ok = isinstance(q, dict) and all(number(q.get(k)) for k in ('at', 'len', 'note', 'strike')) and 0 <= q['at'] and 0 < q['len'] and q['at'] + q['len'] <= 32 \
            and isinstance(q['note'], int) and 0 <= q['note'] <= 127 and 0 < q['strike'] <= 1 and number(q.get('press', 0)) and 0 <= q.get('press', 0) <= 1 \
            and number(q.get('slide', 0)) and -1 <= q.get('slide', 0) <= 1
        if not ok: p.fail(f'phrase {q!r}: at and len in beats (up to 32), note, strike, and if you like press and slide'); phrase = []; break
    return dict(m=m, rows=rows, keys=keys, n=n, ctl=[q.get('min', 0) for q in ports if isinstance(q, dict) and q.get('kind') == 'control' and q.get('dir') == 'out'],
                notes=notes, phrase=phrase) if len(p.fails) == start else None


def check_sounds(folder, d, p):
    s = read_json(os.path.join(folder, 'sounds.json'), p)
    if s is None: return []
    out, names = [], set()
    if not isinstance(s, dict) or not isinstance(s.get('sounds'), list) or not s['sounds']: p.fail('sounds.json: { "sounds": [ at least one ] }'); return []
    if len(s['sounds']) > 1024: p.fail('at most 1024 sounds'); return []
    for x in s['sounds']:
        if not isinstance(x, dict) or not text(x.get('name'), 24) or x['name'] in names: p.fail(f'sounds.json: a name of its own, 1 to 24 characters: {x!r}'[:200]); continue
        names.add(x['name'])
        if x.get('family', FAMILIES[0]) not in FAMILIES: p.fail(f'sound {x["name"]}: family {x["family"]!r}')
        t = x.get('tags', [])
        if not isinstance(t, list) or len(t) > 8 or not all(text(q, 20) and q == q.lower() for q in t): p.fail(f'sound {x["name"]}: tags, up to 8 words in lower case')
        v = [float(r['def']) for r in d['rows']]
        knobs = x.get('knobs', {})
        if not isinstance(knobs, dict): p.fail(f'sound {x["name"]}: knobs is an object of row keys and values'); continue
        for k, val in knobs.items():
            r = d['keys'].get(k)
            if not r: p.fail(f'sound {x["name"]}: no row {k!r}')
            elif not number(val) or not r['min'] <= val <= r['max'] or (r['unit'] in STEPS and val != int(val)): p.fail(f'sound {x["name"]}: {k} {val!r} is outside {r["min"]} to {r["max"]}')
            else: v[r['index']] = float(val)
        out.append((x['name'], v, x.get('family', d['m']['family']) not in ('drums', 'loops', 'texture')))
    return out


def draws(m):
    """Does the module draw its own face (look.face.draw)?"""
    look = m.get('look'); face = look.get('face') if isinstance(look, dict) else None
    return isinstance(face, dict) and isinstance(face.get('draw'), dict)


def gen_h(d, sounds):
    def f(x): return f'{float(x)!r}f'.replace('inff', '0.0f')
    def s(x): return '"' + ''.join(chr(b) if 32 <= b < 127 and b not in (34, 92, 63) else f'\\{b:03o}' for b in x.encode()) + '"'
    mid = d['m']['id']; n = d['n']; ph = d['phrase'] or [dict(at=0, len=1, note=60, strike=0.8)]
    face = (d['m'].get('look') or {}).get('face') or {}
    chord = list(dict.fromkeys(d['notes']))[:8] or [48, 52, 55, 60, 64, 67, 72, 76]
    if not n['notes', 'in']: ph = []
    rows = ',\n'.join(f'  {{ {s(r["key"])}, {f(r["def"])}, {f(r["min"])}, {f(r["max"])}, {int(r["unit"] in STEPS)}, {int(r.get("curve") == "log")} }}' for r in d['rows'])
    return f'''/* written by check.py */
#define M agm_{re.sub("[.-]", "_", mid)}
#define MODULE_ID {s(mid)}
#ifdef __cplusplus
extern "C"
#else
extern
#endif
const agm_module M;
typedef struct {{ const char *key; float def, min, max; int steps, log; }} Row;
static const Row ROWS[] = {{
{rows} }};
enum {{ N_ROWS = {len(d["rows"])}, N_SOUNDS = {len(sounds)}, N_PHRASE = {len(ph)}, N_CHORD = {len(chord)}, N_NOTES_IN = {n["notes", "in"]}, N_NOTES_OUT = {n["notes", "out"]},
  N_SOUND_IN = {n["sound", "in"]}, N_SOUND_OUT = {n["sound", "out"]}, N_CONTROL_OUT = {n["control", "out"]} }};
static const char *const SOUND_NAME[] = {{ {", ".join(s(a) for a, _, _ in sounds)} }};
static const int SOUND_PITCHED[] = {{ {', '.join(str(int(t)) for _, _, t in sounds)} }};   /* 0: drums, loops and textures */
static const float SOUND_KNOBS[][{len(d["rows"])}] = {{ {", ".join("{ " + ", ".join(map(f, v)) + " }" for _, v, _ in sounds)} }};
static const float CONTROL_MIN[] = {{ {", ".join(map(f, d["ctl"] + [0]))} }};
static const int CHORD_KEYS[] = {{ {", ".join(map(str, chord))} }};
static const struct {{ float at, len; int note; float strike, press, slide; }} PHRASE[] = {{ {", ".join(f"{{ {f(q['at'])}, {f(q['len'])}, {q['note']}, {f(q['strike'])}, {f(q.get('press', 0))}, {f(q.get('slide', 0))} }}" for q in ph + [dict(at=0, len=0, note=0, strike=0)])} }};
''' + (f'''#define HAS_FACE 1
#define F agm_face_{re.sub("[.-]", "_", mid)}
extern const agm_face F;
#define FACE_HEIGHT {f(face["height"])}
enum {{ N_PICTURES = {len(face["draw"].get("pictures", []))}, N_WORDS = {len(face["draw"].get("words", []))} }};
''' if draws(d["m"]) else "")


def compiler():
    if os.environ.get('CC'): return os.environ['CC'].split(), 'zig' in os.environ['CC']
    for c in ('clang', 'gcc'):
        if shutil.which(c): return [shutil.which(c)], False
    try:
        import ziglang  # noqa: F401
        return [sys.executable, '-m', 'ziglang', 'cc'], True
    except ImportError: pass
    if shutil.which('zig'): return ['zig', 'cc'], True
    return None, False


def mach_symbols(b):
    """The same for an object of a Mac, where every name of the C code has a _ in front."""
    sec, out, at = [], [], 32
    for _ in range(struct.unpack_from('<I', b, 16)[0]):
        cmd, size = struct.unpack_from('<II', b, at)
        if cmd == 0x19:                                             # a segment, with its sections
            for i in range(struct.unpack_from('<I', b, at + 64)[0]):
                name, seg = (x.rstrip(b'\0').decode('latin1') for x in struct.unpack_from('<16s16s', b, at + 72 + 80 * i))
                sec.append(seg.startswith('__DATA') and name not in ('__const', '__mod_init_func', '__cfstring'))
        if cmd == 2:                                                # the names
            first, count, names, _ = struct.unpack_from('<IIII', b, at + 8)
            for i in range(count):
                nm, kind, s, _, value = struct.unpack_from('<IBBHQ', b, first + 16 * i)
                name = b[names + nm:b.index(b'\0', names + nm)].decode('latin1')
                if kind & 0xe0 or not name.startswith('_'): continue      # for a debugger, or a mark of the compiler's own
                here = kind & 0x0e != 0 or value > 0
                out.append((name[1:], here, bool(kind & 1), here and (kind & 0x0e == 0 or (kind & 0x0e == 0x0e and 0 < s <= len(sec) and sec[s - 1]))))
        at += size
    return out


def symbols(path):
    """The names in an ELF object: (name, defined here, shared, its section can be written)."""
    b = open(path, 'rb').read()
    if b[:4] == b'\xcf\xfa\xed\xfe': return mach_symbols(b)
    if b[:6] != b'\x7fELF\x02\x01': return None
    off, = struct.unpack_from('<Q', b, 40); size, num = struct.unpack_from('<HH', b, 58)
    sec = [struct.unpack_from('<IIQQQQIIQQ', b, off + i * size) for i in range(num)]
    out = []
    for h in sec:
        if h[1] != 2: continue
        names = sec[h[6]][4]
        for i in range(h[4], h[4] + h[5], 24):
            nm, info, _, idx, _, sz = struct.unpack_from('<IBBHQQ', b, i)
            name = b[names + nm:b.index(b'\0', names + nm)].decode('latin1')
            if name and info & 15 not in (3, 4): out.append((name, idx != 0, info >> 4 != 0, idx == 0xfff2 or (0 < idx < num and bool(sec[idx][2] & 1) and sz > 0)))
    return out


def run(cmd, **k):
    return subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding='utf-8', errors='replace', **k)


def build_and_play(folder, main, d, sounds, a, p):
    cc, zig = compiler()
    if not cc: p.fail('no C compiler. Install clang or gcc, or: python -m pip install ziglang'); return
    cpp = main.endswith('.cpp')
    mcc = cc[:-1] + ['c++'] if zig and cpp else cc
    std = ['-x', 'c++', '-std=c++17', '-fno-exceptions', '-fno-rtti', '-fno-threadsafe-statics'] if cpp else ['-std=c11', '-Werror=implicit-function-declaration']
    flags = ['-O2', '-g', '-ffp-contract=off', '-Wall', '-Wextra', '-Wno-unused-parameter', '-I', MODULES]
    with tempfile.TemporaryDirectory() as tmp:
        obj = os.path.join(tmp, 'look.o')
        r = run(mcc + (['-target', 'x86_64-linux-musl', '-fno-sanitize=all'] if zig else []) + std + flags + ['-g0', '-fno-pic', '-fno-stack-protector', '-c', main, '-o', obj])
        if r.stdout.strip(): print(r.stdout.strip())
        if r.returncode: p.fail('it does not compile'); return
        look, want = symbols(obj), 'agm_' + re.sub('[.-]', '_', d['m']['id'])
        face = 'agm_face_' + want[4:] if draws(d['m']) else None
        if look is None: p.warn('could not look inside the object file here, so calls and changing globals were not checked. With `python -m pip install ziglang` and CC="python -m ziglang cc" they are')
        for name, here, shared, writable in look or []:
            if not here and name not in ALLOWED: p.fail(f'it calls {name}, which a module may not use (no memory, files, locks, printing or time)')
            if here and shared and name not in (want, face): p.fail(f'{name} is visible outside: make it static, or it will clash with another module' + (' (a face the module draws needs look.face.draw in module.json)' if name == 'agm_face_' + want[4:] else ''))
            if writable: p.fail(f'{name} is a global that changes: put it in the copy\'s own memory, or make it const')
        if look and not any(n == want and h and s for n, h, s, _ in look): p.fail(f'it does not export {want}: end the code with AGM_EXPORT({want[4:]}) = {{ ... }};'); return
        if look and face and not any(n == face and h and s for n, h, s, _ in look): p.fail(f'module.json has look.face.draw, but the code does not export {face}: AGM_FACE({want[4:]}) = {{ sizeof(agm_face), sizeof(what it keeps), draw }};'); return
        with open(os.path.join(tmp, 'gen.h'), 'w', encoding='utf-8') as f: f.write(gen_h(d, sounds))
        san = ['-fsanitize=address,undefined', '-fno-sanitize-recover=undefined', '-fno-omit-frame-pointer'] if a.asan else []
        o1, o2, exe = os.path.join(tmp, 'm.o'), os.path.join(tmp, 'h.o'), os.path.join(tmp, 'play.exe')
        for r in (run(mcc + std + flags + san + ['-w', '-c', main, '-o', o1]),
                  run(cc + ['-std=c11'] + flags + san + ['-I', tmp, '-w', '-c', os.path.join(HERE, 'host.c'), '-o', o2]),
                  run(cc + san + [o1, o2, '-o', exe] + ([] if os.name == 'nt' else ['-lm']))):
            if r.returncode: print(r.stdout); p.fail('the test program did not build'); return
        if a.numbers:
            try: r = run([exe, '-', a.pack or '-', 'numbers'], timeout=a.timeout)
            except subprocess.TimeoutExpired: p.fail(f'not measured after {a.timeout} s'); return
            if r.returncode: print(r.stdout[-2000:]); p.fail('it could not be measured: run the check without --numbers first'); return
            with open(a.numbers, 'w', encoding='utf-8') as f: f.write(f'# {d["m"].get("name")}, measured\n\n{r.stdout}')
            print(f'wrote {a.numbers}'); return
        if a.wav: os.makedirs(a.wav, exist_ok=True)
        try: r = run([exe, a.wav or '-', a.pack or '-'], timeout=a.timeout)
        except subprocess.TimeoutExpired as e:
            print((e.stdout or b'').decode(errors='replace') if isinstance(e.stdout, bytes) else e.stdout or ''); p.fail(f'not finished after {a.timeout} s: it hangs, or is far too slow'); return
        print(r.stdout.rstrip())
        p.fails += re.findall(r'^FAIL .*', r.stdout, re.M); p.warns += re.findall(r'^warn .*', r.stdout, re.M)
        if r.returncode and not re.search(r'^FAILED:', r.stdout, re.M): p.fail(f'the module crashed the test (exit {r.returncode})')


def plain(t):
    """No absolute path, and no user name inside one: the page has to travel."""
    return re.sub(r'(?<![.\w:])/[^\s"\'`,)]+|[A-Za-z]:[/\\][^\s"\'`,)]+',
                  lambda m: os.path.basename(m.group(0).replace('\\', '/').rstrip('/')) or '?', t)


def kit_date():
    try:
        with open(os.path.join(MODULES, 'CHANGES.md'), encoding='utf-8') as f:
            for line in f:
                m = re.match(r'##\s+(.+)', line)
                if m: return m.group(1).strip()
    except OSError: pass
    return 'an unknown date'


def cc_says(cc):
    if not cc: return 'no compiler found'
    try:
        line = run(cc + ['--version']).stdout.strip().splitlines()
        if line: return line[0]
    except (OSError, ValueError): pass
    return ' '.join(os.path.basename(x) for x in cc)


def write_report(path, folder, d, sounds, p, ok, said):
    """The page a maker sends with a module: what it is, everything the check said and measured, and the lists to fill in."""
    m = d['m'] if d else {}
    mid = m.get('id') or os.path.basename(os.path.normpath(folder))
    one = re.search(r'one copy: (.+)', said); load = re.search(r'load: (.+)', said)
    more = (f', one copy {one.group(1)}' if one else '') + (f', load {load.group(1)}' if load else '')
    counts = f'{len(sounds)} sounds, {len(d["rows"])} knobs' if d else 'sounds and knobs not known: module.json did not read'
    page = f'''# {m.get('name') or mid}

`{mid}`, version {m.get('version', '?')}, kind {m.get('kind', '?')}, family {m.get('family', '?')}.

The check **{'passed' if ok else 'did not pass'}**: {len(p.fails)} problems, {len(p.warns)} warnings, with the kit of {kit_date()},
on {platform.platform()}, with {cc_says(compiler()[0])}.

{counts}{more}.

## What the check said, in full

```text
{plain(said).rstrip()}
```

## What each warning that stays means, and why it stays

-

## What I could not test

-

## What slowed me down in the kit

-
'''
    with open(path, 'w', encoding='utf-8') as f: f.write(page)
    print(f'wrote {path}')


def left_over(folder, m):
    """What is still as new.py put it there. No warning, for a new copy passes clean; but an OK then says nothing about the module."""
    def read(*at):
        try:
            with open(os.path.join(*at), 'rb') as f: return f.read().replace(b'\r\n', b'\n')
        except OSError: return None
    starts = [os.path.join(MODULES, 'atelier.syn.example'), os.path.join(HERE, 'start', 'atelier.eff.start')]
    if any(os.path.abspath(folder) == os.path.abspath(s) for s in starts + [os.path.join(MODULES, 'atelier.eff.example')]): return []
    left = [w for w, yes in (('about', m.get('about') == 'Not described yet.'), ('the tag "example"', 'example' in m.get('tags', []))) if yes]
    for at, w in ((('sounds.json',), 'its sounds'), (('art', 'face.svg'), 'its face')):
        mine = read(folder, *at)
        if mine and any(mine == read(s, *at) for s in starts): left.append(w)
    return left


def check_module(folder, a):
    print(f'== {os.path.basename(os.path.normpath(folder))}'); p = Problems()
    if not os.path.isdir(folder): p.fail('no such folder'); return False, p, None, []
    main = check_files(folder, p)
    d = check_module_json(folder, p)
    sounds = check_sounds(folder, d, p) if d else []
    if a.header and d and sounds:
        with open(a.header, 'w', encoding='utf-8') as f: f.write(gen_h(d, sounds))
        return not p.fails, p, d, sounds
    if main and d and sounds: build_and_play(folder, main, d, sounds, a, p)
    left = left_over(folder, d['m']) if d else []
    if left: print('      still the example\'s: ' + ', '.join(left))
    ok = not p.fails
    print(f'{"OK" if ok else "NOT OK"}: {len(p.fails)} problems, {len(p.warns)} warnings\n')
    return ok, p, d, sounds


def check(folder, a):
    real, buf = sys.stdout, (io.StringIO() if a.report else sys.stdout)
    try:
        sys.stdout = buf
        ok, p, d, sounds = check_module(folder, a)
        said = buf.getvalue() if a.report else ''
    finally:
        sys.stdout = real
    if a.report:
        real.write(said)
        try: write_report(a.report, folder, d, sounds, p, ok, said)
        except OSError as e: print(f'could not write the report: {e}')
    return ok


def several(todo, a):
    """Many modules: each in a process of its own, a few at a time. What they say comes in the order of the folder."""
    more = [x for n in ('wav', 'pack') if getattr(a, n) for x in ('--' + n, getattr(a, n))] + ['--timeout', str(a.timeout)] + (['--asan'] if a.asan else [])
    ok = []
    with concurrent.futures.ThreadPoolExecutor(min(8, os.cpu_count() or 1)) as ex:
        for x, r in zip(todo, ex.map(lambda x: run([sys.executable, os.path.abspath(__file__), x] + more), todo)):
            print(r.stdout.rstrip() + '\n', flush=True); ok.append(r.returncode == 0)
            if r.returncode and 'NOT OK' not in r.stdout: print(f'NOT OK: the check of {os.path.basename(x)} did not finish\n')
    bad = [os.path.basename(os.path.normpath(x)) for x, o in zip(todo, ok) if not o]
    print(f'{len(todo) - len(bad)} of {len(todo)} modules pass' + (': not ' + ', '.join(bad) if bad else '')); return not bad


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('module', nargs='*'); ap.add_argument('--all', action='store_true'); ap.add_argument('--wav'); ap.add_argument('--pack')
    ap.add_argument('--header', help='only write what the JSON says as a C header, for the app\'s own tests')
    ap.add_argument('--report', help='write the page that goes with the module: one module, never --all')
    ap.add_argument('--numbers', help='only measure one module, and write the tables here')
    ap.add_argument('--part', metavar='K/N', help='only every Nth module, from the Kth on')
    ap.add_argument('--asan', action='store_true'); ap.add_argument('--timeout', type=int, default=600)
    a = ap.parse_args()
    if a.numbers and (a.report or a.all or len(a.module) != 1): sys.exit('check.py: --numbers measures one module, and goes without --all and --report')
    if a.report and (a.all or len(a.module) != 1):
        sys.exit('check.py: --report writes one page about one module. Name one module\'s folder, and leave --all out')
    todo = a.module + ([os.path.join(MODULES, x) for x in sorted(os.listdir(MODULES)) if os.path.isfile(os.path.join(MODULES, x, 'module.json'))] if a.all else [])
    if not todo: ap.error('name a module\'s folder, or --all')
    if a.part:
        m = re.fullmatch(r'([1-9]\d*)/([1-9]\d*)', a.part)
        if not m or int(m[1]) > int(m[2]): sys.exit('check.py: --part is K/N, like 1/3')
        todo = todo[int(m[1]) - 1::int(m[2])]
    if len(todo) > 1 and not a.header: sys.exit(0 if several(todo, a) else 1)
    sys.exit(0 if all([check(x, a) for x in todo]) else 1)
