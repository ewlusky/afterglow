/* knocktest - a chord struck hard must not be squared off at the output (ag_engine.c, headroom_sub; GS_HEADROOM).
   SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

   Every sound is played twice, once far below full scale and once at the level the apps start with. Only the output
   stage can tell the two apart, so what is left of the loud one after the soft one is taken away, with a slowly moving
   gain allowed for (a straight line over each 5 ms), is distortion. With the switch off the test asks that the fault is
   there, so it cannot go blind; with it on, that it is gone. */
#include "glowcore.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { Q = 32, FRAMES = 48000 * 3 / 2, LEAD = 48000, WIN = 240 };
static float soft[FRAMES * 2], loud[FRAMES * 2];
static int fails;
#define CHECK(ok, ...) do { if (ok) printf("ok   "); else { printf("FAIL "); fails++; } printf(__VA_ARGS__); printf("\n"); } while (0)

static double play(float *to, int sound, int notes, int vel, float level, int headroom)
{
  static const int KEY[5] = { 48, 55, 60, 64, 67 };
  glow_config cfg = { 48000.0f, Q, 0 };
  glow *g = glow_open(&cfg);
  if (!g) { printf("FAIL no engine\n"); exit(1); }
  float l[Q], r[Q], peak = 0;
  glow_set(g, GS_VOICE_SPARE, 0, 4); glow_set(g, GS_PRESS, 0, GLOW_APPS_PRESS); glow_set(g, GS_HEADROOM, 0, (float)headroom);
  glow_set(g, GS_SOUND, 0, (float)sound); glow_set(g, GS_LEVEL, 0, level);
  for (int i = 0; i < LEAD; i += Q) glow_render(g, l, r, Q, 0);
  for (int k = 0; k < notes; k++) {
    const int ch = 1 + k;
    glow_midi_from(g, GLOW_PORT_MIDI, 2, 0, 1, 0xD0 | ch, 45, 0);
    glow_midi_from(g, GLOW_PORT_MIDI, 2, 0, 1, 0x90 | ch, KEY[notes == 1 ? 2 : k], vel);
  }
  for (int i = 0; i + Q <= FRAMES; i += Q) {
    glow_render(g, l, r, Q, 0);
    for (int k = 0; k < Q; k++) {
      to[2 * (i + k)] = l[k]; to[2 * (i + k) + 1] = r[k];
      if (!(fabsf(l[k]) <= 1.0f && fabsf(r[k]) <= 1.0f)) peak = 9;
      peak = fmaxf(peak, fmaxf(fabsf(l[k]), fabsf(r[k])));
    }
  }
  glow_close(g);
  return peak;
}
/* what part of loud[] is not soft[] times a gain that goes in a straight line over each window (0..1) */
static double distortion(void)
{
  double left = 0, all = 0;
  for (int w = 0; w + WIN <= FRAMES; w += WIN) {
    double aa = 0, ab = 0, bb = 0, ya = 0, yb = 0, yy = 0;
    for (int i = 0; i < WIN * 2; i++) {
      const double a = soft[2 * w + i], b = a * (i / 2) / WIN, y = loud[2 * w + i];
      aa += a * a; ab += a * b; bb += b * b; ya += y * a; yb += y * b; yy += y * y;
    }
    const double det = aa * bb - ab * ab;
    double rest = yy;
    if (det > 1e-12 * aa * bb && det > 0) { const double c = (ya * bb - yb * ab) / det, d = (yb * aa - ya * ab) / det; rest = yy - c * ya - d * yb; }
    left += rest > 0 ? rest : 0; all += yy;
  }
  return all > 0 ? sqrt(left / all) : 1;
}
int main(void)
{
  int bent = 0, n = 0; double most = 0, one = 0; int at = 0, at1 = 0, over = 0;
  for (int s = 0; s < 28; s++) {
    n++;
    play(soft, s, 4, 88, 0.2f, 0);
    play(loud, s, 4, 88, 0.8f, 0); if (distortion() > 0.06) bent++;
    if (play(loud, s, 4, 88, 0.8f, 1) > 0.9) over++;
    double d = distortion(); if (d > most) { most = d; at = s; }
    play(soft, s, 1, 88, 0.2f, 0);
    if (play(loud, s, 1, 88, 0.8f, 1) > 0.9) over++;
    d = distortion(); if (d > one) { one = d; at1 = s; }
  }
  CHECK(bent >= 15, "without the switch %d of %d sounds square off a chord of four notes (more than 6 %% of it is distortion)", bent, n);
  CHECK(most < 0.07, "with it none does: %.1f %% at most (sound %d)", 100 * most, at);
  CHECK(one < 0.055, "and one note is cleaner still: %.1f %% at most (sound %d)", 100 * one, at1);
  CHECK(over == 0, "nothing comes out louder than the output's own top");

  /* a sound that never comes near the top is not touched: what the old knee took from it (a third of its cube) is all
     there is between the two */
  play(soft, 21, 1, 88, 0.2f, 0); play(loud, 21, 1, 88, 0.2f, 1);
  double off = 0, top = 0; for (int i = 0; i < FRAMES * 2; i++) { off = fmax(off, fabs(loud[i] - soft[i])); top = fmax(top, fabs(soft[i])); }
  CHECK(top > 0.02 && off < 1e-4, "a quiet sound goes through as it is (%.0e between them, %.3f at its loudest)", off, top);

  /* it lets go again: a soft note a second and a half after a hard chord is as loud as with no chord before it */
  glow_config cfg = { 48000.0f, Q, 0 };
  double e[2];
  for (int with = 0; with < 2; with++) {
    glow *g = glow_open(&cfg); float l[Q], r[Q]; e[with] = 0;
    glow_set(g, GS_HEADROOM, 0, 1); glow_set(g, GS_SOUND, 0, 5);
    for (int k = 0; with && k < 5; k++) glow_midi_from(g, GLOW_PORT_MIDI, 2, 0, 1, 0x91 + k, 48 + 5 * k, 120);
    for (int i = 0; i < 4800; i += Q) glow_render(g, l, r, Q, 0);
    for (int k = 0; with && k < 5; k++) glow_midi_from(g, GLOW_PORT_MIDI, 2, 0, 1, 0x81 + k, 48 + 5 * k, 0);
    for (int i = 0; i < 48000 * 6; i += Q) glow_render(g, l, r, Q, 0);
    glow_midi_from(g, GLOW_PORT_MIDI, 2, 0, 1, 0x91, 60, 60);
    for (int i = 0; i < 24000; i += Q) { glow_render(g, l, r, Q, 0); for (int k = 0; k < Q; k++) e[with] += l[k] * l[k] + r[k] * r[k]; }
    glow_close(g);
  }
  const double db = 10 * log10(e[1] / e[0]);
  CHECK(fabs(db) < 1, "and it lets go again: a soft note after a hard chord is as loud as ever (%.2f dB)", db);
  if (fails) { printf("knocktest: %d FAILED\n", fails); return 1; }
  return 0;
}
