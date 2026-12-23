/* rack_int.h - what the files of RACK share: how a kind of effect describes itself, and the small parts most of them
 * are built from. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#ifndef RACK_INT_H
#define RACK_INT_H
#include "rack.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#define RK_PI 3.14159265358979323846
#define RK_BLOCK 16            /* controls are worked out once for this many frames */
#define RK_MAXCTL 40           /* the most controls a kind has (PatternDelay: 37) */
#define RK_MAXMOVE 96          /* the most moves read for one place (the most in any of the 584 presets counted: 31) */
#define RK_STATE 1536          /* doubles of room a place gives its effect; delay memory comes from the pool instead */
#define RK_OFF_DB (-200.f)     /* "-oo dB" */

/* what a control's text means; the natural value is in the unit on the right */
enum { RK_NUM,                 /* a bare number                                  as written */
       RK_PCT,                 /* "50 %"                                         percent */
       RK_DB,                  /* "-6 dB", "-oo dB", "0.5 mdB"                   dB */
       RK_HZ,                  /* "80 Hz", "5.9 kHz"                             Hz */
       RK_MS,                  /* "10 ms", "1.2 s"                               ms */
       RK_ST,                  /* "+12 st"                                       semitones */
       RK_DEG,                 /* "180 deg"                                      degrees */
       RK_ONOFF,               /* "on" / "off"                                   1 / 0 */
       RK_ENUM,                /* one word of the kind's list                    its place in the list */
       RK_NOTE,                /* "1/8d note", "2 note", "1/16T"                 whole notes (1/4 = 0.25) */
       RK_PAN };               /* "C", "-76", "+38"                              -100..100 */
/* how a control's way from bottom (0) to top (1) is laid out: what a slot's hundredths walk along */
enum { RT_LIN,                 /* a straight line in the natural unit */
       RT_LOG,                 /* a straight line in its logarithm (frequencies, times) */
       RT_DBOO,                /* dB with "-oo" at the very bottom */
       RT_AMP,                 /* a level, gain = 2^x - c with x straight on the way (c 0.016367754: "-oo" when lo is
                                  RK_OFF_DB); the original's own way for Gain's Amp and others (rack-q8, way A) */
       RT_CUBE,                /* a level, gain = x^3 with x straight on the way (x 0 when lo is RK_OFF_DB); Drive,
                                  BitCrusher, FreqShift, RingMod and Filter Mod's levels (rack-q8, way B) */
       RT_ATAN,                /* dB = 8 tan(x), x straight on the way: the gains of EQ, EQ-6F and PitchEQ (rack-q10) */
       RT_STEP,                /* whole steps from lo to hi (switches, lists, counts) */
       RT_NOTES };             /* the list of note lengths between lo and hi */

typedef struct {
  const char *name;            /* as in the file */
  unsigned char kind, taper;
  float lo, hi, def;           /* the whole way and where it stands when the file does not say, natural; a way that
                                  falls (Bits, Q) has lo above hi */
  const char *names;           /* RK_ENUM: the words, each ended by a 0, the list by another */
} rk_ctl;

typedef struct rk_place rk_place;
typedef struct {
  const char *name, *cls;      /* "FXverb", "VDSPFXpansionReverb" */
  const rk_ctl *ctl; int nctl; /* ctl[0] is always WetMix */
  void (*start)(rk_place *p);  /* state to silence; delay memory is asked for here, with rk_take */
  void (*set)(rk_place *p);    /* p->v[] changed: work the coefficients out again */
  void (*run)(rk_place *p, float *l, float *r, int n);   /* n <= RK_BLOCK, in place, all wet */
  int both_full;               /* WetMix: 0 = a straight line from dry to wet; 1 = both at full in the middle (dry
                                  min(1, 2 - 2w), wet min(1, 2w)), as the Delay and TinCanVerb measure */
} rk_fx;

struct rk_place {
  rack *rk; const rk_fx *fx;
  double rate, bpm, beat;     /* beat: where the song stands at the head of the block being worked */
  long host;                  /* frames since the host's buffers were counted from, at the head of that block */
  long call;                  /* frames in the host's present call (0: not known), counted from where host is 0 */
  int jumped, song_gen;       /* jumped: the song was set (rack_song, rack_reset) since this place last worked; waves that
                                 run on the song's clock take their place from beat then, and count on by themselves */
  float nat[RK_MAXCTL];        /* each control as the file has it, natural */
  float pos[RK_MAXCTL];        /* the same as a place on its way, 0..1 */
  float v[RK_MAXCTL];          /* as it is played now, natural */
  float at[RK_MAXCTL];         /* as it is played now, as a place on its way (its own place plus each slot's depth x value) */
  unsigned char moved[RK_MAXCTL];
  struct { unsigned char ctl, slot; float depth; } move[RK_MAXMOVE];
  int nmove;
  float wet, wet_was;          /* 0..1 */
  int fresh;                   /* set() has not run since start() */
  double st[RK_STATE];
};

/* delay memory from the rack's pool, silent; never NULL: when the pool is spent it gives what is left, at least `least`
 * frames (out of a small reserve), and *got says how many */
float *rk_take(rk_place *p, size_t want, size_t least, size_t *got);

double rk_pos_of(const rk_ctl *c, double nat);      /* where a natural value stands on the control's way, 0..1 */
double rk_nat_of(const rk_ctl *c, double pos);
int rk_text_value(const rk_ctl *c, const char *s, const char *e, float *out);   /* 1 = read */
const rk_fx *rk_kind(int i);
#define RK_KINDS 29

/* the kinds (each in its family's file) */
extern const rk_fx rk_fx_gain, rk_fx_eqfilter, rk_fx_eq, rk_fx_eq6f, rk_fx_pitcheq, rk_fx_formants,
  rk_fx_delay, rk_fx_dirtydelay, rk_fx_patterndelay, rk_fx_fxverb, rk_fx_tincan,
  rk_fx_amberchorus, rk_fx_chorus, rk_fx_flanger, rk_fx_phaser, rk_fx_phasearray, rk_fx_freqshift, rk_fx_ringmod, rk_fx_ringanalog,
  rk_fx_drive, rk_fx_bitcrusher, rk_fx_dirtydac, rk_fx_enhancer, rk_fx_filtermod,
  rk_fx_compchan, rk_fx_compbus, rk_fx_compvca, rk_fx_noisegate, rk_fx_envshaper;

/* ---------------------------------------------------------------- small parts ---------------------------------- */
static inline double rk_lin(double db) { return db <= RK_OFF_DB + 1 ? 0.0 : pow(10.0, db / 20.0); }
static inline double rk_clamp(double x, double lo, double hi) { return x >= lo ? (x <= hi ? x : hi) : lo; }   /* NaN gives lo */
static inline double rk_st(double st) { return pow(2.0, st / 12.0); }

/* one pole, the trapezoid's way (right up to half the rate): low = rk_p1_lp, high = in - low */
typedef struct { double g, s; } rk_p1;
static inline void rk_p1_set(rk_p1 *f, double hz, double rate) {
  double w = hz / rate; if (w > 0.49) w = 0.49; if (w < 1e-7) w = 1e-7;
  double g = tan(RK_PI * w); f->g = g / (1 + g);
}
static inline double rk_p1_lp(rk_p1 *f, double x) { double v = (x - f->s) * f->g, y = v + f->s; f->s = y + v; return y; }

/* two poles and two zeros (Robert Bristow-Johnson's "Audio EQ Cookbook" forms), played transposed */
typedef struct { double b0, b1, b2, a1, a2; } rk_bq;
typedef struct { double z1, z2; } rk_bqz;
static inline double rk_bq_run(const rk_bq *c, rk_bqz *z, double x) {
  double y = c->b0 * x + z->z1; z->z1 = c->b1 * x - c->a1 * y + z->z2; z->z2 = c->b2 * x - c->a2 * y; return y;
}
enum { BQ_LP, BQ_HP, BQ_BP, BQ_NOTCH, BQ_PEAK, BQ_LOSHELF, BQ_HISHELF, BQ_AP, BQ_LP1, BQ_HP1 };
/* 32-bit arithmetic that rounds down, towards minus infinity, at every step, as the original's FXverb shelves are
 * worked (rack-q10). A product of two 32-bit numbers is exact in 64 bits, so rounding it down once is the same; a sum
 * also carries the bits a 64-bit sum would lose (Knuth's two-sum), so a true sum just under a 32-bit number goes down */
static inline float rk_down32(double s);
static inline float rk_mul_down(float a, float b) { return rk_down32((double)a * (double)b); }
static inline float rk_sum_down(float a, float b) {
  double s = (double)a + (double)b, bb = s - a, e = (a - (s - bb)) + (b - bb); float f = rk_down32(s);
  if (e < 0 && (double)f == s) f = nextafterf(f, -INFINITY);
  return f;
}
/* direct form one, y = ((b2 x2 + b1 x1 + b0 x) - a1 y1) - a2 y2, every product and sum rounded down */
typedef struct { float b0, b1, b2, a1, a2; } rk_bqd;
typedef struct { float x1, x2, y1, y2; } rk_bqdz;
static inline float rk_bqd_run(const rk_bqd *c, rk_bqdz *z, float x) {
  float t = rk_sum_down(rk_mul_down(c->b2, z->x2), rk_mul_down(c->b1, z->x1));
  t = rk_sum_down(t, rk_mul_down(c->b0, x)); t = rk_sum_down(t, -rk_mul_down(c->a1, z->y1)); t = rk_sum_down(t, -rk_mul_down(c->a2, z->y2));
  z->x2 = z->x1; z->x1 = x; z->y2 = z->y1; z->y1 = t; return t;
}
/* the cookbook's shelf (hi 1: high, 0: low; Q 0.7072) worked as the original works it: in 64 bits over a0 already cut
 * down to 32 bits, each coefficient then cut down to 32 bits (the code reader's five, rack-q10, come out exactly) */
static inline void rk_shelf32(rk_bqd *c, int hi, double hz, double db, double rate) {
  double A = pow(10.0, db / 40.0), w = 2 * RK_PI * hz / rate, cs = cos(w), q = sin(w) * sqrt(A) / 0.7072, m = A - 1, a0;
  double b0, b1, b2, a1, a2, sg = hi ? -1 : 1;
  b0 = A * ((A + 1 - sg * m * cs) + q); b1 = sg * 2 * A * (m - sg * (A + 1) * cs); b2 = A * ((A + 1 - sg * m * cs) - q);
  a0 = A + 1 + sg * m * cs + q; a1 = -sg * 2 * (m + sg * (A + 1) * cs); a2 = (A + 1 + sg * m * cs) - q;
  a0 = rk_down32(a0);
  c->b0 = rk_down32(b0 / a0); c->b1 = rk_down32(b1 / a0); c->b2 = rk_down32(b2 / a0); c->a1 = rk_down32(a1 / a0); c->a2 = rk_down32(a2 / a0);
}
/* the original's own curves, shared by kinds (rack_dirt.c): its Diode curve as Drive reads it (a place every 1/32,
 * straight between, held at |u| = 31.94; rk_diode_tables first, once) and its cubic for 2^x, in plain numbers */
void rk_diode_tables(void);
double rk_diode(double u);
double rk_pow2(double x);
double rk_pow2_32(double x);   /* the same in 32-bit numbers, each step rounding down */
float rk_qroot(float x);       /* the original's quick square root (one Newton step on a guess) */
void rk_bq_set(rk_bq *c, int kind, double hz, double q, double db, double rate);
static inline void rk_bq_flat(rk_bq *c) { c->b0 = 1; c->b1 = c->b2 = c->a1 = c->a2 = 0; }
double rk_bq_gain(const rk_bq *c, double hz, double rate);        /* what it does to a sine of hz, as a factor */

/* a state-variable filter the trapezoid's way (Zavalishin, "The Art of VA Filter Design", 3.10): low, band and high
 * at once, safe to sweep every sample */
typedef struct { double g, k, a1, a2, a3, s1, s2; } rk_svf;
static inline void rk_svf_set(rk_svf *f, double hz, double q, double rate) {
  double w = hz / rate; if (w > 0.49) w = 0.49; if (w < 1e-6) w = 1e-6;
  f->g = tan(RK_PI * w); f->k = 1 / (q < 0.05 ? 0.05 : q);
  f->a1 = 1 / (1 + f->g * (f->g + f->k)); f->a2 = f->g * f->a1; f->a3 = f->g * f->a2;
}
static inline void rk_svf_run(rk_svf *f, double x, double *lp, double *bp, double *hp) {
  double v3 = x - f->s2, v1 = f->a1 * f->s1 + f->a2 * v3, v2 = f->s2 + f->a2 * f->s1 + f->a3 * v3;
  f->s1 = 2 * v1 - f->s1; f->s2 = 2 * v2 - f->s2;
  *lp = v2; *bp = v1; *hp = x - f->k * v1 - v2;
}

/* Hal Chamberlin's state-variable filter ("Musical Applications of Microprocessors"), which the original's pattern echo
 * proves to use: its band output leads the trapezoid's by half a frame, and a null hears that. damp = 1/Q. */
typedef struct { double f, q, lo, bd; } rk_csvf;
static inline void rk_csvf_set(rk_csvf *s, double hz, double damp, double rate) {
  double w = hz / rate, top; if (w > 0.24) w = 0.24;
  s->f = 2 * sin(RK_PI * w); s->q = damp < 0.002 ? 0.002 : damp;
  top = -s->q + sqrt(s->q * s->q + 3.9); if (s->f > top) s->f = top;     /* past this it would no longer come to rest */
  if (s->f * s->q > 1.95) s->f = 1.95 / s->q;
}
static inline void rk_csvf_run(rk_csvf *s, double x, double *lo, double *bd, double *hi) {
  s->lo += s->f * s->bd; *hi = x - s->lo - s->q * s->bd; s->bd += s->f * *hi; *lo = s->lo; *bd = s->bd;
}

/* a line of delay: write one, read any number of frames back (whole, or between two with a straight line or with
 * Hermite's curve through four) */
typedef struct { float *b; int n, w; } rk_dl;
static inline void rk_dl_put(rk_dl *d, float x) { d->b[d->w] = x; if (++d->w >= d->n) d->w = 0; }
static inline float rk_dl_at(const rk_dl *d, int back) {            /* back >= 1: 1 = the frame put last */
  back = back < 1 ? 1 : back > d->n ? d->n : back;                 /* never outside the line, whatever is asked */
  int i = d->w - back; if (i < 0) i += d->n; return d->b[i];
}
static inline float rk_dl_lin(const rk_dl *d, double back) {
  if (back < 1) back = 1;
  if (back > d->n - 2) back = d->n - 2;
  int i = (int)back; float f = (float)(back - i), a = rk_dl_at(d, i), b = rk_dl_at(d, i + 1); return a + f * (b - a);
}
static inline float rk_dl_herm(const rk_dl *d, double back) {
  if (back < 2) back = 2;
  if (back > d->n - 3) back = d->n - 3;
  int i = (int)back; float f = (float)(back - i);
  float xm = rk_dl_at(d, i - 1), x0 = rk_dl_at(d, i), x1 = rk_dl_at(d, i + 1), x2 = rk_dl_at(d, i + 2);
  float c = (x1 - xm) * 0.5f, v = x0 - x1, w = c + v, a = w + v + (x2 - x0) * 0.5f, b = w + a;
  return ((a * f - b) * f + c) * f + x0;
}

/* a 32-bit number rounded down (towards minus infinity), as the original's counters step */
static inline float rk_down32(double s) { float f = (float)s; if ((double)f > s) f = nextafterf(f, -INFINITY); return f; }

/* Lagrange's cubic through the four frames around the point, two on each side */
static inline double rk_dl_lag(const rk_dl *d, double back) {
  if (back < 2) back = 2;
  if (back > d->n - 3) back = d->n - 3;
  int i = (int)back; double f = back - i;
  double xm = rk_dl_at(d, i - 1), x0 = rk_dl_at(d, i), x1 = rk_dl_at(d, i + 1), x2 = rk_dl_at(d, i + 2);
  return -f * (f - 1) * (f - 2) / 6 * xm + (f + 1) * (f - 1) * (f - 2) / 2 * x0 - (f + 1) * f * (f - 2) / 2 * x1 + (f + 1) * f * (f - 1) / 6 * x2;
}

/* knee(v): v held to -2..2, then v - v^3 / 4 + |v| v^3 / 16 (1 at 2 and flat there): the original's soft clip */
static inline double rk_knee(double v) { double v3; if (v > 2) v = 2; else if (v < -2) v = -2; v3 = v * v * v; return v - v3 / 4 + fabs(v) * v3 / 16; }
/* the original's random counter (cypher2-q9): a draw of -1..1, then the counter steps; RK_DRAW_SEED where it starts */
#define RK_DRAW_SEED 4277009102u
static inline double rk_draw(uint32_t *x) { double d = (double)(*x >> 9) / 4194304.0 - 1.0; *x = *x * 196314163u + 907633515u; return d; }

/* the original's blocks of work: at most `block` frames (64 at 88.2 kHz), cut at each tick of the song (96 a beat), at
 * each of the host's buffers (512 frames of 44.1 kHz in the lab, counted as rack_host_call says) and at the end of the
 * host's call when it is known (rack-q11, statement 8: a block never runs into the next call). `at` counts
 * frames from the effect's making, i is the frame of this run (the song stands at p->beat at i = 0). Gives where the
 * block that starts at `at` ends. Not cut at notes, which the rack does not hear (the code reader: barely heard). */
static inline long rk_block_end(const rk_place *p, long at, int i, int block) {
  long e = at + block, hb; double k = p->rate / 44100.0;
  if (p->bpm > 0) {
    double T = 44100.0 * 60.0 / (p->bpm * 96.0), sf = p->beat * 60.0 / p->bpm * p->rate + i, h = sf / k;   /* song frames */
    double tick = k * floor((floor(h / T + 1e-9) + 1) * T); long dt = (long)lround(tick - sf);
    if (dt > 0 && at + dt < e) e = at + dt;
  }
  hb = (long)lround(512 * k); if (hb > 0) { long h = p->host + i, b = at + (hb - h % hb); if (b < e) e = b; }
  if (p->call > 0) { long b = at + (p->call - (p->host + i)); if (b > at && b < e) e = b; }
  return e;
}

/* follows a value without steps: a straight line to each new target over one block */
typedef struct { float now, step; } rk_ramp;
static inline void rk_ramp_to(rk_ramp *r, float target, int n) { r->step = n > 0 ? (target - r->now) / (float)n : 0; if (n <= 0) r->now = target; }
static inline float rk_ramp_next(rk_ramp *r) { r->now += r->step; return r->now; }

/* a first-order low cut beside the low-pass above: what the low-pass leaves */
static inline double rk_p1_hp(rk_p1 *f, double x) { return x - rk_p1_lp(f, x); }

/* the plainest one-pole, y += a (x - y) with a = 1 - exp(-2 pi hz / rate): the form the original's echo and tone cuts
 * show (a cut far above the rate's half then leaves a frame all but whole, where the trapezoid's form would smear it) */
typedef struct { double a, s; } rk_c1;
static inline void rk_c1_set(rk_c1 *f, double hz, double rate) { if (!(hz > 0)) hz = 0; if (hz > rate) hz = rate; f->a = 1.0 - exp(-2.0 * RK_PI * hz / rate); }
static inline double rk_c1_lp(rk_c1 *f, double x) { f->s += f->a * (x - f->s); return f->s; }
static inline double rk_c1_hp(rk_c1 *f, double x) { f->s += f->a * (x - f->s); return x - f->s; }

/* a level follower: up with one time, down with another (both as the factor a frame keeps) */
typedef struct { double up, down, v; } rk_env;
static inline void rk_env_set(rk_env *e, double up_ms, double down_ms, double rate) {
  e->up = up_ms > 0 ? exp(-1000.0 / (up_ms * rate)) : 0; e->down = down_ms > 0 ? exp(-1000.0 / (down_ms * rate)) : 0;
}
static inline double rk_env_run(rk_env *e, double x) { double k = x > e->v ? e->up : e->down; e->v = x + k * (e->v - x); return e->v; }

#define RK_C4 261.6255653      /* where "0 st" of a Pitch control lies: measured on the ring modulator, the shifter and PitchEQ */
#define RK_TINY 1e-18          /* kept in every loop that feeds itself, so that a dying sound never turns into denormal numbers */
/* the length of a note value in seconds: a whole note is four beats. LAW seconds: with a Sync switch at "Seconds" the
 * same list of lengths is read as at 120 beats a minute ("31 ms to 4 seconds" in the manual = 1/64 to two whole notes) */
static inline double rk_note_s(const rk_place *p, double notes, int in_seconds) { return notes * 240.0 / (in_seconds ? 120.0 : p->bpm); }
static inline double rk_db(double lin) { return 20.0 * log10(lin > 1e-10 ? lin : 1e-10); }

#define RK_ST_OF(type, p) ((type *)(void *)(p)->st)
#define RK_FITS(type) typedef char type##_fits[sizeof(type) <= RK_STATE * sizeof(double) ? 1 : -1]
#endif
