/* Pluck Wire: a plucked wire as six modes, each a turning pointer that falls away at its own rate.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include <math.h>
#include "agm.h"

#define VOICES 20                       /* 16 can be held; the rest ring out after their note off */
#define PARTIALS 6                      /* the first six modes of a wire */
#define TAU 6.2831853f
#define PI_F 3.14159265f
enum { K_PICK, K_TONE, K_RING, K_STIFF, K_WIDTH, K_LEVEL, K_N };   /* the rows of module.json, in order */

typedef struct {
  int id, held, sounding;
  float key, strike, bend, press, slide;
  float gain, hz, pick, pan;
  float re[PARTIALS], im[PARTIALS];     /* one turning pointer per mode; its sine is im, and it starts at 0 */
  float env[PARTIALS];                  /* each mode's level: 1 when struck, then it falls away */
  float w[PARTIALS];                    /* each mode's share, walked to where the touch puts it */
  uint32_t age;
} Voice;

typedef struct {                        /* one copy. Nothing that changes lives outside it */
  float rate, knob[K_N], sm[K_N];       /* knob: what the app said; sm: walked towards it, so nothing clicks */
  float loud;
  Voice v[VOICES];
  uint32_t age;
  int quiet, fresh;                     /* fresh: no render yet, so the first knobs are taken as they are */
} Me;

static float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
/* how far to walk in one step of n frames to get most of the way in `sec` seconds */
static float walk(float sec, float rate, int n) { return 1 - expf(-(float)n / (sec * rate)); }

static size_t size(float rate, const agm_files *f) { (void)rate; (void)f; return sizeof(Me); }
static int open(void *me, float rate, const agm_files *f) { Me *m = me; (void)f; m->rate = rate; m->fresh = 1; return 1; }

static Voice *find(Me *m, int id) { for (int i = 0; i < VOICES; i++) if (m->v[i].held && m->v[i].id == id) return &m->v[i]; return 0; }
static Voice *take(Me *m) {             /* a free voice, or the quietest of those let go. At most 16 are held, so there is one */
  Voice *best = 0;
  for (int i = 0; i < VOICES; i++) {
    Voice *v = &m->v[i];
    if (!v->sounding) return v;
    if (!v->held && (!best || v->env[0] < best->env[0])) best = v;
  }
  return best;
}

static void say(void *me, const agm_event *e) {
  Me *m = me; Voice *v;
  switch (e->what) {
    case AGM_NOTE_ON:
      if (!(v = take(m))) return;
      if (!v->sounding)                 /* a stolen voice that still rings keeps its phase and level */
        for (int p = 0; p < PARTIALS; p++) { v->re[p] = 1; v->im[p] = 0; v->env[p] = 1; v->w[p] = 0; }
      v->id = e->id; v->held = v->sounding = 1; v->key = (float)e->index; v->strike = e->v;
      v->bend = v->press = v->slide = 0;
      v->hz = 0;                        /* 0: the first step puts it on its pitch and its shape at once */
      v->gain = (0.35f + 0.65f * e->v) * 0.08f;
      v->age = m->age++; v->pan = (v->age & 1) ? 1.f : -1.f;
      break;
    case AGM_NOTE_OFF: if ((v = find(m, e->id))) v->held = 0; break;
    case AGM_BEND:     if ((v = find(m, e->id))) v->bend = e->v; break;
    case AGM_PRESS:    if ((v = find(m, e->id))) v->press = e->v; break;
    case AGM_SLIDE:    if ((v = find(m, e->id))) v->slide = e->v; break;
    case AGM_KNOB:
      if (e->index >= 0 && e->index < K_N) {
        m->knob[e->index] = e->v;
        if (m->fresh) m->sm[e->index] = e->v;
      }
      break;
    case AGM_QUIET: m->quiet = 1; for (int i = 0; i < VOICES; i++) m->v[i].held = 0; break;
    default: break;                     /* tempo, beat, key, chord: this module has no use for them */
  }
}

static void step(Me *m, float *l, float *r) {        /* AGM_STEP frames */
  const float slow = walk(0.01f, m->rate, AGM_STEP), mid = walk(0.004f, m->rate, AGM_STEP);
  float width0, width1, level0, level1, power = 0;
  for (int i = 0; i < AGM_STEP; i++) l[i] = r[i] = 0;
  width0 = m->sm[K_WIDTH]; level0 = m->sm[K_LEVEL];
  for (int j = 0; j < K_N; j++) m->sm[j] += (m->knob[j] - m->sm[j]) * slow;
  width1 = m->sm[K_WIDTH]; level1 = m->sm[K_LEVEL];

  float pick = 0.1f + 0.4f * clampf(m->sm[K_PICK], 0, 1);   /* where the wire is plucked, as a share of its length */
  float tone = clampf(m->sm[K_TONE], 0, 1);
  float ring = clampf(m->sm[K_RING], 0.02f, 8.f);           /* seconds for the first mode to fall by 60 dB */
  float stiff = clampf(m->sm[K_STIFF], 0, 1);
  float B = 0.02f * stiff * stiff;                          /* stiffness: pushes the higher modes sharp, as a real wire does */

  for (int n = 0; n < VOICES; n++) {
    Voice *v = &m->v[n]; if (!v->sounding) continue;
    int first = v->hz == 0;
    float hz = clampf(440 * exp2f((v->key + v->bend - 69) / 12), 16, 9000);
    if (first) v->hz = hz; else v->hz += (hz - v->hz) * mid;

    /* slide moves the plucking place along the wire: the mix of modes changes while the finger is there */
    float pt = clampf(pick + 0.2f * v->slide, 0.1f, 0.5f);
    if (first) v->pick = pt; else v->pick += (pt - v->pick) * slow;

    /* tone and strike set how fast the modes fall off with number: a hard, bright strike keeps the high ones */
    float e = clampf(2.6f - 2.0f * tone - 0.8f * v->strike, 0.2f, 3.f);
    /* lift lets the wire fall quickly; press damps it, so the sound goes dull and short while the finger is down */
    float tau1 = m->quiet ? 0.001f
               : ring * (v->held ? 1.f : 0.25f) / (1.f + 6.f * (v->held ? v->press : 0.f));

    float c[PARTIALS], s[PARTIALS], e0[PARTIALS], e1[PARTIALS], w0[PARTIALS], w1[PARTIALS];
    for (int p = 0; p < PARTIALS; p++) {
      int k = p + 1;
      float fk = v->hz * k * sqrtf((1 + B * k * k) / (1 + B));           /* the first mode is exactly the pitch */
      float wt = fk > 0.45f * m->rate ? 0 : fabsf(sinf(k * PI_F * v->pick)) / powf((float)k, e);
      float tau = tau1 / (1 + 0.6f * p);
      float ang = TAU * fk / m->rate;
      c[p] = cosf(ang); s[p] = sinf(ang);
      e0[p] = v->env[p];
      e1[p] = e0[p] * expf(-(float)AGM_STEP / (tau * m->rate));
      if (first) v->w[p] = wt;
      w0[p] = v->w[p]; w1[p] = wt; v->w[p] = wt;
    }

    for (int i = 0; i < AGM_STEP; i++) {
      float t = (float)(i + 1) / AGM_STEP, sum = 0;
      for (int p = 0; p < PARTIALS; p++) {
        float ee = e0[p] + (e1[p] - e0[p]) * t, ww = w0[p] + (w1[p] - w0[p]) * t;
        float re = v->re[p], im = v->im[p];
        sum += ee * ww * im;
        v->re[p] = re * c[p] - im * s[p];           /* turn the pointer on by one frame */
        v->im[p] = re * s[p] + im * c[p];
      }
      float lv = level0 + (level1 - level0) * t;
      float wp = v->pan * 0.5f * (width0 + (width1 - width0) * t);
      float out = v->gain * lv * sum;
      l[i] += out * (1 - wp); r[i] += out * (1 + wp);
    }
    for (int p = 0; p < PARTIALS; p++) v->env[p] = e1[p];
    power += v->gain * v->env[0];
    if (!v->held && v->env[0] < 0.00001f) v->sounding = 0;       /* the first mode falls slowest, so the rest are gone too */
  }
  m->loud = clampf(power * 10, 0, 1);
}

static void render(void *me, const agm_io *io) {
  Me *m = me;
  m->fresh = 0;
  for (int f = 0; f < io->frames; f += AGM_STEP) step(m, io->out[0] + f, io->out[1] + f);
  io->control[0] = m->loud;
  if (io->light) for (int i = 0; i < AGM_SQUARES; i++) io->light[i] = 0;
  if (io->view) {                       /* for the artwork: the shape of the newest wire, and how loud */
    const Voice *top = 0;
    for (int i = 0; i < VOICES; i++) {
      const Voice *v = &m->v[i];
      if (v->sounding && v->env[0] > 0.01f && (!top || v->age >= top->age)) top = v;
    }
    for (int i = 0; i < 64; i++) {
      float x = TAU * i / 63, y = 0;
      if (top) for (int p = 0; p < 3; p++) y += top->env[p] * top->w[p] * sinf((p + 1) * x);
      io->view[i] = clampf(0.5f + 0.25f * y, 0, 1);
    }
    io->view[64] = m->loud;
  }
  for (int i = 0; i < VOICES; i++) if (m->v[i].sounding) return;
  m->quiet = 0;                         /* all silent: ready for the next note */
}

AGM_EXPORT(atelier_syn_pluckwire) = { sizeof(agm_module), AGM_ABI, "atelier.syn.pluckwire", size, open, 0, say, render, 0, 0, 0 };
