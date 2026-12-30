/* AFTERGLOW – the loops by letter, and the arrangement (native: AG_LOOP_SLOTS): what the screens ask for and what they are told.
 * The work is done in ag_loops.h. Read by ag_play.h.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * With agp_set.lp_letters each of the AGL_SLOTS columns of loops is a letter: A is every track's first slot, B every track's
 * second, and so on. A letter comes in on one bar line for all tracks, from its top; an empty place in it is silent. So a
 * letter sounds the same however one got to it.
 *   A loop has 1 to AGL_LETTER_BARS bars of its own. A letter is as long as its longest loop; a shorter one goes round in it
 * and starts again with the letter (3 bars in a letter of 8 go 3, 3, 2).
 *   One track alone can be sent to another letter's loop (PE_QUEUE): that goes round by itself until the next letter comes.
 *   The arrangement is a list of letters. While it plays, each letter goes round once and the next comes in at its end; past
 * the last it starts again. A letter brought in by hand pauses it (AGL_SONG_PAUSED) and goes round until it is told to go on.
 * An empty letter in it is passed over. It is kept with the loops (agp_song_*).
 *   Without lp_letters nothing here does anything. */
#ifndef AG_LETTERS_H
#define AG_LETTERS_H
#include <stdint.h>

#define AGL_LETTER_BARS 32             /* the longest loop */
#define AGL_STEPS 64                   /* the letters an arrangement can have */

/* PE_LOOPS: a = what, b = with what */
enum { AGLT_LETTER = 1,                 /* b = a letter: it comes in on the next bar line (up to a sixteenth after one: at once,
                                          from where it would be by then); + 256: when the present one ends. The one that
                                          is coming, asked for again the same way: it does not. The clock stopped: at once */
       AGLT_NEW,                        /* what plays now, copied into an empty letter, which comes in on the next bar line. b = the
                                          letter, or 255: the next empty one; + 256: nothing is copied */
       AGLT_CLEAR,                      /* b = a letter: all its loops go (one PE_STEP brings them back) */
       AGLT_INSERT,                     /* the arrangement: b = the place | a letter << 8: put in there (past the end: at the end) */
       AGLT_PUT,                        /* the same: in place of what is there */
       AGLT_REMOVE,                     /* b = the place: taken out */
       AGLT_WIPE,                       /* all of it goes */
       AGLT_SONG,                       /* b = 0: it is off (AGLT_STAY too), and the letter goes round; 1: it plays, from where it is (paused: on from
                                          there; the clock stopped: PLAY begins there); 256 + a place: from there, at the present
                                          letter's end */
       AGLT_STAY };                     /* b = 1: the present letter goes round until b = 0 */
enum { AGL_SONG_OFF, AGL_SONG_ON, AGL_SONG_PAUSED };

typedef struct {                       /* for the screens (the player writes it, once a block) */
  volatile int32_t now, next;          /* the letter; the one that comes in (-1: none), by hand or as the arrangement goes on */
  volatile int32_t asked;              /* the next one was asked for by hand: 1 for the next bar line, 2 for the letter's end */
  volatile int32_t bars;               /* the letter's length (0: nothing in it) */
  volatile float at, go;               /* where in it, in bars; the beats until the next one comes in (-1: none does) */
  volatile int32_t alone;              /* bit t: track t's loop goes round by itself */
  volatile int32_t song, step, stay, steps;   /* AGL_SONG_*; the place in the arrangement; it stays; how long it is */
  volatile uint8_t of[AGL_STEPS];      /* its letters */
} agp_letters_t;
extern agp_letters_t agp_lt;

#define AGL_SNAP (12 + AGL_STEPS / 4)  /* the same as numbers, for the picture the screens get: the twelve above in order, then
                                          the letters, four to a number (4 bits each, the first in the low ones) */
float *agp_letters_snap(float *p);     /* -> past them */
#endif
