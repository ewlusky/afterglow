/* AFTERGLOW – the loops by letter, and the arrangement (native: AG_LOOP_SLOTS): what the screens ask for and what they are told.
 * The work is done in ag_loops.h. Read by ag_play.h.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * With agp_set.lp_letters each of the AGL_SLOTS columns of loops is a letter, a jam: A is every track's first slot, B every
 * track's second, and so on. A loop has 1 to AGL_LETTER_BARS bars of its own. A letter is as long as its longest loop; a
 * shorter one goes round in it and starts again with the letter (3 bars in a letter of 8 go 3, 3, 2).
 *   By hand a letter comes in from its top, for all tracks on one line. One track alone goes to another letter's loop in step
 * with the others (the third bar of theirs is the third of its own), or out, where it goes round unheard. The line is the
 * next beat, bar or four bars, or none (AGLT_UNIT).
 *   The arrangement is a list of blocks. A block says for each track which letter's loop it plays, or none, and how loud; how
 * many beats it has; an effect on it; and how it goes over into the next one. The screens write the whole list into words
 * (agp_jam_word) and then have it taken (agp_jam_take): what plays goes on, and a change to the block that plays is heard at once.
 * Whatever is done by hand while it plays takes over, and nothing jumps; AGLT_BACK gives it back on a bar line.
 *   The player does not keep the arrangement: a song's file has it from the screens.
 *   Without lp_letters nothing here does anything. */
#ifndef AG_LETTERS_H
#define AG_LETTERS_H
#include <stdint.h>

#define AGL_LETTER_BARS 32             /* the longest loop */
#define AGL_BLOCKS 64                  /* the blocks an arrangement can have, */
#define AGL_BLOCK_BEATS 128            /* the longest one, */
#define AGL_MOVES 1024                 /* and the moves of all of them together */

/* PE_LOOPS: a = what, b = with what */
enum { AGLT_LETTER = 1,                 /* b = a letter: it comes in on the line (up to a sixteenth after one: at once, from where it
                                          would be by then); + 256: when the present one ends. The one that is coming, asked for again the
                                          same way: it does not. The clock stopped: at once */
       AGLT_PART,                       /* b = a track | a letter << 4: that track goes there on the line, in step with the others; 15 in
                                          the letter's place: out (out already: it stays). + 256: with the clock stopped, the others are out */
       AGLT_UNIT,                       /* b = the beats of the line: 0 (at once), 1, 4 or 16 */
       AGLT_LEVEL,                      /* b = a track | how loud << 2 (0..130, a hundredth each) */
       AGLT_HANDS,                      /* the arrangement lets go; what plays goes on, in the hands */
       AGLT_PLAY,                       /* b = a block's place: the arrangement plays from there, now; + 64 * beats: from that many before its
                                          end */
       AGLT_JUMP,                       /* b = a place: it comes when the present block ends (again: it does not); not playing: as AGLT_PLAY */
       AGLT_BACK,                       /* b = a place: from the hands back to the arrangement there, on the next bar line (again: no) */
       AGLT_ROUND,                      /* b = 1: past the last block comes the first; 0: it stops there */
       AGLT_NEW,                        /* what plays now, copied into an empty letter, which comes in on the line. b = the letter, or 255: the
                                          next empty one; + 256: nothing is copied */
       AGLT_CLEAR };                    /* b = a letter: all its loops go (one PE_STEP brings them back) */

/* a block's effect: 1 .. 12 a punch-in + 1 (ag_punch.h, those that do not depend on the FX pad), or one of these */
enum { AGL_FX_DARK = 17, AGL_FX_THIN, AGL_FX_ECHO, AGL_FX_CRUSH, AGL_FX_N };
enum { AGL_STEADY, AGL_RISES, AGL_FALLS };
/* how it goes over into the next, in its last beats */
enum { AGL_BLEND_NONE, AGL_BLEND_HAND, /* the players change over one after another, */
       AGL_BLEND_SWEEP, AGL_BLEND_SINK, AGL_BLEND_ECHO, AGL_BLEND_RISER, AGL_BLEND_ROLL, AGL_BLEND_STOP, AGL_BLEND_BREATH, AGL_BLENDS };

/* The words, 24 bits each. Block i's are at i * AGL_BLOCK_WORDS:
     0  its number, 1 and up: it is known by that, wherever it stands
     1  the four tracks' letters, 4 bits each (15: out) | its beats << 16
     2, 3  where each track's loop begins, in beats: tracks 0 and 1, 2 and 3, 8 bits each
     4, 5  how loud each is, a hundredth each (100: as it is), the same way
     6  its effect (5 bits) | AGL_STEADY .. << 5 (2) | what it works on << 7 (3; kept for later: 0) | how much << 10 (0 .. 100)
     7  its blend (4 bits) | the beats it takes << 4
     8  its first move | how many << 11
   and after them all the moves, one to a word, in the order of time within a block: when, in 64ths of a beat (13 bits) | a punch-in, or 16 the bend, 17
   the throw into the echo << 13 (5) | how far << 18 (6): 0 lets go; a pad 1 .. 63; the bend 1 .. 63 with 32 in the middle; the throw 1 .. 63 */
#define AGL_BLOCK_WORDS 9
#define AGL_WORDS (AGL_BLOCKS * AGL_BLOCK_WORDS + AGL_MOVES)
int agp_jam_word(int i, int32_t v);
int agp_jam_take(int blocks);          /* 1 taken; 0: it makes no sense, and nothing changed */

typedef struct {                       /* for the screens (the player writes it, once a block of sound) */
  volatile int32_t now, next, asked;   /* the letter (-1: the players are at different ones, or one is out); the one that comes in (-1), 1 on
                                          the line, 2 at the end */
  volatile float len, at, go;          /* how long the letter or the block is and where it is, in beats; the beats until something changes (-1) */
  volatile int32_t quiet, hush;        /* bit t: track t is out; it goes out on the line */
  volatile int32_t song, id, next_id, jump;   /* the arrangement plays; its block's number, the next one's, the one asked for (0: none) */
  volatile int32_t back, unit;         /* it comes back on the bar line; the line's beats */
  volatile float clock;                /* the beats since the clock started */
  volatile float level[4], off[4];     /* how loud each track is in it, and where its loop is, past where the letter is, in beats */
} agp_letters_t;
extern agp_letters_t agp_lt;
extern void (*agp_part_in)(int track, int letter);
extern int (*agp_part_kit)(int track, int letter);

#define AGL_SNAP 24                    /* the same as numbers, for the picture the screens get: in order, one kept free after the clock */
float *agp_letters_snap(float *p);     /* -> past them */
#endif
