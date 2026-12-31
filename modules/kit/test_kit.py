#!/usr/bin/env python3
"""Does the check catch bad modules? Breaks the example in one way at a time, and each must be refused for the right reason.
SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky)."""
import concurrent.futures, os, shutil, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__))
C, J, S = 'src/module.c', 'module.json', 'sounds.json'
OUT = 'io->control[0] = m->loud;'
EFF, END = 'atelier.eff.punch:src/module.c', '  show(p, io);\n}\n\nAGM_EXPORT'          # an effect is broken at the end of its render
EACH = '  for (int k = 0; k < io->frames; k++) for (int s = 0; s < 2; s++) io->out[s][k] '
BAD = [  # file, old, new, what the check must say
    (J, '"name": "Loudness"', '"name": "Loudness: how loud"', 'name has 1 to 16'),
    (C, OUT, OUT + ' io->out[0][3] = 0.0f / (io->frames - io->frames);', 'broken number'),
    (C, 'f < io->frames; f += AGM_STEP', 'f < 32; f += AGM_STEP', 'did not write'),
    (C, '* 0.12f *', '* 0.9f *', 'too loud'),
    (C, '* 0.12f *', '* 0.0f *', 'silent'),
    (C, 'v->held = 0; break;', 'v->held = 1; break;', 'still sounding'),
    (C, 'm->quiet = 1; for (int i = 0; i < VOICES; i++) m->v[i].held = 0; break;', 'break;', 'AGM_QUIET'),
    (C, 'm->level += (k[K_LEVEL] - m->level) * slow;', 'm->level = level0 = k[K_LEVEL];', 'clicks'),
    (C, OUT, OUT + ' static float g; g += 0.001f; io->out[0][0] += g * 0.001f;', 'global that changes'),
    (C, OUT, OUT + ' extern void *malloc(size_t); *(void *volatile *)&io->light[0] = malloc(4);', 'it calls malloc'),
    (C, 'static float walk', 'float walk', 'visible outside'),
    (C, OUT, OUT + ' m->v[VOICES + 3].key = 1; ((char *)(m + 1))[5] = 1;', 'past the end'),
    (C, OUT, OUT + ' if (io->frames > 32) io->out[0][0] += 0.02f;', 'sound different'),
    (C, OUT, 'io->control[0] = 3;', 'control output'),
    (C, 'case AGM_BEND:     if ((v = find(m, e->id))) v->bend', 'case AGM_BEND:     v = find(m, e->id); v->bend', 'crashed'),
    (C, 'hz = 440 * exp2f', 'hz = 455 * exp2f', 'cents sharp'),
    (C, 'v->press = e->v; break;', 'break;', 'press changes nothing'),
    (C, '0.35f + 0.65f * v->strike', '1', 'dB louder than a soft one'),
    (C, '#include <math.h>', '#include <math.h>\n#include <stdio.h>', 'not on the list'),
    (C, '#include "agm.h"', '#include "agm.h"\n#include "../../kit/gen.h"', 'not in src'),
    (C, '#include <math.h>', '#include <math.h>\n/**/#include <stdio.h>', 'not on the list'),
    (C, '#include "agm.h"', '#include "agm.h"\n#/* a */include "../../kit/gen.h"', 'not in src'),
    (C, '"atelier.syn.example", size', '"atelier.syn.other", size', 'id in the code'),
    (J, '"faces": {', '"faces": { "pencil": { "tilt": { "row": "bend", "amount": 1 } },', "faces.pencil tilt: no row 'bend'"),
    (J, '"faces": {', '"faces": { "pencil": { "squeeze": { "row": "bright" } },', 'is not a switch or a choice'),
    (J, '"faces": {', '"faces": { "pencil": { "roll": { "row": "bright", "amount": 2 } },', 'amount is -1 to 1'),
    (J, '"index": 3', '"index": 4', 'index must be 3'),
    (J, '"row": "width" }', '"row": "wide" }', "no row 'wide'"),
    (J, '"ink": "#f3ecff"', '"ink": "#554466"', 'contrast'),
    (J, '"x": 230', '"x": 100', 'lies over'),
    (J, '"row": "width", "move"', '"row": "wide", "move"', "no row 'wide'"),
    (J, '"row": "width", "move"', '"row": "width", "at": 1, "move"', 'one value of a switch'),
    (J, '"view": [0, 64],', '"view": [0, 64], "draw": "star",', 'draw is line'),
    (J, '"face": { "height": 420, "art": "art/face.svg", "items": [', '"face": { "height": 420, "art": "art/face.svg", "items": [ { "as": "pad", "x": 0, "y": 0, "w": 80, "h": 80, "note": 200, "name": "Hit" },', 'note 0 to 127'),
    ('art/sun.svg', '<circle', '<text x="1" y="1">a</text><circle', 'may not draw'),
    (J, '"row": "width", "x": 740', '"row": "width", "flip": 1, "x": 740', 'flip is true or false'),
    (J, '"file": "art/sun.svg"', '"file": "art/../../x.svg"', 'no picture'),
    (S, '"ratio": 3.5', '"ratio": 35', 'outside'),
    (S, '"Small Bell"', '"Glass Organ"', 'name of its own'),
    ('art/sun.svg', '<circle', '<image href="http://x/y.png"/><circle', 'plain drawing'),
    (C, 'if (e->index >= 0 && e->index < K_N)', 'if (e->index >= 0 && e->index < K_N && !(e->index == K_WIDTH && m->age > 0))', 'not when it is turned later'),
    (EFF, END, EACH + '+= 0.1f;\n' + END, 'it leans to one side on a plain sine'),
    (EFF, END, EACH + '*= p->pos < 0.1 ? 1.0f : 0.1f;\n' + END, 'louder than it goes on'),
    (EFF, END, EACH + '*= p->row[R_GRIT] < 0.5f ? 1.0f : 0.4f;\n' + END, 'may crackle'),
    (EFF, END, EACH + '+= p->row[R_GRIT] > 0.99f ? 0.02f * (k & 1) : 0.0f;\n' + END, 'after the sound stopped it still sounds'),
    (EFF, END, EACH + '*= p->row[R_STAY] < 0.5f ? 1.0f : 0.4f;\n' + END, 'switching these while it sounds clicks: stay'),
]

WARNS = ('not when it is turned later', 'cents sharp', 'press changes nothing', 'dB louder than a soft one', 'may not draw', 'it leans to one side on a plain sine', 'louder than it goes on', 'may crackle', 'after the sound stopped it still sounds', 'switching these while it sounds clicks: stay')   # these pass, with a warning


def one(case):
    f, old, new, want = case; name, _, f = f.rpartition(':'); name = name or 'atelier.syn.example'
    with tempfile.TemporaryDirectory() as t:
        d = os.path.join(t, name); shutil.copytree(os.path.join(os.path.dirname(HERE), name), d); p = os.path.join(d, f)
        with open(p, encoding='utf-8') as h: s = h.read()
        if s.count(old) < 1: return f'the example no longer has: {old}'
        with open(p, 'w', encoding='utf-8') as h: h.write(s.replace(old, new, 1))
        r = subprocess.run([sys.executable, os.path.join(HERE, 'check.py'), d] + sys.argv[1:], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding='utf-8', errors='replace')
    if r.returncode == 0 and want not in WARNS: return f'NOT CAUGHT: {new[:70]}'
    return None if want in r.stdout else f'caught for another reason ({want!r} not said): {new[:60]}\n{r.stdout[-900:]}'


def kit(*a): return subprocess.run([sys.executable, os.path.join(HERE, a[0])] + list(a[1:]), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding='utf-8', errors='replace')


def parts():
    """What the starter effect leaves unused of parts.h works too: a place that moves all the time, and chance."""
    with tempfile.TemporaryDirectory() as t:
        kit('new.py', 'atelier.eff.sway', 'Sway', '--into', t); d = os.path.join(t, 'atelier.eff.sway'); c = os.path.join(d, 'src', 'module.c')
        with open(c, encoding='utf-8') as f: s = f.read()
        for old, new in (('  pt_wave wave;', '  pt_wave wave; float turn; uint32_t seed;'), ('  m->rate = rate;', '  m->seed = 7; m->rate = rate;'),
                         ('pt_place(&m->line[s], &m->spot[s], m->time, m->rate)', 'pt_read(&m->line[s], (0.012f + 0.004f * sinf(m->turn + (float)s)) * m->rate) + 0.001f * (pt_chance(&m->seed) - 0.5f) * dry'),
                         ('    pt_seen(', '    m->turn += 4 / m->rate; if (m->turn > 6.2831853f) m->turn -= 6.2831853f;\n    pt_seen(')):
            if old not in s: return f'parts: the starter is not as expected: {old}'
            s = s.replace(old, new)
        with open(c, 'w', encoding='utf-8') as f: f.write(s)
        r = kit('check.py', d, *sys.argv[1:])
        bad = [x for x in r.stdout.splitlines() if x.startswith(('FAIL', 'warn')) and 'knob time is not heard' not in x]
        return f'parts: {bad}' if r.returncode or bad else None


def numbers(folder, words):
    """--numbers measures it: every knob is in the table, and nothing is broken."""
    with tempfile.TemporaryDirectory() as t:
        page = os.path.join(t, 'n.md'); r = kit('check.py', os.path.join(HERE, '..', folder), '--numbers', page)
        if r.returncode: return f'--numbers {folder}: {r.stdout[-300:]}'
        with open(page, encoding='utf-8') as f: s = f.read()
        lost = [w for w in words if w not in s] + [w for w in ('nan', '-120.0', 'over 30') if w in s]
        return f'--numbers {folder}: {lost}' if lost else None


def fresh(i):
    """new.py makes a module that passes, with a page about it that names no folder of this computer."""
    with tempfile.TemporaryDirectory() as t:
        made = kit('new.py', i, 'Try "One"', '--into', t); d, page = os.path.join(t, i), os.path.join(t, 'page.md')
        if made.returncode: return f'new.py {i}: {made.stdout[-300:]}'
        if not kit('new.py', i, 'Again', '--into', t).returncode: return f'new.py wrote over {i}'
        r = kit('check.py', d, '--report', page, *sys.argv[1:])
        if r.returncode or ', 0 warnings' not in r.stdout: return f'new.py {i}: it does not pass clean\n{r.stdout[-900:]}'
        if "still the example's: about" not in r.stdout or 'its sounds, its face' not in r.stdout: return f'new.py {i}: the check does not say what is still the example\'s\n{r.stdout[-900:]}'
        with open(page, encoding='utf-8') as f: s = f.read()
        lost = [w for w in ('Try "One"', i, '**passed**', 'What slowed me down') if w not in s] + [w for w in (t, os.path.basename(t), os.path.expanduser('~')) if w in s]
        return f'the page about {i}: {lost}' if lost else None


MORE = [lambda i=i: fresh(i) for i in ('atelier.syn.try-one', 'atelier.drum.try', 'atelier.eff.try')] + [
    parts, lambda: numbers('atelier.syn.example', ('| bright | 6 |', '| slide 1 |', '| Rubber Bass |')),
    lambda: numbers('kit/start/atelier.eff.start', ('| tone | 16000 |', '| Old Tape |', '| mix | 0 | -13.9 | 1267 | 0.0 | 0.0 | -0.0 |')),
    lambda: None if kit('new.py', 'atelier.syn.Try', 'x').returncode else 'new.py took an id with a capital',
    lambda: None if kit('new.py', 'atelier.eff.punch', 'x').returncode else 'new.py took the id of a module that is there',
    lambda: None if kit('check.py', '--all', '--report', 'x.md').returncode else '--report took --all']

with concurrent.futures.ThreadPoolExecutor(max(1, min(4, os.cpu_count() or 1))) as ex: res, more = list(ex.map(one, BAD)), list(ex.map(lambda f: f(), MORE))
for r in res + more:
    if r: print(r)
n = sum(bool(r) for r in res); print(f'{len(BAD) - n} of {len(BAD)} broken modules behaved as they should, {len(MORE) - sum(map(bool, more))} of {len(MORE)} tries of new.py, parts.h, --report and --numbers'); sys.exit(1 if n or any(more) else 0)
