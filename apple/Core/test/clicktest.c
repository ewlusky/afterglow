/* clicktest - an effect that comes on under a held chord must not click (ag_fx_dsp.h, fxmd_listen; GS_FX_LINE).
   SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

   A low, soft chord is held and one effect is switched on. A click is an edge: how far the sound's slope turns from one
   frame to the next. The sharpest one in the first 60 ms is held against the sharpest one of the same effect a while
   later, when it runs (and 54 dB down is no click). With the switch off the test asks that the fault is there, so it cannot go blind; with it on, that
   it is gone, the first time, the second, and when one of the two takes over from the other. */
#include "glowcore.h"
#include "ag_fx.h"
#include "ag_play.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { Q = 32 };
static int fails;
#define CHECK(ok, ...) do { if (ok) printf("ok   "); else { printf("FAIL "); fails++; } printf(__VA_ARGS__); printf("\n"); } while (0)

static float x1[2], x2[2];
static double edge(glow *g, double ms)               /* the sharpest edge in so many ms */
{
  double e = 0; float l[Q], r[Q];
  for (long n = (long)(ms * 48) / Q; n > 0; n--) {
    glow_render(g, l, r, Q, 0);
    for (int k = 0; k < Q; k++) for (int c = 0; c < 2; c++) {
      const float x = c ? r[k] : l[k];
      e = fmax(e, fabs(x - 2.0 * x1[c] + x2[c])); x2[c] = x1[c]; x1[c] = x;
    }
  }
  return e;
}
/* how: 0 the first time, 1 the second, 2 from the other effect. -> the edge as it comes on over the edge as it runs, dB */
static double comes_on(int kind, int sound, int how, int latch, int notes, float x, float y, int line)
{
  static const int KEY[3] = { 36, 43, 48 };
  glow_config cfg = { 48000.0f, Q, 0 };
  glow *g = glow_open(&cfg);
  if (!g) { printf("FAIL no engine\n"); exit(1); }
  glow_set(g, GS_VOICE_SPARE, 0, 4); glow_set(g, GS_PRESS, 0, GLOW_APPS_PRESS); glow_set(g, GS_HEADROOM, 0, 1); glow_set(g, GS_FX_LINE, 0, (float)line);
  glow_set(g, GS_SOUND, 0, (float)sound); glow_set(g, GS_SPACE, 0, 0);
  for (int s = 0; s < 2; s++) {
    glow_set(g, GS_FX_KIND, s, (float)(s ? (kind == FX_EMULSION ? FX_WOBBLER : FX_EMULSION) : kind));
    glow_set(g, GS_FX_X, s, x); glow_set(g, GS_FX_Y, s, y); glow_set(g, GS_FX_Z, s, 0); glow_set(g, GS_FX_LATCH, s, 0);
  }
#define FX_ON(s, on) do { if (latch) glow_set(g, GS_FX_LATCH, (s), (on)); else glow_post(g, GLOW_PORT_SCREEN, 0, PE_FX, (s), (on)); } while (0)
  edge(g, 100);
  for (int k = 0; k < notes; k++) glow_midi_from(g, GLOW_PORT_MIDI, 2, 0, 1, 0x91 + k, KEY[k], 50);
  edge(g, 1500);
  if (how == 1) { FX_ON(0, 1); edge(g, 400); FX_ON(0, 0); edge(g, 600); }
  if (how == 2) { FX_ON(1, 1); edge(g, 400); }
  FX_ON(0, 1);
  const double on = edge(g, 60);
  edge(g, 200);
  const double runs = edge(g, 400);
  glow_close(g);
  if (on < 0.002) return 0;                          /* (54 dB down: a straight fade of 8 ms has such a corner; no click) */
  return 20 * log10((on + 1e-7) / (runs + 1e-7));
}
int main(void)
{
  static const int SOUND[3] = { 0, 10, 21 };                      /* Afterglow, Sub Press, Warm Pad */
  static const char *HOW[3] = { "the first time", "the second time", "in place of the other one" };
  for (int f = 0; f < 2; f++) for (int how = 0; how < 3; how++) {
    int n = 0, clicks = 0, still = 0; double most = -99;
    for (int s = 0; s < 3; s++) for (int v = 0; v < 8; v++) {
      const int kind = f ? FX_WOBBLER : FX_EMULSION, latch = v & 1, notes = v & 2 ? 3 : 1; const float x = v & 4 ? 0.8f : 0.3f, y = v & 4 ? 0.2f : 0.6f;
      n++;
      if (comes_on(kind, SOUND[s], how, latch, notes, x, y, 0) > 6) clicks++;
      const double d = comes_on(kind, SOUND[s], how, latch, notes, x, y, 1);
      if (d > 6) still++;
      if (d > most) most = d;
    }
    CHECK(clicks * 2 > n && !still, "%s comes on under a held low note or chord, %s: a click in %d of %d ways as it was made, in %d as the apps have it (its sharpest edge %.1f dB over the effect's own)",
          f ? "Wobbler" : "Emulsion", HOW[how], clicks, n, still, most);
  }
  return fails != 0;
}
