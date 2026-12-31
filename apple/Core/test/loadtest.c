/* How much can play at once: what each module costs in the whole engine, and what full songs cost, in percent of the time a block
 * of 128 frames lasts. For load.sh. The numbers are those of the computer it runs on; between two computers only the relations
 * hold. "worst" is the slowest block but for the slowest 1 in 200 (what else the computer did). Makes no sound.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky) */
#if !defined _DEFAULT_SOURCE && !defined __APPLE__
#define _DEFAULT_SOURCE
#endif
#include "loadtest.h"
#include "ag_play.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#if defined __x86_64__ || defined _M_X64
#include <immintrin.h>
#endif
#define BLOCK 128
#define MOST 6000
extern load_kind *(*const LOAD_KINDS[])(void);            /* (kinds.c, written by load.sh; 0: the end) */
static load_kind *kinds[256]; static int nkinds;
static double took[MOST];
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }
static int up(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return (x > y) - (x < y); }
typedef struct { double mean, worst; } cost;
static float L[BLOCK], R[BLOCK]; static double top;
static void run(glow *g, int blocks) { for (int i = 0; i < blocks; i++) { glow_render(g, L, R, BLOCK, 0); for (int k = 0; k < BLOCK; k++) if (fabsf(L[k]) > top) top = fabsf(L[k]); } }
static cost timed(glow *g, double secs)
{
  int n = (int)(secs * 48000 / BLOCK); if (n > MOST) n = MOST;
  double sum = 0; top = 0;
  for (int i = 0; i < n; i++) { double t = now(); glow_render(g, L, R, BLOCK, 0); took[i] = now() - t; sum += took[i]; for (int k = 0; k < BLOCK; k++) if (fabsf(L[k]) > top) top = fabsf(L[k]); }
  qsort(took, (size_t)n, sizeof *took, up);
  const double block = BLOCK / 48000.0;
  return (cost){ 100 * sum / n / block, 100 * took[n - 1 - n / 200] / block };
}
static void say(glow *g, int st, int a, int b) { glow_midi(g, GLOW_PORT_SCREEN, 0, 1, st, a, b); }
static void pick(glow *g, int t) { glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, t, 0); glow_view(g, t); run(g, 10); }
static size_t bytes;                                      /* of the copies made since the last stage */
static glow *stage(void)
{
  glow_config cfg = { 48000, 0, 0 }; glow *g = glow_open(&cfg); if (!g) { puts("no memory"); exit(1); }
  /* (as Atelier has it: GlowHost.swift) */
  glow_set(g, GS_VOICE_SPARE, 0, 4); glow_set(g, GS_PRESS, 0, 1); glow_set(g, GS_HEADROOM, 0, 1); glow_set(g, GS_FX_LINE, 0, 1); glow_set(g, GS_ROOM_DENSE, 0, 1);
  run(g, 40); bytes = 0; return g;
}
static glow_agm *hands[64]; static int nhands;
static void done(glow *g) { glow_close(g); while (nhands) glow_agm_drop(hands[--nhands]); }
static glow_sound *make(const load_kind *k, int sound, int fx)
{
  char why[200]; glow_agm *h = 0; glow_tropic_made made; glow_agm_sound s = { k->name[sound], k->knobs + (size_t)sound * k->wide, { -1, -1, -1 }, { 0, 0, 0 }, 1, { 0, 0 } };
  glow_sound *a = (fx ? glow_agm_prepare_effect : glow_agm_prepare)(&k->kind, &s, 0, 48000, &h, &made, why, sizeof why);
  if (!a) { printf("%s, \"%s\": %s\n", k->id, k->name[sound], why); exit(1); }
  hands[nhands++] = h; bytes += made.bytes; return a;
}
static void seat(glow *g, int t, const load_kind *k, int sound)   /* (an effect that takes notes, too: it is then played) */
{
  if (!glow_put(g, t, make(k, sound, k->kind.sound_in && k->kind.sound_out))) { puts("a slot refused it"); exit(1); }
  glow_set(g, GS_SOUND, t, (float)(glow_names_of(g)->g_builtin_count() + t)); run(g, 20);
}
static void effect(glow *g, int place, const load_kind *k, int sound) { if (!glow_fx_put(g, place, make(k, sound, 1))) { puts("a place refused it"); exit(1); } run(g, 4); }
/* so many notes held by a player, pressed */
static void hold(glow *g, int t, int notes, int from)
{
  static const int KEYS[] = { 0, 7, 12, 16, 19, 24, 28, 31 };
  pick(g, t);
  for (int i = 0; i < notes; i++) { say(g, 0x91 + i, from + KEYS[i], 100); say(g, 0xD1 + i, 80, 0); }
  run(g, 10);
}
static int is_fx(const load_kind *k) { return k->kind.sound_in && k->kind.sound_out; }
typedef struct { const load_kind *k; int sound; double cost; } dear;
static int by_cost(const void *a, const void *b) { double x = ((const dear *)a)->cost, y = ((const dear *)b)->cost; return (x < y) - (x > y); }
static dear syn[256], fx[256]; static int nsyn, nfx;

/* the usual song: always the same modules, so that two runs can be compared */
static const char *const PLAYS = "atelier.syn.bellows", *const CHAIN[4] = { "atelier.eff.compressor", "atelier.eff.chorus", "atelier.eff.simple-delay", "atelier.eff.room-reverb" };
static dear named(const char *id)
{
  for (int i = 0; i < nkinds; i++) if (!strcmp(kinds[i]->id, id)) return (dear){ kinds[i], 0, 0 };
  printf("%s is not there any more: loadtest.c wants another\n", id); exit(1);
}
static void song(const char *what, int players, int notes, int chain, int all, int usual)
{
  glow *g = stage(); dear d = usual ? named(PLAYS) : syn[0];
  for (int t = 0; t < players; t++) seat(g, t, d.k, d.sound);
  for (int t = 0; t < 5; t++) for (int i = 0; i < (t == 4 ? all : t < players ? chain : 0); i++) { d = usual ? named(CHAIN[i]) : fx[0]; effect(g, 4 * t + i, d.k, d.sound); }
  for (int t = 0; t < players; t++) hold(g, t, notes, 36 + 7 * t);
  run(g, 375); cost c = timed(g, 4);
  int broken = 0; for (int i = 0; i < nhands; i++) broken += glow_agm_failed(hands[i]);
  printf("  %-62s %6.1f %%  worst %6.1f %%, %5.1f MB%s%s\n", what, c.mean, c.worst, (double)bytes / 1048576, top > 0.001 ? "" : "  (SILENT)", broken ? "  (A MODULE FAILED)" : "");
  done(g);
}
int main(void)
{
#if defined __x86_64__ || defined _M_X64
  _mm_setcsr(_mm_getcsr() | 0x8040);                       /* (the smallest numbers are nought, as on the app's audio thread) */
#elif defined __aarch64__
  { unsigned long long f; __asm__ volatile("mrs %0, fpcr" : "=r"(f)); f |= 1ull << 24; __asm__ volatile("msr fpcr, %0" : : "r"(f)); }
#endif
  for (; LOAD_KINDS[nkinds]; nkinds++) kinds[nkinds] = LOAD_KINDS[nkinds]();
  glow *g = stage(); double idle = timed(g, 2).mean; done(g);
  g = stage(); hold(g, 0, 8, 40); double own = timed(g, 2).mean; done(g);
  printf("the engine with nothing playing %.1f %%, with eight notes of a built-in sound %.1f %%\n\n", idle, own);
  printf("each module, its dearest sound (what it adds to the engine; an instrument with eight notes held, an effect with sound\n  going in, and one of its pads held if it has any)\n");
  g = stage(); hold(g, 0, 2, 45); double under = timed(g, 2).mean; done(g);
  for (int i = 0; i < nkinds; i++) {
    const load_kind *k = kinds[i]; int e = is_fx(k); dear most = { k, 0, -1 }; double worst = 0; size_t big = 0;
    if (!e && !k->notes) continue;
    for (int s = 0; s < k->sounds; s++) {
      g = stage();
      if (e && k->notes) { glow_set(g, GS_FX_AIM, 3, 0); seat(g, 3, k, s); hold(g, 3, 1, 36 + s % 16); hold(g, 0, 2, 45); }
      else if (e) { effect(g, 0, k, s); hold(g, 0, 2, 45); } else { seat(g, 0, k, s); hold(g, 0, 8, 40); }
      run(g, 100); cost c = timed(g, 0.7); c.mean -= e ? under : idle;
      if (c.mean > most.cost) { most.sound = s; most.cost = c.mean; } if (c.worst > worst) worst = c.worst;
      if (bytes > big) big = bytes;
      done(g);
    }
    printf("  %-28s %-22s %5.1f %%  worst block of all its sounds %5.1f %%, a copy %6.0f KB\n", k->id, k->name[most.sound], most.cost, worst, (double)big / 1024);
    if (e) fx[nfx++] = most; else syn[nsyn++] = most;
  }
  qsort(syn, (size_t)nsyn, sizeof *syn, by_cost); qsort(fx, (size_t)nfx, sizeof *fx, by_cost);
  printf("\nwhole songs (usual: %s, with compressor, chorus, delay and room; dearest: %s and %s)\n", PLAYS, syn[0].k->id, fx[0].k->id);
  song("one player, 8 notes, two usual effects", 1, 8, 2, 0, 1);
  song("four players, 5 notes each, no effects, usual", 4, 5, 0, 0, 1);
  song("four players, 5 notes each, two effects each, usual", 4, 5, 2, 0, 1);
  song("four players, 5 notes each, all 20 places, usual", 4, 5, 4, 4, 1);
  song("four players, 5 notes each, no effects, dearest", 4, 5, 0, 0, 0);
  song("four players, 5 notes each, two effects each, dearest", 4, 5, 2, 0, 0);
  song("four players, 5 notes each, all 20 places, dearest", 4, 5, 4, 4, 0);
  return 0;
}
