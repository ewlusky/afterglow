/* trio_move.h - what moves a voice: envelopes, LFOs, ramps, curves, the Maths units.
 *
 * These parts are the same in the Strobe2-kind and the Cypher2-kind synth and belong to the shared layer
 * (apple/Core/band) once that is split out of SOLO. Until then TRIO carries this copy of the laws, sized for Cypher2:
 * three envelopes with four shapes each, two LFOs with turned outputs, two ramps, eight curves. Every number marked
 * LAW is a constant of the instrument; where it says "SOLO" it was measured on the Strobe2 kind and is a guess here
 * until the lab's Cypher2 groups `env`, `lfo`, `ramp`, `curve` and `maths` are read.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#ifndef TRIO_MOVE_H
#define TRIO_MOVE_H
#include "trio_int.h"

static const double TR_PI = 3.14159265358979323846;
static inline unsigned tr_rnd(unsigned *s) { unsigned x = *s; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return *s = x; }
static inline float tr_rnd1(unsigned *s) { return (float)(tr_rnd(s) >> 8) * (2.0f / 16777216.0f) - 1.0f; }      /* -1..1 */
static inline double tr_clamp(double x, double a, double b) { return x < a ? a : x > b ? b : x; }

/* ---- envelope: all four shapes run side by side ----
 * LAW env (SOLO, measured on the Strobe2 kind): the curved attack is a charge towards 1.5 cut off at 1, reached at the
 * attack time; curved decay and release fall by 40 dB in their time and go on falling. The straight shape is a fixed
 * slope of the whole height over the time. Which of Cypher2's Natural, Exp and Cubic is that curved one is not known:
 * Exp is taken to be it, Natural the same (guess), Cubic a cube of the straight one's way (guess). */
typedef struct { int stage; double q; double y[EM_COUNT]; } tr_env;     /* stage 0 idle, 1 attack, 2 decay and sustain, 4 release */
#define LAW_ENV_OVER 1.5
#define LAW_ENV_FALL 4.605170186
#define LAW_ENV_END 1e-5
static inline void tr_env_gate(tr_env *e, int on) {
  if (on) { e->stage = 1; e->q = 0; }                   /* a note struck again starts from where the envelope stands */
  else if (e->stage && e->stage != 4) { e->stage = 4; e->q = 0; }
}
static inline void tr_env_run(tr_env *e, double dt, double A, double D, double S, double R, int loop) {
  double *y = e->y, k;
  S = tr_clamp(S, 0, 1);
  if (A < 1e-5) A = 1e-5;
  if (D < 1e-5) D = 1e-5;
  if (R < 1e-5) R = 1e-5;
  switch (e->stage) {
  case 1:
    k = exp(-log(LAW_ENV_OVER / (LAW_ENV_OVER - 1)) * dt / A);
    y[EM_LINEAR] += dt / A; if (y[EM_LINEAR] > 1) y[EM_LINEAR] = 1;
    y[EM_EXP] = LAW_ENV_OVER - (LAW_ENV_OVER - y[EM_EXP]) * k; if (y[EM_EXP] > 1) y[EM_EXP] = 1;
    y[EM_NATURAL] = LAW_ENV_OVER - (LAW_ENV_OVER - y[EM_NATURAL]) * k; if (y[EM_NATURAL] > 1) y[EM_NATURAL] = 1;
    e->q += dt / A; { double r = 1 - tr_clamp(e->q, 0, 1); y[EM_CUBIC] = y[EM_CUBIC] > 1 - r * r * r ? y[EM_CUBIC] : 1 - r * r * r; }
    if (e->q >= 1) { e->stage = 2; e->q = 0; for (int i = 0; i < EM_COUNT; i++) y[i] = 1; }
    break;
  case 2:
    e->q += dt / D; k = exp(-LAW_ENV_FALL * dt / D);
    y[EM_LINEAR] -= dt / D; if (y[EM_LINEAR] < S) y[EM_LINEAR] = S;
    y[EM_EXP] = S + (y[EM_EXP] - S) * k; y[EM_NATURAL] = S + (y[EM_NATURAL] - S) * k;
    { double r = 1 - tr_clamp(e->q, 0, 1); y[EM_CUBIC] = S + (1 - S) * r * r * r; }
    if (loop && e->q >= 1) { e->stage = 1; e->q = 0; }  /* LAW env loop: starts again after the decay time (guess) */
    break;
  case 4:
    k = exp(-LAW_ENV_FALL * dt / R);
    y[EM_LINEAR] -= dt / R; if (y[EM_LINEAR] < 0) y[EM_LINEAR] = 0;
    y[EM_EXP] *= k; y[EM_NATURAL] *= k; y[EM_CUBIC] *= exp(-3 * dt / R);
    if (y[EM_LINEAR] <= 0 && y[EM_EXP] < LAW_ENV_END) { e->stage = 0; for (int i = 0; i < EM_COUNT; i++) y[i] = 0; }
    break;
  default: for (int i = 0; i < EM_COUNT; i++) y[i] = 0;
  }
}

/* ---- LFO with its second self ----
 * LAW lfo (guesses, from the manual's words): Sin starts at 0 rising, Cos at its top, Tri-S at 0 rising, Tri-C at its
 * top, the arcs are the triangles bent to parabolas, Saw-Up runs -1 to 1, Sqr is high first. The noises: SnH a new
 * value each turn, Stab a jump that falls back, Ramp a slide to a new value each turn. Pw moves the middle of a turn,
 * Swing makes of two turns a long and a short one. */
typedef struct { double ph; long turn; float r0, r1, brown, pink[3]; double sph; long sturn; float s0, s1, sbrown, spink[3]; unsigned seed; } tr_lfo;
static inline void tr_lfo_reset(tr_lfo *l, double phase) { l->ph = phase - floor(phase); l->turn = 0; l->sph = 0; l->sturn = 0; }
static inline float tr_lfo_noise(int mode, float *brown, float *pink, unsigned *seed) {
  float w = tr_rnd1(seed);
  switch (mode) {
  case LF_SNHP: case LF_STABP: case LF_RAMPP: case LF_PINK:
    pink[0] = 0.99765f * pink[0] + w * 0.0990460f; pink[1] = 0.96300f * pink[1] + w * 0.2965164f; pink[2] = 0.57000f * pink[2] + w * 1.0526913f;
    return (float)tr_clamp((pink[0] + pink[1] + pink[2] + w * 0.1848f) * 0.25, -1, 1);
  case LF_SNHB: case LF_STABB: case LF_RAMPB: case LF_BROWN:
    *brown = (float)tr_clamp(*brown + w * 0.35f, -1, 1); return *brown;
  }
  return w;
}
static inline float tr_lfo_shape(int mode, double p, float r0, float r1) {
  float x;
  switch (mode) {
  case LF_SIN: return (float)sin(2 * TR_PI * p);
  case LF_COS: return (float)cos(2 * TR_PI * p);
  case LF_TRIS: return (float)(p < 0.25 ? 4 * p : p < 0.75 ? 2 - 4 * p : 4 * p - 4);
  case LF_TRIC: return (float)(p < 0.5 ? 1 - 4 * p : 4 * p - 3);
  case LF_ARCS: x = (float)(p < 0.25 ? 4 * p : p < 0.75 ? 2 - 4 * p : 4 * p - 4); return x * (2 - fabsf(x));
  case LF_ARCC: x = (float)(p < 0.5 ? 1 - 4 * p : 4 * p - 3); return x * (2 - fabsf(x));
  case LF_SAWUP: return (float)(2 * p - 1);
  case LF_SAWDN: return (float)(1 - 2 * p);
  case LF_SQR: return p < 0.5 ? 1.f : -1.f;
  case LF_SNHW: case LF_SNHP: case LF_SNHB: return r1;
  case LF_STABW: case LF_STABP: case LF_STABB: return (float)(r1 * (1 - p));
  case LF_RAMPW: case LF_RAMPP: case LF_RAMPB: return (float)(r0 + (r1 - r0) * p);
  }
  return r1;                                            /* the noises themselves: a new value every look */
}
/* where in its turn a bent turn stands: Pw (-1..1) moves the middle */
static inline double tr_lfo_bend(double p, double pw) {
  double m = 0.5 + 0.5 * tr_clamp(pw, -0.98, 0.98);
  return p < m ? 0.5 * p / m : 0.5 + 0.5 * (p - m) / (1 - m);
}
static inline void tr_lfo_run(tr_lfo *l, double dt, double hz, int mode, int submode, double ratio, double swing) {
  double d = hz * dt;
  if (swing != 0) d *= (l->turn & 1) ? 1 / (1 - 0.5 * tr_clamp(swing, -0.95, 0.95)) : 1 / (1 + 0.5 * tr_clamp(swing, -0.95, 0.95));
  l->ph += d; l->sph += d * ratio;
  if (mode >= LF_WHITE) l->r1 = tr_lfo_noise(mode, &l->brown, l->pink, &l->seed);
  if (submode >= LF_WHITE) l->s1 = tr_lfo_noise(submode, &l->sbrown, l->spink, &l->seed);
  while (l->ph >= 1) { l->ph -= 1; l->turn++; l->r0 = l->r1; if (mode >= LF_SNHW && mode < LF_WHITE) l->r1 = tr_lfo_noise(mode, &l->brown, l->pink, &l->seed); }
  while (l->sph >= 1) { l->sph -= 1; l->sturn++; l->s0 = l->s1; if (submode >= LF_SNHW && submode < LF_WHITE) l->s1 = tr_lfo_noise(submode, &l->sbrown, l->spink, &l->seed); }
}
static inline float tr_lfo_at(const tr_lfo *l, int mode, double pw, double turned) {
  double p = l->ph + turned; p -= floor(p);
  return tr_lfo_shape(mode, tr_lfo_bend(p, pw), l->r0, l->r1);
}
static inline float tr_lfo_sub_at(const tr_lfo *l, int submode, double turned) {
  double p = l->sph + turned; p -= floor(p);
  return tr_lfo_shape(submode, p, l->s0, l->s1);
}

/* ---- ramp: at a trigger it drops to 0, waits, then rises to 1 (SOLO's reading of the manual) ---- */
typedef struct { double t; float y; int on; } tr_ramp;
static inline float tr_ramp_run(tr_ramp *r, double dt, double delay, double rise, int loop) {
  double x;
  if (!r->on) return r->y = 1;
  r->t += dt; x = r->t - delay;
  if (x <= 0) return r->y = 0;
  if (rise < 1e-5) rise = 1e-5;
  if (x >= rise) { if (loop) { r->t = delay + fmod(x, rise); return r->y = (float)((r->t - delay) / rise); } return r->y = 1; }
  return r->y = (float)(x / rise);
}
/* LAW ramp (SOLO): RampTrans is 1 minus the ramp with its corners rounded, r r (3 - 2 r) */
static inline float tr_ramp_trans(float y) { float r = 1 - y; return r * r * (3 - 2 * r); }

/* ---- a curve: from (0, y0) through (x1, y1) and (x2, y2) to (1, y3), each stretch bent by p ----
 * LAW curve (SOLO, a guess there too): a bend p turns a stretch's way u into (1 - e^(-k u)) / (1 - e^(-k)), k = -4 p. */
#define LAW_SPLINE_K 4.0
enum { SP_P01, SP_X1, SP_Y1, SP_P12, SP_X2, SP_Y2, SP_P23, SP_Y0, SP_Y3, SP_N };     /* the order the file writes a curve in */
static inline double tr_bend(double q, double k) { return fabs(k) < 1e-6 ? q : (1 - exp(-k * q)) / (1 - exp(-k)); }
static inline double tr_spline(const double *c, double x) {
  double x0, x1, y0, y1, p;
  x = tr_clamp(x, 0, 1);
  if (x < c[SP_X1]) { x0 = 0; x1 = c[SP_X1]; y0 = c[SP_Y0]; y1 = c[SP_Y1]; p = c[SP_P01]; }
  else if (x < c[SP_X2]) { x0 = c[SP_X1]; x1 = c[SP_X2]; y0 = c[SP_Y1]; y1 = c[SP_Y2]; p = c[SP_P12]; }
  else { x0 = c[SP_X2]; x1 = 1; y0 = c[SP_Y2]; y1 = c[SP_Y3]; p = c[SP_P23]; }
  if (x1 - x0 < 1e-9) return y1;
  return y0 + (y1 - y0) * tr_bend((x - x0) / (x1 - x0), -LAW_SPLINE_K * p);
}

/* ---- Maths: one of 13 workings of two sources ----
 * LAW maths (the manual names them; what the last five do exactly is a guess until group `maths` is read). */
typedef struct { float held, lastb, mono; } tr_maths;
static inline float tr_maths_run(tr_maths *m, int mode, float a, float b) {
  float y;
  switch (mode) {
  case MA_MULTIPLY: y = a * b; break;
  case MA_SUM: y = a + b; break;
  case MA_AMINUSB: y = a - b; break;
  case MA_BMINUSA: y = b - a; break;
  case MA_MAX: y = a > b ? a : b; break;
  case MA_MIN: y = a < b ? a : b; break;
  case MA_AGTB: y = a > b ? 1.f : 0.f; break;
  case MA_BGTA: y = b > a ? 1.f : 0.f; break;
  case MA_ACUBEDB: y = a * a * a * b; break;
  case MA_QUANTIZE: { float n = 2 + 4 * fabsf(b); y = floorf(a * n + 0.5f) / n; } break;      /* into 2 to 6 steps, by B */
  case MA_SAMPLE: if (b > 0.5f && m->lastb <= 0.5f) m->held = a; y = m->held; break;        /* A taken each time B rises through the middle */
  case MA_MONOMIN: if (a < m->mono) m->mono = a; y = m->mono * b; break;
  case MA_MONOMAX: if (a > m->mono) m->mono = a; y = m->mono * b; break;
  default: y = 0;
  }
  m->lastb = b;
  return (float)tr_clamp(y, -1, 1);
}
#endif
