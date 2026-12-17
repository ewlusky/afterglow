/* GlowCore's tests – a Lightpad and a LUMI keyboard, each a pretend one, driven through the native layer (glow_roli.h).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 *   rolitest unit <pad/afterglow-grid.bin>   everything below
 *   rolitest threads [seconds]               SysEx in from one thread, taken on another (for -fsanitize=thread)
 *
 * The pretend Lightpad is ipad/test/fakepad.mjs in C: what a Lightpad Block running ROLI's firmware does with a host's
 * SysEx, as far as AFTERGLOW's driver needs it (settings kept and read back, API mode let go after 5 s without a ping,
 * packets written into its program area and acknowledged, our program answering PING once every byte of it is in
 * place, its side button), and the checks are ipad/test/lightpad.mjs's. The pretend LUMI answers as Evan's ROLI Piano M
 * did on 14 December 2026 (its topology, a factory sync of its settings; the values are the ones it had). Both note
 * what a test must never see: a program saved as a pad's default, a write outside its program area, anything of the
 * Lightpad's sent to the keyboard, anything of the keyboard's sent to the Lightpad.
 * The messages follow ROLI's roli_blocks_basics (ISC, (c) 2020 ROLI Ltd). test/run.sh builds and runs this. */
#define _POSIX_C_SOURCE 200809L
#include "glow_roli.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int fails;
#define OK(c, ...) do { int ok_ = (c); printf(ok_ ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)
#define FC(a, b, c, d) ((uint32_t)(a) << 24 | (uint32_t)(b) << 16 | (uint32_t)(c) << 8 | (uint32_t)(d))
enum { PE_SELECT = 3 };

/* ---- bits: 7 to a byte, low bits first ----------------------------------------------------------------------------- */
typedef struct { uint8_t b[512]; int n, w; } wb_t;
static void wput(wb_t *w, uint32_t v, int n)
{
  while (n > 0) {
    if (w->w == 0) w->b[w->n++] = 0;
    int take = 7 - w->w; if (take > n) take = n;
    w->b[w->n - 1] |= (uint8_t)((v & ((1u << take) - 1u)) << w->w);
    v >>= take; n -= take; w->w = (w->w + take) % 7;
  }
}
typedef struct { const uint8_t *b; int len, i, bit; } rb_t;
static uint32_t rget(rb_t *r, int n)
{
  uint32_t v = 0; int s = 0;
  while (n > 0 && r->i < r->len) {
    int take = 7 - r->bit; if (take > n) take = n;
    v |= (uint32_t)((r->b[r->i] >> r->bit) & ((1u << take) - 1u)) << s;
    s += take; n -= take; r->bit += take;
    if (r->bit >= 7) { r->bit = 0; r->i++; }
  }
  return v;
}
static uint8_t checksum(const uint8_t *p, int n)
{
  uint8_t c = (uint8_t)n;
  for (int i = 0; i < n; i++) c = (uint8_t)(c + c * 2 + p[i]);
  return c & 0x7F;
}
/* what a pretend instrument sends back, for the test to deliver */
typedef struct { uint8_t m[48][400]; int len[48]; int n; } outq_t;
static void dev_begin(wb_t *w, uint32_t now) { memset(w, 0, sizeof *w); wput(w, now, 32); }
static void dev_end(outq_t *q, int index, wb_t *w)
{
  wput(w, 0, 7);
  if (q->n >= 48) return;
  uint8_t *m = q->m[q->n]; int n = 0;
  m[n++] = 0xF0; m[n++] = 0x00; m[n++] = 0x21; m[n++] = 0x10; m[n++] = 0x77; m[n++] = (uint8_t)(0x40 | index);
  memcpy(m + n, w->b, (size_t)w->n); n += w->n;
  m[n++] = checksum(w->b, w->n); m[n++] = 0xF7;
  q->len[q->n++] = n;
}
static int is_blocks(const uint8_t *d, int n) { return n >= 9 && d[0] == 0xF0 && !d[1] && d[2] == 0x21 && d[3] == 0x10 && d[4] == 0x77 && d[n - 1] == 0xF7; }

/* ---- a pretend Lightpad (fakepad.mjs) ------------------------------------------------------------------------------ */
#define AREA 7200
#define HEAP_PAD 124
typedef struct {
  const uint8_t *program; int program_n, version;
  uint8_t mem[AREA];
  int32_t cfg[256]; uint8_t has[256];
  int api, running, last_packet, silent, no_ack;
  uint32_t api_at, now;
  struct { uint32_t a, b, c; } ev[8192]; int ev_n;
  struct { int id; int32_t v; } sets[2048]; int sets_n;
  int asks, packets, pings;
  char bad[256];
  outq_t out;
} fpad;
static void fp_bad(fpad *p, const char *what) { if (strlen(p->bad) + strlen(what) + 3 < sizeof p->bad) { if (p->bad[0]) strcat(p->bad, ", "); strcat(p->bad, what); } }
static void fp_init(fpad *p, const uint8_t *program, int n)
{
  /* its settings as ROLI Dashboard left them (MPE on one channel, the 4 x 4 grid) */
  static const int16_t C[][2] = { { 2, 1 }, { 0, 1 }, { 1, 1 }, { 3, 48 }, { 6, 74 }, { 7, 2 }, { 20, 4 }, { 22, 0 }, { 23, 0 }, { 5, 0 }, { 4, 0 } };
  memset(p, 0, sizeof *p);
  p->program = program; p->program_n = n; p->version = 5;
  for (unsigned i = 0; i < sizeof C / sizeof C[0]; i++) { p->cfg[C[i][0]] = C[i][1]; p->has[C[i][0]] = 1; }
}
static void fp_ack(fpad *p, int pk) { wb_t w; dev_begin(&w, p->now); wput(&w, 0x02, 7); wput(&w, (uint32_t)pk, 10); dev_end(&p->out, 1, &w); }
static void fp_let_go(fpad *p) { p->api = 0; p->running = 0; }
static void fp_set(fpad *p, int *at, int *last, int v)
{
  if (*at < 0 || *at >= AREA) { fp_bad(p, "a write outside its program area"); return; }
  p->mem[(*at)++] = (uint8_t)v; *last = v;
}
static void fp_receive(fpad *p, const uint8_t *d, int n, uint32_t now)   /* a SysEx from the host */
{
  p->now = now;
  if (!is_blocks(d, n)) { fp_bad(p, "not BLOCKS"); return; }
  if (checksum(d + 6, n - 8) != d[n - 2]) { fp_bad(p, "checksum"); return; }
  for (int i = 1; i < n - 1; i++) if (d[i] > 127) { fp_bad(p, "a byte over 127"); return; }
  if (p->silent) return;
  rb_t r = { d + 6, n - 8, 0, 0 };
  const int type = (int)rget(&r, 7);
  if (type == 0x01) {                               /* a device command */
    const int cmd = (int)rget(&r, 9);
    if (cmd == 0) { p->api = 1; p->api_at = now; }
    else if (cmd == 2) fp_let_go(p);
    else if (cmd == 3) { if (p->api) p->api_at = now; p->pings++; fp_ack(p, p->last_packet); }
    else if (cmd == 1) fp_bad(p, "asked what it is (a port named Lightpad needs no asking)");
    else fp_bad(p, cmd == 5 ? "its program saved as its default" : "a command it must never get");
  } else if (type == 0x10) {                        /* a setting */
    const int cmd = (int)rget(&r, 4);
    if (cmd == 0) {
      const int id = (int)rget(&r, 8); const int32_t v = (int32_t)rget(&r, 32);
      if (id == 27 || id >= 30) fp_bad(p, "a keyboard's setting");
      p->cfg[id] = v; p->has[id] = 1;
      if (p->sets_n < 2048) { p->sets[p->sets_n].id = id; p->sets[p->sets_n].v = v; p->sets_n++; }
    } else if (cmd == 1) {
      rget(&r, 32); const int id = (int)rget(&r, 8); const int32_t v = p->has[id] ? p->cfg[id] : 0; p->asks++;
      wb_t w; dev_begin(&w, p->now); wput(&w, 0x18, 7); wput(&w, 4, 4); wput(&w, (uint32_t)id, 8); wput(&w, (uint32_t)v, 32);
      wput(&w, (uint32_t)-10, 32); wput(&w, 127, 32); dev_end(&p->out, 1, &w);
    } else fp_bad(p, cmd == 2 ? "asked for all its settings (a keyboard's question)" : "a config command it does not know");
  } else if (type == 0x02) {                        /* packets of the shared memory: written, then acknowledged */
    if (!p->api) { fp_bad(p, "a write outside API mode"); return; }
    const int pk = (int)(rget(&r, 16) & 1023u); int at = 0, last = 0;
    for (;;) {
      const int op = (int)rget(&r, 3);
      if (op == 0 || op == 1) break;
      if (op == 2) at += (int)rget(&r, 4);
      else if (op == 3) at += (int)rget(&r, 8);
      else if (op == 4) { for (;;) { fp_set(p, &at, &last, (int)rget(&r, 8)); if (!rget(&r, 1)) break; } }
      else if (op == 5) { int c = (int)rget(&r, 4), v = (int)rget(&r, 8); for (int i = 0; i < c; i++) fp_set(p, &at, &last, v); }
      else if (op == 6) { int c = (int)rget(&r, 4), v = last; for (int i = 0; i < c; i++) fp_set(p, &at, &last, v); }
      else { int c = (int)rget(&r, 8), v = (int)rget(&r, 8); for (int i = 0; i < c; i++) fp_set(p, &at, &last, v); }
    }
    if (p->no_ack) return;
    p->packets++; p->last_packet = pk;
    p->running = !memcmp(p->mem, p->program, (size_t)p->program_n);
    fp_ack(p, pk);
  } else if (type == 0x03) {                        /* a message to the program */
    const uint32_t a = rget(&r, 32), b = rget(&r, 32), c = rget(&r, 32);
    if (p->ev_n < 8192) { p->ev[p->ev_n].a = a; p->ev[p->ev_n].b = b; p->ev[p->ev_n].c = c; p->ev_n++; }
    if (p->api && p->running && a == FC('P', 'I', 'N', 'G')) {
      wb_t w; dev_begin(&w, p->now); wput(&w, 0x28, 7); wput(&w, FC('P', 'O', 'N', 'G'), 32); wput(&w, b, 32); wput(&w, (uint32_t)p->version, 32); dev_end(&p->out, 1, &w);
    }
  } else fp_bad(p, "a message type it does not know");
}
/* time passes: API mode ends 5 s after the last ping, and the pad runs its own program again */
static void fp_at(fpad *p, uint32_t now) { p->now = now; if (p->api && now - p->api_at > 5000u) fp_let_go(p); }
/* its side button: in API mode it is reported; else ROLI's program steps its grid 1, 2, 4, 5 with it */
static void fp_press(fpad *p, int down)
{
  if (p->api) { wb_t w; dev_begin(&w, p->now); wput(&w, down ? 0x20 : 0x21, 7); wput(&w, 0, 5); wput(&w, 0, 12); dev_end(&p->out, 1, &w); return; }
  if (down) { static const int G[4] = { 1, 2, 4, 5 }; int g = p->cfg[20] ? p->cfg[20] : 5, i = 0; while (i < 3 && G[i] != g) i++; p->cfg[20] = G[(i + 1) % 4]; }
}
/* what our program would paint: the 25 words AFTERGLOW put into its heap, and how many screens it has been given */
static uint32_t fp_word(const fpad *p, int i) { const uint8_t *m = p->mem + p->program_n + HEAP_PAD + i * 4; return (uint32_t)m[0] | (uint32_t)m[1] << 8 | (uint32_t)m[2] << 16 | (uint32_t)m[3] << 24; }
static int fp_screens(const fpad *p) { return p->mem[p->program_n + HEAP_PAD + 100]; }
static int fp_events(const fpad *p, uint32_t name, uint32_t *last_b, uint32_t *last_c)
{
  int n = 0;
  for (int i = 0; i < p->ev_n; i++) if (p->ev[i].a == name) { n++; if (last_b) *last_b = p->ev[i].b; if (last_c) *last_c = p->ev[i].c; }
  return n;
}
static int fp_set_of(const fpad *p, int id) { int n = 0; for (int i = 0; i < p->sets_n; i++) n += p->sets[i].id == id; return n; }

/* ---- a pretend LUMI keyboard --------------------------------------------------------------------------------------- */
typedef struct {
  int index; char serial[17]; const char *version;
  int32_t cfg[256]; uint8_t has[256];
  int silent, no_sync, no_end, clamp_bend, with_pad_first;
  uint32_t now;
  struct { int id; int32_t v; } sets[2048]; int sets_n;
  int asks, syncs, topos;
  uint8_t frames[256][24]; int frame_len[256]; int frames_n;    /* everything it was sent, as it came */
  char bad[256];
  outq_t out;
} fkeys;
static void fk_bad(fkeys *k, const char *what) { if (strlen(k->bad) + strlen(what) + 3 < sizeof k->bad) { if (k->bad[0]) strcat(k->bad, ", "); strcat(k->bad, what); } }
/* Evan's ROLI Piano M as `pianom.py info` found it: MPE, bend 48, 15 channels, Japanese in C, mode 1 with the User
   scheme and his two colours, modes 2-4 Pro, Rainbow, Stage, brightness 100 */
static void fk_init(fkeys *k, int index)
{
  static const int32_t C[][2] = { { 0, 2 }, { 1, 16 }, { 2, 1 }, { 3, 48 }, { 4, 0 }, { 5, 0 }, { 9, 15 }, { 10, 100 }, { 13, 64 }, { 14, 64 },
    { 15, 0 }, { 16, 127 }, { 20, 0 }, { 22, 15 }, { 27, 0 }, { 30, 1 }, { 32, 1 }, { 34, (int32_t)0xFFDB1EF0 }, { 35, (int32_t)0xFF18F046 },
    { 36, 100 }, { 40, 0 }, { 100, 1 }, { 102, 1 }, { 103, 1 }, { 107, 0 }, { 109, 1 }, { 110, 1 }, { 114, 4 }, { 116, 1 }, { 117, 1 },
    { 121, 3 }, { 123, 1 } };
  memset(k, 0, sizeof *k);
  k->index = index; strcpy(k->serial, "LKBTESTKEYS00001"); k->version = "1.3.9";
  for (unsigned i = 0; i < sizeof C / sizeof C[0]; i++) { k->cfg[C[i][0]] = C[i][1]; k->has[C[i][0]] = 1; }
}
static void fk_device(wb_t *w, const char *serial, int index, int battery, int charging)
{
  for (int i = 0; i < 16; i++) wput(w, (uint32_t)serial[i], 7);
  wput(w, (uint32_t)index, 7); wput(w, (uint32_t)battery, 5); wput(w, (uint32_t)charging, 1);
}
static void fk_config(fkeys *k, wb_t *w, int id)
{
  wput(w, 0x18, 7); wput(w, 4, 4); wput(w, (uint32_t)id, 8); wput(w, (uint32_t)k->cfg[id], 32); wput(w, 0, 32); wput(w, 127, 32);
}
static void fk_receive(fkeys *k, const uint8_t *d, int n, uint32_t now)
{
  k->now = now;
  if (!is_blocks(d, n)) { fk_bad(k, "not BLOCKS"); return; }
  if (checksum(d + 6, n - 8) != d[n - 2]) { fk_bad(k, "checksum"); return; }
  if (k->frames_n < 256 && n <= 24) { memcpy(k->frames[k->frames_n], d, (size_t)n); k->frame_len[k->frames_n++] = n; }
  if (k->silent) return;
  rb_t r = { d + 6, n - 8, 0, 0 };
  const int to = d[5] & 0x3F, type = (int)rget(&r, 7);
  if (type == 0x01) {
    const int cmd = (int)rget(&r, 9);
    if (cmd == 1) {                                  /* what are you? Its topology, and its firmware's version */
      k->topos++;
      wb_t w; dev_begin(&w, now); wput(&w, 0x01, 7); wput(&w, 1, 8); wput(&w, k->with_pad_first ? 2 : 1, 7); wput(&w, 0, 8);
      if (k->with_pad_first) fk_device(&w, "LPMTESTPAD000001", k->index + 1, 20, 0);
      fk_device(&w, k->serial, k->index, 31, 1);
      wput(&w, 0x06, 7); wput(&w, (uint32_t)k->index, 7); wput(&w, (uint32_t)strlen(k->version), 7);
      for (const char *c = k->version; *c; c++) wput(&w, (uint32_t)*c, 7);
      dev_end(&k->out, k->index, &w);
    } else if (cmd == 3) { wb_t w; dev_begin(&w, now); wput(&w, 0x02, 7); wput(&w, 0, 10); dev_end(&k->out, k->index, &w); }
    else fk_bad(k, cmd == 0 ? "ROLI's API mode (the Lightpad's)" : "a command it must never get");
    return;
  }
  if (type == 0x02 || type == 0x03) { fk_bad(k, "a program or a program's message (the Lightpad's)"); return; }
  if (type != 0x10) { fk_bad(k, "a message type it does not know"); return; }
  if (to != k->index) { fk_bad(k, "a setting for another block"); return; }
  const int cmd = (int)rget(&r, 4);
  if (cmd == 0) {
    const int id = (int)rget(&r, 8); int32_t v = (int32_t)rget(&r, 32);
    if (id == 5 || id == 4 || id == 23 || id == 6 || id == 7 || id == 0 || id == 1 || (id >= 10 && id <= 15)) fk_bad(k, "a Lightpad's setting");
    if (id == 3 && k->clamp_bend && v > 48) v = 48;
    k->cfg[id] = v; k->has[id] = 1;
    if (k->sets_n < 2048) { k->sets[k->sets_n].id = id; k->sets[k->sets_n].v = v; k->sets_n++; }
  } else if (cmd == 1) {
    rget(&r, 32); const int id = (int)rget(&r, 8); k->asks++;
    wb_t w; dev_begin(&w, now); fk_config(k, &w, id); dev_end(&k->out, k->index, &w);
  } else if (cmd == 2) {                             /* all its settings: a reset, then six a packet, then the end */
    k->syncs++;
    if (k->no_sync) return;
    wb_t w; dev_begin(&w, now); wput(&w, 0x18, 7); wput(&w, 9, 4);
    int in = 0;
    for (int id = 0; id < 256; id++) {
      if (!k->has[id]) continue;
      fk_config(k, &w, id);
      if (++in == 6) { dev_end(&k->out, k->index, &w); dev_begin(&w, now); in = 0; }
    }
    if (!k->no_end) { wput(&w, 0x18, 7); wput(&w, 7, 4); }
    dev_end(&k->out, k->index, &w);
  } else fk_bad(k, "a config command it does not know");
}
static int fk_set_of(const fkeys *k, int id) { int n = 0; for (int i = 0; i < k->sets_n; i++) n += k->sets[i].id == id; return n; }
/* its own mode button: the next mode, and it says so */
static void fk_mode_button(fkeys *k)
{
  k->cfg[20] = (k->cfg[20] + 1) % 4;
  wb_t w; dev_begin(&w, k->now); wput(&w, 0x18, 7); wput(&w, 0, 4); wput(&w, 20, 8); wput(&w, (uint32_t)k->cfg[20], 32); dev_end(&k->out, k->index, &w);
}
static int fk_frame_is(const fkeys *k, int i, const char *hex)
{
  char got[80] = "";
  if (i < 0 || i >= k->frames_n) return 0;
  for (int b = 0; b < k->frame_len[i]; b++) sprintf(got + strlen(got), b ? " %02X" : "%02X", k->frames[i][b]);
  return !strcmp(got, hex);
}
static int fk_frame_inner(const fkeys *k, const char *hex)   /* a frame with this body was sent */
{
  for (int i = 0; i < k->frames_n; i++) {
    char got[80] = "";
    for (int b = 6; b < k->frame_len[i] - 2; b++) sprintf(got + strlen(got), b > 6 ? " %02X" : "%02X", k->frames[i][b]);
    if (!strcmp(got, hex)) return 1;
  }
  return 0;
}

/* ---- the rig: an engine, the links, the pretend instruments, and the SysEx carried as Core MIDI carries it --------- */
typedef struct {
  glow *g; glow_pad *lp; glow_keys *kb;
  glow_sx *from_pad, *to_pad, *from_keys;
  fpad *pad; fkeys *keys;
  uint32_t now; int sel, sides, changes, kchanges;
} rig_t;
static const uint8_t *PROGRAM; static int PROGRAM_N;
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
  OK(!r.pad->bad[0], "never a program saved as the pad's default, never a write outside its program area, never a keyboard's setting (%s)", r.pad->bad[0] ? r.pad->bad : "none");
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
  OK(glow_keys_state(r.kb) == GLOW_KEYS_ON && glow_keys_shows(r.kb) == GLOW_SHOWS_LIT && glow_keys_info(r.kb, GLOW_KEYS_IN_STEP), "its lights are AFTERGLOW's (%.2f s)", (double)(r.now - 1000) / 1000.0);
  OK(K(22) == 1 && K(27) == 0 && (uint32_t)K(34) == (0xFF000000u | col0) && (uint32_t)K(35) == 0xFFFFFFFFu,
     "C minor from the engine, the scale's keys in the sound's colour (%06x), the root white", (unsigned)col0);
  OK(r.keys->sets_n == 3 && fk_set_of(r.keys, 22) == 1 && fk_set_of(r.keys, 34) == 1 && fk_set_of(r.keys, 35) == 1,
     "only what differed was written: the scale and the two colours (%d settings; MPE, the bend range, the key and its modes were right)", r.keys->sets_n);
  run(&r, 500, 1);
  OK(r.keys->asks == 3 && glow_keys_has(r.kb, GLOW_LUMI_SCALE) == 1 && glow_keys_shows(r.kb) == GLOW_SHOWS_LIT, "and each read back (%d questions)", r.keys->asks);
  { const int sent = glow_keys_info(r.kb, GLOW_KEYS_SENT); run(&r, 5000, 1);
    OK(glow_keys_info(r.kb, GLOW_KEYS_SENT) == sent && sent == 8, "nothing changes for 5 s: nothing at all is sent (%d messages since it linked)", sent); }

  /* key and scale follow */
  glow_set(r.g, GS_KEY, 0, 1); run(&r, 400, 1);
  OK(K(27) == 1 && fk_frame_inner(r.keys, "10 30 23 00 00 00 00 00"), "KEY C#: its key follows, in the bytes ROLI Dashboard sent for it");
  glow_set(r.g, GS_SCALE, 0, 9); run(&r, 400, 1);
  OK(K(22) == 18 && fk_frame_inner(r.keys, "10 60 42 04 00 00 00 00"), "CHROMATIC: its scale follows (ROLI's 18), in Dashboard's bytes");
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
    OK(glow_keys_state(m.kb) == GLOW_KEYS_ON && m.keys->syncs == 2 && m.keys->sets_n == 6 && fk_set_of(m.keys, 20) == 0 && fk_set_of(m.keys, 100) == 0 && glow_keys_found(m.kb, GLOW_LUMI_SCALE) == GLOW_KEYS_UNKNOWN,
       "a LUMI that does not tell its settings (asked twice): the six are written once, its modes left alone");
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

/* ---- both at once ---------------------------------------------------------------------------------------------------- */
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
  if (argc >= 3 && !strcmp(argv[1], "unit")) {
    static uint8_t program[AREA];
    FILE *f = fopen(argv[2], "rb");
    if (!f) { fprintf(stderr, "rolitest: no %s\n", argv[2]); return 2; }
    PROGRAM_N = (int)fread(program, 1, sizeof program, f); fclose(f); PROGRAM = program;
    test_sx(); test_pad(); test_keys(); test_both();
    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails ? 1 : 0;
  }
  if (argc >= 2 && !strcmp(argv[1], "threads")) { threads(argc > 2 ? atof(argv[2]) : 2.0); printf(fails ? "%d FAILED\n" : "all passed\n", fails); return fails ? 1 : 0; }
  fprintf(stderr, "rolitest unit <afterglow-grid.bin> | threads [seconds]\n");
  return 2;
}
