#ifndef BELLOWS_H
#define BELLOWS_H

/* Bellows: clean-room polyphonic MPE breath/reed waveguide instrument (module atelier.syn.bellows).
 * Standard C only. No allocation after open; fixed state size reported by bellows_size(). */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BELLOWS_MAX_VOICES 24
#define BELLOWS_MAX_DELAY 2048
#define BELLOWS_ROWS 12

enum bellows_row {
    BELLOWS_ROW_BREATH = 0,
    BELLOWS_ROW_BRIGHT = 1,
    BELLOWS_ROW_REED = 2,
    BELLOWS_ROW_GROWL = 3,
    BELLOWS_ROW_NOISE = 4,
    BELLOWS_ROW_ATTACK = 5,
    BELLOWS_ROW_RELEASE = 6,
    BELLOWS_ROW_VIBRATO = 7,
    BELLOWS_ROW_SPREAD = 8,
    BELLOWS_ROW_SUB = 9,
    BELLOWS_ROW_GLIDE = 10,
    BELLOWS_ROW_LEVEL = 11
};

/* Required bytes for one copy at the given sample rate. */
static size_t bellows_size(float rate);

/* Initialise a copy in caller-provided storage (zeroes it, applies default rows, rate clamped 8k..192k). */
static void bellows_open(void *mem, float rate);

/* Row value in the row's own unit (0..1 for all Bellows rows). */
static void bellows_knob(void *mem, int index, float value);

/* Factory sounds (no recordings): count, names, and selecting one resets voices and rows. */
static int bellows_sound_count(void);
static const char *bellows_sound_name(int index);
static int bellows_sound_index(void *mem, int index);

/* Set all rows at once (used by the sound table and the wrapper); pans/derived snap. */
static void bellows_set_rows(void *mem, const float *values);

/* Notes. key is MIDI note 0..127; strike/lift 0..1; bend semitones; press 0..1; slide -1..1. */
static void bellows_note_on(void *mem, int id, int key, float strike);
static void bellows_note_off(void *mem, int id, float lift);
static void bellows_bend(void *mem, int id, float semitones);
static void bellows_press(void *mem, int id, float press);
static void bellows_slide(void *mem, int id, float slide);
static void bellows_quiet(void *mem);

/* Transport (kept for the contract; Bellows is free-running and ignores them for now). */
static void bellows_tempo(void *mem, float bpm);

/* Render stereo float samples. Process in 32-frame sub-blocks for block-size invariance.
 * Any block length is accepted; output is always finite and bounded in [-1, 1]. */
static void bellows_render(void *mem, float *out_l, float *out_r, int frames);

#ifdef __cplusplus
}
#endif

#endif
