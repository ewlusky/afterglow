/* synth_osc.h - one oscillator: a wave made of straight pieces whose jumps and corners are rounded, so that nothing
 * folds back into what is heard. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * How it is made clean. A voice runs at twice the host's rate (synth_int.h). There a wave is worked out as it is on
 * paper, and around each jump six samples are moved onto a rounded one: the jump as it looks after a B-spline of the
 * fifth degree, which is a sixfold running mean, has gone over it. Such a mean leaves sin(x)/x to the sixth power of
 * every overtone, so what would fold back to 20 kHz arrives 70 dB down on top of what the overtone has lost by being
 * high, and at 10 kHz 112 dB. It takes the top along: 3.8 dB at 20 kHz. That is given back by five fixed taps over the
 * voice's whole tone (TILT). A corner is rounded by the running sum of the same curve.
 * The method is published: V. Valimaki, J. Pekonen, J. Nam, "Perceptually informed synthesis of bandlimited classical
 * waveforms using integrated polynomial interpolation" (J. Acoust. Soc. Am. 131, 2012); that a spline can be tilted
 * back: J. Pekonen et al., "Optimized polynomial spline basis function design ..." (IEEE Signal Process. Lett. 19, 2012).
 * test/osctest.c holds each wave against its Fourier series and against the mean itself, worked out the long way.
 *
 * "Sync" is a saw that runs `w` times as fast as the note and is begun anew with every turn of it: jumps like all the others.
 * The waves that are kept as forms (synth_wave.h) are none of the shapes in here.
 *
 * Every wave begins at nothing and goes up, its first overtone in step with the others', so two of them never cancel;
 * and none has a constant part, however narrow it is: a filter that is driven must not lean to one side. */
#ifndef SYNTH_OSC_H
#define SYNTH_OSC_H
#include "synth_math.h"

#define OSC_LAG 3               /* a sample is final once this many more have been made */
#define OSC_CARRY 5             /* and so many are begun when a stretch of them ends */

/* at: where in its turn it stands, 0..1; step: what that moves by, a sample; e: the samples that are begun */
typedef struct { double at, step, dstep; float e[OSC_CARRY]; int shape; } osc;

/* the smoothed step from 0 to 1, u samples after it began to rise, for its first half (0..3); the second is its mirror */
static inline double osc_s(double u)
{
  double a = u * u * u, r = a * a;
  if (u > 1) { a = (u - 1) * (u - 1) * (u - 1); r -= 6 * a * a; }
  if (u > 2) { a = (u - 2) * (u - 2) * (u - 2); r += 15 * a * a; }
  return r * (1.0 / 720);
}
/* and its running sum: the smoothed corner */
static inline double osc_c(double u)
{
  double a = u * u * u, r = a * a * u;
  if (u > 1) { a = (u - 1) * (u - 1) * (u - 1); r -= 6 * a * a * (u - 1); }
  if (u > 2) { a = (u - 2) * (u - 2) * (u - 2); r += 15 * a * a * (u - 2); }
  return r * (1.0 / 5040);
}
/* a jump by a, f of a sample (0 to 1) before the one that belongs at e[OSC_LAG] */
static inline void osc_jump(float *e, double f, double a)
{
  for (int j = 0; j < 3; j++) e[j] += (float)(a * osc_s(f + j));
  for (int j = 3; j < 6; j++) e[j] -= (float)(a * osc_s(6 - f - j));
}
/* the slope changes there by a (a sample) */
static inline void osc_corner(float *e, double f, double a)
{
  for (int j = 0; j < 3; j++) e[j] += (float)(a * osc_c(f + j));
  for (int j = 3; j < 6; j++) e[j] += (float)(a * osc_c(6 - f - j));
}

/* a saw at any time q >= 0 */
static inline double osc_saw(double q) { q -= (double)(int64_t)q; return q < 0.5 ? 2 * q : 2 * q - 2; }
/* what is left standing of one that is broken off after w turns */
static inline double osc_lean(double w) { double z = w - (double)(int64_t)w; if (z >= 0.5) z = 1 - z; return z * z / w; }

/* the wave on paper, p 0..1 of a turn, w the width 0..1; for Sync, how often the saw runs in it, 1 or more */
static inline double osc_wave(int shape, double p, double w)
{
  switch (shape) {
  case SYNTH_OSC1_SHAPE_SINE: return sm_sine((uint32_t)(p * 4294967296.0));
  case SYNTH_OSC1_SHAPE_TRIANGLE:
    if (p < w * 0.5) return 2 * p / w;
    return p < 1 - w * 0.5 ? (1 - 2 * p) / (1 - w) : 2 * (p - 1) / w;
  case SYNTH_OSC1_SHAPE_SAW: return p < 0.5 ? 2 * p : 2 * p - 2;
  case SYNTH_OSC1_SHAPE_PULSE: return p < w ? 2 - 2 * w : -2 * w;
  case SYNTH_OSC1_SHAPE_SYNC: return osc_saw(w * p) - osc_lean(w);
  default: return 0;                                    /* (the forms: their mean smooths where they begin and end) */
  }
}

/* and as it goes into the voice's tone: a sine is made smaller beforehand by what the taps will add (high) */
static inline double osc_sent(int shape, double p, double w, double high)
{
  const double y = osc_wave(shape, p, w);
  return shape == SYNTH_OSC1_SHAPE_SINE ? y * high : y;
}

/* The wave goes from p0 to p1 (not yet brought back into 0..1) while a mark on it goes from m0 to m1. 1: the wave has
   passed the mark, -1: the mark has passed the wave; *f: how much of the sample was left then. */
static inline int osc_pass(double p0, double p1, double m0, double m1, double *f)
{
  const double d0 = p0 - m0, d1 = p1 - m1;
  if ((d0 < 0) == (d1 < 0)) return 0;
  *f = d1 / (d1 - d0);
  return d0 < 0 ? 1 : -1;
}

/* how much a triangle's slope changes at its top and at its foot, a sample: it goes up by 2 / w a turn and down by
   2 / (1 - w), and a width on its way (dw a sample) adds its share */
static inline double osc_turn(double w, double step, double dw) { return (2 * step + dw) / (w * (1 - w)); }

/* Sync's saw goes from q0 to q1 of its turns while the sample goes from t0 to t1 of its length: it falls half way through
   each turn (and is lifted again if it is pulled back over that) */
static inline void osc_teeth(float *e, double q0, double q1, double t0, double t1)
{
  const int64_t a = (int64_t)(q0 + 0.5), b = (int64_t)(q1 + 0.5);
  for (int64_t k = a; k < b; k++) osc_jump(e, 1 - (t0 + (t1 - t0) * ((double)k + 0.5 - q0) / (q1 - q0)), -2);
  for (int64_t k = b; k < a; k++) osc_jump(e, 1 - (t0 + (t1 - t0) * ((double)k + 0.5 - q0) / (q1 - q0)), 2);
}

/* something that moves in a line: where it stood when the line began, and by how much it moves a sample */
typedef struct { double from, d; } osc_line;
/* what an oscillator is told of: its width, the height of its sine, how fast Sync's saw runs; and for the forms how far they
   have morphed (0..1) and the octave of the note's pitch */
typedef struct { osc_line width, sine, ratio, far, octave; } osc_lines;
static inline double osc_on(const osc_line *l, int k) { return l->from + l->d * k; }

/* another shape under a sounding note: the wave jumps from one to the other where the last sample stood, a whole one before
   the next, and that jump, as high as it is in the tone, is rounded too */
static inline void osc_change(osc *o, int shape, float *e, int so_far, const osc_lines *l)
{
  if (shape == o->shape) return;
  const double high = osc_on(&l->sine, so_far), width = osc_on(&l->width, so_far), ratio = osc_on(&l->ratio, so_far);
  osc_jump(e, 1, osc_sent(shape, o->at, shape == SYNTH_OSC1_SHAPE_SYNC ? ratio : width, high) - osc_sent(o->shape, o->at, o->shape == SYNTH_OSC1_SHAPE_SYNC ? ratio : width, high));
  o->shape = shape;
}

/* The next n samples (n > 0) are added to e, which begins with o->e and has room for n + OSC_CARRY; e[0] .. e[n - 1] are
   final after that. so_far: how far the lines of the width and of a sine's height have come. (Each sample asks for its
   place on the line anew: added up step by step it would come out a last bit different when the stretch is cut.) */
__attribute__((always_inline)) static inline void osc_run_as(const int shape, osc *o, float *e, int n, int so_far, const osc_lines *l)
{
  double at = o->at, step = o->step, f;
  const osc_line width = shape == SYNTH_OSC1_SHAPE_SYNC ? l->ratio : l->width, sine = l->sine;
  for (int i = 0; i < n; i++, step += o->dstep) {
    double to = at + step;
    const double w0 = width.from + width.d * (so_far + i), w1 = width.from + width.d * (so_far + i + 1);
    switch (shape) {
    case SYNTH_OSC1_SHAPE_SAW:
      if (osc_pass(at, to, 0.5, 0.5, &f) || osc_pass(at, to, 1.5, 1.5, &f)) osc_jump(e + i, f, -2);
      break;
    case SYNTH_OSC1_SHAPE_PULSE: {
      int way = osc_pass(at, to, w0, w1, &f);
      if (way) osc_jump(e + i, f, -2 * way);
      if (to >= 1) {
        osc_jump(e + i, (to - 1) / step, 2);
        if (osc_pass(at, to, 1 + w0, 1 + w1, &f)) osc_jump(e + i, f, -2);
      }
      break;
    }
    case SYNTH_OSC1_SHAPE_TRIANGLE:
      for (int k = 0; k < (to < 1 ? 1 : 2); k++) {          /* (the next turn's corners all lie beyond 1) */
        int way = osc_pass(at, to, k + w0 * 0.5, k + w1 * 0.5, &f);
        if (way) osc_corner(e + i, f, -way * osc_turn(w1 - width.d * f, step, -width.d));
        way = osc_pass(at, to, k + 1 - w0 * 0.5, k + 1 - w1 * 0.5, &f);
        if (way) osc_corner(e + i, f, way * osc_turn(w1 - width.d * f, step, width.d));
      }
      break;
    case SYNTH_OSC1_SHAPE_SYNC:
      if (to < 1) osc_teeth(e + i, w0 * at, w1 * to, 0, 1);
      else {                                            /* (the note's turn is over within this sample) */
        const double t = (1 - at) / step, w = w0 + (w1 - w0) * t;
        osc_teeth(e + i, w0 * at, w, 0, t);
        osc_jump(e + i, 1 - t, -osc_saw(w));
        if (w1 != w0) osc_corner(e + i, 1 - t, -2 * (w1 - w0));   /* (being pulled bent it the more the longer it had run) */
        osc_teeth(e + i, 0, w1 * (to - 1), t, 1);
      }
      break;
    default: break;
    }
    if (to >= 1) to -= 1;
    e[i + OSC_LAG] += (float)osc_sent(shape, to, w1, sine.from + sine.d * (so_far + i + 1));
    at = to;
  }
  o->at = at;
  o->step = step;
  for (int i = 0; i < OSC_CARRY; i++) o->e[i] = e[n + i];
}
/* (a loop for each shape, so that it is asked for once and not at every sample) */
static inline void osc_run(osc *o, int shape, float *e, int n, int so_far, const osc_lines *l)
{
  osc_change(o, shape, e, so_far, l);
  switch (shape) {
  case SYNTH_OSC1_SHAPE_SINE: osc_run_as(SYNTH_OSC1_SHAPE_SINE, o, e, n, so_far, l); break;
  case SYNTH_OSC1_SHAPE_TRIANGLE: osc_run_as(SYNTH_OSC1_SHAPE_TRIANGLE, o, e, n, so_far, l); break;
  case SYNTH_OSC1_SHAPE_SAW: osc_run_as(SYNTH_OSC1_SHAPE_SAW, o, e, n, so_far, l); break;
  case SYNTH_OSC1_SHAPE_PULSE: osc_run_as(SYNTH_OSC1_SHAPE_PULSE, o, e, n, so_far, l); break;
  default: osc_run_as(SYNTH_OSC1_SHAPE_SYNC, o, e, n, so_far, l); break;
  }
}

/* nobody hears it: it only goes on turning */
static inline void osc_rest(osc *o, int shape, int n)
{
  o->shape = shape;
  for (int i = 0; i < n; i++, o->step += o->dstep) { o->at += o->step; if (o->at >= 1) o->at -= 1; }
  for (int i = 0; i < OSC_CARRY; i++) o->e[i] = 0;
}

/* What gives the top back: five taps, the middle one first, the least worst error (0.034 dB) of 1 / (sin(x)/x)^6 up to
   0.2268 of the voices' rate, which is 20 kHz for a host at 44.1 kHz and 21.8 kHz at 48. They add up to 1. */
#define TILT0 2.0369121818496696
#define TILT1 -0.6166226900584479
#define TILT2 0.09816659913361314
#define TILT_LAG 2
/* what they do to a tone of f turns a sample: a sine has lost nothing, so it is made smaller by this beforehand */
static inline double osc_tilt(double f)
{
  const double c = sm_sine((uint32_t)((f + 0.25) * 4294967296.0));       /* the cosine */
  return TILT0 + 2 * TILT1 * c + 2 * TILT2 * (2 * c * c - 1);
}
#endif
