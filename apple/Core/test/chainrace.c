/* GlowCore's tests - the effects' own places (glow_fx_put) with two threads, as in the app: the audio thread renders without a
 * pause while the screens' thread puts, exchanges, clears, switches and turns effects in every place, with notes playing.
 * For chainrace.sh (tsan or asan; run.sh tsan calls it): agmtest.c itself has a single thread. Makes no sound.
 *   chainrace [seconds, 20 unless said]
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#if !defined _DEFAULT_SOURCE && !defined __APPLE__
#define _DEFAULT_SOURCE   /* (clock_gettime and nanosleep, on Linux) */
#endif
#define main agm_main
#include "agmtest.c"
#undef main
#include <pthread.h>
#include <stdatomic.h>
#include <time.h>
static atomic_int stop_it; static atomic_long blocks; static atomic_int wild;
static void *audio(void *u)
{
  static float l[128], r[128]; (void)u;
  while (!atomic_load(&stop_it)) {
    glow_render(stage, l, r, 128, 0);
    for (int i = 0; i < 128; i++) if (!isfinite(l[i]) || !isfinite(r[i]) || fabsf(l[i]) > 1.01f) atomic_store(&wild, 1);
    atomic_fetch_add(&blocks, 1);
  }
  return 0;
}
static uint32_t rnd = 7; static int upto(int n) { rnd = rnd * 1664525u + 1013904223u; return (int)((rnd >> 12) % (uint32_t)n); }
int main(int argc, char **argv)
{
  double secs = argc > 1 ? atof(argv[1]) : 20; long puts_ = 0, no = 0, clears = 0, flips = 0, turns = 0, plays = 0, steps = 0;
  long strung = 0;
  stage_open();
  pthread_t t; pthread_create(&t, 0, audio, 0);
  struct timespec a, b; clock_gettime(CLOCK_MONOTONIC, &a);
  do {
    int p = upto(GLOW_FX_PLACES);
    switch (upto(11)) {
    case 0: case 1: if (into(p, 0.3f + 0.1f * (float)upto(6), (float)(upto(2) ? 3 : 1))) puts_++; else no++; break;
    case 2: if (glow_fx_clear(stage, p)) clears++; else no++; break;
    case 3: glow_set(stage, GS_FX_OFF, p, (float)upto(2)); flips++; break;
    case 4: if (hands[p]) { glow_agm_knob(hands[p], K_LEVEL, (float)upto(100) / 100); (void)glow_agm_knob_at(hands[p], K_LEVEL); (void)glow_agm_failed(hands[p]); turns++; } break;
    case 8: if (hands[p]) strung += glow_agm_cable(hands[p], upto(GLOW_AGM_CABLES), upto(GLOW_LANE_END), K_LEVEL, (float)upto(200) / 100 - 1); break;
  case 9: if (hands[p]) glow_agm_uncable(hands[p], upto(GLOW_AGM_CABLES)); (void)glow_lane_at(stage, upto(GLOW_LANES)); break;
  case 5: say3(stage, 0x90 + upto(4), 50 + upto(20), upto(2) ? 100 : 0); break;
    case 6: if (glow_fx_place(stage, p) == GLOW_SLOT_PLAYS) plays++; break;
    default: glow_pump(stage); (void)glow_idle(stage); { struct timespec w = { 0, 300000 }; nanosleep(&w, 0); }
    }
    steps++; clock_gettime(CLOCK_MONOTONIC, &b);
  } while ((double)(b.tv_sec - a.tv_sec) + (double)(b.tv_nsec - a.tv_nsec) * 1e-9 < secs);
  atomic_store(&stop_it, 1); pthread_join(t, 0);
  stage_close();
  printf("steps %ld, put %ld, cleared %ld, refused (queue full) %ld, switched %ld, turned %ld, seen playing %ld, cables %ld, audio blocks %ld; wild samples %s\n",
    steps, puts_, clears, no, flips, turns, plays, strung, atomic_load(&blocks), atomic_load(&wild) ? "YES" : "no");
  return atomic_load(&wild) || !plays;
}
