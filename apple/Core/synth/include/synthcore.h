/* synthcore.h - SynthCore: a polyphonic synthesizer in plain C, for the native apps and their AUv3 plug-in (apple/Synth).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * It shares nothing with GlowCore (apple/Core) and names nothing that GlowCore names: both can be in one program, and
 * so can any number of synths. No Apple header, no maths library, nothing asked of the system but calloc and free: it is
 * built and tested on Linux, and the same source makes the same sound to the last bit on every chip.
 *
 * Who may call what:
 *   any thread        synth_set, synth_get, synth_set_all, synth_route_set, synth_route_get, synth_set_patch, synth_hush,
 *                     synth_tail, synth_stats_read, synth_played_read, synth_say, synth_unheard, and everything about the
 *                     tables
 *   the audio thread  synth_midi, synth_midi_from, synth_note_on .. synth_control, synth_ramp, synth_tempo, synth_song,
 *                     synth_render:
 *                     no lock, no memory asked for, no system call
 *   whoever owns it   synth_new, synth_free, synth_set_rate, while nothing renders */
#ifndef SYNTHCORE_H
#define SYNTHCORE_H
#include <stddef.h>
#include <stdint.h>
#include "synth_params.h"

#ifdef __cplusplus
extern "C" {
#endif
#if defined(__clang__)
#pragma clang assume_nonnull begin
#define SYNTH_NULLABLE _Nullable
#else
#define SYNTH_NULLABLE
#endif

/* ---- the table of parameters (made from synth_params.json) ---------------------------------------------------------
   A value is always the thing itself: decibels, seconds, semitones, the place of a choice in its list. Never a share of
   the range from 0 to 1: a range may grow one day, and what a person saved must still mean what it meant. */
enum { SYNTH_KIND_FLOAT, SYNTH_KIND_INT, SYNTH_KIND_ENUM };
enum { SYNTH_CURVE_LIN, SYNTH_CURVE_EXP };
typedef struct synth_param {
  uint32_t id;                         /* its number for good: a host's address for it */
  const char *key;                     /* its name for good, in patches: "amp.attack" */
  const char *name, *group, *unit;     /* for people; unit "" when it has none */
  int32_t kind, curve;                 /* SYNTH_KIND_*; SYNTH_CURVE_*: how a knob goes through the range */
  float min, max, start;
  int32_t choices;                     /* SYNTH_KIND_ENUM: how many, and their names */
  const char *SYNTH_NULLABLE const *SYNTH_NULLABLE choice;
  const char *SYNTH_NULLABLE min_text; /* what the lowest value is called, when it has a name ("Off") */
} synth_param;

const synth_param *SYNTH_NULLABLE synth_param_at(int i);      /* i: 0 .. SYNTH_PARAMS - 1, in the order of the numbers */
int synth_param_index(uint32_t id);                           /* its place in the table, or -1 */
int synth_param_find(const char *key);                        /* the same by its key */
float synth_param_fit(int i, float v);                        /* v brought into the range; whole for ints and choices */
float synth_param_knob(int i, float v);                       /* where a knob stands for v: 0..1 */
float synth_param_turn(int i, float knob);                    /* and the value for where it stands */
int synth_param_text(int i, float v, char *out, int cap);     /* "-6.0 dB", "250 ms", "Soft"; -> its length */

/* ---- modulation ----------------------------------------------------------------------------------------------------
   A route takes a source (an LFO, an envelope, a finger's press ...) to a target (the cutoff, a level, the pitch ...).
   Its depth is in the target's own unit, so a patch says what it does: "3 octaves up", "-2 semitones". What the target
   then stands at is its knob plus all its routes, each depth times what its source is at that moment, and only that sum is
   kept within the target's limits.
   A source is read one-sided, from 0 to 1, or two-sided, from -1 to 1. "by" is a second source that the first is
   multiplied with: an LFO on the pitch, by the press.
   The routes belong to the patch: they stand in 32 places, in no order that matters, and are no parameters of a host's.
   What a host can automate is the four macros, which are sources. */
typedef struct synth_source { const char *key, *name; } synth_source;
typedef struct synth_target {
  const char *key;                     /* its name for good, in patches: "filter1.cutoff" */
  const char *name, *group;            /* for people */
  const char *unit;                    /* what a depth is in: "%", "dB", "st" semitones, "oct" octaves */
  float most;                          /* the deepest a route may be, up or down */
  float low, high;                     /* where the sum stops, for good (both 0: nowhere). Of one in octaves: in Hz */
} synth_target;
const synth_source *SYNTH_NULLABLE synth_source_at(int i);    /* i: SYNTH_FROM_...; 0 is none */
const synth_target *SYNTH_NULLABLE synth_target_at(int i);    /* i: SYNTH_TO_... */
int synth_source_find(const char *key);                       /* 0: there is none of that name */
int synth_target_find(const char *key);
float synth_depth_knob(int to, float depth);                  /* where a knob stands for a depth, -1..1: finer near the middle */
float synth_depth_turn(int to, float knob);
int synth_depth_text(int to, float depth, char *out, int cap);  /* "+2.40 oct"; -> its length */

#define SYNTH_ROUTES 32
typedef struct synth_route {
  int32_t from, by, to;                /* SYNTH_FROM_..., SYNTH_FROM_... or none, SYNTH_TO_... (a route with no source or
                                          no target is kept, and does nothing) */
  int32_t from_sides, by_sides;        /* 1 or 2 */
  float depth;
} synth_route;
synth_route synth_route_fit(synth_route r);                   /* as a synth would keep it */

/* ---- a synth ------------------------------------------------------------------------------------------------------ */
typedef struct synth synth;
#define SYNTH_RATE_MIN 8000
#define SYNTH_RATE_MAX 192000
synth *SYNTH_NULLABLE synth_new(double rate);                 /* silent, every parameter at its start; null: no memory, or no such rate */
void synth_free(synth *SYNTH_NULLABLE s);
/* another rate: the notes stop, every parameter stays. 1, or 0 for a rate there is not */
int synth_set_rate(synth *s, double rate);
double synth_rate(const synth *s);

/* A parameter by its number. Heard from the next SYNTH_GRID frames on; what is not a number is not taken. */
void synth_set(synth *s, uint32_t id, float v);
float synth_get(const synth *s, uint32_t id);                 /* 0 for a number nobody has */
/* a whole patch, SYNTH_PARAMS values in the table's order: the audio thread takes all of it at once, never half */
void synth_set_all(synth *s, const float *values);
/* The route in a place, 0 .. SYNTH_ROUTES - 1. While notes sound, a new one fades in within 16 ms, and one that leaves or
   goes elsewhere fades out first. */
void synth_route_set(synth *s, int place, synth_route r);
synth_route synth_route_get(const synth *s, int place);
/* a whole patch, its SYNTH_ROUTES routes too, all at once */
void synth_set_patch(synth *s, const float *values, const synth_route *routes);
/* every note stops and every echo with it, as a host's reset or a panic button wants it, at the next synth_render; what
   was said before (synth_say) and not heard yet is forgotten */
void synth_hush(synth *s);
/* How long it may ring on after the last note is let go, in seconds: until the release, the echoes and the reverb have each
   fallen by 60 dB. SYNTH_TAIL_MOST for echoes that do not end. */
#define SYNTH_TAIL_MOST 120
double synth_tail(const synth *s);

/* ---- playing it from another thread ---------------------------------------------------------------------------------
   A MIDI message from a finger on the screen, or from Core MIDI's thread: several threads may do so at once, none ever
   waits, and it is heard from the first frame of the next synth_render on. 0: it is none of synth_midi_from's, or a
   thousand were said already that no synth_render has heard. */
int synth_say(synth *s, int hand, int status, int d1, int d2);
/* how many wait. Where nothing renders they would all be heard at once the moment something does: then synth_hush. */
int synth_unheard(const synth *s);

/* ---- the audio thread ----------------------------------------------------------------------------------------------
   What is called here happens before the next frame that is rendered. A host's event 100 frames into its buffer is
   heard there exactly: render 100 frames, give the event, render the rest. How the sound is cut into calls never
   changes it. (The way of the sound through the synth's own filters takes 3.3 frames at 48 kHz, 0.07 ms, always the
   same.)

   Fingers and keyboards, by the MPE standard (RP-053): channel 0 is the keyboard, and what it sends moves every note;
   channels 1 to 15 each carry the bend, press and slide of one finger. A controller that says otherwise (RPN 6) is
   believed: with no finger channels, every channel is a keyboard of its own. What a finger does is its note's until it is
   lifted; what the keyboard's channel does (its bend, the largest of the presses, the wheel) is every note's. A keyboard
   without fingers may still tell how hard each key is held (synth_key_press): that is the key's note's alone.

   Hands: two controllers at once both have a finger on channel 1, and a bend of the one would bend the other's note. So
   each has sixteen channels of its own: ch is 16 * hand + channel. A host's is hand 0. Bends, presses, slides and who has
   fingers are each hand's own; the wheel and the pedal are the player's, and with MPE count for every hand. An instrument
   that is unplugged says no more: 0xFF, MIDI's "system reset", from its hand lets go of all it held, and the hand begins
   as a new one for whoever has it next. */
#define SYNTH_HANDS 16
#define SYNTH_GRID 32
void synth_note_on(synth *s, int ch, int key, float strike);   /* strike 0..1 */
void synth_note_off(synth *s, int ch, int key, float lift);
void synth_bend(synth *s, int ch, float v);                   /* -1..1 of the channel's bend range */
void synth_press(synth *s, int ch, float v);                  /* 0..1 */
void synth_key_press(synth *s, int ch, int key, float v);     /* 0..1, of one key ("polyphonic aftertouch") */
void synth_slide(synth *s, int ch, float v);                  /* 0..1 (controller 74) */
void synth_control(synth *s, int ch, int cc, int v);          /* any other controller, 0..127 */
void synth_midi(synth *s, int status, int d1, int d2);        /* a MIDI 1.0 message of hand 0: one of the above */
void synth_midi_from(synth *s, int hand, int status, int d1, int d2);
/* a host's automation: the parameter goes to v in a straight line over so many frames (0: at once) */
void synth_ramp(synth *s, uint32_t id, float v, int32_t frames);
/* the host's tempo in beats a minute, 10 to 1000 (120 until it says so), for echoes and LFOs that keep time. Where there is
   no host, any thread may say it */
void synth_tempo(synth *s, double bpm);
/* where the host's song stands at the next frame that is rendered, in quarter notes from its beginning, and whether it runs:
   an LFO in time that starts "Free" stands where the song does. To be said with every buffer, after the tempo. While no
   song runs, such an LFO counts from the first note after a silence */
void synth_song(synth *s, double beats, int runs);
void synth_render(synth *s, float *left, float *right, int32_t frames);

/* ---- for the screens ---------------------------------------------------------------------------------------------- */
typedef struct synth_stats {
  uint64_t frames;                     /* made since it was opened */
  uint64_t notes;                      /* struck */
  uint64_t cut;                        /* notes that were cut off with no fade (over eight stolen within 3 ms) */
  int32_t voices;                      /* sounding now */
  float peak;                          /* the loudest sample since the last synth_stats_read */
  float tempo;                         /* beats a minute, as synth_tempo said last */
} synth_stats;
void synth_stats_read(synth *s, synth_stats *out);

/* What all hands do at this moment, whoever they are: a finger on the screen, a host, an instrument that is plugged in. */
typedef struct synth_played {
  uint32_t keys[4];                    /* a bit for each key that is held, by a finger or a pedal */
  int32_t key;                         /* the one struck last of those (once all are let go, what it was); -1: none yet */
  float strike, press, slide;          /* its finger's, 0 to 1 */
  float bend;                          /* in semitones */
  float wheel;                         /* 0 to 1 */
} synth_played;
void synth_played_read(const synth *s, synth_played *out);

#if defined(__clang__)
#pragma clang assume_nonnull end
#endif
#ifdef __cplusplus
}
#endif
#endif
