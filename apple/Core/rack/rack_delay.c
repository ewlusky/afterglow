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
static double chosen(double v) { double n, m; v = nearbyint(v * 1e4) / 1e4; n = floor(0.5 - v); m = floor(3 * (-v - n) + 0.5);   /* a tie as exact numbers have it (a knob between two notes) */ return rk_pow2(-n - 0.41503751 * m); }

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
 *   The low cut runs the whole way, 1 Hz to 100 kHz (the cubic power of two of its place on the log), held nowhere:
 *   at 100 kHz the echo is 62 dB down (rack-q12, statement 8).
 *   Feedback runs to 150 %, held by the knee alone. Both heard taps read the line of the left input (or of (L + R) / 2
 *   with SumInput); Width mixes them: left = g A + (1 - g) B, right the other way round, g = (1 + Width) / 2. */
enum { D_WET, D_TIME, D_SYNC, D_FB, D_SWING, D_SUM, D_LOCUT, D_HICUT, D_WIDTH, D_N };
static const rk_ctl delay_ctl[D_N] = { WET,
  { "Time", RK_NOTE, RT_LOG, 1.f / 64, 2, 0.25f, NULL }, { "Sync", RK_ENUM, RT_STEP, 0, 1, 0, "BPM\0Seconds\0" },
  { "Feedback", RK_PCT, RT_LIN, 0, 150, 0, NULL }, { "Swing", RK_PCT, RT_LIN, -100, 100, 100, NULL }, ONOFF("SumInput", 0),
  { "LowCut", RK_HZ, RT_LOG, 1, 100000, 1, NULL }, { "HighCut", RK_HZ, RT_LOG, 1, 100000, 100000, NULL }, { "Width", RK_PCT, RT_LIN, -100, 100, 100, NULL } };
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
  s->k2 = 1.0 - (double)rk_down32(exp(-2.0 * RK_PI * rk_pow2(rk_clamp(p->at[D_LOCUT], 0, 1) * log2(100000.0)) / p->rate));   /* rack-q12, statement 8 */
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
  { "Feedback", RK_PCT, RT_LIN, 0, 150, 0, NULL }, { "Swing", RK_PCT, RT_LIN, -100, 100, 100, NULL }, ONOFF("SumInput", 0),
  { "LowCut", RK_HZ, RT_LOG, 1, 100000, 1, NULL }, { "HighCut", RK_HZ, RT_LOG, 1, 100000, 20000, NULL }, { "Width", RK_PCT, RT_LIN, -100, 100, 100, NULL },
  { "BaseTime", RK_MS, RT_LOG, 10, 1000, 300, NULL }, { "Bits", RK_NUM, RT_LIN, 2, 16, 16, NULL }, PCT("AntiAlias", 50) };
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
  { n "-Cutoff", RK_ST, RT_LIN, -72, 72, 0, NULL }, PCT(n "-Res", 0), PCT(n "-Blend", 50)
static const rk_ctl pattern_ctl[P_N] = { WET,
  { "StepLength", RK_NOTE, RT_NOTES, 1.f / 96, 0.25f, 0.125f, NULL }, ONOFF("Repeat-In", 0), { "Repeat-Steps", RK_NUM, RT_STEP, 1, 16, 4, NULL },
  PCT("Repeat-Regen", 0), PCT("Repeat-Mix", 0), PCT("Repeat-Drive", 50), { "HPF-Freq", RK_HZ, RT_LOG, 20, 800, 20, NULL }, { "LPF-Freq", RK_HZ, RT_LOG, 1200, 15000, 15000, NULL },
  TAP("1", 1), TAP("2", 2), TAP("3", 3), TAP("4", 4) };
/* As the code reader wrote it down (rack-q10, statements 8 to 10). Two lines a side: the pattern line, which four taps
 * read, and the repeat line, which brings back what went in Repeat-Steps steps later. Taps 1 and 3 read the left
 * pattern line, taps 2 and 4 the right. A step is 4 quarters times StepLength, a triplet 0.66667 of the plain note (not
 * two thirds: 1/4T is 29400.15 frames at 120 BPM), and no time is made whole: every line reads in a straight line
 * between two frames. A tap reads its steps back counting the frame just written; the repeat line is read before its
 * write, a frame later than its steps.
 * Each tap's filter is a Chamberlin state-variable filter with a soft curve in its loop, on half of what the tap read:
 * (Chamberlin's and not the trapezoid's: its band output leads the trapezoid's by half a frame, and a null hears that.)
 * Soft(v) = 4 (u - u^3), u = v / 4 held to -0.66..0.66; B = Soft(band), low += F B, high = Soft(Soft(t) - low - k B -
 * Soft(B)), band = B + F high. Its tuning: r = 1.41 C4 2^(Cutoff / 12) / 88200, at most 0.46 and folded at a quarter,
 * F0 = 4 s(r) with s = 2.6 (y - y^3), y = 2.32 r (sin 2 pi r as a cubic); k0 = 2 - 2 sqrt(R), R = 2.2 Res held to
 * 0.2..2.2; e = F0^2 k0 / 8, F = F0 - e held to 0.001..0.999, k = k0 - e. Blend runs a quarter apart through the tap
 * itself, low, band, high and the tap less the band, in a straight line between neighbours; the mix goes through Soft
 * once more and is times Level. Pan is a straight line (the left 1 - Pan, the right Pan) and the output is
 * in (1 - WetMix) + 2 WetMix (the taps' sum).
 * The repeat line takes Regen ((1 - Mix) (in + back) + Mix (that side's taps)) through a cookbook high-pass at
 * HPF-Freq and then a low-pass at LPF-Freq, both Q 0.7, and what it gives back joins the input of the pattern line.
 * With Repeat-In off it still runs, fed with nothing. Repeat-Drive is used nowhere. */
#define TAP_C4 261.6256
#define TRIPLET 0.66667
#ifndef PAT_UNIT
#define PAT_UNIT 0.98387   /* the original's inner unit (rack-q1, statement 8) */
#endif
#ifndef PAT_MIXSUM
#define PAT_MIXSUM 1.0     /* what of the taps' sum of a side the repeat line hears at Mix 100 % */
#endif
typedef struct {
  rk_dl pat[2], rep[2];
  struct { int on, side; double back, gl, gr, lev, mix[5], f, k, low, band; } tap[4];
  int rep_on; double rep_back, regen, rmix; rk_bq hp, lp; rk_bqz zh[2], zl[2];
  unsigned long made;          /* frames since the effect was made */
} pattern_st;
RK_FITS(pattern_st);
/* How the original reads its lines (rack-q11, statements 7 and 10; rack-q12, statement 6): each is 2^20 frames long
 * (11.89 s), and the read place, the write place less the delay, is a 32-bit number rounded down whose whole part is
 * cut towards zero. So a delay's share of a frame lives only while the place is small (for four steps of 1/8 at 120
 * BPM, 88199.992 frames, the 1/128 is there while the place is under 131072; beyond, the rounding swallows it and the
 * delay is whole). For the first D frames after a line comes round (D the delay, counted from the effect's making) the
 * place is below zero, cutting goes up instead of down, and the share comes out negative: with u the share of the
 * later frame, (2 - u) x the later frame less (1 - u) x the one after it, in place of (1 - u) x the earlier + u x the
 * later. It lifts the highs of that repeat (1.08 at 4 kHz, 1.27 at 8, 1.82 at 16 for a share of 1/128), and what it
 * gives back keeps the lift: the extra highs of Repeat-Regen near full. Before a line first comes round, a place below
 * zero reads the silence from before the making as any other place (the reader's numbers: 1/16 at 120 BPM puts
 * 1/1024 of a click a frame early, nothing more). `written` is how many frames the line has taken since the making,
 * `back` as rk_dl_lin has it. */
#define PAT_WRAP (1UL << 20)
static inline double pat_read(const rk_dl *d, double back, unsigned long written) {
  long wm = (long)(written & (PAT_WRAP - 1)), i, k; float rp; double u;
  if (back < 1 || back > d->n - 3) return rk_dl_lin(d, back);
  rp = rk_down32((double)wm - back); i = written < PAT_WRAP ? (long)floor(rp) : (long)rp; u = (double)rp - (double)i; k = wm - i;
  if (k > d->n - 1) k = d->n - 1;
  if (u == 0) return rk_dl_at(d, (int)k);
  return (1 - u) * rk_dl_at(d, (int)k) + u * rk_dl_at(d, (int)(k > 1 ? k - 1 : 1));
}
static double pat_soft(double v) { double u = v * 0.25; u = u > 0.66 ? 0.66 : u < -0.66 ? -0.66 : u; return 4.0 * (u - u * u * u); }
/* a step in frames (rack-q12, statement 6): down(1 / BPM) x 240 x the note x the rate, from left to right, each product
 * rounded down to 32 bits; the note is the length as a part of a whole note, a triplet (half again is a power of two)
 * 0.66667 of the plain one. 1/16 at 120 BPM is 11024.999 frames. */
static float pat_step(const rk_place *p, double note) {
  double plain = note * 1.5, e = log2(plain), bpm = p->bpm > 0 ? p->bpm : 120; float nt = (float)note, x;
  if (fabs(e - floor(e + 0.5)) < 1e-6) nt = rk_down32(pow(2.0, floor(e + 0.5)) * (double)(float)TRIPLET);
  x = rk_down32((double)rk_down32(1.0 / bpm) * 240.0); x = rk_down32((double)x * nt);
  return rk_down32((double)x * p->rate);
}
static void pattern_set(rk_place *p) {
  pattern_st *s = RK_ST_OF(pattern_st, p); const float *v = p->v;
  float step = pat_step(p, v[P_STEP]); double top = s->pat[0].n - 4;
  for (int t = 0; t < 4; t++) {
    const float *c = v + P_TAP0 + t * T_EACH; double b = rk_clamp(c[T_BLEND] / 100.0, 0, 1) * 4.0, pan = rk_clamp(c[T_PAN] / 100.0, 0, 1), w, r, y, f0, rr, k0, e;
    int seg = b >= 4 ? 3 : (int)b;
    s->tap[t].on = c[T_IN] > 0.5f; s->tap[t].side = t & 1;
    s->tap[t].back = rk_clamp(rk_down32((double)c[T_STEPS] * step), 1, top);   /* the steps' frames, rounded down */
    s->tap[t].lev = rk_lin(c[T_LEVEL]); s->tap[t].gl = 1.0 - pan; s->tap[t].gr = pan;
    /* Blend: the tap, low, band, high, the tap less the band (mix[0..3] = t, low, band, high; mix[4] the band taken) */
    w = b - seg; for (int k = 0; k < 5; k++) s->tap[t].mix[k] = 0;
    if (seg < 3) { s->tap[t].mix[seg] = 1 - w; s->tap[t].mix[seg + 1] = w; }
    else { s->tap[t].mix[3] = 1 - w; s->tap[t].mix[0] = w; s->tap[t].mix[2] = -w; }
    r = fmin(0.46, 1.41 * TAP_C4 * rk_st(c[T_CUTOFF]) / 88200.0); if (r > 0.25) r = 0.5 - r;
    y = 2.32 * r; f0 = 4.0 * 2.6 * (y - y * y * y);
    rr = rk_clamp(2.2 * rk_clamp(c[T_RES] / 100.0, 0, 1), 0.2, 2.2); k0 = 2.0 - 2.0 * sqrt(rr);
    e = f0 * f0 * k0 / 8.0;
    s->tap[t].f = rk_clamp(f0 - e, 0.001, 0.999); s->tap[t].k = k0 - e;
  }
  s->rep_on = v[P_RIN] > 0.5f;
  s->rep_back = rk_clamp((double)rk_down32((double)v[P_RSTEPS] * step) + 1, 1, s->rep[0].n - 4);
  s->regen = rk_clamp(v[P_REGEN] / 100.0, 0, 1); s->rmix = rk_clamp(v[P_RMIX] / 100.0, 0, 1);
  rk_bq_set(&s->hp, BQ_HP, rk_clamp(v[P_HPF], 10, 0.24 * p->rate), 0.7, 0, p->rate);
  rk_bq_set(&s->lp, BQ_LP, rk_clamp(v[P_LPF], 10, 0.24 * p->rate), 0.7, 0, p->rate);
}
static void pattern_start(rk_place *p) {
  pattern_st *s = RK_ST_OF(pattern_st, p); size_t got;
  for (int c = 0; c < 2; c++) {
    s->pat[c].b = rk_take(p, (size_t)(LONGEST_S * p->rate) + 8, 64, &got); s->pat[c].n = (int)got; s->pat[c].w = 0;
    s->rep[c].b = rk_take(p, (size_t)(LONGEST_S * p->rate) + 8, 64, &got); s->rep[c].n = (int)got; s->rep[c].w = 0;
  }
  if (s->pat[1].n < s->pat[0].n) s->pat[0].n = s->pat[1].n;
  if (s->rep[1].n < s->rep[0].n) s->rep[0].n = s->rep[1].n;
  for (int t = 0; t < 4; t++) s->tap[t].low = s->tap[t].band = 0;
  s->made = 0;
  pattern_set(p);
}
static void pattern_run(rk_place *p, float *l, float *r, int n) {
  pattern_st *s = RK_ST_OF(pattern_st, p);
  for (int i = 0; i < n; i++) {
    double in[2] = { l[i] * PAT_UNIT, r[i] * PAT_UNIT }, back[2], sum[2] = { 0, 0 };
    for (int c = 0; c < 2; c++) { back[c] = pat_read(&s->rep[c], s->rep_back, s->made); rk_dl_put(&s->pat[c], (float)(in[c] + back[c])); }
    for (int t = 0; t < 4; t++) if (s->tap[t].on) {
      double x = 0.5 * pat_read(&s->pat[s->tap[t].side], s->tap[t].back + 1, s->made + 1), bb = pat_soft(s->tap[t].band), hi, y; const double *m = s->tap[t].mix;
      s->tap[t].low += s->tap[t].f * bb;
      hi = pat_soft(pat_soft(x) - s->tap[t].low - s->tap[t].k * bb - pat_soft(bb));
      s->tap[t].band = bb + s->tap[t].f * hi;
      y = s->tap[t].lev * pat_soft(m[0] * x + m[1] * s->tap[t].low + (m[2] + m[4]) * s->tap[t].band + m[3] * hi);
      sum[0] += s->tap[t].gl * y; sum[1] += s->tap[t].gr * y;
    }
    for (int c = 0; c < 2; c++) {
      double into = s->rep_on ? s->regen * ((1.0 - s->rmix) * (in[c] + back[c]) + s->rmix * PAT_MIXSUM * sum[c]) : 0;
      into = rk_bq_run(&s->lp, &s->zl[c], rk_bq_run(&s->hp, &s->zh[c], into));
      rk_dl_put(&s->rep[c], (float)(into + RK_TINY));
    }
    l[i] = (float)(2.0 * sum[0] / PAT_UNIT); r[i] = (float)(2.0 * sum[1] / PAT_UNIT);   /* the rack mixes it in (1 - WetMix) */
    s->made++;
  }
}
const rk_fx rk_fx_patterndelay = { "PatternDelay", "VPatternDelay", pattern_ctl, P_N, pattern_start, pattern_set, pattern_run, 0 };
