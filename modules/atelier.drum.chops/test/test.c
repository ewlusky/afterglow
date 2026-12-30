/* Chops' own test, for what modules/kit/check.py cannot know: that the beat is where it would have been when a hand lets go, that
 * every square answers, that the dice repeat. It writes files only when asked to (demo FILE) and plays nothing.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "agm.h"
#include "../src/chops_beats.h"
#include "../src/chops_rows.h"
#include "rows.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

extern const agm_module agm_atelier_drum_chops;
#define M (&agm_atelier_drum_chops)
#define SR 48000
static int bad, checks;
static void ok(int yes, const char *what) { checks++; if (!yes) { bad++; printf("  NOT RIGHT  %s\n", what); } }

typedef struct { double at; agm_event e; } cue;             /* at: seconds */
typedef struct { void *me; size_t bytes; float rate; } copy_t;
static const agm_files NONE = { sizeof(agm_files), 0, 0, 0 };
static void tell(copy_t *c, int what, int id, int index, float v) { agm_event e = { what, 0, id, index, v }; M->say(c->me, &e); }
static copy_t make(float rate, const char *name)
{
  copy_t c = { 0, M->size(rate, &NONE), rate }; int s = 0; c.bytes = (c.bytes + 63) / 64 * 64;
  c.me = aligned_alloc(64, c.bytes); memset(c.me, 0, c.bytes);
  if (!M->open(c.me, rate, &NONE)) { printf("does not open\n"); exit(1); }
  if (name) { while (s < SOUNDS && strcmp(SOUND[s].name, name)) s++; if (s == SOUNDS) { printf("no sound %s\n", name); exit(1); } }
  for (int i = 0; i < ROWS; i++) tell(&c, AGM_KNOB, 0, i, SOUND[s].v[i]);
  tell(&c, AGM_KNOB, 0, R_LEVEL, 0);
  return c;
}
static void done(copy_t *c) { free(c->me); }
static int hits[128], ons, offs;
static void heard(void *ctx, int socket, const agm_event *e) { (void)ctx; (void)socket; if (e->what == AGM_NOTE_ON) { hits[e->index & 127]++; ons++; } else offs++; }

/* `secs` of it at `bpm`; run: the song plays, from the beat `from` on */
static float *play_from(copy_t *c, double secs, float bpm, const cue *q, int nq, int run, double from, int *frames)
{
  int n = (int)(secs * c->rate) / 32 * 32, k = 0; float *y = malloc(sizeof(float) * 2 * (size_t)n), l[32], r[32], ctl[2], light[25], view[128];
  tell(c, AGM_TEMPO, 0, 0, bpm); if (run) tell(c, AGM_PLAY, 0, 0, 0);
  for (int at = 0; at < n; at += 32) {
    if (run) tell(c, AGM_BEAT, 0, 0, (float)(from + (double)at / c->rate * bpm / 60));
    for (; k < nq && q[k].at * c->rate < at + 32; k++) M->say(c->me, &q[k].e);
    float *out[2] = { l, r }; agm_io io = { sizeof io, 32, 0, out, ctl, 0, heard, light, view }; M->render(c->me, &io);
    for (int i = 0; i < 32; i++) { y[2 * (at + i)] = l[i]; y[2 * (at + i) + 1] = r[i]; }
  }
  *frames = n; return y;
}
static float *play(copy_t *c, double secs, float bpm, const cue *q, int nq, int run, int *frames) { return play_from(c, secs, bpm, q, nq, run, 0, frames); }
static float peak(const float *y, int a, int b) { float p = 0; for (int i = 2 * a; i < 2 * b; i++) { if (!(fabsf(y[i]) < 1e9f)) return 1e9f; if (fabsf(y[i]) > p) p = fabsf(y[i]); } return p; }
static float apart(const float *x, const float *y, int a, int b) { float p = 0; for (int i = 2 * a; i < 2 * b; i++) if (fabsf(x[i] - y[i]) > p) p = fabsf(x[i] - y[i]); return p; }
#define EV(t, w, i, x, v) { t, { w, 0, i, x, v } }
static int row(const char *k) { static const char *const K[] = { "roll", "build", "fill", "reverse", "stop", "sink", "filter", "crush", "echo" }; for (int i = 0; i < 9; i++) if (!strcmp(k, K[i])) return R_ROLL + i; return -1; }

static void wav(const char *path, const float *y, int n, int rate)
{
  FILE *f = fopen(path, "wb"); if (!f) { printf("cannot write %s\n", path); exit(1); }
  unsigned bytes = (unsigned)n * 4, h[11] = { 0x46464952, 36 + bytes, 0x45564157, 0x20746D66, 16, 0x00020001, (unsigned)rate, (unsigned)rate * 4, 0x00100004, 0x61746164, bytes };
  fwrite(h, 4, 11, f);
  for (int i = 0; i < 2 * n; i++) { short s = (short)lrintf(y[i] * 32767); fwrite(&s, 2, 1, f); }
  fclose(f);
}

/* a click: 64 frames with a sharper edge (second difference) than the same beat has anywhere within 25 ms, with nobody at the knob */
static float edge(const float *y, int a, int b) { float p = 0; for (int i = a < 2 ? 2 : a; i < b; i++) { float d = fabsf(y[2 * i] - 2 * y[2 * i - 2] + y[2 * i - 4]); if (d > p) p = d; } return p; }
static void rates(void)                                     /* the same beat at every rate, in no more memory than a copy may have */
{
  static const float R[] = { 44100, 96000, 100001, 192000 }; char w[90]; int n;
  copy_t c = make(SR, 0); float *y = play(&c, 2, 96, 0, 0, 1, &n); float p0 = peak(y, 0, n); free(y); done(&c);
  for (int i = 0; i < 4; i++) {
    c = make(R[i], 0); y = play(&c, 2, 96, 0, 0, 1, &n); float p = peak(y, 0, n); size_t b = M->size(R[i], &NONE);
    snprintf(w, sizeof w, "at %.0f Hz: %zu bytes, peak %.3f (%.3f)", R[i], b, p, p0); ok(b > 0 && b <= 32u << 20 && fabsf(p / p0 - 1) < 0.15f, w); free(y); done(&c);
  }
}
static void knobs(void)
{
  static const int CLEAN[] = { R_DRIVE, R_TUNE, R_DECAY, R_ROOM, R_LEVEL, R_SINK, R_FILTER, R_ECHO };       /* (the others move the hits themselves, or cut on purpose) */
  int n; copy_t c = make(SR, 0); float *y = play(&c, 6, 60, 0, 0, 1, &n); done(&c);
  int nb = n / 64; float *e0 = malloc(sizeof(float) * (size_t)nb); for (int i = 0; i < nb; i++) e0[i] = edge(y, 64 * i, 64 * i + 64); free(y);
  for (int k = 0; k < ROWS; k++) {
    cue q[60]; for (int i = 0; i < 60; i++) { float u = i < 30 ? (float)i / 29 : (float)(59 - i) / 29; q[i] = (cue)EV(1.21 + i * 0.033, AGM_KNOB, 0, k, ROW[k][0] + u * (ROW[k][1] - ROW[k][0])); }
    c = make(SR, 0); y = play(&c, 6, 60, q, 60, 1, &n); float p = peak(y, 0, n), worst = 0, at = 0; int clean = 0; char w[90];
    for (int i = 0; i < 8; i++) clean |= CLEAN[i] == k;
    for (int i = 0; clean && i < nb; i++) { float near = 0; for (int g = 0; g < (k == R_ECHO ? 2 : 1); g++) for (int j = i - 19 - g * 563; j <= i + 19 - g * 563; j++) if (j >= 0 && j < nb && e0[j] > near) near = e0[j];   /* (an echo is a hit, three sixteenths on) */
      float r = edge(y, 64 * i, 64 * i + 64) - 2 * near; if (r > worst) { worst = r; at = (float)i * 64 / SR; } }
    snprintf(w, sizeof w, "row %d from end to end: peak %.3f, a click of %.3f at %.3f s", k, p, worst, at); ok(p > 0.05f && p < 1 && worst < 0.02f, w);
    free(y); done(&c);
  }
  free(e0);
}

static void remix(void)
{
  int n, m; copy_t c = make(SR, 0); float *plain = play(&c, 12, 96, 0, 0, 1, &n); done(&c);
  /* the promise: let go, and the beat is where it would have been */
  static const struct { const char *k; float v; } HOLDS[] = { { "roll", 0.5f }, { "roll", 1 }, { "build", 1 }, { "fill", 1 }, { "reverse", 1 }, { "stop", 1 }, { "stop", 0.2f }, { "sink", 1 }, { "filter", 1 }, { "crush", 1 }, { "echo", 1 } };
  for (int i = 0; i < 11; i++) {
    cue q[2] = { EV(2.13, AGM_KNOB, 0, row(HOLDS[i].k), HOLDS[i].v), EV(4.37, AGM_KNOB, 0, row(HOLDS[i].k), 0) };
    c = make(SR, 0); float *y = play(&c, 12, 96, q, 2, 1, &m); char w[80];
    float in = apart(plain, y, (int)(2.2 * SR), (int)(4.3 * SR)), aft = apart(plain, y, (int)(9.5 * SR), n), before = apart(plain, y, 0, (int)(2.1 * SR));
    snprintf(w, sizeof w, "%s %.1f: heard while held, the same beat before and after (%.3f, %.5f)", HOLDS[i].k, HOLDS[i].v, in, aft); ok(in > 0.1f && aft < 0.003f && before == 0, w);
    free(y); done(&c);
  }
  static const cue S[] = { EV(2.13, AGM_NOTE_ON, 1, 45, 0.9f), EV(4.37, AGM_NOTE_OFF, 1, 45, 0) };
  c = make(SR, 0); float *y = play(&c, 12, 96, S, 2, 1, &m); ok(apart(plain, y, (int)(2.2 * SR), (int)(4.3 * SR)) > 0.1f, "a slice is heard");
  printf("  a slice held for 2.2 s, then let go: %.6f from the beat that nobody touched, 0.4 s later\n", apart(plain, y, (int)(4.8 * SR), n));
  ok(apart(plain, y, (int)(8.0 * SR), n) < 0.003f, "a slice let go: the same beat after"); free(y); done(&c);
  free(plain);
}
static void squares(void)
{
  int m; float *y; copy_t c;
  /* every square answers at once, also when nothing runs */
  for (int k = 0; k < 4; k++) for (int s = 0; s < 16; s++) {
    cue q[3] = { EV(0, AGM_KNOB, 0, R_KIT, (float)k), EV(0.5, AGM_NOTE_ON, 1, 36 + s, 0.8f), EV(0.55, AGM_NOTE_OFF, 1, 0, 0) };
    c = make(SR, 0); y = play(&c, 3, 96, q, 3, 0, &m);
    char w[90]; float before = peak(y, 0, SR / 2), at = peak(y, SR / 2, (int)(0.512 * SR)), after = peak(y, (int)(2.6 * SR), m);
    snprintf(w, sizeof w, "kit %d slice %d sounds within 12 ms, once, and ends (%.4f %.4f %.4f)", k, s, before, at, after); ok(before < 1e-9f && at > 0.004f && after < 1e-3f, w);
    free(y); done(&c);
  }
}
static void chance_(void)
{
  int m; float *y; copy_t c;
  /* the dice: the same number the same beat, another number another, and it comes round with the phrase */
  static const int CH[] = { R_WANDER, R_TRADE, R_SWAP, R_ACCENT };
  for (int i = 0; i < 4; i++) {
    float *z[3]; char w[80]; int len = (int)(60.0 / 120 * 8 * SR);              /* two bars */
    for (int k = 0; k < 3; k++) { cue q[3] = { EV(0, AGM_KNOB, 0, CH[i], 0.6f), EV(0, AGM_KNOB, 0, R_DICE, k == 2 ? 8.0f : 7.0f), EV(0, AGM_KNOB, 0, R_PHRASE, 0) }; c = make(SR, 0); z[k] = play(&c, 12.5, 120, q, 3, 1, &m); done(&c); }
    snprintf(w, sizeof w, "row %d: the same dice, the same beat; other dice, another", CH[i]); ok(apart(z[0], z[1], 0, m) == 0 && apart(z[0], z[2], 0, m) > 0.05f, w);
    snprintf(w, sizeof w, "row %d: it comes round with the phrase (%.4f)", CH[i], apart(z[0] + 2 * len, z[0] + 4 * len, 0, len)); ok(apart(z[0] + 2 * len, z[0] + 4 * len, 0, len) < 0.01f, w);
    for (int k = 0; k < 3; k++) free(z[k]);
  }
  /* jumping into the middle of the song gives what would have played there */
  { cue q[2] = { EV(0, AGM_KNOB, 0, R_WANDER, 0.8f), EV(0, AGM_KNOB, 0, R_TRADE, 0.5f) };
    c = make(SR, 0); float *a = play(&c, 12, 120, q, 2, 1, &m); done(&c); c = make(SR, 0); float *b = play_from(&c, 8, 120, q, 2, 1, 8, &m); done(&c);
    ok(apart(a + 2 * (6 * SR), b + 2 * (2 * SR), 0, 5 * SR) < 0.02f, "a jump lands in the pattern that belongs there"); free(a); free(b); }
  /* a flick of the finger chops the slice off; a soft lift lets it play out */
  { float *z[2]; for (int k = 0; k < 2; k++) { cue q[2] = { EV(0.5, AGM_NOTE_ON, 1, 36, 1), EV(0.56, AGM_NOTE_OFF, 1, 0, k ? 1.0f : 0.3f) }; c = make(SR, 0); z[k] = play(&c, 2, 96, q, 2, 0, &m); done(&c); }
    ok(peak(z[1], (int)(0.6 * SR), (int)(0.75 * SR)) < 0.3f * peak(z[0], (int)(0.6 * SR), (int)(0.75 * SR)), "a flick chops the slice off"); free(z[0]); free(z[1]); }
  /* the song goes round while BUILD is held: it climbs on */
  { cue q[1] = { EV(0.5, AGM_KNOB, 0, R_BUILD, 1) }; c = make(SR, 0); y = play_from(&c, 2.5, 120, q, 1, 1, 60, &m); free(y);
    memset(hits, 0, sizeof hits); y = play_from(&c, 0.5, 120, 0, 0, 1, 0, &m); int k = 0; for (int i = 0; i < 128; i++) k += hits[i];
    printf("  hits in half a second, late in BUILD and after the song went back: %d\n", k); ok(k >= 16, "BUILD climbs on when the song goes back"); free(y); done(&c); }
  /* faults that two reviewers found, each heard once and then mended */
  { float *z[2]; for (int k = 0; k < 2; k++) { cue q[4] = { EV(0.5, AGM_NOTE_ON, 1, 36, 1), EV(0.52, AGM_BEND, 1, 0, k ? 7.0f : 0), EV(0.7, AGM_NOTE_OFF, 1, 0, 0.3f), EV(3.0, AGM_KNOB, 0, R_ROLL, 0.5f) };
      c = make(SR, 0); z[k] = play(&c, 5, 96, q, 4, 1, &m); done(&c); }
    ok(apart(z[0], z[1], 0, 2 * SR) > 0.05f && apart(z[0], z[1], (int)(4.0 * SR), m) < 0.003f, "a finger's bend does not stay for ROLL"); free(z[0]); free(z[1]); }
  { cue q[3] = { EV(2.0, AGM_QUIET, 0, 0, 0), EV(2.05, AGM_KNOB, 0, R_RUN, 0), EV(2.05, AGM_KNOB, 0, R_REVERSE, 0.5f) }; c = make(SR, 0);
    tell(&c, AGM_KNOB, 0, R_ROOM, 0); y = play(&c, 2.1, 96, q, 3, 1, &m); tell(&c, AGM_PLAY, 0, 0, 0); free(y); y = play(&c, 0.6, 96, 0, 0, 1, &m); ok(peak(y, 0, m) < 1e-6f, "what was made quiet does not come back backwards"); free(y); done(&c); }
  { cue q[2] = { EV(1.0, AGM_NOTE_ON, 1, 38, 0.9f), EV(1.0, AGM_NOTE_ON, 2, 36, 0.9f) }, f[1] = { EV(0.1, AGM_NOTE_OFF, 2, 0, 1) }; float *z[2];
    for (int k = 0; k < 2; k++) { c = make(SR, 0); free(play(&c, 1.02, 96, q, 2, 0, &m)); z[k] = play(&c, 0.2, 96, f, k, 0, &m); done(&c); }
    ok(peak(z[1], (int)(0.112 * SR), (int)(0.13 * SR)) < 0.3f * peak(z[0], (int)(0.112 * SR), (int)(0.13 * SR)), "a flick chops, also while another finger is down"); free(z[0]); free(z[1]); }
  { c = make(SR, "Warehouse"); tell(&c, AGM_KNOB, 0, R_ROOM, 0); memset(hits, 0, sizeof hits);
    y = play(&c, 1.0, 96, 0, 0, 1, &m); free(y); tell(&c, AGM_KNOB, 0, R_STOP, 1); free(play_from(&c, 0.3, 96, 0, 0, 1, 1.6, &m)); memset(hits, 0, sizeof hits);
    free(play_from(&c, 2, 96, 0, 0, 1, 2.08, &m)); int k = 0; for (int i = 0; i < 128; i++) k += hits[i]; ok(k == 0, "a tape that stands still tells no drums"); done(&c); }
  /* the drums it tells others */
  memset(hits, 0, sizeof hits); c = make(SR, 0); y = play(&c, 4.99, 96, 0, 0, 1, &m); free(y); done(&c);
  printf("  told to others in two bars: %d kicks, %d snares, %d hats\n", hits[36], hits[38], hits[42]); int want[3] = { 0, 0, 0 }; static const int D[3] = { D_KICK, D_SNARE, D_HAT };
  for (int d = 0; d < 3; d++) for (const char *s = CHOPS_BEAT[0][0][D[d]]; s && *s; s++) want[d] += *s != '.' && *s != '|';
  ok(hits[36] == want[0] && hits[38] == want[1] && hits[42] == want[2], "each hit is told once");
  /* the beat can be silent and the squares still play */
  { cue q[3] = { EV(0, AGM_KNOB, 0, R_RUN, 0), EV(2, AGM_NOTE_ON, 1, 36, 1), EV(2.1, AGM_NOTE_OFF, 1, 0, 0) }; c = make(SR, 0); y = play(&c, 5, 96, q, 3, 1, &m); ok(peak(y, 0, 2 * SR) < 1e-9f && peak(y, 2 * SR, 3 * SR) > 0.1f && peak(y, 4 * SR, m) < 0.003f, "beat off: only the fingers"); free(y); done(&c); }
}

/* two hands at random, ten seconds: strikes, presses, flicks, every hold square, some of them together, the song stopped and started. Then
 * all is let go, and it has to be the beat that nobody touched; and each drum told to others has ended */
static uint32_t dice;
static float rnd(void) { dice = dice * 1664525u + 1013904223u; return (float)(dice >> 8) / 16777216.0f; }
static void hands(void)
{
  for (int seed = 1; seed <= 24; seed++) {
    dice = (uint32_t)seed * 7919u; enum { N = 400 }; cue q[N]; int k = 0, m, on[4] = { 0, 0, 0, 0 }, id = 1; float held[9] = { 0 }; double t = 0.2;
    while (t < 10 && k < N - 20) {
      int f = (int)(rnd() * 4), h = (int)(rnd() * 9); t += 0.12 * rnd();
      if (rnd() < 0.6f) { if (!on[f]) { on[f] = id++; q[k++] = (cue)EV(t, AGM_NOTE_ON, on[f], 36 + (int)(rnd() * 16), rnd()); }
                          else if (rnd() < 0.5f) { q[k++] = (cue)EV(t, AGM_PRESS, on[f], 0, rnd()); }
                          else { q[k++] = (cue)EV(t, AGM_NOTE_OFF, on[f], 0, rnd()); on[f] = 0; } }
      else { held[h] = held[h] > 0 && rnd() < 0.6f ? 0 : rnd(); q[k++] = (cue)EV(t, AGM_KNOB, 0, R_ROLL + h, held[h]); }
    }
    for (int f = 0; f < 4; f++) if (on[f]) q[k++] = (cue)EV(10.1, AGM_NOTE_OFF, on[f], 0, 0.5f);
    for (int h = 0; h < 9; h++) q[k++] = (cue)EV(10.1, AGM_KNOB, 0, R_ROLL + h, 0);
    float bpm = 70 + 110 * rnd(); char w[90]; copy_t c = make(SR, 0), d = make(SR, 0); int was = ons - offs;
    float *x = play(&c, 20, bpm, 0, 0, 1, &m), *y = play(&d, 20, bpm, q, k, 1, &m); float late = apart(x, y, (int)(17.5 * SR), m);
    tell(&c, AGM_STOP, 0, 0, 0); tell(&d, AGM_STOP, 0, 0, 0); free(play(&c, 1, bpm, 0, 0, 0, &m)); free(play(&d, 1, bpm, 0, 0, 0, &m));
    snprintf(w, sizeof w, "hands %d: %.5f from the beat nobody touched, %d drums without an end", seed, late, ons - offs - was); ok(late < 0.004f && ons - offs == was, w);
    free(x); free(y); done(&c); done(&d);
  }
}

/* the demo: two bars plain, then what one hand can do, two bars at a time */
static void demo(const char *path)
{
  enum { N = 200 }; cue q[N]; int k = 0; const double b = 60.0 / 92; float *all = 0; int total = 0;
#define AT(beat, w, i, x, v) q[k++] = (cue)EV((beat) * b, w, i, x, v)
#define HOLD(r, from, to, v) AT(from, AGM_KNOB, 0, r, v); AT(to, AGM_KNOB, 0, r, 0)
  AT(8, AGM_NOTE_ON, 1, 36 + 2, 0.9f); AT(8.9, AGM_NOTE_OFF, 1, 0, 0); AT(9, AGM_NOTE_ON, 2, 36 + 2, 0.7f); AT(9.4, AGM_NOTE_OFF, 2, 0, 0); AT(10, AGM_NOTE_ON, 3, 36 + 11, 0.8f); AT(10.9, AGM_NOTE_OFF, 3, 0, 0); AT(11, AGM_NOTE_ON, 4, 36, 1); AT(11.4, AGM_NOTE_OFF, 4, 0, 0); AT(11.5, AGM_NOTE_ON, 5, 36 + 14, 1); AT(11.9, AGM_NOTE_OFF, 5, 0, 0);
  HOLD(R_ROLL, 15, 15.9, 0.7f); AT(16, AGM_KNOB, 0, R_WANDER, 0.6f); AT(16, AGM_KNOB, 0, R_ACCENT, 0.4f); AT(16, AGM_KNOB, 0, R_DICE, 7);
  HOLD(R_FILL, 23, 24, 0.9f); AT(24, AGM_KNOB, 0, R_TRADE, 0.5f); HOLD(R_ECHO, 27.5, 28, 1); HOLD(R_REVERSE, 30, 31, 1); HOLD(R_STOP, 31, 31.98, 0.3f);
  AT(32, AGM_KNOB, 0, R_SWAP, 1); AT(32, AGM_KNOB, 0, R_FROM, 1); HOLD(R_CRUSH, 36, 38, 0.6f); HOLD(R_SINK, 38, 39, 1); HOLD(R_BUILD, 40, 44, 1); AT(44, AGM_KNOB, 0, R_SWAP, 0); AT(44, AGM_KNOB, 0, R_WANDER, 0); AT(44, AGM_KNOB, 0, R_TRADE, 0); HOLD(R_FILL, 47, 48, 1);
  for (int i = 1; i < k; i++) for (int j = i; j > 0 && q[j].at < q[j - 1].at; j--) { cue t = q[j]; q[j] = q[j - 1]; q[j - 1] = t; }
  static const char *const WHO[3] = { "Dust, plain", "Steel, plain", "Attic, plain" };
  for (int s = 0; s < 3; s++) { copy_t c = make(SR, WHO[s]); int n, use = s ? 28 : k; cue r[N]; int m = 0; for (int i = 0; i < k; i++) if (use == k || q[i].at < 16 * b) r[m++] = q[i];
    float *y = play(&c, (s ? 16 : 52) * b, 92, r, m, 1, &n); all = realloc(all, sizeof(float) * 2 * (size_t)(total + n)); memcpy(all + 2 * total, y, sizeof(float) * 2 * (size_t)n); total += n; free(y); done(&c); }
  wav(path, all, total, SR); printf("%s: %.1f s, peak %.2f\n", path, (double)total / SR, peak(all, 0, total)); free(all);
}

int main(int argc, char **argv)
{
  if (argc > 2 && !strcmp(argv[1], "demo")) { demo(argv[2]); return 0; }
  static const struct { const char *name; void (*run)(void); } PART[] = { { "rates", rates }, { "knobs", knobs }, { "remix", remix }, { "squares", squares }, { "chance", chance_ }, { "hands", hands } };
  setvbuf(stdout, 0, _IOLBF, 0);
  for (int i = 0; i < 6; i++) if (argc < 2 || !strcmp(argv[1], PART[i].name)) { printf("%s\n", PART[i].name); PART[i].run(); }
  printf("%d checks, %d not right\n", checks, bad);
  return bad != 0;
}
