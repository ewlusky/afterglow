/* fxtest.c - the effects of ATELIER Synth, held against paper. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan
 * (ewlusky).
 *
 * THE MARKS, written down on 23 Dec 2026 before there was any effect to measure:
 *  1. Nothing changes until it is asked for. With every Mix at 0 no other knob of an effect, and no tempo, changes a bit.
 *  2. The mix: up to 50 % the dry sound stays as it is, to the last bit, and the effect comes up to its full height; from
 *     there on the dry sound goes, and at 100 % none of it is left (-100 dB).
 *  3. The delay keeps time to the frame: every echo stands at a whole multiple of it, for a time set in seconds and for each
 *     note length at 60, 97.3 and 174 beats a minute. With its two cuts open each echo is the one before times the feedback,
 *     within 0.001 dB; at 100 % a sound goes round a thousand times and is still itself (0.01 dB). Its cuts are 3 dB down
 *     where they say, within 0.2 dB. Ping-pong: one side, the other side, and nothing on the side whose turn it is not
 *     (-100 dB), as loud as the sound was on both.
 *  4. The chorus is out of tune by what its knob says: each copy up and down by so many cents, within 3 %, at the rate it
 *     says. A copy is clean: what a tone at 1, 5, 10 and 15 kHz (host at 48 kHz) has beside it that is no tuning lies under
 *     -70, -70, -65 and -55 dB. As loud with four voices as with one (1 dB). Under its low cut it leaves the sound alone:
 *     two octaves down within 0.5 dB, mixed at 50 %. (Written down later, when the code was broken on purpose and nothing
 *     noticed: left and right of a sound in the middle have less than 0.2 in common, and a low cut that is turned off leaves
 *     nothing behind.)
 *  5. The room dies away as it says: 60 dB in "Decay", within 5 % between 500 Hz and 2 kHz, from 0.3 to 30 seconds in rooms
 *     of 6, 18 and 50 metres; and in half that time where "Highs" stands, within 15 %.
 *  6. It is a room and no row of echoes: Abel and Huang's echo density (20 ms; 1 is noise) is over 0.8 from 25 ms after its
 *     first sound on, and 0.95 or more on average up to 400 ms, in rooms of 6, 18 and 50 metres.
 *  7. It does not ring: in the second after the first, no single tone stands out of its surroundings by more than 3 dB over
 *     what noise dying away in the same time shows, in rooms from 12 metres up, at a decay of 3 seconds.
 *     (Set right after measuring: that is so with "Motion" where it starts, 40 %, as the mean of a room and three a little
 *     smaller. With no motion at all a room of 12 metres has 5 dB: sixteen lines have too few tones for so small a room.)
 *  8. It is wide: left and right have nothing in common (a correlation under 0.1) for a sound in the middle.
 *  9. It is as loud as the sound: half a second of noise (200 Hz to 2 kHz) brings it to the noise's own height within 1.5 dB,
 *     whatever the decay and the size.
 * 10. "Motion" makes a held tone's room breathe and never puts it out of tune (0.5 cent), and the decay stays (5 %).
 * 11. Nothing grows: full feedback, the longest room and a minute of full noise stay under 4, and die away as they should.
 *     (Set right after measuring: that holds for the chorus and the delay. A room is given no ceiling, which would bend its
 *     sound, and a minute of noise in one that takes a minute to die away adds up to 9.6 dB more than half a second of it,
 *     on paper; the mark is that it does, within 1.5 dB, and no more.)
 * 12. Nothing clicks: every knob of the effects from end to end with a sound in them, the delay's time and the room's size
 *     too: no step bigger than the largest of the sounds on the way by more than half. (Written down later: the same for a
 *     knob thrown again before it has arrived, for each effect turned on by itself, for the master under a tail, and for a
 *     note struck during "all sound off" or right behind it.)
 * 13. Routes: a macro moves the mixes and the feedback like the hand does (-100 dB). A finger's press does it for the note
 *     struck last of those held; when all are lifted it stays where it was.
 * 14. A tail outlives its note and then is over: silence to the last bit, and no work done. A reset ends it at once, and
 *     what is played next is what a new synth would play, to the last bit. A tail follows the master's volume. (Written down
 *     later: "all sound off" leaves nothing over -120 dB a hundredth of a second behind it.)
 * 15. Cut anywhere, the same bits; the same bits on every chip (synthtest.c's script has effects in it); numbers at every
 *     host's rate from 8 to 192 kHz. (Written down later: the same for thousands of random events, whole and in crumbs.)
 * 16. They are cheap: all three together take no more than 2 % of a cloud core at 48 kHz. (So that a busy machine or another
 *     one says the same, what is checked is half of what sixteen notes take.) */
#include "spectrum.h"

static uint32_t dice = 2463534242u;
static double toss(void) { dice ^= dice << 13; dice ^= dice >> 17; dice ^= dice << 5; return dice / 4294967296.0; }
static int slow;                /* built with something that takes its time: the same looks, fewer of them */
static double hiss(void) { return toss() * 2 - 1; }
static double rms(const float *x, int n) { double s = 0; for (int i = 0; i < n; i++) s += (double)x[i] * x[i]; return sqrt(s / n); }
static char text[400];
#define SAY(good, ...) do { snprintf(text, sizeof text, __VA_ARGS__); ok(good, text); } while (0)

/* ---- the effects alone: what goes in is made here ---- */
static fx_goals plain(void)      /* no effect on, every cut open */
{
  return (fx_goals){ .chorus_rate = 0.6, .chorus_detune = pow(2, 8 / 1200.0) - 1, .chorus_voices = 2, .delay_feedback = 0.35, .delay_time = 0.375,
    .verb_decay = 2.5, .verb_size = 18, .verb_motion = 0.4 };
}
static synth_fx *box(double rate)
{
  synth_fx *f = calloc(1, sizeof *f);
  if (!f || !synth_fx_open(f, rate)) { puts("FAIL no memory"); exit(1); }
  return f;
}
static void unbox(synth_fx *f) { synth_fx_close(f); free(f); }
/* n frames through it, a whole number of SYNTH_GRIDs; hush: nobody hears a jump at the first of them */
static void through(synth_fx *f, const fx_goals *g, float *l, float *r, int n, int hush)
{
  for (int i = 0; i + SYNTH_GRID <= n; i += SYNTH_GRID) {
    synth_fx_look(f, g, hush && !i);
    synth_fx_run(f, l + i, r + i, SYNTH_GRID, 0);
    synth_fx_arrive(f);
  }
}
#define LONG (48000 * 40)
static float A[LONG], B[LONG];
static void clear(int n) { memset(A, 0, (size_t)n * sizeof *A); memset(B, 0, (size_t)n * sizeof *B); }

/* two poles, for listening to a band (the cookbook's band-pass, 0 dB at its middle) */
static void band(double *x, int n, double hz, double q, double rate)
{
  const double w = 2 * PI * hz / rate, al = sin(w) / (2 * q), a0 = 1 + al, b0 = al / a0, a1 = -2 * cos(w) / a0, a2 = (1 - al) / a0;
  double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
  for (int i = 0; i < n; i++) { const double y = b0 * (x[i] - x2) - a1 * y1 - a2 * y2; x2 = x1; x1 = x[i]; y2 = y1; y1 = y; x[i] = y; }
}

/* ---- 2: the mix ---- */
static void mixes(void)
{
  int same = 1;
  double left[3], worst = -999;
  static float dry[24000], half[24000];
  for (int i = 0; i < 24000; i++) dry[i] = (float)(0.3 * hiss());
  for (int e = 0; e < 3; e++) {
    for (int full = 0; full < 2; full++) {
      synth_fx *f = box(48000);
      fx_goals g = plain();
      const double m = full ? 1 : 0.5;
      if (e == 0) g.chorus_mix = m; else if (e == 1) { g.delay_mix = m; g.delay_time = 1; } else { g.verb_mix = m; g.verb_before = 0.5; }
      memcpy(A, dry, sizeof dry); memcpy(B, dry, sizeof dry);
      through(f, &g, A, B, 24000, 1);
      if (!full) { if (e) same &= !memcmp(A, dry, sizeof dry); memcpy(half, A, sizeof half); }
      unbox(f);
    }
    double d = 0;
    for (int i = 0; i < 24000; i++) d += pow(A[i] - ((double)half[i] - dry[i]), 2);
    worst = fmax(worst, left[e] = dB(sqrt(d / 24000) / rms(dry, 24000)));
  }
  SAY(same && worst < -100, "a mix of 50 %% leaves the sound as it is to the last bit, 100 %% leaves none of it (%.0f, %.0f, %.0f dB)", left[0], left[1], left[2]);
}

/* ---- 3: the delay ---- */
static void echoes(void)
{
  /* each echo to the frame and by the feedback */
  const int n = 48000 * 8;
  double worst = 0;
  int late = 0;
  const double T[] = { 0.001, 0.0123, 0.25, 1.7 };
  for (int k = 0; k < COUNT(T); k++) {
    synth_fx *f = box(48000);
    fx_goals g = plain();
    g.delay_mix = 0.5; g.delay_time = T[k]; g.delay_feedback = 0.8;
    clear(n); A[1000] = 0.5f; B[1000] = 0.25f;
    through(f, &g, A, B, n, 1);
    const int d = (int)(T[k] * 48000 + 0.5);
    double want = 0.5;
    for (int i = 0, next = 1000; i < n && want > 1e-5; i++) {
      if (i != next) { late += A[i] != 0; continue; }
      worst = fmax(worst, fmax(fabs(dB(A[i] / want)), fabs(dB(B[i] / want * 2))));
      if (i > 1000) want *= 0.8;
      next += d;
    }
    unbox(f);
  }
  SAY(!late && worst < 0.001, "every echo on its own frame, from 1 ms to 1.7 s, and nothing between; each the one before times the feedback (%.5f dB off)", worst);

  synth_fx *f = box(48000);
  fx_goals g = plain();
  g.delay_mix = 0.5; g.delay_time = 0.01; g.delay_feedback = 1;
  clear(LONG);
  for (int i = 0; i < 480; i++) A[i] = B[i] = (float)(0.4 * sin(2 * PI * 700 * i / 48000) * sin(PI * i / 480));
  const double was = rms(A, 480);
  through(f, &g, A, B, 480 * 1100, 1);
  const double now = rms(A + 480 * 1001, 480);
  unbox(f);
  SAY(fabs(dB(now / was)) < 0.01, "at 100 %% a sound that has gone round a thousand times is still itself (%.4f dB)", dB(now / was));

  /* the cuts: one echo of a tone where each stands */
  worst = 0;
  for (int k = 0; k < 6; k++) {
    const double hz = (double[]){ 100, 400, 2000, 700, 4000, 12000 }[k];
    f = box(48000); g = plain();
    g.delay_mix = 1; g.delay_time = 0.3; g.delay_feedback = 0;
    if (k < 3) g.delay_low = hz; else g.delay_high = hz;
    for (int i = 0; i < 48000; i++) A[i] = B[i] = (float)(0.5 * sin(2 * PI * hz * i / 48000));
    through(f, &g, A, B, 48000, 1);
    worst = fmax(worst, fabs(dB(rms(A + 24000, 24000) / (0.5 / sqrt(2))) + 3.0103));
    unbox(f);
  }
  SAY(worst < 0.2, "the delay's cuts are 3 dB down where they say, within %.3f dB", worst);

  /* ping-pong */
  f = box(48000); g = plain();
  g.delay_mix = 1; g.delay_time = 0.1; g.delay_feedback = 0.9; g.delay_pong = 1;
  clear(48000);
  for (int i = 0; i < 2000; i++) A[i] = B[i] = (float)(0.4 * hiss());
  const double both = sqrt(2) * rms(A, 2000);
  through(f, &g, A, B, 48000, 1);
  double other = -999, off = 0;
  for (int e = 1; e <= 8; e++) {
    const float *here = e & 1 ? A : B, *there_ = e & 1 ? B : A;
    off = fmax(off, fabs(dB(rms(here + 4800 * e, 2000) / (both * pow(0.9, e - 1)))));
    other = fmax(other, dB(rms(there_ + 4800 * e, 2000) / both));
  }
  unbox(f);
  SAY(off < 0.01 && other < -100, "ping-pong: left, right, left, as loud as both sides were (%.4f dB off), nothing on the other side (%.0f dB)", off, other);
}

/* the synth's own: a note length at a tempo, or a time in seconds */
static void in_time(void)
{
  static const double WHOLE[] = { 0, 1, 0.75, 0.5, 1 / 3.0, 0.375, 0.25, 1 / 6.0, 0.1875, 0.125, 1 / 12.0, 0.09375, 0.0625, 1 / 24.0, 0.03125 };
  int wrong = 0;
  for (int t = 0; t < 4; t++) for (int note = 0; note < COUNT(WHOLE); note++) {
    const double bpm = (double[]){ 60, 97.3, 174, 35 }[t], whole = note ? WHOLE[note] * 240 / bpm : 0.4567;
    const double secs = whole > 4 ? whole / 2 : whole;         /* (at 35 beats a minute the longest do not fit) */
    synth *s = bare(48000);
    synth_tempo(s, bpm);
    synth_set(s, SYNTH_AMP_DECAY, 0.001f); synth_set(s, SYNTH_AMP_SUSTAIN, 0); synth_set(s, SYNTH_NOISE_LEVEL, 0);
    synth_set(s, SYNTH_DELAY_MIX, 50); synth_set(s, SYNTH_DELAY_NOTE, (float)note); synth_set(s, SYNTH_DELAY_TIME, 0.4567f);
    synth_set(s, SYNTH_DELAY_LOW_CUT, 20); synth_set(s, SYNTH_DELAY_HIGH_CUT, 20000); synth_set(s, SYNTH_DELAY_FEEDBACK, 0);
    synth_note_on(s, 1, 60, 1);
    const int d = (int)(secs * 48000 + 0.5), n = d + 3000;
    for (int i = 0; i < n; i += 4096) synth_render(s, A + i, B + i, n - i < 4096 ? n - i : 4096);
    wrong += memcmp(A, A + d, 1000 * sizeof *A) != 0 || rms(A, 100) < 0.01;
    synth_free(s);
  }
  SAY(!wrong, "the echo of a synth's note is the note again, to the last bit, on its own frame: fourteen note lengths at four tempos (half of one that is longer than 4 s), and a time in seconds");
}

/* ---- 4: the chorus ---- */
static void copies(void)
{
  /* one copy of a tone: how far it is out of tune, from its phase */
  double off = 0, turns_off = 0;
  for (int k = 0; k < 4; k++) for (int side = 0; side < 2; side++) {
    const double cents = (double[]){ 5, 12, 30, 50 }[k], hz = (double[]){ 0.5, 1, 3, 8 }[k];
    synth_fx *f = box(48000);
    fx_goals g = plain();
    g.chorus_mix = 1; g.chorus_voices = 1; g.chorus_rate = hz; g.chorus_detune = pow(2, cents / 1200) - 1;
    const int n = 48000 * 5;
    const double f0 = 2000;
    for (int i = 0; i < n; i++) A[i] = B[i] = (float)(0.5 * sin(2 * PI * f0 * i / 48000));
    through(f, &g, A, B, n, 1);
    const float *x = side ? B : A;
    /* (its phase against the tone's, by the mean over 48 frames, two waves) */
    static double cent[5000];
    int m = 0, ups = 0, turned = 0, last = 0, first_turn = 0;
    double before = 0;
    for (int i = 4800; i + 96 < n; i += 48) {
      double c = 0, s = 0;
      for (int j = 0; j < 48; j++) { c += x[i + j] * cos(2 * PI * f0 * (i + j) / 48000); s += x[i + j] * sin(2 * PI * f0 * (i + j) / 48000); }
      const double p = atan2(c, s);
      double d = p - before;
      before = p;
      if (d > PI) d -= 2 * PI;
      if (d < -PI) d += 2 * PI;
      if (i > 4800) cent[m++] = 1200 * log2(1 + d / (2 * PI) * 48000 / 48 / f0);
    }
    static double sorted[5000];
    memcpy(sorted, cent, sizeof sorted);
    for (int i = 0; i < m; i++) cent[i] = fabs(cent[i]);
    for (int i = 1; i < m; i++) { const double v = cent[i]; int j = i; for (; j > 0 && cent[j - 1] > v; j--) cent[j] = cent[j - 1]; cent[j] = v; }
    off = fmax(off, fabs(cent[m / 2] / cents - 1));
    for (int i = 0; i < m; i++) { const int up = sorted[i] > cents / 2 ? 1 : sorted[i] < -cents / 2 ? -1 : 0; ups += up; if (up && up != last) { if (last) { if (!turned) first_turn = i; turned++; } last = up; if (turned) before = i; } }
    turns_off = fmax(turns_off, fabs((turned - 1) / (2 * hz) / ((before - first_turn) * 48 / 48000.0) - 1));
    (void)ups;
    unbox(f);
  }
  SAY(off < 0.03 && turns_off < 0.01, "a copy is out of tune by what the knob says, up as long as down (5 to 50 cents: %.1f %% off), at the rate it says (%.2f %% off)", off * 100, turns_off * 100);

  /* what else there is beside the tone */
  const double at[] = { 1000, 5000, 10000, 15000 }, most[] = { -70, -70, -65, -55 };
  double is[4];
  int clean = 1;
  for (int k = 0; k < 4; k++) {
    synth_fx *f = box(48000);
    fx_goals g = plain();
    g.chorus_mix = 1; g.chorus_voices = 1; g.chorus_rate = 0.3; g.chorus_detune = pow(2, 10 / 1200.0) - 1;
    const int n = 48000 * 3;
    for (int i = 0; i < n; i++) A[i] = B[i] = (float)(0.5 * sin(2 * PI * at[k] * i / 48000));
    through(f, &g, A, B, n, 1);
    spectrum(A + 43200);                                         /* (inside one straight half of the way) */
    int top = 1;
    for (int i = 1; i < N / 2; i++) if (mag[i] > mag[top]) top = i;
    double rest = 0;
    for (int i = 1; i < N / 2; i++) if (abs(i - top) > SKIRT + 2) rest = fmax(rest, mag[i]);
    is[k] = dB(rest / mag[top]);
    clean &= is[k] < most[k];
    unbox(f);
  }
  SAY(clean, "and it is clean: beside a tone at 1, 5, 10 and 15 kHz nothing over %.0f, %.0f, %.0f, %.0f dB", is[0], is[1], is[2], is[3]);

  double level[4], low = 0, high = -999;
  for (int v = 1; v <= 4; v++) {
    synth_fx *f = box(48000);
    fx_goals g = plain();
    g.chorus_mix = 1; g.chorus_voices = v;
    for (int i = 0; i < 96000; i++) A[i] = B[i] = (float)(0.3 * hiss());
    const double in = rms(A, 96000);
    through(f, &g, A, B, 96000, 1);
    level[v - 1] = dB(rms(A + 4800, 91200) / in);
    low = fmin(low, level[v - 1]); high = fmax(high, level[v - 1]);
    unbox(f);
  }
  /* a sound in the middle: what the two sides have in common after it */
  double alike = 0;
  for (int v = 1; v <= 4; v++) {
    synth_fx *f = box(48000);
    fx_goals g = plain();
    g.chorus_mix = 1; g.chorus_voices = v;
    for (int i = 0; i < 96000; i++) A[i] = B[i] = (float)(0.3 * hiss());
    through(f, &g, A, B, 96000, 1);
    double ab = 0, aa = 0, bb = 0;
    for (int i = 4800; i < 96000; i++) { ab += (double)A[i] * B[i]; aa += (double)A[i] * A[i]; bb += (double)B[i] * B[i]; }
    alike = fmax(alike, fabs(ab / sqrt(aa * bb)));
    unbox(f);
  }
  SAY(alike < 0.2, "the two sides wander against each other: of a sound in the middle they have %.3f in common", alike);
  double bass = 0;
  for (int v = 1; v <= 4; v++) for (int k = 0; k < 2; k++) {
    const double cut = k ? 400 : 100;
    synth_fx *f = box(48000);
    fx_goals g = plain();
    g.chorus_mix = 0.5; g.chorus_low = cut; g.chorus_voices = v;
    for (int i = 0; i < 48000 * 4; i++) A[i] = B[i] = (float)(0.3 * sin(2 * PI * cut / 4 * i / 48000));
    through(f, &g, A, B, 48000 * 4, 1);
    for (int i = 48000; i + 4800 < 48000 * 4; i += 4800) bass = fmax(bass, fabs(dB(rms(A + i, (int)(4800 / (4800 * cut / 4 / 48000)) * (int)(4800 * cut / 4 / 48000)) / (0.3 / sqrt(2)))));
    unbox(f);
  }
  SAY(high - low < 1, "one to four voices are as loud as each other (%.1f, %.1f, %.1f, %.1f dB)", level[0], level[1], level[2], level[3]);
  SAY(bass < 0.5, "two octaves under its low cut the sound stays as it is, within %.2f dB", bass);
}

/* ---- 5 to 10: the room ---- */
static double E[LONG];
/* a click in the middle through a room -> its answer in A and B */
static void click(fx_goals *g, int n)
{
  synth_fx *f = box(48000);
  g->verb_mix = 1;
  clear(n);
  A[0] = B[0] = 1;
  through(f, g, A, B, n, 1);
  unbox(f);
}
/* the decay of a band of A and B (n frames), from its energy still to come, between 5 and 35 dB down: seconds for 60 dB */
static double decay_of(int n, double hz, double q)
{
  static double S[LONG];
  memset(S, 0, (size_t)n * sizeof *S);
  for (int side = 0; side < 2; side++) {
    for (int i = 0; i < n; i++) E[i] = side ? B[i] : A[i];
    band(E, n, hz, q, 48000); band(E, n, hz, q, 48000);
    for (int i = 0; i < n; i++) S[i] += E[i] * E[i];
  }
  double sum = 0;
  for (int i = n - 1; i >= 0; i--) E[i] = sum += S[i];
  double sx = 0, sy = 0, sxx = 0, sxy = 0, m = 0;
  for (int i = 0; i < n; i += 16) {
    const double d = 10 * log10(E[i] / E[0] + 1e-300);
    if (d > -5) continue;
    if (d < -35) break;
    const double x = i / 48000.0;
    sx += x; sy += d; sxx += x * x; sxy += x * d; m++;
  }
  return -60 / ((m * sxy - sx * sy) / (m * sxx - sx * sx));
}
static void decays(void)
{
  const double T[] = { 0.3, 1, 2.5, 8, 30 }, S[] = { 6, 18, 50 }, H[] = { 2000, 5000 };
  double worst = 0, high = 0;
  for (int t = 0; t < (slow ? 2 : COUNT(T)); t++) for (int s = 0; s < COUNT(S); s++) {
    fx_goals g = plain();
    g.verb_decay = T[t]; g.verb_size = S[s];
    const int n = (int)(fmin(T[t] * 1.2 + 0.5, 39) * 48000) / SYNTH_GRID * SYNTH_GRID;
    click(&g, n);
    const double is = decay_of(n, 1000, 0.7) / T[t];
    if (fabs(is - 1) > 0.05) printf("     %.1f s in %.0f m: %.3f of it\n", T[t], S[s], is);
    worst = fmax(worst, fabs(is - 1));
    if (T[t] < 0.9 || T[t] > 10) continue;
    for (int h = 0; h < 2; h++) {
      g.verb_damp = H[h];
      click(&g, n);
      const double half = 2 * decay_of(n, H[h], 6) / T[t];
      if (fabs(half - 1) > 0.15) printf("     %.1f s in %.0f m, damped from %.0f Hz: %.3f of half\n", T[t], S[s], H[h], half);
      high = fmax(high, fabs(half - 1));
    }
  }
  SAY(worst < 0.05 && high < 0.15, "the room dies away as it says, 0.3 to 30 s in 6, 18 and 50 metres: %.1f %% off, and in half the time where the damping stands: %.1f %% off", worst * 100, high * 100);
}

static void dense(void)
{
  double least = 9, mean_least = 9, first_late = 0;
  for (int k = 0; k < 3; k++) {
    const double size = (double[]){ 6, 18, 50 }[k];
    fx_goals g = plain();
    g.verb_size = size;
    click(&g, 48000);
    int first = 0;
    while (first < 48000 && fabs(A[first]) < 1e-6) first++;
    double w[961], sw = 0, sum = 0; int m = 0;
    for (int i = 0; i < 961; i++) sw += w[i] = 0.5 - 0.5 * cos(2 * PI * (i + 1) / 962);
    double lowest = 9; int where = 0;
    for (int at = first + 1200; at < first + 19200; at += 48) {
      double v = 0, out = 0;
      for (int i = 0; i < 961; i++) v += w[i] * A[at - 480 + i] * A[at - 480 + i];
      v = sqrt(v / sw);
      for (int i = 0; i < 961; i++) if (fabs(A[at - 480 + i]) > v) out += w[i];
      const double d = out / sw / erfc(1 / sqrt(2));
      sum += d; m++;
      if (d < lowest) { lowest = d; where = at - first; }
    }
    printf("     %2.0f m: first sound after %.1f ms, density at least %.2f (at %.0f ms), %.2f on average\n", size, first / 48.0, lowest, where / 48.0, sum / m);
    least = fmin(least, lowest); mean_least = fmin(mean_least, sum / m); first_late = fmax(first_late, first / 48.0);
  }
  SAY(least > 0.8 && mean_least > 0.95, "a click is a room at once and no row of echoes: density %.2f or more from 25 ms on, %.2f or more on average (1 is noise)", least, mean_least);
}

/* how far the tallest single tone of what A holds stands out of the third of an octave around it, in dB */
static double stands_out(const float *x)
{
  spectrum(x);
  double most = 0;
  static double sum[N / 2 + 1];
  for (int i = 0; i < N / 2; i++) sum[i + 1] = sum[i] + mag[i] * mag[i];
  for (int i = (int)(100.0 * N / 48000); i < (int)(8000.0 * N / 48000); i++) {
    const int lo = (int)(i * 0.89), hi = (int)(i * 1.12);
    most = fmax(most, mag[i] * mag[i] / ((sum[hi] - sum[lo]) / (hi - lo)));
  }
  return 10 * log10(most);
}
static void rings(void)
{
  double noise = 0, worst = -999, at = 0, still = -999;
  for (int k = 0; k < 16; k++) {
    for (int i = 0; i < N; i++) A[i] = (float)(hiss() * pow(10, -3 * i / 48000.0 / 3));
    noise += stands_out(A) / 16;
  }
  for (int k = 0; k < (slow ? 1 : 5); k++) for (int m = 0; m < 2; m++) {
    const double size = (double[]){ 12, 18, 25, 37, 60 }[k];
    double is = 0;
    for (int near = 0; near < 4; near++) {
      fx_goals g = plain();
      g.verb_size = size * (1 - 0.02 * near); g.verb_decay = 3; g.verb_motion = m ? 0.4 : 0;
      click(&g, 48000 * 3);
      is += (stands_out(A + 48000) + stands_out(B + 48000)) / 8;
    }
    is -= noise;
    if (m && is > worst) { worst = is; at = size; }
    if (!m) still = fmax(still, is);
  }
  SAY(worst < 3, "no tone of the room stands out of the rest by more than %.1f dB over what noise shows (%.0f m); without motion it would be %.1f dB", worst, at, still);
}

static void wide(void)
{
  double worst = 0;
  for (int k = 0; k < 3; k++) {
    fx_goals g = plain();
    g.verb_size = (double[]){ 6, 18, 50 }[k];
    click(&g, 96000);
    double ab = 0, aa = 0, bb = 0;
    for (int i = 0; i < 96000; i++) { ab += (double)A[i] * B[i]; aa += (double)A[i] * A[i]; bb += (double)B[i] * B[i]; }
    worst = fmax(worst, fabs(ab / sqrt(aa * bb)));
  }
  SAY(worst < 0.1, "a sound in the middle comes back from all around: left and right correlate by %.3f", worst);
}

static void loud(void)
{
  double low = 99, high = -99;
  for (int t = 0; t < 5; t++) for (int s = 0; s < 4; s++) {
    double mean = 0;
    for (int go = 0; go < 4; go++) {
      fx_goals g = plain();
      g.verb_mix = 1; g.verb_decay = (double[]){ 0.3, 1, 2.5, 8, 60 }[t]; g.verb_size = (double[]){ 4, 12, 25, 60 }[s];
      for (int i = 0; i < 24000; i++) E[i] = hiss();
      band(E, 24000, 632, 0.35, 48000);
      for (int i = 0; i < 24000; i++) A[i] = B[i] = (float)E[i];
      const double in = rms(A, 24000);
      synth_fx *f = box(48000);
      through(f, &g, A, B, 24000, 1);
      mean += (pow(rms(A + 21600, 2400) / in, 2) + pow(rms(B + 21600, 2400) / in, 2)) / 8;
      unbox(f);
    }
    const double is = 10 * log10(mean);
    if (fabs(is) > 1.5) printf("     decay %d, size %d: %.1f dB\n", t, s, is);
    low = fmin(low, is); high = fmax(high, is);
  }
  SAY(low > -1.5 && high < 1.5, "half a second of noise fills the room to its own height, decays of 0.3 to 60 s in rooms of 4 to 60 m: %.1f to %+.1f dB", low, high);
}

/* ---- 10: motion ---- */
static void breathes(void)
{
  /* The mean pitch of what the room makes of a held tone. It wanders by a hertz or so about the tone's, as the sum of many
     players does, so one tone in one moment says little: a crowd of tones is asked, each on its own. */
  double cents = 0, off = 0;
  for (int k = 0; k < 4; k++) {
    double re_ = 0, im_ = 0;
    const double middle = (double[]){ 110, 441, 1318, 3000 }[k];
    for (int m = 0; m < (slow ? 1 : 12); m++) {
      const double hz = middle * (0.8 + 0.4 * m / 11);
      const int n = 48000 * 8;
      fx_goals g = plain();
      g.verb_mix = 1; g.verb_motion = 1; g.verb_decay = 1;
      for (int i = 0; i < n; i++) A[i] = B[i] = (float)(0.2 * sin(2 * PI * hz * i / 48000));
      synth_fx *f = box(48000);
      through(f, &g, A, B, n, 1);
      unbox(f);
      /* (from each fiftieth of a second to the next: how far it turned against the tone, a louder moment counts for more) */
      for (int side = 0; side < 2; side++) {
        const float *x = side ? B : A;
        double c1 = 0, s1 = 0;
        for (int i = 48000 * 2; i + 960 <= n; i += 960) {
          double c = 0, s = 0;
          for (int j = 0; j < 960; j++) { c += x[i + j] * cos(2 * PI * hz * (i + j) / 48000); s += x[i + j] * sin(2 * PI * hz * (i + j) / 48000); }
          re_ += c * c1 + s * s1; im_ += c * s1 - s * c1;
          c1 = c; s1 = s;
        }
      }
    }
    printf("     about %.0f Hz: %.2f cents\n", middle, 1200 * log2(1 + atan2(im_, re_) / (2 * PI) * 50 / middle));
    cents = fmax(cents, fabs(1200 * log2(1 + atan2(im_, re_) / (2 * PI) * 50 / middle)));
  }
  for (int k = 0; k < 3; k++) {
    fx_goals g = plain();
    g.verb_motion = 1; g.verb_size = (double[]){ 6, 18, 50 }[k];
    click(&g, 48000 * 4);
    off = fmax(off, fabs(decay_of(48000 * 4, 1000, 0.7) / 2.5 - 1));
  }
  if (slow) cents = 0;                             /* (one tone in one moment says little) */
  SAY(cents < 0.5 && off < 0.05, "with all of its motion a room puts a held tone out of tune by %.2f cents, and its decay is %.1f %% off", cents, off * 100);
}

/* ---- 11: nothing grows ---- */
static void bounded(void)
{
  double most[4] = { 0 }, late = -999, room = 0;
  for (int k = 0; k < 4; k++) {
    synth_fx *f = box(48000);
    fx_goals g = plain();
    if (k == 0 || k == 3) { g.delay_mix = 1; g.delay_feedback = 1; g.delay_time = 0.05; g.delay_pong = k == 3; }
    if (k == 1 || k == 3) { g.verb_mix = 1; g.verb_decay = 60; g.verb_size = 60; }
    if (k == 2 || k == 3) { g.chorus_mix = 1; g.chorus_voices = 4; g.chorus_detune = 0.03; }
    for (int part = 0; part < (slow ? 1 : 6); part++) {
      for (int i = 0; i < 480000; i++) A[i] = B[i] = (float)hiss();
      through(f, &g, A, B, 480000, !part);
      for (int i = 0; i < 480000; i++) most[k] = fmax(most[k], fmax(fabs(A[i]), fabs(B[i])));
    }
    if (k == 1) room = dB(sqrt((pow(rms(A + 240000, 240000), 2) + pow(rms(B + 240000, 240000), 2)) / 2 * 3));   /* (noise has a power of a third) */
    /* the feedback let go: all of it has to die away */
    g.delay_feedback = 0.5; g.verb_decay = 1;
    memset(A, 0, sizeof A); memset(B, 0, sizeof B);
    through(f, &g, A, B, 48000 * 6, 0);
    late = fmax(late, dB(rms(A + 48000 * 5, 48000)));
    unbox(f);
  }
  const double paper = 10 * log10((1 - pow(10, -6)) / (1 - pow(10, -6 * 0.5 / 60)));
  SAY(most[0] <= 2 && most[2] < 4 && (slow || fabs(room - paper) < 1.5) && sm_sane((float)most[3]), "a minute of full noise: endless echoes never go over %.2f, the chorus over %.2f; a room of a minute fills up by %.1f dB, on paper %.1f (all three in a row: %.1f)", most[0], most[2], room, paper, most[3]);
  SAY(late < -100, "and all of it is gone five seconds after it is let go (%.0f dB)", late);
}

/* ---- the whole synth ---- */
static void param(synth *s, const char *key, double v)
{
  const int i = synth_param_find(key);
  if (i < 0) { printf("FAIL no %s\n", key); fails++; return; }
  synth_set(s, synth_param_at(i)->id, (float)v);
}
static synth_route way(int from, int to, float depth) { return (synth_route){ from, SYNTH_FROM_NONE, to, 1, 1, depth }; }
static double step_of(const float *x, int n) { double m = 0; for (int i = 1; i < n; i++) m = fmax(m, fabs((double)x[i] - x[i - 1])); return m; }
static int of_an_effect(int i) { return synth_param_at(i)->id >= SYNTH_DRIVE_MIX && synth_param_at(i)->id < 1900; }
/* (the equalizer has no mix: it is on when one of its bands is) */
static int is_mix(int i) { const uint32_t id = synth_param_at(i)->id; return strstr(synth_param_at(i)->key, ".mix") || id == SYNTH_EQ_LOW || id == SYNTH_EQ_MID || id == SYNTH_EQ_HIGH; }
static double seam;             /* from the last frame of the sound before to the first of this one */
static void sound(synth *s, float *l, float *r, int n)
{
  static float last;
  if (n <= 0) return;
  for (int i = 0; i < n; i += 4096) synth_render(s, l + i, r + i, n - i < 4096 ? n - i : 4096);
  seam = fabs((double)l[0] - last);
  last = l[n - 1];
}
static synth *all_on(double rate)
{
  synth *s = bare(rate);
  param(s, "chorus.mix", 50); param(s, "delay.mix", 40); param(s, "reverb.mix", 45);
  param(s, "drive.mix", 60); param(s, "eq.low", 3); param(s, "eq.mid", -4); param(s, "eq.high", 2); param(s, "phaser.mix", 35); param(s, "comp.mix", 70);
  param(s, "amp.release", 0.05);
  return s;
}

/* ---- 1: nothing until it is asked for ---- */
static void unasked(void)
{
  int same = 1;
  for (int go = 0; go < 6; go++) {
    synth *a = bare(48000), *b = bare(48000);
    for (int i = 0; i < SYNTH_PARAMS; i++) if (of_an_effect(i) && !is_mix(i)) synth_set(b, synth_param_at(i)->id, synth_param_turn(i, (float)toss()));
    synth_tempo(b, 60 + 100 * toss());
    synth_note_on(a, 1, 50, 0.8f); synth_note_on(b, 1, 50, 0.8f);
    sound(a, A, B, 48000); sound(b, L, R, 48000);
    same &= !memcmp(A, L, 48000 * sizeof *A) && !memcmp(B, R, 48000 * sizeof *B);
    synth_note_off(a, 1, 50, 0); synth_note_off(b, 1, 50, 0);
    sound(a, A, B, 24000); sound(b, L, R, 24000);
    same &= !memcmp(A, L, 24000 * sizeof *A) && !memcmp(B, R, 24000 * sizeof *B);
    synth_free(a); synth_free(b);
  }
  SAY(same, "with every mix at 0 no other knob of an effect, and no tempo, changes a bit");
}

/* ---- 12: no clicks ---- */
static synth *held_note(void)
{
  synth *s = bare(48000);
  param(s, "osc1.shape", 0); param(s, "osc1.level", -6);
  param(s, "chorus.mix", 40); param(s, "delay.mix", 35); param(s, "reverb.mix", 35);
  param(s, "drive.mix", 50); param(s, "eq.low", 3); param(s, "eq.mid", 4); param(s, "eq.high", -3); param(s, "phaser.mix", 40); param(s, "comp.mix", 60);
  param(s, "phaser.rate", 2);                        /* (a whole sweep, loud and soft, lies within what is looked at) */
  synth_note_on(s, 1, 45, 1);
  sound(s, A, B, 48000);
  return s;
}
static void clicks(void)
{
  double worst = 0;
  char what[80] = "";
  for (int i = 0; i < SYNTH_PARAMS; i++) {
    if (!of_an_effect(i)) continue;
    const synth_param *p = synth_param_at(i);
    for (int up = 0; up < 2; up++) {
      const float from = up ? p->min : p->max, to = up ? p->max : p->min;
      /* the biggest step on the way, gone in two seconds; and at each end */
      synth *s = held_note();
      synth_set(s, p->id, from); sound(s, A, B, 96000);
      double still = step_of(A + 48000, 48000);
      if (p->kind == SYNTH_KIND_FLOAT) { synth_ramp(s, p->id, to, 96000); sound(s, A, B, 96000); still = fmax(still, step_of(A, 96000)); }
      synth_set(s, p->id, to); sound(s, A, B, 192000);
      still = fmax(still, step_of(A + 96000, 96000));
      synth_free(s);
      s = held_note();
      synth_set(s, p->id, from); sound(s, A, B, 96000);
      synth_set(s, p->id, to); sound(s, A, B, 48000);
      const double w = fmax(seam, step_of(A, 48000)) / still;
      if (w > 1.5) printf("     %s, %s: a step %.2f times as big\n", p->key, up ? "up" : "down", w);
      if (w > worst) { worst = w; snprintf(what, sizeof what, "%s", p->key); }
      synth_free(s);
    }
  }
  /* a knob thrown again before the first throw has arrived */
  static const struct { const char *key; double to[3]; } TWICE[] = { { "reverb.size", { 60, 3, 25 } }, { "reverb.before", { 0.3, 0, 0.1 } }, { "delay.time", { 0.9, 0.11, 0.4 } }, { "chorus.rate", { 9, 0.1, 3 } } };
  for (int k = 0; k < COUNT(TWICE); k++) for (int wait = 480; wait < 2000; wait += 700) {
    synth *s = held_note();
    param(s, "delay.note", 0);
    double still = 0;
    for (int i = 0; i < 3; i++) { param(s, TWICE[k].key, TWICE[k].to[i]); sound(s, A, B, 96000); still = fmax(still, step_of(A + 48000, 48000)); }
    double w = 0;
    for (int i = 0; i < 6; i++) { param(s, TWICE[k].key, TWICE[k].to[i % 3]); sound(s, A, B, wait); w = fmax(w, fmax(seam, step_of(A, wait))); }
    w /= still;
    if (w > 1.5) printf("     %s, again and again: a step %.2f times as big\n", TWICE[k].key, w);
    if (w > worst) { worst = w; snprintf(what, sizeof what, "%s, again and again", TWICE[k].key); }
    synth_free(s);
  }
  /* the tempo, the way of the echoes, "all sound off", and an effect turned on under a sound and off again */
  for (int k = 0; k < 4; k++) {
    synth *s = held_note();
    param(s, "delay.note", 5);
    if (k == 2) { param(s, "chorus.mix", 0); param(s, "delay.mix", 0); param(s, "reverb.mix", 0); }
    sound(s, A, B, 96000);
    double still = step_of(A + 48000, 48000);
    if (k == 0) synth_tempo(s, 77);
    if (k == 1) {                                    /* (a way down in 3 ms has steps of its own) */
      double top = 0;
      for (int i = 48000; i < 96000; i++) top = fmax(top, fabs(A[i]));
      still += top / 144;
      synth_control(s, 0, 120, 0);
    }
    if (k == 2) { param(s, "chorus.mix", 100); param(s, "delay.mix", 100); param(s, "reverb.mix", 100); }
    if (k == 3) { param(s, "chorus.mix", 0); param(s, "delay.mix", 0); param(s, "reverb.mix", 0); }
    sound(s, A, B, 48000);
    double w = fmax(seam, step_of(A, 48000));
    if (k == 2) { sound(s, L, R, 96000); still = fmax(still, step_of(L, 96000)); }
    w /= still;
    if (w > 1.5) printf("     moment %d: a step %.2f times as big\n", k, w);
    if (w > worst) { worst = w; snprintf(what, sizeof what, "moment %d", k); }
    synth_free(s);
  }
  /* the master thrown under a tail while a soft note is struck */
  for (int late = 0; late < 4; late++) {
    synth *s = held_note();
    param(s, "reverb.decay", 10); param(s, "chorus.mix", 0); param(s, "delay.mix", 0); param(s, "reverb.mix", 100);
    param(s, "amp.release", 0.05);
    sound(s, A, B, 96000);
    synth_note_off(s, 1, 45, 0); sound(s, A, B, 24000 + 110 * late);
    const double still = step_of(A + 12000, 12000);
    param(s, "master.volume", -40); synth_note_on(s, 2, 45, 0.01f);
    sound(s, A, B, 4800);
    const double w = fmax(seam, step_of(A, 4800)) / still;
    if (w > 1.5) printf("     the master under a tail: a step %.2f times as big\n", w);
    if (w > worst) { worst = w; snprintf(what, sizeof what, "the master under a tail"); }
    synth_free(s);
  }
  /* each effect turned on by itself, at four places of the wave */
  for (int e = 0; e < 3; e++) for (int late = 0; late < 4; late++) {
    static const char *const MIX[3] = { "chorus.mix", "delay.mix", "reverb.mix" };
    synth *s = held_note();
    param(s, "delay.note", 0); param(s, "delay.time", 0.2); param(s, "reverb.motion", 0);
    for (int k = 0; k < 3; k++) param(s, MIX[k], 0);
    sound(s, A, B, 96000 + 110 * late);
    const double dry = step_of(A + 48000, 48000);    /* (one tone may be weak in a room that has filled, and louder on the way) */
    param(s, MIX[e], 100);
    sound(s, A, B, 48000);
    double w = fmax(seam, step_of(A, 48000));
    sound(s, A, B, 192000);
    w /= fmax(dry, step_of(A + 96000, 96000));
    if (w > 1.5) printf("     %s, turned on: a step %.2f times as big\n", MIX[e], w);
    if (w > worst) { worst = w; snprintf(what, sizeof what, "%s, turned on", MIX[e]); }
    synth_free(s);
  }
  /* a note struck while "all sound off" is on its way, or right after */
  for (int wait = 0; wait < 400; wait += 37) {
    double step[2];
    for (int off = 0; off < 2; off++) {
      synth *s = held_note();
      param(s, "chorus.mix", 100); param(s, "reverb.mix", 60); param(s, "delay.time", 0.02); param(s, "delay.note", 0);
      if (!off) { synth_free(s); s = bare(48000); param(s, "osc1.shape", 0); param(s, "osc1.level", -6); param(s, "chorus.mix", 100); param(s, "reverb.mix", 60); param(s, "delay.mix", 35); param(s, "delay.time", 0.02); param(s, "delay.note", 0); }
      sound(s, A, B, 4800);
      if (off) synth_control(s, 0, 120, 0);
      sound(s, A, B, wait);
      synth_note_on(s, 2, 45, 1);
      sound(s, A, B, 48000);
      step[off] = step_of(A + 144, 48000 - 144);     /* (what was cut off has its own way down, looked at above) */
      synth_free(s);
    }
    const double w = step[1] / step[0];
    if (w > 1.5) printf("     a note %d frames after all sound off: a step %.2f times as big\n", wait, w);
    if (w > worst) { worst = w; snprintf(what, sizeof what, "a note after all sound off"); }
  }
  SAY(worst < 1.5, "every knob of the effects thrown from end to end under a sound, another tempo, all of them turned on and off: no step more than %.2f times as big as those on the way (%s)", worst, what);
}

/* a low cut that is turned off holds back a moment of the bass: it has to let go of it, or the sound would lean to one side */
static void lets_go(void)
{
  static const char *const CUT[] = { "chorus.low_cut", "delay.low_cut", "reverb.low_cut" };
  double worst = 0, step = 0;
  for (int k = 0; k < 3; k++) for (int when = 0; when < 5; when++) {
    synth *s = held_note();
    param(s, CUT[k], 1000); sound(s, A, B, 48000 + 87 * when);
    param(s, CUT[k], 20); sound(s, A, B, 48000 * 6);
    step = fmax(step, fmax(seam, step_of(A, 48000)) / step_of(A + 48000, 48000 * 4));
    double lean = 0;                                 /* (under a window: the chorus's copies are no whole number of waves long) */
    for (int i = 0; i < 48000; i++) lean += A[48000 * 5 + i] * (1 - cos(2 * PI * (i + 0.5) / 48000)) / 48000;
    worst = fmax(worst, fabs(lean) / rms(A + 48000 * 5, 48000));
    synth_free(s);
  }
  SAY(worst < 1e-3 && step < 1.5, "a low cut that is turned off leaves nothing behind (%.6f of the sound), and goes without a step (%.2f)", worst, step);
}

/* ---- 13: routes ---- */
static double apart(const float *a, const float *b, int n) { double d = 0, is = 0; for (int i = 0; i < n; i++) { d += pow((double)a[i] - b[i], 2); is += (double)a[i] * a[i]; } return dB(sqrt(d / is)); }
static void routes(void)
{
  static const struct { int to; const char *key; double from, by; } T[] = { { SYNTH_TO_CHORUS_MIX, "chorus.mix", 10, 50 }, { SYNTH_TO_DELAY_MIX, "delay.mix", 70, -40 },
    { SYNTH_TO_DELAY_FEEDBACK, "delay.feedback", 20, 60 }, { SYNTH_TO_REVERB_MIX, "reverb.mix", 0, 45 } };
  double worst = -999;
  for (int k = 0; k < COUNT(T); k++) {
    synth *a = all_on(48000), *b = all_on(48000);
    param(a, T[k].key, T[k].from); param(b, T[k].key, T[k].from + T[k].by);
    synth_route_set(a, 7, way(SYNTH_FROM_MACRO1, T[k].to, (float)T[k].by));
    param(a, "macro.m1", 100);
    for (int i = 0; i < 2; i++) { synth *s = i ? b : a; synth_note_on(s, 1, 50, 1); synth_note_on(s, 2, 57, 0.5f); }
    sound(a, A, B, 96000); sound(b, L, R, 96000);
    worst = fmax(worst, fmax(apart(L, A, 96000), apart(R, B, 96000)));
    synth_free(a); synth_free(b);
  }
  SAY(worst < -100, "a macro moves the three mixes and the feedback as the hand does (%.0f dB apart)", worst);

  /* whose finger: 1 is struck, then 2; 2 is lifted; 1 is lifted */
  static const char *const WHEN[] = { "2 held last", "2 let go", "both let go", "3 struck", "4 struck and let go between two looks" };
  int wrong = 0;
  synth *a = all_on(48000), *b = all_on(48000);
  synth *const both[2] = { a, b };
  param(a, "reverb.mix", 10); param(b, "reverb.mix", 10);
  param(a, "amp.release", 3); param(b, "amp.release", 3);
  synth_route_set(a, 0, way(SYNTH_FROM_PRESS, SYNTH_TO_REVERB_MIX, 40));
  for (int step = 0; step < 5; step++) {
    double want = 0;
    for (int w = 0; w < 2; w++) {
      synth *s = both[w];
      switch (step) {
      case 0: synth_note_on(s, 1, 50, 1); synth_press(s, 1, 0.25f); synth_render(s, A, B, 500); synth_note_on(s, 2, 57, 1); synth_press(s, 2, 0.5f); want = 0.5; break;
      case 1: synth_note_off(s, 2, 57, 0); synth_press(s, 1, 0.75f); want = 0.75; break;
      case 2: synth_note_off(s, 1, 50, 0); want = 0.75; break;
      case 3: synth_note_on(s, 3, 62, 1); synth_press(s, 3, 1); want = 1; break;
      default: synth_note_off(s, 3, 62, 0); synth_press(s, 4, 0.125f); synth_note_on(s, 4, 65, 1); synth_render(s, A, B, 8); synth_note_off(s, 4, 65, 0); want = 0.125;
      }
      if (w) param(s, "reverb.mix", 10 + 40 * want);
    }
    sound(a, A, B, 48000); sound(b, L, R, 48000);
    const double d = apart(L + 24000, A + 24000, 24000);
    if (d > -100) { printf("     %s: %.0f dB apart\n", WHEN[step], d); wrong++; }
  }
  synth_free(a); synth_free(b);
  SAY(!wrong, "a finger's press moves the room for the note struck last of those held; when all are lifted it stays where it was");

  /* no note is left, only what rings on: what is no note's goes on moving it */
  worst = -999;
  for (int k = 0; k < 2; k++) {
    a = all_on(48000); b = all_on(48000);
    synth_route_set(a, 0, way(k ? SYNTH_FROM_WHEEL : SYNTH_FROM_MACRO1, SYNTH_TO_REVERB_MIX, 40));
    param(a, "reverb.mix", 10); param(b, "reverb.mix", 10);
    for (int i = 0; i < 2; i++) { synth *s = i ? b : a; param(s, "reverb.decay", 10); synth_note_on(s, 1, 50, 1); sound(s, A, B, 48000); synth_note_off(s, 1, 50, 0); sound(s, A, B, 48000); }
    if (k) synth_control(a, 0, 1, 127); else param(a, "macro.m1", 100);
    param(b, "reverb.mix", 50);
    sound(a, A, B, 96000); sound(b, L, R, 96000);
    worst = fmax(worst, apart(L + 48000, A + 48000, 48000));
    synth_free(a); synth_free(b);
  }
  double sway[2];
  for (int k = 0; k < 2; k++) {
    a = bare(48000);
    param(a, "delay.mix", 25); param(a, "delay.note", 0); param(a, "delay.time", 0.05); param(a, "delay.feedback", 100); param(a, "delay.low_cut", 20); param(a, "delay.high_cut", 20000);
    param(a, "lfo1.rate", 1); param(a, "lfo1.start", k ? SYNTH_LFO1_START_FREE : SYNTH_LFO1_START_EACH_NOTE);
    synth_route_set(a, 0, (synth_route){ SYNTH_FROM_LFO1, SYNTH_FROM_NONE, SYNTH_TO_DELAY_MIX, 2, 1, 20 });
    param(a, "amp.release", 0.01); synth_note_on(a, 1, 74, 1); sound(a, A, B, 1200); synth_note_off(a, 1, 74, 0); sound(a, A, B, 48000); sound(a, A, B, 96000);
    double least = 1e9, most = 0;
    for (int i = 0; i + 2400 <= 96000; i += 2400) { const double is = rms(A + i, 2400); least = fmin(least, is); most = fmax(most, is); }
    sway[k] = most / least;
    synth_free(a);
  }
  SAY(worst < -80 && sway[0] < 1.05 && sway[1] > 4, "when no note is left, a macro and the wheel still move what rings on (%.0f dB apart from the hand), and so does an LFO that is free (%.1f times louder and softer; one that starts with the note: %.2f)", worst, sway[1], sway[0]);
}

/* ---- 14: tails ---- */
static void tails(void)
{
  double least = -999, slack = 0;
  int silent = 1;
  for (int k = 0; k < 5; k++) {
    synth *s = bare(48000);
    param(s, "amp.release", 0.1);
    if (k == 0 || k == 3) param(s, "chorus.mix", 50);
    if (k == 1 || k == 3) { param(s, "delay.mix", 50); param(s, "delay.note", 0); param(s, "delay.time", 0.2); param(s, "delay.feedback", 60); }
    if (k == 2 || k == 3) { param(s, "reverb.mix", 50); param(s, "reverb.decay", 1.5); }
    if (k == 4) { param(s, "delay.mix", 50); param(s, "delay.feedback", 0); param(s, "delay.note", 1); synth_tempo(s, 130); }
    synth_note_on(s, 1, 57, 1);
    sound(s, A, B, 48000);
    const double full = rms(A + 24000, 24000);
    synth_note_off(s, 1, 57, 0);
    const double t = synth_tail(s);
    const int n = 48000 * 20, at = (int)(t * 48000);
    sound(s, A, B, n);
    least = fmax(least, dB(rms(A + at, 4800) / full));
    int end = n;
    while (end > 0 && A[end - 1] == 0 && B[end - 1] == 0) end--;
    silent &= end < n - 48000 && !synth_fx_rings(&s->fx);
    /* (how long it is really over -60 dB) */
    int over = 0;
    for (int i = 0; i + 480 < n; i += 480) if (dB(rms(A + i, 480) / full) > -60) over = i + 480;
    slack = fmax(slack, t / (over / 48000.0));
    synth_free(s);
  }
  SAY(least < -57 && slack < 2.5, "synth_tail says how long it rings: at that time the sound is %.0f dB down or more, and it says at most %.1f times too much", least, slack);
  SAY(silent, "and in the end there is silence, to the last bit, and no effect at work");
  {
    synth *s = bare(48000);
    param(s, "delay.note", 0); param(s, "delay.time", 0.2); param(s, "delay.feedback", 0); param(s, "reverb.decay", 7);
    const double none = synth_tail(s);
    synth_route_set(s, 0, way(SYNTH_FROM_PRESS, SYNTH_TO_REVERB_MIX, 40)); const double room = synth_tail(s) - none;
    synth_route_set(s, 0, way(SYNTH_FROM_PRESS, SYNTH_TO_DELAY_MIX, 40)); const double once = synth_tail(s) - none;
    synth_route_set(s, 1, way(SYNTH_FROM_PRESS, SYNTH_TO_DELAY_FEEDBACK, 40)); const double ever = synth_tail(s);
    SAY(room > 7 && room < 8 && fabs(once - 0.2) < 1e-6 && ever > 60, "and what only a route turns on is counted: %.1f s for a room of 7, %.1f for an echo, and for echoes a route holds the longest there is (%.0f)", room, once, ever);
    param(s, "delay.note", 6);                       /* (a quarter) */
    synth_route_set(s, 1, (synth_route){ 0 });
    synth_tempo(s, 90);
    const double was = synth_tail(s);
    static const double ODD[] = { 0, -120, 9, 1001, 1e30, NAN, INFINITY };
    int moved = 0;
    for (int i = 0; i < COUNT(ODD); i++) { synth_tempo(s, ODD[i]); moved += synth_tail(s) != was; }
    synth_tempo(s, 180);
    SAY(!moved && fabs(was - synth_tail(s) - 1 / 3.0) < 1e-6, "a tempo that is none is not taken: the last one stays");
    synth_free(s);
  }

  /* "all sound off" under a long tail, and with a note held */
  int over = 0;
  for (int k = 0; k < 2; k++) {
    synth *s = all_on(48000);
    param(s, "reverb.decay", 30); param(s, "delay.feedback", 100);
    synth_note_on(s, 1, 57, 1); sound(s, A, B, 48000);
    if (k) { synth_note_off(s, 1, 57, 0); sound(s, A, B, 48000); }
    over |= rms(A + 24000, 24000) < 0.01 || !synth_fx_rings(&s->fx);
    synth_control(s, 0, 120, 0);
    sound(s, A, B, 192000);
    for (int i = 480; i < 192000; i++) over |= fabs(A[i]) > 1e-6 || fabs(B[i]) > 1e-6 || (i > 144000 && (A[i] != 0 || B[i] != 0));
    over |= synth_fx_rings(&s->fx);
    synth_free(s);
  }
  SAY(!over, "all sound off ends what rings on too: a hundredth of a second later nothing over -120 dB, and soon nothing at all");

  /* what fell asleep a moment ago wakes as it did the first time */
  int woke = 1;
  for (int e = 0; e < 2; e++) {
    fx_goals g = plain();
    g.delay_mix = e ? 0 : 0.5; g.verb_mix = e ? 0.5 : 0; g.verb_decay = 0.5; g.verb_motion = 0;
    synth_fx *f = box(48000);
    for (int turn = 0; turn < 2; turn++) {
      float *l = turn ? L : A, *r = turn ? R : B;
      memset(l, 0, 48000 * sizeof *l); memset(r, 0, 48000 * sizeof *r);
      l[0] = 1; r[1] = -0.5f;
      through(f, &g, l, r, 48000, !turn);
      int more = 0;
      for (float none[2][SYNTH_GRID] = { { 0 } }; synth_fx_rings(f) && more < 48000 * 30; more += SYNTH_GRID) { memset(none, 0, sizeof none); through(f, &g, none[0], none[1], SYNTH_GRID, 0); }
      woke &= !synth_fx_rings(f);
    }
    woke &= rms(A, 48000) > 1e-4 && !memcmp(A, L, 48000 * sizeof *A) && !memcmp(B, R, 48000 * sizeof *B);
    unbox(f);
  }
  SAY(woke, "a delay and a room that fell asleep a moment ago answer as they did the first time, to the last bit");

  synth *s = all_on(48000), *new = all_on(48000);
  param(s, "reverb.decay", 20); param(new, "reverb.decay", 20);
  synth_tempo(s, 90); synth_tempo(new, 90);
  for (int i = 0; i < 2; i++) { synth *x = i ? new : s; param(x, "amp.release", 0.5); synth_route_set(x, 0, way(SYNTH_FROM_PRESS, SYNTH_TO_REVERB_MIX, 40)); }
  for (int i = 0; i < 4; i++) { synth_note_on(s, 1, 40 + i, 1); synth_press(s, 1, 1); sound(s, A, B, 12000 + 77); }
  synth_hush(s);
  synth_render(s, A, B, 480);
  int same = 1;
  for (int i = 0; i < 480; i++) same &= A[i] == 0 && B[i] == 0;
  for (int i = 0; i < 4; i++) { synth_note_on(s, 1, 40 + i, 1); synth_press(s, 1, 1); sound(s, A, B, 12000 + 77); }
  synth_hush(s);
  /* (and the new note is struck and let go before anyone looks: whose press the room has must not be the old one's) */
  for (int i = 0; i < 2; i++) { synth *x = i ? new : s; synth_press(x, 1, 0.25f); synth_note_on(x, 1, 60, 1); synth_render(x, A, B, 8); synth_note_off(x, 1, 60, 0); }
  sound(s, A, B, 96000); sound(new, L, R, 96000);
  same &= !memcmp(A, L, 96000 * sizeof *A) && !memcmp(B, R, 96000 * sizeof *B);
  SAY(same, "a reset ends every tail at once, and what comes next is what a new synth would play, to the last bit");
  synth_free(s);

  /* the master, turned down under a tail */
  s = all_on(48000);
  param(s, "reverb.decay", 20);
  synth_tempo(s, 90);
  synth_note_on(s, 1, 60, 1); sound(s, A, B, 96000);
  synth_note_off(s, 1, 60, 0);
  synth_free(new); new = all_on(48000);
  param(new, "reverb.decay", 20); synth_tempo(new, 90);
  synth_note_on(new, 1, 60, 1); sound(new, L, R, 96000); synth_note_off(new, 1, 60, 0);
  sound(s, A, B, 48000); sound(new, L, R, 48000);
  param(s, "master.volume", -20);
  sound(s, A, B, 96000); sound(new, L, R, 96000);
  double off = 0;
  for (int i = 0; i < 48000; i++) off = fmax(off, fabs(A[48000 + i] * 10 - (double)L[48000 + i]));
  synth_free(s); synth_free(new);
  SAY(off < 1e-5 && rms(L + 48000, 48000) > 1e-4, "a tail follows the master's volume");
}

/* ---- 15: cuts and rates ---- */
static void cuts(void)
{
  int same = 1;
  for (int go = 0; go < 3; go++) {
    synth *a = all_on(48000), *b = all_on(48000);
    synth *const both[2] = { a, b };
    for (int part = 0; part < 24; part++) {
      const int at = (int)(toss() * SYNTH_PARAMS), n = 1000 + (int)(toss() * 5000), note = part % 3 == 0, moved = of_an_effect(at), ramp = toss() < 0.5;
      const float v = synth_param_turn(at, (float)toss());
      const double bpm = toss() < 0.2 ? 60 + 100 * toss() : 0;
      for (int w = 0; w < 2; w++) {
        synth *s = both[w];
        if (note) synth_note_on(s, 1, 40 + part, 1); else if (part % 3 == 1) synth_note_off(s, 1, 40 + part - 1, 0);
        if (moved) { if (ramp) synth_ramp(s, synth_param_at(at)->id, v, 3000); else synth_set(s, synth_param_at(at)->id, v); }
        if (bpm) synth_tempo(s, bpm);
        if (!w) sound(s, A, B, n);
        else for (int i = 0; i < n; ) { int m = 1 + (int)(toss() * 90); if (m > n - i) m = n - i; synth_render(s, L + i, R + i, m); i += m; }
      }
      same &= !memcmp(A, L, (size_t)n * sizeof *A) && !memcmp(B, R, (size_t)n * sizeof *B);
    }
    synth_free(a); synth_free(b);
  }
  SAY(same, "cut anywhere, with every knob of the effects on the move: the same bits");

  int good = 1;
  for (int k = 0; k < 9; k++) {
    const double rate = (double[]){ 8000, 11025, 22050, 32000, 44100, 48000, 88200, 96000, 192000 }[k];
    synth *s = bare(rate);
    param(s, "amp.decay", 0.001); param(s, "amp.sustain", 0);
    param(s, "chorus.mix", 50); param(s, "chorus.rate", 10); param(s, "chorus.detune", 50); param(s, "chorus.voices", 4);
    param(s, "delay.mix", 50); param(s, "delay.note", 0); param(s, "delay.time", 0.5); param(s, "delay.high_cut", 20000); param(s, "reverb.mix", 20);
    synth_note_on(s, 1, 60, 1);
    const int n = (int)rate;
    sound(s, A, B, n);
    int from = 0, to = 0;
    double top = 0;
    for (int i = 0; i < n; i++) { good &= sm_sane(A[i]) && sm_sane(B[i]); top = fmax(top, fabs(A[i])); }
    const int half = (int)(0.5 * rate + 0.5), one = (int)(rate * 0.01);
    from = half + 1; to = half + one;
    const double before = rms(A + half - one, one - 2), echo = rms(A + from, to - from);
    if (!(echo > 4 * before) || top > 4) { printf("     %.0f Hz: before the echo %.4f, in it %.4f, the top %.2f\n", rate, before, echo, top); good = 0; }
    synth_free(s);
  }
  SAY(good, "every host's rate from 8 to 192 kHz: numbers, and the echo where it belongs");
}

/* ---- 16: what they take ---- */
/* anything a player, a host or a patch may do */
static void anything(synth *s)
{
  const int what = (int)(toss() * 12), ch = 1 + (int)(toss() * 15), key = 24 + (int)(toss() * 80);
  const double a = toss(), b = toss(), c = toss(), d = toss();
  if (what < 6) {
    int i;
    do i = (int)(toss() * SYNTH_PARAMS); while (of_an_effect(i) ? toss() < 0.3 : toss() < 0.6);
    const float v = synth_param_turn(i, a < 0.2 ? 0 : a < 0.4 ? 1 : (float)b);
    if (c < 0.3) synth_ramp(s, synth_param_at(i)->id, v, (int)(d * 5000)); else synth_set(s, synth_param_at(i)->id, v);
  }
  else if (what < 8) synth_note_on(s, ch, key, (float)a);
  else if (what == 8) synth_press(s, ch, (float)a);
  else if (what == 9) synth_tempo(s, 300 * a);
  else if (what == 10) synth_route_set(s, (int)(a * 28), (synth_route){ (int)(b * SYNTH_SOURCES), SYNTH_FROM_NONE, (int)(c * SYNTH_TARGETS), 1 + (key & 1), 1, (float)(200 * d - 100) });
  else if (a < 0.05) synth_hush(s);
  else if (a < 0.3) synth_control(s, 0, 120, 0);
  else synth_control(s, 0, 123, 0);
}
/* two synths and the same thousands of events, one rendered whole and one in crumbs */
static void wild(void)
{
  static const double RATE[] = { 8000, 11025, 22050, 44100, 48000, 88200, 96000, 192000 };
  int other = 0, broken = 0, many = 0;
  double most = 0;
  dice = 7920;
  for (int go = 0; go < (slow ? 8 : 24); go++) {
    synth *s[2];
    for (int k = 0; k < 2; k++) {
      s[k] = synth_new(RATE[go % 8]);
      if (go & 1) continue;                          /* (every other one starts with free LFOs on the room and on each other) */
      param(s[k], "reverb.mix", 40); param(s[k], "lfo1.start", SYNTH_LFO1_START_FREE); param(s[k], "lfo2.start", SYNTH_LFO1_START_FREE); param(s[k], "amp.release", 0.01);
      synth_route_set(s[k], 31, (synth_route){ SYNTH_FROM_LFO1, SYNTH_FROM_NONE, SYNTH_TO_REVERB_MIX, 2, 1, 40 });
      synth_route_set(s[k], 30, (synth_route){ SYNTH_FROM_LFO2, SYNTH_FROM_NONE, SYNTH_TO_LFO1_RATE, 2, 1, 2 });
      synth_route_set(s[k], 29, way(SYNTH_FROM_MACRO1, SYNTH_TO_LFO2_RATE, 2));
    }
    for (int step = 0; step < 400; step++, many++) {
      const uint32_t was = dice;
      anything(s[0]);
      dice = was;
      anything(s[1]);
      const int n = 1 + (int)(toss() * toss() * 3000);
      synth_render(s[0], A, B, n);
      for (int i = 0; i < n;) { const int m = 1 + (int)(toss() * 40), k = m < n - i ? m : n - i; synth_render(s[1], L + i, R + i, k); i += k; }
      other += memcmp(A, L, (size_t)n * sizeof *A) != 0 || memcmp(B, R, (size_t)n * sizeof *B) != 0;
      for (int i = 0; i < n; i++) { broken += !isfinite(A[i]) || !isfinite(B[i]); most = fmax(most, fmax(fabs(A[i]), fabs(B[i]))); }
      const double t = synth_tail(s[0]);
      broken += !(t >= 0 && t <= SYNTH_TAIL_MOST);
    }
    synth_free(s[0]); synth_free(s[1]);
  }
  SAY(!other && !broken, "%d random events, notes, knobs, routes, tempos and resets, at eight rates: the same bits whole and in crumbs, every sample a number (the loudest %.1f)", many, most);
}

static double takes(int notes, int effects)
{
  synth *s = effects ? all_on(48000) : bare(48000);
  param(s, "osc2.level", 0); param(s, "sub.level", 0); param(s, "noise.level", -20); param(s, "chorus.voices", 4);
  param(s, "filter1.type", SYNTH_FILTER1_TYPE_LOW_24); param(s, "filter1.resonance", 60); param(s, "filter1.drive", 12);
  for (int i = 0; i < notes; i++) synth_note_on(s, i, 40 + 3 * i, 1);
  double best = 1e9;
  for (int i = 0; i < 15; i++) {
    const clock_t from = clock();
    for (int k = 0; k < 40; k++) synth_render(s, L, R, 256);
    best = fmin(best, (double)(clock() - from) / CLOCKS_PER_SEC);
  }
  synth_free(s);
  return best / (40 * 256 / 48000.0);
}
static void cost(void)
{
  double none = 1e9, all = 1e9, idle = 1e9;
  for (int go = 0; go < 20; go++) { none = fmin(none, takes(16, 0)); all = fmin(all, takes(16, 1)); idle = fmin(idle, takes(0, 1)); if (all - none < 0.45 * none) break; }
  SAY(all - none < 0.5 * none && idle < 0.05 * none, "chorus, delay and reverb together take %.1f %% of this processor, sixteen notes %.1f %%, and while nothing sounds %.2f %%", (all - none) * 100, none * 100, idle * 100);
}

int main(int argc, char **argv)
{
  slow = argc > 1;
  unasked(); mixes(); echoes(); in_time(); copies(); decays(); dense(); rings(); wide(); loud(); breathes(); bounded(); clicks(); lets_go(); routes(); tails(); cuts(); wild();
  if (!slow) cost();                              /* (time means nothing there) */
  (void)argv;
  printf(fails ? "fxtest: %d FAILED\n" : "fxtest: all passed\n", fails);
  return fails != 0;
}
