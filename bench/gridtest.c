/* AFTERGLOW – the player's grid as text, for pad/test.sh to hold against ROLI's own grid code in ROLI's own VM.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *   gridtest     a line for each scale, key D, SCALE ONLY: ROLI's number for it, its name (_ for a space), the 25 notes from the bottom left */
#include <stdio.h>
#include "ag_play.h"
#include "ag_pad.h"
int main(void)
{
  ag_engine_init(44100.0f); agp_init(44100.0f);
  ag_prm.tr[0].sound = 0; agp_set.key = 2; agp_set.grid_oct = 0; agp_set.pad_notes = 1;
  for (int i = 0; i < AGP_SCALES; i++) {
    const int s = AGP_SCALE_MENU[i];
    agp_set.scale = s;
    printf("%d ", apad_scale_id(s));
    for (const char *c = AGP_SCALE_NAME[s]; *c; c++) putchar(*c == ' ' ? '_' : *c);
    for (int k = 0; k < 25; k++) printf(" %d", agp_grid_note(0, k % 5, k / 5));
    putchar('\n');
  }
  return 0;
}
