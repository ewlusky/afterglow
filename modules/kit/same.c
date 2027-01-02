/* same.c - plays one module through sixteen made-up seconds, the same every time, and writes a sum of what came out for each
 * tenth of a second. same.py builds it with two versions of a module and holds the sums against each other: a change that should
 * change nothing a player hears leaves every one of them as it was. Knobs are turned, the tempo changes, the song starts and
 * stops, notes are played if it takes any, and it is all done nine times: in blocks of 256, of 32 and of mixed sizes, each with
 * nobody looking at its face, with somebody looking all the time, and with somebody looking now and then.
 * What it writes to `view` and `light` is not in the sums: that may change. It writes to the screen only and plays nothing aloud.
 * SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky). */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "agm.h"
#include "gen.h"

#define MAXS 8
#define RATE 48000
#define SECONDS 16
#define TENTH (RATE / 10)
#define TAU 6.283185307179586

static uint32_t step(uint32_t *s) { *s = *s * 1664525u + 1013904223u; return *s >> 8; }
static double unit(uint32_t *s) { return step(s) / 16777216.0; }
static uint64_t sum;
static void add(const void *p, size_t n) { const unsigned char *b = p; while (n--) { sum ^= *b++; sum *= 1099511628211ull; } }

/* what goes in, from the frame's number alone: a bright note, bursts of noise with a plucked note after each, nothing, a tone
   that climbs from 60 to 6000 Hz and trembles, a second that is far too loud, and nothing again so that the tails are heard */
static float made_up(long f, int ch) {
  const double t = (double)f / RATE;
  if (t < 2) return (float)(0.35 * (2 * fmod(t * (ch ? 165 : 110), 1) - 1));
  if (t < 5) {
    const double k = fmod(t, 0.3);
    uint32_t h = (uint32_t)f * 2654435761u ^ (uint32_t)(ch + 1) * 0x9E3779B9u;
    h ^= h >> 16; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u; h ^= h >> 16;
    return (float)(k < 0.04 ? 0.5 * (h / 2147483648.0 - 1) : 0.4 * exp(-9 * (k - 0.04)) * sin(TAU * (ch ? 660 : 440) * k));
  }
  if (t < 6.5) return 0;
  if (t < 10) return (float)(0.25 * (1 + 0.5 * sin(TAU * 3 * t)) * sin(TAU * 60 * 3.5 / log(100.0) * (pow(100, (t - 6.5) / 3.5) - 1) + ch));
  if (t < 11) return (sin(TAU * 220 * t) > 0) == !ch ? 2.0f : -2.0f;
  return 0;
}

typedef struct { unsigned char *me; int playing, held[6], nheld, id; double beat, tempo; uint32_t chance; } Copy;

static void say(Copy *c, int what, int id, int index, float v) { agm_event e = { what, 0, id, index, v }; M.say(c->me, &e); }
static void on_emit(void *ctx, int socket, const agm_event *e) { (void)ctx; add(&socket, sizeof socket); add(&e->at, sizeof e->at); add(&e->what, sizeof e->what);
  add(&e->id, sizeof e->id); add(&e->index, sizeof e->index); add(&e->v, sizeof e->v); }
static const void *no_file(void *ctx, const char *name, size_t *bytes) { (void)ctx; (void)name; if (bytes) *bytes = 0; return 0; }
static void no_ahead(void *ctx, const void *from, size_t bytes) { (void)ctx; (void)from; (void)bytes; }
static const agm_files FILES = { sizeof(agm_files), 0, no_file, no_ahead };

/* what happens in one step of 32 frames: mostly nothing. An effect is left alone for two seconds first, to be heard as it comes */
static void chance(Copy *c, long frame) {
  const uint32_t k = step(&c->chance) % 600;
  if (!N_NOTES_IN && frame < 2 * RATE) return;
  if (k < 5 && N_ROWS) {
    const int i = (int)(step(&c->chance) % N_ROWS), end = (int)(step(&c->chance) % 8); const Row *r = &ROWS[i];
    const double u = end < 2 ? end : unit(&c->chance);                    /* now and then all the way to one end */
    float v = r->log && r->min > 0 ? (float)(r->min * pow(r->max / r->min, u)) : (float)(r->min + u * (r->max - r->min));
    if (r->steps) v = floorf(v + 0.5f);
    say(c, AGM_KNOB, 0, i, v < r->min ? r->min : v > r->max ? r->max : v);
  } else if (k == 5) { c->tempo = 60 + 120 * unit(&c->chance); say(c, AGM_TEMPO, 0, 0, (float)c->tempo); }
  else if (k == 6) { c->playing = !c->playing; say(c, c->playing ? AGM_PLAY : AGM_STOP, 0, 0, 0); }
  else if (k < 15 && N_NOTES_IN) {
    if (c->nheld < 6 && (c->nheld == 0 || step(&c->chance) & 1)) {
      const int key = CHORD_KEYS[step(&c->chance) % N_CHORD] + 12 * ((int)(step(&c->chance) % 3) - 1);
      c->held[c->nheld++] = ++c->id; say(c, AGM_NOTE_ON, c->id, key < 0 ? 0 : key > 127 ? 127 : key, (float)(0.2 + 0.8 * unit(&c->chance)));
    } else { const int n = (int)(step(&c->chance) % (uint32_t)c->nheld); say(c, AGM_NOTE_OFF, c->held[n], 0, (float)unit(&c->chance)); c->held[n] = c->held[--c->nheld]; }
  } else if (k < 21 && c->nheld) {
    const int id = c->held[step(&c->chance) % (uint32_t)c->nheld], what = AGM_BEND + (int)(step(&c->chance) % 3);
    say(c, what, id, 0, (float)(what == AGM_PRESS ? unit(&c->chance) : 2 * unit(&c->chance) - 1));
  }
}

/* blocks: 256, 32, or 0 for mixed sizes. looked: 0 never, 1 always, 2 now and then */
static int play(int blocks, int looked) {
  static float in[MAXS * 2][AGM_BLOCK], out[MAXS * 2][AGM_BLOCK], ctl[MAXS], light[AGM_SQUARES], view[4096];
  const float *ip[MAXS * 2]; float *op[MAXS * 2];
  Copy c; uint32_t sizes = 7;
  float peak = 0; long frame = 0; int quiet = 0;
  const size_t size = M.size(RATE, &FILES);
  void *raw = size ? calloc(1, size + 64) : 0;
  memset(&c, 0, sizeof c); c.chance = 1; c.tempo = 120; c.playing = 1;
  if (!raw) { printf("it can't be opened\n"); return 0; }
  c.me = (unsigned char *)(((uintptr_t)raw + 63) & ~(uintptr_t)63);
  if (M.open(c.me, RATE, &FILES) != 1) { printf("it can't be opened\n"); free(raw); return 0; }
  if (M.sound) M.sound(c.me, SOUND_NAME[0]);
  for (int i = 0; i < N_ROWS; i++) say(&c, AGM_KNOB, 0, i, SOUND_KNOBS[0][i]);
  say(&c, AGM_TEMPO, 0, 0, 120); say(&c, AGM_KEY, 0xAB5, 0, 0); say(&c, AGM_CHORD, 0x91, 0, 0); say(&c, AGM_PLAY, 0, 0, 0);
  for (int i = 0; i < MAXS * 2; i++) { ip[i] = in[i]; op[i] = out[i]; }
  printf("%s %s", blocks == 256 ? "256" : blocks == 32 ? "32" : "mixed", looked == 0 ? "never" : looked == 1 ? "always" : "sometimes");
  sum = 14695981039346656037ull;
  while (frame < (long)SECONDS * RATE) {
    int n = blocks ? blocks : AGM_STEP * (1 + (int)(step(&sizes) % (AGM_BLOCK / AGM_STEP)));
    const int look = looked == 1 || (looked == 2 && (frame / 11200) % 3 != 1);
    if (n > (long)SECONDS * RATE - frame) n = (int)((long)SECONDS * RATE - frame);
    if (!quiet && frame >= 14 * RATE) { quiet = 1; say(&c, AGM_QUIET, 0, 0, 0); }
    for (int i = 0; i < MAXS * 2; i++) for (int k = 0; k < n; k++) { in[i][k] = i < N_SOUND_IN * 2 ? made_up(frame + k, i & 1) * (i < 2 ? 1.0f : 0.5f) : 0; out[i][k] = 0; }
    for (int i = 0; i < MAXS; i++) ctl[i] = 0;
    if (c.playing) say(&c, AGM_BEAT, 0, 0, (float)c.beat);
    if (look) memset(view, 0, AGM_VIEW * sizeof *view);            /* as every host hands it over */
    { agm_io io = { sizeof io, n, ip, op, ctl, &c, on_emit, look ? light : 0, look ? view : 0 }; M.render(c.me, &io); }
    for (int k = 0; k < n; k++) {
      for (int s = 0; s < N_SOUND_OUT * 2; s++) { add(&out[s][k], sizeof(float)); if (fabsf(out[s][k]) > peak) peak = fabsf(out[s][k]); }
      if ((frame + k + 1) % TENTH == 0) { printf(" %016llx", (unsigned long long)sum); sum = 14695981039346656037ull; }
    }
    add(ctl, sizeof(float) * N_CONTROL_OUT);
    if (c.playing) c.beat += n * c.tempo / 60 / RATE;
    for (int k = 0; k < n; k += AGM_STEP) chance(&c, frame + k);
    frame += n;
  }
  printf(" loudest %.4f\n", peak);
  if (M.close) M.close(c.me);
  free(raw);
  return 1;
}

int main(void) {
  static const int blocks[3] = { 256, 32, 0 };
  int ok = 1;
  for (int b = 0; b < 3; b++) for (int looked = 0; looked < 3; looked++) ok &= play(blocks[b], looked);
  return ok ? 0 : 1;
}
