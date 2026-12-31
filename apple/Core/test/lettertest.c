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
static void run(float bars) { if (pqr != pqw) block(); const int64_t to = clk + (int64_t)(bars * U_BAR); if (!tp_run) { for (int i = 0; i < 100; i++) block(); return; } while (clk < to && tp_run) block(); }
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
  block(); f = clk - tp_du - tp_pos; run(4.1f); m = starts(f, 4, B, 4096);
  int miss = 0, extra = 0;
  for (int i = 0; i < n; i++) { int k = A[i].at <= 1; for (int j = 0; j < m; j++) if (A[i].t == B[j].t && A[i].note == B[j].note && abs(A[i].at - B[j].at) <= 2) k = 1; if (!k) miss++; }
  for (int i = 0; i < m; i++) { int k = 0; for (int j = 0; j < n; j++) if (A[j].t == B[i].t && A[j].note == B[i].note && abs(A[j].at - B[i].at) <= 2) k = 1; if (!k) extra++; }
  OK(miss == 0 && extra <= 3, "and in time from there on (%d missing past its first beat, %d begin a little late)", miss, extra);
  /* the same letter asked twice: called off */
  ask(PE_LOOPS, AGLT_LETTER, 1); block(); ask(PE_LOOPS, AGLT_LETTER, 1); block(); run(1.5f);
  OK(lt_now == 0 && agp_lt.next == -1, "asked for again: called off");
  /* one track alone */
  to_line(); ask(PE_QUEUE, 0, 1); to_line(); run(0.5f);
  OK(lk_slot[0] == 1 && lt_now == 0 && agp_lt.now == -1 && LK[1].bars == 2 && LK[0].ph == (tp_pos + lt_off[0]) % L_of(&LK[0]), "one track alone goes to the other letter's loop, in step");
  ask(PE_LOOPS, AGLT_LETTER, 0); to_line(); block();
  OK(lk_slot[0] == 0 && !lt_mixed(), "its letter asked for: it is back");
}
/* ---- the arrangement: written as the screens write it ---- */
typedef struct { int id, beats, src[4], off[4], lvl[4], fx, how, amt, blend, blen, mv, mvn; } blk;
static blk whole_(int id, int s, int beats) { return (blk){ id, beats, { s, s, s, s }, { 0 }, { 100, 100, 100, 100 }, 0, 0, 0, 0, 1, 0, 0 }; }
static int32_t W[AGL_WORDS];
static int write_(const blk *b, int n)
{
  for (int i = 0; i < n; i++, b++) {
    int32_t *w = W + i * AGL_BLOCK_WORDS;
    w[0] = b->id; w[1] = b->src[0] | b->src[1] << 4 | b->src[2] << 8 | b->src[3] << 12 | b->beats << 16;
    w[2] = b->off[0] | b->off[1] << 8; w[3] = b->off[2] | b->off[3] << 8; w[4] = b->lvl[0] | b->lvl[1] << 8; w[5] = b->lvl[2] | b->lvl[3] << 8;
    w[6] = b->fx | b->how << 5 | b->amt << 10; w[7] = b->blend | b->blen << 4; w[8] = b->mv | b->mvn << 11;
  }
  for (int i = 0; i < AGL_WORDS; i++) agp_jam_word(i, W[i]);
  return agp_jam_take(n);
}
static void arrangement(void)
{
  two(); ask(PE_TRANSPORT, 0, 0); block();
  blk b[4] = { whole_(1, 0, 16), whole_(2, 0, 16), whole_(3, 1, 20), whole_(4, 0, 16) };
  OK(write_(b, 4) && lt_n == 4, "A A B A written");
  hn = 0; ask(PE_LOOPS, AGLT_PLAY, 0); block(); const int64_t f = clk - tp_du;
  OK(agp_lt.song == 1 && agp_lt.id == 1 && agp_lt.next_id == 2 && agp_lt.len == 16.0f && tp_run, "it plays: its first block, the second is next");
  run(17); OK(agp_lt.id == 1, "and goes round after 17 bars");
  const int n = starts(f, 17, A, 4096);
  /* the same notes at the same times as by hand */
  ask(PE_TRANSPORT, 0, 0); block(); OK(!lt_song && !lt_mixed(), "stopped: it is off"); ask(PE_LOOPS, AGLT_LETTER, 0); block();
  hn = 0; ask(PE_TRANSPORT, 1, 0); const int64_t g = clk; block();
  run(7.5f); ask(PE_LOOPS, AGLT_LETTER, 256 | 1); run(3); OK(lt_now == 1, "by hand: B"); run(1); ask(PE_LOOPS, AGLT_LETTER, 256 | 0); run(6);
  const int m = starts(g, 17, B, 4096);
  OK(n > 60 && same(A, n, B, m), "by hand it is the same, note for note (%d, %d)", n, m);
  if (!same(A, n, B, m)) { show(A, n); show(B, m); }
  /* a letter by hand takes over; and back on the bar */
  ask(PE_LOOPS, AGLT_PLAY, 0); block(); run(1.5f); ask(PE_LOOPS, AGLT_LETTER, 1); block(); OK(!lt_song && agp_lt.next == 1, "a letter by hand takes over");
  to_line(); block(); OK(lt_now == 1 && !lt_mixed(), "and comes in"); run(11); OK(lt_now == 1 && !lt_song, "and goes round");
  ask(PE_LOOPS, AGLT_BACK, 1); block(); OK(agp_lt.back && agp_lt.go <= 4.0f, "back to it: on the bar"); to_line(); block();
  OK(lt_song && agp_lt.id == 2 && lt_i == 1, "at the block that was asked for");
  ask(PE_LOOPS, AGLT_JUMP, 3); block(); OK(agp_lt.jump == 4 && agp_lt.next_id == 4, "a jump waits for the block's end"); run(4); OK(agp_lt.id == 4 && !agp_lt.jump, "and is made");
  /* changed while it plays */
  blk c[3] = { b[1], b[3], b[2] }; const int32_t at = tp_pos;
  OK(write_(c, 3) && lt_i == 1 && lt_b.id == 4 && tp_pos == at, "one taken out and another moved: what plays goes on, and is known where it stands");
  c[1].src[0] = 15; c[1].lvl[1] = 40; hn = 0; write_(c, 3); block(); run(1);
  { int z = 0; for (int i = 0; i < hn; i++) z += H[i].on && H[i].t == 0; OK(!z && lt_quiet[0] && ag_prm.ride.part[1] < 0.41f, "a player taken out of the block that plays is out at once, another is quieter"); }
  run(4); OK(agp_lt.id == 3 && !lt_quiet[0], "the next block has everybody back");
  write_(c, 1); block(); OK(lt_song && lt_b.id == 3, "its block taken out: it plays to its end"); run(5.2f); OK(agp_lt.id == 2, "and on from there");
  /* not going round: it stops */
  ask(PE_LOOPS, AGLT_ROUND, 0); run(4.5f); OK(!tp_run && !lt_song && !lt_quiet[0], "not going round: it stops at its end"); ask(PE_LOOPS, AGLT_ROUND, 1);
  /* from two beats before the end */
  write_(b, 4); ask(PE_LOOPS, AGLT_PLAY, 2 | 6 << 6); block(); OK(lt_i == 2 && agp_lt.at >= 14.0f && agp_lt.at < 14.2f, "hear how it goes over: from 6 beats before (%g)", (double)agp_lt.at);
  run(2); OK(agp_lt.id == 4, "and into the next");
  /* nonsense is refused and changes nothing */
  c[0].beats = 0; OK(!write_(c, 1) && lt_n == 4, "a block of no beats is refused"); c[0].beats = 16; c[0].fx = 14; OK(!write_(c, 1), "an effect there is not, too"); OK(!agp_jam_take(65), "and 65 blocks");
}
/* a block of parts from different letters, of a length that is nobody's, with places of their own */
static void mixed(void)
{
  two(); ask(PE_TRANSPORT, 0, 0); block();
  blk b[2] = { whole_(1, 0, 6), whole_(2, 1, 7) };
  b[0].src[3] = 1; b[0].off[3] = 4; b[0].off[0] = 2; b[1].src[0] = 0; b[1].off[0] = 8;   /* (the first loop runs on across the line: 2 + 6) */
  OK(write_(b, 2), "a block of parts from two letters, 6 beats long, and one of 7");
  hn = 0; ask(PE_LOOPS, AGLT_PLAY, 0); block(); const int64_t f = clk - tp_du; run(3.3f);
  const int n = starts(f, 3.25f, A, 4096);
  static const int kit[14] = { 48, 49, 50, 51, 48, 49, 50, 51, 36, 37, 38, 39, 36, 37 };   /* (what the pads 80, 81, ... are on a kit) */
  int at0 = 0, at3 = 0, ok = 1;
  for (int i = 0; i < n; i++) {
    const int beat = (A[i].at + 1) / 8;
    if (A[i].t == 0) { ok &= A[i].note == 36 + (beat < 6 ? 2 + beat : 8 + beat - 6) % 16; at0++; }
    if (A[i].t == 3) { ok &= A[i].note == kit[beat < 6 ? 4 + beat : beat - 6]; at3++; }
  }
  OK(ok && at0 >= 12 && at3 >= 12, "each part from the place it was given (%d and %d notes)", at0, at3);
  if (!ok) show(A, n);
  /* taken over by hand: nothing jumps */
  ask(PE_LOOPS, AGLT_PLAY, 0); block(); run(1); block();
  int32_t ph[4]; for (int t = 0; t < 4; t++) ph[t] = LK[t].ph;
  hn = 0; ask(PE_LOOPS, AGLT_HANDS, 0); block();
  int on_ = 1; for (int t = 0; t < 4; t++) if (LK[t].bars) on_ &= LK[t].ph == (ph[t] + tp_du) % L_of(&LK[t]);
  OK(on_ && !lt_song, "in the hands: every loop goes on where it was"); run(9);
  /* one player to another letter, on the beat; out; and in again in step */
  ask(PE_LOOPS, AGLT_UNIT, 1); ask(PE_LOOPS, AGLT_PART, 1 | 0 << 4); run(0.5f); OK(lk_slot[1] == 0 && LK[1].bars == 2, "a part on the beat");
  ask(PE_LOOPS, AGLT_PART, 1 | 15 << 4); run(0.5f); OK(lt_quiet[1] && lk_slot[1] == 0, "and out"); run(3);
  { int z = hn; run(2); int q = 0; for (int i = z; i < hn; i++) q += H[i].on && H[i].t == 1; OK(!q, "it is silent"); }
  ask(PE_LOOPS, AGLT_PART, 1 | 0 << 4); run(0.4f); OK(!lt_quiet[1], "and in again");
  ask(PE_LOOPS, AGLT_UNIT, 0); ask(PE_LOOPS, AGLT_PART, 0 | 1 << 4); block(); block(); OK(lk_slot[0] == 1, "at once, when that is asked for");
  ask(PE_LOOPS, AGLT_UNIT, 16); block(); while (lt_beats % 16 < 3) block(); ask(PE_LOOPS, AGLT_PART, 0 | 0 << 4); block();
  OK(agp_lt.go > 8 && agp_lt.go <= 13, "on every fourth bar: %g beats to go", (double)agp_lt.go); run(3.5f); OK(lk_slot[0] == 0, "it came");
  ask(PE_LOOPS, AGLT_LEVEL, 2 | 50 << 2); block(); OK(ag_prm.ride.part[2] == 0.5f, "a level by hand");
  ask(PE_TRANSPORT, 0, 0); block(); block(); OK(ag_prm.ride.part[2] == 1.0f && !lt_quiet[1], "the clock stopped: everybody is back");
  /* from silence: one part alone */
  ask(PE_LOOPS, AGLT_PART, 2 | 0 << 4 | 256); ask(PE_TRANSPORT, 1, 0); block(); OK(tp_run && !lt_quiet[2] && lt_quiet[0] && lt_quiet[1] && lt_quiet[3] && lk_slot[2] == 0, "one part alone, from silence"); ask(PE_LOOPS, AGLT_UNIT, 4);
}
static int pad_down(int who, int pad) { (void)who; static float l[64], r[64]; ag_block_begin(FR); ag_block_voices(0, AG_SPLIT, 0); ag_block_voices(AG_SPLIT, AG_VOICES, 1); ag_block_end(l, r); return ag_st.punch_down >> pad & 1; }
static void effects(void)
{
  two(); ask(PE_TRANSPORT, 0, 0); block();
  blk b[4] = { whole_(1, 0, 16), whole_(2, 1, 16), whole_(3, 0, 16), whole_(4, 1, 8) };
  b[0].fx = AGL_FX_DARK; b[0].amt = 80; b[0].how = AGL_RISES; b[0].blend = AGL_BLEND_ROLL; b[0].blen = 4;
  b[1].fx = 11; b[1].amt = 60; b[1].blend = AGL_BLEND_SWEEP; b[1].blen = 8;
  b[2].blend = AGL_BLEND_HAND; b[2].blen = 8;
  b[3].blend = AGL_BLEND_BREATH; b[3].blen = 1; b[3].mv = 0; b[3].mvn = 4;
  W[AGL_BLOCKS * AGL_BLOCK_WORDS] = 64 | 6 << 13 | 63 << 18; W[AGL_BLOCKS * AGL_BLOCK_WORDS + 1] = 128 | 16 << 13 | 1 << 18;
  W[AGL_BLOCKS * AGL_BLOCK_WORDS + 2] = 192 | 6 << 13; W[AGL_BLOCKS * AGL_BLOCK_WORDS + 3] = 256 | 16 << 13;
  OK(write_(b, 4), "blocks with effects, blends and moves");
  ask(PE_LOOPS, AGLT_PLAY, 0); block(); run(1); const float s1 = ag_prm.ride.sweep; run(1); const float s2 = ag_prm.ride.sweep;
  OK(s1 < -0.15f && s2 < s1 - 0.15f && !pad_down(1, 3), "muffled more and more (%g, %g)", (double)s1, (double)s2);
  run(1.5f); OK(pad_down(1, 3), "the roll is held at its end"); ag_punch(3, 1, 0.5f); ag_punch(3, 0, 0); block(); OK(pad_down(1, 3), "a finger on the same pad and off again: it still is");
  run(1); OK(!pad_down(1, 3) && pad_down(1, 10) && ag_prm.ride.sweep == 0, "and let go on the line; the next block's gate is held");
  run(2.7f); OK(ag_prm.ride.sweep > 0.5f, "the sweep up (%g)", (double)ag_prm.ride.sweep);
  run(1); OK(!pad_down(1, 10) && ag_prm.ride.sweep == 0 && agp_lt.id == 3, "is over on the line");
  /* the players change over one after another: at 8, 10, 12 and 14 beats */
  { int64_t f = clk - tp_pos - tp_du; int at[4] = { -1, -1, -1, -1 };
    while (agp_lt.id == 3) { block(); for (int t = 0; t < 4; t++) if (at[t] < 0 && lk_slot[t] == 1) at[t] = (int)((clk - tp_du - f + U_BEAT / 2) / U_BEAT); }
    OK(at[3] == 8 && at[2] == 10 && at[1] == 12 && at[0] == 14, "the players change over in turn (%d %d %d %d)", at[3], at[2], at[1], at[0]);
    block(); int in = 1; for (int t = 0; t < 4; t++) if (LK[t].bars) in &= LK[t].ph == (tp_pos + lt_off[t]) % L_of(&LK[t]); OK(in, "and stand where the next block has them"); }
  run(0.3f); OK(pad_down(1, 6), "a kept move: a pad goes down"); run(0.25f); OK(ag_prm.ride.bend < -0.9f, "the bend moves"); run(0.25f); OK(!pad_down(1, 6), "and the pad is up again"); run(0.25f); OK(ag_prm.ride.bend == 0, "and the bend back");
  while (tp_pos < 7 * U_BEAT + U_BEAT / 4) block(); OK(ag_prm.ride.cut, "a breath before the first comes round");
  run(1); OK(!ag_prm.ride.cut && agp_lt.id == 1, "and it does");
  run(3.5f); ask(PE_LOOPS, AGLT_HANDS, 0); block(); OK(!pad_down(1, 3) && ag_prm.ride.sweep == 0, "in the hands: all of it lets go");
  /* a finger's bend is its own */
  ag_prm.ride.hand_on = 1; ag_prm.ride.hand = -1; run(1); ag_prm.ride.hand_on = 0; ag_prm.ride.hand = 0;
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
static int opened(int letters, const uint8_t *song, int n, float bars, on *o)   /* a song, opened and played from its beginning */
{
  begin(letters); agp_song_load(song, n); block(); ask(PE_TRANSPORT, 1, 0);
  while (!tp_run) block();
  hn = 0; const int64_t f = clk; run(bars); return starts(f, bars - 0.1f, o, 4096);
}
static void kept(void)
{
  static uint8_t I[4 << 20], J[4 << 20];
  two(); int n = agp_song_size(); agp_song_read(0, I, n);
  OK(I[4] == 2, "a song is written as it always was: the arrangement is the screens' to keep");
  begin(1); OK(agp_song_load(I, n) == 1 && lt_now == 1 && !lt_mixed() && sl_bars(0, 0) == 4 && LK[3].bars == 5, "it opens, at its letter");
  OK(agp_song_size() == n && agp_song_read(0, J, n) == n && !memcmp(I, J, (size_t)n), "and is the same again");
  { int all = 1; for (int o = 0; o < n && all; o += 7) { uint8_t x[7]; const int g = agp_song_read((uint32_t)o, x, 7); all = g == (n - o < 7 ? n - o : 7) && !memcmp(x, I + o, (size_t)g); } OK(all, "read in pieces too"); }
  int bad = 0;
  for (int i = 0; i < 400; i++) { memcpy(J, I, (size_t)n); const int at = i < 100 ? rnd(KS_HEAD) : rnd(n); J[at] ^= (uint8_t)(1 + rnd(255)); if (agp_song_load(J, n)) { const int z = agp_song_size(); if (z < KS_HEAD || z > agp_song_cap()) bad++; } }
  for (int i = 0; i < 200; i++) if (agp_song_load(I, rnd(n))) bad++;
  OK(!bad && nfree + hi_ch <= LP_CHUNKS, "a damaged one is refused, or is whole");
  /* one from before the letters, its tracks at different loops */
  begin(0); take(0, 2, 48); ask(PE_QUEUE, 0, 1); to_line(); block(); take(0, 4, 50); to_line(); take(1, 2, 60); n = agp_song_size(); agp_song_read(0, I, n);
  begin(1); OK(agp_song_load(I, n) == 1 && sl_bars(0, 0) == 2 && sl_bars(0, 1) == 4, "a song from before the letters opens");
  ask(PE_TRANSPORT, 1, 0); block(); run(9); OK(tp_run, "and plays");
  int m = opened(0, I, n, 8, A), k = opened(1, I, n, 8, B); OK(m > 20 && same(A, m, B, k), "the same notes at the same times as without letters (%d in 8 bars)", m);
  begin(0); take(0, 2, 48); to_line(); take(1, 4, 60); to_line(); take(2, 8, 72); to_line(); take(3, 1, 40); n = agp_song_size(); agp_song_read(0, I, n);
  m = opened(0, I, n, 16, A); k = opened(1, I, n, 16, B); OK(m > 40 && same(A, m, B, k), "four players of 2, 4, 8 and 2 bars too (%d in 16 bars)", m);
  begin(0); take(0, 3, 48); to_line(); take(1, 5, 60); to_line(); take(2, 9, 72); n = agp_song_size(); agp_song_read(0, I, n);
  m = opened(0, I, n, 24, A); k = opened(1, I, n, 24, B);
  OK(LK[1].bars % 3 == 0 && LK[2].bars % LK[1].bars == 0 && m > 40 && same(A, m, B, k), "and of 3, %d and %d (then a loop always fitted into the longest)", LK[1].bars, LK[2].bars);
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
/* a loop that was away while the key moved comes back where it would be had it stayed: undone and done again, cleared and
   undone, with another loop laid meanwhile, and what was played before is kept in its own octave */
static int in_a(void) { int e = -1; for (int i = 0; i < LK[0].nev && e < 0; i++) if (LE_IS_ON(LEV_K(lev_at(&LK[0], i)))) e = i; return e < 0 ? -1 : lp_pitch(0, 0, LEV_K(lev_at(&LK[0], e)), (int)(lev_at(&LK[0], e)->w1 & 127u)); }
static void key(int k) { agp_set.key = (uint8_t)k; block(); }
static void step(int again) { ask(PE_STEP, again, 0); block(); }
static void away_and_back(void)
{
  begin(1); take(0, 1, 40); step(0); key(7); key(2); step(1);
  OK(in_a() == 42, "undone in C, done again in D by way of G: the note is a tone up (%d)", in_a());
  key(7); OK(in_a() == 35, "and the key is counted from the one it was made in, as before (%d)", in_a());
  begin(1); take(0, 1, 40); ask(PE_CLEAR, 0, 0); key(7); key(2); step(0);
  OK(in_a() == 42, "cleared, and undone: the same (%d)", in_a());
  begin(1); take(0, 1, 40); ask(PE_CLEAR, 0, 0); key(7); take(0, 1, 60);
  const int nw = in_a(); key(2); const int nw2 = in_a(); step(0); step(0);
  OK(in_a() == 42 && nw == 60 && nw2 == 55, "with another laid in G meanwhile, both are right (%d, %d, %d)", nw, nw2, in_a());
  step(1); step(1); OK(in_a() == 55, "and the other one too when it comes again (%d)", in_a());
  /* the same block brings the key and the step */
  begin(1); take(0, 1, 40); step(0); key(7); agp_set.key = 2; step(1);
  OK(in_a() == 42, "the key and the step in one moment: the same (%d)", in_a());
  /* what was played while nothing was there */
  begin(1); take(0, 1, 40); step(0); key(7); key(2); tap(1, 64, 0.5f, 0.5f); step(1);
  { int n = -1; for (uint32_t i = kr_t[1]; i != kr_w[1]; i++) if (LE_IS_ON(KR(1, i)->k)) n = tr_note((int)(KR(1, i)->w1 & 127u), lp_tr - KR(1, i)->tr);
    OK(n == 64, "what was played meanwhile can still be kept as it was played (%d)", n); }
  /* anything, over and over: it is always where it would be had it stayed */
  int bad = 0, seen = 0;
  for (int r = 0; r < 200; r++) {
    begin(r & 1); seed = (unsigned)r + 1; key(rnd(12)); const int home = agp_set.key;
    take(0, 1, 40); if (in_a() != 40) bad++;
    for (int i = 0; i < 40; i++) {
      switch (rnd(4)) { case 0: step(0); break; case 1: step(1); break; case 2: ask(PE_CLEAR, 0, 0); block(); break; default: key(rnd(12)); }
      if (LK[0].bars) { seen++; if (in_a() != 40 + tr_near(agp_set.key - home)) bad++; }
    }
  }
  OK(!bad && seen > 1000, "200 rounds of keys, undo, redo and clear: the loop was in its place every time it was there (%d times, %d wrong)", seen, bad);
}
static void counted_in(void)                         /* what is asked for while REC counts in leaves the take alone */
{
  for (int how = 0; how < 2; how++) {
    two(); ask(PE_TRANSPORT, 0, 0); block();
    { blk b[2] = { whole_(1, 0, 16), whole_(2, 1, 16) }; write_(b, 2); } ask(PE_LOOPS, AGLT_LETTER, 2); block();
    agp_set.click = AGL_CLICK_REC; ask(PE_REC, 0, 0); block();
    const int counts = rec_t == 0 && tp_cin > 0 && LK[0].st == AGL_ARMED;
    ask(PE_LOOPS, how ? AGLT_PLAY : AGLT_BACK, 1); block();
    ask(PE_LOOPS, how ? AGLT_LETTER : AGLT_PART, how ? 0 : 1 | 1 << 4); block();
    const int stays = lt_now == 2 && rec_t == 0 && LK[0].st == AGL_ARMED;
    for (int i = 0; tp_cin > 0 && i < 9000; i++) block();
    block(); const int lays = LK[0].st == AGL_REC;
    for (int b = 0; b < 4; b++) tap(0, 60 + b, 0.5f, 0.5f);
    if (rec_t >= 0) ask(PE_REC, 0, 0);
    for (int i = 0; rec_t >= 0 && i < 9000; i++) block();
    OK(counts && stays && lays && rec_t < 0 && sl_bars(0, 2) >= 1, "the arrangement turned on while REC counts in (%d): the take is laid all the same (%d %d %d, %d bars)", how, counts, stays, lays, sl_bars(0, 2));
    ask(PE_LOOPS, AGLT_BACK, 1); to_line(); block(); OK(lt_song && lt_i == 1, "and the arrangement comes after it");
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
      case 6: { blk b[6]; const int n = rnd(7); for (int j = 0; j < n; j++) {
          b[j] = whole_(1 + rnd(9), 0, 1 + rnd(rnd(4) ? 20 : 128)); for (int t = 0; t < 4; t++) { b[j].src[t] = rnd(5) ? rnd(4) : 15; b[j].off[t] = rnd(3) ? 0 : rnd(128); b[j].lvl[t] = rnd(131); }
          b[j].fx = rnd(2) ? 0 : rnd(2) ? 17 + rnd(4) : 1 + rnd(12); b[j].how = rnd(3); b[j].amt = rnd(101); b[j].blend = rnd(AGL_BLENDS); b[j].blen = 1 + rnd(31); }
          if (!write_(b, n)) bad++; } break;
      case 7: ask(PE_LOOPS, AGLT_PART, rnd(4) | (rnd(4) ? rnd(4) : 15) << 4 | (rnd(4) == 0) << 8); break;
      case 8: ask(PE_LOOPS, rnd(2) ? AGLT_PLAY : rnd(2) ? AGLT_JUMP : AGLT_BACK, rnd(6) | (rnd(3) ? 0 : rnd(20) << 6)); break;
      case 9: if (rnd(4) == 0) ask(PE_LOOPS, AGLT_CLEAR, rnd(4)); else if (rnd(2)) ask(PE_LOOPS, AGLT_UNIT, rnd(3) ? 1 << rnd(5) : 0); else ask(PE_LOOPS, rnd(2) ? AGLT_ROUND : AGLT_HANDS, rnd(2)); break;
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
          if (x->bars && x->st == AGL_PLAY && tp_run && tp_cin <= 0 && lk_in[t] < 0 && lt_tp < 0 && lt_len() && x->ph != LT_MOD(tp_pos + lt_off[t], L_of(x))) late++;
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
  setvbuf(stdout, 0, _IOLBF, 0);
  lengths(); round_in_letter(); ways(); arrangement(); mixed(); effects(); a_copy(); kept(); keys_and_rec(); away_and_back(); counted_in(); early(); keep_that(); full(); anything(argc > 1 ? atoi(argv[1]) : 40);
  printf(fails ? "lettertest: %d FAILED\n" : "lettertest: all as it should be\n", fails);
  return fails != 0;
}
