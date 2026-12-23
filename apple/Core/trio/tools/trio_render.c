/* trio_render - play a preset through TRIO from a list of events into a file of raw samples (32-bit float, left and
 * right in turn), for the bench and for the judge that holds it against a recording of the original.
 *   trio_render PRESET EVENTS OUT.f32 [rate=44100] [seconds=last event + 2] [lead=0.5] [buffer=512] [each=0]
 * EVENTS, a line each: SECONDS KIND CH A [B]    KIND: on (key, strike 0-127), off (key, lift 0-127), press (0-127),
 *   cc (number, 0-127), bend (0-16383), macro (CH unused: A = 1..5, B = 0..100), tempo (A = bpm),
 *   unheard (CH unused: A = seconds the player ran there in a call of its own, not in the recording),
 *   part (CH unused: A = seconds of the lab's call that begins there; after it, calls of one second)
 * CH is the MIDI channel, 1..16. What the reader did not know and what the engine does not play yet goes to stderr.
 * It plays as the lab played the original: `lead` seconds of silence after the load (not written), then the events,
 * in buffers of `buffer` frames, each cut at its note events; any other event is heard from the next block on, but a
 * bend on channel 1 from the start of the buffer it falls in (lab `glide/master bend`: the jump starts 129 frames
 * before it was sent, where its buffer began; a finger's bend on another channel does not, `glide/bend`), and a macro
 * turned after the start from the start of the next buffer (the lab's macro takes since 23 Dec, when it waits for each
 * to land: `env2/release by macro moved after key-up`, set 1.15 s in, is heard from 1.161 s, 2.13 -> 0.15 dB), but one
 * set just before an `unheard` from that time's start. With `each` the lab's calls are kept too: one call of `each`
 * seconds for the events, then calls of one second for the tail, each starting its buffers afresh (a buffer's end cuts
 * a block, and the hum of analogue noise shows every cut); a `part` starts them again where it stands, its first call
 * A seconds long. An `unheard` is the second the lab has the player render after it sets a macro while nothing sounds,
 * so that the value lands (rec.landed), left out of the recording: the engine runs through it, its oscillators, LFOs,
 * tails and song going on, and the lines after it keep the recording's times. (The judge's form, for SOLO and TRIO.)
 * The same form as solo_render, so one judge drives both. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "../trio.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { double t; char kind[8]; int ch; double a, b; int seq; long at; } ev;
static int cmp(const void *x, const void *y) { const ev *a = x, *b = y; return a->t < b->t ? -1 : a->t > b->t ? 1 : a->seq - b->seq; }
static int by_at(const void *x, const void *y) { const ev *a = x, *b = y; return a->at < b->at ? -1 : a->at > b->at ? 1 : a->seq - b->seq; }
static int is_note(const ev *e) { return !strcmp(e->kind, "on") || !strcmp(e->kind, "off"); }
static int is_mark(const ev *e) { return !strcmp(e->kind, "part") || !strcmp(e->kind, "unheard"); }
/* where the lab's call that holds frame `at` began: the last part's start, its first call that part's length, then calls
   of a second; with no part, a first call of `call0` from the take's start */
static long call_start(const ev *E, int ne, long at, long call0, long call, double rate) {
  long ps = 0, d = call0;
  for (int j = 0; j < ne; j++) if (!strcmp(E[j].kind, "part") && E[j].at <= at && E[j].at >= ps) { ps = E[j].at; d = (long)(E[j].a * rate + 0.5); }
  return at - ps < d ? ps : ps + d + (at - ps - d) / call * call;
}
static void apply(trio *t, const ev *e) {
  int ch = (e->ch - 1) & 15;
  if (!strcmp(e->kind, "on")) trio_note_on(t, ch, (int)e->a, e->b / 127);
  else if (!strcmp(e->kind, "off")) trio_note_off(t, ch, (int)e->a, e->b / 127);
  else if (!strcmp(e->kind, "press")) trio_press(t, ch, e->a / 127);
  else if (!strcmp(e->kind, "cc")) { if ((int)e->a == 74) trio_slide(t, ch, e->b / 127); else trio_cc(t, ch, (int)e->a, e->b / 127); }
  else if (!strcmp(e->kind, "bend")) trio_bend(t, ch, (e->a - 8192) / 8192);
  else if (!strcmp(e->kind, "macro")) trio_macro(t, (int)e->a - 1, e->b / 100);
  else if (!strcmp(e->kind, "tempo")) trio_tempo(t, e->a);
}
int main(int argc, char **argv) {
  double rate, secs, lead, each; FILE *f, *o; long n, total, at = 0, buf, call0, call; char *xml, line[256]; trio *t; static ev E[20000]; int ne = 0, k = 0;
  static float l[65536], r[65536], io[8192];
  if (argc < 4) { fprintf(stderr, "trio_render PRESET EVENTS OUT.f32 [rate] [seconds] [lead] [buffer] [each]\n"); return 2; }
  rate = argc > 4 ? atof(argv[4]) : 44100; secs = argc > 5 ? atof(argv[5]) : -1;
  lead = argc > 6 ? atof(argv[6]) : 0.5; buf = argc > 7 ? atol(argv[7]) : 512;
  if (buf < 1 || buf > 65536) buf = 512;
  each = argc > 8 ? atof(argv[8]) : 0;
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
    if (sscanf(line, "%lf %7s %d %lf %lf", &e->t, e->kind, &e->ch, &e->a, &e->b) >= 4) { e->at = (long)(e->t * rate + 0.5); ne++; }
  }
  fclose(f); qsort(E, (size_t)ne, sizeof *E, cmp);
  if (secs < 0) secs = (ne ? E[ne - 1].t : 0) + 2;
  total = (long)(secs * rate + 0.5);
  /* the silence the lab plays after the load, in its buffers: the voice's first LFO and the dice run through it */
  { long L = (long)(lead * rate + 0.5); trio_host_call(t, L);
    for (long s = 0, m; s < L; s += m) { m = L - s < buf ? L - s : buf; trio_render(t, l, r, (int)m); } }
  /* the lab's player stands at beat 1 of its song at a take's first frame (measured on the Phaser by the effects' thread) */
  trio_song(t, 1.0);
  o = fopen(argv[3], "wb"); if (!o) { perror(argv[3]); return 1; }
  call0 = each > 0 ? (long)(each * rate + 0.5) : total; call = (long)(rate + 0.5);
  for (int i = 0; i < ne; i++) {
    int mac = !strcmp(E[i].kind, "macro") && E[i].at > 0; long c0;
    for (int j = i + 1; mac && j < ne && E[j].at == E[i].at; j++) if (!strcmp(E[j].kind, "unheard")) mac = 0;   /* it lands as that begins */
    if (!mac && !(!strcmp(E[i].kind, "bend") && E[i].ch == 1)) continue;
    c0 = call_start(E, ne, E[i].at, call0, call, rate);                   /* the call it falls in, then its buffer */
    E[i].at = c0 + ((E[i].at - c0) / buf + mac) * buf;                     /* a bend at that buffer's start, a macro the next's */
  }
  for (int i = 0; i < ne; i++) E[i].seq = i;
  qsort(E, (size_t)ne, sizeof *E, by_at);
  for (long b0 = 0, c1 = call0, fresh = 1; b0 < total; ) {               /* fresh: a call of the lab's begins at b0 */
    long end;
    for (; k < ne && E[k].at <= b0 && !is_note(&E[k]); k++) {              /* what comes before the notes here */
      if (!strcmp(E[k].kind, "unheard")) {
        long H = (long)(E[k].a * rate + 0.5); trio_host_call(t, H);
        for (long s = 0, m; s < H; s += m) { m = H - s < buf ? H - s : buf; trio_render(t, l, r, (int)m); }
        fresh = 1;
      }
      else if (!strcmp(E[k].kind, "part")) { c1 = b0 + (long)(E[k].a * rate + 0.5); fresh = 1; }
      else apply(t, &E[k]);
    }
    if (fresh) { trio_host_call(t, (c1 < total ? c1 : total) - b0); fresh = 0; }   /* the effects' blocks end where the call does */
    end = b0 + buf < c1 ? b0 + buf : c1;
    for (int j = k; j < ne && E[j].at < end; j++) if (is_mark(&E[j]) && E[j].at > b0) { end = E[j].at; break; }
    if (end > total) end = total;
    while (at < end) {
      long cut = end, m;
      for (; k < ne && E[k].at <= at; k++) if (!is_mark(&E[k])) apply(t, &E[k]);   /* one after a note at that frame: passed by */
      for (int j = k; j < ne && E[j].at < end; j++) if (is_note(&E[j])) { cut = E[j].at; break; }
      if (k < ne && E[k].at < cut && !is_note(&E[k])) m = trio_render_block(t, l, r, (int)(cut - at));   /* up to it a block at a time */
      else { m = cut - at; trio_render(t, l, r, (int)m); }
      for (long i = 0; i < m; ) {
        long c = m - i < 4096 ? m - i : 4096;
        for (long j = 0; j < c; j++) { io[2 * j] = l[i + j]; io[2 * j + 1] = r[i + j]; }
        fwrite(io, sizeof(float), (size_t)(2 * c), o); i += c;
      }
      at += m;
    }
    b0 = end;
    if (b0 >= c1) { c1 += call; fresh = 1; }  /* the next call */
  }
  fclose(o); trio_free(t); free(xml);
  return 0;
}
