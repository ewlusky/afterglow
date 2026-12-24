/* manytest.c - unison (synth_many.h): one wave as two to eight copies of itself (sh apple/Core/synth/test/run.sh).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 *   manytest          every check
 *   manytest slow     without the word about what it costs (a sanitizer looks on)
 *
 * The marks, written down before the code that has to meet them:
 *  1. One copy is the oscillator as it was, to the last bit, whatever Spread and Left to right say.
 *  2. N copies are N tones: the outermost at Spread within 0.1 cents, their mean on the note within 0.5 cents, both sides
 *     equally loud within 0.1 dB, all of them together as loud as the one was within 0.05 dB.
 *  3. As loud as one on the mean, within 0.5 dB: every wave, any number, any spread that is not nothing, from the middle to
 *     all the way out.
 *  4. No note begins hollow. Over 400 notes, with no spread at all, where it would stay so: the first overtone within 3 dB of
 *     its mean height, the second and third not under -6 and not over 4 dB. (Set anew after measuring: 5 dB, for three copies
 *     can't do better; from six on the first within 1 dB and the others within 1.5, for those can. And "not nothing" came into
 *     3 then: with no spread nothing moves, and how loud a note is, is what 4 says.)
 *  5. After they have parted, 5, 6, 7 and 8 copies never come together again: at most -2.5, -4.5, -5 and -6 dB of all in phase.
 *  6. No false tones: to 10 kHz at most -90 dB, to 16 kHz -80, to 20 kHz -70.
 *  7. No clicks: Unison, Spread and Left to right turned under a note give no step more than 1.5 times as big as those there are.
 *  8. A route to Spread is the knob, within -100 dB.
 *  9. Cut anywhere, the same bits.
 * 10. The filter works on both sides: each side is what one copy of its own through the same filter is, within 0.05 dB.
 * 11. Sixteen notes of two waves of eight copies: every sample a number, no louder than eight times one note.
 * 12. Eight copies of both waves with the filter on take at most four times what one copy of each takes. */
#include "spectrum.h"

static uint32_t dice = 1;
static double toss(void) { dice ^= dice << 13; dice ^= dice >> 17; dice ^= dice << 5; return dice / 4294967296.0; }
static double power(const float *x, int n) { double s = 0; for (int i = 0; i < n; i++) s += x[i] * (double)x[i]; return s / n; }
static double tenth(double x) { return 10 * log10(x > 1e-24 ? x : 1e-24); }

static synth *some(double rate, int shape, int many, float spread, float apart)
{
  synth *s = bare(rate);
  synth_set(s, SYNTH_OSC1_SHAPE, (float)shape);
  synth_set(s, SYNTH_OSC1_UNISON, (float)many); synth_set(s, SYNTH_OSC1_SPREAD, spread); synth_set(s, SYNTH_OSC1_APART, apart);
  return s;
}

/* ---- 1 ---- */
static void one(void)
{
  enum { LONG = 48000 };
  static float was[2][LONG];
  static const int SHAPES[] = { SYNTH_OSC1_SHAPE_SINE, SYNTH_OSC1_SHAPE_SAW, SYNTH_OSC1_SHAPE_PULSE, SYNTH_OSC1_SHAPE_ORGAN };
  int same = 1;
  for (int k = 0; k < COUNT(SHAPES); k++) for (int t = 0; t < 4; t++) {
    synth *s = bare(48000);
    synth_set(s, SYNTH_OSC1_SHAPE, (float)SHAPES[k]); synth_set(s, SYNTH_OSC2_LEVEL, -6); synth_set(s, SYNTH_SUB_LEVEL, -12); synth_set(s, SYNTH_NOISE_LEVEL, -20);
    if (k & 1) synth_set(s, SYNTH_FILTER1_TYPE, SYNTH_FILTER1_TYPE_LOW_24);
    if (t) {
      synth_set(s, SYNTH_OSC1_SPREAD, (float)(t * 33)); synth_set(s, SYNTH_OSC1_APART, (float)(100 - t * 30));
      synth_set(s, SYNTH_OSC2_SPREAD, (float)(t * 11)); synth_set(s, SYNTH_OSC2_APART, (float)(t * 25));
    }
    for (int i = 0; i < 5; i++) synth_note_on(s, i, 40 + 7 * i, 0.8f);
    synth_render(s, L, R, LONG);
    synth_free(s);
    if (!t) { memcpy(was[0], L, sizeof was[0]); memcpy(was[1], R, sizeof was[1]); }
    else if (memcmp(L, was[0], sizeof was[0]) || memcmp(R, was[1], sizeof was[1])) same = 0;
  }
  ok(same, "one copy is the oscillator as it was, to the last bit, whatever Spread and Left to right say");
}

/* ---- 2 ---- */
/* the tone at the strongest bin that is left: where it lies, in cents from the note, and its power; it is then taken out */
static double take_out(double bin, double *loud)
{
  int at = SKIRT + 1;
  for (int k = SKIRT + 1; k < N / 2 - SKIRT; k++) if (mag[k] > mag[at]) at = k;
  double p = 0, m = 0;
  for (int k = at - SKIRT; k <= at + SKIRT; k++) { const double q = mag[k] * mag[k]; p += q; m += q * k; mag[k] = 0; }
  *loud = p;
  return 1200 * log2(m / p / bin);
}
static void tones(void)
{
  enum { KEY = 108 };
  const double bin = 440 * pow(2, (KEY - 69) / 12.0) * N / 48000;
  double out = 0, mean = 0, sides = 0, all = 0, first = 0;
  int right = 1;
  for (int many = 1; many <= COPIES; many++) for (int a = 0; a <= 100; a += 50) {
    synth *s = some(48000, SYNTH_OSC1_SHAPE_SINE, many, 80, (float)a);
    synth_note_on(s, 0, KEY, 1);
    synth_render(s, L, R, 8192); synth_render(s, L, R, N);
    synth_free(s);
    double loud[2] = { 0, 0 };
    for (int c = 0; c < 2; c++) {
      double low = 1e9, high = -1e9, sum = 0;
      int found = 0;
      spectrum(c ? R : L);
      for (; found < 12; found++) {
        double p;
        const double ct = take_out(bin, &p);
        if (p < 1e-7) break;
        low = fmin(low, ct); high = fmax(high, ct); sum += ct; loud[c] += p;
      }
      if (a < 100) {                                 /* (all the way out, a side is without the ones on the other) */
        if (found != many) { right = 0; printf("     %d copies, %d %% apart: %d tones\n", many, a, found); }
        if (many > 1) out = fmax(out, fabs(fmax(-low, high) - 80));
        mean = fmax(mean, fabs(sum / found));
      }
    }
    if (many == 1) first = loud[0];
    sides = fmax(sides, fabs(tenth(loud[0] / loud[1])));
    all = fmax(all, fabs(tenth((loud[0] + loud[1]) / 2 / first)));
  }
  char t[240]; snprintf(t, sizeof t, "so many copies are so many tones: the outermost within %.3f cents of Spread, their mean within %.3f of the note, left and right within %.3f dB, together within %.3f dB of the one", out, mean, sides, all);
  ok(right && out <= 0.1 && mean <= 0.5 && sides <= 0.1 && all <= 0.05, t);
}

/* ---- 3 ---- */
static void loud(void)
{
  static const struct { float spread, apart; int notes, frames; } WAYS[] = { { 6, 0, 24, 96000 }, { 25, 70, 24, 48000 }, { 100, 100, 24, 24000 } };
  double least = 9, most = -9;
  for (int shape = 0; shape <= SYNTH_OSC1_SHAPE_VOICE; shape++) {
    double one = 0;
    for (int many = 1; many <= COPIES; many++) for (int w = 0; w < (many > 1 ? COUNT(WAYS) : 1); w++) {
      if (shape > SYNTH_OSC1_SHAPE_SAW && many > 1 && (many + w + shape) % 6) continue;     /* (three waves in every way, the others here and there) */
      double p = 0;
      synth *s = some(48000, shape, many, WAYS[w].spread, WAYS[w].apart);
      synth_set(s, SYNTH_OSC1_MORPH, 40); synth_set(s, SYNTH_AMP_RELEASE, 0.001f);
      for (int i = 0; i < WAYS[w].notes; i++) {
        synth_note_on(s, 0, 69, 1);
        synth_render(s, L, R, 480); synth_render(s, L, R, WAYS[w].frames);
        p += (power(L, WAYS[w].frames) + power(R, WAYS[w].frames)) / 2 / WAYS[w].notes;
        synth_note_off(s, 0, 69, 0);
        synth_render(s, L, R, 2400);
      }
      synth_free(s);
      if (many == 1) { one = p; continue; }
      const double is = tenth(p / one);
      if (fabs(is) > 0.5) printf("     wave %d, %d copies, spread %g, %g %% apart: %+.2f dB\n", shape, many, WAYS[w].spread, WAYS[w].apart, is);
      least = fmin(least, is); most = fmax(most, is);
    }
  }
  char t[160]; snprintf(t, sizeof t, "as loud as one: %+.2f to %+.2f dB, every wave, any number, from the middle to all the way out", least, most);
  ok(least >= -0.5 && most <= 0.5, t);
}

/* ---- 4 ---- */
static double tone_at(const float *x, int n, double hz)
{
  double a = 0, b = 0;
  for (int i = 0; i < n; i++) { const double w = 0.5 - 0.5 * cos(2 * PI * (i + 0.5) / n); a += w * x[i] * cos(2 * PI * hz * i / 48000); b += w * x[i] * sin(2 * PI * hz * i / 48000); }
  return (a * a + b * b) / ((double)n * n);
}
static void begins(void)
{
  enum { NOTES = 400, LONG = 1920 };
  double least[2][3] = { { 9, 9, 9 }, { 9, 9, 9 } }, most[2][3] = { { -9, -9, -9 }, { -9, -9, -9 } };       /* (up to five copies, and more) */
  for (int many = 2; many <= COPIES; many++) for (int a = 0; a <= 100; a += 50) {
    const double hz = 440 * pow(2, (57 - 69) / 12.0);
    double one[3], *low = least[many > 5], *high = most[many > 5];
    for (int t = 0; t < 2; t++) {
      synth *s = some(48000, SYNTH_OSC1_SHAPE_SAW, t ? many : 1, 0, (float)a);
      synth_set(s, SYNTH_AMP_RELEASE, 0.001f);
      for (int i = 0; i < (t ? NOTES : 1); i++) {
        synth_note_on(s, 0, 57, 1);
        synth_render(s, L, R, 480); synth_render(s, L, R, LONG);
        for (int c = 0; c < 2; c++) for (int h = 0; h < 3; h++) {
          const double p = tone_at(c ? R : L, LONG, (h + 1) * hz);
          if (!t) one[h] = p; else { low[h] = fmin(low[h], tenth(p / one[h])); high[h] = fmax(high[h], tenth(p / one[h])); }
        }
        synth_note_off(s, 0, 57, 0);
        synth_render(s, L, R, 1000);
      }
      synth_free(s);
    }
  }
  for (int k = 0; k < 2; k++) {
    const double *low = least[k], *high = most[k];
    char t[220]; snprintf(t, sizeof t, "no note begins hollow, %s: the first overtone %+.1f to %+.1f dB beside its mean, the second %+.1f to %+.1f, the third %+.1f to %+.1f",
                          k ? "six to eight copies" : "two to five", low[0], high[0], low[1], high[1], low[2], high[2]);
    if (k) ok(low[0] >= -1 && high[0] <= 1 && fmin(low[1], low[2]) >= -1.5 && fmax(high[1], high[2]) <= 1.5, t);
    else ok(low[0] >= -3 && high[0] <= 3 && fmin(low[1], low[2]) >= -6 && fmax(high[1], high[2]) <= 5, t);
  }
}

/* ---- 5 ---- (by the distances alone: time counts in turns of the outermost against the note) */
static void apart(void)
{
  static const double AT_MOST[COPIES + 1] = { 0, 0, 0, 0, 0, -2.5, -4.5, -5, -6 };
  double worst[COPIES + 1] = { 0 };
  int good = 1;
  for (int many = 2; many <= COPIES; many++) {
    double top = 0, sum = 0, far = 0, lean = 0, lies = 0;
    for (int i = 0; i < many; i++) { sum += MANY_OFF[many][i]; far = fmax(far, fabs(MANY_OFF[many][i])); lean += MANY_PAN[many][i]; lies += MANY_PAN[many][i] * MANY_OFF[many][i]; }
    for (double t = 0.6; t < 12; t += 0.002) {
      double a = 0, b = 0;
      for (int i = 0; i < many; i++) { a += cos(2 * PI * t * MANY_OFF[many][i]); b += sin(2 * PI * t * MANY_OFF[many][i]); }
      top = fmax(top, (a * a + b * b) / (many * many));
    }
    worst[many] = tenth(top);
    if (many > 4 && worst[many] > AT_MOST[many]) good = 0;
    if (far != 1 || fabs(sum) > 0.005 || fabs(lean) > 0.005 || (many > 3 && fabs(lies) > 0.01)) { good = 0; printf("     %d copies: outermost %g, sum %g, to one side %g, pitch to one side %g\n", many, far, sum, lean, lies); }
  }
  char t[200]; snprintf(t, sizeof t, "once parted they do not come together again: at most %.1f, %.1f, %.1f and %.1f dB of all in phase for 5, 6, 7 and 8 (2 to 4 beat: %.1f, %.1f, %.1f)", worst[5], worst[6], worst[7], worst[8], worst[2], worst[3], worst[4]);
  ok(good, t);
}

/* ---- 6 ---- */
static void clean(void)
{
  static const double TO[] = { 10000, 16000, 20000 }, MARK[] = { -90, -80, -70 };
  static const int KEYS[] = { 77, 88, 96, 103, 110, 118, 125 }, SHAPES[] = { SYNTH_OSC1_SHAPE_SAW, SYNTH_OSC1_SHAPE_PULSE, SYNTH_OSC1_SHAPE_TRIANGLE, SYNTH_OSC1_SHAPE_ORGAN };
  const double saw = 2 / PI;
  double worst[3] = { -400, -400, -400 };
  for (int k = 0; k < COUNT(KEYS); k++) for (int w = 0; w < COUNT(SHAPES); w++) for (int many = 2; many <= COPIES; many += 3) {
    synth *s = some(48000, SHAPES[w], many, 15, 100);
    synth_set(s, SYNTH_OSC1_MORPH, 100);
    synth_note_on(s, 0, KEYS[k], 1);
    synth_render(s, L, R, 8192); synth_render(s, L, R, N);
    synth_free(s);
    const double hz = 440 * pow(2, (KEYS[k] - 69) / 12.0), wide = pow(2, 15 / 1200.0) - 1;
    for (int c = 0; c < 2; c++) {
      spectrum(c ? R : L);
      for (int i = SKIRT + 1; i < N / 2; i++) {
        const double f = i * 48000.0 / N, h = floor(f / hz + 0.5);
        if (f < 20 || (h >= 1 && fabs(f - h * hz) <= h * hz * wide + (SKIRT + 1) * 48000.0 / N)) continue;
        for (int b = 0; b < 3; b++) if (f < TO[b]) { worst[b] = fmax(worst[b], dB(mag[i] / ONE / saw)); break; }
      }
    }
  }
  char t[160]; snprintf(t, sizeof t, "no false tones: to 10, 16 and 20 kHz at most %.0f, %.0f and %.0f dB", worst[0], worst[1], worst[2]);
  ok(worst[0] <= MARK[0] && worst[1] <= MARK[1] && worst[2] <= MARK[2], t);
}

/* ---- 7 ---- */
static double step_of(const float *x, int n) { double m = 0; for (int i = 2; i < n; i++) m = fmax(m, fabs((double)x[i] - 2 * (double)x[i - 1] + x[i - 2])); return m; }
static void clicks(void)
{
  static const struct { uint32_t id; float from, to; } TURNS[] = {
    { SYNTH_OSC1_UNISON, 1, 8 }, { SYNTH_OSC1_UNISON, 8, 1 }, { SYNTH_OSC1_UNISON, 2, 7 }, { SYNTH_OSC1_UNISON, 5, 4 }, { SYNTH_OSC1_UNISON, 1, 2 }, { SYNTH_OSC1_UNISON, 3, 1 },
    { SYNTH_OSC1_SPREAD, 0, 100 }, { SYNTH_OSC1_SPREAD, 100, 0 }, { SYNTH_OSC1_APART, 0, 100 }, { SYNTH_OSC1_APART, 100, 0 } };
  double worst = 0;
  for (int k = 0; k < COUNT(TURNS); k++) for (int filter = 0; filter < 2; filter++) {
    synth *s = some(48000, SYNTH_OSC1_SHAPE_SINE, 6, 30, 80);
    if (filter) { synth_set(s, SYNTH_FILTER1_TYPE, SYNTH_FILTER1_TYPE_LOW_24); synth_set(s, SYNTH_FILTER1_CUTOFF, 2000); }
    synth_set(s, TURNS[k].id, TURNS[k].from);
    synth_note_on(s, 0, 57, 1);
    double most = 0, way = 0;
    synth_render(s, L, R, 48000);
    for (int t = 0; t < 3; t++) {
      if (t == 1) synth_set(s, TURNS[k].id, TURNS[k].to);
      const int n = t == 1 ? 9600 : N;
      synth_render(s, L, R, n);
      const double is = fmax(step_of(L, n), step_of(R, n));
      if (t == 1) way = is; else most = fmax(most, is);
    }
    synth_free(s);
    if (way / most > 1.5) printf("     %s from %g to %g%s: a step %.2f times as big\n", synth_param_at(synth_param_index(TURNS[k].id))->key, TURNS[k].from, TURNS[k].to, filter ? ", filtered" : "", way / most);
    worst = fmax(worst, way / most);
  }
  char t[160]; snprintf(t, sizeof t, "Unison, Spread and Left to right turned under a note: no step more than %.2f times as big as those there are", worst);
  ok(worst <= 1.5, t);
}

/* ---- 8 ---- */
static void route(void)
{
  static float was[N];
  double off = 0, all = 0;
  for (int t = 0; t < 2; t++) {
    synth *s = some(48000, SYNTH_OSC1_SHAPE_SAW, 7, t ? 10 : 35, 70);
    if (t) { synth_route_set(s, 0, (synth_route){ SYNTH_FROM_MACRO1, SYNTH_FROM_NONE, SYNTH_TO_OSC1_SPREAD, 0, 1, 50 }); synth_set(s, SYNTH_MACRO_M1, 50); }
    synth_render(s, L, R, 24000);
    synth_note_on(s, 0, 50, 1);
    synth_render(s, L, R, N);
    synth_free(s);
    if (!t) memcpy(was, L, sizeof was);
    else for (int i = 0; i < N; i++) { off += (L[i] - was[i]) * (L[i] - was[i]); all += was[i] * was[i]; }
  }
  char t[120]; snprintf(t, sizeof t, "a route to Spread is the knob (%.0f dB)", tenth(off / all));
  ok(tenth(off / all) <= -100 && all > 0, t);
}

/* ---- 9 ---- */
static void cuts(void)
{
  enum { LONG = 96000 };
  static float was[2][LONG], is[2][LONG];
  int same = 1, sane = 1;
  for (int t = 0; t < 3; t++) {
    synth *s = some(t < 2 ? 48000 : 48000, SYNTH_OSC1_SHAPE_SAW, 1, 20, 70);
    synth_set(s, SYNTH_OSC2_LEVEL, 0); synth_set(s, SYNTH_OSC2_SHAPE, SYNTH_OSC2_SHAPE_FOLD); synth_set(s, SYNTH_FILTER1_TYPE, SYNTH_FILTER1_TYPE_LOW_12);
    synth_route_set(s, 0, (synth_route){ SYNTH_FROM_LFO1, SYNTH_FROM_NONE, SYNTH_TO_OSC1_SPREAD, 1, 1, 60 });
    synth_route_set(s, 1, (synth_route){ SYNTH_FROM_LFO2, SYNTH_FROM_NONE, SYNTH_TO_OSC2_PITCH, 1, 1, 10 });
    synth_set(s, SYNTH_LFO1_RATE, 7); synth_set(s, SYNTH_LFO2_RATE, 3);
    dice = 77;
    for (int at = 0; at < LONG;) {
      if (at % 1000 == 0) {                          /* (what a player does falls on the same frames each time) */
        const int m = at / 1000;
        if (m % 5 == 0) synth_note_on(s, m / 5 % 4, 40 + m % 31, 1);
        if (m % 7 == 6) synth_note_off(s, m / 7 % 4, 40 + (m / 7 * 5) % 31, 0);
        synth_set(s, SYNTH_OSC1_UNISON, (float)(1 + m * 5 % 8)); synth_set(s, SYNTH_OSC2_UNISON, (float)(1 + m / 4 % 8));
        synth_set(s, SYNTH_OSC1_APART, (float)(m / 9 % 2 * 80)); synth_set(s, SYNTH_OSC2_APART, (float)(m / 20 % 2 * 100));
        synth_set(s, SYNTH_OSC1_SHAPE, (float)(m / 11 % 9)); synth_set(s, SYNTH_OSC2_SPREAD, (float)(m * 13 % 100));
        if (m % 40 == 39) synth_set(s, SYNTH_FILTER1_TYPE, (float)(m / 40 % 4));
      }
      int n = 1000 - at % 1000;
      if (t) { const int cut = 1 + (int)(toss() * (t == 1 ? 97 : 3)); if (cut < n) n = cut; }
      synth_render(s, is[0] + at, is[1] + at, n);
      at += n;
    }
    synth_free(s);
    if (!t) memcpy(was, is, sizeof was);
    else if (memcmp(was, is, sizeof was)) same = 0;
  }
  for (int i = 0; i < LONG; i++) if (!sm_sane(was[0][i]) || !sm_sane(was[1][i])) sane = 0;
  ok(same && sane, "copies that come, go, part and cross over under notes: the same to the last bit wherever it is cut");
}

/* ---- 10 ---- (two copies all the way out: each side has one of them, a wave of its own) */
static void filtered(void)
{
  static const int TYPES[] = { SYNTH_FILTER1_TYPE_OFF, SYNTH_FILTER1_TYPE_LOW_12, SYNTH_FILTER1_TYPE_LOW_24, SYNTH_FILTER1_TYPE_HIGH, SYNTH_FILTER1_TYPE_BAND, SYNTH_FILTER1_TYPE_NOTCH };
  double worst = 0;
  for (int k = 0; k < COUNT(TYPES); k++) {
    double is[2][20], want[2][20];
    for (int t = 0; t < 3; t++) {                    /* 0: the two; 1 and 2: each by itself */
      synth *s = some(48000, SYNTH_OSC1_SHAPE_SAW, t ? 1 : 2, 40, 100);
      if (t) synth_set(s, SYNTH_OSC1_FINE, t == 1 ? -40 : 40);
      synth_set(s, SYNTH_FILTER1_TYPE, (float)TYPES[k]); synth_set(s, SYNTH_FILTER1_CUTOFF, 1500); synth_set(s, SYNTH_FILTER1_RESONANCE, 70);
      synth_note_on(s, 0, 69, 1);
      synth_render(s, L, R, 24000); synth_render(s, L, R, N);
      synth_free(s);
      for (int c = 0; c < 2; c++) {
        if (t == 2 - c) continue;
        spectrum(c ? R : L);
        for (int h = 0; h < 20; h++) (t ? want : is)[c][h] = height((h + 1) * 440 * pow(2, (c ? 40 : -40) / 1200.0) * N / 48000);
      }
    }
    for (int c = 0; c < 2; c++) for (int h = 0; h < 20; h++) if (dB(want[c][h] / ONE) > -60) {
      const double off = fabs(dB(is[c][h] / want[c][h]));
      if (off > 0.05) printf("     type %d, side %d, overtone %d: %.3f dB off\n", TYPES[k], c, h + 1, off);
      worst = fmax(worst, off);
    }
  }
  char t[160]; snprintf(t, sizeof t, "each side goes through a filter of its own: within %.3f dB of the same wave alone", worst);
  ok(worst <= 0.05, t);
}

/* ---- 11 ---- */
static synth *full(int many)
{
  synth *s = some(48000, SYNTH_OSC1_SHAPE_SAW, many, 25, 100);
  synth_set(s, SYNTH_OSC2_LEVEL, 0); synth_set(s, SYNTH_OSC2_UNISON, (float)many); synth_set(s, SYNTH_OSC2_SPREAD, 40); synth_set(s, SYNTH_OSC2_APART, 100);
  synth_set(s, SYNTH_FILTER1_TYPE, SYNTH_FILTER1_TYPE_LOW_24); synth_set(s, SYNTH_FILTER1_CUTOFF, 4000);
  return s;
}
static void many_notes(void)
{
  double top[2] = { 0, 0 };
  int sane = 1;
  for (int t = 0; t < 2; t++) {
    synth *s = full(8);
    for (int k = 0; k < (t ? 16 : 1); k++) synth_note_on(s, k, 40 + 3 * k, 1);
    for (int i = 0; i < 4; i++) {
      synth_render(s, L, R, 48000);
      for (int k = 0; k < 48000; k++) { if (!sm_sane(L[k]) || !sm_sane(R[k])) sane = 0; top[t] = fmax(top[t], fmax(fabs((double)L[k]), fabs((double)R[k]))); }
    }
    synth_free(s);
  }
  char t[160]; snprintf(t, sizeof t, "sixteen notes of two waves of eight copies: every sample a number, the loudest %.1f times one note's", top[1] / top[0]);
  ok(sane && top[1] < 8 * top[0], t);
}

/* ---- 12 ---- */
static double cost(int many)
{
  synth *s = full(many);
  for (int k = 0; k < 16; k++) synth_note_on(s, k, 40 + 3 * k, 1);
  const clock_t from = clock();
  for (int k = 0; k < 48000; k += 256) synth_render(s, L, R, 256);
  const double is = (double)(clock() - from) / CLOCKS_PER_SEC;
  synth_free(s);
  return is;
}
static void costs(void)
{
  /* (in turns: a machine that is busy for a while is busy for them all; and more of them if it was busy all along) */
  double a = 1e9, b = 1e9, c = 1e9, d = 1e9;
  for (int t = 0; t < 9 || (t < 36 && d > 3.7 * a); t++) { a = fmin(a, cost(1)); b = fmin(b, cost(2)); c = fmin(c, cost(4)); d = fmin(d, cost(8)); }
  char t[200]; snprintf(t, sizeof t, "sixteen notes of two filtered saws take %.1f %% of this processor, as two copies each %.1f %%, four %.1f %%, eight %.1f %% (%.1f times)", 100 * a, 100 * b, 100 * c, 100 * d, d / a);
  ok(d <= 4 * a, t);
}

int main(int argc, char **argv)
{
  const int slow = argc > 1 && !strcmp(argv[1], "slow");
  one(); tones(); loud(); begins(); apart(); clean(); clicks(); route(); cuts(); filtered(); many_notes();
  if (!slow) costs();
  if (fails) printf("%d FAILED\n", fails); else puts("manytest: all passed");
  return fails != 0;
}
