/* GlowCore's tests – a Lightpad and a LUMI keyboard, each a pretend one, driven through the native layer (glow_roli.h).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 *   rolitest unit <pad/afterglow-grid.bin> <pad/afterglow-keys.bin>   everything below
 *   rolitest threads [seconds]               SysEx in from one thread, taken on another (for -fsanitize=thread)
 *
 * The pretend instruments are roli_fakes.h's; the Lightpad's checks are ipad/test/lightpad.mjs's, through the native
 * layer instead of the page's lightpad.js. Every SysEx goes both ways as Universal MIDI Packets, as Core MIDI carries
 * it. test/run.sh builds and runs this. */
#define _POSIX_C_SOURCE 200809L
#include "glow_roli.h"
#include "roli_fakes.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int fails;
#define OK(c, ...) do { int ok_ = (c); printf(ok_ ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)
enum { PE_SELECT = 3 };

/* ---- the rig: an engine, the links, the pretend instruments, and the SysEx carried as Core MIDI carries it --------- */
typedef struct {
  glow *g; glow_pad *lp; glow_keys *kb;
  glow_sx *from_pad, *to_pad, *from_keys;
  fpad *pad; fkeys *keys;
  uint32_t now; int sel, sides, changes, kchanges;
  int staged;                           /* (a stage: a side button is its own pad's, not the next track) */
} rig_t;
static const uint8_t *PROGRAM, *KEYS; static int PROGRAM_N, KEYS_N;
static int rig_open(rig_t *r, int with_pad, int with_keys, int keys_index)
{
  glow_config cfg = { 48000.0f, 0, 0 };
  memset(r, 0, sizeof *r);
  r->g = glow_open(&cfg);
  if (!r->g) return 0;
  r->now = 1000;
  r->from_pad = glow_sx_new(); r->to_pad = glow_sx_new(); r->from_keys = glow_sx_new();
  if (with_pad) { r->lp = glow_pad_new(r->g); r->pad = (fpad *)malloc(sizeof(fpad)); fp_init(r->pad, PROGRAM, PROGRAM_N); }
  if (with_keys) { r->kb = glow_keys_new(r->g); r->keys = (fkeys *)malloc(sizeof(fkeys)); fk_init(r->keys, keys_index); }
  return 1;
}
static void rig_close(rig_t *r)
{
  glow_pad_free(r->lp); glow_keys_free(r->kb);
  glow_sx_free(r->from_pad); glow_sx_free(r->to_pad); glow_sx_free(r->from_keys);
  free(r->pad); free(r->keys);
  glow_close(r->g);
}
/* a message as Universal MIDI Packets into a wire, as Core MIDI's thread would */
static void carry(glow_sx *s, const uint8_t *m, int n)
{
  uint32_t w[200];
  const int nw = glow_sx_words(m, n, 0, w, 200);
  for (int i = 0; i < nw; i += 2) glow_sx_ump(s, w[i], w[i + 1]);
}
/* time passes, 10 ms a step: the instruments' answers come in, the links send and tick */
static void run(rig_t *r, int ms, int tick)
{
  uint8_t m[GLOW_SX_MAX]; int n;
  for (int t = 0; t < ms; t += 10) {
    r->now += 10;
    if (r->pad) {
      fp_at(r->pad, r->now);
      for (int i = 0; i < r->pad->out.n; i++) carry(r->from_pad, r->pad->out.m[i], r->pad->out.len[i]);
      r->pad->out.n = 0;
      while ((n = glow_sx_take(r->from_pad, m, sizeof m)) > 0) glow_pad_rx(r->lp, m, n, r->now);
    }
    if (r->keys) {
      fk_at(r->keys, r->now);
      for (int i = 0; i < r->keys->out.n; i++) carry(r->from_keys, r->keys->out.m[i], r->keys->out.len[i]);
      r->keys->out.n = 0;
      while ((n = glow_sx_take(r->from_keys, m, sizeof m)) > 0) glow_keys_rx(r->kb, m, n, r->now);
    }
    if (!tick) continue;
    if (r->lp) {
      for (int k = 0; k < 8 && (n = glow_pad_next(r->lp, r->now, m, sizeof m)) > 0; k++) {
        uint8_t back[GLOW_SX_MAX];
        carry(r->to_pad, m, n);                      /* (out through the packets too: what the pad gets is what was meant) */
        const int nb = glow_sx_take(r->to_pad, back, sizeof back);
        fp_receive(r->pad, back, nb, r->now);
      }
      const int f = glow_pad_tick(r->lp, r->now, 4);
      if (f & GLOW_PAD_SIDE) { r->sides++; r->sel = (r->sel + 1) % 4; glow_view(r->g, r->sel); glow_post(r->g, GLOW_PORT_SCREEN, 0, PE_SELECT, r->sel, 0); }
      if (f & GLOW_PAD_CHANGED) r->changes++;
    }
    if (r->kb) {
      for (int k = 0; k < 8 && (n = glow_keys_next(r->kb, r->now, m, sizeof m)) > 0; k++) fk_receive(r->keys, m, n, r->now);
      if (glow_keys_tick(r->kb, r->now)) r->kchanges++;
    }
  }
}
static int until_pad(rig_t *r, int state, int ms) { for (int t = 0; t < ms && glow_pad_state(r->lp) != state; t += 10) run(r, 10, 1); return glow_pad_state(r->lp) == state; }
static int until_keys(rig_t *r, int shows, int ms) { for (int t = 0; t < ms && glow_keys_shows(r->kb) != shows; t += 10) run(r, 10, 1); return glow_keys_shows(r->kb) == shows; }
/* the words the pad should hold for the screen's grid now */
static void expect(rig_t *r, uint32_t w[25])
{
  uint32_t fill[25]; int kit;
  const int n = glow_grid(r->g, fill, &kit);
  for (int i = 0; i < 25; i++) w[i] = 0;
  for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) w[(n - 1 - y) * n + x] = 0x80000000u | fill[y * n + x];
}
static int same(rig_t *r) { uint32_t w[25]; expect(r, w); for (int i = 0; i < 25; i++) if (fp_word(r->pad, i) != w[i]) return 0; return 1; }
static int last_sweep(rig_t *r) { uint32_t b = 99; fp_events(r->pad, FC('S', 'C', 'R', 'N'), &b, 0); return (int)b; }
static void press(rig_t *r) { fp_press(r->pad, 1); run(r, 80, 1); fp_press(r->pad, 0); run(r, 60, 1); }
/* every scale of the engine, one after the other: how many the instrument then has by the number that means the same notes
   to ROLI (its open library's Scale.littlefoot: bit n, the note n semitones over the key) */
static int each_scale(rig_t *r, int keys)
{
  static const uint16_t ROLI[19] = { 0xAB5, 0x5AD, 0x9AD, 0x4A5, 0x295, 0x4A9, 0x4E9, 0x6AD, 0x5AB, 0xAD5, 0x6B5, 0x56B, 0x555, 0xB6D, 0x575, 0x8D1, 0x8B1, 0x57B, 0xFFF };
  const glow_names *q = glow_names_of(r->g);
  const int key = (int)glow_get(r->g, GS_KEY, 0);
  int right = 0;
  for (int s = 0; s < q->g_scale_count(); s++) {
    unsigned notes = 0;
    glow_set(r->g, GS_SCALE, 0, (float)s); run(r, 800, 1);
    for (int n = 0; n < 12; n++) notes |= (unsigned)(q->g_in_scale(60 + key + n) != 0) << n;
    const int32_t id = keys ? r->keys->cfg[22] : r->pad->cfg[22];
    if (id >= 0 && id < 19 && ROLI[id] == notes && (keys || same(r))) right++;
    else printf("     scale %d, %s: ROLI's %d, notes %03X\n", s, q->g_scale_name(s), (int)id, notes);
  }
  return right;
}
#define C(id) (r.pad->cfg[id])
#define K(id) (r.keys->cfg[id])

/* ---- SysEx on its way in and out ------------------------------------------------------------------------------------ */
static void test_sx(void)
{
  glow_sx *s = glow_sx_new();
  uint8_t m[700], back[700]; uint32_t w[300];
  int good = 1, words_ok = 1;
  for (int n = 2; n <= 300; n++) {
    m[0] = 0xF0; for (int i = 1; i < n - 1; i++) m[i] = (uint8_t)((i * 7 + n) & 0x7F); m[n - 1] = 0xF7;
    const int nw = glow_sx_words(m, n, 3, w, 300);
    words_ok &= nw == (n == 2 ? 2 : (n - 2 + 5) / 6 * 2);
    for (int i = 0; i < nw; i += 2) { words_ok &= (w[i] >> 28) == 3u && ((w[i] >> 24) & 15u) == 3u; glow_sx_ump(s, w[i], w[i + 1]); }
    const int nb = glow_sx_take(s, back, sizeof back);
    good &= nb == n && !memcmp(m, back, (size_t)n);
  }
  OK(good && words_ok, "a SysEx of any length (2 .. 300 bytes) out as packets of six bytes and in again is the same message");
  OK(glow_sx_take(s, back, sizeof back) == 0 && glow_sx_lost(s) == 0, "nothing more waits, nothing was lost");
  { static const uint8_t one[] = { 0xF0, 0x00, 0x21, 0x10, 0x77, 0x00, 0x01, 0x01, 0x00, 0x5D, 0xF7 };
    glow_sx_words(one, sizeof one, 0, w, 300);
    OK(w[0] == 0x30160021u && w[1] == 0x10770001u && w[2] == 0x30330100u && w[3] == 0x5D000000u,
       "ROLI's question as Core MIDI wants it: %08X %08X %08X %08X", (unsigned)w[0], (unsigned)w[1], (unsigned)w[2], (unsigned)w[3]); }
  OK(glow_sx_words(m, 1, 0, w, 300) == 0 && glow_sx_words(m + 1, 5, 0, w, 300) == 0 && glow_sx_words(m, 300, 0, w, 10) == 0, "what is no SysEx, or has no room, makes no packets");
  glow_sx_ump(s, 0x30260102u, 0x03040506u); glow_sx_ump(s, 0x30310700u, 0);
  OK(glow_sx_take(s, back, sizeof back) == 0, "the middle and the end of a message whose start never came are dropped");
  glow_sx_ump(s, 0x20903C64u, 0); glow_sx_ump(s, 0x30F60102u, 0x03040506u);
  OK(glow_sx_take(s, back, sizeof back) == 0, "and what is no SysEx packet");
  glow_sx_ump(s, 0x30160102u, 0x03040506u); glow_sx_ump(s, 0x30120708u, 0);     /* a start, then another start: the first is let go */
  glow_sx_ump(s, 0x30310900u, 0);
  OK(glow_sx_take(s, back, sizeof back) == 5 && back[1] == 7 && back[2] == 8 && back[3] == 9 && back[4] == 0xF7, "a message that starts before the last one ended takes its place");
  m[0] = 0xF0; memset(m + 1, 5, 698); m[699] = 0xF7;
  { uint32_t big[300]; int nw = glow_sx_words(m, 700, 0, big, 300); for (int i = 0; i < nw; i += 2) glow_sx_ump(s, big[i], big[i + 1]); }
  OK(glow_sx_take(s, back, sizeof back) == 0 && glow_sx_lost(s) == 1, "a message longer than %d bytes is dropped and counted", GLOW_SX_MAX);
  { int sent = 0, got = 0; m[0] = 0xF0; m[255] = 0xF7;
    for (int k = 0; k < 40; k++) { m[1] = (uint8_t)k; int nw = glow_sx_words(m, 256, 0, w, 300); for (int i = 0; i < nw; i += 2) glow_sx_ump(s, w[i], w[i + 1]); sent++; }
    int in_order = 1, nb;
    while ((nb = glow_sx_take(s, back, sizeof back)) > 0) { in_order &= nb == 256 && back[1] == got; got++; }
    OK(got == 31 && in_order && glow_sx_lost(s) == 1u + (uint32_t)(sent - got), "40 of 256 bytes with nobody taking: %d wait in order, the rest are dropped and counted (%u)", got, (unsigned)glow_sx_lost(s));
    glow_sx_words(m, 256, 0, w, 300); for (int i = 0; i < 86; i += 2) glow_sx_ump(s, w[i], w[i + 1]);
    OK(glow_sx_take(s, back, 100) == 0 && glow_sx_take(s, back, sizeof back) == 0, "a message the taker has no room for is passed over"); }
  glow_sx_free(s);
}

/* ---- the Lightpad (ipad/test/lightpad.mjs, through the native layer) ---------------------------------------------- */
static void test_pad(void)
{
  rig_t r;
  if (!rig_open(&r, 1, 0, 0)) { OK(0, "an engine for the Lightpad"); return; }
  OK(glow_pad_state(r.lp) == GLOW_PAD_OFF && glow_pad_shows(r.lp) == GLOW_SHOWS_NOTHING && glow_pad_next(r.lp, r.now, (uint8_t[256]){ 0 }, 256) == 0, "no Lightpad: nothing to show, nothing to send");
  glow_pad_attach(r.lp, r.now);
  OK(glow_pad_state(r.lp) == GLOW_PAD_WAIT && glow_pad_shows(r.lp) == GLOW_SHOWS_WAIT, "linked: it waits for the pad");
  run(&r, 300, 1);
  OK(r.pad->sets_n == 0 && r.changes == 1, "nothing is sent in the first moments (the link settles)");
  until_pad(&r, GLOW_PAD_ON, 8000);
  OK(C(2) == 1 && C(0) == 2 && C(1) == 16, "the pad is set to MPE on channels 2-16 (it had them all on one: %d, %d-%d)", C(2), C(0), C(1));
  OK(C(3) == 48 && C(6) == 74 && C(7) == 2, "glide range 48, slide on CC 74 from where the finger lands (%d, %d, %d)", C(3), C(6), C(7));
  OK(C(20) == 5 && C(5) == 0 && C(4) == 0 && C(22) == 1 && C(23) == 0, "its grid: 5 x 5 in C minor from the engine (grid %d, key %d, octave %d, scale %d, hide %d)", C(20), C(5), C(4), C(22), C(23));
  OK(r.pad->asks >= 3, "and read back (%d questions)", r.pad->asks);
  OK(glow_pad_info(r.lp, GLOW_PAD_TOLD_LINK) == 1 && glow_pad_info(r.lp, GLOW_PAD_TOLD_SLIDE) == 1,
     "the playing engine is told: every channel the pad sends on is a finger; slide from where it landed");
  OK(glow_pad_state(r.lp) == GLOW_PAD_ON && glow_pad_shows(r.lp) == GLOW_SHOWS_LIT, "AFTERGLOW GRID is in the pad and answers (%.2f s)", (double)(r.now - 1000) / 1000.0);
  OK(r.pad->running && !memcmp(r.pad->mem, PROGRAM, (size_t)PROGRAM_N), "every byte of the program is in its memory (%d bytes, %d packets)", PROGRAM_N, r.pad->packets);
  OK(glow_pad_info(r.lp, GPAD_RESENDS) == 0 && !r.pad->bad[0], "no packet resent, nothing the pad could not read (%s)", r.pad->bad[0] ? r.pad->bad : "none");
  run(&r, 200, 1);
  OK(fp_events(r.pad, FC('B', 'T', 'N', 'M'), 0, 0) == 1, "the side button is handed to AFTERGLOW (BTNM)");
  OK(fp_events(r.pad, FC('S', 'E', 'N', 'S'), 0, 0) >= 1 && fp_events(r.pad, FC('G', 'L', 'O', 'W'), 0, 0) >= 1, "with its feel: the touch curve and the glow (SENS, GLOW)");
  OK(same(&r), "the pad holds the screen's grid: roots white, the scale in the sound's colours, out of the key dark");
  { uint32_t w[25]; expect(&r, w);
    OK(fp_word(r.pad, 20) == (0x80000000u | 0xFFFFFFu) && fp_word(r.pad, 0) == w[0], "pad 20 (bottom left) is C, white; pad 0 (top left) is %x", (unsigned)(fp_word(r.pad, 0) & 0xFFFFFFu)); }
  OK(last_sweep(&r) == 1, "the first screen sweeps down");
  { uint32_t c = 0; int n = fp_events(r.pad, FC('C', 'O', 'L', 'R'), 0, &c);
    OK(n == 3 && c == GLOW_GRID_OUT, "and the grid's own colours go with it (root, scale, out of the key)"); }

  /* the side button */
  const int screens0 = fp_screens(r.pad);
  press(&r);
  OK(r.sides == 1 && r.sel == 1, "a tap on the side button: the next track");
  run(&r, 200, 1);
  OK(same(&r) && fp_screens(r.pad) > screens0, "its grid on the pad (screen %d)", fp_screens(r.pad));
  OK(last_sweep(&r) == 3, "swept in from the right");
  press(&r); press(&r); run(&r, 300, 1);
  OK(r.sel == 3 && C(20) == 4, "track 4, a kit: the pad's grid goes 4 x 4 (%d)", C(20));
  { int tail = 1, own = 1; for (int i = 16; i < 25; i++) tail &= fp_word(r.pad, i) == 0; for (int i = 0; i < 16; i++) own &= (fp_word(r.pad, i) & 0x80000000u) != 0;
    OK(same(&r) && tail && own, "in its drums' colours, pad by pad"); }
  OK(C(5) == 0 && C(4) == 0, "from C1 whatever the key");
  press(&r); run(&r, 300, 1);
  OK(r.sel == 0 && C(20) == 5 && last_sweep(&r) == 3, "and round to track 1 again (5 x 5, from the right)");

  /* key, scale, SCALE ONLY, the octave */
  glow_set(r.g, GS_KEY, 0, 2); run(&r, 400, 1);
  OK(C(5) == 2 && same(&r), "KEY D: the pad's key follows (%d) and its colours (the root moved)", C(5));
  glow_set(r.g, GS_SCALE, 0, 2); run(&r, 400, 1);
  OK(C(22) == 7 && same(&r), "DORIAN: its scale follows (ROLI's number for it: %d)", C(22));
  glow_set(r.g, GS_PAD_NOTES, 0, 1); run(&r, 400, 1);
  OK(C(23) == 1 && same(&r), "SCALE ONLY: the pad lays out only the scale's notes, as the screen does");
  { const int right = each_scale(&r, 0); OK(right == 19, "every scale the engine has: the pad is told ROLI's number for just those notes (%d of 19)", right); }
  glow_set(r.g, GS_SCALE, 0, 2);
  glow_set(r.g, GS_PAD_NOTES, 0, 0); glow_set(r.g, GS_GRID_OCT, 0, 1); run(&r, 400, 1);
  OK(C(23) == 0 && C(4) == 1 && same(&r), "an octave up: the pad's octave follows (%d)", C(4));
  { const int before = fp_screens(r.pad); run(&r, 1000, 1);
    OK(fp_screens(r.pad) == before, "nothing changes: nothing is sent again"); }

  /* the app stopped, then back */
  run(&r, 6000, 0);
  OK(!r.pad->api, "the app stopped for 6 s: the pad lets our program go by itself (it runs its own)");
  { const int pk = r.pad->packets;
    run(&r, 20, 1);
    OK(glow_pad_state(r.lp) == GLOW_PAD_WAIT, "back: it links again at once");
    until_pad(&r, GLOW_PAD_ON, 8000); run(&r, 300, 1);
    OK(glow_pad_state(r.lp) == GLOW_PAD_ON && r.pad->packets > pk && same(&r) && last_sweep(&r) == 1, "the program put in again, the grid painted again"); }

  /* let go */
  { const int ch = r.changes;
    glow_pad_detach(r.lp, r.now); run(&r, 20, 1);
    OK(glow_pad_state(r.lp) == GLOW_PAD_OFF && glow_pad_shows(r.lp) == GLOW_SHOWS_NOTHING && r.changes == ch + 1
       && glow_pad_info(r.lp, GLOW_PAD_TOLD_LINK) == 0 && glow_pad_info(r.lp, GLOW_PAD_TOLD_SLIDE) == 0,
       "unplugged: the playing engine no longer takes its channels for fingers"); }
  OK(!r.pad->bad[0] && !r.pad->topos, "never a program saved as the pad's default, never a write outside its program area, never a keyboard's setting (%s)", r.pad->bad[0] ? r.pad->bad : "none");
  rig_close(&r);

  /* a pad that answers nothing; a pad that takes no program */
  { rig_t q; rig_open(&q, 1, 0, 0); q.pad->silent = 1; glow_pad_attach(q.lp, q.now); run(&q, 8000, 1);
    OK(glow_pad_state(q.lp) == GLOW_PAD_WAIT && glow_pad_shows(q.lp) == GLOW_SHOWS_PLAYS && glow_pad_info(q.lp, GLOW_PAD_TOLD_LINK) == 0,
       "a pad that answers nothing: no program sent, it plays as it is");
    rig_close(&q); }
  { rig_t p; rig_open(&p, 1, 0, 0); p.pad->no_ack = 1; glow_pad_attach(p.lp, p.now);
    until_pad(&p, GLOW_PAD_FAIL, 15000);
    OK(glow_pad_state(p.lp) == GLOW_PAD_FAIL && glow_pad_shows(p.lp) == GLOW_SHOWS_PLAYS && !p.pad->api, "a pad that takes no program: given up, let go to its own program");
    fp_press(p.pad, 1); run(&p, 600, 1); fp_press(p.pad, 0); run(&p, 400, 1);
    OK(p.sides == 1 && p.sel == 1, "its side button (it steps its own grid) still steps the tracks");
    run(&p, 600, 1);
    OK(p.pad->cfg[20] == 5, "and its grid is put back to the track's");
    rig_close(&p); }
}

/* ---- the LUMI keyboard ---------------------------------------------------------------------------------------------- */
static void test_keys(void)
{
  rig_t r;
  if (!rig_open(&r, 0, 1, 46)) { OK(0, "an engine for the keyboard"); return; }
  const glow_names *q = glow_names_of(r.g);
  const uint32_t col0 = q->g_sound_col((int)glow_get(r.g, GS_SOUND, 0), 0) & 0xFFFFFFu;
  OK(glow_keys_state(r.kb) == GLOW_KEYS_OFF && glow_keys_shows(r.kb) == GLOW_SHOWS_NOTHING, "no keyboard: nothing to show");
  glow_keys_attach(r.kb, r.now);
  run(&r, 500, 1);
  OK(r.keys->frames_n == 0 && glow_keys_state(r.kb) == GLOW_KEYS_ASKING && glow_keys_shows(r.kb) == GLOW_SHOWS_WAIT, "linked: nothing is sent in the first moments");
  until_keys(&r, GLOW_SHOWS_LIT, 6000);
  OK(fk_frame_is(r.keys, 0, "F0 00 21 10 77 00 01 01 00 5D F7"), "first it is asked what it is (ROLI's topology request, byte for byte)");
  OK(!strcmp(glow_keys_serial(r.kb), "LKBTESTKEYS00001") && glow_keys_info(r.kb, GLOW_KEYS_INDEX) == 46 && !strcmp(glow_keys_version(r.kb), "1.3.9")
     && glow_keys_info(r.kb, GLOW_KEYS_BATTERY) == 31 && glow_keys_info(r.kb, GLOW_KEYS_CHARGING) == 1,
     "a LUMI: serial %s, block %d, firmware %s, its battery full and charging", glow_keys_serial(r.kb), glow_keys_info(r.kb, GLOW_KEYS_INDEX), glow_keys_version(r.kb));
  OK(fk_frame_is(r.keys, 1, "F0 00 21 10 77 2E 10 02 44 F7") && r.keys->syncs == 1, "then what it has (the factory sync ROLI Dashboard asks, byte for byte, to its own block)");
  OK(glow_keys_found(r.kb, GLOW_LUMI_SCALE) == 15 && glow_keys_found(r.kb, GLOW_LUMI_COLOUR) == (int32_t)0xFFDB1EF0 && glow_keys_found(r.kb, GLOW_LUMI_ROOT_COLOUR) == (int32_t)0xFF18F046
     && glow_keys_found(r.kb, GLOW_LUMI_SCHEME) == 1 && glow_keys_found(r.kb, GLOW_LUMI_SCHEME + 14) == 4 && glow_keys_found(r.kb, GLOW_LUMI_MODE) == 0,
     "what it had is kept for the app: Japanese, a person's own two colours, the modes' schemes");
  OK(fk_frame_inner(r.keys, "10 01 00 00 00 00 06 00") && fk_frame_inner(r.keys, "10 01 00 00 00 00 28 00") && fk_frame_inner(r.keys, "10 01 00 00 00 00 48 00")
     && fk_frame_inner(r.keys, "10 01 00 00 00 00 48 01") && glow_keys_found(r.kb, GLOW_LUMI_BEND) == 48 && glow_keys_has(r.kb, GLOW_LUMI_BRIGHTNESS) == 100,
     "what its sync leaves out was asked for, a setting at a time (a real one tells neither its bend range, its mode, its modes' schemes nor its brightness there)");
  OK(glow_keys_state(r.kb) == GLOW_KEYS_ON && glow_keys_shows(r.kb) == GLOW_SHOWS_LIT && glow_keys_info(r.kb, GLOW_KEYS_IN_STEP), "its lights are AFTERGLOW's (%.2f s)", (double)(r.now - 1000) / 1000.0);
  OK(K(22) == 1 && K(27) == 0 && (uint32_t)K(34) == (0xFF000000u | col0) && (uint32_t)K(35) == 0xFFFFFFFFu,
     "C minor from the engine, the scale's keys in the sound's colour (%06x), the root white", (unsigned)col0);
  OK(r.keys->sets_n == 3 && fk_set_of(r.keys, 22) == 1 && fk_set_of(r.keys, 34) == 1 && fk_set_of(r.keys, 35) == 1,
     "only what differed was written: the scale and the two colours (%d settings; MPE, the bend range, the key and its modes were right)", r.keys->sets_n);
  run(&r, 500, 1);
  OK(r.keys->asks == 18 && glow_keys_has(r.kb, GLOW_LUMI_SCALE) == 1 && glow_keys_shows(r.kb) == GLOW_SHOWS_LIT,
     "and each read back (%d questions: fifteen for what its sync left out, its modes' switches among them, three for what was written)", r.keys->asks);
  { const int sent = glow_keys_info(r.kb, GLOW_KEYS_SENT); run(&r, 5000, 1);
    OK(glow_keys_info(r.kb, GLOW_KEYS_SENT) == sent && sent == 23, "nothing changes for 5 s: nothing at all is sent (%d messages since it linked)", sent); }

  /* key and scale follow */
  glow_set(r.g, GS_KEY, 0, 1); run(&r, 400, 1);
  OK(K(27) == 1 && fk_frame_inner(r.keys, "10 30 23 00 00 00 00 00"), "KEY C#: its key follows, in the bytes ROLI Dashboard sent for it");
  glow_set(r.g, GS_SCALE, 0, 9); run(&r, 400, 1);
  OK(K(22) == 18 && fk_frame_inner(r.keys, "10 60 42 04 00 00 00 00"), "CHROMATIC: its scale follows (ROLI's 18), in Dashboard's bytes");
  { const int right = each_scale(&r, 1); OK(right == 19, "every scale the engine has: the keyboard is told ROLI's number for just those notes (%d of 19)", right); }
  glow_set(r.g, GS_SCALE, 0, 2); run(&r, 800, 1);
  OK(K(22) == 7, "DORIAN: 7");
  { const int w0 = fk_set_of(r.keys, 27);
    for (int k = 0; k < 100; k++) { glow_set(r.g, GS_KEY, 0, (float)(k % 12)); run(&r, 10, 1); }
    glow_set(r.g, GS_KEY, 0, 7); run(&r, 1200, 1);
    OK(K(27) == 7 && fk_set_of(r.keys, 27) - w0 <= 4, "the key turned through a hundred values in a second: %d written (a LUMI keeps them in flash), the last one stands", fk_set_of(r.keys, 27) - w0); }
  /* the sound's colour, a kit */
  { glow_set(r.g, GS_SOUND, 0, 5); run(&r, 800, 1);
    const uint32_t c5 = q->g_sound_col(5, 0) & 0xFFFFFFu;
    OK((uint32_t)K(34) == (0xFF000000u | c5) && c5 != col0, "another sound: the scale's keys take its colour (%06x)", (unsigned)c5); }
  glow_view(r.g, 3); run(&r, 800, 1);
  { const int s3 = (int)glow_get(r.g, GS_SOUND, 3);
    OK(q->g_sound_is_kit(s3) && K(22) == 18 && K(27) == 0 && (uint32_t)K(34) == (0xFF000000u | (q->g_sound_col(s3, 0) & 0xFFFFFFu)), "track 4, a kit: every key a drum, every key lit, in the kit's colour"); }
  glow_view(r.g, 0); run(&r, 800, 1);
  OK(K(22) == 7 && K(27) == 7 && glow_keys_shows(r.kb) == GLOW_SHOWS_LIT, "back on track 1: its scale and key again");
  /* MPE and the bend range are the engine's */
  glow_set(r.g, GS_BEND, 0, 2); glow_set(r.g, GS_MPE, 0, 2); run(&r, 800, 1);
  OK(K(3) == 12 && K(2) == 2, "a full bend set to 12 semitones, and no channel a finger: the keyboard's bend range and MIDI mode follow (%d, %d)", K(3), K(2));
  glow_set(r.g, GS_BEND, 0, 0); glow_set(r.g, GS_MPE, 0, 0); run(&r, 800, 1);
  OK(K(3) == 48 && K(2) == 1, "and back: 48 semitones, MPE");
  /* its own mode button is the person's */
  { const int w20 = fk_set_of(r.keys, 20), w100 = fk_set_of(r.keys, 100);
    fk_mode_button(r.keys); run(&r, 2000, 1);
    OK(K(20) == 1 && fk_set_of(r.keys, 20) == w20 && fk_set_of(r.keys, 100) == w100 && glow_keys_has(r.kb, GLOW_LUMI_MODE) == 1,
       "its mode button pressed (a mode with ROLI's own colours): left there, no scheme changed"); }
  /* the app stopped, then back: read again, nothing written */
  { const int w = r.keys->sets_n, sy = r.keys->syncs;
    run(&r, 5000, 0); run(&r, 4000, 1);
    OK(r.keys->syncs == sy + 1 && glow_keys_state(r.kb) == GLOW_KEYS_ON, "the app stopped for 5 s and back: the keyboard is asked again what it has");
    OK(r.keys->sets_n - w == 1 && fk_set_of(r.keys, 20) == 1 && K(20) == 0, "it had everything but the mode (still ROLI's colours): the mode that shows AFTERGLOW's is chosen again, nothing else written"); }
  glow_keys_detach(r.kb, r.now); run(&r, 20, 1);
  OK(glow_keys_state(r.kb) == GLOW_KEYS_OFF && glow_keys_shows(r.kb) == GLOW_SHOWS_NOTHING, "unplugged: nothing to show (what it was given stays on it)");
  OK(!r.keys->bad[0], "never ROLI's API mode, a program, or a Lightpad's setting (%s)", r.keys->bad[0] ? r.keys->bad : "none");
  rig_close(&r);

  /* its modes */
  { rig_t m; rig_open(&m, 0, 1, 38); m.keys->cfg[20] = 2; glow_keys_attach(m.kb, m.now); until_keys(&m, GLOW_SHOWS_LIT, 6000); run(&m, 500, 1);
    OK(m.keys->cfg[20] == 0 && fk_set_of(m.keys, 20) == 1 && fk_set_of(m.keys, 100) + fk_set_of(m.keys, 107) + fk_set_of(m.keys, 114) + fk_set_of(m.keys, 121) == 0,
       "found in its Rainbow mode: the mode that shows a person's colours is chosen (mode 1), no mode's scheme is changed");
    rig_close(&m); }
  { rig_t m; rig_open(&m, 0, 1, 38); m.keys->cfg[20] = 3; m.keys->cfg[100] = 2; glow_keys_attach(m.kb, m.now); until_keys(&m, GLOW_SHOWS_LIT, 6000); run(&m, 500, 1);
    OK(m.keys->cfg[20] == 0 && m.keys->cfg[100] == 1 && m.keys->cfg[107] == 0 && m.keys->cfg[114] == 4 && m.keys->cfg[121] == 3 && glow_keys_found(m.kb, GLOW_LUMI_SCHEME) == 2,
       "no mode has the User scheme: mode 1 gets it (it had Piano: kept for the app) and is chosen; the other three stay");
    OK(!m.keys->bad[0], "(nothing it must not get: %s)", m.keys->bad[0] ? m.keys->bad : "none");
    rig_close(&m); }
  /* a keyboard that never says that was all; one that tells nothing; one that answers nothing */
  { rig_t m; rig_open(&m, 0, 1, 38); m.keys->no_end = 1; glow_keys_attach(m.kb, m.now); until_keys(&m, GLOW_SHOWS_LIT, 8000);
    OK(glow_keys_shows(m.kb) == GLOW_SHOWS_LIT && m.keys->syncs == 1 && m.keys->sets_n == 3, "a keyboard that tells its settings and never says that was all: on after a moment, the same three written");
    rig_close(&m); }
  { rig_t m; rig_open(&m, 0, 1, 38); m.keys->no_sync = 1; glow_keys_attach(m.kb, m.now); run(&m, 9000, 1);
    OK(glow_keys_state(m.kb) == GLOW_KEYS_ON && m.keys->syncs == 2 && m.keys->sets_n == 3 && glow_keys_found(m.kb, GLOW_LUMI_SCALE) == 15 && glow_keys_found(m.kb, GLOW_LUMI_SCHEME) == 1
       && glow_keys_shows(m.kb) == GLOW_SHOWS_LIT && !m.keys->bad[0],
       "a LUMI that tells nothing of itself (asked twice) and answers each setting: every one is asked for, the same three written");
    rig_close(&m); }
  { rig_t m; rig_open(&m, 0, 1, 38); m.keys->no_ask = 1; glow_keys_attach(m.kb, m.now); run(&m, 9000, 1);
    OK(glow_keys_state(m.kb) == GLOW_KEYS_ON && m.keys->syncs == 1 && m.keys->sets_n == 4 && fk_set_of(m.keys, 3) == 1 && fk_set_of(m.keys, 20) == 0 && fk_set_of(m.keys, 100) == 0
       && glow_keys_found(m.kb, GLOW_LUMI_BEND) == GLOW_KEYS_UNKNOWN && glow_keys_found(m.kb, GLOW_LUMI_SCALE) == 15 && !m.keys->bad[0],
       "one that answers no single question (asked twice round): on with what its sync told; the bend range is written, its modes left alone");
    rig_close(&m); }
  { rig_t m; rig_open(&m, 0, 1, 38); m.keys->no_sync = 1; m.keys->no_ask = 1; glow_keys_attach(m.kb, m.now); run(&m, 9000, 1);
    OK(glow_keys_state(m.kb) == GLOW_KEYS_ON && m.keys->syncs == 2 && m.keys->sets_n == 6 && fk_set_of(m.keys, 20) == 0 && fk_set_of(m.keys, 100) == 0 && glow_keys_found(m.kb, GLOW_LUMI_SCALE) == GLOW_KEYS_UNKNOWN,
       "a LUMI that does not tell its settings at all: the six are written once, its modes left alone");
    const int sent = glow_keys_info(m.kb, GLOW_KEYS_SENT); run(&m, 5000, 1);
    OK(glow_keys_info(m.kb, GLOW_KEYS_SENT) == sent && !m.keys->bad[0], "and nothing more");
    rig_close(&m); }
  { rig_t m; rig_open(&m, 0, 1, 38); m.keys->clamp_bend = 1; glow_keys_attach(m.kb, m.now); until_keys(&m, GLOW_SHOWS_LIT, 6000);
    glow_set(m.g, GS_BEND, 0, 5); run(&m, 6000, 1);
    OK(fk_set_of(m.keys, 3) == 1 && m.keys->cfg[3] == 48 && glow_keys_has(m.kb, GLOW_LUMI_BEND) == 48 && glow_keys_shows(m.kb) == GLOW_SHOWS_WAIT,
       "a setting the keyboard will not take (a bend of 96): written once, never again; the app sees it is not in step");
    rig_close(&m); }
  { rig_t m; rig_open(&m, 0, 1, 38); m.keys->silent = 1; glow_keys_attach(m.kb, m.now); run(&m, 9000, 1);
    int all_topology = 1; for (int i = 0; i < m.keys->frames_n; i++) all_topology &= fk_frame_is(m.keys, i, "F0 00 21 10 77 00 01 01 00 5D F7");
    OK(glow_keys_state(m.kb) == GLOW_KEYS_SILENT && glow_keys_shows(m.kb) == GLOW_SHOWS_PLAYS && m.keys->frames_n == 6 && all_topology,
       "a keyboard that answers nothing (any MIDI keyboard): asked six times what it is, then left alone; it plays");
    rig_close(&m); }
  /* no LUMI: a real Seaboard Block's answer (captured, GRAB's PROTOCOL.md) */
  { static const uint8_t SEABOARD[] = { 0xF0, 0x00, 0x21, 0x10, 0x77, 0x6E, 0x00, 0x00, 0x00, 0x00, 0x10, 0x10, 0x20, 0x00, 0x40, 0x29, 0x21, 0x61, 0x6A, 0x64, 0x1A, 0x28, 0x61, 0x6B,
      0x1A, 0x2C, 0x58, 0x19, 0x6C, 0x6A, 0x1C, 0x57, 0x5F, 0x41, 0x4B, 0x21, 0x4C, 0x0B, 0x4D, 0x6B, 0x0C, 0x60, 0x41, 0x2B, 0x00, 0x00, 0x7A, 0xF7 };
    rig_t m; rig_open(&m, 0, 1, 38); m.keys->silent = 1; glow_keys_attach(m.kb, m.now); run(&m, 800, 1);
    glow_keys_rx(m.kb, SEABOARD, sizeof SEABOARD, m.now); run(&m, 5000, 1);
    OK(glow_keys_state(m.kb) == GLOW_KEYS_OTHER && !strcmp(glow_keys_serial(m.kb), "SBBUI5PBW5X03XU9") && glow_keys_shows(m.kb) == GLOW_SHOWS_PLAYS && m.keys->frames_n == 1,
       "what a real Seaboard Block answered: read (serial %s), no LUMI: nothing more is sent to it", glow_keys_serial(m.kb));
    rig_close(&m); }
  /* a Lightpad snapped onto it answers first in the topology: the LUMI is still found, by its own number */
  { rig_t m; rig_open(&m, 0, 1, 38); m.keys->with_pad_first = 1; glow_keys_attach(m.kb, m.now); until_keys(&m, GLOW_SHOWS_LIT, 6000);
    OK(glow_keys_info(m.kb, GLOW_KEYS_INDEX) == 38 && !strncmp(glow_keys_serial(m.kb), "LKB", 3) && m.keys->cfg[22] == 1 && !m.keys->bad[0], "two blocks in the topology, a Lightpad first: the LUMI is found and written by its own number (%d)", glow_keys_info(m.kb, GLOW_KEYS_INDEX));
    rig_close(&m); }
}

/* ---- how its keys answer: each mode's switch for their bend and for their pressure ---------------------------------- */
static int touch_sets(const fkeys *k) { int n = 0; for (int i = 0; i < k->sets_n; i++) n += fk_is_touch(k->sets[i].id); return n; }
static int lights_open(rig_t *r);
static int until_lights(rig_t *r, int state, int ms);
static void test_touch(void)
{
  rig_t r;
  if (!rig_open(&r, 0, 1, 46)) { OK(0, "an engine for the keyboard's switches"); return; }
  fk_touch_17(r.keys);                                /* as the real one told them: in the mode it is in, bend off, pressure on */
  glow_keys_attach(r.kb, r.now); until_keys(&r, GLOW_SHOWS_LIT, 6000); run(&r, 500, 1);
  OK(K(102) == 1 && fk_set_of(r.keys, 102) == 1 && fk_frame_inner(r.keys, "10 60 2C 00 00 00 00 00"),
     "a keyboard as the real one was (its keys' bend off in the mode it is in): the bend is switched on there, once (ROLI's setting 102, in ROLI's packing)");
  OK(K(103) == 1 && fk_set_of(r.keys, 103) == 0 && r.keys->sets_n == 4, "its pressure was on: left (%d settings written: the scale, two colours, the switch)", r.keys->sets_n);
  OK(K(109) == 0 && K(110) == 1 && K(116) == 0 && K(117) == 0 && K(123) == 1 && K(124) == 0 && touch_sets(r.keys) == 1, "its other three modes keep their switches as a person left them");
  OK(glow_keys_found(r.kb, GLOW_LUMI_BENDS) == 0 && glow_keys_found(r.kb, GLOW_LUMI_PRESS) == 1 && glow_keys_found(r.kb, GLOW_LUMI_BENDS + 14) == 0
     && glow_keys_found(r.kb, GLOW_LUMI_BENDS + 21) == 1 && glow_keys_found(r.kb, GLOW_LUMI_PRESS + 21) == 0,
     "what every mode had is kept for the app, so the switch can be put back");
  OK(glow_keys_has(r.kb, GLOW_LUMI_BENDS) == 1 && glow_keys_has(r.kb, GLOW_LUMI_BENDS + 7) == 0 && glow_keys_shows(r.kb) == GLOW_SHOWS_LIT && glow_keys_info(r.kb, GLOW_KEYS_IN_STEP)
     && r.keys->asks == 19, "and what each has now can be read: it was read back, and the keyboard is in step (%d questions)", r.keys->asks);
  { const int sent = glow_keys_info(r.kb, GLOW_KEYS_SENT); run(&r, 5000, 1);
    OK(glow_keys_info(r.kb, GLOW_KEYS_SENT) == sent, "nothing changes for 5 s: nothing at all is sent"); }
  /* its own mode button is the person's: the mode it leads to keeps its switches */
  fk_mode_button(r.keys); run(&r, 2000, 1);
  OK(K(20) == 1 && K(109) == 0 && touch_sets(r.keys) == 1 && glow_keys_has(r.kb, GLOW_LUMI_BENDS + 7 * glow_keys_has(r.kb, GLOW_LUMI_MODE)) == 0,
     "its mode button pressed, to a mode whose keys do not bend: left so, and the app can read that they do not");
  glow_keys_touch(r.kb, 1, 1); run(&r, 800, 1);
  OK(touch_sets(r.keys) == 1, "the app says again what it said before: nothing is written");
  /* the app says it anew: for the mode the keyboard is in now */
  glow_keys_touch(r.kb, 0, 1); run(&r, 800, 1);
  OK(touch_sets(r.keys) == 1 && K(109) == 0 && K(102) == 1, "the app wants no bend: this mode has none, nothing is written (and the first mode keeps what it was given)");
  glow_keys_touch(r.kb, 1, 1); run(&r, 1200, 1);
  OK(K(109) == 1 && fk_set_of(r.keys, 109) == 1 && touch_sets(r.keys) == 2 && glow_keys_has(r.kb, GLOW_LUMI_BENDS + 7) == 1, "and wants it again: this mode's bend is switched on");
  /* a switch flipped fifty times in half a second */
  { const int w0 = touch_sets(r.keys), all0 = r.keys->sets_n;
    for (int i = 0; i < 50; i++) { glow_keys_touch(r.kb, i & 1, 1); run(&r, 10, 1); }
    glow_keys_touch(r.kb, 1, 1); run(&r, 1500, 1);
    OK(K(109) == 1 && touch_sets(r.keys) - w0 <= 4 && r.keys->sets_n - all0 == touch_sets(r.keys) - w0 && fk_set_of(r.keys, 95) + fk_set_of(r.keys, 96) == 0 && glow_keys_info(r.kb, GLOW_KEYS_IN_STEP),
       "the app's switch flipped fifty times in half a second: %d written, only that mode's switch, and the last word stands", touch_sets(r.keys) - w0); }
  /* the app stopped, then back: it is asked again what it has, and has what it was given */
  { const int w0 = touch_sets(r.keys), sy = r.keys->syncs, m0 = fk_set_of(r.keys, 20);
    run(&r, 5000, 0); run(&r, 4000, 1);
    OK(r.keys->syncs == sy + 1 && glow_keys_state(r.kb) == GLOW_KEYS_ON && K(20) == 0 && fk_set_of(r.keys, 20) == m0 + 1 && touch_sets(r.keys) == w0
       && glow_keys_found(r.kb, GLOW_LUMI_BENDS) == 1 && glow_keys_info(r.kb, GLOW_KEYS_IN_STEP),
       "the app stopped for 5 s and back: taken to the mode that shows AFTERGLOW's colours again, whose keys bend since the first link: no switch is written"); }
  OK(!r.keys->bad[0], "(nothing it must not get: %s)", r.keys->bad[0] ? r.keys->bad : "none");
  rig_close(&r);

  /* a keyboard that will not change a switch */
  { rig_t m; rig_open(&m, 0, 1, 38); fk_touch_17(m.keys); m.keys->fixed_touch = 1; glow_keys_attach(m.kb, m.now); until_keys(&m, GLOW_SHOWS_LIT, 6000); run(&m, 6000, 1);
    OK(fk_set_of(m.keys, 102) == 1 && touch_sets(m.keys) == 1 && m.keys->cfg[102] == 0 && glow_keys_has(m.kb, GLOW_LUMI_BENDS) == 0 && glow_keys_shows(m.kb) == GLOW_SHOWS_WAIT,
       "a keyboard that will not switch its keys' bend on: asked once, never again; the app can read that it is off, and sees it is not in step");
    rig_close(&m); }

  /* as the app wants them: as the keyboard has them; one on, the other off */
  { rig_t m; rig_open(&m, 0, 1, 38); fk_touch_17(m.keys); glow_keys_touch(m.kb, -1, -1); glow_keys_attach(m.kb, m.now); until_keys(&m, GLOW_SHOWS_LIT, 6000); run(&m, 500, 1);
    OK(touch_sets(m.keys) == 0 && m.keys->sets_n == 3 && glow_keys_found(m.kb, GLOW_LUMI_BENDS) == 0 && glow_keys_has(m.kb, GLOW_LUMI_BENDS) == 0 && glow_keys_info(m.kb, GLOW_KEYS_IN_STEP),
       "an app that wants them as the keyboard has them: none is written, and they can still be read");
    rig_close(&m); }
  { rig_t m; rig_open(&m, 0, 1, 38); fk_touch_17(m.keys); glow_keys_touch(m.kb, -1, 0); glow_keys_attach(m.kb, m.now); until_keys(&m, GLOW_SHOWS_LIT, 6000); run(&m, 500, 1);
    OK(touch_sets(m.keys) == 1 && m.keys->cfg[103] == 0 && m.keys->cfg[102] == 0 && glow_keys_found(m.kb, GLOW_LUMI_PRESS) == 1,
       "an app that wants no pressure and the bend as it is: the pressure is switched off, the bend not touched");
    rig_close(&m); }
  /* where AFTERGLOW takes it to another mode for its colours, that mode's switches are the ones */
  { rig_t m; rig_open(&m, 0, 1, 38); fk_touch_17(m.keys); m.keys->cfg[20] = 2; glow_keys_attach(m.kb, m.now); until_keys(&m, GLOW_SHOWS_LIT, 6000); run(&m, 500, 1);
    OK(m.keys->cfg[20] == 0 && m.keys->cfg[102] == 1 && touch_sets(m.keys) == 1 && m.keys->cfg[116] == 0 && m.keys->cfg[117] == 0,
       "found in its Rainbow mode (neither bend nor pressure): taken to the mode that shows a person's colours, whose bend is switched on; the Rainbow mode keeps its own");
    rig_close(&m); }
  /* with a light a key the mode is left where it is: its switches are the ones */
  { rig_t m; lights_open(&m); fk_touch_17(m.keys); m.keys->cfg[20] = 2; until_lights(&m, GLOW_LIGHTS_ON, 8000); run(&m, 800, 1);
    OK(glow_keys_info(m.kb, GLOW_KEYS_LIGHTS) == GLOW_LIGHTS_ON && m.keys->cfg[20] == 2 && m.keys->cfg[116] == 1 && m.keys->cfg[117] == 1 && m.keys->sets_n == 2 && m.keys->cfg[102] == 0
       && glow_keys_shows(m.kb) == GLOW_SHOWS_LIT && !m.keys->bad[0],
       "a light a key, found in its Rainbow mode: the mode stays, its bend and its pressure are switched on, and nothing else is written (%d settings)", m.keys->sets_n);
    rig_close(&m); }
  /* a keyboard that has no such switches; one whose sync tells everything */
  { rig_t m; rig_open(&m, 0, 1, 38); m.keys->no_touch = 1; glow_keys_attach(m.kb, m.now); until_keys(&m, GLOW_SHOWS_LIT, 9000); run(&m, 500, 1);
    OK(glow_keys_shows(m.kb) == GLOW_SHOWS_LIT && touch_sets(m.keys) == 0 && m.keys->sets_n == 3 && glow_keys_found(m.kb, GLOW_LUMI_BENDS) == GLOW_KEYS_UNKNOWN
       && glow_keys_has(m.kb, GLOW_LUMI_PRESS) == GLOW_KEYS_UNKNOWN && !m.keys->bad[0],
       "a keyboard that tells no such switch (asked twice round): on without them, none written (%.2f s)", (double)(m.now - 1000) / 1000.0);
    rig_close(&m); }
  { rig_t m; rig_open(&m, 0, 1, 38); fk_touch_17(m.keys); m.keys->long_sync = 1; glow_keys_attach(m.kb, m.now); until_keys(&m, GLOW_SHOWS_LIT, 6000); run(&m, 500, 1);
    OK(m.keys->asks == 4 && m.keys->sets_n == 4 && m.keys->cfg[102] == 1 && glow_keys_found(m.kb, GLOW_LUMI_BEND) == 48 && glow_keys_found(m.kb, GLOW_LUMI_MODE) == 0
       && glow_keys_found(m.kb, GLOW_LUMI_PRESS + 21) == 0 && glow_keys_has(m.kb, GLOW_LUMI_BRIGHTNESS) == 100 && glow_keys_shows(m.kb) == GLOW_SHOWS_LIT,
       "a sync that tells all thirty-two settings (as the real one's did a quarter of an hour later): nothing is asked for but what was written (%d questions)", m.keys->asks);
    rig_close(&m); }
}

/* ---- a light for every key: AFTERGLOW KEYS in a LUMI's memory --------------------------------------------------------- */
static void play(rig_t *r, int ms)                    /* time passes and the engine plays */
{
  static float a[480], b[480];
  for (int t = 0; t < ms; t += 10) { glow_render(r->g, a, b, 480, 0); run(r, 10, 1); }
}
static int until_lights(rig_t *r, int state, int ms) { for (int t = 0; t < ms && glow_keys_info(r->kb, GLOW_KEYS_LIGHTS) != state; t += 10) run(r, 10, 1); return glow_keys_info(r->kb, GLOW_KEYS_LIGHTS) == state; }
static int lit_keys(const fkeys *k) { int n = 0; for (int i = 0; i < 128; i++) n += fk_light(k, i, 0) != 0; return n; }
static int lights_open(rig_t *r)
{
  if (!rig_open(r, 0, 1, 38)) return 0;
  r->keys->program = KEYS; r->keys->program_n = KEYS_N;
  glow_keys_lights(r->kb, 1); glow_keys_attach(r->kb, r->now);
  return 1;
}
static void test_lights(void)
{
  rig_t r;
  if (!lights_open(&r)) { OK(0, "an engine for a keyboard's lights"); return; }
  const glow_names *q = glow_names_of(r.g);
  const uint32_t c0 = q->g_sound_col((int)glow_get(r.g, GS_SOUND, 0), 0) & 0xFFFFFFu;
  uint32_t c, d;
  until_lights(&r, GLOW_LIGHTS_ON, 8000); run(&r, 300, 1);
  OK(glow_keys_info(r.kb, GLOW_KEYS_LIGHTS) == GLOW_LIGHTS_ON && r.keys->running && glow_keys_info(r.kb, GLOW_KEYS_LIGHTS_VERSION) == 1 && glow_keys_shows(r.kb) == GLOW_SHOWS_LIT,
     "a light a key: AFTERGLOW KEYS is on it and answers (%.2f s from the link, %d packets, the longest message %d bytes)", (double)(r.now - 1000) / 1000.0, glow_keys_info(r.kb, GLOW_KEYS_PACKETS), r.keys->big);
  OK(r.keys->sets_n == 0 && K(22) == 15 && (uint32_t)K(34) == 0xFFDB1EF0u && glow_keys_found(r.kb, GLOW_LUMI_SCALE) == 15, "no setting was written: its own scale, colours and mode are as a person left them");
  { int right = 1; for (int n = 0; n < 128; n++) right &= (fk_rest(r.keys, n) != 0) == (q->g_in_scale(n) != 0) && (!q->g_is_root(n) || fk_rest(r.keys, n) == 0xFFFFFFu);
    OK(right && lit_keys(r.keys) == 0, "every note at rest: the scale's coloured, its root white, the others dark, nothing lit"); }
  { const int sent = glow_keys_info(r.kb, GLOW_KEYS_SENT); run(&r, 5000, 1);
    OK(glow_keys_info(r.kb, GLOW_KEYS_SENT) - sent <= 6 && r.keys->running, "nothing plays for 5 s: a ping a second and no more (%d messages), and it stays on", glow_keys_info(r.kb, GLOW_KEYS_SENT) - sent); }

  /* what sounds */
  glow_midi(r.g, GLOW_PORT_MIDI, 0, 0, 0x90, 60, 110); glow_midi(r.g, GLOW_PORT_MIDI, 0, 0, 0x90, 67, 110); play(&r, 200);
  OK(fk_light(r.keys, 60, &c) > 0 && fk_light(r.keys, 67, &d) > 0 && lit_keys(r.keys) == 2 && c == d && c != c0 && c != 0xFFFFFFu, "two notes held: their two keys lit (%d and %d of 7), in the sound's colour made paler (%06x)",
     fk_light(r.keys, 60, 0), fk_light(r.keys, 67, 0), (unsigned)c);
  { float pic[512]; int fresh = 0; for (int i = 0; i < 30; i++) { play(&r, 10); fresh += glow_snapshot(r.g, pic, 512); }
    OK(fresh >= 20 && (int)pic[1] == 2, "the screens still get every picture of what plays (%d in 0.3 s)", fresh); }
  glow_midi(r.g, GLOW_PORT_MIDI, 0, 0, 0x80, 60, 64); glow_midi(r.g, GLOW_PORT_MIDI, 0, 0, 0x80, 67, 64);
  { int least = 7, up = 0, was = fk_light(r.keys, 60, 0); for (int t = 0; t < 8000 && lit_keys(r.keys); t += 50) { play(&r, 50); const int l = fk_light(r.keys, 60, 0); up += l > was; was = l; if (l && l < least) least = l; }
    OK(lit_keys(r.keys) == 0 && up <= 1 && least <= 2, "let go: the light fades as the sound does, and is out"); }
  glow_set(r.g, GS_TR_OCT, 0, 1); glow_midi(r.g, GLOW_PORT_MIDI, 0, 0, 0x90, 60, 110); play(&r, 200);
  OK(fk_light(r.keys, 60, 0) > 0 && lit_keys(r.keys) == 1, "the track an octave up: the key that was pressed is the one lit, not the note it plays");
  glow_midi(r.g, GLOW_PORT_MIDI, 0, 0, 0x80, 60, 64); glow_set(r.g, GS_TR_OCT, 0, 0); play(&r, 6000);

  /* another track's notes under this one's; drums */
  glow_set(r.g, GS_SOUND, 1, 7);
  glow_post(r.g, GLOW_PORT_SCREEN, 0, PE_SELECT, 1, 0); glow_view(r.g, 1); play(&r, 50);
  glow_midi(r.g, GLOW_PORT_MIDI, 0, 0, 0x90, 64, 110); play(&r, 50);
  glow_post(r.g, GLOW_PORT_SCREEN, 0, PE_SELECT, 0, 0); glow_view(r.g, 0); play(&r, 100);
  { const uint32_t c1 = q->g_sound_col((int)glow_get(r.g, GS_SOUND, 1), 0) & 0xFFFFFFu, want0 = fk_colour(r.keys, 28), want1 = fk_colour(r.keys, 29);
    OK(fk_light(r.keys, 64, &c) > 0 && c == want1 && want1 != want0 && c1 != c0, "a note of track 2, seen from track 1: lit in track 2's colour (%06x)", (unsigned)c); }
  glow_midi(r.g, GLOW_PORT_MIDI, 0, 0, 0x80, 64, 64); play(&r, 6000);
  glow_set(r.g, GS_TR_OCT, 1, -1);                    /* (each track has its own octave: a voice's key is told by its own) */
  glow_post(r.g, GLOW_PORT_SCREEN, 0, PE_SELECT, 1, 0); glow_view(r.g, 1); play(&r, 50);
  glow_midi(r.g, GLOW_PORT_MIDI, 0, 0, 0x90, 64, 110); play(&r, 50);
  glow_post(r.g, GLOW_PORT_SCREEN, 0, PE_SELECT, 0, 0); glow_view(r.g, 0); play(&r, 100);
  OK(fk_light(r.keys, 64, &c) > 0 && c == fk_colour(r.keys, 29) && !fk_light(r.keys, 52, 0) && lit_keys(r.keys) == 1,
     "track 2 an octave down, seen from track 1: the key that was pressed is lit (%d of 7), not the note it plays (%d)", fk_light(r.keys, 64, 0), fk_light(r.keys, 52, 0));
  glow_set(r.g, GS_TR_OCT, 0, 1); play(&r, 100);
  OK(fk_light(r.keys, 64, 0) > 0 && !fk_light(r.keys, 52, 0) && !fk_light(r.keys, 40, 0) && lit_keys(r.keys) == 1, "and with track 1 an octave up as well: still that key");
  glow_midi(r.g, GLOW_PORT_MIDI, 0, 0, 0x80, 64, 64); glow_set(r.g, GS_TR_OCT, 0, 0); glow_set(r.g, GS_TR_OCT, 1, 0); play(&r, 6000);
  glow_view(r.g, 3); glow_post(r.g, GLOW_PORT_SCREEN, 0, PE_SELECT, 3, 0); play(&r, 300);
  { const int kit = (int)glow_get(r.g, GS_SOUND, 3); int right = q->g_sound_is_kit(kit);
    for (int n = 0; n < 128; n++) right &= fk_rest(r.keys, n) == (q->g_kit_col(kit, (n - 36) & 15) & 0xFFFFFFu);
    OK(right, "a kit: every key in the colour of the drum it plays"); }
  glow_midi(r.g, GLOW_PORT_MIDI, 0, 0, 0x90, 52, 120); play(&r, 40);
  OK(fk_light(r.keys, 36, 0) > 0 && fk_light(r.keys, 52, 0) > 0 && fk_light(r.keys, 68, 0) > 0 && !fk_light(r.keys, 53, 0), "a drum: each key that plays it is lit");
  glow_midi(r.g, GLOW_PORT_MIDI, 0, 0, 0x80, 52, 64);
  glow_view(r.g, 0); glow_post(r.g, GLOW_PORT_SCREEN, 0, PE_SELECT, 0, 0); play(&r, 3000);

  /* the wire's room: sixteen notes in and out ten times a second */
  { const uint32_t t0 = r.now; const int n0 = r.keys->frames_n, s0 = glow_keys_info(r.kb, GLOW_KEYS_SENT); (void)n0;
    for (int i = 0; i < 40; i++) { for (int k = 0; k < 8; k++) glow_midi(r.g, GLOW_PORT_MIDI, 0, 0, i & 1 ? 0x80 : 0x90, 48 + 3 * k, 100); play(&r, 50); }
    const int sent = glow_keys_info(r.kb, GLOW_KEYS_SENT) - s0; const double s = (double)(r.now - t0) / 1000.0;
    OK(sent / s <= 41.0 && glow_keys_info(r.kb, GLOW_KEYS_RESENDS) == 0, "eight notes on and off ten times a second: %.0f messages a second at most forty", sent / s); }
  play(&r, 8000);

  /* the app away and back; let go */
  run(&r, 6000, 0);
  OK(!r.keys->running && !r.keys->api, "the app stopped for 6 s: the keyboard runs ROLI's program again by itself");
  until_lights(&r, GLOW_LIGHTS_API, 6000); until_lights(&r, GLOW_LIGHTS_ON, 8000); run(&r, 300, 1);
  OK(glow_keys_info(r.kb, GLOW_KEYS_LIGHTS) == GLOW_LIGHTS_ON && r.keys->running && r.keys->sets_n == 0, "and back: our lights again, still no setting written");
  glow_keys_lights(r.kb, 0); run(&r, 2500, 1);
  OK(!r.keys->api && glow_keys_info(r.kb, GLOW_KEYS_LIGHTS) == GLOW_LIGHTS_NO && K(22) == 1 && (uint32_t)K(34) == (0xFF000000u | c0) && glow_keys_shows(r.kb) == GLOW_SHOWS_LIT,
     "turned off: it runs ROLI's program, lit through its settings as before");
  OK(!r.keys->bad[0], "(nothing it must not get: %s)", r.keys->bad[0] ? r.keys->bad : "none");
  rig_close(&r);

  /* a lossy way; one that acknowledges nothing; a program that never answers; an old firmware; one that starts anew */
  { rig_t m; lights_open(&m); m.keys->lose = 3; until_lights(&m, GLOW_LIGHTS_ON, 20000); run(&m, 1000, 1);
    int right = 1; for (int n = 0; n < 128; n++) right &= (fk_rest(m.keys, n) != 0) == (q->g_in_scale(n) != 0);
    OK(glow_keys_info(m.kb, GLOW_KEYS_LIGHTS) == GLOW_LIGHTS_ON && right && glow_keys_info(m.kb, GLOW_KEYS_RESENDS) > 0 && !m.keys->bad[0], "every third packet lost: sent again (%d), and all of it arrives", glow_keys_info(m.kb, GLOW_KEYS_RESENDS));
    rig_close(&m); }
  { rig_t m; lights_open(&m); m.keys->no_ack = 1; until_lights(&m, GLOW_LIGHTS_FAIL, 30000); run(&m, 3000, 1);
    OK(glow_keys_info(m.kb, GLOW_KEYS_LIGHTS) == GLOW_LIGHTS_FAIL && !m.keys->api && m.keys->cfg[22] == 1 && glow_keys_shows(m.kb) == GLOW_SHOWS_LIT && !m.keys->bad[0], "one that takes no program: given up, let go, and lit through its settings");
    rig_close(&m); }
  { rig_t m; lights_open(&m); m.keys->no_pong = 1; until_lights(&m, GLOW_LIGHTS_FAIL, 30000); run(&m, 3000, 1);
    OK(glow_keys_info(m.kb, GLOW_KEYS_LIGHTS) == GLOW_LIGHTS_FAIL && !m.keys->api && m.keys->cfg[22] == 1 && glow_keys_shows(m.kb) == GLOW_SHOWS_LIT, "a program that never answers: the same");
    rig_close(&m); }
  { static const char *const OLD[] = { "1.2.9", "0.9.9", "1.3.0", "1.10.2", "2.0.0" }; static const int TAKES[] = { 0, 0, 1, 1, 1 }; int right = 1;
    for (int i = 0; i < 5; i++) { rig_t m; lights_open(&m); m.keys->version = OLD[i]; run(&m, 6000, 1);
      right &= (m.keys->begins > 0) == TAKES[i] && (glow_keys_info(m.kb, GLOW_KEYS_LIGHTS) == GLOW_LIGHTS_ON) == TAKES[i] && (TAKES[i] || (m.keys->cfg[22] == 1 && !m.keys->bad[0])); rig_close(&m); }
    OK(right, "firmware before 1.3.0 is given no program and lit through its settings; 1.3.0, 1.10.2 and 2.0.0 take it"); }
  { rig_t m; lights_open(&m); until_lights(&m, GLOW_LIGHTS_ON, 8000); m.keys->silent = 1; run(&m, 3000, 1);
    m.keys->silent = 0; m.keys->api = 0; m.keys->running = 0; memset(m.keys->mem, 0, sizeof m.keys->mem); m.keys->last_packet = 0;
    run(&m, 12000, 1);
    OK(glow_keys_info(m.kb, GLOW_KEYS_LIGHTS) == GLOW_LIGHTS_ON && m.keys->running, "the keyboard started anew with our lights on it: they are put back");
    rig_close(&m); }
}

/* ---- both at once ---------------------------------------------------------------------------------------------------- */
/* ROLI's own word of a finger. A block in API mode tells of every touch in its packets (ROLI's protocol: 0x10 to 0x15;
   a button of its own is 0x20 and 0x21), and by ROLI's own reader a packet is a run of messages read to its end. So
   what stands behind such a word (a packet acknowledged, a setting told, a program's answer, the side button) is as
   much ours as what stands alone. Here the word leads every packet but the list of blocks: the worst a block could do.
   Whether a real one packs them so is not known: no log of ours has a finger on a pad. */
static void test_fingers(void)
{
  static const int PAD_KIND[2] = { 0x11, 0x14 }, KEY_KIND[3] = { 0x10, 0x13, 0x20 };
  for (int v = 0; v < 2; v++) {
    rig_t r;
    if (!rig_open(&r, 1, 0, 0)) { OK(0, "an engine for a Lightpad with a finger on it"); return; }
    r.pad->finger = PAD_KIND[v];
    glow_pad_attach(r.lp, r.now);
    const int on = until_pad(&r, GLOW_PAD_ON, 8000);
    run(&r, 300, 1);
    OK(on && glow_pad_info(r.lp, GPAD_RESENDS) == 0 && !r.pad->bad[0] && same(&r) && C(20) == 5 && C(2) == 1,
       "a finger on the pad all the while (ROLI's word of it, 0x%02X, first in every packet): its settings are read, the program is in it and answers, the screen is on it, no packet goes twice (%d)",
       PAD_KIND[v], glow_pad_info(r.lp, GPAD_RESENDS));
    press(&r);
    OK(r.sides == 1 && r.sel == 1, "and the side button is heard behind it");
    run(&r, 300, 1);
    OK(same(&r) && glow_pad_info(r.lp, GPAD_RESENDS) == 0, "and the next track's grid is on the pad, sent once");
    rig_close(&r);
  }
  for (int v = 0; v < 3; v++) {
    rig_t r;
    if (!lights_open(&r)) { OK(0, "an engine for a keyboard with a key held"); return; }
    r.keys->finger = KEY_KIND[v];
    fk_touch_17(r.keys);
    const int on = until_lights(&r, GLOW_LIGHTS_ON, 8000);
    run(&r, 600, 1);
    OK(on && glow_keys_state(r.kb) == GLOW_KEYS_ON && r.keys->running && glow_keys_info(r.kb, GLOW_KEYS_RESENDS) == 0 && !r.keys->bad[0],
       "a key held on the keyboard all the while (0x%02X first in every packet): it is read, AFTERGLOW KEYS is in it and answers, no packet goes twice (%d)",
       KEY_KIND[v], glow_keys_info(r.kb, GLOW_KEYS_RESENDS));
    OK(glow_keys_found(r.kb, GLOW_LUMI_BENDS) == 0 && glow_keys_has(r.kb, GLOW_LUMI_BENDS) == 1 && r.keys->cfg[GLOW_LUMI_BENDS] == 1,
       "and its mode's switch for the keys' bend was read behind it, written and read back");
    rig_close(&r);
  }
}
static void test_both(void)
{
  rig_t r;
  if (!rig_open(&r, 1, 1, 38)) { OK(0, "an engine for both"); return; }
  const glow_names *q = glow_names_of(r.g);
  glow_pad_attach(r.lp, r.now); glow_keys_attach(r.kb, r.now);
  until_pad(&r, GLOW_PAD_ON, 8000); until_keys(&r, GLOW_SHOWS_LIT, 6000); run(&r, 300, 1);
  OK(glow_pad_shows(r.lp) == GLOW_SHOWS_LIT && glow_keys_shows(r.kb) == GLOW_SHOWS_LIT && same(&r) && K(22) == 1,
     "a Lightpad and a LUMI on one engine: both lit, the pad with the grid, the keys in C minor");
  press(&r); run(&r, 800, 1);
  { const int s1 = (int)glow_get(r.g, GS_SOUND, 1);
    OK(r.sel == 1 && same(&r) && (uint32_t)K(34) == (0xFF000000u | (q->g_sound_col(s1, 0) & 0xFFFFFFu)), "the pad's side button: the next track on the pad, and the keys take its sound's colour"); }
  glow_set(r.g, GS_KEY, 0, 4); glow_set(r.g, GS_SCALE, 0, 0); run(&r, 800, 1);
  OK(C(5) == 4 && C(22) == 0 && K(27) == 4 && K(22) == 0 && same(&r), "KEY E, MAJOR: both follow, each by its own setting (the pad's 5, the keyboard's 27)");
  OK(K(5) == 0 && K(4) == 0 && K(20) == 0 && !r.pad->has[27] && !r.pad->has[34] && !r.pad->has[35] && C(20) == 5,
     "the keyboard's transpose, octave and mode are untouched; the pad never got a key colour");
  OK(!r.pad->bad[0] && !r.keys->bad[0], "neither got anything of the other's (pad: %s; keys: %s)", r.pad->bad[0] ? r.pad->bad : "none", r.keys->bad[0] ? r.keys->bad : "none");
  { glow_stats st; static float l[4800], rr[4800];
    glow_render(r.g, l, rr, 4800, 0); glow_stats_read(r.g, &st);
    OK(glow_idle(r.g) && st.dropped == 0 && st.events >= 5, "what the links told the engine that plays reached it (%llu events)", (unsigned long long)st.events); }
  rig_close(&r);
}

/* ---- a pad that goes silent with our grid on it, and comes back ------------------------------------------------------ */
static void test_silent(void)
{
  rig_t r; rig_open(&r, 1, 0, 0); glow_pad_attach(r.lp, r.now); until_pad(&r, GLOW_PAD_ON, 8000); run(&r, 300, 1);
  fp_let_go(r.pad); memset(r.pad->mem, 0, sizeof r.pad->mem); r.pad->silent = 1;       /* it started anew: its memory is empty */
  run(&r, 7000, 1);
  OK(glow_pad_state(r.lp) != GLOW_PAD_ON && glow_pad_shows(r.lp) != GLOW_SHOWS_LIT, "a pad that starts anew with its port still there: seven silent seconds, and it is no longer taken for lit");
  run(&r, 20000, 1);
  OK(glow_pad_shows(r.lp) == GLOW_SHOWS_PLAYS, "silent on: given up");
  r.pad->silent = 0; fp_ack(r.pad, 0);
  until_pad(&r, GLOW_PAD_ON, 12000); run(&r, 300, 1);
  OK(glow_pad_shows(r.lp) == GLOW_SHOWS_LIT && r.pad->running && same(&r) && !r.pad->bad[0], "heard again, it is set up again and has the grid");
  rig_close(&r);
}

/* ---- what is on a cable ---------------------------------------------------------------------------------------------- */
typedef struct { glow_cable *c; fchain f; glow_sx *in; int sided; } crig_t;
static void crun(rig_t *r, crig_t **cs, int n, int ms)
{
  uint8_t m[GLOW_SX_MAX]; int k;
  for (int t = 0; t < ms; t += 10) {
    r->now += 10;
    for (int i = 0; i < n; i++) {
      crig_t *x = cs[i]; outq_t *q[4] = { &x->f.out, x->f.pad ? &x->f.pad->out : 0, x->f.keys ? &x->f.keys->out : 0, x->f.pad2 ? &x->f.pad2->out : 0 };
      if (x->f.pad) fp_at(x->f.pad, r->now);
      if (x->f.pad2) fp_at(x->f.pad2, r->now);
      for (int j = 0; j < 4; j++) if (q[j]) { for (int a = 0; a < q[j]->n; a++) carry(x->in, q[j]->m[a], q[j]->len[a]); q[j]->n = 0; }
      while ((k = glow_sx_take(x->in, m, sizeof m)) > 0) glow_cable_rx(x->c, m, k, r->now);
      for (int a = 0; a < 8 && (k = glow_cable_next(x->c, r->now, m, sizeof m)) > 0; a++) fc_receive(&x->f, m, k, r->now);
      const int f = glow_cable_tick(x->c, r->now, 4);
      if (f & GLOW_PAD_SIDE) { r->sides++; x->sided |= glow_cable_sided(x->c); if (!r->staged) { r->sel = (r->sel + 1) % 4; glow_view(r->g, r->sel); } }
      if (f & GLOW_PAD_CHANGED) r->changes++;
    }
  }
}
static int pad_lit(const crig_t *x) { glow_pad *p = glow_cable_pad(x->c); return p && glow_pad_shows(p) == GLOW_SHOWS_LIT; }
static int keys_lit(const crig_t *x) { glow_keys *k = glow_cable_keys(x->c); return k && glow_keys_shows(k) == GLOW_SHOWS_LIT; }
static void cable_open(rig_t *r, crig_t *x, int src, int named, fpad *p, fkeys *k)
{
  memset(x, 0, sizeof *x);
  x->c = glow_cable_new(r->g, r->lp, src, named); x->in = glow_sx_new(); x->f.pad = p; x->f.keys = k;
  glow_cable_attach(x->c, r->now);
}
static void cable_close(crig_t *x) { glow_cable_free(x->c); glow_sx_free(x->in); }
static float fingers(glow *g) { static float s[1024], l[4800], rr[4800]; glow_render(g, l, rr, 4800, 0); while (glow_snapshot(g, s, 1024)) { } return s[3]; }
static void test_cable(void)
{
  rig_t r; crig_t a, b; crig_t *one[1] = { &a }, *two[2] = { &a, &b };
  if (!rig_open(&r, 1, 1, 38)) { OK(0, "an engine for a cable"); return; }
  /* a LUMI on the cable, a Lightpad snapped onto it */
  cable_open(&r, &a, 2, GLOW_CABLE_LUMI, r.pad, r.keys); a.f.keys_first = 1; r.pad->index = 11;
  crun(&r, one, 1, 12000);
  OK(glow_cable_blocks(a.c) == 2 && pad_lit(&a) && keys_lit(&a), "a LUMI on the cable with a Lightpad snapped onto it: both lit through one port");
  OK(r.pad->running && same(&r) && K(22) == 1 && K(20) == 0 && !r.pad->bad[0] && !r.keys->bad[0] && !a.f.wrong,
     "each got its own, by its own number, and nothing of the other's (pad: %s; keys: %s)", r.pad->bad[0] ? r.pad->bad : "none", r.keys->bad[0] ? r.keys->bad : "none");
  { glow_block k; OK(glow_cable_block(a.c, 1, &k) && k.kind == GLOW_BLOCK_LIGHTPAD && k.index == 11 && k.battery == 20 && !strcmp(k.serial, "LPMTESTPAD000001") && !glow_cable_block(a.c, 2, &k), "the app can say which: the Lightpad's serial and its battery"); }
  { const int sides = r.sides; fk_mode_button(r.keys); crun(&r, one, 1, 1500); fk_mode_button(r.keys); crun(&r, one, 1, 1500);
    OK(r.sides == sides && r.sel == 0, "the LUMI's own mode button (its setting 20, the number of the pad's grid) is not the pad's side button");
    fp_press(r.pad, 1); crun(&r, one, 1, 80); fp_press(r.pad, 0); crun(&r, one, 1, 600);
    OK(r.sides == sides + 1 && same(&r), "the pad's is: the next track"); }
  /* the pad taken off with a finger down, then snapped on again */
  glow_midi_from(r.g, GLOW_PORT_MIDI, 2, 0, 0, 0x91, 60, 100);
  const float down = fingers(r.g);
  { const int before = r.keys->sets_n;
    a.f.pad = 0; fc_topology(&a.f, r.now); crun(&r, one, 1, 300);
    OK(!glow_cable_pad(a.c) && glow_pad_shows(r.lp) == GLOW_SHOWS_NOTHING && keys_lit(&a) && down == 1.0f && fingers(r.g) == 0.0f, "the pad taken off with a finger down: it is gone at once, its note lets go, the LUMI stays lit");
    fp_let_go(r.pad); memset(r.pad->mem, 0, sizeof r.pad->mem); a.f.pad = r.pad; r.pad->index = 12; fc_topology(&a.f, r.now); crun(&r, one, 1, 9000);
    OK(pad_lit(&a) && same(&r) && keys_lit(&a) && r.keys->sets_n == before && !a.f.wrong, "and snapped on again, with another number: the grid is on it again, nothing written to the LUMI"); }
  { const int asked = a.f.asked; crun(&r, one, 1, 61000); OK(a.f.asked - asked == 2 && pad_lit(&a), "a minute on, what is there was asked twice"); }
  /* how full each block is, through a long session: what it tells when asked again is what the app reads */
  { glow_keys *kb = glow_cable_keys(a.c); glow_block k; int pad_now = -1;
    const int full = kb && glow_keys_info(kb, GLOW_KEYS_BATTERY) == 31 && glow_keys_info(kb, GLOW_KEYS_CHARGING) == 1;
    const int sets = r.keys->sets_n, syncs = r.keys->syncs, packets = r.pad->packets, changes = r.changes;
    r.keys->drained = 9; r.pad->drained = 6; crun(&r, one, 1, 31000);
    for (int i = 0; glow_cable_block(a.c, i, &k); i++) if (k.kind == GLOW_BLOCK_LIGHTPAD) pad_now = k.battery;
    OK(full && glow_keys_info(kb, GLOW_KEYS_BATTERY) == 22 && glow_keys_info(kb, GLOW_KEYS_CHARGING) == 0 && pad_now == 14 && r.changes > changes,
       "half a minute on, played down and off the charger: the app is told, and reads each block's battery as it is now (the LUMI's %d of 31, the pad's %d)", glow_keys_info(kb, GLOW_KEYS_BATTERY), pad_now);
    OK(pad_lit(&a) && keys_lit(&a) && same(&r) && r.keys->sets_n == sets && r.keys->syncs == syncs && r.pad->packets == packets && !r.keys->bad[0] && !r.pad->bad[0],
       "and nothing else moved for it: no setting written, nothing read or loaded again"); }
  glow_cable_detach(a.c, r.now);
  OK(!glow_cable_pad(a.c) && !glow_cable_keys(a.c) && glow_cable_blocks(a.c) == 0, "unplugged: nothing there");
  cable_close(&a); rig_close(&r);

  /* a pad that takes no program tells its side button by its setting 20; a pad that goes silent beside a LUMI that talks on */
  rig_open(&r, 1, 1, 38); cable_open(&r, &a, 2, GLOW_CABLE_LUMI, r.pad, r.keys); a.f.keys_first = 1; r.pad->index = 11; r.pad->no_ack = 1;
  crun(&r, one, 1, 14000);
  { const int plays = glow_cable_pad(a.c) && glow_pad_shows(r.lp) == GLOW_SHOWS_PLAYS;
    fk_mode_button(r.keys); crun(&r, one, 1, 1500);
    OK(plays && r.sides == 0, "a snapped pad that takes no program: the LUMI's mode button is still not its side button");
    fp_press(r.pad, 1); crun(&r, one, 1, 1000); OK(r.sides == 1, "its own still is"); }
  cable_close(&a); rig_close(&r);
  rig_open(&r, 1, 1, 38); cable_open(&r, &a, 2, GLOW_CABLE_LUMI, r.pad, r.keys); a.f.keys_first = 1; r.pad->index = 11;
  crun(&r, one, 1, 12000); r.pad->silent = 1;
  for (int i = 0; i < 80; i++) { fk_mode_button(r.keys); crun(&r, one, 1, 100); }
  OK(keys_lit(&a) && !pad_lit(&a), "a snapped pad gone silent is noticed, though the LUMI on the same cable talks on");
  cable_close(&a); rig_close(&r);

  /* the other way round, and the LUMI taken off */
  rig_open(&r, 1, 1, 38); cable_open(&r, &a, 2, GLOW_CABLE_LIGHTPAD, r.pad, r.keys);
  crun(&r, one, 1, 12000);
  OK(pad_lit(&a) && keys_lit(&a) && same(&r) && !r.pad->bad[0] && !r.keys->bad[0], "a Lightpad on the cable with a LUMI snapped onto it: both lit");
  { const int packets = r.pad->packets; a.f.keys = 0; fc_topology(&a.f, r.now); crun(&r, one, 1, 1000);
    OK(!glow_cable_keys(a.c) && pad_lit(&a) && r.pad->packets == packets, "the LUMI taken off: the pad stays as it is, nothing is loaded again"); }
  cable_close(&a); rig_close(&r);

  /* a Lightpad a person gave a name of their own; a port that never tells; a Seaboard */
  rig_open(&r, 1, 0, 0); cable_open(&r, &a, 2, GLOW_CABLE_ROLI, r.pad, 0);
  crun(&r, one, 1, 9000);
  OK(pad_lit(&a) && same(&r) && !r.pad->bad[0], "a Lightpad whose name does not say so is known by its serial, and lit");
  cable_close(&a); rig_close(&r);
  rig_open(&r, 1, 0, 0); cable_open(&r, &a, 2, GLOW_CABLE_LIGHTPAD, r.pad, 0); a.f.no_topology = 1;
  crun(&r, one, 1, 12000);
  OK(pad_lit(&a) && a.f.asked == 4, "a port named Lightpad that never tells what is on it: asked four times, lit by its name");
  cable_close(&a); rig_close(&r);
  rig_open(&r, 1, 0, 0); cable_open(&r, &a, 2, GLOW_CABLE_ROLI, 0, 0); a.f.seaboard = 1;
  crun(&r, one, 1, 5000);
  { glow_block k; OK(glow_cable_block(a.c, 0, &k) && k.kind == GLOW_BLOCK_SEABOARD && !glow_cable_pad(a.c) && !glow_cable_keys(a.c) && a.f.asked == 1 && !a.f.wrong, "a Seaboard Block: asked what it is, then left alone"); }
  cable_close(&a); rig_close(&r);

  /* two Lightpads, a cable each: one is driven; when it goes, the other is */
  rig_open(&r, 1, 0, 0); { fpad *second = (fpad *)malloc(sizeof *second); fp_init(second, PROGRAM, PROGRAM_N);
    cable_open(&r, &a, 2, GLOW_CABLE_LIGHTPAD, r.pad, 0); cable_open(&r, &b, 3, GLOW_CABLE_LIGHTPAD, second, 0);
    crun(&r, two, 2, 9000);
    OK(pad_lit(&a) && !glow_cable_pad(b.c) && second->sets_n == 0, "two Lightpads: the first has the grid, the second keeps its own");
    glow_cable_detach(a.c, r.now); crun(&r, two, 2, 9000);
    OK(pad_lit(&b) && second->running && !second->bad[0], "the first unplugged: the second gets it");
    cable_close(&a); cable_close(&b); free(second); }
  rig_close(&r);
}

/* ---- a stage: a Lightpad either side of a keyboard, each with a track of its own ------------------------------------ */
/* the words a pad should hold for the grid of the track a view shows */
static int holds(const glow *g, int view, const fpad *p, int *side)
{
  uint32_t fill[25], w[25] = { 0 }; int kit;
  const int n = glow_grid_at(g, view, fill, &kit);
  for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) w[(n - 1 - y) * n + x] = 0x80000000u | fill[y * n + x];
  if (side) *side = n;
  for (int i = 0; i < 25; i++) if (fp_word(p, i) != w[i]) return 0;
  return 1;
}
static int lit_at(const crig_t *x, int place) { glow_pad *p = glow_cable_pad_at(x->c, place); return p && glow_pad_shows(p) == GLOW_SHOWS_LIT; }
static int place_of(const crig_t *x, const char *serial)   /* the cable's place that drives the Lightpad of this serial, -1 none */
{
  for (int i = 0; i < GLOW_CABLE_PADS; i++) if (glow_cable_pad_at(x->c, i) && !strcmp(glow_cable_pad_serial(x->c, i), serial)) return i;
  return -1;
}
static int block_of(const crig_t *x, const char *serial)
{
  glow_block b;
  for (int i = 0; glow_cable_block(x->c, i, &b); i++) if (!strcmp(b.serial, serial)) return i;
  return -1;
}
/* How far the engine that plays takes a finger's slide of 28 steps from where it landed: half way when it was told that
   a pad measures its slide so (GS_SLIDE_REL), further when it was not. The engine does not tell the setting back; the
   picture of what plays shows what it made of it. */
static float slide_heard(glow *g)
{
  static float s[1024], l[4800], rr[4800]; float slide = -9.0f;
  glow_midi_from(g, GLOW_PORT_MIDI, 9, 0, 1, 0xB1, 74, 64); glow_midi_from(g, GLOW_PORT_MIDI, 9, 0, 1, 0x91, 60, 100);
  glow_midi_from(g, GLOW_PORT_MIDI, 9, 0, 1, 0xB1, 74, 92);
  glow_render(g, l, rr, 4800, 0); while (glow_snapshot(g, s, 1024)) { }
  for (int v = 0, n = (int)glow_get(g, GS_N_VOICES, 0); v < n; v++) { const float *p = s + 16 + v * 8; if ((int)p[1] == 60 && p[5] > 0.0f) slide = p[4]; }
  glow_midi_from(g, GLOW_PORT_MIDI, 9, 0, 1, 0x81, 60, 0);
  glow_render(g, l, rr, 4800, 0);
  return slide;
}
static void test_stage(void)
{
  static const char LEFT[] = "LPMTESTPAD000001", RIGHT[] = "LPMTESTPAD000002";
  glow_config cfg = { 48000.0f, 0, 0 };
  rig_t r; crig_t a, b; crig_t *two[2] = { &a, &b }, *one[1] = { &a };
  fpad *left = (fpad *)malloc(sizeof *left), *right = (fpad *)malloc(sizeof *right);
  fkeys *keys = (fkeys *)malloc(sizeof *keys);
  memset(&r, 0, sizeof r); r.now = 1000; r.staged = 1;
  r.g = glow_open_views(&cfg, 3);
  if (!r.g || !left || !right || !keys) { OK(0, "an engine of three views for a stage"); return; }
  const glow_names *q = glow_names_of(r.g);
  glow_pad *d1 = glow_pad_new_at(r.g, 1), *d2 = glow_pad_new_at(r.g, 2);
  OK(d1 && d2 && glow_pad_view(d1) == 1 && glow_pad_view(d2) == 2 && glow_pad_new_at(r.g, 3) == 0 && glow_pad_new_at(r.g, -1) == 0,
     "a Lightpad's driver in the second view and one in the third; none in a view the engine has not");
  if (!d1 || !d2) return;

  /* two Lightpads, a cable each: both are driven, each shows the track its own view shows */
  fp_init(left, PROGRAM, PROGRAM_N); fp_init(right, PROGRAM, PROGRAM_N); strcpy(right->serial, RIGHT);
  memset(&a, 0, sizeof a); a.c = glow_cable_new(r.g, d1, 2, GLOW_CABLE_LIGHTPAD); glow_cable_more(a.c, d2); a.in = glow_sx_new(); a.f.pad = left;
  memset(&b, 0, sizeof b); b.c = glow_cable_new(r.g, d1, 3, GLOW_CABLE_LIGHTPAD); glow_cable_more(b.c, d2); b.in = glow_sx_new(); b.f.pad = right;
  glow_set(r.g, GS_SOUND, 0, 0); glow_set(r.g, GS_SOUND, 1, 5);
  glow_view_at(r.g, 1, 3); glow_view_at(r.g, 2, 1);             /* the left pad the kit, the right pad the second track */
  glow_cable_attach(a.c, r.now); glow_cable_attach(b.c, r.now);
  crun(&r, two, 2, 14000);
  { int na = 0, nb = 0;
    const int pa = place_of(&a, LEFT), pb = place_of(&b, RIGHT);
    OK(pa >= 0 && pb >= 0 && lit_at(&a, pa) && lit_at(&b, pb) && left->running && right->running, "two Lightpads, a cable each, a driver each: both lit");
    OK(pa >= 0 && pb >= 0 && glow_pad_view(glow_cable_pad_at(a.c, pa)) == 1 && glow_pad_view(glow_cable_pad_at(b.c, pb)) == 2, "each has a view of its own, and the app can say whose by its serial");
    OK(holds(r.g, 1, left, &na) && holds(r.g, 2, right, &nb) && na == 4 && nb == 5 && left->cfg[20] == 4 && right->cfg[20] == 5,
       "the left one holds the kit's 4 x 4 and the right one the second track's 5 x 5, at once, while the screen shows the first track");
    OK(!holds(r.g, 0, left, 0) && !holds(r.g, 0, right, 0) && !left->bad[0] && !right->bad[0], "neither holds the screen's own grid, and neither got anything it must not (%s%s)", left->bad, right->bad); }
  { /* any track's grid for a screen that shows them all at once: as its view has it, and the screen's own view is where it was */
    uint32_t want[25], got[25], scr0[25], scr1[25]; int32_t note[25]; int kw = 0, kg = 0, same = 1, drums = 1, tuned = 1;
    const int ns = glow_grid(r.g, scr0, &kw);
    const int nk = glow_grid_at(r.g, 1, want, &kw), gk = glow_grid_of(r.g, 3, got, note, &kg);
    same = same && nk == 4 && gk == 4 && kw == 1 && kg == 1 && !memcmp(want, got, 16 * sizeof want[0]);
    for (int i = 0; i < 16; i++) drums = drums && note[i] == 36 + i;
    const int nm = glow_grid_at(r.g, 2, want, &kw), gm = glow_grid_of(r.g, 1, got, note, &kg);
    same = same && nm == 5 && gm == 5 && kw == 0 && kg == 0 && !memcmp(want, got, 25 * sizeof want[0]);
    glow_view(r.g, 1);
    for (int y = 0; y < 5; y++) for (int x = 0; x < 5; x++) tuned = tuned && note[y * 5 + x] == q->g_grid_note(1, x, y);
    tuned = tuned && q->g_is_root(note[0]) && got[0] == GLOW_GRID_ROOT;
    glow_view(r.g, 0);
    const int back = glow_grid_of(r.g, 0, got, 0, &kg) == ns && glow_grid(r.g, scr1, &kw) == ns && !memcmp(scr0, scr1, (size_t)(ns * ns) * sizeof scr0[0]) && !memcmp(scr0, got, (size_t)(ns * ns) * sizeof scr0[0]);
    OK(same && drums && tuned && back, "any track's grid can be read while the screen shows another: the kit's (its drums from note 36), the second track's (its notes, the root white), and the screen's own is where it was (%d %d %d %d)", same, drums, tuned, back); }
  { const uint32_t was = fp_word(right, 0);
    glow_view(r.g, 2); glow_set(r.g, GS_SOUND, 1, 7); crun(&r, two, 2, 600);
    OK(holds(r.g, 2, right, 0) && fp_word(right, 0) != was && holds(r.g, 1, left, 0), "another sound on the right pad's track: its colours follow, the left pad's stay; what the screen shows moves neither"); }
  { int moved = 0;
    glow_view_at(r.g, 1, 0); crun(&r, two, 2, 1500);
    OK(holds(r.g, 1, left, &moved) && moved == 5 && left->cfg[20] == 5, "the left pad given the first track: it has that grid, a 5 x 5 now");
    glow_view_at(r.g, 1, 3); crun(&r, two, 2, 1500); }
  { /* the two change places, at once and after the app stood still for longer than it waits before it links a pad anew */
    glow_view_at(r.g, 1, 1); glow_view_at(r.g, 2, 3); crun(&r, two, 2, 500);
    const int at_once = holds(r.g, 1, left, 0) && holds(r.g, 2, right, 0) && left->cfg[20] == 5 && right->cfg[20] == 4;
    r.now += 3500; glow_view_at(r.g, 1, 3); glow_view_at(r.g, 2, 1); crun(&r, two, 2, 5000);
    OK(at_once && holds(r.g, 1, left, 0) && holds(r.g, 2, right, 0) && left->cfg[20] == 4 && right->cfg[20] == 5 && !left->bad[0] && !right->bad[0],
       "the two change places: each has the other's grid within half a second, and within five when the app had stood still for 3.5 s"); }
  { a.sided = b.sided = 0; r.sides = 0;
    fp_press(right, 1); crun(&r, two, 2, 80); fp_press(right, 0); crun(&r, two, 2, 600);
    OK(r.sides == 1 && !a.sided && b.sided == 1 << place_of(&b, RIGHT), "the right pad's side button is the right pad's: the app is told whose it was"); }
  { const float both = slide_heard(r.g);
    OK(glow_pad_info(d1, GLOW_PAD_TOLD_SLIDE) == 1 && glow_pad_info(d2, GLOW_PAD_TOLD_SLIDE) == 1 && both > 0.45f && both < 0.55f,
       "both set up: the engine that plays reads a pad's slide from where the finger landed (28 steps: %.2f of the way)", (double)both);
    glow_cable_detach(a.c, r.now); crun(&r, two, 2, 300);
    const float one_left = slide_heard(r.g);
    OK(one_left == both && lit_at(&b, place_of(&b, RIGHT)), "one unplugged: it still does, for the other (%.2f)", (double)one_left);
    glow_cable_detach(b.c, r.now); crun(&r, two, 2, 300);
    const float none = slide_heard(r.g);
    OK(none > 0.7f && none < 0.85f, "both unplugged: it reads a slide as any other surface's again (%.2f)", (double)none); }
  glow_cable_free(a.c); glow_cable_free(b.c); glow_sx_free(a.in); glow_sx_free(b.in);

  /* all three snapped together: the keyboard on the cable, a Lightpad on its left edge and one on its right */
  fp_init(left, PROGRAM, PROGRAM_N); fp_init(right, PROGRAM, PROGRAM_N); strcpy(right->serial, RIGHT); fk_init(keys, 38);
  left->index = 11; right->index = 12;
  memset(&a, 0, sizeof a); a.c = glow_cable_new(r.g, d1, 2, GLOW_CABLE_LUMI); glow_cable_more(a.c, d2); a.in = glow_sx_new();
  a.f.pad = left; a.f.pad2 = right; a.f.keys = keys; a.f.keys_first = 1; a.f.pad_side = -1; a.f.pad2_side = 1;
  glow_view(r.g, 0); glow_cable_keys_track(a.c, 1);
  glow_cable_attach(a.c, r.now);
  crun(&r, one, 1, 20000);
  { const int pl = place_of(&a, LEFT), pr = place_of(&a, RIGHT);
    OK(glow_cable_blocks(a.c) == 3 && pl >= 0 && pr >= 0 && pl != pr && lit_at(&a, pl) && lit_at(&a, pr) && keys_lit(&a),
       "a keyboard with a Lightpad snapped on either side, one cable: all three lit");
    OK(left->running && right->running && !left->bad[0] && !right->bad[0] && !keys->bad[0] && !a.f.wrong,
       "each got its own, by its own number, and nothing of another's (left: %s; right: %s; keys: %s)", left->bad[0] ? left->bad : "none", right->bad[0] ? right->bad : "none", keys->bad[0] ? keys->bad : "none");
    OK(glow_cable_side(a.c, block_of(&a, LEFT)) == -1 && glow_cable_side(a.c, block_of(&a, RIGHT)) == 1 && glow_cable_side(a.c, block_of(&a, keys->serial)) == 0 && glow_cable_links(a.c) == 2,
       "which is on the keyboard's left and which on its right is read from how they are snapped");
    if (pl >= 0 && pr >= 0) {
      glow_view_at(r.g, glow_pad_view(glow_cable_pad_at(a.c, pl)), 3); glow_view_at(r.g, glow_pad_view(glow_cable_pad_at(a.c, pr)), 2);
      crun(&r, one, 1, 2500);
      int nl = 0, nr = 0;
      OK(holds(r.g, glow_pad_view(glow_cable_pad_at(a.c, pl)), left, &nl) && holds(r.g, glow_pad_view(glow_cable_pad_at(a.c, pr)), right, &nr) && nl == 4 && nr == 5,
         "the left one shows the kit, the right one the third track");
    }
    OK((uint32_t)keys->cfg[34] == (0xFF000000u | (q->g_sound_col((int)glow_get(r.g, GS_SOUND, 1), 0) & 0xFFFFFFu)) && q->g_sound_col((int)glow_get(r.g, GS_SOUND, 1), 0) != q->g_sound_col((int)glow_get(r.g, GS_SOUND, 0), 0),
       "the keyboard's keys are in the colour of its own track's sound, not of the track on the screen (%08X)", (unsigned)keys->cfg[34]);
    /* a finger down on the cable; the right pad is taken off */
    glow_midi_from(r.g, GLOW_PORT_MIDI, 2, 0, 1, 0x91, 60, 100);
    const float down = fingers(r.g); const int packets = left->packets, sets = keys->sets_n;
    a.f.pad2 = 0; fc_topology(&a.f, r.now); crun(&r, one, 1, 400);
    OK(down == 1.0f && fingers(r.g) == 0.0f && place_of(&a, RIGHT) < 0 && place_of(&a, LEFT) == pl && lit_at(&a, pl) && keys_lit(&a) && left->packets == packets && keys->sets_n == sets,
       "the right one taken off with a finger down: the note lets go, the left one and the keyboard stay as they are, nothing is loaded again");
    /* and snapped onto the left pad's place, the left pad onto the right: the sides follow, the drivers stay with their pads */
    fp_let_go(right); memset(right->mem, 0, sizeof right->mem); a.f.pad2 = right; right->index = 13; a.f.pad_side = 1; a.f.pad2_side = -1;
    fc_topology(&a.f, r.now); crun(&r, one, 1, 12000);
    OK(place_of(&a, LEFT) == pl && lit_at(&a, pl) && place_of(&a, RIGHT) >= 0 && lit_at(&a, place_of(&a, RIGHT)) && left->packets == packets
       && glow_cable_side(a.c, block_of(&a, LEFT)) == 1 && glow_cable_side(a.c, block_of(&a, RIGHT)) == -1,
       "snapped on again with the two the other way round: each is on the side it is now on, the one that stayed keeps its program"); }
  /* a link that says nothing a host can read: no side is made up */
  a.f.pad_side = 0; a.f.pad2_side = 0; fc_topology(&a.f, r.now); crun(&r, one, 1, 300);
  OK(glow_cable_side(a.c, block_of(&a, LEFT)) == 0 && glow_cable_side(a.c, block_of(&a, RIGHT)) == 0 && glow_cable_side(a.c, 99) == 0, "links that say nothing readable: no side is made up");
  { const float with = slide_heard(r.g);
    glow_cable_free(a.c); glow_sx_free(a.in);
    const float without = slide_heard(r.g);
    OK(with > 0.45f && with < 0.55f && without > 0.7f, "the cable gone: the engine knows of no pad any more (%.2f, then %.2f)", (double)with, (double)without); }
  glow_pad_free(d1); glow_pad_free(d2);
  glow_close(r.g);
  free(left); free(right); free(keys);
}

/* ---- threads: SysEx in on one thread, taken on another ---------------------------------------------------------------- */
static glow_sx *TS; static _Atomic uint32_t t_sent, t_taken; static _Atomic int t_stop;
static void nap(long ns) { struct timespec t = { 0, ns }; nanosleep(&t, 0); }
static void *sx_main(void *x)
{
  uint8_t m[300]; uint32_t w[120]; uint32_t k = 0;
  (void)x;
  while (!atomic_load(&t_stop)) {
    while (k - atomic_load(&t_taken) > 16u && !atomic_load(&t_stop)) nap(20000);   /* (never more than the wire holds) */
    const int n = 3 + (int)(k * 37u % 250u);
    m[0] = 0xF0; m[1] = (uint8_t)(k & 127u); for (int i = 2; i < n - 1; i++) m[i] = (uint8_t)((k + (uint32_t)i) & 127u); m[n - 1] = 0xF7;
    const int nw = glow_sx_words(m, n, 0, w, 120);
    for (int i = 0; i < nw; i += 2) glow_sx_ump(TS, w[i], w[i + 1]);
    k++; atomic_store(&t_sent, k);
  }
  return 0;
}
static void threads(double secs)
{
  pthread_t th; uint8_t m[GLOW_SX_MAX]; uint32_t k = 0; int good = 1;
  TS = glow_sx_new();
  pthread_create(&th, 0, sx_main, 0);
  struct timespec t0, t1; clock_gettime(CLOCK_MONOTONIC, &t0);
  for (;;) {
    int n = glow_sx_take(TS, m, sizeof m);
    if (n > 0) {
      const int want = 3 + (int)(k * 37u % 250u);
      good &= n == want && m[1] == (uint8_t)(k & 127u) && m[n - 2] == (n > 3 ? (uint8_t)((k + (uint32_t)(n - 2)) & 127u) : m[1]) && m[n - 1] == 0xF7;
      k++; atomic_store(&t_taken, k);
      continue;
    }
    clock_gettime(CLOCK_MONOTONIC, &t1);
    if ((double)(t1.tv_sec - t0.tv_sec) + (double)(t1.tv_nsec - t0.tv_nsec) * 1e-9 >= secs) break;
    nap(50000);
  }
  atomic_store(&t_stop, 1); pthread_join(th, 0);
  while (glow_sx_take(TS, m, sizeof m) > 0) k++;
  OK(good && k == atomic_load(&t_sent) && glow_sx_lost(TS) == 0 && k > 1000u, "SysEx in on one thread, taken on another: %u messages, each whole and in order, none lost", (unsigned)k);
  glow_sx_free(TS);
}

int main(int argc, char **argv)
{
  if (argc >= 4 && !strcmp(argv[1], "unit")) {
    static uint8_t program[AREA];
    FILE *f = fopen(argv[2], "rb");
    if (!f) { fprintf(stderr, "rolitest: no %s\n", argv[2]); return 2; }
    PROGRAM_N = (int)fread(program, 1, sizeof program, f); fclose(f); PROGRAM = program;
    static uint8_t keys[AREA];
    f = fopen(argv[3], "rb");
    if (!f) { fprintf(stderr, "rolitest: no %s\n", argv[3]); return 2; }
    KEYS_N = (int)fread(keys, 1, sizeof keys, f); fclose(f); KEYS = keys;
    test_sx(); test_pad(); test_keys(); test_touch(); test_lights(); test_fingers(); test_both(); test_silent(); test_cable(); test_stage();
    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails ? 1 : 0;
  }
  if (argc >= 2 && !strcmp(argv[1], "threads")) { threads(argc > 2 ? atof(argv[2]) : 2.0); printf(fails ? "%d FAILED\n" : "all passed\n", fails); return fails ? 1 : 0; }
  fprintf(stderr, "rolitest unit <afterglow-grid.bin> <afterglow-keys.bin> | threads [seconds]\n");
  return 2;
}
