/* synth_table.inc - the table of parameters. MADE from synth_params.json by tools/gen_params.mjs: not written by hand.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
/* the place of each in the table, which is in the order of the numbers */
enum {
  I_MASTER_VOLUME,
  I_MASTER_BALANCE,
  I_PLAY_VOICES,
  I_PLAY_BEND_NOTE,
  I_PLAY_BEND_ALL,
  I_PLAY_STRIKE_CURVE,
  I_AMP_STRIKE,
  I_AMP_ATTACK,
  I_AMP_DECAY,
  I_AMP_SUSTAIN,
  I_AMP_RELEASE
};
static const char *const VALUES_PLAY_STRIKE_CURVE[] = { "Soft", "Straight", "Hard", "Fixed" };
static const synth_param TABLE[SYNTH_PARAMS] = {
  { 1, "master.volume", "Volume", "Master", "dB", SYNTH_KIND_FLOAT, SYNTH_CURVE_LIN, -60.0f, 6.0f, -6.0f, 0, 0, "Off" },
  { 2, "master.balance", "Balance", "Master", "%", SYNTH_KIND_FLOAT, SYNTH_CURVE_LIN, -100.0f, 100.0f, 0.0f, 0, 0, 0 },
  { 100, "play.voices", "Voices", "Playing", "", SYNTH_KIND_INT, SYNTH_CURVE_LIN, 1.0f, 16.0f, 16.0f, 0, 0, 0 },
  { 101, "play.bend_note", "Bend of one finger", "Playing", "st", SYNTH_KIND_INT, SYNTH_CURVE_LIN, 0.0f, 96.0f, 48.0f, 0, 0, 0 },
  { 102, "play.bend_all", "Bend of all notes", "Playing", "st", SYNTH_KIND_INT, SYNTH_CURVE_LIN, 0.0f, 96.0f, 2.0f, 0, 0, 0 },
  { 103, "play.strike_curve", "Strike curve", "Playing", "", SYNTH_KIND_ENUM, SYNTH_CURVE_LIN, 0.0f, 3.0f, 1.0f, 4, VALUES_PLAY_STRIKE_CURVE, 0 },
  { 200, "amp.strike", "Strike to level", "Amp", "%", SYNTH_KIND_FLOAT, SYNTH_CURVE_LIN, 0.0f, 100.0f, 80.0f, 0, 0, 0 },
  { 201, "amp.attack", "Attack", "Amp", "s", SYNTH_KIND_FLOAT, SYNTH_CURVE_EXP, 0.001f, 10.0f, 0.005f, 0, 0, 0 },
  { 202, "amp.decay", "Decay", "Amp", "s", SYNTH_KIND_FLOAT, SYNTH_CURVE_EXP, 0.001f, 20.0f, 0.6f, 0, 0, 0 },
  { 203, "amp.sustain", "Sustain", "Amp", "%", SYNTH_KIND_FLOAT, SYNTH_CURVE_LIN, 0.0f, 100.0f, 70.0f, 0, 0, 0 },
  { 204, "amp.release", "Release", "Amp", "s", SYNTH_KIND_FLOAT, SYNTH_CURVE_EXP, 0.001f, 20.0f, 0.3f, 0, 0, 0 }
};
