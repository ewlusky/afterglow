/* The module hub's live modulation and hardware control (AG_HUB, ADR-001 Slice 2, D3/D7): PE_MOD / PE_MOD_REST set
 * the ag_mod offsets seen in the picture and heard in the sound; glow_source_drive turns a MIDI source's bend, CC 74
 * and pressure into offsets, its notes not playing, its last finger up resting them; a second thread's port gives the
 * same sound as the screen's.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 *   hub_control           run every check (exit 0 when all pass)
 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <pthread.h>
#include "glow_build.h"
#include "glowcore.h"
#include "ag_play.h"                    /* PE_*, AGM_* (app/glow_hub.gen.h) */

static int fails;
#define OK(c, ...) do { const int ok_ = (c); printf(ok_ ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

#define HUB_FLOATS 28                   /* 12 macros, 4 levels, 4 pans, 7 FX Z, 1 counter */
enum { H_MACRO = 0, H_LEVEL = 12, H_PAN = 16, H_FXZ = 20, H_COUNT = 27 };

static float LB[32], RB[32];
static void blocks(glow *g, int n) { for (int i = 0; i < n; i++) glow_render(g, LB, RB, 32, 0); }

static glow *open_g(void)
{
  glow_config cfg = { 48000.0f, 0, 32 };
  glow *g = glow_open_views(&cfg, 1);
  if (!g) return 0;
  glow_set(g, GS_TEMPO, 0, 240.0f);
  glow_set(g, GS_CLICK, 0, 3.0f);
  glow_set(g, GS_VOLUME, 0, 0.5f);
  return g;
}

static int snap_now(glow *g, float *s)
{
  if (glow_snapshot(g, s, 1024)) return 1;
  blocks(g, 1);
  return glow_snapshot(g, s, 1024);
}

static int near0(float v) { return fabsf(v) < 1.5e-4f; }
static int near1(float v, float want) { return fabsf(v - want) < 2e-3f; }

/* 1. PE_MOD / PE_MOD_REST reach the 28-float hub block at the picture's end; PE_PANIC rests all */
static void mod_offsets(void)
{
  glow *g = open_g();
  if (!g) { OK(0, "engine opens"); return; }
  const int sl = glow_snap_len(g), HB = sl - HUB_FLOATS;
  static float s[1024];
  OK(sl == 16 + (int)glow_get(g, GS_N_VOICES, 0) * 8 + (int)glow_get(g, GS_N_FX_SLOTS, 0) * 2 + 52 + 4 * 14 + 9 + 4 + AGL_SNAP + HUB_FLOATS,
     "the picture is %d floats; the hub's %d are last", sl, HUB_FLOATS);

  glow_post(g, GLOW_PORT_SCREEN, 0, PE_MOD, AGM_LEVEL + 0, 49151);
  blocks(g, 1); snap_now(g, s);
  OK(near1(s[HB + H_LEVEL], 0.5f), "PE_MOD AGM_LEVEL track 0 at 49151: offset %g (0.5)", (double)s[HB + H_LEVEL]);
  int c0 = (int)s[HB + H_COUNT];

  /* macro 1 of track 2 (AGM_MACRO + track | macro << 2) */
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_MOD, AGM_MACRO + (2 | (1 << 2)), 65535);
  blocks(g, 1); snap_now(g, s);
  OK(near1(s[HB + H_MACRO + 6], 1.0f) && near0(s[HB + H_MACRO + 0]) && (int)s[HB + H_COUNT] == c0 + 1,
     "PE_MOD AGM_MACRO track 2 macro 1 at 65535: offset %g (1), its neighbours 0, the counter +1", (double)s[HB + H_MACRO + 6]);
  c0 = (int)s[HB + H_COUNT];

  glow_post(g, GLOW_PORT_SCREEN, 0, PE_MOD, AGM_PAN + 3, 0);
  blocks(g, 1); snap_now(g, s);
  OK(near1(s[HB + H_PAN + 3], -1.0f), "PE_MOD AGM_PAN track 3 at 0: offset %g (-1, clamped)", (double)s[HB + H_PAN + 3]);

  glow_post(g, GLOW_PORT_SCREEN, 0, PE_MOD, AGM_FX_Z + 2, 65535);
  blocks(g, 1); snap_now(g, s);
  OK(near1(s[HB + H_FXZ + 2], 1.0f) && near0(s[HB + H_FXZ + 0]), "PE_MOD AGM_FX_Z slot 2 at 65535: offset %g (1), slot 0 at rest", (double)s[HB + H_FXZ + 2]);

  /* a destination with no picture field (a groove fader): taken, counted */
  c0 = (int)s[HB + H_COUNT];
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_MOD, AGM_GV_DENS + 1, 40000);
  blocks(g, 1); snap_now(g, s);
  OK((int)s[HB + H_COUNT] == c0 + 1, "PE_MOD AGM_GV_DENS group 1 is taken (the counter moves: %d -> %d)", c0, (int)s[HB + H_COUNT]);
  c0 = (int)s[HB + H_COUNT];
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_MOD, 200, 65535);
  blocks(g, 1); snap_now(g, s);
  OK((int)s[HB + H_COUNT] == c0, "PE_MOD to a number past AGM_N is ignored");

  glow_post(g, GLOW_PORT_SCREEN, 0, PE_MOD_REST, AGM_LEVEL + 0, 0);
  blocks(g, 1); snap_now(g, s);
  OK(near0(s[HB + H_LEVEL]) && near1(s[HB + H_MACRO + 6], 1.0f) && near1(s[HB + H_PAN + 3], -1.0f),
     "PE_MOD_REST one destination rests it only: level 0, macro still 1, pan still -1");

  glow_post(g, GLOW_PORT_SCREEN, 0, PE_MOD_REST, 255, 0);
  blocks(g, 1); snap_now(g, s);
  int all0 = 1;
  for (int i = 0; i < H_COUNT; i++) if (!near0(s[HB + i])) all0 = 0;
  OK(all0, "PE_MOD_REST 255 rests every destination");

  glow_post(g, GLOW_PORT_SCREEN, 0, PE_MOD, AGM_LEVEL + 0, 65535);
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_MOD, AGM_MACRO + 0, 65535);
  blocks(g, 1); snap_now(g, s);
  int set2 = near1(s[HB + H_LEVEL], 1.0f) && near1(s[HB + H_MACRO], 1.0f);
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_PANIC, 0, 0);
  blocks(g, 1); snap_now(g, s);
  all0 = 1;
  for (int i = 0; i < H_COUNT; i++) if (!near0(s[HB + i])) all0 = 0;
  OK(set2 && all0, "PE_PANIC rests every destination");
  glow_close(g);
}

/* render a held note on track 0 and sum its squares on each side */
static void strike_measure(glow *g, double *sl, double *sr)
{
  glow_midi(g, GLOW_PORT_MIDI, 0, 1, 0x91, 60, 100);
  double l = 0, r = 0;
  for (int i = 0; i < 100; i++) {
    glow_render(g, LB, RB, 32, 0);
    for (int j = 0; j < 32; j++) { l += (double)LB[j] * LB[j]; r += (double)RB[j] * RB[j]; }
  }
  glow_midi(g, GLOW_PORT_MIDI, 0, 1, 0x81, 60, 0);
  *sl = l; *sr = r;
}

/* 2. the offsets reach the sound: level 0.25 to 1.0 is 16 times the amplitude, pan to the right its side */
static void mod_sound(void)
{
  glow *g = open_g();
  if (!g) { OK(0, "engine opens for the sound check"); return; }
  glow_set(g, GS_LEVEL, 0, 0.25f);
  glow_set(g, GS_PAN, 0, 0.0f);
  double l0, r0, l1, r1;
  blocks(g, 200);                                 /* (the block glide settles while nothing plays) */
  strike_measure(g, &l0, &r0);
  OK(l0 > 1e-4 && r0 > 1e-4 && fabs(l0 - r0) <= 0.15 * (l0 + r0), "without modulation, level 0.25 is heard on both sides alike (%g, %g)", l0, r0);
  glow_close(g);

  g = open_g();
  if (!g) { OK(0, "engine opens for the sound check (modulated)"); return; }
  glow_set(g, GS_LEVEL, 0, 0.25f);
  glow_set(g, GS_PAN, 0, 0.0f);
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_MOD, AGM_LEVEL + 0, 65535);
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_MOD, AGM_PAN + 0, 65535);
  blocks(g, 200);                                 /* (the block glide settles while nothing plays) */
  strike_measure(g, &l1, &r1);
  OK(r1 > 150.0 * r0 && r1 < 600.0 * r0 && l1 < 0.2 * r1,
     "level +1 and pan +1 are heard: right is %.1fx the unmodulated energy (about 16 squared and the pan), left/right %.3f", r1 / r0, l1 / r1);
  glow_close(g);
}

/* 3. a source as a hardware control: its notes do not play; bend, CC 74 and pressure drive three destinations; the
   last finger up rests them; a new drive or the source going rests them too; all -1 plays notes again */
static void drive_source(void)
{
  glow *g = open_g();
  if (!g) { OK(0, "engine opens for the drive check"); return; }
  const int sl = glow_snap_len(g), HB = sl - HUB_FLOATS;
  static float s[1024];
  const int SRC = 6;
  const int d0 = AGM_MACRO + 0, d1 = AGM_LEVEL + 1, d2 = AGM_PAN + 2;
  const int i0 = H_MACRO + 0, i1 = H_LEVEL + 1, i2 = H_PAN + 2;   /* (the same offsets' places in the picture) */
  glow_source_drive(g, SRC, d0, d1, d2);
  blocks(g, 1);
  snap_now(g, s);
  const int notes0 = (int)s[15];

  glow_midi_from(g, GLOW_PORT_MIDI, SRC, 0, 1, 0x91, 60, 100);
  blocks(g, 2); snap_now(g, s);
  OK(s[1] == 0.0f && (int)s[15] == notes0, "the driving source's note does not play (voices %g, notes still %d)", (double)s[1], notes0);
  OK(near0(s[HB + i0]) && near0(s[HB + i1]) && near0(s[HB + i2]), "its destinations are at rest until it moves");

  glow_midi_from(g, GLOW_PORT_MIDI, SRC, 0, 1, 0xE1, 127, 127);
  blocks(g, 1); snap_now(g, s);
  OK(near1(s[HB + i0], 1.0f), "bend up: macro offset %g (+1)", (double)s[HB + i0]);
  glow_midi_from(g, GLOW_PORT_MIDI, SRC, 0, 1, 0xE1, 0, 64);
  blocks(g, 1); snap_now(g, s);
  OK(near0(s[HB + i0]), "bend centre (8192): macro offset %g (0)", (double)s[HB + i0]);
  glow_midi_from(g, GLOW_PORT_MIDI, SRC, 0, 1, 0xE1, 0, 0);
  blocks(g, 1); snap_now(g, s);
  OK(near1(s[HB + i0], -1.0f), "bend down: macro offset %g (-1)", (double)s[HB + i0]);

  glow_midi_from(g, GLOW_PORT_MIDI, SRC, 0, 1, 0xB1, 74, 127);
  blocks(g, 1); snap_now(g, s);
  OK(near1(s[HB + i1], 1.0f), "CC 74 at 127: level offset %g (+1)", (double)s[HB + i1]);
  glow_midi_from(g, GLOW_PORT_MIDI, SRC, 0, 1, 0xB1, 74, 64);
  blocks(g, 1); snap_now(g, s);
  OK(near0(s[HB + i1]), "CC 74 at 64: level offset %g (0)", (double)s[HB + i1]);
  glow_midi_from(g, GLOW_PORT_MIDI, SRC, 0, 1, 0xB1, 74, 0);
  blocks(g, 1); snap_now(g, s);
  OK(near1(s[HB + i1], -1.0f), "CC 74 at 0: level offset %g (-1)", (double)s[HB + i1]);

  glow_midi_from(g, GLOW_PORT_MIDI, SRC, 0, 1, 0xD1, 127, 0);
  blocks(g, 1); snap_now(g, s);
  OK(near1(s[HB + i2], 1.0f), "pressure 127: pan offset %g (+1)", (double)s[HB + i2]);
  glow_midi_from(g, GLOW_PORT_MIDI, SRC, 0, 1, 0xD1, 64, 0);
  blocks(g, 1); snap_now(g, s);
  OK(near1(s[HB + i2], 64.0f / 127.0f), "pressure 64: pan offset %g (64/127)", (double)s[HB + i2]);
  glow_midi_from(g, GLOW_PORT_MIDI, SRC, 0, 1, 0xD1, 0, 0);
  blocks(g, 1); snap_now(g, s);
  OK(near0(s[HB + i2]), "pressure 0: pan offset %g (0)", (double)s[HB + i2]);

  /* two fingers down: one lifts, the offsets stay; the last lifts, all rest */
  glow_midi_from(g, GLOW_PORT_MIDI, SRC, 0, 1, 0x92, 62, 100);
  glow_midi_from(g, GLOW_PORT_MIDI, SRC, 0, 1, 0xE1, 127, 127);
  glow_midi_from(g, GLOW_PORT_MIDI, SRC, 0, 1, 0xB1, 74, 127);
  glow_midi_from(g, GLOW_PORT_MIDI, SRC, 0, 1, 0xD1, 127, 0);
  blocks(g, 1); snap_now(g, s);
  glow_midi_from(g, GLOW_PORT_MIDI, SRC, 0, 1, 0x81, 60, 0);
  blocks(g, 1); snap_now(g, s);
  int stay = near1(s[HB + i0], 1.0f) && near1(s[HB + i1], 1.0f) && near1(s[HB + i2], 1.0f);
  glow_midi_from(g, GLOW_PORT_MIDI, SRC, 0, 1, 0x82, 62, 0);
  blocks(g, 1); snap_now(g, s);
  OK(stay && near0(s[HB + i0]) && near0(s[HB + i1]) && near0(s[HB + i2]),
     "two fingers: lifting one keeps the offsets; lifting the last rests all three");
  OK(s[1] == 0.0f && (int)s[15] == notes0, "still no note of the driving source played");

  /* the source going rests what it drove */
  glow_midi_from(g, GLOW_PORT_MIDI, SRC, 0, 1, 0x91, 60, 100);
  glow_midi_from(g, GLOW_PORT_MIDI, SRC, 0, 1, 0xE1, 127, 127);
  blocks(g, 1); snap_now(g, s);
  const int bent = near1(s[HB + i0], 1.0f);
  glow_source(g, SRC, 0);
  blocks(g, 1); snap_now(g, s);
  OK(bent && near0(s[HB + i0]), "the source going (glow_source 0) rests its destinations");
  glow_source(g, SRC, 1);
  blocks(g, 1); snap_now(g, s);
  int before = (int)s[15];

  /* all three -1: the source plays its notes again */
  glow_source_drive(g, SRC, -1, -1, -1);
  blocks(g, 1);
  glow_midi_from(g, GLOW_PORT_MIDI, SRC, 0, 1, 0x91, 60, 100);
  blocks(g, 2); snap_now(g, s);
  OK((int)s[15] > before, "drive -1 -1 -1: the source's note plays again (notes %d -> %d)", before, (int)s[15]);
  glow_midi_from(g, GLOW_PORT_MIDI, SRC, 0, 1, 0x81, 60, 0);
  blocks(g, 1);
  glow_close(g);
}

/* 4. the thread rule: PE_MOD from a second thread on GLOW_PORT_AUX sounds as it does from the screen's port */
typedef struct { glow *g; int dest, b; } post_arg;
static void *poster(void *vp) { post_arg *a = (post_arg *)vp; glow_post(a->g, GLOW_PORT_AUX, 0, PE_MOD, a->dest, a->b); return 0; }

static uint32_t stream_hash(int threaded)
{
  glow *g = open_g();
  if (!g) return 0;
  glow_set(g, GS_LEVEL, 0, 0.4f);
  glow_midi(g, GLOW_PORT_MIDI, 0, 1, 0x91, 60, 100);
  blocks(g, 2);
  uint32_t h = 2166136261u;
  for (int i = 0; i < 16; i++) {
    const int dest = (i & 1) ? AGM_LEVEL + 0 : AGM_MACRO + 0;
    const int b = 32768 + ((i * 9001) % 30000) - 15000;
    if (threaded) {
      pthread_t th; post_arg a = { g, dest, b };
      if (pthread_create(&th, 0, poster, &a) != 0) { glow_close(g); return 0; }
      pthread_join(th, 0);
    } else glow_post(g, GLOW_PORT_SCREEN, 0, PE_MOD, dest, b);
    glow_render(g, LB, RB, 32, 0);
    for (int k = 0; k < 32; k++) {
      uint32_t u;
      memcpy(&u, &LB[k], 4); h = (h ^ u) * 16777619u;
      memcpy(&u, &RB[k], 4); h = (h ^ u) * 16777619u;
    }
  }
  glow_close(g);
  return h;
}

static void thread_rule(void)
{
  const uint32_t a = stream_hash(0), b = stream_hash(1);
  OK(a != 0 && a == b, "PE_MOD from a second thread on GLOW_PORT_AUX makes the same sound as on the screen's port (hash %08x)", a);
}

int main(void)
{
  mod_offsets();
  mod_sound();
  drive_source();
  thread_rule();
  printf(fails ? "hub_control: %d FAILED\n" : "hub_control: all passed\n", fails);
  return fails ? 1 : 0;
}
