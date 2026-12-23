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
#include "synth_wave.h"
#include "synth_mod.h"
#include "synth_fx.h"

#define MAXV 16                 /* the most notes at once (play.voices ends here) */
#define LEAVING 8               /* and so many more that are on their way out */
#define VOICES (MAXV + LEAVING)

/* A voice is worked out at twice the host's rate, all voices together are brought down once (synth_down.h): what folds
   back in an oscillator or a driven filter has an octave to do it in that nobody hears. A host that runs at
   88.2 kHz or more has that octave already. */
#define OVER_BELOW 80000
#define OVER 2                  /* the most samples a voice makes for a frame */

#define CHANNELS (16 * SYNTH_HANDS)
#define SAID 1024               /* a power of two */

/* HELD: the key is down. KEPT: it is up, the pedal keeps the note. FREED: let go, in its release. LEFT: stolen, fading */
enum { V_NONE, V_HELD, V_KEPT, V_FREED, V_LEFT };

/* What must not jump when a knob does: it goes to a new value like a capacitor of 10 ms, in a straight line through each
   SYNTH_GRID. now: where it stood when this SYNTH_GRID began; d: how it moves, a frame. */
enum { G_LEFT, G_RIGHT, G_OSC1, G_OSC2, G_SUB, G_NOISE, G_WIDTH1, G_WIDTH2, G_MORPH1, G_MORPH2, G_CUTOFF, G_RESONANCE, G_DRIVE, G_KEYS,
       G_PHASE1, G_PHASE2, G_MACRO1, G_MACRO2, G_MACRO3, G_MACRO4, GLIDES };
typedef struct { double now, d; } glide;

/* what a hand moves in steps, smoothed: one-sided, and of the two that rest in the middle two-sided too */
enum { T_PRESS, T_SLIDE, T_SLIDE_2, T_LIFT, T_LIFT_2, T_BEND, T_WHEEL, TOUCHES };

enum { OSC1, OSC2, SUB, OSCS };
typedef struct {
  int state, ch, key, stage;
  uint32_t born;                /* which note of the synth's this is: the lowest is the oldest */
  osc o[OSCS];
  double sine[2], dsine[2];     /* how high a sine of oscillator 1 and 2 stands (osc_tilt) and how that moves, a sample */
  double octave[2], doctave[2]; /* the logarithm of their pitch in hertz, for a wave that has other forms for other notes */
  float tone[2 * CLEAN_LAG];    /* the last samples of the oscillators, for TILT and CLEAN */
  uint32_t dice;                /* the noise */
  filt f[2];                    /* the filter, and the one of another type that is on its way out */
  double g, dg;                 /* its cutoff (filt_tan) and how that moves, a sample */
  double y;                     /* the envelope */
  float level;                  /* what the strike made of it */
  float fade;                   /* 1, going to 0 once it is LEFT */
  float own;                    /* the finger's bend in semitones when it was lifted: a later bend is another note's */
  float own_press, own_slide;   /* and its press and slide */
  /* its modulation, each as it is at the end of this SYNTH_GRID */
  int fresh;                    /* struck, and no sound made yet */
  float strike, lift;           /* 0..1, the strike after its curve; lift: under 0 until the finger is */
  int64_t age;                  /* frames since it was struck */
  double amp;                   /* the amp's envelope */
  env e2;
  uint64_t lfo[2];              /* where its LFOs stand */
  int strayed;                  /* a bit for each LFO that is Free and that a finger has moved off the common clock */
  double touch[TOUCHES];
  double sum[SYNTH_TARGETS];    /* what all routes add to each target */
  glide m[SYNTH_TARGETS];       /* the targets that stand in s->g for all voices, for this one, while a route is on them */
  glide side[2];                /* the voice's own level, left and right */
  filt_set fs[2];
} voice;

typedef struct {
  float bend, press, slide;     /* kept for a channel with no note too: a note starts from where its finger is */
  float wheel;
  int pedal, rpn;               /* rpn: which one the next data entry is for, -1 none */
  int rpn_msb, rpn_lsb;
} channel;

/* One of the SYNTH_ROUTES places as it is heard. wire: its route but for the depth (what is asked for stands in s->wish;
   0: none); fade: 0..FADES, it goes down before another route takes the place; deep: depth and fade, in the units the
   target is worked out in. */
typedef struct { uint32_t wire; int from, by, to, from_two, by_two, fade; double depth, deep; } place;

/* now: what it wrote into "set" last. When something else stands there, somebody has set the parameter since. */
typedef struct { float from, to, now; int64_t start; int32_t frames; int on; } ramp;

struct synth {
  double rate, vrate;           /* the host's, and what the voices run at: */
  int over;                     /* so many times as much */
  /* anyone's side: the parameters as they were last set. "changes" counts every setting; a whole patch adds one to
     "laying" while it is written and to "patches" when it begins, so that the audio thread can tell it saw half */
  _Atomic float set[SYNTH_PARAMS];
  _Atomic uint64_t route[SYNTH_ROUTES];         /* the wire below, the depth's bits above */
  _Atomic uint32_t changes, patches, laying;
  _Atomic int hush;
  /* what synth_say said and synth_render has not heard yet, a word each (0: nothing stands there); hushed: up to where
     the last synth_hush forgets them */
  _Atomic uint32_t said[SAID], said_to, said_from, hushed;
  _Atomic uint64_t s_frames, s_notes, s_cut;
  _Atomic int s_voices;
  _Atomic float s_peak;
  /* what the hands do, for synth_played_read */
  _Atomic uint32_t s_keys[4];
  _Atomic int s_key;
  _Atomic float s_strike, s_press, s_slide, s_bend, s_wheel;
  /* the audio thread's side */
  float p[SYNTH_PARAMS];        /* the parameters as they are heard */
  uint32_t seen;                /* "changes" when they were taken */
  ramp ramps[SYNTH_PARAMS];
  int ramping;
  int64_t clock;                /* frames since it was silenced */
  int at;                       /* frames into this SYNTH_GRID */
  int fingers[SYNTH_HANDS];     /* of each hand: channels 1 to this one are one finger each (MPE); 0: every channel is a keyboard */
  int plain;                    /* so many hands have no fingers */
  uint32_t born;
  channel ch[CHANNELS];
  voice v[VOICES];
  /* worked out from p */
  double k_attack, k_decay, k_release, sustain;
  env_set amp, env2;
  float fade_step;
  double k_glide, k_still;
  double ratio[2];              /* oscillator 1 and 2 against the note */
  const wave_set *waves;
  double low_rate;              /* so many octaves too slow are the voices for the forms' overtones: at a host under 44.1 kHz */
  glide g[GLIDES];
  int type, was, turning;       /* the filter's type; the one before it, for so many SYNTH_GRIDs more */
  int turned;                   /* it is another one from this SYNTH_GRID on */
  filt_set f[2];                /* what the voices' two filters share */
  /* modulation. A bit for each target: a route is on it in this SYNTH_GRID; was in the one before. A bit for each source:
     a route listens to it. */
  uint64_t wish[SYNTH_ROUTES];
  place places[SYNTH_ROUTES];
  uint32_t busy, was_busy, listen;
  int stray;                    /* a bit for each LFO whose rate is moved by something that is not the same for all */
  double scale[SYNTH_TARGETS], low[SYNTH_TARGETS], high[SYNTH_TARGETS];   /* a unit of the target's, and its limits, as they are worked out */
  uint64_t clocks[2], pace[2];  /* the LFOs' common clocks: where they stood when this SYNTH_GRID began, and how far a frame takes them */
  double wheel, wheel_to;       /* the one that all hands with fingers share: smoothed, and where it was moved to */
  down down[2];                 /* left, right: the way to the host's rate */
  int ringing;                  /* there is a note, or something left of one in there */
  /* the effects behind all that */
  synth_fx fx;
  _Atomic float bpm;            /* the host's */
  double last[SYNTH_SOURCES][2];  /* what the sources were for the note the effects listened to last, */
  uint32_t listened, looked;    /* which that was, and "born" when they looked */
};

/* the audio thread: the next word that synth_say left, or 0 */
uint32_t synth_next_said(synth *s);
#endif
