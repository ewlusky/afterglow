/* spectrum.h - what osctest.c and filttest.c listen with: a spectrum whose own false tones lie under -170 dB, and a voice
 * that plays its parts at their own height. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "../synth_int.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define PI 3.14159265358979323846
#define COUNT(a) ((int)(sizeof(a) / sizeof *(a)))

static int fails;
static void ok(int good, const char *what) { printf("%s %s\n", good ? "ok  " : "FAIL", what); if (!good) fails++; }

#define N 65536
static float L[N * 2], R[N * 2];
static double re[N], im[N], mag[N / 2];

static void fft(void)
{
  for (int i = 1, j = 0; i < N; i++) {
    int bit = N >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) { double t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
  }
  for (int len = 2; len <= N; len <<= 1) for (int k = 0; k < len / 2; k++) {
    const double c = cos(2 * PI * k / len), s = -sin(2 * PI * k / len);
    for (int i = k; i < N; i += len) {
      const int j = i + len / 2;
      const double a = re[j] * c - im[j] * s, b = re[j] * s + im[j] * c;
      re[j] = re[i] - a; im[j] = im[i] - b; re[i] += a; im[i] += b;
    }
  }
}
static double bessel0(double x) { double s = 1, t = 1; for (int k = 1; k < 80; k++) { t *= x / (2 * k) * (x / (2 * k)); s += t; } return s; }
/* the spectrum of x under a Kaiser window whose own skirts are under -170 dB: a tone of height 1 has 1 at its bin */
#define BETA 18.0
#define SKIRT 7                 /* bins on each side that belong to a tone */
static void spectrum(const float *x)
{
  static double w[N];
  static double sum;
  if (!sum) for (int i = 0; i < N; i++) { const double t = 2.0 * i / (N - 1) - 1; sum += w[i] = bessel0(BETA * sqrt(1 - t * t)) / bessel0(BETA); }
  for (int i = 0; i < N; i++) { re[i] = x[i] * w[i] * 2 / sum; im[i] = 0; }
  fft();
  for (int i = 0; i < N / 2; i++) mag[i] = hypot(re[i], im[i]);
}
/* a tone's height from its bins' power, for a tone that lies between two of them */
__attribute__((unused)) static double height(double bin)
{
  static double flat;
  if (!flat) {                  /* (what a tone of height 1 comes to, wherever it lies) */
    static float x[N];
    for (int i = 0; i < N; i++) x[i] = (float)sin(2 * PI * 1000.3 * i / N);
    double keep[N / 2]; memcpy(keep, mag, sizeof keep);
    spectrum(x);
    for (int k = 1000 - SKIRT; k <= 1000 + SKIRT; k++) flat += mag[k] * mag[k];
    memcpy(mag, keep, sizeof keep);
  }
  double p = 0;
  const int at = (int)(bin + 0.5);
  for (int k = at - SKIRT; k <= at + SKIRT; k++) if (k > 0 && k < N / 2) p += mag[k] * mag[k];
  return sqrt(p / flat);
}
static double dB(double x) { return 20 * log10(x > 1e-12 ? x : 1e-12); }

/* a voice that gives its oscillators at their own height: no strike, no envelope, the master at 0 dB */
static synth *bare(double rate)
{
  synth *s = synth_new(rate);
  if (!s) { puts("FAIL no memory"); exit(1); }
  synth_set(s, SYNTH_MASTER_VOLUME, 0); synth_set(s, SYNTH_AMP_STRIKE, 0); synth_set(s, SYNTH_AMP_ATTACK, 0.001f); synth_set(s, SYNTH_AMP_SUSTAIN, 100);
  return s;
}
#define ONE 0.25                /* one voice (VOICE_GAIN in synth.c) */
