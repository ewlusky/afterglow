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
#define AGM_VIEW    256              /* numbers a module may show in its own artwork (128 until January 2027) */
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

/* ---- A face the module draws itself (CONTRACT.md, "A face the module draws") ------------------------------------------------------
 * Its `draw` fills a list of what is to be seen, about sixty times a second while the face is on screen. It is called on the screen's
 * thread, never from render and never with `me`: of the sound it knows what render wrote to view, and nothing it does can
 * disturb the sound. All places are in the face's units: 1000 wide and `height` high, x to the right and y down. Angles are
 * degrees, clockwise. A colour is 0xRRGGBBAA. Use the agm_... helpers below: they fill an entry wholly. */
#define AGM_DRAWS   2048             /* the most entries of one frame's list */
#define AGM_CORNERS 16384            /* the most corners of all its shapes, lines and windows together */
#define AGM_KEEP    262144           /* the most bytes a face may keep between frames */
#define AGM_FINGERS 4                /* the most fingers on a face at once */
#define AGM_DEEP    16               /* how deep AGM_MOVE and AGM_WINDOW may be nested */
#define AGM_HANDLES 64               /* a handle's number is 0 .. 63 */

enum {                 /* what an entry is */
  AGM_PICTURE = 1,     /* id: which of look.face.draw.pictures. It fills the box x, y, w, h. a: how much of it is seen, 0..1.
                          p: the part of the file shown, left, top, right, bottom as 0..1 (a sheet of frames is one file) */
  AGM_SHAPE   = 2,     /* i, j: its first corner and how many, 3 or more. Filled with color. AGM_RUN: the colour runs from
                          color at (p[0], p[1]) to color2 at (p[2], p[3]) */
  AGM_LINE    = 3,     /* i, j: corners, 2 or more. color. a: how thick. p[0], p[1]: dashes, so long drawn and so long not (0: no dashes).
                          AGM_PAIRS: every two corners are a stroke of their own, so that thousands of short strokes are one entry */
  AGM_MOVE    = 4,     /* everything up to its AGM_BACK is moved to (x, y), turned by a degrees there, leant by p[0] degrees and
                          grown w times across and h times down. p[1]: how much of each thing in it is seen, 0..1 */
  AGM_WINDOW  = 5,     /* i, j: corners, 3 or more. Everything up to its AGM_BACK is seen only inside them */
  AGM_BACK    = 6,     /* ends the last AGM_MOVE or AGM_WINDOW that is still open */
  AGM_WORDS   = 7,     /* id: which of look.face.draw.words, in the look's letters, in its box. a: the size of the letters. color */
  AGM_VALUE   = 8,     /* id: a row. Its value as the app writes it ("1.8 kHz"), like AGM_WORDS. AGM_OTHER: the number p[0] in
                          that row's unit instead (what really is, when the knob does not say it) */
  AGM_HANDLE  = 9,     /* id: the handle's own number. Its box is where a finger can take it; the app makes that 60 by 60 at
                          least. i, j: the rows it moves (j is -1 when it moves one). AGM_STEPS: a tap steps row i on, as for a
                          switch or a choice. Nothing is drawn for it */
  AGM_SET     = 10,    /* id: a row. a: its new value, in the row's own unit. Heard only while a finger holds a handle that
                          names the row, so work it out from agm_look.finger */
  AGM_OVAL    = 11,    /* It fills the box x, y, w, h, in color. a: 0 for a filled one, else a line that thick. p[0], p[1]: the part
                          of it that is there: from the angle p[0], in degrees, 0 at the right and clockwise, p[1] degrees on (less
                          than 0: the other way; 360 or more: all of it; 0: nothing, so a ring that shows how much falls to nothing
                          with it). On an oval that is not round they are the angles of the circle before it was stretched.
                          Filled, a part is a wedge from the middle. AGM_RUN, on a filled one: the colour runs from color in the
                          middle to color2 at the rim. AGM_ROUND: a line's ends are round */
  AGM_NUMBER  = 12     /* like AGM_WORDS, but the number p[0], written as the app writes a value of the unit `id` (AGM_AS_...):
                          "3 s", "-6 dB". For what really is where no row says it */
};
enum { AGM_AS_PLAIN, AGM_AS_S, AGM_AS_MS, AGM_AS_HZ, AGM_AS_DB, AGM_AS_SEMIS, AGM_AS_PERCENT, AGM_AS_DEG, AGM_AS_COUNT,
       AGM_AS_NORM /* 0..1 written as 0 to 100 */, AGM_AS_PAN, AGM_AS_GAIN };
enum {                 /* flags of an entry */
  AGM_ADD    = 1,      /* picture, shape, line, oval: its light is added to what lies under it */
  AGM_SMOOTH = 2,      /* shape, line, window: a smooth line through the corners in place of straight sides */
  AGM_CLOSED = 4,      /* line: back to its first corner */
  AGM_ROUND  = 8,      /* line, oval: round ends and joints */
  AGM_RUN    = 16,     /* shape, oval: two colours (see there) */
  AGM_CENTER = 32,     /* words, value, number: in the middle of the box (else at its left). A box that is 0 wide and 0 high is
                          a point: the words stand left of it, round it or right of it, and are never made smaller */
  AGM_RIGHT  = 64,     /* words, value, number: at its right */
  AGM_OTHER  = 128,    /* value: see there */
  AGM_STEPS  = 256,    /* handle: see there */
  AGM_PAIRS  = 512,    /* line: see there */
  AGM_EDGE   = 1024    /* words, value, number: an edge in color2 round the letters, so that they can be read over busy places */
};

typedef struct {
  int32_t what;        /* AGM_PICTURE ... */
  int32_t id;
  int32_t i, j;
  uint32_t flags;
  uint32_t color, color2;
  float x, y, w, h;
  float a;
  float p[4];
} agm_draw;            /* 64 bytes */

typedef struct {
  int32_t bytes;                   /* of this struct, so that it can grow */
  int32_t room, count;             /* how many entries fit, and how many were written (more than fit: the rest is lost) */
  agm_draw *draw;
  int32_t corners_room, corners;   /* the same for corners */
  float *xy;                       /* corner n is xy[2 * n], xy[2 * n + 1] */
} agm_list;

typedef struct {
  int32_t handle;                  /* the number of the handle it holds */
  float x, y;                      /* where the finger is */
  float x0, y0;                    /* where it came down */
  float was[2];                    /* what the handle's rows i and j stood at when it came down */
} agm_finger;

typedef struct {
  int32_t bytes;                   /* of this struct, so that it can grow */
  int32_t calm;                    /* 1: the player asked for less motion. Then nothing moves by itself: only what is heard and
                                      what a finger does */
  float time, step;                /* seconds since the face came on screen, and since the last call (0 at the first) */
  float height;                    /* of the face (look.face.height) */
  int32_t rows;                    /* how many rows the module has */
  const float *row;                /* each row's value now, in its own unit, in module.json's order */
  const float *view;               /* AGM_VIEW numbers, 0..1: what render wrote last */
  int32_t fingers;                 /* 0 .. AGM_FINGERS */
  const agm_finger *finger;
  int32_t playing;                 /* 1: the song runs */
  float tempo;                     /* beats a minute */
  float beat;                      /* the song's place in beats at the last render (AGM_BEAT). It stands while the song does, and
                                      goes on a block of sound at a time: what is to go round evenly glides to it */
} agm_look;

/* One more entry, all zero but `what`. When the list is full the last entry is handed out again and `count` goes on counting:
 * nothing breaks, the face is only not whole (and the check says so). */
static inline agm_draw *agm_put(agm_list *l, int32_t what) {
  agm_draw *d = &l->draw[l->count < l->room ? l->count : l->room - 1];
  l->count++;
  const agm_draw none = { what, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, { 0, 0, 0, 0 } };
  *d = none;
  return d;
}
/* One more corner. Returns its number; begin a shape with `int first = to->corners;` and count from there. */
static inline int32_t agm_corner(agm_list *l, float x, float y) {
  const int32_t n = l->corners < l->corners_room ? l->corners : l->corners_room - 1;
  l->xy[2 * n] = x; l->xy[2 * n + 1] = y; l->corners++;
  return n;
}
static inline agm_draw *agm_picture(agm_list *l, int32_t id, float x, float y, float w, float h, float seen) {
  agm_draw *d = agm_put(l, AGM_PICTURE); d->id = id; d->x = x; d->y = y; d->w = w; d->h = h; d->a = seen; d->p[2] = d->p[3] = 1;
  return d;
}
/* the corners from `first` to the newest, as a filled shape, a line or a window */
static inline agm_draw *agm_shape(agm_list *l, int32_t first, uint32_t color) {
  agm_draw *d = agm_put(l, AGM_SHAPE); d->i = first; d->j = l->corners - first; d->color = color;
  return d;
}
static inline agm_draw *agm_line(agm_list *l, int32_t first, float thick, uint32_t color) {
  agm_draw *d = agm_put(l, AGM_LINE); d->i = first; d->j = l->corners - first; d->a = thick; d->color = color; d->flags = AGM_ROUND;
  return d;
}
static inline agm_draw *agm_window(agm_list *l, int32_t first) {
  agm_draw *d = agm_put(l, AGM_WINDOW); d->i = first; d->j = l->corners - first;
  return d;
}
/* Up to agm_back everything is drawn as on a sheet of its own whose (0, 0) lies at (x, y), turned by `turn` degrees there.
 * Set w and h of what it returns to grow the sheet, p[0] to lean it, p[1] to make it fainter. */
static inline agm_draw *agm_move(agm_list *l, float x, float y, float turn) {
  agm_draw *d = agm_put(l, AGM_MOVE); d->x = x; d->y = y; d->w = d->h = 1; d->a = turn; d->p[1] = 1;
  return d;
}
static inline void agm_back(agm_list *l) { agm_put(l, AGM_BACK); }
static inline agm_draw *agm_words(agm_list *l, int32_t id, float x, float y, float w, float h, float size, uint32_t color, uint32_t flags) {
  agm_draw *d = agm_put(l, AGM_WORDS); d->id = id; d->x = x; d->y = y; d->w = w; d->h = h; d->a = size; d->color = color; d->flags = flags;
  return d;
}
static inline agm_draw *agm_value(agm_list *l, int32_t row, float x, float y, float w, float h, float size, uint32_t color, uint32_t flags) {
  agm_draw *d = agm_words(l, row, x, y, w, h, size, color, flags); d->what = AGM_VALUE;
  return d;
}
static inline agm_draw *agm_handle(agm_list *l, int32_t id, float x, float y, float w, float h, int32_t row, int32_t row2) {
  agm_draw *d = agm_put(l, AGM_HANDLE); d->id = id; d->x = x; d->y = y; d->w = w; d->h = h; d->i = row; d->j = row2;
  return d;
}
/* An oval round (x, y), rx to each side and ry up and down, filled, all of it. For a ring set ->a of what it returns to how
 * thick the line is. */
static inline agm_draw *agm_oval(agm_list *l, float x, float y, float rx, float ry, uint32_t color) {
  agm_draw *d = agm_put(l, AGM_OVAL); d->x = x - rx; d->y = y - ry; d->w = 2 * rx; d->h = 2 * ry; d->color = color; d->p[1] = 360;
  return d;
}
/* A part of one: from the angle `from` (degrees, 0 at the right, clockwise) `turn` degrees on. thick: how thick its line is, or 0
 * for a wedge from the middle. */
static inline agm_draw *agm_arc(agm_list *l, float x, float y, float rx, float ry, float thick, float from, float turn, uint32_t color) {
  agm_draw *d = agm_oval(l, x, y, rx, ry, color); d->a = thick; d->p[0] = from; d->p[1] = turn;
  return d;
}
/* the number v as the app writes one of that unit (AGM_AS_...) */
static inline agm_draw *agm_number(agm_list *l, float v, int32_t as, float x, float y, float w, float h, float size, uint32_t color, uint32_t flags) {
  agm_draw *d = agm_words(l, as, x, y, w, h, size, color, flags); d->what = AGM_NUMBER; d->p[0] = v;
  return d;
}
static inline void agm_set(agm_list *l, int32_t row, float v) { agm_draw *d = agm_put(l, AGM_SET); d->id = row; d->a = v; }
/* the finger that holds handle `id`, or 0 */
static inline const agm_finger *agm_held(const agm_look *now, int32_t id) {
  for (int32_t n = 0; n < now->fingers; n++) if (now->finger[n].handle == id) return &now->finger[n];
  return 0;
}

/* A module that draws its own face shows a second name to the outside, and says so in module.json (look.face.draw):
 *     AGM_FACE(atelier_eff_start) = { sizeof(agm_face), sizeof(Seen), draw };                                                 */
typedef struct {
  int32_t bytes;                   /* sizeof(agm_face) */
  int32_t keep;                    /* bytes `draw` keeps between frames, 0 .. AGM_KEEP: all zero when the face comes on screen,
                                      16-byte aligned, its own (never the copy's `me`) */
  void (*draw)(void *keep, const agm_look *now, agm_list *to);
} agm_face;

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
#define AGM_FACE(name) extern "C" const agm_face agm_face_##name; const agm_face agm_face_##name
#else
#define AGM_EXPORT(name) extern const agm_module agm_##name; const agm_module agm_##name
#define AGM_FACE(name) extern const agm_face agm_face_##name; const agm_face agm_face_##name
#endif

#endif
