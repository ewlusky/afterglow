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
 * LAW env (code reading, cypher2-q7-answer.md statements 3 and 4; the lab's 27 `amp` / `env` takes cancel against the
 * reader's model by 58 to 81 dB). Every envelope has a straight way w: it rises by time / A, in the decay it falls by
 * time / D down to S, in the release by time / R. Each shape runs a curve along it:
 *  - attack: rise(w);
 *  - decay: S + (1 - S) fall(x), x = time / (D (1 - S)), 1 - S no less than 0.01;
 *  - release: the shape's own level at the release times fall(x), x = time / (R w), w the straight way at the release,
 *    no less than 0.01.
 * With [u] = u held to 0 or more and h = x held to 1:
 *    Linear   rise q                                       fall [1 - x]
 *    Natural  1 - ([0.5 - q] + (1 - q^2)(1 - q)) / 1.5     ([0.5 - x/4] + (1 - h^2)(1 - h)) / 1.5
 *    Cubic    1 - [1 - 2q]^3                               [1 - x/2]^3
 *    Exp      1 - 0.1 [1 - 2q]^3 - 0.9 (1 - q)^3           0.1 [1 - x/2]^3 + 0.9 (1 - h)^3
 * so the curved ones end at x = 2, Exp too. It is worked out once a block, for the block's end (the amp glides there
 * within the block), and a stage ends only at a block's end: the block in which the attack's straight way reaches the
 * top gives exactly 1, the overrun is dropped, and the decay starts with the next block.
 * A key while the envelope is up (statement 5, read only): the straight way goes on from where it is, w0; Linear is
 * the straight way, the curved shapes start from the level w0: 1 - (1 - w0) times the falling part of their rise, its
 * q the straight way, the bracket's q started at w0 / 4 instead of w0.
 * Loop (statement 6, read only): a key starts from 0, and the envelope starts again A + D after each start, straight
 * at the top if A is under 30 ms, else rising from 0 again; after the key goes up the loop goes on, the whole fading
 * in a straight line over R. */
enum { TR_ENV_IDLE, TR_ENV_ATTACK, TR_ENV_DECAY, TR_ENV_RELEASE = 4 };
typedef struct {
  int stage, loop, ls;          /* ls: where a looped one is in its round: 0 rising, 1 at the top, 2 falling */
  double w, w0, wrel, rrel, xr, wr, xnow, time, lt, ft, xd, y[EM_COUNT], yrel[EM_COUNT];
  /* rrel: the R the release goes by; xr, wr: its x and straight way where it was last planned; xnow: its x; xd: the
     decay's x */
  float pa, pd, ps, pr;         /* A, D, S and R as the block before had them (LAW env plan) */
} tr_env;
#ifndef LAW_ENV_PLAN            /* 1: a release is planned again whenever A, D, S or R moves (cypher2-q12 statements 1, 2) */
#define LAW_ENV_PLAN 1
#endif
#define LAW_ENV_END 1e-5        /* a release below this (-100 dB) is over */
#define LAW_ENV_LOOP_JUMP 0.03  /* a looped envelope with an attack shorter than this starts again at the top */
static inline double tr_pos(double u) { return u > 0 ? u : 0; }
static inline double tr_env_fall(int m, double x) {                     /* 1 at x = 0, falling to 0 */
  double h = x < 1 ? x : 1, r = tr_pos(1 - 0.5 * x);
  switch (m) {
  case EM_LINEAR: return tr_pos(1 - x);
  case EM_NATURAL: return (tr_pos(0.5 - 0.25 * x) + (1 - h * h) * (1 - h)) / 1.5;
  case EM_CUBIC: return r * r * r;
  default: return 0.1 * r * r * r + 0.9 * (1 - h) * (1 - h) * (1 - h);
  }
}
/* the attack at straight way q, from w0 (0 for a key from silence) */
static inline double tr_env_rise(int m, double q, double w0) {
  double b = q - 0.75 * w0, r = tr_pos(1 - 2 * b), F;
  if (q >= 1) return 1;
  switch (m) {
  case EM_LINEAR: return q;
  case EM_NATURAL: F = (tr_pos(0.5 - b) + (1 - q * q) * (1 - q)) / 1.5; break;
  case EM_CUBIC: F = r * r * r; break;
  default: F = 0.1 * r * r * r + 0.9 * (1 - q) * (1 - q) * (1 - q);
  }
  return 1 - (1 - w0) * F;
}
static inline void tr_env_gate(tr_env *e, int on, int loop) {
  if (on) {
    double w0 = loop || !e->stage ? 0 : e->w;
    e->stage = TR_ENV_ATTACK; e->loop = loop; e->ls = 0; e->w = e->w0 = w0; e->time = e->lt = e->ft = 0;
    if (!w0) for (int m = 0; m < EM_COUNT; m++) e->y[m] = 0;
  }
  else if (e->stage && e->stage != TR_ENV_RELEASE) {
    e->stage = TR_ENV_RELEASE; e->wrel = e->w; e->rrel = -1; e->time = 0;
    for (int m = 0; m < EM_COUNT; m++) e->yrel[m] = e->y[m];
  }
}
static inline int tr_env_quiet(const tr_env *e, int m) { (void)m; return e->stage == TR_ENV_IDLE; }
static inline void tr_env_still(tr_env *e) { e->stage = TR_ENV_IDLE; for (int m = 0; m < EM_COUNT; m++) e->y[m] = 0; }
/* a looped envelope's round: rising, at the top, falling, and again A + D after each start; faded over R after the key */
static inline void tr_env_loop(tr_env *e, double dt, double A, double D, double S, double R) {
  double fade = 1;
  if (e->stage == TR_ENV_RELEASE) {
    e->ft += dt; fade = 1 - e->ft / R;
    if (fade <= 0) { tr_env_still(e); return; }
  }
  e->lt += dt;
  if (e->lt >= A + D) {                                 /* it starts again at this block's end */
    int top = A < LAW_ENV_LOOP_JUMP;
    e->lt = 0; e->time = 0; e->w = top; e->ls = top;
    for (int m = 0; m < EM_COUNT; m++) e->y[m] = top * fade;
    return;
  }
  if (e->ls == 0) {
    e->w += dt / A;
    if (e->w >= 1) { e->w = 1; e->ls = 1; for (int m = 0; m < EM_COUNT; m++) e->y[m] = fade; return; }
    for (int m = 0; m < EM_COUNT; m++) e->y[m] = fade * tr_env_rise(m, e->w, 0);
    return;
  }
  if (e->ls == 1) { e->ls = 2; e->time = 0; }
  e->time += dt; e->w = fmax(S, 1 - e->time / D);
  { double x = e->time / (D * fmax(1 - S, 0.01));
    for (int m = 0; m < EM_COUNT; m++) e->y[m] = fade * (S + (1 - S) * tr_env_fall(m, x)); }
}
static inline void tr_env_step(tr_env *e, double dt, double A, double D, double S, double R);
static inline void tr_env_run(tr_env *e, double dt, double A, double D, double S, double R) {
  S = tr_clamp(S, 0, 1);
  if (A < 1e-5) A = 1e-5;
  if (D < 1e-5) D = 1e-5;
  if (R < 1e-5) R = 1e-5;
  tr_env_step(e, dt, A, D, S, R);
  e->pa = (float)A; e->pd = (float)D; e->ps = (float)S; e->pr = (float)R;
}
static inline void tr_env_step(tr_env *e, double dt, double A, double D, double S, double R) {
  if (e->stage == TR_ENV_IDLE) { tr_env_still(e); return; }
  if (e->loop) { tr_env_loop(e, dt, A, D, S, R); return; }
  switch (e->stage) {
  case TR_ENV_ATTACK:
    e->w += dt / A;
    if (e->w >= 1) { e->stage = TR_ENV_DECAY; e->w = 1; e->time = 0; e->xd = 0; for (int m = 0; m < EM_COUNT; m++) e->y[m] = 1; }
    else for (int m = 0; m < EM_COUNT; m++) e->y[m] = tr_env_rise(m, e->w, e->w0);
    break;
  case TR_ENV_DECAY: {
    double x;
    /* LAW env plan (cypher2-q12 statement 1): the decay's x goes at the speed 1 / (D (1 - S)) of the block, so a
       moving S changes how fast it goes, not where it has got to (with S at rest the same as time / (D (1 - S))) */
    e->time += dt; e->w = fmax(S, 1 - e->time / D);
    if (LAW_ENV_PLAN) { e->xd += dt / (D * fmax(1 - S, 0.01)); x = e->xd; } else x = e->time / (D * fmax(1 - S, 0.01));
    for (int m = 0; m < EM_COUNT; m++) e->y[m] = S + (1 - S) * tr_env_fall(m, x);
    break;
  }
  default: {                                            /* the release */
    /* LAW release time (the lab's env2 takes: a release whose R a lift of 127 lengthens 13.4 -> 0.04 dB, one whose R a
       macro moves 50 ms after the key goes up 5.1 -> 1.0 dB, every other release unchanged at 0.02 to 0.08): R is
       taken at the release's second block, once the key-up's lift has reached the slots, and counts from the
       release's start. When R changes after that, the rest of the release is planned again from where it stands: x
       goes on from its value then, at the speed 1 / (new R times the straight way left then), and the straight way
       falls from there by time / R. Neither holding R (the change not heard) nor reading it live in x = time / (R w)
       (the level jumps back) nor adding up time / (R w) with the first w (twice too slow) gives the original.
       LAW env plan (cypher2-q12 statements 1 and 2, the early ends of the judge's Dimension Art sounds): it is planned
       again so whenever A, D, S (held to 0..1) or R is not, in single precision, what it was a block before. So an S
       that moves in every block (an LFO or a ramp on it) plans the release again in every block, always from the
       straight way left, and the release is over at 0.86 R w0 where with S at rest it is over at 2 R w0 */
    double x, most = 0;
    int ads = LAW_ENV_PLAN && ((float)A != e->pa || (float)D != e->pd || (float)S != e->ps),
        moved = LAW_ENV_PLAN ? ads || (float)R != e->pr : R != e->rrel;
    if (e->rrel < -1.5) { e->rrel = R; if (ads) { e->xr = e->xnow; e->wr = e->w; e->time = 0; } }  /* R from the start */
    else if (e->rrel < 0) { e->rrel = -2; e->xr = 0; e->wr = e->wrel; }
    else if (moved) { e->xr = e->xnow; e->wr = e->w; e->time = 0; e->rrel = R; }
    e->time += dt; e->w = tr_pos(e->wr - e->time / R); x = e->xr + e->time / (R * fmax(e->wr, 0.01)); e->xnow = x;
    for (int m = 0; m < EM_COUNT; m++) { e->y[m] = e->yrel[m] * tr_env_fall(m, x); most = fmax(most, e->y[m]); }
    if (most <= LAW_ENV_END) tr_env_still(e);
  }
  }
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
/* LAW lfo width (cypher2-q7-answer.md statement 1): the 2^x on top is a rough one, a cubic on the fraction; the one
 * below is exact. At Width 0 (k = 0.01) its slope makes v run to 1.004 and hold at 1 for the last 0.4 % of a turn */
static inline double tr_lfo_pow2r(double x) {
  double n = floor(x), f = x - n;
  return ldexp(1 + f * (0.69606566 + f * (0.22449434 + f * 0.079440236)), (int)n);
}
static inline double tr_lfo_bend(double t, double k) { return tr_clamp((tr_lfo_pow2r(k * t) - 1) / (exp2(k) - 1), 0, 1); }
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
typedef struct { double t, w; float y; int on; } tr_ramp;     /* w: how far the wait has gone (LAW_RAMP_BLOCK) */
static inline float tr_ramp_run(tr_ramp *r, double dt, double delay, double rise, int loop) {
  double x;
  if (!r->on) return r->y = 1;
  r->t += dt * LAW_RAMP_CLOCK; x = r->t - delay;
  if (x <= 0) return r->y = 0;
  if (rise < 1e-5) rise = 1e-5;
  if (x >= rise) { if (loop) { r->t = delay + fmod(x, rise); return r->y = (float)((r->t - delay) / rise); } return r->y = 1; }
  return r->y = (float)(x / rise);
}
/* LAW ramp (cypher2-q11-answer.md statement 8): a gate sets the wait and the ramp to 0. Each block the wait moves by
 * 64 voice frames over Delay, and in the block where it is full the ramp begins to move by 64 frames over Rise, held to
 * 1 (with Loop on it starts again from below). Always 64 frames, however short the block: that is the 8/9 above, as the
 * song's clock cuts blocks short. A time of a few frames counts as none */
#ifndef LAW_RAMP_BLOCK
#define LAW_RAMP_BLOCK 1
#endif
#define LAW_RAMP_NONE 16.0                              /* voice frames: under this a time is none */
static inline void tr_ramp_block(tr_ramp *r, double fs, double delay, double rise, int loop) {
  double D = delay * fs, R = rise * fs;
  if (!r->on) { r->y = 1; return; }
  if (r->w < 1) r->w += D < LAW_RAMP_NONE ? 1 : 64 / D;
  if (r->w >= 1) {
    double y = r->y + (R < LAW_RAMP_NONE ? 1 : 64 / R);
    if (y >= 1) y = loop && R >= LAW_RAMP_NONE ? y - floor(y) : 1;
    r->y = (float)y;
  }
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
