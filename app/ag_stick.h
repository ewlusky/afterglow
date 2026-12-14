/* AFTERGLOW for the FM-1 – a sample bank made on the FM-1 itself from a USB stick's sound library (0.10).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * The stick holds a folder AFTERGLOW with a library file (.agl) per pack, made on a computer by tools/bank (agbank.mjs
 * stick) from a person's own sounds: each sound there as a one-sound bank (ag_bank.h) at each of seven sizes (its
 * zones, its rates, its loops' lengths: agbank's steps). The FM-1 lists them, a person picks up to 16, and the FM-1 makes
 * its bank of them: each sound at the biggest size that lets them all fit (agl_fit), copied in (agl_merge): their tables
 * first, each sound's zones and samples numbered on from the last one's, then their slices, then the header. Nothing is
 * decoded or coded on the FM-1. tools/bank/agl.mjs makes the same bytes (build.sh check holds them to it).
 *
 * A library file, little-endian:
 *   head      64 bytes (agl_head): "AGL1", version 1, its sounds, its steps (7), the index's end, the file's bytes, the
 *             index's CRC-32 (bytes 64 to the index's end), the pack's name, the CRC-32 of the head's first 60 bytes
 *   sounds    32 bytes each (agl_sound): name, category, kit, the steps it has, its two colours
 *   variants  steps x 16 bytes a sound (agl_var): a one-sound bank's offset in the file (0: none at that step), its bytes,
 *             zones, samples and tables' bytes
 *   banks     the one-sound banks
 * No hardware here: the app reads the stick and writes the flash through the callbacks; the bench, memory. */
#ifndef AG_STICK_H
#define AG_STICK_H
#include <stdint.h>
#include "ag_bank.h"

#define AGL_MAGIC   0x314C4741u        /* "AGL1" */
#define AGL_VERSION 1u
#define AGL_HEAD    64u
#define AGL_SOUND   32u
#define AGL_VAR     16u
#define AGL_STEPS   7
#define AGL_SOUNDS  64                 /* a library file's most */

typedef struct {                       /* 64 bytes */
  uint32_t magic, version;
  uint16_t n_sounds, n_steps;
  uint32_t index_end, file_bytes, icrc, rsv;
  char name[32];                       /* the pack's, 0-ended */
  uint32_t hcrc;
} agl_head;
typedef struct { char name[16]; uint8_t cat, kit, steps, pad; uint32_t col[2], rsv; } agl_sound;   /* 32 bytes */
typedef struct { uint32_t off, bytes; uint16_t nz, ns; uint32_t tables; } agl_var;                 /* 16 bytes */

/* the stick's bytes: file f (the app's own number for it) from off; the bank's bytes written at off. 0: done */
typedef int (*agl_rd)(void *ctx, int f, uint32_t off, void *dst, uint32_t n);
typedef int (*agl_wr)(void *ctx, uint32_t off, const void *src, uint32_t n);

int agl_head_ok(const agl_head *h, uint32_t file_bytes);   /* 0: a library head we read; else why not */
uint32_t agl_vars_at(const agl_head *h, int sound);        /* where a sound's variants are in its file */

typedef struct {                       /* a sound picked */
  uint8_t file, idx, step, pad;        /* its file, its number there, the step the fit chose */
  agl_var v[AGL_STEPS];                /* its variants (bytes 0: none at that step) */
} agl_pick;

uint32_t agl_bytes(const agl_pick *p, int n);              /* the bank's bytes, the sounds at the steps chosen */
uint32_t agl_fit(agl_pick *p, int n, uint32_t cap);        /* the steps: every sound at its best, then, while the bank is
                                                              too big, the one whose next size saves most goes down to it.
                                                              The bank's bytes; 0: it does not fit even at the smallest */

typedef struct {                       /* a bank being made */
  const agl_pick *p;
  int n, i, err;                       /* the sounds; the one being copied; what went wrong (< 0) */
  uint32_t total, tables, zones_at, samples_at, nz, ns;   /* the bank's layout */
  uint32_t at;                         /* the bytes of sound i's own bank done */
  uint32_t zb, sb, sl;                 /* its first zone and sample in the bank, where its slices go */
  uint32_t crc;                        /* its own CRC so far */
  uint32_t done;                       /* the stick's bytes copied, the sounds before i */
  agb_head h;                          /* its own header */
} agl_merge;
void agl_merge_begin(agl_merge *m, const agl_pick *p, int n);
/* a piece of the work, about budget bytes of the stick (buf: bufn bytes, 512 or more): 1 more to do; 0 done (the tables
   and the slices written: the header, last, is the caller's, from agl_merge_head); -1 the stick refused, -2 the flash, -3
   a sound's bank in the file is damaged */
int agl_merge_step(agl_merge *m, agl_rd rd, agl_wr wr, void *ctx, uint8_t *buf, uint32_t bufn, uint32_t budget);
uint32_t agl_merge_done(const agl_merge *m);               /* the stick's bytes copied so far (of agl_merge_all) */
uint32_t agl_merge_all(const agl_merge *m);
void agl_merge_head(const agl_merge *m, const char *name, uint32_t crc, agb_head *h);   /* the bank's header: crc = the
                                                              CRC-32 of its bytes after the header, as written */

#endif
