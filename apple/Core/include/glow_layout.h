/* glow_layout.h - a touch layout for every sound. A layout splits a 15 x 15 surface (a Lightpad, or the same square on a
 * screen) into zones: a grid of notes, a strip, an XY square, a button. Fingers go in, notes and control values come
 * out, and so does the picture to show. The rules are in ../touch/layouts.md, the seven layouts the apps come with below
 * (../touch/glow_made.c), and glow_play.h plays one on the engine. It knows nothing of the engine and allocates nothing;
 * one glow_lay is one thread's.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#ifndef GLOW_LAYOUT_H
#define GLOW_LAYOUT_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define GLOW_LAY_CELLS 15        /* the surface: 15 x 15 cells (lights), x to the right, y DOWN from the top left */
#define GLOW_LAY_ZONES 6         /* zones in one layout */
#define GLOW_LAY_FINGERS 16      /* fingers at once: ids 0..15 */
#define GLOW_LAY_CONTROLS 4      /* control numbers 0..3: the sound's three macros, and the hold pedal */
#define GLOW_LAY_EVENTS 48       /* room a caller gives for one call's events: with less, a note's end can be lost */

enum { GLOW_Z_NONE, GLOW_Z_GRID, GLOW_Z_STRIP, GLOW_Z_XY, GLOW_Z_BUTTON };      /* glow_zone.kind */
enum { GLOW_G_SMOOTH, GLOW_G_STEP, GLOW_G_STILL };                              /* glow_zone.glide */

typedef struct {
  uint8_t kind;                  /* GLOW_Z_*; GLOW_Z_NONE: this entry is not used */
  uint8_t x, y, w, h;            /* its cells: x .. x + w - 1 across, y .. y + h - 1 down */
  /* a GRID */
  uint8_t cols, rows;            /* its pads (row 0 is the BOTTOM row, column 0 the left one) */
  uint8_t degrees;               /* 0: neighbours are a semitone (one step) apart; 1: only the scale's notes are there */
  uint8_t row_step;              /* how much higher each row starts, in the same unit; 0: an octave */
  int8_t  base;                  /* steps (semitones) from the home note to pad 0 (the bottom left one) */
  uint8_t glide;                 /* GLOW_G_* */
  float   soft;                  /* 0..1: how much the middle of a pad holds its pitch (GLOW_G_SMOOTH) */
  /* a STRIP, an XY (control across, control2 upwards) or a BUTTON */
  uint8_t control, control2;     /* 0..GLOW_LAY_CONTROLS - 1 */
  uint8_t spring;                /* 1: a STRIP or XY goes back to rest when it is let go */
  uint8_t grab;                  /* 1: a STRIP or XY moves by as much as the finger moves; 0: it jumps to the finger */
  uint8_t latch;                 /* 1: a BUTTON changes at each touch; 0: it is on while it is touched */
  float   rest;                  /* where a spring goes back to, 0..1 (both ways of an XY) */
} glow_zone;

typedef struct { const char *name; glow_zone zone[GLOW_LAY_ZONES]; } glow_layout;

/* what a layout is played with: the song's key and scale, the sound's colours */
typedef struct {
  int home;                      /* the MIDI note the zones count from (the key, in the sound's octave) */
  int steps;                     /* notes in an octave: 12, or another number with a tuning; 0 means 12; at most 32 */
  uint32_t scale;                /* bit i: step i above the home note is in the scale; none of the first steps bits: all of them */
  const float *tuning;           /* the pitch of each of the 128 MIDI notes, in semitones; 0: note n sounds pitch n. A held
                                    finger keeps this pointer: the table stays as it is until no finger is down (so for drums) */
  uint32_t col[2];               /* the sound's two colours, 0xRRGGBB */
  const uint32_t *drums;         /* 16 colours of a drum kit, by note from home; 0: not a kit */
  int tag;                       /* comes back in every event (the track, say) */
} glow_lay_key;

enum { GLOW_E_ON,                /* a note starts: note, pitch, v its strike. Its bend is 0, its slide 0.5, its press 0 */
       GLOW_E_OFF,               /* it ends: note, v the lift */
       GLOW_E_BEND,              /* v: semitones from the pitch it started at */
       GLOW_E_SLIDE,             /* v: 0..1, 0.5 where the finger landed */
       GLOW_E_PRESS,             /* v: 0..1 */
       GLOW_E_CONTROL };         /* control, v: 0..1 */
typedef struct {
  uint8_t what;                  /* GLOW_E_* */
  uint8_t id;                    /* the finger */
  uint8_t note;                  /* ON OFF BEND SLIDE PRESS: the note this finger holds */
  uint8_t control;               /* CONTROL */
  int tag;                       /* glow_lay_key.tag of the layout the finger landed on */
  float v, pitch;                /* pitch: ON only, in semitones */
} glow_lay_event;

typedef struct { uint8_t x, y, w, h; uint32_t rgb; } glow_lay_rect;

typedef struct {                 /* one finger */
  uint8_t down;                  /* it is on the surface */
  uint8_t live;                  /* it does something (0: it landed on nothing, or was silenced: ignored until it lifts) */
  uint8_t sounding, note;        /* it holds a note */
  uint32_t age;                  /* the layout it landed on (glow_lay.age then) */
  glow_zone zone;                /* that zone, copied: the layout may be gone by now */
  glow_lay_key key;              /* and its key, scale and colours */
  int row, col;                  /* the pad it landed on (GLOW_G_STEP: the one it is on) */
  float x0, y0, x, y;            /* where it landed, where it is (cells) */
  float bend, slide, press;      /* as last sent */
  float val[2];                  /* the values it moves, once its layout is gone */
  float reserve[8];              /* free for the implementation */
} glow_lay_finger;

typedef struct {
  glow_layout lay; glow_lay_key key; int any;      /* the layout now (any 0: none yet) */
  uint32_t age;                                    /* one more at each glow_lay_set */
  float value[GLOW_LAY_CONTROLS];                  /* where each control stands */
  int lead[GLOW_LAY_ZONES];                        /* the finger that moves this strip or XY, -1 none */
  glow_lay_finger f[GLOW_LAY_FINGERS];
  float reserve[16];
} glow_lay;

/* nothing set, nothing touched, the macros (controls 0..2) at 0.5, the pedal (3) at 0 */
void glow_lay_init(glow_lay *l);
/* another layout, key or sound from now on. Both are copied. Fingers that are down go on with what they landed on. */
void glow_lay_set(glow_lay *l, const glow_layout *g, const glow_lay_key *k);
/* a finger lands (z its strike), moves (z its pressure) or lifts (z its lift; x and y are not looked at).
   x, y in cells, 0..15, z 0..1 -> how many events were written to out (at most cap) */
enum { GLOW_T_DOWN = 1, GLOW_T_MOVE, GLOW_T_UP };
int glow_lay_touch(glow_lay *l, int phase, int id, float x, float y, float z, glow_lay_event *out, int cap);
/* every note ends and everything held goes back, now (the app goes away) -> events written */
int glow_lay_quiet(glow_lay *l, glow_lay_event *out, int cap);
/* a control was moved elsewhere (a knob on the screen, another sound): show it here. No event. */
void glow_lay_show(glow_lay *l, int control, float v);
/* the picture now, as rectangles in the order they are drawn -> how many (at most cap) */
int glow_lay_draw(const glow_lay *l, glow_lay_rect *out, int cap);

/* ---- the seven layouts the apps come with, one for each kind of sound, in the order of the engine's categories
   (ag_engine.h CAT_*). The top twelve rows play, the bottom three shape the sound, always in the same place. None draws
   more than GLOW_LAY_RECTS rectangles. ------------------------------------------------------------------------------ */
enum { GLOW_MADE_KEYS, GLOW_MADE_PLUCK, GLOW_MADE_BASS, GLOW_MADE_LEAD, GLOW_MADE_PAD, GLOW_MADE_FX, GLOW_MADE_DRUMS, GLOW_MADE_N };
#define GLOW_LAY_RECTS 25
extern const glow_layout GLOW_MADE[GLOW_MADE_N];

#ifdef __cplusplus
}
#endif
#endif
