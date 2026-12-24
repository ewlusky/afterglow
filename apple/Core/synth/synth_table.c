/* synth_table.c - a wave of a person's own (include/synth_table.h): out of a file, out of samples, out of what was kept.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * All ways end in the same place: the overtones of each form, up to 1024 of them, each as so much of a cosine and so much of
 * a sine. From those the form is written down once more, as short as it can be without losing any, in whole numbers of 16
 * bits: that is what is kept, and what is played is made from that and nothing else, so that a sound opened again is the
 * same sound. For the voices each form is laid out once an octave, as every stored wave of the synth is (synth_wave.h). */
#include "synth_table_in.h"

/* A form has so many samples for its highest overtone's turn. With 8 a mirror image is 68 dB under its overtone, with 16 it is 94,
   with 32 it is 119 (synth_wave.h). Of a thousand overtones none is loud, of ten each may be. */
#define PER(has) ((has) > 512 ? 8 : (has) > 128 ? 16 : 32)
#define LEAST 64                /* no form is shorter */
#define SILENT 1e-6             /* what stays closer together than this is nothing */

double synth_exact_sine(double x)
{
  x -= (double)(int64_t)(x < 0 ? x - 0.5 : x + 0.5);
  if (x > 0.25) x = 0.5 - x;
  if (x < -0.25) x = -0.5 - x;
  const double t = x * 6.28318530717958647693, q = t * t;
  double p = 1.0 / 355687428096000.0;
  p = p * q - 1.0 / 1307674368000.0; p = p * q + 1.0 / 6227020800.0; p = p * q - 1.0 / 39916800; p = p * q + 1.0 / 362880;
  p = p * q - 1.0 / 5040; p = p * q + 1.0 / 120; p = p * q - 1.0 / 6;
  return t + t * q * p;
}

desk *synth_desk(int forms)
{
  desk *d = calloc(1, sizeof *d);
  double *all = d ? calloc((size_t)forms * 2 * (TOP + 1), sizeof *all) : 0;
  if (!all) { free(d); return 0; }
  d->a = all;
  d->b = all + (size_t)forms * (TOP + 1);
  for (int i = 0; i < LARGE + LARGE / 4; i++) d->sine[i] = synth_exact_sine((double)i / LARGE);
  return d;
}
void synth_desk_free(desk *d) { if (d) free(d->a); free(d); }

/* d->re + i d->im becomes the sum of it times e^(-2 pi i k m / n); n: a power of two up to LARGE */
void synth_fft(desk *d, int n)
{
  double *re = d->re, *im = d->im;
  for (int i = 1, j = 0; i < n; i++) {
    int bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) { double t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
  }
  for (int half = 1; half < n; half *= 2) {
    const int by = LARGE / (2 * half);
    for (int from = 0; from < n; from += 2 * half) for (int k = 0; k < half; k++) {
      const double c = d->sine[k * by + LARGE / 4], s = -d->sine[k * by];
      const int i = from + k, j = i + half;
      const double x = re[j] * c - im[j] * s, y = re[j] * s + im[j] * c;
      re[j] = re[i] - x; im[j] = im[i] - y; re[i] += x; im[i] += y;
    }
  }
}

/* the overtones of one turn that has `size` samples */
static void overtones(desk *d, const float *x, int size, double *a, double *b)
{
  const int most = (size - 1) / 2 < TOP ? (size - 1) / 2 : TOP;
  if ((size & (size - 1)) == 0) {
    for (int i = 0; i < size; i++) { d->re[i] = x[i]; d->im[i] = 0; }
    synth_fft(d, size);
    for (int k = 1; k <= most; k++) { a[k] = d->re[k] * 2 / size; b[k] = -d->im[k] * 2 / size; }
    return;
  }
  /* (another length: overtone by overtone) */
  for (int i = 0; i < size; i++) { d->re[i] = synth_exact_sine((double)i / size + 0.25); d->im[i] = synth_exact_sine((double)i / size); }
  for (int k = 1; k <= most; k++) {
    double c = 0, s = 0;
    for (int i = 0, at = 0; i < size; i++, at = at + k >= size ? at + k - size : at + k) { c += x[i] * d->re[at]; s += x[i] * d->im[at]; }
    a[k] = c * 2 / size; b[k] = s * 2 / size;
  }
}

/* two forms of n samples from their overtones 1 .. most, less than n / 2: one stands in d->re then, the other in d->im. given:
   what the spline between the samples takes from each, it gets beforehand */
static void turns(desk *d, const double *a, const double *b, const double *a2, const double *b2, int most, int n, int given)
{
  memset(d->re, 0, (size_t)n * sizeof(double)); memset(d->im, 0, (size_t)n * sizeof(double));
  for (int k = 1; k <= most; k++) {
    double g = 0.5;
    if (given) { const double t = synth_exact_sine(0.5 * k / n) / (3.14159265358979323846 * k / n); g /= t * t * t * t; }
    /* (the sum with e^(+i) is the one with e^(-i) read the other way round: so b changes its sign) */
    d->re[k] = g * (a[k] - b2[k]); d->im[k] = g * (b[k] + a2[k]);
    d->re[n - k] = g * (a[k] + b2[k]); d->im[n - k] = g * (a2[k] - b[k]);
  }
  synth_fft(d, n);
}

synth_table *synth_table_again(const int16_t *kept, int forms, int size)
{
  if (!kept || forms < 1 || forms > SYNTH_TABLE_FORMS || size < LEAST || size > SYNTH_TABLE_SIZE || (size & (size - 1))) return 0;
  synth_table *t = calloc(1, sizeof *t);
  desk *d = synth_desk(forms);
  const size_t all = (size_t)forms * (size_t)size;
  if (!t || !d || !(t->kept = calloc(all, sizeof *t->kept))) { synth_desk_free(d); synth_table_free(t); return 0; }
  memcpy(t->kept, kept, all * sizeof *kept);
  t->forms = forms; t->size = size;
  double loudest = 0;
  for (int j = 0; j < forms; j++) {
    float x[SYNTH_TABLE_SIZE];
    double *a = d->a + j * (TOP + 1), *b = d->b + j * (TOP + 1), p = 0;
    for (int i = 0; i < size; i++) x[i] = kept[j * size + i];
    overtones(d, x, size, a, b);
    for (int k = 1; k < size / 2; k++) p += (a[k] * a[k] + b[k] * b[k]) / 2;
    if (p > loudest) loudest = p;
  }
  /* (there is always a form to go to) */
  const int shown = forms < 2 ? 2 : forms, most = size / 2;
  int rows = 1;
  size_t room = 0;
  while (most >> rows) rows++;
  for (int r = 0; r < rows; r++) { const int n = (most >> r) * PER(most >> r); room += (size_t)shown * (size_t)((n < LEAST ? LEAST : n) + WAVE_ROOM); }
  if (loudest < 0.01 || !(t->rows = calloc(room, sizeof *t->rows))) { synth_desk_free(d); synth_table_free(t); return 0; }
  const double loud = sm_root(1 / (3 * loudest));        /* as a saw, whose power is a third */
  float *out = t->rows;
  for (int r = 0; r < rows; r++) {
    const int has = most >> r, n = has * PER(has) < LEAST ? LEAST : has * PER(has), top = has < most ? has : most - 1;
    t->w.row[r] = (wave_row){ n, out };
    for (int j = 0; j < shown; j += 2) {
      const int j1 = j < forms ? j : forms - 1, j2 = j + 1 < forms ? j + 1 : forms - 1;
      turns(d, d->a + j1 * (TOP + 1), d->b + j1 * (TOP + 1), d->a + j2 * (TOP + 1), d->b + j2 * (TOP + 1), top, n, 1);
      for (int e = 0; e < 2 && j + e < shown; e++, out += n + WAVE_ROOM) {
        const double *y = e ? d->im : d->re;
        for (int i = 0; i < n; i++) out[1 + i] = (float)(y[i] * loud);
        out[0] = out[n]; out[1 + n] = out[1]; out[2 + n] = out[2]; out[3 + n] = out[3];
      }
    }
  }
  t->w.forms = shown; t->w.rows = rows; t->w.stepped = 1; t->w.up = 1; t->w.base = sm_log2(most / 40000.0);
  synth_desk_free(d);
  return t;
}

/* from the overtones on the desk */
synth_table *synth_table_from(desk *d, int forms, int *what)
{
  /* (the last of them has no room in the longest form) */
  double strongest = 0;
  for (int j = 0; j < forms; j++) for (int k = 1; k < TOP; k++) {
    const double *a = d->a + j * (TOP + 1), *b = d->b + j * (TOP + 1), h = a[k] * a[k] + b[k] * b[k];
    if (h > strongest) strongest = h;
  }
  *what = SYNTH_TABLE_SILENT;
  if (!(strongest > 0.01 * SILENT * SILENT)) return 0;
  /* as short as it goes: nothing over 90 dB under the strongest is left out */
  int top = 1, size = LEAST;
  for (int j = 0; j < forms; j++) for (int k = TOP - 1; k > top; k--) {
    const double *a = d->a + j * (TOP + 1), *b = d->b + j * (TOP + 1);
    if (a[k] * a[k] + b[k] * b[k] > strongest * 1e-9) top = k;
  }
  while (size / 2 <= top && size < SYNTH_TABLE_SIZE) size *= 2;
  const size_t all = (size_t)forms * (size_t)size;
  float *x = calloc(all, sizeof *x);
  int16_t *kept = calloc(all, sizeof *kept);
  synth_table *t = 0;
  if (x && kept) {
    double high = 0;
    for (int j = 0; j < forms; j += 2) {
      const int j2 = j + 1 < forms ? j + 1 : j;
      turns(d, d->a + j * (TOP + 1), d->b + j * (TOP + 1), d->a + j2 * (TOP + 1), d->b + j2 * (TOP + 1), top, size, 0);
      for (int e = 0; e < 2 && j + e < forms; e++) for (int i = 0; i < size; i++) {
        const double y = e ? d->im[i] : d->re[i], h = y < 0 ? -y : y;
        x[(j + e) * size + i] = (float)y;
        if (h > high) high = h;
      }
    }
    for (size_t i = 0; i < all; i++) { const double y = x[i] * (32767 / high); kept[i] = (int16_t)(y < 0 ? y - 0.5 : y + 0.5); }
    t = synth_table_again(kept, forms, size);
  }
  free(x); free(kept);
  *what = t ? SYNTH_TABLE_FORMS_FOUND : SYNTH_TABLE_NO_MEMORY;
  return t;
}

/* ---- from samples ----------------------------------------------------------------------------------------------------- */
/* How long are the forms of what stands in x, if it is a wavetable at all? In one, almost every form closes: its last sample goes on
   in its first as smoothly as anywhere. Or it has an edge there, as a saw may, and then it falls into the next form just as it
   would fall into itself, or into both its neighbours over an edge. What was recorded does none of that, wherever one cuts it.
   The shortest length that does it is taken. */
#define SMOOTH 4                /* times how much the wave bends on the mean */
#define EDGE 8
static double bend(double a, double b, double c) { return a - 2 * b + c; }
static int length_of_forms(const float *x, int64_t n)
{
  if (n <= 4096) return n >= 4 ? (int)n : 0;              /* one turn, whatever it is */
  double steps = 0, bends = 0, all = 0, sum = 0;
  for (int64_t i = 0; i < n; i++) {
    sum += x[i]; all += (double)x[i] * x[i];
    if (i) steps += ((double)x[i] - x[i - 1]) * ((double)x[i] - x[i - 1]);
    if (i > 1) { const double d = bend(x[i - 2], x[i - 1], x[i]); bends += d * d; }
  }
  const double wide = all / (double)n - sum / (double)n * (sum / (double)n);
  bends /= (double)n;
  if (steps / (double)n > 0.25 * wide) return 0;          /* (in what hisses like this all is an edge) */
  for (int size = 256; size <= 4096; size *= 2) {
    const int64_t forms = n / size;
    if (n % size || forms > SYNTH_TABLE_FORMS) continue;
    int good = 0, votes = 0;
    for (int64_t j = 0; j < forms; j++) {
      const float *f = x + j * size, *e = f + size - 1;
      int flat = 1;                                       /* (a piece of a pulse, or of a pause, says nothing) */
      for (int i = 1; i < size && flat; i++) flat = f[i] == f[0];
      if (flat) continue;
      votes++;
      const int in = j > 0, on = j < forms - 1;
      /* how it bends where its end meets its beginning, on both sides of that; and where it really goes on, and came from */
      const double end = bend(e[-1], e[0], f[0]), start = bend(e[0], f[0], f[1]), both = end * end + start * start;
      const double came = in ? bend(f[-1], f[0], f[1]) : start, goes = on ? bend(e[-1], e[0], e[1]) : end;
      const double other = (came - start) * (came - start) + (goes - end) * (goes - end);
      good += both <= SMOOTH * bends || other <= 0.1 * both || ((!in || came * came > EDGE * bends) && (!on || goes * goes > EDGE * bends));
    }
    if (votes > forms / 2 && good >= 0.75 * votes) return size;
  }
  return 0;
}

synth_table *synth_table_make(const float *from, int64_t n, double rate, int form, int *what)
{
  *what = SYNTH_TABLE_NO_FILE;
  if (!from || n < 4 || !(rate >= 4000 && rate <= 400000) || form < 0 || form > LARGE || (form && (form < 4 || n < form))) return 0;
  if (n > (int64_t)(rate * SYNTH_TABLE_SECONDS) && !form) n = (int64_t)(rate * SYNTH_TABLE_SECONDS);
  if (form && n / form > 65536) n = (int64_t)form * 65536;
  float *x = calloc((size_t)n, sizeof *x), low = 0, high = 0;
  if (!x) { *what = SYNTH_TABLE_NO_MEMORY; return 0; }
  for (int64_t i = 0; i < n; i++) {
    x[i] = !sm_sane(from[i]) ? 0 : from[i] > 1e6f ? 1e6f : from[i] < -1e6f ? -1e6f : from[i];
    if (!i || x[i] < low) low = x[i];
    if (!i || x[i] > high) high = x[i];
  }
  synth_table *t = 0;
  *what = SYNTH_TABLE_SILENT;
  if (high - low > SILENT) {
    if (!form) form = length_of_forms(x, n);
    if (!form) t = synth_table_follow(x, n, rate, what);
    else {
      const int64_t has = n / form;
      const int forms = has > SYNTH_TABLE_FORMS ? SYNTH_TABLE_FORMS : (int)has;
      desk *d = synth_desk(forms);
      *what = SYNTH_TABLE_NO_MEMORY;
      if (d) {
        /* (of more than there is room for, some, equally far from each other) */
        for (int j = 0; j < forms; j++) overtones(d, x + (forms > 1 ? (j * (has - 1) + (forms - 1) / 2) / (forms - 1) : 0) * form, form, d->a + j * (TOP + 1), d->b + j * (TOP + 1));
        t = synth_table_from(d, forms, what);
      }
      synth_desk_free(d);
    }
  }
  free(x);
  return t;
}

/* ---- from a file ------------------------------------------------------------------------------------------------------ */
typedef struct { const unsigned char *at; size_t n; } bytes;
static uint32_t whole(const unsigned char *p, int n) { uint32_t v = 0; for (int i = 0; i < n; i++) v |= (uint32_t)p[i] << 8 * i; return v; }
static int called(const unsigned char *p, const char *name) { for (int i = 0; i < 4; i++) if (p[i] != (unsigned char)name[i]) return 0; return 1; }
static float sample(const unsigned char *p, int bits, int real)
{
  if (real && bits == 32) { float f; const uint32_t u = whole(p, 4); memcpy(&f, &u, 4); return f; }
  if (real) { double f; const uint64_t u = whole(p, 4) | (uint64_t)whole(p + 4, 4) << 32; memcpy(&f, &u, 8); return f > 1e6 ? 1e6f : f < -1e6 ? -1e6f : (float)f; }
  if (bits == 8) return (float)(p[0] - 128) / 127.0f;
  return (float)((double)(int32_t)(whole(p, bits / 8) << (32 - bits)) / (2147483648.0 - (double)(1u << (32 - bits))));
}

synth_table *synth_table_open(const void *file, size_t many, int *what)
{
  const unsigned char *f = file;
  bytes data = { 0, 0 };
  int sides = 1, bits = 0, real = 0, form = 0;
  double rate = 48000;
  *what = SYNTH_TABLE_NO_FILE;
  if (!f || many < 16) return 0;
  if (called(f, "vawt")) {
    /* .wt: how long a form is, how many there are, what they are made of (4: whole numbers), and then the forms */
    const uint32_t size = whole(f + 4, 4), count = whole(f + 8, 2), kind = whole(f + 10, 2);
    if (size < 4 || size > LARGE || !count) return 0;
    form = (int)size;
    real = !(kind & 4);
    bits = real ? 32 : 16;
    data = (bytes){ f + 12, many - 12 };
    if (data.n / (size_t)(bits / 8) / size > count) data.n = (size_t)count * size * (size_t)(bits / 8);
  } else if (called(f, "RIFF") && called(f + 8, "WAVE")) {
    for (size_t at = 12; at + 8 <= many;) {
      const unsigned char *c = f + at + 8;
      const size_t says = whole(f + at + 4, 4), room = many - at - 8, n = says < room ? says : room;
      if (called(f + at, "fmt ") && n >= 16) {
        uint32_t kind = whole(c, 2);
        if (kind == 0xFFFE && n >= 26) kind = whole(c + 24, 2);
        sides = (int)whole(c + 2, 2); rate = whole(c + 4, 4); bits = (int)whole(c + 14, 2); real = kind == 3;
        if (kind != 1 && kind != 3) return 0;
      } else if (called(f + at, "data") && !data.at) data = (bytes){ c, n };
      else if (called(f + at, "clm ") && n >= 7 && c[0] == '<' && c[1] == '!' && c[2] == '>') {
        int v = 0;
        for (size_t i = 3; i < n && i < 8 && c[i] >= '0' && c[i] <= '9'; i++) v = v * 10 + c[i] - '0';
        if (v >= 4 && v <= LARGE) form = v;
      } else if (called(f + at, "uhWT") && n >= 12) {
        const uint32_t v = whole(c + 8, 4);
        if (v >= 4 && v <= LARGE) form = (int)v;
      }
      if (says > room) break;
      at += 8 + says + (says & 1);
    }
  }
  if (!data.at || sides < 1 || sides > 64 || (real ? bits != 32 && bits != 64 : bits != 8 && bits != 16 && bits != 24 && bits != 32)) return 0;
  const size_t wide = (size_t)(bits / 8) * (size_t)sides;
  size_t n = data.n / wide;
  /* (no more is read than synth_table_make listens to) */
  const size_t most = form ? (size_t)form * 65536 : rate >= 4000 && rate <= 400000 ? (size_t)(rate * SYNTH_TABLE_SECONDS) : 0;
  if (n > most) n = most;
  float *x = n ? calloc(n, sizeof *x) : 0;
  if (!x) { if (n) *what = SYNTH_TABLE_NO_MEMORY; return 0; }
  for (size_t i = 0; i < n; i++) {
    double y = 0;
    for (int c = 0; c < sides; c++) { const float v = sample(data.at + i * wide + (size_t)(c * bits / 8), bits, real); if (sm_sane(v)) y += v; }
    x[i] = (float)(y / sides);
  }
  synth_table *t = synth_table_make(x, (int64_t)n, form ? 48000 : rate, form, what);
  free(x);
  return t;
}

/* ---- the rest --------------------------------------------------------------------------------------------------------- */
void synth_table_free(synth_table *t)
{
  if (!t) return;
  free(t->kept); free(t->rows); free(t);
}
const int16_t *synth_table_kept(const synth_table *t) { return t->kept; }
int synth_table_forms(const synth_table *t) { return t->forms; }
int synth_table_size(const synth_table *t) { return t->size; }
double synth_table_note(const synth_table *t) { return t->note; }

void synth_table_picture(const synth_table *t, double morph, int n, float *out)
{
  double y = !(morph > 0) ? 0 : morph > 100 ? t->forms - 1 : 0.01 * morph * (t->forms - 1);
  int j = (int)y;
  if (j > t->forms - 2) j = t->forms > 1 ? t->forms - 2 : 0;
  y = t->forms > 1 ? y - j : 0;
  const int16_t *a = t->kept + j * t->size, *b = t->forms > 1 ? a + t->size : a;
  for (int i = 0; i < n; i++) {
    const double p = (double)i / n * t->size;
    const int k = (int)p, m = (k + 1) & (t->size - 1);
    const double u = p - k, from = a[k] + (a[m] - a[k]) * u, to = b[k] + (b[m] - b[k]) * u;
    out[i] = (float)((from + (to - from) * y) / 32767);
  }
}
