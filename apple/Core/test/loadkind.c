/* One module, with its knobs and sounds, for loadtest.c: compiled once for each module of modules/ (load.sh), round the gen.h that
 * modules/kit/check.py --header writes. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky) */
#include "agm.h"
#include "gen.h"
#include "loadtest.h"
static load_kind K;
load_kind *LOAD_KIND(void)
{
  static glow_agm_row row[N_ROWS + 1];
  for (int i = 0; i < N_ROWS; i++) row[i] = (glow_agm_row){ ROWS[i].def, ROWS[i].min, ROWS[i].max, ROWS[i].log, ROWS[i].steps };
  K = (load_kind){ MODULE_ID, { &M, row, N_ROWS, N_SOUND_IN, N_SOUND_OUT, N_CONTROL_OUT }, N_SOUNDS, SOUND_NAME, &SOUND_KNOBS[0][0], sizeof SOUND_KNOBS[0] / sizeof(float), N_NOTES_IN };
  return &K;
}
