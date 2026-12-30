/* GlowCore's tests – the chord pad (glow_quads.c) and what the engine does for it (app/ag_style.h): chords coloured and
 * shaped while they sound, strummed, ringing on, laid into loops; by itself and from a pretend Lightpad.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 *   quadtest <pad/afterglow-grid.bin>
 *
 * What sounds is read from the engine's picture: the notes of its voices, once what was let go has died away. */
#include "glow_quads.h"
#include "glow_roli.h"
#include "roli_fakes.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define OK(c, ...) do { int ok_ = (c); printf(ok_ ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)
/* ag_play.h's events, the few these tests send */
enum { PE_SELECT = 3, PE_SUSTAIN = 6, PE_REC = 10, PE_UNDO = 11, PE_CLEAR = 12, PE_CLEAR_ALL = 13, PE_PANIC = 17, PE_KEEP = 26 };
#define T 1                                          /* the track that plays */
static float L[512], R[512], snap[2048];
static glow *g; static glow_quads *q; static uint32_t ms;

/* time goes by, 10 ms a step: the pad ticks, the engine renders */
static int alone;                                    /* (nobody but the Lightpad's driver ticks the chord pad) */
static void run_ms(int t) { for (int i = 0; i < t; i += 10) { ms += 10; if (q && !alone) glow_quads_tick(q, ms); glow_render(g, L, R, 480, 0); } }
static void post(int ev, int a, int b) { glow_post(g, GLOW_PORT_SCREEN, 0, ev, a, b); }
static void key(int n, int v) { glow_midi(g, GLOW_PORT_MIDI, 0, 0, v ? 0x90 : 0x80, n, v); }
/* the notes that sound on the track -> how many; where: the voice each is in */
static int sounding(int *note, int *where)
{
  int n = 0;
  while (glow_snapshot(g, snap, 2048)) { }
  for (int v = 0, nv = (int)glow_get(g, GS_N_VOICES, 0); v < nv; v++) {
    const float *p = snap + 16 + v * 8;
    if ((int)p[0] != T || p[5] <= 0.002f) continue;
    int j = n++;
    while (j > 0 && note[j - 1] > (int)p[1]) { note[j] = note[j - 1]; where[j] = where[j - 1]; j--; }
    note[j] = (int)p[1]; where[j] = v;
  }
  return n;
}
static char is_text[200];
static const char *now_is(void)
{
  int n[64], w[64], k = sounding(n, w), at = 0;
  is_text[0] = 0;
  for (int i = 0; i < k; i++) at += snprintf(is_text + at, sizeof is_text - (size_t)at, i ? " %d" : "%d", n[i]);
  return is_text;
}
static int is(const char *want) { return !strcmp(now_is(), want); }
static void begin(void)
{
  glow_config cfg = { 48000.0f, 0, 0 };
  g = glow_open(&cfg); ms = 1000;
  if (!g) { OK(0, "an engine"); exit(1); }
  glow_set(g, GS_KEY, 0, 0); glow_set(g, GS_SCALE, 0, 0);
  glow_set(g, GS_CH_ON, T, 1); glow_set(g, GS_TEMPO, 0, 240.0f); glow_set(g, GS_CLICK, 0, 3.0f);
  post(PE_SELECT, T, 0);
  q = glow_quads_new(g, T, 0);
  run_ms(50);
}
static void done(void) { glow_quads_free(q); q = 0; glow_close(g); g = 0; }
static void quiet(void) { glow_quads_let_go(q); post(PE_PANIC, 0, 0); run_ms(300); }

/* a finger on COLOUR, pushed one of eight ways (1 up, then clockwise) */
static const int WX[9] = { 0, 0, 200, 280, 200, 0, -200, -280, -200 }, WY[9] = { 0, -280, -200, 0, 200, 280, 200, 0, -200 };
static void push(int way) { glow_quads_touch(q, 1, GLOW_QUADS_DOWN, 400, 400, 300, ms); glow_quads_touch(q, 1, GLOW_QUADS_MOVED, 400 + WX[way], 400 + WY[way], 300, ms); }
static void lift(void) { glow_quads_touch(q, 1, GLOW_QUADS_UP, 0, 0, 0, ms); }

static void colours(void)
{
  static const char *NAME[9] = { "", "up: minor", "augmented", "dominant seventh", "7sus4", "sus4", "sus2", "the key's seventh", "diminished" };
  char plain[200], got[9][200];
  begin();
  glow_set(g, GS_CH_CPLX, T, 1);
  key(60, 100); run_ms(2500);
  strcpy(plain, now_is());
  printf("     C is %s\n", plain);
  { int all = 1;
    for (int c = 1; c <= 8; c++) {
      push(c); run_ms(2500); strcpy(got[c], now_is());
      const int as = glow_quads_get(q, GLOW_QUADS_COLOUR);
      lift(); run_ms(2500);
      const int back = is(plain);
      printf("     %-18s %s%s\n", NAME[c], got[c], back ? "" : " (AND NOT BACK)");
      all &= as == c && back && strcmp(got[c], plain) != 0;
    }
    OK(all, "eight ways to push: each changes the chord as it sounds, and let go it is the chord it was"); }
  { int n[64], w[64], m[64], x[64], k = sounding(n, w), stay = 0, same = 0;
    push(1); run_ms(2500);
    int j = sounding(m, x);
    for (int a = 0; a < k; a++) for (int b = 0; b < j; b++) if (n[a] == m[b]) { stay++; same += w[a] == x[b]; }
    OK(stay >= 2 && same == stay, "the notes the two chords share ring on in their voices (%d of %d)", same, stay); }
  key(60, 0); run_ms(2500); OK(is(""), "the key let go under a colour: all of it lets go (%s)", now_is());
  key(60, 100); run_ms(2500); OK(is(got[1]), "a chord struck with the finger there begins coloured (%s)", now_is());
  lift(); run_ms(2500); OK(is(plain), "and is plain when it leaves (%s)", now_is());
  key(60, 0); run_ms(1000);
  /* a colour a chord has already */
  glow_set(g, GS_CH_CPLX, T, 1);
  key(62, 100); run_ms(2500); strcpy(plain, now_is()); push(1); run_ms(2500); strcpy(got[0], now_is()); lift(); run_ms(2500);
  OK(strcmp(plain, got[0]) != 0 && is(plain), "up on D minor: major (%s, then %s)", plain, got[0]);
  key(62, 0); run_ms(1500);
  key(71, 100); run_ms(2500); strcpy(plain, now_is()); push(8); run_ms(2500); strcpy(got[0], now_is()); lift(); run_ms(2500);
  OK(strcmp(plain, got[0]) != 0 && is(plain), "diminished on a chord that is: one note further (%s, then %s)", plain, got[0]);
  quiet();
  /* the joystick's feel */
  glow_quads_touch(q, 1, GLOW_QUADS_DOWN, 400, 400, 300, ms); glow_quads_touch(q, 1, GLOW_QUADS_MOVED, 480, 400, 300, ms); run_ms(50);
  OK(glow_quads_get(q, GLOW_QUADS_COLOUR) == 0, "a finger that only rests has no direction");
  glow_quads_touch(q, 1, GLOW_QUADS_MOVED, 680, 400, 300, ms);
  const int a = glow_quads_get(q, GLOW_QUADS_COLOUR);
  glow_quads_touch(q, 1, GLOW_QUADS_MOVED, 600, 600, 300, ms); run_ms(20);
  const int b = glow_quads_get(q, GLOW_QUADS_COLOUR);
  glow_quads_touch(q, 1, GLOW_QUADS_MOVED, 400, 680, 300, ms); run_ms(60);
  const int c = glow_quads_get(q, GLOW_QUADS_COLOUR);
  OK(a == 3 && b == 3 && c == 5, "round from right to down: what lies between is passed over (%d, %d, %d)", a, b, c);
  lift(); run_ms(20);
  glow_quads_touch(q, 2, GLOW_QUADS_DOWN, 410, 690, 100, ms); run_ms(100);
  OK(glow_quads_get(q, GLOW_QUADS_COLOUR) == 5, "a finger the pad lost for 20 ms is the same finger");
  glow_quads_touch(q, 2, GLOW_QUADS_MOVED, 1900, 1900, 100, ms);
  OK(glow_quads_get(q, GLOW_QUADS_FINGERS) == 1 << GLOW_QUAD_COLOUR && !glow_quads_get(q, GLOW_QUADS_FX_ON), "a finger is its quadrant's wherever it goes");
  glow_quads_touch(q, 2, GLOW_QUADS_UP, 0, 0, 0, ms); run_ms(100);
  OK(glow_quads_get(q, GLOW_QUADS_COLOUR) == 0, "let go: no colour");
  done();
}
static void shapes(void)
{
  char plain[200], a[200];
  begin();
  key(60, 100); run_ms(2500); strcpy(plain, now_is());
  glow_quads_touch(q, 1, GLOW_QUADS_DOWN, 1300, 400, 300, ms); run_ms(2500);
  OK(glow_quads_get(q, GLOW_QUADS_TURN) == 0 && is(plain), "the middle of SHAPE is the chord as it is played");
  char up[200]; glow_quads_touch(q, 1, GLOW_QUADS_MOVED, 1300, 290, 300, ms); run_ms(2500); strcpy(up, now_is());
  glow_quads_touch(q, 1, GLOW_QUADS_MOVED, 1300, 20, 300, ms); run_ms(2500); strcpy(a, now_is());
  OK(glow_quads_get(q, GLOW_QUADS_TURN) == 3 && strcmp(up, plain) && strcmp(a, up), "up: a voice over (%s), at the top three (%s)", up, a);
  glow_quads_touch(q, 1, GLOW_QUADS_UP, 0, 0, 0, ms); run_ms(300);
  OK(is(a) && glow_quads_get(q, GLOW_QUADS_TURN) == 3, "it stays so when the finger leaves");
  glow_quads_touch(q, 1, GLOW_QUADS_DOWN, 1300, 790, 300, ms); run_ms(2500); strcpy(up, now_is());
  OK(glow_quads_get(q, GLOW_QUADS_TURN) == -3 && strcmp(up, plain), "at the bottom three down (%s)", up);
  glow_quads_touch(q, 1, GLOW_QUADS_MOVED, 1600, 400, 300, ms); run_ms(2500); strcpy(a, now_is());
  glow_quads_touch(q, 1, GLOW_QUADS_MOVED, 1950, 400, 300, ms); run_ms(2500); strcpy(up, now_is());
  OK(glow_quads_get(q, GLOW_QUADS_WIDE) == 2 && strcmp(a, plain) && strcmp(up, plain) && strcmp(a, up), "to the right it opens (%s, then %s)", a, up);
  glow_quads_touch(q, 1, GLOW_QUADS_MOVED, 1300, 400, 300, ms); run_ms(2500);
  OK(is(plain), "back in the middle: as it was (%s)", now_is());
  done();
}
static void strings(void)
{
  int n[64], w[64], k;
  begin();
  key(65, 100); run_ms(300); key(65, 0); run_ms(2500);
  glow_quads_touch(q, 1, GLOW_QUADS_DOWN, 20, 1600, 600, ms); run_ms(100); k = sounding(n, w);
  OK(k == 1 && glow_quads_get(q, GLOW_QUADS_PLUCKS) == 1 && n[0] % 12 == 5, "a tap on the first string: the last chord's root (%s)", now_is());
  glow_quads_touch(q, 1, GLOW_QUADS_MOVED, 780, 1600, 600, ms); run_ms(120); k = sounding(n, w);
  { int in = 1; for (int i = 0; i < k; i++) in &= n[i] % 12 == 5 || n[i] % 12 == 9 || n[i] % 12 == 0 || n[i] % 12 == 4;
    OK(k >= 5 && in && glow_quads_get(q, GLOW_QUADS_PLUCKS) == 6 && glow_quads_get(q, GLOW_QUADS_STRING) == 5, "across: all six, F major's notes (%s)", now_is()); }
  glow_quads_touch(q, 1, GLOW_QUADS_UP, 0, 0, 500, ms); run_ms(3000);
  OK(is(""), "the finger lifts: they let go (%s)", now_is());
  done();
}
static void ring(void)
{
  char c[200];
  begin();
  glow_quads_touch(q, 1, GLOW_QUADS_DOWN, 1000, 1000, 300, ms); glow_quads_touch(q, 1, GLOW_QUADS_UP, 0, 0, 0, ms); run_ms(20);
  OK(glow_quads_get(q, GLOW_QUADS_HOLD) == 1, "the middle tapped: HOLD");
  key(60, 100); run_ms(2500); strcpy(c, now_is()); key(60, 0); run_ms(2500);
  OK(c[0] && is(c), "a chord let go rings on (%s)", now_is());
  push(1); run_ms(2500); OK(!is(c) && !is(""), "and is coloured while it does (%s)", now_is());
  lift(); run_ms(2500); OK(is(c), "and back");
  key(65, 100); run_ms(2500);
  { int n[64], w[64], k = sounding(n, w), e = 0; for (int i = 0; i < k; i++) e += n[i] % 12 == 4 || n[i] % 12 == 7; OK(k >= 3 && !e, "until the next one is struck (%s)", now_is()); }
  key(65, 0); run_ms(200);
  glow_quads_touch(q, 1, GLOW_QUADS_DOWN, 1000, 1000, 300, ms); glow_quads_touch(q, 1, GLOW_QUADS_UP, 0, 0, 0, ms); run_ms(3000);
  OK(is("") && !glow_quads_get(q, GLOW_QUADS_HOLD), "tapped again: it lets go (%s)", now_is());
  /* with nothing asked of it, a chord ends with its key */
  key(60, 100); run_ms(500); key(60, 0); run_ms(3000); OK(is(""), "without HOLD a chord ends with its key");
  done();
}
static void effect(void)
{
  begin();
  glow_quads_touch(q, 1, GLOW_QUADS_DOWN, 1600, 1400, 300, ms); run_ms(300);
  while (glow_snapshot(g, snap, 2048)) { }
  const float on = snap[16 + (int)glow_get(g, GS_N_VOICES, 0) * 8];
  OK(glow_quads_get(q, GLOW_QUADS_FX_ON) && on > 0.5f && (int)(glow_get(g, GS_FX_X, 0) * 100.0f + 0.5f) == 50 && (int)(glow_get(g, GS_FX_Y, 0) * 100.0f + 0.5f) == 75, "a finger on EFFECT: it is on (%.2f), across %.2f, up %.2f", (double)on, (double)glow_get(g, GS_FX_X, 0), (double)glow_get(g, GS_FX_Y, 0));
  glow_quads_touch(q, 1, GLOW_QUADS_UP, 0, 0, 0, ms); run_ms(1500);
  while (glow_snapshot(g, snap, 2048)) { }
  OK(!glow_quads_get(q, GLOW_QUADS_FX_ON) && snap[16 + (int)glow_get(g, GS_N_VOICES, 0) * 8] < 0.01f, "let go: it is off");
  glow_quads_touch(q, 1, GLOW_QUADS_DOWN, 1600, 1400, 300, ms); run_ms(50);
  glow_quads_set(q, GLOW_QUADS_SLOT, 1); run_ms(50);
  OK(glow_quads_get(q, GLOW_QUADS_FX_ON) && (int)(glow_get(g, GS_FX_Y, 1) * 100.0f + 0.5f) == 75, "another effect is chosen under the finger: that one is on");
  glow_quads_touch(q, 1, GLOW_QUADS_UP, 0, 0, 0, ms); run_ms(50); OK(!glow_quads_get(q, GLOW_QUADS_FX_ON), "and off with it");
  done();
}
static void lean(void)
{
  char c[200], s[200];
  begin();
  glow_set(g, GS_CH_CPLX, T, 1);
  key(60, 100); run_ms(2000); strcpy(c, now_is());
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0xD0, 85, 0); run_ms(2500); OK(is(c), "pressing into a chord adds nothing until it is asked for");
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0xD0, 0, 0); glow_set(g, GS_CH_LEAN, T, 1);
  OK(glow_get(g, GS_CH_LEAN, T) == 1.0f && glow_get(g, GS_CH_LEAN, 0) == 0.0f, "LEAN is a player's own");
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0xD0, 85, 0); run_ms(2500); strcpy(s, now_is());
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0xD0, 120, 0); run_ms(2500);
  OK(strlen(s) > strlen(c) && strlen(now_is()) > strlen(s), "with it: the seventh (%s), harder the ninth (%s)", s, now_is());
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0xD0, 0, 0); run_ms(2500); OK(is(c), "eased off: the chord it was (%s)", now_is());
  done();
}
/* a take of two bars: C struck, coloured a while in, let go. What goes round is looked at by chord changes. */
static int seen_key;                                 /* semitones from C */
static int seen_colour(int *plain, int bars)         /* listens: how often the coloured note (E flat) and the plain one (E) sound */
{
  int eb = 0; *plain = 0;
  for (int i = 0; i < bars * 100; i++) {
    int n[64], w[64], k; run_ms(10); k = sounding(n, w);
    int a = 0, b = 0;
    for (int j = 0; j < k; j++) { const int pc = (n[j] - seen_key) % 12; a |= pc == 3; b |= pc == 4; }
    eb += a; *plain += b;
  }
  return eb;
}
static uint8_t *copy_song(int *n)
{
  uint8_t *p = 0; uint32_t of; *n = 0;
  if (!glow_song_ask(g)) return 0;
  for (int i = 0; i < 400 && !(p = glow_song_take(g, n, &of)) && !*n; i++) glow_render(g, L, R, 32, 0);
  return p;
}
static void loops(void)
{
  int e, eb, n;
  begin();
  glow_set(g, GS_CH_CPLX, T, 1); glow_set(g, GS_SOUND, T, 0);
  post(PE_REC, T, 0); run_ms(1050);
  key(60, 100); run_ms(400); push(1); run_ms(500); lift(); run_ms(400); key(60, 0); run_ms(350);
  run_ms(200); post(PE_REC, T, 0); run_ms(4000);
  eb = seen_colour(&e, 8);
  OK(eb > 60 && e > 60, "a loop has the colours it was played with (E flat in %d of 800 looks, E in %d)", eb, e);
  uint8_t *song = copy_song(&n);
  OK(song && glow_song_loops(song, n) == 1, "and is in the song's copy (%d bytes)", n);
  push(5); { int f = 0; for (int i = 0; i < 400; i++) { int m[64], w[64], k; run_ms(10); k = sounding(m, w); for (int j = 0; j < k; j++) f += m[j] % 12 == 5; }
    OK(!f, "a colour pushed now is the hands', not the loop's"); }
  lift(); run_ms(100);
  if (song) {
    done(); begin(); glow_set(g, GS_CH_CPLX, T, 1); glow_set(g, GS_SOUND, T, 0);
    OK(glow_song_put(g, song, n) > 0, "the copy goes into another engine"); run_ms(200); post(14, 1, 0); run_ms(4000);
    eb = seen_colour(&e, 8); OK(eb > 60 && e > 60, "where it has them too (%d, %d)", eb, e);
    /* damage: refused, or something else plays; nothing breaks */
    uint32_t r = 77; int took = 0;
    for (int i = 0; i < 300; i++) {
      uint8_t *d = (uint8_t *)malloc((size_t)n); memcpy(d, song, (size_t)n);
      for (int k = 0; k < 1 + i % 3; k++) { r = r * 1664525u + 1013904223u; d[24 + (r >> 8) % (uint32_t)(n - 24)] ^= (uint8_t)(1u << (r >> 28 & 7)); }
      took += glow_song_put(g, d, n) > 0; run_ms(60); free(d);
    }
    OK(1, "damaged 300 ways: %d taken with other values, nothing breaks", took);
    free(song);
  }
  post(PE_CLEAR_ALL, 0, 0); run_ms(500); quiet();
  /* "Keep that", in an engine that nothing was damaged in, its loops as the apps have them */
  done(); begin(); glow_set(g, GS_CH_CPLX, T, 1); glow_set(g, GS_SOUND, T, 0); glow_set(g, GS_LOOPS_FULL, 0, 1);
  key(60, 100); run_ms(400); push(1); run_ms(500); lift(); run_ms(400); key(60, 0); run_ms(700);
  post(PE_KEEP, T, 2); run_ms(4000);
  eb = seen_colour(&e, 8); OK(eb > 60 && e > 60, "\"Keep that\" keeps them (%d, %d)", eb, e);
  /* the key moves: the notes go with it, a colour is a colour */
  glow_set(g, GS_KEY, 0, 2); run_ms(4000); seen_key = 2;
  eb = seen_colour(&e, 8); OK(eb > 60 && e > 60, "in another key too (%d, %d)", eb, e);
  post(PE_SELECT, 0, 0); key(67, 100); run_ms(300); key(67, 0); run_ms(1700); post(PE_KEEP, 0, 1); run_ms(1000);   /* (a loop that stays, or there is no key to move from) */
  post(PE_SELECT, T, 0); post(PE_CLEAR, T, 0); run_ms(4000);
  key(62, 100); run_ms(400); push(1); run_ms(500); lift(); run_ms(400); key(62, 0); run_ms(300);
  glow_set(g, GS_KEY, 0, 4); run_ms(400); post(PE_KEEP, T, 2); run_ms(4000); seen_key = 4;
  eb = seen_colour(&e, 8); OK(eb > 60 && e > 60, "and kept after the key moved (%d, %d)", eb, e);
  seen_key = 0;
  done();
  /* a press that creeps over the line where it adds a note, by less than a loop keeps of a press */
  begin();
  glow_set(g, GS_CH_CPLX, T, 1); glow_set(g, GS_CH_LEAN, T, 1); glow_set(g, GS_SOUND, T, 0);
  post(PE_REC, T, 0); run_ms(1050);
  key(60, 100); run_ms(300);
  for (int i = 61; i <= 74; i++) { glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0xD0, i, 0); run_ms(60); }
  char live[200]; strcpy(live, now_is());
  run_ms(300); key(60, 0); run_ms(500); post(PE_REC, T, 0); run_ms(4000);
  { int seen = 0; for (int i = 0; i < 400; i++) { run_ms(10); seen += is(live); }
    OK(seen > 10, "a note that a slow press added is in the loop (%s, %d of 400 looks)", live, seen); }
  done();
}
static void arp(void)
{
  begin();
  glow_set(g, GS_CH_CPLX, T, 1); glow_set(g, GS_ARP_ON, T, 1);
  key(60, 100); run_ms(1000);
  int e, eb = seen_colour(&e, 3);
  OK(!eb && e, "the arp plays the chord (%d looks with E)", e);
  push(1); run_ms(1500); eb = seen_colour(&e, 3);
  OK(eb && !e, "and goes on with the coloured one (%d with E flat, %d with E)", eb, e);
  lift(); run_ms(1500); eb = seen_colour(&e, 3); OK(!eb && e, "and back");
  key(60, 0); run_ms(3000); OK(is(""), "the key let go: it stops (%s)", now_is());
  done();
  /* a loop's chord that was struck in a colour, and the arp is switched on under it */
  begin();
  glow_set(g, GS_CH_CPLX, T, 1); glow_set(g, GS_SOUND, T, 0);
  post(PE_REC, T, 0); run_ms(1000); push(1); run_ms(50); key(60, 100); run_ms(1700); key(60, 0); lift(); run_ms(200); post(PE_REC, T, 0);
  run_ms(4000);
  { int plain = 0, seen = 0;                         /* (at eight places in its round) */
    for (int k = 0; k < 8; k++) {
      glow_set(g, GS_ARP_ON, T, 1); run_ms(30);
      for (int i = 0; i < 20; i++) { int m[64], w[64]; run_ms(10); const int c = sounding(m, w); for (int j = 0; j < c; j++) { plain += m[j] % 12 == 4; seen += m[j] % 12 == 3; } }
      glow_set(g, GS_ARP_ON, T, 0); run_ms(300);
    }
    OK(seen && !plain, "the arp switched on under a loop's coloured chord plays that one (%d looks with E flat, %d with E)", seen, plain); }
  done();
  /* a chord sent note by note while the player's own chords rest (a chord made by hand), and the arp comes and goes */
  begin();
  { static const int by_hand[4] = { 54, 58, 61, 63 }; int other = 0, own = 0;
    glow_set(g, GS_CH_CPLX, T, 1); glow_set(g, GS_SCALE, 0, 1);
    glow_set(g, GS_CH_ON, T, 0);
    for (int i = 0; i < 4; i++) glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x91 + i, by_hand[i], 100);
    glow_set(g, GS_CH_ON, T, 1); run_ms(500);
    OK(is("54 58 61 63"), "a chord made by hand (%s)", now_is());
    glow_set(g, GS_ARP_ON, T, 1); run_ms(1000);
    for (int k = 0; k < 200; k++) {
      int m[64], w[64]; run_ms(10); const int c = sounding(m, w);
      for (int j = 0; j < c; j++) { const int n = m[j] % 12; if (n == 6 || n == 10 || n == 1 || n == 3) own++; else other++; }
    }
    OK(own && !other, "the arp switched on plays its notes and no others (%d looks, %d with another)", own, other);
    glow_set(g, GS_ARP_ON, T, 0); run_ms(3000);
    OK(is("54 58 61 63"), "switched off: the same chord (%s)", now_is());
    for (int i = 0; i < 4; i++) glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x81 + i, by_hand[i], 0);
    run_ms(3000); OK(is(""), "let go: nothing stays (%s)", now_is()); }
  done();
}
/* anything at all, for a while: nothing breaks, and nothing hangs when everything is let go */
static void mess(void)
{
  uint32_t r = 5; int down[128] = { 0 }, worst = 0;
  begin();
  for (int i = 0; i < 6000; i++) {
    r = r * 1664525u + 1013904223u; const int a = (int)(r >> 16) & 7, k = 48 + (int)(r >> 8 & 31), f = (int)(r >> 24) % 6;
    const int x = (int)((r >> 3) % 2001u), y = (int)((r >> 11) % 2001u);
    if (a < 2) { down[k] = !down[k]; key(k, down[k] ? 90 : 0); }
    else if (a < 6) glow_quads_touch(q, f, a == 2 ? GLOW_QUADS_DOWN : a == 5 ? GLOW_QUADS_UP : GLOW_QUADS_MOVED, x, y, (int)(r % 1000u), ms);
    else if (i % 50 == 0) post(PE_REC, T, 0);
    else if (i % 97 == 0) glow_set(g, GS_ARP_ON, T, (float)(r >> 30 & 1));
    else if (i % 89 == 0) glow_set(g, GS_CH_LEAN, T, (float)(r >> 30 & 1));
    else if (i % 83 == 0) glow_set(g, GS_CH_STRUM, T, (float)(r >> 30) * 30.0f);
    else if (i % 101 == 0) post(PE_UNDO, T, 0);
    run_ms(10);
    int n[64], w[64], c = sounding(n, w); if (c > worst) worst = c;
  }
  glow_set(g, GS_ARP_ON, T, 0); post(PE_CLEAR_ALL, 0, 0); glow_quads_let_go(q); glow_quads_set(q, GLOW_QUADS_HOLD, 0);
  for (int k = 0; k < 128; k++) if (down[k]) key(k, 0);
  run_ms(6000);
  OK(is(""), "a minute of anything (up to %d voices): with every hand off, nothing hangs (%s)", worst, now_is());
  done();
}

/* ---- on a Lightpad ------------------------------------------------------------------------------------------------ */
static void lightpad(const uint8_t *program, int program_n)
{
  static fpad p; uint8_t m[400]; int n, sides = 0, holds = 0;
  begin(); alone = 1;
  glow_pad *lp = glow_pad_new(g);
  fp_init(&p, program, program_n);
#define RUN(t) for (int t_ = 0; t_ < (t); t_ += 10) { run_ms(10); fp_at(&p, ms); \
    for (int i = 0; i < p.out.n; i++) glow_pad_rx(lp, p.out.m[i], p.out.len[i], ms); \
    p.out.n = 0; \
    for (int k = 0; k < 8 && (n = glow_pad_next(lp, ms, m, 256)) > 0; k++) fp_receive(&p, m, n, ms); \
    const int f_ = glow_pad_tick(lp, ms, 4); sides += f_ & GLOW_PAD_SIDE ? 1 : 0; holds += f_ & GLOW_PAD_HELD ? 1 : 0; }
  glow_pad_attach(lp, ms); RUN(8000);
  OK(glow_pad_state(lp) == GLOW_PAD_ON && fp_mode(&p) == 0, "a Lightpad with its grid");
  uint32_t grid[25]; for (int i = 0; i < 25; i++) grid[i] = fp_word(&p, i);
  fp_press(&p, 1); RUN(800); fp_press(&p, 0); RUN(100);
  OK(!holds && sides == 1, "with no chord pad offered, its side button held is a tap, as ever");
  sides = 0; glow_pad_quads(lp, q); RUN(200);
  fp_press(&p, 1); RUN(200); fp_press(&p, 0); RUN(100);
  OK(sides == 1 && !holds, "with one, a tap is still a tap");
  fp_press(&p, 1); RUN(700);
  OK(holds == 1 && sides == 1, "held half a second it is told as held, once");
  fp_press(&p, 0); RUN(300); OK(sides == 1 && holds == 1 && !glow_pad_turned(lp) && fp_mode(&p) == 0, "and the end of that is no tap; what it means is the app's");
  glow_pad_turn(lp, 1); RUN(300); OK(glow_pad_turned(lp) && fp_mode(&p) == 1, "turned over: the pad draws our lights and tells its fingers");
  uint32_t want[25]; int same = 1; glow_quads_lights(q, ms, want);
  for (int i = 0; i < 25; i++) same &= fp_word(&p, i) == (0x80000000u | want[i]);
  OK(same, "its lights are the chord pad's");
  key(60, 100); run_ms(2000); char c[200]; strcpy(c, now_is());
  fp_touch(&p, 1, 0, 400, 400, 400); RUN(20); fp_touch(&p, 2, 0, 400, 100, 400); RUN(2500);
  OK(glow_quads_get(q, GLOW_QUADS_COLOUR) == 1 && !is(c), "its finger pushed up: the chord turns minor (%s)", now_is());
  OK((fp_word(&p, 0) & 0xFFFFFFu) == 0xFFFFFFu && (fp_word(&p, 5) & 0xFFFFFFu) != 0xFFFFFFu, "and the two upper lights are white");
  fp_touch(&p, 3, 0, 400, 100, 0); RUN(2500); OK(is(c), "lifted: it is back (%s)", now_is());
  fp_touch(&p, 1, 0, 400, 100, 400); RUN(50); glow_pad_turn(lp, 0); RUN(200);
  OK(!glow_pad_turned(lp) && fp_mode(&p) == 0 && glow_quads_get(q, GLOW_QUADS_FINGERS) == 0, "turned back with a finger down: its grid, and the finger is let go");
  same = 1; for (int i = 0; i < 25; i++) same &= fp_word(&p, i) == grid[i];
  OK(same, "the grid's lights are back");
  glow_pad_turn(lp, 1); RUN(300); fp_touch(&p, 1, 0, 400, 100, 400); RUN(50);
  const int held = glow_quads_get(q, GLOW_QUADS_FINGERS);
  glow_pad_detach(lp, ms); run_ms(200);
  OK(held && !glow_quads_get(q, GLOW_QUADS_FINGERS), "it is unplugged with a finger down: the finger is let go");
  fp_init(&p, program, program_n); glow_pad_attach(lp, ms); RUN(8000);
  OK(glow_pad_turned(lp) && fp_mode(&p) == 1, "plugged in again: it is the chord pad still");
  OK(!p.bad[0], "nothing the pad could not read (%s)", p.bad[0] ? p.bad : "none");
  sides = holds = 0; fp_press(&p, 1); RUN(700); glow_pad_detach(lp, ms); run_ms(100);
  fp_init(&p, program, program_n); glow_pad_attach(lp, ms); RUN(8000);
  fp_press(&p, 1); RUN(100); fp_press(&p, 0); RUN(100);
  OK(holds == 1 && sides == 1, "unplugged with the side button held: the next tap is a tap (%d, %d)", holds, sides);
  glow_pad_free(lp); key(60, 0); alone = 0;
  done();
}

int main(int argc, char **argv)
{
  static uint8_t prog[8192]; FILE *f = argc > 1 ? fopen(argv[1], "rb") : 0;
  if (!f) { fprintf(stderr, "quadtest <pad/afterglow-grid.bin>\n"); return 2; }
  const int n = (int)fread(prog, 1, sizeof prog, f); fclose(f);
  colours(); shapes(); strings(); ring(); effect(); lean(); loops(); arp(); mess();
  lightpad(prog, n);
  printf(fails ? "%d FAILED\n" : "all passed\n", fails);
  return fails != 0;
}
