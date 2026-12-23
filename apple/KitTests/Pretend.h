/* GlowKit's tests – a pretend Lightpad and a pretend LUMI keyboard for Swift, and the pack reader's judge (this test
 * bundle's bridging header).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * The two of Core/test/roli_fakes.h, which the C tests drive directly (Core/test/rolitest.c). Here each stands behind
 * a Core MIDI source and destination in a simulator (RoliTests.swift), so that the apps' own Core MIDI code is what
 * finds it, sets it up and lights it. One thread at a time on a pretend instrument. */
#ifndef PRETEND_H
#define PRETEND_H
#include <stdint.h>

typedef struct pretend pretend;
pretend *pretend_pad(void);            /* a Lightpad as ROLI Dashboard left it; it knows AFTERGLOW GRID's bytes */
pretend *pretend_keys(int index);      /* a LUMI with a person's own settings, as block `index` */
pretend *pretend_pad_serial(const char *serial);   /* a second Lightpad: one with another serial (16 characters, LPM...) */
/* Blocks snapped together, on one port: the keyboard on the cable, a Lightpad on its left edge (it becomes block 11)
   and, if given, one on its right edge (block 12). The port's bytes go through what this gives; each block is still
   asked about by its own pretend, which must outlive it. */
pretend *pretend_snapped(pretend *keys, pretend *left, pretend *right);
void pretend_free(pretend *p);
void pretend_at(pretend *p, uint32_t ms);                                    /* time passes */
void pretend_receive(pretend *p, const uint8_t *msg, int n, uint32_t ms);   /* a whole SysEx from the host */
int pretend_take(pretend *p, uint8_t *out, int cap);                         /* its next answer -> its length, 0: none */
void pretend_press(pretend *p, int down);                                    /* the pad's side button */
int pretend_config(const pretend *p, int id);                                /* a setting as it has it now */
int pretend_sets(const pretend *p);                                          /* settings written to it */
int pretend_running(const pretend *p);                                       /* the pad: our program is in place and runs */
uint32_t pretend_word(const pretend *p, int i);                              /* the pad: the i-th of its screen's 25 words */
const char *pretend_bad(const pretend *p);                                   /* what it must never get, if it got any; else "" */

/* Core/test/packtest.c, built into this bundle (-DPACKTEST_LIB): the pack reader as Xcode builds it for a device,
   against the pages' own answers. dir: what `node apple/Core/test/packgold.mjs` made. 0 when all is as the pages
   have it; what differs is printed. */
int packtest_run(const char *dir);

#endif
