/* trio_read.c - does TRIO's reader take every preset of a folder? Prints sums only: how many files, how many pairs, how
 * many depths, and the names or words it did not know with how many files hold each. Never a preset's name or values.
 *   trio_read FILE [FILE ...]        (the shell or a script lists the files)
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "../trio_int.h"
#include <stdio.h>

int main(int argc, char **argv) {
  static tr_patch pt; static char names[256][48]; static int count[256]; int nn = 0;
  long files = 0, bad = 0, pairs = 0, mods = 0, short_of = 0, with_unknown = 0, most = 0, past = 0;
  for (int a = 1; a < argc; a++) {
    FILE *f = fopen(argv[a], "rb"); long n; char *buf; int got = 0;
    if (!f) { bad++; continue; }
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    buf = malloc((size_t)n + 1);
    if (!buf || fread(buf, 1, (size_t)n, f) != (size_t)n) { bad++; fclose(f); free(buf); continue; }
    fclose(f); files++;
    if (tr_parse(&pt, buf, (size_t)n)) { bad++; free(buf); continue; }
    free(buf);
    for (int p = 0; p < P_COUNT; p++) { got += pt.got[p]; if (pt.base[p].unit == U_PAST) past++; }
    for (int i = 0; i < pt.nmods; i++) if (pt.mods[i].to.unit == U_PAST) past++;
    if (got != P_COUNT) short_of++;
    pairs += pt.npairs; mods += pt.nmods; if (pt.nmods > most) most = pt.nmods;
    if (pt.nunknown) with_unknown++;
    for (int i = 0; i < pt.nunknown && i < TR_UNKNOWN; i++) {
      int k = 0;
      while (k < nn && strcmp(names[k], pt.unknown[i])) k++;
      if (k == nn && nn < 256) { strcpy(names[nn], pt.unknown[i]); nn++; }
      if (k < 256) count[k]++;
    }
  }
  printf("%ld files read, %ld not presets or unreadable\n", files, bad);
  printf("%ld pairs, %ld depths (the most in one file: %ld), %ld values written past an end\n", pairs, mods, most, past);
  printf("%ld files lack one of the %d controls, %ld files hold a name or word the reader does not know\n", short_of, (int)P_COUNT, with_unknown);
  for (int k = 0; k < nn; k++) printf("  not known: %s (%d)\n", names[k], count[k]);
  return bad || short_of || with_unknown ? 1 : 0;
}
