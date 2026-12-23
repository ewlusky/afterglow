/* trio.h - TRIO: a three-oscillator voice (waves that morph, frequency modulation through zero, sync, ring, two
 * shaper-and-filter paths, a matrix of 24 modulation slots) that plays preset files of the ".Cypher2" kind as they are.
 * Written from the maker's public manual and from measurements of how a licensed copy answers made-up presets
 * (noisier-handoff engines/cypher2-spec.md); no code and no preset of anyone's is in here. docs: README.md beside this.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#ifndef TRIO_H
#define TRIO_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct trio trio;
trio *trio_new(double rate);                      /* NULL when there is no memory */
void trio_free(trio *t);
/* a preset's text (XML). 0 = taken; -1 = not such a preset (the sound that was there stays) */
int trio_load(trio *t, const char *xml, size_t len);
void trio_tempo(trio *t, double bpm);
/* where the host's song stands, in beats, at the next frame: the effects that follow the beat take their place from it */
void trio_song(trio *t, double beat);
/* a host that knows its calls says when one begins and how many frames it will ask for in all (0: not known). The
 * original's effects work in blocks that never run past a call's end, and count the host's 512-frame buffers from its
 * start (rack_host_call). A host that just plays need not call it. */
void trio_host_call(trio *t, long frames);
void trio_reset(trio *t);                         /* every voice silent at once */
/* MIDI as an MPE instrument hears it: ch 0 is the master channel, 1..15 carry one finger each */
void trio_note_on(trio *t, int ch, int key, double strike);     /* strike 0..1 */
void trio_note_off(trio *t, int ch, int key, double lift);      /* lift 0..1 */
void trio_press(trio *t, int ch, double v);                     /* 0..1 */
void trio_slide(trio *t, int ch, double v);                     /* 0..1 (CC 74) */
void trio_bend(trio *t, int ch, double v);                      /* -1..1 of the whole throw (48 semitones a side) */
void trio_cc(trio *t, int ch, int cc, double v);                /* 1 wheel, 2 breath, 11 expression */
void trio_macro(trio *t, int i, double v);                      /* 0..4: P1, P2, P3, pad X, pad Y, 0..1; a load sets them from the preset */
double trio_macro_get(const trio *t, int i);
/* the sound before the effects: what the voices send to effects bus A and to bus B, at the output rate */
void trio_render_buses(trio *t, float *al, float *ar, float *bl, float *br, int frames);
/* the sound as heard: A and B through the preset's effects (apple/Core/rack), then the master volume */
void trio_render(trio *t, float *left, float *right, int frames);
/* The voice looks at what moves once a block (64 samples at its own rate), and a block ends at the end of each call
 * above: call them for each buffer the host asks for, split only at note events, as the original's blocks are cut at
 * buffer starts and note events. A pressure, slide, bend, controller or macro is heard from the next block on: to put
 * one in its place, play up to it a block at a time with this, which makes the rest of the block under way (or the
 * whole next one, at most `most` frames, ending there) and returns how many frames it made */
int trio_render_block(trio *t, float *left, float *right, int most);
/* what the reader made of the last preset, for tools and tests */
int trio_unknown(const trio *t);                  /* names it did not know, and texts it could not read */
const char *trio_unknown_name(const trio *t, int i);
int trio_todo(const trio *t);                     /* parts the preset switches on that this engine does not play yet */
const char *trio_todo_name(const trio *t, int i);
#ifdef __cplusplus
}
#endif
#endif
