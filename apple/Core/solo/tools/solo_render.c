/* solo_render - play a preset through SOLO from a list of events into a file of raw samples (32-bit float, left and
 * right in turn), for the bench and for the judge that holds it against a recording of the original.
 *   solo_render PRESET EVENTS OUT.f32 [rate=44100] [seconds=last event + 2]
 * EVENTS, a line each: SECONDS KIND CH A [B]    KIND: on (key, strike 0-127), off (key, lift 0-127), press (0-127),
 *   cc (number, 0-127), bend (0-16383), macro (CH unused: A = 1..5, B = 0..100), tempo (A = bpm),
 *   unheard (CH 0, A = seconds: the player ran that long here and the recording does not hold it; run, keep nothing,
 *   later lines keep their times), part (CH 0, A = seconds: a call of the player starts here, and with it a fresh run
 *   of 512-frame buffers; after its A seconds the player is called a second at a time until the next part). Every call
 *   is told to the engine (solo_host_call). Lines at one time act in the file's order. A line of another kind is skipped.
 * CH is the MIDI channel, 1..16. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "../solo.h"
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
typedef struct { double t; char kind[8]; int ch; double a, b; int seq; } ev;
static int cmp(const void *x, const void *y) { const ev *a = x, *b = y; return a->t < b->t ? -1 : a->t > b->t ? 1 : a->seq - b->seq; }
int main(int argc, char **argv) {
  if (argc < 4) { fprintf(stderr, "solo_render PRESET EVENTS OUT.f32 [rate] [seconds]\n"); return 2; }
  double rate = argc > 4 ? atof(argv[4]) : 44100, secs = argc > 5 ? atof(argv[5]) : -1;
  FILE *f = fopen(argv[1], "rb"); if (!f) { perror(argv[1]); return 1; }
  fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
  char *xml = malloc((size_t)n + 1); if (fread(xml, 1, (size_t)n, f) != (size_t)n) return 1; fclose(f);
  solo *s = solo_new(rate);
  if (solo_load(s, xml, (size_t)n)) { fprintf(stderr, "not a preset of this kind: %s\n", argv[1]); return 1; }
  for (int i = 0; i < solo_unknown(s) && i < 16; i++) fprintf(stderr, "not known: %s\n", solo_unknown_name(s, i));
  static ev E[20000]; int ne = 0; char line[256];
  f = fopen(argv[2], "r"); if (!f) { perror(argv[2]); return 1; }
  while (ne < 20000 && fgets(line, sizeof line, f)) {
    ev *e = &E[ne]; e->b = 0; e->seq = ne;
    if (sscanf(line, "%lf %7s %d %lf %lf", &e->t, e->kind, &e->ch, &e->a, &e->b) >= 4) ne++;
  }
  fclose(f); qsort(E, (size_t)ne, sizeof *E, cmp);
  if (secs < 0) secs = (ne ? E[ne - 1].t : 0) + 2;
  long total = (long)(secs * rate + 0.5), at = 0, base = 0; int k = 0;
  FILE *o = fopen(argv[3], "wb"); if (!o) { perror(argv[3]); return 1; }
  static float l[4096], r[4096], io[8192];
  { /* as the lab plays it: half a second of silence after loading before the take (the LFOs' dice and voice 1's LFO
       have run that long when the take starts); SOLO_PREROLL=seconds changes it */
    const char *pr = getenv("SOLO_PREROLL"); long pre = (long)((pr ? atof(pr) : 0.5) * rate + 0.5);
    solo_host_call(s, pre); while (pre > 0) { int m = pre > 512 ? 512 : (int)pre; solo_render(s, l, r, m); pre -= m; } }
  long cend = -1, pend = total;      /* where the player's present call ends, and where the part's own call does */
  while (at < total) {
    while (k < ne && (long)(E[k].t * rate + 0.5) <= at) {
      ev *e = &E[k++]; int ch = (e->ch - 1) & 15;
      if (!strcmp(e->kind, "on")) solo_note_on(s, ch, (int)e->a, e->b / 127);
      else if (!strcmp(e->kind, "off")) solo_note_off(s, ch, (int)e->a, e->b / 127);
      else if (!strcmp(e->kind, "press")) solo_press(s, ch, e->a / 127);
      else if (!strcmp(e->kind, "cc")) { if ((int)e->a == 74) solo_slide(s, ch, e->b / 127); else solo_cc(s, ch, (int)e->a, e->b / 127); }
      else if (!strcmp(e->kind, "bend")) solo_bend(s, ch, (e->a - 8192) / 8192);
      else if (!strcmp(e->kind, "macro")) solo_macro(s, (int)e->a - 1, floor(e->b + 1e-9) / 100);      /* the lab's player holds a macro in whole percents, cut down (12.5 plays 12) */
      else if (!strcmp(e->kind, "tempo")) solo_tempo(s, e->a);
      else if (!strcmp(e->kind, "unheard")) {           /* a call of its own, in 512-frame buffers, heard by no one */
        long u = (long)(e->a * rate + 0.5); solo_host_call(s, u);
        for (; u > 0;) { int m = u > 512 ? 512 : (int)u; solo_render(s, l, r, m); u -= m; }
        cend = -1;
      }
      else if (!strcmp(e->kind, "part")) { pend = at + (long)(e->a * rate + 0.5); if (pend <= at) pend = total; cend = -1; }
    }
    if (at >= cend) {                                  /* a call begins: the part's own, then a second at a time, to the next part */
      long nx = total; for (int q = k; q < ne; q++) if (!strcmp(E[q].kind, "part")) { nx = (long)(E[q].t * rate + 0.5); break; }
      cend = at < pend ? pend : at + (long)(rate + 0.5); if (cend > nx && nx > at) cend = nx; if (cend > total) cend = total;
      base = at; solo_host_call(s, cend - at);
    }
    long m = 512 - (at - base) % 512; if (m > total - at) m = total - at; if (m > cend - at) m = cend - at;    /* the player's 512-frame buffers, from the call's start */
    if (k < ne) { long nx = (long)(E[k].t * rate + 0.5) - at; if (nx < m) m = nx; if (m < 1) m = 1; }
    solo_render(s, l, r, (int)m);
    for (long i = 0; i < m; i++) { io[2 * i] = l[i]; io[2 * i + 1] = r[i]; }
    fwrite(io, sizeof(float), (size_t)(2 * m), o); at += m;
  }
  fclose(o); solo_free(s); free(xml);
  return 0;
}
