/* rack_dyn.c - RACK's level kinds: Comp Chan, Comp Bus, Comp VCA, NoiseGate and EnvShaper.
 * Comp Chan, Comp Bus and EnvShaper are as the lab's code reader read them (rack-q4, rack-q6). Comp VCA is still the
 * published design the three began as: the level in dB, a curve that says how much to take away, and that amount
 * smoothed with one time on the way in and another on the way back (D. Giannoulis, M. Massberg and J. Reiss, "Digital
 * Dynamic Range Compressor Design", JAES 2012).
 * Measured so far (one made-up preset each, 22 Dec 2026, a sine that swells or jumps): Comp Bus at Threshold -6,
 * Ratio 4 takes two thirds of every dB over -22.5 dB peak; Comp Chan at Input 17, Ratio 4 lifts by 19.8 dB and gives
 * 0.29 dB for each dB over -11.4 dB peak at its output; Comp VCA at -20 dB, 4:1 holds a -8 dB peak sine 7.9 dB down and
 * lets go with a time 1.75 times its Release; EnvShaper at 50 / 50 / 50 leaves the sound as it is.
 * The rest is first form and says LAW. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "rack_int.h"

#define WET { "WetMix", RK_PCT, RT_LIN, 0, 100, 100, NULL }
#define ONOFF(n, d) { n, RK_ONOFF, RT_STEP, 0, 1, d, NULL }
#define PCT(n, d) { n, RK_PCT, RT_LIN, 0, 100, d, NULL }

/* the shared part: how many dB to take away (a number <= 0) for a level, smoothed */
typedef struct { double thr, slope, knee, in_k, out_k, gr, pre, post; rk_p1 key[2]; int key_on; } comp;
static void comp_set(comp *c, double thr_db, double ratio, double knee_db, double attack_ms, double release_ms, double rate) {
  c->thr = thr_db; c->slope = 1.0 - 1.0 / (ratio < 1 ? 1 : ratio); c->knee = knee_db;
  c->in_k = exp(-1000.0 / ((attack_ms < 0.005 ? 0.005 : attack_ms) * rate)); c->out_k = exp(-1000.0 / ((release_ms < 1 ? 1 : release_ms) * rate));
}
static inline double comp_gain(comp *c, double key) {
  double lv = rk_db(key), over = lv - c->thr, want, k;
  if (c->knee > 0 && over > -0.5 * c->knee && over < 0.5 * c->knee) want = -c->slope * (over + 0.5 * c->knee) * (over + 0.5 * c->knee) / (2 * c->knee);
  else want = over > 0 ? -c->slope * over : 0;
  k = want < c->gr ? c->in_k : c->out_k; c->gr = want + k * (c->gr - want);
  return pow(10.0, c->gr / 20.0);
}
static void comp_run(comp *c, float *l, float *r, int n) {
  for (int i = 0; i < n; i++) {
    double a = c->pre * l[i], b = c->pre * r[i], ka = a, kb = b, g;
    if (c->key_on) { ka = rk_p1_hp(&c->key[0], a); kb = rk_p1_hp(&c->key[1], b); }
    ka = fabs(ka); kb = fabs(kb); g = comp_gain(c, ka > kb ? ka : kb) * c->post;
    l[i] = (float)(a * g); r[i] = (float)(b * g);
  }
}
RK_FITS(comp);

typedef struct { comp c; int on; } dyn_st;
RK_FITS(dyn_st);
static void dyn_start(rk_place *p) { p->fx->set(p); }
static void dyn_run(rk_place *p, float *l, float *r, int n) { dyn_st *s = RK_ST_OF(dyn_st, p); if (s->on) comp_run(&s->c, l, r, n); }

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
 * ratio curves are the reader's own law fitted to the original's (within 13.5 mV). */
enum { CB_WET, CB_THR, CB_ATTACK, CB_RATIO, CB_RELEASE, CB_MAKEUP, CB_IN, CB_EXT, CB_SCHP, CB_LIMIT, CB_LOG, CB_N };
static const rk_ctl compbus_ctl[CB_N] = { WET, { "Threshold", RK_DB, RT_LIN, -20, 20, -6, NULL }, { "Attack", RK_MS, RT_LOG, 0.1f, 30, 0.3f, NULL }, { "Ratio", RK_NUM, RT_STEP, 2, 10, 4, NULL },
  { "Release", RK_MS, RT_LOG, 100, 1200, 300, "Auto\0" }, { "Makeup", RK_DB, RT_LIN, 0, 20, 0, NULL }, ONOFF("In", 1), ONOFF("ExtSidechain", 0),
  { "SidechainHP", RK_HZ, RT_LOG, 20, 500, 0, "Off\0" }, ONOFF("AnalogLimit", 0), ONOFF("Log", 0) };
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
/* the current the two diodes and the shared Attack resistor take from V towards C1, C2: I = sum g(V - Cc - ra I) */
static double bus_pull(double V, const double *C, double ra, double *dI) {
  double I = 0, lo = 0, hi = 0;
  for (int c = 0; c < 2; c++) { double u = V - C[c]; if (u > 0 && u / ra > hi) hi = u / ra; }
  if (hi <= 0) { *dI = 0; return 0; }
  I = 0.5 * hi;
  for (int it = 0; it < 80; it++) {
    double f = I, df = 1, sg = 0, nI;
    for (int c = 0; c < 2; c++) {
      double u = V - C[c] - ra * I;
      if (u > 0) { double e = CB_IS * exp(u / CB_VT); f -= e - CB_IS; df += e / CB_VT * ra; sg += e / CB_VT; }
    }
    if (f > 0) hi = I; else lo = I;
    nI = I - f / df;
    if (!(nI > lo && nI < hi)) nI = 0.5 * (lo + hi);
    if (fabs(nI - I) < 1e-15 + 1e-12 * I) { I = nI; *dI = sg / df; return I; }
    I = nI;
  }
  { double sg = 0, df = 1; for (int c = 0; c < 2; c++) { double u = V - C[c] - ra * I; if (u > 0) { double e = CB_IS * exp(u / CB_VT); sg += e / CB_VT; df += e / CB_VT * ra; } } *dI = sg / df; }
  return I;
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
      double dI, I = bus_pull(s->V, C, s->ra, &dI), J = I + s->V / CB_LOAD;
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
enum { CV_WET, CV_ATTACK, CV_RELEASE, CV_THR, CV_INGAIN, CV_OUTGAIN, CV_RATIO, CV_SC, CV_N };
static const rk_ctl compvca_ctl[CV_N] = { WET, { "Attack", RK_MS, RT_LOG, 0.1f, 100, 1, NULL }, { "Release", RK_MS, RT_LOG, 10, 2000, 100, NULL }, { "Threshold", RK_DB, RT_LIN, -60, 0, -20, NULL },
  { "InGain", RK_DB, RT_LIN, -24, 24, 0, NULL }, { "OutGain", RK_DB, RT_LIN, -24, 24, 0, NULL }, { "Ratio", RK_NUM, RT_LOG, 1, 50, 4, NULL }, ONOFF("Sidechain", 0) };
/* Measured on its ramps (sine, 22 Dec 2026): InGain lifts only what the curve hears (a quiet sound comes out as it went
 * in; 6 dB more of a loud one takes 4.5 dB more away), and the curve takes less than 1 - 1 / Ratio of each dB over
 * Threshold: 0.492 at Ratio 2, 0.658 at 4 (Threshold -10, -20, -28 alike), 0.753 at 10; between them straight in
 * the log of Ratio, past 10 LAW. Group null -43 dB (was -19). */
static double vca_slope(double ratio) {
  static const double at[5][2] = { { 1, 0 }, { 2, 0.492 }, { 4, 0.658 }, { 10, 0.753 }, { 50, 0.86 } };
  int i = 0;
  if (ratio <= 1) return 0;
  while (i < 3 && ratio > at[i + 1][0]) i++;
  double u = log(ratio / at[i][0]) / log(at[i + 1][0] / at[i][0]);
  return at[i][1] + (u > 1 ? 1 : u) * (at[i + 1][1] - at[i][1]);
}
static void compvca_set(rk_place *p) {
  dyn_st *s = RK_ST_OF(dyn_st, p); const float *v = p->v; double in = rk_lin(v[CV_INGAIN]);
  s->on = 1; s->c.key_on = 0; s->c.pre = in;
  comp_set(&s->c, v[CV_THR], v[CV_RATIO], 0.0, v[CV_ATTACK], 1.75 * v[CV_RELEASE], p->rate);
  s->c.slope = vca_slope(v[CV_RATIO]);
  s->c.post = rk_lin(v[CV_OUTGAIN]) / (in > 1e-9 ? in : 1e-9);
}
const rk_fx rk_fx_compvca = { "Comp VCA", "VCompressorFastS", compvca_ctl, CV_N, dyn_start, compvca_set, dyn_run, 0 };

/* ================================================================= NoiseGate ================================= */
/* Shut until the key's level passes Threshold; open for Hold after it last was over Threshold + Hysteresis; then shut
 * again at the pace of Release (the manual's own words). Measured (16 takes, steps and ramps of a 262 Hz sine):
 * - the threshold's scale is about a third: it opens where the key's PEAK reaches 0.3318 x Threshold + 0.1 dB (-90
 *   dB opens at -29.8 dB peak, -60 at -19.8, -30 at -9.9; a sine's rms is 3 dB lower), so -20 and above never open
 *   on a sound under -6.5 dB peak; -90 is a value the files use, so the range reaches below -80;
 * - Release: the gain falls 54.4 dB in the written time (a one-pole whose time constant is Release / 2 pi), and the
 *   detector lets go just as fast: after a drop from -8 to -35 dB peak it shuts 0.29 x Release - 11 ms later, which
 *   is where a peak follower with that release passes Threshold / 3 + Hysteresis / 3 (15.3 dB down);
 * - opening is at once (Attack 0.1 ms); HPFreq 1 kHz keeps a 262 Hz key shut (two poles), LPFreq 5 kHz changes
 *   nothing: the filters act on the key only;
 * - after about 0.7 s shut the original holds a floor near -110 dB, then true silence: left out.
 * LAW: Hysteresis (-20 sounds exactly as the -9.75 default, 0 does not), Hold, Sidechain. */
enum { NG_WET, NG_ATTACK, NG_HOLD, NG_RELEASE, NG_THR, NG_SC, NG_HYST, NG_LP, NG_HP, NG_PREVIEW, NG_N };
static const rk_ctl noisegate_ctl[NG_N] = { WET, { "Attack", RK_MS, RT_LOG, 0.01f, 100, 0.1f, NULL }, { "Hold", RK_MS, RT_LOG, 0.1f, 1000, 0.28f, NULL }, { "Release", RK_MS, RT_LOG, 1, 2000, 300, NULL },
  { "Threshold", RK_DB, RT_LIN, -120, 0, -20, NULL }, ONOFF("Sidechain", 0), { "Hysteresis", RK_DB, RT_LIN, -24, 0, -9.75f, NULL },
  { "LPFreq", RK_HZ, RT_LOG, 20, 100000, 100000, NULL }, { "HPFreq", RK_HZ, RT_LOG, 1, 20000, 1, NULL }, ONOFF("Preview", 0) };
#define GATE_SCALE 0.3318  /* the opening peak, dB, against Threshold: from -90 to -30, within 0.05 dB */
#define GATE_LIFT 0.10
#ifndef GATE_HYST_MAX
#define GATE_HYST_MAX 9.75   /* LAW: -20 acts as -9.75 */
#endif
typedef struct { rk_bq lp, hp; rk_bqz lz[2], hz[2]; double open_at, shut_at, up, down, det, g; long hold, held; int open, preview, lp_on, hp_on; } gate_st;
RK_FITS(gate_st);
static void gate_set(rk_place *p) {
  gate_st *s = RK_ST_OF(gate_st, p); const float *v = p->v; double hy = -v[NG_HYST];
  if (hy < 0) hy = 0;
  if (hy > GATE_HYST_MAX) hy = GATE_HYST_MAX;
  s->open_at = rk_lin(GATE_SCALE * v[NG_THR] + GATE_LIFT); s->shut_at = rk_lin(GATE_SCALE * (v[NG_THR] - hy) + GATE_LIFT);
  s->up = 1000.0 / ((v[NG_ATTACK] < 0.01f ? 0.01 : v[NG_ATTACK]) * p->rate);
  s->down = exp(-2 * RK_PI * 1000.0 / ((v[NG_RELEASE] < 1 ? 1 : v[NG_RELEASE]) * p->rate));
  s->hold = (long)(v[NG_HOLD] * p->rate / 1000.0); s->preview = v[NG_PREVIEW] > 0.5f;
  s->lp_on = v[NG_LP] < 0.45 * p->rate; s->hp_on = v[NG_HP] > 2;
  if (s->lp_on) rk_bq_set(&s->lp, BQ_LP, v[NG_LP], 0.7071, 0, p->rate);
  if (s->hp_on) rk_bq_set(&s->hp, BQ_HP, v[NG_HP], 0.7071, 0, p->rate);
}
static void gate_start(rk_place *p) { gate_set(p); }
static void gate_run(rk_place *p, float *l, float *r, int n) {
  gate_st *s = RK_ST_OF(gate_st, p);
  for (int i = 0; i < n; i++) {
    double ka = l[i], kb = r[i], key;
    if (s->hp_on) { ka = rk_bq_run(&s->hp, &s->hz[0], ka); kb = rk_bq_run(&s->hp, &s->hz[1], kb); }
    if (s->lp_on) { ka = rk_bq_run(&s->lp, &s->lz[0], ka); kb = rk_bq_run(&s->lp, &s->lz[1], kb); }
    key = fabs(ka) > fabs(kb) ? fabs(ka) : fabs(kb);
    s->det = key > s->det * s->down ? key : s->det * s->down;
    if (s->det >= s->open_at) { s->open = 1; s->held = 0; }
    else if (s->open) { if (s->det >= s->shut_at) s->held = 0; else if (++s->held > s->hold) s->open = 0; }
    if (s->open) { s->g += s->up; if (s->g > 1) s->g = 1; } else s->g *= s->down;
    if (s->preview) { l[i] = (float)ka; r[i] = (float)kb; } else { l[i] = (float)(l[i] * s->g); r[i] = (float)(r[i] * s->g); }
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
