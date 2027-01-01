/* mixtest - four players at once: each heard as loud as its own fader has it, whatever the others do (ag_engine.c mix_gain; GS_MIX_DB).
   SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

   Keys, a pad, a bass and a kit play two bars at the levels the iPhone's app starts with. A mix is the sum of its parts as long as
   nothing at the output turns it down. So the two bars are played whole, without one player, and with that one alone (muted players
   play on unheard, so every note is the same), and what the whole has more than the two together is what the output did to it. With
   the setting at 0 the test asks that the fault is there, so it cannot go blind; at the apps' number, that it is gone. */
#include "glowcore.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

enum { Q = 32, LEAD = 9600, BEAT = 28800, FRAMES = BEAT * 8 };   /* (100 beats a minute) */
static float all[FRAMES], rest[FRAMES], one[FRAMES];
static int fails;
#define CHECK(ok, ...) do { if (ok) printf("ok   "); else { printf("FAIL "); fails++; } printf(__VA_ARGS__); printf("\n"); } while (0)
static const char *const WHO[4] = { "the keys", "the pads", "the bass notes", "the drums" };

static glow *g;
static void key(int track, int finger, int note, int vel)        /* vel 0: it lets go */
{
  const int src = 1 + track, ch = 1 + finger;
  if (vel) glow_midi_from(g, GLOW_PORT_MIDI, src, 0, 1, 0xD0 | ch, 45, 0);
  glow_midi_from(g, GLOW_PORT_MIDI, src, 0, 1, (vel ? 0x90 : 0x80) | ch, note, vel ? vel : 64);
}
static void step(int s)                                          /* a sixteenth of the two bars, 0 .. 31 */
{
  static const int CHORD[2][4] = { { 57, 60, 64, 67 }, { 53, 57, 60, 64 } };
  const int bar = s / 16, at = s % 16, *c = CHORD[bar];
  for (int i = 0; i < 4; i++) {
    if (at == 0 || at == 6 || at == 10) key(0, i, c[i], 96);
    if (at == 4 || at == 8 || at == 15) key(0, i, c[i], 0);
    if (at == 0) key(1, i, c[i], 85);
    if (at == 15) key(1, i, c[i], 0);
  }
  key(2, 0, c[0] - 12, s % 2 ? 0 : 100);
  if (at == 0 || at == 7 || at == 10) key(3, 0, 36, 110);
  if (at == 4 || at == 12) key(3, 1, 38, 110);
  key(3, 2 + s % 4, 42, 80);
  key(3, 2 + (s + 2) % 4, 42, 0);
}
static void play(float *to, int heard, float db)                 /* heard: a bit a player */
{
  static const int SOUND[4] = { 0, 21, 10, 28 };
  static const float LEVEL[4] = { 0.64f, 0.68f, 0.8f, 0.8f };
  glow_config cfg = { 48000.0f, Q, 0 };
  float l[Q], r[Q];
  g = glow_open(&cfg);
  if (!g) { printf("FAIL no engine\n"); exit(1); }
  glow_set(g, GS_VOICE_SPARE, 0, 4); glow_set(g, GS_PRESS, 0, GLOW_APPS_PRESS); glow_set(g, GS_HEADROOM, 0, 1); glow_set(g, GS_FX_LINE, 0, 1);
  glow_set(g, GS_MIX_DB, 0, db); glow_set(g, GS_TEMPO, 0, 100);
  for (int t = 0; t < 4; t++) {
    glow_set(g, GS_SOUND, t, (float)SOUND[t]); glow_set(g, GS_LEVEL, t, LEVEL[t]); glow_set(g, GS_MUTE, t, heard >> t & 1 ? 0 : 1);
    glow_source(g, 1 + t, 1); glow_source_track(g, 1 + t, t);
  }
  for (int i = 0; i < LEAD; i += Q) glow_render(g, l, r, Q, 0);
  for (int i = 0; i < FRAMES; i += Q) {
    if (i % (BEAT / 4) == 0) step(i / (BEAT / 4));
    glow_render(g, l, r, Q, 0);
    for (int k = 0; k < Q; k++) to[i + k] = l[k];
  }
  glow_close(g);
}
static double power(const float *x) { double p = 0; for (int i = 0; i < FRAMES; i++) p += (double)x[i] * x[i]; return p / FRAMES; }
/* how far the whole is from its two parts, against the part that came and went, in dB */
static double apart(int who, float db)
{
  double d = 0;
  play(rest, 15 & ~(1 << who), db); play(one, 1 << who, db);
  for (int i = 0; i < FRAMES; i++) { double e = (double)all[i] - rest[i] - one[i]; d += e * e; }
  return 10 * log10(d / FRAMES / power(one));
}
int main(void)
{
  play(all, 15, 0);
  double full = 10 * log10(power(all)), worst = 99;
  for (int t = 0; t < 4; t++) { double a = apart(t, 0); if (a < worst) worst = a; }
  CHECK(worst > -10, "with no room every player changes what the others sound like: what the output does to them is %.1f dB against the player itself, at least", worst);
  play(all, 15, GLOW_APPS_MIX_DB);
  double room = 10 * log10(power(all));
  for (int t = 0; t < 4; t++) { double a = apart(t, GLOW_APPS_MIX_DB); CHECK(a < -15, "with %g dB of room the others stay as they are when %s stop: %.1f dB", (double)GLOW_APPS_MIX_DB, WHO[t], a); }
  CHECK(full - room < 3, "and the four together lose little of their loudness: %.1f dB", full - room);
  { glow_config cfg = { 48000.0f, Q, 0 }; g = glow_open(&cfg); glow_set(g, GS_MIX_DB, 0, 99); double v = glow_get(g, GS_MIX_DB, 0); glow_set(g, GS_MIX_DB, 0, 8);
    CHECK(v == 0 && glow_get(g, GS_MIX_DB, 0) == 8, "a number that is none is taken as no room (%g)", v); glow_close(g); }
  printf(fails ? "mixtest: %d FAILED\n" : "mixtest: all passed\n", fails);
  return fails != 0;
}
