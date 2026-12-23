/* rack_eq.c - RACK's level and tone kinds: Gain, EQ-Filter, EQ, EQ-6F, PitchEQ and Amber Formants.
 * The filter forms are Robert Bristow-Johnson's "Audio EQ Cookbook" and Zavalishin's state-variable filter; which form
 * and which numbers each kind takes is read from measurements of made-up presets (a constant still guessed says LAW).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "rack_int.h"

#define WET { "WetMix", RK_PCT, RT_LIN, 0, 100, 100, NULL }
#define KEY_C4 RK_C4

/* ================================================================= Gain ====================================== */
enum { G_WET, G_AMP, G_LIN, G_PAN, G_N };
static const rk_ctl gain_ctl[G_N] = { WET,
  { "Amp", RK_DB, RT_DBOO, -60, 20, 0, NULL },          /* LAW way: the manual says "up to 18 dB"; files go to 20 */
  { "AmpLin", RK_NUM, RT_LIN, 0, 1, 1, NULL },
  { "Pan", RK_PAN, RT_LIN, -100, 100, 0, NULL } };
typedef struct { rk_ramp l, r; float tl, tr; } gain_st;
RK_FITS(gain_st);
static void gain_set(rk_place *p) {
  gain_st *s = RK_ST_OF(gain_st, p); double g = rk_lin(p->v[G_AMP]) * rk_clamp(p->v[G_LIN], 0, 1), pan = rk_clamp(p->v[G_PAN] / 100.0, -1, 1);
  /* LAW pan: the side turned away from falls in a straight line, the other stays (as the synths' own pan does) */
  s->tl = (float)(g * (pan > 0 ? 1 - pan : 1)); s->tr = (float)(g * (pan < 0 ? 1 + pan : 1));
}
static void gain_start(rk_place *p) { gain_st *s = RK_ST_OF(gain_st, p); gain_set(p); s->l.now = s->tl; s->r.now = s->tr; }
static void gain_run(rk_place *p, float *l, float *r, int n) {
  gain_st *s = RK_ST_OF(gain_st, p);
  rk_ramp_to(&s->l, s->tl, n); rk_ramp_to(&s->r, s->tr, n);
  for (int i = 0; i < n; i++) { l[i] *= rk_ramp_next(&s->l); r[i] *= rk_ramp_next(&s->r); }
}
const rk_fx rk_fx_gain = { "Gain", "VAmpGainS", gain_ctl, G_N, gain_start, gain_set, gain_run, 0 };

/* ================================================================= a row of biquads, both sides ============== */
#define EQ_MAX 10
typedef struct { int n; rk_bq c[EQ_MAX]; rk_bqz z[2][EQ_MAX]; } eq_row;
static inline void row_run(eq_row *e, float *l, float *r, int n) {
  for (int i = 0; i < n; i++) {
    double a = l[i], b = r[i];
    for (int k = 0; k < e->n; k++) { a = rk_bq_run(&e->c[k], &e->z[0][k], a); b = rk_bq_run(&e->c[k], &e->z[1][k], b); }
    l[i] = (float)a; r[i] = (float)b;
  }
}
static void row_add(eq_row *e, int kind, double hz, double q, double db, double rate) { if (e->n < EQ_MAX) rk_bq_set(&e->c[e->n++], kind, hz, q, db, rate); }

/* ================================================================= EQ-Filter ================================= */
enum { F_WET, F_HPIN, F_HPF, F_LPIN, F_LPF, F_N };
static const rk_ctl eqf_ctl[F_N] = { WET,
  { "HPIn", RK_ONOFF, RT_STEP, 0, 1, 0, NULL }, { "HPFreq", RK_HZ, RT_LOG, 20, 500, 20, NULL },
  { "LPIn", RK_ONOFF, RT_STEP, 0, 1, 0, NULL }, { "LPFreq", RK_HZ, RT_LOG, 500, 18000, 18000, NULL } };   /* LAW way of LPFreq */
RK_FITS(eq_row);
static void eqf_set(rk_place *p) {
  eq_row *e = RK_ST_OF(eq_row, p); e->n = 0;
  if (p->v[F_HPIN] > 0.5f) {                           /* LAW: 18 dB an octave (manual) as Butterworth's third order */
    row_add(e, BQ_HP1, p->v[F_HPF], 1, 0, p->rate); row_add(e, BQ_HP, p->v[F_HPF], 1.0, 0, p->rate);
  }
  if (p->v[F_LPIN] > 0.5f) row_add(e, BQ_LP, p->v[F_LPF], 0.70710678, 0, p->rate);   /* LAW: 12 dB an octave, Butterworth */
}
static void eq_start(rk_place *p) { p->fx->set(p); }
static void eq_run(rk_place *p, float *l, float *r, int n) { row_run(RK_ST_OF(eq_row, p), l, r, n); }
const rk_fx rk_fx_eqfilter = { "EQ-Filter", "VFiltersSSLChanS", eqf_ctl, F_N, eq_start, eqf_set, eq_run, 0 };

/* ================================================================= EQ (four bands) =========================== */
enum { E_WET, E_LFBELL, E_LFF, E_LFG, E_LFIN, E_LMQ, E_LMF, E_LMG, E_LMIN, E_HMQ, E_HMF, E_HMG, E_HMIN, E_HFBELL, E_HFF, E_HFG, E_HFIN, E_SC, E_N };
#define ONOFF(n, d) { n, RK_ONOFF, RT_STEP, 0, 1, d, NULL }
static const rk_ctl eq_ctl[E_N] = { WET,
  ONOFF("LF-Bell", 0), { "LF-Freq", RK_HZ, RT_LOG, 40, 600, 200, NULL }, { "LF-Gain", RK_DB, RT_LIN, -16.5f, 16.5f, 0, NULL }, ONOFF("LF-In", 1),
  { "LMF-Q", RK_NUM, RT_LIN, 0.5f, 2.5f, 1, NULL }, { "LMF-Freq", RK_HZ, RT_LOG, 200, 2000, 800, NULL }, { "LMF-Gain", RK_DB, RT_LIN, -20, 20, 0, NULL }, ONOFF("LMF-In", 1),
  { "HMF-Q", RK_NUM, RT_LIN, 0.5f, 2.5f, 1, NULL }, { "HMF-Freq", RK_HZ, RT_LOG, 800, 7000, 2500, NULL }, { "HMF-Gain", RK_DB, RT_LIN, -20, 20, 0, NULL }, ONOFF("HMF-In", 1),
  ONOFF("HF-Bell", 0), { "HF-Freq", RK_HZ, RT_LOG, 600, 14000, 4000, NULL }, { "HF-Gain", RK_DB, RT_LIN, -20, 20, 0, NULL }, ONOFF("HF-In", 1),
  ONOFF("Sidechain", 0) };
#define EQ_SHELF_Q 0.70710678  /* LAW: the shelves' corner */
#define EQ_BELL_Q 0.51         /* LAW: the L and H bands as bells, "a fixed Q of 2.5 octave" (manual) */
/* What the file's Q is to the cookbook's bell (measured, one take each at 88.2 kHz: EQ "1.0" at +9 dB is 0.7234,
 * EQ-6F "2.00" at +12 dB is 1.4064, PitchEQ "2.00" at +12 dB is 1.4072). LAW: how it goes with gain and with Q. */
#define EQ_MID_Q 0.7234
#define EQ6_Q 0.7034
static void eq_set(rk_place *p) {
  eq_row *e = RK_ST_OF(eq_row, p); const float *v = p->v; e->n = 0;
  if (v[E_LFIN] > 0.5f) row_add(e, v[E_LFBELL] > 0.5f ? BQ_PEAK : BQ_LOSHELF, v[E_LFF], v[E_LFBELL] > 0.5f ? EQ_BELL_Q : EQ_SHELF_Q, v[E_LFG], p->rate);
  if (v[E_LMIN] > 0.5f) row_add(e, BQ_PEAK, v[E_LMF], EQ_MID_Q * v[E_LMQ], v[E_LMG], p->rate);
  if (v[E_HMIN] > 0.5f) row_add(e, BQ_PEAK, v[E_HMF], EQ_MID_Q * v[E_HMQ], v[E_HMG], p->rate);
  if (v[E_HFIN] > 0.5f) row_add(e, v[E_HFBELL] > 0.5f ? BQ_PEAK : BQ_HISHELF, v[E_HFF], v[E_HFBELL] > 0.5f ? EQ_BELL_Q : EQ_SHELF_Q, v[E_HFG], p->rate);
}
const rk_fx rk_fx_eq = { "EQ", "VEQSSLESeriesS", eq_ctl, E_N, eq_start, eq_set, eq_run, 0 };

/* ================================================================= EQ-6F ===================================== */
enum { S_WET, S_HPIN, S_HPF, S_HPS, S_LPIN, S_LPF, S_LPS, S_LOBELL, S_HIBELL, S_BAND, S_N = S_BAND + 24 };   /* bands LO 1 2 3 4 HI: Q Freq Gain In */
#define BAND(n, f) { n "-Q", RK_NUM, RT_LOG, 0.25f, 12, 2, NULL }, { n "-Freq", RK_HZ, RT_LOG, 20, 20000, f, NULL }, { n "-Gain", RK_DB, RT_LIN, -24, 24, 0, NULL }, ONOFF(n "-In", 1)
static const rk_ctl eq6_ctl[S_N] = { WET,
  ONOFF("HPF-In", 0), { "HPF-Freq", RK_HZ, RT_LOG, 20, 500, 80, NULL }, { "HPF-Slope", RK_ENUM, RT_STEP, 0, 1, 0, "12dB\00024dB\0" },
  ONOFF("LPF-In", 0), { "LPF-Freq", RK_HZ, RT_LOG, 1000, 20000, 12000, NULL }, { "LPF-Slope", RK_ENUM, RT_STEP, 0, 1, 0, "12dB\00024dB\0" },
  ONOFF("LO-Bell", 0), ONOFF("HI-Bell", 0),
  BAND("LO", 200), BAND("1", 160), BAND("2", 320), BAND("3", 950), BAND("4", 2186), BAND("HI", 2987) };
static void cut(eq_row *e, int kind, double hz, int steep, double rate) {
  if (steep) { row_add(e, kind, hz, 0.54119610, 0, rate); row_add(e, kind, hz, 1.30656296, 0, rate); }      /* LAW: Butterworth's fourth order */
  else row_add(e, kind, hz, 0.70710678, 0, rate);                                                         /* LAW: Butterworth's second */
}
static void eq6_set(rk_place *p) {
  eq_row *e = RK_ST_OF(eq_row, p); const float *v = p->v; e->n = 0;
  if (v[S_HPIN] > 0.5f) cut(e, BQ_HP, v[S_HPF], v[S_HPS] > 0.5f, p->rate);
  for (int b = 0; b < 6; b++) {
    const float *q = v + S_BAND + 4 * b; int shelf = (b == 0 && v[S_LOBELL] < 0.5f) || (b == 5 && v[S_HIBELL] < 0.5f);
    if (q[3] < 0.5f) continue;            /* a band at 0 dB stays in the row (flat), so no band takes another's state */
    if (shelf) row_add(e, b == 0 ? BQ_LOSHELF : BQ_HISHELF, q[1], EQ_SHELF_Q, q[2], p->rate);   /* LAW: a shelf does not listen to Q */
    else row_add(e, BQ_PEAK, q[1], EQ6_Q * q[0], q[2], p->rate);
  }
  if (v[S_LPIN] > 0.5f) cut(e, BQ_LP, v[S_LPF], v[S_LPS] > 0.5f, p->rate);
}
const rk_fx rk_fx_eq6f = { "EQ-6F", "VEQ6FS", eq6_ctl, S_N, eq_start, eq6_set, eq_run, 0 };

/* ================================================================= PitchEQ =================================== */
enum { Q_WET, Q_PITCH, Q_LOBELL, Q_HIBELL, Q_BAND, Q_N = Q_BAND + 12 };      /* bands LO MID HI: Q Pitch Gain In */
#define PBAND(n, st) { n "-Q", RK_NUM, RT_LOG, 0.25f, 12, 2, NULL }, { n "-Pitch", RK_ST, RT_LIN, -60, 60, st, NULL }, { n "-Gain", RK_DB, RT_LIN, -24, 24, 0, NULL }, ONOFF(n "-In", 1)
static const rk_ctl peq_ctl[Q_N] = { WET, { "Pitch", RK_ST, RT_LIN, -60, 60, 0, NULL }, ONOFF("LO-Bell", 0), ONOFF("HI-Bell", 0),
  PBAND("LO", -24), PBAND("MID", 12), PBAND("HI", 24) };
static void peq_set(rk_place *p) {
  eq_row *e = RK_ST_OF(eq_row, p); const float *v = p->v; e->n = 0;
  for (int b = 0; b < 3; b++) {
    const float *q = v + Q_BAND + 4 * b; int shelf = (b == 0 && v[Q_LOBELL] < 0.5f) || (b == 2 && v[Q_HIBELL] < 0.5f);
    double hz = KEY_C4 * rk_st(v[Q_PITCH] + q[1]);
    if (q[3] < 0.5f) continue;            /* a band at 0 dB stays in the row (flat), so no band takes another's state */
    if (shelf) row_add(e, b == 0 ? BQ_LOSHELF : BQ_HISHELF, hz, EQ_SHELF_Q, q[2], p->rate);
    else row_add(e, BQ_PEAK, hz, EQ6_Q * q[0], q[2], p->rate);
  }
}
const rk_fx rk_fx_pitcheq = { "PitchEQ", "VPitchEQ", peq_ctl, Q_N, eq_start, peq_set, eq_run, 0 };

/* ================================================================= Amber Formants ============================ */
/* As the lab's code reader read it (rack-q3; its model nulls 22 of 26 takes at -67 dB or better). Eight small sections
 * of Chamberlin's filter, each saturating: low += w S(band); high = v - low - q band - (band - D(band)); band += w
 * S(high), S(u) = u - u^3 / 36 + |u| u^3 / 432 on u held to -6..6 (flat at 3), D the Diode curve of Drive (so a loud
 * band damps its own ringing). A section hands on its band, its high, or low + high (a notch), smoothed: out = now +
 * (w / 4)(last frame's now - now), and every hand-over is a frame late. Inside the sound is 0.98387 of the recordings'.
 *   - w0 = 2 pi r - (2 pi r)^3 / 24, r = Freq x FreqScale / rate (both through the original's 2^x) held to 0..0.22;
 *     q0 = 2 - 2.04 Res held to -1..2; e = max(q0, 0) w0^2 / 6; w = w0 - e, q = q0 - e.
 *   - A high-pass at Freq1 (q0 1, whatever Res) hears half the input at once; bands 1 to 3 are two band-pass sections
 *     each after it, band 4 one, fed the high-pass's high of the frame before turned over. Each band's gain is
 *     2 max(0, 1 - 2/3 Res)^2 x its Gain, held to 4; the wet sound is twice their sum.
 *   - Notch: eight notch sections in a row, two at each Freq, the q of Res, the first hearing half the input; the wet
 *     sound is twice the last one's.
 *   - Power off hands the input through; the sections stand still. Set once a block, no glide. Not here: the analogue
 *     noise (a quarter of the voice's, beside the input of every S), which the rack has no voice for. */
#ifndef FORM_UNIT
#define FORM_UNIT 0.98387
#endif
enum { A_WET, A_POWER, A_NOTCH, A_SCALE, A_F1, A_F2, A_F3, A_F4, A_RES, A_G1, A_G2, A_G3, A_G4, A_N };
static const rk_ctl form_ctl[A_N] = { WET, ONOFF("Power", 1), ONOFF("Notch", 0), { "FreqScale", RK_ST, RT_LIN, -24, 24, 0, NULL },
  { "Freq1", RK_HZ, RT_LOG, 20, 20000, 300, NULL }, { "Freq2", RK_HZ, RT_LOG, 20, 20000, 900, NULL }, { "Freq3", RK_HZ, RT_LOG, 20, 20000, 2000, NULL }, { "Freq4", RK_HZ, RT_LOG, 20, 20000, 3500, NULL },
  { "Res", RK_PCT, RT_LIN, 0, 100, 85, NULL },
  { "Gain1", RK_DB, RT_DBOO, -60, 6, 0, NULL }, { "Gain2", RK_DB, RT_DBOO, -60, 6, 0, NULL }, { "Gain3", RK_DB, RT_DBOO, -60, 6, 0, NULL }, { "Gain4", RK_DB, RT_DBOO, -60, 6, 0, NULL } };
typedef struct { double lo, bd, now, o, hi; } form_sec;
typedef struct { form_sec sec[2][8]; double w[8], q[8], g[4]; int notch, on; } form_st;
RK_FITS(form_st);
static void form_wq(double hz, double scale, double rate, double q0, double *w, double *q) {
  double r = rk_clamp(rk_pow2(log2(hz > 1e-3 ? hz : 1e-3)) * scale / rate, 0, 0.22), w0 = 2 * RK_PI * r, e;
  w0 -= w0 * w0 * w0 / 24; e = (q0 > 0 ? q0 : 0) * w0 * w0 / 6;
  *w = w0 - e; *q = q0 - e;
}
static void form_set(rk_place *p) {
  form_st *s = RK_ST_OF(form_st, p); const float *v = p->v;
  double res = rk_clamp(v[A_RES] / 100.0, 0, 1), scale = rk_pow2(rk_clamp(v[A_SCALE], -48, 48) / 12.0), q0 = rk_clamp(2 - 2.04 * res, -1, 2);
  double gr = 1 - 2.0 / 3.0 * res; gr = gr > 0 ? 2 * gr * gr : 0;
  s->notch = v[A_NOTCH] > 0.5f; s->on = v[A_POWER] > 0.5f;
  if (s->notch) for (int k = 0; k < 8; k++) form_wq(v[A_F1 + k / 2], scale, p->rate, q0, &s->w[k], &s->q[k]);
  else {
    static const int at[8] = { 0, 0, 0, 1, 1, 2, 2, 3 };   /* the high-pass, then bands 1 to 3 two sections each, band 4 one */
    for (int k = 0; k < 8; k++) form_wq(v[A_F1 + at[k]], scale, p->rate, k ? q0 : 1.0, &s->w[k], &s->q[k]);
  }
  for (int b = 0; b < 4; b++) { double g = gr * rk_lin(v[A_G1 + b]); s->g[b] = g > 4 ? 4 : g; }
}
static void form_start(rk_place *p) { rk_diode_tables(); form_set(p); }
static inline double form_S(double u) { double u3; if (u > 6) u = 6; else if (u < -6) u = -6; u3 = u * u * u; return u - u3 / 36 + fabs(u) * u3 / 432; }
/* one frame of a section: kind 0 band, 1 high, 2 low + high */
static inline void form_run1(form_sec *c, double v, double w, double q, int kind) {
  double now;
  c->lo += w * form_S(c->bd);
  c->hi = v - c->lo - q * c->bd - (c->bd - rk_diode(c->bd));
  c->bd += w * form_S(c->hi);
  now = kind == 0 ? c->bd : kind == 1 ? c->hi : c->lo + c->hi;
  c->o = now + 0.25 * w * (c->now - now); c->now = now;
}
static void form_run(rk_place *p, float *l, float *r, int n) {
  form_st *s = RK_ST_OF(form_st, p); float *io[2] = { l, r };
  if (!s->on) return;
  for (int c = 0; c < 2; c++) {
    form_sec *z = s->sec[c];
    for (int i = 0; i < n; i++) {
      double x = 0.5 * FORM_UNIT * io[c][i], in[8], y;
      if (s->notch) {
        in[0] = x; for (int k = 1; k < 8; k++) in[k] = z[k - 1].o;   /* each hears the one before as it was a frame ago */
        for (int k = 0; k < 8; k++) form_run1(&z[k], in[k], s->w[k], s->q[k], 2);
        y = z[7].o;
      } else {
        in[0] = x; in[1] = in[3] = in[5] = z[0].o; in[2] = z[1].o; in[4] = z[3].o; in[6] = z[5].o; in[7] = -z[0].hi;
        form_run1(&z[0], in[0], s->w[0], s->q[0], 1);
        for (int k = 1; k < 8; k++) form_run1(&z[k], in[k], s->w[k], s->q[k], 0);
        y = s->g[0] * z[2].o + s->g[1] * z[4].o + s->g[2] * z[6].o + s->g[3] * z[7].o;
      }
      io[c][i] = (float)(2 * y / FORM_UNIT);
    }
  }
}
const rk_fx rk_fx_formants = { "Amber Formants", "VFilterString", form_ctl, A_N, form_start, form_set, form_run, 0 };
