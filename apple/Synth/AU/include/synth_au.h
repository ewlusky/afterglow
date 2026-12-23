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
  const void *_Nullable context;       /* the host's blocks that know its tempo and beat, and whether it runs: synth_au_host's */
  const void *_Nullable transport;
} synth_au;

/* While nothing renders: whom to ask from now on for the tempo and the beat (an Audio Unit's musicalContextBlock), and for
   whether the song runs (its transportStateBlock), or nobody. A host that does not say has 120 beats a minute, and no song. */
void synth_au_host(synth_au *k, AUHostMusicalContextBlock _Nullable context, AUHostTransportStateBlock _Nullable transport);

/* An instrument of the app's own: whose notes they are (synthcore.h: hands). What a connection of Core MIDI's is given, so it
   stays where it is as long as anything may still come of that connection. */
typedef struct synth_au_hand {
  synth *s;
  int32_t hand;
} synth_au_hand;
/* Core MIDI's thread, several at once if it likes: what an instrument sent is said to the synth, to be heard from its next
   render on. The port is one of MIDI 1.0's: Core MIDI itself makes that of what an instrument of MIDI 2.0 sends. */
void synth_au_hear(const synth_au_hand *who, const MIDIEventList *list);

/* The audio thread. Every event of the host's list (notes and controllers, old MIDI or an event list; a parameter, at
   once or on its way) is heard on its own frame; the tempo and the song's place are asked for once, at the start. Stereo, 32-bit float, not interleaved. */
OSStatus synth_au_render(const synth_au *k, const AudioTimeStamp *ts, uint32_t frames, AudioBufferList *out,
                         const AURenderEvent *_Nullable events);

#pragma clang assume_nonnull end
#ifdef __cplusplus
}
#endif
#endif
