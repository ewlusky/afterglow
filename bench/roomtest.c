/* AFTERGLOW – the room's checks: what it answers to one click, plain and dense (AG_ROOM_DENSE). Not part of the firmware.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *   cc -O2 -std=c99 -DAG_ROOM_DENSE -I app -o build/roomtest bench/roomtest.c app/ag_bank.c -lm && build/roomtest
 *   build/roomtest raw      the plain room's answer as 32-bit floats: the same from a build without AG_ROOM_DENSE
 * The measure is the normalised echo density of Abel and Huang (AES 121, 2006): in a window of 40 ms, the share of
 * samples further out than one standard deviation, over the share noise has. 1 is as smooth as noise; near 0 is separate
 * echoes, heard as grain on drums. The targets were set before the dense room was first measured (22 Dec 2026). */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "../app/ag_engine.c"

#define FS 48000
#define N (FS * 4)
static float X[2][N + AG_BLOCK];
static int fails;
static void check(int ok, const char *what) { if (!ok) fails++; printf("%s %s\n", ok ? "ok  " : "FAIL", what); }

/* one click into the room's own bus; the left answer from the click on. dense < 0: the switch is turned at 100 ms */
static int answer(float *out, int n, float space, int dense)
{
  static float l[AG_BLOCK], r[AG_BLOCK];
  int got = 0, bad = 0;
  ag_engine_init((float)FS);
  memset(&ag_prm, 0, sizeof ag_prm);
  memset(rv_buf, 0, sizeof rv_buf); memset(rv_lp, 0, sizeof rv_lp); memset(ap_buf, 0, sizeof ap_buf);   /* (a start leaves the room as it rang) */
  rv_z = rv_prev[0] = rv_prev[1] = 0; rv_quiet = AG_ROOM_N;
#ifdef AG_ROOM_DENSE
  memset(df_buf, 0, sizeof df_buf);
#endif
  ag_prm.space = space; ag_prm.volume = 1.0f;
#ifdef AG_ROOM_DENSE
  ag_prm.dense = dense > 0;
#endif
  for (int b = 0; got < n; b++) {
#ifdef AG_ROOM_DENSE
    if (dense < 0 && got >= FS / 10) ag_prm.dense = 1;
#endif
    ag_block_begin(AG_SUB); ag_block_voices(0, 0, 0); ag_block_voices(0, 0, 1);
    if (b == 40) { BUS[0].x[B_REV][0] = 0.5f; BUS[0].used[B_REV] = 1; }
    ag_block_end(l, r);
    if (b >= 40) for (int i = 0; i < AG_SUB && got < n; i++) { if (!(l[i] == l[i]) || fabsf(l[i]) > 4.0f) bad++; out[got++] = l[i]; }
  }
  return bad;
}
static int first_of(const float *x, int n) { for (int i = 0; i < n; i++) if (fabsf(x[i]) > 1e-7f) return i; return n; }
static double energy(const float *x, int n) { double e = 0; for (int i = 0; i < n; i++) e += (double)x[i] * x[i]; return e; }
static double rt60(const float *x, int n)               /* from where the answer's energy still to come is 5 dB down, to 25 */
{
  double all = energy(x, n), e = all; int a = -1, b = -1;
  for (int i = 0; i < n; i++) {
    if (a < 0 && e < all * pow(10.0, -0.5)) a = i;
    if (b < 0 && e < all * pow(10.0, -2.5)) { b = i; break; }
    e -= (double)x[i] * x[i];
  }
  return (double)(b - a) / FS * 3.0;
}
static double density(const float *x, int n, int t)
{
  const int w = FS / 50; double var = 0, sum = 0, out = 0;
  for (int i = t - w; i <= t + w; i++) if (i >= 0 && i < n) { double h = 0.5 - 0.5 * cos(3.14159265358979 * (i - t + w) / w); var += h * x[i] * x[i]; sum += h; }
  double sd = sqrt(var / sum);
  for (int i = t - w; i <= t + w; i++) if (i >= 0 && i < n) { double h = 0.5 - 0.5 * cos(3.14159265358979 * (i - t + w) / w); if (fabs(x[i]) > sd) out += h; }
  return out / sum / 0.3173105;                             /* (erfc(1 / sqrt 2): what noise has) */
}
static int dense_at(const float *x, int n, double *low) /* ms from its first sound to a density of 0.9; the lowest from 20 to 200 ms */
{
  int at = -1; *low = 9;
  for (int ms = 0; ms <= 200; ms += 4) {
    double d = density(x, n, ms * FS / 1000);
    if (at < 0 && d >= 0.9) at = ms;
    if (ms >= 20 && d < *low) *low = d;
  }
  return at;
}

int main(int argc, char **argv)
{
  if (argc > 1 && !strcmp(argv[1], "raw")) { answer(X[0], N, 0.5f, 0); fwrite(X[0], sizeof(float), N, stdout); return 0; }
#ifndef AG_ROOM_DENSE
  printf("roomtest: built without AG_ROOM_DENSE, only `raw` says anything\n"); return 0;
#else
  static const float SPACE[3] = { 0.2f, 0.5f, 1.0f };
  char m[200];
  for (int s = 0; s < 3; s++) {
    int bad = answer(X[0], N, SPACE[s], 0) + answer(X[1], N, SPACE[s], 1);
    int f0 = first_of(X[0], N), f1 = first_of(X[1], N); double low0, low1;
    int at0 = dense_at(X[0] + f0, N - f0, &low0), at1 = dense_at(X[1] + f1, N - f1, &low1);
    double r0 = rt60(X[0] + f0, N - f0), r1 = rt60(X[1] + f1, N - f1), db = 10.0 * log10(energy(X[1], N) / energy(X[0], N));
    snprintf(m, sizeof m, "SPACE %.1f: the dense room is as dense as noise within 20 ms of its first sound (%d ms; the plain room %d ms)", (double)SPACE[s], at1, at0);
    check(at1 >= 0 && at1 <= 20 && (at0 < 0 || at0 > 100), m);
    snprintf(m, sizeof m, "  and stays so to 200 ms (never under 0.75: %.2f; the plain room %.2f)", low1, low0);
    check(low1 >= 0.75 && low0 < 0.5, m);
    snprintf(m, sizeof m, "  as long (RT60 %.2f s, plain %.2f s: within 5 %%)", r1, r0);
    check(fabs(r1 / r0 - 1.0) <= 0.05, m);
    snprintf(m, sizeof m, "  as loud (%+.2f dB: within 1 dB)", db);
    check(fabs(db) <= 1.0, m);
    snprintf(m, sizeof m, "  no later (%+.1f ms: within 5 ms), and nothing but numbers", (double)(f1 - f0) * 1000.0 / FS);
    check(f1 - f0 <= FS * 5 / 1000 && f1 >= f0 && !bad, m);
  }
  {                                                         /* the switch turned while the room sounds, and the room's end */
    static float y[FS * 12];
    int bad = answer(y, FS * 12, 0.2f, -1), last = 0;
    float jump = 0;
    for (int i = FS / 10 - 64; i < FS / 10 + 4800; i++) if (fabsf(y[i] - y[i - 1]) > jump) jump = fabsf(y[i] - y[i - 1]);
    for (int i = 0; i < FS * 12; i++) if (y[i] != 0.0f) last = i;
    snprintf(m, sizeof m, "the switch turned while the room sounds: no jump past the click's own (%.4f), nothing but numbers", (double)jump);
    check(!bad && jump < 0.05f, m);
    snprintf(m, sizeof m, "and the dense room ends: silence, to the last bit, from %.1f s on", (double)(last + 1) / FS);
    check(last < FS * 11, m);
  }
  printf(fails ? "roomtest: %d FAILED\n" : "roomtest: all passed\n", fails);
  return fails ? 1 : 0;
#endif
}
