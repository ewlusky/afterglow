/* rack_mod.c - RACK's moving kinds: Amber Chorus, Chorus, Flanger, Phaser, PhaseArray, FreqShift, RingMod and
 * RingModAnalog.
 * Measured so far (one made-up preset each, 22 Dec 2026): a Pitch of "+0 st" is C4 (ring modulator, shifter); the ring
 * modulator's line comes out 12.6 dB under the input; the shifter moves a tone by C4 (2^(st/12) - 1) Hz at +12 st and
 * comes out 5 dB down. Most kinds here are now as measured on their full sets of takes or as the lab's code reader read
 * them (each says which at its head); what is neither says LAW.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "rack_int.h"
#include <stdint.h>

#define WET { "WetMix", RK_PCT, RT_LIN, 0, 100, 100, NULL }
#define ONOFF(n, d) { n, RK_ONOFF, RT_STEP, 0, 1, d, NULL }
#define PCT(n, d) { n, RK_PCT, RT_LIN, 0, 100, d, NULL }
#define TWO_PI (2.0 * RK_PI)

static void line_take(rk_place *p, rk_dl *d, double seconds) {
  size_t got; d->b = rk_take(p, (size_t)(seconds * p->rate) + 8, 64, &got); d->n = (int)got; d->w = 0;
}

/* ================================================================= Amber Chorus ============================== */
/* Amber Chorus: each Mode is a classic chorus of that year. As the code reader read it (trio-lab rack-q1, statements 3
 * to 7, 22 Dec 2026; the reader's model of these words nulls all 69 takes at -71.6 dB or better):
 *   - One mono line at the effect's rate. Into it go 0.5 g (L + R) and back (wet L + wet R). Each delay reads it with
 *     Lagrange's cubic through four frames, then a one-pole high-pass at 4.8 Hz, the Tone low-pass (one-pole) when
 *     Bright is off, and in every year a running-sum low-pass (Chamberlin's form, 4.5 kHz). A delay with left share l
 *     goes l to the left and 1 - l to the right; WetMix is a straight line from dry to wet. Power off gives the dry
 *     sound and clears the line.
 *   - Each delay's time goes through its own one-pole at its smoothing corner, starting at its goal.
 *   - The waves' turns are counted from the song's start in 32-bit numbers, stepped before use, each step rounding
 *     down. Up to 1984 the analogue noise (1e-14 when it is off) shakes each step too: that is lost in the rounding
 *     while the waves move, but at Speed 0 it takes half a last bit, 2^-25, off a turn each step (judged: Speed 0
 *     -20 -> -72 dB; the same loss while moving takes 1981 from -72 to -20).
 *   - 1975 and 1977: three delays, each on its own wave: a triangle through 3.9 kOhm into two diodes and 1 kOhm to
 *     ground, solved once into 1024 places (the range runs -1.014 to -0.014: a sum where a difference was meant,
 *     but it is what sounds). 1981: a slow and a fast sine through a cube. 1984: two delays, one straight triangle
 *     half a turn apart. 1985 and 1986: a slow and a fast sine added.
 * Hiss (the song's analogue noise up) is not here: it was not measured. */
enum { C_WET, C_POWER, C_MODE, C_SPEED, C_SPREAD, C_BRIGHT, C_N };
static const rk_ctl amber_ctl[C_N] = { WET, ONOFF("Power", 1), { "Mode", RK_NUM, RT_STEP, 1975, 1986, 1981, NULL }, PCT("Speed", 50), PCT("Spread", 100), ONOFF("Bright", 1) };
enum { AM_75, AM_81, AM_84, AM_85 };
typedef struct { double base, k, u, v; } amber_line;    /* seconds; what u and v are depends on the year's law */
typedef struct {
  int law, n, lossy; double g, back, tone[2], hz[3]; int side[3]; double smooth[3]; amber_line line[3];
} amber_mode;
#define AMBER_75(back) { AM_75, 3, 1, 0.9, back, { 1500, 0 }, { 4.78, 5.99, 1.214 }, { -1, 1, 0 }, { 58.9, 23.4, 58.9 }, \
  { { 0.00241, 0.00091, 0, 0 }, { 0.00479, 0.00057, 0, 0 }, { 0.00272, 0.00099, 0, 0 } } }
#define AMBER_85(back) { AM_85, 3, 0, 0.8, back, { 1500, 0 }, { 0.6, 4, 0 }, { -1, 0, 1 }, { 58.9, 23.4, 58.9 }, \
  { { 0.000281, 0, 0, 0 }, { 0.000281, 0, 0.32333335, 0.33 }, { 0.000281, 0, 0.66, 0.65333337 } } }
static const amber_mode amber_modes[] = {
  AMBER_75(0),                                                                                     /* 1975 */
  AMBER_75(0.2),                                                                                   /* 1977 */
  { AM_81, 3, 1, 0.8, 0, { 3000, 0 }, { 0.25, 5.7, 0 }, { -1, 0, 1 }, { 23.9, 23.9, 23.9 },        /* 1981 */
    { { 0.00281, 10.001, 0, 0 }, { 0.00279, 10, 1.0 / 3, 1.0 / 3 }, { 0.00272, 10.002, 0.68333334, 0.69 } } },
  { AM_84, 2, 1, 0.577, 0, { 5000, 9900 }, { 0.9547, 0, 0 }, { -1, 1, 0 }, { 23.9, 23.9, 0 },      /* 1984 */
    { { 0.00181954, 0.0036749, 0, 0 }, { 0.00146959, 0.00363953, 0.5, 0 }, { 0, 0, 0, 0 } } },
  AMBER_85(0.15),                                                                                  /* 1985 */
  AMBER_85(0.3) };                                                                                 /* 1986 and every year that is no mode */
typedef struct {
  rk_dl d; float t[3], inc[3]; double drift, at[3], sm[3], lo[3], bd[3], f6, q6, spread;
  rk_c1 hp[3], tone[3][2]; const amber_mode *m; int which, on, bright, placed, fresh, clear, lossy;
} amber_st;
RK_FITS(amber_st);
static float amber_wave75[1025];
/* the 1975 triangle through 3.9 kOhm into two diodes (one each way) and 1 kOhm to ground: the voltage across them */
static double amber_diodes(double p) {
  double lo = -2, hi = 2;
  for (int i = 0; i < 60; i++) {
    double m = 0.5 * (lo + hi), f = 2.22e-7 * (exp(m / 0.04125) - 1) - 2.27e-7 * (exp(-m / 0.04175) - 1) + m * (1 / 3900.0 + 0.001) - p / 3900.0;
    if (f > 0) hi = m; else lo = m;
  }
  return 0.5 * (lo + hi);
}
static void amber_tables(void) {
  static int done;
  if (done) return;
  double a = amber_diodes(-4.31), b = amber_diodes(3.89);
  for (int i = 0; i <= 1024; i++) {
    double t = (i & 1023) / 1024.0, tri = t < 0.5 ? 2 * t : 2 - 2 * t;
    amber_wave75[i] = (float)((amber_diodes(8.2 * tri - 4.31) + a) / (b - a));
  }
  done = 1;
}
static inline double amber_frac(double x) { return x - floor(x); }
static double amber_w75(double t) { double x = amber_frac(t) * 1024; int i = (int)x; return amber_wave75[i] + (x - i) * (amber_wave75[i + 1] - amber_wave75[i]); }
/* one step of a turn: 32-bit, rounding down, kept to 0..1 */
static inline float amber_count(float t, float inc) {
  double s = (double)t + inc; float f = (float)s;
  if ((double)f > s) f = nextafterf(f, -1.0f);
  if (f >= 1.0f) f -= 1.0f;
  if (f < 0.0f) { s = (double)f + 1.0; f = (float)s; if ((double)f > s) f = nextafterf(f, -1.0f); }
  return f;
}
static double amber_goal(const amber_st *s, int j) {   /* seconds */
  const amber_mode *m = s->m; const amber_line *ln = &m->line[j]; double dr = s->drift;
  switch (m->law) {
  case AM_75: return ln->base + ln->k * amber_w75(s->t[j] + dr);
  case AM_81: {
    double a = 0.5 * sin(TWO_PI * (s->t[0] + dr + ln->u)) - 0.5, b = 0.5 * sin(TWO_PI * (s->t[1] + dr + ln->v)) - 0.5;
    double c = 0.050896354 * a + 0.0045833117 * b + 0.075858004;
    return ln->base + ln->k * c * c * c; }
  case AM_84: { double x = amber_frac(s->t[0] + dr + ln->u); return ln->base + ln->k * (x < 0.5 ? 2 * x : 2 - 2 * x); }
  default: return ln->base + 0.004 * (0.5 + 0.5 * sin(TWO_PI * (s->t[0] + ln->u))) + 0.0015 * (0.5 + 0.5 * sin(TWO_PI * (s->t[1] + ln->v)));
  }
}
static void amber_set(rk_place *p) {
  amber_st *s = RK_ST_OF(amber_st, p); const float *v = p->v; int yr = (int)(v[C_MODE] + 0.5f);
  int w = yr == 1975 ? 0 : yr == 1977 ? 1 : yr == 1981 ? 2 : yr == 1984 ? 3 : yr == 1985 ? 4 : 5;
  double sp = rk_clamp(v[C_SPEED] / 100.0, 0, 1), c;
  if (w != s->which || !s->m) { s->which = w; s->m = &amber_modes[w]; s->fresh = 1; s->placed = 0; }   /* a new year starts at its goals */
  for (int k = 0; k < 3; k++) {
    s->inc[k] = (float)(s->m->hz[k] * sp / p->rate);
    s->sm[k] = 1.0 - exp(-TWO_PI * (s->m->smooth[k] > 0 ? s->m->smooth[k] : 1) / p->rate);
    rk_c1_set(&s->hp[k], 4.8, p->rate);
    for (int q = 0; q < 2; q++) rk_c1_set(&s->tone[k][q], s->m->tone[q] > 0 ? s->m->tone[q] : p->rate, p->rate);
  }
  c = sin(TWO_PI * 4500.0 / p->rate); c = 1.41421 * c * c / 6; s->f6 = sin(TWO_PI * 4500.0 / p->rate) - c; s->q6 = 1.41421 - c;
  s->spread = rk_clamp(v[C_SPREAD] / 100.0, 0, 1); s->on = v[C_POWER] > 0.5f; s->bright = v[C_BRIGHT] > 0.5f;
  s->lossy = s->m->lossy && sp == 0;
}
static void amber_quiet(amber_st *s) {
  memset(s->d.b, 0, sizeof(float) * (size_t)s->d.n);
  for (int k = 0; k < 3; k++) { s->lo[k] = s->bd[k] = 0; s->hp[k].s = s->tone[k][0].s = s->tone[k][1].s = 0; }
}
static void amber_start(rk_place *p) {
  amber_st *s = RK_ST_OF(amber_st, p); amber_tables(); line_take(p, &s->d, 0.02); s->m = NULL; s->placed = 0; s->clear = 0; amber_set(p);
}
static void amber_run(rk_place *p, float *l, float *r, int n) {
  amber_st *s = RK_ST_OF(amber_st, p); const amber_mode *m = s->m;
  if (!s->on) { if (!s->clear) amber_quiet(s); s->clear = 1; return; }
  s->clear = 0;
  if (p->jumped || !s->placed) {   /* the turns count from the song's start */
    double t = p->bpm > 0 ? p->beat * 60.0 / p->bpm : 0; long to = t > 0 ? lround(t * p->rate) : 0;
    for (int k = 0; k < 3; k++) s->t[k] = 0;
    s->drift = 0;
    if (to < (1L << 22)) { for (long i = 0; i < to; i++) for (int k = 0; k < 3; k++) s->t[k] = amber_count(s->t[k], s->inc[k]); }
    else for (int k = 0; k < 3; k++) s->t[k] = (float)amber_frac((double)s->inc[k] * to);
    if (s->lossy) s->drift = -2.9802322387695312e-8 * (double)to;
    s->placed = 1;
  }
  for (int i = 0; i < n; i++) {
    double wl = 0, wr = 0;
    for (int k = 0; k < 3; k++) s->t[k] = amber_count(s->t[k], s->inc[k]);
    if (s->lossy) { s->drift -= 2.9802322387695312e-8; if (s->drift < -1) s->drift += 1; }
    for (int j = 0; j < m->n; j++) {
      double goal = amber_goal(s, j) * p->rate, y, l_share;
      if (s->fresh) s->at[j] = goal; else s->at[j] += s->sm[j] * (goal - s->at[j]);
      y = rk_dl_lag(&s->d, s->at[j]);
      { double h = y - s->hp[j].s; s->hp[j].s += s->hp[j].a * h; y = h; }   /* the high-pass hears its state before the step */
      if (!s->bright) { y = rk_c1_lp(&s->tone[j][0], y); if (m->tone[1] > 0) y = rk_c1_lp(&s->tone[j][1], y); }
      s->lo[j] += s->f6 * s->bd[j]; s->bd[j] += s->f6 * (y - s->lo[j] - s->q6 * s->bd[j]); y = s->lo[j];
      l_share = 0.5 + 0.5 * m->side[j] * s->spread;
      wl += l_share * y; wr += (1 - l_share) * y;
    }
    s->fresh = 0;
    rk_dl_put(&s->d, (float)(0.5 * m->g * (l[i] + r[i]) + m->back * (wl + wr) + RK_TINY));
    l[i] = (float)wl; r[i] = (float)wr;
  }
}
const rk_fx rk_fx_amberchorus = { "Amber Chorus", "VChorusAmber", amber_ctl, C_N, amber_start, amber_set, amber_run, 0 };

/* ================================================================= Chorus ==================================== */
/* As the code reader read it (rack-q1 statements 16 and 17; its model nulls the sines at -85 to -104 dB), which is the
 * law we had measured on saw edges (straight glides to new goals every three turns, the sine on the song's clock):
 *   - one mono line, (L + R) / 2, read by Lagrange's cubic at four delays of 1323 - x_i d frames (88.2 kHz: 15 ms);
 *     d = 1323 Depth^3 through a one-pole of step 2 pi / 88200 (1 Hz), from 0 at the start;
 *   - x1 = P1 + sin / 2, x2 = P2 + cos / 2, x3 = P3 - cos / 2, x4 = P4 - sin / 2, held to -1.99 .. 0.99, the sine's
 *     turn counted at Freq from the song's start, stepped before use;
 *   - P glide straight to goals: at a start 4 draws of the original's random counter are the goals and the next 4 where
 *     the P begin; a second count at a third of the turn's step draws 4 new goals each time it reaches 1, and each
 *     frame P goes (step / 3)(goal - where it was at the draw or at Freq's last move). The counter is never started again: two starts had
 *     gone before the lab's takes, so their stream begins at draw 16 (here too: any start would do in an app);
 *   - A = y1 + 0.75 y2 + 0.25 y3, B = y4 + 0.75 y3 + 0.25 y2, s = (1 - Spread) / 2: wet left = (s B + (1 - s) A + L) / 2,
 *     wet right = (s A + (1 - s) B + R) / 2.
 * Every count is in 32-bit numbers that round down. */
enum { H_WET, H_FREQ, H_DEPTH, H_SPREAD, H_N };
static const rk_ctl chorus_ctl[H_N] = { WET, { "Freq", RK_HZ, RT_LIN, 0, 5, 1, NULL }, PCT("Depth", 50), PCT("Spread", 100) };
#ifndef CH_DRAW0
#define CH_DRAW0 16
#endif
#ifndef CH_EARLY
#define CH_EARLY 0      /* frames before the song's start that the counts begin (as BitCrusher's and DirtyDAC's) */
#endif
typedef struct {
  rk_dl d; float t, inc, c2, dep, dep_to, P[4], goal[4], from[4], pinc[4]; double spread, frames; uint32_t x; int placed;
} chorus_st;
RK_FITS(chorus_st);
static inline double ch_draw(uint32_t *x) { double d = (double)(*x >> 9) / 4194304.0 - 1.0; *x = *x * 196314163u + 907633515u; return d; }
/* each P's step to its goal, from where it is, at a third of the turn's step, when a goal is drawn and when Freq
   changes; not over what is left of the count (rack-q11, statement 3): after a move in mid-count a P does not reach
   its goal by the next draw, and the next goal is aimed at from where it stands */
static void ch_aim(chorus_st *s) {
  for (int k = 0; k < 4; k++) s->pinc[k] = rk_down32((double)s->inc / 3.0 * (s->goal[k] - s->P[k]));
}
static void chorus_set(rk_place *p) {
  chorus_st *s = RK_ST_OF(chorus_st, p); double dp = rk_clamp(p->v[H_DEPTH] / 100.0, 0, 1);
  float inc = rk_down32(rk_clamp(p->v[H_FREQ], 0.001, 20) / p->rate);
  s->spread = rk_clamp(p->v[H_SPREAD] / 100.0, 0, 1); s->dep_to = rk_down32(1323.0 * p->rate / 88200.0 * dp * dp * dp);
  if (inc != s->inc) { s->inc = inc; if (s->placed) ch_aim(s); }
}
static void chorus_begin(chorus_st *s) {   /* a start: the counts from nought, 4 goals and 4 places drawn */
  s->x = 4277009102u;
  for (int i = 0; i < CH_DRAW0; i++) ch_draw(&s->x);
  for (int k = 0; k < 4; k++) s->goal[k] = (float)ch_draw(&s->x);
  for (int k = 0; k < 4; k++) s->P[k] = (float)ch_draw(&s->x);
  s->t = 0; s->c2 = 0; s->dep = 0; ch_aim(s);
}
/* one frame of the counts: the turn, the goals' count, the glides and Depth's one-pole */
static inline void ch_step(chorus_st *s, double a) {
  s->t = rk_down32((double)s->t + s->inc); if (s->t >= 1.0f) s->t -= 1.0f;
  s->c2 = rk_down32((double)s->c2 + s->inc / 3.0);
  if (s->c2 >= 1.0f) {
    s->c2 -= 1.0f;
    for (int k = 0; k < 4; k++) s->goal[k] = (float)ch_draw(&s->x);
    ch_aim(s);
  }
  for (int k = 0; k < 4; k++) s->P[k] = rk_down32((double)s->P[k] + s->pinc[k]);
  s->dep = rk_down32((double)s->dep + rk_down32(a * ((double)s->dep_to - s->dep)));
}
static void chorus_start(rk_place *p) { chorus_st *s = RK_ST_OF(chorus_st, p); line_take(p, &s->d, 0.05); s->placed = 0; s->inc = -1; chorus_set(p); }
static void chorus_run(rk_place *p, float *l, float *r, int n) {
  chorus_st *s = RK_ST_OF(chorus_st, p); double a = TWO_PI / p->rate, mid = 1323.0 * p->rate / 88200.0, sp = 0.5 - 0.5 * s->spread;
  if (p->jumped || !s->placed) {   /* everything counts from the song's start */
    double t = p->bpm > 0 ? p->beat * 60.0 / p->bpm : 0; long to = (t > 0 ? lround(t * p->rate) : 0) + CH_EARLY;
    chorus_begin(s); s->placed = 1;
    if (to > (1L << 24)) to = 1L << 24;
    for (long i = 0; i < to; i++) ch_step(s, a);
  }
  for (int i = 0; i < n; i++) {
    double sn, cs, y[4], A, B, x[4];
    ch_step(s, a);
    sn = sin(TWO_PI * s->t); cs = cos(TWO_PI * s->t);
    x[0] = s->P[0] + 0.5 * sn; x[1] = s->P[1] + 0.5 * cs; x[2] = s->P[2] - 0.5 * cs; x[3] = s->P[3] - 0.5 * sn;
    for (int k = 0; k < 4; k++) y[k] = rk_dl_lag(&s->d, mid - rk_clamp(x[k], -1.99, 0.99) * s->dep);
    A = y[0] + 0.75 * y[1] + 0.25 * y[2]; B = y[3] + 0.75 * y[2] + 0.25 * y[1];
    rk_dl_put(&s->d, 0.5f * (l[i] + r[i]));
    { double L = l[i], R = r[i]; l[i] = (float)(0.5 * (sp * B + (1 - sp) * A + L)); r[i] = (float)(0.5 * (sp * A + (1 - sp) * B + R)); }
  }
}
const rk_fx rk_fx_chorus = { "Chorus", "VChorusS", chorus_ctl, H_N, chorus_start, chorus_set, chorus_run, 0 };

/* ================================================================= Flanger =================================== */
/* A line for each side, each coming round on itself. Read by the code reader from Studio Player 1.4.1 (rack-q6,
 * statements 1 to 3; our own saw-edge measurements of 22 Dec had the shape: a smoothed cosine, k falling with
 * Feedback), all 36 takes at -57.7 dB or better in their model:
 *   p counts turns at min(5, Freq) a second from the effect's making, in 32-bit numbers that round down; each side's
 *   goal is (0.5 + 0.5 cos(2 pi (p + Phase / 360 on the right))) x Depth x 10 ms + Pos (at most 10 ms), and its delay
 *   d goes a = min(1, 8 Freq / rate) of the way there each frame, also in 32 bits rounding down (which holds d a few
 *   frames short at low Freq: rounding to nearest makes another flanger), and at the start of every second block it
 *   drops to the next smaller 32-bit number (as DirtyDelay's swing, rack-q7: the reader's "loses its last bit"). The line is read d + 2 frames back with Lagrange's cubic, before the frame is written.
 *   Into the line goes w = v less its own one-pole low pass at 40 Hz, v = knee(g y + k x): y what was read (turned over
 *   in Mode -ve), g the quick root of Feedback and k that of 1 - 0.95 sqrt(Feedback) (our measured k to 0.003).
 *   Wet = 0.5 (own y + other y of the other side + w of two frames ago): own = 0.5 + Spread / 2, other = 0.5 - Spread / 2.
 * x is the input times the inner unit, the output over it again. */
enum { L_WET, L_FREQ, L_DEPTH, L_POS, L_FB, L_SPREAD, L_PHASE, L_MODE, L_N };
static const rk_ctl flanger_ctl[L_N] = { WET, { "Freq", RK_HZ, RT_LIN, 0, 5, 0.5f, NULL }, PCT("Depth", 50), { "Pos", RK_MS, RT_LIN, 0, 10, 1, NULL }, PCT("Feedback", 40),
  PCT("Spread", 0), { "Phase", RK_DEG, RT_LIN, 0, 360, 180, NULL }, { "Mode", RK_ENUM, RT_STEP, 0, 1, 0, "+ve\0-ve\0" } };
#ifndef FL_UNIT
#define FL_UNIT 0.98387
#endif
#ifndef FL_LOSE
#define FL_LOSE 1        /* d drops to the next smaller 32-bit number at the start of blocks 0, 2, 4 ... (worst take -49.9 -> -57.2) */
#endif
#ifndef FL_STEP_FIRST
#define FL_STEP_FIRST 1  /* p steps before the goal is worked out */
#endif
typedef struct { rk_dl d[2]; double g, k, own, other, sign, lc, s[2], w1[2], w2[2]; float p, inc, dd[2], shift, a, depth, pos;
  long at, next, blocks; int block; } flanger_st;
RK_FITS(flanger_st);
static void flanger_set(rk_place *p) {
  flanger_st *s = RK_ST_OF(flanger_st, p); const float *v = p->v; double sp = rk_clamp(v[L_SPREAD] / 100.0, 0, 1), fb = rk_clamp(v[L_FB] / 100.0, 0, 1), f;
  f = rk_clamp(v[L_FREQ], 0, 5);
  s->inc = (float)(f / p->rate); s->a = (float)rk_clamp(8.0 * f / p->rate, 0, 1);
  s->depth = (float)(rk_clamp(v[L_DEPTH] / 100.0, 0, 1) * 0.01 * p->rate); s->pos = (float)(rk_clamp(v[L_POS] / 1000.0, 0, 0.01) * p->rate);
  s->g = rk_qroot((float)fb); s->k = rk_qroot((float)(1.0 - 0.95 * sqrt(fb)));   /* a true root inside (the table: k 0.3140 at 90 %) */
  s->own = 0.5 + 0.5 * sp; s->other = 0.5 - 0.5 * sp;
  s->shift = (float)(rk_clamp(v[L_PHASE], 0, 360) / 360.0); s->sign = v[L_MODE] > 0.5f ? -1.0 : 1.0;
  s->lc = 2.0 * RK_PI * 40.0 / p->rate;
}
static void flanger_start(rk_place *p) {
  flanger_st *s = RK_ST_OF(flanger_st, p);
  for (int c = 0; c < 2; c++) { line_take(p, &s->d[c], 0.025); s->s[c] = s->w1[c] = s->w2[c] = 0; s->dd[c] = 0; }
  s->p = 0; s->at = s->next = 0; s->blocks = 0; s->block = (int)lround(64.0 * p->rate / 88200.0); if (s->block < 1) s->block = 1;
  flanger_set(p);
}
static void flanger_run(rk_place *p, float *l, float *r, int n) {
  flanger_st *s = RK_ST_OF(flanger_st, p); float *io[2] = { l, r };
  for (int i = 0; i < n; i++) {
    double x[2], y[2];
    if (s->at == s->next) {
      s->next = rk_block_end(p, s->at, i, s->block);
      if (FL_LOSE && !(s->blocks & 1)) for (int c = 0; c < 2; c++) s->dd[c] = nextafterf(s->dd[c], -INFINITY);
      s->blocks++;
    }
    s->at++;
    if (FL_STEP_FIRST) { float q = rk_down32((double)s->p + s->inc); if (q >= 1.0f) q = rk_down32((double)q - 1.0); s->p = q; }
    for (int c = 0; c < 2; c++) {
      double goal = (0.5 + 0.5 * cos(TWO_PI * ((double)s->p + (c ? s->shift : 0.0f)))) * s->depth + s->pos;
      s->dd[c] = rk_down32((double)s->dd[c] + (double)s->a * (goal - (double)s->dd[c]));
      x[c] = FL_UNIT * io[c][i];
      y[c] = s->sign * rk_dl_lag(&s->d[c], (double)s->dd[c] + 2.0);
    }
    if (!FL_STEP_FIRST) { float q = rk_down32((double)s->p + s->inc); if (q >= 1.0f) q = rk_down32((double)q - 1.0); s->p = q; }
    for (int c = 0; c < 2; c++) {
      double v = rk_knee(s->g * y[c] + s->k * x[c]), w = v - s->s[c], o;
      s->s[c] += s->lc * w;
      rk_dl_put(&s->d[c], (float)(w + RK_TINY));
      o = 0.5 * (s->own * y[c] + s->other * y[1 - c] + s->w2[c]);
      s->w2[c] = s->w1[c]; s->w1[c] = w;
      io[c][i] = (float)(o / FL_UNIT);
    }
  }
}
const rk_fx rk_fx_flanger = { "Flanger", "VFlangerS", flanger_ctl, L_N, flanger_start, flanger_set, flanger_run, 0 };

/* ================================================================= Phaser ==================================== */
/* A row of 4, 6, 8 or 12 first-order all-passes sharing one corner, swept in pitch by a wave, what leaves the row
 * coming back to its head (the textbook phaser: J. O. Smith, "Physical Audio Signal Processing", "Phasing with
 * First-Order Allpass Filters"). As the lab's code reader read it (rack-q9, statements 6 to 8; -60.5 dB at the median
 * of 50 takes in its model, -99 below 18 kHz): each stage z += g (-u - u' - z), out = u + z, with g = 1 - exp(-2 pi f /
 * rate). The loop: v = knee(q Res fb + q x), q the mode's sign, so the sign goes on the way in and on Res, not on the
 * way out; v through the row is y, then fb = y - lp and lp += 0.1 g fb: the loop is a frame late and its low cut sits
 * at about a tenth of the corner and moves with it. The wave, once a block at its start: its place goes on by the
 * block's frames times Rate, from 0 at the making (never set by a note or the song), a triangle; f = C4 x 2^(Pitch /
 * 12 + Depth / 12 x tri) through the original's cubic 2^x, the right side Phase further on, and g goes to its new
 * value in a straight line over the block (so the corner is a block late). Rate's note lengths go through the same
 * chooser of plain, dotted and triplet notes as Delay's Time. Rate's way falls, straight in the log from 16 notes to
 * 1/128 (measured on a macro that moves it: Studio's sweeps at 1, 2.67, 6 and 16 Hz are 1/2, 3/16, 1/12 and 1/32 at
 * 120 BPM), and a knob halfway between two notes takes the one that exact numbers take (the longer). */
enum { R_WET, R_MODE, R_PITCH, R_RES, R_DEPTH, R_RATE, R_SYNC, R_PHASE, R_N };
static const rk_ctl phaser_ctl[R_N] = { WET, { "Mode", RK_ENUM, RT_STEP, 0, 7, 4, "P4-\0P4+\0P6-\0P6+\0P8-\0P8+\0P12-\0P12+\0" }, { "Pitch", RK_ST, RT_LIN, -48, 72, 24, NULL },
  { "Res", RK_PCT, RT_LIN, 0, 110, 0, NULL }, { "Depth", RK_ST, RT_LIN, 0, 48, 0, NULL }, { "Rate", RK_NOTE, RT_LOG, 16, 1.f / 128, 1, NULL }, { "Sync", RK_ENUM, RT_STEP, 0, 1, 0, "Beats\0Freq\0" },
  { "Phase", RK_DEG, RT_LIN, 0, 360, 0, NULL } };
#ifndef PH_UNIT
#define PH_UNIT 0.98387  /* the original's inner unit (rack-q1, statement 8) */
#endif
#ifndef PH_RES
#define PH_RES 1.0       /* Res as the loop's gain: its percent over 100 */
#endif
typedef struct { double u1[2][12], z[2][12], fb[2], lp[2], g[2], gs[2], pitch, depth, off, res, q, hz; float ph; long at, next; int block, stages, fresh; } phaser_st;
RK_FITS(phaser_st);
/* the chooser of plain, dotted and triplet notes (rack-q9, statements 1 and 8): v = log2 of a length in quarters */
static double rk_chosen(double v) { double n, m; v = nearbyint(v * 1e4) / 1e4; n = floor(0.5 - v); m = floor(3 * (-v - n) + 0.5);   /* a tie as exact numbers have it (a knob between two notes) */ return rk_pow2(-n - 0.41503751 * m); }
static double phaser_g(const phaser_st *s, double ph, double rate) {
  double tri = ph < 0.5 ? 4 * ph - 1 : 3 - 4 * ph, f = RK_C4 * rk_pow2(s->pitch / 12.0 + s->depth / 12.0 * tri), g = 1.0 - exp(-2 * RK_PI * f / rate);
  return g > 1 ? 1 : g;
}
static void phaser_aim(phaser_st *s, double rate, int m) {
  for (int c = 0; c < 2; c++) { double q = (double)s->ph + (c ? s->off : 0.0), to; q -= floor(q); to = phaser_g(s, q, rate);
    if (s->fresh) s->g[c] = to;
    s->gs[c] = (to - s->g[c]) / m; }
  s->fresh = 0;
}
static void phaser_set(rk_place *p) {
  phaser_st *s = RK_ST_OF(phaser_st, p); const float *v = p->v; int mode = (int)(v[R_MODE] + 0.5f);
  static const int stages[4] = { 4, 6, 8, 12 };
  double quarters = 4.0 * (v[R_RATE] > 0 ? v[R_RATE] : 1), lv = -log2(quarters);
  if (mode < 0) mode = 0;
  if (mode > 7) mode = 7;
  s->stages = stages[mode / 2]; s->q = mode & 1 ? 1.0 : -1.0; s->res = PH_RES * rk_clamp(v[R_RES] / 100.0, 0, 1.1);
  s->pitch = rk_clamp(v[R_PITCH], -48, 72); s->depth = rk_clamp(v[R_DEPTH], 0, 48); s->off = rk_clamp(v[R_PHASE], 0, 360) / 360.0;
  s->hz = v[R_SYNC] > 0.5f ? rk_pow2(lv + 1) : (p->bpm > 0 ? p->bpm : 120) / 60.0 * rk_chosen(lv);
}
static void phaser_start(rk_place *p) {
  phaser_st *s = RK_ST_OF(phaser_st, p);
  memset(s->u1, 0, sizeof s->u1); memset(s->z, 0, sizeof s->z); s->fb[0] = s->fb[1] = s->lp[0] = s->lp[1] = 0;
  s->ph = 0; s->at = s->next = 0; s->fresh = 1; s->block = (int)lround(64.0 * p->rate / 88200.0); if (s->block < 1) s->block = 1;
  phaser_set(p);
}
static void phaser_run(rk_place *p, float *l, float *r, int n) {
  phaser_st *s = RK_ST_OF(phaser_st, p); float *io[2] = { l, r };
  for (int i = 0; i < n; i++) {
    if (s->at == s->next) {                             /* a new block: the wave goes on by its frames, the corner aims there */
      int m; s->next = rk_block_end(p, s->at, i, s->block); m = (int)(s->next - s->at);
      s->ph = rk_down32((double)s->ph + m * s->hz / p->rate); if (s->ph > 1.0f) s->ph -= 1.0f;
      phaser_aim(s, p->rate, m);
    }
    s->at++;
    for (int c = 0; c < 2; c++) {
      double g = (s->g[c] += s->gs[c]), u = rk_knee(s->q * s->res * s->fb[c] + s->q * PH_UNIT * io[c][i]);
      for (int k = 0; k < s->stages; k++) { double z = s->z[c][k] + g * (-u - s->u1[c][k] - s->z[c][k]); s->z[c][k] = z; s->u1[c][k] = u; u = u + z; }
      s->fb[c] = u - s->lp[c]; s->lp[c] += 0.1 * g * s->fb[c];
      io[c][i] = (float)(u / PH_UNIT);
    }
  }
}
const rk_fx rk_fx_phaser = { "Phaser", "VPhaser12", phaser_ctl, R_N, phaser_start, phaser_set, phaser_run, 0 };

/* ================================================================= PhaseArray ================================ */
/* Four sine waves whose phase the input pushes about (manual), as the code reader read it (trio-lab rack-q5,
 * statements 6 to 9; its model nulls at -69 dB or better on 15 of 16 takes): each at its own place from Pitch by
 * Mode and Spread, pushed by one side's input, the four shared out by Stack and Width, all as loud as a follower of
 * the input with fixed times (the Attack, Release and DepthComp controls reach nothing). The places start at 0 when
 * the effect is made and count in 32-bit numbers that round down, steps worked out the same way. */
enum { A_WET, A_PITCH, A_MODE, A_STACK, A_WIDTH, A_SPREAD, A_ATTACK, A_RELEASE, A_DEPTH, A_COMP, A_N };
static const rk_ctl phasearray_ctl[A_N] = { WET, { "Pitch", RK_ST, RT_LIN, -36, 36, -12, NULL }, { "Mode", RK_ENUM, RT_STEP, 0, 2, 0, "A\0B\0C\0" }, { "Stack", RK_NUM, RT_LIN, 1, 4, 2.5f, NULL },
  PCT("Width", 50), PCT("Spread", 0), { "Attack", RK_MS, RT_LIN, 1, 100, 1, NULL }, { "Release", RK_MS, RT_LIN, 10, 1000, 10, NULL }, PCT("Depth", 0), PCT("DepthComp", 0) };
#define PA_UNIT 0.98387
#ifndef PA_POW2
#define PA_POW2 exp2      /* a true power of two here (the cubic one leaves Spread 50 % at -23 dB, this -69) */
#endif
#ifndef PA_ROOT
#define PA_ROOT rk_qroot   /* the original's quick root: against a true one it is heard at Stack 2.5 and 4 (the reader) */
#endif
typedef struct { float ph[4], inc[4]; double amp[4], gl[4], gr[4], depth, e, up, down; } parray_st;
RK_FITS(parray_st);
/* the original's sine of a place t (turns): to -0.5..0.5, folded at a quarter, 2.6 (z - z^3) with z = 2.32 t */
static inline double pa_sine(double t) {
  double z;
  t -= floor(t + 0.5);
  if (t > 0.25) t = 0.5 - t; else if (t < -0.25) t = -0.5 - t;
  z = 2.32 * t; return 2.6 * (z - z * z * z);
}
static void parray_set(rk_place *p) {
  parray_st *s = RK_ST_OF(parray_st, p); const float *v = p->v; int mode = (int)(v[A_MODE] + 0.5f);
  double stack = rk_clamp(v[A_STACK], 1, 4), sp = rk_clamp(v[A_SPREAD] / 100.0, 0, 1), W = rk_clamp(v[A_WIDTH] / 100.0, 0, 1), d = rk_clamp(v[A_DEPTH] / 100.0, 0, 1);
  double S = sp * sp * sp, off[4], root = PA_ROOT((float)stack), right[4] = { 0.5, 0.5 + 0.4 * W, 0.5 - 0.5 * W, 0.5 + 0.15 * W };
  float step = rk_down32(1.0 / p->rate);
  if (mode < 0) mode = 0;
  if (mode > 2) mode = 2;
  off[0] = 0;
  if (mode == 0) { off[1] = -S; off[2] = S; off[3] = -S / 2; }
  else if (mode == 1) { off[1] = 1.0 / 12 - S < 0 ? 1.0 / 12 - S : 0; off[2] = S; off[3] = S / 12 + S / 2; }
  else { off[1] = S - 1.0 / 12 > 0 ? S - 1.0 / 12 : 0; off[2] = -S; off[3] = S / 12 - S / 2; }
  for (int k = 0; k < 4; k++) {
    s->inc[k] = rk_down32((double)rk_down32((double)step * PA_POW2(v[A_PITCH] / 12.0 + off[k])) * 261.6256);
    s->amp[k] = rk_clamp(stack - k, 0, 1) / root / PA_UNIT;
    s->gr[k] = right[k]; s->gl[k] = 1 - right[k];
  }
  s->depth = 8 * d * d * d;
  s->up = pow(0.01, 1.0 / (2.96e-3 * p->rate)); s->down = pow(0.01, 1.0 / (15.6e-3 * p->rate));
}
static void parray_start(rk_place *p) {
  parray_st *s = RK_ST_OF(parray_st, p);
  for (int k = 0; k < 4; k++) s->ph[k] = 0;
  s->e = 0; parray_set(p);
}
static void parray_run(rk_place *p, float *l, float *r, int n) {
  parray_st *s = RK_ST_OF(parray_st, p);
  for (int i = 0; i < n; i++) {
    double x[2] = { PA_UNIT * l[i], PA_UNIT * r[i] }, z = fabs(x[0]) + fabs(x[1]), a = 0, b = 0;
    s->e = z + (s->e - z) * (z > s->e ? s->up : s->down);
    for (int k = 0; k < 4; k++) {
      double y;
      s->ph[k] = rk_down32((double)s->ph[k] + s->inc[k]);
      if (s->ph[k] >= 1.0f) s->ph[k] = rk_down32((double)s->ph[k] - 1.0);
      if (s->amp[k] <= 0) continue;
      y = s->amp[k] * pa_sine(s->ph[k] + s->depth * x[k & 1]);        /* 1 and 3 pushed by the left, 2 and 4 by the right */
      a += s->gl[k] * y; b += s->gr[k] * y;
    }
    l[i] = (float)(2 * s->e * a); r[i] = (float)(2 * s->e * b);
  }
}
const rk_fx rk_fx_phasearray = { "PhaseArray", "VPhaseArray", phasearray_ctl, A_N, parray_start, parray_set, parray_run, 0 };

/* Where RingMod's wave stands (rack-q11, statements 1 and 2; rack-q12, statements 1 to 4): it is placed once, when the
 * effect is made, at the first draw of the original's random counter put on 0..1 (0.99582), and a new place is drawn
 * only when Mode changes; the song never sets it, nor does a move of Pitch. Each frame it goes on by its step, in a
 * 32-bit number that rounds down, and loses 1 on reaching 1. Pitch is worked in octaves from its place p on the way
 * (its own place plus each slot's depth x value): down(down(12 p) - 6); the step's goal is the cubic power of two of
 * that in 32 bits rounding down, times C4 and 1 / 88200 each rounded down to 32 bits, held to 0..0.5. The step glides
 * to it in a straight line over each of the effect's own blocks: at a block's start the change per frame is (goal -
 * step) / its frames, rounded down, and each frame adds it to the step (rounding down) before the step goes to the
 * place. The glide has no end (rack-q13, statements 1 and 2): d = down(down(goal - step) x down(1 / n)) at every
 * block's start, step = down(step + d) in every frame, and nothing hands the step its goal. Rounding down decides where
 * it rests: coming from below a d under one bit is lost, so the step stays short until a short block's larger 1 / n
 * moves it; coming from above it falls through and stands under. At rest it is 0 or 1 bit under the goal. Drive
 * glides over the block too. At the making the step is 0 and Drive's gain 1, and both climb to their goals over the
 * first block, as RingModAnalog's step does: found on the moved Pitch take (-40 -> -74 dB at every place) and the still
 * takes (-73 with nothing fitted), and confirmed by the code reader (rack-q12). */
#define RING_UNIT 0.98387   /* the original's inner unit (rack-q1, statement 8) */

/* ================================================================= FreqShift ================================= */
/* Every part of the sound moved by the same number of Hz. As the lab's code reader read it (rack-q9, statements 11 to
 * 13; all 16 takes -91 dB at the median in its model): no Hilbert pair but a shifter by filtering at twice the rate.
 * Each frame the sound is mirrored about a quarter of the rate (-x in even frames, +x in odd ones, counted from the
 * effect's making), split by two rows of first-order all-passes y = c (u - y') + u' that together make a half-band
 * low-pass (row A this frame, row B the frame before), each half rung by the wave sin + cos (an eighth of a turn) at
 * its own place, and put back together through the same rows again. The half-band is not steep (4.7 dB at 200 Hz over
 * its edge, 29.7 at 2 kHz), so low notes leave a mirror image: part of the original's sound. The wave's step is
 * worked out in 32-bit numbers that round down (C4 too: 261.62555, rack-q11 statement 5), and the place counts the same way from 0 at the making: the shift
 * moves in grains of about 5 mHz, which is the few mHz the takes showed. Amp is the cube way (rack-q8), its gain in a
 * straight line over the block; the pitch steps at the block's start. */
enum { S_WET, S_PITCH, S_AMP, S_N };
static const rk_ctl freqshift_ctl[S_N] = { WET, { "Pitch", RK_ST, RT_LIN, -36, 36, 0, NULL }, { "Amp", RK_DB, RT_CUBE, RK_OFF_DB, 18.0618f, 0, NULL } };
static const double shift_a[4] = { 0.0457281, 0.332501, 0.663202, 0.933856 }, shift_b[3] = { 0.168088, 0.504486, 0.803781 };
typedef struct { double m[4][8][2], prev; } shift_side;     /* rows A, B, A', B': each stage's input and output before */
typedef struct { shift_side sd[2]; rk_ramp amp; float ph, step; double amp_to; long t; } shift_st;
RK_FITS(shift_st);
static inline double shift_row(const double *c, int n, double (*m)[2], double u) {
  for (int k = 0; k < n; k++) { double y = c[k] * (u - m[k][1]) + m[k][0]; m[k][0] = u; m[k][1] = y; u = y; }
  return u;
}
static inline double shift_wave(double q) { q -= floor(q); return sin(TWO_PI * q) + cos(TWO_PI * q); }
static void shift_set(rk_place *p) {
  shift_st *s = RK_ST_OF(shift_st, p); double st = rk_clamp(p->v[S_PITCH], -36, 36);
  double u = rk_down32(rk_down32((double)rk_down32(rk_pow2_32(st / 12.0) - 1.0) * (double)rk_down32(RK_C4)) * (double)rk_down32(1.0 / p->rate));
  s->step = (float)rk_clamp(rk_down32(u + 0.5), 0, 1);
  s->amp_to = rk_lin(p->v[S_AMP]);
}
static void shift_start(rk_place *p) {
  shift_st *s = RK_ST_OF(shift_st, p); memset(s->sd, 0, sizeof s->sd); s->ph = 0; s->t = 0;
  shift_set(p); s->amp.now = s->amp_to;
}
static void shift_run(rk_place *p, float *l, float *r, int n) {
  shift_st *s = RK_ST_OF(shift_st, p); float *io[2] = { l, r };
  rk_ramp_to(&s->amp, s->amp_to, n);
  for (int i = 0; i < n; i++) {
    double g = rk_ramp_next(&s->amp), half = 0.5 * (double)s->step, wa, wb;
    s->ph = rk_down32((double)s->ph + s->step); if (s->ph >= 1.0f) s->ph -= 1.0f;   /* counted before it is used */
    wa = shift_wave((double)s->ph + half); wb = shift_wave((double)s->ph);
    for (int c = 0; c < 2; c++) {
      shift_side *d = &s->sd[c]; double x = io[c][i], m = (s->t & 1) ? x : -x, a, b;
      a = shift_row(shift_a, 4, d->m[0], m); b = shift_row(shift_b, 3, d->m[1], d->prev); d->prev = m;
      io[c][i] = (float)(g * 0.5 * (shift_row(shift_a, 4, d->m[2], a * wa) + shift_row(shift_b, 3, d->m[3], b * wb)));
    }
    s->t++;
  }
}
const rk_fx rk_fx_freqshift = { "FreqShift", "VFreqShifterS", freqshift_ctl, S_N, shift_start, shift_set, shift_run, 0 };

/* ================================================================= RingMod =================================== */
/* The input times a wave of its own. Measured: Pitch "+0 st" is C4, and the wave is at 0.5 (six takes: y = 0.5 sin x
 * tanh(input)). LAW: the other shapes' levels, Drive's curve, the noises. */
enum { M_WET, M_DRIVE, M_MODE, M_PITCH, M_N };
static const rk_ctl ringmod_ctl[M_N] = { WET, { "Drive", RK_DB, RT_CUBE, RK_OFF_DB, 28.6273f, 0, NULL }, { "Mode", RK_ENUM, RT_STEP, 0, 6, 0, "Sin\0Tri\0Saw\0Sqr\0Par\0White\0Pink\0" },
  { "Pitch", RK_ST, RT_LIN, -72, 72, 0, NULL } };
typedef struct {
  float ph, step, d, goal; double drive, ddrive, drive_to; long at, next; int block, mode, placed; uint32_t x; unsigned seed; double pink[3];
  float q, t, m, line[4]; int sg, li;                    /* Tri's half-turn counter, slope, height, mean and its line of four */
} ring_st;
RK_FITS(ring_st);
static inline double noise(unsigned *seed) { *seed = *seed * 1664525u + 1013904223u; return (double)(int)(*seed) / 2147483648.0; }
static inline double shape(int mode, double ph) {
  switch (mode) {
    case 2: return 2 * ph - 1;
    case 3: return ph < 0.5 ? 1 : -1;
    case 4: { double t = 2 * ph - 1; return 1 - 2 * t * t; }             /* parabola */
    default: return sin(TWO_PI * ph);
  }
}
/* Drive's curve is the knee that FXverb and the delays use (held to -2..2, v - v^3/4 + |v| v^3/16), on the input in the
 * original's inner unit times Drive, and back out of that unit: read from the three level ramps (Drive 0, 6 and 14 dB),
 * whose ratio to the knee is within 0.0003 from u 0.2 to 2 and whose top is 1/0.98387 (a rational fit of ours had
 * 0.9963 there, and the 14 dB ramp nulled at -39 dB) */
static inline double ring_curve(double u) { return rk_knee(RING_UNIT * u) / RING_UNIT; }
static inline float ring_draw(uint32_t *x) { float f = (float)((double)(*x >> 9) / 8388608.0); *x = *x * 196314163u + 907633515u; return f; }
/* the place of the wave just chosen: the counter's next draw; Tri also runs five frames ahead at its goal's step, and a
 * wrap of q in them does not turn the slope round (the original's slip, statement 3) */
static void ring_place(ring_st *s) {
  float d = ring_draw(&s->x);
  if (s->mode == 1) {
    float a = 2.0f * s->goal;
    s->q = d; s->sg = d >= 0.5f ? 1 : -1; s->t = 0.5f * (float)s->sg; s->m = 0; s->li = 0;
    for (int k = 0; k < 4; k++) s->line[k] = a;
    for (int k = 0; k < 5; k++) { s->q = rk_down32((double)s->q + a); if (s->q >= 1.0f) s->q = rk_down32((double)s->q - 1.0); }
    s->t = rk_down32((double)s->t + (double)a * s->sg);
    s->m = rk_down32((double)rk_down32(0.1 * (double)a) * s->t);
  } else s->ph = d;
}
static void ring_set(rk_place *p) {
  ring_st *s = RK_ST_OF(ring_st, p); int mode = (int)(p->v[M_MODE] + 0.5f);
  float oct = rk_down32((double)rk_down32(12.0 * rk_clamp(p->at[M_PITCH], 0, 1)) - 6.0);   /* Pitch in octaves (statement 4) */
  double g = rk_down32(rk_down32(rk_pow2_32(oct) * (double)rk_down32(RK_C4)) * (double)rk_down32(1.0 / p->rate));
  s->goal = (float)rk_clamp(g, 0, 0.5);
  s->drive_to = rk_lin(p->v[M_DRIVE]);
  if (mode != s->mode) { s->mode = mode; if (s->placed) ring_place(s); }   /* a new Mode draws a new place */
}
static inline float ring_count(float ph, float inc) {   /* one step of the wave's counter: a 32-bit float that rounds down */
  float f = rk_down32((double)ph + inc);
  if (f >= 1.0f) f = rk_down32((double)f - 1.0);
  return f;
}
static void ring_start(rk_place *p) {
  ring_st *s = RK_ST_OF(ring_st, p);
  s->seed = 22222u; s->placed = 0; s->mode = -1; s->x = RK_DRAW_SEED;
  s->at = s->next = 0; s->block = (int)lround(64.0 * p->rate / 88200.0); if (s->block < 1) s->block = 1;
  ring_set(p); ring_place(s); s->step = 0; s->d = 0; s->drive = 1; s->ddrive = 0; s->placed = 1;
}
/* Tri, a frame (statement 2): the advance 2 i into a line of four, the height up by the one from four frames ago times the
 * slope, the half-turn counter up by the advance (a wrap turns the slope from the next frame on), the wave less a slow
 * mean, which goes up by 0.1 x that advance x the wave: all in 32 bits rounding down. It swings 0.5 each way. */
static inline double ring_tri(ring_st *s, float use) {
  float a = 2.0f * use, a4 = s->line[s->li], w; int turn = 0;
  s->line[s->li] = a; s->li = (s->li + 1) & 3;
  s->t = rk_down32((double)s->t + (double)a4 * s->sg);
  s->q = rk_down32((double)s->q + a); if (s->q >= 1.0f) { s->q = rk_down32((double)s->q - 1.0); turn = 1; }
  w = rk_down32((double)s->t - s->m);
  s->m = rk_down32((double)s->m + rk_down32((double)rk_down32(0.1 * (double)a4) * w));
  if (turn) s->sg = -s->sg;
  return w;
}
static void ring_run(rk_place *p, float *l, float *r, int n) {
  ring_st *s = RK_ST_OF(ring_st, p);
  for (int i = 0; i < n; i++) {
    double c; float use;
    if (s->at == s->next) {                             /* a new block: the step and Drive aim at their goals over it */
      int m; s->next = rk_block_end(p, s->at, i, s->block); m = (int)(s->next - s->at);
      s->d = rk_down32((double)rk_down32((double)s->goal - s->step) * (double)rk_down32(1.0 / m)); s->ddrive = (s->drive_to - s->drive) / m;
    }
    s->at++;
    use = s->step = rk_down32((double)s->step + s->d);   /* no end: the same sum in every block, for good (rack-q13) */
    s->ph = ring_count(s->ph, use);
    s->drive += s->ddrive;
    if (s->mode == 1) c = 2.0 * ring_tri(s, use);
    else if (s->mode == 5) c = noise(&s->seed);
    else if (s->mode == 6) {                             /* white through three one-poles: Paul Kellet's economy pink */
      double w = noise(&s->seed);
      s->pink[0] = 0.99765 * s->pink[0] + w * 0.0990460; s->pink[1] = 0.96300 * s->pink[1] + w * 0.2965164; s->pink[2] = 0.57000 * s->pink[2] + w * 1.0526913;
      c = 0.25 * (s->pink[0] + s->pink[1] + s->pink[2] + w * 0.1848);
    } else c = shape(s->mode, s->ph);
    l[i] = (float)(0.5 * c * ring_curve(s->drive * l[i])); r[i] = (float)(0.5 * c * ring_curve(s->drive * r[i]));
  }
}
const rk_fx rk_fx_ringmod = { "RingMod", "VRingModS", ringmod_ctl, M_N, ring_start, ring_set, ring_run, 0 };

/* ================================================================= RingModAnalog ============================= */
/* The four-diode ring (J. Parker's circuit, "A Simple Digital Model of the Diode-Based Ring-Modulator", DAFx-11), as the
 * code reader read it (rack-q6, statements 7 to 9; 9 of its 10 takes at -53 to -85 dB in its model):
 *   the wave: f = 261.624 x pow2(Pitch / 12) Hz (a hair under C4, which the null hears), its turn p from 0 at the
 *   effect's making, its step climbing from 0 to f in a straight line over the first 64 frames, both in 32-bit numbers
 *   rounding down. Tri is t = 4 min(p, 1 - p) - 1 with its corners rounded over h = 4 steps (t - max(0, t - 1 + h)^2 / h
 *   + max(0, -t - 1 + h)^2 / h); Sin is s = 2.6 (z - z^3), z = 0.58 x that; Sin3 is 2 s - s^3, Sin9 its cube;
 *   the diodes: K = (Drive^3 + 0.025) / 2, c = K x wave, a = x / 8; two half curves, P(u) = 2 (q - q^2) with q = u / 2
 *   held to 0..0.5 and N(u) = 2 (q + q^2) with q held to -0.5..0; y = 16 / K (P(1 + c + max(a, 0)) + N(c - 1 + min(a, 0))
 *   - P(1 + c) - N(c - 1)): the carrier's own leak taken away, Drive the carrier's level (not a gain on the input);
 *   Tone: an RBJ high shelf at 3 f (held to 0.001..0.45 of the rate), Q 0.75, 24 x Tone dB, then pow2(-dB / 9) for a
 *   boost, pow2(-dB / 18) for a cut, 0.99467 at 0 dB.
 * Every take was Sin: Tri, Sin3 and Sin9 are read only. */
enum { N_WET, N_DRIVE, N_MODE, N_PITCH, N_TONE, N_N };
static const rk_ctl ringanalog_ctl[N_N] = { WET, PCT("Drive", 50), { "Mode", RK_ENUM, RT_STEP, 0, 3, 0, "Sin\0Tri\0Sin3\0Sin9\0" }, { "Pitch", RK_ST, RT_LIN, -72, 72, -12, NULL },
  { "Tone", RK_PCT, RT_LIN, -100, 100, 0, NULL } };
#ifndef RA_UNIT
#define RA_UNIT 0.98387
#endif
#ifndef RA_C4
#define RA_C4 261.624
#endif
typedef struct { rk_bq sh; rk_bqz z[2]; double K, make; float p, step, step_to; int g, mode, flat; } ringa_st;
RK_FITS(ringa_st);
static inline double ra_P(double u) { double q = u / 2; q = q < 0 ? 0 : q > 0.5 ? 0.5 : q; return 2 * (q - q * q); }
static inline double ra_N(double u) { double q = u / 2; q = q < -0.5 ? -0.5 : q > 0 ? 0 : q; return 2 * (q + q * q); }
static void ringa_set(rk_place *p) {
  ringa_st *s = RK_ST_OF(ringa_st, p); double tone = rk_clamp(p->v[N_TONE] / 100.0, -1, 1), dr = rk_clamp(p->v[N_DRIVE] / 100.0, 0, 1), f, db, hz;
  f = RA_C4 * rk_pow2(rk_clamp(p->v[N_PITCH], -72, 72) / 12.0);
  s->step_to = rk_down32(f / p->rate); if (s->step_to > 0.49f) s->step_to = 0.49f;
  s->K = (dr * dr * dr + 0.025) / 2; s->mode = (int)(p->v[N_MODE] + 0.5f);
  db = 24 * tone; s->flat = db == 0; hz = rk_clamp(3 * f, 0.001 * p->rate, 0.45 * p->rate);
  rk_bq_set(&s->sh, BQ_HISHELF, hz, 0.75, db, p->rate);
  s->make = db > 0 ? rk_pow2(-db / 9) : db < 0 ? rk_pow2(-db / 18) : 0.99467;
}
static void ringa_start(rk_place *p) { ringa_st *s = RK_ST_OF(ringa_st, p); memset(s->z, 0, sizeof s->z); s->p = 0; s->step = 0; s->g = 0; ringa_set(p); }
static void ringa_run(rk_place *p, float *l, float *r, int n) {
  ringa_st *s = RK_ST_OF(ringa_st, p); float *io[2] = { l, r };
  for (int i = 0; i < n; i++) {
    double t, h, w, z;
    float ph = s->p;                                   /* the place heard is the one before the step */
    if (s->g <= 64) { s->step = rk_down32((double)s->step_to * s->g / 64); s->g++; }   /* 0, f / 64, ... f */
    s->p = rk_down32((double)s->p + s->step); if (s->p >= 1.0f) s->p = rk_down32((double)s->p - 1.0);
    t = 4.0 * (ph < 1.0f - ph ? ph : 1.0f - ph) - 1.0; h = 4.0 * s->step;
    w = h > 0 ? t - (t - 1 + h > 0 ? (t - 1 + h) * (t - 1 + h) : 0) / h + (-t - 1 + h > 0 ? (-t - 1 + h) * (-t - 1 + h) : 0) / h : t;
    if (s->mode != 1) {
      z = 0.58 * w; w = 2.6 * (z - z * z * z);
      if (s->mode >= 2) { w = 2 * w - w * w * w; if (s->mode == 3) w = w * w * w; }
    }
    for (int k = 0; k < 2; k++) {
      double a = RA_UNIT * io[k][i] / 8, c = s->K * w, y;
      y = 16 / s->K * (ra_P(1 + c + (a > 0 ? a : 0)) + ra_N(c - 1 + (a < 0 ? a : 0)) - ra_P(1 + c) - ra_N(c - 1));
      if (!s->flat) y = rk_bq_run(&s->sh, &s->z[k], y);
      io[k][i] = (float)(s->make * y / RA_UNIT);
    }
  }
}
const rk_fx rk_fx_ringanalog = { "RingModAnalog", "VRingModAnalogS", ringanalog_ctl, N_N, ringa_start, ringa_set, ringa_run, 0 };
