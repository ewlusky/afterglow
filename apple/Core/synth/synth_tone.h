/* synth_tone.h - what the drive, the equalizer, the phaser and the compressor are made of, both sides at once.
 * How they stand in the row of effects, and how time and sleep work there, is synth_fx.h's and synth_fx.c's.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * Written for this synth from what is published:
 *   drive       the mean of a bend over the triangle of three samples, as in the voices' filter (synth_filt.h names Bilbao,
 *               Esqueda, Parker and Valimaki, 2017), here at four times the host's rate: a hard edge needs both
 *   equalizer   M. Vicanek, "Matched Second Order Digital Filters" (2016): the poles where the analog filter has them, and
 *               zeros such that the curve is the analog one's at 0 Hz, at its middle and at half the rate. So a band near the
 *               top keeps its shape, where the usual way (the bilinear one) squeezes it. The analog models are those of
 *               R. Bristow-Johnson's "Cookbook". It runs as a state-variable filter (A. Simper), which may be turned while
 *               it sounds
 *   phaser      all-passes of one pole, a loop round them that is solved for on every sample (V. Zavalishin, "The Art of VA
 *               Filter Design"); what is heard is the loop's inside and its end together, so a notch is a notch at any feedback
 *   compressor  D. Giannoulis, M. Massberg and J. Reiss, "Digital Dynamic Range Compressor Design" (J. AES 60, 2012):
 *               forwards, in decibels, a soft knee, and a detector that smooths what is to be taken away, not the sound */
#ifndef SYNTH_TONE_H
#define SYNTH_TONE_H
#include "include/synthcore.h"
#include "synth_math.h"
#include "synth_down.h"
#include "synth_filt.h"

#define TONE_PI 3.14159265358979323846
#define TONE_DB (3.32192809488736 / 20)         /* decibels to octaves of height */

/* The left side and the right in one (synth_filt.h does the same with four voices) */
typedef double two __attribute__((vector_size(16)));
typedef int64_t two_if __attribute__((vector_size(16)));
SIDE two two_of(double v) { return (two){ v, v }; }
SIDE two two_pick(two_if m, two a, two b) { return (two)((m & (two_if)a) | (~m & (two_if)b)); }
SIDE int two_any(two_if m) { return (m[0] | m[1]) != 0; }
SIDE two two_size(two v) { return (two)((two_if)v & INT64_MAX); }
SIDE two two_clip(two v, double end) { v = two_pick(v > end, two_of(end), v); return two_pick(v < -end, two_of(-end), v); }

/* sm_sine's elder brother: to the last places of a double, for an x in turns */
SIDE two two_sine(two x)
{
  const double whole = 6755399441055744.0;                       /* 3 * 2^51: what is added to it has no room for a fraction */
  x -= (x + whole) - whole;
  x = two_pick(x > 0.25, 0.5 - x, x);
  x = two_pick(x < -0.25, -0.5 - x, x);
  const two t = x * (2 * TONE_PI), q = t * t;
  two p = q * (-1.0 / 121645100408832000.0) + 1.0 / 355687428096000.0;
  p = p * q - 1.0 / 1307674368000.0; p = p * q + 1.0 / 6227020800.0; p = p * q - 1.0 / 39916800;
  p = p * q + 1.0 / 362880; p = p * q - 1.0 / 5040; p = p * q + 1.0 / 120; p = p * q - 1.0 / 6;
  return t + t * q * p;
}
static inline double tone_sine(double x) { return two_sine(two_of(x))[0]; }

/* ---- the drive -----------------------------------------------------------------------------------------------------
   The curves, each with slope 1 in the middle, and each one's integral and that one's:
     Soft  the filter's own bend, flat at full scale
     Tube  the same, about a middle that shifts with how loud it is, as a valve's does: so one half of a wave is bent before
           the other, at any strength, and that makes the even overtones
     Hard  a wire up to full scale, and an edge
     Fold  what goes over the top comes back down, and up again: a sine */
#define FOLD_1 (2 / TONE_PI)
#define FOLD_2 (4 / (TONE_PI * TONE_PI))
#define FOLD_3 (8 / (TONE_PI * TONE_PI * TONE_PI))
static inline double tone_size(double v) { return v < 0 ? -v : v; }
#define FLAT_Q(uu) ((uu) * (1 / (FILT_FLAT * FILT_FLAT)))
SIDE two tone_bend(int kind, two v)
{
  if (kind == SYNTH_DRIVE_KIND_FOLD) return FOLD_1 * two_sine(0.25 * v);
  if (kind == SYNTH_DRIVE_KIND_HARD) return two_clip(v, 1);
  const two u = two_clip(v, FILT_FLAT), q = FLAT_Q(u * u);
  return u * (1 - q * (2 / 3.0 - q * 0.2));
}
SIDE two tone_slope(int kind, two v)
{
  if (kind == SYNTH_DRIVE_KIND_FOLD) return two_sine(0.25 * v + 0.25);
  if (kind == SYNTH_DRIVE_KIND_HARD) return two_pick(two_size(v) < 1, two_of(1), two_of(0));
  const two u = two_clip(v, FILT_FLAT), p = 1 - FLAT_Q(u * u);
  return p * p;
}
SIDE two tone_once(int kind, two v)
{
  if (kind == SYNTH_DRIVE_KIND_FOLD) return -FOLD_2 * two_sine(0.25 * v + 0.25);
  const two u = two_clip(v, kind == SYNTH_DRIVE_KIND_HARD ? 1 : FILT_FLAT), uu = u * u, d = two_size(v - u);
  if (kind == SYNTH_DRIVE_KIND_HARD) return 0.5 * uu + d;
  const two q = FLAT_Q(uu);
  return uu * (0.5 - q * (1 / 6.0 - q * (1 / 30.0))) + d;
}
SIDE two tone_twice(int kind, two v)
{
  if (kind == SYNTH_DRIVE_KIND_FOLD) return -FOLD_3 * two_sine(0.25 * v);
  const two u = two_clip(v, kind == SYNTH_DRIVE_KIND_HARD ? 1 : FILT_FLAT), uu = u * u, d = v - u, far = 0.5 * two_size(d);
  if (kind == SYNTH_DRIVE_KIND_HARD) return uu * u * (1 / 6.0) + d * (0.5 * uu + far);
  const two q = FLAT_Q(uu);
  return uu * u * (1 / 6.0 - q * (1 / 30.0 - q * (1 / 210.0))) + d * (uu * (0.5 - q * (1 / 6.0 - q * (1 / 30.0))) + far);
}

/* A bend at work: the two samples before, the last one's second integral, the last divided difference; and the last two
   means. (synth_filt.h, filt_mean, says it for four voices at once.) */
typedef struct { two x1, x2, f1, d1, y1, y2; } tone_bent;
static inline tone_bent tone_unbent(int kind) { return (tone_bent){ .f1 = tone_twice(kind, two_of(0)), .d1 = tone_once(kind, two_of(0)) }; }
#define TONE_MOST (4 * SYNTH_GRID)
/* The mean of three takes from the top, and by two ways, each given back by three taps of its own. What the bend makes new
   comes of samples that lie all but on a line, and loses what a mean over a line of time loses (1/12: a quarter of a dB at
   18 kHz). What was there before lies on no line: up there it loses 1 dB, and gets the rest of it back before it is bent. */
#define TONE_AFTER (1 / 12.0)
#define TONE_AHEAD 0.3
/* n samples of v bent into y, two samples late: one for the mean of three, and one for the taps after it */
SIDE void tone_bends(int kind, tone_bent *b, const two *v, two *y, int n)
{
  two x1 = b->x1, x2 = b->x2, f1 = b->f1, d1 = b->d1, y1 = b->y1, y2 = b->y2;
  for (int i = 0; i < n; i++) {
    const two x = v[i], f = tone_twice(kind, x), step = x - x1, wide = x - x2;
    two d = (f - f1) / step, m;
    two_if near = two_size(step) < FILT_NEAR;
    if (two_any(near)) { const two at = 0.5 * (x + x1); d = two_pick(near, tone_once(kind, at) + step * step * (1 / 24.0) * tone_slope(kind, at), d); }
    m = 2 * (d - d1) / wide;
    near = two_size(wide) < FILT_NEAR;
    if (two_any(near)) {
      const two at = 0.5 * (x + x2), off = at - x1, from = 2 / off * (tone_once(kind, at) + (f1 - tone_twice(kind, at)) / off);
      m = two_pick(near, two_pick(two_size(off) < FILT_NEAR, tone_bend(kind, (x + x1 + x2) * (1 / 3.0)), from), m);
    }
    x2 = x1; x1 = x; f1 = f; d1 = d;
    y[i] = y1 + TONE_AFTER * (2 * y1 - m - y2);
    y2 = y1; y1 = m;
  }
  *b = (tone_bent){ x1, x2, f1, d1, y1, y2 };
}
static inline void tone_bends_as(int kind, tone_bent *b, const two *v, two *y, int n)
{
  switch (kind) {
  case SYNTH_DRIVE_KIND_FOLD: tone_bends(SYNTH_DRIVE_KIND_FOLD, b, v, y, n); return;
  case SYNTH_DRIVE_KIND_HARD: tone_bends(SYNTH_DRIVE_KIND_HARD, b, v, y, n); return;
  default: tone_bends(SYNTH_DRIVE_KIND_SOFT, b, v, y, n);
  }
}

#define TONE_NOTE 0.25          /* how high one note's wave stands where the effects begin (VOICE_GAIN in synth.c): what drive and
                                   compressor leave as loud as it is */
#define TUBE_LEAN 0.4           /* its middle shifts by so much of the mean height of the sound */
#define TUBE_S 0.030            /* and follows that so fast */
/* the gain behind a bend, so that a tone as high as a note is as loud as it was: from the powers of 64 points of its wave
   (as many as Fold at its strongest needs) */
static inline double tone_tame(int kind, double gain)
{
  two sum = { 0 }, power = { 0 };
  const double lean = kind == SYNTH_DRIVE_KIND_TUBE ? -TUBE_LEAN * TONE_NOTE * (2 / TONE_PI) : 0;
  for (int i = 0; i < 64; i += 2) {
    const two y = tone_bend(kind, gain * (TONE_NOTE * two_sine((two){ i + 0.5, i + 1.5 } * (1 / 128.0) - 0.25) + lean));
    sum += y; power += y * y;
  }
  const double mean = (sum[0] + sum[1]) * (1 / 64.0);
  return TONE_NOTE * sm_root(0.5 / ((power[0] + power[1]) * (1 / 64.0) - mean * mean + 1e-30));
}

/* down_chains for both sides */
SIDE void two_chains(const double *c, two *x, two *y, int n, two *one, two *other)
{
  two a = *one, b = *other;
  for (int i = 0; i < n; i += 2) {
    const two ya = c[i] * (a - y[i]) + x[i], yb = c[i + 1] * (b - y[i + 1]) + x[i + 1];
    x[i] = a; y[i] = a = ya;
    x[i + 1] = b; y[i + 1] = b = yb;
  }
  *one = a; *other = b;
}
typedef struct { two x[DOWN_N], y[DOWN_N]; } tone_down;         /* the host's rate to the voices' and back (synth_down.h) */
/* Twice the rate again, from 88.2 kHz up: there it need only keep what is heard, up to 20 kHz, and what would come back down
   there, over 68 kHz: four all-passes for 125 dB (synth_down.h has the paper). */
#define WIDE_N 4
typedef struct { two x[WIDE_N], y[WIDE_N]; } tone_wide;
static const double WIDE_C[WIDE_N] = { 0.0400334454815921, 0.16277411944092796, 0.381270005750561, 0.7377101025982684 };
SIDE void wide_up(tone_wide *w, two x, two *out)
{
  two a = x, b = x;
  two_chains(WIDE_C, w->x, w->y, WIDE_N, &a, &b);
  out[0] = a; out[1] = b;
}
SIDE two wide_down(tone_wide *w, const two *in)
{
  two a = in[1], b = in[0];
  two_chains(WIDE_C, w->x, w->y, WIDE_N, &a, &b);
  return 0.5 * (a + b);
}
#define TONE_LATE 4             /* samples: the straight sound waits for the bent one: one for the taps ahead of the bend, two for it, one for its high cut, */
#define TONE_OPEN 0.25          /* which stands here, of the upper rate, when it is open */

/* u: the last samples, brought up; [1]: the kind before this one, on its way out */
typedef struct {
  tone_down up, to;
  tone_wide up2, to2;
  tone_bent bent[2];
  two u[TONE_LATE], cut[2], loud, still;
} tone_drive;

/* ---- the equalizer ------------------------------------------------------------------------------------------------- */
/* a band as it runs: what the two integrators are given and give, and how much of the sound, of the band and of the low
   end comes to it */
typedef struct { double a1, a2, a3, m0, m1, m2; } tone_set;
enum { TONE_BELL, TONE_LOW, TONE_HIGH };

/* hz: a share of the rate, up to 0.45; width: 1/Q */
static inline tone_set tone_band(int kind, double decibels, double hz, double width)
{
  /* Every band is made as one that lifts, a bell or a low shelf. One that takes away is that one turned round, and a high
     shelf is a low one that takes away, and the whole louder: on paper the same, and exact up to the top. */
  const double lift = tone_size(decibels), A = sm_exp2(lift * (0.5 * TONE_DB)), w = 2 * TONE_PI * hz;
  const int bell = kind == TONE_BELL, turned = kind == TONE_HIGH ? decibels > 0 : decibels < 0;
  const double rA = sm_root(A), n0 = bell ? 1 : A, n1 = bell ? A * width : A * rA * width, n2 = bell ? 1 : A * A;
  const double d0 = bell ? 1 : A, d1 = bell ? width / A : rA * width, d2 = 1;
  /* its poles: at rp, and damped by z */
  const double rp = w * sm_root(d2 / d0), z = 0.5 * d1 / sm_root(d0 * d2);
  double sum, turn, last;                                        /* 1 + a1 + a2, 1 - a1 + a2, a2 */
  if (z < 1) {
    const double r = sm_exp2(-1.44269504088896 * z * rp), half = tone_sine(rp * sm_root(1 - z * z + 1e-300) * (0.25 / TONE_PI)), s = 4 * r * half * half;
    sum = (1 - r) * (1 - r) + s; turn = (1 + r) * (1 + r) - s; last = r * r;
  } else {
    const double off = sm_root(z * z - 1 + 1e-300), p = sm_exp2(-1.44269504088896 * rp * (z + off)), q = sm_exp2(-1.44269504088896 * rp * (z - off));
    sum = (1 - p) * (1 - q); turn = (1 + p) * (1 + q); last = p * q;
  }
  /* its zeros: the curve's square at 0 Hz, at half the rate and in the middle, as the analog one has it */
  const double top = 0.5 / hz, up = n2 - n0 * top * top, down = d2 - d0 * top * top;
  const double at_top = (up * up + n1 * n1 * top * top) / (down * down + d1 * d1 * top * top), at = tone_sine(0.5 * hz), f1 = at * at, f0 = 1 - f1, f2 = 4 * f0 * f1;
  const double there = ((n2 - n0) * (n2 - n0) + n1 * n1) / ((d2 - d0) * (d2 - d0) + d1 * d1);
  const double B0 = sum * sum * n2 * n2, B1 = turn * turn * at_top;
  const double B2 = (there * (sum * sum * f0 + turn * turn * f1 - 4 * last * f2) - B0 * f0 - B1 * f1) / f2;
  const double low = sum * n2, high = sm_root(B1), half = 0.5 * (low + high), more = half * half + B2;
  double b0 = 0.5 * (half + (more > 0 ? sm_root(more) : 0)), b1 = 0.5 * (low - high), b2 = -B2 / (4 * b0);
  double a1 = 0.5 * (sum - turn), a2 = last;
  if (turned) { const double k = 1 / b0, c1 = a1, c2 = a2; a1 = b1 * k; a2 = b2 * k; b0 = k; b1 = c1 * k; b2 = c2 * k; }
  if (kind == TONE_HIGH) { const double k = sm_exp2(decibels * TONE_DB); b0 *= k; b1 *= k; b2 *= k; }
  /* the same filter as two integrators */
  const double p = 1 - a1 + a2, s = 1 + a1 + a2, g = sm_root(s / p), k = 2 * (1 - a2) / (p * g), top_end = (b0 - b1 + b2) / p, low_end = (b0 + b1 + b2) / s;
  tone_set o = { 0.25 * p, 0.25 * p * g, 0.25 * s, top_end - 1, 2 * (b0 - b2) / (g * p) - k * top_end, low_end - top_end };
  if (decibels == 0) o.m0 = o.m1 = o.m2 = 0;
  return o;
}
/* a bell so many octaves wide */
static inline double tone_width(double octaves) { return sm_exp2(0.5 * octaves) - sm_exp2(-0.5 * octaves); }

/* n samples of x, in place, through so many bands (3 at most), each of which goes from one setting to the next within a
   SYNTH_GRID. All of them for one sample, then the next: a processor works on a band's next sample while the band after it
   is still busy with this one. */
SIDE void tone_bands(int many, int moves, two s[][2], const tone_set *from, const tone_set *to, two *x, int n, int so_far)
{
  two s1[3], s2[3];
  tone_set k[3];
  for (int b = 0; b < many; b++) { s1[b] = s[b][0]; s2[b] = s[b][1]; k[b] = to[b]; }
  for (int i = 0; i < n; i++) {
    const double t = (so_far + i + 1) * (1.0 / SYNTH_GRID);
    two v = x[i];
    for (int b = 0; b < many; b++) {
#define WAY(m) k[b].m = from[b].m + (to[b].m - from[b].m) * t
      if (moves) { WAY(a1); WAY(a2); WAY(a3); WAY(m0); WAY(m1); WAY(m2); }
#undef WAY
      const two v3 = v - s2[b], v1 = k[b].a1 * s1[b] + k[b].a2 * v3, v2 = s2[b] + k[b].a2 * s1[b] + k[b].a3 * v3;
      s1[b] = 2 * v1 - s1[b];
      s2[b] = 2 * v2 - s2[b];
      v += k[b].m0 * v + k[b].m1 * v1 + k[b].m2 * v2;
    }
    x[i] = v;
  }
  for (int b = 0; b < many; b++) { s[b][0] = s1[b]; s[b][1] = s2[b]; }
}
static inline int tone_moves(const tone_set *a, const tone_set *b)
{
  return a->a1 != b->a1 || a->a2 != b->a2 || a->a3 != b->a3 || a->m0 != b->m0 || a->m1 != b->m1 || a->m2 != b->m2;
}

/* ---- the phaser ---------------------------------------------------------------------------------------------------- */
#define PHASE_MOST 12           /* all-passes: two for each notch */
typedef struct { two s[PHASE_MOST], low, high; } tone_phase;
/* One sample: what the phaser adds to x at a mix of 50 %. g: where the all-passes stand (filt_tan); k: the way back, which
   lets go of the bass (low) and of the hiss (high), or a strong one would make a boom and a whistle of them. */
SIDE two tone_phased(tone_phase *p, int many, two x, two g, double k, double low, double high)
{
  const two a = 1 / (1 + g), A = (g - 1) * a, B = 2 * a, G = 2 * g * a, AA = A * A;
  /* Two all-passes at a time: what comes out of a pair is AA * v + pair, whatever v goes in; so what comes out at the end is
     through * u + stands. */
  two pair[PHASE_MOST / 2], stands = two_of(0), through = two_of(1);
  for (int i = 0; i < many; i += 2) { pair[i / 2] = B * (A * p->s[i] + p->s[i + 1]); stands = AA * stands + pair[i / 2]; through *= AA; }
  /* and u is the sound, and the way back of what comes out. (Everything that need not wait for the sample before is put
     together first: a sample begins where the one before it ends, and that is what a phaser costs.) */
  const double mid = k * high * (1 - low);
  const two whole = 1 / (1 - mid * through), u = whole * (x + (k * (1 - high) * p->high - mid * p->low)) + whole * mid * stands, y = through * u + stands;
  const two AG = A * G, BG = B * G;
  two v = u;
  for (int i = 0; i < many; i += 2) {
    const two s = p->s[i], s2 = p->s[i + 1];
    p->s[i] = (s - G * s) + G * v; p->s[i + 1] = (s2 - G * s2 + BG * s) + AG * v;
    v = AA * v + pair[i / 2];
  }
  const two back = (y - p->low) * (1 - low);
  p->low += 2 * low * (y - p->low);
  p->high += 2 * high * (back - p->high);
  return u + y - x;
}

/* How much of the sound and of what the phaser makes of it is heard, at a mix of 0 to 1.
   The whole is to be as loud as the sound. Where the notches lie close, what the loop adds has the power (1 + k) / (1 - k)
   for a way back of k, and little in common with the sound; over and under them it is the sound once more. "both" and
   "power" are what comes of the two for a sound with as much in every octave, by a simple rule (tonetest.c). */
static inline void phase_shares(double mix, double back, int notches, double *of_sound, double *of_more)
{
  const double dry = mix < 0.5 ? 1 : 2 - 2 * mix, wet = mix < 0.5 ? 2 * mix : 1, few = 1.0 / notches, ends = 0.35 - 0.2 * few;
  const double power = ((1 - ends) * (1 + 0.93 * back) / (1 - 0.93 * back) + ends) * (back > 0 ? 1 + 0.5 * back * back * few * few : 1);
  const double both = 0.3 * (1 + back) * few, height = sm_root(1 / (dry * dry + 2 * dry * wet * both + wet * wet * power));
  *of_sound = dry * height; *of_more = wet * height;
}

/* ---- the compressor ------------------------------------------------------------------------------------------------- */
#define COMP_KNEE 6.0           /* dB: so wide is its curve's bend */
#define COMP_NOTE (-12.0411998265592)           /* dB: TONE_NOTE */
/* what it takes from a sound that lies so many dB over the threshold. share: 1 - 1 / ratio */
static inline double comp_takes(double over, double share)
{
  if (over <= -0.5 * COMP_KNEE) return 0;
  if (over >= 0.5 * COMP_KNEE) return share * over;
  return share * (over + 0.5 * COMP_KNEE) * (over + 0.5 * COMP_KNEE) * (0.5 / COMP_KNEE);
}
#endif
