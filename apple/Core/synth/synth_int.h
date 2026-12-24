/* synth_int.h - SynthCore's own side: what a synth is made of.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#ifndef SYNTH_INT_H
#define SYNTH_INT_H
#include "include/synthcore.h"
#include <stdatomic.h>
#include <string.h>
#include "synth_params.inc"
#include "synth_osc.h"
#include "synth_down.h"
#include "synth_filt.h"
#include "synth_wave.h"
#include "synth_many.h"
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
#define HOLDS 32                /* so many keys that are down are remembered, for one note at a time */
#define SAID 1024               /* a power of two */

/* HELD: the key is down. KEPT: it is up, the pedal keeps the note. FREED: let go, in its release. LEFT: stolen, fading */
enum { V_NONE, V_HELD, V_KEPT, V_FREED, V_LEFT };

/* What must not jump when a knob does: it goes to a new value like a capacitor of 10 ms, in a straight line through each
   SYNTH_GRID. now: where it stood when this SYNTH_GRID began; d: how it moves, a frame. */
enum { G_LEFT, G_RIGHT, G_OSC1, G_OSC2, G_SUB, G_NOISE, G_WIDTH1, G_WIDTH2, G_MORPH1, G_MORPH2, G_SPREAD1, G_SPREAD2, G_CUTOFF, G_RESONANCE, G_DRIVE, G_KEYS,
       G_PHASE1, G_PHASE2, G_MACRO1, G_MACRO2, G_MACRO3, G_MACRO4, GLIDES };
typedef struct { double now, d; } glide;

/* what a hand moves in steps, smoothed: one-sided, and of the two that rest in the middle two-sided too */
enum { T_PRESS, T_SLIDE, T_SLIDE_2, T_LIFT, T_LIFT_2, T_BEND, T_WHEEL, TOUCHES };

/* One of the copies of an oscillator. sine: how high a sine of its pitch stands (osc_tilt); off: how far it is from the note,
   in octaves; and how those move, a sample. */
typedef struct { osc o; double sine, dsine, off, doff; } copy;

enum { OSC1, OSC2, SUB, OSCS };
typedef struct {
  int state, ch, key, stage;
  uint32_t born;                /* which note of the synth's this is: the lowest is the oldest */
  copy o[2][COPIES];
  int copies[2];                /* so many of them are going */
  int wide;                     /* its left and its right are not the same any more (it stays so until it ends) */
  osc sub;
  double octave[2], doctave[2]; /* the logarithm of their pitch in hertz, for a wave that has other forms for other notes */
  float tone[2][2 * CLEAN_LAG]; /* the last samples of the oscillators, left and right, for TILT and CLEAN */
  uint32_t dice;                /* the noise */
  filt f[2][2];                 /* the filter, and the one of another type that is on its way out; each left and right */
  double g, dg;                 /* its cutoff (filt_tan) and how that moves, a sample */
  double y;                     /* the envelope */
  float level;                  /* what the strike made of it */
  float fade;                   /* 1, going to 0 once it is LEFT */
  float own;                    /* the finger's bend in semitones when it was lifted: a later bend is another note's */
  float own_press, own_slide;   /* and its press and slide */
  float key_press;              /* what its key said of itself, if the keyboard has keys that do */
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
  int64_t came;                 /* since when keys, or the pedal, have held it without a break (s->clock) */
  /* its glide: it began so many semitones from its key, then, for so many frames; and where it stands at the end of this
     SYNTH_GRID */
  double far, over, slid;
  int64_t since;
  /* one voice for one key after another: for so many SYNTH_GRIDs more it goes over from what the key before it was, to what
     this one is; which of HANDED do, what those were, and its level on the way */
  int handing;
  uint32_t handed;
  double was[SYNTH_SOURCES][2], was_level;
  glide loud;
} voice;

typedef struct { int ch, key; float strike, press; } hold;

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

/* What the voices share of an oscillator's unison: how loud each copy is on both sides (way: half way there), and where it
   lies when this SYNTH_GRID is over (1: Spread). many: so many can be heard; alone: there is one, as if there were no
   unison; wide: left and right differ, or will. */
typedef struct { int many, alone, wide; glide g[COPIES][2]; double way[COPIES][2], off[COPIES]; } unison;

/* a wave of a person's own (include/synth_table.h) */
struct synth_table {
  wave w;                       /* as the voices read it, */
  float *rows;
  int forms, size;              /* and as it is kept */
  int16_t *kept;
  double note, at[256], hz[256];/* out of a sound: its note, and where each form comes from (seconds), with its pitch there */
};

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
  hold held[HOLDS];             /* the keys that are down, the one struck last at the end */
  int holds;
  double went;                  /* where the note struck last is, or was, in semitones, without the keyboard's bend; */
  int has_gone;                 /* there was one */
  /* worked out from p */
  double k_attack, k_decay, k_release, sustain;
  env_set amp, env2;
  float fade_step;
  double k_glide, k_still;
  double ratio[2];              /* oscillator 1 and 2 against the note */
  unison many[2];
  const wave_set *waves;
  /* The waves of a person's own, one for each oscillator: what was given last (any thread writes it), what the voices play, and
     what they still play a little of while it goes over into that (these two are the audio thread's). What stands in any of the
     three is not freed (synth_table_used). own, left: the same two as the voices read them; a sine if there is none. own_turns:
     so many SYNTH_GRIDs more */
  _Atomic(const struct synth_table *) given[2], taken[2], leaves[2];
  const wave *own[2], *left[2];
  int own_turns[2];
  double own_step;              /* and so much of it goes in each */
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
  /* an LFO that keeps to the host's song: where that stood when this SYNTH_GRID began, in quarter notes, and whether it runs. One
     that is taken to another place in it goes there in a fade: for so many SYNTH_GRIDs more it is heard also where it was, so
     far from where it is. */
  double beats;
  int plays, leap[2];
  uint64_t behind[2];
  double wheel, wheel_to;       /* the one that all hands with fingers share: smoothed, and where it was moved to */
  down down[2];                 /* left, right: the way to the host's rate */
  int ringing;                  /* there is a note, or something left of one in there */
  int still;                    /* nobody hears anything, and everything stands as it was asked for (settle) */
  /* the effects behind all that */
  synth_fx fx;
  _Atomic float bpm;            /* the host's */
  double last[SYNTH_SOURCES][2];  /* what the sources were for the note the effects listened to last, */
  uint32_t listened, looked;    /* which that was, and "born" when they looked */
};

/* the audio thread: the next word that synth_say left, or 0 */
uint32_t synth_next_said(synth *s);
#endif
