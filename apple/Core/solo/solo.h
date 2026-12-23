/* solo.h - SOLO: a one-oscillator analogue-style voice (super-oscillator, pole-mixing filter, overdriven amp, a
 * modulation matrix of sixteen slots) that plays preset files of the ".Strobe2" kind as they are.
 * Written from the maker's public manual and from measurements of how a licensed copy answers made-up presets;
 * no code and no preset of anyone's is in here. docs: apple/Core/solo/README.md.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#ifndef SOLO_H
#define SOLO_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct solo solo;
solo *solo_new(double rate);                      /* NULL when there is no memory */
void solo_free(solo *s);
/* a preset's text (XML). 0 = taken; -1 = not such a preset (the sound that was there stays) */
int solo_load(solo *s, const char *xml, size_t len);
void solo_tempo(solo *s, double bpm);
/* where the host's song stands (in beats, the first beat being 1): the effects that count from the song's start follow
   it. Without a call the song starts at 0 at load or reset, so after half a second at 120 BPM it is at 1, as in the lab */
void solo_song(solo *s, double beat);
void solo_reset(solo *s);                         /* every voice silent at once */
/* MIDI as an MPE instrument hears it: ch 0 is the master channel, 1..15 carry one finger each */
void solo_note_on(solo *s, int ch, int key, double strike);     /* strike 0..1 */
void solo_note_off(solo *s, int ch, int key, double lift);      /* lift 0..1 */
void solo_press(solo *s, int ch, double v);                     /* 0..1 */
void solo_slide(solo *s, int ch, double v);                     /* 0..1 (CC 74) */
void solo_bend(solo *s, int ch, double v);                      /* -1..1 of the bend range (48 semitones a side on a finger's channel) */
void solo_cc(solo *s, int ch, int cc, double v);                /* 1 wheel, 2 breath, 11 expression */
void solo_macro(solo *s, int i, double v);                      /* 0..4: the five macros, 0..1; a load sets them from the preset */
double solo_macro_get(const solo *s, int i);
void solo_render(solo *s, float *left, float *right, int frames);
/* a host that knows its calls says when one begins and how many frames it will ask for in all (0: not known). The
 * original's effects work in blocks that never run past a call's end, and count the host's 512-frame buffers from its
 * start (rack_host_call). A host that just plays need not call it. */
void solo_host_call(solo *s, long frames);
/* what the reader made of the last preset, for tools and tests: number of names it did not know */
int solo_unknown(const solo *s);
const char *solo_unknown_name(const solo *s, int i);
#ifdef __cplusplus
}
#endif
#endif
