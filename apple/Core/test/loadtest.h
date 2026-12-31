/* What loadtest.c knows of a module. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky) */
#include "glow_agm.h"
#include <stddef.h>
typedef struct { const char *id; glow_agm_kind kind; int sounds; const char *const *name; const float *knobs; size_t wide; int notes; } load_kind;
