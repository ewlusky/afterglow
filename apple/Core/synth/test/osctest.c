/* osctest.c - the oscillators held against what is known without them (sh apple/Core/synth/test/run.sh).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 *   osctest          every check
 *   osctest table    the false tones by band as a table (what the marks below were held against)
 *
 * The judges: a wave's Fourier series, by formula; and the running mean that the rounding stands for, worked out the
 * long way from the wave on paper. The sound is taken where a host takes it, from synth_render.
 *
 * The marks were written down before anything was measured. A false tone is judged by where it lies (noisier-handoff,
 * lib/cards/dsp-core.md: the single worst one is nearly always where nobody hears it), in dB against the wave's first
 * overtone, on every tenth key from A0 to C8 and on the highest there is. */
#include "../synth_int.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define PI 3.14159265358979323846
static const double TO[] = { 5000, 10000, 16000, 20000 };       /* a band ends here */
static const double MARK[] = { -100, -95, -90, -80 };           /* no false tone in it is louder: saw, square, triangle */
#define NARROW 12                                               /* so much less for the narrowest pulse, whose own first overtone is weak */
#define OVERTONE 0.1                                            /* dB: each overtone up to 20 kHz against its formula */
#define CENTS 0.05                                              /* the pitch */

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
static double height(double bin)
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

/* the height of overtone n of a wave whose top is 1 */
static double series(int shape, int n, double w)
{
  switch (shape) {
  case SYNTH_OSC1_SHAPE_SAW: return 2 / (PI * n);
  case SYNTH_OSC1_SHAPE_PULSE: return 4 / (PI * n) * fabs(sin(PI * n * w));
  case SYNTH_OSC1_SHAPE_TRIANGLE: return 2 * fabs(sin(PI * n * w)) / (PI * PI * n * n * w * (1 - w));
  default: return n == 1;
  }
}

/* a voice that gives its oscillators at their own height: no strike, no envelope, the master at 0 dB */
static synth *bare(double rate)
{
  synth *s = synth_new(rate);
  if (!s) { puts("FAIL no memory"); exit(1); }
  synth_set(s, SYNTH_MASTER_VOLUME, 0); synth_set(s, SYNTH_AMP_STRIKE, 0); synth_set(s, SYNTH_AMP_ATTACK, 0.001f); synth_set(s, SYNTH_AMP_SUSTAIN, 100);
  return s;
}
#define ONE 0.25                /* one voice (VOICE_GAIN in synth.c) */

typedef struct { double band[4], overtone, cents, height, constant; } verdict;
static verdict judge(double rate, int shape, float width, int key)
{
  synth *s = bare(rate);
  synth_set(s, SYNTH_OSC1_SHAPE, (float)shape); synth_set(s, SYNTH_OSC1_WIDTH, width);
  synth_note_on(s, 0, key, 1);
  synth_render(s, L, R, 8192);
  synth_render(s, L, R, N);
  synth_free(s);
  spectrum(L);
  const double hz = 440 * pow(2, (key - 69) / 12.0), bin = hz * N / rate, w = width * 0.01, first = series(shape, 1, w);
  verdict v = { { -400, -400, -400, -400 }, 0, 0, height(bin) / ONE, 0 };
  /* the pitch: the peak through its three highest bins */
  int top = (int)(bin + 0.5);
  for (int k = top - 3; k <= top + 3; k++) if (k > 0 && mag[k] > mag[top]) top = k;
  if (top > 1) {
    const double a = log(mag[top - 1]), b = log(mag[top]), c = log(mag[top + 1]);
    v.cents = 1200 * log2((top + 0.5 * (a - c) / (a - 2 * b + c)) / bin);
  }
  for (int n = 1; n * hz < 20000 && n * hz < rate / 2; n++) {
    const double want = series(shape, n, w);
    if (dB(want / first) > -80) v.overtone = fmax(v.overtone, fabs(dB(height(n * bin) / ONE / want)));
  }
  double sum = 0;
  for (int i = 0; i < N; i++) sum += L[i] * (0.5 - 0.5 * cos(2 * PI * i / N)) * 2 / N;
  v.constant = fabs(sum) / ONE;
  for (int k = SKIRT + 1; k < N / 2; k++) {
    const double f = k * rate / N, n = f / hz, off = fabs(n - floor(n + 0.5)) * bin;
    if (off <= SKIRT + 1 && n > 0.5) continue;
    if (f < 20) continue;
    for (int b = 0; b < 4; b++) if (f < TO[b]) { v.band[b] = fmax(v.band[b], dB(mag[k] / ONE / first)); break; }
  }
  return v;
}

static const struct { const char *name; int shape; float width; } WAVES[] = {
  { "saw", SYNTH_OSC1_SHAPE_SAW, 50 }, { "square", SYNTH_OSC1_SHAPE_PULSE, 50 }, { "pulse 25 %", SYNTH_OSC1_SHAPE_PULSE, 25 },
  { "pulse 5 %", SYNTH_OSC1_SHAPE_PULSE, 5 }, { "triangle", SYNTH_OSC1_SHAPE_TRIANGLE, 50 }, { "triangle 95 %", SYNTH_OSC1_SHAPE_TRIANGLE, 95 },
  { "sine", SYNTH_OSC1_SHAPE_SINE, 50 } };
#define COUNT(a) ((int)(sizeof(a) / sizeof *(a)))
static const int KEYS[] = { 21, 31, 41, 51, 61, 71, 81, 91, 101, 108, 120, 127 };

static void waves(int print)
{
  static const double RATES[] = { 48000, 44100, 96000 };
  for (int r = 0; r < 3; r++) for (int k = 0; k < COUNT(WAVES); k++) {
    double worst[4] = { -400, -400, -400, -400 }, overtone = 0, cents = 0, constant = 0;
    if (print) printf("%s at %.0f Hz\n", WAVES[k].name, RATES[r]);
    for (int i = 0; i < COUNT(KEYS); i++) {
      if (RATES[r] != 48000 && i % 3 != 2) continue;
      const verdict v = judge(RATES[r], WAVES[k].shape, WAVES[k].width, KEYS[i]);
      if (print) printf("  key %3d: %7.1f %7.1f %7.1f %7.1f   overtones within %.3f dB, pitch %+.4f ct, constant %.1e\n", KEYS[i], v.band[0], v.band[1], v.band[2], v.band[3], v.overtone, v.cents, v.constant);
      for (int b = 0; b < 4; b++) worst[b] = fmax(worst[b], v.band[b]);
      overtone = fmax(overtone, v.overtone); cents = fmax(cents, fabs(v.cents)); constant = fmax(constant, v.constant);
    }
    int good = overtone <= OVERTONE && cents <= CENTS && constant < 1e-4;
    for (int b = 0; b < 4; b++) if (worst[b] > MARK[b] + (WAVES[k].width == 5 ? NARROW : 0)) good = 0;
    char t[240];
    snprintf(t, sizeof t, "%s at %.0f Hz: false tones to 5, 10, 16 and 20 kHz at most %.0f, %.0f, %.0f, %.0f dB; overtones within %.3f dB, pitch within %.3f ct",
             WAVES[k].name, RATES[r], worst[0], worst[1], worst[2], worst[3], overtone, cents);
    ok(good, t);
  }
}

/* The oscillator alone against the mean it stands for: the wave on paper, gone over by the six-sample spline, as a sum
   over a two-thousandth of a sample. Pitch and width move all the while, the width as fast as its knob can (synth.c,
   SMOOTH_S), which is faster than a slow wave turns. (A triangle that falls within a sample or two while its width runs
   is not quite made of straight pieces: it may be 0.01 off, for as long as the width runs. In the last six the wave
   becomes another one half way: the jump is rounded, the corner that comes with it is not. It is small in a low note; a
   high one goes to a pulse and from one, at the sine's top, where neither has a slope: there the jump stands alone.) */
static double spline(double t)
{
  double u = 3 - fabs(t), r = 0;
  if (u <= 0) return 0;
  r = pow(u, 5);
  if (u > 1) r -= 6 * pow(u - 1, 5);
  if (u > 2) r += 15 * pow(u - 2, 5);
  return r / 120;
}
static void means(void)
{
  enum { MADE = 600, FINE = 2000 };
  static double paper[(MADE + 8) * FINE];
  static float out[MADE];
  static const struct { int shape, then; double step, w, dw, by; } CASES[] = {
    { SYNTH_OSC1_SHAPE_SAW, SYNTH_OSC1_SHAPE_SAW, 0.0101, 0.5, 0, 0.004 }, { SYNTH_OSC1_SHAPE_SAW, SYNTH_OSC1_SHAPE_SAW, 0.31, 0.5, 0, 0.004 }, { SYNTH_OSC1_SHAPE_PULSE, SYNTH_OSC1_SHAPE_PULSE, 0.0101, 0.05, 0.00094, 0.004 },
    { SYNTH_OSC1_SHAPE_PULSE, SYNTH_OSC1_SHAPE_PULSE, 0.0003, 0.05, 0.0008, 0.004 }, { SYNTH_OSC1_SHAPE_PULSE, SYNTH_OSC1_SHAPE_PULSE, 0.0003, 0.95, -0.00094, 0.004 }, { SYNTH_OSC1_SHAPE_PULSE, SYNTH_OSC1_SHAPE_PULSE, 0.27, 0.05, 0.00094, 0.004 },
    { SYNTH_OSC1_SHAPE_TRIANGLE, SYNTH_OSC1_SHAPE_TRIANGLE, 0.0101, 0.05, 0.00094, 0.004 }, { SYNTH_OSC1_SHAPE_TRIANGLE, SYNTH_OSC1_SHAPE_TRIANGLE, 0.0003, 0.05, 0.00094, 0.004 }, { SYNTH_OSC1_SHAPE_TRIANGLE, SYNTH_OSC1_SHAPE_TRIANGLE, 0.05, 0.95, -0.00094, 0.01 },
    { SYNTH_OSC1_SHAPE_SAW, SYNTH_OSC1_SHAPE_PULSE, 0.0101, 0.3, 0, 0.01 }, { SYNTH_OSC1_SHAPE_PULSE, SYNTH_OSC1_SHAPE_TRIANGLE, 0.0031, 0.3, 0, 0.01 },
    /* to a sine and away from one, at the sine's top: there a high one's height, which is made smaller beforehand, counts most */
    { SYNTH_OSC1_SHAPE_SAW, SYNTH_OSC1_SHAPE_SINE, 3.23 / 300, 0.5, 0, 0.01 }, { SYNTH_OSC1_SHAPE_SINE, SYNTH_OSC1_SHAPE_SAW, 3.23 / 300, 0.5, 0, 0.01 },
    { SYNTH_OSC1_SHAPE_PULSE, SYNTH_OSC1_SHAPE_SINE, 39.23 / 300, 0.5, 0, 0.01 }, { SYNTH_OSC1_SHAPE_SINE, SYNTH_OSC1_SHAPE_PULSE, 39.23 / 300, 0.5, 0, 0.01 } };
  double worst = 0;
  int good = 1;
  for (int c = 0; c < COUNT(CASES); c++) {
    const int sine = CASES[c].shape == SYNTH_OSC1_SHAPE_SINE || CASES[c].then == SYNTH_OSC1_SHAPE_SINE;
    osc o = { .at = 0.02, .step = CASES[c].step, .dstep = sine ? 0 : CASES[c].step * 0.001, .shape = CASES[c].shape };
    const osc_line w = { CASES[c].w, CASES[c].dw }, high = { 1 / osc_tilt(CASES[c].step), 0 };
    double at = o.at, step = o.step;
    for (int i = 0; i < MADE; i++, at += step, step += o.dstep) for (int k = 0; k < FINE; k++) {
      const double x = (k + 0.5) / FINE, p = at + step * x;
      paper[i * FINE + k] = osc_wave(i < MADE / 2 ? CASES[c].shape : CASES[c].then, p - floor(p), w.from + w.d * (i + x));
    }
    for (int i = 0; i < MADE;) {
      float e[64 + OSC_CARRY] = { 0 };
      const int end = i < MADE / 2 ? MADE / 2 : MADE, n = end - i < 37 ? end - i : 37;
      memcpy(e, o.e, sizeof o.e);
      osc_run(&o, i < MADE / 2 ? CASES[c].shape : CASES[c].then, e, n, i, w, high);
      memcpy(out + i, e, (size_t)n * sizeof *out);
      i += n;
    }
    /* (out[i] is sample i - OSC_LAG, which stands at the end of step i - OSC_LAG) */
    double off = 0;
    for (int i = 10; i < MADE; i++) {
      const int m = (i - OSC_LAG + 1) * FINE;
      double sum = 0;
      for (int k = m - 3 * FINE; k < m + 3 * FINE; k++) if (k >= 0 && k < MADE * FINE) sum += paper[k] * spline((k + 0.5 - m) / FINE);
      off = fmax(off, fabs(sum / FINE - out[i]));
    }
    if (off > CASES[c].by) good = 0, printf("     shape %d to %d, step %g, width %g going by %g: off by %.4f\n", CASES[c].shape, CASES[c].then, CASES[c].step, CASES[c].w, CASES[c].dw, off);
    worst = fmax(worst, off);
  }
  char t[160]; snprintf(t, sizeof t, "jumps and corners are the smooth mean of the wave on paper, while pitch, width and shape move (within %.4f)", worst);
  ok(good, t);
}

/* the way down by itself: a tone at each frequency in, what comes out */
static void way_down(void)
{
  double flat = 0, stop = -400;
  for (int k = 1; k < 200; k++) {
    const double f = k / 400.0;                   /* of the upper rate */
    if (f > 0.2268 && f < 0.2733) continue;
    down d = { 0 };
    double c = 0, s = 0;
    for (int i = 0; i < 6000; i++) {
      const float y = down_run(&d, (float)sin(2 * PI * f * 2 * i), (float)sin(2 * PI * f * (2 * i + 1)));
      if (i < 2000) continue;
      const double w = (1 - cos(2 * PI * (i - 2000 + 0.5) / 4000)) / 4000;
      c += y * w * 2 * cos(4 * PI * f * i); s += y * w * 2 * sin(4 * PI * f * i);
    }
    const double g = dB(hypot(c, s));
    if (f < 0.25) flat = fmax(flat, fabs(g)); else stop = fmax(stop, g);
  }
  char t[160]; snprintf(t, sizeof t, "the way down to the host's rate: flat to %.4f dB where it is heard, %.0f dB down where it would fold", flat, stop);
  ok(flat < 0.001 && stop < -100, t);
}

/* how long after its event a sound is there, in frames of the host */
static double late(double rate, int shape)
{
  synth *s = bare(rate);
  synth_set(s, SYNTH_OSC1_SHAPE, (float)shape);
  synth_note_on(s, 0, 69, 1);
  synth_render(s, L, R, N);
  synth_free(s);
  const double w = 2 * PI * 440 / rate;
  double c = 0, q = 0;                            /* (the first overtone began at 0 and going up: what is its phase now?) */
  for (int i = 0; i < 40000; i++) { const double g = 1 - cos(2 * PI * (i + 0.5) / 40000); c += L[8192 + i] * g * cos(w * (8192 + i)); q += L[8192 + i] * g * sin(w * (8192 + i)); }
  return atan2(-c, q) / w;
}
static void lateness(void)
{
  const double sine = late(48000, SYNTH_OSC1_SHAPE_SINE), saw = late(48000, SYNTH_OSC1_SHAPE_SAW), quick = late(96000, SYNTH_OSC1_SHAPE_SAW);
  char t[160]; snprintf(t, sizeof t, "the sound is %.2f frames behind its event (%.3f ms), and %.2f at 96 kHz", saw, saw / 48, quick);
  ok(fabs(sine - saw) < 0.01 && saw > 3 && saw < 4.5 && quick < 5.5, t);
}

static double level(const float *x, int n) { double s = 0; for (int i = 0; i < n; i++) s += x[i] * (double)x[i]; return sqrt(s / n); }

static void parts(void)
{
  /* the second oscillator, seven semitones and 30 cents up, at -12 dB; the sub at -6 */
  synth *s = bare(48000);
  synth_set(s, SYNTH_OSC1_SHAPE, SYNTH_OSC1_SHAPE_SINE); synth_set(s, SYNTH_OSC2_SHAPE, SYNTH_OSC2_SHAPE_SINE);
  synth_set(s, SYNTH_OSC1_SEMIS, -5); synth_set(s, SYNTH_OSC1_FINE, -40);
  synth_set(s, SYNTH_OSC2_SEMIS, 7); synth_set(s, SYNTH_OSC2_FINE, 30); synth_set(s, SYNTH_OSC2_LEVEL, -12); synth_set(s, SYNTH_SUB_LEVEL, -6);
  synth_note_on(s, 0, 69, 1);
  synth_render(s, L, R, 8192); synth_render(s, L, R, N);
  spectrum(L);
  const double per = N / 48000.0, one = 440 * pow(2, -5.4 / 12), two = 440 * pow(2, 7.3 / 12);
  ok(fabs(dB(height(one * per) / ONE)) < 0.02 && fabs(dB(height(two * per) / ONE) + 12) < 0.02 && fabs(dB(height(one / 2 * per) / ONE / (4 / PI)) + 6) < 0.02
     && fabs(dB(height(one * 1.5 * per) / ONE / (4 / PI / 3)) + 6) < 0.02,
     "each oscillator has its own pitch and level, and the sub is a square an octave under the first");
  synth_free(s);

  /* the same wave from both, in step: twice as high; and every shape's first overtone in step with a sine */
  int step = 1;
  for (int k = 0; k < 4; k++) {
    double alone[2];
    for (int both = 0; both < 2; both++) {
      s = bare(48000);
      synth_set(s, SYNTH_OSC1_SHAPE, SYNTH_OSC1_SHAPE_SINE); synth_set(s, SYNTH_OSC2_SHAPE, (float)k); synth_set(s, SYNTH_OSC2_FINE, 0);
      synth_set(s, SYNTH_OSC2_LEVEL, 0); synth_set(s, SYNTH_OSC1_LEVEL, both ? 0 : -60);
      synth_note_on(s, 0, 57, 1);
      synth_render(s, L, R, 8192); synth_render(s, L, R, N);
      spectrum(L);
      alone[both] = height(220 * per) / ONE;
      synth_free(s);
    }
    if (fabs(alone[1] - alone[0] - 1) > 0.002) step = 0;
  }
  ok(step, "two oscillators at one pitch add up, whatever their shapes");

  /* noise: as loud as its level says, as much of it in each kilohertz, and another one in each note */
  double low[2] = { 0, 0 }, high[2] = { 0, 0 }, loud = 0;
  for (int r = 0; r < 2; r++) {
    const double rate = r ? 96000 : 48000;
    s = bare(rate);
    synth_set(s, SYNTH_OSC1_LEVEL, -60); synth_set(s, SYNTH_NOISE_LEVEL, 0);
    synth_note_on(s, 0, 60, 1);
    synth_render(s, L, R, 8192); synth_render(s, L, R, N);
    if (r) loud = level(L, N) / ONE;
    spectrum(L);
    for (int k = 1; k < N / 2; k++) { const double f = k * rate / N; if (f < 5000) low[r] += mag[k] * mag[k]; else if (f > 15000 && f < 20000) high[r] += mag[k] * mag[k]; }
    synth_free(s);
  }
  s = bare(48000);
  synth_set(s, SYNTH_OSC1_LEVEL, -60); synth_set(s, SYNTH_NOISE_LEVEL, 0);
  synth_note_on(s, 0, 60, 1); synth_render(s, L, R, N);
  const double single = level(L + 8192, N - 8192);
  synth_control(s, 0, 120, 0); synth_render(s, L, R, 4096);
  synth_note_on(s, 0, 60, 1); synth_note_on(s, 0, 61, 1); synth_render(s, L, R, N);      /* (struck on one frame) */
  const double pair = level(L + 8192, N - 8192);
  synth_free(s);
  ok(fabs(dB(loud * sqrt(3))) < 0.1 && fabs(dB(high[0] / low[0])) / 2 < 0.5 && fabs(dB(low[1] / low[0])) / 2 < 0.5 && fabs(dB(pair / single) - 3.01) < 0.15,
     "the noise is white, as loud at any rate of the host, and each note has its own");

  /* a level pulled up and down, a width swept, a shape changed under a note: nothing sticks out of the sound */
  s = bare(48000);
  synth_set(s, SYNTH_OSC1_SHAPE, SYNTH_OSC1_SHAPE_PULSE); synth_set(s, SYNTH_OSC2_LEVEL, 0);
  synth_note_on(s, 0, 45, 1);
  float high_top = 0;
  int whole = 1;
  for (int k = 0; k < 400; k++) {
    synth_set(s, SYNTH_OSC1_WIDTH, k & 1 ? 5 : 95); synth_set(s, SYNTH_OSC2_WIDTH, k & 2 ? 5 : 95); synth_set(s, SYNTH_OSC2_SHAPE, (float)(k / 3 % 4));
    synth_set(s, SYNTH_OSC2_LEVEL, k % 5 ? 0 : -60); synth_set(s, SYNTH_SUB_LEVEL, k % 7 ? -60 : 0); synth_set(s, SYNTH_OSC1_SEMIS, (float)(k % 97 - 48));
    synth_render(s, L, R, 333);
    for (int i = 0; i < 333; i++) { if (!sm_sane(L[i])) whole = 0; high_top = fmaxf(high_top, fabsf(L[i])); }
  }
  synth_free(s);
  ok(whole && high_top < ONE * 1.25 * (1.9 + 1.9 + 1), "every knob of the oscillators at once: it stays within the height of its parts");
}

/* 1 / the share of a processor that sixteen voices take: for people, no check */
static void cost(void)
{
  synth *s = bare(48000);
  synth_set(s, SYNTH_OSC2_LEVEL, 0); synth_set(s, SYNTH_SUB_LEVEL, 0); synth_set(s, SYNTH_NOISE_LEVEL, 0);
  for (int k = 0; k < 16; k++) synth_note_on(s, k % 16, 40 + 3 * k, 1);
  const clock_t from = clock();
  for (int k = 0; k < 48000 * 4; k += 256) synth_render(s, L, R, 256);
  printf("     sixteen notes with everything on take %.1f %% of this processor\n", 100.0 * (double)(clock() - from) / CLOCKS_PER_SEC / 4);
  synth_free(s);
}

int main(int argc, char **argv)
{
  if (argc > 1 && !strcmp(argv[1], "table")) { waves(1); return 0; }
  means(); way_down(); lateness(); waves(0); parts(); cost();
  if (fails) printf("%d FAILED\n", fails); else puts("osctest: all passed");
  return fails != 0;
}
