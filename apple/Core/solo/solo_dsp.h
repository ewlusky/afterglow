/* solo_dsp.h - the parts a voice is made of: band-limited steps for the oscillator, the envelopes, the LFO, the ramp,
 * the touch curves and the filter. Every number marked LAW is a constant of the instrument these presets were made
 * for: it is here as a first guess and gets its value from a measurement (apple/Core/solo/README.md says which).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#ifndef SOLO_DSP_H
#define SOLO_DSP_H
#include "solo_int.h"

#define SO_OS 2                 /* the voice runs at twice the rate and is brought down once, all voices together */
#define SO_CTL 8                /* frames between two looks at what moves */
#define SO_MAXV 32
#define SO_STACK 5
#define BZ 2                    /* samples of the rounded step on each side of a jump */
#define RING 16

static const double PI = 3.14159265358979323846;
/* ---- random numbers: one small generator a voice ---- */
static inline unsigned so_rnd(unsigned *s) { unsigned x = *s; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return *s = x; }
static inline float so_rnd1(unsigned *s) { return (float)(so_rnd(s) >> 8) * (2.0f / 16777216.0f) - 1.0f; }      /* -1..1 */
static inline unsigned so_hash(unsigned a, unsigned b) { unsigned x = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA6Bu; x ^= x >> 15; x *= 0x2C1B3C6Du; x ^= x >> 12; x *= 0x297A2D39u; x ^= x >> 15; return x; }
static inline float so_hash1(unsigned a, unsigned b) { return (float)(so_hash(a, b) >> 8) * (2.0f / 16777216.0f) - 1.0f; }

/* ---- a rounded step and a rounded corner ----
 * LAW step: the instrument runs its voices at twice the output rate and rounds every jump with a triangle two of
 * those samples wide on each side. Measured on its saw: the overtones fall as sinc squared of (frequency / output
 * rate), to a hundredth of a dB over the whole band, and what folds back does so around twice the output rate at
 * just the height that triangle leaves. So no table: the step is two parabolas, the corner two cubics. */
/* a jump of height a that happened f of a sample before sample n (0 <= f < 1) */
static inline void blep_add(float *ring, int n, double f, float a) {
  for (int j = 0; j < 2 * BZ; j++) {
    double t = f + j - BZ, u = t < 0 ? t + BZ : BZ - t, r = u * u / (2.0 * BZ * BZ);
    ring[(n - BZ + j) & (RING - 1)] += a * (float)(t < 0 ? r : -r);
  }
}
/* a change of slope by a (per sample) */
static inline void blamp_add(float *ring, int n, double f, float a) {
  for (int j = 0; j < 2 * BZ; j++) {
    double t = f + j - BZ, u = t < 0 ? t + BZ : BZ - t;
    ring[(n - BZ + j) & (RING - 1)] += a * (float)(u * u * u / (6.0 * BZ * BZ));
  }
}

/* ---- envelope ---- */
static inline double so_bend(double q, double k) { if (k > 500) k = 500; if (k < -500) k = -500; return fabs(k) < 1e-6 ? q : (1 - exp(-k * q)) / (1 - exp(-k)); }
/* LAW env (measured on a sine through the amp, attack 2.5 and 500 ms, decay 100 ms and 1 s, release 2.5 ms to 1 s):
   curved: the attack is a charge towards 1.5 that is cut off at 1, which it reaches at the attack time exactly
   (so its rate is ln 3 over the time); decay and release fall by 40 dB in their time (rate ln 100 over the time) and go
   on falling after it: the decay never arrives at the sustain level, the release ends far below hearing.
   straight (Linear): a fixed slope of the whole height over the time, so a decay to 75 % takes a quarter of the decay
   time and a release from 50 % half of the release time. */
typedef struct { int stage; double q, y; } so_env;              /* stage 0 idle, 1 attack, 2 decay and sustain, 4 release */
#define LAW_ENV_OVER 1.5        /* LAW env: what a curved attack aims at */
#define LAW_ENV_FALL 4.605170186 /* LAW env: ln 100, the fall of decay and release within their time */
#define LAW_ENV_END 1e-5        /* LAW env: where a curved release is taken as over (not measured: far below the lab's floor) */
static inline void env_gate(so_env *e, int on) {
  if (on) { e->stage = 1; e->q = 0; }                           /* LAW env: a note struck again starts from where the envelope is */
  else if (e->stage && e->stage != 4) { e->stage = 4; e->q = 0; }
}
static inline double env_run(so_env *e, double dt, double A, double D, double S, double R, int lin, int loop) {
  S = S < 0 ? 0 : S > 1 ? 1 : S;
  A = A < 1e-5 ? 1e-5 : A; D = D < 1e-5 ? 1e-5 : D; R = R < 1e-5 ? 1e-5 : R;
  switch (e->stage) {
  case 1:
    if (lin) e->y += dt / A; else e->y = LAW_ENV_OVER - (LAW_ENV_OVER - e->y) * exp(-log(LAW_ENV_OVER / (LAW_ENV_OVER - 1)) * dt / A);
    if (e->y >= 1) { e->y = 1; e->stage = 2; e->q = 0; }
    break;
  case 2: e->q += dt / D;
    if (lin) { e->y -= dt / D; if (e->y < S) e->y = S; } else e->y = S + (e->y - S) * exp(-LAW_ENV_FALL * dt / D);
    if (loop && e->q >= 1) { e->stage = 1; e->q = 0; }          /* LAW env loop: when it starts again (a guess: after the decay time) */
    break;
  case 4:
    if (lin) { e->y -= dt / R; if (e->y <= 0) { e->y = 0; e->stage = 0; } }
    else { e->y *= exp(-LAW_ENV_FALL * dt / R); if (e->y < LAW_ENV_END) { e->y = 0; e->stage = 0; } }
    break;
  default: e->y = 0;
  }
  return e->y;
}

/* ---- LFO with its second, slower or faster self (the sub) ----
   LAW lfo (a code reading of the player, held against the Cypher2 lab's 85 lfo takes, and ours on Strobe2's 81): the
   LFO moves once a block, a block being 64 voice samples, cut short at each buffer the host asks for (512 frames), each
   tick of the song's clock (96 a beat) and each note event. The value worked out at a block's start is where the
   output arrives at the end of the next block, in a straight line. Its noises come from dice that start from one fixed
   number when the engine loads, never again, so they repeat after each load. */
typedef struct {
  double cnt, sc;               /* main and sub counts, in turns over a pair of turns (0..2) */
  double pw, k;                 /* the Width the bend k was worked out for */
  float out, sub, gate;         /* what the sources read */
  float from[2], to[2], next[2];  /* the output's line in this block, and the value waiting for the next */
  float v[2];                   /* the last block's place in the turn, main and sub (a held noise draws when it falls under 1/2) */
  float line[2][5], last[2];    /* held noises: the line of five, and the newest draw */
  float pk[16], psum, walk;     /* pink's places and sum, brown's walk: one LFO's outputs share them */
  unsigned x, pcount;           /* the dice, pink's call count */
  int bpos, blen, restart;      /* voice samples into this block and its planned length; a restart waiting */
  long long at, cutseen;        /* voice samples since load at this LFO's last step; the last note event that cut its block */
} so_lfo;
#define LAW_LFO_DICE 4277009102u
static inline void lfo_init(so_lfo *l) { memset(l, 0, sizeof *l); l->x = LAW_LFO_DICE; l->pcount = 1; l->v[0] = l->v[1] = 1; l->pw = 9; l->cutseen = -1; }
/* what the engine around tells every LFO: the voice rate, the tempo, and where blocks are cut */
typedef struct { double vrate, bpm; long long cut; } so_lfoctx;
float so_lfo_shape(int mode, double p, float r0, float r1);
double so_lfo_k(double pw);
double so_lfo_v(double c, double swing, double k);
void so_lfo_run(so_lfo *l, const so_lfoctx *c, long long at, int n, double hz, int mode, double pw, double swing, double phase, int submode, double ratio);

/* ---- ramp: at a trigger it drops to 0, waits, then rises to 1 ---- */
typedef struct { double t; float y; int on; } so_ramp;
static inline float ramp_run(so_ramp *r, double dt, double delay, double rise, int loop) {
  if (!r->on) return r->y = 1;
  r->t += dt;
  double x = r->t - delay;
  if (x <= 0) return r->y = 0;
  if (rise < 1e-5) rise = 1e-5;
  if (x >= rise) { if (loop) { r->t = delay + fmod(x, rise); return r->y = (float)((r->t - delay) / rise); } return r->y = 1; }
  return r->y = (float)(x / rise);
}

/* ---- a touch curve: (0,y0) (x1,y1) (x2,y2) (1,y3), each stretch bent by p ---- */
/* LAW curve (measured on group curve: a pressure ramp through a bent curve into pitch): a stretch bends as
   y = (1 + q) u / (1 - q + 2 q u), u and y 0..1 across it, q = 0.913 p; p > 0 bows it up (a fast start), p < 0
   down. Read at u = 0.5 for p = 0.25, 0.5, 0.75, 1 and -0.75, q / p is 0.912, 0.916, 0.915, 0.903, 0.92; the form
   holds along the whole stretch to within the reading (0.01). */
#define LAW_SPLINE_Q 0.913
static inline double so_spline(const double *c, double x) {
  double x0, x1, y0, y1, p;
  x = x < 0 ? 0 : x > 1 ? 1 : x;
  if (x < c[SP_X1]) { x0 = 0; x1 = c[SP_X1]; y0 = c[SP_Y0]; y1 = c[SP_Y1]; p = c[SP_P01]; }
  else if (x < c[SP_X2]) { x0 = c[SP_X1]; x1 = c[SP_X2]; y0 = c[SP_Y1]; y1 = c[SP_Y2]; p = c[SP_P12]; }
  else { x0 = c[SP_X2]; x1 = 1; y0 = c[SP_Y2]; y1 = c[SP_Y3]; p = c[SP_P23]; }
  if (x1 - x0 < 1e-9) return y1;
  double u = (x - x0) / (x1 - x0);
  p = (p > 1 ? 1 : p < -1 ? -1 : p) * LAW_SPLINE_Q;
  return y0 + (y1 - y0) * ((1 + p) * u / (1 - p + 2 * p * u));
}

/* ---- the filter: four equal stages in a row, a way back around them, and a mix of what stands between them ----
 * LAW filter (measured, groups filter and drive; engines/strobe2-laws.md): it runs two steps for each sample of the
 * voice, so at four times the output rate. A stage is the plain step y += g (in - W(y)), each fed by the stage before
 * as that one stands after the same step, with its pole where the bilinear rule would put it, g = 2 t / (1 + t),
 * t = tan(pi fc / rate), and W(y) = y but for a small uneven part. What comes back is the fourth stage as it stood two steps ago. The mix is taken at both steps and
 * halved, which is what makes the high-pass modes a little quieter and the notches a little sharp near the top.
 * What goes in carries a small fixed offset: it is what gives the drive its even overtones, and, since two slow low
 * cuts after the mix take it out again, what makes the slow thump at the start of a note in every mode that lets the
 * bottom through. */
typedef struct { float y[4], h[2], dc[3], bias, bk, p; } so_filt;      /* dc: the three low cuts; bias: the offset as it has come in so far; bk: how fast it comes; p: the level follower's meter */
typedef struct { float c[5]; } so_fmode;                             /* mix of what goes in and what stands after stages 1..4 */
extern const so_fmode so_fmodes[FM_COUNT];
#define LAW_FILT_SAG 0.75f      /* LAW filter: the way back weakens as k (1 - 0.75 g^2), which keeps a peak's height up to the ceiling (fitted at Res 90 %, Cutoff 60 to 96 st) */
#define LAW_FILT_EVEN 0.00133f  /* LAW filter: a stage lets go a little unevenly, y += g (in - y + 0.00133 y^2), in units of a 100 % wave at 0 dB drive (a sine's 2nd overtone: -55.2 dB through L4, -60.3 through L2, 6 dB more for every 6 dB of drive; its angle says it is the stage's own level that is squared) */
#define LAW_FILT_FAR 64.0f      /* LAW filter: guessed; past this a stage's uneven part grows no more (the level gives way between +24 and +36 dB of drive) */
#define LAW_FILT_BACK 1.8f      /* LAW filter: what comes back is pressed, y - y |y| / (4 x 1.8) up to twice 1.8 and level at 1.8 beyond (with Res 80 % a sine's 3rd overtone stands at -39 dB at 0 dB drive and gains 6 to 8 dB for every 6 dB; at +24 dB the loop has nearly let go) */
static inline float so_back(float y) { float a = fabsf(y); return a < 2 * LAW_FILT_BACK ? y - y * a * (0.25f / LAW_FILT_BACK) : y < 0 ? -LAW_FILT_BACK : LAW_FILT_BACK; }
#define LAW_FILT_BIAS (-0.050f) /* LAW filter: the offset on what goes in, same units (the thump's size against a sine, the same at every drive below -12 dB; falls as 1 / drive above, and as 1 / (1 + 4 Res)) */
#define LAW_FILT_BIAS_T 0.0045 /* LAW filter: on a voice's first note the offset comes in as a one-pole of 4.5 ms (group thump: the thump peaks 10.5 ms in, not 2) */
#define LAW_FILT_KINK 0.0287f   /* LAW filter: after the level is made up the wave is pressed a little, o / (1 + 0.0287 |o|): a sine's 3rd overtone stands at -40.9 dB from -12 to +18 dB of drive and falls with the level below */
static inline float so_sat(float y) { float u = y > LAW_FILT_FAR ? LAW_FILT_FAR : y < -LAW_FILT_FAR ? -LAW_FILT_FAR : y; return y - LAW_FILT_EVEN * u * u; }
static inline float filt_run(so_filt *f, float x, float g, float k, const float *c, float cut) {
  float y0 = f->y[0], y1 = f->y[1], y2 = f->y[2], y3 = f->y[3], h0 = f->h[0], h1 = f->h[1], acc = 0;
  f->bias += f->bk * (LAW_FILT_BIAS - f->bias);
  k *= 1 - LAW_FILT_SAG * g * g; x += f->bias;
  float rest = f->bias / (1 + k);                    /* where the offset leaves the fourth stage at rest: the press on the way back is centred there (with Res 80 % a sine's 2nd overtone stays as low as without) */
  for (int s = 0; s < 2; s++) {
    float u = x - k * (so_back(h1 - rest) + rest);
    y0 += g * (u - so_sat(y0)); y1 += g * (y0 - so_sat(y1)); y2 += g * (y1 - so_sat(y2)); y3 += g * (y2 - so_sat(y3));
    h1 = h0; h0 = y3;
    acc += c[0] * u + c[1] * y0 + c[2] * y1 + c[3] * y2 + c[4] * y3;
  }
  f->y[0] = y0; f->y[1] = y1; f->y[2] = y2; f->y[3] = y3; f->h[0] = h0; f->h[1] = h1;
  acc *= 0.5f;
  f->dc[1] += cut * (acc - f->dc[1]); acc -= f->dc[1];
  return acc;
}
#endif
