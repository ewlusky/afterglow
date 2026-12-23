#!/usr/bin/env python3
"""bench/stealmut.py [NAME ...]: the test of bench/stealtest.c.

stealtest holds what the engine does when a note gives way to another while voices are kept back (AG_SPARE). This puts
one mistake at a time into a copy of app/ag_engine.c, builds stealtest against the copy twice (as the native apps
build the engine, and with the FM-1's ten voices) and says whether a check failed. A mistake that no check catches is
a hole in the test: it prints MISSED and the run ends with 1. So does a mistake that can no longer be put in because
the line it changes has moved: the list here is then brought up to the engine, never shortened to get a pass.

Not part of `sh build.sh check` (some thirty builds, minutes on a small machine). Run it after a change to voice_alloc,
voice_leave or voice_victim, or to stealtest itself:   python3 bench/stealmut.py   (or with the names of a few).
Needs a C compiler; writes to a temporary folder and removes it. The repo is not touched."""
import os, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CC = os.environ.get('CC', 'cc')
FLAGS = ['-O2', '-ffp-contract=off', '-std=c99', '-w']
BUILDS = [('as the apps build it', ['-include', os.path.join(ROOT, 'apple', 'Core', 'glow_build.h')]),
          ('with ten voices', ['-DAG_SPARE'])]

# (name, the mistake in words, the engine's text, what it becomes). Each text occurs exactly once in ag_engine.c.
MISTAKES = [
 ('nofall', 'the note that gives way keeps its own release time',
  'else { v->st1 = 3; v->r1c = f_coef(0.004f, SR); }',
  'else { v->st1 = 3; }'),
 ('samplefall', 'a sampled note that gives way keeps its own release time',
  'else { v->st1 = 3; v->r1c = f_coef(0.004f, SR); }',
  'else if (!v->smp) { v->st1 = 3; v->r1c = f_coef(0.004f, SR); }'),
 ('slotsrel', 'a release that is over on time stays as it is when its note gives way',
  "  v->rl = 0; v->rl2 = 0;                                   /* (gone at once, whatever its release is) */\n#endif\n}\nstatic int voice_victim",
  "#endif\n}\nstatic int voice_victim"),
 ('drumslow', 'a made drum that gives way rings on as long as it would have',
  '  if (v->leave) { float q = f_coef(0.004f, SR); tco *= q; nco *= q; }',
  '  if (0) { float q = f_coef(0.004f, SR); tco *= q; nco *= q; }'),
 ('norelease', 'the note that gives way is not let go: its finger still plays it',
  "  voice_release(v, 1.0f);                                  /* (its finger's later words find no note: the id is gone) */",
  ''),
 ('ignored', 'the setting is ignored',
  '  if (sp > 0) {',
  '  if (sp > 0 && lim < 0) {'),
 ('offbyone', 'one voice more sounds on than may',
  'for (; live >= lim - sp; live--)',
  'for (; live > lim - sp; live--)'),
 ('nofreenoleave', 'nobody gives way once no voice is free',
  'for (; live >= lim - sp; live--)',
  'for (; fr >= 0 && live >= lim - sp; live--)'),
 ('firstout', 'with no voice free, the place of the first note on its way out is taken, not of the one furthest out',
  'if (V[i].leave) { float e = voice_lvl(&V[i]); if (e < lo) { lo = e; best = i; } }',
  'if (V[i].leave && best < 0) { best = i; }'),
 ('quietlast', 'a note that was let go is not asked before the held ones',
  'for (int i = 0; i < lim; i++) if (V[i].on && !V[i].leave && !V[i].gate) { float e = voice_lvl(&V[i]); if (e < lo) { lo = e; best = i; } }\n  if (best >= 0) return best;\n  for (int i = 0; i < lim; i++) {                          /* the oldest, of this track first (but none',
  'for (int i = 0; i < lim; i++) {                          /* the oldest, of this track first (but none'),
 ('young0', 'a chord takes its own first notes for its last ones, as before',
  '#define SPARE_YOUNG 0.5f',
  '#define SPARE_YOUNG 0.0f'),
 ('ownyoungsmp', "a sampled kit's hit is aged by a made drum's clock, so its own track's oldest is not found",
  '(V[i].kit && !V[i].smp ? V[i].d_t : V[i].t) >= SPARE_YOUNG',
  '(V[i].kit ? V[i].d_t : V[i].t) >= SPARE_YOUNG'),
 ('monoagain', 'a one-voice sound struck again while it rings out is started in its own place, as before',
  '        voice_leave(v); v = &V[voice_alloc(track)];\n',
  ''),
 ('nolevel', 'a one-voice sound struck again is not handed the level the note before had come to',
  '        if (v->on && !v->kit) v->e1 = lv;',
  ''),
 ('nophase', "a one-voice sound struck again is not handed where the note before's waves stood",
  '        v->pha = ph[0]; v->pha2 = ph[1]; v->phb = ph[2]; v->phs = ph[3]; v->nz = nz;   /* (voice_start goes on from them) */',
  ''),
 ('slidefrom', 'a chord slides on from a note that is on its way out',
  '    if (w->leave) continue;                                /* (one on its way out is no note to go on from) */',
  ''),
 ('slidefade', "a sampled sound's slide gives the note that gave way its slower fade back",
  '    if (o && o->leave) o = 0;                              /* (it gave way to this very note',
  '    if (0) o = 0;                              /* (it gave way to this very note'),
 ('lastfree', 'with voices kept back a new note takes the last free voice, not the first: the same notes, but while '
  'nothing has to give way no longer the sound of a build without the setting, to the last bit',
  'if (!V[i].on) { if (fr < 0) fr = i; } else if (!V[i].leave) live++; }',
  'if (!V[i].on) { fr = i; } else if (!V[i].leave) live++; }'),
 ('monofirst', "a one-voice sound's voice is the first of its voices in the list, also one on its way out: a second key "
  'within a thirtieth of a second of a note struck again is then a note of its own, and one of the two is never let go '
  '(the fault found by reading on 23 Dec 2026)',
  '{ if (!V[i].leave) return &V[i]; if (!out) out = &V[i]; }',
  '{ return &V[i]; }'),
]

def run(only):
    src = open(os.path.join(ROOT, 'app', 'ag_engine.c'), encoding='utf-8').read()
    unknown = [n for n in only if n not in [m[0] for m in MISTAKES]]
    if unknown:
        print('no such mistake: ' + ', '.join(unknown)); return 1
    work = tempfile.mkdtemp(prefix='stealmut-')
    caught = missed = lost = 0
    try:
        app = os.path.join(work, 'app'); os.makedirs(app)
        for f in os.listdir(os.path.join(ROOT, 'app')):
            if f.endswith(('.c', '.h', '.inc')): shutil.copy(os.path.join(ROOT, 'app', f), os.path.join(app, f))
        os.makedirs(os.path.join(work, 'bench'))           # the test takes the engine from ../app: the copy's, here
        test = shutil.copy(os.path.join(ROOT, 'bench', 'stealtest.c'), os.path.join(work, 'bench', 'stealtest.c'))

        def judged():                                      # per build: how many checks failed, or why nothing ran
            seen = []
            for label, defs in BUILDS:
                exe = os.path.join(work, 'stealtest')
                c = subprocess.run([CC] + FLAGS + defs + ['-I', app, '-o', exe, test, os.path.join(app, 'ag_bank.c'), '-lm'],
                                   capture_output=True, text=True)
                if c.returncode:
                    seen.append((label, None, 'did not build: ' + (c.stderr.strip().splitlines() or ['?'])[0][:120])); continue
                r = subprocess.run([exe], capture_output=True, text=True)
                fails = [l for l in r.stdout.splitlines() if l.startswith('FAIL')]
                seen.append((label, max(len(fails), 1) if r.returncode else 0, fails[0][:110] if fails else ''))
            return seen

        seen = judged()                                    # first the engine as it is: a test that fails by itself
        if any(n != 0 for _, n, _ in seen):                # would "catch" every mistake and show nothing
            print('stealmut: stealtest does not pass on the engine as it is (%s): nothing was tried'
                  % '; '.join('%s: %s' % (l, w or '%s failed' % n) for l, n, w in seen if n != 0))
            return 1
        for name, words, old, new in MISTAKES:
            if only and name not in only: continue
            if src.count(old) != 1:
                print('LOST    %-14s its line occurs %d times in ag_engine.c (once is needed): %s' % (name, src.count(old), words))
                lost += 1; continue
            open(os.path.join(app, 'ag_engine.c'), 'w', encoding='utf-8').write(src.replace(old, new))
            seen = judged()
            if any(n is None for _, n, _ in seen):         # a mistake that does not compile shows nothing
                print('LOST    %-14s %s' % (name, '; '.join('%s: %s' % (l, w) for l, n, w in seen if n is None)))
                lost += 1; continue
            hit = any(n for _, n, _ in seen)
            print('%s %-14s %s  (%s)' % ('caught ' if hit else 'MISSED ', name, words,
                                         ', '.join('%s: %d failed' % (l, n) for l, n, _ in seen)))
            first = next((w for _, n, w in seen if n), '')
            if first: print('          ' + first)
            caught += hit; missed += not hit
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print('stealmut: %d mistakes caught, %d missed, %d could not be put in' % (caught, missed, lost))
    return 1 if missed or lost else 0

if __name__ == '__main__':
    sys.exit(run(sys.argv[1:]))
