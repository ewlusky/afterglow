/* GlowCore's tests – no engine at all, for a program that reads packs and plays nothing (packtest's "real", the judge of
 * a person's own packs, which must also build where the engine's copies do not: a Windows PC has no sections of the
 * kind they are kept in). It takes the place of the files in copies/; glow_open then finds no engine and opens none.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky). */
#include "../glow_engine.h"
#include <stddef.h>
const glow_engine *GLOW_NONNULL const glow_copies[1] = { 0 };
const int glow_copies_n = 0;
#ifdef _WIN32
/* (Windows' C library has no aligned_alloc; glow_open asks for an engine's memory with it, and here never comes to) */
void *aligned_alloc(size_t alignment, size_t size);
void *aligned_alloc(size_t alignment, size_t size) { (void)alignment; (void)size; return 0; }
#endif
