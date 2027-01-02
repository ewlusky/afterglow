/* GlowCore – the pictures of the sounds (glow_picture.h), held against what they must be.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky). */
#include "glow_picture.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define OK(c, ...) do { if (!(c)) { printf("FAIL picture: "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static double power(const float *db, int b0, int b1, int t0, int t1)      /* of some bands over some moments, in dB */
{
  double p = 1e-12;
  for (int e = 0; e < 2; e++) for (int b = b0; b < b1; b++) for (int t = t0; t < t1; t++)
    p += pow(10, db[(e * GLOW_PICTURE_BANDS + b) * GLOW_PICTURE_TIMES + t] / 10);
  return 10 * log10(p);
}

/* pictest [EVERY]: every sound, or every EVERYth (the sanitizers and qemu are slow) */
int main(int argc, char **argv)
{
  const int every = argc > 1 && atoi(argv[1]) > 0 ? atoi(argv[1]) : 1;
  static float a[GLOW_PICTURE_LEN], b[GLOW_PICTURE_LEN], ink[GLOW_PICTURE_LEN];
  const float mid[3] = { 0.5f, 0.5f, 0.5f };
  const glow_hand plain = { 90, 50, 64, 0, 64 }, soft = { 40, 50, 64, 0, 64 }, hard = { 127, 50, 64, 0, 64 };
  const glow_config cfg = { 48000, 0, 0 };
  glow *g = glow_open(&cfg);
  if (!g) { printf("FAIL picture: no engine\n"); return 1; }
  const glow_names *n = glow_names_of(g);
  const int sounds = n->g_builtin_count(), all = GLOW_PICTURE_TIMES, go = 34;    /* (the note is let go at the 34th moment) */
  int swells = 0, seen = 0;
  for (int s = 0; s < sounds; s += every, seen++) {
    const char *name = n->g_sound_name(s);
    OK(glow_picture_play(g, s, mid, &plain, a), "%s is not played", name);
    double most = 0;
    int bad = 0, marks = 0;
    glow_picture_ink(a, a, ink);
    for (int i = 0; i < GLOW_PICTURE_LEN; i++) { if (!isfinite(a[i]) || !isfinite(ink[i]) || ink[i] < 0) bad++; if (ink[i] > most) most = ink[i]; marks += ink[i] > 0.06f; }
    OK(!bad, "%s: %d values are no numbers", name, bad);
    OK(most > 0.95 && most < 1.05, "%s: its darkest ink is %.2f, not 1", name, most);
    OK(marks > 40, "%s: only %d places are inked", name, marks);
    /* the same again is the same picture: nothing of the sound before is left in the engine */
    glow_picture_play(g, (s + 7) % sounds, mid, &hard, b);
    glow_picture_play(g, s, mid, &plain, b);
    OK(!memcmp(a, b, sizeof a), "%s: another picture the second time", name);
    /* a harder strike is louder, whatever the sound */
    glow_picture_play(g, s, mid, &soft, a);
    glow_picture_play(g, s, mid, &hard, b);
    const double up = power(b, 0, GLOW_PICTURE_BANDS, 0, all) - power(a, 0, GLOW_PICTURE_BANDS, 0, all);
    OK(up > 1.5, "%s: the hard strike is only %.1f dB louder", name, up);
    /* leaning in: some sounds swell */
    const glow_hand none = { 90, 0, 64, 0, 64 }, lean = { 90, 127, 64, 0, 64 };
    glow_picture_play(g, s, mid, &none, a);
    glow_picture_play(g, s, mid, &lean, b);
    if (n->g_sound_is_kit(s)) OK(!memcmp(a, b, sizeof a), "%s is a kit and answers pressing", name);
    else swells += power(b, 0, GLOW_PICTURE_BANDS, 16, go) - power(a, 0, GLOW_PICTURE_BANDS, 16, go) > 1.5;
  }
  OK(every > 1 || swells >= 20, "only %d sounds swell under a pressing finger", swells);   /* (12 without GS_PRESS) */
  OK(!glow_picture_play(g, sounds + n->g_slots(), mid, &plain, a) && !glow_picture_play(g, -1, mid, &plain, a), "a sound that is none was played");
  /* an effect changes the picture, and nothing of it is left afterwards */
  int marked = 0;
  glow_picture_play(g, 0, mid, &plain, a);
  for (int k = 0; k < 14; k++) {
    const glow_touch_fx fx = { k, 0.4f, 0.6f, 0.5f };
    OK(glow_picture_fx(g, 0, mid, &plain, &fx, b), "effect %d is not played", k);
    double apart = 0;
    for (int i = 0; i < GLOW_PICTURE_LEN; i++) if (a[i] > -70 || b[i] > -70) apart += fabs(a[i] - b[i]) / GLOW_PICTURE_LEN;
    OK(apart > 0.3, "%s changes the picture by only %.2f dB", n->g_fx_name(k), apart);
    marked += apart > 0.3;
  }
  glow_picture_play(g, 0, mid, &plain, b);
  OK(!memcmp(a, b, sizeof a), "an effect was left on");
  /* what is turned on a sound changes its picture too, and nothing of it is left afterwards */
  float shape[20] = { 0 };
  OK(glow_picture_shaped(g, 0, mid, shape, 20, &plain, NULL, b) && !memcmp(a, b, sizeof a), "nothing turned is another picture");
  shape[0] = -1;
  glow_picture_shaped(g, 0, mid, shape, 20, &plain, NULL, b);
  double dark = 0;
  for (int i = 0; i < GLOW_PICTURE_LEN; i++) if (a[i] > -70 || b[i] > -70) dark += fabs(a[i] - b[i]) / GLOW_PICTURE_LEN;
  OK(dark > 0.3, "its brightness turned down changes the picture by only %.2f dB", dark);
  glow_picture_play(g, 0, mid, &plain, b);
  OK(!memcmp(a, b, sizeof a), "what was turned was left on");
  glow_close(g);
  if (!fails) printf("ok   pictures: %d sounds, each the same twice, louder when struck harder; %d swell under a pressing finger, %d effects mark them\n", seen, swells, marked);
  return fails != 0;
}
