/* GlowCore - what the arrangement does to the mix (app/ag_ride.h): nothing at rest, and nothing wild at its worst.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *   run.sh builds and runs it, with the engine included whole */
#undef _FORTIFY_SOURCE
#define _FORTIFY_SOURCE 0
#undef _USE_FORTIFY_LEVEL
#define _USE_FORTIFY_LEVEL 0
#include <stdio.h>
#include <string.h>
#include "ag_engine.c"

static int fails;
#define OK(c, ...) do { int ok_ = (c); if (!ok_) fails++; printf(ok_ ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); } while (0)
static unsigned seed = 1;
static int rnd(int n) { seed = seed * 1103515245u + 12345u; return (int)((seed >> 8) % (unsigned)n); }
static void hum(float *l, float *r, int i) { for (int j = 0; j < AG_SUB; j++) l[j] = r[j] = 0.2f * fsin((float)((i * AG_SUB + j) % 4800) * 0.01f) + 0.1f * fsin((float)((i * AG_SUB + j) % 480) * 0.4f); }
int main(void)                                         /* idle it is not there, to the last bit; at its worst it stays sane */
{
  float l[AG_SUB], r[AG_SUB], x[AG_SUB]; int same_ = 1, sane_ = 1; float most = 0;
  ag_engine_init(48000); memset(&ag_prm.ride, 0, sizeof ag_prm.ride);
  for (int i = 0; i < 100; i++) { hum(l, r, i); memcpy(x, l, sizeof x); ride_sub(l, r); same_ &= !memcmp(x, l, sizeof x) && !memcmp(x, r, sizeof x); }
  OK(same_, "at rest the arrangement's effects change nothing");
  for (int i = 0; i < 60000; i++) {
    if (!(i % 40)) { ag_ride *q = &ag_prm.ride; q->sweep = (float)rnd(201) / 100 - 1; q->bend = (float)rnd(201) / 100 - 1; q->echo = rnd(3) ? 0 : 1; q->throw_ = rnd(3) ? 0 : 1; q->crush = rnd(3) ? 0 : (float)rnd(101) / 100; q->rise = rnd(4) ? 0 : (float)rnd(101) / 100; q->cut = !rnd(6); }
    hum(l, r, i); ride_sub(l, r);
    for (int j = 0; j < AG_SUB; j++) { const float a = l[j] < 0 ? -l[j] : l[j]; if (!(a < 8)) sane_ = 0; if (a > most) most = a; }
  }
  OK(sane_, "at its worst it stays in bounds (at most %g)", (double)most);
  memset(&ag_prm.ride, 0, sizeof ag_prm.ride); for (int i = 0; i < 48000 * 10 / AG_SUB; i++) { hum(l, r, i); ride_sub(l, r); }
  same_ = 1; for (int i = 0; i < 100; i++) { hum(l, r, i); memcpy(x, l, sizeof x); ride_sub(l, r); same_ &= !memcmp(x, l, sizeof x); }
  OK(same_, "ten seconds later it is not there again");
  printf(fails ? "ridetest: %d FAILED\n" : "ridetest: all as it should be\n", fails);
  return fails != 0;
}
