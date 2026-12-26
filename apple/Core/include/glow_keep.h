/* GlowCore – a song kept in a file (glowcore.h glow_song_*), so that it outlives the app.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * Two files: PATH, the song as it was last kept, and PATH.before, the last song with a loop in it that PATH held before
 * that. A song is written whole under a third name, sent to the storage, and only then takes PATH's place, so whatever
 * ends the program in the middle (a crash, iOS, a full disk) leaves a whole song to be found: the new one or the last. Each file
 * says how long it is and carries sums (CRC-32) of itself: one that was cut short or damaged is known for it and
 * not played.
 *
 * What stands in PATH is never written over unseen. A whole song goes to PATH.before (one with no loop does not: it
 * would push out the last one that had any); a damaged file is no loss; one that cannot be read at this moment (iOS keeps
 * files shut until a device is first unlocked) stays, and the new song is not kept yet.
 *
 * Any one thread at a time for one PATH; never the audio thread. Nothing here knows an engine. */
#ifndef GLOW_KEEP_H
#define GLOW_KEEP_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#if defined(__clang__)
#pragma clang assume_nonnull begin
#define GLOW_KEEP_NULLABLE _Nullable
#else
#define GLOW_KEEP_NULLABLE
#endif

/* The song kept. loops: how many it has (glow_song_loops). 0; else an errno (ENOSPC: the disk is full ...), and what was
   kept before is there as it was. */
int glow_keep_write(const char *path, const uint8_t *song, int n, int loops);

enum { GLOW_KEEP_LAST, GLOW_KEEP_BEFORE };      /* which: PATH, or PATH.before */
enum { GLOW_KEEP_NONE = 0, GLOW_KEEP_WHOLE = 1, GLOW_KEEP_DAMAGED = 2, GLOW_KEEP_SHUT = 3 };   /* SHUT: there may be one, but it
                                                   cannot be read now */
/* -> GLOW_KEEP_*; WHOLE: *song has its *n bytes, malloc'd and the caller's (free) */
int glow_keep_read(const char *path, int which, uint8_t *GLOW_KEEP_NULLABLE *GLOW_KEEP_NULLABLE song, int *n);
/* PATH out of the way, to PATH.other1 (or 2 ... 9, the first that is free), so that nothing is written over it: a whole
   file whose song this build's engine does not take (a newer version's), or one that could not be read until there were
   new loops. 0, or an errno: it is still there */
int glow_keep_aside(const char *path);

#if defined(__clang__)
#pragma clang assume_nonnull end
#endif
#ifdef __cplusplus
}
#endif
#endif
