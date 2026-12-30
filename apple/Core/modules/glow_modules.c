/* Written by apple/tools/modules.py: not by hand. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "glow_agm.h"
extern const agm_module agm_atelier_drum_chops;
extern const agm_module agm_atelier_eff_punch;
extern const agm_module agm_atelier_syn_bellows;
#ifdef DEBUG
extern const agm_module agm_atelier_syn_example;
#endif
extern const agm_module agm_atelier_syn_knell;
extern const agm_module agm_atelier_syn_prism;
static const agm_module *const ALL[] = {
  &agm_atelier_drum_chops,
  &agm_atelier_eff_punch,
  &agm_atelier_syn_bellows,
#ifdef DEBUG
  &agm_atelier_syn_example,
#endif
  &agm_atelier_syn_knell,
  &agm_atelier_syn_prism,
  0 };   /* (0: the end) */
int glow_agm_count(void) { return (int)(sizeof ALL / sizeof *ALL) - 1; }
const agm_module *glow_agm_at(int i) { return i >= 0 && i < glow_agm_count() ? ALL[i] : 0; }
