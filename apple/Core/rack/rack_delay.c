/* rack_delay.c - RACK's echoes: Delay, DirtyDelay and PatternDelay.
 * What is measured (one made-up preset each, 22 Dec 2026): Delay's two taps at Swing 100 % lie at T - 1 frame (left)
 * and T/2 + 32 frames (right) of the 88.2 kHz the original works at, single frames at 0.9994; PatternDelay's tap N
 * lies at N steps and, at Blend 50 %, is a band-pass. Everything else here is first form and says LAW.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "rack_int.h"

#define WET { "WetMix", RK_PCT, RT_LIN, 0, 100, 100, NULL }
#define ONOFF(n, d) { n, RK_ONOFF, RT_STEP, 0, 1, d, NULL }
#define PCT(n, d) { n, RK_PCT, RT_LIN, 0, 100, d, NULL }
#define LONGEST_S 8.0          /* two whole notes at 60 beats a minute; a slower tempo is held at this */
#define GLIDE_MS 60.0          /* LAW: a moved time slides there like tape (the "moved" takes say how the original does it) */

/* what comes back round is held under 1 softly, so that Feedback over 100 % swells and stays (LAW: where and how) */
static inline double hold(double x) { double a = fabs(x); return a <= 1.0 ? x : (x > 0 ? 1.0 : -1.0) * (1.0 + tanh(a - 1.0)); }
/* The echo's two cuts are the plainest one-pole forms, y += a (x - y) with a = 1 - exp(-2 pi hz / rate): measured on the
 * echo of a click, where the low cut at "1 Hz" leaves its slow tail (55 dB a second) and the high cut at "100 kHz"
 * leaves the frame at 0.9992 with nothing beside it. */
#ifndef DELAY_LOOP_ON
#define DELAY_LOOP_ON 1.0      /* measured: the rounds come round a frame later than the first echo (each +0.94 frames) */
#endif
#ifndef DELAY_FULL_OFF
#define DELAY_FULL_OFF 1.0     /* frames of 88.2 kHz the whole time falls short by (measured) */
#endif
/* Where the swung side sits at Swing 100 %, as a share of the whole time: measured at 120 BPM on 13 note lengths from
 * 1/64 to 1/2, to the frame. 0.5099 up to a quarter of a second, then down to a half by two thirds of a second.
 * LAW: that it goes by seconds and not by notes at other tempos; why it is so. */
static double swung_share(double sec) {
  static const double at[5] = { 0.25, 1.0 / 3, 0.375, 0.5, 2.0 / 3 }, share[5] = { 0.509932, 0.507279, 0.504218, 0.500726, 0.499966 };
  if (sec <= at[0]) return share[0];
  for (int i = 1; i < 5; i++) if (sec <= at[i]) return share[i - 1] + (share[i] - share[i - 1]) * (sec - at[i - 1]) / (at[i] - at[i - 1]);
  return 0.49999;
}

/* ================================================================= Delay ===================================== */
enum { D_WET, D_TIME, D_SYNC, D_FB, D_SWING, D_SUM, D_LOCUT, D_HICUT, D_WIDTH, D_N };
static const rk_ctl delay_ctl[D_N] = { WET,
  { "Time", RK_NOTE, RT_NOTES, 1.f / 64, 2, 0.25f, NULL }, { "Sync", RK_ENUM, RT_STEP, 0, 1, 0, "BPM\0Seconds\0" },
  { "Feedback", RK_PCT, RT_LIN, 0, 120, 0, NULL }, { "Swing", RK_PCT, RT_LIN, -100, 100, 100, NULL }, ONOFF("SumInput", 0),
  { "LowCut", RK_HZ, RT_LOG, 1, 20000, 1, NULL }, { "HighCut", RK_HZ, RT_LOG, 20, 100000, 100000, NULL }, { "Width", RK_PCT, RT_LIN, -100, 100, 100, NULL } };
typedef struct {
  rk_dl d[2]; double full, full_to, tap[2], tap_to[2], glide;   /* frames back: the whole time, and where each side is heard */
  rk_c1 hp[2], lp[2]; int sum; double fb, width;
} delay_st;
RK_FITS(delay_st);
static void delay_times(rk_place *p, delay_st *s, double notes, int in_seconds, double swing) {
  double t = rk_note_s(p, notes, in_seconds) * p->rate, k = p->rate / 88200.0, early, top = s->d[0].n - 4;
  double sw = rk_clamp(fabs(swing) / 100.0, 0, 1);
  if (t > top) t = top;
  s->full_to = t - DELAY_FULL_OFF * k > 2 ? t - DELAY_FULL_OFF * k : 2;
  /* the swung side comes forward to swung_share of the time at 100 % (LAW: in a straight line below; at 50 % that is
   * 3.5 frames from the measured place) */
  early = s->full_to - sw * (s->full_to - swung_share(t / p->rate) * t); if (early < 2) early = 2; if (early > top) early = top;
  if (s->full_to > top) s->full_to = top;
  s->tap_to[0] = swing < 0 ? early : s->full_to; s->tap_to[1] = swing > 0 ? early : s->full_to;
}
static void delay_set(rk_place *p) {
  delay_st *s = RK_ST_OF(delay_st, p); const float *v = p->v;
  delay_times(p, s, v[D_TIME], v[D_SYNC] > 0.5f, v[D_SWING]);
  s->fb = rk_clamp(v[D_FB] / 100.0, 0, 1.2); s->sum = v[D_SUM] > 0.5f; s->width = rk_clamp(v[D_WIDTH] / 100.0, -1, 1);
  for (int c = 0; c < 2; c++) { rk_c1_set(&s->hp[c], v[D_LOCUT], p->rate); rk_c1_set(&s->lp[c], v[D_HICUT], p->rate); }
  s->glide = 1.0 - exp(-1000.0 / (GLIDE_MS * p->rate));
}
static void delay_start(rk_place *p) {
  delay_st *s = RK_ST_OF(delay_st, p); size_t got;
  for (int c = 0; c < 2; c++) { s->d[c].b = rk_take(p, (size_t)(LONGEST_S * p->rate) + 8, 64, &got); s->d[c].n = (int)got; s->d[c].w = 0; }
  if (s->d[1].n < s->d[0].n) s->d[0].n = s->d[1].n;   /* both sides as long as the shorter (a spent pool gives less) */
  delay_set(p); s->full = s->full_to; s->tap[0] = s->tap_to[0]; s->tap[1] = s->tap_to[1];
}
/* a length on its way to where it should be; whole frames once it is there, so a still echo is the very frames */
static inline double slide(double now, double to, double k) { double d = to - now; return fabs(d) < 0.01 ? to : now + d * k; }
static inline double tap_at(const rk_dl *d, double back) { double w = floor(back); return w == back ? rk_dl_at(d, (int)w) : rk_dl_lin(d, back); }
static void delay_run(rk_place *p, float *l, float *r, int n) {
  delay_st *s = RK_ST_OF(delay_st, p); double k88 = p->rate / 88200.0;
  for (int i = 0; i < n; i++) {
    double in[2] = { l[i], r[i] }, out[2], m, sd;
    /* measured: both lines hear the LEFT input alone (a right-only click gives no echo at all), or the two sides'
     * mean with SumInput on (6 dB under a one-sided click) */
    in[0] = in[1] = s->sum ? 0.5 * (in[0] + in[1]) : in[0];
    s->full = slide(s->full, s->full_to, s->glide);
    for (int c = 0; c < 2; c++) {
      double back;
      s->tap[c] = slide(s->tap[c], s->tap_to[c], s->glide);
      /* LAW: the cuts sit where the line is written (so the first echo has them, as measured, and each round adds them again) */
      out[c] = tap_at(&s->d[c], s->tap[c]);
      back = tap_at(&s->d[c], s->full + DELAY_LOOP_ON * k88);
      rk_dl_put(&s->d[c], (float)(rk_c1_lp(&s->lp[c], rk_c1_hp(&s->hp[c], in[c] + hold(back * s->fb))) + RK_TINY));
    }
    m = 0.5 * (out[0] + out[1]); sd = 0.5 * (out[0] - out[1]) * s->width;
    l[i] = (float)(m + sd); r[i] = (float)(m - sd);
  }
}
const rk_fx rk_fx_delay = { "Delay", "VDelayStereo", delay_ctl, D_N, delay_start, delay_set, delay_run, 1 };

/* ================================================================= DirtyDelay ================================ */
/* An echo with a memory of fixed size, as early digital and bucket-brigade echoes had: BaseTime is the time that
 * memory holds at the full rate, and a longer Time is reached by clocking it slower, which costs treble and folds
 * what lies above half the clock back down. LAW: all of it but the two taps' times. */
enum { Y_WET, Y_TIME, Y_SYNC, Y_FB, Y_SWING, Y_SUM, Y_LOCUT, Y_HICUT, Y_WIDTH, Y_BASE, Y_BITS, Y_AA, Y_N };
static const rk_ctl dirtydelay_ctl[Y_N] = { WET,
  { "Time", RK_NOTE, RT_NOTES, 1.f / 64, 2, 0.25f, NULL }, { "Sync", RK_ENUM, RT_STEP, 0, 1, 0, "BPM\0Seconds\0" },
  { "Feedback", RK_PCT, RT_LIN, 0, 120, 0, NULL }, { "Swing", RK_PCT, RT_LIN, -100, 100, 100, NULL }, ONOFF("SumInput", 0),
  { "LowCut", RK_HZ, RT_LOG, 1, 20000, 1, NULL }, { "HighCut", RK_HZ, RT_LOG, 20, 100000, 20000, NULL }, { "Width", RK_PCT, RT_LIN, -100, 100, 100, NULL },
  { "BaseTime", RK_MS, RT_LOG, 10, 1000, 300, NULL }, { "Bits", RK_NUM, RT_LIN, 1, 16, 16, NULL }, PCT("AntiAlias", 50) };
typedef struct {
  delay_st d;                  /* the same two lines, clocked by `clock` */
  double clock, phase, held[2], step;
  rk_bq aa; rk_bqz zin[2], zout[2]; int aa_on;
} dirty_st;
RK_FITS(dirty_st);
static void dirty_set(rk_place *p) {
  dirty_st *s = RK_ST_OF(dirty_st, p); const float *v = p->v;
  double t = rk_note_s(p, v[Y_TIME], v[Y_SYNC] > 0.5f), base = rk_clamp(v[Y_BASE], 10, 1000) / 1000.0, clock = t > base ? base / t : 1.0;
  double bits = rk_clamp(v[Y_BITS], 1, 16), aa = rk_clamp(v[Y_AA] / 100.0, 0, 1), top;
  delay_st *d = &s->d; double keep_rate = p->rate;
  s->clock = clock;
  p->rate = keep_rate * clock;                           /* the lines count in clocked frames */
  delay_times(p, d, v[Y_TIME], v[Y_SYNC] > 0.5f, v[Y_SWING]);
  p->rate = keep_rate;
  d->fb = rk_clamp(v[Y_FB] / 100.0, 0, 1.2); d->sum = v[Y_SUM] > 0.5f; d->width = rk_clamp(v[Y_WIDTH] / 100.0, -1, 1);
  for (int c = 0; c < 2; c++) { rk_c1_set(&d->hp[c], v[Y_LOCUT], p->rate); rk_c1_set(&d->lp[c], v[Y_HICUT], p->rate); }
  d->glide = 1.0 - exp(-1000.0 / (GLIDE_MS * p->rate * clock));
  s->step = bits >= 15.99 ? 0 : pow(2.0, -bits);
  /* LAW: the filter before and after the memory sits at half the clock with AntiAlias at 100 % and two octaves over it at 0 */
  top = 0.5 * clock * p->rate * pow(4.0, 1.0 - aa);
  s->aa_on = top < 0.45 * p->rate;
  if (s->aa_on) rk_bq_set(&s->aa, BQ_LP, top, 0.70710678, 0, p->rate);
}
static void dirty_start(rk_place *p) {
  dirty_st *s = RK_ST_OF(dirty_st, p); delay_st *d = &s->d; size_t got;
  for (int c = 0; c < 2; c++) { d->d[c].b = rk_take(p, (size_t)(1.0 * p->rate) + 8, 64, &got); d->d[c].n = (int)got; d->d[c].w = 0; }
  if (d->d[1].n < d->d[0].n) d->d[0].n = d->d[1].n;
  dirty_set(p); d->full = d->full_to; d->tap[0] = d->tap_to[0]; d->tap[1] = d->tap_to[1];
}
static void dirty_run(rk_place *p, float *l, float *r, int n) {
  dirty_st *s = RK_ST_OF(dirty_st, p); delay_st *d = &s->d;
  for (int i = 0; i < n; i++) {
    double in[2] = { l[i], r[i] }, m, sd;
    if (d->sum) in[0] = in[1] = 0.5 * (in[0] + in[1]);
    for (int c = 0; c < 2; c++) {
      in[c] = rk_c1_lp(&d->lp[c], rk_c1_hp(&d->hp[c], in[c]));
      if (s->aa_on) in[c] = rk_bq_run(&s->aa, &s->zin[c], in[c]);
    }
    s->phase += s->clock;
    if (s->phase >= 1.0) {                              /* the clock ticks: one frame out of the memory, one in */
      s->phase -= 1.0;
      d->full = slide(d->full, d->full_to, d->glide);
      for (int c = 0; c < 2; c++) {
        double back, x;
        d->tap[c] = slide(d->tap[c], d->tap_to[c], d->glide);
        s->held[c] = tap_at(&d->d[c], d->tap[c]);
        back = tap_at(&d->d[c], d->full);
        x = in[c] + hold(back * d->fb);
        if (s->step > 0) x = s->step * floor(x / s->step + 0.5);
        rk_dl_put(&d->d[c], (float)(x + RK_TINY));
      }
    }
    for (int c = 0; c < 2; c++) in[c] = s->aa_on ? rk_bq_run(&s->aa, &s->zout[c], s->held[c]) : s->held[c];
    m = 0.5 * (in[0] + in[1]); sd = 0.5 * (in[0] - in[1]) * d->width;
    l[i] = (float)(m + sd); r[i] = (float)(m - sd);
  }
}
const rk_fx rk_fx_dirtydelay = { "DirtyDelay", "VDelayStereoDirty", dirtydelay_ctl, Y_N, dirty_start, dirty_set, dirty_run, 0 };

/* ================================================================= PatternDelay ============================== */
/* Two lines (manual): the pattern line has four taps, each on one of sixteen steps with its own level, place between
 * the sides and filter; the repeat line carries what the taps gave back into the pattern after Repeat-Steps steps. */
enum { P_WET, P_STEP, P_RIN, P_RSTEPS, P_REGEN, P_RMIX, P_RDRIVE, P_HPF, P_LPF, P_TAP0, P_N = P_TAP0 + 28 };
enum { T_IN, T_STEPS, T_LEVEL, T_PAN, T_CUTOFF, T_RES, T_BLEND, T_EACH };
#define TAP(n, st) ONOFF(n "-In", 0), { n "-Steps", RK_NUM, RT_STEP, 1, 16, st, NULL }, { n "-Level", RK_DB, RT_DBOO, -60, 6, 0, NULL }, PCT(n "-Pan", 50), \
  { n "-Cutoff", RK_ST, RT_LIN, -60, 60, 0, NULL }, PCT(n "-Res", 0), PCT(n "-Blend", 50)
static const rk_ctl pattern_ctl[P_N] = { WET,
  { "StepLength", RK_NOTE, RT_NOTES, 1.f / 96, 0.25f, 0.125f, NULL }, ONOFF("Repeat-In", 0), { "Repeat-Steps", RK_NUM, RT_STEP, 1, 16, 4, NULL },
  PCT("Repeat-Regen", 0), PCT("Repeat-Mix", 0), PCT("Repeat-Drive", 50), { "HPF-Freq", RK_HZ, RT_LOG, 20, 2000, 20, NULL }, { "LPF-Freq", RK_HZ, RT_LOG, 500, 15000, 15000, NULL },
  TAP("1", 1), TAP("2", 2), TAP("3", 3), TAP("4", 4) };
/* Measured on the tap takes (cross-spectra of a click's first echo against the click, fitted as poles: -55 to -81 dB):
 * each tap is Chamberlin's filter, times 0.5, exactly N steps late. Blend runs unfiltered (0 %), low-pass (25 %),
 * band-pass (50 %), high-pass (75 %) and the input less the band (100 %: a dip at Res 0, a peak turned over at high
 * Res), a straight line between neighbours. Damping q = 2.104 (1 - Res^0.808) (2.104, 0.903, 0.348 at Res 0, 50, 80;
 * held at 0.035, as Res 100 measured). The tuning: F from F^2 + F q c / 2 - 2 c = 0, c = 1 - cos w (so a lower q
 * stands higher: 1397 Hz at Res 0, 1434 at Res 100), times (1 + 0.1334 w), w = 2 pi 1416.06 Hz x Cutoff's ratio
 * over 88.2 kHz (every Cutoff from -45 to +30 st within 0.05 %). The taps hear the left input only (a left click
 * gives both sides as much as a click on both), and Pan shares a straight line: 2 (1 - Pan) left, 2 Pan right. */
#define TAP_ZERO_HZ 1416.06
#define TAP_GAIN 0.5
#define TAP_K0 2.10425
#define TAP_KMIN 0.035
#define TAP_RES_P 0.808
#define TAP_WARP 0.1334
#ifndef PAT_REGEN
#define PAT_REGEN 1.0   /* LAW */
#endif
#ifndef PAT_Q
#define PAT_Q 0.7
#endif
#ifndef PAT_RETAP
#define PAT_RETAP 0.5   /* LAW */
#endif
typedef struct {
  rk_dl pat[2], rep[2];
  struct { int on; double back, gl, gr, dry, lp, bp, hp; rk_csvf f[2]; } tap[4];
  int rep_on; double rep_back, regen, rmix, drive; rk_bq hp, lp; rk_bqz zh[2], zl[2];
} pattern_st;
RK_FITS(pattern_st);
static void pattern_set(rk_place *p) {
  pattern_st *s = RK_ST_OF(pattern_st, p); const float *v = p->v;
  double step = rk_note_s(p, v[P_STEP], 0) * p->rate, top = s->pat[0].n - 4;
  for (int t = 0; t < 4; t++) {
    const float *c = v + P_TAP0 + t * T_EACH; double b = rk_clamp(c[T_BLEND] / 100.0, 0, 1) * 4.0, pan = rk_clamp(c[T_PAN] / 100.0, 0, 1), g, k, w;
    s->tap[t].on = c[T_IN] > 0.5f;
    s->tap[t].back = rk_clamp(floor(c[T_STEPS] * step + 0.5), 2, top);
    g = TAP_GAIN * rk_lin(c[T_LEVEL]);
    /* measured: Pan shares a straight line between the sides, twice the level on one side at 0 or 100 % */
    s->tap[t].gl = g * 2.0 * (1.0 - pan); s->tap[t].gr = g * 2.0 * pan;
    /* Blend: unfiltered - low-pass - band-pass - high-pass - the input less the band, a straight line between neighbours */
    w = b - floor(b); s->tap[t].dry = s->tap[t].lp = s->tap[t].bp = s->tap[t].hp = 0;
    if (b < 1) { s->tap[t].dry = 1 - w; s->tap[t].lp = w; } else if (b < 2) { s->tap[t].lp = 1 - w; s->tap[t].bp = w; }
    else if (b < 3) { s->tap[t].bp = 1 - w; s->tap[t].hp = w; } else if (b < 4) { s->tap[t].hp = 1 - w; s->tap[t].dry = w; s->tap[t].bp = -w; }
    else { s->tap[t].dry = 1; s->tap[t].bp = -1; }
    k = TAP_K0 * (1.0 - pow(rk_clamp(c[T_RES] / 100.0, 0, 1), TAP_RES_P)); if (k < TAP_KMIN) k = TAP_KMIN;
    {
      double wt = 2 * RK_PI * rk_clamp(TAP_ZERO_HZ * rk_st(c[T_CUTOFF]) / p->rate, 1e-6, 0.24), cc = 1 - cos(wt), qc = 0.5 * k * cc;
      double f = 0.5 * (-qc + sqrt(qc * qc + 8 * cc)) * (1 + TAP_WARP * wt);
      f = f > 1.9 ? 1.9 : f;
      for (int ch = 0; ch < 2; ch++) rk_csvf_set(&s->tap[t].f[ch], p->rate * asin(0.5 * f) / RK_PI, k, p->rate);
    }
  }
  s->rep_on = v[P_RIN] > 0.5f;
  s->rep_back = rk_clamp(floor(v[P_RSTEPS] * step + 0.5), 2, s->rep[0].n - 4);
  s->regen = PAT_REGEN * rk_clamp(v[P_REGEN] / 100.0, 0, 1); s->rmix = rk_clamp(v[P_RMIX] / 100.0, 0, 1);
  s->drive = pow(4.0, (rk_clamp(v[P_RDRIVE], 0, 100) - 50.0) / 50.0);   /* LAW: 50 % (every preset counted) leaves the loop as it is */
  /* measured (the first repeat against the first echo, fitted as poles: -63 dB): RBJ high- and low-passes, Q 0.7 */
  rk_bq_set(&s->hp, BQ_HP, rk_clamp(v[P_HPF], 10, 0.24 * p->rate), PAT_Q, 0, p->rate);
  rk_bq_set(&s->lp, BQ_LP, rk_clamp(v[P_LPF], 10, 0.24 * p->rate), PAT_Q, 0, p->rate);
}
static void pattern_start(rk_place *p) {
  pattern_st *s = RK_ST_OF(pattern_st, p); size_t got;
  for (int c = 0; c < 2; c++) {
    s->pat[c].b = rk_take(p, (size_t)(LONGEST_S * p->rate) + 8, 64, &got); s->pat[c].n = (int)got; s->pat[c].w = 0;
    s->rep[c].b = rk_take(p, (size_t)(LONGEST_S * p->rate) + 8, 64, &got); s->rep[c].n = (int)got; s->rep[c].w = 0;
  }
  if (s->pat[1].n < s->pat[0].n) s->pat[0].n = s->pat[1].n;
  if (s->rep[1].n < s->rep[0].n) s->rep[0].n = s->rep[1].n;
  pattern_set(p);
}
static void pattern_run(rk_place *p, float *l, float *r, int n) {
  pattern_st *s = RK_ST_OF(pattern_st, p);
  for (int i = 0; i < n; i++) {
    double in[2] = { l[i], l[i] }, out[2] = { 0, 0 }, rep[2] = { 0, 0 };   /* measured: the taps hear the left input only */
    for (int t = 0; t < 4; t++) if (s->tap[t].on) {
      for (int c = 0; c < 2; c++) {
        double x = rk_dl_at(&s->pat[c], (int)s->tap[t].back), lp, bp, hp;
        rk_csvf_run(&s->tap[t].f[c], x, &lp, &bp, &hp);
        out[c] += (c ? s->tap[t].gr : s->tap[t].gl) * (s->tap[t].dry * x + s->tap[t].lp * lp + s->tap[t].bp * bp + s->tap[t].hp * hp);
      }
    }
    if (s->rep_on) for (int c = 0; c < 2; c++) {
      /* measured (click trains): the repeat line hears the output, Repeat-Steps late, times Regen; Repeat-Mix sends
       * that much of it back into the pattern line (to be tapped again) and leaves the rest in the output */
      double back = rk_dl_at(&s->rep[c], (int)s->rep_back + 1);   /* measured: a frame later than the steps */
      back = rk_bq_run(&s->lp, &s->zl[c], rk_bq_run(&s->hp, &s->zh[c], back));
      back = tanh(back * s->drive) / s->drive;
      rep[c] = s->regen * back;
      out[c] += (1.0 - s->rmix) * rep[c];
      rk_dl_put(&s->rep[c], (float)(out[c] + RK_TINY));
      rep[c] *= PAT_RETAP * s->rmix;
    }
    for (int c = 0; c < 2; c++) rk_dl_put(&s->pat[c], (float)(in[c] + rep[c]));
    l[i] = (float)out[0]; r[i] = (float)out[1];
  }
}
const rk_fx rk_fx_patterndelay = { "PatternDelay", "VPatternDelay", pattern_ctl, P_N, pattern_start, pattern_set, pattern_run, 0 };
