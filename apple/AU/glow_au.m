/* GlowAU – GlowCore under Apple's audio and MIDI (include/glow_au.h says what this is).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * Plain C in an Objective-C file. Nothing here locks, allocates or calls the system. */
#import "glow_au.h"
#include <mach/mach_time.h>
#include <string.h>

static mach_timebase_info_data_t timebase;

void glow_au_setup(void)
{
  if (!timebase.denom) { mach_timebase_info_data_t tb; mach_timebase_info(&tb); timebase = tb; }
}

uint64_t glow_au_ns(uint64_t host_time)
{
  if (!host_time || !timebase.denom) return 0;
  return (uint64_t)(((__uint128_t)host_time * timebase.numer) / timebase.denom);
}

/* ---- where a MIDI message goes: the host's own list for the next block, or a port's queue ---------------------- */
typedef struct {
  glow *g;
  int host;                            /* 1: glow_render_midi at offset; 0: glow_midi on port at when */
  int port, pad;
  int32_t offset;
  uint64_t when;
  int sent;
} sink_t;

static void sink_put(sink_t *s, int status, int d1, int d2)
{
  if (s->host) { glow_render_midi(s->g, s->offset, s->pad, status, d1, d2); s->sent++; }
  else s->sent += glow_midi(s->g, s->port, s->when, s->pad, status, d1, d2);
}

/* Universal MIDI Packets: MIDI 1.0 channel voice messages as they are; MIDI 2.0 ones brought down to 7 bits (a port
   opened for MIDI 1.0 never gets those, a host's list may hold them); everything else is passed over. */
static void sink_words(sink_t *s, const uint32_t *w, uint32_t n)
{
  static const uint8_t LEN[16] = { 1, 1, 1, 2, 2, 4, 1, 1, 2, 2, 2, 3, 3, 4, 4, 4 };
  for (uint32_t i = 0; i < n; ) {
    const uint32_t x = w[i], type = x >> 28, len = LEN[type];
    if (i + len > n) break;
    if (type == 2) sink_put(s, (int)((x >> 16) & 0xFF), (int)((x >> 8) & 0x7F), (int)(x & 0x7F));
    else if (type == 4) {
      const int status = (int)((x >> 16) & 0xFF), a = (int)((x >> 8) & 0x7F);
      const uint32_t v = w[i + 1];
      switch (status & 0xF0) {
      case 0x80: sink_put(s, status, a, (int)(v >> 25)); break;
      case 0x90: { int vel = (int)(v >> 25); sink_put(s, status, a, vel ? vel : 1); } break;
      case 0xA0: case 0xB0: sink_put(s, status, a, (int)(v >> 25)); break;
      case 0xC0: sink_put(s, status, (int)((v >> 24) & 0x7F), 0); break;
      case 0xD0: sink_put(s, status, (int)(v >> 25), 0); break;
      case 0xE0: sink_put(s, status, (int)((v >> 18) & 0x7F), (int)(v >> 25)); break;
      default: break;
      }
    }
    i += len;
  }
}

static void sink_list(sink_t *s, const MIDIEventList *list, int stamped)
{
  const MIDIEventPacket *p = &list->packet[0];
  for (uint32_t i = 0; i < list->numPackets; i++) {
    if (stamped) s->when = glow_au_ns(p->timeStamp);
    sink_words(s, p->words, p->wordCount);
    p = MIDIEventPacketNext(p);
  }
}

int glow_au_midi_in(glow *g, int port, int pad, const MIDIEventList *list)
{
  sink_t s = { g, 0, port, pad != 0, 0, 0, 0 };
  sink_list(&s, list, 1);
  return s.sent;
}

OSStatus glow_au_render(const glow_au *k, const AudioTimeStamp *ts, uint32_t frames, AudioBufferList *out,
                        const AURenderEvent *events)
{
  float *l = out->mNumberBuffers > 0 ? (float *)out->mBuffers[0].mData : 0;
  float *r = out->mNumberBuffers > 1 ? (float *)out->mBuffers[1].mData : 0;
  if (!l || !r) {                                     /* the host left a buffer to us */
    if (!k->l || !k->r || frames > k->cap) return kAudioUnitErr_TooManyFramesToProcess;
    if (!l) l = k->l;
    if (!r) r = k->r;
  }
  glow *g = k->g;
  if (!g || !frames) {
    memset(l, 0, frames * sizeof(float)); memset(r, 0, frames * sizeof(float));
  } else {
    const int64_t t0 = (ts->mFlags & kAudioTimeStampSampleTimeValid) ? (int64_t)ts->mSampleTime : 0;
    for (const AURenderEvent *e = events; e; e = e->head.next) {
      int64_t off = e->head.eventSampleTime - t0;
      if (off < 0) off = 0;
      if (off >= (int64_t)frames) off = (int64_t)frames - 1;
      if (e->head.eventType == AURenderEventMIDI) {
        const AUMIDIEvent *m = &e->MIDI;
        if (m->length >= 1 && (m->data[0] & 0x80) && m->data[0] < 0xF0)
          glow_render_midi(g, (int32_t)off, m->cable == 1, m->data[0], m->length > 1 ? m->data[1] : 0, m->length > 2 ? m->data[2] : 0);
      } else if (e->head.eventType == AURenderEventMIDIEventList) {
        sink_t s = { g, 1, 0, e->MIDIEventsList.cable == 1, (int32_t)off, 0, 0 };
        sink_list(&s, &e->MIDIEventsList.eventList, 0);
      }
    }
    glow_render(g, l, r, (int32_t)frames, (ts->mFlags & kAudioTimeStampHostTimeValid) ? glow_au_ns(ts->mHostTime) : 0);
  }
  for (UInt32 b = 0; b < out->mNumberBuffers; b++) {
    if (!out->mBuffers[b].mData) out->mBuffers[b].mData = b == 0 ? l : r;
    out->mBuffers[b].mDataByteSize = frames * (UInt32)sizeof(float);
  }
  return noErr;
}
