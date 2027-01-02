#!/usr/bin/env python3
"""Does the check catch bad modules? Breaks the example in one way at a time, and each must be refused for the right reason.
SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky)."""
import concurrent.futures, os, shutil, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__))
C, J, S = 'src/module.c', 'module.json', 'sounds.json'
OUT = 'io->control[0] = m->loud;'
EFF, END = 'atelier.eff.punch:src/module.c', '  show(p, io);\n}\n\nAGM_EXPORT'          # an effect is broken at the end of its render
EACH = '  for (int k = 0; k < io->frames; k++) for (int s = 0; s < 2; s++) io->out[s][k] '
DJ, DC, DF = 'atelier.eff.example:module.json', 'atelier.eff.example:src/module.c', 'atelier.eff.example:src/face.h'     # a module that draws its own face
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
    # a face the module draws itself (agm.h): the example echo
    (DJ, '"draw": {', '"items": [], "draw": {', 'not both'),
    (DJ, '"pictures": ["art/reel.svg"]', '"pictures": ["art/none.svg"]', 'no picture'),
    (DJ, '"draw": { "pictures": ["art/reel.svg"], "words": ["Time", "Again", "Tone", "Mix", "Tape"] }', '"items": [ { "as": "knob", "row": "time", "x": 60, "y": 60, "w": 150, "h": 150 } ]', 'needs look.face.draw'),
    (DC, 'AGM_FACE(atelier_eff_example) = { sizeof(agm_face), sizeof(Seen), draw };', 'const void *unused_face(void) { return (const void *)draw; }', 'visible outside'),
    (DC, 'AGM_FACE(atelier_eff_example) = { sizeof(agm_face), sizeof(Seen), draw };', 'static const void *const unused_face = (const void *)draw;', 'does not export agm_face_atelier_eff_example'),
    (DF, 'agm_picture(to, P_REEL,', 'agm_picture(to, 3,', 'a picture that look.face.draw.pictures does not have'),
    (DF, '  fc_box(to, X0, TY', '  for (int i = 0; i < 3000; i++) fc_box(to, X0, TY', 'more than fits'),
    (DF, 'if (!now->calm) { s->turn = fmodf(s->turn + (tape ? 120 : 0) * now->step, 360);', '{ s->turn = fmodf(s->turn + 120 * now->step, 360);', 'still moves while nothing is heard'),
    (DF, 'agm_set(to, K_MIX, mix = fc_in(f->was[0] + (f->x - f->x0) / 300, 0, 1));', 'mix = fc_in(f->was[0] + (f->x - f->x0) / 300, 0, 1);', 'turns nothing when a finger drags it'),
    (DF, 'agm_words(to, W_TAPE, X0 + 104, 50, 100, 22, 18, C_INK, 0);', 'agm_words(to, W_TAPE, X0 + 104, 50, 100, 22, 9, C_INK, 0);', 'letters of size 9'),
    (DF, 'Seen *s = keep;', 'Seen *s = keep; ((char *)keep)[sizeof(Seen) + 40] = 1;', 'writes past the end of the list, or of what it keeps'),
    (DF, 'fc_box(to, X1 + 12,', 'fc_box(to, X1 + 12 + 0 / (s->in - s->in),', 'a number that is no number'),
    (DF, 'agm_set(to, K_TIME, time =', 'if (now->time > 0.5f) agm_set(to, K_AGAIN, 0.5f); agm_set(to, K_TIME, time =', 'AGM_SET for a row of which no finger holds a handle'),
    (DF, 'Seen *s = keep; const float *view = now->view; const agm_finger *f;', 'Seen *s = keep; const float *view = now->view; const agm_finger *f; if (!(now->time > 0)) return;', 'shows nothing in its first frame'),
    (DF, 'AGM_AS_DB, X1 + 20,', 'AGM_AS_GAIN + 1, X1 + 20,', 'a number in a unit the app does not know'),
    (DF, 'agm_handle(to, H_TONE, X0, 352, 300, 70, K_TONE, -1);', 'if (now->time > 0) agm_handle(to, H_TONE, X0, 352, 300, 70, K_TONE, -1);', 'of its face is not there in the first frame'),
]

WARNS = ('turns nothing when a finger drags it', 'of its face is not there in the first frame', 'not when it is turned later', 'cents sharp', 'press changes nothing', 'dB louder than a soft one', 'may not draw', 'it leans to one side on a plain sine', 'louder than it goes on', 'may crackle', 'after the sound stopped it still sounds', 'switching these while it sounds clicks: stay')   # these pass, with a warning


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


def lists():
    """list.h, which the app, the page and the check all use for a face that a module draws: its own test."""
    cc = (os.environ.get('CC') or next((c for c in ('clang', 'gcc', 'cc') if shutil.which(c)), '')).split()
    if not cc: return None                       # (check.py has said so already)
    with tempfile.TemporaryDirectory() as t:
        exe = os.path.join(t, 'lists.exe')
        for cmd in (cc + (['-target', 'x86_64-linux-musl'] if 'zig' in ' '.join(cc) else []) + ['-std=c11', '-O1', '-Wall', '-Wextra', '-Werror', '-I', os.path.dirname(HERE), '-I', HERE, os.path.join(HERE, 'test_list.c'), '-o', exe] + ([] if os.name == 'nt' else ['-lm']), [exe]):
            r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding='utf-8', errors='replace')
            if r.returncode: return f'list.h: {r.stdout[-900:]}'
    return None


def pages():
    """The page of a face that a module draws itself: face.py builds the example for the browser, and test_page.mjs runs that without
    one: the module plays, its face is drawn, a made-up finger takes each handle, and the painter paints every entry once."""
    need, node = os.environ.get('AGM_NEED_PAGE') == '1', shutil.which('node')
    with tempfile.TemporaryDirectory() as t:
        page = os.path.join(t, 'face.html'); r = kit('face.py', os.path.join(HERE, '..', 'atelier.eff.example'), page)
        if r.returncode:                         # (where nothing here makes WebAssembly, face.py has said what it needs; CI has to have it)
            return f'the page of a drawn face: {r.stdout[-900:]}' if need or not any(w in r.stdout for w in ('wasm-ld', 'ziglang')) else None
        if not node: return 'the page of a drawn face: no node here to run it' if need else None
        r = subprocess.run([node, os.path.join(HERE, 'test_page.mjs'), page], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding='utf-8', errors='replace')
        return f'the page of a drawn face: {r.stdout[-900:]}' if r.returncode else None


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


def same():
    """same.py: a module sounds the same as itself, an echo louder by one part in ten million is found, and so is a sound that is
    another one while somebody looks at its face."""
    start = os.path.join(HERE, 'start', 'atelier.eff.start'); out = 'out[s] = io->out[s][i] = pt_out(level * pt_mix(dry, wet, mix));'
    tries = (('', '', 0, 'the same to the last bit'),
             (out, out.replace('wet, mix', '1.0000001f * wet, mix'), 1, 'NOT the same, blocks of 32, nobody looking'),
             (out, out.replace('wet, mix', '(io->view ? 1.0000001f : 1.0f) * wet, mix'), 1, 'depends on whether somebody looks'))
    with tempfile.TemporaryDirectory() as t:
        for n, (old, new, code, words) in enumerate(tries):
            d = os.path.join(t, str(n), 'atelier.eff.start'); shutil.copytree(start, d); c = os.path.join(d, 'src', 'module.c')
            with open(c, encoding='utf-8') as f: text = f.read()
            if old and old not in text: return f'same.py: the starter is not as expected: {old}'
            with open(c, 'w', encoding='utf-8') as f: f.write(text.replace(old, new) if old else text)
            r = kit('same.py', d, '--old', start)
            if r.returncode != code or words not in r.stdout: return f'same.py, try {n}: wanted "{words}" and {code}, got {r.returncode}\n{r.stdout[-600:]}'
    return None


MORE = [lambda i=i: fresh(i) for i in ('atelier.syn.try-one', 'atelier.drum.try', 'atelier.eff.try')] + [
    parts, lists, pages, same, lambda: numbers('atelier.syn.example', ('| bright | 6 |', '| slide 1 |', '| Rubber Bass |')),
    lambda: numbers('kit/start/atelier.eff.start', ('| tone | 16000 |', '| Old Tape |', '| mix | 0 | -13.9 | 1267 | 0.0 | 0.0 | -0.0 |')),
    lambda: None if kit('new.py', 'atelier.syn.Try', 'x').returncode else 'new.py took an id with a capital',
    lambda: None if kit('new.py', 'atelier.eff.punch', 'x').returncode else 'new.py took the id of a module that is there',
    lambda: None if kit('check.py', '--all', '--report', 'x.md').returncode else '--report took --all']

with concurrent.futures.ThreadPoolExecutor(max(1, min(4, os.cpu_count() or 1))) as ex: res, more = list(ex.map(one, BAD)), list(ex.map(lambda f: f(), MORE))
for r in res + more:
    if r: print(r)
n = sum(bool(r) for r in res); print(f'{len(BAD) - n} of {len(BAD)} broken modules behaved as they should, {len(MORE) - sum(map(bool, more))} of {len(MORE)} tries of new.py, parts.h, same.py, --report and --numbers'); sys.exit(1 if n or any(more) else 0)
