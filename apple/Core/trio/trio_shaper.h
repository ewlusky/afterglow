/* TRIO: the shapers, two per voice, one in each path (Shpr1, Shpr2; statement 22 of the Cypher2 spec).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * LAW shapers (the code reader's answer to trio-lab `questions/cypher2-q2-shapers.md`, held by the reader against the
 * lab's `shaper` takes: 90 Drive takes within 0.07 dB, overtones within 0.6 % for the seven types that do not fold and
 * 2.2 % for the folds at +30 dB, 42 Tone takes within 0.15 dB rms). Everything here works in the original's unit, half
 * of ours (LAW_SHP_IN), on what comes in x and Drive D (a gain):
 * - every type takes D x into its curve and Tone comes after, last; nothing makes up for Drive, but SoftK divides by it
 *   again; no type adds an offset (the even overtones come from the oscillators' slow offset, LAW start);
 * - Post off puts the shaper before the path's filter, Post on after it; the 2.5 Hz cut comes after both;
 * - Diode, Ota, OpAmp, HalfRect: Tone is a 1-pole low-pass in Hz that does not follow the key;
 * - DiodK and RectK are Diode's and HalfRect's curves with Tone a tilt instead: a 2-pole high shelf (the cookbook
 *   form, Q 0.75) at 3 x the key's frequency (held to 88 Hz..39.7 kHz) whose gain is 4.8 log2(Tone / 639.1) dB, with
 *   the feed side trimmed by 2^(-g/9) for g above 0 and 2^(-g/18) below;
 * - FoldTK and FoldSK fold only what lies below a 2-pole low-pass (cookbook, Q 1) at 8 x key, never above
 *   8820 Hz / max(1, D); the rest goes round the fold undriven; then the tilt;
 * - SoftK: two like stages, each bending its input and handing back what the bend took through a 1-pole low-pass at
 *   Tone, so anything slower than Tone comes back whole; the end divided by the gain in (D + 0.0164);
 * - D and the 1-pole step glide in a straight line between looks; the tilt and the fold's low-pass jump and keep their
 *   states. */
#ifndef TRIO_SHAPER_H
#define TRIO_SHAPER_H
#include "trio_filter.h"

#ifndef LAW_SHP_IN              /* the original's unit against ours: a full oscillator is 0.5 at its peak there */
#define LAW_SHP_IN 0.5
#endif


typedef struct {
  int on, post, type;
  double D, dD, a, da;          /* Drive and the 1-pole step, gliding between looks */
  double s, h[2];               /* the 1-pole low-pass, SoftK's two stages */
  double tb[3], ta[2], tx[2], ty[2];   /* the tilt: feed and back sides, its last two in and out */
  double lb[3], la[2], lx[2], ly[2];   /* the fold's low-pass */
} tr_shp;

static inline double tr_shp_B(double v) { v = v > 2 ? 2 : v < -2 ? -2 : v; return v - v * fabs(v) / 4; }

static inline double tr_shp_curve(int type, double v) {
  switch (type) {
  case SH_DIODE: case SH_DIODK:
    v = v > 1.2 ? 1.2 : v < -1.2 ? -1.2 : v; return v - v * fabs(v) / 4;
  case SH_OTA: return tr_fat_O(v);
  case SH_OPAMP: case SH_HALFRECT: case SH_RECTK: {   /* OpAmp's lower corner at -19, HalfRect's (and RectK's) at -1 */
    double z = 20.1 * v, lo = type == SH_OPAMP ? -19 : -1;
    if (z > 19) return (19 + tr_shp_B(z - 19)) / 20.1;
    if (z < lo) return (lo + tr_shp_B(z - lo)) / 20.1;
    return v; }
  }
  return v;
}

/* the triangle fold: straight through 0 with slope 1, turning at 1 and -1, every 4 */
static inline double tr_shp_fold(double u) { double w = u + 1; w -= 4 * floor(w / 4); return w < 2 ? w - 1 : 3 - w; }

static inline double tr_shp_bq(const double *b, const double *a, double *x1, double *y1, double x) {
  double y = b[0] * x + b[1] * x1[0] + b[2] * x1[1] - a[0] * y1[0] - a[1] * y1[1];
  x1[1] = x1[0]; x1[0] = x; y1[1] = y1[0]; y1[0] = y; return y;
}

/* the settings: type, Post, Drive (a gain), Tone (Hz), the key's frequency (Hz), the rate; n samples until the next look
 * (0: jump there, as at a voice's start) */
static inline void tr_shp_set(tr_shp *s, int on, int post, int type, double drive, double tone, double keyhz, double fs, int n) {
  double a = 1 - exp(-2 * TR_PI * tone / fs);
  s->on = on; s->post = post; s->type = type < 0 ? 0 : type > SH_SOFTK ? SH_SOFTK : type;
  if (n <= 0) { s->D = drive; s->a = a; s->dD = s->da = 0; }
  else { s->dD = (drive - s->D) / n; s->da = (a - s->a) / n; }
  if (s->type == SH_DIODK || s->type == SH_RECTK || s->type == SH_FOLDTK || s->type == SH_FOLDSK) {
    double g = 4.8 * log2((tone < 1 ? 1 : tone) / 639.1), A = pow(10, g / 40), f = 3 * keyhz, w, c, r, m, a0;
    f = f < 88 ? 88 : f > 39700 ? 39700 : f; if (f > 0.49 * fs) f = 0.49 * fs;
    w = 2 * TR_PI * f / fs; c = cos(w); r = sin(w) * sqrt(A) / 0.75; m = pow(2, g > 0 ? -g / 9 : -g / 18);
    a0 = (A + 1) - (A - 1) * c + r;
    s->tb[0] = m * A * ((A + 1) + (A - 1) * c + r) / a0; s->tb[1] = -2 * m * A * ((A - 1) + (A + 1) * c) / a0;
    s->tb[2] = m * A * ((A + 1) + (A - 1) * c - r) / a0;
    s->ta[0] = 2 * ((A - 1) - (A + 1) * c) / a0; s->ta[1] = ((A + 1) - (A - 1) * c - r) / a0;
  }
  if (s->type == SH_FOLDTK || s->type == SH_FOLDSK) {
    double f = 8 * keyhz, top = 8820 / (drive > 1 ? drive : 1), w, c, al, a0;
    if (f > top) f = top;
    if (f > 0.49 * fs) f = 0.49 * fs;
    w = 2 * TR_PI * f / fs; c = cos(w); al = sin(w) / 2; a0 = 1 + al;
    s->lb[0] = s->lb[2] = (1 - c) / 2 / a0; s->lb[1] = (1 - c) / a0; s->la[0] = -2 * c / a0; s->la[1] = (1 - al) / a0;
  }
}

static inline void tr_shp_reset(tr_shp *s) {
  s->s = s->h[0] = s->h[1] = 0;
  s->tx[0] = s->tx[1] = s->ty[0] = s->ty[1] = s->lx[0] = s->lx[1] = s->ly[0] = s->ly[1] = 0;
}

/* one sample, in the original's unit */
static inline double tr_shp_run0(tr_shp *s, double x) {
  double D = (s->D += s->dD), a = (s->a += s->da), y;
  switch (s->type) {
  case SH_DIODE: case SH_OTA: case SH_OPAMP: case SH_HALFRECT:
    s->s += a * (tr_shp_curve(s->type, D * x) - s->s); return s->s;
  case SH_DIODK: case SH_RECTK:
    return tr_shp_bq(s->tb, s->ta, s->tx, s->ty, tr_shp_curve(s->type, D * x));
  case SH_FOLDTK: case SH_FOLDSK: {
    double l = tr_shp_bq(s->lb, s->la, s->lx, s->ly, x), u = tr_shp_fold(D * l);
    if (s->type == SH_FOLDSK) { u *= 0.58; u = 2.6 * (u - u * u * u); }
    return tr_shp_bq(s->tb, s->ta, s->tx, s->ty, x - l + u); }
  default: {                    /* SoftK */
    double E = D + 0.0164, u = E * x;
    for (int k = 0; k < 2; k++) { double b = tr_shp_B(u); s->h[k] += a * (u - b - s->h[k]); u = b + s->h[k]; }
    y = u / E; return y; }
  }
}
static inline double tr_shp_run(tr_shp *s, double x) { return tr_shp_run0(s, x * LAW_SHP_IN) / LAW_SHP_IN; }

#endif
