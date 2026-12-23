/* glow_made.c - the seven layouts the apps come with (glow_layout.h), one for each kind of sound. Data only.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "include/glow_layout.h"

const glow_layout GLOW_MADE[GLOW_MADE_N] = {
  /* keys: a small keyboard of fourths, a hold pedal to tap, and the first macro */
  { "KEYS", { { .kind = GLOW_Z_GRID, .x = 0, .y = 0, .w = 15, .h = 12, .cols = 5, .rows = 4, .row_step = 5, .glide = GLOW_G_SMOOTH, .soft = 0.5f },
              { .kind = GLOW_Z_BUTTON, .x = 0, .y = 12, .w = 4, .h = 3, .control = 3, .latch = 1 },
              { .kind = GLOW_Z_STRIP, .x = 5, .y = 12, .w = 10, .h = 3, .control = 0, .grab = 1 } } },
  /* plucked strings: two harps an octave apart, drag across to strum */
  { "HARP", { { .kind = GLOW_Z_GRID, .x = 0, .y = 0, .w = 15, .h = 12, .cols = 8, .rows = 2, .degrees = 1, .row_step = 0, .glide = GLOW_G_STEP },
              { .kind = GLOW_Z_STRIP, .x = 0, .y = 12, .w = 15, .h = 3, .control = 0, .grab = 1 } } },
  /* a bass neck: four strings a fourth apart, and a strip to lean on that springs back */
  { "BASS NECK", { { .kind = GLOW_Z_GRID, .x = 0, .y = 0, .w = 15, .h = 12, .cols = 5, .rows = 4, .row_step = 5, .glide = GLOW_G_SMOOTH, .soft = 0.7f },
              { .kind = GLOW_Z_STRIP, .x = 0, .y = 12, .w = 15, .h = 3, .control = 0, .spring = 1, .rest = 0.5f } } },
  /* a lead: two ribbons an octave apart, only the scale's notes, long slides and room for the finger to move up and down */
  { "RIBBONS", { { .kind = GLOW_Z_GRID, .x = 0, .y = 0, .w = 15, .h = 12, .cols = 8, .rows = 2, .degrees = 1, .row_step = 0, .glide = GLOW_G_SMOOTH, .soft = 0.4f },
                { .kind = GLOW_Z_STRIP, .x = 0, .y = 12, .w = 15, .h = 3, .control = 0, .spring = 1, .rest = 0.5f } } },
  /* a pad: each row two notes of the scale higher, so any three pads above each other are a chord */
  { "CHORD COLUMNS", { { .kind = GLOW_Z_GRID, .x = 0, .y = 0, .w = 15, .h = 12, .cols = 5, .rows = 4, .degrees = 1, .row_step = 2, .glide = GLOW_G_SMOOTH, .soft = 0.5f },
                { .kind = GLOW_Z_STRIP, .x = 0, .y = 12, .w = 15, .h = 3, .control = 0, .grab = 1 } } },
  /* effects: ten notes to hold, a square that moves two macros at once, the third below it */
  { "SQUARE", { { .kind = GLOW_Z_GRID, .x = 0, .y = 0, .w = 15, .h = 6, .cols = 5, .rows = 2, .degrees = 1, .row_step = 5, .glide = GLOW_G_SMOOTH, .soft = 0.5f },
                { .kind = GLOW_Z_XY, .x = 0, .y = 6, .w = 15, .h = 6, .control = 0, .control2 = 1 },
                { .kind = GLOW_Z_STRIP, .x = 0, .y = 12, .w = 15, .h = 3, .control = 2, .grab = 1 } } },
  /* a kit: sixteen drums, and a strip to lean on */
  { "DRUMS", { { .kind = GLOW_Z_GRID, .x = 0, .y = 0, .w = 15, .h = 12, .cols = 4, .rows = 4, .row_step = 4, .glide = GLOW_G_STILL },
             { .kind = GLOW_Z_STRIP, .x = 0, .y = 12, .w = 15, .h = 3, .control = 0, .spring = 1, .rest = 0.5f } } },
};
