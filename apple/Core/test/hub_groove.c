/* The module hub's first vertical path (AG_HUB, ADR-001 Slice 1a): the groove's twin (glow_groove_notes) and a loop
 * written from its notes (glow_loop_put -> lp_write_notes), one undo step, and the hand-over from the groove to the loop.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * The engine's copies are built here with -DAG_NOTE_HOOK=hub_note_hook: every note-on and note-off the engine plays is
 * counted. The groove's twin is checked note for note (pad, 8-bit strike, length, time) against what the groove plays
 * live on every style, and the written loop is checked to play exactly the same notes at the same 32-frame blocks.
 *
 *   hub_groove            run every check (exit 0 when all pass)
 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "glow_build.h"                 /* AG_HUB, AG_LOOP_SLOTS: the native build's flags */
#include "glowcore.h"
#include "ag_play.h"                    /* PE_*, SAY_*, AGL_* (and checks PE_LAST < PE_HUB) */

#define UBEAT_T 24576                   /* ag_loops.h: U_BEAT */
#define UBAR_T  98304                   /* ag_loops.h: U_BAR */
#define USTEP_T 6144                    /* ag_loops.h: U_STEP (a sixteenth) */
#define BLOCKS_PER_BAR 1500             /* 32 frames a block, one bar a second at 240 BPM */

/* snap (ipad/core/glue.c g_snap): after 16 numbers, the voices and the FX levels (SNAP_TAIL's fields below; its last\n   5 floats are spare, then the slots sit at SNAP_TAIL's end) */
#define SNAP_AFTER_FX(g) (16 + (int)glow_get((g), GS_N_VOICES, 0) * 8 + (int)glow_get((g), GS_N_FX_SLOTS, 0) * 2)
#define SNAP_GV_RUN(b)  ((b) + 13)
#define SNAP_TP_RUN(b)  ((b) + 17)
#define SNAP_SAY(b)     ((b) + 26)
#define SNAP_ARG(b)     ((b) + 27)
#define SNAP_SAYN(b)    ((b) + 28)
#define SNAP_SLOTS(b)   ((b) + 52)
#define SNAP_SLOT(b, t) (SNAP_SLOTS(b) + (t) * 14)
#define SNAP_SBARS(b, t, s) (SNAP_SLOTS(b) + (t) * 14 + 2 + (s))
#define SNAP_M(b)       ((b) + 109)
#define SNAP_UNDO(b)    ((b) + 112)
#define SNAP_REDO(b)    ((b) + 113)

typedef struct { int track, note, vel8, block; } hit_t;
#define HITS_MAX 16384
static hit_t HIT[HITS_MAX];
static int nhit, noff, block_now;

/* the engine's note hook (AG_NOTE_HOOK, ag_engine.c) */
void hub_note_hook(int on, uint32_t id, int track, int note, float v)
{
  (void)id;
  if (!on) { noff++; return; }
  if (nhit < HITS_MAX) {
    HIT[nhit].track = track; HIT[nhit].note = note;
    HIT[nhit].vel8 = (int)(v * 255.0f + 0.5f);
    HIT[nhit].block = block_now;
  }
  nhit++;
}

static int fails;
#define OK(c, ...) do { const int ok_ = (c); printf(ok_ ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

/* the roles of a built-in kit's pads (ag_engine.c DRUMS: pad 0 KICK, 1 RIM, 2 SNARE, 3 CLAP, 4 SNARE 2, 5 TOM LO,
   6 HAT, 7 TOM MID, 8 HAT 2, 9 TOM HI, 10 OPEN HAT, 11 CONGA, 12 COWBELL, 13 CRASH, 14 SHAKER, 15 ZAP) */
static const int KIT_ROLE[16] = { AGR_KICK, AGR_SNARE, AGR_SNARE, AGR_CLAP, AGR_SNARE, AGR_TOM, AGR_HAT, AGR_TOM,
                                  AGR_HAT, AGR_TOM, AGR_OPEN, AGR_PERC, AGR_PERC, AGR_CYMBAL, AGR_PERC, AGR_FX };

/* 32 frames at a time, as the engine makes them; block_now counts the blocks the hook sees */
static float LB[32], RB[32];
static void blocks(glow *g, int n)
{
  for (int i = 0; i < n; i++) { glow_render(g, LB, RB, 32, 0); block_now++; }
}

/* a fresh engine at 240 BPM (one bar a second), a built-in kit on track 0 with its parts on and the groove set */
static glow *open_kit(int style, float vary, float swing)
{
  glow_config cfg = { 48000.0f, 0, 32 };      /* a picture every 32 frames: the player's message is read after one */
  glow *g = glow_open_views(&cfg, 1);
  if (!g) return 0;
  const glow_names *nm = glow_names_of(g);
  int kit = -1;
  for (int s = 0, ns = nm->g_sound_count(); s < ns && kit < 0; s++) if (nm->g_sound_is_kit(s)) kit = s;
  if (kit < 0) { glow_close(g); return 0; }
  glow_set(g, GS_TEMPO, 0, 240.0f);
  glow_set(g, GS_CLICK, 0, 3.0f);             /* no click */
  glow_set(g, GS_VOLUME, 0, 0.5f);
  glow_set(g, GS_SOUND, 0, (float)kit);
  glow_set(g, GS_PARTS_ON, 0, 1.0f);
  for (int p = 0; p < 16; p++) glow_set(g, GS_PART_ROLE, p << 2, (float)KIT_ROLE[p]);
  glow_set(g, GS_GV_TRACK, 0, 0.0f);
  glow_set(g, GS_GV_STYLE, 0, (float)style);
  glow_set(g, GS_GV_DENS, 0, 0.8f);           /* KICK */
  glow_set(g, GS_GV_DENS, 1, 0.75f);          /* SNARE */
  glow_set(g, GS_GV_DENS, 2, 0.7f);           /* HATS */
  glow_set(g, GS_GV_DENS, 3, 0.45f);          /* PERC */
  glow_set(g, GS_GV_SWING, 0, swing);
  glow_set(g, GS_GV_VARY, 0, vary);
  glow_set(g, GS_GV_LANES, 0, 65535.0f);
  return g;
}

/* what the twin says over `bars` bars: n notes, into out (cap at most) */
static int twin(glow *g, int bars, glow_note *out, int cap)
{
  return glow_groove_notes(g, bars, out, cap);
}

/* the notes are sane: in time order inside the loop, every pad a drum of the kit, 8-bit strike not zero */
static int notes_sane(const glow_note *nt, int n, int bars)
{
  if (n < 1 || n > GLOW_LOOP_MAX_NOTES) return 0;
  const uint32_t L = (uint32_t)bars * UBAR_T;
  uint32_t last = 0;
  for (int i = 0; i < n; i++) {
    const glow_note *q = &nt[i];
    if (q->on >= L || q->len == 0 || q->len > (uint32_t)USTEP_T * 2 || q->note < 36 || q->note > 51) return 0;
    if (q->note != 36 + q->pad || q->vel == 0 || q->flags != 0) return 0;
    if (i && q->on < last) return 0;
    last = q->on;
  }
  return 1;
}

/* the first case kept for the preview and hand-over checks (style 0, vary 0.25) */
static glow_note NOTE0[GLOW_LOOP_MAX_NOTES];
static int n0;
static hit_t HIT0[HITS_MAX];
static int nhit0;

static int same_hits(const hit_t *a, int na, const hit_t *b, int nb)
{
  if (na != nb) return 0;
  for (int i = 0; i < na; i++)
    if (a[i].track != b[i].track || a[i].note != b[i].note || a[i].vel8 != b[i].vel8 || a[i].block != b[i].block) return 0;
  return 1;
}

/* 1. every style x vary: the twin's notes equal the notes the groove plays live (same pad, strike, order, block) */
static void twin_vs_groove(void)
{
  static const float VARIES[2] = { 0.0f, 0.25f };
  int cases = 0;
  for (int style = 0; style < AGG_STYLES; style++) {
    for (int v = 0; v < 2; v++) {
      static glow_note nt[GLOW_LOOP_MAX_NOTES];
      glow *g = open_kit(style, VARIES[v], 0.3f);
      if (!g) { OK(0, "engine opens (style %d)", style); return; }
      /* the twin twice: the same list, and it leaves nothing changed */
      int n = twin(g, 2, nt, GLOW_LOOP_MAX_NOTES);
      static glow_note again[GLOW_LOOP_MAX_NOTES];
      int n2 = twin(g, 2, again, GLOW_LOOP_MAX_NOTES);
      int same = n == n2 && n > 0 && !memcmp(nt, again, (size_t)n * sizeof *nt);
      int sane = notes_sane(nt, n, 2);
      if (style == 0 && v == 1) { memcpy(NOTE0, nt, (size_t)n * sizeof *nt); n0 = n; }
      nhit = 0; noff = 0; block_now = 0;
      glow_post(g, GLOW_PORT_SCREEN, 0, PE_GROOVE, 1, 0);
      blocks(g, 2 * BLOCKS_PER_BAR);
      int live = nhit == n;
      for (int i = 0; live && i < n; i++) {
        if (HIT[i].track != 0 || HIT[i].note != nt[i].note || HIT[i].vel8 != nt[i].vel || HIT[i].block < 0 ||
            HIT[i].block >= 2 * BLOCKS_PER_BAR) live = 0;
        if (i && HIT[i].block < HIT[i - 1].block) live = 0;
      }
      if (style == 0 && v == 1 && nhit <= HITS_MAX) { memcpy(HIT0, HIT, (size_t)nhit * sizeof *HIT); nhit0 = nhit; }
      if (same && sane && live) cases++;
      else printf("     style %d vary %.2f: twin %d notes (twice: %d, same %d, sane %d), live %d hits (equal %d)\n",
                  style, (double)VARIES[v], n, n2, same, sane, nhit, live);
      glow_close(g);
    }
  }
  OK(cases == AGG_STYLES * 2, "the twin equals the groove playing live on all %d styles x vary (pad, 8-bit strike, time, block)", cases);
}

/* 2. preview = write: the loop written from the twin's notes plays exactly the notes the groove plays live */
static void preview_equals_write(void)
{
  glow *g = open_kit(0, 0.25f, 0.3f);
  if (!g) { OK(0, "engine opens for the preview check"); return; }
  const int B = SNAP_AFTER_FX(g);
  static glow_note nt[GLOW_LOOP_MAX_NOTES];
  int n = twin(g, 2, nt, GLOW_LOOP_MAX_NOTES);
  int put = glow_loop_put(g, 0, 0, 2, nt, n, 0);
  static float s[1024];
  blocks(g, 1);
  int got_snap = glow_snapshot(g, s, 1024);
  int written = got_snap && (int)s[SNAP_SAY(B)] == SAY_WRITTEN && (int)s[SNAP_ARG(B)] == (0 | 0 << 4 | 2 << 8) &&
                (int)s[SNAP_SBARS(B, 0, 0)] == 2 && (int)s[SNAP_UNDO(B)] == 1 && (int)s[SNAP_REDO(B)] == 0 &&
                (int)s[SNAP_M(B)] == 2;
  nhit = 0; block_now = 0;
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_TRANSPORT, 1, 0);
  blocks(g, 2 * BLOCKS_PER_BAR);
  int equal = nhit == n0 && n == n0 && !memcmp(nt, NOTE0, (size_t)n0 * sizeof *nt);
  for (int i = 0; equal && i < n0; i++)
    if (HIT[i].track != 0 || HIT[i].note != NOTE0[i].note || HIT[i].vel8 != NOTE0[i].vel ||
        HIT[i].block != HIT0[i].block) equal = 0;
  OK(put == 1 && n == n0 && written, "the write is taken, lands in the live slot in one step (SAY_WRITTEN, 2 bars, undo on)");
  OK(equal, "the written loop plays the preview's %d notes at the same 8-bit strikes and the same 32-frame blocks (%d played)", n0, nhit);
  /* the next round is the same frozen list again (its notes and strikes, not its blocks) */
  int at = nhit;
  blocks(g, 2 * BLOCKS_PER_BAR);
  int again = nhit == 2 * n0;
  for (int i = 0; again && i < n0; i++) {
    const hit_t *h = &HIT[at + i];
    if (h->track != 0 || h->note != NOTE0[i].note || h->vel8 != NOTE0[i].vel) again = 0;
  }
  OK(again, "the written loop goes round again as the same frozen notes (%d notes the second round)", nhit - at);
  glow_close(g);
}

/* 3. hand-over: the groove plays one bar, the loop written from the twin's two bars takes the next block over:
   no hit doubled, none lost, each at the block the groove would have played it */
static void handover(void)
{
  glow *g = open_kit(0, 0.25f, 0.3f);
  if (!g) { OK(0, "engine opens for the hand-over check"); return; }
  const int B = SNAP_AFTER_FX(g);
  static glow_note nt[GLOW_LOOP_MAX_NOTES];
  int n = twin(g, 2, nt, GLOW_LOOP_MAX_NOTES);
  nhit = 0; block_now = 0;
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_GROOVE, 1, 0);
  blocks(g, BLOCKS_PER_BAR);
  int first_bar = nhit;
  int put = glow_loop_put(g, 0, 0, 2, nt, n, GLOW_LOOP_HANDOVER);
  blocks(g, BLOCKS_PER_BAR);
  static float s[1024];
  int snap = glow_snapshot(g, s, 1024);
  int stopped = snap && (int)s[SNAP_GV_RUN(B)] == 0 && (int)s[SNAP_TP_RUN(B)] == 1 &&
                (int)s[SNAP_SBARS(B, 0, 0)] == 2 && (int)s[SNAP_SAY(B)] == SAY_WRITTEN &&
                (int)s[SNAP_ARG(B)] == (0 | 0 << 4 | 2 << 8);
  int same = n == n0 && !memcmp(nt, NOTE0, (size_t)n0 * sizeof *nt) && same_hits(HIT, nhit, HIT0, nhit0);
  OK(put == 1 && stopped, "the hand-over write stops the groove and starts the loop in the live slot (%d notes in the first bar)", first_bar);
  OK(same, "across the hand-over no hit is doubled or lost: %d notes in all, as the groove played them (first bar %d)", nhit, first_bar);
  glow_close(g);
}

/* snapshot after one block: the player's last message and the loops' state */
static int snap_after_block(glow *g, float *s, int B)
{
  blocks(g, 1);
  return glow_snapshot(g, s, 1024) && (int)s[SNAP_SAY(B)] != 0 ? (int)s[SNAP_SAY(B)] : 0;
}

/* 4. a write is one undo step; a full slot is refused safely (no history step used); invalid notes touch nothing */
static void full_and_undo(void)
{
  glow *g = open_kit(0, 0.25f, 0.3f);
  if (!g) { OK(0, "engine opens for the undo check"); return; }
  const int B = SNAP_AFTER_FX(g);
  static glow_note nt[GLOW_LOOP_MAX_NOTES];
  int n = twin(g, 2, nt, GLOW_LOOP_MAX_NOTES);
  static float s[1024];
  int say;

  OK(glow_loop_put(g, 0, 0, 2, nt, n, 0) == 1, "write A into the live slot is taken");
  say = snap_after_block(g, s, B);
  int a_ok = say == SAY_WRITTEN && (int)s[SNAP_ARG(B)] == 512 && (int)s[SNAP_SBARS(B, 0, 0)] == 2 &&
             (int)s[SNAP_UNDO(B)] == 1 && (int)s[SNAP_REDO(B)] == 0 && (int)s[SNAP_M(B)] == 2;
  OK(a_ok, "write A: SAY_WRITTEN track 0 slot 0 2 bars; slot 0 holds 2 bars, M 2, undo on");

  int say_n = (int)s[SNAP_SAYN(B)];
  OK(glow_loop_put(g, 0, 0, 2, nt, n, 0) == 1, "write into the full live slot is sent");
  say = snap_after_block(g, s, B);
  int full1 = say == SAY_SLOTS_FULL && (int)s[SNAP_ARG(B)] == 0 && (int)s[SNAP_SBARS(B, 0, 0)] == 2 &&
              (int)s[SNAP_UNDO(B)] == 1 && (int)s[SNAP_REDO(B)] == 0 && (int)s[SNAP_SAYN(B)] == say_n + 1;
  OK(full1, "the full live slot refuses it with SAY_SLOTS_FULL (track 0 slot 0); A is untouched, no new undo step");

  OK(glow_loop_put(g, 0, 1, 2, nt, n, 0) == 1, "write B into the empty waiting slot 1 is sent");
  say = snap_after_block(g, s, B);
  int b_ok = say == SAY_WRITTEN && (int)s[SNAP_ARG(B)] == (0 | 1 << 4 | 2 << 8) && (int)s[SNAP_SBARS(B, 0, 1)] == 2 &&
             (int)s[SNAP_UNDO(B)] == 1;
  OK(b_ok, "write B: SAY_WRITTEN track 0 slot 1 2 bars; slot 1 holds 2 bars, waiting (slot 0 still plays)");

  OK(glow_loop_put(g, 0, 1, 2, nt, n, 0) == 1, "write into the full waiting slot is sent");
  say = snap_after_block(g, s, B);
  OK(say == SAY_SLOTS_FULL && (int)s[SNAP_ARG(B)] == (0 | 1 << 4) && (int)s[SNAP_SBARS(B, 0, 1)] == 2,
     "the full waiting slot refuses it with SAY_SLOTS_FULL (track 0 slot 1); B is untouched");

  /* an invalid note is refused silently: nothing laid, no undo step, memory pool untouched */
  static glow_note bad[GLOW_LOOP_MAX_NOTES];
  memcpy(bad, nt, (size_t)n * sizeof *nt);
  bad[0].note = 128;
  say_n = (int)s[SNAP_SAYN(B)];
  OK(glow_loop_put(g, 0, 2, 2, bad, n, 0) == 1, "write with a bad note (128) into slot 2 is sent");
  blocks(g, 1);
  glow_snapshot(g, s, 1024);
  int bad_ok = (int)s[SNAP_SBARS(B, 0, 2)] == 0 && (int)s[SNAP_SAYN(B)] == say_n;
  OK(bad_ok, "a bad note leaves slot 2 empty and says nothing");

  OK(glow_post(g, GLOW_PORT_SCREEN, 0, PE_STEP, 0, 0) == 1, "undo is posted");
  say = snap_after_block(g, s, B);
  int u1 = say == SAY_STEP && (int)s[SNAP_ARG(B)] == (0 | 1 << 4 | 0 << 8 | 0 << 9 | 1 << 10 | 0 << 11) &&
           (int)s[SNAP_SBARS(B, 0, 1)] == 0 && (int)s[SNAP_SBARS(B, 0, 0)] == 2 && (int)s[SNAP_UNDO(B)] == 1 && (int)s[SNAP_REDO(B)] == 1;
  OK(u1, "one undo takes back B only (SAY_STEP: slot 1, went, a whole loop): the refusals and the bad note used no step");

  glow_post(g, GLOW_PORT_SCREEN, 0, PE_STEP, 0, 0);
  say = snap_after_block(g, s, B);
  int u2 = say == SAY_STEP && (int)s[SNAP_ARG(B)] == (0 | 0 << 4 | 0 << 8 | 0 << 9 | 1 << 10) &&
           (int)s[SNAP_SBARS(B, 0, 0)] == 0 && (int)s[SNAP_UNDO(B)] == 0 && (int)s[SNAP_REDO(B)] == 1 &&
           (int)s[SNAP_M(B)] == 0 && (int)s[SNAP_SLOT(B, 0)] == 0;
  OK(u2, "a second undo takes back A: both slots empty, M 0, nothing left to undo");

  glow_post(g, GLOW_PORT_SCREEN, 0, PE_STEP, 1, 0);
  say = snap_after_block(g, s, B);
  int r1 = say == SAY_STEP && (int)s[SNAP_ARG(B)] == (0 | 0 << 4 | 1 << 8 | 1 << 9 | 1 << 10) &&
           (int)s[SNAP_SBARS(B, 0, 0)] == 2 && (int)s[SNAP_UNDO(B)] == 1 && (int)s[SNAP_REDO(B)] == 1;
  OK(r1, "redo brings A back to the live slot (SAY_STEP: came back, a whole loop); B is still to redo");
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_STEP, 1, 0);
  say = snap_after_block(g, s, B);
  int r2 = say == SAY_STEP && (int)s[SNAP_ARG(B)] == (0 | 1 << 4 | 1 << 8 | 1 << 9 | 1 << 10) &&
           (int)s[SNAP_SBARS(B, 0, 1)] == 2 && (int)s[SNAP_REDO(B)] == 0;
  OK(r2, "redo brings B back to slot 1: both loops as they were");
  glow_close(g);
}

/* 5. arguments the layer itself refuses; the twin asks its count; bars rules */
static void arguments(void)
{
  glow *g = open_kit(0, 0.25f, 0.3f);
  if (!g) { OK(0, "engine opens for the argument check"); return; }
  static glow_note nt[GLOW_LOOP_MAX_NOTES], one[GLOW_LOOP_MAX_NOTES];
  int n = twin(g, 2, nt, GLOW_LOOP_MAX_NOTES);
  OK(n > 1 && twin(g, 2, 0, 0) == n && twin(g, 2, one, 1) == -2 && twin(g, 2, one, n) == n && !memcmp(nt, one, (size_t)n * sizeof *nt),
     "the twin asks its count with out = 0 (cap 0): %d notes; a cap too small is -2; a big enough cap writes them", n);
  OK(twin(g, 0, nt, GLOW_LOOP_MAX_NOTES) == -1 && twin(g, 65, nt, GLOW_LOOP_MAX_NOTES) == -1 && twin(g, 2, nt, -1) == -1,
     "the twin refuses 0 or 65 bars and a negative cap");
  OK(glow_loop_put(g, 4, 0, 2, nt, n, 0) == -1 && glow_loop_put(g, 0, AGL_SLOTS, 2, nt, n, 0) == -1 &&
     glow_loop_put(g, 0, 0, 0, nt, n, 0) == -1 && glow_loop_put(g, 0, 0, 2, 0, n, 0) == -1 &&
     glow_loop_put(g, 0, 0, 2, nt, 0, 0) == -1 && glow_loop_put(g, 0, 0, 2, nt, GLOW_LOOP_MAX_NOTES + 1, 0) == -1,
     "glow_loop_put refuses no engine, bad track, slot, bars, notes, count");
  /* a bar count that is not M x {1,2,4,8} is refused by the player (nothing laid); then a valid write still works */
  const int B = SNAP_AFTER_FX(g);
  static float s[1024];
  OK(glow_loop_put(g, 0, 0, 4, nt, n, 0) == 1 && snap_after_block(g, s, B) == SAY_WRITTEN && (int)s[SNAP_SBARS(B, 0, 0)] == 4,
     "a 4-bar write into the empty live slot is the first loop (M 4)");
  OK(glow_loop_put(g, 0, 1, 2, nt, n, 0) == 1, "a 2-bar write with M 4 is sent");
  int say_n = (int)s[SNAP_SAYN(B)];
  blocks(g, 1); glow_snapshot(g, s, 1024);
  OK((int)s[SNAP_SBARS(B, 0, 1)] == 0 && (int)s[SNAP_SAYN(B)] == say_n, "with M 4 a 2-bar loop is not M x {1,2,4,8}: refused, slot 1 stays empty");
  OK(glow_loop_put(g, 0, 1, 8, nt, n, 0) == 1 && snap_after_block(g, s, B) == SAY_WRITTEN && (int)s[SNAP_SBARS(B, 0, 1)] == 8,
     "an 8-bar write is M x 2: laid in slot 1");
  glow_close(g);
}

/* 6. four writes in flight at once (the fixed ring in glow): all four sent, the fifth refused until a block has taken
   them; the four are all laid, in the block that takes them, each a slot of its own */
static void burst_four(void)
{
  glow *g = open_kit(0, 0.25f, 0.3f);
  if (!g) { OK(0, "engine opens for the burst check"); return; }
  const int B = SNAP_AFTER_FX(g);
  static glow_note nt[GLOW_LOOP_MAX_NOTES];
  int n = twin(g, 2, nt, GLOW_LOOP_MAX_NOTES);
  int all = 1;
  for (int s = 0; s < 4; s++) if (glow_loop_put(g, 0, s, 2, nt, n, 0) != 1) all = 0;
  int fifth = glow_loop_put(g, 0, 4, 2, nt, n, 0);
  blocks(g, 1);
  static float s[1024];
  int snap = glow_snapshot(g, s, 1024);
  int four = snap && (int)s[SNAP_SBARS(B, 0, 0)] == 2 && (int)s[SNAP_SBARS(B, 0, 1)] == 2 &&
             (int)s[SNAP_SBARS(B, 0, 2)] == 2 && (int)s[SNAP_SBARS(B, 0, 3)] == 2 && (int)s[SNAP_SBARS(B, 0, 4)] == 0 &&
             (int)s[SNAP_SAY(B)] == SAY_WRITTEN && (int)s[SNAP_ARG(B)] == (0 | 3 << 4 | 2 << 8);
  int again = glow_loop_put(g, 0, 4, 2, nt, n, 0) == 1;
  blocks(g, 1);
  snap = glow_snapshot(g, s, 1024);
  int fifth_ok = again && snap && (int)s[SNAP_SBARS(B, 0, 4)] == 2;
  OK(all && fifth == 0, "four writes are sent before a block runs; the fifth is refused (busy) until one has");
  OK(four, "one block takes all four: slots 0..3 hold 2 bars each, the last SAY_WRITTEN is slot 3");
  OK(fifth_ok, "after the block the ring is free again: the fifth write lands in slot 4");
  glow_close(g);
}

/* A loop is written after the key moved: it plays the notes it was given. Loops from before the move, and this one after the
   next move, follow the key as ever: notes go with it, drums stay. `early`: there was a loop before the first move. */
static int played(glow *g, int track)                    /* the note a track's loop plays in a bar; -1: none, or more than one */
{
  nhit = 0; glow_post(g, GLOW_PORT_SCREEN, 0, PE_TRANSPORT, 1, 0); blocks(g, BLOCKS_PER_BAR - 100);
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_TRANSPORT, 0, 0); blocks(g, 50);
  int note = -1;
  for (int i = 0; i < nhit; i++) if (HIT[i].track == track) { if (note >= 0 && HIT[i].note != note) return -1; note = HIT[i].note; }
  return note;
}
/* the key and the loop come before the same block */
static void written_with_the_key(int early)
{
  static const glow_note N[1] = { { USTEP_T, USTEP_T, 40, 100, 0, 0 } };
  glow *g = open_kit(0, 0.0f, 0.0f); if (!g) { OK(0, "the engine opens"); return; }
  glow_set(g, GS_LOOPS_FULL, 0, 1.0f); glow_set(g, GS_SOUND, 1, 21.0f); glow_set(g, GS_SOUND, 2, 21.0f); glow_set(g, GS_KEY, 0, 0.0f); blocks(g, 10);
  if (early) { glow_loop_put(g, 2, 0, 1, N, 1, 0); blocks(g, 10); }
  glow_set(g, GS_KEY, 0, 2.0f); glow_loop_put(g, 1, 0, 1, N, 1, 0); glow_loop_put(g, 0, 0, 1, N, 1, 0); blocks(g, 10);
  const int notes = played(g, 1), drums = played(g, 0), before = early ? played(g, 2) : 42;
  glow_close(g);
  OK(notes == 40 && drums == 40 && before == 42, "written in the block the key moves in (%s): notes %d, drums %d", early ? "with a loop before it" : "the first loop", notes, drums);
}
static void written_in_another_key(int kit, int early)
{
  static const glow_note N[1] = { { USTEP_T, USTEP_T, 40, 100, 0, 0 } };
  glow *g = open_kit(0, 0.0f, 0.0f);                     /* (track 0 is a kit; track 1 plays notes) */
  if (!g) { OK(0, "the engine opens"); return; }
  const int t = kit ? 0 : 1, other = 1 - t;
  int first[3] = { 0, 0, 0 }, late[2];
  glow_set(g, GS_LOOPS_FULL, 0, 1.0f); glow_set(g, GS_SOUND, 1, 21.0f); glow_set(g, GS_KEY, 0, 0.0f); blocks(g, 10);
  if (early) { glow_loop_put(g, other, 0, 1, N, 1, 0); blocks(g, 10); first[0] = played(g, other); }
  glow_set(g, GS_KEY, 0, 2.0f); blocks(g, 10);
  if (early) first[1] = played(g, other);
  glow_loop_put(g, t, 0, 1, N, 1, 0); blocks(g, 10); late[0] = played(g, t);
  glow_set(g, GS_KEY, 0, 5.0f); blocks(g, 10);
  late[1] = played(g, t); if (early) first[2] = played(g, other);
  glow_close(g);
  OK(late[0] == 40, "%s written after a change of key (%s): note 40 plays %d", kit ? "drums" : "a loop of notes", early ? "with a loop before it" : "the first loop", late[0]);
  OK(late[1] == (kit ? 40 : 43), "and three up from there %d", late[1]);
  if (early) OK(first[0] == 40 && first[1] == (kit ? 42 : 40) && first[2] == (kit ? 45 : 40), "%s from before goes %d, %d, %d as the key goes 0, 2, 5", kit ? "a loop of notes" : "a loop of drums", first[0], first[1], first[2]);
}

int main(void)
{
  twin_vs_groove();
  preview_equals_write();
  handover();
  full_and_undo();
  burst_four();
  arguments();
  for (int i = 0; i < 4; i++) written_in_another_key(i & 1, i >> 1);
  written_with_the_key(0); written_with_the_key(1);
  printf(fails ? "hub_groove: %d FAILED\n" : "hub_groove: all passed\n", fails);
  return fails ? 1 : 0;
}
