/* synth_mod.h - what the modulation is made of: envelopes worked out in steps, and the waves of an LFO. (Who moves what
 * is in synth.c.) SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * THE GRID. Sources and the sums of routes are worked out once every SYNTH_GRID frames, 1500 times a second at 48 kHz, for
 * the moment that grid ends; every target goes there in a straight line. So a wave that jumps takes 0.7 ms for it, which
 * is what keeps it from clicking, and nothing depends on where a host cuts its buffers. A note that begins inside a grid has
 * a shorter line to the end of it: its envelope and its LFOs count from its own first frame.
 *
 * A route from an LFO to another's rate, and from that one back, is allowed. A rate is taken from the sums of the grid
 * before, so a way round costs one grid, and nothing has to be put in order. */
#ifndef SYNTH_MOD_H
#define SYNTH_MOD_H
#include "synth_math.h"
#include "include/synthcore.h"

/* ---- envelopes ---- */
enum { E_ATTACK, E_DECAY, E_RELEASE };
/* The attack loads towards 1.3 and is cut off at 1, which it reaches when its time is over (the way of the analogue
   ones: nearly straight, a little round at the top). Decay and release fall 60 dB in their time. */
#define AIM 1.3
#define ATTACK_TURNS 2.11548    /* log2(1.3 / 0.3) */
#define FALL_TURNS 9.96578      /* log2(1000) */

typedef struct { double y; int stage; } env;
/* how often the way that is left is halved, a frame; and where the decay goes */
typedef struct { double attack, decay, release, sustain; } env_set;

/* so many frames on, in one step: an attack that ends on the way goes over into the decay at its own moment */
static inline void env_on(env *e, const env_set *c, double frames)
{
  if (e->stage == E_ATTACK) {
    const double to = AIM - (AIM - e->y) * sm_exp2(-c->attack * frames);
    if (to < 1) { e->y = to; return; }
    frames -= sm_log2((AIM - e->y) * (1 / (AIM - 1))) / c->attack;
    if (frames < 0) frames = 0;
    e->y = 1;
    e->stage = E_DECAY;
  }
  if (e->stage == E_DECAY) e->y = c->sustain + (e->y - c->sustain) * sm_exp2(-c->decay * frames);
  else e->y *= sm_exp2(-c->release * frames);
  if (e->y < 1e-9) e->y = 0;
}

/* ---- LFOs ---- */
/* where an LFO stands: whole turns above, 40 bits of a turn below. Counted, not added up: it never drifts. */
#define LFO_BITS 40
#define LFO_TURN 1099511627776.0

/* A number from -1 to 1 that is always the same for the same seed and place, and looks like no other. (The mixing is a
   published one: C. Wellons, "Prospecting for hash functions", public domain.) */
static inline double mod_dice(uint32_t seed, uint32_t n)
{
  uint32_t x = seed * 0xA0761D65u + n * 0x9E3779B1u;
  x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; x ^= x >> 16;
  return (double)(int32_t)x * (1 / 2147483648.0);
}

static inline double lfo_wave(int shape, uint64_t at, uint32_t seed)
{
  const double t = (double)(at & ((1ull << LFO_BITS) - 1)) * (1 / LFO_TURN);
  const uint32_t turn = (uint32_t)(at >> LFO_BITS);
  switch (shape) {
  case SYNTH_LFO1_SHAPE_TRIANGLE: return t < 0.25 ? 4 * t : t < 0.75 ? 2 - 4 * t : 4 * t - 4;
  case SYNTH_LFO1_SHAPE_SAW: return 2 * t - 1;
  case SYNTH_LFO1_SHAPE_SQUARE: return t < 0.5 ? 1 : -1;
  case SYNTH_LFO1_SHAPE_STEPS: return mod_dice(seed, turn);
  case SYNTH_LFO1_SHAPE_DRIFT: {
    const double from = mod_dice(seed, turn), to = mod_dice(seed, turn + 1);
    return from + (to - from) * t * t * (3 - 2 * t);
  }
  default: return sm_sine((uint32_t)(at >> (LFO_BITS - 32)));
  }
}

/* what a controller that rests at 64 of 127 is two-sided: exactly 0 there, -1 and 1 at its ends */
static inline double mod_middle(double v)
{
  const double off = v * 127 - 64;
  return off > 1e-3 ? off * (1 / 63.0) : off < -1e-3 ? off * (1 / 64.0) : 0;
}
#endif
