/* AFTERGLOW – the loops (0.4) on the bench: REC, the count-in and its clicks, the first loop's bars, a second track's,
 * layers, UNDO, CLEAR, PLAY and stop, the TEMPO knob, a loop through Smart Chords and the arp, a muted track, a loop
 * that runs out of memory, and how tight a loop's notes come round (to the sample, from the engine's output).
 * Not part of the firmware.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *   cc -O2 -std=c99 -DAG_NOTE_HOOK=lt_note -I app -o build/looptest bench/looptest.c app/ag_play.c app/ag_engine.c \
 *      app/ag_bank.c -lm && build/looptest */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "ag_play.h"

static int fails, checks;
static void check(int ok, const char *what) { checks++; if (!ok) { fails++; printf("FAIL %s\n", what); } else printf("ok   %s\n", what); }
static char msg[256];
#define CHECK(c, ...) do { snprintf(msg, sizeof msg, __VA_ARGS__); check((c), msg); } while (0)

#define SRATE 44100.0f
#define BLK 256
/* ---- every note asked of the engine -------------------------------------------------------------------------- */
typedef struct { int blk, on; uint32_t id; int track, note; float v; } ev_t;
#define EVN 200000
static ev_t EV[EVN];
static int nev, blk;
void lt_note(int on, uint32_t id, int track, int note, float v)
{
  if (nev < EVN) { ev_t *e = &EV[nev++]; e->blk = blk; e->on = on; e->id = id; e->track = track; e->note = note; e->v = v; }
}
/* ---- the output, kept for the onsets ------------------------------------------------------------------------- */
#define OUTN (44100 * 40)
static float OUT[OUTN];
static long outn;
static float L[BLK], R[BLK];
static float blk_peak;
static void block(void)
{
  agp_block(BLK);
  ag_block_begin(BLK); ag_block_voices(0, AG_SPLIT, 0); ag_block_voices(AG_SPLIT, AG_VOICES, 1); ag_block_end(L, R);
  blk_peak = 0;
  for (int i = 0; i < BLK; i++) {
    float a = fabsf(L[i]); if (a > blk_peak) blk_peak = a;
    if (outn < OUTN) OUT[outn++] = L[i];
  }
  blk++;
}
static void blocks(int n) { for (int i = 0; i < n; i++) block(); }
static float srate = SRATE;                         /* (the last check runs at the iPad's 48 kHz) */
static double beat_blocks(void) { return srate * 60.0 / (double)ag_prm.tempo / BLK; }   /* blocks a beat */
static void wait_beats(double b) { blocks((int)(b * beat_blocks() + 0.5)); }
static void key(int k, int vel) { agp_post(PE_KEY, k, vel); }
static int ons(int from, int to, int track, int *note, int *at, int max)   /* the notes started in blocks [from, to) */
{
  int n = 0;
  for (int i = 0; i < nev && n < max; i++)
    if (EV[i].on && EV[i].blk >= from && EV[i].blk < to && (track < 0 || EV[i].track == track)) { if (note) note[n] = EV[i].note; if (at) at[n] = EV[i].blk; n++; }
  return n;
}
static int sounding(void) { int n = 0; for (int i = 0; i < AG_VOICES; i++) if (ag_st.v_track[i] >= 0) n++; return n; }

static void reset(int click)
{
  ag_engine_init(srate); agp_init(srate);
  agp_post(PE_PANIC, 0, 0); blocks(2);
  memset((void *)&agp_set, 0, sizeof agp_set);
  ag_prm.tr[0].sound = 0; ag_prm.tr[1].sound = 21; ag_prm.tr[2].sound = 10; ag_prm.tr[3].sound = 28;   /* AFTERGLOW, WARM PAD, SUB PRESS, GLOW 808 */
  for (int t = 0; t < AG_TRACKS; t++) { ag_prm.tr[t].level = 0.8f; ag_prm.tr[t].mute = 0; ag_prm.tr[t].m[0] = ag_prm.tr[t].m[1] = ag_prm.tr[t].m[2] = 0.5f; }
  ag_prm.volume = 0.8f; ag_prm.space = 0.0f; ag_prm.tempo = 120.0f;
  agp_set.scale = 1; agp_set.click = click; agp_set.key_press = 1;
  for (int t = 0; t < AG_TRACKS; t++) {
    agp_set.ch[t].type = AGC_SCALE; agp_set.ch[t].cplx = AGC_TRIAD;
    agp_set.arp[t].preset = 0; agp_set.arp[t].density = 50; agp_set.arp[t].octaves = 1;
  }
  agp_post(PE_SELECT, 0, 0); blocks(4);
  nev = 0; outn = 0;
}

/* a short, sharp sound's onsets in OUT (a rise over a quiet stretch), to the sample */
static int onsets(long from, long to, long *at, int max)
{
  int n = 0; long quiet = 100000;
  for (long i = from; i < to && i < outn && n < max; i++) {
    float a = fabsf(OUT[i]);
    if (a < 0.002f) { quiet++; continue; }
    if (quiet > 2000 && a >= 0.02f) at[n++] = i;
    if (a >= 0.02f) quiet = 0;
  }
  return n;
}

int main(void)
{
  /* ---------------------------------------------------------------- the count-in and the first loop */
  reset(AGL_CLICK_REC);
  int b0 = blk;
  agp_post(PE_REC, 0, 0); blocks(1);
  CHECK(agp_st.lp_st[0] == AGL_ARMED && agp_st.tp_count == 4 && !agp_st.tp_run, "REC with the clock stopped: track 1 armed, a count-in of 4 beats (got st %d count %d run %d)", agp_st.lp_st[0], agp_st.tp_count, agp_st.tp_run);
  /* the clicks: one a beat, the first higher (an accent): find them in the output */
  {
    long at[8]; int n = onsets(0, outn + (long)(4.2 * beat_blocks() * BLK), at, 8);
    wait_beats(3.9);
    n = onsets(0, outn, at, 8);
    CHECK(n == 4, "the count-in: 4 clicks before the take (heard %d)", n);
    if (n >= 2) { double gap = (double)(at[1] - at[0]) / SRATE; CHECK(fabs(gap - 0.5) < 0.002, "a click a beat at 120 (%.4f s apart)", gap); }
    CHECK(agp_st.lp_st[0] == AGL_ARMED, "still armed in the count-in's last beat");
  }
  while (agp_st.lp_st[0] == AGL_ARMED && blk - b0 < 2000) block();
  int top = blk - 1;                                  /* the block the take began in (the clock's top) */
  CHECK(agp_st.lp_st[0] == AGL_REC && agp_st.tp_run, "after a bar: the take runs (st %d)", agp_st.lp_st[0]);
  CHECK(fabs((top - b0) - 4 * beat_blocks()) <= 2, "the take begins a bar after REC (%d blocks, a bar is %.1f)", top - b0, 4 * beat_blocks());
  /* lay: C4 on 1, Eb4 on 2, G4 on 3.5 of bar 1, then Bb4 on 1 of bar 2 */
  int k_c = 7, k_eb = 10, k_g = 14, k_bb = 17;
  int lay_at[4];
  nev = 0;
  lay_at[0] = blk; key(k_c, 100); blocks(10); key(k_c, 0);
  blocks((int)(1.0 * beat_blocks()) - 10);
  lay_at[1] = blk; key(k_eb, 90); blocks(10); key(k_eb, 0);
  blocks((int)(2.5 * beat_blocks()) - (int)(1.0 * beat_blocks()) - 10);
  lay_at[2] = blk; key(k_g, 80); blocks(20); key(k_g, 0);
  while (blk < top + 1 + (int)(4.0 * beat_blocks() + 0.5)) block();
  lay_at[3] = blk; key(k_bb, 110); blocks(30); key(k_bb, 0);
  /* close at 2.2 bars: the bar line nearest is 2: it closes now */
  while (blk < top + (int)(8.8 * beat_blocks())) block();
  agp_post(PE_REC, 0, 0); blocks(1);
  CHECK(agp_st.lp_st[0] == AGL_PLAY && agp_st.lp_bars[0] == 2, "REC at 2.2 bars: a 2-bar loop, playing (st %d bars %d)", agp_st.lp_st[0], agp_st.lp_bars[0]);
  CHECK(agp_st.lp_layers[0] == 1, "one layer (%d)", agp_st.lp_layers[0]);
  /* its next time round: the same notes, a loop's length later (the first time round: those after REC closed it) */
  {
    int L = (int)(8 * beat_blocks() + 0.5), note[16], at[16];
    int from = top + L, n;
    while (blk < from + L) block();
    n = ons(top + (int)(8.8 * beat_blocks()) + 1, from + L - 1, 0, note, at, 16);
    CHECK(n == 3 && note[0] == 63, "the time round it closed in: the 3 notes after it closed (%d, from %d)", n, n ? note[0] : -1);
    from += L;
    while (blk < from + L) block();
    n = ons(from - 1, from + L - 1, 0, note, at, 16);
    CHECK(n == 4, "the next time round: 4 notes (%d)", n);
    for (int i = 0; i < 4; i++) lay_at[i] += L;
    int want[4] = { 60, 63, 67, 70 }, okn = n == 4, okt = n == 4;
    for (int i = 0; i < n && i < 4; i++) { okn &= note[i] == want[i]; okt &= abs(at[i] - (lay_at[i] + L)) <= 1; }
    CHECK(okn, "the same notes, in order (%d %d %d %d)", note[0], note[1], note[2], note[3]);
    CHECK(okt, "each a loop's length after it was laid (+-1 block: %d %d %d %d)", n > 0 ? at[0] - lay_at[0] - L : 99, n > 1 ? at[1] - lay_at[1] - L : 99, n > 2 ? at[2] - lay_at[2] - L : 99, n > 3 ? at[3] - lay_at[3] - L : 99);
    /* the third time round too */
    from += L;
    while (blk < from + L) block();
    n = ons(from - 1, from + L - 1, 0, note, at, 16);
    CHECK(n == 4 && note[0] == 60 && note[3] == 70, "and the time after (%d notes)", n);
  }
  /* ---------------------------------------------------------------- a layer over it, and UNDO */
  {
    int L = (int)(8 * beat_blocks() + 0.5);
    agp_post(PE_REC, 0, 0); blocks(1);
    CHECK(agp_st.lp_st[0] == AGL_DUB, "REC on a track with a loop: a layer over it (st %d)", agp_st.lp_st[0]);
    int lay = blk; key(k_eb + 12, 100); blocks(15); key(k_eb + 12, 0);   /* Eb5 */
    blocks(40);
    agp_post(PE_REC, 0, 0); blocks(1);
    CHECK(agp_st.lp_st[0] == AGL_PLAY && agp_st.lp_layers[0] == 2, "REC again: the layer closes (layers %d)", agp_st.lp_layers[0]);
    int note[16], at[16], n, from = blk;
    while (blk < from + L + 2) block();
    n = ons(from, blk, 0, note, at, 16);
    int got75 = 0;
    for (int i = 0; i < n; i++) if (note[i] == 75) { got75++; CHECK(abs(at[i] - (lay + L)) <= 1, "the layer's note comes a loop after it was laid (%+d blocks)", at[i] - lay - L); }
    CHECK(n == 5 && got75 == 1, "the next time round: the 4 notes and the layer's (%d notes, Eb5 %d)", n, got75);
    agp_post(PE_UNDO, 0, 0); blocks(1);
    CHECK(agp_st.lp_layers[0] == 1, "UNDO: the layer taken off (layers %d)", agp_st.lp_layers[0]);
    from = blk;
    while (blk < from + L + 2) block();
    n = ons(from, blk, 0, note, at, 16);
    got75 = 0; for (int i = 0; i < n; i++) got75 += note[i] == 75;
    CHECK(n == 4 && !got75, "and the time round after: the 4 notes only (%d, Eb5 %d)", n, got75);
  }
  /* ---------------------------------------------------------------- a second track, laid mid-loop */
  {
    int L = (int)(8 * beat_blocks() + 0.5);
    agp_post(PE_SELECT, 2, 0); blocks(1);             /* SUB PRESS */
    wait_beats(1.3);                                  /* (somewhere in the loop, not on its top) */
    agp_post(PE_REC, 2, 0); blocks(1);
    CHECK(agp_st.lp_st[2] == AGL_REC, "REC on track 3 while the loop plays: its take begins at once (st %d)", agp_st.lp_st[2]);
    int lay = blk; key(0, 100); blocks(30); key(0, 0);   /* F3 -> a bass an octave down */
    while (blk < lay + L - 30) block();               /* about one loop long */
    agp_post(PE_REC, 2, 0); blocks(1);
    CHECK(agp_st.lp_st[2] == AGL_REC && agp_st.lp_target == 2, "REC a little short of one time round: it closes at 2 bars, as long as the first (target %d)", agp_st.lp_target);
    while (agp_st.lp_st[2] == AGL_REC && blk < lay + 2 * L) block();
    CHECK(agp_st.lp_st[2] == AGL_PLAY && agp_st.lp_bars[2] == 2, "and it did (bars %d)", agp_st.lp_bars[2]);
    int note[16], at[16], n;
    while (blk < lay + 2 * L + 5) block();
    n = ons(lay + L - 3, lay + L + 3, 2, note, at, 16);
    CHECK(n == 1 && abs(at[0] - (lay + L)) <= 1, "its note comes round where it was laid (%d notes, %+d blocks)", n, n ? at[0] - lay - L : 99);
    n = ons(lay + 2 * L - 3, lay + 2 * L + 3, 2, note, at, 16);
    CHECK(n == 1, "and again a time round later (%d)", n);
  }
  /* ---------------------------------------------------------------- the TEMPO knob: a loop follows it */
  {
    int note[32], at[32], n;
    ag_prm.tempo = 60.0f;
    int from = blk;
    blocks((int)(8 * beat_blocks()) * 2 + 4);         /* (two times round at 60) */
    n = ons(from, blk, 0, note, at, 32);
    int gap = -1;
    for (int i = 0; i + 1 < n; i++) if (note[i] == 60 && note[i + 1] == 63) { gap = at[i + 1] - at[i]; break; }
    CHECK(gap > 0 && fabs(gap - beat_blocks()) <= 1.5, "TEMPO 60: a beat between C and Eb is a second now (%d blocks, want %.1f)", gap, beat_blocks());
    ag_prm.tempo = 120.0f;
    blocks(10);
  }
  /* ---------------------------------------------------------------- PLAY stops them, and starts them from the top */
  {
    agp_post(PE_TRANSPORT, 0, 0); blocks(1);
    CHECK(!agp_st.tp_run, "PLAY: the loops stop");
    blocks(200);
    int n = ons(blk - 150, blk, -1, 0, 0, 8);
    CHECK(n == 0 && sounding() == 0, "nothing plays while stopped (%d notes, %d voices)", n, sounding());
    int st = blk;
    agp_post(PE_TRANSPORT, 1, 0); blocks(1);
    CHECK(agp_st.tp_run, "PLAY again: they play");
    int note[8], at[8];
    blocks(5);
    n = ons(st, blk, 0, note, at, 8);
    CHECK(n >= 1 && note[0] == 60 && at[0] - st <= 1, "from the top: the first note where it was laid, a block in (%d, block %+d)", n ? note[0] : -1, n ? at[0] - st : 99);
  }
  /* ---------------------------------------------------------------- a muted track's loop goes round unheard */
  {
    ag_prm.tr[0].mute = 1;
    int from = blk; blocks((int)(8 * beat_blocks()) + 2);
    CHECK(ons(from, blk, 0, 0, 0, 8) == 0, "a muted track: its loop starts no note");
    ag_prm.tr[0].mute = 0;
    from = blk; blocks((int)(8 * beat_blocks()) + 2);
    CHECK(ons(from, blk, 0, 0, 0, 8) == 4, "unmuted: its 4 notes again");
  }
  /* ---------------------------------------------------------------- a loop plays through Smart Chords as the keys do */
  {
    agp_set.ch[0].on = 1;
    blocks(2);
    int from = blk; blocks((int)(8 * beat_blocks()) + 2);
    int n = ons(from, blk, 0, 0, 0, 32);
    CHECK(n == 12, "SEQ on under the loop: each of its 4 touches plays a triad (%d notes)", n);
    agp_set.ch[0].on = 0;
    blocks(2);
  }
  /* ---------------------------------------------------------------- CLEAR, and the clock stops with the last loop */
  {
    agp_post(PE_CLEAR, 2, 0); blocks(1);
    CHECK(agp_st.lp_st[2] == AGL_EMPTY && agp_st.lp_bars[2] == 0 && agp_st.tp_run, "CLEAR track 3: its loop goes, the others play on");
    agp_post(PE_CLEAR_ALL, 0, 0); blocks(1);
    CHECK(!agp_st.lp_any && !agp_st.tp_run && agp_st.lp_mem == 0, "CLEAR ALL: no loop, the clock stops, the memory free (mem %d)", agp_st.lp_mem);
  }
  /* ---------------------------------------------------------------- a take closed early waits for its bar line */
  {
    reset(AGL_CLICK_OFF);
    agp_post(PE_REC, 0, 0); blocks(1);
    CHECK(agp_st.lp_st[0] == AGL_REC && agp_st.tp_run, "CLICK OFF: REC lays at once, no count-in");
    int t0 = blk - 1;
    key(7, 100); blocks(20); key(7, 0);
    while (blk < t0 + (int)(10.8 * beat_blocks())) block();   /* 2.7 bars */
    agp_post(PE_REC, 0, 0); blocks(1);
    CHECK(agp_st.lp_st[0] == AGL_REC && agp_st.lp_target == 3, "REC at 2.7 bars: it closes on bar 3's end (target %d)", agp_st.lp_target);
    while (agp_st.lp_st[0] == AGL_REC && blk < t0 + 3000) block();
    CHECK(agp_st.lp_bars[0] == 3 && fabs((blk - t0) - 12 * beat_blocks()) <= 2, "and it did, at 3 bars (%d bars, %d blocks)", agp_st.lp_bars[0], blk - t0);
  }
  /* ---------------------------------------------------------------- the first loop closes by itself at 8 bars */
  {
    reset(AGL_CLICK_OFF);
    agp_post(PE_REC, 0, 0); blocks(1);
    key(7, 100); blocks(20); key(7, 0);
    blocks((int)(33 * beat_blocks()));
    CHECK(agp_st.lp_st[0] == AGL_PLAY && agp_st.lp_bars[0] == AGL_MAX_BARS, "left laying: it closes by itself at %d bars (%d)", AGL_MAX_BARS, agp_st.lp_bars[0]);
  }
  /* ---------------------------------------------------------------- a key's press, laid and played back */
  {
    reset(AGL_CLICK_OFF);
    agp_post(PE_REC, 0, 0); blocks(1);
    int t0 = blk - 1;
    key(7, 100); blocks(4);
    for (int p = 10; p <= 120; p += 10) { agp_post(PE_KPRESS, 7, p); blocks(3); }
    blocks(60); key(7, 0);
    while (blk < t0 + (int)(3.5 * beat_blocks())) block();
    agp_post(PE_REC, 0, 0); blocks(1);                /* 1 bar */
    while (agp_st.lp_st[0] == AGL_REC && blk < t0 + 1000) block();
    CHECK(agp_st.lp_bars[0] == 1, "a 1-bar loop (%d)", agp_st.lp_bars[0]);
    int L = (int)(4 * beat_blocks() + 0.5);
    while (blk < t0 + L + 4 + 12 * 3 + 10) block();
    float pr = -1; for (int i = 0; i < AG_VOICES; i++) if (ag_st.v_track[i] == 0 && ag_st.v_note[i] == 60) pr = ag_st.v_press[i];
    CHECK(pr > 0.8f, "the press comes round with it (the voice presses %.2f)", pr);
  }
  /* ---------------------------------------------------------------- the arp steps on the loops' clock: each time round alike */
  {
    reset(AGL_CLICK_OFF);
    agp_set.arp[1].on = 1;
    agp_post(PE_SELECT, 1, 0); blocks(2);
    agp_post(PE_REC, 1, 0); blocks(1);
    int t0 = blk - 1;
    key(7, 100); key(10, 100); key(14, 100);          /* C Eb G held a bar */
    while (blk < t0 + (int)(3.9 * beat_blocks())) block();
    key(7, 0); key(10, 0); key(14, 0);
    while (blk < t0 + (int)(4.2 * beat_blocks())) block();
    agp_post(PE_REC, 1, 0); blocks(1);
    CHECK(agp_st.lp_bars[1] == 1, "an arp's bar laid (%d bars)", agp_st.lp_bars[1]);
    int L = (int)(4 * beat_blocks() + 0.5), n1, n2, a1[64], a2[64], m1[64], m2[64];
    int p1 = t0 + 2 * L, p2 = t0 + 3 * L;
    while (blk < p2 + L) block();
    n1 = ons(p1 - 2, p1 + L - 2, 1, m1, a1, 64);
    n2 = ons(p2 - 2, p2 + L - 2, 1, m2, a2, 64);
    int same = n1 == n2 && n1 > 8;
    for (int i = 0; same && i < n1; i++) same = m1[i] == m2[i] && abs((a1[i] - p1) - (a2[i] - p2)) <= 1;
    if (!same || getenv("LT_V")) {
      printf("  pass 2:"); for (int i = 0; i < n1; i++) printf(" %d@%d", m1[i], a1[i] - p1); printf("\n");
      printf("  pass 3:"); for (int i = 0; i < n2; i++) printf(" %d@%d", m2[i], a2[i] - p2); printf("\n");
    }
    CHECK(same, "the arp plays the loop's chord alike each time round (%d and %d notes)", n1, n2);
    double sp = n1 > 1 ? (double)(a1[n1 - 1] - a1[0]) / (n1 - 1) : 0;
    CHECK(n1 > 1 && fabs(sp - beat_blocks() / 4) < 1.0, "in sixteenths of the tempo (%.2f blocks apart, want %.2f)", sp, beat_blocks() / 4);
  }
  /* ---------------------------------------------------------------- tight: a kick comes round to the sample */
  {
    reset(AGL_CLICK_OFF);
    agp_post(PE_SELECT, 3, 0); blocks(2);
    agp_post(PE_REC, 3, 0); blocks(1);
    int t0 = blk - 1;
    blocks(37); key(0, 120); blocks(3); key(0, 0);    /* a kick some way into the bar */
    while (blk < t0 + (int)(3.9 * beat_blocks())) block();
    agp_post(PE_REC, 3, 0); blocks(1);
    long l0 = outn;
    blocks((int)(4 * 4 * beat_blocks()));             /* four times round */
    long at[8]; int n = onsets(l0, outn, at, 8);
    double Lf = 4.0 * SRATE * 60.0 / 120.0, worst = 0;
    for (int i = 1; i < n; i++) { double d = fabs((double)(at[i] - at[i - 1]) - Lf); if (d > worst) worst = d; }
    CHECK(n >= 3 && worst <= 40.0, "a kick comes round every %.0f samples, %d times, the worst %.0f samples off (want 40 or less)", Lf, n, worst);
  }
  /* ---------------------------------------------------------------- memory: a flood of moves fills it; the take closes cleanly */
  {
    reset(AGL_CLICK_OFF);
    agp_post(PE_REC, 0, 0); blocks(1);
    for (int k = 0; k < 4; k++) key(1 + 2 * k, 100);
    int full = 0;
    for (int i = 0; i < 2600 && agp_st.lp_st[0] == AGL_REC; i++) {
      for (int k = 0; k < 4; k++) agp_post(PE_KPRESS, 1 + 2 * k, (i & 1) ? 120 : 5);
      block();
      if (agp_st.lp_mem >= 99) full = 1;
    }
    for (int k = 0; k < 4; k++) key(1 + 2 * k, 0);
    blocks(10);
    CHECK(full && agp_st.lp_st[0] == AGL_PLAY, "the memory fills: the take closes by itself (mem %d, st %d)", agp_st.lp_mem, agp_st.lp_st[0]);
    blocks((int)(8 * 4 * beat_blocks()));
    agp_post(PE_TRANSPORT, 0, 0); blocks(400);
    CHECK(sounding() == 0, "stopped: no note hangs (%d voices)", sounding());
    agp_post(PE_REC, 1, 0); blocks(1);
    CHECK(agp_st.lp_st[1] == AGL_EMPTY, "no room: REC on another track is refused (st %d)", agp_st.lp_st[1]);
    agp_post(PE_CLEAR_ALL, 0, 0); blocks(1);
    CHECK(agp_st.lp_mem == 0, "CLEAR ALL frees it (%d)", agp_st.lp_mem);
  }
  /* ---------------------------------------------------------------- UNDO in a take calls it off; the clock stops with it */
  {
    reset(AGL_CLICK_OFF);
    agp_post(PE_REC, 0, 0); blocks(1);
    key(7, 100); blocks(30); key(7, 0); blocks(30);
    agp_post(PE_UNDO, 0, 0); blocks(1);
    CHECK(agp_st.lp_st[0] == AGL_EMPTY && !agp_st.tp_run && agp_st.lp_mem == 0, "UNDO in the first take: called off, the clock stops (st %d run %d mem %d)", agp_st.lp_st[0], agp_st.tp_run, agp_st.lp_mem);
    agp_post(PE_REC, 0, 0); blocks(1);
    agp_post(PE_REC, 0, 0); blocks(1);
    CHECK(agp_st.lp_target == 1 || agp_st.lp_bars[0] == 1, "REC twice at once: a 1-bar loop, the shortest (target %d bars %d)", agp_st.lp_target, agp_st.lp_bars[0]);
  }
  /* ---------------------------------------------------------------- the click: none with CLICK OFF, while laying with REC */
  {
    reset(AGL_CLICK_OFF);
    agp_post(PE_REC, 0, 0); blocks(1);
    long l0 = outn; wait_beats(4);
    long at[8]; int n = onsets(l0, outn, at, 8);
    CHECK(n == 0, "CLICK OFF: no click while laying (%d)", n);
    reset(AGL_CLICK_REC);
    agp_post(PE_REC, 0, 0); blocks(1);
    wait_beats(4.1);
    l0 = outn; wait_beats(4);
    n = onsets(l0, outn, at, 8);
    CHECK(n == 4, "CLICK RECORDING: a click a beat while laying (%d)", n);
    agp_post(PE_REC, 0, 0); blocks(1);
    while (agp_st.lp_st[0] == AGL_REC) block();
    l0 = outn; wait_beats(4);
    n = onsets(l0, outn, at, 8);
    CHECK(n == 0, "and none once it plays (%d)", n);
  }
  /* ---------------------------------------------------------------- the buttons, as the tick sends them */
  {
    reset(AGL_CLICK_OFF);
    agp_post(PE_BTN_REC, 1, 0); blocks(2);
    CHECK(agp_st.lp_st[0] == AGL_REC, "REC down on an empty track: the take starts at once (%d)", agp_st.lp_st[0]);
    agp_post(PE_BTN_REC, 0, 0); blocks(1);
    key(7, 100); blocks(40); key(7, 0);
    wait_beats(3.6);
    agp_post(PE_BTN_REC, 1, 0); blocks(1); agp_post(PE_BTN_REC, 0, 0);
    while (agp_st.lp_st[0] == AGL_REC) block();
    CHECK(agp_st.lp_bars[0] == 1 && agp_st.lp_layers[0] == 1, "tapped again: a 1-bar loop (%d bars, %d layers)", agp_st.lp_bars[0], agp_st.lp_layers[0]);
    agp_post(PE_BTN_REC, 1, 0); blocks(30);
    CHECK(agp_st.lp_st[0] == AGL_PLAY && agp_st.lp_rec < 0, "REC down on a loop: no layer while it is held (%d)", agp_st.lp_st[0]);
    agp_post(PE_BTN_REC, 0, 0); blocks(1);
    CHECK(agp_st.lp_st[0] == AGL_DUB, "a layer starts when it comes up (%d)", agp_st.lp_st[0]);
    agp_post(PE_BTN_REC, 1, 0); blocks(1); agp_post(PE_BTN_REC, 0, 0); blocks(1);
    CHECK(agp_st.lp_st[0] == AGL_PLAY && agp_st.lp_layers[0] == 1 && agp_st.say == SAY_NOTHING_LAID,
          "tapped with nothing played: no layer, and it says so (%d layers, say %d)", agp_st.lp_layers[0], agp_st.say);
    agp_post(PE_BTN_REC, 1, 0); blocks(1); agp_post(PE_BTN_REC, 0, 0); blocks(1);
    key(10, 100); blocks(20); key(10, 0); blocks(30);
    agp_post(PE_BTN_REC, 1, 0); blocks(1); agp_post(PE_BTN_REC, 0, 0); blocks(1);
    CHECK(agp_st.lp_layers[0] == 2, "a key in a layer: two layers (%d)", agp_st.lp_layers[0]);
    agp_post(PE_BTN_REC, 1, 0); blocks((int)(1.05f * SRATE / BLK));
    CHECK(agp_st.lp_layers[0] == 1 && agp_st.lp_st[0] == AGL_PLAY, "REC held a second: the last layer comes off (%d)", agp_st.lp_layers[0]);
    agp_post(PE_BTN_REC, 0, 0); blocks(2);
    CHECK(agp_st.lp_rec < 0 && agp_st.lp_layers[0] == 1, "and its let-go lays nothing (rec %d)", agp_st.lp_rec);
    agp_post(PE_BTN_REC, 1, 1); blocks(1); agp_post(PE_BTN_REC, 0, 0); blocks(2);
    CHECK(agp_st.lp_bars[0] == 0 && agp_st.lp_rec < 0 && !agp_st.tp_run, "FX + REC: the track's loop goes, its let-go lays nothing, the clock stops (%d bars)", agp_st.lp_bars[0]);
  }
  {
    reset(AGL_CLICK_OFF);
    agp_post(PE_BTN_PLAY, 1, 0); blocks(1); agp_post(PE_BTN_PLAY, 0, 0); blocks(1);
    CHECK(agp_st.demo == 1 && !agp_st.tp_run, "PLAY with no loop: the phrase (demo %d)", agp_st.demo);
    agp_post(PE_BTN_REC, 1, 0); blocks(1); agp_post(PE_BTN_REC, 0, 0);
    CHECK(agp_st.demo == 0, "REC: the phrase gives the track up");
    key(7, 100); blocks(20); key(7, 0);
    wait_beats(3.8);
    agp_post(PE_BTN_REC, 1, 0); blocks(1); agp_post(PE_BTN_REC, 0, 0);
    while (agp_st.lp_st[0] == AGL_REC) block();
    agp_post(PE_BTN_PLAY, 1, 0); blocks(1); agp_post(PE_BTN_PLAY, 0, 0); blocks(1);
    CHECK(!agp_st.tp_run && agp_st.lp_bars[0] == 1, "PLAY: the loops stop (run %d)", agp_st.tp_run);
    agp_post(PE_BTN_PLAY, 1, 0); blocks(1); agp_post(PE_BTN_PLAY, 0, 0); blocks(1);
    CHECK(agp_st.tp_run && agp_st.demo == 0, "PLAY again: they play from the top, not the phrase (run %d demo %d)", agp_st.tp_run, agp_st.demo);
    agp_post(PE_BTN_PLAY, 1, 1); blocks(1); agp_post(PE_BTN_PLAY, 0, 1); blocks(1);
    CHECK(agp_st.lp_bars[0] == 1 && agp_st.say == SAY_CLEAR_ASK, "FX + PLAY once: it asks (say %d)", agp_st.say);
    blocks((int)(3.0f * SRATE / BLK));
    agp_post(PE_BTN_PLAY, 1, 1); blocks(1); agp_post(PE_BTN_PLAY, 0, 1); blocks(1);
    CHECK(agp_st.lp_bars[0] == 1 && agp_st.say == SAY_CLEAR_ASK, "three seconds later: it asks again, nothing goes");
    agp_post(PE_BTN_PLAY, 1, 1); blocks(1); agp_post(PE_BTN_PLAY, 0, 1); blocks(1);
    CHECK(agp_st.lp_bars[0] == 0 && !agp_st.tp_run && agp_st.lp_mem == 0 && agp_st.say == SAY_ALL_CLEARED,
          "FX + PLAY again at once: every loop goes, the clock stops, the memory is free (mem %d)", agp_st.lp_mem);
    agp_post(PE_BTN_PLAY, 1, 1); blocks(1);
    CHECK(agp_st.say == SAY_NO_LOOPS, "FX + PLAY with no loop: nothing to clear (say %d)", agp_st.say);
    int live = sounding();
    blocks(400);
    CHECK(sounding() == 0, "nothing left sounding (%d, then %d)", live, sounding());
  }
  /* ---------------------------------------------------------------- (0.6) the CHORDS screen's touches, laid in a loop */
  {
    reset(AGL_CLICK_OFF);
    agp_post(PE_REC, 0, 0); blocks(1);
    int t0 = blk - 1;
    agp_post(PE_SCR_ON, 0 | 3 << 4, 55 | 200 << 7); blocks(1);       /* column v's seventh: Gm7 */
    blocks((int)beat_blocks()); agp_post(PE_SCR_EXPR, 0, 220 | 128 << 8);
    blocks((int)beat_blocks()); agp_post(PE_SCR_OFF, 0, 128);
    agp_post(PE_SCR_ON, 1 | 1 << 4, 72 | 180 << 7); blocks(10); agp_post(PE_SCR_OFF, 1, 128);   /* a string */
    while (blk < t0 + (int)(3.9 * beat_blocks())) block();
    agp_post(PE_REC, 0, 0); blocks(1);
    while (agp_st.lp_st[0] == AGL_REC && blk < t0 + 3000) block();
    CHECK(agp_st.lp_bars[0] == 1, "a screen chord and a string laid: a loop of a bar (%d)", agp_st.lp_bars[0]);
    int from = blk; blocks((int)(4 * beat_blocks()) + 2);
    int note[16], n = ons(from, blk, 0, note, 0, 16), g = 0, str = 0;
    for (int i = 0; i < n; i++) { if (note[i] == 55 || note[i] == 58 || note[i] == 62 || note[i] == 65) g++; if (note[i] == 72) str++; }
    CHECK(n == 5 && g == 4 && str == 1, "round again: Gm7 as laid (SEQ off) and the string's one note (%d notes, %d of Gm7, %d string)", n, g, str);
    agp_set.ch[0].on = 1; agp_set.ch[0].cplx = AGC_NINTH; blocks(2);
    from = blk; blocks((int)(4 * beat_blocks()) + 2);
    n = ons(from, blk, 0, note, 0, 16);
    CHECK(n == 5, "SEQ on at NINTH: the loop's screen chord stays a seventh, its string one note (%d notes)", n);
    agp_set.ch[0].on = 0;
    agp_post(PE_CLEAR_ALL, 0, 0); blocks(400);
    CHECK(sounding() == 0, "cleared: nothing left sounding");
  }
  /* ---------------------------------------------------------------- a block that ends right on a loop's end */
  /* (48 kHz, 256 frames a block, 120 BPM: a bar is 375 blocks, so the last block of every time round ends right on the
     loop's end. It has to go round all the same, or from the second time on the loop is silent.) */
  {
    srate = 48000.0f;
    reset(AGL_CLICK_OFF);
    agp_post(PE_REC, 0, 0); blocks(2);
    for (int i = 0; i < 3; i++) { key(5 + i, 100); wait_beats(0.5); key(5 + i, 0); wait_beats(0.5); }
    wait_beats(0.8);
    agp_post(PE_REC, 0, 0); wait_beats(0.5);
    CHECK(agp_st.lp_st[0] == AGL_PLAY && agp_st.lp_bars[0] == 1, "48 kHz: a loop of 1 bar (st %d, %d bars)", agp_st.lp_st[0], agp_st.lp_bars[0]);
    int from = blk; wait_beats(4 * 4);
    int n = ons(from, blk, 0, 0, 0, 64);
    CHECK(n == 12, "48 kHz, a bar a whole number of blocks: four times round, every time its three notes (%d of 12)", n);
    agp_post(PE_CLEAR_ALL, 0, 0); blocks(400);
    srate = SRATE;
  }
  /* ---------------------------------------------------------------- (0.9) the loops kept: as bytes, and back */
  {
    static uint8_t img[80000], img2[80000], bad[80000];
    reset(AGL_CLICK_OFF);
    CHECK(agp_keep_size() == 0 && agp_keep_save(img, (int)sizeof img) == 0 && agp_keep_read(0, img, 16) == 0, "no loop: nothing to keep");
    /* track 1: a bar with two notes, one pressed harder and back as it sounds, then a layer of a third note */
    agp_post(PE_REC, 0, 0); blocks(2);
    key(7, 100); wait_beats(0.25);
    for (int i = 0; i < 40; i++) { agp_post(PE_KPRESS, 7, i < 20 ? i * 6 : (39 - i) * 6); blocks(1); }
    key(7, 0); wait_beats(1.0); key(10, 90); wait_beats(0.5); key(10, 0); wait_beats(0.9);
    CHECK(agp_keep_size() == -1 && agp_keep_save(img, (int)sizeof img) == -1, "a take being laid: nothing kept (-1)");
    agp_post(PE_REC, 0, 0); blocks(1);
    while (agp_st.lp_st[0] == AGL_REC) block();
    agp_post(PE_REC, 0, 0); blocks(1);
    key(14, 80); wait_beats(0.5); key(14, 0); wait_beats(3.6);
    agp_post(PE_REC, 0, 0); blocks(2);
    /* track 2: two bars (2M), laid from its first beat */
    agp_post(PE_SELECT, 1, 0); blocks(1);
    while (agp_st.tp_bar != 1 || agp_st.tp_beat != 4) block();
    while (agp_st.tp_beat == 4) block();
    agp_post(PE_REC, 1, 0); blocks(1);
    key(5, 100); wait_beats(1.0); key(5, 0); wait_beats(4.0); key(9, 70); wait_beats(0.5); key(9, 0); wait_beats(2.3);
    agp_post(PE_REC, 1, 0); blocks(1);
    while (agp_st.lp_st[1] == AGL_REC) block();
    CHECK(agp_st.lp_bars[0] == 1 && agp_st.lp_layers[0] == 2 && agp_st.lp_bars[1] == 2 && agp_st.lp_layers[1] == 1,
          "laid: track 1 a bar of two layers, track 2 two bars (%d/%d, %d/%d)", agp_st.lp_bars[0], agp_st.lp_layers[0], agp_st.lp_bars[1], agp_st.lp_layers[1]);
    int n = agp_keep_size(), mem = agp_st.lp_mem;
    CHECK(n > 16 && agp_keep_save(img, (int)sizeof img) == n && !memcmp(img, "AGLK", 4), "kept as an image of %d bytes, \"AGLK\" first", n);
    CHECK(agp_keep_save(img2, n - 1) == -2, "a buffer a byte short: -2");
    {
      uint8_t piece[100]; int ok = 1;
      for (int off = 0; off < n; off += 100) {
        int want = n - off < 100 ? n - off : 100, m = agp_keep_read((uint32_t)off, piece, 100);
        if (m != want || memcmp(piece, img + off, (size_t)want)) ok = 0;
      }
      CHECK(ok && agp_keep_read((uint32_t)n, piece, 100) == 0, "read in pieces of 100: the same bytes, none past its end");
    }
    /* what they play from the top, for two bars */
    agp_post(PE_TRANSPORT, 0, 0); blocks(2); agp_post(PE_TRANSPORT, 1, 0); blocks(1);
    int from1 = blk, note1[64], at1[64]; wait_beats(8.0);
    int n1 = ons(from1, blk, -1, note1, at1, 64);
    agp_post(PE_TRANSPORT, 0, 0); blocks(400);
    /* a power-off: the player starts afresh, the image comes back */
    reset(AGL_CLICK_OFF);
    CHECK(agp_keep_load(img, n) == 1, "a fresh start: the image loads");
    blocks(1);
    CHECK(agp_st.lp_bars[0] == 1 && agp_st.lp_layers[0] == 2 && agp_st.lp_bars[1] == 2 && agp_st.lp_layers[1] == 1 && !agp_st.tp_run &&
          agp_st.lp_mem == mem && agp_st.lp_rec < 0, "back as they were, stopped, the same memory (%d%%, was %d%%)", agp_st.lp_mem, mem);
    CHECK(agp_keep_save(img2, (int)sizeof img2) == n && !memcmp(img, img2, (size_t)n), "kept again: byte for byte the same image");
    agp_post(PE_TRANSPORT, 1, 0); blocks(1);
    int from2 = blk, note2[64], at2[64]; wait_beats(8.0);
    int n2 = ons(from2, blk, -1, note2, at2, 64), same = n1 == n2 && n1 > 0;
    for (int i = 0; i < n1 && i < n2; i++) if (note1[i] != note2[i] || at1[i] - from1 != at2[i] - from2) same = 0;
    CHECK(same, "PLAY: the same notes at the same blocks as before the power-off (%d, then %d)", n1, n2);
    /* one loaded over loops that play and a layer being laid: they all go, the image's come in */
    agp_post(PE_REC, 0, 0); blocks(2);
    key(3, 100); blocks(10);
    CHECK(agp_st.lp_rec == 0, "a layer being laid (rec %d)", agp_st.lp_rec);
    CHECK(agp_keep_load(img, n) == 1 && agp_keep_save(img2, (int)sizeof img2) == n && !memcmp(img, img2, (size_t)n), "loaded over them: the image's loops alone");
    key(3, 0); blocks(400);
    CHECK(sounding() == 0 && agp_st.lp_rec < 0 && !agp_st.tp_run, "nothing left sounding, nothing laid, stopped");
    /* damaged images: refused, and then no loop at all */
    {
      struct { int at; uint8_t v; const char *what; } dmg[] = {
        { 0, 'X', "its name" }, { 4, 2, "its version" }, { 5, 0x10, "a track that is not" }, { 6, 0, "M of 0" },
        { 8, 0, "the events in all" }, { 16, 3, "track 1's bars (3 of a 1-bar M)" }, { 17, 0, "track 1 with no layer" },
        { 17, 9, "nine layers" }, { 18, 1, "track 1's laps fewer than its layers" }, { 33, 0, "its second layer on lap 0" },
        { 40, 1, "its first lap starting late" }, { 43, 1, "its first lap on layer 1" }, { 44, 0xFF, "a lap of more events than there are" },
      };
      int all = 1;
      for (unsigned d = 0; d < sizeof dmg / sizeof dmg[0]; d++) {
        memcpy(bad, img, (size_t)n); bad[dmg[d].at] = dmg[d].v;
        if (bad[dmg[d].at] == img[dmg[d].at]) { all = 0; printf("     no damage at %d: %s\n", dmg[d].at, dmg[d].what); }
        agp_keep_load(img, n); blocks(1);
        int r = agp_keep_load(bad, n); blocks(1);
        if (r != 0 || agp_st.lp_any || agp_st.lp_mem != 0 || agp_keep_size() != 0) { all = 0; printf("     refused? %s: %d (any %d mem %d)\n", dmg[d].what, r, agp_st.lp_any, agp_st.lp_mem); }
      }
      CHECK(all, "13 kinds of damage refused, and nothing left of the loops");
      int r1, r2, r3, r4;
      agp_keep_load(img, n); r1 = agp_keep_load(img, n - 1);
      memcpy(bad, img, (size_t)n); bad[n] = 0; agp_keep_load(img, n); r2 = agp_keep_load(bad, n + 1);
      /* the last event: its phase past its loop's end, then its kind one there is not */
      memcpy(bad, img, (size_t)n); bad[n - 8] = 0xFF; bad[n - 7] = 0xFF; bad[n - 6] = 0xFF; r3 = agp_keep_load(bad, n);
      memcpy(bad, img, (size_t)n); bad[n - 5] = 12; r4 = agp_keep_load(bad, n);
      CHECK(!r1 && !r2 && !r3 && !r4 && agp_keep_size() == 0, "a byte short, a byte over, an event past its loop, an event of no kind: refused (%d %d %d %d)", r1, r2, r3, r4);
      CHECK(agp_keep_load(img, n) == 1 && agp_keep_load(0, 0) == 0 && agp_keep_size() == 0, "nothing loaded: no loop");
    }
    /* a big one: a take full of presses (thousands of events), kept and back */
    reset(AGL_CLICK_OFF);
    agp_post(PE_REC, 0, 0); blocks(2);
    key(7, 100);
    for (int i = 0; i < 2600; i++) { agp_post(PE_KPRESS, 7, (i & 1) ? 120 : 10); blocks(1); }
    key(7, 0); blocks(2);
    agp_post(PE_REC, 0, 0); blocks(1);
    while (agp_st.lp_st[0] == AGL_REC) block();
    int big = agp_keep_size(), bmem = agp_st.lp_mem;
    CHECK(big > 20000 && agp_keep_save(img, (int)sizeof img) == big, "a take of thousands of presses: %d bytes (memory %d%%)", big, bmem);
    reset(AGL_CLICK_OFF);
    CHECK(agp_keep_load(img, big) == 1 && agp_keep_save(img2, (int)sizeof img2) == big && !memcmp(img, img2, (size_t)big), "and back, byte for byte");
    blocks(1);
    CHECK(agp_st.lp_mem == bmem, "the same memory (%d%%)", agp_st.lp_mem);
    agp_post(PE_CLEAR_ALL, 0, 0); blocks(400);
  }
#ifdef AG_LOOP_SLOTS
  /* ---------------------------------------------------------------- (native) the slots: a loop comes in on a bar line */
  {
    reset(AGL_CLICK_OFF);
    /* track 1, slot 1: a bar, C4 a little after its top */
    agp_post(PE_REC, 0, 0); blocks(2);
    key(7, 100); wait_beats(0.25); key(7, 0); wait_beats(3.4);
    agp_post(PE_REC, 0, 0); blocks(1);
    while (agp_st.lp_st[0] == AGL_REC) block();
    CHECK(agp_st.lp_slot[0] == 0 && agp_st.lp_sbars[0][0] == 1 && agp_st.lp_m == 1 && agp_st.lp_queued[0] == -1 && agp_st.lp_switch < 0,
          "a loop in slot 1 of track 1: 1 bar, M 1, nothing queued (slot %d bars %d M %d queued %d switch %.2f)",
          agp_st.lp_slot[0], agp_st.lp_sbars[0][0], agp_st.lp_m, agp_st.lp_queued[0], agp_st.lp_switch);
    /* where C4 falls in its loop: a bar line, then the note */
    while (!(agp_st.tp_beat == 4)) block();
    while (agp_st.tp_beat == 4) block();
    int line = blk - 2; nev = 0;                       /* (the block the line fell in: the one before beat 1 shows) */
    wait_beats(1.0);
    int nn[8], na[8], n = ons(0, blk, 0, nn, na, 8), c_in = n ? na[0] - line : -1;
    CHECK(n == 1 && nn[0] == 60, "it plays C4 %d blocks after a bar line", c_in);
    /* slot 2 queued (empty): the track goes quiet on the next bar line */
    wait_beats(0.6);
    agp_post(PE_QUEUE, 0, 1); blocks(1);
    CHECK(agp_st.lp_queued[0] == 1 && agp_st.lp_slot[0] == 0 && agp_st.lp_switch > 0.0f && agp_st.lp_switch <= 4.0f,
          "slot 2 queued: it waits, %.2f beats to the bar line", agp_st.lp_switch);
    float left = agp_st.lp_switch; int q_at = blk;
    while (agp_st.lp_slot[0] == 0 && blk - q_at < 2000) block();
    int beat_in = agp_st.tp_beat; block();             /* (it came in inside the block the line falls in: beat 1 next) */
    CHECK(agp_st.lp_slot[0] == 1 && agp_st.lp_queued[0] == -1 && agp_st.lp_st[0] == AGL_EMPTY && beat_in == 4 && agp_st.tp_beat == 1,
          "on the bar line slot 2 plays: empty (st %d, beat %d)", agp_st.lp_st[0], agp_st.tp_beat);
    CHECK(fabs((blk - 2 - q_at) - left * beat_blocks()) <= 2.0, "as many beats later as it said (%d blocks, %.1f said)", blk - 2 - q_at, left * beat_blocks());
    nev = 0; wait_beats(8.0);
    CHECK(ons(0, blk, 0, 0, 0, 8) == 0 && agp_st.tp_run, "two bars of nothing on track 1, the clock running on");
    /* a take into slot 2: two bars (2M), G4 */
    agp_post(PE_REC, 0, 0); blocks(2);
    key(14, 90); wait_beats(0.5); key(14, 0); wait_beats(7.2);
    agp_post(PE_REC, 0, 0); blocks(1);
    while (agp_st.lp_st[0] == AGL_REC) block();
    CHECK(agp_st.lp_slot[0] == 1 && agp_st.lp_sbars[0][1] == 2 && agp_st.lp_sbars[0][0] == 1, "a take into slot 2: 2 bars, slot 1 still 1 (%d, %d)", agp_st.lp_sbars[0][1], agp_st.lp_sbars[0][0]);
    /* slot 1 back: from its own first bar, on the line, C4 where it was */
    agp_post(PE_QUEUE, 0, 0); blocks(1);
    q_at = blk; nev = 0;
    while (agp_st.lp_slot[0] != 0 && blk - q_at < 2000) block();
    line = blk - 1;
    int g_late = 0; for (int i = 0; i < nev; i++) if (EV[i].on && EV[i].note == 67 && EV[i].blk >= line) g_late = 1;
    nev = 0; wait_beats(1.0);
    n = ons(0, blk, 0, nn, na, 8);
    CHECK(n == 1 && nn[0] == 60 && na[0] - line == c_in, "slot 1 back on the line: C4 from its own top (%d blocks in, was %d)", n ? na[0] - line : -1, c_in);
    CHECK(!g_late, "slot 2's G4 not heard from the line on");
    /* queued, then called off; the slot that plays queued: nothing waits */
    agp_post(PE_QUEUE, 0, 1); blocks(1); agp_post(PE_QUEUE, 0, 255); blocks(1);
    int off1 = agp_st.lp_queued[0];
    agp_post(PE_QUEUE, 0, 1); blocks(1); agp_post(PE_QUEUE, 0, 0); blocks(1);
    CHECK(off1 == -1 && agp_st.lp_queued[0] == -1 && agp_st.lp_switch < 0, "a queue called off, and the slot that plays asked for: nothing waits");
    /* asked again (+128): judged in the order the asks came, two in one block call each other off; a plain ask twice
       stays asked */
    agp_post(PE_QUEUE, 0, 128 + 1); agp_post(PE_QUEUE, 0, 128 + 1); blocks(1);
    int twice = agp_st.lp_queued[0];
    agp_post(PE_QUEUE, 0, 128 + 1); blocks(1);
    int once = agp_st.lp_queued[0];
    agp_post(PE_QUEUE, 0, 128 + 1); blocks(1);
    int again = agp_st.lp_queued[0];
    agp_post(PE_QUEUE, 0, 1); agp_post(PE_QUEUE, 0, 1); blocks(1);
    int plain = agp_st.lp_queued[0];
    agp_post(PE_QUEUE, 0, 255); blocks(1);
    CHECK(twice == -1 && once == 1 && again == -1 && plain == 1 && agp_st.lp_queued[0] == -1,
          "a slot asked again calls it off, in the order asked, also within one block; asked plainly twice it waits (%d %d %d %d)", twice, once, again, plain);
    /* track 2: a loop in slot 1 (F3) */
    agp_post(PE_SELECT, 1, 0); blocks(1);
    agp_post(PE_REC, 1, 0); blocks(2);
    key(5, 100); wait_beats(0.5); key(5, 0); wait_beats(3.2);
    agp_post(PE_REC, 1, 0); blocks(1);
    while (agp_st.lp_st[1] == AGL_REC) block();
    /* a set: slot 2 on every track that has one; track 2 has none and plays on */
    agp_post(PE_QUEUE_SET, 1, 0); blocks(1);
    CHECK(agp_st.lp_queued[0] == 1 && agp_st.lp_queued[1] == -1, "set 2 queued: track 1 waits for it, track 2 (no slot 2) not (%d %d)", agp_st.lp_queued[0], agp_st.lp_queued[1]);
    q_at = blk;
    while (agp_st.lp_slot[0] != 1 && blk - q_at < 2000) block();
    nev = 0; wait_beats(8.0);
    int t0 = ons(0, blk, 0, nn, na, 8), t1 = ons(0, blk, 1, 0, 0, 8);
    CHECK(agp_st.lp_slot[0] == 1 && agp_st.lp_slot[1] == 0 && t0 == 1 && nn[0] == 67 && t1 == 2, "on the line: track 1 plays slot 2 (G4 once in 2 bars), track 2 its own (%d notes, %d)", t0, t1);
    /* the clock stopped: a slot comes in at once, and PLAY plays it from the top */
    agp_post(PE_TRANSPORT, 0, 0); blocks(2);
    agp_post(PE_QUEUE, 0, 0); blocks(1);
    CHECK(agp_st.lp_slot[0] == 0 && agp_st.lp_queued[0] == -1 && !agp_st.tp_run, "stopped: slot 1 in at once");
    agp_post(PE_TRANSPORT, 1, 0); blocks(1);
    int top = blk - 1; nev = 0; wait_beats(1.0);
    n = ons(0, blk, 0, nn, na, 8);
    CHECK(n == 1 && nn[0] == 60 && abs(na[0] - top - c_in) <= 1, "PLAY: slot 1 from its top (C4 %d blocks in)", n ? na[0] - top : -1);
    /* queued and the clock stopped before the line: in, stopped */
    agp_post(PE_QUEUE, 0, 1); blocks(1); agp_post(PE_TRANSPORT, 0, 0); blocks(1);
    CHECK(agp_st.lp_slot[0] == 1 && agp_st.lp_queued[0] == -1, "queued, then STOP before the line: it is in, stopped");
    /* ---------------------------------------------------------------- REC handed from one track to another */
    agp_post(PE_TRANSPORT, 1, 0); blocks(2);
    agp_post(PE_REC, 2, 0); blocks(2);
    key(9, 90); wait_beats(0.5); key(9, 0); wait_beats(2.0);
    CHECK(agp_st.lp_st[2] == AGL_REC && agp_st.lp_take == 1, "track 3 laid: it would close on 1 bar (%d)", agp_st.lp_take);
    agp_post(PE_REC, 3, 0); blocks(1);
    CHECK(agp_st.lp_next == 3 && agp_st.lp_rec == 2 && agp_st.lp_target == 1, "REC for track 4: handed over, track 3 closes on its bar (next %d target %d)", agp_st.lp_next, agp_st.lp_target);
    while (agp_st.lp_st[2] == AGL_REC) block();
    CHECK(agp_st.lp_st[2] == AGL_PLAY && agp_st.lp_st[3] == AGL_REC && agp_st.lp_rec == 3 && agp_st.lp_next == -1,
          "track 3 closed, and in the same block track 4's take began (st %d %d)", agp_st.lp_st[2], agp_st.lp_st[3]);
    key(12, 90); wait_beats(0.5); key(12, 0); wait_beats(1.0);
    agp_post(PE_REC, 3, 0); blocks(1);
    while (agp_st.lp_st[3] == AGL_REC) block();
    /* a layer handed over: it closes on the next bar line, and track 1's layer begins there */
    agp_post(PE_QUEUE, 0, 0); while (agp_st.lp_slot[0] != 0) block();
    agp_post(PE_REC, 1, 0); blocks(2);
    CHECK(agp_st.lp_st[1] == AGL_DUB, "a layer over track 2 (st %d)", agp_st.lp_st[1]);
    key(19, 90); wait_beats(0.3); key(19, 0);
    while (agp_st.tp_beat == 1) block();
    agp_post(PE_REC, 0, 0); blocks(1);
    agp_post(PE_QUEUE, 1, 1); blocks(1);
    float sw = agp_st.lp_switch; int q1 = agp_st.lp_queued[1];
    agp_post(PE_QUEUE, 1, 255); blocks(1);
    CHECK(q1 == 1 && sw < 0, "a slot queued on the track being laid waits for it to close: no countdown to a line where nothing comes in (%.2f)", sw);
    CHECK(agp_st.lp_next == 0 && agp_st.lp_st[1] == AGL_DUB, "REC for track 1: the layer waits for the line (next %d)", agp_st.lp_next);
    while (agp_st.lp_st[1] == AGL_DUB) block();
    CHECK(agp_st.lp_st[1] == AGL_PLAY && agp_st.lp_layers[1] == 2 && agp_st.lp_st[0] == AGL_DUB && agp_st.tp_beat == 1,
          "on the line: track 2's layer kept (%d layers), track 1's begins (st %d, beat %d)", agp_st.lp_layers[1], agp_st.lp_st[0], agp_st.tp_beat);
    agp_post(PE_REC, 2, 0); blocks(1); agp_post(PE_REC, 2, 0); blocks(1);
    CHECK(agp_st.lp_next == -1 && agp_st.lp_st[0] == AGL_DUB, "asked twice: not handed over after all");
    /* handed over, then the layer closed by its own REC before the line: the other track's take begins right there */
    while (agp_st.tp_beat == 1) block();
    agp_post(PE_REC, 1, 0); blocks(1);
    int nx = agp_st.lp_next;
    agp_post(PE_REC, 0, 0); blocks(1);
    CHECK(nx == 1 && agp_st.lp_st[0] == AGL_PLAY && agp_st.lp_st[1] == AGL_DUB && agp_st.lp_rec == 1 && agp_st.lp_next == -1,
          "handed over, then REC for the layer's own track: it closes and the other's begins at once (st %d %d, next %d)", agp_st.lp_st[0], agp_st.lp_st[1], agp_st.lp_next);
    agp_post(PE_REC, 1, 0); blocks(2);
    CHECK(agp_st.lp_rec == -1 && agp_st.lp_next == -1, "and nothing left waiting once that closes");
    /* every loop goes: every slot's, and the memory with them */
    agp_post(PE_CLEAR, 0, 0); blocks(1);
    CHECK(agp_st.lp_sbars[0][0] == 0 && agp_st.lp_sbars[0][1] == 2 && agp_st.lp_m == 1 && agp_st.lp_any, "CLEAR: the slot that plays goes, slot 2 stays, M too");
    agp_post(PE_QUEUE, 0, 1); blocks(1);
    agp_post(PE_CLEAR_SLOT, 0, 1); blocks(1);
    CHECK(agp_st.lp_sbars[0][1] == 0 && agp_st.lp_queued[0] == -1 && agp_st.lp_switch < 0, "a waiting slot cleared: its loop gone, and the switch to it with it");
    agp_post(PE_CLEAR_ALL, 0, 0); blocks(1); agp_post(PE_CLEAR_ALL, 0, 0); blocks(1);
    int none = 1; for (int t = 0; t < AG_TRACKS; t++) for (int s2 = 0; s2 < AGL_SLOTS; s2++) if (agp_st.lp_sbars[t][s2]) none = 0;
    CHECK(none && !agp_st.lp_any && agp_st.lp_mem == 0 && agp_st.lp_m == 0, "every loop gone: every slot empty, the memory free (%d%%)", agp_st.lp_mem);
    blocks(400);
  }
  /* ---------------------------------------------------------------- (native) "Keep that" */
  {
    reset(AGL_CLICK_OFF);
    int nn[16], na[16], n;
    /* the clock stopped: C4, then Eb4 a beat later, then Keep that: a bar from C4, and the clock runs on from there */
    int c_at = blk; key(7, 100); wait_beats(0.5); key(7, 0); wait_beats(0.5);
    int e_at = blk; key(10, 90); wait_beats(0.5); key(10, 0); wait_beats(0.6);
    nev = 0; int k_at = blk;
    agp_post(PE_KEEP, 0, 0); blocks(1);
    CHECK(agp_st.lp_sbars[0][0] == 1 && agp_st.lp_slot[0] == 0 && agp_st.lp_m == 1 && agp_st.tp_run && agp_st.say == SAY_KEPT,
          "stopped, two notes played, Keep that: a 1-bar loop in the slot that plays, the clock runs (bars %d M %d run %d)",
          agp_st.lp_sbars[0][0], agp_st.lp_m, agp_st.tp_run);
    int L = (int)(4 * beat_blocks() + 0.5);
    while (blk < e_at + 2 * L + 4) block();
    n = ons(k_at, blk, 0, nn, na, 16);
    CHECK(n == 4 && nn[0] == 60 && nn[1] == 63 && abs(na[0] - c_at - L) <= 1 && abs(na[1] - e_at - L) <= 1 && abs(na[2] - c_at - 2 * L) <= 1,
          "it goes round from C4 as beat one: C4 a bar after it was played, Eb4 a beat later, again the bar after (%d notes, %d %d off)",
          n, n > 0 ? na[0] - c_at - L : 99, n > 1 ? na[1] - e_at - L : 99);
    /* never the same touches twice */
    agp_post(PE_KEEP, 0, 0); blocks(1);
    CHECK(agp_st.say == SAY_NOTHING_LAID && agp_st.lp_sbars[0][1] == 0, "Keep that again: nothing new played, nothing kept");
    /* the clock running: a phrase on track 1 over its loop goes to slot 2, which waits */
    while (agp_st.tp_beat != 2) block();
    key(14, 100); wait_beats(0.5); key(14, 0); wait_beats(1.0);
    agp_post(PE_KEEP, 0, 0); blocks(1);
    CHECK(agp_st.lp_sbars[0][1] == 1 && agp_st.lp_slot[0] == 0 && (agp_st.say_arg >> 4 & 15) == 1, "over a loop that plays: kept in slot 2, slot 1 plays on");
    /* UNDO takes it back, and its touches can be kept again */
    agp_post(PE_UNDO, 0, 0); blocks(1);
    int undone = agp_st.lp_sbars[0][1] == 0 && agp_st.lp_sbars[0][0] == 1;
    agp_post(PE_KEEP, 0, 0); blocks(1);
    CHECK(undone && agp_st.lp_sbars[0][1] == 1, "UNDO: slot 2 empty again, slot 1 still there; Keep that again: back in slot 2");
    /* track 2, running: a note, a rest of more than a bar, two notes: only the last phrase is kept, from its bar line */
    agp_post(PE_SELECT, 1, 0); blocks(1);
    key(5, 100); wait_beats(0.4); key(5, 0); wait_beats(6.0);
    while (agp_st.tp_beat != 1) block();
    while (agp_st.tp_beat == 1) block();
    int line = blk - 2;                               /* (the block the bar line fell in) */
    wait_beats(0.5);
    int g_at = blk; key(9, 100); wait_beats(0.3); key(9, 0); wait_beats(1.5); key(12, 80); wait_beats(0.3); key(12, 0);
    wait_beats(0.5);
    agp_post(PE_KEEP, 1, 2); blocks(1);
    CHECK(agp_st.lp_sbars[1][0] == 2 && agp_st.lp_slot[1] == 0, "a rest of more than a bar, then a phrase, kept as 2 bars (asked): %d", agp_st.lp_sbars[1][0]);
    nev = 0; int from = blk;
    while (blk < line + 2 * (2 * L) + 4) block();
    n = ons(from, blk, 1, nn, na, 16);
    int a0 = n > 0 ? na[0] - line : -1;
    CHECK(n == 2 && nn[0] == 62 && nn[1] == 65 && abs((na[0] - 2 * L) - g_at) <= 1, "only the last phrase, from the bar line before it: D4 then F4 (%d notes, the first %d blocks after its line, played %d)", n, a0 - 2 * L, g_at - line);
    /* a touch a little before a bar line counts from that line, at its top */
    agp_post(PE_SELECT, 2, 0); blocks(1);
    while (agp_st.tp_beat != 4) block();
    wait_beats(0.92);
    key(7, 100); wait_beats(0.3); key(7, 0); wait_beats(0.5);
    while (agp_st.tp_beat != 1) block();
    agp_post(PE_KEEP, 2, 0); blocks(1);
    nev = 0;
    while (agp_st.tp_beat == 1) block();
    while (agp_st.tp_beat != 1) block();
    int line2 = blk - 2;
    wait_beats(0.5);
    n = ons(0, blk, 2, nn, na, 16);
    CHECK(agp_st.lp_sbars[2][0] == 1 && n == 1 && na[0] - line2 >= 0 && na[0] - line2 <= 1, "a touch just before the line: kept from that line, at its top (%d blocks in)", n ? na[0] - line2 : -1);
    /* UNDO after more was played than the ring holds: what it gives back is what the ring still has, once each */
    agp_post(PE_SELECT, 3, 0); blocks(1);
    key(7, 100); wait_beats(0.3); key(7, 0); blocks(2);
    agp_post(PE_KEEP, 3, 0); blocks(1);
    for (int i = 0; i < 9000; i++) { key(7 + (i & 3), 100); blocks(1); key(7 + (i & 3), 0); blocks(1); }   /* (18,000 events) */
    agp_post(PE_UNDO, 3, 0); blocks(1);
    int m0 = agp_st.lp_mem;
    agp_post(PE_KEEP, 3, 0); blocks(1);
    int bars3 = agp_st.lp_sbars[3][0], Lr = (int)(bars3 * 4 * beat_blocks() + 0.5);
    nev = 0; blocks(Lr);
    int heard = ons(0, blk, 3, 0, 0, 5000);
    CHECK(bars3 == 8 && agp_st.lp_mem - m0 <= 36 && heard <= Lr / 2 + 2 && heard >= Lr / 2 * 7 / 8,
          "UNDO, then 9000 notes, more than the ring holds: the last bars of them kept, each once (%d bars, %d notes a time round of %d, memory %d%% more)", bars3, heard, Lr / 2, agp_st.lp_mem - m0);
    agp_post(PE_CLEAR_ALL, 0, 0); blocks(1); agp_post(PE_CLEAR_ALL, 0, 0); blocks(400);
    /* a chord held longer than the loop it goes into: what still sounds where the loop begins begins at its top, as it
       was there (pressed harder) */
    reset(AGL_CLICK_OFF);
    key(7, 100); key(10, 90); key(14, 80); blocks(4);
    agp_post(PE_KPRESS, 7, 110); wait_beats(40.0);
    key(7, 0); key(10, 0); key(14, 0); wait_beats(0.5);
    agp_post(PE_KEEP, 0, 0); blocks(1);
    int b8 = agp_st.lp_sbars[0][0], said8 = agp_st.say;
    agp_post(PE_UNDO, 0, 0); blocks(1);
    agp_post(PE_KEEP, 0, 1); blocks(1);
    CHECK(b8 == 8 && said8 == SAY_KEPT && agp_st.lp_sbars[0][0] == 1 && agp_st.say == SAY_KEPT,
          "a chord held 10 bars: kept as 8 bars, and as 1 bar when asked (%d, %d; said %d)", b8, agp_st.lp_sbars[0][0], said8);
    nev = 0; int h_from = blk;
    while (agp_st.tp_beat == 1) block();
    while (agp_st.tp_beat != 1) block();
    blocks(4);
    n = ons(h_from, blk, 0, nn, na, 16);
    float p60 = -1, p63 = -1;
    for (int i = 0; i < AG_VOICES; i++) if (ag_st.v_track[i] == 0) {
      if (ag_st.v_note[i] == 60) p60 = ag_st.v_press[i];
      if (ag_st.v_note[i] == 63) p63 = ag_st.v_press[i];
    }
    CHECK(n == 3 && nn[0] + nn[1] + nn[2] == 60 + 63 + 67 && na[0] == na[2], "its three notes at the loop's top (%d notes)", n);
    CHECK(p60 > p63 + 0.2f, "the one pressed harder before the loop began is pressed harder in it (%.2f against %.2f)", p60, p63);
    agp_post(PE_CLEAR_ALL, 0, 0); blocks(1); agp_post(PE_CLEAR_ALL, 0, 0); blocks(400);
  }
  /* -------------------------------------------- (native) a loop's length asked for before it is laid: PE_REC's b */
  {
    static const int LEN[] = { 1, 2, 4, 8, 16 };
#define CLEAN() do { agp_post(PE_CLEAR_ALL, 0, 0); blocks(1); agp_post(PE_CLEAR_ALL, 0, 0); blocks(40); reset(AGL_CLICK_OFF); } while (0)
#define CLOSE(t, most) do { int w_ = 0; while (agp_st.lp_st[t] == AGL_REC && w_++ < (int)((most) * 4 * beat_blocks())) block(); } while (0)
    reset(AGL_CLICK_OFF);
    int good = 1, late = 0;
    for (int i = 0; i < 5; i++) {
      agp_post(PE_REC, 0, LEN[i]); blocks(1);
      const int b0 = blk; key(7, 100); wait_beats(0.5); key(7, 0);
      if (agp_st.lp_target != LEN[i]) good = 0;
      CLOSE(0, 20);
      const double off = fabs((blk - b0) - LEN[i] * 4 * beat_blocks());
      if (agp_st.lp_sbars[0][0] != LEN[i] || agp_st.lp_m > AGL_MAX_BARS) good = 0;
      if (off > 2.0) late++;
      CLEAN();
    }
    CHECK(good && !late, "a first loop of 1, 2, 4, 8 and 16 bars closes by itself on its line (%d late)", late);
    /* its notes come once a time round, where they were played */
    agp_post(PE_REC, 0, 16); blocks(1); key(7, 100); wait_beats(0.5); key(7, 0); wait_beats(19.5); key(10, 100); wait_beats(0.5); key(10, 0); CLOSE(0, 20);
    nev = 0; wait_beats(64.0);
    int nn[16], na[16], n = ons(0, blk, 0, nn, na, 16);
    CHECK(n == 2 && nn[0] == 63 && nn[1] == 60 && fabs((na[1] - na[0]) - 44 * beat_blocks()) <= 2.0, "16 bars go round whole: each of its two notes once, 44 beats from the second to the first (%d)", n);
    CLEAN();
    /* a bar of drums under a loop of four, in time with it */
    agp_post(PE_REC, 0, 4); blocks(1); key(7, 100); wait_beats(0.5); key(7, 0); CLOSE(0, 5);
    while (agp_st.tp_beat != 1) block();
    agp_post(PE_SELECT, 1, 0); agp_post(PE_REC, 1, 1); blocks(1); key(14, 100); wait_beats(0.5); key(14, 0); CLOSE(1, 2);
    CHECK(agp_st.lp_sbars[0][0] == 4 && agp_st.lp_sbars[1][0] == 1 && agp_st.lp_m == 4, "1 bar beside a first loop of 4 (%d and %d)", agp_st.lp_sbars[0][0], agp_st.lp_sbars[1][0]);
    while (agp_st.tp_beat != 3) block();
    nev = 0; wait_beats(40.0 * 4);
    int a0[64], a1[64], n0 = ons(0, blk, 0, 0, a0, 64), n1 = ons(0, blk, 1, 0, a1, 64), even = 1;
    for (int i = 1; i < n1; i++) if (fabs((a1[i] - a1[i - 1]) - 4 * beat_blocks()) > 1.5) even = 0;
    CHECK(n0 == 10 && n1 == 40 && even, "over 40 bars the long one comes 10 times and the short one 40, always a bar apart (%d, %d)", n0, n1);
    /* kept and brought back */
    static unsigned char im[200000], im2[200000];
    agp_post(PE_TRANSPORT, 0, 0); blocks(2);
    const int nb = agp_song_read(0, im, (int)sizeof im);
    reset(AGL_CLICK_OFF);
    CHECK(nb > 0 && agp_song_load(im, nb) == 1 && agp_song_read(0, im2, (int)sizeof im2) == nb && !memcmp(im, im2, (size_t)nb), "a song with such a loop is kept and comes back the same (%d bytes)", nb);
    blocks(1);
    CHECK(agp_st.lp_sbars[0][0] == 4 && agp_st.lp_sbars[1][0] == 1, "4 bars and 1 (%d and %d)", agp_st.lp_sbars[0][0], agp_st.lp_sbars[1][0]);
    CLEAN();
    /* sixteen bars over a beat of one, undone and done again */
    agp_post(PE_REC, 0, 1); blocks(1); key(7, 100); wait_beats(0.5); key(7, 0); CLOSE(0, 2);
    agp_post(PE_SELECT, 1, 0); agp_post(PE_REC, 1, 16); blocks(1); key(14, 100); wait_beats(0.5); key(14, 0); CLOSE(1, 20);
    const int b16 = agp_st.lp_sbars[1][0];
    nev = 0; wait_beats(64.0 * 2); const int r16 = ons(0, blk, 1, 0, 0, 64), r1 = ons(0, blk, 0, 0, 0, 64);
    agp_post(PE_STEP, 0, 0); blocks(2); const int gone = agp_st.lp_sbars[1][0];
    agp_post(PE_STEP, 1, 0); blocks(2); nev = 0; wait_beats(64.0 * 2);
    CHECK(b16 == 16 && r16 == 2 && r1 == 32 && !gone && agp_st.lp_sbars[1][0] == 16 && ons(0, blk, 1, 0, 0, 64) == 2,
          "16 bars beside 1: once in sixteen, and the same after undo and redo (%d bars, %d and %d notes)", b16, r16, r1);
    CLEAN();
    /* a long loop beside a first one of 1, and gone: what comes after is as if it had never been there */
    agp_post(PE_REC, 0, 1); blocks(1); key(7, 100); wait_beats(0.5); key(7, 0); CLOSE(0, 2);
    agp_post(PE_SELECT, 1, 0); agp_post(PE_REC, 1, 16); blocks(1); key(14, 100); wait_beats(0.5); key(14, 0); CLOSE(1, 20);
    const int m16 = agp_st.lp_m; agp_post(PE_STEP, 0, 0); blocks(2); const int mu = agp_st.lp_m;
    agp_post(PE_REC, 1, 0); blocks(1); key(14, 100); wait_beats(0.5); key(14, 0); wait_beats(3.2); agp_post(PE_REC, 1, 0); CLOSE(1, 3);
    CHECK(m16 == 1 && mu == 1 && agp_st.lp_sbars[1][0] == 1, "16 bars beside 1 leave the first loop's length what it was, and after undo a bar is a bar again (%d, %d, %d)", m16, mu, agp_st.lp_sbars[1][0]);
    CLEAN();
    /* sixteen beside three, begun in bar 11: both go round in time, far past where three alone would have turned */
    agp_post(PE_REC, 0, 3); blocks(1); key(7, 100); wait_beats(0.5); key(7, 0); CLOSE(0, 4); wait_beats(4.0 * 7);
    agp_post(PE_SELECT, 1, 0); agp_post(PE_REC, 1, 16); blocks(1); key(14, 100); wait_beats(0.5); key(14, 0); CLOSE(1, 20);
    while (agp_st.tp_beat != 3) block();
    nev = 0; wait_beats(4.0 * 96); int s3 = 1, s16 = 1; const int k3 = ons(0, blk, 0, 0, a0, 64), k16 = ons(0, blk, 1, 0, a1, 64);
    for (int i = 1; i < k3; i++) if (fabs((a0[i] - a0[i - 1]) - 12 * beat_blocks()) > 1.5) s3 = 0;
    for (int i = 1; i < k16; i++) if (fabs((a1[i] - a1[i - 1]) - 64 * beat_blocks()) > 1.5) s16 = 0;
    CHECK(k3 == 32 && k16 == 6 && s3 && s16 && agp_st.lp_m == 3, "16 bars beside 3: over 96 bars 32 times and 6, always as far apart (%d, %d; %d)", k3, k16, agp_st.lp_m);
    CLEAN();
    /* REC before its line: the nearest length, at once or on its bar */
    agp_post(PE_REC, 0, 8); blocks(1); key(7, 100); wait_beats(0.5); key(7, 0); wait_beats(6.7); agp_post(PE_REC, 0, 8); blocks(1);
    const int t2 = agp_st.lp_target; CLOSE(0, 9);
    CHECK(t2 == 2 && agp_st.lp_sbars[0][0] == 2, "Loop it in the second of 8 bars: 2 bars (%d, %d)", t2, agp_st.lp_sbars[0][0]);
    CLEAN();
    /* another length while it is laid: longer, shorter, open; one that has gone by changes nothing */
    agp_post(PE_REC, 0, 2); blocks(1); key(7, 100); wait_beats(0.5); key(7, 0); wait_beats(4.5);
    agp_post(PE_REC, 0, 128 + 4); blocks(1); const int c4 = agp_st.lp_target;
    agp_post(PE_REC, 0, 128 + 1); blocks(1); const int c1 = agp_st.lp_target;
    agp_post(PE_REC, 0, 128); blocks(1); const int c0 = agp_st.lp_target;
    agp_post(PE_REC, 0, 128 + 4); blocks(1); CLOSE(0, 6);
    CHECK(c4 == 4 && c1 == 4 && c0 == 0 && agp_st.lp_sbars[0][0] == 4, "its length changed while it is laid (%d, %d, %d: %d bars)", c4, c1, c0, agp_st.lp_sbars[0][0]);
    /* nobody asks: as it always was */
    agp_post(PE_SELECT, 1, 0); agp_post(PE_REC, 1, 0); blocks(1); key(14, 100); wait_beats(0.5); key(14, 0); wait_beats(3.4);
    const int open = agp_st.lp_target; agp_post(PE_REC, 1, 0); CLOSE(1, 6);
    CHECK(!open && agp_st.lp_sbars[1][0] == 4, "with no length asked a bar after 4 is 4, as before (%d)", agp_st.lp_sbars[1][0]);
    CLEAN();
    /* the count-in, and the hand-over, carry it */
    agp_set.click = AGL_CLICK_COUNT;
    agp_post(PE_REC, 0, 2); blocks(1); agp_post(PE_REC, 0, 128 + 1); wait_beats(4.2);
    const int ci = agp_st.lp_target; key(7, 100); wait_beats(0.3); key(7, 0);
    agp_post(PE_REC, 1, 2); blocks(1); CLOSE(0, 3); blocks(1);
    const int h2 = agp_st.lp_rec == 1 ? agp_st.lp_target : -1; CLOSE(1, 4);
    CHECK(ci == 1 && h2 == 2 && agp_st.lp_sbars[0][0] == 1 && agp_st.lp_sbars[1][0] == 2, "counted in and handed over, each as long as it was asked (%d, %d)", ci, h2);
    /* the clock stopped in the middle: what was played, not eight bars of which seven are silent */
    CLEAN();
    agp_post(PE_REC, 0, 8); blocks(1); key(7, 100); wait_beats(0.5); key(7, 0); wait_beats(4.2); agp_post(PE_TRANSPORT, 0, 0); blocks(2);
    CHECK(agp_st.lp_sbars[0][0] == 1, "stopped after a bar and a bit of 8: 1 bar (%d)", agp_st.lp_sbars[0][0]);
    CLEAN();
  }
#endif
  printf("%d of %d checks passed\n", checks - fails, checks);
  return fails ? 1 : 0;
}
