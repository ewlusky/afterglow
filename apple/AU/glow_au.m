/* GlowAU – GlowCore under Apple's audio and MIDI (include/glow_au.h says what this is).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * Plain C in an Objective-C file. Nothing on the audio thread or Core MIDI's thread locks, allocates or calls the
 * system; glow_au_send and glow_au_received, on the screens' thread, hand a message to Core MIDI. */
#import "glow_au.h"
#include <mach/mach_time.h>
#include <stdatomic.h>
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

/* ---- how hard the engine works: the time a render took, as a part of the time its frames last -------------------- */
static _Atomic float load_now, load_worst;
static _Atomic uint32_t load_late;
static void load_took(uint64_t from, uint32_t frames, double rate)
{
  if (!timebase.denom || !frames || !(rate > 0)) return;
  const float x = (float)((double)glow_au_ns(mach_absolute_time() - from) * 1e-9 * rate / frames);
  const float n = atomic_load_explicit(&load_now, memory_order_relaxed);
  atomic_store_explicit(&load_now, n + (x - n) * 0.02f, memory_order_relaxed);
  if (x > atomic_load_explicit(&load_worst, memory_order_relaxed)) atomic_store_explicit(&load_worst, x, memory_order_relaxed);
  if (x > 1) atomic_fetch_add_explicit(&load_late, 1, memory_order_relaxed);
}
float glow_au_load(float *worst)
{
  const float w = atomic_exchange_explicit(&load_worst, 0, memory_order_relaxed);
  if (worst) *worst = w;
  return atomic_load_explicit(&load_now, memory_order_relaxed);
}
uint32_t glow_au_late(void) { return atomic_load_explicit(&load_late, memory_order_relaxed); }

/* ---- where a MIDI message goes: the host's own list for the next block, or a port's queue ---------------------- */
typedef struct {
  glow *g;                             /* (null: notes are passed over) */
  int host;                            /* 1: glow_render_midi at offset; 0: glow_midi on port at when */
  int port, from, pad;                 /* from: the source's own number, 0 none */
  int32_t offset;
  uint64_t when;
  int sent;
  glow_sx *sx;                         /* where SysEx is put together, or null */
} sink_t;

static void sink_put(sink_t *s, int status, int d1, int d2)
{
  if (!s->g) return;
  if (s->host) { glow_render_midi(s->g, s->offset, s->pad, status, d1, d2); s->sent++; }
  else s->sent += glow_midi_from(s->g, s->port, s->from, s->when, s->pad, status, d1, d2);
}

/* Universal MIDI Packets: MIDI 1.0 channel voice messages as they are; MIDI 2.0 ones brought down to 7 bits (a port
   opened for MIDI 1.0 never gets those, a host's list may hold them); SysEx to where it is put together, if anywhere;
   everything else is passed over. */
static void sink_words(sink_t *s, const uint32_t *w, uint32_t n)
{
  static const uint8_t LEN[16] = { 1, 1, 1, 2, 2, 4, 1, 1, 2, 2, 2, 3, 3, 4, 4, 4 };
  for (uint32_t i = 0; i < n; ) {
    const uint32_t x = w[i], type = x >> 28, len = LEN[type];
    if (i + len > n) break;
    if (type == 2) sink_put(s, (int)((x >> 16) & 0xFF), (int)((x >> 8) & 0x7F), (int)(x & 0x7F));
    else if (type == 3) { if (s->sx) glow_sx_ump(s->sx, x, w[i + 1]); }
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
  sink_t s = { g, 0, port, 0, pad != 0, 0, 0, 0, 0 };
  sink_list(&s, list, 1);
  return s.sent;
}

int glow_au_source_in(const glow_au_source *src, const MIDIEventList *list)
{
  sink_t s = { src->g, 0, src->port, src->from, src->pad != 0, 0, 0, 0, src->sx };
  sink_list(&s, list, 1);
  return s.sent;
}

/* ---- SysEx out: a whole message as Universal MIDI Packets in one event list ------------------------------------- */
#define SX_WORDS ((GLOW_SX_MAX / 6 + 1) * 2)
/* (room for every piece of the longest message in a packet of its own, should Core MIDI not put them together: a
   packet is its time, its length and its two words) */
typedef union {
  MIDIEventList list;
  uint8_t room[sizeof(MIDIEventList) + (SX_WORDS / 2) * (sizeof(MIDITimeStamp) + 3 * sizeof(UInt32))];
} sx_list_t;

static const MIDIEventList *sx_list(sx_list_t *u, const uint8_t *msg, int n)
{
  uint32_t words[SX_WORDS];
  const int nw = glow_sx_words(msg, n, 0, words, SX_WORDS);
  if (!nw) return 0;
  MIDIEventPacket *p = MIDIEventListInit(&u->list, kMIDIProtocol_1_0);
  for (int at = 0; at < nw && p; at += 2) p = MIDIEventListAdd(&u->list, sizeof *u, p, 0, 2, words + at);
  return p ? &u->list : 0;
}

OSStatus glow_au_send(MIDIPortRef port, MIDIEndpointRef dest, const uint8_t *msg, int n)
{
  sx_list_t u;
  const MIDIEventList *list = sx_list(&u, msg, n);
  return list ? MIDISendEventList(port, dest, list) : kAudio_ParamError;
}

OSStatus glow_au_received(MIDIEndpointRef source, const uint8_t *msg, int n)
{
  sx_list_t u;
  const MIDIEventList *list = sx_list(&u, msg, n);
  return list ? MIDIReceivedEventList(source, list) : kAudio_ParamError;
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
      /* an event at AUEventSampleTimeImmediate + n is n frames into this buffer, whatever the time stamp says */
      const int64_t at = e->head.eventSampleTime;
      int64_t off = at >= (int64_t)AUEventSampleTimeImmediate && at < (int64_t)AUEventSampleTimeImmediate + (1 << 30)
                    ? at - (int64_t)AUEventSampleTimeImmediate : at - t0;
      if (off < 0) off = 0;
      if (off >= (int64_t)frames) off = (int64_t)frames - 1;
      if (e->head.eventType == AURenderEventMIDI) {
        const AUMIDIEvent *m = &e->MIDI;
        if (m->length >= 1 && (m->data[0] & 0x80) && m->data[0] < 0xF0)
          glow_render_midi(g, (int32_t)off, m->cable == 1, m->data[0], m->length > 1 ? m->data[1] : 0, m->length > 2 ? m->data[2] : 0);
      } else if (e->head.eventType == AURenderEventMIDIEventList) {
        sink_t s = { g, 1, 0, 0, e->MIDIEventsList.cable == 1, (int32_t)off, 0, 0, 0 };
        sink_list(&s, &e->MIDIEventsList.eventList, 0);
      }
    }
    const uint64_t began = mach_absolute_time();
    glow_render(g, l, r, (int32_t)frames, (ts->mFlags & kAudioTimeStampHostTimeValid) ? glow_au_ns(ts->mHostTime) : 0);
    load_took(began, frames, glow_rate(g));
  }
  for (UInt32 b = 0; b < out->mNumberBuffers; b++) {
    if (!out->mBuffers[b].mData) out->mBuffers[b].mData = b == 0 ? l : r;
    out->mBuffers[b].mDataByteSize = frames * (UInt32)sizeof(float);
  }
  return noErr;
}
