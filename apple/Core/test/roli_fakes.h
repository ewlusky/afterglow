/* GlowCore's tests – a pretend Lightpad and a pretend LUMI keyboard: what each does with a host's SysEx.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * For a test's one C file (every function here is static): test/rolitest.c on Linux and on a Mac, and the apps' own
 * tests (apple/KitTests/Pretend.c), where the same two stand behind Core MIDI ports in a simulator.
 *
 * The pretend Lightpad is ipad/test/fakepad.mjs in C: what a Lightpad Block running ROLI's firmware does, as far as
 * AFTERGLOW's driver needs it (settings kept and read back, API mode let go after 5 s without a ping, packets written
 * into its program area and acknowledged, our program answering PING once every byte of it is in place, its side
 * button). The pretend LUMI answers as Evan's ROLI Piano M did on 14 December 2026 (its topology, a factory sync of its
 * settings; the values are the ones it had). Both note what a test must never see: a program saved as a pad's default,
 * a write outside its program area, anything of the Lightpad's sent to the keyboard, anything of the keyboard's sent to
 * the Lightpad. The messages follow ROLI's roli_blocks_basics (ISC, (c) 2020 ROLI Ltd). */
#ifndef ROLI_FAKES_H
#define ROLI_FAKES_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define FC(a, b, c, d) ((uint32_t)(a) << 24 | (uint32_t)(b) << 16 | (uint32_t)(c) << 8 | (uint32_t)(d))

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
/* ROLI's own word of a finger, as its protocol has it (roli_BlocksProtocolDefinitions.h: 7 the kind, 5 its time after
   the packet's, 5 the finger, 12 12 8 where it is, and from 0x13 on 8 8 8 how fast): a block in API mode tells of every
   touch so, beside whatever its program makes of the touch. 0x10 down, 0x11 moved, 0x12 up; 0x13 to 0x15 with speed. */
static void dev_touch(wb_t *w, int kind, int finger, int x, int y, int z)
{
  wput(w, (uint32_t)kind, 7); wput(w, 3, 5); wput(w, (uint32_t)finger, 5);
  wput(w, (uint32_t)x, 12); wput(w, (uint32_t)y, 12); wput(w, (uint32_t)z, 8);
  if (kind >= 0x13) { wput(w, 0x55, 8); wput(w, 0x2A, 8); wput(w, 0x7F, 8); }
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
  int asks, packets, pings, topos;
  int index;                           /* the number its messages carry */
  int drained;                         /* how much of its battery is gone (it tells 20 of 31 less this) */
  int finger;                          /* a finger is on it (0x10 .. 0x15, the kind of ROLI's word of it; 0: none): that
                                          word comes first in every packet it sends but its list of blocks */
  char serial[17];
  char bad[256];
  outq_t out;
} fpad;
static void fp_bad(fpad *p, const char *what) { if (strlen(p->bad) + strlen(what) + 3 < sizeof p->bad) { if (p->bad[0]) strcat(p->bad, ", "); strcat(p->bad, what); } }
static void fp_init(fpad *p, const uint8_t *program, int n)
{
  /* its settings as ROLI Dashboard left them (MPE on one channel, the 4 x 4 grid) */
  static const int16_t C[][2] = { { 2, 1 }, { 0, 1 }, { 1, 1 }, { 3, 48 }, { 6, 74 }, { 7, 2 }, { 20, 4 }, { 22, 0 }, { 23, 0 }, { 5, 0 }, { 4, 0 } };
  memset(p, 0, sizeof *p);
  p->program = program; p->program_n = n; p->version = 5; p->index = 1;
  strcpy(p->serial, "LPMTESTPAD000001");
  for (unsigned i = 0; i < sizeof C / sizeof C[0]; i++) { p->cfg[C[i][0]] = C[i][1]; p->has[C[i][0]] = 1; }
}
static void fp_begin(const fpad *p, wb_t *w, uint32_t now) { dev_begin(w, now); if (p->finger) dev_touch(w, p->finger, 1, 1234, 3210, 200); }
static void fp_ack(fpad *p, int pk) { wb_t w; fp_begin(p, &w, p->now); wput(&w, 0x02, 7); wput(&w, (uint32_t)pk, 10); dev_end(&p->out, p->index, &w); }
static void fp_let_go(fpad *p) { p->api = 0; p->running = 0; }
/* a packet of a block's memory: what it says is written -> 0 when any of it falls outside the program's area */
static int mem_put(uint8_t *mem, int *at, int *last, int v)
{
  if (*at < 0 || *at >= AREA) return 0;
  mem[(*at)++] = (uint8_t)v; *last = v;
  return 1;
}
static int mem_packet(uint8_t *mem, rb_t *r)
{
  int at = 0, last = 0, ok = 1;
  for (;;) {
    const int op = (int)rget(r, 3);
    if (op == 0 || op == 1) return ok;
    if (op == 2) at += (int)rget(r, 4);
    else if (op == 3) at += (int)rget(r, 8);
    else if (op == 4) { for (;;) { ok &= mem_put(mem, &at, &last, (int)rget(r, 8)); if (!rget(r, 1)) break; } }
    else if (op == 5) { int c = (int)rget(r, 4), v = (int)rget(r, 8); for (int i = 0; i < c; i++) ok &= mem_put(mem, &at, &last, v); }
    else if (op == 6) { int c = (int)rget(r, 4), v = last; for (int i = 0; i < c; i++) ok &= mem_put(mem, &at, &last, v); }
    else { int c = (int)rget(r, 8), v = (int)rget(r, 8); for (int i = 0; i < c; i++) ok &= mem_put(mem, &at, &last, v); }
  }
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
    else if (cmd == 1) {                            /* what are you? (a real one tells, asked on block 0) */
      p->topos++;
      wb_t w; dev_begin(&w, now); wput(&w, 0x01, 7); wput(&w, 1, 8); wput(&w, 1, 7); wput(&w, 0, 8);
      for (const char *c = p->serial; *c; c++) wput(&w, (uint32_t)*c, 7);
      wput(&w, (uint32_t)p->index, 7); wput(&w, (uint32_t)(20 - p->drained), 5); wput(&w, 0, 1); dev_end(&p->out, p->index, &w);
    }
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
      wb_t w; fp_begin(p, &w, p->now); wput(&w, 0x18, 7); wput(&w, 4, 4); wput(&w, (uint32_t)id, 8); wput(&w, (uint32_t)v, 32);
      wput(&w, (uint32_t)-10, 32); wput(&w, 127, 32); dev_end(&p->out, p->index, &w);
    } else fp_bad(p, cmd == 2 ? "asked for all its settings (a keyboard's question)" : "a config command it does not know");
  } else if (type == 0x02) {                        /* packets of the shared memory: written, then acknowledged */
    if (!p->api) { fp_bad(p, "a write outside API mode"); return; }
    const int pk = (int)(rget(&r, 16) & 1023u);
    if (!mem_packet(p->mem, &r)) fp_bad(p, "a write outside its program area");
    if (p->no_ack) return;
    p->packets++; p->last_packet = pk;
    p->running = !memcmp(p->mem, p->program, (size_t)p->program_n);
    fp_ack(p, pk);
  } else if (type == 0x03) {                        /* a message to the program */
    const uint32_t a = rget(&r, 32), b = rget(&r, 32), c = rget(&r, 32);
    if (p->ev_n < 8192) { p->ev[p->ev_n].a = a; p->ev[p->ev_n].b = b; p->ev[p->ev_n].c = c; p->ev_n++; }
    if (p->api && p->running && a == FC('P', 'I', 'N', 'G')) {
      wb_t w; fp_begin(p, &w, p->now); wput(&w, 0x28, 7); wput(&w, FC('P', 'O', 'N', 'G'), 32); wput(&w, b, 32); wput(&w, (uint32_t)p->version, 32); dev_end(&p->out, p->index, &w);
    }
  } else fp_bad(p, "a message type it does not know");
}
/* time passes: API mode ends 5 s after the last ping, and the pad runs its own program again */
static void fp_at(fpad *p, uint32_t now) { p->now = now; if (p->api && now - p->api_at > 5000u) fp_let_go(p); }
/* its side button: in API mode it is reported; else ROLI's program steps its grid 1, 2, 4, 5 with it */
static void fp_press(fpad *p, int down)
{
  if (p->api) { wb_t w; fp_begin(p, &w, p->now); wput(&w, down ? 0x20 : 0x21, 7); wput(&w, 0, 5); wput(&w, 0, 12); dev_end(&p->out, p->index, &w); return; }
  if (down) { static const int G[4] = { 1, 2, 4, 5 }; int g = p->cfg[20] ? p->cfg[20] : 5, i = 0; while (i < 3 && G[i] != g) i++; p->cfg[20] = G[(i + 1) % 4]; }
}
/* a finger on a screen of the host's own ('MODE' 1, pad/AfterglowGrid): the program tells of it instead of playing it */
static inline int fp_mode(const fpad *p) { int m = 0; for (int i = 0; i < p->ev_n; i++) if (p->ev[i].a == FC('M', 'O', 'D', 'E')) m = (int)p->ev[i].b; return m; }
static inline void fp_touch(fpad *p, int kind, int id, int x, int y, int z)   /* kind 1 down, 2 moved, 3 up; x, y 0..2000; z 0..1000 */
{
  wb_t w;
  if (!p->api || !p->running) return;
  fp_begin(p, &w, p->now); wput(&w, 0x28, 7); wput(&w, FC('T', 'O', 'U', 0) | (uint32_t)kind, 32);
  wput(&w, (uint32_t)id | (uint32_t)x << 8 | (uint32_t)y << 20, 32); wput(&w, (uint32_t)z, 32); dev_end(&p->out, p->index, &w);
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

/* ---- a pretend LUMI keyboard --------------------------------------------------------------------------------------- */
typedef struct {
  int index; char serial[17]; const char *version;
  int32_t cfg[256]; uint8_t has[256];
  int silent, no_sync, no_end, no_ask, clamp_bend, with_pad_first;
  int drained;                         /* how much of its battery is gone (it tells 31 less this, and with any gone that
                                          it is off its charger) */
  int long_sync, no_touch, fixed_touch; /* its sync tells all it has; it has no switches for its modes' bend and pressure; it has them and will not change one */
  int finger;                          /* a key is held (0x10 .. 0x15, the kind of ROLI's word of a finger, or 0x20: one of
                                          its own buttons is; 0: none): that comes first in every packet it sends but its
                                          list of blocks */
  uint32_t now;
  struct { int id; int32_t v; } sets[2048]; int sets_n;
  int asks, syncs, topos;
  /* (when it may be given a program: AFTERGLOW KEYS' bytes) its memory, as the pretend Lightpad's */
  const uint8_t *program; int program_n, api, running, last_packet, lose, no_ack, no_pong, begins, packets, big; uint32_t api_at;
  uint8_t mem[AREA];
  uint8_t frames[256][24]; int frame_len[256]; int frames_n;    /* everything it was sent, as it came */
  char bad[256];
  outq_t out;
} fkeys;
static void fk_bad(fkeys *k, const char *what) { if (strlen(k->bad) + strlen(what) + 3 < sizeof k->bad) { if (k->bad[0]) strcat(k->bad, ", "); strcat(k->bad, what); } }
/* Evan's ROLI Piano M as `pianom.py info` found it: MPE, bend 48, 15 channels, Japanese in C, mode 1 with the User
   scheme and his two colours, modes 2-4 Pro, Rainbow, Stage, brightness 100. Every mode's bend and pressure are on
   here; on 17 December his keyboard told most of them off, which fk_touch_17 sets for the tests that are about them. */
static void fk_init(fkeys *k, int index)
{
  static const int32_t C[][2] = { { 0, 2 }, { 1, 16 }, { 2, 1 }, { 3, 48 }, { 4, 0 }, { 5, 0 }, { 9, 15 }, { 10, 100 }, { 13, 64 }, { 14, 64 },
    { 15, 0 }, { 16, 127 }, { 20, 0 }, { 22, 15 }, { 24, 0 }, { 27, 0 }, { 30, 1 }, { 32, 1 }, { 34, (int32_t)0xFFDB1EF0 }, { 35, (int32_t)0xFF18F046 },
    { 36, 100 }, { 40, 0 }, { 41, 1 }, { 100, 1 }, { 102, 1 }, { 103, 1 }, { 107, 0 }, { 109, 1 }, { 110, 1 }, { 114, 4 }, { 116, 1 }, { 117, 1 },
    { 121, 3 }, { 123, 1 }, { 124, 1 } };
  memset(k, 0, sizeof *k);
  k->index = index; strcpy(k->serial, "LKBTESTKEYS00001"); k->version = "1.3.9";
  for (unsigned i = 0; i < sizeof C / sizeof C[0]; i++) { k->cfg[C[i][0]] = C[i][1]; k->has[C[i][0]] = 1; }
}
/* its modes' switches as the real one told them in its sync on 17 December 2026 (rolitap play, firmware 1.3.9): the
   keys' bend on in mode 4 alone, their pressure in modes 1 and 2 */
static void fk_touch_17(fkeys *k)
{
  static const uint8_t T[4][2] = { { 0, 1 }, { 0, 1 }, { 0, 0 }, { 1, 0 } };
  for (int m = 0; m < 4; m++) for (int j = 0; j < 2; j++) k->cfg[102 + 7 * m + j] = T[m][j];
}
static int fk_is_touch(int id) { return id >= 102 && id <= 124 && (id - 102) % 7 <= 1; }
static void fk_device(wb_t *w, const char *serial, int index, int battery, int charging)
{
  for (int i = 0; i < 16; i++) wput(w, (uint32_t)serial[i], 7);
  wput(w, (uint32_t)index, 7); wput(w, (uint32_t)battery, 5); wput(w, (uint32_t)charging, 1);
}
static void fk_config(fkeys *k, wb_t *w, int id)
{
  wput(w, 0x18, 7); wput(w, 4, 4); wput(w, (uint32_t)id, 8); wput(w, (uint32_t)k->cfg[id], 32); wput(w, 0, 32); wput(w, 127, 32);
}
static void fk_begin(const fkeys *k, wb_t *w, uint32_t now)
{
  dev_begin(w, now);
  if (k->finger == 0x20) { wput(w, 0x20, 7); wput(w, 3, 5); wput(w, 0x0A5, 12); }
  else if (k->finger) dev_touch(w, k->finger, 2, 777, 0, 90);
}
static void fk_ack(fkeys *k) { wb_t w; fk_begin(k, &w, k->now); wput(&w, 0x02, 7); wput(&w, (uint32_t)k->last_packet, 10); dev_end(&k->out, k->index, &w); }
/* time passes: as the Lightpad, 5 s without a ping and it runs its own program again */
static void fk_at(fkeys *k, uint32_t now) { k->now = now; if (k->api && now - k->api_at > 5000u) { k->api = 0; k->running = 0; } }
/* what AFTERGLOW KEYS would show for a note: its resting colour, its light's colour, how bright that is (0..7) */
static uint32_t fk_colour(const fkeys *k, int place) { const uint8_t *m = k->mem + k->program_n + 256 + 4 * place; return (uint32_t)m[0] | (uint32_t)m[1] << 8 | (uint32_t)m[2] << 16; }
static uint32_t fk_rest(const fkeys *k, int note) { const int c = k->mem[k->program_n + note]; return c ? fk_colour(k, c) : 0; }
static int fk_light(const fkeys *k, int note, uint32_t *colour)
{
  const int c = k->mem[k->program_n + 128 + note];
  if (colour) *colour = fk_colour(k, c & 31);
  return c >> 5;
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
      fk_device(&w, k->serial, k->index, 31 - k->drained, !k->drained);
      wput(&w, 0x06, 7); wput(&w, (uint32_t)k->index, 7); wput(&w, (uint32_t)strlen(k->version), 7);
      for (const char *c = k->version; *c; c++) wput(&w, (uint32_t)*c, 7);
      dev_end(&k->out, k->index, &w);
    } else if (cmd == 3) { if (k->api) k->api_at = now; fk_ack(k); }
    else if (k->program && to == k->index && cmd == 0) { k->api = 1; k->api_at = now; k->begins++; }
    else if (k->program && to == k->index && cmd == 2) { k->api = 0; k->running = 0; }
    else fk_bad(k, cmd == 0 ? "ROLI's API mode (the Lightpad's)" : "a command it must never get");
    return;
  }
  if (k->program && to == k->index && type == 0x02) {  /* its memory: written, then acknowledged */
    if (!k->api) { fk_bad(k, "a write outside API mode"); return; }
    if (n > k->big) k->big = n;
    if (k->no_ack) return;
    if (k->lose && ++k->packets % k->lose == 0) return;   /* (one lost on its way) */
    k->last_packet = (int)(rget(&r, 16) & 1023u);
    if (!mem_packet(k->mem, &r)) fk_bad(k, "a write outside its program area");
    k->running = !memcmp(k->mem, k->program, (size_t)k->program_n);
    fk_ack(k);
    return;
  }
  if (k->program && to == k->index && type == 0x03) {
    const uint32_t a = rget(&r, 32), b = rget(&r, 32);
    if (a != FC('P', 'I', 'N', 'G')) { fk_bad(k, "a message its program does not know"); return; }
    if (!k->api || !k->running || k->no_pong) return;
    wb_t w; fk_begin(k, &w, now); wput(&w, 0x28, 7); wput(&w, FC('P', 'O', 'N', 'G'), 32); wput(&w, b, 32); wput(&w, 1, 32); dev_end(&k->out, k->index, &w);
    return;
  }
  if (type == 0x02 || type == 0x03) { fk_bad(k, "a program or a program's message (the Lightpad's)"); return; }
  if (type != 0x10) { fk_bad(k, "a message type it does not know"); return; }
  if (to != k->index) { fk_bad(k, "a setting for another block"); return; }
  const int cmd = (int)rget(&r, 4);
  if (cmd == 0) {
    const int id = (int)rget(&r, 8); int32_t v = (int32_t)rget(&r, 32);
    static const uint8_t OURS[] = { 2, 3, 20, 22, 27, 34, 35, 100, 107, 114, 121 };   /* what AFTERGLOW keeps on a LUMI, and nothing else */
    int ours = fk_is_touch(id) && (v == 0 || v == 1);
    for (unsigned i = 0; i < sizeof OURS; i++) ours |= id == OURS[i];
    if (id == 5 || id == 4 || id == 23 || id == 6 || id == 7 || id == 0 || id == 1 || (id >= 10 && id <= 15)) fk_bad(k, "a Lightpad's setting");
    else if (!ours) fk_bad(k, fk_is_touch(id) ? "a mode's switch set to neither on nor off" : "a setting AFTERGLOW does not keep on it");
    if (id == 3 && k->clamp_bend && v > 48) v = 48;
    if (k->fixed_touch && fk_is_touch(id)) v = k->cfg[id];
    k->cfg[id] = v; k->has[id] = 1;
    if (k->sets_n < 2048) { k->sets[k->sets_n].id = id; k->sets[k->sets_n].v = v; k->sets_n++; }
  } else if (cmd == 1) {
    rget(&r, 32); const int id = (int)rget(&r, 8); k->asks++;
    if (k->no_ask || (k->no_touch && fk_is_touch(id))) return;
    wb_t w; fk_begin(k, &w, now); fk_config(k, &w, id); dev_end(&k->out, k->index, &w);
  } else if (cmd == 2) {
    /* What it tells of itself, as Evan's did on 17 December 2026 (tools/rolitap.c): a reset, ten settings in this
       order, five a packet, and the end in a packet of its own. Its mode, its modes' colour schemes, its bend range
       and its brightness are not among them: each is told when asked for. A quarter of an hour later the same keyboard
       told thirty-two, in the order of LONG, five a packet (long_sync). */
    static const uint8_t TOLD[10] = { 2, 4, 9, 40, 22, 24, 27, 34, 35, 32 };
    static const uint8_t LONG[32] = { 2, 3, 4, 5, 9, 40, 41, 10, 13, 14, 15, 16, 20, 22, 27, 34, 35, 36, 30, 32, 100, 102, 103, 107, 109, 110, 114, 116,
                                      117, 121, 123, 124 };
    const uint8_t *told = k->long_sync ? LONG : TOLD; const int told_n = k->long_sync ? 32 : 10;
    k->syncs++;
    if (k->no_sync) return;
    wb_t w; fk_begin(k, &w, now); wput(&w, 0x18, 7); wput(&w, 9, 4);
    for (int i = 0; i < told_n; i++) {
      if (k->has[told[i]] && !(k->no_touch && fk_is_touch(told[i]))) fk_config(k, &w, told[i]);
      if (i % 5 == 4 && i + 1 < told_n) { dev_end(&k->out, k->index, &w); fk_begin(k, &w, now); }
    }
    dev_end(&k->out, k->index, &w);
    if (!k->no_end) { fk_begin(k, &w, now); wput(&w, 0x18, 7); wput(&w, 7, 4); dev_end(&k->out, k->index, &w); }
  } else fk_bad(k, "a config command it does not know");
}
static int fk_set_of(const fkeys *k, int id) { int n = 0; for (int i = 0; i < k->sets_n; i++) n += k->sets[i].id == id; return n; }
/* its own mode button: the next mode, and it says so */
static void fk_mode_button(fkeys *k)
{
  k->cfg[20] = (k->cfg[20] + 1) % 4;
  wb_t w; fk_begin(k, &w, k->now); wput(&w, 0x18, 7); wput(&w, 0, 4); wput(&w, 20, 8); wput(&w, (uint32_t)k->cfg[20], 32); dev_end(&k->out, k->index, &w);
}
/* ---- blocks snapped together on one cable ---------------------------------------------------------------------------- */
/* A message with block 0's number, or the first block's own, is for the block on the cable; the others get theirs by
   their number, and answer through it with their number. What is there is told when asked for, and when it changes.
   A second Lightpad may be snapped on (pad2). Where a Lightpad is by the keyboard is told as ROLI's blocks tell it
   (pad_side, pad2_side: -1 its right edge on the keyboard's left one, 1 its left edge on the keyboard's right one; a
   connector is counted clockwise from a block's top left corner); 0: a link that says nothing a host can read. */
typedef struct { fpad *pad; fkeys *keys; int keys_first, no_topology, seaboard, asked, wrong; fpad *pad2; int pad_side, pad2_side; outq_t out; } fchain;
static void fc_link(wb_t *w, const fpad *p, const fkeys *k, int side)
{
  if (!side || !k) { wput(w, 0x123456u, 24); return; }
  if (side < 0) { wput(w, (uint32_t)p->index, 7); wput(w, 2, 5); wput(w, (uint32_t)k->index, 7); wput(w, 0, 5); }
  else { wput(w, (uint32_t)k->index, 7); wput(w, 6, 5); wput(w, (uint32_t)p->index, 7); wput(w, 7, 5); }
}
static void fc_topology(fchain *c, uint32_t now)
{
  const int np = c->pad != 0, nk = c->keys != 0, ns = c->seaboard != 0, n2 = c->pad2 != 0, nd = np + nk + ns + n2;
  wb_t w; dev_begin(&w, now); wput(&w, 0x01, 7); wput(&w, 1, 8); wput(&w, (uint32_t)nd, 7); wput(&w, (uint32_t)(nd ? nd - 1 : 0), 8);
  for (int i = 0; i < 2; i++) {
    if (nk && i == !c->keys_first) fk_device(&w, c->keys->serial, c->keys->index, 31 - c->keys->drained, !c->keys->drained);
    if (np && i == c->keys_first) fk_device(&w, c->pad->serial, c->pad->index, 20 - c->pad->drained, 0);
  }
  if (n2) fk_device(&w, c->pad2->serial, c->pad2->index, 25, 0);
  if (ns) fk_device(&w, "SBBTESTSEAB00001", 9, 12, 0);
  int links = nd ? nd - 1 : 0;
  if (np && nk && links) { fc_link(&w, c->pad, c->keys, c->pad_side); links--; }
  if (n2 && links) { fc_link(&w, c->pad2, c->keys, c->pad2_side); links--; }
  for (; links > 0; links--) wput(&w, 0x123456u, 24);
  dev_end(&c->out, c->keys && (c->keys_first || !c->pad) ? c->keys->index : c->pad ? c->pad->index : 9, &w);
}
static void fc_receive(fchain *c, const uint8_t *d, int n, uint32_t now)
{
  rb_t r = { d + 6, n - 8, 0, 0 };
  const int to = d[5] & 0x3F, type = (int)rget(&r, 7), cmd = (int)rget(&r, 9);
  if (type == 0x01 && cmd == 1) { c->asked++; if (!c->no_topology) fc_topology(c, now); return; }
  const int first_keys = c->keys && (c->keys_first || !c->pad);
  if (c->pad && (to == c->pad->index || (to == 0 && !first_keys))) fp_receive(c->pad, d, n, now);
  else if (c->pad2 && to == c->pad2->index) fp_receive(c->pad2, d, n, now);
  else if (c->keys && (to == c->keys->index || (to == 0 && first_keys))) {
    uint8_t m[512]; memcpy(m, d, (size_t)n); m[5] = (uint8_t)c->keys->index;
    fk_receive(c->keys, m, n, now);
  } else c->wrong++;                                /* a message for a block that is not there */
}

static int fk_frame_is(const fkeys *k, int i, const char *hex)
{
  char got[80] = "";
  if (i < 0 || i >= k->frames_n) return 0;
  for (int b = 0; b < k->frame_len[i]; b++) snprintf(got + strlen(got), sizeof got - strlen(got), b ? " %02X" : "%02X", k->frames[i][b]);
  return !strcmp(got, hex);
}
static int fk_frame_inner(const fkeys *k, const char *hex)   /* a frame with this body was sent */
{
  for (int i = 0; i < k->frames_n; i++) {
    char got[80] = "";
    for (int b = 6; b < k->frame_len[i] - 2; b++) snprintf(got + strlen(got), sizeof got - strlen(got), b > 6 ? " %02X" : "%02X", k->frames[i][b]);
    if (!strcmp(got, hex)) return 1;
  }
  return 0;
}

#endif
