/* AFTERGLOW – a sound with a pair of oscillators, started in a voice that others have played in. Not part of the firmware.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *   cc -O2 -ffp-contract=off -std=c99 -I app -o build/phasetest bench/phasetest.c app/ag_bank.c -lm && build/phasetest
 *     (with -include apple/Core/glow_build.h: as the native apps play. `sh build.sh check` runs both, and
 *     apple/Core/test/run.sh the apps' one, with the sanitizers too.)
 * A note takes its phases from the note before in its voice, the second of the pair a little further on. A sound with no
 * pair never runs that phase: it grew by a third of a turn with every note, and a saw read two turns past its end is
 * thousands of times over full level. Heard, that was a thump, and then nothing for a moment: the output's limit had
 * turned the whole mix down by 20 to 40 dB. */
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
#define BLK 128
static uint32_t id;
static double run(int blocks)                              /* the loudest a voice gets in that many blocks, before anything turns it down */
{
  float l[BLK], r[BLK]; double pk = 0;
  for (int b = 0; b < blocks; b++) {
    ag_block_begin(BLK); ag_block_voices(0, AG_SPLIT, 0); ag_block_voices(AG_SPLIT, AG_VOICES, 1);
    for (int i = 0; i < BLK; i++) { double a = fabs((double)BUS[0].x[B_L][i] + (double)BUS[1].x[B_L][i]); if (!(a == a)) return 1e9; if (a > pk) pk = a; }
    ag_block_end(l, r);
  }
  return pk;
}
/* a chord of every voice there is on `to`, after so many rounds of notes on `from` in the same voices */
static double after(int from, int rounds, int to)
{
  ag_engine_init(48000.0f); ag_prm.space = 0;
  ag_prm.tr[0].sound = from; ag_prm.tr[1].sound = to;
  for (int i = 0; i < 40; i++) ag_block_begin(BLK);
  for (int k = 0; k < rounds; k++) {
    for (int i = 0; i < AG_VOICES; i++) ag_note_on(++id, 0, 48 + i, 0.8f);
    run(2); ag_all_off(1); run(1);
  }
  for (int i = 0; i < AG_VOICES; i++) ag_note_on(++id, 1, 48 + i, 0.8f);
  return run(40);
}
int main(void)
{
  int pairs = 0;
  for (int s = 0; s < AG_NSOUNDS; s++) {
    if (SOUNDS[s].kit || SOUNDS[s].spread <= 0) continue;
    pairs++;
    double first = after(0, 0, s), worst = 0; int at = 0;
    for (int n = 1; n <= 40; n += n < 12 ? 1 : 7) { double pk = after(0, n, s); if (pk > worst) { worst = pk; at = n; } }
    /* (four times: how the phases of two dozen notes fall together differs from one time to the next) */
    OK(first > 0.01 && worst <= first * 4, "%s: at most %.3g after others have played in its voices (%d rounds of notes), and %.3g as the first", SOUNDS[s].name, worst, at, first);
  }
  OK(pairs >= 4, "%d sounds have a pair", pairs);
  printf(fails ? "phasetest: %d FAILED\n" : "phasetest: all passed\n", fails);
  return fails != 0;
}
