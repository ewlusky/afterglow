/* AFTERGLOW – the bench's yardstick: FINGERPAINT's FM-1 engine, played the same way, for its loudness and the time a
 * voice takes (it runs on the FM-1 already, so AFTERGLOW's numbers read against it). Not part of the firmware.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *   cc -O2 -std=c99 -I FINGERPAINT/fm1/app bench/fpcmp.c FINGERPAINT/fm1/app/fpm_engine.c -lm */
#include <stdio.h>
#include <stdint.h>
#include <time.h>
#include "fpm_engine.h"
#include "meter.h"

#define BLK 256
static float OL[MAXS], OR_[MAXS];
static void blk(float *l, float *r) { fp_block_begin(BLK); fp_block_voices(0, FP_SPLIT, 0); fp_block_voices(FP_SPLIT, FP_VOICES, 1); fp_block_end(l, r); }
static double now_s(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + t.tv_nsec * 1e-9; }

int main(void)
{
  printf("%-14s %8s %8s %8s\n", "FINGERPAINT", "M max", "spk M", "us/voice");
  for (int s = 0; s < 30; s++) {
    fp_engine_init(44100.0f);
    for (int p = 0; p < FP_PARTS; p++) fp_prm.part[p].sound = s;
    float l[BLK], r[BLK];
    for (int i = 0; i < 4; i++) blk(l, r);
    /* the loudness phrase: a note held two seconds at a middle strike, pressed a little, then another */
    int n = (int)(7.5 * FS), o = 0, note = fp_sound_is_drums(s) ? 38 : 60;
    for (; o < n; o += BLK) {
      double t = (double)o / FS;
      if (o == 0) fp_send_audio(C_ON, 0, 0, note, 0.55f, 0);
      if (t >= 0.2 && t < 0.8) fp_send_audio(C_PRESS, 0, 0, 0, (float)((t - 0.2) / 0.6 * 0.3), 0);
      if (t >= 2.0 && t < 2.0 + 0.006) fp_send_audio(C_OFF, 0, 0, 0, 0.5f, 0);
      if (t >= 2.6 && t < 2.6 + 0.006) fp_send_audio(C_ON, 1, 0, note + 7, 0.55f, 0);
      if (t >= 2.8 && t < 3.4) fp_send_audio(C_PRESS, 1, 0, 0, (float)((t - 2.8) / 0.6 * 0.3), 0);
      if (t >= 4.6 && t < 4.6 + 0.006) fp_send_audio(C_OFF, 1, 0, 0, 0.5f, 0);
      blk(OL + o, OR_ + o);
    }
    double ig, mm, sig, smm;
    loudness_run(OL, OR_, n, 0, &ig, &mm); loudness_run(OL, OR_, n, 1, &sig, &smm);
    /* the time: every voice playing */
    fp_engine_init(44100.0f);
    for (int p = 0; p < FP_PARTS; p++) fp_prm.part[p].sound = s;
    for (int i = 0; i < 4; i++) blk(l, r);
    for (int k = 0; k < FP_VOICES; k++) { fp_send_audio(C_ON, k, k & 3, 48 + 3 * k, 0.8f, 0); }
    for (int i = 0; i < 4; i++) blk(l, r);
    for (int k = 0; k < FP_VOICES; k++) fp_send_audio(C_PRESS, k, 0, 0, 0.5f, 0);
    double t0 = now_s(); int nb = 400;
    for (int i = 0; i < nb; i++) blk(l, r);
    double us = (now_s() - t0) / nb * 1e6;
    printf("%-14s %8.1f %8.1f %8.1f (%d voices, %.1f us a block)\n", fp_sound_name(s), mm, smm, us / FP_VOICES, fp_st.voices, us);
  }
  return 0;
}
