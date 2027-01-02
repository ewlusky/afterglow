/* GlowCore – the land of a sound while it is played (glow_land.h), held against the engine that plays it.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky). */
#include "glow_engine.h"
#include "glow_land.h"
#include "ag_bank.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int fails;
#define OK(c, ...) do { if (!(c)) { printf("FAIL land: "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)
#define C GLOW_LAND_COLUMNS
#define ROWS 24
static float high[C], less[C]; static uint8_t who[C];
static float ph[ROWS * C], pl[ROWS * C]; static uint8_t pw[ROWS * C];

static glow *g; static glow_land *l;
static float L[512], R[512];
/* the engine that is heard plays for so long, and the land follows it, a screen's frame at a time; -> the last frame's highest */
static float go(float seconds)
{
  float top = 0;
  for (int i = 0; i < (int)(seconds * 60); i++) {
    glow_render(g, L, R, 400, 0); glow_render(g, L, R, 400, 0);
    glow_land_follow(l, glow_snap_(g) + 16, AG_VOICES, 0);
    top = glow_land_step(l, 1.0f / 60, high, less, who);
  }
  return top;
}
static void say(int st, int a, int b) { glow_render_midi(g, 0, 1, st, a, b); }
static double adds(int touch)                               /* how much of the picture a touch is said to add */
{
  double s = 0;
  for (int c = 0; c < C; c++) if (who[c] == touch + 1) s += high[c] - less[c];
  return s;
}
static void still(void) { say(0xB1, 120, 0); go(1.2f); }

/* a sound of a person's own, made up: a tone that goes round */
static int freed_n; static void freed(void *u) { (void)u; freed_n++; }
static glow_sound *own_sound(int period)
{
  agb_sound b; agb_zone z; memset(&b, 0, sizeof b); memset(&z, 0, sizeof z);
  strcpy(b.name, "SINE"); b.nzones = 1; b.cut = 132; b.a = 0.002f; b.d = 1; b.s = 1; b.r = 0.1f; b.gain = 1;
  z.hikey = 127; z.root = 60; z.hivel = 127;
  glow_sound *s = glow_sound_new((const uint8_t *)&b, (const uint8_t *)&z, 1, 1); if (!s) return 0;
  glow_sound_on_free(s, freed, 0);
  int16_t *p = glow_sound_sample(s, 0, 4800, 1, 48000, 0, 4800); if (!p) return 0;
  for (int i = 0; i < 4800; i++) p[i] = (int16_t)(8000 * sinf(6.2831853f * (float)i / (float)period));
  return s;
}

int main(int argc, char **argv)
{
  const int every = argc > 1 && atoi(argv[1]) > 0 ? atoi(argv[1]) : 1;
  const glow_config cfg = { 48000, 0, 0 };
  const float mid[3] = { 0.5f, 0.5f, 0.5f };
  glow_way own[GLOW_TOUCHES] = { { -1, 0 }, { -1, 0 }, { -1, 0 }, { -1, 0 }, { -1, 0 } };
  g = glow_open(&cfg); l = glow_land_open(48000);
  if (!g || !l) { printf("FAIL land: no engine\n"); return 1; }
  const glow_names *n = glow_names_of(g);
  const int sounds = n->g_builtin_count();
  glow_set(g, GS_PRESS, 0, GLOW_APPS_PRESS);
  clock_t spent = 0, drawn = 0; int seen = 0, pressed = 0, slid = 0;
  for (int s = 0; s < sounds; s += every, seen++) {
    const char *name = n->g_sound_name(s);
    const int kit = n->g_sound_is_kit(s);
    glow_set(g, GS_SOUND, 0, (float)s);
    OK(glow_land_sound(l, s, 0) == 1, "%s is not played", name);
    glow_land_knobs(l, mid, own);
    /* a picture before anybody played: it stands on the ground and is no flat line */
    clock_t t = clock();
    glow_land_portrait(l, ROWS, 11, ph, pl, pw);
    drawn += clock() - t;
    int bad = 0; float most = 0;
    for (int i = 0; i < ROWS * C; i++) { if (!isfinite(ph[i]) || ph[i] < 0 || ph[i] > 1.3f || pl[i] > ph[i] || pl[i] < 0 || pw[i] > GLOW_TOUCHES) bad++; if (ph[i] > most) most = ph[i]; }
    OK(!bad, "%s: %d places of its portrait are out of bounds", name, bad);
    OK(most > 0.6f, "%s: its portrait is %.2f high", name, most);
    still();
    OK(go(0.5f) < 0.01f, "%s: something is left standing in silence", name);
    /* a plain touch, as the copy without the strike has it, no pressing, no sliding: no touch adds anything */
    const int note = kit ? 36 : 60;
    say(0xB1, 74, 64); say(0x91, note, 51);
    t = clock();
    const float top = go(0.5f);
    spent += clock() - t;
    if (!kit) OK(top > 0.25f, "%s: a note stands only %.2f high", name, top);
    OK(adds(GLOW_PRESSING) + adds(GLOW_SLIDE) + adds(GLOW_GLIDE) + adds(GLOW_STRIKE) < 0.01, "%s: a plain touch is said to add %.2f", name, adds(GLOW_PRESSING) + adds(GLOW_SLIDE) + adds(GLOW_GLIDE));
    if (!kit) {
      say(0xD1, 127, 0); go(0.5f); if (adds(GLOW_PRESSING) > 0.4) pressed++;
      say(0xD1, 0, 0); go(0.4f);
      say(0xB1, 74, 127); go(0.5f); if (adds(GLOW_SLIDE) > 0.4) slid++;
      OK(adds(GLOW_PRESSING) < 0.25, "%s: pressing adds %.2f when nobody presses", name, adds(GLOW_PRESSING));
      say(0xB1, 74, 64); go(0.3f);
      say(0x81, note, 64); go(0.2f); say(0x91, note, 90); go(0.4f);
      /* five semitones sideways: the glide is seen, and only it */
      const int bend = 8192 + 5 * 8192 / 48; say(0xE1, bend & 127, bend >> 7); go(0.2f);
      OK(adds(GLOW_GLIDE) > 0.4, "%s: a glide of five semitones adds %.2f", name, adds(GLOW_GLIDE));
      say(0xE1, 0, 64);
    }
    say(0x81, note, 64); still();
  }
  if (every == 1) { OK(pressed >= 20, "only %d sounds are seen to answer pressing", pressed); OK(slid >= 12, "only %d are seen to answer sliding", slid); }
  /* each place a touch can be sent to, on a sound that stands still by itself: it adds something, and nothing once it rests */
  static const struct { int knob; const char *name; } TO[] = { { AGK_BRIGHT, "bright" }, { AGK_RES, "ring" }, { AGK_DRIVE, "drive" }, { AGK_SUB, "sub" }, { AGK_AIR, "air" },
    { AGK_DETUNE, "detune" }, { AGK_VIBRATO, "vibrato" }, { AGK_TREMOLO, "tremolo" }, { AGK_CHORUS, "chorus" }, { AGK_ECHO, "echo" }, { AGK_ROOM, "room" } };
  glow_set(g, GS_SOUND, 0, 21); glow_land_sound(l, 21, 0);          /* (Warm Pad) */
  for (size_t i = 0; i < sizeof TO / sizeof TO[0]; i++) {
    glow_way w[GLOW_TOUCHES]; memcpy(w, own, sizeof w);
    w[GLOW_SLIDE].to = TO[i].knob; w[GLOW_SLIDE].amount = 1;
    glow_land_knobs(l, mid, w);
    say(0xB1, 74, 64); say(0x91, 60, 100); go(0.5f);
    const double rest = adds(GLOW_SLIDE);
    say(0xB1, 74, 127);
    double most = 0;
    for (int k = 0; k < 8; k++) { go(0.1f); double a = 0; for (int c = 0; c < C; c++) a += fabs(high[c] - less[c]); if (a > most) most = a; }
    OK(rest < 0.01, "sliding to %s adds %.2f while the finger rests", TO[i].name, rest);
    OK(most > 0.05, "sliding to %s is not seen (%.3f)", TO[i].name, most);
    say(0xB1, 74, 64); say(0x81, 60, 64); still();
  }
  /* what a touch does to the twenty knobs */
  float add[20], hand[GLOW_TOUCHES] = { 1, 0.5f, 3, -1, 0 };
  glow_way w[GLOW_TOUCHES] = { { -1, 0.5f }, { AGK_VIBRATO, 1 }, { AGK_ECHO, 0.5f }, { AGK_VIBRATO, 0.25f }, { -1, -1 } };
  glow_ways_add(w, hand, -1, add);
  OK(fabsf(add[AGK_STRIKE] - 0.5f) < 1e-6f && add[AGK_PRESS] == -1 && add[AGK_SLIDE] == -1 && add[AGK_GLIDE] == 0 && add[AGK_LIFT] == -1, "the touches' own knobs are wrong");
  OK(fabsf(add[AGK_VIBRATO] - 0.75f) < 1e-6f && fabsf(add[AGK_ECHO] - 0.5f) < 1e-6f, "vibrato %.2f, echo %.2f", add[AGK_VIBRATO], add[AGK_ECHO]);
  glow_ways_add(w, hand, GLOW_PRESSING, add);
  OK(fabsf(add[AGK_VIBRATO] - 0.25f) < 1e-6f, "vibrato without pressing %.2f", add[AGK_VIBRATO]);
  /* many notes, struck again and let go, and another sound under the fingers: nothing hangs */
  for (int k = 0; k < 300; k++) { const int c = 1 + k % 15, q = 40 + (k * 7) % 40; say(0x90 | c, q, 30 + k % 90); say(0xD0 | c, (k * 13) & 127, 0); go(0.034f); say(0x80 | c, q, 64); if (k == 150) { glow_set(g, GS_SOUND, 0, 15); glow_land_sound(l, 15, 0); } }
  go(6);
  OK(go(0.2f) < 0.01f, "something hangs after 300 notes");
  /* the same note struck again before anybody looked: the copies hold it as the player does. A strong note is let go and struck
     in one block, on a sound of one voice and on one of many */
  static const int AGAIN[] = { 15, 21, 27 };
  for (size_t i = 0; i < sizeof AGAIN / sizeof AGAIN[0]; i++) {
    glow_set(g, GS_SOUND, 0, (float)AGAIN[i]); glow_land_sound(l, AGAIN[i], 0); glow_land_knobs(l, mid, own); still();
    say(0xB1, 74, 64); say(0x91, 60, 100); const float first = go(1.2f);
    say(0x81, 60, 64); say(0x91, 60, 100); const float again = go(1.2f);
    OK(first < 0.2f || again > 0.7f * first, "%s: struck again it stands %.2f high, before %.2f", n->g_sound_name(AGAIN[i]), again, first);
    say(0x91, 60, 100); const float over = go(1.2f);              /* (struck again with no lift between) */
    OK(first < 0.2f || over > 0.7f * first, "%s: struck over itself it stands %.2f high, before %.2f", n->g_sound_name(AGAIN[i]), over, first);
    say(0x81, 60, 64); still();
  }
  /* a person's own sound: the land has one of its own, and it goes when no copy plays it any more, also under ringing notes */
  glow_put(g, 0, own_sound(160)); glow_set(g, GS_SOUND, 0, (float)sounds);
  OK(glow_land_sound(l, -1, own_sound(160)) == 1, "a person's own sound is not played");
  glow_land_portrait(l, ROWS, 11, ph, pl, pw);
  say(0x91, 60, 100); say(0x92, 67, 100);
  OK(go(0.5f) > 0.25f, "a person's own sound is not heard");
  OK(glow_land_sound(l, -1, own_sound(80)) == 1 && freed_n == 1, "the sound before is not freed once (%d)", freed_n);
  glow_put(g, 0, own_sound(120)); go(0.3f);                 /* (the engine's own copy of it goes its own way) */
  const int before = freed_n;
  glow_land_sound(l, 0, 0);
  OK(freed_n == before + 1, "a sound that the land no longer has is not freed once");
  glow_land_sound(l, -1, own_sound(160)); say(0x91, 60, 100); go(0.1f);
  glow *busy[16]; int k = 0;
  while (k < 16 && (busy[k] = glow_open(&cfg))) k++;
  OK(!glow_land_open(48000), "a land was opened with no copy free");
  while (k--) glow_close(busy[k]);
  glow_land_close(l);
  OK((l = glow_land_open(48000)) != 0, "a land is not opened a second time");
  if (l) glow_land_close(l);
  glow_close(g);
  printf("land: %d sounds, %d answer pressing and %d sliding; a second of it takes %.1f ms, with the engine it follows, a portrait %.0f ms; %s\n", seen, pressed, slid,
         1000.0 * (double)spent / CLOCKS_PER_SEC / (seen * 0.5), 1000.0 * (double)drawn / CLOCKS_PER_SEC / seen, fails ? "FAILED" : "all as it should be");
  return fails != 0;
}
