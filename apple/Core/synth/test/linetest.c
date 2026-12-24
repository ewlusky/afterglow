/* linetest.c - one note at a time, notes that are tied, and glides (sh apple/Core/synth/test/run.sh).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * The marks, written down before the code that has to meet them:
 *  1. With Glide off, "Glides on" says nothing; a first note never glides, whatever Glide says; one note after the other, with
 *     rests between them, is the same to the last bit with Many, One and Tied.
 *  2. A glide goes as a charge does, quick at first: after a share u of its time (2^-4u - 1/16) * 16/15 of the way is left, and
 *     nothing when it is over. The pitch keeps to that within 3 cents from 30 ms to 2 s, 1 to 36 semitones, up and down, at 44.1,
 *     48 and 96 kHz, and stands on the note within 0.1 cents after it.
 *  3. A glide begins where the pitch is at that moment: in the middle of another glide, on a finger's bend, and after a rest where
 *     the last note was. With "Tied notes" only a note that begins while another is held glides (one held for 25 ms, or it is a chord). With Many each voice has its own.
 *  4. One and Tied: at any moment that key sounds which was struck last of those that are held, and it alone; what the pedal
 *     keeps goes on until the pedal is up. 40,000 random notes and pedals on 15 channels against a list kept by hand.
 *  5. Tied: a key struck while the one before it is held is the same note going on: with the same pitch, the same to the last
 *     bit as one long note, whatever the second strike.
 *  6. One: each key, and each that comes back, starts both curves again from where they are: within 0.1 % of the formula.
 *  7. No clicks: a note that takes over with another strike, with routes from strike, key, dice and both LFOs on anything that can
 *     move, gives no step more than 1.5 times as big as those in the two notes.
 *  8. The finger whose note sounds is the one that is listened to, and when a key comes back, its finger does.
 *  9. Cut anywhere, the same bits.
 * 10. Every route makes of a note that takes over what it makes of a new one: within 0.1 % of its depth, the LFOs within a frame.
 * 11. A key a channel never let go, a mode changed under a chord, all sound off, another hand: nothing is left sounding when all
 *     hands are gone. */
#include "spectrum.h"

static uint32_t dice = 1;
static double toss(void) { dice ^= dice << 13; dice ^= dice >> 17; dice ^= dice << 5; return dice / 4294967296.0; }
static const voice *newest(const synth *s)
{
  const voice *best = 0;
  for (int i = 0; i < VOICES; i++) {
    const voice *v = &s->v[i];
    if (v->state != V_NONE && v->state != V_LEFT && (!best || best->born - v->born > 0x80000000u)) best = v;
  }
  return best;
}
static int going(const synth *s) { int n = 0; for (int i = 0; i < VOICES; i++) n += s->v[i].state != V_NONE && s->v[i].state != V_LEFT; return n; }

/* ---- 1 ---- */
static void phrase(synth *s, float *l, float *r, int ms)
{
  static const int KEYS[] = { 48, 60, 55, 67, 36, 52 };
  for (int i = 0; i < 6; i++) {
    synth_note_on(s, 1 + i, KEYS[i], 0.3f + 0.1f * (float)i);
    synth_render(s, l, r, 48 * ms); l += 48 * ms; r += 48 * ms;
    synth_note_off(s, 1 + i, KEYS[i], 0.5f);
    synth_render(s, l, r, 48 * 300); l += 48 * 300; r += 48 * 300;
  }
}
static void nothing(void)
{
  enum { LONG = 48 * 6 * 500 };
  static float l[2][LONG], r[2][LONG];
  int same = 1;
  for (int t = 0; t < 7; t++) {
    synth *s = bare(48000);
    synth_set(s, SYNTH_AMP_RELEASE, 0.05f); synth_set(s, SYNTH_AMP_STRIKE, 70); synth_set(s, SYNTH_ENV2_RELEASE, 0.05f);
    synth_set(s, SYNTH_FILTER1_TYPE, SYNTH_FILTER1_TYPE_LOW_24); synth_set(s, SYNTH_NOISE_LEVEL, -20);
    synth_route_set(s, 0, (synth_route){ SYNTH_FROM_ENV2, SYNTH_FROM_NONE, SYNTH_TO_FILTER1_CUTOFF, 1, 1, 2 });
    synth_route_set(s, 1, (synth_route){ SYNTH_FROM_LFO1, SYNTH_FROM_NONE, SYNTH_TO_VOICE_PITCH, 1, 1, 0.2f });
    if (t == 1 || t == 4) synth_set(s, SYNTH_PLAY_GLIDES, SYNTH_PLAY_GLIDES_TIED_NOTES);
    if (t == 2 || t == 4) synth_set(s, SYNTH_PLAY_NOTES, SYNTH_PLAY_NOTES_ONE);
    if (t == 3 || t == 5) synth_set(s, SYNTH_PLAY_NOTES, SYNTH_PLAY_NOTES_TIED);
    if (t == 5) { synth_set(s, SYNTH_PLAY_GLIDES, SYNTH_PLAY_GLIDES_TIED_NOTES); synth_set(s, SYNTH_PLAY_GLIDE, 0.2f); }
    phrase(s, l[t > 0], r[t > 0], 200);
    if (t && (memcmp(l[0], l[1], sizeof l[0]) || memcmp(r[0], r[1], sizeof r[0]))) { same = 0; printf("     way %d\n", t); }
    synth_free(s);
  }
  ok(same, "notes with rests between them: the same to the last bit with Many, One and Tied, and with a glide for tied notes only");
  int first = 1;
  for (int t = 0; t < 2; t++) {
    synth *s = bare(48000);
    if (t) synth_set(s, SYNTH_PLAY_GLIDE, 1);
    synth_note_on(s, 1, 72, 1);
    synth_render(s, l[t], r[t], 9600);
    synth_free(s);
  }
  if (memcmp(l[0], l[1], 9600 * sizeof(float))) first = 0;
  ok(first, "a first note does not glide");
  /* a note that has died away under a key that is still down is no note any more: what comes next is a new one */
  for (int t = 0; t < 2; t++) {
    synth *s = bare(48000);
    synth_set(s, SYNTH_AMP_SUSTAIN, 0); synth_set(s, SYNTH_AMP_DECAY, 0.03f); synth_set(s, SYNTH_AMP_RELEASE, 0.01f); synth_set(s, SYNTH_NOISE_LEVEL, -20);
    if (t) synth_set(s, SYNTH_PLAY_NOTES, SYNTH_PLAY_NOTES_ONE);
    synth_note_on(s, 1, 50, 1); synth_render(s, l[t], r[t], 9600);
    if (!t) synth_note_off(s, 1, 50, 0);
    synth_render(s, l[t] + 9600, r[t] + 9600, 2413);
    synth_note_on(s, 2, 57, 1); synth_render(s, l[t] + 12013, r[t] + 12013, 9600);
    synth_free(s);
  }
  ok(!memcmp(l[0], l[1], 21613 * sizeof(float)), "One: a note that died away under its key makes room for a new one");
}

/* ---- 2 ---- */
static double left_of(double u) { return u >= 1 ? 0 : (pow(2, -4 * u) - 1 / 16.0) * 16 / 15; }
/* how far x, a sine, is from the pitches it should have, in cents: the worst, from the frame `from` on. late: the way down to the
   host's rate takes its time, some samples, the same for all; under 0: it is found, by the best that comes out */
static double off(const float *x, const double *pitch, int from, int n, double rate, double *late_)
{
  const int W = rate > 60000 ? 512 : 256, HOP = W / 2;
  static double phase[2 * N], hann[512];
  double at = 0, best = 1e9;
  const double first_late = *late_ < 0 ? 0 : *late_, last_late = *late_ < 0 ? 40 : *late_;
  for (int i = 0; i < W; i++) hann[i] = 0.5 - 0.5 * cos(2 * PI * (i + 0.5) / W);
  for (int i = 0; i < n; i++) { phase[i] = at; at += 440 * pow(2, (pitch[i] - 69) / 12) / rate; }
  for (double late = first_late; late <= last_late; late += 0.25) {
    double worst = 0, was = 0;
    int first = 1;
    for (int i = from; i + W < n; i += HOP) {
      double re_ = 0, im_ = 0;
      for (int k = 0; k < W; k++) {
        const double w = i + k - late; if (w < 0) continue;
        const int j = (int)w; const double p = phase[j] + (phase[j + 1] - phase[j]) * (w - j);
        re_ += hann[k] * x[i + k] * cos(2 * PI * p); im_ += hann[k] * x[i + k] * sin(2 * PI * p);
      }
      const double is = atan2(re_, im_);
      if (!first) {
        double d = is - was; d -= 2 * PI * round(d / (2 * PI));
        const double hz = 440 * pow(2, (pitch[i + W / 2 - HOP / 2] - 69) / 12);
        worst = fmax(worst, fabs(d) * rate / (2 * PI * HOP) / hz * 1200 / log(2));
      }
      was = is; first = 0;
    }
    if (worst < best) { best = worst; *late_ = late; }
  }
  return best;
}
static double pitch[2 * N];
static void law(void)
{
  static const double TIMES[] = { 0.03, 0.1, 0.5, 2 }, RATES[] = { 44100, 48000, 96000 };
  static const int WAYS[] = { 1, -1, 7, -12, 24, -36, 36 };
  double worst = 0, after = 0, late = -1;
  char what[80] = "";
  for (int r = 0; r < 3; r++) for (int t = 0; t < 4; t++) for (int w = COUNT(WAYS) - 1; w >= 0; w--) {
    const double rate = RATES[r];
    if (!t && w == COUNT(WAYS) - 1) late = -1;       /* (found with the quickest and widest of each rate) */
    const int from = WAYS[w] > 0 ? 84 : 120, to = from + WAYS[w];
    synth *s = bare(rate);
    synth_set(s, SYNTH_OSC1_SHAPE, SYNTH_OSC1_SHAPE_SINE); synth_set(s, SYNTH_PLAY_GLIDE, (float)TIMES[t]); synth_set(s, SYNTH_AMP_RELEASE, 0.001f);
    synth_note_on(s, 1, from, 1); synth_render(s, L, R, 5000);
    synth_note_off(s, 1, from, 0); synth_render(s, L, R, 5000);
    synth_note_on(s, 2, to, 1);
    const int n = 2 * N; for (int i = 0; i < n; i += N) synth_render(s, L + i, R + i, N);
    for (int i = 0; i < n; i++) pitch[i] = to + (from - to) * left_of(i / rate / TIMES[t]);
    const double e = off(L, pitch, 300, late < 0 ? 8192 : n, rate, &late);
    if (e > worst) { worst = e; snprintf(what, sizeof what, "%d semitones in %g s at %g Hz", WAYS[w], TIMES[t], rate); }
    const int there = (int)(TIMES[t] * rate) + 200;
    if (there < n - 8192) after = fmax(after, off(L, pitch, there, n, rate, &late));
    synth_free(s);
  }
  char m[200]; snprintf(m, sizeof m, "a glide keeps to its law within %.2f cents (%s), and to the note within %.3f after it", worst, what, after);
  ok(worst <= 3 && after <= 0.1, m);
}

/* ---- 3 ---- */
static double stands(const synth *s) { const voice *v = newest(s); return 69 + 12 * log2(v->o[OSC1][0].o.step * s->vrate / 440); }
static void beginnings(void)
{
  int right = 1;
  double worst = 0;
#define IS(want) do { const double w_ = (want), e_ = fabs(stands(s) - w_); worst = fmax(worst, e_); if (e_ > 0.03) { right = 0; printf("     line %d: %.3f, not %.3f\n", __LINE__, stands(s), w_); } } while (0)
  for (int mode = 0; mode < 3; mode++) for (int tied = 0; tied < 2; tied++) {
    synth *s = bare(48000);
    synth_set(s, SYNTH_PLAY_NOTES, (float)mode); synth_set(s, SYNTH_PLAY_GLIDE, 1); synth_set(s, SYNTH_PLAY_GLIDES, (float)tied);
    synth_set(s, SYNTH_AMP_RELEASE, 0.01f);
    synth_note_on(s, 1, 60, 1); synth_render(s, L, R, 4800);
    IS(60);
    /* a second while the first is held */
    synth_note_on(s, 2, 72, 1); synth_render(s, L, R, 32); IS(72 - 12 * left_of(32 / 48000.0));
    synth_render(s, L, R, 9600 - 32); IS(72 - 12 * left_of(0.2));
    /* a third in the middle of that */
    const double here = 72 - 12 * left_of(0.2);
    synth_note_on(s, 3, 48, 1); synth_render(s, L, R, 32); IS(48 + (here - 48) * left_of(32 / 48000.0));
    synth_render(s, L, R, 48000); IS(48);
    /* its finger bends it (the range is 48 semitones) and a fourth begins there */
    synth_bend(s, 3, 0.125f); synth_render(s, L, R, 4800); IS(54);
    synth_note_on(s, 4, 60, 1); synth_render(s, L, R, 9600); IS(60 - 6 * left_of(0.2));
    /* the wheel of the whole keyboard bends what glides as it bends the rest */
    synth_bend(s, 0, 1); synth_render(s, L, R, 32); IS(62 - 6 * left_of(9632 / 48000.0));
    synth_bend(s, 0, 0); synth_render(s, L, R, 48000); IS(60);
    /* all let go, a rest, and one more */
    for (int i = 1; i <= 4; i++) synth_note_off(s, i, (int[]){ 0, 60, 72, 48, 60 }[i], 0);
    synth_render(s, L, R, 24000);
    if (going(s)) { right = 0; printf("     line %d: %d notes\n", __LINE__, going(s)); }
    const double last = mode ? 60 : 60;
    synth_bend(s, 3, 0);
    synth_note_on(s, 5, 67, 1); synth_render(s, L, R, 9600); IS(tied ? 67 : 67 + (last - 67) * left_of(0.2));
    synth_free(s);
  }
  /* a note that ends in the middle of its glide, with its finger bent: the next begins there. (Its envelope ends 17 ms after the key.) */
  for (int bent = 0; bent < 2; bent++) {
    synth *s = bare(48000);
    synth_set(s, SYNTH_PLAY_GLIDE, 1); synth_set(s, SYNTH_AMP_RELEASE, 0.01f);
    synth_note_on(s, 1, 60, 1); synth_render(s, L, R, 4800); synth_note_off(s, 1, 60, 0); synth_render(s, L, R, 9600);
    synth_note_on(s, 2, 72, 1); synth_render(s, L, R, 9600); if (bent) synth_bend(s, 2, 0.0625f); synth_render(s, L, R, 32);
    synth_note_off(s, 2, 72, 0); synth_bend(s, 2, 0); synth_render(s, L, R, 24000);
    const double was = 72 + 3 * bent - 12 * left_of(0.2 + 0.0165);
    synth_note_on(s, 3, 48, 1); synth_render(s, L, R, 4800);
    const double e = fabs(stands(s) - (48 + (was - 48) * left_of(0.1)));
    if (e > 0.05) { right = 0; printf("     ended at %.3f: %.3f semitones off\n", was, e); }
    synth_free(s);
  }
  /* a key that comes back is tied to the one that goes */
  for (int mode = 1; mode < 3; mode++) {
    synth *s = bare(48000);
    synth_set(s, SYNTH_PLAY_NOTES, (float)mode); synth_set(s, SYNTH_PLAY_GLIDE, 1); synth_set(s, SYNTH_PLAY_GLIDES, SYNTH_PLAY_GLIDES_TIED_NOTES);
    synth_note_on(s, 1, 60, 1); synth_render(s, L, R, 4800); synth_note_on(s, 2, 72, 1); synth_render(s, L, R, 52800);
    synth_note_off(s, 2, 72, 0); synth_render(s, L, R, 9600); IS(60 + 12 * left_of(0.2));
    synth_free(s);
  }
  /* a pedal ties too; and a chord struck at once glides from where the one before it stood, each note its own way */
  synth *s = bare(48000);
  synth_set(s, SYNTH_PLAY_GLIDE, 1); synth_set(s, SYNTH_PLAY_GLIDES, SYNTH_PLAY_GLIDES_TIED_NOTES);
  synth_control(s, 0, 64, 127); synth_note_on(s, 1, 60, 1); synth_note_off(s, 1, 60, 0); synth_render(s, L, R, 4800);
  for (int i = 0; i < 3; i++) synth_note_on(s, 2 + i, 72 + 4 * i, 1);
  synth_render(s, L, R, 9600);
  int found = 0;
  for (int i = 0; i < VOICES; i++) if (s->v[i].state == V_HELD) {
    const double is = 69 + 12 * log2(s->v[i].o[OSC1][0].o.step * s->vrate / 440), want = s->v[i].key + (60 - s->v[i].key) * left_of(0.2);
    worst = fmax(worst, fabs(is - want)); found += fabs(is - want) < 0.03;
  }
  synth_free(s);
  /* but the keys of one chord, struck a few milliseconds apart after a rest, are not tied to each other; nor where the note
     before the rest still rings, and its voice is taken over */
  int chord = 1;
  for (int way = 0; way < 6; way++) {
    const int mode = way % 3, before = chord;
    s = bare(48000);
    synth_set(s, SYNTH_PLAY_NOTES, (float)mode); synth_set(s, SYNTH_PLAY_GLIDE, 1); synth_set(s, SYNTH_PLAY_GLIDES, SYNTH_PLAY_GLIDES_TIED_NOTES); synth_set(s, SYNTH_AMP_RELEASE, way < 3 ? 0.01f : 5);
    synth_note_on(s, 1, 40, 1); synth_render(s, L, R, 4800); synth_note_off(s, 1, 40, 0); synth_render(s, L, R, 24000);
    for (int i = 0; i < 4; i++) { synth_note_on(s, 2 + i, 60 + 4 * i, 1); synth_render(s, L, R, 377); chord &= fabs(stands(s) - (60 + 4 * i)) < 0.01; }
    if (mode) {                                    /* (and a run as quick as that is tied from its third note on) */
      synth *q = bare(48000);
      synth_set(q, SYNTH_PLAY_NOTES, (float)mode); synth_set(q, SYNTH_PLAY_GLIDE, 1); synth_set(q, SYNTH_PLAY_GLIDES, SYNTH_PLAY_GLIDES_TIED_NOTES);
      for (int i = 0; i < 3; i++) { synth_note_on(q, 1 + i, 60 + 2 * i, 1); synth_render(q, L, R, 960); }
      chord &= fabs(stands(q) - (64 - 2 * left_of(0.02))) < 0.01;
      synth_free(q);
    }
    synth_render(s, L, R, 1200); synth_note_on(s, 7, 48, 1); synth_render(s, L, R, 9600); chord &= fabs(stands(s) - (48 + 24 * left_of(0.2))) < 0.03;
    if (before && !chord) printf("     way %d\n", way);
    synth_free(s);
  }
  ok(chord, "tied notes: the keys of one chord do not slide from each other, the next note does");
  char t[200]; snprintf(t, sizeof t, "a glide begins where the pitch is: in another glide, on a bend, after a rest, for each note of a chord, tied by hand or pedal (within %.3f semitones)", worst);
  ok(right && found == 3, t);
#undef IS
}

/* ---- 4 ---- */
static void by_hand(void)
{
  typedef struct { int ch, key; } held;
  int wrong = 0;
  long many = 0;
  for (int mode = 1; mode <= 2; mode++) {
    synth *s = bare(48000);
    held list[64], now = { 0, 0 };
    int n = 0, pedal = 0, sounds = 0;              /* sounds: 1 its key is held, 2 the pedal keeps it */
    synth_set(s, SYNTH_PLAY_NOTES, (float)mode); synth_set(s, SYNTH_PLAY_GLIDE, 0.05f); synth_set(s, SYNTH_AMP_RELEASE, 0.02f);
    dice = 5;
    for (int go = 0; go < 20000 && wrong < 5; go++) {
      const double what = toss();
      held h = { 1 + (int)(toss() * 15), 36 + (int)(toss() * 30) };
      if (what < 0.45 && n < 12) {
        for (int i = 0; i < n; i++) if (list[i].ch == h.ch && list[i].key == h.key) { memmove(list + i, list + i + 1, (size_t)(--n - i) * sizeof *list); break; }
        list[n++] = h; now = h; sounds = 1;
        synth_note_on(s, h.ch, h.key, (float)(0.01 + 0.99 * toss()));
      } else if (what < 0.93 && n) {
        const int i = toss() < 0.5 ? n - 1 : (int)(toss() * n);
        h = list[i]; memmove(list + i, list + i + 1, (size_t)(--n - i) * sizeof *list);
        if (sounds == 1 && now.ch == h.ch && now.key == h.key) { if (pedal) sounds = 2; else if (n) now = list[n - 1]; else sounds = 0; }
        synth_note_off(s, h.ch, h.key, (float)toss());
      } else if (what >= 0.93) {
        pedal = !pedal;
        if (!pedal && sounds == 2) { if (n) { now = list[n - 1]; sounds = 1; } else sounds = 0; }
        synth_control(s, 0, 64, pedal ? 127 : 0);
      } else continue;
      const voice *v = newest(s);
      const int is = !v || v->state == V_FREED ? 0 : v->state == V_HELD ? 1 : 2;
      if (going(s) > 1 || is != sounds || (is && (v->key != now.key || v->ch != now.ch))) {
        wrong++; printf("     mode %d, event %d: %d notes, state %d key %d, not state %d key %d\n", mode, go, going(s), is, v ? v->key : -1, sounds, now.key);
      }
      many++;
      synth_render(s, L, R, (int)(toss() * toss() * 3000));
    }
    synth_free(s);
  }
  char t[160]; snprintf(t, sizeof t, "One and Tied: after each of %ld random notes and pedals the key struck last of those held sounds, and it alone", many);
  ok(!wrong, t);
}

/* ---- 5 ---- */
static void tied(void)
{
  enum { LONG = 48000 };
  static float l[2][LONG], r[2][LONG];
  int same = 1;
  for (int at = 0; at < 3; at++) {
    for (int t = 0; t < 2; t++) {
      synth *s = bare(48000);
      synth_set(s, SYNTH_PLAY_NOTES, SYNTH_PLAY_NOTES_TIED); synth_set(s, SYNTH_AMP_STRIKE, 100); synth_set(s, SYNTH_PLAY_GLIDE, 0.1f);
      synth_set(s, SYNTH_AMP_DECAY, 0.3f); synth_set(s, SYNTH_AMP_SUSTAIN, 40); synth_set(s, SYNTH_OSC1_UNISON, 3); synth_set(s, SYNTH_OSC1_SPREAD, 20); synth_set(s, SYNTH_OSC1_APART, 80);
      synth_set(s, SYNTH_FILTER1_TYPE, SYNTH_FILTER1_TYPE_LOW_24); synth_set(s, SYNTH_NOISE_LEVEL, -20);
      static const int FROM[] = { SYNTH_FROM_ENV2, SYNTH_FROM_STRIKE, SYNTH_FROM_LFO1, SYNTH_FROM_LFO2, SYNTH_FROM_DICE, SYNTH_FROM_KEY, SYNTH_FROM_AMP };
      static const int TO[] = { SYNTH_TO_FILTER1_CUTOFF, SYNTH_TO_VOICE_LEVEL, SYNTH_TO_VOICE_PITCH, SYNTH_TO_VOICE_PAN, SYNTH_TO_FILTER1_RESONANCE, SYNTH_TO_NOISE_LEVEL, SYNTH_TO_OSC1_SPREAD };
      for (int i = 0; i < 7; i++) synth_route_set(s, i, (synth_route){ FROM[i], SYNTH_FROM_NONE, TO[i], 1, 1, (float)synth_target_at(TO[i])->most / 9 });
      synth_set(s, SYNTH_LFO1_SHAPE, SYNTH_LFO1_SHAPE_STEPS); synth_set(s, SYNTH_LFO2_SHAPE, SYNTH_LFO2_SHAPE_DRIFT);
      const int first = 9600 + (int[]){ 0, 13, 31 }[at];
      synth_note_on(s, 1, 50, 0.6f); synth_render(s, l[t], r[t], first);
      if (t) { synth_note_on(s, 2, 50, 1); synth_render(s, l[t] + first, r[t] + first, 4801); synth_note_off(s, 1, 50, 0); }
      else synth_render(s, l[t] + first, r[t] + first, 4801);
      synth_render(s, l[t] + first + 4801, r[t] + first + 4801, 20000 - first - 4801);
      synth_note_off(s, t ? 2 : 1, 50, 0.3f);
      synth_render(s, l[t] + 20000, r[t] + 20000, LONG - 20000);
      synth_free(s);
    }
    if (memcmp(l[0], l[1], sizeof l[0]) || memcmp(r[0], r[1], sizeof r[0])) {
      same = 0;
      int i = 0; while (i < LONG && l[0][i] == l[1][i] && r[0][i] == r[1][i]) i++;
      printf("     from frame %d on\n", i);
    }
  }
  ok(same, "Tied: a key struck again by another finger while it is held is one long note, to the last bit");
}

/* ---- 6 ---- */
static void curves(void)
{
  double worst = 0;
  for (int mode = 1; mode <= 2; mode++) {
    synth *s = bare(48000);
    synth_set(s, SYNTH_PLAY_NOTES, (float)mode);
    synth_set(s, SYNTH_AMP_ATTACK, 0.08f); synth_set(s, SYNTH_AMP_DECAY, 0.4f); synth_set(s, SYNTH_AMP_SUSTAIN, 30);
    synth_set(s, SYNTH_ENV2_ATTACK, 0.02f); synth_set(s, SYNTH_ENV2_DECAY, 0.2f); synth_set(s, SYNTH_ENV2_SUSTAIN, 10);
    synth_route_set(s, 0, (synth_route){ SYNTH_FROM_ENV2, SYNTH_FROM_NONE, SYNTH_TO_FILTER1_CUTOFF, 1, 1, 2 });
    env a = { 0, E_ATTACK }, b = a;
    const env_set as = { log2(1.3 / 0.3) / (0.08 * 48000), log2(1000) / (0.4 * 48000), 0, 0.3 }, bs = { log2(1.3 / 0.3) / (0.02 * 48000), log2(1000) / (0.2 * 48000), 0, 0.1 };
    /* struck, a second one, a third one, the third goes and the second comes back, and so on: each 3200 frames later */
    for (int i = 0; i < 5; i++) {
      if (i < 3) synth_note_on(s, 1 + i, 50 + i, 0.5f + 0.1f * (float)i); else synth_note_off(s, 6 - i, 55 - i, 0);
      if (mode == 1) a.stage = b.stage = E_ATTACK;
      for (int k = 0; k < 100; k++) {
        synth_render(s, L, R, 32); env_on(&a, &as, 32); env_on(&b, &bs, 32);
        const voice *v = newest(s);
        worst = fmax(worst, fmax(fabs(v->y - a.y), fabs(v->e2.y - b.y)));
      }
    }
    synth_free(s);
  }
  char t[160]; snprintf(t, sizeof t, "One starts both curves again from where they are, with a key that comes back too; Tied lets them run: within %.4f %%", worst * 100);
  ok(worst <= 1e-3, t);
}

/* ---- 10 ---- */
/* What the routes make of a note that takes over is what they make of one that begins there: every LFO, its fade, strike, dice,
   key and lift. Two synths, in one of which the note before is cut off a moment earlier. */
static void anew(void)
{
  static const int FROM[] = { SYNTH_FROM_LFO1, SYNTH_FROM_LFO2, SYNTH_FROM_STRIKE, SYNTH_FROM_DICE, SYNTH_FROM_KEY, SYNTH_FROM_LIFT, SYNTH_FROM_ENV2 };
  static const int TO[] = { SYNTH_TO_VOICE_PITCH, SYNTH_TO_FILTER1_CUTOFF, SYNTH_TO_VOICE_LEVEL, SYNTH_TO_VOICE_PAN, SYNTH_TO_NOISE_LEVEL, SYNTH_TO_SUB_LEVEL, SYNTH_TO_OSC2_LEVEL };
  double worst = 0, close = 0;
  int shown = 1;
  for (int at = 0; at < 2; at++) for (int free = 0; free < 2; free++) {
    synth *s[2];
    for (int t = 0; t < 2; t++) {
      s[t] = bare(48000);
      synth_set(s[t], SYNTH_PLAY_NOTES, SYNTH_PLAY_NOTES_ONE); synth_set(s[t], SYNTH_AMP_STRIKE, 60); synth_set(s[t], SYNTH_LFO1_FADE, 0.5f); synth_set(s[t], SYNTH_LFO1_RATE, 3); synth_set(s[t], SYNTH_LFO2_RATE, 2);
      synth_set(s[t], SYNTH_LFO1_START, free ? SYNTH_LFO1_START_FREE : SYNTH_LFO1_START_EACH_NOTE); synth_set(s[t], SYNTH_LFO2_START, free ? SYNTH_LFO2_START_FREE : SYNTH_LFO2_START_EACH_NOTE);
      synth_set(s[t], SYNTH_ENV2_SUSTAIN, 0); synth_set(s[t], SYNTH_ENV2_DECAY, 0.02f);
      for (int i = 0; i < 7; i++) synth_route_set(s[t], i, (synth_route){ FROM[i], SYNTH_FROM_NONE, TO[i], 2, 1, 1 });
      synth_route_set(s[t], 8, (synth_route){ SYNTH_FROM_KEY, SYNTH_FROM_NONE, SYNTH_TO_LFO2_RATE, 2, 1, 0.5f });      /* (so that a free one leaves the common clock) */
      synth_control(s[t], 0, 64, 127);
      synth_note_on(s[t], 1, 40, 0.9f); synth_render(s[t], L, R, 40000);
      synth_note_off(s[t], 1, 40, 0.9f); synth_render(s[t], L, R, 32 * 20 + 13 * at);
      if (t) { synth_control(s[t], 0, 120, 0); }
      synth_note_on(s[t], 2, 60, 0.4f);
    }
    const voice *a = newest(s[0]), *b = newest(s[1]);
    for (int k = 0; k < 40; k++) {
      for (int t = 0; t < 2; t++) synth_render(s[t], L, R, k ? 480 : 32 - 13 * at + 32 * 14);
      if (k < 12) continue;
      if (!at) for (int i = 0; i < 7; i++) worst = fmax(worst, fabs(a->sum[TO[i]] - b->sum[TO[i]]) / s[0]->scale[TO[i]] / (i == 1 ? 10 : 1));
      /* (in frames: one that begins with each note does so with the next SYNTH_GRID; and the second runs a little otherwise while
         the key that moves it is handed over) */
      for (int i = 0; i < 2; i++) {
        const double late = (double)(int64_t)(b->lfo[i] - a->lfo[i]) / ((i ? 2 : 3) * LFO_TURN / 48000);
        close = fmax(close, fabs(late - (at && !free ? 19 : 0)) - (i ? 16 : 0));
      }
    }
    for (int t = 0; t < 2; t++) synth_free(s[t]);
  }
  /* and whoever shows the keys shows those that wait too */
  synth *s = bare(48000);
  synth_played p;
  synth_set(s, SYNTH_PLAY_NOTES, SYNTH_PLAY_NOTES_ONE);
  synth_note_on(s, 1, 40, 1); synth_note_on(s, 2, 70, 1); synth_render(s, L, R, 480);
  synth_played_read(s, &p); shown &= p.keys[1] == 1u << 8 && p.keys[2] == 1u << 6 && p.key == 70;
  synth_note_off(s, 2, 70, 0); synth_render(s, L, R, 480);
  synth_played_read(s, &p); shown &= p.keys[1] == 1u << 8 && !p.keys[2] && p.key == 40;
  synth_free(s);
  char t[200]; snprintf(t, sizeof t, "One: all routes make of a note that takes over what they make of a new one (within %.1e, the LFOs within %.1f frames), and every key that is down is shown", worst, close);
  ok(worst < 1e-3 && close < 1 && shown, t);
}

/* ---- 7 ---- */
static double step_most(const float *x, int n) { double m = 0; for (int i = 1; i < n; i++) m = fmax(m, fabs((double)x[i] - x[i - 1])); return m; }
static void clicks(void)
{
  static const int FROM[] = { SYNTH_FROM_NONE, SYNTH_FROM_STRIKE, SYNTH_FROM_KEY, SYNTH_FROM_DICE, SYNTH_FROM_LFO1, SYNTH_FROM_LFO2 };
  static const int TO[] = { SYNTH_TO_VOICE_LEVEL, SYNTH_TO_VOICE_PAN, SYNTH_TO_OSC1_LEVEL, SYNTH_TO_FILTER1_CUTOFF, SYNTH_TO_FILTER1_RESONANCE };
  double worst = 0;
  char what[80] = "";
  for (int mode = 1; mode <= 2; mode++) for (int f = 0; f < COUNT(FROM); f++) for (int to = 0; to < COUNT(TO); to++) for (int up = 0; up < 2; up++) {
    double alone = 0, both = 0;
    for (int t = 0; t < 3; t++) {                    /* the first alone, the second alone, the second after the first */
      synth *s = bare(48000);
      synth_set(s, SYNTH_PLAY_NOTES, (float)mode); synth_set(s, SYNTH_OSC1_SHAPE, SYNTH_OSC1_SHAPE_SINE);
      synth_set(s, SYNTH_AMP_STRIKE, FROM[f] == SYNTH_FROM_STRIKE ? 0 : 100);     /* (two lines that cross swell between: no click, but louder than either) */
      synth_set(s, SYNTH_AMP_DECAY, 0.2f); synth_set(s, SYNTH_AMP_SUSTAIN, 60);
      if (TO[to] >= SYNTH_TO_FILTER1_CUTOFF) { synth_set(s, SYNTH_FILTER1_TYPE, SYNTH_FILTER1_TYPE_LOW_24); synth_set(s, SYNTH_FILTER1_CUTOFF, 400); }
      synth_set(s, SYNTH_LFO1_SHAPE, SYNTH_LFO1_SHAPE_SAW); synth_set(s, SYNTH_LFO1_RATE, 2); synth_set(s, SYNTH_LFO2_SHAPE, SYNTH_LFO2_SHAPE_STEPS); synth_set(s, SYNTH_LFO2_RATE, 3);
      const float depth = TO[to] == SYNTH_TO_FILTER1_CUTOFF ? 3 : TO[to] == SYNTH_TO_FILTER1_RESONANCE ? 60 : 90;
      if (FROM[f]) synth_route_set(s, 0, (synth_route){ FROM[f], SYNTH_FROM_NONE, TO[to], 1 + (FROM[f] >= SYNTH_FROM_KEY || FROM[f] == SYNTH_FROM_LFO1 || FROM[f] == SYNTH_FROM_LFO2), 1, up ? depth : -depth });
      const float soft = up ? 0.35f : 1, hard = up ? 1 : 0.35f;
      synth_note_on(s, 1, 40, soft);
      if (t == 1) synth_control(s, 0, 120, 0);       /* (so that the second has the same dice and finds the LFOs in the same place) */
      synth_render(s, L, R, 7005);
      if (!t) alone = fmax(step_most(L + 480, 7005 - 480), step_most(R + 480, 7005 - 480));
      if (t) synth_note_on(s, 2, 45, hard);
      synth_render(s, L, R, 14400);
      const double m = fmax(step_most(L + (t == 1 ? 480 : 0), 14400 - 480), step_most(R + (t == 1 ? 480 : 0), 14400 - 480));
      if (t < 2) alone = fmax(alone, m); else both = m;
      synth_free(s);
    }
    if (getenv("LINE_ALL") && both / alone > 1.2) printf("     mode %d, source %d to %s, %s: %.2f\n", mode, FROM[f], synth_target_at(TO[to])->key, up ? "up" : "down", both / alone);
    if (both / alone > worst) { worst = both / alone; snprintf(what, sizeof what, "mode %d, source %d to %s", mode, FROM[f], synth_target_at(TO[to])->key); }
  }
  /* keys that follow each other in two milliseconds, while the voice is still on its way from the one before; with Tied after a
     note let go, for then the first of them is struck anew */
  for (int mode = 1; mode <= 2; mode++) for (int to = 0; to < 2; to++) {
    synth *s = bare(48000);
    synth_set(s, SYNTH_PLAY_NOTES, (float)mode); synth_set(s, SYNTH_OSC1_SHAPE, SYNTH_OSC1_SHAPE_SINE); synth_set(s, SYNTH_AMP_STRIKE, to ? 0 : 100);
    if (to) synth_route_set(s, 0, (synth_route){ SYNTH_FROM_STRIKE, SYNTH_FROM_NONE, SYNTH_TO_VOICE_PAN, 2, 1, 100 });
    synth_note_on(s, 1, 40, 1); synth_render(s, L, R, 7005);
    const double alone = fmax(step_most(L + 480, 6500), step_most(R + 480, 6500));
    if (mode == 2) synth_note_off(s, 1, 40, 0);
    synth_note_on(s, 2, 42, 0.05f); synth_render(s, L, R, 101);
    synth_note_on(s, 3, 41, mode == 2 ? 0.05f : 1); synth_render(s, L + 101, R + 101, 99);
    synth_note_on(s, 4, 40, 0.05f); synth_render(s, L + 200, R + 200, 4000);
    const double m = fmax(step_most(L, 4200), step_most(R, 4200));
    if (m / alone > worst) { worst = m / alone; snprintf(what, sizeof what, "mode %d, quick keys, %s", mode, to ? "strike to pan" : "strike to loudness"); }
    synth_free(s);
  }
  char t[200]; snprintf(t, sizeof t, "a note that takes over, softer or harder, whatever is routed: no step more than %.2f times as big as in the two notes (%s)", worst, what);
  ok(worst <= 1.5, t);
}

/* ---- 8 ---- */
static void fingers(void)
{
  int right = 1;
#define SAY(x) do { if (!(x)) { right = 0; printf("     line %d\n", __LINE__); } } while (0)
  synth *s = bare(48000);
  synth_set(s, SYNTH_PLAY_NOTES, SYNTH_PLAY_NOTES_ONE);
  synth_note_on(s, 1, 60, 1); synth_press(s, 1, 0.8f); synth_slide(s, 1, 0.9f); synth_bend(s, 1, 0.25f);
  synth_render(s, L, R, 9600); SAY(fabs(stands(s) - 72) < 0.01 && fabs(newest(s)->touch[T_PRESS] - 0.8) < 1e-3);
  synth_note_on(s, 2, 50, 1); synth_press(s, 2, 0.1f); synth_slide(s, 2, 0.2f);
  synth_render(s, L, R, 9600); SAY(fabs(stands(s) - 50) < 0.01 && fabs(newest(s)->touch[T_PRESS] - 0.1) < 1e-3 && fabs(newest(s)->touch[T_SLIDE] - 0.2) < 1e-3);
  synth_press(s, 1, 0.7f); synth_bend(s, 1, 0.125f);
  synth_render(s, L, R, 9600); SAY(fabs(stands(s) - 50) < 0.01 && fabs(newest(s)->touch[T_PRESS] - 0.1) < 1e-3);
  synth_note_off(s, 2, 50, 0);
  synth_render(s, L, R, 9600); SAY(fabs(stands(s) - 66) < 0.01 && fabs(newest(s)->touch[T_PRESS] - 0.7) < 1e-3 && fabs(newest(s)->touch[T_SLIDE] - 0.9) < 1e-3);
  synth_free(s);
  ok(right, "the finger whose note sounds is listened to, and when a key comes back, its finger");
}

/* A keyboard whose keys each tell how hard they are held, with no fingers of its own (MIDI's "polyphonic key pressure"). */
static double leans(const synth *s, int ch, int key)
{
  for (int i = 0; i < VOICES; i++) {
    const voice *v = &s->v[i];
    if (v->state != V_NONE && v->state != V_LEFT && v->ch == ch && v->key == key) return v->touch[T_PRESS];
  }
  return -1;
}
static void keys_that_press(void)
{
  int right = 1;
#define NEAR(x, y) SAY(fabs((x) - (y)) < 2e-3)
  for (int way = 0; way < 3; way++) {              /* on the keyboard's channel; on a keyboard of its own; on a finger's channel, which nobody forbids */
    const int ch = way == 0 ? 0 : 3;
    synth *s = bare(48000);
    if (way == 1) { synth_midi(s, 0xB0, 101, 0); synth_midi(s, 0xB0, 100, 6); synth_midi(s, 0xB0, 6, 0); }
    synth_midi(s, 0xA0 | ch, 60, 127);             /* (a key that is not down says nothing) */
    synth_note_on(s, ch, 60, 1); synth_note_on(s, ch, 64, 1); synth_note_on(s, ch, 67, 1);
    synth_render(s, L, R, 9600); NEAR(leans(s, ch, 60), 0);
    synth_midi(s, 0xA0 | ch, 64, 127); synth_key_press(s, ch, 67, 0.25f);
    synth_render(s, L, R, 9600); NEAR(leans(s, ch, 60), 0); NEAR(leans(s, ch, 64), 1); NEAR(leans(s, ch, 67), 0.25);
    synth_press(s, ch, 0.5f);                      /* (the whole channel's: the larger of the two) */
    synth_render(s, L, R, 9600); NEAR(leans(s, ch, 60), 0.5); NEAR(leans(s, ch, 64), 1); NEAR(leans(s, ch, 67), 0.5);
    synth_press(s, ch, 0);
    synth_midi_from(s, 1, 0xA0 | ch, 64, 10); synth_key_press(s, ch + 1, 64, 0.1f); synth_key_press(s, ch, 128, 1); synth_key_press(s, ch, -1, 1); synth_key_press(s, 999, 64, 1);
    synth_render(s, L, R, 9600); NEAR(leans(s, ch, 60), 0); NEAR(leans(s, ch, 64), 1); NEAR(leans(s, ch, 67), 0.25);
    synth_key_press(s, ch, 64, 0.75f);
    synth_note_off(s, ch, 67, 0); synth_note_off(s, ch, 60, 0); synth_render(s, L, R, 9600);
    synth_played p;
    synth_played_read(s, &p); NEAR(p.press, 0.75);
    synth_control(s, way == 1 ? ch : 0, 64, 127); synth_note_off(s, ch, 64, 0);          /* (the pedal keeps the note as it was) */
    synth_key_press(s, ch, 64, 0);
    synth_render(s, L, R, 9600); NEAR(leans(s, ch, 64), 0.75);
    synth_note_on(s, ch, 64, 1);
    synth_render(s, L, R, 9600); NEAR(newest(s)->touch[T_PRESS], 0);                     /* (struck again, it is as a new one) */
    synth_key_press(s, ch, 64, 1); synth_render(s, L, R, 9600); NEAR(newest(s)->touch[T_PRESS], 1);
    synth_control(s, ch, 121, 0); synth_render(s, L, R, 9600); NEAR(newest(s)->touch[T_PRESS], 0);
    synth_free(s);
  }
  for (int mode = 1; mode <= 2; mode++) {          /* one note at a time: a key that waits is heard when it comes back */
    synth *s = bare(48000);
    synth_set(s, SYNTH_PLAY_NOTES, (float)mode);
    synth_note_on(s, 0, 60, 1); synth_key_press(s, 0, 60, 0.75f); synth_render(s, L, R, 9600);
    synth_note_on(s, 0, 67, 1); synth_render(s, L, R, 9600); NEAR(newest(s)->touch[T_PRESS], 0);
    synth_key_press(s, 0, 67, 0.25f); synth_key_press(s, 0, 60, 0.5f);
    synth_render(s, L, R, 9600); NEAR(newest(s)->touch[T_PRESS], 0.25);
    synth_note_off(s, 0, 67, 0); synth_render(s, L, R, 9600); NEAR(newest(s)->touch[T_PRESS], 0.5);
    synth_note_on(s, 0, 67, 1); synth_control(s, 0, 121, 0); synth_note_off(s, 0, 67, 0);
    synth_render(s, L, R, 9600); NEAR(newest(s)->touch[T_PRESS], 0);
    synth_free(s);
  }
  ok(right, "a key that tells how hard it is held moves its own note, and nobody else's");
}

/* ---- 9 ---- */
static void cuts(void)
{
  enum { LONG = 144000 };
  static float was[2][LONG], is[2][LONG];
  int same = 1, sane = 1;
  for (int t = 0; t < 3; t++) {
    synth *s = bare(48000);
    synth_set(s, SYNTH_OSC2_LEVEL, -3); synth_set(s, SYNTH_FILTER1_TYPE, SYNTH_FILTER1_TYPE_LOW_24); synth_set(s, SYNTH_FILTER1_KEYS, 100); synth_set(s, SYNTH_AMP_SUSTAIN, 50); synth_set(s, SYNTH_AMP_STRIKE, 90);
    synth_route_set(s, 0, (synth_route){ SYNTH_FROM_LFO1, SYNTH_FROM_NONE, SYNTH_TO_VOICE_LEVEL, 1, 1, 60 });
    synth_route_set(s, 1, (synth_route){ SYNTH_FROM_STRIKE, SYNTH_FROM_NONE, SYNTH_TO_FILTER1_CUTOFF, 1, 1, 3 });
    synth_route_set(s, 2, (synth_route){ SYNTH_FROM_KEY, SYNTH_FROM_NONE, SYNTH_TO_VOICE_PAN, 2, 1, 90 });
    synth_route_set(s, 3, (synth_route){ SYNTH_FROM_DICE, SYNTH_FROM_NONE, SYNTH_TO_OSC2_PITCH, 2, 1, 1 });
    synth_route_set(s, 4, (synth_route){ SYNTH_FROM_PRESS, SYNTH_FROM_NONE, SYNTH_TO_OSC1_PITCH, 1, 1, 0.5f });
    dice = 91;
    int key[16] = { 0 };
    uint32_t cut = 7;
    for (int at = 0; at < LONG;) {
      int until = at + 1 + (int)(toss() * toss() * 1500);
      if (until > LONG) until = LONG;
      const int ch = 1 + (int)(toss() * 5), what = (int)(toss() * 12);
      if (what < 5) { if (key[ch]) synth_note_off(s, ch, key[ch], 0.4f); key[ch] = 36 + (int)(toss() * 40); synth_note_on(s, ch, key[ch], (float)toss()); }
      else if (what < 8 && key[ch]) { synth_note_off(s, ch, key[ch], 0.4f); key[ch] = 0; }
      else if (what == 8) synth_set(s, SYNTH_PLAY_NOTES, (float)(int)(toss() * 3));
      else if (what == 9) synth_set(s, SYNTH_PLAY_GLIDE, (float)(toss() < 0.3 ? 0.001 : 0.3 * toss()));
      else if (what == 10) synth_set(s, SYNTH_PLAY_GLIDES, (float)(toss() < 0.5));
      else synth_control(s, 0, 64, toss() < 0.5 ? 127 : 0);
      if (key[ch]) synth_key_press(s, ch, key[ch], (float)toss());
      while (at < until) {
        int n = until - at;
        if (t) { cut = cut * 1664525u + 1013904223u; const int c = 1 + (int)((cut >> 8) % (t == 1 ? 97u : 3u)); if (c < n) n = c; }
        synth_render(s, is[0] + at, is[1] + at, n);
        at += n;
      }
    }
    synth_free(s);
    if (!t) memcpy(was, is, sizeof was); else if (memcmp(was, is, sizeof was)) same = 0;
  }
  for (int i = 0; i < LONG; i++) if (!sm_sane(was[0][i]) || !sm_sane(was[1][i])) sane = 0;
  ok(same && sane, "notes tied, taken over and glided to, with modes and pedals changed among them: the same to the last bit wherever it is cut");
}

/* ---- 11 ---- */
static void ends(void)
{
  int right = 1;
  for (int way = 0; way < 8; way++) for (int mode = 1; mode <= 2; mode++) {
    synth *s = bare(48000);
    synth_set(s, SYNTH_AMP_RELEASE, 0.01f);
    if (way) synth_set(s, SYNTH_PLAY_NOTES, (float)mode);
    for (int i = 0; i < 4; i++) { synth_note_on(s, 1 + i, 50 + 3 * i, 1); synth_render(s, L, R, 1000); }
    switch (way) {
    case 0:                                          /* a chord, then the mode, then all fingers go: the last first */
      synth_set(s, SYNTH_PLAY_NOTES, (float)mode); synth_render(s, L, R, 1000);
      for (int i = 3; i >= 0; i--) { synth_note_off(s, 1 + i, 50 + 3 * i, 0); SAY(going(s) <= 1 || i == 0 || newest(s)->state != V_HELD); synth_render(s, L, R, 1000); }
      break;
    case 1: synth_control(s, 0, 120, 0); break;      /* all sound off, */
    case 2: synth_control(s, 0, 123, 0); break;      /* all notes off, */
    case 3: synth_midi(s, 0xFF, 0, 0); break;        /* and a hand that is gone */
    case 4: synth_control(s, 0, 101, 0); synth_control(s, 0, 100, 6); synth_control(s, 0, 6, 15); break;     /* it says anew which channels are fingers */
    case 5: synth_hush(s); break;
    case 6:                                          /* a chord, the mode, and one key more: that one alone */
      synth_set(s, SYNTH_PLAY_NOTES, 0); synth_note_on(s, 6, 90, 1); synth_note_on(s, 7, 91, 1); synth_render(s, L, R, 1000); SAY(going(s) == 3);
      synth_set(s, SYNTH_PLAY_NOTES, (float)mode); synth_note_on(s, 8, 92, 1); SAY(going(s) == 1 && newest(s)->key == 92);
      for (int i = 0; i < 4; i++) synth_note_off(s, 1 + i, 50 + 3 * i, 0);
      for (int i = 0; i < 3; i++) synth_note_off(s, 6 + i, 90 + i, 0);
      break;
    default:                                         /* the mode goes back to many while keys wait */
      synth_set(s, SYNTH_PLAY_NOTES, 0); synth_render(s, L, R, 1000); SAY(going(s) == 1);
      for (int i = 0; i < 4; i++) synth_note_off(s, 1 + i, 50 + 3 * i, 0);
    }
    synth_render(s, L, R, 24000);
    SAY(!going(s));
    /* and nothing waits: one key struck and let go leaves silence */
    synth_note_on(s, 9, 70, 1); synth_render(s, L, R, 1000); SAY(going(s) == 1 && newest(s)->key == 70);
    synth_note_off(s, 9, 70, 0); synth_render(s, L, R, 24000); SAY(!going(s));
    synth_free(s);
  }
  /* more keys than are remembered: the 32 struck last are */
  {
    synth *s = bare(48000);
    synth_set(s, SYNTH_PLAY_NOTES, SYNTH_PLAY_NOTES_ONE);
    for (int i = 0; i < 40; i++) { synth_note_on(s, 1 + i % 15, 30 + i, 1); synth_render(s, L, R, 100); }
    for (int i = 39; i > 8; i--) { synth_note_off(s, 1 + i % 15, 30 + i, 0); SAY(going(s) == 1 && newest(s)->key == 29 + i); synth_render(s, L, R, 100); }
    synth_note_off(s, 1 + 8 % 15, 38, 0); SAY(newest(s)->state == V_FREED);
    synth_free(s);
  }
  /* one hand goes while another holds a key: that one comes back */
  synth *s = bare(48000);
  synth_set(s, SYNTH_PLAY_NOTES, SYNTH_PLAY_NOTES_ONE);
  synth_midi_from(s, 1, 0x91, 40, 100); synth_midi_from(s, 2, 0x91, 60, 100); synth_render(s, L, R, 1000);
  SAY(newest(s)->key == 60);
  synth_midi_from(s, 2, 0xFF, 0, 0); synth_render(s, L, R, 1000);
  SAY(going(s) == 1 && newest(s)->key == 40 && newest(s)->state == V_HELD);
  synth_free(s);
  ok(right, "a chord whose mode changes, all sound or notes off, a hand that goes: nothing is left sounding, and no key waits");
}

int main(void)
{
  (void)dB;
  nothing(); law(); beginnings(); by_hand(); tied(); curves(); anew(); clicks(); fingers(); keys_that_press(); cuts(); ends();
  printf(fails ? "linetest: %d FAILED\n" : "linetest: all passed\n", fails);
  return fails != 0;
}
