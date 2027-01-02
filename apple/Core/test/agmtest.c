/* GlowCore's tests – modules in the player's slots (glow_agm.c). Built twice:
 *   as it is, round a module made up here that writes down what it is told (and one that goes wrong)
 *   with -DTHE_MODULE, round one of modules/ (gen.h is what modules/kit/check.py --header writes of its JSON): every sound of it
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky). */
#include "glow_agm.h"
#include "glow_engine.h"
#include "ag_play.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define OK(c, ...) do { int ok_ = (c) != 0; if (!ok_ || !quiet_ok) { printf(ok_ ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); } fails += !ok_; } while (0)
static int quiet_ok;
static float L[96000], R[96000];
static double loud, peak, hz;
static void listen(glow *g, int frames)
{
  double s = 0, first = -1, last = -1; int n = 0;
  peak = 0;
  for (int at = 0; at < frames; at += 128) glow_render(g, L + at, R + at, 128, 0);
  for (int i = 0; i < frames; i++) { s += (double)L[i] * L[i]; if (fabs(L[i]) > peak) peak = fabs(L[i]); if (!isfinite(L[i])) peak = 1e9; }
  loud = sqrt(s / frames);
  for (int i = frames / 2; i < frames; i++) if (L[i - 1] < 0 && L[i] >= 0) {
    double at = i - 1 + L[i - 1] / (double)(L[i - 1] - L[i]);
    if (first < 0) first = at; else { last = at; n++; }
  }
  hz = n ? n * 48000.0 / (last - first) : 0;
}
static void say3(glow *g, int st, int a, int b) { glow_midi(g, GLOW_PORT_SCREEN, 0, 1, st, a, b); }
static glow *player(void)
{
  glow_config cfg = { 48000, 0, 0 };
  glow *g = glow_open(&cfg);
  if (g) glow_set(g, GS_SPACE, 0, 0);
  return g;
}
static void pick(glow *g, int track) { glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, track, 0); glow_view(g, track); }   /* who plays */
static void choose(glow *g, int slot) { glow_set(g, GS_SOUND, 0, (float)(glow_names_of(g)->g_builtin_count() + slot)); listen(g, 4736); }

#ifndef THE_MODULE
/* ---- a module that plays a sine for its newest note and writes down what it hears ---- */
enum { K_LEVEL, K_HZ, K_KIND, K_N };
typedef struct { float rate, knob[K_N], ph, bend, env; int id, key, held, max_held, on, off, stray, early, rendered, unfit; float tempo, press, slide; int quiet, name, plays, stops, beats, blocks, root, scale, croot, chord; float beat; } probe;
static probe *newest; static int opened, closed;
static size_t p_size(float rate, const agm_files *f) { (void)rate; (void)f; return sizeof(probe); }
static int p_open(void *me, float rate, const agm_files *f)
{
  probe *p = (probe *)me; size_t n = 1;
  p->rate = rate; newest = p; opened++;
  if (f->get(f->ctx, "none", &n) || n) p->unfit++;
  if ((uintptr_t)me & 63) p->unfit++;
  return 1;
}
static int p_sound(void *me, const char *name) { ((probe *)me)->name = !strcmp(name, "Probe"); return strcmp(name, "Nobody") != 0; }
static void p_say(void *me, const agm_event *e)
{
  probe *p = (probe *)me;
  if (e->at) p->unfit++;
  switch (e->what) {
  case AGM_NOTE_ON: p->on++; p->held++; if (p->held > p->max_held) p->max_held = p->held; p->id = e->id; p->key = e->index; p->bend = p->press = p->slide = 0; p->env = 1; break;
  case AGM_NOTE_OFF: p->off++; p->held--; if (e->id == p->id) { p->id = 0; p->env = 0; } break;
  case AGM_BEND: if (e->id == p->id) p->bend = e->v; else p->stray++; break;
  case AGM_PRESS: if (e->id == p->id) p->press = e->v; else p->stray++; break;
  case AGM_SLIDE: if (e->id == p->id) p->slide = e->v; else p->stray++; break;
  case AGM_KNOB: p->knob[e->index] = e->v; if (!p->rendered) p->early |= 1 << e->index; break;
  case AGM_TEMPO: p->tempo = e->v; break;
  case AGM_PLAY: p->plays++; p->blocks = p->beats = 0; break;
  case AGM_STOP: p->stops++; break;
  case AGM_BEAT: p->beats++; p->beat = e->v; break;
  case AGM_KEY: p->root = e->index; p->scale = e->id; break;
  case AGM_CHORD: p->croot = e->index; p->chord = e->id; break;
  case AGM_QUIET: p->quiet++; p->env = 0; break;
  default: break;
  }
}
static void p_render(void *me, const agm_io *io)
{
  probe *p = (probe *)me;
  if (!p->rendered && p->early != (1 << K_N) - 1) p->unfit++;                       /* (every knob before the first block) */
  if (io->frames % AGM_STEP || io->frames < AGM_STEP || io->frames > AGM_BLOCK || io->in[1][io->frames - 1] != 0) p->unfit++;
  p->rendered++; p->blocks++;
  float w = 440 * powf(2, ((float)p->key + p->bend - 69) / 12) / p->rate;
  for (int i = 0; i < io->frames; i++) {
    io->out[0][i] = io->out[1][i] = p->env * p->knob[K_LEVEL] * 0.2f * sinf(6.2831853f * p->ph); p->ph += w; p->ph -= floorf(p->ph);
    io->out[2][i] = io->out[3][i] = 9;                                              /* (a second output: heard by nobody) */
  }
  if (p->knob[K_KIND] == 2) io->out[0][3] = NAN;
  io->control[0] = 1;
  if (io->light) io->light[24] = p->env;
  if (io->view) io->view[127] = 0.5f;
}
static void p_close(void *me) { (void)me; closed++; }
static const agm_module PROBE = { sizeof(agm_module), AGM_ABI, "test.probe", p_size, p_open, p_sound, p_say, p_render, p_close, 0, 0 };
static const glow_agm_row ROWS[K_N] = { { 0.5f, 0, 1, 0, 0 }, { 1000, 10, 100000, 1, 0 }, { 0, 0, 3, 0, 1 } };
/* ---- an effect: while a note is held it makes the sound K_LEVEL times as loud, else it leaves it alone; K_KIND 1: an echo of its own, 3: as if a note were always held ---- */
typedef struct { int held, n; float level, kind, line[4800]; } bend_t;
static bend_t *newest_fx;
static size_t f_size(float rate, const agm_files *f) { (void)rate; (void)f; return sizeof(bend_t); }
static int f_open(void *me, float rate, const agm_files *f) { (void)rate; (void)f; newest_fx = (bend_t *)me; return 1; }
static void f_say(void *me, const agm_event *e)
{
  bend_t *p = (bend_t *)me;
  if (e->what == AGM_NOTE_ON) p->held++;
  if (e->what == AGM_NOTE_OFF) p->held--;
  if (e->what == AGM_KNOB && e->index == K_LEVEL) p->level = e->v;
  if (e->what == AGM_KNOB && e->index == K_KIND) p->kind = e->v;
}
static void f_render(void *me, const agm_io *io)
{
  bend_t *p = (bend_t *)me;
  for (int i = 0; i < io->frames; i++) {
    float g = p->held || p->kind == 3 ? p->level : 1, back = p->line[p->n];
    p->line[p->n] = io->in[0][i]; p->n = (p->n + 1) % 4800;
    for (int c = 0; c < 2; c++) { io->out[c][i] = g == 1 ? io->in[c][i] : io->in[c][i] * g; if (p->kind == 1) io->out[c][i] += back; }
    if (p->kind == 2) io->out[0][i] = NAN;
  }
}
static const agm_module BENDER = { sizeof(agm_module), AGM_ABI, "test.bender", f_size, f_open, 0, f_say, f_render, 0, 0, 0 };
static const glow_agm_kind BKIND = { &BENDER, ROWS, K_N, 1, 1, 0 };
static float WL[96000], WR[96000];
static void at_track(glow *g, int t, int st, int a, int b) { glow_set(g, GS_CH_ON, t, 0); glow_midi(g, GLOW_PORT_SCREEN, 0, 1, st, a, b); }
/* player 1 plays a built-in sound with its echo and room; the effect is on track 4. what: 0 no effect there, 1 idle, 2 held, 3 held and muted, 4 held, and a second one like it held on track 3 */
static glow_agm *fx_scene(int what, int aim, float level, float kind, int other)
{
  char why[200]; glow_agm *h = 0; glow_config cfg = { 48000, 0, 0 }; glow *g = glow_open(&cfg);
  const float K[K_N] = { level, 1000, kind }; glow_agm_sound s = { "Bender", K, { -1, -1, -1 }, { 0, 0, 0 }, 1, { 0, 0 } };
  glow_sound *a = kind == 2 ? 0 : glow_agm_prepare_effect(&BKIND, &s, 0, 48000, &h, 0, why, sizeof why);
  int slot = glow_names_of(g)->g_builtin_count();
  if (kind == 2) { const float K0[K_N] = { level, 1000, 0 }; s.knobs = K0; a = glow_agm_prepare_effect(&BKIND, &s, 0, 48000, &h, 0, why, sizeof why); }
  if (!a) { printf("     no effect: %s\n", why); fails++; return 0; }
  glow_put(g, 0, a);
  glow_set(g, GS_SPACE, 0, 1); glow_set(g, GS_FX_AIM, 3, (float)aim);
  if (what) glow_set(g, GS_SOUND, 3, (float)(slot + 0));
  if (what == 3) glow_set(g, GS_MUTE, 3, 1);
  glow_set(g, GS_LEVEL, other, 0.25f);                     /* (far below the output's knee) */
  listen(g, 4736);
  if (what >= 2) { pick(g, 3); listen(g, 1280); at_track(g, 3, 0x91, 60, 100); listen(g, 1280); }
  if (what == 4) {
    glow_agm *h2 = 0; glow_sound *b = glow_agm_prepare_effect(&BKIND, &s, 0, 48000, &h2, 0, why, sizeof why);
    if (b) glow_put(g, 1, b);
    glow_set(g, GS_FX_AIM, 2, (float)aim); glow_set(g, GS_SOUND, 2, (float)(slot + 1)); listen(g, 4736);
    pick(g, 2); listen(g, 1280); at_track(g, 2, 0x94, 60, 100); listen(g, 1280); glow_agm_drop(h2);
  }
  pick(g, other); listen(g, 1280);
  if (kind == 2) { glow_agm_knob(h, K_KIND, 2); listen(g, 1280); }
  at_track(g, other, 0x92, 57, 100); at_track(g, other, 0x93, 64, 90); listen(g, 48000);
  glow_close(g);
  return h;
}
static double keep(void) { memcpy(WL, L, sizeof WL); memcpy(WR, R, sizeof WR); return loud; }
static float differs(void) { float d = 0; for (int i = 0; i < 48000; i++) { float a = fabsf(L[i] - WL[i]), b = fabsf(R[i] - WR[i]); if (a > d) d = a; if (b > d) d = b; } return d; }
static void effects(void)
{
  glow_agm_drop(fx_scene(0, 0, 0, 0, 0)); double dry = keep();
  OK(dry > 0.003, "a player with its echo and room: %.4f", dry);
  glow_agm_drop(fx_scene(1, 0, 0, 0, 0)); OK(differs() == 0, "an effect on everything that does nothing changes not one bit");
  glow_agm_drop(fx_scene(1, 1, 0, 0, 0)); OK(differs() < 1e-6f, "nor does one on that player (%g)", differs());
  glow_agm_drop(fx_scene(1, 2, 0, 0, 0)); OK(differs() == 0, "nor one on another player");
  glow_agm_drop(fx_scene(2, 0, 0, 0, 0)); OK(loud < 1e-4 && peak < 1e-3, "held at nothing, on everything: silence (%.6f)", loud);
  glow_agm_drop(fx_scene(2, 1, 0, 0, 0)); OK(loud < 1e-4 && peak < 1e-3, "on that player: silence, its echo and room too (%.6f, top %.5f)", loud, peak);
  glow_agm_drop(fx_scene(2, 2, 0, 0, 0)); OK(differs() == 0, "on another player: this one plays on");
  glow_agm_drop(fx_scene(3, 1, 0, 0, 0)); OK(differs() < 1e-6f, "muted, the sound passes it by (%g)", differs());
  glow_agm_drop(fx_scene(2, 1, 0.5f, 0, 0)); OK(fabs(loud / dry - 0.5) < 0.06, "held at half: %.3f of it, echo and room with it", loud / dry);
  glow_agm_drop(fx_scene(4, 1, 0.5f, 0, 0)); OK(fabs(loud / dry - 0.25) < 0.04, "two on one player work one after the other: %.3f of it", loud / dry);
  glow_agm_drop(fx_scene(4, 0, 0.5f, 0, 0)); OK(fabs(loud / dry - 0.25) < 0.04, "and two on everything: %.3f", loud / dry);
  glow_agm_drop(fx_scene(1, 1, 0, 1, 0)); OK(differs() > 0.01f && isfinite(loud), "one with an echo of its own is heard");
  glow_agm *h = fx_scene(1, 1, 0, 2, 0); OK(h && glow_agm_failed(h) && differs() < 1e-6f, "one that breaks lets the player through (%g)", differs()); glow_agm_drop(h);
  h = fx_scene(1, 0, 0, 2, 0); OK(h && glow_agm_failed(h) && differs() == 0, "on everything too"); glow_agm_drop(h);
  char why[200]; glow_agm_kind k = BKIND; k.sound_in = 0; glow_agm_sound s = { "Bender", 0, { -1, -1, -1 }, { 0, 0, 0 }, 1, { 0, 0 } };
  OK(!glow_agm_prepare_effect(&k, &s, 0, 48000, 0, 0, why, sizeof why) && why[0], "one that hears nothing: %s", why);
}
/* ---- the effects' own places: no track stands for them ---- */
static glow *stage; static glow_agm *hands[GLOW_FX_PLACES];
static int into(int place, float level, float kind)
{
  char why[200]; const float K[K_N] = { level, 1000, kind }; glow_agm_sound s = { "Bender", K, { -1, -1, -1 }, { 0, 0, 0 }, 1, { 0, 0 } };
  glow_agm_drop(hands[place]);
  glow_sound *a = glow_agm_prepare_effect(&BKIND, &s, 0, 48000, &hands[place], 0, why, sizeof why);
  if (a) glow_agm_sit(hands[place], glow_lanes_of(stage), GLOW_SEAT_PLACE + place);
  return a && glow_fx_put(stage, place, a);
}
static void stage_open(void) { glow_config cfg = { 48000, 0, 0 }; stage = glow_open(&cfg); glow_set(stage, GS_SPACE, 0, 1); for (int t = 0; t < 4; t++) glow_set(stage, GS_LEVEL, t, 0.25f); listen(stage, 4736); }
static void chord(int track) { pick(stage, track); listen(stage, 1280); at_track(stage, track, 0x92, 57, 100); at_track(stage, track, 0x93, 64, 90); listen(stage, 48000); }
static void stage_close(void) { glow_close(stage); for (int i = 0; i < GLOW_FX_PLACES; i++) { glow_agm_drop(hands[i]); hands[i] = 0; } }
static float jump(void) { float d = 0; for (int i = 2; i < 48000; i++) { float a = fabsf(L[i] - 2 * L[i - 1] + L[i - 2]); if (a > d) d = a; } return d; }
static void places(void)
{
  stage_open(); chord(0); double dry = keep(); stage_close();
  stage_open(); chord(2); double dry2 = loud; stage_close();
  stage_open(); OK(into(0, 0, 0) && into(19, 0, 0) && glow_fx_place(stage, 0) == GLOW_SLOT_COMING, "effects go into places of their own"); chord(0);
  OK(differs() < 1e-6f && glow_fx_place(stage, 0) == GLOW_SLOT_PLAYS && glow_fx_place(stage, 1) == GLOW_SLOT_EMPTY, "ones that do nothing change nothing (%g)", differs()); stage_close();
  stage_open(); for (int i = 0; i < 4; i++) into(i, 0.7f, 3); chord(0);
  OK(fabs(loud / dry - 0.2401) < 0.02, "a player's four work one after the other: %.3f of it", loud / dry);
  glow_midi(stage, GLOW_PORT_SCREEN, 0, 1, 0x82, 57, 0); glow_midi(stage, GLOW_PORT_SCREEN, 0, 1, 0x83, 64, 0); listen(stage, 96000); listen(stage, 96000); chord(2);
  OK(fabs(loud / dry2 - 1) < 0.05, "and leave the next player alone: %.3f", loud / dry2);
  stage_close();
  stage_open(); for (int i = 16; i < 20; i++) into(i, 0.7f, 3); chord(2);
  OK(fabs(loud / dry2 - 0.2401) < 0.02, "the last four work on everything: %.3f", loud / dry2); stage_close();
  stage_open(); into(1, 0.5f, 3); glow_set(stage, GS_MUTE, 3, 1); glow_set(stage, GS_MUTE, 1, 1); glow_set(stage, GS_FX_OFF, 1, 1); chord(0);
  OK(differs() < 1e-6f && glow_get(stage, GS_FX_OFF, 1) == 1 && glow_get(stage, GS_FX_OFF, 0) == 0, "one that is passed by is not heard (%g)", differs());
  listen(stage, 48000); float calm = jump(); double all = loud;
  glow_set(stage, GS_FX_OFF, 1, 0); listen(stage, 48000); float on = jump(); listen(stage, 24064);
  OK(on < 2 * calm + 1e-4f && loud < 0.75 * all, "back in without a click (%.5f, by itself %.5f)", on, calm);
  glow_set(stage, GS_FX_OFF, 1, 1); listen(stage, 48000); OK(jump() < 2 * calm + 1e-4f, "and out (%.5f)", jump());
  OK(into(1, 0, 3), "one is exchanged while it is passed by"); listen(stage, 1280); glow_set(stage, GS_FX_OFF, 1, 0); for (int i = 0; i < 12; i++) listen(stage, 48000);   /* (the echo and the room end) */
  OK(loud < 1e-4, "and the new one is heard (%.6f)", loud);
  OK(glow_fx_clear(stage, 1), "taken out"); listen(stage, 24064); OK(loud > 0.3 * all && glow_fx_place(stage, 1) == GLOW_SLOT_EMPTY, "the player is heard again");
  glow_config cfg = { 48000, 0, 0 }; into(0, 0, 3); listen(stage, 1280); OK(glow_reopen(stage, &cfg) && glow_fx_place(stage, 0) == GLOW_SLOT_PLAYS, "opened again it is where it was");
  char why[200]; glow_agm_sound s = { "Probe", 0, { -1, -1, -1 }, { 0, 0, 0 }, 1, { 0, 0 } }; const glow_agm_kind K = { &PROBE, ROWS, K_N, 1, 2, 1 };
  glow_sound *a = glow_agm_prepare(&K, &s, 0, 48000, 0, 0, why, sizeof why); OK(a && !glow_fx_put(stage, 2, a), "an instrument is refused there");
  a = glow_agm_prepare_effect(&BKIND, &s, 0, 48000, 0, 0, why, sizeof why); OK(a && !glow_fx_put(stage, GLOW_FX_PLACES, a) && !glow_fx_clear(stage, -1) && !glow_clear(stage, 24), "and a place that is none");
  stage_close();
  OK(opened == closed, "no copy is left");
}
static const glow_agm_kind KIND = { &PROBE, ROWS, K_N, 1, 2, 1 };
/* ---- cables: an effect that makes everything `level` times as loud, its level moved by what a cable brings ---- */
static float swing(int blocks, float *low)        /* the level the effect hears of, highest and lowest */
{
  float hi = -1; *low = 9;
  for (int i = 0; i < blocks; i++) { listen(stage, 128); if (newest_fx->level > hi) hi = newest_fx->level; if (newest_fx->level < *low) *low = newest_fx->level; }
  return hi;
}
static int bend_at(int place, float level) { char why[200]; const float K[K_N] = { level, 1000, 3 }; glow_agm_sound s = { "Bender", K, { -1, -1, -1 }, { 0, 0, 0 }, 1, { 0, 0 } };
  glow_sound *a = glow_agm_prepare_effect(&BKIND, &s, 0, 48000, &hands[place], 0, why, sizeof why);
  glow_agm_sit(hands[place], glow_lanes_of(stage), GLOW_SEAT_PLACE + place);
  return a && glow_fx_put(stage, place, a); }
static void cables(void)
{
  float low, hi; char why[200];
  stage_open(); OK(bend_at(0, 0.5f), "an effect that knows where it sits"); listen(stage, 1280);
  OK(newest_fx->level == 0.5f, "stands where it was turned to");
  OK(!glow_agm_cable(hands[0], 0, GLOW_LANE_PLAYER, K_KIND, 1) && !glow_agm_cable(hands[0], 0, GLOW_LANE_END, K_LEVEL, 1) && !glow_agm_cable(hands[0], GLOW_AGM_CABLES, 0, K_LEVEL, 1)
     && !glow_agm_cable(hands[0], 0, -1, K_LEVEL, 1) && !glow_agm_cable(hands[0], 0, 0, K_N, 1), "a cable that cannot be is refused");
  /* a player's loudness */
  OK(glow_agm_cable(hands[0], 0, GLOW_LANE_PLAYER + 4 * 2, K_LEVEL, -1), "a cable from the third player"); listen(stage, 1280);
  OK(newest_fx->level == 0.5f && glow_lane_at(stage, GLOW_LANE_PLAYER + 8) == 0, "who is silent: nothing moves");
  chord(2); float loudness = glow_lane_at(stage, GLOW_LANE_PLAYER + 8);
  OK(loudness > 0.01f && fabsf(newest_fx->level - fmaxf(0, 0.5f - loudness)) < 0.05f, "and plays: loud %.3f, the knob goes down to %.3f", loudness, newest_fx->level);
  OK(glow_agm_knob_at(hands[0], K_LEVEL) == 0.5f, "the hand's own place stays");
  OK(fabsf(glow_lane_at(stage, GLOW_LANE_PLAYER + 11) - (64 - 24) / 84.0f) < 0.01f && glow_lane_at(stage, GLOW_LANE_PLAYER) == 0, "how high it plays: %.3f", glow_lane_at(stage, GLOW_LANE_PLAYER + 11));
  at_track(stage, 2, 0x94, 57, 100); listen(stage, 4800); at_track(stage, 2, 0xD4, 127, 0); listen(stage, 4800);
  OK(glow_lane_at(stage, GLOW_LANE_PLAYER + 9) > 0.9f, "how hard it presses: %.3f", glow_lane_at(stage, GLOW_LANE_PLAYER + 9));
  glow_agm_uncable(hands[0], 0); listen(stage, 9600); OK(newest_fx->level == 0.5f, "pulled out: the knob is back, to the last bit");
  /* waves */
  glow_agm_cable(hands[0], 1, GLOW_LANE_WAVE, K_LEVEL, 0.25f); hi = swing(400, &low);
  OK(fabsf(hi - 0.75f) < 0.02f && fabsf(low - 0.25f) < 0.02f, "a wave swings it round where it stands: %.3f to %.3f", low, hi);
  glow_agm_cable(hands[0], 2, GLOW_LANE_WAVE, K_LEVEL, -0.25f); listen(stage, 4800); hi = swing(400, &low);
  OK(hi - low < 0.001f, "two into one knob are added: %.3f to %.3f", low, hi);
  glow_agm_knob(hands[0], K_LEVEL, 0.25f); listen(stage, 1280); OK(fabsf(newest_fx->level - 0.25f) < 0.001f, "a hand still turns it");
  glow_agm_uncable(hands[0], 2); glow_agm_cable(hands[0], 1, GLOW_LANE_WAVE + 2 * GLOW_WAVES, K_LEVEL, 1); hi = swing(3000, &low);
  OK(hi > 0.5f && hi <= 1 && low == 0, "chance throws it about, and it stays in its range: %.3f to %.3f", low, hi);
  float most = 0, was = newest_fx->level; for (int i = 0; i < 12000; i++) { listen(stage, 128); float d = fabsf(newest_fx->level - was); if (d > most) most = d; was = newest_fx->level; }
  OK(most < 0.75f, "and never at once: by %.3f at most in 128 frames", most);
  glow_agm_uncable(hands[0], 1);
  /* pads that steer: two of them push one knob past its end and come back, a report every 10 ms */
  glow_agm_knob(hands[0], K_LEVEL, 0.5f); glow_agm_cable(hands[0], 0, GLOW_LANE_HAND, K_LEVEL, 1); glow_agm_cable(hands[0], 1, GLOW_LANE_HAND + 3, K_LEVEL, 1); listen(stage, 9600);
  most = 0; was = newest_fx->level; hi = 0; low = 9; int off = 0;
  for (int i = 0; i <= 800; i++) {
    const float at = i < 800 ? sinf((float)i * 0.0314159f) : 0, v[3] = { at, 0, 0 };        /* (0.5 + 2 * at: far past both ends) */
    glow_hand_say(glow_lanes_of(stage), 0, v); glow_hand_say(glow_lanes_of(stage), 1, v);
    for (int k = 0; k < 4; k++) {
      listen(stage, 128);
      const float d = fabsf(newest_fx->level - was), sum = 0.5f + glow_lane_at(stage, GLOW_LANE_HAND) + glow_lane_at(stage, GLOW_LANE_HAND + 3), want = sum < 0 ? 0 : sum > 1 ? 1 : sum;
      if (d > most) most = d;
      was = newest_fx->level; hi = fmaxf(hi, was); low = fminf(low, was); off += fabsf(was - want) > 0.05f;
    }
  }
  OK(hi == 1 && low == 0 && !off && most < 0.03f, "two pads steer one knob past its ends: it stops there, comes back with them, and never at once (%.4f at most in 128 frames)", most);
  listen(stage, 24064); OK(fabsf(newest_fx->level - 0.5f) < 1e-3f && glow_agm_knob_at(hands[0], K_LEVEL) == 0.5f, "let go it stands where the hand left it (%.4f)", newest_fx->level);
  glow_agm_uncable(hands[0], 0); glow_agm_uncable(hands[0], 1); glow_agm_knob(hands[0], K_LEVEL, 0.25f);
  /* another module's control output */
  glow_agm_sound s = { "Probe", 0, { K_LEVEL, K_HZ, K_KIND }, { 0, 0, 0 }, 1, { 0, 0 } }; glow_agm *h = 0;
  glow_sound *a = glow_agm_prepare(&KIND, &s, 0, 48000, &h, 0, why, sizeof why);
  glow_agm_sit(h, glow_lanes_of(stage), 0); OK(a && glow_put(stage, 0, a), "an instrument with a control output");
  glow_set(stage, GS_SOUND, 0, (float)glow_names_of(stage)->g_builtin_count()); listen(stage, 4736);
  glow_agm_cable(hands[0], 0, GLOW_LANE_OF(0, 0), K_LEVEL, 0.5f); chord(0);
  OK(glow_lane_at(stage, GLOW_LANE_OF(0, 0)) == 1 && fabsf(newest_fx->level - 0.75f) < 0.001f, "its output moves the effect's knob: %.3f", newest_fx->level);
  OK(glow_lane_at(stage, GLOW_LANE_OF(0, 1)) == 0, "a socket it has not says nothing");
  bend_t *before = newest_fx; glow_agm_drop(hands[0]); hands[0] = 0; OK(bend_at(0, 0.5f), "the effect exchanged"); glow_agm_cable(hands[0], 0, GLOW_LANE_OF(0, 0), K_LEVEL, 0.25f); listen(stage, 4800);
  OK(newest_fx != before && fabsf(newest_fx->level - 0.75f) < 0.001f, "the new one has its cable from the start: %.3f", newest_fx->level);
  glow_config cfg = { 48000, 0, 0 }; OK(glow_reopen(stage, &cfg), "opened again"); listen(stage, 4800);
  glow_clear(stage, 0); listen(stage, 9600); OK(newest_fx->level == 0.5f && glow_lane_at(stage, GLOW_LANE_OF(0, 0)) == 0, "the instrument taken out: the knob is back (%.3f)", newest_fx->level);
  glow_agm_drop(h); stage_close();
}

int main(void)
{
  cables();
  char why[200]; glow_tropic_made made; glow_agm *h1 = 0, *h2 = 0;
  glow_agm_sound s = { "Probe", 0, { K_LEVEL, K_HZ, K_KIND }, { "Loudness of it", 0, 0 }, 1, { 0xff0000, 0x00ff00 } };
  glow *g = player();
  glow_sound *a = glow_agm_prepare(&KIND, &s, 0, 48000, &h1, &made, why, sizeof why);
  OK(g && a && h1, "a module is made into a sound: %.1f LUFS brought up by %.2f %s", made.lufs, made.gain, a ? "" : why);
  if (!g || !a) return 1;
  probe *p1 = newest;
  const float LOW[K_N] = { 0.25f, 1000, 0 };
  s.knobs = LOW;
  glow_sound *b = glow_agm_prepare(&KIND, &s, 0, 48000, &h2, 0, why, sizeof why);
  probe *p2 = newest;
  OK(b && p1 != p2 && glow_put(g, 0, a) && glow_put(g, 1, b), "the same module goes into two slots");
  p1 = p2 = 0; choose(g, 0);
  say3(g, 0x91, 69, 100); listen(g, 24064);
  OK(fabs(hz - 440) < 1 && loud > 0.001, "a note plays it: %.1f Hz", hz);
  double was = loud;
  say3(g, 0xE1, 0, 64 + 16); listen(g, 24064);
  OK(fabs(hz - 440 * pow(2, 12 / 12.0)) < 2, "a finger bends it an octave: %.1f Hz", hz);
  say3(g, 0xE1, 0, 64); listen(g, 24064);
  glow_agm_knob(h1, K_LEVEL, 1); listen(g, 24064);
  OK(loud / was > 1.7 && loud / was < 2.05, "a knob turned while it plays: %.2f times as loud", loud / was);
  OK(glow_agm_knob_at(h1, K_LEVEL) == 1 && glow_agm_knob_at(h2, K_LEVEL) == 0.25f, "and the other slot's knob stays");
  glow_agm_knob(h1, K_LEVEL, 7); glow_agm_knob(h1, K_KIND, 0.7f); glow_agm_knob(h1, 99, 1); glow_agm_knob(h1, -1, 1);
  OK(glow_agm_knob_at(h1, K_LEVEL) == 1 && glow_agm_knob_at(h1, K_KIND) == 1 && glow_agm_knob_at(h1, 99) == 0, "a knob stays in its range and on its steps");
  float light[AGM_SQUARES], view[AGM_VIEW];
  glow_agm_light(h1, light); OK(light[24] == 0, "nobody looks: nothing is drawn");
  glow_agm_watch(h1, 1, 1); listen(g, 1280); glow_agm_light(h1, light); glow_agm_view(h1, view);
  OK(light[24] == 1 && view[127] == 0.5f, "its light and its picture arrive when someone looks");
  say3(g, 0x81, 69, 0); listen(g, 48000); listen(g, 24064);
  OK(loud < 1e-4, "let go it ends");
  choose(g, 1); say3(g, 0x91, 69, 100); listen(g, 24064);
  OK(fabs(hz - 440) < 1 && loud > 0.001, "the second slot plays by itself");
  say3(g, 0x81, 69, 0); listen(g, 24064);
  choose(g, 0);
  for (int i = 0; i < 40; i++) { say3(g, 0x91 + i % 15, 40 + i, 90); listen(g, 128); }
  for (int i = 0; i < 40; i++) say3(g, 0x81 + i % 15, 40 + i, 0);
  listen(g, 24064);
  /* a sound that breaks while it plays */
  glow_agm_knob(h1, K_KIND, 2); say3(g, 0x91, 69, 100); listen(g, 24064);
  OK(peak < 1e-4 && glow_agm_failed(h1) && !glow_agm_failed(h2), "one that makes what is no number falls silent");
  say3(g, 0x81, 69, 0); listen(g, 24064); choose(g, 1); say3(g, 0x91, 69, 100); listen(g, 24064);
  OK(loud > 0.001, "and the others play on");
  glow_close(g);
  OK(opened - closed == 2, "the hands keep their copies (%d)", opened - closed);
  glow_agm_drop(h1); glow_agm_drop(h2);
  OK(opened == closed, "every copy that was opened is closed (%d)", opened);

  /* what the module heard, without a player between */
  s.knobs = 0;
  a = glow_agm_prepare(&KIND, &s, 0, 44100, &h1, 0, why, sizeof why);
  probe *p = newest;
  g = player(); OK(a && glow_put(g, 0, a), "again, to look inside"); p = newest;
  choose(g, 0);
  for (int i = 0; i < 40; i++) { say3(g, 0x91 + i % 15, 40 + i, 90); say3(g, 0xD1 + i % 15, 50, 0); say3(g, 0xB1 + i % 15, 74, 90); listen(g, 128); }
  OK(p->max_held > 8 && p->max_held <= AGM_NOTES && p->press > 0, "it holds many notes (%d), pressed", p->max_held);
  for (int i = 0; i < 40; i++) say3(g, 0x81 + i % 15, 40 + i, 0);
  listen(g, 24064);
  OK(p->on == 40 && p->off == 40 && p->held == 0 && !p->stray, "each note begins and ends once (%d, %d), and no word is for a note that is not", p->on, p->off);
  OK(!p->unfit && p->name && p->tempo > 0, "its blocks, memory, files, knobs and name are as the contract says");
  glow_set(g, GS_MACRO, 0, 0); say3(g, 0x91, 69, 100); listen(g, 24064);
  OK(p->knob[K_LEVEL] < 0.001f, "the track's knob takes its first knob to the end: %.2f", p->knob[K_LEVEL]);
  glow_set(g, GS_MACRO, 0, 1); listen(g, 24064); OK(p->knob[K_LEVEL] > 0.999f, "and to the other");
  glow_set(g, GS_MACRO, 0, 0.5f); glow_set(g, GS_MACRO, 1 << 2, 0.75f); listen(g, 24064);
  OK(fabsf(p->knob[K_LEVEL] - 0.5f) < 0.001f && fabsf(p->knob[K_HZ] / 10000 - 1) < 0.01f, "in the middle it is as made, and halfway up is halfway in ratios: %.0f", p->knob[K_HZ]);
  /* the song: its key, its chord, its place */
  glow_set(g, GS_MACRO, 1 << 2, 0.5f); glow_set(g, GS_KEY, 0, 2); listen(g, 1280);
  OK(p->root == 2 && (p->scale & 1) && p->scale < 4096 && p->chord == 0, "it knows the key (%d, %x) and that there is no chord", p->root, p->scale);
  OK(!p->plays && !p->stops && !p->beats, "and that the song stands");
  say3(g, 0x81, 69, 0); listen(g, 1280);
  glow_set(g, GS_CH_ON, 0, 1); say3(g, 0x91, 62, 100); listen(g, 1280);
  OK(p->croot == 2 && (p->chord & 1) && (p->chord & 0x80) && __builtin_popcount((unsigned)p->chord) >= 3, "a chord that is held: on %d, %x", p->croot, p->chord);
  say3(g, 0x81, 62, 0); listen(g, 1280);
  OK(p->chord == 0, "and let go");
  glow_set(g, GS_CH_ON, 0, 0); glow_set(g, GS_CLICK, 0, AGL_CLICK_OFF);
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_REC, 0, 0); listen(g, 1280);
  say3(g, 0x91, 69, 100); listen(g, 48000);
  float b0 = p->beat; listen(g, 48000);
  OK(p->plays == 1 && p->beats == p->blocks && fabsf(p->beat - b0 - p->tempo / 60) < 0.01f, "it runs: %.3f beats in a second at %.0f, told before each of %d blocks", p->beat - b0, p->tempo, p->blocks);
  say3(g, 0x81, 69, 0); glow_post(g, GLOW_PORT_SCREEN, 0, PE_TRANSPORT, 0, 0); listen(g, 1280);
  int n = p->beats; listen(g, 1280);
  OK(p->stops == 1 && p->beats == n && !p->unfit, "and stops");
  glow_close(g); glow_agm_drop(h1);
  OK(opened == closed, "all closed");

  /* refused, with a reason */
  s.name = "Nobody"; OK(!glow_agm_prepare(&KIND, &s, 0, 48000, 0, 0, why, sizeof why) && why[0], "a sound it does not know: %s", why);
  s.name = "Probe"; const float BAD[K_N] = { 0.5f, 1000, 2 }; s.knobs = BAD;
  OK(!glow_agm_prepare(&KIND, &s, 0, 48000, 0, 0, why, sizeof why) && why[0], "a sound that is no sound: %s", why);
  agm_module old = PROBE; old.abi = 99; glow_agm_kind k = KIND; k.code = &old; s.knobs = 0;
  OK(!glow_agm_prepare(&k, &s, 0, 48000, 0, 0, why, sizeof why) && why[0], "another version's: %s", why);
  k = KIND; k.sound_out = 0; OK(!glow_agm_prepare(&k, &s, 0, 48000, 0, 0, why, sizeof why) && why[0], "one without a sound: %s", why);
  OK(opened == closed, "and nothing is left behind");
  effects();
  places();
  printf(fails ? "agmtest: %d FAILED\n" : "agmtest: all fine\n", fails);
  return fails != 0;
}
#else
#include "gen.h"
#ifdef HAS_FACE
/* A face the module draws itself, as the app has it: in a slot and heard, its list asked for sixty times a second, a finger on its
   first handle, what the face turns sent through the hand. The list must be good and must fit, and the knobs stay knobs. */
static void its_face(const glow_agm_kind *k, const glow_agm_row *row)
{
  glow *g = player(); char why[200]; glow_agm *h = 0;
  glow_agm_sound s = { SOUND_NAME[0], SOUND_KNOBS[0], { 0, 1, 2 }, { 0, 0, 0 }, 0, { 0, 0 } };
  glow_sound *a = N_SOUND_IN ? glow_agm_prepare_effect(k, &s, 0, 48000, &h, 0, why, sizeof why) : glow_agm_prepare(k, &s, 0, 48000, &h, 0, why, sizeof why);
  glow_face *f = glow_face_open(&F, row, N_ROWS, N_PICTURES, N_WORDS, FACE_HEIGHT);
  OK(g && a && h && f && glow_put(g, 0, a), "%s: its own face opens", MODULE_ID);
  if (!g || !a || !h || !f) { glow_face_close(f); return; }
  if (N_SOUND_IN) { glow_set(g, GS_FX_AIM, 3, 0); glow_set(g, GS_SOUND, 3, (float)glow_names_of(g)->g_builtin_count()); listen(g, 4736); say3(g, 0x91, 57, 100); }
  else { choose(g, 0); say3(g, 0x91, 57, 100); }
  glow_agm_watch(h, 0, 1);
  static float rows[N_ROWS + 1], view[AGM_VIEW]; float x = 0, y = 0, v; int bad = 0, over = 0, most = 0, heard = 0, turned = 0, out = 0, took = 0, rr[2];
  for (int i = 0; i < N_ROWS; i++) rows[i] = glow_agm_knob_at(h, i);
  for (int n = 0; n < 240; n++) {
    listen(g, 800);
    glow_agm_view(h, view);
    for (int i = 0; i < AGM_VIEW; i++) heard |= view[i] > 0;
    if (n == 60) { float box[4]; int st; if (glow_face_handle(f, 0, box, rr, &st)) { x = box[0] + box[2] / 2; y = box[1] + box[3] / 2; took = glow_face_down(f, 7, x, y, n / 60.0, rows); } }
    if (n > 60 && n < 120) glow_face_moved(f, 7, x + 3 * (float)(n - 60), y - 2 * (float)(n - 60));
    if (n == 120) glow_face_up(f, 7, n / 60.0, 0, rr);
    glow_song song; glow_agm_song(h, &song); if (!(song.tempo > 0) || song.beat != song.beat) out = 1;      /* (the song, as the face is told of it) */
    int count = glow_face_frame(f, rows, view, &song, n / 60.0, n ? 1 / 60.f : 0, n >= 180), d, u;
    for (int t = 0, r; (r = glow_face_turned(f, t, &v)) >= 0; t++) { glow_agm_knob(h, r, v); rows[r] = glow_agm_knob_at(h, r); turned++; out |= !(v >= ROWS[r].min && v <= ROWS[r].max); }
    glow_face_faults(f, &d, &u); bad += d; over += u; if (count > most) most = count;
  }
  OK(most > 0 && !bad && !over, "%s: its face lists %d entries at the most, all good (%d not) and all fitting (%d over)", MODULE_ID, most, bad, over);
  OK(took && !out, "%s: a finger takes its first handle, and what the face turns stays inside the rows (%d turns)", MODULE_ID, turned);
  OK(heard && !glow_agm_failed(h), "%s: its face is told of the sound", MODULE_ID);
  glow_face_close(f); glow_close(g); glow_agm_drop(h);
}
#endif
int main(void)
{
  static glow_agm_row row[N_ROWS + 1];
  for (int i = 0; i < N_ROWS; i++) row[i] = (glow_agm_row){ ROWS[i].def, ROWS[i].min, ROWS[i].max, ROWS[i].log, ROWS[i].steps };
  const glow_agm_kind k = { &M, row, N_ROWS, N_SOUND_IN, N_SOUND_OUT, N_CONTROL_OUT };
  char why[200]; double low = 1e9, high = -1e9;
  quiet_ok = 1;
#ifdef HAS_FACE
  its_face(&k, row);
#endif
  if (N_SOUND_IN && N_SOUND_OUT) {                         /* an effect: on a player that plays, let be, then with notes of its own */
    for (int i = 0; i < N_SOUNDS; i++) for (int aim = 0; aim < 2; aim++) {
      glow_config cfg = { 48000, 0, 0 }; glow *g = glow_open(&cfg); if (!g) return 1;
      glow_agm_sound s = { SOUND_NAME[i], SOUND_KNOBS[i], { 0, 1, 2 }, { 0, 0, 0 }, 0, { 0, 0 } }; glow_agm *h = 0;
      glow_sound *a = glow_agm_prepare_effect(&k, &s, 0, 48000, &h, 0, why, sizeof why);
      OK(a && glow_put(g, 0, a), "%s, \"%s\": goes into a slot %s", MODULE_ID, SOUND_NAME[i], a ? "" : why);
      if (!a) { glow_close(g); continue; }
      glow_set(g, GS_FX_AIM, 3, (float)aim); glow_set(g, GS_SOUND, 3, (float)glow_names_of(g)->g_builtin_count()); listen(g, 4736);
      say3(g, 0x91, 57, 100); listen(g, 48000);
      OK(loud > 0.0003 && peak <= 1.01 && !glow_agm_failed(h), "%s, \"%s\": lets a player be heard (%.4f, top %.2f)", MODULE_ID, SOUND_NAME[i], loud, peak);
      pick(g, 3); listen(g, 1280);
      for (int n = 0; n < 16 && N_NOTES_IN; n++) { say3(g, 0x92, 36 + n, 110); listen(g, 6400); if (!(peak <= 1.01) || glow_agm_failed(h)) { OK(0, "%s, \"%s\": note %d goes wrong (top %.2f)", MODULE_ID, SOUND_NAME[i], 36 + n, peak); break; } say3(g, 0x82, 36 + n, 0); }
      glow_close(g); glow_agm_drop(h);
    }
    printf(fails ? "%s: %d FAILED as an effect\n" : "ok   %s works in the slots as an effect, %d sounds, on one player and on everything\n", MODULE_ID, fails ? fails : N_SOUNDS);
    return fails != 0;
  }
  if (!N_NOTES_IN) { printf("     %s is no instrument: not played here yet\n", MODULE_ID); return 0; }
  glow *g = player(); if (!g) return 1;
  for (int i = 0; i < N_SOUNDS; i++) {
    glow_agm_sound s = { SOUND_NAME[i], SOUND_KNOBS[i], { 0, 1, 2 }, { 0, 0, 0 }, 0, { 0, 0 } };
    glow_tropic_made made; glow_agm *h = 0;
    glow_sound *a = glow_agm_prepare(&k, &s, 0, 48000, &h, &made, why, sizeof why), *b = glow_agm_prepare(&k, &s, 0, 48000, 0, 0, why, sizeof why);
    OK(a && b && glow_put(g, 0, a) && glow_put(g, 1, b), "%s, \"%s\": goes into two slots %s", MODULE_ID, SOUND_NAME[i], a ? "" : why);
    if (!a || !b) continue;
    choose(g, 0);
    for (int n = 0; n < 4; n++) say3(g, 0x91 + n, 48 + 5 * n, 100);
    listen(g, 48000); 
    OK(loud > 0.003 && peak <= 1.01, "%s, \"%s\": a chord is heard (%.3f, top %.2f)", MODULE_ID, SOUND_NAME[i], loud, peak);
    for (int n = 0; n < 4; n++) { say3(g, 0xE1 + n, 0, 80); say3(g, 0xD1 + n, 127, 0); say3(g, 0xB1 + n, 74, 127); }
    listen(g, 24064); OK(peak <= 1.01, "%s, \"%s\": and moved by the fingers (top %.2f)", MODULE_ID, SOUND_NAME[i], peak);
    for (int n = 0; n < 4; n++) say3(g, 0x81 + n, 48 + 5 * n, 0);
    for (int n = 0; n < 32; n++) { listen(g, 48000); if (loud < 1e-4) break; }
    OK(loud < 1e-3, "%s, \"%s\": let go it ends (%.4f)", MODULE_ID, SOUND_NAME[i], loud);
    OK(!glow_agm_failed(h), "%s, \"%s\": and nothing went wrong", MODULE_ID, SOUND_NAME[i]);
    glow_agm_drop(h);
    double lu = made.lufs; if (lu < low) low = lu; if (lu > high) high = lu;
  }
  glow_close(g);
  printf(fails ? "%s: %d FAILED\n" : "ok   %s plays in the slots, %d sounds, %.1f to %.1f LUFS by themselves\n", MODULE_ID, fails ? fails : N_SOUNDS, low, high);
  return fails != 0;
}
#endif
