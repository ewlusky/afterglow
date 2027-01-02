/* Weft - two sounds lie across each other like the threads of a cloth, and a finger is where they cross. Sideways it goes through
 * the first, up and down through the second; where it stops, that moment goes on. The threads are made here, when a copy opens.
 * SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky). */
#include <math.h>
#include <string.h>
#include "agm.h"

#define VOICES  20                      /* 16 can be held; the rest ring out */
#define LEAVING 16                      /* places for voices a new note has taken over: they fade out there */
#define GRAINS  8                       /* pieces of one thread in one note, at most */
#define THREADS 8
#define CYCLE   184                     /* a thread's own note: so many samples at 24 kHz, 130.43 Hz */
#define CYCLES  480
#define LONG    (CYCLE * CYCLES)        /* 3.7 seconds */
#define LEVELS  4                       /* the same thread at 24, 12, 6 and 3 kHz, for high notes */
#define ROOM    (LONG + LONG / 2 + LONG / 4 + LONG / 8 + 8 * LEVELS)
#define HARMS   56
#define TAU     6.2831853f
#define GAIN    0.054f                  /* one hard note at Level 0.8 */

enum { K_ACROSS, K_UP, K_BLEND, K_HOLD, K_FIRST, K_SECOND, K_TONE, K_SCATTER, K_GRAIN, K_WEAVE, K_DRIFT, K_REACH,
       K_TUNE1, K_TUNE2, K_ATTACK, K_RELEASE, K_WIDTH, K_LEVEL, K_N };         /* the rows of module.json, in order */
enum { CHOIR, BOWED, GLASS, PIPES, BELLS, STORM, VOLTAGE, RAIN };

typedef struct { float now, step; } Ramp;       /* walks evenly through one step */
typedef struct { const float *x; float at, end, t, dt, l, r, scale, bent; } Grain;      /* x 0: an empty place. at: where it reads, t: 0 to 1 through its window */
typedef struct {
  int id, held, on, leaving, fresh, quickly;
  uint32_t age, rng;
  float key, strike, bend, press, slide, lift, bend_w, press_w, slide_w;
  float env, phase[2], next[2], wander[2], wander_to[2], power, hz;
  Ramp a1, a2, a3, gain;
  float z1[2], z2[2];
  Grain g[2][GRAINS];
} Voice;
typedef struct {                        /* one copy. Nothing that changes lives outside it */
  float rate, tempo, beat, knob[K_N], now[K_N], was[K_N];
  Voice v[VOICES + LEAVING];
  uint32_t age;
  int started;
  float over, loud, cross[2], glint[2][48], shape[THREADS][48];
  float thread[THREADS][ROOM];
} Me;

static float clampf(float x, float lo, float hi) { return x > lo ? (x < hi ? x : hi) : lo; }
static float walkf(float sec, float rate) { return 1 - expf(-(float)AGM_STEP / (sec * rate)); }       /* most of the way in `sec` seconds */
static void go(Ramp *r, float to, int at_once) { if (at_once) r->now = to; r->step = (to - r->now) * (1.0f / AGM_STEP); }
static uint32_t dice(uint32_t *r) { *r ^= *r << 13; *r ^= *r >> 17; *r ^= *r << 5; return *r; }        /* chance, seeded, never from outside */
static float noise(uint32_t *r) { return (float)(int32_t)dice(r) * (1.0f / 2147483648.0f); }
static float bump(float x, float at, float wide) { const float d = (x - at) / wide; return expf(-d * d); }
static float smooth(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }

/* ---- the threads ---- */
/* How strong the h-th partial is at the place x (0 to 1) of a thread that is made of partials */
static float partial(int which, int h, float x) {
  static const float VOW[7][3] = { { 730, 1090, 2440 }, { 570, 840, 2410 }, { 450, 800, 2380 }, { 300, 870, 2240 }, { 270, 2290, 3010 }, { 530, 1840, 2480 }, { 730, 1090, 2440 } };   /* ah aw oh oo ee eh ah (Peterson and Barney, 1952) */
  const float hz = 130.43f * (float)h, n = (float)h;
  switch (which) {
    case CHOIR: {
      const float p = x * 5.999f; const int i = (int)p; const float t = smooth(p - (float)i); float a = 0.02f;
      for (int q = 0; q < 3; q++) { const float f = VOW[i][q] + (VOW[i + 1][q] - VOW[i][q]) * t; a += bump(hz, f, 90 + 0.09f * f) * (q == 0 ? 1 : q == 1 ? 0.6f : 0.35f); }
      return a / sqrtf(n) * (h == 1 ? 1.6f : 1);
    }
    case BOWED: {       /* the bow goes from over the fingerboard to the bridge, and the body answers */
      const float bow = 0.34f - 0.30f * smooth(x), s = sinf(3.14159265f * n * bow);
      return fabsf(s) / (n * bow * 3.14159265f) * (1 + 1.5f * bump(hz, 480, 130) + 1.2f * bump(hz, 1150, 260)) * (0.4f + 0.6f * x + 0.5f * bump(x, 0.5f, 0.15f));
    }
    case GLASS: {       /* rubbed glasses: a few partials, each swelling in its own time */
      static const int ON[] = { 1, 2, 3, 5, 8, 13, 21 };
      for (int i = 0; i < 7; i++) if (ON[i] == h) { const float s = 0.5f + 0.5f * sinf(TAU * (x * (1.0f + 0.7f * (float)i) + 0.31f * (float)i)); return (i ? 0.75f : 1) * (0.06f + s * s) / (1 + 0.3f * (float)i); }
      return 0;
    }
    case PIPES: {       /* stops are pulled one by one, and some pushed in again */
      static const unsigned char STOP[6][8] = { { 1, 0 }, { 1, 2, 0 }, { 1, 2, 3, 6, 0 }, { 2, 4, 8, 0 }, { 1, 3, 5, 7, 9, 11, 0 }, { 1, 2, 4, 6, 8, 12, 16, 0 } };
      const float p = x * 5.999f; const int i = (int)p; const float t = smooth(((p - (float)i) - 0.7f) / 0.3f); float a = 0, b = 0;
      for (int q = 0; q < 8 && STOP[i][q]; q++) for (int o = 1; o <= 3; o++) if (STOP[i][q] * o == h) a += o == 1 ? 1 : 0.25f / (float)o;
      if (i < 5) { for (int q = 0; q < 8 && STOP[i + 1][q]; q++) for (int o = 1; o <= 3; o++) if (STOP[i + 1][q] * o == h) b += o == 1 ? 1 : 0.25f / (float)o; } else b = a;
      return (a + (b - a) * t) / powf(n, 0.35f);
    }
    case VOLTAGE: {     /* a pulse that gets thin, then a second one that is torn along */
      const float w = 0.5f - 0.44f * smooth(x * 1.8f), tear = 1 + 9 * smooth(x * 2 - 0.9f);
      return fabsf(sinf(3.14159265f * n * w)) / n * 1.4f + smooth(x * 2 - 0.8f) * 0.9f * bump(n, tear, 1.6f + 0.1f * n);
    }
    default: return 0;
  }
}
static void weave_partials(float *x, int which, uint32_t seed) {       /* a cycle every eighth, and the way from each to the next */
  enum { EVERY = 8, FRAMES = CYCLES / EVERY };
  float sine[CYCLE], ph[HARMS + 1], a[CYCLE], b[CYCLE]; uint32_t r = seed;
  for (int i = 0; i < CYCLE; i++) sine[i] = sinf(TAU * (float)i / CYCLE);
  for (int h = 1; h <= HARMS; h++) ph[h] = (0.5f + 0.5f * noise(&r)) * CYCLE;
  const float life = which == GLASS ? 5 : which == CHOIR ? 16 : which == VOLTAGE ? 3 : 9;       /* how far a partial's phase strays: it is never quite still */
  for (int f = 0; f <= FRAMES; f++) {
    memcpy(a, b, sizeof a); memset(b, 0, sizeof b);
    for (int h = 1; h <= HARMS; h++) {
      const float s = partial(which, h, (float)f / FRAMES);
      ph[h] += life * noise(&r) * (h == 1 ? 0.4f : 1); ph[h] -= CYCLE * floorf(ph[h] / CYCLE);
      if (s < 1e-4f) continue;
      int p = (int)ph[h]; if (p >= CYCLE) p = 0;
      for (int i = 0; i < CYCLE; i++) { b[i] += s * sine[p]; p += h; if (p >= CYCLE) p -= CYCLE; }
    }
    if (!f) continue;
    float *o = x + (f - 1) * EVERY * CYCLE;
    for (int c = 0, n = 0; c < EVERY; c++) for (int i = 0; i < CYCLE; i++, n++) { const float t = (float)n * (1.0f / (EVERY * CYCLE)); o[n] = a[i] + (b[i] - a[i]) * t; }
  }
}
static void strike_bell(float *x, int from, float hz, float amp, float ring, const float *part, const float *loud, int n) {
  for (int q = 0; q < n; q++) {
    const float f = hz * part[q]; if (f > 9500) break;
    const float d = 1 / (ring * 24000 / (1 + 0.55f * (float)q)), w = TAU * f / 24000, c = 2 * expf(-8 * d) * cosf(8 * w), e = -expf(-16 * d); float y1[8], y2[8];
    for (int k = 0; k < 8; k++) { y2[k] = amp * loud[q] * expf(-d * (float)k) * sinf(w * (float)(k + 1)); y1[k] = amp * loud[q] * expf(-d * (float)(k + 8)) * sinf(w * (float)(k + 9)); }
    for (int k = 0; k < 8 && from + k < LONG; k++) x[from + k] += y2[k];
    for (int i = from + 8; i + 8 <= LONG; i += 8) {       /* eight at a time, each from the ones eight and sixteen before it: a copy opens in a blink */
      float *o = x + i, top = 0;
      for (int k = 0; k < 8; k++) { const float y = c * y1[k] + e * y2[k]; o[k] += y1[k]; y2[k] = y1[k]; y1[k] = y; }
      if (((i - from) & 255) == 8) { for (int k = 0; k < 8; k++) top += fabsf(y1[k]); if (top < 2e-3f) break; }
    }
  }
}
static void make_thread(Me *m, int which) {
  float *x = m->thread[which]; uint32_t r = 0x6C8E9CF5u * (uint32_t)(which + 1);
  if (which == BELLS) {                 /* nine bells, low to high and back, each rung into the last one's ringing. Their hum is the note */
    static const float P[] = { 0.5f, 1, 1.183f, 1.506f, 2, 2.514f, 2.662f, 3.011f, 4.166f, 5.433f }, A[] = { 0.55f, 0.6f, 0.5f, 0.3f, 0.6f, 0.22f, 0.2f, 0.16f, 0.14f, 0.08f };
    static const float N[] = { 2, 1, 3, 4, 2, 6, 4, 3, 2 };
    for (int i = 0; i < 9; i++) strike_bell(x, i * LONG / 9, 130.43f * N[i], 1, 0.9f, P, A, 10);
  } else if (which == RAIN) {           /* drops on strings: single partials of the note, thicker and thicker, then thinner */
    static const float P[] = { 1, 2 }, A[] = { 1, 0.25f };
    for (int i = 0; i < 150; i++) { const float u = ((float)i + 0.5f * noise(&r) + 0.5f) / 150, n = 1 + floorf((0.5f + 0.5f * noise(&r)) * (4 + 20 * smooth(u * 1.5f))); strike_bell(x, (int)(u * (LONG - 2)), 130.43f * n, 0.9f / powf(n, 0.4f), 0.10f + 0.25f * (1 - u), P, A, 2); }
    strike_bell(x, 0, 130.43f, 0.5f, 6, P, A, 2);
  } else if (which == STORM) {          /* wind that whistles on the note, and lets go of it */
    float s1 = 0, s2 = 0, t1 = 0, t2 = 0, low = 0;
    for (int i = 0; i < LONG; i += 32) {
      const float u = (float)i / LONG, f = 130.43f * (1 + 5 * (0.5f - 0.5f * cosf(TAU * u * 1.5f)) + 0.6f * sinf(TAU * u * 7)), g = tanf(3.14159265f * f / 24000), k = 0.10f + 0.5f * smooth(u * 2 - 0.9f), a = 1 / (1 + g * (g + k));
      const float g2 = tanf(3.14159265f * 260.9f / 24000), a2 = 1 / (1 + g2 * (g2 + 0.012f)), gust = 0.5f + 0.5f * sinf(TAU * u * 4 + 2 * sinf(TAU * u * 3));
      for (int j = i; j < i + 32 && j < LONG; j++) {
        const float n = noise(&r); low += 0.06f * (n - low);
        float v1 = a * (s1 + g * (n - s2)), v2 = s2 + g * v1; s1 = 2 * v1 - s1; s2 = 2 * v2 - s2;
        float w1 = a2 * (t1 + g2 * (n - t2)), w2 = t2 + g2 * w1; t1 = 2 * w1 - t1; t2 = 2 * w2 - t2;
        x[j] = v1 * k * 1.6f + (0.5f + 0.5f * gust) * 0.16f * w1 + 0.5f * low * (1 - gust);
      }
    }
  } else weave_partials(x, which, r);
  /* about as loud everywhere, and the same for every thread */
  enum { PART = LONG / 48 }; float lvl[49], sum = 0;
  for (int i = 0; i < 48; i++) { float e = 1e-9f; for (int j = 0; j < PART; j++) e += x[i * PART + j] * x[i * PART + j]; lvl[i] = sqrtf(e / PART); sum += lvl[i] / 48; }
  for (int i = 0; i < 48; i++) { float d = 0; for (int j = 1; j < PART; j++) d += fabsf(x[i * PART + j] - x[i * PART + j - 1]); m->shape[which][i] = clampf(d / PART / lvl[i] * 1.1f, 0.05f, 1); }       /* its brightness, for the face */
  for (int i = 0; i < 48; i++) lvl[i] = 0.25f / (powf(lvl[i], 0.85f) * powf(sum, 0.15f) + 1e-6f);
  for (int i = 0; i < LONG; i++) { const float p = clampf((float)i / PART - 0.5f, 0, 47); const int q = (int)p, n = q < 47 ? q + 1 : 47; x[i] *= lvl[q] + (lvl[n] - lvl[q]) * (p - (float)q); }
  /* and for high notes the same without what would be too high: each half as long */
  const float *from = x; int n = LONG;
  for (int l = 1; l < LEVELS; l++) {
    float *to = (float *)(from + n + 8);
    for (int i = 0; i < n / 2; i++) {
      static const float H[6] = { 0.5f, 0.3107f, -0.0865f, 0.0335f, -0.0109f, 0.0026f }; float y = H[0] * from[2 * i];
      for (int q = 1; q < 6; q++) { const int d = 2 * q - 1, a = 2 * i - d, b = 2 * i + d; y += H[q] * ((a >= 0 ? from[a] : 0) + (b < n ? from[b] : 0)); }
      to[i] = y;
    }
    from = to; n /= 2;
  }
}
static const float *level_of(const Me *m, int which, int l) { const float *x = m->thread[which]; for (int n = LONG; l > 0; l--, n /= 2) x += n + 8; return x; }

static size_t size(float rate, const agm_files *f) { (void)rate; (void)f; return sizeof(Me); }
static int open(void *me, float rate, const agm_files *f) { Me *m = me; (void)f; m->rate = rate; m->tempo = 120; for (int i = 0; i < THREADS; i++) make_thread(m, i); return 1; }

/* ---- who plays ---- */
static Voice *find(Me *m, int id) { for (int i = 0; i < VOICES; i++) if (m->v[i].held && m->v[i].id == id) return &m->v[i]; return 0; }
static Voice *take(Me *m) {             /* a free voice, or the quietest of those let go. At most 16 are held, so there is one */
  Voice *best = 0;
  for (int i = 0; i < VOICES; i++) { Voice *v = &m->v[i]; if (!v->on) return v; if (!v->held && (!best || v->env < best->env)) best = v; }
  return best;
}
static void say(void *me, const agm_event *e) {
  Me *m = me; Voice *v;
  switch (e->what) {
    case AGM_NOTE_ON:
      if (!(v = take(m))) break;
      if (v->on && !v->fresh) {
        Voice *w = &m->v[VOICES];
        for (int i = VOICES; i < VOICES + LEAVING; i++) if (m->v[i].env * (float)m->v[i].on < w->env * (float)w->on) w = &m->v[i];
        *w = *v; w->held = 0; if (!w->leaving) w->leaving = 1;
      }
      memset(v, 0, sizeof *v);
      v->id = e->id; v->held = v->on = v->fresh = 1; v->key = (float)e->index; v->strike = clampf(e->v, 0, 1); v->lift = 0.5f; v->age = ++m->age;
      v->rng = 0x9E3779B9u ^ (m->age * 2654435761u); if (!v->rng) v->rng = 1;
      v->wander_to[0] = noise(&v->rng); v->wander_to[1] = noise(&v->rng);
      break;
    case AGM_NOTE_OFF: if ((v = find(m, e->id))) { v->held = 0; v->lift = clampf(e->v, 0, 1); } break;
    case AGM_BEND:     if ((v = find(m, e->id)) && fabsf(e->v) < 1000) v->bend = e->v; break;
    case AGM_PRESS:    if ((v = find(m, e->id))) v->press = clampf(e->v, 0, 1); break;
    case AGM_SLIDE:    if ((v = find(m, e->id))) v->slide = clampf(e->v, -1, 1); break;
    case AGM_KNOB:     if (e->index >= 0 && e->index < K_N && fabsf(e->v) < 1e6f) m->knob[e->index] = e->v; break;
    case AGM_TEMPO:    m->tempo = clampf(e->v, 20, 400); break;
    case AGM_BEAT:     m->beat = fabsf(e->v) < 1e6f ? e->v - floorf(e->v) : 0; break;        /* only the place in the beat counts */
    case AGM_QUIET:    for (int i = 0; i < VOICES + LEAVING; i++) { m->v[i].held = 0; m->v[i].leaving = 2; } break;
    default: break;
  }
}

/* ---- a note ---- */
static float place(const Me *m, const Voice *v, int side) {        /* where this note is on a thread */
  const float *k = m->now;
  return clampf(k[side ? K_UP : K_ACROSS] + (side ? 0.5f * v->slide_w * k[K_REACH] : 0) + 0.30f * k[K_DRIFT] * k[K_DRIFT] * v->wander[side], 0, 1);
}
/* One more piece of a thread. It starts on a whole cycle beside the note's own, so pieces of a thread that is made of partials lie exactly on each other */
static void cut(Me *m, Voice *v, int side, float sec, float late) {
  Grain *g = 0; for (int i = 0; i < GRAINS && !g; i++) if (!v->g[side][i].x) g = &v->g[side][i];
  if (!g) return;
  const float *k = m->now, scatter = k[K_SCATTER]; const int which = (int)clampf(k[side ? K_SECOND : K_FIRST] + 0.5f, 0, THREADS - 1);
  g->bent = exp2f((k[side ? K_TUNE2 : K_TUNE1] + 0.35f * scatter * scatter * noise(&v->rng)) * (1.0f / 12));
  const float rate = v->hz * g->bent * CYCLE / m->rate;        /* how many of the thread's samples go by in one of ours */
  int l = 0; for (float r = rate; r > 1.15f && l < LEVELS - 1; r *= 0.5f) l++;
  g->scale = 1 / (float)(1 << l);
  const float need = rate * sec * m->rate * 1.5f + 2 * CYCLE, free_ = LONG - need;
  float from = place(m, v, side) * (free_ > 0 ? free_ : 0) + 0.10f * scatter * noise(&v->rng) * LONG;
  from = floorf(clampf(from, 0, free_ > CYCLE ? free_ : 0) / CYCLE) + 1;
  const float at0 = from * CYCLE * g->scale, turn = (at0 - floorf(at0)) + v->phase[side] * CYCLE * g->scale;     /* `at` counts from x, and x moves along: a big number would be too coarse for a low note */
  g->x = level_of(m, which, l) + (int)at0; g->at = turn; g->end = (float)((LONG >> l) - 3 - (int)at0);
  g->dt = 1 / (sec * m->rate); g->t = late * g->dt;
  const float pan = 0.85f * k[K_WIDTH] * noise(&v->rng); g->l = sqrtf(0.5f * (1 - pan)); g->r = sqrtf(0.5f * (1 + pan));
  const int at = (int)clampf(from * CYCLE / LONG * 48, 0, 47); m->glint[side][at] = clampf(m->glint[side][at] + 0.5f * v->env, 0, 1);
}

static void aim(Me *m, Voice *v) {      /* once per 32 frames */
  const float *k = m->now, rate = m->rate, quick = v->fresh ? 1 : walkf(0.008f, rate); const int fresh = v->fresh;
  v->bend_w += (v->bend - v->bend_w) * quick; v->press_w += (v->press - v->press_w) * quick; v->slide_w += (v->slide - v->slide_w) * quick;
  if (fresh) { v->power = 0.10f; v->quickly = (int)(0.10f * rate / AGM_STEP); }
  for (int s = 0; s < 2; s++) { if (noise(&v->rng) > 1 - 2 * AGM_STEP / (0.9f * rate)) v->wander_to[s] = noise(&v->rng); v->wander[s] += (v->wander_to[s] - v->wander[s]) * walkf(0.8f, rate); }
  v->hz = clampf(440 * exp2f((v->key + v->bend_w - 69) * (1.0f / 12)), 8, 0.23f * rate);
  const float oct = 6.3f * k[K_TONE] + 4.3f * (v->strike - 0.75f) + 2.0f * v->press_w;
  const float g = tanf(3.14159265f * clampf(170 * exp2f(oct) * powf(v->hz * (1.0f / 261.6f), 0.5f), 60, 0.42f * rate) / rate), a1 = 1 / (1 + g * (g + 1.1f));
  go(&v->a1, a1, fresh); go(&v->a2, g * a1, fresh); go(&v->a3, g * g * a1, fresh);
  const float amp = 0.17f + 0.83f * powf(v->strike, 1.4f);
  go(&v->gain, GAIN * (0.06f + 1.18f * k[K_LEVEL]) * amp * exp2f(0.75f * v->press_w) * powf(261.6f / clampf(v->hz, 60, 2000), 0.25f), fresh);
}
typedef struct { float a, b; } Two;
static Two share(const float *k, float over) {       /* how much of each thread: Blend, and Weave takes them over and under each other */
  const float x = clampf(k[K_BLEND] + 0.5f * k[K_WEAVE] * over, 0, 1) * 1.5707963f;
  return (Two){ cosf(x), sinf(x) };
}
static void sing(Me *m, Voice *v, float *l, float *r, Two was, Two is) {
  const float *k = m->now, rate = m->rate, hold = k[K_HOLD];
  float sec = v->leaving ? (v->leaving > 1 ? 0.0009f : 0.012f) : v->held ? k[K_ATTACK] * (1.3f - 0.6f * v->strike) : k[K_RELEASE] * (1.4f - 0.8f * v->lift);
  if (!v->held && !v->leaving && v->env < 0.004f) sec = 0.02f;
  const float goal = v->held ? 1 : 0, rate_env = 1 - expf(-1 / (clampf(sec, 0.0009f, 8) * 0.4f * rate)), down = 1 - expf(-1 / ((v->quickly > 0 ? 0.03f : 0.20f) * rate)), up = 1 - expf(-1 / ((v->quickly > 0 ? 0.004f : 0.02f) * rate));
  if (v->quickly > 0) v->quickly--;
  float buf[2][AGM_STEP] = { { 0 } };
  const float over = 1.15f + 2.6f * hold * hold + 1.6f * hold;       /* how many pieces lie on each other */
  for (int s = 0; s < 2; s++) {
    const float a = s ? was.b : was.a, b = s ? is.b : is.a, d = (b - a) * (1.0f / AGM_STEP);
    const float most = LONG / (1.7f * v->hz * CYCLE * exp2f(k[s ? K_TUNE2 : K_TUNE1] * (1.0f / 12))), want = k[K_GRAIN] * 0.001f, length = want < most ? want : most;        /* a high note runs through a thread fast: its pieces are shorter */
    for (v->next[s] -= AGM_STEP; v->next[s] <= 0;) {         /* the next one is due in this step */
      const float gap = length * rate / over * (1 + 0.6f * k[K_SCATTER] * (1 - 0.5f * hold) * noise(&v->rng));
      if (v->leaving < 2) { cut(m, v, s, length, 0); if (v->fresh) for (int q = 1; q < (int)over; q++) cut(m, v, s, length, (float)q * length * rate / over); }     /* a note starts with its cloth whole */
      v->next[s] += gap > 48 ? gap : 48;
    }
    const float pitch = v->hz * CYCLE / rate;
    for (int i = 0; i < GRAINS; i++) {
      Grain *g = &v->g[s][i]; if (!g->x) continue;
      const float inc = pitch * g->bent * g->scale; float at = g->at, t = g->t;
      if (a <= 1e-4f && b <= 1e-4f) { g->at += AGM_STEP * inc; g->t += AGM_STEP * g->dt; if (g->t >= 1 || g->at >= g->end) g->x = 0; continue; }
      int todo = AGM_STEP; const float room = (g->end - at) / inc; float left = (1 - t) / g->dt;
      if (room < left && room > 1) { g->dt = (1 - t) / room; left = room; }         /* bent up on the way, it would run out of thread: it fades sooner */
      if (left < AGM_STEP) todo = (int)left;
      if (room < (float)todo) todo = room > 0 ? (int)room : 0;
      for (int n = 0; n < todo; n++) {
        const int p = (int)at; const float f = at - (float)p, *x = g->x + p;
        const float c1 = 0.5f * (x[1] - x[-1]), c2 = x[-1] - 2.5f * x[0] + 2 * x[1] - 0.5f * x[2], c3 = 0.5f * (x[2] - x[-1]) + 1.5f * (x[0] - x[1]);
        const float w = 4 * t * (1 - t), y = (((c3 * f + c2) * f + c1) * f + x[0]) * w * w * (a + d * (float)(n + 1));
        buf[0][n] += y * g->l; buf[1][n] += y * g->r; at += inc; t += g->dt;
      }
      const int whole = (int)at; g->x += whole; g->at = at - (float)whole; g->end -= (float)whole; g->t = t; if (todo < AGM_STEP) g->x = 0;
    }
  }
  for (int s = 0; s < 2; s++) { v->phase[s] += AGM_STEP * v->hz / rate * exp2f(k[s ? K_TUNE2 : K_TUNE1] * (1.0f / 12)); v->phase[s] -= floorf(v->phase[s]); }      /* each thread's own cycle */
  for (int i = 0; i < AGM_STEP; i++) {
    float lvl = 0, x[2];
    v->a1.now += v->a1.step; v->a2.now += v->a2.step; v->a3.now += v->a3.step; v->gain.now += v->gain.step; v->env += rate_env * (goal - v->env);
    for (int e = 0; e < 2; e++) {
      const float v3 = buf[e][i] - v->z2[e], v1 = v->a1.now * v->z1[e] + v->a2.now * v3, v2 = v->z2[e] + v->a2.now * v->z1[e] + v->a3.now * v3;
      v->z1[e] = 2 * v1 - v->z1[e]; v->z2[e] = 2 * v2 - v->z2[e]; x[e] = v2; lvl += v2 * v2;
    }
    v->power += (lvl > v->power ? up : down) * (lvl - v->power);      /* quick to hear a piece come, slow to forget it: gaps stay gaps */
    const float u = 1.42f * v->gain.now * v->env / sqrtf(v->power + 1e-4f);
    l[i] += x[0] * u; r[i] += x[1] * u;
  }
  if (!v->held && v->env < 1e-4f) memset(v, 0, sizeof *v);
}

static void step(Me *m, float *l, float *r) {        /* AGM_STEP frames */
  const float w = walkf(0.012f, m->rate);
  if (!m->started) { memcpy(m->now, m->knob, sizeof m->now); m->started = 1; }
  memcpy(m->was, m->now, sizeof m->was);
  for (int i = 0; i < K_N; i++) { const float d = m->knob[i] - m->now[i]; if (i == K_FIRST || i == K_SECOND || fabsf(d) < 1e-5f) m->now[i] = m->knob[i]; else m->now[i] += d * w; }
  const float o0 = m->over;
  m->beat += AGM_STEP / m->rate * m->tempo / 60; m->beat -= floorf(m->beat);
  m->over += (1.3f * sinf(TAU * m->beat) - m->over) * walkf(0.02f, m->rate);        /* over and under once a beat */
  const Two was = share(m->was, clampf(o0, -1, 1)), is = share(m->now, clampf(m->over, -1, 1));
  float power = 0; const Voice *top = 0;
  for (int i = 0; i < AGM_STEP; i++) l[i] = r[i] = 0;
  for (int n = 0; n < VOICES + LEAVING; n++) {
    Voice *v = &m->v[n]; if (!v->on) continue;
    aim(m, v); sing(m, v, l, r, was, is); v->fresh = 0;
    power += v->env * (0.3f + 0.7f * v->strike) * (0.7f + 0.5f * v->press_w); if (v->held && (!top || v->age > top->age)) top = v;
  }
  m->loud += (clampf(power * 0.5f, 0, 1) - m->loud) * w;
  for (int s = 0; s < 2; s++) m->cross[s] += ((top ? place(m, top, s) : m->now[s ? K_UP : K_ACROSS]) - m->cross[s]) * walkf(0.03f, m->rate);
}
static void render(void *me, const agm_io *io) {
  Me *m = me;
  for (int f = 0; f < io->frames; f += AGM_STEP) step(m, io->out[0] + f, io->out[1] + f);
  io->control[0] = m->loud; io->control[1] = clampf(m->over, -1, 1);
  const float fade = expf(-(float)io->frames / (0.25f * m->rate)); const Two part = share(m->now, clampf(m->over, -1, 1));
  for (int s = 0; s < 2; s++) for (int i = 0; i < 48; i++) m->glint[s][i] *= fade;
  if (io->view) {
    float *view = io->view;
    for (int s = 0; s < 2; s++) { const int which = (int)clampf(m->now[s ? K_SECOND : K_FIRST] + 0.5f, 0, THREADS - 1); for (int i = 0; i < 48; i++) view[48 * s + i] = clampf(0.55f * m->shape[which][i] + 0.6f * m->glint[s][i] * (s ? part.b : part.a), 0, 1); }
    view[96] = m->cross[0]; view[97] = m->cross[1]; view[98] = m->loud; view[99] = part.a * m->loud; view[100] = part.b * m->loud; view[101] = clampf(0.5f + 0.5f * m->over * m->now[K_WEAVE], 0, 1);
    for (int i = 102; i < AGM_VIEW; i++) view[i] = 0;
  }
  if (io->light) for (int i = 0; i < AGM_SQUARES; i++) {       /* on a pad: the two threads, brightest where they cross */
    const float dx = fabsf((float)(i % 5) - 4 * m->cross[0]), dy = fabsf((float)(4 - i / 5) - 4 * m->cross[1]), a = clampf(1 - dx, 0, 1), b = clampf(1 - dy, 0, 1);
    io->light[i] = clampf((0.25f + 0.75f * m->loud) * (0.22f * (a + b) + 0.9f * a * b), 0, 1);
  }
}

AGM_EXPORT(atelier_syn_weft) = { sizeof(agm_module), AGM_ABI, "atelier.syn.weft", size, open, 0, say, render, 0, 0, 0 };

#include "drawn.h"
AGM_FACE(atelier_syn_weft) = { sizeof(agm_face), sizeof(cl_seen), cl_draw };
