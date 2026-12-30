/* Chops: the drums, worked out when the module opens. No recording is behind any of them.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * A skin is the modes of a round membrane (1, 1.59, 2.14, 2.30, 2.65, 2.92 times the lowest: the zeros of the Bessel
 * functions), a cymbal a crowd of partials that fit no scale, wires and hands are noise in a band. Then every drum goes
 * through its kit's room, a little drive and the kit's own top end, so that a kit sounds like one recording. */
#pragma once
#include "chops_beats.h"
#include "db_dice.h"
#include <math.h>
#include <stdint.h>
#include <string.h>

#define TAKES 2                                             /* of each drum, so that a run of hats is no machine gun */
static const float DRUM_SECS[DRUMS] = { 0.70f, 0.55f, 0.16f, 0.70f, 1.40f, 0.75f, 0.40f, 0.45f };

typedef struct {
  float f0, sweep, sweep_t, dec, click;                     /* the kick: Hz, how far above it starts, how fast it falls, seconds, the beater */
  float sf, sring, swire, sdec, sband;                      /* the snare: Hz, ring, wires, seconds, the wires' band in Hz */
  float hf, hdec, odec, hnoise;                             /* the hats: where they begin in Hz, seconds shut and open, air */
  float rf, rdec;                                           /* the ride */
  float tf, tdec;                                           /* the tom */
  int perc; float pf, pdec;                                 /* 0 a hand drum, 1 a shaker, 2 a bell, 3 a tambourine */
  float cband;                                              /* the clap's band */
  float room, room_ms, drive, top;                          /* the kit's: how much room, how long, drive, the highest Hz */
} kit_t;
static const kit_t KIT[KITS] = {
  { 54, 2.4f, 0.030f, 0.17f, 0.35f,  188, 0.55f, 0.80f, 0.120f, 3000,  6200, 0.032f, 0.22f, 0.55f,  2900, 0.55f,  104, 0.20f,  3, 7200, 0.07f,  1250,  0.55f, 70, 1.9f,  8500 },
  { 61, 2.0f, 0.018f, 0.12f, 0.75f,  236, 0.70f, 0.90f, 0.095f, 4300,  7800, 0.022f, 0.18f, 0.45f,  3600, 0.70f,  128, 0.17f,  1, 7600, 0.05f,  1700,  0.38f, 42, 1.5f, 16000 },
  { 47, 4.2f, 0.022f, 0.26f, 0.50f,  205, 0.35f, 1.00f, 0.130f, 3600,  8600, 0.028f, 0.24f, 0.70f,  4200, 0.60f,   98, 0.24f,  2,  587, 0.12f,  1500,  0.20f, 30, 1.4f, 18000 },
  { 72, 1.3f, 0.025f, 0.15f, 0.25f,  264, 0.90f, 0.55f, 0.080f, 2500,  5200, 0.040f, 0.26f, 0.40f,  2500, 0.80f,  142, 0.26f,  0,  262, 0.13f,  1100,  0.70f, 95, 1.6f,  7000 },
};

typedef struct { float lo, bp, g, k, a1, a2, a3; } svf_t;   /* a state-variable filter (trapezoidal) */
static void svf_set(svf_t *f, float hz, float q, float rate)
{
  float w = hz / rate;
  f->g = tanf(3.14159265f * (w < 0.0005f ? 0.0005f : w > 0.45f ? 0.45f : w)); f->k = 1.0f / q;
  f->a1 = 1.0f / (1.0f + f->g * (f->g + f->k)); f->a2 = f->g * f->a1; f->a3 = f->g * f->a2;
}
static inline float svf_run(svf_t *f, float x, float *low)  /* returns the band; *low is the low pass; the high is x - k band - low */
{
  float v3 = x - f->lo, v1 = f->a1 * f->bp + f->a2 * v3, v2 = f->lo + f->a2 * f->bp + f->a3 * v3;
  f->bp = 2.0f * v1 - f->bp; f->lo = 2.0f * v2 - f->lo;
  *low = v2; return v1;
}
static inline float kit_noise(uint32_t *z) { *z = *z * 1664525u + 1013904223u; return (float)(int32_t)*z * (1.0f / 2147483648.0f); }

/* how long something of this height is heard: until it is a millionth. (And no numbers so small that they are slow) */
static int kit_long(int n, float rate, float amp, float dec) { float s = dec * logf(fabsf(amp) * 1e6f + 1.0f) * rate; return s < (float)n ? (int)s : n; }
/* add a sine that dies away: e to the -t / dec, from `at` on */
static void kit_ring(float *y, int n, float rate, float hz, float amp, float dec, float ph)
{
  if (hz > 0.45f * rate) return;
  n = kit_long(n, rate, amp, dec);
  double w = 6.283185307179586 * hz / rate, c = cos(w), s = sin(w), g = exp(-1.0 / (dec * rate)), re = sin(ph) * amp, im = cos(ph) * amp;
  for (int i = 0; i < n; i++) { y[i] += (float)re; double r = (re * c + im * s) * g; im = (im * c - re * s) * g; re = r; }
}
static void kit_band(float *y, int n, float rate, uint32_t *z, float hz, float q, float amp, float dec, int high)
{
  svf_t f = { 0 }; float g = exp(-1.0f / (dec * rate)), a = amp, lo;
  svf_set(&f, hz, q, rate); n = kit_long(n, rate, amp, dec);
  for (int i = 0; i < n; i++) { float x = kit_noise(z), b = svf_run(&f, x, &lo); y[i] += (high ? x - f.k * b - lo : b * f.k) * a; a *= g; }
}
static const float SKIN[6] = { 1.0f, 1.593f, 2.136f, 2.296f, 2.653f, 2.917f };

/* one drum of one kit into y (n long), `tmp` twice as long */
static void kit_drum(float *y, float *tmp, int n, float rate, int kit, int drum, int take)
{
  const kit_t *k = &KIT[kit];
  uint32_t lane = dice_lane(0x43484F50u + (uint32_t)kit, (uint32_t)(drum * 8 + take)), z = lane | 1u;
  float vary = 1.0f + 0.012f * (float)take;                 /* the second take is struck a little elsewhere */
  memset(y, 0, sizeof(float) * (size_t)n);
  switch (drum) {
  case D_KICK: {
    double ph = 0;
    for (int i = 0; i < n; i++) {
      float t = (float)i / rate, f = k->f0 * vary * (1.0f + k->sweep * expf(-t / k->sweep_t) + 2.0f * k->sweep * expf(-t / 0.004f));
      ph += f / rate; ph -= floor(ph);
      y[i] = tanhf(1.7f * sinf(6.2831853f * (float)ph)) * expf(-t / k->dec) * (t < 0.0008f ? t / 0.0008f : 1.0f);
    }
    kit_ring(y, n, rate, k->f0 * 3.3f, 0.12f * k->click, 0.035f, 0.0f);
    kit_band(y, n, rate, &z, 3200.0f, 0.8f, 0.9f * k->click, 0.0035f, 0);
    break;
  }
  case D_SNARE:
    for (int m = 0; m < 6; m++) kit_ring(y, n, rate, k->sf * vary * SKIN[m], k->sring * (m == 1 ? 0.7f : 0.5f / (1.0f + (float)m)), 0.085f / (1.0f + 0.45f * (float)m), 0.4f * (float)m);
    kit_band(y, n, rate, &z, k->sband, 0.55f, 0.9f * k->swire, 0.022f, 0);
    kit_band(y, n, rate, &z, k->sband * 1.25f, 0.6f, 0.75f * k->swire, k->sdec * 0.62f, 0);
    kit_band(y, n, rate, &z, 6500.0f, 0.7f, 0.22f * k->swire, k->sdec * 0.5f, 1);
    kit_band(y, n, rate, &z, 1800.0f, 0.5f, 1.3f, 0.0012f, 1);
    break;
  case D_HAT: case D_OPEN: case D_RIDE: {
    float base = drum == D_RIDE ? k->rf : k->hf * 0.62f, dec = drum == D_HAT ? k->hdec * (take ? 0.8f : 1.0f) : drum == D_OPEN ? k->odec : k->rdec;
    int parts = drum == D_RIDE ? 22 : 18;
    uint32_t metal = dice_lane(0x4D455441u + (uint32_t)kit, drum == D_RIDE);    /* (the shut and the open hat are one pair) */
    for (int m = 0; m < parts; m++) {
      float r = (float)dice_u16(metal, 0, (uint32_t)m) / 65536.0f, hz = base * (1.0f + 3.1f * ((float)m + r) / (float)parts) * vary;
      kit_ring(y, n, rate, hz, 0.11f * (0.5f + r), dec * (drum == D_RIDE ? 1.3f - 0.9f * (float)m / (float)parts : 1.0f), 6.28f * r);
    }
    kit_band(y, n, rate, &z, k->hf, 0.8f, k->hnoise * (drum == D_RIDE ? 0.22f : 0.8f), dec * 0.8f, 1);
    kit_band(y, n, rate, &z, k->hf, 0.8f, 0.7f, 0.0025f, 1);
    if (drum == D_RIDE) { kit_ring(y, n, rate, k->rf * 0.31f, 0.16f, 0.25f, 0); kit_ring(y, n, rate, k->rf * 0.47f, 0.13f, 0.2f, 1); }
    svf_t f = { 0 }; float lo; svf_set(&f, drum == D_RIDE ? 700.0f : k->hf * 0.75f, 0.7f, rate);
    for (int i = 0; i < n; i++) { float b = svf_run(&f, y[i], &lo); y[i] = y[i] - f.k * b - lo; }
    break;
  }
  case D_TOM: {
    double ph = 0;
    for (int i = 0; i < n; i++) {
      float t = (float)i / rate;
      ph += k->tf * vary * (1.0f + 0.35f * expf(-t / 0.045f)) / rate; ph -= floor(ph);
      y[i] = sinf(6.2831853f * (float)ph) * expf(-t / k->tdec);
    }
    for (int m = 1; m < 5; m++) kit_ring(y, n, rate, k->tf * vary * SKIN[m], 0.32f / (float)m, k->tdec * 0.4f / (float)m, (float)m);
    kit_band(y, n, rate, &z, 2200.0f, 0.7f, 0.4f, 0.005f, 0);
    break;
  }
  case D_PERC:
    if (k->perc == 0) {                                     /* a hand drum */
      for (int m = 0; m < 5; m++) kit_ring(y, n, rate, k->pf * vary * SKIN[m] * (take ? 1.02f : 1.0f), 0.8f / (1.0f + (float)m), k->pdec / (1.0f + 0.7f * (float)m), 0.3f * (float)m);
      kit_band(y, n, rate, &z, 1500.0f, 0.8f, 0.5f, 0.006f, 0);
    } else if (k->perc == 2) {                              /* a bell: two square-ish tones in a band */
      for (int m = 1; m < 8; m += 2) { kit_ring(y, n, rate, k->pf * vary * (float)m, 0.5f / (float)m, k->pdec / (1.0f + 0.15f * (float)m), 0);
                                       kit_ring(y, n, rate, k->pf * 1.4983f * vary * (float)m, 0.5f / (float)m, k->pdec / (1.0f + 0.15f * (float)m), 0); }
    } else {                                                /* a shaker; a tambourine has jingles */
      kit_band(y, n, rate, &z, k->pf, 1.1f, 1.0f, k->pdec, 0);
      for (int i = 0, up = (int)(0.012f * rate); i < up && i < n; i++) y[i] *= (float)i / (float)up;    /* it swishes in */
      if (k->perc == 3) for (int m = 0; m < 9; m++) kit_ring(y, n, rate, k->pf * (0.72f + 0.11f * (float)m + 0.03f * (float)(m & 1)), 0.09f, k->pdec * 1.5f, (float)m);
    }
    break;
  default:                                                  /* a clap: hands that miss each other by ten milliseconds */
    for (int h = 0; h < 4; h++) {
      int at = (int)((0.0105f * (float)h + 0.002f * (float)((take + h) & 1)) * rate);
      if (at < n) kit_band(y + at, n - at, rate, &z, k->cband, 1.2f, h == 3 ? 1.3f : 1.0f, h == 3 ? 0.075f : 0.006f, 0);
    }
    kit_band(y, n, rate, &z, k->cband * 2.4f, 0.8f, 0.3f, 0.05f, 0);
  }
  /* the room: two dozen early echoes that thin out, each a little darker than the last. Low drums take less of it */
  float top = 0, wet = k->room * (drum == D_KICK ? 0.25f : drum == D_HAT || drum == D_RIDE ? 0.35f : 0.7f);
  int live = n; while (live > 1 && fabsf(y[live - 1]) < 1e-6f) live--;
  { float c1 = 1.0f - expf(-6.2832f * 6500.0f / rate), c2 = 1.0f - expf(-6.2832f * 1900.0f / rate), a = 0, b = 0, *near = tmp, *far = tmp + n;
    int end = live + (int)(0.002f * rate); if (end > n) end = n;
    for (int i = 0; i < end; i++) { a += c1 * (y[i] - a); b += c2 * (y[i] - b); near[i] = a; far[i] = b; }
    for (int e = 1; e <= 24; e++) {
      float u = ((float)e + (float)dice_u16(0x524F4F4Du + (uint32_t)kit, 1, (uint32_t)e) / 65536.0f) / 25.0f;
      int at = (int)((0.0025f + 0.001f * k->room_ms * u * u * 1.2f) * rate), m = end < n - at ? end : n - at;
      float g = wet * 0.36f * expf(-2.6f * u) * (dice_u16(0x5349474Eu, 0, (uint32_t)e) & 1u ? 1.0f : -1.0f), g1 = g * (1.0f - u), g2 = g * u, *to = y + at;
      for (int i = 0; i < m; i++) to[i] += g1 * near[i] + g2 * far[i];
    } }
  /* the kit's drive and top end; the end faded, the peak at one */
  for (int i = 0; i < n; i++) if (fabsf(y[i]) > top) top = fabsf(y[i]);
  float c = 1.0f - expf(-6.2832f * k->top / rate), l1 = 0, l2 = 0, in = k->drive / (top > 0 ? top : 1.0f); int fade = n / 6;
  top = 0;
  for (int i = 0; i < n; i++) {
    l1 += c * (tanhf(y[i] * in) - l1); l2 += c * (l1 - l2);
    y[i] = l2 * (i > n - fade ? (float)(n - i) / (float)fade : 1.0f);
    if (fabsf(y[i]) > top) top = fabsf(y[i]);
  }
  for (int i = 0; i < n; i++) y[i] /= top > 0 ? top : 1.0f;
}
