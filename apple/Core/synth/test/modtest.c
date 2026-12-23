/* modtest.c - the modulation of ATELIER Synth, held against paper. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan
 * (ewlusky).
 *
 * THE MARKS, written down on 23 Dec 2026 before there was any modulation to measure:
 *  1. Nothing changes until it is asked for. With no route every sample is the one before, to the last bit, wherever the
 *     new knobs stand (the second envelope, the LFOs, the macros) and whatever a finger presses: a project kept before
 *     there was modulation sounds as it did.
 *  2. A route moves its target as the hand would. A macro at 100 % sounds like the knob itself moved by the route's depth:
 *     what is left when one is taken from the other is under -100 dB, for every target that has a knob. The three that
 *     have none: the pitch in semitones within 0.1 cent, the level in per cent within 0.01 dB, the pan at equal power
 *     within 0.01 dB from end to end.
 *  3. Routes add up first, and the target's limits come after: two that cancel are nothing (-100 dB), also where one alone
 *     would run into the end.
 *  4. "By" is a product. At rest it is nothing (-100 dB); fully there, the route alone.
 *  5. A source is what the book says, one-sided from 0 to 1 and two-sided from -1 to 1, within 0.002: strike, lift, press,
 *     slide, bend, key, wheel, macros. A slide at 64, where controllers rest, is exactly nothing two-sided, and its ends
 *     are -1 and 1. The dice lie evenly between the ends, another for every note.
 *  6. Envelope 2 is the curve on paper: within 1 % of full at every moment for times from 5 ms up, on whichever of the 32
 *     frames of a grid the note begins; an attack of 1 ms reaches 99 %. (Set anew afterwards. Lines of 0.7 ms cannot do it:
 *     they cut the corner where an attack of 5 ms turns, by 1.9 %, and a fall of 60 dB in 5 ms is over in two of them. So:
 *     within 2 % for falls from 100 ms up and 5 % at 20 ms; and at every moment, for all of them, within 1 % of what the
 *     curve is less than a grid, 0.7 ms, away.)
 *  7. The LFOs keep time: the rate within 0.01 % from 0.01 to 40 Hz at every host's rate. Each shape within 1 % of full of
 *     its formula, jumps apart (they take a grid, 0.7 ms). "Each note" begins at its phase; "Free" is one clock for all.
 *     It fades in along a line.
 *  8. A finger moves its own note and no other, to the last bit. Once it is lifted, what it does next is another note's.
 *     What the keyboard's own channel sends moves all.
 *  9. Nothing clicks: a press that comes in 7-bit steps, a route made, unmade or turned to another target at full depth, a
 *     depth pulled from end to end: no step bigger than the largest of the sounds on both sides of it by more than half.
 *     (Put right afterwards: "of the sounds on the way". A resonance that passes an overtone is louder there than at either
 *     end, however slowly it goes.)
 * 10. It cannot blow up: random routes, loops among them, random knobs and random notes for a minute, every sample a
 *     number, none over 16.
 * 11. Cut anywhere, the same bits; the same bits on every chip (synthtest.c's script has routes in it). A patch laid from
 *     another thread comes with its routes, never half (synthtest.c threads).
 * 12. It is cheap: sixteen notes with sixteen routes on everything there is take at most 1.4 times what they take without.
 * And, before an LFO could keep the song's time:
 * 13. In time, a turn takes as long as its note does at the tempo, whatever Rate says: within 0.01 % for each of the 17 notes, at
 *     37, 120 and 312.5 beats a minute, for a clock of its own and for the common one.
 * 14. Free and in time, it stands where the song stands: within 0.0002 of a turn at every moment of ten minutes, with a tempo that
 *     climbs from 60 to 180 and a host that cuts as it likes; and the song's sixteenth beat sounds the same however it came there
 *     (-100 dB), Steps and Drift too: what is bounced is what was heard.
 * 15. A song that starts, jumps or goes round takes it along within 60 ms, and nothing clicks: no step more than 1.5 times as big
 *     as those of the same sound with no jump in it.
 * 16. The song's place said with every buffer changes no bit, wherever the host cuts, a jump in it included. One that is no number,
 *     or before the song's beginning, does no harm. */
#include "spectrum.h"

static synth_route way(int from, int from_sides, int to, float depth) { return (synth_route){ from, SYNTH_FROM_NONE, to, from_sides, 1, depth }; }
static synth_route by(synth_route r, int from, int sides) { r.by = from; r.by_sides = sides; return r; }
static void param(synth *s, const char *key, double v)
{
  const int i = synth_param_find(key);
  if (i < 0) { printf("FAIL no %s\n", key); fails++; return; }
  synth_set(s, synth_param_at(i)->id, (float)v);
}
static double step_of(const float *x, int n) { double m = 0; for (int i = 1; i < n; i++) m = fmax(m, fabs((double)x[i] - x[i - 1])); return m; }
static uint32_t dice = 2463534242u;
static double toss(void) { dice ^= dice << 13; dice ^= dice >> 17; dice ^= dice << 5; return dice / 4294967296.0; }

/* a sound with everything in it, so that every target is heard */
static synth *rich(double rate)
{
  synth *s = bare(rate);
  param(s, "osc1.shape", SYNTH_OSC1_SHAPE_PULSE); param(s, "osc1.width", 30); param(s, "osc1.level", -12);
  param(s, "osc2.shape", SYNTH_OSC2_SHAPE_TRIANGLE); param(s, "osc2.width", 70); param(s, "osc2.level", -9);
  param(s, "sub.level", -15); param(s, "noise.level", -20);
  param(s, "filter1.type", SYNTH_FILTER1_TYPE_LOW_24); param(s, "filter1.cutoff", 500); param(s, "filter1.resonance", 20); param(s, "filter1.drive", 6); param(s, "filter1.keys", 40);
  param(s, "lfo1.rate", 2); param(s, "lfo2.rate", 3);
  synth_route_set(s, 20, way(SYNTH_FROM_LFO1, 2, SYNTH_TO_FILTER1_CUTOFF, 1)); synth_route_set(s, 21, way(SYNTH_FROM_LFO2, 2, SYNTH_TO_VOICE_PITCH, 0.3f));
  return s;
}
/* how much of a is left when b is taken away, in dB of a: a second of a chord on both */
static double left_of(synth *a, synth *b)
{
  static float l[48000], r[48000];
  synth *const both[2] = { a, b };
  double is = 0, off = 0;
  for (int w = 0; w < 2; w++) {
    synth_note_on(both[w], 1, 45, 0.9f); synth_render(both[w], L, R, 77); synth_note_on(both[w], 2, 64, 0.6f);
    synth_render(both[w], L, R, 48000);
    if (!w) { memcpy(l, L, sizeof l); memcpy(r, R, sizeof r); }
  }
  for (int i = 0; i < 48000; i++) { is += l[i] * l[i] + r[i] * r[i]; off += (l[i] - L[i]) * (l[i] - L[i]) + (r[i] - R[i]) * (r[i] - R[i]); }
  synth_free(a); synth_free(b);
  return dB(sqrt(off / is));
}

/* ---- 1: nothing changes ---- */
static void unasked(void)
{
  synth *a = bare(48000), *b = bare(48000);
  for (int i = 0; i < SYNTH_PARAMS; i++) if (synth_param_at(i)->id >= SYNTH_ENV2_ATTACK && synth_param_at(i)->id <= SYNTH_MACRO_M4) synth_set(b, synth_param_at(i)->id, synth_param_turn(i, 0.8f));
  synth_route_set(b, 3, way(SYNTH_FROM_LFO1, 1, SYNTH_TO_NONE, 5)); synth_route_set(b, 4, way(SYNTH_FROM_NONE, 1, SYNTH_TO_VOICE_PITCH, 5));     /* (half made) */
  int same = 1;
  static float l[48000];
  synth *const both[2] = { a, b };
  for (int w = 0; w < 2; w++) {
    synth *s = both[w];
    param(s, "filter1.type", 1);
    synth_note_on(s, 1, 45, 0.9f); synth_render(s, L, R, 1000);
    if (w) { synth_press(s, 1, 0.7f); synth_slide(s, 1, 0.9f); synth_control(s, 0, 1, 90); }
    synth_render(s, L + 1000, R, 20000);
    synth_note_off(s, 1, 45, w ? 0.9f : 0);
    synth_render(s, L + 21000, R, 27000);
    if (!w) memcpy(l, L, sizeof l); else same = !memcmp(l, L, sizeof l);
    synth_free(s);
  }
  ok(same, "with no route the second envelope, the LFOs, the macros and a finger's press change no bit");
}

/* ---- 2, 3, 4: a route moves a knob; routes add up; "by" ---- */
static double level(double dB_, double more) { return 20 * log10(pow(10, dB_ / 20) + more); }
static void moves(void)
{
  const struct { int to; float depth; const char *key; double knob; } M[] = {
    { SYNTH_TO_OSC1_WIDTH, 25, "osc1.width", 55 }, { SYNTH_TO_OSC2_WIDTH, -40, "osc2.width", 30 }, { SYNTH_TO_OSC1_LEVEL, 30, "osc1.level", level(-12, 0.3) },
    { SYNTH_TO_OSC2_LEVEL, -20, "osc2.level", level(-9, -0.2) }, { SYNTH_TO_SUB_LEVEL, 50, "sub.level", level(-15, 0.5) }, { SYNTH_TO_NOISE_LEVEL, 10, "noise.level", level(-20, 0.1) },
    { SYNTH_TO_OSC1_PITCH, 7, "osc1.semis", 7 }, { SYNTH_TO_OSC2_PITCH, -5, "osc2.semis", -5 }, { SYNTH_TO_FILTER1_CUTOFF, 1.5f, "filter1.cutoff", 500 * pow(2, 1.5) },
    { SYNTH_TO_FILTER1_RESONANCE, 50, "filter1.resonance", 70 }, { SYNTH_TO_FILTER1_DRIVE, 12, "filter1.drive", 18 }, { SYNTH_TO_LFO1_RATE, 1, "lfo1.rate", 4 },
    { SYNTH_TO_LFO2_RATE, -1.5f, "lfo2.rate", 3 * pow(2, -1.5) } };
  double worst = -999;
  for (int i = 0; i < COUNT(M); i++) {
    synth *a = rich(48000), *b = rich(48000);
    param(a, M[i].key, M[i].knob);
    param(b, "macro.m1", 100); synth_route_set(b, 0, way(SYNTH_FROM_MACRO1, 1, M[i].to, M[i].depth));
    const double d = left_of(a, b);
    if (d > -100) printf("     %s: %.1f dB\n", M[i].key, d);
    worst = fmax(worst, d);
  }
  /* (free, the LFOs keep one clock, and a macro moves that) */
  synth *a = rich(48000), *b = rich(48000);
  param(a, "lfo1.start", 1); param(b, "lfo1.start", 1); param(a, "lfo1.rate", 4);
  param(b, "macro.m1", 100); synth_route_set(b, 0, way(SYNTH_FROM_MACRO1, 1, SYNTH_TO_LFO1_RATE, 1));
  const double clock_ = left_of(a, b);
  if (clock_ > -100) printf("     a free LFO's rate: %.1f dB\n", clock_);
  worst = fmax(worst, clock_);
  char t[200]; snprintf(t, sizeof t, "a macro's route sounds like the knob moved by its depth, for %d targets: what is left is at %.0f dB", COUNT(M), worst);
  ok(worst < -100, t);

  double cents = 0, off = 0, sum = 0, side = 0;
  for (int st = -36; st <= 36; st += 9) {
    synth *s = bare(48000);
    param(s, "osc1.shape", 0); param(s, "macro.m1", 100); synth_route_set(s, 0, way(SYNTH_FROM_MACRO1, 1, SYNTH_TO_VOICE_PITCH, st + 0.5f));
    synth_note_on(s, 1, 69, 1); synth_render(s, L, R, 4800); synth_render(s, L, R, N); synth_free(s);
    /* (its pitch: how far the phase of one bin turns from the first half to the second) */
    const double hz = 440 * pow(2, (st + 0.5) / 12), w = 2 * PI * hz / 48000;
    double p[2];
    for (int h = 0; h < 2; h++) {
      double c = 0, d = 0;
      for (int i = 0; i < N / 2; i++) { const double win = 1 - cos(2 * PI * i / (N / 2)); const int at = i + h * (N / 2); c += L[at] * win * cos(w * at); d += L[at] * win * sin(w * at); }
      p[h] = atan2(c, d);
    }
    cents = fmax(cents, fabs(remainder(p[1] - p[0], 2 * PI) / (2 * PI) / (N / 2) * 48000 / hz * 1731.2));
  }
  for (int d = -100; d <= 100; d += 10) for (int pan = 0; pan < 2; pan++) {
    synth *s = bare(48000), *still = bare(48000);
    param(s, "macro.m1", 100); synth_route_set(s, 0, way(SYNTH_FROM_MACRO1, 1, pan ? SYNTH_TO_VOICE_PAN : SYNTH_TO_VOICE_LEVEL, (float)d));
    double got[2], ref = 0;
    synth_note_on(still, 1, 50, 1); synth_render(still, L, R, 9600); synth_free(still);
    for (int i = 0; i < 9600; i++) ref += L[i] * L[i];
    synth_note_on(s, 1, 50, 1); synth_render(s, L, R, 9600); synth_free(s);
    got[0] = got[1] = 0;
    for (int i = 0; i < 9600; i++) { got[0] += L[i] * L[i]; got[1] += R[i] * R[i]; }
    for (int c = 0; c < 2; c++) got[c] = sqrt(got[c] / ref);
    if (!pan) { if (d > -100) off = fmax(off, fmax(fabs(dB(got[0] / (1 + d / 100.0))), fabs(dB(got[1] / got[0])))); else off = fmax(off, got[0]); continue; }
    sum = fmax(sum, fabs(dB(hypot(got[0], got[1]) / sqrt(2))));
    const double angle = (1 + d / 100.0) * PI / 4;
    side = fmax(side, fmax(fabs(got[0] - sqrt(2) * cos(angle)), fabs(got[1] - sqrt(2) * sin(angle))));
  }
  snprintf(t, sizeof t, "the voice's own: pitch within %.4f cents, level within %.5f dB, pan at equal power within %.5f dB, each side within %.6f", cents, off, sum, side);
  ok(cents < 0.1 && off < 0.01 && sum < 0.01 && side < 0.001, t);

  /* two that cancel, one of them alone far over the end */
  const struct { int to; float depth; } C[] = { { SYNTH_TO_FILTER1_CUTOFF, 10 }, { SYNTH_TO_OSC1_WIDTH, 90 }, { SYNTH_TO_OSC1_LEVEL, 100 }, { SYNTH_TO_NOISE_LEVEL, -100 },
    { SYNTH_TO_FILTER1_RESONANCE, 100 }, { SYNTH_TO_FILTER1_DRIVE, -36 }, { SYNTH_TO_LFO1_RATE, 12 }, { SYNTH_TO_VOICE_LEVEL, -200 }, { SYNTH_TO_VOICE_PAN, 200 }, { SYNTH_TO_VOICE_PITCH, 96 } };
  worst = -999;
  for (int i = 0; i < COUNT(C); i++) {
    a = rich(48000); b = rich(48000);
    param(b, "macro.m1", 100); param(b, "macro.m2", 100);
    synth_route_set(b, 7, way(SYNTH_FROM_MACRO1, 1, C[i].to, C[i].depth)); synth_route_set(b, 2, way(SYNTH_FROM_MACRO2, 2, C[i].to, -C[i].depth));
    worst = fmax(worst, left_of(a, b));
  }
  snprintf(t, sizeof t, "routes add up before the target's limits: two that cancel leave %.0f dB, also where one alone runs into the end", worst);
  ok(worst < -100, t);

  double at_rest = -999, full = -999;
  for (int i = 0; i < COUNT(C); i++) for (int on = 0; on < 2; on++) {
    const synth_route one = way(SYNTH_FROM_LFO1, 2, C[i].to, C[i].depth / 8);
    a = rich(48000); b = rich(48000);
    if (on) { synth_route_set(a, 0, one); synth_press(b, 1, 1); synth_press(b, 2, 1); }
    synth_route_set(b, 0, by(one, SYNTH_FROM_PRESS, 1));
    const double d = left_of(a, b);
    if (on) full = fmax(full, d); else at_rest = fmax(at_rest, d);
  }
  snprintf(t, sizeof t, "an LFO by the press: with no press nothing (%.0f dB), fully pressed the LFO alone (%.0f dB)", at_rest, full);
  ok(at_rest < -100 && full < -100, t);

  /* a product has no order, also where nothing but "by" asks for an LFO */
  double apart = 0;
  static float l[24000];
  for (int from = 1; from < SYNTH_SOURCES; from++) for (int side = 0; side < 4; side++) for (int w = 0; w < 2; w++) {
    synth *s = bare(48000);
    param(s, "macro.m1", 30); param(s, "macro.m2", 60); param(s, "macro.m3", 90); param(s, "macro.m4", 45);
    const int f = 1 + (side & 1), b_ = 1 + (side >> 1);
    synth_route_set(s, 0, w ? by(way(SYNTH_FROM_LFO2, b_, SYNTH_TO_VOICE_LEVEL, 80), from, f) : by(way(from, f, SYNTH_TO_VOICE_LEVEL, 80), SYNTH_FROM_LFO2, b_));
    synth_control(s, 0, 1, 90);
    synth_note_on(s, 1, 50, 0.7f); synth_press(s, 1, 0.8f); synth_bend(s, 1, 0.3f);
    synth_render(s, L, R, 24000); synth_free(s);
    if (!w) memcpy(l, L, sizeof l); else for (int i = 0; i < 24000; i++) apart = fmax(apart, fabs((double)l[i] - L[i]));
  }
  snprintf(t, sizeof t, "one source by another is the other by the one: within %.7f", apart);
  ok(apart < 1e-6, t);

  /* the filter alone, that sings: from the first moment on, as with the knob */
  worst = -999;
  for (int type = SYNTH_FILTER1_TYPE_OFF + 1; type <= SYNTH_FILTER1_TYPE_NOTCH; type++) {
    a = bare(48000); b = bare(48000);
    synth *const both[2] = { a, b };
    for (int w = 0; w < 2; w++) { param(both[w], "osc1.level", -60); param(both[w], "filter1.type", type); param(both[w], "filter1.cutoff", 700); param(both[w], "filter1.keys", 100); }
    param(a, "filter1.resonance", 100);
    param(b, "filter1.resonance", 0); param(b, "macro.m1", 100); synth_route_set(b, 0, way(SYNTH_FROM_MACRO1, 1, SYNTH_TO_FILTER1_RESONANCE, 100));
    worst = fmax(worst, left_of(a, b));
  }
  snprintf(t, sizeof t, "every filter sings by a route as by its knob, from a note's first moment: what is left is at %.0f dB", worst);
  ok(worst < -100, t);
}

/* what a screen and a patch hold on to */
static void held(void)
{
  int good = 1, round = 1;
  double knob = 0;
  char said[48], small[48];
  for (int to = 1; to < SYNTH_TARGETS; to++) {
    const synth_target *g = synth_target_at(to);
    if (synth_target_find(g->key) != to) good = 0;
    if (synth_depth_turn(to, 1) != g->most || synth_depth_turn(to, -1) != -g->most || synth_depth_turn(to, 0) != 0 || synth_depth_turn(to, 7) != g->most) good = 0;
    for (int i = -1000; i <= 1000; i++) knob = fmax(knob, fabs(synth_depth_knob(to, synth_depth_turn(to, (float)i / 1000)) - i / 1000.0));
    const synth_route deep = synth_route_fit(way(1, 1, to, 2 * g->most)), low = synth_route_fit(way(1, 1, to, -INFINITY)), odd = synth_route_fit((synth_route){ 99, -1, to, 7, 0, NAN });
    if (deep.depth != g->most || low.depth != 0 || odd.from || odd.by || odd.depth != 0 || odd.from_sides != 1 || odd.by_sides != 1) good = 0;
  }
  for (int i = 1; i < SYNTH_SOURCES; i++) if (synth_source_find(synth_source_at(i)->key) != i) good = 0;
  if (synth_source_at(-1) || synth_target_at(-1) || synth_source_at(SYNTH_SOURCES) || synth_target_at(SYNTH_TARGETS) || synth_source_find("") || synth_target_find("cutoff")) good = 0;
  if (synth_route_fit(way(1, 1, 99, 1)).to) good = 0;
  synth_depth_text(SYNTH_TO_FILTER1_CUTOFF, 2.5f, said, sizeof said); synth_depth_text(SYNTH_TO_VOICE_PAN, -12.34f, small, sizeof small);
  if (strcmp(said, "+2.50 oct") || strcmp(small, "-12.3 %")) { good = 0; printf("     \"%s\", \"%s\"\n", said, small); }
  synth_depth_text(SYNTH_TO_OSC1_SPREAD, 26, said, sizeof said);
  if (strcmp(said, "+26.0 ct")) { good = 0; printf("     \"%s\"\n", said); }
  char t[160]; snprintf(t, sizeof t, "a depth's knob goes there and back within %.6f, no depth goes over its end, keys and words are right", knob);
  ok(good && knob < 1e-5, t);

  synth *s = bare(48000);
  float values[SYNTH_PARAMS];
  synth_route r[SYNTH_ROUTES];
  for (int i = 0; i < SYNTH_PARAMS; i++) values[i] = synth_param_turn(i, (float)toss());
  for (int i = 0; i < SYNTH_ROUTES; i++) {
    const int to = 1 + i % (SYNTH_TARGETS - 1);
    r[i] = (synth_route){ 1 + i % (SYNTH_SOURCES - 1), i % 3 * 5, to, 1 + (i & 1), 1 + (i >> 1 & 1), synth_depth_turn(to, (float)(toss() * 2 - 1)) };
  }
  synth_set_patch(s, values, r);
  for (int go = 0; go < 2; go++) {
    for (int i = 0; i < SYNTH_ROUTES; i++) { const synth_route got = synth_route_get(s, i); if (got.from != r[i].from || got.by != r[i].by || got.to != r[i].to || got.from_sides != r[i].from_sides || got.by_sides != r[i].by_sides || got.depth != r[i].depth) round = 0; }
    for (int i = 0; i < SYNTH_PARAMS; i++) if (synth_get(s, synth_param_at(i)->id) != values[i]) round = 0;
    synth_note_on(s, 1, 50, 1); synth_render(s, L, R, 4800);                                   /* (and playing leaves them as they are) */
  }
  if (synth_route_get(s, -1).to || synth_route_get(s, SYNTH_ROUTES).to) round = 0;
  synth_free(s);
  ok(round, "a patch that is laid with its routes reads back as it was given, each in its place");
}

/* ---- 5, 6, 7: what a source is, heard through a voice's level ----
   Two synths play the same sine; on one the source moves the level by 100 %. The one divided by the other, wherever the
   sine is high enough, less 1, is the source. */
enum { SEEN = 400000 };
static struct { double at, v; } seen[SEEN];
static int seens, clock0;
typedef struct { synth *s[2]; } pair;
#define BOTH(p) for (synth *s = (p).s[0], *end_ = 0; s; s = s == (p).s[0] ? (p).s[1] : end_)
static pair listen_to(double rate, int from, int sides)
{
  pair p = { { bare(rate), bare(rate) } };
  BOTH(p) { param(s, "osc1.shape", 0); param(s, "amp.release", 20); }
  synth_route_set(p.s[1], 5, way(from, sides, SYNTH_TO_VOICE_LEVEL, 100));
  seens = clock0 = 0;
  return p;
}
static void watch(pair p, int frames)
{
  static float ref[4096];
  for (int n; frames > 0; frames -= n) {
    n = frames < 4096 ? frames : 4096;
    synth_render(p.s[0], ref, R, n); synth_render(p.s[1], L, R, n);
    float top = 0;
    for (int i = 0; i < n; i++) top = fmaxf(top, fabsf(ref[i]));
    for (int i = 0; i < n; i++) if (fabsf(ref[i]) > 0.7f * top && fabsf(ref[i]) > 0.01f && seens < SEEN) { seen[seens].at = clock0 + i; seen[seens++].v = L[i] / ref[i] - 1; }
    clock0 += n;
  }
}
static void through(pair p) { synth_free(p.s[0]); synth_free(p.s[1]); }
static double last(void) { return seens ? seen[seens - 1].v : 1e9; }

static double reads(int from, int sides, int what, double v, int key)
{
  pair p = listen_to(48000, from, sides);
  BOTH(p) {
    if (what == SYNTH_FROM_WHEEL) synth_midi(s, 0xB0, 1, (int)v);
    if (what == SYNTH_FROM_MACRO1) param(s, "macro.m1", v);
    if (what == SYNTH_FROM_BEND) synth_bend(s, 1, (float)(v / 48));
    synth_midi(s, 0x91, key, what == SYNTH_FROM_STRIKE ? (int)v : 100);
    if (what == SYNTH_FROM_PRESS) synth_midi(s, 0xD1, (int)v, 0);
    if (what == SYNTH_FROM_SLIDE) synth_midi(s, 0xB1, 74, (int)v);
  }
  watch(p, 4800);
  if (what == SYNTH_FROM_LIFT) { if (fabs(last()) > 1e-6) printf("     a lift is %.4f before there is one\n", last()), fails++; BOTH(p) synth_midi(s, 0x81, key, (int)v); }
  watch(p, 9600);
  through(p);
  return last();
}
static double middle(double v) { return v > 64 ? (v - 64) / 63 : (v - 64) / 64; }
static void readings_(void)
{
  double worst = 0, rest = 0;
  static const int FROM[] = { SYNTH_FROM_STRIKE, SYNTH_FROM_LIFT, SYNTH_FROM_PRESS, SYNTH_FROM_SLIDE, SYNTH_FROM_WHEEL };
  static const int V[] = { 1, 17, 63, 64, 65, 100, 127 };
  for (int f = 0; f < COUNT(FROM); f++) for (int i = 0; i < COUNT(V); i++) for (int sides = 1; sides <= 2; sides++) {
    const double got = reads(FROM[f], sides, FROM[f], V[i], 81), v = V[i] / 127.0;
    const double want = sides == 1 ? v : FROM[f] == SYNTH_FROM_SLIDE || FROM[f] == SYNTH_FROM_LIFT ? middle(V[i]) : 2 * v - 1;
    if (fabs(got - want) > 0.002) printf("     %s at %d, %d-sided: %.4f, not %.4f\n", synth_source_at(FROM[f])->key, V[i], sides, got, want);
    worst = fmax(worst, fabs(got - want));
    if (sides == 2 && V[i] == 64 && FROM[f] == SYNTH_FROM_SLIDE) rest = fabs(got);
  }
  for (int sides = 1; sides <= 2; sides++) {
    for (int k = 36; k <= 120; k += 7) { const double b = (k - 60) / 60.0; worst = fmax(worst, fabs(reads(SYNTH_FROM_KEY, sides, SYNTH_FROM_KEY, 0, k) - (sides == 2 ? b : (b + 1) / 2))); }
    for (int m = 0; m <= 100; m += 25) worst = fmax(worst, fabs(reads(SYNTH_FROM_MACRO1, sides, SYNTH_FROM_MACRO1, m, 81) - (sides == 2 ? m / 50.0 - 1 : m / 100.0)));
    for (int st = -18; st <= 18; st += 3) { const double b = fmax(-1, fmin(1, st / 12.0)); worst = fmax(worst, fabs(reads(SYNTH_FROM_BEND, sides, SYNTH_FROM_BEND, st, 81) - (sides == 2 ? b : (b + 1) / 2))); }
  }
  char t[200]; snprintf(t, sizeof t, "strike, lift, press, slide, wheel, key, macro and bend are what the book says, one-sided and two-sided: within %.6f", worst);
  ok(worst < 0.002, t);
  ok(rest == 0, "a slide that rests at 64 is exactly nothing");

  /* the dice: another number for every note, evenly over the ends */
  int bin[10] = { 0 };
  double low = 1, high = -1, mean = 0;
  pair p = listen_to(48000, SYNTH_FROM_DICE, 2);
  BOTH(p) param(s, "amp.release", 0.001);
  enum { THROWS = 1000 };
  for (int i = 0; i < THROWS; i++) {
    BOTH(p) synth_note_on(s, 1, 90, 1);
    watch(p, 256);
    const double v = last();
    BOTH(p) synth_note_off(s, 1, 90, 0);
    watch(p, 256);
    low = fmin(low, v); high = fmax(high, v); mean += v / THROWS;
    bin[(int)fmin(9, fmax(0, (v + 1) * 5))]++;
  }
  through(p);
  double odd = 0;
  for (int i = 0; i < 10; i++) odd += (bin[i] - THROWS / 10.0) * (bin[i] - THROWS / 10.0) / (THROWS / 10.0);
  snprintf(t, sizeof t, "a thousand notes throw a thousand dice: from %.3f to %.3f, %.3f on average, chi-squared %.1f (under 27.9 in 999 of 1000 cases)", low, high, mean, odd);
  ok(low < -0.98 && high > 0.98 && low >= -1 && high <= 1 && fabs(mean) < 0.06 && odd < 27.9, t);
}

/* envelope 2 as paper has it, t seconds after the strike, lifted at `up` */
static double curve(double t, double attack, double decay, double sustain, double release, double up)
{
  const double at = fmin(t, up);
  double y = at <= 0 ? 0 : at < attack ? 1.3 * (1 - exp(-at / attack * log(1.3 / 0.3))) : sustain + (1 - sustain) * exp(-(at - attack) / decay * log(1000));
  return t > up ? y * exp(-(t - up) / release * log(1000)) : y;
}
static void envelope(void)
{
  static const double A[] = { 0.005, 0.03, 0.4 }, D[] = { 0.005, 0.02, 0.1, 1 };
  double worst[COUNT(D)] = { 0 }, up_most = 0, late = 0;
  for (int a = 0; a < COUNT(A); a++) for (int d = 0; d < COUNT(D); d++) for (int at = 0; at < 32; at += 1) {
    pair p = listen_to(48000, SYNTH_FROM_ENV2, 1);
    BOTH(p) { param(s, "env2.attack", A[a]); param(s, "env2.decay", D[d]); param(s, "env2.sustain", 40); param(s, "env2.release", D[d]); }
    if (at) watch(p, at);
    BOTH(p) synth_note_on(s, 1, 105, 1);
    seens = 0; clock0 = 0;
    const int held = (int)(48000 * (A[a] + 0.7 * D[d])) + 200;
    watch(p, held);
    BOTH(p) synth_note_off(s, 1, 105, 0);
    watch(p, (int)(48000 * D[d]));
    for (int i = 0; i < seens; i++) {
      /* (what is heard is 3.3 frames old, and a release is taken up at the next grid) */
      const double t = (seen[i].at - 3.3 + 1) / 48000, up = (held + (32 - (at + held) % 32) % 32) / 48000.0;
      const double off = fabs(seen[i].v - curve(t, A[a], D[d], 0.4, D[d], up));
      if (off > worst[d]) worst[d] = off;
      double low = 1, high = 0;                   /* (what the curve is within a grid of that moment) */
      for (int k = -8; k <= 8; k++) { const double y = curve(t + k / 8.0 * 32 / 48000, A[a], D[d], 0.4, D[d], up); low = fmin(low, y); high = fmax(high, y); }
      late = fmax(late, fmax(low - seen[i].v, seen[i].v - high));
    }
    through(p);
  }
  for (int at = 0; at < 32; at++) {
    pair p = listen_to(48000, SYNTH_FROM_ENV2, 1);
    BOTH(p) param(s, "env2.attack", 0.001);
    if (at) watch(p, at);
    BOTH(p) synth_note_on(s, 1, 105, 1);
    seens = 0;
    watch(p, 400);
    double top = 0;
    for (int i = 0; i < seens; i++) top = fmax(top, seen[i].v);
    up_most = fmax(up_most, 1 - top);
    through(p);
  }
  char t[320]; snprintf(t, sizeof t, "envelope 2 is the curve on paper, wherever in a grid it begins: within %.2f %% for a decay and release of 1 s, %.2f %% for 100 ms, %.1f %% for 20 ms, %.0f %% for 5 ms; always within %.2f %% of what it is less than a grid away; an attack of 1 ms reaches %.1f %%",
    worst[3] * 100, worst[2] * 100, worst[1] * 100, worst[0] * 100, late * 100, 100 - up_most * 100);
  ok(worst[3] < 0.02 && worst[2] < 0.02 && worst[1] < 0.05 && late < 0.01 && up_most < 0.01, t);
}

/* A note that begins within a grid: its lines begin where it does, at the same height as those of one on the grid's edge. */
static void edges(void)
{
  double first[3] = { 0 }, off = 0;
  for (int a = 0; a < SYNTH_GRID - 1; a++) {                   /* (from the last frame on the next grid would be there already) */
    synth *s = bare(48000);
    param(s, "osc1.shape", 0); param(s, "filter1.type", 1); param(s, "filter1.cutoff", 2000); param(s, "filter1.keys", 100); param(s, "env2.attack", 0.001);
    synth_route_set(s, 0, way(SYNTH_FROM_ENV2, 1, SYNTH_TO_VOICE_PITCH, 36)); synth_route_set(s, 1, way(SYNTH_FROM_ENV2, 1, SYNTH_TO_VOICE_LEVEL, -50));
    synth_render(s, L, R, SYNTH_GRID * 9 + a);
    synth_note_on(s, 1, 90, 1); synth_render(s, L, R, 1);
    const voice *v = &s->v[0];
    const double over = a * s->over, now[3] = { v->o[0][0].sine + v->o[0][0].dsine * over, v->g + v->dg * over, v->side[0].now + v->side[0].d * a };
    for (int i = 0; i < 3; i++) { if (!a) first[i] = now[i]; off = fmax(off, fabs(now[i] - first[i])); }
    if (!a && (v->o[0][0].dsine == 0 || v->dg == 0 || v->side[0].d == 0)) off = 1;                                       /* (they do move) */
    synth_free(s);
  }
  char t[160]; snprintf(t, sizeof t, "a note that begins within a grid has its lines begin where it does: within %.10f", off);
  ok(off < 1e-7, t);
}

static double paper(int shape, double turns)
{
  const double t = turns - floor(turns);
  switch (shape) {
  case SYNTH_LFO1_SHAPE_TRIANGLE: return 2 / PI * asin(sin(2 * PI * t));
  case SYNTH_LFO1_SHAPE_SAW: return 2 * t - 1;
  case SYNTH_LFO1_SHAPE_SQUARE: return t < 0.5 ? 1 : -1;
  default: return sin(2 * PI * t);
  }
}
static void lfos(void)
{
  double slow = 0;
  static const double RATE[] = { 8000, 44100, 48000, 88200, 96000, 192000 };
  for (int r = 0; r < COUNT(RATE); r++) for (double hz = 0.01; hz <= 40; hz *= 1.7) {
    synth *s = bare(RATE[r]);
    param(s, "lfo1.rate", hz); param(s, "lfo2.rate", 40);
    for (int i = 0; i < 20; i++) synth_render(s, L, R, 3200);
    const double got = (double)s->clocks[0] / LFO_TURN / (64000 / RATE[r]);
    slow = fmax(slow, fabs(got / (float)hz - 1)); slow = fmax(slow, fabs((double)s->clocks[1] / LFO_TURN / (64000 / RATE[r]) / 40 - 1));
    synth_free(s);
  }
  char t[240]; snprintf(t, sizeof t, "the LFOs keep time from 0.01 to 40 Hz at every host's rate: within %.6f %%", slow * 100);
  ok(slow < 1e-4, t);

  double worst = 0, quick = 0, faded = 0;
  for (int shape = 0; shape < 4; shape++) for (int free = 0; free < 2; free++) for (int sides = 1; sides <= 2; sides++) for (int which = 0; which < 2; which++) {
    const double hz = shape || free ? 5 : 40, phase = 30, start = 1000 + 7;
    pair p = listen_to(48000, which ? SYNTH_FROM_LFO2 : SYNTH_FROM_LFO1, sides);
    BOTH(p) { param(s, which ? "lfo2.shape" : "lfo1.shape", shape); param(s, which ? "lfo2.rate" : "lfo1.rate", hz); param(s, which ? "lfo2.phase" : "lfo1.phase", phase); param(s, which ? "lfo2.start" : "lfo1.start", free); }
    watch(p, (int)start);
    BOTH(p) synth_note_on(s, 1, 100, 1);
    watch(p, 48000);
    for (int i = 0; i < seens; i++) {
      const double at = ((seen[i].at - 2.3 - (free ? 0 : start)) / 48000) * hz + phase / 100, near = 48 * hz / 48000;
      if (shape >= SYNTH_LFO1_SHAPE_SAW && (fabs(paper(shape, at + near) - paper(shape, at - near)) > 0.5)) continue;           /* (a jump) */
      const double want = paper(shape, at), off = fabs(seen[i].v - (sides == 2 ? want : (want + 1) / 2)) * (sides == 2 ? 0.5 : 1);
      if (hz > 10) quick = fmax(quick, off); else worst = fmax(worst, off);
    }
    through(p);
  }
  snprintf(t, sizeof t, "sine, triangle, saw and square are their formulas, from the phase on or on the common clock: within %.2f %% at 5 Hz, a sine at 40 Hz within %.2f %%", worst * 100, quick * 100);
  ok(worst < 0.01 && quick < 0.01, t);

  /* steps and drift: all over the range, a step a turn, the drift as smooth as it should be */
  double low = 1, high = -1, jump = 0;
  int kept = 1;
  for (int shape = SYNTH_LFO1_SHAPE_STEPS; shape <= SYNTH_LFO1_SHAPE_DRIFT; shape++) {
    pair p = listen_to(48000, SYNTH_FROM_LFO1, 2);
    BOTH(p) { param(s, "lfo1.shape", shape); param(s, "lfo1.rate", 40); synth_note_on(s, 1, 100, 1); }
    watch(p, 48000 * 4);
    double held = 0;
    for (int i = 1; i < seens; i++) {
      const double turn = (seen[i].at - 2.3) / 1200, in = turn - floor(turn);
      if (shape == SYNTH_LFO1_SHAPE_DRIFT || (in > 0.05 && in < 0.95)) { low = fmin(low, seen[i].v); high = fmax(high, seen[i].v); }
      if (shape == SYNTH_LFO1_SHAPE_DRIFT) jump = fmax(jump, fabs(seen[i].v - seen[i - 1].v) / (seen[i].at - seen[i - 1].at));
      else if (in < 0.05) held = 1e9; else if (held > 1e8) held = seen[i].v; else if (fabs(seen[i].v - held) > 1e-4 && in < 0.95) kept = 0;
    }
    through(p);
  }
  snprintf(t, sizeof t, "steps hold for a turn, steps and drift reach from %.2f to %.2f, and the drift goes no faster than %.2f of the way in a turn's tenth", low, high, jump * 120 / 2);
  ok(kept && low < -0.95 && high > 0.95 && low >= -1.0001 && high <= 1.0001 && jump * 120 / 2 < 0.16, t);

  /* each note has steps of its own, free ones share theirs; and it fades in along a line */
  double seen_[2][2];
  for (int free = 0; free < 2; free++) for (int second = 0; second < 2; second++) {
    pair p = listen_to(48000, SYNTH_FROM_LFO1, 2);
    BOTH(p) { param(s, "lfo1.shape", SYNTH_LFO1_SHAPE_STEPS); param(s, "lfo1.rate", 0.5); param(s, "lfo1.start", free); if (second) { synth_note_on(s, 2, 30, 0.01f); synth_note_off(s, 2, 30, 0); param(s, "amp.release", 0.001); } }
    watch(p, 4800);
    BOTH(p) synth_note_on(s, 1, 100, 1);
    watch(p, 4800);
    seen_[free][second] = last();
    through(p);
  }
  pair p = listen_to(48000, SYNTH_FROM_LFO2, 1);
  BOTH(p) { param(s, "lfo2.shape", SYNTH_LFO2_SHAPE_SQUARE); param(s, "lfo2.rate", 0.1); param(s, "lfo2.fade", 0.5); synth_note_on(s, 1, 100, 1); }
  watch(p, 48000);
  for (int i = 0; i < seens; i++) faded = fmax(faded, fabs(seen[i].v - fmin(1, (seen[i].at - 2.3) / 24000)));
  through(p);
  snprintf(t, sizeof t, "each note has steps of its own, free ones are the same for all; an LFO fades in along a line, within %.2f %%", faded * 100);
  ok(fabs(seen_[0][0] - seen_[0][1]) > 1e-3 && fabs(seen_[1][0] - seen_[1][1]) < 1e-6 && faded < 0.01, t);
}

/* Free and Each note are one and the same for a note that begins with the synth: the common clock then stands where the
   note's own does. So a clock that is the voices' own, because a finger moves its rate or an LFO that a finger moves does,
   is held against the common one. */
static void clocks(void)
{
  static float l[96000];
  static const struct { int a, b; float first, second; const char *what; } CHAIN[] = {
    { 0, 0, 0, 0, "alone" }, { SYNTH_FROM_MACRO1, 0, 2, 0, "moved by a macro" }, { SYNTH_FROM_PRESS, 0, 2, 0, "moved by a press" },
    { SYNTH_FROM_MACRO1, SYNTH_FROM_LFO1, 2, 1.5f, "moved by the other, which a macro moves" }, { SYNTH_FROM_PRESS, SYNTH_FROM_LFO1, 2, 1.5f, "moved by the other, which a press moves" } };
  int same = 1;
  for (int i = 0; i < COUNT(CHAIN); i++) for (int turned = 0; turned < 2; turned++) for (int w = 0; w < 2; w++) {
    synth *s = bare(48000);                         /* (turned: LFO 2 stands first in the chain) */
    param(s, "macro.m1", 70); param(s, "lfo1.rate", 3); param(s, "lfo2.rate", 2); param(s, "lfo1.start", w); param(s, "lfo2.start", w);
    synth_route_set(s, 0, way(SYNTH_FROM_LFO1, 2, SYNTH_TO_VOICE_PITCH, 5)); synth_route_set(s, 1, way(SYNTH_FROM_LFO2, 2, SYNTH_TO_VOICE_LEVEL, 50));
    synth_route_set(s, 2, way(CHAIN[i].a, 1, turned ? SYNTH_TO_LFO2_RATE : SYNTH_TO_LFO1_RATE, CHAIN[i].first));
    if (CHAIN[i].b) synth_route_set(s, 3, way(turned ? SYNTH_FROM_LFO2 : SYNTH_FROM_LFO1, 2, turned ? SYNTH_TO_LFO1_RATE : SYNTH_TO_LFO2_RATE, CHAIN[i].second));
    synth_press(s, 1, 0.6f); synth_note_on(s, 1, 50, 1); synth_render(s, L, R, 96000); synth_free(s);
    if (!w) { memcpy(l, L, sizeof l); continue; }
    double off = 0;
    for (int k = 0; k < 96000; k++) off = fmax(off, fabs((double)l[k] - L[k]));
    if (off > 1e-5) { same = 0; printf("     an LFO %s: Free and Each note are %.6f apart\n", CHAIN[i].what, off); }
  }
  ok(same, "a free LFO goes as one of the note's own does, also where a finger or the other LFO moves its rate");

  /* the finger's hold on it ends: it goes on from where it is */
  double jump = 0;
  for (int later = 0; later < 2; later++) {
    pair p = listen_to(48000, SYNTH_FROM_LFO1, 2);
    BOTH(p) {
      param(s, "lfo1.shape", SYNTH_LFO1_SHAPE_TRIANGLE); param(s, "lfo1.rate", 0.5); param(s, "lfo1.start", SYNTH_LFO1_START_FREE);
      synth_route_set(s, 0, way(SYNTH_FROM_PRESS, 1, SYNTH_TO_LFO1_RATE, 1.7f));
      synth_press(s, 1, 1); synth_note_on(s, 1, 100, 1);
    }
    watch(p, 48000);
    if (!later) BOTH(p) synth_route_set(s, 0, way(0, 1, 0, 0)); else BOTH(p) param(s, "lfo1.rate", 0.4);
    watch(p, 48000);
    for (int i = 1; i < seens; i++) jump = fmax(jump, fabs(seen[i].v - seen[i - 1].v) - 4 * 0.5 * pow(2, 1.7) * (seen[i].at - seen[i - 1].at) / 48000);
    through(p);
  }
  char t[160]; snprintf(t, sizeof t, "a finger's hold on a free LFO's rate ends, and it goes on from where it is: %.5f more than its slope", jump);
  ok(jump < 0.002, t);

  /* after a host's reset all is as on the first day */
  synth *old = rich(48000), *young = rich(48000);
  synth *const both[2] = { old, young };
  for (int w = 0; w < 2; w++) {
    param(both[w], "lfo1.start", 1); param(both[w], "lfo2.start", 1); param(both[w], "lfo2.shape", SYNTH_LFO2_SHAPE_DRIFT);
    synth_route_set(both[w], 0, way(SYNTH_FROM_WHEEL, 1, SYNTH_TO_VOICE_PITCH, 7)); synth_route_set(both[w], 1, way(SYNTH_FROM_DICE, 2, SYNTH_TO_VOICE_PAN, 90));
    synth_route_set(both[w], 2, way(SYNTH_FROM_PRESS, 1, SYNTH_TO_LFO2_RATE, 2)); synth_route_set(both[w], 3, way(SYNTH_FROM_WHEEL, 1, SYNTH_TO_LFO1_RATE, 3));
    synth_render(both[w], L, R, 640);
  }
  synth_control(old, 0, 1, 100); synth_press(old, 1, 0.5f); synth_note_on(old, 1, 50, 1); synth_note_on(old, 2, 57, 1); synth_render(old, L, R, 12345);
  synth_hush(old); synth_hush(young);
  for (int w = 0; w < 2; w++) {
    synth_render(both[w], L, R, 100); synth_note_on(both[w], 1, 50, 1); synth_render(both[w], L, R, 48000);
    if (!w) memcpy(l, L, 48000 * sizeof *l);
    synth_free(both[w]);
  }
  ok(!memcmp(l, L, 48000 * sizeof *l), "after a host's reset the clocks, the wheel and the dice begin anew, to the last bit");
}

/* ---- 8: whose finger ---- */
static void fingers(void)
{
  int own = 1, lifted = 1, all = 1, larger = 1;
  static const int TO[] = { SYNTH_TO_VOICE_PITCH, SYNTH_TO_FILTER1_CUTOFF, SYNTH_TO_FILTER1_RESONANCE, SYNTH_TO_OSC1_LEVEL, SYNTH_TO_LFO1_RATE };
  synth *s[4];
  for (int i = 0; i < 4; i++) {                     /* 0: as they are; 1: finger 1 moves; 2: finger 1 moves once it is lifted; 3: the keyboard does */
    s[i] = rich(48000);
    param(s[i], "amp.release", 5);
    for (int k = 0; k < COUNT(TO); k++) {
      const float most = synth_target_at(TO[k])->most;
      synth_route_set(s[i], k, way(SYNTH_FROM_PRESS, 1, TO[k], most / 9)); synth_route_set(s[i], 8 + k, way(SYNTH_FROM_SLIDE, 2, TO[k], -most / 11));
      synth_route_set(s[i], 14 + k, way(SYNTH_FROM_BEND, 2, TO[k], most / 13));
    }
    synth_press(s[i], 1, 0.3f); synth_press(s[i], 2, 0.4f);
    synth_note_on(s[i], 1, 50, 1); synth_note_on(s[i], 2, 57, 1);
    synth_render(s[i], L, R, 5000);
    if (i == 1) { synth_press(s[i], 1, 0.9f); synth_slide(s[i], 1, 1); synth_bend(s[i], 1, 0.1f); }
    synth_render(s[i], L, R, 5000);
    if (i == 1) { synth_press(s[i], 1, 0.3f); synth_slide(s[i], 1, 64 / 127.0f); synth_bend(s[i], 1, 0); }
    if (i == 3) { synth_press(s[i], 0, 0.35f); }
    synth_render(s[i], L, R, 5000);
    synth_note_off(s[i], 1, 50, 0.2f);
    if (i == 2) { synth_press(s[i], 1, 0.9f); synth_slide(s[i], 1, 1); synth_bend(s[i], 1, 0.1f); }
    synth_render(s[i], L, R, 5000);
  }
  if (memcmp(&s[0]->v[1], &s[1]->v[1], sizeof(voice))) own = 0;
  if (!memcmp(&s[0]->v[0], &s[1]->v[0], sizeof(voice))) own = 0;                          /* (its own did move) */
  if (memcmp(&s[0]->v[0], &s[2]->v[0], sizeof(voice)) || memcmp(&s[0]->v[1], &s[2]->v[1], sizeof(voice))) lifted = 0;
  /* the keyboard presses with 0.35: more than finger 1's 0.3, less than finger 2's 0.4 */
  if (memcmp(&s[0]->v[1], &s[3]->v[1], sizeof(voice))) larger = 0;
  if (fabs(s[3]->v[0].touch[T_PRESS] - 0.35) > 1e-6) all = 0;
  for (int i = 0; i < 4; i++) synth_free(s[i]);
  ok(own, "a finger's press, slide and bend move its own note and no other, to the last bit");
  ok(lifted, "what a finger does once it is lifted moves no note");
  ok(all && larger, "the keyboard's own press moves every note that is pressed less");
}

/* ---- 9: no clicks ---- */
static synth *quiet_one(int to)
{
  synth *s = bare(48000);
  const int second = to == SYNTH_TO_OSC2_LEVEL || to == SYNTH_TO_OSC2_PITCH || to == SYNTH_TO_OSC2_WIDTH;
  param(s, "osc1.shape", to == SYNTH_TO_OSC1_WIDTH ? 1 : 0); param(s, "osc2.shape", to == SYNTH_TO_OSC2_WIDTH ? 1 : 0);
  if (second) { param(s, "osc1.level", -60); param(s, "osc2.level", -6); } else param(s, "osc1.level", -6);
  if (to >= SYNTH_TO_FILTER1_CUTOFF) { param(s, "filter1.type", SYNTH_FILTER1_TYPE_LOW_24); param(s, "filter1.cutoff", 800); param(s, "filter1.resonance", 30); param(s, "filter1.drive", 12); }
  return s;
}
/* the biggest step of the sounds that lie on the way from no route to one so deep, gone through in two seconds */
static double calm(int to, float depth)
{
  synth *s = quiet_one(to);
  synth_route_set(s, 0, way(SYNTH_FROM_MACRO1, 1, to, depth));
  synth_note_on(s, 1, 45, 1);
  synth_render(s, L, R, 24000);
  synth_ramp(s, SYNTH_MACRO_M1, 100, 96000);
  synth_render(s, L, R, 100000);
  synth_free(s);
  return step_of(L, 100000);
}
static void clicks(void)
{
  double worst = 0;
  char what[80] = "";
  for (int to = 1; to < SYNTH_TARGETS; to++) {
    if (to == SYNTH_TO_NOISE_LEVEL || to == SYNTH_TO_LFO1_RATE || to == SYNTH_TO_LFO2_RATE) continue;     /* (noise is all steps) */
    const synth_target *g = synth_target_at(to);
    double still = 1;
    for (int up = -1; up <= 1; up += 2) for (int kind = 0; kind < 6; kind++) {
      synth *s = quiet_one(to);
      param(s, "macro.m1", 100);
      const float depth = (float)up * (to == SYNTH_TO_FILTER1_CUTOFF ? 3 : to == SYNTH_TO_FILTER1_RESONANCE ? 50 : !strcmp(g->unit, "st") ? 24 : g->most);
      const synth_route r = way(SYNTH_FROM_MACRO1, 1, to, depth), press = way(SYNTH_FROM_PRESS, 1, to, depth), other = way(SYNTH_FROM_MACRO1, 1, to, -depth / 2);
      if (kind == 0) synth_route_set(s, 0, press);
      if (kind == 2 || kind == 3 || kind == 4) synth_route_set(s, 0, r);
      if (kind == 5) { synth_route_set(s, 0, r); param(s, "macro.m1", 0); }
      synth_note_on(s, 1, 45, 1);
      synth_render(s, L, R, 24000); synth_render(s, L, R, 4096);
      switch (kind) {
      case 0: for (int i = 0; i < 24; i++) { synth_midi(s, 0xD1, (i + 1) * 127 / 24, 0); synth_render(s, L + 480 * i, R, 480); } break;    /* a press in 24 steps, a quarter of a second */
      case 1: synth_route_set(s, 0, r); synth_render(s, L, R, 11520); break;                                       /* made */
      case 2: synth_route_set(s, 0, way(0, 1, 0, 0)); synth_render(s, L, R, 11520); break;                          /* unmade */
      case 3: synth_route_set(s, 0, other); synth_route_set(s, 1, way(SYNTH_FROM_STRIKE, 2, to, depth / 3)); synth_render(s, L, R, 11520); break;
      case 4: synth_route_set(s, 0, way(SYNTH_FROM_STRIKE, 2, to, -depth / 2)); synth_render(s, L, R, 11520); break;    /* another source */
      default: param(s, "macro.m1", 100); synth_render(s, L, R, 11520); break;                                     /* a macro pulled at once */
      }
      const double on_the_way = step_of(L, 11520);
      if (!kind) still = fmax(calm(to, depth), calm(to, -depth / 2));
      const double w = on_the_way / still;
      if (w > 1.5) printf("     %s, way %d, %s: a step %.2f times as big\n", g->key, kind, up > 0 ? "up" : "down", w);
      if (w > worst) { worst = w; snprintf(what, sizeof what, "%s, way %d", g->key, kind); }
      synth_free(s);
    }
  }
  char t[240]; snprintf(t, sizeof t, "a press in steps, routes made, unmade and turned, a macro pulled: no step more than %.2f times as big as those of the sounds on the way (%s)", worst, what);
  ok(worst < 1.5, t);

  /* A note whose voice is taken for the next one fades in 3 ms, whatever moves it just then: a macro on its way through a
     route, or a route made in the same moment. (The next one begins so slowly that it is not heard.) */
  worst = 0;
  for (int to = 1; to < SYNTH_TARGETS; to++) {
    if (to == SYNTH_TO_NOISE_LEVEL || to == SYNTH_TO_LFO1_RATE || to == SYNTH_TO_LFO2_RATE) continue;
    const synth_target *g = synth_target_at(to);
    const float depth = to == SYNTH_TO_FILTER1_CUTOFF ? 3 : to == SYNTH_TO_FILTER1_RESONANCE ? 50 : !strcmp(g->unit, "st") ? 24 : g->most;
    for (int kind = 0; kind < 2; kind++) for (int up = -1; up <= 1; up += 2) for (int at = 0; at < 32; at += 7) {
      double step[2];
      for (int w = 0; w < 2; w++) {                 /* (with no route at all, and with one) */
        synth *s = quiet_one(to);
        const synth_route r = way(SYNTH_FROM_MACRO1, 1, to, depth * (float)up);
        param(s, "play.voices", 1);
        if (w && !kind) synth_route_set(s, 0, r); else param(s, "macro.m1", 100);
        synth_note_on(s, 1, 45, 1);
        synth_render(s, L, R, 24000 + at);
        param(s, "amp.attack", 10);
        if (w && kind) synth_route_set(s, 0, r); else param(s, "macro.m1", 100);
        synth_render(s, L, R, kind ? 0 : 64);
        synth_note_on(s, 2, 45, 1);
        synth_render(s, L + (kind ? 0 : 64), R, 480);
        step[w] = step_of(L, 480);
        synth_free(s);
      }
      const double w = step[1] / fmax(step[0], calm(to, depth * (float)up));
      if (w > 1.5) printf("     %s taken away, way %d, %s: a step %.2f times as big\n", g->key, kind, up > 0 ? "up" : "down", w);
      worst = fmax(worst, w);
    }
  }
  snprintf(t, sizeof t, "a note taken for the next while a route moves it, or in the moment one is made: no step more than %.2f times as big", worst);
  ok(worst < 1.5, t);
}

/* ---- 10: random ---- */
static synth_route any_route(void)
{
  const int to = (int)(toss() * SYNTH_TARGETS);
  synth_route r = { (int)(toss() * SYNTH_SOURCES), toss() < 0.4 ? (int)(toss() * SYNTH_SOURCES) : 0, to, 1 + (toss() < 0.5), 1 + (toss() < 0.5), 0 };
  r.depth = synth_depth_turn(to, (float)(toss() * 2 - 1));
  return r;
}
static void wild(void)
{
  synth *s = bare(48000);
  double top = 0;
  int sane = 1;
  for (int i = 0; i < 24000; i++) {
    if (i == 20000) synth_set_rate(s, SYNTH_RATE_MIN);
    const int at = (int)(toss() * SYNTH_PARAMS);
    if (synth_param_at(at)->id != SYNTH_MASTER_VOLUME) synth_set(s, synth_param_at(at)->id, synth_param_turn(at, (float)toss()));
    if (toss() < 0.4) synth_route_set(s, (int)(toss() * SYNTH_ROUTES), any_route());
    if (toss() < 0.3) synth_note_on(s, (int)(toss() * 16), (int)(toss() * 128), (float)toss());
    if (toss() < 0.2) synth_note_off(s, (int)(toss() * 16), (int)(toss() * 128), (float)toss());
    if (toss() < 0.3) synth_bend(s, (int)(toss() * 16), (float)(toss() * 2 - 1));
    if (toss() < 0.3) synth_press(s, (int)(toss() * 16), (float)toss());
    if (toss() < 0.3) synth_slide(s, (int)(toss() * 16), (float)toss());
    const int n = (int)(toss() * 288);
    synth_render(s, L, R, n);
    for (int j = 0; j < n; j++) { if (!sm_sane(L[j]) || !sm_sane(R[j])) sane = 0; top = fmax(top, fmax(fabs((double)L[j]), fabs((double)R[j]))); }
  }
  synth_free(s);
  char t[160]; snprintf(t, sizeof t, "a minute of random routes, knobs and notes: every sample a number, the loudest %.2f", top);
  ok(sane && top < 16, t);
}

/* ---- 12: what it takes ---- */
static double takes(int routes)
{
  synth *s = bare(48000);
  param(s, "osc2.level", 0); param(s, "sub.level", 0); param(s, "noise.level", -20);
  param(s, "filter1.type", SYNTH_FILTER1_TYPE_LOW_24); param(s, "filter1.resonance", 60); param(s, "filter1.drive", 12); param(s, "filter1.keys", 50);
  for (int i = 0; i < routes; i++) {
    const int to = 1 + i % (SYNTH_TARGETS - 1);
    synth_route r = way(1 + i % (SYNTH_SOURCES - 1), 1 + i % 2, to, synth_target_at(to)->most / 9);
    if (i % 3 == 0) r = by(r, SYNTH_FROM_LFO1 + i % 2, 1);
    synth_route_set(s, i, r);
  }
  for (int i = 0; i < 16; i++) synth_note_on(s, i, 40 + 3 * i, 1);
  double best = 1e9;
  for (int i = 0; i < 9; i++) {
    const clock_t from = clock();
    for (int k = 0; k < 40; k++) synth_render(s, L, R, 256);
    best = fmin(best, (double)(clock() - from) / CLOCKS_PER_SEC);
  }
  synth_free(s);
  return best / (40 * 256 / 48000.0);
}
static void cost(void)
{
  double none = 1e9, some = 1e9, all = 1e9;
  for (int go = 0; go < 5; go++) { none = fmin(none, takes(0)); some = fmin(some, takes(16)); all = fmin(all, takes(32)); if (some < 1.3 * none) break; }
  char t[200]; snprintf(t, sizeof t, "sixteen notes take %.1f %% of this processor, with sixteen routes %.1f %%, with thirty-two %.1f %%", none * 100, some * 100, all * 100);
  ok(some < 1.4 * none, t);
}

/* A host with a song: it says its tempo and where the song stands before every buffer. */
typedef struct { double beats, bpm; int runs; } song;
static void plays(synth *s, song *g, float *l, float *r, int n)
{
  synth_tempo(s, g->bpm); synth_song(s, g->beats, g->runs);
  synth_render(s, l, r, n);
  if (g->runs) g->beats += n * g->bpm / (60 * 48000.0);
}
static double turns_off(double a) { return fabs(a - floor(a + 0.5)); }
static const double BEATS[] = { 0, 32, 16, 8, 4, 3, 2, 4 / 3.0, 1.5, 1, 2 / 3.0, 0.75, 0.5, 1 / 3.0, 0.375, 0.25, 1 / 6.0, 0.125 };
static void in_time(int slow)
{
  double worst = 0;
  static const double BPM[] = { 37, 120, 312.5 };
  for (int n = 1; n < COUNT(BEATS); n++) for (int b = 0; b < 3; b++) for (int free = 0; free < 2; free++) {
    synth *s = bare(48000);
    param(s, "lfo1.note", n); param(s, "lfo1.rate", 33); param(s, "lfo1.start", free);
    synth_route_set(s, 0, way(SYNTH_FROM_LFO1, 2, SYNTH_TO_VOICE_LEVEL, 50));
    synth_tempo(s, BPM[b]); synth_note_on(s, 1, 60, 1);
    for (int i = 0; i < 20; i++) synth_render(s, L, R, 3200);
    const double turns = (double)(free ? s->clocks[0] : s->v[0].lfo[0]) / LFO_TURN, want = 64000 / 48000.0 * BPM[b] / 60 / BEATS[n];
    worst = fmax(worst, fabs(turns / want - 1));
    synth_free(s);
  }
  char t[300]; snprintf(t, sizeof t, "an LFO in time takes as long for a turn as its note does, at any tempo: within %.6f %%", worst * 100);
  ok(COUNT(BEATS) == synth_param_at(synth_param_find("lfo1.note"))->choices && worst < 1e-4, t);

  /* ten minutes with a tempo that climbs, as a host reckons it: within a buffer too */
  double off = 0;
  const double end = slow ? 200 : 600;
  synth *s = bare(48000);
  param(s, "lfo1.note", 9); param(s, "lfo1.start", 1); param(s, "lfo2.note", 15); param(s, "lfo2.start", 1);
  synth_route_set(s, 0, way(SYNTH_FROM_LFO1, 2, SYNTH_TO_VOICE_PITCH, 1)); synth_route_set(s, 1, way(SYNTH_FROM_LFO2, 2, SYNTH_TO_VOICE_LEVEL, 50));
  synth_note_on(s, 1, 50, 1);
  synth_render(s, L, R, 1000);
  for (double at = 0; at < end;) {
    const int n = 1 + (int)(toss() * 2000);
    /* (beats at a time: 60 a minute, and 120 more by the end) */
    const double bpm = 60 + 120 * at / end, beats = (60 * at + 60 * at * at / end) / 60;
    synth_tempo(s, bpm); synth_song(s, beats, 1);
    for (int k = 0; k < 2 && at > 0.2; k++) off = fmax(off, turns_off(((double)s->clocks[k] + (double)s->pace[k] * s->at) / LFO_TURN - beats / BEATS[k ? 15 : 9]));
    synth_render(s, L, R, n);
    at += n / 48000.0;
  }
  synth_free(s);
  snprintf(t, sizeof t, "it stands where the song stands, for %.0f minutes of a tempo that climbs: within %.6f of a turn", end / 60, off);
  ok(off < 2e-4, t);

  /* the same place in the song, from its beginning on or after a jump: the same sound */
  static float l[96000];
  double is = 0, apart = 0;
  for (int shape = 0; shape < 6; shape++) for (int w = 0; w < 2; w++) {
    s = bare(48000);
    param(s, "osc1.shape", 0); param(s, "lfo1.shape", shape); param(s, "lfo1.note", 13); param(s, "lfo1.start", 1);
    synth_route_set(s, 0, way(SYNTH_FROM_LFO1, 2, SYNTH_TO_VOICE_LEVEL, 50));
    song g = { w ? 14 : 0, 100, 1 };
    if (w) plays(s, &(song){ 3.3, 100, 1 }, L, R, 219 * SYNTH_GRID);       /* (what jumps does so on the edge of a grid: 0.7 ms) */
    while (g.beats < 16 - 1e-9) plays(s, &g, L, R, 480);
    synth_note_on(s, 1, 60, 1);
    plays(s, &g, L, R, 96000);
    synth_free(s);
    if (!w) memcpy(l, L, sizeof l);
    else for (int i = 0; i < 96000; i++) { is += l[i] * (double)l[i]; apart += (l[i] - (double)L[i]) * (l[i] - (double)L[i]); }
  }
  snprintf(t, sizeof t, "the song's sixteenth beat sounds the same however the song came there, Steps and Drift too (%.0f dB)", 10 * log10(apart / is + 1e-30));
  ok(apart < 1e-10 * is, t);

  /* no song: whenever a person begins to play, the first note is the beat; the next one is not */
  double begins = 0;
  is = 0;
  for (int w = 0; w < 6; w++) {
    s = bare(48000);
    param(s, "osc1.shape", 0); param(s, "lfo1.shape", w % 3); param(s, "lfo1.note", 10); param(s, "lfo1.start", 1); param(s, "amp.release", 0.05f);
    synth_route_set(s, 0, way(SYNTH_FROM_LFO1, 2, SYNTH_TO_VOICE_LEVEL, 90));
    if (w > 2) {                                    /* (another was played before, and it has faded) */
      synth_note_on(s, 1, 70, 1); synth_render(s, L, R, 20000); synth_note_off(s, 1, 70, 0); synth_render(s, L, R, 32000);
      s->born = 0;
    }
    static float first[3][48000];
    float *to = w > 2 ? L : first[w];
    synth_note_on(s, 1, 60, 1); synth_render(s, to, R, 11111);
    synth_note_on(s, 1, 67, 1); synth_render(s, to + 11111, R, 36889);
    for (int i = 0; w > 2 && i < 48000; i++) { is += first[w - 3][i] * (double)first[w - 3][i]; begins += (first[w - 3][i] - (double)L[i]) * (first[w - 3][i] - (double)L[i]); }
    synth_free(s);
  }
  snprintf(t, sizeof t, "where no song runs, the beat begins with the first note after a silence, whenever that is (%.0f dB), and with no other", 10 * log10(begins / is + 1e-30));
  ok(begins < 1e-10 * is, t);
  s = bare(48000);
  param(s, "lfo1.note", 10); param(s, "lfo1.start", 1); param(s, "lfo2.start", 1);
  synth_route_set(s, 0, way(SYNTH_FROM_LFO1, 2, SYNTH_TO_VOICE_LEVEL, 90)); synth_route_set(s, 1, way(SYNTH_FROM_LFO2, 2, SYNTH_TO_VOICE_PAN, 90));
  synth_render(s, L, R, 32017);
  synth_note_on(s, 1, 60, 1);
  synth_render(s, L, R, 4801);
  const double from = ((double)s->clocks[0] + (double)s->pace[0] * s->at) / LFO_TURN, on = ((double)s->clocks[1] + (double)s->pace[1] * s->at) / LFO_TURN;
  synth_free(s);
  ok(fabs(from - 4801 / 48000.0 * 2 / BEATS[10]) < 1e-6 && fabs(on - 36818 / 48000.0 * 0.5) < 1e-6, "in the middle of a grid too; an LFO that is not in time goes on as it went");

  /* it starts, jumps, and goes round under a note */
  double step = 0, late = 0, square = 0;
  for (int shape = 0; shape < 6; shape++) for (int note = 5; note < COUNT(BEATS); note += 3) {
    double steps[2] = { 0, 0 };
    for (int w = 0; w < 2; w++) {
      s = bare(48000);
      param(s, "osc1.shape", 0); param(s, "lfo1.shape", shape); param(s, "lfo1.note", note); param(s, "lfo1.start", 1);
      synth_route_set(s, 0, way(SYNTH_FROM_LFO1, 2, SYNTH_TO_VOICE_LEVEL, 90)); synth_route_set(s, 1, way(SYNTH_FROM_LFO1, 2, SYNTH_TO_VOICE_PAN, 90));
      synth_note_on(s, 1, 40, 1);
      song g = { 8, 120, w };
      for (int i = 0; i < 40; i++) {                /* (a jump every quarter of a second; the plain one has none, and is heard as long) */
        if (w && i % 5 == 4) g.beats = i % 2 ? 0.37 * i : 100.7 - i;
        plays(s, &g, L, R, 2400);
        steps[w] = fmax(steps[w], fmax(step_of(L, 2400), step_of(R, 2400)));
        plays(s, &g, L, R, 600);
        if (w) late = fmax(late, turns_off(((double)s->clocks[0] + (double)s->pace[0] * s->at) / LFO_TURN - g.beats / BEATS[note]));
        if (w) late = fmax(late, s->leap[0]);
        steps[w] = fmax(steps[w], fmax(step_of(L, 600), step_of(R, 600)));
        plays(s, &g, L, R, 9000);
        steps[w] = fmax(steps[w], fmax(step_of(L, 9000), step_of(R, 9000)));
      }
      synth_free(s);
    }
    /* (Steps against Square, which goes from end to end: how big those are that it meets without a jump is chance) */
    if (shape == SYNTH_LFO1_SHAPE_SQUARE) square = fmax(square, steps[0]);
    step = fmax(step, steps[1] / (shape == SYNTH_LFO1_SHAPE_STEPS ? square : steps[0]));
  }
  snprintf(t, sizeof t, "a song that starts, jumps and goes round takes it along in 60 ms (%.6f of a turn off then) without a click: no step more than %.2f times as big as with no jump", late, step);
  ok(late < 2e-4 && step < 1.5, t);

  /* cut anywhere, with the song's place said every time */
  static float whole[2][96000], cut[2][96000];
  int same = 1;
  for (int w = 0; w < 6; w++) {
    s = rich(48000);
    param(s, "lfo1.note", 7); param(s, "lfo1.start", 1); param(s, "lfo2.note", 4); param(s, "lfo2.start", 1); param(s, "lfo2.shape", SYNTH_LFO2_SHAPE_DRIFT);
    synth_note_on(s, 1, 45, 1); synth_note_on(s, 2, 57, 1);
    song g = { -1.7, 133.7, 1 };
    for (int at = 0; at < 96000;) {
      if (at == 48000) { g.beats = 40.1; synth_note_on(s, 3, 64, 1); }
      int n = w ? 1 + (int)(toss() * (w < 3 ? 40 : 3000)) : 48000;
      if (at < 48000 && at + n > 48000) n = 48000 - at;
      if (at + n > 96000) n = 96000 - at;
      plays(s, &g, (w ? cut : whole)[0] + at, (w ? cut : whole)[1] + at, n);
      at += n;
    }
    synth_free(s);
    if (w && memcmp(whole, cut, sizeof whole)) same = 0;
  }
  ok(same, "the song's place said with every buffer, and a jump in it: the same to the last bit wherever the host cuts");

  static const double ODD[] = { NAN, INFINITY, -INFINITY, 1e300, -1e18, 4e5, -4e5, 0 };
  int sane = 1;
  s = rich(48000);
  param(s, "lfo1.note", 17); param(s, "lfo1.start", 1); param(s, "lfo2.note", 1); param(s, "lfo2.start", 1);
  synth_note_on(s, 1, 45, 1);
  for (int i = 0; i < 64; i++) {
    synth_song(s, ODD[i % 8], i % 7 != 0); synth_tempo(s, i & 8 ? 10 : 1000);
    synth_render(s, L, R, 777);
    for (int k = 0; k < 777; k++) if (!(fabsf(L[k]) < 4 && fabsf(R[k]) < 4)) sane = 0;
  }
  synth_free(s);
  ok(sane, "a place in the song that is no number, before its beginning or days on does no harm");
}

int main(int argc, char **argv)
{
  unasked(); moves(); held(); readings_(); envelope(); edges(); lfos(); clocks(); in_time(argc > 1); fingers(); clicks(); wild();
  if (argc < 2) cost();                           /* ("slow": built with something that makes time mean nothing) */
  (void)argv;
  printf(fails ? "modtest: %d FAILED\n" : "modtest: all passed\n", fails);
  return fails != 0;
}
