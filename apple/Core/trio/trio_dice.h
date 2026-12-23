/* TRIO: the random sources Rand, MRand, VMRand, Noise and Drift (statement 51 of the Cypher2 spec).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * LAW dice (the code reader's answer to trio-lab `questions/cypher2-q9-random.md`, held by the reader against the lab's
 * `source` takes: every note it could read within 0.001, Drift's twelve within 0.0001, the Noise takes cancelled by
 * 31 to 35 dB). Nothing is drawn for each destination: every voice has five generators of its own (Drift, Rand, Noise,
 * MRand, VMRand), all set alike when the engine loads, so all voices draw the same row of numbers, each at its own
 * pace. A generator:
 * - a draw is (c >> 9) / 2^22 - 1, then c = c * 196314163 + 907633515; c starts at 4277009102 (as the LFOs' and the
 *   analogue noise's);
 * - a pink value takes two draws: w, into the slot numbered by how often its counter n divides by 2 (n starts at 1),
 *   the running sum taking w and giving back what the slot held, held to -4..4; then v, and the value is
 *   0.1 (sum + v);
 * - the mean of four draws held to -0.5..0.5, then a pink value held the same, is an "M pair" (MRand, VMRand).
 * What draws when is in trio.c (group_start, run, trio_load). */
#ifndef TRIO_DICE_H
#define TRIO_DICE_H

#define LAW_DICE_SEED 4277009102u
#define LAW_DRIFT_POLE 0.062831856      /* Drift moves toward its target by this share a second: 0.01 Hz */

typedef struct { unsigned c, n; double slot[16], sum; } tr_dice;

static inline void tr_dice_load(tr_dice *g) {
  g->c = LAW_DICE_SEED; g->n = 1; g->sum = 0;
  for (int i = 0; i < 16; i++) g->slot[i] = 0;
}
static inline double tr_dice_draw(tr_dice *g) {
  double u = (double)(g->c >> 9) / 4194304.0 - 1; g->c = g->c * 196314163u + 907633515u; return u;
}
static inline double tr_dice_pink(tr_dice *g) {
  double w = tr_dice_draw(g), v; unsigned n = g->n; int z = 0;
  while (n && !(n & 1)) { n >>= 1; z++; }
  z &= 15;
  g->sum += w - g->slot[z];
  if (g->sum > 4) g->sum = 4;
  if (g->sum < -4) g->sum = -4;
  g->slot[z] = w; g->n++;
  v = tr_dice_draw(g);
  return 0.1 * (g->sum + v);
}
/* an M pair, each -0.5..0.5 */
static inline void tr_dice_m(tr_dice *g, double *m1, double *m2) {
  double s = 0, p;
  for (int i = 0; i < 4; i++) s += tr_dice_draw(g);
  s /= 4; *m1 = s < -0.5 ? -0.5 : s > 0.5 ? 0.5 : s;
  p = tr_dice_pink(g); *m2 = p < -0.5 ? -0.5 : p > 0.5 ? 0.5 : p;
}
#endif
