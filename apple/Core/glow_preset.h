/* GlowCore, inside – a pack's synthesis preset read as a voice of the engine's own (glow_preset.c).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky). */
#ifndef GLOW_PRESET_H
#define GLOW_PRESET_H
#include <stdint.h>
#include <stddef.h>
#include "include/glowcore.h"

/* The text of a preset of the kind NOISE packs carry for a sound without samples, made a synth voice: the sound's
   record (app/ag_bank.h agb_sound: its filter, envelopes, LFO, sends, eight routes and the macros' names; the name, the
   category and the colours are left 0 for the caller, the gain is 1) and the oscillators' side (agb_synth).
   1, or 0 when nothing of the preset would be heard here (no oscillator and no noise reaches its output). */
int glow_preset_voice(const char *text, size_t n, uint8_t sound[GLOW_SOUND_BYTES], uint8_t synth[GLOW_SYNTH_BYTES]);

#endif
