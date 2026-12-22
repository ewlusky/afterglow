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

static const double TR_PI = 3.14159265358979323846, TR_LN2 = 0.69314718055994530942;
static inline unsigned tr_rnd(unsigned *s) { unsigned x = *s; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return *s = x; }
static inline float tr_rnd1(unsigned *s) { return (float)(tr_rnd(s) >> 8) * (2.0f / 16777216.0f) - 1.0f; }      /* -1..1 */
static inline double tr_clamp(double x, double a, double b) { return x < a ? a : x > b ? b : x; }

/* ---- envelope: all four shapes run side by side ----
 * LAW env (measured, lab `amp/env SHAPE attack 500`, `decay 1000`, `release 1000`, `sustain 10..75`; the amp's
 * envelope on a sine, 22 Dec 2026). Every shape is one curve laid over the same straight way:
 *  - Linear is the straight way itself: the attack rises the whole height in A, decay and release fall the whole
 *    height in D and R (so a decay to S takes D x (1 - S), a release from L takes R x L). Exact on the takes.
 *  - The other three run their own curve along that way: in decay and release the way's progress x (0 at the start,
 *    1 where the straight one arrives) gives the level S + (start - S) x FALL(x), and the curves go on past 1.
 *    Shown on the sustain takes: a 100 ms decay to 10 % follows the 1 s decay's curve at x = t / 90 ms to 0.5 %.
 *  - Cubic: FALL = (1 - x/2)^3, so it is at 1/8 where the straight one ends and at nothing at 2; the attack is
 *    1 - (1 - 2p)^3 and is at the top half way through A (p = time / A). Both to 0.3 % of the takes.
 *  - Natural: the straight fall to about half way, then a bend into a slow straight tail (2 - x)/6 that ends at 2;
 *    the attack rises at 1.5 to 0.75 half way, then bends over to the top at A. As measured (TR_NATF, TR_NATA).
 *  - Exp: a fall that steepens from 2.6 to 6 nepers a stage and eases to 3.9 at its end, where it is at -38 dB and
 *    goes on falling; the attack climbs steeply and is at the top at about 0.9 A. As measured (TR_EXPF, TR_EXPA).
 * A note struck again starts each shape's attack from where that shape stands (at the point of its own curve that
 * is that high). Open (guesses): a curved release from below the top takes the straight way's time from there (R x L);
 * Cubic's decay waits for the end of A, though its attack is at the top at A/2; the loop starts again after D. */
enum { TR_ENV_IDLE, TR_ENV_ATTACK, TR_ENV_DECAY, TR_ENV_RELEASE = 4 };
typedef struct { int stage; unsigned char st[EM_COUNT]; double p[EM_COUNT], from[EM_COUNT], y[EM_COUNT]; } tr_env;
#define LAW_ENV_END 1e-5        /* a release below this (-100 dB) is over */
#define LAW_EXP_TAIL 3.9        /* nepers a stage: Exp's fall past the end of its table */
/* the curves every 1/20 of the stage (FALL from 0 to 1.3 for Exp, to 1 for Natural; the attacks from 0 to 1) */
static const double TR_EXPF[27] = { 1, .8674, .7442, .6336, .5357, .4480, .3713, .3049, .2467, .1973, .1556, .1207, .0924,
  .0698, .0520, .0387, .0290, .0222, .0176, .0147, .0125, .0108, .0092, .0077, .0064, .0053, .0043 };
static const double TR_EXPA[21] = { 0, .1560, .2923, .4111, .5183, .6084, .6820, .7505, .8060, .8469, .8868, .9195, .9390,
  .9607, .9770, .9880, .9950, .9990, 1, 1, 1 };
static const double TR_NATF[21] = { 1, .9602, .9136, .8645, .8151, .7629, .7101, .6579, .6046, .5527, .5021, .4524, .4056,
  .3614, .3197, .2825, .2491, .2202, .1969, .1790, 1 / 6. };
static const double TR_NATA[21] = { 0, .0685, .1391, .2118, .2884, .3648, .4400, .5200, .5980, .6715, .7496, .7920, .8265,
  .8644, .8999, .9234, .9502, .9746, .9846, .9952, 1 };
static inline double tr_tab(const double *T, int n, double x) {         /* T every 1/20, held at its ends */
  double i = x * 20; int k;
  if (i <= 0) return T[0];
  if (i >= n - 1) return T[n - 1];
  k = (int)i; return T[k] + (T[k + 1] - T[k]) * (i - k);
}
static inline double tr_tabln(const double *T, int n, double x) {       /* the same, the steps taken in the log */
  double i = x * 20; int k;
  if (i <= 0) return T[0];
  if (i >= n - 1) return T[n - 1];
  k = (int)i; return T[k] * pow(T[k + 1] / T[k], i - k);
}
static inline double tr_env_fall(int m, double x) {                     /* 1 at x = 0, falling; 0 when over */
  double r;
  switch (m) {
  case EM_LINEAR: return x >= 1 ? 0 : 1 - x;
  case EM_CUBIC: r = 1 - 0.5 * x; return r <= 0 ? 0 : r * r * r;
  case EM_NATURAL: return x <= 1 ? tr_tab(TR_NATF, 21, x) : x >= 2 ? 0 : (2 - x) / 6;
  default: return x <= 1.3 ? tr_tabln(TR_EXPF, 27, x) : TR_EXPF[26] * exp(-LAW_EXP_TAIL * (x - 1.3));
  }
}
static inline double tr_env_rise(int m, double p) {                     /* 0 at p = 0, 1 at the top */
  double r;
  if (p >= 1) return 1;
  switch (m) {
  case EM_LINEAR: return p;
  case EM_CUBIC: r = 1 - 2 * p; return r <= 0 ? 1 : 1 - r * r * r;
  case EM_NATURAL: return tr_tab(TR_NATA, 21, p);
  default: return tr_tab(TR_EXPA, 21, p);
  }
}
static inline double tr_env_unrise(int m, double y) {                   /* where on its attack a shape is that high */
  double lo = 0, hi = 1;
  if (y <= 0) return 0;
  if (y >= 1) return 1;
  if (m == EM_LINEAR) return y;
  for (int i = 0; i < 30; i++) { double mid = 0.5 * (lo + hi); if (tr_env_rise(m, mid) < y) lo = mid; else hi = mid; }
  return lo;
}
static inline void tr_env_gate(tr_env *e, int on) {
  for (int m = 0; m < EM_COUNT; m++) {
    if (on) { e->st[m] = TR_ENV_ATTACK; e->p[m] = tr_env_unrise(m, e->y[m]); }
    else if (e->st[m] && e->st[m] != TR_ENV_RELEASE) { e->st[m] = TR_ENV_RELEASE; e->p[m] = 0; e->from[m] = e->y[m]; }
  }
  e->stage = on ? TR_ENV_ATTACK : e->stage ? TR_ENV_RELEASE : TR_ENV_IDLE;
}
static inline int tr_env_quiet(const tr_env *e, int m) { return e->st[m < 0 || m >= EM_COUNT ? 0 : m] == TR_ENV_IDLE; }
static inline void tr_env_run(tr_env *e, double dt, double A, double D, double S, double R, int loop) {
  int busy = 0;
  S = tr_clamp(S, 0, 1);
  if (A < 1e-5) A = 1e-5;
  if (D < 1e-5) D = 1e-5;
  if (R < 1e-5) R = 1e-5;
  for (int m = 0; m < EM_COUNT; m++) {
    double *y = &e->y[m], *p = &e->p[m];
    switch (e->st[m]) {
    case TR_ENV_ATTACK:
      *p += dt / A; *y = tr_env_rise(m, *p);
      if (*p >= 1) { e->st[m] = TR_ENV_DECAY; *p = 0; *y = 1; }
      break;
    case TR_ENV_DECAY:
      if (S >= 1) { *y = 1; *p += dt / D; }
      else { *p += dt / (D * (1 - S)); *y = S + (1 - S) * tr_env_fall(m, *p); }
      if (loop && *p * (1 - S) >= 1) { e->st[m] = TR_ENV_ATTACK; *p = tr_env_unrise(m, *y); }
      break;
    case TR_ENV_RELEASE: {
      double L = e->from[m];
      if (L <= LAW_ENV_END) { *y = 0; e->st[m] = TR_ENV_IDLE; break; }
      *p += dt / (R * L); *y = L * tr_env_fall(m, *p);
      if (*y <= LAW_ENV_END) { *y = 0; e->st[m] = TR_ENV_IDLE; }
      break;
    }
    default: *y = 0;
    }
    busy |= e->st[m] != TR_ENV_IDLE;
  }
  if (!busy) e->stage = TR_ENV_IDLE;
  else if (e->stage == TR_ENV_ATTACK && e->st[EM_LINEAR] == TR_ENV_DECAY) e->stage = TR_ENV_DECAY;
}

/* ---- LFO with its second self (code reading, cypher2-q4-answer.md, statements 1 to 12; the lab's 85 `lfo` and 17
 * `source` takes agree with the reader's model to 0.001 % of their power, and this one gives the reader's check numbers)
 * An LFO moves once a block, by the block's length (statement 7). Its count runs over two turns, because Swing makes
 * the first of a pair last 1 + s/2 turns and the second 1 - s/2 (statement 3). Within a turn, Width bends time the
 * same way for every shape, v = (2^(k t) - 1) / (2^k - 1), with k from exactly two Newton steps (statement 2). Eight
 * outputs: main, the main read 1/4, 1/3, 1/2, 2/3 and 3/4 of a turn earlier (90 ... 270), the sub on its own count,
 * the sub read 1/4 ahead (statement 6). The noises draw from one 32-bit counter per LFO per voice, set once at load
 * (statements 10 to 12). */
#define LAW_LFO_SEED 4277009102u
#define LAW_LFO_BLOCK 64                                /* voice samples (at 88.2 kHz) */
enum { LO_MAIN, LO_90, LO_120, LO_180, LO_240, LO_270, LO_SUB, LO_SUB90, LO_N };
typedef struct {
  double c, sc;                 /* main and sub counts, 0..2 (two turns) */
  int still, fresh;             /* a restart: the next block stands where it put the LFO, and every noise output draws */
  double oldv[LO_N]; float line[LO_N][5], held[LO_N], out[LO_N], gate;
  unsigned x, pn; double psum, pl[16], walk;
} tr_lfo;
static inline void tr_lfo_load(tr_lfo *l) {
  memset(l, 0, sizeof *l); l->x = LAW_LFO_SEED; l->pn = 1;
  for (int o = 0; o < LO_N; o++) l->oldv[o] = 1;      /* before the first block the old v counts as 1 */
}
static inline void tr_lfo_restart(tr_lfo *l) { l->c = 0; l->sc = 0; l->still = 1; l->fresh = 1; }
static inline double tr_lfo_draw(tr_lfo *l) {
  double r = (double)(l->x >> 9) / 4194304.0 - 1; l->x = l->x * 196314163u + 907633515u; return r;
}
/* kind 0 white, 1 pink, 2 brown; pink's and brown's sums are the LFO's, shared by its eight outputs (statement 11) */
static inline double tr_lfo_noise(tr_lfo *l, int kind) {
  if (kind == 1) {
    double a = tr_lfo_draw(l), b = tr_lfo_draw(l); unsigned n = l->pn++; int p = 0;
    while (!(n & 1) && p < 15) { n >>= 1; p++; }
    l->psum = tr_clamp(l->psum + a - l->pl[p], -4, 4); l->pl[p] = a;
    return 0.2 * (l->psum + b);
  }
  if (kind == 2) { l->walk = tr_clamp(l->walk + tr_lfo_draw(l), -20, 20); return l->walk / 10; }
  return tr_lfo_draw(l);
}
/* Width w (-1..1) to k: x = 0.5 + w/2 should land on v = 0.5; two Newton steps from k = +-1, not the exact answer */
static inline double tr_lfo_k(double w) {
  double x = tr_clamp(0.5 + 0.5 * w, 0.01, 0.99), k = w >= 0 ? 1 : -1;
  for (int i = 0; i < 2; i++) {
    double A = exp2(k * x), B = exp2(k), g = (A - 1) / (B - 1) - 0.5;
    double dg = (TR_LN2 * x * A * (B - 1) - (A - 1) * TR_LN2 * B) / ((B - 1) * (B - 1));
    k -= g / dg;
  }
  return fabs(k) < 0.01 ? 0.01 : k;
}
static inline double tr_lfo_bend(double t, double k) { return (exp2(k * t) - 1) / (exp2(k) - 1); }
/* where in its turn a count over two turns stands, after Swing s (-1..1) */
static inline double tr_lfo_place(double c, double s) {
  double h = tr_clamp(0.5 * s, -0.98, 0.98);
  c -= 2 * floor(0.5 * c);
  return c < 1 + h ? c / (1 + h) : (c - 1 - h) / (1 - h);
}
static inline double tr_lfo_tri(double v) { v -= floor(v); return v < 0.25 ? 4 * v : v < 0.75 ? 2 - 4 * v : 4 * v - 4; }
/* above 10 Hz a turn is a whole number of blocks (statement 4): f = R / nearest(R / f), R the blocks in a second */
static inline double tr_lfo_rate(double f, double vrate) {
  double R = vrate / LAW_LFO_BLOCK;
  return f > 10 * (1 + 1e-9) ? R / floor(R / f + 0.5) : f;     /* (lab `lfo/rate 10`: 10 Hz itself is kept) */
}
static inline float tr_lfo_shape(tr_lfo *l, int o, int mode, double v, int draw) {
  int kind;
  switch (mode) {
  case LF_SIN: return (float)sin(2 * TR_PI * v);
  case LF_COS: return (float)sin(2 * TR_PI * (v + 0.25));
  case LF_TRIS: return (float)tr_lfo_tri(v);
  case LF_TRIC: return (float)tr_lfo_tri(v + 0.25);
  case LF_ARCS: return (float)(2 / TR_PI * asin(tr_clamp(tr_lfo_tri(v), -1, 1)));
  case LF_ARCC: return (float)(2 / TR_PI * asin(tr_clamp(tr_lfo_tri(v + 0.25), -1, 1)));
  case LF_SAWUP: return (float)(2 * v - 1);
  case LF_SAWDN: return (float)(1 - 2 * v);
  case LF_SQR: return v < 0.5 ? 1.f : -1.f;
  case LF_WHITE: case LF_PINK: case LF_BROWN:
    if (draw) l->held[o] = (float)tr_lfo_noise(l, mode - LF_WHITE);
    return l->held[o];
  }
  /* SnH, Stab, Ramp: a draw when v falls through 0.5, and at a restart; values go in at the end of a line of five */
  kind = (mode - LF_SNHW) % 3;
  if (draw && (l->fresh || (l->oldv[o] >= 0.5 && v < 0.5))) {
    float n = (float)tr_lfo_noise(l, kind);
    if (mode == LF_SNHB) l->held[o] = n;               /* SnH-Brown alone takes its value at once */
    else { memmove(l->line[o], l->line[o] + 1, 4 * sizeof(float)); l->line[o][4] = n; }
  }
  if (mode == LF_SNHB) return l->held[o];
  {
    float F = l->line[o][0], G = l->line[o][1];
    if (mode <= LF_SNHB) return F;
    if (mode <= LF_STABB) return (float)(G + (F - G) * v);
    return (float)(F + (G - F) * v);
  }
}
/* one block: move by adv turns (the sub by ratio times as much), unless the block is the first after a restart, then
 * work out the eight outputs. live 0 only looks (a note's look before it sounds): nothing moves and nothing draws.
 * phase (turns) is added when the count is read, so a Phase that moves makes the LFO jump with it. */
static inline void tr_lfo_block(tr_lfo *l, int live, double adv, double ratio, double phase, int mode, int sub, double swing, double k) {
  static const double OFF[LO_N] = { 0, -0.25, -1 / 3., -0.5, -2 / 3., -0.75, 0, 0.25 };
  if (live && !l->still) { l->c += adv; l->c -= 2 * floor(0.5 * l->c); l->sc += adv * ratio; l->sc -= 2 * floor(0.5 * l->sc); }
  for (int o = 0; o < LO_N; o++) {
    double v = tr_lfo_bend(tr_lfo_place((o < LO_SUB ? l->c + phase : l->sc) + OFF[o], swing), k);
    l->out[o] = tr_lfo_shape(l, o, o < LO_SUB ? mode : sub, v, live);
    if (live) l->oldv[o] = v;
  }
  if (live) { l->still = 0; l->fresh = 0; }
}

/* ---- ramp: at a trigger it drops to 0, waits, then rises to 1; with loop on it rises again and again, the wait only once.
 * LAW ramp clock (group `ramp`, ten takes): every time the ramp keeps is 8/9 of the one written, the wait and the rise
 * alike, in seconds and in beats, at every multiplier (2 s rises in 1.778 s, 400 ms waits 357 ms). Its clock runs 9/8. */
#define LAW_RAMP_CLOCK 1.125
typedef struct { double t; float y; int on; } tr_ramp;
static inline float tr_ramp_run(tr_ramp *r, double dt, double delay, double rise, int loop) {
  double x;
  if (!r->on) return r->y = 1;
  r->t += dt * LAW_RAMP_CLOCK; x = r->t - delay;
  if (x <= 0) return r->y = 0;
  if (rise < 1e-5) rise = 1e-5;
  if (x >= rise) { if (loop) { r->t = delay + fmod(x, rise); return r->y = (float)((r->t - delay) / rise); } return r->y = 1; }
  return r->y = (float)(x / rise);
}
/* LAW ramp trans (group `ramp`, RampTrans takes): 1 at the trigger and through the wait, then (1 - r)^3 as the ramp
 * r rises, to within 0.001 of the slot's way all along. */
static inline float tr_ramp_trans(float y) { float r = 1 - y; return r * r * r; }

/* ---- a curve: from (0, y0) through (x1, y1) and (x2, y2) to (1, y3), each stretch bent by p ----
 * LAW curve (measured on Strobe2 by its thread, and the same here to within 0.01 on group `maths`, glide both ways
 * bent): a bend p turns a stretch's way u into (1 + q) u / (1 - q + 2 q u), q = 0.913 p; p below 0 sags under the line
 * (p -0.5 gives 0.272 at the middle). */
#define LAW_SPLINE_Q 0.913
enum { SP_P01, SP_X1, SP_Y1, SP_P12, SP_X2, SP_Y2, SP_P23, SP_Y0, SP_Y3, SP_N };     /* the order the file writes a curve in */
static inline double tr_bend(double u, double q) { return fabs(q) < 1e-9 ? u : (1 + q) * u / (1 - q + 2 * q * u); }
static inline double tr_spline(const double *c, double x) {
  double x0, x1, y0, y1, p;
  x = tr_clamp(x, 0, 1);
  if (x < c[SP_X1]) { x0 = 0; x1 = c[SP_X1]; y0 = c[SP_Y0]; y1 = c[SP_Y1]; p = c[SP_P01]; }
  else if (x < c[SP_X2]) { x0 = c[SP_X1]; x1 = c[SP_X2]; y0 = c[SP_Y1]; y1 = c[SP_Y2]; p = c[SP_P12]; }
  else { x0 = c[SP_X2]; x1 = 1; y0 = c[SP_Y2]; y1 = c[SP_Y3]; p = c[SP_P23]; }
  if (x1 - x0 < 1e-9) return y1;
  return y0 + (y1 - y0) * tr_bend((x - x0) / (x1 - x0), LAW_SPLINE_Q * tr_clamp(p, -1, 1));
}

/* ---- Maths: one of 13 workings of two sources ----
 * LAW maths (group `maths`, read cycle by cycle on a sine whose pitch the unit moves):
 * - nothing is clamped: Sum and the Minus modes reach 2 (Ramp+ plus a swing at its top moves a +12 st slot 23 st);
 * - Quantize A by 2p6B is floor(A n) / n with n = 2^(6 B), n not rounded (B 0.3: steps of 1/3.5; B below 0: n under
 *   1, so 0 until A reaches 1 and -1/n below 0), to within 0.003 over both swing takes;
 * - Monomin(A) x B and Monomax(A) x B are the least and the most A of all sounding voices, times B: with one voice
 *   exactly A x B (the caller gives that least or most A as `mono`);
 * - Sample A on B takes A each time B rises through 0.5 and holds it;
 * - A Cubed Times B and the Greater Than modes as the names say (their takes agree). */
typedef struct { float held, lastb, a; } tr_maths;
static inline float tr_maths_run(tr_maths *m, int mode, float a, float b, float mono) {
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
  case MA_QUANTIZE: { double n = exp2(6.0 * b); y = (float)(floor(a * n) / n); } break;
  case MA_SAMPLE: if (b > 0.5f && m->lastb <= 0.5f) m->held = a; y = m->held; break;
  case MA_MONOMIN: case MA_MONOMAX: y = mono * b; break;
  default: y = 0;
  }
  m->lastb = b; m->a = a;
  return y;
}
#endif
