/* GlowCore's tests – Steer (glow_steer.c): a pad's finger as three lanes that cables come from; by itself and from a
 * pretend Lightpad.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 *   steertest <pad/afterglow-grid.bin> */
#include "glow_roli.h"
#include "glow_steer.h"
#include "roli_fakes.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define OK(c, ...) do { int ok_ = (c); printf(ok_ ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)
#define HAND 1
static float L[512], R[512]; static glow *g; static glow_steer *s; static uint32_t ms; static float leap, was[3];
static float lane(int i) { return glow_lane_at(g, GLOW_LANE_HAND + 3 * HAND + i); }
/* time goes by, 10 ms a step; leap: the furthest a lane went within one block of 32 */
static int driven;
static void run_ms(int t)
{
  for (int i = 0; i < t; i += 10) {
    ms += 10; if (!driven) glow_steer_tick(s, ms);
    for (int k = 0; k < 15; k++) {
      glow_render(g, L, R, 32, 0);
      for (int j = 0; j < 3; j++) { const float d = fabsf(lane(j) - was[j]); if (d > leap) leap = d; was[j] = lane(j); }
    }
  }
}
static int near(float a, float b) { return fabsf(a - b) < 0.004f; }
static void touch(int who, int what, int x, int y, int z) { glow_steer_touch(s, who, what, x, y, z, ms); }
static int all(float a, float b, float c) { return near(lane(0), a) && near(lane(1), b) && near(lane(2), c); }
#define AT lane(0), lane(1), lane(2)
static void begin(void)
{
  glow_config cfg = { 48000.0f, 0, 0 };
  g = glow_open(&cfg); s = g ? glow_steer_new(g, HAND) : 0; ms = 1000;
  if (!s) { OK(0, "an engine and a hand"); exit(1); }
}
static void end(void) { glow_steer_free(s); run_ms(0); glow_close(g); }

static void alone(void)
{
  begin();
  OK(!glow_steer_new(g, GLOW_HANDS) && !glow_steer_new(g, -1), "no hand that there is no lane for");
  touch(1, GLOW_STEER_DOWN, 600, 1500, 0); run_ms(200);
  OK(all(0, 0, 0), "it lands: nothing moves");
  touch(1, GLOW_STEER_MOVED, 1300, 750, 400); run_ms(200);
  OK(all(0.5f, 0.5f, 0.4f), "half the way to the right and to the top, and it leans in (%.3f %.3f %.3f)", AT);
  touch(1, GLOW_STEER_MOVED, 2000, 0, 1000); run_ms(200); OK(all(1, 1, 1), "at the edges it is the whole way");
  touch(1, GLOW_STEER_MOVED, 0, 2000, 1000); run_ms(200); OK(all(-1, -1, 1), "and the other way");
  touch(2, GLOW_STEER_DOWN, 1000, 1000, 500); touch(2, GLOW_STEER_MOVED, 1900, 100, 500); run_ms(200);
  OK(all(-1, -1, 1), "a second finger waits");
  touch(1, GLOW_STEER_UP, 0, 2000, 0); run_ms(300); OK(all(0, 0, 0) && !glow_steer_get(s, GLOW_STEER_ON), "the first lifts: all is back, though the second is there (%.3f %.3f %.3f)", AT);
  touch(2, GLOW_STEER_MOVED, 100, 100, 500); run_ms(100); OK(all(0, 0, 0), "that one has to land again");
  touch(2, GLOW_STEER_UP, 100, 100, 0);

  touch(1, GLOW_STEER_DOWN, 1000, 1000, 100); touch(1, GLOW_STEER_MOVED, 1500, 1000, 100); run_ms(200);
  leap = 0; touch(1, GLOW_STEER_UP, 1500, 1000, 0); run_ms(20); touch(3, GLOW_STEER_DOWN, 1520, 1010, 100); run_ms(200);
  OK(near(lane(0), 0.52f), "a soft pad lost the finger for a moment: it goes on (%.3f)", lane(0));
  touch(3, GLOW_STEER_UP, 1500, 1000, 0); run_ms(20); touch(3, GLOW_STEER_DOWN, 400, 400, 100); run_ms(300);
  OK(all(0, 0, 0.1f), "one that lands elsewhere is a new one (%.3f %.3f %.3f)", AT);
  touch(3, GLOW_STEER_UP, 400, 400, 0); run_ms(300);
  touch(4, GLOW_STEER_DOWN, 1990, 1000, 0); touch(4, GLOW_STEER_MOVED, 2000, 1000, 0); run_ms(200);
  OK(lane(0) > 0 && lane(0) < 0.05f, "landed at the edge: a hair further is no leap (%.3f)", lane(0));
  touch(4, GLOW_STEER_UP, 0, 0, 0); run_ms(300);

  leap = 0; touch(1, GLOW_STEER_DOWN, 0, 1000, 0); touch(1, GLOW_STEER_MOVED, 2000, 1000, 1000); run_ms(300); touch(1, GLOW_STEER_UP, 0, 0, 0);
  run_ms(100); const float soon = lane(0); run_ms(300);
  OK(leap < 0.08f && soon < 0.45f && all(0, 0, 0), "from one edge to the other in one report, and lifted: no block moves it further than %.3f", leap);

  glow_steer_set(s, GLOW_STEER_HOLD, 1);
  touch(1, GLOW_STEER_DOWN, 1000, 1000, 900); touch(1, GLOW_STEER_MOVED, 1500, 1500, 900); run_ms(200); touch(1, GLOW_STEER_UP, 1500, 1500, 0); run_ms(400);
  OK(all(0.5f, -0.5f, 0), "HOLD: it stays where it was left, but not the press (%.3f %.3f %.3f)", AT);
  touch(1, GLOW_STEER_DOWN, 400, 400, 0); run_ms(200); OK(all(0.5f, -0.5f, 0), "the next finger lands: nothing moves");
  touch(1, GLOW_STEER_MOVED, 2000, 0, 0); run_ms(200); OK(all(1, 1, 0), "and goes on from there, to the ends (%.3f %.3f %.3f)", AT);
  touch(1, GLOW_STEER_MOVED, 400, 400, 0); run_ms(200); OK(all(0.5f, -0.5f, 0), "and back to where it landed");
  glow_steer_set(s, GLOW_STEER_HOLD, 0); run_ms(200); OK(all(0.5f, -0.5f, 0), "HOLD off with the finger there: it still leads");
  touch(1, GLOW_STEER_UP, 0, 0, 0); run_ms(400); OK(all(0, 0, 0), "lifted: all is back");
  glow_steer_set(s, GLOW_STEER_HOLD, 1);
  touch(1, GLOW_STEER_DOWN, 1000, 1000, 0); touch(1, GLOW_STEER_MOVED, 1800, 1000, 0); touch(1, GLOW_STEER_UP, 0, 0, 0); run_ms(300);
  const float kept = lane(0); glow_steer_set(s, GLOW_STEER_HOLD, 0); run_ms(400); OK(near(kept, 0.8f) && all(0, 0, 0), "HOLD off with nobody there: it goes back");
  int bad = 0;
  srand(7);
  for (int i = 0; i < 20000; i++) {
    glow_steer_touch(s, rand() % 4, 1 + rand() % 3, rand() % 4000 - 1000, rand() % 4000 - 1000, rand() % 3000 - 1000, ms);
    if (!(rand() % 50)) glow_steer_set(s, GLOW_STEER_HOLD, rand() & 1);
    if (!(rand() % 3)) { ms += 10; glow_steer_tick(s, ms); glow_render(g, L, R, 32, 0); }
    for (int k = 0; k < 3; k++) bad += !(lane(k) >= (k == 2 ? 0 : -1) && lane(k) <= 1);
  }
  for (int i = 0; i < 4; i++) touch(i, GLOW_STEER_UP, 0, 0, 0);
  glow_steer_set(s, GLOW_STEER_HOLD, 0); run_ms(400);
  uint32_t w[25]; int on = 0;
  glow_steer_lights(s, 0x8160FF, w); for (int i = 0; i < 25; i++) on += (w[i] & 0xFFFFFF) != 0;
  OK(on == 1 && w[12] >> 24 == 3, "at rest with no knobs only its middle breathes (%d lit)", on);
  glow_steer_set(s, GLOW_STEER_SIDES, GLOW_STEER_RIGHT | GLOW_STEER_LEFT | GLOW_STEER_TOP); glow_steer_lights(s, 0x8160FF, w);
  OK(w[14] == w[10] && (w[14] & 255) > 100 && (w[2] >> 16 & 255) > 2 * (w[22] >> 16 & 255) && (w[22] & 0xFFFFFF), "and a light on each side that has knobs, bright where they turn up");
  touch(1, GLOW_STEER_DOWN, 200, 1000, 0); touch(1, GLOW_STEER_MOVED, 1800, 1000, 0); glow_steer_lights(s, 0x8160FF, w);
  OK((w[4] & 255) > 200 && !(w[0] & 0xFFFFFF) && (w[14] & 255) == 255, "it fills towards the side it leans to");
  glow_steer_set(s, GLOW_STEER_HOLD, 1); touch(1, GLOW_STEER_UP, 0, 0, 0); run_ms(300); glow_steer_lights(s, 0x8160FF, w);
  OK(w[0] >> 24 == 3 && w[24] >> 24 == 3 && (w[0] >> 16 & 255) > 150 && w[14] >> 24 == 1 && (w[14] & 255) == 255, "held: amber corners that breathe, and the spot where it was left");
  glow_steer_set(s, GLOW_STEER_HOLD, 0); glow_steer_set(s, GLOW_STEER_SIDES, 0); run_ms(400);
  OK(!bad && all(0, 0, 0), "20,000 fingers at random: never out of its range, and nothing is left");
  for (int i = 0; i < GLOW_LANES; i++) if (glow_lane_at(g, i) != 0 && (i < GLOW_LANE_PLAYER || i >= GLOW_LANE_HAND)) bad++;
  OK(!bad, "no other hand's lane moved, nor a module's");
  end();
}

static void lightpad(const uint8_t *program, int program_n)
{
  static fpad p; uint8_t m[400]; int n, sides = 0, holds = 0;
  begin(); driven = 1;
  glow_quads *q = glow_quads_new(g, 1, 0); glow_pad *lp = glow_pad_new(g);
  fp_init(&p, program, program_n);
#define RUN(t) for (int t_ = 0; t_ < (t); t_ += 10) { run_ms(10); fp_at(&p, ms); \
    for (int i = 0; i < p.out.n; i++) glow_pad_rx(lp, p.out.m[i], p.out.len[i], ms); \
    p.out.n = 0; \
    for (int k = 0; k < 8 && (n = glow_pad_next(lp, ms, m, 256)) > 0; k++) fp_receive(&p, m, n, ms); \
    const int f_ = glow_pad_tick(lp, ms, 4); sides += f_ & GLOW_PAD_SIDE ? 1 : 0; holds += f_ & GLOW_PAD_HELD ? 1 : 0; }
  glow_pad_quads(lp, q); glow_pad_steer(lp, s); glow_pad_attach(lp, ms); RUN(8000);
  OK(glow_pad_state(lp) == GLOW_PAD_ON && fp_mode(&p) == 0, "a Lightpad that has Steer behind it shows its grid");
  uint32_t grid[25], want[25]; for (int i = 0; i < 25; i++) grid[i] = fp_word(&p, i);
  fp_press(&p, 1); RUN(200); fp_press(&p, 0); RUN(100); OK(sides == 1 && !holds, "its side button tapped is a tap");
  fp_press(&p, 1); RUN(700); fp_press(&p, 0); RUN(100); OK(sides == 1 && holds == 1, "and held is held");
  glow_pad_turn(lp, 1); RUN(300);
  OK(fp_mode(&p) == 1, "turned over: it tells its fingers");
  fp_touch(&p, 1, 0, 1000, 1000, 300); RUN(100); OK(near(lane(0), 0) && near(lane(1), 0) && lane(2) > 0.25f, "a finger lands: only its press is there");
  fp_touch(&p, 2, 0, 1500, 500, 300); RUN(300); OK(near(lane(0), 0.5f) && near(lane(1), 0.5f), "it slides, and the lanes with it (%.3f %.3f)", lane(0), lane(1));
  OK(!glow_quads_get(q, GLOW_QUADS_FINGERS), "the chord pad has none of it");
  int bright = 0, best = 0;
  for (int i = 0; i < 25; i++) { const uint32_t w = fp_word(&p, i); const int v = (int)((w >> 16 & 255) + (w >> 8 & 255) + (w & 255)); if (v > best) { best = v; bright = i; } }
  OK(bright == 8, "the brightest light is under the finger (%d)", bright);
  fp_touch(&p, 3, 0, 1500, 500, 0); RUN(400); OK(all(0, 0, 0), "lifted: all is back");
  fp_touch(&p, 1, 0, 1000, 1000, 300); RUN(30); fp_touch(&p, 2, 0, 1600, 1000, 300); RUN(200); glow_pad_turn(lp, 0); RUN(400);
  int same = 1; for (int i = 0; i < 25; i++) same &= fp_word(&p, i) == grid[i];
  OK(all(0, 0, 0) && fp_mode(&p) == 0 && same, "turned back with the finger down: its grid, and all is back");
  fp_touch(&p, 3, 0, 0, 0, 0); RUN(50);
  glow_steer_set(s, GLOW_STEER_HOLD, 1); glow_pad_turn(lp, 1); RUN(300);
  fp_touch(&p, 1, 0, 1000, 1000, 300); RUN(30); fp_touch(&p, 2, 0, 1600, 1000, 300); RUN(100); fp_touch(&p, 3, 0, 1600, 1000, 0); RUN(200); glow_pad_turn(lp, 0); RUN(500);
  OK(near(lane(0), 0.6f), "with HOLD it stays while the pad plays its notes again (%.3f)", lane(0));
  glow_pad_detach(lp, ms); run_ms(400); OK(all(0, 0, 0) && glow_steer_get(s, GLOW_STEER_HOLD), "it is unplugged: all is back, HOLD is set still");
  fp_init(&p, program, program_n); glow_pad_attach(lp, ms); glow_pad_turn(lp, 1); RUN(8000);
  glow_steer_set(s, GLOW_STEER_HOLD, 0); fp_touch(&p, 1, 0, 1000, 1000, 300); RUN(30); fp_touch(&p, 2, 0, 200, 1000, 300); RUN(200);
  const float at = lane(0); glow_pad_detach(lp, ms); driven = 0; run_ms(400);
  OK(near(at, -0.8f) && all(0, 0, 0), "plugged in again it steers; unplugged with the finger down: all is back (%.3f)", at);
  fp_init(&p, program, program_n); driven = 1; glow_pad_attach(lp, ms); RUN(8000); fp_touch(&p, 1, 0, 1000, 1000, 300); RUN(30); fp_touch(&p, 2, 0, 1700, 1000, 300); RUN(100);
  glow_pad_steer(lp, 0); RUN(300); glow_quads_lights(q, ms, want);
  same = 1; for (int i = 0; i < 25; i++) same &= fp_word(&p, i) == (0x80000000u | want[i]);
  OK(all(0, 0, 0) && same, "the chord pad again in its place: what was steered is back, and its lights are there");
  OK(!p.bad[0], "nothing the pad could not read (%s)", p.bad[0] ? p.bad : "none");
  glow_pad_free(lp); glow_quads_free(q); end();
}

int main(int argc, char **argv)
{
  alone();
  if (argc < 2) return 2;
  static uint8_t prog[65536]; FILE *f = fopen(argv[1], "rb");
  if (!f) { printf("no %s\n", argv[1]); return 2; }
  const int n = (int)fread(prog, 1, sizeof prog, f); fclose(f);
  lightpad(prog, n);
  printf(fails ? "%d FAILED\n" : "all passed\n", fails);
  return fails != 0;
}
