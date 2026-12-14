/* AFTERGLOW for the FM-1 – the pad's own settings: AFTERGLOW sets a ROLI Lightpad up itself, every time it links.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * A Lightpad keeps the settings it was last given (by ROLI Dashboard, NOISE, any app): single-channel or MPE, its
 * sensitivities, its key, scale and grid. AFTERGLOW no longer hopes they are right. It writes them with ROLI's
 * BLOCKS SysEx (a 16-byte "setConfig" a setting), reads back the ones that matter, and keeps the pad's key, scale,
 * octave and grid in step with its own: the pad's own lights then show AFTERGLOW's key and scale. The pad's side
 * button writes the grid setting itself, so a grid that changes under us is the side button: it is counted.
 *
 * The message formats follow ROLI's roli_blocks_basics protocol headers (ISC licence, Copyright (c) 2020 ROLI Ltd):
 *   host -> pad  F0 00 21 10 77 <index> <payload: a bit stream, 7 bits a byte, low bits first> <checksum> F7
 *   pad -> host  F0 00 21 10 77 <0x40 | index> <32-bit time> <messages ...> <type 0> <checksum> F7
 *
 * No hardware here: the app gives it the time and the SysEx that came in, and sends what apad_next hands out. Every
 * function is called from the app's main loop only (apad_rx with a message the render put aside). */
#ifndef AG_PAD_H
#define AG_PAD_H
#include <stdint.h>

/* the settings AFTERGLOW keeps on the pad (ROLI's config item numbers in APAD_ID) */
enum { APAD_MPE, APAD_CH_LO, APAD_CH_HI, APAD_BEND, APAD_SLIDE_CC, APAD_SLIDE_MODE, APAD_FIXED_VEL,
       APAD_SENS_STRIKE, APAD_SENS_GLIDE, APAD_SENS_SLIDE, APAD_SENS_PRESS, APAD_SENS_LIFT,
       APAD_SCALE, APAD_HIDE, APAD_KEY, APAD_OCTAVE, APAD_GRID, APAD_N };
extern const uint8_t APAD_ID[APAD_N];
#define APAD_UNKNOWN (-1000)

enum { APAD_ASK_NOT_YET, APAD_ASK_YES, APAD_ASK_API, APAD_ASK_NO };   /* does the pad answer what we ask? */
/* (0.10) what the device that linked is: only a Lightpad gets AFTERGLOW's settings and its program. ROLI's other BLOCKS
   take the same setting numbers for other things and keep them (a LUMI keyboard, now the ROLI Piano M: 5 is its
   transpose, 20 its mode, 4 its octave), and a MIDI keyboard of anyone's has no use for ROLI's SysEx */
enum { APAD_KIND_ASKING, APAD_KIND_PAD, APAD_KIND_OTHER };
typedef struct {
  int32_t linked;                     /* a pad is linked */
  int32_t kind;                       /* APAD_KIND_*: its name says Lightpad, or ROLI's topology does (its serial) */
  char serial[17];                    /* the block's serial, as its topology gave it ("LPM...": a Lightpad M) */
  int32_t answers;                    /* APAD_ASK_* */
  int32_t got[APAD_N];                /* what the pad said it has (APAD_UNKNOWN: not said yet) */
  uint32_t side_n;                    /* side button presses seen */
  uint32_t sent_n, heard_n;           /* SysEx sent to the pad, and BLOCKS messages heard from it */
  int32_t set_done;                   /* every wanted setting has been sent at least once since the link */
} apad_state_t;
extern apad_state_t apad;

void apad_link(int on, uint32_t ms);  /* a pad linked (1) or went away (0): everything is sent again on the next link */
void apad_named(const char *name);    /* the linked device's own name (its USB product string, its Bluetooth name): with
                                         "Lightpad" in it, the pad at once; else it is asked what it is (ROLI's topology:
                                         a serial LPB or LPM is a Lightpad), and what does not answer in 2 s is not one */
void apad_want(int item, int32_t v);  /* the value AFTERGLOW wants on the pad; it goes out when it differs */
int  apad_next(uint32_t ms, uint8_t *out);   /* the next SysEx to send now (its length, at most 24), 0: nothing yet */
void apad_rx(const uint8_t *m, int n, uint32_t ms);   /* a whole SysEx (F0 .. F7) that came from the pad */
void apad_feel(int feel);             /* 0 SOFT, 1 MEDIUM, 2 FIRM: the pad's strike, press and lift sensitivities */
int  apad_scale_id(int ag_scale);     /* AFTERGLOW's scale (AGP_SCALE_NAME order) -> ROLI's scale number */
void apad_api(void);                  /* ROLI's API mode was asked for (ag_grid.c): keep it alive with a ping a second */
/* every ACK (0x02, a = packet), button (0x20 down / 0x21 up, a = button) and program event (0x28, a b c) the pad sends */
extern void (*apad_hook)(int type, uint32_t a, uint32_t b, uint32_t c, uint32_t ms);

/* the bare encoder (the bench checks its bytes against messages captured from real ROLI devices) */
int  apad_enc_set(int item_id, int32_t v, uint8_t *out);     /* setConfig */
int  apad_enc_ask(int item_id, uint8_t *out);                /* requestConfig */
int  apad_enc_cmd(int cmd, uint8_t *out);                    /* device command: 0 begin API, 2 end API, 3 ping */

#endif
