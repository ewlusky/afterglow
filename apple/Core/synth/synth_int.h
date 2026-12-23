/* synth_int.h - SynthCore's own side: what a synth is made of.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#ifndef SYNTH_INT_H
#define SYNTH_INT_H
#include "include/synthcore.h"
#include <stdatomic.h>
#include <string.h>
#include "synth_table.inc"

#define MAXV 16                 /* the most notes at once (play.voices ends here) */
#define LEAVING 8               /* and so many more that are on their way out */
#define VOICES (MAXV + LEAVING)

/* HELD: the key is down. KEPT: it is up, the pedal keeps the note. FREED: let go, in its release. LEFT: stolen, fading */
enum { V_NONE, V_HELD, V_KEPT, V_FREED, V_LEFT };
enum { E_ATTACK, E_DECAY, E_RELEASE };

typedef struct {
  int state, ch, key, stage;
  uint32_t born;                /* which note of the synth's this is: the lowest is the oldest */
  uint32_t phase;               /* of 2^32 to a turn */
  double step, dstep;           /* what the phase moves by, and how that changes, a frame */
  double y;                     /* the envelope */
  float level;                  /* what the strike made of it */
  float fade;                   /* 1, going to 0 once it is LEFT */
  float own;                    /* the finger's bend in semitones when it was lifted: a later bend is another note's */
} voice;

typedef struct {
  float bend, press, slide;     /* kept for a channel with no note too: a note starts from where its finger is */
  int pedal, rpn;               /* rpn: which one the next data entry is for, -1 none */
  int rpn_msb, rpn_lsb;
} channel;

/* now: what it wrote into "set" last. When something else stands there, somebody has set the parameter since. */
typedef struct { float from, to, now; int64_t start; int32_t frames; int on; } ramp;

struct synth {
  double rate;
  /* anyone's side: the parameters as they were last set. "changes" counts every setting; a whole patch adds one to
     "laying" while it is written and to "patches" when it begins, so that the audio thread can tell it saw half */
  _Atomic float set[SYNTH_PARAMS];
  _Atomic uint32_t changes, patches, laying;
  _Atomic int hush;
  _Atomic uint64_t s_frames, s_notes, s_cut;
  _Atomic int s_voices;
  _Atomic float s_peak;
  /* the audio thread's side */
  float p[SYNTH_PARAMS];        /* the parameters as they are heard */
  uint32_t seen;                /* "changes" when they were taken */
  ramp ramps[SYNTH_PARAMS];
  int ramping;
  int64_t clock;                /* frames since it was silenced */
  int at;                       /* frames into this SYNTH_GRID */
  int fingers;                  /* channels 1 to this one are one finger each (MPE); 0: every channel is a keyboard */
  uint32_t born;
  channel ch[16];
  voice v[VOICES];
  /* worked out from p */
  double k_attack, k_decay, k_release, sustain;
  float fade_step;
  float gain[2], dgain[2];      /* left, right: where the master stands and how it moves, a frame */
};
#endif
