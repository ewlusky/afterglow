/* GlowCore – big sample sets kept decoded in a folder and read from there while they sound.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * A sampled grand can be a gigabyte: more than an app may hold in memory, and nothing to the device's storage. So a big
 * set is decoded once into a file of plain 16-bit samples, and the file is mapped: the system reads a piece of it when it
 * is first touched, and may let go of it again when memory is short. Two things keep the audio thread from ever waiting
 * for the storage: the first quarter second of every zone is held in memory from the start, and a thread of the store's own,
 * told of each note as it begins, reads the rest of its zones ahead of it.
 *
 * The folder is a cache: whatever is in it can be made again from the zips. */
#ifndef GLOW_STORE_H
#define GLOW_STORE_H
#include "glow_packs.h"

#ifdef __cplusplus
extern "C" {
#endif
#if defined(__clang__)
#pragma clang assume_nonnull begin
#endif

typedef struct glow_store glow_store;
typedef struct glow_kept glow_kept;

/* dir: a folder of the store's own, which is there already. most: the bytes its files may take together; the ones asked for
   longest ago make way. big: a set of fewer bytes than this is better left in memory (glow_store_wants). The store must
   outlive what it hands out. 0: no memory. */
glow_store *GLOW_NULLABLE glow_store_open(const char *dir, uint64_t most, uint64_t big);
int glow_store_wants(const glow_store *st, uint64_t bytes);
void glow_store_close(glow_store *GLOW_NULLABLE st);

/* The set (id: what it goes by) as a file: made now if it is not there, one sample in memory at a time. 0 and *why: it is
   larger than the store may be, or the storage is full. One thread at a time per store is let in; the others wait. */
glow_kept *GLOW_NULLABLE glow_store_keep(glow_store *st, const char *id, glow_samples *set, const char *GLOW_NULLABLE *GLOW_NULLABLE why);
/* A sample's channel, to be read until glow_store_drop. */
const int16_t *glow_kept_pcm(const glow_kept *k, int sample, int channel);
/* What of it stays in memory (the zones' beginnings), bytes. */
uint64_t glow_kept_held(const glow_kept *k);
/* The audio thread: this key begins now, so its zones are read ahead. Never waits. */
void glow_kept_note(glow_kept *k, int key, int velocity);
/* Not the audio thread. The file stays for the next time. */
void glow_store_drop(glow_kept *GLOW_NULLABLE k);

#if defined(__clang__)
#pragma clang assume_nonnull end
#endif
#ifdef __cplusplus
}
#endif
#endif
