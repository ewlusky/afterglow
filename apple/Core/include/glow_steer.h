/* GlowCore – Steer: a pad that moves knobs in place of playing notes.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 *     It says three things, each a lane that cables can come from (glowcore.h, GLOW_LANE_HAND):
 *       ACROSS, UP   -1 .. 1: how far the finger is from where it landed. From there to the edge is the whole way, so nothing
 *                    moves when it lands. (Landed near an edge, less than the whole way is left on that side.)
 *       PRESS        0 .. 1: how hard it leans in
 *
 * The first finger leads until it lifts; others wait, and one that is there still when it lifts has to land again. Lifted,
 * all three glide back to 0 (the audio thread does it: glowcore.c). With HOLD, ACROSS and UP stay where they were left and the
 * next finger goes on from there; PRESS is always the finger's. A Lightpad (glow_pad_steer) and a pad on the glass play the
 * same one, so they always show the same. What the lanes move is the cables' business (glow_agm.h).
 * The screens' thread only. */
#ifndef GLOW_STEER_H
#define GLOW_STEER_H
#include "glowcore.h"
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#if defined(__clang__)
#pragma clang assume_nonnull begin
#endif

typedef struct glow_steer glow_steer;
enum { GLOW_STEER_DOWN = 1, GLOW_STEER_MOVED, GLOW_STEER_UP };      /* (as GLOW_QUADS_*) */

/* hand: 0 .. GLOW_HANDS - 1, whose lanes it writes; one glow_steer for each */
glow_steer *GLOW_NULLABLE glow_steer_new(glow *g, int hand);
void glow_steer_free(glow_steer *GLOW_NULLABLE s);        /* (its lanes go back to 0) */

/* A finger: whose it is (any number that is its own while it is down), what it does, where it is (0..2000 from the top
   left, as a Lightpad tells it) and how hard (0..1000). */
void glow_steer_touch(glow_steer *s, int finger, int what, int x, int y, int z, uint32_t ms);
void glow_steer_tick(glow_steer *s, uint32_t ms);        /* every 10 ms or so, touched or not */
void glow_steer_let_go(glow_steer *s);                   /* the finger leaves, and what HOLD kept goes back. HOLD stays as it is set */

enum {
  GLOW_STEER_HOLD,                 /* set, get: 0, 1. Switched off, what it kept goes back */
  GLOW_STEER_ACROSS, GLOW_STEER_RISE, GLOW_STEER_PRESS,   /* get: what is asked of the lanes, in thousandths */
  GLOW_STEER_ON,                   /* get: a finger leads */
  GLOW_STEER_X, GLOW_STEER_Y,      /* get: where it is, or where it was last, 0..2000 */
  GLOW_STEER_X0, GLOW_STEER_Y0,    /* get: and where it landed */
  GLOW_STEER_REV,                  /* get: goes up when anything above changed */
  GLOW_STEER_SIDES                 /* set, get: where it has knobs, for the lights: a bit for each way that turns one up (below) */
};
enum { GLOW_STEER_RIGHT = 1, GLOW_STEER_LEFT = 2, GLOW_STEER_TOP = 4, GLOW_STEER_FOOT = 8, GLOW_STEER_DEEP = 16 };
void glow_steer_set(glow_steer *s, int what, int v);
int glow_steer_get(const glow_steer *s, int what);
/* The pad's 25 lights, the top left first: 0xRRGGBB | how it is lit << 24 (ag_grid.h AGRID_LOOK). rgb: the player's colour.
   At rest dark but for a middle that breathes and a light on each side that has knobs, bright where they turn up; under a
   finger, or where HOLD left it, a bright spot, and the pad fills towards the side it leans to; with HOLD on, amber corners. */
void glow_steer_lights(const glow_steer *s, uint32_t rgb, uint32_t lights[GLOW_NONNULL 25]);

#if defined(__clang__)
#pragma clang assume_nonnull end
#endif
#ifdef __cplusplus
}
#endif
#endif
