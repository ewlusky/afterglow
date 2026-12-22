/* rack_mod.c - RACK's moving kinds: Amber Chorus, Chorus, Flanger, Phaser, PhaseArray, FreqShift, RingMod and
 * RingModAnalog.
 * Measured so far (one made-up preset each, 22 Dec 2026): a Pitch of "+0 st" is C4 (ring modulator, shifter); the ring
 * modulator's line comes out 12.6 dB under the input; the shifter moves a tone by C4 (2^(st/12) - 1) Hz at +12 st and
 * comes out 5 dB down; the flanger is two lines, each coming round on itself, the input beside them, all of it at 0.315.
 * The rest is first form from the manual and from the published designs named at each kind, and says LAW.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "rack_int.h"

#define WET { "WetMix", RK_PCT, RT_LIN, 0, 100, 100, NULL }
#define ONOFF(n, d) { n, RK_ONOFF, RT_STEP, 0, 1, d, NULL }
#define PCT(n, d) { n, RK_PCT, RT_LIN, 0, 100, d, NULL }
#define TWO_PI (2.0 * RK_PI)

static void line_take(rk_place *p, rk_dl *d, double seconds) {
  size_t got; d->b = rk_take(p, (size_t)(seconds * p->rate) + 8, 64, &got); d->n = (int)got; d->w = 0;
}
static inline double turn(double *ph, double inc) { *ph += inc; if (*ph >= 1.0) *ph -= 1.0; return *ph; }

/* ================================================================= Amber Chorus ============================== */
/* The string machines' ensemble: bucket-brigade lines side by side, each swept by a slow and a fast wave at once, the
 * lines a third of a turn apart (the circuit is described in J. Haible's notes on the Solina's chorus and in many
 * service manuals). One take so far (mode 1981, Speed 50 %): movement near 0.4 Hz and 2.86 Hz, three voices' worth of
 * beating. LAW: the numbers of every mode, and what Speed does to the two waves. */
enum { C_WET, C_POWER, C_MODE, C_SPEED, C_SPREAD, C_BRIGHT, C_N };
static const rk_ctl amber_ctl[C_N] = { WET, ONOFF("Power", 1), { "Mode", RK_NUM, RT_STEP, 1975, 1986, 1981, NULL }, PCT("Speed", 50), PCT("Spread", 100), ONOFF("Bright", 1) };
typedef struct { int lines; double base_ms, slow_ms, fast_ms, slow_hz, fast_hz; } amber_mode;
static const amber_mode amber_modes[] = {      /* LAW, all of it: the years name circuits the manual does not */
  { 3, 5.0, 1.10, 0.16, 0.60, 6.0 },           /* 1975: three lines, slow and fast */
  { 1, 7.0, 2.20, 0.00, 0.50, 0.0 },           /* 1977: one line, one slow wave */
  { 3, 5.0, 1.00, 0.18, 0.42, 2.86 },          /* 1981: measured rates */
  { 2, 4.0, 1.50, 0.00, 0.50, 0.0 },           /* 1984: two lines moving against each other */
  { 2, 6.0, 2.00, 0.10, 0.35, 4.0 },           /* 1985 */
  { 3, 8.0, 1.60, 0.25, 0.30, 5.0 } };         /* 1986 */
typedef struct { rk_dl d; rk_p1 tone[3]; double slow, fast, inc_s, inc_f, spread; const amber_mode *m; int on, bright; rk_p1 lo[2], hi[2]; } amber_st;
RK_FITS(amber_st);
static void amber_set(rk_place *p) {
  amber_st *s = RK_ST_OF(amber_st, p); const float *v = p->v; int yr = (int)(v[C_MODE] + 0.5f);
  double sp = pow(4.0, (rk_clamp(v[C_SPEED], 0, 100) - 50.0) / 50.0);       /* LAW: a quarter to four times the 50 % rate */
  s->m = &amber_modes[yr <= 1975 ? 0 : yr <= 1979 ? 1 : yr <= 1982 ? 2 : yr == 1984 || yr == 1983 ? 3 : yr == 1985 ? 4 : 5];
  s->inc_s = s->m->slow_hz * sp / p->rate; s->inc_f = s->m->fast_hz * sp / p->rate;
  s->spread = rk_clamp(v[C_SPREAD] / 100.0, 0, 1); s->on = v[C_POWER] > 0.5f; s->bright = v[C_BRIGHT] > 0.5f;
  for (int i = 0; i < 3; i++) rk_p1_set(&s->tone[i], 9000.0, p->rate);     /* LAW: what a bucket-brigade line's filters leave */
  for (int c = 0; c < 2; c++) { rk_p1_set(&s->lo[c], 150.0, p->rate); rk_p1_set(&s->hi[c], 4200.0, p->rate); }   /* LAW: the string filters */
}
static void amber_start(rk_place *p) { amber_st *s = RK_ST_OF(amber_st, p); line_take(p, &s->d, 0.05); amber_set(p); }
static void amber_run(rk_place *p, float *l, float *r, int n) {
  amber_st *s = RK_ST_OF(amber_st, p); const amber_mode *m = s->m; double ms = p->rate / 1000.0;
  if (!s->on) return;
  for (int i = 0; i < n; i++) {
    double x = 0.5 * (l[i] + r[i]), v[3] = { 0, 0, 0 }, a, b;
    turn(&s->slow, s->inc_s); turn(&s->fast, s->inc_f);
    rk_dl_put(&s->d, (float)x);
    for (int k = 0; k < m->lines; k++) {
      double off = (double)k / m->lines;
      double d = m->base_ms + m->slow_ms * sin(TWO_PI * (s->slow + off)) + m->fast_ms * sin(TWO_PI * (s->fast + off));
      v[k] = rk_p1_lp(&s->tone[k], rk_dl_herm(&s->d, d * ms));
    }
    /* the lines across the two sides: first left, last right, a middle one in both; Spread 0 % puts all in the middle */
    if (m->lines == 3) { a = v[0] + 0.5 * v[1]; b = v[2] + 0.5 * v[1]; }
    else if (m->lines == 2) { a = v[0]; b = v[1]; }
    else { a = v[0]; b = v[0]; }
    { double mid = 0.5 * (a + b), side = 0.5 * (a - b) * s->spread, g = m->lines == 3 ? 0.62 : m->lines == 2 ? 0.9 : 0.9;   /* LAW level */
      a = g * (mid + side); b = g * (mid - side); }
    if (!s->bright) { a = rk_p1_lp(&s->hi[0], rk_p1_hp(&s->lo[0], a)); b = rk_p1_lp(&s->hi[1], rk_p1_hp(&s->lo[1], b)); }
    l[i] = (float)a; r[i] = (float)b;
  }
}
const rk_fx rk_fx_amberchorus = { "Amber Chorus", "VChorusAmber", amber_ctl, C_N, amber_start, amber_set, amber_run, 0 };

/* ================================================================= Chorus ==================================== */
/* A swept line beside the input, one a side. One take (1 Hz, Depth 50 %): each side is two equal parts of about 0.64
 * (left) that cancel fully at times, and the line swings by nearly 5 ms. LAW: the line's middle, the sides' quarter
 * turn, what Spread does. */
enum { H_WET, H_FREQ, H_DEPTH, H_SPREAD, H_N };
static const rk_ctl chorus_ctl[H_N] = { WET, { "Freq", RK_HZ, RT_LOG, 0.01f, 5, 1, NULL }, PCT("Depth", 50), PCT("Spread", 100) };
typedef struct { rk_dl d[2]; double ph, inc, depth, spread; } chorus_st;
RK_FITS(chorus_st);
static void chorus_set(rk_place *p) {
  chorus_st *s = RK_ST_OF(chorus_st, p);
  s->inc = rk_clamp(p->v[H_FREQ], 0.001, 20) / p->rate; s->depth = rk_clamp(p->v[H_DEPTH] / 100.0, 0, 1); s->spread = rk_clamp(p->v[H_SPREAD] / 100.0, 0, 1);
}
static void chorus_start(rk_place *p) { chorus_st *s = RK_ST_OF(chorus_st, p); line_take(p, &s->d[0], 0.06); line_take(p, &s->d[1], 0.06); chorus_set(p); }
static void chorus_run(rk_place *p, float *l, float *r, int n) {
  chorus_st *s = RK_ST_OF(chorus_st, p); double ms = p->rate / 1000.0;
  for (int i = 0; i < n; i++) {
    double ph = turn(&s->ph, s->inc), a, b, mid, side;
    rk_dl_put(&s->d[0], l[i]); rk_dl_put(&s->d[1], r[i]);
    a = rk_dl_herm(&s->d[0], (8.0 + 4.8 * s->depth * sin(TWO_PI * ph)) * ms);
    b = rk_dl_herm(&s->d[1], (8.0 + 4.8 * s->depth * sin(TWO_PI * (ph + 0.25))) * ms);
    mid = 0.5 * (a + b); side = 0.5 * (a - b) * s->spread;
    l[i] = (float)(0.64 * (l[i] + mid + side)); r[i] = (float)(0.64 * (r[i] + mid - side));
  }
}
const rk_fx rk_fx_chorus = { "Chorus", "VChorusS", chorus_ctl, H_N, chorus_start, chorus_set, chorus_run, 0 };

/* ================================================================= Flanger =================================== */
/* One take (a click; 0.5 Hz, Depth 50 %, Pos 1 ms, Feedback 40 %, Spread 0 %, Phase 180 deg): the input at 0.315, and
 * two lines, then 2.72 and 3.72 ms long, each coming round on itself at about 0.58 a time; each side hears one line
 * at 0.70 and the other at 0.33 of the input's size. LAW: how the times follow Pos and Depth, how Feedback's 40 %
 * becomes 0.58, what Spread does beyond 0 %. */
enum { L_WET, L_FREQ, L_DEPTH, L_POS, L_FB, L_SPREAD, L_PHASE, L_MODE, L_N };
static const rk_ctl flanger_ctl[L_N] = { WET, { "Freq", RK_HZ, RT_LOG, 0.01f, 5, 0.5f, NULL }, PCT("Depth", 50), { "Pos", RK_MS, RT_LIN, 0, 15, 1, NULL }, PCT("Feedback", 40),
  PCT("Spread", 0), { "Phase", RK_DEG, RT_LIN, 0, 360, 180, NULL }, { "Mode", RK_ENUM, RT_STEP, 0, 1, 0, "+ve\0-ve\0" } };
typedef struct { rk_dl d[2]; double ph, inc, depth, pos, fb, near, far, off, sign; } flanger_st;
RK_FITS(flanger_st);
static void flanger_set(rk_place *p) {
  flanger_st *s = RK_ST_OF(flanger_st, p); const float *v = p->v; double sp = rk_clamp(v[L_SPREAD] / 100.0, 0, 1);
  s->inc = rk_clamp(v[L_FREQ], 0.001, 20) / p->rate; s->depth = rk_clamp(v[L_DEPTH] / 100.0, 0, 1); s->pos = rk_clamp(v[L_POS], 0, 15);
  s->fb = pow(rk_clamp(v[L_FB] / 100.0, 0, 1), 0.6); if (s->fb > 0.97) s->fb = 0.97;
  s->far = 0.33 * (1.0 - sp); s->near = 0.70 + 0.33 * sp; s->off = rk_clamp(v[L_PHASE], 0, 360) / 360.0; s->sign = v[L_MODE] > 0.5f ? -1.0 : 1.0;
}
static void flanger_start(rk_place *p) { flanger_st *s = RK_ST_OF(flanger_st, p); line_take(p, &s->d[0], 0.04); line_take(p, &s->d[1], 0.04); flanger_set(p); }
static void flanger_run(rk_place *p, float *l, float *r, int n) {
  flanger_st *s = RK_ST_OF(flanger_st, p); double ms = p->rate / 1000.0;
  for (int i = 0; i < n; i++) {
    double ph = turn(&s->ph, s->inc), in[2] = { l[i], r[i] }, y[2];
    for (int c = 0; c < 2; c++) {
      double d = s->pos + 2.2 + 2.0 * s->depth * sin(TWO_PI * (ph + (c ? s->off : 0.0)));
      y[c] = rk_dl_herm(&s->d[c], (d < 0.05 ? 0.05 : d) * ms);
      rk_dl_put(&s->d[c], (float)(in[c] + s->fb * y[c] + RK_TINY));
    }
    l[i] = (float)(0.315 * (in[0] + s->sign * (s->near * y[1] + s->far * y[0])));
    r[i] = (float)(0.315 * (in[1] + s->sign * (s->near * y[0] + s->far * y[1])));
  }
}
const rk_fx rk_fx_flanger = { "Flanger", "VFlangerS", flanger_ctl, L_N, flanger_start, flanger_set, flanger_run, 0 };

/* ================================================================= Phaser ==================================== */
/* A row of 4, 6, 8 or 12 first-order all-passes sharing one corner, swept in pitch by a wave, what leaves the row
 * coming back to its head with either sign (the textbook phaser: J. O. Smith, "Physical Audio Signal Processing",
 * "Phasing with First-Order Allpass Filters"). All wet it is the row alone; the notches come from WetMix.
 * Measured (50 takes, 22 Dec, within -49 dB of the original but at the highest corner and Res 95 %): the corner at C4
 * for "+0 st", the sign of a "-" mode, the loop (PH_HP), the wave (a triangle, at its lowest on a whole number of its
 * lengths of the song, Depth st either way), the note lengths (a "4 note" is four whole notes), Phase as the right
 * side's place on the wave. LAW still: Sync Freq (Rate then read as seconds a turn, free from the song). */
enum { R_WET, R_MODE, R_PITCH, R_RES, R_DEPTH, R_RATE, R_SYNC, R_PHASE, R_N };
static const rk_ctl phaser_ctl[R_N] = { WET, { "Mode", RK_ENUM, RT_STEP, 0, 7, 4, "P4-\0P4+\0P6-\0P6+\0P8-\0P8+\0P12-\0P12+\0" }, { "Pitch", RK_ST, RT_LIN, -36, 72, 24, NULL },
  PCT("Res", 0), { "Depth", RK_ST, RT_LIN, 0, 48, 0, NULL }, { "Rate", RK_NOTE, RT_NOTES, 1.f / 64, 16, 1, NULL }, { "Sync", RK_ENUM, RT_STEP, 0, 1, 0, "Beats\0Freq\0" },
  { "Phase", RK_DEG, RT_LIN, 0, 360, 0, NULL } };
#define PH_HP 100.0     /* measured (a click, Res 25 to 95 %): the loop gives back Res times what left the row, a frame
                           late, through a one-pole low cut at 100 Hz */
typedef struct { double z[2][12], back[2], hx[2], ph, inc, fb, pitch, depth, off, sign, hc; int stages; } phaser_st;
RK_FITS(phaser_st);
static void phaser_set(rk_place *p) {
  phaser_st *s = RK_ST_OF(phaser_st, p); const float *v = p->v; int mode = (int)(v[R_MODE] + 0.5f);
  static const int stages[4] = { 4, 6, 8, 12 };
  if (mode < 0) mode = 0;
  if (mode > 7) mode = 7;
  s->stages = stages[mode / 2]; s->fb = (mode & 1 ? 1.0 : -1.0) * rk_clamp(v[R_RES] / 100.0, 0, 0.995);
  s->hc = exp(-2 * RK_PI * PH_HP / p->rate);
  s->sign = mode & 1 ? 1.0 : -1.0;               /* measured: a "-" mode's row comes out the other way up (all wet, the same sound) */
  s->pitch = v[R_PITCH]; s->depth = rk_clamp(v[R_DEPTH], 0, 48); s->off = rk_clamp(v[R_PHASE], 0, 360) / 360.0;
  s->inc = 1.0 / (rk_note_s(p, v[R_RATE], v[R_SYNC] > 0.5f) * p->rate);
}
static void phaser_start(rk_place *p) { phaser_set(p); }
static void phaser_run(rk_place *p, float *l, float *r, int n) {
  phaser_st *s = RK_ST_OF(phaser_st, p); float *io[2] = { l, r }; double ph0;
  if (p->v[R_SYNC] < 0.5f && p->v[R_RATE] > 0) s->ph = fmod(p->beat / (4.0 * p->v[R_RATE]), 1.0);   /* Beats: on the song */
  ph0 = s->ph;
  for (int c = 0; c < 2; c++) {
    double ph = ph0;
    for (int i = 0; i < n; i++) {
      double w, a, x;
      turn(&ph, s->inc);
      { double q = ph + (c ? s->off : 0.0); q -= floor(q);           /* a triangle, lowest at the head of its turn */
        w = RK_C4 * rk_st(s->pitch + s->depth * (1.0 - 4.0 * fabs(q - 0.5))) / p->rate; if (w > 0.49) w = 0.49; }
      a = -exp(-TWO_PI * w);                 /* measured: this, not the bilinear tan(), holds the high corners (+72 st) */
      x = io[c][i] + s->fb * s->back[c];
      for (int k = 0; k < s->stages; k++) { double y = a * x + s->z[c][k]; s->z[c][k] = x - a * y; x = y; }
      s->back[c] = s->hc * (s->back[c] + x - s->hx[c]) + RK_TINY; s->hx[c] = x; io[c][i] = (float)(s->sign * x);
    }
    if (c) s->ph = ph;
  }
}
const rk_fx rk_fx_phaser = { "Phaser", "VPhaser12", phaser_ctl, R_N, phaser_start, phaser_set, phaser_run, 0 };

/* ================================================================= PhaseArray ================================ */
/* Four sine waves whose phase the input pushes about (manual); one take (a saw, Depth 0 %) shows they sound only
 * as loud as the input is at the moment: a follower with Attack and Release sets their level. LAW: the level, how
 * Stack's fraction and Width share them out, the depth of the push, DepthComp (not used here). */
enum { A_WET, A_PITCH, A_MODE, A_STACK, A_WIDTH, A_SPREAD, A_ATTACK, A_RELEASE, A_DEPTH, A_COMP, A_N };
static const rk_ctl phasearray_ctl[A_N] = { WET, { "Pitch", RK_ST, RT_LIN, -36, 36, -12, NULL }, { "Mode", RK_ENUM, RT_STEP, 0, 2, 0, "A\0B\0C\0" }, { "Stack", RK_NUM, RT_LIN, 1, 4, 2.5f, NULL },
  PCT("Width", 50), PCT("Spread", 0), { "Attack", RK_MS, RT_LOG, 0.1f, 100, 1, NULL }, { "Release", RK_MS, RT_LOG, 1, 1000, 10, NULL }, PCT("Depth", 0), PCT("DepthComp", 0) };
typedef struct { double ph[4], inc[4], amp[4], pl[4], pr[4], depth; rk_env env; } parray_st;
RK_FITS(parray_st);
static void parray_set(rk_place *p) {
  parray_st *s = RK_ST_OF(parray_st, p); const float *v = p->v; int mode = (int)(v[A_MODE] + 0.5f);
  static const double away[3][4] = { { 0, -12, 12, -5 }, { 0, -11, 12, 7 }, { 0, 11, -12, -4 } };   /* the manual's table, semitones at Spread 100 % */
  double stack = rk_clamp(v[A_STACK], 1, 4), sp = rk_clamp(v[A_SPREAD] / 100.0, 0, 1), width = rk_clamp(v[A_WIDTH] / 100.0, 0, 1);
  if (mode < 0) mode = 0;
  if (mode > 2) mode = 2;
  for (int k = 0; k < 4; k++) {
    double pan = 0.5 + width * (k == 0 ? 0 : k == 1 ? -0.5 : k == 2 ? 0.5 : -0.25);
    s->inc[k] = RK_C4 * rk_st(v[A_PITCH] + sp * away[mode][k]) / p->rate;
    s->amp[k] = rk_clamp(stack - k, 0, 1);
    s->pl[k] = cos(0.5 * RK_PI * pan) * 1.41421356; s->pr[k] = sin(0.5 * RK_PI * pan) * 1.41421356;
  }
  s->depth = 8.0 * rk_clamp(v[A_DEPTH] / 100.0, 0, 1);
  rk_env_set(&s->env, v[A_ATTACK], v[A_RELEASE], p->rate);
}
static void parray_start(rk_place *p) { parray_set(p); }
static void parray_run(rk_place *p, float *l, float *r, int n) {
  parray_st *s = RK_ST_OF(parray_st, p);
  for (int i = 0; i < n; i++) {
    double x = 0.5 * (l[i] + r[i]), e = rk_env_run(&s->env, fabs(x)), a = 0, b = 0;
    for (int k = 0; k < 4; k++) if (s->amp[k] > 0) {
      double y = s->amp[k] * sin(TWO_PI * (turn(&s->ph[k], s->inc[k]) + s->depth * x));
      a += s->pl[k] * y; b += s->pr[k] * y;
    } else turn(&s->ph[k], s->inc[k]);
    l[i] = (float)(0.66 * e * a); r[i] = (float)(0.66 * e * b);
  }
}
const rk_fx rk_fx_phasearray = { "PhaseArray", "VPhaseArray", phasearray_ctl, A_N, parray_start, parray_set, parray_run, 0 };

/* ================================================================= FreqShift ================================= */
/* Every part of the sound moved by the same number of Hz: the sound and a copy a quarter turn ahead of it, each times
 * a quarter-turn pair of a slow wave, added (single-sideband modulation; H. Bode and R. Moog, "A High-Accuracy
 * Frequency Shifter for Professional Audio Applications", JAES 1972). The quarter-turn copy comes from two rows of
 * four all-passes; their eight numbers are O. Niemitalo's ("Hilbert transform", yehar.com), and racktest proves the
 * quarter turn they give instead of trusting them. */
enum { S_WET, S_PITCH, S_AMP, S_N };
static const rk_ctl freqshift_ctl[S_N] = { WET, { "Pitch", RK_ST, RT_LIN, -36, 36, 0, NULL }, { "Amp", RK_DB, RT_DBOO, -60, 12, 0, NULL } };
typedef struct { double q[2][33], ph, inc, amp; } shift_st;
RK_FITS(shift_st);
static const double quarter_a[4] = { 0.6923878, 0.9360654322959, 0.9882295226860, 0.9987488452737 };
static const double quarter_b[4] = { 0.4021921162426, 0.8561710882420, 0.9722909545651, 0.9952884791278 };
/* one row: four all-passes of the form y = c^2 (x + y'') - x''; m holds x', x'', y', y'' of each */
static inline double quarter_row(const double *co, double *m, double x) {
  for (int k = 0; k < 4; k++) {
    double c2 = co[k] * co[k], y = c2 * (x + m[12 + k]) - m[4 + k];
    m[4 + k] = m[k]; m[k] = x; m[12 + k] = m[8 + k]; m[8 + k] = y; x = y;
  }
  return x;
}
void rk_quarter_turn(double *m, double x, double *same, double *ahead) {   /* m: 33 doubles, silent at the start */
  double a = quarter_row(quarter_a, m, x), b = quarter_row(quarter_b, m + 16, x);
  *same = m[32]; m[32] = a; *ahead = b;                 /* the first row waits one frame; the second is a quarter turn ahead of it */
}
static void shift_set(rk_place *p) {
  shift_st *s = RK_ST_OF(shift_st, p); double st = rk_clamp(p->v[S_PITCH], -36, 36);
  /* measured at +12 st: a tone moves up by C4. LAW: the same law below zero, mirrored */
  s->inc = (st >= 0 ? 1.0 : -1.0) * RK_C4 * (rk_st(fabs(st)) - 1.0) / p->rate;
  s->amp = 0.562 * rk_lin(p->v[S_AMP]);                 /* measured: 5.0 dB down at "0 dB" */
}
static void shift_start(rk_place *p) { shift_set(p); }
static void shift_run(rk_place *p, float *l, float *r, int n) {
  shift_st *s = RK_ST_OF(shift_st, p); float *io[2] = { l, r }; double ph0 = s->ph;
  for (int c = 0; c < 2; c++) {
    double ph = ph0;
    for (int i = 0; i < n; i++) {
      double same, b;
      rk_quarter_turn(s->q[c], io[c][i], &same, &b);
      ph += s->inc;
      if (ph >= 1.0) ph -= 1.0;
      if (ph < 0.0) ph += 1.0;
      io[c][i] = (float)(s->amp * (same * cos(TWO_PI * ph) + b * sin(TWO_PI * ph)));   /* cos(a + b): up for a rising wave */
    }
    if (c) s->ph = ph;
  }
}
const rk_fx rk_fx_freqshift = { "FreqShift", "VFreqShifterS", freqshift_ctl, S_N, shift_start, shift_set, shift_run, 0 };

/* ================================================================= RingMod =================================== */
/* The input times a wave of its own. Measured: Pitch "+0 st" is C4, and a sine comes out as its sum line 12.6 dB down
 * (the wave at 0.468). LAW: the other shapes' levels, Drive's curve, the noises. */
enum { M_WET, M_DRIVE, M_MODE, M_PITCH, M_N };
static const rk_ctl ringmod_ctl[M_N] = { WET, { "Drive", RK_DB, RT_LIN, -12, 24, 0, NULL }, { "Mode", RK_ENUM, RT_STEP, 0, 6, 0, "Sin\0Tri\0Saw\0Sqr\0Par\0White\0Pink\0" },
  { "Pitch", RK_ST, RT_LIN, -72, 72, 0, NULL } };
typedef struct { double ph, inc, drive; int mode; unsigned seed; double pink[3]; } ring_st;
RK_FITS(ring_st);
static inline double noise(unsigned *seed) { *seed = *seed * 1664525u + 1013904223u; return (double)(int)(*seed) / 2147483648.0; }
static inline double shape(int mode, double ph) {
  switch (mode) {
    case 1: return ph < 0.25 ? 4 * ph : ph < 0.75 ? 2 - 4 * ph : 4 * ph - 4;
    case 2: return 2 * ph - 1;
    case 3: return ph < 0.5 ? 1 : -1;
    case 4: { double t = 2 * ph - 1; return 1 - 2 * t * t; }             /* parabola */
    default: return sin(TWO_PI * ph);
  }
}
static void ring_set(rk_place *p) {
  ring_st *s = RK_ST_OF(ring_st, p);
  s->inc = RK_C4 * rk_st(rk_clamp(p->v[M_PITCH], -72, 72)) / p->rate; if (s->inc > 0.49) s->inc = 0.49;
  s->drive = rk_lin(p->v[M_DRIVE]); s->mode = (int)(p->v[M_MODE] + 0.5f);
}
static void ring_start(rk_place *p) { ring_st *s = RK_ST_OF(ring_st, p); s->seed = 22222u; ring_set(p); }
static void ring_run(rk_place *p, float *l, float *r, int n) {
  ring_st *s = RK_ST_OF(ring_st, p);
  for (int i = 0; i < n; i++) {
    double c;
    turn(&s->ph, s->inc);
    if (s->mode == 5) c = noise(&s->seed);
    else if (s->mode == 6) {                             /* white through three one-poles: Paul Kellet's economy pink */
      double w = noise(&s->seed);
      s->pink[0] = 0.99765 * s->pink[0] + w * 0.0990460; s->pink[1] = 0.96300 * s->pink[1] + w * 0.2965164; s->pink[2] = 0.57000 * s->pink[2] + w * 1.0526913;
      c = 0.25 * (s->pink[0] + s->pink[1] + s->pink[2] + w * 0.1848);
    } else c = shape(s->mode, s->ph);
    l[i] = (float)(0.468 * c * tanh(s->drive * l[i])); r[i] = (float)(0.468 * c * tanh(s->drive * r[i]));
  }
}
const rk_fx rk_fx_ringmod = { "RingMod", "VRingModS", ringmod_ctl, M_N, ring_start, ring_set, ring_run, 0 };

/* ================================================================= RingModAnalog ============================= */
/* The four-diode ring: the wave and half the input meet in the diodes with both signs, and the difference of what
 * passes is heard (J. Parker, "A Simple Digital Model of the Diode-Based Ring-Modulator", DAFx-11). One take, whose
 * wave lay an octave under the input so that every line fell on another: nothing of it is measured yet. LAW: the
 * diode's knee, the levels, Drive, Tone. */
enum { N_WET, N_DRIVE, N_MODE, N_PITCH, N_TONE, N_N };
static const rk_ctl ringanalog_ctl[N_N] = { WET, PCT("Drive", 50), { "Mode", RK_ENUM, RT_STEP, 0, 3, 0, "Sin\0Tri\0Sin3\0Sin9\0" }, { "Pitch", RK_ST, RT_LIN, -72, 72, -12, NULL },
  { "Tone", RK_PCT, RT_LIN, -100, 100, 0, NULL } };
typedef struct { double ph, inc, drive; int mode, tone_on; rk_p1 tone[2]; } ringa_st;
RK_FITS(ringa_st);
/* a diode as Parker draws it: nothing below vb, a parabola up to vl, a straight line of slope h after */
static inline double diode(double v) {
  const double vb = 0.2, vl = 0.4, h = 4.0;
  if (v <= vb) return 0;
  if (v <= vl) return h * (v - vb) * (v - vb) / (2 * vl - 2 * vb);
  return h * v - h * vl + h * (vl - vb) * (vl - vb) / (2 * vl - 2 * vb);
}
static void ringa_set(rk_place *p) {
  ringa_st *s = RK_ST_OF(ringa_st, p); double tone = rk_clamp(p->v[N_TONE] / 100.0, -1, 1);
  s->inc = RK_C4 * rk_st(rk_clamp(p->v[N_PITCH], -72, 72)) / p->rate; if (s->inc > 0.49) s->inc = 0.49;
  s->drive = pow(10.0, (rk_clamp(p->v[N_DRIVE], 0, 100) - 50.0) / 50.0 * 1.2);       /* LAW: 24 dB either way of 50 % */
  s->mode = (int)(p->v[N_MODE] + 0.5f); s->tone_on = tone > 0.01;
  for (int c = 0; c < 2; c++) rk_p1_set(&s->tone[c], 20000.0 * pow(0.01, tone > 0 ? tone : 0), p->rate);
}
static void ringa_start(rk_place *p) { ringa_set(p); }
static void ringa_run(rk_place *p, float *l, float *r, int n) {
  ringa_st *s = RK_ST_OF(ringa_st, p); float *io[2] = { l, r };
  for (int i = 0; i < n; i++) {
    double ph = turn(&s->ph, s->inc), c = s->mode == 1 ? shape(1, ph) : sin(TWO_PI * ph);
    if (s->mode == 2) c = c * c * c;
    if (s->mode == 3) { double c3 = c * c * c; c = c3 * c3 * c3; }
    for (int k = 0; k < 2; k++) {
      double x = 0.5 * s->drive * io[k][i], y = diode(c + x) + diode(-c - x) - diode(c - x) - diode(x - c);
      y *= 0.25 / (s->drive > 1 ? sqrt(s->drive) : 1);
      io[k][i] = (float)(s->tone_on ? rk_p1_lp(&s->tone[k], y) : y);
    }
  }
}
const rk_fx rk_fx_ringanalog = { "RingModAnalog", "VRingModAnalogS", ringanalog_ctl, N_N, ringa_start, ringa_set, ringa_run, 0 };
