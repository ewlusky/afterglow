/* trio_todo.c - which parts TRIO does not play yet, over a folder of presets. Prints sums only: how many files load,
 * how many play whole, and each missing part with how many files need it. Never a preset's name or values.
 *   trio_todo FILE [FILE ...]
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "../trio.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
  static char names[64][96]; static int count[64]; int nn = 0; long files = 0, bad = 0, whole = 0;
  trio *t = trio_new(44100);
  for (int a = 1; a < argc; a++) {
    FILE *f = fopen(argv[a], "rb"); long n; char *buf;
    if (!f) { bad++; continue; }
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    buf = malloc((size_t)n + 1);
    if (!buf || fread(buf, 1, (size_t)n, f) != (size_t)n) { bad++; fclose(f); free(buf); continue; }
    fclose(f); buf[n] = 0; files++;
    if (trio_load(t, buf, (size_t)n)) { bad++; free(buf); continue; }
    free(buf);
    if (trio_todo(t) == 0) whole++;
    for (int i = 0; i < trio_todo(t); i++) {
      const char *w = trio_todo_name(t, i); int k = 0;
      if (!w) continue;
      while (k < nn && strcmp(names[k], w)) k++;
      if (k == nn && nn < 64) { snprintf(names[nn], sizeof names[nn], "%s", w); nn++; }
      if (k < 64) count[k]++;
    }
  }
  printf("%ld files, %ld not loaded, %ld play whole\n", files, bad, whole);
  for (int k = 0; k < nn; k++) printf("%5d  %s\n", count[k], names[k]);
  trio_free(t); return 0;
}
