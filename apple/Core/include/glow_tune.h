/* glow_tune.h - tunings beyond the piano's: reads Scala's scale files (.scl) and keyboard mappings (.kbm) and says which
 * pitch each of the 128 MIDI notes has. The rules are in ../touch/tunings.md; glow_play.h plays them. It allocates
 * nothing, and whatever a file holds it answers with one of the codes below.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#ifndef GLOW_TUNE_H
#define GLOW_TUNE_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define GLOW_TUNE_STEPS 256      /* the most notes a scale has before it repeats */
#define GLOW_TUNE_KEYS 256       /* the most keys a mapping has before it repeats */
#define GLOW_TUNE_NAME 64        /* a scale's description, cut to 63 bytes and a 0 */
#define GLOW_TUNE_X (-1)         /* a key without a note */

enum { GLOW_TUNE_OK = 0,
       GLOW_TUNE_SHORT = -1,     /* the text ends too early */
       GLOW_TUNE_NUMBER = -2,    /* a line that should start with a number does not, or the number makes no sense there */
       GLOW_TUNE_BIG = -3,       /* more steps or keys than fit here */
       GLOW_TUNE_PERIOD = -4,    /* no notes, or the scale's last note is not above its first: it cannot repeat */
       GLOW_TUNE_REFERENCE = -5 };   /* the reference note is a key without a note */

typedef struct {
  char name[GLOW_TUNE_NAME];
  int count;                     /* notes before it repeats: 1..GLOW_TUNE_STEPS */
  double cents[GLOW_TUNE_STEPS]; /* cents[0] is 0 (the note it starts on), cents[i] the i-th of the others */
  double period;                 /* where it repeats, in cents (1200: at the octave) */
} glow_scale;

typedef struct {
  int size;                      /* keys before the mapping repeats; 0: every key is the next note of the scale */
  int first, last;               /* read and checked, not used */
  int middle;                    /* the MIDI note that plays the scale's first note */
  int reference; double hz;      /* this MIDI note has this frequency */
  int octave;                    /* how many scale steps higher each repeat of the mapping starts; 0: the scale's count */
  int16_t key[GLOW_TUNE_KEYS];   /* the scale step each key plays, GLOW_TUNE_X: none */
} glow_map;

/* text: the file as it is, n bytes, no 0 at its end -> GLOW_TUNE_*. When it is not GLOW_TUNE_OK the struct is not touched. */
int glow_scl_read(const char *text, int n, glow_scale *s);
int glow_kbm_read(const char *text, int n, glow_map *m);
/* `count` equal steps to `period` cents (12 and 1200: the piano's) */
int glow_scale_equal(int count, double period, glow_scale *s);
/* the pitch of every MIDI note in semitones (69 is 440 Hz, 70 a semitone more), and the scale step it plays (0..count-1,
   GLOW_TUNE_X: a key without a note). m 0: no mapping. When it is not GLOW_TUNE_OK nothing is written. */
int glow_tune_make(const glow_scale *s, const glow_map *m, float pitch[128], int16_t step[128]);

#ifdef __cplusplus
}
#endif
#endif
