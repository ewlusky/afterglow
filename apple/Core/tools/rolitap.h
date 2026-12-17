/* GlowCore's tools – what every file of rolitap is built with before its first line (rolitap.sh: -include).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 * Windows' C library has no aligned_alloc; glowcore.c and glow_roli.c ask for memory with it. rolitap.c has one. */
#ifndef ROLITAP_H
#define ROLITAP_H
#include <stddef.h>
void *aligned_alloc(size_t alignment, size_t size);
#endif
