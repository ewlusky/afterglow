/* tabletest.c - a wave of a person's own (synth_table.h), out of wavetables, single turns and sounds that are made up here
 * (sh apple/Core/synth/test/run.sh). SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 *   tabletest          every check
 *   tabletest sounds   what became of each made-up sound, as a table
 *   tabletest any      only sounds by the dice: is the right octave found?
 *   tabletest brief    only whether the bits are those that were written down
 *   tabletest threads SECS   waves given and freed while another thread plays (for ThreadSanitizer)
 *
 * The judges: the overtones that a wavetable was made from, and the pitch and the overtones that a sound was made with.
 * The marks were written down before there was anything to measure. */
#include "spectrum.h"
#include "../include/synth_table.h"
#include <pthread.h>
#include <stdatomic.h>
static const double TO[] = { 5000, 10000, 16000, 20000 };       /* a band ends here */
static const double MARK[] = { -100, -95, -90, -80 };           /* no false tone in it is louder, against a saw's first overtone: as for every wave (wavetest.c). */
#define FROM_KEPT -92.0                                         /* but 16 bits have a floor of their own: no tone that the form did not have is louder than this */
#define NEAR 0.1                                                /* dB: each overtone over -60 dB up to 20 kHz */
#define BETWEEN 0.01                                            /* half way between two forms, of the wave's height */
#define LOUD 0.5                                                /* dB: the loudest form is as loud as a saw */
#define CENTS 3.0                                               /* a sound's pitch at 19 of 20 forms, */
#define CENTS_MOST 20.0                                         /* and at every one */
#define OVERTONE 1.0                                            /* dB: its overtones up to 10 kHz over -40 dB, 19 of 20, where nothing hides them */
#define STEP 1.5                                                /* another wave under a held note: the biggest step against those of the two waves */
#define SECONDS 0.5                                             /* the greatest table is made in this time */
#define COST 1.3                                                /* times what Fold takes: a table of 256 forms does not fit into a processor's quick memory */
#define SAW (2 / PI)

static uint32_t dice = 1;
static double roll(void) { dice ^= dice << 13; dice ^= dice >> 17; dice ^= dice << 5; return dice / 4294967296.0; }
static double bell(void) { return sqrt(-2 * log(roll() + 1e-12)) * cos(2 * PI * roll()); }

/* ---- made-up wavetables --------------------------------------------------------------------------------------------- */
#define OF 1025
typedef struct { int forms, most; double a[16][OF], b[16][OF]; } plan;  /* the sum of a[k] cos(k x) + b[k] sin(k x) */
static plan P;
static void drawn(int forms, int most, double fall)
{
  memset(&P, 0, sizeof P);
  P.forms = forms; P.most = most;
  for (int j = 0; j < forms; j++) for (int k = 1; k <= most; k++) {
    const double h = pow(k, -fall) * (0.2 + 0.8 * roll()), t = 2 * PI * roll();
    P.a[j][k] = h * cos(t); P.b[j][k] = h * sin(t);
  }
}
static double drawn_at(int j, double p) { double y = 0; for (int k = 1; k <= P.most; k++) y += P.a[j][k] * cos(2 * PI * k * p) + P.b[j][k] * sin(2 * PI * k * p); return y; }
static float *laid(int size) { float *x = calloc((size_t)(P.forms * size), 4); for (int i = 0; i < P.forms * size; i++) x[i] = (float)(0.2 * drawn_at(i / size, (double)(i % size) / size)); return x; }
static double loudest(void)
{
  double most = 0;
  for (int j = 0; j < P.forms; j++) { double p = 0; for (int k = 1; k <= P.most; k++) p += (P.a[j][k] * P.a[j][k] + P.b[j][k] * P.b[j][k]) / 2; most = fmax(most, p); }
  return sqrt(1 / (3 * most));
}

static synth *with(double rate, const synth_table *t, float morph)
{
  synth *s = bare(rate);
  synth_set(s, SYNTH_OSC1_SHAPE, SYNTH_OSC1_SHAPE_OWN); synth_set(s, SYNTH_OSC1_MORPH, morph);
  synth_table_give(s, 1, t);
  return s;
}
static void heard(const synth_table *t, float morph, int key)
{
  synth *s = with(48000, t, morph);
  synth_note_on(s, 0, key, 1);
  synth_render(s, L, R, 8192);
  synth_render(s, L, R, N);
  synth_free(s);
  spectrum(L);
}

static void tables(void)
{
  static const struct { int size, most, forms; double fall; } CASES[] = { { 2048, 1000, 5, 1 }, { 256, 120, 3, 0.7 }, { 600, 299, 1, 1 }, { 4096, 1000, 2, 1.2 }, { 64, 31, 4, 0.5 }, { 1000, 40, 2, 0 } };
  static const int KEYS[] = { 23, 38, 52, 66, 81, 99, 118 };
  for (int c = 0; c < COUNT(CASES); c++) {
    drawn(CASES[c].forms, CASES[c].most, CASES[c].fall);
    float *x = laid(CASES[c].size);
    int what = -1;
    synth_table *t = synth_table_make(x, (int64_t)P.forms * CASES[c].size, 44100, CASES[c].size, &what);
    free(x);
    if (!t || what != SYNTH_TABLE_FORMS_FOUND || synth_table_forms(t) != P.forms) { ok(0, "a wavetable is taken as one"); synth_table_free(t); continue; }
    const double g = loudest();
    double worst[4] = { -400, -400, -400, -400 }, off = 0, floor_ = -400;
    for (int i = 0; i < COUNT(KEYS); i++) {
      const int j = i % P.forms;
      heard(t, P.forms > 1 ? (float)(100.0 * j / (P.forms - 1)) : 40, KEYS[i]);
      const double hz = 440 * pow(2, (KEYS[i] - 69) / 12.0), bin = hz * N / 48000;
      for (int k = 1; k * hz < 20000; k++) {
        const double is = height(k * bin) / ONE, was = k <= P.most ? g * hypot(P.a[j][k], P.b[j][k]) : 0;
        if (dB(was / SAW) > -60) off = fmax(off, fabs(dB(is / was)));
        else floor_ = fmax(floor_, dB(fabs(is - was) / SAW));
      }
      for (int k = SKIRT + 1; k < N / 2; k++) {
        const double f = k * 48000.0 / N, n = f / hz, away = fabs(n - floor(n + 0.5)) * bin;
        if ((away <= SKIRT + 1 && n > 0.5) || f < 20) continue;
        for (int b = 0; b < 4; b++) if (f < TO[b]) { worst[b] = fmax(worst[b], dB(mag[k] / ONE / SAW)); break; }
      }
    }
    int good = off <= NEAR && floor_ <= -60 - 0;
    for (int b = 0; b < 4; b++) if (worst[b] > MARK[b]) good = 0;
    if (CASES[c].size == 1000 && floor_ > FROM_KEPT) good = 0;         /* (40 overtones and nothing over them) */
    char s[300]; snprintf(s, sizeof s, "%d forms of %d samples: overtones within %.3f dB, false tones to 5, 10, 16 and 20 kHz at most %.0f, %.0f, %.0f, %.0f dB, what it did not have at most %.0f",
                          P.forms, CASES[c].size, off, worst[0], worst[1], worst[2], worst[3], floor_);
    ok(good, s);
    synth_table_free(t);
  }
}

/* between the forms, and how loud */
static void ways(void)
{
  drawn(9, 60, 1);
  float *x = laid(512);
  int what;
  synth_table *t = synth_table_make(x, 9 * 512, 48000, 512, &what);
  free(x);
  const double g = loudest();
  double far = 0, most = -400;
  for (int i = 0; t && i <= 32; i++) {
    const double y = i / 4.0, u = y - floor(y);
    const int j = (int)y, m = j < 8 ? j + 1 : 8;
    heard(t, (float)(100 * y / 8), 45);
    for (int k = 1; k <= 60; k++) far = fmax(far, fabs(height(k * 110.0 * N / 48000) / ONE - g * hypot(P.a[j][k] * (1 - u) + P.a[m][k] * u, P.b[j][k] * (1 - u) + P.b[m][k] * u)));
    double p = 0;
    for (int n = 0; n < N; n++) p += L[n] * (double)L[n] / N;
    if (u == 0) most = fmax(most, 10 * log10(3 * p / (ONE * ONE)));
  }
  char s[200]; snprintf(s, sizeof s, "between its forms it goes in a line, every overtone within %.4f of the wave's height; the loudest form is %+.2f dB as loud as a saw", far, most);
  ok(t && far <= BETWEEN && fabs(most) <= LOUD, s);
  /* kept, and made again from what was kept */
  const int forms = t ? synth_table_forms(t) : 0, size = t ? synth_table_size(t) : 0;
  synth_table *again = t ? synth_table_again(synth_table_kept(t), forms, size) : 0;
  int same = again && synth_table_forms(again) == forms && synth_table_size(again) == size && !memcmp(synth_table_kept(again), synth_table_kept(t), (size_t)(forms * size) * 2);
  if (same) { heard(t, 37, 50); memcpy(L + N, L, N * 4); heard(again, 37, 50); same = !memcmp(L, L + N, N * 4); }
  snprintf(s, sizeof s, "kept as %d forms of %d samples and made again from there: the same sound to the last bit", forms, size);
  ok(same && size == 128, s);
  static int16_t bad[64 * 3];
  ok(!synth_table_again(bad, 0, 64) && !synth_table_again(bad, 257, 64) && !synth_table_again(bad, 1, 63) && !synth_table_again(bad, 1, 32) && !synth_table_again(bad, 1, 4096) && !synth_table_again(bad, 3, 64),
     "what never was kept, or is silent, is refused");
  /* (the 1024th overtone is the first that no form is kept with: what has nothing else is silent, and what rounding leaves
     beside it is not to be made loud) */
  float *y = calloc(4 * 4096, sizeof *y);
  int none = 1;
  what = -1;
  for (int quarter = 0; quarter < 2; quarter++) {
    for (int i = 0; i < 4 * 4096; i++) y[i] = (float)(0.5 * sin(6.28318530717958647693 * (0.25 * i + 0.1 * quarter)));
    synth_table *high = synth_table_make(y, 4 * 4096, 48000, 4096, &what);
    if (high || what != SYNTH_TABLE_SILENT) { none = 0; printf("     way %d: %s, %d\n", quarter, high ? "a wave" : "none", what); }
    synth_table_free(high);
  }
  free(y);
  ok(none, "forms with nothing but an overtone that is not kept are silent");
  synth_table_free(t); synth_table_free(again);
}

/* ---- files ----------------------------------------------------------------------------------------------------------- */
static unsigned char F[1 << 22];
static size_t fill;
static void put(const void *p, size_t n) { memcpy(F + fill, p, n); fill += n; }
static void le(uint32_t v, int n) { for (int i = 0; i < n; i++) F[fill++] = (unsigned char)(v >> 8 * i); }
static void one(double y, int bits, int real)
{
  if (real && bits == 32) { const float f = (float)y; put(&f, 4); }
  else if (real) put(&y, 8);
  else if (bits == 8) le((uint32_t)(128 + floor(y * 127 + 0.5)), 1);
  else le((uint32_t)(int32_t)floor(y * (pow(2, bits - 1) - 1) + 0.5), bits / 8);
}
enum { PLAIN, CLM, UHWT, LONG_FMT };
static void wav(const float *x, int n, int sides, int bits, int real, int rate, int kind, int form)
{
  fill = 0;
  put("RIFF", 4); le(0, 4); put("WAVE", 4);
  put("LIST", 4); le(5, 4); put("abcde", 5); le(0, 1);           /* (an odd one, and its filling) */
  put("fmt ", 4); le(kind == LONG_FMT ? 40 : 16, 4); le(kind == LONG_FMT ? 0xFFFE : real ? 3 : 1, 2); le((uint32_t)sides, 2);
  le((uint32_t)rate, 4); le((uint32_t)(rate * sides * bits / 8), 4); le((uint32_t)(sides * bits / 8), 2); le((uint32_t)bits, 2);
  if (kind == LONG_FMT) { le(22, 2); le((uint32_t)bits, 2); le(0, 4); le(real ? 3 : 1, 2); put("\0\0\0\0\x10\0\x80\0\0\xAA\0\x38\x9B\x71", 14); }
  if (kind == CLM) { char t[64]; const int len = snprintf(t, sizeof t, "<!>%-4d 10000000 wavetable (made up)", form); put("clm ", 4); le((uint32_t)len, 4); put(t, (size_t)len); if (len & 1) le(0, 1); }
  if (kind == UHWT) { put("uhWT", 4); le(272, 4); le(0, 4); le((uint32_t)(n / form), 4); le((uint32_t)form, 4); le(0, 4); memset(F + fill, 0, 256); fill += 256; }
  put("data", 4); le((uint32_t)(n * sides * bits / 8), 4);
  for (int i = 0; i < n; i++) for (int c = 0; c < sides; c++) one(x[i], bits, real);
  if (fill & 1) le(0, 1);
  const size_t all = fill; fill = 4; le((uint32_t)(all - 8), 4); fill = all;
}
static void wt(const float *x, int forms, int size, int whole)
{
  fill = 0;
  put("vawt", 4); le((uint32_t)size, 4); le((uint32_t)forms, 2); le(whole ? 12 : 0, 2);
  for (int i = 0; i < forms * size; i++) one(x[i], whole ? 16 : 32, !whole);
}
/* how far two tables are from each other, in steps of 16 bits; -1: they are not of one kind */
static int apart(const synth_table *a, const synth_table *b)
{
  if (!a || !b || synth_table_forms(a) != synth_table_forms(b) || synth_table_size(a) != synth_table_size(b)) return -1;
  int far = 0;
  for (int i = 0; i < synth_table_forms(a) * synth_table_size(a); i++) { const int d = abs(synth_table_kept(a)[i] - synth_table_kept(b)[i]); if (d > far) far = d; }
  return far;
}
static void files(void)
{
  static const struct { int sides, bits, real, kind; int within; } KINDS[] = {
    { 1, 32, 1, PLAIN, 0 }, { 1, 64, 1, PLAIN, 1 }, { 1, 16, 0, PLAIN, 6 }, { 1, 24, 0, PLAIN, 1 }, { 1, 32, 0, PLAIN, 1 }, { 1, 8, 0, PLAIN, 1500 }, { 2, 16, 0, PLAIN, 6 }, { 2, 24, 0, LONG_FMT, 1 }, { 1, 32, 1, LONG_FMT, 0 }, { 1, 32, 1, CLM, 0 }, { 1, 16, 0, UHWT, 6 } };
  drawn(8, 900, 1);
  float *x = laid(2048);
  int what, good = 1;
  synth_table *a = synth_table_make(x, 8 * 2048, 48000, 2048, &what);
  for (int i = 0; i < COUNT(KINDS); i++) {
    wav(x, 8 * 2048, KINDS[i].sides, KINDS[i].bits, KINDS[i].real, 44100, KINDS[i].kind, 2048);
    synth_table *t = synth_table_open(F, fill, &what);
    const int far = apart(a, t);
    if (far < 0 || far > KINDS[i].within || what != SYNTH_TABLE_FORMS_FOUND) { printf("     %d bits%s, kind %d: %d steps off, %d\n", KINDS[i].bits, KINDS[i].real ? " (floats)" : "", KINDS[i].kind, far, what); good = 0; }
    synth_table_free(t);
  }
  for (int k = 0; k < 2; k++) {
    wt(x, 8, 2048, k);
    synth_table *t = synth_table_open(F, fill, &what);
    const int far = apart(a, t);
    if (far < 0 || far > (k ? 6 : 0)) { printf("     .wt %d: %d steps off, %d\n", k, far, what); good = 0; }
    synth_table_free(t);
  }
  ok(good, "a wavetable out of eleven kinds of .wav and two of .wt is the same one");
  synth_table_free(a);

  /* what a file says of its forms is believed, though it looks like something else */
  wav(x, 8 * 2048, 1, 16, 0, 44100, CLM, 1024);
  synth_table *t = synth_table_open(F, fill, &what);
  ok(t && synth_table_forms(t) == 16, "how long a form is, is what the file says");
  synth_table_free(t);

  /* spoiled ones: cut off anywhere, and bytes turned over anywhere */
  int made = 0, answers = 1;
  drawn(4, 100, 1);
  free(x); x = laid(256);
  for (int k = 0; k < 6000; k++) {
    if (k % 3 == 2) wt(x, 4, 256, k & 1);
    else wav(x, 4 * 256, 1 + k % 2, (int[]){ 8, 16, 24, 32 }[k / 3 % 4], 0, 44100, k / 5 % 4, 256);
    if (roll() < 0.3) fill = (size_t)(roll() * (double)fill);
    for (int m = (int)(roll() * 6); m > 0 && fill; m--) F[(size_t)(roll() * (double)(roll() < 0.8 && fill > 100 ? 100 : fill))] = (unsigned char)(roll() < 0.3 ? 255 : roll() * 256);
    unsigned char *exact = malloc(fill ? fill : 1);                 /* (so that a look beyond its end is noticed) */
    memcpy(exact, F, fill);
    what = -1;
    t = synth_table_open(exact, fill, &what);
    if (what < 0 || what > SYNTH_TABLE_NO_MEMORY || (t != 0) != (what <= SYNTH_TABLE_NOTE_FOUND)) answers = 0;
    if (t) { made++; for (int i = 0; i < synth_table_forms(t) * synth_table_size(t); i++) if (synth_table_kept(t)[i] == INT16_MIN) answers = 0; }
    synth_table_free(t);
    free(exact);
  }
  char s[160]; snprintf(s, sizeof s, "6000 spoiled files: each has an answer, and %d still are waves", made);
  ok(answers && made > 1000, s);
  free(x);
  ok(!synth_table_open("", 0, &what) && what == SYNTH_TABLE_NO_FILE && !synth_table_open("ID3 something else altogether", 28, &what) && what == SYNTH_TABLE_NO_FILE, "a file of another kind is not taken");
}

/* ---- what is it? ------------------------------------------------------------------------------------------------------ */
/* wavetables as people make them, of forms that run into each other */
enum { MORPHS, SAWS, PULSES, SYNCS, FMS, WILD, TURNS };
static const char *const MADE[] = { "saw to sine", "saws that split", "pulse widths", "sync", "frequency modulation", "forms with nothing in common", "turns" };
static double paper(int kind, double p, double m)
{
  p -= floor(p);
  const double saw = 2 * p - 1;
  switch (kind) {
  case MORPHS: return saw * (1 - m) + sin(2 * PI * p) * m;
  case SAWS: { double q = p * (1 + m) + 0.3 * m; q -= floor(q); return 0.5 * (saw + 2 * q - 1); }
  case PULSES: return p < 0.05 + 0.45 * m ? 1 : -1;
  case SYNCS: { double q = p * (1 + 5 * m); return 2 * (q - floor(q)) - 1; }
  case FMS: return sin(2 * PI * p + 6 * m * sin(2 * PI * 3 * p));
  default: return sin(2 * PI * p);
  }
}
static void guesses(void)
{
  static const int SIZES[] = { 256, 512, 1024, 2048 }, FORMS[] = { 256, 64, 100, 16, 7, 2 };
  static float x[2048 * 256];
  int right = 0, all = 0, what;
  for (int z = 0; z < COUNT(SIZES); z++) for (int f = 0; f < COUNT(FORMS); f++) for (int k = 0; k < TURNS; k++) {
    const int size = SIZES[z], forms = FORMS[f];
    if (forms * size <= 4096) continue;                           /* (that is one turn, for all anyone can tell) */
    if (k == WILD) drawn(16, 30, 0.8);
    for (int j = 0; j < forms; j++) for (int i = 0; i < size; i++)
      x[j * size + i] = (float)(0.5 * (k == WILD ? drawn_at(j * 7 % 16, (double)i / size) * 0.3 : paper(k, (double)i / size, (double)j / (forms - 1))));
    synth_table *t = synth_table_make(x, forms * size, 44100, 0, &what);
    all++;
    if (t && what == SYNTH_TABLE_FORMS_FOUND && synth_table_forms(t) == forms) right++;
    else printf("     %d forms of %d, %s: taken for %d forms (%d)\n", forms, size, MADE[k], t ? synth_table_forms(t) : 0, what);
    synth_table_free(t);
  }
  char s[160]; snprintf(s, sizeof s, "wavetables that do not say how long their forms are: %d of %d are understood", right, all);
  ok(right >= all * 0.95, s);
  /* one turn of any length */
  right = all = 0;
  static const int ONES[] = { 16, 97, 168, 600, 1024, 1500, 2048, 4096 };
  for (int i = 0; i < COUNT(ONES); i++) for (int k = 0; k < WILD; k++, all++) {
    for (int n = 0; n < ONES[i]; n++) x[n] = (float)paper(k, (double)n / ONES[i], 0.6);
    synth_table *t = synth_table_make(x, ONES[i], 44100, 0, &what);
    right += t && what == SYNTH_TABLE_FORMS_FOUND && synth_table_forms(t) == 1;
    synth_table_free(t);
  }
  snprintf(s, sizeof s, "one turn of a wave, 16 to 4096 samples long, is one form (%d of %d)", right, all);
  ok(right == all, s);
}

/* ---- sounds ---------------------------------------------------------------------------------------------------------- */
typedef struct { const char *name; double seconds, rate; int hidden; } sound;
enum { SUNG, STRING, CELLO, WHISTLE, NO_FIRST, BASS, FLUTE, SLIDE, CLARINET, SECOND, LOW, HOARSE, BELOW, KINDS };
static const sound SOUNDS[KINDS] = {
  { "a voice, ah to ee, with vibrato", 2.5, 48000, 0 }, { "a plucked string, a little stiff", 2, 44100, 1 }, { "a cello that slides into its note", 2, 48000, 0 },
  { "a whistle", 1.2, 44100, 0 }, { "no first overtone at all", 1, 48000, 0 }, { "a low bass, its second overtone the loudest", 1.5, 96000, 0 },
  { "a flute with a lot of breath", 1.5, 44100, 1 }, { "an octave's slide", 2, 48000, 0 }, { "a clarinet: only odd overtones", 1.2, 22050, 0 },
  { "its second overtone ten times the first", 1, 48000, 0 }, { "the lowest A of a piano", 1.5, 48000, 0 }, { "a hoarse voice", 2, 44100, 1 }, { "a short one, a tenth of a second", 0.1, 48000, 0 } };
static double sound_hz(int kind, double t)
{
  switch (kind) {
  case SUNG: return 196 * pow(2, 0.4 * sin(2 * PI * 5.5 * t) * fmin(1, t) / 12);
  case STRING: return 146.83;
  case CELLO: return 65.4 * pow(2, -1.5 * exp(-t / 0.12) / 12);
  case WHISTLE: return 1400 * pow(2, 0.3 * sin(2 * PI * 4 * t) / 12);
  case NO_FIRST: return 92.5;
  case BASS: return 41.2;
  case FLUTE: return 880 * pow(2, 0.1 * sin(2 * PI * 5 * t) / 12);
  case SLIDE: return 110 * pow(2, t / 2);
  case CLARINET: return 233.08;
  case SECOND: return 330;
  case LOW: return 27.5;
  case HOARSE: return 130;
  default: return 262;
  }
}
static double peak(double f, double at, double wide) { return 1 / sqrt(1 + pow((f - at) / (wide / 2), 2)); }
/* the height of overtone k at t */
static double sound_a(int kind, double t, int k)
{
  const double f = k * sound_hz(kind, t);
  switch (kind) {
  case SUNG: { const double m = fmin(1, t / 2.5); return (peak(f, 730 - 460 * m, 90) + 0.6 * peak(f, 1090 + 1200 * m, 110) + 0.3 * peak(f, 2440 + 570 * m, 160)) / sqrt(k); }
  case STRING: return exp(-t * (0.6 + 0.35 * k)) * fabs(sin(PI * k * 0.21)) / k;
  case CELLO: return (1 - exp(-t / 0.05)) * (0.3 + peak(f, 250, 200) + peak(f, 900, 500)) / k;
  case WHISTLE: return k == 1 ? 1 : k == 2 ? 0.02 : 0;
  case NO_FIRST: return k == 1 ? 0 : 1.0 / k;
  case BASS: return k == 1 ? 0.3 : k == 2 ? 1 : 1.0 / (k * k * 0.5);
  case FLUTE: return k == 1 ? 1 : k == 2 ? 0.25 : k == 3 ? 0.08 : k < 7 ? 0.02 : 0;
  case SLIDE: return 1.0 / k;
  case CLARINET: return k & 1 ? 1.0 / k : 0.005 / k;
  case SECOND: return k == 1 ? 0.1 : k == 2 ? 1 : 0.3 / k;
  case LOW: return peak(f, 300, 900) / sqrt(k);
  case HOARSE: return (peak(f, 570, 100) + 0.5 * peak(f, 840, 120)) / sqrt(k);
  default: return 1.0 / k;
  }
}
static double sound_noise(int kind) { return kind == FLUTE ? 0.06 : kind == HOARSE ? 0.03 : kind == SUNG ? 0.001 : 0.0001; }
static int64_t sung(int kind, float *x)
{
  const double rate = SOUNDS[kind].rate;
  const int64_t n = (int64_t)(SOUNDS[kind].seconds * rate);
  double at = 0, shake = 0;
  static double phase[400];
  for (int k = 0; k < 400; k++) phase[k] = kind == SECOND || kind == NO_FIRST ? 0 : roll();
  for (int64_t i = 0; i < n; i++) {
    const double t = (double)i / rate;
    if (kind == HOARSE) shake += 0.002 * (-shake * 0.2 + 0.03 * bell());
    const double hz = sound_hz(kind, t) * (1 + shake);
    at += hz / rate;
    double y = 0;
    for (int k = 1; k < 400 && k * hz < 0.47 * rate; k++) {
      const double turns = kind == STRING ? k * at * sqrt(1 + 4e-5 * k * k) : k * at;
      y += sound_a(kind, t, k) * sin(2 * PI * (turns - floor(turns) + phase[k]));
    }
    x[i] = (float)(0.2 * y + 0.2 * sound_noise(kind) * bell() + 0.01);
  }
  return n;
}

static int by_size(const void *a, const void *b) { const double x = *(const double *)a, y = *(const double *)b; return (x > y) - (x < y); }
static void sounds(int print)
{
  static float x[96000 * 4];
  for (int kind = 0; kind < KINDS; kind++) {
    const int64_t n = sung(kind, x);
    int what = -1;
    synth_table *t = synth_table_make(x, n, SOUNDS[kind].rate, 0, &what);
    char s[240];
    if (!t || what != SYNTH_TABLE_NOTE_FOUND) { snprintf(s, sizeof s, "%s: no note was found in it (%d, %d forms)", SOUNDS[kind].name, what, t ? synth_table_forms(t) : 0); ok(0, s); synth_table_free(t); continue; }
    static double cents[SYNTH_TABLE_FORMS], off[SYNTH_TABLE_FORMS * 64];
    int many = 0;
    const int forms = synth_table_forms(t), size = synth_table_size(t);
    for (int j = 0; j < forms; j++) {
      cents[j] = fabs(1200 * log2(t->hz[j] / sound_hz(kind, t->at[j])));
      /* its overtones: from the turn that was kept, against what the sound had there (within a turn or two) */
      double is[OF] = { 0 }, was[OF] = { 0 }, p = 0, q = 0, top = 0;
      for (int k = 1; k < size / 2 && k < 400; k++) {
        double c = 0, d = 0;
        for (int i = 0; i < size; i++) { const double y = synth_table_kept(t)[j * size + i]; c += y * cos(2 * PI * k * i / size); d += y * sin(2 * PI * k * i / size); }
        is[k] = hypot(c, d);
        if (k * t->hz[j] < 0.45 * SOUNDS[kind].rate && k * t->hz[j] < 10000) { was[k] = sound_a(kind, t->at[j], k); p += is[k] * is[k]; q += was[k] * was[k]; top = fmax(top, was[k]); }
      }
      for (int k = 1; k < 400; k++) if (was[k] > top * 0.01 && many < COUNT(off)) off[many++] = fabs(dB(is[k] / was[k] * sqrt(q / p)));
      if (print) printf("  %-44s form %2d at %.3f s: %8.2f Hz, %+7.2f cents\n", SOUNDS[kind].name, j, t->at[j], t->hz[j], 1200 * log2(t->hz[j] / sound_hz(kind, t->at[j])));
    }
    qsort(cents, (size_t)forms, 8, by_size); qsort(off, (size_t)many, 8, by_size);
    const double c19 = cents[(forms - 1) * 19 / 20], o19 = many ? off[(many - 1) * 19 / 20] : 99;
    snprintf(s, sizeof s, "%s: %d forms of %d, its pitch within %.2f cents (%.1f at most), its overtones within %.2f dB", SOUNDS[kind].name, forms, size, c19, cents[forms - 1], o19);
    ok(c19 <= (SOUNDS[kind].hidden ? 5 * CENTS : CENTS) && cents[forms - 1] <= CENTS_MOST && (SOUNDS[kind].hidden || o19 <= OVERTONE) && forms > 1 && synth_table_note(t) > 0, s);
    /* on the way from one form to the next nothing cancels: it is never quieter than the two are */
    double hole = 0;
    for (int m = 0; m < 2 * forms - 1; m++) {
      double p = 0;
      for (int i = 0; i < size; i++) { const int16_t *k = synth_table_kept(t) + m / 2 * size + i; const double y = m & 1 ? 0.5 * (k[0] + k[size]) : k[0]; p += y * y; }
      static double last; if (m & 1) hole = fmin(hole, 10 * log10(p / last)); else last = p;
    }
    if (hole < -1.5) { printf("     between two of its forms it is %.1f dB quieter\n", -hole); ok(0, "nothing cancels on the way"); }
    synth_table_free(t);
  }
}
/* any sound at all: pitch, overtones, vibrato, slide, noise and rate by the dice. Is it the note that it was made as, or
   another octave's? */
static void any(int many)
{
  static float x[96000];
  int right = 0, all = 0, what, near_ = 0;
  for (int c = 0; c < many; c++) {
    static const double RATES[] = { 22050, 44100, 48000, 96000 };
    const double rate = RATES[c % 4], low = 40 * pow(2, 5.2 * roll()), deep = roll() < 0.4 ? 0.6 * roll() : 0, fast = 4 + 3 * roll(), slide = roll() < 0.2 ? 4 * roll() - 2 : 0, hiss = pow(10, -(30 + 30 * roll()) / 20), fall = 0.4 + 1.4 * roll();
    double h[60], ph[60], at = 0;
    for (int k = 1; k < 60; k++) { h[k] = pow(k, -fall) * pow(10, -30 * roll() / 20); ph[k] = roll(); }
    const int n = (int)(rate * 0.7);
    for (int i = 0; i < n; i++) {
      const double t = i / rate, hz = low * pow(2, (deep * sin(2 * PI * fast * t) + slide * t) / 12);
      at += hz / rate;
      double y = 0, p = 0;
      for (int k = 1; k < 60 && k * hz < 0.46 * rate; k++) { y += h[k] * sin(2 * PI * (k * at - floor(k * at) + ph[k])); p += h[k] * h[k] / 2; }
      x[i] = (float)(0.1 * (y + sqrt(p) * hiss * bell()) * fmin(1, t / 0.01) * exp(-2 * t));
    }
    synth_table *t = synth_table_make(x, n, rate, 0, &what);
    double off = 1e9, far;
    if (t && what == SYNTH_TABLE_NOTE_FOUND) {
      off = 0;
      for (int j = 0; j < synth_table_forms(t); j++) off = fabs(off) > fabs(far = 1200 * log2(t->hz[j] / low / pow(2, (deep * sin(2 * PI * fast * t->at[j]) + slide * t->at[j]) / 12))) ? off : far;
    }
    all++; right += fabs(off) < 50; near_ += fabs(off) < 5;
    if (fabs(off) >= 50) printf("     %.1f Hz at %.0f, bent by %.2f, sliding by %.1f, noise %.0f dB, overtones 1 to 4 %.2f %.2f %.2f %.2f: %.0f cents off (%d)\n", low, rate, deep, slide, dB(hiss), h[1], h[2], h[3], h[4], off, what);
    synth_table_free(t);
  }
  char s[160]; snprintf(s, sizeof s, "of %d sounds by the dice the right octave is found in %d all the way, and the pitch within 5 cents in %d", all, right, near_);
  ok(right >= all * 0.97 && near_ >= all * 0.9, s);
}
static void none(void)
{
  static float x[96000];
  int what, good = 1;
  for (int k = 0; k < 6; k++) {
    for (int i = 0; i < 96000; i++) {
      const double t = i / 48000.0;
      x[i] = (float)(k == 0 ? 0 : k == 1 ? 0.2 * bell() : k == 2 ? (i == 30000) : k == 3 ? 0.3 : k == 4 ? 0.5 * bell() * exp(-t * 20) : (i % 7 ? 0 : 0.1 * bell()));
    }
    synth_table *t = synth_table_make(x, 95999, 48000, 0, &what);
    const int is = k == 0 || k == 3 ? SYNTH_TABLE_SILENT : SYNTH_TABLE_NO_NOTE;
    if (t || what != is) { printf("     %s: %d\n", (const char *[]){ "silence", "noise", "a click", "a steady voltage", "a drum of noise", "crackle" }[k], what); good = 0; }
    synth_table_free(t);
  }
  ok(good, "silence, noise, a click, a voltage, a drum of noise and crackle have no note");
  static const float strange[4] = { NAN, INFINITY, 1, -1 };
  ok(!synth_table_make(strange, 0, 48000, 0, &what) && !synth_table_make(strange, -5, 48000, 0, &what) && !synth_table_make(x, 95999, 0, 0, &what) && !synth_table_make(x, 95999, NAN, 0, &what) && !synth_table_make(x, 95999, 48000, 96000, &what), "nor has nonsense");
  for (int i = 0; i < 96000; i++) x[i] = strange[i % 4];
  synth_table *t = synth_table_make(x, 95999, 48000, 0, &what);
  int whole = 1;
  if (t) { heard(t, 50, 60); for (int i = 0; i < N; i++) if (!sm_sane(L[i])) whole = 0; }
  ok(whole, "numbers that are none do not get into the sound");
  synth_table_free(t);
}

/* ---- in the synth --------------------------------------------------------------------------------------------------- */
static double steps(const float *x, int from, int to) { double most = 0; for (int i = from + 1; i < to; i++) most = fmax(most, fabs(x[i] - x[i - 1])); return most; }
static void given(void)
{
  int what;
  drawn(3, 40, 1); float *x = laid(256); synth_table *a = synth_table_make(x, 3 * 256, 48000, 256, &what); free(x);
  drawn(5, 90, 1); x = laid(512); synth_table *b = synth_table_make(x, 5 * 512, 48000, 512, &what); free(x);
  synth *s = with(48000, 0, 0);
  synth_note_on(s, 0, 57, 1);
  synth_render(s, L, R, N);
  spectrum(L);
  ok(fabs(dB(height(220.0 * N / 48000) / ONE)) < 3 && dB(height(440.0 * N / 48000) / ONE) < -100 && !synth_table_used(s, a), "with none of its own, \"Own\" is a sine");
  synth_table_give(s, 1, a);
  int right = synth_table_used(s, a) && !synth_table_used(s, b);
  synth_render(s, L, R, 1);
  synth_table_give(s, 1, b);
  right = right && synth_table_used(s, a) && synth_table_used(s, b);
  synth_render(s, L, R, 300);
  right = right && synth_table_used(s, a) && synth_table_used(s, b);
  synth_render(s, L, R, 600);
  ok(right && !synth_table_used(s, a) && synth_table_used(s, b), "one that is given is in use until another has taken its place, some 5 ms later");
  double worst = 0;
  for (int i = 0; i < 40; i++) {
    const synth_table *to = i & 1 ? a : b, *from = i & 1 ? b : a;
    synth_table_give(s, 1, from);
    synth_render(s, L, R, 4000 + i * 37);
    synth_table_give(s, 1, to);
    synth_render(s, L, R, 1000);
    synth_render(s, L + 1000, R, 3000);
    static float y[8000];
    synth_table_give(s, 1, from);
    synth_render(s, y, R, 4000);
    synth_table_give(s, 1, to);
    synth_render(s, y + 4000, R, 4000);
    worst = fmax(worst, steps(y, 3990, 4060) / fmax(steps(y, 500, 3900), steps(y, 4500, 8000)));
  }
  char t[200]; snprintf(t, sizeof t, "another wave under a held note: the biggest step is %.2f of those in the two", worst);
  ok(worst <= STEP, t);
  /* oscillator 2 has another one, and no other number is an oscillator */
  synth_table_give(s, 1, a); synth_table_give(s, 2, b); synth_table_give(s, 0, b); synth_table_give(s, 3, b);
  synth_render(s, L, R, 64);
  synth_render(s, L, R, 1000);
  ok(synth_table_used(s, a) && synth_table_used(s, b), "each oscillator has its own");
  synth_table_give(s, 1, 0);
  synth_render(s, L, R, 1000);
  right = !synth_table_used(s, a) && synth_table_used(s, b);
  synth_table_give(s, 2, 0);
  synth_render(s, L, R, 1000);
  ok(right && !synth_table_used(s, b), "and gives it back");
  /* nobody plays: at once */
  synth_hush(s);
  synth_render(s, L, R, 64);
  synth_table_give(s, 1, a); synth_render(s, L, R, 32); synth_table_give(s, 1, b); synth_render(s, L, R, 32);
  ok(!synth_table_used(s, a), "where nobody plays it does so at once");
  synth_free(s);
  float look[64], full = 0;
  for (int j = 0; j <= 100; j++) { synth_table_picture(a, j, 64, look); for (int i = 0; i < 64; i++) full = fmaxf(full, fabsf(look[i])); }
  ok(full > 0.9f && full < 1.02f, "its picture is as high as its highest form");
  synth_table_free(a); synth_table_free(b); synth_table_free(0);
}

static double cost(int shape, const synth_table *t)
{
  synth *s = bare(48000);
  synth_table_give(s, 1, t); synth_table_give(s, 2, t);
  synth_set(s, SYNTH_OSC1_SHAPE, (float)shape); synth_set(s, SYNTH_OSC1_MORPH, 40);
  synth_set(s, SYNTH_OSC2_SHAPE, (float)shape); synth_set(s, SYNTH_OSC2_MORPH, 63); synth_set(s, SYNTH_OSC2_LEVEL, 0);
  for (int k = 0; k < 16; k++) { synth_bend(s, k, 0.01f); synth_note_on(s, k, 40 + 3 * k, 1); }
  const clock_t from = clock();
  for (int k = 0; k < 48000; k += 256) synth_render(s, L, R, 256);
  const double is = (double)(clock() - from) / CLOCKS_PER_SEC;
  synth_free(s);
  return is;
}
static void costs(void)
{
  static float x[2048 * 256];
  int what;
  for (int j = 0; j < 256; j++) for (int i = 0; i < 2048; i++) x[j * 2048 + i] = (float)paper(FMS, i / 2048.0, j / 255.0) + 0.01f * (float)bell();
  double took = 1e9;
  synth_table *t = 0;
  for (int k = 0; k < 3; k++) { synth_table_free(t); const clock_t from = clock(); t = synth_table_make(x, 2048 * 256, 48000, 2048, &what); took = fmin(took, (double)(clock() - from) / CLOCKS_PER_SEC); }
  double own = 1e9, fold = 1e9;
  for (int k = 0; k < 9; k++) { own = fmin(own, cost(SYNTH_OSC1_SHAPE_OWN, t)); fold = fmin(fold, cost(SYNTH_OSC1_SHAPE_FOLD, 0)); }
  char s[200]; snprintf(s, sizeof s, "256 forms of 2048 samples are made in %.2f s, and played they cost %.2f times what Fold does", took, own / fold);
  ok(t && took <= SECONDS && own / fold <= COST, s);
  synth_table_free(t);
}

/* The same bits on every chip: out of the synth's own sound, which is that already, a wavetable and a followed note are made and
   played. (What golden.txt is for the synth, these three numbers are here. They change with synth_table.c and synth_follow.c, and
   then a sound that a person kept still is the same one: what is kept is the wave, not where it came from. Only the last may not
   move, unless the sound of all kept waves is meant to.) */
static uint64_t mark(uint64_t h, const void *p, size_t n) { const unsigned char *b = p; for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 1099511628211u; return h; }
static void bits(void)
{
  static const uint64_t WANT[3] = { 0x01fef66740821fc8, 0x6706e594490eb9a0, 0x06afdc8cec895ded };
  uint64_t is[3] = { 0 };
  synth *s = bare(48000);
  synth_set(s, SYNTH_OSC1_SHAPE, SYNTH_OSC1_SHAPE_SAW); synth_set(s, SYNTH_FILTER1_TYPE, SYNTH_FILTER1_TYPE_LOW_24); synth_set(s, SYNTH_FILTER1_CUTOFF, 900);
  synth_route_set(s, 0, (synth_route){ SYNTH_FROM_LFO1, SYNTH_FROM_NONE, SYNTH_TO_FILTER1_CUTOFF, 1, 1, 3 });
  synth_route_set(s, 1, (synth_route){ SYNTH_FROM_LFO1, SYNTH_FROM_NONE, SYNTH_TO_VOICE_PITCH, 2, 1, 0.3f });
  synth_note_on(s, 0, 50, 0.8f);
  synth_render(s, L, R, N);
  synth_free(s);
  for (int k = 0; k < 2; k++) {
    int what;
    synth_table *t = synth_table_make(L, k ? 48000 : 20 * 600, 48000, k ? 0 : 600, &what);
    if (!t) continue;
    is[k] = mark(mark(14695981039346656037u, synth_table_kept(t), (size_t)(synth_table_forms(t) * synth_table_size(t)) * 2), t->hz, sizeof t->hz);
    synth_table_free(t);
  }
  int16_t kept[8 * 256];
  for (int i = 0; i < COUNT(kept); i++) kept[i] = (int16_t)((i * 7919 + i * i % 611 * 37) % 20001 - 10000);
  synth_table *t = synth_table_again(kept, 8, 256);
  if (t) {
    s = with(48000, t, 40);
    synth_route_set(s, 0, (synth_route){ SYNTH_FROM_LFO1, SYNTH_FROM_NONE, SYNTH_TO_OSC1_MORPH, 1, 1, 100 });
    synth_note_on(s, 0, 43, 1); synth_note_on(s, 0, 81, 1);
    synth_render(s, L + N, R, N);
    synth_free(s);
    is[2] = mark(14695981039346656037u, L + N, N * 4);
  }
  synth_table_free(t);
  if (memcmp(is, WANT, sizeof is)) printf("     they are 0x%016llx, 0x%016llx, 0x%016llx\n", (unsigned long long)is[0], (unsigned long long)is[1], (unsigned long long)is[2]);
  ok(!memcmp(is, WANT, sizeof is), "a wavetable, a followed note and a kept wave as it sounds: the bits that were written down");
}

/* One thread plays while another gives it one wave after the other, and frees every one as soon as it is used no more. */
static atomic_int over;
static void *player(void *p)
{
  synth *s = p;
  static float l[512], r[512];
  for (int i = 0; !atomic_load(&over); i++) {
    if (i % 50 == 0) synth_note_on(s, 0, 40 + i / 50 % 40, 1);
    if (i % 50 == 40) synth_note_off(s, 0, 40 + i / 50 % 40, 0);
    synth_render(s, l, r, 1 + i * 37 % 512);
  }
  return 0;
}
static void threads(double secs)
{
  int what, given_ = 0, freed = 0;
  drawn(3, 60, 1);
  float *x = laid(256);
  synth *s = with(48000, 0, 30);
  synth_set(s, SYNTH_OSC2_SHAPE, SYNTH_OSC2_SHAPE_OWN); synth_set(s, SYNTH_OSC2_LEVEL, 0);
  synth_table *has[8] = { 0 };
  pthread_t t;
  pthread_create(&t, 0, player, s);
  const time_t end = time(0) + (time_t)secs;
  while (time(0) < end) {
    const int i = (int)(roll() * 8);
    if (has[i] && !synth_table_used(s, has[i])) { synth_table_free(has[i]); has[i] = 0; freed++; }
    if (!has[i]) has[i] = synth_table_make(x, 3 * 256, 48000, 256, &what);
    synth_table_give(s, roll() < 0.5 ? 1 : 2, roll() < 0.1 ? 0 : has[i]);
    given_++;
  }
  atomic_store(&over, 1);
  pthread_join(t, 0);
  synth_free(s);
  for (int i = 0; i < 8; i++) synth_table_free(has[i]);
  free(x);
  char m[160]; snprintf(m, sizeof m, "%d waves were given while another thread played, and %d of them freed", given_, freed);
  ok(freed > 100, m);
}

int main(int argc, char **argv)
{
  if (argc > 1 && !strcmp(argv[1], "threads")) { threads(argc > 2 ? atof(argv[2]) : 3); return fails != 0; }
  if (argc > 1 && !strcmp(argv[1], "brief")) { bits(); return fails != 0; }
  if (argc > 1 && !strcmp(argv[1], "sounds")) { sounds(1); return fails != 0; }
  const int slow = argc > 1 && !strcmp(argv[1], "slow");
  if (argc > 1 && !strcmp(argv[1], "any")) { any(200); return fails != 0; }
  bits(); tables(); ways(); files(); guesses(); sounds(0); any(slow ? 50 : 200); none(); given();
  if (!slow) costs();
  if (fails) printf("tabletest: %d FAILED\n", fails); else puts("tabletest: all passed");
  return fails != 0;
}
