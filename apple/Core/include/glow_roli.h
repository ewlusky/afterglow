/* GlowCore – ROLI's instruments for a native host: a Lightpad and a LUMI keyboard (now the ROLI Piano M) at once.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * Both speak ROLI's BLOCKS SysEx (roli_blocks_basics, ISC, (c) 2020 ROLI Ltd) beside their notes. The host (Core MIDI in
 * the apps, a pretend instrument in test/) only carries bytes; everything that decides is here, in plain C, so that it
 * is tested on Linux against pretend instruments and is the same in both apps:
 *   - glow_sx: an instrument's SysEx on its way in. Core MIDI hands it over in pieces on its own thread; whole messages
 *     come out on the screens' thread, without a lock;
 *   - glow_pad: a Lightpad, driven as the FM-1 and the pages drive it. The engine's own driver (app/ag_pad.c and
 *     app/ag_grid.c, in the screens' copy) sets the pad up and puts AFTERGLOW GRID into its memory (RAM only: never its
 *     firmware, never its default program; let go, the pad runs its own again); this paints the screen's grid on it and
 *     hands over its side button, as ipad/core/lightpad.js does for a page;
 *   - glow_keys: a LUMI keyboard. Its own lights follow AFTERGLOW's key and scale in the sound's colour. It is first
 *     asked what it is and what it has, and only what differs is written, because a LUMI keeps what it is given. Or,
 *     when the app asks for it (glow_keys_lights), AFTERGLOW KEYS in its memory lights every key by itself: the scale
 *     dimmed, and what sounds on top of it. Either way the mode it is in gets its keys' bend and their pressure
 *     switched on (glow_keys_touch): each of a LUMI's modes has a switch for both, and a real one told the bend off
 *     in three of its four.
 * Neither ever gets the other's messages: the same setting numbers mean other things on each (20 is the Lightpad's grid
 * and the LUMI's mode, 5 the Lightpad's key and the LUMI's transpose).
 *
 * Several at once, each with an instrument of its own (a keyboard with a Lightpad either side): glowcore.h's
 * glow_source_track gives every one its track; a Lightpad's driver in a view of its own (glow_pad_new_at) shows that
 * track's grid, and glow_keys_track the keyboard's. A cable drives every Lightpad snapped onto it.
 *
 * Who may call what: glow_sx_ump on the thread that brings an instrument's MIDI in (one thread an instrument);
 * glow_sx_words on any thread; everything else on the screens' thread. */
#ifndef GLOW_ROLI_H
#define GLOW_ROLI_H
#include "glowcore.h"
#include "glow_quads.h"
#include "glow_steer.h"

#ifdef __cplusplus
extern "C" {
#endif
#if defined(__clang__)
#pragma clang assume_nonnull begin
#endif

/* ---- SysEx on its way in ---------------------------------------------------------------------------------------- */
#define GLOW_SX_MAX 512                  /* the longest message carried, F0 and F7 with it (ROLI's are at most 256) */
typedef struct glow_sx glow_sx;
glow_sx *GLOW_NULLABLE glow_sx_new(void);
void glow_sx_free(glow_sx *GLOW_NULLABLE s);
/* the instrument's thread: one Universal MIDI Packet of SysEx (type 3: two words), as Core MIDI gives MIDI 1.0 */
void glow_sx_ump(glow_sx *s, uint32_t w0, uint32_t w1);
/* the screens' thread: the next whole message (F0 .. F7) into out -> its length, 0 when there is none */
int glow_sx_take(glow_sx *s, uint8_t *out, int cap);
uint32_t glow_sx_lost(const glow_sx *s); /* messages that found no room, or were longer than GLOW_SX_MAX */
/* a whole message (F0 .. F7, n bytes) as Universal MIDI Packets for the way out -> how many words (two a packet, six
   bytes each), 0 when it is not a SysEx or cap is too small ((n + 3) / 6 * 2 words are enough) */
int glow_sx_words(const uint8_t *msg, int n, int group, uint32_t *words, int cap);

/* ---- the grid as the screens paint it --------------------------------------------------------------------------- */
/* The grid of the track glow_view was last given, NOISE's way: a sound's two colours round the octave from the key, the
   root white, what is out of the key dark; a kit a colour a drum. fill[row * n + column], row 0 at the bottom, 0xRRGGBB.
   -> n, the pads a side (5, or 4 for a kit); *kit 1 for a kit */
int glow_grid(const glow *g, uint32_t *fill, int *kit);
int glow_grid_at(const glow *g, int view, uint32_t *fill, int *kit);   /* and of the track another view shows (glow_view_at) */
/* and of any track, whatever is on view, with the note each pad plays (note[row * n + column], or 0 for none wanted):
   for a screen that shows several tracks' grids at once */
int glow_grid_of(glow *g, int track, uint32_t *fill, int32_t *GLOW_NULLABLE note, int *kit);
#define GLOW_GRID_ROOT 0xFFFFFFu
#define GLOW_GRID_OUT 0x373744u          /* NOISE's dark slate: out of the key, still playable */

/* ---- a Lightpad -------------------------------------------------------------------------------------------------- */
/* (ag_grid.h's AGRID_*: the pad plays in every one of them; from GLOW_PAD_ON it shows the screen's grid) */
enum { GLOW_PAD_OFF, GLOW_PAD_WAIT, GLOW_PAD_API, GLOW_PAD_LOAD, GLOW_PAD_HELLO, GLOW_PAD_ON, GLOW_PAD_FAIL };
enum { GLOW_PAD_SIDE = 1,                /* glow_pad_tick: its side button was tapped (the app's next track) */
       GLOW_PAD_CHANGED = 2,             /* and: what glow_pad_state or glow_pad_shows says changed */
       GLOW_PAD_HELD = 4 };              /* and: its side button was held (only where glow_pad_quads offers a chord pad) */
enum { GLOW_SHOWS_NOTHING,               /* glow_pad_shows, glow_keys_shows: no instrument */
       GLOW_SHOWS_WAIT,                  /* being set up (it plays meanwhile) */
       GLOW_SHOWS_LIT,                   /* set up: its lights are AFTERGLOW's */
       GLOW_SHOWS_PLAYS };               /* it plays, with its own lights: it answered nothing, or took nothing */
typedef struct glow_pad glow_pad;
/* One Lightpad a view of an engine: the driver lives in a screens' copy, and the pad shows the grid of the track that
   view shows. glow_pad_new: the first view's, which is the screens' own. An engine opened with more views
   (glow_open_views) may have a Lightpad in each, every one with its own track on it: never two drivers in one view. */
glow_pad *GLOW_NULLABLE glow_pad_new(glow *g);
glow_pad *GLOW_NULLABLE glow_pad_new_at(glow *g, int view);   /* 0: no such view */
int glow_pad_view(const glow_pad *p);
void glow_pad_free(glow_pad *GLOW_NULLABLE p);
void glow_pad_attach(glow_pad *p, uint32_t ms);       /* a Lightpad's port is there (a port named Lightpad) */
void glow_pad_detach(glow_pad *p, uint32_t ms);       /* it went */
void glow_pad_rx(glow_pad *p, const uint8_t *msg, int n, uint32_t ms);   /* a whole SysEx it sent */
/* the next SysEx to send it now -> its length (at most 256), 0: nothing more now. Up to eight a tick. */
int glow_pad_next(glow_pad *p, uint32_t ms, uint8_t *out, int cap);
/* every 10 ms or so, after the sends: the screen's grid goes on the pad when it changed (a new track sweeps in from its
   side; tracks: how many there are), its side button and its state are read -> GLOW_PAD_SIDE | GLOW_PAD_CHANGED.
   A host that was away for three seconds finds the pad running its own program again: it is linked afresh. */
int glow_pad_tick(glow_pad *p, uint32_t ms, int tracks);
/* The chord pad (glow_quads.h) offered on it: glow_pad_turn puts it there instead of its grid, and its fingers then play
   that, none of its own track's notes. With one offered the side button is told apart: tapped, GLOW_PAD_SIDE as it comes
   up; held for half a second, GLOW_PAD_HELD while it is still down, and no tap after it (the app makes them "the other
   face" and "record"). 0: the grid alone, and the button as ever. The chord pad is the caller's, and outlives this. */
void glow_pad_quads(glow_pad *p, glow_quads *GLOW_NULLABLE q);
/* Steer (glow_steer.h) in the chord pad's place, for a pad that is offered one: turned over, its fingers move that one's
   lanes. 0: the chord pad again. It is the caller's, and outlives this. */
void glow_pad_steer(glow_pad *p, glow_steer *GLOW_NULLABLE s);
void glow_pad_turn(glow_pad *p, int on);              /* what lies behind it on it, or its grid */
int glow_pad_turned(const glow_pad *p);
int glow_pad_state(const glow_pad *p);                /* GLOW_PAD_* */
int glow_pad_shows(const glow_pad *p);                /* GLOW_SHOWS_* */
int glow_pad_info(const glow_pad *p, int i);          /* glue.h's GPAD_*, and past them: */
enum { GLOW_PAD_TOLD_LINK = 100,         /* what the engine that plays was told of the pad: every channel it sends on is a */
       GLOW_PAD_TOLD_SLIDE = 101 };      /* finger (GS_PAD_LINK), its slide is measured from where a finger landed (GS_SLIDE_REL) */

/* ---- a LUMI keyboard --------------------------------------------------------------------------------------------- */
enum { GLOW_KEYS_OFF,
       GLOW_KEYS_ASKING,                 /* asked what it is (ROLI's topology: a serial LKB is a LUMI) */
       GLOW_KEYS_READING,                /* a LUMI: asked what it has */
       GLOW_KEYS_ON,                     /* its settings are kept in step with AFTERGLOW's */
       GLOW_KEYS_OTHER,                  /* it answered and is no LUMI: left as it is */
       GLOW_KEYS_SILENT };               /* it answered nothing: left as it is */
/* ROLI's setting numbers on a LUMI, the ones read here (glow_keys_found, glow_keys_has) */
enum { GLOW_LUMI_MIDI_MODE = 2,          /* 0 multi-channel, 1 MPE, 2 one channel */
       GLOW_LUMI_BEND = 3, GLOW_LUMI_MODE = 20, GLOW_LUMI_SCALE = 22, GLOW_LUMI_KEY = 27,
       GLOW_LUMI_COLOUR = 34,            /* the scale's keys, 0xAARRGGBB (shown in a mode whose colour scheme is User) */
       GLOW_LUMI_ROOT_COLOUR = 35, GLOW_LUMI_BRIGHTNESS = 36,
       GLOW_LUMI_SCHEME = 100,           /* mode m's colour scheme is 100 + 7 * m: 0 Pro, 1 User, 2 Piano, 3 Stage, 4 Rainbow */
       GLOW_LUMI_BENDS = 102,            /* mode m's keys bend their note when moved sideways: 102 + 7 * m, 0 or 1 */
       GLOW_LUMI_PRESS = 103 };          /* and tell how hard they are held down: 103 + 7 * m, 0 or 1 */
#define GLOW_KEYS_UNKNOWN (-1000)
enum { GLOW_KEYS_INDEX,                  /* glow_keys_info: its number among ROLI's blocks (its messages carry it) */
       GLOW_KEYS_BATTERY,                /* 0..31, as it last said when asked what it is (on a cable: every half minute) */
       GLOW_KEYS_CHARGING,
       GLOW_KEYS_READ,                   /* settings it told */
       GLOW_KEYS_WRITTEN,                /* settings written to it since it linked */
       GLOW_KEYS_SENT, GLOW_KEYS_HEARD,  /* SysEx sent to it, BLOCKS messages heard from it */
       GLOW_KEYS_IN_STEP,                /* 1: it has everything AFTERGLOW wants it to have, as far as it told */
       GLOW_KEYS_LIGHTS,                 /* GLOW_LIGHTS_*: AFTERGLOW KEYS on it */
       GLOW_KEYS_LIGHTS_VERSION,         /* the program's version, as it answered */
       GLOW_KEYS_PACKETS, GLOW_KEYS_RESENDS };   /* what the program and its lights took */
enum { GLOW_LIGHTS_NO,                   /* not asked for, or its firmware is older than 1.3.0: its settings light it */
       GLOW_LIGHTS_API, GLOW_LIGHTS_LOAD, GLOW_LIGHTS_HELLO,
       GLOW_LIGHTS_ON,
       GLOW_LIGHTS_OFF,                  /* being let go: it runs its own program again */
       GLOW_LIGHTS_FAIL };               /* it took no program: its settings light it */
typedef struct glow_keys glow_keys;
/* a keyboard of an engine: any number (each LUMI one of its own) */
glow_keys *GLOW_NULLABLE glow_keys_new(glow *g);
void glow_keys_free(glow_keys *GLOW_NULLABLE k);
void glow_keys_attach(glow_keys *k, uint32_t ms);     /* a port that may be a LUMI is there */
void glow_keys_detach(glow_keys *k, uint32_t ms);
void glow_keys_rx(glow_keys *k, const uint8_t *msg, int n, uint32_t ms);
int glow_keys_next(glow_keys *k, uint32_t ms, uint8_t *out, int cap);    /* as glow_pad_next (at most 24 bytes; 256 with lights) */
/* every 10 ms or so: what the keyboard should have now, from the engine (its key and scale, the colour of the sound on
   the track glow_view was given, MPE and the bend range) -> 1 when glow_keys_state or glow_keys_shows changed */
int glow_keys_tick(glow_keys *k, uint32_t ms);
/* the track whose sound it shows, when the keyboard has an instrument of its own (glow_source_track); -1: the track
   glow_view was given, as it starts */
void glow_keys_track(glow_keys *k, int track);
int glow_keys_state(const glow_keys *k);              /* GLOW_KEYS_* */
/* A light for every key by itself (off until asked for): AFTERGLOW KEYS (pad/AfterglowKeys.littlefoot) goes into the
   keyboard's memory, never its flash, and ROLI's firmware goes on playing the keys. While it runs, the keyboard's own
   scale, key, colours and mode are left alone. Let go (0, or the app away for five seconds) it is as it was. Not yet
   tried on a real keyboard. */
void glow_keys_lights(glow_keys *k, int on);
/* Each of a LUMI's four modes has a switch for its keys' bend (ROLI's "Enable Pitch Bend") and one for their pressure
   ("Enable Pressure"), and by ROLI's account the keyboard sends none of it with one off. So the mode it is in
   once it has linked (the one AFTERGLOW chose for its colours, where it chose) is given these, each 1 on, 0 off, -1 as
   the keyboard has it; both on until said otherwise. Written once, and only a switch the keyboard told: its other
   modes keep theirs, and its own mode button stays the person's. Said anew, it goes to the mode it is in then. */
void glow_keys_touch(glow_keys *k, int bend, int press);
int glow_keys_shows(const glow_keys *k);              /* GLOW_SHOWS_* */
int glow_keys_info(const glow_keys *k, int i);
const char *glow_keys_serial(const glow_keys *k);     /* "" until it said */
const char *glow_keys_version(const glow_keys *k);    /* its firmware, "" when it did not say */
/* a setting (GLOW_LUMI_*) as the keyboard had it when it linked, before anything was written: the app keeps these so
   that a person's own colours can be put back. GLOW_KEYS_UNKNOWN when it did not tell. */
int32_t glow_keys_found(const glow_keys *k, int item);
int32_t glow_keys_has(const glow_keys *k, int item);  /* and as it has it now, as far as it told or was given */

/* ---- what is on a cable ------------------------------------------------------------------------------------------ */
/* One port of ROLI's may stand for several instruments: blocks that are snapped together share one cable. A glow_cable
   finds them all by ROLI's topology (their serials say what they are, whatever a person named them), and drives the
   Lightpad and the LUMI among them, each by its own number. Until a port has told, its name decides, and a port that
   never tells is driven by its name. The apps use this; glow_pad and glow_keys alone are for a port with one block. */
enum { GLOW_CABLE_ROLI,                  /* a port of ROLI's with a name that says no more */
       GLOW_CABLE_LIGHTPAD, GLOW_CABLE_LUMI };
enum { GLOW_BLOCK_OTHER, GLOW_BLOCK_LIGHTPAD, GLOW_BLOCK_LUMI, GLOW_BLOCK_SEABOARD };
#define GLOW_BLOCKS 12
typedef struct glow_block { char serial[20]; int32_t kind, index, battery, charging; } glow_block;   /* (battery 0..31) */
typedef struct glow_cable glow_cable;
/* pad: a Lightpad driver of the engine's, shared by its cables (the first that has a Lightpad gets it; when it goes, the
   next); src: the source's number for glow_midi_from (its notes let go when a block is taken off) */
glow_cable *GLOW_NULLABLE glow_cable_new(glow *g, glow_pad *GLOW_NULLABLE pad, int src, int named);
/* another of the engine's Lightpad drivers the cable may take (each from a view of its own: glow_pad_new_at), up to
   GLOW_CABLE_PADS with the first. With them every Lightpad among its blocks is driven, each by a driver no other cable
   has, and keeps it for as long as it is there. */
#define GLOW_CABLE_PADS 4
void glow_cable_more(glow_cable *c, glow_pad *pad);
void glow_cable_free(glow_cable *GLOW_NULLABLE c);
void glow_cable_attach(glow_cable *c, uint32_t ms);
void glow_cable_detach(glow_cable *c, uint32_t ms);
void glow_cable_rx(glow_cable *c, const uint8_t *msg, int n, uint32_t ms);
int glow_cable_next(glow_cable *c, uint32_t ms, uint8_t *out, int cap);  /* as glow_pad_next */
int glow_cable_tick(glow_cable *c, uint32_t ms, int tracks);             /* -> GLOW_PAD_SIDE | GLOW_PAD_CHANGED | GLOW_PAD_HELD */
glow_pad *GLOW_NULLABLE glow_cable_pad(const glow_cable *c);             /* a Lightpad's driver (its first), while this cable has one */
/* the Lightpads it drives: place i, 0 .. GLOW_CABLE_PADS - 1, has a driver or none (a place stays a Lightpad's while it
   is there), the serial of the Lightpad it drives ("" until the cable told), and, after a glow_cable_tick that said
   GLOW_PAD_SIDE, glow_cable_sided has bit i set when it was that one's side button */
glow_pad *GLOW_NULLABLE glow_cable_pad_at(const glow_cable *c, int i);
const char *glow_cable_pad_serial(const glow_cable *c, int i);
int glow_cable_sided(const glow_cable *c);
int glow_cable_held(const glow_cable *c);                                /* and the same for GLOW_PAD_HELD */
glow_keys *GLOW_NULLABLE glow_cable_keys(const glow_cable *c);           /* the LUMI's, while there is one */
void glow_cable_keys_track(glow_cable *c, int track);                    /* glow_keys_track for the LUMI it has or will have */
int glow_cable_blocks(const glow_cable *c);                              /* how many blocks it told of, 0 until it told */
int glow_cable_block(const glow_cable *c, int i, glow_block *out);       /* -> 1, or 0: no such block */
/* How its blocks are snapped together, as they told: block number a's connector a_port touches block number b's b_port
   (a glow_block's index; ROLI counts a block's connectors clockwise from its top left corner). */
#define GLOW_LINKS 24
typedef struct glow_link { int32_t a, a_port, b, b_port; } glow_link;
int glow_cable_links(const glow_cable *c);
int glow_cable_link(const glow_cable *c, int i, glow_link *out);         /* -> 1, or 0: no such link */
/* which side of the cable's keyboard block i (as glow_cable_block counts) is on: -1 to its left, 1 to its right, 0 not
   known (no keyboard or two, not snapped to it, or on its top edge). From ROLI's numbering of a keyboard's connectors;
   not yet seen on a real one, so an app lets a person swap. */
int glow_cable_side(const glow_cable *c, int block);

#if defined(__clang__)
#pragma clang assume_nonnull end
#endif
#ifdef __cplusplus
}
#endif
#endif
