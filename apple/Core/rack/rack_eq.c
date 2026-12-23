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
  { "Amp", RK_DB, RT_AMP, RK_OFF_DB, 36, 0, NULL },
  { "AmpLin", RK_NUM, RT_LIN, 0, 1, 1, NULL },
  { "Pan", RK_PAN, RT_LIN, -100, 100, 0, NULL } };
typedef struct { rk_ramp l, r; float tl, tr; } gain_st;
RK_FITS(gain_st);
static void gain_set(rk_place *p) {
  gain_st *s = RK_ST_OF(gain_st, p); double g = rk_lin(p->v[G_AMP]) * rk_clamp(p->v[G_LIN], 0, 1), pan = rk_clamp(p->v[G_PAN] / 100.0, -1, 1);
  /* pan: the side turned away from falls in a straight line, the other stays (rack-q8, statement 3) */
  s->tl = (float)(g * (pan > 0 ? 1 - pan : 1)); s->tr = (float)(g * (pan < 0 ? 1 + pan : 1));
}
/* the original's gain is not clean when loud (rack-q8, statement 4): u / 8 held to -1..1, then 8 (y - y^3); it bends a
 * little from 0 dB on and folds back down past y = 0.577 */
static inline float gain_bend(double u) { double y = rk_clamp(u / 8, -1, 1); return (float)(8 * (y - y * y * y)); }
static void gain_start(rk_place *p) { gain_st *s = RK_ST_OF(gain_st, p); gain_set(p); s->l.now = s->tl; s->r.now = s->tr; }
#ifndef GAIN_UNIT
#define GAIN_UNIT 0.98387   /* the original's inner unit, which Gain was missing (rack-q11, statement 6) */
#endif
static void gain_run(rk_place *p, float *l, float *r, int n) {
  gain_st *s = RK_ST_OF(gain_st, p);
  rk_ramp_to(&s->l, s->tl, n); rk_ramp_to(&s->r, s->tr, n);
  for (int i = 0; i < n; i++) {
    l[i] = (float)(gain_bend(rk_ramp_next(&s->l) * (GAIN_UNIT * l[i])) / GAIN_UNIT);
    r[i] = (float)(gain_bend(rk_ramp_next(&s->r) * (GAIN_UNIT * r[i])) / GAIN_UNIT);
  }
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
/* the high-pass as the original makes it (rack-q14, statement 4): a first-order cut, then a small state-variable filter
 * (Chamberlin's) with a damping of 1, both at r = HPFreq / rate, HPFreq through the original's own 2^x (its frames
 * want 150.0133 Hz for 150, 500.0207 for 500); above its corner it stands a little over 0 dB (0.09 dB at 150 Hz, 0.31 at
 * 500), which Butterworth's form doesn't. The low-pass comes after it. */
typedef struct { eq_row lp; double k, f, s[2], low[2], band[2]; int hp; } eqf_st;
RK_FITS(eqf_st);
static void eqf_set(rk_place *p) {
  eqf_st *e = RK_ST_OF(eqf_st, p); double r = rk_pow2(log2(p->v[F_HPF] > 1 ? p->v[F_HPF] : 1)) / p->rate;
  e->hp = p->v[F_HPIN] > 0.5f;
  e->k = 1 - exp(-2 * RK_PI * r); e->f = 2 * sin(RK_PI * (r < 0.125 ? r : 0.125));
  e->lp.n = 0;
  if (p->v[F_LPIN] > 0.5f) row_add(&e->lp, BQ_LP, p->v[F_LPF], 0.70710678, 0, p->rate);   /* LAW: 12 dB an octave, Butterworth */
}
static void eqf_run(rk_place *p, float *l, float *r, int n) {
  eqf_st *e = RK_ST_OF(eqf_st, p); float *io[2] = { l, r };
  if (e->hp) for (int c = 0; c < 2; c++) {
    float *x = io[c]; double s = e->s[c], low = e->low[c], band = e->band[c], k = e->k, f = e->f;
    for (int i = 0; i < n; i++) {
      double d = x[i] - s, hi;
      s += k * d;
      low += f * band;
      hi = d - low - band;
      band += f * hi;
      x[i] = (float)hi;
    }
    e->s[c] = s; e->low[c] = low; e->band[c] = band;
  }
  row_run(&e->lp, l, r, n);
}
static void eq_start(rk_place *p) { p->fx->set(p); }
static void eq_run(rk_place *p, float *l, float *r, int n) { row_run(RK_ST_OF(eq_row, p), l, r, n); }
const rk_fx rk_fx_eqfilter = { "EQ-Filter", "VFiltersSSLChanS", eqf_ctl, F_N, eq_start, eqf_set, eqf_run, 0 };

/* ================================================================= EQ (four bands) =========================== */
enum { E_WET, E_LFBELL, E_LFF, E_LFG, E_LFIN, E_LMQ, E_LMF, E_LMG, E_LMIN, E_HMQ, E_HMF, E_HMG, E_HMIN, E_HFBELL, E_HFF, E_HFG, E_HFIN, E_SC, E_N };
#define ONOFF(n, d) { n, RK_ONOFF, RT_STEP, 0, 1, d, NULL }
static const rk_ctl eq_ctl[E_N] = { WET,
  ONOFF("LF-Bell", 0), { "LF-Freq", RK_HZ, RT_LOG, 40, 600, 200, NULL }, { "LF-Gain", RK_DB, RT_ATAN, -16.5f, 16.5f, 0, NULL }, ONOFF("LF-In", 1),
  { "LMF-Q", RK_NUM, RT_LOG, 2.5f, 0.5f, 1, NULL }, { "LMF-Freq", RK_HZ, RT_LOG, 200, 2000, 800, NULL }, { "LMF-Gain", RK_DB, RT_ATAN, -20, 20, 0, NULL }, ONOFF("LMF-In", 1),
  { "HMF-Q", RK_NUM, RT_LOG, 2.5f, 0.5f, 1, NULL }, { "HMF-Freq", RK_HZ, RT_LOG, 800, 7000, 2500, NULL }, { "HMF-Gain", RK_DB, RT_ATAN, -20, 20, 0, NULL }, ONOFF("HMF-In", 1),
  ONOFF("HF-Bell", 0), { "HF-Freq", RK_HZ, RT_LOG, 600, 14000, 4000, NULL }, { "HF-Gain", RK_DB, RT_ATAN, -20, 20, 0, NULL }, ONOFF("HF-In", 1),
  ONOFF("Sidechain", 0) };
/* The file's Q to the cookbook's bell, the same in EQ, EQ-6F and PitchEQ: fitted as poles on EQ-6F's band takes at Q
 * 0.5, 2 and 5 (+12 dB; the cookbook's form nulls at -77 to -113 dB), Q (0.69643 + 0.02624 Q^-1.8397); it gives
 * EQ's mid bands at Q 0.7, 1 and 1.5 to 0.1 %. */
static double eq_q(double q) { q = rk_clamp(q, 0.05, 40); return q * (0.69643 + 0.02624 * pow(q, -1.8397)); }
/* EQ-6F's cuts and shelves, fitted as poles on its saw takes (-113 to -121 dB): a cut is one cookbook section at Q 0.7
 * (12 dB) or two of them (24 dB); a shelf is of the first order, its corners either side of Freq by the square root of
 * its gain (the bilinear form tuned at Freq), and does not listen to Q. EQ's and PitchEQ's shelves are the same. */
#define EQ6_CUT_Q 0.7
static void cut(eq_row *e, int kind, double hz, int steep, double rate) {
  row_add(e, kind, hz, EQ6_CUT_Q, 0, rate);
  if (steep) row_add(e, kind, hz, EQ6_CUT_Q, 0, rate);
}
static void shelf1(eq_row *e, int high, double hz, double db, double rate) {
  double A = pow(10.0, db / 20.0), K = tan(RK_PI * rk_clamp(hz, 0.001 * rate, 0.45 * rate) / rate), b0, b1, a0, a1;   /* corner held to 0.001 .. 0.45 of the rate: 88.2 Hz at the least (rack-q13, 6-7) */
  rk_bq *c;
  if (e->n >= EQ_MAX) return;
  c = &e->c[e->n++];
  if (high) { K *= sqrt(A); b0 = A + K; b1 = K - A; a0 = 1 + K; a1 = K - 1; }   /* (A s + w) / (s + w): 1 below, A above */
  else { K /= sqrt(A); b0 = K * A + 1; b1 = K * A - 1; a0 = K + 1; a1 = K - 1; }   /* (s + A w) / (s + w): A below, 1 above */
  c->b0 = b0 / a0; c->b1 = b1 / a0; c->b2 = 0; c->a1 = a1 / a0; c->a2 = 0;
}
#define EQ_BELL_Q 1.7631       /* measured: EQ's L and H bands as bells (the file's fixed Q of 2.5, the manual says) */
static void eq_set(rk_place *p) {
  eq_row *e = RK_ST_OF(eq_row, p); const float *v = p->v; e->n = 0;
  /* measured (fitted as poles on its saw takes): the shelves are of the first order as EQ-6F's (-95 to -108 dB), the
   * bells' fixed Q is the cookbook's 1.7631 (the file's 2.5, as the manual says), the mid bands take the shared Q law */
  if (v[E_LFIN] > 0.5f) { if (v[E_LFBELL] > 0.5f) row_add(e, BQ_PEAK, v[E_LFF], EQ_BELL_Q, v[E_LFG], p->rate); else shelf1(e, 0, v[E_LFF], v[E_LFG], p->rate); }
  if (v[E_LMIN] > 0.5f) row_add(e, BQ_PEAK, v[E_LMF], eq_q(v[E_LMQ]), v[E_LMG], p->rate);
  if (v[E_HMIN] > 0.5f) row_add(e, BQ_PEAK, v[E_HMF], eq_q(v[E_HMQ]), v[E_HMG], p->rate);
  if (v[E_HFIN] > 0.5f) { if (v[E_HFBELL] > 0.5f) row_add(e, BQ_PEAK, v[E_HFF], EQ_BELL_Q, v[E_HFG], p->rate); else shelf1(e, 1, v[E_HFF], v[E_HFG], p->rate); }
}
const rk_fx rk_fx_eq = { "EQ", "VEQSSLESeriesS", eq_ctl, E_N, eq_start, eq_set, eq_run, 0 };

/* ================================================================= EQ-6F ===================================== */
enum { S_WET, S_HPIN, S_HPF, S_HPS, S_LPIN, S_LPF, S_LPS, S_LOBELL, S_HIBELL, S_BAND, S_N = S_BAND + 24 };   /* bands LO 1 2 3 4 HI: Q Freq Gain In */
#define BAND(n, f) { n "-Q", RK_NUM, RT_LOG, 12, 0.25f, 2, NULL }, { n "-Freq", RK_HZ, RT_LOG, 20, 20000, f, NULL }, { n "-Gain", RK_DB, RT_ATAN, -24, 24, 0, NULL }, ONOFF(n "-In", 1)
static const rk_ctl eq6_ctl[S_N] = { WET,
  ONOFF("HPF-In", 0), { "HPF-Freq", RK_HZ, RT_LOG, 20, 300, 80, NULL }, { "HPF-Slope", RK_ENUM, RT_STEP, 0, 1, 0, "12dB\00024dB\0" },
  ONOFF("LPF-In", 0), { "LPF-Freq", RK_HZ, RT_LOG, 1000, 15000, 12000, NULL }, { "LPF-Slope", RK_ENUM, RT_STEP, 0, 1, 0, "12dB\00024dB\0" },
  ONOFF("LO-Bell", 0), ONOFF("HI-Bell", 0),
  BAND("LO", 200), BAND("1", 160), BAND("2", 320), BAND("3", 950), BAND("4", 2186), BAND("HI", 2987) };
static void eq6_set(rk_place *p) {
  eq_row *e = RK_ST_OF(eq_row, p); const float *v = p->v; e->n = 0;
  if (v[S_HPIN] > 0.5f) cut(e, BQ_HP, v[S_HPF], v[S_HPS] > 0.5f, p->rate);
  for (int b = 0; b < 6; b++) {
    const float *q = v + S_BAND + 4 * b; int shelf = (b == 0 && v[S_LOBELL] < 0.5f) || (b == 5 && v[S_HIBELL] < 0.5f);
    if (q[3] < 0.5f) continue;            /* a band at 0 dB stays in the row (flat), so no band takes another's state */
    if (shelf) shelf1(e, b == 5, q[1], q[2], p->rate);
    else row_add(e, BQ_PEAK, q[1], eq_q(q[0]), q[2], p->rate);
  }
  if (v[S_LPIN] > 0.5f) cut(e, BQ_LP, v[S_LPF], v[S_LPS] > 0.5f, p->rate);
}
const rk_fx rk_fx_eq6f = { "EQ-6F", "VEQ6FS", eq6_ctl, S_N, eq_start, eq6_set, eq_run, 0 };

/* ================================================================= PitchEQ =================================== */
enum { Q_WET, Q_PITCH, Q_LOBELL, Q_HIBELL, Q_BAND, Q_N = Q_BAND + 12 };      /* bands LO MID HI: Q Pitch Gain In */
/* a band's Pitch starts 24 st under its own bottom before a file is read: the original's own slip (rack-q10, statement 7),
 * kept as it is; every PitchEQ file writes its own, so no preset hears it */
#define PBAND(n, lo, hi) { n "-Q", RK_NUM, RT_LOG, 12, 0.25f, 2, NULL }, { n "-Pitch", RK_ST, RT_LIN, lo, hi, lo - 24, NULL }, { n "-Gain", RK_DB, RT_ATAN, -24, 24, 0, NULL }, ONOFF(n "-In", 1)
static const rk_ctl peq_ctl[Q_N] = { WET, { "Pitch", RK_ST, RT_LIN, -36, 36, 0, NULL }, ONOFF("LO-Bell", 0), ONOFF("HI-Bell", 0),
  PBAND("LO", -24, 0), PBAND("MID", 0, 24), PBAND("HI", 24, 48) };
static void peq_set(rk_place *p) {
  eq_row *e = RK_ST_OF(eq_row, p); const float *v = p->v; e->n = 0;
  for (int b = 0; b < 3; b++) {
    const float *q = v + Q_BAND + 4 * b; int shelf = (b == 0 && v[Q_LOBELL] < 0.5f) || (b == 2 && v[Q_HIBELL] < 0.5f);
    double hz = KEY_C4 * rk_st(v[Q_PITCH] + q[1]);
    if (q[3] < 0.5f) continue;            /* a band at 0 dB stays in the row (flat), so no band takes another's state */
    if (shelf) shelf1(e, b == 2, hz, q[2], p->rate);   /* as EQ-6F's (its takes: median -45 -> -64 dB) */
    else row_add(e, BQ_PEAK, hz, eq_q(q[0]), q[2], p->rate);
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
  { "Freq1", RK_HZ, RT_LOG, 50, 5000, 300, NULL }, { "Freq2", RK_HZ, RT_LOG, 50, 5000, 900, NULL }, { "Freq3", RK_HZ, RT_LOG, 50, 5000, 2000, NULL }, { "Freq4", RK_HZ, RT_LOG, 50, 5000, 3500, NULL },
  { "Res", RK_PCT, RT_LIN, 0, 97, 85, NULL },
  { "Gain1", RK_DB, RT_AMP, RK_OFF_DB, 6, 0, NULL }, { "Gain2", RK_DB, RT_AMP, RK_OFF_DB, 6, 0, NULL }, { "Gain3", RK_DB, RT_AMP, RK_OFF_DB, 6, 0, NULL }, { "Gain4", RK_DB, RT_AMP, RK_OFF_DB, 6, 0, NULL } };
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
