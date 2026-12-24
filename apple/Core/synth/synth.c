/* synth.c - SynthCore: notes, voices and time (include/synthcore.h says what it is for).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * What stands here for good is the frame: events that are heard on their own frame, parameters that any thread may
 * set, MPE's rules, stealing without a click. A voice plays two oscillators, the square an octave under the first and
 * noise (voice_tone) through a filter (voices_filtered, four voices at a time) under one envelope (voice_add). Up to 32
 * routes move nearly all of that, for each voice in its own way (sources, sums, lay; synth_mod.h says when). Behind the
 * voices stand the effects (effects; synth_fx.h), and behind those the master.
 *
 * Time. Whatever is looked at now and then (parameters, bends, the master's gain) is looked at every SYNTH_GRID frames
 * counted from the start, never at the borders of a host's buffer; whatever runs, runs frame by frame. So a render can
 * be cut anywhere and gives the same sound to the last bit. */
#include "synth_int.h"
#include "include/synth_table.h"
#include "synth_math.h"
#include <stdlib.h>

#define FADE_S 0.003            /* a stolen note's way out */
#define SMOOTH_S 0.010          /* a level or a width goes to a new value like a capacitor of this time */
#define VOICE_GAIN 0.25f        /* one voice at full strike, one oscillator: room for a chord */
#define TURN 8                  /* another type of filter takes over within so many SYNTH_GRIDs; */
#define FADES 24                /* a route comes and goes within so many */
#define ENDS 1e-5               /* an envelope at -100 dB is over */

/* ---- parameters ---------------------------------------------------------------------------------------------------- */
void synth_set(synth *s, uint32_t id, float v)
{
  const int i = synth_param_index(id);
  if (i < 0 || !sm_sane(v)) return;
  atomic_store(&s->set[i], synth_param_fit(i, v));
  atomic_fetch_add(&s->changes, 1);
}

float synth_get(const synth *s, uint32_t id)
{
  const int i = synth_param_index(id);
  return i < 0 ? 0 : atomic_load(&s->set[i]);
}

void synth_set_all(synth *s, const float *values)
{
  atomic_fetch_add(&s->laying, 1);
  atomic_fetch_add(&s->patches, 1);
  for (int i = 0; i < SYNTH_PARAMS; i++) if (sm_sane(values[i])) atomic_store(&s->set[i], synth_param_fit(i, values[i]));
  atomic_fetch_add(&s->changes, 1);
  atomic_fetch_sub(&s->laying, 1);
}

/* A route as anyone's side keeps it: one number, so that nobody ever finds half of it. */
#define WIRE_FROM(w) ((int)((w) & 255))
#define WIRE_BY(w) ((int)((w) >> 8 & 255))
#define WIRE_TO(w) ((int)((w) >> 16 & 255))
#define WIRE_FROM_TWO(w) ((int)((w) >> 24 & 1))
#define WIRE_BY_TWO(w) ((int)((w) >> 25 & 1))
static uint64_t wired(synth_route r)
{
  uint32_t depth;
  r = synth_route_fit(r);
  memcpy(&depth, &r.depth, sizeof depth);
  return (uint64_t)depth << 32 | (uint32_t)(r.from | r.by << 8 | r.to << 16 | (r.from_sides - 1) << 24 | (r.by_sides - 1) << 25);
}
static float depth_of(uint64_t wish) { const uint32_t u = (uint32_t)(wish >> 32); float v; memcpy(&v, &u, sizeof v); return v; }

void synth_route_set(synth *s, int place, synth_route r)
{
  if (place < 0 || place >= SYNTH_ROUTES) return;
  atomic_store(&s->route[place], wired(r));
  atomic_fetch_add(&s->changes, 1);
}

synth_route synth_route_get(const synth *s, int place)
{
  if (place < 0 || place >= SYNTH_ROUTES) return (synth_route){ .from_sides = 1, .by_sides = 1 };
  const uint64_t u = atomic_load(&s->route[place]);
  const uint32_t w = (uint32_t)u;
  return (synth_route){ WIRE_FROM(w), WIRE_BY(w), WIRE_TO(w), WIRE_FROM_TWO(w) + 1, WIRE_BY_TWO(w) + 1, depth_of(u) };
}

void synth_set_patch(synth *s, const float *values, const synth_route *routes)
{
  atomic_fetch_add(&s->laying, 1);
  atomic_fetch_add(&s->patches, 1);
  for (int i = 0; i < SYNTH_ROUTES; i++) atomic_store(&s->route[i], wired(routes[i]));
  for (int i = 0; i < SYNTH_PARAMS; i++) if (sm_sane(values[i])) atomic_store(&s->set[i], synth_param_fit(i, values[i]));
  atomic_fetch_add(&s->changes, 1);
  atomic_fetch_sub(&s->laying, 1);
}

static double k_of(double turns, double seconds, double rate) { return 1 - sm_exp2(-turns / (seconds * rate)); }
static env_set env_of(const synth *s, int attack, int decay, int sustain, int release)
{
  return (env_set){ ATTACK_TURNS / (s->p[attack] * s->rate), FALL_TURNS / (s->p[decay] * s->rate), FALL_TURNS / (s->p[release] * s->rate), s->p[sustain] * 0.01 };
}

static void work_out(synth *s)
{
  s->k_attack = k_of(ATTACK_TURNS, s->p[I_AMP_ATTACK], s->vrate);
  s->k_decay = k_of(FALL_TURNS, s->p[I_AMP_DECAY], s->vrate);
  s->k_release = k_of(FALL_TURNS, s->p[I_AMP_RELEASE], s->vrate);
  s->sustain = s->p[I_AMP_SUSTAIN] * 0.01;
  s->amp = env_of(s, I_AMP_ATTACK, I_AMP_DECAY, I_AMP_SUSTAIN, I_AMP_RELEASE);
  s->env2 = env_of(s, I_ENV2_ATTACK, I_ENV2_DECAY, I_ENV2_SUSTAIN, I_ENV2_RELEASE);
  s->ratio[OSC1] = sm_exp2((s->p[I_OSC1_SEMIS] + s->p[I_OSC1_FINE] * 0.01) / 12);
  s->ratio[OSC2] = sm_exp2((s->p[I_OSC2_SEMIS] + s->p[I_OSC2_FINE] * 0.01) / 12);
}

/* The audio thread takes what was set since it last looked: everything, or (a patch is being written this moment)
   nothing yet, and it looks again a grid later. */
static void take(synth *s)
{
  const uint32_t changes = atomic_load(&s->changes);
  if (changes == s->seen) return;
  const uint32_t patches = atomic_load(&s->patches);
  if (atomic_load(&s->laying)) return;
  float p[SYNTH_PARAMS];
  uint64_t wish[SYNTH_ROUTES];
  for (int i = 0; i < SYNTH_PARAMS; i++) p[i] = atomic_load(&s->set[i]);
  for (int i = 0; i < SYNTH_ROUTES; i++) wish[i] = atomic_load(&s->route[i]);
  if (atomic_load(&s->patches) != patches) return;
  memcpy(s->p, p, sizeof p);
  memcpy(s->wish, wish, sizeof wish);
  s->still = 0;
  s->seen = changes;
  work_out(s);
}

/* A wave of a person's own that was given (any thread, synth_table_give) becomes the one that is played, in 5 ms, or at once if
   nobody hears it. Whoever gave it frees the one before when it is used no more: so what will be read is said first, and only
   then looked at whether it is still the one given; if not, whoever gave another may have freed it before it was said. */
#define OWN_S 0.005
static int own_turns(double rate) { return (int)(OWN_S * rate / SYNTH_GRID + 1); }
static void own_waves(synth *s, int at_once)
{
  const wave *none = &s->waves->w[SYNTH_OSC1_SHAPE_OWN - WAVE_FIRST];
  for (int k = 0; k < 2; k++) {
    if (at_once) s->own_turns[k] = 0;
    if (s->own_turns[k] > 0 && --s->own_turns[k] > 0) continue;
    const synth_table *was = atomic_load(&s->taken[k]), *t = atomic_load(&s->given[k]);
    if (t == was) { atomic_store(&s->leaves[k], 0); continue; }
    atomic_store(&s->leaves[k], was);
    for (const synth_table *now;; t = now) {
      atomic_store(&s->taken[k], t);
      if ((now = atomic_load(&s->given[k])) == t) break;
    }
    s->left[k] = s->own[k];
    s->own[k] = t ? &t->w : none;
    s->own_turns[k] = at_once ? 0 : own_turns(s->rate);
    if (at_once) atomic_store(&s->leaves[k], 0);
  }
}
void synth_table_give(synth *s, int osc, const synth_table *t) { if (osc == 1 || osc == 2) atomic_store(&s->given[osc - 1], t); }
int synth_table_used(const synth *s, const synth_table *t)
{
  for (int k = 0; k < 2; k++) if (atomic_load(&s->given[k]) == t || atomic_load(&s->taken[k]) == t || atomic_load(&s->leaves[k]) == t) return 1;
  return 0;
}

/* the wave, of those that are kept as forms, that oscillator k plays */
static const wave *stored(const synth *s, int k, int shape) { return shape == SYNTH_OSC1_SHAPE_OWN ? s->own[k] : &s->waves->w[shape - WAVE_FIRST]; }

/* the audio thread sets one itself: a host's automation, a controller that names its bend range */
static void put(synth *s, int i, float v)
{
  s->p[i] = synth_param_fit(i, v);
  s->still = 0;
  atomic_store(&s->set[i], s->p[i]);
}

/* A silence somebody asked for comes before whatever is played next: every function of the audio thread that leaves
   something behind starts with this. (A host resets, and its next note may stand on the very next frame.) */
static void silence(synth *s);
static void forget(synth *s);
static void obey(synth *s) { if (atomic_load(&s->hush) && atomic_exchange(&s->hush, 0)) { forget(s); silence(s); } }

/* A channel is a hand's (four bits) and its own number. The one that speaks for the notes of ch: the hand's first with
   MPE, itself without. */
static int keyboard(const synth *s, int ch) { return s->fingers[ch >> 4] ? ch & ~15 : ch; }
static int one_finger(const synth *s, int ch) { return s->fingers[ch >> 4] && (ch & 15); }
static int is_channel(int ch) { return ch >= 0 && ch < CHANNELS; }

void synth_ramp(synth *s, uint32_t id, float v, int32_t frames)
{
  const int i = synth_param_index(id);
  if (i < 0 || !sm_sane(v)) return;
  obey(s);
  take(s);
  ramp *r = &s->ramps[i];
  if (r->on) { r->on = 0; s->ramping--; }
  if (frames <= 0) { put(s, i, v); work_out(s); return; }
  *r = (ramp){ s->p[i], synth_param_fit(i, v), atomic_load(&s->set[i]), s->clock, frames, 1 };
  s->ramping++;
}

/* A ramp's next value, unless a patch or a knob has set the parameter since its last one: the newest wins, and the ramp
   is over (take() brings what was set). */
static void ramp_on(synth *s, int i, float v)
{
  ramp *r = &s->ramps[i];
  float was = r->now;
  v = synth_param_fit(i, v);
  s->still = 0;
  if (atomic_compare_exchange_strong(&s->set[i], &was, v)) { s->p[i] = r->now = v; return; }
  r->on = 0;
  s->ramping--;
}

static void run_ramps(synth *s)
{
  for (int i = 0; i < SYNTH_PARAMS; i++) {
    ramp *r = &s->ramps[i];
    if (!r->on) continue;
    const int64_t gone = s->clock - r->start;
    if (gone < r->frames) { ramp_on(s, i, r->from + (r->to - r->from) * (float)((double)gone / r->frames)); continue; }
    ramp_on(s, i, r->to);
    if (r->on) { r->on = 0; s->ramping--; }
  }
  work_out(s);
}

/* ---- modulation: the routes, for all voices ------------------------------------------------------------------------ */
#define BIT(i) (1u << (i))
#define LFO_RATES (BIT(SYNTH_TO_LFO1_RATE) | BIT(SYNTH_TO_LFO2_RATE))
/* what stands in s->g for all voices as long as no route is on it */
static const int GLIDE_OF[SYNTH_TARGETS] = {
  [SYNTH_TO_OSC1_WIDTH] = G_WIDTH1, [SYNTH_TO_OSC1_LEVEL] = G_OSC1, [SYNTH_TO_OSC2_WIDTH] = G_WIDTH2, [SYNTH_TO_OSC2_LEVEL] = G_OSC2,
  [SYNTH_TO_OSC1_MORPH] = G_MORPH1, [SYNTH_TO_OSC2_MORPH] = G_MORPH2, [SYNTH_TO_OSC1_SPREAD] = G_SPREAD1, [SYNTH_TO_OSC2_SPREAD] = G_SPREAD2,
  [SYNTH_TO_SUB_LEVEL] = G_SUB, [SYNTH_TO_NOISE_LEVEL] = G_NOISE, [SYNTH_TO_FILTER1_RESONANCE] = G_RESONANCE, [SYNTH_TO_FILTER1_DRIVE] = G_DRIVE };

static void seat(const synth *s, place *p, uint64_t wish)
{
  const uint32_t w = (uint32_t)wish;
  *p = (place){ .wire = w, .from = WIRE_FROM(w), .by = WIRE_BY(w), .to = WIRE_FROM(w) ? WIRE_TO(w) : SYNTH_TO_NONE,
                .from_two = WIRE_FROM_TWO(w), .by_two = WIRE_BY_TWO(w) };
  p->depth = depth_of(wish) * s->scale[p->to];
}

/* a source that is the same for every voice (an LFO: if its clock is) */
static uint32_t common(const synth *s, int stray)
{
  uint32_t b = BIT(SYNTH_FROM_NONE) | BIT(SYNTH_FROM_MACRO1) | BIT(SYNTH_FROM_MACRO2) | BIT(SYNTH_FROM_MACRO3) | BIT(SYNTH_FROM_MACRO4);
  if (!s->plain) b |= BIT(SYNTH_FROM_WHEEL);
  if (s->p[I_LFO1_START] == SYNTH_LFO1_START_FREE && !(stray & 1)) b |= BIT(SYNTH_FROM_LFO1);
  if (s->p[I_LFO2_START] == SYNTH_LFO2_START_FREE && !(stray & 2)) b |= BIT(SYNTH_FROM_LFO2);
  return b;
}

/* The places, a SYNTH_GRID on (at_once: as they are asked for, because nobody hears it). */
static void places_on(synth *s, int at_once)
{
  s->busy = s->listen = 0;
  for (int i = 0; i < SYNTH_ROUTES; i++) {
    place *p = &s->places[i];
    const uint64_t wish = s->wish[i];
    const int before = p->fade;
    if (at_once) { if (p->wire != (uint32_t)wish || p->fade != FADES) seat(s, p, wish); p->depth = depth_of(wish) * s->scale[p->to]; p->fade = FADES; }
    else if (p->wire != (uint32_t)wish && p->fade > 0) p->fade--;
    else {
      if (p->wire != (uint32_t)wish) seat(s, p, wish);
      const double way = depth_of(wish) * s->scale[p->to] - p->depth;
      if (way < 1e-6 && way > -1e-6) p->depth += way; else p->depth += way * s->k_glide;
      if (p->fade < FADES) p->fade++;
    }
    if (!p->to) { p->fade = 0; continue; }
    p->deep = p->depth * p->fade * (1.0 / FADES);
    if (before || p->fade) { s->busy |= BIT(p->to); s->listen |= BIT(p->from) | BIT(p->by); }
  }
  /* (an LFO that is Free keeps to the common clock unless its rate hangs on something that is each voice's own; two looks,
     as one LFO may move the other) */
  s->stray = 0;
  for (int k = 0; k < 2 && s->busy & LFO_RATES; k++) {
    const uint32_t all = common(s, s->stray);
    for (int i = 0; i < SYNTH_ROUTES; i++) {
      const place *p = &s->places[i];
      if (p->to < SYNTH_TO_LFO1_RATE || !(BIT(p->to) & LFO_RATES)) continue;
      if (!(BIT(p->from) & all) || !(BIT(p->by) & all)) s->stray |= 1 << (p->to - SYNTH_TO_LFO1_RATE);
    }
  }
}

/* What each source is: one-sided, two-sided. */
typedef double readings[SYNTH_SOURCES][2];
static void read_one(double x[2], double v) { x[0] = v; x[1] = 2 * v - 1; }
static void read_two(double x[2], double v) { x[0] = 0.5 * v + 0.5; x[1] = v; }
static void read_lfo(const synth *s, double x[2], int k, uint64_t at, uint32_t seed, double fade)
{
  const glide *g = &s->g[G_PHASE1 + k];
  read_two(x, lfo_wave((int)s->p[k ? I_LFO2_SHAPE : I_LFO1_SHAPE], at + (uint64_t)((g->now + g->d * SYNTH_GRID) * LFO_TURN), seed));
  x[0] *= fade; x[1] *= fade;
}
/* the one all voices share, when a SYNTH_GRID begins and when it ends; one that leaps is still heard where it was */
#define LEAP_S 0.05
static int leaps(const synth *s) { return (int)(LEAP_S * s->rate / SYNTH_GRID + 1); }
static void read_clock(const synth *s, double x[2], int k, int ends, double fade)
{
  const uint64_t at = s->clocks[k] + (ends ? s->pace[k] * SYNTH_GRID : 0);
  read_lfo(s, x, k, at, (uint32_t)k + 1, fade);
  if (s->leap[k] <= ends) return;
  const double was = (double)(s->leap[k] - ends) / leaps(s);
  double y[2];
  read_lfo(s, y, k, at + s->behind[k], (uint32_t)k + 1, fade);
  for (int i = 0; i < 2; i++) x[i] += (y[i] - x[i]) * was;
}
static void read_macros(const synth *s, readings x)
{
  x[SYNTH_FROM_NONE][0] = x[SYNTH_FROM_NONE][1] = 1;            /* (a route "by" nothing) */
  for (int k = 0; k < 4; k++) { const glide *g = &s->g[G_MACRO1 + k]; read_one(x[SYNTH_FROM_MACRO1 + k], g->now + g->d * SYNTH_GRID); }
}

static void sums(const synth *s, readings x, double sum[SYNTH_TARGETS])
{
  memset(sum, 0, SYNTH_TARGETS * sizeof *sum);
  for (int i = 0; s->busy && i < SYNTH_ROUTES; i++) {
    const place *p = &s->places[i];
    if (p->to) sum[p->to] += p->deep * x[p->from][p->from_two] * x[p->by][p->by_two];
  }
}

static double within(const synth *s, int t, double v) { return v < s->low[t] ? s->low[t] : v > s->high[t] ? s->high[t] : v; }

/* how many beats an LFO in time takes for a turn; 0: it is not in time */
static double lfo_beats(const synth *s, int k)
{
  static const double WHOLES[] = { 0, 8, 4, 2, 1, 3 / 4.0, 1 / 2.0, 1 / 3.0, 3 / 8.0, 1 / 4.0, 1 / 6.0, 3 / 16.0, 1 / 8.0, 1 / 12.0, 3 / 32.0, 1 / 16.0, 1 / 24.0, 1 / 32.0 };
  return 4 * WHOLES[(int)s->p[k ? I_LFO2_NOTE : I_LFO1_NOTE]];
}
/* how far a frame takes an LFO, whose rate the routes move by so many octaves */
static uint64_t pace(const synth *s, int k, double octaves)
{
  const double beats = lfo_beats(s, k), hz = beats > 0 ? atomic_load(&s->bpm) / (60 * beats) : s->p[k ? I_LFO2_RATE : I_LFO1_RATE];
  return (uint64_t)((octaves == 0 ? hz : within(s, SYNTH_TO_LFO1_RATE + k, hz * sm_exp2(octaves))) * (LFO_TURN / s->rate) + 0.5);
}

static int in_beats(const synth *s, int k) { return lfo_beats(s, k) > 0 && s->p[k ? I_LFO2_START : I_LFO1_START] == SYNTH_LFO1_START_FREE; }

/* An LFO's common clock leaps, in a fade (at_once: nobody hears it). */
static void leap(synth *s, int k, uint64_t there, int at_once)
{
  s->behind[k] = s->clocks[k] - there;
  s->leap[k] = at_once ? 0 : leaps(s);
  s->clocks[k] = there;
}

static double nearer(double from, double to, double k) { const double way = to - from; return way < 1e-6 && way > -1e-6 ? to : from + way * k; }

/* An LFO that is Free and in time stands where the host's song does, as long as nothing moves its rate: so its Steps are the
   same each time the song comes by. What a tempo that climbs puts between the two is made good on the way, and a leap of the
   song's, to its beginning say, in a fade. */
static void with_the_song(synth *s, int k, int at_once)
{
  const double beats = lfo_beats(s, k);
  const uint64_t there = (uint64_t)(int64_t)(s->beats * (LFO_TURN / beats));
  const int64_t off = (int64_t)(there - s->clocks[k]), close = (int64_t)(LFO_TURN / 256);
  if (off < close && off > -close) { s->pace[k] += (uint64_t)(int64_t)((double)off * (1 / 8.0 / SYNTH_GRID)); return; }
  if (at_once || !s->leap[k]) leap(s, k, there, at_once);        /* (one leap after the other) */
}

/* how fast the common clocks go in this SYNTH_GRID */
static void set_clocks(synth *s, int at_once)
{
  double sum[2] = { 0, 0 };
  if (s->busy & LFO_RATES) {
    const uint32_t all = common(s, s->stray);
    readings x = { { 0 } };
    read_macros(s, x);
    read_one(x[SYNTH_FROM_WHEEL], s->wheel);
    for (int k = 0; k < 2; k++) read_clock(s, x[SYNTH_FROM_LFO1 + k], k, 0, 1);
    for (int i = 0; i < SYNTH_ROUTES; i++) {
      const place *p = &s->places[i];
      if (p->to && BIT(p->to) & LFO_RATES && BIT(p->from) & all && BIT(p->by) & all)
        sum[p->to - SYNTH_TO_LFO1_RATE] += p->deep * x[p->from][p->from_two] * x[p->by][p->by_two];
    }
  }
  for (int k = 0; k < 2; k++) {
    s->pace[k] = pace(s, k, sum[k]);
    if (s->plays && in_beats(s, k) && sum[k] == 0 && !(s->stray >> k & 1)) with_the_song(s, k, at_once);
  }
}

/* ---- unison (synth_many.h) ----------------------------------------------------------------------------------------- */
/* the power of one of so many copies, left and right: together that of one alone, on both sides */
static void sides_of_copy(const synth *s, int k, int many, int i, double loud[2])
{
  const double pan = many > 1 ? MANY_PAN[many][i] * s->p[k ? I_OSC2_APART : I_OSC1_APART] * 0.01 : 0;
  loud[0] = (1 - pan) / many;
  loud[1] = (1 + pan) / many;
}

/* once a SYNTH_GRID: how loud each copy is, and where it lies. One more comes from nothing, one that is not asked for any
   more goes there; smoothed twice, for a copy that sets off at full speed can be heard to do so. */
static void gather(synth *s, int at_once)
{
  for (int k = 0; k < 2; k++) {
    unison *u = &s->many[k];
    const int many = (int)s->p[k ? I_OSC2_UNISON : I_OSC1_UNISON];
    if (many == 1 && u->alone) continue;
    u->many = many; u->wide = 0;
    u->alone = many == 1;
    for (int i = 0; i < COPIES; i++) {
      double loud[2] = { 0, 0 };
      if (i < many) {
        sides_of_copy(s, k, many, i, loud);
        for (int c = 0; c < 2; c++) loud[c] = loud[c] > 0 ? many == 1 ? 1 : sm_root(loud[c]) : 0;
        u->off[i] = at_once ? MANY_OFF[many][i] : nearer(u->off[i], MANY_OFF[many][i], s->k_glide);
      }
      for (int c = 0; c < 2; c++) {
        glide *g = &u->g[i][c];
        double *way = &u->way[i][c];
        *way = at_once ? loud[c] : nearer(*way, loud[c], s->k_glide);
        *g = at_once ? (glide){ loud[c], 0 } : (glide){ g->now, (nearer(g->now, *way, s->k_glide) - g->now) / SYNTH_GRID };
        if ((g->now != 0 || g->d != 0 || *way != 0) && i >= u->many) u->many = i + 1;
      }
      const glide *g = u->g[i];
      if (g[0].now != g[1].now || g[0].d != g[1].d) u->wide = 1;
      if (i ? u->many > 1 : g[0].now != 1 || g[1].now != 1 || g[0].d != 0 || g[1].d != 0 || u->off[0] != 0) u->alone = 0;
    }
  }
}

/* ---- a voice ------------------------------------------------------------------------------------------------------- */
static float finger_bend(const synth *s, int ch) { return one_finger(s, ch) ? s->ch[ch].bend * s->p[I_PLAY_BEND_NOTE] : 0; }

/* how far the note is bent, by its finger and by the keyboard, in semitones */
static double own_bend(const synth *s, const voice *v) { return v->state == V_HELD ? finger_bend(s, v->ch) : v->own; }
static double bend_of(const synth *s, const voice *v)
{
  const float all = s->ch[keyboard(s, v->ch)].bend * s->p[I_PLAY_BEND_ALL];
  return own_bend(s, v) + all;
}

/* How far a glide is from its key at a moment, in semitones. It goes as a charge does, quick at first, as every envelope
   here, and is there when its time is over, however far it was. */
static double slides(const voice *v, int64_t when)
{
  if (v->far == 0) return 0;
  const double u = (double)(when - v->since) / v->over;
  return u >= 1 ? 0 : v->far * (sm_exp2(-4 * u) - 1 / 16.0) * (16 / 15.0);
}

/* what the note's own pitch turns by, a sample of the voice */
static double turns_of(const synth *s, const voice *v)
{
  return 440 * sm_exp2((v->key - 69 + bend_of(s, v) + v->slid + v->sum[SYNTH_TO_VOICE_PITCH]) / 12) / s->vrate;
}

/* what the filter's cutoff comes to for this voice when this SYNTH_GRID is over. A cutoff that follows the keys stands
   where the knob says at middle C, and it follows the finger's bend too. */
static double cutoff_of(const synth *s, const voice *v, double turns)
{
  const glide *c = &s->g[G_CUTOFF], *k = &s->g[G_KEYS];
  const double keys = k->now + k->d * SYNTH_GRID;
  double octave = c->now + c->d * SYNTH_GRID;
  if (keys > 0) octave += keys * sm_log2(turns * s->vrate * (1 / 261.6255653005986));
  const double hz = within(s, SYNTH_TO_FILTER1_CUTOFF, sm_exp2(octave + v->sum[SYNTH_TO_FILTER1_CUTOFF]));
  return filt_tan(hz > s->vrate * 0.25 ? 0.25 : hz / s->vrate);
}

/* A line that is at `from` now, a frames into this SYNTH_GRID, and at `to` when it is over (its beginning is where it
   would have been had it begun with the grid). */
static glide way(double from, double to, int a) { const double d = (to - from) / (SYNTH_GRID - a); return (glide){ from - d * a, d }; }
static osc_line line(const synth *s, double from, double to, int a)
{
  const double d = (to - from) / ((SYNTH_GRID - a) * s->over);
  return (osc_line){ from - d * (a * s->over), d };
}

/* how a filter of that type is set from here to the end of this SYNTH_GRID */
static filt_set set_of(const synth *s, int type, const glide *r, const glide *d, int a)
{
  const int at[2] = { a, SYNTH_GRID }, ladder = type == SYNTH_FILTER1_TYPE_LOW_24;
  double far[2], drive[2];
  for (int e = 0; e < 2; e++) { far[e] = filt_far(r->now + r->d * at[e]); drive[e] = sm_exp2(d->now + d->d * at[e]); }
  return (filt_set){ .k = ladder ? line(s, filt_ladder(far[0]), filt_ladder(far[1]), a) : line(s, filt_damp(far[0]), filt_damp(far[1]), a),
    .in = line(s, drive[0] / FILT_CEIL, drive[1] / FILT_CEIL, a), .out = line(s, filt_tame(drive[0]), filt_tame(drive[1]), a) };
}

#define FILT_ROUTED (BIT(SYNTH_TO_FILTER1_RESONANCE) | BIT(SYNTH_TO_FILTER1_DRIVE))
#define SIDE_ROUTED (BIT(SYNTH_TO_VOICE_LEVEL) | BIT(SYNTH_TO_VOICE_PAN))
/* where a target stands for this voice: on a line of its own while a route is on it, else on the one for all */
static const glide *stands(const synth *s, const voice *v, int target)
{
  return s->busy & BIT(target) ? &v->m[target] : &s->g[GLIDE_OF[target]];
}

/* the voice's filter as it begins */
static filt rested(const synth *s, const voice *v, uint32_t dice)
{
  const osc_line *k = s->busy & FILT_ROUTED ? &v->fs[0].k : &s->f[0].k;
  return filt_rest(s->type, k->from + k->d * (SYNTH_GRID * s->over), dice);
}

/* how far out of tune the outermost copies of the voice's oscillator are when this SYNTH_GRID is over, in octaves */
static double spread_of(const synth *s, const voice *v, int k)
{
  const glide *all = &s->g[G_SPREAD1 + k];
  const int t = k ? SYNTH_TO_OSC2_SPREAD : SYNTH_TO_OSC1_SPREAD;
  return within(s, t, all->now + all->d * SYNTH_GRID + v->sum[t]) * (1 / 1200.0);
}

/* Where the voice's oscillators, the heights of their sines and the cutoff are to stand at the end of this SYNTH_GRID; a:
   frames into it. At once: they stand there now. */
static void tune(const synth *s, voice *v, int a, int at_once)
{
  const double turns = turns_of(s, v), n = (SYNTH_GRID - a) * s->over, gone = a * s->over;
  for (int k = 0; k < OSCS; k++) {
    const double sum = v->sum[k == OSC2 ? SYNTH_TO_OSC2_PITCH : SYNTH_TO_OSC1_PITCH];
    double all = turns * (k == SUB ? s->ratio[OSC1] : s->ratio[k]);
    if (sum != 0) all *= sm_exp2(sum / 12);
    double to = all > 0.49 ? 0.49 : all;
    if (k == SUB) {
      to *= 0.5;
      if (at_once) v->sub.step = to;
      v->sub.dstep = (to - v->sub.step) / n;
      continue;
    }
    const double octave = sm_log2(to * s->vrate);
    if (at_once) v->octave[k] = octave;
    v->doctave[k] = (octave - v->octave[k]) / n;
    v->octave[k] -= v->doctave[k] * gone;
    const unison *u = &s->many[k];
    const double spread = u->alone ? 0 : spread_of(s, v, k);
    for (int i = 0; i < u->many; i++) {
      copy *o = &v->o[k][i];
      const int comes = i >= v->copies[k];
      const double off = u->off[i] * spread;
      to = off != 0 ? all * sm_exp2(off) : all;
      if (to > 0.49) to = 0.49;
      const double high = 1 / osc_tilt(to);
      if (comes) { o->o.shape = (int)s->p[k ? I_OSC2_SHAPE : I_OSC1_SHAPE]; memset(o->o.e, 0, sizeof o->o.e); }
      if (at_once || comes) { o->o.step = to; o->sine = high; o->off = off; }
      o->o.dstep = (to - o->o.step) / n;
      o->dsine = (high - o->sine) / n;
      o->sine -= o->dsine * gone;
      o->doff = (off - o->off) / n;
      o->off -= o->doff * gone;
    }
    v->copies[k] = u->many;
  }
  const double g = cutoff_of(s, v, turns);
  if (at_once) v->g = g;
  v->dg = (g - v->g) / n;
  v->g -= v->dg * gone;
}

/* the voice's own level on both sides: the pan at equal power, and nothing is louder in the middle than it is with no pan */
static void sides_of(const synth *s, const voice *v, double to[2])
{
  const double level = within(s, SYNTH_TO_VOICE_LEVEL, 1 + v->sum[SYNTH_TO_VOICE_LEVEL]), pan = within(s, SYNTH_TO_VOICE_PAN, v->sum[SYNTH_TO_VOICE_PAN]);
  to[0] = to[1] = level;
  if (pan == 0) return;
  to[0] *= 1.41421356237309504880 * sm_sine((uint32_t)((1 - pan) * 536870912.0));
  to[1] *= 1.41421356237309504880 * sm_sine((uint32_t)((1 + pan) * 536870912.0));
}

/* the targets that routes are on, as tune does it for the pitches and the cutoff */
static void draw(const synth *s, voice *v, int a, int at_once)
{
  if (!s->busy) return;
  const uint32_t newly = s->busy & ~s->was_busy;
  for (int t = 1; t < SYNTH_TARGETS; t++) {
    if (!GLIDE_OF[t] || !(s->busy & BIT(t))) continue;
    const glide *all = &s->g[GLIDE_OF[t]];
    const double to = within(s, t, all->now + all->d * SYNTH_GRID + v->sum[t]);
    v->m[t] = at_once ? (glide){ to, 0 } : way(newly & BIT(t) && !v->fresh ? all->now : v->m[t].now, to, a);
  }
  if (s->busy & SIDE_ROUTED) {
    double to[2];
    sides_of(s, v, to);
    for (int c = 0; c < 2; c++)
      v->side[c] = at_once ? (glide){ to[c], 0 } : way(s->was_busy & SIDE_ROUTED || v->fresh ? v->side[c].now : 1, to[c], a);
  }
}
static void draw_filter(const synth *s, voice *v, int a)
{
  if (!(s->busy & FILT_ROUTED)) return;
  const glide *r = stands(s, v, SYNTH_TO_FILTER1_RESONANCE), *d = stands(s, v, SYNTH_TO_FILTER1_DRIVE);
  v->fs[0] = set_of(s, s->type, r, d, a);
  if (s->turning) v->fs[1] = set_of(s, s->was, r, d, a);
}

/* What the hand does to this note at this moment: its finger's own until it is lifted, and the keyboard's. */
static void hand(const synth *s, const voice *v, double to[TOUCHES])
{
  const int finger = one_finger(s, v->ch), held = v->state == V_HELD;
  const channel *own = &s->ch[v->ch], *all = &s->ch[keyboard(s, v->ch)];
  const double of_finger = finger ? (held ? own->press : v->own_press) : 0, press = of_finger > v->key_press ? of_finger : v->key_press, slide = !finger ? all->slide : held ? own->slide : v->own_slide;
  const double bend = bend_of(s, v) * (1 / 12.0);
  to[T_PRESS] = press > all->press ? press : all->press;
  to[T_SLIDE] = slide;
  to[T_SLIDE_2] = mod_middle(slide);
  to[T_LIFT] = v->lift < 0 ? 0 : v->lift;
  to[T_LIFT_2] = v->lift < 0 ? 0 : mod_middle(v->lift);
  to[T_BEND] = bend < -1 ? -1 : bend > 1 ? 1 : bend;
  to[T_WHEEL] = all->wheel;
}

/* while one key hands the voice to the next: what those two do not share goes over in a line */
#define HANDED (BIT(SYNTH_FROM_STRIKE) | BIT(SYNTH_FROM_KEY) | BIT(SYNTH_FROM_DICE) | BIT(SYNTH_FROM_LFO1) | BIT(SYNTH_FROM_LFO2))
#define HAND_S 0.005
static int hands_over(const synth *s) { return (int)(HAND_S * s->rate / SYNTH_GRID + 1); }
static double before(const synth *s, const voice *v) { return (double)v->handing / hands_over(s); }

static void sources(const synth *s, const voice *v, readings x)
{
  read_macros(s, x);
  read_one(x[SYNTH_FROM_AMP], v->amp);
  read_one(x[SYNTH_FROM_ENV2], v->e2.y);
  read_one(x[SYNTH_FROM_STRIKE], v->strike);
  read_one(x[SYNTH_FROM_PRESS], v->touch[T_PRESS]);
  read_one(x[SYNTH_FROM_WHEEL], v->touch[T_WHEEL]);
  read_two(x[SYNTH_FROM_BEND], v->touch[T_BEND]);
  x[SYNTH_FROM_LIFT][0] = v->touch[T_LIFT]; x[SYNTH_FROM_LIFT][1] = v->touch[T_LIFT_2];
  x[SYNTH_FROM_SLIDE][0] = v->touch[T_SLIDE]; x[SYNTH_FROM_SLIDE][1] = v->touch[T_SLIDE_2];
  const int key = v->key - 60;                                 /* (five octaves each way) */
  read_two(x[SYNTH_FROM_KEY], key > 60 ? 1 : key * (1 / 60.0));
  read_two(x[SYNTH_FROM_DICE], mod_dice(v->born, 0x51CE));
  for (int k = 0; k < 2; k++) {
    if (!(s->listen & BIT(SYNTH_FROM_LFO1 + k))) { x[SYNTH_FROM_LFO1 + k][0] = x[SYNTH_FROM_LFO1 + k][1] = 0; continue; }
    const float over = s->p[k ? I_LFO2_FADE : I_LFO1_FADE];
    double fade = 1;
    if (over > TABLE[I_LFO1_FADE].min) { fade = (double)v->age / (over * s->rate); if (fade > 1) fade = 1; }
    const int free = s->p[k ? I_LFO2_START : I_LFO1_START] == SYNTH_LFO1_START_FREE;
    if (free && v->lfo[k] == s->clocks[k] + s->pace[k] * SYNTH_GRID) read_clock(s, x[SYNTH_FROM_LFO1 + k], k, 1, fade);
    else read_lfo(s, x[SYNTH_FROM_LFO1 + k], k, v->lfo[k], free ? (uint32_t)k + 1 : v->born * 2 + (uint32_t)k + 3, fade);
  }
  for (int i = 0; v->handing && i < SYNTH_SOURCES; i++)
    if (v->handed & BIT(i)) for (int c = 0; c < 2; c++) x[i][c] += (v->was[i][c] - x[i][c]) * before(s, v);
}

/* A note as it begins: all stands where its first moment says. */
static void begin(synth *s, voice *v)
{
  readings x;
  for (int k = 0; k < 2; k++)
    v->lfo[k] = s->p[k ? I_LFO2_START : I_LFO1_START] == SYNTH_LFO1_START_FREE ? s->clocks[k] + s->pace[k] * (uint64_t)s->at : 0;
  v->slid = slides(v, s->clock);
  hand(s, v, v->touch);
  if (s->busy) sources(s, v, x);
  sums(s, x, v->sum);
  tune(s, v, s->at, 1);
  draw(s, v, s->at, 1);
  draw_filter(s, v, s->at);
  v->f[0][0] = v->f[0][1] = rested(s, v, v->dice);
}

/* The voice's lines from here to the end of this SYNTH_GRID. */
static void lay(synth *s, voice *v)
{
  if (v->fresh && s->busy) begin(s, v);           /* (what came on its own frame, after it, is where it begins) */
  if (!v->wide && (s->many[OSC1].wide || s->many[OSC2].wide)) {
    v->wide = 1;
    memcpy(v->tone[1], v->tone[0], sizeof v->tone[0]);
    v->f[0][1] = v->f[0][0]; v->f[1][1] = v->f[1][0];
  }
  const int a = v->fresh ? s->at : 0, left = SYNTH_GRID - a;
  if (v->state == V_LEFT) {                       /* (one fading out keeps its pitch and all the rest) */
    for (int k = 0; k < 2; k++) for (int i = 0; i < v->copies[k]; i++) v->o[k][i].o.dstep = v->o[k][i].dsine = v->o[k][i].doff = 0;
    v->sub.dstep = v->doctave[OSC1] = v->doctave[OSC2] = v->dg = 0;
    const uint32_t newly = s->busy & ~s->was_busy;
    for (int t = 1; t < SYNTH_TARGETS; t++) if (GLIDE_OF[t]) v->m[t] = (glide){ newly & BIT(t) && !v->fresh ? s->g[GLIDE_OF[t]].now : v->m[t].now, 0 };
    for (int c = 0; c < 2; c++) v->side[c] = (glide){ s->was_busy & SIDE_ROUTED || v->fresh ? v->side[c].now : 1, 0 };
    draw_filter(s, v, a);
    v->fresh = 0;
    return;
  }
  v->slid = slides(v, s->clock + left);
  if (v->slid == 0) v->far = 0;
  if (v->born == s->born - 1) s->went = v->key + own_bend(s, v) + v->slid;
  if (v->handing) {
    const double at = v->level + (v->was_level - v->level) * before(s, v);
    v->handing--;
    v->loud = way(at, v->level + (v->was_level - v->level) * before(s, v), 0);
  } else v->loud = (glide){ v->level, 0 };
  env amp = { v->y, v->stage };
  env_on(&amp, &s->amp, left);
  v->amp = amp.y;
  env_on(&v->e2, &s->env2, left);
  v->age += left;
  for (int k = 0; k < 2; k++) {
    const int free = s->p[k ? I_LFO2_START : I_LFO1_START] == SYNTH_LFO1_START_FREE;
    if (free && !((s->stray | v->strayed) >> k & 1)) { v->lfo[k] = s->clocks[k] + s->pace[k] * SYNTH_GRID; continue; }
    if (free) v->strayed |= 1 << k;
    v->lfo[k] += pace(s, k, v->sum[SYNTH_TO_LFO1_RATE + k]) * (uint64_t)left;
  }
  double to[TOUCHES];
  hand(s, v, to);
  for (int i = 0; i < TOUCHES; i++) v->touch[i] = nearer(v->touch[i], to[i], s->k_glide);
  readings x;
  if (s->busy) sources(s, v, x);
  sums(s, x, v->sum);
  tune(s, v, a, 0);
  draw(s, v, a, 0);
  draw_filter(s, v, a);
  v->fresh = 0;
}

static void let_go(synth *s, voice *v, int kept)
{
  if (v->state == V_HELD) {
    v->own = finger_bend(s, v->ch);
    v->own_press = s->ch[v->ch].press;
    v->own_slide = s->ch[v->ch].slide;
    if (v->lift < 0) v->lift = 64 / 127.0f;       /* (what MIDI says of a key let go by one that cannot tell how) */
  }
  v->state = kept ? V_KEPT : V_FREED;
  if (!kept) v->stage = v->e2.stage = E_RELEASE;
}

/* (a foot is nobody's hand: with MPE the pedal of any keyboard keeps the notes of all) */
static int pedal(const synth *s, int ch)
{
  if (!s->fingers[ch >> 4]) return s->ch[ch].pedal;
  for (int h = 0; h < SYNTH_HANDS; h++) if (s->fingers[h] && s->ch[16 * h].pedal) return 1;
  return 0;
}

/* the voice that is missed least: one let go before one the pedal keeps, before one that is held; of those let go the
   quietest, of the others the oldest */
static voice *least(synth *s)
{
  voice *best = 0;
  for (int i = 0; i < VOICES; i++) {
    voice *v = &s->v[i];
    if (v->state == V_NONE || v->state == V_LEFT) continue;
    if (!best || v->state > best->state ||
        (v->state == best->state && (v->state == V_FREED ? v->y * v->level < best->y * best->level : v->born - best->born > 0x80000000u)))
      best = v;
  }
  return best;
}

static voice *room(synth *s)
{
  int playing = 0;
  for (int i = 0; i < VOICES; i++) playing += s->v[i].state != V_NONE && s->v[i].state != V_LEFT;
  for (; playing >= (int)s->p[I_PLAY_VOICES]; playing--) {
    least(s)->state = V_LEFT;
  }
  voice *out = 0;
  for (int i = 0; i < VOICES; i++) {
    if (s->v[i].state == V_NONE) return &s->v[i];
    if (s->v[i].state == V_LEFT && (!out || s->v[i].fade < out->fade)) out = &s->v[i];
  }
  atomic_fetch_add(&s->s_cut, 1);                 /* (more notes stolen at once than can fade: the one nearest its end) */
  return out;
}

static float strike_curve(int curve, float x)
{
  switch (curve) {
  case SYNTH_PLAY_STRIKE_CURVE_SOFT: return 1 - (1 - x) * (1 - x);
  case SYNTH_PLAY_STRIKE_CURVE_HARD: return x * x;
  case SYNTH_PLAY_STRIKE_CURVE_FIXED: return 1;
  default: return x;
  }
}

/* Where in their turn the copies of a new note begin: one alone at the start of it, several where many_begin says; and those
   that somebody may ask for while it sounds, anywhere. */
static void phases(const synth *s, voice *v)
{
  for (int k = 0; k < 2; k++) {
    const int many = (int)s->p[k ? I_OSC2_UNISON : I_OSC1_UNISON];
    uint32_t x = v->dice ^ (k ? 0x5BD1E995u : 0x2545F491u), note = 0;
    for (int i = 0; i < COPIES; i++) {
      x += !x; x ^= x << 13; x ^= x >> 17; x ^= x << 5;
      if (!i) note = x;
      const uint32_t at = many == 1 && !i ? 0 : i < many ? many_begin(note, many, i) : x;     /* (one that joins later comes in anywhere) */
      v->o[k][i].o.at = at * (1 / 4294967296.0);
    }
  }
}

/* ---- one key after another ----------------------------------------------------------------------------------------- */
/* The keys that are down, whatever sounds: with one note at a time the one before comes back when the last is lifted. */
static void lifted(synth *s, int ch, int key)
{
  int left = 0;
  for (int i = 0; i < s->holds; i++) if (s->held[i].ch != ch || s->held[i].key != key) s->held[left++] = s->held[i];
  s->holds = left;
}
static void struck_key(synth *s, int ch, int key, float strike)
{
  lifted(s, ch, key);
  if (s->holds == HOLDS) lifted(s, s->held[0].ch, s->held[0].key);
  s->held[s->holds++] = (hold){ ch, key, strike, 0 };
}
/* all of a channel, of a hand (its first channel) with MPE; of every hand with fingers, if that is asked for */
static void lifted_all(synth *s, int ch, int every)
{
  int left = 0;
  for (int i = 0; i < s->holds; i++) {
    const hold h = s->held[i];
    if (h.ch != ch && keyboard(s, h.ch) != ch && !(every && s->fingers[h.ch >> 4])) s->held[left++] = h;
  }
  s->holds = left;
}

static int going(const voice *v) { return v->state != V_NONE && v->state != V_LEFT; }
static int one_at_a_time(const synth *s) { return s->p[I_PLAY_NOTES] != SYNTH_PLAY_NOTES_MANY; }

/* where the note struck last is at this moment, or was when it ended: from there the next one glides */
static double where(const synth *s)
{
  for (int i = 0; i < VOICES; i++) {
    const voice *v = &s->v[i];
    if (going(v) && v->born == s->born - 1) return v->key + own_bend(s, v) + slides(v, s->clock);
  }
  return s->went;
}

/* Is a note held that the next one is tied to? (Not one struck a moment ago: the two are a chord, and nobody means its
   second key to come sliding from its first.) */
#define CHORD_S 0.025
static int overlaps(const synth *s)
{
  for (int i = 0; i < VOICES; i++)
    if ((s->v[i].state == V_HELD || s->v[i].state == V_KEPT) && (double)(s->clock - s->v[i].came) >= CHORD_S * s->rate) return 1;
  return 0;
}

/* the voice's key is set: it begins at `from`, or on it */
static void set_off(synth *s, voice *v, double from, int tied)
{
  const int glides = s->p[I_PLAY_GLIDE] > TABLE[I_PLAY_GLIDE].min && s->has_gone && (tied || s->p[I_PLAY_GLIDES] == SYNTH_PLAY_GLIDES_EVERY_NOTE);
  v->far = glides ? from - (v->key + own_bend(s, v)) : 0;
  v->over = s->p[I_PLAY_GLIDE] * s->rate;
  v->since = s->clock;
  s->went = v->key + own_bend(s, v) + v->far;
  s->has_gone = 1;
}

static void strikes(const synth *s, voice *v, float strike)
{
  const float c = strike_curve((int)s->p[I_PLAY_STRIKE_CURVE], strike), much = s->p[I_AMP_STRIKE] * 0.01f;
  v->strike = c;
  v->level = VOICE_GAIN * (1 - much + much * c * c);          /* (squared: 40 dB for ten times the strike, General MIDI's way) */
}

/* A voice that sounds goes on with another key: its waves and its filter run on, and its envelopes too, or (anew) they rise
   again from where they are. The hand may do this at any frame; what follows from it begins with the next SYNTH_GRID. */
static void take_over(synth *s, voice *v, hold h, double from, int tied, int anew)
{
  if (s->busy) {
    readings x;
    sources(s, v, x);
    v->handed = (v->handing ? v->handed : 0) | BIT(SYNTH_FROM_KEY) | (anew ? HANDED : 0);
    memcpy(v->was, x, sizeof v->was);
  } else v->handed = 0;
  v->was_level = v->level + (v->handing ? (v->was_level - v->level) * before(s, v) : 0);
  if (!v->handing) v->loud = (glide){ v->level, 0 };
  v->handing = hands_over(s);
  if (v->state == V_FREED) v->came = s->clock;       /* (no key held it: what is held begins here) */
  v->state = V_HELD; v->ch = h.ch; v->key = h.key; v->key_press = h.press; v->lift = -1;
  if (anew) {
    v->born = s->born++;
    v->age = 0;
    v->stage = v->e2.stage = E_ATTACK;
    v->strayed = 0;
    for (int k = 0; k < 2; k++)
      v->lfo[k] = s->p[k ? I_LFO2_START : I_LFO1_START] == SYNTH_LFO1_START_FREE ? s->clocks[k] + (s->at ? s->pace[k] * SYNTH_GRID : 0) : 0;
    strikes(s, v, h.strike);
  }
  set_off(s, v, from, tied);
}

/* A key is lifted, or the pedal that kept its note. With one note at a time the key struck before it that is still down has its
   turn again. */
static void release(synth *s, voice *v, int kept)
{
  int others = 0;
  for (int i = 0; i < VOICES; i++) others += &s->v[i] != v && s->v[i].state == V_HELD;     /* (a chord from before there was one note at a time) */
  if (kept || !one_at_a_time(s) || !s->holds || others) { let_go(s, v, kept); return; }
  take_over(s, v, s->held[s->holds - 1], where(s), 1, s->p[I_PLAY_NOTES] == SYNTH_PLAY_NOTES_ONE);
}

static float unit(float v, float lo) { return !sm_sane(v) ? 0 : v < lo ? lo : v > 1 ? 1 : v; }

static int quiet(const synth *s);
static int empty(const synth *s) { for (int i = 0; i < VOICES; i++) if (s->v[i].state != V_NONE) return 0; return 1; }
/* Where no song runs, the beat is the player's: an LFO that would stand where the song does counts from the first note
   after a silence. */
static void first_beat(synth *s)
{
  if (s->plays || !empty(s)) return;
  for (int k = 0; k < 2; k++) if (in_beats(s, k)) leap(s, k, 0 - s->pace[k] * (uint64_t)s->at, quiet(s));
}

void synth_note_on(synth *s, int ch, int key, float strike)
{
  if (!is_channel(ch) || key < 0 || key > 127) return;
  obey(s);
  take(s);
  const hold h = { ch, key, unit(strike, 0), 0 };
  const double from = where(s);
  const int tied = overlaps(s);
  struck_key(s, ch, key, h.strike);
  atomic_fetch_add(&s->s_notes, 1);
  if (one_at_a_time(s)) {
    voice *one = 0;
    for (int i = 0; i < VOICES; i++) if (going(&s->v[i]) && (!one || one->born - s->v[i].born > 0x80000000u)) one = &s->v[i];
    for (int i = 0; i < VOICES; i++) if (going(&s->v[i]) && &s->v[i] != one) s->v[i].state = V_LEFT;
    const int runs_on = one && s->p[I_PLAY_NOTES] == SYNTH_PLAY_NOTES_TIED && one->state != V_FREED;
    if (one && !one->fresh && (runs_on || one->y > 0)) { take_over(s, one, h, from, tied, !runs_on); return; }
    if (one) one->state = V_NONE;                 /* (nobody has heard it, or does any more) */
  }
  /* The same key again: the note before it is let go, with the pedal down too, or a key repeated under the pedal would
     pile up and push the pedal's chord out. With MPE the next strike of a key comes on another channel: there it is the
     note the pedal keeps, if no finger had bent it elsewhere. */
  for (int i = 0; i < VOICES; i++) {
    voice *v = &s->v[i];
    if ((v->state != V_HELD && v->state != V_KEPT) || v->key != key) continue;
    if (v->ch == ch || (s->fingers[ch >> 4] && s->fingers[v->ch >> 4] && v->state == V_KEPT && v->own > -0.5f && v->own < 0.5f)) let_go(s, v, 0);
  }
  first_beat(s);
  voice *v = room(s);
  *v = (voice){ .state = V_HELD, .ch = ch, .key = key, .stage = E_ATTACK, .born = s->born++, .fade = 1, .fresh = 1, .lift = -1, .e2.stage = E_ATTACK };
  v->came = s->clock;
  strikes(s, v, h.strike);
  set_off(s, v, from, tied);
  v->sub.shape = SYNTH_OSC1_SHAPE_PULSE;
  v->dice = v->born * 0x9E3779B1u + 0x7F4A7C15u;
  if (!v->dice) v->dice = 1;
  phases(s, v);
  begin(s, v);
}

void synth_note_off(synth *s, int ch, int key, float lift)
{
  lifted(s, ch, key);
  for (int i = 0; i < VOICES; i++) {
    voice *v = &s->v[i];
    if (v->state != V_HELD || v->ch != ch || v->key != key) continue;
    v->lift = unit(lift, 0);
    release(s, v, pedal(s, ch));
    break;
  }
}

/* what oscillator k of the voice is told of in this SYNTH_GRID */
#define SYNC_MOST 14.1357092861044      /* Sync's saw runs no faster than 18 kHz (its logarithm): beyond that nobody hears it go up */
static osc_lines lines_of(const synth *s, const voice *v, int k, const copy *o, int shape)
{
  static const int WIDTH[2] = { SYNTH_TO_OSC1_WIDTH, SYNTH_TO_OSC2_WIDTH }, MORPH[2] = { SYNTH_TO_OSC1_MORPH, SYNTH_TO_OSC2_MORPH };
  const double per = 1.0 / s->over;
  const glide *w = stands(s, v, WIDTH[k]);
  osc_lines l = { .width = { w->now, w->d * per }, .sine = { o->sine, o->dsine }, .ratio = { 1, 0 }, .octave = { v->octave[k] + o->off, v->doctave[k] + o->doff } };
  const glide *m = stands(s, v, MORPH[k]);
  l.far = (osc_line){ m->now, m->d * per };
  if (shape == SYNTH_OSC1_SHAPE_SYNC || o->o.shape == SYNTH_OSC1_SHAPE_SYNC) {
    double at[2];
    for (int e = 0; e < 2; e++) {
      const double room = SYNC_MOST - (l.octave.from + l.octave.d * (e * SYNTH_GRID * s->over)), to = 4 * (m->now + m->d * (e * SYNTH_GRID)), up = to < room ? to : room;
      at[e] = sm_exp2(up > 0 ? up : 0);
    }
    l.ratio = (osc_line){ at[0], (at[1] - at[0]) / (SYNTH_GRID * s->over) };
  }
  if (shape >= WAVE_FIRST && stored(s, k, shape)->stepped) l.octave.from += s->low_rate;
  return l;
}

/* The voice's tone, its next n samples, left and right (one for both while it is not wide). so_far: samples of the voice into
   this SYNTH_GRID. out: as it is heard without a filter; clean: as a filter gets it (synth_filt.h). Either may be null. */
#define MOST (SYNTH_GRID * OVER)
_Static_assert(MOST <= WAVE_MOST, "a stretch of a stored wave");
static void voice_tone(const synth *s, voice *v, float *const out[2], float *const clean[2], int n, int so_far)
{
  static const int LEVEL[OSCS] = { SYNTH_TO_OSC1_LEVEL, SYNTH_TO_OSC2_LEVEL, SYNTH_TO_SUB_LEVEL };
  const int shape[OSCS] = { (int)s->p[I_OSC1_SHAPE], (int)s->p[I_OSC2_SHAPE], SYNTH_OSC1_SHAPE_PULSE }, sides = v->wide ? 2 : 1;
  const double per = 1.0 / s->over;
  float tone[2][MOST + 2 * CLEAN_LAG], *t[2];
  for (int c = 0; c < sides; c++) {
    memcpy(tone[c], v->tone[c], sizeof v->tone[c]);
    t[c] = tone[c] + 2 * CLEAN_LAG;
    memset(t[c], 0, (size_t)n * sizeof(float));
  }
  for (int k = 0; k < OSCS; k++) {
    const glide *g = stands(s, v, LEVEL[k]);
    const int turns = k < SUB && shape[k] == SYNTH_OSC1_SHAPE_OWN ? s->own_turns[k] : 0;
    const wave_turn over = { turns ? s->left[k] : 0, { turns * s->own_step, -s->own_step / (SYNTH_GRID * s->over) } };
    const unison *u = k == SUB || s->many[k].alone ? 0 : &s->many[k];
    const int many = u ? v->copies[k] : 1;
    for (int j = 0; j < many; j++) {
      osc *o = k == SUB ? &v->sub : &v->o[k][j].o;
      const glide *w = u ? u->g[j] : 0;
      if ((g->now == 0 && g->d == 0) || (w && w[0].now == 0 && w[0].d == 0 && w[1].now == 0 && w[1].d == 0)) { osc_rest(o, shape[k], n); continue; }
      float e[MOST + OSC_CARRY] = { 0 };
      memcpy(e, o->e, sizeof o->e);
      const osc_lines l = k == SUB ? (osc_lines){ .width = { 0.5, 0 } } : lines_of(s, v, k, &v->o[k][j], shape[k]);
      if (shape[k] >= WAVE_FIRST) wave_run(o, stored(s, k, shape[k]), shape[k], e, n, so_far, &l, turns ? &over : 0);
      else osc_run(o, shape[k], e, n, so_far, &l);
      for (int c = 0; c < sides; c++) {
        if (!w) for (int i = 0; i < n; i++) t[c][i] += e[i] * (float)(g->now + g->d * per * (so_far + i + 1));
        else if (g->d == 0 && w[c].d == 0) { const float same = (float)(g->now * w[c].now); for (int i = 0; i < n; i++) t[c][i] += e[i] * same; }
        else for (int i = 0; i < n; i++) {
          const double at = per * (so_far + i + 1);
          t[c][i] += e[i] * (float)((g->now + g->d * at) * (w[c].now + w[c].d * at));
        }
      }
    }
  }
  for (int c = 0; c < sides; c++) {
    const float *x = t[c];
    if (out[c]) for (int i = 0; i < n; i++)
      out[c][i] = (float)TILT2 * (x[i - 4] + x[i]) + (float)TILT1 * (x[i - 3] + x[i - 1]) + (float)TILT0 * x[i - 2];
    if (clean[c]) {
      const float *mid = x - CLEAN_LAG;
      for (int i = 0; i < n; i++) clean[c][i] = CLEAN[0] * mid[i];
      for (int k = 1; k <= CLEAN_LAG; k++) for (int i = 0; i < n; i++) clean[c][i] += CLEAN[k] * (mid[i - k] + mid[i + k]);
    }
    memcpy(v->tone[c], tone[c] + n, sizeof v->tone[c]);
  }
  const glide *g = stands(s, v, SYNTH_TO_NOISE_LEVEL);
  if (g->now == 0 && g->d == 0) return;
  for (int i = 0; i < n; i++) {
    uint32_t x = v->dice;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    v->dice = x;
    const float y = (float)(int32_t)x * (1 / 2147483648.0f) * (float)(g->now + g->d * per * (so_far + i + 1));
    for (int c = 0; c < sides; c++) { if (out[c]) out[c][i] += y; if (clean[c]) clean[c][i] += y; }
  }
}

/* Up to four tones through their filters, a wide voice's left and right one after the other; while another type takes over,
   through both. at: whose each is; side: and which */
static void voices_filtered(const synth *s, voice *const v[], const int side[], int many, float x[][MOST], int n, int so_far)
{
  const int off = s->type == SYNTH_FILTER1_TYPE_OFF, was_off = s->was == SYNTH_FILTER1_TYPE_OFF, none = !s->turning && off;
  float clean[FILT_LANES][MOST], old[FILT_LANES][MOST];
  const float *in[FILT_LANES];
  float *now[FILT_LANES], *was[FILT_LANES];
  filt *f[2][FILT_LANES];
  const filt_set *set[2][FILT_LANES];
  osc_line g[FILT_LANES];
  for (int k = 0; k < many; k++) {
    if (!side[k]) {
      float *as_is[2] = { 0, 0 }, *for_filter[2] = { 0, 0 };
      for (int c = 0; c < (v[k]->wide ? 2 : 1); c++) {
        as_is[c] = none ? x[k + c] : !s->turning ? 0 : off ? x[k + c] : was_off ? old[k + c] : 0;
        for_filter[c] = none ? 0 : clean[k + c];
      }
      voice_tone(s, v[k], as_is, for_filter, n, so_far);
    }
    in[k] = clean[k]; now[k] = x[k]; was[k] = old[k];
    for (int i = 0; i < 2; i++) { f[i][k] = &v[k]->f[i][side[k]]; set[i][k] = s->busy & FILT_ROUTED ? &v[k]->fs[i] : &s->f[i]; }
    g[k] = (osc_line){ v[k]->g, v[k]->dg };
  }
  if (!off) filt_run(f[0], many, s->type, in, now, n, so_far, g, set[0], s->k_still);
  if (!s->turning) return;
  if (!was_off) filt_run(f[1], many, s->was, in, was, n, so_far, g, set[1], s->k_still);
  const int whole = TURN * SYNTH_GRID * s->over, gone = whole - s->turning * SYNTH_GRID * s->over + so_far + 1;
  for (int k = 0; k < many; k++) for (int i = 0; i < n; i++) x[k][i] = old[k][i] + (x[k][i] - old[k][i]) * ((float)(gone + i) / (float)whole);
}

/* one voice's next n samples, left and right, under its envelope: added to mix, whose second half is for the right side when
   any voice has one of its own (sides: 2) */
static void voice_add(const synth *s, voice *v, const float *const x[2], float mix[2][MOST], int sides, int n, int so_far)
{
  const int moved = (s->busy & SIDE_ROUTED) != 0, handed = v->handing || v->loud.d != 0;
  const double per = 1.0 / s->over;
  const double ka = s->k_attack, kd = s->k_decay, kr = s->k_release, sustain = s->sustain;
  for (int i = 0; i < n; i++) {
    if (v->stage == E_ATTACK) {
      v->y += (AIM - v->y) * ka;
      if (v->y >= 1) { v->y = 1; v->stage = E_DECAY; }
    } else if (v->stage == E_DECAY) {
      v->y += (sustain - v->y) * kd;
      if (v->y < 1e-9) v->y = 0;
    } else {
      v->y -= v->y * kr;
      if (v->y < ENDS) { v->state = V_NONE; return; }
    }
    if (v->state == V_LEFT) {
      v->fade -= s->fade_step;
      if (v->fade <= 0) { v->state = V_NONE; return; }
    }
    for (int c = 0; c < sides; c++) {
      const float y = x[c][i] * (float)v->y * (handed ? (float)(v->loud.now + v->loud.d * per * (so_far + i + 1)) : v->level) * v->fade;
      mix[c][i] += moved ? y * (float)(v->side[c].now + v->side[c].d * per * (so_far + i + 1)) : y;
    }
  }
}

/* ---- fingers and controllers --------------------------------------------------------------------------------------- */
void synth_bend(synth *s, int ch, float v) { obey(s); if (is_channel(ch)) s->ch[ch].bend = unit(v, -1); }
void synth_press(synth *s, int ch, float v) { obey(s); if (is_channel(ch)) s->ch[ch].press = unit(v, 0); }
void synth_slide(synth *s, int ch, float v) { obey(s); if (is_channel(ch)) s->ch[ch].slide = unit(v, 0); }

/* A key that says for itself how hard it is held (key -1: all of the channel's). It is its note's until it is lifted, and
   kept for one that waits for its turn. */
static void press_key(synth *s, int ch, int key, float v)
{
  for (int i = 0; i < s->holds; i++) if (s->held[i].ch == ch && (s->held[i].key == key || key < 0)) s->held[i].press = v;
  for (int i = 0; i < VOICES; i++) if (s->v[i].state == V_HELD && s->v[i].ch == ch && (s->v[i].key == key || key < 0)) s->v[i].key_press = v;
}
void synth_key_press(synth *s, int ch, int key, float v) { obey(s); if (is_channel(ch) && key >= 0 && key < 128) press_key(s, ch, key, unit(v, 0)); }

static void clear_channel(channel *c) { *c = (channel){ .slide = 64 / 127.0f, .rpn_msb = 127, .rpn_lsb = 127 }; }

static void set_pedal(synth *s, int ch, int down)
{
  s->ch[ch].pedal = down;
  if (pedal(s, ch)) return;
  for (int i = 0; i < VOICES; i++)
    if (s->v[i].state == V_KEPT && (s->v[i].ch == ch || (s->fingers[ch >> 4] && s->fingers[s->v[i].ch >> 4]))) release(s, &s->v[i], 0);
}

/* There is one wheel on the screen, and a player who turns one means the sound: with MPE every hand has it where it was
   turned to last. */
static void set_wheel(synth *s, float to)
{
  s->wheel_to = to;
  for (int h = 0; h < SYNTH_HANDS; h++) if (s->fingers[h]) s->ch[16 * h].wheel = to;
}

/* the registered parameters a controller sends when it is plugged in: 0 the bend range, 6 which channels are fingers */
static void rpn(synth *s, int ch, int v)
{
  const channel *c = &s->ch[ch];
  const int hand = ch >> 4, own = ch & 15;
  if (c->rpn_msb != 0) return;
  if (c->rpn_lsb == 0) {
    if (s->fingers[hand] && own > s->fingers[hand]) return;    /* (another zone's range: the fingers here keep theirs) */
    take(s);
    put(s, one_finger(s, ch) ? I_PLAY_BEND_NOTE : I_PLAY_BEND_ALL, (float)v);
  } else if (c->rpn_lsb == 6 && own == 15) {
    /* (an upper zone: its notes are fingers like the others here, but its first channel, the last there is, is none) */
    if (v > 0 && s->fingers[hand] == 15) s->fingers[hand] = 14;
  } else if (c->rpn_lsb == 6 && own == 0) {
    take(s);
    for (int i = 0; i < 16; i++) lifted_all(s, ch + i, 0);
    for (int i = 0; i < VOICES; i++) if (s->v[i].state != V_NONE && s->v[i].ch >> 4 == hand) s->v[i].state = V_LEFT;
    set_pedal(s, ch, 0);
    s->plain += !v - !s->fingers[hand];
    s->still = 0;
    s->fingers[hand] = v < 15 ? v : 15;
    for (int i = 0; i < 16; i++) clear_channel(&s->ch[ch + i]);
    set_wheel(s, 0);
    put(s, I_PLAY_BEND_NOTE, 48);
    put(s, I_PLAY_BEND_ALL, 2);
  }
}

void synth_control(synth *s, int ch, int cc, int v)
{
  if (!is_channel(ch)) return;
  obey(s);
  const int fingers = s->fingers[ch >> 4], zone = !one_finger(s, ch);   /* (MPE: the pedal and "all sound off" on a finger's channel are nobody's) */
  switch (cc) {
  case 1:
    if (!fingers) s->ch[ch].wheel = (float)v * (1 / 127.0f);
    else if (zone) set_wheel(s, (float)v * (1 / 127.0f));
    break;
  case 6: rpn(s, ch, v); break;
  case 64: if (zone) set_pedal(s, ch, v >= 64); break;
  case 74: synth_slide(s, ch, (float)v * (1 / 127.0f)); break;
  case 100: s->ch[ch].rpn_lsb = v; break;
  case 101: s->ch[ch].rpn_msb = v; break;
  case 98: case 99: s->ch[ch].rpn_msb = s->ch[ch].rpn_lsb = 127; break;       /* (what follows is for a parameter not registered) */
  case 120:
    if (!zone) break;
    lifted_all(s, ch, fingers);
    for (int i = 0; i < VOICES; i++) {
      voice *n = &s->v[i];
      if (n->state != V_NONE && (n->ch == ch || (fingers && s->fingers[n->ch >> 4]))) n->state = V_LEFT;
    }
    synth_fx_leave(&s->fx);
    break;
  case 121:
    if (zone) set_pedal(s, ch, 0);
    clear_channel(&s->ch[ch]);
    press_key(s, ch, -1, 0);
    if (!fingers || !zone) break;
    for (int i = 1; i < 16; i++) { clear_channel(&s->ch[ch + i]); press_key(s, ch + i, -1, 0); }
    set_wheel(s, 0);
    break;
  case 123:
    lifted_all(s, ch, 0);
    for (int i = 0; i < VOICES; i++)
      if (s->v[i].state == V_HELD && (s->v[i].ch == ch || keyboard(s, s->v[i].ch) == ch)) release(s, &s->v[i], pedal(s, ch));
    break;
  default: break;
  }
}

/* A hand is somebody else's from now on: what it held goes, and it begins as every hand does. (The wheel is all hands'.) */
static void hand_over(synth *s, int hand)
{
  obey(s);
  const int ch = 16 * hand;
  for (int i = 0; i < 16; i++) lifted_all(s, ch + i, 0);
  if (s->fingers[hand]) set_pedal(s, ch, 0); else { s->plain--; s->still = 0; }
  for (int i = 0; i < VOICES; i++) if ((s->v[i].state == V_HELD || s->v[i].state == V_KEPT) && s->v[i].ch >> 4 == hand) release(s, &s->v[i], 0);
  s->fingers[hand] = 15;
  for (int i = 0; i < 16; i++) clear_channel(&s->ch[ch + i]);
  s->ch[ch].wheel = (float)s->wheel_to;
}

void synth_midi(synth *s, int status, int d1, int d2) { synth_midi_from(s, 0, status, d1, d2); }
void synth_midi_from(synth *s, int hand, int status, int d1, int d2)
{
  const int ch = 16 * (hand & (SYNTH_HANDS - 1)) + (status & 15);
  d1 &= 127; d2 &= 127;
  switch (status & 0xF0) {
  case 0x80: synth_note_off(s, ch, d1, (float)d2 * (1 / 127.0f)); break;
  case 0x90: if (d2) synth_note_on(s, ch, d1, (float)d2 * (1 / 127.0f)); else synth_note_off(s, ch, d1, 64 / 127.0f); break;
  case 0xA0: synth_key_press(s, ch, d1, (float)d2 * (1 / 127.0f)); break;
  case 0xB0: synth_control(s, ch, d1, d2); break;
  case 0xD0: synth_press(s, ch, (float)d1 * (1 / 127.0f)); break;
  case 0xE0: { const int b = (d1 | d2 << 7) - 8192; synth_bend(s, ch, (float)b * (b < 0 ? 1 / 8192.0f : 1 / 8191.0f)); } break;
  case 0xF0: if (status == 0xFF) hand_over(s, ch >> 4); break;
  default: break;
  }
}

/* ---- what other threads say ---------------------------------------------------------------------------------------
   Any of them reserves the next place and then writes its word there; the audio thread takes the words in the order of
   the places, as far as they are written, and leaves a 0 behind. */
int synth_say(synth *s, int hand, int status, int d1, int d2)
{
  if ((status < 0x80 || status > 0xEF) && status != 0xFF) return 0;
  uint32_t at = atomic_load(&s->said_to);
  do if (at - atomic_load(&s->said_from) >= SAID) return 0; while (!atomic_compare_exchange_weak(&s->said_to, &at, at + 1));
  atomic_store(&s->said[at % SAID], (uint32_t)(hand & (SYNTH_HANDS - 1)) << 24 | (uint32_t)status << 16 | (uint32_t)(d1 & 127) << 8 | (uint32_t)(d2 & 127));
  return 1;
}

uint32_t synth_next_said(synth *s)
{
  const uint32_t at = atomic_load(&s->said_from), w = atomic_load(&s->said[at % SAID]);
  if (!w) return 0;
  atomic_store(&s->said[at % SAID], 0);
  atomic_store(&s->said_from, at + 1);
  return w;
}

static void forget(synth *s)
{
  const uint32_t to = atomic_load(&s->hushed);
  while ((int32_t)(to - atomic_load(&s->said_from)) > 0 && synth_next_said(s)) { }
}

static void listen(synth *s)
{
  for (int i = 0; i < SAID; i++) {
    const uint32_t w = synth_next_said(s);
    if (!w) return;
    synth_midi_from(s, (int)(w >> 24), (int)(w >> 16 & 255), (int)(w >> 8 & 127), (int)(w & 127));
  }
}

int synth_unheard(const synth *s) { return (int)(atomic_load(&s->said_to) - atomic_load(&s->said_from)); }

/* ---- time ---------------------------------------------------------------------------------------------------------- */
static void silence(synth *s)
{
  for (int i = 0; s->ramping && i < SYNTH_PARAMS; i++) if (s->ramps[i].on) ramp_on(s, i, s->ramps[i].to);   /* (not left half way) */
  work_out(s);
  memset(s->v, 0, sizeof s->v);
  memset(s->ramps, 0, sizeof s->ramps);
  s->ramping = 0;
  s->down[0] = s->down[1] = (down){ 0 };
  s->ringing = s->still = 0;
  s->clock = 0;
  s->at = 0;
  s->born = 0;
  s->holds = s->has_gone = 0;
  s->went = 0;
  s->clocks[0] = s->clocks[1] = 0;
  s->leap[0] = s->leap[1] = s->plays = 0;
  s->wheel = s->wheel_to = 0;
  for (int i = 0; i < CHANNELS; i++) clear_channel(&s->ch[i]);
  synth_fx_silence(&s->fx);
  memset(s->last, 0, sizeof s->last);
  s->looked = 0;
  s->listened = ~0u;
}

/* Where the levels and widths are going. */
static double gain_of(const synth *s, int i)
{
  return s->p[i] <= TABLE[i].min ? 0 : sm_exp2(s->p[i] * (3.32192809488736 / 20));       /* log2(10) / 20 */
}

static void goals(const synth *s, double to[GLIDES])
{
  const double balance = s->p[I_MASTER_BALANCE] * 0.01, gain = gain_of(s, I_MASTER_VOLUME);
  to[G_LEFT] = balance > 0 ? gain * (1 - balance) : gain;
  to[G_RIGHT] = balance < 0 ? gain * (1 + balance) : gain;
  to[G_OSC1] = gain_of(s, I_OSC1_LEVEL);
  to[G_OSC2] = gain_of(s, I_OSC2_LEVEL);
  to[G_SUB] = gain_of(s, I_SUB_LEVEL);
  to[G_NOISE] = gain_of(s, I_NOISE_LEVEL);
  to[G_WIDTH1] = s->p[I_OSC1_WIDTH] * 0.01;
  to[G_WIDTH2] = s->p[I_OSC2_WIDTH] * 0.01;
  to[G_MORPH1] = s->p[I_OSC1_MORPH] * 0.01;
  to[G_MORPH2] = s->p[I_OSC2_MORPH] * 0.01;
  to[G_SPREAD1] = s->p[I_OSC1_SPREAD];
  to[G_SPREAD2] = s->p[I_OSC2_SPREAD];
  to[G_CUTOFF] = sm_log2(s->p[I_FILTER1_CUTOFF]);
  to[G_RESONANCE] = s->p[I_FILTER1_RESONANCE] * 0.01;
  to[G_DRIVE] = s->p[I_FILTER1_DRIVE] * (3.32192809488736 / 20);
  to[G_KEYS] = s->p[I_FILTER1_KEYS] * 0.01;
  to[G_PHASE1] = s->p[I_LFO1_PHASE] * 0.01;
  to[G_PHASE2] = s->p[I_LFO2_PHASE] * 0.01;
  for (int k = 0; k < 4; k++) to[G_MACRO1 + k] = s->p[I_MACRO_M1 + k] * 0.01;
}

/* what the voices' filters share, from here to the end of this SYNTH_GRID */
static void share(synth *s)
{
  s->f[0] = set_of(s, s->type, &s->g[G_RESONANCE], &s->g[G_DRIVE], 0);
  s->f[1] = set_of(s, s->was, &s->g[G_RESONANCE], &s->g[G_DRIVE], 0);
}

/* ---- the effects: they listen to one note, the one struck last of those held. When all are let go they stay with the one
   they heard last, and when that has died away, with what it said last, but for what is no note's: the macros, the wheel,
   an LFO that is Free. */
#define FX_ROUTED (BIT(SYNTH_TO_DRIVE_MIX) | BIT(SYNTH_TO_DRIVE_AMOUNT) | BIT(SYNTH_TO_EQ_MID_AT) | BIT(SYNTH_TO_PHASER_MIX) | BIT(SYNTH_TO_PHASER_AT) \
  | BIT(SYNTH_TO_CHORUS_MIX) | BIT(SYNTH_TO_DELAY_MIX) | BIT(SYNTH_TO_DELAY_FEEDBACK) | BIT(SYNTH_TO_REVERB_MIX))
static void listened(synth *s, readings x)
{
  const voice *best = 0;
  for (int i = 0; i < VOICES; i++) {
    const voice *v = &s->v[i];
    if (v->state == V_NONE || v->state == V_LEFT) continue;
    const int held = v->state == V_HELD, new = (int32_t)(v->born - s->looked) >= 0;     /* (struck and let go since the last look) */
    if (!held && !new && v->born != s->listened) continue;
    if (!best || held > (best->state == V_HELD) || (held == (best->state == V_HELD) && best->born - v->born > 0x80000000u)) best = v;
  }
  s->looked = s->born;
  if (best) { s->listened = best->born; sources(s, best, x); memcpy(s->last, x, sizeof s->last); return; }
  memcpy(x, s->last, sizeof s->last);
  read_macros(s, x);
  if (!s->plain) read_one(x[SYNTH_FROM_WHEEL], s->wheel);
  for (int k = 0; k < 2; k++)
    if (s->p[k ? I_LFO2_START : I_LFO1_START] == SYNTH_LFO1_START_FREE) read_clock(s, x[SYNTH_FROM_LFO1 + k], k, 1, 1);
}

static double hz_of(const synth *s, int i) { return s->p[i] <= TABLE[i].min ? 0 : s->p[i]; }             /* (a low cut at its end is off) */
static double hz_under(const synth *s, int i) { return s->p[i] >= TABLE[i].max ? 0 : s->p[i]; }          /* (and a high one open) */

/* a note's length in seconds, four beats to a whole one; one too long for the delay is halved until it fits, which is in
   time too */
static double echo_time(int note, double free, double bpm)
{
  static const double NOTE[] = { 0, 1, 3 / 4.0, 1 / 2.0, 1 / 3.0, 3 / 8.0, 1 / 4.0, 1 / 6.0, 3 / 16.0, 1 / 8.0, 1 / 12.0, 3 / 32.0, 1 / 16.0, 1 / 24.0, 1 / 32.0 };
  double t = note ? NOTE[note] * 240 / bpm : free;
  while (t > FX_ECHO_MOST) t *= 0.5;
  return t;
}

/* once a SYNTH_GRID, and at any time while nobody hears anything: then all stands there at once */
static void effects(synth *s, int at_once)
{
  double sum[SYNTH_TARGETS] = { 0 };
  if (s->busy & FX_ROUTED) { readings x; listened(s, x); sums(s, x, sum); }
  const float *p = s->p;
  const fx_goals g = {
    .place = { (int)p[I_DRIVE_PLACE], (int)p[I_EQ_PLACE], (int)p[I_PHASER_PLACE], (int)p[I_CHORUS_PLACE], (int)p[I_DELAY_PLACE], (int)p[I_REVERB_PLACE], (int)p[I_COMP_PLACE] },
    .drive_mix = within(s, SYNTH_TO_DRIVE_MIX, p[I_DRIVE_MIX] * 0.01 + sum[SYNTH_TO_DRIVE_MIX]),
    .drive_amount = within(s, SYNTH_TO_DRIVE_AMOUNT, p[I_DRIVE_AMOUNT] * TONE_DB + sum[SYNTH_TO_DRIVE_AMOUNT]),
    .drive_kind = (int)p[I_DRIVE_KIND], .drive_high = hz_under(s, I_DRIVE_HIGH_CUT),
    .eq = { p[I_EQ_LOW], p[I_EQ_MID], p[I_EQ_HIGH] }, .eq_width = p[I_EQ_MID_WIDTH],
    .eq_at = { p[I_EQ_LOW_AT], within(s, SYNTH_TO_EQ_MID_AT, p[I_EQ_MID_AT] * sm_exp2(sum[SYNTH_TO_EQ_MID_AT])), p[I_EQ_HIGH_AT] },
    .phaser_mix = within(s, SYNTH_TO_PHASER_MIX, p[I_PHASER_MIX] * 0.01 + sum[SYNTH_TO_PHASER_MIX]), .phaser_rate = p[I_PHASER_RATE],
    .phaser_sweep = p[I_PHASER_SWEEP], .phaser_at = within(s, SYNTH_TO_PHASER_AT, p[I_PHASER_AT] * sm_exp2(sum[SYNTH_TO_PHASER_AT])),
    .phaser_notches = (int)p[I_PHASER_NOTCHES], .phaser_feedback = p[I_PHASER_FEEDBACK] * 0.01,
    .comp_mix = p[I_COMP_MIX] * 0.01, .comp_threshold = p[I_COMP_THRESHOLD], .comp_ratio = p[I_COMP_RATIO], .comp_attack = p[I_COMP_ATTACK],
    .comp_release = p[I_COMP_RELEASE],
    .chorus_mix = within(s, SYNTH_TO_CHORUS_MIX, p[I_CHORUS_MIX] * 0.01 + sum[SYNTH_TO_CHORUS_MIX]), .chorus_rate = p[I_CHORUS_RATE],
    .chorus_detune = sm_exp2(p[I_CHORUS_DETUNE] * (1 / 1200.0)) - 1, .chorus_low = hz_of(s, I_CHORUS_LOW_CUT), .chorus_voices = (int)p[I_CHORUS_VOICES],
    .delay_mix = within(s, SYNTH_TO_DELAY_MIX, p[I_DELAY_MIX] * 0.01 + sum[SYNTH_TO_DELAY_MIX]),
    .delay_feedback = within(s, SYNTH_TO_DELAY_FEEDBACK, p[I_DELAY_FEEDBACK] * 0.01 + sum[SYNTH_TO_DELAY_FEEDBACK]),
    .delay_low = hz_of(s, I_DELAY_LOW_CUT), .delay_high = hz_under(s, I_DELAY_HIGH_CUT), .delay_pong = (int)p[I_DELAY_WAY],
    .delay_time = echo_time((int)p[I_DELAY_NOTE], p[I_DELAY_TIME], atomic_load(&s->bpm)),
    .verb_mix = within(s, SYNTH_TO_REVERB_MIX, p[I_REVERB_MIX] * 0.01 + sum[SYNTH_TO_REVERB_MIX]), .verb_decay = p[I_REVERB_DECAY],
    .verb_size = p[I_REVERB_SIZE], .verb_before = p[I_REVERB_BEFORE], .verb_damp = hz_under(s, I_REVERB_DAMP), .verb_low = hz_of(s, I_REVERB_LOW_CUT),
    .verb_motion = p[I_REVERB_MOTION] * 0.01 };
  synth_fx_look(&s->fx, &g, at_once);
}

/* nothing sounds, and nothing is still on its way out */
static int heard(const synth *s);
static int quiet(const synth *s) { return !s->ringing && !heard(s) && !synth_fx_rings(&s->fx); }

/* A voice struck this moment has made no sound yet: while none has, nobody hears a level jump, and they all do, so that
   a note never opens at a volume that was set before it. The routes too stand as they are asked for. (The master is heard
   as long as an effect rings on.) Once all that is done and nobody plays, it stays done until something is set: an app that
   waits for a hand should cost next to nothing. */
static void settle(synth *s)
{
  if (s->still && empty(s)) { set_clocks(s, 1); effects(s, 1); return; }
  if (quiet(s)) own_waves(s, 1);
  double to[GLIDES];
  goals(s, to);
  for (int i = quiet(s) ? 0 : G_RIGHT + 1; i < GLIDES; i++) s->g[i] = (glide){ to[i], 0 };
  gather(s, 1);
  places_on(s, 1);
  set_clocks(s, quiet(s));
  const int other = s->turned || s->type != (int)s->p[I_FILTER1_TYPE];
  s->type = (int)s->p[I_FILTER1_TYPE];
  s->turning = s->turned = 0;
  share(s);
  for (int i = 0; i < VOICES; i++) {
    voice *v = &s->v[i];
    if (v->state == V_NONE) continue;
    if (v->fresh) { begin(s, v); continue; }
    readings x;
    if (s->busy) sources(s, v, x);
    sums(s, x, v->sum);
    v->g = cutoff_of(s, v, turns_of(s, v));
    v->dg = 0;
    draw(s, v, 0, 1);
    draw_filter(s, v, 0);
    if (other) v->f[0][0] = v->f[0][1] = rested(s, v, v->dice);
  }
  if (!quiet(s)) return;
  effects(s, 1);
  s->still = empty(s);
}

static double beats_a_frame(const synth *s) { return atomic_load(&s->bpm) / (60.0 * s->rate); }
static int struck(const synth *s) { for (int i = 0; i < VOICES; i++) if (s->v[i].state != V_NONE && s->v[i].fresh) return 1; return 0; }
static int heard(const synth *s)
{
  for (int i = 0; i < VOICES; i++) if (s->v[i].state != V_NONE && s->v[i].y > 0) return 1;
  return 0;
}

/* once every SYNTH_GRID frames */
static void look(synth *s)
{
  take(s);
  if (s->ramping) run_ramps(s);
  s->wheel = nearer(s->wheel, s->wheel_to, s->k_glide);
  if (s->still) { s->was_busy = s->busy; set_clocks(s, 0); return; }     /* (all the rest stands where it did: settle) */
  double to[GLIDES];
  goals(s, to);
  for (int i = 0; i < GLIDES; i++) {
    const double way = to[i] - s->g[i].now;
    if (way < 1e-6 && way > -1e-6) s->g[i] = (glide){ to[i], 0 };
    else s->g[i].d = way * s->k_glide / SYNTH_GRID;
  }
  gather(s, 0);
  s->was_busy = s->busy;
  places_on(s, 0);
  set_clocks(s, 0);
  /* another type of filter: every voice begins it from rest while the one before it fades (a third waits its turn) */
  if (!s->turning && s->type != (int)s->p[I_FILTER1_TYPE]) {
    s->was = s->type;
    s->type = (int)s->p[I_FILTER1_TYPE];
    s->turning = TURN;
    s->turned = 1;
  }
  share(s);
  if (s->ringing && empty(s) && down_quiet(&s->down[0]) && down_quiet(&s->down[1])) { s->down[0] = s->down[1] = (down){ 0 }; s->ringing = 0; }
}

/* the voices' lines: every voice's when a SYNTH_GRID begins, and at any time that of one struck this moment */
static void lay_all(synth *s)
{
  for (int i = 0; i < VOICES; i++) if (s->v[i].state != V_NONE && (!s->at || s->v[i].fresh)) lay(s, &s->v[i]);
  for (int i = 0; s->turned && i < VOICES; i++) {
    voice *v = &s->v[i];
    memcpy(v->f[1], v->f[0], sizeof v->f[0]);
    for (int c = 0; c < 2; c++) v->f[0][c] = rested(s, v, v->f[1][c].dice);
  }
  s->turned = 0;
}

/* a SYNTH_GRID is over: everything that moves in lines stands at the end of them */
static void arrive(synth *s)
{
  for (int i = 0; i < GLIDES; i++) s->g[i].now += s->g[i].d * SYNTH_GRID;
  for (int k = 0; k < 2; k++) for (int i = 0; !s->many[k].alone && i < COPIES; i++) for (int c = 0; c < 2; c++) s->many[k].g[i][c].now += s->many[k].g[i][c].d * SYNTH_GRID;
  for (int i = 0; i < VOICES; i++) {
    voice *v = &s->v[i];
    if (v->state == V_NONE) continue;
    for (int k = 0; k < 2; k++) {
      v->octave[k] += v->doctave[k] * (SYNTH_GRID * s->over);
      for (int j = 0; j < v->copies[k]; j++) { copy *o = &v->o[k][j]; o->sine += o->dsine * (SYNTH_GRID * s->over); o->off += o->doff * (SYNTH_GRID * s->over); }
    }
    v->g += v->dg * (SYNTH_GRID * s->over);
    if (!s->busy) continue;
    for (int t = 1; t < SYNTH_TARGETS; t++) v->m[t].now += v->m[t].d * SYNTH_GRID;
    for (int c = 0; c < 2; c++) v->side[c].now += v->side[c].d * SYNTH_GRID;
  }
  for (int k = 0; k < 2; k++) { s->clocks[k] += s->pace[k] * SYNTH_GRID; if (s->leap[k]) s->leap[k]--; }
  if (s->plays) s->beats += SYNTH_GRID * beats_a_frame(s);
  if (s->turning) s->turning--;
}

/* what the hands do, for whoever shows it */
static void show(synth *s)
{
  uint32_t keys[4] = { 0 };
  const voice *best = 0;
  for (int i = 0; i < VOICES; i++) {
    const voice *v = &s->v[i];
    if (v->state != V_HELD && v->state != V_KEPT) continue;
    keys[v->key >> 5 & 3] |= 1u << (v->key & 31);
    if (!best || (v->state == V_HELD) > (best->state == V_HELD) || (v->state == best->state && best->born - v->born > 0x80000000u)) best = v;
  }
  for (int i = 0; one_at_a_time(s) && i < s->holds; i++) keys[s->held[i].key >> 5 & 3] |= 1u << (s->held[i].key & 31);     /* (those that wait too) */
  for (int i = 0; i < 4; i++) atomic_store(&s->s_keys[i], keys[i]);
  atomic_store(&s->s_wheel, (float)s->wheel_to);
  if (!best) return;
  double to[TOUCHES];
  hand(s, best, to);
  atomic_store(&s->s_key, best->key);
  atomic_store(&s->s_strike, (float)best->strike);
  atomic_store(&s->s_press, (float)to[T_PRESS]);
  atomic_store(&s->s_slide, (float)to[T_SLIDE]);
  atomic_store(&s->s_bend, (float)bend_of(s, best));
}

void synth_render(synth *s, float *left, float *right, int32_t frames)
{
  obey(s);
  if (frames <= 0) return;
  listen(s);
  atomic_fetch_add(&s->s_frames, (uint64_t)frames);
  float peak = 0;
  int sounding = 0;
  while (frames > 0) {
    if (!s->at) { own_waves(s, quiet(s)); look(s); }
    const int settled = quiet(s);
    if (!heard(s) && (!s->at || struck(s))) settle(s);    /* (never where a host only cut its buffer) */
    lay_all(s);
    if (!s->at && !settled) effects(s, 0);
    const int n = frames < SYNTH_GRID - s->at ? frames : SYNTH_GRID - s->at;
    const int m = n * s->over, so_far = s->at * s->over;
    float mix[2][MOST] = { { 0 } };
    sounding = 0;
    int sides = s->busy & SIDE_ROUTED ? 2 : 1;
    for (int i = 0; i < VOICES; i++) if (s->v[i].state != V_NONE && s->v[i].wide) sides = 2;
    for (int i = 0; i < VOICES;) {
      voice *v[FILT_LANES];
      float x[FILT_LANES][MOST];
      int many = 0, side[FILT_LANES];
      for (; i < VOICES; i++) {
        voice *one = &s->v[i];
        if (one->state == V_NONE) continue;
        if (many + 1 + one->wide > FILT_LANES) break;
        for (int c = 0; c <= one->wide; c++) { side[many] = c; v[many++] = one; }
      }
      if (!many) break;
      voices_filtered(s, v, side, many, x, m, so_far);
      for (int k = 0; k < many; k++) {
        if (side[k]) continue;
        voice_add(s, v[k], (const float *const[2]){ x[k], x[k + v[k]->wide] }, mix, sides, m, so_far);
        sounding += v[k]->state != V_NONE;
      }
      s->ringing = 1;
    }
    for (int c = 0; c < 2; c++) {
      float *out = c ? right : left;
      const float *x = mix[sides > 1 ? c : 0];
      if (!s->ringing) memset(out, 0, (size_t)n * sizeof *out);
      else if (s->over == 1) memcpy(out, x, (size_t)n * sizeof *out);
      else for (int i = 0; i < n; i++) out[i] = down_run(&s->down[c], x[2 * i], x[2 * i + 1]);
    }
    synth_fx_run(&s->fx, left, right, n, s->at);
    for (int c = 0; c < 2; c++) {
      float *out = c ? right : left;
      const glide *g = &s->g[G_LEFT + c];
      for (int i = 0; i < n; i++) {
        /* (+ 0: a nothing is always the same nothing. An effect that wakes takes the silence before the first sound for something
           it knows or for nothing at all, as a host cuts its buffer, and says -0 or 0 for it.) */
        out[i] = out[i] * (float)(g->now + g->d * (s->at + i + 1)) + 0.0f;
        const float high = out[i] < 0 ? -out[i] : out[i];
        if (high > peak) peak = high;
      }
    }
    left += n; right += n; frames -= n;
    s->clock += n;
    s->at += n;
    if (s->at == SYNTH_GRID) { s->at = 0; arrive(s); synth_fx_arrive(&s->fx); }
  }
  atomic_store(&s->s_voices, sounding);
  show(s);
  if (peak > atomic_load(&s->s_peak)) atomic_store(&s->s_peak, peak);
}

void synth_hush(synth *s) { atomic_store(&s->hushed, atomic_load(&s->said_to)); atomic_store(&s->hush, 1); }

void synth_tempo(synth *s, double bpm) { if (bpm >= 10 && bpm <= 1000) atomic_store(&s->bpm, (float)bpm); }
/* (what a host says with every buffer is what was counted here, but for its last places: then the count goes on, and it is no
   matter where the host cuts) */
#define SAME_BEAT 1e-5
void synth_song(synth *s, double beats, int runs)
{
  const double at = beats - s->at * beats_a_frame(s), off = at - s->beats;
  const int sane = beats > -5e5 && beats < 5e5;                  /* (and no beat that is not a number) */
  if (sane && !(s->plays && off < SAME_BEAT && off > -SAME_BEAT)) s->beats = at;
  s->plays = runs && sane;
}

/* (each part's own time to fall 60 dB, one after the other: a little more than it takes) */
double synth_tail(const synth *s)
{
  int32_t on = 0;                                               /* a bit for each target that a route is on */
  for (int i = 0; i < SYNTH_ROUTES; i++) { const synth_route r = synth_route_get(s, i); if (r.from && r.depth != 0) on |= 1 << r.to; }
#define SET(i) ((double)atomic_load(&s->set[i]))
  double t = SET(I_AMP_RELEASE);
  if (SET(I_CHORUS_MIX) > 0 || on >> SYNTH_TO_CHORUS_MIX & 1) t += 0.04;
  if (SET(I_DELAY_MIX) > 0 || on >> SYNTH_TO_DELAY_MIX & 1) {
    const double back = on >> SYNTH_TO_DELAY_FEEDBACK & 1 ? 1 : SET(I_DELAY_FEEDBACK) * 0.01;
    const double times = back <= 0.001 ? 1 : back >= 0.999 ? 1e6 : 1 + FALL_TURNS / -sm_log2(back);
    t += times * echo_time((int)SET(I_DELAY_NOTE), SET(I_DELAY_TIME), atomic_load(&s->bpm));
  }
  if (SET(I_REVERB_MIX) > 0 || on >> SYNTH_TO_REVERB_MIX & 1) t += SET(I_REVERB_BEFORE) + SET(I_REVERB_DECAY);
#undef SET
  return t < SYNTH_TAIL_MOST ? t : SYNTH_TAIL_MOST;
}

void synth_played_read(const synth *s, synth_played *out)
{
  for (int i = 0; i < 4; i++) out->keys[i] = atomic_load(&s->s_keys[i]);
  out->key = atomic_load(&s->s_key);
  out->strike = atomic_load(&s->s_strike);
  out->press = atomic_load(&s->s_press);
  out->slide = atomic_load(&s->s_slide);
  out->bend = atomic_load(&s->s_bend);
  out->wheel = atomic_load(&s->s_wheel);
}

void synth_stats_read(synth *s, synth_stats *out)
{
  *out = (synth_stats){ atomic_load(&s->s_frames), atomic_load(&s->s_notes), atomic_load(&s->s_cut), atomic_load(&s->s_voices),
                        atomic_exchange(&s->s_peak, 0), atomic_load(&s->bpm) };
}

/* ---- opening ------------------------------------------------------------------------------------------------------- */
int synth_set_rate(synth *s, double rate)
{
  if (!(rate >= SYNTH_RATE_MIN && rate <= SYNTH_RATE_MAX) || !synth_fx_open(&s->fx, rate)) return 0;
  s->rate = rate;
  s->over = rate < OVER_BELOW ? OVER : 1;
  s->vrate = rate * s->over;
  s->own_step = 1.0 / own_turns(rate);
  s->fade_step = (float)(1 / (FADE_S * s->vrate));
  s->low_rate = s->vrate < 88200 ? sm_log2(88200 / s->vrate) : 0;
  s->k_still = 1 - sm_exp2(-1.44269504088896 * 2 * 3.14159265358979 * FILT_CUT_HZ / s->vrate);
  s->k_glide = 1 - sm_exp2(-1.44269504088896 * SYNTH_GRID / (SMOOTH_S * rate));
  silence(s);
  take(s);
  work_out(s);
  gather(s, 1);
  return 1;
}

double synth_rate(const synth *s) { return s->rate; }

synth *synth_new(double rate)
{
  const wave_set *waves = synth_waves();
  synth *s = waves ? calloc(1, sizeof *s) : 0;
  if (!s) return 0;
  s->waves = waves;
  s->own[0] = s->own[1] = &waves->w[SYNTH_OSC1_SHAPE_OWN - WAVE_FIRST];
  for (int i = 0; i < SYNTH_PARAMS; i++) put(s, i, TABLE[i].start);
  for (int i = 0; i < SYNTH_TARGETS; i++) {
    const synth_target *t = &TARGETS[i];
    s->scale[i] = !strcmp(t->unit, "%") ? 0.01 : !strcmp(t->unit, "dB") ? 3.32192809488736 / 20 : 1;
    const double k = strcmp(t->unit, "oct") ? s->scale[i] : 1;
    s->low[i] = t->low * k;
    s->high[i] = t->high * k;
  }
  const synth_route none = { .from_sides = 1, .by_sides = 1 };
  for (int i = 0; i < SYNTH_ROUTES; i++) atomic_store(&s->route[i], wired(none));
  for (int h = 0; h < SYNTH_HANDS; h++) s->fingers[h] = 15;
  atomic_store(&s->bpm, 120);
  atomic_store(&s->s_key, -1);
  if (synth_set_rate(s, rate)) return s;
  free(s);
  return 0;
}

void synth_free(synth *s)
{
  if (!s) return;
  synth_fx_close(&s->fx);
  free(s);
}
