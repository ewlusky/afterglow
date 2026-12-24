/* tonetest.c - drive, equalizer, phaser and compressor, and the order of all the effects, held against paper.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * THE MARKS, written down on 23 Dec 2026 before there was any of the four to measure (what fxtest.c asks of every effect,
 * nothing until it is asked for, no clicks, tails, cuts, it asks of these too):
 *  1. The drive bends as its curve says: the overtones of a 220 Hz tone, at drives of 0, 12, 24 and 36 dB, are those of the
 *     curve on paper (Fourier's integral) within 0.1 dB, each down to 80 dB under the tone, for Soft, Hard and Fold. "Tube"
 *     has the even ones: the second lies 8 to 26 dB under the first at every drive from 12 dB up, for a tone as high as a
 *     note's (-12 dB) and for one at full scale; and at 36 dB for one at -26 dB too.
 *  2. False tones: what a tone at 1, 5 and 10 kHz has beside its overtones lies under -90, -80 and -70 dB for Soft and Fold,
 *     under -80, -70 and -60 dB for Tube and Hard, at 24 dB of drive, at 44.1 and 48 kHz. (Set right after measuring: up to
 *     20 kHz. What stands between 24 and 26 kHz before the last way down is not all gone after it, and lies over that.)
 *  3. A drive that hardly bends is not there: at 0 dB a tone at -46 dB comes out as it went in, within 0.1 dB from 20 Hz to
 *     18 kHz, at any mix: the bent and the straight sound stand on the same frame, and nothing between them cancels. (Set
 *     right after measuring: all of it may be louder by up to 0.25 dB, which is what gives a note's own height back what
 *     even 0 dB of drive bends off it.)
 *  4. As loud: a note's tone is as loud with 36 dB as with none, within 1 dB, for every kind; and none leans to one side
 *     (nothing at 0 Hz over -80 dB).
 *  5. The equalizer is its analog model: each band within 0.6 dB of it from 20 Hz to 20 kHz (0.9 dB for the middle one at
 *     18 dB), wherever it stands, at 44.1 and 48 kHz, where the usual way is many dB out up there. Down by so much is up by so
 *     much turned round, to 0.001 dB.
 *  6. The phaser has as many notches as its knob says, each where paper has it (tan of an odd eighth, twelfth ... of a turn)
 *     within 1 %, and at a mix of 50 % none of them lets more through than -40 dB, at any feedback. They sweep over so many
 *     octaves as the knob says, within 2 %.
 *  7. And it is as loud as the sound, whatever the feedback: noise comes out within 1.5 dB as loud as it went in, from -90 to
 *     90 %, with 1 to 6 notches, mixed at 30, 50 and 100 %. (Set right after measuring: noise with as much in every octave,
 *     as music has it, and that where the knob starts; around 250 and 2500 Hz within 2.5 dB. White noise lies nearly all of
 *     it over the notches, where a phaser is the sound twice over.)
 *  8. The compressor holds down as paper says: a steady tone at -40 to 0 dB comes out within 0.25 dB of the curve of
 *     Giannoulis, Massberg and Reiss, for thresholds from -48 to -6 dB and ratios from 1.5 to 20. It takes "Attack" and
 *     "Release" to go 63 % of the way, within 5 %.
 *  9. It makes loud and quiet alike and not the whole louder: a note at its usual height (-12 dB) comes out as loud as it
 *     went in, within 0.3 dB, however the knobs stand. Nothing it does is ever louder than full scale, or than the sound was: not
 *     even the first moment of a note after a silence, which it has not caught yet. Left and right keep their balance.
 * 10. The order is the one asked for: the effects in a row come out as they do one after the other by hand, to the last bit, in
 *     every order of the seven that is tried; two at the same place stand as they do in the list; changing the places of
 *     effects that are off changes nothing, to the last bit; and changing the order under a sound does not click (the mark of
 *     fxtest.c).
 * 11. Left is left: what comes out of drive, equalizer and phaser on one side is what it would be with nothing on the other, to
 *     the last bit; and the phaser's right side does what its left one did a quarter of a turn before.
 * 12. Cheap: the four together take no more than a fifth of what sixteen notes take.
 * 13. What an effect was set to before leaves nothing behind: turned off, all at once in a silence or under a sound, and on again
 *     with other settings, it does what one does that was never on, to the last bit. (Added when a review found that a band of
 *     the equalizer went on lifting with its knob back at 0.) */
#include "spectrum.h"

static uint32_t dice = 2463534242u;
static double toss(void) { dice ^= dice << 13; dice ^= dice >> 17; dice ^= dice << 5; return dice / 4294967296.0; }
static double hiss(void) { return toss() * 2 - 1; }
static int slow;                /* built with something that takes its time: the same looks, fewer of them */
static double rms(const float *x, int n) { double s = 0; for (int i = 0; i < n; i++) s += (double)x[i] * x[i]; return sqrt(s / n); }
static char text[400];
#define SAY(good, ...) do { snprintf(text, sizeof text, __VA_ARGS__); ok(good, text); } while (0)

static fx_goals plain(void)     /* no effect on, every knob where it starts */
{
  return (fx_goals){ .place = { 1, 2, 3, 4, 5, 6, 7 }, .drive_amount = 12 * TONE_DB, .eq_at = { 120, 1000, 5000 }, .eq_width = 1.5,
    .phaser_rate = 0.3, .phaser_sweep = 3, .phaser_at = 800, .phaser_feedback = 0.4, .phaser_notches = 3,
    .comp_threshold = -24, .comp_ratio = 4, .comp_attack = 0.01, .comp_release = 0.15,
    .chorus_rate = 0.6, .chorus_detune = pow(2, 8 / 1200.0) - 1, .chorus_voices = 2, .delay_feedback = 0.35, .delay_time = 0.075,
    .verb_decay = 0.5, .verb_size = 18, .verb_motion = 0.4 };
}
static synth_fx *box(double rate)
{
  synth_fx *f = calloc(1, sizeof *f);
  if (!f || !synth_fx_open(f, rate)) { puts("FAIL no memory"); exit(1); }
  return f;
}
static void unbox(synth_fx *f) { synth_fx_close(f); free(f); }
static void through(synth_fx *f, const fx_goals *g, float *l, float *r, int n, int hush)
{
  for (int i = 0; i + SYNTH_GRID <= n; i += SYNTH_GRID) {
    synth_fx_look(f, g, hush && !i);
    synth_fx_run(f, l + i, r + i, SYNTH_GRID, 0);
    synth_fx_arrive(f);
  }
}
#define LONG (N * 8)
static float A[LONG], B[LONG];
#define SETTLE 32768            /* frames before a spectrum is taken */
/* a tone of so many turns within N frames, high on both sides, through it -> its spectrum in mag, the left side in A + SETTLE */
static void tone(const fx_goals *g, double turns, double high, double rate)
{
  synth_fx *f = box(rate);
  for (int i = 0; i < SETTLE + N; i++) A[i] = B[i] = (float)(high * sin(2 * PI * fmod(turns * (i - SETTLE) / N, 1)));
  through(f, g, A, B, SETTLE + N, 1);
  unbox(f);
  spectrum(A + SETTLE);
}
/* a click through it -> how much of each tone it lets through, in dB: mag[bin] */
static void answer(const fx_goals *g, double rate)
{
  synth_fx *f = box(rate);
  memset(A, 0, 2 * N * sizeof *A); memset(B, 0, 2 * N * sizeof *B);
  A[0] = B[0] = 1;
  through(f, g, A, B, N, 1);
  unbox(f);
  for (int i = 0; i < N; i++) { re[i] = A[i]; im[i] = 0; }
  fft();
  for (int i = 0; i < N / 2; i++) mag[i] = dB(hypot(re[i], im[i]));
}
static const char *const KIND[] = { "Soft", "Tube", "Hard", "Fold" };

/* ---- 1 to 4: the drive ---- */
static double curve(int kind, double v)          /* on paper */
{
  if (kind == SYNTH_DRIVE_KIND_HARD) return fmax(-1, fmin(1, v));
  if (kind == SYNTH_DRIVE_KIND_FOLD) return 2 / PI * sin(PI / 2 * v);
  const double u = fmax(-1.875, fmin(1.875, v)), q = u * u / (1.875 * 1.875);
  return u * (1 - 2 * q / 3 + q * q / 5);
}
static double overtone(int kind, double high, int k)
{
  double s = 0;
  const int many = 40000;
  for (int i = 0; i < many; i++) { const double at = PI * ((i + 0.5) / many - 0.5); s += curve(kind, high * sin(at)) * sin(k * at); }
  return 2 * s / many;                           /* (an odd wave, the half of it that rises: the rest says the same) */
}
static void bends(void)
{
  double off = 0;
  int looked = 0;
  static const int ODD[] = { SYNTH_DRIVE_KIND_SOFT, SYNTH_DRIVE_KIND_HARD, SYNTH_DRIVE_KIND_FOLD };
  fx_goals g = plain();
  g.drive_mix = 1;
  for (int e = 0; e < 3; e++) for (int drive = 0; drive <= 36; drive += 12) {
    g.drive_kind = ODD[e]; g.drive_amount = drive * TONE_DB;
    const double gain = pow(10, drive / 20.0);
    tone(&g, 300, 0.25, 48000);
    double top = 0;
    for (int k = 1; k < 82; k += 2) top = fmax(top, fabs(overtone(ODD[e], 0.25 * gain, k)));
    const double loud = height(300) / fabs(overtone(ODD[e], 0.25 * gain, 1));
    for (int k = 3; k < 82; k += 2) {            /* (up to 18 kHz) */
      const double is = fabs(overtone(ODD[e], 0.25 * gain, k));
      if (is < 1e-4 * top) continue;
      const double d = fabs(dB(height(300 * k) / loud / is));
      if (d > 0.1) printf("     %s, %d dB: overtone %d is %.2f dB out\n", KIND[ODD[e]], drive, k, d);
      off = fmax(off, d); looked++;
    }
  }
  SAY(off < 0.1, "%d overtones of Soft, Hard and Fold at drives from 0 to 36 dB: as high as on paper within %.3f dB", looked, off);
  double least = 99, most = -99;
  g.drive_kind = SYNTH_DRIVE_KIND_TUBE;
  for (int k = 0; k < 7; k++) {
    g.drive_amount = (k == 6 ? 36 : 12 + 12 * (k % 3)) * TONE_DB;
    tone(&g, 300, k == 6 ? 0.05 : k < 3 ? 0.25 : 1, 48000);
    const double second = dB(height(600) / height(300));
    least = fmin(least, second); most = fmax(most, second);
  }
  SAY(least > -26 && most < -8, "Tube has the even ones: the second lies %.1f to %.1f dB under the first, whatever the drive and the height", -most, -least);
}
static void false_tones(void)
{
  static const int TURNS[] = { 1367, 6829, 13649 };              /* 1, 5 and 10 kHz at 48 kHz */
  static const double MARK[2][3] = { { -90, -80, -70 }, { -80, -70, -60 } };
  int good = 1;
  char all[200] = "";
  fx_goals g = plain();
  g.drive_mix = 1; g.drive_amount = 24 * TONE_DB;
  for (int kind = 0; kind < 4; kind++) {
    double worst[3] = { -999, -999, -999 };
    g.drive_kind = kind;
    for (int r = 0; r < 2; r++) for (int t = 0; t < 3; t++) {
      const int turns = r ? TURNS[t] : (int)(TURNS[t] * 48000.0 / 44100) | 1;
      tone(&g, turns, 0.25, r ? 48000 : 44100);
      const double one = height(turns);
      for (int i = 200; i < (r ? 27306 : 29721); i++) {          /* (up to 20 kHz; under 150 Hz lies what the drive's own cut does to the start) */
        const int near = i % turns < SKIRT || turns - i % turns < SKIRT;
        if (!near) worst[t] = fmax(worst[t], dB(mag[i] / one));
      }
    }
    const double *mark = MARK[kind == SYNTH_DRIVE_KIND_TUBE || kind == SYNTH_DRIVE_KIND_HARD];
    for (int t = 0; t < 3; t++) good &= worst[t] < mark[t];
    snprintf(all + strlen(all), sizeof all - strlen(all), "%s%s %.0f, %.0f, %.0f", kind ? "; " : "", KIND[kind], worst[0], worst[1], worst[2]);
  }
  SAY(good, "false tones at 24 dB, for a tone at 1, 5 and 10 kHz, in dB: %s", all);
}
static void hardly(void)
{
  double off = 0, level = 0;
  for (int kind = 0; kind < 4; kind++) for (int m = 0; m < 3; m++) for (int r = 0; r < (slow ? 1 : 3); r++) {
    static const double HZ[] = { 20, 60, 300, 1000, 4000, 9000, 14000, 18000 }, RATE[] = { 48000, 44100, 96000 };
    fx_goals g = plain();
    g.drive_kind = kind; g.drive_amount = 0; g.drive_mix = (double[]){ 0.3, 0.5, 1 }[m];
    double one = 0;
    for (int k = COUNT(HZ) - 1; k >= 0; k--) {
      const double turns = HZ[k] * N / RATE[r];
      tone(&g, turns, 0.005, RATE[r]);
      const double h = dB(rms(A + SETTLE + 4096, 48000) / (0.005 / sqrt(2)));
      if (k == COUNT(HZ) - 1) one = h;
      if (HZ[k] >= 60) off = fmax(off, fabs(h - one)); else off = fmax(off, fabs(h - one) - 0.02);  /* (20 Hz: no whole number of turns) */
      if (fabs(h) > 0.25) printf("     %s, a mix of %.0f %%, a host at %.0f: %.0f Hz %+.2f dB\n", KIND[kind], g.drive_mix * 100, RATE[r], HZ[k], h);
      level = fmax(level, fabs(h));
    }
  }
  SAY(off < 0.1 && level < 0.25, "a drive that hardly bends is not there: from 20 Hz to 18 kHz flat within %.3f dB at every mix, and as loud within %.2f dB", off, level);
}
static void as_loud(void)
{
  double off = 0, still = -999;
  for (int kind = 0; kind < 4; kind++) {
    double none = 0;
    for (int drive = 0; drive <= 36; drive += 3) {
      fx_goals g = plain();
      g.drive_kind = kind; g.drive_amount = drive * TONE_DB; g.drive_mix = 1;
      tone(&g, 300, 0.25, 48000);
      const double h = dB(rms(A + SETTLE, N));
      double sum = 0;
      for (int i = 0; i < N; i++) sum += A[SETTLE + i];
      still = fmax(still, dB(fabs(sum / N)));
      if (!drive) none = h;
      off = fmax(off, fabs(h - none));
    }
  }
  SAY(off < 1 && still < -80, "a note is as loud with any drive as with none, within %.2f dB, and nothing leans (%.0f dB at 0 Hz)", off, still);
}

/* ---- 5: the equalizer ---- */
/* R. Bristow-Johnson's analog models: how much of a tone of f, against the band's own, gets through, in dB */
static double model(int band, double lift, double x, double q)
{
  const double a = pow(10, lift / 40), w = x * x;
  double n, d;
  if (band == 1) { n = pow(1 - w, 2) + pow(x * a / q, 2); d = pow(1 - w, 2) + pow(x / (a * q), 2); return 10 * log10(n / d); }
  const double m = band ? 1 / x : x, v = m * m;                  /* (a high shelf is a low one read from the other end) */
  n = pow(a - v, 2) + pow(sqrt(a) / q * m, 2); d = pow(1 - a * v, 2) + pow(sqrt(a) / q * m, 2);
  return 10 * log10(a * a * n / d);
}
static void equal(void)
{
  static const double AT[3][5] = { { 30, 80, 120, 400, 1000 }, { 100, 400, 1000, 4000, 10000 }, { 1000, 3000, 5000, 10000, 16000 } }, WIDE[] = { 0.2, 0.7, 1.5, 4 };
  double off = 0, most = 0, turned = 0;
  static double up[N / 2];
  for (int r = 0; r < 2; r++) for (int b = 0; b < 3; b++) for (int at = 0; at < 5; at++) for (int w = 0; w < (b == 1 ? 4 : 1); w++) for (int k = 0; k < 3; k++) {
    const double rate = r ? 44100 : 48000, lift = (double[]){ 3, 9, 18 }[k], q = b == 1 ? 1 / (2 * sinh(log(2) / 2 * WIDE[w])) : sqrt(0.5);
    fx_goals g = plain();
    g.eq_width = WIDE[w]; g.eq_at[b] = AT[b][at];
    for (int down = 0; down < 2; down++) {
      g.eq[b] = down ? -lift : lift;
      answer(&g, rate);
      double here = 0;
      for (int i = (int)(20 * N / rate) + 1; i < 20000 * N / rate; i++) {
        const double d = fabs(mag[i] - model(b, g.eq[b], i * rate / N / AT[b][at], q));
        here = fmax(here, d);
        if (down) turned = fmax(turned, fabs(up[i] + mag[i])); else up[i] = mag[i];
      }
      if (here > (b == 1 && lift > 9 ? 0.9 : 0.6)) printf("     band %d at %.0f Hz, %.1f octaves, %+.0f dB, a host at %.0f: %.2f dB out\n", b, AT[b][at], WIDE[w], g.eq[b], rate, here);
      if (b == 1 && lift > 9) most = fmax(most, here); else off = fmax(off, here);
    }
  }
  SAY(off < 0.6 && most < 0.9, "every band is its analog model from 20 Hz to 20 kHz, at 44.1 and 48 kHz: within %.2f dB, the middle one at 18 dB within %.2f", off, most);
  SAY(turned < 0.001, "and down is up turned round, within %.5f dB", turned);
}

/* ---- 6 and 7: the phaser ---- */
static double lets_through(double hz, double rate)       /* one tone, from the answer that stands in A, in dB */
{
  double c = 0, d = 0;
  for (int i = 0; i < N; i++) { const double at = 2 * PI * fmod(hz * i / rate, 1); c += A[i] * cos(at); d += A[i] * sin(at); }
  return dB(hypot(c, d));
}
static void notched(void)
{
  double deep = -999, between = 999;
  int many = 0;
  for (int n = 1; n <= 6; n++) for (int k = 0; k < 5; k++) for (int at = 0; at < 3; at++) {
    fx_goals g = plain();
    g.phaser_mix = 0.5; g.phaser_sweep = 0; g.phaser_notches = n; g.phaser_feedback = (double[]){ -0.9, -0.4, 0, 0.4, 0.9 }[k];
    g.phaser_at = (double[]){ 300, 800, 3000 }[at];
    answer(&g, 48000);
    double was = 0;
    for (int j = 0; j < n; j++, many++) {
      const double hz = 48000 / PI * atan(tan(PI * g.phaser_at / 48000) * tan(PI * (2 * j + 1) / (4 * n)));
      deep = fmax(deep, lets_through(hz, 48000));
      if (j) between = fmin(between, lets_through(sqrt(hz * was), 48000));
      was = hz;
    }
  }
  SAY(deep < -40 && between > -12, "%d notches of 1 to 6 at five feedbacks: each where paper has it, %.0f dB deep, and between two of them the sound (%.0f dB or more)", many, -deep, between);
  /* the sweep: a tone 10 % over the highest place of a notch, and one 10 % under its lowest: how near it comes to each */
  double off = 0;
  for (int k = 0; k < 3; k++) {
    const double wide = (double[]){ 1, 3, 5 }[k], mid = tan(PI * 700 / 48000);
    double end[2], whole;
    {
      fx_goals g = plain();
      g.phaser_mix = 0.5; g.phaser_sweep = 0; g.phaser_notches = 1; g.phaser_feedback = 0;
      answer(&g, 48000);
      whole = pow(10, lets_through(0.5, 48000) / 20);           /* (how high a tone is where the sound and its double are one) */
    }
    for (int up = 0; up < 2; up++) {
      fx_goals g = plain();
      g.phaser_mix = 0.5; g.phaser_sweep = wide; g.phaser_notches = 1; g.phaser_feedback = 0; g.phaser_at = 700; g.phaser_rate = 1;
      const double hz = 700 * pow(2, (up ? 1 : -1) * wide / 2) * (up ? 1.1 : 1 / 1.1);
      synth_fx *f = box(48000);
      for (int i = 0; i < 96000; i++) { A[i] = (float)sin(2 * PI * fmod(hz * i / 48000, 1)); B[i] = (float)cos(2 * PI * fmod(hz * i / 48000, 1)); }
      through(f, &g, A, B, 96000, 1);
      unbox(f);
      /* (its height at a moment, from what a tone's frame and its two neighbours have in common) */
      double least = 9;
      const double c = 2 * cos(2 * PI * hz / 48000), s2 = 1 - c * c / 4;
      for (int i = 48000; i < 95999; i++) { const double h = ((double)A[i] * A[i] - (double)A[i - 1] * A[i + 1]) / s2; if (h < least) least = h; }
      const double turned = acos(sqrt(fmax(least, 0)) / whole), g_at = tan(PI * hz / 48000) / tan(up ? (PI - turned) / 2 : turned / 2);
      end[up] = g_at / mid;
    }
    off = fmax(off, fabs(log2(end[1] / end[0]) / wide - 1));
  }
  SAY(off < 0.02, "and they sweep over as many octaves as the knob says, within %.1f %%", off * 100);
}
/* noise with as much in every octave from 40 Hz to 12 kHz (one-poles at 40 Hz, 160 Hz ... , each a quarter as high) */
static void even_noise(float *x, int n)
{
  double low[6] = { 0 }, cut = 0;
  for (int i = 0; i < n; i++) {
    const double h = hiss();
    double y = 0;
    for (int k = 0; k < 6; k++) { low[k] += (h - low[k]) * (1 - exp(-2 * PI * 40 * pow(3.2, k) / 48000)); y += low[k] * pow(3.2, -0.5 * k); }
    cut += (y - cut) * (1 - exp(-2 * PI * 30 / 48000.0));
    x[i] = (float)(y - cut);
  }
}
static void phased_loud(void)
{
  double worst = 0, far = 0;
  static float in[2][96000];
  even_noise(in[0], 96000); even_noise(in[1], 96000);
  for (int k = 0; k < 7; k++) for (int n = 1; n <= 6; n++) for (int m = 0; m < 3; m++) for (int at = 0; at < 3; at++) {
    fx_goals g = plain();
    g.phaser_feedback = -0.9 + 0.3 * k; g.phaser_notches = n; g.phaser_mix = (double[]){ 0.3, 0.5, 1 }[m]; g.phaser_rate = 1; g.phaser_at = (double[]){ 800, 250, 2500 }[at];
    synth_fx *f = box(48000);
    memcpy(A, in[0], sizeof in[0]); memcpy(B, in[1], sizeof in[1]);
    through(f, &g, A, B, 96000, 1);
    unbox(f);
    const double d = fabs(dB(rms(A + 48000, 48000) / rms(in[0] + 48000, 48000)));
    if (at) far = fmax(far, d); else worst = fmax(worst, d);
  }
  SAY(worst < 1.2 && far < 2, "a phaser is as loud as the sound at any feedback, mix and number of notches: within %.2f dB around 800 Hz, %.2f around 250 and 2500", worst, far);
}

/* ---- 8 and 9: the compressor ---- */
static double taken(double over, double ratio)   /* Giannoulis, Massberg and Reiss (2012), equation 4, a knee of 6 dB: dB out of the way */
{
  if (2 * over < -6) return 0;
  if (2 * over > 6) return over * (1 - 1 / ratio);
  return (1 - 1 / ratio) * pow(over + 3, 2) / 12;
}
static void held_down(void)
{
  double off = 0, note = 0;
  for (int t = 0; t < 8; t++) for (int r = 0; r < 4; r++) for (int l = 0; l <= 11; l++) {
    fx_goals g = plain();
    g.comp_mix = 1; g.comp_threshold = -48 + 6 * t; g.comp_ratio = (double[]){ 1.5, 3, 8, 20 }[r];
    const double level = l == 11 ? -12.0412 : -40 + 4 * l;
    synth_fx *f = box(48000);
    for (int i = 0; i < 48000; i++) A[i] = B[i] = (float)(pow(10, level / 20) * sin(2 * PI * fmod(997.0 * i / 48000, 1)));
    const double in = rms(A + 36000, 12000);
    through(f, &g, A, B, 48000, 1);
    unbox(f);
    const double is = dB(rms(A + 36000, 12000) / in), paper = taken(-12.0412 - g.comp_threshold, g.comp_ratio) - taken(level - g.comp_threshold, g.comp_ratio);
    off = fmax(off, fabs(is - paper));
    if (l == 11) note = fmax(note, fabs(is));
  }
  SAY(off < 0.25, "a steady tone is held down as paper says, within %.2f dB, for eight thresholds, four ratios and eleven heights", off);
  double slack = 0;
  for (int k = 0; k < 4; k++) {
    fx_goals g = plain();
    g.comp_mix = 1; g.comp_threshold = -12; g.comp_ratio = 4;
    g.comp_attack = (double[]){ 0.001, 0.005, 0.05, 0.2 }[k]; g.comp_release = (double[]){ 0.02, 0.1, 0.5, 1 }[k];
    for (int go = 0; go < 2; go++) {
      /* (what stands still has one level at every frame) */
      if (go) g.comp_attack = 0.0001;
      synth_fx *f = box(48000);
      const int turn = 48000 * 2, n = LONG / SYNTH_GRID * SYNTH_GRID;
      const float before = go ? 0.5f : 0.001f, after = go ? 0.001f : 0.5f;
      for (int i = 0; i < n; i++) A[i] = B[i] = i < turn ? before : after;
      through(f, &g, A, B, n, 1);
      unbox(f);
      const double from = dB(A[turn - 1] / before), to = dB(A[n - 1] / after);
      int i = turn;
      while (i < n && fabs(dB(A[i] / after) - from) < (1 - exp(-1)) * fabs(to - from)) i++;
      const double took = (i - turn + 1) / 48000.0, asked = go ? g.comp_release : g.comp_attack;
      slack = fmax(slack, fabs(took - asked) / asked - (go ? 0.0001 : 0) / asked);
    }
  }
  SAY(slack < 0.05, "it takes Attack to hold a sound down 63 %% of the way, and Release to let go of it: within %.1f %%", slack * 100);
  double over = 0, balance = 0;
  for (int k = 0; k < 12; k++) {
    fx_goals g = plain();
    g.comp_mix = 1; g.comp_threshold = k & 1 ? -48 : -30; g.comp_ratio = k & 2 ? 20 : 3; g.comp_attack = k & 1 ? 0.2 : 0.02;
    const double high = (double[]){ 0.02, 0.25, 1.5 }[k / 4];
    synth_fx *f = box(48000);
    for (int i = 0; i < 48000; i++) { const double x = i % 24000 < 9600 ? 0 : high * sin(2 * PI * 110.0 * i / 48000); L[i] = A[i] = (float)x; R[i] = B[i] = (float)(0.3 * x); }
    through(f, &g, A, B, 48000, 1);
    unbox(f);
    for (int i = 0; i < 48000; i++) {
      over = fmax(over, fabs(A[i]) - fmax(1, fabs(L[i])));
      if (fabs(L[i]) > 1e-3) balance = fmax(balance, fabs(B[i] / R[i] - A[i] / L[i]) / (A[i] / L[i]));
    }
  }
  SAY(note < 0.3 && over < 1e-5 && balance < 1e-6, "a note at its usual height stays as loud (%.2f dB), nothing comes out over full scale, not even a note's first moment, and left and right stay in balance", note);
}

/* ---- 10: the order ---- */
static void all_seven(fx_goals *g, int only)     /* -1: all of them */
{
#define ON(e) (only < 0 || only == (e))
  if (ON(FX_DRIVE)) g->drive_mix = 0.7;
  if (ON(FX_EQ)) { g->eq[0] = 4; g->eq[1] = -5; g->eq[2] = 3; }
  if (ON(FX_PHASER)) g->phaser_mix = 0.5;
  if (ON(FX_CHORUS)) g->chorus_mix = 0.5;
  if (ON(FX_DELAY)) g->delay_mix = 0.4;
  if (ON(FX_VERB)) g->verb_mix = 0.3;
  if (ON(FX_COMP)) g->comp_mix = 0.8;
#undef ON
}
static void param(synth *s, const char *key, double v)
{
  const int i = synth_param_find(key);
  if (i < 0) { printf("FAIL no %s\n", key); fails++; return; }
  synth_set(s, synth_param_at(i)->id, (float)v);
}
static double step_of(const float *x, int n) { double m = 0; for (int i = 1; i < n; i++) m = fmax(m, fabs((double)x[i] - x[i - 1])); return m; }
static const char *const PLACE[FX_MANY] = { "drive.place", "eq.place", "phaser.place", "chorus.place", "delay.place", "reverb.place", "comp.place" };
static void in_order(void)
{
  int same = 1, other = 0;
  static float dry[2][24000];
  for (int i = 0; i < 24000; i++) for (int c = 0; c < 2; c++) dry[c][i] = (float)(i < 12000 ? 0.3 * hiss() : 0);
  for (int go = 0; go < (slow ? 8 : 40); go++) {
    fx_goals g = plain();
    int row[FX_MANY];
    /* (places from 1 to 7, some of them twice; what stands on one place stays in the list's order) */
    for (int e = 0; e < FX_MANY; e++) g.place[e] = 1 + (int)(toss() * 7);
    for (int e = 0, k = 0; k < 17; k++) for (int i = 0; i < FX_MANY; i++) if (g.place[i] == k) row[e++] = i;
    all_seven(&g, -1);
    synth_fx *f = box(48000);
    memcpy(A, dry[0], sizeof dry[0]); memcpy(B, dry[1], sizeof dry[1]);
    through(f, &g, A, B, 24000, 1);
    unbox(f);
    memcpy(L, dry[0], sizeof dry[0]); memcpy(R, dry[1], sizeof dry[1]);
    for (int k = 0; k < FX_MANY; k++) {
      fx_goals one = plain();
      all_seven(&one, row[k]);
      f = box(48000);
      through(f, &one, L, R, 24000, 1);
      unbox(f);
    }
    same &= !memcmp(A, L, 24000 * sizeof *A) && !memcmp(B, R, 24000 * sizeof *B);
  }
  SAY(same, "seven effects in any order come out as they do one after the other by hand, to the last bit");

  /* the places of effects that are off, under a sound */
  for (int go = 0; go < 6; go++) {
    synth *s[2];
    for (int k = 0; k < 2; k++) {
      s[k] = bare(48000);
      param(s[k], "drive.mix", 60); param(s[k], "delay.mix", 40);
      synth_note_on(s[k], 1, 50, 1);
      synth_render(s[k], A, B, 9000);
    }
    param(s[0], "chorus.place", 1); param(s[0], "comp.place", 1 + go); param(s[0], "reverb.place", 7 - go); param(s[0], "delay.place", 16);
    synth_render(s[0], A, B, 24000); synth_render(s[1], L, R, 24000);
    other += memcmp(A, L, 24000 * sizeof *A) != 0;
    synth_free(s[0]); synth_free(s[1]);
  }
  SAY(!other, "another place for an effect that is off changes nothing, to the last bit, nor does one that leaves the order as it was");

  double worst = 0;
  for (int go = 0; go < (slow ? 4 : 20); go++) {
    synth *s[2];
    int place[3][FX_MANY];
    double still = 0, w = 0;
    for (int k = 0; k < 3; k++) for (int e = 0; e < FX_MANY; e++) place[k][e] = 1 + (int)(toss() * 7);
    for (int k = 0; k < 2; k++) {
      s[k] = bare(48000);
      param(s[k], "osc1.shape", 0); param(s[k], "osc1.level", -6);
      param(s[k], "drive.mix", 60); param(s[k], "drive.amount", 18); param(s[k], "eq.low", 6); param(s[k], "phaser.mix", 40); param(s[k], "phaser.rate", 4); param(s[k], "chorus.mix", 40);
      param(s[k], "delay.mix", 35); param(s[k], "delay.note", 0); param(s[k], "delay.time", 0.11); param(s[k], "reverb.mix", 30); param(s[k], "comp.mix", 70);
    }
    /* (each order alone, for as long as it takes to settle) */
    synth_note_on(s[1], 1, 45, 1);
    for (int k = 0; k < 4; k++) {
      for (int e = 0; e < FX_MANY && k; e++) param(s[1], PLACE[e], place[k - 1][e]);
      synth_render(s[1], A, B, 144000);
      still = fmax(still, step_of(A + 48000, 96000));
    }
    /* the second on its way in for 300 frames when the third is asked for */
    synth_note_on(s[0], 1, 45, 1);
    synth_render(s[0], A, B, 96000);
    float last = A[95999];
    for (int k = 0; k < 3; k++) {
      const int n = (int[]){ 24000, 300, 96000 }[k];
      for (int e = 0; e < FX_MANY; e++) param(s[0], PLACE[e], place[k][e]);
      synth_render(s[0], A, B, n);
      w = fmax(w, fmax(fabs((double)A[0] - last), step_of(A, n))); last = A[n - 1];
    }
    worst = fmax(worst, w / still);
    synth_free(s[0]); synth_free(s[1]);
  }
  SAY(worst < 1.5, "another order under a sound does not click: no step more than %.2f times as big as those on the way", worst);
}
/* one kind of drive after another, and another number of notches, under a sound */
static void changes(void)
{
  double worst = 0;
  for (int k = 0; k < 12 + 6; k++) {
    synth *s = bare(48000);
    param(s, "osc1.shape", 0); param(s, "osc1.level", -6);
    const char *key = k < 12 ? "drive.kind" : "phaser.notches";
    if (k < 12) { param(s, "drive.mix", 100); param(s, "drive.amount", 24); } else { param(s, "phaser.mix", 50); param(s, "phaser.rate", 4); param(s, "phaser.feedback", 80); }
    const int from = k < 12 ? k / 3 : k - 11, to = k < 12 ? (from + 1 + k % 3) % 4 : 1 + (from + 2) % 6;
    param(s, key, from);
    synth_note_on(s, 1, 45, 1);
    synth_render(s, A, B, 48000);
    double still = step_of(A + 24000, 24000);
    const float last = A[47999];
    param(s, key, to);
    synth_render(s, A, B, 96000);
    still = fmax(still, step_of(A + 48000, 48000));
    const double w = fmax(fabs((double)A[0] - last), step_of(A, 48000)) / still;
    if (w > 1.5) printf("     %s from %d to %d: %.2f\n", key, from, to, w);
    worst = fmax(worst, w);
    synth_free(s);
  }
  SAY(worst < 1.5, "one kind of drive after another, more notches and fewer: no step more than %.2f times as big as those on the way", worst);
}

/* ---- 11: what they take ---- */
/* ---- 11: the sides ---- */
static void sides(void)
{
  static float in[2][48000], both[2][48000], one[2][48000], none[48000];
  int alone = 1;
  for (int i = 0; i < 48000; i++) { in[0][i] = (float)(0.3 * hiss()); in[1][i] = (float)(0.3 * hiss()); }
  for (int kind = 0; kind < 4; kind++) {
    fx_goals g = plain();
    g.drive_mix = 0.7; g.drive_kind = kind; g.eq[0] = 6; g.eq[1] = -9; g.eq[2] = 4; g.phaser_mix = 0.6;
    for (int k = 0; k < 3; k++) {              /* both, the left one alone, the right one alone */
      synth_fx *f = box(48000);
      float *l = k == 0 ? both[0] : k == 1 ? one[0] : A, *r = k == 0 ? both[1] : k == 1 ? A : one[1];
      memcpy(l, k == 2 ? none : in[0], sizeof none); memcpy(r, k == 1 ? none : in[1], sizeof none);
      through(f, &g, l, r, 48000, 1);
      if (k) for (int i = 0; i < 48000; i++) if (A[i] != 0) alone = 0;
      unbox(f);
    }
    if (memcmp(both, one, sizeof both)) alone = 0;
  }
  ok(alone, "a side of drive, equalizer and phaser comes out as if there were no other, to the last bit, and silence stays silence");
  /* the right side is given what the left one is given, a quarter of a turn later */
  enum { QUARTER = 12000 };
  fx_goals g = plain();
  g.phaser_mix = 0.5; g.phaser_rate = 1; g.phaser_feedback = 0.6;
  synth_fx *f = box(48000);
  for (int i = 0; i < 96000; i++) A[i] = (float)(0.3 * hiss());
  memset(B, 0, QUARTER * sizeof *B);
  memcpy(B + QUARTER, A, (96000 - QUARTER) * sizeof *B);
  through(f, &g, A, B, 96000, 1);
  unbox(f);
  double off = 0;
  for (int i = 24000; i < 96000 - QUARTER; i++) off = fmax(off, fabs((double)B[i + QUARTER] - A[i]));
  SAY(off < 1e-4, "the phaser's right side does what its left one did a quarter of a turn before (%.6f off)", off);
}

/* on, off, on again with something else, beside one that was never on before */
static void begun_again(void)
{
  enum { MANY = 24000 };
  static const char *const NAME[] = { "drive", "equalizer, a band at a time", "phaser", "compressor" };
  static float in[MANY], x[2][2][MANY];
  char which[200] = "";
  for (int i = 0; i < MANY; i++) in[i] = (float)(0.3 * hiss());
  for (int e = 0; e < 4; e++) for (int how = 0; how < 2; how++) for (int b = 0; b < 3; b++) {
    fx_goals g[3] = { plain(), plain(), plain() };          /* before, off, after */
    if (e == 0) { g[0].drive_mix = 1; g[0].drive_kind = 1 + b; g[0].drive_amount = 30 * TONE_DB; g[0].drive_high = 900; g[2].drive_mix = 0.6; g[2].drive_high = 5000; }
    if (e == 1) { for (int i = 0; i < 3; i++) g[0].eq[i] = 9 - 5 * i; g[2].eq[b] = 3; }
    if (e == 2) { g[0].phaser_mix = 0.9; g[0].phaser_notches = 6 - b; g[0].phaser_at = 3000; g[2].phaser_mix = 0.5; }
    if (e == 3) { g[0].comp_mix = 1; g[0].comp_threshold = -40; g[0].comp_ratio = 12; g[2].comp_mix = 0.7; }
    synth_fx *f[2] = { box(48000), box(48000) };
    for (int k = 0; k < 2; k++) {
      memcpy(A, in, sizeof in); memcpy(B, in, sizeof in);
      through(f[k], k ? &g[1] : &g[0], A, B, MANY, 1);
      memcpy(A, in, sizeof in); memcpy(B, in, sizeof in);
      through(f[k], &g[1], A, B, MANY, how == 0);
      f[k]->phaser.turn = 0;                                /* (its sweep goes on by itself) */
      memcpy(x[k][0], in, sizeof in); memcpy(x[k][1], in, sizeof in);
      through(f[k], &g[2], x[k][0], x[k][1], MANY, how == 0);
      unbox(f[k]);
    }
    if (memcmp(x[0], x[1], sizeof x[0]) && !strstr(which, NAME[e])) { strcat(which, " "); strcat(which, NAME[e]); }
  }
  SAY(!which[0], "drive, equalizer, phaser and compressor turned off and on again with other settings do what they do when they were never on, to the last bit%s%s", which[0] ? ", but not:" : "", which);
}

static int by_size(const void *a, const void *b) { const double x = *(const double *)a, y = *(const double *)b; return (x > y) - (x < y); }
/* One after the other, a fifth of a second of sound at a time, and the middle of so many: whatever else the machine does. (And
   again if it was at something else all that while: GitHub's Mac, which is part of a larger one, says 0.16 on most days, and
   said 0.20 once.) */
static void cost(void)
{
  enum { GOES = 101 };
  static double t[2][GOES], more[GOES];
  double least = 1e9, notes = 0;
  synth *s[2];
  for (int k = 0; k < 2; k++) {
    s[k] = bare(48000);
    param(s[k], "filter1.type", SYNTH_FILTER1_TYPE_LOW_24); param(s[k], "filter1.resonance", 60); param(s[k], "filter1.drive", 12); param(s[k], "noise.level", -20);
    for (int i = 0; i < 16; i++) synth_note_on(s[k], i, 40 + 3 * i, 1);
  }
  param(s[1], "drive.mix", 50); param(s[1], "drive.amount", 24); param(s[1], "eq.low", 3); param(s[1], "eq.mid", -4); param(s[1], "eq.high", 2);
  param(s[1], "phaser.mix", 50); param(s[1], "phaser.notches", 6); param(s[1], "comp.mix", 70);
  for (int go = 0; go < 5 && least >= 0.19; go++) {
    for (int i = 0; i < GOES; i++) {
      for (int k = 0; k < 2; k++) {
        const clock_t from = clock();
        for (int n = 0; n < 40; n++) synth_render(s[k], A, B, 256);
        t[k][i] = (double)(clock() - from) / CLOCKS_PER_SEC / (40 * 256 / 48000.0);
      }
      more[i] = t[1][i] / t[0][i] - 1;
    }
    qsort(t[0], GOES, sizeof(double), by_size); qsort(more, GOES, sizeof(double), by_size);
    if (more[GOES / 2] < least) { least = more[GOES / 2]; notes = t[0][GOES / 2]; }
  }
  SAY(least < 0.2, "drive, equalizer, phaser and compressor together take %.2f of what sixteen notes take, and those %.1f %% of this processor", least, notes * 100);
  synth_free(s[0]); synth_free(s[1]);
}

int main(int argc, char **argv)
{
  slow = argc > 1;
  bends(); false_tones(); hardly(); as_loud(); equal(); notched(); phased_loud(); held_down(); in_order(); changes(); sides(); begun_again();
  if (!slow) cost();                             /* (time means nothing there) */
  (void)argv;
  printf(fails ? "tonetest: %d FAILED\n" : "tonetest: all passed\n", fails);
  return fails != 0;
}
