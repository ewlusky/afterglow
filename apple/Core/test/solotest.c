/* solotest - SOLO (the engine for ".Strobe2" presets) and RACK (the effects of ".Strobe2" and ".Cypher2" presets) on
 * the bench, with a preset made up here: no preset of anyone's is in this file or read by it.
 *   solotest            every check below; prints a line a check and ends 1 if one fails
 * What it holds them to is what an app needs of them, not how they sound (that is judged against the original on the
 * owner's PC: noisier-handoff engines/README.md): a preset is read whole, the sound is a number everywhere, it is the same
 * however the host cuts its blocks and on every run, a note ends in silence, a damaged file is refused or read safely.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "solo/solo.h"
#include "rack/rack.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
double so_lfo_k(double pw); double so_lfo_v(double c, double swing, double k);
static void check(int ok, const char *what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) fails++; }

/* a made-up voice: a saw and a sub sine through the filter with some resonance and drive, two voices, a macro on the
 * cutoff, the LFO on the pitch, a stack of three, glide; two effects behind it: Gain at -6 dB, then a delay */
static const char PRESET[] =
  "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
  "<SynthPreset version=\"2.0.0.0\" name=\"bench\">\n<VObjectArray>\n"
  "<SynthParamTuple name=\"VoiceCount\" val=\"2\" />\n"
  "<SynthParamTuple name=\"Saw\" val=\"100 %\" />\n"
  "<SynthParamTuple name=\"SubSin\" val=\"50 %\" />\n"
  "<SynthParamTuple name=\"SubSinOct\" val=\"-1 Oct\" />\n"
  "<SynthParamTuple name=\"OscStack\" val=\"3\" />\n"
  "<SynthParamTuple name=\"OscDetune\" val=\"0.2 st\" />\n"
  "<SynthParamTuple name=\"FiltPwr\" val=\"on\" />\n"
  "<SynthParamTuple name=\"FiltMode\" val=\"L4\" />\n"
  "<SynthParamTuple name=\"Cutoff\" val=\"+24.0 st\" />\n"
  "<SynthParamTuple name=\"Res\" val=\"60 %\" />\n"
  "<SynthParamTuple name=\"FiltDrive\" val=\"6 dB\" />\n"
  "<SynthParamTuple name=\"Amp\" val=\"-12 dB\" />\n"
  "<SynthParamTuple name=\"PitchLfo\" val=\"0.3 st\" />\n"
  "<SynthParamTuple name=\"LfoRate\" val=\"5 Hz\" />\n"
  "<SynthParamTuple name=\"PitchGlide\" val=\"40 ms\" />\n"
  "<SynthParamTuple name=\"AmpR\" val=\"200 ms\" />\n"
  "<SynthParamTuple name=\"ModSource0\" val=\"Perf1+\" />\n"
  "<SynthParamTuple name=\"CutoffMod1\" val=\"+60 st\" />\n"
  "<SynthParamTuple name=\"Perf1\" val=\"25 %\" />\n"
  "</VObjectArray>\n"
  "<VObjectArray name=\"EffectNodes\">\n"
  "<NodeStringState effect_name=\"Gain\" effect_class=\"VAmpGainS\">\n"
  "<EffectParamTuple name=\"Amp\" val=\"-6.0206 dB\" />\n"
  "</NodeStringState>\n"
  "<NodeStringState effect_name=\"Delay\" effect_class=\"VDelayStereo\">\n"
  "<EffectParamTuple name=\"WetMix\" val=\"30 %\" />\n"
  "</NodeStringState>\n"
  "</VObjectArray>\n"
  "</SynthPreset>\n";

typedef struct { int at; int kind; int ch, key; double v; } ev;   /* kind 0 on, 1 off, 2 press, 3 slide, 4 bend, 5 macro */
static const ev EVENTS[] = {
  { 0, 0, 1, 48, 0.8 }, { 3000, 2, 1, 0, 0.5 }, { 9000, 0, 2, 55, 0.6 }, { 15000, 3, 2, 0, 0.9 }, { 20000, 5, 0, 0, 0.8 },
  { 26000, 4, 1, 0, 0.1 }, { 30000, 1, 1, 48, 0.5 }, { 33000, 0, 3, 60, 1.0 }, { 40000, 1, 2, 55, 0.2 }, { 50000, 1, 3, 60, 0.7 },
};
#define LEN 80000
static void play(solo *s, const ev *e) {
  switch (e->kind) {
  case 0: solo_note_on(s, e->ch, e->key, e->v); break;
  case 1: solo_note_off(s, e->ch, e->key, e->v); break;
  case 2: solo_press(s, e->ch, e->v); break;
  case 3: solo_slide(s, e->ch, e->v); break;
  case 4: solo_bend(s, e->ch, e->v); break;
  default: solo_macro(s, 0, e->v);
  }
}
/* the whole passage, asked for in blocks of `block` frames (0: blocks of changing size) */
static int render(float *l, float *r, int block) {
  solo *s = solo_new(44100); size_t ne = sizeof EVENTS / sizeof *EVENTS, k = 0; int at = 0, step = 1;
  if (!s) return -1;
  if (solo_load(s, PRESET, sizeof PRESET - 1)) { solo_free(s); return -1; }
  while (at < LEN) {
    while (k < ne && EVENTS[k].at <= at) play(s, &EVENTS[k++]);
    int n = block ? block : (step = step * 7 % 61 + 1);
    if (n > LEN - at) n = LEN - at;
    if (k < ne && EVENTS[k].at - at < n) n = EVENTS[k].at - at;
    solo_render(s, l + at, r + at, n);
    at += n;
  }
  solo_free(s);
  return 0;
}

static void test_solo(void) {
  static float l[LEN], r[LEN], l2[LEN], r2[LEN];
  solo *s = solo_new(44100);
  check(s != NULL, "solo: an engine is made");
  if (!s) return;
  check(solo_load(s, PRESET, sizeof PRESET - 1) == 0 && solo_unknown(s) == 0, "solo: the made-up preset is read whole, every name known");
  check(fabs(solo_macro_get(s, 0) - 0.25) < 1e-6, "solo: a load sets the macros from the preset");
  check(solo_load(s, "no preset here", 14) == -1, "solo: text that is no preset is refused");
  solo_free(s);

  check(render(l, r, 64) == 0, "solo: the passage plays");
  int finite = 1; double peak = 0, tail = 0;
  for (int i = 0; i < LEN; i++) {
    if (!isfinite(l[i]) || !isfinite(r[i])) finite = 0;
    double a = fabs(l[i]) > fabs(r[i]) ? fabs(l[i]) : fabs(r[i]);
    if (a > peak) peak = a;
    if (i >= LEN - 4410 && a > tail) tail = a;
  }
  check(finite, "solo: every sample is a number");
  check(peak > 0.01 && peak < 4, "solo: the notes are heard, and not wildly loud");
  check(tail < 1e-4, "solo: a second after the last note's release, silence");
  int same = 1;
  for (int b = 0; b < 4 && same; b++) {
    static const int blocks[4] = { 1, 7, 512, 0 };
    render(l2, r2, blocks[b]);
    same = !memcmp(l, l2, sizeof l) && !memcmp(r, r2, sizeof r);
  }
  check(same, "solo: the same sound, to the last bit, in blocks of 1, 7, 64, 512 frames and of changing size");
  render(l2, r2, 64);
  check(!memcmp(l, l2, sizeof l) && !memcmp(r, r2, sizeof r), "solo: a second engine plays it the same");

  /* a damaged file: every cut of the preset is read or refused, never more (AddressSanitizer is the judge) */
  s = solo_new(48000);
  int ok = s != NULL;
  for (size_t n = 0; ok && n < sizeof PRESET - 1; n++) {
    char *cut = (char *)malloc(n ? n : 1);
    if (!cut) break;
    memcpy(cut, PRESET, n);
    solo_load(s, cut, n);
    solo_note_on(s, 1, 60, 1); solo_render(s, l2, r2, 256); solo_note_off(s, 1, 60, 0);
    for (int i = 0; i < 256; i++) if (!isfinite(l2[i])) ok = 0;
    free(cut);
  }
  check(ok, "solo: every cut of the preset is read or refused, and what plays is a number");
  solo_free(s);
}

/* the LFO's Width and Swing against the numbers the code reading of the player gave (noisier-handoff engines/, the
   reader's tables: k to five places, v to four) */
static void test_lfo(void) {
  const double w[] = { -0.9, -0.5, 0, 0.25, 0.9 }, K[] = { -19.85055, -3.51651, 0.01, 1.50655, 19.85055 };
  const double t[] = { 0.1, 0.25, 0.5, 0.75, 0.9 };
  const double V[5][5] = { { .7474, .9679, .9990, 1, 1 }, { .2371, .4999, .7718, .9196, .9736 }, { .1001, .2504, .5012, .7524, .9033 },
                           { .0599, .1620, .3724, .6456, .8469 }, { 0, 0, .0010, .0321, .2526 } };
  int ok = 1;
  for (int i = 0; i < 5; i++) { double k = so_lfo_k(w[i]); ok &= fabs(k - K[i]) < 6e-6; for (int j = 0; j < 5; j++) ok &= fabs(so_lfo_v(t[j], 0, k) - V[i][j]) < 6e-5; }
  check(ok, "lfo: Width bends the turn as the player's two Newton steps do (-90 to 90 %)");
  check(fabs(so_lfo_v(0.75, 1, 0.01) - so_lfo_v(0.5, 0, 0.01)) < 1e-9 && fabs(so_lfo_v(1.75, 1, 0.01) - so_lfo_v(0.5, 0, 0.01)) < 1e-9,
        "lfo: Swing 100 % makes the first turn of a pair three quarters, the second one quarter");
}

static void test_rack(void) {
  enum { N = 8192 };
  static float il[N], ir[N], ol[N], or_[N], ol2[N], or2[N];
  rack *r = rack_new(88200); rack_ctl c;
  check(r != NULL, "rack: a rack is made");
  if (!r) return;
  check(rack_load(r, PRESET, sizeof PRESET - 1) == 0 && rack_unknown(r) == 0, "rack: the made-up preset's effects are read, every name known");
  check(!strcmp(rack_place_name(r, 0), "Gain") && !strcmp(rack_place_name(r, 1), "Delay") && !rack_place_name(r, 2)[0],
        "rack: the places are the file's, in its order");
  check(rack_kinds() == 29, "rack: 29 kinds");
  for (int i = 0; i < N; i++) { il[i] = (float)(0.5 * sin(i * 0.05)); ir[i] = (float)(0.5 * cos(i * 0.031)); }
  /* Gain alone: the delay stands aside */
  rack_ctl_init(&c); c.place[1] = 0; rack_set(r, &c);
  rack_render(r, il, ir, NULL, NULL, ol, or_, N);
  double worst = 0;
  for (int i = 1024; i < N; i++) { double y = 0.5 * il[i] / 8, d = fabs(ol[i] - 8 * (y - y * y * y)); if (d > worst) worst = d; }
  check(worst < 1e-4, "rack: Gain at -6.02 dB halves the sound, with the original's slight bend (rack-q8)");
  /* the same in blocks of other sizes, both places on */
  rack_ctl_init(&c); rack_set(r, &c); rack_reset(r);
  rack_render(r, il, ir, NULL, NULL, ol, or_, N);
  rack_reset(r);
  for (int at = 0, n = 1; at < N; at += n, n = n * 5 % 37 + 1) { if (n > N - at) n = N - at; rack_render(r, il + at, ir + at, NULL, NULL, ol2 + at, or2 + at, n); }
  check(!memcmp(ol, ol2, sizeof ol) && !memcmp(or_, or2, sizeof or_), "rack: the same sound however the blocks are cut");
  int finite = 1;
  for (int i = 0; i < N; i++) if (!isfinite(ol[i]) || !isfinite(or_[i])) finite = 0;
  check(finite, "rack: every sample is a number");
  /* silence in: the delay rings out, then the rack says it is quiet */
  memset(il, 0, sizeof il); memset(ir, 0, sizeof ir);
  int quiet = 0;
  for (int k = 0; k < 400 && !quiet; k++) { rack_render(r, il, ir, NULL, NULL, ol, or_, N); quiet = rack_quiet(r); }
  check(quiet, "rack: after silence comes in long enough, it is quiet");
  /* every cut of the preset: read or refused, never more */
  int ok = 1;
  for (size_t n = 0; n < sizeof PRESET - 1; n++) {
    char *cut = (char *)malloc(n ? n : 1);
    if (!cut) break;
    memcpy(cut, PRESET, n);
    rack_load(r, cut, n); rack_render(r, il, ir, NULL, NULL, ol, or_, 64);
    for (int i = 0; i < 64; i++) if (!isfinite(ol[i])) ok = 0;
    free(cut);
  }
  check(ok, "rack: every cut of the preset is read or refused, and what comes out is a number");
  rack_free(r);
}

/* damaged numbers, each one alone in a small preset: read safely, and what plays is a number (the cases a review of
 * 22 Dec found: words where numbers go, numbers past every way, a '>' inside a name) */
static void test_damaged(void) {
  static const char *const BAD[] = {
    "<SynthParamTuple name=\"Curve1In\" val=\"nan\" />", "<SynthParamTuple name=\"MasterVolume\" val=\"800 dB\" />",
    "<SynthParamTuple name=\"Res\" val=\"nan %\" />", "<SynthParamTuple name=\"LfoRate\" val=\"1e999 Hz\" />",
    "<SynthParamTuple name=\"SubSin\" val=\"100 %\" /><SynthParamTuple name=\"SubSinOct\" val=\"40 Oct\" />",
    "<SynthParamTuple name=\"Perf1\" val=\"500 %\" />", "<SynthParamTuple name=\"ModScale0\" val=\"nan\" />",
    "<SynthParamTuple name=\"SplineStrike_p_23\" val=\"1000\" /><SynthParamTuple name=\"ModSource0\" val=\"PlStrikeCurve\" /><SynthParamTuple name=\"CutoffMod1\" val=\"10 st\" />",
    "<SynthParamTuple name=\"DetuneHz\" val=\"on\" /><SynthParamTuple name=\"OscStack\" val=\"2\" /><SynthParamTuple name=\"OscDetune\" val=\"-40\" />",
    "<SynthParamTuple name=\"SyncPitch\" val=\"96 st\" /><SynthParamTuple name=\"Pls\" val=\"100 %\" />",
    "</VObjectArray><VObjectArray name=\"EffectNodes\">\n<NodeStringState effect_name=\"A>B\" effect_class=\"X\">",
    "</VObjectArray><VObjectArray name=\"EffectNodes\"><NodeStringState effect_name=\"Phaser\" effect_class=\"VPhaser12\"><EffectParamTuple name=\"Rate\" val=\"0 note\" /></NodeStringState>",
    "</VObjectArray><VObjectArray name=\"EffectNodes\"><NodeStringState effect_name=\"Delay\" effect_class=\"VDelayStereo\"><EffectParamTuple name=\"Time\" val=\"-20 note\" /><EffectParamTuple name=\"LowCut\" val=\"-20 Hz\" /><EffectParamTuple name=\"WetMix\" val=\"0e999 %\" /></NodeStringState>",
    "</VObjectArray><VObjectArray name=\"EffectNodes\"><NodeStringState effect_name=\"Drive\" effect_class=\"VAudioShaperS\"><EffectParamTuple name=\"Tone\" val=\"-20 Hz\" /></NodeStringState>",
  };
  static float l[4096], r[4096]; char text[1024]; int ok = 1, all = 1;
  solo *s = solo_new(44100);
  if (!s) { check(0, "solo: damaged numbers"); return; }
  for (size_t k = 0; k < sizeof BAD / sizeof *BAD; k++) {
    int n = snprintf(text, sizeof text, "<SynthPreset version=\"2.0.0.0\"><VObjectArray><SynthParamTuple name=\"Saw\" val=\"100 %%\" />%s</VObjectArray></SynthPreset>", BAD[k]);
    char *own = (char *)malloc((size_t)n);                    /* exactly as long as the text: AddressSanitizer sees any read past it */
    if (!own) break;
    memcpy(own, text, (size_t)n);
    if (solo_load(s, own, (size_t)n)) all = 0;
    solo_note_on(s, 16, 30, 0.8);
    for (int b = 0; b < 8; b++) { solo_render(s, l, r, 4096); for (int i = 0; i < 4096; i++) if (!isfinite(l[i]) || !isfinite(r[i])) ok = 0; }
    solo_note_off(s, 16, 30, 0);
    if (!(solo_macro_get(s, 0) >= 0 && solo_macro_get(s, 0) <= 1)) ok = 0;
    free(own);
  }
  check(all, "solo: presets with damaged numbers are still read");
  check(ok, "solo: and what they play is a number, the macros 0 to 1");
  solo_free(s);
}

/* the arpeggiator page: a made-up saw voice with the page on, sixteenths at 120 BPM, half-step gates, lowest first */
static const char ARP[] =
  "<SynthPreset version=\"2.0.0.0\" name=\"arp\">\n<VObjectArray>\n"
  "<SynthParamTuple name=\"Saw\" val=\"100 %%\" />\n<SynthParamTuple name=\"VoiceCount\" val=\"4\" />\n"
  "<SynthParamTuple name=\"AmpR\" val=\"2.5 ms\" />\n<SynthParamTuple name=\"GlobalArpPower\" val=\"%s\" />\n"
  "</VObjectArray>\n<VObjectArray name=\"EffectNodes\">\n"
  "<NodeStringState name=\"ArpNode\" effect_class=\"VArpeggiator2\">\n<VObjectArray name=\"effect_params\">\n"
  "<EffectParamTuple name=\"ArpInputEnable\" val=\"on\" />\n<EffectParamTuple name=\"ArpRate\" val=\"1/16 note\" />\n"
  "<EffectParamTuple name=\"ArpGateTime\" val=\"50.000000 %%\" />\n<EffectParamTuple name=\"ArpPriority\" val=\"Lowest\" />\n"
  "<EffectParamTuple name=\"ArpMode\" val=\"Fwd\" />\n<EffectParamTuple name=\"ArpRange\" val=\"1\" />\n"
  "</VObjectArray>\n</NodeStringState>\n</VObjectArray>\n</SynthPreset>\n";
#define ALEN 44100
/* hold keys 60 and 64 for a second; count the notes that start (the level rising past a mark after a quiet gap) */
static int arp_notes(const char *power, int block, float *out) {
  char x[2048]; int n = snprintf(x, sizeof x, ARP, power), starts = 0, quiet = 1;
  solo *s = solo_new(44100); static float r[ALEN];
  if (!s || solo_load(s, x, (size_t)n)) { solo_free(s); return -1; }
  solo_note_on(s, 1, 64, 0.8); solo_note_on(s, 2, 60, 0.8);
  for (int at = 0; at < ALEN; at += block) solo_render(s, out + at, r + at, ALEN - at < block ? ALEN - at : block);
  solo_free(s);
  for (int i = 64; i < ALEN; i += 32) {
    double e = 0; for (int j = i - 64; j < i; j++) e += out[j] * out[j]; e = sqrt(e / 64);
    if (quiet && e > 0.03) { starts++; quiet = 0; } else if (e < 0.003) quiet = 1;
  }
  return starts;
}
static void test_arp(void) {
  static float a[ALEN], b[ALEN], c[ALEN];
  int on = arp_notes("1.000000", 64, a), off = arp_notes("0.000000", 64, c);
  char why[96]; snprintf(why, sizeof why, "solo: the arpeggiator page plays 8 notes a second at 120 BPM (%d), off: one sound (%d)", on, off);
  check(on == 8 && off == 1, why);
  arp_notes("1.000000", 1, b); int same = !memcmp(a, b, sizeof a);
  arp_notes("1.000000", 300, b); same = same && !memcmp(a, b, sizeof a);
  check(same, "solo: the arpeggio the same to the last bit in blocks of 1, 64 and 300 frames");
  /* key 60 on one finger, then on another while its arpeggiator note still sounds; both let go: nothing may keep
     sounding (the note's end goes to the finger it started on) */
  { char x[2048]; int n = snprintf(x, sizeof x, ARP, "1.000000"); solo *s = solo_new(44100); double e = 0;
    static float l[ALEN], r[ALEN];
    if (s && !solo_load(s, x, (size_t)n)) {
      solo_note_on(s, 2, 60, 0.8); solo_render(s, l, r, 1000);
      solo_note_on(s, 3, 60, 0.8); solo_render(s, l, r, 1000);
      solo_note_off(s, 2, 60, 0); solo_note_off(s, 3, 60, 0); solo_render(s, l, r, ALEN);
      for (int i = ALEN - 4410; i < ALEN; i++) e += l[i] * l[i];
    }
    solo_free(s);
    check(sqrt(e / 4410) < 1e-4, "solo: an arpeggiator note ends on its own finger when the key is pressed again on another");
  }
}

/* the slide's touch curve: how far the finger is from the middle of the pad, wherever it came down (lab group
   arptouch). A slide held at 0 from before the key gives the release slot nearly whole, at the middle none. */
static const char SLIDE[] =
  "<SynthPreset version=\"2.0.0.0\" name=\"slide\">\n<VObjectArray>\n"
  "<SynthParamTuple name=\"Saw\" val=\"100 %\" />\n<SynthParamTuple name=\"AmpR\" val=\"50 ms\" />\n"
  "<SynthParamTuple name=\"ModSource0\" val=\"PlSlideCurve\" />\n<SynthParamTuple name=\"AmpRMod1\" val=\"1 s\" />\n"
  "</VObjectArray>\n</SynthPreset>\n";
static double slide_tail(double slide) {
  solo *s = solo_new(44100); static float l[ALEN], r[ALEN]; double e = 0;
  if (!s || solo_load(s, SLIDE, sizeof SLIDE - 1)) { solo_free(s); return -1; }
  if (slide >= 0) solo_slide(s, 1, slide);
  solo_note_on(s, 1, 60, 0.8); solo_render(s, l, r, 8820);
  solo_note_off(s, 1, 60, 0.5); solo_render(s, l, r, ALEN);
  for (int i = 8820; i < 13230; i++) e += l[i] * l[i];      /* 0.2 to 0.3 s after key-up */
  solo_free(s);
  return sqrt(e / 4410);
}
static void test_slide(void) {
  double lo = slide_tail(0), mid = slide_tail(64.0 / 127), hi = slide_tail(1), none = slide_tail(-1);
  char why[160]; snprintf(why, sizeof why, "solo: a slide held at 0 or 127 from before the key lengthens the release, at the middle not "
                          "(%.2g, %.2g, %.2g)", lo, mid, hi);
  check(lo > 0.02 && hi > 0.02 && mid < 1e-4, why);
  check(fabs(none - mid) < 1e-9, "solo: a channel that never sent a slide is at the middle");
}

/* the drift: from the load it glides to a new aim every 9.52 s (lab group drift); into 12 st of pitch, a key held from
   the load climbs about 2 st by 9 s, and the same however the blocks are cut */
static const char DRIFT[] =
  "<SynthPreset version=\"2.0.0.0\" name=\"drift\">\n<VObjectArray>\n"
  "<SynthParamTuple name=\"Saw\" val=\"100 %\" />\n<SynthParamTuple name=\"AmpS\" val=\"100 %\" />\n"
  "<SynthParamTuple name=\"ModSource0\" val=\"Drift\xc2\xb1\" />\n<SynthParamTuple name=\"PitchMod1\" val=\"+12 st\" />\n"
  "</VObjectArray>\n</SynthPreset>\n";
#define DLEN (44100 * 10)
static void drift_play(float *l, int block) {
  solo *s = solo_new(44100); static float r[DLEN];
  if (!s || solo_load(s, DRIFT, sizeof DRIFT - 1)) { solo_free(s); return; }
  solo_note_on(s, 1, 60, 0.8);
  for (int at = 0; at < DLEN; at += block) solo_render(s, l + at, r + at, DLEN - at < block ? DLEN - at : block);
  solo_free(s);
}
static double st_at(const float *l, double t) {      /* pitch from rising zero crossings over 0.5 s, in st above key 60 */
  int a = (int)(t * 44100), b = a + 22050, first = -1, last = -1, n = 0;
  for (int i = a + 1; i < b; i++) if (l[i - 1] < 0 && l[i] >= 0) { if (first < 0) first = i; last = i; n++; }
  return n > 1 ? 12 * log2((n - 1) * 44100.0 / (last - first) / 261.6256) : -99;
}
static void test_drift(void) {
  static float a[DLEN], b[DLEN];
  drift_play(a, 64); drift_play(b, 333);
  double p1 = st_at(a, 1), p9 = st_at(a, 9);
  char why[128]; snprintf(why, sizeof why, "solo: the drift climbs slowly from the load (%.2f st at 1 s, %.2f at 9 s)", p1, p9);
  check(p1 > 0.1 && p1 < 0.6 && p9 > 1.6 && p9 < 2.3, why);
  check(!memcmp(a, b, sizeof a), "solo: the drift the same to the last bit in blocks of 64 and 333 frames");
}

int main(void) {
  test_solo();
  test_lfo();
  test_rack();
  test_damaged();
  test_arp();
  test_slide();
  test_drift();
  printf("solotest: %s\n", fails ? "FAILED" : "all passed");
  return fails ? 1 : 0;
}
