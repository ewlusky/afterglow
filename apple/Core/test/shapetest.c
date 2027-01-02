/* The twenty knobs every sound has (AG_SHAPE, GS_SHAPE, ag_engine.h AGK_*), on every built-in sound: in the middle they change
 * nothing; what ag_shape_has says a knob does, it does, and what it says it does not, it does not; nothing gets out of hand with
 * all of them at their ends; a knob that is turned under a held note makes no click; and a track's knobs are that track's alone.
 * That the sound is the page engine's, bit for bit, with none of them turned: the goldens (run.sh).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "glow_build.h"
#include "glowcore.h"
#include "ag_engine.h"

static int fails;
#define OK(c, ...) do { const int ok_ = (c); printf(ok_ ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)
static const char *const KNOB[AGK_N] = { "bright", "resonance", "drive", "sub", "air", "detune", "attack", "decay", "hold", "release",
  "vibrato", "tremolo", "chorus", "echo", "room", "strike", "press", "slide", "glide", "lift" };
enum { N = 48000 * 6 / 5, M = 64 * 300 };
typedef struct { float l[N], r[N]; } snd;

static glow *open_g(int sound)
{
  glow_config cfg = { 48000.0f, 0, 32 };
  glow *g = glow_open_views(&cfg, 1);
  if (!g) { printf("FAIL no engine\n"); exit(1); }
  glow_set(g, GS_CLICK, 0, 3.0f); glow_set(g, GS_HEADROOM, 0, 1.0f); glow_set(g, GS_MIX_DB, 0, 24.0f); glow_set(g, GS_PRESS, 0, 1.0f);
  for (int t = 0; t < 2; t++) { glow_set(g, GS_SOUND, t, (float)sound); glow_source(g, 1 + t, 1); glow_source_track(g, 1 + t, t); }
  return g;
}
static void run(glow *g, int n) { float l[64], r[64]; for (; n > 0; n -= 64) glow_render(g, l, r, 64, 0); }
/* a note that is pressed, slid and bent on its way, struck not quite hard, and let go quickly */
static void say(glow *g, int t, int st, int a, int b) { glow_midi_from(g, GLOW_PORT_MIDI, 1 + t, 0, 1, st | 1, a, b); }
static void play(glow *g, int track, snd *o, int still)
{
  for (int i = 0; i + 64 <= N; i += 64) {
    if (i == 0) { say(g, track, 0xE0, 0, 64); say(g, track, 0xB0, 74, 64); say(g, track, 0xD0, 30, 0); say(g, track, 0x90, 50, 70); }
    const int k = i * 100 / N;
    if (!still && i % 1024 == 0 && k >= 15 && k < 60) { say(g, track, 0xD0, 30 + (k - 15) * 2, 0); say(g, track, 0xB0, 74, 64 + (k - 15)); say(g, track, 0xE0, 0, 64 + (k - 15) / 9); }
    if (i == N * 7 / 10 / 64 * 64) say(g, track, 0x80, 50, 120);
    glow_render(g, o->l + i, o->r + i, 64, 0);
  }
}
static double power(const snd *a, const snd *b)
{
  double e = 1e-20;
  for (int i = 0; i < N; i++) { double x = a->l[i] - (b ? b->l[i] : 0), y = a->r[i] - (b ? b->r[i] : 0); e += x * x + y * y; }
  return e;
}
static double dB(double a, double b) { return 10.0 * log10(a / b); }
static double corner(const snd *a, int n) { double m = 0; for (int i = 2; i < n; i++) { double d = fabs(a->l[i] - 2 * a->l[i - 1] + a->l[i - 2]); if (d > m) m = d; } return m; }
static int whole(const snd *a) { for (int i = 0; i < N; i++) if (!(fabsf(a->l[i]) <= 1) || !(fabsf(a->r[i]) <= 1)) return 0; return 1; }

enum { SLOW = 25 };
#if defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer)
#define STEP 6                         /* (each is ten times slower) */
#endif
#endif
#ifndef STEP
#define STEP 1
#endif

int main(void)
{
  static snd made, now;
  glow *g = open_g(0);
  const int sounds = glow_names_of(g)->g_builtin_count();
  int zero = 1; for (int a = 0; a < 4 * AGK_N; a++) zero &= glow_get(g, GS_SHAPE, a) == 0;
  OK(zero, "every knob comes in the middle");
  glow_set(g, GS_SHAPE, 1 | AGK_ECHO << 2, 7); glow_set(g, GS_SHAPE, 2 | AGK_ROOM << 2, NAN);
  OK(glow_get(g, GS_SHAPE, 1 | AGK_ECHO << 2) == 1 && glow_get(g, GS_SHAPE, 2 | AGK_ROOM << 2) == 0 && glow_get(g, GS_SHAPE, AGK_ECHO << 2) == 0, "and stays between its ends, a track's own");
  glow_close(g);

  int tried = 0, wild = 0, silent = 0, lies = 0;
  for (int s = 0; s < sounds; s += STEP) {
    g = open_g(s); run(g, 9600); play(g, 0, &made, 0); glow_close(g);
    for (int k = 0; k < AGK_N; k++) for (int d = -1; d <= 1; d += 2) {
      g = open_g(s);
      const int does = ((int)glow_get(g, GS_SHAPE_HAS, s | k << 8) & (d < 0 ? 1 : 2)) != 0;
      glow_set(g, GS_SHAPE, k << 2, (float)d); run(g, 9600); play(g, 0, &now, 0); glow_close(g);
      const double way = dB(power(&now, &made), power(&made, 0)), loud = dB(power(&now, 0), power(&made, 0));
      tried++;
      if (!whole(&now)) { wild++; printf("     %d %s %+d is out of its bounds\n", s, KNOB[k], d); }
      if (loud > (k == AGK_DECAY ? 16 : 12) || loud < -40) { silent++; printf("     %d %s %+d: %.0f dB from as it was made\n", s, KNOB[k], d, loud); }
      if (k == AGK_HOLD && s == SLOW) continue;             /* (it is still on its way up when this note ends) */
      if (does ? way < -52 : way > -60) { lies++; printf("     %d %s %+d is said to do %s: %.0f dB\n", s, KNOB[k], d, does ? "something" : "nothing", way); }
    }
  }
  OK(!wild, "%d turns of a knob on %d sounds, and none gets out of hand", tried, sounds);
  OK(!silent, "none takes the sound away, or makes it much louder");
  OK(!lies, "each does what it is said to do");

  wild = 0;
  for (int s = 0; s < sounds; s += STEP) for (int d = -1; d <= 1; d += 2) {
    g = open_g(s); for (int k = 0; k < AGK_N; k++) glow_set(g, GS_SHAPE, k << 2, (float)d);
    run(g, 9600); play(g, 0, &now, 0); glow_close(g);
    if (!whole(&now)) { wild++; printf("     %d with all of them at %+d\n", s, d); }
  }
  OK(!wild, "nor with all of them at either end");

  /* turned under a note that is held: no sharper than the sharper of its two ends */
  int clicks = 0;
  for (int s = 0; s < sounds; s += STEP) for (int k = 0; k < AGK_N * 2 + 1; k++) {
    static double plain;                                   /* (the first time round: as it was made) */
    const int d = k & 1 ? 1 : -1, n = (k - 1) >> 1;
    double c[2] = { 0, 0 };
    for (int w = k ? 0 : 1; w < 2; w++) {                  /* turned all along, and turned halfway */
      g = open_g(s); if (!w) glow_set(g, GS_SHAPE, n << 2, (float)d);
      run(g, 9600); say(g, 0, 0xD0, 60, 0); say(g, 0, 0x90, 50, 100); run(g, 9600);
      for (int i = 0; i + 64 <= M; i += 64) { if (k && w && i == M / 64 / 3 * 64) glow_set(g, GS_SHAPE, n << 2, (float)d); glow_render(g, now.l + i, now.r + i, 64, 0); }
      c[w] = corner(&now, M); glow_close(g);
    }
    if (!k) { plain = c[1]; continue; }
    /* (a pair that is no longer detuned runs in step, and its corners add up) */
    if (c[1] > (n == AGK_DETUNE ? 3.0 : 2.0) * fmax(c[0], plain) + 2e-4) { clicks++; printf("     %d %s %+d clicks: %.5f, %.5f and %.5f\n", s, KNOB[n], d, c[1], plain, c[0]); }
  }
  OK(!clicks, "turned under a held note none of them clicks");

  g = open_g(0); run(g, 9600); play(g, 1, &made, 0); glow_close(g);
  g = open_g(0); for (int k = 0; k < AGK_N; k++) glow_set(g, GS_SHAPE, k << 2, 1); run(g, 9600); play(g, 1, &now, 0); glow_close(g);
  OK(!memcmp(made.l, now.l, sizeof made.l), "the next track's sound is as it was, to the last bit");
  printf(fails ? "shapetest: %d FAILED\n" : "shapetest: all passed\n", fails);
  return fails != 0;
}
