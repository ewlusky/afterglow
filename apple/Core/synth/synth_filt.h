/* synth_filt.h - the voice's filter. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * Drive first, one bend in front of the filter; then one of two circuits, each worked out without a delay in its loop:
 * the stages are trapezoidal integrators, and what goes round is solved for on every sample (V. Zavalishin, "The Art of
 * VA Filter Design", free to read; A. Simper's papers on the state-variable filter). So the cutoff may move as fast as it
 * likes, and a resonance sits where the cutoff says.
 *   LOW 24     a ladder: four one-pole stages in a row, the last one led back to the first through a bend of its own. A
 *              loud sound pushes the resonance aside, and a filter that sings holds itself. That bend has no memory and
 *              stands where the stages have smoothed the sound already: it turns no phase, so the tone it sings is in
 *              tune at any strength (a bend in every stage makes it go flat), and it makes next to no false tones.
 *   the others a state-variable filter. Its damping grows with the power of what rings in it, taken over about a turn:
 *              that holds it when it sings and keeps a loud note's resonance in bounds, and bends no wave.
 * One law for the resonance of both: at 0 % all their poles lie on one spot, near 97 % the peak grows without end, and
 * above that they sing, as loud as one oscillator. test/filttest.c has the marks this was held against.
 *
 * A bend makes overtones without end, and those over half the rate come back as false tones. So the drive does not bend
 * the samples but the line that runs through them, as its mean over the triangle of three samples: that is the second
 * divided difference of the bend integrated twice, and it leaves little of what would come back (S. Bilbao, F. Esqueda,
 * J. Parker, V. Valimaki, "Antiderivative antialiasing for memoryless nonlinearities", IEEE Signal Process. Lett. 24,
 * 2017). A mean of three takes the top along; nine taps give it back.
 * What goes in counts as much. Between 20 kHz and half its rate a voice has false tones that the way down to the host's
 * rate would take out; bent, they mix with the rest and land where one hears them. So a filter does not get the tone as
 * TILT makes it, which lifts that range too, but through thirteen taps that lift what is heard and press down what lies
 * above it (CLEAN): 30 dB fewer false tones at a drive of 12 dB.
 *
 * FOUR VOICES AT ONCE. In a filter each sample waits for the one before, so one voice leaves most of a processor idle:
 * four go through side by side, in a processor's own vectors (two of two numbers, on Intel's as on Apple's), for little
 * more than the price of one. No voice can tell what lies beside it: each number in a vector is worked out as if it were
 * alone, and where one of them has to go another way, both ways are worked out and each takes its own. */
#ifndef SYNTH_FILT_H
#define SYNTH_FILT_H
#include "synth_osc.h"

#define FILT_CEIL 4.0           /* what the bends level off at, a full oscillator being 1: with no drive they hardly bend */
#define FILT_FLAT 1.875         /* from here, in units of the ceiling, the bend is flat */
#define FILT_SING 0.97          /* the resonance from which it sings */
#define FILT_BASS 0.5           /* a ladder's low end sinks as its resonance rises, by 1 + k: so much of k is made good */
#define FILT_SOFT 1.0           /* the bend in the ladder's way back levels off at so much of the ceiling */
#define FILT_HOLD 1.28          /* how the other's damping grows with the ring's power, in units of the ceiling */
#define FILT_EASE 0.02          /* how fast that power is followed, against the cutoff */
#define FILT_SEED 1e-7          /* a hiss at -140 dB: a filter that sings needs something to begin with, and nothing ever
                                   dies away into the tiny numbers that make processors slow */
#define FILT_MOST 64            /* the longest stretch at once */
#define FILT_TAPS 8             /* the drive's memory (its nine taps) */
#define FILT_CUT_HZ 2.0         /* what a bent lopsided wave leaves standing is cut under this */

/* four numbers side by side, and what a comparison makes of them: all bits set, or none */
#define FILT_LANES 4
/* (always part of what calls them: then nothing is handed over by a rule that depends on the compiler's settings, which is
   what the warning is about) */
#define SIDE static inline __attribute__((always_inline))
#pragma GCC diagnostic ignored "-Wpsabi"
typedef double four __attribute__((vector_size(32)));
typedef int64_t four_if __attribute__((vector_size(32)));
typedef float four_f __attribute__((vector_size(16)));
typedef uint32_t four_u __attribute__((vector_size(16)));
typedef int32_t four_i __attribute__((vector_size(16)));
SIDE four four_pick(four_if m, four a, four b) { return (four)((m & (four_if)a) | (~m & (four_if)b)); }
SIDE int four_any(four_if m) { return ((m[0] | m[1]) | (m[2] | m[3])) != 0; }
SIDE four four_size(four v) { return (four)((four_if)v & INT64_MAX); }

/* One voice's filter, between two stretches. x1, x2, f1, d1, tap: the drive's two samples before, the last one's second
   integral, the last divided difference, what the taps hold; s: the stages; ring: the power of what rings in the
   state-variable filter; still: the part that stands, as the cut after it follows it */
typedef struct { double x1, x2, f1, d1, tap[FILT_TAPS], s[4], ring, still; uint32_t dice; } filt;

/* how a filter is set for a SYNTH_GRID: the ladder's way back or the other's damping, the gain into the bend (in units
   of its ceiling) and the gain behind the filter */
typedef struct { osc_line k, in, out; } filt_set;

/* The bend: slope 1 in the middle, (1 - (v / FLAT)^2)^2 further out, flat at 1 from FLAT on, where the curve, its slope and
   the slope's slope all meet. A polynomial: cheap, the same on every chip, and its integrals are known. */
static inline double filt_bend(double v)
{
  v = v > FILT_FLAT ? FILT_FLAT : v < -FILT_FLAT ? -FILT_FLAT : v;
  const double q = v * v * (1 / (FILT_FLAT * FILT_FLAT));
  return v * (1 - q * (2 / 3.0 - q * 0.2));
}
/* the same for four: u, what is left of v between the flat ends; q, its square, 1 there; the bend and its slope */
SIDE four bend_in(four v)
{
  const four end = { FILT_FLAT, FILT_FLAT, FILT_FLAT, FILT_FLAT };
  v = four_pick(v > end, end, v);
  return four_pick(v < -end, -end, v);
}
SIDE four bend_q(four u) { return u * u * (1 / (FILT_FLAT * FILT_FLAT)); }
SIDE four bend_at(four u, four q) { return u * (1 - q * (2 / 3.0 - q * 0.2)); }
SIDE four bend_slope(four q) { const four p = 1 - q; return p * p; }
/* the bend's integral, and that one's. d: how far v lies beyond the end, where the bend is 1 and they are a line and a parabola */
SIDE four bend_once(four u, four q, four d) { return u * u * (0.5 - q * (1 / 6.0 - q * (1 / 30.0))) + four_size(d); }
SIDE four bend_twice(four u, four q, four d)
{
  const four uu = u * u;
  return uu * u * (1 / 6.0 - q * (1 / 30.0 - q * (1 / 210.0))) + d * (uu * (0.5 - q * (1 / 6.0 - q * (1 / 30.0))) + 0.5 * four_size(d));
}

/* What a filter gets instead of TILT (synth_osc.h): 1 / (sin(x)/x)^6 up to 0.2268 of the voices' rate, within 0.019 dB,
   and from 0.38 on less than -23 dB of what a naive wave has there. The middle one first; they add up to 1. */
#define CLEAN_LAG 6
static const float CLEAN[CLEAN_LAG + 1] = { 0.8985686311350538f, 0.332376756504643f, -0.4192305571745772f, 0.12530516357597687f,
  0.058535557916051306f, -0.06750242008012707f, 0.02123118369050619f };
/* what gives back the top that the mean of three samples takes: 3 / (1 + 2 cos 2x), within 0.015 dB as far up */
#define FILT_TAP0 5.8623528323730145
#define FILT_TAP1 -3.6019690942129903
#define FILT_TAP2 1.5275449855556475
#define FILT_TAP3 -0.4079156096869603
#define FILT_TAP4 0.05116330215779552
#define FILT_NEAR 1e-3          /* samples closer than this are not divided by their distance */

/* a stretch of four voices' filters at work */
typedef struct { four x1, x2, f1, d1, s[4], ring, still; four_u dice; } filts;

/* one sample's mean (three samples too close to divide by: the bend at a third of their sum, where the middle of a
   triangle is) */
SIDE four filt_mean(filts *f, four x)
{
  const four u = bend_in(x), f0 = bend_twice(u, bend_q(u), x - u), step = x - f->x1, wide = x - f->x2;
  four d0 = (f0 - f->f1) / step, y;
  four_if near = four_size(step) < FILT_NEAR;
  if (four_any(near)) {
    const four m = 0.5 * (x + f->x1), n = bend_in(m), q = bend_q(n);
    d0 = four_pick(near, bend_once(n, q, m - n) + step * step * (1 / 24.0) * bend_slope(q), d0);
  }
  y = 2 * (d0 - f->d1) / wide;
  near = four_size(wide) < FILT_NEAR;
  if (four_any(near)) {
    const four m = 0.5 * (x + f->x2), off = m - f->x1, n = bend_in(m), q = bend_q(n), at = bend_in((x + f->x1 + f->x2) * (1 / 3.0));
    const four from = 2 / off * (bend_once(n, q, m - n) + (f->f1 - bend_twice(n, q, m - n)) / off);
    y = four_pick(near, four_pick(four_size(off) < FILT_NEAR, bend_at(at, bend_q(at)), from), y);
  }
  f->x2 = f->x1; f->x1 = x; f->f1 = f0; f->d1 = d0;
  return y;
}

/* resonance 0..1 to how far the poles are from singing: 1 at 0 %, 0 at FILT_SING, under 0 above it */
static inline double filt_far(double r)
{
  if (r >= FILT_SING) return (FILT_SING - r) / (1 - FILT_SING);
  return sm_exp2(1.6 * sm_log2(1 - r / FILT_SING));
}
/* the ladder's way back: 4 is where it sings (how far it goes past that sets how loud). The peak against the low end is as high as the other circuit's */
static inline double filt_ladder(double far) { return far <= 0 ? 4 - 0.036 * far : 4 - 10 * far / (1 + 1.5 * far); }
/* the other's damping, 1/Q */
static inline double filt_damp(double far) { return far <= 0 ? 0.04 * far : 2 * far; }

/* drive (a gain) to the gain behind the filter: a wave as high as one oscillator stays so high */
static inline double filt_tame(double drive) { return FILT_CEIL * filt_bend(1 / FILT_CEIL) / filt_bend(drive / FILT_CEIL); }

/* the tangent of half the angle a sample of a tone of f turns a sample, f up to 1/4 */
static inline double filt_tan(double f)
{
  return (double)sm_sine((uint32_t)(f * 2147483648.0)) / sm_sine((uint32_t)((f * 0.5 + 0.25) * 4294967296.0));
}

/* A filter as a note finds it: at rest, or, if it sings, ringing as high as it will (left to its hiss, a low one would
   take seconds). That is where the bend, or the damping, takes back just what the way back gives; for the ladder by the
   bend's describing function, 1 - 2 q / 3 (3/4) + q^2 / 5 (5/8). Its stages stand an eighth of a turn apart, each lower
   by root 2. */
static inline filt filt_rest(int type, double k, uint32_t dice)
{
  filt f = { .dice = dice };
  if (type == SYNTH_FILTER1_TYPE_LOW_24 && k > 4) {
    const double much = 1 - 4 / k, q = much * (2 + much), top = FILT_SOFT * FILT_FLAT * sm_root(q);
    f.s[0] = 2 * top; f.s[2] = f.s[3] = -top;
  } else if (type != SYNTH_FILTER1_TYPE_LOW_24 && k < 0) { f.ring = -k / FILT_HOLD; f.s[1] = sm_root(2 * f.ring); }
  return f;
}

/* what the ladder's sample needs of the cutoff and the way back: worked out anew only while one of them moves */
typedef struct { four b, G, GG, GGG, in, k, a, up, first; four_if more; int twice; } filt_steps;
SIDE filt_steps filt_ladder_steps(four b, four G, four k)
{
  const four GG = G * G, a = k * GG * GG, up = 1 + FILT_BASS * k;
  const four_if more = a > 0.003;
  return (filt_steps){ b, G, GG, GG * G, GG * GG * (1 / FILT_SOFT) * up, k * FILT_SOFT, a, up, 1 - a * (1 - a), more, four_any(more) };
}
/* The ladder, one sample. r: what the stages would give if nothing came in. z, the last one in units of its bend, solves
   z + a T(z) = c; T(z) is what goes back. The first guess is z as if nothing bent; a step along the bend's tangent gives z
   and T(z) both. (a is what comes round within one sample: next to nothing at most cutoffs, 0.25 at the highest, where a
   second step is taken.) */
SIDE four filt_low24(filts *f, const filt_steps *p, four x)
{
  four *s = f->s;
  const four r0 = p->b * s[0], r1 = p->G * r0 + p->b * s[1], r2 = p->G * r1 + p->b * s[2], r3 = p->G * r2 + p->b * s[3];
  const four c = p->in * x + r3 * (1 / FILT_SOFT);
  four z = c * p->first, u = bend_in(z), q = bend_q(u), t = bend_at(u, q), up = bend_slope(q);
  four step = (c - z - p->a * t) / (1 + p->a * up), back = t + up * step;
  if (p->twice) {
    z += step; u = bend_in(z); q = bend_q(u); t = bend_at(u, q); up = bend_slope(q);
    step = (c - z - p->a * t) / (1 + p->a * up);
    back = four_pick(p->more, t + up * step, back);
  }
  const four y = p->up * x - p->k * back;
  const four y0 = p->G * y + r0, y1 = p->GG * y + r1, y2 = p->GGG * y + r2, y3 = p->GG * (p->GG * y) + r3;
  s[0] = 2 * y0 - s[0]; s[1] = 2 * y1 - s[1]; s[2] = 2 * y2 - s[2]; s[3] = 2 * y3 - s[3];
  return y3;
}

/* the state-variable filter, one sample (G = g / (1 + g)) */
SIDE four filt_two(filts *f, four g, four G, four k, four x, int type)
{
  four *s = f->s;
  k += FILT_HOLD * f->ring;
  const four top = (x - (k + g) * s[0] - s[1]) / (1 + g * (k + g)), up = g * top, band = up + s[0], over = g * band, low = over + s[1];
  s[0] = band + up;
  s[1] = low + over;
  f->ring += 2 * FILT_EASE * G * (band * band - f->ring);
  switch (type) {
  case SYNTH_FILTER1_TYPE_LOW_12: return low;
  case SYNTH_FILTER1_TYPE_BAND: return band;
  case SYNTH_FILTER1_TYPE_HIGH: return top;
  default: return top + low;
  }
}

/* The next n samples of up to four voices (many), n up to FILT_MOST: x[v] into y[v], which may be the same. g, c: each
   one's cutoff and setting; so_far: how far the lines have come. */
static inline void filt_run(filt *const f[], int many, int type, const float *const x[], float *const y[], int n, int so_far,
  const osc_line g[], const filt_set *const c[], double cut)
{
  const int ladder = type == SYNTH_FILTER1_TYPE_LOW_24;
  static const float none[FILT_MOST] = { 0 };
  float waste[FILT_MOST];
  const float *in[FILT_LANES];
  float *out[FILT_LANES];
  four made[FILT_MOST + FILT_TAPS], g0, gd, k0, kd, in0, ind, out0, outd;
  filts w;
  int moves = 0;
  for (int v = 0; v < FILT_LANES; v++) {
    static const filt rest = { 0 };
    const filt *o = v < many ? f[v] : &rest;
    const osc_line at = v < many ? g[v] : g[0];
    const filt_set *set = v < many ? c[v] : c[0];
    in[v] = v < many ? x[v] : none; out[v] = v < many ? y[v] : waste;
    g0[v] = at.from; gd[v] = at.d;
    k0[v] = set->k.from; kd[v] = set->k.d; in0[v] = set->in.from; ind[v] = set->in.d; out0[v] = set->out.from; outd[v] = set->out.d;
    if (at.d != 0 || set->k.d != 0) moves = 1;
    w.x1[v] = o->x1; w.x2[v] = o->x2; w.f1[v] = o->f1; w.d1[v] = o->d1; w.ring[v] = o->ring; w.still[v] = o->still; w.dice[v] = o->dice;
    for (int i = 0; i < FILT_TAPS; i++) made[i][v] = o->tap[i];
    for (int i = 0; i < 4; i++) w.s[i][v] = o->s[i];
  }
  for (int i = 0; i < n; i++) {
    const four_f one = { in[0][i], in[1][i], in[2][i], in[3][i] };
    made[FILT_TAPS + i] = filt_mean(&w, __builtin_convertvector(one, four) * (in0 + ind * (double)(so_far + i + 1)));
  }
  four t = g0, k = k0, b = 1 / (1 + t), G = t * b;
  filt_steps p = filt_ladder_steps(b, G, k);
  for (int i = 0; i < n; i++) {
    if (moves) {
      const double at = so_far + i + 1;
      t = g0 + gd * at; k = k0 + kd * at;
      b = 1 / (1 + t); G = t * b;
      if (ladder) p = filt_ladder_steps(b, G, k);
    }
    w.dice ^= w.dice << 13; w.dice ^= w.dice >> 17; w.dice ^= w.dice << 5;
    const four *m = made + i + FILT_TAPS / 2;
    const four u = FILT_TAP4 * (m[-4] + m[4]) + FILT_TAP3 * (m[-3] + m[3]) + FILT_TAP2 * (m[-2] + m[2]) + FILT_TAP1 * (m[-1] + m[1]) + FILT_TAP0 * m[0]
      + __builtin_convertvector((four_i)w.dice, four) * (FILT_SEED / 2147483648.0);
    const four v = (ladder ? filt_low24(&w, &p, u) : filt_two(&w, t, G, k, u, type)) - w.still;
    w.still += v * cut;
    const four_f o = __builtin_convertvector(v * (out0 + outd * (double)(so_far + i + 1)), four_f);
    out[0][i] = o[0]; out[1][i] = o[1]; out[2][i] = o[2]; out[3][i] = o[3];
  }
  for (int v = 0; v < many; v++) {
    filt *o = f[v];
    o->x1 = w.x1[v]; o->x2 = w.x2[v]; o->f1 = w.f1[v]; o->d1 = w.d1[v]; o->ring = w.ring[v]; o->still = w.still[v]; o->dice = w.dice[v];
    for (int i = 0; i < FILT_TAPS; i++) o->tap[i] = made[n + i][v];
    for (int i = 0; i < 4; i++) o->s[i] = w.s[i][v];
  }
}
#endif
