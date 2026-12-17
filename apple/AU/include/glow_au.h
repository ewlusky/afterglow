/* GlowAU – GlowCore under Apple's audio and MIDI: what runs on the audio thread and on Core MIDI's thread.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * These are the only places where Apple's types meet the engine. They are C (in an Objective-C file, because
 * AURenderEvent is declared for Objective-C only) so that the audio thread never runs Swift: a Swift closure there
 * only passes its arguments on to glow_au_render. */
#ifndef GLOW_AU_H
#define GLOW_AU_H
#include "glowcore.h"
#include <AudioToolbox/AudioToolbox.h>
#include <CoreMIDI/CoreMIDI.h>

#ifdef __cplusplus
extern "C" {
#endif
#pragma clang assume_nonnull begin

/* What an Audio Unit's render block needs. The Audio Unit owns it and changes it only while nothing renders. */
typedef struct glow_au {
  glow *GLOW_NULLABLE g;               /* the engine; null while it is being opened again: silence */
  float *GLOW_NULLABLE l;              /* cap frames each, for a host that hands over no buffers of its own */
  float *GLOW_NULLABLE r;
  uint32_t cap;
} glow_au;

/* Once, from any thread, before the first glow_au_ns: reads the clock's scale. */
void glow_au_setup(void);
/* A host time (mach_absolute_time's ticks: an AudioTimeStamp's mHostTime, a MIDITimeStamp) in nanoseconds, the clock
   glow_render's now_ns and the events' when_ns are on. 0 stays 0 ("now"). No system call. */
uint64_t glow_au_ns(uint64_t host_time);

/* The audio thread: an Audio Unit's render. The host's MIDI events (a legacy MIDI event or a MIDIEventList; cable 1 is
   a pad, where every channel is a finger; any other cable a keyboard) play at their sample offsets, then the engine
   makes the frames. Stereo, 32-bit float, not interleaved. */
OSStatus glow_au_render(const glow_au *k, const AudioTimeStamp *ts, uint32_t frames, AudioBufferList *out,
                        const AURenderEvent *GLOW_NULLABLE events);

/* Core MIDI's thread: what an input port received goes to the engine's port with the time Core MIDI gave it.
   pad: 1 when the source is a pad (every channel a finger), 0 for a keyboard. -> the messages queued. */
int glow_au_midi_in(glow *g, int port, int pad, const MIDIEventList *list);

#pragma clang assume_nonnull end
#ifdef __cplusplus
}
#endif
#endif
