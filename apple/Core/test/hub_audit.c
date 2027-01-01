/* The module hub under pressure (AG_HUB): what an audit of 29 Dec 2026 found, each case as it was shown to go wrong.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 *   hub_audit             run every check (exit 0 when all pass)
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "glow_build.h"
#include "glowcore.h"
#include "ag_play.h"

#define UBAR_T 98304                    /* ag_loops.h: U_BAR */
#define HUB_FLOATS 28                   /* ipad/core/glue.c SNAP_HUB: the last of the picture */
#define SRC_A 6
#define SRC_B 7

static int fails;
#define OK(c, ...) do { const int ok_ = (c); printf(ok_ ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

static float LB[32], RB[32], S[1024];
static void blocks(glow *g, int n) { for (int i = 0; i < n; i++) glow_render(g, LB, RB, 32, 0); }
static glow *open_g(void) { glow_config cfg = { 48000.0f, 0, 32 }; return glow_open_views(&cfg, 1); }
static void look(glow *g) { blocks(g, 2); glow_snapshot(g, S, 1024); }
static float hub(glow *g, int i) { return S[glow_snap_len(g) - HUB_FLOATS + i]; }                    /* macros first */
static int bars_of(glow *g, int t, int s) { return (int)S[16 + (int)glow_get(g, GS_N_VOICES, 0) * 8 + (int)glow_get(g, GS_N_FX_SLOTS, 0) * 2 + 52 + t * 14 + 2 + s]; }
static void midi(glow *g, int src, int st, int a, int b) { glow_midi_from(g, GLOW_PORT_MIDI, src, 0, 1, st, a, b); }
static void post(glow *g, int ev, int a, int b) { glow_post(g, GLOW_PORT_SCREEN, 0, ev, a, b); }

/* the song as a file has it: its bytes, or -1 when the engine would not take it back */
static int saved(glow *g, uint8_t **out)
{
  int n = 0; uint32_t rev; uint8_t *b = 0;
  glow_song_ask(g);
  for (int i = 0; i < 4000 && !b && n == 0; i++) { blocks(g, 1); b = glow_song_take(g, &n, &rev); }
  if (out) *out = b; else free(b);
  return n;
}

/* 1. a written loop can always be saved: a note that ends where the loop does, and one on its last unit */
static void written_and_saved(void)
{
  static const struct { int bars; uint32_t on, len; const char *what; } C[] = {
    { 1, 100, 98203, "ends one unit before the loop does" }, { 1, 100, 98204, "ends where the loop does" },
    { 1, 100, UINT32_MAX, "is held for ever" }, { 1, UBAR_T - 1, 1, "is on the loop's last unit" },
    { 1, 0, 0, "has no length" }, { 8, 8 * UBAR_T - 6144, 6144, "is the last sixteenth of eight bars" },
    { 16, 100, 10, "is in a first loop of sixteen bars" }, { 64, 63 * UBAR_T, UBAR_T, "is in a first loop of 64 bars" },
  };
  for (size_t i = 0; i < sizeof C / sizeof *C; i++) {
    glow *g = open_g();
    glow_note q = { 0 }; q.on = C[i].on; q.len = C[i].len; q.note = 60; q.vel = 230;
    const int put = glow_loop_put(g, 0, 0, C[i].bars, &q, 1, 0);
    look(g);
    uint8_t *song = 0; const int n = saved(g, &song);
    int back = 0;
    if (n > 0) {
      glow *h = open_g();
      back = glow_song_put(h, song, n) == 1; look(h); back = back && bars_of(h, 0, 0) == C[i].bars;
      glow_close(h);
    }
    free(song);
    OK(put == 1 && n > 0 && back, "a note that %s: written %d, saved in %d bytes, %s", C[i].what, put, n, back ? "and opens again" : "and does not open again");
    glow_close(g);
  }
  glow *g = open_g();
  glow_note q = { 0 }; q.on = 100; q.len = 10; q.note = 60; q.vel = 230;
  const int put = glow_loop_put(g, 0, 0, 9, &q, 1, 0);
  look(g);
  OK(put < 0 && bars_of(g, 0, 0) == 0 && saved(g, 0) > 0, "nine bars are no loop's length: refused (%d), and the song can still be saved", put);
  glow_close(g);
}

/* 2. a rest is never lost: a finger lifts in the middle of more movement than the player's queue holds */
static void burst(void)
{
  glow *g = open_g();
  glow_source_drive(g, SRC_A, AGM_MACRO + 0, -1, -1);
  glow_source_drive(g, SRC_B, AGM_MACRO + 1, -1, -1);
  midi(g, SRC_B, 0x91, 50, 100);
  midi(g, SRC_A, 0x92, 60, 100); midi(g, SRC_A, 0xE2, 127, 127);
  look(g);
  const float before = hub(g, 0);
  for (int i = 0; i < 64; i++) midi(g, SRC_B, 0xE1, 127, 127);
  for (int i = 0; i < 64; i++) glow_post(g, GLOW_PORT_MIDI, 1, PE_MOD_REST, AGM_MACRO + 1, 0);
  midi(g, SRC_A, 0x82, 60, 0);
  blocks(g, 4); look(g);
  OK(fabsf(before - 1) < 2e-3f && fabsf(hub(g, 0)) < 1e-3f, "a finger lifts behind 128 other changes: its knob is at rest again (%g, was %g)", (double)hub(g, 0), (double)before);
  for (int i = 0; i < 300; i++) midi(g, SRC_B, 0xE1, i & 127, i * 127 / 299);
  blocks(g, 8); look(g);
  OK(fabsf(hub(g, 1) - 1) < 0.02f, "300 movements at once: the last is where the knob stays (%g)", (double)hub(g, 1));
  /* every source drives and holds, and the link goes */
  for (int s = 1; s < GLOW_SOURCES; s++) {
    glow_source_drive(g, s, AGM_MACRO + (s & 3), AGM_LEVEL + (s & 3), AGM_PAN + (s & 3));
    midi(g, s, 0x91, 60, 100); midi(g, s, 0xE1, 127, 127); midi(g, s, 0xB1, 74, 127); midi(g, s, 0xD1, 127, 0);
  }
  blocks(g, 8);
  for (int i = 0; i < 100; i++) midi(g, 1 + i % 8, 0xE1, 127, 127);
  glow_post(g, GLOW_PORT_MIDI, 1, PE_LINK_LOST, 0, 0);
  blocks(g, 8); look(g);
  float top = 0; for (int i = 0; i < 27; i++) if (fabsf(hub(g, i)) > top) top = fabsf(hub(g, i));
  OK(top < 1e-3f, "the link goes while every source drives: all at rest (%g)", (double)top);
  glow_close(g);
}

/* 3. a write keeps its place among the edits */
static void in_order(void)
{
  glow_note q = { 0 }; q.on = 100; q.len = 1000; q.note = 60; q.vel = 230;
  glow *g = open_g();
  post(g, PE_CLEAR_ALL, 0, 0); glow_loop_put(g, 0, 0, 1, &q, 1, 0);
  look(g); OK(bars_of(g, 0, 0) == 1, "clear all, then write: the loop is there (%d bars)", bars_of(g, 0, 0));
  post(g, PE_STEP, 0, 0); glow_loop_put(g, 0, 0, 2, &q, 1, 0);
  look(g); OK(bars_of(g, 0, 0) == 2, "undo, then write: the new one is there (%d bars)", bars_of(g, 0, 0));
  post(g, PE_CLEAR_ALL, 0, 0); blocks(g, 2);
  glow_loop_put(g, 0, 0, 1, &q, 1, 0); post(g, PE_CLEAR_ALL, 0, 0);
  look(g); OK(bars_of(g, 0, 0) == 0, "write, then clear all: nothing is there (%d bars)", bars_of(g, 0, 0));
  glow_loop_put(g, 1, 0, 1, &q, 1, 0); blocks(g, 2);
  uint8_t *song = 0; const int n = saved(g, &song);
  post(g, PE_CLEAR_ALL, 0, 0); blocks(g, 2);
  glow_loop_put(g, 0, 0, 1, &q, 1, 0); const int put = glow_song_put(g, song, n);
  blocks(g, 4); look(g);
  OK(put == 1 && bars_of(g, 0, 0) == 0 && bars_of(g, 1, 0) == 1, "write, then open a song: only the song's loop is there (%d, %d bars)", bars_of(g, 0, 0), bars_of(g, 1, 0));
  free(song); glow_close(g);
}

/* 4. panic, and a number that another instrument gets */
static void left_behind(void)
{
  glow *g = open_g();
  glow_source_drive(g, SRC_A, AGM_MACRO + 0, -1, -1);
  midi(g, SRC_A, 0x92, 60, 100); midi(g, SRC_A, 0xE2, 127, 127); look(g);
  post(g, PE_PANIC, 0, 0); look(g);
  const float quiet = hub(g, 0);
  midi(g, SRC_A, 0x93, 61, 100); midi(g, SRC_A, 0xE3, 127, 127); look(g);
  const float bent = hub(g, 0);
  midi(g, SRC_A, 0x83, 61, 0); look(g);
  OK(fabsf(quiet) < 1e-3f && fabsf(bent - 1) < 2e-3f && fabsf(hub(g, 0)) < 1e-3f, "after panic a new finger's lift rests its knob (%g, %g, %g)", (double)quiet, (double)bent, (double)hub(g, 0));
  midi(g, SRC_A, 0x92, 60, 100); look(g);
  post(g, PE_PANIC, 0, 0); look(g);
  midi(g, SRC_A, 0xE2, 127, 127); look(g);
  midi(g, SRC_A, 0x82, 60, 0); look(g);
  OK(fabsf(hub(g, 0)) < 1e-3f, "a finger that stayed down through panic, moved and lifted: at rest (%g)", (double)hub(g, 0));
  glow_source(g, SRC_A, 0); glow_source(g, SRC_A, 1); look(g);
  const int n0 = (int)S[15];
  midi(g, SRC_A, 0x91, 60, 100); midi(g, SRC_A, 0xE1, 127, 127); look(g);
  OK((int)S[15] > n0 && fabsf(hub(g, 0)) < 1e-3f, "an instrument that comes under a number that drove a knob plays its notes (%d more) and moves none (%g)", (int)S[15] - n0, (double)hub(g, 0));
  glow_close(g);
}

/* 5. two fingers on two instruments, one knob: the older one's lift leaves the knob to the other */
static void shared(void)
{
  glow *g = open_g();
  glow_source_drive(g, SRC_A, AGM_MACRO + 0, -1, -1); glow_source_drive(g, SRC_B, AGM_MACRO + 0, -1, -1);
  midi(g, SRC_A, 0x91, 60, 100); midi(g, SRC_A, 0xE1, 0, 0);
  midi(g, SRC_B, 0x91, 60, 100); midi(g, SRC_B, 0xE1, 127, 127); look(g);
  midi(g, SRC_A, 0x81, 60, 0); look(g);
  const float still = hub(g, 0);
  midi(g, SRC_B, 0x81, 60, 0); look(g);
  OK(fabsf(still - 1) < 2e-3f && fabsf(hub(g, 0)) < 1e-3f, "two instruments on one knob: it stays with the one that is held (%g), then rests (%g)", (double)still, (double)hub(g, 0));
  /* three: the one that moved last has it */
  glow_source_drive(g, 5, AGM_MACRO + 0, -1, -1);
  midi(g, 5, 0x91, 60, 100); midi(g, 5, 0xE1, 0, 32); midi(g, SRC_A, 0x91, 60, 100); midi(g, SRC_A, 0xE1, 0, 64);
  midi(g, SRC_B, 0x91, 60, 100); midi(g, SRC_B, 0xE1, 127, 127); look(g);
  midi(g, SRC_A, 0x81, 60, 0); look(g);
  OK(fabsf(hub(g, 0) - 1) < 2e-3f, "of three, the one that moved last keeps the knob (%g)", (double)hub(g, 0));
  glow_close(g);
}

/* 6. what is no destination changes nothing */
static void no_destination(void)
{
  glow *g = open_g();
  post(g, PE_MOD, AGM_MACRO + 0, 65535); look(g);
  const float on = hub(g, 0);
  post(g, PE_MOD, 256 + 1, 65535); post(g, PE_MOD, AGM_N, 65535); post(g, PE_MOD, 255, 0); post(g, PE_MOD, -1, 0); post(g, PE_MOD_REST, 256, 0); look(g);
  OK(fabsf(on - 1) < 2e-3f && fabsf(hub(g, 0) - 1) < 2e-3f && fabsf(hub(g, 1)) < 1e-3f, "destinations 96, 255, 256, 257 and -1 move nothing (%g, %g)", (double)hub(g, 0), (double)hub(g, 1));
  post(g, PE_MOD, AGM_MACRO + 0, 70000); look(g);
  OK(fabsf(hub(g, 0) - 1) < 2e-3f, "a value past the top is the top (%g)", (double)hub(g, 0));
  OK(glow_groove_notes(g, 2, 0, 1) >= -2, "the groove's notes counted with nowhere to put them and room for one");
  glow_close(g);
}

int main(void)
{
  written_and_saved();
  burst();
  in_order();
  left_behind();
  shared();
  no_destination();
  printf(fails ? "hub_audit: %d FAILED\n" : "hub_audit: all passed\n", fails);
  return fails != 0;
}
