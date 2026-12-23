/* GlowCore – a touch layout played on the engine: fingers on a screen's 15 x 15 square become notes, macros and the hold
 * pedal, and the square shows what the layout looks like now.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * glow_layout.h says what a finger means and knows nothing of the engine; this puts the two together:
 *   - which layout: the one for the kind of sound that is on the track (keys, a harp, a bass neck ...), or the one a
 *     person chose;
 *   - the key, the scale, the sound's colours and a kit's, from the engine's screens' copy;
 *   - every finger an MPE note of its own, with the numbers a screen's grid already uses: a full bend is 48 semitones (or
 *     what GS_BEND says), CC 74 is 64 where the finger landed and a pad (three cells) up or down is all the way, bend,
 *     slide and pressure go before the note, and a lift of 0 leaves the lift to the engine, which reads it from the
 *     pressure;
 *   - the three controls are the track's macros, the fourth the hold pedal;
 *   - a tuning (glow_tune.h): each pad sounds its own pitch, as the nearest key and a bend, and glides end in tune.
 * The engine plays a finger on the selected track; a macro is moved on the track the finger landed on.
 *
 * All of it on the screens' thread, through GLOW_PORT_SCREEN. A Lightpad's own fingers do not come this way yet. */
#ifndef GLOW_PLAY_H
#define GLOW_PLAY_H
#include "glowcore.h"
#include "glow_layout.h"
#include "glow_tune.h"

#ifdef __cplusplus
extern "C" {
#endif
#if defined(__clang__)
#pragma clang assume_nonnull begin
#endif

typedef struct glow_play glow_play;
/* src: the source's number for glow_midi_from (the screen's own, 1 in the apps; each surface that plays at the same time
   has another). 0 when there is no memory. The engine stays open as long as this lives. */
glow_play *GLOW_NULLABLE glow_play_new(glow *g, int src);
void glow_play_free(glow_play *GLOW_NULLABLE p);         /* (its notes let go first) */

#define GLOW_PLAY_AUTO (-1)              /* let the sound pick */
/* What the surface shows and plays from now on: a track, and its layout (GLOW_MADE_*, or GLOW_PLAY_AUTO). To call before
   the first touch, after every change (the track, its sound, the key, the scale, a macro's knob) or simply once a
   picture: it changes nothing when nothing changed. Fingers that are down go on with what they landed on. A kit always
   has the drums. hold: the pedal as the newest snapshot has it (g_snap's fifth number), or -1 when it is not known.
   -> the layout shown, GLOW_MADE_* */
int glow_play_follow(glow_play *p, int track, int made, int hold);
const char *glow_play_name(int made);                    /* "KEYS", "HARP" ...; "" for none */

/* A finger lands (z its strike), moves (z its pressure) or lifts (z its lift, 0: the engine reads it from the pressure).
   phase GLOW_T_*, id 0..15, x and y in cells, 0..15 from the top left, z 0..1. A host that reads a strike over a finger's
   first moments sends the landing then, at the place it landed, and a move right after it with where it is by now. */
void glow_play_touch(glow_play *p, int phase, int id, float x, float y, float z);
void glow_play_quiet(glow_play *p);                      /* every finger lets go (the app goes away) */

/* The picture now, for GLOW_LAY_RECTS rectangles or fewer, each drawn over those before it -> how many */
int glow_play_draw(const glow_play *p, glow_lay_rect *out, int cap);

/* A tuning from now on (glow_scl_read, glow_kbm_read; m 0: no mapping), or the piano's again (s 0). Held notes let go
   first. Twelve keys an octave keep the song's key and scale; any other number starts on the tuning's own first note
   nearest to C, with every key that has a note. -> GLOW_TUNE_OK, or why not (GLOW_TUNE_BIG: more than 32 keys before it
   repeats, too many for a layout), and then all is as it was. Kits, chords, the arp and other instruments are not tuned. */
int glow_play_tune(glow_play *p, const glow_scale *GLOW_NULLABLE s, const glow_map *GLOW_NULLABLE m);

#if defined(__clang__)
#pragma clang assume_nonnull end
#endif
#ifdef __cplusplus
}
#endif
#endif
