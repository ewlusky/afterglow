/* rack_mod.c - RACK's moving kinds: Amber Chorus, Chorus, Flanger, Phaser, PhaseArray, FreqShift, RingMod and
 * RingModAnalog.
 * Measured so far (one made-up preset each, 22 Dec 2026): a Pitch of "+0 st" is C4 (ring modulator, shifter); the ring
 * modulator's line comes out 12.6 dB under the input; the shifter moves a tone by C4 (2^(st/12) - 1) Hz at +12 st and
 * comes out 5 dB down; the flanger is two lines, each coming round on itself, the input beside them, all of it at 0.315.
 * The rest is first form from the manual and from the published designs named at each kind, and says LAW.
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
static inline double turn(double *ph, double inc) { *ph += inc; if (*ph >= 1.0) *ph -= 1.0; return *ph; }

/* ================================================================= Amber Chorus ============================== */
/* Amber Chorus: each Mode is a different classic chorus. All are lines (one on the left, one in the middle heard on
 * both sides at about half, one on the right; 1984 one a side), no dry sound, the input mono, Spread scaling the
 * sides' difference (measured: side / middle goes 0, .184, .368, .552, .736 for Spread 0-100). Each line's delay was
 * read from a saw take, one impulse response per period (fx-lab chfir.py, chfit.py), and fitted (rms in brackets):
 *   1975 and 1977 (the same): three bucket-brigade lines, each with its own wave on its clock: 1 / delay is a line in
 *     a wave sin + 0.123 sin 3x (a sine with flattened tops) [0.02 ms];
 *   1981: three bucket-brigade lines, a third of a turn apart, each clock swept by a slow sine and a fast one [0.06];
 *   1984: two lines, each moved straight up and down by one triangle, the two half a turn apart [0.001];
 *   1985, 1986 and every year that is no mode: three lines a third apart, each delay a slow sine plus a fast one
 *     [0.01]. 1985 also feeds the middle line's output into the side lines (echoes at the sum of the middle's and a
 *     side's delay, 0.133 of the side line; 1986 0.28).
 * The waves run on the song's clock (measured on 1981 and 1985 at eight Speeds: each wave's place at a take's first
 * frame, song time 0.5 s, moves with its rate as if it set out at song time 0), every rate going as Speed / 50 % (0
 * stops them; 1984 has its own table). LAW: that 1975 and 1977 do the same.
 * Line gains from clicks, below 700 Hz. Tone, the same for every mode: a 2-pole low-pass at 4.5 kHz, Q 0.65 (within
 * 0.75 dB to 20 kHz); Bright off adds a one-pole at 2.92 kHz (within 0.94 dB). */
enum { C_WET, C_POWER, C_MODE, C_SPEED, C_SPREAD, C_BRIGHT, C_N };
static const rk_ctl amber_ctl[C_N] = { WET, ONOFF("Power", 1), { "Mode", RK_NUM, RT_STEP, 1975, 1986, 1981, NULL }, PCT("Speed", 50), PCT("Spread", 100), ONOFF("Bright", 1) };
enum { AM_CLOCK, AM_STRAIGHT, AM_TRI };
/* one line: k ms; a1 at f1 Hz and a2 at f2 Hz (rates at Speed 50 %), p1 and p2 their places at song time 0 */
typedef struct { double k, a1, f1, p1, a2, f2, p2; } amber_line;  /* for AM_CLOCK a1, a2 are parts of 1 / k */
typedef struct { int law, n, speed; double h3, g[3]; amber_line line[3]; double feed, late; } amber_mode;  /* lines: left, middle, right */
static const amber_mode amber_modes[] = {
  { AM_CLOCK, 3, 1, 0.123, { 0.897, 0.474, 0.823 }, {                                  /* 1975, 1977 */
    { 4.5104, 0.0672, 2.9929, 0.1976, 0, 0, 0 }, { 2.1615, 0.2402, 0.6056, 0.2382, 0, 0, 0 }, { 1.8966, 0.2511, 2.3871, 0.2145, 0, 0, 0 } }, 0, 0 },
  { AM_CLOCK, 3, 1, 0, { 0.80, 0.40, 0.79 }, {                                         /* 1981 */
    { 4.042, 0.4123, 0.125, 0.1665, 0.0345, 2.851, 0.1105 }, { 4.042, 0.4123, 0.125, 0.8332, 0.0345, 2.851, 0.7772 },
    { 4.042, 0.4123, 0.125, 0.4998, 0.0345, 2.851, 0.4438 } }, 0, 0 },
  { AM_TRI, 2, 0, 0, { 0.576, 0, 0.576 }, {                                            /* 1984: Speed by its own table */
    { 3.3239, 1.8193, 0.4746, 0.2427, 0, 0, 0 }, { 0, 0, 0, 0, 0, 0, 0 }, { 3.6927, 1.8367, 0.4746, 0.7437, 0, 0, 0 } }, 0, 0 },
#define AMBER_85 { 3.066, 2.000, 0.2996, 0.6562, 0.749, 1.998, 0.628 }, { 3.066, 2.000, 0.2996, 0.3182, 0.749, 1.998, 0.291 }, \
    { 3.066, 2.000, 0.2996, 0.9952, 0.749, 1.998, 0.972 }
  { AM_STRAIGHT, 3, 1, 0, { 0.81, 0.39, 0.85 }, { AMBER_85 }, 0.133, 0.08 },                  /* 1985 */
  { AM_STRAIGHT, 3, 1, 0, { 0.81, 0.39, 0.85 }, { AMBER_85 }, 0.28, 0.08 } };                 /* 1986 and every year that is no mode */
#define AMBER_TONE_HZ 4500.0
#define AMBER_TONE_Q 0.65
#define AMBER_DULL_HZ 2920.0
#define AMBER_LAG_MS (1000.0 / (AMBER_TONE_Q * 2 * RK_PI * AMBER_TONE_HZ))  /* the low-pass's delay at the bottom */
typedef struct { rk_dl d, ds; rk_bq tone; rk_bqz tz[2]; rk_p1 dull[2]; double ph[3][2], sp, spread; const amber_mode *m; amber_line ln[3]; int on, bright, placed; } amber_st;
RK_FITS(amber_st);
static double amber_tri(double x) { x -= floor(x); return x < 0.25 ? 4 * x : x < 0.75 ? 2 - 4 * x : 4 * x - 4; }
static void amber_set(rk_place *p) {
  amber_st *s = RK_ST_OF(amber_st, p); const float *v = p->v; int yr = (int)(v[C_MODE] + 0.5f);
  s->m = &amber_modes[yr == 1975 || yr == 1977 ? 0 : yr == 1981 ? 1 : yr == 1984 ? 2 : yr == 1985 ? 3 : 4];
  s->sp = s->m->speed ? rk_clamp(v[C_SPEED], 0, 100) / 50.0 : 1.0;   /* measured: every rate goes as Speed (1981, 1985) */
  for (int k = 0; k < 3; k++) s->ln[k] = s->m->line[k];
  if (s->m->law == AM_TRI) {   /* 1984, three Speeds measured: 20.85, 50 and 62.5 % (rate, middles, swing); LAW between and beyond */
    static const double at[3] = { 20.85, 50, 62.5 }, hz[3] = { 0.2533, 0.4744, 0.5951 }, kl[3] = { 2.9116, 3.3240, 3.3247 },
      kr[3] = { 4.1093, 3.6928, 3.6920 }, sw[3] = { 1.414, 1.8277, 1.8278 };
    double x = rk_clamp(v[C_SPEED], 0, 100), u; int i = x < at[1] ? 0 : 1;
    u = (x - at[i]) / (at[i + 1] - at[i]); if (u < 0 && i == 0) u = u < -1 ? -1 : u;
    s->ln[0].f1 = s->ln[2].f1 = hz[i] + u * (hz[i + 1] - hz[i]);
    if (s->ln[0].f1 < 0.02) s->ln[0].f1 = s->ln[2].f1 = 0.02;
    s->ln[0].k = kl[i] + u * (kl[i + 1] - kl[i]); s->ln[2].k = kr[i] + u * (kr[i + 1] - kr[i]);
    s->ln[0].a1 = s->ln[2].a1 = sw[i] + u * (sw[i + 1] - sw[i]);
  }
  s->spread = rk_clamp(v[C_SPREAD] / 100.0, 0, 1); s->on = v[C_POWER] > 0.5f; s->bright = v[C_BRIGHT] > 0.5f;
  rk_bq_set(&s->tone, BQ_LP, AMBER_TONE_HZ, AMBER_TONE_Q, 0, p->rate);
  for (int c = 0; c < 2; c++) rk_p1_set(&s->dull[c], AMBER_DULL_HZ, p->rate);
}
static void amber_start(rk_place *p) { amber_st *s = RK_ST_OF(amber_st, p); line_take(p, &s->d, 0.05); line_take(p, &s->ds, 0.05); s->placed = 0; amber_set(p); }
static double amber_delay(const amber_mode *m, const amber_line *ln, const double *ph) {
  double w1, w2;
  switch (m->law) {
  case AM_CLOCK:     /* a bucket-brigade line: its delay goes as one over its clock */
    w1 = sin(TWO_PI * ph[0]) + m->h3 * sin(3 * TWO_PI * ph[0]); w2 = sin(TWO_PI * ph[1]);
    return ln->k / (1 + ln->a1 * w1 + ln->a2 * w2);
  case AM_TRI: return ln->k + ln->a1 * amber_tri(ph[0]);
  default: return ln->k + ln->a1 * sin(TWO_PI * ph[0]) + ln->a2 * sin(TWO_PI * ph[1]);
  }
}
static void amber_run(rk_place *p, float *l, float *r, int n) {
  amber_st *s = RK_ST_OF(amber_st, p); const amber_mode *m = s->m; double ms = p->rate / 1000.0;
  double t = p->bpm > 0 ? p->beat * 60.0 / p->bpm : 0, inc[3][2];
  if (!s->on) return;
  for (int k = 0; k < 3; k++) {   /* the waves run on the song's clock: placed from it when it is set, then counted on */
    const amber_line *ln = &s->ln[k];
    if (p->jumped || !s->placed) {
      s->ph[k][0] = ln->p1 + fmod(ln->f1 * s->sp * t, 1.0); s->ph[k][1] = ln->p2 + fmod(ln->f2 * s->sp * t, 1.0);
      s->ph[k][0] -= floor(s->ph[k][0]); s->ph[k][1] -= floor(s->ph[k][1]);
    }
    inc[k][0] = ln->f1 * s->sp / p->rate; inc[k][1] = ln->f2 * s->sp / p->rate;
  }
  s->placed = 1;
  for (int i = 0; i < n; i++) {
    double v[3] = { 0, 0, 0 }, a, b;
    double x = 0.5 * (l[i] + r[i]);
    rk_dl_put(&s->d, (float)x);
    for (int j = 0; j < 3; j++) {
      int k = j == 0 ? 1 : j == 1 ? 0 : 2;   /* the middle line first: 1985 and 1986 feed it into the side lines */
      if (m->g[k] == 0) continue;
      double d = amber_delay(m, &s->ln[k], s->ph[k]);
      d += m->late - AMBER_LAG_MS;   /* read at the filtered peaks, which the tone filter holds back (1985: and 0.08 ms more, by the judge) */
      if (k == 0 && m->feed != 0) rk_dl_put(&s->ds, (float)(x + m->feed * v[1]));   /* the middle line's sound joins */
      v[k] = rk_dl_herm(k == 1 || m->feed == 0 ? &s->d : &s->ds, (d < 0.05 ? 0.05 : d) * ms);
      turn(&s->ph[k][0], inc[k][0]); turn(&s->ph[k][1], inc[k][1]);
    }
    a = m->g[0] * v[0] + m->g[1] * v[1]; b = m->g[2] * v[2] + m->g[1] * v[1];
    { double mid = 0.5 * (a + b), side = 0.5 * (a - b) * s->spread; a = mid + side; b = mid - side; }
    a = rk_bq_run(&s->tone, &s->tz[0], a); b = rk_bq_run(&s->tone, &s->tz[1], b);
    if (!s->bright) { a = rk_p1_lp(&s->dull[0], a); b = rk_p1_lp(&s->dull[1], b); }
    l[i] = (float)a; r[i] = (float)b;
  }
}
const rk_fx rk_fx_amberchorus = { "Amber Chorus", "VChorusAmber", amber_ctl, C_N, amber_start, amber_set, amber_run, 0 };

/* ================================================================= Chorus ==================================== */
/* Half the input on its own side, and four lines round 15 ms fed from the middle of the input ((L + R) / 2), each
 * swept by the one sine at Freq a quarter turn after the last and drifting slowly on its own. Measured 22 Dec 2026 on
 * its saw takes (each falling edge of a 33 Hz saw read as a click, 130 a take, at Freq 0.5, 1, 2 Hz and Depth 25, 50,
 * 100 %; one shared fit puts every line within 0.015 ms):
 *   delay = 15 ms - A sin(2 pi Freq t + k pi/2) + 2 A drift, never under 15 ms - 2 A; A = 0.93 ms x (Depth / 50)^3
 *   (0.116 ms at 25 %, 7.4 at 100 %); t the song's time when the sound leaves the line (the sine at its middle going
 *   down at song time 0, with every Freq);
 *   drift: a straight glide to a new goal every three turns of the sine, the turns counted from the song's start; the
 *   goals fall evenly between -1 and 1 (a 30 s take at 5 Hz: 200 goals, glides straight to 0.013); the four short
 *   takes share their first goals, a later 30 s render does not, so they are the original's own random numbers: the
 *   first four as the short takes have them, later ones from our own generator;
 *   sides (Spread s): line 0 L 1/4 (1 + s) R 1/4 (1 - s), line 2 the mirror; line 1 L 1/4 (1 + s/2) R 1/4 (1 - s/2),
 *   line 3 the mirror (1/2, 3/8, 1/8 at 100 %, all 1/4 at 0 %); a left-only input is heard on both sides. */
enum { H_WET, H_FREQ, H_DEPTH, H_SPREAD, H_N };
static const rk_ctl chorus_ctl[H_N] = { WET, { "Freq", RK_HZ, RT_LOG, 0.01f, 5, 1, NULL }, PCT("Depth", 50), PCT("Spread", 100) };
#ifndef CH_MID
#define CH_MID 15.0          /* ms */
#endif
#ifndef CH_SWING
#define CH_SWING 0.93        /* ms at Depth 50 % */
#endif
#ifndef CH_PLACE
#define CH_PLACE -0.0187     /* the sine's place at song time 0, beyond its own going down (rad) */
#endif
#define CH_GOALS 4
static const float ch_goal[4][CH_GOALS] = { { 0.192f, 0.682f, -0.474f, -0.846f }, { 0.393f, -0.995f, -0.841f, -0.837f },
                                            { 0.996f, 0.196f, 0.345f, -0.779f }, { -0.848f, -0.780f, -0.180f, -0.358f } };
static double ch_goal_at(int k, long n) {
  if (n < 0) n = 0;
  if (n < CH_GOALS) return ch_goal[k][n];
  uint32_t h = (uint32_t)n * 2654435761u ^ (uint32_t)(k + 1) * 2246822519u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
  return (h & 0xffffff) / (double)0x800000 - 1.0;
}
typedef struct { rk_dl d; double t, f, swing, g[4][2]; int placed; } chorus_st;
RK_FITS(chorus_st);
static void chorus_set(rk_place *p) {
  chorus_st *s = RK_ST_OF(chorus_st, p); double sp = rk_clamp(p->v[H_SPREAD] / 100.0, 0, 1), dp = rk_clamp(p->v[H_DEPTH] / 50.0, 0, 2);
  static const double lean[4] = { 1.0, 0.5, -1.0, -0.5 };
  s->f = rk_clamp(p->v[H_FREQ], 0.001, 20); s->swing = CH_SWING * dp * dp * dp;
  for (int k = 0; k < 4; k++) { s->g[k][0] = 0.25 * (1.0 + lean[k] * sp); s->g[k][1] = 0.25 * (1.0 - lean[k] * sp); }
}
static void chorus_start(rk_place *p) { chorus_st *s = RK_ST_OF(chorus_st, p); line_take(p, &s->d, 0.035); s->placed = 0; chorus_set(p); }
static void chorus_run(rk_place *p, float *l, float *r, int n) {
  chorus_st *s = RK_ST_OF(chorus_st, p); double fr = p->rate / 1000.0, dt = 1.0 / p->rate, a = s->swing, low = fmax(CH_MID - 2.0 * a, 0.05);
  if (p->jumped || !s->placed) { s->t = p->bpm > 0 ? p->beat * 60.0 / p->bpm : 0; s->placed = 1; }
  for (int i = 0; i < n; i++) {   /* the wave read when the sound leaves the line (reading it earlier judged worse) */
    double th = TWO_PI * fmod(s->f * s->t, 1.0) + CH_PLACE, sn = sin(th), cs = cos(th), wave[4] = { sn, cs, -sn, -cs };
    double seg = s->f * s->t / 3.0; long m = (long)floor(seg); double fm = seg - (double)m, ol = 0.5 * l[i], orr = 0.5 * r[i];
    rk_dl_put(&s->d, 0.5f * (l[i] + r[i]));
    for (int k = 0; k < 4; k++) {
      double drift = ch_goal_at(k, m) * (1.0 - fm) + ch_goal_at(k, m + 1) * fm;
      double d = CH_MID - a * wave[k] + 2.0 * a * drift, y = rk_dl_herm(&s->d, (d < low ? low : d) * fr + 1.0);   /* + 1: the frame just put is 1 back */
      ol += s->g[k][0] * y; orr += s->g[k][1] * y;
    }
    l[i] = (float)ol; r[i] = (float)orr; s->t += dt;
  }
}
const rk_fx rk_fx_chorus = { "Chorus", "VChorusS", chorus_ctl, H_N, chorus_start, chorus_set, chorus_run, 0 };

/* ================================================================= Flanger =================================== */
/* A line for each side (left fed by the left input, right by the right), each coming round on itself. Measured
 * 22 Dec 2026 on its saw takes (each falling edge read as a click, lines to 0.005 ms) and click takes:
 *   each line's delay follows Pos + (Depth / 50) x 2.52 x (1 + cos(2 pi Freq t + Phase on the right)) ms, t the song's
 *   time, through a one-pole low pass whose time is 1 / (8 Freq): from 0 at the song's start, it reaches its sweep
 *   after a few turns (at 0.1 Hz the middle is still 0.1 ms short at 4.5 s), then runs 0.786 of the wave's swing
 *   (1.97 ms at Depth 50) and 38 deg behind it, at every Freq (0.1, 0.5 and 2 Hz, Pos 1 and 4 ms, Depth 50 and
 *   100 %, Phase 90 and 180 deg agree);
 *   into a line goes k x its input + g x what comes out of it, each through a one-pole low cut at 42.18 Hz (a pole
 *   of 0.997 at 88.2 kHz); a round gives back g = sqrt(Feedback), negative in Mode -ve; k falls with Feedback
 *   (1, .760, .634, .455, .315 at 0, 20, 40, 70, 90 %);
 *   each side hears its own line's input one frame of 44.1 kHz late at half (the input's share as the dry sound,
 *   the round's share as a second copy of its own line), and both lines at 0.245; Mode -ve turns the lines over
 *   but not the dry sound.
 * LAW: k's curve between those points (within 0.017), what Spread does (not heard on a centred sine). */
enum { L_WET, L_FREQ, L_DEPTH, L_POS, L_FB, L_SPREAD, L_PHASE, L_MODE, L_N };
static const rk_ctl flanger_ctl[L_N] = { WET, { "Freq", RK_HZ, RT_LOG, 0.01f, 5, 0.5f, NULL }, PCT("Depth", 50), { "Pos", RK_MS, RT_LIN, 0, 15, 1, NULL }, PCT("Feedback", 40),
  PCT("Spread", 0), { "Phase", RK_DEG, RT_LIN, 0, 360, 180, NULL }, { "Mode", RK_ENUM, RT_STEP, 0, 1, 0, "+ve\0-ve\0" } };
#ifndef FL_MID
#define FL_MID 2.52      /* ms at Depth 50 %: the wave runs Pos to Pos + 2 x FL_MID x Depth / 50 */
#endif
#ifndef FL_SWING
#define FL_SWING 2.505   /* ms at Depth 50 %, before the smoothing */
#endif
#ifndef FL_PLACE
#define FL_PLACE -0.008  /* the left line's wave (a cosine) at song time 0 (rad) */
#endif
#ifndef FL_SMOOTH
#define FL_SMOOTH 8.0    /* the delay follows its wave through a one-pole low pass at FL_SMOOTH x Freq / (2 pi) Hz */
#endif
#ifndef FL_LINE
#define FL_LINE 0.245    /* each line to both sides */
#endif
#ifndef FL_CUT
#define FL_CUT 42.18     /* Hz, on the way into the lines */
#endif
typedef struct { rk_dl d[2], x[2], y[2]; double t, f, depth, pos, dl[2], g, k, own, other, off, sign, cut, ix[2], iy[2], fx[2], fy[2]; int placed; } flanger_st;
RK_FITS(flanger_st);
static void flanger_set(rk_place *p) {
  flanger_st *s = RK_ST_OF(flanger_st, p); const float *v = p->v; double sp = rk_clamp(v[L_SPREAD] / 100.0, 0, 1), fb = rk_clamp(v[L_FB] / 100.0, 0, 0.99);
  s->f = rk_clamp(v[L_FREQ], 0.001, 20); s->depth = rk_clamp(v[L_DEPTH] / 50.0, 0, 2); s->pos = rk_clamp(v[L_POS], 0, 15);
  s->g = sqrt(fb); s->k = cbrt(1.0 - fb) / (1.0 + 0.5 * sqrt(fb));            /* LAW: k fitted to 5 points, 0.017 */
  s->own = FL_LINE * (1.0 + sp); s->other = FL_LINE * (1.0 - sp);             /* LAW: Spread */
  s->off = rk_clamp(v[L_PHASE], 0, 360) * RK_PI / 180.0; s->sign = v[L_MODE] > 0.5f ? -1.0 : 1.0;
  s->cut = exp(-2.0 * RK_PI * FL_CUT / p->rate);
}
static void flanger_start(rk_place *p) {
  flanger_st *s = RK_ST_OF(flanger_st, p);
  for (int c = 0; c < 2; c++) {
    line_take(p, &s->d[c], 0.04); line_take(p, &s->x[c], 0.001); line_take(p, &s->y[c], 0.001);
    s->ix[c] = s->iy[c] = s->fx[c] = s->fy[c] = 0;
  }
  s->placed = 0; flanger_set(p);
}
static void flanger_run(rk_place *p, float *l, float *r, int n) {
  flanger_st *s = RK_ST_OF(flanger_st, p); double fr = p->rate / 1000.0, dt = 1.0 / p->rate, late = p->rate / 44100.0 + 1.0;
  double a1 = 1.0 - exp(-FL_SMOOTH * s->f * dt);
  if (p->jumped || !s->placed) {   /* where the smoothed wave stands, had it run from the song's start at 0 */
    double w = TWO_PI * s->f, q = w / (FL_SMOOTH * s->f), hm = 1.0 / sqrt(1.0 + q * q), ha = -atan(q), e;
    s->t = p->bpm > 0 ? p->beat * 60.0 / p->bpm : 0; s->placed = 1; e = exp(-FL_SMOOTH * s->f * s->t);
    for (int c = 0; c < 2; c++) {
      double ph = FL_PLACE + (c ? s->off : 0.0);
      s->dl[c] = (s->pos + s->depth * FL_MID) * (1.0 - e) + s->depth * FL_SWING * hm * (cos(w * s->t + ph + ha) - e * cos(ph + ha));
    }
  }
  for (int i = 0; i < n; i++) {
    double th = TWO_PI * fmod(s->f * s->t, 1.0) + FL_PLACE, in[2] = { l[i], r[i] }, y[2];
    for (int c = 0; c < 2; c++) {
      double d, a, b;
      s->dl[c] += a1 * (s->pos + s->depth * (FL_MID + FL_SWING * cos(th + (c ? s->off : 0.0))) - s->dl[c]);
      d = s->dl[c];
      y[c] = rk_dl_herm(&s->d[c], (d < 0.02 ? 0.02 : d) * fr);
      s->iy[c] = a = s->cut * (s->iy[c] + in[c] - s->ix[c]); s->ix[c] = in[c];        /* the low cut, on each part */
      s->fy[c] = b = s->cut * (s->fy[c] + y[c] - s->fx[c]); s->fx[c] = y[c];
      rk_dl_put(&s->d[c], (float)(s->k * a + s->sign * s->g * b + RK_TINY));
      rk_dl_put(&s->x[c], (float)a); rk_dl_put(&s->y[c], (float)b);
    }
    for (int c = 0; c < 2; c++) {
      double o = 0.5 * s->k * rk_dl_lin(&s->x[c], late)
               + s->sign * (s->own * y[c] + s->other * y[1 - c] + 0.5 * s->g * rk_dl_lin(&s->y[c], late));
      if (c) r[i] = (float)o; else l[i] = (float)o;
    }
    s->t += dt;
  }
}
const rk_fx rk_fx_flanger = { "Flanger", "VFlangerS", flanger_ctl, L_N, flanger_start, flanger_set, flanger_run, 0 };

/* ================================================================= Phaser ==================================== */
/* A row of 4, 6, 8 or 12 first-order all-passes sharing one corner, swept in pitch by a wave, what leaves the row
 * coming back to its head with either sign (the textbook phaser: J. O. Smith, "Physical Audio Signal Processing",
 * "Phasing with First-Order Allpass Filters"). All wet it is the row alone; the notches come from WetMix.
 * Measured (50 takes, 22 Dec, within -49 dB of the original but at the highest corner and Res 95 %): the corner at C4
 * for "+0 st", the sign of a "-" mode, the loop (PH_HP), the wave (a triangle, at its lowest on a whole number of its
 * lengths of the song, Depth st either way), the note lengths (a "4 note" is four whole notes), Phase as the right
 * side's place on the wave. LAW still: Sync Freq (Rate then read as seconds a turn, free from the song). */
enum { R_WET, R_MODE, R_PITCH, R_RES, R_DEPTH, R_RATE, R_SYNC, R_PHASE, R_N };
static const rk_ctl phaser_ctl[R_N] = { WET, { "Mode", RK_ENUM, RT_STEP, 0, 7, 4, "P4-\0P4+\0P6-\0P6+\0P8-\0P8+\0P12-\0P12+\0" }, { "Pitch", RK_ST, RT_LIN, -36, 72, 24, NULL },
  PCT("Res", 0), { "Depth", RK_ST, RT_LIN, 0, 48, 0, NULL }, { "Rate", RK_NOTE, RT_NOTES, 1.f / 64, 16, 1, NULL }, { "Sync", RK_ENUM, RT_STEP, 0, 1, 0, "Beats\0Freq\0" },
  { "Phase", RK_DEG, RT_LIN, 0, 360, 0, NULL } };
#define PH_HP 100.0     /* measured (a click, Res 25 to 95 %): the loop gives back Res times what left the row, a frame
                           late, through a one-pole low cut at 100 Hz */
typedef struct { double z[2][12], back[2], hx[2], ph, inc, fb, pitch, depth, off, sign, hc; int stages; } phaser_st;
RK_FITS(phaser_st);
static void phaser_set(rk_place *p) {
  phaser_st *s = RK_ST_OF(phaser_st, p); const float *v = p->v; int mode = (int)(v[R_MODE] + 0.5f);
  static const int stages[4] = { 4, 6, 8, 12 };
  if (mode < 0) mode = 0;
  if (mode > 7) mode = 7;
  s->stages = stages[mode / 2]; s->fb = (mode & 1 ? 1.0 : -1.0) * rk_clamp(v[R_RES] / 100.0, 0, 0.995);
  s->hc = exp(-2 * RK_PI * PH_HP / p->rate);
  s->sign = mode & 1 ? 1.0 : -1.0;               /* measured: a "-" mode's row comes out the other way up (all wet, the same sound) */
  s->pitch = v[R_PITCH]; s->depth = rk_clamp(v[R_DEPTH], 0, 48); s->off = rk_clamp(v[R_PHASE], 0, 360) / 360.0;
  s->inc = 1.0 / (rk_note_s(p, v[R_RATE], v[R_SYNC] > 0.5f) * p->rate);
}
static void phaser_start(rk_place *p) { phaser_set(p); }
static void phaser_run(rk_place *p, float *l, float *r, int n) {
  phaser_st *s = RK_ST_OF(phaser_st, p); float *io[2] = { l, r }; double ph0;
  if (p->v[R_SYNC] < 0.5f && p->v[R_RATE] > 0) s->ph = fmod(p->beat / (4.0 * p->v[R_RATE]), 1.0);   /* Beats: on the song */
  ph0 = s->ph;
  for (int c = 0; c < 2; c++) {
    double ph = ph0;
    for (int i = 0; i < n; i++) {
      double w, a, x;
      turn(&ph, s->inc);
      { double q = ph + (c ? s->off : 0.0); q -= floor(q);           /* a triangle, lowest at the head of its turn */
        w = RK_C4 * rk_st(s->pitch + s->depth * (1.0 - 4.0 * fabs(q - 0.5))) / p->rate; if (w > 0.49) w = 0.49; }
      a = -exp(-TWO_PI * w);                 /* measured: this, not the bilinear tan(), holds the high corners (+72 st) */
      x = io[c][i] + s->fb * s->back[c];
      for (int k = 0; k < s->stages; k++) { double y = a * x + s->z[c][k]; s->z[c][k] = x - a * y; x = y; }
      s->back[c] = s->hc * (s->back[c] + x - s->hx[c]) + RK_TINY; s->hx[c] = x; io[c][i] = (float)(s->sign * x);
    }
    if (c) s->ph = ph;
  }
}
const rk_fx rk_fx_phaser = { "Phaser", "VPhaser12", phaser_ctl, R_N, phaser_start, phaser_set, phaser_run, 0 };

/* ================================================================= PhaseArray ================================ */
/* Four sine waves whose phase the input pushes about (manual); one take (a saw, Depth 0 %) shows they sound only
 * as loud as the input is at the moment: a follower with Attack and Release sets their level. LAW: the level, how
 * Stack's fraction and Width share them out, the depth of the push, DepthComp (not used here). */
enum { A_WET, A_PITCH, A_MODE, A_STACK, A_WIDTH, A_SPREAD, A_ATTACK, A_RELEASE, A_DEPTH, A_COMP, A_N };
static const rk_ctl phasearray_ctl[A_N] = { WET, { "Pitch", RK_ST, RT_LIN, -36, 36, -12, NULL }, { "Mode", RK_ENUM, RT_STEP, 0, 2, 0, "A\0B\0C\0" }, { "Stack", RK_NUM, RT_LIN, 1, 4, 2.5f, NULL },
  PCT("Width", 50), PCT("Spread", 0), { "Attack", RK_MS, RT_LOG, 0.1f, 100, 1, NULL }, { "Release", RK_MS, RT_LOG, 1, 1000, 10, NULL }, PCT("Depth", 0), PCT("DepthComp", 0) };
typedef struct { double ph[4], inc[4], amp[4], pl[4], pr[4], depth; rk_env env; } parray_st;
RK_FITS(parray_st);
static void parray_set(rk_place *p) {
  parray_st *s = RK_ST_OF(parray_st, p); const float *v = p->v; int mode = (int)(v[A_MODE] + 0.5f);
  static const double away[3][4] = { { 0, -12, 12, -5 }, { 0, -11, 12, 7 }, { 0, 11, -12, -4 } };   /* the manual's table, semitones at Spread 100 % */
  double stack = rk_clamp(v[A_STACK], 1, 4), sp = rk_clamp(v[A_SPREAD] / 100.0, 0, 1), width = rk_clamp(v[A_WIDTH] / 100.0, 0, 1);
  if (mode < 0) mode = 0;
  if (mode > 2) mode = 2;
  for (int k = 0; k < 4; k++) {
    double pan = 0.5 + width * (k == 0 ? 0 : k == 1 ? -0.5 : k == 2 ? 0.5 : -0.25);
    s->inc[k] = RK_C4 * rk_st(v[A_PITCH] + sp * away[mode][k]) / p->rate;
    s->amp[k] = rk_clamp(stack - k, 0, 1);
    s->pl[k] = cos(0.5 * RK_PI * pan) * 1.41421356; s->pr[k] = sin(0.5 * RK_PI * pan) * 1.41421356;
  }
  s->depth = 8.0 * rk_clamp(v[A_DEPTH] / 100.0, 0, 1);
  rk_env_set(&s->env, v[A_ATTACK], v[A_RELEASE], p->rate);
}
static void parray_start(rk_place *p) { parray_set(p); }
static void parray_run(rk_place *p, float *l, float *r, int n) {
  parray_st *s = RK_ST_OF(parray_st, p);
  for (int i = 0; i < n; i++) {
    double x = 0.5 * (l[i] + r[i]), e = rk_env_run(&s->env, fabs(x)), a = 0, b = 0;
    for (int k = 0; k < 4; k++) if (s->amp[k] > 0) {
      double y = s->amp[k] * sin(TWO_PI * (turn(&s->ph[k], s->inc[k]) + s->depth * x));
      a += s->pl[k] * y; b += s->pr[k] * y;
    } else turn(&s->ph[k], s->inc[k]);
    l[i] = (float)(0.66 * e * a); r[i] = (float)(0.66 * e * b);
  }
}
const rk_fx rk_fx_phasearray = { "PhaseArray", "VPhaseArray", phasearray_ctl, A_N, parray_start, parray_set, parray_run, 0 };

/* Where a free wave stands: read from six RingMod takes (Pitch -48 to +24 st), the wave's place at a take's first frame
 * is f x 1.417 s to within 0.007 rad, as if it set out at 0 that long before; the lab's song stands at 0.5 s there,
 * so such waves are placed from the song's clock plus 0.917 s, then count on by themselves. */
#define RING_T0 0.91696
#define RING_UC 1.75303   /* where the curve's top is */
#define RING_TOP 0.9963246
#ifndef RING_TRI
#define RING_TRI 0.771   /* measured: the triangle stands 0.771 of a turn on from the sine (one take, -33 dB) */
#endif
#ifndef RING_P0
#define RING_P0 (-0.0082)   /* measured: the sine stands 3 degrees behind f x 1.417 s (six takes, within 0.007 rad) */
#endif

/* ================================================================= FreqShift ================================= */
/* Every part of the sound moved by the same number of Hz: the sound and a copy a quarter turn ahead of it, each times
 * a quarter-turn pair of a slow wave, added (single-sideband modulation; H. Bode and R. Moog, "A High-Accuracy
 * Frequency Shifter for Professional Audio Applications", JAES 1972).
 * Measured (cross-spectrum of a saw take at 0 st, fitted as poles and zeros to -81 dB): the quarter turn comes from
 * two rows of three all-passes y = c (x + y'') - x'' at the effect's rate, the first row heard two frames late and
 * the second one frame, the shape of a half-band polyphase pair (M. Valenzuela and A. Constantinides, IEE Proc. G
 * 1983). Its quarter turn holds only from about 3 kHz up (68 degrees at 1 kHz, 9 at 100 Hz), so low notes leave a
 * strong mirror line: that is the original's sound. At 0 st the wave stands an eighth of a turn in, which makes the
 * output half of each row. */
enum { S_WET, S_PITCH, S_AMP, S_N };
static const rk_ctl freqshift_ctl[S_N] = { WET, { "Pitch", RK_ST, RT_LIN, -36, 36, 0, NULL }, { "Amp", RK_DB, RT_DBOO, -60, 12, 0, NULL } };
#ifndef SHIFT_P0
#define SHIFT_P0 0.125   /* measured: an eighth of a turn at song time 0 (every 0 st take -84 dB) */
#endif
#ifndef SHIFT_T0
#define SHIFT_T0 -3.8e-5  /* measured: the wave stands where it would 3.4 frames earlier (five takes, -36 to +24 st) */
#endif
typedef struct { double q[2][32], ph, inc, amp; int placed; } shift_st;
RK_FITS(shift_st);
static const double quarter_s[3] = { 0.1132647, 0.4391697, 0.8721276 }, quarter_a[3] = { 0.0282213, 0.2545444, 0.6460520 };
/* one row: three all-passes y = c (x + y'') - x''; m holds x', x'', y', y'' of each */
static inline double quarter_row(const double *co, double *m, double x) {
  for (int k = 0; k < 3; k++) {
    double y = co[k] * (x + m[9 + k]) - m[3 + k];
    m[3 + k] = m[k]; m[k] = x; m[9 + k] = m[6 + k]; m[6 + k] = y; x = y;
  }
  return x;
}
void rk_quarter_turn(double *m, double x, double *same, double *ahead) {   /* m: 32 doubles, silent at the start */
  double s = -quarter_row(quarter_s, m, x), a = -quarter_row(quarter_a, m + 12, x);
  *same = m[25]; m[25] = m[24]; m[24] = s;              /* the first row two frames late, the second one */
  *ahead = m[26]; m[26] = a;
}
static void shift_set(rk_place *p) {
  shift_st *s = RK_ST_OF(shift_st, p); double st = rk_clamp(p->v[S_PITCH], -36, 36);
  /* measured (10 takes, -36 to +24 st): a tone moves by C4 x (2^(st/12) - 1) Hz, down as well as up (-12 st halves
   * C4) */
  s->inc = RK_C4 * (rk_st(st) - 1.0) / p->rate;
  s->amp = 1.4142135623730951 * rk_lin(p->v[S_AMP]);
}
static void shift_start(rk_place *p) { shift_st *s = RK_ST_OF(shift_st, p); s->placed = 0; shift_set(p); }
static void shift_run(rk_place *p, float *l, float *r, int n) {
  shift_st *s = RK_ST_OF(shift_st, p); float *io[2] = { l, r }; double ph0;
  if (p->jumped || !s->placed) {   /* on the song's clock */
    double t = (p->bpm > 0 ? p->beat * 60.0 / p->bpm : 0) + SHIFT_T0;
    s->ph = SHIFT_P0 + fmod(s->inc * p->rate * t, 1.0) - s->inc; s->ph -= floor(s->ph); s->placed = 1;
  }
  ph0 = s->ph;
  for (int c = 0; c < 2; c++) {
    double ph = ph0;
    for (int i = 0; i < n; i++) {
      double same, ahead;
      rk_quarter_turn(s->q[c], io[c][i], &same, &ahead);
      ph += s->inc;
      if (ph >= 1.0) ph -= 1.0;
      if (ph < 0.0) ph += 1.0;
      io[c][i] = (float)(s->amp * 0.5 * (same * cos(TWO_PI * ph) + ahead * sin(TWO_PI * ph)));   /* up for a rising wave */
    }
    if (c) s->ph = ph;
  }
}
const rk_fx rk_fx_freqshift = { "FreqShift", "VFreqShifterS", freqshift_ctl, S_N, shift_start, shift_set, shift_run, 0 };

/* ================================================================= RingMod =================================== */
/* The input times a wave of its own. Measured: Pitch "+0 st" is C4, and the wave is at 0.5 (six takes: y = 0.5 sin x
 * tanh(input), the wave placed by RING_T0). LAW: the other shapes' levels, Drive's curve, the noises. */
enum { M_WET, M_DRIVE, M_MODE, M_PITCH, M_N };
static const rk_ctl ringmod_ctl[M_N] = { WET, { "Drive", RK_DB, RT_LIN, -12, 24, 0, NULL }, { "Mode", RK_ENUM, RT_STEP, 0, 6, 0, "Sin\0Tri\0Saw\0Sqr\0Par\0White\0Pink\0" },
  { "Pitch", RK_ST, RT_LIN, -72, 72, 0, NULL } };
typedef struct { double ph, inc, drive; int mode, placed; unsigned seed; double pink[3]; } ring_st;
RK_FITS(ring_st);
static inline double noise(unsigned *seed) { *seed = *seed * 1664525u + 1013904223u; return (double)(int)(*seed) / 2147483648.0; }
static inline double shape(int mode, double ph) {
  switch (mode) {
    case 1: ph += RING_TRI; ph -= floor(ph); return ph < 0.25 ? 4 * ph : ph < 0.75 ? 2 - 4 * ph : 4 * ph - 4;
    case 2: return 2 * ph - 1;
    case 3: return ph < 0.5 ? 1 : -1;
    case 4: { double t = 2 * ph - 1; return 1 - 2 * t * t; }             /* parabola */
    default: return sin(TWO_PI * ph);
  }
}
/* Drive's curve, measured (three level ramps at Drive 0, 6 and 14 dB, the line at twice C4 against the input's): softer
 * than tanh (u - 0.20 u^3 for small u), flat at 1 from u = 1.75; this rational form fits every window to 0.0014 */
static inline double ring_curve(double u) {
  double s = u * u;
  if (s > RING_UC * RING_UC) return u > 0 ? RING_TOP : -RING_TOP;
  return u * (1 - 0.04448 * s) / (1 + 0.16888 * s);
}
static void ring_set(rk_place *p) {
  ring_st *s = RK_ST_OF(ring_st, p);
  s->inc = RK_C4 * rk_st(rk_clamp(p->v[M_PITCH], -72, 72)) / p->rate; if (s->inc > 0.49) s->inc = 0.49;
  s->drive = rk_lin(p->v[M_DRIVE]); s->mode = (int)(p->v[M_MODE] + 0.5f);
}
static void ring_place(rk_place *p, ring_st *s) {
  double t = (p->bpm > 0 ? p->beat * 60.0 / p->bpm : 0) + RING_T0, f = s->inc * p->rate;
  s->ph = fmod(f * t + RING_P0, 1.0) - s->inc; if (s->ph < 0) s->ph += 1.0;
  s->placed = 1;
}
static void ring_start(rk_place *p) { ring_st *s = RK_ST_OF(ring_st, p); s->seed = 22222u; s->placed = 0; ring_set(p); }
static void ring_run(rk_place *p, float *l, float *r, int n) {
  ring_st *s = RK_ST_OF(ring_st, p);
  if (p->jumped || !s->placed) ring_place(p, s);
  for (int i = 0; i < n; i++) {
    double c;
    turn(&s->ph, s->inc);
    if (s->mode == 5) c = noise(&s->seed);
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
/* The four-diode ring: the wave and half the input meet in the diodes with both signs, and the difference of what
 * passes is heard (J. Parker, "A Simple Digital Model of the Diode-Based Ring-Modulator", DAFx-11). One take, whose
 * wave lay an octave under the input so that every line fell on another: nothing of it is measured yet. LAW: the
 * diode's knee, the levels, Drive, Tone. */
enum { N_WET, N_DRIVE, N_MODE, N_PITCH, N_TONE, N_N };
static const rk_ctl ringanalog_ctl[N_N] = { WET, PCT("Drive", 50), { "Mode", RK_ENUM, RT_STEP, 0, 3, 0, "Sin\0Tri\0Sin3\0Sin9\0" }, { "Pitch", RK_ST, RT_LIN, -72, 72, -12, NULL },
  { "Tone", RK_PCT, RT_LIN, -100, 100, 0, NULL } };
typedef struct { double ph, inc, drive; int mode, tone_on; rk_p1 tone[2]; } ringa_st;
RK_FITS(ringa_st);
/* a diode as Parker draws it: nothing below vb, a parabola up to vl, a straight line of slope h after */
static inline double diode(double v) {
  const double vb = 0.2, vl = 0.4, h = 4.0;
  if (v <= vb) return 0;
  if (v <= vl) return h * (v - vb) * (v - vb) / (2 * vl - 2 * vb);
  return h * v - h * vl + h * (vl - vb) * (vl - vb) / (2 * vl - 2 * vb);
}
static void ringa_set(rk_place *p) {
  ringa_st *s = RK_ST_OF(ringa_st, p); double tone = rk_clamp(p->v[N_TONE] / 100.0, -1, 1);
  s->inc = RK_C4 * rk_st(rk_clamp(p->v[N_PITCH], -72, 72)) / p->rate; if (s->inc > 0.49) s->inc = 0.49;
  s->drive = pow(10.0, (rk_clamp(p->v[N_DRIVE], 0, 100) - 50.0) / 50.0 * 1.2);       /* LAW: 24 dB either way of 50 % */
  s->mode = (int)(p->v[N_MODE] + 0.5f); s->tone_on = tone > 0.01;
  for (int c = 0; c < 2; c++) rk_p1_set(&s->tone[c], 20000.0 * pow(0.01, tone > 0 ? tone : 0), p->rate);
}
static void ringa_start(rk_place *p) { ringa_set(p); }
static void ringa_run(rk_place *p, float *l, float *r, int n) {
  ringa_st *s = RK_ST_OF(ringa_st, p); float *io[2] = { l, r };
  for (int i = 0; i < n; i++) {
    double ph = turn(&s->ph, s->inc), c = s->mode == 1 ? shape(1, ph) : sin(TWO_PI * ph);
    if (s->mode == 2) c = c * c * c;
    if (s->mode == 3) { double c3 = c * c * c; c = c3 * c3 * c3; }
    for (int k = 0; k < 2; k++) {
      double x = 0.5 * s->drive * io[k][i], y = diode(c + x) + diode(-c - x) - diode(c - x) - diode(x - c);
      y *= 0.25 / (s->drive > 1 ? sqrt(s->drive) : 1);
      io[k][i] = (float)(s->tone_on ? rk_p1_lp(&s->tone[k], y) : y);
    }
  }
}
const rk_fx rk_fx_ringanalog = { "RingModAnalog", "VRingModAnalogS", ringanalog_ctl, N_N, ringa_start, ringa_set, ringa_run, 0 };
