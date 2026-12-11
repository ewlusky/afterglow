/* AFTERGLOW – the bench's meter: loudness after ITU-R BS.1770-4 (K-weighting, 400 ms blocks, the two gates), and a
 * small speaker's share (a Butterworth high-pass at 350 Hz, 12 dB an octave: a model, not a measurement).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky). */
#ifndef AG_METER_H
#define AG_METER_H
#include <math.h>
#include <string.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#define FS 44100
#define MAXS (FS * 20)
/* ---------------------------------------------------------------- loudness: ITU-R BS.1770-4 ---------------------- */
typedef struct { double b0, b1, b2, a1, a2, z1, z2; } bq;
static double bq_run(bq *f, double x) { double y = f->b0 * x + f->z1; f->z1 = f->b1 * x - f->a1 * y + f->z2; f->z2 = f->b2 * x - f->a2 * y; return y; }
static void k_weight(bq *s, bq *h)
{
  double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
  double K = tan(M_PI * f0 / FS), Vh = pow(10.0, G / 20.0), Vb = pow(Vh, 0.4996667741545416), a0 = 1.0 + K / Q + K * K;
  memset(s, 0, sizeof *s); memset(h, 0, sizeof *h);
  s->b0 = (Vh + Vb * K / Q + K * K) / a0; s->b1 = 2.0 * (K * K - Vh) / a0; s->b2 = (Vh - Vb * K / Q + K * K) / a0;
  s->a1 = 2.0 * (K * K - 1.0) / a0; s->a2 = (1.0 - K / Q + K * K) / a0;
  f0 = 38.13547087602444; Q = 0.5003270373238773; K = tan(M_PI * f0 / FS); a0 = 1.0 + K / Q + K * K;
  h->b0 = 1.0; h->b1 = -2.0; h->b2 = 1.0; h->a1 = 2.0 * (K * K - 1.0) / a0; h->a2 = (1.0 - K / Q + K * K) / a0;
}
static void hp2(bq *f, double fc)                          /* a small speaker: a Butterworth high-pass, 12 dB an octave */
{
  double w = 2.0 * M_PI * fc / FS, al = sin(w) / (2.0 * 0.70710678), c = cos(w), a0 = 1.0 + al;
  memset(f, 0, sizeof *f);
  f->b0 = (1.0 + c) / 2.0 / a0; f->b1 = -(1.0 + c) / a0; f->b2 = f->b0; f->a1 = -2.0 * c / a0; f->a2 = (1.0 - al) / a0;
}
static double lufs_of(double z) { return z > 1e-20 ? -0.691 + 10.0 * log10(z) : -200.0; }
static void loudness_run(const float *L, const float *R, int n, int speaker, double *integ, double *mmax)
{
  static double zl[MAXS / 4410 + 8];
  bq s[2], h[2], sp[2];
  k_weight(&s[0], &h[0]); k_weight(&s[1], &h[1]); hp2(&sp[0], 350.0); hp2(&sp[1], 350.0);
  int hop = FS / 10, nb = 0;
  double acc[64]; int ai = 0; memset(acc, 0, sizeof acc);
  /* mean squares per 100 ms, then 400 ms blocks of four */
  double m = 0; int k = 0;
  for (int i = 0; i < n; i++) {
    double xl = L[i], xr = R[i];
    if (speaker) { xl = bq_run(&sp[0], xl); xr = bq_run(&sp[1], xr); }
    xl = bq_run(&h[0], bq_run(&s[0], xl)); xr = bq_run(&h[1], bq_run(&s[1], xr));
    m += xl * xl + xr * xr;
    if (++k == hop) { acc[ai & 63] = m / hop; ai++; m = 0; k = 0;
      if (ai >= 4) zl[nb++] = (acc[(ai - 1) & 63] + acc[(ai - 2) & 63] + acc[(ai - 3) & 63] + acc[(ai - 4) & 63]) * 0.25; }
  }
  double mx = -200, sum = 0; int cnt = 0;
  for (int j = 0; j < nb; j++) { double lj = lufs_of(zl[j]); if (lj > mx) mx = lj; if (lj > -70) { sum += zl[j]; cnt++; } }
  double rel = cnt ? lufs_of(sum / cnt) - 10.0 : -200; sum = 0; cnt = 0;
  for (int j = 0; j < nb; j++) { double lj = lufs_of(zl[j]); if (lj > -70 && lj > rel) { sum += zl[j]; cnt++; } }
  *integ = cnt ? lufs_of(sum / cnt) : -200; *mmax = mx;
}
#endif
