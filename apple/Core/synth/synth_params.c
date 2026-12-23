/* synth_params.c - the table of parameters and what can be asked of it: ranges, knobs, values in words.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "synth_int.h"
#include "synth_math.h"

static const synth_param *at(int i) { return &TABLE[i < 0 ? 0 : i >= SYNTH_PARAMS ? SYNTH_PARAMS - 1 : i]; }

const synth_param *synth_param_at(int i) { return i >= 0 && i < SYNTH_PARAMS ? &TABLE[i] : 0; }

int synth_param_index(uint32_t id)
{
  int lo = 0, hi = SYNTH_PARAMS - 1;
  while (lo <= hi) {
    const int mid = (lo + hi) / 2;
    if (TABLE[mid].id == id) return mid;
    if (TABLE[mid].id < id) lo = mid + 1; else hi = mid - 1;
  }
  return -1;
}

int synth_param_find(const char *key)
{
  for (int i = 0; i < SYNTH_PARAMS; i++) if (!strcmp(TABLE[i].key, key)) return i;
  return -1;
}

float synth_param_fit(int i, float v)
{
  const synth_param *p = at(i);
  if (!sm_sane(v)) return p->start;
  if (v < p->min) v = p->min;
  if (v > p->max) v = p->max;
  if (p->kind != SYNTH_KIND_FLOAT) v = v < 0 ? -(float)(int)(-v + 0.5f) : (float)(int)(v + 0.5f);
  return v;
}

float synth_param_knob(int i, float v)
{
  const synth_param *p = at(i);
  v = synth_param_fit(i, v);
  if (p->curve == SYNTH_CURVE_EXP) return (float)(sm_log2((double)v / p->min) / sm_log2((double)p->max / p->min));
  return (float)(((double)v - p->min) / ((double)p->max - p->min));
}

float synth_param_turn(int i, float knob)
{
  const synth_param *p = at(i);
  if (!sm_sane(knob)) return p->start;
  const double k = knob < 0 ? 0 : knob > 1 ? 1 : knob;
  if (p->curve == SYNTH_CURVE_EXP) return synth_param_fit(i, (float)(p->min * sm_exp2(k * sm_log2((double)p->max / p->min))));
  return synth_param_fit(i, (float)(p->min + k * ((double)p->max - p->min)));
}

/* ---- a value in words (no printf: the core asks nothing of the system) ---- */
typedef struct { char *out; int cap, n; } words;
static void say(words *w, const char *t) { for (; *t; t++) { if (w->n + 1 < w->cap) w->out[w->n] = *t; w->n++; } }

static void say_number(words *w, double v, int decimals)
{
  static const int TEN[4] = { 1, 10, 100, 1000 };
  char digits[24];
  int n = 0;
  int64_t whole = (int64_t)((v < 0 ? -v : v) * TEN[decimals] + 0.5);
  if (v < 0 && whole) say(w, "-");
  for (int i = 0; i <= decimals || whole; i++) {
    if (i == decimals && decimals) digits[n++] = '.';
    digits[n++] = (char)('0' + whole % 10);
    whole /= 10;
  }
  while (n) { const char c[2] = { digits[--n], 0 }; say(w, c); }
}

int synth_param_text(int i, float v, char *out, int cap)
{
  const synth_param *p = at(i);
  words w = { out, cap, 0 };
  v = synth_param_fit(i, v);
  if (p->kind == SYNTH_KIND_ENUM) say(&w, p->choice[(int)v]);
  else if (p->min_text && v <= p->min) say(&w, p->min_text);
  else if (!strcmp(p->unit, "s")) {
    if (v < 0.00995f) { say_number(&w, v * 1000.0, 1); say(&w, " ms"); }
    else if (v < 0.9995f) { say_number(&w, v * 1000.0, 0); say(&w, " ms"); }
    else { say_number(&w, v, 2); say(&w, " s"); }
  } else {
    const int fine = !strcmp(p->unit, "dB") || !strcmp(p->unit, "ct") || !strcmp(p->unit, "oct") || !strcmp(p->unit, ":1");
    say_number(&w, v, p->kind != SYNTH_KIND_FLOAT ? 0 : fine ? 1 : strcmp(p->unit, "Hz") ? 0 : v < 9.995f ? 2 : v < 19.95f);
    if (p->unit[0] && p->unit[0] != ':') say(&w, " ");
    say(&w, p->unit);
  }
  if (cap > 0) out[w.n < cap ? w.n : cap - 1] = 0;
  return w.n;
}

/* ---- modulation: the two lists, and a depth ---- */
const synth_source *synth_source_at(int i) { return i >= 0 && i < SYNTH_SOURCES ? &SOURCES[i] : 0; }
const synth_target *synth_target_at(int i) { return i >= 0 && i < SYNTH_TARGETS ? &TARGETS[i] : 0; }

int synth_source_find(const char *key)
{
  for (int i = 1; i < SYNTH_SOURCES; i++) if (!strcmp(SOURCES[i].key, key)) return i;
  return 0;
}

int synth_target_find(const char *key)
{
  for (int i = 1; i < SYNTH_TARGETS; i++) if (!strcmp(TARGETS[i].key, key)) return i;
  return 0;
}

static float depth_fit(int to, float depth)
{
  if (!sm_sane(depth)) return 0;
  const float most = to > 0 && to < SYNTH_TARGETS ? TARGETS[to].most : 0;
  return !most ? depth : depth > most ? most : depth < -most ? -most : depth;
}

synth_route synth_route_fit(synth_route r)
{
  if (r.from < 0 || r.from >= SYNTH_SOURCES) r.from = SYNTH_FROM_NONE;
  if (r.by < 0 || r.by >= SYNTH_SOURCES) r.by = SYNTH_FROM_NONE;
  if (r.to < 0 || r.to >= SYNTH_TARGETS) r.to = SYNTH_TO_NONE;
  r.from_sides = r.from_sides == 2 ? 2 : 1;
  r.by_sides = r.by_sides == 2 ? 2 : 1;
  r.depth = depth_fit(r.to, r.depth);
  return r;
}

/* A depth's knob is a cube: ten cents of vibrato and four octaves are both set with a finger. */
float synth_depth_knob(int to, float depth)
{
  const float most = to > 0 && to < SYNTH_TARGETS ? TARGETS[to].most : 1;
  const double d = (double)depth_fit(to, depth) / most, k = d < 0 ? -d : d;
  if (k < 1e-9) return 0;
  const double at = sm_exp2(sm_log2(k) * (1 / 3.0));
  return (float)(d < 0 ? -at : at);
}

float synth_depth_turn(int to, float knob)
{
  const float most = to > 0 && to < SYNTH_TARGETS ? TARGETS[to].most : 1;
  if (!sm_sane(knob)) return 0;
  const double k = knob < -1 ? -1 : knob > 1 ? 1 : knob;
  return (float)(k * k * k * most);
}

int synth_depth_text(int to, float depth, char *out, int cap)
{
  words w = { out, cap, 0 };
  const char *unit = to > 0 && to < SYNTH_TARGETS ? TARGETS[to].unit : "";
  depth = depth_fit(to, depth);
  if (depth > 0) say(&w, "+");
  say_number(&w, depth, !strcmp(unit, "dB") || !strcmp(unit, "%") || !strcmp(unit, "ct") ? 1 : 2);
  if (unit[0]) { say(&w, " "); say(&w, unit); }
  if (cap > 0) out[w.n < cap ? w.n : cap - 1] = 0;
  return w.n;
}
