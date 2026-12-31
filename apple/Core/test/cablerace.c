/* GlowCore's tests - cables between modules (glow_agm_cable) with two threads, as in the app: the audio thread renders without a
 * pause while the screens' thread strings and pulls cables between modules that have control outputs, lets two of them (or one
 * by itself) drive each other, and takes out, exchanges and switches off modules with cables still in them. (chainrace.c's
 * effect has no control output: its cables bring only what the players do and the waves.) Now and then every cable is pulled,
 * and then each knob has to be back where the hand left it, and the lanes of empty seats at 0.
 * For cablerace.sh (tsan or asan). Makes no sound.
 *   cablerace [seconds, 20 unless said]
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#if !defined _DEFAULT_SOURCE && !defined __APPLE__
#define _DEFAULT_SOURCE   /* (clock_gettime and nanosleep, on Linux) */
#endif
#include "glow_agm.h"
#include "ag_play.h"
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---- a module that says to its control outputs where its knobs stand: 0 the first one upside down (two of them wired round
   never come to rest), 1 the second one, and now and then what no module should say ---- */
enum { R_A, R_B, R_STEPS, R_N };
static const glow_agm_row ROWS[R_N] = { { 0.5f, 0, 1, 0, 0 }, { 30, 1, 1000, 1, 0 }, { 0, 0, 3, 0, 1 } };
typedef struct { float knob[R_N], ph, bad; int held; uint32_t n; } link_t;
static size_t l_size(float rate, const agm_files *f) { (void)rate; (void)f; return sizeof(link_t); }
static int l_open(void *me, float rate, const agm_files *f) { (void)me; (void)rate; (void)f; return 1; }
static void l_say(void *me, const agm_event *e)
{
  link_t *p = (link_t *)me;
  if (e->what == AGM_NOTE_ON) p->held++;
  if (e->what == AGM_NOTE_OFF && p->held) p->held--;
  if (e->what == AGM_QUIET) p->held = 0;
  if (e->what != AGM_KNOB) return;
  if (e->index < 0 || e->index >= R_N || !(e->v >= ROWS[e->index].min && e->v <= ROWS[e->index].max)) { p->bad = 1; return; }
  p->knob[e->index] = e->v;
}
static void l_says(link_t *p, const agm_io *io)
{
  p->n++;
  io->control[0] = 1 - 2 * p->knob[R_A];
  io->control[1] = p->n % 97 == 0 ? NAN : p->n % 89 == 0 ? 1e30f : p->n % 83 == 0 ? -INFINITY : logf(p->knob[R_B]) / logf(1000);
  if (io->view) { io->view[0] = p->knob[R_A]; io->view[1] = p->knob[R_B]; io->view[2] = p->bad; }
}
static void l_effect(void *me, const agm_io *io)
{
  link_t *p = (link_t *)me; float g = 0.5f + 0.5f * p->knob[R_A];
  for (int i = 0; i < io->frames; i++) for (int c = 0; c < 2; c++) io->out[c][i] = io->in[c][i] * g;
  l_says(p, io);
}
static void l_play(void *me, const agm_io *io)
{
  link_t *p = (link_t *)me;
  for (int i = 0; i < io->frames; i++) { p->ph += p->knob[R_B] / 48000; p->ph -= floorf(p->ph); io->out[0][i] = io->out[1][i] = p->held ? 0.1f * p->knob[R_A] * sinf(6.2831853f * p->ph) : 0; }
  l_says(p, io);
}
static const agm_module FX = { sizeof(agm_module), AGM_ABI, "test.link", l_size, l_open, 0, l_say, l_effect, 0, 0, 0 };
static const agm_module PLAY = { sizeof(agm_module), AGM_ABI, "test.linkplay", l_size, l_open, 0, l_say, l_play, 0, 0, 0 };
static const glow_agm_kind FXK = { &FX, ROWS, R_N, 1, 1, 2 }, PLAYK = { &PLAY, ROWS, R_N, 0, 1, 2 };

/* ---- seats: four slots, one for each player, and every place ---- */
#define PLAYERS 4
#define ALL (PLAYERS + GLOW_FX_PLACES)
static glow *stage; static glow_agm *hand[ALL];
static int seat_of(int i) { return i < PLAYERS ? i : GLOW_SEAT_PLACE + i - PLAYERS; }
static int plays(int i) { return (i < PLAYERS ? glow_slot(stage, i) : glow_fx_place(stage, i - PLAYERS)) == GLOW_SLOT_PLAYS; }
static int empty(int i) { return (i < PLAYERS ? glow_slot(stage, i) : glow_fx_place(stage, i - PLAYERS)) == GLOW_SLOT_EMPTY; }
static uint32_t rnd = 7; static int upto(int n) { rnd = rnd * 1664525u + 1013904223u; return (int)((rnd >> 12) % (uint32_t)n); }
static long strung, rounds;
static void string(int from, int to)     /* a cable from one seat's control output into a knob of another's module */
{
  if (hand[to]) strung += glow_agm_cable(hand[to], upto(GLOW_AGM_CABLES), GLOW_LANE_OF(seat_of(from), upto(2)), upto(2), (float)upto(200) / 100 - 1);
}
static int put_in(int i)
{
  char why[200]; const float K[R_N] = { (float)upto(101) / 100, 1 + (float)upto(999), 0 }; glow_agm *h = 0;
  glow_agm_sound s = { "Link", K, { -1, -1, -1 }, { 0, 0, 0 }, 1, { 0, 0 } };
  glow_sound *a = i < PLAYERS ? glow_agm_prepare(&PLAYK, &s, 0, 48000, &h, 0, why, sizeof why) : glow_agm_prepare_effect(&FXK, &s, 0, 48000, &h, 0, why, sizeof why);
  if (!a) { printf("not made: %s\n", why); return 0; }
  glow_agm_sit(h, glow_lanes_of(stage), seat_of(i)); glow_agm_watch(h, 0, 1);
  glow_agm_drop(hand[i]); hand[i] = h;                 /* (the old one may still play, with its cables in) */
  if (upto(2)) string(upto(ALL), i);                   /* (some have one before they are heard) */
  return i < PLAYERS ? glow_put(stage, i, a) : glow_fx_put(stage, i - PLAYERS, a);
}

static atomic_int stop_it, wild; static atomic_long blocks;
static void *audio(void *u)
{
  static float l[128], r[128]; (void)u;
  while (!atomic_load(&stop_it)) {
    glow_render(stage, l, r, 128, 0);
    for (int i = 0; i < 128; i++) if (!(fabsf(l[i]) <= 1.01f) || !(fabsf(r[i]) <= 1.01f)) atomic_store(&wild, 1);
    atomic_fetch_add(&blocks, 1);
  }
  return 0;
}
static void nap(void) { struct timespec w = { 0, 300000 }; glow_pump(stage); nanosleep(&w, 0); }
static void wait_for(long n) { long to = atomic_load(&blocks) + n; while (atomic_load(&blocks) < to) nap(); }
static int lost, lanes_bad, broke; static long looked, moved, rests, back;
static void look(int i)                                /* one module, any time */
{
  float v[AGM_VIEW];
  for (int n = 0; n < 2; n++) { float x = glow_lane_at(stage, GLOW_LANE_OF(seat_of(i), n)); if (!(x >= -1 && x <= 1)) lanes_bad++; }
  if (!hand[i] || !plays(i)) return;
  glow_agm_view(hand[i], v); looked++; broke += v[2] != 0 || glow_agm_failed(hand[i]) != 0;
  moved += v[1] >= 1 && v[0] != glow_agm_knob_at(hand[i], R_A);
}
static void rest(void)                                 /* every cable out: all as the hands left it */
{
  for (int i = 0; i < ALL; i++) if (hand[i]) for (int c = 0; c < GLOW_AGM_CABLES; c++) glow_agm_uncable(hand[i], c);
  for (int p = 0; p < GLOW_FX_PLACES; p++) glow_set(stage, GS_FX_OFF, p, 0);
  wait_for(400); rests++;                              /* (over a second of sound) */
  for (int i = 0; i < ALL; i++) {
    if (empty(i)) for (int n = 0; n < GLOW_SOCKETS; n++) if (glow_lane_at(stage, GLOW_LANE_OF(seat_of(i), n)) != 0) { lanes_bad++; printf("seat %d is empty, and its lane %d says %g\n", seat_of(i), n, glow_lane_at(stage, GLOW_LANE_OF(seat_of(i), n))); }
    if (i < PLAYERS || !hand[i] || !plays(i)) continue;  /* (an instrument that rests is not asked for anything) */
    float v[AGM_VIEW]; glow_agm_view(hand[i], v);
    for (int k = 0; k < 2; k++) if (v[k] != glow_agm_knob_at(hand[i], k)) { if (lost++ < 10) printf("place %d: knob %d is at %.9g, the hand left it at %.9g\n", i - PLAYERS, k, v[k], glow_agm_knob_at(hand[i], k)); } else back++;
  }
}
/* before the second thread: two cables into one knob, the second in a lower socket and for one block only, with every depth, so that
   some time the two add up to nothing in that block; both pulled, the knob has to be back */
static int cancel(void)
{
  static float l[32], r[32]; char why[200]; float v[AGM_VIEW]; int off = 0; glow_agm *h[2];
  glow_config cfg = { 48000, 0, 0 }; stage = glow_open(&cfg); if (!stage) return 1;
  for (int i = 0; i < 2; i++) {                        /* (the first says 1 all the time) */
    const float K[R_N] = { i ? 0.5f : 0, 110, 0 }; glow_agm_sound s = { "Link", K, { -1, -1, -1 }, { 0, 0, 0 }, 1, { 0, 0 } };
    glow_sound *a = glow_agm_prepare_effect(&FXK, &s, 0, 48000, &h[i], 0, why, sizeof why);
    if (!a) { printf("not made: %s\n", why); return 1; }
    glow_agm_sit(h[i], glow_lanes_of(stage), GLOW_SEAT_PLACE + i); glow_agm_watch(h[i], 0, 1); glow_fx_put(stage, i, a);
  }
#define GO(n) for (int b = 0; b < (n); b++) glow_render(stage, l, r, 32, 0)
  const int lane = GLOW_LANE_OF(GLOW_SEAT_PLACE, 0); GO(300);
  for (int i = 0; i <= 400; i++) {
    glow_agm_cable(h[1], 5, lane, R_B, 0.1f); GO(200);
    glow_agm_cable(h[1], 0, lane, R_B, -0.79f - 0.02f * (float)i / 400); GO(1);
    glow_agm_uncable(h[1], 0); glow_agm_uncable(h[1], 5); GO(300);
    glow_agm_view(h[1], v); if (v[R_B] != 110) { if (!off++) printf("both cables out, and the knob is at %.3f: the hand left it at 110\n", v[R_B]); }
    glow_agm_cable(h[1], 0, lane, R_A, 0.1f); GO(1); glow_agm_uncable(h[1], 0); glow_agm_knob(h[1], R_B, 110); GO(300);   /* (the lower socket is another knob's again) */
  }
#undef GO
  glow_close(stage); glow_agm_drop(h[0]); glow_agm_drop(h[1]); return off;
}
int main(int argc, char **argv)
{
  if (cancel()) { printf("FAIL a knob that two cables moved is not back\n"); return 1; }
  double secs = argc > 1 ? atof(argv[1]) : 20, next = 1, now = 0; long puts_ = 0, no = 0, clears = 0, steps = 0;
  glow_config cfg = { 48000, 0, 0 }; stage = glow_open(&cfg); if (!stage) return 1;
  for (int t = 0; t < PLAYERS; t++) { glow_set(stage, GS_LEVEL, t, 0.25f); put_in(t); glow_set(stage, GS_SOUND, t, (float)(glow_names_of(stage)->g_builtin_count() + t)); }
  pthread_t t; pthread_create(&t, 0, audio, 0);
  struct timespec a, b; clock_gettime(CLOCK_MONOTONIC, &a);
  do {
    int i = upto(ALL), j = upto(ALL);
    switch (upto(14)) {
    case 0: case 1: if (put_in(i)) puts_++; else no++; break;
    case 2: if (i < PLAYERS ? glow_clear(stage, i) : glow_fx_clear(stage, i - PLAYERS)) clears++; else no++; break;   /* (its hand is kept: a screen may still hold it) */
    case 3: case 4: case 5: string(j, i); break;
    case 6: string(i, j); string(j, i); rounds++; break;                 /* the two drive each other */
    case 7: string(i, i); break;                                          /* and one itself */
    case 8: if (hand[i]) (void)glow_agm_cable(hand[i], upto(GLOW_AGM_CABLES), GLOW_LANE_PLAYER + upto(GLOW_LANE_END - GLOW_LANE_PLAYER), upto(R_N), 0.5f); break;
    case 9: if (hand[i]) glow_agm_uncable(hand[i], upto(GLOW_AGM_CABLES)); break;
    case 10: if (hand[i]) { int k = upto(2); glow_agm_knob(hand[i], k, k ? 1 + (float)upto(999) : (float)upto(101) / 100); } break;
    case 11: glow_set(stage, GS_FX_OFF, upto(GLOW_FX_PLACES), (float)upto(2)); break;
    case 12: glow_midi(stage, GLOW_PORT_SCREEN, 0, 1, 0x90 + upto(4), 50 + upto(20), upto(2) ? 100 : 0); if (!upto(4)) glow_view(stage, upto(PLAYERS)); break;
    default: nap();
    }
    look(j); steps++;
    clock_gettime(CLOCK_MONOTONIC, &b); now = (double)(b.tv_sec - a.tv_sec) + (double)(b.tv_nsec - a.tv_nsec) * 1e-9;
    if (now > next) { rest(); clock_gettime(CLOCK_MONOTONIC, &b); now = (double)(b.tv_sec - a.tv_sec) + (double)(b.tv_nsec - a.tv_nsec) * 1e-9; next = now + 1; }
  } while (now < secs);
  rest();
  atomic_store(&stop_it, 1); pthread_join(t, 0);
  glow_close(stage); for (int i = 0; i < ALL; i++) glow_agm_drop(hand[i]);
  printf("steps %ld, put %ld, cleared %ld, refused (queue full) %ld, cables %ld, pairs %ld, looked at %ld and %ld of them moved, audio blocks %ld\n", steps, puts_, clears, no, strung, rounds, looked, moved, atomic_load(&blocks));
  printf("all cables pulled %ld times: %ld knobs back where the hand left them, %d not; lanes out of range or left over %d, knobs out of range or failed %d, wild samples %s\n", rests, back, lost, lanes_bad, broke, atomic_load(&wild) ? "YES" : "no");
  return atomic_load(&wild) || lost || lanes_bad || broke || !moved || !back;
}
