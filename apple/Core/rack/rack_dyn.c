/* rack_dyn.c - RACK's level kinds: Comp Chan, Comp Bus, Comp VCA, NoiseGate and EnvShaper.
 * The three compressors are one published design with different numbers: the level in dB, a curve that says how much
 * to take away, and that amount smoothed with one time on the way in and another on the way back (D. Giannoulis,
 * M. Massberg and J. Reiss, "Digital Dynamic Range Compressor Design", JAES 2012).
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

/* ================================================================= Comp Chan ================================= */
/* "Derived from a classic feedback-based FET limiting amplifier" with a fixed threshold (manual). LAW: the take is
 * read as a curve on the level after Input; Q and Asym (0.5 in the take) are not played yet; "Nuke" as a very
 * high ratio. */
enum { CC_WET, CC_INPUT, CC_ATTACK, CC_RELEASE, CC_Q, CC_ASYM, CC_RATIO, CC_OUTPUT, CC_IN, CC_N };
static const rk_ctl compchan_ctl[CC_N] = { WET, { "Input", RK_DB, RT_LIN, -20, 40, 17, NULL }, { "Attack", RK_MS, RT_LOG, 0.02f, 1.2f, 0.06f, NULL }, { "Release", RK_MS, RT_LOG, 50, 1200, 400, NULL },
  { "Q", RK_NUM, RT_LIN, 0, 1, 0.5f, NULL }, { "Asym", RK_NUM, RT_LIN, 0, 1, 0.5f, NULL }, { "Ratio", RK_NUM, RT_STEP, 4, 20, 4, "Nuke\0" }, { "Output", RK_DB, RT_LIN, -40, 20, 0, NULL }, ONOFF("In", 1) };
typedef struct { comp c; int on; } dyn_st;
RK_FITS(dyn_st);
static void compchan_set(rk_place *p) {
  dyn_st *s = RK_ST_OF(dyn_st, p); const float *v = p->v; double ratio = v[CC_RATIO] > 20.5f ? 30.0 : v[CC_RATIO];
  s->on = v[CC_IN] > 0.5f; s->c.key_on = 0;
  s->c.pre = rk_lin(v[CC_INPUT] + 1.8);                  /* measured: 19.8 dB of lift at Input 17 (18.0 for the faintest sound: LAW) */
  comp_set(&s->c, -11.4, 0.86 * ratio, 2.0, v[CC_ATTACK], v[CC_RELEASE], p->rate);   /* measured at "4": 3.43 to 1 */
  s->c.post = rk_lin(v[CC_OUTPUT]);
}
static void dyn_start(rk_place *p) { p->fx->set(p); }
static void dyn_run(rk_place *p, float *l, float *r, int n) { dyn_st *s = RK_ST_OF(dyn_st, p); if (s->on) comp_run(&s->c, l, r, n); }
const rk_fx rk_fx_compchan = { "Comp Chan", "VCompressorUrei1176S", compchan_ctl, CC_N, dyn_start, compchan_set, dyn_run, 0 };

/* ================================================================= Comp Bus ================================== */
/* "A classic bus compressor design from the centre section of a well-known British large-format mixing console"
 * (manual). LAW: 1 + Ratio / 2 as the true ratio (measured only at 4), the Auto release, the key's high-pass as
 * first order; AnalogLimit and Log are not played yet. */
enum { CB_WET, CB_THR, CB_ATTACK, CB_RATIO, CB_RELEASE, CB_MAKEUP, CB_IN, CB_EXT, CB_SCHP, CB_LIMIT, CB_LOG, CB_N };
static const rk_ctl compbus_ctl[CB_N] = { WET, { "Threshold", RK_DB, RT_LIN, -20, 20, -6, NULL }, { "Attack", RK_MS, RT_LOG, 0.1f, 30, 0.3f, NULL }, { "Ratio", RK_NUM, RT_STEP, 2, 10, 4, NULL },
  { "Release", RK_MS, RT_LOG, 100, 1200, 300, "Auto\0" }, { "Makeup", RK_DB, RT_LIN, 0, 20, 0, NULL }, ONOFF("In", 1), ONOFF("ExtSidechain", 0),
  { "SidechainHP", RK_HZ, RT_LOG, 20, 500, 0, "Off\0" }, ONOFF("AnalogLimit", 0), ONOFF("Log", 0) };
static void compbus_set(rk_place *p) {
  dyn_st *s = RK_ST_OF(dyn_st, p); const float *v = p->v; double rel = v[CB_RELEASE] > 1200.5f ? 600.0 : v[CB_RELEASE];
  s->on = v[CB_IN] > 0.5f; s->c.pre = 1.0;
  s->c.key_on = v[CB_SCHP] >= 20.0f && v[CB_SCHP] <= 500.0f;
  if (s->c.key_on) for (int c = 0; c < 2; c++) rk_p1_set(&s->c.key[c], v[CB_SCHP], p->rate);
  comp_set(&s->c, v[CB_THR] - 16.5, 1.0 + 0.5 * v[CB_RATIO], 0.0, v[CB_ATTACK], rel, p->rate);
  s->c.post = rk_lin(v[CB_MAKEUP]);
}
const rk_fx rk_fx_compbus = { "Comp Bus", "VCompressorSSLMixbusS", compbus_ctl, CB_N, dyn_start, compbus_set, dyn_run, 0 };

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
/* The stroke and the ringing-on of each sound made stronger or weaker: a quick and a slow follower of the level, and
 * the gain goes by how far they are apart (the "transient designer" idea; P. Wolpert's SPL circuit is the known one).
 * Measured: at 50 / 50 / 50 the sound passes untouched. LAW: the times, the 12 dB at the ends, "Fast Sustain" as the
 * slow follower's speed (the manual calls it Signal Bias). */
enum { ES_WET, ES_ATTACK, ES_SUSTAIN, ES_FAST, ES_SC, ES_N };
static const rk_ctl envshaper_ctl[ES_N] = { WET, PCT("Attack", 50), PCT("Sustain", 50), PCT("Fast Sustain", 50), ONOFF("Sidechain", 0) };
typedef struct { rk_env quick, slow; double att, sus; int still; } shaper_st;
RK_FITS(shaper_st);
static void shaper_set(rk_place *p) {
  shaper_st *s = RK_ST_OF(shaper_st, p); const float *v = p->v; double bias = pow(4.0, (rk_clamp(v[ES_FAST], 0, 100) - 50.0) / 50.0);
  s->att = (rk_clamp(v[ES_ATTACK], 0, 100) - 50.0) / 50.0; s->sus = (rk_clamp(v[ES_SUSTAIN], 0, 100) - 50.0) / 50.0;
  s->still = s->att == 0 && s->sus == 0;
  rk_env_set(&s->quick, 0.5, 30.0 * bias, p->rate); rk_env_set(&s->slow, 20.0 * bias, 300.0 * bias, p->rate);
}
static void shaper_start(rk_place *p) { shaper_set(p); }
static void shaper_run(rk_place *p, float *l, float *r, int n) {
  shaper_st *s = RK_ST_OF(shaper_st, p);
  for (int i = 0; i < n; i++) {
    double key = fabs(l[i]) > fabs(r[i]) ? fabs(l[i]) : fabs(r[i]), q = rk_db(rk_env_run(&s->quick, key) + 1e-6), w = rk_db(rk_env_run(&s->slow, key) + 1e-6), d = q - w, g;
    if (s->still) continue;
    g = pow(10.0, rk_clamp((d > 0 ? s->att : -s->sus) * 0.5 * fabs(d), -24, 24) / 20.0);
    l[i] = (float)(l[i] * g); r[i] = (float)(r[i] * g);
  }
}
const rk_fx rk_fx_envshaper = { "EnvShaper", "VDSPDrumDynamics", envshaper_ctl, ES_N, shaper_start, shaper_set, shaper_run, 0 };
