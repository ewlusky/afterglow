/* the engine's own room (ag_engine.c, #included) given one click: its left answer as 32-bit floats on stdout.
   room [SPACE [DENSE]]; DENSE 1 needs -DAG_ROOM_DENSE and an engine that has the switch (afterglow, 22 Dec 2026). */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "ag_engine.c"
int main(int c, char **v)
{
  static float l[AG_BLOCK], r[AG_BLOCK];
  ag_engine_init(48000.0f);
  ag_prm.space = c > 1 ? (float)atof(v[1]) : 0.5f; ag_prm.volume = 1.0f;
#if defined(AG_ROOM_DENSE) && defined(DF_MS)        /* (an engine that has the switch) */
  ag_prm.dense = c > 2 && atoi(v[2]);                    /* (room SPACE 1: the dense room, where the engine has one) */
#else
  if (c > 2 && atoi(v[2])) { fprintf(stderr, "room: this engine has no dense room\n"); return 2; }
#endif
  for (int b = 0; b < 48000 * 4 / AG_SUB; b++) {
    ag_block_begin(AG_SUB); ag_block_voices(0, 0, 0); ag_block_voices(0, 0, 1);
    if (b == 40) { BUS[0].x[B_REV][0] = 0.5f; BUS[0].used[B_REV] = 1; }
    ag_block_end(l, r);
    if (b >= 40) fwrite(l, sizeof(float), AG_SUB, stdout);
  }
  return 0;
}
