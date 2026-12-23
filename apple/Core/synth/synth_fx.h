/* synth_fx.h - the effects behind the voices: chorus, delay and reverb, one after the other, at the host's own rate.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * Written for this synth from what is published:
 *   chorus  J. Dattorro, "Effect Design, Part 2: Delay-Line Modulation and Chorus" (J. AES 45, 1997); its copies are read
 *           between the frames by a windowed sinc of 16 (J. O. Smith, "Digital Audio Resampling")
 *   reverb  a network of delays that feeds itself: J.-M. Jot and A. Chaigne, "Digital Delay Networks for Designing
 *           Artificial Reverberators" (AES 90th, 1991), for a decay in seconds that every line keeps; what comes in is
 *           first spread by steps of delays, turned signs and Hadamard's matrix, as in G. Luff, "Let's Write a Reverb"
 *           (Signalsmith Audio, 2021); and what turns in it is the matrix, not the delays: S. Schlecht and E. Habets,
 *           "Time-varying feedback matrices in feedback delay networks" (J. ASA 138, 2015), so nothing goes out of tune
 *
 * THE LAW OF A MIX. Up to 50 % the sound stays as it is and the effect comes up beside it; from there on the sound goes
 * down, and at 100 % the effect is alone.
 *
 * TIME. As in the rest of the synth: what a knob moves is looked at every SYNTH_GRID frames and goes there in a straight
 * line, from its place in the grid and never added up, so that a render cut anywhere gives the same bits. A delay's length
 * and a room's size do not glide (that would sing): the old one goes while the new one comes.
 *
 * SLEEP. An effect whose mix is at 0, or that has had nothing to say for as long as it can remember anything, is not
 * worked out, and begins again from nothing. What it remembers is not wiped for that: `known` says how many frames back
 * its lines hold something of this life, and before that they are read as silence. So a reset costs nothing. */
#ifndef SYNTH_FX_H
#define SYNTH_FX_H
#include "synth_math.h"
#include "include/synthcore.h"

#define FX_LINES 16             /* of the reverb */
#define FX_STEPS 4              /* that spread what comes into it */
#define FX_COPIES 4             /* of the chorus, a side */
#define FX_TAPS 16              /* of its reader */
#define FX_PHASES 256
#define FX_ECHO_MOST 4.0        /* seconds: the longest echo */

/* where every knob is to stand when this SYNTH_GRID is over, the routes on it */
typedef struct {
  double chorus_mix, chorus_rate, chorus_detune, chorus_low;           /* 0..1, Hz, a share of the pitch, Hz (0: off) */
  int chorus_voices;
  double delay_mix, delay_feedback, delay_low, delay_high;             /* 0..1, 0..1, Hz (0: off), Hz (0: open) */
  double delay_time;                                                   /* seconds, up to FX_ECHO_MOST */
  int delay_pong;
  double verb_mix, verb_decay, verb_size, verb_before, verb_damp, verb_low, verb_motion;  /* 0..1, s, m, s, Hz (0: open), Hz (0: off), 0..1 */
} fx_goals;

typedef struct { double now, d; } fx_line;
/* a line of delay: so many frames, one side or one of the reverb's */
typedef struct { float *x; int size; } fx_ring;
/* What an effect knows: where its lines are written next, how far back they hold anything, for how many frames nothing
   has come in or out, the loudest there was in this SYNTH_GRID; on: its mix is not at 0; opening: it was turned on in the
   middle of a sound, which comes into it from nothing within so many SYNTH_GRIDs more. */
typedef struct { int64_t at, known, still; float loud; int awake, on, opening; } fx_life;
/* a two-pole low cut, the trapezoid's way (synth_filt.h has the book) */
typedef struct { double s1, s2; } fx_cut;
typedef struct { double a1, a2, a3, k; } fx_cut_set;

typedef struct {
  fx_life life;
  fx_line dry, wet, wide, copy[FX_COPIES];     /* wide: how far a copy wanders each way, in frames */
  uint64_t turn, pace;                         /* where the copies are on their way round: a turn is 2^40 */
  fx_ring ring[2];
  fx_cut cut[2][2];
} fx_chorus;

typedef struct {
  fx_life life;
  fx_line dry, wet, feedback, pong;
  int length, was, fading;                     /* frames; the length before this one, for so many SYNTH_GRIDs more */
  fx_ring ring[2];
  fx_line k_low, k_high;                       /* the two one-pole cuts, a frame */
  double low[2], high[2];
} fx_delay;

/* a room's measures: how many frames each of its lines holds */
typedef struct { double size; int before, spread[FX_STEPS][FX_LINES], length[FX_LINES]; } fx_room;
typedef struct {
  fx_life life;
  fx_line dry, wet, fill, gain[FX_LINES], damp[FX_LINES], turn_c[FX_LINES / 2], turn_s[FX_LINES / 2];
  double decay, bright;                        /* the decay and the damping as they are heard, going to their knobs' */
  double height;                               /* what "fill" goes to: how loud a sound comes in, so that the room is as loud as it */
  int moved;                                   /* in the SYNTH_GRID before */
  double motion;
  uint64_t turn[FX_LINES / 2];
  fx_room room[2];                             /* the room, and the one before it */
  int fading;
  fx_ring before[2], spread[FX_STEPS][FX_LINES], line[FX_LINES];
  fx_cut cut[2];
  double low[FX_LINES];
} fx_verb;

typedef struct synth_fx {
  double rate, k_glide, k_slow;
  float *memory;
  float reader[FX_PHASES + 1][FX_TAPS];
  fx_chorus chorus;
  fx_delay delay;
  fx_verb verb;
  fx_cut_set chorus_cut, verb_cut;
  double chorus_low, verb_low;                 /* where those two stand, Hz; under 0: nowhere yet */
  int leaving;                                 /* every tail is on its way out, for so many SYNTH_GRIDs more */
} synth_fx;

int synth_fx_open(synth_fx *f, double rate);                    /* 0: no memory (what it had it keeps) */
void synth_fx_close(synth_fx *f);
void synth_fx_silence(synth_fx *f);                             /* at once, and as if nothing had ever been heard */
void synth_fx_leave(synth_fx *f);                               /* every tail fades out within 5 ms */
void synth_fx_look(synth_fx *f, const fx_goals *g, int at_once);  /* once a SYNTH_GRID; at_once: nobody hears a jump */
void synth_fx_run(synth_fx *f, float *left, float *right, int n, int so_far);
void synth_fx_arrive(synth_fx *f);                              /* a SYNTH_GRID is over */
int synth_fx_rings(const synth_fx *f);                          /* 1: something is still to come */
/* for the tests */
void synth_fx_measure(double size, double before, double rate, fx_room *room);
#endif
