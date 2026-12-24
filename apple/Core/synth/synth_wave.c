/* synth_wave.c - the forms of Fold, Glass, Organ and Voice, worked out (synth_wave.h).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "synth_int.h"
#include "synth_math.h"
#include <stdlib.h>

#define MOST 300                /* overtones that a form has */
#define PER 32                  /* a form has so many samples for its highest overtone's turn; */
#define PER_SUNG 4              /* a sung one, whose highest are 60 dB down */
#define SUNG_TO 8000.0          /* Hz: there they end */
#define LEAST 64                /* no form is shorter */
#define FORMS 49                /* the most there are */
/* as many as it takes for the way between two to be the wave's own (test/wavetest.c) */
#define FOLDS 49
#define BELLS 17
#define STOPS 10
#define PULLS 4                 /* from one stop to the next */
#define VOWELS 5
#define SUNG 32                 /* forms from the first vowel to the last */

/* Bessel's J of order 0 to n at x > 0, from far above downwards (J. Miller's way) */
static void bessel(double x, double *j, int n)
{
  double after = 0, now = 1e-30, sum = 0;
  for (int k = 2 * ((n + (int)x + 40) / 2); k > 0; k--) {
    const double before = 2 * k / x * now - after;
    after = now; now = before;
    if (k - 1 <= n) j[k - 1] = now;
    if ((k - 1) % 2 == 0) sum += k - 1 ? 2 * now : now;
  }
  for (int k = 0; k <= n; k++) j[k] /= sum;
}

/* A wave's overtones in form j, for a note of hz: a[k] is the height of sin(k x). -> how many there are */
static int folded(double *a, int j)
{
  double b[32];
  bessel(0.5 + 15.5 * j / (FOLDS - 1), b, 31);
  for (int k = 1; k < 32; k += 2) a[k] = 2 * b[k];
  return 31;
}
static int glass(double *a, int j)
{
  double b[24] = { 1 };
  if (j) bessel(5.0 * j / (BELLS - 1), b, 18);
  a[1] = b[0];
  for (int n = 1; n <= 18; n++) { a[7 * n + 1] += b[n]; a[7 * n - 1] += n & 1 ? b[n] : -b[n]; }
  return 127;
}
static int organ(double *a, int j)
{
  static const int STOP[STOPS] = { 1, 2, 3, 4, 5, 6, 8, 10, 12, 16 };
  for (int i = 0; i <= j / PULLS; i++) a[STOP[i]] = 1;
  if (j % PULLS) a[STOP[j / PULLS + 1]] = (double)(j % PULLS) / PULLS;
  return 16;
}
/* The first three formants of oo, oh, ah, eh, ee, of men and of women: G. Peterson and H. Barney, "Control methods used in a
   study of the vowels" (J. Acoust. Soc. Am. 24, 1952). The other two, and how wide they are, after D. Klatt, "Software for a
   cascade/parallel formant synthesizer" (J. Acoust. Soc. Am. 67, 1980). */
static const double MEN[VOWELS][5] = { { 300, 870, 2240, 3500, 4500 }, { 570, 840, 2410, 3500, 4500 }, { 730, 1090, 2440, 3500, 4500 }, { 530, 1840, 2480, 3500, 4500 }, { 270, 2290, 3010, 3500, 4500 } };
static const double WOMEN[VOWELS][5] = { { 370, 950, 2670, 4000, 5000 }, { 590, 920, 2710, 4000, 5000 }, { 850, 1220, 2810, 4000, 5000 }, { 610, 2330, 2990, 4000, 5000 }, { 310, 2790, 3310, 4000, 5000 } };
static const double WIDE[5] = { 80, 90, 130, 250, 300 };     /* and a fiftieth of where they lie: the higher, the more is lost */
static double pitch(int row) { return 440 * sm_exp2((VOICE_LOW + (double)row / VOICE_PER - 69) / 12); }
/* (the highest one that stays under that until the next row has taken over) */
static int sung_most(int row) { const int n = (int)(SUNG_TO / pitch(row + 1)); return n < 1 ? 1 : n; }
/* at which form each vowel stands: the further two are from each other, the longer is the way, so that Morph goes evenly */
static const int VOWEL_AT[VOWELS] = { 0, 7, 11, 25, 32 };
static int sung(double *a, int j, int row)
{
  int v = 0;
  while (v < VOWELS - 2 && j >= VOWEL_AT[v + 1]) v++;
  const double to = (double)(j - VOWEL_AT[v]) / (VOWEL_AT[v + 1] - VOWEL_AT[v]), hz = pitch(row), key = VOICE_LOW + (double)row / VOICE_PER;
  const double high = key < 48 ? 0 : key > 72 ? 1 : (key - 48) / 24.0;
  double f[5];
  for (int i = 0; i < 5; i++) {
    const double from = MEN[v][i] + (WOMEN[v][i] - MEN[v][i]) * high, then = MEN[v + 1][i] + (WOMEN[v + 1][i] - MEN[v + 1][i]) * high;
    f[i] = sm_exp2(sm_log2(from) + (sm_log2(then) - sm_log2(from)) * to);
  }
  const int most = sung_most(row);
  for (int k = 1; k <= most; k++) {
    double up = 1, down = 1;
    for (int i = 0; i < 5; i++) {
      const double at = k * hz, x = f[i] * f[i] - at * at, y = at * (WIDE[i] + 0.02 * f[i]);
      up *= f[i] * f[i];
      down *= x * x + y * y;
    }
    a[k] = up / sm_root(down) / k;                      /* (1 / k: the vocal cords, and what the lips make of it) */
  }
  return most;
}

/* what a person's own wave is until there is one: a sine */
static int plain(double *a) { a[1] = 1; return 1; }

/* all as loud as a saw, whose power is a third */
static void as_loud(double *a, int most)
{
  double p = 0;
  for (int k = 1; k <= most; k++) p += a[k] * a[k];
  p = sm_root(2 / (3 * p));
  for (int k = 1; k <= most; k++) a[k] *= p;
}

/* One row: every form of it, `size` samples each, from the overtones a[k * forms + form]. What the spline between the samples
   will take from an overtone, it is given beforehand. (A sum of sines is its own mirror image: half of it is enough. All
   forms go through the same sines, side by side.) */
static void lay_out(const double *a, int most, int forms, int size, float *b, float *sine, float *out)
{
  for (int n = 0; n < size; n++) sine[n] = sm_sine((uint32_t)((uint64_t)n * 4294967296ull / (uint64_t)size));
  for (int k = 1; k <= most; k++) {
    const double x = 3.14159265358979323846 * k / size, s = sm_sine((uint32_t)((uint64_t)k * 2147483648ull / (uint64_t)size)) / x;
    for (int j = 0; j < forms; j++) b[k * forms + j] = (float)(a[k * forms + j] / (s * s * s * s));
  }
  for (int n = 1; n < size - n; n++) {
    float y[FORMS] = { 0 };
    for (int k = 1, at = n; k <= most; k++, at = at + n >= size ? at + n - size : at + n) {
      const float s = sine[at], *h = b + k * forms;
      for (int j = 0; j < forms; j++) y[j] += h[j] * s;
    }
    for (int j = 0; j < forms; j++) { float *o = out + j * (size + WAVE_ROOM); o[1 + n] = y[j]; o[1 + size - n] = -y[j]; }
  }
  for (int j = 0; j < forms; j++) {
    float *o = out + j * (size + WAVE_ROOM);
    o[1] = 0;
    if (size % 2 == 0) o[1 + size / 2] = 0;
    o[0] = o[size]; o[1 + size] = o[1]; o[2 + size] = o[2]; o[3 + size] = o[3];
  }
}

typedef struct { double a[(MOST + 1) * FORMS]; float b[(MOST + 1) * FORMS], sine[MOST * PER]; } desk;

/* -> how many samples it takes altogether; made only if there is room for them */
static size_t make(wave_set *s, desk *d, float *out)
{
  static const struct { int forms, most; } HAS[WAVE_KINDS] = { { FOLDS, 32 }, { BELLS, 128 }, { (STOPS - 1) * PULLS + 1, 16 }, { SUNG + 1, 0 }, { 2, 1 } };
  size_t all = 0;
  for (int i = 0; i < WAVE_KINDS; i++) {
    const int shape = WAVE_FIRST + i, forms = HAS[i].forms, stepped = HAS[i].most > 0;
    int rows = WAVE_ROWS;
    if (stepped) for (rows = 1; HAS[i].most >> rows; rows++) {}
    for (int r = 0; r < rows; r++) {
      const int most = stepped ? HAS[i].most >> r : sung_most(r), wants = most * (stepped ? PER : PER_SUNG), size = wants < LEAST ? LEAST : wants;
      if (out) {
        for (int j = 0; j < forms; j++) {
          double a[MOST + 1] = { 0 };
          const int has = shape == SYNTH_OSC1_SHAPE_FOLD ? folded(a, j) : shape == SYNTH_OSC1_SHAPE_GLASS ? glass(a, j) : shape == SYNTH_OSC1_SHAPE_ORGAN ? organ(a, j) : shape == SYNTH_OSC1_SHAPE_VOICE ? sung(a, j, r) : plain(a);
          as_loud(a, has);
          for (int k = 1; k <= most; k++) d->a[k * forms + j] = a[k];
        }
        lay_out(d->a, most, forms, size, d->b, d->sine, out + all);
        s->w[i].row[r] = (wave_row){ size, out + all };
      }
      all += (size_t)forms * (size_t)(size + WAVE_ROOM);
    }
    /* (a row's forms go over into the next's from where their highest overtone lies at 40 kHz) */
    s->w[i].forms = forms; s->w[i].rows = rows; s->w[i].stepped = stepped;
    s->w[i].up = stepped ? 1 : 12 * VOICE_PER;
    s->w[i].base = stepped ? sm_log2(HAS[i].most / 40000.0) : VOICE_PER * (69 - VOICE_LOW - 12 * sm_log2(440));
  }
  return all;
}

const wave_set *synth_waves(void)
{
  static _Atomic(wave_set *) made;
  wave_set *s = atomic_load(&made);
  if (s) return s;
  s = calloc(1, sizeof *s);
  if (!s) return 0;
  desk *d = calloc(1, sizeof *d);
  float *all = d ? calloc(make(s, 0, 0), sizeof *all) : 0;
  if (all) {
    make(s, d, all);
    wave_set *none = 0;
    /* (two threads may have made them at once: the first one's are taken) */
    if (atomic_compare_exchange_strong(&made, &none, s)) { free(d); return s; }
  }
  free(all); free(d); free(s);
  return atomic_load(&made);
}
