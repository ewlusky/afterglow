/* The example module: a small two-sine synth (one bends the other). Copy its shape, not its sound.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include <math.h>
#include "agm.h"

#define VOICES 24                       /* 16 can be held; the rest ring out after their note off */
#define TAU 6.2831853f
enum { K_BRIGHT, K_RATIO, K_ATTACK, K_RELEASE, K_WIDTH, K_LEVEL, K_N };        /* the rows of module.json, in order */

typedef struct {
  int id, held, sounding;
  float key, strike, bend, press, slide;
  float pc, pm;                         /* phases, 0..1 */
  float env, bright, hz, pan;           /* smoothed: they walk to where they should be, so nothing clicks */
  uint32_t age;
} Voice;

typedef struct {                        /* one copy. Nothing that changes lives outside it */
  float rate, knob[K_N], bright, width, level, loud;
  Voice v[VOICES];
  uint32_t age; int quiet;
} Me;

static float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
/* how far to walk in one step of n frames to get most of the way in `sec` seconds */
static float walk(float sec, float rate, int n) { return 1 - expf(-(float)n / (sec * rate)); }

static size_t size(float rate, const agm_files *f) { (void)rate; (void)f; return sizeof(Me); }
static int open(void *me, float rate, const agm_files *f) { Me *m = me; (void)f; m->rate = rate; m->level = 0.5f; return 1; }

static Voice *find(Me *m, int id) { for (int i = 0; i < VOICES; i++) if (m->v[i].held && m->v[i].id == id) return &m->v[i]; return 0; }
static Voice *take(Me *m) {             /* a free voice, or the quietest of those let go. At most 16 are held, so there is one */
  Voice *best = 0;
  for (int i = 0; i < VOICES; i++) { Voice *v = &m->v[i]; if (!v->sounding) return v; if (!v->held && (!best || v->env < best->env)) best = v; }
  return best;
}

static void say(void *me, const agm_event *e) {
  Me *m = me; Voice *v;
  switch (e->what) {
    case AGM_NOTE_ON:
      if (!(v = take(m))) return;
      if (!v->sounding) { v->pc = v->pm = 0; v->env = 0; }       /* (one that still rings goes on from where it is) */
      v->id = e->id; v->held = v->sounding = 1; v->key = (float)e->index; v->strike = e->v;
      v->bend = v->press = v->slide = 0; v->hz = 0; v->age = m->age++; v->pan = (v->age & 1) ? 1.f : -1.f;
      break;
    case AGM_NOTE_OFF: if ((v = find(m, e->id))) v->held = 0; break;
    case AGM_BEND:     if ((v = find(m, e->id))) v->bend = e->v; break;
    case AGM_PRESS:    if ((v = find(m, e->id))) v->press = e->v; break;
    case AGM_SLIDE:    if ((v = find(m, e->id))) v->slide = e->v; break;
    case AGM_KNOB:     if (e->index >= 0 && e->index < K_N) m->knob[e->index] = e->v; break;
    case AGM_QUIET:    m->quiet = 1; for (int i = 0; i < VOICES; i++) m->v[i].held = 0; break;
    default: break;                     /* tempo, beat, key, chord: this module has no use for them */
  }
}

static void step(Me *m, float *l, float *r) {        /* AGM_STEP frames */
  const float *k = m->knob, slow = walk(0.01f, m->rate, AGM_STEP);
  float width0 = m->width, level0 = m->level, power = 0;
  m->width += (k[K_WIDTH] - m->width) * slow; m->level += (k[K_LEVEL] - m->level) * slow;
  for (int i = 0; i < AGM_STEP; i++) l[i] = r[i] = 0;
  for (int n = 0; n < VOICES; n++) {
    Voice *v = &m->v[n]; if (!v->sounding) continue;
    float hz = 440 * exp2f((v->key + v->bend - 69) / 12), first = v->hz == 0;
    if (first) v->hz = hz;                                         /* a new note starts on its pitch */
    float goal = v->held ? 0.35f + 0.65f * v->strike : 0, env0 = v->env, bright0 = v->bright;
    float sec = m->quiet ? 0.002f : v->held ? k[K_ATTACK] : k[K_RELEASE];
    v->env += (goal - v->env) * walk(sec * 0.4f, m->rate, AGM_STEP);
    v->hz += (hz - v->hz) * walk(0.004f, m->rate, AGM_STEP);
    /* strike and press open it, slide leans on it: the whole touch goes into one thing you hear */
    float b = k[K_BRIGHT] * (0.3f + 0.5f * v->strike + 1.2f * v->press) * (1 + 0.8f * v->slide);
    b *= clampf(2000 / (hz * k[K_RATIO]), 0, 1);                    /* less of it high up, where it would only hiss */
    if (first) bright0 = v->bright = b; else v->bright += (b - v->bright) * slow;
    float dc = v->hz / m->rate, dm = clampf(v->hz * k[K_RATIO] / m->rate, 0, 0.45f);
    for (int i = 0; i < AGM_STEP; i++) {
      float t = (float)(i + 1) / AGM_STEP, env = env0 + (v->env - env0) * t, br = bright0 + (v->bright - bright0) * t;
      float s = sinf(TAU * v->pc + br * sinf(TAU * v->pm)) * env * 0.12f * (level0 + (m->level - level0) * t);
      float w = v->pan * 0.5f * (width0 + (m->width - width0) * t);
      l[i] += s * (1 - w); r[i] += s * (1 + w);
      v->pc += dc < 0.45f ? dc : 0.45f; v->pc -= floorf(v->pc); v->pm += dm; v->pm -= floorf(v->pm);
    }
    power += v->env;
    if (!v->held && v->env < 0.0001f) { v->env = 0; v->sounding = 0; }
  }
  m->loud = clampf(power * 0.25f, 0, 1);
}

static void render(void *me, const agm_io *io) {
  Me *m = me;
  for (int f = 0; f < io->frames; f += AGM_STEP) step(m, io->out[0] + f, io->out[1] + f);
  io->control[0] = m->loud;
  if (io->light) for (int i = 0; i < AGM_SQUARES; i++) io->light[i] = 0;
  if (io->view) {                                                   /* for the artwork: the wave of the newest note, and how loud */
    const Voice *top = &m->v[0]; for (int i = 1; i < VOICES; i++) if (m->v[i].env > 0.01f && m->v[i].age >= top->age) top = &m->v[i];
    for (int i = 0; i < 64; i++) { float x = TAU * i / 63; io->view[i] = 0.5f + 0.45f * top->env * sinf(x + top->bright * sinf(x * m->knob[K_RATIO])); }
    io->view[64] = m->loud;
  }
  for (int i = 0; i < VOICES; i++) if (m->v[i].sounding) return;
  m->quiet = 0;                                                     /* all silent: ready for the next note */
}

AGM_EXPORT(atelier_syn_example) = { sizeof(agm_module), AGM_ABI, "atelier.syn.example", size, open, 0, say, render, 0, 0, 0 };
