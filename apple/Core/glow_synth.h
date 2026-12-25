/* GlowCore – SOLO and TRIO (solo/, trio/) in a slot of the player's, beside TROPIC (glow_tropic.c, which calls this for a
 * preset of theirs). Inside only: what an app uses is include/glow_tropic.h.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky). */
#ifndef GLOW_SYNTH_H
#define GLOW_SYNTH_H
#include "glow_engine.h"
#include "glow_tropic.h"
enum { GLOW_SYNTH_SOLO = 1, GLOW_SYNTH_TRIO = 2 };
/* whose preset a file of this name is: ".Strobe2" SOLO's, ".Cypher2" TRIO's, 0 neither's */
int glow_synth_kind(const char *file);
glow_sound *glow_synth_prepare(int kind, const char *text, size_t len, const glow_psound *s, float rate, glow_tropic_made *made, char *why, size_t why_size);
#define GLOW_HOST_LEVEL (-13.8)          /* where a sound of -11 LUFS comes to before the volume knob */
/* A hosted sound played for a moment, unheard (glow_tropic.c): how loud it is, in LUFS, and the part of one core's time it took */
double glow_host_loudness(const ag_host *h, float rate, double secs, int faint, float *load);
#endif
