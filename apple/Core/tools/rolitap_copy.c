/* GlowCore's tools – one copy of the engine's table for rolitap (built once for each copy: -DGLOW_COPY=0, 1).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 * copies/glowN_table.c finds a copy's state between the ends of two sections of its own, so that an engine opened
 * again starts as the program found it. Windows has no sections of that kind, and rolitap opens its one engine once:
 * here a copy's state is where the compiler put it, and the table says there is nothing to put back. */
#ifndef GLOW_COPY
#error "rolitap.sh says which copy: -DGLOW_COPY=0 or 1"
#endif
#include "../glow_engine.h"
#include "../glow_rename.h"
static unsigned char none[1];
#define GLOW_BSS_A none
#define GLOW_BSS_Z none
#define GLOW_DATA_A none
#define GLOW_DATA_Z none
#include "../glow_table.inc"
