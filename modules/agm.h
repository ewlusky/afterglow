/* agm.h - what a module and the Atelier app say to each other. Version 1.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * This is the only file outside its own folder that a module may include, besides the C or C++ standard library.
 * README.md beside it explains how to make a module. CONTRACT.md holds every rule. Only the app's side edits this file.
 */
#ifndef AGM_H
#define AGM_H
#include <stddef.h>
#include <stdint.h>

#define AGM_ABI     1
#define AGM_STEP    32               /* render gets this many frames, or a multiple of it */
#define AGM_BLOCK   256              /* the most frames one render call gets */
#define AGM_NOTES   16               /* the most notes held at once */
#define AGM_SQUARES 25               /* squares on a Lightpad: 0 top left, 4 top right, 24 bottom right */
#define AGM_VIEW    128              /* numbers a module may show in its own artwork */
#define AGM_SAVE    65536            /* the most bytes save may ask for */

/* What an event says. Numbers never change; new ones are added at the end, so ignore a `what` you don't know. */
enum {
  AGM_NOTE_ON  = 1,    /* id: this note's own number until its AGM_NOTE_OFF. index: key 0..127 (60 is middle C). v: strike 0..1 */
  AGM_NOTE_OFF = 2,    /* id. v: lift 0..1 */
  AGM_BEND     = 3,    /* id. v: semitones away from the key, any size, fractions too (tuning arrives this way) */
  AGM_PRESS    = 4,    /* id. v: 0..1 */
  AGM_SLIDE    = 5,    /* id. v: -1..1 from where the finger landed */
  AGM_KNOB     = 6,    /* index: the row in module.json. v: in the row's own unit, between its min and max */
  AGM_TEMPO    = 7,    /* v: beats a minute */
  AGM_BEAT     = 8,    /* v: the song's place in beats at the first frame of the next render. Sent before every render while it plays */
  AGM_PLAY     = 9,    /* the song starts */
  AGM_STOP     = 10,   /* the song stops. Held notes stay held */
  AGM_KEY      = 11,   /* index: root 0..11 (0 is C). id: the scale's notes as bits, bit 0 the root, bit n n semitones above */
  AGM_CHORD    = 12,   /* the same for the chord sounding now. id 0: no chord */
  AGM_QUIET    = 13    /* stop everything, tails too: silent within 960 frames */
};

typedef struct {
  int32_t what;        /* AGM_NOTE_ON ... */
  int32_t at;          /* only in emit: the frame in this block. In say it is always 0 */
  int32_t id;
  int32_t index;
  float   v;
} agm_event;

/* The files of the module's own pack, shared by all its copies. Without a pack, get returns 0.
 * A file can be far larger than the free memory: it is read from the disk where you touch it. So touch the start of each
 * recording in open or sound, and while it plays call ahead for what comes next. */
typedef struct {
  int32_t bytes;       /* of this struct */
  void *ctx;
  const void *(*get)(void *ctx, const char *name, size_t *bytes);   /* a whole file, as it is on disk, or 0. Read-only, stays
                                                                       until close. Only in size, open and sound */
  void (*ahead)(void *ctx, const void *from, size_t bytes);         /* render will read this part soon (half a second is
                                                                       good). Never waits, may be called from render */
} agm_files;

/* One block. Pointers are good only during the call. No buffer overlaps another. */
typedef struct {
  int32_t bytes;                   /* of this struct, so that it can grow */
  int32_t frames;                  /* AGM_STEP .. AGM_BLOCK, a multiple of AGM_STEP */
  const float *const *in;          /* sound inputs: in[2*s] left and in[2*s+1] right of the s-th. Unwired: silence */
  float *const *out;               /* sound outputs, the same way. Write every frame: they hold old data */
  float *control;                  /* control outputs: write one value each */
  void *ctx;
  void (*emit)(void *ctx, int socket, const agm_event *e);   /* a note out of the socket-th notes output */
  float *light;                    /* AGM_SQUARES values 0..1 to write, or 0 when no Lightpad shows this module */
  float *view;                     /* AGM_VIEW values 0..1 for the module's own artwork (look.face), or 0 when it is not on screen */
} agm_io;

typedef struct {
  int32_t bytes;                   /* sizeof(agm_module) */
  int32_t abi;                     /* AGM_ABI */
  const char *id;                  /* as in module.json */
  size_t (*size)(float rate, const agm_files *f);                    /* bytes one copy needs, 0: it can't run */
  int    (*open)(void *me, float rate, const agm_files *f);          /* me: that many bytes, all zero, 64-byte aligned. 1: ready */
  int    (*sound)(void *me, const char *name);                       /* may be 0. A sound by name, for what is not a knob. 1: found */
  void   (*say)(void *me, const agm_event *e);                       /* counts from the first frame of the next render */
  void   (*render)(void *me, const agm_io *io);
  void   (*close)(void *me);                                         /* may be 0 */
  size_t (*save)(void *me, void *to, size_t room);                   /* may be 0. Returns the bytes needed, writes only if room is enough */
  int    (*restore)(void *me, const void *from, size_t bytes);       /* 0 exactly when save is 0. 1: taken, 0: refused */
} agm_module;

/* The one name a module shows to the outside: its id, with every . and - turned into _
 *     AGM_EXPORT(atelier_syn_example) = { sizeof(agm_module), AGM_ABI, "atelier.syn.example", size, open, ... };          */
#ifdef __cplusplus
#define AGM_EXPORT(name) extern "C" const agm_module agm_##name; const agm_module agm_##name
#else
#define AGM_EXPORT(name) extern const agm_module agm_##name; const agm_module agm_##name
#endif

#endif
