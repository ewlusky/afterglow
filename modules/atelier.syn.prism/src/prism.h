#ifndef PRISM_H
#define PRISM_H

/* Prism: clean-room polyphonic MPE additive/formant spectral instrument (module atelier.syn.prism).
 * Standard C only. No allocation after open; fixed state size reported by prism_size(). */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PRISM_MAX_VOICES 24
#define PRISM_PARTIALS 32
#define PRISM_ROWS 15

enum prism_row {
    PRISM_ROW_STRETCH = 0,
    PRISM_ROW_FORMANT = 1,
    PRISM_ROW_TILT = 2,
    PRISM_ROW_AIR = 3,
    PRISM_ROW_SHIMMER = 4,
    PRISM_ROW_ATTACK = 5,
    PRISM_ROW_RELEASE = 6,
    PRISM_ROW_VIBRATO = 7,
    PRISM_ROW_SPREAD = 8,
    PRISM_ROW_DRIVE = 9,
    PRISM_ROW_GLIDE = 10,
    PRISM_ROW_LEVEL = 11,
    PRISM_ROW_FOCUS = 12,
    PRISM_ROW_ODD = 13,
    PRISM_ROW_DECAY = 14
};

static size_t prism_size(float rate);
static void prism_open(void *mem, float rate);
static void prism_knob(void *mem, int index, float value);

static int prism_sound_count(void);
static const char *prism_sound_name(int index);
static int prism_sound_index(void *mem, int index);

static void prism_set_rows(void *mem, const float *values);

static void prism_note_on(void *mem, int id, int key, float strike);
static void prism_note_off(void *mem, int id, float lift);
static void prism_bend(void *mem, int id, float semitones);
static void prism_press(void *mem, int id, float press);
static void prism_slide(void *mem, int id, float slide);
static void prism_quiet(void *mem);

static void prism_render(void *mem, float *out_l, float *out_r, int frames);

#ifdef __cplusplus
}
#endif

#endif
