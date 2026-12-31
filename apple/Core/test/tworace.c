/* GlowCore's tests - a player's two sounds (AG_TWO, glue.h GS_TWO) with two threads, as in the app: the audio thread renders
 * without a pause while the screens' thread flips, changes, exchanges and takes out both sounds of all four players, with notes,
 * strummed chords, arps, punch-ins, a loop and cables going on. (two_test.c does its flips on one thread, with built-in sounds.)
 * Now and then every finger leaves: nothing may be left sounding or held. Then, still with two threads, for modules that count
 * their notes: a note, a strummed chord and an arp stay with the sound they began in through a flip, a sound that is exchanged or
 * taken out while its note is held takes nothing with it, and every kind of sound is heard in either place.
 * First, on one thread: a bass note held while its player goes to a letter with another bass sound ends with its finger.
 * For chainrace.sh (tsan or asan). Makes no sound.
 *   tworace [seconds, 20 unless said]
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#if !defined _DEFAULT_SOURCE && !defined __APPLE__
#define _DEFAULT_SOURCE   /* (clock_gettime and nanosleep, on Linux) */
#endif
#include "glow_build.h"
#include "glow_agm.h"
#include "ag_play.h"
#include "ag_bank.h"
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---- an instrument that counts: the notes begun and the notes held of every copy there ever was, by the copy's number ---- */
enum { R_A, R_B, R_ID, R_N };
#define IDS 65536
static atomic_int begun[IDS], holds_[IDS], bad;
static const glow_agm_row ROWS[R_N] = { { 0.5f, 0, 1, 0, 0 }, { 30, 1, 1000, 1, 0 }, { 0, 0, IDS - 1, 0, 1 } };
typedef struct { float knob[R_N], ph; int held; } count_t;
static size_t c_size(float rate, const agm_files *f) { (void)rate; (void)f; return sizeof(count_t); }
static int c_open(void *me, float rate, const agm_files *f) { (void)me; (void)rate; (void)f; return 1; }
static void c_say(void *me, const agm_event *e)
{
  count_t *p = (count_t *)me; const int id = (int)p->knob[R_ID];
  if (e->what == AGM_NOTE_ON) { p->held++; atomic_fetch_add(&begun[id], 1); atomic_store(&holds_[id], p->held); }
  if (e->what == AGM_NOTE_OFF) { if (p->held > 0) p->held--; else atomic_store(&bad, 1); atomic_store(&holds_[id], p->held); }
  if (e->what == AGM_QUIET) { p->held = 0; atomic_store(&holds_[id], 0); }
  if (e->what == AGM_KNOB && e->index >= 0 && e->index < R_N) p->knob[e->index] = e->v;
}
static void c_play(void *me, const agm_io *io)
{
  count_t *p = (count_t *)me;
  for (int i = 0; i < io->frames; i++) { p->ph += 220.0f / 48000; p->ph -= floorf(p->ph); io->out[0][i] = io->out[1][i] = p->held ? 0.1f * (0.3f + p->knob[R_A]) * sinf(6.2831853f * p->ph) : 0; }
  io->control[0] = 1 - 2 * p->knob[R_A];
}
static const agm_module COUNT = { sizeof(agm_module), AGM_ABI, "test.count", c_size, c_open, 0, c_say, c_play, 0, 0, 0 };
static const glow_agm_kind KIND = { &COUNT, ROWS, R_N, 0, 1, 1 };

/* ---- the slots: MODS of them with that instrument, then samples (every other one plays one note at a time) ---- */
enum { MODS = 5, SAMPLED = 4, SLOTS_ = MODS + SAMPLED, BASS = 10, PAD = 21, KIT = 28, PUNCH = 1000 };
static glow *stage; static glow_agm *hand[MODS]; static int id_of[MODS], last_id, own;
static uint32_t rnd = 7; static int upto(int n) { rnd = rnd * 1664525u + 1013904223u; return (int)((rnd >> 12) % (uint32_t)n); }
static int module_in(int k)
{
  char why[200]; const float K[R_N] = { (float)upto(101) / 100, 30, (float)(++last_id) }; glow_agm *h = 0;
  if (last_id >= IDS) { printf("too many copies for one run\n"); exit(2); }
  glow_agm_sound s = { "Count", K, { -1, -1, -1 }, { 0, 0, 0 }, 1, { 0, 0 } };
  glow_sound *a = glow_agm_prepare(&KIND, &s, 0, 48000, &h, 0, why, sizeof why);
  if (!a) { printf("not made: %s\n", why); return 0; }
  glow_agm_sit(h, glow_lanes_of(stage), k);
  atomic_store(&begun[last_id], 0); atomic_store(&holds_[last_id], 0);   /* (it was played once, to measure how loud it is) */
  glow_agm_drop(hand[k]); hand[k] = h; id_of[k] = last_id;
  return glow_put(stage, k, a);
}
static int sample_in(int k)
{
  agb_sound b; agb_zone z; memset(&b, 0, sizeof b); memset(&z, 0, sizeof z);
  strcpy(b.name, "SINE"); b.mono = k & 1; b.nzones = 1; b.cut = 132; b.a = 0.002f; b.d = 1; b.s = 1; b.r = 0.1f; b.gain = 1;
  z.hikey = 127; z.root = 60; z.hivel = 127;
  glow_sound *s = glow_sound_new((const uint8_t *)&b, (const uint8_t *)&z, 1, 1); if (!s) return 0;
  int16_t *p = glow_sound_sample(s, 0, 4800, 1, 48000, 0, 4800); if (!p) return 0;
  for (int i = 0; i < 4800; i++) p[i] = (int16_t)(8000 * sinf(6.2831853f * (float)i / 160));
  return glow_put(stage, k, s);
}
static int slot_in(int k) { return k < MODS ? module_in(k) : sample_in(k); }
static int any_sound(void) { static const int B[] = { 0, BASS, PAD, KIT, PUNCH, BASS }; const int i = upto(6 + 2 * SLOTS_); return i < 6 ? B[i] : own + (i - 6) % SLOTS_; }

/* ---- the audio thread ---- */
static atomic_int stop_it, wild; static atomic_long blocks; static _Atomic float peak;
static void *audio(void *u)
{
  static float l[128], r[128]; (void)u;
  while (!atomic_load(&stop_it)) {
    glow_render(stage, l, r, 128, 0);
    float m = 0;
    for (int i = 0; i < 128; i++) { const float a = fabsf(l[i]), b = fabsf(r[i]); if (!(a <= 1.01f) || !(b <= 1.01f)) atomic_store(&wild, 1); if (a > m) m = a; if (b > m) m = b; }
    if (m > atomic_load(&peak)) atomic_store(&peak, m);
    atomic_fetch_add(&blocks, 1);
  }
  return 0;
}
static void wait_for(long n) { const long to = atomic_load(&blocks) + n; struct timespec w = { 0, 200000 }; while (atomic_load(&blocks) < to) { glow_pump(stage); nanosleep(&w, 0); } }
static float loud(long n) { wait_for(2); atomic_store(&peak, 0); wait_for(n); return atomic_load(&peak); }

/* ---- the fingers: one a channel, all on the screens' port, so that they and the settings keep their order ---- */
static int down[16];
static void on(int t, int ch, int note) { glow_post(stage, GLOW_PORT_SCREEN, 0, PE_SELECT, t, 0); glow_midi(stage, GLOW_PORT_SCREEN, 0, 1, 0x90 | ch, note, 100); down[ch] = note; }
static void off(int ch) { if (down[ch]) glow_midi(stage, GLOW_PORT_SCREEN, 0, 1, 0x80 | ch, down[ch], 64); down[ch] = 0; }
static void all_leave(void)
{
  for (int t = 0; t < 4; t++) { glow_set(stage, GS_ARP_LATCH, t, 0); glow_set(stage, GS_ARP_ON, t, 0); glow_set(stage, GS_CH_ON, t, 0); glow_post(stage, GLOW_PORT_SCREEN, 0, PE_RING, t, 0); }
  glow_post(stage, GLOW_PORT_SCREEN, 0, PE_SUSTAIN, 0, 0); glow_post(stage, GLOW_PORT_SCREEN, 0, PE_TRANSPORT, 0, 0);
  for (int c = 0; c < 16; c++) off(c);
  for (int k = 0; k < MODS; k++) if (hand[k]) for (int c = 0; c < GLOW_AGM_CABLES; c++) glow_agm_uncable(hand[k], c);
}
static int fails; static long checks;
#define OK(c, ...) do { checks++; if (!(c)) { if (fails++ < 20) { printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } } } while (0)
static void put_sound(int t, int two, int s) { glow_set(stage, two ? GS_TWO_SOUND : GS_SOUND, t, (float)s); glow_post(stage, GLOW_PORT_SCREEN, 0, PE_TRACK_OFF, t | two << 2, 0); }
#define N_(k) atomic_load(&begun[id_of[k]])
#define H_(k) atomic_load(&holds_[id_of[k]])
static void rest(void)
{
  all_leave(); wait_for(4500);                             /* (twelve seconds of sound) */
  const float q = loud(300);
  OK(q < 1e-4f, "every finger left, and something sounds: %g", q);
  for (int k = 0; k < MODS; k++) if (glow_slot(stage, k) == GLOW_SLOT_PLAYS) OK(H_(k) == 0, "every finger left, and the module in slot %d holds %d notes", k, H_(k));
}
static void stays(void)                                    /* who plays what, one player at a time */
{
  const int t = upto(4), A = upto(MODS), B = (A + 1 + upto(MODS - 1)) % MODS;
  for (int k = 0; k < SLOTS_; k++) if (glow_slot(stage, k) != GLOW_SLOT_PLAYS) slot_in(k);
  glow_set(stage, GS_MUTE, t, 0); glow_set(stage, GS_LEVEL, t, 0.8f); glow_set(stage, GS_TWO_LEVEL, t, 0.8f);
  for (int u = 0; u < 4; u++) if (u != t) { put_sound(u, 0, 0); put_sound(u, 1, -1); }
  put_sound(t, 0, own + A); put_sound(t, 1, own + B); glow_set(stage, GS_TWO, t, 0); wait_for(20);
  glow_post(stage, GLOW_PORT_SCREEN, 0, PE_SELECT, t, 0); wait_for(20);   /* (a note in the same block as this would still be the last player's) */
  int a = N_(A), b = N_(B);
  on(t, 1, 60); glow_set(stage, GS_TWO, t, 1); on(t, 2, 64); wait_for(20);
  OK(N_(A) == a + 1 && N_(B) == b + 1 && H_(A) == 1 && H_(B) == 1, "a note in each: began %d and %d, held %d and %d", N_(A) - a, N_(B) - b, H_(A), H_(B));
  off(1); wait_for(20); OK(H_(A) == 0 && H_(B) == 1, "the first let go: held %d and %d", H_(A), H_(B));
  glow_set(stage, GS_TWO, t, 0); on(t, 1, 60); wait_for(20);
  if (upto(2)) glow_clear(stage, B); else slot_in(B);      /* the second goes while its note is held */
  wait_for(20); OK(H_(A) == 1, "the second went: the first holds %d", H_(A));
  float q = loud(60); OK(q > 1e-3f, "and is heard: %g", q);
  off(2); off(1); wait_for(20); OK(H_(A) == 0, "all let go: the first holds %d", H_(A));
  slot_in(B); wait_for(20); b = N_(B); OK(H_(B) == 0, "the new one holds nothing: %d", H_(B));
  /* a strummed chord, flipped before its later notes */
  glow_set(stage, GS_CH_ON, t, 1); glow_set(stage, GS_CH_STRUM, t, 100); a = N_(A);
  on(t, 1, 60); wait_for(2); glow_set(stage, GS_TWO, t, 1); wait_for(500);
  OK(N_(A) >= a + 3 && N_(B) == b, "a strummed chord stays: began %d and %d", N_(A) - a, N_(B) - b);
  off(1); wait_for(20); OK(H_(A) == 0 && H_(B) == 0, "and lets go: held %d and %d", H_(A), H_(B));
  /* an arp, flipped while it goes; and one in each at once */
  glow_set(stage, GS_ARP_ON, t, 1); glow_set(stage, GS_TWO, t, 0); on(t, 1, 60); wait_for(200); a = N_(A); b = N_(B);
  glow_set(stage, GS_TWO, t, 1); wait_for(1200); OK(N_(A) > a && N_(B) == b, "an arp stays: began %d and %d", N_(A) - a, N_(B) - b);
  off(1); wait_for(400); a = N_(A); on(t, 2, 62); wait_for(1200); OK(N_(A) == a && N_(B) > b, "the next is the other's: began %d and %d", N_(A) - a, N_(B) - b);
  off(2); wait_for(800); OK(H_(A) == 0 && H_(B) == 0, "and nothing is held: %d and %d", H_(A), H_(B));
  /* a latched arp goes on in the first sound when the second is taken out: the note it is at ends when a second one comes again */
  glow_set(stage, GS_ARP_LATCH, t, 1); on(t, 2, 62); off(2); wait_for(400); put_sound(t, 1, -1); a = N_(A); wait_for(800);
  OK(N_(A) > a, "a latched arp goes on in the first sound: began %d", N_(A) - a);
  for (int i = 0; i < 2000 && !H_(A); i++) wait_for(1);
  put_sound(t, 1, own + B); glow_set(stage, GS_ARP_LATCH, t, 0); wait_for(800);
  OK(H_(A) == 0 && H_(B) == 0, "a latched arp whose second sound went and came is held: %d and %d", H_(A), H_(B));
  glow_set(stage, GS_ARP_ON, t, 0); glow_set(stage, GS_CH_ON, t, 0);
  /* every kind of sound is heard in either place */
  const int S[] = { 0, BASS, PAD, KIT, own + MODS, own + MODS + 1, own + A };
  for (int i = 0; i < 7; i++) {
    const int two = upto(2); put_sound(t, two, S[i]); put_sound(t, !two, two ? 0 : upto(2) ? -1 : BASS); glow_set(stage, GS_TWO, t, (float)two); wait_for(20);
    on(t, 3, S[i] == KIT ? 36 : 57); q = loud(120); OK(q > 1e-3f, "sound %d in place %d is not heard: %g", S[i], two, q); off(3); wait_for(20);
  }
  wait_for(3000);
}

static void letter_bass(void)                              /* (two sounds of one note at a time, a finger in each) */
{
  static float l[128], r[128]; glow_config cfg = { 48000, 0, 0 }; glow *g = glow_open(&cfg); if (!g) return;
  static const struct { int blocks, what, x; } DO[] = { { 100, 0x91, 40 }, { 100, 0, 1 }, { 100, 0x92, 47 }, { 100, 0x82, 47 }, { 4000, 0x81, 40 } };
  float m = 0;
  glow_set(g, GS_SPACE, 0, 0); glow_set(g, GS_SOUND, 0, BASS); glow_set(g, GS_LOOPS_FULL, 0, 1); glow_set(g, GS_LOOPS_LETTERS, 0, 1); glow_set(g, GS_JAM_PART, 1 << 7, BASS + 1);
  for (int b = 0; b < 20; b++) glow_render(g, l, r, 128, 0);
  for (int i = 0; i < 5; i++) {
    if (DO[i].what) glow_midi(g, GLOW_PORT_SCREEN, 0, 1, DO[i].what, DO[i].x, 100); else glow_post(g, GLOW_PORT_SCREEN, 0, PE_QUEUE, 0, DO[i].x);
    for (int b = 0; b < DO[i].blocks; b++) { glow_render(g, l, r, 128, 0); if (i == 4 && b >= 3900) for (int k = 0; k < 128; k++) if (fabsf(l[k]) > m) m = fabsf(l[k]); }
  }
  OK(glow_names_of(g)->g_sound_mono(BASS) && glow_names_of(g)->g_sound_mono(BASS + 1), "sounds %d and %d play one note at a time", BASS, BASS + 1);
  OK(m < 1e-4f, "a bass note held into another letter rings on: %g", m);
  glow_close(g);
}

int main(int argc, char **argv)
{
  double secs = argc > 1 ? atof(argv[1]) : 20, now = 0, next = 1; long steps = 0, flips = 0, swaps = 0, gone = 0, notes = 0, cables = 0, rests = 0;
  letter_bass();
  glow_config cfg = { 48000, 0, 0 }; stage = glow_open(&cfg); if (!stage) return 1;
  own = glow_names_of(stage)->g_builtin_count();
  glow_set(stage, GS_SPACE, 0, 0); glow_set(stage, GS_VOLUME, 0, 0.5f); glow_set(stage, GS_CLICK, 0, 3); glow_set(stage, GS_TEMPO, 0, 200);
  for (int k = 0; k < SLOTS_; k++) slot_in(k);
  for (int t = 0; t < 4; t++) { glow_set(stage, GS_SOUND, t, (float)any_sound()); glow_set(stage, GS_TWO_SOUND, t, (float)any_sound()); }
  static const glow_note LOOP[2] = { { 0, 40, 48, 100, 0, 0 }, { 96, 40, 55, 100, 0, 0 } };
  glow_loop_put(stage, 1, 0, 1, LOOP, 2, 0);
  pthread_t th; pthread_create(&th, 0, audio, 0);
  struct timespec a, b; clock_gettime(CLOCK_MONOTONIC, &a);
  do {
    const int t = upto(4), k = upto(SLOTS_), c = 1 + upto(15);
    switch (upto(20)) {
    case 0: case 1: case 2: glow_set(stage, GS_TWO, t, (float)upto(2)); flips++; break;
    case 3: put_sound(t, upto(2), any_sound()); swaps++; break;
    case 4: put_sound(t, 1, own + k); swaps++; break;
    case 5: put_sound(t, 1, -1); break;
    case 6: if (slot_in(k)) swaps++; break;
    case 7: if (upto(2) && glow_clear(stage, k)) gone++; break;
    case 8: glow_set(stage, GS_CH_ON, t, (float)upto(2)); glow_set(stage, GS_CH_STRUM, t, (float)upto(200) - 100); break;
    case 9: glow_set(stage, GS_ARP_ON, t, (float)upto(2)); glow_set(stage, GS_ARP_LATCH, t, (float)(upto(4) == 0)); break;
    case 10: glow_post(stage, GLOW_PORT_SCREEN, 0, PE_STYLE, t, upto(2) ? AGQ_MORE : AGQ_DOM7); break;
    case 11: glow_post(stage, GLOW_PORT_SCREEN, 0, PE_SUSTAIN, upto(2), 0); break;
    case 12: glow_post(stage, GLOW_PORT_SCREEN, 0, PE_TRANSPORT, upto(2), 0); break;
    case 13: if (k < MODS && hand[k]) cables += glow_agm_cable(hand[k], upto(GLOW_AGM_CABLES), upto(2) ? GLOW_LANE_OF(upto(MODS), 0) : GLOW_LANE_PLAYER + upto(GLOW_LANE_END - GLOW_LANE_PLAYER), upto(2), (float)upto(200) / 100 - 1); break;
    case 14: if (k < MODS && hand[k]) glow_agm_uncable(hand[k], upto(GLOW_AGM_CABLES)); (void)glow_get(stage, GS_TWO_SOUND, t); break;
    case 15: glow_set(stage, upto(2) ? GS_TWO_MACRO : GS_MACRO, t | upto(3) << 2, (float)upto(100) / 100); glow_set(stage, upto(2) ? GS_TWO_PAN : GS_TWO_LEVEL, t, (float)upto(100) / 100); break;
    case 16: { struct timespec w = { 0, 300000 }; glow_pump(stage); nanosleep(&w, 0); break; }
    default: if (down[c]) off(c); else { on(t, c, 36 + upto(40)); notes++; }
    }
    steps++; if (!(steps & 7)) { struct timespec w = { 0, 100000 }; glow_pump(stage); nanosleep(&w, 0); }
    clock_gettime(CLOCK_MONOTONIC, &b); now = (double)(b.tv_sec - a.tv_sec) + (double)(b.tv_nsec - a.tv_nsec) * 1e-9;
    if (now > next || now >= secs) { rest(); stays(); rests++; clock_gettime(CLOCK_MONOTONIC, &b); next = (double)(b.tv_sec - a.tv_sec) + (double)(b.tv_nsec - a.tv_nsec) * 1e-9 + 1; }
  } while (now < secs);
  atomic_store(&stop_it, 1); pthread_join(th, 0);
  glow_close(stage); for (int k = 0; k < MODS; k++) glow_agm_drop(hand[k]);
  OK(!atomic_load(&wild), "a sample out of range"); OK(!atomic_load(&bad), "a module was told to let go of a note it had not");
  printf("steps %ld, flips %ld, sounds exchanged %ld, taken out %ld, notes %ld, cables %ld, audio blocks %ld\n", steps, flips, swaps, gone, notes, cables, atomic_load(&blocks));
  printf("every finger left %ld times, %ld checks: %d failed\n", rests, checks, fails);
  return fails != 0;
}
