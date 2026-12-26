/* AFTERGLOW – the native apps' looper as a person uses it (ag_loops.h with AG_LOOP_SLOTS, built as the apps build it):
 * "Keep that" after expressive playing and at the player's own speed, a muted loop let back in, a first hit just before
 * the count-in ends, a layer left open for a hundred rounds, and one Undo and Redo for every change to the loops.
 * Not part of the firmware.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *   cc -O2 -std=c99 -include apple/Core/glow_build.h -DAG_NOTE_HOOK=jt_note -I app -o build/jamtest bench/jamtest.c \
 *      app/ag_play.c app/ag_engine.c app/ag_bank.c -lm && build/jamtest [table] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "ag_play.h"

static int fails, checks;
static char msg[400];
#define CHECK(c, ...) do { snprintf(msg, sizeof msg, __VA_ARGS__); checks++; if (c) printf("ok   %s\n", msg); else { fails++; printf("FAIL %s\n", msg); } } while (0)

#define SRATE 48000.0
#define BLK 32                                       /* (as GlowCore asks for it) */
typedef struct { double at; uint32_t id; int on, track, note; } ev_t;
#define EVN 400000
static ev_t EV[EVN];
static int nev;
static long blk;
static double sec(void) { return (double)blk * BLK / SRATE; }
void jt_note(int on, uint32_t id, int track, int note, float v)
{
  (void)v;
  if (nev < EVN) { EV[nev].at = sec(); EV[nev].id = id; EV[nev].on = on; EV[nev].track = track; EV[nev].note = note; nev++; }
}
static float L[BLK], R[BLK];
static int loud;                                     /* 1: the sound is made too (else the player alone: quick) */
static void block(void)
{
  agp_block(BLK);
  if (loud) { ag_block_begin(BLK); ag_block_voices(0, AG_SPLIT, 0); ag_block_voices(AG_SPLIT, AG_VOICES, 1); ag_block_end(L, R); }
  blk++;
}
static void until(double t) { while (sec() < t) block(); }
static void wait(double s) { until(sec() + s); }
static double beat(void) { return 60.0 / (double)ag_prm.tempo; }
static void key(int k, int vel) { agp_post(PE_KEY, k, vel); }   /* (7: C4) */
static int ons(double from, double to, int track, double *at, int max)
{
  int n = 0;
  for (int i = 0; i < nev && n < max; i++) if (EV[i].on && EV[i].track == track && EV[i].at >= from && EV[i].at < to) at[n++] = EV[i].at;
  return n;
}
static void fresh(float tempo, int click)
{
  ag_engine_init((float)SRATE); agp_init((float)SRATE);
  memset((void *)&agp_set, 0, sizeof agp_set);
  ag_prm.tr[0].sound = 0; ag_prm.tr[1].sound = 21; ag_prm.tr[2].sound = 10; ag_prm.tr[3].sound = 28;
  for (int t = 0; t < AG_TRACKS; t++) { ag_prm.tr[t].level = 0.8f; ag_prm.tr[t].mute = 0; ag_prm.tr[t].m[0] = ag_prm.tr[t].m[1] = ag_prm.tr[t].m[2] = 0.5f; }
  ag_prm.volume = 0.8f; ag_prm.space = 0.0f; ag_prm.tempo = tempo;
  agp_set.scale = 1; agp_set.click = click; agp_set.key_press = 1;
  agp_post(PE_SELECT, 0, 0); wait(0.05); nev = 0;
}
static uint32_t seed = 1;
static double rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed >> 8) / 16777216.0; }
static double gauss(void) { double s = 0; for (int i = 0; i < 12; i++) s += rnd(); return s - 6.0; }

/* fingers on the glass, as a pad sends them: each its own channel, 60 reports a second of glide, press and slide */
static void chord(int fingers, const int *notes, double secs)
{
  double t0 = sec(), next = t0;
  for (int f = 0; f < fingers; f++) agp_midi_pad(0x91 + f, notes[f], 90);
  while (sec() < t0 + secs) {
    if (sec() >= next) {
      double x = sec() - t0;
      for (int f = 0; f < fingers; f++) {
        int b = 8192 + (int)(8192.0 / 48.0 * 0.35 * sin(2 * 3.14159265358979 * 5.5 * x + f));   /* vibrato, a third of a semitone */
        agp_midi_pad(0xE1 + f, b & 127, b >> 7);
        agp_midi_pad(0xD1 + f, (int)(70 + 40 * sin(2 * 3.14159265358979 * 1.7 * x + f)), 0);
        agp_midi_pad(0xB1 + f, 74, (int)(64 + 30 * sin(2 * 3.14159265358979 * 0.9 * x + f)));
      }
      next += 1.0 / 60;
    }
    block();
  }
  for (int f = 0; f < fingers; f++) agp_midi_pad(0x81 + f, notes[f], 40);
}
static const int CH[4][10] = { { 48, 55, 60, 63, 67, 70, 72, 75, 79, 82 }, { 44, 51, 56, 60, 63, 68, 72, 75, 80, 84 },
                               { 51, 58, 63, 67, 70, 75, 79, 82, 87, 91 }, { 46, 53, 58, 62, 65, 70, 74, 77, 82, 86 } };

/* ---- B1: expressive playing ------------------------------------------------------------------------------------ */
static void expressive(void)
{
  static const float TEMPO[3] = { 90, 100, 120 };
  for (int i = 0; i < 3; i++) {
    double at[64];
    fresh(TEMPO[i], AGL_CLICK_OFF);
    chord(4, CH[0], 16 * beat()); wait(0.02);
    agp_post(PE_KEEP, 0, 0); block();
    CHECK(agp_st.say == SAY_KEPT && agp_st.lp_sbars[0][0] == 4, "%.0f bpm: one four-finger chord held four bars with vibrato: kept, 4 bars (%d)", TEMPO[i], agp_st.lp_sbars[0][0]);
    for (int fingers = 3; fingers <= 10; fingers += fingers == 3 ? 1 : 6) {
      fresh(TEMPO[i], AGL_CLICK_OFF);
      for (int b = 0; b < 8; b++) { double end = sec() + 4 * beat(); chord(fingers, CH[b & 3], 3.9 * beat()); until(end); }
      double t0 = sec(); nev = 0;
      agp_post(PE_KEEP, 0, 0); wait(32 * beat() - 0.01);
      int n = ons(t0, 1e9, 0, at, 64), want = 8 * fingers > 64 ? 64 : 8 * fingers;
      CHECK(agp_st.lp_sbars[0][0] == 8 && n == want, "%.0f bpm: eight bars, a new chord of %d fingers every bar: all of it kept (%d bars, %d notes, memory %d %%)",
            TEMPO[i], fingers, agp_st.lp_sbars[0][0], n, agp_st.lp_mem);
    }
  }
}

/* ---- B3: the player's own speed --------------------------------------------------------------------------------- */
typedef struct { const char *name; int n; double at[24]; double beats; } rhythm;   /* beats: how long it is, whole bars */
static const rhythm RH[] = {
  { "eight even beats", 8, { 0, 1, 2, 3, 4, 5, 6, 7 }, 8 },
  { "four even beats", 4, { 0, 1, 2, 3 }, 4 },
  { "a bar of eighths", 8, { 0, .5, 1, 1.5, 2, 2.5, 3, 3.5 }, 4 },
  { "two bars of eighths", 16, { 0, .5, 1, 1.5, 2, 2.5, 3, 3.5, 4, 4.5, 5, 5.5, 6, 6.5, 7, 7.5 }, 8 },
  { "a chord a bar, four bars", 4, { 0, 4, 8, 12 }, 16 },
  { "beat, beat, two eighths, beat", 10, { 0, 1, 2, 2.5, 3, 4, 5, 6, 6.5, 7 }, 8 },
  { "a backbeat riff with sixteenths", 12, { 0, .75, 1, 2, 2.5, 3, 4, 4.75, 5, 6, 6.5, 7 }, 8 },
  { "swung eighths", 12, { 0, 1, 1.667, 2, 3, 3.667, 4, 5, 5.667, 6, 7, 7.667 }, 8 },
  { "three and three and two", 6, { 0, 1.5, 3, 4, 5.5, 7 }, 8 },
  { "off the beat after the first", 8, { 0, 1.5, 2.5, 3.5, 4, 5.5, 6.5, 7.5 }, 8 },
  { "half notes and a turn", 7, { 0, 2, 4, 6, 6.5, 7, 7.5 }, 8 },
  { "a bar of sixteenths", 16, { 0, .25, .5, .75, 1, 1.25, 1.5, 1.75, 2, 2.25, 2.5, 2.75, 3, 3.25, 3.5, 3.75 }, 4 },
};
#define NRH (int)(sizeof RH / sizeof *RH)
/* It is played at bpm with hands that waver by ms, the app at app bpm; -> how far the loop's round is from what was meant,
   as a part of a beat (0: the first beat comes back just when it is due), < 0: nothing kept */
static double at_speed(const rhythm *r, double bpm, double app, double ms, int *tempo, int *bars)
{
  fresh((float)app, AGL_CLICK_OFF);
  double t0 = sec() + 0.05, b = 60 / bpm, now[24], heard[64];
  for (int i = 0; i < r->n; i++) now[i] = t0 + r->at[i] * b + gauss() * ms / 1000;
  for (int i = 0; i < r->n; i++) {
    double end = i + 1 < r->n ? now[i + 1] : t0 + r->beats * b;
    until(now[i]); key(7 + i % 5, 100); until(now[i] + (end - now[i]) * 0.8); key(7 + i % 5, 0);
  }
  wait(0.4);
  agp_post(PE_KEEP, 0, 0); block();
  *tempo = (int)(ag_prm.tempo + 0.5f); *bars = agp_st.lp_sbars[0][0];
  if (agp_st.say != SAY_KEPT) return -1;
  /* two whole rounds of it: the time from a round's first note to the next one's */
  double round = *bars * 4 * 60.0 / ag_prm.tempo, from = sec() + 0.001; nev = 0;
  wait(3 * round + 0.1);
  int n = ons(from, 1e9, 0, heard, 64);
  if (n < r->n + 1) return -1;
  double span = heard[r->n] - heard[0];
  return fabs(span / b - r->beats);
}
static void speed(int table, double app)
{
  static const int BPM[] = { 76, 84, 88, 92, 96, 100, 110, 120, 132 };
  int tempo, bars;
  for (int i = 0; i < 9; i++) {
    double off = at_speed(&RH[0], BPM[i], 100, 0, &tempo, &bars);
    CHECK(off >= 0 && off < 0.02 && bars == 2 && tempo == BPM[i], "eight even beats at %d, the app at 100: goes round evenly (%d bars at %d, the round %.3f beats off)", BPM[i], bars, tempo, off);
  }
  int good = 0, all = 0;
  for (int k = 0; k < NRH; k++) {
    int g = 0, a = 0;
    if (table) printf("     %-34s", RH[k].name);
    for (int i = 0; i < 9; i++) {
      int gi = 0;
      for (int j = 0; j < 6; j++) { double off = at_speed(&RH[k], BPM[i], app, 12, &tempo, &bars); if (off >= 0 && off < 0.12) gi++; }
      if (table) printf(" %d:%d/6(%d,%db)", BPM[i], gi, tempo, bars);
      g += gi; a += 6;
    }
    if (table) printf("\n");
    CHECK(g >= a * 9 / 10, "%s, at nine speeds, with hands that waver by 12 ms: the first beat comes back when it is due %d times of %d", RH[k].name, g, a);
    good += g; all += a;
  }
  printf("     (%d of %d in all)\n", good, all);
}

/* ---- B5: a muted loop let back in -------------------------------------------------------------------------------- */
static void muted(void)
{
  static const float TEMPO[3] = { 90, 100, 120 };
  for (int i = 0; i < 3; i++) {
    double at[8];
    fresh(TEMPO[i], AGL_CLICK_OFF);
    agp_post(PE_REC, 0, 0); block();
    wait(0.1); key(7, 100); wait(15.5 * beat()); key(7, 0); agp_post(PE_REC, 0, 0); wait(beat());
    CHECK(agp_st.lp_sbars[0][0] == 4, "%.0f bpm: one note four bars long (%d bars)", TEMPO[i], agp_st.lp_sbars[0][0]);
    ag_prm.tr[0].mute = 1; wait(16 * beat());
    while (agp_st.lp_pos[0] < 64 || agp_st.lp_pos[0] > 70) block();
    nev = 0; double t = sec();
    ag_prm.tr[0].mute = 0; wait(8 * beat());
    int n = ons(t, 1e9, 0, at, 8);
    CHECK(n == 1 && at[0] - t < 0.002, "muted, and let back in a bar into its note: heard at once (%.2f s)", n ? at[0] - t : -1.0);
  }
}

/* ---- B6: a first hit just before the count-in ends ------------------------------------------------------------------ */
static void early(void)
{
  static const float TEMPO[3] = { 90, 100, 120 };
  static const int EARLY[4] = { 20, 40, 60, 80 }, LONG[3] = { 30, 50, 80 };
  for (int i = 0; i < 3; i++) {
    int kept = 0, top = 0, all = 0;
    for (int e = 0; e < 4; e++) for (int l = 0; l < 3; l++) {
      double at[8];
      fresh(TEMPO[i], AGL_CLICK_REC); agp_post(PE_SELECT, 3, 0); block();
      agp_post(PE_REC, 3, 0); block();
      double start = sec() + 4 * beat() - 2 * BLK / SRATE;
      until(start - EARLY[e] / 1000.0); key(7, 110); wait(LONG[l] / 1000.0); key(7, 0);
      until(start + 3.6 * beat()); agp_post(PE_REC, 3, 0); until(start + 4 * beat() + 0.01);
      nev = 0; wait(8 * beat());
      int n = ons(0, 1e9, 3, at, 8); all++;
      if (n == 2) { kept++; if (fabs(at[0] - (start + 8 * beat())) < 0.004) top++; }
    }
    CHECK(kept == all && top == all, "%.0f bpm: a first drum hit 20 to 80 ms before the count-in ends, touching for 30 to 80 ms: %d of %d kept, %d on beat one", TEMPO[i], kept, all, top);
  }
  double at[8];
  fresh(100, AGL_CLICK_REC); agp_post(PE_REC, 0, 0); block(); wait(2 * beat()); key(7, 100); wait(0.1); key(7, 0); wait(2 * beat());
  key(9, 100); wait(0.2); key(9, 0); wait(2 * beat()); agp_post(PE_REC, 0, 0); wait(2 * beat()); nev = 0; wait(4 * beat());
  int n = ons(0, 1e9, 0, at, 8);
  CHECK(n == 1, "what was tried out earlier in the count-in is not in the loop (%d notes)", n);
}

/* ---- B7: a layer left open ------------------------------------------------------------------------------------------- */
static void open_layer(void)
{
  double at[512];
  fresh(160, AGL_CLICK_OFF);
  agp_post(PE_REC, 0, 0); block(); wait(0.05); key(0, 100); wait(0.1); key(0, 0); agp_post(PE_REC, 0, 0); wait(4 * beat());
  agp_post(PE_REC, 0, 0); block();
  /* one more note a round, each a little later in the bar and held over what comes next: a hundred rounds */
  int rounds = 100;
  for (int i = 0; i < rounds; i++) { wait(0.013 * i); key(1 + i % 20, 100); wait(0.05); key(1 + i % 20, 0); wait(4 * beat() - 0.013 * i - 0.05); }
  CHECK(agp_st.lp_st[0] == AGL_DUB && agp_st.say != SAY_FULL, "a layer left open over a one-bar loop for %d rounds: still open (state %d)", rounds, agp_st.lp_st[0]);
  agp_post(PE_REC, 0, 0); wait(4 * beat()); nev = 0; wait(8 * beat());
  int n = ons(0, 1e9, 0, at, 512);
  CHECK(agp_st.lp_layers[0] == 2 && n >= 2 * (rounds + 1) - 2 && n <= 2 * (rounds + 1) + 2, "closed: two layers, and every note of every round is in it (%d in two rounds)", n);
  agp_post(PE_REC, 0, 0); block();
  CHECK(agp_st.lp_st[0] == AGL_DUB, "and another layer can be laid (state %d)", agp_st.lp_st[0]);
}

/* ---- U1: the tempo that was there before ------------------------------------------------------------------------------- */
static void stay(void)
{
  int tempo, bars; double at[64];
  at_speed(&RH[0], 88, 100, 0, &tempo, &bars);
  uint32_t told = agp_st.lp_bpm_n;
  CHECK(tempo == 88 && agp_st.lp_was == 100.0f && agp_st.lp_bpm == 88.0f, "kept at 88: the tempo there was, 100, can be had back (%.0f)", agp_st.lp_was);
  nev = 0; agp_post(PE_STAY, 0, 0); block();
  CHECK(ag_prm.tempo == 100.0f && agp_st.lp_sbars[0][0] == 4 && agp_st.lp_m == 4 && agp_st.lp_was == 0 && agp_st.lp_bpm_n == told + 1,
        "asked for: 100 again, the loop on its bars (%d)", agp_st.lp_sbars[0][0]);
  wait(16 * beat() - 0.002);
  int n = ons(0, 1e9, 0, at, 64);
  CHECK(n == 8 && fabs(at[7] - at[0] - 7 * 60.0 / 88) < 0.005, "and it is played as it was, note for note (%d, the last after %.3f s)", n, n == 8 ? at[7] - at[0] : -1);
  at_speed(&RH[0], 88, 100, 0, &tempo, &bars);
  agp_post(PE_STEP, 0, 0); block();
  CHECK(ag_prm.tempo == 100.0f && !agp_st.lp_any && !agp_st.tp_run, "kept at 88 and undone: no loop, and the tempo is 100 again");
  agp_post(PE_STEP, 1, 0); block();
  CHECK(ag_prm.tempo == 88.0f && agp_st.lp_sbars[0][0] == 2 && agp_st.tp_run, "done again: the loop at 88, going round");
  /* eight bars, the longest a first loop can be */
  for (int fast = 0; fast < 2; fast++) {
    const double b = fast ? 60.0 / 120 : 60.0 / 88;
    fresh(100, AGL_CLICK_OFF);
    for (int i = 0; i < 32; i++) { double t = sec(); key(7 + i % 5, 100); wait(0.3); key(7 + i % 5, 0); until(t + b); }
    agp_post(PE_KEEP, 0, 0); block();
    const int kept = agp_st.lp_sbars[0][0], bpm = (int)ag_prm.tempo; const float was = agp_st.lp_was;
    agp_post(PE_STAY, 0, 0); block();
    if (fast) CHECK(kept == 8 && bpm == 120 && was == 100.0f && ag_prm.tempo == 100.0f && agp_st.lp_sbars[0][0] == 8 && agp_st.lp_m == 8, "eight bars at 120, the app at 100: kept, and 100 can be had back (%d bars at %d, then %d)", kept, bpm, agp_st.lp_sbars[0][0]);
    else CHECK(kept == 8 && bpm == 88 && was == 0 && ag_prm.tempo == 88.0f && agp_st.lp_sbars[0][0] == 8, "eight bars at 88 would be ten at 100, longer than a first loop can be: 100 is not offered (%d bars at %d)", kept, bpm);
  }
  /* a phrase that comes to rest on what it began with, on the line */
  fresh(100, AGL_CLICK_OFF);
  for (int i = 0; i < 9; i++) { double b = 60.0 / 92, t = sec(); key(i % 8 ? 7 + i : 7, 100); wait(0.3); key(i % 8 ? 7 + i : 7, 0); until(t + b); }
  agp_post(PE_KEEP, 0, 0); block(); nev = 0; wait(8 * beat());
  n = ons(0, 1e9, 0, at, 64);
  CHECK(agp_st.lp_sbars[0][0] == 2 && ag_prm.tempo == 92.0f && n == 8, "eight beats and the first one again: two bars, not four with a hole (%d bars, %d notes)", agp_st.lp_sbars[0][0], n);
  /* one chord, no speed to find: the tempo stays */
  fresh(100, AGL_CLICK_OFF); chord(4, CH[0], 8.3 * beat()); wait(1.0); nev = 0;
  agp_post(PE_KEEP, 0, 0); block();
  n = ons(0, 1e9, 0, at, 64);
  CHECK(ag_prm.tempo == 100.0f && agp_st.lp_sbars[0][0] == 2 && n == 4, "one chord held a little over two bars: 2 bars at 100, and it sounds at once when it is kept a second later (%d bars, %d notes)", agp_st.lp_sbars[0][0], n);
}

/* ---- U2: Undo and Redo ---------------------------------------------------------------------------------------------------- */
#define CAP 800000
static uint8_t IM[70][CAP]; static int in[70];
static int image(uint8_t *p)                         /* the song, but for the slot each track is at (no change to a loop) */
{
  int n = agp_song_size();
  if (n > CAP || agp_song_read(0, p, n) != n) return -1;
  memset(p + 12, 0, 4);
  return n;
}
static void lay(int t, int notes)                    /* REC, some notes, REC, till it has closed */
{
  agp_post(PE_SELECT, t, 0); agp_post(PE_REC, t, 0); block();
  if (agp_st.lp_rec != t) return;
  for (int i = 0; i < notes; i++) { key((int)(rnd() * 24), 100); wait(rnd() * 0.12); key((int)(rnd() * 24), 0); if (rnd() < 0.5) for (int k = 0; k < 27; k++) key(k, 0); wait(rnd() * 0.05); }
  for (int k = 0; k < 27; k++) key(k, 0);
  agp_post(PE_REC, t, 0); block();
  for (int i = 0; i < 100000 && agp_st.lp_rec >= 0; i++) block();
}
static void undo_all(int runs)
{
  double at[64];
  fresh(160, AGL_CLICK_OFF);
  lay(0, 6); block();
  int a = image(IM[0]);
  agp_post(PE_CLEAR, 0, 0); block();
  CHECK(!agp_st.lp_any && !agp_st.tp_run && agp_st.lp_mem == 0, "a loop cleared: nothing there, and its room is free");
  agp_post(PE_STEP, 0, 0); block(); nev = 0; wait(4 * beat() * agp_st.lp_bars[0]);
  int n = ons(0, 1e9, 0, at, 64);
  CHECK(image(IM[1]) == a && !memcmp(IM[0], IM[1], (size_t)a) && agp_st.tp_run && n >= 6, "Undo: it is back as it was, and plays (%d notes)", n);
  /* two loops running; one cleared and brought back a while later is still in step */
  fresh(120, AGL_CLICK_OFF);
  agp_post(PE_REC, 0, 0); block(); wait(0.02); key(7, 100); wait(0.1); key(7, 0); agp_post(PE_REC, 0, 0); wait(4 * beat());
  agp_post(PE_SELECT, 1, 0); while (agp_st.tp_beat != 1) block(); while (agp_st.tp_beat == 1) block();
  agp_post(PE_REC, 1, 0); block(); key(9, 100); wait(0.1); key(9, 0); wait(3.5 * beat()); agp_post(PE_REC, 1, 0); wait(5 * beat());
  nev = 0; wait(4 * beat()); double x0[4], x1[4]; int n0 = ons(0, 1e9, 0, x0, 4), n1 = ons(0, 1e9, 1, x1, 4); double gap = fmod(x1[0] - x0[0] + 8, 2.0);
  agp_post(PE_CLEAR, 1, 0); wait(5.37 * beat()); agp_post(PE_STEP, 0, 0); wait(4 * beat()); nev = 0; wait(4 * beat());
  int m0 = ons(0, 1e9, 0, x0, 4), m1 = ons(0, 1e9, 1, x1, 4);
  CHECK(n0 == 1 && n1 == 1 && m0 == 1 && m1 == 1 && fabs(fmod(x1[0] - x0[0] + 8, 2.0) - gap) < 0.002, "one of two loops cleared and brought back five beats later: as far from the other as it was (%.3f, %.3f s)", gap, fmod(x1[0] - x0[0] + 8, 2.0));
  /* a keep taken back on its own track while another one is being laid: that take goes on */
  fresh(120, AGL_CLICK_OFF);
  lay(2, 4); wait(6 * beat());
  agp_post(PE_SELECT, 0, 0); key(7, 100); wait(0.3); key(7, 0); wait(0.2); agp_post(PE_KEEP, 0, 0); block();
  const int kept = agp_st.lp_sbars[0][0];
  agp_post(PE_SELECT, 1, 0); agp_post(PE_REC, 1, 0); block(); key(9, 100); wait(0.2); key(9, 0);
  agp_post(PE_UNDO, 0, 0); block();
  CHECK(kept > 0 && agp_st.lp_sbars[0][0] == 0 && agp_st.lp_rec == 1 && agp_st.say == SAY_UNDONE, "a keep taken back while another track is recorded: the keep goes, the take goes on (%d bars, then %d; laid: %d)", kept, agp_st.lp_sbars[0][0], agp_st.lp_rec);
  agp_post(PE_REC, 1, 0); wait(8 * beat());
  CHECK(agp_st.lp_st[1] == AGL_PLAY, "and closes as a loop");
  /* a long layer taken off while the memory is short, most of the rest held by what was cleared before */
  fresh(120, AGL_CLICK_OFF);
  static const int TEN[10] = { 48, 50, 52, 53, 55, 57, 59, 60, 62, 64 };
  agp_post(PE_REC, 0, 0); block(); key(7, 100); wait(0.2); key(7, 0); wait(15.5); agp_post(PE_REC, 0, 0); wait(1);
  agp_post(PE_REC, 0, 0); block(); chord(10, TEN, 10.5); agp_post(PE_REC, 0, 0); block();
  for (int t = 1; t < 4; t++) {
    agp_post(PE_SELECT, t, 0); agp_post(PE_REC, t, 0); block(); chord(10, TEN, 10.5); agp_post(PE_REC, t, 0);
    for (int i = 0; i < 100000 && agp_st.lp_rec >= 0; i++) block();
    if (t == 1) { agp_post(PE_CLEAR, 1, 0); block(); }
  }
  a = image(IM[0]);
  const int layers = agp_st.lp_layers[0], mem = agp_st.lp_mem;
  agp_post(PE_UNDO, 0, 0); block();
  const int off = agp_st.lp_layers[0], can = agp_st.lp_undo;
  agp_post(PE_STEP, 0, 0); block();
  CHECK(layers == 2 && off == 1 && can && agp_st.lp_layers[0] == 2 && image(IM[1]) == a && !memcmp(IM[0], IM[1], (size_t)a),
        "a long layer taken off while memory is short (%d %% in loops): older changes are forgotten for it, and it comes back (%d, %d, %d layers)", mem, layers, off, agp_st.lp_layers[0]);
  /* "Clear all loops" as the screens do it: everything goes, and each track goes back to its first place */
  fresh(160, AGL_CLICK_OFF);
  for (int t = 0; t < 2; t++) { agp_post(PE_QUEUE, t, 3); block(); }
  lay(0, 4); lay(1, 4); wait(8 * beat());
  a = image(IM[0]);
  agp_post(PE_CLEAR_ALL, 0, 0); agp_post(PE_QUEUE, 0, 0); agp_post(PE_QUEUE, 1, 0); block();
  const int away = agp_st.lp_slot[0] == 0 && agp_st.lp_slot[1] == 0 && !agp_st.lp_any;
  agp_post(PE_STEP, 0, 0); block(); nev = 0; wait(16 * beat());
  CHECK(away && agp_st.lp_slot[0] == 3 && agp_st.lp_slot[1] == 3 && image(IM[1]) == a && !memcmp(IM[0], IM[1], (size_t)a) && ons(0, 1e9, 0, at, 64) >= 4 && ons(0, 1e9, 1, at, 64) >= 4,
        "two tracks at their fourth loop, all cleared and sent to the first place; Undo: both are at the fourth again, and play");
  /* anything, in any order: after every change the song is noted; then Undo goes back through all of them, Redo forward */
  int bad = 0, steps = 0, cleared = 0;
  for (int r = 0; r < runs && !bad; r++) {
    seed = 77 + (uint32_t)r * 131; fresh(240, AGL_CLICK_OFF);
    int k = 0;
    in[0] = image(IM[0]);
    for (int i = 0; i < 40 && k < 60; i++) {
      int t = (int)(rnd() * 4), what = (int)(rnd() * 12); uint32_t rev = agp_song_rev();
      if (what < 5) lay(t, 1 + (int)(rnd() * 12));
      else if (what < 7) { agp_post(PE_SELECT, t, 0); for (int q = 0; q < 5; q++) { key(q * 3, 90); wait(0.05 + rnd() * 0.2); key(q * 3, 0); } agp_post(PE_KEEP, t, 0); block(); }
      else if (what == 7) { agp_post(PE_CLEAR, t, 0); block(); }
      else if (what == 8) { agp_post(PE_CLEAR_SLOT, t, (int)(rnd() * 4)); block(); }
      else if (what == 9) { agp_post(PE_UNDO, t, 0); block(); }
      else if (what == 10) { agp_post(PE_QUEUE, t, (int)(rnd() * 4)); wait(5 * beat()); continue; }
      else if (rnd() < 0.3) { agp_post(PE_CLEAR_ALL, 0, 0); block(); cleared++; }
      if (agp_song_rev() == rev) continue;
      if (agp_st.lp_redo) { k--; continue; }         /* (a track's own UNDO right after its keep is the same step back) */
      k++; in[k] = image(IM[k]);
      if (in[k] == in[k - 1] && !memcmp(IM[k], IM[k - 1], (size_t)in[k])) k--;   /* (a clear of nothing) */
    }
    const int over = agp_st.lp_redo;                 /* (the last change was a step back itself) */
    for (int way = 0; way < 2 && !bad; way++) {
      for (int j = k - 1; j >= 0; j--) { agp_post(PE_STEP, 0, 0); if (rnd() < 0.3) wait(rnd()); else block(); steps++; if (image(IM[69]) != in[j] || memcmp(IM[69], IM[j], (size_t)in[j])) { bad = 1; printf("     run %d: undo to %d of %d is another song\n", r, j, k); break; } }
      if (!bad && agp_st.lp_undo) { bad = 1; printf("     run %d: something is left to undo\n", r); }
      for (int j = 1; j <= k && !bad; j++) { agp_post(PE_STEP, 1, 0); if (rnd() < 0.3) wait(rnd()); else block(); steps++; if (image(IM[69]) != in[j] || memcmp(IM[69], IM[j], (size_t)in[j])) { bad = 2; printf("     run %d: redo to %d of %d is another song\n", r, j, k); break; } }
      if (!bad && !over && agp_st.lp_redo) { bad = 1; printf("     run %d: something is left to do again\n", r); }
    }
    agp_song_load(0, 0); block();
    if (agp_st.lp_mem || agp_st.lp_undo || agp_st.lp_redo) { bad = 1; printf("     run %d: a song put in: %d %% of the memory is gone\n", r, agp_st.lp_mem); }
  }
  CHECK(!bad && steps > 20 * runs && cleared, "loops, layers, keeps, clears, everything cleared, in any order on any track and slot: Undo back through all of it and Redo forward, twice, each song byte for byte (%d steps in %d runs)", steps, runs);
}

int main(int argc, char **argv)
{
  int table = argc > 1 && !strcmp(argv[1], "table");
  expressive(); speed(table, 100); if (table) { speed(1, 120); speed(1, 85); } muted(); early(); open_layer(); stay(); undo_all(table ? 200 : 25);
  printf("%d of %d checks passed\n", checks - fails, checks);
  return fails != 0;
}
