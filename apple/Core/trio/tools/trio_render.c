/* trio_render - play a preset through TRIO from a list of events into a file of raw samples (32-bit float, left and
 * right in turn), for the bench and for the judge that holds it against a recording of the original.
 *   trio_render PRESET EVENTS OUT.f32 [rate=44100] [seconds=last event + 2]
 * EVENTS, a line each: SECONDS KIND CH A [B]    KIND: on (key, strike 0-127), off (key, lift 0-127), press (0-127),
 *   cc (number, 0-127), bend (0-16383), macro (CH unused: A = 1..5, B = 0..100), tempo (A = bpm)
 * CH is the MIDI channel, 1..16. What the reader did not know and what the engine does not play yet goes to stderr.
 * The same form as solo_render, so one judge drives both. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "../trio.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { double t; char kind[8]; int ch; double a, b; int seq; } ev;
static int cmp(const void *x, const void *y) { const ev *a = x, *b = y; return a->t < b->t ? -1 : a->t > b->t ? 1 : a->seq - b->seq; }
int main(int argc, char **argv) {
  double rate, secs; FILE *f, *o; long n, total, at = 0; char *xml, line[256]; trio *t; static ev E[20000]; int ne = 0, k = 0;
  static float l[4096], r[4096], io[8192];
  if (argc < 4) { fprintf(stderr, "trio_render PRESET EVENTS OUT.f32 [rate] [seconds]\n"); return 2; }
  rate = argc > 4 ? atof(argv[4]) : 44100; secs = argc > 5 ? atof(argv[5]) : -1;
  f = fopen(argv[1], "rb"); if (!f) { perror(argv[1]); return 1; }
  fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
  xml = malloc((size_t)n + 1); if (!xml || fread(xml, 1, (size_t)n, f) != (size_t)n) return 1;
  fclose(f);
  t = trio_new(rate); if (!t) return 1;
  if (trio_load(t, xml, (size_t)n)) { fprintf(stderr, "not a preset of this kind: %s\n", argv[1]); return 1; }
  for (int i = 0; i < trio_unknown(t) && i < 16; i++) fprintf(stderr, "not known: %s\n", trio_unknown_name(t, i));
  for (int i = 0; i < trio_todo(t) && i < 16; i++) fprintf(stderr, "not played yet: %s\n", trio_todo_name(t, i));
  f = fopen(argv[2], "r"); if (!f) { perror(argv[2]); return 1; }
  while (ne < 20000 && fgets(line, sizeof line, f)) {
    ev *e = &E[ne]; e->b = 0; e->seq = ne;
    if (sscanf(line, "%lf %7s %d %lf %lf", &e->t, e->kind, &e->ch, &e->a, &e->b) >= 4) ne++;
  }
  fclose(f); qsort(E, (size_t)ne, sizeof *E, cmp);
  if (secs < 0) secs = (ne ? E[ne - 1].t : 0) + 2;
  total = (long)(secs * rate + 0.5);
  o = fopen(argv[3], "wb"); if (!o) { perror(argv[3]); return 1; }
  while (at < total) {
    long m;
    while (k < ne && (long)(E[k].t * rate + 0.5) <= at) {
      ev *e = &E[k++]; int ch = (e->ch - 1) & 15;
      if (!strcmp(e->kind, "on")) trio_note_on(t, ch, (int)e->a, e->b / 127);
      else if (!strcmp(e->kind, "off")) trio_note_off(t, ch, (int)e->a, e->b / 127);
      else if (!strcmp(e->kind, "press")) trio_press(t, ch, e->a / 127);
      else if (!strcmp(e->kind, "cc")) { if ((int)e->a == 74) trio_slide(t, ch, e->b / 127); else trio_cc(t, ch, (int)e->a, e->b / 127); }
      else if (!strcmp(e->kind, "bend")) trio_bend(t, ch, (e->a - 8192) / 8192);
      else if (!strcmp(e->kind, "macro")) trio_macro(t, (int)e->a - 1, e->b / 100);
      else if (!strcmp(e->kind, "tempo")) trio_tempo(t, e->a);
    }
    m = total - at; if (m > 4096) m = 4096;
    if (k < ne) { long nx = (long)(E[k].t * rate + 0.5) - at; if (nx < m) m = nx; if (m < 1) m = 1; }
    trio_render(t, l, r, (int)m);
    for (long i = 0; i < m; i++) { io[2 * i] = l[i]; io[2 * i + 1] = r[i]; }
    fwrite(io, sizeof(float), (size_t)(2 * m), o); at += m;
  }
  fclose(o); trio_free(t); free(xml);
  return 0;
}
