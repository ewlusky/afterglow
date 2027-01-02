/* list.h - the app's side of a face the module draws (agm.h, "A face the module draws itself"): makes a list safe to draw, and
 * finds in it what a finger can take and what the face turns. The app (apple/Core/glow_agm.c), the kit's page (page.c, as
 * wasm) and the check (host.c) all use this one file, so that a list means the same in all three. A module does not include it.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#ifndef AGM_LIST_H
#define AGM_LIST_H
#include <math.h>
#include "../agm.h"

#define AGM_SETS 16                  /* the most rows a face turns in one frame */
#define AGM_FAR  100000.0f           /* no place is farther out than this */

typedef struct { int32_t id, row[2], steps; float x, y, w, h; } agm_hand;   /* a handle, where it lies on the face (never turned) */
typedef struct { int32_t row; float v; } agm_turn;
typedef struct {
  int32_t hands, sets;
  int32_t dropped, why;              /* how many entries were not good, and what was wrong with the first (AGM_WHY_...) */
  int32_t full;                      /* how many entries or corners did not fit */
  agm_hand hand[AGM_HANDLES];        /* in the order they were listed: the last lies on top */
  agm_turn set[AGM_SETS];
} agm_seen;

enum { AGM_WHY_NONE, AGM_WHY_WHAT, AGM_WHY_NUMBER, AGM_WHY_PICTURE, AGM_WHY_CORNERS, AGM_WHY_DEEP, AGM_WHY_BACK, AGM_WHY_WORDS,
       AGM_WHY_ROW, AGM_WHY_HANDLE, AGM_WHY_SET, AGM_WHY_UNIT };
static const char *const AGM_WHY[] = { "", "an entry that is nothing the app knows", "a number that is no number, or far too large",
  "a picture that look.face.draw.pictures does not have", "corners that are not in the list, or too few of them",
  "AGM_MOVE and AGM_WINDOW nested too deep", "an AGM_BACK with nothing open", "words that look.face.draw.words does not have",
  "a row the module does not have", "a handle without a number of 0 to 63, a box or a row",
  "an AGM_SET for a row of which no finger holds a handle", "a number in a unit the app does not know (AGM_AS_...)" };

static inline int agm_ok(float v) { return v == v && v > -AGM_FAR && v < AGM_FAR; }
static inline float agm_in(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

/* What `draw` wrote, made safe: an entry that is not good becomes nothing (what 0), and so does the AGM_BACK of an AGM_MOVE or
 * AGM_WINDOW that was not good. Handles and sets are taken out into `seen`. pictures, words: how many look.face.draw has.
 * lo, hi: each row's least and most. Nothing here fails: what is left can be drawn. */
static inline void agm_clean(agm_list *l, const agm_look *now, int pictures, int words, const float *lo, const float *hi, agm_seen *seen) {
  float m[AGM_DEEP + 1][6] = { { 1, 0, 0, 1, 0, 0 } };     /* where the sheet lies, for each AGM_MOVE that is open: x' = m0 x + m2 y + m4 */
  unsigned char good[AGM_DEEP + 1] = { 1 };
  int deep = 0, over = 0, looked = 0;
  seen->hands = seen->sets = seen->dropped = seen->why = seen->full = 0;
  if (l->count < 0) l->count = 0;
  if (l->corners < 0) l->corners = 0;
  if (l->count > l->room) { seen->full += l->count - l->room; l->count = l->room; }
  if (l->corners > l->corners_room) { seen->full += l->corners - l->corners_room; l->corners = l->corners_room; }
#define AGM_DROP(reason) { if (!seen->dropped++) seen->why = (reason); d->what = 0; continue; }
  for (int n = 0; n < l->count; n++) {
    agm_draw *d = &l->draw[n];
    int numbers = agm_ok(d->x) && agm_ok(d->y) && agm_ok(d->w) && agm_ok(d->h) && agm_ok(d->a) && agm_ok(d->p[0]) && agm_ok(d->p[1]) && agm_ok(d->p[2]) && agm_ok(d->p[3]);
    int corners = d->what == AGM_SHAPE || d->what == AGM_LINE || d->what == AGM_WINDOW, opens = d->what == AGM_MOVE || d->what == AGM_WINDOW;
    if (corners && numbers) {                                  /* its corners are there, and each is a place */
      numbers = d->i >= 0 && d->j >= (d->what == AGM_LINE ? 2 : 3) && d->j <= l->corners && d->i <= l->corners - d->j && looked + d->j <= 4 * AGM_CORNERS ? 1 : -1;
      for (int k = 0; numbers > 0 && k < 2 * d->j; k++) if (!agm_ok(l->xy[2 * d->i + k])) numbers = 0;
      if (numbers > 0) looked += d->j;
    }
    if (opens) {                                               /* (its AGM_BACK is kept or dropped with it) */
      if (deep == AGM_DEEP) { over++; AGM_DROP(AGM_WHY_DEEP) }
      deep++; good[deep] = 0;
      for (int k = 0; k < 6; k++) m[deep][k] = m[deep - 1][k];
    }
    if (d->what == AGM_BACK) {
      if (over) { over--; d->what = 0; continue; }
      if (!deep) AGM_DROP(AGM_WHY_BACK)
      if (!good[deep--]) d->what = 0;
      continue;
    }
    if (numbers <= 0) AGM_DROP(numbers ? AGM_WHY_CORNERS : AGM_WHY_NUMBER)
    switch (d->what) {
    case AGM_PICTURE:
      if (d->id < 0 || d->id >= pictures) AGM_DROP(AGM_WHY_PICTURE)
      if (!(d->w > 0 && d->h > 0 && d->a > 0)) { d->what = 0; continue; }                 /* (nothing to see: no fault) */
      d->a = agm_in(d->a, 0, 1);
      for (int k = 0; k < 4; k++) d->p[k] = agm_in(d->p[k], 0, 1);
      if (!(d->p[2] > d->p[0] && d->p[3] > d->p[1])) { d->p[0] = d->p[1] = 0; d->p[2] = d->p[3] = 1; }
      break;
    case AGM_SHAPE: break;
    case AGM_LINE:
      if (!(d->a > 0)) { d->what = 0; continue; }
      d->a = agm_in(d->a, 0.25f, 200);
      if (!(d->p[0] > 0 && d->p[1] > 0)) d->p[0] = d->p[1] = 0;
      if (d->flags & AGM_PAIRS) { d->j &= ~1; d->flags &= ~(uint32_t)(AGM_SMOOTH | AGM_CLOSED); }   /* (a corner left over is no stroke) */
      break;
    case AGM_OVAL: {
      float turn = d->p[1];                                    /* (how far its part goes on from p[0]) */
      if (!(d->w > 0 && d->h > 0 && d->a >= 0) || turn == 0) { d->what = 0; continue; }    /* (nothing to see: no fault) */
      d->a = agm_in(d->a, 0, 200);
      /* its part, as both painters take it: from p[0], 0 or more and under 360, clockwise to p[1], which is more by up to a whole turn */
      if (turn < 0) { d->p[0] += turn; turn = -turn; }
      if (turn > 360) turn = 360;
      d->p[0] = fmodf(d->p[0], 360); if (d->p[0] < 0) d->p[0] += 360;
      if (!(d->p[0] < 360)) d->p[0] = 0;                       /* (-0.0000001 + 360 is 360 in a float) */
      d->p[1] = d->p[0] + turn;
      break; }
    case AGM_MOVE: {
      const float t = d->a * 0.017453292519943295f, c = cosf(t), s = sinf(t), *o = m[deep - 1];
      d->w = agm_in(d->w, -100, 100); d->h = agm_in(d->h, -100, 100); d->p[0] = agm_in(d->p[0], -80, 80); d->p[1] = agm_in(d->p[1], 0, 1);
      const float k = tanf(-d->p[0] * 0.017453292519943295f);
      const float a = c * d->w, b = s * d->w, e = (c * k - s) * d->h, f = (s * k + c) * d->h;   /* turn, lean, grow, as one */
      m[deep][0] = o[0] * a + o[2] * b; m[deep][1] = o[1] * a + o[3] * b;
      m[deep][2] = o[0] * e + o[2] * f; m[deep][3] = o[1] * e + o[3] * f;
      m[deep][4] = o[0] * d->x + o[2] * d->y + o[4]; m[deep][5] = o[1] * d->x + o[3] * d->y + o[5];
      good[deep] = 1; break; }
    case AGM_WINDOW: good[deep] = 1; break;
    case AGM_WORDS: case AGM_VALUE: case AGM_NUMBER:
      if (d->what == AGM_NUMBER) { if (d->id < 0 || d->id > AGM_AS_GAIN) AGM_DROP(AGM_WHY_UNIT) }
      else if (d->what == AGM_WORDS ? d->id < 0 || d->id >= words : d->id < 0 || d->id >= now->rows) AGM_DROP(d->what == AGM_WORDS ? AGM_WHY_WORDS : AGM_WHY_ROW)
      if (!(d->a > 0)) { d->what = 0; continue; }
      d->a = agm_in(d->a, 4, 400);
      break;
    case AGM_HANDLE: {
      if (d->id < 0 || d->id >= AGM_HANDLES || d->i < 0 || d->i >= now->rows || d->j < -1 || d->j >= now->rows || !(d->w > 0 && d->h > 0)) AGM_DROP(AGM_WHY_HANDLE)
      float x0 = AGM_FAR, y0 = AGM_FAR, x1 = -AGM_FAR, y1 = -AGM_FAR; const float *o = m[deep];
      for (int k = 0; k < 4; k++) {                            /* its box on the face: round the four corners of it as they lie now */
        const float px = d->x + (k & 1 ? d->w : 0), py = d->y + (k & 2 ? d->h : 0), x = o[0] * px + o[2] * py + o[4], y = o[1] * px + o[3] * py + o[5];
        if (x < x0) x0 = x;
        if (x > x1) x1 = x;
        if (y < y0) y0 = y;
        if (y > y1) y1 = y;
      }
      if (!(agm_ok(x0) && agm_ok(y0) && agm_ok(x1) && agm_ok(y1))) AGM_DROP(AGM_WHY_NUMBER)
      if (x1 - x0 < 60) { x0 = (x0 + x1) / 2 - 30; x1 = x0 + 60; }
      if (y1 - y0 < 60) { y0 = (y0 + y1) / 2 - 30; y1 = y0 + 60; }
      int at = 0;
      while (at < seen->hands && seen->hand[at].id != d->id) at++;                       /* (listed twice: the later one counts) */
      for (int k = at; k + 1 < seen->hands; k++) seen->hand[k] = seen->hand[k + 1];
      if (at < seen->hands) seen->hands--;
      agm_hand *hd = &seen->hand[seen->hands++];
      hd->id = d->id; hd->row[0] = d->i; hd->row[1] = d->j; hd->steps = d->flags & AGM_STEPS ? 1 : 0; hd->x = x0; hd->y = y0; hd->w = x1 - x0; hd->h = y1 - y0;
      break; }
    case AGM_SET: if (d->id < 0 || d->id >= now->rows) AGM_DROP(AGM_WHY_ROW) break;      /* (whether a finger holds it: below) */
    default: AGM_DROP(AGM_WHY_WHAT)
    }
  }
  for (int n = 0; n < l->count; n++) {                         /* what the face turns: only rows of a handle a finger holds */
    agm_draw *d = &l->draw[n];
    if (d->what != AGM_SET) continue;
    int held = 0;
    for (int f = 0; f < now->fingers && f < AGM_FINGERS && !held; f++) for (int k = 0; k < seen->hands; k++)
      if (seen->hand[k].id == now->finger[f].handle && (seen->hand[k].row[0] == d->id || seen->hand[k].row[1] == d->id)) { held = 1; break; }
    if (!held) AGM_DROP(AGM_WHY_SET)
    int at = 0;
    while (at < seen->sets && seen->set[at].row != d->id) at++;                           /* (twice: the later one counts) */
    if (at < AGM_SETS) { seen->set[at].row = d->id; seen->set[at].v = agm_in(d->a, lo[d->id], hi[d->id]); if (at == seen->sets) seen->sets++; }
    d->what = 0;
  }
#undef AGM_DROP
}

/* The handle under a finger at (x, y): its place in seen->hand, or -1. The one listed last lies on top. */
static inline int agm_under(const agm_seen *seen, float x, float y) {
  for (int k = seen->hands - 1; k >= 0; k--) { const agm_hand *h = &seen->hand[k]; if (x >= h->x && x < h->x + h->w && y >= h->y && y < h->y + h->h) return k; }
  return -1;
}

/* ---- fingers ------------------------------------------------------------------------------------------------------------------
 * What the app keeps of a face that is on screen: what the last frame said can be taken, and which finger holds what. The app
 * tells it of each finger that comes down, moves and goes up; `draw` gets them as agm_look.finger. */
#define AGM_TAP_FAR  12.0f           /* a finger that went no farther than this, in the face's units, */
#define AGM_TAP_LONG 0.35            /* and stayed no longer than this, in seconds, has tapped */
#define AGM_TWICE    0.45            /* two taps on one handle within this: its rows go back to where they start */

typedef struct {
  agm_seen seen;                                         /* of the last frame */
  int32_t fingers; agm_finger finger[AGM_FINGERS];       /* as `draw` gets them */
  int32_t who[AGM_FINGERS];                              /* the app's own number of each finger */
  float far[AGM_FINGERS]; double down[AGM_FINGERS];      /* how far it went at most, and when it came down */
  int32_t tapped; double tapped_at;                      /* the handle tapped last (-1: none), and when */
} agm_stage;

enum { AGM_DID_NOTHING, AGM_DID_STEP, AGM_DID_HOME };
typedef struct { int32_t did, rows, row[2]; } agm_did;   /* what a finger that went up asks for: AGM_DID_STEP: row[0] one step on.
                                                            AGM_DID_HOME: `rows` of row[] back to where they start */

static inline void agm_stage_start(agm_stage *s) { s->seen.hands = s->seen.sets = s->seen.dropped = s->seen.why = s->seen.full = 0; s->fingers = 0; s->tapped = -1; s->tapped_at = 0; }

/* A finger came down at (x, y). row: every row's value now. 1: it took a handle. 0: nothing lies there that can be taken, a finger
 * holds that handle already, or four fingers are on the face: then the touch is not the face's. */
static inline int agm_down(agm_stage *s, int who, float x, float y, double time, const float *row) {
  const int k = agm_under(&s->seen, x, y);
  if (k < 0 || s->fingers >= AGM_FINGERS || !agm_ok(x) || !agm_ok(y)) return 0;
  const agm_hand *h = &s->seen.hand[k];
  for (int f = 0; f < s->fingers; f++) if (s->finger[f].handle == h->id || s->who[f] == who) return 0;
  agm_finger *g = &s->finger[s->fingers];
  g->handle = h->id; g->x = g->x0 = x; g->y = g->y0 = y; g->was[0] = row[h->row[0]]; g->was[1] = h->row[1] >= 0 ? row[h->row[1]] : 0;
  s->who[s->fingers] = who; s->far[s->fingers] = 0; s->down[s->fingers] = time; s->fingers++;
  return 1;
}
static inline void agm_moved(agm_stage *s, int who, float x, float y) {
  for (int f = 0; f < s->fingers; f++) if (s->who[f] == who && agm_ok(x) && agm_ok(y)) {
    agm_finger *g = &s->finger[f]; const float dx = x - g->x0, dy = y - g->y0, far = sqrtf(dx * dx + dy * dy);
    g->x = x; g->y = y; if (far > s->far[f]) s->far[f] = far;
  }
}
/* The finger went up, or was taken away (lost: a call came in, the face went off screen). */
static inline agm_did agm_up(agm_stage *s, int who, double time, int lost) {
  agm_did did = { AGM_DID_NOTHING, 0, { -1, -1 } }; int f = 0;
  while (f < s->fingers && s->who[f] != who) f++;
  if (f == s->fingers) return did;
  const int id = s->finger[f].handle, tap = !lost && s->far[f] <= AGM_TAP_FAR && time - s->down[f] <= AGM_TAP_LONG;
  for (s->fingers--; f < s->fingers; f++) { s->finger[f] = s->finger[f + 1]; s->who[f] = s->who[f + 1]; s->far[f] = s->far[f + 1]; s->down[f] = s->down[f + 1]; }
  const agm_hand *h = 0;
  for (int k = 0; k < s->seen.hands; k++) if (s->seen.hand[k].id == id) h = &s->seen.hand[k];
  if (!tap || !h) { s->tapped = -1; return did; }
  if (h->steps) { did.did = AGM_DID_STEP; did.rows = 1; did.row[0] = h->row[0]; s->tapped = -1; }
  else if (s->tapped == id && time - s->tapped_at <= AGM_TWICE) { did.did = AGM_DID_HOME; did.rows = h->row[1] >= 0 ? 2 : 1; did.row[0] = h->row[0]; did.row[1] = h->row[1]; s->tapped = -1; }
  else { s->tapped = id; s->tapped_at = time; }
  return did;
}
/* a row of whole numbers one step on: past its most it starts again at its least */
static inline float agm_stepped(float v, float lo, float hi) { v = floorf(v + 0.5f) + 1; return v > hi + 0.25f ? lo : v; }

/* One frame. The app has filled in `now` but for the fingers, and given `l` its room; afterwards the list can be drawn, and
 * s->seen.set says which rows the face turns (through the app's own way of turning a knob). */
static inline void agm_frame(agm_stage *s, const agm_face *face, void *keep, agm_look *now, agm_list *l, int pictures, int words, const float *lo, const float *hi) {
  now->fingers = s->fingers; now->finger = s->finger;
  l->count = l->corners = 0;
  face->draw(keep, now, l);
  agm_clean(l, now, pictures, words, lo, hi, &s->seen);
}
#endif
