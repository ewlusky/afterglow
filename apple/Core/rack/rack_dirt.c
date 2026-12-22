/* rack_dirt.c - RACK's rough kinds: Drive, BitCrusher, DirtyDAC, Enhancer and Filter Mod.
 * Measured so far (one made-up preset each, 22 Dec 2026): Drive's Diode way is a pair of diodes across the signal,
 * u = y + a sinh(y / b) with a = 3.54e-5 and b = 0.0677, u the input times the Drive (thirteen points of a sine that
 * swells, all within 0.005); BitCrusher's steps at 4 bits are 1/16 apart with one at nought; Filter Mod's low-pass at
 * "+12 st", Res 0 is two poles at C5 with damping 2.04 behind a first-order low cut at 10 Hz (what is left: -59 dB).
 * Drive's four curves and the low cut after them, and BitCrusher's hold, are read from their full sets of takes (below).
 * The rest is first form from the manual and says LAW.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "rack_int.h"

#define WET { "WetMix", RK_PCT, RT_LIN, 0, 100, 100, NULL }
#define ONOFF(n, d) { n, RK_ONOFF, RT_STEP, 0, 1, d, NULL }
#define PCT(n, d) { n, RK_PCT, RT_LIN, 0, 100, d, NULL }
#define CROSS { "LPFreq", RK_HZ, RT_LOG, 20, 100000, 100000, NULL }, { "HPFreq", RK_HZ, RT_LOG, 1, 20000, 1, NULL }, { "Dirty", RK_DB, RT_DBOO, -60, 0, 0, NULL }, \
  { "Clean", RK_DB, RT_DBOO, -60, 0, RK_OFF_DB, NULL }, { "Tone", RK_HZ, RT_LOG, 20, 100000, 100000, NULL }

/* The band that is roughened and the rest that is kept clean (manual: the two cuts "act as crossover filters", and
 * Clean is what they took away). LAW: first-order cuts of the plain form, low cut first. The rough sound then loses
 * its DC through a one-pole low cut at 4.21 Hz (measured on Drive's saws, -14 -> -31 dB; BitCrusher -23.5 -> -26.7). */
typedef struct { rk_c1 hp[2], lp[2], tone[2], dc[2]; double dirty, clean; } cross;
static void cross_set(cross *x, const float *v, double rate) {          /* v points at LPFreq */
  for (int c = 0; c < 2; c++) { rk_c1_set(&x->lp[c], v[0], rate); rk_c1_set(&x->hp[c], v[1], rate); rk_c1_set(&x->tone[c], v[4], rate); rk_c1_set(&x->dc[c], 4.21, rate); }
  x->dirty = rk_lin(v[2]); x->clean = rk_lin(v[3]);
}
static inline double cross_band(cross *x, int c, double in) { return rk_c1_lp(&x->lp[c], rk_c1_hp(&x->hp[c], in)); }
static inline double cross_out(cross *x, int c, double in, double band, double rough) {
  return x->dirty * rk_c1_hp(&x->dc[c], rk_c1_lp(&x->tone[c], rough)) + x->clean * (in - band);
}

/* ================================================================= Drive ===================================== */
/* Measured 22 Dec 2026 on its 46 takes (sines that swell and saws, each way at Drive 0 to 50 dB; nulls -23 to -57
 * dB): the band times the Drive (exact: 20 dB = x10) through the way's curve, then Tone, then a DC blocker at 4.21 Hz
 * (a pole of 0.9997 at 88.2 kHz: without it the saws null 12 dB worse and the sound lingers after the note):
 *   Diode: a pair of diodes, u = y + 3.54e-5 sinh(y / 0.0677), held at the rails;
 *   Ota: 1.025 tanh(u / 1.025 + 0.09) less what it gives at rest (the offset makes its even overtones);
 *   OpAmp: clean to the rails, +-1.012, then flat;
 *   HalfRect: the upper half clean to the rail, the lower half held at -0.1 (so a loud sound turns square). */
enum { V_WET, V_MODE, V_DRIVE, V_CROSS, V_N = V_CROSS + 5 };
static const rk_ctl drive_ctl[V_N] = { WET, { "Mode", RK_ENUM, RT_STEP, 0, 3, 0, "Diode\0Ota\0OpAmp\0HalfRect\0" }, { "Drive", RK_DB, RT_LIN, 0, 50, 15, NULL }, CROSS };
typedef struct { cross x; rk_ramp g; float g_to; int mode; } drive_st;
RK_FITS(drive_st);
#define DR_RAIL 1.012
#define OTA_K 1.025
#define OTA_B 0.09
#define DIODE_A 3.54e-5
#define DIODE_B 0.0677
/* y of u = y + a sinh(y / b): Newton's steps from above, where both of the curve's ends are over the answer */
static inline double diode_pair(double u) {
  double s = u < 0 ? -1.0 : 1.0, y, t;
  u = fabs(u); if (u < 1e-9) return 0;
  t = DIODE_B * log(2.0 * u / DIODE_A + 1.0);            /* where the diodes alone would hold it */
  y = u < t ? u : t;
  for (int i = 0; i < 4; i++) {
    double e = exp(y / DIODE_B), sh = 0.5 * (e - 1.0 / e), ch = 0.5 * (e + 1.0 / e);
    y -= (y + DIODE_A * sh - u) / (1.0 + DIODE_A / DIODE_B * ch);
  }
  return s * y;
}
static inline double rough(int mode, double u) {
  double y;
  switch (mode) {
    case 1: return OTA_K * (tanh(u / OTA_K + OTA_B) - tanh(OTA_B));
    case 2: return u > DR_RAIL ? DR_RAIL : u < -DR_RAIL ? -DR_RAIL : u;
    case 3: return u > DR_RAIL ? DR_RAIL : u < -0.1 ? -0.1 : u;
    default: y = diode_pair(u); return y > DR_RAIL ? DR_RAIL : y < -DR_RAIL ? -DR_RAIL : y;
  }
}
static void drive_set(rk_place *p) {
  drive_st *s = RK_ST_OF(drive_st, p);
  s->mode = (int)(p->v[V_MODE] + 0.5f); s->g_to = (float)rk_lin(rk_clamp(p->v[V_DRIVE], 0, 60)); cross_set(&s->x, p->v + V_CROSS, p->rate);
}
static void drive_start(rk_place *p) { drive_st *s = RK_ST_OF(drive_st, p); drive_set(p); s->g.now = s->g_to; }
static void drive_run(rk_place *p, float *l, float *r, int n) {
  drive_st *s = RK_ST_OF(drive_st, p);
  rk_ramp_to(&s->g, s->g_to, n);
  for (int i = 0; i < n; i++) {
    double g = rk_ramp_next(&s->g), in, band;
    in = l[i]; band = cross_band(&s->x, 0, in); l[i] = (float)cross_out(&s->x, 0, in, band, rough(s->mode, g * band));
    in = r[i]; band = cross_band(&s->x, 1, in); r[i] = (float)cross_out(&s->x, 1, in, band, rough(s->mode, g * band));
  }
}
const rk_fx rk_fx_drive = { "Drive", "VAudioShaperS", drive_ctl, V_N, drive_start, drive_set, drive_run, 0 };

/* ================================================================= BitCrusher ================================ */
/* The band is driven (manual: "an OTA-type distortion stage"), held and laid on the steps of Bits. It is held at
 * TWICE Freq (measured: at Freq 800 Hz a 262 Hz sine's mirror lines stand about 1600, 3200, 4800 Hz and none about
 * 800; at 2 kHz about 4, 8, 12 kHz), as though the hold counted Freq at the output's rate while running at twice it. */
enum { B_WET, B_DRIVE, B_FREQ, B_BITS, B_CROSS, B_N = B_CROSS + 5 };
static const rk_ctl bitcrusher_ctl[B_N] = { WET, { "Drive", RK_DB, RT_LIN, 0, 50, 0, NULL }, { "Freq", RK_HZ, RT_LOG, 1, 100000, 100000, NULL }, { "Bits", RK_NUM, RT_LIN, 1, 16, 16, NULL }, CROSS };
typedef struct { cross x; double g, inc, ph, step, held[2]; } crush_st;
RK_FITS(crush_st);
static void crush_set(rk_place *p) {
  crush_st *s = RK_ST_OF(crush_st, p); double bits = rk_clamp(p->v[B_BITS], 1, 16);
  s->g = rk_lin(rk_clamp(p->v[B_DRIVE], 0, 60)); s->inc = 2.0 * p->v[B_FREQ] / p->rate; if (s->inc > 1) s->inc = 1;
  s->step = bits >= 15.999 ? 0 : pow(2.0, -bits);         /* measured at 4 bits: 1/16 (to within 1.5 %) */
  cross_set(&s->x, p->v + B_CROSS, p->rate);
}
static void crush_start(rk_place *p) { crush_set(p); }
static void crush_run(rk_place *p, float *l, float *r, int n) {
  crush_st *s = RK_ST_OF(crush_st, p); float *io[2] = { l, r };
  for (int i = 0; i < n; i++) {
    int tick = 0;
    s->ph += s->inc; if (s->ph >= 1.0) { s->ph -= 1.0; tick = 1; }
    for (int c = 0; c < 2; c++) {
      double in = io[c][i], band = cross_band(&s->x, c, in);
      if (tick) {
        double u = s->g > 1.0001 ? tanh(s->g * band) : band;              /* LAW: the drive stage leaves a signal alone at 0 dB */
        s->held[c] = s->step > 0 ? s->step * floor(u / s->step + 0.5) : u;
      }
      io[c][i] = (float)cross_out(&s->x, c, in, band, s->held[c]);
    }
  }
}
const rk_fx rk_fx_bitcrusher = { "BitCrusher", "VBitCrusherS", bitcrusher_ctl, B_N, crush_start, crush_set, crush_run, 0 };

/* ================================================================= DirtyDAC ================================== */
/* An old converter (manual: Frequency is "the sample-rate frequency of the DAC model", AntiAlias pulls a low-pass
 * down, Bits sets its steps). Measured 22 Dec 2026 on its 18 takes: the sound is laid on the steps of Bits and comes
 * out through two Butterworth low-pass stages (Q 0.7071 each, one corner) at Frequency x (1.5 - AntiAlias): 15 kHz at
 * 10 kHz and 0 %, 10 kHz at 50 %, 5 kHz at 100 %, 7.5 kHz at 5 kHz and 0 % (fits within 0.003 over the whole band,
 * no delay). It does NOT hold the sound at Frequency: a sine shows no mirror line of its own, only faint ones (some 53
 * dB under it at 1.75 kHz) of its overtones above half the Frequency, at Frequency +- each, about as strong as the
 * overtone itself from 0.75 x Frequency up (as though a steep high-pass of the sound, near 0.78 x Frequency, were
 * swung by a wave at Frequency). Those are not made here: a trial of that form, wave placed four ways, gained little. */
enum { K_WET, K_FREQ, K_AA, K_BITS, K_N };
static const rk_ctl dirtydac_ctl[K_N] = { WET, { "Frequency", RK_HZ, RT_LOG, 1000, 10000, 10000, NULL }, PCT("AntiAlias", 0), { "Bits", RK_NUM, RT_LIN, 6, 16, 16, NULL } };
typedef struct { double step; rk_bq lp; rk_bqz z[2][2]; } dac_st;
RK_FITS(dac_st);
static void dac_set(rk_place *p) {
  dac_st *s = RK_ST_OF(dac_st, p); double hz = rk_clamp(p->v[K_FREQ], 1000, 10000), aa = rk_clamp(p->v[K_AA] / 100.0, 0, 1), bits = rk_clamp(p->v[K_BITS], 6, 16);
  s->step = bits >= 15.999 ? 0 : pow(2.0, -bits);
  rk_bq_set(&s->lp, BQ_LP, hz * (1.5 - aa), 0.70710678, 0, p->rate);
}
static void dac_start(rk_place *p) { dac_set(p); }
static void dac_run(rk_place *p, float *l, float *r, int n) {
  dac_st *s = RK_ST_OF(dac_st, p); float *io[2] = { l, r };
  for (int c = 0; c < 2; c++) for (int i = 0; i < n; i++) {
    double y = io[c][i];
    if (s->step > 0) y = s->step * floor(y / s->step + 0.5);
    y = rk_bq_run(&s->lp, &s->z[c][0], y); y = rk_bq_run(&s->lp, &s->z[c][1], y);
    io[c][i] = (float)y;
  }
}
const rk_fx rk_fx_dirtydac = { "DirtyDAC", "VDirtyDAC", dirtydac_ctl, K_N, dac_start, dac_set, dac_run, 0 };

/* ================================================================= Enhancer ================================== */
/* Overtones added above Frequency (manual). One take (a saw; 5 kHz, mode II, 8 dB) shows the top of the band lifted by
 * about the Amount and dips under it, as a high-passed copy added to the sound gives. First form: that copy, and on
 * it overtones of its own, their level kept by a follower whose speed is the Mode. LAW: all numbers. */
enum { E_WET, E_FREQ, E_MODE, E_AMOUNT, E_N };
static const rk_ctl enhancer_ctl[E_N] = { WET, { "Frequency", RK_HZ, RT_LOG, 1000, 10000, 5000, NULL }, { "Mode", RK_ENUM, RT_STEP, 0, 3, 1, "I\0II\0III\0IV\0" }, { "Amount", RK_DB, RT_LIN, -12, 24, 8, NULL } };
typedef struct { rk_svf f[2]; rk_env env[2]; double g; } enh_st;
RK_FITS(enh_st);
static void enh_set(rk_place *p) {
  enh_st *s = RK_ST_OF(enh_st, p); static const double down[4] = { 200, 100, 50, 20 }; int m = (int)(p->v[E_MODE] + 0.5f);
  if (m < 0) m = 0;
  if (m > 3) m = 3;
  for (int c = 0; c < 2; c++) { rk_svf_set(&s->f[c], p->v[E_FREQ], 0.70710678, p->rate); rk_env_set(&s->env[c], 1.0, down[m], p->rate); }
  s->g = rk_lin(p->v[E_AMOUNT]) - 1.0;
}
static void enh_start(rk_place *p) { enh_set(p); }
static void enh_run(rk_place *p, float *l, float *r, int n) {
  enh_st *s = RK_ST_OF(enh_st, p); float *io[2] = { l, r };
  for (int c = 0; c < 2; c++) for (int i = 0; i < n; i++) {
    double x = io[c][i], lp, bp, hp, e;
    rk_svf_run(&s->f[c], x, &lp, &bp, &hp);
    e = rk_env_run(&s->env[c], fabs(hp));
    { double k = fabs(hp) / (e + 1e-3); if (k > 1) k = 1;      /* the follower keeps the overtones at most half the band (an edge, an onset: no burst) */
      io[c][i] = (float)(x + s->g * (hp + 0.5 * hp * k)); }
  }
}
const rk_fx rk_fx_enhancer = { "Enhancer", "VEnhancer", enhancer_ctl, E_N, enh_start, enh_set, enh_run, 0 };

/* ================================================================= Filter Mod ================================ */
/* A two-pole filter of several kinds (manual: 12 dB an octave, state-variable, self-ringing at high Res), a drive
 * before and one behind, its pitch pushed by a follower of the input and by the input itself. */
enum { F_WET, F_DRIVE, F_MODE, F_PITCH, F_RES, F_OUT, F_IN, F_EXT, F_ATTACK, F_RELEASE, F_ENV, F_FM, F_N };
static const rk_ctl filtermod_ctl[F_N] = { WET, { "Drive", RK_DB, RT_LIN, -12, 24, 0, NULL }, { "Mode", RK_ENUM, RT_STEP, 0, 4, 0, "Low\0Band\0Peak\0Notch\0High\0" }, { "Pitch", RK_ST, RT_LIN, -48, 72, 12, NULL },
  { "Res", RK_NUM, RT_LIN, 0, 1, 0, NULL }, { "OutDrive", RK_DB, RT_LIN, 0, 24, 0, NULL }, ONOFF("In", 1), ONOFF("ExtSidechain", 0),
  { "Attack", RK_MS, RT_LOG, 1, 1000, 10, NULL }, { "Release", RK_MS, RT_LOG, 1, 2000, 100, NULL }, PCT("EnvDepth", 0), PCT("FMDepth", 0) };
typedef struct { rk_svf f[2]; rk_p1 dc[2]; rk_env env; double drive, out, pitch, k, envd, fm; int mode, on, still; } fmod_st;
RK_FITS(fmod_st);
#define FMOD_K0 2.039          /* measured: the damping at Res 0 */
static void fmod_set(rk_place *p) {
  fmod_st *s = RK_ST_OF(fmod_st, p); const float *v = p->v;
  s->drive = rk_lin(v[F_DRIVE]); s->out = rk_lin(rk_clamp(v[F_OUT], 0, 24)); s->pitch = v[F_PITCH]; s->mode = (int)(v[F_MODE] + 0.5f); s->on = v[F_IN] > 0.5f;
  s->k = FMOD_K0 * (1.0 - rk_clamp(v[F_RES], 0, 1)); if (s->k < 0.01) s->k = 0.01;     /* LAW: Res takes the damping down in a straight line */
  s->envd = 48.0 * rk_clamp(v[F_ENV] / 100.0, -1, 1);     /* LAW: semitones the follower pushes at full level */
  s->fm = 48.0 * rk_clamp(v[F_FM] / 100.0, -1, 1);        /* LAW: semitones the input pushes at full level */
  s->still = s->envd == 0 && s->fm == 0;
  rk_env_set(&s->env, v[F_ATTACK], v[F_RELEASE], p->rate);
  for (int c = 0; c < 2; c++) { rk_p1_set(&s->dc[c], 10.0, p->rate); rk_svf_set(&s->f[c], RK_C4 * 1.005 * rk_st(s->pitch), 1.0 / s->k, p->rate); }
}
static void fmod_start(rk_place *p) { fmod_set(p); }
static void fmod_run(rk_place *p, float *l, float *r, int n) {
  fmod_st *s = RK_ST_OF(fmod_st, p); float *io[2] = { l, r };
  if (!s->on) return;
  for (int i = 0; i < n; i++) {
    double e = rk_env_run(&s->env, 0.5 * (fabs(l[i]) + fabs(r[i])));       /* "a full-wave rectified envelope follower" (manual) */
    for (int c = 0; c < 2; c++) {
      double x = io[c][i], lp, bp, hp, y;
      if (!s->still) rk_svf_set(&s->f[c], RK_C4 * 1.005 * rk_st(s->pitch + s->envd * e + s->fm * x), 1.0 / s->k, p->rate);
      x = rk_p1_hp(&s->dc[c], x);
      if (s->drive != 1.0) x = tanh(s->drive * x);                          /* LAW: the drive's curve; at 0 dB the take shows none */
      rk_svf_run(&s->f[c], x, &lp, &bp, &hp);
      y = s->mode == 0 ? lp : s->mode == 1 ? s->k * bp : s->mode == 2 ? lp - hp : s->mode == 3 ? lp + hp : hp;
      if (s->out != 1.0) y = tanh(s->out * y);
      io[c][i] = (float)y;
    }
  }
}
const rk_fx rk_fx_filtermod = { "Filter Mod", "VFilterAutoS", filtermod_ctl, F_N, fmod_start, fmod_set, fmod_run, 0 };
