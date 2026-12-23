/* rack_verb.c - RACK's two rooms: FXverb (the large one, in two of every three presets) and TinCanVerb (the cheap one).
 * Both are now the originals' own networks: FXverb as the lab's code reader wrote it down from the original and its
 * check numbers confirm (below), TinCanVerb a published design matched take for take (Jezar's Freeverb). Each was
 * judged against the original's own takes on the owner's PC (FXverb: 59 takes, null median -43.3 dB, levels within
 * 0.04 dB, nearly all that is left below 10 Hz in the ring's long tail; TinCanVerb: every take with sound under -63 dB).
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
/* ================================================================= FXverb ==================================== */
/* Its network, as the lab's code reader wrote it down from the original (22 Dec 2026) and as the takes confirm (58
 * takes: 54 null 38 dB down or more, levels within 0.04 dB). Controls as 0..1: R Room Size, D Decay, S Density,
 * G Damping Gain, F Damping Freq, P Predelay; times in frames at the effect's own 88.2 kHz.
 *   - Each side: a = sat(Input Gain x in). The early part hears a; the late part hears d = a x ((1 + g^2) / 2)^2, g =
 *     0.3 + 0.4 S: two pairs of all-passes in front whose memory never moves on, so they are only that gain (the click
 *     itself does not spread at any Density). Out = sat(Output Gain x (Early Gain x early + Late Gain x late)).
 *     Input and Output Gain are 2 (1.5835 x)^3; sat holds u to -2..2, then u - u^3 / 4 + |u| u^3 / 16.
 *   - Early: a line a side, 16 taps of whole frames, each pair a left tap and a right one 16 units away; a tap waits
 *     u (5 / 44100) (9.5 R + 0.5) + 0.0001 + 0.1199 P^2 s (up to the next frame) for its place u, and both of a pair
 *     are (1 - the left one's wait in s + D) / 2, held to 0..1, over 16. Each line hears its side's a and D / 2 of the
 *     early part's own output a frame before; left = 0.8 left line + 0.2 right line, and the other way round.
 *   - Late: a ring of four lines, each an all-pass of L1, one of L2 (both g) and a plain delay of L3 that gives its t;
 *     L = 2 m B x 1, 1.3, 1.6 (rounded; a half in the 1.3 one goes down), B = 30 + 270 R, m = 5.5, 8, 6, 7.5. Line 1
 *     hears mid + D^2 damp(t4) a frame late, line 2 t1, line 3 mid + D^2 damp(t2), line 4 t3 (mid: the mean of the two
 *     d). damp: RBJ's high shelf, Q 0.7072, at 500 + 19500 F^2 Hz of -24 + 22 G dB, then a low shelf at 30 Hz of -2
 *     dB. Left = t1 + t2 + t3 + d left, right = t1 + t3 + t4 + d right.
 *   - What moves: the all-passes' reading points, at L1 + whole part of 0.02 L1 sin p and L2 + of 0.02 L2 cos p, p
 *     worked out for a block's last frame (blocks of 64 frames, also ended at the song's ticks and the host's buffers of
 *     512 at 44.1 kHz; at a key too in the original, which is worth nothing in the takes) and gone to in even steps, read between frames on
 *     a straight line. p is a sine at 0.9 + 0.6 x 0.995819 Hz counted up in 32-bit floats that round down (so 1.49472
 *     Hz), from the song's start. */
enum { X_WET, X_ROOM, X_DECAY, X_DENSITY, X_DAMPG, X_DAMPF, X_IN, X_OUT, X_PRE, X_EARLY, X_LATE, X_N };
static const rk_ctl fxverb_ctl[X_N] = { WET, PCT("Room Size", 75), PCT("Decay", 60), PCT("Density", 50), PCT("Damping Gain", 50), PCT("Damping Freq", 50),
  PCT("Input Gain", 50), PCT("Output Gain", 50), PCT("Predelay", 0), PCT("Early Gain", 100), PCT("Late Gain", 100) };
#define X_HERE 88200.0                         /* the rate the lengths below are counted at */
#define X_NP 16
static const float xe_pair[X_NP][2] = { { 200, 216 }, { 316, 300 }, { 350, 366 }, { 386, 370 }, { 400, 416 }, { 430, 446 }, { 436, 420 }, { 448, 464 },
  { 455, 471 }, { 456, 440 }, { 464, 480 }, { 468, 452 }, { 469, 485 }, { 476, 460 }, { 483, 467 }, { 486.4f, 470.4f } };   /* left tap, right tap */
static const double x_m[4] = { 5.5, 8, 6, 7.5 };
#define X_MOD_HZ (0.9 + 0.6 * 0.995819)
#ifndef X_SWING
#define X_SWING 0.02
#endif
#define X_BLOCK 64
#ifndef X_BQF
#define X_BQF 4                /* the shelves: 4 = in 32 bits rounding down (rack-q10); 3 = 64-bit work on 32-bit numbers */
#endif
#ifndef X_HOST
#define X_HOST 1               /* and at each of the host's buffers (rk_block_end) */
#endif
#ifndef X_TICKS
#define X_TICKS 1              /* blocks also end at the song's ticks, 96 a beat (the original's voices' blocks): 4.5 dB of null */
#endif
static inline double x_gain(double pct) { double u = 1.5835 * rk_clamp(pct, 0, 100) / 100.0; return 2 * u * u * u; }
static inline double x_sat(double u) { double u3; if (u > 2) u = 2; else if (u < -2) u = -2; u3 = u * u * u; return u - u3 / 4 + fabs(u) * u3 / 16; }
/* one step of the sine's counter: a 32-bit float that rounds down */
static inline float x_count(float ph, float inc) {
  double s = (double)ph + inc; float f = (float)s;
  if ((double)f > s) f = nextafterf(f, 0.0f);
  if (f >= 1.0f) { s = (double)f - 1.0; f = (float)s; if ((double)f > s) f = nextafterf(f, 0.0f); }
  return f;
}
typedef struct { rk_dl d; int len; double at, step; } x_ap;
typedef struct { x_ap a[2]; rk_dl d; int len; } x_line;
typedef struct {
  rk_dl e[2]; x_line ring[4]; rk_bq hs, ls; rk_bqz zh[2], zl[2]; rk_bqd dh, dh_to, dlo; rk_bqdz qh[2], ql[2]; int shelved;
  int et[2][X_NP], block; float eg[X_NP], ph, inc;
  double gin, gout, early, late, dens, g, decay, d2, eo[2], dt4;
  long pos, next; int placed, moving;
} fxverb_st;
RK_FITS(fxverb_st);
/* the shelves' numbers as the original makes them (rack-q10 statement 2, Q 0.7072): the cookbook's in 64 bits, but over
 * an a0 already rounded down to 32 bits, and each rounded down (the reader's five for 30 Hz, -2 dB come out exactly) */
static void fxverb_set(rk_place *p) {
  fxverb_st *s = RK_ST_OF(fxverb_st, p); const float *v = p->v; double k = p->rate / X_HERE;
  double R = rk_clamp(v[X_ROOM], 0, 100) / 100.0, D = rk_clamp(v[X_DECAY], 0, 100) / 100.0, S = rk_clamp(v[X_DENSITY], 0, 100) / 100.0;
  double G = rk_clamp(v[X_DAMPG], 0, 100) / 100.0, F = rk_clamp(v[X_DAMPF], 0, 100) / 100.0, P = rk_clamp(v[X_PRE], 0, 100) / 100.0;
  double B = (30 + 270 * R) * k, unit = 5.0 / 44100.0 * (9.5 * R + 0.5), pre = 0.0001 + 0.1199 * P * P;
  s->gin = x_gain(v[X_IN]); s->gout = x_gain(v[X_OUT]);
  s->early = rk_clamp(v[X_EARLY], 0, 100) / 100.0; s->late = rk_clamp(v[X_LATE], 0, 100) / 100.0;
  s->g = 0.3 + 0.4 * S; s->dens = pow((1 + s->g * s->g) / 2, 2); s->decay = D; s->d2 = D * D;
  for (int i = 0; i < X_NP; i++) {
    double wl = xe_pair[i][0] * unit + pre, wr = xe_pair[i][1] * unit + pre;
    s->et[0][i] = (int)ceil(wl * p->rate - 1e-6); s->et[1][i] = (int)ceil(wr * p->rate - 1e-6);
    for (int c = 0; c < 2; c++) { if (s->et[c][i] < 1) s->et[c][i] = 1; if (s->et[c][i] > s->e[c].n - 2) s->et[c][i] = s->e[c].n - 2; }
    s->eg[i] = (float)(rk_clamp(0.5 * (1 - wl + D), 0, 1) / 16);
  }
  for (int j = 0; j < 4; j++) {
    x_line *ln = &s->ring[j]; double x = 2 * x_m[j] * B;
    ln->a[0].len = (int)floor(x + 0.5); ln->a[1].len = (int)ceil(1.3 * x - 0.5); ln->len = (int)floor(1.6 * x + 0.5);
    if (ln->len > ln->d.n - 2) ln->len = ln->d.n - 2;
    if (ln->len < 1) ln->len = 1;
  }
  rk_bq_set(&s->hs, BQ_HISHELF, 500 + 19500 * F * F, 0.7072, -24 + 22 * G, p->rate);
  rk_bq_set(&s->ls, BQ_LOSHELF, 30, 0.7072, -2, p->rate);
  if (X_BQF & 3) { rk_bq *c[2] = { &s->hs, &s->ls }; for (int k = 0; k < 2; k++) { if (!(X_BQF & (1 << k))) continue;
    c[k]->b0 = (float)c[k]->b0; c[k]->b1 = (float)c[k]->b1; c[k]->b2 = (float)c[k]->b2; c[k]->a1 = (float)c[k]->a1; c[k]->a2 = (float)c[k]->a2; } }
  if (X_BQF & 4) {   /* a new high shelf is glided to (x_glide) */
    rk_shelf32(&s->dh_to, 1, 500 + 19500 * F * F, -24 + 22 * G, p->rate); rk_shelf32(&s->dlo, 0, 30, -2, p->rate);
    if (!s->shelved) { s->dh = s->dh_to; s->shelved = 1; }
  }
  s->inc = (float)(X_MOD_HZ / p->rate); s->block = (int)lround(X_BLOCK * k); if (s->block < 1) s->block = 1;
}
static void fxverb_start(rk_place *p) {
  fxverb_st *s = RK_ST_OF(fxverb_st, p);
  for (int c = 0; c < 2; c++) line_take(p, &s->e[c], 0.68);
  for (int j = 0; j < 4; j++) { line_take(p, &s->ring[j].a[0].d, 0.06); line_take(p, &s->ring[j].a[1].d, 0.075); line_take(p, &s->ring[j].d, 0.09); }
  s->placed = 0; s->moving = 0; s->shelved = 0;
  memset(s->qh, 0, sizeof s->qh); memset(s->ql, 0, sizeof s->ql);
  fxverb_set(p);
}
/* where an all-pass reads at the end of the block, and the steps there */
static void fxverb_aim(fxverb_st *s, int m) {
  double sn = sin(2 * RK_PI * s->ph), cs = cos(2 * RK_PI * s->ph);
  for (int j = 0; j < 4; j++) for (int q = 0; q < 2; q++) {
    x_ap *a = &s->ring[j].a[q]; double to = a->len + (int)(X_SWING * a->len * (q ? cs : sn)), most = a->d.n - 2;
    if (to > most) to = most;
    if (to < 1) to = 1;
    if (!s->moving) a->at = to;
    a->step = (to - a->at) / m;
  }
  s->moving = 1;
}
/* each frame a changed shelf's numbers take 1/32 of what is left, for as long as that is 0.00001 or more */
static inline void x_glide1(float *c, float to) { float d = (to - *c) / 32.0f; if (fabsf(d) >= 1e-5f) *c += d; }
static inline void x_glide(rk_bqd *c, const rk_bqd *to) { x_glide1(&c->b0, to->b0); x_glide1(&c->b1, to->b1); x_glide1(&c->b2, to->b2); x_glide1(&c->a1, to->a1); x_glide1(&c->a2, to->a2); }
static inline double x_damp(fxverb_st *s, int k, double x) {
  if (X_BQF & 4) return rk_bqd_run(&s->dlo, &s->ql[k], rk_bqd_run(&s->dh, &s->qh[k], (float)x));
  return rk_bq_run(&s->ls, &s->zl[k], rk_bq_run(&s->hs, &s->zh[k], x));
}
static inline double x_ap_run(x_ap *a, double g, double x) {
  double y = rk_dl_lin(&a->d, a->at) - g * x;
  rk_dl_put(&a->d, (float)(x + g * y + RK_TINY));
  return y;
}
static void fxverb_run(rk_place *p, float *l, float *r, int n) {
  fxverb_st *s = RK_ST_OF(fxverb_st, p);
  if (p->jumped || !s->placed) {   /* the sine counts from the song's start; a block starts here */
    double t = p->bpm > 0 ? p->beat * 60.0 / p->bpm : 0; long to;
    s->pos = t > 0 ? lround(t * p->rate) : 0; s->next = s->pos; to = s->pos - 1;
    s->ph = 0;
    if (to < (1L << 21)) for (long i = 0; i < to; i++) s->ph = x_count(s->ph, s->inc);
    else { double q = 1.49472 * to / p->rate; s->ph = (float)(q - floor(q)); }
    s->placed = 1;
  }
  for (int i = 0; i < n; i++) {
    double xl, xr, dl, dr, mid, el = 0, er = 0, EL, ER, u, t[4];
    if (s->pos == s->next) {       /* a new block: to its end at most X_BLOCK on, sooner at a tick of the song (96 a beat) */
      long e = s->pos + s->block;
      if (X_TICKS && p->bpm > 0) { double k = p->rate / 44100.0, T = 44100.0 * 60.0 / (p->bpm * 96.0), h = s->pos / k;
        long tick = (long)lround(k * floor((floor(h / T + 1e-9) + 1) * T)); if (tick > s->pos && tick < e) e = tick; }
      if (X_HOST) { long hb = (long)lround(512 * p->rate / 44100.0), h = p->host + i, b = s->pos + (hb - h % hb); if (hb > 0 && b < e) e = b;
        if (p->call > 0) { b = s->pos + (p->call - h); if (b > s->pos && b < e) e = b; } }
      for (long q = s->pos; q < e; q++) s->ph = x_count(s->ph, s->inc);
      fxverb_aim(s, (int)(e - s->pos)); s->next = e;
    }
    for (int j = 0; j < 4; j++) for (int q = 0; q < 2; q++) s->ring[j].a[q].at += s->ring[j].a[q].step;
    s->pos++;
    xl = x_sat(s->gin * l[i]); xr = x_sat(s->gin * r[i]);
    dl = s->dens * xl; dr = s->dens * xr; mid = 0.5 * (dl + dr);
    /* early */
    for (int k = 0; k < X_NP; k++) { el += s->eg[k] * rk_dl_at(&s->e[0], s->et[0][k]); er += s->eg[k] * rk_dl_at(&s->e[1], s->et[1][k]); }
    EL = 0.8 * el + 0.2 * er; ER = 0.8 * er + 0.2 * el;
    rk_dl_put(&s->e[0], (float)(xl + 0.5 * s->decay * s->eo[0] + RK_TINY)); rk_dl_put(&s->e[1], (float)(xr + 0.5 * s->decay * s->eo[1] + RK_TINY));
    s->eo[0] = EL; s->eo[1] = ER;
    /* late: the ring */
    for (int j = 0; j < 4; j++) {
      x_line *ln = &s->ring[j];
      u = j == 0 ? mid + s->d2 * s->dt4 : j == 1 ? t[0] : j == 2 ? mid + s->d2 * x_damp(s, 0, t[1]) : t[2];
      t[j] = rk_dl_at(&ln->d, ln->len);
      u = x_ap_run(&ln->a[1], s->g, x_ap_run(&ln->a[0], s->g, u));
      rk_dl_put(&ln->d, (float)(u + RK_TINY));
    }
    s->dt4 = x_damp(s, 1, t[3]);
    if (X_BQF & 4) x_glide(&s->dh, &s->dh_to);
    l[i] = (float)x_sat(s->gout * (s->early * EL + s->late * (t[0] + t[1] + t[2] + dl)));
    r[i] = (float)x_sat(s->gout * (s->early * ER + s->late * (t[0] + t[2] + t[3] + dr)));
  }
}
const rk_fx rk_fx_fxverb = { "FXverb", "VDSPFXpansionReverb", fxverb_ctl, X_N, fxverb_start, fxverb_set, fxverb_run, 0 };

/* ================================================================= TinCanVerb ================================ */
/* "A recreation of a low-end room reverb unit" (manual). Its click answers, read at its own rate (88.2 kHz), give it
 * away as the best-known free reverb, Jezar's Freeverb (2000, public domain): each side alone (a click on the left is
 * heard on the left only, the same to 2e-7 as with both), eight combs in parallel, each losing its top through a
 * one-pole in its loop, then four all-passes in a row. The lengths are Freeverb's own (and its right side's +23), times
 * 6 at Size 100 and the cube of Size below it, plus 5 frames; the 8th comb is as long as the 6th (its tap is twice
 * as loud, the 8th's place is empty). Pinch shortens the combs alone, by 0.98 x Pinch; Squeeze draws every comb toward
 * 31.75 ms and every all-pass toward 9.1 ms (Freeverb's units, at 44.1 kHz), 0.98 of the way at 100. Damp 100 is exactly Decay 0 (the loop's
 * one-pole is shut), as in Freeverb. The all-passes are Schroeder's (the first tap of each comb, then -1.5 times it
 * one all-pass later: gain 0.5). Freeze keeps the loops whole and lets nothing in. */
enum { T_WET, T_SIZE, T_DECAY, T_DAMP, T_PINCH, T_SQUEEZE, T_FREEZE, T_N };
static const rk_ctl tincan_ctl[T_N] = { WET, PCT("Size", 50), PCT("Decay-Time", 60), PCT("Damp", 35), PCT("Pinch", 40), PCT("Squeeze", 40), ONOFF("Freeze", 0) };
static const short t_comb[8] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1491 };
static const short t_allp[4] = { 225, 341, 441, 556 };
#define T_SPREAD 23            /* the right side's lines are this much longer (Freeverb's units) */
#define T_SCALE 6.0            /* frames at 88.2 kHz per unit at Size 100 */
#ifndef T_OFF
#define T_OFF 5.0              /* frames at 88.2 kHz added to every line */
#endif
#define T_COMB_SQ (31.75 * 44.1)   /* where Squeeze draws the combs: 31.75 ms in Freeverb's units (44.1 kHz) */
#define T_ALLP_SQ (9.1 * 44.1)     /* and the all-passes: 9.1 ms */
#define T_PULL 0.0098          /* Pinch and Squeeze: 0.98 of the way at 100 % */
#ifndef T_FB
#define T_FB 0.99              /* LAW: the loops' gain at Decay 100 */
#endif
#ifndef T_GAIN
#define T_GAIN 0.125           /* what goes into the combs: an eighth (level within 0.03 dB) */
#endif
typedef struct { rk_dl d; int len; double fs; } t_comb_st;
typedef struct { t_comb_st c[2][8]; allp ap[2][4]; double fb, damp, in; } tincan_st;
RK_FITS(tincan_st);
static void tincan_set(rk_place *p) {
  tincan_st *s = RK_ST_OF(tincan_st, p); const float *v = p->v; double k = p->rate / 88200.0;
  double sz = rk_clamp(v[T_SIZE], 0, 100) / 100.0, s3 = T_SCALE * sz * sz * sz, q = T_PULL * rk_clamp(v[T_SQUEEZE], 0, 100);
  double pinch = 1.0 - T_PULL * rk_clamp(v[T_PINCH], 0, 100);
  int frozen = v[T_FREEZE] > 0.5f;
  s->fb = frozen ? 1.0 : T_FB * rk_clamp(v[T_DECAY], 0, 100) / 100.0;
  s->damp = frozen ? 0.0 : rk_clamp(v[T_DAMP], 0, 100) / 100.0;
  s->in = frozen ? 0.0 : T_GAIN;
  for (int c = 0; c < 2; c++) {
    for (int i = 0; i < 8; i++)
      s->c[c][i].len = fit_len(&s->c[c][i].d, k * (T_OFF + s3 * pinch * ((1 - q) * (t_comb[i] + c * T_SPREAD) + q * T_COMB_SQ)));
    for (int i = 0; i < 4; i++) {
      s->ap[c][i].len = fit_len(&s->ap[c][i].d, k * (T_OFF + s3 * ((1 - q) * (t_allp[i] + c * T_SPREAD) + q * T_ALLP_SQ)));
      s->ap[c][i].g = 0.5;
    }
  }
}
static void tincan_start(rk_place *p) {
  tincan_st *s = RK_ST_OF(tincan_st, p);
  for (int c = 0; c < 2; c++) {
    for (int i = 0; i < 8; i++) { line_take(p, &s->c[c][i].d, (T_OFF + T_SCALE * fmax(t_comb[i] + T_SPREAD, T_COMB_SQ)) / 88200.0 + 0.001); s->c[c][i].fs = 0; }
    for (int i = 0; i < 4; i++) line_take(p, &s->ap[c][i].d, (T_OFF + T_SCALE * fmax(t_allp[i] + T_SPREAD, T_ALLP_SQ)) / 88200.0 + 0.001);
  }
  tincan_set(p);
}
static void tincan_run(rk_place *p, float *l, float *r, int n) {
  tincan_st *s = RK_ST_OF(tincan_st, p); float *io[2] = { l, r };
  for (int c = 0; c < 2; c++)
    for (int i = 0; i < n; i++) {
      double x = s->in * io[c][i], y = 0;
      for (int j = 0; j < 8; j++) {
        t_comb_st *m = &s->c[c][j]; double o = rk_dl_at(&m->d, m->len);
        m->fs = o * (1.0 - s->damp) + m->fs * s->damp;
        rk_dl_put(&m->d, (float)(x + m->fs * s->fb + RK_TINY)); y += o;
      }
      for (int j = 0; j < 4; j++) y = allp_run(&s->ap[c][j], y);
      io[c][i] = (float)y;
    }
}
const rk_fx rk_fx_tincan = { "TinCanVerb", "VReverbS", tincan_ctl, T_N, tincan_start, tincan_set, tincan_run, 1 };
