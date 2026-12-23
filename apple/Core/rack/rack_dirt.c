/* rack_dirt.c - RACK's rough kinds: Drive, BitCrusher, DirtyDAC, Enhancer and Filter Mod.
 * Drive and BitCrusher are as the lab's code reader read them (rack-q1); DirtyDAC, the Enhancer and Filter Mod's
 * filter are read from their full sets of takes (below).
 * The rest is first form from the manual and says LAW.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "rack_int.h"
#include <stdint.h>

#define WET { "WetMix", RK_PCT, RT_LIN, 0, 100, 100, NULL }
#define ONOFF(n, d) { n, RK_ONOFF, RT_STEP, 0, 1, d, NULL }
#define PCT(n, d) { n, RK_PCT, RT_LIN, 0, 100, d, NULL }
#define CROSS(lo, hi) { "LPFreq", RK_HZ, RT_LOG, lo, hi, hi, NULL }, { "HPFreq", RK_HZ, RT_LOG, lo, hi, lo, NULL }, { "Dirty", RK_DB, RT_CUBE, RK_OFF_DB, 0, 0, NULL }, \
  { "Clean", RK_DB, RT_CUBE, RK_OFF_DB, 0, RK_OFF_DB, NULL }, { "Tone", RK_HZ, RT_LOG, 10, 100000, 100000, NULL }

/* Drive's path, which BitCrusher shares (the code reader, rack-q1 statements 8 and 11): s1 a one-pole low-pass at
 * LPFreq, s2 a one-pole at HPFreq fed by s1, the band = s1 less the new s2 (the corners held to the kind's range); out
 * = Dirty x Tone's one-pole of the rough band + Clean x (input - band), then a one-pole low cut. */
typedef struct { rk_c1 tone[2], cut[2]; double lp_a, hp_a, s1[2], s2[2]; rk_ramp dirty, clean; float dirty_to, clean_to; } dpath;
static void dpath_set(dpath *x, const float *v, double rate, double lo, double hi, double cut) {      /* v points at LPFreq */
  x->lp_a = 1.0 - exp(-2.0 * RK_PI * rk_clamp(v[0], lo, hi) / rate); x->hp_a = 1.0 - exp(-2.0 * RK_PI * rk_clamp(v[1], lo, hi) / rate);
  for (int c = 0; c < 2; c++) { rk_c1_set(&x->tone[c], v[4], rate); rk_c1_set(&x->cut[c], cut, rate); }
  x->dirty_to = (float)rk_lin(v[2]); x->clean_to = (float)rk_lin(v[3]);
}
static void dpath_start(dpath *x) { x->dirty.now = x->dirty_to; x->clean.now = x->clean_to; }
static void dpath_ramp(dpath *x, int n) { rk_ramp_to(&x->dirty, x->dirty_to, n); rk_ramp_to(&x->clean, x->clean_to, n); }
static inline double dpath_band(dpath *x, int c, double in) {
  x->s1[c] += x->lp_a * (in - x->s1[c]); x->s2[c] += x->hp_a * (x->s1[c] - x->s2[c]); return x->s1[c] - x->s2[c];
}
static inline double dpath_out(dpath *x, int c, double in, double band, double rough, double dirty, double clean) {
  double y = dirty * rk_c1_lp(&x->tone[c], rough) + clean * (in - band);
  double h = y - x->cut[c].s; x->cut[c].s += x->cut[c].a * h; return h;   /* the low cut hears its state before the step */
}

/* ================================================================= Drive ===================================== */
/* As the code reader read it (trio-lab rack-q1, statements 8 to 10, 22 Dec 2026; its model nulls every level sweep at
 * -70 dB or better). Inside, the sound is 0.98387 times the recording's unit (times on the way in, over on the way out).
 * s1 is a one-pole low-pass at LPFreq, s2 a one-pole at HPFreq fed by s1, and the band is s1 less the new s2 (corners
 * held to 3 Hz .. 30 kHz). The band times Drive goes through the Mode's curve, then a one-pole at Tone; out = Dirty x
 * that + Clean x (input - band), through a one-pole low cut at 2.5 Hz (that cut also evens out HalfRect's one-sided
 * wave, which is why its lower level seemed to grow with drive). Drive, Dirty and Clean glide straight over a block.
 *   OpAmp: straight to 19 / 20.1, then a soft knee to 0.99502 (z = 20.1 u: 19 + knee(|z| - 19), over 20.1).
 *   HalfRect: the same above; below z = -1 the knee the other way, so it ends flat at -0.0995.
 *   Ota: (tanh(u + b) - tanh(b)) / (1 - tanh(b)^2), b = 0.09036 (the offset gives its even overtones).
 *   Diode: each side its own diode in a 4077.67 ohm loop, found by at most five Newton steps from 1e-12 (the steps
 *     that do not finish at the bend are part of the sound, up to 0.014).
 *   Ota and Diode are read from tables, a place every 1/32 of u, straight between, held at |u| = 31.94.
 * knee(v): v held to -2..2, then v - v^3 / 4 + |v| v^3 / 16. */
#ifndef DRIVE_UNIT
#define DRIVE_UNIT 0.98387
#endif
enum { V_WET, V_MODE, V_DRIVE, V_CROSS, V_N = V_CROSS + 5 };
static const rk_ctl drive_ctl[V_N] = { WET, { "Mode", RK_ENUM, RT_STEP, 0, 3, 0, "Diode\0Ota\0OpAmp\0HalfRect\0" }, { "Drive", RK_DB, RT_CUBE, 0, 50, 15, NULL }, CROSS(3, 30000) };
#define DR_TAB 1023                      /* places each side of nought, 1/32 of u apart */
static float drive_tab[2][2 * DR_TAB + 1];   /* Ota, Diode */
static inline double dr_knee(double v) { double v3; if (v > 2) v = 2; else if (v < -2) v = -2; v3 = v * v * v; return v - v3 / 4 + fabs(v) * v3 / 16; }
static double dr_diode(double u) {
  double V = u >= 0 ? 0.05 : 0.049, I = u >= 0 ? 5.09e-9 : 3.07e-9, a = fabs(u), c = 0.72815531 * a, j = 1e-12;
  for (int i = 0; i < 5; i++) {
    double st = (j * 4077.67 + V * log((j + I) / I) - c) / (4077.67 + V / (j + I));
    j -= st; if (j < 0) j = 0;
    if (fabs(st) < 0.001 * j) break;
  }
  a -= 4077.67 * j / 0.72815531;
  return u < 0 ? -a : a;
}
static void drive_tables(void) {
  static int done; double b = 0.09036, tb = tanh(b);
  if (done) return;
  for (int i = -DR_TAB; i <= DR_TAB; i++) {
    double u = i / 32.0;
    drive_tab[0][i + DR_TAB] = (float)((tanh(u + b) - tb) / (1 - tb * tb));
    drive_tab[1][i + DR_TAB] = (float)dr_diode(u);
  }
  done = 1;
}
static inline double dr_table(const float *t, double u) {
  double x; int i;
  if (u > 31.94) u = 31.94; else if (u < -31.94) u = -31.94;
  x = u * 32; i = (int)x;           /* towards nought: below nought it leans on the place above (part of the sound) */
  return t[i + DR_TAB] + (x - i) * (t[i + 1 + DR_TAB] - t[i + DR_TAB]);
}
void rk_diode_tables(void) { drive_tables(); }
double rk_diode(double u) { return dr_table(drive_tab[1], u); }
double rk_pow2(double x) {
  double n = floor(x), r = x - n;
  return ldexp(1 + r * (0.69606566 + r * (0.22449434 + r * 0.079440236)), (int)n);
}
static inline double rough(int mode, double u) {
  double z = 20.1 * u;
  switch (mode) {
    case 1: return dr_table(drive_tab[0], u);
    case 2: return fabs(z) <= 19 ? u : (z > 0 ? 19 + dr_knee(z - 19) : -19 - dr_knee(-z - 19)) / 20.1;
    case 3: return z > 19 ? (19 + dr_knee(z - 19)) / 20.1 : z < -1 ? (-1 + dr_knee(z + 1)) / 20.1 : u;
    default: return dr_table(drive_tab[1], u);
  }
}
typedef struct { dpath x; rk_ramp g; float g_to; int mode; } drive_st;
RK_FITS(drive_st);
static void drive_set(rk_place *p) {
  drive_st *s = RK_ST_OF(drive_st, p);
  s->mode = (int)(p->v[V_MODE] + 0.5f); s->g_to = (float)rk_lin(rk_clamp(p->v[V_DRIVE], 0, 60));
  dpath_set(&s->x, p->v + V_CROSS, p->rate, 3, 30000, 2.5);
}
static void drive_start(rk_place *p) { drive_st *s = RK_ST_OF(drive_st, p); drive_tables(); drive_set(p); s->g.now = s->g_to; dpath_start(&s->x); }
static void drive_run(rk_place *p, float *l, float *r, int n) {
  drive_st *s = RK_ST_OF(drive_st, p); float *io[2] = { l, r };
  rk_ramp_to(&s->g, s->g_to, n); dpath_ramp(&s->x, n);
  for (int i = 0; i < n; i++) {
    double g = rk_ramp_next(&s->g), dirty = rk_ramp_next(&s->x.dirty), clean = rk_ramp_next(&s->x.clean);
    for (int c = 0; c < 2; c++) {
      double in = io[c][i] * DRIVE_UNIT, band = dpath_band(&s->x, c, in);
      io[c][i] = (float)(dpath_out(&s->x, c, in, band, rough(s->mode, g * band), dirty, clean) / DRIVE_UNIT);
    }
  }
}
const rk_fx rk_fx_drive = { "Drive", "VAudioShaperS", drive_ctl, V_N, drive_start, drive_set, drive_run, 0 };

/* ================================================================= BitCrusher ================================ */
/* As the code reader read it (rack-q1 statement 11): Drive's path with its corners held to 1 Hz .. 100 kHz and a low
 * cut at 2 Hz. The rough part is knee(Drive x band), laid on the nearest of N = pow2(Bits) steps, held, then Tone.
 * The hold is one 32-bit counter for both sides, rounding down: 1 at the song's start, adding 2 pow2(log2(Freq)) /
 * 88200 a frame (so 800 Hz holds at 1599.932 Hz, 2 kHz at 4000.165: what we measured), and each time it reaches 1 it
 * drops its whole part and a new value is taken (a new one every frame from 44.1 kHz up). pow2 is the original's own
 * cubic for 2^x (below). */
#ifndef CRUSH_EARLY
#define CRUSH_EARLY 0   /* frames before the song that the counter starts (the reader: 44101 before the lab's takes, which
                           stood at the song's beat 1 and a frame: the song had started with the effect) */
#endif
enum { B_WET, B_DRIVE, B_FREQ, B_BITS, B_CROSS, B_N = B_CROSS + 5 };
static const rk_ctl bitcrusher_ctl[B_N] = { WET, { "Drive", RK_DB, RT_CUBE, RK_OFF_DB, 50, 0, NULL }, { "Freq", RK_HZ, RT_LOG, 1, 100000, 100000, NULL }, { "Bits", RK_NUM, RT_LIN, 16, 1, 16, NULL }, CROSS(1, 100000) };
typedef struct { dpath x; rk_ramp g; float g_to, cnt, inc; double N, held[2]; int placed; } crush_st;
RK_FITS(crush_st);
/* 2^x as the original works it out: 2^n (1 + 0.69606566 r + 0.22449434 r^2 + 0.079440236 r^3), n the whole part
 * (judged: worked in doubles 800 Hz and 12 kHz hold -42 dB, this way -70; 5.308 kHz also needs 1 / 88200 rounded down
 * before the product, statement 11: -54 -> -70.6 in the reader's model) */
static double crush_pow2(double x) {   /* in 32-bit numbers, each step rounding down, in Horner's order */
  float xf = rk_down32(x), n = floorf(xf), r = rk_down32((double)xf - n), t;
  t = rk_down32((double)0.079440236f * r); t = rk_down32((double)0.22449434f + t); t = rk_down32((double)t * r);
  t = rk_down32((double)0.69606566f + t); t = rk_down32((double)t * r); t = rk_down32(1.0 + t);
  return ldexp(t, (int)n);
}
double rk_pow2_32(double x) { return crush_pow2(x); }
static void crush_set(rk_place *p) {
  crush_st *s = RK_ST_OF(crush_st, p); double hz = rk_clamp(p->v[B_FREQ], 1, 100000), st;
  s->g_to = (float)rk_lin(rk_clamp(p->v[B_DRIVE], RK_OFF_DB, 60));
  s->N = crush_pow2(rk_clamp(p->v[B_BITS], 1, 16));
  st = rk_down32((double)rk_down32(1.0 / p->rate) * 2 * crush_pow2(rk_down32(log2(hz))));   /* 1 / rate rounded down first */
  s->inc = st >= 1 ? 1.0f : (float)st;
  dpath_set(&s->x, p->v + B_CROSS, p->rate, 1, 100000, 2);
}
static void crush_start(rk_place *p) { crush_st *s = RK_ST_OF(crush_st, p); crush_set(p); s->g.now = s->g_to; dpath_start(&s->x); s->placed = 0; }
static inline int crush_count(crush_st *s) {
  s->cnt = rk_down32((double)s->cnt + s->inc);
  if (s->cnt >= 1.0f) { s->cnt = rk_down32((double)s->cnt - floor(s->cnt)); return 1; }
  return 0;
}
static void crush_run(rk_place *p, float *l, float *r, int n) {
  crush_st *s = RK_ST_OF(crush_st, p); float *io[2] = { l, r };
  if (p->jumped || !s->placed) {   /* the counter runs from the song's start */
    double t = p->bpm > 0 ? p->beat * 60.0 / p->bpm : 0; long to = (t > 0 ? lround(t * p->rate) : 0) + CRUSH_EARLY;
    s->cnt = 1.0f;
    if (to < (1L << 22)) for (long i = 0; i < to; i++) crush_count(s);
    else s->cnt = (float)(t * p->rate * s->inc - floor(t * p->rate * s->inc));
    s->placed = 1;
  }
  rk_ramp_to(&s->g, s->g_to, n); dpath_ramp(&s->x, n);
  for (int i = 0; i < n; i++) {
    double g = rk_ramp_next(&s->g), dirty = rk_ramp_next(&s->x.dirty), clean = rk_ramp_next(&s->x.clean);
    int take = crush_count(s);
    for (int c = 0; c < 2; c++) {
      double in = io[c][i] * DRIVE_UNIT, band = dpath_band(&s->x, c, in);
      if (take) s->held[c] = floor(dr_knee(g * band) * s->N + 0.5) / s->N;
      io[c][i] = (float)(dpath_out(&s->x, c, in, band, s->held[c], dirty, clean) / DRIVE_UNIT);
    }
  }
}
const rk_fx rk_fx_bitcrusher = { "BitCrusher", "VBitCrusherS", bitcrusher_ctl, B_N, crush_start, crush_set, crush_run, 0 };

/* ================================================================= DirtyDAC ================================== */
/* An old converter (manual: Frequency is "the sample-rate frequency of the DAC model", AntiAlias pulls a low-pass
 * down, Bits sets its steps). Measured 22 Dec 2026 on its 18 takes, then read by the lab's code reader (rack-q1,
 * statements 12 and 13; its model nulls the sines at -86 to -108 dB and the saws at -64 to -97):
 *   - two RBJ low-passes (Q 0.707, one corner) at Frequency x (1.5 - AntiAlias): y;
 *   - a ring modulator: y through three RBJ high-passes at 0.7 x Frequency (Q 0.707), times a triangle turning at
 *     Frequency (corners rounded within four steps of a turn), times 4, added to y: z. So the overtones above about
 *     0.7 x Frequency come back at Frequency +- each (the faint lines we measured);
 *   - no steps: z (1 - 1/N) plus, over N = 2^Bits, a smooth wave of a quarter step (z N less its nearest whole number,
 *     folded at a quarter, s = 2.32 q, 0.65 (s - s^3)) and a hiss of 4 e r, e following |left| + |right| of z
 *     (2^-5.4 s up, 2^-4.2 s down, to 1 %), r a draw of the original's random counter, 0..1, two a frame (left first)
 *     from the song's start.
 * The triangle's turn counts from 0 at the song's start (as BitCrusher's counter) in 32-bit numbers
 * that round down, the place before each step being the one heard (the corners are rounded by the step it goes to).
 * Its step starts at 0.0001 and every 64 frames takes a 64th of what is left to its value and adds that in each frame,
 * all in 32 bits rounding down (rack-q1, statement 12): so it stops a little short for good (1.28e-7 of a turn a frame
 * at 5 kHz, which our saws had measured as a loss of 1.25e-7; base saw -74 -> -88 dB in the reader's model). The
 * sound is in the inner unit while it is stepped (statement 13: Bits 8 -48 -> -93 dB there). */
enum { K_WET, K_FREQ, K_AA, K_BITS, K_N };
static const rk_ctl dirtydac_ctl[K_N] = { WET, { "Frequency", RK_HZ, RT_LIN, 1000, 10000, 10000, NULL }, PCT("AntiAlias", 0), { "Bits", RK_NUM, RT_LIN, 6, 16, 16, NULL } };
#define DAC_GLIDE 64
#ifndef DAC_UNIT
#define DAC_UNIT 0.98387
#endif
#ifndef DAC_EARLY
#define DAC_EARLY 0   /* frames before the song that they start (as BitCrusher's counter) */
#endif
typedef struct {
  rk_bq lp, hp; rk_bqz zl[2][2], zh[2][3]; double N, e, kup, kdown; float p, step, step_to, dinc; int g, placed; uint32_t x;
} dac_st;
RK_FITS(dac_st);
static inline double dac_draw(uint32_t *x) { double d = (double)(*x >> 9) / 4194304.0 - 1.0; *x = *x * 196314163u + 907633515u; return d; }
static void dac_set(rk_place *p) {
  dac_st *s = RK_ST_OF(dac_st, p); double hz = rk_clamp(p->v[K_FREQ], 1000, 10000), aa = rk_clamp(p->v[K_AA] / 100.0, 0, 1);
  s->N = pow(2.0, rk_clamp(p->v[K_BITS], 6, 16));
  rk_bq_set(&s->lp, BQ_LP, hz * (1.5 - aa), 0.707, 0, p->rate);
  rk_bq_set(&s->hp, BQ_HP, 0.7 * hz, 0.707, 0, p->rate);
  s->kup = pow(0.01, 1.0 / (p->rate * pow(2.0, -5.4))); s->kdown = pow(0.01, 1.0 / (p->rate * pow(2.0, -4.2)));
  s->step_to = rk_down32(hz / p->rate);
}
static void dac_start(rk_place *p) { dac_st *s = RK_ST_OF(dac_st, p); s->placed = 0; dac_set(p); }
/* one frame of the triangle's turn (the place before the step is the one heard) and of its step's glide */
static inline double dac_turn(dac_st *s) {
  double p = s->p;
  if (s->g == 0) s->dinc = rk_down32((double)s->step_to - s->step) / DAC_GLIDE;
  if (++s->g >= DAC_GLIDE) s->g = 0;
  s->p = rk_down32((double)s->p + s->step); if (s->p > 1.0f) s->p -= 1.0f;
  s->step = rk_down32((double)s->step + s->dinc);                     /* the step moves after it is used */
  return p;
}
static void dac_run(rk_place *p, float *l, float *r, int n) {
  dac_st *s = RK_ST_OF(dac_st, p); float *io[2] = { l, r };
  if (p->jumped || !s->placed) {   /* the triangle and the draws count from the song's start */
    double t = p->bpm > 0 ? p->beat * 60.0 / p->bpm : 0; long to = (t > 0 ? lround(t * p->rate) : 0) + DAC_EARLY;
    s->p = 0; s->step = 0.0001f; s->g = 0; s->x = 4277009102u;
    if (to > (1L << 24)) to = 1L << 24;
    for (long i = 0; i < to; i++) { dac_turn(s); dac_draw(&s->x); dac_draw(&s->x); }
    s->placed = 1;
  }
  for (int i = 0; i < n; i++) {
    double z[2], a, c, hi, lo, tri, m, ph = dac_turn(s);
    a = 4.0 * s->step_to; c = 4.0 * (ph < 1.0 - ph ? ph : 1.0 - ph) - 1.0;   /* the corners by the step it glides to */
    hi = c - 1 + a > 0 ? c - 1 + a : 0; lo = -c - 1 + a > 0 ? -c - 1 + a : 0;
    tri = c - hi * hi / a + lo * lo / a;
    for (int k = 0; k < 2; k++) {
      double y = rk_bq_run(&s->lp, &s->zl[k][1], rk_bq_run(&s->lp, &s->zl[k][0], DAC_UNIT * io[k][i])), h = y;
      for (int q = 0; q < 3; q++) h = rk_bq_run(&s->hp, &s->zh[k][q], h);
      z[k] = y + 4.0 * tri * h;
    }
    m = fabs(z[0]) + fabs(z[1]); s->e = m + (s->e - m) * (m > s->e ? s->kup : s->kdown);
    for (int k = 0; k < 2; k++) {
      double q = z[k] * s->N, sm, rr = 0.5 * (dac_draw(&s->x) + 1.0);
      q -= nearbyint(q);
      if (q > 0.25) q = 0.5 - q; else if (q < -0.25) q = -0.5 - q;
      sm = 2.32 * q; sm = 0.65 * (sm - sm * sm * sm);
      io[k][i] = (float)((z[k] * (1.0 - 1.0 / s->N) + (sm + 4.0 * s->e * rr) / s->N) / DAC_UNIT);
    }
  }
}
const rk_fx rk_fx_dirtydac = { "DirtyDAC", "VDirtyDAC", dirtydac_ctl, K_N, dac_start, dac_set, dac_run, 0 };

/* ================================================================= Enhancer ================================== */
/* Overtones added above Frequency (manual). As the code reader read it (rack-q1 statements 14 and 15; its model nulls
 * the ramps at -60 to -89 dB): v = an RBJ high-pass at Frequency (Q 0.707); e = an RBJ low-pass at 88.2 Hz (Q 0.707)
 * of |v| (the reader wrote 80 Hz, but its check numbers come out to five places only at 88.2, a thousandth of the
 * rate); v is folded where it stands above k e (v - 2 max(0, v - k e)), goes through the same high-pass again, and is
 * added to the input times 0.98872 x Amount. Mode is only k: 12 (I), -4 (II), -20 (III), -36 (IV). In I only sharp
 * spikes are folded; in II to IV everything that is not a spike lies above k e and comes out turned over, so the high
 * part is taken from the sound rather than added. A low saw is spikes after a high-pass, which is why its takes hardly
 * told the Modes apart (we had read them as one high-pass at 2.474 x Frequency, a look-alike on that saw). */
enum { E_WET, E_FREQ, E_MODE, E_AMOUNT, E_N };
static const rk_ctl enhancer_ctl[E_N] = { WET, { "Frequency", RK_HZ, RT_LIN, 1000, 10000, 5000, NULL }, { "Mode", RK_ENUM, RT_STEP, 0, 3, 1, "I\0II\0III\0IV\0" }, { "Amount", RK_DB, RT_AMP, -24, 24, 8, NULL } };
typedef struct { rk_bq hp, lp; rk_bqz z[2][3]; double g, k; } enh_st;
RK_FITS(enh_st);
static void enh_set(rk_place *p) {
  enh_st *s = RK_ST_OF(enh_st, p); static const double ks[4] = { 12, -4, -20, -36 }; int m = (int)(p->v[E_MODE] + 0.5f);
  rk_bq_set(&s->hp, BQ_HP, rk_clamp(p->v[E_FREQ], 1000, 10000), 0.707, 0, p->rate);
  rk_bq_set(&s->lp, BQ_LP, 88.2, 0.707, 0, p->rate);   /* the reader wrote 80 Hz; its check numbers need 88.2 */
  s->k = ks[m < 0 ? 0 : m > 3 ? 3 : m]; s->g = 0.98872 * rk_lin(p->v[E_AMOUNT]);
}
static void enh_start(rk_place *p) { enh_set(p); }
static void enh_run(rk_place *p, float *l, float *r, int n) {
  enh_st *s = RK_ST_OF(enh_st, p); float *io[2] = { l, r };
  for (int c = 0; c < 2; c++) for (int i = 0; i < n; i++) {
    double x = io[c][i], v = rk_bq_run(&s->hp, &s->z[c][0], x), e = rk_bq_run(&s->lp, &s->z[c][1], fabs(v)), over = v - s->k * e;
    if (over > 0) v -= 2 * over;
    io[c][i] = (float)(x + s->g * rk_bq_run(&s->hp, &s->z[c][2], v));
  }
}
const rk_fx rk_fx_enhancer = { "Enhancer", "VEnhancer", enhancer_ctl, E_N, enh_start, enh_set, enh_run, 0 };

/* ================================================================= Filter Mod ================================ */
/* A two-pole filter of several kinds (manual: 12 dB an octave, state-variable, self-ringing at high Res), a drive
 * before and one behind, its pitch pushed by a follower of the input and by the input itself. As the code reader
 * read it (trio-lab rack-q5, statements 1 to 5; its model nulls at -58 dB or better on all 24 takes): one section of
 * Amber Formants (a Chamberlin filter that saturates in both sums and Diode-damps), its cutoff from the original's
 * pow2, a low cut of 10 Hz last; and the follower a small circuit: two diodes charge a capacitor, a smoothing behind
 * it, the cutoff following the log2 of that, so that quiet sound pushes the cutoff far down. */
enum { F_WET, F_DRIVE, F_MODE, F_PITCH, F_RES, F_OUT, F_IN, F_EXT, F_ATTACK, F_RELEASE, F_ENV, F_FM, F_N };
static const rk_ctl filtermod_ctl[F_N] = { WET, { "Drive", RK_DB, RT_CUBE, RK_OFF_DB, 30, 0, NULL }, { "Mode", RK_ENUM, RT_STEP, 0, 4, 0, "Low\0Band\0Peak\0Notch\0High\0" }, { "Pitch", RK_ST, RT_LIN, -72, 72, 12, NULL },
  { "Res", RK_NUM, RT_LIN, 0, 1.2f, 0, NULL }, { "OutDrive", RK_DB, RT_CUBE, 0, 30, 0, NULL }, ONOFF("In", 1), ONOFF("ExtSidechain", 0),
  { "Attack", RK_MS, RT_LOG, 0.1f, 1000, 10, NULL }, { "Release", RK_MS, RT_LOG, 1, 10000, 100, NULL }, PCT("EnvDepth", 0), PCT("FMDepth", 0) };
#define FM_UNIT 0.98387
#ifndef FM_ROOT
#define FM_ROOT rk_qroot
#endif
typedef struct { double low, band; } fmod_cf;
typedef struct {
  fmod_cf f[2]; double dc[2], x1[2], i[2], V, sm;
  double drive, out, oct, q0, E, fm, R, smk, hk, dck; int mode, on;
} fmod_st;
RK_FITS(fmod_st);
/* the saturation in the section's sums */
static inline double fm_S(double u) { double u3; if (u > 20.0 / 3) u = 20.0 / 3; else if (u < -20.0 / 3) u = -20.0 / 3; u3 = u * u * u; return u - 0.0225 * u3 + 0.0016875 * fabs(u) * u3; }
/* the original's quick square root: exact at 0.5 and 2, 0.27 % low at 1 and 4 */
float rk_qroot(float x) {
  union { float f; uint32_t u; } a; float r;
  if (x <= 0) return 0;
  a.f = x; a.u = 0x5f3504f3u - (a.u >> 1); r = a.f;
  r = r * (1.5f - 0.5f * x * r * r);
  return x * r;
}
/* the original's quick log2: n - 2.1495896 + 3.0337445 m - 1.0388360 m^2 + 0.1546811 m^3 for 2^n m, m in 1..2 */
static double fm_lg(double v) {
  int n; double m = frexp(v, &n) * 2; n--;
  return n - 2.1495896 + m * (3.0337445 + m * (-1.0388360 + m * 0.1546811));
}
static void fmod_set(rk_place *p) {
  fmod_st *s = RK_ST_OF(fmod_st, p); const float *v = p->v; double fmd = rk_clamp(v[F_FM] / 100.0, 0, 1);
  s->drive = rk_lin(v[F_DRIVE]) / 0.3; s->out = 0.3 * rk_lin(rk_clamp(v[F_OUT], 0, 30)) / FM_UNIT;
  s->oct = v[F_PITCH] / 12.0; s->mode = (int)(v[F_MODE] + 0.5f); s->on = v[F_IN] > 0.5f;
  s->q0 = 2 - 2 * (double)FM_ROOT((float)rk_clamp(v[F_RES], 0, 1));
  s->E = 10 * rk_clamp(v[F_ENV] / 100.0, 0, 1); s->fm = 5 * fmd * fmd;
  s->R = 1.8e6 * rk_clamp(v[F_RELEASE], 1, 2000) / 1000.0;
  s->smk = 1 - exp(-1.0 / (3.854 * rk_clamp(v[F_ATTACK], 1, 1000) / 1000.0 * p->rate));
  s->hk = 1 - exp(-2 * RK_PI * 2.4 / p->rate); s->dck = 1 - exp(-2 * RK_PI * 10.0 / p->rate);
}
static void fmod_start(rk_place *p) {
  fmod_st *s = RK_ST_OF(fmod_st, p); rk_diode_tables(); memset(s, 0, sizeof *s); fmod_set(p);
}
/* the follower's two diodes and their shared 820 ohm: 820 (i1 + i2) + 0.0475 ln(i + 5.9e-9) + 0.90004486 = u - V,
 * no current below 0; from the last frame's currents, at most three Newton steps (the original's own solve) */
static void fm_diodes(double *i, const double *u, double V) {
  const double Is = 5.9e-9, Rs = 820, Vt = 0.0475, K = 0.90004486;
  int on[2] = { u[0] > V, u[1] > V };
  if (!on[0] && !on[1]) { i[0] = i[1] = 0; return; }
  for (int c = 0; c < 2; c++) if (on[c] && i[c] <= 0) i[c] = 1e-9;
  for (int it = 0; it < 3; it++) {
    double F[2], J00, J01, J10, J11, det, d0 = 0, d1 = 0, moved = 0;
    for (int c = 0; c < 2; c++) F[c] = on[c] ? Rs * (i[0] + i[1]) + Vt * log(i[c] + Is) + K - (u[c] - V) : 0;
    if (on[0] && on[1]) {
      J00 = Rs + Vt / (i[0] + Is); J01 = Rs; J10 = Rs; J11 = Rs + Vt / (i[1] + Is); det = J00 * J11 - J01 * J10;
      d0 = (F[0] * J11 - F[1] * J01) / det; d1 = (J00 * F[1] - J10 * F[0]) / det;
    } else if (on[0]) d0 = F[0] / (Rs + Vt / (i[0] + Is));
    else d1 = F[1] / (Rs + Vt / (i[1] + Is));
    i[0] -= d0; i[1] -= d1;
    for (int c = 0; c < 2; c++) {
      if (i[c] < 0) i[c] = 0;
      if (on[c]) { double m = fabs(c ? d1 : d0) / (i[c] > 1e-30 ? i[c] : 1e-30); if (m > moved) moved = m; }
    }
    if (moved < 0.001) break;
  }
  for (int c = 0; c < 2; c++) if (!on[c]) i[c] = 0;
}
static void fmod_run(rk_place *p, float *l, float *r, int n) {
  fmod_st *s = RK_ST_OF(fmod_st, p); float *io[2] = { l, r }; double dt = 1.0 / p->rate;
  if (!s->on) return;
  for (int k = 0; k < n; k++) {
    double x[2] = { FM_UNIT * l[k], FM_UNIT * r[k] }, env = 0, oct, f, rr, w0, c, w, q;
    if (s->E > 0) {   /* the follower */
      double u[2];
      for (int ch = 0; ch < 2; ch++) { double d = x[ch] - s->x1[ch]; s->x1[ch] += s->hk * d; u[ch] = fm_S(fabs(2 * s->E * d)); }
      fm_diodes(s->i, u, s->V);
      s->V += (s->i[0] + s->i[1] - s->V / s->R - s->V / 3.3e6) / 0.47e-6 * dt;
      s->sm += s->smk * (s->V - s->sm);
      env = s->E * (fm_lg(1 + s->sm) - 1);
    } else env = 0;
    oct = rk_clamp(s->oct + env, -10, 10);
    f = 261.6256 * rk_pow2(oct);
    rr = rk_clamp(f * dt * (1 + s->fm * x[0]), 0, 0.48);
    w0 = 2 * sin(RK_PI * rr); c = s->q0 * w0 * w0 / 6; w = w0 - c; q = s->q0 - c;
    for (int ch = 0; ch < 2; ch++) {
      fmod_cf *z = &s->f[ch]; double v = x[ch] * s->drive, high, y, o;
      z->low += w * fm_S(z->band);
      high = v - z->low - q * z->band - (z->band - rk_diode(z->band));
      z->band += w * fm_S(high);
      y = s->mode == 0 ? z->low : s->mode == 1 ? z->band : s->mode == 2 ? z->low - high : s->mode == 3 ? z->low + high : high;
      o = s->out * fm_S(y);
      y = o - s->dc[ch]; s->dc[ch] += s->dck * y;                           /* the 10 Hz low cut, last */
      io[ch][k] = (float)y;
    }
  }
}
const rk_fx rk_fx_filtermod = { "Filter Mod", "VFilterAutoS", filtermod_ctl, F_N, fmod_start, fmod_set, fmod_run, 0 };
