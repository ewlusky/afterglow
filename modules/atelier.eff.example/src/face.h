/* face.h - the example's face, which the module draws itself (agm.h, "A face the module draws itself"; CONTRACT.md has the rules).
 *
 * A tape that runs from right to left. At its right end the sound is written on; the head that reads it stands `time` to the left
 * of that, and what it reads goes back over the tape to be written again, `again` as loud. So every echo is seen coming in at the
 * right, smaller than the last. Nothing here is a knob: the head is dragged along the tape, the way back is pulled higher, two
 * wedges are dragged open and the reel is tapped.
 *
 * How it is made, for your own:
 * 1. `draw` is called for every frame the face is on screen, on the screen's side. It knows the rows, what render wrote to view,
 *    the time and the fingers, and it may keep a little between frames (Seen). It never sees the copy that makes the sound.
 * 2. It lists what is to be seen, from the back to the front, with the agm_... helpers of agm.h.
 * 3. A thing that can be taken is an agm_handle with a number of its own. While a finger holds it (agm_held), say what that
 *    does with agm_set: the app turns the row, and the next frame has it in now->row.
 * 4. Whatever moves by itself stands still when now->calm is set: the reel stops, and the bead, which is only there to move, is
 *    left out. What is heard, what a finger does and where the song is still move.
 * 5. It is whole from its first frame, when nothing has been heard yet and view is all zero: the check fails a face that shows
 *    nothing then.
 * What each kind of entry is for is tried here once: a shape, a line, a line of many strokes (the tape's scale), an oval with a
 * run from its middle (the head's glow), a part of a ring (the bar of the song), a picture on a sheet that turns (the reel), a
 * window, words, a row's value, a number of the face's own (how loud it comes in) and letters with an edge.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#ifndef FACE_H
#define FACE_H
#include <math.h>
#include "agm.h"

enum { P_REEL };                                            /* look.face.draw.pictures, in order */
enum { W_TIME, W_AGAIN, W_TONE, W_MIX, W_TAPE };            /* look.face.draw.words */
enum { H_HEAD, H_WAY, H_TONE, H_MIX, H_TAPE };              /* the handles' own numbers */
#define C_PANEL 0x1a2130ffu                                 /* look.colors, with how much of each is seen at the end */
#define C_INK   0xeef3ffffu
#define C_FIRE  0xff8f5cffu
#define C_GLOW  0xffd2b8ffu
#define X0 90.0f                                            /* the tape: from a second and a half ago ... */
#define X1 910.0f                                           /* ... to now */
#define TY 235.0f                                           /* its middle, */
#define TH 62.0f                                            /* and half its height */
#define WAY 100.0f                                          /* how much higher the way back lies at the most */

typedef struct { float head, way, in, wet, turn, bead; int32_t woke; } Seen;      /* kept between frames: all zero when the face comes on */

static float fc_in(float v, float lo, float hi) { return v > lo ? (v < hi ? v : hi) : lo; }
static uint32_t fc_faint(uint32_t color, float seen) { return (color & 0xffffff00u) | (uint32_t)((float)(color & 255) * fc_in(seen, 0, 1)); }
/* v goes to `to`, most of the way in `seconds`. At once in the first frame, and when less motion is asked for */
static void fc_glide(float *v, float to, const agm_look *now, float seconds) {
  *v = now->step > 0 && !now->calm ? to + (*v - to) * expf(-now->step / seconds) : to;
}
static void fc_box(agm_list *to, float x, float y, float w, float h, uint32_t color) {
  int first = to->corners; agm_corner(to, x, y); agm_corner(to, x + w, y); agm_corner(to, x + w, y + h); agm_corner(to, x, y + h);
  agm_shape(to, first, color);
}
/* the place `part` (0..1) of the way along the smooth line through three corners, as the app draws it (CONTRACT.md has the curve) */
static void fc_along(const float *p, float part, float *x, float *y) {
  int seg = part < 0.5f ? 0 : 1; float t = fc_in(part * 2 - (float)seg, 0, 1), u = 1 - t;
  const float *a = p + 2 * seg, *b = a + 2, *before = seg ? p : a, *after = seg ? b : b + 2;
  for (int k = 0; k < 2; k++) {
    float c1 = a[k] + (b[k] - before[k]) / 6, c2 = b[k] - (after[k] - a[k]) / 6;
    *(k ? y : x) = u * u * u * a[k] + 3 * u * u * t * c1 + 3 * u * t * t * c2 + t * t * t * b[k];
  }
}
/* a wedge that opens to the right, `part` of it filled: for a row that is dragged across */
static void fc_wedge(agm_list *to, float x, float y, float w, float h, float part) {
  int first = to->corners; agm_corner(to, x, y); agm_corner(to, x + w, y); agm_corner(to, x + w, y - h);
  agm_shape(to, first, C_PANEL);
  first = to->corners; agm_corner(to, x, y); agm_corner(to, x + w * part, y); agm_corner(to, x + w * part, y - h * part);
  agm_shape(to, first, C_FIRE);
  first = to->corners; agm_corner(to, x + w * part, y + 8); agm_corner(to, x + w * part, y - h - 8);
  agm_line(to, first, 5, C_GLOW);
}

static void draw(void *keep, const agm_look *now, agm_list *to) {
  Seen *s = keep; const float *view = now->view; const agm_finger *f;
  float time = now->row[K_TIME], again = now->row[K_AGAIN], tone = logf(now->row[K_TONE] / 300) / logf(16000 / 300.f), mix = now->row[K_MIX];
  const int tape = now->row[K_TAPE] > 0.5f;

  /* what the fingers do. A finger that holds a handle moves it from where it stood (was), by how far the finger went */
  if ((f = agm_held(now, H_HEAD))) agm_set(to, K_TIME, time = fc_in(f->was[0] - (f->x - f->x0) / (X1 - X0) * 1000 * LONGEST, 20, 1500));
  if ((f = agm_held(now, H_WAY)))  agm_set(to, K_AGAIN, again = fc_in(f->was[0] - (f->y - f->y0) / WAY * 0.95f, 0, 0.95f));
  if ((f = agm_held(now, H_TONE))) agm_set(to, K_TONE, 300 * powf(16000 / 300.f, tone = fc_in(logf(f->was[0] / 300) / logf(16000 / 300.f) + (f->x - f->x0) / 300, 0, 1)));
  if ((f = agm_held(now, H_MIX)))  agm_set(to, K_MIX, mix = fc_in(f->was[0] + (f->x - f->x0) / 300, 0, 1));

  /* what is kept: the head and the way back glide to where a new sound puts them, but never lag behind a finger */
  const float head = X1 - (X1 - X0) * time / (1000 * LONGEST), way = TY - TH - 40 - WAY * again / 0.95f;
  if (!s->woke || agm_held(now, H_HEAD)) s->head = head; else fc_glide(&s->head, head, now, 0.12f);
  if (!s->woke || agm_held(now, H_WAY)) s->way = way; else fc_glide(&s->way, way, now, 0.12f);
  fc_glide(&s->in, sqrtf(view[V_IN]), now, 0.05f); fc_glide(&s->wet, sqrtf(view[V_WET]), now, 0.05f);
  if (!now->calm) { s->turn = fmodf(s->turn + (tape ? 120 : 0) * now->step, 360); s->bead = fmodf(s->bead + 0.7f * now->step, 1); }
  s->woke = 1;

  /* the tape, and on it what was written: SLICES slices that go left as they get older. Only what lies on the tape is seen */
  fc_box(to, X0, TY - TH - 8, X1 - X0, 2 * TH + 16, C_PANEL);
  int first = to->corners; agm_corner(to, X0, TY - TH - 8); agm_corner(to, X1, TY - TH - 8); agm_corner(to, X1, TY + TH + 8); agm_corner(to, X0, TY + TH + 8);
  agm_window(to, first);
  const float dx = (X1 - X0) / SLICES; first = to->corners;
  for (int side = -1; side <= 1; side += 2) for (int n = 0; n <= SLICES; n++) {
    const int i = side < 0 ? n : SLICES - n;                               /* along the top to the right, and back along the bottom */
    const float loud = i < SLICES ? sqrtf(view[V_TAPE + i]) : s->in;
    agm_corner(to, i < SLICES ? X1 - ((float)(SLICES - 1 - i) + view[V_PHASE]) * dx : X1, TY + (float)side * (2 + (TH - 2) * fc_in(loud, 0, 1)));
  }
  agm_shape(to, first, C_FIRE)->flags = AGM_SMOOTH;
  agm_back(to);

  /* the tape's scale: a stroke for every tenth of a second, a longer one for every half. All of them are one entry (AGM_PAIRS) */
  first = to->corners;
  for (int i = 0; i <= (int)(LONGEST * 10 + 0.5f); i++) {
    const float x = X1 - (X1 - X0) * (float)i / (LONGEST * 10);
    agm_corner(to, x, TY + TH + 8); agm_corner(to, x, TY + TH + (i % 5 ? 12 : 16));
  }
  agm_line(to, first, 2, fc_faint(C_INK, 0.45f))->flags = AGM_PAIRS;

  /* where it is written on, at the right: a bar as high as the sound going in is loud, and over it how loud that is. No row
     says that, so it is a number of the face's own, in a unit the app knows how to write. It has to be a number: silence is
     held at -60 dB, and it is written in whole dB so that it can be read. Its box is a point, which the letters are centred on
     (under the bar) */
  fc_box(to, X1 + 12, TY + TH - 2 * TH * s->in, 16, 2 * TH * s->in + 2, C_GLOW);
  agm_number(to, floorf(fc_in(10 * log10f(view[V_IN] + 1e-9f), -60, 12) + 0.5f), AGM_AS_DB, X1 + 20, TY + TH + 30, 0, 0, 16, fc_faint(C_INK, 0.7f), AGM_CENTER);

  /* the way back over the tape, thicker the more comes back, and a bead that goes along it */
  const float over[6] = { s->head, TY - TH - 14, (s->head + X1) / 2, s->way, X1, TY - TH - 14 };
  first = to->corners; for (int i = 0; i < 3; i++) agm_corner(to, over[2 * i], over[2 * i + 1]);
  agm_line(to, first, 3 + 13 * again, fc_faint(C_FIRE, 0.35f + 0.65f * again))->flags |= AGM_SMOOTH;
  if (!now->calm && again > 0.01f) { float x, y; fc_along(over, s->bead, &x, &y); agm_oval(to, x, y, 5 + 6 * again, 5 + 6 * again, C_INK); }
  agm_oval(to, over[2], over[3], 16, 16, C_GLOW);
  agm_handle(to, H_WAY, over[2] - 45, over[3] - 45, 90, 90, K_AGAIN, -1);
  /* (the way back runs under these letters when it is pulled high, so they get a dark edge to be read on it: AGM_EDGE, in color2) */
  agm_words(to, W_AGAIN, over[2] + 26, over[3] - 24, 110, 22, 18, C_INK, AGM_EDGE)->color2 = C_PANEL;
  agm_value(to, K_AGAIN, over[2] + 26, over[3] - 2, 110, 26, 22, C_GLOW, AGM_EDGE)->color2 = C_PANEL;

  /* the head that reads the tape: it swells with what it reads */
  first = to->corners; agm_corner(to, s->head, TY - TH - 14); agm_corner(to, s->head, TY + TH + 14);
  agm_line(to, first, 6, C_INK);
  { /* (its glow: an oval whose colour runs from the middle to nothing at the rim, its light added to the tape's) */
    agm_draw *glow = agm_oval(to, s->head, TY, 14 + 40 * s->wet, 14 + 40 * s->wet, fc_faint(C_GLOW, 0.9f));
    glow->flags = AGM_RUN | AGM_ADD; glow->color2 = fc_faint(C_GLOW, 0);
  }
  agm_handle(to, H_HEAD, s->head - 45, TY - TH - 14, 90, 2 * TH + 28, K_TIME, -1);
  const float under = fc_in(s->head - 70, X0, X1 - 140);
  agm_words(to, W_TIME, under, TY + TH + 17, 140, 22, 18, C_INK, AGM_CENTER);
  agm_value(to, K_TIME, under, TY + TH + 36, 140, 26, 22, C_GLOW, AGM_CENTER);

  /* the reel: tap it for tape. It turns while the tape is on. Round it, where the song is in its bar of four beats: a faint
     ring, and the part of it that is done, from the top. That part is nothing at the bar's first beat, and it stands while the
     song does (now->playing, now->beat) */
  agm_move(to, X0 + 45, 75, s->turn)->p[1] = tape ? 1 : 0.4f;
  agm_picture(to, P_REEL, -45, -45, 90, 90, 1);
  agm_back(to);
  agm_oval(to, X0 + 45, 75, 53, 53, fc_faint(C_INK, 0.15f))->a = 3;
  agm_arc(to, X0 + 45, 75, 53, 53, 3, -90, 90 * fmodf(now->beat > 0 ? now->beat : 0, 4), fc_faint(C_GLOW, now->playing ? 1 : 0.5f))->flags = AGM_ROUND;
  agm_handle(to, H_TAPE, X0, 30, 90, 90, K_TAPE, -1)->flags = AGM_STEPS;
  agm_words(to, W_TAPE, X0 + 104, 50, 100, 22, 18, C_INK, 0);
  agm_value(to, K_TAPE, X0 + 104, 72, 100, 26, 22, tape ? C_GLOW : fc_faint(C_INK, 0.5f), 0);

  /* tone and mix: wedges that are dragged open */
  fc_wedge(to, X0, 402, 300, 34, tone);
  agm_handle(to, H_TONE, X0, 352, 300, 70, K_TONE, -1);
  agm_words(to, W_TONE, X0 + 312, 362, 100, 22, 18, C_INK, 0); agm_value(to, K_TONE, X0 + 312, 384, 110, 26, 22, C_GLOW, 0);
  fc_wedge(to, X1 - 300, 402, 300, 34, mix);
  agm_handle(to, H_MIX, X1 - 300, 352, 300, 70, K_MIX, -1);
  agm_words(to, W_MIX, X1 - 412, 362, 100, 22, 18, C_INK, AGM_RIGHT); agm_value(to, K_MIX, X1 - 422, 384, 110, 26, 22, C_GLOW, AGM_RIGHT);
}
#endif
