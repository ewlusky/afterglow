/* GlowCore – what a sound looks like: a picture measured from its own sound.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * The engine plays a sound once (a note held 1.4 seconds and let go; a kit eight hits), nobody hears it, and its
 * loudness is read in 24 bands from low to high at 48 moments of 2.6 seconds, for the left ear and for the right. The
 * moments lie closer together at the start, where a sound changes most. The screens draw that as dots: time from the
 * top down both sides, low tones in the middle, high ones at the rim, a bigger dot is louder (apple/Look).
 *
 * The same with another touch or another setting of its knobs, inked against the first, shows what that adds.
 *
 * This wants an engine of its own, which plays nothing else and which no audio unit runs: one thread at a time calls
 * all of this on it (it is the screens' thread and the audio thread of that engine in one). A few hundredths of a
 * second for a picture on a phone. */
#ifndef GLOW_PICTURE_H
#define GLOW_PICTURE_H
#include "glowcore.h"

#ifdef __cplusplus
extern "C" {
#endif
#if defined(__clang__)
#pragma clang assume_nonnull begin
#endif

#define GLOW_PICTURE_BANDS 24
#define GLOW_PICTURE_TIMES 48
#define GLOW_PICTURE_LEN (2 * GLOW_PICTURE_BANDS * GLOW_PICTURE_TIMES)   /* [ear][band][moment] */
#define GLOW_PICTURE_SECONDS 2.6f
/* where in the picture a moment lies, 0..1, and back: seconds = 2.6 * place ^ 1.8 */
#define GLOW_PICTURE_CURVE 1.8f

/* How it is touched. Each grows over the first half second, as a finger does. */
typedef struct glow_hand {
  int32_t strike;                      /* how hard it lands, 1..127 (90 is a plain touch) */
  int32_t press;                       /* where the pressing ends, 0..127 (50) */
  int32_t slide;                       /* CC 74 at the end: 64 stays, 127 up, 0 down */
  int32_t glide;                       /* semitones sideways at the end (0) */
  int32_t lift;                        /* how fast it lets go, 1..127 (64) */
} glow_hand;

/* The sound (the engine's number: built in, or a slot's) played by that hand with its three knobs there (knobs: three
   values, 0..1), into db (GLOW_PICTURE_LEN values): how loud each band is at each moment, in dB. The engine starts
   again first (its slots keep their sounds). 1; 0 when there is no such sound or no memory. */
int glow_picture_play(glow *g, int sound, const float *knobs, const glow_hand *hand, float *db);

/* An effect of the whole mix (ipad/core/glue.h GS_FX_KIND), held all the while: which, and where its three knobs stand,
   0..1. */
typedef struct glow_touch_fx { int32_t kind; float x, y, z; } glow_touch_fx;
/* The same with that effect on; no effect: glow_picture_play. */
int glow_picture_fx(glow *g, int sound, const float *knobs, const glow_hand *hand, const glow_touch_fx *GLOW_NULLABLE fx, float *db);
/* The same with what was turned on the sound (ipad/core/glue.h GS_SHAPE: the first `shapes` of them, each -1..1; NULL: as it
   was made). */
int glow_picture_shaped(glow *g, int sound, const float *knobs, const float *GLOW_NULLABLE shape, int shapes, const glow_hand *hand,
                        const glow_touch_fx *GLOW_NULLABLE fx, float *db);

/* The loudness as ink, 0..1 (a little over 1 where it outgrows the picture it is held against): the loudest 48 dB of
   `against` (the same db, or the plain touch's when this one is to be compared with it). */
void glow_picture_ink(const float *db, const float *against, float *ink);

#if defined(__clang__)
#pragma clang assume_nonnull end
#endif
#ifdef __cplusplus
}
#endif
#endif
