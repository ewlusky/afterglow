/* atelier.syn.tine - struck and plucked metal for ten expressive fingers.
 * Every note is a bank of ringing metal modes with a nail click and a thump of the body,
 * and a ghost that shimmers under pressure: thumb pianos, music boxes, small gongs, bells.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 the module's maker (written by GLM, Z.ai). */
#include <math.h>
#include "agm.h"

#define VOICES 20                    /* 16 can be held; four more ring out after their note off */
#define MODES  8                     /* the most modes any metal has */
#define TBL    2048                  /* a sine table of the copy's own, filled in open */
#define SCALE  0.07f                 /* one hard note is about a tenth of full scale */
#define TAU    6.2831853f

enum { K_METAL, K_TONE, K_RING, K_SHIMMER, K_ATTACK, K_CATCH, K_BODY, K_PITCH, K_SPACE, K_LEVEL, K_WOBBLE, K_N };

typedef struct {                     /* a metal: its modes, and how it answers the touch */
  int n;
  float ratio[MODES];                /* mode pitches against the note */
  float amp[MODES];                  /* how loud each is struck (the sums are near enough equal) */
  float tau[MODES];                  /* seconds to die at C4 */
  float spread;                      /* how far the ghost sings apart: the beat */
  float wob;                         /* its own wobble rate, Hz */
  float bend;                        /* how far press sharpens the tine, in semitones */
} Mat;

static const Mat MAT[8] = {
  { 4, { 1, 2.42f, 6.31f, 9.83f, 0, 0, 0, 0 },                        /* kalimba: the bridge loads the tine */
      { 1.333f, .56f, .213f, .093f, 0, 0, 0, 0 },
      { 2.6f, .5f, .22f, .12f, 0, 0, 0, 0 }, .004f, 5.2f, .22f },
  { 5, { 1, 3.98f, 7.59f, 11.17f, 15.4f, 0, 0, 0 },                   /* music box: a very stretched comb */
      { 1.35f, .405f, .243f, .135f, .068f, 0, 0, 0 },
      { 1.9f, .45f, .22f, .13f, .08f, 0, 0, 0 }, .0022f, 5.8f, .04f },
  { 8, { 1, 1.183f, 1.506f, 2.02f, 2.56f, 2.92f, 3.66f, 4.94f },      /* gong: crowded and inharmonic */
      { .69f, .36f, .32f, .277f, .208f, .166f, .111f, .069f },
      { 4.2f, 3.4f, 2.7f, 2.1f, 1.6f, 1.2f, .85f, .55f }, .013f, 4.6f, 0 },
  { 5, { .5f, 1, 2.76f, 5.4f, 8.93f, 0, 0, 0 },                       /* chime: a hum an octave below */
      { .354f, 1.106f, .42f, .221f, .0995f, 0, 0, 0 },
      { 3.1f, 2.7f, 1.5f, .7f, .35f, 0, 0, 0 }, .0012f, 4.9f, 0 },
  { 6, { 1, 1.42f, 1.98f, 2.76f, 3.42f, 4.52f, 0, 0 },                /* plate: short and clangy */
      { .812f, .447f, .39f, .276f, .179f, .097f, 0, 0 },
      { 1, .68f, .5f, .34f, .24f, .15f, 0, 0 }, .007f, 6.1f, .06f },
  { 4, { 1, 3.93f, 7.83f, 12.4f, 0, 0, 0, 0 },                        /* toy piano: a stiff little tine */
      { 1.457f, .495f, .175f, .073f, 0, 0, 0, 0 },
      { 1.15f, .3f, .13f, .07f, 0, 0, 0, 0 }, .003f, 5.5f, .1f },
  { 5, { 1, 1.028f, 2.71f, 5.19f, 8.1f, 0, 0, 0 },                    /* bowl: two close modes beating */
      { 1.17f, .444f, .351f, .164f, .07f, 0, 0, 0 },
      { 5.2f, 4.6f, 3.4f, 2, 1, 0, 0, 0 }, .0045f, 3.6f, 0 },
  { 7, { .5f, 1, 1.19f, 1.56f, 2, 2.67f, 3.01f, 0 },                  /* bell: hum, prime, tierce, quint */
      { .255f, .849f, .407f, .306f, .221f, .102f, .059f, 0 },
      { 3.3f, 2.9f, 2, 1.5f, 1.1f, .7f, .45f, 0 }, .0014f, 5, 0 },
};

static const int SQ[AGM_SQUARES] = {  /* the Lightpad's notes, top left to bottom right: C3 bottom left to F6 */
  83, 84, 86, 88, 89,  74, 76, 77, 79, 81,  65, 67, 69, 71, 72,  57, 59, 60, 62, 64,  48, 50, 52, 53, 55
};

typedef struct {
  int32_t id, held, sounding, key;
  float strike, bend, press, slide, lift;
  const Mat *mat;                    /* the metal it was struck in: a knob turn does not bend ringing notes */
  float hz;                          /* the pitch it walks to */
  float ph[MODES], pg[MODES];        /* phases of the modes and of their ghosts */
  float amp[MODES], tgt[MODES];      /* ringing loudness, and where the strike is taking it */
  float tT[MODES];                   /* the tone tilt of each mode, kept for the face's wave */
  float g, e, pw, flash;             /* ghost gain, brightness, how much is sounding, the last strike */
  float click, ctt, ctf, lp;         /* the nail: loudness, decay, softness, low-pass state */
  float body[2], bph[2];             /* the thump of the body */
  float wobph, wob, pan;
  uint32_t rng, age;
} Voice;

typedef struct {                     /* one copy: nothing that changes lives outside it */
  float rate, knob[K_N];
  float tone, ring, shim, width, level, wobd, loud;    /* smoothed knobs */
  float tbl[TBL + 1];
  Voice v[VOICES];
  uint32_t age;
  int quiet, newest;
} Me;

static float clampf(float x, float lo, float hi) { if (!(x >= lo)) return lo; if (x > hi) return hi; return x; }
static float w1(float x) { x -= floorf(x); return x; }
static float walk(float sec, float rate, int n) { return 1 - expf(-(float)n / (sec * rate)); }
static float tsin(const Me *m, float ph) {       /* a sine from the table: ph already wrapped to 0..1 */
  float x = ph * TBL;
  int i = (int)x & (TBL - 1);
  return m->tbl[i] + (m->tbl[i + 1] - m->tbl[i]) * (x - (float)(int)x);
}

static size_t size(float rate, const agm_files *f) { (void)rate; (void)f; return sizeof(Me); }

static int open(void *me, float rate, const agm_files *f) {
  Me *m = me; (void)f;
  m->rate = rate > 0 ? rate : 48000;
  for (int i = 0; i <= TBL; i++) m->tbl[i] = sinf(TAU * (float)i / TBL);
  m->level = 0.75f;                  /* only until the first AGM_KNOB, which the app always sends first */
  return 1;
}

static Voice *find(Me *m, int id) { for (int i = 0; i < VOICES; i++) if (m->v[i].held && m->v[i].id == id) return &m->v[i]; return 0; }
static Voice *take(Me *m) {          /* a free voice, or the quietest of those let go */
  Voice *best = 0;
  for (int i = 0; i < VOICES; i++) { Voice *v = &m->v[i]; if (!v->sounding) return v; if (!v->held && (!best || v->pw < best->pw)) best = v; }
  return best;
}

static void say(void *me, const agm_event *e) {
  Me *m = me; Voice *v;
  switch (e->what) {
    case AGM_NOTE_ON: {
      v = find(m, e->id);                        /* the same tine, struck again while it rings */
      if (!v && !(v = take(m))) return;
      int again = v->sounding;
      const Mat *ma = &MAT[(int)clampf(m->knob[K_METAL], 0, 7)];
      v->id = e->id; v->held = v->sounding = 1; v->key = e->index;
      v->strike = clampf(e->v, 0, 1);
      v->bend = v->press = v->slide = 0; v->lift = 1;
      v->mat = ma; v->age = m->age++;
      v->pan = clampf((e->index - 60) / 26.0f, -1, 1) * 0.75f;   /* low notes left, high right, like the face of a kalimba */
      v->flash = v->strike; if (!again) { v->g = 0; v->e = 1; }   /* a stolen voice keeps walking where it was */
      m->newest = (int)(v - m->v);
      float hz = clampf(440 * exp2f((v->key + clampf(m->knob[K_PITCH], -24, 24) - 69) / 12), 8, 9000);
      if (!again) v->hz = hz;                    /* a new note starts on its pitch; a stolen one walks there */
      float tone = clampf(m->knob[K_TONE], 0, 1);
      for (int i = 0; i < MODES; i++) {
        float A = 0;
        if (i < ma->n) {
          float d = ma->n > 1 ? (float)i / (ma->n - 1) : 0, f = hz * ma->ratio[i], q = f / 16500;
          A = ma->amp[i] * powf(v->strike, 0.22f + 0.55f * d) * powf(2, 3.4f * (tone - 0.5f) * d) / (1 + q * q * q * q);
        }
        v->tgt[i] = clampf(A + (again ? 0.35f * v->amp[i] : 0), 0, 1.6f);   /* energy adds; the phase stays */
        if (!again) { v->amp[i] = 0; v->ph[i] = 0; v->pg[i] = 0; }
      }
      for (int i = ma->n; i < MODES; i++) { v->tgt[i] = 0; v->amp[i] = 0; } /* modes the new metal lacks are never summed */
      float atk = clampf(m->knob[K_ATTACK], 0.2f, 60);
      v->ctt = 0.0025f + atk * 0.00028f;                       /* the nail: from a pick to a felt */
      v->ctf = clampf(9000 * exp2f(-0.021f * atk) * (0.4f + 1.3f * tone), 700, 15000);
      v->click = (0.1f + 0.9f * v->strike) * (1 - 0.55f * atk / 60) * (0.45f + 0.75f * tone) * 0.5f;
      v->lp = 0;
      float body = clampf(m->knob[K_BODY], 0, 1) * (0.4f + 0.6f * v->strike);
      v->body[0] = body * 0.9f; v->body[1] = body * 0.45f;
      v->rng = 0x9E3779B9u * (uint32_t)(e->id + 131) + v->age * 0x85EBCA6Bu + 7u;   /* the chance of the nail, seeded by the note */
      break;
    }
    case AGM_NOTE_OFF: if ((v = find(m, e->id))) { v->held = 0; v->lift = clampf(e->v, 0, 1); } break;
    case AGM_BEND:     if ((v = find(m, e->id))) v->bend = e->v; break;      /* any size: tuning arrives this way */
    case AGM_PRESS:    if ((v = find(m, e->id))) v->press = clampf(e->v, 0, 1); break;
    case AGM_SLIDE:    if ((v = find(m, e->id))) v->slide = clampf(e->v, -1, 1); break;
    case AGM_KNOB:     if (e->index >= 0 && e->index < K_N) m->knob[e->index] = e->v; break;
    case AGM_QUIET:    m->quiet = 1; for (int i = 0; i < VOICES; i++) m->v[i].held = 0; break;
    default: break;                  /* tempo, beat, key, chord, play, stop: nothing here hangs on them */
  }
}

static void step(Me *m, float *l, float *r) {     /* AGM_STEP frames: all the slow work happens once per step */
  const float *k = m->knob;
  float slow = walk(0.01f, m->rate, AGM_STEP), glide = walk(0.02f, m->rate, AGM_STEP);
  float wid0 = m->width, lev0 = m->level, power = 0;
  m->tone  += (clampf(k[K_TONE], 0, 1)     - m->tone)  * slow;
  m->ring  += (clampf(k[K_RING], 0.05f, 8) - m->ring)  * slow;
  m->shim  += (clampf(k[K_SHIMMER], 0, 1)  - m->shim)  * slow;
  m->width += (clampf(k[K_SPACE], 0, 1)    - m->width) * slow;
  m->level += (clampf(k[K_LEVEL], 0, 1)    - m->level) * slow;
  m->wobd  += (clampf(k[K_WOBBLE], 0, 1)   - m->wobd)  * slow;
  for (int i = 0; i < AGM_STEP; i++) l[i] = r[i] = 0;

  for (int n = 0; n < VOICES; n++) {
    Voice *v = &m->v[n];
    if (!v->sounding) continue;
    const Mat *ma = v->mat;

    float bnd = v->bend + clampf(k[K_PITCH], -24, 24) + v->press * ma->bend;    /* press leans on the tine */
    float hzt = clampf(440 * exp2f((v->key + bnd - 69) / 12), 8, 9000);
    float hz0 = v->hz > 0 ? v->hz : hzt;
    v->hz = hz0 + (hzt - hz0) * glide;

    float rel = 1;                  /* after the note off, caught or let ring; after QUIET, fast */
    if (m->quiet) rel = expf(-1 / (0.0012f * m->rate));
    else if (!v->held) {
      float c = clampf(k[K_CATCH], 0, 1);
      rel = expf(-1 / ((0.006f + (1 - c * (1 - 0.6f * v->lift)) * 2) * m->rate));
    }

    /* tone leans the bank: the knob tilts it, slide leans on where it was plucked, press opens it */
    float e_t = clampf((0.6f + 0.8f * m->tone) * (1 + 0.45f * v->slide + 0.2f * v->press), 0.32f, 2.2f);
    float e0 = v->e > 0 ? v->e : e_t;
    v->e = e0 + (e_t - e0) * slow;
    float g_t = clampf(m->shim * 0.25f + v->press * (0.12f + 0.5f * m->shim), 0, 0.4f);   /* press blooms the ghost */
    float g0 = v->g;
    v->g = g0 + (g_t - g0) * slow;
    float sp = ma->spread * (0.45f + 1.1f * m->shim);           /* more shimmer, faster beat */

    float tau0 = clampf(powf(261.6f / v->hz, 0.55f), 0.45f, 2.2f) * m->ring;    /* low notes ring longer */
    float inc0[MODES], dinc[MODES], mi[MODES], T0[MODES], T1[MODES];
    for (int i = 0; i < ma->n; i++) {
      float f0 = hz0 * ma->ratio[i], f1 = v->hz * ma->ratio[i];
      inc0[i] = f0 / m->rate;
      dinc[i] = (f1 - f0) / m->rate;               /* the glide, spread over the step */
      mi[i] = expf(-1 / (ma->tau[i] * tau0 * m->rate)) * rel;
      float q0 = f0 / 16500, q1 = f1 / 16500;      /* what would fold on high notes is quieted instead */
      T0[i] = clampf(powf(e0, i * 0.4f), 0.04f, 6) / (1 + q0 * q0 * q0 * q0);
      T1[i] = clampf(powf(v->e, i * 0.4f), 0.04f, 6) / (1 + q1 * q1 * q1 * q1);
      v->tT[i] = T1[i];
    }

    float wf = walk(0.006f, m->rate, 1);           /* the strike itself: energy walks in over about 6 ms */
    float cta = 1 - expf(-TAU * v->ctf / m->rate);
    float ctm = expf(-1 / (v->ctt * m->rate)) * rel;
    float bm = expf(-1 / (0.045f * m->rate)) * rel, bm2 = expf(-1 / (0.028f * m->rate)) * rel;
    float binc0 = 106 / m->rate, binc1 = 191 / m->rate;
    float winc = ma->wob / m->rate;
    float wob_t = m->wobd * (0.35f + 0.65f * v->press);          /* press stirs it a little harder */
    float wob0 = v->wob;
    v->wob = wob0 + (wob_t - wob0) * slow;
    float flm = expf(-(float)AGM_STEP / (0.16f * m->rate));      /* the face's hammer falls back */
    v->flash *= flm;

    for (int f = 0; f < AGM_STEP; f++) {
      float t = (f + 1) * (1.0f / AGM_STEP), s = 0, gl = g0 + (v->g - g0) * t;
      for (int i = 0; i < ma->n; i++) {
        float a = v->amp[i];
        if (a < 2e-5f && v->tgt[i] < 2e-5f) continue;
        float w = tsin(m, v->ph[i]);
        if (gl > 0.004f) w += gl * tsin(m, v->pg[i]);
        s += (T0[i] + (T1[i] - T0[i]) * t) * a * w;
        float dc = inc0[i] + dinc[i] * t;
        v->ph[i] = w1(v->ph[i] + dc);
        v->pg[i] = w1(v->pg[i] + dc * (1 + sp));
        v->tgt[i] *= mi[i];
        float am = a * mi[i];
        v->amp[i] = am + (v->tgt[i] - am) * wf;
      }
      if (v->click > 1e-5f) {                      /* the nail, or the felt */
        v->rng = v->rng * 1664525u + 1013904223u;
        float nz = (float)(int32_t)(v->rng >> 8) * (1.0f / 8388608.0f) - 1;
        v->lp += (nz - v->lp) * cta;
        s += v->click * v->lp * 2;
        v->click *= ctm;
      }
      if (v->body[0] > 1e-5f || v->body[1] > 1e-5f) {    /* the thump of the body */
        s += tsin(m, v->bph[0]) * v->body[0] + tsin(m, v->bph[1]) * v->body[1];
        v->bph[0] = w1(v->bph[0] + binc0);
        v->bph[1] = w1(v->bph[1] + binc1);
        v->body[0] *= bm; v->body[1] *= bm2;
      }
      if (v->wob > 0.004f) {                       /* a stirred gong */
        s *= 1 - v->wob * 0.45f * (1 - tsin(m, w1(v->wobph + 0.25f)));
        v->wobph = w1(v->wobph + winc);
      }
      s *= SCALE * (lev0 + (m->level - lev0) * t);
      float pp = v->pan * 0.6f * (wid0 + (m->width - wid0) * t);
      l[f] += s * (1 - pp);
      r[f] += s * (1 + pp);
    }

    float pw = v->click * 2 + v->body[0] + v->body[1];
    for (int i = 0; i < ma->n; i++) pw += v->amp[i] * T1[i];
    v->pw = pw * (1 + v->g);
    power += v->pw;
    if (!v->held && v->pw < 2e-4f) { v->sounding = 0; v->pw = 0; v->flash = 0; }
  }
  m->loud += (clampf(power * 0.4f, 0, 1) - m->loud) * walk(0.06f, m->rate, AGM_STEP);
}

static void render(void *me, const agm_io *io) {
  Me *m = me;
  for (int f = 0; f < io->frames; f += AGM_STEP) step(m, io->out[0] + f, io->out[1] + f);
  io->control[0] = m->loud;                        /* how much is sounding */
  if (io->light) {                                 /* the pad shows its own notes ringing */
    for (int i = 0; i < AGM_SQUARES; i++) {
      float b = 0;
      for (int n = 0; n < VOICES; n++) if (m->v[n].sounding && m->v[n].key == SQ[i]) {
        float p = m->v[n].pw * 0.45f;
        if (p > b) b = p;
      }
      io->light[i] = clampf(b, 0, 1);
    }
  }
  if (io->view) {                                  /* for the face: the newest note's wave, how loud, the last strike */
    const Voice *v = &m->v[m->newest];
    const Mat *ma = v->mat ? v->mat : &MAT[0];
    float spv = ma->spread * (0.45f + 1.1f * m->shim);
    for (int i = 0; i < 64; i++) {
      float t = (float)i / 63, y = 0;
      for (int s = 0; s < ma->n; s++) {
        if (v->amp[s] < 2e-5f) continue;
        float w = tsin(m, w1(v->ph[s] + ma->ratio[s] * t));
        if (v->g > 0.004f) w += v->g * tsin(m, w1(v->pg[s] + ma->ratio[s] * t * (1 + spv)));
        y += v->amp[s] * v->tT[s] * w;
      }
      io->view[i] = 0.5f + 0.5f * clampf(y * 0.35f, -0.98f, 0.98f);
    }
    io->view[64] = m->loud;
    io->view[65] = clampf(v->flash, 0, 1);
  }
  for (int i = 0; i < VOICES; i++) if (m->v[i].sounding) return;
  m->quiet = 0;                                    /* all silent: ready for the next note */
}

AGM_EXPORT(atelier_syn_tine) = { sizeof(agm_module), AGM_ABI, "atelier.syn.tine", size, open, 0, say, render, 0, 0, 0 };
