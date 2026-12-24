/* TRIO: analogue noise, the hum and hiss that Level, Hum Hiss and Tone let into a voice (statement 50 of the Cypher2
 * spec).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * LAW dirt (the code reader's answer to trio-lab `questions/cypher2-q5-noise.md`, held by the reader against the lab's
 * 22 `dirt` takes: 0.0002 to 0.0003 % of the power left over with no oscillator, the saw's wander within 2 to 3 %).
 * Two signals L and R, one pair for every voice of the instrument, a value each step at the voice rate:
 * - hiss: one counter c, 4277009102 at the load and never set back; a draw is (c >> 9) / 2^22 - 1, then
 *   c = c * 196314163 + 907633515; two draws a step, u1 then u2; with k = 0.8 Bal (1.6 - Tone) 0.04 the left hiss is
 *   k u1, the right -k u2;
 * - hum: a counter p, up by 60 Hz of a turn before each step, set back to 0 at the start of every block (the
 *   original's own slip: what is heard is a buzz at the block rate, no 60 Hz at all); q = min(p, 1 - p),
 *   t = 1.5 (q - 0.25), h = 0.1 (t + t^3); a 1-pole low-pass at 5 kHz and two 1-pole low cuts at 40 Hz, all three
 *   running on over the blocks; times 0.6 (1 + 2 Tone) (2 - 2 Bal), the same on both sides;
 * - each side 0.35 (hum + its hiss) through a high shelf (the cookbook form, Q 0.75) at 4000 Bal + 200 Hz, its gain
 *   24 (Tone - 0.5) dB: Tone is a tilt, flat at 50 %.
 * The 60 Hz switch does nothing (statement 12). A voice takes m = (Level / 2)^3 of them, worked out once a block: into
 * its oscillators' pitch, their output and its amp (trio.c, voice_sound). At the 10 % most presets have that is 112 dB
 * under a full oscillator; at 100 % 52 dB. It goes into the Jpt filter too (statement 10; cypher2-q13 statement 8,
 * trio_filter.h LAW jpt ladder), where, never let under LAW_DIRT_FLOOR, it is what starts a ring in silence; the
 * other filters take none (70 dB and more under the wave there at the most any preset sets, 80.6 %). */
#ifndef TRIO_DIRT_H
#define TRIO_DIRT_H
#include "trio_move.h"
#include "trio_shaper.h"

#define LAW_DIRT_SEED 4277009102u
#define LAW_DIRT_HZ 3528.0              /* the oscillators' pitch moves by this times m L, in hertz (0.04 a step) */
#define LAW_DIRT_KEEP 0.001             /* a quiet voice with a share m under this (Level 20 %) lets the noise in ... */
#define LAW_DIRT_FLOOR 1e-14           /* the least share m a voice takes, at Level 0 % too (cypher2-q13 statement 8) */
#define LAW_DIRT_TAIL 0.0506            /* ... for this long after it went quiet (s, fitted on one take); with more, for good */

typedef struct {
  unsigned c;                   /* the hiss's counter */
  double p, dp;                 /* the hum's counter and its step */
  double lp, s1, s2, c5, c40;   /* the hum's low-pass and two low cuts, and their steps */
  double k, hg;                 /* the hiss's and the hum's sizes */
  double b[3], a[2], x[2][2], y[2][2];    /* the tilt, and each side's last two in and out */
} tr_dirt;

/* the counter and every state from the start, as when the engine loads */
static inline void tr_dirt_load(tr_dirt *d) {
  d->c = LAW_DIRT_SEED; d->p = 0; d->lp = d->s1 = d->s2 = 0; memset(d->x, 0, sizeof d->x); memset(d->y, 0, sizeof d->y);
}
/* Hum Hiss and Tone (0..1, shared by every voice), at the voice rate fs */
static inline void tr_dirt_set(tr_dirt *d, double bal, double tone, double fs) {
  double g = 24 * (tone - 0.5), A = pow(10, g / 40), f = 4000 * bal + 200, w, c, r, a0;
  d->dp = 60 / fs; d->c5 = 1 - exp(-2 * TR_PI * 5000 / fs); d->c40 = 1 - exp(-2 * TR_PI * 40 / fs);
  d->k = 0.8 * bal * (1.6 - tone) * 0.04; d->hg = 0.6 * (1 + 2 * tone) * (2 - 2 * bal);
  if (f > 0.49 * fs) f = 0.49 * fs;
  w = 2 * TR_PI * f / fs; c = cos(w); r = sin(w) * sqrt(A) / 0.75; a0 = (A + 1) - (A - 1) * c + r;
  d->b[0] = A * ((A + 1) + (A - 1) * c + r) / a0; d->b[1] = -2 * A * ((A - 1) + (A + 1) * c) / a0;
  d->b[2] = A * ((A + 1) + (A - 1) * c - r) / a0;
  d->a[0] = 2 * ((A - 1) - (A + 1) * c) / a0; d->a[1] = ((A + 1) - (A - 1) * c - r) / a0;
}
static inline void tr_dirt_block(tr_dirt *d) { d->p = 0; }      /* a block starts */
static inline double tr_dirt_draw(tr_dirt *d) {
  double u = (double)(d->c >> 9) / 4194304.0 - 1; d->c = d->c * 196314163u + 907633515u; return u;
}
/* one step: L and R */
static inline void tr_dirt_step(tr_dirt *d, double *L, double *R) {
  double u1 = tr_dirt_draw(d), u2 = tr_dirt_draw(d), q, t, h, o;
  d->p += d->dp; q = d->p < 1 - d->p ? d->p : 1 - d->p; t = 1.5 * (q - 0.25); h = 0.1 * (t + t * t * t);
  d->lp += d->c5 * (h - d->lp);
  o = d->lp - d->s1; d->s1 += d->c40 * o;
  o = o - d->s2; d->s2 += d->c40 * o;
  h = o * d->hg;
  *L = tr_shp_bq(d->b, d->a, d->x[0], d->y[0], 0.35 * (h + d->k * u1));
  *R = tr_shp_bq(d->b, d->a, d->x[1], d->y[1], 0.35 * (h - d->k * u2));
}

/* LAW dirt amp (statement 5): the amp takes u = c a (1 + m N) x + 4 c m N into the comb's bend and gives P(u) / c: the
 * noise comes in after the amp's own gain, so a quiet Amp lets it stand out and the amp envelope does not fade it. c is
 * the amp's scale, LAW_AMP_IN (trio.c: 0.05 in TRIO's unit, as measured). With c = 0.025 this is the reader's
 * u = 0.05 a (1 + m N) x + 0.1 m N in a unit of half ours, and gives the reader's numbers; whatever c, the noise stays
 * 4 m N against a full oscillator of 1, the lab's `dirt` takes. mN = m times this side's L or R. */
static inline double tr_dirt_amp(double a, double x, double mN, double c) { return tr_comb_P(c * a * (1 + mN) * x + 4 * c * mN) / c; }

#endif
