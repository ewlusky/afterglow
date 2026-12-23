/* wavetest.c - the waves that one can move through (synth_wave.h, and "Sync" in synth_osc.h) held against what is known
 * without them (sh apple/Core/synth/test/run.sh). SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 *   wavetest          every check
 *   wavetest table    the false tones by band as a table
 *
 * The judges: each wave's overtones by a formula of its own, worked out here a second way (Bessel's
 * integral, a sum over straight pieces, the formants as a chain of resonances), and a sum of sines that follows the same bend.
 *
 * The marks were written down before there was anything to measure. Heights are against the first overtone of a saw, because
 * every one of these waves is as loud as a saw. */
#include "spectrum.h"
static const double TO[] = { 5000, 10000, 16000, 20000 };       /* a band ends here */
static const double MARK[] = { -100, -95, -90, -80 };           /* no false tone in it is louder: as for a saw */
#define TEETH 12                                                /* so much less for Sync, whose overtones do not fall off until the second saw's pitch */
#define NEAR 0.1                                                /* dB: each overtone over -60 dB up to 20 kHz against its formula */
#define BETWEEN 0.01                                            /* and between two of the forms that are kept, of the wave's height */
#define VOWEL_ON 0.1                                            /* dB: a voice's overtones over -60 dB, on a key, */
#define VOWEL_OFF 1.5                                           /* and those over -30 dB between two keys */
#define LOUD 0.5                                                /* dB: as loud as a saw, wherever one stands in the wave */
#define GLIDE -45.0                                             /* dB: what a glide over octaves leaves beside the sines that glide along (the taps that give the top back are 0.034 dB off, and that alone is -48) */
#define COST 3.0                                                /* times what two saws take: two voices that are bent */
#define SAW (2 / PI)

/* ---- the overtones, by formula: a[k] for sin(k x), as loud as a saw ------------------------------------------------- */
#define MOST_K 1200
static void as_loud(double *a)
{
  double p = 0;
  for (int k = 1; k < MOST_K; k++) p += a[k] * a[k] / 2;
  for (int k = 1; k < MOST_K; k++) a[k] *= sqrt(1 / (3 * p));
}
static double mix(double a, double b, double x) { return a + (b - a) * x; }
/* Bessel's integral: the mean of cos(n t - x sin t) over a turn */
static double bessel(int n, double x) { double s = 0; for (int i = 0; i < 512; i++) { const double t = 2 * PI * i / 512; s += cos(n * t - x * sin(t)); } return s / 512; }

/* the vowels oo, oh, ah, eh, ee, of men and of women: the first three from G. Peterson and H. Barney, "Control methods used
   in a study of the vowels" (J. Acoust. Soc. Am. 24, 1952) */
static const double MEN[5][3] = { { 300, 870, 2240 }, { 570, 840, 2410 }, { 730, 1090, 2440 }, { 530, 1840, 2480 }, { 270, 2290, 3010 } };
static const double WOMEN[5][3] = { { 370, 950, 2670 }, { 590, 920, 2710 }, { 850, 1220, 2810 }, { 610, 2330, 2990 }, { 310, 2790, 3310 } };
static const double STOP[5] = { 0, 7, 11, 25, 32 };                                /* how far apart they stand */
static void form(int shape, double morph, double hz, double *a)
{
  memset(a, 0, MOST_K * sizeof *a);
  if (shape == SYNTH_OSC1_SHAPE_FOLD) {                           /* sin(b sin x) */
    const double b = 0.5 + 15.5 * morph;
    for (int k = 1; k < 80; k += 2) a[k] = 2 * bessel(k, b);
  } else if (shape == SYNTH_OSC1_SHAPE_GLASS) {                   /* sin(x + b sin 7x) */
    const double b = 5 * morph;
    a[1] = bessel(0, b);
    for (int n = 1; n < 40; n++) { a[7 * n + 1] += bessel(n, b); a[7 * n - 1] += (n & 1 ? 1 : -1) * bessel(n, b); }
  } else if (shape == SYNTH_OSC1_SHAPE_ORGAN) {                   /* one stop after the other is pulled */
    static const int STOPS[] = { 1, 2, 3, 4, 5, 6, 8, 10, 12, 16 };
    for (int i = 0; i < 10; i++) a[STOPS[i]] = fmax(0, fmin(1, 9 * morph - i + 1));
  } else if (shape == SYNTH_OSC1_SHAPE_VOICE) {
    const double high = fmax(0, fmin(1, (69 + 12 * log2(hz / 440) - 48) / 24)), at = STOP[4] * morph;
    int v = 3;
    while (v && at < STOP[v]) v--;
    double f[5], w[5] = { 80, 90, 130, 250, 300 };
    for (int i = 0; i < 3; i++) f[i] = exp(mix(log(mix(MEN[v][i], WOMEN[v][i], high)), log(mix(MEN[v + 1][i], WOMEN[v + 1][i], high)), (at - STOP[v]) / (STOP[v + 1] - STOP[v])));
    f[3] = mix(3500, 4000, high); f[4] = mix(4500, 5000, high);
    for (int k = 1; k < MOST_K && k * hz * pow(2, 1 / 24.0) <= 8000; k++) {
      a[k] = 1.0 / k;
      for (int i = 0; i < 5; i++) a[k] *= f[i] * f[i] / hypot(f[i] * f[i] - k * hz * k * hz, k * hz * (w[i] + 0.02 * f[i]));
    }
    if (!a[1]) a[1] = 1;
  }
  as_loud(a);
}
/* a saw that is begun anew with every turn while it runs r times as fast: its overtones by a sum over each straight piece */
static double teeth(double r, int k)
{
  double c = 0, s = 0, from = 0;
  const double w = 2 * PI * k;
  for (int n = 0; from < 1; n++) {                                /* (it falls at (n + 1/2) / r) */
    const double to = fmin(1, (n + 0.5) / r), slope = 2 * r, base = -2.0 * n;
    /* the integral of (slope p + base) e^(-iwp) from `from` to `to` */
    for (int e = 0; e < 2; e++) {
      const double p = e ? to : from, y = slope * p + base, g = e ? 1 : -1;
      c += g * (y * sin(w * p) / w + slope * cos(w * p) / (w * w));
      s += g * (-y * cos(w * p) / w + slope * sin(w * p) / (w * w));
    }
    from = to;
  }
  return 2 * hypot(c, s);
}

static synth *with(double rate, int shape, float morph)
{
  synth *s = bare(rate);
  synth_set(s, SYNTH_OSC1_SHAPE, (float)shape); synth_set(s, SYNTH_OSC1_MORPH, morph);
  return s;
}

/* ---- one tone ------------------------------------------------------------------------------------------------------- */
typedef struct { double band[4], off, far; } verdict;             /* off: dB, of those over `least`; far: of the wave's height */
static verdict judge(double rate, int shape, float morph, double key, double least)
{
  static double a[MOST_K];
  synth *s = with(rate, shape, morph);
  const int whole = (int)floor(key + 0.5);
  synth_set(s, SYNTH_OSC1_FINE, (float)((key - whole) * 100));
  synth_note_on(s, 0, whole, 1);
  synth_render(s, L, R, 8192);
  synth_render(s, L, R, N);
  synth_free(s);
  spectrum(L);
  const double hz = 440 * pow(2, (key - 69) / 12), bin = hz * N / rate, r = fmax(1, fmin(pow(2, 4 * morph * 0.01), 18000 / hz));
  verdict v = { { -400, -400, -400, -400 }, 0, 0 };
  if (shape == SYNTH_OSC1_SHAPE_SYNC) for (int k = 1; k < MOST_K; k++) a[k] = teeth(r, k); else form(shape, morph * 0.01, hz, a);
  for (int n = 1; n < MOST_K && n * hz < 20000 && n * hz < rate * 0.45; n++) {
    const double is = height(n * bin) / ONE;
    if (dB(a[n] / SAW) > least) v.off = fmax(v.off, fabs(dB(is / fabs(a[n]))));
    v.far = fmax(v.far, fabs(is - fabs(a[n])));
  }
  for (int k = SKIRT + 1; k < N / 2; k++) {
    const double f = k * rate / N, n = f / hz, off = fabs(n - floor(n + 0.5)) * bin;
    if ((off <= SKIRT + 1 && n > 0.5) || f < 20) continue;
    for (int b = 0; b < 4; b++) if (f < TO[b]) { v.band[b] = fmax(v.band[b], dB(mag[k] / ONE / SAW)); break; }
  }
  return v;
}

static const struct { const char *name; int shape, forms; } WAVES[] = {
  { "Sync", SYNTH_OSC1_SHAPE_SYNC, 0 }, { "Fold", SYNTH_OSC1_SHAPE_FOLD, 48 }, { "Glass", SYNTH_OSC1_SHAPE_GLASS, 16 },
  { "Organ", SYNTH_OSC1_SHAPE_ORGAN, 36 }, { "Voice", SYNTH_OSC1_SHAPE_VOICE, 32 } };
static const int KEYS[] = { 21, 31, 41, 51, 61, 71, 81, 91, 101, 108, 120, 127 };

static void tones(int print)
{
  static const double RATES[] = { 48000, 44100, 96000 };
  for (int r = 0; r < 3; r++) for (int w = 0; w < COUNT(WAVES); w++) {
    double worst[4] = { -400, -400, -400, -400 }, off = 0;
    if (print) printf("%s at %.0f Hz\n", WAVES[w].name, RATES[r]);
    for (int i = 0; i < COUNT(KEYS); i++) {
      if (RATES[r] != 48000 && i % 3 != 2) continue;
      /* (each key stands somewhere else in the wave, on one of the forms that are kept) */
      const int forms = WAVES[w].forms ? WAVES[w].forms : 37;
      for (int m = i * 5 % 7; m <= forms; m += 7) {
        const float morph = (float)(100.0 * m / forms);
        const verdict v = judge(RATES[r], WAVES[w].shape, morph, KEYS[i], -60);
        if (print) printf("  key %3d at %5.1f %%: %7.1f %7.1f %7.1f %7.1f   overtones within %.3f dB\n", KEYS[i], morph, v.band[0], v.band[1], v.band[2], v.band[3], v.off);
        for (int b = 0; b < 4; b++) worst[b] = fmax(worst[b], v.band[b]);
        off = fmax(off, v.off);
      }
    }
    int good = off <= (WAVES[w].shape == SYNTH_OSC1_SHAPE_VOICE ? VOWEL_ON : NEAR);
    for (int b = 0; b < 4; b++) if (worst[b] > MARK[b] + (WAVES[w].shape == SYNTH_OSC1_SHAPE_SYNC ? TEETH : 0)) good = 0;
    char t[240];
    snprintf(t, sizeof t, "%s at %.0f Hz: false tones to 5, 10, 16 and 20 kHz at most %.0f, %.0f, %.0f, %.0f dB; overtones within %.3f dB",
             WAVES[w].name, RATES[r], worst[0], worst[1], worst[2], worst[3], off);
    ok(good, t);
  }
}

static double power(const float *x, int n) { double s = 0; for (int i = 0; i < n; i++) s += x[i] * (double)x[i]; return s / n; }

/* between the forms, between the keys, and how loud it is on the way */
static void ways(void)
{
  for (int w = 1; w < COUNT(WAVES); w++) {
    double far = 0, off = 0, least = 400, most = -400;
    const int vowels = WAVES[w].shape == SYNTH_OSC1_SHAPE_VOICE;
    for (int i = 0; i < 40; i++) {
      const float morph = (float)(1.3 + 97.0 * i / 39);
      const double key = vowels ? 36 + i % 13 * 4 + (i % 4) * 0.25 : 45;
      const verdict v = judge(48000, WAVES[w].shape, morph, key, vowels ? -30 : 400);
      const double loud = 10 * log10(power(L, N) / (ONE * ONE / 3));
      far = fmax(far, v.far); off = fmax(off, v.off);
      least = fmin(least, loud); most = fmax(most, loud);
    }
    char t[200];
    if (vowels) snprintf(t, sizeof t, "%s: anywhere between the vowels and the keys its overtones are within %.2f dB, and it is %+.2f to %+.2f dB as loud as a saw", WAVES[w].name, off, least, most);
    else snprintf(t, sizeof t, "%s: between its forms every overtone is within %.4f of the wave's height, and it is %+.2f to %+.2f dB as loud as a saw", WAVES[w].name, far, least, most);
    ok((vowels ? off <= VOWEL_OFF : far <= BETWEEN) && least > -LOUD && most < LOUD, t);
  }
}

/* A note that glides from one row of forms to the next and the next, against a sum of sines whose phase is worked out here:
   the pitch goes in a line from one look (every 32 frames) to the next. */
static void glides(void)
{
  enum { LONG = 48000, LATE = OSC_LAG + TILT_LAG };
  static float is[LONG];
  static double a[MOST_K], phase[LONG];
  static const struct { int shape; float morph; int octaves; } CASES[] = { { SYNTH_OSC1_SHAPE_GLASS, 25, 3 }, { SYNTH_OSC1_SHAPE_ORGAN, 100 / 3.0f, 5 } };
  double worst = -400;
  for (int c = 0; c < COUNT(CASES); c++) {
    synth *s = with(96000, CASES[c].shape, CASES[c].morph);
    synth_control(s, 0, 101, 0); synth_control(s, 0, 100, 6); synth_control(s, 0, 6, 0);        /* (one keyboard: its bend is for all) */
    synth_set(s, SYNTH_PLAY_BEND_ALL, 12.0f * (float)CASES[c].octaves);
    synth_note_on(s, 0, 36, 1);
    double step = 440 * pow(2, (36 - 69) / 12.0) / 96000, at = 0;
    for (int i = 0; i < LONG; i += SYNTH_GRID) {
      const float bend = (float)i / LONG;
      synth_bend(s, 0, bend);
      synth_render(s, is + i, R, SYNTH_GRID);
      const double d = (440 * pow(2, (36 - 69 + 12 * CASES[c].octaves * bend) / 12.0) / 96000 - step) / SYNTH_GRID;
      for (int k = 0; k < SYNTH_GRID; k++, step += d) phase[i + k] = at += step;
    }
    synth_free(s);
    form(CASES[c].shape, CASES[c].morph * 0.01, 100, a);
    double left = 0, all = 0;
    for (int i = 4800; i < LONG; i++) {
      double want = 0;
      for (int k = 1; k < 80; k++) if (a[k] != 0) want += a[k] * sin(2 * PI * k * (phase[i - LATE] - floor(phase[i - LATE])));
      left += (is[i] / ONE - want) * (is[i] / ONE - want); all += want * want;
    }
    worst = fmax(worst, 10 * log10(left / all));
  }
  char t[160]; snprintf(t, sizeof t, "a glide over octaves is the same wave all the way: %.0f dB beside the sines that glide along", worst);
  ok(worst <= GLIDE, t);
}

/* Sync while its second saw is pulled up and down, against the smooth mean of the wave on paper (osctest.c, means) */
static double spline(double t)
{
  double u = 3 - fabs(t), r = 0;
  if (u <= 0) return 0;
  r = pow(u, 5);
  if (u > 1) r -= 6 * pow(u - 1, 5);
  if (u > 2) r += 15 * pow(u - 2, 5);
  return r / 120;
}
static void pulled(void)
{
  enum { MADE = 600, FINE = 2000 };
  static double paper[(MADE + 8) * FINE];
  static float out[MADE];
  static const struct { double step, r, dr; } CASES[] = { { 0.0101, 1, 0.02 }, { 0.0003, 15, -0.02 }, { 0.031, 3.3, 0 }, { 0.11, 1.7, 0.003 }, { 0.0021, 9, 0.01 } };
  double worst = 0;
  for (int c = 0; c < COUNT(CASES); c++) {
    osc o = { .at = 0.02, .step = CASES[c].step, .shape = SYNTH_OSC1_SHAPE_SYNC };
    const osc_lines l = { .ratio = { CASES[c].r, CASES[c].dr } };
    double at = o.at;
    for (int i = 0; i < MADE; i++, at += o.step) for (int k = 0; k < FINE; k++) {
      const double x = (k + 0.5) / FINE, p = at + o.step * x, r = CASES[c].r + CASES[c].dr * (i + x), q = r * (p - floor(p)), f = q - floor(q), z = r - floor(r);
      paper[i * FINE + k] = (f < 0.5 ? 2 * f : 2 * f - 2) - (z < 0.5 ? z * z : (1 - z) * (1 - z)) / r;
    }
    const double step = o.step;
    for (int i = 0; i < MADE;) {
      float e[64 + OSC_CARRY] = { 0 };
      const int n = MADE - i < 37 ? MADE - i : 37;
      memcpy(e, o.e, sizeof o.e);
      o.step = step;
      osc_run(&o, SYNTH_OSC1_SHAPE_SYNC, e, n, i, &l);
      memcpy(out + i, e, (size_t)n * sizeof *out);
      i += n;
    }
    double off = 0;
    for (int i = 10; i < MADE; i++) {
      const int m = (i - OSC_LAG + 1) * FINE;
      double sum = 0;
      for (int k = m - 3 * FINE; k < m + 3 * FINE; k++) if (k >= 0 && k < MADE * FINE) sum += paper[k] * spline((k + 0.5 - m) / FINE);
      off = fmax(off, fabs(sum / FINE - out[i]));
    }
    if (off > 0.01) printf("     step %g, %g times as fast going by %g: off by %.4f\n", CASES[c].step, CASES[c].r, CASES[c].dr, off);
    worst = fmax(worst, off);
  }
  char t[160]; snprintf(t, sizeof t, "Sync is the smooth mean of the wave on paper while its second saw is pulled (within %.4f)", worst);
  ok(worst <= 0.01, t);
}

/* Every wave under one note, and morph and pitch pulled about: cut anywhere it is the same sound to the last bit, and
   nothing sticks out of it. */
static uint32_t dice;
static int roll(int n) { dice = dice * 1664525u + 1013904223u; return (int)((dice >> 8) % (uint32_t)n); }
static void cuts(void)
{
  enum { LONG = 60000 };
  static float once[LONG], again[LONG], other[LONG];
  int same = 1, whole = 1;
  double high = 0;
  for (int t = 0; t < 2; t++) {
    synth *s = with(48000, SYNTH_OSC1_SHAPE_SYNC, 40);
    float *out = t ? again : once;
    synth_set(s, SYNTH_OSC2_LEVEL, 0); synth_set(s, SYNTH_OSC2_SHAPE, SYNTH_OSC2_SHAPE_VOICE);
    synth_route_set(s, 0, (synth_route){ SYNTH_FROM_LFO1, SYNTH_FROM_NONE, SYNTH_TO_OSC1_MORPH, 1, 1, 100 });
    synth_route_set(s, 1, (synth_route){ SYNTH_FROM_PRESS, SYNTH_FROM_NONE, SYNTH_TO_OSC2_MORPH, 1, 1, 70 });
    synth_route_set(s, 2, (synth_route){ SYNTH_FROM_LFO2, SYNTH_FROM_NONE, SYNTH_TO_OSC2_PITCH, 2, 1, 30 });
    synth_set(s, SYNTH_LFO1_RATE, 9); synth_set(s, SYNTH_LFO2_RATE, 3);
    synth_note_on(s, 1, 50, 1); synth_note_on(s, 2, 57, 1);
    for (int at = 0; at < LONG;) {
      /* (what a player does falls on the same frames in both) */
      if (at % 1000 == 0) {
        const int m = at / 1000;
        synth_bend(s, 1, (float)((m * 7) % 21 - 10) / 40); synth_press(s, 2, (float)(m * 5 % 11) / 10);
        synth_set(s, SYNTH_OSC1_SHAPE, (float)(m / 3 % 9)); synth_set(s, SYNTH_OSC2_SHAPE, (float)(8 - m / 5 % 9));
      }
      int n = 1000 - at % 1000;
      if (t) { const int cut = 1 + roll(97); if (cut < n) n = cut; }
      synth_render(s, out + at, other, n);
      at += n;
    }
    synth_free(s);
  }
  for (int i = 0; i < LONG; i++) { if (memcmp(&once[i], &again[i], 4)) same = 0; if (!sm_sane(once[i])) whole = 0; high = fmax(high, fabs(once[i]) / ONE); }
  char t[160]; snprintf(t, sizeof t, "every wave after the other under two notes that are pulled about: the same to the last bit wherever it is cut (at most %.1f high)", high);
  ok(same && whole && high < 4 * 3.2, t);
}

/* the formants of a voice stay where they are at any rate of the host */
static void rates(void)
{
  double worst = 0;
  static const double RATES[] = { 32000, 44100, 88200, 192000 };
  for (int r = 0; r < COUNT(RATES); r++) for (int key = 40; key < 90; key += 13)
    worst = fmax(worst, judge(RATES[r], SYNTH_OSC1_SHAPE_VOICE, 50, key, -40).off);
  char t[120]; snprintf(t, sizeof t, "a voice's vowels stay in their place at any rate of the host (within %.2f dB)", worst);
  ok(worst <= 0.3, t);
}

static double cost(int shape, float bend)
{
  synth *s = with(48000, shape, 40);
  synth_set(s, SYNTH_OSC2_SHAPE, (float)shape); synth_set(s, SYNTH_OSC2_MORPH, 63); synth_set(s, SYNTH_OSC2_LEVEL, 0);
  for (int k = 0; k < 16; k++) { synth_bend(s, k % 16, bend); synth_note_on(s, k % 16, 40 + 3 * k, 1); }
  const clock_t from = clock();
  for (int k = 0; k < 48000; k += 256) synth_render(s, L, R, 256);
  const double is = (double)(clock() - from) / CLOCKS_PER_SEC;
  synth_free(s);
  return is;
}
static void costs(void)
{
  /* (the least of nine rounds, each wave once in each: a machine that is busy for a while is busy for them all) */
  double saw = 1e9, least[COUNT(WAVES)], worst = 0;
  for (int w = 0; w < COUNT(WAVES); w++) least[w] = 1e9;
  for (int t = 0; t < 9; t++) {
    saw = fmin(saw, cost(SYNTH_OSC1_SHAPE_SAW, 0.01f));
    for (int w = 0; w < COUNT(WAVES); w++) least[w] = fmin(least[w], cost(WAVES[w].shape, 0.01f));
  }
  printf("     sixteen notes of two saws take %.1f %% of this processor;", 100 * saw);
  for (int w = 0; w < COUNT(WAVES); w++) { printf(" %s %.1f %%", WAVES[w].name, 100 * least[w]); worst = fmax(worst, least[w] / saw); }
  puts("");
  char t[120]; snprintf(t, sizeof t, "none of them takes more than %.1f times what a saw takes", worst);
  ok(worst <= COST, t);
}

int main(int argc, char **argv)
{
  if (argc > 1 && !strcmp(argv[1], "table")) { tones(1); return 0; }
  if (argc > 1 && !strcmp(argv[1], "ways")) { ways(); return 0; }
  const int slow = argc > 1 && !strcmp(argv[1], "slow");         /* (a sanitizer looks on: no word about what it costs) */
  pulled(); tones(0); ways(); glides(); cuts(); rates();
  if (!slow) costs();
  if (fails) printf("%d FAILED\n", fails); else puts("wavetest: all passed");
  return fails != 0;
}
