/* parts.h - small parts that most effects need, written so that they pass the check: values that walk, delay lines whose place can
 * move, switches that don't click, a mix that leaves the sound alone at 0, a wave for the picture.
 * new.py puts a copy into your module's src folder, and that copy is yours: change it, and throw out what you don't use. The kit's own
 * copy can get better later without changing how a finished module sounds. Aftertone kept the parts as they came (only pt_pick waits
 * unused) and added tame(), the soft edge its strings ring through, and a lean to pt_place; its pt_mix keeps the song whole up to the
 * middle, and its pt_show draws the wave further up in view, because view 0..11
 * belongs to the strings themselves.
 *
 * Everything lives in your copy's own memory, which starts as zeros. Nothing here is global. rate is the sample rate.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#ifndef PARTS_H
#define PARTS_H
#include <math.h>
#include <string.h>
#include "agm.h"

#define PART static inline
PART float pt_clamp(float x, float lo, float hi) { return x > lo ? (x < hi ? x : hi) : lo; }      /* (a broken number becomes lo) */
PART float pt_gain(float db) { return db <= -100 ? 0 : powf(10, db / 20); }

/* ---- a value that walks ---------------------------------------------------------------------------------------------------------
 * For every knob that is not a choice: pt_to when it is turned, pt_next once per frame. It is there after 20 ms, in a straight line.
 * The first pt_to of a new copy lands at once: the app sends every knob before the first render. */
typedef struct { float now, to, step; int left, awake; } pt_walk;
PART void pt_to(pt_walk *w, float to, float rate) {
  if (!w->awake) { w->now = w->to = to; return; }
  if (to == w->to) return;
  w->left = (int)(0.02f * rate); w->to = to; w->step = (to - w->now) / (float)w->left;
}
PART float pt_next(pt_walk *w) {
  w->awake = 1;
  if (w->left) { w->left--; w->now = w->left ? w->now + w->step : w->to; }
  return w->now;
}

/* ---- a choice or a switch that doesn't click -------------------------------------------------------------------------------------
 * Ask pt_choice once per frame: it gives the loudness for what the choice changes, and c->now is the choice to use in this frame.
 * It goes down to 0 in 5 ms, changes there, and comes back in 5 ms. */
typedef struct { int now, to, awake; float up; } pt_pick;
PART void pt_choose(pt_pick *c, float v) { c->to = (int)(v + 0.5f); if (!c->awake) c->now = c->to; }
PART float pt_choice(pt_pick *c, float rate) {
  float step = 1 / (0.005f * rate);
  if (!c->awake) { c->awake = 1; c->up = 1; }
  if (c->now != c->to) { c->up -= step; if (c->up <= 0) { c->up = 0; c->now = c->to; } }
  else if (c->up < 1) { c->up += step; if (c->up > 1) c->up = 1; }
  return c->up;
}

/* ---- a delay line whose place can move -------------------------------------------------------------------------------------------
 * The floats lie behind your struct: count them in size, and hand them over in open (see module.c). frames is a power of two, from
 * pt_frames. Read before you write. pt_forget empties it at once, however long it is: what was written before is not read any more.
 *
 * Two ways to move the place it is read from, and both are smooth:
 * pt_read  at a place that moves a little with every frame (chorus, vibrato): the pitch bends, as on a tape
 * pt_place at a place that a knob sets: the old and the new place fade over in 20 ms, and the pitch stays */
typedef struct { float *x; unsigned mask, at, kept; } pt_line;
typedef struct { float a, b; int left, whole; } pt_spot;
PART size_t pt_frames(float seconds, float rate) { size_t n = 64; while ((float)n < seconds * rate + 8) n *= 2; return n; }
PART void pt_lay(pt_line *d, float *x, size_t frames) { d->x = x; d->mask = (unsigned)frames - 1; d->at = d->kept = 0; }
PART void pt_forget(pt_line *d) { d->kept = 0; }
PART void pt_write(pt_line *d, float v) {
  d->x[d->at & d->mask] = fabsf(v) > 1e-15f ? pt_clamp(v, -64, 64) : 0;      /* (numbers too small to hear make some processors slow) */
  d->at++; if (d->kept <= d->mask) d->kept++;
}
PART float pt_back(const pt_line *d, unsigned n) { return n >= 1 && n <= d->kept ? d->x[(d->at - n) & d->mask] : 0; }   /* n frames ago */
PART float pt_read(const pt_line *d, float frames) {                          /* between the frames, with a curve through four of them */
  float f = pt_clamp(frames, 2, (float)d->mask - 3); unsigned n = (unsigned)f; f -= (float)n;
  float a = pt_back(d, n - 1), b = pt_back(d, n), c = pt_back(d, n + 1), e = pt_back(d, n + 2);
  return b + 0.5f * f * (c - a + f * (2 * a - 5 * b + 4 * c - e + f * (3 * (b - c) + e - a)));
}
PART float pt_place(const pt_line *d, pt_spot *s, float frames, float lean, float rate) {      /* lean: that much nearer, just now */
  if (!s->whole) { s->whole = (int)(0.02f * rate); s->a = s->b = frames; }
  if (!s->left) { if (frames == s->a) return pt_read(d, s->a - lean); s->b = frames; s->left = s->whole; }     /* (one move at a time) */
  float t = (float)s->left / (float)s->whole, was = pt_read(d, s->a - lean), is = pt_read(d, s->b - lean);
  if (!--s->left) s->a = s->b;
  return is + (was - is) * t * t * (3 - 2 * t);
}

/* ---- filters --------------------------------------------------------------------------------------------------------------------
 * pt_low: takes the highs away above hz, gently (6 dB an octave); how = pt_pole(hz, rate). The highs alone: x - pt_low(...)
 * pt_dc:  takes out what lies under about 12 Hz. At the end of whatever is lopsided, and in every loop that feeds itself */
PART float pt_pole(float hz, float rate) { return 1 - expf(-6.2831853f * pt_clamp(hz, 1, 0.45f * rate) / rate); }
PART float pt_low(float *mem, float x, float how) { *mem += (x - *mem) * how; if (fabsf(*mem) < 1e-15f) *mem = 0; return *mem; }
PART float pt_dc(float *mem, float x, float rate) { return x - pt_low(mem, x, 75.4f / rate); }

/* ---- a soft edge, added by Aftertone -------------------------------------------------------------------------------------------
 * What runs through it never passes +-1: between +-1.5 it is x - x*x*x/6.75, flat outside, and the joins are smooth
 * (at 1.5 it reaches exactly 1 with a slope of exactly 0). A string driven hard buzzes a little and cleans up as it
 * rings; however loud the song is, the bank stays beside it. */
PART float tame(float x) {
  if (x > 1.5f) return 1.0f;
  if (x < -1.5f) return -1.0f;
  return x - x * x * x * 0.1481481f;                       /* (1/6.75: at 1.5 that is 3.375/6.75 = 1 exactly) */
}

/* ---- the end of the line --------------------------------------------------------------------------------------------------------
 * pt_mix: mix 0 is the sound as it came, to the last bit. Up to the middle the strings join the song, which stays as loud as it was;
 *         from there on the song steps back, and at 1 the strings are alone
 * pt_out: write every frame through it: no broken number, and nothing over the 16 an effect may reach */
PART float pt_mix(float dry, float wet, float mix) {
  if (mix <= 0) return dry;
  return (mix <= 0.5f ? dry : dry * 2 * (1 - mix)) + wet * sqrtf(mix);
}
PART float pt_out(float x) { return x == x ? pt_clamp(x, -15.9f, 15.9f) : 0; }

/* ---- chance --------------------------------------------------------------------------------------------------------------------
 * 0 to 1. Give each copy the same seed in open: a song has to sound the same every time */
PART float pt_chance(uint32_t *seed) { *seed = *seed * 1664525u + 1013904223u; return (float)(*seed >> 8) / 16777216.0f; }

/* ---- the picture ---------------------------------------------------------------------------------------------------------------
 * pt_seen once per frame, pt_show at the end of render: the wave, standing still, at view 16 to 79, and how loud it
 * is at 80. (Aftertone moved it up from 0: view 0 to 11 belongs to its strings.) */
typedef struct { float x[256], sum, top; int n, at; } pt_wave;
PART void pt_seen(pt_wave *w, float l, float r) {
  float v = 0.5f * (l + r), a = fabsf(v); w->sum += v; w->top = a > w->top ? a : w->top * 0.9998f;
  if (++w->n == 4) { w->x[w->at++ & 255] = w->sum * 0.25f; w->at &= 255; w->sum = 0; w->n = 0; }
}
PART void pt_show(const pt_wave *w, float *view) {
  int from = 0; if (!view) return;
  for (int i = 191; i > 0 && !from; i--) if (w->x[(w->at + i - 1) & 255] <= 0 && w->x[(w->at + i) & 255] > 0) from = i;
  for (int i = 0; i < 64; i++) view[16 + i] = pt_clamp(0.5f + 0.5f * w->x[(w->at + from + i) & 255], 0, 1);
  view[80] = pt_clamp(w->top, 0, 1);
}
#endif
