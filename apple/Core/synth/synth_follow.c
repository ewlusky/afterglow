/* synth_follow.c - a sound becomes a wave: its pitch is followed, and its turns are taken from it one after another.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * First where its turns are, every hundredth of a second: after A. de Cheveigne and H. Kawahara, "YIN, a fundamental frequency
 * estimator for speech and music" (J. Acoust. Soc. Am. 111, 2002), but with every place that YIN might choose kept, and the
 * likeliest way through all of them taken at the end, as M. Mauch and S. Dixon do in "pYIN" (ICASSP 2014): one moment that looks
 * like the octave below does not pull the wave down there.
 * Then, at up to 64 moments spread over what has a pitch, four turns at once: the sound is read there as fast as its pitch goes,
 * so that every overtone stands still, and is taken to pieces under a window that lets through nothing of an overtone's
 * neighbours. By how much its overtones still turn from one turn to the next, the pitch is set right before that.
 * What a form keeps is how strong each overtone was. How they stand to each other in time is the same for all, that of the
 * loudest one, for else some would cancel out on the way from one form to the next. And each form is as loud as the others:
 * that a string dies away is for the envelope to say. */
#include "synth_table_in.h"

#define LOWEST 25.0             /* Hz */
#define HIGHEST 2500.0
#define HOPS 400
#define PLACES 6                /* so many places a moment may choose from */
#define NONE PLACES             /* or it has no pitch: */
#define NONE_COST 0.3           /* what is so unlike itself a turn later has none */
#define OCTAVE_COST 0.02        /* the same wave read as two turns of it is as good, but for this */
#define COMES_COST 0.1
#define LEAP_COST 0.5
#define QUIET 1e-5              /* 50 dB under its loudest moment there is nothing to follow */
#define TAPS 32
#define FINE 256
#define ACROSS 4                /* turns at once */
#define TURN (LARGE / ACROSS)

typedef struct { double hz[PLACES], cost[PLACES + 1]; int from[PLACES + 1]; int best; } moment;
typedef struct {
  float kernel[FINE + 1][TAPS];
  moment m[HOPS];
  double hz[HOPS];              /* 0: none */
} work;

/* every by-th sample of what is left of a sound under `cut` of the new rate */
static float *thinner(const float *x, int64_t n, int by, double cut, int64_t *left)
{
  const int side = 16 * by;
  *left = (n + by - 1) / by;
  float *y = calloc((size_t)*left, sizeof *y);
  double w[16 * 24 + 1], sum = 0;
  if (!y) return 0;
  for (int k = 0; k <= side; k++) {
    const double t = cut / by * 2 * k, c = 0.42 + 0.5 * synth_exact_sine(0.25 + 0.5 * k / (side + 1)) + 0.08 * synth_exact_sine(0.25 + 1.0 * k / (side + 1));
    w[k] = c * (k ? synth_exact_sine(0.5 * t) / (3.14159265358979323846 * t) : 1);
    sum += k ? 2 * w[k] : w[k];
  }
  for (int64_t i = 0; i < *left; i++) {
    const int64_t at = i * by;
    double s = w[0] * x[at];
    for (int k = 1; k <= side; k++) s += w[k] * ((at - k >= 0 ? x[at - k] : 0) + (at + k < n ? x[at + k] : 0));
    y[i] = (float)(s / sum);
  }
  return y;
}

/* what the sound differs from itself so many samples later, against what it does on the mean of all shorter ways; at `at` */
static void look(moment *m, const float *y, int64_t n, double rate, int64_t at, int wide, double loudest, float *d, int most)
{
  for (int i = 0; i <= NONE; i++) m->cost[i] = 9;
  m->cost[NONE] = NONE_COST;
  const int64_t room = 2 * (at < n - 1 - at ? at : n - 1 - at) - wide;
  const int least = (int)(rate / HIGHEST);
  int longest = room < most ? (int)room : most;
  if (longest <= least + 2) return;
  double power = 0;
  for (int64_t i = at - wide / 2; i < at + wide / 2; i++) power += (double)y[i] * y[i];
  if (power < loudest * QUIET) return;
  double sum = 0;
  d[0] = 1;
  for (int k = 1; k <= longest; k++) {
    const float *a = y + at - (wide + k) / 2, *b = a + k;
    float s[8] = { 0 };
    int i = 0;
    for (; i + 8 <= wide; i += 8) for (int e = 0; e < 8; e++) { const float z = a[i + e] - b[i + e]; s[e] += z * z; }
    double all = 0;
    for (int e = 0; e < 8; e++) all += s[e];
    sum += all;
    d[k] = sum > 0 ? (float)(all * k / sum) : 1;
  }
  /* the lowest valleys */
  double low = 9;
  for (int k = least < 2 ? 2 : least; k < longest; k++) if (d[k] < d[k - 1] && d[k] <= d[k + 1] && d[k] < 0.8f) {
    const double l = d[k - 1], c = d[k], r = d[k + 1], bend = l - 2 * c + r, off = bend > 0 ? 0.5 * (l - r) / bend : 0;
    const double cost = c - 0.25 * (l - r) * off, hz = rate / (k + off), is = (cost < 0 ? 0 : cost) + OCTAVE_COST * sm_log2(HIGHEST / hz);
    if (cost < low) low = cost;
    int worst = 0;
    for (int i = 1; i < PLACES; i++) if (m->cost[i] > m->cost[worst]) worst = i;
    if (is < m->cost[worst]) { m->cost[worst] = is; m->hz[worst] = hz; }
  }
  m->cost[NONE] += OCTAVE_COST * sm_log2(HIGHEST / 200);
}

/* the likeliest way through all moments */
static void way(work *w, int hops)
{
  double sum[2][PLACES + 1];
  for (int i = 0; i <= NONE; i++) sum[0][i] = w->m[0].cost[i];
  for (int h = 1; h < hops; h++) {
    const double *was = sum[(h - 1) & 1];
    for (int i = 0; i <= NONE; i++) {
      double best = 1e30;
      for (int j = 0; j <= NONE; j++) {
        if (w->m[h - 1].cost[j] >= 9 || w->m[h].cost[i] >= 9) continue;
        double leap = 0;
        if ((i == NONE) != (j == NONE)) leap = COMES_COST;
        else if (i != NONE) { leap = sm_log2(w->m[h].hz[i] / w->m[h - 1].hz[j]); if (leap < 0) leap = -leap; if (leap > LEAP_COST) leap = LEAP_COST; }
        if (was[j] + leap < best) { best = was[j] + leap; w->m[h].from[i] = j; }
      }
      sum[h & 1][i] = best + w->m[h].cost[i];
    }
  }
  int at = NONE;
  for (int i = 0; i < NONE; i++) if (sum[(hops - 1) & 1][i] < sum[(hops - 1) & 1][at]) at = i;
  for (int h = hops - 1; h >= 0; h--) { w->hz[h] = at == NONE ? 0 : w->m[h].hz[at]; at = w->m[h].from[at]; }
}

/* the sound around the moment t (in samples), four turns of it, each so many samples long, whatever its pitch f (turns a sample)
   does there: it changes by g a sample. Into d->re */
static void read_turns(const work *w, desk *d, const float *x, int64_t n, double t, double f, double g, double *out)
{
  (void)d;
  for (int i = 0; i < LARGE; i++) {
    const double p = (double)(i - LARGE / 2) / TURN, q = f * f + 2 * g * p, at = t + 2 * p / (f + sm_root(q > 0.25 * f * f ? q : 0.25 * f * f));
    int64_t k = (int64_t)at;
    if (at < 0) k = -1;
    const double u = (at - (double)k) * FINE;
    const int c = u < 0 ? 0 : u >= FINE ? FINE - 1 : (int)u;
    const double v = u - c;
    double y = 0;
    for (int m = 0; m < TAPS; m++) {
      const int64_t j = k + m - (TAPS / 2 - 1);
      if (j >= 0 && j < n) y += x[j] * (w->kernel[c][m] + (w->kernel[c + 1][m] - w->kernel[c][m]) * v);
    }
    out[i] = y;
  }
}

/* the angle of x + iy, in turns, -1/2..1/2 */
static double angle(double x, double y)
{
  const double ax = x < 0 ? -x : x, ay = y < 0 ? -y : y, r = sm_root(x * x + y * y + 1e-300), z = ay < ax ? ay / ax : ax > 0 || ay > 0 ? ax / ay : 0;
  double t = z * (0.125 + 0.0434 * (1 - z));             /* (within 0.0006 turns) */
  if (ay >= ax) t = 0.25 - t;
  if (x < 0) t = 0.5 - t;
  if (y < 0) t = -t;
  for (int i = 0; i < 2; i++) t += (y * synth_exact_sine(t + 0.25) - x * synth_exact_sine(t)) / (6.28318530717958647693 * r);
  return t;
}

static int by_size(double *v, int n) { for (int i = 1; i < n; i++) { const double x = v[i]; int j = i; for (; j && v[j - 1] > x; j--) v[j] = v[j - 1]; v[j] = x; } return n / 2; }

static synth_table *forms(desk *d, work *w, double *four, const float *x, int64_t n, double rate, int hops, double hop, int *what)
{
  /* the moments that have a pitch; the forms stand evenly among them */
  int has[HOPS], many = 0;
  double turns = 0;
  for (int h = 0; h < hops; h++) if (w->hz[h] > 0) { has[many++] = h; turns += w->hz[h] * hop / rate; }
  *what = SYNTH_TABLE_NO_NOTE;
  if (many < 2 || turns < 3) return 0;
  const double lasts = many * hop / rate;
  int wants = (int)(lasts / 0.04 + 0.5);
  wants = wants < 2 ? 2 : wants > 64 ? 64 : wants;
  double at[64], hz[64], loudest = 0;
  int loud = 0, got = 0;
  for (int j = 0; j < wants; j++) {
    const int i = (j * (many - 1) + (wants - 1) / 2) / (wants - 1), h = has[i];
    double f = w->hz[h] / rate, t = (h + 0.5) * hop;
    /* how fast the pitch goes there: from the moments beside it */
    const int l = h && w->hz[h - 1] > 0 ? h - 1 : h, r = h < hops - 1 && w->hz[h + 1] > 0 ? h + 1 : h;
    double g = r > l ? (w->hz[r] - w->hz[l]) / rate / ((r - l) * hop) : 0;
    if (g > 0.1 * f * f || g < -0.1 * f * f) g = 0;
    const double side = (ACROSS / 2 + 0.2) / f;
    if (2 * side > (double)n) continue;
    if (t < side) t = side;
    if (t > (double)n - side) t = (double)n - side;
    const int top = 0.46 / f < TOP - 1 ? (int)(0.46 / f) : TOP - 1;
    if (top < 1) continue;
    int good = 1;
    for (int round = 0; round < 3; round++) {
      read_turns(w, d, x, n, t, f, g, four);
      /* three turns, and the three that begin a turn later: by how much has each overtone turned from there to here? */
      for (int k = 0; k < LARGE; k++) {
        const double one = k < 3 * TURN ? 0.5 - 0.5 * d->sine[(int)((int64_t)k * LARGE / (3 * TURN)) % LARGE + LARGE / 4] : 0;
        const double two = k >= TURN ? 0.5 - 0.5 * d->sine[(int)((int64_t)(k - TURN) * LARGE / (3 * TURN)) % LARGE + LARGE / 4] : 0;
        d->re[k] = four[k] * one; d->im[k] = four[k] * two;
      }
      synth_fft(d, LARGE);
      double up = 0, down = 0, off = 0;
      for (int k = 1; k <= top; k++) {
        const int m = ACROSS * k;
        /* (two real ones in one: the first is the half that mirrors itself) */
        const double c = 0.5 * (d->re[m] + d->re[LARGE - m]), s = 0.5 * (d->im[m] - d->im[LARGE - m]);
        const double c2 = 0.5 * (d->im[m] + d->im[LARGE - m]), s2 = -0.5 * (d->re[m] - d->re[LARGE - m]);
        const double x1 = c2 * c + s2 * s, y1 = s2 * c - c2 * s, much = sm_root(x1 * x1 + y1 * y1 + 1e-300);
        double a = angle(x1, y1) - k * off;
        a -= (double)(int64_t)(a < 0 ? a - 0.5 : a + 0.5);
        a += k * off;
        up += much * k * a; down += much * k * (double)k;
        if (down > 0) off = up / down;
      }
      if (off > 0.05 || off < -0.05) { good = 0; break; }
      f *= 1 + off;
    }
    if (!good) continue;
    read_turns(w, d, x, n, t, f, g, four);
    for (int k = 0; k < LARGE; k++) { d->re[k] = four[k] * (0.5 - 0.5 * d->sine[k + LARGE / 4]); d->im[k] = 0; }
    synth_fft(d, LARGE);
    double *a = d->a + got * (TOP + 1), *b = d->b + got * (TOP + 1), p = 0;
    memset(a, 0, (TOP + 1) * sizeof *a); memset(b, 0, (TOP + 1) * sizeof *b);
    for (int k = 1; k <= top; k++) {
      /* All that lies nearer to this overtone's place than to its neighbours' is its own: a stiff string's are drawn upwards. (The
         window makes three of one that stands right: 1/2, 1, 1/2) */
      const int m = ACROSS * k;
      double all = 0;
      for (int i = -2; i <= 2; i++) all += (i == 2 || i == -2 ? 0.5 : 1) * (d->re[m + i] * d->re[m + i] + d->im[m + i] * d->im[m + i]);
      const double is = d->re[m] * d->re[m] + d->im[m] * d->im[m], g = is > 0 ? sm_root(all / 1.5 / is) : 0;
      a[k] = g * d->re[m]; b[k] = -g * d->im[m];
      p += a[k] * a[k] + b[k] * b[k];
    }
    if (!(p > 0)) continue;
    if (p > loudest) { loudest = p; loud = got; }
    at[got] = t / rate; hz[got] = f * rate;
    got++;
  }
  if (got < 2) return 0;
  /* the loudest one's angles for them all */
  double turn[2 * (TOP + 1)];
  for (int k = 1; k <= TOP; k++) {
    const double x1 = d->a[loud * (TOP + 1) + k], y1 = d->b[loud * (TOP + 1) + k], r = x1 * x1 + y1 * y1;
    turn[2 * k] = r > 0 ? x1 / sm_root(r) : 0; turn[2 * k + 1] = r > 0 ? y1 / sm_root(r) : 1;
  }
  for (int j = 0; j < got; j++) {
    double *a = d->a + j * (TOP + 1), *b = d->b + j * (TOP + 1), p = 0;
    for (int k = 1; k <= TOP; k++) p += a[k] * a[k] + b[k] * b[k];
    for (int k = 1; k <= TOP; k++) {
      const double r = a[k] * a[k] + b[k] * b[k], is = r > 0 ? sm_root(r / p) : 0;
      a[k] = is * turn[2 * k]; b[k] = is * turn[2 * k + 1];
    }
  }
  synth_table *t = synth_table_from(d, got, what);
  if (!t) return 0;
  *what = SYNTH_TABLE_NOTE_FOUND;
  memcpy(t->at, at, (size_t)got * sizeof *at); memcpy(t->hz, hz, (size_t)got * sizeof *hz);
  t->note = hz[by_size(hz, got)];
  return t;
}

synth_table *synth_table_follow(const float *x, int64_t n, double rate, int *what)
{
  *what = SYNTH_TABLE_NO_MEMORY;
  float *own = 0, *thin = 0, *d1 = 0;
  double *four = calloc(LARGE, sizeof *four);
  desk *d = synth_desk(64);
  work *w = calloc(1, sizeof *w);
  synth_table *t = 0;
  int64_t left;
  /* what lies over 20 kHz only takes time */
  const int by = (int)(rate / 40000);
  if (by > 1) { own = thinner(x, n, by, 0.44, &left); x = own; n = left; rate /= by; }
  const int thinned = rate / 20000 < 1 ? 1 : (int)(rate / 20000);
  /* (5 kHz are enough to tell the note by, and a sound without the rest looks nearly the same half a sample beside its own turn) */
  thin = x ? thinner(x, n, thinned, 0.22, &left) : 0;
  const double slow = rate / thinned;
  const int most = (int)(slow / LOWEST);
  d1 = calloc((size_t)most + 2, sizeof *d1);
  if (thin && four && d && w && d1) {
    double sum = 0;
    for (int64_t i = 0; i < left; i++) sum += thin[i];
    for (int64_t i = 0; i < left; i++) thin[i] -= (float)(sum / (double)left);
    /* the way between two samples */
    for (int c = 0; c <= FINE; c++) {
      double y[TAPS], s = 0;
      for (int m = 0; m < TAPS; m++) {
        const double z = m - (TAPS / 2 - 1) - (double)c / FINE, h = 0.42 + 0.5 * synth_exact_sine(0.25 + z / TAPS) + 0.08 * synth_exact_sine(0.25 + 2 * z / TAPS);
        const double q = z * 0.98;
        s += y[m] = (z < -TAPS / 2 || z > TAPS / 2 ? 0 : h) * (q > -1e-9 && q < 1e-9 ? 1 : synth_exact_sine(0.5 * q) / (3.14159265358979323846 * q));
      }
      for (int m = 0; m < TAPS; m++) w->kernel[c][m] = (float)(y[m] / s);
    }
    double hop = 0.01 * slow;
    int hops = (int)((double)left / hop);
    if (hops > HOPS) { hops = HOPS; hop = (double)left / hops; }
    int wide = (int)(0.04 * slow);
    if (wide > left / 4) wide = (int)(left / 4);
    wide = wide / 8 * 8;
    *what = SYNTH_TABLE_NO_NOTE;
    if (hops >= 2 && wide >= 32) {
      double loudest = 0;
      for (int h = 0; h < hops; h++) {
        const int64_t at = (int64_t)((h + 0.5) * hop);
        double p = 0;
        for (int64_t i = at - wide / 2; i < at + wide / 2; i++) if (i >= 0 && i < left) p += (double)thin[i] * thin[i];
        if (p > loudest) loudest = p;
      }
      for (int h = 0; h < hops; h++) look(&w->m[h], thin, left, slow, (int64_t)((h + 0.5) * hop), wide, loudest, d1, most);
      way(w, hops);
      t = forms(d, w, four, x, n, rate, hops, hop * thinned, what);
    }
  }
  free(own); free(thin); free(d1); free(four); free(w);
  synth_desk_free(d);
  return t;
}
