/* GlowCore – the loops by letter and the arrangement (app/ag_letters.h, ag_loops.h): every way into a letter plays the same notes at
 * the same times, each loop has its own length, and what is kept comes back.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *   run.sh builds and runs it: lettertest [rounds of random playing, 40]
 * The player is included whole, for what it keeps to itself. Notes and times are compared, not sound: voices carry chance. */
#undef _FORTIFY_SOURCE                               /* (Apple's <string.h> makes memset a macro, and the player declares it itself: glow_copy.h) */
#define _FORTIFY_SOURCE 0
#undef _USE_FORTIFY_LEVEL
#define _USE_FORTIFY_LEVEL 0
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ag_play.c"

static int fails;
#define OK(c, ...) do { int ok_ = (c); if (!ok_) fails++; printf(ok_ ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); } while (0)
static unsigned seed = 1;
static int rnd(int n) { seed = seed * 1103515245u + 12345u; return (int)((seed >> 8) % (unsigned)n); }

/* ---- what the loops start and let go, and when: in units of the clock since `mark` ---- */
#define N 65536
typedef struct { int64_t at; int t, note, on; } hit;
static hit H[N]; static int hn;
static int64_t clk;                                  /* the units since the engine began */
static int down[AG_TRACKS][LP_POLY];                 /* the note of each place among a track's loop touches (0: none) */
static uint32_t downs[AG_TRACKS][LP_POLY];
static void look(void)
{
  for (int t = 0; t < AG_TRACKS; t++) for (int j = 0; j < LP_POLY; j++) {
    const int s = LN[t][j].on == 1 ? ct_find(SRC_LOOP, t, j) : -1;
    const int note = s >= 0 ? MT[s].root + 1 : 0;
    const uint32_t id = (uint32_t)LN[t][j].ser << 8 | LN[t][j].layer;
    if (note == down[t][j] && (!note || id == downs[t][j])) continue;
    if (down[t][j] && hn < N) H[hn++] = (hit){ clk, t, down[t][j] - 1, 0 };
    if (note && hn < N) H[hn++] = (hit){ clk, t, note - 1, 1 };
    down[t][j] = note; downs[t][j] = id;
  }
}
#define FR 32
static void block(void) { agp_block(FR); look(); clk += tp_du; }
static void begin(int letters)
{
  ag_engine_init(48000); agp_init(48000); memset((void *)&agp_set, 0, sizeof agp_set);
  agp_set.scale = 1; agp_set.slide_rel = 1; agp_set.click = AGL_CLICK_OFF; agp_set.lp_full = 1; agp_set.lp_letters = letters;
  ag_prm.tempo = 120; pqr = pqw = 0; clk = 0; hn = 0; memset(down, 0, sizeof down);
  for (int i = 0; i < 4; i++) block();
}
static void ask(int ev, int a, int b) { agp_post(ev, a, b); }
static void run(float bars) { if (pqr != pqw) block(); const int64_t to = clk + (int64_t)(bars * U_BAR); if (!tp_run) { for (int i = 0; i < 100; i++) block(); return; } while (clk < to) block(); }
static int32_t in_bar(void) { return tp_beat * U_BEAT + beat_u; }
static void to_line(void) { block(); while (in_bar() + tp_du < U_BAR && in_bar() > U_BEAT) block(); while (in_bar() + tp_du < U_BAR && in_bar() > 0) block(); block(); }   /* (just past a bar line) */
static void tap(int t, int note, float beats, float gap)
{
  if (sel != t) { agp_post(PE_SELECT, t, 0); block(); }
  agp_midi_pad(0x90, note, 100); run(beats / 4); agp_midi_pad(0x80, note, 64); run(gap / 4);
}
/* a take on track t of so many bars: a note on each beat, going up from `from` */
static void take(int t, int bars, int from)
{
  ask(PE_REC, t, 0); block();
  for (int b = 0; b < 4 * bars; b++) tap(t, from + b % 24, 0.5f, 0.5f);
  if (rec_t >= 0) ask(PE_REC, t, 0);
  while (rec_t >= 0) block();
}
/* what track t (-1: all) starts in so many bars from the next time the letter is at its top */
static int64_t top(void) { do block(); while (!(tp_pos + tp_du >= lt_len())); return clk - tp_du + (lt_len() - tp_pos); }
typedef struct { int at, t, note; } on;
static int cmp(const void *a, const void *b) { const on *x = a, *y = b; return x->at != y->at ? x->at - y->at : x->t != y->t ? x->t - y->t : x->note - y->note; }
static int starts(int64_t from, float bars, on *o, int most)   /* what began from there on, in the order of time: its thirty-second, track, note */
{
  int n = 0;
  for (int i = 0; i < hn && n < most; i++) {
    const int64_t d = H[i].at - from + 2 * FR * 2;   /* (seen at its block's beginning) */
    if (!H[i].on || d < 0 || d >= (int64_t)(bars * U_BAR)) continue;
    o[n++] = (on){ (int)(d / (U_BEAT / 8)), H[i].t, H[i].note };
  }
  qsort(o, (size_t)n, sizeof *o, cmp);
  return n;
}
static int same(const on *a, int n, const on *b, int m)
{
  if (n != m) return 0;
  for (int i = 0; i < n; i++) if (a[i].t != b[i].t || a[i].note != b[i].note || abs(a[i].at - b[i].at) > 1) return 0;
  return 1;
}
static void show(const on *a, int n) { for (int i = 0; i < n && i < 40; i++) printf(" %d:%d.%d", a[i].at, a[i].t, a[i].note); printf("\n"); }

static on A[4096], B[4096];

static void lengths(void)
{
  begin(0); take(0, 4, 48); to_line(); take(1, 2, 60);
  OK(LK[1].bars == 4, "without letters nothing changes: 2 bars after 4 are 4 (%d)", LK[1].bars);
  begin(0); ask(PE_REC, 0, 0); run(12); OK(LK[0].bars == 8, "and a first take closes at 8 (%d)", LK[0].bars);
  begin(1); take(0, 4, 48); to_line(); take(1, 2, 60);
  OK(LK[0].bars == 4 && LK[1].bars == 2, "2 bars after 4 are 2 (%d, %d)", LK[0].bars, LK[1].bars);
  begin(1); take(0, 12, 48); OK(LK[0].bars == 12, "a take of 12 bars is 12 (%d)", LK[0].bars);
  begin(1); ask(PE_REC, 0, 0); run(40); OK(LK[0].bars == 32, "a take left alone closes at 32 (%d)", LK[0].bars);
  for (int b = 1; b <= 32; b++) { begin(1); take(0, b, 36); if (LK[0].bars != b) { OK(0, "a take of %d bars is %d", b, LK[0].bars); return; } }
  OK(1, "a take of 1 to 32 bars is as long as it was played");
  /* what was played is what goes round, from the first time */
  begin(1); take(0, 3, 48); hn = 0;
  const int64_t f = top(); run(6.2f);
  const int n = starts(f, 3, A, 4096), m = starts(f + 3 * U_BAR, 3, B, 4096);
  OK(n == 12 && A[0].note == A[0].note && same(A, n, B, m), "3 bars go round in 3 (%d notes, %d)", n, m);
}
static void round_in_letter(void)
{
  begin(1); take(0, 8, 36); to_line(); take(1, 3, 60);
  OK(LK[0].bars == 8 && LK[1].bars == 3 && lt_len() == 8 * U_BAR, "3 bars beside 8: the letter is 8 long");
  hn = 0; const int64_t f = top(); run(16.5f);
  const int n = starts(f, 8, A, 4096), m = starts(f + 8 * U_BAR, 8, B, 4096);
  int c[8] = { 0 }, first[8] = { 0 };
  for (int i = 0; i < n; i++) if (A[i].t == 1) { const int b = A[i].at / 32; if (!c[b]++) first[b] = A[i].note; }
  OK(first[0] == first[3] && first[3] == first[6] && first[1] == first[4] && first[4] == first[7] && first[2] == first[5] && first[0] != first[1] && first[1] != first[2],
     "they go 3, 3, 2 (%d %d %d %d %d %d %d %d)", first[0], first[1], first[2], first[3], first[4], first[5], first[6], first[7]);
  OK(same(A, n, B, m), "and the next round of the letter is the same (%d notes, %d)", n, m);
  /* a longer take makes the letter longer */
  to_line(); while (tp_pos > U_BAR / 8) block();
  take(2, 12, 40);
  OK(LK[2].bars == 12 && lt_len() == 12 * U_BAR && tp_pos < U_BAR / 4, "a take of 12 bars from the top makes it 12, and it begins again (bar %d)", (int)(tp_pos / U_BAR) + 1);
}
/* two letters with loops of different lengths: A 4 and 2 and 3 bars, B 2 and 5 */
static void two(void)
{
  begin(1); take(0, 4, 36); to_line(); take(1, 2, 60); to_line(); take(2, 3, 72);
  ask(PE_LOOPS, AGLT_LETTER, 1); to_line(); block();
  take(0, 2, 40); to_line(); take(3, 5, 80);
}
static void ways(void)
{
  two();
  OK(lt_now == 1 && lt_len() == 5 * U_BAR && sl_bars(0, 0) == 4 && sl_bars(1, 0) == 2 && sl_bars(2, 0) == 3, "two letters: 4, 2 and 3 bars, then 2 and 5");
  OK(!LK[1].bars && !LK[2].bars, "what B has nothing for is silent in it");
  /* A, by hand, on a bar line in the middle of B */
  while (tp_pos < U_BAR + U_BAR / 2) block();
  hn = 0; ask(PE_LOOPS, AGLT_LETTER, 0); block();
  OK(agp_lt.next == 0 && agp_lt.asked == 1 && agp_lt.go > 1.5f && agp_lt.go <= 2.0f, "a letter asked for: %g beats to go", (double)agp_lt.go);
  int64_t f = clk + (U_BAR - in_bar() - tp_du); while (lt_now != 0) block();
  run(4.1f); const int n = starts(f, 4, A, 4096);
  OK(n > 20 && A[0].at <= 1 && A[0].t == 0, "it comes in on the next bar line, from its top (%d notes in its 4 bars)", n);
  /* the other way: the clock stopped, A, PLAY */
  ask(PE_LOOPS, AGLT_LETTER, 1); run(2); ask(PE_TRANSPORT, 0, 0); block(); ask(PE_LOOPS, AGLT_LETTER, 0); block(); hn = 0; ask(PE_TRANSPORT, 1, 0);
  f = clk; block(); run(4.1f); int m = starts(f, 4, B, 4096);
  OK(same(A, n, B, m), "from PLAY it is the same (%d)", m);
  if (!same(A, n, B, m)) { show(A, n); show(B, m); }
  /* at the end of B */
  ask(PE_LOOPS, AGLT_LETTER, 1); to_line(); run(0.5f); hn = 0; ask(PE_LOOPS, AGLT_LETTER, 256); block();
  OK(agp_lt.asked == 2 && agp_lt.go > 16.0f, "asked for the end: %g beats to go", (double)agp_lt.go);
  f = clk - tp_du - tp_pos + 5 * U_BAR; while (lt_now != 0) block();
  run(4.1f); m = starts(f, 4, B, 4096);
  OK(same(A, n, B, m), "at the end of the other it is the same (%d)", m);
  /* a little late: it is there at once, where it would be */
  ask(PE_LOOPS, AGLT_LETTER, 1); to_line(); run(1.0f); while (in_bar() > U_BAR / 2) block();
  while (in_bar() + tp_du < U_BEAT / 5) block();
  hn = 0; f = clk - in_bar() - tp_du + tp_du; f = clk - (in_bar());
  ask(PE_LOOPS, AGLT_LETTER, 0); block(); OK(lt_now == 0, "a fifth of a beat after the line: at once");
  f = clk - tp_du - tp_pos; run(4.1f); m = starts(f, 4, B, 4096);
  int miss = 0, extra = 0;
  for (int i = 0; i < n; i++) { int k = A[i].at <= 1; for (int j = 0; j < m; j++) if (A[i].t == B[j].t && A[i].note == B[j].note && abs(A[i].at - B[j].at) <= 2) k = 1; if (!k) miss++; }
  for (int i = 0; i < m; i++) { int k = 0; for (int j = 0; j < n; j++) if (A[j].t == B[i].t && A[j].note == B[i].note && abs(A[j].at - B[i].at) <= 2) k = 1; if (!k) extra++; }
  OK(miss == 0 && extra <= 3, "and in time from there on (%d missing past its first beat, %d begin a little late)", miss, extra);
  /* the same letter asked twice: called off */
  ask(PE_LOOPS, AGLT_LETTER, 1); block(); ask(PE_LOOPS, AGLT_LETTER, 1); block(); run(1.5f);
  OK(lt_now == 0 && agp_lt.next == -1, "asked for again: called off");
  /* one track alone */
  to_line(); ask(PE_QUEUE, 0, 1); to_line(); run(0.5f);
  OK(lk_slot[0] == 1 && lt_alone[0] && lt_now == 0 && LK[1].bars == 2, "one track alone goes to the other letter's loop");
  ask(PE_LOOPS, AGLT_LETTER, 0); to_line(); block();
  OK(lk_slot[0] == 0 && !lt_apart(), "its letter asked for: it is back");
}
static int letters_on(char *out, int most)                 /* the letters from here on, one for every bar */
{
  int n = 0;
  while (n < most) { to_line(); run(0.5f); out[n++] = (char)('A' + lt_now); }
  out[n] = 0; return n;
}
static void arrangement(void)
{
  char s[64];
  two(); ask(PE_TRANSPORT, 0, 0); block();
  static const char L_[] = "AABA";
  for (int i = 0; i < 4; i++) ask(PE_LOOPS, AGLT_INSERT, 255 | (L_[i] - 'A') << 8);
  block(); OK(agp_lt.steps == 4 && agp_lt.of[2] == 1 && agp_lt.song == AGL_SONG_OFF, "AABA written");
  ask(PE_LOOPS, AGLT_SONG, 1); block(); OK(agp_lt.song == AGL_SONG_ON && lt_now == 0, "it is on: at A");
  hn = 0; ask(PE_TRANSPORT, 1, 0); const int64_t f = clk; block();
  s[0] = 'A'; letters_on(s, 34);
  /* (it looks half a bar after each line, from the first line after the start) */
  OK(!strcmp(s, "AAAAAAABBBBBAAAAAAAAAAAABBBBBAAAAA") || (printf("     %s\n", s), 0), "A A B A and again, each letter its own length");
  /* the same notes at the same times as by hand */
  const int n = starts(f, 17, A, 4096);
  ask(PE_LOOPS, AGLT_SONG, 0); ask(PE_TRANSPORT, 0, 0); block(); ask(PE_LOOPS, AGLT_LETTER, 0); block();
  hn = 0; ask(PE_TRANSPORT, 1, 0); const int64_t g = clk; block();
  run(7.5f); ask(PE_LOOPS, AGLT_LETTER, 256 | 1); run(3); OK(lt_now == 1, "by hand: B"); run(1); ask(PE_LOOPS, AGLT_LETTER, 256 | 0); run(6);
  const int m = starts(g, 17, B, 4096);
  OK(n > 60 && same(A, n, B, m), "by hand it is the same, note for note (%d, %d)", n, m);
  /* paused by a tap, and on again */
  ask(PE_TRANSPORT, 0, 0); block(); ask(PE_LOOPS, AGLT_SONG, 1); block(); ask(PE_TRANSPORT, 1, 0); block(); run(1);
  ask(PE_LOOPS, AGLT_LETTER, 1); to_line(); block();
  OK(agp_lt.song == AGL_SONG_PAUSED && lt_now == 1 && agp_lt.step == 0, "a letter by hand pauses it");
  run(11); OK(lt_now == 1, "and goes round");
  ask(PE_LOOPS, AGLT_SONG, 1); block(); OK(agp_lt.next == 0 && agp_lt.step == 0, "back to it: the second A is next");
  while (lt_now == 1) block();
  block(); OK(agp_lt.step == 1 && agp_lt.song == AGL_SONG_ON, "and comes at the letter's end");
  ask(PE_LOOPS, AGLT_STAY, 1); run(9); OK(lt_now == 0 && agp_lt.step == 1, "stay: it stays"); ask(PE_LOOPS, AGLT_STAY, 0);
  while (lt_now == 0) block();
  block(); OK(agp_lt.step == 2, "and goes on");
  /* changed while it plays */
  ask(PE_LOOPS, AGLT_REMOVE, 0); block(); OK(agp_lt.step == 1 && agp_lt.steps == 3, "one taken out before it: its place moves with it");
  ask(PE_LOOPS, AGLT_INSERT, 0 | 1 << 8); block(); OK(agp_lt.step == 2 && agp_lt.of[0] == 1, "one put in: the same");
  ask(PE_LOOPS, AGLT_INSERT, 255 | 7 << 8); block(); ask(PE_LOOPS, AGLT_CLEAR, 0); block();
  run(12); OK(lt_now == 1 && lt_song == AGL_SONG_ON, "a letter with nothing in it is passed over");
  ask(PE_LOOPS, AGLT_WIPE, 0); block(); OK(agp_lt.song == AGL_SONG_OFF && agp_lt.steps == 0, "wiped: it is off");
  for (int how = 0; how < 2; how++) {                /* Stay goes with the arrangement: the next one moves on */
    if (tp_run) ask(PE_TRANSPORT, 0, 0);
    two(); ask(PE_LOOPS, AGLT_LETTER, 0); to_line(); block();
    ask(PE_LOOPS, AGLT_INSERT, 255); ask(PE_LOOPS, AGLT_SONG, 1); ask(PE_LOOPS, AGLT_STAY, 1); block();
    const int stayed = agp_lt.stay; if (how) ask(PE_LOOPS, AGLT_REMOVE, 0); else ask(PE_LOOPS, AGLT_WIPE, 0);
    ask(PE_LOOPS, AGLT_INSERT, 255); ask(PE_LOOPS, AGLT_INSERT, 255 | 1 << 8); ask(PE_LOOPS, AGLT_SONG, 1); block();
    run(4.5f); OK(stayed && !agp_lt.stay && lt_now == 1, "%s while it stayed: the next arrangement goes on", how ? "its last letter taken out" : "wiped");
    ask(PE_LOOPS, AGLT_WIPE, 0); block();
  }
  for (int i = 0; i < 70; i++) { ask(PE_LOOPS, AGLT_INSERT, 255); block(); }
  OK(agp_lt.steps == AGL_STEPS, "it holds %d", (int)agp_lt.steps);
}
static void a_copy(void)
{
  two(); ask(PE_LOOPS, AGLT_LETTER, 0); to_line(); block(); run(4);
  hn = 0; int64_t f = top(); run(4.1f); const int n = starts(f, 4, A, 4096), free0 = nfree;
  to_line(); run(0.6f); ask(PE_LOOPS, AGLT_NEW, 255); block();
  OK(sl_bars(0, 2) == 4 && sl_bars(1, 2) == 2 && sl_bars(2, 2) == 3 && !sl_bars(3, 2) && agp_lt.next == 2, "a new letter is a copy of what plays, and is next");
  hn = 0; f = clk + (U_BAR - in_bar() - tp_du); while (lt_now != 2) block();
  run(4.1f); int m = starts(f, 4, B, 4096); OK(same(A, n, B, m), "it plays the same (%d, %d)", n, m);
  ask(PE_LOOPS, AGLT_LETTER, 0); to_line(); block(); ask(PE_STEP, 0, 0); block();
  OK(!lt_has(2) && lt_has(0) && nfree + hi_ch == free0, "one Undo takes it back, all of it");
  ask(PE_LOOPS, AGLT_NEW, 256 | 255); to_line(); block(); OK(lt_now == 2 && !lt_len() && tp_run, "an empty one: silence, and the clock goes on");
  take(1, 1, 50); OK(LK[1].bars == 1 && lt_len() == U_BAR, "to record in");
}
static void kept(void)
{
  static uint8_t I[4 << 20], J[4 << 20];
  two(); int n = agp_song_size(); agp_song_read(0, I, n);
  OK(I[4] == 2, "a song with no arrangement is written as it always was");
  begin(1); OK(agp_song_load(I, n) == 1 && lt_now == 1 && !lt_apart() && sl_bars(0, 0) == 4 && LK[3].bars == 5, "it opens, at its letter");
  OK(agp_song_size() == n && agp_song_read(0, J, n) == n && !memcmp(I, J, (size_t)n), "and is the same again");
  for (int i = 0; i < 5; i++) ask(PE_LOOPS, AGLT_INSERT, 255 | (i & 1) << 8);
  ask(PE_LOOPS, AGLT_SONG, 1); block(); n = agp_song_size(); agp_song_read(0, I, n);
  OK(I[4] == 3 && n <= agp_song_cap(), "with one it says so");
  begin(1); OK(agp_song_load(I, n) == 1 && lt_n == 5 && lt_of[1] == 1 && lt_of[2] == 0 && lt_song == AGL_SONG_ON, "the arrangement opens with it");
  OK(agp_song_size() == n && agp_song_read(0, J, n) == n && !memcmp(I, J, (size_t)n), "and is the same again");
  { int all = 1; for (int o = 0; o < n && all; o += 7) { uint8_t x[7]; const int g = agp_song_read((uint32_t)o, x, 7); all = g == (n - o < 7 ? n - o : 7) && !memcmp(x, I + o, (size_t)g); } OK(all, "read in pieces too"); }
  int bad = 0;
  for (int i = 0; i < 400; i++) { memcpy(J, I, (size_t)n); const int at = i < 100 ? n - 1 - rnd(KS_TAIL) : rnd(n); J[at] ^= (uint8_t)(1 + rnd(255)); if (agp_song_load(J, n)) { const int z = agp_song_size(); if (z < KS_HEAD || z > agp_song_cap()) bad++; } }
  for (int i = 0; i < 200; i++) if (agp_song_load(I, rnd(n))) bad++;
  OK(!bad && nfree + hi_ch <= LP_CHUNKS, "a damaged one is refused, or is whole");
  /* one from before the letters, its tracks at different loops */
  begin(0); take(0, 2, 48); ask(PE_QUEUE, 0, 1); to_line(); block(); take(0, 4, 50); to_line(); take(1, 2, 60); n = agp_song_size(); agp_song_read(0, I, n);
  begin(1); OK(agp_song_load(I, n) == 1 && sl_bars(0, 0) == 2 && sl_bars(0, 1) == 4, "a song from before the letters opens");
  ask(PE_TRANSPORT, 1, 0); block(); run(9); OK(tp_run, "and plays");
}
static void keys_and_rec(void)
{
  begin(1); take(0, 2, 60); to_line(); hn = 0; int64_t f = top(); run(2.1f); int n = starts(f, 2, A, 4096);
  agp_set.key = 5; block(); hn = 0; f = top(); run(2.1f); int m = starts(f, 2, B, 4096);
  int moved = n == m && n > 0; for (int i = 0; i < n && moved; i++) moved = B[i].note == A[i].note + 5;
  OK(moved, "the key moves: the letter with it");
  ask(PE_LOOPS, AGLT_NEW, 255); to_line(); block(); agp_set.key = 0; block(); hn = 0; f = top(); run(2.1f); m = starts(f, 2, B, 4096);
  OK(same(A, n, B, m), "a copy made in another key too");
  /* a letter asked for while a take is laid waits for it */
  two(); ask(PE_LOOPS, AGLT_LETTER, 0); to_line(); block();
  ask(PE_REC, 3, 0); block(); ask(PE_LOOPS, AGLT_LETTER, 1);
  for (int b = 0; b < 12; b++) tap(3, 84 + b % 3, 0.5f, 0.5f);
  OK(lt_now == 0 && rec_t == 3, "a letter asked for while a take is laid waits"); ask(PE_REC, 3, 0); while (rec_t >= 0) block();
  to_line(); block(); OK(lt_now == 1 && sl_bars(3, 0) == 3 && sl_bars(3, 1) == 5, "and comes when it is closed, which is in its own letter");
  /* a layer over a loop of 3 in a letter of 4, across the letter's end */
  ask(PE_LOOPS, AGLT_LETTER, 0); to_line(); block(); ask(PE_REC, 2, 0); block();
  for (int b = 0; b < 40; b++) tap(2, 90 + b % 5, 0.4f, 0.6f);
  ask(PE_REC, 2, 0); block(); block();
  int in_order = LK[2].nl == 2;
  for (int i = 0; i < LK[2].nlap; i++) for (int j = 1; j < LK[2].lp[i].n; j++) in_order &= LEV_T(lev_at(&LK[2], LK[2].lp[i].ev0 + j)) >= LEV_T(lev_at(&LK[2], LK[2].lp[i].ev0 + j - 1));
  for (int i = 0; i < LK[2].nev; i++) in_order &= LEV_T(lev_at(&LK[2], i)) < L_of(&LK[2]);
  OK(in_order, "a layer over 3 bars in a letter of 4 keeps its laps in order (%d laps)", LK[2].nlap);
}
static void counted_in(void)                         /* what is asked for while REC counts in leaves the take alone */
{
  for (int how = 0; how < 2; how++) {
    two(); ask(PE_TRANSPORT, 0, 0); block();
    ask(PE_LOOPS, AGLT_INSERT, 255); ask(PE_LOOPS, AGLT_INSERT, 255 | 1 << 8); ask(PE_LOOPS, AGLT_LETTER, 2); block();
    agp_set.click = AGL_CLICK_REC; ask(PE_REC, 0, 0); block();
    const int counts = rec_t == 0 && tp_cin > 0 && LK[0].st == AGL_ARMED;
    ask(PE_LOOPS, AGLT_SONG, how ? 1 | 256 | 1 << 8 : 1); block();
    ask(PE_LOOPS, how ? AGLT_LETTER : AGLT_NEW, how ? 0 : 255); block();
    const int stays = lt_now == 2 && rec_t == 0 && LK[0].st == AGL_ARMED;
    for (int i = 0; tp_cin > 0 && i < 9000; i++) block();
    block(); const int lays = LK[0].st == AGL_REC;
    for (int b = 0; b < 4; b++) tap(0, 60 + b, 0.5f, 0.5f);
    if (rec_t >= 0) ask(PE_REC, 0, 0);
    for (int i = 0; rec_t >= 0 && i < 9000; i++) block();
    OK(counts && stays && lays && rec_t < 0 && sl_bars(0, 2) >= 1, "the arrangement turned on while REC counts in (%d): the take is laid all the same (%d %d %d, %d bars)", how, counts, stays, lays, sl_bars(0, 2));
    int went = 0; for (int i = 0; i < 60000 && !went; i++) { block(); went = lt_now != 2; }
    OK(went, "and the letters go on after it");
  }
}
static void early(void)                              /* nothing goes round, the clock runs: a take begun just before the line has its top on it */
{
  begin(1); take(0, 1, 60); ask(PE_LOOPS, AGLT_LETTER, 1); to_line(); block();
  while (in_bar() < 3 * U_BEAT + U_BEAT * 3 / 4) block();
  ask(PE_REC, 0, 0); while (in_bar() > U_BEAT) block();
  for (int b = 0; b < 8; b++) tap(0, 72 + b, 0.5f, 0.5f);
  if (rec_t >= 0) ask(PE_REC, 0, 0);
  while (rec_t >= 0) block();
  int32_t at = -1; for (int i = 0; i < LK[0].nev && at < 0; i++) at = LEV_T(lev_at(&LK[0], i));
  OK(LK[0].bars == 2 && at >= 0 && at < U_BEAT / 8, "a take begun a quarter of a beat early has its top on the line (%d bars, its first note at %d)", LK[0].bars, (int)at);
}
static void keep_that(void)
{
  for (int odd = 0; odd < 2; odd++) {
  begin(1); take(0, 4, 48); to_line(); run(1.0f + (float)odd);
  to_line(); const int p = (int)(tp_pos / U_BAR);
  for (int b = 0; b < 8; b++) tap(1, 72 + b, 0.5f, 0.5f);
  ask(PE_KEEP, 1, 0); block();
  OK(LK[1].bars == 2 && LK[0].bars == 4, "what was just played, 2 bars, goes round in 2 beside 4 (%d)", LK[1].bars);
  hn = 0; const int64_t f = top(); run(4.1f); const int n = starts(f, 4, A, 4096); int first = -1;
  for (int i = 0; i < n && first < 0; i++) if (A[i].t == 1) first = A[i].note;
  OK(first == (p % 2 ? 76 : 72), "it keeps its place in the letter (played from bar %d; its top has %d)", p + 1, first);
  }
  begin(1); take(0, 6, 48); to_line(); for (int b = 0; b < 19; b++) tap(1, 60 + b % 12, 0.5f, 0.5f);
  ask(PE_KEEP, 1, 0); block(); OK(LK[1].bars == 6, "5 bars in a letter of 6 are kept as 6 (%d)", LK[1].bars);
}
static void full(void)                               /* the room runs out: what there is stays whole */
{
  begin(1); int bars = 0, letters = 0;
  ask(PE_REC, 0, 0); block();
  for (int f = 0; f < 5; f++) agp_midi_pad(0x91 + f, 48 + 3 * f, 100);
  for (int i = 0; rec_t >= 0 && i < 48000 * 70 / FR; i++) {
    if (!(i % 45)) for (int f = 0; f < 5; f++) { agp_midi_pad(0xE1 + f, rnd(128), 60 + rnd(9)); agp_midi_pad(0xD1 + f, rnd(128), 0); agp_midi_pad(0xB1 + f, 74, rnd(128)); }
    block();
  }
  for (int f = 0; f < 5; f++) agp_midi_pad(0x81 + f, 48 + 3 * f, 0);
  bars = LK[0].bars;
  printf("     five fingers that never rest, every move of theirs: %d bars, %d %% of the memory\n", bars, (int)agp_st.lp_mem);
  OK(bars == 32, "32 bars of them fit");
  for (int i = 0; i < 11; i++) { ask(PE_LOOPS, AGLT_NEW, 255); block(); to_line(); block(); int c = 0; for (int s = 0; s < AGL_SLOTS; s++) c += sl_bars(0, s) > 0; letters = c; }
  printf("     and %d letters of them\n", letters);
  OK(letters >= 4, "four letters of that fit");
  int ok = 1; for (int s = 0; s < AGL_SLOTS; s++) if (sl_bars(0, s)) ok &= sl_bars(0, s) == 32;
  int used = 0; for (int t = 0; t < AG_TRACKS; t++) { used += LK[t].nch; for (int s = 0; s < AGL_SLOTS; s++) used += s == lk_slot[t] ? 0 : LS[t][s].nch; }
  OK(ok && used + nfree + hi_ch == LP_CHUNKS, "all whole, and no piece of memory lost");
}
static void anything(int rounds)                     /* random playing: nothing is lost, nothing hangs, what is kept opens */
{
  static uint8_t I[4 << 20];
  int bad = 0, lost = 0, hang = 0, refuse = 0, late = 0;
  for (int r = 0; r < rounds; r++) {
    begin(1); seed = 1000u + (unsigned)r; ag_prm.tempo = 60 + (float)rnd(180);
    agp_set.click = r & 1 ? AGL_CLICK_REC : AGL_CLICK_OFF;   /* (every other time REC counts in) */
    int held = 0;
    for (int i = 0; i < 900; i++) {
      switch (rnd(17)) {
      case 0: case 1: ask(PE_REC, rnd(4), 0); break;
      case 2: ask(PE_LOOPS, AGLT_LETTER, rnd(4) | rnd(2) << 8); break;
      case 3: ask(PE_LOOPS, AGLT_NEW, 255 | (rnd(3) == 0) << 8); break;
      case 4: ask(PE_STEP, rnd(3) == 0, 0); break;
      case 5: ask(PE_QUEUE, rnd(4), rnd(5)); break;
      case 6: ask(PE_LOOPS, AGLT_INSERT, rnd(8) | rnd(5) << 8); break;
      case 7: ask(PE_LOOPS, AGLT_REMOVE, rnd(8)); break;
      case 8: ask(PE_LOOPS, AGLT_SONG, rnd(2) | (rnd(4) == 0) << 8); break;
      case 9: if (rnd(4) == 0) ask(PE_LOOPS, AGLT_CLEAR, rnd(4)); else ask(PE_LOOPS, AGLT_STAY, rnd(2)); break;
      case 10: ask(PE_KEEP, rnd(4), 0); break;
      case 11: if (rnd(5) == 0) ask(PE_TRANSPORT, rnd(2), 0); break;
      case 12: if (rnd(6) == 0) agp_set.key = rnd(12); break;
      case 13: ask(PE_CLEAR_SLOT, rnd(4), rnd(4)); break;
      default: ask(PE_SELECT, rnd(4), 0); if (held) agp_midi_pad(0x80, held, 64); held = 40 + rnd(40); agp_midi_pad(0x90, held, 1 + rnd(127)); break;
      }
      for (int k = rnd(rnd(6) ? 60 : 900); k >= 0; k--) {
        block();
        int used = nfree < 0 ? LP_CHUNKS : nfree + hi_ch;
        for (int t = 0; t < AG_TRACKS; t++) {
          const ltrack *x = &LK[t]; used += x->nch;
          for (int s = 0; s < AGL_SLOTS; s++) if (s != lk_slot[t]) used += LS[t][s].nch;
          if (x->bars && x->st != AGL_REC && (x->ph < 0 || x->ph >= L_of(x) + tp_du)) bad++;
          if (x->bars && x->st == AGL_PLAY && tp_run && !lt_alone[t] && lk_in[t] < 0 && lt_tp < 0 && x->ph != tp_pos % L_of(x)) late++;
        }
        if (used != LP_CHUNKS) bad++;
        if (rec_t >= 0 && LK[rec_t].st != AGL_ARMED && LK[rec_t].st != AGL_REC && LK[rec_t].st != AGL_DUB) lost++;
      }
      if (!(i % 90)) { const int n = agp_song_size(); if (agp_song_read(0, I, n) != n) bad++; static ltrack z; (void)z; }
    }
    if (held) agp_midi_pad(0x80, held, 64);
    ask(PE_TRANSPORT, 0, 0); for (int i = 0; i < 400; i++) block();
    for (int t = 0; t < AG_TRACKS; t++) for (int j = 0; j < LP_POLY; j++) if (LN[t][j].on == 1) hang++;
    const int n = agp_song_size(); agp_song_read(0, I, n); if (!agp_song_load(I, n)) refuse++;
  }
  OK(!bad && !lost && !hang && !refuse && !late, "%d rounds of anything: memory whole and places sane (%d not), REC on its track (%d not), nothing hangs (%d), every song opens (%d not), every loop where its letter is (%d not)", rounds, bad, lost, hang, refuse, late);
}
int main(int argc, char **argv)
{
  lengths(); round_in_letter(); ways(); arrangement(); a_copy(); kept(); keys_and_rec(); counted_in(); early(); keep_that(); full(); anything(argc > 1 ? atoi(argv[1]) : 40);
  printf(fails ? "lettertest: %d FAILED\n" : "lettertest: all as it should be\n", fails);
  return fails != 0;
}
