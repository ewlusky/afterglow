#ifndef KNELL_H
#define KNELL_H

/* Knell: clean-room polyphonic MPE modal resonator instrument (module atelier.syn.knell).
 * Standard C only. No allocation after open; fixed state size reported by knell_size(). */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KNELL_MAX_VOICES 24
#define KNELL_MODES 16
#define KNELL_ROWS 14

enum knell_row {
    KNELL_ROW_MATERIAL = 0,
    KNELL_ROW_DAMP = 1,
    KNELL_ROW_TONE = 2,
    KNELL_ROW_BOW = 3,
    KNELL_ROW_NOISE = 4,
    KNELL_ROW_ATTACK = 5,
    KNELL_ROW_RELEASE = 6,
    KNELL_ROW_VIBRATO = 7,
    KNELL_ROW_SPREAD = 8,
    KNELL_ROW_DRIVE = 9,
    KNELL_ROW_GLIDE = 10,
    KNELL_ROW_LEVEL = 11,
    KNELL_ROW_MALLET = 12,
    KNELL_ROW_BEAT = 13
};

static size_t knell_size(float rate);
static void knell_open(void *mem, float rate);
static void knell_knob(void *mem, int index, float value);

/* Factory sounds (no recordings): count, names, and selecting one resets voices and rows. */
static int knell_sound_count(void);
static const char *knell_sound_name(int index);
static int knell_sound_index(void *mem, int index);

/* Set all rows at once (used by the sound table and the wrapper); pans/derived snap. */
static void knell_set_rows(void *mem, const float *values);

/* Notes. key is MIDI note 0..127; strike/lift 0..1; bend semitones; press 0..1; slide -1..1. */
static void knell_note_on(void *mem, int id, int key, float strike);
static void knell_note_off(void *mem, int id, float lift);
static void knell_bend(void *mem, int id, float semitones);
static void knell_press(void *mem, int id, float press);
static void knell_slide(void *mem, int id, float slide);
static void knell_quiet(void *mem);

/* Render stereo float samples (frames is a multiple of 32); output is finite and bounded in [-1, 1]. */
static void knell_render(void *mem, float *out_l, float *out_r, int frames);

#ifdef __cplusplus
}
#endif

#endif
