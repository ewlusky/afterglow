/* AFTERGLOW for the FM-1 – the FX pad's face: ROLI Studio's fourteen Fused effects, what the app may ask of them.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * Every effect is touch-to-engage, as Studio made them: a touch opens it (a key of the FM-1's top row, or a finger
 * on the pad's FX screen), X and Y are its two named macros, Z its depth (what a pad's pressure adds), and
 * letting go leaves its own tail: a filter closes in 11 ms, a dub delay rings for 8 s, Variverb for nearly 10. Seven
 * slots hold an effect each. The DSP is in ag_fx_dsp.h, inside the engine's unit.
 *
 * Who writes what: the main loop writes ag_prm.fx (ag_engine.h: one writer, every value 32 bits wide); the player
 * calls ag_fx_touch and ag_fx_off in the audio interrupt, before ag_block_begin; the engine writes ag_st.fx_*. */
#ifndef AG_FX_H
#define AG_FX_H
#include <stdint.h>

#define AG_FX_SLOTS 7                 /* the FM-1's top row (C#5..G5): seven keys, an effect each */

/* The recipes, as Studio named its presets (Public\Documents\ROLI\Fused\Presets): */
enum { FX_LOWHIGH,                    /* Filter - Low & High: low-pass to the left, high-pass to the right */
       FX_LOWPASS, FX_HIGHPASS,       /* Filter - Low-pass, High-pass */
       FX_WOBBLE,                     /* Filter - Wobble: an LFO on the cutoff, in time */
       FX_CRUSH_LP, FX_CRUSH_HP,      /* Crusher - Low-pass, High-pass: fewer bits, a lower rate, a filter */
       FX_SOFT, FX_HARD,              /* Distortion - Soft, Hard: drive, its level trimmed as it rises, a filter */
       FX_EMULSION,                   /* Chorus - Emulsion: two moving delays and a little drive */
       FX_WOBBLER,                    /* Pitch - Wobbler: wow, and the tape now and then dipping */
       FX_DUB,                        /* Delay - Dub High-pass: a touch opens it, the repeats build; 8 s of tail */
       FX_FRAGMENTS,                  /* Delay - Fragments: beat repeats and tape stops, at random, into a delay */
       FX_DREAM,                      /* Delay - Strange Dream: the tape stopping, over and over, into a delay */
       FX_VARIVERB,                   /* Reverb - Variverb: the room opened wide, and an echo; 9.75 s of tail */
       FX_N };
/* Five processors, one of each, in this order after the engine's own echo and room (Variverb uses the room itself):
   when two engaged slots want the same one, the newest touch has it */
enum { FXF_DRIVE, FXF_FILTER, FXF_MOD, FXF_DELAY, FXF_ROOM, FXF_N };

typedef struct {
  int32_t kind;                       /* FX_* */
  float x, y, z;                      /* 0..1: its two named macros (more of what the name says as they rise) and its depth */
  int32_t latch;                      /* 1: on without a touch */
  float press;                        /* (0.8) a finger's pressure on it now, 0..1 (the pad's FX screen): depth on top of
                                         z while the finger holds it; the main loop's, 0 when let go */
} ag_fx_slot;

const char *ag_fx_name(int kind);
const char *ag_fx_macro(int kind, int i);     /* the names of X, Y and Z (K1..K3 on the FX page) */
uint32_t ag_fx_col(int kind, int i);          /* its family's two colours (0xRRGGBB), Studio's */
int ag_fx_family(int kind);
void ag_fx_default(int slot, ag_fx_slot *s);  /* what a slot holds until a person changes it */
void ag_fx_kind_default(int kind, ag_fx_slot *s);   /* an effect as it comes: its X, Y and Z where it is plainly heard */

void ag_fx_touch(int slot, int on, float press);   /* audio interrupt: a slot touched (press 0..1: a pad's pressure) or let go */
void ag_fx_off(int hard);                     /* audio interrupt: every touch lets go (hard: silent now, the tails too) */
#endif
