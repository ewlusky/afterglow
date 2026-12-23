/* synth_down.h - from twice the host's rate to the host's: two samples in, one out.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * A half-band filter of two chains of all-passes, after R. Valenzuela and A. Constantinides, "Digital signal processing
 * schemes for efficient interpolation and decimation" (IEE Proc. G 130, 1983): eight coefficients, and 0.0465 of the
 * upper rate from where it lets all through to where it lets nothing: flat to 20.0 kHz and 104 dB down from 24.1 kHz on
 * for a host at 44.1 kHz, 21.8 and 26.2 kHz at 48. The coefficients follow from those two numbers by the paper's
 * elliptic formulas; test/synthtest.c measures what comes of them. It holds the sound back by 1.8 frames, near 20 kHz
 * by about 5. */
#ifndef SYNTH_DOWN_H
#define SYNTH_DOWN_H

#define DOWN_N 8
typedef struct { double x[DOWN_N], y[DOWN_N]; } down;
static const double DOWN_C[DOWN_N] = {
  0.037358376062309746, 0.13933870119659986, 0.28130536543865176, 0.43620995090558917,
  0.5844075475882383, 0.7170190883784874, 0.8345501081768917, 0.944292118423108 };

/* n all-passes, every other one in each of the two chains */
static inline __attribute__((always_inline)) void down_chains(const double *c, double *x, double *y, int n, double *one, double *other)
{
  double a = *one, b = *other;
  for (int i = 0; i < n; i += 2) {
    const double ya = c[i] * (a - y[i]) + x[i], yb = c[i + 1] * (b - y[i + 1]) + x[i + 1];
    x[i] = a; y[i] = a = ya;
    x[i + 1] = b; y[i + 1] = b = yb;
  }
  *one = a; *other = b;
}
static inline float down_run(down *d, float first, float second)
{
  double a = second, b = first;
  down_chains(DOWN_C, d->x, d->y, DOWN_N, &a, &b);
  return (float)(0.5 * (a + b));
}

/* 1 when what is left in it is nothing (under -180 dB) */
static inline int down_quiet(const down *d)
{
  for (int i = 0; i < DOWN_N; i++) if (d->x[i] > 1e-9 || d->x[i] < -1e-9 || d->y[i] > 1e-9 || d->y[i] < -1e-9) return 0;
  return 1;
}
#endif
