/* AFTERGLOW – AFTERGLOW GRID on the pad: our own Lightpad program, loaded into the pad's memory every time it links.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * As ROLI's NOISE app did: the pad in ROLI's API mode, our program put into its RAM (never saved as its default, never
 * its firmware: when the pad is unplugged or let go it runs its own program again), then the pad painted by AFTERGLOW.
 * The program (pad/AfterglowGrid.littlefoot) plays like ROLI's Note Grid with full MPE, bends light touches up, glows
 * under the lightest tap, sweeps across on a new screen and reports its side button instead of changing its grid.
 *
 * The bytes follow ROLI's roli_blocks_basics (ISC, (c) 2020 ROLI Ltd): sharedDataChange packets of program + heap,
 * acknowledged one at a time (resent after 250 ms), programEvent messages into the program's handleMessage. ag_pad.c
 * sets the pad up first and keeps pinging it; its apad_hook hands this module the pad's ACKs, events and button.
 * Main loop only, like ag_pad.c. */
#ifndef AG_GRID_H
#define AG_GRID_H
#include <stdint.h>

enum { AGRID_OFF, AGRID_WAIT, AGRID_API, AGRID_LOAD, AGRID_HELLO, AGRID_ON, AGRID_FAIL };
typedef struct {
  int32_t state;                      /* AGRID_* */
  int32_t version;                    /* the program's version, as it answered PING */
  int32_t held;                       /* the side button is down now */
  uint32_t down_n, up_n;              /* side button presses and releases (AGRID_ON) */
  uint32_t t_down;                    /* when it went down (ms) */
  uint32_t packets, resends, events;  /* sent: heap packets (with the upload), of those resent, program events */
  int32_t fail;                       /* why it gave up: 1 no ACK, 2 no answer to PING */
} agrid_state_t;
extern agrid_state_t agrid;

/* pad words (25 a screen, pad 0 top left, row by row): the pad's own colour and look */
#define AGRID_OWN        0x80000000u                  /* RRGGBB is the pad's own colour (else the grid's colours) */
#define AGRID_LOOK(l)    ((uint32_t)((l) & 7) << 24)  /* 0 gradient, 1 solid, 2 outline, 3 pulsing, 4 blinking, 5 dark */
enum { AGRID_GRADIENT, AGRID_SOLID, AGRID_OUTLINE, AGRID_PULSE, AGRID_BLINK, AGRID_DARK };
enum { AGRID_UP, AGRID_DOWN, AGRID_LEFT, AGRID_RIGHT, AGRID_NONE = -1 };

void agrid_enable(int on);            /* load it at all (default on) */
void agrid_link(int on, uint32_t ms); /* the pad linked (1) or went (0): with apad_link */
/* the next SysEx for the pad (its length, at most cap, 40..256), 0: nothing now. The app sends apad_next's when this
   has nothing. */
int  agrid_next(uint32_t ms, uint8_t *out, int cap);
void agrid_hook(int type, uint32_t a, uint32_t b, uint32_t c, uint32_t ms);   /* apad_hook: what the pad said */

void agrid_screen(const uint32_t *words, int n, int sweep);   /* a whole screen: pads 0..n-1 (the rest plain), then a sweep */
void agrid_colours(uint32_t root, uint32_t scale, uint32_t out);   /* the melodic grid's root, scale and other notes */
void agrid_touch(int curve, int floor_pc, int glow, int glow_floor_pc);   /* 'SENS' + 'GLOW' (defaults 3, 25, 64, 40) */

/* (0.5, the program's version 2) a screen of the host's own: 'MODE' 1 makes the pad draw the 25 words of agrid_screen
   as they are (5 x 5 whatever its grid) and send every touch here instead of playing it; 'MODE' 0 plays again. A touch
   keeps the mode it began in to its end. */
#define AGRID_SCREENS 2                                /* the program's version that has them */
#define AGRID_COLUMNS 3                                /* (0.6) and its chord columns: 'MODE' 2 draws the words as seven
                                                          columns of three zones and a strum strip (pad/AfterglowGrid) */
#define AGRID_LANES 4                                  /* (0.7) and its arp lanes: 'MODE' 3 draws the words as three
                                                          lanes of steps and runs their playheads itself */
void agrid_mode(int screen);                           /* 0 play, 1 the 5 x 5, 2 the chord columns, 3 the arp lanes */
typedef struct { uint8_t kind, id; uint16_t x, y, z; } agrid_tch;   /* kind 1 down, 2 moved, 3 up; x, y 0..2000 from
                                                                        the top left; z 0..1000 (down: the strike, moved:
                                                                        the pressure, up: the lift) */
int  agrid_touch_get(agrid_tch *t);                    /* the next touch on a host screen (1), or none (0) */
#ifdef PLAT_HOST
void agrid_host_on(int version, uint32_t ms);          /* (the simulator) the program loaded and answering, every packet
                                                          ACKed: what a pad running it would do */
#endif

/* the encoders (the bench checks them against the PC tool's bytes, pad/host/lpproto.mjs) */
int  agrid_enc_heap(int packet, int offset, const uint8_t *data, int n, int last, uint8_t *out);
int  agrid_enc_fill(int packet, int offset, int count, int last, uint8_t *out);   /* count zeros at offset */
int  agrid_enc_event(uint32_t a, uint32_t b, uint32_t c, uint8_t *out);
int  agrid_chunk(int offset, int cap);                            /* program bytes that fit a packet at offset */
#endif
