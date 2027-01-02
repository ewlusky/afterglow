/* GlowCore – the land of a sound while it is played: how loud it is at every pitch now, and what each touch adds to it.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * Four copies of the engine that nobody hears play what one player plays, note for note (the engine's own picture of its voices
 * says what: glue.c g_snap). The first plays it as it is, each of the others with a touch left out: pressing, sliding, and the
 * third of them the strike, the glide and the lift, which are told apart by when they happen. What the first has more than
 * another is what that touch adds just now. Nothing else of the sound is known or guessed.
 *
 * All of it belongs to one thread, whichever that is, but never the audio thread. The copies are the build's (glowcore.c): while
 * a land is open four fewer are free. */
#ifndef GLOW_LAND_H
#define GLOW_LAND_H
#include "glowcore.h"

#ifdef __cplusplus
extern "C" {
#endif
#if defined(__clang__)
#pragma clang assume_nonnull begin
#endif

#define GLOW_LAND_COLUMNS 108
#define GLOW_LAND_OCTAVES 8
/* the pitch at the left edge: an A flat, 32; the right edge is eight octaves higher */
#define GLOW_LAND_LOW 32

/* the five touches, in the order in which the screens name them, and where a touch goes */
enum { GLOW_STRIKE, GLOW_PRESSING, GLOW_GLIDE, GLOW_SLIDE, GLOW_LIFT, GLOW_TOUCHES };
typedef struct glow_way {
  int32_t to;                            /* -1: what the sound itself does with it; else one of the track's knobs (ag_engine.h AGK_*) */
  float amount;                          /* to -1: -1 nothing .. 0 as it was made .. 1 twice as much; else how far it moves that knob, 0 .. 1 */
} glow_way;
/* What the touches add to the twenty knobs of a track (GS_SHAPE), when the hand is so (each 0..1, the glide in semitones, the
   slide -1..1), and what the five knobs of the touches themselves are then: add has 20 places. without: a touch that is left
   out, or -1. The player's own engine is moved with the same function, so that what is seen is what is heard. */
void glow_ways_add(const glow_way *ways, const float *hand, int without, float *add);
/* The hand on a track by the engine's picture of its voices: GLOW_TOUCHES numbers. -> how many of its notes are held */
int glow_hand_of(const float *voices, int n, int track, float *hand);

typedef struct glow_land glow_land;
glow_land *GLOW_NULLABLE glow_land_open(float sample_rate);           /* 0: no four copies are free, or no memory */
void glow_land_close(glow_land *l);
/* Another sound: one of the engine's own, or (sound < 0) `mine`, which is the land's from here on, also when it is refused.
   1: it plays; 2: it plays, but it is an instrument of its own of which there is only one, so no touch can be left out */
int glow_land_sound(glow_land *l, int sound, glow_sound *GLOW_NULLABLE mine);
void glow_land_knobs(glow_land *l, const float *knobs, const glow_way *ways);     /* its three, 0..1, and GLOW_TOUCHES ways */
/* What is played now: the n voices of the engine's picture (GLOW_SNAP_VOICE numbers each), those of one track of them */
void glow_land_follow(glow_land *l, const float *voices, int n, int track);
/* So many seconds further. high: GLOW_LAND_COLUMNS heights, 0 .. about 1.1; less: how high it would be without the touch that
   adds most there; who: which that is, GLOW_TOUCHES + 1 of them, 0 none. -> how high the highest is */
float glow_land_step(glow_land *l, float seconds, float *high, float *less, uint8_t *who);
/* A sound nobody has played yet: a note or a chord, the touches one after the other, in `rows` rows, the newest first. What is
   being followed is forgotten */
void glow_land_portrait(glow_land *l, int rows, float per_second, float *high, float *less, uint8_t *who);

#if defined(__clang__)
#pragma clang assume_nonnull end
#endif
#ifdef __cplusplus
}
#endif
#endif
