/* GlowCore – AFTERGLOW's engine for a native host: the iPhone and iPad apps (apple/).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * The engine is the one the FM-1 and the iPad pages play (app/ and ipad/core/glue.c), compiled as it is. This layer is
 * what a native host needs around it, in plain C with no Apple header, so that all of it is built and tested on Linux
 * too (test/):
 *   - two copies of the engine, as a page has them: one that plays, on the audio thread, and one the screens read
 *     names, colours, chords and grid notes from. A setting goes to both; nothing of the engine is shared by threads;
 *   - queues that carry notes and settings to the audio thread without a lock or an allocation there;
 *   - blocks of any length from an engine that always makes 32 frames at a time, so the sound and the timing are the
 *     same whatever buffer the host asks for;
 *   - a picture of what plays (glue.c's snapshot), handed to the screens without a lock;
 *   - an engine that opens exactly as the program first found it, every time.
 *
 * Who may call what:
 *   the screens' thread  glow_open, glow_close, glow_set, glow_get, glow_view, glow_names_of, glow_snapshot, glow_idle,
 *                        glow_pump, and glow_midi / glow_post on GLOW_PORT_SCREEN
 *   a port's thread      glow_midi and glow_post on that port: one thread at a time on a port (Core MIDI's thread on
 *                        GLOW_PORT_MIDI, say), never the audio thread
 *   the audio thread     glow_render_midi and glow_render
 *   any thread           glow_stats_read, glow_engines, glow_sample_rate, glow_quantum, glow_snap_len */
#ifndef GLOWCORE_H
#define GLOWCORE_H
#include <stdint.h>
#include <stddef.h>

/* glue.h: the numbers glow_set takes (GS_*) and the lists of the engine's functions; not the functions themselves,
   which a native program reaches only through a glow */
#ifndef GLUE_NO_DECL
#define GLUE_NO_DECL
#endif
#include "glue.h"

#ifdef __cplusplus
extern "C" {
#endif

/* (for Swift: no pointer here is ever null but where GLOW_NULLABLE says so) */
#if defined(__clang__)
#pragma clang assume_nonnull begin
#define GLOW_NULLABLE _Nullable
#define GLOW_NONNULL _Nonnull
#else
#define GLOW_NULLABLE
#define GLOW_NONNULL
#endif
#define GLOW_FIELD(r, n, p) r (*n) p;

typedef struct glow glow;

/* ---- opening ------------------------------------------------------------------------------------------------- */
typedef struct glow_config {
  float sample_rate;                   /* Hz: 8000 .. 192000 */
  int32_t quantum;                     /* frames the engine makes at a time: 0 for the usual 32; else a multiple of 32,
                                          at most 256 (a test compares 128 with a page's blocks) */
  int32_t snap_frames;                 /* a new picture for the screens every so many frames: 0 for 384 (125 a second
                                          at 48 kHz) */
} glow_config;

int glow_engines(void);                /* the engines this build holds: so many may be open at once */
/* An engine, silent, with AFTERGLOW's settings as it starts: 0 when every engine is open or the config is not sane.
   Opened again after a close it is the same engine to the last bit (test/: restart). */
glow *GLOW_NULLABLE glow_open(const glow_config *cfg);
void glow_close(glow *GLOW_NULLABLE g);   /* the audio thread has stopped calling glow_render before this */
float glow_sample_rate(const glow *g);
int glow_quantum(const glow *g);

/* ---- settings: the screens' thread ----------------------------------------------------------------------------
   glue.h's GS_*. The screens' copy has the value at once; the copy that plays gets it before its next 32 frames, in
   the order the settings and the screen's notes were given. */
void glow_set(glow *g, int what, int a, float v);
float glow_get(const glow *g, int what, int a);
void glow_view(glow *g, int track);      /* the track the screens' grid shows (after a PE_SELECT) */

/* What the screens may ask: names, colours, the grid's notes, chords, the arp (glue.h's lists). They read the screens'
   copy, on the screens' thread. A name is the engine's own string: copy it before the next glow_set. */
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wnullability-completeness"   /* (the lists' own pointers: a name is never null) */
#endif
typedef struct glow_names {
  GLUE_QUERY(GLOW_FIELD)
  GLUE_GROOVE(GLOW_FIELD)
  GLUE_PCM_QUERY(GLOW_FIELD)
} glow_names;
#if defined(__clang__)
#pragma clang diagnostic pop
#endif
const glow_names *glow_names_of(const glow *g);

/* ---- notes and the player's events ------------------------------------------------------------------------------
   A port is one source: each has a queue of its own to the audio thread, and one thread at a time may send on it.
   when_ns: 0 plays at once (before the next 32 frames); else the time it should play, in nanoseconds on the clock
   glow_render's now_ns is on (a time already past plays at once, and so does one more than two seconds ahead: no
   event waits longer than that). A port's events play in the order they were sent.
   -> 1 queued; 0 the port's queue is full and the event is dropped (GLOW_PORT_SCREEN never drops: what does not fit
   waits on the screens' thread, and glow_pump or the next call sends it). */
enum { GLOW_PORT_SCREEN, GLOW_PORT_MIDI, GLOW_PORT_PAD, GLOW_PORT_AUX, GLOW_PORTS };
/* a MIDI message. pad 0: a keyboard (channel 1 keys, channels 2-16 fingers, as AFTERGLOW reads it); pad 1: a pad or
   the screen (every channel a finger) */
int glow_midi(glow *g, int port, uint64_t when_ns, int pad, int status, int d1, int d2);
/* one of the player's events (app/ag_play.h PE_*: a 0..255, b 0..65535) */
int glow_post(glow *g, int port, uint64_t when_ns, int ev, int a, int b);
void glow_pump(glow *g);                 /* the screens' thread: what waited goes to the queue */
int glow_idle(const glow *g);            /* 1: the audio thread has taken everything sent so far */

/* ---- the audio thread --------------------------------------------------------------------------------------- */
/* A MIDI message from the host's own event list (an Audio Unit's render events), offset frames into the block that
   the next glow_render makes. Call in the list's order, before that glow_render. */
void glow_render_midi(glow *g, int32_t offset, int pad, int status, int d1, int d2);
/* frames of sound (any number) into l and r, -1..1. now_ns: the time the block's first frame stands for, on the clock
   the events' when_ns are on; 0 when the host has no such clock (then every event plays at once). An event plays at
   the start of the 32 frames its time falls in: at most 31 frames early, and never before an earlier one of its port.
   No lock, no allocation, no system call. */
void glow_render(glow *g, float *l, float *r, int32_t frames, uint64_t now_ns);

/* ---- for the screens ----------------------------------------------------------------------------------------- */
int glow_snap_len(const glow *g);        /* floats in a picture (glue.c g_snap has its layout) */
/* the newest picture of what plays into out (cap floats): 1, or 0 when there is none newer than the last one read */
int glow_snapshot(glow *g, float *out, int cap);

typedef struct glow_stats {
  uint64_t frames;                     /* frames the engine has made */
  uint64_t blocks;                     /* glow_render calls */
  uint64_t events;                     /* events played, of every port and the host's list */
  uint64_t dropped;                    /* events a full queue refused (never the screen's) */
  uint64_t waited;                     /* events of the screen that had to wait for room */
  uint32_t longest;                    /* the most frames one glow_render was asked for */
  uint32_t snaps;                      /* pictures published */
} glow_stats;
void glow_stats_read(const glow *g, glow_stats *out);

#if defined(__clang__)
#pragma clang assume_nonnull end
#endif
#ifdef __cplusplus
}
#endif
#endif
