/* rack_verb.c - RACK's two rooms: FXverb (the large one, in two of every three presets) and TinCanVerb (the cheap one).
 * Both are first form: published building blocks set to what one take of each shows, not yet the originals' own
 * networks, which the takes still to come (early only, late only, each control swept) have to give away.
 *   - the first sounds: a line with taps (J. Moorer, "About This Reverberation Business", 1979);
 *   - the tail: delay lines feeding each other through a matrix that loses nothing, each with a filter that sets how
 *     long every pitch rings (J.-M. Jot and A. Chaigne, "Digital Delay Networks for Designing Artificial
 *     Reverberators", AES 1991), behind all-passes that thicken it (M. Schroeder, 1962).
 * Measured on FXverb's take (a click; Room 75, Decay 60, Density 50, Damping 50 / 50, gains 50, Predelay 0, Early and
 * Late 100): the click itself at 0.384 and eleven first sounds, the same on both sides, up to 143 ms; the tail's ring
 * by band (2.3 s at 500 Hz to 1 kHz, 0.94 s at 8 to 16 kHz); the sides drifting apart after 50 ms; 0.57 of the click's
 * energy in all. On TinCanVerb's (Size 50, Decay 60, Damp 35, Pinch 40, Squeeze 40): nothing for 13 ms, then a dense
 * burst that is 60 dB down after 0.1 s, the sides unlike from the start, 0.2 of the click's energy.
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
/* one line of a tail: its length, and what it loses each round at the bottom and at the top of the pitches */
typedef struct { rk_dl d; int len; double keep, top; rk_p1 lp; } tail_line;
static void tail_line_set(tail_line *t, double seconds_ring, double top_share, double corner_hz, double rate) {
  double lo = pow(10.0, -3.0 * t->len / (rate * seconds_ring)), hi = pow(10.0, -3.0 * t->len / (rate * seconds_ring * top_share));
  t->keep = lo; t->top = hi / lo; rk_p1_set(&t->lp, corner_hz, rate);
}
static inline double tail_line_out(tail_line *t) { double o = rk_dl_at(&t->d, t->len), low = rk_p1_lp(&t->lp, o); return t->keep * (t->top * o + (1.0 - t->top) * low); }

/* ================================================================= FXverb ==================================== */
/* Read from its takes (a click into a sweep of each control, the early and the late part each alone; at the effect's own
 * rate, 88.2 kHz, and Room Size 75 % unless said):
 *   - The late part's first 340 ms are the same whatever the Decay, so they do not go round a loop: the click itself
 *     on its own side at 0.331 (0.251 at Density 0, 0.470 at 100), twenty taps from 46 to 156 ms, the same on both
 *     sides, whose sizes follow Density, and a dense part level to 340 ms that falls 100 dB a second after.
 *   - After that a loop that keeps Decay / 100 every 153 ms rings on: 1.06 s / -ln(Decay / 100) at middle pitches
 *     (1.2 s at Decay 40 to 9.4 s at 90, measured), as loud as Decay. Damping Freq is the corner above which it rings
 *     shorter (434 Hz at 0 %, 4.7 kHz at 50 %), Damping Gain how much shorter.
 *   - Every time in the late part goes with (Room Size + 11), measured at 25, 50, 75 and 100 %, and so does the ring.
 *   - The early part: 31 reflections from 173 to 420 ms, each 4 times louder on one side than on the other, their
 *     times going with (Room Size + 5.2). Predelay moves them alone, by 120 ms x (Predelay / 100)^2.
 *   - Input and Output Gain: (x / 50)^3, so -18 dB at 25 % and +10.5 dB at 75 %. Early and Late Gain: straight lines.
 *   - Only the click itself keeps its side: everything else hears the two sides' mean.
 * LAW: the dense part and the loop are built (eight lines feeding each other, after Jot and Chaigne), not read off;
 * between the three Densities measured the taps follow a curve through them; the damping between the corners measured. */
enum { X_WET, X_ROOM, X_DECAY, X_DENSITY, X_DAMPG, X_DAMPF, X_IN, X_OUT, X_PRE, X_EARLY, X_LATE, X_N };
static const rk_ctl fxverb_ctl[X_N] = { WET, PCT("Room Size", 75), PCT("Decay", 60), PCT("Density", 50), PCT("Damping Gain", 50), PCT("Damping Freq", 50),
  PCT("Input Gain", 50), PCT("Output Gain", 50), PCT("Predelay", 0), PCT("Early Gain", 100), PCT("Late Gain", 100) };
#define X_HERE 88200.0                         /* the rate the frames below were read at */
static double x_late_scale(double room) { return (room + 11.02) / 86.02; }
static double x_early_scale(double room) { return (room + 5.2) / 80.2; }
/* the late part's taps: frame at 75 %, then sizes at Density 0, 50 and 100 (the first is the click itself) */
#define X_NT 21
static const int xt_at[X_NT] = { 0, 4092, 4464, 6634, 7237, 7481, 8161, 9189, 10025, 10044, 10872, 10936, 11757, 11859, 12577, 12586, 12832, 13411, 13433, 13721, 13780 };
static const float xt_g[3][X_NT] = {
  { .2514f, .0226f, .0227f, -.0667f, -.0595f, -.0676f, -.0681f, -.0196f, .1987f, .0047f, -.0200f, .1809f, -.0059f, -.0203f, .0597f, -.0051f, -.0055f, .0512f, -.0055f, .0537f, -.0062f },
  { .3306f, .0826f, .0828f, -.1204f, -.1070f, -.1223f, -.1226f, -.0594f, .1740f, .0162f, -.0613f, .1615f, -.0298f, -.0615f, .0881f, -.0262f, -.0267f, .0760f, -.0297f, .0804f, -.0311f },
  { .4696f, .2301f, .2303f, -.1629f, -.1443f, -.1658f, -.1653f, -.1125f, .1068f, .1088f, -.1167f, .1060f, -.0789f, -.1170f, .0790f, -.0755f, -.0700f, .0692f, -.0806f, .0750f, -.0823f } };
/* the early part's reflections: frame at 75 % and size on the left and the right side */
#define X_NE 31
static const int xe_at[X_NE] = { 15259, 16479, 22884, 24104, 26697, 27917, 28222, 29442, 30509, 31729, 32034, 32797, 33254, 33559, 34017, 34169,
  34474, 34703, 34779, 35084, 35389, 35618, 35694, 35771, 35877, 35923, 36304, 36609, 36838, 36991, 37097 };
static const float xe_g[X_NE][2] = { { .0299f, .0075f }, { .0075f, .0299f }, { .0070f, .0281f }, { .0281f, .0070f }, { .0272f, .0068f }, { .0068f, .0273f },
  { .0067f, .0269f }, { .0268f, .0067f }, { .0263f, .0066f }, { .0066f, .0264f }, { .0065f, .0260f }, { .0258f, .0065f }, { .0259f, .0066f }, { .0063f, .0253f },
  { .0065f, .0258f }, { .0254f, .0064f }, { .0065f, .0253f }, { .0253f, .0063f }, { .0252f, .0063f }, { .0065f, .0253f }, { .0316f, .0319f }, { .0063f, .0251f },
  { .0254f, .0065f }, { .0252f, .0063f }, { .0062f, .0247f }, { .0064f, .0256f }, { .0252f, .0064f }, { .0063f, .0251f }, { .0250f, .0063f }, { .0063f, .0251f },
  { .0247f, .0062f } };
#define X_EARLY_MORE 1.033     /* the reflections above hold 94 % of the early part's energy */
/* LAW, set so that the built parts give what the takes give (energy every 20 ms, ring by octave, sides alike) */
#define X_NB 4
#define X_INJ 12
static const float xb_ms[X_NB] = { 23.3f, 29.1f, 31.7f, 37.9f };                          /* the dense part's lines at 75 % */
#define X_INJ_FROM 80.0        /* ms at 75 %: the dense part is fed from here ... */
#define X_INJ_TO 330.0         /* ... to here, in X_INJ even steps */
#define X_BODY_RING 0.6        /* s at 75 %: 100 dB a second */
#define X_BODY_GAIN 0.075
static const float xl_ms[8] = { 67.3f, 79.1f, 89.7f, 101.9f, 113.3f, 127.1f, 139.7f, 151.3f };  /* the loop's lines at 75 % */
#define X_ROUND 0.1534         /* s at 75 %: what the loop keeps, Decay / 100, it keeps over this long */
#define X_FEED_MS 123.0        /* the loop hears the dense part this much later (ms at 75 %) */
#define X_LOOP_GAIN 0.0175
#define X_SIDES 0.12           /* each side's share of the other's loop lines */
/* a line of the loop: what it keeps of Decay, and a shelf that takes more off the top (RBJ's high shelf, fitted to the
 * ring by octave at Damping Freq 0 and 50 % and Damping Gain 0, 50 and 100 %: within 0.2 dB a round) */
typedef struct { rk_dl d; int len; double keep; rk_bq sh; rk_bqz z; } loop_line;
typedef struct {
  rk_dl in; rk_dl feed; tail_line b[X_NB]; loop_line t[8];
  int tl[X_NT], el[X_NE], inj[X_INJ], feed_len; float tg[X_NT];
  double gin, gout, early, late, keep;
} fxverb_st;
RK_FITS(fxverb_st);
static void fxverb_set(rk_place *p) {
  fxverb_st *s = RK_ST_OF(fxverb_st, p); const float *v = p->v; double k = p->rate / X_HERE, ms = p->rate / 1000.0;
  double room = rk_clamp(v[X_ROOM], 0, 100), sl = x_late_scale(room), se = x_early_scale(room), dens = rk_clamp(v[X_DENSITY], 0, 100) / 50.0 - 1.0;
  double g = rk_clamp(v[X_DECAY], 0, 100) / 100.0, shelf, corner, dg = rk_clamp(v[X_DAMPG], 0, 100), round = X_ROUND * sl * p->rate;
  double pre = 120.0 * pow(rk_clamp(v[X_PRE], 0, 100) / 100.0, 2) * ms;
  s->gin = pow(rk_clamp(v[X_IN], 0, 100) / 50.0, 3); s->gout = pow(rk_clamp(v[X_OUT], 0, 100) / 50.0, 3);
  s->early = X_EARLY_MORE * rk_clamp(v[X_EARLY], 0, 100) / 100.0; s->late = rk_clamp(v[X_LATE], 0, 100) / 100.0;
  for (int i = 0; i < X_NT; i++) {   /* a curve through the three Densities measured */
    double a = xt_g[0][i], m = xt_g[1][i], c = xt_g[2][i];
    s->tl[i] = fit_len(&s->in, xt_at[i] * sl * k); s->tg[i] = (float)(m + 0.5 * (c - a) * dens + 0.5 * (c + a - 2 * m) * dens * dens);
  }
  for (int i = 0; i < X_NE; i++) s->el[i] = fit_len(&s->in, pre + xe_at[i] * se * k);
  for (int i = 0; i < X_INJ; i++) s->inj[i] = fit_len(&s->in, (X_INJ_FROM + (X_INJ_TO - X_INJ_FROM) * i / (X_INJ - 1)) * sl * ms);
  for (int i = 0; i < X_NB; i++) { s->b[i].len = fit_len(&s->b[i].d, xb_ms[i] * sl * ms); tail_line_set(&s->b[i], X_BODY_RING * sl, 1.0, 20000.0, p->rate); }
  s->feed_len = fit_len(&s->feed, X_FEED_MS * sl * ms);
  /* the loop: Decay / 100 kept every X_ROUND (ring = 1.06 s / -ln(Decay / 100) at 75 %), and a shelf per round of
   * -9, -5.45 and -1.3 dB at Damping Gain 0, 50 and 100 %, half way at 434 Hz (Damping Freq 0 %) and 4.74 kHz (50 %) */
  shelf = -9.0 + 0.065 * dg + 1.2e-4 * dg * dg;
  corner = 434.0 * pow(10.91, rk_clamp(v[X_DAMPF], 0, 100) / 50.0);
  for (int i = 0; i < 8; i++) {
    loop_line *t = &s->t[i]; t->len = fit_len(&t->d, xl_ms[i] * sl * ms);
    t->keep = pow(g, t->len / round); rk_bq_set(&t->sh, BQ_HISHELF, corner, 0.7071, shelf * t->len / round, p->rate);
  }
  s->keep = g;
}
static void fxverb_start(rk_place *p) {
  fxverb_st *s = RK_ST_OF(fxverb_st, p);
  line_take(p, &s->in, 0.75 * 105.2 / 80.2 + 0.13); line_take(p, &s->feed, 0.17);
  for (int i = 0; i < X_NB; i++) line_take(p, &s->b[i].d, 0.055);
  for (int i = 0; i < 8; i++) line_take(p, &s->t[i].d, 0.2);
  fxverb_set(p);
}
static void fxverb_run(rk_place *p, float *l, float *r, int n) {
  fxverb_st *s = RK_ST_OF(fxverb_st, p);
  for (int i = 0; i < n; i++) {
    double m, taps = 0, el = 0, er = 0, inj = 0, bo[X_NB], bs = 0, o[8], sum = 0, ba, bb, la, lb, x0 = l[i] * s->gin, x1 = r[i] * s->gin;
    m = 0.5 * (x0 + x1);
    rk_dl_put(&s->in, (float)m);
    for (int k = 1; k < X_NT; k++) taps += s->tg[k] * rk_dl_at(&s->in, s->tl[k]);
    for (int k = 0; k < X_NE; k++) { double e = rk_dl_at(&s->in, s->el[k]); el += xe_g[k][0] * e; er += xe_g[k][1] * e; }
    for (int k = 0; k < X_INJ; k++) inj += (k & 1 ? -1.0 : 1.0) * (1.5 - 0.8 * k / (X_INJ - 1)) * rk_dl_at(&s->in, s->inj[k]);
    /* the dense part: four lines that lose 100 dB a second, fed all along the first 340 ms */
    for (int k = 0; k < X_NB; k++) { bo[k] = tail_line_out(&s->b[k]); bs += bo[k]; }
    bs *= 0.5;
    for (int k = 0; k < X_NB; k++) rk_dl_put(&s->b[k].d, (float)(inj + bo[k] - bs + RK_TINY));
    ba = bo[0] - bo[2]; bb = bo[1] - bo[3];
    /* the loop, fed by the dense part a little later */
    rk_dl_put(&s->feed, (float)(ba + bb));
    for (int k = 0; k < 8; k++) { o[k] = s->t[k].keep * rk_bq_run(&s->t[k].sh, &s->t[k].z, rk_dl_at(&s->t[k].d, s->t[k].len)); sum += o[k]; }
    sum *= 0.25;
    { double f = s->keep * rk_dl_at(&s->feed, s->feed_len); for (int k = 0; k < 8; k++) rk_dl_put(&s->t[k].d, (float)(f + o[k] - sum + RK_TINY)); }
    la = o[0] - o[2] + o[4] - o[6]; lb = o[1] - o[3] + o[5] - o[7];
    l[i] = (float)(s->gout * (s->late * (s->tg[0] * x0 + taps + X_BODY_GAIN * (ba + X_SIDES * bb) + X_LOOP_GAIN * (la + X_SIDES * lb)) + s->early * el));
    r[i] = (float)(s->gout * (s->late * (s->tg[0] * x1 + taps + X_BODY_GAIN * (bb + X_SIDES * ba) + X_LOOP_GAIN * (lb + X_SIDES * la)) + s->early * er));
  }
}
const rk_fx rk_fx_fxverb = { "FXverb", "VDSPFXpansionReverb", fxverb_ctl, X_N, fxverb_start, fxverb_set, fxverb_run, 0 };

/* ================================================================= TinCanVerb ================================ */
/* "A recreation of a low-end room reverb unit" (manual). LAW throughout but the numbers in the head of this file:
 * Decay as what each round of 7.2 ms keeps (60 % measured), Pinch as pulling the lines' lengths together, Squeeze as
 * shortening the thickeners, Freeze as losing nothing and hearing nothing new. */
enum { T_WET, T_SIZE, T_DECAY, T_DAMP, T_PINCH, T_SQUEEZE, T_FREEZE, T_N };
static const rk_ctl tincan_ctl[T_N] = { WET, PCT("Size", 50), PCT("Decay-Time", 60), PCT("Damp", 35), PCT("Pinch", 40), PCT("Squeeze", 40), ONOFF("Freeze", 0) };
static const float t_line_ms[4] = { 5.3f, 6.7f, 7.9f, 9.1f };
static const float t_allp_ms[2][2] = { { 1.13f, 2.71f }, { 1.37f, 2.33f } };
#define T_GAIN 1.2             /* LAW: sets the burst's energy (0.2 of the click's at the take's settings) */
typedef struct { rk_dl pre; allp ap[2][2]; tail_line t[4]; int pre_len, frozen; } tincan_st;
RK_FITS(tincan_st);
static void tincan_set(rk_place *p) {
  tincan_st *s = RK_ST_OF(tincan_st, p); const float *v = p->v; double ms = p->rate / 1000.0;
  double size = 0.25 + 1.5 * rk_clamp(v[T_SIZE], 0, 100) / 100.0, keep = rk_clamp(v[T_DECAY], 0, 100) / 100.0;
  double pinch = rk_clamp(v[T_PINCH], 0, 100) / 100.0, squeeze = 1.0 - 0.8 * rk_clamp(v[T_SQUEEZE], 0, 100) / 100.0;
  double corner = 20000.0 * pow(0.02, rk_clamp(v[T_DAMP], 0, 100) / 100.0), ring;
  s->frozen = v[T_FREEZE] > 0.5f;
  if (keep > 0.9995) keep = 0.9995;
  if (keep < 0.01) keep = 0.01;
  ring = -3.0 * 0.0072 * size / log10(keep);            /* seconds to 60 dB down */
  s->pre_len = fit_len(&s->pre, 13.0 * size * ms);
  for (int c = 0; c < 2; c++) for (int k = 0; k < 2; k++) { s->ap[c][k].len = fit_len(&s->ap[c][k].d, t_allp_ms[c][k] * size * squeeze * ms); s->ap[c][k].g = 0.6; }
  for (int k = 0; k < 4; k++) {
    s->t[k].len = fit_len(&s->t[k].d, (t_line_ms[k] + pinch * 0.8 * (7.2 - t_line_ms[k])) * size * ms + k);
    tail_line_set(&s->t[k], s->frozen ? 1e9 : ring, 1.0, 20000.0, p->rate);
    s->t[k].top = 0.0; rk_p1_set(&s->t[k].lp, s->frozen ? 0.49 * p->rate : corner, p->rate);          /* Damp: the whole of each round through the low-pass */
  }
}
static void tincan_start(rk_place *p) {
  tincan_st *s = RK_ST_OF(tincan_st, p);
  line_take(p, &s->pre, 0.03);
  for (int c = 0; c < 2; c++) for (int k = 0; k < 2; k++) line_take(p, &s->ap[c][k].d, 0.012);
  for (int k = 0; k < 4; k++) line_take(p, &s->t[k].d, 0.03);
  tincan_set(p);
}
static void tincan_run(rk_place *p, float *l, float *r, int n) {
  tincan_st *s = RK_ST_OF(tincan_st, p);
  for (int i = 0; i < n; i++) {
    double x, o[4], sum = 0, a, b;
    rk_dl_put(&s->pre, s->frozen ? 0.f : (float)(0.5 * (l[i] + r[i])));
    x = rk_dl_at(&s->pre, s->pre_len);
    for (int k = 0; k < 4; k++) { o[k] = tail_line_out(&s->t[k]); sum += o[k]; }
    sum *= 0.5;
    for (int k = 0; k < 4; k++) rk_dl_put(&s->t[k].d, (float)(x + o[k] - sum + RK_TINY));
    a = o[0] - o[2]; b = o[1] - o[3];
    for (int k = 0; k < 2; k++) { a = allp_run(&s->ap[0][k], a); b = allp_run(&s->ap[1][k], b); }
    l[i] = (float)(T_GAIN * a); r[i] = (float)(T_GAIN * b);
  }
}
const rk_fx rk_fx_tincan = { "TinCanVerb", "VReverbS", tincan_ctl, T_N, tincan_start, tincan_set, tincan_run, 1 };
