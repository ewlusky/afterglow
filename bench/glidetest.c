/* AFTERGLOW – a sample that glides down from far above its own key. Not part of the firmware.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *   cc -O2 -ffp-contract=off -std=c99 -I app -o build/glidetest bench/glidetest.c app/ag_bank.c -lm && build/glidetest
 *     (with -include apple/Core/glow_build.h: as the native apps read samples. `sh build.sh check` runs both, and
 *     apple/Core/test/run.sh the apps' one, with the sanitizers too.)
 * A sample is read at most eight times as fast as it was recorded. A glide that began above that was measured from
 * where it would have been and then held to eight: it fell too steeply, went under nothing, and the reader ran
 * backwards or out of its memory. Heard, that was a burst far louder than the note. */
#undef _FORTIFY_SOURCE
#define _FORTIFY_SOURCE 0                                  /* (Apple's headers would make macros of the names the engine declares) */
#undef _USE_FORTIFY_LEVEL
#define _USE_FORTIFY_LEVEL 0
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "../app/ag_engine.c"

static int fails;
#define OK(c, ...) do { int ok_ = (c); printf("%s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); fails += !ok_; } while (0)

#ifdef AG_PCM
#define LOOP 4800                                          /* 25 periods of 192 frames: the loop closes on itself */
static int16_t W[LOOP];
static ag_pcm M = { .p = W, .frames = LOOP, .rate = 48000, .ls = 0, .le = LOOP, .ch = 1 };
#endif
/* one stretch of n frames, from one speed to another: how far the reader went, and where it is between two frames */
static int one(float from, float to, int n, float *at)
{
  static voice v; float l[AG_SUB]; memset(&v, 0, sizeof v);
#ifdef AG_PCM
  float r[AG_SUB]; ag_pcm all = M; all.ls = all.le = 0;    /* (without the loop, so that the place says how far it came) */
  v.pm = &all; v.sgain = 1.0f; v.ppos = 1000; smp_fill(&v, from, to, l, r, n);
  *at = v.pfr; return (int)v.ppos - 1000;
#else
  v.sip = 1000; v.sdec = 1000; smp_fill(&v, from, to, l, n);   /* (nothing is left to decode: silence, read as any) */
  *at = v.sfr; return (int)v.sip - 1000;
#endif
}
static void stretches(void)
{
  static const float V[] = { 0.0f, 0.03f, 0.5f, 1.0f, 7.9f, 8.0f, 8.1f, 16.0f, 60.0f, 400.0f };
  int bad = 0, n = AG_SUB;
  for (unsigned i = 0; i < sizeof V / sizeof *V; i++) for (unsigned j = 0; j < sizeof V / sizeof *V; j++) {
    float at, a = V[i] < 8.0f ? V[i] : 8.0f, b = V[j] < 8.0f ? V[j] : 8.0f;
    int went = one(V[i], V[j], n, &at);
    double due = (double)a * n + ((double)b - a) * (n + 1) * 0.5, got = went + (double)at;
    if (!(at >= 0.0f && at < 1.0f) || fabs(got - due) > 0.01) { bad++; printf("     from %g to %g: %g frames on, not %g (%g between two)\n", V[i], V[j], got, due, at); }
  }
  OK(!bad, "a stretch of %d frames goes on by the middle of its two speeds, each held to eight (%d of 100 do not)", n, bad);
}

#ifdef AG_PCM
#define BLK 256
static double run(int blocks)                              /* the loudest frame of that many blocks */
{
  float l[BLK], r[BLK]; double pk = 0;
  for (int b = 0; b < blocks; b++) {
    ag_block_begin(BLK); ag_block_voices(0, AG_SPLIT, 0); ag_block_voices(AG_SPLIT, AG_VOICES, 1); ag_block_end(l, r);
    for (int i = 0; i < BLK; i++) { double a = fabs((double)l[i]), c = fabs((double)r[i]); if (!(a == a) || !(c == c)) return 1e9; if (a > pk) pk = a; if (c > pk) pk = c; }
  }
  return pk;
}
static void slot(int mono)
{
  agb_sound b; agb_zone z; memset(&b, 0, sizeof b); memset(&z, 0, sizeof z);
  strcpy(b.name, "MADE"); b.cat = CAT_PAD; b.mono = (uint8_t)mono; b.ftype = F_LP; b.cut = 132; b.a = 0.002f; b.d = 1; b.s = 1; b.r = 0.1f;
  b.a2 = 0.01f; b.d2 = 1; b.r2 = 1; b.gain = 1;
  z.hikey = 127; z.root = 60; z.hivel = 127;
  if (!ag_pcm_slot(0, &b, &z, 1, &M, 1)) OK(0, "the made-up sound is taken");
  ag_engine_init(48000.0f); ag_prm.space = 0;
  if (!ag_pcm_slot(0, &b, &z, 1, &M, 1)) OK(0, "the made-up sound is taken");
  for (int t = 0; t < AG_TRACKS; t++) ag_prm.tr[t].sound = AG_NSOUNDS;
  for (int i = 0; i < 40; i++) ag_block_begin(BLK);
}
static void heard(void)
{
  for (int i = 0; i < LOOP; i++) W[i] = (int16_t)(9000.0 * sin(6.283185307179586 * i / 192.0));
  slot(1); ag_note_on(1, 0, 36, 0.8f); double low = run(200);
  for (int from = 84; from <= 127; from += 1 + (from > 108) * 6) {
    slot(1); ag_note_on(1, 0, from, 0.8f); run(100); ag_note_on(2, 0, 36, 0.8f);
    double pk = run(200);
    if (from % 12 == 0 || pk > low * 1.5) OK(low > 0.01 && pk <= low * 1.5, "one voice glides from key %d to 36: at most %.3f, and key 36 alone %.3f", from, pk, low);
  }
  slot(0); ag_note_on(1, 0, 60, 0.8f); low = run(100);
  slot(0); ag_note_on(1, 0, 108, 0.8f); run(100); ag_note_bend(1, -48.0f);
  double pk = run(200);
  OK(low > 0.01 && pk <= low * 1.5, "a finger bends key 108 four octaves down at once: at most %.3f, and key 60 alone %.3f", pk, low);
}
#endif
int main(void)
{
  stretches();
#ifdef AG_PCM
  heard();
#endif
  printf(fails ? "glidetest: %d FAILED\n" : "glidetest: all passed\n", fails);
  return fails != 0;
}
