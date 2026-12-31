/* GlowCore – Steer (include/glow_steer.h).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky). */
#include "glow_engine.h"
#include "ag_grid.h"
#include "include/glow_steer.h"
#include <math.h>
#include <stdlib.h>

/* Lengths are a Lightpad's: 2000 across its 94 mm, so 100 is 4.7 mm. */
#define S_SIDE 2000
#define S_ROOM 300                       /* from so near an edge the way to it is not made shorter: a hair's breadth would be all of it */
#define S_LIFT_MS 60                     /* a soft pad loses a finger that eases off for a moment: it is gone after this */
#define S_SAME 160                       /* and one that lands this near within that time is the same one */

struct glow_steer {
  glow *g;
  int hand, hold, rev, sides;
  int on, who, lifted; uint32_t lift_t;  /* lifted: it left just now, and may be back */
  int x0, y0, x, y;
  float from[2], v[3];                   /* where ACROSS and UP stood when it landed; what is asked of the lanes */
};

static int lim(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static float way(int at, int from, float stood)      /* at, from: 0..S_SIDE, rising */
{
  const int d = at - from; int room = d < 0 ? from : S_SIDE - from;
  if (room < S_ROOM) room = S_ROOM;
  const float part = (float)d / (float)room;
  return stood + part * (d < 0 ? 1.0f + stood : 1.0f - stood);
}
static void say(glow_steer *s, float across, float up, float press)
{
  if (across == s->v[0] && up == s->v[1] && press == s->v[2]) return;
  s->v[0] = across; s->v[1] = up; s->v[2] = press; s->rev++;
  glow_hand_say(glow_lanes_of(s->g), s->hand, s->v);
}
static void gone(glow_steer *s)
{
  if (s->on) { s->on = 0; s->rev++; }
  s->lifted = 0;
  say(s, s->hold ? s->v[0] : 0, s->hold ? s->v[1] : 0, 0);
}

glow_steer *glow_steer_new(glow *g, int hand)
{
  if (hand < 0 || hand >= GLOW_HANDS) return 0;
  glow_steer *s = calloc(1, sizeof *s);
  if (!s) return 0;
  s->g = g; s->hand = hand; s->x = s->x0 = s->y = s->y0 = S_SIDE / 2;
  return s;
}
void glow_steer_free(glow_steer *s) { if (s) { glow_steer_let_go(s); free(s); } }

void glow_steer_touch(glow_steer *s, int who, int what, int x, int y, int z, uint32_t ms)
{
  x = lim(x, 0, S_SIDE); y = lim(y, 0, S_SIDE); z = lim(z, 0, 1000);
  if (what == GLOW_STEER_DOWN) {
    if (s->on && s->lifted) {
      if (ms - s->lift_t < S_LIFT_MS && abs(x - s->x) <= S_SAME && abs(y - s->y) <= S_SAME) { s->who = who; s->lifted = 0; }
      else gone(s);
    }
    if (!s->on) {
      s->on = 1; s->who = who; s->lifted = 0; s->x0 = x; s->y0 = y; s->rev++;
      s->from[0] = s->v[0]; s->from[1] = s->v[1];
      if (!s->hold) s->from[0] = s->from[1] = 0;
    }
  }
  if (!s->on || who != s->who) return;
  if (what == GLOW_STEER_UP) { if (!s->lifted) { s->lifted = 1; s->lift_t = ms; } return; }
  if (s->lifted) return;                 /* (moved, after it left: a report that was late) */
  if (x != s->x || y != s->y) s->rev++;
  s->x = x; s->y = y;
  say(s, way(x, s->x0, s->from[0]), way(S_SIDE - y, S_SIDE - s->y0, s->from[1]), (float)z / 1000.0f);
}
void glow_steer_tick(glow_steer *s, uint32_t ms) { if (s->on && s->lifted && ms - s->lift_t >= S_LIFT_MS) gone(s); }
void glow_steer_let_go(glow_steer *s)
{
  const int hold = s->hold;
  s->hold = 0; gone(s); s->hold = hold;
}

void glow_steer_set(glow_steer *s, int what, int v)
{
  if (what == GLOW_STEER_SIDES && v != s->sides) { s->sides = v; s->rev++; }
  if (what != GLOW_STEER_HOLD || !v == !s->hold) return;
  s->hold = !!v; s->rev++;
  if (!s->hold && !s->on) gone(s);
}
int glow_steer_get(const glow_steer *s, int what)
{
  switch (what) {
  case GLOW_STEER_HOLD: return s->hold;
  case GLOW_STEER_ACROSS: case GLOW_STEER_RISE: case GLOW_STEER_PRESS: return (int)lrintf(1000.0f * s->v[what - GLOW_STEER_ACROSS]);
  case GLOW_STEER_ON: return s->on;
  case GLOW_STEER_X: return s->x;
  case GLOW_STEER_Y: return s->y;
  case GLOW_STEER_X0: return s->x0;
  case GLOW_STEER_Y0: return s->y0;
  case GLOW_STEER_REV: return s->rev;
  case GLOW_STEER_SIDES: return s->sides;
  }
  return 0;
}

/* Each way has its colour, the same as on the glass (Look/SteerLight.swift). Light adds up. */
static const uint32_t ACROSS_RGB = 0x4FD8FF, UP_RGB = 0xFF6FB0, PRESS_RGB = 0xFFD27A, HOLD_RGB = 0xF0A030;
static void add(float o[3], uint32_t rgb, float a) { for (int k = 0; k < 3; k++) o[k] += a * (float)(rgb >> (16 - 8 * k) & 255); }
static uint32_t word(const float o[3], int look)
{
  uint32_t w = AGRID_LOOK(look);
  for (int k = 0; k < 3; k++) w |= (uint32_t)lim((int)lrintf(o[k]), 0, 255) << (16 - 8 * k);
  return w;
}
/* how bright the light on a side is that has knobs of its own, or only the way back of those across from it */
static float side(int sides, int here, int across) { return sides & here ? 0.62f : sides & across ? 0.2f : 0; }
void glow_steer_lights(const glow_steer *s, uint32_t rgb, uint32_t w[25])
{
  const int spot = s->on || s->v[0] != 0 || s->v[1] != 0;
  const float x = s->on ? (float)s->x / 400.0f - 0.5f : 2 + 2 * s->v[0], y = s->on ? (float)s->y / 400.0f - 0.5f : 2 - 2 * s->v[1], press = s->v[2];
  for (int i = 0; i < 25; i++) {
    const int c = i % 5, r = i / 5;
    float o[3] = { 0, 0, 0 }; int look = AGRID_SOLID;
    if (spot) {
      const float a = 0.5f * (float)(c - 2) * s->v[0], u = 0.5f * (float)(2 - r) * s->v[1];
      const float d = hypotf((float)c - x, (float)r - y) / (1.25f + 0.75f * press), near = d >= 1 ? 0 : 1 - d;
      if (a > 0) add(o, ACROSS_RGB, a * (0.25f + 0.85f * fabsf(s->v[0])));
      if (u > 0) add(o, UP_RGB, u * (0.25f + 0.85f * fabsf(s->v[1])));
      add(o, rgb, 0.55f * near);
      add(o, 0xFFFFFF, near * near * (0.45f + 0.55f * press));
      add(o, PRESS_RGB, 0.8f * press * near);
    } else {
      if (i == 12) { add(o, s->sides & GLOW_STEER_DEEP ? PRESS_RGB : rgb, 0.5f); look = AGRID_PULSE; }
      if (i == 14) add(o, ACROSS_RGB, side(s->sides, GLOW_STEER_RIGHT, GLOW_STEER_LEFT));
      if (i == 10) add(o, ACROSS_RGB, side(s->sides, GLOW_STEER_LEFT, GLOW_STEER_RIGHT));
      if (i == 2) add(o, UP_RGB, side(s->sides, GLOW_STEER_TOP, GLOW_STEER_FOOT));
      if (i == 22) add(o, UP_RGB, side(s->sides, GLOW_STEER_FOOT, GLOW_STEER_TOP));
    }
    if (s->hold && c % 4 == 0 && r % 4 == 0) { add(o, HOLD_RGB, 0.75f); look = AGRID_PULSE; }
    w[i] = word(o, look);
  }
}
