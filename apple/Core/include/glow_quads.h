/* GlowCore – the chord pad: one hand plays chords on the keys, the other alters them on a pad's four quadrants.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 *     COLOUR | SHAPE        COLOUR   a joystick. A finger pushed in one of eight ways from where it landed changes the chord
 *     -------+-------                (GLOW_QUADS_COLOUR's numbers), the one that sounds and the ones struck meanwhile; let
 *     STRUM  | EFFECT                go, and the chord is itself again. (Landed near the edge it is pushed that way at once.)
 *                           SHAPE    where the finger is, is how the chord stands: up and down turn it over, a voice a
 *     the middle: HOLD               step (its middle row: as it is played), to the right it opens. It stays so.
 *                           STRUM    six strings, the chord's tones over an octave above it: across them, a finger strums.
 *                           EFFECT   an effect of the mix (an FX slot), its two knobs; on while the finger is there.
 *                           HOLD     tapped: a chord rings on until the next one. Tapped again: it lets go.
 *
 * A finger belongs to the quadrant it landed in until it leaves, wherever it goes. A Lightpad (glow_pad_quads) and a
 * pad on the glass play the same one, so they always show the same. Nothing here is per audio block: what a finger
 * does becomes the player's events (app/ag_play.h PE_STYLE, PE_RING, PE_PLUCK, PE_FX; app/ag_style.h does the music).
 * The screens' thread only. */
#ifndef GLOW_QUADS_H
#define GLOW_QUADS_H
#include "glowcore.h"
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#if defined(__clang__)
#pragma clang assume_nonnull begin
#endif

typedef struct glow_quads glow_quads;
enum { GLOW_QUAD_COLOUR, GLOW_QUAD_SHAPE, GLOW_QUAD_STRUM, GLOW_QUAD_FX, GLOW_QUAD_HOLD, GLOW_QUADS };
enum { GLOW_QUADS_DOWN = 1, GLOW_QUADS_MOVED, GLOW_QUADS_UP };
#define GLOW_QUADS_STRINGS 6

/* track: whose chords (0..3); slot: the FX slot of the fourth quadrant */
glow_quads *GLOW_NULLABLE glow_quads_new(glow *g, int track, int slot);
void glow_quads_free(glow_quads *GLOW_NULLABLE q);     /* (what it holds lets go) */

/* A finger: whose it is (any number that is its own while it is down), what it does, where it is (0..2000 from the top
   left, as a Lightpad tells it) and how hard (0..1000). */
void glow_quads_touch(glow_quads *q, int finger, int what, int x, int y, int z, uint32_t ms);
void glow_quads_tick(glow_quads *q, uint32_t ms);      /* every 10 ms or so, touched or not */
void glow_quads_let_go(glow_quads *q);                 /* every finger leaves; the shape and HOLD stay */

enum {
  GLOW_QUADS_TRACK,                /* set, get: whose chords. Its style goes with it to the new one */
  GLOW_QUADS_SLOT,                 /* set, get: the FX slot */
  GLOW_QUADS_COLOUR,               /* get: 0 none, then clockwise from up: 1 major and minor change places, 2 augmented,
                                      3 dominant seventh, 4 seventh sus4, 5 sus4, 6 sus2, 7 the key's own next note on top,
                                      8 diminished. (A colour the chord has already goes one note further.) */
  GLOW_QUADS_TURN,                 /* set, get: voices turned over, -3..3 */
  GLOW_QUADS_WIDE,                 /* set, get: 0 as it is played, 1 a voice an octave down, 2 every other one an octave up */
  GLOW_QUADS_HOLD,                 /* set, get */
  GLOW_QUADS_FX_ON, GLOW_QUADS_FX_X, GLOW_QUADS_FX_Y,   /* get: a finger is on it; where (0..1000, right and up) */
  GLOW_QUADS_STRING,               /* get: the string plucked last, 0..5; -1 none yet */
  GLOW_QUADS_PLUCKS,               /* get: how many were */
  GLOW_QUADS_FINGERS,              /* get: bit GLOW_QUAD_*: a finger is there */
  GLOW_QUADS_REV                   /* get: goes up when anything above changed */
};
void glow_quads_set(glow_quads *q, int what, int v);
int glow_quads_get(const glow_quads *q, int what);
/* the pad's 25 lights, the top left first: 0xRRGGBB | how it is lit << 24 (ag_grid.h AGRID_LOOK) */
void glow_quads_lights(const glow_quads *q, uint32_t ms, uint32_t lights[GLOW_NONNULL 25]);

#if defined(__clang__)
#pragma clang assume_nonnull end
#endif
#ifdef __cplusplus
}
#endif
#endif
