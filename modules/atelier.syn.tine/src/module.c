/* atelier.syn.tine - struck and plucked metal for ten expressive fingers.
 * Every note is a bank of ringing metal modes with a nail click and a thump of the body,
 * a ghost that shimmers under pressure and little rings that buzz: thumb pianos, music boxes, small gongs, bells.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 the module's maker (written by GLM, Z.ai). */
#include <math.h>
#include "agm.h"

#define VOICES 20                    /* 16 can be held; four more ring out after their note off */
#define MODES  12                    /* the most modes any metal has */
#define TBL    2048                  /* a sine table of the copy's own, filled in open */
#define SCALE  0.115f                 /* one hard note is about a sixth of full scale at its peak */
#define TAU    6.2831853f

enum { K_METAL, K_TONE, K_RING, K_SHIMMER, K_ATTACK, K_CATCH, K_BODY, K_PITCH, K_SPACE, K_LEVEL, K_WOBBLE, K_BUZZ, K_N };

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
  { 10, { 1, 2.42f, 5.3f, 6.31f, 9.83f, 12.6f, 15.1f, 19.4f, 24.2f, 30 },                /* kalimba: the bridge loads the tine */
      { 1, .34f, .30f, .42f, .34f, .22f, .26f, .20f, .16f, .12f },
      { 2.4f, 1.5f, .8f, .75f, .5f, .4f, .32f, .24f, .18f, .13f }, .004f, 5.2f, .22f },
  { 10, { 1, 3.98f, 5.1f, 7.59f, 11.17f, 13.3f, 15.4f, 20.2f, 25.7f, 32 },              /* music box: a very stretched comb */
      { 1, .55f, .12f, .45f, .40f, .14f, .35f, .28f, .22f, .16f },
      { 1.9f, 1.0f, .5f, .55f, .36f, .3f, .25f, .18f, .13f, .1f }, .0022f, 5.8f, .04f },
  { 12, { 1, 1.183f, 1.506f, 2.02f, 2.56f, 2.92f, 3.66f, 4.94f, 6.13f, 7.71f, 9.6f, 12.1f },   /* gong: crowded and inharmonic */
      { .8f, .5f, .5f, .5f, .48f, .45f, .45f, .42f, .42f, .38f, .34f, .30f },
      { 4.2f, 3.4f, 3.0f, 2.6f, 2.2f, 1.9f, 1.6f, 1.3f, 1.05f, .85f, .7f, .55f }, .013f, 4.6f, 0 },
  { 10, { .5f, 1, 1.72f, 2.76f, 5.4f, 7.1f, 8.93f, 13.34f, 18.6f, 24.8f },              /* chime: a hum an octave below */
      { .22f, 1, .14f, .60f, .55f, .18f, .45f, .35f, .25f, .18f },
      { 3.1f, 2.7f, 2.0f, 2.0f, 1.25f, .9f, .75f, .45f, .28f, .18f }, .0012f, 4.9f, 0 },
  { 12, { 1, 1.42f, 1.98f, 2.76f, 3.42f, 4.52f, 5.63f, 6.9f, 8.4f, 10.7f, 13.2f, 16.5f },      /* plate: short and clangy */
      { .7f, .55f, .55f, .55f, .5f, .5f, .5f, .48f, .45f, .42f, .4f, .35f },
      { 1, .85f, .72f, .62f, .55f, .46f, .4f, .34f, .29f, .24f, .2f, .16f }, .007f, 6.1f, .06f },
  { 10, { 1, 2.0f, 3.93f, 5.6f, 7.83f, 10.1f, 12.4f, 16.7f, 21.5f, 27 },                /* toy piano: a stiff little tine */
      { 1, .16f, .65f, .2f, .5f, .2f, .42f, .3f, .22f, .15f },
      { 1.15f, .6f, .6f, .35f, .34f, .24f, .22f, .15f, .1f, .08f }, .003f, 5.5f, .1f },
  { 12, { 1, 1.007f, 2.71f, 2.723f, 5.19f, 5.21f, 8.1f, 8.13f, 11.5f, 11.54f, 15.3f, 19.6f },   /* bowl: pairs of close modes, beating */
      { .75f, .5f, .5f, .4f, .4f, .3f, .3f, .25f, .22f, .18f, .16f, .12f },
      { 5.2f, 4.6f, 3.9f, 3.6f, 2.6f, 2.4f, 1.6f, 1.5f, 1, .95f, .6f, .4f }, .0045f, 3.6f, 0 },
  { 12, { .5f, 1, 1.19f, 1.5f, 2, 2.51f, 2.67f, 3.01f, 4.17f, 5.43f, 6.79f, 8.21f },     /* bell: hum, prime, tierce, quint, nominal */
      { .30f, .8f, .55f, .3f, .75f, .25f, .35f, .45f, .5f, .45f, .4f, .35f },
      { 4.3f, 2.9f, 2.4f, 1.9f, 1.9f, 1.4f, 1.3f, 1.2f, .95f, .75f, .6f, .48f }, .0014f, 5, 0 },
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
  float lean;                        /* press, gliding */
  float rlp, rat, last;                  /* the little rings: their rattle, and the wave a frame ago */
  float tT[MODES];                   /* the tone tilt of each mode, kept for the face's wave */
  float g, e, pw, flash;             /* ghost gain, brightness, how much is sounding, the last strike */
  float click, ctt, ctf, lp;         /* the nail: loudness, decay, softness, low-pass state */
  float body[2], bph[2];             /* the thump of the body */
  float wobph, wob, pan;
  uint32_t rng, age;
} Voice;

#define F_TINES 66                   /* view 66 to 80: how much each drawn tine rings */
#define F_RINGS 81                   /* view 81 to 92: the rings that run over the pool from a strike */
#define F_METAL 93                   /* view 93 to 100: how loud, on the metal chosen */
#define DROPS 8
static const int TK[15] = { 48, 50, 52, 53, 55, 57, 59, 60, 62, 64, 65, 67, 69, 71, 72 };   /* the keys of the drawn tines */
typedef struct { float tine[15], force[DROPS], since[DROPS]; int next; } Face;

typedef struct {                     /* one copy: nothing that changes lives outside it */
  float rate, knob[K_N];
  float tone, ring, shim, width, level, wobd, loud, box, buzz;    /* smoothed knobs */
  float z[2][3][2];                  /* the box or gourd below: three resonances, left and right */
  float tbl[TBL + 1];
  Voice v[VOICES];
  uint32_t age;
  int quiet, newest;
  Face face;                         /* what the drawing shows; the sound never reads it */
} Me;

static float clampf(float x, float lo, float hi) { if (!(x >= lo)) return lo; if (x > hi) return hi; return x; }
static int abs_(int x) { return x < 0 ? -x : x; }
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
      v->flash = v->strike; if (!again) { v->g = 0; v->e = -9; v->lean = 0; v->rat = v->last = 0; }   /* a stolen voice keeps walking where it was */
      m->newest = (int)(v - m->v);
      m->face.force[m->face.next] = v->strike; m->face.since[m->face.next] = 0;    /* a drop in the pool of the face */
      m->face.next = (m->face.next + 1) % DROPS;
      float hz = clampf(440 * exp2f((v->key + clampf(m->knob[K_PITCH], -24, 24) - 69) / 12), 8, 9000);
      if (!again) v->hz = hz;                    /* a new note starts on its pitch; a stolen one walks there */
      float tone = clampf(m->knob[K_TONE], 0, 1);
      float atk = clampf(m->knob[K_ATTACK], 0.2f, 60);
      /* a hard strike is a short one and wakes the high modes; a felt or a thumb only the low ones */
      float reach = 1900 * exp2f(3.4f * (tone - 0.5f) + 4.8f * (v->strike - 0.8f)) * powf(hz / 261.6f, 0.4f) / (1 + 0.022f * atk), all = 0.02f;
      float hit[MODES] = { 0 };
      for (int i = 0; i < ma->n; i++) {
        float f = hz * ma->ratio[i], q = f / 16500, h = f / reach;
        hit[i] = ma->amp[i] / (1 + h * h) / (1 + q * q * q * q);
        all += hit[i] * hit[i];
      }
      float force = exp2f(2.9f * (v->strike - 0.8f)) / sqrtf(all) * powf(1 + 0.45f / (ma->tau[1] * clampf(m->knob[K_RING], 0.05f, 8)), 0.5f);   /* short metal may hit harder */
      for (int i = 0; i < MODES; i++) {
        float A = hit[i] * force;
        v->tgt[i] = clampf(A + (again ? 0.35f * v->amp[i] : 0), 0, 3.5f);   /* energy adds; the phase stays */
        if (!again) { v->amp[i] = 0; v->ph[i] = 0; v->pg[i] = 0.25f * (i & 3); }
      }
      for (int i = ma->n; i < MODES; i++) { v->tgt[i] = 0; v->amp[i] = 0; } /* modes the new metal lacks are never summed */
      v->ctt = 0.0025f + atk * 0.00028f;                       /* the nail: from a pick to a felt */
      v->ctf = clampf(9000 * exp2f(-0.021f * atk) * (0.4f + 1.3f * tone), 700, 15000);
      v->click = exp2f(4 * (v->strike - 0.8f)) * (1 - 0.7f * atk / 60) * (0.35f + 0.9f * tone) * 0.4f;
      v->lp = 0;
      float body = clampf(m->knob[K_BODY], 0, 1) * exp2f(2.9f * (v->strike - 0.8f));
      v->body[0] = body * 0.55f; v->body[1] = body * 0.3f;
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
  float buz0 = m->buzz;
  m->buzz  += (clampf(k[K_BUZZ], 0, 1)     - m->buzz)  * slow;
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

    /* slide leans on where the metal was struck, press opens it; the tone was in the strike and leans a little more */
    float e_t = 0.6f * (m->tone - 0.5f) + 1.05f * v->slide + 0.45f * v->press;
    float e0 = v->e > -4 ? v->e : e_t;
    v->e = e0 + (e_t - e0) * slow;
    float pr0 = v->lean;                           /* press swells what still rings, and holds it longer */
    v->lean = pr0 + (v->press - pr0) * slow;
    float sw0 = exp2f(0.75f * pr0), sw1 = exp2f(0.75f * v->lean);
    float g_t = clampf(m->shim * 0.25f + v->press * (0.12f + 0.5f * m->shim), 0, 0.4f);   /* press blooms the ghost */
    float g0 = v->g;
    v->g = g0 + (g_t - g0) * slow;
    float sp = ma->spread * (0.45f + 1.1f * m->shim);           /* more shimmer, faster beat */

    float tau0 = clampf(powf(261.6f / v->hz, 0.55f), 0.45f, 2.2f) * m->ring * (1 + 1.2f * v->lean);    /* low notes ring longer */
    float inc0[MODES], dinc[MODES], mi[MODES], T0[MODES], T1[MODES];
    for (int i = 0; i < ma->n; i++) {
      float f0 = hz0 * ma->ratio[i], f1 = v->hz * ma->ratio[i];
      inc0[i] = f0 / m->rate;
      dinc[i] = (f1 - f0) / m->rate;               /* the glide, spread over the step */
      mi[i] = expf(-1 / (ma->tau[i] * tau0 * m->rate)) * rel;
      float q0 = f0 / 16500, q1 = f1 / 16500;      /* what would fold on high notes is quieted instead */
      float up = log2f(ma->ratio[i]);
      T0[i] = clampf(exp2f(e0 * up) * sw0, 0.02f, 6) / (1 + q0 * q0 * q0 * q0);
      T1[i] = clampf(exp2f(v->e * up) * sw1, 0.02f, 6) / (1 + q1 * q1 * q1 * q1);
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

    /* the modes lie left and right by turns, the ground mode in the middle; each ghost sits across from its mode */
    float bz0 = buz0, bz1 = m->buzz, rt = 1 - expf(-TAU * 5200 / m->rate), rf = expf(-1 / (0.004f * m->rate)) * rel;
    float w0 = 0.62f * wid0, w1_ = 0.62f * m->width;
    for (int f = 0; f < AGM_STEP; f++) {
      float t = (f + 1) * (1.0f / AGM_STEP), s = 0, d = 0, buzz = bz0 + (bz1 - bz0) * t, gl = g0 + (v->g - g0) * t;
      for (int i = 0; i < ma->n; i++) {
        float a = v->amp[i];
        if (a < 2e-5f && v->tgt[i] < 2e-5f) { v->amp[i] = v->tgt[i] = 0; continue; }   /* or ten such leftovers keep the voice, and QUIET, going for good */
        float w = tsin(m, v->ph[i]), x = w, c = (T0[i] + (T1[i] - T0[i]) * t) * a;
        if (gl > 0.004f) { float y = gl * tsin(m, v->pg[i]); w += y; x -= y; }
        s += c * w;
        if (i == 0) d += c * (w - x) * 0.5f;
        else if (i & 1) d += c * x;
        else d -= c * x;
        float dc = inc0[i] + dinc[i] * t;
        v->ph[i] = w1(v->ph[i] + dc);
        v->pg[i] = w1(v->pg[i] + dc * (1 + sp));
        v->tgt[i] *= mi[i];
        float am = a * mi[i];
        v->amp[i] = am + (v->tgt[i] - am) * wf;
      }
      if (v->click > 1e-5f || (buzz > 0.001f && v->pw > 1e-3f)) {
        v->rng = v->rng * 1664525u + 1013904223u;
        float nz = (float)(int32_t)(v->rng >> 8) * (1.0f / 8388608.0f) - 1;
        if (v->click > 1e-5f) {                    /* the nail, or the felt */
          v->lp += (nz - v->lp) * cta;
          s += v->click * v->lp * 2;
          v->click *= ctm;
        }
        /* the little rings round the tine: each swing past the middle throws them, and they rattle for a few ms */
        float swing = clampf(s, 0, 1.5f), hop = swing > v->last ? swing - v->last : 0;
        v->last = swing;
        v->rat = v->rat * rf + hop * 0.5f;
        v->rlp += ((nz * v->rat + 0.4f * hop) - v->rlp) * rt;
        s += buzz * 1.1f * v->rlp;
      } else { v->rat = v->rlp = 0; v->last = 1.5f; }    /* at rest, or the strike would wait there until someone turns Rings up */
      if (v->body[0] > 1e-5f || v->body[1] > 1e-5f) {    /* the thump of the body */
        s += tsin(m, v->bph[0]) * v->body[0] + tsin(m, v->bph[1]) * v->body[1];
        v->bph[0] = w1(v->bph[0] + binc0);
        v->bph[1] = w1(v->bph[1] + binc1);
        v->body[0] *= bm; v->body[1] *= bm2;
      }
      if (v->wob > 0.004f) {                       /* a stirred gong */
        float y = 1 - v->wob * 0.45f * (1 - tsin(m, w1(v->wobph + 0.25f)));
        s *= y; d *= y;
        v->wobph = w1(v->wobph + winc);
      }
      float out = SCALE * (lev0 + (m->level - lev0) * t), pp = v->pan * 0.35f * (wid0 + (m->width - wid0) * t);
      s *= out;
      d = d * out * (w0 + (w1_ - w0) * t) + s * pp;
      l[f] += s - d;
      r[f] += s + d;
    }

    float pw = v->click * 2 + v->body[0] + v->body[1];
    for (int i = 0; i < ma->n; i++) pw += v->amp[i] * T1[i];
    v->pw = pw * (1 + v->g);
    power += v->pw;
    if (!v->held && v->pw < 2e-4f) { v->sounding = 0; v->pw = 0; v->flash = 0; }
  }
  /* the body answers: three wide resonances of a box or a gourd, then a soft edge that keeps a chord clean */
  static const float at[3] = { 190, 420, 1050 }, wide[3] = { 0.5f, 0.42f, 0.5f }, much[3] = { 0.8f, 0.9f, 0.5f };
  float fr[3], hush = expf(-1 / (0.0012f * m->rate));
  for (int q = 0; q < 3; q++) fr[q] = 2 * sinf(0.5f * TAU * at[q] / m->rate);
  float b0 = m->box, b1 = m->box += (clampf(k[K_BODY], 0, 1) - m->box) * slow;
  for (int c = 0; c < 2; c++) {
    float *o = c ? r : l;
    for (int i = 0; i < AGM_STEP; i++) {
      float x = o[i], y = 0;
      for (int q = 0; q < 3; q++) {
        float fq = fr[q], *z = m->z[c][q];
        if (m->quiet) { z[0] *= hush; z[1] *= hush; }
        z[0] += fq * z[1];
        z[1] += fq * (x - z[0] - wide[q] * z[1]);
        y += much[q] * wide[q] * z[1];
      }
      x += (b0 + (b1 - b0) * (i + 1) * (1.0f / AGM_STEP)) * y;
      o[i] = x / sqrtf(1 + x * x);
    }
  }
  m->loud += (clampf(power * 0.25f, 0, 1) - m->loud) * walk(0.06f, m->rate, AGM_STEP);
}

static int tine_of(int key) {        /* the drawn tine nearest to a key; keys above and below come back by octaves */
  int best = 0;
  while (key > 73) key -= 12;
  while (key < 47) key += 12;
  for (int i = 1; i < 15; i++) if (abs_(TK[i] - key) < abs_(TK[best] - key)) best = i;
  return best;
}

static void face_draw(Me *m, int frames, float *view) {
  Face *f = &m->face;
  float t = (float)frames / m->rate, now[15] = { 0 }, slow = 1 - expf(-t / 0.05f);
  for (int n = 0; n < VOICES; n++) if (m->v[n].sounding) {
    int i = tine_of(m->v[n].key);
    float p = m->v[n].pw * 0.45f;
    p = p / sqrtf(1 + p * p);
    if (p > now[i]) now[i] = p;
  }
  for (int i = 0; i < 15; i++) {
    f->tine[i] += (now[i] > f->tine[i] ? 1 : slow) * (now[i] - f->tine[i]);
    view[F_TINES + i] = f->tine[i];
  }
  for (int i = 0; i < DROPS; i++) if (f->force[i] > 0) {
    f->since[i] += t;
    if (f->since[i] > 3) { f->force[i] = 0; continue; }
    for (int j = 0; j < 12; j++) {               /* seven rings in a second, fading as they go */
      float d = ((float)j + 0.8f - 7 * f->since[i]) * (1 / 1.1f);
      view[F_RINGS + j] += f->force[i] * expf(-d * d - 0.9f * f->since[i]);
    }
  }
  for (int j = 0; j < 12; j++) view[F_RINGS + j] = clampf(view[F_RINGS + j], 0, 1);
  view[F_METAL + (int)clampf(m->knob[K_METAL], 0, 7)] = clampf(m->loud, 0, 1);
}

static void render(void *me, const agm_io *io) {
  Me *m = me;
  for (int f = 0; f < io->frames; f += AGM_STEP) step(m, io->out[0] + f, io->out[1] + f);
  io->control[0] = m->loud;                        /* how much is sounding */
  if (io->light) {                                 /* the pad shows its own notes ringing */
    for (int i = 0; i < AGM_SQUARES; i++) {
      float b = 0;
      for (int n = 0; n < VOICES; n++) if (m->v[n].sounding && m->v[n].key == SQ[i]) {
        float p = m->v[n].pw * 0.28f;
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
      io->view[i] = 0.5f + 0.5f * clampf(y * 0.3f, -0.98f, 0.98f);
    }
    io->view[64] = m->loud;
    io->view[65] = clampf(v->flash, 0, 1);
    for (int i = 66; i < AGM_VIEW; i++) io->view[i] = 0;
    face_draw(m, io->frames, io->view);
  }
  for (int i = 0; i < VOICES; i++) if (m->v[i].sounding) return;
  m->quiet = 0;                                    /* all silent: ready for the next note */
}

AGM_EXPORT(atelier_syn_tine) = { sizeof(agm_module), AGM_ABI, "atelier.syn.tine", size, open, 0, say, render, 0, 0, 0 };
