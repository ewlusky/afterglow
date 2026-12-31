/* A track's two sounds (AG_TWO, glue.h GS_TWO): the fingers play the one that is up, and a note, a chord and an arp stay with the
 * one they began in. With none in the second place all is as it was, to the last bit (the goldens say so too). Here: that,
 * that the second place sounds as the first does, that what is held or looped in the first is not touched by a flip or by a
 * change of the second, and that nothing is left sounding after flips on four tracks with chords, arps and notes held.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 *   two_test              run every check (exit 0 when all pass)
 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include "glow_build.h"
#include "glowcore.h"
#include "ag_play.h"

static int fails;
#define OK(c, ...) do { const int ok_ = (c); printf(ok_ ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

static float LB[32], RB[32];
typedef struct { uint32_t h; double e; } heard;
static heard hear(glow *g, int n)
{
  heard r = { 2166136261u, 0 };
  for (int i = 0; i < n; i++) {
    glow_render(g, LB, RB, 32, 0);
    for (int k = 0; k < 32; k++) {
      uint32_t u; memcpy(&u, &LB[k], 4); r.h = (r.h ^ u) * 16777619u;
      memcpy(&u, &RB[k], 4); r.h = (r.h ^ u) * 16777619u;
      r.e += (double)LB[k] * LB[k] + (double)RB[k] * RB[k];
    }
  }
  return r;
}
static glow *open_g(void)
{
  glow_config cfg = { 48000.0f, 0, 32 };
  glow *g = glow_open_views(&cfg, 1);
  if (!g) { printf("FAIL the engine opens\n"); fails++; return 0; }
  glow_set(g, GS_TEMPO, 0, 240.0f); glow_set(g, GS_CLICK, 0, 3.0f); glow_set(g, GS_SPACE, 0, 0.0f); glow_set(g, GS_VOLUME, 0, 0.5f);
  return g;
}
static void sel(glow *g, int t) { glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, t, 0); hear(g, 2); }
static void on(glow *g, int ch, int note) { glow_midi(g, GLOW_PORT_MIDI, 0, 1, 0x90 | ch, note, 100); }
static void off(glow *g, int ch, int note) { glow_midi(g, GLOW_PORT_MIDI, 0, 1, 0x80 | ch, note, 64); }
enum { BASS = 10, PAD = 21, KIT = 28 };                   /* SUB PRESS (one note at a time), WARM PAD, GLOW 808 */

static void empty(void)
{
  heard a[2];
  for (int k = 0; k < 2; k++) {
    glow *g = open_g(); if (!g) return;
    OK(glow_get(g, GS_TWO_SOUND, 0) == -1.0f, "the second place comes empty");
    glow_set(g, GS_TWO, 0, (float)k);
    sel(g, 0); on(g, 1, 60); a[k] = hear(g, 200); glow_close(g);
  }
  OK(a[0].e > 1e-4 && a[0].h == a[1].h, "a flip to an empty place plays the first sound, to the last bit");
}
static void alike(int sound, int note, int arp, const char *name)
{
  heard a[2];
  for (int k = 0; k < 2; k++) {
    glow *g = open_g(); if (!g) return;
    const int w[5] = { k ? GS_TWO_SOUND : GS_SOUND, k ? GS_TWO_MACRO : GS_MACRO, k ? GS_TWO_LEVEL : GS_LEVEL, k ? GS_TWO_PAN : GS_PAN, 0 };
    if (k) { glow_set(g, GS_SOUND, 0, sound == PAD ? BASS : PAD); glow_set(g, GS_TWO, 0, 1.0f); }
    glow_set(g, w[0], 0, (float)sound); glow_set(g, w[1], 1 << 2, 0.8f); glow_set(g, w[2], 0, 0.6f); glow_set(g, w[3], 0, -0.4f);
    if (arp >= 0) { glow_set(g, GS_CH_ON, 0, 1.0f); glow_set(g, GS_ARP_ON, 0, (float)arp); }
    sel(g, 0); hear(g, 800);
    on(g, 1, note); hear(g, 60);
    if (arp <= 0) { on(g, 2, note + 3); hear(g, 60); off(g, 2, note + 3); }   /* (one note at a time: back to the first) */
    if (arp >= 0) { glow_post(g, GLOW_PORT_SCREEN, 0, PE_STYLE, 0, AGQ_MORE); hear(g, 100); glow_post(g, GLOW_PORT_SCREEN, 0, PE_STYLE, 0, AGQ_DOM7); }   /* (the chord changes its colour as it sounds) */
    a[k] = hear(g, arp > 0 ? 1500 : 200); glow_close(g);
  }
  OK(a[0].e > 1e-4 && a[0].h == a[1].h, "%s sounds the same in the second place as in the first (%08x)", name, a[1].h);
}
/* what is held in the first sound: as if nobody had flipped, and as if the second had not been changed */
static void held(int sound)
{
  heard a[2];
  for (int k = 0; k < 2; k++) {
    glow *g = open_g(); if (!g) return;
    glow_set(g, GS_SOUND, 0, (float)sound);
    sel(g, 0); on(g, 1, 48); hear(g, 100);
    if (k) {
      glow_set(g, GS_TWO_SOUND, 0, BASS); glow_set(g, GS_TWO_LEVEL, 0, 0.0f); glow_set(g, GS_TWO, 0, 1.0f); hear(g, 1);
      glow_set(g, GS_TWO_SOUND, 0, PAD); glow_post(g, GLOW_PORT_SCREEN, 0, PE_TRACK_OFF, 4, 0);
    } else hear(g, 1);
    a[k] = hear(g, 200); glow_close(g);
  }
  OK(a[0].e > 1e-4 && a[0].h == a[1].h, "a note held in sound %d goes on through a flip and a change of the second", sound);
}
/* a change of the first sound leaves the second's note, and each change ends its own */
static void changes(void)
{
  glow *g = open_g(); if (!g) return;
  glow_set(g, GS_SOUND, 0, PAD); glow_set(g, GS_TWO_SOUND, 0, PAD); glow_set(g, GS_TWO, 0, 1.0f);
  sel(g, 0); on(g, 1, 60); hear(g, 300);
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_TRACK_OFF, 0, 0); hear(g, 12000);
  const double e = hear(g, 300).e;
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_TRACK_OFF, 4, 0); hear(g, 12000);
  const double q = hear(g, 300).e;
  OK(e > 1e-4 && q < 1e-9, "a change of the first sound leaves the second's note (%.3g), its own change ends it (%.3g)", e, q);
  off(g, 1, 60); glow_close(g);
}
/* notes, chords and arps on all four at once, flipped while they are held, over and over: then every finger leaves */
static void flips(void)
{
  glow *g = open_g(); if (!g) return;
  static const int S[4] = { PAD, BASS, KIT, 0 }, T[4] = { BASS, KIT, PAD, PAD };
  uint32_t r = 1; double most = 0;
  int down[16] = { 0 }, was[16] = { 0 };
  for (int t = 0; t < 4; t++) { glow_set(g, GS_SOUND, t, (float)S[t]); glow_set(g, GS_TWO_SOUND, t, (float)T[t]); }
  for (int i = 0; i < 6000; i++) {
    r = r * 1664525u + 1013904223u;
    const int t = (int)(r >> 28 & 3), ch = 1 + (int)((r >> 20 & 255) % 15);
    switch (r >> 16 & 7) {
    case 0: glow_set(g, GS_TWO, t, (float)(r >> 27 & 1)); break;
    case 1: glow_set(g, GS_CH_ON, t, (float)(r >> 27 & 1)); glow_set(g, GS_CH_STRUM, t, 60.0f); break;
    case 2: glow_set(g, GS_ARP_ON, t, (float)(r >> 27 & 1)); break;
    case 3: glow_post(g, GLOW_PORT_SCREEN, 0, PE_TRACK_OFF, t | (int)(r >> 27 & 1) << 2, 0); break;
    default:
      if (down[ch]) { off(g, ch, was[ch]); down[ch] = 0; }
      else { glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, t, 0); was[ch] = 36 + (int)(r >> 8 & 31); on(g, ch, was[ch]); down[ch] = 1; }
    }
    const double e = hear(g, 3).e; if (e > most) most = e;
  }
  for (int c = 0; c < 16; c++) if (down[c]) off(g, c, was[c]);
  hear(g, 15000);
  const double q = hear(g, 1500).e;
  OK(most > 1e-3 && most < 1e6 && q < 1e-9, "6000 turns on four tracks, flips with notes, chords and arps held: nothing is left (%.3g)", q);
  glow_close(g);
}
/* a written loop is the first sound's, whichever is up */
static void loops(void)
{
  heard a[2];
  static const glow_note N[2] = { { 0, 40, 48, 100, 0, 0 }, { 96, 40, 55, 100, 0, 0 } };
  for (int k = 0; k < 2; k++) {
    glow *g = open_g(); if (!g) return;
    glow_set(g, GS_SOUND, 0, PAD);
    if (k) { glow_set(g, GS_TWO_SOUND, 0, KIT); glow_set(g, GS_TWO, 0, 1.0f); }
    sel(g, 0);
    OK(glow_loop_put(g, 0, 0, 1, N, 2, 0) == 1, "a loop is written"); hear(g, 20);
    glow_post(g, GLOW_PORT_SCREEN, 0, PE_TRANSPORT, 1, 0);
    a[k] = hear(g, 1500); glow_close(g);
  }
  OK(a[0].e > 1e-4 && a[0].h == a[1].h, "the loop plays the first sound while the second is up (%.3g)", a[0].e);
}
int main(void)
{
  empty();
  alike(PAD, 60, -1, "a pad"); alike(BASS, 40, -1, "a bass"); alike(KIT, 38, -1, "a kit");
  alike(PAD, 60, 0, "a chord that changes colour"); alike(PAD, 60, 1, "an arp of one");
  held(PAD); held(BASS);
  changes(); flips(); loops();
  printf(fails ? "two_test: %d FAILED\n" : "two_test: all passed\n", fails);
  return fails != 0;
}
