/* rack.h - RACK: the effects that stand behind a voice of SOLO or TRIO. A preset of the ".Strobe2" or ".Cypher2" kind
 * names six effects in two chains of three (A = places 1-3, B = places 4-6) out of twenty-nine kinds, with every
 * control's setting and which of the synth's modulation slots move it. RACK reads that part of the preset as it stands
 * and plays it: one stereo bus for all voices.
 * Written from the makers' public manuals, from published designs and from measurements of how a licensed copy
 * answers made-up presets; no code and no preset of anyone's is in here. docs: apple/Core/rack/README.md.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#ifndef RACK_H
#define RACK_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

#define RACK_PLACES 6
#define RACK_SLOTS 24

typedef struct rack rack;

/* What the synth says to its effects. Its own controls (the synth reads and moves them, not RACK) and what its
 * modulation slots give. Set as often as the synth works its slots out; RACK goes to each new value without a step,
 * except the power switches, which act at once (a place switched off keeps its echoes for when it comes back). */
typedef struct {
  float power;                 /* GlobalFxPower: 0 = all six places stand aside */
  float place[RACK_PLACES];    /* FxPower1..6: 0 = this place stands aside */
  float mix[2];                /* FxLevel1 and FxLevel2, 0..1: how much of chain A's and of chain B's work is heard */
  int parallel;                /* 0 = A into B. 1 = B beside A (only TRIO has the switch) */
  int nslots;                  /* how many of slot[] are the synth's (16 or 24) */
  float slot[RACK_SLOTS];      /* what each slot gives for the NEWEST voice: source times scaler, 0 when muted */
} rack_ctl;

rack *rack_new(double rate);                       /* NULL when there is no memory. All memory is taken here */
void rack_free(rack *r);
void rack_ctl_init(rack_ctl *c);                   /* everything on, both mixes full, A into B, no slot */
/* The whole text of a preset (XML). 0 = taken: the six places are the file's, every tail is cut. -1 = no effects part
 * was found; the rack is empty then (sound passes through). No memory is asked for; not to be called while
 * rack_render runs on another thread. */
int rack_load(rack *r, const char *xml, size_t len);
void rack_tempo(rack *r, double bpm);
/* where the song stands, in beats, at the next frame; the rack counts on from there by its tempo (from 0 at rack_new).
 * Waves that follow the beat take their place from it: measured on the Phaser, whose wave is at its lowest on a
 * whole number of its own lengths. */
void rack_song(rack *r, double beat);
void rack_reset(rack *r);                          /* every tail cut, every place as after a load, the song at 0 */
/* Some of the original's effects work in blocks that its host's buffers (512 frames of 44.1 kHz) cut short, counted
 * from the start of each call of the host, and that end where the call ends (rack-q11, statement 8): a block never
 * runs into the next call, which starts a new one with the values it brings. A renderer that, as the lab did, asks
 * for a silent lead-in and then for the take in further calls says so here, at the frame where each call begins,
 * with the call's length in frames at the rack's rate (0: not known, the buffers are counted anew and that is all);
 * a host that just plays has nothing to say. rack_host_buffers(r) is rack_host_call(r, 0). */
void rack_host_call(rack *r, long frames);
void rack_host_buffers(rack *r);
void rack_set(rack *r, const rack_ctl *c);
/* a = what goes into chain A, b = what the synth sends past chain A (TRIO's bus B; NULL for none). At the rate given
 * to rack_new. out may be a. */
void rack_render(rack *r, const float *al, const float *ar, const float *bl, const float *br, float *outl, float *outr, int frames);
int rack_quiet(const rack *r);                     /* 1 when silence in has been giving silence out: nothing rings on */

/* for tools and tests */
const char *rack_place_name(const rack *r, int place);          /* "FXverb"; "" for an empty place */
int rack_place_moves(const rack *r, int place);                 /* how many of its controls a slot moves */
double rack_place_value(const rack *r, int place, const char *control);   /* as RACK plays it now, in the file's unit */
int rack_unknown(const rack *r);                                /* names in the last preset RACK did not know */
const char *rack_unknown_name(const rack *r, int i);
int rack_kinds(void);                                           /* 29 */
const char *rack_kind_name(int kind);
#ifdef __cplusplus
}
#endif
#endif
