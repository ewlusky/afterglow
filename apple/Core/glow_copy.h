/* GlowCore – what every file of one copy of the engine starts with (through copies/glowN.h, which says which copy).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * The engine keeps its state in plain globals: one engine in a program. A native app needs two (the copy that plays
 * and the copy the screens read, exactly as a page has them) and later more (several Audio Units in one host). So the
 * engine's files are compiled once for each copy with every name they share renamed (glow_rename.h, made by
 * tools/gen.sh), and nothing in app/ or ipad/core changes for it. */
#ifndef GLOW_COPY
#error "copies/glowN.h says which copy this is"
#endif
#include "glow_build.h"
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "glow_rename.h"
