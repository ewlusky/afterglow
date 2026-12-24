/* SynthCore - what a sound looks like (include/synth_picture.h). SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "include/synth_picture.h"
#include "synth_int.h"
#include "synth_tone.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define NB SYNTH_PICTURE_BANDS
#define NT SYNTH_PICTURE_TIMES
#define SIZE SYNTH_PICTURE_SIZE
#define RATE 32000                     /* 13 kHz is the highest band's end */
#define LONG_N 4096                    /* the window: 128 ms, so that low tones part from each other ... */
#define SHORT_N 1024                   /* ... and 32 ms for the first moments, where the strike is */
#define SHORT_UNTIL 0.12f
#define PLAYED (3 * RATE)
#define HELD 1.4f
#define BLOCK 128
#define SILENT -70.0f                  /* dB */
#define PI_F 3.14159265358979f

static int seven(float x) { return x <= 0.0f ? 0 : x >= 1.0f ? 127 : (int)(127.0f * x + 0.5f); }

static void play(synth *s, const synth_hand *h, float *l, float *r)
{
  float skip[BLOCK];
  const int ch = 1, key = h->key;
  synth_midi(s, 0xB0, 1, seven(h->wheel));
  for (int i = 0; i < 12; i++) synth_render(s, skip, skip, BLOCK);       /* (what glides gets there first) */
  synth_midi(s, 0xD0 | ch, 0, 0);
  synth_midi(s, 0xB0 | ch, 74, 64);
  synth_midi(s, 0xE0 | ch, 0, 64);
  synth_midi(s, 0x90 | ch, key, seven(h->strike) < 1 ? 1 : seven(h->strike));
  int down = 1;
  for (int a = 0; a < PLAYED; a += BLOCK) {
    const float t = (float)a / RATE, u = t < 0.08f ? 0.0f : t < 0.45f ? (t - 0.08f) / 0.37f : 1.0f;
    if (down && t >= HELD) {
      synth_midi(s, 0x80 | ch, key, seven(h->lift));
      down = 0;
    }
    if (down) {
      const int bend = 8192 + (int)(h->bend * u * 8191.0f / 48.0f), q = bend < 0 ? 0 : bend > 16383 ? 16383 : bend;
      synth_midi(s, 0xD0 | ch, seven(h->press * u), 0);
      synth_midi(s, 0xB0 | ch, 74, seven(0.5f + (h->slide - 0.5f) * u));
      synth_midi(s, 0xE0 | ch, q & 127, q >> 7);
    }
    synth_render(s, l + a, r + a, BLOCK);
  }
}

/* in place, n a power of two; the left ear in re, the right in im: two real signals for one transform */
static void transform(float *re, float *im, int n, const float *c, const float *s)
{
  for (int i = 1, j = 0; i < n; i++) {
    int b = n >> 1;
    for (; j & b; b >>= 1) j ^= b;
    j ^= b;
    if (i < j) {
      float t = re[i]; re[i] = re[j]; re[j] = t;
      t = im[i]; im[i] = im[j]; im[j] = t;
    }
  }
  for (int len = 2; len <= n; len <<= 1) {
    const int half = len >> 1, step = LONG_N / len;
    for (int i = 0; i < n; i += len) {
      for (int k = 0; k < half; k++) {
        const int a = i + k, b = a + half;
        const float wr = c[k * step], wi = -s[k * step], xr = re[b] * wr - im[b] * wi, xi = re[b] * wi + im[b] * wr;
        re[b] = re[a] - xr; im[b] = im[a] - xi;
        re[a] += xr; im[a] += xi;
      }
    }
  }
}

typedef struct room {
  float l[PLAYED + LONG_N], r[PLAYED + LONG_N];
  float re[LONG_N], im[LONG_N], c[LONG_N / 2], s[LONG_N / 2];
} room;

static void read(room *m, float *db)
{
  float edge[NB + 1], mid[NB];
  for (int b = 0; b <= NB; b++) edge[b] = 55.0f * powf(13000.0f / 55.0f, (float)b / NB);
  for (int b = 0; b < NB; b++) mid[b] = sqrtf(edge[b] * edge[b + 1]);
  for (int i = 0; i < LONG_N / 2; i++) {
    m->c[i] = cosf(2.0f * PI_F * (float)i / LONG_N);
    m->s[i] = sinf(2.0f * PI_F * (float)i / LONG_N);
  }
  for (int time = 0; time < NT; time++) {
    const float t = 2.6f * powf((float)time / (NT - 1), 1.8f);
    const int n = t > SHORT_UNTIL ? LONG_N : SHORT_N, a = (int)(t * RATE);
    for (int i = 0; i < n; i++) {
      const float w = 0.5f - 0.5f * cosf(2.0f * PI_F * (float)i / (float)(n - 1));
      m->re[i] = m->l[a + i] * w;
      m->im[i] = m->r[a + i] * w;
    }
    transform(m->re, m->im, n, m->c, m->s);
    float sum[2][NB] = { { 0 } }, near[2][NB] = { { 0 } }, off[NB];
    int got[NB] = { 0 };
    for (int b = 0; b < NB; b++) off[b] = 1e9f;
    const float scale = 16.0f / ((float)n * (float)n);
    for (int k = 1, b = 0; k <= n / 2; k++) {
      const int j = (n - k) & (n - 1);
      const float f = (float)k * RATE / (float)n;
      const float lr = 0.5f * (m->re[k] + m->re[j]), li = 0.5f * (m->im[k] - m->im[j]);
      const float rr = 0.5f * (m->im[k] + m->im[j]), ri = 0.5f * (m->re[j] - m->re[k]);
      const float e[2] = { (lr * lr + li * li) * scale, (rr * rr + ri * ri) * scale };
      while (b < NB && f >= edge[b + 1]) b++;
      if (b < NB && f >= edge[b]) {
        sum[0][b] += e[0];
        sum[1][b] += e[1];
        got[b]++;
      }
      /* (the lowest bands are narrower than the short window tells apart: they take what lies nearest) */
      for (int q = 0; q < NB / 2; q++) {
        const float d = fabsf(f - mid[q]);
        if (d < off[q]) { off[q] = d; near[0][q] = e[0]; near[1][q] = e[1]; }
      }
    }
    for (int ear = 0; ear < 2; ear++) for (int b = 0; b < NB; b++) {
      const float lift = 14.0f * (float)b / (NB - 1);                     /* (high tones carry less and are heard as well) */
      db[(ear * NB + b) * NT + time] = 10.0f * log10f((got[b] ? sum[ear][b] : near[ear][b]) + 1e-14f) + lift;
    }
  }
}

int synth_picture(const float *values, const synth_route *routes, const synth_table *own1, const synth_table *own2, const synth_hand *hand, float *db)
{
  room *m = calloc(1, sizeof *m);
  synth *s = m ? synth_new(RATE) : 0;
  if (s) {
    synth_set_patch(s, values, routes);
    synth_table_give(s, 1, own1);
    synth_table_give(s, 2, own2);
    play(s, hand, m->l, m->r);
    read(m, db);
  }
  synth_free(s);
  free(m);
  return s != 0;
}

static int by_size(const void *a, const void *b)
{
  const float x = *(const float *)a, y = *(const float *)b;
  return (x > y) - (x < y);
}

static float at_share(float *v, int n, float share)           /* of n values, the one that so many are under */
{
  qsort(v, (size_t)n, sizeof *v, by_size);
  const float p = share * (float)(n - 1);
  const int i = (int)p;
  return i + 1 < n ? v[i] + (v[i + 1] - v[i]) * (p - (float)i) : v[n - 1];
}

static float within(float x, float most) { return x < 0.0f ? 0.0f : x > most ? most : x; }

void synth_picture_ink(const float *db, const float *against, float *ink)
{
  const int own = db == against;
  float v[SIZE];
  memcpy(v, against, sizeof v);
  float top = at_share(v, SIZE, 0.997f);
  if (top < SILENT) top = SILENT;                              /* (what nobody hears is no picture) */
  int n = 0;
  for (int i = 0; i < SIZE; i++) {
    const float a = within((against[i] - top + 48.0f) / 48.0f, 1.0f);
    if (a > 0.08f) v[n++] = a;
  }
  const float strong = n ? at_share(v, n, 0.85f) : 1.0f, k = 0.92f / strong < 1.7f ? 0.92f / strong : 1.7f;
  for (int i = 0; i < SIZE; i++) v[i] = within(within((db[i] - top + 48.0f) / 48.0f, own ? 1.0f : 1.3f) * k, own ? 1.0f : 1.15f);
  for (int row = 0; row < 2 * NB; row++) for (int t = 0; t < NT; t++) {
    const float *a = v + row * NT;
    ink[row * NT + t] = 0.25f * a[t ? t - 1 : t] + 0.5f * a[t] + 0.25f * a[t < NT - 1 ? t + 1 : t];
  }
}

void synth_picture_wave(int shape, double width, double morph, int n, float *out)
{
  const wave_set *all = shape >= WAVE_FIRST ? synth_waves() : 0;
  const wave *w = all && shape < WAVE_FIRST + WAVE_KINDS ? &all->w[shape - WAVE_FIRST] : 0;
  const double row = w ? sm_log2(131) * w->up + w->base : 0, narrow = shape == SYNTH_OSC1_SHAPE_SYNC ? sm_exp2(0.04 * morph) : 0.01 * width;
  const wave_place at = w ? wave_to(w, 0.01 * morph * (w->forms - 1), row) : (wave_place){ 0 };
  float most = 0;
  for (int i = 0; i < n; i++) {
    const double p = (i + 0.5) / n;
    out[i] = shape == SYNTH_OSC1_SHAPE_PULSE ? (p < narrow ? 1 : -1) : shape == SYNTH_OSC1_SHAPE_SYNC ? (float)osc_saw(narrow * p)
           : w ? wave_at(&at, p) : (float)osc_wave(shape, p, narrow);
    if (fabsf(out[i]) > most) most = fabsf(out[i]);
  }
  for (int i = 0; i < n && most > 0; i++) out[i] /= most;
}

void synth_picture_drive(int kind, double amount, double high_cut, int n, float *out)
{
  const double gain = sm_exp2(amount * TONE_DB), lean = kind == SYNTH_DRIVE_KIND_TUBE ? -TUBE_LEAN * TONE_NOTE * (2 / TONE_PI) : 0;
  const double open = 1 - sm_exp2(-1.44269504088896 * 2 * TONE_PI * high_cut / (250.0 * n));
  double sum = 0, most = 0;
  for (int i = 0; i < n; i++) out[i] = (float)tone_bend(kind, two_of(gain * (TONE_NOTE * tone_sine((i + 0.5) / n) + lean)))[0];
  /* (two poles: one forwards and one backwards, so that the wave stays where it is. Some turns first, until it runs) */
  for (int way = 0; way < 2; way++) {
    double one = 0;
    for (int i = 0; i < 5 * n; i++) {
      const int k = way ? n - 1 - i % n : i % n;
      one += open * (out[k] - one);
      if (i >= 4 * n) out[k] = (float)one;
    }
  }
  for (int i = 0; i < n; i++) sum += out[i];
  sum /= n;                                                      /* (what stands still is not heard) */
  for (int i = 0; i < n; i++) { out[i] -= (float)sum; if (fabsf(out[i]) > most) most = fabsf(out[i]); }
  for (int i = 0; i < n && most > 0; i++) out[i] = (float)(out[i] / most);
}

/* the i-th of n tones from 20 Hz to 20 kHz */
static double tone_at(int i, int n) { return 20 * sm_exp2(9.965784284662087 * i / (n - 1)); }

void synth_picture_copies(int many, double spread, double apart, float *out)
{
  for (int i = 0; i < many && many <= COPIES; i++) {
    out[2 * i] = (float)(0.01 * apart * MANY_PAN[many][i]);
    out[2 * i + 1] = (float)(spread * MANY_OFF[many][i]);
  }
}

void synth_picture_eq(double low, double low_at, double mid, double mid_at, double mid_width, double high, double high_at, int n, float *db)
{
  const double rate = 96000;                                     /* (as at any other: tonetest.c) */
  const tone_set band[3] = { tone_band(TONE_LOW, low, low_at / rate, 1.41421356237309504880), tone_band(TONE_BELL, mid, mid_at / rate, tone_width(mid_width)),
                             tone_band(TONE_HIGH, high, high_at / rate, 1.41421356237309504880) };
  for (int i = 0; i < n; i++) {
    const double hz = tone_at(i, n), tan = filt_tan(hz / rate);
    db[i] = 0;
    for (int b = 0; b < 3; b++) {
      /* two integrators that a tone goes through: 1 + m0 + (m1 s + m2) / (s s + k s + 1), s = j w */
      const tone_set *t = &band[b];
      const double g = t->a3 / t->a2, k = (1 / t->a1 - 1) / g - g, w = tan / g, re = 1 - w * w, im = k * w;
      const double x = (1 + t->m0) * re + t->m2, y = (1 + t->m0) * im + t->m1 * w;
      db[i] += (float)(3.01029995663981 * sm_log2((x * x + y * y) / (re * re + im * im)));
    }
  }
}

void synth_picture_phaser(double mix, double at, int notches, double feedback, int n, float *db)
{
  double dry, wet;
  const double k = 0.01 * feedback;
  phase_shares(0.01 * mix, k, notches, &dry, &wet);
  for (int i = 0; i < n; i++) {
    /* each all-pass turns a tone by (1 - s) / (1 + s), s = j hz / at; the end of all is y = e u, and u = x / (1 - k e) */
    const double w = tone_at(i, n) / at, a = (1 - w * w) / (1 + w * w), b = -2 * w / (1 + w * w);
    double re = 1, im = 0;
    for (int s = 0; s < 2 * notches; s++) { const double r = re * a - im * b; im = re * b + im * a; re = r; }
    const double x = 1 - k * re, y = -k * im, size = x * x + y * y;
    /* u + y - x, for an x of 1 */
    const double ur = ((1 + re) * x + im * y) / size - 1, ui = (im * x - (1 + re) * y) / size;
    const double hr = dry + wet * ur, hi = wet * ui;
    db[i] = (float)(3.01029995663981 * sm_log2(hr * hr + hi * hi + 1e-9));
  }
}

double synth_picture_comp(double level, double threshold, double ratio)
{
  const double share = 1 - 1 / ratio;
  return level + comp_takes(COMP_NOTE - threshold, share) - comp_takes(level - threshold, share);
}
