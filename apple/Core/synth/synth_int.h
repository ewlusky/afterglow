/* synth_int.h - SynthCore's own side: what a synth is made of.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#ifndef SYNTH_INT_H
#define SYNTH_INT_H
#include "include/synthcore.h"
#include <stdatomic.h>
#include <string.h>
#include "synth_table.inc"
#include "synth_osc.h"
#include "synth_down.h"
#include "synth_filt.h"

#define MAXV 16                 /* the most notes at once (play.voices ends here) */
#define LEAVING 8               /* and so many more that are on their way out */
#define VOICES (MAXV + LEAVING)

/* A voice is worked out at twice the host's rate, all voices together are brought down once (synth_down.h): what folds
   back in an oscillator or a driven filter has an octave to do it in that nobody hears. A host that runs at
   88.2 kHz or more has that octave already. */
#define OVER_BELOW 80000
#define OVER 2                  /* the most samples a voice makes for a frame */

/* HELD: the key is down. KEPT: it is up, the pedal keeps the note. FREED: let go, in its release. LEFT: stolen, fading */
enum { V_NONE, V_HELD, V_KEPT, V_FREED, V_LEFT };
enum { E_ATTACK, E_DECAY, E_RELEASE };

enum { OSC1, OSC2, SUB, OSCS };
typedef struct {
  int state, ch, key, stage;
  uint32_t born;                /* which note of the synth's this is: the lowest is the oldest */
  osc o[OSCS];
  double sine[2], dsine[2];     /* how high a sine of oscillator 1 and 2 stands (osc_tilt) and how that moves, a sample */
  float tone[2 * CLEAN_LAG];    /* the last samples of the oscillators, for TILT and CLEAN */
  uint32_t dice;                /* the noise */
  filt f[2];                    /* the filter, and the one of another type that is on its way out */
  double g, dg;                 /* its cutoff (filt_tan) and how that moves, a sample */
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

/* What must not jump when a knob does: it goes to a new value like a capacitor of 10 ms, in a straight line through each
   SYNTH_GRID. now: where it stood when this SYNTH_GRID began; d: how it moves, a frame. */
enum { G_LEFT, G_RIGHT, G_OSC1, G_OSC2, G_SUB, G_NOISE, G_WIDTH1, G_WIDTH2, G_CUTOFF, G_RESONANCE, G_DRIVE, G_KEYS, GLIDES };
typedef struct { double now, d; } glide;

/* now: what it wrote into "set" last. When something else stands there, somebody has set the parameter since. */
typedef struct { float from, to, now; int64_t start; int32_t frames; int on; } ramp;

struct synth {
  double rate, vrate;           /* the host's, and what the voices run at: */
  int over;                     /* so many times as much */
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
  double k_glide, k_still;
  double ratio[2];              /* oscillator 1 and 2 against the note */
  glide g[GLIDES];
  int type, was, turning;       /* the filter's type; the one before it, for so many SYNTH_GRIDs more */
  filt_set f[2];                /* what the voices' two filters share */
  down down[2];                 /* left, right: the way to the host's rate */
  int ringing;                  /* there is a note, or something left of one in there */
};
#endif
