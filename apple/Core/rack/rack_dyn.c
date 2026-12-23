/* rack_dyn.c - RACK's level kinds: Comp Chan, Comp Bus, Comp VCA, NoiseGate and EnvShaper.
 * Comp Chan, Comp Bus, Comp VCA and EnvShaper are as the lab's code reader read them (rack-q4, rack-q6, rack-q9, rack-q14).
 * NoiseGate as the reader read it too (rack-q10). What is neither says LAW. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "rack_int.h"

#define WET { "WetMix", RK_PCT, RT_LIN, 0, 100, 100, NULL }
#define ONOFF(n, d) { n, RK_ONOFF, RT_STEP, 0, 1, d, NULL }
#define PCT(n, d) { n, RK_PCT, RT_LIN, 0, 100, d, NULL }


/* ================================================================= Comp Chan ================================= */
/* "Derived from a classic feedback-based FET limiting amplifier" (manual), as the code reader read it (trio-lab
 * rack-q4, statements 1 to 6; its model nulls at -53.5 dB or better on all 35 takes): a field-effect transistor pulls
 * the sound down behind a series resistor; its gate is a control voltage V, which the amplified output charges
 * through a diode on each side onto one capacitor, against a resistor back to a resting voltage that Q sets. All of
 * it is a circuit, solved frame by frame. Asym is not read by the original's sound at all. */
enum { CC_WET, CC_INPUT, CC_ATTACK, CC_RELEASE, CC_Q, CC_ASYM, CC_RATIO, CC_OUTPUT, CC_IN, CC_N };
static const rk_ctl compchan_ctl[CC_N] = { WET, { "Input", RK_DB, RT_LIN, -20, 40, 17, NULL }, { "Attack", RK_MS, RT_LOG, 0.02f, 1.2f, 0.06f, NULL }, { "Release", RK_MS, RT_LOG, 50, 1200, 400, NULL },
  { "Q", RK_NUM, RT_LIN, 0, 1, 0.5f, NULL }, { "Asym", RK_NUM, RT_LIN, 0, 1, 0.5f, NULL }, { "Ratio", RK_NUM, RT_STEP, 4, 20, 4, "Nuke\0" }, { "Output", RK_DB, RT_LIN, -40, 20, 0, NULL }, ONOFF("In", 1) };
#define DYN_UNIT 0.98387   /* the original's inner unit (rack-q1, statement 8) */
/* Ratio's network: r0 r1 b0 b1 b2 d1 d2 k, then the stand-in p for the original's rounding down (statement 5) */
static const double cc_net[5][9] = {
  { -2.81419, -1.34676, -3.02571, 1.43624, 1.34676, -0.0597185, -0.14823, 1.480169, 5.2e-7 },     /* 4 */
  { -2.80859, -1.34038, -3.67987, 1.34106, 1.34038, -0.0588955, -0.146187, 3.243775, 4.8e-7 },    /* 8 */
  { -2.80519, -1.33548, -4.46002, 1.23124, 1.33548, -0.0580391, -0.144061, 5.007381, 4.0e-7 },    /* 12 */
  { -2.81342, -1.33649, -6.59073, 0.950927, 1.33649, -0.0563646, -0.139905, 7.148903, 1.8e-7 },   /* 20 */
  { -4.03115, -2.32539, -4.39899, 1.65454, 2.32539, -0.0980699, -0.243423, 4.066873, 4.2e-7 } };  /* Nuke */
#define CC_CAP 0.44e-6
#define CC_IS 1e-15          /* the diodes: Is (exp(CC_VT1 v) - 1) */
#define CC_VT1 38.791595
typedef struct { double in, out, k, bias, rest, p, rd, rel, hk, V, h[2], D[2]; int on; } chan_st;
RK_FITS(chan_st);
/* the transistor's current for what is left after it, D, with the gate's voltage V; and its slope in D */
static inline double fet_i(double D, double V, double *dI) {
  double G = 0.87524 * V + 0.62482 * D, o, a = fabs(D), s = D > 0 ? 1 : -1, doD = D > 0 ? 0.62482 : -0.37518, daD = s, F, dF, m, I;
  o = (D > 0 ? G : G - D) + 1.7372;
  if (o <= 0 || a == 0) { *dI = 0; if (o > 0) *dI = 0.00116621 * 2 * o; return 0; }
  if (a < o) { F = (2 * o - a) * a; dF = 2 * a * doD + (2 * o - 2 * a) * daD; } else { F = o * o; dF = 2 * o * doD; }
  m = 0.00116621 * (1 + 0.0177211 * a); I = s * m * F;
  *dI = s * (0.00116621 * 0.0177211 * daD * F + m * dF);
  return I;
}
/* D = u - 10000 I(D): Newton from the last D, held to a bracket */
static double fet_solve(double u, double V, double D) {
  double lo = u < 0 ? u : 0, hi = u > 0 ? u : 0;
  if (D < lo || D > hi) D = u;
  for (int it = 0; it < 40; it++) {
    double dI, f = D + 10000.0 * fet_i(D, V, &dI) - u, df = 1 + 10000.0 * dI, nd;
    if (f > 0) hi = D; else lo = D;
    nd = df > 0 ? D - f / df : 0.5 * (lo + hi);
    if (nd <= lo || nd >= hi) nd = 0.5 * (lo + hi);
    if (fabs(nd - D) < 1e-12 * (1 + fabs(D))) return nd;
    D = nd;
  }
  return D;
}
/* the current through a diode behind a resistor rd with w across both (w <= 0: what leaks back), and its slope */
static inline double diode_rd(double w, double rd, double *di) {
  double i, f, df;
  if (w <= 0) { i = CC_IS * (exp(CC_VT1 * w) - 1); *di = CC_IS * CC_VT1 * exp(CC_VT1 * w); return i; }
  i = w / rd;                                                    /* a start from above: the resistor alone */
  { double id = CC_IS * (exp(CC_VT1 * w) - 1); if (id < i) i = id; }
  for (int it = 0; it < 60; it++) {
    f = rd * i + log1p(i / CC_IS) / CC_VT1 - w; df = rd + 1.0 / (CC_VT1 * (CC_IS + i));
    { double ni = i - f / df; if (ni <= 0) ni = 0.5 * i; if (fabs(ni - i) <= 1e-13 * i) { i = ni; break; } i = ni; }
  }
  *di = 1.0 / (rd + 1.0 / (CC_VT1 * (CC_IS + i)));
  return i;
}
static void compchan_set(rk_place *p) {
  chan_st *s = RK_ST_OF(chan_st, p); const float *v = p->v; double r = v[CC_RATIO], q = rk_clamp(v[CC_Q], 0.0001, 0.9999), n;
  int w = r > 20.5f ? 4 : r < 6 ? 0 : r < 10 ? 1 : r < 16 ? 2 : 3; const double *c = cc_net[w];
  s->on = v[CC_IN] > 0.5f;
  s->in = DYN_UNIT * rk_lin(v[CC_INPUT] - 10); s->out = rk_lin(v[CC_OUTPUT] - 5) / DYN_UNIT;
  n = 1 + c[5] * q + c[6] * q * q;
  s->rest = (1 - q) * (c[0] + c[1] * q) / n; s->bias = (c[2] + c[3] * q + c[4] * q * q) / n; s->k = c[7]; s->p = c[8];
  s->rd = 10.4 * rk_clamp(v[CC_ATTACK], 0.02, 1.2) / 1000.0 / CC_CAP; s->rel = rk_clamp(v[CC_RELEASE], 50, 1200) / 1000.0;
  s->hk = 1 - exp(-2 * RK_PI * 10.0 / p->rate);
}
static void compchan_start(rk_place *p) {
  chan_st *s = RK_ST_OF(chan_st, p); s->V = -1.6452; s->h[0] = s->h[1] = s->D[0] = s->D[1] = 0; compchan_set(p);
}
static void compchan_run(rk_place *p, float *l, float *r, int n) {
  chan_st *s = RK_ST_OF(chan_st, p); float *io[2] = { l, r }; double dt = 1.0 / p->rate;
  if (!s->on) return;
  for (int i = 0; i < n; i++) {
    double vd[2], V = s->V, Vn;
    for (int c = 0; c < 2; c++) {
      double u = s->in * io[c][i], D = fet_solve(u, V, s->D[c]), y = 21.0 * (D - s->h[c]), a = s->k * fabs(y);
      s->D[c] = D; s->h[c] += s->hk * (D - s->h[c]);
      vd[c] = (a < 10 ? a : 10) + s->bias;
      io[c][i] = (float)(s->out * y);
    }
    /* the capacitor at the frame's end: Vn - V = dt (i1 + i2) / C + dt (rest - Vn) / Release */
    Vn = V;
    for (int it = 0; it < 40; it++) {
      double d1, d2, I = diode_rd(vd[0] - Vn, s->rd, &d1) + diode_rd(vd[1] - Vn, s->rd, &d2);
      double f = Vn - V - dt * I / CC_CAP - dt * (s->rest - Vn) / s->rel, df = 1 + dt * (d1 + d2) / CC_CAP + dt / s->rel, nv = Vn - f / df;
      if (fabs(nv - Vn) < 1e-13) { Vn = nv; break; }
      Vn = nv;
    }
    s->V = Vn * (1 + s->p);
  }
}
const rk_fx rk_fx_compchan = { "Comp Chan", "VCompressorUrei1176S", compchan_ctl, CC_N, compchan_start, compchan_set, compchan_run, 0 };

/* ================================================================= Comp Bus ================================== */
/* "A classic bus compressor design from the centre section of a well-known British large-format mixing console"
 * (manual), as the code reader read it (trio-lab rack-q4, statements 7 and 8; its model nulls at -71.4 dB or better on
 * all 19 takes): the level, heard after a low cut and already turned down by the gain it makes (feedback), goes
 * through a ratio curve to a control voltage C; a diode on each side and a shared Attack resistor pull a capacitor V
 * down to it, a Release resistor (or Auto's two capacitors) lets it back to 0, and the gain is 7.46 dB a volt. The
 * ratio curves are the reader's own law fitted to the original's (within 13.5 mV). Makeup runs -10 to +30 dB, straight
 * (rack-q14, statement 5: rack-q10 had it -30 to +20); WetMix is a straight mix and AnalogLimit only picks the curve. */
enum { CB_WET, CB_THR, CB_ATTACK, CB_RATIO, CB_RELEASE, CB_MAKEUP, CB_IN, CB_EXT, CB_SCHP, CB_LIMIT, CB_LOG, CB_N };
static const rk_ctl compbus_ctl[CB_N] = { WET, { "Threshold", RK_DB, RT_LIN, -30, 20, -6, NULL }, { "Attack", RK_MS, RT_LOG, 0.1f, 30, 0.3f, NULL }, { "Ratio", RK_NUM, RT_STEP, 2, 10, 4, NULL },
  { "Release", RK_MS, RT_LOG, 100, 1200, 300, "Auto\0" }, { "Makeup", RK_DB, RT_LIN, -10, 30, 0, NULL }, ONOFF("In", 1), ONOFF("ExtSidechain", 0),
  { "SidechainHP", RK_HZ, RT_LOG, 20, 2000, 0, "Off\0" }, ONOFF("AnalogLimit", 0), ONOFF("Log", 0) };
/* v0 S c i0 R c1 i1 zc cc, at Ratio 2, 4, 10, AnalogLimit off then on */
static const double cb_curve[2][3][9] = {
  { { 0.02656, 3.3903, 0.0762, 8.02e-14, 10.91, 0.04755, 8.87e-5, 0, 0 },
    { 0.11078, 21.7087, 0.03279, 0.0509, 76.55, 0.05024, 1.15e-4, 0, 0 },
    { 0.19299, 61.5679, 0.02903, 0.0138, 267.6, 0.04997, 1.12e-4, 0, 0 } },
  { { 0.02388, 3.3884, 0.07723, 1.24e-13, 10.92, 0.05008, 1.02e-4, 16.0, 0.00373 },
    { 0.10798, 21.7173, 0.03898, 0.0651, 76.18, 0.05007, 1.06e-4, 16.0065, 0.02291 },
    { 0.19009, 62.935, 0.03574, 0.0194, 243.1, 0.04976, 1.02e-4, 16.0076, 0.02231 } } };
static const double cb_ra[6][2] = { { 0.1, 820 }, { 0.3, 2700 }, { 1, 8200 }, { 3, 27000 }, { 10, 82000 }, { 30, 270000 } };
static const double cb_rr[4][2] = { { 100, 180e3 }, { 300, 270e3 }, { 600, 560e3 }, { 1200, 1200e3 } };
#define CB_CAP 0.47e-6
#define CB_LOAD 3.3e6
#define CB_IS 5.9e-9         /* the diodes: 0.0475 ln(1 + i / CB_IS) volts */
#define CB_VT 0.0475
typedef struct { const double *k; double thr, ra, rr, hk, gk, makeup, x1[2], V, V1, V2, w[2], gdb; int on, limit, aut; } bus_st;
RK_FITS(bus_st);
static double nearest(const double (*t)[2], int n, double v) {     /* the table's row nearest in log */
  int b = 0; double lv = log(v > 1e-9 ? v : 1e-9);
  for (int i = 1; i < n; i++) if (fabs(log(t[i][0]) - lv) < fabs(log(t[b][0]) - lv)) b = i;
  return t[b][1];
}
/* the ratio curve: C for a level l, by the reader's law, solved in w = ln(1 + j / i0) from the last answer */
static double bus_curve(const double *k, int limit, double l, double *wp) {
  double i = l - k[0], w = *wp, lo = -80, hi = 80, z = 0;
  for (int it = 0; it < 80; it++) {
    double e = exp(w), j = k[3] * (e - 1), dj = k[3] * e, dz, f, df, ex, nw;
    z = k[1] * j + k[2] * w; dz = k[1] * dj + k[2];
    ex = exp(-z / k[5]);
    f = j + z / k[4] - k[6] * (ex - 1) - i; df = dj + dz / k[4] + k[6] * ex * dz / k[5];
    if (limit) { double el = exp((z - k[7]) / k[8]); f += el; df += el * dz / k[8]; }
    if (f > 0) hi = w; else lo = w;
    nw = w - f / df;
    if (!(nw > lo && nw < hi)) nw = 0.5 * (lo + hi);
    if (fabs(nw - w) < 1e-12) { w = nw; break; }
    w = nw;
  }
  *wp = w;
  { double j = k[3] * (exp(w) - 1); z = k[1] * j + k[2] * w; }
  if (!limit && z > 110) z = 110;                                  /* off: held at -110 V */
  return -z;
}
static void compbus_set(rk_place *p) {
  bus_st *s = RK_ST_OF(bus_st, p); const float *v = p->v; double ra = v[CB_RATIO], hp = v[CB_SCHP];
  s->on = v[CB_IN] > 0.5f; s->limit = v[CB_LIMIT] > 0.5f; s->aut = v[CB_RELEASE] > 1200.5f;
  s->k = cb_curve[s->limit][ra < 3 ? 0 : ra < 7 ? 1 : 2];
  s->thr = v[CB_THR]; s->makeup = v[CB_MAKEUP];
  s->ra = nearest(cb_ra, 6, v[CB_ATTACK]); s->rr = nearest(cb_rr, 4, v[CB_RELEASE]);
  s->hk = 1 - exp(-2 * RK_PI * (hp >= 20 && hp <= 500 ? hp : 2.34) / p->rate);    /* "Off" is 2.34 Hz */
  s->gk = 1 - exp(-2 * RK_PI * 3300.0 / p->rate);
}
static void compbus_start(rk_place *p) {
  bus_st *s = RK_ST_OF(bus_st, p);
  s->x1[0] = s->x1[1] = s->V = s->V1 = s->V2 = s->gdb = 0; s->w[0] = s->w[1] = -3; compbus_set(p);
}
/* the current the two diodes and the shared Attack resistor take from V towards C1, C2, found as the original finds it
 * (rack-q14, statement 3): each diode's own current from 1e-12, every frame anew, and only while V is above C on a side;
 * one step for both at once, the sum of the old two through ra, the slope of the side's own diode and ra alone. It ends
 * when both moved by less than a thousandth of themselves, or after the 12th step, wherever it then is: with one side
 * at work that is Newton's way and settles, with both alike and far apart the step is nearly twice too long and the
 * answer is still swinging at the 12th, so the first cycle of a loud sound comes through louder than the true one */
#ifndef CB_STEPS
#define CB_STEPS 12
#endif
static double bus_attack(double V, const double *C, double ra) {
  double I[2] = { 1e-12, 1e-12 }, ln_is = log(CB_IS);
  if (!(V > C[0] || V > C[1])) return 0;
  for (int it = 0; it < CB_STEPS; it++) {
    double sum = I[0] + I[1], nI[2]; int done = 1;
    for (int c = 0; c < 2; c++) {
      double F = sum * ra + CB_VT * (log(I[c] + CB_IS) - ln_is) - (V - C[c]);
      nI[c] = I[c] - F / (CB_VT / (I[c] + CB_IS) + ra);
      if (nI[c] < 0) nI[c] = 0;
      if (!(fabs(nI[c] - I[c]) < 1e-3 * fabs(I[c]))) done = 0;
    }
    I[0] = nI[0]; I[1] = nI[1];
    if (done) break;
  }
  return I[0] + I[1];
}
static void compbus_run(rk_place *p, float *l, float *r, int n) {
  bus_st *s = RK_ST_OF(bus_st, p); float *io[2] = { l, r }; double dt = 1.0 / p->rate;
  if (!s->on) return;
  for (int i = 0; i < n; i++) {
    double C[2], back = rk_lin(7.8 * s->V - s->thr), g, Vn, V1 = s->V1, V2 = s->V2;
    for (int c = 0; c < 2; c++) {
      double x = DYN_UNIT * io[c][i], d = x - s->x1[c];
      s->x1[c] += s->hk * (x - s->x1[c]);
      C[c] = bus_curve(s->k, s->limit, 0.864 * fabs(d) * back, &s->w[c]);
    }
    {   /* the capacitor, a step on from the frame before: C dV / dt = -I(V) - V / Rr - V / load; Auto is two in a row,
           each with its own resistor, the same current and load through both, and V their sum */
      double I = bus_attack(s->V, C, s->ra), J = I + s->V / CB_LOAD;
      if (!s->aut) Vn = s->V + dt / CB_CAP * (-J - s->V / s->rr);
      else {
        s->V1 = V1 + dt / 0.47e-6 * (-J - V1 / 91e3); s->V2 = V2 + dt / 6.8e-6 * (-J - V2 / 750e3); Vn = s->V1 + s->V2;
      }
    }
    s->V = Vn;
    s->gdb += s->gk * (7.46472 * Vn - s->gdb);
    g = rk_lin(s->gdb + s->makeup);
    l[i] = (float)(l[i] * g); r[i] = (float)(r[i] * g);
  }
}
const rk_fx rk_fx_compbus = { "Comp Bus", "VCompressorSSLMixbusS", compbus_ctl, CB_N, compbus_start, compbus_set, compbus_run, 0 };

/* ================================================================= Comp VCA ================================== */
/* A plain fast compressor, as the lab's code reader read it (rack-q9, statements 9 and 10; its model nulls at -90 dB at
 * the median of the 12 takes). The detector hears the peak of both sides together, straight and not in dB, times
 * InGain, never less than the threshold T: e += (1 - r) (c - e), r = 0.5^(1 / (time x rate)) with Attack's time while c
 * is above e and Release's otherwise, so the times are halving times, and e rests at T. Over T the gain in dB is
 * (Threshold - E) (1 - 1 / K), K = 1 + log2(Ratio), worked out anew each frame, no knee and no smoothing after it.
 * InGain is heard by the detector only; OutGain lifts the compressed sound, not the dry. Sidechain needs a side input,
 * which the rack is not given: it hears its own sound. */
enum { CV_WET, CV_ATTACK, CV_RELEASE, CV_THR, CV_INGAIN, CV_OUTGAIN, CV_RATIO, CV_SC, CV_N };
static const rk_ctl compvca_ctl[CV_N] = { WET, { "Attack", RK_MS, RT_LOG, 0.1f, 100, 1, NULL }, { "Release", RK_MS, RT_LOG, 10, 2000, 100, NULL }, { "Threshold", RK_DB, RT_LIN, -60, 0, -20, NULL },
  { "InGain", RK_DB, RT_LIN, -24, 24, 0, NULL }, { "OutGain", RK_DB, RT_LIN, -24, 48, 0, NULL }, { "Ratio", RK_NUM, RT_LOG, 1, 50, 4, NULL }, ONOFF("Sidechain", 0) };
#ifndef VCA_UNIT
#define VCA_UNIT DYN_UNIT
#endif
typedef struct { double e, T, th, ra, rr, k, in, out; int fresh; } vca_st;
RK_FITS(vca_st);
static void compvca_set(rk_place *p) {
  vca_st *s = RK_ST_OF(vca_st, p); const float *v = p->v; double ratio = v[CV_RATIO] > 1 ? v[CV_RATIO] : 1;
  s->th = rk_clamp(v[CV_THR], -60, 0); s->T = pow(10.0, s->th / 20.0);
  s->ra = pow(0.5, 1.0 / (rk_clamp(v[CV_ATTACK], 0.01, 10000) / 1000.0 * p->rate));
  s->rr = pow(0.5, 1.0 / (rk_clamp(v[CV_RELEASE], 0.01, 10000) / 1000.0 * p->rate));
  s->k = 1.0 - 1.0 / (1.0 + log2(ratio));
  s->in = VCA_UNIT * rk_lin(v[CV_INGAIN]); s->out = rk_lin(v[CV_OUTGAIN]);
  if (s->fresh) { s->e = s->T; s->fresh = 0; }
  if (s->e < s->T) s->e = s->T;
}
static void compvca_start(rk_place *p) { vca_st *s = RK_ST_OF(vca_st, p); s->fresh = 1; compvca_set(p); }
static void compvca_run(rk_place *p, float *l, float *r, int n) {
  vca_st *s = RK_ST_OF(vca_st, p);
  for (int i = 0; i < n; i++) {
    double a = fmax(fabs(l[i]), fabs(r[i])) * s->in, c = a > s->T ? a : s->T, g;
    s->e += (1.0 - (c > s->e ? s->ra : s->rr)) * (c - s->e);
    g = s->e >= s->T ? (s->th - 20.0 * log10(s->e)) * s->k : 0.0;
    g = s->out * pow(10.0, g / 20.0);
    l[i] = (float)(l[i] * g); r[i] = (float)(r[i] * g);
  }
}
const rk_fx rk_fx_compvca = { "Comp VCA", "VCompressorFastS", compvca_ctl, CV_N, compvca_start, compvca_set, compvca_run, 0 };

/* ================================================================= NoiseGate ================================= */
/* As the code reader wrote it down (rack-q10, statement 11). The detector hears the input through a one-pole low-pass
 * at LPFreq and then a one-pole high-pass at HPFreq, and takes the louder side, v. Threshold and Hysteresis are cubes
 * on the knob's way, but the gate forgets to cube them: it compares with X = 10^(dB / 60), so -60 dB opens at -20.
 * env = v, or env kr if that is larger; kr = exp(-2 pi / (Release 88200)), ka the same of Attack. A counter is set to
 * H = Hold 88200 + 0.5 (made whole, a half to the even one) while v is over X(Threshold), or while the counter is
 * above 1 and env over X(Threshold) X(Hysteresis); otherwise it falls by 2 a frame, so Hold lasts half as long as
 * written. While the counter is 0 or more the gain goes up, gain += (1 - gain)(1 - ka); below 0 it falls, gain *= kr.
 * Hysteresis below -12 dB is held at -12 (the table's bottom). With Preview on the detector's filtered sound is heard.
 * The measured opening at 0.3318 x Threshold + 0.1 dB of a sine's peak (22 Dec) is this X seen through the filters. */
enum { NG_WET, NG_ATTACK, NG_HOLD, NG_RELEASE, NG_THR, NG_SC, NG_HYST, NG_LP, NG_HP, NG_PREVIEW, NG_N };
static const rk_ctl noisegate_ctl[NG_N] = { WET, { "Attack", RK_MS, RT_LOG, 0.1f, 1000, 0.1f, NULL }, { "Hold", RK_MS, RT_LOG, 0.1f, 1000, 0.28f, NULL }, { "Release", RK_MS, RT_LOG, 1, 10000, 300, NULL },
  { "Threshold", RK_DB, RT_CUBE, -96, 0, -20, NULL }, ONOFF("Sidechain", 0), { "Hysteresis", RK_DB, RT_CUBE, -12, 0, -9.75f, NULL },
  { "LPFreq", RK_HZ, RT_LOG, 1, 100000, 100000, NULL }, { "HPFreq", RK_HZ, RT_LOG, 1, 100000, 1, NULL }, ONOFF("Preview", 0) };
#ifndef GATE_UNIT
#define GATE_UNIT 0.98387   /* the original's inner unit (rack-q1, statement 8) */
#endif
typedef struct { double alp, ahp, lp[2], hl[2], open_at, keep_at, ka, kr, env, g, count, h; int preview; } gate_st;
RK_FITS(gate_st);
static double gate_pole(double hz, double rate) { return 1.0 - exp(-2 * RK_PI * hz / rate); }
static void gate_set(rk_place *p) {
  gate_st *s = RK_ST_OF(gate_st, p); const float *v = p->v;
  double hy = rk_clamp(v[NG_HYST], -12, 0), held = v[NG_HOLD] / 1000.0 * p->rate + 0.5;
  s->open_at = pow(10.0, v[NG_THR] / 60.0); s->keep_at = s->open_at * pow(10.0, hy / 60.0);
  s->ka = exp(-2 * RK_PI / (fmax(v[NG_ATTACK], 0.01) / 1000.0 * p->rate));
  s->kr = exp(-2 * RK_PI / (fmax(v[NG_RELEASE], 0.1) / 1000.0 * p->rate));
  s->h = nearbyint(held);   /* the default rounding is to the nearest, a half to the even one */
  s->alp = gate_pole(v[NG_LP], p->rate); s->ahp = gate_pole(v[NG_HP], p->rate); s->preview = v[NG_PREVIEW] > 0.5f;
}
static void gate_start(rk_place *p) {
  gate_st *s = RK_ST_OF(gate_st, p);
  s->lp[0] = s->lp[1] = s->hl[0] = s->hl[1] = s->env = s->g = 0; s->count = -2; gate_set(p);
}
static void gate_run(rk_place *p, float *l, float *r, int n) {
  gate_st *s = RK_ST_OF(gate_st, p);
  for (int i = 0; i < n; i++) {
    double k[2] = { l[i] * GATE_UNIT, r[i] * GATE_UNIT }, v = 0;
    for (int c = 0; c < 2; c++) {
      s->lp[c] += s->alp * (k[c] - s->lp[c]);                 /* one-pole low-pass at LPFreq */
      s->hl[c] += s->ahp * (s->lp[c] - s->hl[c]); k[c] = s->lp[c] - s->hl[c];   /* then a one-pole high-pass at HPFreq */
      if (fabs(k[c]) > v) v = fabs(k[c]);
    }
    s->env = v > s->env * s->kr ? v : s->env * s->kr;
    if (v > s->open_at || (s->count > 1 && s->env > s->keep_at)) s->count = s->h;
    else if (s->count > -2) s->count -= 2;
    if (s->count >= 0) s->g += (1 - s->g) * (1 - s->ka); else s->g *= s->kr;
    if (s->g < 1e-30) s->g = 0;
    if (s->preview) { l[i] = (float)(k[0] / GATE_UNIT); r[i] = (float)(k[1] / GATE_UNIT); }
    else { l[i] = (float)(l[i] * s->g); r[i] = (float)(r[i] * s->g); }
  }
}
const rk_fx rk_fx_noisegate = { "NoiseGate", "VNoiseGateS", noisegate_ctl, NG_N, gate_start, gate_set, gate_run, 0 };

/* ================================================================= EnvShaper ================================= */
/* The stroke and the ringing-on of each sound made stronger or weaker. As the code reader read it (rack-q6,
 * statements 10 and 11; all 11 takes at -68 dB or better in its model): one key for both sides, the left input; four
 * followers of it, V0 and V1 quick (their difference is the stroke), V2 and V3 slow (the ringing-on). A time is
 * t(v) = 2^(12 v - 9) s for a label v of 0..1, its share a frame 2 pi / (rate t), at most 1; h = 0.3 max(0, Attack - 0.5):
 *   V0 rises 8 times label 0's share and falls label 0.755 + 0.015 h's; V1 rises 8 times label 0.58 + h's, falls as V0;
 *   V2 rises label 0.2's and falls label 0.55 + 0.3 Fast's; V3 rises label 0.25's and falls label 0.45 + 0.3 Fast's.
 *   V0 to V2 follow j = 1.5 |key|: their e jumps up to j, then goes the fall's share towards it, and V goes the rise's
 *   share towards e. V3 follows j = min(|key|, 1): at each jump its fall's share starts at 0.05 of its own and grows
 *   1.00001 times a frame (it holds first, then falls faster and faster). All four are held to 0..1, under 1e-5 they
 *   are 0.
 * a = max(0, V0 - V1) / V0 and b = max(0, V3 - V2) / V3; gain = ((1 + a (2 Attack - 1)) (1 + b / (1 + 1.5 a) (2 Sustain
 * - 1)))^3, the same on both sides, so 50 / 50 leaves the sound as it is (Fast Sustain too, as we measured). The side
 * chain (Sidechain on) is not wired in this rack: the left input keys it then too. */
enum { ES_WET, ES_ATTACK, ES_SUSTAIN, ES_FAST, ES_SC, ES_N };
static const rk_ctl envshaper_ctl[ES_N] = { WET, PCT("Attack", 50), PCT("Sustain", 50), PCT("Fast Sustain", 50), ONOFF("Sidechain", 0) };
#ifndef ES_UNIT
#define ES_UNIT 0.98387
#endif
typedef struct { double rise[4], fall[4], e[4], V[4], r3, att, sus; } shaper_st;
RK_FITS(shaper_st);
static double es_share(double v, double rate) { double t = rk_pow2(12.0 * v - 9.0), k = 2.0 * RK_PI / (rate * t); return k > 1 ? 1 : k; }
static void shaper_set(rk_place *p) {
  shaper_st *s = RK_ST_OF(shaper_st, p); const float *v = p->v; double fast = rk_clamp(v[ES_FAST] / 100.0, 0, 1), h;
  s->att = rk_clamp(v[ES_ATTACK] / 100.0, 0, 1); s->sus = rk_clamp(v[ES_SUSTAIN] / 100.0, 0, 1);
  h = 0.3 * (s->att > 0.5 ? s->att - 0.5 : 0);
  s->rise[0] = 8 * es_share(0, p->rate);            s->fall[0] = es_share(0.755 + 0.015 * h, p->rate);
  s->rise[1] = 8 * es_share(0.58 + h, p->rate);     s->fall[1] = s->fall[0];
  s->rise[2] = es_share(0.2, p->rate);              s->fall[2] = es_share(0.55 + 0.3 * fast, p->rate);
  s->rise[3] = es_share(0.25, p->rate);             s->fall[3] = es_share(0.45 + 0.3 * fast, p->rate);
  for (int k = 0; k < 4; k++) if (s->rise[k] > 1) s->rise[k] = 1;
}
static void shaper_start(rk_place *p) { shaper_st *s = RK_ST_OF(shaper_st, p); for (int k = 0; k < 4; k++) s->e[k] = s->V[k] = 0; s->r3 = 0; shaper_set(p); }
static inline double es_hold(double v) { return v > 1 ? 1 : v < 1e-5 ? 0 : v; }
static void shaper_run(rk_place *p, float *l, float *r, int n) {
  shaper_st *s = RK_ST_OF(shaper_st, p);
  for (int i = 0; i < n; i++) {
    double key = fabs(ES_UNIT * l[i]), j = 1.5 * key, j3 = key > 1 ? 1 : key, a, b, g;
    for (int k = 0; k < 3; k++) {
      if (j > s->e[k]) s->e[k] = j;
      s->e[k] += (j - s->e[k]) * s->fall[k];
      s->V[k] = es_hold(s->V[k] + (s->e[k] - s->V[k]) * s->rise[k]);
    }
    if (j3 > s->e[3]) { s->e[3] = j3; s->r3 = 0.05 * s->fall[3]; }
    s->e[3] += (j3 - s->e[3]) * s->r3; s->r3 *= 1.00001;
    s->V[3] = es_hold(s->V[3] + (s->e[3] - s->V[3]) * s->rise[3]);
    a = s->V[0] > 0 && s->V[0] > s->V[1] ? (s->V[0] - s->V[1]) / s->V[0] : 0;
    b = s->V[3] > 0 && s->V[3] > s->V[2] ? (s->V[3] - s->V[2]) / s->V[3] : 0;
    g = (1 + a * (2 * s->att - 1)) * (1 + b / (1 + 1.5 * a) * (2 * s->sus - 1)); g = g * g * g;
    l[i] = (float)(l[i] * g); r[i] = (float)(r[i] * g);
  }
}
const rk_fx rk_fx_envshaper = { "EnvShaper", "VDSPDrumDynamics", envshaper_ctl, ES_N, shaper_start, shaper_set, shaper_run, 0 };
