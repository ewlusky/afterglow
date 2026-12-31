/* Larynx - a voice that never says a word. Each note is a throat: a glottal pulse with breath in it, sung through the five
 * resonances of a mouth that moves between vowels. Strike begins the syllable, press sings harder, slide moves the mouth
 * towards "ee" or "oo", bend glides, lift lets it go.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include <math.h>
#include <string.h>
#include "agm.h"

#define VOICES   24                     /* 16 can be held; the rest ring out after their note off */
#define LEAVING  8                      /* places for voices a new note has taken over: they fade out there */
#define THROATS  3                      /* a note can be one throat or a small choir */
#define FORMANTS 5
#define TAU      6.2831853f
#define GAIN     0.036f                 /* one hard note at Level 0.8 */

enum { K_VOWEL, K_THROAT, K_BREATH, K_ROUGH, K_VIB, K_FOCUS, K_CHOIR, K_METAL,
       K_ATTACK, K_RELEASE, K_WIDTH, K_LEVEL, K_N };      /* the rows of module.json, in order */

/* The eight places of the vowel loop, in the order the knob passes them: F1, F2, F3 of a man's voice.
 * AH AE EH EE ER OO OH AW, after Peterson and Barney's measurements of 1952 (OH, which they left out, stands between its neighbours) */
static const float VOW[8][3] = {
  { 730, 1090, 2440 }, { 660, 1720, 2410 }, { 530, 1840, 2480 }, { 270, 2290, 3010 },
  { 490, 1350, 1690 }, { 300,  870, 2240 }, { 450,  800, 2380 }, { 570,  840, 2410 }
};
#define EE 3
#define OO 5
static const float BAND[FORMANTS] = { 75, 95, 130, 210, 280 };   /* how wide each rings, in hertz */

typedef struct { float now, step; } Ramp;       /* walks evenly through one step */
typedef struct {
  int id, held, sounding, leaving, fresh, fry, young;    /* leaving: 1 taken over, 2 told to be quiet. fry: every other glottal pulse is weak. young: frames the level follows quickly */
  uint32_t age, rng;
  float key, strike, bend, press, slide, lift;
  float bend_w, press_w, slide_w;               /* the finger, walked */
  float env, vib_in, vib_ph, drift, drift_to;
  float ph[THROATS], jit[THROATS];
  float gph, burst, tilt_z[2], ring_z[2], power;
  Ramp inc, open, tilt, ring, voiced, air, gain, b[2][FORMANTS], c[2][FORMANTS];
  float y1[2][FORMANTS], y2[2][FORMANTS];
  float fq[FORMANTS], bw[FORMANTS], pan;        /* what the face shows */
} Voice;

typedef struct {                        /* one copy. Nothing that changes lives outside it */
  float rate, knob[K_N], now[K_N], was[K_N];     /* the knobs as told, as they are, and as they were a step ago */
  Voice v[VOICES + LEAVING];
  uint32_t age;
  int started, two;               /* two: left and right have a mouth each */
  float loud, mouth, openv, flash;
} Me;

static float clampf(float x, float lo, float hi) { return x > lo ? (x < hi ? x : hi) : lo; }
/* how far to walk in one step to get most of the way in `sec` seconds */
static float walkf(float sec, float rate) { return 1 - expf(-(float)AGM_STEP / (sec * rate)); }
static float ramp(float t) { return t * t * (3 - 2 * t); }        /* 0 to 1, smooth at both ends */
static void go(Ramp *r, float to, int at_once) { if (at_once) r->now = to; r->step = (to - r->now) * (1.0f / AGM_STEP); }

static float noise(uint32_t *r) {      /* chance, seeded per note, never from outside. -1 to 1 */
  *r ^= *r << 13; *r ^= *r >> 17; *r ^= *r << 5;
  return (float)(int32_t)*r * (1.0f / 2147483648.0f);
}

/* The air's change as the folds open and shut: it swells, turns, and is cut off when they meet, at the phase `open`.
 * That cut is what buzzes; it is rounded over two samples, or high notes would whistle beside their pitch */
static float pulse(float p, float open, float inc) {
  float y = 0, x = p / open, d = p - open;
  if (x < 1) y = x * (2 - 3 * x);
  if (d >= 0 && d < inc) { d = 1 - d / inc; y -= 0.5f * d * d; }
  else if (d < 0 && d > -inc) { d = 1 + d / inc; y += 0.5f * d * d; }
  return y;
}

static size_t size(float rate, const agm_files *f) { (void)rate; (void)f; return sizeof(Me); }
static int open(void *me, float rate, const agm_files *f) { Me *m = me; (void)f; m->rate = rate; return 1; }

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
      if (!(v = take(m))) break;
      if (v->sounding && !v->fresh) {
        Voice *w = &m->v[VOICES];       /* the emptiest place to leave by */
        for (int i = VOICES; i < VOICES + LEAVING; i++) if (m->v[i].env * (float)m->v[i].sounding < w->env * (float)w->sounding) w = &m->v[i];
        *w = *v; w->held = 0; if (!w->leaving) w->leaving = 1;
      }
      memset(v, 0, sizeof *v);
      v->id = e->id; v->held = v->sounding = v->fresh = 1; v->key = (float)e->index; v->strike = clampf(e->v, 0, 1);
      v->lift = 0.5f; v->age = ++m->age;
      v->pan = (m->age & 1) ? -1.0f : 1.0f;
      v->rng = 0x9E3779B9u ^ (m->age * 2654435761u); if (!v->rng) v->rng = 1;
      for (int i = 1; i < THROATS; i++) v->ph[i] = 0.5f + 0.5f * noise(&v->rng);
      v->vib_ph = 0.5f + 0.5f * noise(&v->rng);
      break;
    case AGM_NOTE_OFF: if ((v = find(m, e->id))) { v->held = 0; v->lift = clampf(e->v, 0, 1); } break;
    case AGM_BEND:     if ((v = find(m, e->id))) v->bend = e->v; break;
    case AGM_PRESS:    if ((v = find(m, e->id))) v->press = clampf(e->v, 0, 1); break;
    case AGM_SLIDE:    if ((v = find(m, e->id))) v->slide = clampf(e->v, -1, 1); break;
    case AGM_KNOB:     if (e->index >= 0 && e->index < K_N) m->knob[e->index] = e->v; break;
    case AGM_QUIET:    for (int i = 0; i < VOICES + LEAVING; i++) { m->v[i].held = 0; m->v[i].leaving = 2; } break;
    default: break;                     /* tempo, beat, key, chord: this voice has no use for them */
  }
}

/* The mouth: three resonances for the place on the loop, leaned by slide towards "ee" (up) or "oo" (down). In logarithms, as the ear has it */
static void mouth(float place, float slide, float *out) {
  float x = place * 8; int i = (int)x & 7, j = (i + 1) & 7, to = slide > 0 ? EE : OO;
  float t = ramp(x - floorf(x)), s = fabsf(slide);
  for (int q = 0; q < 3; q++) {
    float at = log2f(VOW[i][q]) * (1 - t) + log2f(VOW[j][q]) * t;
    out[q] = exp2f(at + (log2f(VOW[to][q]) - at) * s);
  }
}

/* Once per 32 frames: where this throat is going */
static void aim(Me *m, Voice *v) {
  const float *k = m->now, rate = m->rate, wf = v->fresh ? 1 : walkf(0.008f, rate);
  const int fresh = v->fresh;
  v->bend_w += (v->bend - v->bend_w) * wf; v->press_w += (v->press - v->press_w) * wf; v->slide_w += (v->slide - v->slide_w) * wf;
  if (fresh) { v->burst = v->strike * v->strike * v->strike; v->young = (int)(0.05f * rate); v->power = 0.12f; }
  const float press = v->press_w, effort = clampf(0.75f * v->strike + 0.55f * press, 0, 1.2f);

  /* the pitch: a vibrato that comes in as the note settles, and the small wandering of anything alive */
  v->drift_to += walkf(0.033f, rate) * (noise(&v->rng) * 3 * sqrtf(rate / 48000) - v->drift_to);
  v->drift += walkf(0.066f, rate) * (v->drift_to - v->drift);
  v->vib_in += (1 - v->vib_in) * walkf(0.35f, rate);
  const float wave = sinf(TAU * v->vib_ph) * v->vib_in * k[K_VIB] * (0.5f + 0.5f * press);
  v->vib_ph += (5.1f + 0.5f * v->drift) * AGM_STEP / rate; if (v->vib_ph >= 1) v->vib_ph -= 1;
  const float hz = clampf(440 * exp2f((v->key + v->bend_w - 69 + 0.7f * wave + 0.08f * v->drift) / 12), 16, 0.2f * rate);
  go(&v->inc, hz / rate, fresh);

  /* the folds: singing harder, they stay shut longer and meet faster */
  go(&v->open, clampf(0.72f - 0.24f * effort + 0.12f * k[K_BREATH], 0.4f, 0.8f), fresh);
  const float bright = exp2f(4.4f * effort - 0.6f * k[K_BREATH] + 1.2f * k[K_METAL]) * sqrtf(1 + hz / 260);
  go(&v->tilt, 1 - expf(-TAU * clampf(420 * bright, 100, 0.45f * rate) / rate), fresh);
  go(&v->ring, clampf(2.8f * effort * effort * (1 - 0.8f * k[K_BREATH]) + 1.5f * k[K_METAL], 0, 6), fresh);    /* and a trained voice rings above 2 kHz the harder it sings */
  const float br = k[K_BREATH];
  v->burst *= 1 - walkf(0.016f, rate);           /* the consonant of a strike, gone in a few hundredths of a second */
  go(&v->voiced, 1 - br * br * br * br, fresh);
  go(&v->air, 0.012f + 0.34f * br * br * (1 - 0.35f * press) + 0.10f * k[K_ROUGH] * press + 0.55f * v->burst, fresh);

  /* the mouth */
  float f[FORMANTS], first = 0; mouth(k[K_VOWEL], v->slide_w, f);
  const float metal = k[K_METAL], focus = exp2f(1.1f - 2.6f * k[K_FOCUS]), small = 1 / k[K_THROAT], choir = k[K_CHOIR];
  f[0] *= 0.94f + 0.14f * effort;
  f[3] = 3300 + 900 * metal; f[4] = 3850 + 2300 * metal;
  for (int side = 0; side < 1 + m->two; side++) for (int q = 0; q < FORMANTS; q++) {
    float at = f[q] * small * (side ? 1 + 0.045f * choir : 1 - 0.02f * choir), bw = BAND[q] * sqrtf(small) * focus * (q > 1 ? 1 - 0.72f * metal : 1);
    if (q == 0 && at < hz) at = hz;     /* a high note takes the first resonance up with it, as a soprano's jaw does */
    if (q == 0) { first = at; bw += 0.06f * hz; }         /* wide enough that no single partial shouts */
    else if (at < first * (1 + 0.25f * (float)q)) { at = first * (1 + 0.25f * (float)q); bw += 0.06f * hz; }      /* and the others keep their distance */
    at = clampf(at, 40, 0.42f * rate); if (bw < 12) bw = 12;
    if (!side) { v->fq[q] = at; v->bw[q] = bw; }
    const float r = expf(-0.5f * TAU * bw / rate);
    go(&v->b[side][q], 2 * r * cosf(TAU * at / rate), fresh); go(&v->c[side][q], -r * r, fresh);
  }

  /* how loud: strike sets out, press leans on it, one loudness for every vowel and every pitch */
  const float amp = 0.17f + 0.83f * powf(v->strike, 1.4f);
  go(&v->gain, GAIN * (0.06f + 1.18f * k[K_LEVEL]) * amp * exp2f(0.8f * press) * powf(261.6f / clampf(hz, 60, 2000), 0.25f), fresh);
}

/* how the throats are shared between left and right: the note itself, the two others on their own side and on the far one, and the pan */
typedef struct { float one, near1, far1, near2, far2, l, r; } Mix;
static Mix mix(const float *k, float side) {
  const float c1 = clampf(k[K_CHOIR] * 2, 0, 1), c2 = clampf(k[K_CHOIR] * 2 - 0.4f, 0, 1), sum = 1 / sqrtf(1 + c1 * c1 + c2 * c2);
  const float far = 1 - k[K_WIDTH], pan = side * k[K_WIDTH] * 0.35f * (1 - 0.7f * k[K_CHOIR]);
  return (Mix){ sum, sum * c1, sum * c1 * far, sum * c2, sum * c2 * far, sqrtf(1 - pan), sqrtf(1 + pan) };
}

static void sing(Me *m, Voice *v, float *l, float *r) {
  const float *k = m->now, rate = m->rate, rough = k[K_ROUGH], choir = k[K_CHOIR];
  float sec = v->leaving ? (v->leaving > 1 ? 0.0009f : 0.012f) : v->held ? k[K_ATTACK] * (1.35f - 0.85f * v->strike) : k[K_RELEASE] * (1.4f - 0.8f * v->lift);
  if (!v->held && !v->leaving && v->env < 0.004f) sec = 0.02f;       /* the very last of the tail, so a note always ends */
  const float goal = v->held ? 1 : 0, rate_env = 1 - expf(-1 / (clampf(sec, 0.0009f, 4) * 0.4f * rate));
  const Mix a = mix(m->was, v->pan), b = mix(k, v->pan);
  const float fryd = rough * rough * 0.75f, growl = rough * rough * 0.55f;
  const float slow = 1 - expf(-1 / (0.090f * rate)), quick = 1 - expf(-1 / (0.010f * rate));
  const float edge = 1 - expf(-TAU * 2200 / rate), part1 = 1 - 0.0062f, part2 = 1 + 0.0051f;            /* the others sing eleven cents under and nine over */

  for (int i = 0; i < AGM_STEP; i++) {
    const float t = (float)(i + 1) / AGM_STEP;
    float s[2], u, y[2], lvl;
#define AT(x) (a.x + (b.x - a.x) * t)
    v->inc.now += v->inc.step; v->open.now += v->open.step; v->tilt.now += v->tilt.step; v->ring.now += v->ring.step;
    v->voiced.now += v->voiced.step; v->air.now += v->air.step; v->gain.now += v->gain.step;
    v->env += rate_env * (goal - v->env);

    float src[THROATS] = { 0 };
    for (int th = 0; th < (choir > 0.001f ? THROATS : 1); th++) {
      const float inc = v->inc.now * (th == 0 ? 1 : th == 1 ? part1 : part2) * (1 + v->jit[th]);
      v->ph[th] += inc;
      if (v->ph[th] >= 1) {
        v->ph[th] -= 1;
        v->jit[th] = noise(&v->rng) * (0.0015f + 0.035f * rough);   /* no two breaths of the folds are alike */
        if (th == 0) v->fry ^= 1;
      }
      src[th] = pulse(v->ph[th], v->open.now, inc);
    }
    if (v->fry) src[0] *= 1 - fryd;
    if (growl > 0) { v->gph += 27 / rate; if (v->gph >= 1) v->gph -= 1; u = 1 - growl * (0.5f + 0.5f * sinf(TAU * v->gph)); src[0] *= u; src[1] *= u; src[2] *= u; }

    /* breath rushes hardest while the folds are open */
    u = noise(&v->rng) * v->air.now * (v->ph[0] < v->open.now ? 1.0f : 0.45f);
    s[0] = AT(one) * src[0] + AT(near1) * src[1] + AT(far2) * src[2];
    s[1] = AT(one) * src[0] + AT(far1) * src[1] + AT(near2) * src[2];
    lvl = 0;
    for (int e = 0; e < 1 + m->two; e++) {
      v->tilt_z[e] += v->tilt.now * (s[e] * v->voiced.now - v->tilt_z[e]);
      float x = v->tilt_z[e] + u;
      for (int q = FORMANTS - 1; q >= 0; q--) {           /* one resonance after the other, as in a throat: each vowel's loudnesses come by themselves */
        const float f1 = v->b[e][q].now += v->b[e][q].step, f2 = v->c[e][q].now += v->c[e][q].step;
        x = (1 - f1 - f2) * x + f1 * v->y1[e][q] + f2 * v->y2[e][q];
        v->y2[e][q] = v->y1[e][q]; v->y1[e][q] = x;
      }
      v->ring_z[e] += edge * (x - v->ring_z[e]); x += v->ring.now * (x - v->ring_z[e]);
      y[e] = x; lvl += x * x;
    }
    if (!m->two) { y[1] = y[0]; lvl *= 2; }
    v->power += (v->young > 0 ? quick : slow) * (0.5f * lvl - v->power);
    if (v->young > 0) v->young--;
    u = v->gain.now * v->env / sqrtf(v->power + 1e-4f);
    l[i] += y[0] * u * AT(l); r[i] += y[1] * u * AT(r);
  }
#undef AT
  if (!v->held && v->env < 0.0001f) memset(v, 0, sizeof *v);
}

static void step(Me *m, float *l, float *r) {        /* AGM_STEP frames */
  const float w = walkf(0.012f, m->rate);
  float power = 0, flash = 0;
  if (!m->started) { memcpy(m->now, m->knob, sizeof m->now); m->started = 1; }
  memcpy(m->was, m->now, sizeof m->was);
  for (int i = 0; i < K_N; i++) {               /* every knob walks to where it should be */
    float d = m->knob[i] - m->now[i];
    if (i == K_VOWEL) { if (d > 0.5f) d -= 1; else if (d < -0.5f) d += 1; }     /* the loop meets itself, so go the short way round */
    if (fabsf(d) < 1e-5f) m->now[i] = m->knob[i]; else m->now[i] += d * (i == K_THROAT ? 0.4f * w : w);
  }
  float moves = 0;
  static const int shape[] = { K_VOWEL, K_THROAT, K_BREATH, K_FOCUS, K_METAL };
  for (int i = 0; i < 5; i++) moves += fabsf(m->knob[shape[i]] - m->now[shape[i]]);
  if (moves > 0.002f)
    for (int n = 0; n < VOICES + LEAVING; n++) if (m->v[n].young < (int)(0.02f * m->rate)) m->v[n].young = (int)(0.02f * m->rate);   /* the loudness keeps up while these move */
  m->now[K_VOWEL] -= floorf(m->now[K_VOWEL]);
  m->two = m->now[K_CHOIR] > 0.001f || m->was[K_CHOIR] > 0.001f;
  if (m->two && m->was[K_CHOIR] <= 0.001f) for (int n = 0; n < VOICES + LEAVING; n++) {       /* the second mouth goes on from where the one was */
    Voice *v = &m->v[n];
    memcpy(v->y1[1], v->y1[0], sizeof v->y1[0]); memcpy(v->y2[1], v->y2[0], sizeof v->y2[0]);
    memcpy(v->b[1], v->b[0], sizeof v->b[0]); memcpy(v->c[1], v->c[0], sizeof v->c[0]); v->tilt_z[1] = v->tilt_z[0]; v->ring_z[1] = v->ring_z[0];
  }
  for (int i = 0; i < AGM_STEP; i++) l[i] = r[i] = 0;
  for (int n = 0; n < VOICES + LEAVING; n++) {
    Voice *v = &m->v[n];
    if (!v->sounding) continue;
    aim(m, v); v->fresh = 0;
    power += v->env * (0.3f + 0.7f * v->strike) * (0.7f + 0.5f * v->press_w); if (v->burst > flash) flash = v->burst;
    sing(m, v, l, r);
  }
  m->loud += (clampf(power * 0.6f, 0, 1) - m->loud) * w; m->flash = flash;
}

static void render(void *me, const agm_io *io) {
  Me *m = me;
  for (int f = 0; f < io->frames; f += AGM_STEP) step(m, io->out[0] + f, io->out[1] + f);
  const Voice *top = 0;                 /* the face looks at the newest note */
  for (int i = 0; i < VOICES + LEAVING; i++) { const Voice *w = &m->v[i]; if (w->sounding && w->env > 0.003f && (!top || w->age >= top->age)) top = w; }

  float f[3], to = 0; mouth(m->now[K_VOWEL], top ? top->slide_w : 0, f);
  const float w = 1 - expf(-(float)io->frames / (0.02f * m->rate));
  m->mouth += (clampf(log2f(f[1] / 780) / log2f(2300 / 780.0f), 0, 1) - m->mouth) * w;     /* 0 a round "oo", 1 a wide "ee" */
  if (top) to = top->env * clampf(0.25f + (f[0] - 260) / 700 + 0.25f * top->press_w, 0, 1);
  m->openv += (to - m->openv) * w;
  io->control[0] = m->loud; io->control[1] = m->mouth;

  if (io->view) {                       /* the mouth that can be seen to move */
    float *view = io->view, half = 0.20f + 0.30f * m->mouth;
    for (int i = 0; i < 64; i++) { const float x = (((float)i + 0.5f) / 64 - 0.5f) / half, u = 1 - x * x; view[i] = u > 0 ? m->openv * sqrtf(u) * (0.35f + 0.65f * u) : 0; }
    for (int j = 0; j < 32; j++) {      /* the five resonances as they stand, from 160 Hz to 6.4 kHz */
      const float at = 160 * exp2f((float)j * 5.32f / 31); float d = 0;
      if (top) for (int q = 0; q < FORMANTS; q++) { const float a = top->fq[q] * top->fq[q], g = a - at * at, b = top->bw[q] * at; d += 5 * log10f(a * a / (g * g + b * b)); }
      view[64 + j] = top ? clampf(top->env * (d + 30) / 62, 0, 1) : 0;
    }
    view[96] = m->loud; view[97] = m->openv; view[98] = clampf(m->now[K_BREATH] * 0.7f + m->flash * 0.5f, 0, 1); view[99] = clampf(m->flash, 0, 1);
    for (int i = 100; i < AGM_VIEW; i++) view[i] = 0;
  }
  if (io->light) {                      /* on a pad: the mouth glows where it is */
    const float x = m->now[K_VOWEL] * 4, y = 4 * clampf(log2f(2 * m->now[K_THROAT]) * 0.5f, 0, 1);
    for (int i = 0; i < AGM_SQUARES; i++) { const float dx = (float)(i % 5) - x, dy = (float)(4 - i / 5) - y; io->light[i] = clampf(1 - 0.75f * sqrtf(dx * dx + dy * dy), 0, 1) * (0.3f + 0.7f * m->loud); }
  }
}

AGM_EXPORT(atelier_syn_larynx) = { sizeof(agm_module), AGM_ABI, "atelier.syn.larynx", size, open, 0, say, render, 0, 0, 0 };
