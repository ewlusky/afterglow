/* rack_delay.c - RACK's echoes: Delay, DirtyDelay and PatternDelay.
 * Delay and DirtyDelay are as the lab's code reader read them (rack-q9, rack-q6). PatternDelay is measured (one
 * made-up preset each, 22 Dec 2026): tap N lies at N steps and, at Blend 50 %, is a band-pass. What is neither says
 * LAW.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "rack_int.h"

#define WET { "WetMix", RK_PCT, RT_LIN, 0, 100, 100, NULL }
#define ONOFF(n, d) { n, RK_ONOFF, RT_STEP, 0, 1, d, NULL }
#define PCT(n, d) { n, RK_PCT, RT_LIN, 0, 100, d, NULL }
#define LONGEST_S 8.0          /* two whole notes at 60 beats a minute; a slower tempo is held at this */

/* the chooser of plain, dotted and triplet notes (rack-q9, statement 1): v = log2 of a length in quarters; the nearest
 * length, through the original's cubic 2^x (so dotted and triplet notes come out a little short) */
static double chosen(double v) { double n = floor(0.5 - v), m = floor(3 * (-v - n) + 0.5); return rk_pow2(-n - 0.41503751 * m); }

/* ================================================================= Delay ===================================== */
/* As the lab's code reader read it (rack-q9, statements 1 to 5; -59 dB at the median of 53 takes in its model, -82.5
 * below 18 kHz, the dry takes having nothing above 22 kHz):
 *   Time's place is straight in the log of its length, from 1/64 to 2 notes; with Sync on BPM the chooser takes the
 *   nearest plain, dotted or triplet note, and the delay in frames is d = down(down(length x a quarter's seconds) x
 *   rate), not made whole. It starts at 5 frames when the effect is made and slides to each new time as DirtyDelay's
 *   does (1 - old / new a frame, in 32 bits rounding down), held to at least 2.
 *   The swing goes to 1 + Swing / 2 on the left and 1 - Swing / 2 on the right (each held to 0.5..1) from 1, gliding
 *   as DirtyDelay's (a one-pole at 2 Hz in 32 bits, a last bit lost every second block) only in "moving" blocks: a
 *   block is moving while the time slides or a side is more than 0.01 from its goal. Once a block is still, the swing
 *   stays where it froze, for good, until the time or the swing changes: a short note's right side freezes at 0.5099,
 *   the measured place, and the left just under 1, which is the frame or two early the long notes showed.
 *   Moving, the line is read between frames with Lagrange's cubic: the way round at d before the frame is written, the
 *   two heard taps at down(d x s) after it. Still, whole frames: d and d x s rounded to the nearest.
 *   The way round: y = knee(read) x Feedback + x; a one-pole high cut, then a one-pole low cut whose step is taken in
 *   32 bits, and what is left times (1 - its step) goes into the line, so the first echo has been through them once.
 *   Feedback runs to 150 %, held by the knee alone. Both heard taps read the line of the left input (or of (L + R) / 2
 *   with SumInput); Width mixes them: left = g A + (1 - g) B, right the other way round, g = (1 + Width) / 2. */
enum { D_WET, D_TIME, D_SYNC, D_FB, D_SWING, D_SUM, D_LOCUT, D_HICUT, D_WIDTH, D_N };
static const rk_ctl delay_ctl[D_N] = { WET,
  { "Time", RK_NOTE, RT_LOG, 1.f / 64, 2, 0.25f, NULL }, { "Sync", RK_ENUM, RT_STEP, 0, 1, 0, "BPM\0Seconds\0" },
  { "Feedback", RK_PCT, RT_LIN, 0, 150, 0, NULL }, { "Swing", RK_PCT, RT_LIN, -100, 100, 100, NULL }, ONOFF("SumInput", 0),
  { "LowCut", RK_HZ, RT_LOG, 1, 20000, 1, NULL }, { "HighCut", RK_HZ, RT_LOG, 20, 100000, 100000, NULL }, { "Width", RK_PCT, RT_LIN, -100, 100, 100, NULL } };
#ifndef DELAY_UNIT
#define DELAY_UNIT 0.98387     /* the original's inner unit (rack-q1, statement 8) */
#endif
typedef struct {
  rk_dl d; double fb, width, k1, k2, z1, z2;
  float dly, dly_to, slide, sw[2], goal[2], swk;
  long at, next, blocks; int block, sum, moving;
} delay_st;
RK_FITS(delay_st);
static void delay_set(rk_place *p) {
  delay_st *s = RK_ST_OF(delay_st, p); const float *v = p->v;
  double lv = log2(4.0 * (v[D_TIME] > 0 ? v[D_TIME] : 0.25)), sw = rk_clamp(v[D_SWING] / 100.0, -1, 1), to, top = s->d.n - 8;
  if (v[D_SYNC] > 0.5f) to = rk_down32((double)rk_down32(rk_pow2(lv - 1)) * p->rate);
  else to = rk_down32((double)rk_down32(chosen(lv) * 60.0 / (p->bpm > 0 ? p->bpm : 120)) * p->rate);
  if (to > top) to = top;
  if (to < 2) to = 2;
  if ((float)to != s->dly_to) { s->dly_to = (float)to; s->slide = (float)(1.0 - s->dly / to); if (s->slide == 0) s->dly = s->dly_to; }
  s->goal[0] = (float)rk_clamp(1 + sw / 2, 0.5, 1); s->goal[1] = (float)rk_clamp(1 - sw / 2, 0.5, 1);
  s->swk = (float)(1.0 - exp(-4.0 * RK_PI / p->rate));
  s->fb = rk_clamp(v[D_FB] / 100.0, 0, 1.5); s->sum = v[D_SUM] > 0.5f; s->width = rk_clamp(v[D_WIDTH] / 100.0, -1, 1);
  s->k1 = 1.0 - exp(-2.0 * RK_PI * rk_clamp(v[D_HICUT], 1, 100000) / p->rate); if (s->k1 > 1) s->k1 = 1;
  s->k2 = 1.0 - (double)rk_down32(exp(-2.0 * RK_PI * rk_clamp(v[D_LOCUT], 0, 20000) / p->rate));
}
static void delay_start(rk_place *p) {
  delay_st *s = RK_ST_OF(delay_st, p); size_t got;
  s->d.b = rk_take(p, (size_t)(LONGEST_S * p->rate) + 16, 64, &got); s->d.n = (int)got; s->d.w = 0;
  s->z1 = s->z2 = 0; s->sw[0] = s->sw[1] = 1; s->dly = 5; s->dly_to = -1; s->slide = 0;
  s->at = s->next = 0; s->blocks = 0; s->moving = 1; s->block = (int)lround(64.0 * p->rate / 88200.0); if (s->block < 1) s->block = 1;
  delay_set(p);
}
static void delay_run(rk_place *p, float *l, float *r, int n) {
  delay_st *s = RK_ST_OF(delay_st, p);
  for (int i = 0; i < n; i++) {
    double x, rd, y, h, A, B, g = 0.5 + 0.5 * s->width;
    if (s->at == s->next) {                             /* a new block: moving or still? */
      s->next = rk_block_end(p, s->at, i, s->block);
      s->moving = s->slide != 0 || fabsf(s->sw[0] - s->goal[0]) > 0.01f || fabsf(s->sw[1] - s->goal[1]) > 0.01f;
      if (s->moving && !(s->blocks & 1)) for (int k = 0; k < 2; k++) s->sw[k] = nextafterf(s->sw[k], -INFINITY);
      s->blocks++;
    }
    s->at++;
    if (s->slide != 0) {                                /* the slide, ending exactly on the new time */
      if (fabsf(s->dly_to - s->dly) <= fabsf(s->slide)) { s->dly = s->dly_to; s->slide = 0; } else s->dly = rk_down32((double)s->dly + s->slide);
      if (s->dly < 2) s->dly = 2;
    }
    x = DELAY_UNIT * (s->sum ? 0.5 * (l[i] + r[i]) : l[i]);
    if (s->moving) {
      for (int k = 0; k < 2; k++) s->sw[k] = rk_down32((double)s->sw[k] + rk_down32((double)s->swk * ((double)s->goal[k] - s->sw[k])));
      rd = rk_dl_lag(&s->d, s->dly);
    } else rd = rk_dl_at(&s->d, (int)floor((double)s->dly + 0.5));
    y = rk_knee(rd) * s->fb + x;
    s->z1 += s->k1 * (y - s->z1); h = s->z1 - s->z2; s->z2 += s->k2 * h;
    rk_dl_put(&s->d, (float)(h * (1.0 - s->k2) + RK_TINY));
    if (s->moving) { A = rk_dl_lag(&s->d, (double)rk_down32((double)s->dly * s->sw[0]) + 1.0); B = rk_dl_lag(&s->d, (double)rk_down32((double)s->dly * s->sw[1]) + 1.0); }
    else { A = rk_dl_at(&s->d, (int)floor((double)s->dly * s->sw[0] + 0.5) + 1); B = rk_dl_at(&s->d, (int)floor((double)s->dly * s->sw[1] + 0.5) + 1); }
    l[i] = (float)((g * A + (1 - g) * B) / DELAY_UNIT); r[i] = (float)(((1 - g) * A + g * B) / DELAY_UNIT);
  }
}
const rk_fx rk_fx_delay = { "Delay", "VDelayStereo", delay_ctl, D_N, delay_start, delay_set, delay_run, 1 };

/* ================================================================= DirtyDelay ================================ */
/* An echo as a chip with a fixed memory would make it. As the code reader read it (rack-q6, statements 4 to 6; all 11
 * takes at -60 dB or better in its model):
 *   Time is the delay; BaseTime sets a clock F = 8000 BaseTime / Time Hz (at most 20 kHz), so Time = BaseTime runs at
 *   8 kHz and a longer Time slower and darker. With Sync BPM, BaseTime becomes the nearest plain, dotted or triplet
 *   note (z = log2(beat / BaseTime), n = floor(z + 0.5), m = floor(3 (z - n) + 0.5): beat x pow2(-n - 0.41503751 m)).
 *   The line itself is an ordinary one at the effect's rate, up to 8 s, read with Lagrange's cubic; F reaches only the
 *   dirt. The delay starts at 5 frames when the effect is made and slides to each new Time in a straight line,
 *   1 - old / new of a frame each frame in 32 bits rounding down, ending exactly on it.
 *   Each side: tap A is read at the whole delay before the frame is written, through knee and dirt A; v = Feedback x
 *   that + x, through a one-pole low pass at HighCut and a one-pole low cut at LowCut, is written. Tap B is read at the
 *   delay times the side's swing after writing, through dirt B: the wet sound. The swing goes to 1 + Swing / 2 (left)
 *   and 1 - Swing / 2 (right), each held to 0.5..1, through a one-pole at 2 Hz from 1, in 32-bit numbers rounding down;
 *   at the start of blocks 0, 2, 4 ... it also drops to the next smaller 32-bit number, for good (rack-q7: the original
 *   takes 1e-18 away in one block and gives it back in the next, and rounding down keeps the first and not the
 *   second). So both echoes creep earlier, about 2 frames a second on the left and 1 on the right, and stop 18.4 and
 *   9.2 frames early after about 10 s: an echo you can hear drift, as in the original. Wet left = (0.5 + Width / 2) B left + (0.5 - Width / 2)
 *   B right, and the other way round. No clip but the knee in front of dirt A.
 *   The dirt is DirtyDAC's (rack-q1, 12 and 13) in another order: a follower e of |left| + |right| (2^-5.4 s up, 2^-4.2
 *   s down, to 1 %); v (1 - 1/N) + (0.65 (q - q^3) + 4 e r) / N, q = v N less its nearest whole number, folded at a
 *   quarter, times 2.32, r a draw of 0..1 (four a frame: A left, A right, B left, B right); two RBJ low-passes at
 *   F (1.3 - AntiAlias), Q 0.707: low; three RBJ high-passes at 0.85 F on it: high; out = low + 4 T high. T is one
 *   triangle for all four, corners rounded over 0.0004, that starts over at every block: its place back to 0 (the
 *   bottom, -1), its step back to 0.0001 a frame, climbing in a straight line so that it would reach F at frame 64.
 * Not cut at notes (the reader: barely heard). Read only (no take has them): SumInput (we take (L + R) / 2 into both
 * lines, LAW), the slide, Width, WetMix and Swing
 * off their base values, Feedback over 80 %. */
enum { Y_WET, Y_TIME, Y_SYNC, Y_FB, Y_SWING, Y_SUM, Y_LOCUT, Y_HICUT, Y_WIDTH, Y_BASE, Y_BITS, Y_AA, Y_N };
static const rk_ctl dirtydelay_ctl[Y_N] = { WET,
  { "Time", RK_NOTE, RT_NOTES, 1.f / 64, 2, 0.25f, NULL }, { "Sync", RK_ENUM, RT_STEP, 0, 1, 0, "BPM\0Seconds\0" },
  { "Feedback", RK_PCT, RT_LIN, 0, 120, 0, NULL }, { "Swing", RK_PCT, RT_LIN, -100, 100, 100, NULL }, ONOFF("SumInput", 0),
  { "LowCut", RK_HZ, RT_LOG, 1, 20000, 1, NULL }, { "HighCut", RK_HZ, RT_LOG, 20, 100000, 20000, NULL }, { "Width", RK_PCT, RT_LIN, -100, 100, 100, NULL },
  { "BaseTime", RK_MS, RT_LOG, 10, 1000, 300, NULL }, { "Bits", RK_NUM, RT_LIN, 1, 16, 16, NULL }, PCT("AntiAlias", 50) };
#ifndef DD_UNIT
#define DD_UNIT 0.98387
#endif
#ifndef DD_T_BEFORE
#define DD_T_BEFORE 1    /* the triangle's place heard is the one before its step */
#endif
typedef struct { rk_bqz lz[2][2], hz[2][3]; double e; } dd_dirt;
typedef struct {
  rk_dl d[2]; rk_bq lp, hp; dd_dirt A, B;
  double fb, width, hk, lk, hs[2], ls[2], kup, kdown, N, tf;
  float dly, dly_to, slide, sw[2], goal[2], swk, tp, tstep; int tk, sum;
  long at, next, blocks; int block; uint32_t x;
} dd_st;
RK_FITS(dd_st);
static void dd_set(rk_place *p) {
  dd_st *s = RK_ST_OF(dd_st, p); const float *v = p->v; int secs = v[Y_SYNC] > 0.5f;
  double t = rk_note_s(p, v[Y_TIME], secs), base = rk_clamp(v[Y_BASE], 10, 1000) / 1000.0, F, aa = rk_clamp(v[Y_AA] / 100.0, 0, 1), sw = rk_clamp(v[Y_SWING] / 100.0, -1, 1), to;
  if (!secs && p->bpm > 0) {                            /* BaseTime as the nearest plain, dotted or triplet note */
    double beat = 60.0 / p->bpm, z = log2(beat / base), n = floor(z + 0.5), m = floor(3 * (z - n) + 0.5);
    base = beat * rk_pow2(-n - 0.41503751 * m);
  }
  F = t > 0 ? 8000.0 * base / t : 20000; if (F > 20000) F = 20000;
  { double lo = rk_clamp(F * (1.3 - aa), 0.001 * p->rate, 0.45 * p->rate), hi = rk_clamp(0.85 * F, 0.001 * p->rate, 0.45 * p->rate);   /* the original's cookbook holds */
    rk_bq_set(&s->lp, BQ_LP, lo, 0.707, 0, p->rate); rk_bq_set(&s->hp, BQ_HP, hi, 0.707, 0, p->rate); }
  s->tf = F / p->rate;
  s->fb = rk_clamp(v[Y_FB] / 100.0, 0, 1.2); s->width = rk_clamp(v[Y_WIDTH] / 100.0, -1, 1); s->sum = v[Y_SUM] > 0.5f;
  s->hk = 1.0 - exp(-2.0 * RK_PI * rk_clamp(v[Y_HICUT], 1, 100000) / p->rate); if (s->hk > 1) s->hk = 1;
  s->lk = 1.0 - exp(-2.0 * RK_PI * rk_clamp(v[Y_LOCUT], 0, 20000) / p->rate);
  s->N = pow(2.0, rk_clamp(v[Y_BITS], 1, 16));
  s->kup = pow(0.01, 1.0 / (p->rate * pow(2.0, -5.4))); s->kdown = pow(0.01, 1.0 / (p->rate * pow(2.0, -4.2)));
  s->goal[0] = (float)rk_clamp(1 + sw / 2, 0.5, 1); s->goal[1] = (float)rk_clamp(1 - sw / 2, 0.5, 1);
  s->swk = (float)(1.0 - exp(-4.0 * RK_PI / p->rate));
  to = t * p->rate; if (to > s->d[0].n - 8) to = s->d[0].n - 8; if (to < 1) to = 1;
  if ((float)to != s->dly_to) { s->dly_to = (float)to; s->slide = (float)(1.0 - s->dly / to); }
}
static void dd_start(rk_place *p) {
  dd_st *s = RK_ST_OF(dd_st, p); size_t got;
  for (int c = 0; c < 2; c++) { s->d[c].b = rk_take(p, (size_t)(LONGEST_S * p->rate) + 16, 64, &got); s->d[c].n = (int)got; s->d[c].w = 0; }
  if (s->d[1].n < s->d[0].n) s->d[0].n = s->d[1].n; else s->d[1].n = s->d[0].n;
  memset(&s->A, 0, sizeof s->A); memset(&s->B, 0, sizeof s->B);
  s->hs[0] = s->hs[1] = s->ls[0] = s->ls[1] = 0; s->sw[0] = s->sw[1] = 1;
  s->dly = 5; s->dly_to = -1; s->tp = 0; s->tstep = 0.0001f; s->tk = 0;
  s->at = s->next = 0; s->blocks = 0; s->block = (int)lround(64.0 * p->rate / 88200.0); if (s->block < 1) s->block = 1;
  s->x = RK_DRAW_SEED; dd_set(p);
}
/* one dirt on both sides: the follower, the steps' wave and hiss, the low part, and the high part ringed by T */
static void dd_dirty(dd_st *s, dd_dirt *d, double *v, double T) {
  double z = fabs(v[0]) + fabs(v[1]);
  d->e = z + (d->e - z) * (z > d->e ? s->kup : s->kdown);
  for (int c = 0; c < 2; c++) {
    double q = v[c] * s->N, w, low, high, r = 0.5 * (rk_draw(&s->x) + 1.0);
    q -= nearbyint(q);
    if (q > 0.25) q = 0.5 - q; else if (q < -0.25) q = -0.5 - q;
    q *= 2.32; w = v[c] * (1.0 - 1.0 / s->N) + (0.65 * (q - q * q * q) + 4.0 * d->e * r) / s->N;
    low = rk_bq_run(&s->lp, &d->lz[c][1], rk_bq_run(&s->lp, &d->lz[c][0], w));
    high = low; for (int k = 0; k < 3; k++) high = rk_bq_run(&s->hp, &d->hz[c][k], high);
    v[c] = low + 4.0 * T * high;
  }
}
static void dd_run(rk_place *p, float *l, float *r, int n) {
  dd_st *s = RK_ST_OF(dd_st, p); float *io[2] = { l, r };
  for (int i = 0; i < n; i++) {
    double x[2], a[2], b[2], T, c, hi, lo, ph; const double h = 0.0004;
    if (s->at == s->next) {                             /* a new block: the triangle starts over, and every second one
                                                           the swing drops by a last bit */
      s->next = rk_block_end(p, s->at, i, s->block);
      if (!(s->blocks & 1)) for (int k = 0; k < 2; k++) s->sw[k] = nextafterf(s->sw[k], -INFINITY);
      s->blocks++; s->tp = 0; s->tstep = 0.0001f; s->tk = 0;
    }
    s->at++;
    s->tstep = rk_down32(0.0001 + (s->tf - 0.0001) * s->tk / 64.0); s->tk++;
    ph = s->tp; s->tp = rk_down32((double)s->tp + s->tstep); if (s->tp >= 1.0f) s->tp = rk_down32((double)s->tp - 1.0);
    if (!DD_T_BEFORE) ph = s->tp;
    c = 4.0 * (ph < 1.0 - ph ? ph : 1.0 - ph) - 1.0;
    hi = c - 1 + h > 0 ? c - 1 + h : 0; lo = -c - 1 + h > 0 ? -c - 1 + h : 0; T = c - hi * hi / h + lo * lo / h;
    if (s->slide != 0) {                                /* the slide, ending exactly on the new time */
      if (fabsf(s->dly_to - s->dly) <= fabsf(s->slide)) { s->dly = s->dly_to; s->slide = 0; } else s->dly = rk_down32((double)s->dly + s->slide);
    }
    for (int k = 0; k < 2; k++) {
      x[k] = DD_UNIT * io[k][i];
      s->sw[k] = rk_down32((double)s->sw[k] + rk_down32((double)s->swk * ((double)s->goal[k] - s->sw[k])));
      a[k] = rk_knee(rk_dl_lag(&s->d[k], s->dly));
    }
    if (s->sum) x[0] = x[1] = 0.5 * (x[0] + x[1]);
    dd_dirty(s, &s->A, a, T);
    for (int k = 0; k < 2; k++) {
      double v = s->fb * a[k] + x[k];
      s->hs[k] += s->hk * (v - s->hs[k]); v = s->hs[k];
      s->ls[k] += s->lk * (v - s->ls[k]); v -= s->ls[k];
      rk_dl_put(&s->d[k], (float)(v + RK_TINY));
      b[k] = rk_dl_lag(&s->d[k], (double)rk_down32((double)s->dly * s->sw[k]) + 1.0);
    }
    dd_dirty(s, &s->B, b, T);
    for (int k = 0; k < 2; k++) io[k][i] = (float)(((0.5 + 0.5 * s->width) * b[k] + (0.5 - 0.5 * s->width) * b[1 - k]) / DD_UNIT);
  }
}
const rk_fx rk_fx_dirtydelay = { "DirtyDelay", "VDelayStereoDirty", dirtydelay_ctl, Y_N, dd_start, dd_set, dd_run, 1 };

/* ================================================================= PatternDelay ============================== */
/* Two lines (manual): the pattern line has four taps, each on one of sixteen steps with its own level, place between
 * the sides and filter; the repeat line carries what the taps gave back into the pattern after Repeat-Steps steps. */
enum { P_WET, P_STEP, P_RIN, P_RSTEPS, P_REGEN, P_RMIX, P_RDRIVE, P_HPF, P_LPF, P_TAP0, P_N = P_TAP0 + 28 };
enum { T_IN, T_STEPS, T_LEVEL, T_PAN, T_CUTOFF, T_RES, T_BLEND, T_EACH };
#define TAP(n, st) ONOFF(n "-In", 0), { n "-Steps", RK_NUM, RT_STEP, 1, 16, st, NULL }, { n "-Level", RK_DB, RT_AMP, RK_OFF_DB, 0, 0, NULL }, PCT(n "-Pan", 50), \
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
