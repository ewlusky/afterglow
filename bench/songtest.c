/* AFTERGLOW – the song as bytes (ag_play.h agp_song_*: the native apps' loops, kept when they close) on the bench: all
 * twelve slots of every track and back, note for note; what is being laid left out; the older images of agp_keep_*;
 * damaged ones; and hands that do anything in any order, with every image held against what the player says it has, and
 * against the count of its changes.
 * Not part of the firmware.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *   cc -O2 -std=c99 -DAG_LOOP_SLOTS -DAG_NOTE_HOOK=st_note -I app -o build/songtest bench/songtest.c app/ag_play.c \
 *      app/ag_engine.c app/ag_bank.c -lm && build/songtest [runs of the hands: 400] [the first one's seed] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "ag_play.h"

static int fails, checks;
static char msg[300];
#define CHECK(c, ...) do { snprintf(msg, sizeof msg, __VA_ARGS__); checks++; if (c) printf("ok   %s\n", msg); else { fails++; printf("FAIL %s\n", msg); } } while (0)

#define SRATE 48000.0f
#define BLK 256
static struct { int blk, track, note; float v; } EV[4096];
static int nev, blk;
void st_note(int on, uint32_t id, int track, int note, float v)
{
  (void)id;
  if (on && nev < 4096) { EV[nev].blk = blk; EV[nev].track = track; EV[nev].note = note; EV[nev].v = v; nev++; }
}
static float L[BLK], R[BLK];
static int quick;                                    /* (the hands: the player alone, no sound made) */
static void block(void)
{
  agp_block(BLK);
  if (!quick) { ag_block_begin(BLK); ag_block_voices(0, AG_SPLIT, 0); ag_block_voices(AG_SPLIT, AG_VOICES, 1); ag_block_end(L, R); }
  blk++;
}
static void blocks(int n) { while (n-- > 0) block(); }
static int beats(double b) { return (int)(b * SRATE * 60.0 / (double)ag_prm.tempo / BLK + 0.5); }
static void key(int k, int vel) { agp_post(PE_KEY, k, vel); }
static void fresh(void)                              /* a program that was just started */
{
  ag_engine_init(SRATE); agp_init(SRATE);
  memset((void *)&agp_set, 0, sizeof agp_set);
  ag_prm.tr[0].sound = 0; ag_prm.tr[1].sound = 21; ag_prm.tr[2].sound = 10; ag_prm.tr[3].sound = 28;
  for (int t = 0; t < AG_TRACKS; t++) { ag_prm.tr[t].level = 0.8f; ag_prm.tr[t].mute = 0; ag_prm.tr[t].m[0] = ag_prm.tr[t].m[1] = ag_prm.tr[t].m[2] = 0.5f; }
  ag_prm.volume = 0.8f; ag_prm.space = 0.0f; ag_prm.tempo = 234.375f;   /* (a beat is 48 blocks, a block 512 of the clock's units: nothing is rounded) */
  agp_set.scale = 1; agp_set.click = AGL_CLICK_OFF; agp_set.key_press = 1;
  blocks(2); nev = 0;
}

#define CAP 160000
static uint8_t img[CAP], im2[CAP], bad[CAP];
static uint32_t w32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* The image read by what ag_loops.h says of it, with no code of the player's: does it hold together, and is it what the
   player shows of itself (agp_st)? -> 0, or what is wrong */
static const char *told(const uint8_t *p, int n)
{
  static char why[120];
  int loops = p[5], at = 24, events = 0, seen[AG_TRACKS][AGL_SLOTS] = { { 0 } }, layers[AG_TRACKS][AGL_SLOTS] = { { 0 } };
  if (n < 24 || memcmp(p, "AGLK", 4) || p[4] != 2 || p[7] || (int)w32(p + 16) != n || w32(p + 20)) return "its head";
  if (loops ? p[6] != agp_st.lp_m : p[6]) return "the first loop's bars";
  for (int i = 0; i < loops; i++) {
    if (at + 24 > n) return "it ends in a loop's head";
    int bars = p[at], nl = p[at + 1], laps = p[at + 2], ev = (int)w32(p + at + 4), t = p[at + 8], s = p[at + 9], sum = 0;
    if (t >= AG_TRACKS || s >= AGL_SLOTS || seen[t][s] || !bars || !nl || laps < nl) return "a loop's head";
    seen[t][s] = bars; layers[t][s] = nl; events += ev; at += 24;
    const uint8_t *lap = p + at, *e = lap + 8 * laps;
    if (at + 8 * (laps + ev) > n) return "it ends in a loop";
    for (int l = 0; l < laps; l++, lap += 8) {
      int m = (int)w32(lap + 4); uint32_t last = 0;
      if ((int)(w32(lap) & 0xFFFFFF) != sum || lap[3] >= nl) return "a lap";
      for (int x = 0; x < m; x++, e += 8) {
        uint32_t when = w32(e) & 0xFFFFFF;
        if (when < last || when >= (uint32_t)bars * 98304u || e[3] < 1 || e[3] > 9) return "an event out of its loop, out of order or of no kind";
        last = when;
      }
      sum += m;
    }
    if (sum != ev) return "its laps' events";
    at += 8 * (laps + ev);
  }
  if (at != n || events != (int)w32(p + 8)) return "its end";
  for (int t = 0; t < AG_TRACKS; t++) {
    if (p[12 + t] != agp_st.lp_slot[t]) return "the slot a track is at";
    for (int s = 0; s < AGL_SLOTS; s++) if (seen[t][s] != agp_st.lp_sbars[t][s]) { snprintf(why, sizeof why, "track %d's slot %d: %d bars, the player has %d", t, s, seen[t][s], agp_st.lp_sbars[t][s]); return why; }
    int c = agp_st.lp_slot[t], want = agp_st.lp_layers[t] - (agp_st.lp_st[t] == AGL_DUB || agp_st.lp_st[t] == AGL_REC);
    if (layers[t][c] != want) { snprintf(why, sizeof why, "track %d: %d layers, the player has %d closed", t, layers[t][c], want); return why; }
  }
  return 0;
}
static int take_image(uint8_t *out)
{
  int n = agp_song_size();
  return n <= CAP && n <= agp_song_cap() && agp_song_read(0, out, n) == n ? n : -1;
}

static uint32_t seed;
static int floods, fullest, odd;                     /* (the hands: how often the memory was filled, how full it got, and how
                                                        many loops were no multiple of the first one's bars) */
static uint32_t rnd(uint32_t n) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed % n; }

/* a loop of a bar with a note and a press, into the slot track t is at */
static void lay(int t, int k, double bars)
{
  int from;
  agp_post(PE_SELECT, t, 0); agp_post(PE_REC, t, 0); blocks(1); from = blk;
  key(k, 60 + k); blocks(beats(0.5)); agp_post(PE_KPRESS, k, 90); blocks(beats(0.25)); key(k, 0);
  blocks(beats(4.0 * bars - 0.3) - (blk - from));
  agp_post(PE_REC, t, 0); blocks(1);
  while (agp_st.lp_st[t] == AGL_REC) block();
}
static int heard(int n, int *from)                   /* everything from the top, n beats of it */
{
  agp_post(PE_TRANSPORT, 0, 0); blocks(2); agp_post(PE_TRANSPORT, 1, 0); nev = 0; blocks(1);
  *from = blk; blocks(beats(n - 0.5));             /* (not up to the next time round, which may fall either side) */
  return nev;
}

/* hands that do anything: -> 0, or what went wrong */
static const char *hands(uint32_t first, int moves)
{
  static char why[200];
  int down[27] = { 0 };
  seed = first * 2654435761u + 1u; if (!seed) seed = 1;
  fresh();
  agp_set.click = (int)rnd(4);
  int n = take_image(img); uint32_t rev = agp_song_rev();
  for (int i = 0; i < moves; i++) {
    int t = (int)rnd(4), s = (int)rnd(AGL_SLOTS), what = (int)rnd(100);
    if (what < 34) { int k = (int)rnd(27); down[k] = !down[k]; key(k, down[k] ? 1 + (int)rnd(127) : 0); }
    else if (what < 40) agp_post(PE_KPRESS, (int)rnd(27), (int)rnd(128));
    else if (what < 58) agp_post(PE_REC, t, 0);
    else if (what < 68) agp_post(PE_QUEUE, t, (int)rnd(4) ? (int)rnd(3) : (int)rnd(2) ? s : 128 + s);
    else if (what < 71) agp_post(PE_QUEUE_SET, (int)rnd(3), 0);
    else if (what < 79) agp_post(PE_KEEP, t, (int)rnd(3) ? 0 : 1 << rnd(4));
    else if (what < 85) {
      int u = (int)rnd(8);
      if (u < 2) agp_post(PE_UNDO, t, 0);
      else if (u < 5) agp_post(PE_STEP, 0, 0);
      else if (u < 7) agp_post(PE_STEP, 1, 0);
      else { agp_post(PE_STAY, 0, 0); ag_prm.tr[t].mute = !ag_prm.tr[t].mute; }
    }
    else if (what < 88) agp_post(PE_CLEAR, t, 0);
    else if (what < 90) agp_post(PE_CLEAR_SLOT, t, (int)rnd(3));
    else if (what < 91) agp_post(PE_CLEAR_ALL, 0, 0);
    else if (what < 95) agp_post(PE_TRANSPORT, (int)rnd(3) != 0, 0);
    else if (what < 99) agp_post(PE_SELECT, t, 0);
    else if (rnd(2)) agp_post(PE_PANIC, 0, 0);
    else {                                           /* (somebody leans in and out for a long time: the loops' memory fills) */
      int k = (int)rnd(27), full = agp_st.lp_rec;
      if (full < 0) { agp_post(PE_REC, t, 0); blocks(1); }
      key(k, 99); blocks(1);
      for (int b = 0; b < 3000; b++) { agp_post(PE_KPRESS, k, b & 1 ? 120 : 10); block(); }
      key(k, 0); down[k] = 0; floods++;
      n = take_image(img); rev = agp_song_rev();
    }
    int wait = rnd(3) ? (int)rnd(12) : (int)rnd((uint32_t)beats(6));
    for (int b = 0; b <= wait; b++) {
      block();
      int m = take_image(im2); uint32_t now = agp_song_rev();
      if (m < 0) return "no image";
      if (now == rev && (m != n || memcmp(img, im2, (size_t)n))) { snprintf(why, sizeof why, "another image and no change counted (move %d, kind %d)", i, what); return why; }
      if (now != rev || b == wait) {
        const char *w = told(im2, m);
        if (agp_st.lp_mem > fullest) fullest = agp_st.lp_mem;
        for (int x = 0; x < AG_TRACKS; x++) { int c = agp_st.lp_sbars[x][agp_st.lp_slot[x]], b1 = agp_st.lp_m; if (c && c != b1 && c != 2 * b1 && c != 4 * b1 && c != 8 * b1) odd++; }
        if (w) { snprintf(why, sizeof why, "%s (move %d, kind %d)", w, i, what); return why; }
        for (int off = 0; off < m; ) {               /* in pieces of any length: the same bytes */
          int want = 1 + (int)rnd(3000), got = agp_song_read((uint32_t)off, bad, want);
          if (got != (m - off < want ? m - off : want) || memcmp(bad, im2 + off, (size_t)got)) return "a piece is not the whole's";
          off += got;
        }
      }
      memcpy(img, im2, (size_t)m); n = m; rev = now;
    }
  }
  /* no loop at all: every piece of the memory is free again, whatever was undone */
  agp_song_load(0, 0); blocks(1);
  if (agp_st.lp_mem || agp_st.lp_undo || agp_st.lp_redo) return "memory lost";
  /* the program ends here, wherever it is: another one starts and has the same song */
  fresh();
  uint32_t was = agp_song_rev();
  if (agp_song_load(img, n) != 1) return "its own image refused";
  if (agp_song_rev() == was) return "a load and no change counted";
  if (take_image(im2) != n || memcmp(img, im2, (size_t)n)) return "loaded and written again: not the same bytes";
  blocks(1);
  return told(im2, n);
}

int main(int argc, char **argv)
{
  int runs = argc > 1 ? atoi(argv[1]) : 400; uint32_t first = argc > 2 ? (uint32_t)atoi(argv[2]) : 1u;
  /* ---------------------------------------------------------------- nothing yet */
  fresh();
  int n = take_image(img);
  CHECK(n == 24 && !told(img, n), "no loop: a song all the same, %d bytes", n);
  CHECK(agp_song_load(img, n) == 1 && agp_song_size() == 24, "and it loads");
  /* ---------------------------------------------------------------- twelve loops a track */
  fresh();
  lay(0, 3, 1);
  for (int t = 0; t < AG_TRACKS; t++) for (int s = 0; s < AGL_SLOTS; s++) {
    if (!t && !s) continue;
    agp_post(PE_QUEUE, t, s); blocks(1);
    while (agp_st.lp_slot[t] != s) block();
    lay(t, (t * AGL_SLOTS + s) % 27, s % 3 == 2 ? 2 : 1);
  }
  agp_post(PE_REC, 2, 0); blocks(2); key(20, 90); blocks(beats(1)); key(20, 0); blocks(beats(1)); agp_post(PE_REC, 2, 0); blocks(2);   /* (a layer) */
  for (int t = 0; t < AG_TRACKS; t++) { agp_post(PE_QUEUE, t, 2 + 3 * t); blocks(1); while (agp_st.lp_slot[t] != 2 + 3 * t) block(); }
  n = take_image(img);
  const char *w = told(img, n);
  int full = 0; for (int t = 0; t < AG_TRACKS; t++) for (int s = 0; s < AGL_SLOTS; s++) full += agp_st.lp_sbars[t][s] > 0;
  CHECK(full == 48 && img[5] == 48 && !w, "48 loops, and all of them in the image: %d bytes (%s)", n, w ? w : "as the player has them");
  /* what each set of slots plays, before and after another program has them */
  static struct { int track, note, at; float v; } was[12][256]; int wn[12], from, mem = agp_st.lp_mem;
  for (int s = 0; s < AGL_SLOTS; s++) {
    agp_post(PE_TRANSPORT, 0, 0); blocks(2); agp_post(PE_QUEUE_SET, s, 0); blocks(2);
    wn[s] = heard(16, &from); if (wn[s] > 256) wn[s] = 256;
    for (int i = 0; i < wn[s]; i++) { was[s][i].track = EV[i].track; was[s][i].note = EV[i].note; was[s][i].at = EV[i].blk - from; was[s][i].v = EV[i].v; }
  }
  fresh();
  int r = agp_song_load(img, n); blocks(1);
  w = told(img, n);
  CHECK(r == 1 && !w && !agp_st.tp_run && agp_st.lp_rec < 0 && agp_st.lp_mem == mem, "another program: all back, stopped, every track where it was, the same memory (%s)", w ? w : "as the image has them");
  CHECK(take_image(im2) == n && !memcmp(img, im2, (size_t)n), "written again: byte for byte the same image");
  int same = 1, all = 0;
  for (int s = 0; s < AGL_SLOTS; s++) {
    agp_post(PE_TRANSPORT, 0, 0); blocks(2); agp_post(PE_QUEUE_SET, s, 0); blocks(2);
    int m = heard(16, &from);
    if (m != wn[s] || !m) same = 0;
    for (int i = 0; i < m && i < wn[s]; i++) if (was[s][i].track != EV[i].track || was[s][i].note != EV[i].note || was[s][i].at != EV[i].blk - from || was[s][i].v != EV[i].v) same = 0;
    all += m;
  }
  CHECK(same, "every set of slots plays the same notes, at the same blocks, as hard as before (%d notes)", all);
  /* ---------------------------------------------------------------- what is being laid is left out */
  fresh(); lay(0, 5, 1);
  n = take_image(img); uint32_t rev = agp_song_rev();
  agp_post(PE_REC, 0, 0); blocks(2); key(9, 100); blocks(beats(5)); key(9, 0); key(11, 80); blocks(beats(1));
  CHECK(agp_st.lp_st[0] == AGL_DUB && take_image(im2) == n && !memcmp(img, im2, (size_t)n) && agp_song_rev() == rev, "a layer being laid, twice round already: the song is as it was before it, and no change counted");
  key(11, 0); agp_post(PE_REC, 0, 0); blocks(2);
  CHECK(agp_song_rev() != rev && take_image(im2) > n && !told(im2, agp_song_size()), "it closes: a change, and it is in the song");
  agp_post(PE_SELECT, 1, 0); agp_post(PE_REC, 1, 0); blocks(2); key(4, 90); blocks(beats(1));
  n = take_image(img);
  CHECK(agp_st.lp_st[1] == AGL_REC && img[5] == 1, "another track's first take: the song has the one loop still");
  key(4, 0);
  /* ---------------------------------------------------------------- a take with nothing in it, and "clear all" */
  fresh();
  agp_post(PE_REC, 0, 0); blocks(beats(3.8)); agp_post(PE_REC, 0, 0); blocks(beats(0.5));
  agp_post(PE_QUEUE, 0, 1); blocks(beats(4.5));
  int had = agp_st.lp_sbars[0][0];
  agp_post(PE_CLEAR_ALL, 0, 0); blocks(2);
  CHECK(had == 1 && !agp_st.lp_any && !agp_st.lp_sbars[0][0], "a silent loop that waits goes with \"clear all\" (%d bars before, %d after)", had, agp_st.lp_sbars[0][0]);
  /* ---------------------------------------------------------------- the older images */
  fresh(); lay(0, 5, 1); lay(3, 8, 2);
  int k1 = agp_keep_save(im2, CAP);
  int n1 = heard(8, &from);
  fresh();
  agp_post(PE_QUEUE, 3, 7); blocks(2);
  r = agp_song_load(im2, k1); blocks(1);
  CHECK(k1 > 0 && im2[4] == 1 && r == 1 && agp_st.lp_sbars[0][0] == 1 && agp_st.lp_sbars[3][0] == 2 && agp_st.lp_slot[3] == 0, "an image of the FM-1's kind (version 1): its loops, each in its track's first slot");
  CHECK(heard(8, &from) == n1 && n1 > 0, "and they play (%d notes)", n1);
  /* ---------------------------------------------------------------- damage */
  fresh(); lay(0, 5, 1); agp_post(PE_QUEUE, 0, 4); blocks(1); while (agp_st.lp_slot[0] != 4) block();
  lay(0, 7, 2); lay(2, 9, 1);
  n = take_image(img);
  int torn = 0, wrong = 0, taken = 0;
  for (int m = 0; m < n; m++) { memcpy(bad, img, (size_t)m); if (agp_song_load(bad, m) || agp_song_size() != 24) torn++; }
  CHECK(!torn && !agp_song_load(0, 0), "cut anywhere (%d ways): refused, and no loop left", n);
  for (int i = 0; i < n; i++) for (int bit = 0; bit < 8; bit++) {
    memcpy(bad, img, (size_t)n); bad[i] ^= (uint8_t)(1 << bit);
    int ok = agp_song_load(bad, n), m = take_image(im2);
    if (ok) bad[20] = 0;                             /* (the key it was kept in: a song in the pages' way does not say it) */
    if (ok) { taken++; if (m != n || memcmp(bad, im2, (size_t)n)) wrong++; } else if (m != 24) wrong++;
  }
  CHECK(!wrong, "any one bit turned (%d ways): refused with no loop left, or taken exactly as it says (%d: a value in range)", 8 * n, taken);
  bad[0] = 0; memcpy(bad, img, (size_t)n); bad[4] = 3;
  CHECK(!agp_song_load(bad, n), "a version there is not yet: refused");
  CHECK(agp_song_load(img, n) == 1 && take_image(im2) == n && !memcmp(img, im2, (size_t)n), "and after all of it the good one loads, with all of the memory there");
  /* ---------------------------------------------------------------- hands that do anything */
  quick = 1;
  int broken = 0, loops = 0, most = 0;
  for (int i = 0; i < runs; i++) {
    const char *what = hands(first + (uint32_t)i, 160);
    if (what && broken++ < 5) printf("     seed %u: %s\n", first + (unsigned)i, what);
    loops += img[5]; if (img[5] > most) most = img[5];
  }
  CHECK(!broken && (runs < 50 || loops > runs), "%d hands that do anything: every image is what the player has, no change goes uncounted, and another program gets it back (%d loops at the end, at most %d)", runs, loops, most);
  printf("     (the memory was filled %d times, to %d %%; a loop that is no multiple of the first was seen %d times)\n", floods, fullest, odd);
  printf("songtest: %d checks, %d failed\n", checks, fails);
  return fails != 0;
}
