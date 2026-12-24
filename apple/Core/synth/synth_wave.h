/* synth_wave.h - waves that one can move through: Fold, Glass, Organ and Voice. SPDX-License-Identifier: MIT -
 * Copyright (c) 2026 Evan (ewlusky).
 *
 * Each is a row of forms, from its first (Morph at 0 %) to its last, and every form is a sum of sines that is worked out
 * from a formula when the first synth is made (synth_wave.c); no file, nothing recorded.
 *   Fold    a sine that is folded back into itself, sin(b sin x): soft, then hollow, then metal
 *   Glass   a sine whose phase is shaken by one seven times as fast, sin(x + b sin 7x): from a flute to a struck bell
 *   Organ   the stops of an organ, pulled one after the other
 *   Voice   the vowels oo, oh, ah, eh, ee. Their formants stand where a throat has them, whatever key is played: there is
 *           a row of forms for every quarter tone, and a high note is sung by a smaller throat than a low one
 * In all of them overtone k is a sine that begins with the wave, so that on the way from one form to the next the overtones
 * go from one height to the other and nothing cancels.
 *
 * How it is made clean. A form is kept once for each octave of notes (Voice: for each quarter tone, up to 8 kHz), with no
 * more overtones than have room: up to 40 kHz at least at the top of its octave and never over 50.4, so that of what folds
 * back at twice the host's rate nothing lands under 20 kHz. From one octave's form to the next it goes over a third of an
 * octave, where they differ in nothing one can hear. Between its samples a form is a cubic B-spline: what that leaves of the
 * form's own mirror images falls off with the fourth power, 68 dB for an overtone of eight samples a turn, 119 for one of 32,
 * and what it takes from the overtones is given to them beforehand (M. Unser, "Splines: a perfect fit for signal and image
 * processing", IEEE Signal Process. Mag. 16, 1999). Then it goes over the same smooth mean as every other wave of the voice
 * (synth_osc.h), since what gives the top back stands behind them all.
 *
 * All synths of a process share the forms. They are made once and stay. */
#ifndef SYNTH_WAVE_H
#define SYNTH_WAVE_H
#include "synth_filt.h"

#define WAVE_FIRST SYNTH_OSC1_SHAPE_FOLD
#define WAVE_KINDS (SYNTH_OSC1_SHAPE_OWN - WAVE_FIRST + 1)
#define VOICE_LOW 21            /* Voice's rows: from this key, the lowest of a piano, */
#define VOICE_HIGH 120          /* to this, */
#define VOICE_PER 2             /* so many for each */
#define WAVE_ROWS ((VOICE_HIGH - VOICE_LOW) * VOICE_PER + 1)
#define WAVE_ROOM 4             /* A row: the forms for one octave, or one pitch. Each has `size` samples, one before them, three after */

typedef struct { int size; const float *at; } wave_row;
/* where a note finds its row: at up * octave + base, the octave being the logarithm of its pitch in hertz. A stepped one
   (its rows are octaves) goes from a row to the next in the first third of the way. */
typedef struct { int forms, rows, stepped; double up, base; wave_row row[WAVE_ROWS]; } wave;
typedef struct { wave w[WAVE_KINDS]; } wave_set;

/* the forms; the first call makes them (7 MB, some 30 ms), 0: no memory. Any thread but the audio thread. */
const wave_set *synth_waves(void);

/* form j on the way to the next (u, 0..1), p of a turn (0..1) */
SIDE float wave_spot(const wave_row *r, int j, float u, double p)
{
  const double at = p * r->size;
  const int i = (int)at;
  const float t = (float)(at - i), q = 1 - t;
  const float *from = r->at + j * (r->size + WAVE_ROOM) + i;
  const four_f w = { q * q * q, (3 * t - 6) * t * t + 4, (3 * q - 6) * q * q + 4, t * t * t };
  four_f a, b;
  memcpy(&a, from, sizeof a);
  memcpy(&b, from + r->size + WAVE_ROOM, sizeof b);
  a = (a + (b - a) * u) * w;
  return ((a[0] + a[1]) + (a[2] + a[3])) * (1 / 6.0f);
}

/* where in the forms one reads: y forms gone by, in row x. further: how much of the next row there is, none if 0 */
typedef struct { const wave_row *row; int j; float u, further; } wave_place;
SIDE wave_place wave_to(const wave *w, double y, double x)
{
  y = y < 0 ? 0 : y > w->forms - 1 ? w->forms - 1 : y;
  const int j = (int)y < w->forms - 1 ? (int)y : w->forms - 2;
  x = x < 0 ? 0 : x > w->rows - 1 ? w->rows - 1 : x;
  int r = (int)x;
  double t = x - r;
  if (w->stepped) t = t < 1 / 3.0 ? 3 * t : 1;
  if (t > 1 - 1e-6) { r++; t = 0; }                     /* (on a key there is one row, and only that is read) */
  if (r > w->rows - 1) r = w->rows - 1;
  return (wave_place){ &w->row[r], j, (float)(y - j), t < 1e-6 || r == w->rows - 1 ? 0 : (float)t };
}
/* the wave there, p of a turn */
SIDE float wave_at(const wave_place *k, double p)
{
  const float a = wave_spot(k->row, k->j, k->u, p);
  return k->further == 0 ? a : a + (wave_spot(k->row + 1, k->j, k->u, p) - a) * k->further;
}

/* one wave that goes over into another: how much of the other there is */
typedef struct { const wave *to; osc_line much; } wave_turn;

/* The next n samples, at most WAVE_MOST, as osc_run makes them. far: how far it has morphed, 0..1; octave: of the note's
   pitch. turn: null, but for a wave of a person's own that goes over into another. */
#define WAVE_MOST 64
SIDE void wave_run(osc *o, const wave *w, int shape, float *e, int n, int so_far, const osc_lines *l, const wave_turn *turn)
{
  static const float MEAN[5] = { 1 / 120.0f, 26 / 120.0f, 66 / 120.0f, 26 / 120.0f, 1 / 120.0f };
  double at = o->at, step = o->step;
  const int still = l->far.d == 0 && l->octave.d == 0;
  wave_place k = { 0 };
  float y[WAVE_MOST];
  osc_change(o, shape, e, so_far, l);
  for (int i = 0; i < n; i++, step += o->dstep) {
    at += step;
    if (at >= 1) at -= 1;
    if (!i || !still) k = wave_to(w, osc_on(&l->far, so_far + i + 1) * (w->forms - 1), osc_on(&l->octave, so_far + i + 1) * w->up + w->base);
    y[i] = wave_at(&k, at);
    if (turn) {
      const wave_place k2 = wave_to(turn->to, osc_on(&l->far, so_far + i + 1) * (turn->to->forms - 1), (osc_on(&l->octave, so_far + i + 1)) * turn->to->up + turn->to->base);
      y[i] += (wave_at(&k2, at) - y[i]) * (float)osc_on(&turn->much, so_far + i + 1);
    }
  }
  /* (each sum in the order of time, so that a cut changes nothing) */
  for (int j = 4; j >= 0; j--) for (int i = 0; i < n; i++) e[i + 1 + j] += y[i] * MEAN[j];
  o->at = at;
  o->step = step;
  for (int i = 0; i < OSC_CARRY; i++) o->e[i] = e[n + i];
}
#endif
