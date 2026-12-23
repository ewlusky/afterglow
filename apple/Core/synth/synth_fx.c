/* synth_fx.c - chorus, delay and reverb (synth_fx.h says what each is made after, and how time and sleep work here).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "synth_fx.h"
#include "synth_filt.h"
#include "synth_mod.h"
#include <stdlib.h>

#define GRID SYNTH_GRID
#define QUIET 1e-6f             /* -120 dB: an effect that has said nothing louder for as long as it remembers may sleep */
#define SMOOTH_FX_S 0.010       /* a knob's new value is reached like a capacitor of this time; */
#define WANDER_S 0.200          /* how far the chorus wanders takes longer, or one would hear it get there */
#define FADE_FX_S 0.050         /* another length, another room: the old goes and the new comes in this time */
#define LEAVE 8                 /* "all sound off" takes so many SYNTH_GRIDs; */
#define OPEN 8                  /* and an effect turned on under a sound lets it in within so many */

/* ---- lines ---- */
static void go(fx_line *l, double to, double k, int at_once)
{
  const double way = to - l->now;
  if (at_once || (way < 1e-6 && way > -1e-6)) *l = (fx_line){ to, 0 };
  else l->d = way * k * (1.0 / GRID);
}
static void there(fx_line *l) { l->now += l->d * GRID; }
static int is(const fx_line *l, double v) { return l->now == v && l->d == 0; }
#define ON(line, i) ((float)((line).now + (line).d * (so_far + (i) + 1)))

/* ---- delays ----
   put_in: n frames in at `at`; take_out: the n frames that stand `back` before those, silence where it knows nothing. (With
   back < n that reaches into what was just put in.) */
static void put_in(const fx_ring *r, int64_t at, const float *x, int n)
{
  const int i = (int)(at % r->size), first = n < r->size - i ? n : r->size - i;
  memcpy(r->x + i, x, (size_t)first * sizeof *x);
  memcpy(r->x, x + first, (size_t)(n - first) * sizeof *x);
}
static void take_out(const fx_ring *r, int64_t at, int64_t known, int back, float *x, int n)
{
  int none = back > known ? (int)(back - known < n ? back - known : n) : 0;
  memset(x, 0, (size_t)none * sizeof *x);
  if (none == n) return;
  x += none; n -= none;
  const int i = (int)((at + none - back) % r->size), first = n < r->size - i ? n : r->size - i;
  memcpy(x, r->x + i, (size_t)first * sizeof *x);
  memcpy(x + first, r->x, (size_t)(n - first) * sizeof *x);
}

/* what stands `back` before, and, for `fading` SYNTH_GRIDs more, what stood `was` before going out from under it */
typedef struct { double from, d; } fader;                       /* how much of the new, a frame into the SYNTH_GRID */
static fader fader_of(const synth_fx *f, int fading)
{
  const double whole = 1 / (double)(int)(FADE_FX_S * f->rate / GRID + 1);
  return (fader){ 1 - fading * whole, whole / GRID };
}
static int fades(const synth_fx *f) { return (int)(FADE_FX_S * f->rate / GRID + 1); }
static void take_both(const fx_ring *r, int64_t at, int64_t known, int back, int was, int fading, fader w, float *x, int n, int so_far)
{
  take_out(r, at, known, back, x, n);
  if (!fading || was == back) return;
  float old[GRID];
  take_out(r, at, known, was, old, n);
  for (int i = 0; i < n; i++) x[i] = old[i] + (x[i] - old[i]) * (float)(w.from + w.d * (so_far + i + 1));
}

/* ---- the low cut, two poles ---- */
static fx_cut_set cut_of(double hz, double rate)
{
  if (hz <= 0) return (fx_cut_set){ 1, 0, 0, 1.41421356237309504880 };
  const double g = filt_tan(hz / rate > 0.45 ? 0.45 : hz / rate), k = 1.41421356237309504880, a1 = 1 / (1 + g * (g + k));
  return (fx_cut_set){ a1, g * a1, g * g * a1, k };
}
/* where a cut stands goes to where its knob does; off, it lets go of what it still holds back */
static void cut_to(double *stands, double to, double k, int at_once, double rate, fx_cut_set *set)
{
  if (*stands == to) return;
  const double way = to - *stands;
  *stands = at_once || *stands < 0 || (way < 0.01 && way > -0.01) ? to : *stands + way * k;
  *set = cut_of(*stands, rate);
}
static void cut_run(fx_cut *c, const fx_cut_set *k, float *x, int n)
{
  if (!k->a2) {
    for (int i = 0; i < n && (c->s1 != 0 || c->s2 != 0); i++) {
      x[i] = (float)(x[i] - k->k * c->s1 - c->s2);
      c->s1 *= 0.999; c->s2 *= 0.999;
      if (c->s1 < 1e-9 && c->s1 > -1e-9 && c->s2 < 1e-9 && c->s2 > -1e-9) c->s1 = c->s2 = 0;     /* (at its own frame, wherever a render is cut) */
    }
    return;
  }
  for (int i = 0; i < n; i++) {
    const double v3 = x[i] - c->s2, v1 = k->a1 * c->s1 + k->a2 * v3, v2 = c->s2 + k->a2 * c->s1 + k->a3 * v3;
    c->s1 = 2 * v1 - c->s1;
    c->s2 = 2 * v2 - c->s2;
    x[i] = (float)(x[i] - k->k * v1 - v2);
  }
}

/* ---- life ---- */
static float loudest(float was, const float *x, int n)
{
  for (int i = 0; i < n; i++) { const float y = x[i] < 0 ? -x[i] : x[i]; if (y > was) was = y; }
  return was;
}
static int nothing(const float *l, const float *r, int n) { for (int i = 0; i < n; i++) if (l[i] != 0 || r[i] != 0) return 0; return 1; }
/* a SYNTH_GRID is over: 1 when the effect goes to sleep */
static int tires(fx_life *a, int64_t remembers)
{
  if (!a->awake) return 0;
  a->still = a->loud <= QUIET ? a->still + GRID : 0;
  a->loud = 0;
  return a->still > remembers;
}
/* (it is still on, or still off) */
static fx_life asleep(const fx_life *a) { return (fx_life){ .on = a->on, .opening = a->opening }; }
/* mix: the dry sound and the effect. off: it changes nothing and is not to be worked out */
static int mix_to(fx_line *dry, fx_line *wet, double mix, double k, int at_once)
{
  go(dry, mix < 0.5 ? 1 : 2 - 2 * mix, k, at_once);
  go(wet, mix < 0.5 ? 2 * mix : 1, k, at_once);
  return !(is(dry, 1) && is(wet, 0));
}

/* ---- chorus ----
   Each side has up to four copies of its sound, which wander nearer and farther along a triangle, so each is out of tune by
   a steady amount, up for half the way and down for the other. The right side's go the other way round. */
#define CHORUS_NEAR 0.0015      /* seconds: no copy comes nearer; each stands so much farther than the one before: */
#define CHORUS_APART 0.0011
#define CHORUS_WIDE 0.015       /* and none wanders farther each way, so that a slow one does not become an echo */
#define TURN_F 1099511627776.0  /* 2^40 */
static double triangle(uint64_t at)
{
  const double t = (double)(at & ((1ull << 40) - 1)) * (1 / TURN_F);
  return t < 0.25 ? 4 * t : t < 0.75 ? 2 - 4 * t : 4 * t - 4;
}
static const double COPY_AT[FX_COPIES] = { 0, 0.375, 0.75, 0.125 };   /* where on the way round (with the other side's: eight places) */

static void chorus_rest(fx_chorus *c) { c->life = asleep(&c->life); for (int k = 0; k < 4; k++) c->cut[k / 2][k % 2] = (fx_cut){ 0 }; }

static int chorus_look(synth_fx *f, const fx_goals *g, int at_once)
{
  fx_chorus *c = &f->chorus;
  const int rests = at_once || !c->life.awake;
  if (!mix_to(&c->dry, &c->wet, g->chorus_mix, f->k_glide, at_once)) { chorus_rest(c); return 0; }
  /* (a triangle goes four times its height in a turn) */
  double wide = g->chorus_detune / (4 * g->chorus_rate);
  if (wide > CHORUS_WIDE) wide = CHORUS_WIDE;
  go(&c->wide, wide * f->rate, f->k_slow, rests);
  const double height = sm_root(1.0 / g->chorus_voices);
  for (int k = 0; k < FX_COPIES; k++) go(&c->copy[k], k < g->chorus_voices ? height : 0, f->k_glide, rests);
  c->pace = (uint64_t)(g->chorus_rate * (TURN_F / f->rate) + 0.5);
  cut_to(&f->chorus_low, g->chorus_low, f->k_glide, rests, f->rate, &f->chorus_cut);
  return 1;
}

/* the sound `back` frames before the frame `at`, between the frames */
static float between(const synth_fx *f, const fx_ring *r, int64_t at, int64_t known, double back)
{
  const int whole = (int)back;
  const double place = (1 - (back - whole)) * FX_PHASES;
  const int phase = (int)place < FX_PHASES ? (int)place : FX_PHASES - 1;
  const float part = (float)(place - phase), *a = f->reader[phase], *b = f->reader[phase + 1];
  const int first = whole + FX_TAPS / 2;                         /* the farthest of the sixteen */
  float x[FX_TAPS];
  const float *from = x;
  const int64_t i = (at - first) % r->size;
  if (first <= known && i <= r->size - FX_TAPS) from = r->x + i;
  else take_out(r, at, known, first, x, FX_TAPS);
  /* (four side by side, and the four added up at the end, on every chip the same way) */
  typedef float four __attribute__((vector_size(16)));
  four y = { 0 };
  for (int k = 0; k < FX_TAPS; k += 4) {
    four v, p, q;
    memcpy(&v, from + k, sizeof v); memcpy(&p, a + k, sizeof p); memcpy(&q, b + k, sizeof q);
    y += v * (p + (q - p) * part);
  }
  return (y[0] + y[1]) + (y[2] + y[3]);
}

/* (x: the sound, in place; in: what of it comes into the effect; pass: how much of what the effect says is heard) */
static void chorus_run(synth_fx *f, float *x[2], const float *in[2], int n, int so_far, const float *pass)
{
  fx_chorus *c = &f->chorus;
  for (int side = 0; side < 2; side++) {
    const fx_ring *r = &c->ring[side];
    put_in(r, c->life.at, in[side], n);
    float y[GRID] = { 0 };
    for (int k = 0; k < FX_COPIES; k++) {
      if (is(&c->copy[k], 0)) continue;
      const uint64_t place = c->turn + (uint64_t)(COPY_AT[k] * TURN_F) + (side ? 1ull << 39 : 0);
      const double near = (CHORUS_NEAR + k * CHORUS_APART) * f->rate, far = c->wide.now + c->wide.d * GRID;
      const double from = near + c->wide.now * (1 + triangle(place)), to = near + far * (1 + triangle(place + c->pace * GRID));
      const double d = (to - from) * (1.0 / GRID);
      for (int i = 0; i < n; i++) y[i] += ON(c->copy[k], i) * between(f, r, c->life.at + i, c->life.known + i, from + d * (so_far + i + 1));
    }
    /* (what it changes goes through the low cut, so that the bass stays where and as it is: twice, because down there the
       copies are one sound and add up) */
    for (int i = 0; i < n; i++) y[i] = (ON(c->dry, i) - 1) * x[side][i] + ON(c->wet, i) * y[i];
    for (int k = 0; k < 2; k++) cut_run(&c->cut[side][k], &f->chorus_cut, y, n);
    for (int i = 0; i < n; i++) y[i] *= pass[i];                 /* (and at the end of "all sound off" the sound is as it came) */
    c->life.loud = loudest(loudest(c->life.loud, x[side], n), y, n);
    for (int i = 0; i < n; i++) x[side][i] += y[i];
  }
}

/* ---- delay ---- */
static void delay_rest(fx_delay *d)
{
  d->life = asleep(&d->life);
  for (int c = 0; c < 2; c++) d->low[c] = d->high[c] = 0;
}

static int delay_look(synth_fx *f, const fx_goals *g, int at_once)
{
  fx_delay *d = &f->delay;
  const int rests = at_once || !d->life.awake;
  if (!mix_to(&d->dry, &d->wet, g->delay_mix, f->k_glide, at_once)) { delay_rest(d); return 0; }
  int length = (int)(g->delay_time * f->rate + 0.5);
  if (length < GRID) length = GRID;
  if (rests) { d->length = length; d->fading = 0; }
  else if (!d->fading && length != d->length) { d->was = d->length; d->length = length; d->fading = fades(f); }
  go(&d->feedback, g->delay_feedback, f->k_glide, rests);
  go(&d->pong, g->delay_pong, f->k_glide, rests);
  const double low = g->delay_low > 0 ? filt_tan(g->delay_low / f->rate > 0.45 ? 0.45 : g->delay_low / f->rate) : 0;
  const double high = g->delay_high > 0 && g->delay_high < 0.45 * f->rate ? filt_tan(g->delay_high / f->rate) : 0;
  go(&d->k_low, low / (1 + low), f->k_glide, rests);
  go(&d->k_high, high > 0 ? high / (1 + high) : 1, f->k_glide, rests);
  return 1;
}

/* a wire up to 1, and never over 2: what keeps a delay that forgets nothing from growing for ever */
static inline float held(float x)
{
  if (x > 1) { const float over = x - 1; return 1 + over / (1 + over); }
  if (x < -1) { const float over = -x - 1; return -1 - over / (1 + over); }
  return x;
}

static void delay_run(synth_fx *f, float *x[2], const float *from[2], int n, int so_far, const float *pass)
{
  fx_delay *d = &f->delay;
  const fader w = fader_of(f, d->fading);
  float echo[2][GRID], in[2][GRID];
  for (int c = 0; c < 2; c++) {
    take_both(&d->ring[c], d->life.at, d->life.known, d->length, d->was, d->fading, w, echo[c], n, so_far);
    if (is(&d->k_low, 0)) d->low[c] = 0;                          /* (on its way there it has let go of all but -100 dB) */
    else for (int i = 0; i < n; i++) {
      const double v = (echo[c][i] - d->low[c]) * (d->k_low.now + d->k_low.d * (so_far + i + 1)), y = v + d->low[c];
      d->low[c] = y + v;
      echo[c][i] = (float)(echo[c][i] - y);
    }
    if (is(&d->k_high, 1)) d->high[c] = echo[c][n - 1];
    else for (int i = 0; i < n; i++) {
      const double v = (echo[c][i] - d->high[c]) * (d->k_high.now + d->k_high.d * (so_far + i + 1)), y = v + d->high[c];
      d->high[c] = y + v;
      echo[c][i] = (float)y;
    }
  }
  for (int i = 0; i < n; i++) {
    const float p = ON(d->pong, i), q = 1 - p, b = ON(d->feedback, i), l = echo[0][i], r = echo[1][i];
    in[0][i] = held(q * from[0][i] + p * 0.70710678f * (from[0][i] + from[1][i]) + b * (q * l + p * r));
    in[1][i] = held(q * from[1][i] + b * (q * r + p * l));
  }
  for (int c = 0; c < 2; c++) {
    put_in(&d->ring[c], d->life.at, in[c], n);
    d->life.loud = loudest(loudest(d->life.loud, in[c], n), echo[c], n);
    for (int i = 0; i < n; i++) x[c][i] = ON(d->dry, i) * x[c][i] + ON(d->wet, i) * pass[i] * echo[c][i];
  }
}

/* ---- reverb ----
   What comes in is spread over sixteen lines by four steps, each line of a step held back a little otherwise and all then
   mixed (Hadamard), so that one click has become thousands within a few hundredths of a second. That goes into sixteen
   long lines, whose ends are damped, turned in pairs and mixed the same way, and go in again. */
#define SOUND 343.0             /* metres a second */
#define SHORTEST 0.42           /* of the longest line, which is as long as the room; */
#define SHORT_MOST 0.018        /* but never more seconds than this, or a great room would answer, fall silent and answer again */
#define BEFORE_MOST 0.5
#define SIZE_MOST 60.0
#define SPREAD_MOST 0.038       /* seconds: the first step; each after it half as much */
#define MOTION_HZ(j) (0.45 + 0.18 * (j))   /* how fast each pair turns to and fro in a room of 18 metres; slower in a greater one, */
#define MOTION_MOST 3.0         /* faster in a smaller one, up to so many times: the fewer tones a room has, the more it needs it */

void synth_fx_measure(double size, double before, double rate, fx_room *room)
{
  room->size = size;
  room->before = (int)(before * rate + 0.5);
  double first = 0.016 * sm_exp2(0.7 * sm_log2(size * (1 / 18.0)));
  if (first > SPREAD_MOST) first = SPREAD_MOST;
  const double longest = size / SOUND, shortest = SHORTEST * longest < SHORT_MOST ? SHORTEST : SHORT_MOST / longest;
  for (int s = 0; s < FX_STEPS; s++, first *= 0.5) {
    int order[FX_LINES];                                         /* (every line another sixteenth of the way, in no order) */
    for (int k = 0; k < FX_LINES; k++) {
      const int at = (int)((mod_dice((uint32_t)s + 71, (uint32_t)k) + 1) * 0.5 * (k + 1));
      order[k] = order[at > k ? k : at];
      order[at > k ? k : at] = k;
    }
    for (int k = 0; k < FX_LINES; k++)
      room->spread[s][k] = (int)((order[k] + 0.5 + 0.5 * mod_dice((uint32_t)s + 7, (uint32_t)k)) * (1.0 / FX_LINES) * first * rate);
  }
  for (int k = 0; k < FX_LINES; k++) {
    const double share = sm_exp2(sm_log2(shortest) * (1 - (k + 0.3 * mod_dice(3, (uint32_t)k)) * (1.0 / FX_LINES)));
    int n = (int)(share * longest * rate) | 1;
    if (n < GRID) n = GRID + k;
    room->length[k] = n;
  }
}

/* how far the pair j gets on its way to and fro in a SYNTH_GRID */
static uint64_t verb_pace(const synth_fx *f, int j)
{
  const double size = f->verb.room[0].size, faster = size * MOTION_MOST > 18 ? 18 / size : MOTION_MOST;
  return (uint64_t)(MOTION_HZ(j) * faster * (TURN_F / f->rate) * GRID);
}

static void verb_rest(fx_verb *v)
{
  v->life = asleep(&v->life);
  v->cut[0] = v->cut[1] = (fx_cut){ 0 };
  for (int k = 0; k < FX_LINES; k++) v->low[k] = 0;
}

static double nearer_by_ratio(double from, double to, double k, int at_once)
{
  if (at_once || from <= 0 || (to < from * 1.00001 && to > from * 0.99999)) return to;
  return from * sm_exp2(sm_log2(to / from) * k);
}

static int verb_look(synth_fx *f, const fx_goals *g, int at_once)
{
  fx_verb *v = &f->verb;
  const int rests = at_once || !v->life.awake;
  if (!mix_to(&v->dry, &v->wet, g->verb_mix, f->k_glide, at_once)) { verb_rest(v); return 0; }
  const double was_decay = v->decay, was_bright = v->bright;
  const int before = (int)(g->verb_before * f->rate + 0.5);
  int other = v->room[0].size != g->verb_size || v->room[0].before != before;
  if (v->fading && !rests) other = 0;                            /* (one after the other) */
  if (other) {
    v->room[1] = v->room[0];
    synth_fx_measure(g->verb_size, g->verb_before, f->rate, &v->room[0]);
    v->fading = fades(f);
  }
  if (rests) v->fading = 0;
  v->decay = nearer_by_ratio(v->decay, g->verb_decay, f->k_glide, rests);
  v->bright = nearer_by_ratio(v->bright, g->verb_damp > 0 && g->verb_damp < 0.45 * f->rate ? g->verb_damp : 0.45 * f->rate, f->k_glide, rests);
  const int moves = other || v->decay != was_decay || v->bright != was_bright;
  if (moves || v->moved) {                                       /* (once more after the last, to stand still there) */
    const int open = !(g->verb_damp > 0) && v->bright >= 0.4499 * f->rate;
    const double c = sm_sine((uint32_t)((v->bright / f->rate + 0.25) * 4294967296.0));    /* (the cosine) */
    double kept = 0;
    for (int k = 0; k < FX_LINES; k++) {
      const double gain = sm_exp2(-FALL_TURNS * v->room[0].length[k] / (f->rate * v->decay)), G = gain * gain;
      kept += G * (1.0 / FX_LINES);
      /* a one-pole that takes as much again as the line's own loss where the damping stands, so that all lines agree there
         on half the decay */
      const double b = 1 - G * c, a = 1 - G, p = open || a < 1e-9 ? 0 : (b - sm_root(b * b - a * a + 1e-300)) / a;
      go(&v->gain[k], gain, 1, rests);
      go(&v->damp[k], p, 1, rests);
    }
    /* As loud as the sound: how much of a steady sound's power is in the room after half a second. (After for ever, a long
       decay would leave a short note too quiet; after no time, it would drown a long one.) It is what comes in that is
       made so loud, so that what is in there stays as loud as it was when the room or its decay becomes another. */
    v->height = sm_root(0.5 * (1 - kept) / (1 - sm_exp2(-2 * FALL_TURNS * 0.5 / v->decay)));
  }
  v->moved = moves;
  go(&v->fill, v->height, f->k_glide, rests);
  cut_to(&f->verb_low, g->verb_low, f->k_glide, rests, f->rate, &f->verb_cut);
  v->motion = rests ? g->verb_motion : v->motion + (g->verb_motion - v->motion) * f->k_glide;
  if (v->motion < 1e-6 && g->verb_motion == 0) v->motion = 0;
  for (int j = 0; j < FX_LINES / 2; j++) {
    /* each pair of lines is turned to and fro by up to half a turn, each at its own slow rate */
    const uint64_t to = v->turn[j] + verb_pace(f, j);
    const double angle = 0.5 * v->motion * sm_sine((uint32_t)(to >> 8));
    go(&v->turn_c[j], sm_sine((uint32_t)(int64_t)((angle + 0.25) * 4294967296.0)), 1, rests);
    go(&v->turn_s[j], sm_sine((uint32_t)(int64_t)(angle * 4294967296.0)), 1, rests);
  }
  return 1;
}

/* Hadamard's matrix for sixteen lines, the power kept */
static void mixed(float x[FX_LINES][GRID], int n)
{
  for (int span = 1; span < FX_LINES; span *= 2)
    for (int k = 0; k < FX_LINES; k++) {
      if (k & span) continue;
      float *restrict a = x[k], *restrict b = x[k + span];
      const float half = span == 1 || span == 4 ? 0.5f : 1;      /* (four steps by root 2 each) */
      for (int i = 0; i < n; i++) { const float p = a[i], q = b[i]; a[i] = (p + q) * half; b[i] = (p - q) * half; }
    }
}

static void verb_run(synth_fx *f, float *x[2], const float *from[2], int n, int so_far, const float *pass)
{
  fx_verb *v = &f->verb;
  const fader w = fader_of(f, v->fading);
  const fx_room *room = &v->room[0], *was = &v->room[1];
  const int64_t at = v->life.at, known = v->life.known;
  float in[2][GRID], y[FX_LINES][GRID], z[FX_LINES][GRID];
  for (int c = 0; c < 2; c++) {
    put_in(&v->before[c], at, from[c], n);
    take_both(&v->before[c], at, known, room->before, was->before, v->fading, w, in[c], n, so_far);
    cut_run(&v->cut[c], &f->verb_cut, in[c], n);
    v->life.loud = loudest(v->life.loud, x[c], n);
    for (int i = 0; i < n; i++) in[c][i] *= ON(v->fill, i) * 0.35355339f;
  }
  for (int k = 0; k < FX_LINES; k++) for (int i = 0; i < n; i++) y[k][i] = in[k & 1][i];
  for (int s = 0; s < FX_STEPS; s++) {
    for (int k = 0; k < FX_LINES; k++) {
      put_in(&v->spread[s][k], at, y[k], n);
      take_both(&v->spread[s][k], at, known, room->spread[s][k], was->spread[s][k], v->fading, w, y[k], n, so_far);
      if (mod_dice((uint32_t)s + 31, (uint32_t)k) < 0) for (int i = 0; i < n; i++) y[k][i] = -y[k][i];
    }
    mixed(y, n);
  }
  for (int k = 0; k < FX_LINES; k++) take_both(&v->line[k], at, known, room->length[k], was->length[k], v->fading, w, z[k], n, so_far);
  /* (the damping, four lines side by side: each frame waits for the one before, so one line alone would leave most of the
     processor idle) */
  for (int k = 0; k < FX_LINES; k += 4) {
    double low[4], p[4], d[4];
    for (int j = 0; j < 4; j++) { low[j] = v->low[k + j]; p[j] = v->damp[k + j].now; d[j] = v->damp[k + j].d; }
    for (int i = 0; i < n; i++) for (int j = 0; j < 4; j++) {
      const double heard = z[k + j][i];
      low[j] = heard + (low[j] - heard) * (p[j] + d[j] * (so_far + i + 1));
      z[k + j][i] = (float)low[j];
    }
    for (int j = 0; j < 4; j++) {
      v->low[k + j] = low[j];
      for (int i = 0; i < n; i++) z[k + j][i] *= ON(v->gain[k + j], i);
    }
  }
  for (int j = 0; j < FX_LINES / 2; j++) {
    if (is(&v->turn_s[j], 0) && is(&v->turn_c[j], 1)) continue;
    for (int i = 0; i < n; i++) {
      const float c = ON(v->turn_c[j], i), s = ON(v->turn_s[j], i), p = z[2 * j][i], q = z[2 * j + 1][i];
      z[2 * j][i] = c * p - s * q;
      z[2 * j + 1][i] = s * p + c * q;
    }
  }
  mixed(z, n);
  float out[2][GRID] = { { 0 } };
  for (int k = 0; k < FX_LINES; k++) {
    /* (signs that are like no row of the matrix: with a row's, one line alone would be heard) */
    const int a = ((k & k >> 1) ^ (k >> 2 & k >> 3)) & 1, b = a ^ (((k >> 1) ^ (k >> 2)) & 1);
    for (int i = 0; i < n; i++) y[k][i] += z[k][i];
    for (int i = 0; i < n; i++) { out[0][i] += a ? -y[k][i] : y[k][i]; out[1][i] += b ? -y[k][i] : y[k][i]; }
    put_in(&v->line[k], at, y[k], n);
    v->life.loud = loudest(v->life.loud, y[k], n);
  }
  for (int c = 0; c < 2; c++) for (int i = 0; i < n; i++) x[c][i] = ON(v->dry, i) * x[c][i] + ON(v->wet, i) * pass[i] * out[c][i];
}

/* ---- all of them ---- */
void synth_fx_look(synth_fx *f, const fx_goals *g, int at_once)
{
  static int (*const LOOK[3])(synth_fx *, const fx_goals *, int) = { chorus_look, delay_look, verb_look };
  fx_life *const life[3] = { &f->chorus.life, &f->delay.life, &f->verb.life };
  for (int e = 0; e < 3; e++) {
    const int was = life[e]->on;
    life[e]->on = LOOK[e](f, g, at_once);
    if (at_once) life[e]->opening = 0; else if (life[e]->on && !was) life[e]->opening = OPEN;
  }
}

void synth_fx_run(synth_fx *f, float *left, float *right, int n, int so_far)
{
  static void (*const RUN[3])(synth_fx *, float *[2], const float *[2], int, int, const float *) = { chorus_run, delay_run, verb_run };
  fx_life *const life[3] = { &f->chorus.life, &f->delay.life, &f->verb.life };
  float *x[2] = { left, right }, pass[GRID];
  for (int i = 0; i < n; i++) pass[i] = f->leaving ? (float)(f->leaving * GRID - so_far - i - 1) * (1.0f / (LEAVE * GRID)) : 1;
  for (int e = 0; e < 3; e++) {
    fx_life *a = life[e];
    /* (one that sleeps wakes with the first frame that is not nothing) */
    if (!a->on || (!a->awake && nothing(left, right, n))) continue;
    a->awake = 1;
    float some[2][GRID];
    const float *in[2] = { left, right };
    for (int c = 0; a->opening && c < 2; c++) {
      for (int i = 0; i < n; i++) some[c][i] = x[c][i] * ((float)((OPEN - a->opening) * GRID + so_far + i + 1) * (1.0f / (OPEN * GRID)));
      in[c] = some[c];
    }
    RUN[e](f, x, in, n, so_far, pass);
    a->at += n;
    a->known += n;
  }
}

void synth_fx_arrive(synth_fx *f)
{
  fx_chorus *c = &f->chorus;
  fx_delay *d = &f->delay;
  fx_verb *v = &f->verb;
  there(&c->dry); there(&c->wet); there(&c->wide);
  for (int k = 0; k < FX_COPIES; k++) there(&c->copy[k]);
  c->turn += c->pace * GRID;
  there(&d->dry); there(&d->wet); there(&d->feedback); there(&d->pong); there(&d->k_low); there(&d->k_high);
  if (d->fading) d->fading--;
  there(&v->dry); there(&v->wet); there(&v->fill);
  for (int k = 0; k < FX_LINES; k++) { there(&v->gain[k]); there(&v->damp[k]); }
  for (int j = 0; j < FX_LINES / 2; j++) {
    there(&v->turn_c[j]); there(&v->turn_s[j]);
    v->turn[j] += verb_pace(f, j);
  }
  if (v->fading) v->fading--;
  if (c->life.opening) c->life.opening--;
  if (d->life.opening) d->life.opening--;
  if (v->life.opening) v->life.opening--;
  const int gone = f->leaving && !--f->leaving;
  if (gone) {
    /* a note struck meanwhile is sounding by now: it comes into each of them from nothing, and the chorus, which has let go of
       the sound itself too, begins as if its mix came from 0 */
    c->life.opening = d->life.opening = v->life.opening = OPEN;
    c->dry = (fx_line){ 1, 0 }; c->wet = (fx_line){ 0, 0 };
  }
  if (tires(&c->life, c->ring[0].size) || gone) chorus_rest(c);
  if (tires(&d->life, d->length) || gone) delay_rest(d);
  if (tires(&v->life, v->room[0].before + (int64_t)(2 * SPREAD_MOST * f->rate) + v->room[0].length[FX_LINES - 1]) || gone) verb_rest(v);
}

void synth_fx_leave(synth_fx *f) { if (!f->leaving) f->leaving = LEAVE; }
int synth_fx_rings(const synth_fx *f) { return f->chorus.life.awake || f->delay.life.awake || f->verb.life.awake; }

void synth_fx_silence(synth_fx *f)
{
  chorus_rest(&f->chorus);
  delay_rest(&f->delay);
  verb_rest(&f->verb);
  f->chorus.turn = 0;
  for (int j = 0; j < FX_LINES / 2; j++) f->verb.turn[j] = (uint64_t)j << 37;
  f->leaving = 0;
}

/* the reader: a sinc under Kaiser's window, 16 frames wide */
static double bessel(double x) { double s = 1, t = 1; for (int k = 1; k < 40; k++) { t *= x / (2 * k) * (x / (2 * k)); s += t; } return s; }
static void make_reader(synth_fx *f)
{
  const double beta = 6.5, pi = 3.14159265358979323846;
  for (int p = 0; p <= FX_PHASES; p++) {
    double h[FX_TAPS], sum = 0;
    for (int k = 0; k < FX_TAPS; k++) {
      const double x = k - (FX_TAPS / 2 - 1) - p / (double)FX_PHASES, u = x * (2.0 / FX_TAPS), in = 1 - u * u;
      const double sinc = x == 0 ? 1 : sm_sine((uint32_t)(int64_t)(x * 2147483648.0)) / (pi * x);
      sum += h[k] = in > 0 ? sinc * bessel(beta * sm_root(in)) : 0;
    }
    for (int k = 0; k < FX_TAPS; k++) f->reader[p][k] = (float)(h[k] / sum);
  }
}

int synth_fx_open(synth_fx *f, double rate)
{
  fx_ring *all[2 + 2 + 2 + FX_STEPS * FX_LINES + FX_LINES];
  int many = 0;
  size_t frames = 0;
  synth_fx to = *f;
  const int more = 2 * GRID + FX_TAPS;
#define RING(r, seconds) ((r)->size = (int)((seconds) * rate) + more, frames += (size_t)(r)->size, all[many++] = (r))
  for (int c = 0; c < 2; c++) {
    RING(&to.chorus.ring[c], CHORUS_NEAR + FX_COPIES * CHORUS_APART + 2 * CHORUS_WIDE);
    RING(&to.delay.ring[c], FX_ECHO_MOST);
    RING(&to.verb.before[c], BEFORE_MOST);
  }
  for (int s = 0; s < FX_STEPS; s++) for (int k = 0; k < FX_LINES; k++) RING(&to.verb.spread[s][k], SPREAD_MOST / (1 << s));
  for (int k = 0; k < FX_LINES; k++) RING(&to.verb.line[k], SIZE_MOST / SOUND * 1.02);
#undef RING
  to.memory = calloc(frames, sizeof *to.memory);
  if (!to.memory) return 0;
  float *at = to.memory;
  for (int i = 0; i < many; i++) { all[i]->x = at; at += all[i]->size; }
  free(f->memory);
  *f = to;
  f->rate = rate;
  f->k_glide = 1 - sm_exp2(-1.44269504088896 * GRID / (SMOOTH_FX_S * rate));
  f->k_slow = 1 - sm_exp2(-1.44269504088896 * GRID / (WANDER_S * rate));
  f->chorus_low = f->verb_low = -1;
  f->verb.room[0].size = 0;
  if (!f->reader[0][FX_TAPS / 2 - 1]) make_reader(f);
  synth_fx_silence(f);
  return 1;
}

void synth_fx_close(synth_fx *f) { free(f->memory); f->memory = 0; }
