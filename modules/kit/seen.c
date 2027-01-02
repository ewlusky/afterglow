/* seen.c - plays one effect with somebody looking at its face and prints what it writes to `view`: seen.py builds and runs it.
 *   seen INPUT SECONDS EVERY FIRST COUNT [key=value ...] [quiet=SECONDS] [away=FROM:TO]
 * The inputs are made up here and nothing is played aloud:
 *   silence   nothing
 *   taps      a tone of 80 ms once a second, 440 Hz left and 660 Hz right, 6 dB under full
 *   tap-left  the same on the left only
 *   tone      1 kHz on both sides, 12 dB under full, without end
 *   rise      300 Hz that grows 14 dB a second, from 70 dB under full
 *   noise     a second of noise, then nothing
 *   two       200 Hz left and 3 kHz right for a second, 12 dB under full, then nothing
 * The knobs stand where module.json puts them, then as the key=value say. quiet= tells the module to stop everything at that time
 * (AGM_QUIET); from away= to its end nobody looks. It plays in blocks of 64, at 48 kHz and with the song at 120.
 * SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky). */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "agm.h"
#include "gen.h"

#define RATE 48000
#define TAU 6.283185307179586
static const char *const INPUT[] = { "silence", "taps", "tap-left", "tone", "rise", "noise", "two" };
static const void *no_file(void *c, const char *n, size_t *b) { (void)c; (void)n; if (b) *b = 0; return 0; }
static void no_ahead(void *c, const void *f, size_t b) { (void)c; (void)f; (void)b; }
static const agm_files FILES = { sizeof(agm_files), 0, no_file, no_ahead };
static void no_emit(void *c, int s, const agm_event *e) { (void)c; (void)s; (void)e; }

static float made(int input, long frame, int ch)
{
  const double t = (double)frame / RATE;
  switch (input) {
  case 1: return fmod(t, 1.0) < 0.08 ? (float)(0.5 * sin(TAU * (ch ? 660 : 440) * t)) : 0;
  case 2: return !ch && fmod(t, 1.0) < 0.08 ? (float)(0.5 * sin(TAU * 440 * t)) : 0;
  case 3: return (float)(0.25 * sin(TAU * 1000 * t));
  case 4: return (float)(pow(10, (-70 + 14 * t) / 20) * sin(TAU * 300 * t));
  case 5: { uint32_t h = (uint32_t)frame * 2654435761u ^ (uint32_t)(ch + 1) * 0x9E3779B9u;
            h ^= h >> 16; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u; h ^= h >> 16;
            return t < 1 ? (float)(0.25 * (h / 2147483648.0 - 1)) : 0; }
  case 6: return t < 1 ? (float)(0.25 * sin(TAU * (ch ? 3000 : 200) * t)) : 0;
  }
  return 0;
}

int main(int argc, char **argv)
{
  static float in[16][AGM_BLOCK], out[16][AGM_BLOCK], ctl[16], light[AGM_SQUARES], view[AGM_VIEW]; const float *ip[16]; float *op[16];
  int input = -1; double quiet = -1, from = -1, to = -1;
  if (argc < 6) { fprintf(stderr, "seen: INPUT SECONDS EVERY FIRST COUNT [key=value ...]\n"); return 2; }
  for (int i = 0; i < (int)(sizeof INPUT / sizeof *INPUT); i++) if (!strcmp(argv[1], INPUT[i])) input = i;
  const long frames = (long)(atof(argv[2]) * RATE), every = (long)(atof(argv[3]) * RATE + 0.5) / 64 * 64;
  const int first = atoi(argv[4]), count = atoi(argv[5]);
  if (input < 0 || frames <= 0 || every <= 0 || first < 0 || count < 1 || first + count > AGM_VIEW) { fprintf(stderr, "seen: what is asked for cannot be\n"); return 2; }
  if (!N_SOUND_IN || !N_SOUND_OUT || N_SOUND_IN > 8 || N_SOUND_OUT > 8) { fprintf(stderr, "seen: %s is no effect. Only effects are played here yet\n", MODULE_ID); return 2; }
  const size_t size = M.size(RATE, &FILES); void *raw = calloc(1, size + 64);
  if (!raw) return 1;
  void *me = (void *)(((uintptr_t)raw + 63) & ~(uintptr_t)63);
  if (M.open(me, RATE, &FILES) != 1) { fprintf(stderr, "seen: %s does not open\n", MODULE_ID); return 1; }
  for (int i = 0; i < N_ROWS; i++) { const agm_event e = { AGM_KNOB, 0, 0, i, ROWS[i].def }; M.say(me, &e); }
  { const agm_event e = { AGM_TEMPO, 0, 0, 0, 120 }; M.say(me, &e); }
  for (int a = 6; a < argc; a++) {
    char *eq = strchr(argv[a], '='); int known = 0;
    if (!eq) { fprintf(stderr, "seen: %s is no key=value\n", argv[a]); return 2; }
    *eq++ = 0;
    if (!strcmp(argv[a], "quiet")) { quiet = atof(eq); continue; }
    if (!strcmp(argv[a], "away")) { if (sscanf(eq, "%lf:%lf", &from, &to) != 2) { fprintf(stderr, "seen: away=FROM:TO\n"); return 2; } continue; }
    for (int i = 0; i < N_ROWS; i++) if (!strcmp(ROWS[i].key, argv[a])) { const agm_event e = { AGM_KNOB, 0, 0, i, (float)atof(eq) }; M.say(me, &e); known = 1; }
    if (!known) { fprintf(stderr, "seen: %s has no row %s\n", MODULE_ID, argv[a]); return 2; }
  }
  for (int i = 0; i < 16; i++) { ip[i] = in[i]; op[i] = out[i]; }
  for (long frame = 0; frame < frames; frame += 64) {
    const double t = (double)frame / RATE; const int looks = !(t >= from && t < to);
    if (quiet >= 0 && t >= quiet) { const agm_event e = { AGM_QUIET, 0, 0, 0, 0 }; M.say(me, &e); quiet = -1; }
    for (int i = 0; i < 16; i++) for (int k = 0; k < 64; k++) { in[i][k] = i < 2 ? made(input, frame + k, i) : 0; out[i][k] = 0; }
    memset(view, 0, sizeof view);                                   /* as every host hands it over */
    agm_io io = { sizeof io, 64, ip, op, ctl, 0, no_emit, light, looks ? view : 0 }; M.render(me, &io);
    if ((frame + 64) % every == 0) {
      printf("%.4f", (double)(frame + 64) / RATE);
      for (int i = first; i < first + count; i++) printf(" %.4f", (double)view[i]);
      printf("\n");
    }
  }
  if (M.close) M.close(me);
  free(raw);
  return 0;
}
