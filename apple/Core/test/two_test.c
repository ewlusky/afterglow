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
#include <stdlib.h>
#include <math.h>
#include "glow_build.h"
#include "glowcore.h"
#include "ag_play.h"

#define OLD_SONG 0xc51dfa55u                              /* (as the engine before the second sound wrote it) */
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
/* ---- the loops: a touch in one keeps the sound it was played with */
enum { REST = 1500 };                                     /* a bar and what rings after it (240 a minute, blocks of 32) */
static void set_up(glow *g, int first, int second) { glow_set(g, GS_LOOPS_FULL, 0, 1.0f); glow_set(g, GS_SOUND, 0, (float)first); glow_set(g, GS_TWO_SOUND, 0, (float)second); sel(g, 0); }
static void rec(glow *g) { glow_post(g, GLOW_PORT_SCREEN, 0, PE_REC, 0, 0); }
static void stop(glow *g) { glow_post(g, GLOW_PORT_SCREEN, 0, PE_TRANSPORT, 0, 0); hear(g, 12000); }
static heard play(glow *g) { glow_post(g, GLOW_PORT_SCREEN, 0, PE_TRANSPORT, 1, 0); return hear(g, REST); }
/* a take of a bar: a note in the first sound, a flip in the middle, a note in the second; it is closed and stopped */
static void take(glow *g, int flip_at, int note, int then)
{
  glow_set(g, GS_TWO, 0, 0.0f); rec(g); hear(g, 60);
  if (note) { on(g, 1, note); hear(g, 200); if (flip_at == 1) glow_set(g, GS_TWO, 0, 1.0f); hear(g, 50); off(g, 1, note); }
  glow_set(g, GS_TWO, 0, 1.0f); hear(g, 200);
  if (then) { on(g, 2, then); hear(g, 200); off(g, 2, then); }
  hear(g, 60); rec(g); hear(g, REST); stop(g);
}
static uint8_t *song_of(glow *g, int *n)
{
  uint8_t *p = 0; uint32_t of = 0; *n = 0;
  if (!glow_song_ask(g)) return 0;
  for (int i = 0; i < 400 && !(p = glow_song_take(g, n, &of)) && !*n; i++) hear(g, 1);
  return p;
}
static int twos(const uint8_t *p, int n, int *ons)        /* its touches in the second sound, and all of them */
{
  int m = 0; *ons = 0;
  for (int i = 24 + 16 + 8; p && i + 8 <= n; i += 8) { const int k = p[i + 3]; if (k == 1 || k == 17) { ++*ons; m += k == 17; } }
  return m;
}
/* how loud each sound is in the loop: the other one's level is taken away */
static void parts(glow *g, double *one, double *two)
{
  glow_set(g, GS_TWO_LEVEL, 0, 0.0f); hear(g, 200); *one = play(g).e; stop(g); glow_set(g, GS_TWO_LEVEL, 0, 0.8f);
  glow_set(g, GS_LEVEL, 0, 0.0f); hear(g, 200); *two = play(g).e; stop(g); glow_set(g, GS_LEVEL, 0, 0.8f);
}
static void taken(void)
{
  glow *g = open_g(), *o = open_g(); if (!g || !o) return;
  set_up(g, PAD, BASS); set_up(o, PAD, BASS);
  take(g, 1, 60, 40);
  double a, b, c, d; int n, m, ons, all;   /* (a pad is not as loud each time: its waves run free) */
  glow_set(g, GS_TWO, 0, 0.0f); parts(g, &a, &b); glow_set(g, GS_TWO, 0, 1.0f); parts(g, &c, &d);
  glow_set(g, GS_LEVEL, 0, 0.0f); glow_set(g, GS_TWO_LEVEL, 0, 0.0f); hear(g, 200); const double none = play(g).e; stop(g);
  glow_set(g, GS_LEVEL, 0, 0.8f); glow_set(g, GS_TWO_LEVEL, 0, 0.8f);
  OK(a > 1e-4 && b > 1e-4 && c > 1e-4 && d > 1e-4 && none < 1e-6, "a flip in the middle of a take: each note plays its own sound, whichever is up (%.3g and %.3g)", a, b);
  uint8_t *p = song_of(g, &n); m = twos(p, n, &ons);
  OK(p && ons == 2 && m == 1, "one of the song's two touches is the second sound's (%d of %d)", m, ons);
  OK(p && glow_song_put(o, p, n) == 1, "the song opens in another engine"); hear(o, 200);
  uint8_t *q = song_of(o, &all); OK(p && q && all == n && !memcmp(p, q, (size_t)n), "and is kept the same again");
  parts(o, &c, &d); OK(c > 1e-4 && d > 1e-4, "there too each note plays its own sound (%.3g and %.3g)", c, d);
  int bad = 0;                                            /* (the mark on anything but a touch's beginning is no song of ours) */
  for (int i = 48; p && i + 8 <= n; i += 8) if (p[i + 3] >= 2 && p[i + 3] <= 5) { p[i + 3] |= 16; hear(o, 20); bad += glow_song_put(o, p, n) == 1; p[i + 3] &= 15; }
  OK(!bad, "a mark that makes no sense is refused");
  /* the second sound changes under its loop, and goes: the loop stays whole */
  glow_set(g, GS_LEVEL, 0, 0.0f); glow_set(g, GS_TWO_SOUND, 0, PAD); glow_post(g, GLOW_PORT_SCREEN, 0, PE_TRACK_OFF, 4, 0); hear(g, 200);
  const double e = play(g).e; stop(g); OK(e > 1e-4, "another second sound plays its notes (%.3g)", e);
  free(p); free(q); glow_close(g); glow_close(o);
}
/* a song that never had a second sound is the same bytes as before there was one */
static void old_song(void)
{
  heard a[2]; int len[2]; uint8_t *p[2];
  for (int k = 0; k < 2; k++) {
    glow *g = open_g(); if (!g) return;
    set_up(g, PAD, k ? BASS : -1); take(g, 0, 60, 0); rec(g); hear(g, 100);
    glow_set(g, GS_TWO, 0, 0.0f); on(g, 1, 64); hear(g, 100); off(g, 1, 64); hear(g, 50); rec(g); hear(g, REST); stop(g);
    p[k] = song_of(g, &len[k]); a[k] = play(g); glow_close(g);
  }
  uint32_t h = 2166136261u; for (int i = 0; i < len[0]; i++) h = (h ^ p[0][i]) * 16777619u;
  OK(p[0] && p[1] && len[0] == len[1] && !memcmp(p[0], p[1], (size_t)len[0]) && a[0].h == a[1].h, "loops of the first sound are kept and played as if there were no second");
  OK(h == OLD_SONG, "and the bytes are those from before the second sound (%d of them, %08x)", len[0], h);
  free(p[0]); free(p[1]);
}
/* the key moves: a loop's notes go with it, drums stay, each by the sound it is in */
static void keyed(int first, int second, int n1, int n2, const char *name)
{
  int was[2] = { 0, 0 }, is[2] = { 0, 0 };
  glow *g = open_g(); if (!g) return;
  set_up(g, first, second); glow_set(g, GS_KEY, 0, 0.0f); hear(g, 20); take(g, 0, n1, n2);
  for (int k = 0; k < 2; k++) {
    int n; uint8_t *p = song_of(g, &n);
    for (int i = 48; p && i + 8 <= n; i += 8) if (p[i + 3] == 1 || p[i + 3] == 17) (k ? is : was)[p[i + 3] == 17] = p[i + 4] & 127;
    free(p); glow_set(g, GS_KEY, 0, 2.0f); hear(g, 200);
  }
  glow_close(g);
  OK(was[0] == n1 && was[1] == n2 && is[0] == n1 + (first == KIT ? 0 : 2) && is[1] == n2 + (second == KIT ? 0 : 2), "%s: %d and %d become %d and %d in a key two higher", name, was[0], was[1], is[0], is[1]);
}
/* "Keep that" has them too */
static void kept(void)
{
  glow *g = open_g(); if (!g) return;
  set_up(g, PAD, BASS); glow_post(g, GLOW_PORT_SCREEN, 0, PE_TRANSPORT, 1, 0); hear(g, 100);
  on(g, 1, 60); hear(g, 200); off(g, 1, 60); glow_set(g, GS_TWO, 0, 1.0f); hear(g, 50); on(g, 2, 40); hear(g, 200); off(g, 2, 40); hear(g, 20);
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_KEEP, 0, 0); hear(g, 200);
  int n, ons; uint8_t *p = song_of(g, &n); const int m = twos(p, n, &ons);
  OK(p && ons == 2 && m == 1, "a phrase that is kept has each note in its sound (%d of %d in the second)", m, ons);
  free(p); glow_close(g);
}
int main(void)
{
  empty();
  alike(PAD, 60, -1, "a pad"); alike(BASS, 40, -1, "a bass"); alike(KIT, 38, -1, "a kit");
  alike(PAD, 60, 0, "a chord that changes colour"); alike(PAD, 60, 1, "an arp of one");
  held(PAD); held(BASS);
  changes(); flips(); loops();
  taken(); old_song(); kept();
  keyed(KIT, PAD, 36, 60, "drums and a pad"); keyed(PAD, KIT, 60, 36, "a pad and drums"); keyed(PAD, BASS, 60, 40, "a pad and a bass");
  printf(fails ? "two_test: %d FAILED\n" : "two_test: all passed\n", fails);
  return fails != 0;
}
