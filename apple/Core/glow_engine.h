/* GlowCore, inside – one copy of the engine as a table of its functions, and the copies this build holds.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky). */
#ifndef GLOW_ENGINE_H
#define GLOW_ENGINE_H
#include "glow_build.h"
#include <stdint.h>
#include <stddef.h>
#ifndef __cplusplus
#include <stdatomic.h>
#endif
#include "ag_engine.h"
#include "include/glowcore.h"                 /* (glue.h's lists and numbers, and glow_names: the table's first part) */

#if defined(__clang__)
#pragma clang assume_nonnull begin
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wnullability-completeness"
#endif
typedef struct glow_engine {
  glow_names names;                           /* what the screens may ask a copy (glowcore.h) */
  GLUE_PLAY(GLOW_FIELD)
  GLUE_PCM(GLOW_FIELD)
  GLUE_PAD(GLOW_FIELD)
  GLUE_SLOTS(GLOW_FIELD)
#ifdef AG_HUB
  GLUE_HUB(GLOW_FIELD)
#endif
  GLUE_HOSTPAD(GLOW_FIELD)
  /* a person's own sound into a slot, from this host's own tables (ag_engine.h ag_pcm_slot) */
  int (*pcm_slot)(int slot, const agb_sound *b, const agb_zone *z, int nz, const ag_pcm *GLOW_NULLABLE sm, int ns);
  /* and a synth voice into one (ag_engine.h ag_pcm_slot_synth) */
  int (*pcm_synth)(int slot, const agb_sound *b, const agb_synth *o);
  /* and an instrument of the host's (ag_engine.h ag_pcm_slot_host) */
  int (*pcm_host)(int slot, const agb_sound *b, const ag_host *GLOW_NULLABLE h);
  int (*fx_place)(int place, const ag_host *GLOW_NULLABLE h);   /* (ag_engine.h ag_fx_place) */
  void (*says)(float *to);                            /* (ag_engine.h ag_says) */
  void (*click_to)(float *GLOW_NULLABLE to);          /* the click apart from the mix (ag_engine.h ag_click_to) */
  /* everything the copy may change: what starts at zero [bss, bss_end) and what starts with a value [data, data_end).
     glowcore.c puts a copy back as the program found it before it is opened again. */
  unsigned char *bss, *bss_end, *data, *data_end;
} glow_engine;
#if defined(__clang__)
#pragma clang diagnostic pop
#pragma clang assume_nonnull end
#endif

/* A sound that is an instrument of its own (ag_engine.h ag_host), for the layer's own files (glow_tropic.c): bytes is what
   it holds; rate says at which rate it will be asked to play (before it is put, and when the engine is opened again: never
   while it plays; 0: it cannot); gone frees it. From here on the sound's: gone is called when it is freed, on the screens' thread. */
glow_sound *GLOW_NULLABLE glow_sound_host(const uint8_t *GLOW_NONNULL sound, const ag_host *GLOW_NONNULL h, size_t bytes,
                                          int (*GLOW_NULLABLE rate)(void *GLOW_NULLABLE ctx, float sr), void (*GLOW_NULLABLE gone)(void *GLOW_NULLABLE ctx));

/* Where cables come from (glowcore.h, GLOW_LANE_*), as the audio thread leaves it: for glow_agm.c. A seat's lanes are its module's to
   write, each block (glow_lane_say); when it doesn't, because it is gone or passed by, they are 0 again two blocks later. */
#ifndef __cplusplus
struct glow_lanes { _Atomic float v[GLOW_LANES]; uint32_t when[GLOW_SEATS], now; float at[16]; _Atomic float hand[3 * GLOW_HANDS]; };
#endif
void glow_lane_say(glow_lanes *GLOW_NONNULL b, int seat, const float *GLOW_NONNULL v, int n);
/* what a hand asks of its three lanes, from the screens' thread: they get there evenly */
void glow_hand_say(glow_lanes *GLOW_NONNULL b, int hand, const float *GLOW_NONNULL v);

extern const glow_engine *GLOW_NONNULL const glow_copies[];   /* copies/glow_copies.c */
extern const int glow_copies_n;                  /* (two for each engine of one view: 2 * glow_engines()) */

/* a copy by itself, as the program found it, for whoever in the layer plays one that nobody hears (glow_land.c): no queue, no
   screens' copy, and one thread at a time. 0: every copy of the build is taken. `again`: as it was at the start once more */
const glow_engine *GLOW_NULLABLE glow_copy_take_(int *GLOW_NONNULL which);
void glow_copy_again_(int which);
void glow_copy_give_(int which);
/* a sound that no engine has into its slot (1), which stays the caller's: it frees it after the copy was given back or started
   again. Samples may be in several copies at once; an instrument of its own (glow_sound_alone_) only in one */
int glow_copy_slot_(const glow_engine *GLOW_NONNULL e, int slot, const glow_sound *GLOW_NONNULL s, float sr);
int glow_sound_alone_(const glow_sound *GLOW_NONNULL s);

/* for the layer's own files (glow_roli.c, touch/glow_play.c), on the screens' thread: an engine's screens' copy, the track glow_view was
   last given, and GS_BEND and GS_MPE as glow_set last had them (the engine keeps them but does not tell) */
const glow_engine *GLOW_NONNULL glow_ui_(const glow *GLOW_NONNULL g);
int glow_view_(const glow *GLOW_NONNULL g);
/* the same of another view (a view that is none: the first), and what a view's Lightpad driver says of its pad: every
   channel it sends on is a finger (GS_PAD_LINK), its slide is measured from where a finger landed (GS_SLIDE_REL) */
const glow_engine *GLOW_NONNULL glow_vw_(const glow *GLOW_NONNULL g, int view);
int glow_view_of_(const glow *GLOW_NONNULL g, int view);
void glow_pad_told_(glow *GLOW_NONNULL g, int view, int set, int rel);
int glow_bend_(const glow *GLOW_NONNULL g);
int glow_mpe_(const glow *GLOW_NONNULL g);
int glow_oct_(const glow *GLOW_NONNULL g, int track);   /* (GS_TR_OCT too) */
int glow_grid_oct_(const glow *GLOW_NONNULL g);          /* (and GS_GRID_OCT) */
/* the newest picture of what plays (glue.c g_snap: 16 numbers, then GLOW_SNAP_VOICE a voice, first its track, its note
   and, sixth, how loud it is). Taking it here leaves it new for glow_snapshot. Good until the next call of either. */
#define GLOW_SNAP_VOICES 16
#define GLOW_SNAP_VOICE 8
const float *GLOW_NONNULL glow_snap_(glow *GLOW_NONNULL g);

#endif
