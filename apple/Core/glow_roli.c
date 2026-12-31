/* GlowCore – ROLI's instruments for a native host (include/glow_roli.h says what this is and who may call what).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 * The bit packing, the checksum and the message layouts follow ROLI's roli_blocks_basics (ISC, (c) 2020 ROLI Ltd).
 *
 * Plain C11 with its atomics; no Apple header. */
#include "glow_engine.h"
#include "include/glow_roli.h"
#include "ag_pad.h"                     /* (only their numbers: APAD_ASK_*, AGRID_*. The drivers themselves are the */
#include "ag_grid.h"                    /*  engine's own, reached through a copy's table) */
#include "glow_keys_bin.h"
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(GLOW_PAD_OFF == AGRID_OFF && GLOW_PAD_ON == AGRID_ON && GLOW_PAD_FAIL == AGRID_FAIL, "GLOW_PAD_* are ag_grid.h's AGRID_*");

#define AWAY_MS 3000u                   /* no tick for this long (the app was stopped): link again */

/* ==== SysEx on its way in ======================================================================================== */
#define SX_RING 8192u                   /* bytes waiting for the screens (a power of two): each message with its length */
struct glow_sx {
  /* the instrument's thread: the message being put together */
  uint8_t part[GLOW_SX_MAX];
  int part_n, open, over;
  /* its thread puts, the screens take */
  _Alignas(128) _Atomic uint32_t tail;
  _Alignas(128) _Atomic uint32_t head;
  _Alignas(128) _Atomic uint32_t lost;
  uint8_t q[SX_RING];
};

glow_sx *glow_sx_new(void)
{
  size_t size = (sizeof(glow_sx) + 127) / 128 * 128;
  glow_sx *s = (glow_sx *)aligned_alloc(128, size);
  if (s) memset(s, 0, size);
  return s;
}
void glow_sx_free(glow_sx *s) { free(s); }
uint32_t glow_sx_lost(const glow_sx *s) { return atomic_load_explicit(&s->lost, memory_order_relaxed); }

static void sx_done(glow_sx *s)                       /* a whole message: to the screens, or counted as lost */
{
  uint32_t n = (uint32_t)s->part_n;
  uint32_t t = atomic_load_explicit(&s->tail, memory_order_relaxed);
  uint32_t h = atomic_load_explicit(&s->head, memory_order_acquire);
  if (s->over || SX_RING - (t - h) < n + 2u) { atomic_fetch_add_explicit(&s->lost, 1u, memory_order_relaxed); return; }
  s->q[t & (SX_RING - 1u)] = (uint8_t)(n & 255u); s->q[(t + 1u) & (SX_RING - 1u)] = (uint8_t)(n >> 8);
  for (uint32_t i = 0; i < n; i++) s->q[(t + 2u + i) & (SX_RING - 1u)] = s->part[i];
  atomic_store_explicit(&s->tail, t + 2u + n, memory_order_release);
}
/* A SysEx packet: type 3 in the top four bits, then the group, what part of the message it is (0 all of it, 1 its
   start, 2 more, 3 its end), how many bytes it has (0..6), and the bytes, F0 and F7 left out. */
void glow_sx_ump(glow_sx *s, uint32_t w0, uint32_t w1)
{
  int part = (int)((w0 >> 20) & 15u), n = (int)((w0 >> 16) & 15u);
  if ((w0 >> 28) != 3u || part > 3 || n > 6) return;
  if (part == 0 || part == 1) { s->part[0] = 0xF0; s->part_n = 1; s->open = 1; s->over = 0; }
  else if (!s->open) return;                          /* (the middle of a message whose start was never seen) */
  const uint8_t b[6] = { (uint8_t)(w0 >> 8), (uint8_t)w0, (uint8_t)(w1 >> 24), (uint8_t)(w1 >> 16), (uint8_t)(w1 >> 8), (uint8_t)w1 };
  for (int i = 0; i < n; i++) {
    if (s->part_n < GLOW_SX_MAX - 1) s->part[s->part_n++] = b[i] & 0x7F; else s->over = 1;
  }
  if (part == 0 || part == 3) { s->part[s->part_n++] = 0xF7; s->open = 0; sx_done(s); }
}
int glow_sx_take(glow_sx *s, uint8_t *out, int cap)
{
  for (;;) {
    uint32_t h = atomic_load_explicit(&s->head, memory_order_relaxed);
    uint32_t t = atomic_load_explicit(&s->tail, memory_order_acquire);
    if (h == t) return 0;
    uint32_t n = (uint32_t)s->q[h & (SX_RING - 1u)] | (uint32_t)s->q[(h + 1u) & (SX_RING - 1u)] << 8;
    int fits = cap > 0 && n <= (uint32_t)cap;
    if (fits) for (uint32_t i = 0; i < n; i++) out[i] = s->q[(h + 2u + i) & (SX_RING - 1u)];
    atomic_store_explicit(&s->head, h + 2u + n, memory_order_release);
    if (fits) return (int)n;                          /* (one too long for the caller is passed over) */
  }
}
int glow_sx_words(const uint8_t *msg, int n, int group, uint32_t *words, int cap)
{
  if (n < 2 || msg[0] != 0xF0 || msg[n - 1] != 0xF7) return 0;
  int left = n - 2, at = 1, k = 0, first = 1;
  if (((left + 5) / 6 + (left ? 0 : 1)) * 2 > cap) return 0;
  do {
    int take = left > 6 ? 6 : left, last = left <= 6;
    uint32_t part = first ? (last ? 0u : 1u) : (last ? 3u : 2u);
    uint8_t b[6] = { 0, 0, 0, 0, 0, 0 };
    for (int i = 0; i < take; i++) b[i] = msg[at + i] & 0x7F;
    words[k++] = 3u << 28 | (uint32_t)(group & 15) << 24 | part << 20 | (uint32_t)take << 16 | (uint32_t)b[0] << 8 | b[1];
    words[k++] = (uint32_t)b[2] << 24 | (uint32_t)b[3] << 16 | (uint32_t)b[4] << 8 | b[5];
    at += take; left -= take; first = 0;
  } while (left > 0);
  return k;
}

/* ==== the grid as the screens paint it =========================================================================== */
static uint32_t mixed(uint32_t a, uint32_t b, double k)   /* k of the way from a to b */
{
  uint32_t c = 0;
  for (int sh = 0; sh <= 16; sh += 8)
    c |= (uint32_t)((double)((a >> sh) & 255u) * (1.0 - k) + (double)((b >> sh) & 255u) * k + 0.5) << sh;
  return c;
}
int glow_grid_at(const glow *g, int view, uint32_t *fill, int *kit)
{
  const glow_engine *e = glow_vw_(g, view);
  const int t = glow_view_of_(g, view), n = e->names.g_grid_n(), s = (int)e->g_get(GS_NOW_SOUND, t), key = (int)e->g_get(GS_KEY, 0);
  const int is_kit = n == 4;                          /* (a kit's grid is the engine's 4 x 4, as it plays it) */
  const uint32_t a = e->names.g_sound_col(s, 0), b = e->names.g_sound_col(s, 1);
  for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
    uint32_t c;
    if (is_kit) c = e->names.g_kit_col(s, y * 4 + x) & 0xFFFFFFu;
    else {
      const int note = e->names.g_grid_note(t, x, y);
      if (note < 0 || note > 127) c = 0;
      else if (e->names.g_is_root(note)) c = GLOW_GRID_ROOT;
      else if (!e->names.g_in_scale(note)) c = GLOW_GRID_OUT;
      else c = mixed(a, b, (double)(((note - key) % 12 + 12) % 12) / 12.0);   /* the sound's two colours round the octave from the key */
    }
    fill[y * n + x] = c;
  }
  if (kit) *kit = is_kit;
  return n;
}
int glow_grid(const glow *g, uint32_t *fill, int *kit) { return glow_grid_at(g, 0, fill, kit); }
/* Any track's, whatever is on view: the screens' own view is turned to it and back (their thread, so nobody sees it). */
int glow_grid_of(glow *g, int track, uint32_t *fill, int32_t *note, int *kit)
{
  const int was = glow_view_of_(g, 0), t = track < 0 ? 0 : track > 3 ? 3 : track;
  if (t != was) glow_view_at(g, 0, t);
  const glow_engine *e = glow_vw_(g, 0);
  const int n = glow_grid_at(g, 0, fill, kit);
  if (note) for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) note[y * n + x] = e->names.g_grid_note(t, x, y);
  if (t != was) glow_view_at(g, 0, was);
  return n;
}

/* ==== a Lightpad ================================================================================================== */
struct glow_pad {
  glow *g;
  const glow_engine *e;                 /* its view's copy of the engine: the driver's own state is there */
  int view;
  int on;                               /* a pad's port is there */
  int state, shows;                     /* as glow_pad_tick last told them */
  uint32_t last;                        /* the last tick or send */
  uint32_t painted; int painted_any;
  int shown;                            /* the track on the pad, -1 none yet */
  int have, have_n, have_kit; uint32_t have_fill[25];   /* the screen on the pad */
  int up, side;                         /* the side button's counts, as last read */
  int set, rel;                         /* what the playing engine was told of the pad */
  uint32_t t_link, t_heard;             /* when it was last linked; when it last said anything */
  int again;                            /* times it was linked afresh since it last showed the grid */
  int index;                            /* its number on a cable with other blocks, -1: alone on it (glow_cable) */
  const void *cable;                    /* the cable that has it (glow_cable), 0 none */
  glow_quads *quads;                    /* the chord pad, 0 none is offered; turned: it is on the pad now */
  glow_steer *steer;                    /* what lies behind the grid in place of the chord pad, 0: the chord pad does */
  int turned, mode; uint32_t mode_t;    /* mode: what the pad was told to be (1: a screen of ours), and when */
  int held;                             /* this press of the side button was told as held: its end is no tap */
  uint32_t lights[25];
};
#define PAD_HOLD_MS 500u                /* the side button down so long is held */
#define PAD_MODE_MS 2000u               /* a screen of ours is asked for again this often: a pad that started anew has its grid */
#define PAD_SILENT_MS 6000u             /* it answers something a few times a second: silent this long, it went or started anew
                                           (ROLI's own host gives a block up after as long) */
#define PAD_AGAIN_MS 5000u              /* a pad given up that is heard again is tried again: this long after it was last */
#define PAD_REFUSED_MS 30000u           /* linked if it had answered nothing, this long if it had taken no program; twice as
                                           long each time (32 times at most) */

glow_pad *glow_pad_new_at(glow *g, int view)
{
  if (view < 0 || view >= glow_views(g)) return 0;
  glow_pad *p = (glow_pad *)calloc(1, sizeof *p);
  if (!p) return 0;
  p->g = g; p->view = view; p->e = glow_vw_(g, view); p->shown = -1; p->index = -1;
  return p;
}
glow_pad *glow_pad_new(glow *g) { return glow_pad_new_at(g, 0); }
void glow_pad_free(glow_pad *p) { free(p); }
int glow_pad_view(const glow_pad *p) { return p->view; }

/* the playing copy: every channel the pad sends on is a finger; slide measured from where the finger landed (one
   setting of the engine's for every pad it has: glow_pad_told_) */
static void pad_engine(glow_pad *p, int set, int rel)
{
  p->set = set; p->rel = rel;
  glow_pad_told_(p->g, p->view, set, rel);
}
/* its fingers on the chord pad, by numbers no other pad's fingers have */
static int pad_finger(const glow_pad *p, int id) { return 0x100 * (p->view + 1) + id; }
static void pad_fingers_gone(glow_pad *p)
{
  if (p->quads) for (int i = 0; i < 16; i++) glow_quads_touch(p->quads, pad_finger(p, i), GLOW_QUADS_UP, 0, 0, 500, p->last);
  if (p->steer) for (int i = 0; i < 16; i++) glow_steer_touch(p->steer, pad_finger(p, i), GLOW_STEER_UP, 0, 0, 0, p->last);
}
static void pad_link(glow_pad *p, uint32_t ms)
{
  pad_fingers_gone(p);
  p->e->g_pad_link(1, ms);
  p->have = 0; p->mode = 0; p->shown = -1; p->last = ms; p->painted_any = 0; p->t_link = ms; p->t_heard = ms;
  p->up = p->e->g_pad_info(GPAD_UP_N); p->side = p->e->g_pad_info(GPAD_SIDE_N); p->held = 0;
}
static void pad_awake(glow_pad *p, uint32_t ms)
{
  if (ms - p->last > AWAY_MS) { p->e->g_pad_link(0, ms); pad_link(p, ms); }
  p->last = ms;
}
void glow_pad_attach(glow_pad *p, uint32_t ms)
{
  if (p->on) return;
  p->on = 1; p->again = 0;
  pad_link(p, ms);
}
void glow_pad_detach(glow_pad *p, uint32_t ms)
{
  if (!p->on) return;
  p->e->g_pad_link(0, ms);
  pad_fingers_gone(p);
  if (p->steer) glow_steer_let_go(p->steer);         /* (nobody could see or end what HOLD kept) */
  p->on = 0; p->index = -1;
  pad_engine(p, 0, 0);
}
static int pad_try_again(const glow_pad *p, uint32_t ms)
{
  const uint32_t since = ms - p->t_link; const int twice = p->again < 5 ? p->again : 5;
  if (p->e->g_pad_info(GPAD_STATE) == AGRID_FAIL) return since >= PAD_REFUSED_MS << twice;
  return p->e->g_pad_info(GPAD_ANSWERS) == APAD_ASK_NO && since >= PAD_AGAIN_MS << twice;
}
static int is_blocks(const uint8_t *m, int n)        /* a whole message of one of ROLI's blocks */
{
  return n >= 13 && m[0] == 0xF0 && !m[1] && m[2] == 0x21 && m[3] == 0x10 && m[4] == 0x77 && m[n - 1] == 0xF7 && (m[5] & 0x40);
}
void glow_pad_rx(glow_pad *p, const uint8_t *msg, int n, uint32_t ms)
{
  if (!p->on || n <= 0 || n > 256) return;
  if (is_blocks(msg, n)) {
    if (p->index >= 0 && (msg[5] & 0x3F) != p->index) return;     /* another block's, relayed on the same cable: its
                                                                      settings have the same numbers and other meanings */
    p->t_heard = ms;
    if (pad_try_again(p, ms)) {
      p->again++;
      p->e->g_pad_link(0, ms); pad_link(p, ms);
      return;
    }
  }
  memcpy(p->e->g_pad_io(), msg, (size_t)n);
  p->e->g_pad_rx(n, ms);
}
int glow_pad_next(glow_pad *p, uint32_t ms, uint8_t *out, int cap)
{
  if (!p->on) return 0;
  pad_awake(p, ms);
  int n = p->e->g_pad_tick(ms);
  if (n <= 0 || n > cap) return 0;
  memcpy(out, p->e->g_pad_io(), (size_t)n);
  if (p->index >= 0 && n > 5) out[5] = (uint8_t)(p->index & 0x3F);   /* (the driver writes to block 0, the one on the
                                                                         cable; the checksum does not cover the number) */
  return n;
}
/* a track's colour, as its grid shows it */
static uint32_t pad_colour(const glow_pad *p, int t)
{
  const uint32_t col = p->e->names.g_sound_col((int)p->e->g_get(GS_NOW_SOUND, t), 0) & 0xFFFFFFu;
  return col ? col : 0xFFBA41u;
}
/* the screen's grid on the pad (app.c's gw_grid, lightpad.js's paint): pad 0 is top left, the grid's row 0 at the
   bottom; a new track sweeps in from the side it came from */
static void pad_paint(glow_pad *p, int tracks)
{
  uint32_t fill[25] = { 0 }; int kit = 0;
  const int n = glow_grid_at(p->g, p->view, fill, &kit), t = glow_view_of_(p->g, p->view);
  if (p->have && n == p->have_n && kit == p->have_kit && t == p->shown && !memcmp(fill, p->have_fill, (size_t)(n * n) * sizeof fill[0])) return;
  const int nt = tracks > 0 ? tracks : 4;
  const int sweep = p->shown < 0 ? AGRID_DOWN : t != p->shown ? (t == (p->shown + 1) % nt ? AGRID_RIGHT : AGRID_LEFT) : AGRID_NONE;
  uint32_t *w = p->e->g_pad_words();
  for (int i = 0; i < 25; i++) w[i] = 0;
  for (int r = 0; r < n; r++) for (int c = 0; c < n; c++) w[(n - 1 - r) * n + c] = AGRID_OWN | fill[r * n + c];
  if (!kit) {
    p->e->g_pad_colours(GLOW_GRID_ROOT, pad_colour(p, t), GLOW_GRID_OUT);
  }
  p->e->g_pad_screen(n * n, sweep);
  p->have = 1; p->have_n = n; p->have_kit = kit; memcpy(p->have_fill, fill, sizeof fill); p->shown = t;
}
/* the chord pad on it, or Steer: the pad draws our lights and tells every touch (ag_grid.h agrid_mode) */
static void pad_quads(glow_pad *p, uint32_t ms, int paint)
{
  int t[5];
  if (!p->mode || ms - p->mode_t >= PAD_MODE_MS) {
    if (!p->mode) p->have = 0;
    p->e->g_pad_mode(1); p->mode = 1; p->mode_t = ms;
  }
  while (p->e->g_pad_touch(t)) {
    if (p->steer) glow_steer_touch(p->steer, pad_finger(p, t[1] & 15), t[0], t[2], t[3], t[4], ms);
    else glow_quads_touch(p->quads, pad_finger(p, t[1] & 15), t[0], t[2], t[3], t[4], ms);
  }
  if (!paint) return;
  uint32_t w[25];
  if (p->steer) glow_steer_lights(p->steer, pad_colour(p, glow_view_of_(p->g, p->view)), w); else glow_quads_lights(p->quads, ms, w);
  if (p->have && !memcmp(w, p->lights, sizeof w)) return;
  memcpy(p->lights, w, sizeof w);
  uint32_t *out = p->e->g_pad_words();
  for (int i = 0; i < 25; i++) out[i] = AGRID_OWN | w[i];
  p->e->g_pad_screen(25, p->have ? AGRID_NONE : AGRID_DOWN);
  p->have = 1; p->shown = -1;
}
static void pad_grid_again(glow_pad *p)
{
  int t[5];
  p->e->g_pad_mode(0); p->mode = 0; p->have = 0; p->shown = -1;
  while (p->e->g_pad_touch(t)) {}
  pad_fingers_gone(p);
}
void glow_pad_quads(glow_pad *p, glow_quads *q)
{
  if (q == p->quads) return;
  if (p->mode) pad_grid_again(p);
  p->quads = q;
  if (!q) p->turned = 0;
}
void glow_pad_steer(glow_pad *p, glow_steer *s)
{
  if (s == p->steer) return;
  pad_fingers_gone(p);                              /* (those that are down have to land again; and nobody ticks that one now) */
  if (p->steer) glow_steer_tick(p->steer, p->last + 1000);
  p->steer = s;
}
void glow_pad_turn(glow_pad *p, int on) { p->turned = on && p->quads; }
int glow_pad_turned(const glow_pad *p) { return p->turned; }
static int pad_shows_now(const glow_pad *p, int st)
{
  if (!p->on) return GLOW_SHOWS_NOTHING;
  if (st == AGRID_ON) return GLOW_SHOWS_LIT;
  return st == AGRID_FAIL || p->e->g_pad_info(GPAD_ANSWERS) == APAD_ASK_NO ? GLOW_SHOWS_PLAYS : GLOW_SHOWS_WAIT;
}
int glow_pad_tick(glow_pad *p, uint32_t ms, int tracks)
{
  int flags = 0, st = GLOW_PAD_OFF;
  if (p->on) {
    pad_awake(p, ms);
    st = p->e->g_pad_info(GPAD_STATE);
    if (st == AGRID_ON && ms - p->t_heard >= PAD_SILENT_MS) {     /* gone quiet with our grid on it: linked afresh */
      p->e->g_pad_link(0, ms); pad_link(p, ms);
      st = p->e->g_pad_info(GPAD_STATE);
    }
    if (st == AGRID_ON) p->again = 0;
    if (st == AGRID_ON && p->quads && !p->held && p->e->g_pad_info(GPAD_HELD) && ms - (uint32_t)p->e->g_pad_info(GPAD_T_DOWN) >= PAD_HOLD_MS) {
      p->held = 1; flags |= GLOW_PAD_HELD;
    }
    const int paint = !p->painted_any || ms - p->painted >= 40u;   /* (25 times a second) */
    const int quads = p->turned && p->e->g_pad_info(GPAD_VERSION) >= AGRID_SCREENS;
    if (st != AGRID_ON) { p->have = 0; if (p->mode) { p->mode = 0; pad_fingers_gone(p); } }
    else {
      if (!quads && p->mode) pad_grid_again(p);
      if (paint) { p->painted = ms; p->painted_any = 1; }
      if (quads) pad_quads(p, ms, paint); else if (paint) pad_paint(p, tracks);
    }
    /* the side button: AFTERGLOW GRID reports it pressed and let go; ROLI's own program changes its grid with it */
    const int up = p->e->g_pad_info(GPAD_UP_N), side = p->e->g_pad_info(GPAD_SIDE_N);
    if (up != p->up) { p->up = up; if (st == AGRID_ON && !p->held) flags |= GLOW_PAD_SIDE; p->held = 0; }
    if (side != p->side) { p->side = side; if (st != AGRID_ON) flags |= GLOW_PAD_SIDE; }
    const int ans = p->e->g_pad_info(GPAD_ANSWERS), set = ans == APAD_ASK_YES || ans == APAD_ASK_API;
    pad_engine(p, set, set && p->e->g_pad_info(GPAD_GOT_SLIDE_MODE) == 2);
  }
  if (p->steer) glow_steer_tick(p->steer, ms);
  if (p->quads) glow_quads_tick(p->quads, ms);       /* (a colour is let go a moment after its finger) */
  const int shows = pad_shows_now(p, st);
  if (st != p->state || shows != p->shows) { p->state = st; p->shows = shows; flags |= GLOW_PAD_CHANGED; }
  return flags;
}
int glow_pad_state(const glow_pad *p) { return p->on ? p->e->g_pad_info(GPAD_STATE) : GLOW_PAD_OFF; }
int glow_pad_shows(const glow_pad *p) { return pad_shows_now(p, glow_pad_state(p)); }
int glow_pad_info(const glow_pad *p, int i) { return i == GLOW_PAD_TOLD_LINK ? p->set : i == GLOW_PAD_TOLD_SLIDE ? p->rel : p->e->g_pad_info(i); }

/* ==== BLOCKS messages, for any block (the Lightpad's driver has its own, to block 0) ============================= */
/* What an encoder writes: its bits and a frame's eight bytes. A setting, a question, a command or an event is SX_SMALL
   bytes at the most; a change to a block's memory up to SX_BIG. The sizes stand in the parameters (out[static ..]), so
   that a compiler refuses an array too small for the message: nothing else bounds what is written to out. */
#define SX_SMALL 24
#define SX_BIG 256
typedef struct { uint8_t b[SX_BIG - 8]; int n, bits; } bw_t;
static void bw_put(bw_t *w, uint32_t v, int n)        /* the low n bits of v, low bits first, 7 to a byte */
{
  while (n > 0) {
    if (!w->bits) { if (w->n >= (int)sizeof w->b) return; w->b[w->n++] = 0; }
    int take = 7 - w->bits; if (take > n) take = n;
    w->b[w->n - 1] |= (uint8_t)((v & ((1u << take) - 1u)) << w->bits);
    v >>= take; n -= take; w->bits += take; if (w->bits >= 7) w->bits = 0;
  }
}
static uint8_t cks(const uint8_t *p, int n)
{
  uint8_t c = (uint8_t)n;
  for (int i = 0; i < n; i++) c = (uint8_t)(c + c * 2 + p[i]);
  return c & 0x7F;
}
static int bw_frame(int index, const bw_t *w, uint8_t *out)
{
  static const uint8_t H[5] = { 0xF0, 0x00, 0x21, 0x10, 0x77 };
  int n = 0;
  for (int i = 0; i < 5; i++) out[n++] = H[i];
  out[n++] = (uint8_t)(index & 0x3F);
  for (int i = 0; i < w->n; i++) out[n++] = w->b[i];
  out[n++] = cks(w->b, w->n);
  out[n++] = 0xF7;
  return n;
}
static int enc_set(int index, int item, int32_t v, uint8_t out[static SX_SMALL])   /* setConfig */
{
  bw_t w = { { 0 }, 0, 0 };
  bw_put(&w, 0x10, 7); bw_put(&w, 0, 4); bw_put(&w, (uint32_t)item, 8); bw_put(&w, (uint32_t)v, 32);
  return bw_frame(index, &w, out);
}
static int enc_ask(int index, int item, uint8_t out[static SX_SMALL])   /* requestConfig */
{
  bw_t w = { { 0 }, 0, 0 };
  bw_put(&w, 0x10, 7); bw_put(&w, 1, 4); bw_put(&w, 0, 32); bw_put(&w, (uint32_t)item, 8);
  return bw_frame(index, &w, out);
}
static int enc_sync(int index, uint8_t out[static SX_SMALL])       /* requestFactorySync: every setting it has */
{
  bw_t w = { { 0 }, 0, 0 };
  bw_put(&w, 0x10, 7); bw_put(&w, 2, 4);
  return bw_frame(index, &w, out);
}
static int enc_topology(uint8_t out[static SX_SMALL])              /* requestTopology, of the block the host is on */
{
  bw_t w = { { 0 }, 0, 0 };
  bw_put(&w, 0x01, 7); bw_put(&w, 1, 9);
  return bw_frame(0, &w, out);
}
static int enc_command(int index, int cmd, uint8_t out[static SX_SMALL])   /* 0 beginAPIMode, 2 endAPIMode, 3 ping */
{
  bw_t w = { { 0 }, 0, 0 };
  bw_put(&w, 0x01, 7); bw_put(&w, (uint32_t)cmd, 9);
  return bw_frame(index, &w, out);
}
static int enc_event(int index, uint32_t a, uint32_t b, uint32_t c, uint8_t out[static SX_SMALL])   /* into a program's handleMessage */
{
  bw_t w = { { 0 }, 0, 0 };
  bw_put(&w, 0x03, 7); bw_put(&w, a, 32); bw_put(&w, b, 32); bw_put(&w, c, 32);
  return bw_frame(index, &w, out);
}
/* sharedDataChange: what makes have into want in a block's memory, as much of it as one message holds; have is brought
   up to what was sent. -> the message's length, 0: they are the same */
static void bw_skip(bw_t *w, int n)
{
  while (n > 0) {
    const int k = n > 255 ? 255 : n;
    if (k > 15) { bw_put(w, 3, 3); bw_put(w, (uint32_t)k, 8); } else { bw_put(w, 2, 3); bw_put(w, (uint32_t)k, 4); }
    n -= k;
  }
}
static int enc_memory(int index, int packet, uint8_t *have, const uint8_t *want, int size, uint8_t out[static SX_BIG])
{
  bw_t w = { { 0 }, 0, 0 };
  int at = 0, end = 0, any = 0;                       /* end: where the block's own place in its memory is */
  bw_put(&w, 0x02, 7); bw_put(&w, (uint32_t)packet & 1023u, 16);
  for (;;) {
    while (at < size && have[at] == want[at]) at++;
    if (at >= size) break;
    const int room = ((int)sizeof w.b - w.n) * 7 - 21 - (at - end) / 255 * 11 - 11;   /* (the end's bits, the skip's, a byte's) */
    if (room < 9 + 3) break;
    int n = 1, same = 0;                              /* a run, over gaps of a byte or two: a skip costs as much */
    for (int i = at + 1; i < size && n + same < room / 9 && same < 3; i++) {
      if (have[i] == want[i]) same++; else { n += same + 1; same = 0; }
    }
    bw_skip(&w, at - end);
    bw_put(&w, 4, 3);
    for (int i = 0; i < n; i++) { bw_put(&w, want[at + i], 8); bw_put(&w, i < n - 1, 1); have[at + i] = want[at + i]; }
    at += n; end = at; any = 1;
  }
  bw_put(&w, at >= size, 3);                          /* (1: the last of a change, 0: more follows) */
  return any ? bw_frame(index, &w, out) : 0;
}
static int enc_clear(int index, int packet, int size, uint8_t out[static SX_BIG])   /* a block's whole memory to zeros */
{
  bw_t w = { { 0 }, 0, 0 };
  bw_put(&w, 0x02, 7); bw_put(&w, (uint32_t)packet & 1023u, 16);
  for (int n; size > 0; size -= n) { n = size > 255 ? 255 : size; bw_put(&w, 7, 3); bw_put(&w, (uint32_t)n, 8); bw_put(&w, 0, 8); }
  bw_put(&w, 1, 3);
  return bw_frame(index, &w, out);
}
typedef struct { const uint8_t *d; int n, i, b; } br_t;
static uint32_t br_get(br_t *r, int n)
{
  uint32_t v = 0; int s = 0;
  while (n > 0 && r->i < r->n) {
    int take = 7 - r->b; if (take > n) take = n;
    v |= (uint32_t)((r->d[r->i] >> r->b) & ((1u << take) - 1u)) << s;
    s += take; n -= take; r->b += take;
    if (r->b >= 7) { r->b = 0; r->i++; }
  }
  return v;
}
static int br_left(const br_t *r) { return (r->n - r->i) * 7 - r->b; }

/* ==== a LUMI keyboard ============================================================================================= */
/* What AFTERGLOW keeps on it. The mode and a mode's colour scheme are looked at once, when it links: the scale's and
   the root's colours show only in a mode whose scheme is User, so a mode that has it is chosen, and only when none has
   is mode 1's scheme changed. After that the keyboard's own mode button is the person's.
   Each mode also has a switch for its keys' bend and one for their pressure (ROLI's Enable Pitch Bend and Enable
   Pressure, 102 and 103 + 7 a mode; off in ROLI's own table of defaults), and by ROLI's account the keyboard sends
   none of it with one off, whatever its MIDI mode. A real one (a ROLI Piano M, firmware 1.3.9, 17 December 2026) told
   the bend on in one mode of four and the pressure in two, and the bend off in the mode it was in: its keys would have
   bent nothing through AFTERGLOW, and nothing would have said why (nobody played it that day: `rolitap lights` is to
   show it). So the mode it is in once it has linked gets both as the app wants them (glow_keys_touch: on, until said
   otherwise), once. */
enum { K_MIDI, K_BEND, K_SCALE, K_KEY, K_COL, K_ROOT, K_MODE, K_SCHEME, K_BENDS, K_PRESS, K_N };
#define K_NONE INT32_MIN
#define K_GAP_MS 25u                    /* between two messages (the link's room is the fingers') */
#define K_FIRST_MS 600u                 /* after the link: let it settle */
#define K_SETTLE_MS 150u                /* a setting goes out when it has stood this long (a knob on its way is not written) */
#define K_AGAIN_MS 500u                 /* and one setting is written at most twice a second: a LUMI keeps them in flash */
#define K_SCHEME_USER 1

/* ---- AFTERGLOW KEYS on it (pad/AfterglowKeys.littlefoot): a light for every key -------------------------------------
   ROLI's way with a program, as the Lightpad's driver (app/ag_grid.c): API mode, the program and its heap written
   into the block's memory a packet at a time, each acknowledged before the next, a ping a second. The heap says what
   every note looks like, and only the bytes that change are sent. */
#define KL_AREA 7200                    /* a block's program and heap */
#define KL_HEAP 385                     /* the part of the heap written: the program's notes, lights, palette and dimming */
#define KL_LIGHT 128
#define KL_PALETTE 256
#define KL_DIM 384
#define KL_TRACK 28                     /* the palette's last four: the tracks' colours, for what sounds */
#define KL_DIMMED 150                   /* how far the resting keys are dimmed (255: dark) */
#define KL_AGAIN_MS 250u
#define KL_TRIES 20
#define KL_SILENT_MS 6000u              /* nothing acknowledged for so long: it went, or started anew */
typedef struct {
  int want, state, version, starts;     /* asked for; GLOW_LIGHTS_* */
  int step, packet, acked, hellos;      /* acked: the last packet it acknowledged, -1 none yet */
  int flight, flight_n, tries;          /* the packet that waits for its acknowledgement, -1 none */
  int other;                            /* heartbeats in a row that named another packet than our last */
  uint32_t t_state, t_sent, t_ping, t_heard, packets, resends;
  uint8_t out[SX_BIG];
  uint8_t have[KEYS_BIN_N + KL_HEAP], mem[KEYS_BIN_N + KL_HEAP];
} lights_t;

struct glow_keys {
  glow *g;
  const glow_engine *e;
  int on, state;
  int told_state, told_shows;           /* as glow_keys_tick last told them */
  uint32_t last, t_link, t_tx, t_ask, t_sync, t_rest;
  int asks, syncs, moded;
  int synced, rest_at, rest_pass;       /* its sync is through; where the asking for the rest is, and which round */
  int index, battery, charging;
  char serial[17], version[16];
  int32_t want[K_N], sent[K_N], got[K_N], found[K_N];
  int32_t scheme[4], scheme_found[4];
  int32_t touch[4][2], touch_found[4][2];   /* each mode's two switches: its keys' bend, their pressure */
  int32_t brightness;
  int scheme_mode;                      /* the mode whose scheme K_SCHEME is (-1: none wanted) */
  int touch_mode;                       /* the mode whose switches K_BENDS and K_PRESS are (-1: not known yet) */
  int touch_want[2];                    /* as the app wants them: 1 on, 0 off, -1 as the keyboard has them */
  uint32_t t_want[K_N], t_set[K_N];
  uint8_t check[K_N];                   /* asked again after it was written */
  uint32_t n_read, n_written, n_sent, n_heard;
  int track;                            /* the track whose sound it shows, -1: the one on view */
  lights_t li;
};
static const uint8_t K_ID[K_N] = { GLOW_LUMI_MIDI_MODE, GLOW_LUMI_BEND, GLOW_LUMI_SCALE, GLOW_LUMI_KEY, GLOW_LUMI_COLOUR,
                                   GLOW_LUMI_ROOT_COLOUR, GLOW_LUMI_MODE, GLOW_LUMI_SCHEME };

glow_keys *glow_keys_new(glow *g)
{
  glow_keys *k = (glow_keys *)calloc(1, sizeof *k);
  if (!k) return 0;
  k->g = g; k->e = glow_ui_(g); k->index = -1; k->scheme_mode = -1; k->track = -1; k->touch_mode = -1;
  k->touch_want[0] = 1; k->touch_want[1] = 1;
  return k;
}
void glow_keys_free(glow_keys *k) { free(k); }
void glow_keys_track(glow_keys *k, int track) { k->track = track < 0 ? -1 : track > 3 ? 3 : track; }

static void lights_to(lights_t *l, int state, uint32_t ms) { l->state = state; l->t_state = ms; l->step = 0; l->tries = 0; l->flight = -1; l->other = 0; }
static int lights_run(const glow_keys *k) { return k->li.state >= GLOW_LIGHTS_API && k->li.state <= GLOW_LIGHTS_ON; }
void glow_keys_lights(glow_keys *k, int on) { k->li.want = on != 0; if (on) k->li.starts = 0; }
/* the mode whose switches are set is looked for anew; until then neither is written or asked for */
static void touch_unseat(glow_keys *k)
{
  k->touch_mode = -1;
  for (int j = 0; j < 2; j++) { k->want[K_BENDS + j] = K_NONE; k->check[K_BENDS + j] = 0; }
}
void glow_keys_touch(glow_keys *k, int bend, int press)
{
  const int b = bend < 0 ? -1 : bend != 0, p = press < 0 ? -1 : press != 0;
  if (b == k->touch_want[0] && p == k->touch_want[1]) return;
  k->touch_want[0] = b; k->touch_want[1] = p;
  touch_unseat(k);                                    /* (a person's word: for the mode the keyboard is in now) */
}

static void keys_link(glow_keys *k, uint32_t ms)
{
  lights_to(&k->li, GLOW_LIGHTS_NO, ms);
  k->li.starts = 0; k->li.version = 0; k->li.packets = 0; k->li.resends = 0;
  for (int i = 0; i < K_N; i++) {
    k->want[i] = K_NONE; k->sent[i] = K_NONE; k->got[i] = GLOW_KEYS_UNKNOWN; k->found[i] = GLOW_KEYS_UNKNOWN;
    k->t_want[i] = ms; k->t_set[i] = ms - K_AGAIN_MS; k->check[i] = 0;
  }
  for (int m = 0; m < 4; m++) { k->scheme[m] = GLOW_KEYS_UNKNOWN; k->scheme_found[m] = GLOW_KEYS_UNKNOWN; }
  for (int m = 0; m < 4; m++) for (int j = 0; j < 2; j++) { k->touch[m][j] = GLOW_KEYS_UNKNOWN; k->touch_found[m][j] = GLOW_KEYS_UNKNOWN; }
  k->brightness = GLOW_KEYS_UNKNOWN;
  k->state = GLOW_KEYS_ASKING; k->index = -1; k->battery = -1; k->charging = 0; k->serial[0] = 0; k->version[0] = 0;
  k->asks = 0; k->syncs = 0; k->moded = 0; k->scheme_mode = -1; k->touch_mode = -1;
  k->synced = 0; k->rest_at = 0; k->rest_pass = 0;
  k->last = ms; k->t_link = ms; k->t_tx = ms; k->t_ask = ms - 1000u; k->t_sync = ms - 2000u; k->t_rest = ms;
  k->n_read = 0; k->n_written = 0;
}
void glow_keys_attach(glow_keys *k, uint32_t ms)
{
  if (k->on) return;
  k->on = 1;
  keys_link(k, ms);
}
void glow_keys_detach(glow_keys *k, uint32_t ms)
{
  (void)ms;
  k->on = 0; k->state = GLOW_KEYS_OFF;
}
static void keys_awake(glow_keys *k, uint32_t ms)    /* back after a while: another app may have set it meanwhile */
{
  if (ms - k->last > AWAY_MS) keys_link(k, ms);
  k->last = ms;
}

static int key_of(int item)                          /* a setting's place among the ones kept, -1: not one */
{
  for (int i = 0; i < K_SCHEME; i++) if (K_ID[i] == item) return i;
  return -1;
}
static int scheme_of(int item)                       /* the mode whose colour scheme the setting is, -1: not one */
{
  return item >= GLOW_LUMI_SCHEME && item < GLOW_LUMI_SCHEME + 28 && (item - GLOW_LUMI_SCHEME) % 7 == 0 ? (item - GLOW_LUMI_SCHEME) / 7 : -1;
}
static int touch_of(int item, int *j)                 /* the mode whose switch the setting is, -1: not one (*j: 0 its keys' bend, 1 their pressure) */
{
  const int d = item - GLOW_LUMI_BENDS;
  if (d < 0 || d >= 28 || d % 7 > 1) return -1;
  *j = d % 7;
  return d / 7;
}
static int item_of(const glow_keys *k, int i)         /* a kept setting's number on the keyboard */
{
  if (i == K_SCHEME) return GLOW_LUMI_SCHEME + 7 * k->scheme_mode;
  if (i == K_BENDS || i == K_PRESS) return GLOW_LUMI_BENDS + (i - K_BENDS) + 7 * k->touch_mode;
  return K_ID[i];
}
static void keys_config(glow_keys *k, int item, int32_t v)
{
  int j = 0;
  const int i = key_of(item), m = scheme_of(item), t = touch_of(item, &j);
  if (item == GLOW_LUMI_BRIGHTNESS) k->brightness = v;
  if (i >= 0) k->got[i] = v;
  else if (m >= 0) { k->scheme[m] = v; if (m == k->scheme_mode) k->got[K_SCHEME] = v; }
  else if (t >= 0) { k->touch[t][j] = v; if (t == k->touch_mode) k->got[K_BENDS + j] = v; }
  else return;
  k->n_read = k->n_read + 1u;
}
/* it told what it has: that is what it had before AFTERGLOW wrote anything, and where its modes are decided */
static void keys_read(glow_keys *k)
{
  if (k->state != GLOW_KEYS_READING) return;
  for (int i = 0; i < K_SCHEME; i++) k->found[i] = k->got[i];
  for (int m = 0; m < 4; m++) k->scheme_found[m] = k->scheme[m];
  for (int m = 0; m < 4; m++) for (int j = 0; j < 2; j++) k->touch_found[m][j] = k->touch[m][j];
  k->state = GLOW_KEYS_ON;
}
static void lights_ack(lights_t *l, int packet, uint32_t ms)
{
  l->acked = packet; l->t_heard = ms;
  if (l->flight >= 0 && packet == l->flight) l->flight = -1;
  /* its heartbeat names the last packet it got: another than ours, twice running, and its memory is not ours any more */
  l->other = l->state == GLOW_LIGHTS_ON && l->flight < 0 && packet != l->packet ? l->other + 1 : 0;
}
void glow_keys_rx(glow_keys *k, const uint8_t *m, int n, uint32_t ms)
{
  if (!k->on || n < 13 || m[0] != 0xF0 || m[1] || m[2] != 0x21 || m[3] != 0x10 || m[4] != 0x77 || m[n - 1] != 0xF7 || !(m[5] & 0x40)) return;
  if (cks(m + 6, n - 8) != m[n - 2]) return;
  const int from = m[5] & 0x3F;
  br_t r = { m + 6, n - 8, 0, 0 };
  br_get(&r, 32);                                     /* (its time) */
  k->n_heard = k->n_heard + 1u;
  while (br_left(&r) >= 7) {
    const int t = (int)br_get(&r, 7);
    if (!t) break;
    if (t == 0x02) {                                  /* a packet acknowledged, or the last one again: its heartbeat */
      const int packet = (int)br_get(&r, 10);
      if (k->index >= 0 && from == k->index) lights_ack(&k->li, packet, ms);
    }
    else if (t == 0x28) {                             /* a program's own message */
      const uint32_t a = br_get(&r, 32); br_get(&r, 32);
      const uint32_t c = br_get(&r, 32);
      if (k->index >= 0 && from == k->index && a == 0x504F4E47u && k->li.state == GLOW_LIGHTS_HELLO) {   /* PONG */
        k->li.version = (int)c; k->li.starts = 0;
        lights_to(&k->li, GLOW_LIGHTS_ON, ms);
      }
    }
    else if (t == 0x01 || t == 0x04) {                /* the topology: the blocks there, each with its serial and number */
      br_get(&r, 8);                                  /* (ROLI's protocol version) */
      const int nd = (int)br_get(&r, 7);
      const int nc = (int)br_get(&r, 8);
      int lumi = 0, any = 0;
      for (int d = 0; d < nd && br_left(&r) >= 16 * 7 + 13; d++) {
        char s[17];
        for (int i = 0; i < 16; i++) { uint32_t c = br_get(&r, 7); s[i] = (char)(c >= 32u && c < 127u ? c : '?'); }
        s[16] = 0;
        const int idx = (int)br_get(&r, 7), batt = (int)br_get(&r, 5), chg = (int)br_get(&r, 1);
        if (k->state != GLOW_KEYS_ASKING) {            /* linked: the same keyboard, told again (a cable asks every
                                                         half a minute, as ROLI's host does), says how full it is now */
          if (k->index >= 0 && !memcmp(s, k->serial, sizeof s)) { k->battery = batt; k->charging = chg; }
          continue;
        }
        if (lumi) continue;
        if (!any) memcpy(k->serial, s, sizeof s);     /* (what answered, if it is no LUMI) */
        any = 1;
        if (s[0] == 'L' && s[1] == 'K' && s[2] == 'B') {
          lumi = 1; memcpy(k->serial, s, sizeof s); k->index = idx; k->battery = batt; k->charging = chg;
        }
      }
      if (k->state == GLOW_KEYS_ASKING && any) k->state = lumi ? GLOW_KEYS_READING : GLOW_KEYS_OTHER;
      for (int c = 0; c < nc && br_left(&r) >= 24; c++) br_get(&r, 24);   /* (which block's side touches which: not ours) */
    }
    else if (t == 0x06 || t == 0x07) {                /* a block's firmware version, or its name */
      const int idx = (int)br_get(&r, 7), len = (int)br_get(&r, 7);
      if (br_left(&r) < 7 * len) break;
      for (int i = 0; i < len; i++) {
        uint32_t c = br_get(&r, 7);
        if (t == 0x06 && idx == k->index && i < (int)sizeof k->version - 1) { k->version[i] = (char)(c >= 32u && c < 127u ? c : 0); k->version[i + 1] = 0; }
      }
    }
    else if (t == 0x18) {                             /* settings, of the block the message is from */
      const int cmd = (int)br_get(&r, 4), ours = k->index >= 0 && from == k->index;
      if (cmd == 4) { int id = (int)br_get(&r, 8); int32_t v = (int32_t)br_get(&r, 32); br_get(&r, 32); br_get(&r, 32); if (ours) keys_config(k, id, v); }
      else if (cmd == 0) { int id = (int)br_get(&r, 8); int32_t v = (int32_t)br_get(&r, 32); if (ours) keys_config(k, id, v); }
      else if (cmd == 7) { if (ours && k->syncs) k->synced = 1; }  /* that was all it tells of itself */
      else if (cmd != 9) break;
    }
    else if (t >= 0x10 && t <= 0x15) {                /* ROLI's own word of a finger (from 0x13 with its speed): read
                                                         past by its size in ROLI's protocol, for what stands behind
                                                         it in the packet (an acknowledged packet, a setting) is ours */
      if (br_left(&r) < (t >= 0x13 ? 66 : 42)) break;
      br_get(&r, 10); br_get(&r, 32);
      if (t >= 0x13) br_get(&r, 24);
    }
    else if (t == 0x20 || t == 0x21) {                /* a button of its own, down or up: read past (5 its time, 12 which) */
      if (br_left(&r) < 17) break;
      br_get(&r, 17);
    }
    else break;                                       /* (nothing else is known: the rest of the packet is left) */
  }
}

/* What its sync leaves out is asked for, a setting at a time. A real one (a ROLI Piano M, firmware 1.3.9, 17 December
   2026) told ten settings in one sync, and neither its mode, its modes' colour schemes, its bend range nor its
   brightness, and answered each of those within a hundredth of a second when asked; a quarter of an hour later its sync
   told thirty-two, those and its modes' switches among them. Twice round at most; then on, without what it would not
   tell. */
static const uint8_t K_REST[] = { GLOW_LUMI_MIDI_MODE, GLOW_LUMI_BEND, GLOW_LUMI_SCALE, GLOW_LUMI_KEY, GLOW_LUMI_COLOUR, GLOW_LUMI_ROOT_COLOUR,
                                  GLOW_LUMI_MODE, GLOW_LUMI_BRIGHTNESS, GLOW_LUMI_SCHEME, GLOW_LUMI_SCHEME + 7, GLOW_LUMI_SCHEME + 14,
                                  GLOW_LUMI_SCHEME + 21, GLOW_LUMI_BENDS, GLOW_LUMI_PRESS, GLOW_LUMI_BENDS + 7, GLOW_LUMI_PRESS + 7,
                                  GLOW_LUMI_BENDS + 14, GLOW_LUMI_PRESS + 14, GLOW_LUMI_BENDS + 21, GLOW_LUMI_PRESS + 21 };
#define K_RESTS ((int)sizeof K_REST)
#define K_REST_MS 300u                  /* for the answers of a round */
static int keys_told(const glow_keys *k, int item)
{
  int j = 0;
  const int i = key_of(item), m = scheme_of(item), t = touch_of(item, &j);
  if (item == GLOW_LUMI_BRIGHTNESS) return k->brightness != GLOW_KEYS_UNKNOWN;
  if (t >= 0) return k->touch[t][j] != GLOW_KEYS_UNKNOWN;
  return i >= 0 ? k->got[i] != GLOW_KEYS_UNKNOWN : m >= 0 && k->scheme[m] != GLOW_KEYS_UNKNOWN;
}
static int keys_rest(glow_keys *k, uint32_t ms, uint8_t out[static SX_SMALL])   /* -> the next question's length, 0: none now */
{
  for (;;) {
    while (k->rest_at < K_RESTS && keys_told(k, K_REST[k->rest_at])) k->rest_at++;
    if (k->rest_at < K_RESTS) { k->t_rest = ms; return enc_ask(k->index, K_REST[k->rest_at++], out); }
    int untold = 0;
    for (int j = 0; j < K_RESTS; j++) untold |= !keys_told(k, K_REST[j]);
    if (!untold || (k->rest_pass >= 1 && ms - k->t_rest >= K_REST_MS)) { keys_read(k); return 0; }
    if (ms - k->t_rest < K_REST_MS) return 0;         /* (its answers are on their way) */
    k->rest_pass++; k->rest_at = 0;                   /* once more, for what it has not told */
  }
}

/* what it has, as far as is known: what it told, else what it was last given */
static int32_t keys_has(const glow_keys *k, int i) { return k->got[i] != GLOW_KEYS_UNKNOWN ? k->got[i] : k->sent[i]; }
/* A setting is written when it is neither what the keyboard told nor what it was last given. So nothing is ever written
   twice running: a keyboard that will not take a value is not asked over and over, and what a person changes on the
   keyboard itself, or another app does, stays until AFTERGLOW wants something new. */
static int keys_due(const glow_keys *k, int i) { return k->want[i] != K_NONE && k->sent[i] != k->want[i] && k->got[i] != k->want[i]; }
static void keys_want(glow_keys *k, int i, int32_t v, uint32_t ms)
{
  if (k->want[i] == v) return;
  k->want[i] = v; k->t_want[i] = ms;
}
/* its modes, once it told them: a mode that shows the two colours */
static void keys_modes(glow_keys *k, uint32_t ms)
{
  if (k->moded || k->state != GLOW_KEYS_ON) return;
  k->moded = 1;
  const int32_t act = k->got[K_MODE];
  if (act < 0 || act > 3 || k->scheme[act] == GLOW_KEYS_UNKNOWN) return;   /* (it did not tell: its modes are left alone) */
  if (k->scheme[act] == K_SCHEME_USER) return;
  touch_unseat(k);                                    /* (it is taken to another mode: that one's switches are the ones to set) */
  for (int m = 0; m < 4; m++) if (k->scheme[m] == K_SCHEME_USER) { keys_want(k, K_MODE, m, ms - K_SETTLE_MS); return; }
  k->scheme_mode = 0; k->got[K_SCHEME] = k->scheme[0];
  keys_want(k, K_SCHEME, K_SCHEME_USER, ms - K_SETTLE_MS);
  keys_want(k, K_MODE, 0, ms - K_SETTLE_MS);
}
/* The switches of the mode it is in: the one keys_modes takes it to where that is on its way, else the one it told.
   That mode is looked for once a link (and again when the app says anew what it wants): after that the keyboard's own
   mode button is the person's, and the mode it leads to keeps its switches. Never a switch the keyboard did not tell. */
static void keys_touch(glow_keys *k, uint32_t ms)
{
  if (k->state != GLOW_KEYS_ON) return;
  if (k->touch_mode < 0) {
    const int32_t m = keys_due(k, K_MODE) ? k->want[K_MODE] : keys_has(k, K_MODE);
    if (m < 0 || m > 3) return;                       /* (it did not tell its mode: its switches are left alone) */
    k->touch_mode = (int)m;
    for (int j = 0; j < 2; j++) { k->got[K_BENDS + j] = k->touch[m][j]; k->sent[K_BENDS + j] = K_NONE; k->check[K_BENDS + j] = 0; }
  }
  for (int j = 0; j < 2; j++) {
    if (k->touch_want[j] < 0 || k->touch[k->touch_mode][j] == GLOW_KEYS_UNKNOWN) k->want[K_BENDS + j] = K_NONE;
    else keys_want(k, K_BENDS + j, k->touch_want[j], ms - K_SETTLE_MS);
  }
}
/* what every key should look like now: resting in the scale's colours (or a kit's, a drum a colour, as the engine lays
   them over the notes), and lit where something sounds, as loud as it is */
static int lit(float amp)                             /* 0 .. 7, about 6 dB a step */
{
  static const float STEP[7] = { 0.004f, 0.008f, 0.016f, 0.032f, 0.063f, 0.125f, 0.25f };
  int n = 0;
  while (n < 7 && amp >= STEP[n]) n++;
  return n;
}
static void lights_paint(glow_keys *k, int t, int s, int kit, int key)
{
  const glow_engine *e = k->e;
  uint8_t *rest = k->li.mem + KEYS_BIN_N, *light = rest + KL_LIGHT, *dim = rest + KL_DIM;
  uint32_t pal[32] = { 0 };
  memset(rest, 0, 256);
  if (kit) for (int i = 0; i < 16; i++) pal[1 + i] = e->names.g_kit_col(s, i) & 0xFFFFFFu;
  else {
    const uint32_t a = e->names.g_sound_col(s, 0), b = e->names.g_sound_col(s, 1);
    pal[1] = GLOW_GRID_ROOT;
    for (int i = 1; i < 12; i++) pal[1 + i] = mixed(a, b, (double)i / 12.0);   /* (as the grid: glow_grid) */
  }
  for (int i = 0; i < 4; i++) pal[KL_TRACK + i] = mixed(e->names.g_sound_col((int)e->g_get(GS_NOW_SOUND, i), 0), 0xFFFFFFu, 0.25);
  for (int n = 0; n < 128; n++) {
    if (kit) rest[n] = (uint8_t)(1 + ((n - 36) & 15));
    else if (e->names.g_in_scale(n)) rest[n] = (uint8_t)(1 + ((n - key) % 12 + 12) % 12);
  }
  const float *v = glow_snap_(k->g) + GLOW_SNAP_VOICES;
  const int voices = (int)e->g_get(GS_N_VOICES, 0);
  for (int i = 0; i < voices; i++, v += GLOW_SNAP_VOICE) {
    const int vt = (int)v[0], level = lit(v[5]);
    if (vt < 0 || vt > 3 || !level) continue;
    if (kit != e->names.g_sound_is_kit((int)e->g_get(GS_NOW_SOUND, vt)) || (kit && vt != t)) continue;   /* (drums say nothing on
                                                                                                          a scale's keys) */
    const int note = (int)v[1] - (kit ? 0 : 12 * glow_oct_(k->g, vt));   /* (the key that plays it: its own track's octave
                                                                            is added to a key, as agp_note_pos takes it off) */
    for (int n = kit ? (note & 15) : note; n < 128; n += kit ? 16 : 128) {
      if (n < 0) break;
      const int was = light[n] >> 5, mine = (light[n] & 31) == KL_TRACK + t;
      if (vt == t ? !mine || level > was : !mine && level > was) light[n] = (uint8_t)(level << 5 | (KL_TRACK + vt));
    }
  }
  for (int i = 0; i < 32; i++) for (int b = 0; b < 3; b++) rest[KL_PALETTE + 4 * i + b] = (uint8_t)(pal[i] >> (8 * b));
  *dim = KL_DIMMED;
}
static int firmware_takes_lights(const char *v)        /* 1.3.0 or later */
{
  int part[2] = { 0, 0 };
  for (int i = 0; i < 2 && *v; i++, v += *v == '.') while (*v >= '0' && *v <= '9') part[i] = part[i] * 10 + (*v++ - '0');
  return part[0] > 1 || (part[0] == 1 && part[1] >= 3);
}
static int lights_send(lights_t *l, int n, const uint8_t *out, uint32_t ms)   /* a packet: kept until it is acknowledged */
{
  memcpy(l->out, out, (size_t)n);
  l->flight = l->packet; l->flight_n = n; l->tries = 1; l->t_sent = ms; l->packets++;
  return n;
}
static int lights_next(glow_keys *k, uint32_t ms, uint8_t out[static SX_BIG])   /* -> the next message's length, 0: none now */
{
  lights_t *l = &k->li;
  if (l->state == GLOW_LIGHTS_OFF) { lights_to(l, GLOW_LIGHTS_NO, ms); return enc_command(k->index, 2, out); }
  if (l->state == GLOW_LIGHTS_NO || l->state == GLOW_LIGHTS_FAIL) return 0;
  if (l->state > GLOW_LIGHTS_API && (ms - l->t_heard >= KL_SILENT_MS || l->other >= 2)) { lights_to(l, l->starts < 3 ? GLOW_LIGHTS_API : GLOW_LIGHTS_FAIL, ms); return 0; }
  if (l->state > GLOW_LIGHTS_API && ms - l->t_ping >= 1000u) { l->t_ping = ms; return enc_command(k->index, 3, out); }
  if (l->flight >= 0) {
    if (ms - l->t_sent < KL_AGAIN_MS) return 0;
    if (l->tries >= KL_TRIES) { lights_to(l, GLOW_LIGHTS_FAIL, ms); return enc_command(k->index, 2, out); }
    l->tries++; l->t_sent = ms; l->resends++;
    memcpy(out, l->out, (size_t)l->flight_n);
    return l->flight_n;
  }
  switch (l->state) {
  case GLOW_LIGHTS_API:                               /* endAPIMode, beginAPIMode, then its last packet's number */
    if (l->step == 0) { l->step = 1; l->starts++; l->acked = -1; return enc_command(k->index, 2, out); }
    if (l->step == 1) { l->step = 2; l->t_ping = ms; return enc_command(k->index, 0, out); }
    if (l->acked < 0) {
      if (ms - l->t_state >= 4000u) { lights_to(l, GLOW_LIGHTS_FAIL, ms); return enc_command(k->index, 2, out); }
      if (ms - l->t_ping < 400u) return 0;
      l->t_ping = ms;
      return enc_command(k->index, 3, out);
    }
    l->packet = (l->acked + 1) & 1023;
    memset(l->have, 0, sizeof l->have); memcpy(l->mem, KEYS_BIN, KEYS_BIN_N);
    lights_to(l, GLOW_LIGHTS_LOAD, ms);
    return lights_send(l, enc_clear(k->index, l->packet, KL_AREA, out), out, ms);
  case GLOW_LIGHTS_LOAD: case GLOW_LIGHTS_ON: {
    l->packet = (l->packet + 1) & 1023;
    const int n = enc_memory(k->index, l->packet, l->have, l->mem, (int)sizeof l->mem, out);
    if (n) return lights_send(l, n, out, ms);
    l->packet = (l->packet + 1023) & 1023;            /* (nothing to send: the number is not used up) */
    if (l->state == GLOW_LIGHTS_LOAD) { lights_to(l, GLOW_LIGHTS_HELLO, ms); l->hellos = 0; l->t_sent = ms - 500u; }
    return 0;
  }
  case GLOW_LIGHTS_HELLO:                             /* does it run? PING -> PONG */
    if (ms - l->t_sent < 500u) return 0;
    if (l->hellos >= 6) { lights_to(l, GLOW_LIGHTS_FAIL, ms); return enc_command(k->index, 2, out); }
    l->t_sent = ms; l->hellos++;
    return enc_event(k->index, 0x50494E47u, (uint32_t)l->hellos, 0, out);
  }
  return 0;
}
/* started once the keyboard told what it has, so that what it had is known before anything else happens to it */
static void lights_follow(glow_keys *k, uint32_t ms)
{
  lights_t *l = &k->li;
  if (l->want && l->state == GLOW_LIGHTS_NO && k->state == GLOW_KEYS_ON && firmware_takes_lights(k->version)) lights_to(l, GLOW_LIGHTS_API, ms);
  if (!l->want && l->state == GLOW_LIGHTS_FAIL) lights_to(l, GLOW_LIGHTS_NO, ms);
  if (!l->want && lights_run(k)) lights_to(l, GLOW_LIGHTS_OFF, ms);
}
static int keys_in_step(const glow_keys *k)
{
  if (k->state != GLOW_KEYS_ON || (lights_run(k) && k->li.state != GLOW_LIGHTS_ON)) return 0;
  for (int i = 0; i < K_N; i++) if (k->want[i] != K_NONE && keys_has(k, i) != k->want[i]) return 0;
  return 1;
}
static int keys_shows_now(const glow_keys *k)
{
  switch (k->on ? k->state : GLOW_KEYS_OFF) {
  case GLOW_KEYS_ASKING: case GLOW_KEYS_READING: return GLOW_SHOWS_WAIT;
  case GLOW_KEYS_ON: return keys_in_step(k) ? GLOW_SHOWS_LIT : GLOW_SHOWS_WAIT;
  case GLOW_KEYS_OTHER: case GLOW_KEYS_SILENT: return GLOW_SHOWS_PLAYS;
  default: return GLOW_SHOWS_NOTHING;
  }
}
int glow_keys_tick(glow_keys *k, uint32_t ms)
{
  if (k->on) {
    /* AFTERGLOW's scales in ROLI's numbers (as ag_pad.c apad_scale_id), and what a full bend means (ag_play.h: AUTO 48, 2, 12, 24, 48, 96) */
    static const uint8_t SCALE[19] = { 0, 1, 7, 8, 10, 2, 4, 5, 6, 18, 9, 11, 12, 3, 13, 14, 15, 16, 17 }, BEND[6] = { 48, 2, 12, 24, 48, 96 };
    keys_awake(k, ms);
    const glow_engine *e = k->e;
    const int t = k->track >= 0 ? k->track : glow_view_(k->g), s = (int)e->g_get(GS_NOW_SOUND, t), kit = e->names.g_sound_is_kit(s);
    const int sc = (int)e->g_get(GS_SCALE, 0), key = (int)e->g_get(GS_KEY, 0), b = glow_bend_(k->g);
    keys_want(k, K_MIDI, glow_mpe_(k->g) == 2 ? 2 : 1, ms);
    keys_want(k, K_BEND, BEND[b >= 0 && b < 6 ? b : 0], ms);
    lights_follow(k, ms);
    if (lights_run(k)) lights_paint(k, t, s, kit, key);
    const int own = k->li.want && (k->state != GLOW_KEYS_ON || lights_run(k));   /* (a light a key: the settings that light it are let be) */
    if (own) for (int i = K_SCALE; i <= K_SCHEME; i++) k->want[i] = K_NONE;
    else {
      keys_want(k, K_SCALE, kit ? 18 : SCALE[sc >= 0 && sc < 19 ? sc : 9], ms);   /* (a kit: every key a drum, every key lit) */
      keys_want(k, K_KEY, kit ? 0 : (key % 12 + 12) % 12, ms);
      keys_want(k, K_COL, (int32_t)(0xFF000000u | (e->names.g_sound_col(s, 0) & 0xFFFFFFu)), ms);
      keys_want(k, K_ROOT, (int32_t)(0xFF000000u | GLOW_GRID_ROOT), ms);
      keys_modes(k, ms);
    }
    keys_touch(k, ms);                                /* (with a light a key too: how its keys answer is no light) */
  }
  const int st = k->on ? k->state : GLOW_KEYS_OFF, shows = keys_shows_now(k);
  if (st == k->told_state && shows == k->told_shows) return 0;
  k->told_state = st; k->told_shows = shows;
  return 1;
}
int glow_keys_next(glow_keys *k, uint32_t ms, uint8_t *out, int cap)
{
  if (!k->on || cap < SX_SMALL) return 0;
  keys_awake(k, ms);
  if (ms - k->t_link < K_FIRST_MS || ms - k->t_tx < K_GAP_MS) return 0;
  int n = 0;
  if (k->state == GLOW_KEYS_ASKING) {                 /* what are you? Six times, half a second apart */
    if (ms - k->t_ask < 500u) return 0;
    if (k->asks >= 6) { k->state = GLOW_KEYS_SILENT; return 0; }
    n = enc_topology(out); k->asks++; k->t_ask = ms;
  } else if (k->state == GLOW_KEYS_READING) {         /* what have you? All it tells of itself, asked for twice at most */
    if (!k->synced) {
      if (k->syncs && k->n_read && ms - k->t_sync >= 1200u) k->synced = 1;   /* (it told, and never said that was all) */
      else if (ms - k->t_sync < 2000u) return 0;
      else if (k->syncs >= 2) k->synced = 1;          /* (it tells nothing of itself: every setting is asked for) */
      else { n = enc_sync(k->index, out); k->syncs++; k->t_sync = ms; }
    }
    if (k->synced) n = keys_rest(k, ms, out);         /* then the rest, one by one; then it is on */
  } else if (k->state == GLOW_KEYS_ON) {
    for (int i = 0; i < K_N && !n; i++) {
      if (!keys_due(k, i) || ms - k->t_want[i] < K_SETTLE_MS || ms - k->t_set[i] < K_AGAIN_MS) continue;
      if (i >= K_BENDS && k->touch_mode < 0) continue;            /* (never a switch of no mode) */
      n = enc_set(k->index, item_of(k, i), k->want[i], out);
      k->sent[i] = k->want[i]; k->got[i] = GLOW_KEYS_UNKNOWN;    /* (until it tells: it is asked below) */
      k->t_set[i] = ms; k->check[i] = 1; k->n_written = k->n_written + 1u;
      if (i == K_SCHEME) k->scheme[k->scheme_mode] = k->want[i];
      if (i == K_BENDS || i == K_PRESS) k->touch[k->touch_mode][i - K_BENDS] = k->want[i];
    }
    for (int i = 0; i < K_N && !n; i++) {             /* and read back what was written, once it has had a moment */
      if (!k->check[i] || ms - k->t_set[i] < 100u) continue;
      k->check[i] = 0;
      if (i >= K_BENDS && k->touch_mode < 0) continue;
      n = enc_ask(k->index, item_of(k, i), out);
    }
    if (!n && cap >= SX_BIG) n = lights_next(k, ms, out);
  }
  if (n) { k->t_tx = ms; k->n_sent = k->n_sent + 1u; }
  return n;
}
int glow_keys_state(const glow_keys *k) { return k->on ? k->state : GLOW_KEYS_OFF; }
int glow_keys_shows(const glow_keys *k) { return keys_shows_now(k); }
const char *glow_keys_serial(const glow_keys *k) { return k->serial; }
const char *glow_keys_version(const glow_keys *k) { return k->version; }
int glow_keys_info(const glow_keys *k, int i)
{
  switch (i) {
  case GLOW_KEYS_INDEX: return k->index;
  case GLOW_KEYS_BATTERY: return k->battery;
  case GLOW_KEYS_CHARGING: return k->charging;
  case GLOW_KEYS_READ: return (int)k->n_read;
  case GLOW_KEYS_WRITTEN: return (int)k->n_written;
  case GLOW_KEYS_SENT: return (int)k->n_sent;
  case GLOW_KEYS_HEARD: return (int)k->n_heard;
  case GLOW_KEYS_IN_STEP: return keys_in_step(k);
  case GLOW_KEYS_LIGHTS: return k->li.state;
  case GLOW_KEYS_LIGHTS_VERSION: return k->li.version;
  case GLOW_KEYS_PACKETS: return (int)k->li.packets;
  case GLOW_KEYS_RESENDS: return (int)k->li.resends;
  }
  return 0;
}
int32_t glow_keys_found(const glow_keys *k, int item)
{
  int j = 0;
  const int i = key_of(item), m = scheme_of(item), t = touch_of(item, &j);
  return i >= 0 ? k->found[i] : m >= 0 ? k->scheme_found[m] : t >= 0 ? k->touch_found[t][j] : GLOW_KEYS_UNKNOWN;
}
int32_t glow_keys_has(const glow_keys *k, int item)
{
  int j = 0;
  const int i = key_of(item), m = scheme_of(item), t = touch_of(item, &j);
  if (item == GLOW_LUMI_BRIGHTNESS) return k->brightness;
  if (i >= 0) { const int32_t v = keys_has(k, i); return v == K_NONE ? GLOW_KEYS_UNKNOWN : v; }
  return m >= 0 ? k->scheme[m] : t >= 0 ? k->touch[t][j] : GLOW_KEYS_UNKNOWN;
}

/* ==== what is on a cable ========================================================================================== */
/* ROLI's blocks snap together, and only one of them is on the cable (or the air): the others' messages go through it.
   Its topology names them all, each with its serial, whose first letters say what it is whatever a person named it,
   and the number its messages carry. As ROLI's own host does (roli_blocks_basics ConnectedDeviceGroup): asked up to
   four times a second apart, again every half a minute, and a list that cannot be whole is not believed. */
#define CB_ASK_MS 1000u
#define CB_ASKS 4
#define CB_AGAIN_MS 30000u
#define CB_PADS GLOW_CABLE_PADS
/* a Lightpad of the cable's with its driver: whose it is (its serial, "" while only the port's name says there is one),
   and whether the driver has so far written to the block on the cable (block 0), which that Lightpad then is */
typedef struct { glow_pad *pad; char serial[20]; int first; } cpad_t;
_Static_assert(sizeof ((cpad_t *)0)->serial == sizeof ((glow_block *)0)->serial, "a driver's serial is a block's, byte for byte");
struct glow_cable {
  glow *g;
  glow_pad *pool[CB_PADS]; int pool_n;  /* the engine's Lightpad drivers, shared by its cables: one may be taken for each
                                           Lightpad here while it is free */
  cpad_t lp[CB_PADS];                   /* the Lightpads driven now (pad 0: none in this place) */
  int turn, sided, held;                /* whose turn it is to send; whose side button the last tick saw tapped, and held, a bit each */
  glow_keys *keys; int keys_on, keys_track;
  int src, named, on, changed;
  int asks; uint32_t t_link, t_ask, t_known, t_last;
  int known, n, next_n, next_links, links;   /* its blocks; the ones of a list on its way in, and its connections */
  glow_block block[GLOW_BLOCKS], next[GLOW_BLOCKS];
  glow_link link[GLOW_LINKS], next_link[GLOW_LINKS];
};
glow_cable *glow_cable_new(glow *g, glow_pad *pad, int src, int named)
{
  glow_cable *c = (glow_cable *)calloc(1, sizeof *c);
  if (!c) return 0;
  c->g = g; c->src = src; c->named = named; c->keys_track = -1;
  if (pad) c->pool[c->pool_n++] = pad;
  return c;
}
void glow_cable_more(glow_cable *c, glow_pad *pad)
{
  for (int i = 0; i < c->pool_n; i++) if (c->pool[i] == pad) return;
  if (c->pool_n < CB_PADS) c->pool[c->pool_n++] = pad;
}
static void cable_notes_off(glow_cable *c) { glow_source(c->g, c->src, 0); glow_source(c->g, c->src, 1); }
static void cable_pad_off(glow_cable *c, cpad_t *s, uint32_t ms)
{
  if (!s->pad) return;
  glow_pad_detach(s->pad, ms);
  s->pad->cable = 0; s->pad = 0; s->serial[0] = 0; c->changed = 1;
}
static void cable_pads_off(glow_cable *c, uint32_t ms) { for (int i = 0; i < CB_PADS; i++) cable_pad_off(c, &c->lp[i], ms); }
static void cable_keys_off(glow_cable *c, uint32_t ms)
{
  if (!c->keys_on) return;
  glow_keys_detach(c->keys, ms);
  c->keys_on = 0; c->changed = 1;
}
void glow_cable_free(glow_cable *c)
{
  if (!c) return;
  for (int i = 0; i < CB_PADS; i++) if (c->lp[i].pad) cable_pad_off(c, &c->lp[i], c->lp[i].pad->last);
  glow_keys_free(c->keys);
  free(c);
}
static const glow_block *cable_find(const glow_cable *c, int kind)
{
  for (int i = 0; i < c->n; i++) if (c->block[i].kind == kind) return &c->block[i];
  return 0;
}
/* a driver for a Lightpad that has none: one of the engine's that no cable has, into a place that is free */
static cpad_t *cable_pad_on(glow_cable *c, const char *serial, uint32_t ms)
{
  cpad_t *s = 0; glow_pad *pad = 0;
  for (int i = CB_PADS - 1; i >= 0; i--) if (!c->lp[i].pad) s = &c->lp[i];
  for (int i = c->pool_n - 1; i >= 0; i--) if (!c->pool[i]->cable) pad = c->pool[i];
  if (!s || !pad) return 0;
  s->pad = pad; s->first = 1; pad->cable = c;
  strncpy(s->serial, serial, sizeof s->serial - 1); s->serial[sizeof s->serial - 1] = 0;
  glow_pad_attach(pad, ms); c->changed = 1;
  return s;
}
/* the drivers follow what is there: by its name until it told, then by what it told. Every Lightpad among the blocks
   gets a driver while the engine has one free, and keeps it for as long as it is there (by its serial). */
static void cable_follow(glow_cable *c, uint32_t ms)
{
  const glow_block *lumi = cable_find(c, GLOW_BLOCK_LUMI);
  const int want_keys = c->known ? lumi != 0 : c->named == GLOW_CABLE_LUMI;
  int gone = 0;
  if (!c->known) {                                    /* (nothing told yet: no driver here has a serial) */
    const int want_pad = c->named == GLOW_CABLE_LIGHTPAD;
    int has = 0;
    for (int i = 0; i < CB_PADS; i++) has |= c->lp[i].pad != 0;
    if (want_pad && !has) cable_pad_on(c, "", ms);
  } else {
    const glow_block *want[CB_PADS]; cpad_t *of[CB_PADS] = { 0 }; int nw = 0;
    for (int i = 0; i < c->n && nw < CB_PADS; i++) if (c->block[i].kind == GLOW_BLOCK_LIGHTPAD) want[nw++] = &c->block[i];
    for (int i = 0; i < CB_PADS; i++) {               /* the ones driven: whose are they now? */
      cpad_t *s = &c->lp[i]; int j = -1;
      if (!s->pad) continue;
      if (!s->serial[0]) j = nw && !of[0] ? 0 : -1;   /* (taken by the port's name: the first Lightpad it tells of) */
      else for (int k = 0; k < nw; k++) if (!of[k] && !strcmp(s->serial, want[k]->serial)) { j = k; break; }
      if (j < 0) { cable_pad_off(c, s, ms); gone = 1; continue; }
      of[j] = s;
      if (!s->serial[0]) { memcpy(s->serial, want[j]->serial, sizeof s->serial); s->serial[sizeof s->serial - 1] = 0; c->changed = 1; }
    }
    for (int k = 0; k < nw; k++) {
      cpad_t *s = of[k] ? of[k] : cable_pad_on(c, want[k]->serial, ms);
      if (!s) continue;                               /* (more Lightpads than the engine has drivers: it keeps its own) */
      const int index = c->n > 1 ? want[k]->index : -1, first = want[k] == &c->block[0];
      if (index != s->pad->index) {                   /* another block was snapped on or taken off, or it moved along */
        if (!first || !s->first) { glow_pad_detach(s->pad, ms); glow_pad_attach(s->pad, ms); }   /* (the one on the
                                                         cable is the same pad by either number: nothing starts anew) */
        s->pad->index = index; c->changed = 1;
      }
      s->first = first;
    }
  }
  if (gone) cable_notes_off(c);
  if (!want_keys) { if (c->keys_on) { cable_keys_off(c, ms); cable_notes_off(c); } return; }
  if (c->keys_on && lumi && glow_keys_state(c->keys) != GLOW_KEYS_ASKING
      && (glow_keys_info(c->keys, GLOW_KEYS_INDEX) != lumi->index || strcmp(glow_keys_serial(c->keys), lumi->serial))) cable_keys_off(c, ms);
  if (!c->keys_on) {
    if (!c->keys) { c->keys = glow_keys_new(c->g); if (c->keys) glow_keys_track(c->keys, c->keys_track); }
    if (c->keys) { glow_keys_attach(c->keys, ms); c->keys_on = 1; c->changed = 1; }
  }
}
void glow_cable_attach(glow_cable *c, uint32_t ms)
{
  if (c->on) return;
  c->on = 1; c->known = 0; c->n = 0; c->asks = 0; c->next_n = 0; c->next_links = 0; c->links = 0;
  c->t_link = ms; c->t_last = ms; c->t_ask = ms - CB_ASK_MS;
  cable_follow(c, ms);
}
void glow_cable_detach(glow_cable *c, uint32_t ms)
{
  if (!c->on) return;
  cable_pads_off(c, ms); cable_keys_off(c, ms);
  c->on = 0; c->known = 0; c->n = 0; c->links = 0; c->changed = 1;
}
static int block_kind(const char *s)                 /* by its serial, as ROLI's host tells them */
{
  if (s[0] == 'L' && s[1] == 'P' && (s[2] == 'B' || s[2] == 'M')) return GLOW_BLOCK_LIGHTPAD;
  if (s[0] == 'L' && s[1] == 'K' && s[2] == 'B') return GLOW_BLOCK_LUMI;
  if (s[0] == 'S' && s[1] == 'B' && s[2] == 'B') return GLOW_BLOCK_SEABOARD;
  return GLOW_BLOCK_OTHER;
}
static void cable_list(glow_cable *c, uint32_t ms)    /* a whole list came in */
{
  if (!c->next_n || c->next_links < c->next_n - 1) return;       /* (one that cannot be: it is asked for again) */
  const int links = c->next_links < GLOW_LINKS ? c->next_links : GLOW_LINKS;
  if (!c->known || c->n != c->next_n || memcmp(c->block, c->next, (size_t)c->next_n * sizeof c->block[0])
      || c->links != links || memcmp(c->link, c->next_link, (size_t)links * sizeof c->link[0])) c->changed = 1;
  memcpy(c->block, c->next, sizeof c->block);
  memcpy(c->link, c->next_link, sizeof c->link);
  c->n = c->next_n; c->links = links; c->known = 1; c->asks = 0; c->t_known = ms;
}
static void cable_read(glow_cable *c, const uint8_t *m, int n, uint32_t ms)
{
  if (!is_blocks(m, n) || cks(m + 6, n - 8) != m[n - 2]) return;
  br_t r = { m + 6, n - 8, 0, 0 };
  br_get(&r, 32);
  const int t = (int)br_get(&r, 7);                   /* (a list is the first thing in its message, when there is one) */
  if (t == 0x05) { cable_list(c, ms); return; }       /* the end of a list in several messages */
  if (t != 0x01 && t != 0x04) return;
  br_get(&r, 8);
  const int nd = (int)br_get(&r, 7), nc = (int)br_get(&r, 8);
  if (br_left(&r) < nd * (16 * 7 + 13) + nc * 24) return;
  if (t == 0x01) { memset(c->next, 0, sizeof c->next); memset(c->next_link, 0, sizeof c->next_link); c->next_n = 0; c->next_links = 0; }
  for (int d = 0; d < nd; d++) {
    glow_block b; memset(&b, 0, sizeof b);
    for (int i = 0; i < 16; i++) { const uint32_t ch = br_get(&r, 7); b.serial[i] = (char)(ch >= 32u && ch < 127u ? ch : '?'); }
    b.index = (int32_t)br_get(&r, 7); b.battery = (int32_t)br_get(&r, 5); b.charging = (int32_t)br_get(&r, 1);
    b.kind = block_kind(b.serial);
    if (c->next_n < GLOW_BLOCKS) c->next[c->next_n++] = b;
  }
  for (int k = 0; k < nc; k++) {                      /* which block's edge touches which: a block's number and the place on
                                                         its edge, twice */
    glow_link l;
    l.a = (int32_t)br_get(&r, 7); l.a_port = (int32_t)br_get(&r, 5); l.b = (int32_t)br_get(&r, 7); l.b_port = (int32_t)br_get(&r, 5);
    if (c->next_links < GLOW_LINKS) c->next_link[c->next_links] = l;
    c->next_links++;
  }
  if (nd < 6 && nc < 24) cable_list(c, ms);           /* (a full message: more follow, then the end) */
}
void glow_cable_rx(glow_cable *c, const uint8_t *msg, int n, uint32_t ms)
{
  if (!c->on) return;
  cable_read(c, msg, n, ms);
  cable_follow(c, ms);
  for (int i = 0; i < CB_PADS; i++) if (c->lp[i].pad) glow_pad_rx(c->lp[i].pad, msg, n, ms);   /* (each takes its own block's) */
  if (c->keys_on) glow_keys_rx(c->keys, msg, n, ms);
}
int glow_cable_next(glow_cable *c, uint32_t ms, uint8_t *out, int cap)
{
  int n = 0;
  if (!c->on || cap < SX_SMALL) return 0;
  if (ms - c->t_link >= K_FIRST_MS && ms - c->t_ask >= CB_ASK_MS && c->asks < CB_ASKS && (!c->known || ms - c->t_known >= CB_AGAIN_MS)) {
    c->t_ask = ms; c->asks++;
    return enc_topology(out);
  }
  for (int k = 0; k < CB_PADS && !n; k++) {           /* the Lightpads in turn: none waits for another's program */
    const int i = (c->turn + k) % CB_PADS;
    if (!c->lp[i].pad) continue;
    n = glow_pad_next(c->lp[i].pad, ms, out, cap);
    if (n) c->turn = (i + 1) % CB_PADS;
  }
  if (!n && c->keys_on) n = glow_keys_next(c->keys, ms, out, cap);
  return n;
}
int glow_cable_tick(glow_cable *c, uint32_t ms, int tracks)
{
  int flags = 0;
  if (c->on) {
    if (ms - c->t_last > AWAY_MS) { c->asks = 0; c->t_known = ms - CB_AGAIN_MS; }
    c->t_last = ms;
    cable_follow(c, ms);
    c->sided = c->held = 0;
    for (int i = 0; i < CB_PADS; i++) {
      if (!c->lp[i].pad) continue;
      const int f = glow_pad_tick(c->lp[i].pad, ms, tracks);
      if (f & GLOW_PAD_SIDE) c->sided |= 1 << i;
      if (f & GLOW_PAD_HELD) c->held |= 1 << i;
      flags |= f;
    }
    if (c->keys_on && glow_keys_tick(c->keys, ms)) flags |= GLOW_PAD_CHANGED;
  }
  if (c->changed) { c->changed = 0; flags |= GLOW_PAD_CHANGED; }
  return flags;
}
glow_pad *glow_cable_pad(const glow_cable *c)
{
  for (int i = 0; i < CB_PADS; i++) if (c->lp[i].pad) return c->lp[i].pad;
  return 0;
}
glow_pad *glow_cable_pad_at(const glow_cable *c, int i) { return i >= 0 && i < CB_PADS ? c->lp[i].pad : 0; }
const char *glow_cable_pad_serial(const glow_cable *c, int i) { return i >= 0 && i < CB_PADS && c->lp[i].pad ? c->lp[i].serial : ""; }
int glow_cable_sided(const glow_cable *c) { return c->sided; }
int glow_cable_held(const glow_cable *c) { return c->held; }
glow_keys *glow_cable_keys(const glow_cable *c) { return c->keys_on ? c->keys : 0; }
void glow_cable_keys_track(glow_cable *c, int track) { c->keys_track = track; if (c->keys) glow_keys_track(c->keys, track); }
int glow_cable_links(const glow_cable *c) { return c->links; }
int glow_cable_link(const glow_cable *c, int i, glow_link *out)
{
  if (i < 0 || i >= c->links) return 0;
  *out = c->link[i];
  return 1;
}
/* Which side of the keyboard a block is on. ROLI counts a block's connectors clockwise from its top left corner
   (roli_blocks_basics, BlockModels): a keyboard's are 0 and 1 on its left edge, 2 to 5 along its top, 6 and 7 on its
   right edge. A block snapped onto another one is on the side that one is on. */
static int cable_at(const glow_cable *c, int index)
{
  for (int i = 0; i < c->n; i++) if (c->block[i].index == index) return i;
  return -1;
}
int glow_cable_side(const glow_cable *c, int block)
{
  int keys = -1, side[GLOW_BLOCKS] = { 0 }, seen[GLOW_BLOCKS] = { 0 };
  if (block < 0 || block >= c->n) return 0;
  for (int i = 0; i < c->n; i++) if (c->block[i].kind == GLOW_BLOCK_LUMI) { if (keys >= 0) return 0; keys = i; }   /* (two keyboards: which one?) */
  if (keys < 0 || keys == block) return 0;
  seen[keys] = 1;
  for (int pass = 0; pass < c->n; pass++)
    for (int k = 0; k < c->links; k++) {
      const glow_link *l = &c->link[k];
      int a = cable_at(c, l->a), b = cable_at(c, l->b), pa = l->a_port;
      if (a < 0 || b < 0 || seen[a] == seen[b]) continue;
      if (seen[b]) { const int t = a; a = b; b = t; pa = l->b_port; }   /* a is the one whose side is known */
      seen[b] = 1;
      side[b] = a == keys ? (pa == 0 || pa == 1 ? -1 : pa == 6 || pa == 7 ? 1 : 0) : side[a];
    }
  return side[block];
}
int glow_cable_blocks(const glow_cable *c) { return c->n; }
int glow_cable_block(const glow_cable *c, int i, glow_block *out)
{
  if (i < 0 || i >= c->n) return 0;
  *out = c->block[i];
  return 1;
}
