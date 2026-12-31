/* The touch layouts on the engine (touch/glow_play.c): fingers on the square, and what the engine then says it plays.
 * layout_check.c has judged the layouts by themselves and tune_check.c the tunings; here it is the two put together, and
 * the numbers a finger's messages carry.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 *   playtest [touches]       every check, then so many random touches (200,000 unless said) */
#include "glow_play.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { PE_SELECT = 3, PE_SUSTAIN = 6 };               /* (ag_play.h, as in glowtest.c) */
static int fails;
#define OK(c, ...) do { int ok_ = (c); printf(ok_ ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

static glow *g; static glow_play *p;
static float snap[1024];
static uint32_t hash;
static void run(int frames)
{
  static float l[4096], r[4096];
  while (frames > 0) {
    const int n = frames < 4096 ? frames : 4096;
    glow_render(g, l, r, n, 0);
    for (int i = 0; i < n; i++) { uint32_t w[2]; memcpy(&w[0], &l[i], 4); memcpy(&w[1], &r[i], 4); hash = (hash ^ w[0]) * 16777619u; hash = (hash ^ w[1]) * 16777619u; }
    frames -= n;
  }
  while (glow_snapshot(g, snap, 1024)) { }
}
static int fingers(void) { run(2400); return (int)snap[3]; }
static const float *voice(int track, int note)        /* the voice that plays this note: track, note, pitch, press, slide, amp */
{
  for (int v = 0, n = (int)glow_get(g, GS_N_VOICES, 0); v < n; v++) { const float *q = snap + 16 + v * 8; if ((int)q[0] == track && (int)q[1] == note && q[5] > 0.0f) return q; }
  return 0;
}
static const float *loudest(void)                     /* the voice that is heard (what let go before it is dying away) */
{
  const float *best = 0;
  for (int v = 0, n = (int)glow_get(g, GS_N_VOICES, 0); v < n; v++) { const float *q = snap + 16 + v * 8; if (q[0] >= 0.0f && (!best || q[5] > best[5])) best = q; }
  return best;
}
static int sounding(void) { int k = 0; for (int v = 0, n = (int)glow_get(g, GS_N_VOICES, 0); v < n; v++) k += snap[16 + v * 8] >= 0.0f; return k; }
static void open_(void)
{
  const glow_config cfg = { 48000.0f, 0, 0 };
  g = glow_open(&cfg); p = g ? glow_play_new(g, 1) : 0; hash = 2166136261u;
  if (!p) { printf("FAIL no engine\n"); exit(1); }
}
static void close_(void) { glow_play_free(p); glow_close(g); }
static void select_(int t) { glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, t, 0); glow_view(g, t); run(32); }   /* (the player takes its events after the notes of the same 32 frames) */
static int sound_of(int cat, int nth)                 /* the nth built-in sound of a category */
{
  const glow_names *n = glow_names_of(g);
  for (int s = 0; s < n->g_builtin_count(); s++) if (n->g_sound_cat(s) == cat && !nth--) return s;
  return -1;
}
static void touch(int phase, int id, double x, double y, double z) { glow_play_touch(p, phase, id, (float)x, (float)y, (float)z); }
#define DOWN GLOW_T_DOWN
#define MOVE GLOW_T_MOVE
#define UP GLOW_T_UP
/* the middle of a pad of the layout made (column from the left, row from the bottom) */
static void middle(int made, int col, int row, double *x, double *y)
{
  const glow_zone *z = &GLOW_MADE[made].zone[0];
  *x = z->x + (col + 0.5) * z->w / z->cols; *y = z->y + z->h - (row + 0.5) * z->h / z->rows;
}

/* ---- each sound its layout, and each pad its note ----------------------------------------------------------------- */
static void picks(void)
{
  open_();
  const glow_names *n = glow_names_of(g);
  int wrong = 0, all = n->g_builtin_count(), kits = 0;
  for (int s = 0; s < all; s++) {
    glow_set(g, GS_SOUND, 0, (float)s);
    const int m = glow_play_follow(p, 0, GLOW_PLAY_AUTO, 0), kit = n->g_sound_is_kit(s);
    wrong += m != (kit ? GLOW_MADE_DRUMS : n->g_sound_cat(s)); kits += kit;
    wrong += glow_play_follow(p, 0, GLOW_MADE_PAD, 0) != (kit ? GLOW_MADE_DRUMS : GLOW_MADE_PAD);
  }
  OK(!wrong && kits, "%d sounds: each brings the layout of its kind; a chosen one stays, but a kit (%d) always has its drums", all, kits);
  OK(!strcmp(glow_play_name(GLOW_MADE_BASS), "BASS NECK") && !glow_play_name(7)[0] && !glow_play_name(-1)[0], "a layout's name");
  close_();
}
static int in_key(int sc, int note, int key)          /* asked of the engine itself */
{ glow_set(g, GS_SCALE, 0, (float)sc); glow_set(g, GS_KEY, 0, (float)key); return glow_names_of(g)->g_in_scale(note); }
static void pads(void)
{
  open_();
  const glow_names *n = glow_names_of(g);
  int wrong = 0, played = 0, out = 0;
  glow_set(g, GS_SOUND, 0, (float)sound_of(0, 0));
  for (int m = 0; m < GLOW_MADE_N - 1; m++) for (int k = 0; k < 6; k++) {
    const int sc = (m * 6 + k) * 7 % n->g_scale_count(), key = (k * 5 + m) % 12, oct = k % 3 - 1;
    glow_set(g, GS_SCALE, 0, (float)sc); glow_set(g, GS_KEY, 0, (float)key); glow_set(g, GS_GRID_OCT, 0, (float)oct);
    glow_play_follow(p, 0, m, 0);
    const glow_zone *z = &GLOW_MADE[m].zone[0];
    int before = -1;
    for (int c = 0; c < z->cols; c++) {               /* the lowest row, left to right */
      double x, y; middle(m, c, 0, &x, &y);
      touch(DOWN, 0, x, y, 0.7); run(1200);
      const float *v = loudest();
      const int note = v && v[2] == v[1] ? (int)v[1] : -1;
      if (note < 0) wrong++; else { played++; if (c == 0) wrong += note != 48 + key + 12 * oct; }
      if (z->degrees && note >= 0) out += !in_key(sc, note, key);
      if (c) wrong += z->degrees ? note <= before : note != before + 1;
      before = note;
      touch(UP, 0, x, y, 0); run(48000);
    }
  }
  OK(!wrong && played > 200, "six layouts in 36 keys, scales and octaves: %d pads each play one note, in tune, from the key up", played);
  OK(!out, "and where a layout has only the scale's notes, the engine too says each is in the scale");
  close_();
}
static void kit(void)
{
  open_();
  const glow_names *n = glow_names_of(g);
  int s = 0, wrong = 0;
  while (!n->g_sound_is_kit(s)) s++;
  glow_set(g, GS_SOUND, 2, (float)s); glow_set(g, GS_KEY, 0, 7); glow_set(g, GS_GRID_OCT, 0, 1); select_(2);
  glow_play_follow(p, 2, GLOW_PLAY_AUTO, 0);
  glow_lay_rect r[GLOW_LAY_RECTS];
  const int nr = glow_play_draw(p, r, GLOW_LAY_RECTS);
  for (int k = 0; k < 16; k++) {
    double x, y; middle(GLOW_MADE_DRUMS, k % 4, k / 4, &x, &y);
    touch(DOWN, 3, x, y, 0.9); run(480); wrong += !voice(2, 36 + k); touch(UP, 3, x, y, 0); run(96000);
    wrong += r[k].rgb != (n->g_kit_col(s, k) & 0xFFFFFFu);
  }
  OK(!wrong && nr == 18, "a kit: sixteen drums in their places and colours, whatever the key and the octave");
  close_();
}

/* ---- the messages: the same sound as a screen's grid makes that sends MPE itself -------------------------------------- */
static uint32_t by_hand(int hand)
{
  open_();
  const glow_zone *z = &GLOW_MADE[GLOW_MADE_KEYS].zone[0];
  glow_set(g, GS_SOUND, 0, (float)sound_of(4, 0)); glow_play_follow(p, 0, GLOW_MADE_KEYS, 0);
  /* finger 0 lands in the middle of the second pad, glides to the middle of the fourth, up by half a pad, pressing; lifts */
  const double x0 = z->x + 1.5 * z->w / z->cols, x1 = z->x + 3.5 * z->w / z->cols, y0 = 10.5;
#define SAY(s, a, b) glow_midi_from(g, GLOW_PORT_SCREEN, 1, 0, 1, s, a, b)
  if (hand) { SAY(0xE1, 0, 64); SAY(0xB1, 74, 64); SAY(0xD1, 0, 0); SAY(0x91, 49, 102); } else touch(DOWN, 0, x0, y0, 102 / 127.0);
  run(4800);
  const int b = 8192 + (int)(2 * 8192 / 48.0 + 0.5);
  if (hand) { SAY(0xE1, b & 127, b >> 7); SAY(0xB1, 74, 96); SAY(0xD1, 90, 0); } else touch(MOVE, 0, x1, y0 - 1.5, 90 / 127.0);
  run(9600);
  if (hand) SAY(0x81, 49, 0); else touch(UP, 0, 0, 0, 0);
  run(24000);
#undef SAY
  const uint32_t h = hash;
  close_();
  return h;
}
static void messages(void)
{
  const uint32_t a = by_hand(0), b = by_hand(1);
  OK(a == b && a, "a finger that lands, glides two pads, slides up half a pad, presses and lifts: to the last bit the sound of the same MPE sent by hand");
}

/* ---- the row that shapes the sound ------------------------------------------------------------------------------- */
static void shaping(void)
{
  open_();
  for (int t = 0; t < 4; t++) for (int i = 0; i < 3; i++) glow_set(g, GS_MACRO, t | i << 2, 0.25f);
  glow_set(g, GS_SOUND, 0, (float)sound_of(5, 0)); glow_set(g, GS_SOUND, 1, (float)sound_of(5, 0));
  select_(0); glow_play_follow(p, 0, GLOW_PLAY_AUTO, 0);
  touch(DOWN, 1, 14.9, 6.05, 0.5);                    /* the square: right and up */
  OK(glow_get(g, GS_MACRO, 0) == 1.0f && glow_get(g, GS_MACRO, 0 | 1 << 2) == 1.0f && glow_get(g, GS_MACRO, 0 | 2 << 2) == 0.25f && glow_get(g, GS_MACRO, 1) == 0.25f,
     "the square moves the track's first two macros, and no other's");
  touch(DOWN, 2, 3, 14, 0.5); touch(MOVE, 2, 3 + 13.8 / 2, 14, 0.5);
  OK(fabsf(glow_get(g, GS_MACRO, 0 | 2 << 2) - 0.75f) < 1e-3f, "the strip under it moves the third by as much as the finger moves (%.3f)", (double)glow_get(g, GS_MACRO, 0 | 2 << 2));
  select_(1); glow_play_follow(p, 1, GLOW_PLAY_AUTO, 0);
  touch(MOVE, 1, 0, 11.95, 0.5);
  OK(glow_get(g, GS_MACRO, 0) == 0.0f && glow_get(g, GS_MACRO, 1) == 0.25f, "another track comes up under a held finger: it goes on with the track it landed on");
  touch(UP, 1, 0, 0, 0); touch(UP, 2, 0, 0, 0);
  glow_set(g, GS_MACRO, 1, 0.9f); glow_play_follow(p, 1, GLOW_PLAY_AUTO, 0);
  glow_lay_rect r[GLOW_LAY_RECTS]; int n = glow_play_draw(p, r, GLOW_LAY_RECTS), at = -1;
  for (int i = 0; i < n; i++) if (r[i].w == 3 && r[i].h <= 3 && r[i].y >= 6 && r[i].y < 12) at = r[i].x + 1;
  OK(at == 13, "a knob turned on the screen is seen on the square (its mark in column %d)", at);
  /* the bass neck's strip springs back */
  glow_set(g, GS_MACRO, 1, 0.3f); glow_play_follow(p, 1, GLOW_MADE_BASS, 0);
  touch(DOWN, 0, 14.9, 14, 0.5); const float was = glow_get(g, GS_MACRO, 1); touch(UP, 0, 0, 0, 0);
  OK(was == 1.0f && glow_get(g, GS_MACRO, 1) == 0.5f, "a strip to lean on goes back to the middle when it is let go");
  /* the player goes to its second sound while a finger leans on the strip of the first */
  glow_set(g, GS_TWO_SOUND, 1, (float)sound_of(5, 0));
  for (int i = 0; i < 3; i++) glow_set(g, GS_TWO_MACRO, 1 | i << 2, 0.5f);
  glow_play_follow(p, 1, GLOW_MADE_BASS, 0);
  touch(DOWN, 0, 14.9, 14, 0.5);
  glow_set(g, GS_TWO, 1, 1.0f); glow_play_follow(p, 1, GLOW_MADE_BASS, 0);
  touch(MOVE, 0, 0, 14, 0.5);
  OK(glow_get(g, GS_MACRO, 1) == 0.0f && glow_get(g, GS_TWO_MACRO, 1) == 0.5f, "a flip under a finger on the strip: it goes on with the sound it landed on");
  glow_play_follow(p, 1, GLOW_MADE_BASS, 0); touch(UP, 0, 0, 0, 0);
  OK(glow_get(g, GS_MACRO, 1) == 0.5f && glow_get(g, GS_TWO_MACRO, 1) == 0.5f, "and springs back in that one");
  glow_play_follow(p, 1, GLOW_MADE_BASS, 0); touch(DOWN, 0, 14.9, 14, 0.5);
  OK(glow_get(g, GS_MACRO, 1) == 0.5f && glow_get(g, GS_TWO_MACRO, 1) == 1.0f, "the next finger moves the second sound's");
  touch(UP, 0, 0, 0, 0);
  close_();
}
static void pedal(void)
{
  open_();
  glow_set(g, GS_SOUND, 0, (float)sound_of(4, 0)); glow_play_follow(p, 0, GLOW_MADE_KEYS, 0);
  touch(DOWN, 0, 1.5, 10.5, 0.8); run(2400);
  touch(DOWN, 1, 1, 14, 0.5); touch(UP, 1, 1, 14, 0);
  glow_play_follow(p, 0, GLOW_MADE_KEYS, 0);          /* (a picture from before the tap) */
  glow_lay_rect r[GLOW_LAY_RECTS]; int n = glow_play_draw(p, r, GLOW_LAY_RECTS), lit = 0;
  for (int i = 0; i < n; i++) if (r[i].x == 0 && r[i].y >= 12) lit = r[i].rgb == 0xFFFFFFu;
  OK(lit, "the pedal tapped: its light is on at once, though the newest picture is older than the tap");
  run(2400); const int on = snap[4] != 0.0f;
  touch(UP, 0, 0, 0, 0); run(48000);
  OK(on && voice(0, 48), "the engine holds, and the note rings on after its finger left");
  touch(DOWN, 1, 1, 14, 0.5); touch(UP, 1, 1, 14, 0); run(480000);
  OK(snap[4] == 0.0f && !sounding(), "tapped again: it lets go, and it is silent in the end");
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_SUSTAIN, 1, 0); run(2400);
  for (int i = 0; i < 80; i++) glow_play_follow(p, 0, GLOW_MADE_KEYS, snap[4] != 0.0f);   /* another pedal went down */
  n = glow_play_draw(p, r, GLOW_LAY_RECTS); lit = 0;
  for (int i = 0; i < n; i++) if (r[i].x == 0 && r[i].y >= 12) lit = r[i].rgb == 0xFFFFFFu;
  touch(DOWN, 1, 1, 14, 0.5); touch(UP, 1, 1, 14, 0); run(2400);
  OK(lit && snap[4] == 0.0f, "a pedal of an instrument's shows too, and a tap lets it up");
  close_();
}

/* ---- the harp ------------------------------------------------------------------------------------------------------ */
static void strum(void)
{
  open_();
  glow_set(g, GS_SOUND, 0, (float)sound_of(1, 0)); glow_set(g, GS_SCALE, 0, 0); glow_play_follow(p, 0, GLOW_PLAY_AUTO, 0);
  run(2400); const float before = snap[15];
  touch(DOWN, 0, 0.5, 9, 0.8); run(480);
  for (int i = 1; i <= 10; i++) { touch(MOVE, 0, 0.5 + i * 1.4, 9, 0.7); run(480); }
  const int one = fingers();
  touch(UP, 0, 0, 0, 0);
  OK(one == 1 && fingers() == 0 && snap[15] - before == 8.0f, "a finger drawn across the harp plays its eight strings one after another (%d), and the last lets go", (int)(snap[15] - before));
  close_();
}

/* ---- tunings ------------------------------------------------------------------------------------------------------- */
static double at_pitch(double want)                   /* how far the nearest sounding voice is from this pitch */
{
  double best = 1e9;
  for (int v = 0, n = (int)glow_get(g, GS_N_VOICES, 0); v < n; v++) { const float *q = snap + 16 + v * 8; if (q[0] >= 0.0f && q[5] > 0.0f && fabs(q[2] - want) < fabs(best)) best = q[2] - want; }
  return best;
}
static void tuned(void)
{
  open_();
  glow_scale s; glow_map m;
  glow_set(g, GS_SOUND, 0, (float)sound_of(4, 0)); glow_set(g, GS_SCALE, 0, 0);
  glow_scale_equal(19, 1200.0, &s);
  int r = glow_play_tune(p, &s, 0);
  glow_play_follow(p, 0, GLOW_MADE_KEYS, 0);
  double worst = 0;
  for (int c = 0; c < 5; c++) for (int row = 0; row < 4; row++) {
    double x, y; middle(GLOW_MADE_KEYS, c, row, &x, &y);
    touch(DOWN, 0, x, y, 0.8); run(2400);
    const double e = fabs(at_pitch(48.0 + (c + 5 * row) * 12.0 / 19.0)); if (e > worst) worst = e;
    touch(UP, 0, 0, 0, 0); run(96000);
  }
  OK(!r && worst < 0.004, "nineteen equal steps an octave: twenty pads from C, each within half a cent (%.2f cents at worst)", worst * 100.0);
  /* a glide between two of them ends in tune (neither is a key of the piano) */
  double x, y, x2, y2; middle(GLOW_MADE_KEYS, 1, 0, &x, &y); middle(GLOW_MADE_KEYS, 3, 0, &x2, &y2);
  touch(DOWN, 0, x, y, 0.8); run(2400); touch(MOVE, 0, x2, y2, 0.5); run(4800);
  OK(fabs(at_pitch(48.0 + 36.0 / 19.0)) < 0.004, "a glide from one of them to another ends in tune");
  /* and taken back while it is held: the note lets go, and the pads are the piano's */
  r = glow_play_tune(p, 0, 0); const int left = fingers();
  glow_play_follow(p, 0, GLOW_MADE_KEYS, 0); run(96000);
  touch(UP, 0, 0, 0, 0); touch(DOWN, 0, x2, y2, 0.8); run(2400);
  OK(!r && left == 0 && fabs(at_pitch(51.0)) < 1e-4, "the piano's tuning again: what was held let go, and the pads are semitones");
  touch(UP, 0, 0, 0, 0); run(96000);
  /* twelve just notes keep the key and the scale */
  static const char JUST[] = "Just\n12\n16/15\n9/8\n6/5\n5/4\n4/3\n45/32\n3/2\n8/5\n5/3\n9/5\n15/8\n2/1\n";
  r = glow_scl_read(JUST, (int)sizeof JUST - 1, &s); if (!r) r = glow_play_tune(p, &s, 0);
  glow_set(g, GS_KEY, 0, 0); glow_play_follow(p, 0, GLOW_MADE_PAD, 0);
  middle(GLOW_MADE_PAD, 0, 1, &x, &y); touch(DOWN, 0, x, y, 0.8);                    /* two notes of the scale up: the third */
  middle(GLOW_MADE_PAD, 0, 2, &x, &y); touch(DOWN, 1, x, y, 0.8); run(2400);         /* and the fifth */
  OK(!r && fabs(at_pitch(48.0 + 3.86314)) < 0.004 && fabs(at_pitch(48.0 + 7.01955)) < 0.004, "twelve just notes: the song's scale stays, its third and fifth are pure");
  touch(UP, 0, 0, 0, 0); touch(UP, 1, 0, 0, 0); run(96000);
  /* a mapping of seven notes on twelve keys: only the keys that have one are pads of a scale */
  static const char DIA[] = "Dia\n7\n200.0\n400.0\n500.0\n700.0\n900.0\n1100.0\n2/1\n", MAP[] = "12\n0\n127\n60\n69\n440.0\n7\n0\nx\n1\nx\n2\n3\nx\n4\nx\n5\nx\n6\n";
  r = glow_scl_read(DIA, (int)sizeof DIA - 1, &s) | glow_kbm_read(MAP, (int)sizeof MAP - 1, &m); if (!r) r = glow_play_tune(p, &s, &m);
  glow_set(g, GS_SCALE, 0, 9); glow_play_follow(p, 0, GLOW_MADE_PAD, 0);
  middle(GLOW_MADE_PAD, 3, 0, &x, &y); touch(DOWN, 0, x, y, 0.8); run(2400);
  OK(!r && fabs(at_pitch(53.0)) < 0.004, "a mapping with keys left out: the fourth pad is the scale's fourth note");
  touch(UP, 0, 0, 0, 0); run(96000);
  /* refused: more keys than a layout can count, and the one before stays */
  glow_scale_equal(53, 1200.0, &s); r = glow_play_tune(p, &s, 0);
  glow_play_follow(p, 0, GLOW_MADE_PAD, 0); touch(DOWN, 0, x, y, 0.8); run(2400);
  OK(r == GLOW_TUNE_BIG && fabs(at_pitch(53.0)) < 0.004, "53 steps an octave are refused, and the tuning before stays");
  touch(UP, 0, 0, 0, 0);
  /* a file may say anything */
  static const char WILD[] = "Wild\n2\n-99999999999999999999999.0\n9999999999999999999999999999.0\n";
  r = glow_scl_read(WILD, (int)sizeof WILD - 1, &s); if (!r) r = glow_play_tune(p, &s, 0);
  glow_play_follow(p, 0, GLOW_MADE_KEYS, 0);
  for (int i = 0; i < 40; i++) { touch(i % 4 == 3 ? UP : i % 4 ? MOVE : DOWN, 0, i * 7 % 15, i * 5 % 12, 0.7); run(480); }
  int sane = 1; run(2400); for (int i = 0; i < glow_snap_len(g); i++) sane &= isfinite(snap[i]) != 0;
  OK(!r && sane && fingers() == 0, "a tuning of absurd numbers plays as far as keys go, and nothing breaks");
  close_();
}

/* ---- everything at once --------------------------------------------------------------------------------------------- */
static uint32_t rng = 1;
static double rnd(void) { rng = rng * 1664525u + 1013904223u; return (rng >> 8) / 16777216.0; }
static void storm(long touches)
{
  open_();
  const glow_names *n = glow_names_of(g);
  int down[16] = { 0 }, track = 0, made = -1, most = 0; glow_scale s;
  for (long i = 0; i < touches; i++) {
    const int id = (int)(rnd() * 16), w = (int)(rnd() * 1000);
    if (w < 3) { track = (int)(rnd() * 4); select_(track); }
    else if (w < 5) glow_set(g, GS_SOUND, track, (float)(int)(rnd() * n->g_builtin_count()));
    else if (w < 7) { glow_set(g, GS_KEY, 0, (float)(int)(rnd() * 12)); glow_set(g, GS_SCALE, 0, (float)(int)(rnd() * n->g_scale_count())); glow_set(g, GS_GRID_OCT, 0, (float)((int)(rnd() * 5) - 2)); }
    else if (w < 9) made = (int)(rnd() * 8) - 1;
    else if (w < 10) { if (rnd() < 0.5) glow_play_tune(p, 0, 0); else { glow_scale_equal(1 + (int)(rnd() * 40), 300 + rnd() * 2400, &s); glow_play_tune(p, &s, 0); } memset(down, 0, sizeof down); }
    else if (w < 11) { glow_play_quiet(p); memset(down, 0, sizeof down); }
    else if (w < 12) glow_post(g, GLOW_PORT_SCREEN, 0, 4, 0, 0);                    /* (the app lets everything go: PE_LINK_LOST) */
    if (w < 40) {
      glow_play_follow(p, track, made, snap[4] != 0.0f);
      glow_lay_rect r[64]; const int k = glow_play_draw(p, r, 64); if (k > most) most = k;
      run(256);
    }
    touch(!down[id] ? DOWN : w > 700 ? UP : MOVE, id, rnd() * 15, rnd() * 15, rnd());
    down[id] = !down[id] || w <= 700;
  }
  glow_play_quiet(p); glow_post(g, GLOW_PORT_SCREEN, 0, PE_SUSTAIN, 0, 0);
  const int left = fingers(); run(48000 * 30);
  glow_stats st; glow_stats_read(g, &st);
  OK(left == 0 && !sounding() && st.quiet > 0, "%ld random touches while tracks, sounds, keys, layouts and tunings change: every finger lets go, and it falls silent", touches);
  OK(most > 0 && most <= GLOW_LAY_RECTS, "and no picture has more than %d rectangles", most);
  close_();
}

int main(int argc, char **argv)
{
  picks(); pads(); kit(); messages(); shaping(); pedal(); strum(); tuned();
  storm(argc > 1 ? atol(argv[1]) : 200000);
  printf(fails ? "%d FAILED\n" : "all passed\n", fails);
  return fails ? 1 : 0;
}
