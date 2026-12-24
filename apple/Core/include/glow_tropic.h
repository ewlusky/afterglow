/* GlowCore – TROPIC, the Equator2 engine (tropic/), in a slot of the player's.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * glow_packs.h finds the Equator2 presets of a zip (glow_psound.preset). Here one is made into a sound for glow_put that
 * is its own engine with that preset in it: the track's notes, arps and loops play it, each note with its own glide,
 * press and slide, and its track's level, pan and mute and the FX pad are over it as over every sound. The track's three
 * knobs move its first three macros, from where the preset has them (the middle) to either end.
 *
 * A preset names its sample sets and wavetables by id, and they may lie in another zip (a library's zips share theirs):
 * so it is made with every zip that is open to look in. Nothing here touches a thread or a file; any thread may call it,
 * two at once for two sounds. */
#ifndef GLOW_TROPIC_H
#define GLOW_TROPIC_H
#include "glow_packs.h"

#ifdef __cplusplus
extern "C" {
#endif
#if defined(__clang__)
#pragma clang assume_nonnull begin
#endif

typedef struct glow_tropic_made {
  uint64_t bytes;                      /* what its samples and wavetables take */
  double lufs, gain;                   /* how loud a firm touch of middle C is, and the gain that brings it to the others' level */
  float load;                          /* the time that touch took to make, as a part of the time it lasts (this thread's) */
} glow_tropic_made;
/* The sound s (its preset is an entry of z), or 0 and why. shelf: the scans of every open zip, s's own first; they and
   their zips must stay open until this returns, not longer. budget: the most bytes its samples may take. */
glow_sound *GLOW_NULLABLE glow_tropic_prepare(const glow_zip *z, const glow_psound *s,
                                              const glow_scan *GLOW_NONNULL const *GLOW_NONNULL shelf, int n, float rate, double budget,
                                              glow_tropic_made *GLOW_NULLABLE made, char *GLOW_NULLABLE why, size_t why_size);

#if defined(__clang__)
#pragma clang assume_nonnull end
#endif
#ifdef __cplusplus
}
#endif
#endif
