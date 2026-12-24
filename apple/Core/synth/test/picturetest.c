/* SynthCore's tests: what a sound looks like (synth_picture.c). SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "../include/synth_picture.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define NB SYNTH_PICTURE_BANDS
#define NT SYNTH_PICTURE_TIMES
static int fails;
static void check(int ok, const char *what, double got)
{
  printf("%s %s (%.2f)\n", ok ? "ok  " : "FAIL", what, got);
  fails += !ok;
}

static float V[SYNTH_PARAMS];
static synth_route R[SYNTH_ROUTES];
static synth_hand H;
static float A[SYNTH_PICTURE_SIZE], B[SYNTH_PICTURE_SIZE], C[SYNTH_PICTURE_SIZE];

static void set(const char *key, float v) { V[synth_param_find(key)] = v; }
static void fresh(void)                /* one plain sine, held at full level, nothing else */
{
  for (int i = 0; i < SYNTH_PARAMS; i++) V[i] = synth_param_at(i)->start;
  memset(R, 0, sizeof R);
  H = (synth_hand){ .key = 69, .strike = 0.7f, .slide = 0.5f, .lift = 0.5f };
  set("osc1.shape", 0);
  set("osc2.level", -60);
  set("sub.level", -60);
  set("noise.level", -60);
  set("filter1.type", 0);
  set("amp.attack", 0.001f);
  set("amp.sustain", 100);
  set("amp.release", 0.05f);
}
static float at(const float *p, int ear, int band, int t) { return p[(ear * NB + band) * NT + t]; }
static int band_of(double hz) { return (int)(log(hz / 55.0) / log(13000.0 / 55.0) * NB); }
static int moment(double seconds) { return (int)lround(pow(seconds / 2.6, 1 / 1.8) * (NT - 1)); }
static int loudest(const float *p, int ear, int t)
{
  int most = 0;
  for (int b = 1; b < NB; b++) if (at(p, ear, b, t) > at(p, ear, most, t)) most = b;
  return most;
}
static double ink_from(const float *ink, int band)      /* all of it from this band up */
{
  double sum = 0;
  for (int e = 0; e < 2; e++) for (int b = band; b < NB; b++) for (int t = 0; t < NT; t++) sum += at(ink, e, b, t);
  return sum;
}

/* a wave as it looks, against its formula */
static void waves(void)
{
  float x[256];
  double far = 0, most = 0, top = 0;
  synth_picture_wave(SYNTH_OSC1_SHAPE_FOLD, 50, 100, 256, x);                 /* sin(16 sin x), which reaches 1 */
  for (int i = 0; i < 256; i++) far = fmax(far, fabs(x[i] - sin(16 * sin(6.283185307179586 * (i + 0.5) / 256))));
  synth_picture_wave(SYNTH_OSC1_SHAPE_GLASS, 50, 40, 256, x);
  for (int i = 0; i < 256; i++) { const double p = 6.283185307179586 * (i + 0.5) / 256; far = fmax(far, fabs(x[i] - sin(p + 2 * sin(7 * p)))); }
  synth_picture_wave(SYNTH_OSC1_SHAPE_SYNC, 50, 50, 256, x);                  /* a saw that runs four times */
  for (int i = 0; i < 256; i++) { const double p = fmod(4 * (i + 0.5) / 256, 1); far = fmax(far, fabs(x[i] - (p < 0.5 ? 2 * p : 2 * p - 2) / (1 - 4 / 256.0))); }
  synth_picture_wave(SYNTH_OSC1_SHAPE_PULSE, 25, 0, 256, x);
  for (int i = 0; i < 256; i++) far = fmax(far, fabs(x[i] - (i < 64 ? 1 : -1)));
  check(far < 0.03, "Fold, Glass, Sync and Pulse look as they do on paper: at most apart", far);
  for (int shape = 0; shape < synth_param_at(synth_param_find("osc1.shape"))->choices; shape++) for (int m = 0; m <= 100; m += 5) {
    synth_picture_wave(shape, 5 + 0.9 * m, m, 256, x);
    double high = 0, sum = 0;
    for (int i = 0; i < 256; i++) { high = fmax(high, fabs(x[i])); sum += x[i]; }
    most = fmax(most, fabs(high - 1));
    if (shape != SYNTH_OSC1_SHAPE_PULSE && shape != SYNTH_OSC1_SHAPE_SYNC) top = fmax(top, fabs(sum / 256));
  }
  check(most < 1e-6 && top < 1e-3, "every wave, however far through it, fills its picture and lies about its middle", most);
}

/* and what the effects do, against theirs */
static void effects(void)
{
  enum { N = 257 };                                              /* tones: 20 Hz, and then 25.7 to an octave */
  float x[256], y[N];
  double far = 0;
#define TONE(hz) ((int)(log((hz) / 20.0) / log(1000) * (N - 1) + 0.5))
#define HZ(i) (20 * pow(1000, (i) / (double)(N - 1)))
  synth_picture_drive(SYNTH_DRIVE_KIND_HARD, 24, 20000, 256, x);             /* a sine four times too high, cut off */
  for (int i = 0; i < 256; i++) far = fmax(far, fabs(x[i] - fmax(-1, fmin(1, 3.96 * sin(6.283185307179586 * (i + 0.5) / 256)))));
  check(far < 0.12, "Hard: a sine with its tops cut off, at most apart", far);
  synth_picture_drive(SYNTH_DRIVE_KIND_FOLD, 24, 20000, 256, x);
  int turns = 0;
  for (int i = 1, up = 1; i < 256; i++) if (x[i] != x[i - 1] && (x[i] > x[i - 1]) != up) { up = !up; turns++; }
  check(turns == 10, "Fold, four times as high: each half comes back five times", turns);
  synth_picture_drive(SYNTH_DRIVE_KIND_TUBE, 18, 20000, 256, x);
  float low = 0, high = 0;
  for (int i = 0; i < 256; i++) { low = fminf(low, x[i]); high = fmaxf(high, x[i]); }
  check(fabsf(high + low) > 0.1f, "Tube leans to one side by", fabsf(high + low));
  synth_picture_drive(SYNTH_DRIVE_KIND_HARD, 36, 500, 256, x);
  check(fabsf(x[2]) < 0.6f && x[90] > 0.9f, "its high cut rounds the edges off", x[2]);

  synth_picture_eq(6, 100, -9, 1000, 1, 12, 8000, N, y);
  check(fabsf(y[0] - 6) < 0.3f && fabsf(y[TONE(1000)] + 9) < 0.3f && fabsf(y[N - 1] - 12) < 0.6f, "the equalizer's low end, its middle and its top: at 1 kHz", y[TONE(1000)]);
  synth_picture_eq(0, 100, 0, 1000, 1, 0, 8000, N, y);
  far = 0;
  for (int i = 0; i < N; i++) far = fmax(far, fabs(y[i]));
  check(far < 1e-4, "at nothing it is a straight line", far);

  synth_picture_phaser(50, 800, 3, 0, N, y);
  int holes = 0;
  far = 0;
  for (int i = 1; i < N - 1; i++) if (y[i] < y[i - 1] && y[i] <= y[i + 1] && y[i] < -10) {
    const double there = 800 * tan(3.141592653589793 * (2 * holes++ + 1) / 12);      /* half turns of six all-passes */
    far = fmax(far, fabs(log2(HZ(i) / there)));
  }
  check(holes == 3 && far < 0.06, "three notches where three belong: at most so many octaves away", far);
  synth_picture_phaser(0, 800, 3, 40, N, y);
  far = 0;
  for (int i = 0; i < N; i++) far = fmax(far, fabs(y[i]));
  check(far < 1e-4, "with no mix there are none", far);

  check(fabs(synth_picture_comp(-12.04, -30, 4) + 12.04) < 0.01, "a note leaves the compressor as loud as it came", synth_picture_comp(-12.04, -30, 4));
  const double a = synth_picture_comp(-20, -30, 4), b = synth_picture_comp(-4, -30, 4), c = synth_picture_comp(-60, -30, 4) + 60;
  check(fabs(b - a - 4) < 0.01 && fabs(c - 0.75 * 17.96) < 0.02, "16 dB more in, 4 more out; and what is under it comes up by", c);
}

int main(void)
{
  const int mid = moment(0.8), end = moment(2.3);
  waves();
  effects();
  fresh();
  check(synth_picture(V, R, 0, 0, &H, A), "it is measured", 1);
  check(loudest(A, 0, mid) == band_of(440) && loudest(A, 1, mid) == band_of(440), "a sine of 440 Hz stands in its band, in both ears", loudest(A, 0, mid));
  const float side = at(A, 0, band_of(440), mid) - at(A, 0, band_of(440) + 4, mid);
  check(side > 60, "and in no other: dB to the fourth band above", side);
  check(at(A, 0, band_of(440), mid) - at(A, 0, band_of(440), end) > 60, "let go, it is gone: dB", at(A, 0, band_of(440), mid) - at(A, 0, band_of(440), end));
  check(at(A, 0, band_of(440), 0) - at(A, 0, band_of(440), mid) > -8, "it is there from the first moment: dB to later", at(A, 0, band_of(440), 0) - at(A, 0, band_of(440), mid));
  synth_picture(V, R, 0, 0, &H, B);
  check(!memcmp(A, B, sizeof A), "measured again it is the same", 1);

  H.key = 45;
  synth_picture(V, R, 0, 0, &H, B);
  check(loudest(B, 0, mid) == band_of(110), "two octaves lower, two octaves lower", loudest(B, 0, mid));
  H.key = 69;

  set("amp.attack", 1);
  synth_picture(V, R, 0, 0, &H, B);
  const float early = at(B, 0, band_of(440), moment(1.0)) - at(B, 0, band_of(440), moment(0.05));
  check(early > 12, "a slow attack swells: dB from 0.05 s to 1 s", early);

  fresh();
  set("master.balance", -100);
  synth_picture(V, R, 0, 0, &H, B);
  const float ears = at(B, 0, band_of(440), mid) - at(B, 1, band_of(440), mid);
  check(ears > 40, "all the way to the left it is on the left: dB", ears);

  /* ink */
  synth_picture_ink(A, A, C);
  double most = 0, least = 1;
  for (int i = 0; i < SYNTH_PICTURE_SIZE; i++) { most = fmax(most, C[i]); least = fmin(least, C[i]); }
  check(most <= 1 && most > 0.8 && least >= 0, "ink lies between 0 and 1 and reaches up", most);
  for (int i = 0; i < SYNTH_PARAMS; i++) if (strstr(synth_param_at(i)->key, ".level")) V[i] = -60;
  synth_picture(V, R, 0, 0, &H, B);
  synth_picture_ink(B, B, C);
  most = 0;
  for (int i = 0; i < SYNTH_PICTURE_SIZE; i++) most = fmax(most, C[i]);
  check(most == 0, "silence has none", most);

  /* a press that opens the filter shows as more of the high tones, against the same sound unpressed */
  fresh();
  set("osc1.shape", 2);
  set("filter1.type", 1);
  set("filter1.cutoff", 500);
  H.key = 48;
  R[0] = (synth_route){ synth_source_find("press"), 0, synth_target_find("filter1.cutoff"), 1, 1, 3 };
  synth_picture(V, R, 0, 0, &H, A);
  H.press = 1;
  synth_picture(V, R, 0, 0, &H, B);
  synth_picture_ink(A, A, C);
  const double calm = ink_from(C, band_of(1200)), low = at(B, 0, band_of(130), mid) - at(A, 0, band_of(130), mid);
  synth_picture_ink(B, A, C);
  const double pressed = ink_from(C, band_of(1200));
  check(pressed > 2 * calm + 20, "pressing adds ink above 1.2 kHz", pressed - calm);
  check(fabs(low) < 2, "and leaves the ground tone nearly as it was: dB (closed, the filter takes 1.1 from it)", low);

  /* the copies of a wave: one alone is the note; of eight the outermost are at the spread and as far apart as told */
  float at_[16] = { 9, 9 };
  synth_picture_copies(1, 50, 80, at_);
  check(at_[0] == 0 && at_[1] == 0, "one copy is where the note is", at_[1]);
  synth_picture_copies(8, 50, 80, at_);
  float far = 0, high = 0, sum = 0;
  for (int i = 0; i < 8; i++) { far = fmaxf(far, fabsf(at_[2 * i])); high = fmaxf(high, fabsf(at_[2 * i + 1])); sum += at_[2 * i + 1]; }
  check(fabsf(far - 0.8f) < 1e-4f && fabsf(high - 50) < 1e-3f && fabsf(sum) < 0.3f, "eight copies: the outermost at the spread, about the note", high);

  printf(fails ? "picturetest: %d FAILED\n" : "picturetest: all passed\n", fails);
  return fails != 0;
}
