/* synthtest.c - SynthCore's tests (sh apple/Core/synth/test/run.sh).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 *   synthtest                   everything on the bench: the maths against libm, the table, the envelopes' times, events
 *                               on their own frame, any cut of the sound, the MPE standard's rules, stealing, every
 *                               parameter heard, a wild hour of nonsense
 *   synthtest brief             the same, a sixth of the made-up performances (for a chip that is pretended)
 *   synthtest golden FILE       a script of notes and settings plays to the hash the script names, on this chip too
 *   synthtest golden FILE new   the script again with the hashes as they are now (after a change that is meant)
 *   synthtest threads SECS      settings and patches from two threads while a third plays (for ThreadSanitizer) */
#include "../synth_int.h"
#include "../synth_math.h"
#include <math.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static int fails;
static void ok(int good, const char *what) { printf("%s %s\n", good ? "ok  " : "FAIL", what); if (!good) fails++; }
#define RATE 48000
#define ID(i) (synth_param_at(i)->id)

static int brief;                 /* (in qemu, where a second of sound takes three) */
static int rounds(int n) { return brief ? (n + 5) / 6 : n; }

static float L[RATE * 12], R[RATE * 12];
static synth *fresh(void) { synth *s = synth_new(RATE); if (!s) { puts("FAIL no memory"); exit(1); } return s; }
/* a synth whose one voice is a plain tone of level VOICE_GAIN: no strike, no decay, the master at 0 dB */
static synth *plain(void)
{
  synth *s = fresh();
  synth_set(s, SYNTH_OSC1_SHAPE, SYNTH_OSC1_SHAPE_SINE);
  synth_set(s, SYNTH_MASTER_VOLUME, 0); synth_set(s, SYNTH_AMP_STRIKE, 0);
  synth_set(s, SYNTH_AMP_ATTACK, 0.001f); synth_set(s, SYNTH_AMP_SUSTAIN, 100);
  return s;
}
static uint64_t hash(uint64_t h, const float *l, const float *r, int n)
{
  for (int i = 0; i < n; i++) {
    uint32_t u; memcpy(&u, &l[i], 4); h = (h ^ u) * 1099511628211ull;
    memcpy(&u, &r[i], 4); h = (h ^ u) * 1099511628211ull;
  }
  return h;
}
#define HASH0 14695981039346656037ull
static float loudest(const float *x, int n) { float m = 0; for (int i = 0; i < n; i++) if (fabsf(x[i]) > m) m = fabsf(x[i]); return m; }
/* the tone's frequency from its rising zero crossings */
static double hertz(const float *x, int n)
{
  double first = -1, last = -1; int count = 0;
  for (int i = 1; i < n; i++) if (x[i - 1] < 0 && x[i] >= 0) {
    last = i - 1 + x[i - 1] / ((double)x[i - 1] - x[i]);
    if (first < 0) first = last; else count++;
  }
  return count ? count * RATE / (last - first) : 0;
}
static double semis(double hz) { return hz > 0 ? 69 + 12 * log2(hz / 440) : -1000; }
/* what a bend of 14 bits is a share of: 8192 below the middle, 8191 above it, so both ends are reached */
static double bent(int v, double range) { return range * (v < 8192 ? (v - 8192) / 8192.0 : (v - 8192) / 8191.0); }
static int near(double a, double b, double by) { return fabs(a - b) <= by; }

static void maths(void)
{
  double e = 0, g = 0, w = 0;
  for (int i = -200000; i <= 200000; i++) { const double x = i * 0.000977; e = fmax(e, fabs(sm_exp2(x) / exp2(x) - 1)); }
  for (int i = 1; i <= 400000; i++) { const double x = (double)i * i * 1e-7; g = fmax(g, fabs(sm_log2(x) - log2(x))); }
  for (int i = 0; i < 400000; i++) { const uint32_t p = (uint32_t)i * 10737u + 5; w = fmax(w, fabs(sm_sine(p) - sin(p * (6.283185307179586 / 4294967296.0)))); }
  char t[160];
  snprintf(t, sizeof t, "maths against libm: 2^x to %.1e of itself, log2 to %.1e, the sine to %.1e", e, g, w);
  ok(e < 1e-12 && g < 1e-12 && w < 1e-7, t);
}

static int says(uint32_t id, float v, const char *want)
{
  char t[32]; const int n = synth_param_text(synth_param_index(id), v, t, sizeof t);
  if (!strcmp(t, want) && n == (int)strlen(want)) return 1;
  printf("     parameter %u at %g says \"%s\", not \"%s\"\n", (unsigned)id, v, t, want);
  return 0;
}

static void table(void)
{
  int order = 1, find = 1, knobs = 1, fit = 1;
  for (int i = 0; i < SYNTH_PARAMS; i++) {
    const synth_param *p = synth_param_at(i);
    if (i && synth_param_at(i - 1)->id >= p->id) order = 0;
    if (synth_param_index(p->id) != i || synth_param_find(p->key) != i) find = 0;
    if (synth_param_knob(i, p->min) != 0 || synth_param_knob(i, p->max) != 1) knobs = 0;
    for (int k = 0; k <= 20; k++) {
      const float v = synth_param_turn(i, k / 20.0f);
      if (v < p->min || v > p->max || fabsf(synth_param_turn(i, synth_param_knob(i, v)) - v) > 1e-4f * (p->max - p->min) || synth_param_fit(i, v) != v) knobs = 0;
    }
    if (synth_param_fit(i, NAN) != p->start || synth_param_fit(i, INFINITY) != p->start || synth_param_fit(i, -1e30f) != p->min || synth_param_fit(i, 1e30f) != p->max) fit = 0;
    if (synth_param_fit(i, p->start) != p->start) fit = 0;
  }
  ok(order && find && synth_param_index(0) == -1 && synth_param_index(99999) == -1 && synth_param_find("no.such") == -1 && !synth_param_at(-1) && !synth_param_at(SYNTH_PARAMS),
     "the table is in the order of its numbers, and finds each parameter by number and by key");
  ok(knobs, "a knob goes from end to end of every range and comes back to the value it was turned to");
  ok(fit, "no value outside its range, no half choices, and what is not a number is the start");
  ok(synth_param_at(synth_param_index(SYNTH_PLAY_VOICES))->max == MAXV, "as many voices as the table promises");
  int say = 1;
  say &= says(SYNTH_MASTER_VOLUME, -6, "-6.0 dB"); say &= says(SYNTH_MASTER_VOLUME, -60, "Off"); say &= says(SYNTH_MASTER_VOLUME, -0.04f, "0.0 dB");
  say &= says(SYNTH_MASTER_VOLUME, 5.96f, "6.0 dB"); say &= says(SYNTH_MASTER_BALANCE, -20, "-20 %"); say &= says(SYNTH_PLAY_VOICES, 16, "16");
  say &= says(SYNTH_PLAY_BEND_NOTE, 48, "48 st"); say &= says(SYNTH_PLAY_STRIKE_CURVE, 2, "Hard"); say &= says(SYNTH_AMP_ATTACK, 0.005f, "5.0 ms");
  say &= says(SYNTH_AMP_ATTACK, 0.0099f, "9.9 ms"); say &= says(SYNTH_AMP_ATTACK, 0.00996f, "10 ms"); say &= says(SYNTH_AMP_DECAY, 0.25f, "250 ms");
  say &= says(SYNTH_AMP_DECAY, 0.9996f, "1.00 s"); say &= says(SYNTH_AMP_DECAY, 12.345f, "12.35 s"); say &= says(SYNTH_AMP_SUSTAIN, 0, "0 %");
  say &= says(SYNTH_OSC2_FINE, 7, "7.0 ct"); say &= says(SYNTH_OSC1_FINE, -12.34f, "-12.3 ct"); say &= says(SYNTH_OSC1_SEMIS, -12, "-12 st"); say &= says(SYNTH_SUB_LEVEL, -60, "Off");
  char t[4]; const int n = synth_param_text(0, -6, t, sizeof t);
  ok(say && n == 7 && !strcmp(t, "-6."), "values in words, and never past the end of the room given");
}

static void opening(void)
{
  ok(!synth_new(0) && !synth_new(-1) && !synth_new(1e9) && !synth_new(NAN), "no synth at a rate there is not");
  synth *s = fresh();
  int start = 1, back = 1, sane = 1;
  for (int i = 0; i < SYNTH_PARAMS; i++) if (synth_get(s, ID(i)) != synth_param_at(i)->start) start = 0;
  for (int i = 0; i < 1024; i++) L[i] = R[i] = 9;
  synth_render(s, L, R, 1024);
  ok(start && loudest(L, 1024) == 0 && loudest(R, 1024) == 0, "a new synth has every parameter at its start and gives true silence");
  for (int i = 0; i < SYNTH_PARAMS; i++) for (int k = 0; k <= 4; k++) {
    const float v = synth_param_turn(i, k * 0.25f);
    synth_set(s, ID(i), v);
    if (synth_get(s, ID(i)) != v) back = 0;
    synth_set(s, ID(i), NAN); synth_set(s, ID(i), INFINITY);
    if (synth_get(s, ID(i)) != v) sane = 0;
  }
  synth_set(s, 12345, 1);
  ok(back && sane && synth_get(s, 12345) == 0, "every parameter gives back what it was set to, and is not moved by what is no number");
  float was[SYNTH_PARAMS];
  for (int i = 0; i < SYNTH_PARAMS; i++) was[i] = synth_get(s, ID(i));
  int keeps = synth_set_rate(s, 44100) && synth_rate(s) == 44100 && !synth_set_rate(s, 1);
  for (int i = 0; i < SYNTH_PARAMS; i++) if (was[i] != synth_get(s, ID(i)) || was[i] != s->p[i]) keeps = 0;
  ok(keeps, "another rate keeps every parameter (a host sets the rate after it has loaded the patch)");
  synth_free(s); synth_free(0);
}

static void times(void)
{
  static const float T[] = { 0.001f, 0.02f, 0.5f, 4 };
  int attack = 1, decay = 1, release = 1;
  for (int k = 0; k < 4; k++) {
    synth *s = plain();
    synth_set(s, SYNTH_AMP_ATTACK, T[k]); synth_set(s, SYNTH_AMP_SUSTAIN, 0); synth_set(s, SYNTH_AMP_DECAY, T[k]); synth_set(s, SYNTH_AMP_RELEASE, T[k]);
    synth_note_on(s, 0, 60, 1);
    const int n = (int)(T[k] * RATE + 0.5);
    int at = 0;
    while (s->v[0].stage == E_ATTACK && at < n * 2) { synth_render(s, L, R, 1); at++; }
    if (abs(at - n) > 1 + n / 2000) { attack = 0; printf("     attack of %g s took %d frames, not %d\n", T[k], at, n); }
    synth_render(s, L, R, n);
    if (!near(20 * log10(s->v[0].y), -60, 0.5)) { decay = 0; printf("     decay of %g s ends at %.2f dB\n", T[k], 20 * log10(s->v[0].y)); }
    synth_free(s);
    s = plain();
    synth_set(s, SYNTH_AMP_RELEASE, T[k]);
    synth_note_on(s, 0, 60, 1);
    synth_render(s, L, R, 4800);
    synth_note_off(s, 0, 60, 0);
    synth_render(s, L, R, n);
    if (!near(20 * log10(s->v[0].y), -60, 0.5)) { release = 0; printf("     release of %g s ends at %.2f dB\n", T[k], 20 * log10(s->v[0].y)); }
    synth_render(s, L, R, n + 64);
    synth_render(s, L, R, 512);
    synth_stats st; synth_stats_read(s, &st);
    const float rings = loudest(L, 512);             /* (what is left of it on the way down) */
    synth_render(s, L, R, 512);
    if (st.voices || rings > 1e-5f || loudest(L, 512) != 0) { release = 0; puts("     a note never ends"); }
    synth_free(s);
  }
  ok(attack, "an attack reaches the top when its time is over, from 1 ms to 4 s");
  ok(decay && release, "a decay and a release fall 60 dB in their time, and the note ends in true silence");
}

/* what a script can hold: enough for every kind of thing that can happen to a synth between two frames */
typedef struct { int at, kind, a, b, c; float v; synth_route r; } happening;
static void happen(synth *s, const happening *h)
{
  if (h->kind == 0) synth_midi(s, h->a, h->b, h->c);
  else if (h->kind == 1) synth_ramp(s, (uint32_t)h->a, h->v, h->b);
  else if (h->kind == 3) synth_route_set(s, h->a, h->r);
  else synth_set(s, (uint32_t)h->a, h->v);
}
static unsigned dice;
static unsigned roll(unsigned n) { dice ^= dice << 13; dice ^= dice >> 17; dice ^= dice << 5; return (dice >> 3) % n; }
static int by_time(const void *a, const void *b) { return ((const happening *)a)->at - ((const happening *)b)->at; }
static int make_up(happening *h, int n, int frames)
{
  for (int i = 0; i < n; i++) {
    h[i] = (happening){ .at = (int)roll((unsigned)frames), .kind = roll(8) ? 0 : 1 + (int)roll(3) };
    if (h[i].kind == 3) {
      const int to = (int)roll(SYNTH_TARGETS);
      h[i].a = (int)roll(SYNTH_ROUTES);
      h[i].r = (synth_route){ (int)roll(SYNTH_SOURCES), roll(3) ? 0 : (int)roll(SYNTH_SOURCES), to, 1 + (int)roll(2), 1 + (int)roll(2), synth_depth_turn(to, (float)roll(2001) / 1000 - 1) };
    } else if (h[i].kind) {
      const int p = (int)roll(SYNTH_PARAMS);
      h[i].a = (int)ID(p); h[i].b = (int)roll(5000); h[i].v = synth_param_turn(p, (float)roll(1001) / 1000);
    } else {
      static const int KIND[] = { 0x90, 0x90, 0x90, 0x80, 0x80, 0xB0, 0xD0, 0xE0, 0xE0, 0xA0 };
      static const int CC[] = { 1, 6, 64, 64, 74, 100, 101, 120, 121, 123 };
      const int k = KIND[roll(10)];
      h[i].a = k | (int)roll(16); h[i].b = k == 0xB0 ? CC[roll(10)] : (k & 0xE0) == 0x80 ? 40 + (int)roll(24) : (int)roll(128); h[i].c = (int)roll(128);
      if (k == 0xB0 && (h[i].b == 100 || h[i].b == 101)) h[i].c = (int)roll(3) * 3;      /* (RPN 0 and 6 now and then) */
    }
  }
  qsort(h, (size_t)n, sizeof *h, by_time);
  for (int i = 1; i < n; i++) if (h[i].at == h[i - 1].at) h[i].at = h[i - 1].at;
  return n;
}
/* the script played, the sound asked for in pieces of at most `piece` frames (random ones; 0: from event to event) */
static uint64_t play(const happening *h, int n, int frames, int piece, float *high)
{
  synth *s = fresh();
  int at = 0, i = 0;
  uint64_t sum = HASH0;
  while (at < frames) {
    while (i < n && h[i].at == at) happen(s, &h[i++]);
    int go = (i < n ? h[i].at : frames) - at;
    if (piece) { const int most = 1 + (int)roll((unsigned)piece); if (go > most) go = most; }
    synth_render(s, L, R, go);
    sum = hash(sum, L, R, go);
    if (high) for (int k = 0; k < go; k++) { if (!sm_sane(L[k]) || !sm_sane(R[k])) *high = 1e9f; else *high = fmaxf(*high, fmaxf(fabsf(L[k]), fabsf(R[k]))); }
    at += go;
  }
  synth_free(s);
  return sum;
}

static void cuts(void)
{
  static happening h[600];
  int same = 1;
  dice = 20261222;
  for (int k = 0; k < rounds(12); k++) {
    const int n = make_up(h, 400, RATE * 2);
    const uint64_t whole = play(h, n, RATE * 2, 0, 0);
    if (play(h, n, RATE * 2, 7, 0) != whole || play(h, n, RATE * 2, 300, 0) != whole || play(h, n, RATE * 2, 1, 0) != whole) same = 0;
  }
  char t[120]; snprintf(t, sizeof t, "the sound is the same to the last bit however it is cut (%d made-up performances, 4 ways each)", rounds(12));
  ok(same, t);
}

static void wild(void)
{
  static happening h[6000];
  float high = 0;
  dice = 7;
  for (int k = 0; k < rounds(20); k++) { make_up(h, 6000, RATE * 3); play(h, 6000, RATE * 3, 512, &high); }
  char t[120]; snprintf(t, sizeof t, "%d seconds of %d random events: every sample a number, the loudest %.2f", rounds(20) * 3, rounds(20) * 6000, high);
  ok(high < 2 * VOICES * 0.25f * 5.8f, t);         /* (6 dB of master, two pulses of up to 1.9, the sub and the noise) */
}

static void frames(void)
{
  int exact = 1;
  for (int k = 0; k < 200; k += 7) {
    synth *s = plain();
    synth_render(s, L, R, 1000 + k);
    synth_note_on(s, 1, 69, 1);
    synth_render(s, L, R, 64);
    /* (the sine starts from zero: its first frame is 0, its second is not) */
    if (L[0] != 0 || L[1] == 0) exact = 0;
    synth_free(s);
  }
  ok(exact, "a note starts on the very frame it was struck");
  synth *s = plain();
  synth_set(s, SYNTH_AMP_STRIKE, 100);
  synth_render(s, L, R, 10);
  synth_set(s, SYNTH_PLAY_STRIKE_CURVE, SYNTH_PLAY_STRIKE_CURVE_FIXED);
  synth_note_on(s, 1, 69, 0.1f);
  synth_render(s, L, R, 4800);
  int now = near(loudest(L, 4800), 0.25, 0.001);
  synth_set(s, SYNTH_AMP_SUSTAIN, 0); synth_set(s, SYNTH_AMP_DECAY, 0.001f);
  synth_render(s, L, R, 4800);
  now &= s->v[0].y == 0;                          /* (and not a number too small to be reckoned with quickly) */
  ok(now, "a note is struck by the settings of its moment, and one with no sustain falls to nothing");
  synth_free(s);
}

/* one tone's pitch in semitones after what was sent has settled */
static double pitch(synth *s) { synth_render(s, L, R, 2048); synth_render(s, L, R, RATE / 2); return semis(hertz(L, RATE / 2)); }

/* the biggest step between two frames */
static float jump(const float *x, int n) { float m = 0; for (int i = 1; i < n; i++) m = fmaxf(m, fabsf(x[i] - x[i - 1])); return m; }

static void mpe(void)
{
  synth *s = plain();
  synth_set(s, SYNTH_AMP_RELEASE, 20);
  synth_midi(s, 0x91, 69, 100);
  ok(near(pitch(s), 69, 0.001), "A4 is 440 Hz to a thousandth of a semitone");
  synth_midi(s, 0xE1, 0x7F, 0x7F);
  ok(near(pitch(s), 69 + 48, 0.001), "a finger's bend goes 48 semitones (RP-053's start for a finger's channel)");
  synth_midi(s, 0xE1, 0, 0x40);
  synth_midi(s, 0xE0, 0, 0);
  ok(near(pitch(s), 67, 0.001), "the bend of the first channel moves every note, by 2 semitones");
  synth_midi(s, 0xE0, 0, 0x40);
  synth_midi(s, 0xE1, 0, 0x50);
  const double octave = 69 + bent(0x50 << 7, 48);
  const double up = pitch(s);
  synth_midi(s, 0x81, 69, 0);
  synth_midi(s, 0xE1, 0, 0);
  ok(near(up, octave, 0.001) && near(pitch(s), octave, 0.001), "a note let go no longer follows its channel's bend: the finger may be on its way to another");
  synth_midi(s, 0xE0, 0x7F, 0x7F);
  ok(near(pitch(s), octave + 2, 0.001), "but it still follows the first channel's");
  synth_free(s);

  s = plain();
  synth_midi(s, 0xE3, 0, 0x60);
  synth_midi(s, 0x93, 60, 100);
  ok(near(pitch(s), 60 + bent(0x60 << 7, 48), 0.001), "a note starts at the bend its channel already had");
  synth_midi(s, 0xB3, 101, 0); synth_midi(s, 0xB3, 100, 0); synth_midi(s, 0xB3, 6, 24);
  ok(near(pitch(s), 60 + bent(0x60 << 7, 24), 0.001) && synth_get(s, SYNTH_PLAY_BEND_NOTE) == 24, "a controller that names its bend range (RPN 0) is believed, and the screens see it");
  synth_midi(s, 0xB3, 101, 127); synth_midi(s, 0xB3, 100, 127); synth_midi(s, 0xB3, 6, 5);
  int none = synth_get(s, SYNTH_PLAY_BEND_NOTE) == 24;
  synth_midi(s, 0xB3, 101, 0); synth_midi(s, 0xB3, 100, 0);
  synth_midi(s, 0xB3, 99, 1); synth_midi(s, 0xB3, 98, 2); synth_midi(s, 0xB3, 6, 5);
  none &= synth_get(s, SYNTH_PLAY_BEND_NOTE) == 24;
  ok(none, "data for no parameter, or for one that is not registered, moves none");
  synth_midi(s, 0xB3, 121, 0);
  ok(near(pitch(s), 60, 0.001), "\"reset all controllers\" takes a channel's bend back");
  synth_free(s);

  synth_stats st;
  s = plain();
  synth_midi(s, 0xB2, 64, 127);                   /* the pedal on a finger's channel is nobody's */
  synth_midi(s, 0x92, 60, 100); synth_midi(s, 0x82, 60, 0);
  synth_render(s, L, R, RATE);
  synth_stats_read(s, &st);
  const int ignored = st.voices == 0;
  synth_midi(s, 0xB0, 64, 127);
  synth_midi(s, 0x92, 60, 100); synth_midi(s, 0x82, 60, 0);
  synth_render(s, L, R, RATE);
  synth_stats_read(s, &st);
  const int kept = st.voices == 1;
  synth_midi(s, 0xB0, 64, 0);
  synth_render(s, L, R, RATE);
  synth_stats_read(s, &st);
  ok(ignored && kept && st.voices == 0, "the pedal counts on the first channel only, keeps a finger's note, and lets it go");
  synth_midi(s, 0x92, 60, 100); synth_midi(s, 0xB2, 120, 0);
  synth_render(s, L, R, 480);
  synth_stats_read(s, &st);
  const int still = st.voices == 1;
  synth_midi(s, 0xB0, 120, 0);
  synth_render(s, L, R, 480);
  synth_stats_read(s, &st);
  ok(still && st.voices == 0, "so does \"all sound off\"");
  synth_midi(s, 0x92, 60, 100); synth_midi(s, 0x93, 62, 100); synth_midi(s, 0x93, 62, 0);
  synth_render(s, L, R, RATE);
  synth_stats_read(s, &st);
  const int one = st.voices == 1;
  synth_midi(s, 0xB0, 123, 0);
  synth_render(s, L, R, RATE);
  synth_stats_read(s, &st);
  ok(one && st.voices == 0, "a strike of 0 lets go, and \"all notes off\" on the first channel lets go of every finger");
  synth_free(s);

  s = plain();
  synth_set(s, SYNTH_PLAY_BEND_NOTE, 12);
  synth_midi(s, 0x95, 69, 100); synth_midi(s, 0xE5, 0x7F, 0x7F);
  synth_render(s, L, R, 480);
  float last = 0;
  for (int i = 0; last < 0.2f && i < 4800; i++) { synth_render(s, L, R, 1); last = L[0]; }     /* (stopped near the top of its wave) */
  synth_midi(s, 0xB0, 101, 0); synth_midi(s, 0xB0, 100, 6); synth_midi(s, 0xB0, 6, 0);
  synth_render(s, L, R, 480);
  synth_stats_read(s, &st);
  const int stopped = st.voices == 0 && fmaxf(fabsf(L[0] - last), jump(L, 480)) < 0.25f / (0.003f * RATE) + 0.25f * 6.2832f * 880 / RATE;       /* (it faded) */
  synth_midi(s, 0xE5, 0x7F, 0x7F); synth_midi(s, 0x95, 69, 100);
  const double two = pitch(s);
  synth_midi(s, 0xE0, 0, 0);
  ok(stopped && near(two, 71, 0.001) && near(pitch(s), 71, 0.001), "with no finger channels (RPN 6 says 0) a channel is a keyboard: it bends 2, by itself");
  synth_midi(s, 0xB0, 101, 0); synth_midi(s, 0xB0, 100, 6); synth_midi(s, 0xB0, 6, 15);
  synth_render(s, L, R, 480);
  synth_midi(s, 0xE5, 0x7F, 0x7F); synth_midi(s, 0x95, 60, 100);
  ok(near(pitch(s), 108, 0.001) && synth_get(s, SYNTH_PLAY_BEND_NOTE) == 48, "and with fifteen (RPN 6) it is a finger again, with 48");
  synth_midi(s, 0xE6, 0x7F, 0x7F);
  synth_midi(s, 0xB0, 120, 0); synth_midi(s, 0xB0, 121, 0);
  synth_midi(s, 0x95, 60, 100);
  const double five = pitch(s);
  synth_midi(s, 0xB0, 120, 0); synth_midi(s, 0x96, 62, 100);
  ok(near(five, 60, 0.001) && near(pitch(s), 62, 0.001), "\"reset all controllers\" on the first channel takes every finger's bend back");
  synth_free(s);

  /* two zones, in the order JUCE's setZoneLayout and a LinnStrument with two splits send them: the upper one's ranges
     are not this one's */
  static const struct { int ch, lsb, v; } ZONES[] = { { 0, 6, 0 }, { 15, 6, 0 }, { 0, 6, 7 }, { 1, 0, 48 }, { 0, 0, 2 }, { 15, 6, 7 }, { 14, 0, 24 }, { 15, 0, 5 } };
  s = plain();
  for (int i = 0; i < 8; i++) { synth_midi(s, 0xB0 | ZONES[i].ch, 100, ZONES[i].lsb); synth_midi(s, 0xB0 | ZONES[i].ch, 101, 0); synth_midi(s, 0xB0 | ZONES[i].ch, 6, ZONES[i].v); }
  const int lower = synth_get(s, SYNTH_PLAY_BEND_NOTE) == 48 && synth_get(s, SYNTH_PLAY_BEND_ALL) == 2;
  synth_free(s);
  s = plain();                                    /* (and an upper zone alone: its fingers' range counts, its first channel's does not) */
  for (int i = 5; i < 8; i++) { synth_midi(s, 0xB0 | ZONES[i].ch, 100, ZONES[i].lsb); synth_midi(s, 0xB0 | ZONES[i].ch, 101, 0); synth_midi(s, 0xB0 | ZONES[i].ch, 6, ZONES[i].v); }
  ok(lower && synth_get(s, SYNTH_PLAY_BEND_NOTE) == 24 && synth_get(s, SYNTH_PLAY_BEND_ALL) == 2, "another zone's bend ranges leave the fingers' own alone");
  synth_free(s);
}

/* two controllers at once, and the screen: each a hand of its own */
static int voices(synth *s) { synth_stats st; synth_render(s, L, R, RATE); synth_stats_read(s, &st); return st.voices; }
static void hands(void)
{
  happening h[400];
  dice = 77;
  const int frames = 6000;
  synth *a = fresh(), *b = fresh();
  int same = 1;
  const int n = make_up(h, 400, frames);
  static float L2[6000], R2[6000];
  for (int i = 0, at = 0; i <= n; i++) {
    const int to = i < n ? h[i].at : frames;
    synth_render(a, L + at, R + at, to - at);
    synth_render(b, L2 + at, R2 + at, to - at);
    at = to;
    if (i == n) break;
    happen(a, &h[i]);
    if (h[i].kind == 0) synth_midi_from(b, 9, h[i].a, h[i].b, h[i].c); else happen(b, &h[i]);
  }
  same = !memcmp(L, L2, frames * sizeof *L) && !memcmp(R, R2, frames * sizeof *R) && loudest(L, frames) > 0.001f;
  ok(same, "what one hand plays, any other hand plays the same, to the last bit");
  synth_free(a); synth_free(b);

  synth *s = plain();
  synth_set(s, SYNTH_AMP_RELEASE, 0.01f);
  synth_midi_from(s, 1, 0x91, 69, 100);
  synth_midi_from(s, 2, 0xE1, 0x7F, 0x7F); synth_midi_from(s, 0, 0xE1, 0, 0); synth_midi_from(s, 2, 0xE0, 0x7F, 0x7F);
  const double alone = pitch(s);
  synth_midi_from(s, 1, 0xE0, 0x7F, 0x7F);
  ok(near(alone, 69, 0.001) && near(pitch(s), 71, 0.001), "a finger's and a keyboard's bend are their own hand's: another's on the same channel moves nothing");
  synth_midi_from(s, 2, 0x81, 69, 0); synth_midi_from(s, 2, 0xB0, 123, 0);
  const int stays = voices(s);
  synth_midi_from(s, 1, 0xB0, 123, 0);
  ok(stays == 1 && voices(s) == 0, "another hand's lift, or its \"all notes off\", leaves the note; its own ends it");
  synth_midi_from(s, 3, 0xB0, 64, 127);
  synth_midi_from(s, 1, 0x92, 60, 100); synth_midi_from(s, 1, 0x82, 60, 0);
  const int kept = voices(s);
  synth_midi_from(s, 1, 0xB0, 64, 127); synth_midi_from(s, 3, 0xB0, 64, 0);
  const int still = voices(s);
  synth_midi_from(s, 1, 0xB0, 121, 0);
  ok(kept == 1 && still == 1 && voices(s) == 0, "any hand's pedal keeps the notes of all, until the last one is up (\"reset all controllers\" lifts it too)");
  synth_midi_from(s, 1, 0x92, 60, 100);
  synth_midi_from(s, 2, 0xB0, 101, 0); synth_midi_from(s, 2, 0xB0, 100, 6); synth_midi_from(s, 2, 0xB0, 6, 0);
  const int on = voices(s);
  synth_midi_from(s, 2, 0x95, 69, 100); synth_midi_from(s, 1, 0xB0, 123, 0); synth_midi_from(s, 2, 0xE5, 0x7F, 0x7F);
  ok(on == 1 && near(pitch(s), 71, 0.001), "one hand without fingers (RPN 6 says 0) stops nothing of the others', and is a keyboard");
  synth_midi_from(s, 2, 0xB0, 64, 127); synth_midi_from(s, 1, 0x91, 60, 100); synth_midi_from(s, 1, 0x81, 60, 0);
  synth_midi_from(s, 2, 0xB5, 120, 0);
  ok(voices(s) == 0, "whose pedal is its channel's alone, and whose \"all sound off\" too");
  synth_free(s);

  s = plain();                                    /* (the wheel opens the level of the note) */
  synth_set(s, SYNTH_OSC1_LEVEL, -60);
  synth_route_set(s, 0, (synth_route){ SYNTH_FROM_WHEEL, 0, SYNTH_TO_OSC1_LEVEL, 1, 1, 48 });
  synth_midi_from(s, 1, 0x91, 69, 100);
  synth_render(s, L, R, RATE / 2);
  const float low = loudest(L + RATE / 4, RATE / 4);
  synth_midi_from(s, 15, 0xB0, 1, 127);
  synth_render(s, L, R, RATE / 2);
  const float high = loudest(L + RATE / 4, RATE / 4);
  synth_midi_from(s, 2, 0xB3, 1, 0);              /* (a finger's channel has none) */
  synth_render(s, L, R, RATE / 2);
  const float same_high = loudest(L + RATE / 4, RATE / 4);
  synth_midi_from(s, 1, 0xB0, 1, 0);
  synth_render(s, L, R, RATE / 2);
  const float back = loudest(L + RATE / 4, RATE / 4);
  ok(high > 0.1f && low < 0.001f && same_high > 0.99f * high && back < 0.001f, "the wheel is one for all: the screen's moves a keyboard's note, and the keyboard's own turns it back");
  synth_midi_from(s, 99, 0x91, 60, 100); synth_note_on(s, 256, 60, 1); synth_note_on(s, -1, 60, 1); synth_bend(s, 256, 1); synth_control(s, 256, 64, 127);
  synth_free(s);
  puts("ok   a hand or a channel nobody has does no harm");

  s = plain();                                    /* (an instrument is unplugged while it is played, and another gets its number) */
  synth_set(s, SYNTH_AMP_RELEASE, 0.01f);
  synth_midi_from(s, 15, 0xB0, 1, 127);
  synth_midi_from(s, 1, 0x91, 60, 100); synth_midi_from(s, 1, 0xB0, 64, 127); synth_midi_from(s, 1, 0x92, 64, 100); synth_midi_from(s, 1, 0x82, 64, 0);
  synth_midi_from(s, 2, 0x91, 67, 100);
  synth_midi_from(s, 1, 0xE0, 0x7F, 0x7F);
  const int three = voices(s);
  synth_midi_from(s, 1, 0xFF, 0, 0);
  const int one = voices(s);
  synth_midi_from(s, 2, 0xFF, 0, 0);
  ok(three == 3 && one == 1 && voices(s) == 0, "a hand that is handed over lets go of what its fingers and its pedal held, and of nobody else's");
  synth_midi_from(s, 1, 0x90, 69, 100);
  const double fresh_one = pitch(s);
  synth_midi_from(s, 1, 0xFF, 0, 0);
  synth_midi_from(s, 1, 0xB0, 101, 0); synth_midi_from(s, 1, 0xB0, 100, 6); synth_midi_from(s, 1, 0xB0, 6, 0);
  synth_midi_from(s, 1, 0xB5, 64, 127); synth_midi_from(s, 15, 0xB0, 1, 127);
  synth_midi_from(s, 1, 0xFF, 0, 0);
  synth_midi_from(s, 1, 0x95, 69, 100); synth_midi_from(s, 1, 0xE0, 0x7F, 0x7F);
  synth_played p;
  ok(near(fresh_one, 69, 0.001) && near(pitch(s), 71, 0.001), "and it begins as a new one: not bent, with fingers again");
  synth_midi_from(s, 1, 0x85, 69, 0);
  ok(voices(s) == 0, "and with no pedal down");
  synth_played_read(s, &p);
  ok(p.wheel == 1, "the wheel stays where it was turned to last, by whomever");
  synth_free(s);
}

/* what a screen is told of the hands */
static int down_on(const synth_played *p) { int n = 0; for (int k = 0; k < 128; k++) n += p->keys[k >> 5] >> (k & 31) & 1; return n; }
static int is_down(const synth_played *p, int k) { return p->keys[k >> 5] >> (k & 31) & 1; }
static void played(void)
{
  synth *s = plain();
  synth_played p;
  synth_played_read(s, &p);
  ok(p.key == -1 && !down_on(&p) && p.wheel == 0, "before the first note nothing is played");
  synth_midi_from(s, 1, 0x91, 60, 127); synth_midi_from(s, 4, 0x91, 127, 64); synth_midi_from(s, 4, 0xD1, 127, 0); synth_midi_from(s, 4, 0xB1, 74, 0);
  synth_midi_from(s, 4, 0xE1, 0, 0); synth_midi_from(s, 1, 0xD1, 10, 0); synth_midi_from(s, 15, 0xB0, 1, 127);
  synth_render(s, L, R, 64);
  synth_played_read(s, &p);
  ok(down_on(&p) == 2 && is_down(&p, 60) && is_down(&p, 127) && p.key == 127 && p.press == 1 && p.slide == 0 && near(p.bend, -48, 0.001) && p.strike > 0.3f && p.strike < 0.7f && p.wheel == 1,
     "the keys of every hand are seen, and the finger that came last: its press, slide and bend");
  synth_midi_from(s, 4, 0x81, 127, 0);
  synth_render(s, L, R, 64);
  synth_played_read(s, &p);
  ok(down_on(&p) == 1 && p.key == 60 && near(p.press, 10 / 127.0, 1e-6) && p.bend == 0, "lifted, the one before it is the last again");
  synth_midi_from(s, 1, 0xB0, 64, 127); synth_midi_from(s, 1, 0x81, 60, 0);
  synth_render(s, L, R, 64);
  synth_played_read(s, &p);
  const int kept = down_on(&p) == 1 && is_down(&p, 60);
  synth_midi_from(s, 1, 0xB0, 64, 0);
  synth_render(s, L, R, 64);
  synth_played_read(s, &p);
  ok(kept && !down_on(&p) && p.key == 60, "a key the pedal keeps is still down, and up when the pedal is");
  synth_free(s);
}

/* what other threads say */
static void saying(void)
{
  synth *a = plain(), *b = plain();
  static float L2[4096], R2[4096];
  int same = 1;
  for (int k = 0; k < 40; k++) {
    const int m[4][3] = { { 0x91 + k % 5, 50 + k, 90 }, { 0xE1 + k % 5, 0, 60 + k }, { 0xD1 + k % 5, k * 3, 0 }, { 0x81 + k % 5, 46 + k, 10 } };
    for (int i = 0; i < 4; i++) { synth_midi_from(a, k % 3, m[i][0], m[i][1], m[i][2]); same &= synth_say(b, k % 3, m[i][0], m[i][1], m[i][2]); }
    same &= synth_unheard(b) == 4;
    synth_render(a, L, R, 100 + k); synth_render(b, L2, R2, 100 + k);
    same &= synth_unheard(b) == 0 && !memcmp(L, L2, (size_t)(100 + k) * sizeof *L);
  }
  ok(same && loudest(L, 100) > 0.001f, "what is said from outside is heard from the next render's first frame, in its order, to the last bit");
  synth_free(a); synth_free(b);

  synth *s = plain();
  int in = 0;
  for (int i = 0; i < 3000; i++) in += synth_say(s, 1, 0xD1, i, 0);
  const int full = in == 1024 && synth_unheard(s) == 1024 && !synth_say(s, 1, 0x91, 60, 100);
  synth_render(s, L, R, 64);
  ok(full && synth_unheard(s) == 0 && synth_say(s, 1, 0x91, 60, 100), "where nothing renders a thousand wait and no more; once heard, there is room again");
  synth_hush(s);
  synth_say(s, 1, 0x91, 72, 100);
  synth_render(s, L, R, 2048);
  synth_stats st;
  synth_stats_read(s, &st);
  ok(st.notes == 1 && st.voices == 1 && near(pitch(s), 72, 0.001), "a hush forgets what was said before it and not what is said after");
  ok(!synth_say(s, 0, 0xF8, 0, 0) && !synth_say(s, 0, 0x40, 0, 0), "a clock's tick and what is no message are not taken");
  synth_hush(s); synth_render(s, L, R, 64);
  synth_say(s, 7, 0x91, 60, 100); synth_say(s, 7, 0xFF, 0, 0);
  synth_render(s, L, R, 64);
  synth_played p;
  synth_played_read(s, &p);
  ok(p.key == 72 && !down_on(&p), "but that a hand is handed over is");
  synth_free(s);
}

/* a host stops, jumps and starts: what it says next may stand on the very next frame */
static void starting(void)
{
  synth *s = plain();
  synth_stats st;
  int count = 1;
  for (int first = 0; first < 6; first++) {        /* (each of them once as the very first) */
    synth_note_on(s, 3, 50, 1);
    synth_render(s, L, R, 1000);
    synth_set(s, SYNTH_MASTER_BALANCE, 0);
    synth_hush(s);
    for (int k = 0; k < 6; k++) switch ((first + k) % 6) {
    case 0: synth_midi(s, 0xB0, 64, 127); break;
    case 1: synth_midi(s, 0xE1, 0x7F, 0x7F); break;
    case 2: synth_ramp(s, SYNTH_MASTER_BALANCE, -100, 40000); break;
    case 3: synth_note_on(s, 1, 60, 1); break;
    case 4: synth_press(s, 1, 0.5f); break;
    default: synth_slide(s, 1, 0.75f); break;
    }
    synth_note_off(s, 1, 60, 0);
    const double there = pitch(s);
    synth_stats_read(s, &st);
    if (!near(there, 108, 0.001) || st.voices != 1 || !near(synth_get(s, SYNTH_MASTER_BALANCE), -65.1, 0.2) || s->ch[1].press != 0.5f || s->ch[1].slide != 0.75f) count = 0;
  }
  ok(count, "after a host's reset, whatever it sends for the very next frame counts: note, pedal, bend, press, slide, automation");
  synth_hush(s);
  synth_render(s, L, R, 0);
  synth_note_on(s, 1, 60, 1);
  synth_render(s, L, R, 480);
  synth_render(s, L, R, 0);
  synth_stats_read(s, &st);
  ok(st.voices == 1, "a render of no frames does no harm");
  synth_free(s);

  /* a note and the volume it is to be played at, on one frame, in either order; and the first note of a new synth */
  s = plain();
  synth_note_on(s, 1, 84, 1);
  synth_render(s, L, R, 480);
  const float first = loudest(L, 480);
  int opens = 1;
  for (int k = 0; k < 4; k++) {
    synth_hush(s); synth_set(s, SYNTH_MASTER_VOLUME, 0);
    synth_render(s, L, R, 1000 + 7 * k);
    if (k & 1) synth_note_on(s, 1, 84, 1);
    synth_ramp(s, SYNTH_MASTER_VOLUME, k & 2 ? -40 : -60, 0);
    if (!(k & 1)) synth_note_on(s, 1, 84, 1);
    synth_render(s, L, R, 480);
    const float loud = loudest(L, 480);
    if (k & 2 ? !near(loud / first, 0.01, 0.0002) : loud != 0) opens = 0;
  }
  ok(opens && near(first, 0.25, 0.005), "a note opens at the volume of its own frame, and a new synth's first one is whole");
  synth_free(s);
}

/* a host's automation on its way, and somebody who sets the same parameter */
static void newest(void)
{
  float top[SYNTH_PARAMS];
  for (int i = 0; i < SYNTH_PARAMS; i++) top[i] = synth_param_at(i)->max;
  int patch = 1, knob = 1, half = 1;
  for (int hush = 0; hush < 2; hush++) for (int early = 0; early < 2; early++) {
    synth *s = plain();                            /* (a ramp as long as its buffer still has its last step to go at the end) */
    synth_ramp(s, SYNTH_AMP_SUSTAIN, 0, early ? 48000 : 512);
    synth_render(s, L, R, 512);
    synth_set_all(s, top);
    if (hush) synth_hush(s);
    synth_render(s, L, R, 48000);
    if (synth_get(s, SYNTH_AMP_SUSTAIN) != 100 || s->p[I_AMP_SUSTAIN] != 100 || s->ramping) patch = 0;
    synth_ramp(s, SYNTH_AMP_SUSTAIN, 0, 9600);
    synth_render(s, L, R, 4800);
    synth_set(s, SYNTH_AMP_SUSTAIN, 90);
    synth_render(s, L, R, 48000);
    if (synth_get(s, SYNTH_AMP_SUSTAIN) != 90 || s->p[I_AMP_SUSTAIN] != 90 || s->ramping) knob = 0;
    synth_ramp(s, SYNTH_AMP_SUSTAIN, 10, 9600);
    synth_render(s, L, R, 4800);
    synth_hush(s);
    synth_render(s, L, R, 64);
    if (synth_get(s, SYNTH_AMP_SUSTAIN) != 10 || s->p[I_AMP_SUSTAIN] != 10 || !near(s->sustain, 0.1, 1e-6) || s->ramping) half = 0;
    synth_free(s);
  }
  ok(patch && knob && half, "a patch or a knob set during a ramp wins, and a ramp that is cut off leaves its goal, not the way there");
}

static void stealing(void)
{
  synth *s = plain();
  synth_stats st;
  for (int k = 0; k < 40; k++) { synth_note_on(s, k % 16, 40 + k, 1); synth_render(s, L, R, 480); }
  synth_render(s, L, R, 480);
  synth_stats_read(s, &st);
  int newest = 1;
  for (int k = 24; k < 40; k++) { int there = 0; for (int i = 0; i < VOICES; i++) there |= s->v[i].state == V_HELD && s->v[i].key == 40 + k; newest &= there; }
  ok(st.voices == 16 && st.notes == 40 && st.cut == 0 && newest, "forty notes held: the newest sixteen sound");
  synth_free(s);

  /* a low tone cut short by another, a hundred times: a step no bigger than the tones' own slope and the fade's */
  s = plain();
  synth_set(s, SYNTH_PLAY_VOICES, 1);
  float worst = 0;
  for (int k = 0; k < 100; k++) {
    synth_note_on(s, 1 + k % 2, 45 + k % 2, 1);
    synth_render(s, L, R, 1000 + 13 * k);
    worst = fmaxf(worst, jump(L, 1000 + 13 * k));
  }
  synth_stats_read(s, &st);
  const float slope = 0.25f * 2 * 3.14159f * 117 / RATE, fade = 0.25f / (0.003f * RATE), rise = 0.25f * 1.5f / (0.001f * RATE);
  char t[120]; snprintf(t, sizeof t, "a stolen note fades: the biggest step is %.4f, a cut would be up to 0.25", worst);
  ok(worst < 2 * slope + fade + rise && st.voices == 1, t);
  synth_free(s);

  s = plain();
  for (int k = 0; k < 16; k++) { synth_note_on(s, 1, 40 + k, 1); synth_render(s, L, R, 480); }
  synth_note_off(s, 1, 50, 0);
  synth_note_on(s, 1, 90, 1);
  int gone = 0, held = 0;
  for (int i = 0; i < VOICES; i++) { gone |= s->v[i].key == 50 && s->v[i].state == V_LEFT; held += s->v[i].state == V_HELD; }
  ok(gone && held == 16, "a note let go is stolen before one that is held");
  /* the pedal down, a bass, and one key again and again: on one channel (a keyboard), and on the next one each time (MPE) */
  int bass = 1;
  for (int fingers = 0; fingers < 2; fingers++) {
    synth *q = plain();
    synth_midi(q, 0xB0, 64, 127);
    synth_midi(q, 0x90, 36, 100); synth_midi(q, 0x80, 36, 0);
    synth_midi(q, 0xE4, 0, 0x50);                  /* (another key slid up and let go: it no longer sounds as 72) */
    synth_midi(q, 0x94, 72, 100); synth_midi(q, 0x84, 72, 0);
    synth_midi(q, 0xE4, 0, 0x40);
    for (int k = 0; k < 40; k++) {
      const int ch = fingers ? 5 + k % 3 : 0;
      synth_midi(q, 0x90 | ch, 72, 100); synth_render(q, L, R, 2400); synth_midi(q, 0x80 | ch, 72, 0); synth_render(q, L, R, 2400);
    }
    int kept = 0, other = 0, same = 0;
    for (int i = 0; i < VOICES; i++) if (q->v[i].state == V_KEPT) { kept |= q->v[i].key == 36; other |= q->v[i].key == 72 && q->v[i].own > 1; same += q->v[i].key == 72 && q->v[i].own == 0; }
    if (!kept || !other || same != 1) bass = 0;
    synth_free(q);
  }
  ok(bass, "a key repeated under the pedal does not pile up, and the pedal's other notes stay");
  synth_hush(s);
  synth_render(s, L, R, 256);
  synth_stats_read(s, &st);
  ok(loudest(L, 256) == 0 && st.voices == 0, "hushed: silence at once");
  synth_free(s);
}

/* a short piece that gives every parameter something to do: both oscillators in shapes that have a width, the filter on,
   a route from everything that only routes make heard, every effect on, and beats so quick that the longest echo comes too */
static uint64_t piece_with(int i, float v)
{
  synth *s = fresh();
  static const synth_route ROUTES[] = {
    { SYNTH_FROM_ENV2, 0, SYNTH_TO_FILTER1_CUTOFF, 1, 1, 2 }, { SYNTH_FROM_LFO1, 0, SYNTH_TO_VOICE_PITCH, 2, 1, 0.3f }, { SYNTH_FROM_LFO2, 0, SYNTH_TO_OSC1_WIDTH, 2, 1, 20 },
    { SYNTH_FROM_MACRO1, 0, SYNTH_TO_VOICE_PAN, 1, 1, 60 }, { SYNTH_FROM_MACRO2, 0, SYNTH_TO_FILTER1_DRIVE, 1, 1, 12 }, { SYNTH_FROM_MACRO3, 0, SYNTH_TO_SUB_LEVEL, 1, 1, 50 },
    { SYNTH_FROM_LFO2, SYNTH_FROM_MACRO4, SYNTH_TO_VOICE_LEVEL, 2, 1, 50 } };
  for (int k = 0; k < (int)(sizeof ROUTES / sizeof *ROUTES); k++) synth_route_set(s, 4 * k, ROUTES[k]);
  synth_set(s, SYNTH_OSC1_SHAPE, SYNTH_OSC1_SHAPE_PULSE); synth_set(s, SYNTH_OSC1_WIDTH, 40);
  synth_set(s, SYNTH_OSC2_SHAPE, SYNTH_OSC2_SHAPE_TRIANGLE); synth_set(s, SYNTH_OSC2_LEVEL, -6); synth_set(s, SYNTH_OSC2_WIDTH, 30);
  synth_set(s, SYNTH_FILTER1_TYPE, SYNTH_FILTER1_TYPE_LOW_24); synth_set(s, SYNTH_FILTER1_RESONANCE, 30);
  synth_set(s, SYNTH_CHORUS_MIX, 40); synth_set(s, SYNTH_DELAY_MIX, 40); synth_set(s, SYNTH_REVERB_MIX, 40);
  synth_set(s, SYNTH_DRIVE_MIX, 40); synth_set(s, SYNTH_EQ_LOW, 3); synth_set(s, SYNTH_EQ_MID, -6); synth_set(s, SYNTH_EQ_HIGH, 3); synth_set(s, SYNTH_PHASER_MIX, 40); synth_set(s, SYNTH_COMP_MIX, 60);
  synth_tempo(s, 990);                            /* (at 960 eight bars are as long as LFO 2 takes by itself) */
  if (i >= 0) synth_set(s, ID(i), v);
  if (i >= 0 && ID(i) == SYNTH_OSC1_MORPH) synth_set(s, SYNTH_OSC1_SHAPE, SYNTH_OSC1_SHAPE_GLASS);
  if (i >= 0 && ID(i) == SYNTH_OSC2_MORPH) synth_set(s, SYNTH_OSC2_SHAPE, SYNTH_OSC2_SHAPE_VOICE);
  if (i >= 0 && (ID(i) == SYNTH_OSC1_SPREAD || ID(i) == SYNTH_OSC1_APART)) synth_set(s, SYNTH_OSC1_UNISON, 3);
  if (i >= 0 && (ID(i) == SYNTH_OSC2_SPREAD || ID(i) == SYNTH_OSC2_APART)) synth_set(s, SYNTH_OSC2_UNISON, 3);
  if (i >= 0 && ID(i) == SYNTH_DELAY_TIME) synth_set(s, SYNTH_DELAY_NOTE, SYNTH_DELAY_NOTE_FREE);     /* (which no other echo keeps to) */
  if (i >= 0 && ID(i) == SYNTH_PLAY_GLIDES) {       /* (they differ in the first note after a rest) */
    synth_set(s, SYNTH_PLAY_GLIDE, 0.2f);
    synth_midi(s, 0x91, 40, 100); synth_midi(s, 0x81, 40, 0); synth_render(s, L, R, 9600);
  }
  synth_midi(s, 0xE1, 0, 0x44); synth_midi(s, 0xE0, 0, 0x48);
  for (int k = 0; k < 4; k++) { synth_midi(s, 0x91 + k, 60 + 4 * k, 50 + 9 * k); synth_render(s, L + k * 2400, R + k * 2400, 2400); }
  for (int k = 0; k < 4; k++) synth_midi(s, 0x81 + k, 60 + 4 * k, 0);
  synth_render(s, L + 9600, R + 9600, 9600);
  synth_free(s);
  return hash(HASH0, L, R, 19200);
}
static void heard(void)
{
  int all = 1, moved = 1;
  for (int i = 0; i < SYNTH_PARAMS; i++) {
    const synth_param *p = synth_param_at(i);
    const float to[3] = { p->min, p->max, synth_param_turn(i, 0.5f) };      /* (a phase of 100 % is one of 0 %) */
    const uint64_t low = piece_with(i, to[0]);
    const int differs = piece_with(i, to[1]) != low || piece_with(i, to[2]) != low;
    if (!differs) { all = 0; printf("     %s changes nothing\n", p->key); }
    uint64_t of[32] = { 0 };
    if (p->kind == SYNTH_KIND_ENUM) for (int a = 0; a < p->choices && a < 32; a++) {
      of[a] = piece_with(i, (float)a);
      for (int b = 0; b < a; b++) if (of[a] == of[b]) { all = 0; printf("     %s: %s and %s are one\n", p->key, p->choice[b], p->choice[a]); }
    }
  }
  ok(all, "every parameter a host is shown changes the sound, and every choice of one is its own");
  /* turned while a note sounds: no step bigger than the tone's own */
  synth *s = plain();
  synth_note_on(s, 1, 45, 1);
  synth_render(s, L, R, 4800);
  const float calm = jump(L, 4800);
  for (int k = 0; k < 20; k++) {
    synth_set(s, SYNTH_MASTER_VOLUME, k & 1 ? 0 : -30); synth_set(s, SYNTH_MASTER_BALANCE, k & 2 ? 0 : 60);
    synth_render(s, L, R, 2400);
    if (jump(L, 2400) > calm + 0.25f / (0.01f * RATE)) moved = 0;
  }
  for (int k = 0; k < 20; k++) {
    synth_set(s, SYNTH_OSC1_LEVEL, k & 1 ? 0 : -60);
    synth_render(s, L, R, 2400);
    if (jump(L, 2400) > calm + 0.25f / (0.01f * RATE)) moved = 0;
  }
  ok(moved, "a level moves the sound without a click, the master's and an oscillator's");
  synth_free(s);
  s = plain();
  synth_note_on(s, 1, 69, 1);
  synth_render(s, L, R, 4800);
  synth_ramp(s, SYNTH_MASTER_VOLUME, 6, 48000);    /* (another says otherwise before it is under way) */
  synth_ramp(s, SYNTH_MASTER_VOLUME, -24, 9600);
  synth_render(s, L, R, 4800);
  const float half = synth_get(s, SYNTH_MASTER_VOLUME);
  synth_render(s, L, R, 9600);
  ok(near(half, -12, 0.2) && synth_get(s, SYNTH_MASTER_VOLUME) == -24 && near(20 * log10(loudest(L + 7200, 2400) / 0.25), -24, 0.1) && !s->ramping,
     "a host's automation goes in a line, arrives, and the screens can read it on the way");
  synth_free(s);
}

/* ---- the script that every build must play alike --------------------------------------------------------------------
   Lines: "p ID VALUE" sets a parameter; "w PLACE FROM SIDES BY SIDES TO DEPTH" a route, by its keys, "-" being none;
   "t BPM" is the host's tempo from the next render on; "m OFFSET STATUS D1 D2" (hex) and "a OFFSET ID VALUE FRAMES"
   (automation) happen in the next render; "r FRAMES" renders; "h HASH" is what everything so far must have come to. The Audio Unit plays the
   same script (apple/Synth/KitTests). */
static int golden(const char *path, int renew)
{
  FILE *f = fopen(path, "r");
  if (!f) { printf("FAIL no %s\n", path); return 1; }
  synth *s = fresh();
  char line[200];
  happening h[64];
  int n = 0, checks = 0, wrong = 0;
  uint64_t sum = HASH0;
  while (fgets(line, sizeof line, f)) {
    unsigned a, b, c, d; float v; unsigned long long want;
    char from[24], by[24], to[40];
    if (line[0] == 'p' && sscanf(line, "p %u %f", &a, &v) == 2) synth_set(s, a, v);
    else if (line[0] == 't' && sscanf(line, "t %f", &v) == 1) synth_tempo(s, v);
    else if (line[0] == 's' && sscanf(line, "s %f %u", &v, &a) == 2) synth_song(s, v, (int)a);
    else if (line[0] == 'w' && sscanf(line, "w %u %23s %u %23s %u %39s %f", &a, from, &b, by, &c, to, &v) == 7) {
      const synth_route w = { synth_source_find(from), synth_source_find(by), synth_target_find(to), (int)b, (int)c, v };
      if ((!w.from && *from != '-') || (!w.by && *by != '-') || (!w.to && *to != '-')) { wrong++; printf("     nobody's name: %s", line); }
      synth_route_set(s, (int)a, w);
    }
    else if ((line[0] == 'm' || line[0] == 'a') && n && sscanf(line + 1, "%u", &a) == 1 && (int)a < h[n - 1].at) { wrong++; printf("     out of its time (a host sorts them): %s", line); }
    else if (line[0] == 'm' && n < 64 && sscanf(line, "m %u %x %x %x", &a, &b, &c, &d) == 4) h[n++] = (happening){ .at = (int)a, .a = (int)b, .b = (int)c, .c = (int)d };
    else if (line[0] == 'a' && n < 64 && sscanf(line, "a %u %u %f %u", &a, &b, &v, &c) == 4) h[n++] = (happening){ .at = (int)a, .kind = 1, .a = (int)b, .b = (int)c, .v = v };
    else if (line[0] == 'r' && sscanf(line, "r %u", &a) == 1) {
      int at = 0;
      for (int i = 0; i <= n; i++) {
        const int to = i < n ? h[i].at : (int)a;
        if (to > at) { synth_render(s, L + at, R + at, to - at); at = to; }
        if (i < n) happen(s, &h[i]);
      }
      sum = hash(sum, L, R, (int)a);
      n = 0;
    } else if (line[0] == 'h') {
      if (renew) { printf("h %016llx\n", (unsigned long long)sum); continue; }
      checks++;
      if (sscanf(line, "h %llx", &want) != 1 || want != sum) { wrong++; printf("     checkpoint %d: %016llx, not %s", checks, (unsigned long long)sum, line + 2); }
    } else if (line[0] != '#' && line[0] != '\n') { wrong++; printf("     not a line of a script: %s", line); }
    if (renew) fputs(line, stdout);
  }
  fclose(f);
  synth_free(s);
  if (renew) return 0;
  char t[120]; snprintf(t, sizeof t, "the script plays to the last bit as it was written down (%d checkpoints)", checks);
  ok(!wrong && checks, t);
  return fails;
}

/* ---- threads ---- */
static _Atomic int stop;
static void *turns(void *p)
{
  synth *s = p;
  unsigned k = 0;
  while (!atomic_load(&stop)) { synth_set(s, SYNTH_MASTER_VOLUME, (float)(k++ % 60) - 60); synth_stats st; if (!(k % 64)) synth_stats_read(s, &st); (void)synth_get(s, SYNTH_AMP_ATTACK); synth_say(s, 3, 0x91 + k % 7, k % 128, k & 64); if (!(k % 5000)) synth_hush(s); }
  return 0;
}
/* two patches, one at the bottom of every range and one at the top: a run of them without a breath, so that the audio
   thread meets half laid ones, then a wait for the audio thread to say what it holds. (A thread that lays patches
   without ever pausing can keep the audio thread on the patch before for as long as it does so. No caller does that.) */
static _Atomic int asked, told;               /* runs laid (an odd one ends on the top) and runs answered for */
#define LAST_ROUTE (synth_route){ SYNTH_SOURCES - 1, SYNTH_SOURCES - 1, SYNTH_TARGETS - 1, 2, 2, 3 }
static void *patches(void *p)
{
  synth *s = p;
  float low[SYNTH_PARAMS], high[SYNTH_PARAMS];
  synth_route none[SYNTH_ROUTES], full[SYNTH_ROUTES];
  for (int i = 0; i < SYNTH_ROUTES; i++) { none[i] = (synth_route){ .from_sides = 1, .by_sides = 1 }; full[i] = LAST_ROUTE; }
  for (int i = 0; i < SYNTH_PARAMS; i++) { low[i] = synth_param_at(i)->min; high[i] = synth_param_at(i)->max; }
  for (int run = 1; !atomic_load(&stop); run++) {
    for (int k = 2 * (run % 12); k >= 0; k--) { const int up = (run + k) & 1; synth_set_patch(s, up ? high : low, up ? full : none); }
    atomic_store(&asked, run);
    while (atomic_load(&told) != run && !atomic_load(&stop)) sched_yield();
  }
  return 0;
}
/* a screen and Core MIDI, both at it at once: each plays its own hand, the key says how many notes it has struck */
static _Atomic int said_by[2];
static void *player(void *p)
{
  static _Atomic int who;
  synth *s = p;
  const int me = atomic_fetch_add(&who, 1);
  for (int k = 0; !atomic_load(&stop); k++) {
    while (!synth_say(s, 1 + me, 0xB1, 100, k & 127)) if (atomic_load(&stop)) return 0; else sched_yield();
    atomic_store(&said_by[me], k + 1);
    if (!(k % 50)) sched_yield();
  }
  return 0;
}
static int saying_threads(void)
{
  synth *s = fresh();
  pthread_t t[2];
  for (int i = 0; i < 2; i++) pthread_create(&t[i], 0, player, s);
  long heard[2] = { 0, 0 }, wrong = 0;
  int last[2] = { 127, 127 };
  while (heard[0] < 200000 || heard[1] < 200000) {
    /* (the audio thread's own way of taking them, one by one, to see that each comes once and in its thread's order) */
    const uint32_t w = synth_next_said(s);
    if (!w) { sched_yield(); continue; }
    const int me = (int)(w >> 24) - 1, k = (int)(w & 127);
    if (me < 0 || me > 1 || (w >> 8 & 0xFFFF) != 0xB164) { wrong++; continue; }
    wrong += k != ((last[me] + 1) & 127);
    last[me] = k;
    heard[me]++;
  }
  atomic_store(&stop, 1);
  for (int i = 0; i < 2; i++) pthread_join(t[i], 0);
  while (synth_next_said(s)) heard[0]++;
  ok(!wrong && heard[0] + heard[1] == (long)atomic_load(&said_by[0]) + atomic_load(&said_by[1]), "two threads say 400,000 messages at once: none is lost, doubled, or out of its thread's order");
  synth_free(s);
  return fails;
}

/* two plug-ins opened at once: whichever makes the waves, both have them. (The first synths of this program are these.) */
static void *opened(void *p)
{
  static float x[2][2][9600];
  static _Atomic int who;
  const int me = atomic_fetch_add(&who, 1);
  synth *s = synth_new(48000);
  if (!s) return 0;
  synth_set(s, SYNTH_OSC1_SHAPE, SYNTH_OSC1_SHAPE_VOICE);
  synth_note_on(s, 1, 57, 1);
  synth_render(s, x[me][0], x[me][1], 9600);
  synth_free(s);
  *(uint64_t *)p = hash(HASH0, x[me][0], x[me][1], 9600);
  return 0;
}
static void opening_threads(void)
{
  uint64_t said[2] = { 0, 1 };
  pthread_t t[2];
  for (int i = 0; i < 2; i++) pthread_create(&t[i], 0, opened, &said[i]);
  for (int i = 0; i < 2; i++) pthread_join(t[i], 0);
  ok(said[0] == said[1], "two threads open the first synths at once, and both have the waves");
}

static int threads(double secs)
{
  opening_threads();
  saying_threads();
  atomic_store(&stop, 0);
  synth *s = fresh();
  pthread_t a, b;
  float low[SYNTH_PARAMS];
  for (int i = 0; i < SYNTH_PARAMS; i++) low[i] = synth_param_at(i)->min;
  synth_set_all(s, low);
  synth_render(s, L, R, SYNTH_GRID);
  pthread_create(&a, 0, patches, s);
  pthread_create(&b, 0, turns, s);
  const time_t end = time(0) + (time_t)secs;
  long looks = 0, met = 0, torn = 0, late = 0;
  int since = 0;                              /* frames made since the last run was over */
  while (time(0) < end) {
    for (int k = 0; k < 200; k++) {
      if (!(k % 20)) synth_midi(s, 0x90 | (k & 15), 40 + k % 40, 100);
      if (!(k % 33)) synth_midi(s, 0xB0, 123, 0);
      const int run = atomic_load(&asked), n = 1 + k % 90;
      met += atomic_load(&s->laying) != 0;
      synth_render(s, L, R, n);
      /* (this is the audio thread: what it holds, but for the volume, which the other thread turns, is one patch) */
      int lows = 0, highs = 0;
      for (int i = 0; i < SYNTH_PARAMS; i++) if (i != I_MASTER_VOLUME) { lows += s->p[i] == synth_param_at(i)->min; highs += s->p[i] == synth_param_at(i)->max; }
      int none = 0, full = 0;
      for (int i = 0; i < SYNTH_ROUTES; i++) { none += !(uint32_t)s->wish[i]; full += (s->wish[i] & 255) == SYNTH_SOURCES - 1 && s->wish[i] >> 32; }
      looks++;
      if ((lows != SYNTH_PARAMS - 1 || none != SYNTH_ROUTES) && (highs != SYNTH_PARAMS - 1 || full != SYNTH_ROUTES)) torn++;
      /* (SYNTH_GRID frames after a run is over, its last patch is what is held) */
      if (run != atomic_load(&told) && (since += n) >= SYNTH_GRID) { since = 0; late += (run & 1 ? highs : lows) != SYNTH_PARAMS - 1; atomic_store(&told, run); }
    }
  }
  atomic_store(&stop, 1);
  pthread_join(a, 0); pthread_join(b, 0);
  char t[200]; snprintf(t, sizeof t, "patches and knobs from two threads: %ld looks (%ld while a patch was being laid), %d runs of patches, never half of one, the last one held within a grid", looks, met, atomic_load(&told));
  ok(!torn && !late && atomic_load(&told) > 10, t);
  synth_free(s);
  return fails;
}

int main(int argc, char **argv)
{
  if (argc > 2 && !strcmp(argv[1], "golden")) return golden(argv[2], argc > 3) != 0;
  if (argc > 2 && !strcmp(argv[1], "threads")) return threads(atof(argv[2])) != 0;
  brief = argc > 1 && !strcmp(argv[1], "brief");
  maths(); table(); opening(); times(); frames(); cuts(); mpe(); hands(); played(); saying(); starting(); newest(); stealing(); heard(); wild();
  if (fails) printf("%d FAILED\n", fails); else puts("synthtest: all passed");
  return fails != 0;
}
