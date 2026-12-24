/* synth_table.h - a wave of a person's own ("Own", SYNTH_OSC1_SHAPE_OWN): up to 256 forms that Morph goes through, out of a
 * wavetable's file or out of any sound that has a pitch.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * For a screen or a loader, never for the audio thread: making one asks for memory and takes up to half a second. Once made
 * it never changes, so any number of synths on any threads can play it at once. Like the synth it is the same to the last
 * bit on every chip, and one that is kept in a file (synth_table_kept) and made again from there is the same too. */
#ifndef SYNTH_TABLE_H
#define SYNTH_TABLE_H
#include "synthcore.h"

#ifdef __cplusplus
extern "C" {
#endif
#if defined(__clang__)
#pragma clang assume_nonnull begin
#endif

typedef struct synth_table synth_table;
#define SYNTH_TABLE_FORMS 256          /* the most it has */
#define SYNTH_TABLE_SIZE 2048          /* the most samples each is kept as; always a power of two, 64 at least */
#define SYNTH_TABLE_SECONDS 30         /* no more of a sound is listened to */

/* what came of it */
enum {
  SYNTH_TABLE_FORMS_FOUND,             /* it was a wavetable, or one turn of a wave */
  SYNTH_TABLE_NOTE_FOUND,              /* it was a sound, and its turns were followed */
  SYNTH_TABLE_NO_FILE,                 /* not a file that is known here, or a spoiled one */
  SYNTH_TABLE_SILENT,                  /* there is nothing in it */
  SYNTH_TABLE_NO_NOTE,                 /* a sound with no pitch */
  SYNTH_TABLE_NO_MEMORY
};

/* A file as it lies on the disk: .wav (whole numbers of 8 to 32 bits, or floats), or .wt. Where it says itself how long a form
   is, that is believed; if not, synth_table_make finds out. */
synth_table *SYNTH_NULLABLE synth_table_open(const void *file, size_t bytes, int *what);
/* The same from samples, one channel. form: how many belong to one form; 0: find out. */
synth_table *SYNTH_NULLABLE synth_table_make(const float *x, int64_t n, double rate, int form, int *what);

/* What of it belongs into a file: `forms` forms one after another, `size` samples each. And made again from there; null for
   what never was one, or with no memory. */
const int16_t *synth_table_kept(const synth_table *t);
int synth_table_forms(const synth_table *t);
int synth_table_size(const synth_table *t);
synth_table *SYNTH_NULLABLE synth_table_again(const int16_t *kept, int forms, int size);
void synth_table_free(synth_table *SYNTH_NULLABLE t);
/* the middle one of the notes that its forms were taken from, in Hz; 0: it is not out of a sound */
double synth_table_note(const synth_table *t);

/* Oscillator 1 or 2 has this one as its own from the next SYNTH_GRID on, or within 5 ms if notes sound; null: none, and "Own" is
   a sine. Any thread. The synth only borrows it: it may be freed once synth_table_used says that no oscillator of this synth has
   it, or is to have it, or when the synth is no more. (Where nothing renders, what was given before stays in use.) */
void synth_table_give(synth *s, int osc, const synth_table *SYNTH_NULLABLE t);
int synth_table_used(const synth *s, const synth_table *t);

/* One turn of it as it looks: n points, the highest of all its forms at 1 or -1. morph in percent. */
void synth_table_picture(const synth_table *t, double morph, int n, float *out);

#if defined(__clang__)
#pragma clang assume_nonnull end
#endif
#ifdef __cplusplus
}
#endif
#endif
