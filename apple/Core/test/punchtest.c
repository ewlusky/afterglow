/* AFTERGLOW – the punch-ins (app/ag_punch.h) by themselves, on made-up sounds: in time, no clicks, home again, nothing lost.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *   run.sh builds and runs it: punchtest [seconds of random fingers, 30]
 * The engine is included whole, for what it keeps to itself. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "ag_engine.c"

static int fails;
#define OK(c, ...) do { int ok_ = (c); if (!ok_) fails++; printf(ok_ ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); } while (0)
static unsigned seed = 1;
static int rnd(int n) { seed = seed * 1103515245u + 12345u; return (int)((seed >> 8) % (unsigned)n); }

/* the loops' clock as the player gives it: whole units, a fraction carried */
static int c_run, c_pos, c_du; static float c_fr; static long T;
static float L[AG_SUB], R[AG_SUB], D[AG_SUB];
static float (*src)(long);
static void start(float sr, float bpm, float (*s)(long))
{
  ag_engine_init(sr); ag_prm.tempo = bpm; T = 0; c_fr = 0; c_pos = c_du = 0; c_run = 1; src = s;
}
static void step(void)
{
  c_pos += c_run ? c_du : 0; if (c_pos >= 8 * 98304) c_pos -= 8 * 98304;
  float x = (float)AG_SUB * ag_prm.tempo * 24576.0f / (60.0f * SR) + c_fr; c_du = (int)x; c_fr = x - (float)c_du;
  ag_punch_clock(c_run, c_pos / 98304, (float)(c_pos % 98304));
  for (int k = 0; k < AG_SUB; k++) { L[k] = D[k] = src(T + k); R[k] = -L[k]; }
  pn_sub(L, R, 0); T += AG_SUB;
}
static float tone(long t) { return 0.3f * sinf(6.2831853f * (float)fmod((double)t * 110.0 / SR, 1.0)); }
static float beats(long t)                                 /* a hit each eighth, each bar's sixteen of their own pitch */
{
  double e = SR * 60.0 / ag_prm.tempo / 2; long i = (long)((double)t / e); float q = (float)((double)t - (double)i * e) / SR;
  return 0.5f * expf(-q / 0.03f) * sinf(6.2831853f * 300.0f * powf(2.0f, (float)(i * 5 % 13) / 12.0f) * q);
}
static float then(long t) { float f = t < (long)(3.5f * SR) ? 200.0f : 1000.0f; return 0.3f * sinf(6.2831853f * (float)fmod((double)t * f / SR, 1.0)); }
static float power(const float *x, int n, float f)
{
  double a = 0, b = 0;
  for (int i = 0; i < n; i++) { double p = 6.283185307 * f * i / SR; a += x[i] * cos(p); b += x[i] * sin(p); }
  return (float)(2 * sqrt(a * a + b * b) / n);
}

int main(int argc, char **argv)
{
  const int secs = argc > 1 ? atoi(argv[1]) : 30;
  static const float rates[3] = { 44100, 48000, 96000 };
  static float o[96000];
  /* idle */
  start(48000, 120, beats); int same = 1;
  for (int i = 0; i < 6000; i++) { step(); for (int k = 0; k < AG_SUB; k++) same &= L[k] == D[k] && R[k] == -D[k]; }
  OK(same, "no pad down: the mix is as it was, to the last bit");
  /* joins: a low tone has nothing sudden in it, and a cut would be the only thing that has */
  for (int p = 0; p < PU_FX; p++) {
    float worst = 0, peak = 0; int back = 1;
    for (int n = 0; n < 24; n++) {
      start(rates[n % 3], 70.0f + (float)rnd(100), tone);
      for (int i = 0, m = 1500 + rnd(800); i < m; i++) step();
      float a = 0, b = 0; int hold = 300 + rnd(2500);
      ag_punch(p, 1, (float)rnd(100) / 99.0f);
      for (int i = 0; i < hold + 900; i++) {
        if (i == hold / 2) ag_punch(p, 1, (float)rnd(100) / 99.0f);
        if (i == hold) ag_punch(p, 0, 0);
        step();
        for (int k = 0; k < AG_SUB; k++) { float d = f_abs(L[k] - 2 * a + b); if (d > worst) worst = d; b = a; a = L[k]; if (f_abs(a) > peak) peak = f_abs(a); if (i > hold + 600) back &= L[k] == D[k]; }
        if (i == 0) worst = 0;                             /* (a and b were nothing yet) */
      }
    }
    OK(worst < (p == PU_SCRATCH ? 0.05f : 0.02f) && peak < 0.45f && back, "%-8s no click (the sharpest corner %.4f, a hard cut's is near 0.5), no jump in level (%.2f from 0.30), and home again", PNP[p].name, (double)worst, (double)peak);
  }
  /* repeats fall on the lines */
  { int off = 0, all = 0;
    for (int n = 0; n < 60; n++) {
      start(rates[n % 3], 60.0f + (float)rnd(120), beats); for (int i = 0, m = 2000 + rnd(2000); i < m; i++) step();
      int p = rnd(2); ag_punch(p, 1, 0.35f); uint32_t c = pn_cuts;
      float iv = PN_IV[p][1];
      for (int i = 0; i < 1500; i++) {
        step();
        if (pn_cuts != c) { c = pn_cuts; all++; float u = (float)(c_pos % 98304), x = u / iv; x = (x - (float)(int)x) * iv; float du = (float)c_du + 1; if (x > 1.0f && x < iv - du) off++; }
      }
    }
    OK(all > 400 && !off, "%d repeats of ROLL and TRIPLET at sixty speeds: %d off their lines", all, off); }
  /* a long hold keeps its sound: the ring has gone round since */
  for (int j = 0; j < 2; j++) {
    int p = j ? PU_FREEZE : PU_ROLL;
    start(48000, 120, then); while (T < (long)(3 * SR) + 1600) step();
    ag_punch(p, 1, j ? 1.0f : 0.0f); for (int i = 0; i < 1500 * 14; i++) step();
    for (int i = 0; i < 1500; i++) { step(); memcpy(o + i * AG_SUB, L, sizeof L); }
    OK(power(o, 48000, 200) > 0.08f && power(o, 48000, 1000) < 0.01f, "%s held for 14 seconds still plays what it caught (%.2f, and %.2f of what came after)", PNP[p].name, (double)power(o, 48000, 200), (double)power(o, 48000, 1000));
  }
  /* the dice come round every two bars, and never deal a hole */
  { int differ = 0, lines = 0, holes = 0;
    for (int n = 0; n < 48; n++) {
      static const float bp[4] = { 90, 97.3f, 120, 133 }; int seen[2][16]; memset(seen, -1, sizeof seen);
      start(rates[n % 3], bp[n % 4], beats); ag_prm.punch[0] = ((float)(n / 3) + 0.5f) / 16.0f;
      while (c_pos < 2 * 98304 - 3000) step();
      int p = n & 1 ? PU_GLITCH : PU_SHUFFLE, last = c_pos / 12288, first = last; float loud = 0; ag_punch(p, 1, 0);
      while (c_pos > 2 * 98304 - 3000 && c_pos < 6 * 98304 - 1500) {
        step(); int w = c_pos / 12288, x = (c_pos % 12288);
        if (w != last) { if (last != first && loud < 0.05f) holes++; last = w; loud = 0; }
        for (int k = 0; k < AG_SUB; k++) if (f_abs(L[k]) > loud) loud = f_abs(L[k]);
        if (x > 6000 && x < 6000 + c_du) { int q = w & 15, c = PC.kind * 100 + (int)(PC.kind == 2 ? PC.sub_iv / 512 : 0); if (seen[0][q] >= 0) { lines++; differ += seen[0][q] != c; } seen[0][q] = c; }
      }
    }
    OK(lines > 500 && !differ && !holes, "the dice's %d eighths: %d not as two bars before, %d silent", lines, differ, holes); }
  /* letting go behind a hit: it is heard */
  { int lost = 0, all = 0;
    for (int p = 0; p <= PU_GLITCH; p++) for (int n = 0; n < 20; n++) {
      start(48000, 80.0f + (float)rnd(80), beats); double e = SR * 60.0 / ag_prm.tempo / 2;
      long at = (long)(e * (12 + rnd(8))), up = at + (long)((0.005 + 0.001 * rnd(34)) * SR);
      while (T < at - (long)(SR * 0.7f)) step();
      ag_punch(p, 1, (float)rnd(100) / 99.0f); while (T + AG_SUB <= up) step();
      if (!pn_tk_to) continue;                             /* (the mix itself was playing: it was heard) */
      ag_punch(p, 0, 0); float m = 0; for (int i = 0; i < 60; i++) { step(); for (int k = 0; k < AG_SUB; k++) if (f_abs(L[k]) > m) m = f_abs(L[k]); }
      all++; lost += m < 0.25f;
    }
    OK(!lost, "let go 5 to 38 ms behind a hit, %d times: %d not heard", all, lost); }
  /* fingers: two on one effect, a muted player's, one that goes and comes in one block */
  start(48000, 120, beats); step();
  ag_punch_fx(0, 1); ag_punch(12, 1, 0.5f); ag_punch(12, 0, 0);
  OK(fx_touch_on[0] == 1, "an effect stays for the finger that is still on it"); ag_punch_fx(0, 0); OK(fx_touch_on[0] == 0, "and goes with the last");
  ag_prm.tr[1].mute = 1; pn_on(77, 1, PU_STOP); step(); OK(PC.pad == -1, "a muted player's punch-ins do nothing"); ag_prm.tr[1].mute = 0; step(); OK(PC.pad == PU_STOP, "and do when it is heard again"); pn_all_off(-1);
  start(48000, 120, tone); for (int i = 0; i < 1500; i++) step();
  ag_punch(PU_STOP, 1, 0); for (int i = 0; i < 3000; i++) step();
  float m = PC.m; ag_punch(PU_STOP, 0, 0); ag_punch(PU_STOP, 1, 0); step(); OK(m == 0 && PC.m > 0.9f, "let go and touched again in one block: it begins again");
  /* anything at all */
  int bad = 0; float top = 0;
  for (int s = 0; s < 3; s++) {
    start(rates[s], 120, beats); if (s) pn_w = 0xFFFF0000u;   /* (the frames' counter goes round) */
    for (long i = 0; i < (long)((float)secs * rates[s] / AG_SUB / 3); i++) {
      if (!rnd(50)) { uint32_t id = 1u + (uint32_t)rnd(20); pn_touch *t = pn_find(id); if (t) pn_drop(t); else pn_on(id, rnd(5) - 1, rnd(16)); }
      if (!rnd(6)) { pn_touch *t = pn_find(1u + (uint32_t)rnd(20)); if (t) { t->press = (float)rnd(100) / 99.0f; t->bend = (float)(rnd(97) - 48); t->slide = (float)rnd(100) / 99.0f; } }
      if (!rnd(4000)) ag_prm.tempo = 40.0f + (float)rnd(200);
      if (!rnd(4000)) c_run = !c_run;
      if (!rnd(4000)) pn_all_off(rnd(5) - 1);
      if (!rnd(3000)) ag_prm.tr[rnd(4)].mute ^= 1;
      if (!rnd(2000)) ag_prm.punch[rnd(3)] = (float)rnd(100) / 99.0f;
      step(); for (int k = 0; k < AG_SUB; k++) { float v = f_abs(L[k]); if (!(v < 4)) bad++; else if (v > top) top = v; }
    }
    pn_all_off(-1); for (int i = 0; i < 1500; i++) step();
    for (int k = 0; k < AG_SUB; k++) bad += L[k] != D[k];
  }
  OK(!bad, "%d seconds of random fingers: nothing out of bounds (at most %.2f), and home at the end", secs, (double)top);
  printf(fails ? "punchtest: %d FAILED\n" : "punchtest: all as it should be\n", fails);
  return fails != 0;
}
