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
  I_AMP_RELEASE,
  I_OSC1_SHAPE,
  I_OSC1_SEMIS,
  I_OSC1_FINE,
  I_OSC1_WIDTH,
  I_OSC1_LEVEL,
  I_OSC2_SHAPE,
  I_OSC2_SEMIS,
  I_OSC2_FINE,
  I_OSC2_WIDTH,
  I_OSC2_LEVEL,
  I_SUB_LEVEL,
  I_NOISE_LEVEL,
  I_FILTER1_TYPE,
  I_FILTER1_CUTOFF,
  I_FILTER1_RESONANCE,
  I_FILTER1_DRIVE,
  I_FILTER1_KEYS
};
static const char *const VALUES_PLAY_STRIKE_CURVE[] = { "Soft", "Straight", "Hard", "Fixed" };
static const char *const VALUES_OSC1_SHAPE[] = { "Sine", "Triangle", "Saw", "Pulse" };
static const char *const VALUES_OSC2_SHAPE[] = { "Sine", "Triangle", "Saw", "Pulse" };
static const char *const VALUES_FILTER1_TYPE[] = { "Off", "Low 24", "Low 12", "Band", "High", "Notch" };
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
  { 204, "amp.release", "Release", "Amp", "s", SYNTH_KIND_FLOAT, SYNTH_CURVE_EXP, 0.001f, 20.0f, 0.3f, 0, 0, 0 },
  { 300, "osc1.shape", "Shape", "Oscillator 1", "", SYNTH_KIND_ENUM, SYNTH_CURVE_LIN, 0.0f, 3.0f, 2.0f, 4, VALUES_OSC1_SHAPE, 0 },
  { 301, "osc1.semis", "Semitones", "Oscillator 1", "st", SYNTH_KIND_INT, SYNTH_CURVE_LIN, -48.0f, 48.0f, 0.0f, 0, 0, 0 },
  { 302, "osc1.fine", "Fine", "Oscillator 1", "ct", SYNTH_KIND_FLOAT, SYNTH_CURVE_LIN, -100.0f, 100.0f, 0.0f, 0, 0, 0 },
  { 303, "osc1.width", "Width", "Oscillator 1", "%", SYNTH_KIND_FLOAT, SYNTH_CURVE_LIN, 5.0f, 95.0f, 50.0f, 0, 0, 0 },
  { 304, "osc1.level", "Level", "Oscillator 1", "dB", SYNTH_KIND_FLOAT, SYNTH_CURVE_LIN, -60.0f, 0.0f, 0.0f, 0, 0, "Off" },
  { 400, "osc2.shape", "Shape", "Oscillator 2", "", SYNTH_KIND_ENUM, SYNTH_CURVE_LIN, 0.0f, 3.0f, 2.0f, 4, VALUES_OSC2_SHAPE, 0 },
  { 401, "osc2.semis", "Semitones", "Oscillator 2", "st", SYNTH_KIND_INT, SYNTH_CURVE_LIN, -48.0f, 48.0f, 0.0f, 0, 0, 0 },
  { 402, "osc2.fine", "Fine", "Oscillator 2", "ct", SYNTH_KIND_FLOAT, SYNTH_CURVE_LIN, -100.0f, 100.0f, 7.0f, 0, 0, 0 },
  { 403, "osc2.width", "Width", "Oscillator 2", "%", SYNTH_KIND_FLOAT, SYNTH_CURVE_LIN, 5.0f, 95.0f, 50.0f, 0, 0, 0 },
  { 404, "osc2.level", "Level", "Oscillator 2", "dB", SYNTH_KIND_FLOAT, SYNTH_CURVE_LIN, -60.0f, 0.0f, -60.0f, 0, 0, "Off" },
  { 500, "sub.level", "Level", "Sub", "dB", SYNTH_KIND_FLOAT, SYNTH_CURVE_LIN, -60.0f, 0.0f, -60.0f, 0, 0, "Off" },
  { 550, "noise.level", "Level", "Noise", "dB", SYNTH_KIND_FLOAT, SYNTH_CURVE_LIN, -60.0f, 0.0f, -60.0f, 0, 0, "Off" },
  { 600, "filter1.type", "Type", "Filter 1", "", SYNTH_KIND_ENUM, SYNTH_CURVE_LIN, 0.0f, 5.0f, 0.0f, 6, VALUES_FILTER1_TYPE, 0 },
  { 601, "filter1.cutoff", "Cutoff", "Filter 1", "Hz", SYNTH_KIND_FLOAT, SYNTH_CURVE_EXP, 20.0f, 20000.0f, 1000.0f, 0, 0, 0 },
  { 602, "filter1.resonance", "Resonance", "Filter 1", "%", SYNTH_KIND_FLOAT, SYNTH_CURVE_LIN, 0.0f, 100.0f, 0.0f, 0, 0, 0 },
  { 603, "filter1.drive", "Drive", "Filter 1", "dB", SYNTH_KIND_FLOAT, SYNTH_CURVE_LIN, 0.0f, 36.0f, 0.0f, 0, 0, 0 },
  { 604, "filter1.keys", "Follows the keys", "Filter 1", "%", SYNTH_KIND_FLOAT, SYNTH_CURVE_LIN, 0.0f, 100.0f, 0.0f, 0, 0, 0 }
};
