/* solotest - SOLO on the bench with made-up presets (no preset of anyone's): it loads, plays, stays finite, is the same
 * twice, and a few measured laws hold (engines/strobe2-laws.md in the owner's notes repo).
 *   sh apple/Core/solo/test/run.sh
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "../solo.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } else { printf("ok   "); printf(__VA_ARGS__); printf("\n"); } } while (0)
/* a made-up preset: one saw (or sine), the given filter settings, the amp clean */
static void preset(char *out, size_t n, const char *wave, const char *filt, const char *mode, const char *res, const char *drive, const char *leak) {
  snprintf(out, n, "<?xml version=\"1.0\"?>\n<SynthPreset version=\"2.0.0.0\">\n"
    "<SynthParamTuple name=\"VoiceCount\" val=\"1\" />\n"
    "<SynthParamTuple name=\"Saw\" val=\"%s\" />\n<SynthParamTuple name=\"SubSin\" val=\"%s\" />\n"
    "<SynthParamTuple name=\"FiltPwr\" val=\"%s\" />\n<SynthParamTuple name=\"FiltMode\" val=\"%s\" />\n"
    "<SynthParamTuple name=\"Cutoff\" val=\"+36.0000 st\" />\n<SynthParamTuple name=\"Res\" val=\"%s\" />\n"
    "<SynthParamTuple name=\"FiltDrive\" val=\"%s\" />\n<SynthParamTuple name=\"FiltLeak\" val=\"%s\" />\n"
    "<SynthParamTuple name=\"CutoffKey\" val=\"0 %%\" />\n"
    "<SynthParamTuple name=\"AmpA\" val=\"2.5 ms\" />\n<SynthParamTuple name=\"AmpS\" val=\"100 %%\" />\n<SynthParamTuple name=\"AmpR\" val=\"5 ms\" />\n"
    "<SynthParamTuple name=\"Amp\" val=\"-24.0000 dB\" />\n<SynthParamTuple name=\"Level\" val=\"12.0000 dB\" />\n</SynthPreset>\n",
    strcmp(wave, "saw") ? "0 %" : "100 %", strcmp(wave, "sine") ? "0 %" : "100 %", filt, mode, res, drive, leak);
}
#define RATE 44100
#define LEN (RATE * 2)
static float L[LEN], R[LEN];
/* plays key for 1.5 s; returns the root mean square of the left side from 0.5 to 1.4 s (or -1 when not finite) */
static double play(const char *xml, int key, float *keep) {
  solo *s = solo_new(RATE); if (!s) return -2;
  if (solo_load(s, xml, strlen(xml))) { solo_free(s); return -3; }
  solo_note_on(s, 1, key, 1.0);
  for (int at = 0; at < LEN; at += 256) {
    if (at == (int)(1.5 * RATE)) solo_note_off(s, 1, key, 0.5);
    solo_render(s, L + at, R + at, LEN - at < 256 ? LEN - at : 256);
  }
  solo_free(s);
  double e = 0; for (int i = 0; i < LEN; i++) if (!isfinite(L[i]) || !isfinite(R[i])) return -1;
  for (int i = RATE / 2; i < (int)(1.4 * RATE); i++) e += (double)L[i] * L[i];
  if (keep) memcpy(keep, L, sizeof L);
  return sqrt(e / (0.9 * RATE));
}
static double db(double x) { return 20 * log10(x); }
int main(void) {
  char x[4096]; static float a[LEN];
  { solo *s = solo_new(RATE); CHECK(s && solo_load(s, "<root>not one</root>", 20) != 0, "a text that is not a preset is refused"); solo_free(s); }
  preset(x, sizeof x, "saw", "off", "L4", "0 %", "0.0000 dB", "0 %"); double off = play(x, 48, a);
  CHECK(off > 1e-4, "a saw sounds (rms %.5f)", off);
  play(x, 48, NULL); CHECK(memcmp(a, L, sizeof L) == 0, "the same preset and touch give the same samples twice");
  /* the filter, mode P2 at Res 0, is flat: switched on at 0 dB drive it stands about 6 dB up (6.02 small, 5.64 on a full sine) */
  preset(x, sizeof x, "saw", "on", "P2", "0 %", "0.0000 dB", "0 %"); double p2 = play(x, 48, NULL);
  CHECK(fabs(db(p2 / off) - 6.02) < 0.6, "flat filter at 0 dB drive: %+.2f dB against off (measured 5.6 to 6.0)", db(p2 / off));
  /* drive is made up for between -12 and +12 dB: a sine keeps its level (measured: -25.62 dB at all of them) */
  double lv[3]; const char *dr[3] = { "-12.0000 dB", "0.0000 dB", "12.0000 dB" };
  for (int i = 0; i < 3; i++) { preset(x, sizeof x, "sine", "on", "L4", "0 %", dr[i], "0 %"); lv[i] = play(x, 48, NULL); }
  CHECK(fabs(db(lv[0] / lv[1])) < 0.3 && fabs(db(lv[2] / lv[1])) < 0.3, "drive -12, 0, +12 dB keep the level: %+.2f, %+.2f dB", db(lv[0] / lv[1]), db(lv[2] / lv[1]));
  /* below -12 dB the level falls with the drive (measured: -20 dB drive is 7.7 dB down) */
  preset(x, sizeof x, "sine", "on", "L4", "0 %", "-20.0000 dB", "0 %"); double d20 = play(x, 48, NULL);
  CHECK(db(d20 / lv[1]) < -6 && db(d20 / lv[1]) > -10, "drive -20 dB falls: %+.2f dB (measured -7.73)", db(d20 / lv[1]));
  /* every one of the 22 modes plays and stays finite at Res 0, 90 and 130 % */
  const char *modes[] = { "L2", "L4", "B2", "B4", "H2", "H4", "P2", "NP2", "N2P2 T", "N2L2 T", "N2H1L1 T", "P2N2 T", "H2N2 T",
    "H1L1N2 T", "N2P2N2 T", "N2", "N4", "N2L2", "H2N2", "H1N2L1", "N2N2A T", "N2N2B T" };
  const char *rs[] = { "0 %", "90 %", "130 %" }; int bad = 0;
  for (int m = 0; m < 22; m++) for (int r = 0; r < 3; r++) { preset(x, sizeof x, "saw", "on", modes[m], rs[r], "0.0000 dB", "0 %"); double v = play(x, 36, NULL); if (!(v >= 0 && v < 4)) { bad++; printf("     mode %s res %s: %g\n", modes[m], rs[r], v); } }
  CHECK(bad == 0, "22 modes at Res 0, 90 and 130 %% play and stay finite and bounded");
  /* with Res past 100 % the filter whistles by itself: a silent oscillator still sounds */
  preset(x, sizeof x, "none", "on", "L4", "120 %", "-30.0000 dB", "0 %"); double wh = play(x, 48, NULL);
  CHECK(wh > 1e-3, "Res 120 %% whistles with no oscillator (rms %.4f)", wh);
  printf(fails ? "%d FAILED\n" : "all passed\n", fails);
  return fails != 0;
}
