/* GlowCore – what a sound looks like (include/glow_picture.h).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky). */
#include "glow_picture.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define NB GLOW_PICTURE_BANDS
#define NT GLOW_PICTURE_TIMES
#define LONG_N 8192                    /* the window: 171 ms, so that low tones part from each other ... */
#define SHORT_N 2048                   /* ... and 43 ms for the first moments, where the strike is */
#define SHORT_UNTIL 0.12f
#define PLAYED 3.0f                    /* seconds the engine plays */
#define HELD 1.4f                      /* seconds the note is held */
#define BLOCK 64
enum { EV_SELECT = 3, EV_FX = 9 };     /* (app/ag_play.h PE_SELECT, PE_FX) */

/* ---- the engine plays it once --------------------------------------------------------------------------------- */
/* eight hits over the picture's 2.6 seconds: kick, hat, snare, hat, kick, floor tom, snare, open hat (the pads of a kit
   as every one of ours has them: General MIDI's numbers) */
static const int KIT_NOTE[8] = { 36, 42, 38, 42, 36, 43, 38, 46 };

static int bend_of(float semis)        /* pitch bend, 48 semitones a full one (MPE) */
{
  int q = 8192 + (int)(semis * 8191.0f / 48.0f);
  return q < 0 ? 0 : q > 16383 ? 16383 : q;
}

static int play(glow *g, int sound, const float knobs[3], const float *shape, int shapes, const glow_hand *h, const glow_touch_fx *fx, float *lr, int frames)
{
  const glow_config cfg = { glow_sample_rate(g), 0, 0 };
  if (!glow_reopen(g, &cfg)) return 0;
  const glow_names *n = glow_names_of(g);
  if (sound < 0 || sound >= n->g_builtin_count() + n->g_slots()) return 0;
  const float rate = glow_sample_rate(g);
  const int kit = n->g_sound_is_kit(sound), cat = n->g_sound_cat(sound);
  /* a bass where a bass plays, a lead a little higher, the rest in the middle of the keyboard */
  const int note = cat == 2 ? 36 : cat == 3 ? 60 : 55;
  glow_set(g, GS_PRESS, 0, GLOW_APPS_PRESS);                              /* (as the apps start their engine) */
  glow_post(g, GLOW_PORT_SCREEN, 0, EV_SELECT, 0, 0);
  glow_set(g, GS_SOUND, 0, (float)sound);
  glow_set(g, GS_LEVEL, 0, 0.4f);
  for (int i = 0; i < 3; i++) glow_set(g, GS_MACRO, i << 2, knobs[i]);
  for (int i = 0; shape && i < shapes; i++) glow_set(g, GS_SHAPE, i << 2, shape[i]);
  if (fx) {
    glow_set(g, GS_FX_KIND, 0, (float)fx->kind);
    glow_set(g, GS_FX_X, 0, fx->x); glow_set(g, GS_FX_Y, 0, fx->y); glow_set(g, GS_FX_Z, 0, fx->z);
    glow_post(g, GLOW_PORT_SCREEN, 0, EV_FX, 0, 1);
  }
  float l[BLOCK], r[BLOCK];
  for (int i = 0; i < 200; i++) glow_render(g, l, r, BLOCK, 0);          /* (the settings glide there first) */
  if (!kit) {
    glow_render_midi(g, 0, 1, 0xB0, 74, 64);
    glow_render_midi(g, 0, 1, 0xE0, 0, 64);
    glow_render_midi(g, 0, 1, 0x90, note, h->strike);
  }
  const int off = (int)(HELD * rate) / BLOCK;
  int hit = 0;
  for (int b = 0; b * BLOCK < frames; b++) {
    const float t = (float)(b * BLOCK) / rate;
    if (kit) {
      while (hit < 8 && t >= GLOW_PICTURE_SECONDS * powf((float)hit / 8.0f, GLOW_PICTURE_CURVE)) {
        glow_render_midi(g, 0, 1, 0x90, KIT_NOTE[hit], h->strike < 1 ? 1 : h->strike > 127 ? 127 : h->strike);
        hit++;
      }
    } else if (b < off && b % 4 == 0) {
      const float u = t < 0.08f ? 0.0f : t < 0.45f ? (t - 0.08f) / 0.37f : 1.0f;   /* the finger gets there in half a second */
      glow_render_midi(g, 0, 1, 0xD0, (int)((float)h->press * (0.4f + 0.6f * u)), 0);
      if (h->slide != 64) glow_render_midi(g, 0, 1, 0xB0, 74, (int)(64.0f + (float)(h->slide - 64) * u));
      if (h->glide) { const int q = bend_of((float)h->glide * u); glow_render_midi(g, 0, 1, 0xE0, q & 127, q >> 7); }
    } else if (b == off) glow_render_midi(g, 0, 1, 0x80, note, h->lift);
    glow_render(g, l, r, BLOCK, 0);
    const int k = frames - b * BLOCK < BLOCK ? frames - b * BLOCK : BLOCK;
    for (int i = 0; i < k; i++) { lr[2 * (b * BLOCK + i)] = l[i]; lr[2 * (b * BLOCK + i) + 1] = r[i]; }
  }
  return 1;
}

/* ---- its loudness by bands and moments ------------------------------------------------------------------------ */
typedef struct { float re, im; } cpx;

/* the plain radix-2 transform, in place; tw holds the turns of a circle of LONG_N */
static void fft(cpx *x, int n, const cpx *tw)
{
  for (int i = 1, j = 0; i < n; i++) {
    int bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) { const cpx t = x[i]; x[i] = x[j]; x[j] = t; }
  }
  for (int len = 2; len <= n; len <<= 1) {
    const int step = LONG_N / len;
    for (int i = 0; i < n; i += len) for (int k = 0; k < len / 2; k++) {
      const cpx w = tw[k * step], a = x[i + k], b = x[i + k + len / 2];
      const cpx v = { b.re * w.re - b.im * w.im, b.re * w.im + b.im * w.re };
      x[i + k].re = a.re + v.re; x[i + k].im = a.im + v.im;
      x[i + k + len / 2].re = a.re - v.re; x[i + k + len / 2].im = a.im - v.im;
    }
  }
}

static void bands(const float *lr, int frames, float rate, cpx *x, cpx *tw, float *db)
{
  const float lo = 55.0f, hi = 13000.0f;
  float edge[NB + 1];
  for (int b = 0; b <= NB; b++) edge[b] = lo * powf(hi / lo, (float)b / NB);
  for (int i = 0; i < LONG_N / 2; i++) { const float a = -6.2831853f * (float)i / LONG_N; tw[i].re = cosf(a); tw[i].im = sinf(a); }
  for (int m = 0; m < NT; m++) {
    const float t = GLOW_PICTURE_SECONDS * powf((float)m / (NT - 1), GLOW_PICTURE_CURVE);
    const int n = t > SHORT_UNTIL ? LONG_N : SHORT_N, a = (int)(t * rate);
    /* both ears at once, the left as the real part, the right as the imaginary one */
    for (int i = 0; i < n; i++) {
      const float w = 0.5f - 0.5f * cosf(6.2831853f * (float)i / (float)(n - 1));
      const int k = a + i;
      x[i].re = k < frames ? lr[2 * k] * w : 0.0f;
      x[i].im = k < frames ? lr[2 * k + 1] * w : 0.0f;
    }
    fft(x, n, tw);
    float sum[2][NB]; int got[NB];
    memset(sum, 0, sizeof sum); memset(got, 0, sizeof got);
    float near[2][NB], off[NB];
    for (int b = 0; b < NB; b++) { off[b] = 1e9f; near[0][b] = near[1][b] = 0; }
    int b = 0;
    for (int k = 0; k <= n / 2; k++) {
      const float f = (float)k * rate / (float)n;
      const cpx p = x[k], q = x[(n - k) & (n - 1)];
      const float lre = 0.5f * (p.re + q.re), lim = 0.5f * (p.im - q.im), rre = 0.5f * (p.im + q.im), rim = 0.5f * (q.re - p.re);
      const float s = 16.0f / ((float)n * (float)n), el = (lre * lre + lim * lim) * s, er = (rre * rre + rim * rim) * s;
      while (b < NB && f >= edge[b + 1]) b++;
      if (b < NB && f >= edge[b]) { sum[0][b] += el; sum[1][b] += er; got[b]++; }
      /* (a low band narrower than the transform's own steps takes the step nearest to its middle) */
      for (int c = 0; c < NB && c < 12; c++) {
        const float d = fabsf(f - sqrtf(edge[c] * edge[c + 1]));
        if (d < off[c]) { off[c] = d; near[0][c] = el; near[1][c] = er; }
      }
    }
    for (int e = 0; e < 2; e++) for (int c = 0; c < NB; c++) {
      const float p = got[c] ? sum[e][c] : near[e][c];
      /* the top is lifted by 14 dB over the whole range: about how much less of it there is in music */
      db[(e * NB + c) * NT + m] = 20.0f * log10f(sqrtf(p) + 1e-7f) + 14.0f * (float)c / (NB - 1);
    }
  }
}

int glow_picture_play(glow *g, int sound, const float *knobs, const glow_hand *hand, float *db)
{
  return glow_picture_fx(g, sound, knobs, hand, NULL, db);
}

int glow_picture_fx(glow *g, int sound, const float *knobs, const glow_hand *hand, const glow_touch_fx *fx, float *db)
{
  return glow_picture_shaped(g, sound, knobs, NULL, 0, hand, fx, db);
}

int glow_picture_shaped(glow *g, int sound, const float *knobs, const float *shape, int shapes, const glow_hand *hand, const glow_touch_fx *fx, float *db)
{
  const float rate = glow_sample_rate(g);
  const int frames = (int)(PLAYED * rate);
  float *lr = malloc((size_t)frames * 2 * sizeof *lr);
  cpx *x = malloc((LONG_N + LONG_N / 2) * sizeof *x);
  int ok = lr && x && play(g, sound, knobs, shape, shapes, hand, fx, lr, frames);
  if (ok) bands(lr, frames, rate, x, x + LONG_N, db);
  free(lr); free(x);
  return ok;
}

/* ---- as ink ----------------------------------------------------------------------------------------------------- */
static int up(const void *a, const void *b) { const float x = *(const float *)a, y = *(const float *)b; return (x > y) - (x < y); }

/* the value below which that part of the n sorted ones lies */
static float part(const float *sorted, int n, float p)
{
  if (n < 1) return 0;
  const float at = p * (float)(n - 1); const int i = (int)at;
  return i + 1 < n ? sorted[i] + (sorted[i + 1] - sorted[i]) * (at - (float)i) : sorted[n - 1];
}

void glow_picture_ink(const float *db, const float *against, float *ink)
{
  float s[GLOW_PICTURE_LEN], v[GLOW_PICTURE_LEN];
  memcpy(s, against, sizeof s);
  qsort(s, GLOW_PICTURE_LEN, sizeof s[0], up);
  const float top = part(s, GLOW_PICTURE_LEN, 0.997f);
  /* every picture fills its place: the middle of its loud dots is brought to one strength */
  int n = 0;
  for (int i = 0; i < GLOW_PICTURE_LEN; i++) {
    const float a = (against[i] - top + 48.0f) / 48.0f, b = a < 0 ? 0 : a > 1 ? 1 : a;
    if (b > 0.08f) s[n++] = b;
  }
  qsort(s, (size_t)n, sizeof s[0], up);
  const float q = n ? part(s, n, 0.85f) : 1.0f, k = q > 0.92f / 1.7f ? 0.92f / q : 1.7f, most = db == against ? 1.0f : 1.15f;
  for (int i = 0; i < GLOW_PICTURE_LEN; i++) {
    float a = (db[i] - top + 48.0f) / 48.0f;
    a = a < 0 ? 0 : a > 1.3f ? 1.3f : a;
    if (db == against && a > 1) a = 1;
    a *= k;
    v[i] = a > most ? most : a;
  }
  for (int row = 0; row < 2 * NB; row++) for (int t = 0; t < NT; t++) {           /* a little softer from moment to moment */
    const float *w = v + row * NT;
    ink[row * NT + t] = 0.25f * w[t ? t - 1 : 0] + 0.5f * w[t] + 0.25f * w[t < NT - 1 ? t + 1 : t];
  }
}
