/* AFTERGLOW for the FM-1 – the player: what a finger on the pad, a key of the FM-1 and a note from a keyboard mean.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * It knows no hardware. The app hands it MIDI as it comes in (agp_midi, agp_midi_pad) and what the panel's keys did
 * (agp_post), and it tells the sound engine what to play (ag_note_*). The pad and the keys play the selected track, as
 * NOISE's instrument; the pad's side button selects the next one.
 *
 * Who writes what: everything here runs in the audio interrupt (agp_block, then agp_midi, both before ag_block_begin),
 * but agp_post, which the app calls (its tick, and its main loop with the tick locked out). The main loop writes agp_set
 * and reads agp_st; every shared value is 32 bits wide and has one writer. */
#ifndef AG_PLAY_H
#define AG_PLAY_H
#include "ag_engine.h"

#define AGP_SCALES 10
extern const char *const AGP_SCALE_NAME[AGP_SCALES];   /* the order ag_pad.c's apad_scale_id expects */
extern const char *const AGP_KEY_NAME[12];
#define AGP_KEYS 27

/* ---- what the main loop sets (it alone writes these) --------------------------------------------------------- */
typedef struct {
  volatile int32_t key_press;         /* 1: a key's own pressure counts (the FM-1's keys feel it) */
  volatile int32_t octave;            /* the keys' octave, -2..2 */
  volatile int32_t mpe;               /* 0 AUTO (MIDI channel 1 = a keyboard, 2-16 = the pad), 1 every channel is the pad, 2 none is */
  volatile int32_t bend;              /* what a full pitch bend means: 0 AUTO (48, or what the pad says), 1..5 = 2 12 24 48 96 semitones */
  volatile int32_t slide_abs;         /* slide: 0 from where the finger landed, 1 from the middle of the pad */
  volatile int32_t key, scale, grid_oct;   /* 0..11, 0..AGP_SCALES-1, -2..2 (the pad's lowest row) */
  volatile int32_t pad_link;          /* 1: a ROLI pad is linked and AFTERGLOW set it up: every channel it sends on is a finger */
  volatile int32_t pad_notes;         /* the 5 x 5: 0 every note, the scale lit (NOISE); 1 only the scale's notes */
  volatile int32_t slide_rel;         /* 1: the pad measures slide from where the finger landed (64 there) */
  volatile int32_t tr_oct[AG_TRACKS]; /* each track's octave, -2..2 */
} agp_set_t;
extern agp_set_t agp_set;

/* ---- the panel, main loop -> player ----------------------------------------------------------------------------- */
enum { PE_KEY = 1,                    /* a = key 0..26 (0 = F3), b = velocity 1..127, 0 = let go */
       PE_KPRESS,                     /* a = key, b = how much harder than it rests, 0..127 */
       PE_SELECT,                     /* a = the track to select, 0..3 */
       PE_LINK_LOST,                  /* the pad or the keyboard went away: let its notes go */
       PE_SIDE,                       /* the pad's side button: the next track (NOISE's next instrument) */
       PE_SUSTAIN,                    /* a = 1: notes ring on after the finger or the key lets go; 0: they all let go now */
       PE_TRACK_OFF,                  /* a = track: its notes let go (its sound changed) */
       PE_DEMO,                       /* a = 1: the selected track plays a phrase of its own, round and round (PLAY: what a
                                         sound is, heard without a pad); 0: it stops */
       PE_FX,                         /* a = an FX slot 0..6 (ag_fx.h), b = 1 touched, 0 let go */
       PE_PANIC };                    /* everything stops, now */
void agp_post(int ev, int a, int b);  /* the app's 1 kHz tick, or the main loop with the tick locked out */

/* ---- for the screen (the player writes) ------------------------------------------------------------------------- */
enum { TM_STRIKE, TM_PRESS, TM_GLIDE, TM_SLIDE, TM_LIFT, TM_COUNT };
enum { SAY_NONE, SAY_SIDE, SAY_SUSTAIN, SAY_COUNT };
typedef struct {
  volatile int32_t sel;               /* the selected track */
  volatile int32_t bend_st;           /* semitones a full bend means now */
  volatile int32_t say, say_arg;      /* SAY_*, and its argument */
  volatile uint32_t say_n;            /* counts the messages: a change is a new one */
  volatile uint32_t midi_n, surf_n;   /* MIDI messages in, and those of them that were fingers */
  volatile uint32_t mpe_seen;         /* bit c: a finger played on MIDI channel c + 1 */
  volatile int32_t fingers;           /* fingers on the pad now */
  volatile int32_t sustain;           /* notes ring on (ARP held, or the sustain pedal) */
  volatile float tm[TM_COUNT];        /* the last touch: strike, press, glide (semitones), slide, lift */
  volatile uint32_t notes_n;          /* notes started (a test can count them) */
  volatile int32_t demo;              /* the phrase plays */
} agp_state_t;
extern agp_state_t agp_st;

/* ---- the block (audio interrupt) -------------------------------------------------------------------------------- */
void agp_init(float sr);
void agp_block(int frames);           /* first: the panel's events */
void agp_midi(int status, int d1, int d2);       /* then every MIDI message that came in (status with its channel) */
void agp_midi_pad(int status, int d1, int d2);   /* the same for a message from the linked pad: every channel a finger */
/* what the pad should show now (the main loop reads it for ag_pad.c): its grid (4 or 5 pads a side), hide mode, and
   the key and octave its lowest note comes from (a kit: 0 and 0, so that the 4 x 4 starts at its first drum, C1) */
void agp_pad_wants(int32_t *grid, int32_t *hide, int32_t *key, int32_t *oct);

/* ---- the grid, for the picture and the pad's colours (they only read) ----------------------------------------- */
int   agp_grid_n(void);                                   /* pads a side: 5 or 4 (a kit) */
int   agp_grid_note(int track, int col, int row);         /* the note a pad plays (row 0 = the bottom one) */
void  agp_note_pos(int track, int note, float pitch, float *u, float *v);   /* where a sounding note sits, in pads */
int   agp_in_scale(int note);
int   agp_is_root(int note);
int   agp_key_note(int key);                              /* the note a key of the FM-1 plays now */

#endif
