/* triotest.c - TRIO on made-up presets: what the lab measured on the original, held as checks.
 *   triotest        every check; exit 0 when all pass
 * Each preset is written here, a few values over the lab's base (one sawtooth, the amp at -24 dB and +12 dB, no
 * filters, no effects): no preset of anyone's pack is in here. A check names the law it holds (trio.c, trio_move.h).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "../trio.h"
#include "../trio_int.h"
#include "../trio_move.h"
#include "../trio_filter.h"
#include "../trio_shaper.h"
#include "../trio_dirt.h"
#include "../trio_dice.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const BASE[][2] = {
  { "VoiceCount", "1" }, { "UnisonCount", "1" }, { "OscPitch", "+0.0000 st" }, { "OscFine", "+0.0000 st" },
  { "Amp", "-24.0000 dB" }, { "Level", "12.0000 dB" }, { "Pan", "C" },
  { "AmpA", "2.5 ms" }, { "AmpD", "1 s" }, { "AmpS", "100 %" }, { "AmpR", "5 ms" }, { "AmpMode", "Exp" },
  { "GlobalFxPower", "0" }, { "MasterVolume", "0.0000 dB" },
  { "Osc1Scale", "1 hm" }, { "Osc1Wave", "50 %" }, { "Osc1Sin", "off" }, { "Osc1Reset", "on" }, { "Osc1Level", "100 %" },
  { "Osc1Mix", "0 %" }, { "Osc1Key", "100 %" },
  { "Osc1FM2", "0 %" }, { "Osc2Scale", "1 hm" }, { "Osc2Wave", "0 %" }, { "Osc2Sin", "on" }, { "Osc2Level", "0 %" }, { "Osc3Wave", "0 %" }, { "Osc3Sin", "on" }, { "Osc3Level", "0 %" },
  { "Osc3Scale", "1 hm" }, { "Filt1Fm3", "0 %" },
  { "Filt1Pwr", "off" }, { "Filt1Mode", "L4:Svf" }, { "Filt1Res", "0 %" }, { "Filt1Drive", "0.0000 dB" }, { "Filt1Scale", "+0.0000 st" },
  { "Filt1Key", "0 %" }, { "Filt2Pwr", "off" }, { "Mix1Wet", "100 %" }, { "Mix1Dry", "0 %" }, { "Mix2Wet", "100 %" }, { "Mix2Dry", "0 %" },
};
#define NBASE (int)(sizeof BASE / sizeof *BASE)
#define RATE 44100
#define MAXN (RATE * 4)

static int fails, checks;
static void check(int ok, const char *what, const char *law, double got) {
  checks++;
  if (!ok) fails++;
  printf("%s %-58s %-34s (%.4g)\n", ok ? "ok  " : "FAIL", what, law, got);
}

/* a value as the file writes it: '>' as "&gt;" (the routings 1>2 and 2>1) */
static const char *esc(const char *v, size_t len) {
  static char b[2][128]; static int k; char *o = b[k ^= 1]; size_t n = 0;
  for (size_t i = 0; i < len && v[i] && n + 5 < sizeof b[0]; i++) { if (v[i] == '>') { memcpy(o + n, "&gt;", 4); n += 4; } else o[n++] = v[i]; }
  o[n] = 0; return o;
}
/* a preset: the base with some values changed, "Name=value;Name=value" */
static char *preset(const char *changes) {
  static char xml[16384]; size_t n = 0;
  n += (size_t)snprintf(xml + n, sizeof xml - n, "<SynthPreset version=\"2.0.0.0\"><SynthStringState name=\"synth_state\"><Cypher2>\n");
  for (int i = 0; i < NBASE; i++) {
    const char *v = BASE[i][1], *c = changes; char mine[96];
    size_t ln = strlen(BASE[i][0]);
    while (c && *c) {                                    /* a change of this name wins */
      const char *e = strchr(c, ';'); size_t len = e ? (size_t)(e - c) : strlen(c);
      if (len > ln && !strncmp(c, BASE[i][0], ln) && c[ln] == '=') { snprintf(mine, sizeof mine, "%.*s", (int)(len - ln - 1), c + ln + 1); v = mine; break; }
      c = e ? e + 1 : 0;
    }
    n += (size_t)snprintf(xml + n, sizeof xml - n, "  <SynthParamTuple name=\"%s\" val=\"%s\" />\n", BASE[i][0], esc(v, strlen(v)));
  }
  for (const char *c = changes; c && *c; ) {             /* a change of a name the base lacks (slots, Maths, ramp) is added */
    const char *e = strchr(c, ';'), *q = strchr(c, '='); size_t len = e ? (size_t)(e - c) : strlen(c); int known = 0;
    if (q && q < c + len) {
      for (int i = 0; i < NBASE; i++) if (strlen(BASE[i][0]) == (size_t)(q - c) && !strncmp(c, BASE[i][0], (size_t)(q - c))) known = 1;
      if (!known) n += (size_t)snprintf(xml + n, sizeof xml - n, "  <SynthParamTuple name=\"%.*s\" val=\"%s\" />\n", (int)(q - c), c, esc(q + 1, len - (size_t)(q - c) - 1));
    }
    c = e ? e + 1 : 0;
  }
  snprintf(xml + n, sizeof xml - n, "</Cypher2></SynthStringState></SynthPreset>\n");
  return xml;
}

/* one note (channel 2, key, full strike) from `on` to `off` seconds, rendered for `secs`, the left side */
static float *right;                       /* the right side of the last play */
static float *play(const char *changes, int key, double on, double off, double secs, int *unknown) {
  static float out[MAXN], r[MAXN];
  right = r;
  const char *xml = preset(changes); trio *t = trio_new(RATE); int n = (int)(secs * RATE), at = 0, a = (int)(on * RATE), b = (int)(off * RATE);
  if (!t || trio_load(t, xml, strlen(xml))) { printf("FAIL the preset did not load: %s\n", changes); exit(1); }
  if (unknown) *unknown = trio_unknown(t);
  if (n > MAXN) n = MAXN;
  while (at < n) {
    int m = n - at;
    if (at < a && a - at < m) m = a - at;
    else if (at < b && b - at < m) m = b - at;
    if (at == a) trio_note_on(t, 1, key, 1.0);
    if (at == b) trio_note_off(t, 1, key, 0.5);
    if (m > 512) m = 512;
    trio_render(t, out + at, r + at, m); at += m;
  }
  trio_free(t);
  return out;
}

/* the size of the overtone h of f over whole turns around time `at` (a single-bin DFT, two sides) */
static double part(const float *x, double f, double at, int turns) {
  int len = (int)(turns * RATE / f + 0.5), i0 = (int)(at * RATE) - len / 2; double re = 0, im = 0;
  for (int i = 0; i < len; i++) { double w = 2 * 3.14159265358979 * f * (i0 + i) / RATE; re += x[i0 + i] * cos(w); im += x[i0 + i] * sin(w); }
  return 2 * sqrt(re * re + im * im) / len;
}
static double mean(const float *x, double t0, double t1) {
  int a = (int)(t0 * RATE), b = (int)(t1 * RATE); double s = 0;
  for (int i = a; i < b; i++) s += x[i];
  return s / (b - a);
}
static double db(double a, double b) { return 20 * log10(a / b); }
/* the frequency around time `at`, from the rising zero crossings within `win` seconds */
static double freq(const float *x, double at, double win) {
  int a = (int)((at - win / 2) * RATE), b = (int)((at + win / 2) * RATE), k = 0; double first = 0, last = 0;
  for (int i = a; i < b; i++) if (x[i] < 0 && x[i + 1] >= 0) { double z = i + x[i] / (x[i] - x[i + 1]); if (!k++) first = z; last = z; }
  return k > 1 ? (k - 1) * RATE / (last - first) : 0;
}
/* the same with a straight line through the window taken off first: a note after a pause carries the dying offset of
   LAW start (LAW cuts at rest), which moves the crossings of a steady pitch */
static double freq_flat(const float *x, double at, double win) {
  int a = (int)((at - win / 2) * RATE), b = (int)((at + win / 2) * RATE), k = 0; double first = 0, last = 0, sx = 0, sy = 0, sxx = 0, sxy = 0, n = b - a + 1, m, c;
  for (int i = a; i <= b; i++) { double u = i - a; sx += u; sy += x[i]; sxx += u * u; sxy += u * x[i]; }
  m = (n * sxy - sx * sy) / (n * sxx - sx * sx); c = (sy - m * sx) / n;
#define FQ(i) (x[i] - (c + m * ((i) - a)))
  for (int i = a; i < b; i++) if (FQ(i) < 0 && FQ(i + 1) >= 0) { double z = i + FQ(i) / (FQ(i) - FQ(i + 1)); if (!k++) first = z; last = z; }
#undef FQ
  return k > 1 ? (k - 1) * RATE / (last - first) : 0;
}
static const double A4 = 440, C5 = 523.2511306;
#define LAW_C4_HZ 261.6255653

int main(void) {
  static float keep[MAXN];
  int unknown = -1; float *x;

  /* the reader */
  x = play("", 69, 0.1, 1.5, 2.0, &unknown);
  check(unknown == 0, "the made-up base preset is read whole", "trio_patch.c", unknown);
  {
    int quiet = 1, finite = 1;
    for (int i = 0; i < (int)(0.1 * RATE); i++) if (x[i] != 0) quiet = 0;
    for (int i = 0; i < 2 * RATE; i++) if (!isfinite(x[i])) finite = 0;
    check(quiet, "silent before the note", "", quiet);
    check(finite, "every sample a number", "", finite);
  }
  /* pitch: key 69 is A 440 */
  {
    double p = part(x, A4, 0.8, 40), lo = part(x, A4 * 0.95, 0.8, 40), hi = part(x, A4 * 1.05, 0.8, 40);
    check(p > 10 * lo && p > 10 * hi, "key 69 sounds at 440 Hz", "", p);
    /* a sawtooth's overtones fall as 1/n: the second is half the first (-6.02 dB) */
    check(fabs(db(part(x, 2 * A4, 0.8, 40), p) + 6.02) < 0.3, "the saw's second overtone 6 dB under the first", "trio_osc.h", db(part(x, 2 * A4, 0.8, 40), p));
    /* LAW start: the wave stands one size low and a cut of its own lets it back up (time constant about 58 ms) */
    {
      double size = p * 3.14159265358979 / 2;            /* a saw's peak, from its first overtone (2/pi of it) */
      double m2 = mean(x, 0.1 + 0.0025, 0.1 + 0.0025 + 1 / A4), m1 = mean(x, 1.0, 1.0 + 40 / A4);
      check(m2 < -0.85 * size && m2 > -1.0 * size, "the note starts one wave size low", "LAW start (trio.c)", m2 / size);
      check(fabs(m1) < 0.06 * size, "and is back at the middle a second later", "LAW start (trio.c)", m1 / size);
    }
    /* after the release (5 ms) the sound is exactly nothing: no tail of the note-start cut */
    {
      int zero = 1;
      for (int i = (int)(1.53 * RATE); i < 2 * RATE; i++) if (x[i] != 0) zero = 0;
      check(zero, "nothing at all once the release is over", "LAW start (trio.c)", zero);
    }
    memcpy(keep, x, sizeof(float) * 2 * RATE);
  }
  /* the same twice is the same */
  {
    int same = 1;
    x = play("", 69, 0.1, 1.5, 2.0, 0);
    for (int i = 0; i < 2 * RATE; i++) if (x[i] != keep[i]) same = 0;
    check(same, "a second render is the same to the last bit", "", same);
  }
  /* LAW out: the oscillator's Out fader is straight, 10 % = -20 dB */
  {
    double full = part(keep, A4, 0.8, 40), d;
    x = play("Osc1Level=10 %", 69, 0.1, 1.5, 2.0, 0); d = db(part(x, A4, 0.8, 40), full);
    check(fabs(d + 20) < 0.1, "Out 10 % is 20 dB under Out 100 %", "LAW out (trio.c)", d);
    /* the amp: +6 dB on Amp is twice the size, and so on up to +17 dB */
    x = play("Amp=-18.0000 dB", 69, 0.1, 1.5, 2.0, 0); d = db(part(x, A4, 0.8, 40), full);
    check(fabs(d - 6) < 0.05, "Amp -18 dB is 6 dB over Amp -24 dB", "", d);
    x = play("Amp=17.0000 dB", 69, 0.1, 1.5, 2.0, 0); d = db(part(x, A4, 0.8, 40), full);
    check(fabs(d - 40.95) < 0.015, "Amp +17 dB is 40.95 dB over -24 dB: the amp's bend takes 0.05 dB off a saw (lab `amp saw 17`)", "LAW amp bend", d);
    /* a sine at +17 dB: the oscillators' slow offset (LAW start) through the bend gives a 2nd overtone 60.7 dB under the
     * first in the original (lab `amp/amp sine 17`, 0.4 to 0.8 s into the note) */
    { const double C4 = 261.6256;
      x = play("Osc1Wave=0 %;Osc1Sin=on;Amp=17.0000 dB;Level=-6.0000 dB", 60, 0.1, 1.3, 1.6, 0);
      d = db(part(x, 2 * C4, 0.7, 80), part(x, C4, 0.7, 40));
      check(fabs(d + 60.7) < 1, "a sine at Amp +17 dB: its 2nd overtone 60.7 dB under the first, as the original's", "LAW amp bend", d); }
  }
  /* LAW env Linear: a straight line over the stage's time, the sustain a straight part of the height */
  {
    double top, d;
    x = play("AmpMode=Linear;AmpS=0 %", 72, 0.1, 1.5, 2.0, 0); top = part(x, C5, 0.105, 4);
    d = part(x, C5, 0.1025 + 0.5, 8) / top;
    check(fabs(d - 0.5) < 0.02, "Linear decay is half way down at half its time", "LAW env Linear", d);
    x = play("AmpMode=Linear;AmpS=25 %;AmpD=100 ms", 72, 0.1, 1.5, 2.0, 0);
    d = part(x, C5, 0.8, 40) / part(x, C5, 0.105, 4);
    check(fabs(d - 0.25) < 0.01, "Linear sustain 25 % is a quarter of the height", "LAW env sustain", d);
  }
  /* LAW env, the curved shapes: each a curve along the straight way (trio_move.h) */
  {
    double top, d;
    x = play("AmpMode=Cubic;AmpS=0 %", 72, 0.1, 1.8, 2.0, 0); top = part(x, C5, 0.105, 4);
    d = part(x, C5, 0.1025 + 1.0, 8) / top;
    check(fabs(d - 0.125) < 0.006, "Cubic decay is at 1/8 at the end of its time", "LAW env Cubic", d);
    x = play("AmpMode=Cubic;AmpA=500 ms", 72, 0.1, 1.8, 2.0, 0); top = part(x, C5, 1.0, 40);
    d = part(x, C5, 0.1 + 0.125, 4) / top;
    check(fabs(d - 0.875) < 0.01, "Cubic attack 500 ms is at 7/8 at 125 ms", "LAW env Cubic", d);
    d = part(x, C5, 0.1 + 0.26, 4) / top;
    check(fabs(d - 1) < 0.005, "and at the top half way", "LAW env Cubic", d);
    x = play("AmpMode=Natural;AmpR=1 s", 72, 0.1, 0.5, 2.0, 0); top = part(x, C5, 0.45, 20);
    d = part(x, C5, 0.5 + 1.2, 8) / top;
    check(fabs(d - 0.8 / 6) < 0.004, "Natural release ends in a straight tail, (2 - x)/6", "LAW env Natural", d);
    x = play("AmpMode=Exp;AmpR=1 s", 72, 0.1, 0.5, 2.0, 0); top = part(x, C5, 0.45, 20);
    d = 20 * log10(part(x, C5, 0.5 + 0.5, 8) / top);
    check(fabs(d + 16.16) < 0.3, "Exp release is 16.2 dB down half way", "LAW env Exp", d);
    /* LAW env plan (cypher2-q12 statements 1, 2): with S at rest a release of R from w0 is over at 2 R w0; when S moves
       in every block, even by a hair, it is planned again each block from the straight way left, and is over at about
       0.86 R w0 (the original's Dimension Art basses with a ramp or an LFO on S: 14 to 15 ms where at rest 28 to 30) */
    { double end[2];
      for (int mv = 0; mv < 2; mv++) {
        int b = (int)(1.0 * RATE), last = b; double pk = 0;
        x = play(mv ? "AmpMode=Natural;AmpS=70 %;AmpD=50 ms;AmpR=25 ms;AmpSMod1=71 %;ModSource0=Lfo1"
                    : "AmpMode=Natural;AmpS=70 %;AmpD=50 ms;AmpR=25 ms", 72, 0.1, 1.0, 1.2, 0);
        for (int i = b - RATE / 20; i < b; i++) pk = fmax(pk, fabs(x[i]));
        for (int i = b; i < (int)(1.2 * RATE); i++) if (fabs(x[i]) > pk * 0.00316) last = i;
        end[mv] = 1000.0 * (last - b) / RATE;
      }
      check(fabs(end[0] - 34.6) < 1 && fabs(end[1] - 15.8) < 1, "a release with S moving is over at 0.86 R w0, at rest at 2 R w0",
            "LAW env plan", end[1]); }
    /* the code reader's numbers (trio-lab `questions/cypher2-q7-answer.md`): the curves, and the blocks of the take
       `env Natural sustain 10` (A 2.5 ms, D 100 ms, S 10 %), whose first seven after the key are cut as below */
    { static const double Q[4] = { 0.05, 0.25, 0.5, 0.75 }, X[5] = { 0.05, 0.25, 0.5, 1, 1.5 };
      static const double RISE[3][4] = { { 0.0682, 0.3646, 0.75, 0.9271 }, { 0.2710, 0.8750, 1, 1 }, { 0.1555, 0.6078, 0.8875, 0.9859 } };
      static const double FALL[3][5] = { { 0.9567, 0.7604, 0.5, 0.1667, 0.0833 }, { 0.9269, 0.6699, 0.4219, 0.1250, 0.0156 }, { 0.8643, 0.4467, 0.1547, 0.0125, 0.0016 } };
      static const int M[3] = { EM_NATURAL, EM_CUBIC, EM_EXP }, L[7] = { 64, 64, 64, 64, 64, 46, 30 };
      static const double B[7] = { 0.42686, 0.81457, 0.97916, 1, 0.99391, 0.98949, 0.98659 };
      double worst = 0; tr_env e;
      for (int m = 0; m < 3; m++) {
        for (int i = 0; i < 4; i++) worst = fmax(worst, fabs(tr_env_rise(M[m], Q[i], 0) - RISE[m][i]));
        for (int i = 0; i < 5; i++) worst = fmax(worst, fabs(tr_env_fall(M[m], X[i]) - FALL[m][i]));
      }
      check(worst < 0.00006, "the envelope's shapes give the reader's rises and falls", "LAW env shapes", worst);
      memset(&e, 0, sizeof e); tr_env_gate(&e, 1, 0); worst = 0;
      for (int i = 0; i < 7; i++) { tr_env_run(&e, L[i] / 88200.0, 0.0025, 0.1, 0.1, 1); worst = fmax(worst, fabs(e.y[EM_NATURAL] - B[i])); }
      check(worst < 0.000006, "a block at a time, the top at a block's end, the decay from the next", "LAW env blocks", worst); }
  }
  /* LAW ramp clock, LAW ramp trans, LAW maths, LAW slot past the end, LAW curve (trio_move.h, trio.c): a sine moved by a
   * +12 st slot, its pitch read as the slot's way (octaves) */
  {
    const char *sine = "Osc1Wave=0 %;Osc1Sin=on;OscPitchMod1=+12.0000 st;RampDelay=0 ms;RampRise=2 s;RampMultiplier=100 %;RampLoop=off";
    char c[512]; double w;
#define WAY(at) (log2(freq(x, (at), 0.03) / LAW_C4_HZ))
    snprintf(c, sizeof c, "%s;ModSource0=Ramp+", sine); x = play(c, 60, 0.1, 2.5, 2.6, 0);
    w = WAY(0.1 + 1.6); check(fabs(w - 0.9) < 0.01, "a 2 s ramp is at 0.9 after 1.6 s (its clock runs 9/8)", "LAW ramp clock", w);
    w = WAY(0.1 + 1.95); check(fabs(w - 1) < 0.005, "and at the top after 1.78 s", "LAW ramp clock", w);
    snprintf(c, sizeof c, "%s;ModSource0=RampTrans", sine); x = play(c, 60, 0.1, 2.5, 2.6, 0);
    w = WAY(0.1 + 0.889); check(fabs(w - 0.125) < 0.01, "RampTrans half way up the ramp is (1 - 1/2)^3", "LAW ramp trans", w);
    snprintf(c, sizeof c, "%s;ModSource0=Maths1\xc2\xb1;Maths1Mode=Sum;AuxModSource0=Ramp+;AuxModSource1=1", sine); x = play(c, 60, 0.1, 2.5, 2.6, 0);
    w = WAY(0.1 + 1.95); check(fabs(w - 2) < 0.01, "Maths Sum is not clamped: ramp plus one moves a +12 st slot two octaves", "LAW maths", w);
    snprintf(c, sizeof c, "%s;ModSource0=Maths1\xc2\xb1;Maths1Mode=Quantize A by 2p6B;AuxModSource0=Ramp+;AuxModSource1=1;Maths1Scale2=50 %%", sine);
    x = play(c, 60, 0.1, 2.5, 2.6, 0);
    w = WAY(0.1 + 0.8); check(fabs(w - 0.375) < 0.01, "Quantize by B 0.5 steps down in eighths (ramp 0.45: 3/8)", "LAW maths", w);
    x = play("Osc1Wave=0 %;Osc1Sin=on;OscPitchMod1=+120.0000 st;ModSource0=Perf1+;Perf1=50 %", 24, 0.1, 0.6, 0.7, 0);
    w = log2(freq(x, 0.4, 0.03) / (LAW_C4_HZ / 8)); check(fabs(w - 3) < 0.01, "a +120 st slot reaches only the pitch's end, 72 st (half way: 36)", "LAW slot past the end", w);
#undef WAY
    /* LAW slot sum, LAW top: each slot's depth is held to the range, their sum is not; an oscillator stops at 20 kHz */
    { double out100, d;
      x = play("Osc1Level=100 %", 69, 0.1, 1.5, 2.0, 0); out100 = part(x, A4, 0.8, 40);
      x = play("Osc1Level=50 %;Osc1LevelMod1=100 %;Osc1LevelMod2=100 %;ModSource0=1;ModSource1=1", 69, 0.1, 1.5, 2.0, 0);
      d = db(part(x, A4, 0.8, 40), out100);
      check(fabs(d - 3.52) < 0.05, "two slots that take Out 50 % to 100 % each add up to 150 % (3.5 dB over 100 %)", "LAW slot sum", d);
      for (int k = 24; k <= 96; k += 72) {
        x = play("Osc1Wave=0 %;Osc1Sin=on;OscPitchMod1=+12.0000 st;ModSource0=10", k, 0.1, 0.6, 0.7, 0);
        d = freq(x, 0.4, 0.03);
        check(fabs(d - 20000) < 20, k == 24 ? "a source of 10 through a +12 st slot runs past the pitch's end to 20 kHz, at key 24"
                                            : "and at key 96", "LAW top", d);
      }
      /* a setting written past its end stands at its end before the slots add to it */
      x = play("Osc1Level=!!1.5;Osc1LevelMod1=50 %;ModSource0=Perf1+;Perf1=0 %", 69, 0.1, 1.5, 2.0, 0);
      d = db(part(x, A4, 0.8, 40), out100);
      check(fabs(d) < 0.01, "Out written past its end (!!1.5) with a slot at rest: as at 100 %", "LAW past the end", d);
      /* two full slots on an LFO's rate, each to 64 Hz: held to 64 Hz where it is used, nothing out of bounds */
      x = play("Osc1Wave=0 %;Osc1Sin=on;Lfo1Rate=1.00000000 Hz;Lfo1RateMod1=64.00000000 Hz;Lfo1RateMod2=64.00000000 Hz;ModSource0=1;ModSource1=1;"
               "OscPitchMod3=+1.0000 st;ModSource2=Lfo1+", 69, 0.1, 1.5, 2.0, 0);
      { int bad = 0; double e = 0; for (int i = 0; i < (int)(2.0 * RATE); i++) { bad += !isfinite(x[i]); e += x[i] * x[i]; }
        check(!bad && e > 0, "two full slots on an LFO's rate add past its end: the sound stays finite", "LAW slot sum", bad); }
      /* LAW floor: 1/16 hm of 261.63 Hz is 16.35 Hz; a beat of -6.35 Hz takes it to 10 Hz, one of -26.35 Hz to -10 Hz */
      x = play("Osc1Wave=0 %;Osc1Sin=on;Osc1Scale=1/16 hm;Osc1Key=0 %;Osc1Beat=-6.35 Hz", 60, 0.1, 2.9, 3.0, 0); out100 = part(x, 10, 1.5, 10);
      x = play("Osc1Wave=0 %;Osc1Sin=on;Osc1Scale=1/16 hm;Osc1Key=0 %;Osc1Beat=-26.35 Hz", 60, 0.1, 2.9, 3.0, 0);
      d = db(part(x, 10, 1.5, 10) + 1e-12, out100);
      check(d < -40, "an oscillator whose pitch lands below 0 Hz stands still: no 10 Hz (dB under +10 Hz)", "LAW floor", d);
      /* LAW width in a row: 1>2, only path 2 heard, Width -50 %: path 2 goes L x 1.5, R x 0.5 (9.54 dB) */
      x = play("FiltRouting=1>2;FiltSpread=-50 %;Mix1Wet=0 %;Mix1Dry=0 %;Mix2Wet=100 %", 69, 0.1, 1.5, 2.0, 0);
      d = db(part(x, A4, 0.8, 40), part(right, A4, 0.8, 40));
      check(fabs(d - 9.54) < 0.05, "Width -50 % with path 1 into path 2: path 2 leans left by 9.54 dB", "LAW width in a row", d); }
    { static const double want[5] = { 0.49996, 0.99968, 1.99744, 3.97960, 7.83865 }; double worst = 0;    /* the reader's numbers, x 2 for our unit */
      for (int i = 0; i < 5; i++) worst = fmax(worst, fabs(tr_comb_P(0.05 * (1 << i) * 0.5) / 0.05 - want[i]));
      check(worst < 0.00001, "the amp's bend gives the code reader's numbers", "LAW amp bend", worst); }
    /* the LFO gives the code reader's numbers (trio-lab `questions/cypher2-q4-answer.md`, its last tables) */
    { static const double W[5] = { -0.9, -0.5, 0, 0.25, 0.9 }, K[5] = { -19.85055, -3.51651, 0.01, 1.50655, 19.85055 };
      static const double T[5] = { 0.1, 0.25, 0.5, 0.75, 0.9 }, V[5][5] = { { 0.7474, 0.9679, 0.9990, 1, 1 },
        { 0.2371, 0.4999, 0.7718, 0.9196, 0.9736 }, { 0.1001, 0.2504, 0.5012, 0.7524, 0.9033 },
        { 0.0599, 0.1620, 0.3724, 0.6456, 0.8469 }, { 0, 0, 0.0010, 0.0321, 0.2526 } };
      double worst = 0;
      for (int i = 0; i < 5; i++) {
        double k = tr_lfo_k(W[i]); worst = fmax(worst, fabs(k - K[i]) / 100);
        for (int j = 0; j < 5; j++) worst = fmax(worst, fabs(tr_lfo_bend(T[j], k) - V[i][j]));
      }
      check(worst < 0.0001, "the LFO's Width gives the reader's k and bends", "LAW lfo width", worst); }
    { static const double AV[5] = { 0.05, 0.2, 0.4, 0.6, 0.9 }, AS[5] = { 0.1282, 0.5903, 0.2620, -0.2620, -0.2620 }, AC[5] = { 0.5903, 0.1282, -0.4097, -0.4097, 0.4097 };
      tr_lfo l; double worst = 0;
      tr_lfo_load(&l);
      for (int i = 0; i < 5; i++) worst = fmax(worst, fmax(fabs(tr_lfo_shape(&l, 0, LF_ARCS, AV[i], 0) - AS[i]), fabs(tr_lfo_shape(&l, 0, LF_ARCC, AV[i], 0) - AC[i])));
      check(worst < 0.0001, "the arcs give the reader's numbers", "LAW lfo shapes", worst); }
    { static const double WH[8] = { 0.99164, 0.85054, 0.19348, 0.14935, -0.45051, 0.39402, -0.00717, -0.57044 };
      static const double PK[8] = { 0.36844, 0.26689, 0.02740, -0.16693, 0.27203, 0.25727, -0.06837, 0.11937 };
      static const double BR[8] = { 0.09916, 0.18422, 0.20357, 0.21850, 0.17345, 0.21285, 0.21213, 0.15509 };
      tr_lfo a, b, c; double worst = 0;
      tr_lfo_load(&a); tr_lfo_load(&b); tr_lfo_load(&c);
      for (int i = 0; i < 8; i++) worst = fmax(worst, fmax(fabs(tr_lfo_noise(&a, 0) - WH[i]), fmax(fabs(tr_lfo_noise(&b, 1) - PK[i]), fabs(tr_lfo_noise(&c, 2) - BR[i]))));
      check(worst < 0.00001, "the LFO's dice give the reader's white, pink and brown", "LAW lfo dice", worst); }
    { double a = tr_lfo_rate(20, 88200), b = tr_lfo_rate(40, 88200), c = tr_lfo_rate(64, 88200), d = tr_lfo_rate(exp(log(10.)), 88200);
      double worst = fmax(fmax(fabs(a - 19.973), fabs(b - 40.533)), fmax(fabs(c - 62.642), fabs(d - 10)));
      check(worst < 0.001, "above 10 Hz a turn is whole blocks: 20, 40, 64 Hz run at 19.973, 40.533, 62.642", "LAW lfo rate", worst); }
    /* main at 100 Hz (98.4375: 14 blocks a turn), sub Tri-S, blocks of 64, a restart in block 0: main and 180 */
    { static const int B[7] = { 48, 60, 75, 90, 104, 120, 135 }, M[4] = { LF_SNHW, LF_SNHB, LF_STABP, LF_RAMPW };
      static const double WANT[4][7][2] = {
        { { 0, 0 }, { 0.9916, 0.1493 }, { -0.5147, 0.9616 }, { 0.9884, 0.8665 }, { -0.9889, -0.1915 }, { 0.8427, -0.4172 }, { -0.6588, 0.8949 } },
        { { 0.2749, 0.3276 }, { 0.5598, 0.4248 }, { 0.6672, 0.6326 }, { 0.9144, 0.8821 }, { 1.0472, 1.0577 }, { 0.8366, 0.8241 }, { 0.8978, 0.8671 } },
        { { 0.2102, -0.0113 }, { 0.2943, -0.0458 }, { 0.2751, 0.4492 }, { 0.3151, 0.7180 }, { 0.2232, 0.6655 }, { 0.0433, 0.1256 }, { -0.1718, -0.2360 } },
        { { 0.4259, 0.1392 }, { 0.5605, 0.7896 }, { 0.0231, 0.8798 }, { 0.1392, -0.1196 }, { -0.2023, 0.1562 }, { -0.0175, -0.3234 }, { 0.2587, 0.8559 } } };
      double worst = 0, f = tr_lfo_rate(100, 88200), adv = f * 64 / 88200, k = tr_lfo_k(0);
      for (int m = 0; m < 4; m++) {
        tr_lfo l; int j = 0;
        tr_lfo_load(&l); tr_lfo_restart(&l);
        for (int b = 0; b <= 135; b++) {
          tr_lfo_block(&l, 1, adv, 1, 0, M[m], LF_TRIS, 0, k);
          if (b == B[j]) { worst = fmax(worst, fmax(fabs(l.out[LO_MAIN] - WANT[m][j][0]), fabs(l.out[LO_180] - WANT[m][j][1]))); j++; }
        }
      }
      check(worst < 0.00006, "SnH, Stab and Ramp give the reader's block table", "LAW lfo noises", worst); }
    /* Tri-S, a Saw-Up sub at 3 times, 5 Hz, Swing 50 %, Width -50 %, Phase 90, blocks of 64, a restart in block 0 */
    { static const int B[4] = { 0, 100, 300, 699 };
      static const double WANT[4][LO_N] = {        /* main, 90, 120, 180, 240, 270, sub, sub 90 */
        { 0.3089, 0.0000, -0.1192, -0.4801, -0.8996, -0.4379, -1.0000, -0.1545 },
        { -0.9439, -0.2226, 0.1588, 0.8655, -0.0733, -0.2153, 0.9291, -0.4525 },
        { 0.9049, -0.1419, -0.2345, -0.4715, -0.7999, -0.9916, -0.8938, 0.2662 },
        { -0.5635, -0.8421, -0.5701, 0.1264, 0.9104, 0.2972, 0.5072, 0.8878 } };
      double worst = 0, adv = tr_lfo_rate(5, 88200) * 64 / 88200, k = tr_lfo_k(-0.5); tr_lfo l; int j = 0;
      tr_lfo_load(&l); tr_lfo_restart(&l);
      for (int b = 0; b <= 699; b++) {
        tr_lfo_block(&l, 1, adv, 3, 0.25, LF_TRIS, LF_SAWUP, 0.5, k);
        if (b == B[j]) { for (int o = 0; o < LO_N; o++) worst = fmax(worst, fabs(l.out[o] - WANT[j][o])); j++; }
      }
      check(worst < 0.00006, "Swing, Width, Phase, the sub and the turned outputs give the reader's table", "LAW lfo", worst); }
    { double cv[SP_N] = { 0, 0, 0, -0.5, 1, 1, 0, 0, 1 };
      w = tr_spline(cv, 0.5); check(fabs(w - 0.272) < 0.001, "a curve bent -0.5 is at 0.272 half way", "LAW curve", w); }
  }
  /* FM: a swing in hertz, the same on every key, growing about as the square of the depth (LAW fm). Ratio 7 puts the
   * first sidebands on the 6th and 8th overtones, where the bent sine has nothing of its own */
  {
    const char *fm = "Osc1Wave=0 %;Osc1Sin=on;Osc2Scale=7 hm;Osc1FM2=20 %";
    double f48 = 130.8127827, f72 = C5, s48, s72;
    x = play(fm, 48, 0.1, 1.5, 1.6, 0); s48 = db(part(x, 8 * f48, 0.8, 80), part(x, f48, 0.8, 80));
    x = play(fm, 72, 0.1, 1.5, 1.6, 0); s72 = db(part(x, 8 * f72, 0.8, 80), part(x, f72, 0.8, 80));
    check(fabs(s48 + 38.4) < 1, "FM 20 % by a 7x sine: sideband 38 dB down on key 48", "LAW fm (trio.c)", s48);
    check(fabs(s48 - s72 - 12.04) < 1, "and 12 dB further down two octaves higher", "LAW fm (trio.c)", s48 - s72);
  }
  /* filters (LAW svf resonance, LAW ladder feedback and gain, trio_filter.h) */
  {
    static float dry[MAXN]; double d;
    const char *sine = "Osc1Wave=0 %;Osc1Sin=on";
    memcpy(dry, play(sine, 60, 0.1, 1.5, 1.6, 0), sizeof dry);
    x = play("Osc1Wave=0 %;Osc1Sin=on;Filt1Pwr=on;Filt1Mode=L2:Svf;Filt1Res=50 %", 60, 0.1, 1.5, 1.6, 0);
    d = db(part(x, LAW_C4_HZ, 0.8, 100), part(dry, LAW_C4_HZ, 0.8, 100));
    check(fabs(d - 9.30) < 0.3, "Svf L2 at Res 50 % lifts its cutoff by Q 2.9", "LAW svf resonance", d);
    memcpy(dry, play(sine, 24, 0.1, 1.5, 1.6, 0), sizeof dry);
    x = play("Osc1Wave=0 %;Osc1Sin=on;Filt1Pwr=on;Filt1Mode=L4:Jpt;Filt1Res=50 %;Filt1Scale=+36 st", 24, 0.1, 1.5, 1.6, 0);
    d = db(part(x, LAW_C4_HZ / 8, 0.8, 20), part(dry, LAW_C4_HZ / 8, 0.8, 20));
    /* 1.5 over a loop of feedback 2.015 (6.07 dB down), and 0.08 dB more from Jpt's three 2.5 Hz cuts at 32.7 Hz */
    check(fabs(d + 6.15) < 0.1, "Jpt L4 at Res 50 % holds its pass band down 6 dB", "LAW jpt ladder", d);
    /* rings on its own past 100 %: a faint sine at key 60, the filter at 2093 Hz; the ring stands far over what the
     * same filter at 90 % gives there (Jpt pulls it 5 cents low at 110 %); Svf does not ring at 100 %, it does at 110 */
    { double ring = 2093.0045 * pow(2, -5.0 / 1200), r110, r90;
      x = play("Osc1Wave=0 %;Osc1Sin=on;Osc1Level=1 %;Filt1Pwr=on;Filt1Mode=L4:Jpt;Filt1Res=110 %;Filt1Scale=+36 st", 60, 0.1, 1.5, 1.6, 0);
      r110 = part(x, ring, 1.0, 400);
      x = play("Osc1Wave=0 %;Osc1Sin=on;Osc1Level=1 %;Filt1Pwr=on;Filt1Mode=L4:Jpt;Filt1Res=90 %;Filt1Scale=+36 st", 60, 0.1, 1.5, 1.6, 0);
      r90 = part(x, ring, 1.0, 400); d = db(r110, r90);
      check(d > 40, "Jpt L4 at Res 110 % rings on its own", "LAW ladder ring", d);
      /* low down, Jpt's ring sits under its corner by the frame's delay and its rough power of two (the original's lab
       * takes: 21.3 cents under 131 Hz at 120 %; a zero-delay ladder rings on the mark); at 130 % the original's rings
       * stand at 64.518, 517.615 and 4170.627 Hz for corners of 1/4, 2 and 16 hm */
      x = play("Osc1Wave=0 %;Osc1Sin=on;Osc1Level=1 %;Filt1Pwr=on;Filt1Mode=L4:Jpt;Filt1Res=120 %;Filt1Scale=-12 st", 60, 0.1, 1.5, 1.6, 0);
      d = 1200 * log2(freq(x, 1.0, 0.4) / (LAW_C4_HZ / 2));
      check(fabs(d + 21.3) < 1.5, "Jpt L4 at Res 120 % rings 21 cents under a corner of 131 Hz", "LAW jpt ladder", d);
      { static const char *sc[3] = { "-24 st", "+12 st", "+48 st" }; static const double hz[3] = { 64.518, 517.615, 4170.627 };
        double worst = 0; char c[160];
        for (int i = 0; i < 3; i++) {
          snprintf(c, sizeof c, "Osc1Wave=0 %%;Osc1Sin=on;Osc1Level=1 %%;Filt1Pwr=on;Filt1Mode=L4:Jpt;Filt1Res=130 %%;Filt1Scale=%s", sc[i]);
          x = play(c, 60, 0.1, 1.5, 1.6, 0); d = 1200 * log2(freq(x, 1.0, 0.4) / hz[i]);
          if (fabs(d) > fabs(worst)) worst = d;
        }
        check(fabs(worst) < 0.1, "Jpt L4 at Res 130 % rings where the original does from 65 Hz to 4.2 kHz", "LAW jpt ladder", worst); }
      /* LAW jpt seed: with nothing going in and no analogue noise, Res 130 % still starts a ring of its own from the
       * voice noise's least share; silent for its first 20 ms, full by 1 s, at the original's pitch */
      x = play("Osc1Level=0 %;AnalogNoise=0 %;Filt1Pwr=on;Filt1Mode=L4:Jpt;Filt1Res=130 %;Filt1Scale=+12 st", 60, 0.1, 1.5, 1.6, 0);
      { double early = 0; for (int i = (int)(0.1 * RATE); i < (int)(0.12 * RATE); i++) if (fabs(x[i]) > early) early = fabs(x[i]);
        r110 = part(x, freq(x, 1.2, 0.2), 1.2, 200); d = 1200 * log2(freq(x, 1.2, 0.2) / 517.615);
        check(early < 1e-9 && r110 > 0.05 && fabs(d) < 1, "with nothing in, Jpt at Res 130 % starts its ring from the noise floor", "LAW jpt seed", r110); }
      /* with no oscillator, the analogue noise alone starts the ring (`jptlow2`'s noise takes), where at 90 % it only
       * hisses through */
      x = play("Osc1Level=0 %;AnalogNoise=12 %;Filt1Pwr=on;Filt1Mode=L4:Jpt;Filt1Res=106 %;Filt1Scale=+12 st", 60, 0.1, 1.5, 1.6, 0);
      r110 = part(x, freq(x, 1.0, 0.2), 1.0, 200);
      x = play("Osc1Level=0 %;AnalogNoise=12 %;Filt1Pwr=on;Filt1Mode=L4:Jpt;Filt1Res=90 %;Filt1Scale=+12 st", 60, 0.1, 1.5, 1.6, 0);
      r90 = part(x, LAW_C4_HZ * 2, 1.0, 200); d = db(r110, r90);
      check(d > 30 && r110 > 0.05, "the analogue noise alone starts Jpt's ring at Res 106 %", "LAW jpt ladder", d);
      x = play("Osc1Wave=0 %;Osc1Sin=on;Osc1Level=1 %;Filt1Pwr=on;Filt1Mode=L2:Svf;Filt1Res=110 %;Filt1Scale=+36 st", 60, 0.1, 1.5, 1.6, 0);
      r110 = part(x, 2093.0045, 1.0, 400);
      x = play("Osc1Wave=0 %;Osc1Sin=on;Osc1Level=1 %;Filt1Pwr=on;Filt1Mode=L2:Svf;Filt1Res=100 %;Filt1Scale=+36 st", 60, 0.1, 1.5, 1.6, 0);
      d = db(r110, part(x, 2093.0045, 1.0, 400));
      check(d > 40, "Svf L2 rings at Res 110 %, not at 100 %", "LAW svf ring", d);
      /* Fat does not ring on its own at 110 %, only from 130 % (`ring/Fat`: theirs stays silent at 110 %); ours rang at
       * 110 % only 12 dB under its ring at 130 % before this law */
      x = play("Osc1Wave=0 %;Osc1Sin=on;Osc1Level=1 %;Filt1Pwr=on;Filt1Mode=L4:Fat;Filt1Res=110 %;Filt1Scale=+36 st", 60, 0.1, 1.5, 1.6, 0);
      r110 = part(x, 2093.0045, 1.0, 400);
      x = play("Osc1Wave=0 %;Osc1Sin=on;Osc1Level=1 %;Filt1Pwr=on;Filt1Mode=L4:Fat;Filt1Res=130 %;Filt1Scale=+36 st", 60, 0.1, 1.5, 1.6, 0);
      d = db(part(x, 2093.0045, 1.0, 400), r110);
      check(d > 40, "Fat L4 rings at Res 130 %, not yet at 110 %", "LAW fat ring", d); }
    /* the code reader's own numbers for its Fat (trio-lab questions/cypher2-q1-answer.md): one sample X into a filter at
     * rest at 88.2 kHz, Drive 0 dB, in its units (so X / LAW_FAT_IN here, and the output times LAW_FAT_IN) */
    { static const struct { int mode; double res, hz, X, y[6]; } F[] = {
        { FM_L4, 1.3, 2093, 1, { 0, 0, 0.0005, 0.0683, 1.1160, 1.3542 } },
        { FM_H2, 0.5, 2093, 1, { 0.8714, -0.1436, -0.1492, -0.0877, -0.0006, 0 } },
        { FM_N4, 0.9, 8000, 20, { 1.1003, -1.2356, -1.0326, -0.7767, 0.4277, -0.0001 } },
        { FM_B4, 1.1, 523.25, 20, { 0, 0, 0.0212, 0.1809, -0.8280, 1.2456 } } };
      static const int at[6] = { 0, 1, 2, 10, 100, 1000 }; double worst = 0;
      for (int c = 0; c < 4; c++) {
        static tr_filt f; memset(&f, 0, sizeof f); tr_filt_set(&f, FT_FAT * FM_PER + F[c].mode, F[c].hz, F[c].res, 1.0, 88200, 1, 1);
        for (int i = 0, j = 0; i <= 1000; i++) {
          double y = tr_filt_run(&f, i == 0 ? F[c].X / LAW_FAT_IN : 0, 0) * LAW_FAT_IN;
          if (i == at[j]) { if (fabs(y - F[c].y[j]) > worst) worst = fabs(y - F[c].y[j]); j++; }
        }
      }
      check(worst < 0.0001, "Fat gives the code reader's numbers (L4, H2, N4, B4)", "LAW fat", worst); }
    /* the nine shapers give the code reader's numbers (trio-lab `questions/cypher2-q2-answer.md`): 0.5 sin(2 pi n / 100)
     * - 0.25 in from n = 0, key 261.6256 Hz, at 88.2 kHz from rest, in the original's unit; samples 0, 1, 10, 25, 75,
     * 500, 1000 */
    { static const struct { int type; double db, tone, v[7]; } T[] = {
        { SH_DIODE, 6, 2000, { -0.0580, -0.1019, -0.0840, 0.3276, -0.8060, -0.6343, -0.6343 } },
        { SH_OTA, 0, 20000, { -0.1420, -0.1665, 0.0352, 0.1868, -0.2083, -0.1897, -0.1897 } },
        { SH_OPAMP, 12, 20000, { -0.7463, -0.8405, 0.1416, 0.9815, -0.9950, -0.9857, -0.9857 } },
        { SH_HALFRECT, 6, 5000, { -0.0298, -0.0507, 0.0019, 0.4737, -0.0995, -0.0995, -0.0995 } },
        { SH_DIODK, 6, 5000, { -0.7281, -0.6020, 0.3078, 0.3793, -0.1681, 0.3004, 0.3004 } },
        { SH_RECTK, 0, 100, { -0.0383, -0.0404, 0.0001, 0.1422, -0.0435, -0.1277, -0.1277 } },
        { SH_FOLDTK, 18, 600, { -0.2445, -0.2242, -0.2114, 0.4271, -0.1121, 0.6001, 0.6001 } },
        { SH_FOLDSK, 18, 2000, { -0.3376, -0.3050, -0.3496, 0.8246, 0.0856, 0.5353, 0.5353 } },
        { SH_SOFTK, 12, 600, { -0.1555, -0.1474, 0.0307, 0.1733, -0.3444, -0.4803, -0.4803 } } };
      static const int at[7] = { 0, 1, 10, 25, 75, 500, 1000 };
      double worst = 0;
      for (int r = 0; r < 9; r++) {
        tr_shp sh; memset(&sh, 0, sizeof sh);
        tr_shp_set(&sh, 1, 0, T[r].type, pow(10, T[r].db / 20), T[r].tone, 261.6256, 88200, 0); tr_shp_reset(&sh);
        for (int n = 0, j = 0; n <= 1000; n++) {
          double y = tr_shp_run0(&sh, 0.5 * sin(2 * TR_PI * n / 100) - 0.25);
          if (n == at[j]) { if (fabs(y - T[r].v[j]) > worst) worst = fabs(y - T[r].v[j]); j++; }
        }
      }
      check(worst < 0.0001, "the nine shapers give the code reader's numbers", "LAW shapers", worst); }
    /* the comb gives the code reader's numbers (trio-lab `questions/cypher2-q3-answer.md`): 0.5 sin(2 pi n / 300) in
     * from n = 0, at 88.2 kHz from rest, in the original's unit; samples 50, 100, 200, 400, 700, 1000, all eight modes */
    { static const struct { int mode; double res, db, f, v[6]; } T[] = {
        { 0, .75, 0, 1046.5, { 0.0000, 0.1571, 0.3640, -0.0971, -0.0201, 0.0002 } },
        { 1, 1.10, 0, 523.25, { 0.0000, 0.0000, 0.2884, 0.0012, -0.2590, -0.6164 } },
        { 2, .75, 18, 1046.5, { 0.2118, 0.4004, 0.1710, 0.2139, 0.2756, 0.2930 } },
        { 3, .95, 0, 2093, { 0.0311, -0.0005, -0.0224, -0.0061, -0.0026, -0.0037 } },
        { 4, .75, 0, 1046.5, { 0.0801, 0.2859, -0.2309, 0.2912, 0.2994, 0.3023 } },
        { 5, .50, 12, 523.25, { 0.0000, 0.5902, 0.4920, 0.8755, 0.9035, 0.9166 } },
        { 6, .95, 0, 1046.5, { 0.0359, -0.0403, 0.0328, -0.0375, -0.0263, -0.0383 } },
        { 7, 1.10, 18, 2093, { -0.0902, 0.0380, -0.0431, 0.1255, -0.0906, 0.0792 } } };
      static const int at[6] = { 50, 100, 200, 400, 700, 1000 };
      static tr_filt f; double worst = 0;
      for (int r = 0; r < 8; r++) {
        memset(&f, 0, sizeof f); tr_filt_set(&f, FT_COMB * FM_PER + T[r].mode, T[r].f, T[r].res, pow(10, T[r].db / 20), 88200, 1, 1);
        for (int n = 0, j = 0; n <= 1000; n++) {
          double y = tr_filt_run(&f, 0.5 * sin(2 * TR_PI * n / 300) / LAW_FAT_IN, 0) * LAW_FAT_IN;
          if (n == at[j]) { if (fabs(y - T[r].v[j]) > worst) worst = fabs(y - T[r].v[j]); j++; }
        }
      }
      check(worst < 0.0001, "the comb gives the code reader's numbers (all eight modes)", "LAW comb", worst); }
    /* in a voice: past 100 % the comb rings on its own (feedback 1.025 x Res^2 passes 1), held by its bend; turned over
     * (-Ve) its loop is half as long, so it still rings at its cutoff, with odd overtones only (`comb/-Ve res 110`) */
    { const char *cb = "Osc1Wave=0 %;Osc1Sin=on;Osc1Level=1 %;Filt1Pwr=on;Filt1Mode=-Ve:Comb;Filt1Key=0 %;Filt1Scale=+12.0000 st";
      char c90[256], c110[256]; double q1, p0, p1, p2, p3;
      snprintf(c90, sizeof c90, "%s;Filt1Res=90 %%", cb); snprintf(c110, sizeof c110, "%s;Filt1Res=110 %%", cb);
      x = play(c90, 48, 0.1, 1.5, 1.6, 0); q1 = part(x, C5, 0.8, 200) + 1e-12;
      x = play(c110, 48, 0.1, 1.5, 1.6, 0);
      p1 = part(x, C5, 0.8, 200), p0 = part(x, C5 / 2, 0.8, 100), p2 = part(x, 2 * C5, 0.8, 400), p3 = part(x, 3 * C5, 0.8, 600);
      check(p1 > 100 * q1 && p1 > 30 * p0 && p1 > 30 * p2 && p3 > 0.2 * p1, "a -Ve comb past 100 % rings at its cutoff, odd overtones", "LAW comb -Ve", db(p1, q1)); }
    /* MgX's feedback clip stands off its middle: a fresh voice swells low at once and the swell dies with the cut after
     * the filter (64 ms), whatever goes in (`filter/MgX L4 res N`, `ring/MgX moved by osc 3`) */
    { x = play("Osc1Level=1 %;Filt1Pwr=on;Filt1Mode=L4:MgX;Filt1Res=60 %", 60, 0.1, 1.5, 1.6, 0);
      double e = mean(x, 0.102, 0.118), l = mean(x, 0.60, 0.70);
      check(e < 0 && fabs(e) > 20 * fabs(l), "a fresh MgX voice swells low and the swell dies", "LAW mgx bias", e / (fabs(l) + 1e-12)); }
    /* oscillator 3 moves the cutoff (statement 27): a sine at C4 through Svf L2 at C6, osc 3 at 3 hm; at FM 3 100 % the
     * sound gains the sideband four times up (C4 + 3 x C4), which a plain filter cannot make */
    { const char *s0 = "Osc1Wave=0 %;Osc1Sin=on;Osc3Scale=3 hm;Filt1Pwr=on;Filt1Mode=L2:Svf;Filt1Res=50 %;Filt1Scale=+24 st;Filt1Key=0 %";
      char s1[256]; double a0, a1; snprintf(s1, sizeof s1, "%s;Filt1Fm3=100 %%", s0);
      x = play(s0, 60, 0.1, 1.5, 1.6, 0); a0 = part(x, 4 * LAW_C4_HZ, 0.8, 200) + 1e-9;
      x = play(s1, 60, 0.1, 1.5, 1.6, 0); a1 = part(x, 4 * LAW_C4_HZ, 0.8, 200);
      check(db(a1, a0) > 30, "oscillator 3 moves a filter's cutoff (FM 3)", "LAW filter fm", db(a1, a0)); }
  }
  /* a slot on a control in dB moves it in dB, -oo counting as -40 dB (lab `moved/07`, `08`); a bend's "+" form is the
   * bend itself, 0 at rest (lab `source/PlBend plus`) */
  {
    double a0, a1, a2, f;
    x = play("", 69, 0.1, 1.5, 1.6, 0); a0 = part(x, A4, 0.8, 40);
    x = play("AmpMod1=18.0000 dB;ModSource0=Perf1+;Perf1=50 %", 69, 0.1, 1.5, 1.6, 0); a1 = part(x, A4, 0.8, 40);
    x = play("Amp=-oo dB;AmpMod1=6.0000 dB;ModSource0=Perf1+;Perf1=50 %", 69, 0.1, 1.5, 1.6, 0); a2 = part(x, A4, 0.8, 40);
    check(fabs(db(a1, a0) - 21) < 0.3 && fabs(db(a2, a0) - 7) < 0.3, "a slot moves Amp in dB, -oo counted as -40 dB", "LAW db scale", db(a1, a0));
    x = play("Filt1Pwr=on;Filt1Mode=L2:Svf;Filt1Scale=+48.0000 st;Filt1Drive=0.0000 dB", 69, 0.1, 1.5, 1.6, 0); a1 = part(x, A4, 0.8, 40);
    x = play("Filt1Pwr=on;Filt1Mode=L2:Svf;Filt1Scale=+48.0000 st;Filt1Drive=-40.0000 dB", 69, 0.1, 1.5, 1.6, 0); a2 = part(x, A4, 0.8, 40) + 1e-12;
    check(fabs(db(a2, a1) + 40) < 1, "a drive written at -40 dB is 40 dB down, not silence (only -oo is)", "LAW dB as written", db(a2, a1));
    x = play("OscPitchMod1=+12.0000 st;ModSource0=PlBend+", 69, 0.1, 1.5, 1.6, 0); f = freq(x, 0.8, 0.2);
    check(fabs(f - A4) < 0.5, "a bend's plus form is 0 at rest", "LAW bend plus", f);
  }
  /* a slot from the key-up's lift reaches the release from its start: lift 0.5 on a slot from 20 ms toward 2 s plays
   * as a macro at 0.5 on the same slot, held from the note's start (the lab's env2 `release by lift 127`). A slot
   * moves an LFO's sub rate in its list of ratios (a real preset): 1 moved all the way to 2 plays as 2 */
  {
    static float a[MAXN]; double l0, l1, worst = 0;
    x = play("AmpR=20 ms;AmpRMod1=2 s;ModSource0=Perf1+;Perf1=50 %", 69, 0.1, 1.0, 1.5, 0); memcpy(a, x, sizeof a);
    x = play("AmpR=20 ms;AmpRMod1=2 s;ModSource0=OffVel+", 69, 0.1, 1.0, 1.5, 0);
    l0 = 0; l1 = 0;
    for (int i = (int)(1.05 * RATE); i < (int)(1.45 * RATE); i++) { l0 += a[i] * a[i]; l1 += x[i] * x[i]; }
    check(l0 > 1e-6 && fabs(db(sqrt(l1) + 1e-12, sqrt(l0) + 1e-12)) < 0.1, "the key-up's lift reaches the release's time from its start", "LAW release time", db(sqrt(l1) + 1e-12, sqrt(l0) + 1e-12));
    x = play("Lfo1Rate=3 Hz;Lfo1SubRate=2;OscPitchMod1=+12.0000 st;ModSource0=Lfo1Sub\xc2\xb1", 60, 0.1, 1.5, 1.6, 0); memcpy(a, x, sizeof a);
    x = play("Lfo1Rate=3 Hz;Lfo1SubRate=1;Lfo1SubRateMod2=2;ModSource1=Perf1+;Perf1=100 %;OscPitchMod1=+12.0000 st;ModSource0=Lfo1Sub\xc2\xb1", 60, 0.1, 1.5, 1.6, 0);
    for (int i = 0; i < (int)(1.6 * RATE); i++) worst = fmax(worst, fabs(x[i] - a[i]));
    check(worst < 1e-6, "a slot moves an LFO's sub rate: 1 moved all the way to 2 plays as 2", "LAW sub rate by a slot", worst);
  }
  /* the random sources (trio_dice.h): the code reader's rows from a fresh voice (trio-lab `questions/cypher2-q9-answer.md`,
   * "Numbers to check a build with"): Rand1+, Rand2+, MRand1+, MRand2+ by note, Noise1 and Noise2 by block; VMRand is
   * MRand's second column */
  {
    static const double ROW[6][8] = {
      { 0.9958, 0.5747, 0.4964, 0.6061, 0.0418, 0.4036, 0.8912, 0.3040 }, { 0.6044, 0.5794, 0.4941, 0.4311, 0.5998, 0.5903, 0.4802, 0.4859 },
      { 1.0000, 0.6491, 0.3731, 0.5034, 0.7895, 0.8327, 0.8612, 0.9460 }, { 0.4944, 0.4881, 0.6168, 0.5044, 0.8392, 0.6446, 0.7283, 0.6063 },
      { 0.9916, 0.1493, -0.0072, 0.2122, -0.9163, -0.1928, 0.7825, -0.3919 }, { 0.2088, 0.1588, -0.0119, -0.1378, 0.1995, 0.1805, -0.0395, -0.0282 } };
    tr_dice r, m, nz; double worst = 0;
    tr_dice_load(&r); tr_dice_load(&m); tr_dice_load(&nz);
    for (int n = 0; n < 8; n++) {
      double m1, m2, u = tr_dice_draw(&r), p = tr_dice_pink(&r), w = tr_dice_draw(&nz), q = tr_dice_pink(&nz), got[6];
      tr_dice_m(&m, &m1, &m2);
      got[0] = u / 2 + 0.5; got[1] = p + 0.5; got[2] = m1 + 0.5; got[3] = m2 + 0.5; got[4] = w; got[5] = 2 * q;
      for (int k = 0; k < 6; k++) worst = fmax(worst, fabs(got[k] - ROW[k][n]));
    }
    check(worst < 6e-5, "Rand, MRand and Noise give the reader's rows", "LAW dice", worst);
  }
  /* Rand1 (lab `source/twelve notes Rand1`, Rand1 at +-1 on +12 st): the original's first eight notes after a load, in
   * semitones from the key, read from its pitch; the n-th note draws 3n from a counter set when the engine loads */
  {
    static const double THEIRS[8] = { 11.90, 1.79, -0.08, 2.55, -11.01, -2.31, 9.39, -4.71 };
    static float o[RATE * 7], r[RATE * 7];
    const char *xml = preset("VoiceCount=6;OscPitchMod1=+12.0000 st;ModSource0=Rand1\xc2\xb1"); trio *t = trio_new(RATE);
    double worst = 0; int n = (int)(8 * 0.8 * RATE), at = 0;
    if (!t || trio_load(t, xml, strlen(xml))) { printf("FAIL the Rand1 preset did not load\n"); exit(1); }
    while (at < n) {
      int k = at / (int)(0.8 * RATE), ph = at % (int)(0.8 * RATE), m = 400;
      if (ph == (int)(0.1 * RATE)) trio_note_on(t, 1, 60, 1.0);
      if (ph == (int)(0.4 * RATE)) trio_note_off(t, 1, 60, 0.5);
      if (ph < (int)(0.1 * RATE) && (int)(0.1 * RATE) - ph < m) m = (int)(0.1 * RATE) - ph;
      else if (ph >= (int)(0.1 * RATE) && ph < (int)(0.4 * RATE) && (int)(0.4 * RATE) - ph < m) m = (int)(0.4 * RATE) - ph;
      else if (ph >= (int)(0.4 * RATE) && (int)(0.8 * RATE) - ph < m) m = (int)(0.8 * RATE) - ph;
      trio_render(t, o + at, r + at, m); at += m; (void)k;
    }
    trio_free(t);
    for (int k = 0; k < 8; k++) {
      double f = freq_flat(o, k * 0.8 + 0.25, 0.2), st = 12 * log2(f / LAW_C4_HZ);
      if (fabs(st - THEIRS[k]) > worst) worst = fabs(st - THEIRS[k]);
    }
    check(worst < 0.05, "Rand1: every note's value as the original's, from the load on", "LAW Rand1", worst);
  }
  /* Alt1 with three unison voices on +12 st: the source steps once for each voice a note starts, so the first note's
   * voices stand at 1, 0, 1 and the next note's at 0, 1, 0. Two voices at one pitch are 6 dB over the lone one at the
   * other; counted once a note, all three would share one pitch (a real lead of unison fourths showed it on every key) */
  {
    static float o[RATE], r[RATE];
    const char *xml = preset("UnisonCount=3;VoiceCount=3;Osc1Wave=0 %;Osc1Sin=on;OscPitchMod1=+12.0000 st;ModSource0=Alt1+");
    trio *t = trio_new(RATE); double d1, d2;
    if (!t || trio_load(t, xml, strlen(xml))) { printf("FAIL the Alt1 preset did not load\n"); exit(1); }
    trio_render(t, o, r, RATE / 10); trio_note_on(t, 1, 60, 1.0); trio_render(t, o + RATE / 10, r + RATE / 10, 2 * RATE / 5);
    trio_note_off(t, 1, 60, 0.5); trio_render(t, o + RATE / 2, r + RATE / 2, RATE / 2);
    d1 = db(part(o, C5, 0.35, 40), part(o, LAW_C4_HZ, 0.35, 20));
    trio_note_on(t, 1, 60, 1.0); trio_render(t, o, r, 2 * RATE / 5); trio_free(t);
    d2 = db(part(o, C5, 0.25, 40), part(o, LAW_C4_HZ, 0.25, 20));
    check(fabs(d1 - 6.02) < 0.3 && fabs(d2 + 6.02) < 0.3, "Alt1 steps for each unison voice: two voices an octave up, then two at the key",
          "LAW alt per voice", d1 - d2);
  }
  /* which voice it counts first: two unison voices, Unison1 puts the second an octave up and Alt1 pans them. The count
   * starts at the last voice, so the octave (Alt1 +1) stands right and the key (-1) left; from the first voice up it
   * would be the other way (a real pad of eight unison voices leaned to the original's side only so) */
  {
    double rc5, rc4, lc5, lc4;
    x = play("UnisonCount=2;VoiceCount=2;Osc1Wave=0 %;Osc1Sin=on;OscPitchMod1=+12.0000 st;ModSource0=Unison1+;PanMod2=+100;ModSource1=Alt1\xc2\xb1",
             60, 0.1, 0.5, 0.6, 0);
    lc5 = part(x, C5, 0.3, 40); lc4 = part(x, LAW_C4_HZ, 0.3, 20); rc5 = part(right, C5, 0.3, 40); rc4 = part(right, LAW_C4_HZ, 0.3, 20);
    check(db(rc5, rc4) > 40 && db(lc4, lc5) > 40, "Alt1 counts from the last unison voice: the octave right, the key left",
          "LAW alt per voice", db(rc5, rc4));
  }
  /* a slot on a beat (lab `moved/27`: Osc1Beat 0 Hz, a slot to 10 Hz by a macro): at 50 % the original beats 1.35 Hz
   * and at 25 % 0.38 Hz, on w = ln(1 + 4 Hz); a straight line would give 5 and 2.5 */
  {
    double b1, b2;
    x = play("Osc1Wave=0 %;Osc1Sin=on;Osc1Beat=0 Hz;Osc1BeatMod1=10 Hz;ModSource0=Perf1+;Perf1=50 %", 48, 0.1, 1.5, 1.6, 0);
    b1 = freq(x, 0.8, 1.0) - LAW_C4_HZ / 2;
    x = play("Osc1Wave=0 %;Osc1Sin=on;Osc1Beat=0 Hz;Osc1BeatMod1=10 Hz;ModSource0=Perf1+;Perf1=25 %", 48, 0.1, 1.5, 1.6, 0);
    b2 = freq(x, 0.8, 1.0) - LAW_C4_HZ / 2;
    check(fabs(b1 - 1.351) < 0.02 && fabs(b2 - 0.383) < 0.02, "a slot moves a beat on its curve: 1.35 Hz half way to 10 Hz, 0.38 a quarter of the way",
          "LAW beat scale", b1);
  }
  /* a finger's slide (lab `source/PlSlide plus`, `curve/Slide low`): counted from where the finger came down in 64ths
   * of the controller's way, keeping its side. A +12 st slot goes an octave down when the slide goes from the middle
   * to the bottom and to 63/64 of +12 st at the top; through the slide curve it goes up either way */
  {
    static float o[RATE], r[RATE];
    const char *way[4] = { "Osc1Wave=0 %;Osc1Sin=on;OscPitchMod1=+12.0000 st;ModSource0=PlSlide+",
                           "Osc1Wave=0 %;Osc1Sin=on;OscPitchMod1=+12.0000 st;ModSource0=PlSlideCurve",
                           "Osc1Wave=0 %;Osc1Sin=on;OscPitchMod1=+12.0000 st;ModSource0=PlSlide\xc2\xb1",
                           "Osc1Wave=0 %;Osc1Sin=on;OscPitchMod1=+12.0000 st;ModSource0=PlSlide-" };
    double f[4][2];
    for (int w = 0; w < 4; w++) for (int e = 0; e < 2; e++) {
      const char *xml = preset(way[w]); trio *t = trio_new(RATE);
      if (!t || trio_load(t, xml, strlen(xml))) { printf("FAIL the slide preset did not load\n"); exit(1); }
      trio_slide(t, 1, 64 / 127.); trio_render(t, o, r, RATE / 10); trio_note_on(t, 1, 60, 1.0);
      trio_render(t, o, r, RATE / 5); trio_slide(t, 1, e ? 1.0 : 0.0); trio_render(t, o, r, RATE / 2); trio_free(t);
      f[w][e] = 12 * log2(freq(o, 0.3, 0.3) / LAW_C4_HZ);
    }
    check(fabs(f[0][0] + 12) < 0.05 && fabs(f[0][1] - 11.8125) < 0.05, "a slide keeps its side: down to the bottom -12 st, up to the top 63/64 of +12",
          "LAW slide sides", f[0][0]);
    check(fabs(f[1][0] - 12) < 0.05 && fabs(f[1][1] - 11.8125) < 0.05, "the slide curve reads how far it went, either way", "LAW slide sides", f[1][0]);
    check(fabs(f[2][0] + 12) < 0.05 && f[3][0] < 12.05 && f[3][1] > -0.05, "the slide's other forms stay inside the slot's way (no preset uses them)",
          "LAW slide sides", f[3][0]);
  }
  /* a pitch slot written past its end is held there, and the bottom end is -72 st (lab `slots/past the bottom -120`: at
   * a quarter -18 st, not -16) */
  {
    double f;
    x = play("Osc1Wave=0 %;Osc1Sin=on;OscPitchMod1=-120.0000 st;ModSource0=Perf1+;Perf1=25 %", 60, 0.1, 1.5, 1.6, 0);
    f = 12 * log2(freq(x, 0.8, 1.0) / LAW_C4_HZ);
    check(fabs(f + 18) < 0.05, "a pitch slot past the bottom ends at -72 st", "pitch ends", f);
  }
  /* analogue noise (trio_dirt.h): the code reader's numbers (trio-lab `questions/cypher2-q5-answer.md`, its last
   * tables: blocks of exactly 64 from step 0, at rest, x 1000), then a made-up voice with no oscillator */
  {
    static const double SET[5][2] = { { 1, 0.5 }, { 0, 0.5 }, { 0.5, 0.5 }, { 0.5, 0 }, { 0.5, 1 } };
    static const int AT[9] = { 0, 1, 10, 63, 64, 100, 500, 1000, 5000 };
    static const double LR[5][2][9] = {
      { { 12.217, 2.384, -2.359, 6.378, -1.148, 6.801, -9.544, 4.820, -7.191 }, { -10.479, -1.840, 4.829, -10.558, -8.311, -4.473, -0.055, -4.819, -6.635 } },
      { { -10.730, -18.147, -32.632, -18.992, -20.980, -16.997, 5.384, 4.284, -2.828 }, { -10.730, -18.147, -32.632, -18.992, -20.980, -16.997, 5.384, 4.284, -2.828 } },
      { { 0.743, -7.882, -17.496, -6.307, -11.064, -5.098, -2.080, 4.552, -5.009 }, { -10.604, -9.994, -13.902, -14.775, -14.645, -10.735, 2.664, -0.268, -4.732 } },
      { { 1.678, -0.510, -4.584, -4.038, -5.323, -3.497, -0.599, 1.841, -3.360 }, { -2.787, -2.003, -4.433, -6.630, -6.588, -5.078, 2.536, 0.017, -1.538 } },
      { { -17.431, -45.322, -28.047, -8.899, -23.159, -0.843, -5.281, 7.296, -6.603 }, { -40.310, -46.188, -18.145, -24.700, -26.635, -14.803, 2.262, -0.392, -9.664 } } };
    static const double PH[9] = { 3.717, -35.693, -675.831, -4064.385, -4119.703, -5957.142, -9125.435, -4276.172, -1714.361 };
    static const double AMP[9] = { 0.00019, 0.00849, 0.09935, 0.48230, 0.48331, 0.43144, -0.43339, 0.43437, -0.43397 };
    double wn = 0, wp = 0, wa = 0;
    for (int r = 0; r < 5; r++) {
      tr_dirt d; double L, R, ph = 0; int j = 0;
      tr_dirt_load(&d); tr_dirt_set(&d, SET[r][0], SET[r][1], 88200);
      for (int n = 0; n <= 5000; n++) {
        if (n % 64 == 0) tr_dirt_block(&d);
        tr_dirt_step(&d, &L, &R); ph += 0.04 * 0.125 * L;
        if (n != AT[j]) continue;
        wn = fmax(wn, fmax(fabs(1000 * L - LR[r][0][j]), fabs(1000 * R - LR[r][1][j])));
        if (r == 2) {             /* Level 100 %: m = 0.125; the amp for a sine of 0.5 in the reader's unit, at the reader's scale */
          wp = fmax(wp, fabs(1e6 * ph - PH[j]));
          wa = fmax(wa, fabs(tr_dirt_amp(1, sin(2 * TR_PI * n / 300), 0.125 * L, 0.025) / 2 - AMP[j]));
        }
        j++;
      }
    }
    check(wn < 0.0006, "the hum and the hiss give the code reader's numbers", "LAW dirt", wn);
    check(wp < 0.0006 && wa < 0.000006, "the noise moves the pitch and the amp as the reader's numbers", "LAW dirt pitch, amp", fmax(wp, wa));
    /* Level 100 %, no oscillator: nothing before the key, in when the attack is over (theirs 2.9 ms), out while the
       release runs and back once it has settled (theirs 7.8 ms after the key goes up), to the end */
    x = play("Osc1Level=0 %;AnalogNoise=100 %;AnalogNoiseBal=50 %;AnalogNoiseTone=50 %", 60, 0.1, 1.0, 1.5, 0);
    { int a = (int)(0.1 * RATE), b = (int)(1.0 * RATE), on = -1, off = -1, quiet = 1; double e1 = 0, e2 = 0;
      for (int i = 0; i < a; i++) if (x[i] != 0) quiet = 0;
      for (int i = a; i < b && on < 0; i++) if (fabs(x[i]) > 1e-9) on = i - a;
      for (int i = b; i < b + RATE / 20 && off < 0; i++) if (fabs(x[i]) < 1e-9) off = i;
      for (int i = off; i < b + RATE / 20; i++) if (fabs(x[i]) > 1e-9) { off = i - b; break; }
      for (int i = (int)(0.5 * RATE); i < (int)(0.9 * RATE); i++) e1 += x[i] * x[i];
      for (int i = (int)(1.1 * RATE); i < (int)(1.5 * RATE); i++) e2 += x[i] * x[i];
      check(quiet && fabs(1000.0 * on / RATE - 2.9) < 0.8 && fabs(1000.0 * off / RATE - 7.8) < 0.8 && fabs(db(e1, e2)) < 0.5,
            "the noise comes in when the amp stands still, before and after the release", "LAW dirt amp", 1000.0 * off / RATE); }
    /* at Level 10 % a quiet voice's noise stops 55.6 ms after it came back (theirs: the last of it 63.4 ms after the key) */
    x = play("Osc1Level=0 %;AnalogNoise=10 %;AnalogNoiseBal=50 %;AnalogNoiseTone=50 %", 60, 0.1, 1.0, 1.5, 0);
    { int b = (int)(1.0 * RATE), last = 0;
      for (int i = b; i < (int)(1.5 * RATE); i++) if (x[i] != 0) last = i - b;
      check(fabs(1000.0 * last / RATE - 63.4) < 2, "at Level 10 % a quiet voice's noise stops (theirs 63.4 ms after the key)", "LAW dirt tail", 1000.0 * last / RATE); }
  }
  /* the effects behind the voice (statement 49, ../rack): a Gain at -6.02 dB in place 1 halves what is heard; with
   * GlobalFxPower off, or before the effects (trio_render_buses), the sound is the voice's own */
  {
    static float d[RATE * 2], g[RATE * 2], o[RATE * 2], al[RATE * 2], ar[RATE * 2], bl[RATE * 2], br[RATE * 2], r[RATE * 2];
    static char fx[20000]; const char *FX = "<VObjectArray name=\"EffectNodes\">\n<NodeStringState effect_name=\"Gain\" effect_class=\"VAmpGainS\">\n"
      "<EffectParamTuple name=\"Amp\" val=\"-6.0206 dB\" />\n</NodeStringState>\n</VObjectArray>\n";
    double half = 0, off = 0, pre = 0;
    for (int w = 0; w < 4; w++) {
      char *xml = preset(w == 2 ? "GlobalFxPower=0;FxPower1=1" : "GlobalFxPower=1;FxPower1=1"); char *end = strstr(xml, "</SynthPreset>"); trio *t = trio_new(RATE);
      snprintf(fx, sizeof fx, "%.*s%s%s", (int)(end - xml), xml, w ? FX : "", end);
      if (!t || trio_load(t, fx, strlen(fx))) { printf("FAIL the effects preset did not load\n"); exit(1); }
      trio_note_on(t, 1, 69, 1);
      if (w == 3) { trio_render_buses(t, al, ar, bl, br, RATE); for (int i = 0; i < RATE; i++) o[i] = al[i] + bl[i]; }
      else trio_render(t, w == 0 ? d : w == 1 ? g : o, r, RATE);
      trio_free(t);
      for (int i = 0; i < RATE; i++) {
        if (w == 1) half = fmax(half, fabs(g[i] - 0.5 * d[i]));
        if (w == 2) off = fmax(off, fabs(o[i] - d[i]));
        if (w == 3) pre = fmax(pre, fabs(o[i] - d[i]));
      }
    }
    check(half < 1e-5, "the effects: a Gain at -6.02 dB behind the voice halves it", "statement 49", half);
    check(off == 0 && pre < 1e-6, "the effects: none with GlobalFxPower off, none before them", "statement 49", fmax(off, pre));
  }
  /* the voice the effects follow (rack-q8 statement 6, the lab's `two fingers` takes): a Gain at -20 dB moved 50 % by
   * the press (slot 1 on Press+), four voices; a key pressed 110 at 0, a second pressed 20 at 0.5 s, the first up at
   * 1.0 s. With GlobalArpPower on the effects follow voice 1 throughout, after its key went up too; off, the newest */
  {
    static float al[RATE * 2], ar[RATE * 2], bl[RATE * 2], br[RATE * 2], o[RATE * 2], r[RATE * 2]; static char fx[20000];
    const char *FX = "<VObjectArray name=\"EffectNodes\">\n<NodeStringState effect_name=\"Gain\" effect_class=\"VAmpGainS\">\n"
      "<EffectParamTuple name=\"Amp\" val=\"-20.0 dB\" /><EffectParamTuple name=\"Amp_Mod1\" val=\"50 %\" />\n</NodeStringState>\n</VObjectArray>\n";
    static const double W[3][2] = { { 0.3, 0.45 }, { 0.8, 0.95 }, { 1.6, 1.9 } };
    double g[2][3]; int bad = 0;
    for (int w = 0; w < 2; w++) {
      for (int k = 0; k < 2; k++) {
        char *xml = preset(w ? "GlobalFxPower=1;FxPower1=1;VoiceCount=4;ModSource1=Press+;GlobalArpPower=0" : "GlobalFxPower=1;FxPower1=1;VoiceCount=4;ModSource1=Press+;GlobalArpPower=1");
        char *end = strstr(xml, "</SynthPreset>"); trio *t = trio_new(RATE); int at = 0;
        snprintf(fx, sizeof fx, "%.*s%s%s", (int)(end - xml), xml, FX, end);
        if (!t || trio_load(t, fx, strlen(fx))) { printf("FAIL the two-finger preset did not load\n"); exit(1); }
        for (int s = 0; s < 3; s++) {
          int n = s < 2 ? RATE / 2 : RATE;
          if (s == 0) { trio_note_on(t, 1, 60, 1); trio_press(t, 1, 110 / 127.0); }
          if (s == 1) { trio_note_on(t, 2, 67, 1); trio_press(t, 2, 20 / 127.0); }
          if (s == 2) trio_note_off(t, 1, 60, 0.5);
          if (k) { trio_render_buses(t, al + at, ar + at, bl + at, br + at, n); for (int i = at; i < at + n; i++) r[i] = al[i] + bl[i]; }
          else trio_render(t, o + at, ar + at, n);
          at += n;
        }
        trio_free(t);
      }
      for (int m = 0; m < 3; m++) {
        double so = 0, sp = 0;
        for (int i = (int)(W[m][0] * RATE); i < (int)(W[m][1] * RATE); i++) { so += (double)o[i] * o[i]; sp += (double)r[i] * r[i]; }
        g[w][m] = 10 * log10(so / sp);
      }
    }
    if (fabs(g[0][1] - g[0][0]) > 0.1 || fabs(g[0][2] - g[0][0]) > 0.1) bad++;          /* on: voice 1 throughout */
    if (g[1][1] - g[1][0] > -3 || fabs(g[1][2] - g[1][1]) > 0.1) bad++;                   /* off: the newest note */
    check(!bad, "the effects follow voice 1 with the page on, the newest note with it off", "LAW fx voice (rack-q8)", g[1][1] - g[1][0]);
  }
  /* a slot on the step page's own control (q8 statements 5 to 7, the lab's q8 takes): SeqPitch 0 moved 25 % by
   * macro 1, which stands at 100 %, on source 1 (a page control's _Mod1 reads source 1, a voice slot's ModSource0):
   * every note plays 12 semitones up, the first too, as voice 1's slots stand from the load. Source 0 is a macro at
   * 0, which a voice slot's reading would follow */
  {
    static float o[RATE], r[RATE]; static char pg[20000];
    const char *PAGE = "<NodeStringState name=\"ArpNode\" effect_name=\"Arpeggiator\" effect_class=\"VArpeggiator3\">\n"
      "<EffectParamTuple name=\"ArpInputEnable\" val=\"on\" /><EffectParamTuple name=\"SeqMode\" val=\"Step Seq\" />"
      "<EffectParamTuple name=\"ArpRate\" val=\"1/8 note\" /><EffectParamTuple name=\"ArpSequenceLength\" val=\"8\" />"
      "<EffectParamTuple name=\"SeqDuration\" val=\"90 %\" /><EffectParamTuple name=\"SeqPitch\" val=\"0\" />"
      "<EffectParamTuple name=\"SeqPitch_Mod1\" val=\"25.000000 %\" />\n</NodeStringState>\n";
    char *xml = preset("ModSource0=Perf2+;Perf2=0 %;ModSource1=Perf1+;Perf1=100 %"), *end = strstr(xml, "</SynthPreset>"); trio *t = trio_new(RATE); double f1, f3;
    snprintf(pg, sizeof pg, "%.*s%s%s", (int)(end - xml), xml, PAGE, end);
    if (!t || trio_load(t, pg, strlen(pg))) { printf("FAIL the page preset did not load\n"); exit(1); }
    trio_note_on(t, 1, 60, 1); trio_render(t, o, r, RATE); trio_free(t);
    f1 = 12 * log2(freq(o, 0.15, 0.1) / LAW_C4_HZ); f3 = 12 * log2(freq(o, 0.65, 0.1) / LAW_C4_HZ);
    check(fabs(f1 - 12) < 0.05 && fabs(f3 - 12) < 0.05, "a slot on the page's SeqPitch reads source 1: its notes 12 semitones up, the first too", "q8 statements 5 to 7, lab q8", f1);
  }
  /* a release whose R a macro moves after the key goes up is planned again from where it stands (the lab's env2
   * `release by macro moved after key-up`): Linear, sustain 100 %, R 200 ms, moved to 2 s 50 ms after key-up. A
   * quarter of the way gone, the straight way left 0.75 then falls at 1 / 2 s, so at 0.6 s after key-up the level is
   * 1 - (0.25 + 0.55 / 1.5) = 0.383 of the sustain; held, it would be silent; added up with the first w, 0.475 */
  {
    const char *xml = preset("AmpA=2.5 ms;AmpD=2.5 ms;AmpS=100 %;AmpMode=Linear;AmpR=200 ms;AmpRMod1=2 s;ModSource0=Perf1+;Perf1=0 %");
    trio *t = trio_new(RATE); static float l[2 * RATE], r[2 * RATE]; double s0 = 0, s1 = 0, k;
    if (!t || trio_load(t, xml, strlen(xml))) { printf("FAIL the release preset did not load\n"); exit(1); }
    trio_note_on(t, 1, 69, 1); trio_render(t, l, r, RATE);
    trio_note_off(t, 1, 69, 0.5); trio_render(t, l + RATE, r + RATE, RATE / 20);
    trio_macro(t, 0, 1); trio_render(t, l + RATE + RATE / 20, r + RATE + RATE / 20, RATE - RATE / 20); trio_free(t);
    for (int i = (int)(0.8 * RATE); i < (int)(0.9 * RATE); i++) s0 += l[i] * l[i];
    for (int i = (int)(1.59 * RATE); i < (int)(1.61 * RATE); i++) s1 += l[i] * l[i];
    k = sqrt(s1 / (0.02 * RATE)) / sqrt(s0 / (0.1 * RATE));
    check(fabs(k - 0.383) < 0.01, "a release whose R moves goes on from where it stands, at the new R over the way left", "LAW release time", k);
  }
  /* held keys with one voice (the lab's glide `priority` takes): 60, 67, 55, 62 go down 0.5 s apart, 60 and 67 come
   * up at 2.0 and 2.5 s. Highest: 60, then 67 kept through 55 and 62, then 62. Oldest: 60 kept, then 67, then 55.
   * Lowest: 60, 55 from its key on, kept through 62. Newest: every new key */
  {
    static const struct { const char *p; int want[5]; } C[4] = {
      { "VoiceCount=1;Priority=Highest", { 60, 67, 67, 67, 62 } }, { "VoiceCount=1;Priority=Oldest", { 60, 60, 60, 67, 55 } },
      { "VoiceCount=1;Priority=Lowest", { 60, 60, 55, 55, 55 } }, { "VoiceCount=1;Priority=Newest", { 60, 67, 55, 62, 62 } } };
    static const double AT[5] = { 0.4, 0.9, 1.4, 2.3, 2.8 };
    static float l[3 * RATE], r[3 * RATE]; double worst = 0;
    for (int c = 0; c < 4; c++) {
      static const int K[4] = { 60, 67, 55, 62 };
      const char *xml = preset(C[c].p); trio *t = trio_new(RATE); int at = 0;
      if (!t || trio_load(t, xml, strlen(xml))) { printf("FAIL the priority preset did not load\n"); exit(1); }
      for (int k = 0; k < 6; k++) {
        int to = k < 4 ? (int)((0.1 + 0.5 * k) * RATE) : (int)((2.0 + 0.5 * (k - 4)) * RATE);
        trio_render(t, l + at, r + at, to - at); at = to;
        if (k < 4) trio_note_on(t, 2, K[k], 1); else trio_note_off(t, 2, K[k - 4], 0.5);
      }
      trio_render(t, l + at, r + at, 3 * RATE - at); trio_free(t);
      for (int i = 0; i < 5; i++) worst = fmax(worst, fabs(12 * log2(freq(l, AT[i], 0.1) / LAW_C4_HZ) + 60 - C[c].want[i]));
    }
    check(worst < 0.1, "one voice, four keys: Priority says which sounds, and who takes over when one comes up", "LAW held keys", worst);
  }
  /* glide (the lab's glide takes, SOLO's laws): 60 from 0.1 to 0.5 s, then 72 alone at 1.0 s, 100 ms of glide. Legato
   * off: LinTime is half way at 50 ms (66), Exp1 at 72 - 12 e^-1 (67.6), Exp2 at 72 - 12 (1 + 2) e^-2 (67.1); Legato on:
   * a note apart does not glide. Strike glide 100 ms from 20 to 120 on a +12 st slot from the strike: 50 ms in, the
   * strike is 120 - 100 e^-1, the pitch 12 times that over 127 */
  {
    static const struct { const char *p; double want; } C[5] = {
      { "PitchGlide=100 ms;GlideMode=LinTime;Legato=off", 66 }, { "PitchGlide=100 ms;GlideMode=Exp1;Legato=off", 72 - 12 * 0.36787944 },
      { "PitchGlide=100 ms;GlideMode=Exp2;Legato=off", 72 - 36 * 0.13533528 }, { "PitchGlide=100 ms;GlideMode=LinTime;Legato=on", 72 },
      { "VelGlide=100 ms;ModSource0=OnVel+;OscPitchMod1=+12.0000 st", 60 + 12 * (120 - 100 * 0.36787944) / 127 } };
    static float l[2 * RATE], r[2 * RATE]; double worst = 0, got[5];
    for (int c = 0; c < 5; c++) {
      const char *xml = preset(C[c].p); trio *t = trio_new(RATE); int k2 = c == 4 ? 60 : 72;
      if (!t || trio_load(t, xml, strlen(xml))) { printf("FAIL the glide preset did not load\n"); exit(1); }
      trio_render(t, l, r, RATE / 10); trio_note_on(t, 1, 60, c == 4 ? 20 / 127.0 : 1);
      trio_render(t, l + RATE / 10, r + RATE / 10, 4 * RATE / 10); trio_note_off(t, 1, 60, 0.5);
      trio_render(t, l + RATE / 2, r + RATE / 2, RATE / 2); trio_note_on(t, 1, k2, c == 4 ? 120 / 127.0 : 1);
      trio_render(t, l + RATE, r + RATE, RATE / 2); trio_free(t);
      got[c] = 12 * log2(freq(l, 1.05, 0.01) / LAW_C4_HZ) + 60; worst = fmax(worst, fabs(got[c] - C[c].want));
    }
    check(worst < 0.3, "glide: LinTime, Exp1, Exp2 between notes apart, none apart with Legato, and the strike's glide", "LAW glide modes", worst);
  }
  /* the bend on channel 1 (lab `glide/master bend`, `tilt/key 100 bend`): key 72, the bend sent to +12 st at 0.5 s;
   * 20 ms on, the pitch stands 12 e^(-18.5 / 6) st short (heard from the next block, reached a block on, then one pole
   * of 6 ms). And with the filter's Key at 100 %, key 60 bent up 12 st passes its first overtone as key 72 does */
  {
    static float l[RATE], r[RATE]; double got, want, a[2]; trio *t; const char *xml = preset("");
    t = trio_new(RATE);
    if (!t || trio_load(t, xml, strlen(xml))) { printf("FAIL the bend preset did not load\n"); exit(1); }
    trio_note_on(t, 1, 72, 1); trio_render(t, l, r, RATE / 2); trio_bend(t, 0, 0.25); trio_render(t, l + RATE / 2, r + RATE / 2, RATE / 2); trio_free(t);
    got = 12 * log2(freq(l, 0.52, 0.004) / LAW_C4_HZ) + 60; want = 84 - 12 * exp(-0.0185 / 0.006);
    check(fabs(got - want) < 0.2, "a bend on channel 1 moves along one pole of 6 ms", "LAW bend on channel 1", got - want);
    xml = preset("Filt1Pwr=on;Filt1Key=100 %;Filt1Scale=+0.0000 st");
    for (int c = 0; c < 2; c++) {
      t = trio_new(RATE);
      if (!t || trio_load(t, xml, strlen(xml))) { printf("FAIL the bend preset did not load\n"); exit(1); }
      if (!c) trio_bend(t, 0, 0.25);
      trio_render(t, l, r, RATE / 10); trio_note_on(t, 1, c ? 72 : 60, 1); trio_render(t, l, r, RATE / 2); trio_free(t);
      a[c] = part(l, 523.2511306, 0.4, 40);
    }
    check(fabs(db(a[0], a[1])) < 0.1, "the filter's Key follows the bend on channel 1 as it does the key", "LAW bend on channel 1", db(a[0], a[1]));
  }
  /* the Euclid pad (lab group `pad`) through a slot of 12 st: where it rests, and how its spring swings */
  {
#define PADS "Osc1Sin=on;Osc1Wave=0 %;OscPitchMod1=+12.0000 st;EuclidRate=100 %;EuclidDamp=100 %;"
#define ST(at) (12 * log2(freq(x, at, 0.05) / LAW_C4_HZ))
    x = play(PADS "ModSource0=EuclidX;PerfX=25 %;EuclidAdjustX=100 %", 60, 0.5, 1.5, 1.6, &unknown);
    check(unknown == 0 && fabs(ST(1.0) - 9) < 0.02, "the pad's X is Base X and half of Mod X", "LAW pad", ST(1.0));
    x = play(PADS "ModSource0=EuclidRadius;PerfX=50 %;PerfY=0 %", 60, 0.5, 1.5, 1.6, 0);
    check(fabs(ST(1.0) - 12 * sqrt(0.5)) < 0.02, "its Radius is the way from the middle, 1 in a corner", "LAW pad", ST(1.0));
    x = play(PADS "ModSource0=EuclidAngle;PerfX=100 %;PerfY=100 %", 60, 0.5, 1.5, 1.6, 0);
    check(fabs(ST(1.0) - 3) < 0.02, "its Angle is a quarter toward the top right corner", "LAW pad", ST(1.0));
    x = play(PADS "ModSource0=EuclidAngle;PerfX=50 %;PerfY=50 %", 60, 0.5, 1.5, 1.6, 0);
    check(fabs(ST(1.0) + 9) < 0.02, "and -0.75 at rest in the middle", "LAW pad", ST(1.0));
    /* Rate 50 %, no Damp: from the middle toward X 0 the point swings over as far as the brake lets it, half a turn of
       10.1 a second (0.311 s) after the load, and is back after a whole one. The brake alone takes e^(-1.76 / 2 t) */
    x = play("Osc1Sin=on;Osc1Wave=0 %;OscPitchMod1=+12.0000 st;EuclidRate=50 %;EuclidDamp=0 %;ModSource0=EuclidX;PerfX=0 %;PerfY=50 %", 60, 0.05, 1.5, 1.6, 0);
    check(fabs(ST(0.312) + 6 * exp(-0.88 * 0.311)) < 0.25, "an undamped pad swings past where it goes", "LAW pad", ST(0.312));
    check(fabs(ST(0.623) - 6 * exp(-0.88 * 0.622)) < 0.25, "and back", "LAW pad", ST(0.623));
#undef ST
#undef PADS
  }
  /* other rates play the same note */
  {
    trio *t = trio_new(48000); const char *xml = preset(""); static float l[48000], r[48000]; double re = 0, im = 0;
    trio_load(t, xml, strlen(xml)); trio_note_on(t, 1, 69, 1); trio_render(t, l, r, 48000); trio_free(t);
    for (int i = 24000; i < 48000; i++) { double w = 2 * 3.14159265358979 * 440 * i / 48000; re += l[i] * cos(w); im += l[i] * sin(w); }
    check(2 * sqrt(re * re + im * im) / 24000 > 0.5 * part(keep, A4, 0.8, 40), "at 48 kHz too", "", 2 * sqrt(re * re + im * im) / 24000);
  }
  printf("%d of %d checks pass\n", checks - fails, checks);
  return fails != 0;
}
