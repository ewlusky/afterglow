/* synth_au.h - SynthCore under Apple's audio: an Audio Unit's render, in C.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * The only place where Apple's types meet the synth. C in an Objective-C file, because AURenderEvent is declared for
 * Objective-C only; the Swift closure an Audio Unit has to give only passes its arguments on to synth_au_render. */
#ifndef SYNTH_AU_H
#define SYNTH_AU_H
#include "synthcore.h"
#include <AudioToolbox/AudioToolbox.h>

#ifdef __cplusplus
extern "C" {
#endif
#pragma clang assume_nonnull begin

/* What the render needs. The Audio Unit owns it and changes it only while nothing renders. */
typedef struct synth_au {
  synth *s;
  float *_Nullable l;                  /* cap frames each, for a host that hands over no buffers of its own */
  float *_Nullable r;
  uint32_t cap;
} synth_au;

/* The audio thread. Every event of the host's list (notes and controllers, old MIDI or an event list; a parameter, at
   once or on its way) is heard on its own frame. Stereo, 32-bit float, not interleaved. */
OSStatus synth_au_render(const synth_au *k, const AudioTimeStamp *ts, uint32_t frames, AudioBufferList *out,
                         const AURenderEvent *_Nullable events);

#pragma clang assume_nonnull end
#ifdef __cplusplus
}
#endif
#endif
