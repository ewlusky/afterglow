/* Larynx - a voice that never says a word. Each note is a throat: a glottal pulse
 * with breath in it, sung through five resonances of a mouth that moves between
 * vowels. Strike begins the syllable, press sings harder, slide moves the mouth,
 * bend glides, lift lets it go.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 * This folder began as a copy of atelier.syn.example (MIT, Evan): the shape of
 * the file, the walking knobs and the voice stealing are his; the voice is new.
 */
#include <math.h>
#include "agm.h"

#define VOICES   24                     /* 16 can be held; the rest ring out after their note off */
#define THROATS  3                      /* a note can be one throat or a small choir */
#define FORMANTS 5
#define G0       0.70f                  /* measured with the check: one hard note */
#define TAU      6.2831853f
#define DTC1     0.99416f               /* the second throat sings ten cents under */
#define DTC2     1.00405f               /* the third, seven cents over */

enum { K_VOWEL, K_THROAT, K_BREATH, K_ROUGH, K_VIB, K_FOCUS, K_CHOIR, K_METAL,
       K_ATTACK, K_RELEASE, K_WIDTH, K_LEVEL, K_N };      /* the rows of module.json, in order */

/* The eight places of the vowel loop, in the order the knob passes them: F1, F2,
 * F3, and how loud each of the three rings. AH AE EH EE ER OO OH AW. */
static const float VOW[8][6] = {
  { 730.0f, 1090.0f, 2440.0f, 1.00f, 0.60f, 0.20f },
  { 690.0f, 1660.0f, 2490.0f, 1.00f, 0.75f, 0.25f },
  { 550.0f, 1770.0f, 2500.0f, 0.90f, 0.90f, 0.30f },
  { 280.0f, 2250.0f, 2930.0f, 0.70f, 1.00f, 0.45f },
  { 490.0f, 1350.0f, 1690.0f, 0.80f, 0.60f, 0.70f },
  { 310.0f,  870.0f, 2250.0f, 0.80f, 0.45f, 0.25f },
  { 460.0f,  800.0f, 2500.0f, 0.90f, 0.50f, 0.25f },
  { 570.0f,  840.0f, 2410.0f, 1.00f, 0.55f, 0.25f }
};
static const float BW0[FORMANTS] = { 90.0f, 110.0f, 150.0f, 260.0f, 320.0f };

typedef struct {
  int id, held, sounding, fresh, fry;   /* fry: every other glottal pulse is weak */
  uint32_t age, rng;
  float key, strike, bend, press, slide, lift;
  float f0;                             /* the pitch, walked: bend glides */
  float vw;                             /* the place on the vowel loop, walked */
  float opn, vibw;                      /* how open the mouth is, how deep the vibrato */
  float env;
  float ph[THROATS], vph[THROATS], jit[THROATS];
  float gph, burst;
  float fq[FORMANTS], wgt[FORMANTS], bw[FORMANTS];
  float b0[FORMANTS], a1[FORMANTS], a2[FORMANTS];
  float x1[FORMANTS], x2[FORMANTS], y1[FORMANTS], y2[FORMANTS];
  float lpy, tg, pan;
} Voice;

typedef struct {                        /* one copy. Nothing that changes lives outside it */
  float rate, knob[K_N];
  float vwbase, throat, breath, rough, vib, focus, metal, choir, width, level;
  Voice v[VOICES];
  uint32_t age;
  int quiet;
  float loud, mouth, openv, flash;
} Me;

static float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
/* how far to walk in one step of n frames to get most of the way in `sec` seconds */
static float walkf(float sec, float rate, int n) { return 1 - expf(-(float)n / (sec * rate)); }
static float ramp(float t) { return t * t * (3 - 2 * t); }        /* 0 to 1, smooth at both ends */

static float wobble(float ph) {        /* 0 .. 1 .. 0 over one turn: the shape of an LFO */
  float x = ph < 0.5f ? 2 * ph : 2 - 2 * ph;
  return ramp(clampf(x, 0.0f, 1.0f));
}

static float pulse(float p) {          /* the glottal flow: a slow rise, a quick shut, then quiet */
  float q = p * (1.0f / 0.62f);
  if (q >= 1.0f) return 0.0f;
  if (q < 0.70f) { float t = q * (1.0f / 0.70f); return t * t * (3 - 2 * t); }
  if (q < 0.88f) return 1.0f;
  float t = (q - 0.88f) * (1.0f / 0.12f);
  float u = 1 - t * t;
  return u * u;
}

static float noise(uint32_t *r) {      /* chance, seeded per note, never from outside */
  *r ^= *r << 13; *r ^= *r >> 17; *r ^= *r << 5;
  return (float)(int)(*r & 0xffff) * (1.0f / 32768.0f) - 1.0f;     /* -1 .. 1 */
}

static void bq(float f, float q, float rate, float *b0, float *a1, float *a2) {
  /* one resonance of the mouth: a band-pass whose peak gain is one, so it cannot howl */
  if (f < 20.0f) f = 20.0f;
  if (f > 0.22f * rate) f = 0.22f * rate;
  if (q < 1.0f) q = 1.0f;
  if (q > 30.0f) q = 30.0f;
  float w = TAU * f / rate, al = sinf(w) * (0.5f / q), n = 1.0f / (1.0f + al);
  *b0 = al * n; *a1 = -2.0f * cosf(w) * n; *a2 = (1.0f - al) * n;     /* b2 is -b0; RBJ's a1 = -2cos w, a2 = 1 - al */
}

static void clearv(Voice *v) {          /* nothing of the last note is left to ring */
  v->held = v->sounding = v->fresh = v->fry = 0;
  v->env = v->f0 = v->burst = v->gph = 0.0f;
  for (int i = 0; i < THROATS; i++) v->ph[i] = v->vph[i] = v->jit[i] = 0.0f;
  for (int i = 0; i < FORMANTS; i++)
    v->x1[i] = v->x2[i] = v->y1[i] = v->y2[i] = v->b0[i] = v->a1[i] = v->a2[i] = v->bw[i] = 0.0f;
  v->lpy = v->tg = 0.0f;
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
      if (!v->sounding) clearv(v);     /* one that still rings goes on from where it is */
      m->quiet = 0;                     /* a new note wakes the copy, even just after AGM_QUIET */
      v->id = e->id; v->held = v->sounding = 1; v->key = (float)e->index; v->strike = e->v;
      v->bend = v->press = v->slide = 0; v->lift = 0.5f;
      v->fresh = 1; v->age = m->age++;
      v->pan = (m->age & 1) ? -1.0f : 1.0f;
      v->rng = 0x9E3779B9u ^ (m->age * 2654435761u);
      v->burst = v->strike * v->strike;          /* a hard strike begins with a consonant */
      break;
    case AGM_NOTE_OFF: if ((v = find(m, e->id))) { v->held = 0; v->lift = e->v; } break;
    case AGM_BEND:     if ((v = find(m, e->id))) v->bend = e->v; break;
    case AGM_PRESS:    if ((v = find(m, e->id))) v->press = e->v; break;
    case AGM_SLIDE:    if ((v = find(m, e->id))) v->slide = e->v; break;
    case AGM_KNOB:     if (e->index >= 0 && e->index < K_N) m->knob[e->index] = e->v; break;
    case AGM_QUIET:    m->quiet = 1; for (int i = 0; i < VOICES; i++) m->v[i].held = 0; break;
    default: break;                     /* tempo, beat, key, chord: this voice has no use for them */
  }
}

static void step(Me *m, float *l, float *r) {        /* AGM_STEP frames */
  const float *k = m->knob, rate = m->rate, ir = 1.0f / rate;
  const float wknob = walkf(0.012f, rate, AGM_STEP);
  const float lvl0 = m->level, wid0 = m->width;
  float power = 0.0f, flash = 0.0f;

  {  /* every knob walks to where it should be: nothing a finger does may click */
    float d = k[K_VOWEL] - m->vwbase;                /* the loop meets itself, so go the short way round */
    if (d > 0.5f) d -= 1; else if (d < -0.5f) d += 1;
    m->vwbase += d * wknob;
    m->vwbase -= floorf(m->vwbase);
  }
  m->throat += (k[K_THROAT] - m->throat) * wknob;
  m->breath += (k[K_BREATH] - m->breath) * wknob;
  m->rough  += (k[K_ROUGH]  - m->rough)  * wknob;
  m->vib    += (k[K_VIB]    - m->vib)    * wknob;
  m->focus  += (k[K_FOCUS]  - m->focus)  * wknob;
  m->metal  += (k[K_METAL]  - m->metal)  * wknob;
  m->choir  += (k[K_CHOIR]  - m->choir)  * wknob;
  m->width  += (k[K_WIDTH]  - m->width)  * wknob;
  m->level  += (k[K_LEVEL]  - m->level)  * wknob;

  for (int i = 0; i < AGM_STEP; i++) l[i] = r[i] = 0;

  for (int n = 0; n < VOICES; n++) {
    Voice *v = &m->v[n];
    if (!v->sounding) continue;

    /* where this throat sings */
    float hz = clampf(440 * exp2f((v->key + v->bend - 69) / 12), 20.0f, 10000.0f);
    if (v->fresh) v->f0 = hz; else v->f0 += (hz - v->f0) * walkf(0.010f, rate, AGM_STEP);

    /* the mouth: the knob's place, moved by slide, and how open the press is */
    float vpos = m->vwbase + 0.42f * v->slide;
    vpos -= floorf(vpos);
    float dv = vpos - v->vw;
    if (dv > 0.5f) dv -= 1; else if (dv < -0.5f) dv += 1;
    v->vw += dv * (v->fresh ? 1.0f : walkf(0.020f, rate, AGM_STEP));
    v->vw -= floorf(v->vw);

    float opnt = clampf(0.18f + 0.55f * v->press + 0.30f * v->strike, 0, 1);
    v->opn += (opnt - v->opn) * (v->fresh ? 1.0f : wknob);
    float brt = clampf(0.25f + 0.60f * v->press + 0.25f * m->rough * v->press, 0, 1);
    float vt = m->vib * (0.45f + 0.55f * v->press);
    v->vibw += (vt - v->vibw) * (v->fresh ? 1.0f : wknob);
    float vdepth = v->vibw * (50.0f + 30.0f * v->press) * 0.000577f;   /* cents, as a ratio: in tune but alive */

    /* the eight places of the loop, two of them at once */
    float row[6];
    {
      float x = v->vw * 8;
      int i = (int)x; if (i > 7) i = 7;
      float f = ramp(clampf(x - (float)i, 0.0f, 1.0f));
      int j = (i + 1) & 7;
      for (int q = 0; q < 6; q++) row[q] = VOW[i][q] + (VOW[j][q] - VOW[i][q]) * f;
    }
    float ft[FORMANTS] = {
      row[0] * (0.82f + 0.30f * v->opn) * m->throat,
      row[1] * m->throat,
      row[2] * m->throat,
      3250 * m->throat * (1 + 0.45f * m->metal),
      3850 * m->throat * (1 + 0.85f * m->metal)
    };
    if (ft[0] < hz * 1.15f) ft[0] = hz * 1.15f;      /* a high note lifts the first resonance to its pitch, as a soprano does */
    float wt[FORMANTS] = {
      row[3] * (0.75f + 0.55f * v->opn),
      row[4],
      row[5] * (0.80f + 0.40f * brt),
      0.16f * (0.60f + 1.50f * brt) * (1 + 2.0f * m->metal),
      0.11f * (0.60f + 1.50f * brt) * (1 + 2.6f * m->metal)
    };
    float wm = v->fresh ? 1.0f : walkf(0.020f, rate, AGM_STEP);
    float root = sqrtf(m->throat);
    for (int q = 0; q < FORMANTS; q++) {
      v->fq[q] += (ft[q] - v->fq[q]) * wm;
      v->wgt[q] += (wt[q] - v->wgt[q]) * wm;
      float bw = BW0[q] * root * (1.70f - 0.90f * m->focus) * (q >= 3 ? 1.0f - 0.45f * m->metal : 1.0f);
      if (bw < 1.0f) bw = 1.0f;
      v->bw[q] = bw;
      bq(v->fq[q], v->fq[q] / bw, rate, &v->b0[q], &v->a1[q], &v->a2[q]);
    }

    /* the tilt of the source, walked with the rest */
    float fc = 220 * exp2f(2.8f * brt);
    float gt = 1 - expf(-TAU * fc * ir);
    if (v->fresh) v->tg = gt; else v->tg += (gt - v->tg) * wknob;

    /* the loudness of the note: strike sets out, press leans on it */
    float sus = clampf((0.32f + 0.68f * v->strike) * (0.78f + 0.30f * v->press), 0, 0.95f);
    float sec;
    if (m->quiet) sec = 0.0008f;
    else if (v->held) sec = clampf(k[K_ATTACK] * (1.35f - 1.05f * v->strike), 0.002f, 3.0f);
    else if (v->env < 0.004f) sec = 0.02f;            /* the very last of the tail, so a note always ends */
    else sec = clampf(k[K_RELEASE] * (1.55f - 0.95f * v->lift), 0.02f, 4.0f);
    float goal = v->held ? sus : 0, env0 = v->env;
    v->env += (goal - v->env) * walkf(sec * 0.4f, rate, AGM_STEP);

    v->burst *= 1 - walkf(0.020f, rate, AGM_STEP);   /* the consonant of the strike, gone in a few tens of ms */

    /* one throat, or three that sing together */
    float c1 = clampf((m->choir - 0.18f) * 1.5f, 0, 1);
    float c2 = clampf((m->choir - 0.55f) * 2.2f, 0, 1);
    float nrm = 1 / (1 + 0.75f * c1 + 0.75f * c2);
    float am[THROATS] = { nrm, 0.8f * c1 * nrm, 0.8f * c2 * nrm };

    float gam = m->rough * m->rough * 0.5f;          /* rough: the note trembles at 26 Hz */
    float fryd = m->rough * m->rough * m->rough * 0.55f;
    float nb = m->breath * 0.45f + v->burst * 1.4f + m->rough * 0.10f;
    float dr = 0.45f * v->press * v->press * (0.30f + 0.70f * m->rough);   /* kept small: it must soften, never flip */

    for (int i = 0; i < AGM_STEP; i++) {
      float t = (float)(i + 1) / AGM_STEP;
      float env = env0 + (v->env - env0) * t;
      float lvl = lvl0 + (m->level - lvl0) * t;
      float wid = wid0 + (m->width - wid0) * t;

      /* the glottal source: a slow pulse per throat, each with its own vibrato */
      float fam = 1 - (v->fry ? fryd : 0);           /* every other pulse weaker: vocal fry */
      float src = 0;
      for (int th = 0; th < THROATS; th++) {
        if (am[th] < 0.001f) continue;
        float f = v->f0 * (th == 0 ? 1.0f : th == 1 ? DTC1 : DTC2);
        v->vph[th] += (4.8f + 0.45f * th) * ir;
        if (v->vph[th] >= 1) v->vph[th] -= 1;
        float wv = wobble(v->vph[th]) * 2 - 1;
        v->ph[th] += f * (1 + v->jit[th] + wv * vdepth) * ir;
        if (v->ph[th] >= 1) {
          v->ph[th] -= 1;
          v->jit[th] = noise(&v->rng) * 0.018f * m->rough;   /* rough again: the period wanders */
          if (th == 0) v->fry = v->fry ? 0 : 1;
        }
        src += am[th] * pulse(v->ph[th]);
      }
      src *= fam;

      v->gph += 26 * ir;
      if (v->gph >= 1) v->gph -= 1;
      src *= 1 - gam * wobble(v->gph);               /* the growl */

      src += noise(&v->rng) * nb;                    /* breath, and the consonant, sung through the same mouth */

      v->lpy += v->tg * (src - v->lpy);              /* the tilt: the sharp shut of each pulse carries the buzz */
      float s = src - v->lpy;

      float out = 0;
      for (int q = 0; q < FORMANTS; q++) {           /* the mouth: five resonances side by side */
        float y = v->b0[q] * (s - v->x2[q]) - v->a1[q] * v->y1[q] - v->a2[q] * v->y2[q];
        v->x2[q] = v->x1[q]; v->x1[q] = s;
        v->y2[q] = v->y1[q]; v->y1[q] = y;
        out += v->wgt[q] * y;
      }
      float sat = clampf(out, -1.2f, 1.2f);          /* the soften can never flip: past the clamp it only offsets */
      out -= dr * sat * sat * sat;                   /* a hard press roughs the voice a little */

      float sv = out * G0 * lvl * env;
      float p = v->pan * wid * 0.5f;
      l[i] += sv * (1 - p);
      r[i] += sv * (1 + p);
    }
    power += v->env;
    if (v->burst > flash) flash = v->burst;
    v->fresh = 0;
    if (!v->held && v->env < 0.0001f) clearv(v);     /* quite gone: empty it, so nothing rings an emptied mouth again */
  }
  m->loud = clampf(power * 0.25f, 0, 1);
  m->flash = flash;
}

static void render(void *me, const agm_io *io) {
  Me *m = me;
  for (int f = 0; f < io->frames; f += AGM_STEP) step(m, io->out[0] + f, io->out[1] + f);

  io->control[0] = m->loud;            /* Loudness */

  /* the face looks at the newest note */
  const Voice *top = 0;
  for (int i = 0; i < VOICES; i++) {
    const Voice *w = &m->v[i];
    if (w->sounding && w->env > 0.003f && (!top || w->age >= top->age)) top = w;
  }
  m->mouth = top ? top->vw : m->vwbase;
  io->control[1] = m->mouth;           /* Mouth: where the vowel is, for a cable to another knob */

  float spread = 0.5f, open = 0;
  if (top) {
    spread = clampf((top->fq[1] - top->fq[0]) / 1600.0f, 0.12f, 1.0f);
    open = top->opn * (0.30f + 0.70f * top->env);
  }
  m->openv = open * (0.5f + 0.5f * spread);          /* a round vowel is a smaller opening */

  if (io->view) {                       /* the mouth that can be seen to move */
    float *view = io->view;
    float hwn = 0.16f + 0.70f * spread;              /* a spread vowel is a wide grin, a round one an O */
    for (int i = 0; i < 64; i++) {
      float x = ((float)i + 0.5f) / 64 - 0.5f;
      float q = x / hwn;
      float u = 1 - q * q;
      view[i] = u > 0 ? clampf(m->openv * u * u * u, 0, 1) : 0;
    }
    for (int j = 0; j < 32; j++) {                    /* the five resonances, as the voice print under the face */
      float f = 160 * powf(40, (float)j / 31);
      float e = 0.03f;
      if (top) for (int q = 0; q < FORMANTS; q++) {
        float d = (f - top->fq[q]) / (top->bw[q] * 1.6f);
        e += top->wgt[q] / (1 + d * d);
      }
      view[64 + j] = clampf(e * 0.55f, 0, 1);
    }
    view[96] = m->loud;
    view[97] = m->openv;
    view[98] = clampf(m->breath * 0.7f + m->flash * 0.5f, 0, 1);
    view[99] = clampf(m->flash, 0, 1);
    for (int i = 100; i < AGM_VIEW; i++) view[i] = 0;
  }

  if (io->light) {                      /* on a pad: the mouth glows where it is */
    for (int i = 0; i < AGM_SQUARES; i++) io->light[i] = 0;
    int cx = (int)(m->vwbase * 4.99f); if (cx > 4) cx = 4;
    float tn = clampf((m->throat - 0.5f) / 1.5f, 0, 1);
    int cy = (int)((1 - tn) * 4.99f); if (cy > 4) cy = 4;
    int sq = cy * 5 + cx;
    float val = 0.25f + 0.75f * m->loud;
    io->light[sq] = val;
    if (cx > 0) io->light[sq - 1] = val * 0.4f;
    if (cx < 4) io->light[sq + 1] = val * 0.4f;
    if (cy > 0) io->light[sq - 5] = val * 0.4f;
    if (cy < 4) io->light[sq + 5] = val * 0.4f;
  }

  for (int i = 0; i < VOICES; i++) if (m->v[i].sounding) return;
  m->quiet = 0;                         /* all silent: ready for the next note */
}

AGM_EXPORT(atelier_syn_larynx) = { sizeof(agm_module), AGM_ABI, "atelier.syn.larynx", size, open, 0, say, render, 0, 0, 0 };
