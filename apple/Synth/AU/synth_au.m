/* synth_au.m - SynthCore under Apple's audio (include/synth_au.h says what this is).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * Plain C in an Objective-C file. Nothing here locks, allocates or calls the system. */
#import "synth_au.h"
#include <Block.h>
#include <math.h>

/* how many words a Universal MIDI Packet has, by its type */
static const uint8_t LEN[16] = { 1, 1, 1, 2, 2, 4, 1, 1, 2, 2, 2, 3, 3, 4, 4, 4 };

/* Universal MIDI Packets: MIDI 1.0 channel voice messages as they are, MIDI 2.0 ones with all their bits (the unit asks
   for 1.0, a host's list may hold them all the same); everything else is passed over. */
static void words_in(synth *s, const uint32_t *w, uint32_t n)
{
  for (uint32_t i = 0; i < n; ) {
    const uint32_t x = w[i], type = x >> 28, len = LEN[type];
    if (i + len > n) break;
    if (type == 2) synth_midi(s, (int)((x >> 16) & 0xFF), (int)((x >> 8) & 0x7F), (int)(x & 0x7F));
    else if (type == 4) {
      const uint32_t v = w[i + 1];
      const int ch = (int)((x >> 16) & 15), a = (int)((x >> 8) & 0x7F);
      switch ((x >> 20) & 15) {
      case 0x8: synth_note_off(s, ch, a, (float)(v >> 16) / 65535); break;
      case 0x9: synth_note_on(s, ch, a, (float)(v >> 16) / 65535); break;
      case 0xA: synth_key_press(s, ch, a, (float)(v / 4294967295.0)); break;
      case 0xB: if (a == 74) synth_slide(s, ch, (float)(v / 4294967295.0)); else synth_control(s, ch, a, (int)(v >> 25)); break;
      case 0xD: synth_press(s, ch, (float)(v / 4294967295.0)); break;
      case 0xE: { const double b = (double)v - 2147483648.0; synth_bend(s, ch, (float)(b < 0 ? b / 2147483648.0 : b / 2147483647.0)); } break;
      default: break;
      }
    }
    i += len;
  }
}

static void event_in(synth *s, const AURenderEvent *e)
{
  switch (e->head.eventType) {
  case AURenderEventParameter:
    synth_ramp(s, (uint32_t)e->parameter.parameterAddress, e->parameter.value, 0);
    break;
  case AURenderEventParameterRamp:
    synth_ramp(s, (uint32_t)e->parameter.parameterAddress, e->parameter.value, (int32_t)e->parameter.rampDurationSampleFrames);
    break;
  case AURenderEventMIDI: {
    const AUMIDIEvent *m = &e->MIDI;
    if (m->length >= 1 && (m->data[0] & 0x80) && m->data[0] < 0xF0)
      synth_midi(s, m->data[0], m->length > 1 ? m->data[1] : 0, m->length > 2 ? m->data[2] : 0);
  } break;
  case AURenderEventMIDIEventList: {
    const MIDIEventList *list = &e->MIDIEventsList.eventList;
    const MIDIEventPacket *p = &list->packet[0];
    for (uint32_t i = 0; i < list->numPackets; i++) {
      words_in(s, p->words, p->wordCount);
      p = MIDIEventPacketNext(p);
    }
  } break;
  default: break;
  }
}

void synth_au_hear(const synth_au_hand *who, const MIDIEventList *list)
{
  const MIDIEventPacket *p = &list->packet[0];
  for (uint32_t k = 0; k < list->numPackets; k++) {
    for (uint32_t i = 0; i < p->wordCount; i += LEN[p->words[i] >> 28]) {
      const uint32_t x = p->words[i];
      if (x >> 28 == 2) synth_say(who->s, who->hand, (int)((x >> 16) & 0xFF), (int)((x >> 8) & 0x7F), (int)(x & 0x7F));
    }
    p = MIDIEventPacketNext(p);
  }
}

/* (kept as plain pointers, so that Swift sees a plain struct and the audio thread counts no references) */
static void keep_block(const void **place, const void *block)
{
  const void *was = *place;
  *place = block ? _Block_copy(block) : 0;
  if (was) _Block_release(was);
}
void synth_au_host(synth_au *k, AUHostMusicalContextBlock context, AUHostTransportStateBlock transport)
{
  keep_block(&k->context, (__bridge const void *)context);
  keep_block(&k->transport, (__bridge const void *)transport);
}

static void time_in(const synth_au *k)
{
  if (!k->context) return;
  __unsafe_unretained AUHostMusicalContextBlock ask = (__bridge __unsafe_unretained AUHostMusicalContextBlock)k->context;
  __unsafe_unretained AUHostTransportStateBlock moves = (__bridge __unsafe_unretained AUHostTransportStateBlock)k->transport;
  double bpm = 0, beats = NAN;                                   /* (a beat that no host writes is none) */
  AUHostTransportStateFlags flags = 0;
  const int told = ask(&bpm, 0, 0, &beats, 0, 0);
  if (told && bpm > 0) synth_tempo(k->s, bpm);
  synth_song(k->s, beats, told && moves && moves(&flags, 0, 0, 0) && (flags & AUHostTransportStateMoving) != 0);
}

OSStatus synth_au_render(const synth_au *k, const AudioTimeStamp *ts, uint32_t frames, AudioBufferList *out,
                         const AURenderEvent *events)
{
  float *l = out->mNumberBuffers > 0 ? (float *)out->mBuffers[0].mData : 0;
  float *r = out->mNumberBuffers > 1 ? (float *)out->mBuffers[1].mData : 0;
  if (!l || !r) {                                     /* the host left a buffer to us */
    if (!k->l || !k->r || frames > k->cap) return kAudioUnitErr_TooManyFramesToProcess;
    if (!l) l = k->l;
    if (!r) r = k->r;
  }
  time_in(k);
  const int64_t t0 = (ts->mFlags & kAudioTimeStampSampleTimeValid) ? (int64_t)ts->mSampleTime : 0;
  int64_t at = 0;
  for (const AURenderEvent *e = events; e; e = e->head.next) {
    /* an event at AUEventSampleTimeImmediate + n is n frames into this buffer, whatever the time stamp says */
    const int64_t when = e->head.eventSampleTime;
    int64_t off = when >= (int64_t)AUEventSampleTimeImmediate && when < (int64_t)AUEventSampleTimeImmediate + (1 << 30)
                  ? when - (int64_t)AUEventSampleTimeImmediate : when - t0;
    if (off > (int64_t)frames) off = (int64_t)frames;
    if (off > at) { synth_render(k->s, l + at, r + at, (int32_t)(off - at)); at = off; }
    event_in(k->s, e);
  }
  if (at < (int64_t)frames) synth_render(k->s, l + at, r + at, (int32_t)((int64_t)frames - at));
  for (UInt32 b = 0; b < out->mNumberBuffers; b++) {
    if (!out->mBuffers[b].mData) out->mBuffers[b].mData = b == 0 ? l : r;
    out->mBuffers[b].mDataByteSize = frames * (UInt32)sizeof(float);
  }
  return noErr;
}
