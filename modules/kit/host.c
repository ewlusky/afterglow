/* host.c - plays one module the way the app does, and says what is wrong. check.py writes gen.h (the module's knobs, sounds
 * and sockets, from its JSON) and builds this file with the module. It writes to files only and plays nothing aloud.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "agm.h"
#include "gen.h"

#define MAXS 8                      /* sockets of one kind */
#define GUARD 256
#ifndef __has_feature
#define __has_feature(x) 0
#endif
#if defined(__SANITIZE_ADDRESS__) || __has_feature(address_sanitizer)
#define OPEN_LIMIT 5.0              /* seconds (memory tests are slow) */
#else
#define OPEN_LIMIT 0.25
#endif
static int fails, warns;
static const char *where = "";      /* the sound being tested */
#define FAIL(...) do { fails++; printf("FAIL  [%s] ", where); printf(__VA_ARGS__); printf("\n"); } while (0)
#define WARN(...) do { warns++; printf("warn  [%s] ", where); printf(__VA_ARGS__); printf("\n"); } while (0)

/* ---- the pack's files, from a folder -------------------------------------------------------------------------------- */
static const char *packdir;
static struct { char name[256]; void *p; size_t n; } kept[4096]; static int nk, no_get;
static const void *file_get(void *ctx, const char *name, size_t *bytes) {
  (void)ctx; if (bytes) *bytes = 0;
  if (no_get) FAIL("it asks for a file in render or say");
  if (!packdir || !name || strstr(name, "..") || strlen(name) > 255) return 0;
  for (int i = 0; i < nk; i++) if (!strcmp(kept[i].name, name)) { if (bytes) *bytes = kept[i].n; return kept[i].p; }
  char path[1024]; snprintf(path, sizeof path, "%s/%s", packdir, name);
  FILE *f = fopen(path, "rb"); if (!f || nk == 4096) { if (f) fclose(f); return 0; }
  fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f);
  void *p = malloc(n > 0 ? (size_t)n : 1); size_t got = p ? fread(p, 1, (size_t)n, f) : 0; fclose(f);
  strcpy(kept[nk].name, name); kept[nk].p = p; kept[nk].n = got; nk++;
  if (bytes) *bytes = got;
  return p;
}
static void ahead(void *ctx, const void *from, size_t bytes) {
  (void)ctx;
  for (int i = 0; i < nk; i++) if ((const char *)from >= (char *)kept[i].p && (const char *)from + bytes <= (char *)kept[i].p + kept[i].n) return;
  FAIL("ahead for a part that is in no file");
}
static const agm_files FILES = { sizeof(agm_files), 0, file_get, ahead };

/* ---- one copy, and the song round it -------------------------------------------------------------------------------- */
typedef struct {
  void *raw; unsigned char *me; size_t size; float rate;
  long frame; int playing, input, sine; double beat, hz;                 /* hz: of the sine, 110 when 0 */
  int in_render, frames, held[4096], nheld;     /* notes it emitted and has not ended: socket * 65536 + id */
  float peak, top, last[AGM_BLOCK][2];
  int bad;                                       /* said already */
  int watch; float view[AGM_VIEW];               /* watch: view is asked for in every block, and kept here */
} Copy;

static void say(Copy *c, int what, int id, int index, float v) {
  agm_event e = { what, 0, id, index, v }; no_get = 1; M.say(c->me, &e); no_get = 0;
}
static void on(Copy *c, int id, int key, float strike) { say(c, AGM_NOTE_ON, id, key, strike); }

static void guard(Copy *c) {
  for (int i = 0; i < GUARD; i++) if (c->me[c->size + i] != 0xA5) { if (!(c->bad & 1)) FAIL("it writes past the end of its own memory"); c->bad |= 1; return; }
}
static void on_emit(void *ctx, int socket, const agm_event *e) {
  Copy *c = ctx;
  if (!c->in_render) { FAIL("emit outside render"); return; }
  if (socket < 0 || socket >= N_NOTES_OUT) { FAIL("emit to notes output %d, which module.json does not list", socket); return; }
  if (e->at < 0 || e->at >= c->frames) FAIL("emit with at %d in a block of %d", e->at, c->frames);
  if (e->what < AGM_NOTE_ON || e->what > AGM_SLIDE) { FAIL("emit of event %d: only notes, bend, press and slide", e->what); return; }
  if (!isfinite(e->v)) FAIL("emit with a broken number");
  int k = socket * 65536 + (e->id & 65535), i = 0;
  while (i < c->nheld && c->held[i] != k) i++;
  if (e->what == AGM_NOTE_ON) {
    if (e->index < 0 || e->index > 127) FAIL("emit of key %d", e->index);
    if (i < c->nheld) FAIL("emit starts note id %d again before it ended", e->id);
    else if (c->nheld < 4096) c->held[c->nheld++] = k;
  } else if (e->what == AGM_NOTE_OFF && i < c->nheld) c->held[i] = c->held[--c->nheld];
}

#define TEST_IN 0.35                                          /* its peak */
/* the test signal for a sound input: a bright note with gaps, a little different on each side */
static void test_in(Copy *c, float *l, float *r, int n) {
  for (int i = 0; i < n; i++) {
    double t = (double)(c->frame + i) / c->rate; if (c->sine) { l[i] = r[i] = (float)(0.1 * sin(6.283185307179586 * (c->hz > 0 ? c->hz : 110) * t)); continue; }
    double g = c->input && (c->input == 2 || fmod(t, 0.75) < 0.5) ? TEST_IN : 0;
    l[i] = (float)(g * (2 * fmod(t * 110, 1) - 1)); r[i] = (float)(g * (2 * fmod(t * 165, 1) - 1));
  }
}
static void render(Copy *c, int n) {
  static float in[MAXS * 2][AGM_BLOCK], out[MAXS * 2][AGM_BLOCK], ctl[MAXS], light[AGM_SQUARES], view[AGM_VIEW];
  const float *ip[MAXS * 2]; float *op[MAXS * 2];
  for (int i = 0; i < MAXS * 2; i++) { ip[i] = in[i]; op[i] = out[i]; for (int k = 0; k < AGM_BLOCK; k++) { in[i][k] = 0; out[i][k] = NAN; } }
  for (int i = 0; i < MAXS; i++) ctl[i] = NAN;
  for (int i = 0; i < AGM_SQUARES; i++) light[i] = 0;
  for (int i = 0; i < AGM_VIEW; i++) view[i] = 0;
  if (N_SOUND_IN) test_in(c, in[0], in[1], n);
  if (c->playing) say(c, AGM_BEAT, 0, 0, (float)c->beat);
  agm_io io = { sizeof io, n, ip, op, ctl, c, on_emit, (c->frame / 4096) & 1 ? light : 0, c->watch || (c->frame / 8192) & 1 ? view : 0 };
  c->in_render = no_get = 1; c->frames = n; M.render(c->me, &io); c->in_render = no_get = 0;
  c->peak = 0;
  for (int s = 0; s < N_SOUND_OUT * 2; s++) for (int k = 0; k < n; k++) {
    float v = out[s][k];
    if (!isfinite(v)) { if (!(c->bad & 2)) FAIL("a broken number (or a frame it did not write) in sound output %d, %.3f s in", s / 2, (double)c->frame / c->rate); c->bad |= 2; out[s][k] = v = 0; }
    if (fabsf(v) > c->peak) c->peak = fabsf(v);
  }
  for (int i = 0; i < N_CONTROL_OUT; i++) if (!(ctl[i] >= CONTROL_MIN[i] - 1e-4f && ctl[i] <= 1.0001f)) {
    if (!(c->bad & 4)) FAIL("control output %d is %g, outside %g to 1 (or it was not written)", i, ctl[i], CONTROL_MIN[i]); c->bad |= 4; }
  for (int i = 0; i < AGM_SQUARES; i++) if (!(light[i] >= 0 && light[i] <= 1)) { if (!(c->bad & 8)) FAIL("light %d is %g, outside 0 to 1", i, light[i]); c->bad |= 8; }
  for (int i = 0; i < AGM_VIEW; i++) if (!(view[i] >= 0 && view[i] <= 1)) { if (!(c->bad & 16)) FAIL("view %d is %g, outside 0 to 1", i, view[i]); c->bad |= 16; }
  for (int k = 0; k < n; k++) { c->last[k][0] = N_SOUND_OUT ? out[0][k] : 0; c->last[k][1] = N_SOUND_OUT ? out[1][k] : 0; }
  if (c->watch) for (int i = 0; i < AGM_VIEW; i++) c->view[i] = view[i] >= 0 && view[i] <= 1 ? view[i] : 0;
  c->frame += n; if (c->playing) c->beat += n * 2.0 / c->rate;       /* 120 beats a minute */
}

static const float *knobs_of(int s) { return SOUND_KNOBS[s]; }
static int make(Copy *c, int sound, float rate, const void *saved, size_t nsaved) {     /* in the app's own order */
  memset(c, 0, sizeof *c); c->rate = rate; c->input = 1;
  c->size = M.size(rate, &FILES);
  if (!c->size) { FAIL("size says 0 at %g Hz", rate); return 0; }
  if (c->size > (size_t)32 << 20) { FAIL("one copy needs %.1f MB; at most 32", c->size / 1048576.0); return 0; }
  c->raw = malloc(c->size + GUARD + 64); if (!c->raw) { FAIL("no memory for %zu bytes", c->size); return 0; }
  c->me = (unsigned char *)(((uintptr_t)c->raw + 63) & ~(uintptr_t)63);
  memset(c->me, 0, c->size); memset(c->me + c->size, 0xA5, GUARD);
  clock_t t0 = clock(); int opened = M.open(c->me, rate, &FILES);
  static int slow; double took = (double)(clock() - t0) / CLOCKS_PER_SEC;
  if (took > OPEN_LIMIT && !slow++) WARN("open takes %.2f s here. Keep it under 0.1 s, or loading a song with many modules takes long", took);
  if (opened != 1) { FAIL("open did not return 1 at %g Hz", rate); free(c->raw); c->raw = 0; return 0; }
  if (M.sound) M.sound(c->me, SOUND_NAME[sound]);
  int ok = 1;
  if (saved && M.restore) ok = M.restore(c->me, saved, nsaved) == 1 ? 1 : 2;
  for (int i = 0; i < N_ROWS; i++) say(c, AGM_KNOB, 0, i, knobs_of(sound)[i]);
  say(c, AGM_TEMPO, 0, 0, 120); say(c, AGM_KEY, 0xAB5, 0, 0); say(c, AGM_CHORD, 0x91, 0, 0);
  say(c, AGM_PLAY, 0, 0, 0); c->playing = 1;
  return ok;
}
static void done(Copy *c) { if (!c->raw) return; guard(c); if (M.close) M.close(c->me); guard(c); free(c->raw); c->raw = 0; }
static void stop(Copy *c) { c->playing = 0; c->input = 0; say(c, AGM_STOP, 0, 0, 0); }

/* ---- the checks ----------------------------------------------------------------------------------------------------- */
static void wav(const char *dir, int s, const float *x, long n, int rate) {
  char path[1024], nm[64]; int k = 0;
  for (const char *p = SOUND_NAME[s]; *p && k < 60; p++) nm[k++] = (*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') ? *p : '-';
  nm[k] = 0; snprintf(path, sizeof path, "%s/%02d-%s.wav", dir, s + 1, nm);
  FILE *f = fopen(path, "wb"); if (!f) { WARN("could not write %s", path); return; }
  uint32_t bytes = (uint32_t)n * 4, h[11] = { 0x46464952, 36 + bytes, 0x45564157, 0x20746d66, 16, 0x00020001, (uint32_t)rate, (uint32_t)rate * 4, 0x00100004, 0x61746164, bytes };
  fwrite(h, 4, 11, f);
  for (long i = 0; i < n * 2; i++) { float v = x[i] > 1 ? 1 : x[i] < -1 ? -1 : x[i]; int16_t q = (int16_t)(v * 32767); fwrite(&q, 2, 1, f); }
  fclose(f);
}
static void play_phrase(int s, const char *wavdir) {            /* the phrase, and then it must end */
  Copy c; if (!make(&c, s, 48000, 0, 0)) return;
  double end = 0; for (int i = 0; i < N_PHRASE; i++) if (PHRASE[i].at + PHRASE[i].len > end) end = PHRASE[i].at + PHRASE[i].len;
  if (end < 4) end = 4;
  long total = (long)(end * 24000), cap = total + 48000 * 3; float *x = calloc((size_t)cap * 2, sizeof *x), top = 0; double dc = 0;
  for (long f = 0; f < cap; f += 32) {
    double b0 = f / 24000.0, b1 = (f + 32) / 24000.0;
    if (f >= total && c.playing) stop(&c);
    for (int i = 0; i < N_PHRASE; i++) { if (PHRASE[i].at + PHRASE[i].len >= b0 && PHRASE[i].at + PHRASE[i].len < b1) say(&c, AGM_NOTE_OFF, i, 0, 0.5f); }
    for (int i = 0; i < N_PHRASE; i++) if (PHRASE[i].at >= b0 && PHRASE[i].at < b1) {
      on(&c, i, PHRASE[i].note, PHRASE[i].strike); say(&c, AGM_PRESS, i, 0, PHRASE[i].press); say(&c, AGM_SLIDE, i, 0, PHRASE[i].slide); }
    render(&c, 32); if (c.peak > top) top = c.peak;
    if (f + 32 <= cap) for (int k = 0; k < 32; k++) { x[(f + k) * 2] = c.last[k][0]; x[(f + k) * 2 + 1] = c.last[k][1]; dc += c.last[k][0]; }
  }
  if (N_SOUND_OUT) {
    if (top < 0.003f) FAIL("silent: the phrase peaks at %.1f dB", 20 * log10(top + 1e-9));
    else if (top < 0.05f) WARN("very quiet: the phrase peaks at %.1f dB", 20 * log10(top));
    if (fabs(dc / cap) > 0.02) WARN("it leans to one side (DC %.3f)", dc / cap);
    if (wavdir) wav(wavdir, s, x, cap, 48000);
  }
  free(x); done(&c);
}
static int chord_key(int i) { return CHORD_KEYS[i % N_CHORD]; }
static void loud_and_ends(int s) {                             /* eight hard notes, then let go */
  Copy c; if (!make(&c, s, 48000, 0, 0)) return;
  float top = 0;
  if (N_NOTES_IN) for (int i = 0; i < 8; i++) { on(&c, i, chord_key(i), 1); say(&c, AGM_PRESS, i, 0, 1); }
  for (int b = 0; b < 1500 / 4; b++) { render(&c, 128); if (c.peak > top) top = c.peak; }
  if (N_SOUND_IN && top > 1) WARN("peaks %.0f dB above what comes in: whoever switches it on gets that jump. Fine if it is meant", 20 * log10(top / TEST_IN));
  else if (top > 1) FAIL("too loud: eight hard notes peak at %.2f, full scale is 1", top);
  for (int i = 0; i < 8 && N_NOTES_IN; i++) say(&c, AGM_NOTE_OFF, i, 0, 0.5f);
  stop(&c);
  float win = 0; int quiet = 0; long f = 0;
  for (; f < 48000L * 30 && !quiet; f += 128) { render(&c, 128); if (c.peak > win) win = c.peak; if (f % 24576 == 0) { quiet = f && win < 0.001f; win = 0; } }
  if (!quiet) FAIL("still sounding 30 s after the notes were let go and the song stopped");
  if (c.nheld) FAIL("%d emitted notes never got their note off", c.nheld);
  done(&c);
}
static void quiet_works(int s, float rate) {
  Copy c; if (!make(&c, s, rate, 0, 0)) return;
  if (N_NOTES_IN) for (int i = 0; i < 8; i++) on(&c, i, chord_key(i), 1);
  for (int b = 0; b < 200; b++) render(&c, 128);
  stop(&c); say(&c, AGM_QUIET, 0, 0, 0);
  for (int b = 0; b < 30; b++) render(&c, 32);                  /* 960 frames */
  float top = 0; for (int b = 0; b < 300; b++) { render(&c, 32); if (c.peak > top) top = c.peak; }
  if (top > 0.001f) FAIL("not silent 960 frames after AGM_QUIET at %g Hz: %.1f dB. Nothing comes in, and in the next fifth of a second it has to stay under -60 dB: what a filter still holds can ring a loop again after it was emptied", rate, 20 * log10(top));
  if (c.nheld) FAIL("%d emitted notes were not ended by AGM_QUIET", c.nheld);
  done(&c);
}
/* a fixed little performance: everything it says falls on multiples of 256 frames */
#define PERF 60
static void perform(Copy *c, int step256) {
  int k = step256;
  if (N_NOTES_IN) {
    if (k % 12 == 0) { on(c, k, chord_key(k / 12), 0.8f); }
    if (k % 12 == 3) { say(c, AGM_BEND, k - 3, 0, 1.5f); say(c, AGM_PRESS, k - 3, 0, 0.7f); say(c, AGM_SLIDE, k - 3, 0, -0.4f); }
    if (k % 12 == 9) say(c, AGM_NOTE_OFF, k - 9, 0, 0.3f);
  }
  if (k % 7 == 5) { int r = (k / 7) % N_ROWS; say(c, AGM_KNOB, 0, r, ROWS[r].def); }
}
static float *perf(int s, int block, int neighbour) {
  float *x = calloc(PERF * 256 * 2, sizeof *x); Copy a, b; if (!make(&a, s, 48000, 0, 0)) return x;
  int nb = neighbour && make(&b, (s + 1) % N_SOUNDS, 48000, 0, 0);
  for (int k = 0; k < PERF; k++) {
    perform(&a, k); if (nb) { perform(&b, k + 1); }
    for (int f = 0; f < 256; f += block) {
      render(&a, block); for (int i = 0; i < block; i++) { x[(k * 256 + f + i) * 2] = a.last[i][0]; x[(k * 256 + f + i) * 2 + 1] = a.last[i][1]; }
      if (nb) render(&b, block);
    }
  }
  done(&a); if (nb) done(&b);
  return x;
}
static float apart(const float *a, const float *b) { float d = 0; for (int i = 0; i < PERF * 512; i++) if (fabsf(a[i] - b[i]) > d) d = fabsf(a[i] - b[i]); return d; }
static void same_every_time(int s) {
  float *a = perf(s, 32, 0), *b = perf(s, 32, 0), *c = perf(s, 128, 0), *d = perf(s, 256, 0), *e = perf(s, 32, 1);
  if (apart(a, b) > 0) FAIL("the same notes give a different sound the second time (%g apart)", apart(a, b));
  if (apart(a, c) > 0.001f) FAIL("blocks of 128 sound different from blocks of 32 (%g apart): do slow work once per 32 frames", apart(a, c));
  if (apart(a, d) > 0.001f) FAIL("blocks of 256 sound different from blocks of 32 (%g apart)", apart(a, d));
  if (apart(a, e) > 0) FAIL("a second copy beside it changes its sound (%g apart)", apart(a, e));
  free(a); free(b); free(c); free(d); free(e);
}
/* How rough the sound is: the largest jump in its slope. A knob that jumps must not add a jump of its own. */
static float rough(Copy *c, float *h, int blocks) {
  float m = 0; c->top = 0;
  for (int b = 0; b < blocks; b++) { render(c, 32); if (c->peak > c->top) c->top = c->peak; for (int k = 0; k < 32; k++) { float v = c->last[k][0], d = fabsf(v - 2 * h[0] + h[1]); if (d > m) m = d; h[1] = h[0]; h[0] = v; } }
  return m;
}
static void knobs_are_smooth(int s) {
  for (int r = 0; r < N_ROWS; r++) for (int way = 0; way < 2; way++) {
    Copy c; if (!make(&c, s, 48000, 0, 0)) return;
    float a = way ? ROWS[r].max : ROWS[r].min, b = way ? ROWS[r].min : ROWS[r].max, h[2] = { 0, 0 };
    c.playing = 0; say(&c, AGM_STOP, 0, 0, 0);                 /* only the note sounds, no beat of its own */
    say(&c, AGM_KNOB, 0, r, a); if (N_NOTES_IN) on(&c, 1, chord_key(3), 0.8f);
    rough(&c, h, 300); float before = rough(&c, h, 150);
    say(&c, AGM_KNOB, 0, r, b); float jump = rough(&c, h, 75), after = rough(&c, h, 150), ref = before > after ? before : after;
    if (!ROWS[r].steps && jump > 4 * ref + 0.02f) FAIL("knob %s clicks when it jumps from %g to %g (%.3f, %.3f without)", ROWS[r].key, a, b, jump, ref);
    done(&c);
  }
}
/* An effect on one plain low sine, which hides nothing: how it starts, whether it leans, and what a knob or the tempo adds while it moves. */
static double sine_part(Copy *c, int blocks, double *lean) {
  double e = 0, d = 0; for (int b = 0; b < blocks; b++) { render(c, 32); for (int k = 0; k < 32; k++) { double v = c->last[k][0]; e += v * v; d += v; } }
  d /= blocks * 32.0; if (lean) *lean = d; return sqrt(fmax(0, e / (blocks * 32.0) - d * d));
}
static int sine_copy(Copy *c, int s) { if (!make(c, s, 48000, 0, 0)) return 0; c->sine = 1; return 1; }
static void on_a_sine(int s) {
  Copy c; if (!N_SOUND_IN || !N_SOUND_OUT || !sine_copy(&c, s)) return;
  double lean, first = sine_part(&c, 75, 0); sine_part(&c, 3000, 0); double later = sine_part(&c, 1500, &lean); done(&c);
  if (first > 0.02 && first > 3.1 * later) WARN("starts %.0f dB louder than it goes on, on a plain sine. Fine if it is meant", 20 * log10(first / (later + 1e-6)));
  if (fabs(lean) > 0.02 && fabs(lean) > 0.5 * later) WARN("it leans to one side on a plain sine: %.3f of offset under %.3f of sound. That thumps when notes start and stop", lean, later);
  for (int r = 0; r <= N_ROWS; r++) for (int way = 0; way < 3; way++) {      /* a jump up, a jump down, a slow turn; the last round is the tempo */
    if (r < N_ROWS && ROWS[r].steps) continue;
    if (!sine_copy(&c, s)) return;
    float h[2] = { 0, 0 }, lo = r < N_ROWS ? ROWS[r].min : 120, hi = r < N_ROWS ? ROWS[r].max : 126, a = way == 1 ? hi : lo, b = way == 1 ? lo : hi;
    int what = r < N_ROWS ? AGM_KNOB : AGM_TEMPO, i = r < N_ROWS ? r : 0;
    say(&c, what, 0, i, a); rough(&c, h, 4500); float ref = rough(&c, h, 300), most = 0, top = c.top;
    if (way < 2) { say(&c, what, 0, i, b); most = rough(&c, h, 75); rough(&c, h, 4500); }
    else for (int k = 1; k <= 1500; k++) { say(&c, what, 0, i, a + (b - a) * k / 1500); float m = rough(&c, h, 1); if (m > most) most = m; }
    float after = rough(&c, h, 300); if (after > ref) ref = after; if (c.top > top) top = c.top;
    done(&c);
    if (most > 0.004f && most > 4 * ref + (way < 2 ? 0.15f : 0.02f) * top) { WARN("%s%s may crackle: on a plain sine it adds an edge of %.4f when it %s (%.4f without). A place that is read from has to fade over, not jump", r < N_ROWS ? "knob " : "the tempo", r < N_ROWS ? ROWS[r].key : "", most, way < 2 ? "jumps" : "is turned slowly", ref); break; }
  }
}
/* A stepped knob (a choice, a switch, a count), turned while sound is going: the edge at each change against the edges the sound
 * has anyway at the values on either side of it, so that a sound that is itself full of edges (a square wave, a bitcrusher) is not
 * blamed. Only warns: a module may restart something on purpose, and then it says so in SPEC.md. */
static int step_values(const Row *r, float *v) {        /* at most 8, spread over the range */
  int lo = (int)r->min, hi = (int)r->max, n = hi - lo + 1;
  if (n > 8) { for (int i = 0; i < 8; i++) v[i] = (float)(lo + (int)(((double)hi - lo) * i / 7 + 0.5)); return 8; }
  for (int i = 0; i < n; i++) v[i] = (float)(lo + i);
  return n;
}
static void switched_steps_click(void) {
  if (!N_SOUND_OUT || (!N_SOUND_IN && !N_NOTES_IN)) return;
  int s = 0;
  if (N_NOTES_IN && !N_SOUND_IN) while (s + 1 < N_SOUNDS && !SOUND_PITCHED[s]) s++;  /* a sound that can be held */
  where = SOUND_NAME[s];
  int bad[64], nbad = 0; float how[64];
  for (int r = 0; r < N_ROWS && nbad < 64; r++) {
    if (!ROWS[r].steps) continue;
    Copy c;
    if (N_SOUND_IN) { if (!sine_copy(&c, s)) return; }
    else { if (!make(&c, s, 48000, 0, 0)) return; c.playing = 0; say(&c, AGM_STOP, 0, 0, 0); }   /* no beat of its own */
    float v[8]; int nv = step_values(&ROWS[r], v);
    say(&c, AGM_KNOB, 0, r, v[0]); if (!N_SOUND_IN && N_NOTES_IN) on(&c, 1, chord_key(3), 0.8f);
    float h[2] = { 0, 0 }, worst = 0; rough(&c, h, 300);         /* the note settles */
    float ref = rough(&c, h, 150), top = c.top;
    for (int k = 1; k <= 3 * nv; k++) {                          /* one change each time, after the sound has settled; three times round, */
      rough(&c, h, k % 7);                                       /* never as far into a wave as before: where it goes through 0 nothing is heard */
      say(&c, AGM_KNOB, 0, r, v[k % nv]);
      float jump = rough(&c, h, 75), after = rough(&c, h, 150), both = ref > after ? ref : after;
      if (c.top > top) top = c.top;
      if (jump > 0.004f && jump > 4 * both + 0.02f * top && jump > worst) worst = jump;
      ref = after;
    }
    done(&c);
    for (int i = 0; i < nv && worst > 0; i++) {                   /* a sound with beats or gaps of its own has such edges without any switching */
      if (N_SOUND_IN) { if (!sine_copy(&c, s)) return; } else { if (!make(&c, s, 48000, 0, 0)) return; c.playing = 0; say(&c, AGM_STOP, 0, 0, 0); }
      say(&c, AGM_KNOB, 0, r, v[i]); if (!N_SOUND_IN && N_NOTES_IN) on(&c, 1, chord_key(3), 0.8f);
      h[0] = h[1] = 0; rough(&c, h, 300); if (worst <= 4 * rough(&c, h, 675 * nv) + 0.02f * top) worst = 0;
      done(&c);
    }
    if (worst > 0) { bad[nbad] = r; how[nbad] = worst; nbad++; }
  }
  if (!nbad) return;
  for (int i = 0; i < nbad; i++) for (int j = i + 1; j < nbad; j++) if (how[j] > how[i]) { int b = bad[i]; bad[i] = bad[j]; bad[j] = b; float w = how[i]; how[i] = how[j]; how[j] = w; }
  char list[4096]; int at = 0;
  for (int i = 0; i < nbad; i++) { int n = snprintf(list + at, sizeof list - at, "%s%s (%.2g)", i ? ", " : "", ROWS[bad[i]].key, how[i]); if (n < 0 || at + n >= (int)sizeof list) break; at += n; }
  WARN("switching these while it sounds clicks: %s. Fade from the old to the new in about 10 ms, or change it where the sound is quiet", list);
}
static double a_second(Copy *c) {                              /* how loud the next second is */
  double sum = 0; for (int k = 0; k < 1500; k++) { render(c, 32); for (int i = 0; i < 32; i++) sum += c->last[i][0] * c->last[i][0] + c->last[i][1] * c->last[i][1]; }
  return sqrt(sum / 96000);
}
static void fades_away(int s) {                                /* an effect whose sound stopped, with one knob at an end */
  if (!N_SOUND_IN || !N_SOUND_OUT) return;
  for (int r = 0; r < N_ROWS; r++) for (int end = 0; end < 2; end++) {
    Copy c; if (!make(&c, s, 48000, 0, 0)) return;
    c.input = 1; say(&c, AGM_KNOB, 0, r, end ? ROWS[r].max : ROWS[r].min); a_second(&c); a_second(&c); double was = a_second(&c), is = was, soon = 0, late = 0;
    stop(&c); for (int k = 0; k < 30 && is > 0.001 * was; k++) { is = a_second(&c); if (k >= 2 && k < 10) soon += is * is; if (k >= 22) late += is * is; }   /* eight seconds each: an echo may take long */
    done(&c);
    if (was > 1e-4 && is > 0.001 * was && late > 0.5 * soon) WARN("knob %s at its %s: 30 s after the sound stopped it still sounds and hardly gets quieter. A loop that feeds itself has to lose a little, or it goes on after the song", ROWS[r].key, end ? "top" : "bottom");
  }
}
/* Two copies with a knob at either end: is there a difference? late: both had it turned down first, while they ran, and then one of them up,
   as a player turns it. A knob that is only followed until it arrived somewhere is not heard then. */
static int differs_at(int r, int late, float to) {
  int heard = 0;
  for (int s = 0; s < N_SOUNDS && s < 24 && !heard; s++) {
    Copy a, b; if (!make(&a, s, 48000, 0, 0)) return 1; if (!make(&b, s, 48000, 0, 0)) { done(&a); return 1; }
    if (late) for (int k = 0; k < 600; k++) {        /* (a note has sounded before) */
      if (N_NOTES_IN && k == 0) { on(&a, 90, chord_key(0), 0.8f); on(&b, 90, chord_key(0), 0.8f); }
      if (N_NOTES_IN && k == 200) { say(&a, AGM_NOTE_OFF, 90, 0, 0.5f); say(&b, AGM_NOTE_OFF, 90, 0, 0.5f); }
      if (k == 300) { say(&a, AGM_KNOB, 0, r, ROWS[r].min); say(&b, AGM_KNOB, 0, r, ROWS[r].min); }
      render(&a, 32); render(&b, 32);
    }
    if (!late) say(&a, AGM_KNOB, 0, r, ROWS[r].min);
    say(&b, AGM_KNOB, 0, r, to);
    if (N_NOTES_IN) for (int i = 0; i < 3; i++) { on(&a, i, chord_key(i), 0.8f); on(&b, i, chord_key(i), 0.8f); say(&a, AGM_PRESS, i, 0, 0.6f); say(&b, AGM_PRESS, i, 0, 0.6f); }
    for (int k = 0; k < 1500 && !heard; k++) {
      if (k == 750 && N_NOTES_IN) for (int i = 0; i < 3; i++) { say(&a, AGM_NOTE_OFF, i, 0, 0.5f); say(&b, AGM_NOTE_OFF, i, 0, 0.5f); }
      render(&a, 32); render(&b, 32); for (int i = 0; i < 32; i++) if (fabsf(a.last[i][0] - b.last[i][0]) + fabsf(a.last[i][1] - b.last[i][1]) > 1e-4f) heard = 1; }
    done(&a); done(&b);
  }
  return heard;
}
/* (a knob that goes round, such as one of vowels that ends where it began, sounds the same at both ends and not half way) */
static float middle(int r) { return ROWS[r].steps ? floorf((ROWS[r].min + ROWS[r].max) * 0.5f) : (ROWS[r].min + ROWS[r].max) * 0.5f; }
static int heard_in(int r, int late) { return differs_at(r, late, ROWS[r].max) || differs_at(r, late, middle(r)); }
static void knobs_do_something(void) {
  if (N_SOUND_OUT) for (int r = 0; r < N_ROWS; r++) {
    if (!heard_in(r, 0)) WARN("knob %s is not heard in the first seconds of any sound (fine if it works later in the song: say so in SPEC.md)", ROWS[r].key);
    else if (!heard_in(r, 1)) WARN("knob %s is heard when a copy is new, and not when it is turned later: what follows it has to go on, frame by frame, also for the next turn", ROWS[r].key);
  }
}
/* What is heard while a note is held: a knob, press or slide that is only looked at when a note begins passes everything above. */
static int while_held(int s, int what, int row, float a, float b) {
  Copy c[2]; int heard = 0; if (!make(&c[0], s, 48000, 0, 0)) return 1; if (!make(&c[1], s, 48000, 0, 0)) { done(&c[0]); return 1; }
  for (int i = 0; i < 3; i++) for (int k = 0; k < 2; k++) on(&c[k], i, chord_key(i), 0.8f);
  for (int t = 0; t < 1050 && !heard; t++) {
    if (t == 300) for (int k = 0; k < 2; k++) for (int i = 0; i < (what == AGM_KNOB ? 1 : 3); i++) say(&c[k], what, what == AGM_KNOB ? 0 : i, what == AGM_KNOB ? row : 0, k ? b : a);
    render(&c[0], 32); render(&c[1], 32);
    for (int i = 0; i < 32; i++) if (fabsf(c[0].last[i][0] - c[1].last[i][0]) + fabsf(c[0].last[i][1] - c[1].last[i][1]) > 1e-4f) heard = 1;
  }
  done(&c[0]); done(&c[1]); return heard;
}
static void a_held_note(void) {
  if (!N_NOTES_IN || !N_SOUND_OUT || N_SOUND_IN) return;       /* instruments only */
  int press = 0, slide = 0, first = 1, any = 0;
  for (int s = 0; s < N_SOUNDS && s < 24; s++) any |= SOUND_PITCHED[s];
  if (!any) return;                                            /* a drum is struck, not held */
  for (int s = 0; s < N_SOUNDS && s < 24 && !(press && slide); s++) if (SOUND_PITCHED[s]) { press = press || while_held(s, AGM_PRESS, 0, 0, 1); slide = slide || while_held(s, AGM_SLIDE, 0, -1, 1); }
  if (!press) WARN("press changes nothing while a note is held");
  if (!slide) WARN("slide changes nothing while a note is held");
  for (int r = 0; r < N_ROWS; r++) {
    int heard = 0; for (int s = 0; s < N_SOUNDS && s < 24 && !heard; s++) if (SOUND_PITCHED[s]) heard = while_held(s, AGM_KNOB, r, ROWS[r].min, ROWS[r].max) || while_held(s, AGM_KNOB, r, ROWS[r].min, middle(r));
    if (!heard) { printf("%s%s", first ? "      a note that is held does not hear these knobs (right for an attack or a release, seldom for others): " : ", ", ROWS[r].key); first = 0; }
  }
  if (!first) printf("\n");
}
/* How far a note is from its pitch, in cents: the strongest tone within 150 cents of it. 999: there is none worth the name. */
static double off_pitch(int s, int key, float bend) {
  enum { N = 24000 }; static float x[N]; Copy c; if (!make(&c, s, 48000, 0, 0)) return 999;
  on(&c, 1, key, 0.7f); if (bend != 0) say(&c, AGM_BEND, 1, 0, bend);
  for (int b = 0; b < 150; b++) render(&c, 32);                /* the strike, and a bend that glides */
  double all = 0; for (int f = 0; f < N; f += 32) { render(&c, 32); for (int k = 0; k < 32; k++) { x[f + k] = c.last[k][0]; all += (double)x[f + k] * x[f + k]; } }
  done(&c); if (all < 1e-6 * N) return 999;
  double f0 = 440 * pow(2, (key + bend - 69) / 12.0), best = 0; int at = 0;
  for (int cent = -150; cent <= 150; cent += 5) {
    double w = 6.283185307179586 * f0 * pow(2, cent / 1200.0) / 48000, cw = cos(w), sw = sin(w), re = 1, im = 0, a = 0, b = 0;
    double hr = 1, hi = 0, ch = cos(6.283185307179586 / N), sh = sin(6.283185307179586 / N);
    for (int i = 0; i < N; i++) { double v = x[i] * (0.5 - 0.5 * hr), t = re * cw - im * sw; a += v * re; b += v * im; im = re * sw + im * cw; re = t; t = hr * ch - hi * sh; hi = hr * sh + hi * ch; hr = t; }
    if (a * a + b * b > best) { best = a * a + b * b; at = cent; }
  }
  return at == -150 || at == 150 || best * 8 / ((double)N * all) < 0.02 ? 999 : at;
}
static void in_tune_and_struck(int s) {
  if (!N_NOTES_IN || !N_SOUND_OUT || N_SOUND_IN) return;       /* instruments only */
  if (SOUND_PITCHED[s]) {
    double worst = 0; int key = 0;
    for (int k = 36; k <= 96; k += 12) { double c = off_pitch(s, k, 0); if (c < 900 && fabs(c) > fabs(worst)) { worst = c; key = k; } }
    if (fabs(worst) > 30) WARN("key %d is %.0f cents %s", key, fabs(worst), worst > 0 ? "sharp" : "flat");
    double a = off_pitch(s, 60, 0), b = off_pitch(s, 60, 12);
    if (a < 900 && b < 900 && fabs(b - a) > 30) WARN("bent by 12, key 60 lands %.0f cents beside the octave", b - a);
  }
  double e[2] = { 0, 0 };
  for (int k = 0; k < 2; k++) { Copy c; if (!make(&c, s, 48000, 0, 0)) return; on(&c, 1, chord_key(3), k ? 1 : 0.15f);
    for (int b = 0; b < 750; b++) { render(&c, 32); for (int i = 0; i < 32; i++) e[k] += (double)c.last[i][0] * c.last[i][0]; } done(&c); }
  double db = 10 * log10((e[1] + 1e-12) / (e[0] + 1e-12));
  if (db < 1) WARN("a hard strike is only %.1f dB louder than a soft one", db);
}
static uint32_t seed = 1;
static float rnd(void) { seed = seed * 1664525u + 1013904223u; return (float)(seed >> 8) / 16777216.0f; }
static void rough_handling(int s, float rate) {                /* sixteen fingers and every knob, at random */
  Copy c; if (!make(&c, s, rate, 0, 0)) return;
  int id[AGM_NOTES], next = 1; float top = 0; memset(id, 0, sizeof id);
  say(&c, AGM_NOTE_OFF, 12345, 0, 0); say(&c, AGM_BEND, 12345, 0, 2); say(&c, 999, 1, 1, 1); say(&c, AGM_KNOB, 0, 9999, 1); say(&c, AGM_KNOB, 0, -1, 1);
  for (int b = 0; b < 3000; b++) {
    if (N_NOTES_IN) for (int k = 0; k < 2; k++) {
      int f = (int)(rnd() * AGM_NOTES);
      if (!id[f]) { id[f] = next++; on(&c, id[f], (int)(rnd() * 128), rnd()); }
      else if (rnd() < 0.3f) { say(&c, AGM_NOTE_OFF, id[f], 0, rnd()); id[f] = 0; }
      else { say(&c, AGM_BEND, id[f], 0, rnd() * 96 - 48); say(&c, AGM_PRESS, id[f], 0, rnd()); say(&c, AGM_SLIDE, id[f], 0, rnd() * 2 - 1); }
    }
    if (b % 4 == 0) { int r = (int)(rnd() * N_ROWS); float t = rnd() < 0.3f ? (float)(rnd() < 0.5f) : rnd(), v = ROWS[r].min + (ROWS[r].max - ROWS[r].min) * t; say(&c, AGM_KNOB, 0, r, ROWS[r].steps ? floorf(v + 0.5f) : v); }
    if (b % 500 == 250) say(&c, AGM_TEMPO, 0, 0, 40 + 260 * rnd());
    if (b % 700 == 350) { say(&c, AGM_KEY, 0x5AD, (int)(rnd() * 12), 0); say(&c, AGM_CHORD, b % 1400 == 350 ? 0 : 0x89, (int)(rnd() * 12), 0); }
    if (b % 900 == 450) c.beat = rnd() * 500;                  /* the song jumps */
    render(&c, 32 * (1 + (int)(rnd() * 8))); if (c.peak > top) top = c.peak;
  }
  if (top > (N_SOUND_IN ? 16 : 4)) FAIL("runs away at %g Hz: peaks at %.1f with hard playing and every knob moving", rate, top);
  done(&c);
}
static void saves(int s) {
  if (!M.save) return;
  Copy c; if (!make(&c, s, 48000, 0, 0)) return;
  for (int k = 0; k < PERF; k++) { perform(&c, k); render(&c, 256); }
  size_t n = M.save(c.me, 0, 0); if (!n || n > AGM_SAVE) { FAIL("save asks for %zu bytes (1 to %d)", n, AGM_SAVE); done(&c); return; }
  unsigned char *p = malloc(n + 16), *q = malloc(n + 16); memset(p, 0xA5, n + 16);
  if (n > 1) { M.save(c.me, p, n - 1); for (size_t i = 0; i < n; i++) if (p[i] != 0xA5) { FAIL("save wrote although the room was too small"); break; } }
  memset(p, 0xA5, n + 16); if (M.save(c.me, p, n) != n) FAIL("save asks for a different size the second time"); if (p[n] != 0xA5) FAIL("save writes more than it asked for");
  Copy d; int ok = make(&d, s, 48000, p, n);
  if (ok == 2) FAIL("restore refuses what save wrote");
  if (ok) { if (M.save(d.me, 0, 0) != n || M.save(d.me, q, n) != n || memcmp(p, q, n)) FAIL("save, restore, save again: not the same bytes"); done(&d); }
  for (int t = 0; t < 200; t++) {                             /* damaged, cut short, too long */
    memcpy(q, p, n); size_t m = t % 2 ? (size_t)(rnd() * n) : n; for (int k = 0; k < 1 + t % 5; k++) q[(size_t)(rnd() * n) % n] ^= (unsigned char)(1 + rnd() * 254);
    unsigned char *cut = malloc(m ? m : 1); memcpy(cut, q, m);                /* (its own size, so that asan sees a read past it) */
    if (make(&d, s, 48000, cut, m)) { if (N_NOTES_IN) on(&d, 1, chord_key(0), 0.8f); for (int k = 0; k < 20; k++) render(&d, 128); done(&d); }
    free(cut);
  }
  free(p); free(q); done(&c);
}
static float load(int s) {
  Copy c; if (!make(&c, s, 48000, 0, 0)) return 0;
  if (N_NOTES_IN) for (int i = 0; i < 8; i++) { on(&c, i, chord_key(i), 0.8f); say(&c, AGM_PRESS, i, 0, 0.5f); }
  for (int b = 0; b < 100; b++) render(&c, 32);
  clock_t t = clock(); int n = 0; do { for (int k = 0; k < 500; k++) render(&c, 32); n += 500; } while (clock() - t < CLOCKS_PER_SEC / 20);
  double sec = (double)(clock() - t) / CLOCKS_PER_SEC; done(&c);
  return (float)(100 * sec / (n * 32 / 48000.0));
}

/* ---- numbers: what the module does, measured, as tables. Nothing here is a problem or a warning ---------------------------------- */
static double db(double x) { return x > 1e-6 ? 20 * log10(x) : -120; }
typedef struct { double loud, bright, top; } Heard;           /* rms; the frequency its energy lies round; peak */
static Heard hear(Copy *c, double sec) {
  double e = 0, d = 0, top = 0; float was = c->last[31][0]; long n = (long)(sec * 1500);
  for (long b = 0; b < n; b++) { render(c, 32); if (c->peak > top) top = c->peak;
    for (int i = 0; i < 32; i++) { float l = c->last[i][0], r = c->last[i][1]; e += 0.5 * ((double)l * l + (double)r * r); d += (double)(l - was) * (l - was); was = l; } }
  Heard h = { sqrt(e / (n * 32.0)), 0, top }; double left = e > 0 ? d / e : 0; if (left > 4) left = 4;
  h.bright = asin(sqrt(left) / 2) * 48000 / 3.141592653589793; return h;
}
static double falls(Copy *c, double from) {                    /* seconds until it is 60 dB down; 30: it is not */
  int b = 0; double e = 1; for (; b < 1500 && e > from * 0.001; b++) e = hear(c, 0.02).loud; return b * 0.02;
}
static void set_up(Copy *c, int s, int r, float v, float strike) {  /* a held note (or a steady bright note going in), one knob at v */
  make(c, s, 48000, 0, 0); c->input = 2; if (r >= 0) say(c, AGM_KNOB, 0, r, v);
  if (N_NOTES_IN && !N_SOUND_IN) { c->playing = 0; say(c, AGM_STOP, 0, 0, 0); on(c, 1, chord_key(3), strike); }
}
static double at_hz(int s, int r, float v, double hz) {        /* how much louder or quieter a plain sine comes out */
  Copy c; make(&c, s, 48000, 0, 0); if (r >= 0) say(&c, AGM_KNOB, 0, r, v);
  c.sine = 1; c.hz = hz; hear(&c, 1); double x = db(hear(&c, 1).loud / (0.1 / sqrt(2))); done(&c); return x;
}
static void numbers(void) {
  static const double HZ[] = { 40, 80, 160, 315, 630, 1250, 2500, 5000, 10000, 16000 };
  int fx = N_SOUND_IN > 0; Copy c;
  if (!N_SOUND_OUT || !(fx || N_NOTES_IN)) { printf("This module has no sound to measure.\n"); return; }
  if (fx) {
    printf("## Sounds\n\nA steady bright note goes in. Louder: what comes out against what went in.\n\n| Sound | louder, dB | peak | brightness, Hz | falls 60 dB in, s |\n|---|---:|---:|---:|---:|\n");
    double in = 0; for (int i = 0; i < 48000; i++) { double a = TEST_IN * (2 * fmod(i / 48000.0 * 110, 1) - 1), b = TEST_IN * (2 * fmod(i / 48000.0 * 165, 1) - 1); in += 0.5 * (a * a + b * b); }
    in = sqrt(in / 48000);
    for (int s = 0; s < N_SOUNDS; s++) { where = SOUND_NAME[s]; set_up(&c, s, -1, 0, 0); hear(&c, 1); Heard h = hear(&c, 2); stop(&c); double t = falls(&c, h.loud); done(&c);
      printf("| %s | %.1f | %.2f | %.0f | %s%.2f |\n", SOUND_NAME[s], db(h.loud / in), h.top, h.bright, t >= 29.9 ? "over " : "", t); }
    printf("\n## One frequency at a time\n\nA quiet sine goes in: how much louder it comes out, in dB. An effect that moves gives the average of a second.\n\n| Sound |");
    for (int k = 0; k < 10; k++) printf(" %.0f |", HZ[k]);
    printf("\n|---|"); for (int k = 0; k < 10; k++) printf("---:|"); printf("\n");
    for (int s = 0; s < N_SOUNDS && s < 24; s++) { printf("| %s |", SOUND_NAME[s]); for (int k = 0; k < 10; k++) printf(" %.1f |", at_hz(s, -1, 0, HZ[k])); printf("\n"); }
  } else {
    printf("## Sounds\n\nOne note, held for two seconds and then let go. Attack: until it is within 1 dB of its loudest. Gone: from the moment it is let go until it is 60 dB under its loudest, so a pluck that ended before that says 0.02. dB of full scale.\n\n| Sound | soft (0.3), dB | 0.7, dB | hard (1), dB | peak | brightness soft, Hz | hard, Hz | attack, s | gone after, s |\n|---|---:|---:|---:|---:|---:|---:|---:|---:|\n");
    for (int s = 0; s < N_SOUNDS; s++) {
      static const float ST[3] = { 0.3f, 0.7f, 1 }; Heard h[3]; double att = 0, rel = 0; where = SOUND_NAME[s];
      for (int k = 0; k < 3; k++) {
        double part[100], top = 0; set_up(&c, s, -1, 0, ST[k]); double e = 0, b = 0; h[k].top = 0;
        for (int i = 0; i < 100; i++) { Heard x = hear(&c, 0.02); part[i] = x.loud; if (x.loud > top) top = x.loud; e += x.loud * x.loud; b += x.loud * x.loud * x.bright; if (x.top > h[k].top) h[k].top = x.top; }
        h[k].loud = sqrt(e / 100); h[k].bright = e > 0 ? b / e : 0;
        if (k == 1) { int i = 0; while (i < 99 && part[i] < 0.891 * top) i++; att = i * 0.02; say(&c, AGM_NOTE_OFF, 1, 0, 0.5f); rel = falls(&c, top); }
        done(&c);
      }
      printf("| %s | %.1f | %.1f | %.1f | %.2f | %.0f | %.0f | %.2f | %s%.2f |\n", SOUND_NAME[s], db(h[0].loud), db(h[1].loud), db(h[2].loud), h[2].top, h[0].bright, h[2].bright, att, rel >= 29.9 ? "over " : "", rel);
    }
    printf("\n## Press and slide\n\nIn the first sound that can be held, half a second after the finger moved.\n\n| | loud, dB | brightness, Hz |\n|---|---:|---:|\n");
    int s = 0; while (s + 1 < N_SOUNDS && !SOUND_PITCHED[s]) s++;
    for (int k = 0; k < 6; k++) { float v = k < 3 ? 0.5f * k : (float)(k - 4); set_up(&c, s, -1, 0, 0.7f); hear(&c, 0.3); say(&c, k < 3 ? AGM_PRESS : AGM_SLIDE, 1, 0, v); hear(&c, 0.5); Heard h = hear(&c, 0.5); done(&c); printf("| %s %g | %.1f | %.0f |\n", k < 3 ? "press" : "slide", v, db(h.loud), h.bright); }
  }
  int s = 0; if (!fx) while (s + 1 < N_SOUNDS && !SOUND_PITCHED[s]) s++;
  printf("\n## Knobs\n\nOne knob at a time, from its lowest to its highest, the rest as in \"%s\".%s\n\n| Knob | at | loud, dB | brightness, Hz |%s\n|---|---:|---:|---:|%s\n", SOUND_NAME[s], fx ? " The last three columns: a sine of that frequency, as above." : "", fx ? " 100 Hz, dB | 1000 Hz, dB | 8000 Hz, dB |" : "", fx ? "---:|---:|---:|" : "");
  where = SOUND_NAME[s];
  for (int r = 0; r < N_ROWS; r++) {
    float v[8]; int n = 5; const Row *w = &ROWS[r];
    if (w->steps) n = step_values(w, v); else for (int i = 0; i < 5; i++) v[i] = w->log && w->min > 0 ? w->min * powf(w->max / w->min, i / 4.0f) : w->min + (w->max - w->min) * i / 4;
    for (int i = 0; i < n; i++) { set_up(&c, s, r, v[i], 0.7f); if (fx) hear(&c, 1); Heard h = hear(&c, 1); done(&c);
      printf("| %s | %.5g | %.1f | %.0f |", w->key, v[i], db(h.loud), h.bright); if (fx) printf(" %.1f | %.1f | %.1f |", at_hz(s, r, v[i], 100), at_hz(s, r, v[i], 1000), at_hz(s, r, v[i], 8000)); printf("\n"); }
  }
}

/* ---- a face the module draws itself (agm.h) ------------------------------------------------------------------------------------
 * `draw` is called as the app calls it, through list.h, which the app uses too: with the sound running, with less motion asked
 * for, with a finger on each handle, and then with everything at random. Its list must always be good and must always fit. */
#ifdef HAS_FACE
#include "list.h"
static agm_draw *f_draws; static float *f_xy, f_lo[N_ROWS + 1], f_hi[N_ROWS + 1], f_rows[N_ROWS + 1]; static unsigned char *f_keep; static agm_stage f_stage;
static agm_list f_list; static int f_said, f_most, f_corners, f_frames, f_play = 1, f_seen; static double f_took, f_time, f_beat;   /* f_seen: entries of the last frame that are painted */
static unsigned long long f_taken;                              /* handles that were there, as bits */

static void face_turn(Copy *c, int row, float v) { if (ROWS[row].steps) v = floorf(v + 0.5f); f_rows[row] = v; say(c, AGM_KNOB, 0, row, v); }
static void face_frame(Copy *c, float step, int calm) {
  agm_look now = { sizeof now, calm, (float)f_time, step, FACE_HEIGHT, N_ROWS, f_rows, c->view, 0, 0, f_play, 120, (float)f_beat };      /* (a song at 120, while it plays) */
  f_list = (agm_list){ sizeof f_list, AGM_DRAWS, 0, f_draws, AGM_CORNERS, 0, f_xy };
  clock_t t0 = clock(); int deep = 0;
  agm_frame(&f_stage, &F, f_keep, &now, &f_list, N_PICTURES, N_WORDS, f_lo, f_hi);
  f_took += (double)(clock() - t0) / CLOCKS_PER_SEC; f_frames++; f_time += step; if (f_play) f_beat += 2 * step;
  f_seen = 0;
  for (int i = 0; i < GUARD; i++) if (((unsigned char *)(f_draws + AGM_DRAWS))[i] != 0xA5 || ((unsigned char *)(f_xy + 2 * AGM_CORNERS))[i] != 0xA5 || f_keep[F.keep + i] != 0xA5) {
    if (!(f_said & 1)) FAIL("its face writes past the end of the list, or of what it keeps (agm_put and agm_corner never do)"); f_said |= 1; break; }
  if (f_stage.seen.dropped && !(f_said & 2)) { FAIL("its face lists %d entries that are not good: %s", f_stage.seen.dropped, AGM_WHY[f_stage.seen.why]); f_said |= 2; }
  if (f_stage.seen.full && !(f_said & 4)) { FAIL("its face lists more than fits, by %d: at most %d entries and %d corners in one frame", f_stage.seen.full, AGM_DRAWS, AGM_CORNERS); f_said |= 4; }
  if (f_list.count > f_most) f_most = f_list.count;
  if (f_list.corners > f_corners) f_corners = f_list.corners;
  for (int n = 0; n < f_list.count; n++) {
    const agm_draw *d = &f_draws[n];
    deep += d->what == AGM_MOVE ? 1 : d->what == AGM_BACK && deep ? -1 : 0;     /* (a window counts too little here: only that a MOVE is open matters) */
    f_seen += d->what == AGM_PICTURE || d->what == AGM_SHAPE || d->what == AGM_LINE || d->what == AGM_OVAL || d->what == AGM_WORDS || d->what == AGM_VALUE || d->what == AGM_NUMBER;
    if ((d->what == AGM_WORDS || d->what == AGM_VALUE || d->what == AGM_NUMBER) && !deep && d->a < 16 && !(f_said & 8)) { FAIL("its face writes letters of size %g: 16 is the least that can be read on a stage", d->a); f_said |= 8; }
  }
  for (int k = 0; k < f_stage.seen.hands; k++) f_taken |= 1ull << f_stage.seen.hand[k].id;
  for (int k = 0; k < f_stage.seen.sets; k++) face_turn(c, f_stage.seen.set[k].row, f_stage.seen.set[k].v);
}
static void face_sound(Copy *c, int frames) {                   /* the sound goes on under it: three blocks to a frame */
  for (int k = 0; k < frames; k++) {
    if (N_NOTES_IN && c->frame % 48000 < 768) { say(c, AGM_NOTE_OFF, 1, 0, 0.5f); say(c, AGM_NOTE_OFF, 2, 0, 0.5f); on(c, 1, chord_key(0), 0.8f); on(c, 2, chord_key(2), 0.6f); }
    for (int b = 0; b < 3; b++) render(c, 256);
  }
}
static const agm_hand *face_hand(int id) { for (int k = 0; k < f_stage.seen.hands; k++) if (f_stage.seen.hand[k].id == id) return &f_stage.seen.hand[k]; return 0; }

static void its_face(void) {
  where = "its face";
  if (F.bytes != (int)sizeof(agm_face) || !F.draw || F.keep < 0 || F.keep > AGM_KEEP) { FAIL("agm_face says %d bytes and keeps %d: it should be %d bytes, keep 0 to %d, and have a draw", F.bytes, F.keep, (int)sizeof(agm_face), AGM_KEEP); return; }
  Copy c; if (!make(&c, 0, 48000, 0, 0)) return;
  c.watch = 1;
  f_draws = malloc(AGM_DRAWS * sizeof *f_draws + GUARD); f_xy = malloc(2 * AGM_CORNERS * sizeof *f_xy + GUARD); f_keep = aligned_alloc(16, (size_t)((F.keep + GUARD + 15) & ~15));
  if (!f_draws || !f_xy || !f_keep) { FAIL("no memory for its face"); return; }
  memset(f_draws + AGM_DRAWS, 0xA5, GUARD); memset(f_xy + 2 * AGM_CORNERS, 0xA5, GUARD); memset(f_keep, 0, (size_t)F.keep); memset(f_keep + F.keep, 0xA5, GUARD);
  for (int i = 0; i < N_ROWS; i++) { f_lo[i] = ROWS[i].min; f_hi[i] = ROWS[i].max; f_rows[i] = knobs_of(0)[i]; }
  agm_stage_start(&f_stage);

  /* as it comes on screen, and three seconds of it */
  face_frame(&c, 0, 0);
  const unsigned long long at_first = f_taken;
  /* (the app shows exactly this on a card of the Hub, and for the moment before the first sound) */
  if (!f_seen) FAIL("its face shows nothing in its first frame, before anything has been heard: a face has to look whole from the start");
  for (int n = 0; n < 180; n++) { face_sound(&c, 1); face_frame(&c, 1 / 60.f, 0); }
  const int entries = f_most, corners = f_corners; const double took = f_took / f_frames; const unsigned long long there = f_taken;
  if (!there) FAIL("its face offers nothing a finger can take: list an agm_handle for each thing that can be turned");
  for (int id = 0; id < AGM_HANDLES; id++) if ((there & ~at_first) >> id & 1) { WARN("handle %d of its face is not there in the first frame, before anything has been heard: what can be turned should be there from the start", id); break; }

  /* less motion asked for: once nothing is heard and no finger is on it, it stands still */
  memset(c.view, 0, sizeof c.view); f_play = 0;                /* (and the song stands) */
  for (int n = 0; n < 240; n++) face_frame(&c, 1 / 60.f, 1);
  agm_draw *was = malloc(AGM_DRAWS * sizeof *was); float *was_xy = malloc(2 * AGM_CORNERS * sizeof *was_xy); int count = f_list.count, at = -1;
  if (was && was_xy) {
    memcpy(was, f_draws, AGM_DRAWS * sizeof *was); memcpy(was_xy, f_xy, 2 * AGM_CORNERS * sizeof *was_xy);
    for (int n = 0; n < 30; n++) face_frame(&c, 1 / 60.f, 1);
    if (f_list.count != count) at = 0;
    for (int n = 0; n < count && n < AGM_DRAWS && at < 0; n++) {
      const agm_draw *a = &was[n], *b = &f_draws[n];
      if (a->what != b->what || a->id != b->id || a->color != b->color || fabsf(a->x - b->x) > 0.05f || fabsf(a->y - b->y) > 0.05f || fabsf(a->w - b->w) > 0.05f || fabsf(a->h - b->h) > 0.05f || fabsf(a->a - b->a) > 0.05f) at = n;
      for (int k = 0; k < 4 && at < 0; k++) if (fabsf(a->p[k] - b->p[k]) > 0.05f) at = n;
      if ((a->what == AGM_SHAPE || a->what == AGM_LINE || a->what == AGM_WINDOW) && at < 0) for (int k = 0; k < 2 * a->j; k++) if (a->i != b->i || a->j != b->j || fabsf(was_xy[2 * a->i + k] - f_xy[2 * b->i + k]) > 0.05f) { at = n; break; }
    }
    if (at >= 0) FAIL("with less motion asked for (agm_look.calm), its face still moves while nothing is heard and no finger is on it: entry %d is not where it was half a second before", at);
  }
  free(was); free(was_xy); f_play = 1;

  /* a finger on each handle: across, up, and back; a tap where a tap steps */
  for (int id = 0; id < AGM_HANDLES; id++) if (there >> id & 1) {
    face_sound(&c, 1); face_frame(&c, 1 / 60.f, 0);
    const agm_hand *h = face_hand(id); if (!h) continue;                       /* (it is not always there: fine) */
    const float x = h->x + h->w / 2, y = h->y + h->h / 2; const int steps = h->steps; int turned = 0;
    if (!agm_down(&f_stage, 1, x, y, f_time, f_rows)) continue;               /* (another handle lies over its middle) */
    for (int n = 1; n <= (steps ? 2 : 45); n++) {
      const float dx = steps ? 0 : n <= 15 ? 14.f * n : n <= 30 ? 210 : 210 - 28.f * (n - 30), dy = steps ? 0 : n <= 15 ? 0 : n <= 30 ? -12.f * (n - 15) : -180 + 24.f * (n - 30);
      agm_moved(&f_stage, 1, x + dx, y + dy); face_sound(&c, 1); face_frame(&c, 1 / 60.f, 0); turned |= f_stage.seen.sets > 0;
    }
    const agm_did did = agm_up(&f_stage, 1, f_time, 0);
    if (did.did == AGM_DID_STEP) face_turn(&c, did.row[0], agm_stepped(f_rows[did.row[0]], f_lo[did.row[0]], f_hi[did.row[0]]));
    else if (steps) WARN("handle %d of its face: a tap should step its row, and did not", id);
    else if (!turned) WARN("handle %d of its face turns nothing when a finger drags it across and up: say what the finger does with agm_set", id);
    face_frame(&c, 1 / 60.f, 0);
  }

  /* everything at random: knobs at their ends, fingers anywhere, time that jumps, a view of anything */
  for (int n = 0; n < 1500; n++) {
    if (n % 5 == 0) { int r = (int)(rnd() * N_ROWS); float t = rnd() < 0.5f ? (float)(rnd() < 0.5f) : rnd(); face_turn(&c, r, ROWS[r].min + (ROWS[r].max - ROWS[r].min) * t); }
    face_sound(&c, 1);
    if (n % 40 >= 30) for (int i = 0; i < AGM_VIEW; i++) c.view[i] = n % 80 >= 70 ? rnd() : (float)(n % 160 >= 110);
    f_stage.fingers = n % 3 ? (int)(rnd() * (AGM_FINGERS + 1)) : 0;
    for (int k = 0; k < f_stage.fingers; k++) {                               /* (no two on one handle: the app never has that) */
      agm_finger *g = &f_stage.finger[k]; int id = (int)(rnd() * 70) - 3, twice = 0;
      for (int j = 0; j < k; j++) twice |= f_stage.finger[j].handle == id;
      if (twice) { f_stage.fingers = k; break; }
      const agm_hand *h = face_hand(id); const int r0 = h ? h->row[0] : 0, r1 = h && h->row[1] >= 0 ? h->row[1] : 0;
      g->handle = id; g->x = rnd() * 2000 - 500; g->y = rnd() * 2000 - 500; g->x0 = rnd() * 1000; g->y0 = rnd() * FACE_HEIGHT;
      g->was[0] = ROWS[r0].min + (ROWS[r0].max - ROWS[r0].min) * rnd(); g->was[1] = ROWS[r1].min + (ROWS[r1].max - ROWS[r1].min) * rnd(); f_stage.who[k] = k;
    }
    if (n % 400 == 399) f_time = rnd() < 0.5f ? 0 : 90000;
    face_frame(&c, n % 7 == 0 ? 0 : n % 11 == 0 ? 0.1f : 1 / 60.f, n % 100 >= 80);
  }
  f_stage.fingers = 0;
  printf("      its face: at most %d entries and %d corners of %d and %d, %d handles, %.3f ms a frame on THIS computer\n", entries, corners, AGM_DRAWS, AGM_CORNERS, (int)__builtin_popcountll(there), took * 1000);
  if (took > 0.002) WARN("its face takes %.1f ms a frame on this computer. The app draws sixty a second, and has 16 ms for all of it", took * 1000);
  free(f_draws); free(f_xy); free(f_keep); done(&c);
}
#endif

int main(int argc, char **argv) {
  const char *wavdir = argc > 1 && argv[1][0] != '-' ? argv[1] : 0; packdir = argc > 2 && argv[2][0] != '-' ? argv[2] : 0;
  setvbuf(stdout, 0, _IONBF, 0);
  if (argc > 3) { numbers(); return fails ? 1 : 0; }
  if (M.bytes != (int)sizeof(agm_module) || M.abi != AGM_ABI) FAIL("agm_module says %d bytes and version %d; it should be %d and %d", M.bytes, M.abi, (int)sizeof(agm_module), AGM_ABI);
  if (!M.id || strcmp(M.id, MODULE_ID)) FAIL("the id in the code is not %s", MODULE_ID);
  if (!M.size || !M.open || !M.say || !M.render) { FAIL("size, open, say and render must all be there"); return 1; }
  if (!M.save != !M.restore) FAIL("save and restore come together, or not at all");
  if (fails) return 1;
  float worst = 0; int at = 0;
  Copy c; if (!make(&c, 0, 48000, 0, 0)) return 1;
  printf("      one copy: %.1f KB\n", c.size / 1024.0);
  if (M.sound && M.sound(c.me, "no such sound, surely") != 0) FAIL("sound says it found a name that does not exist");
  done(&c);
  for (int s = 0; s < N_SOUNDS; s++) {
    where = SOUND_NAME[s];
    play_phrase(s, wavdir); loud_and_ends(s); quiet_works(s, 48000); quiet_works(s, 96000); if (s < 24) { same_every_time(s); rough_handling(s, 48000); knobs_are_smooth(s); on_a_sine(s); if (s < 3) fades_away(s); in_tune_and_struck(s); }
    if (s < 3) { saves(s); rough_handling(s, 44100); rough_handling(s, 96000); }
    float l = s < 64 ? load(s) : 0; if (l > worst) { worst = l; at = s; }
  }
  where = "all sounds"; knobs_do_something(); a_held_note(); switched_steps_click();
#ifdef HAS_FACE
  its_face();
#endif
  printf("      load: %.2f %% of one core of THIS computer with eight notes, in \"%s\" (loadQ8 %d here; not the iPad's number)\n", worst, SOUND_NAME[at], (int)ceilf(worst * 2.56f));
  printf("%s: %d sounds, %d problems, %d warnings\n", fails ? "FAILED" : "PASSED", N_SOUNDS, fails, warns);
  return fails ? 1 : 0;
}
