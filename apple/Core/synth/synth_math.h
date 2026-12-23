/* synth_math.h - the little maths the synth needs, its own: libm gives other last bits on a Mac, on Linux and on
 * Windows, and SynthCore's sound is the same everywhere. Held against libm in test/synthtest.c.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#ifndef SYNTH_MATH_H
#define SYNTH_MATH_H
#include <stdint.h>
#include <string.h>

static inline double sm_from_bits(uint64_t u) { double d; memcpy(&d, &u, sizeof d); return d; }
static inline uint64_t sm_to_bits(double d) { uint64_t u; memcpy(&u, &d, sizeof u); return u; }

/* 2 to the x, |x| up to 1000: the whole part goes into the exponent, the rest (-1/2..1/2) through the series of e^x */
static inline double sm_exp2(double x)
{
  if (x > 1000) x = 1000;
  if (x < -1000) x = -1000;
  const int64_t n = (int64_t)(x < 0 ? x - 0.5 : x + 0.5);
  const double t = (x - (double)n) * 0.693147180559945309417;
  double p = 1.0 / 39916800;
  p = p * t + 1.0 / 3628800; p = p * t + 1.0 / 362880; p = p * t + 1.0 / 40320; p = p * t + 1.0 / 5040; p = p * t + 1.0 / 720;
  p = p * t + 1.0 / 120; p = p * t + 1.0 / 24; p = p * t + 1.0 / 6; p = p * t + 0.5; p = p * t + 1; p = p * t + 1;
  return p * sm_from_bits((uint64_t)(n + 1023) << 52);
}

/* the logarithm to base 2 of an x over 0 (a normal number) */
static inline double sm_log2(double x)
{
  uint64_t u = sm_to_bits(x);
  int64_t e = (int64_t)(u >> 52) - 1023;
  double m = sm_from_bits((u & 0xFFFFFFFFFFFFFull) | 0x3FF0000000000000ull);
  if (m > 1.41421356237309504880) { m *= 0.5; e++; }
  const double z = (m - 1) / (m + 1), q = z * z;
  double p = 1.0 / 19;
  p = p * q + 1.0 / 17; p = p * q + 1.0 / 15; p = p * q + 1.0 / 13; p = p * q + 1.0 / 11; p = p * q + 1.0 / 9;
  p = p * q + 1.0 / 7; p = p * q + 1.0 / 5; p = p * q + 1.0 / 3; p = p * q + 1;
  return (double)e + 2 * z * p * 1.44269504088896340736;
}

/* the square root of an x over 0 (the processor has one, but a compiler may ask the system for it) */
static inline double sm_root(double x) { return sm_exp2(0.5 * sm_log2(x)); }

/* the sine of a turn's fraction, the turn being 2^32: a phase that wraps by itself and never drifts */
static inline float sm_sine(uint32_t phase)
{
  /* -1/2..1/2 of a turn, folded to -1/4..1/4 */
  double x = (double)(int32_t)phase * (1.0 / 4294967296.0);
  if (x > 0.25) x = 0.5 - x;
  if (x < -0.25) x = -0.5 - x;
  const double t = x * 6.28318530717958647693, q = t * t;
  double p = 1.0 / 6227020800.0;
  p = p * q - 1.0 / 39916800; p = p * q + 1.0 / 362880; p = p * q - 1.0 / 5040; p = p * q + 1.0 / 120; p = p * q - 1.0 / 6;
  return (float)(t + t * q * p);
}

/* 1 when v is a number and no infinity (a compiler told to be quick with floats must not think this away) */
static inline int sm_sane(float v)
{
  uint32_t u; memcpy(&u, &v, sizeof u);
  return (u & 0x7F800000u) != 0x7F800000u;
}
#endif
