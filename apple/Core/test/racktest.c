/* racktest.c - RACK (apple/Core/rack, the effects of ".Strobe2" and ".Cypher2" presets) on the bench, alone.
 *
 * Every one of the 29 kinds, at its defaults, in a made-up preset: numbers only, the same in any blocks, the same after
 * rack_reset as when new, silent again after silence, at 44.1, 88.2 and 96 kHz. Then the laws the sources say were
 * measured on the original (the effects run at twice the output's rate, so most of them are checked at 88.2 kHz):
 * EQ-Filter's low-pass and high-pass, the Delay's times and its left-only ear, the FXverb's check numbers, the shifter's
 * quarter turn as measured, RingMod's Drive curve, the reader's check numbers for Filter Mod, PhaseArray, Comp Chan, Comp Bus, PatternDelay, NoiseGate and FXverb's low shelf, Amber Chorus's, Drive's and the Enhancer's check numbers. How each sounds against the original is judged on the owner's PC only (fx-lab judge.py); no sound of
 * anyone's is here: the inputs are made up below.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../rack/rack.h"
#include "../rack/rack_int.h"

static int fails = 0, passes = 0;
static void check(int ok, const char *what) {
  if (ok) passes++; else { fails++; printf("FAIL %s\n", what); }
}
/* RingMod's curve: the knee on the input in the original's inner unit times Drive, and back out of that unit */
static double ring_knee(double u) { return rk_knee(0.98387 * u) / 0.98387; }

static const char *const kinds[29][2] = {
  { "FXverb", "VDSPFXpansionReverb" }, { "Delay", "VDelayStereo" }, { "Amber Chorus", "VChorusAmber" }, { "EQ-6F", "VEQ6FS" },
  { "PatternDelay", "VPatternDelay" }, { "Phaser", "VPhaser12" }, { "Amber Formants", "VFilterString" }, { "Drive", "VAudioShaperS" },
  { "TinCanVerb", "VReverbS" }, { "EQ-Filter", "VFiltersSSLChanS" }, { "Gain", "VAmpGainS" }, { "EQ", "VEQSSLESeriesS" },
  { "Chorus", "VChorusS" }, { "Comp Chan", "VCompressorUrei1176S" }, { "DirtyDAC", "VDirtyDAC" }, { "BitCrusher", "VBitCrusherS" },
  { "FreqShift", "VFreqShifterS" }, { "Enhancer", "VEnhancer" }, { "RingMod", "VRingModS" }, { "Flanger", "VFlangerS" },
  { "Comp Bus", "VCompressorSSLMixbusS" }, { "Filter Mod", "VFilterAutoS" }, { "Comp VCA", "VCompressorFastS" },
  { "PhaseArray", "VPhaseArray" }, { "DirtyDelay", "VDelayStereoDirty" }, { "PitchEQ", "VPitchEQ" }, { "NoiseGate", "VNoiseGateS" },
  { "RingModAnalog", "VRingModAnalogS" }, { "EnvShaper", "VDSPDrumDynamics" } };

/* a made-up preset with one effect in place 1 and the given controls ("name=value;name=value") */
static size_t preset(char *out, size_t cap, const char *name, const char *cls, const char *sets) {
  size_t n = (size_t)snprintf(out, cap, "<VObjectArray name=\"EffectNodes\" count=\"6\"><NodeStringState effect_name=\"%s\" effect_class=\"%s\" "
                                        "preset_name=\"\"><VObjectArray name=\"effect_params\">", name, cls);
  while (sets && *sets && n < cap) {
    const char *eq = strchr(sets, '='), *end = strchr(sets, ';');
    if (!eq) break;
    if (!end) end = sets + strlen(sets);
    n += (size_t)snprintf(out + n, cap - n, "<EffectParamTuple name=\"%.*s\" val=\"%.*s\" />", (int)(eq - sets), sets, (int)(end - eq - 1), eq + 1);
    sets = *end ? end + 1 : end;
  }
  n += (size_t)snprintf(out + n, cap - n, "</VObjectArray></NodeStringState></VObjectArray><NodeStringState name=\"ArpNode\" effect_class=\"VArpeggiator3\"></NodeStringState>");
  return n;
}

static rack *with(double rate, const char *name, const char *cls, const char *sets) {
  static char text[4096];
  rack *r = rack_new(rate); rack_ctl c;
  size_t n = preset(text, sizeof text, name, cls, sets);
  if (!r) return NULL;
  rack_load(r, text, n); rack_tempo(r, 120); rack_song(r, 1.0); rack_ctl_init(&c); rack_set(r, &c);
  return r;
}

/* a made-up input: a falling noise burst, then a sine that swells, then a click on the left */
static unsigned seed = 1;
static float noise(void) { seed = seed * 1664525u + 1013904223u; return (float)((seed >> 8) * (1.0 / 8388608.0) - 1.0); }
static void made_up(float *l, float *r, int n, double rate) {
  seed = 1;
  for (int i = 0; i < n; i++) {
    double t = i / rate, x = 0;
    if (t < 0.3) x += 0.5 * exp(-t * 12) * noise();
    if (t >= 0.3 && t < 1.2) x += 0.4 * sin(2 * 3.14159265358979 * 220 * t) * (t - 0.3) / 0.9;
    l[i] = (float)x; r[i] = (float)(x * 0.7);
  }
  if (n > (int)(1.3 * rate)) l[(int)(1.3 * rate)] += 0.8f;
}

static int finite_and_bounded(const float *a, int n, float most) {
  for (int i = 0; i < n; i++) if (!isfinite(a[i]) || fabsf(a[i]) > most) return 0;
  return 1;
}

static void every_kind(double rate) {
  int n = (int)(1.5 * rate);
  float *il = calloc(n, 4), *ir = calloc(n, 4), *ol = calloc(n, 4), *or_ = calloc(n, 4), *ol2 = calloc(n, 4), *or2 = calloc(n, 4), *z = calloc(4096, 4);
  char what[160];
  made_up(il, ir, n, rate);
  for (int k = 0; k < 29; k++) {
    rack *r = with(rate, kinds[k][0], kinds[k][1], NULL); int quiet = 0, same = 1;
    snprintf(what, sizeof what, "%s at %.1f kHz: made by rack_new and read", kinds[k][0], rate / 1000);
    check(r && !strcmp(rack_place_name(r, 0), kinds[k][0]) && rack_unknown(r) == 0, what);
    if (!r) continue;
    rack_render(r, il, ir, NULL, NULL, ol, or_, n);
    snprintf(what, sizeof what, "%s at %.1f kHz: numbers only, under 30", kinds[k][0], rate / 1000);
    check(finite_and_bounded(ol, n, 30) && finite_and_bounded(or_, n, 30), what);
    rack_reset(r); rack_song(r, 1.0);   /* after a reset (which puts the song at 0), in blocks of every size: the very same frames */
    for (int at = 0, b = 1; at < n; at += b, b = b * 7 % 61 + 1) {
      if (b > n - at) b = n - at;
      rack_render(r, il + at, ir + at, NULL, NULL, ol2 + at, or2 + at, b);
    }
    for (int i = 0; i < n; i++) if (ol[i] != ol2[i] || or_[i] != or2[i]) { same = 0; break; }
    snprintf(what, sizeof what, "%s at %.1f kHz: the same in any blocks, and after rack_reset as when new", kinds[k][0], rate / 1000);
    check(same, what);
    for (int s = 0; s < (int)(40 * rate / 4096) && !quiet; s++) { rack_render(r, z, z, NULL, NULL, ol2, or2, 4096); quiet = rack_quiet(r); }
    snprintf(what, sizeof what, "%s at %.1f kHz: quiet within 40 s of silence", kinds[k][0], rate / 1000);
    check(quiet, what);
    rack_free(r);
  }
  free(il); free(ir); free(ol); free(or_); free(ol2); free(or2); free(z);
}

/* the size (dB) of a sine of hz after the effect, from frames well after its start */
static double through(rack *r, double rate, double hz) {
  int n = (int)(0.5 * rate), from = n / 2; float *l = malloc(n * 4), *rr = malloc(n * 4), *ol = malloc(n * 4), *orr = malloc(n * 4);
  double c = 0, s = 0;
  for (int i = 0; i < n; i++) l[i] = rr[i] = (float)(0.1 * sin(2 * 3.14159265358979 * hz * i / rate));
  rack_render(r, l, rr, NULL, NULL, ol, orr, n);
  for (int i = from; i < n; i++) { double w = 2 * 3.14159265358979 * hz * i / rate; c += ol[i] * cos(w); s += ol[i] * sin(w); }
  free(l); free(rr); free(ol); free(orr);
  return 20 * log10(2 * sqrt(c * c + s * s) / (n - from) / 0.1);
}

static void laws(void) {
  const double rate = 88200;
  char what[200];
  /* EQ-Filter's low-pass: two poles, Butterworth, the bilinear way at the effect's own rate (null -103.6 dB) */
  {
    rack *r = with(rate, "EQ-Filter", "VFiltersSSLChanS", "LPIn=on;LPFreq=2000 Hz");
    double at = through(r, rate, 2000), oct = (rack_reset(r), through(r, rate, 4000));
    snprintf(what, sizeof what, "EQ-Filter low-pass 2 kHz: -3.01 dB at its corner (%.3f), -12.3 dB an octave up (%.2f)", at, oct);
    check(fabs(at + 3.0103) < 0.02 && fabs(oct + 12.30) < 0.1, what);
    rack_free(r);
  }
  /* Delay: both lines hear the left input (where its taps fall is checked with the reader's numbers below) */
  {
    int n = 50000; float *l = calloc(n, 4), *rr = calloc(n, 4), *ol = calloc(n, 4), *orr = calloc(n, 4);
    int lmax = 0; rack *r;
    r = with(rate, "Delay", "VDelayStereo", "Time=1/8 note;Feedback=0 %");
    l[0] = 0; rr[0] = 1; rack_render(r, l, rr, NULL, NULL, ol, orr, n);
    { double e = 0; for (int i = 0; i < n; i++) e += ol[i] * ol[i] + orr[i] * orr[i]; check(e < 1e-20, "Delay: a click on the right alone gives no echo (SumInput off)"); }
    rack_free(r);
    r = with(rate, "Delay", "VDelayStereo", "Time=1/8 note;Feedback=0 %;SumInput=on");
    rack_render(r, l, rr, NULL, NULL, ol, orr, n); lmax = 0;
    for (int i = 1; i < n; i++) if (fabsf(ol[i]) > fabsf(ol[lmax])) lmax = i;
    snprintf(what, sizeof what, "Delay, SumInput on: a click on the right alone echoes at half its size (%.4f)", ol[lmax]);
    check(fabs(ol[lmax] - 0.5) < 0.01, what);
    rack_free(r); free(l); free(rr); free(ol); free(orr);
  }
  /* FXverb, as the code reader wrote its network down: its own check numbers (one frame of 1 on the left and 0.25 on
   * the right, all wet), at the frames the moving all-passes do not reach (the click itself, the first pass of the
   * ring through both all-passes' straight paths, the first pair of early taps) and the energy before the ring's echoes */
  for (int c = 0; c < 2; c++) {
    int n = 20000, fa[5] = { 0, 4092, 4464, 15259, 16479 }, fb[3] = { 0, 1954, 2131 }, *f = c ? fb : fa, nf = c ? 3 : 5, ok = 1;
    static const double wa[5][2] = { { 0.306508, 0.094627 }, { 0.051023, 0.051023 }, { 0.051023, 0.051023 }, { 0.028636, 0.007160 }, { 0.002165, 0.008661 } },
                        wb[3][2] = { { 0.397794, 0.124615 }, { 0.116947, 0.116947 }, { 0.116947, 0.116947 } };
    float *l = calloc(n, 4), *rr = calloc(n, 4), *ol = calloc(n, 4), *orr = calloc(n, 4);
    rack *r = with(rate, "FXverb", "VDSPFXpansionReverb", c ? "Room Size=30 %;Decay=90 %;Density=90 %;Damping Gain=20 %;Damping Freq=80 %;Predelay=50 %"
                                                             : "Room Size=75 %;Decay=60 %;Density=50 %;Damping Gain=50 %;Damping Freq=50 %;Predelay=0 %");
    double e0 = 0, e1 = 0;
    l[0] = 1; rr[0] = 0.25f; rack_render(r, l, rr, NULL, NULL, ol, orr, n);
    for (int i = 0; i < nf; i++) { const double *w = c ? wb[i] : wa[i]; if (fabs(ol[f[i]] - w[0]) > 2e-6 || fabs(orr[f[i]] - w[1]) > 2e-6) ok = 0; }
    for (int i = 4000; i < 8000; i++) { e0 += ol[i] * ol[i]; e1 += orr[i] * orr[i]; }
    if (!c && (fabs(e0 - 0.022752) > 2e-6 || fabs(e1 - 0.022752) > 2e-6)) ok = 0;
    snprintf(what, sizeof what, "FXverb case %c: the reader's check numbers (frame 0: %.6f %.6f; frame %d: %.6f%s)", 'A' + c, ol[0], orr[0], f[1], ol[f[1]],
             c ? "" : "; energy 4000-7999 0.022752 a side");
    check(ok, what);
    rack_free(r); free(l); free(rr); free(ol); free(orr);
  }
  /* Flanger: the code reader's check numbers (rack-q6), a click of 1.0 on the left at the effect's first frame, Freq
   * 0.5 Hz, Depth 50 %, Pos 1 ms, Feedback 70 %, Spread 0, Phase 180: frames 0-3, 170-180 and every fourth of
   * 340-360, times 1000, within 0.006. The smoothing starts at 0, so the line is still short here. */
  {
    static const int f[21] = { 0, 1, 2, 3, 170, 171, 172, 173, 174, 175, 176, 177, 178, 179, 180, 340, 344, 348, 352, 356, 360 };
    static const double wl[21] = { 0.000, -1.609, 320.296, 3.653, -2.488, -2.406, -2.326, -2.247, -2.169, -2.094, -2.019, -1.946, -1.875, -1.805, -1.736,
                                   0.368, 0.346, 0.325, 0.303, 0.282, 0.261 };
    static const double wr[21] = { 0.000, -1.609, 103.831, 6.961, -0.906, -0.878, -0.850, -0.823, -0.796, -0.770, -0.744, -0.719, -0.694, -0.669, -0.645,
                                   0.133, 0.126, 0.118, 0.111, 0.104, 0.097 };
    int n = 400; float *l = calloc(n, 4), *rr = calloc(n, 4), *ol = calloc(n, 4), *orr = calloc(n, 4); double worst = 0;
    rack *r = with(rate, "Flanger", "VFlangerS", "Freq=0.5 Hz;Depth=50 %;Pos=1 ms;Feedback=70 %;Spread=0 %;Phase=180 deg");
    l[0] = 1; rack_render(r, l, rr, NULL, NULL, ol, orr, n);
    for (int i = 0; i < 21; i++) { double a = fabs(1000 * ol[f[i]] - wl[i]), b = fabs(1000 * orr[f[i]] - wr[i]); if (a > worst) worst = a; if (b > worst) worst = b; }
    snprintf(what, sizeof what, "Flanger: the code reader's check numbers (frame 2: %.3f %.3f; worst off %.4f)", 1000 * ol[2], 1000 * orr[2], worst);
    check(worst < 0.006, what);
    rack_free(r); free(l); free(rr); free(ol); free(orr);
  }
  /* EnvShaper: the code reader's check numbers (rack-q6), its gain itself on 0.5 for 4410 frames and then 0.05, the
   * controls not named at 50 %, within 0.0015 */
  {
    static const char *sets[6] = { "Attack=100 %", "Attack=0 %", "Sustain=100 %", "Sustain=0 %", "Sustain=100 %;Fast Sustain=0 %", "Attack=75 %;Sustain=75 %;Fast Sustain=0 %" };
    static const int fa[7] = { 1, 50, 100, 500, 1000, 3000, 5000 }, fs[7] = { 6000, 7000, 8000, 10000, 14000, 20000, 44100 };
    static const double want[6][7] = { { 7.968, 7.602, 7.237, 5.033, 3.441, 1.453, 1.018 }, { 0.000, 0.001, 0.009, 0.330, 0.740, 0.997, 1.000 },
      { 1.000, 1.000, 1.000, 1.127, 2.129, 3.442, 4.993 }, { 1.000, 1.000, 1.000, 0.883, 0.363, 0.118, 0.025 },
      { 1.036, 1.913, 2.763, 4.061, 5.102, 4.971, 1.975 }, { 1.018, 1.407, 1.735, 2.185, 2.520, 2.479, 1.433 } };
    int n = 44101; float *l = malloc(n * 4), *rr = malloc(n * 4), *ol = malloc(n * 4), *orr = malloc(n * 4); double worst = 0;
    for (int c = 0; c < 6; c++) {
      rack *r = with(rate, "EnvShaper", "VDSPDrumDynamics", sets[c]); const int *f = c < 2 ? fa : fs;
      for (int i = 0; i < n; i++) l[i] = rr[i] = i < 4410 ? 0.5f : 0.05f;
      rack_render(r, l, rr, NULL, NULL, ol, orr, n);
      for (int i = 0; i < 7; i++) { double g = ol[f[i]] / (f[i] < 4410 ? 0.5 : 0.05), d = fabs(g - want[c][i]); if (d > worst) worst = d; if (fabs(orr[f[i]] - ol[f[i]]) > 1e-7) worst = 9; }
      rack_free(r);
    }
    snprintf(what, sizeof what, "EnvShaper: the code reader's check numbers, the same gain on both sides (worst off %.4f)", worst);
    check(worst < 0.0015, what);
    free(l); free(rr); free(ol); free(orr);
  }
  /* RingModAnalog: the code reader's check numbers (rack-q6), 0.5 sin(2 pi 200 n / 88200) on both sides, Pitch -12,
   * Drive 50 and Tone 0 unless said, times 1000, within 0.05 (the shelf's rows differ by up to 0.02) */
  {
    static const char *sets[5] = { "Mode=Sin;Pitch=-12 st;Drive=50 %;Tone=0 %", "Mode=Tri;Pitch=-12 st;Drive=100 %;Tone=0 %", "Mode=Sin9;Pitch=-12 st;Drive=0 %;Tone=0 %",
                                   "Mode=Sin3;Pitch=12 st;Drive=50 %;Tone=50 %", "Mode=Sin;Pitch=-12 st;Drive=50 %;Tone=-50 %" };
    static const int f[7] = { 1, 10, 50, 100, 200, 400, 1600 };
    static const double want[5][7] = { { 14.098, 133.121, 465.150, 383.183, 0.055, -400.819, -116.062 }, { 14.158, 139.445, 550.832, 531.603, 0.165, -431.564, -183.419 },
      { 13.644, 91.595, 111.052, 167.249, 0.000, -126.237, -24.790 }, { 21.209, 120.446, 216.260, 7.233, 29.027, -0.105, -221.155 },
      { 5.727, 60.914, 354.384, 576.620, 224.746, -772.729, -28.432 } };
    int n = 1601; float *l = malloc(n * 4), *rr = malloc(n * 4), *ol = malloc(n * 4), *orr = malloc(n * 4); double worst = 0;
    for (int c = 0; c < 5; c++) {
      rack *r = with(rate, "RingModAnalog", "VRingModAnalogS", sets[c]);
      for (int i = 0; i < n; i++) l[i] = rr[i] = (float)(0.5 * sin(2 * 3.14159265358979 * 200 * i / 88200.0));
      rack_render(r, l, rr, NULL, NULL, ol, orr, n);
      for (int i = 0; i < 7; i++) { double d = fabs(1000 * ol[f[i]] - want[c][i]); if (d > worst) worst = d; }
      rack_free(r);
    }
    snprintf(what, sizeof what, "RingModAnalog: the code reader's check numbers, all four waves (worst off %.4f)", worst);
    check(worst < 0.05, what);
    free(l); free(rr); free(ol); free(orr);
  }
  /* DirtyDelay: the code reader's check numbers for its base click (rack-q6): 1.0 on both sides after 44101 silent
   * frames, 120 BPM, the host's buffers counted anew from frame 44100 as in the lab; the left echo from 44100 frames
   * after it and the right from 22050, 40 frames each, null under -55 dB (the reader's own model of rack-q6 counted the
   * buffers on from 0, which moves the swing a little) */
  {
    static const double wl[40] = { -1.550, 4.175, 20.829, 48.298, 80.672, 109.507, 127.659, 131.656, 122.153, 102.924, 79.173, 55.892, 36.694, 23.312,
      15.693, 12.496, 11.768, 11.582, 10.511, 7.864, 3.696, -1.351, -6.313, -10.186, -12.167, -11.821, -9.141, -4.523, 1.331, 7.547, 13.237, 17.625,
      19.934, 15.706, 11.038, 6.750, 3.386, 1.210, 0.237, 0.292 };
    static const double wr[40] = { -0.412, -1.485, -1.199, 5.688, 23.633, 51.671, 83.419, 110.607, 126.738, 129.115, 118.972, 100.287, 78.080, 56.867,
      39.671, 27.687, 20.502, 16.659, 14.324, 11.882, 8.315, 3.359, -2.565, -8.571, -13.590, -16.659, -17.131, -14.806, -9.950, -3.225, 4.438, 12.004,
      18.273, 17.418, 14.540, 10.712, 6.858, 3.658, 1.511, 0.547 };
    int pre = 44101, n = pre + 44100 + 60; float *l = calloc(n, 4), *rr = calloc(n, 4), *ol = calloc(n, 4), *orr = calloc(n, 4);
    double el = 0, er = 0, sl = 0, sr = 0, nl, nr;
    rack *r = with(rate, "DirtyDelay", "VDelayStereoDirty", ""); rack_song(r, 0);
    l[pre] = rr[pre] = 1;
    for (int done = 0, m; done < n; done += m) {
      m = n - done < 64 ? n - done : 64; if (done < 44100 && done + m > 44100) m = 44100 - done;
      if (done == 44100) rack_host_buffers(r);
      rack_render(r, l + done, rr + done, NULL, NULL, ol + done, orr + done, m);
    }
    for (int k = 0; k < 40; k++) {
      double a = 1000 * ol[pre + 44100 + k] - wl[k], b = 1000 * orr[pre + 22050 + k] - wr[k];
      el += a * a; er += b * b; sl += wl[k] * wl[k]; sr += wr[k] * wr[k];
    }
    nl = 10 * log10(el / sl); nr = 10 * log10(er / sr);
    snprintf(what, sizeof what, "DirtyDelay: the code reader's check numbers for its base click (left echo %.1f dB, right %.1f dB)", nl, nr);
    check(nl < -55 && nr < -55, what);
    rack_free(r); free(l); free(rr); free(ol); free(orr);
  }
  /* Drive at 20 dB on a loud 1 kHz sine, once the low cut after the curve (4.21 Hz) has taken out the DC: OpAmp swings
   * between its rails, +-1.012; HalfRect between +1.012 and -0.1 (measured; the low cut tilts the flat tops a little,
   * so within 1 %) */
  for (int way = 0; way < 2; way++) {
    int n = (int)(0.6 * rate), from = (int)(0.5 * rate); float *l = malloc(n * 4), *rr = malloc(n * 4), *ol = malloc(n * 4), *orr = malloc(n * 4);
    rack *r = with(rate, "Drive", "VAudioShaperS", way ? "Mode=HalfRect;Drive=20 dB" : "Mode=OpAmp;Drive=20 dB");
    double hi = -9, lo = 9, want = way ? 1.112 : 2.024;
    for (int i = 0; i < n; i++) l[i] = rr[i] = (float)(0.5 * sin(2 * 3.14159265358979 * 1000 * i / rate));
    rack_render(r, l, rr, NULL, NULL, ol, orr, n);
    for (int i = from; i < n; i++) { if (ol[i] > hi) hi = ol[i]; if (ol[i] < lo) lo = ol[i]; }
    snprintf(what, sizeof what, "Drive %s 20 dB: swings %.3f from top to bottom (%.4f)", way ? "HalfRect" : "OpAmp", want, hi - lo);
    check(fabs((hi - lo) / want - 1) < 0.01, what);
    rack_free(r); free(l); free(rr); free(ol); free(orr);
  }
  /* BitCrusher holds at twice its Freq (measured): a slow ramp at Freq 1 kHz changes 2000 times a second */
  {
    int n = (int)(0.1 * rate), steps = 0; float *l = malloc(n * 4), *rr = malloc(n * 4), *ol = malloc(n * 4), *orr = malloc(n * 4);
    rack *r = with(rate, "BitCrusher", "VBitCrusherS", "Freq=1 kHz");
    for (int i = 0; i < n; i++) l[i] = rr[i] = (float)(0.2 * i / n);
    rack_render(r, l, rr, NULL, NULL, ol, orr, n);
    for (int i = 1; i < n; i++) if (fabsf(ol[i] - ol[i - 1]) > 1e-4f) steps++;
    snprintf(what, sizeof what, "BitCrusher Freq 1 kHz: 200 steps in a tenth of a second (%d)", steps);
    check(abs(steps - 200) <= 1, what);
    rack_free(r); free(l); free(rr); free(ol); free(orr);
  }
  /* DirtyDAC: two Butterworth low-pass stages at Frequency x (1.5 - AntiAlias), so -6.02 dB at 10 kHz for 10 kHz and 50 % */
  {
    rack *r = with(rate, "DirtyDAC", "VDirtyDAC", "Frequency=10 kHz;AntiAlias=50 %");
    double at = through(r, rate, 10000), low = (rack_reset(r), through(r, rate, 1000));
    snprintf(what, sizeof what, "DirtyDAC 10 kHz, AntiAlias 50 %%: -6.02 dB at 10 kHz (%.3f), whole at 1 kHz (%.3f)", at, low);
    check(fabs(at + 6.0206) < 0.05 && fabs(low) < 0.01, what);
    rack_free(r);
  }
  /* Enhancer (the code reader, rack-q1 statement 14): a steady sine at four times Frequency, Amount 8 dB, comes out
   * 10.4 dB up in Mode I and 5.3 dB up in Modes II to IV, where the high part is turned over */
  {
    rack *r = with(rate, "Enhancer", "VEnhancer", "Frequency=1 kHz;Amount=8 dB;Mode=I");
    double one = through(r, rate, 4000), two;
    rack_free(r); r = with(rate, "Enhancer", "VEnhancer", "Frequency=1 kHz;Amount=8 dB;Mode=II"); two = through(r, rate, 4000);
    snprintf(what, sizeof what, "Enhancer 1 kHz, Amount 8 dB, a 4 kHz sine: Mode I %.2f dB up (10.4), Mode II %.2f (5.3)", one, two);
    check(fabs(one - 10.4) < 0.15 && fabs(two - 5.3) < 0.15, what);
    rack_free(r);
  }
  /* Amber Formants, the code reader's check numbers (rack-q3): Freq1..4 300, 900, 2000, 3500 Hz, Res 85 %, wet only,
   * 0.1 in frame 0 and then nothing; frames 1 to 200 at 88.2 kHz, times 10000, all four bands, band 2 alone, band 4
   * alone (one section fed the high-pass's high turned over) and Notch (eight sections in a row: nothing before frame 7) */
  {
    static const char *const sets[4] = { "Res=85 %", "Res=85 %;Gain1=-oo dB;Gain3=-oo dB;Gain4=-oo dB", "Res=85 %;Gain1=-oo dB;Gain2=-oo dB;Gain3=-oo dB", "Res=85 %;Notch=on" };
    static const char *const way[4] = { "all four", "band 2", "band 4", "Notch" };
    static const int at[10] = { 1, 2, 3, 4, 5, 10, 20, 50, 100, 200 };
    static const double want[4][10] = { { -86.685, -71.008, -45.620, -18.898, 7.600, 91.599, -53.053, 4.727, 8.051, 12.379 },
                                        { 0, 1.478, 2.917, 4.251, 5.469, 9.622, 7.570, -22.930, 29.919, 24.475 },
                                        { -86.685, -79.610, -62.377, -42.491, -21.329, 60.563, -17.290, -19.303, -3.744, -0.059 },
                                        { 0, 0, 0, 0, 0, -165.166, 52.529, -18.947, -10.352, 1.117 } };
    int n = 201; float *l = calloc(n, 4), *rr = calloc(n, 4), *ol = calloc(n, 4), *orr = calloc(n, 4);
    for (int k = 0; k < 4; k++) {
      char s2[160]; double worst = 0;
      snprintf(s2, sizeof s2, "WetMix=100 %%;%s", sets[k]);
      rack *r = with(88200, "Amber Formants", "VFilterString", s2);
      memset(l, 0, (size_t)n * 4); memset(rr, 0, (size_t)n * 4); l[0] = rr[0] = 0.1f;
      rack_render(r, l, rr, NULL, NULL, ol, orr, n);
      for (int q = 0; q < 10; q++) if (fabs(ol[at[q]] * 1e4 - want[k][q]) > worst) worst = fabs(ol[at[q]] * 1e4 - want[k][q]);
      if (k == 3 && fabs(ol[7] * 1e4 - 785.167) > worst) worst = fabs(ol[7] * 1e4 - 785.167);
      snprintf(what, sizeof what, "Amber Formants %s: the reader's check numbers to frame 200 (off by %.4f in 10000ths)", way[k], worst);
      check(worst < 0.005 && ol[0] == 0, what);
      rack_free(r);
    }
    free(l); free(rr); free(ol); free(orr);
  }
  /* Comp VCA at Threshold -20 dB, Ratio 4: a sine of 261.63 Hz peaking 12 dB over it comes out within 0.2 dB of the take's -15.85 dB (0.658 x 12 dB down), and
   * InGain 6 dB takes about 0.658 x 6 dB more without lifting the sound (take: -19.84) */
  {
    const char *sets[2] = { "Threshold=-20 dB;Ratio=4.0;InGain=0 dB", "Threshold=-20 dB;Ratio=4.0;InGain=6 dB" };
    double got[2];
    int n = (int)(1.0 * rate), from = (int)(0.7 * rate); float *l = malloc(n * 4), *rr = malloc(n * 4), *ol = malloc(n * 4), *orr = malloc(n * 4);
    for (int k = 0; k < 2; k++) {
      rack *r = with(rate, "Comp VCA", "VCompressorFastS", sets[k]); double c = 0, sn = 0;
      for (int i = 0; i < n; i++) l[i] = rr[i] = (float)(pow(10, -8 / 20.0) * sin(2 * 3.14159265358979 * 261.63 * i / rate));
      rack_render(r, l, rr, NULL, NULL, ol, orr, n);
      for (int i = from; i < n; i++) c += (double)ol[i] * ol[i];      /* as the takes were read: the root of twice the mean square */
      got[k] = 10 * log10(2 * c / (n - from)); (void)sn;
      rack_free(r);
    }
    snprintf(what, sizeof what, "Comp VCA -20 dB, 4: a -8 dB sine out at -15.85 dB (%.2f), InGain 6 dB at -19.84 (%.2f)", got[0], got[1]);
    check(fabs(got[0] + 15.85) < 0.2 && fabs(got[1] + 19.84) < 0.2, what);
    free(l); free(rr); free(ol); free(orr);
  }
  /* Chorus at Depth 0: half the click at once on its own side, then all of it 15 ms later on both sides (the four
   * lines meet at 15 ms; a left click reaches the right through the lines alone) */
  {
    int n = (int)(0.05 * rate); float *l = calloc(n, 4), *rr = calloc(n, 4), *ol = calloc(n, 4), *orr = calloc(n, 4);
    rack *r = with(rate, "Chorus", "VChorusS", "Depth=0 %"); int at = (int)lround(0.015 * rate);
    l[0] = 1; rack_render(r, l, rr, NULL, NULL, ol, orr, n);
    snprintf(what, sizeof what, "Chorus Depth 0: the click at 0.5 (%.4f), right silent (%.4f), then 0.5 a side 15 ms later (%.4f, %.4f)", ol[0], orr[0], ol[at], orr[at]);
    check(fabs(ol[0] - 0.5) < 1e-6 && fabs(orr[0]) < 1e-6 && fabs(ol[at] - 0.5) < 1e-4 && fabs(orr[at] - 0.5) < 1e-4, what);
    rack_free(r); free(l); free(rr); free(ol); free(orr);
  }
  /* rack-q9, the code reader's numbers to check a build with: FreqShift's first eight frames for a single 1 at +12 st;
   * Comp VCA's gain over a step from 0.5 to 0.05 (inside, after the input's 0.98387); a single 0.5 into Phaser's four
   * stages at +24 st, Res 50 %, both signs; Delay's taps at 120 BPM, Swing 100 %, once its swing has frozen, and a
   * filtered echo with feedback */
  {
    int n = 200000; float *l = calloc(n, 4), *rr = calloc(n, 4), *ol = calloc(n, 4), *orr = calloc(n, 4);
    static const double fs[8] = { 0.000043, -0.002386, -0.020343, 0.096103, 0.215521, -0.400665, -0.335463, 0.152777 };
    static const int vat[9] = { 0, 10, 88, 441, 8819, 8820, 9702, 17640, 52919 };
    static const double vdb[9] = { -0.1785, -1.6569, -6.3858, -9.1742, -9.3196, -9.3192, -9.0004, -6.3613, -0.6820 };
    static const double ph[2][6] = { { 0.350782, -0.080193, -0.255295, -0.229118, -0.110341, 0.008110 }, { -0.350782, 0.338612, -0.055355, 0.139269, 0.011802, 0.060418 } };
    static const char *notes[9] = { "1/64 note", "1/16 note", "1/8 note", "1/8d note", "1/4t note", "1/4 note", "1/4d note", "1/2t note", "1/2 note" };
    static const int tl[9] = { 2756, 11025, 22050, 33072, 29398, 44099, 66143, 58794, 88196 }, tr[9] = { 1406, 5622, 11244, 16677, 14914, 22082, 33072, 29398, 44099 };
    double worst = 0; int taps = 0;
    rack *r = with(88200, "FreqShift", "VFreqShifterS", "Pitch=+12 st;Amp=0 dB"); l[0] = rr[0] = 1;
    rack_render(r, l, rr, NULL, NULL, ol, orr, 8);
    for (int i = 0; i < 8; i++) worst = fmax(worst, fabs(ol[i] - fs[i]));
    snprintf(what, sizeof what, "FreqShift +12 st, a single 1: the reader's eight frames within %.1e", worst);
    check(worst < 2e-6, what); rack_free(r);
    r = with(88200, "Comp VCA", "VCompressorFastS", "Threshold=-20 dB;Ratio=4;Attack=1 ms;Release=100 ms");
    for (int i = 0; i < 60000; i++) l[i] = rr[i] = (float)((i < 8820 ? 0.5 : 0.05) / 0.98387);
    rack_render(r, l, rr, NULL, NULL, ol, orr, 60000); worst = 0;
    for (int k = 0; k < 9; k++) worst = fmax(worst, fabs(20 * log10(ol[vat[k]] / l[vat[k]]) - vdb[k]));
    snprintf(what, sizeof what, "Comp VCA -20 dB, 4, 1 ms, 100 ms: the gain at the reader's nine frames within %.5f dB", worst);
    check(worst < 1e-3, what); rack_free(r);
    worst = 0;
    for (int m = 0; m < 2; m++) {
      r = with(88200, "Phaser", "VPhaser12", m ? "Mode=P4-;Pitch=+24 st;Res=50 %;Depth=0 st" : "Mode=P4+;Pitch=+24 st;Res=50 %;Depth=0 st");
      memset(l, 0, 4 * 64); memset(rr, 0, 4 * 64); l[0] = (float)(0.5 / 0.98387);
      rack_render(r, l, rr, NULL, NULL, ol, orr, 64);
      for (int i = 0; i < 6; i++) worst = fmax(worst, fabs(ol[i] * 0.98387 - ph[m][i]));
      rack_free(r);
    }
    snprintf(what, sizeof what, "Phaser P4+ and P4-, +24 st, Res 50 %%: the reader's six frames within %.1e", worst);
    check(worst < 2e-6, what);
    for (int k = 0; k < 9; k++) {
      char sets[200]; int at = 100000, fl = -1, fr = -1;
      snprintf(sets, sizeof sets, "Time=%s;Sync=BPM;Feedback=0 %%;Swing=100 %%", notes[k]);
      r = with(88200, "Delay", "VDelayStereo", sets); memset(l, 0, 4 * n); memset(rr, 0, 4 * n); l[at] = 1;
      rack_render(r, l, rr, NULL, NULL, ol, orr, n);
      for (int i = at; i < n; i++) { if (fl < 0 && fabsf(ol[i]) > 1e-3f) fl = i - at; if (fr < 0 && fabsf(orr[i]) > 1e-3f) fr = i - at; }
      taps += fl == tl[k] && fr == tr[k];
      rack_free(r);
    }
    snprintf(what, sizeof what, "Delay 1/64 to 1/2 note, Swing 100 %%: %d of 9 notes with both taps on the reader's frames", taps);
    check(taps == 9, what);
    r = with(88200, "Delay", "VDelayStereo", "Time=1/64 note;Sync=BPM;Feedback=50 %;Swing=100 %;LowCut=400 Hz;HighCut=4000 Hz");
    memset(l, 0, 4 * n); memset(rr, 0, 4 * n); l[100000] = (float)(1 / 0.98387);
    rack_render(r, l, rr, NULL, NULL, ol, orr, 120000);
    { static const double want[8] = { 0.240984, 0.174462, 0.124624, 0.240984, 0.174462, 0.124624, 0.028640, 0.041603 };
      double got[8] = { orr[101406], orr[101407], orr[101408], ol[102756], ol[102757], ol[102758], ol[105512], ol[105513] }; worst = 0;
      for (int k = 0; k < 8; k++) worst = fmax(worst, fabs(got[k] * 0.98387 - want[k]));
      snprintf(what, sizeof what, "Delay 1/64, Feedback 50 %%, cuts 400 Hz and 4 kHz: the reader's eight echo frames within %.1e", worst);
      check(worst < 2e-6, what); }
    rack_free(r); free(l); free(rr); free(ol); free(orr);
  }
  /* rack-q10, the code reader's numbers to check a build with: FXverb's low shelf alone (30 Hz, -2 dB) as the original
   * makes and works it, in 32 bits cutting down (the two signs of a step differ: the mark of cutting down); PatternDelay
   * at 120 BPM, 1/16, tap 1 on one step, a click of 1 on both sides inside; and NoiseGate's gain over a square */
  {
    static const double co[5] = { 0.999825954, -1.99679959, 0.996977627, -1.99679911, 0.996804118 };
    static const int sat[5] = { 0, 1, 100, 1000, 88199 };
    static const double up[5] = { 0.249956489, 0.249869496, 0.241472945, 0.199772775, 0.200842083 }, dn[5] = { -0.249956489, -0.249869466, -0.241403416, -0.197553784, -0.197881311 };
    rk_bqd c; rk_bqdz z; double worst = 0; int k = 0;
    rk_shelf32(&c, 0, 30, -2, 88200);
    worst = fmax(fmax(fmax(fabs(c.b0 - co[0]), fabs(c.b1 - co[1])), fmax(fabs(c.b2 - co[2]), fabs(c.a1 - co[3]))), fabs(c.a2 - co[4]));
    for (int sg = 0; sg < 2; sg++) {
      memset(&z, 0, sizeof z); k = 0;
      for (int i = 0; i < 88200; i++) { float y = rk_bqd_run(&c, &z, sg ? -0.25f : 0.25f); if (k < 5 && i == sat[k]) { worst = fmax(worst, fabs(y - (sg ? dn : up)[k])); k++; } }
    }
    snprintf(what, sizeof what, "FXverb's low shelf in 32 bits cut down: the reader's five numbers and ten frames of a step within %.1e", worst);
    check(worst < 2e-9, what);
  }
  {
    int n = 70000; float *l = calloc(n, 4), *rr = calloc(n, 4), *ol = calloc(n, 4), *orr = calloc(n, 4);
    static const struct { const char *sets; int at[4]; double want[4]; } pc[6] = {
      { "1-Res=0 %;1-Blend=50 %", { 11024, 11025, 11027, 11035 }, { 0.000047, 0.048213, 0.028924, -0.00225223 } },
      { "1-Res=80 %;1-Blend=50 %", { 11025, 11026, 11035, 11125 }, { 0.0493076, 0.0470482, 0.0138113, -0.0051126 } },
      { "1-Res=0 %;1-Cutoff=+72 st;1-Blend=25 %", { 11025, 11026, 11027, 11028 }, { 0, 0.469907, 0.518452, 0.0712321 } },
      { "1-Blend=50 %;Repeat-In=On;Repeat-Mix=0 %", { 55125, 55126, 55127, 55128 }, { 0, 0.00141305, 0.00563437, 0.0106431 } },
      { "1-Blend=50 %;Repeat-In=On;Repeat-Mix=50 %", { 55125, 55126, 55125, 55126 }, { 0, 0.000706537, 0, 0.000706537 } },
      { "1-Blend=50 %;Repeat-In=On;Repeat-Mix=100 %", { 55126, 60000, 66150, 66150 }, { 0, 0, 0, 0 } } };
    double worst = 0; int sides = 0;
    for (int m = 0; m < 6; m++) {
      char sets[400];
      snprintf(sets, sizeof sets, "StepLength=1/16 note;WetMix=100 %%;1-In=On;1-Steps=1;1-Level=0 dB;1-Pan=50 %%;1-Cutoff=0 st;2-In=Off;3-In=Off;4-In=Off;"
               "Repeat-Steps=4;Repeat-Regen=50 %%;HPF-Freq=80 Hz;LPF-Freq=8000 Hz;%s", pc[m].sets);
      rack *r = with(88200, "PatternDelay", "VPatternDelay", sets);
      memset(l, 0, 4 * n); memset(rr, 0, 4 * n); l[0] = rr[0] = (float)(1 / 0.98387);
      rack_render(r, l, rr, NULL, NULL, ol, orr, n);
      for (int k = 0; k < 4; k++) worst = fmax(worst, fmax(fabs(ol[pc[m].at[k]] * 0.98387 - pc[m].want[k]), fabs(orr[pc[m].at[k]] * 0.98387 - pc[m].want[k])));
      if (m == 0) for (int k = 0; k < 2; k++) if (fabs(ol[pc[m].at[k]] * 0.98387 - pc[m].want[k]) > 5e-6) worst = 1;
      if (m == 5) worst = fmax(worst, fabs(ol[66151]) > 1e-6 ? 0 : 1);   /* at Mix 100 % the repeat comes only through the taps */
      rack_free(r);
    }
    {   /* taps 1 and 3 read the left, 2 and 4 the right: a click of 0.5 on the left sounds on steps 1 and 3 only */
      rack *r = with(88200, "PatternDelay", "VPatternDelay", "StepLength=1/16 note;WetMix=100 %;1-In=On;1-Steps=1;2-In=On;2-Steps=2;3-In=On;3-Steps=3;4-In=On;4-Steps=4");
      memset(l, 0, 4 * n); memset(rr, 0, 4 * n); l[0] = (float)(0.5 / 0.98387);
      rack_render(r, l, rr, NULL, NULL, ol, orr, n);
      sides = fabsf(ol[11025]) > 1e-3f && fabsf(ol[33075]) > 1e-3f && fabsf(ol[22050]) < 1e-9f && fabsf(ol[44100]) < 1e-9f && fabsf(orr[22050]) < 1e-9f;
      rack_free(r);
    }
    /* rack-q10's numbers were made with whole steps; a 1/16 at 120 BPM is 11024.999 frames (rack-q12, statement 6), so
     * each value is 1023/1024 of itself plus 1/1024 of the next frame's (a repeat of four steps 1/256): the reader's
     * own two (11024 and 11025, by that rule) within 5e-6, as the tap's soft curves bend it, the rest within 1e-3 */
    snprintf(what, sizeof what, "PatternDelay: the reader's check numbers within %.1e (taps, Res, the top, Repeat-Mix 0/50/100 %%), taps 2 and 4 on the right: %s", worst, sides ? "yes" : "no");
    check(worst < 1e-3 && sides, what);
    free(l); free(rr); free(ol); free(orr);
  }
  {
    int n = 26000; float *l = calloc(n, 4), *rr = calloc(n, 4), *ol = calloc(n, 4), *orr = calloc(n, 4);
    static const int at[7] = { 1000, 1088, 12500, 13000, 15000, 20000, 25000 };
    static const double g[2][7] = { { 0.068754, 0.998235, 0.995026, 0.696851, 0.167634, 0.073188, 0.229838 }, { 0.068754, 0.998235, 1, 0.760126, 0.182856, 0.073591, 1 } };
    double worst = 0;
    for (int i = 0; i < n; i++) {
      double h = i >= 21000 ? 0.066 : i >= 20000 ? 0.2 : i >= 12000 ? 0.05 : i >= 3000 ? 0.0716 : i >= 1000 ? 0.2 : 0;
      l[i] = (float)(((i / 50) & 1 ? -h : h) / 0.98387); rr[i] = 0.5f * l[i];
    }
    for (int m = 0; m < 2; m++) {
      rack *r = with(88200, "NoiseGate", "VNoiseGateS", m ? "Attack=1 ms;Hold=10 ms;Release=100 ms;Threshold=-60 dB;Hysteresis=-20 dB;LPFreq=100 kHz;HPFreq=1 Hz"
                                                          : "Attack=1 ms;Hold=10 ms;Release=100 ms;Threshold=-60 dB;Hysteresis=-9.75 dB;LPFreq=100 kHz;HPFreq=1 Hz");
      rack_render(r, l, rr, NULL, NULL, ol, orr, n);
      for (int k = 0; k < 7; k++) worst = fmax(worst, fabs(ol[at[k]] / l[at[k]] - g[m][k]));
      rack_free(r);
    }
    /* within a frame of the reader's: at -9.75 dB ours shuts one frame after theirs (7e-4), and every gain differs by
     * about 6e-6 from theirs, as if their Attack's pole were 1e-4 slower; none of it is heard in the takes (-96 dB) */
    snprintf(what, sizeof what, "NoiseGate, Hysteresis -9.75 and -20 (held at -12): the reader's 14 gains over a square within %.1e", worst);
    check(worst < 1e-3, what);
    free(l); free(rr); free(ol); free(orr);
  }
  /* rack-q11, the code reader's numbers: RingMod's wave from its own start (the original's first draw, 0.99582) at
   * -72 st, then 0 st from frame 88200 where a host call starts, the step gliding over that call's first block; the
   * places after each frame's own step, as the reader gives them (five figures, cut down). A small input keeps Drive's
   * curve straight, so the output over 0.5 x the curve is the wave's sine. The reader's model starts the step at its
   * goal; ours climbs from 0 over the first block (the moved Pitch take: -40 -> -74 dB), which leaves every place 31.5
   * steps of -72 st behind the reader's. */
  {
    static const long at[5] = { 88199, 88200, 88263, 88264, 176400 };
    static const double place[5] = { 0.08197, 0.08206, 0.17983, 0.18280, 0.61567 };
    int n = 176401; float *l = calloc(n, 4), *rr = calloc(n, 4), *ol = calloc(n, 4), *orr = calloc(n, 4);
    double worst = 0, x = 1e-3, k = 0.5 * ring_knee(x), climb = 31.5 * 261.62555 / 64 / 88200;
    rack *r = with(88200, "RingMod", "VRingModS", "Mode=Sin;Drive=0 dB;Pitch=-72 st;Pitch_Mod0=100 %");
    rack_ctl c; rack_ctl_init(&c); c.nslots = 24; c.slot[0] = 0; rack_set(r, &c);
    for (int i = 0; i < n; i++) l[i] = rr[i] = (float)x;
    for (int done = 0, m; done < n; done += m) {
      m = n - done < 64 ? n - done : 64; if (done < 88200 && done + m > 88200) m = 88200 - done;
      if (done == 0 || done == 88200) { rack_host_call(r, 88200); if (done) { c.slot[0] = 0.5f; rack_set(r, &c); } }
      rack_render(r, l + done, rr + done, NULL, NULL, ol + done, orr + done, m);
    }
    for (int q = 0; q < 5; q++) {   /* the reader's place p, cut down to five figures: the true one is in p .. p + 1e-5 */
      double s = ol[at[q]] / k, best = 1;
      for (int h = 0; h <= 10; h++) best = fmin(best, fabs(s - sin(2 * RK_PI * (place[q] - climb + h * 1e-6))));
      worst = fmax(worst, best);
    }
    snprintf(what, sizeof what, "RingMod (rack-q11): its wave from its own start, the step's glide over a host call's first block: the reader's five places (less the climb) within %.1e", worst);
    check(worst < 2e-5, what);
    rack_free(r); free(l); free(rr); free(ol); free(orr);
  }
  /* Gain works in the inner unit too (rack-q11, statement 6): 0.1 at a gain of 7.9836 gives 0.79066 */
  {
    float l[256], rr[256], ol[256], orr[256]; char sets[64];
    for (int i = 0; i < 256; i++) l[i] = rr[i] = 0.1f;
    snprintf(sets, sizeof sets, "Amp=%.6f dB", 20 * log10(7.9836));
    rack *r = with(88200, "Gain", "VAmpGainS", sets);
    rack_render(r, l, rr, NULL, NULL, ol, orr, 256);
    snprintf(what, sizeof what, "Gain in the inner unit: 0.1 at 7.9836 gives 0.79066 (%.5f)", ol[255]);
    check(fabs(ol[255] - 0.79066) < 1e-5, what);
    rack_free(r);
  }
  /* rack-q12, the code reader's numbers. A step of PatternDelay in frames (statement 6): down(1 / BPM) x 240 x the note x
   * 88200, each product cut down to 32 bits, then times the steps. A small click through tap 1 alone (Blend on the tap
   * itself) comes out over two frames, 1 - s and s, s the delay's share past a whole frame, read here while the place
   * is small enough to keep it. */
  {
    static const double bpm[3] = { 120, 100, 140 };
    static const char *note[3] = { "1/16", "1/8", "1/8t" };
    static const double want[3][3][2] = { { { 11024.99902, 44099.99609 }, { 22049.99805, 88199.99219 }, { 14700.07227, 58800.28906 } },
                                          { { 13229.99902, 52919.99609 }, { 26459.99805, 105839.9922 }, { 17640.08594, 70560.34375 } },
                                          { { 9449.999023, 37799.99609 }, { 18899.99805, 75599.99219 }, { 12600.06152, 50400.24609 } } };
    int n = 110000; float *l = calloc(n, 4), *rr = calloc(n, 4), *ol = calloc(n, 4), *orr = calloc(n, 4); double worst = 0;
    for (int b = 0; b < 3; b++) for (int k = 0; k < 3; k++) for (int st = 0; st < 2; st++) {
      static char text[4096]; char sets[300]; rack_ctl c; rack *r = rack_new(88200); int at = -1; double d;
      snprintf(sets, sizeof sets, "StepLength=%s note;WetMix=100 %%;1-In=On;1-Steps=%d;1-Level=0 dB;1-Pan=50 %%;1-Blend=0 %%;2-In=Off;3-In=Off;4-In=Off;Repeat-In=Off", note[k], st ? 4 : 1);
      rack_load(r, text, preset(text, sizeof text, "PatternDelay", "VPatternDelay", sets)); rack_tempo(r, bpm[b]); rack_song(r, 1.0); rack_ctl_init(&c); rack_set(r, &c);
      memset(l, 0, 4 * n); memset(rr, 0, 4 * n); l[0] = rr[0] = 1e-3f;
      rack_render(r, l, rr, NULL, NULL, ol, orr, n);
      for (int i = 1; i < n - 1 && at < 0; i++) if (ol[i] != 0) at = i;
      d = at < 0 ? 0 : at + ol[at + 1] / (ol[at] + ol[at + 1]);   /* the first frame with sound is 1 - s, the next s */
      worst = fmax(worst, fabs(d - want[b][k][st]));
      rack_free(r);
    }
    snprintf(what, sizeof what, "PatternDelay (rack-q12): the reader's 18 step lengths (120, 100, 140 BPM; 1/16, 1/8, 1/8t; one step and four) within %.1e frames", worst);
    check(worst < 2e-5, what);
    free(l); free(rr); free(ol); free(orr);
  }
  /* Delay's low cut (statement 8), the whole way from 1 Hz to 100 kHz: the first echo of a click is the click times e
   * (and the high cut's own step at 100 kHz), e = exp(-2 pi f / 88200) in 32 bits, f the cubic power of two */
  {
    static const char *hz[5] = { "100 Hz", "1000 Hz", "5623.413 Hz", "22387.21 Hz", "100000 Hz" };
    static const double e[5] = { 0.992902, 0.931238, 0.669940, 0.202972, 0.00080606 };
    int n = 12000; float *l = calloc(n, 4), *rr = calloc(n, 4), *ol = calloc(n, 4), *orr = calloc(n, 4); double worst = 0, k1 = 1 - exp(-2 * RK_PI * 100000 / 88200.0);
    for (int q = 0; q < 5; q++) {
      char sets[200]; int at = -1;
      snprintf(sets, sizeof sets, "Time=1/64 note;Sync=BPM;Feedback=0 %%;Swing=0 %%;SumInput=off;HighCut=100000 Hz;Width=100 %%;LowCut=%s", hz[q]);
      rack *r = with(88200, "Delay", "VDelayStereo", sets);
      memset(l, 0, 4 * n); memset(rr, 0, 4 * n); l[6000] = 0.5f;
      rack_render(r, l, rr, NULL, NULL, ol, orr, n);
      for (int i = 6001; i < n && at < 0; i++) if (fabsf(ol[i]) > 1e-9f) at = i;   /* past the tiny offset that keeps numbers from going denormal */
      worst = fmax(worst, at < 0 ? 1 : fabs(ol[at] / (0.5 * k1) - e[q]));
      rack_free(r);
    }
    snprintf(what, sizeof what, "Delay's low cut (rack-q12): the reader's five e from 100 Hz to 100 kHz within %.1e", worst);
    check(worst < 1e-6, what);   /* the reader gave six decimals */
    free(l); free(rr); free(ol); free(orr);
  }
  /* RingMod's step from a macro (statement 4): Pitch in octaves, down(down(12 p) - 6), p its place after the slots. From
   * -72 st with 100 % of macro 1, the wave after its climb and 30000 frames is where the reader's step takes it (one
   * last digit of the step moves it by 2e-4 of a turn at 87 %), the glide running on with no end (rack-q13) */
  {
    static const float mac[9] = { 0, 0.12f, 0.25f, 0.37f, 0.5f, 0.62f, 0.75f, 0.87f, 1 };
    static const double step[9] = { 0.000046348061, 0.000125742052, 0.000370784488, 0.00100593676, 0.0029662759, 0.00804749411, 0.0237302072, 0.0643799305, 0.189841658 };
    int n = 30000; float *l = calloc(n, 4), *rr = calloc(n, 4), *ol = calloc(n, 4), *orr = calloc(n, 4); double worst = 0, x = 1e-3, k = 0.5 * ring_knee(x);
    for (int m = 0; m < 9; m++) {
      rack *r = with(88200, "RingMod", "VRingModS", "Mode=Sin;Drive=0 dB;Pitch=-72 st;Pitch_Mod0=100 %");
      rack_ctl c; rack_ctl_init(&c); c.nslots = 24; c.slot[0] = mac[m]; rack_set(r, &c);
      float ph = 0.99581873f, st = 0, d = 0, g = (float)step[m];   /* the climb and the count, as statement 1 and rack-q11 */
      rk_place pl; long next = 0;                                    /* the blocks: 64 frames, cut at the song's ticks */
      memset(&pl, 0, sizeof pl); pl.rate = 88200; pl.bpm = 120; pl.beat = 1.0;
      for (int i = 0; i < n; i++) { l[i] = rr[i] = (float)x; }
      rack_render(r, l, rr, NULL, NULL, ol, orr, n);
      for (int i = 0; i < n; i++) {
        float use;
        if (i == next) { int bl; next = rk_block_end(&pl, i, i, 64); bl = (int)(next - i); d = rk_down32((double)rk_down32((double)g - st) * (double)rk_down32(1.0 / bl)); }
        use = st = rk_down32((double)st + d);   /* the glide has no end (rack-q13) */
        ph = rk_down32((double)ph + use); if (ph >= 1.0f) ph = rk_down32((double)ph - 1.0);
        if (i == n - 1 || i == n / 2) worst = fmax(worst, fabs(ol[i] / k - sin(2 * RK_PI * ph)));
      }
      rack_free(r);
    }
    snprintf(what, sizeof what, "RingMod (rack-q12): Pitch from macro 1 in octaves, the reader's nine steps (0 to 100 %%) within %.1e of the wave", worst);
    check(worst < 1e-5, what);
    free(l); free(rr); free(ol); free(orr);
  }
  /* RingMod's Tri (statements 2 and 3): 0 st, made at frame 0, blocks of 64; the reader's wave w (five figures) after
   * frames 0, 1, 63, 64, 200 and 1000. A small input keeps Drive's curve straight: the output over the curve is w. */
  {
    static const int at[6] = { 0, 1, 63, 64, 200, 1000 };
    static const double w[6] = { 0.51156, 0.51719, 0.68780, 0.69307, 1.35520, 0.26777 };
    int n = 1001; float l[1001], rr[1001], ol[1001], orr[1001]; double worst = 0, x = 1e-3, k = ring_knee(x);
    rack *r = with(88200, "RingMod", "VRingModS", "Mode=Tri;Drive=0 dB;Pitch=0 st");
    for (int i = 0; i < n; i++) l[i] = rr[i] = (float)x;
    rack_render(r, l, rr, NULL, NULL, ol, orr, n);
    for (int q = 0; q < 6; q++) { double v = ol[at[q]] / k; worst = fmax(worst, v < w[q] - 1e-5 ? w[q] - v : v > w[q] + 2e-5 ? v - w[q] : 0); }
    snprintf(what, sizeof what, "RingMod's Tri (rack-q12): a slope added up frame by frame less its slow mean, started five frames ahead: the reader's six frames within %.1e", worst);
    check(worst < 1e-6, what);
    rack_free(r);
  }
  /* PatternDelay reads its lines as the original does (rack-q11, statements 7 and 10): 2^20 frames long, the place cut
   * towards zero, so for one delay's length after a line comes round a click comes back as -f and 1 + f instead of
   * 1 - f and f (f the delay's share past a whole frame). A tap of one 1/8t step at 120 BPM (14700.07 frames), a small
   * click (the soft clips straight) well before the wrap and one just before it */
  {
    int n = (1 << 20) + 20000; long k1 = 200000, k0 = (1L << 20) - 100; float *l = calloc(n, 4), *rr = calloc(n, 4), *ol = calloc(n, 4), *orr = calloc(n, 4);
    double a[3], b[3], f, ea, eb;
    rack *r = with(88200, "PatternDelay", "VPatternDelay", "StepLength=1/8t note;WetMix=100 %;1-In=On;1-Steps=1;1-Level=0 dB;1-Pan=50 %;1-Blend=0 %;"
                   "2-In=Off;3-In=Off;4-In=Off;Repeat-In=Off");
    l[k1] = rr[k1] = l[k0] = rr[k0] = 1e-4f;
    rack_render(r, l, rr, NULL, NULL, ol, orr, n);
    for (int q = 0; q < 3; q++) { a[q] = ol[k1 + 14699 + q]; b[q] = ol[k0 + 14699 + q]; }
    f = a[2] / (a[1] + a[2]);                              /* the share, from the ordinary pair */
    ea = fabs(a[0]) / fabs(a[1]);
    /* the delay is 14700.072266 frames (rack-q12): just after the wrap the place is small and keeps the whole share,
     * at 214700 a 32-bit place keeps sixty-fourths of a frame: 0.0723 is read as 5/64 */
    eb = fmax(fabs(b[0] / b[1] + 0.072265625 / 1.072265625), fabs(b[2] / b[1]));
    snprintf(what, sizeof what, "PatternDelay's tap after its line comes round: -f and 1 + f, f 0.072266 (off by %.1e), before it at 214700 1 - f and f (f %.6f, 5/64; frame before %.1e)", eb, f, ea);
    check(fabs(f - 5.0 / 64) < 1e-6 && eb < 1e-4 && ea < 1e-6, what);
    rack_free(r); free(l); free(rr); free(ol); free(orr);
  }
  /* RingMod's Drive curve, as measured: the knee in the inner unit (14 dB on a steady 0.2 gives 0.8187 x 0.5, tanh would
   * give 0.7625), and 1 / 0.98387 from u 2 / 0.98387 up; the wave at 0.5 carries it */
  {
    double rate = 88200; int n = (int)(0.2 * rate);
    float *l = calloc(n, 4), *rr = calloc(n, 4), *ol = calloc(n, 4), *orr = calloc(n, 4);
    for (int pass = 0; pass < 2; pass++) {
      double in = pass ? 1.0 : 0.2, want = 0.5 * ring_knee(pow(10, 14 / 20.0) * in), top = 0;
      rack *r = with(rate, "RingMod", "VRingModS", "Drive=14 dB");
      for (int i = 0; i < n; i++) l[i] = rr[i] = (float)in;
      rack_render(r, l, rr, NULL, NULL, ol, orr, n);
      for (int i = n / 2; i < n; i++) if (fabsf(ol[i]) > top) top = fabsf(ol[i]);
      snprintf(what, sizeof what, "RingMod Drive 14 dB: a steady %.1f swings to %.4f (want %.4f)", in, top, want);
      check(fabs(top - want) < 1e-3, what);
      rack_free(r);
    }
    free(l); free(rr); free(ol); free(orr);
  }
  /* Filter Mod, the code reader's check numbers (rack-q5): 0.1 in frame 0 and then nothing, Pitch +48 st, EnvDepth 0,
   * drives at 0 dB, at 88.2 kHz, x 10000 (Low at Res 0, Band at Res 0.5, where the original's quick root is exact) */
  {
    static const int fr[10] = { 0, 1, 2, 3, 5, 10, 20, 50, 100, 200 };
    static const double want[2][10] = { { 0, 71.468, 100.091, 106.395, 92.144, 42.352, 6.536, -0.658, -0.666, -0.620 },
                                        { 287.743, 215.642, 137.621, 61.149, -64.387, -125.993, 51.564, -2.295, -0.016, 0.002 } };
    int n = 256; float *l = calloc(n, 4), *rr = calloc(n, 4), *ol = calloc(n, 4), *orr = calloc(n, 4);
    for (int m = 0; m < 2; m++) {
      double worst = 0;
      rack *r = with(88200, "Filter Mod", "VFilterAutoS", m ? "Mode=Band;Pitch=48 st;Res=0.5;EnvDepth=0 %" : "Mode=Low;Pitch=48 st;Res=0;EnvDepth=0 %");
      memset(l, 0, n * 4); memset(rr, 0, n * 4); l[0] = rr[0] = 0.1f;
      rack_render(r, l, rr, NULL, NULL, ol, orr, n);
      for (int k = 0; k < 10; k++) { double d = fabs(1e4 * ol[fr[k]] - want[m][k]); if (d > worst) worst = d; }
      snprintf(what, sizeof what, "Filter Mod %s, the reader's check numbers: within %.4f of 10 frames (x 1e4)", m ? "Band, Res 0.5" : "Low, Res 0", worst);
      check(worst < 0.005, what);
      rack_free(r);
    }
    free(l); free(rr); free(ol); free(orr);
  }
  /* PhaseArray, the reader's check numbers (rack-q5): from a standing start, 0.2 on the left and 0.1 on the right in
   * every frame, Pitch 0, x 10000; they are worked with a true root, ours with the original's quick one, so within
   * 0.3 % (the quick root's most) */
  {
    static const int fr[7] = { 0, 1, 10, 50, 100, 200, 400 };
    static const char *sets[3] = { "Mode=A;Stack=2.5;Width=50 %;Spread=0 %;Depth=0 %;Pitch=0 st", "Mode=B;Stack=4;Width=100 %;Spread=70 %;Depth=50 %;Pitch=0 st",
                                   "Mode=C;Stack=3.5;Width=50 %;Spread=90 %;Depth=0 %;Pitch=0 st" };
    static const double want[3][14] = {
      { 1.39, 1.57, 5.53, 6.24, 153.87, 173.52, 2116.37, 2386.55, 3513.35, 3961.87, -2387.99, -2692.83, 4107.85, 4632.26 },
      { 88.18, 71.72, 176.69, 144.82, 963.72, 846.38, 2622.27, 3440.87, -594.48, 2376.54, -3372.17, -4697.49, -1534.46, 2795.41 },
      { 1.60, 1.99, 6.34, 7.87, 176.21, 218.12, 2355.38, 2710.99, 3777.81, 2979.89, 606.42, -1040.85, -1744.22, -1192.93 } };
    int n = 401; float *l = calloc(n, 4), *rr = calloc(n, 4), *ol = calloc(n, 4), *orr = calloc(n, 4);
    for (int i = 0; i < n; i++) { l[i] = 0.2f; rr[i] = 0.1f; }
    for (int m = 0; m < 3; m++) {
      double worst = 0;
      rack *r = with(88200, "PhaseArray", "VPhaseArray", sets[m]);
      rack_render(r, l, rr, NULL, NULL, ol, orr, n);
      for (int k = 0; k < 7; k++) for (int c = 0; c < 2; c++) {
        double got = 1e4 * (c ? orr : ol)[fr[k]], w = want[m][2 * k + c], d = fabs(got - w) / (fabs(w) + 2);
        if (d > worst) worst = d;
      }
      snprintf(what, sizeof what, "PhaseArray Mode %c, the reader's check numbers: within %.5f of 14 values", 'A' + m, worst);
      check(worst < 0.003, what);
      rack_free(r);
    }
    free(l); free(rr); free(ol); free(orr);
  }
  /* Comp Chan and Comp Bus, the reader's check numbers (rack-q4): a sine at 261.6256 Hz on both sides, phase 0 at frame
   * 0, x 10000; Comp Chan's sine of 0.2 after 0.5 s of silence (Input 17 dB, Output 0, Attack 0.06 ms, Release 400 ms),
   * Comp Bus's of 0.4 from a standing start (Attack 0.3 ms, Makeup 0) */
  {
    static const int fr[10] = { 1, 10, 50, 100, 200, 400, 1000, 4410, 22050, 44100 };
    static const struct { const char *name, *cls, *sets; double amp; int pre; double want[10]; } t[6] = {
      { "Comp Chan", "VCompressorUrei1176S", "Input=17 dB;Output=0 dB;Attack=0.06 ms;Release=400 ms;Q=0.5;Ratio=4", 0.2, 44100,
        { 234.18, 2293.24, 4931.15, 4428.47, -3166.08, 4072.72, -906.87, 2400.42, 2416.91, -4191.66 } },
      { "Comp Chan", "VCompressorUrei1176S", "Input=17 dB;Output=0 dB;Attack=0.06 ms;Release=400 ms;Q=0.15;Ratio=8", 0.2, 44100,
        { 985.41, 8148.28, 4728.63, 4311.21, -3146.66, 3893.24, -908.26, 2394.86, 2415.57, -4173.65 } },
      { "Comp Chan", "VCompressorUrei1176S", "Input=17 dB;Output=0 dB;Attack=0.06 ms;Release=400 ms;Q=0.5;Ratio=Nuke", 0.2, 44100,
        { 985.41, 6045.02, 3792.77, 3454.66, -2518.99, 3144.37, -736.28, 1923.09, 1936.91, -3349.39 } },
      { "Comp Bus", "VCompressorSSLMixbusS", "Ratio=4;Threshold=-6 dB;Release=0.3 s;Attack=0.3 ms;Makeup=0 dB;AnalogLimit=on", 0.4, 0,
        { 74.55, 741.18, 1915.79, 1396.01, -793.75, 1244.95, -275.66, 643.50, 726.74, -1205.48 } },
      { "Comp Bus", "VCompressorSSLMixbusS", "Ratio=2;Threshold=-15 dB;Release=0.3 s;Attack=0.3 ms;Makeup=0 dB;AnalogLimit=off", 0.4, 0,
        { 74.55, 709.59, 1598.96, 1074.92, -542.84, 756.95, -158.82, 369.34, 415.50, -689.71 } },
      { "Comp Bus", "VCompressorSSLMixbusS", "Ratio=10;Threshold=-6 dB;Release=Auto;Attack=0.3 ms;Makeup=0 dB;AnalogLimit=on", 0.4, 0,
        { 74.55, 741.20, 1659.29, 1352.36, -800.74, 1320.06, -295.46, 694.25, 775.98, -1280.46 } } };
    for (int m = 0; m < 6; m++) {
      int n = t[m].pre + 44101; double worst = 0;
      float *l = calloc(n, 4), *rr = calloc(n, 4), *ol = calloc(n, 4), *orr = calloc(n, 4);
      rack *r = with(88200, t[m].name, t[m].cls, t[m].sets);
      for (int k = 0; k + t[m].pre < n; k++) l[t[m].pre + k] = rr[t[m].pre + k] = (float)(t[m].amp * sin(2 * 3.14159265358979 * 261.6256 * k / 88200.0));
      rack_render(r, l, rr, NULL, NULL, ol, orr, n);
      for (int k = 0; k < 10; k++) {
        double d = fabs(1e4 * ol[t[m].pre + fr[k]] - t[m].want[k]);
        if (m >= 3 && k >= 1 && k <= 5) continue;   /* Comp Bus's attack, frames 10 to 400: these were the reader's model solved
                                                       to the end, the original stops after 12 steps (rack-q14, checked below) */
        if (d > worst) worst = d;
      }
      snprintf(what, sizeof what, "%s %s, the reader's check numbers: within %.3f of 10 frames (x 1e4)", t[m].name, t[m].sets, worst);
      check(worst < 0.05, what);
      rack_free(r); free(l); free(rr); free(ol); free(orr);
    }
  }
  /* Comp Bus's attack as the original finds it, at most 12 steps (rack-q14, statement 3): the reader's check numbers,
   * Threshold -3, Attack 1 ms, Ratio 10, Makeup 14, AnalogLimit on, A sin(2 pi n / 800) from rest; left frames */
  {
    static const int fr[7] = { 50, 100, 200, 600, 1000, 8200, 80200 };
    static const struct { double A; int both; const char *rel; double want[7]; } t[4] = {
      { 0.4, 1, "Auto", { 0.76718, 1.19692, 1.05306, -0.94837, 0.96757, 0.95914, 0.94427 } },
      { 3, 1, "Auto", { 2.76427, 2.03547, 1.41152, -1.24145, 1.27437, 1.25737, 1.22995 } },
      { 3, 1, "0.3 s", { 2.88256, 2.12671, 1.42296, -1.22173, 1.24970, 1.23928, 1.23467 } },
      { 3, 0, "Auto", { 1.94962, 1.53807, 1.29007, -1.23777, 1.27710, 1.26058, 1.23475 } } };
    int n = 80201; float *l = calloc(n, 4), *rr = calloc(n, 4), *ol = calloc(n, 4), *orr = calloc(n, 4);
    for (int m = 0; m < 4; m++) {
      char sets[160]; double worst = 0; rack *r;
      snprintf(sets, sizeof sets, "Threshold=-3 dB;Attack=1 ms;Ratio=10;Release=%s;Makeup=14 dB;AnalogLimit=on", t[m].rel);
      r = with(88200, "Comp Bus", "VCompressorSSLMixbusS", sets);
      for (int k = 0; k < n; k++) { l[k] = (float)(t[m].A * sin(2 * 3.14159265358979 * k / 800.0)); rr[k] = t[m].both ? l[k] : 0; }
      rack_render(r, l, rr, NULL, NULL, ol, orr, n);
      for (int k = 0; k < 7; k++) if (fabs(ol[fr[k]] - t[m].want[k]) > worst) worst = fabs(ol[fr[k]] - t[m].want[k]);
      snprintf(what, sizeof what, "Comp Bus at %.1f, %s, Release %s: the reader's check numbers (rack-q14) within %.1e", t[m].A,
               t[m].both ? "both sides" : "left only", t[m].rel, worst);
      check(worst < 3e-5, what);
      rack_free(r);
    }
    free(l); free(rr); free(ol); free(orr);
  }
  /* EQ-Filter's high-pass, a first-order cut and a small state-variable filter (rack-q14, statement 4): a 1 in frame 0,
   * the reader's frames 1, 2, 10 and 100 */
  {
    static const double hz[3] = { 20, 150, 500 };
    static const double want[3][4] = { { -0.0028505, -0.0028465, -0.0028141, -0.0024622 }, { -0.0214305, -0.0212003, -0.0194029, -0.0045774 },
                                       { -0.0718807, -0.0692734, -0.0501390, 0.0052175 } };
    int n = 101; float *l = calloc(n, 4), *rr = calloc(n, 4), *ol = calloc(n, 4), *orr = calloc(n, 4);
    for (int m = 0; m < 3; m++) {
      char sets[80]; double worst = fabs(ol[0] - 1); rack *r;
      snprintf(sets, sizeof sets, "HPIn=on;HPFreq=%g Hz", hz[m]);
      r = with(88200, "EQ-Filter", "VFiltersSSLChanS", sets);
      l[0] = rr[0] = 1; rack_render(r, l, rr, NULL, NULL, ol, orr, n);
      worst = fabs(ol[0] - 1);
      { static const int fr[4] = { 1, 2, 10, 100 }; for (int k = 0; k < 4; k++) if (fabs(ol[fr[k]] - want[m][k]) > worst) worst = fabs(ol[fr[k]] - want[m][k]); }
      if (fabs(orr[100] - ol[100]) > worst) worst = fabs(orr[100] - ol[100]);
      snprintf(what, sizeof what, "EQ-Filter high-pass %g Hz: the reader's frames (rack-q14) within %.1e", hz[m], worst);
      check(worst < 1e-7, what);
      rack_free(r);
    }
    free(l); free(rr); free(ol); free(orr);
  }
  /* Amber Chorus, the code reader's check numbers (rack-q1): 1.0 on both sides from the first frame, the song at 0,
   * Speed 50 %, Spread 100 %, Bright on (1984 off), wet only; frames 400 and 2000 at 88.2 kHz, left and right */
  {
    static const int yrs[4] = { 1975, 1981, 1984, 1986 };
    static const double want[4][4] = { { 1.30703, 1.23672, 0.75637, 0.71559 }, { 0.76157, 0.78704, 0.68697, 0.70171 },
                                       { 0, 0.53329, 0.34070, 0.30857 }, { 1.22816, 0.99738, 1.86616, 2.14720 } };
    int n = 2000; float *l = calloc(n, 4), *rr = calloc(n, 4), *ol = calloc(n, 4), *orr = calloc(n, 4);
    for (int k = 0; k < 4; k++) {
      char sets[128]; double got[4], worst = 0;
      snprintf(sets, sizeof sets, "Mode=%d;Speed=50 %%;Spread=100 %%;Bright=%s", yrs[k], yrs[k] == 1984 ? "Off" : "On");
      rack *r = with(88200, "Amber Chorus", "VChorusAmber", sets); rack_song(r, 0);
      for (int i = 0; i < n; i++) l[i] = rr[i] = 1;
      rack_render(r, l, rr, NULL, NULL, ol, orr, n);
      got[0] = ol[399]; got[1] = orr[399]; got[2] = ol[1999]; got[3] = orr[1999];
      for (int q = 0; q < 4; q++) if (fabs(got[q] - want[k][q]) > worst) worst = fabs(got[q] - want[k][q]);
      snprintf(what, sizeof what, "Amber Chorus %d: the reader's check numbers at frames 400 and 2000 (%.5f %.5f %.5f %.5f, off by %.1e)",
               yrs[k], got[0], got[1], got[2], got[3], worst);
      check(worst < 1e-4, what);
      rack_free(r);
    }
    free(l); free(rr); free(ol); free(orr);
  }
  /* Drive, the code reader's check numbers (rack-q1): 0.5 sin(2 pi n / 100) from rest, Drive 12 dB, LPFreq 1 kHz,
   * HPFreq 100 Hz, Tone 5 kHz, Dirty 0 dB, Clean 0.5, without the inside unit (fed over it, the output taken times it) */
  {
    static const char *const ways[4] = { "OpAmp", "HalfRect", "Ota", "Diode" };
    static const double want[4][3] = { { -1.05453, -0.82367, -0.80776 }, { -0.18274, -0.01183, -0.13704 },
                                       { -0.98175, -0.69857, -0.66960 }, { -0.77427, -0.56450, -0.55941 } };
    static const int at[3] = { 75, 300, 3000 };
    int n = 3001; float *l = calloc(n, 4), *rr = calloc(n, 4), *ol = calloc(n, 4), *orr = calloc(n, 4);
    for (int i = 0; i < n; i++) l[i] = rr[i] = (float)(0.5 * sin(2 * 3.14159265358979 * i / 100) / 0.98387);
    for (int k = 0; k < 4; k++) {
      char sets[160]; double got[3], worst = 0;
      snprintf(sets, sizeof sets, "Mode=%s;Drive=12 dB;LPFreq=1000 Hz;HPFreq=100 Hz;Tone=5000 Hz;Dirty=0 dB;Clean=-6.0205999 dB", ways[k]);
      rack *r = with(88200, "Drive", "VAudioShaperS", sets);
      rack_render(r, l, rr, NULL, NULL, ol, orr, n);
      for (int q = 0; q < 3; q++) { got[q] = ol[at[q]] * 0.98387; if (fabs(got[q] - want[k][q]) > worst) worst = fabs(got[q] - want[k][q]); }
      snprintf(what, sizeof what, "Drive %s: the reader's check numbers at frames 75, 300 and 3000 (%.5f %.5f %.5f, off by %.1e)",
               ways[k], got[0], got[1], got[2], worst);
      check(worst < 2e-5, what);
      rack_free(r);
    }
    free(l); free(rr); free(ol); free(orr);
  }
  /* Enhancer, the code reader's check numbers (rack-q1): 0.5 sin(2 pi n / 100) from rest, Frequency 1 kHz, Amount 8 dB */
  {
    static const char *const modes[4] = { "I", "II", "III", "IV" };
    static const double want[4][3] = { { -0.14484, -0.16160, -0.16159 }, { -0.53784, 0.16803, 0.16317 },
                                       { -0.90395, 0.19323, 0.16949 }, { -1.07076, 0.21853, 0.17581 } };
    static const int at[3] = { 75, 300, 3000 };
    int n = 3001; float *l = calloc(n, 4), *rr = calloc(n, 4), *ol = calloc(n, 4), *orr = calloc(n, 4);
    for (int i = 0; i < n; i++) l[i] = rr[i] = (float)(0.5 * sin(2 * 3.14159265358979 * i / 100));
    for (int k = 0; k < 4; k++) {
      char sets[96]; double worst = 0;
      snprintf(sets, sizeof sets, "Mode=%s;Frequency=1000 Hz;Amount=8 dB", modes[k]);
      rack *r = with(88200, "Enhancer", "VEnhancer", sets);
      rack_render(r, l, rr, NULL, NULL, ol, orr, n);
      for (int q = 0; q < 3; q++) if (fabs(ol[at[q]] - want[k][q]) > worst) worst = fabs(ol[at[q]] - want[k][q]);
      snprintf(what, sizeof what, "Enhancer Mode %s: the reader's check numbers at frames 75, 300 and 3000 (%.5f %.5f %.5f, off by %.1e)",
               modes[k], ol[75], ol[300], ol[3000], worst);
      check(worst < 2e-5, what);
      rack_free(r);
    }
    free(l); free(rr); free(ol); free(orr);
  }
  /* Chorus at Depth 0 (the code reader, rack-q1 statement 16): a click on the left is heard at once at half on the left,
   * and comes back 1323 frames later (15 ms at 88.2 kHz) at 0.5 on both sides */
  {
    int n = 2000; float *l = calloc(n, 4), *rr = calloc(n, 4), *ol = calloc(n, 4), *orr = calloc(n, 4);
    rack *r = with(88200, "Chorus", "VChorusS", "Depth=0 %;Spread=100 %");
    l[0] = 1; rack_render(r, l, rr, NULL, NULL, ol, orr, n);
    snprintf(what, sizeof what, "Chorus Depth 0: a left click at once %.4f / %.4f, 1323 frames on %.4f / %.4f (0.5 / 0, 0.5 / 0.5)",
             ol[0], orr[0], ol[1323], orr[1323]);
    check(fabs(ol[0] - 0.5) < 1e-6 && fabs(orr[0]) < 1e-6 && fabs(ol[1323] - 0.5) < 1e-4 && fabs(orr[1323] - 0.5) < 1e-4, what);
    rack_free(r); free(l); free(rr); free(ol); free(orr);
  }
  /* the noise gate (rack-q10): it compares with 10^(Threshold / 60), so -60 dB opens where the key passes -20 dB inside */
  {
    double rate = 88200; int n = (int)(0.5 * rate);
    float *l = calloc(n, 4), *rr = calloc(n, 4), *ol = calloc(n, 4), *orr = calloc(n, 4);
    for (int pass = 0; pass < 2; pass++) {
      double peak = pass ? pow(10, -19.3 / 20) : pow(10, -20.3 / 20), out = 0;
      rack *r = with(rate, "NoiseGate", "VNoiseGateS", "Threshold=-60 dB");
      for (int i = 0; i < n; i++) l[i] = rr[i] = (float)(peak * sin(2 * 3.14159265358979 * 262 * i / rate));
      rack_render(r, l, rr, NULL, NULL, ol, orr, n);
      for (int i = n / 2; i < n; i++) if (fabsf(ol[i]) > out) out = fabsf(ol[i]);
      snprintf(what, sizeof what, "NoiseGate -60 dB: a sine peaking at %s dB stays %s", pass ? "-19.3" : "-20.3", pass ? "open" : "shut");
      check(pass ? fabs(out / peak - 1) < 0.01 : out < 1e-6, what);
      rack_free(r);
    }
    free(l); free(rr); free(ol); free(orr);
  }
  /* TinCanVerb, as measured (each side alone, Freeverb's lengths): at its own settings and 88.2 kHz a click on the left
   * first comes out 565 frames later at an eighth times 0.5^4 (the four all-passes), and never on the right */
  {
    double rate = 88200; int n = 2000, first = -1; double right = 0, at = 0;
    float *l = calloc(n, 4), *rr = calloc(n, 4), *ol = calloc(n, 4), *orr = calloc(n, 4);
    rack *r = with(rate, "TinCanVerb", "VReverbS", "WetMix=100 %");
    l[0] = 1;
    rack_render(r, l, rr, NULL, NULL, ol, orr, n);
    for (int i = 0; i < n; i++) {
      if (first < 0 && fabsf(ol[i]) > 1e-6f) { first = i; at = ol[i]; }
      if (fabsf(orr[i]) > right) right = fabsf(orr[i]);
    }
    snprintf(what, sizeof what, "TinCanVerb: a left click first answers at frame 565 (%d) at 1/128 (%.5f), the right silent (%.1e)", first, at, right);
    check(first == 565 && fabs(at - 0.125 * 0.0625) < 1e-5 && right < 1e-9, what);
    rack_free(r); free(l); free(rr); free(ol); free(orr);
  }
  /* the two ways of a level (rack-q8, the code reader's numbers to check a build with; theirs work 2^x out with a cubic,
   * 0.014 dB at most) */
  {
    const rk_ctl amp = { "Amp", RK_DB, RT_AMP, RK_OFF_DB, 36, 0, NULL }, drv = { "Drive", RK_DB, RT_CUBE, 0, 50, 15, NULL },
                 fsa = { "Amp", RK_DB, RT_CUBE, RK_OFF_DB, 18.0618f, 0, NULL };
    const double ap[7] = { 0.01, 0.1, 0.25, 0.5, 0.75, 0.9, 1 }, adb[7] = { -57.01, -33.55, -18.97, 0.00, 18.05, 28.83, 36.00 };
    const double bp[4] = { 0.12, 0.25, 0.5, 0.75 }, ddb[4] = { 13.79, 23.38, 35.51, 43.75 }, fp[4] = { 0.25, 0.375, 0.5, 0.75 }, fdb[4] = { -18.06, -7.50, 0.00, 10.57 };
    double worst = 0;
    for (int i = 0; i < 7; i++) worst = fmax(worst, fabs(rk_nat_of(&amp, ap[i]) - adb[i]));
    for (int i = 0; i < 4; i++) worst = fmax(worst, fmax(fabs(rk_nat_of(&drv, bp[i]) - ddb[i]), fabs(rk_nat_of(&fsa, fp[i]) - fdb[i])));
    snprintf(what, sizeof what, "levels: Gain's Amp at 7 places, Drive's and FreqShift's cubes at 4, each within 0.02 dB (%.3f); 0 dB at the middle (%.5f)",
             worst, rk_pos_of(&amp, 0));
    check(worst < 0.02 && fabs(rk_pos_of(&amp, 0) - 0.5) < 1e-5 && rk_nat_of(&amp, 0) <= RK_OFF_DB, what);
  }
  /* a slot adds its amount times its value to the place, not to the dB: -12 dB + 50 % of 0.4 = +2.79, 0 dB - 30 % of
   * 0.5 = -11.11 */
  {
    rack *a = with(rate, "Gain", "VAmpGainS", "Amp=-12 dB;Amp_Mod0=50 %"), *b = with(rate, "Gain", "VAmpGainS", "Amp=0 dB;Amp_Mod0=-30 %");
    rack_ctl c; rack_ctl_init(&c); c.nslots = 24; c.slot[0] = 0.4f; rack_set(a, &c); c.slot[0] = 0.5f; rack_set(b, &c);
    double ga = through(a, rate, 1000), gb = through(b, rate, 1000);
    snprintf(what, sizeof what, "Gain: a slot moves the place: -12 dB and 50 %% of 0.4 play at +2.79 (%.3f), 0 dB and -30 %% of 0.5 at -11.11 (%.3f)", ga, gb);
    check(fabs(ga - 2.79) < 0.02 && fabs(gb + 11.11) < 0.02, what);
    rack_free(a); rack_free(b);
  }
  /* Gain bends when loud: u / 8 held to -1..1, then 8 (y - y^3), u in the inner unit (x 0.98387 in, divided out after) */
  {
    int n = 4096; float *l = malloc(n * 4), *rr = malloc(n * 4), *ol = malloc(n * 4), *orr = malloc(n * 4);
    rack *a = with(rate, "Gain", "VAmpGainS", "Amp=20 dB"), *b = with(rate, "Gain", "VAmpGainS", "Amp=36 dB");
    for (int i = 0; i < n; i++) { l[i] = 0.5f; rr[i] = 0.05f; }
    rack_render(a, l, rr, NULL, NULL, ol, orr, n); double x = ol[n - 1];
    rack_render(b, l, rr, NULL, NULL, ol, orr, n); double y = orr[n - 1];
    snprintf(what, sizeof what, "Gain: 0.5 at gain 10 comes out 3.10937 (%.5f), 0.05 at gain 63.1 2.67989 (%.5f)", x, y);
    check(fabs(x - 3.10937) < 1e-4 && fabs(y - 2.67989) < 2e-4, what);
    rack_free(a); rack_free(b); free(l); free(rr); free(ol); free(orr);
  }
}

int main(void) {
  every_kind(88200);
  every_kind(44100);
  every_kind(96000);
  laws();
  printf("racktest: %d checks, %d failed\n", passes + fails, fails);
  return fails != 0;
}
