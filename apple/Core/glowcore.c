/* GlowCore – AFTERGLOW's engine for a native host (include/glowcore.h says what this is and who may call what).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * Plain C11 with its atomics; no Apple header, no lock, and on the audio thread no allocation and no system call. */
#include "glow_engine.h"
#include "ag_play.h"                     /* PE_LINK_LOST */
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#define Q_DEFAULT 32                    /* the engine's own step (AG_SUB): the least it makes at a time */
#define Q_MAX 256                       /* AG_BLOCK */
#define RING 1024                       /* events a port holds between two blocks (a power of two) */
#define RT_EVENTS 512                   /* messages of the host's own list in one block */
#define SNAP_MAX 512                    /* floats in a picture, at most (g_snap_len says how many: 278 now) */
#define CACHE 128                       /* bytes no two threads' counters share (Apple's chips: 128) */
#define FAR_NS 2000000000ull            /* an event stamped further ahead than this is not on our clock: it plays at once */
#define POSTS 120                       /* the player's events the engine takes before a block (ag_play.c holds 128 and
                                           drops the rest without a word): more wait for the next 32 frames */

_Static_assert(GLOW_SEAT_PLACE == AGB_SOUNDS && AG_TRACKS * AG_SAYS == 16, "a lane for every slot, place and player");
_Static_assert(GLOW_FX_PLACES == AG_FX_PLACES && GLOW_CHAIN == AG_CHAIN, "the effects' places are the engine's");
#define SLOTS AGB_SOUNDS                /* a person's own sounds in the engine (glow_build.h) */
#define HOLDS (SLOTS + AG_FX_PLACES)    /* the slots, and after them the effects' own places (ag_engine.h ag_fx_place) */
#define SLOT_ZONES (AGB_ZONES / AGB_SOUNDS)
#define SLOT_SAMPLES (AGB_SAMPLES / AGB_SOUNDS)
#define SYNTH_WAVES 11                  /* the waves a synth voice may name: none, four shapes, six wavetables
                                           (app/ag_sounds.h W_WT + app/ag_wt.h FPW_TABLES; the engine checks again) */
#define SONG_PIECE 1024                 /* bytes of the song copied out with every 32 frames, at most (a whole one, 48
                                           full loops, is 545 KB: a third of a second) */
#define HEARD (1u << 17)                /* frames of what is heard that wait for their reader (a power of two) */
#define ACKS 64                         /* sounds on their way to the audio thread at once, at most (a power of two) */

enum { CMD_MIDI = 1, CMD_MIDI_PAD, CMD_POST, CMD_SET, CMD_SLOT, CMD_SOURCE, CMD_TRACK, CMD_LINK, CMD_WAITS, CMD_SONG, CMD_LOOP, CMD_DRIVE };
#define WAIT_BIN_US 125                 /* a note's wait is counted to this */
#define WAIT_BINS 512                   /* (64 ms: what waited longer is in the last) */
#define TRACKS 4                        /* (AG_TRACKS: as the engine has them) */
typedef struct { uint64_t when; int32_t x, y, z; float v; uint16_t op, src; glow_sound *snd; } cmd_t;   /* (src: whose MIDI, 0 unnamed) */

/* a person's sound: its tables as the engine takes them (ag_engine.h ag_pcm_slot) and its samples' memory. Whole and
   never changed once glow_put has it; the screens' thread frees it when the audio thread has said it let go. */
_Static_assert(sizeof(agb_sound) == GLOW_SOUND_BYTES && sizeof(agb_zone) == GLOW_ZONE_BYTES, "the tables as the pages write them");
_Static_assert(sizeof(agb_synth) == GLOW_SYNTH_BYTES, "a synth voice as glow_packs.c writes it");
struct glow_sound {
  agb_sound b;
  agb_synth o; int synth;               /* a synth voice (glow_sound_synth): no zones, no samples */
  ag_host h; int (*rate)(void *, float); void (*gone)(void *);   /* an instrument of its own (glow_sound_host; h.render 0: none) */
  int nz, ns;
  agb_zone *z;
  ag_pcm *sm;                           /* (ch 0: not given yet) */
  void **own;                           /* a sample's memory, where it is the sound's own */
  size_t bytes;
  void (*on_free)(void *); void *ctx;
  glow_sound *next, *prev;              /* its engine's list, once put */
  int put;                              /* an engine has it */
};
typedef struct { glow_sound *old, *bad; } ack_t;

/* One channel of one source of MIDI, as the audio thread keeps it (fingers_in): the engine's channel its notes are on
   while it holds any, and, while it holds none, what it said that its next note starts with. */
typedef struct {
  uint32_t held[4];                     /* its notes, a bit each */
  uint8_t n, out;                       /* how many; the engine's channel for them (while n) */
  uint8_t said, bend_l, bend_h, press, slide;   /* SAID_*: the ones it said since it last held a note */
  uint8_t pad;                          /* its notes were a pad's (every channel a finger) */
  uint8_t rpn_m, rpn_l, rpn;            /* the parameter it chose (CC 101, 100); rpn: RPN_* of the two it has said */
} finger_t;
enum { SAID_BEND = 1, SAID_PRESS = 2, SAID_SLIDE = 4 };
enum { RPN_M = 1, RPN_L = 2 };

/* a port's queue: one thread puts, the audio thread takes */
typedef struct {
  _Alignas(CACHE) _Atomic uint32_t tail;              /* the sender's: events put so far */
  _Alignas(CACHE) _Atomic uint32_t head;              /* the audio thread's: events taken so far */
  _Alignas(CACHE) cmd_t q[RING];
} port_t;

struct glow {
  const glow_engine *rt, *ui;           /* the copy that plays; the screens' copy (the first of them) */
  const glow_engine *vw[GLOW_VIEWS];    /* every screens' copy: a view each (vw[0] is ui) */
  int views, copy[1 + GLOW_VIEWS];      /* how many; which of the build's copies this engine has (the first plays) */
  float sr;
  int q;                                /* frames the engine makes at a time */
  double ns_frame;                      /* nanoseconds a frame */
  int snap_len, snap_every;

  port_t port[GLOW_PORTS];

  /* ---- the screens' thread ---- */
  cmd_t *wait; size_t wait_n, wait_cap; /* the screen's events that found its queue full, in order */
  int snap_r;                           /* the picture the screens hold */
  uint32_t snap_seq, snap_told;         /* how many they have held; the last one glow_snapshot gave */
  int set_oct[4], set_grid;             /* every track's octave (GS_TR_OCT) and the grid's (GS_GRID_OCT), and */
  int view[GLOW_VIEWS], set_bend, set_mpe;   /* what the screens last set that the engine does not tell back: the track
                                           each view shows, GS_BEND and GS_MPE (an instrument's driver follows them) */
  uint8_t pad_set[GLOW_VIEWS], pad_rel[GLOW_VIEWS];   /* what each view's Lightpad says of itself (glow_pad_told_), */
  int told_set, told_rel;               /* and what the engine was told of them all */
  glow_sound *sounds;                   /* every sound this engine has and has not freed yet */
  glow_sound *ui_slot[HOLDS];           /* the sound last put in each slot */
  uint8_t out_slot[ACKS]; uint32_t out_head, out_n;   /* the slots of what is on its way, in the order sent */
  uint16_t coming[HOLDS];               /* and how many of them are each slot's */

#ifdef AG_HUB
  /* (AG_HUB, ADR-001) a written loop on its way to the audio thread: four fixed slots, screens write tail, the audio
     thread acks head after the block that took it. lq_busy is the audio thread's (-1: none). */
  struct { glow_note notes[GLOW_LOOP_MAX_NOTES]; int n, track, slot, bars, flags; } lq[4];
  _Atomic uint32_t lq_tail, lq_head;
  uint32_t lq_done, lq_acked;
  /* (AG_HUB, ADR-001 D7) a source as a hardware control: the AGM_* destination of its bend, CC 74 and pressure (-1:
     that axis is not used); only the audio thread reads and writes it */
  int16_t drive[GLOW_SOURCES][3];
  uint16_t drive_at[GLOW_SOURCES][3];   /* where each axis has it (32768: at rest) */
  uint32_t drive_when[GLOW_SOURCES][3], drive_n;   /* and the turn it last moved in: the newest has a shared one */
#endif

  /* ---- the audio thread ---- */
  _Alignas(CACHE) const float *left_l;  /* what the last 32 frames made and the host has not taken yet */
  const float *left_r;
  int left_n;
  int snap_since, snap_w;
  int rt_n;
  struct { int32_t offset; uint8_t pad, status, d1, d2; } rt_ev[RT_EVENTS];   /* the host's list, for the next block */
  glow_sound *rt_slot[HOLDS];           /* the sound the copy that plays has in each slot */
  finger_t finger[GLOW_SOURCES][16];    /* every named source's channels ([0]: the unnamed one's notes, counted only) */
  uint8_t gone[GLOW_SOURCES];           /* the source went: what still comes from it is passed over */
  uint8_t busy[16];                     /* how many sources' channels are on each of the engine's channels */
  uint32_t let_go[16], let_go_n;        /* when each of the engine's was last left, by count */
  uint8_t seat[GLOW_SOURCES][16];       /* the track a source's channel plays, + 1 (0: the selected one) */
  uint8_t link[GLOW_SOURCES];           /* the link each source comes over (GLOW_LINK_*): its notes' waits count there */
  uint8_t cur;                          /* and that of the message on its way to the engine (midi_in) */
  uint8_t focus, focus_next;            /* the track the engine has selected; the one it will have once it has taken
                                           the events it was posted (it takes them with its next frames) */

  _Alignas(CACHE) glow_lanes lanes;     /* where cables come from: the audio thread writes, anyone reads v */

  /* ---- both: what the audio thread has let go of (it puts, the screens' thread takes and frees) ---- */
  _Alignas(CACHE) _Atomic uint32_t ack_tail;
  _Alignas(CACHE) _Atomic uint32_t ack_head;
  ack_t ack[ACKS];

  /* ---- both: the song on its way out (glow_song_*): the screens ask, the audio thread copies, the screens take ---- */
  _Alignas(CACHE) _Atomic uint32_t song_rev;          /* the song's changes, by the audio thread */
  _Atomic int song_st;                  /* SONG_NONE, SONG_ASKED (the audio thread's from here), SONG_READY (the screens') */
  uint8_t *song; int song_cap;          /* where it goes: the screens' thread makes it, before it first asks */
  int song_n, song_at; uint32_t song_of;   /* its bytes, how many are there, the change it is of (song_at < 0: not begun) */
  /* ---- both: and on its way in: the screens' until it is sent, the audio thread's until it says it was taken ---- */
  uint8_t *song_in; int song_in_n;
  _Atomic int song_taken;

  /* ---- both: the pictures (three of them: the audio thread writes one, the screens hold one, one waits between) ---- */
  _Alignas(CACHE) _Atomic uint32_t snap_mid;          /* the one between | SNAP_NEW when the screens have not seen it */
  _Alignas(CACHE) float snap[3][SNAP_MAX];

  /* ---- both: all that is heard, for a sound file (glow_heard): the audio thread puts, one reader takes ---- */
  float (*heard)[2];                    /* HEARD frames: made by the screens' thread when first asked for, kept until the end */
  _Atomic int heard_on;
  _Alignas(CACHE) _Atomic uint32_t heard_w;
  _Alignas(CACHE) _Atomic uint32_t heard_r;
  float click[Q_MAX];                   /* (the audio thread's) the click of the frames just made */

  /* ---- counted by the audio thread (dropped and waited: by the senders), read by anyone ---- */
  _Alignas(CACHE) _Atomic uint64_t n_frames, n_blocks, n_events;
  _Atomic uint32_t n_longest, n_snaps;
  _Atomic uint64_t n_quiet;             /* frames given since the last one that could be heard */
  _Alignas(CACHE) _Atomic uint64_t n_dropped, n_waited;
  /* how long the note-ons of each link waited (glow_waits): by the audio thread too */
  _Alignas(CACHE) _Atomic uint32_t w_bin[GLOW_LINKS][WAIT_BINS];
  _Atomic uint32_t w_bare[GLOW_LINKS], w_over[GLOW_LINKS], w_worst[GLOW_LINKS];
  /* whose note came last (glow_played): how many note-ons so far, times 4, and the track of the last one */
  _Alignas(CACHE) _Atomic uint32_t played;
};
#define QUIET 1e-4f                     /* a frame under this (-80 dB of full scale) is not heard */
#define PLAYED_MAX 0x3FFFFFFFu          /* the note-ons glow_played counts to before it starts again at 1 */
#define SNAP_NEW 4u
enum { SONG_NONE, SONG_ASKED, SONG_READY };

/* ---- the copies of this build: who has each, and each copy as the program found it --------------------------- */
#define COPIES_MAX 32
static _Atomic int copy_used[COPIES_MAX];
static unsigned char *pristine[COPIES_MAX];           /* a copy's values that do not start at zero, kept at its first open */
static int touched[COPIES_MAX];

static int copies(void) { return glow_copies_n > COPIES_MAX ? COPIES_MAX : glow_copies_n; }
int glow_engines(void) { return copies() / 2; }       /* (an engine of one view: the copy that plays and the screens') */
/* n copies for one engine, the lowest that are free: all of them or none */
static void copies_give(const int *copy, int n) { while (n > 0) atomic_store(&copy_used[copy[--n]], 0); }
static int copies_take(int n, int *copy)
{
  int got = 0;
  for (int i = 0; i < copies() && got < n; i++) {
    int no = 0;
    if (atomic_compare_exchange_strong(&copy_used[i], &no, 1)) copy[got++] = i;
  }
  if (got == n) return 1;
  copies_give(copy, got);
  return 0;
}

/* A copy's sections are read and written whole, from their first byte to their last. AddressSanitizer puts guard bytes
   between the globals in them and calls a read across those an overflow, so under it the bytes are moved one at a
   time by code it does not watch (the guards' own bytes mean nothing: what they guard is kept elsewhere). */
#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define GLOW_ASAN 1
#endif
#endif
#if defined(__SANITIZE_ADDRESS__) && !defined(GLOW_ASAN)
#define GLOW_ASAN 1
#endif
#ifdef GLOW_ASAN
__attribute__((no_sanitize("address"))) static void sect_copy(unsigned char *d, const unsigned char *s, size_t n)
{
  volatile unsigned char *to = d; const volatile unsigned char *from = s;
  for (size_t i = 0; i < n; i++) to[i] = from[i];
}
__attribute__((no_sanitize("address"))) static void sect_zero(unsigned char *d, size_t n)
{
  volatile unsigned char *to = d;
  for (size_t i = 0; i < n; i++) to[i] = 0;
}
#else
static void sect_copy(unsigned char *d, const unsigned char *s, size_t n) { memcpy(d, s, n); }
static void sect_zero(unsigned char *d, size_t n) { memset(d, 0, n); }
#endif

/* a copy as it was when the program started: its zeros back, its starting values back */
static int copy_fresh(int k)
{
  const glow_engine *e = glow_copies[k];
  size_t nd = (size_t)(e->data_end - e->data), nb = (size_t)(e->bss_end - e->bss);
  if (!touched[k]) {
    if (nd) { pristine[k] = (unsigned char *)malloc(nd); if (!pristine[k]) return 0; sect_copy(pristine[k], e->data, nd); }
    touched[k] = 1;
    return 1;
  }
  sect_zero(e->bss, nb);
  if (nd) sect_copy(e->data, pristine[k], nd);
  return 1;
}

/* (for the layer's own files, glow_engine.h: copies by themselves, with no queue and no screens round them) */
const glow_engine *glow_copy_take_(int *which)
{
  if (!copies_take(1, which)) return 0;
  if (copy_fresh(*which)) return glow_copies[*which];
  copies_give(which, 1);
  return 0;
}
void glow_copy_again_(int which) { copy_fresh(which); }
void glow_copy_give_(int which) { copies_give(&which, 1); }

static int sane(const glow_config *cfg)
{
  if (!cfg || !(cfg->sample_rate >= 8000.0f && cfg->sample_rate <= 192000.0f)) return 0;
  const int q = cfg->quantum ? cfg->quantum : Q_DEFAULT;
  return q >= Q_DEFAULT && q <= Q_MAX && q % Q_DEFAULT == 0 && cfg->snap_frames >= 0;
}
/* an engine of zeros with its copies, made what glow_open gives: every copy as it starts, at the config's rate */
static int start(glow *g, const glow_config *cfg, int q)
{
  g->rt = glow_copies[g->copy[0]];
  for (int v = 0; v < g->views; v++) g->vw[v] = glow_copies[g->copy[1 + v]];
  g->ui = g->vw[0];
  g->sr = cfg->sample_rate; g->q = q;
  g->ns_frame = 1e9 / (double)cfg->sample_rate;
  g->rt->g_init(g->sr);
  for (int v = 0; v < g->views; v++) g->vw[v]->g_init(g->sr);
  g->snap_len = g->rt->g_snap_len();
  if (g->snap_len > SNAP_MAX) return 0;
  g->snap_every = cfg->snap_frames ? cfg->snap_frames : 384;
  g->snap_w = 0; g->snap_r = 2;
  g->song_at = -1;
#ifdef AG_HUB
  g->lq_done = g->lq_acked = 0;
  atomic_store_explicit(&g->lq_tail, 0u, memory_order_relaxed);
  atomic_store_explicit(&g->lq_head, 0u, memory_order_relaxed);
  for (int s = 0; s < GLOW_SOURCES; s++) for (int a = 0; a < 3; a++) { g->drive[s][a] = -1; g->drive_at[s][a] = 32768; }
#endif
  atomic_store(&g->snap_mid, 1u);
  for (int p = 0; p < GLOW_PORTS; p++) { atomic_store(&g->port[p].head, 0u); atomic_store(&g->port[p].tail, 0u); }
  return 1;
}

glow *glow_open_views(const glow_config *cfg, int views)
{
  if (!sane(cfg) || views < 1 || views > GLOW_VIEWS) return 0;
  int q = cfg->quantum ? cfg->quantum : Q_DEFAULT;
  int copy[1 + GLOW_VIEWS];
  if (!copies_take(1 + views, copy)) return 0;
  glow *g = 0;
  size_t size = (sizeof *g + CACHE - 1) / CACHE * CACHE;
  g = (glow *)aligned_alloc(CACHE, size);
  if (!g) { copies_give(copy, 1 + views); return 0; }
  memset(g, 0, size);
  for (int i = 0; i <= views; i++) if (!copy_fresh(copy[i])) { free(g); copies_give(copy, 1 + views); return 0; }
  g->views = views; memcpy(g->copy, copy, (size_t)(1 + views) * sizeof copy[0]);
  if (!start(g, cfg, q)) { glow_close(g); return 0; }
  return g;
}
glow *glow_open(const glow_config *cfg) { return glow_open_views(cfg, 1); }
int glow_views(const glow *g) { return g->views; }

static void sound_free(glow_sound *s);
static int sound_sane(const glow_sound *s);
static void unlist(glow *g, glow_sound *s);
/* The same engine at another rate, where it is: whoever holds g holds it still. Each slot keeps the sound last put
   there; a sound that only waited for the audio thread's word is freed, for no audio thread is left to give it. */
/* a sound into a copy's slot: with its samples (the copy that plays) or without (the screens' copy) */
static int slot_in(const glow_engine *e, int slot, const glow_sound *s, int audio)
{
  if (slot >= SLOTS) return !audio || e->fx_place(slot - SLOTS, &s->h);   /* (the screens' copies have nothing to say of it) */
  if (s->h.render) return e->pcm_host(slot, &s->b, audio ? &s->h : 0);
  if (s->synth) return e->pcm_synth(slot, &s->b, &s->o);
  return e->pcm_slot(slot, &s->b, s->z, s->nz, audio ? s->sm : 0, s->ns);
}
int glow_copy_slot_(const glow_engine *e, int slot, const glow_sound *s, float sr)
{
  return sound_sane(s) && (!s->rate || s->rate(s->h.ctx, sr)) && slot_in(e, slot, s, 1);
}
int glow_sound_alone_(const glow_sound *s) { return s->h.render != 0; }
/* and into every screens' copy, or out of them all */
static int slot_views(glow *g, int slot, const glow_sound *s)
{
  int ok = 1;
  for (int v = 0; v < g->views; v++) ok &= slot_in(g->vw[v], slot, s, 0) != 0;
  return ok;
}
static void slot_out(const glow_engine *e, int slot) { if (slot >= SLOTS) e->fx_place(slot - SLOTS, 0); else e->g_pcm_clear(slot); }
static void slot_views_clear(glow *g, int slot) { if (slot < SLOTS) for (int v = 0; v < g->views; v++) g->vw[v]->g_pcm_clear(slot); }
int glow_reopen(glow *g, const glow_config *cfg)
{
  if (!g || !sane(cfg)) return 0;
  glow_sound *keep[HOLDS];
  memcpy(keep, g->ui_slot, sizeof keep);
  for (glow_sound *s = g->sounds, *next; s; s = next) {
    int held = 0;
    next = s->next;
    for (int k = 0; k < HOLDS; k++) held |= keep[k] == s;
    if (!held) { unlist(g, s); sound_free(s); }
  }
  const int views = g->views;
  int copy[1 + GLOW_VIEWS];
  memcpy(copy, g->copy, sizeof copy);
  free(g->song); free(g->song_in);
  glow_sound *const sounds = g->sounds;
  cmd_t *const wait = g->wait; const size_t wait_cap = g->wait_cap;
  float (*const heard)[2] = g->heard;
  memset(g, 0, (sizeof *g + CACHE - 1) / CACHE * CACHE);
  g->views = views; memcpy(g->copy, copy, sizeof copy);
  g->sounds = sounds; g->wait = wait; g->wait_cap = wait_cap; g->heard = heard;
  for (int i = 0; i <= views; i++) copy_fresh(copy[i]);   /* (all were opened before: nothing is asked of memory) */
  start(g, cfg, cfg->quantum ? cfg->quantum : Q_DEFAULT);
  for (int k = 0; k < HOLDS; k++) {
    glow_sound *s = keep[k];
    if (!s) continue;
    if ((!s->rate || s->rate(s->h.ctx, g->sr)) && slot_views(g, k, s) && slot_in(g->rt, k, s, 1)) g->ui_slot[k] = g->rt_slot[k] = s;
    else { slot_views_clear(g, k); slot_out(g->rt, k); unlist(g, s); sound_free(s); }   /* (it was sane: an instrument of its own that found no memory) */
  }
  return 1;
}

void glow_close(glow *g)
{
  if (!g) return;
  const int n = 1 + g->views;
  int copy[1 + GLOW_VIEWS];
  memcpy(copy, g->copy, sizeof copy);
  while (g->sounds) { glow_sound *s = g->sounds; g->sounds = s->next; s->next = s->prev = 0; sound_free(s); }
  free(g->wait); free(g->song); free(g->song_in); free(g->heard);
  free(g);
  copies_give(copy, n);
}

float glow_sample_rate(const glow *g) { return g->sr; }
int glow_quantum(const glow *g) { return g->q; }
float glow_rate(const glow *g) { return g->sr; }
const glow_names *glow_names_of(const glow *g) { return &g->ui->names; }
int glow_snap_len(const glow *g) { return g->snap_len; }

/* ---- a port's queue ------------------------------------------------------------------------------------------- */
static int port_put(port_t *p, const cmd_t *c)        /* the port's thread */
{
  uint32_t t = atomic_load_explicit(&p->tail, memory_order_relaxed);
  uint32_t h = atomic_load_explicit(&p->head, memory_order_acquire);
  if (t - h >= RING) return 0;
  p->q[t & (RING - 1)] = *c;
  atomic_store_explicit(&p->tail, t + 1u, memory_order_release);
  return 1;
}
/* the audio thread: the port's next event, or 0 (it stays in the queue until port_took) */
static const cmd_t *port_next(port_t *p)
{
  uint32_t h = atomic_load_explicit(&p->head, memory_order_relaxed);
  uint32_t t = atomic_load_explicit(&p->tail, memory_order_acquire);
  return h == t ? 0 : &p->q[h & (RING - 1)];
}
static void port_took(port_t *p)
{
  atomic_store_explicit(&p->head, atomic_load_explicit(&p->head, memory_order_relaxed) + 1u, memory_order_release);
}

/* the screen's port never drops: what finds the queue full waits here, in order, and nothing overtakes it */
static void slots_collect(glow *g);
void glow_pump(glow *g)
{
  size_t i = 0;
  slots_collect(g);
  while (i < g->wait_n && port_put(&g->port[GLOW_PORT_SCREEN], &g->wait[i])) i++;
  if (i) { memmove(g->wait, g->wait + i, (g->wait_n - i) * sizeof *g->wait); g->wait_n -= i; }
}
static int screen_put(glow *g, const cmd_t *c)
{
  if (g->wait_n) glow_pump(g);
  if (!g->wait_n && port_put(&g->port[GLOW_PORT_SCREEN], c)) return 1;
  if (g->wait_n == g->wait_cap) {
    size_t cap = g->wait_cap ? g->wait_cap * 2 : 256;
    cmd_t *w = (cmd_t *)realloc(g->wait, cap * sizeof *w);
    if (!w) { atomic_fetch_add_explicit(&g->n_dropped, 1u, memory_order_relaxed); return 0; }
    g->wait = w; g->wait_cap = cap;
  }
  g->wait[g->wait_n++] = *c;
  atomic_fetch_add_explicit(&g->n_waited, 1u, memory_order_relaxed);
  return 1;
}
static int put(glow *g, int port, const cmd_t *c)
{
  if (port == GLOW_PORT_SCREEN) return screen_put(g, c);
  if (port < 0 || port >= GLOW_PORTS) return 0;
  if (port_put(&g->port[port], c)) return 1;
  atomic_fetch_add_explicit(&g->n_dropped, 1u, memory_order_relaxed);
  return 0;
}

int glow_midi_from(glow *g, int port, int src, uint64_t when_ns, int pad, int status, int d1, int d2)
{
  cmd_t c = { when_ns, status & 255, d1 & 127, d2 & 127, 0.0f, pad ? CMD_MIDI_PAD : CMD_MIDI, src > 0 && src < GLOW_SOURCES ? (uint16_t)src : 0, 0 };
  return put(g, port, &c);
}
int glow_midi(glow *g, int port, uint64_t when_ns, int pad, int status, int d1, int d2)
{
  return glow_midi_from(g, port, 0, when_ns, pad, status, d1, d2);
}
void glow_source(glow *g, int src, int here)
{
  if (src <= 0 || src >= GLOW_SOURCES) return;
  cmd_t c = { 0, here != 0, 0, 0, 0.0f, CMD_SOURCE, (uint16_t)src, 0 };
  screen_put(g, &c);
}
void glow_source_channels(glow *g, int src, int lo, int hi, int track)
{
  if (src <= 0 || src >= GLOW_SOURCES) return;
  if (lo < 1) lo = 1;
  if (hi > 16) hi = 16;
  if (lo > hi) return;
  cmd_t c = { 0, lo - 1, hi - 1, track < 0 ? 0 : (track >= TRACKS ? TRACKS - 1 : track) + 1, 0.0f, CMD_TRACK, (uint16_t)src, 0 };
  screen_put(g, &c);
}
void glow_source_track(glow *g, int src, int track) { glow_source_channels(g, src, 1, 16, track); }
void glow_source_link(glow *g, int src, int link)
{
  if (src <= 0 || src >= GLOW_SOURCES || link < 0 || link >= GLOW_LINKS) return;
  cmd_t c = { 0, link, 0, 0, 0.0f, CMD_LINK, (uint16_t)src, 0 };
  screen_put(g, &c);
}
void glow_waits_reset(glow *g)
{
  cmd_t c = { 0, 0, 0, 0, 0.0f, CMD_WAITS, 0, 0 };
  screen_put(g, &c);                                  /* (the audio thread empties them: nothing it counts is lost between) */
}
int glow_post(glow *g, int port, uint64_t when_ns, int ev, int a, int b)
{
#ifdef AG_HUB
  /* (the player packs a into 8 bits and b into 16: what is no destination must not become another one) */
  if (ev == PE_MOD || ev == PE_MOD_REST) {
    if ((a < 0 || a >= AGM_N) && !(ev == PE_MOD_REST && a == 255)) return 0;
    b = b < 0 ? 0 : b > 65535 ? 65535 : b;
  }
#endif
  cmd_t c = { when_ns, ev, a, b, 0.0f, CMD_POST, 0, 0 };
  return put(g, port, &c);
}

#ifdef AG_HUB
void glow_source_drive(glow *g, int src, int ax, int ay, int az)
{
  if (!g || src <= 0 || src >= GLOW_SOURCES) return;
  cmd_t c = { 0, ax, ay, az, 0.0f, CMD_DRIVE, (uint16_t)src, 0 };
  screen_put(g, &c);
}
int glow_groove_notes(const glow *g, int bars, glow_note *out, int cap)
{
  if (!g || !g->ui || !g->ui->g_groove_notes) return -1;
  return g->ui->g_groove_notes(bars, out, cap);
}
int glow_loop_put(glow *g, int track, int slot, int bars, const glow_note *notes, int n, int flags)
{
  if (!g || !notes || track < 0 || track >= TRACKS || slot < 0 || slot >= AGL_SLOTS || bars < 1 || bars > 8 * AGL_MAX_BARS ||
      n < 1 || n > GLOW_LOOP_MAX_NOTES) return -1;
  int whole = 0;                                      /* (every loop is 1, 2, 4 or 8 times the first one's bars, which are 8 at most) */
  for (int x = 1; x <= 8; x <<= 1) if (bars % x == 0 && bars / x <= AGL_MAX_BARS) whole = 1;
  if (!whole) return -1;
  uint32_t tail = atomic_load_explicit(&g->lq_tail, memory_order_relaxed);
  uint32_t head = atomic_load_explicit(&g->lq_head, memory_order_acquire);
  if (tail - head >= 4) return 0;
  int idx = (int)(tail & 3u);
  glow_note *to = g->lq[idx].notes;                   /* (in time order: the audio thread then has next to nothing to sort) */
  for (int i = 0; i < n; i++) { int j = i; while (j > 0 && to[j - 1].on > notes[i].on) { to[j] = to[j - 1]; j--; } to[j] = notes[i]; }
  g->lq[idx].n = n; g->lq[idx].track = track; g->lq[idx].slot = slot; g->lq[idx].bars = bars; g->lq[idx].flags = flags;
  cmd_t c = { 0, idx, 0, 0, 0.0f, CMD_LOOP, 0, 0 };
  atomic_store_explicit(&g->lq_tail, tail + 1u, memory_order_release);
  if (!screen_put(g, &c)) { atomic_store_explicit(&g->lq_tail, tail, memory_order_release); return 0; }
  return 1;
}
#endif
void glow_set(glow *g, int what, int a, float v)
{
  cmd_t c = { 0, what, a, 0, v, CMD_SET, 0, 0 };
  for (int i = 0; i < g->views; i++) g->vw[i]->g_set(what, a, v);
  if (what == GS_BEND) g->set_bend = (int)v; else if (what == GS_MPE) g->set_mpe = (int)v;
  else if (what == GS_TR_OCT && a >= 0 && a < 4) g->set_oct[a] = (int)v;
  else if (what == GS_GRID_OCT) g->set_grid = (int)v;
  screen_put(g, &c);
}
float glow_get(const glow *g, int what, int a) { return g->ui->g_get(what, a); }
void glow_view_at(glow *g, int view, int track)
{
  if (view < 0 || view >= g->views) return;
  g->vw[view]->g_view(track);
  g->view[view] = track < 0 ? 0 : track >= TRACKS ? TRACKS - 1 : track;   /* (as the engine) */
}
void glow_view(glow *g, int track) { glow_view_at(g, 0, track); }
/* (for the layer's own files: glow_engine.h) */
const glow_engine *glow_ui_(const glow *g) { return g->ui; }
const glow_engine *glow_vw_(const glow *g, int view) { return g->vw[view >= 0 && view < g->views ? view : 0]; }
int glow_view_(const glow *g) { return g->view[0]; }
int glow_view_of_(const glow *g, int view) { return g->view[view >= 0 && view < g->views ? view : 0]; }
/* A Lightpad's driver says what its pad is set up to do. The engine has one setting for all of them, and they are all
   set up alike: it is told so while any of them says so (and told again after glow_reopen, which forgot). */
void glow_pad_told_(glow *g, int view, int set, int rel)
{
  int s = 0, r = 0;
  if (view < 0 || view >= GLOW_VIEWS) return;
  g->pad_set[view] = set != 0; g->pad_rel[view] = rel != 0;
  for (int v = 0; v < GLOW_VIEWS; v++) { s |= g->pad_set[v]; r |= g->pad_rel[v]; }
  if (s != g->told_set) { g->told_set = s; glow_set(g, GS_PAD_LINK, 0, (float)s); }
  if (r != g->told_rel) { g->told_rel = r; glow_set(g, GS_SLIDE_REL, 0, (float)r); }
}
int glow_bend_(const glow *g) { return g->set_bend; }
int glow_mpe_(const glow *g) { return g->set_mpe; }
int glow_grid_oct_(const glow *g) { return g->set_grid < -2 ? -2 : g->set_grid > 2 ? 2 : g->set_grid; }
int glow_oct_(const glow *g, int track) { const int o = track >= 0 && track < 4 ? g->set_oct[track] : 0; return o < -2 ? -2 : o > 2 ? 2 : o; }   /* (as ag_play.c oct_of) */

/* ---- a person's own sounds ---------------------------------------------------------------------------------------- */
glow_sound *glow_sound_new(const uint8_t *sound, const uint8_t *zones, int nz, int ns)
{
  if (!sound || !zones || nz < 1 || nz > 65535 || ns < 0 || ns > 65535) return 0;
  size_t zb = (size_t)nz * sizeof(agb_zone), sb = (size_t)ns * sizeof(ag_pcm), ob = (size_t)ns * sizeof(void *);
  glow_sound *s = (glow_sound *)calloc(1, sizeof *s + zb + sb + ob);
  if (!s) return 0;
  s->sm = (ag_pcm *)(s + 1);                          /* (the widest first: each part is aligned for what it holds) */
  s->own = (void **)(s->sm + ns);
  s->z = (agb_zone *)(s->own + ns);
  memcpy(&s->b, sound, sizeof s->b);
  memcpy(s->z, zones, zb);
  s->nz = nz; s->ns = ns;
  return s;
}
glow_sound *glow_sound_synth(const uint8_t *sound, const uint8_t *synth)
{
  if (!sound || !synth) return 0;
  glow_sound *s = (glow_sound *)calloc(1, sizeof *s);
  if (!s) return 0;
  s->sm = (ag_pcm *)(s + 1); s->own = (void **)s->sm; s->z = (agb_zone *)s->sm;   /* (none of each) */
  memcpy(&s->b, sound, sizeof s->b);
  memcpy(&s->o, synth, sizeof s->o);
  s->synth = 1;
  return s;
}
int glow_sound_is_synth(const glow_sound *s) { return s->synth; }
glow_sound *glow_sound_host(const uint8_t *sound, const ag_host *h, size_t bytes, int (*rate)(void *ctx, float sr), void (*gone)(void *ctx))
{
  if (!sound || !h || !h->say || !h->render) return 0;
  glow_sound *s = (glow_sound *)calloc(1, sizeof *s);
  if (!s) return 0;
  s->sm = (ag_pcm *)(s + 1); s->own = (void **)s->sm; s->z = (agb_zone *)s->sm;   /* (none of each) */
  memcpy(&s->b, sound, sizeof s->b);
  s->h = *h; s->rate = rate; s->gone = gone; s->bytes = bytes;
  return s;
}
static int sample_sane(uint32_t frames, uint32_t ch, uint32_t rate, uint32_t ls, uint32_t le)
{
  if ((ch != 1u && ch != 2u) || rate < 2000u || rate > 192000u || frames > 0x7FFFFFFFu / ch) return 0;
  return !le || (le <= frames && ls < le);
}
int glow_sound_sample_at(glow_sound *s, int i, const int16_t *p, uint32_t frames, uint32_t ch, uint32_t rate, uint32_t ls, uint32_t le)
{
  if (!s || i < 0 || i >= s->ns || s->sm[i].ch || !p || !sample_sane(frames, ch, rate, ls, le)) return 0;
  ag_pcm *m = &s->sm[i];
  m->p = p; m->frames = frames; m->rate = rate; m->ls = le ? ls : 0; m->le = le; m->ch = ch;
  s->bytes += (size_t)frames * ch * sizeof(int16_t);
  return 1;
}
int16_t *glow_sound_sample(glow_sound *s, int i, uint32_t frames, uint32_t ch, uint32_t rate, uint32_t ls, uint32_t le)
{
  if (!s || i < 0 || i >= s->ns || s->sm[i].ch || !sample_sane(frames, ch, rate, ls, le)) return 0;
  size_t n = (size_t)frames * ch;
  int16_t *p = (int16_t *)malloc((n ? n : 1) * sizeof *p);
  if (!p) return 0;
  if (!n) p[0] = 0;
  s->own[i] = p;
  glow_sound_sample_at(s, i, p, frames, ch, rate, ls, le);
  return p;
}
void glow_sound_on_free(glow_sound *s, void (*fn)(void *), void *ctx) { s->on_free = fn; s->ctx = ctx; }
int glow_sound_describe(glow_sound *s, const uint8_t *sound)
{
  if (!s || s->put || !sound) return 0;
  memcpy(&s->b, sound, sizeof s->b);
  return 1;
}
size_t glow_sound_bytes(const glow_sound *s) { return s->bytes; }
const uint8_t *glow_sound_record(const glow_sound *s) { return (const uint8_t *)&s->b; }
const uint8_t *glow_sound_zones(const glow_sound *s, int *nz) { *nz = s->nz; return (const uint8_t *)s->z; }
int glow_sound_samples(const glow_sound *s) { return s->ns; }
const int16_t *glow_sound_pcm(const glow_sound *s, int i, uint32_t *frames, uint32_t *ch, uint32_t *rate, uint32_t *ls, uint32_t *le)
{
  if (i < 0 || i >= s->ns || !s->sm[i].ch) return 0;
  const ag_pcm *m = &s->sm[i];
  *frames = m->frames; *ch = m->ch; *rate = m->rate; *ls = m->ls; *le = m->le;
  return m->p;
}
static void sound_free(glow_sound *s)
{
  for (int i = 0; i < s->ns; i++) free(s->own[i]);
  if (s->gone) s->gone(s->h.ctx);
  if (s->on_free) s->on_free(s->ctx);
  free(s);
}
void glow_sound_free(glow_sound *s) { if (s && !s->put) sound_free(s); }

/* whole, and as the engine will take it (ag_engine.c ag_pcm_slot checks the same again) */
static int sound_sane(const glow_sound *s)
{
  if (s->h.render) return 1;
  if (s->synth) return s->o.wa < SYNTH_WAVES && s->o.wb < SYNTH_WAVES;
  if (s->nz > SLOT_ZONES || s->ns > SLOT_SAMPLES) return 0;
  for (int i = 0; i < s->ns; i++) if (!s->sm[i].ch) return 0;
  for (int i = 0; i < s->nz; i++) {
    const agb_zone *z = &s->z[i];
    if (z->sample >= s->ns || z->lokey > z->hikey || z->hikey > 127 || z->lovel > z->hivel) return 0;
  }
  return 1;
}
static void unlist(glow *g, glow_sound *s)
{
  if (s->prev) s->prev->next = s->next; else g->sounds = s->next;
  if (s->next) s->next->prev = s->prev;
  s->next = s->prev = 0;
}
/* what the audio thread has let go of since the last look: freed here, on the screens' thread */
static void slots_collect(glow *g)
{
  uint32_t h = atomic_load_explicit(&g->ack_head, memory_order_relaxed);
  uint32_t t = atomic_load_explicit(&g->ack_tail, memory_order_acquire);
  for (; h != t && g->out_n; h++) {
    ack_t a = g->ack[h & (ACKS - 1)];
    int slot = g->out_slot[g->out_head & (ACKS - 1)];
    g->out_head++; g->out_n--; g->coming[slot]--;
    if (a.bad) {                                      /* (the engine refused it: the slot is empty in every copy) */
      if (g->ui_slot[slot] == a.bad) { g->ui_slot[slot] = 0; slot_views_clear(g, slot); }
      unlist(g, a.bad); sound_free(a.bad);
    }
    if (a.old && a.old != a.bad) { if (g->ui_slot[slot] == a.old) g->ui_slot[slot] = 0; unlist(g, a.old); sound_free(a.old); }
  }
  atomic_store_explicit(&g->ack_head, h, memory_order_release);
}
static int slot_send(glow *g, int slot, glow_sound *s)
{
  cmd_t c = { 0, slot, 0, 0, 0.0f, CMD_SLOT, 0, s };
  slots_collect(g);
  if (slot < 0 || slot >= HOLDS || g->out_n >= ACKS || !screen_put(g, &c)) return 0;
  g->out_slot[(g->out_head + g->out_n) & (ACKS - 1)] = (uint8_t)slot; g->out_n++; g->coming[slot]++;
  return 1;
}
static int let_go(glow *g, int slot);
static int hold(glow *g, int slot, glow_sound *s)
{
  if (!s || s->put) return 0;                         /* (none, or one an engine has already) */
  /* (its rate first: once it is sent the audio thread may play it) */
  if (!sound_sane(s) || (s->rate && !s->rate(s->h.ctx, g->sr)) || !slot_send(g, slot, s)) { sound_free(s); return 0; }
  s->put = 1;
  s->next = g->sounds; if (g->sounds) g->sounds->prev = s; g->sounds = s;
  g->ui_slot[slot] = s;
  if (!slot_views(g, slot, s)) { let_go(g, slot); return 0; }   /* (cannot be: sound_sane) */
  return 1;
}
static int let_go(glow *g, int slot)
{
  if (!slot_send(g, slot, 0)) return 0;
  g->ui_slot[slot] = 0;
  slot_views_clear(g, slot);
  return 1;
}
static int holds(glow *g, int slot)
{
  slots_collect(g);
  if (!g->ui_slot[slot]) return GLOW_SLOT_EMPTY;
  return g->coming[slot] ? GLOW_SLOT_COMING : GLOW_SLOT_PLAYS;
}
/* (a slot or a place that is none: the sound is refused as any other that cannot be put) */
int glow_put(glow *g, int slot, glow_sound *s) { return hold(g, slot < SLOTS ? slot : -1, s); }
int glow_clear(glow *g, int slot) { return slot < SLOTS && let_go(g, slot); }
int glow_slot(glow *g, int slot) { return slot < 0 || slot >= SLOTS ? GLOW_SLOT_EMPTY : holds(g, slot); }
int glow_fx_put(glow *g, int place, glow_sound *s) { return hold(g, place < 0 || (s && !s->h.fx) ? -1 : SLOTS + place, s); }
int glow_fx_clear(glow *g, int place) { return place >= 0 && let_go(g, SLOTS + place); }
int glow_fx_place(glow *g, int place) { return place < 0 || place >= AG_FX_PLACES ? GLOW_SLOT_EMPTY : holds(g, SLOTS + place); }
size_t glow_slot_bytes(glow *g, int slot)
{
  slots_collect(g);
  return slot >= 0 && slot < SLOTS && g->ui_slot[slot] ? g->ui_slot[slot]->bytes : 0;
}
size_t glow_sounds_bytes(glow *g)
{
  size_t n = 0;
  slots_collect(g);
  for (const glow_sound *s = g->sounds; s; s = s->next) n += s->bytes;
  return n;
}

/* ---- the song ------------------------------------------------------------------------------------------------- */
uint32_t glow_song_changes(const glow *g) { return atomic_load_explicit(&g->song_rev, memory_order_acquire); }
int glow_song_waits(glow *g)
{
  if (g->song_in && atomic_load_explicit(&g->song_taken, memory_order_acquire)) { free(g->song_in); g->song_in = 0; }
  return g->song_in != 0;
}
int glow_song_ask(glow *g)
{
  if (glow_song_waits(g)) return 0;
  if (atomic_load_explicit(&g->song_st, memory_order_acquire) != SONG_NONE) return 1;
  if (!g->song) {
    g->song_cap = g->ui->g_song_cap();
    if (!(g->song = (uint8_t *)malloc((size_t)g->song_cap))) return 0;
  }
  atomic_store_explicit(&g->song_st, SONG_ASKED, memory_order_release);
  return 1;
}
/* would the copy that plays take it? The screens' copy is the same engine and plays nothing: it is asked first */
static int song_sane(glow *g, const uint8_t *song, int n)
{
  static const uint8_t none[1];
  const int ok = g->ui->g_song_load(song, n);
  g->ui->g_song_load(none, 0);
  return ok;
}
uint8_t *glow_song_take(glow *g, int *n, uint32_t *change)
{
  *n = 0;
  if (atomic_load_explicit(&g->song_st, memory_order_acquire) != SONG_READY) return 0;
  uint8_t *out = 0;
  if (!song_sane(g, g->song, g->song_n)) *n = -1;
  else if ((out = (uint8_t *)malloc((size_t)g->song_n)) != 0) { memcpy(out, g->song, (size_t)g->song_n); *n = g->song_n; }
  *change = g->song_of;
  atomic_store_explicit(&g->song_st, SONG_NONE, memory_order_release);
  return out;
}
int glow_song_put(glow *g, const uint8_t *song, int n)
{
  if (glow_song_waits(g) || atomic_load_explicit(&g->song_st, memory_order_acquire) != SONG_NONE) return 0;
  if (!song || n <= 0 || !song_sane(g, song, n)) return -1;
  if (!(g->song_in = (uint8_t *)malloc((size_t)n))) return 0;
  memcpy(g->song_in, song, (size_t)n); g->song_in_n = n;
  atomic_store_explicit(&g->song_taken, 0, memory_order_relaxed);
  cmd_t c = { 0, 0, 0, 0, 0.0f, CMD_SONG, 0, 0 };
  if (screen_put(g, &c)) return 1;
  free(g->song_in); g->song_in = 0;
  return 0;
}
int glow_song_loops(const uint8_t *song, int n)
{
  if (!song || n < 16 || memcmp(song, "AGLK", 4)) return -1;
  if (song[4] == 2) return song[5];
  int k = 0;                                          /* (version 1: a bit a track) */
  for (int t = 0; t < 8; t++) k += song[5] >> t & 1;
  return song[4] == 1 ? k : -1;
}

int glow_idle(const glow *g)
{
  if (g->wait_n) return 0;
  for (int p = 0; p < GLOW_PORTS; p++)
    if (atomic_load_explicit(&g->port[p].head, memory_order_acquire) != atomic_load_explicit(&g->port[p].tail, memory_order_acquire)) return 0;
  return 1;
}

/* ---- the audio thread ----------------------------------------------------------------------------------------- */
/* ---- several instruments at once ------------------------------------------------------------------------------- */
/* The engine keeps a finger's glide, press and slide by its MIDI channel, and every MPE instrument counts its fingers
   from channel 2: a Lightpad and a LUMI played together would bend each other's notes. So each named source's channel
   gets a channel of the engine's for as long as it holds a note: its own number when nothing else is on it, else the
   one left longest ago. What a channel says before its note (MPE puts a finger's bend, press and slide there) waits
   for the note, for only then is it known where it goes. The unnamed source (0) is never moved; the others keep off
   the channels it holds. A keyboard's channel 1 is no finger and stays.

   A source may have a track of its own (glow_source_track): a keyboard with a Lightpad either side, each its own
   instrument. The engine plays what comes in on the track it has selected, and reads that track's kind, octave and
   chords for it; so for the length of one message of such a source, its track is the one selected, and the selected
   one is put back behind it. A note keeps the track it started on, so nothing else of the engine sees the change. */
static void midi_out(glow *g, int pad, int status, int d1, int d2)
{
  const glow_engine *e = g->rt;
  const int own = g->cur && g->cur - 1 != g->focus;
  if (own) e->g_view(g->cur - 1);
  if (pad) e->g_midi_pad(status, d1, d2); else e->g_midi(status, d1, d2);
  if (own) e->g_view(g->focus);
}
static int is_finger(int pad, int ch) { return pad || ch > 0; }
static void finger_left(glow *g, finger_t *f)         /* it holds nothing any more */
{
  if (is_finger(f->pad, f->out)) { if (g->busy[f->out]) g->busy[f->out]--; g->let_go[f->out] = ++g->let_go_n; }
  memset(f->held, 0, sizeof f->held);
  f->n = f->out = f->said = f->pad = 0;               /* (the parameter it chose is the channel's, not the finger's) */
}
static int finger_channel(const glow *g, int src, int pad, int ch)   /* the engine's channel for a source's */
{
  if (!src || !is_finger(pad, ch) || !g->busy[ch]) return ch;
  int best = -1;
  for (int c = 1; c < 16; c++) if (!g->busy[c] && (best < 0 || g->let_go[c] < g->let_go[best])) best = c;
  return best < 0 ? ch : best;                        /* (fifteen fingers down already: two share, as they would have) */
}
#ifdef AG_HUB
static int driving(const glow *g, int src) { return src > 0 && src < GLOW_SOURCES && (g->drive[src][0] >= 0 || g->drive[src][1] >= 0 || g->drive[src][2] >= 0); }
static int drive_fingers(const glow *g, int src) { int n = 0; for (int ch = 0; ch < 16; ch++) n += g->finger[src][ch].n; return n; }
static void drive_clear(glow *g, int src) { memset(g->finger[src], 0, sizeof g->finger[src]); }
/* rest the destinations this source drives (the last finger up); one that another source holds too goes to where that
   one has it */
static void drive_rest(glow *g, int src)
{
  for (int a = 0; a < 3; a++) {
    const int dest = g->drive[src][a];
    int to = -1; uint32_t age = 0;
    g->drive_at[src][a] = 32768;
    if (dest < 0) continue;
    for (int s = 1; s < GLOW_SOURCES; s++) if (s != src && driving(g, s) && drive_fingers(g, s))
      for (int k = 0; k < 3; k++) if (g->drive[s][k] == dest) {
        const uint32_t ago = g->drive_n - g->drive_when[s][k];
        if (to < 0 || ago < age) { to = g->drive_at[s][k]; age = ago; }
      }
    if (to < 0) g->rt->g_post(PE_MOD_REST, dest, 0); else g->rt->g_post(PE_MOD, dest, to);
  }
}
static void drive_emit(glow *g, int src, int axis, int b)
{
  const int dest = g->drive[src][axis];
  if (dest < 0) return;
  if (b < 0) b = 0; else if (b > 65535) b = 65535;
  g->drive_at[src][axis] = (uint16_t)b;
  g->drive_when[src][axis] = ++g->drive_n;
  g->rt->g_post(PE_MOD, dest, b);
}
/* how many of the player's events a command makes, at most: it is taken only when there is room for them all */
static int makes(const glow *g, const cmd_t *c)
{
  if (c->op == CMD_MIDI || c->op == CMD_MIDI_PAD || c->op == CMD_SOURCE || c->op == CMD_DRIVE) return driving(g, c->src) ? 3 : 0;
  if (c->op == CMD_LOOP) return 1;
  if (c->op != CMD_POST) return 0;
  int n = 1;
  if (c->x == PE_LINK_LOST) for (int s = 1; s < GLOW_SOURCES; s++) if (driving(g, s)) n += 3;
  return n;
}
static void drive_midi(glow *g, int src, int status, int d1, int d2)
{
  const int st = status & 0xF0, ch = status & 15;
  finger_t *f = &g->finger[src][ch];
  if (st == 0x90 && d2) {                             /* a finger down: counted, not played */
    const uint32_t bit = 1u << (d1 & 31);
    if (!(f->held[d1 >> 5] & bit)) { f->held[d1 >> 5] |= bit; f->n++; }
    return;
  }
  if (st == 0x80 || st == 0x90) {                     /* a finger up: the last one rests all three */
    const uint32_t bit = 1u << (d1 & 31);
    if (!(f->held[d1 >> 5] & bit)) {                  /* (one that stayed down through a panic, and may have moved since) */
      if (drive_fingers(g, src) == 0) drive_rest(g, src);
      return;
    }
    f->held[d1 >> 5] &= ~bit;
    if (f->n && !--f->n && drive_fingers(g, src) == 0) drive_rest(g, src);
    return;
  }
  if (st == 0xE0) {                                   /* pitch bend: 14 bits, centre 8192: -1..1 */
    const int v = ((d2 & 127) << 7) | (d1 & 127);
    drive_emit(g, src, 0, v >= 8192 ? 32768 + (v - 8192) * 32767 / 8191 : 32768 - (8192 - v) * 32767 / 8192);
  } else if (st == 0xB0 && (d1 & 127) == 74) {        /* CC 74: 0..127, centre 64: -1..1 */
    const int v = d2 & 127;
    drive_emit(g, src, 1, v >= 64 ? 32768 + (v - 64) * 32767 / 63 : 32768 - (64 - v) * 32767 / 64);
  } else if (st == 0xD0) {                            /* channel pressure: 0..127: 0..1 */
    drive_emit(g, src, 2, 32768 + (d1 & 127) * 32767 / 127);
  } else if (st == 0xA0) {                            /* poly pressure on a held note: 0..1 */
    if (f->held[(d1 & 127) >> 5] >> (d1 & 31) & 1u) drive_emit(g, src, 2, 32768 + (d2 & 127) * 32767 / 127);
  } else if (st == 0xB0 && ((d1 & 127) == 120 || (d1 & 127) == 123)) {   /* all notes off */
    drive_clear(g, src); drive_rest(g, src);
  }
}
#endif
static void source_off(glow *g, int src)              /* every note it holds lets go */
{
#ifdef AG_HUB
  if (driving(g, src)) { drive_clear(g, src); drive_rest(g, src); return; }
#endif
  for (int ch = 0; ch < 16; ch++) {
    finger_t *f = &g->finger[src][ch];
    if (f->n) {
      g->cur = g->seat[src][ch];
      for (int k = 0; k < 128; k++) if (f->held[k >> 5] >> (k & 31) & 1u) midi_out(g, f->pad, 0x80 | f->out, k, 64);
      finger_left(g, f);
    }
    f->said = f->rpn = 0;
  }
}
static int alone(const glow *g, int src)              /* no other source holds a note */
{
  for (int s = 0; s < GLOW_SOURCES; s++) for (int ch = 0; ch < 16; ch++) if (s != src && g->finger[s][ch].n) return 0;
  return 1;
}
static void midi_in(glow *g, int src, int pad, int status, int d1, int d2)
{
  const int st = status & 0xF0, ch = status & 15;
  finger_t *f = &g->finger[src][ch];
  if (g->gone[src]) return;
#ifdef AG_HUB
  if (driving(g, src)) { drive_midi(g, src, status, d1, d2); return; }
#endif
  g->cur = g->seat[src][ch];                          /* (the track this channel of the source plays: midi_out) */
  if (st == 0x80 || st == 0x90) {
    const uint32_t bit = 1u << (d1 & 31);
    if (st == 0x90 && d2) {
      if (!f->n) {
        const int out = finger_channel(g, src, pad, ch);
        f->out = (uint8_t)out; f->pad = (uint8_t)pad;
        if (is_finger(pad, out)) g->busy[out]++;
        if (f->said & SAID_BEND) midi_out(g, pad, 0xE0 | out, f->bend_l, f->bend_h);
        if (f->said & SAID_PRESS) midi_out(g, pad, 0xD0 | out, f->press, 0);
        if (f->said & SAID_SLIDE) midi_out(g, pad, 0xB0 | out, 74, f->slide);
        f->said = 0;
      }
      if (!(f->held[d1 >> 5] & bit)) { f->held[d1 >> 5] |= bit; f->n++; }
      midi_out(g, pad, 0x90 | f->out, d1, d2);
      /* (a person's note: the engine's own loops, arps and phrases do not come this way. It is on the track of its
         source's seat, or on the selected one) */
      uint32_t n = (atomic_load_explicit(&g->played, memory_order_relaxed) >> 2) + 1u;
      if (n > PLAYED_MAX) n = 1u;
      atomic_store_explicit(&g->played, n << 2 | (uint32_t)(g->cur ? g->cur - 1 : g->focus), memory_order_relaxed);
    } else {
      /* A named source's lift of a note it holds no more is passed over: its notes were ended for it (source_off,
         PE_LINK_LOST) and the key came up afterwards, and its channel's number may by now be another's finger. */
      if (src && !(f->held[d1 >> 5] & bit)) return;
      midi_out(g, pad, st | (f->n ? f->out : ch), d1, d2);
      if (f->held[d1 >> 5] & bit) { f->held[d1 >> 5] &= ~bit; if (!--f->n) finger_left(g, f); }
    }
    return;
  }
  if (src && st == 0xA0 && !(f->held[d1 >> 5] >> (d1 & 31) & 1u)) return;   /* (so is its pressure on such a key) */
  if (st == 0xB0 && (d1 == 120 || d1 == 123)) {       /* all notes off: this source's own, when another plays too */
    if (!src || alone(g, src)) { midi_out(g, pad, status, d1, d2); for (int c = 0; c < 16; c++) if (g->finger[src][c].n) finger_left(g, &g->finger[src][c]); }
    else source_off(g, src);
    return;
  }
  /* How far a full bend goes is said in three messages (RPN 0: CC 101, 100, then 6). Another source's may come between
     them, and a note may move the channel: so they are put together here and go to the engine as one, closed again
     behind them. Any other parameter's value is nothing the engine knows. */
  if (src && st == 0xB0 && (d1 == 6 || (d1 >= 98 && d1 <= 101))) {
    if (d1 == 101) { f->rpn_m = (uint8_t)d2; f->rpn |= RPN_M; }
    else if (d1 == 100) { f->rpn_l = (uint8_t)d2; f->rpn |= RPN_L; }
    else if (d1 != 6) f->rpn = 0;                     /* (an NRPN) */
    else if (f->rpn == (RPN_M | RPN_L) && !f->rpn_m && !f->rpn_l) {
      const int out = 0xB0 | (f->n ? f->out : ch);
      midi_out(g, pad, out, 101, 0); midi_out(g, pad, out, 100, 0); midi_out(g, pad, out, 6, d2);
      midi_out(g, pad, out, 101, 127); midi_out(g, pad, out, 100, 127);
    }
    return;
  }
  if (src && !f->n && is_finger(pad, ch)) {
    if (st == 0xE0) { f->said |= SAID_BEND; f->bend_l = (uint8_t)d1; f->bend_h = (uint8_t)d2; return; }
    if (st == 0xD0) { f->said |= SAID_PRESS; f->press = (uint8_t)d1; return; }
    if (st == 0xB0 && d1 == 74) { f->said |= SAID_SLIDE; f->slide = (uint8_t)d2; return; }
  }
  /* (What is left for a channel without a note of this source's is nothing the engine keeps by the channel: a pedal,
     a keyboard's wheels on channel 1, how far a bend goes.) */
  midi_out(g, pad, st == 0xF0 ? status : st | (f->n ? f->out : ch), d1, d2);
}

static void play(glow *g, const cmd_t *c)
{
  const glow_engine *e = g->rt;
  switch (c->op) {
  case CMD_MIDI: midi_in(g, c->src, 0, c->x, c->y, c->z); break;
  case CMD_MIDI_PAD: midi_in(g, c->src, 1, c->x, c->y, c->z); break;
  case CMD_SOURCE:
    source_off(g, c->src);
#ifdef AG_HUB
    for (int a = 0; a < 3; a++) g->drive[c->src][a] = -1;   /* (the number may be another instrument's next: that one plays) */
#endif
    g->gone[c->src] = c->x == 0; g->link[c->src] = GLOW_LINK_OTHER; break;
  case CMD_LINK: g->link[c->src] = (uint8_t)c->x; break;
  case CMD_WAITS:
    for (int k = 0; k < GLOW_LINKS; k++) {
      for (int b = 0; b < WAIT_BINS; b++) atomic_store_explicit(&g->w_bin[k][b], 0u, memory_order_relaxed);
      atomic_store_explicit(&g->w_bare[k], 0u, memory_order_relaxed);
      atomic_store_explicit(&g->w_over[k], 0u, memory_order_relaxed);
      atomic_store_explicit(&g->w_worst[k], 0u, memory_order_relaxed);
    }
    break;
  case CMD_TRACK: for (int ch = c->x; ch <= c->y && ch < 16; ch++) g->seat[c->src][ch] = (uint8_t)c->z; break;
  case CMD_POST:
    e->g_post(c->x, c->y, c->z);
    /* (the track it will have selected, as ag_play.c agp_block reads these two: nothing else of the engine's changes it) */
    if (c->x == PE_SELECT) g->focus_next = (uint8_t)((c->y & 255) >= TRACKS ? TRACKS - 1 : c->y & 255);
    else if (c->x == PE_SIDE) g->focus_next = (uint8_t)((g->focus_next + 1) & (TRACKS - 1));
#ifdef AG_HUB
    /* (the player rests every destination itself: the fingers that drove them are forgotten with that) */
    if (c->x == PE_PANIC) for (int s = 1; s < GLOW_SOURCES; s++) if (driving(g, s)) { drive_clear(g, s); for (int a = 0; a < 3; a++) g->drive_at[s][a] = 32768; }
#endif
    if (c->x == PE_LINK_LOST) {
#ifdef AG_HUB
      for (int s = 1; s < GLOW_SOURCES; s++) if (driving(g, s)) { drive_clear(g, s); drive_rest(g, s); }
#endif
      for (int s = 0; s < GLOW_SOURCES; s++) for (int ch = 0; ch < 16; ch++) { if (g->finger[s][ch].n) finger_left(g, &g->finger[s][ch]); g->finger[s][ch].said = 0; }
    }
    break;
  case CMD_SET: e->g_set(c->x, c->y, c->v); break;
  case CMD_SLOT: {                                    /* a sound into a slot, or the slot empty: what it held, and a
                                                         sound the engine refuses, go back to the screens' thread */
    glow_sound *s = c->snd, *old = g->rt_slot[c->x], *bad = 0;
    if (s && slot_in(e, c->x, s, 1)) g->rt_slot[c->x] = s;
    else { slot_out(e, c->x); g->rt_slot[c->x] = 0; bad = s; }
    uint32_t t = atomic_load_explicit(&g->ack_tail, memory_order_relaxed);
    g->ack[t & (ACKS - 1)].old = old; g->ack[t & (ACKS - 1)].bad = bad;   /* (room: glow_put sends no more than ACKS) */
    atomic_store_explicit(&g->ack_tail, t + 1u, memory_order_release);
    break; }
  case CMD_SONG:                                      /* the loops of another program's end, in place of any */
    e->g_song_load(g->song_in, g->song_in_n);
    atomic_store_explicit(&g->song_rev, e->g_song_rev(), memory_order_release);
    atomic_store_explicit(&g->song_taken, 1, memory_order_release);
    break;
#ifdef AG_HUB
  case CMD_LOOP: {                                    /* a written loop: staged for the block that starts now */
    int idx = c->x & 3;
    g->lq_done++;
    if (e->g_loop_stage) e->g_loop_stage(g->lq[idx].notes, g->lq[idx].n, g->lq[idx].track, g->lq[idx].slot, g->lq[idx].bars, g->lq[idx].flags);
    break; }
  case CMD_DRIVE: {                                   /* a source as a control: the destinations of its three axes */
    const int src = c->src;
    if (src <= 0 || src >= GLOW_SOURCES) break;
    source_off(g, src);                               /* (its notes let go, or its old destinations rest) */
    for (int a = 0; a < 3; a++) g->drive_at[src][a] = 32768;
    g->drive[src][0] = c->x >= 0 && c->x < AGM_N ? (int16_t)c->x : -1;
    g->drive[src][1] = c->y >= 0 && c->y < AGM_N ? (int16_t)c->y : -1;
    g->drive[src][2] = c->z >= 0 && c->z < AGM_N ? (int16_t)c->z : -1;
    break; }
#endif
  default: break;
  }
}

/* The song's changes told, and its next piece copied when a copy is wanted. It is of one moment: when the song changed
   since the first piece, it is begun again. */
static void song_step(glow *g)
{
  const glow_engine *e = g->rt;
  const uint32_t rev = e->g_song_rev();
  if (rev != atomic_load_explicit(&g->song_rev, memory_order_relaxed)) atomic_store_explicit(&g->song_rev, rev, memory_order_release);
  if (atomic_load_explicit(&g->song_st, memory_order_acquire) != SONG_ASKED) return;
  if (g->song_at < 0 || g->song_of != rev) { g->song_at = 0; g->song_of = rev; g->song_n = e->g_song_size(); }
  g->song_at += e->g_song_read((unsigned)g->song_at, g->song + g->song_at, g->song_n - g->song_at < SONG_PIECE ? g->song_n - g->song_at : SONG_PIECE);
  if (g->song_at < g->song_n) return;
  g->song_at = -1;
  atomic_store_explicit(&g->song_st, SONG_READY, memory_order_release);
}

/* A note-on of a named source on its way to the engine: how long since its source put its time on it (`at`: when the
   frames it sounds in are due out). One that is ahead of its frames is on time. */
static void waited(glow *g, const cmd_t *c, uint64_t at)
{
  if ((c->x & 0xF0) != 0x90 || !c->z || !c->src) return;
  const int k = g->link[c->src];
  if (!c->when || (c->when > at && c->when - at > FAR_NS)) {   /* (no time, or one that is not on our clock) */
    atomic_fetch_add_explicit(&g->w_bare[k], 1u, memory_order_relaxed); return;
  }
  const uint64_t us64 = at > c->when ? (at - c->when) / 1000u : 0u;
  const uint32_t us = us64 > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)us64;
  const uint32_t b = us / WAIT_BIN_US;
  atomic_fetch_add_explicit(&g->w_bin[k][b < WAIT_BINS ? b : WAIT_BINS - 1], 1u, memory_order_relaxed);
  if (us > GLOW_WAIT_LIMIT_US) atomic_fetch_add_explicit(&g->w_over[k], 1u, memory_order_relaxed);
  if (us > atomic_load_explicit(&g->w_worst[k], memory_order_relaxed)) atomic_store_explicit(&g->w_worst[k], us, memory_order_relaxed);
}

void glow_render_midi(glow *g, int32_t offset, int pad, int status, int d1, int d2)
{
  if (g->rt_n >= RT_EVENTS) { atomic_fetch_add_explicit(&g->n_dropped, 1u, memory_order_relaxed); return; }
  int i = g->rt_n++;
  g->rt_ev[i].offset = offset; g->rt_ev[i].pad = (uint8_t)(pad != 0); g->rt_ev[i].status = (uint8_t)status;
  g->rt_ev[i].d1 = (uint8_t)(d1 & 127); g->rt_ev[i].d2 = (uint8_t)(d2 & 127);
}

static void snap_publish(glow *g)
{
  memcpy(g->snap[g->snap_w], g->rt->g_snap(), (size_t)g->snap_len * sizeof(float));
  uint32_t was = atomic_exchange_explicit(&g->snap_mid, (uint32_t)g->snap_w | SNAP_NEW, memory_order_acq_rel);
  g->snap_w = (int)(was & 3u);
  atomic_fetch_add_explicit(&g->n_snaps, 1u, memory_order_relaxed);
}

int glow_heard(glow *g, int on)
{
  if (on && !g->heard && !(g->heard = malloc(HEARD * sizeof *g->heard))) return 0;
  if (on) atomic_store_explicit(&g->heard_r, atomic_load_explicit(&g->heard_w, memory_order_acquire), memory_order_release);
  atomic_store_explicit(&g->heard_on, on != 0, memory_order_release);
  return 1;
}
int glow_heard_read(glow *g, float *l, float *r, int cap)
{
  const uint32_t at = atomic_load_explicit(&g->heard_r, memory_order_relaxed), n = atomic_load_explicit(&g->heard_w, memory_order_acquire) - at;
  const int k = n < (uint32_t)cap ? (int)n : cap;
  for (int i = 0; i < k; i++) { const float *f = g->heard[(at + (uint32_t)i) & (HEARD - 1)]; l[i] = f[0]; r[i] = f[1]; }
  atomic_store_explicit(&g->heard_r, at + (uint32_t)k, memory_order_release);
  return k;
}
/* the frames just made to the reader, then the click into them; what the reader has left no room for is left out */
static float to_full(float x) { return x > 1.0f ? 1.0f : x < -1.0f ? -1.0f : x; }
static void heard_put(glow *g, float *l, float *r, int n)
{
  const uint32_t at = atomic_load_explicit(&g->heard_w, memory_order_relaxed);
  if (at - atomic_load_explicit(&g->heard_r, memory_order_acquire) <= HEARD - (uint32_t)n) {
    for (int i = 0; i < n; i++) { float *f = g->heard[(at + (uint32_t)i) & (HEARD - 1)]; f[0] = l[i]; f[1] = r[i]; }
    atomic_store_explicit(&g->heard_w, at + (uint32_t)n, memory_order_release);
  }
  for (int i = 0; i < n; i++) { l[i] = to_full(l[i] + g->click[i]); r[i] = to_full(r[i] + g->click[i]); }
}

/* ---- cables' lanes ---- */
glow_lanes *glow_lanes_of(glow *g) { return &g->lanes; }
float glow_lane_at(glow *g, int lane) { return lane < 0 || lane >= GLOW_LANES ? 0 : atomic_load_explicit(&g->lanes.v[lane], memory_order_relaxed); }
void glow_lane_say(glow_lanes *b, int seat, const float *v, int n)
{
  b->when[seat] = b->now;
  for (int i = 0; i < n && i < GLOW_SOCKETS; i++) {
    float x = v[i] > -1.0f ? v[i] : -1.0f;             /* (and what is no number) */
    atomic_store_explicit(&b->v[GLOW_LANE_OF(seat, i)], x < 1.0f ? x : 1.0f, memory_order_relaxed);
  }
}
void glow_hand_say(glow_lanes *b, int hand, const float *v)
{
  for (int i = 0; i < 3; i++) atomic_store_explicit(&b->hand[3 * hand + i], v[i] > -1.0f ? v[i] < 1.0f ? v[i] : 1.0f : -1.0f, memory_order_relaxed);
}
/* after each block: what the players did, evened out, and the lanes of the seats that said nothing */
static void lanes_step(glow *g)
{
  glow_lanes *b = &g->lanes;
  float says[AG_TRACKS * AG_SAYS];
  const float dt = (float)g->q / g->sr, up = dt / (dt + 0.004f), down = dt / (dt + 0.12f), even = dt / (dt + 0.008f);
  g->rt->says(says);
  for (int t = 0; t < AG_TRACKS; t++) {
    const float *s = says + AG_SAYS * t; float *a = b->at + 4 * t;
    const float high = s[3] < 0 ? a[3] : (s[3] - 24.0f) / 84.0f;
    a[0] += ((s[0] > 1.0f ? 1.0f : s[0]) - a[0]) * (s[0] > a[0] ? up : down);
    a[1] += (s[1] - a[1]) * even; a[2] += (s[2] - a[2]) * even; a[3] = high < 0 ? 0 : high > 1.0f ? 1.0f : high;
    for (int i = 0; i < 4; i++) {
      if (a[i] < 1e-5f && a[i] > -1e-5f) a[i] = 0;
      atomic_store_explicit(&b->v[GLOW_LANE_PLAYER + 4 * t + i], a[i] > 1.0f ? 1.0f : a[i], memory_order_relaxed);
    }
  }
  /* (a finger's reports come every 10 ms or so: evened out over that; let go, they are back in a tenth of a second) */
  const float with = dt / (dt + 0.010f), back = dt / (dt + 0.030f);
  for (int i = 0; i < 3 * GLOW_HANDS; i++) {
    const float to = atomic_load_explicit(&b->hand[i], memory_order_relaxed), is = atomic_load_explicit(&b->v[GLOW_LANE_HAND + i], memory_order_relaxed);
    if (to == is) continue;
    float x = is + (to - is) * (to == 0 ? back : with);
    if (x - to < 1e-4f && to - x < 1e-4f) x = to;
    atomic_store_explicit(&b->v[GLOW_LANE_HAND + i], x, memory_order_relaxed);
  }
  b->now++;
  for (int s = 0; s < GLOW_SEATS; s++) if (b->now - b->when[s] == 3) for (int i = 0; i < GLOW_SOCKETS; i++) atomic_store_explicit(&b->v[GLOW_LANE_OF(s, i)], 0.0f, memory_order_relaxed);
}

void glow_render(glow *g, float *l, float *r, int32_t frames, uint64_t now_ns)
{
  const glow_engine *e = g->rt;
  const int q = g->q;
  int32_t done = 0;
  uint64_t played = 0;
  if (frames <= 0) return;
  if (g->left_n) {                                    /* what the last 32 frames left over */
    int k = g->left_n < frames ? g->left_n : frames;
    memcpy(l, g->left_l, (size_t)k * sizeof(float)); memcpy(r, g->left_r, (size_t)k * sizeof(float));
    g->left_l += k; g->left_r += k; g->left_n -= k; done = k;
  }
  while (done < frames) {
    /* the engine's next frames are the host's [done, done + q): every event due before their end plays now */
    const int32_t end = done + q;
    int i = 0;
    for (; i < g->rt_n && g->rt_ev[i].offset < end; i++) {
      midi_in(g, 0, g->rt_ev[i].pad, g->rt_ev[i].status, g->rt_ev[i].d1, g->rt_ev[i].d2);
      played++;
    }
    if (i) { g->rt_n -= i; memmove(g->rt_ev, g->rt_ev + i, (size_t)g->rt_n * sizeof g->rt_ev[0]); }
    const uint64_t due = now_ns ? now_ns + (uint64_t)((double)end * g->ns_frame) : UINT64_MAX;
    int posts = 0;
    for (int p = 0; p < GLOW_PORTS; p++) {
      const cmd_t *c;
      int here = 0;                                   /* (this port's own) */
      while ((c = port_next(&g->port[p])) != 0 && (c->when < due || c->when - due > FAR_NS)) {
#ifdef AG_HUB
        const int more = makes(g, c);
        if (c->op == CMD_SONG && here) break;         /* (a song comes in place of what was asked for before it) */
#else
        const int more = c->op == CMD_POST;
#endif
        if (more && posts + more > POSTS) break;      /* (the port's later events keep their place behind it) */
        posts += more; here += more;
        if (now_ns && (c->op == CMD_MIDI || c->op == CMD_MIDI_PAD)) waited(g, c, now_ns + (uint64_t)((double)done * g->ns_frame));
        play(g, c); port_took(&g->port[p]); played++;
      }
    }
    const int apart = atomic_load_explicit(&g->heard_on, memory_order_acquire);
    if (apart) memset(g->click, 0, sizeof g->click);
    e->click_to(apart ? g->click : 0);
    float *L = e->g_render(q), *R = e->g_out_r();
#ifdef AG_HUB
    if (g->lq_done != g->lq_acked) {
      atomic_store_explicit(&g->lq_head, g->lq_done, memory_order_release);
      g->lq_acked = g->lq_done;
    }
#endif
    if (apart) heard_put(g, L, R, q);
    lanes_step(g);
    g->focus = g->focus_next;                         /* (the engine took its events before it made these frames) */
    song_step(g);
    int k = frames - done < q ? frames - done : q;
    memcpy(l + done, L, (size_t)k * sizeof(float)); memcpy(r + done, R, (size_t)k * sizeof(float));
    if (k < q) { g->left_l = L + k; g->left_r = R + k; g->left_n = q - k; }
    done += k;
    atomic_fetch_add_explicit(&g->n_frames, (uint64_t)q, memory_order_relaxed);
    g->snap_since += q;
    if (g->snap_since >= g->snap_every) { g->snap_since = 0; snap_publish(g); }
  }
  for (int i = 0; i < g->rt_n; i++) g->rt_ev[i].offset -= frames;   /* (a block that needed no new frames: its list waits) */
  if (played) atomic_fetch_add_explicit(&g->n_events, played, memory_order_relaxed);
  atomic_fetch_add_explicit(&g->n_blocks, 1u, memory_order_relaxed);
  if ((uint32_t)frames > atomic_load_explicit(&g->n_longest, memory_order_relaxed))
    atomic_store_explicit(&g->n_longest, (uint32_t)frames, memory_order_relaxed);
  float top = 0.0f;                                   /* how long nothing has been heard: a host may let the sound sleep */
  for (int32_t i = 0; i < frames; i++) {
    const float a = l[i] < 0.0f ? -l[i] : l[i], b = r[i] < 0.0f ? -r[i] : r[i];
    if (a > top) top = a;
    if (b > top) top = b;
  }
  if (top > QUIET) atomic_store_explicit(&g->n_quiet, 0u, memory_order_relaxed);
  else atomic_fetch_add_explicit(&g->n_quiet, (uint64_t)frames, memory_order_relaxed);
}

/* ---- for the screens -------------------------------------------------------------------------------------------- */
const float *glow_snap_(glow *g)                       /* the newest picture, kept where it is */
{
  if (atomic_load_explicit(&g->snap_mid, memory_order_acquire) & SNAP_NEW) {
    uint32_t was = atomic_exchange_explicit(&g->snap_mid, (uint32_t)g->snap_r, memory_order_acq_rel);
    g->snap_r = (int)(was & 3u); g->snap_seq++;
  }
  return g->snap[g->snap_r];
}
int glow_snapshot(glow *g, float *out, int cap)
{
  glow_pump(g);                                       /* (the screens ask every frame: what waited goes on its way) */
  glow_snap_(g);
  if (g->snap_told == g->snap_seq) return 0;
  g->snap_told = g->snap_seq;
  int n = g->snap_len < cap ? g->snap_len : cap;
  if (n > 0) memcpy(out, g->snap[g->snap_r], (size_t)n * sizeof(float));
  return 1;
}

void glow_waits_read(const glow *g, int link, glow_waits *out)
{
  memset(out, 0, sizeof *out);
  if (link < 0 || link >= GLOW_LINKS) return;
  uint32_t n[WAIT_BINS], all = 0;
  for (int b = 0; b < WAIT_BINS; b++) { n[b] = atomic_load_explicit(&g->w_bin[link][b], memory_order_relaxed); all += n[b]; }
  out->notes = all;
  out->bare = atomic_load_explicit(&g->w_bare[link], memory_order_relaxed);
  out->over = atomic_load_explicit(&g->w_over[link], memory_order_relaxed);
  out->worst_us = atomic_load_explicit(&g->w_worst[link], memory_order_relaxed);
  uint32_t seen = 0;                                  /* the bin the middle one is in, by its middle */
  for (int b = 0; b < WAIT_BINS && all; b++) {
    seen += n[b];
    if (seen * 2u >= all) { out->median_us = (uint32_t)b * WAIT_BIN_US + WAIT_BIN_US / 2; break; }
  }
}

int glow_played(const glow *g, uint32_t *notes)
{
  const uint32_t v = atomic_load_explicit(&g->played, memory_order_relaxed);
  if (notes) *notes = v >> 2;
  return v ? (int)(v & 3u) : -1;
}

void glow_stats_read(const glow *g, glow_stats *out)
{
  out->frames = atomic_load_explicit(&g->n_frames, memory_order_relaxed);
  out->blocks = atomic_load_explicit(&g->n_blocks, memory_order_relaxed);
  out->events = atomic_load_explicit(&g->n_events, memory_order_relaxed);
  out->dropped = atomic_load_explicit(&g->n_dropped, memory_order_relaxed);
  out->waited = atomic_load_explicit(&g->n_waited, memory_order_relaxed);
  out->quiet = atomic_load_explicit(&g->n_quiet, memory_order_relaxed);
  out->longest = atomic_load_explicit(&g->n_longest, memory_order_relaxed);
  out->snaps = atomic_load_explicit(&g->n_snaps, memory_order_relaxed);
}
