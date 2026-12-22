/* synth_params.h - the synth's parameters by number. MADE from synth_params.json by tools/gen_params.mjs: not written by hand.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#ifndef SYNTH_PARAMS_H
#define SYNTH_PARAMS_H
/* a parameter's number is its address in a host's project and never changes (synth_params.ids) */
enum {
  SYNTH_MASTER_VOLUME = 1,
  SYNTH_MASTER_BALANCE = 2,
  SYNTH_PLAY_VOICES = 100,
  SYNTH_PLAY_BEND_NOTE = 101,
  SYNTH_PLAY_BEND_ALL = 102,
  SYNTH_PLAY_STRIKE_CURVE = 103,
  SYNTH_AMP_STRIKE = 200,
  SYNTH_AMP_ATTACK = 201,
  SYNTH_AMP_DECAY = 202,
  SYNTH_AMP_SUSTAIN = 203,
  SYNTH_AMP_RELEASE = 204
};
#define SYNTH_PARAMS 11
enum { SYNTH_PLAY_STRIKE_CURVE_SOFT = 0, SYNTH_PLAY_STRIKE_CURVE_STRAIGHT, SYNTH_PLAY_STRIKE_CURVE_HARD, SYNTH_PLAY_STRIKE_CURVE_FIXED };
#endif
