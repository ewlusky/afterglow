/* rack_verb.c - RACK's two rooms: FXverb (the large one, in two of every three presets) and TinCanVerb (the cheap one).
 * Both are first form: published building blocks set to what one take of each shows, not yet the originals' own
 * networks, which the takes still to come (early only, late only, each control swept) have to give away.
 *   - the first sounds: a line with taps (J. Moorer, "About This Reverberation Business", 1979);
 *   - the tail: delay lines feeding each other through a matrix that loses nothing, each with a filter that sets how
 *     long every pitch rings (J.-M. Jot and A. Chaigne, "Digital Delay Networks for Designing Artificial
 *     Reverberators", AES 1991), behind all-passes that thicken it (M. Schroeder, 1962).
 * Measured on FXverb's take (a click; Room 75, Decay 60, Density 50, Damping 50 / 50, gains 50, Predelay 0, Early and
 * Late 100): the click itself at 0.384 and eleven first sounds, the same on both sides, up to 143 ms; the tail's ring
 * by band (2.3 s at 500 Hz to 1 kHz, 0.94 s at 8 to 16 kHz); the sides drifting apart after 50 ms; 0.57 of the click's
 * energy in all. On TinCanVerb's (Size 50, Decay 60, Damp 35, Pinch 40, Squeeze 40): nothing for 13 ms, then a dense
 * burst that is 60 dB down after 0.1 s, the sides unlike from the start, 0.2 of the click's energy.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "rack_int.h"

#define WET { "WetMix", RK_PCT, RT_LIN, 0, 100, 100, NULL }
#define ONOFF(n, d) { n, RK_ONOFF, RT_STEP, 0, 1, d, NULL }
#define PCT(n, d) { n, RK_PCT, RT_LIN, 0, 100, d, NULL }

static void line_take(rk_place *p, rk_dl *d, double seconds) {
  size_t got; d->b = rk_take(p, (size_t)(seconds * p->rate) + 8, 64, &got); d->n = (int)got; d->w = 0;
}
static inline int fit_len(const rk_dl *d, double frames) { int n = (int)(frames + 0.5); return n < 1 ? 1 : n > d->n - 2 ? d->n - 2 : n; }
/* Schroeder's all-pass: every pitch as loud as it came, but spread in time */
typedef struct { rk_dl d; int len; double g; } allp;
static inline double allp_run(allp *a, double x) { double z = rk_dl_at(&a->d, a->len), v = x + a->g * z; rk_dl_put(&a->d, (float)(v + RK_TINY)); return z - a->g * v; }
/* one line of a tail: its length, and what it loses each round at the bottom and at the top of the pitches */
typedef struct { rk_dl d; int len; double keep, top; rk_p1 lp; } tail_line;
static void tail_line_set(tail_line *t, double seconds_ring, double top_share, double corner_hz, double rate) {
  double lo = pow(10.0, -3.0 * t->len / (rate * seconds_ring)), hi = pow(10.0, -3.0 * t->len / (rate * seconds_ring * top_share));
  t->keep = lo; t->top = hi / lo; rk_p1_set(&t->lp, corner_hz, rate);
}
static inline double tail_line_out(tail_line *t) { double o = rk_dl_at(&t->d, t->len), low = rk_p1_lp(&t->lp, o); return t->keep * (t->top * o + (1.0 - t->top) * low); }

/* ================================================================= FXverb ==================================== */
enum { X_WET, X_ROOM, X_DECAY, X_DENSITY, X_DAMPG, X_DAMPF, X_IN, X_OUT, X_PRE, X_EARLY, X_LATE, X_N };
static const rk_ctl fxverb_ctl[X_N] = { WET, PCT("Room Size", 75), PCT("Decay", 60), PCT("Density", 50), PCT("Damping Gain", 50), PCT("Damping Freq", 50),
  PCT("Input Gain", 50), PCT("Output Gain", 50), PCT("Predelay", 0), PCT("Early Gain", 100), PCT("Late Gain", 100) };
/* the first sounds at Room Size 75 %: ms after the click and size (measured, both sides the same) */
#define X_TAPS 11
static const float x_tap_ms[X_TAPS] = { 0, 46.39f, 50.61f, 75.22f, 82.06f, 84.82f, 92.53f, 113.67f, 123.27f, 123.99f, 142.60f };
static const float x_tap_g[X_TAPS] = { 0.384f, 0.096f, 0.096f, -0.1395f, -0.167f, -0.183f, -0.183f, 0.150f, -0.0714f, 0.1833f, 0.134f };
static const float x_line_ms[8] = { 31.7f, 37.1f, 41.3f, 47.9f, 53.3f, 59.9f, 67.1f, 73.3f };   /* LAW: the tail's lines at 75 % */
static const float x_allp_ms[4] = { 4.31f, 6.73f, 9.97f, 13.63f };                              /* LAW: the thickeners */
#define X_LATE_GAIN 0.33       /* LAW: sets the tail's share of the energy (0.21 of the click's at the take's settings) */
typedef struct {
  rk_dl pre, early; allp ap[4]; tail_line t[8];
  int pre_len, tap[X_TAPS], feed; double in, out, eg, lg;
} fxverb_st;
RK_FITS(fxverb_st);
static void fxverb_set(rk_place *p) {
  fxverb_st *s = RK_ST_OF(fxverb_st, p); const float *v = p->v; double ms = p->rate / 1000.0;
  double room = rk_clamp(v[X_ROOM], 1, 100) / 75.0;                       /* LAW: every time grows with Room Size in a straight line */
  /* LAW ring: 2.2 s at Decay 60 % (measured), doubling every 19 hundredths; longer in a larger room */
  double ring = 2.2 * pow(2.0, (rk_clamp(v[X_DECAY], 0, 100) - 60.0) / 19.2) * sqrt(room);
  double top = pow(0.22, rk_clamp(v[X_DAMPG], 0, 100) / 50.0);           /* LAW: the top rings 0.22 as long at 50 % (measured there) */
  double corner = 4000.0 * pow(8.0, (rk_clamp(v[X_DAMPF], 0, 100) - 50.0) / 50.0);
  double dens = 0.25 + 0.5 * rk_clamp(v[X_DENSITY], 0, 100) / 100.0;      /* LAW */
  s->in = pow(rk_clamp(v[X_IN], 0, 100) / 50.0, 2); s->out = pow(rk_clamp(v[X_OUT], 0, 100) / 50.0, 2);   /* LAW: 50 % leaves the level */
  s->eg = rk_clamp(v[X_EARLY], 0, 100) / 100.0; s->lg = X_LATE_GAIN * rk_clamp(v[X_LATE], 0, 100) / 100.0;
  s->pre_len = fit_len(&s->pre, 1 + 2.0 * rk_clamp(v[X_PRE], 0, 100) * ms);                               /* LAW: up to 200 ms */
  for (int i = 0; i < X_TAPS; i++) s->tap[i] = fit_len(&s->early, 1 + x_tap_ms[i] * room * ms);
  s->feed = s->tap[1];
  for (int i = 0; i < 4; i++) { s->ap[i].len = fit_len(&s->ap[i].d, x_allp_ms[i] * room * ms); s->ap[i].g = dens; }
  for (int i = 0; i < 8; i++) { s->t[i].len = fit_len(&s->t[i].d, x_line_ms[i] * room * ms); tail_line_set(&s->t[i], ring, top, corner, p->rate); }
}
static void fxverb_start(rk_place *p) {
  fxverb_st *s = RK_ST_OF(fxverb_st, p);
  line_take(p, &s->pre, 0.21); line_take(p, &s->early, 0.2);
  for (int i = 0; i < 4; i++) line_take(p, &s->ap[i].d, 0.02);
  for (int i = 0; i < 8; i++) line_take(p, &s->t[i].d, 0.1);
  fxverb_set(p);
}
static void fxverb_run(rk_place *p, float *l, float *r, int n) {
  fxverb_st *s = RK_ST_OF(fxverb_st, p);
  for (int i = 0; i < n; i++) {
    double x, e = 0, f, o[8], sum = 0, a, b;
    rk_dl_put(&s->pre, (float)(0.5 * (l[i] + r[i]) * s->in));
    x = rk_dl_at(&s->pre, s->pre_len);
    rk_dl_put(&s->early, (float)x);
    for (int k = 0; k < X_TAPS; k++) e += x_tap_g[k] * rk_dl_at(&s->early, s->tap[k]);
    f = rk_dl_at(&s->early, s->feed);                    /* the tail begins with the first of the first sounds */
    for (int k = 0; k < 4; k++) f = allp_run(&s->ap[k], f);
    for (int k = 0; k < 8; k++) { o[k] = tail_line_out(&s->t[k]); sum += o[k]; }
    sum *= 0.25;                                         /* Householder's matrix: each line minus a quarter of the sum of all */
    for (int k = 0; k < 8; k++) rk_dl_put(&s->t[k].d, (float)(f + o[k] - sum + RK_TINY));
    a = o[0] - o[2] + o[4] - o[6]; b = o[1] - o[3] + o[5] - o[7];
    /* LAW: the sides share a third of each other's tail (measured: they are 0.29 alike after 200 ms) */
    l[i] = (float)(s->out * (s->eg * e + s->lg * (a + 0.16 * b))); r[i] = (float)(s->out * (s->eg * e + s->lg * (b + 0.16 * a)));
  }
}
const rk_fx rk_fx_fxverb = { "FXverb", "VDSPFXpansionReverb", fxverb_ctl, X_N, fxverb_start, fxverb_set, fxverb_run };

/* ================================================================= TinCanVerb ================================ */
/* "A recreation of a low-end room reverb unit" (manual). LAW throughout but the numbers in the head of this file:
 * Decay as what each round of 7.2 ms keeps (60 % measured), Pinch as pulling the lines' lengths together, Squeeze as
 * shortening the thickeners, Freeze as losing nothing and hearing nothing new. */
enum { T_WET, T_SIZE, T_DECAY, T_DAMP, T_PINCH, T_SQUEEZE, T_FREEZE, T_N };
static const rk_ctl tincan_ctl[T_N] = { WET, PCT("Size", 50), PCT("Decay-Time", 60), PCT("Damp", 35), PCT("Pinch", 40), PCT("Squeeze", 40), ONOFF("Freeze", 0) };
static const float t_line_ms[4] = { 5.3f, 6.7f, 7.9f, 9.1f };
static const float t_allp_ms[2][2] = { { 1.13f, 2.71f }, { 1.37f, 2.33f } };
#define T_GAIN 1.2             /* LAW: sets the burst's energy (0.2 of the click's at the take's settings) */
typedef struct { rk_dl pre; allp ap[2][2]; tail_line t[4]; int pre_len, frozen; } tincan_st;
RK_FITS(tincan_st);
static void tincan_set(rk_place *p) {
  tincan_st *s = RK_ST_OF(tincan_st, p); const float *v = p->v; double ms = p->rate / 1000.0;
  double size = 0.25 + 1.5 * rk_clamp(v[T_SIZE], 0, 100) / 100.0, keep = rk_clamp(v[T_DECAY], 0, 100) / 100.0;
  double pinch = rk_clamp(v[T_PINCH], 0, 100) / 100.0, squeeze = 1.0 - 0.8 * rk_clamp(v[T_SQUEEZE], 0, 100) / 100.0;
  double corner = 20000.0 * pow(0.02, rk_clamp(v[T_DAMP], 0, 100) / 100.0), ring;
  s->frozen = v[T_FREEZE] > 0.5f;
  if (keep > 0.9995) keep = 0.9995;
  if (keep < 0.01) keep = 0.01;
  ring = -3.0 * 0.0072 * size / log10(keep);            /* seconds to 60 dB down */
  s->pre_len = fit_len(&s->pre, 13.0 * size * ms);
  for (int c = 0; c < 2; c++) for (int k = 0; k < 2; k++) { s->ap[c][k].len = fit_len(&s->ap[c][k].d, t_allp_ms[c][k] * size * squeeze * ms); s->ap[c][k].g = 0.6; }
  for (int k = 0; k < 4; k++) {
    s->t[k].len = fit_len(&s->t[k].d, (t_line_ms[k] + pinch * 0.8 * (7.2 - t_line_ms[k])) * size * ms + k);
    tail_line_set(&s->t[k], s->frozen ? 1e9 : ring, 1.0, 20000.0, p->rate);
    s->t[k].top = 0.0; rk_p1_set(&s->t[k].lp, s->frozen ? 0.49 * p->rate : corner, p->rate);          /* Damp: the whole of each round through the low-pass */
  }
}
static void tincan_start(rk_place *p) {
  tincan_st *s = RK_ST_OF(tincan_st, p);
  line_take(p, &s->pre, 0.03);
  for (int c = 0; c < 2; c++) for (int k = 0; k < 2; k++) line_take(p, &s->ap[c][k].d, 0.012);
  for (int k = 0; k < 4; k++) line_take(p, &s->t[k].d, 0.03);
  tincan_set(p);
}
static void tincan_run(rk_place *p, float *l, float *r, int n) {
  tincan_st *s = RK_ST_OF(tincan_st, p);
  for (int i = 0; i < n; i++) {
    double x, o[4], sum = 0, a, b;
    rk_dl_put(&s->pre, s->frozen ? 0.f : (float)(0.5 * (l[i] + r[i])));
    x = rk_dl_at(&s->pre, s->pre_len);
    for (int k = 0; k < 4; k++) { o[k] = tail_line_out(&s->t[k]); sum += o[k]; }
    sum *= 0.5;
    for (int k = 0; k < 4; k++) rk_dl_put(&s->t[k].d, (float)(x + o[k] - sum + RK_TINY));
    a = o[0] - o[2]; b = o[1] - o[3];
    for (int k = 0; k < 2; k++) { a = allp_run(&s->ap[0][k], a); b = allp_run(&s->ap[1][k], b); }
    l[i] = (float)(T_GAIN * a); r[i] = (float)(T_GAIN * b);
  }
}
const rk_fx rk_fx_tincan = { "TinCanVerb", "VReverbS", tincan_ctl, T_N, tincan_start, tincan_set, tincan_run, 1 };
