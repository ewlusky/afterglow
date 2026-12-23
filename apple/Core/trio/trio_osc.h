/* trio_osc.h - one oscillator of TRIO: a wave made of straight pieces, run forwards or backwards, with every jump and
 * every corner rounded so that nothing folds back.
 *
 * LAW rounding (measured, noisier-handoff engines/cypher2-spec.md statement 6): the instrument works its voices out at
 * twice the output rate, and every overtone of its saw, square and triangle stands lower than the ideal wave's by the
 * sixth power of sin(x)/x, x = pi f / that rate, with nothing folded back around it (below -125 dB). That is an ideal
 * wave smoothed by six running means of one sample each, which is a step spread over six samples by a spline of the
 * fifth degree. So a jump of height a at time 0 adds, to the six samples around it, a times (S(t) - step(t)), with
 * S the running sum of that spline: S(t) = (u^6 - 6 (u-1)^6 + 15 (u-2)^6) / 720 for u = t + 3 up to 3, and
 * 1 - S(-t) after. A corner (a change of slope) adds the running sum of that, with seventh powers over 5040.
 * The method is the rounded step of Valimaki, Pekonen and Nam (J. Acoust. Soc. Am. 131, 2012), one order higher.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#ifndef TRIO_OSC_H
#define TRIO_OSC_H
#include "trio_int.h"

#define TR_OS 2                 /* voices run at twice the output rate */
#define TR_BZ 3                 /* samples of rounding on each side of a jump */
#define TR_LAG 2                /* a sample is final this many steps after it was made (the last jump that reaches it) */
#define TR_RING 16
#define TR_SEGS 4

static inline double tr_step6(double u) {               /* u in 0..3: the spline's running sum up to u - 3 */
  double a = u * u * u, b, c; a *= a;
  if (u > 1) { b = u - 1; b = b * b * b; a -= 6 * b * b; }
  if (u > 2) { c = u - 2; c = c * c * c; a += 15 * c * c; }
  return a * (1.0 / 720);
}
static inline double tr_corner6(double u) {             /* the running sum of that */
  double u2 = u * u, a = u2 * u2 * u2 * u, b, c;
  if (u > 1) { b = u - 1; c = b * b; a -= 6 * c * c * c * b; }
  if (u > 2) { b = u - 2; c = b * b; a += 15 * c * c * c * b; }
  return a * (1.0 / 5040);
}
/* a jump of height a. i: the first sample at or after it; f: how long before that sample it happened (0 <= f < 1) */
static inline void tr_blep(float *ring, int i, double f, double a) {
  for (int j = 0; j < 2 * TR_BZ; j++) {
    double t = f + j - TR_BZ, r = tr_step6(TR_BZ - fabs(t));
    ring[(i - TR_BZ + j) & (TR_RING - 1)] += (float)(t < 0 ? a * r : -a * r);
  }
}
/* a change of slope by a (per sample) */
static inline void tr_blamp(float *ring, int i, double f, double a) {
  for (int j = 0; j < 2 * TR_BZ; j++) {
    double t = f + j - TR_BZ;
    ring[(i - TR_BZ + j) & (TR_RING - 1)] += (float)(a * tr_corner6(TR_BZ - fabs(t)));
  }
}

/* ---- the wave: up to four straight pieces over one turn ---- */
typedef struct { int n; double b[TR_SEGS + 1], v[TR_SEGS], s[TR_SEGS]; } tr_wave;      /* piece k: from b[k], value v[k] there, slope s[k] a turn */
static inline double tr_wave_at(const tr_wave *w, int k, double p) { return w->v[k] + w->s[k] * (p - w->b[k]); }
static inline int tr_wave_seg(const tr_wave *w, double p) { int k = w->n - 1; while (k > 0 && p < w->b[k]) k--; return k; }

/* LAW wave (statement 11; measured on `osc/triangle wave 0` to `98`, every 5 %, by fitting jumps and corners to the
 * overtones: what is left is 40 to 58 dB under the original). In the units where the saw at 50 % runs -1 to 1:
 *   0 to 50 %: a triangle whose fall turns into a jump. With j = 2 x Wave, the wave rises from -1 to 1, drops by 2j and
 *     falls the rest, 2 - 2j, at the same slope as it rose; so the top stands at 1/(2 - j) of the turn
 *     (0 %: a triangle, 25 %: a drop of 1 at two thirds of the turn, 50 %: a saw).
 *   50 to 100 %: a saws less one saw set d of a turn later, a = 3 - 2 Wave, d = 2 Wave - 1: the main drop of 2a at the
 *     turn's start, a jump up of 2 at 1 - d, the slope 2 (a - 1) between (75 %: the square with slanted tops,
 *     100 %: nothing at all, the two saws cancel). */
static inline void tr_wave_set(tr_wave *w, double wave) {
  if (wave < 0) wave = 0;
  if (wave > 1) wave = 1;
  if (wave <= 0.5) {
    double j = 2 * wave, top = 1 / (2 - j);             /* where the top is */
    if (j > 0.9999) { w->n = 1; w->b[0] = 0; w->b[1] = 1; w->v[0] = -1; w->s[0] = 2; return; }
    w->n = 2; w->b[0] = 0; w->b[1] = top; w->b[2] = 1;
    w->v[0] = -1; w->s[0] = 2 / top; w->v[1] = 1 - 2 * j; w->s[1] = -2 / top;
  } else {
    double a = 3 - 2 * wave, c = 1, d = 2 * wave - 1;  /* a saws less c saws set d of a turn later */
    if (d > 0.99999) { w->n = 1; w->b[0] = 0; w->b[1] = 1; w->v[0] = 0; w->s[0] = 0; return; }
    /* a (2p - 1) - c (2 frac(p + d) - 1): the second saw jumps down where p + d passes 1, which lifts the sum by 2c */
    w->n = 2; w->b[0] = 0; w->b[1] = 1 - d; w->b[2] = 1;
    w->v[0] = -a - c * (2 * d - 1); w->s[0] = 2 * (a - c);
    w->v[1] = a * (2 * (1 - d) - 1) + c; w->s[1] = 2 * (a - c);
  }
}

/* LAW sine (statement 12, measured): with Sine on the triangle is bent to a near sine, x - c x^3 made to reach 1 at 1.
 * c = 0.323 puts its odd overtones 35.9, 50.3, 58.6 and 64.2 dB under the first, where the original's stand 35.8, 50.3,
 * 58.9 and 65.0 (`osc/sine wave 0`), and its first overtone where the original's is (to 0.03 dB; amp/env takes). */
#define LAW_SINE_C 0.323
static inline double tr_sine_bend(double x) { return x * (1 - LAW_SINE_C * x * x) * (1 / (1 - LAW_SINE_C)); }

/* ---- one oscillator ---- */
typedef struct {
  double p;                     /* where in its turn, 0..1 */
  float raw[TR_RING];           /* its wave, rounded: sample i is final once step i + TR_LAG is done */
  float held;                   /* what it last took of its neighbour (Blend below the middle) */
  float hold[TR_RING];          /* that, rounded at each new taking */
  int wrapped; double wrap_f;   /* in the last step it began a new turn, this long before the next sample */
} tr_osc;

/* One step of one oscillator: writes the wave's value at sample i into raw[i], moves on by inc of a turn (either way),
 * and rounds every jump and corner it passes. sync_f >= 0: the master began a new turn that long before sample i + 1,
 * and this oscillator's place is scaled by 1 - sync there. take: what to hold when it begins a new turn. */
static inline void tr_osc_step(tr_osc *o, const tr_wave *w, int i, double inc, double sync_f, double sync, float take) {
  double p = o->p, t = 0;
  int k = tr_wave_seg(w, p), guard, m = TR_RING - 1;
  o->raw[i & m] += (float)tr_wave_at(w, k, p);
  o->hold[i & m] += o->held;
  o->wrapped = 0;
  if (inc > 0.999) inc = 0.999;
  if (inc < -0.999) inc = -0.999;
  for (guard = 0; guard < 12; guard++) {
    double tb = 1e30, ts = 1e30, te, f;
    if (inc > 0) tb = (w->b[k + 1] - p) / inc; else if (inc < 0) tb = (w->b[k] - p) / inc;
    if (sync_f >= 0) { ts = (1 - sync_f) - t; if (ts < 0) ts = 1e30; }
    te = tb < ts ? tb : ts;
    if (t + te >= 1) { p += inc * (1 - t); break; }
    t += te; p += inc * te;
    f = 1 - t; if (f < 0) f = 0; if (f >= 1) f = 0.999999;
    if (ts <= tb) {                                     /* the master comes round */
      /* LAW sync (statement 16, measured on `sync/osc 2 R hm sync N`: 2.7 hm at 25 % repeats every 7 turns of the
       * master, at 50 % every 2, at 75 % every turn, as only this rule does): the slave's place in its turn is scaled
       * towards its start by the amount, so 100 % is a hard sync and less pulls it only part of the way */
      double np = p * (1 - sync); int k2 = tr_wave_seg(w, np);
      sync_f = -1;
      tr_blep(o->raw, i + 1, f, tr_wave_at(w, k2, np) - tr_wave_at(w, k, p));
      tr_blamp(o->raw, i + 1, f, (w->s[k2] - w->s[k]) * inc);
      p = np; k = k2;
    } else if (inc > 0) {                               /* forwards over the end of piece k */
      int k2 = k + 1 < w->n ? k + 1 : 0; double at = k + 1 < w->n ? w->b[k + 1] : 0;
      tr_blep(o->raw, i + 1, f, w->v[k2] - tr_wave_at(w, k, w->b[k + 1]));
      tr_blamp(o->raw, i + 1, f, (w->s[k2] - w->s[k]) * inc);
      if (k2 == 0) { o->wrapped = 1; o->wrap_f = f; tr_blep(o->hold, i + 1, f, take - o->held); o->held = take; }
      p = at; k = k2;
    } else {                                            /* backwards over its start */
      int k2 = k > 0 ? k - 1 : w->n - 1; double at = k > 0 ? w->b[k] : 1;
      tr_blep(o->raw, i + 1, f, tr_wave_at(w, k2, at) - w->v[k]);
      tr_blamp(o->raw, i + 1, f, (w->s[k2] - w->s[k]) * inc);
      p = at - 1e-12; k = k2;
    }
  }
  if (p >= 1) p -= 1;
  if (p < 0) p += 1;
  o->p = p;
}
/* the finished sample of step i - TR_LAG, and room made for sample i - TR_LAG + TR_RING */
static inline float tr_osc_raw(tr_osc *o, int i) { int j = (i - TR_LAG) & (TR_RING - 1); float x = o->raw[j]; o->raw[j] = 0; return x; }
static inline float tr_osc_hold(tr_osc *o, int i) { int j = (i - TR_LAG) & (TR_RING - 1); float x = o->hold[j]; o->hold[j] = 0; return x; }
#endif
