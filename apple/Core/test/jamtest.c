/* GlowCore - every letter has its own sounds, levels, chords and arps (ipad/core/glue.c GS_JAM_PART), in the copy that plays and in the screens'.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *   run.sh builds and runs it, with the glue included whole */
#undef _FORTIFY_SOURCE
#define _FORTIFY_SOURCE 0
#undef _USE_FORTIFY_LEVEL
#define _USE_FORTIFY_LEVEL 0
#include <stdio.h>
#include <string.h>
#include "glue.c"

static int fails;
#define OK(c, ...) do { int ok_ = (c); if (!ok_) fails++; printf(ok_ ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); } while (0)
static void run(int n) { for (int i = 0; i < n; i++) g_render(32); }
static void ask(int a, int b) { g_post(PE_LOOPS, a, b); run(1); }
static int is(int t, int sound, float level, int arp) { return ag_prm.tr[t].sound == sound && ag_prm.tr[t].level == level && agp_set.arp[t].on == arp; }
static void note(int t) { g_post(PE_SELECT, t, 0); run(1); g_midi_pad(0x90, 60, 100); run(300); g_midi_pad(0x80, 60, 0); run(100); }

int main(void)
{
  g_init(48000); g_set(GS_LOOPS_FULL, 0, 1); g_set(GS_CLICK, 0, AGL_CLICK_OFF);
  g_set(GS_SOUND, 0, 3); g_set(GS_LEVEL, 0, 0.5f); g_set(GS_ARP_ON, 0, 0); g_set(GS_SOUND, 1, 5); g_set(GS_LEVEL, 1, 0.75f);
  g_set(GS_LOOPS_LETTERS, 0, 1); run(1);
  g_post(PE_REC, 0, 0); run(1); note(0); g_post(PE_REC, 0, 0); run(3200);
  OK(agp_lt.len == 4.0f, "a bar in A (%g beats)", (double)agp_lt.len);
  ask(AGLT_NEW, 255); run(3200); OK(agp_lt.now == 1 && is(0, 3, 0.5f, 0), "its copy, B, begins with A's sounds and levels");
  g_set(GS_SOUND, 0, 7); g_set(GS_LEVEL, 0, 1.0f); g_set(GS_ARP_ON, 0, 1); g_set(GS_MACRO, 0 | 1 << 2, 0.25f);
  ask(AGLT_LETTER, 0); run(3200); OK(agp_lt.now == 0 && is(0, 3, 0.5f, 0) && ag_prm.tr[0].m[1] != 0.25f, "changed in B: A is as it was");
  ask(AGLT_LETTER, 1); run(3200); OK(is(0, 7, 1.0f, 1) && ag_prm.tr[0].m[1] == 0.25f, "and B as it was changed");
  ask(AGLT_PART, 0 | 0 << 4); run(3200); OK(is(0, 3, 0.5f, 0) && is(1, 5, 0.75f, 0) && agp_lt.now == -1, "one player to A: it takes its own from there");
  /* its second sound is the letter's too, and the setting for whichever sound the fingers play finds it */
  g_set(GS_TWO_SOUND, 0, 8); g_set(GS_TWO_LEVEL, 0, 0.3f); g_set(GS_TWO, 0, 1); g_set(GS_NOW_MACRO, 0 | 2 << 2, 0.9f);
  OK(ag_prm.two[0].m[2] == 0.9f && ag_prm.tr[0].m[2] != 0.9f && g_get(GS_NOW_SOUND, 0) == 8 && g_get(GS_NOW_MACRO, 0 | 2 << 2) == 0.9f, "a knob of the sound that is up");
  ask(AGLT_LETTER, 1); run(3200); OK(ag_prm.two[0].sound == -1 && g_get(GS_NOW_SOUND, 0) == ag_prm.tr[0].sound && jam_kit(4, 1) == jam_kit(0, 1), "B has no second sound: the fingers play its first");
  ask(AGLT_LETTER, 0); run(3200); OK(ag_prm.two[0].sound == 8 && ag_prm.two[0].level == 0.3f && ag_prm.two[0].m[2] == 0.9f && g_get(GS_NOW_SOUND, 0) == 8, "and A has it again, with its knobs and its level");
  g_set(GS_TWO, 0, 0); OK(g_get(GS_NOW_SOUND, 0) == 3, "down again: the first"); g_set(GS_TWO_SOUND, 0, -1);
  ask(AGLT_PART, 0 | 0 << 4); run(3200);
  /* written from outside, as when a song opens */
  g_set(GS_JAM_PART, GJ_SOUND | 0 << 5 | 1 << 7, 9); g_set(GS_JAM_PART, GJ_LEVEL | 0 << 5 | 0 << 7, 0.6f);
  OK(is(0, 3, 0.6f, 0), "a part written where the player is, is heard; one elsewhere waits");
  ask(AGLT_LETTER, 1); run(3200); OK(is(0, 9, 1.0f, 1), "until the player is there");
  g_set(GS_JAM_AT, 0, 0); OK(is(0, 9, 1.0f, 1), "the copy that plays is not told where it is");
  g_set(GS_JAM_PART, -1, 0); OK(g_get(GS_JAM_PART, GJ_SOUND | 0 << 5 | 1 << 7) == 9, "all forgotten: the letter it is at has what it has"); ask(AGLT_LETTER, 0); run(3200); OK(is(0, 9, 1.0f, 1), "all forgotten: A takes what it finds");
  OK(g_get(GS_JAM_PART, GJ_SOUND | 0 << 5 | 0 << 7) == 9 && g_get(GS_JAM_PART, GJ_SOUND | 0 << 5 | 5 << 7) == -1000, "it can be asked for; what is not there says so");
  g_set(GS_JAM_PART, GJ_SOUND | 0 << 5 | 5 << 7, 4); g_set(GS_JAM_PART, -2 - 5, 0); OK(g_get(GS_JAM_PART, GJ_SOUND | 0 << 5 | 5 << 7) == -1000 && g_get(GS_JAM_PART, GJ_SOUND) == 9, "one letter forgets");
  /* the blocks go into B from A: the loop's own chord and arp are heard from its first note */
  g_set(GS_JAM_PART, GJ_SOUND | 0 << 5 | 1 << 7, 12);
  const int32_t w[AGL_BLOCK_WORDS] = { 1, 0xFFF1 | 4 << 16, 0, 0, 100 | 100 << 8, 100 | 100 << 8, 0, 0, 0 };
  for (int i = 0; i < AGL_BLOCK_WORDS; i++) g_set(GS_JAM, i, (float)w[i]);
  g_set(GS_JAM, -1, 1); ask(AGLT_PLAY, 0); OK(is(0, 12, 1.0f, 1) && agp_lt.song && agp_lt.quiet == 14, "a block of one player from B: with B's sound");
  /* the screens' copy: it never renders */
  jam_plays = 0; g_set(GS_JAM_PART, GJ_SOUND | 1 << 5 | 4 << 7, 6); g_set(GS_JAM_AT, 1, 4); OK(ag_prm.tr[1].sound == 6 && jam_at[1] == 4, "the screens' copy is where it is told");
  /* a bend, and it leaves */
  g_set(GS_RIDE_X, 0, -0.5f); g_set(GS_RIDE_Y, 0, 0.5f); OK(ag_prm.ride.hand_on && ag_prm.ride.hand == -0.5f && ag_prm.ride.hand_throw == 0.5f, "a finger bends");
  g_set(GS_RIDE_X, 0, 2.0f); OK(!ag_prm.ride.hand_on && ag_prm.ride.hand == 0 && ag_prm.ride.hand_throw == 0, "and leaves");
  /* without letters nothing of it */
  g_init(48000); g_set(GS_LOOPS_LETTERS, 0, 0); g_set(GS_SOUND, 0, 2); g_set(GS_JAM_AT, 0, 1); OK(ag_prm.tr[0].sound == 2 && !agp_part_in, "without letters: nothing of it");
  printf(fails ? "jamtest: %d FAILED\n" : "jamtest: all as it should be\n", fails);
  return fails != 0;
}
