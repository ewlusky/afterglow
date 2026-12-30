/* GlowCore – MADE by apple/tools/hubgen.py from the hub tables: do not edit (python3 apple/tools/hubgen.py).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * The module hub's numbers (ADR-001 D3). Included under AG_HUB; PE_* here are past PE_LAST's tail and
 * AGM_* are the destinations PE_MOD's a names. */
#ifndef GLOW_HUB_GEN_H
#define GLOW_HUB_GEN_H

#define PE_HUB 224
#define PE_MOD 224
#define PE_MOD_REST 225
#define PE_WRITE 226

enum {
  AGM_MACRO = 0,
  AGM_LEVEL = 16,
  AGM_PAN = 20,
  AGM_FX_X = 32,
  AGM_FX_Y = 40,
  AGM_FX_Z = 48,
  AGM_GV_DENS = 64,
  AGM_N = 96
};

#endif
