/* Written by apple/tools/modules.py: not by hand. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "glow_agm.h"
extern const agm_module agm_atelier_drum_chops;
extern const agm_module agm_atelier_eff_aftertone;
extern const agm_module agm_atelier_eff_big_reverb;
extern const agm_face agm_face_atelier_eff_big_reverb;
extern const agm_module agm_atelier_eff_bitcrusher;
extern const agm_module agm_atelier_eff_chorus;
extern const agm_face agm_face_atelier_eff_chorus;
extern const agm_module agm_atelier_eff_compressor;
extern const agm_face agm_face_atelier_eff_compressor;
extern const agm_module agm_atelier_eff_eq;
extern const agm_face agm_face_atelier_eff_eq;
#ifdef DEBUG
extern const agm_module agm_atelier_eff_example;
extern const agm_face agm_face_atelier_eff_example;
#endif
extern const agm_module agm_atelier_eff_filter;
extern const agm_face agm_face_atelier_eff_filter;
extern const agm_module agm_atelier_eff_flanger;
extern const agm_face agm_face_atelier_eff_flanger;
extern const agm_module agm_atelier_eff_grain_delay;
extern const agm_face agm_face_atelier_eff_grain_delay;
extern const agm_module agm_atelier_eff_model_delay;
extern const agm_face agm_face_atelier_eff_model_delay;
extern const agm_module agm_atelier_eff_model_dist;
extern const agm_face agm_face_atelier_eff_model_dist;
extern const agm_module agm_atelier_eff_noise_gate;
extern const agm_face agm_face_atelier_eff_noise_gate;
extern const agm_module agm_atelier_eff_phaser;
extern const agm_face agm_face_atelier_eff_phaser;
extern const agm_module agm_atelier_eff_punch;
extern const agm_module agm_atelier_eff_room_reverb;
extern const agm_face agm_face_atelier_eff_room_reverb;
extern const agm_module agm_atelier_eff_simple_delay;
extern const agm_face agm_face_atelier_eff_simple_delay;
extern const agm_module agm_atelier_eff_simple_dist;
extern const agm_face agm_face_atelier_eff_simple_dist;
extern const agm_module agm_atelier_eff_utility_gain;
extern const agm_face agm_face_atelier_eff_utility_gain;
extern const agm_module agm_atelier_syn_bellows;
extern const agm_module agm_atelier_syn_chordglide;
extern const agm_face agm_face_atelier_syn_chordglide;
#ifdef DEBUG
extern const agm_module agm_atelier_syn_example;
#endif
extern const agm_module agm_atelier_syn_knell;
extern const agm_module agm_atelier_syn_larynx;
extern const agm_module agm_atelier_syn_prism;
extern const agm_module agm_atelier_syn_tine;
extern const agm_module agm_atelier_syn_weft;
extern const agm_face agm_face_atelier_syn_weft;
static const agm_module *const ALL[] = {
  &agm_atelier_drum_chops,
  &agm_atelier_eff_aftertone,
  &agm_atelier_eff_big_reverb,
  &agm_atelier_eff_bitcrusher,
  &agm_atelier_eff_chorus,
  &agm_atelier_eff_compressor,
  &agm_atelier_eff_eq,
#ifdef DEBUG
  &agm_atelier_eff_example,
#endif
  &agm_atelier_eff_filter,
  &agm_atelier_eff_flanger,
  &agm_atelier_eff_grain_delay,
  &agm_atelier_eff_model_delay,
  &agm_atelier_eff_model_dist,
  &agm_atelier_eff_noise_gate,
  &agm_atelier_eff_phaser,
  &agm_atelier_eff_punch,
  &agm_atelier_eff_room_reverb,
  &agm_atelier_eff_simple_delay,
  &agm_atelier_eff_simple_dist,
  &agm_atelier_eff_utility_gain,
  &agm_atelier_syn_bellows,
  &agm_atelier_syn_chordglide,
#ifdef DEBUG
  &agm_atelier_syn_example,
#endif
  &agm_atelier_syn_knell,
  &agm_atelier_syn_larynx,
  &agm_atelier_syn_prism,
  &agm_atelier_syn_tine,
  &agm_atelier_syn_weft,
  0 };   /* (0: the end) */
static const agm_face *const FACES[] = {   /* the face each draws itself, in the same order (0: it draws none) */
  0,
  0,
  &agm_face_atelier_eff_big_reverb,
  0,
  &agm_face_atelier_eff_chorus,
  &agm_face_atelier_eff_compressor,
  &agm_face_atelier_eff_eq,
#ifdef DEBUG
  &agm_face_atelier_eff_example,
#endif
  &agm_face_atelier_eff_filter,
  &agm_face_atelier_eff_flanger,
  &agm_face_atelier_eff_grain_delay,
  &agm_face_atelier_eff_model_delay,
  &agm_face_atelier_eff_model_dist,
  &agm_face_atelier_eff_noise_gate,
  &agm_face_atelier_eff_phaser,
  0,
  &agm_face_atelier_eff_room_reverb,
  &agm_face_atelier_eff_simple_delay,
  &agm_face_atelier_eff_simple_dist,
  &agm_face_atelier_eff_utility_gain,
  0,
  &agm_face_atelier_syn_chordglide,
#ifdef DEBUG
  0,
#endif
  0,
  0,
  0,
  0,
  &agm_face_atelier_syn_weft,
  0 };
int glow_agm_count(void) { return (int)(sizeof ALL / sizeof *ALL) - 1; }
const agm_module *glow_agm_at(int i) { return i >= 0 && i < glow_agm_count() ? ALL[i] : 0; }
const agm_face *glow_agm_face_at(int i) { return i >= 0 && i < glow_agm_count() ? FACES[i] : 0; }
