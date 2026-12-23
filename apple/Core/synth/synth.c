/* synth.c - SynthCore: notes, voices and time (include/synthcore.h says what it is for).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * What stands here for good is the frame: events that are heard on their own frame, parameters that any thread may
 * set, MPE's rules, stealing without a click. A voice plays two oscillators, the square an octave under the first and
 * noise (voice_tone) through a filter (voices_filtered, four voices at a time) under one envelope (voice_add). Modulation
 * comes next.
 *
 * Time. Whatever is looked at now and then (parameters, bends, the master's gain) is looked at every SYNTH_GRID frames
 * counted from the start, never at the borders of a host's buffer; whatever runs, runs frame by frame. So a render can
 * be cut anywhere and gives the same sound to the last bit. */
#include "synth_int.h"
#include "synth_math.h"
#include <stdlib.h>

#define FADE_S 0.003            /* a stolen note's way out */
#define SMOOTH_S 0.010          /* a level or a width goes to a new value like a capacitor of this time */
#define VOICE_GAIN 0.25f        /* one voice at full strike, one oscillator: room for a chord */
#define TURN 8                  /* another type of filter takes over within so many SYNTH_GRIDs */
#define ENDS 1e-5               /* an envelope at -100 dB is over */
/* The attack loads towards 1.3 and is cut off at 1, which it reaches when its time is over (the way of the analogue
   ones: nearly straight, a little round at the top). Decay and release fall 60 dB in their time. */
#define AIM 1.3
#define ATTACK_TURNS 2.11548    /* log2(1.3 / 0.3) */
#define FALL_TURNS 9.96578      /* log2(1000) */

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

static double k_of(double turns, double seconds, double rate) { return 1 - sm_exp2(-turns / (seconds * rate)); }

static void work_out(synth *s)
{
  s->k_attack = k_of(ATTACK_TURNS, s->p[I_AMP_ATTACK], s->vrate);
  s->k_decay = k_of(FALL_TURNS, s->p[I_AMP_DECAY], s->vrate);
  s->k_release = k_of(FALL_TURNS, s->p[I_AMP_RELEASE], s->vrate);
  s->sustain = s->p[I_AMP_SUSTAIN] * 0.01;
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
  for (int i = 0; i < SYNTH_PARAMS; i++) p[i] = atomic_load(&s->set[i]);
  if (atomic_load(&s->patches) != patches) return;
  memcpy(s->p, p, sizeof p);
  s->seen = changes;
  work_out(s);
}

/* the audio thread sets one itself: a host's automation, a controller that names its bend range */
static void put(synth *s, int i, float v)
{
  s->p[i] = synth_param_fit(i, v);
  atomic_store(&s->set[i], s->p[i]);
}

/* A silence somebody asked for comes before whatever is played next: every function of the audio thread that leaves
   something behind starts with this. (A host resets, and its next note may stand on the very next frame.) */
static void silence(synth *s);
static void obey(synth *s) { if (atomic_load(&s->hush) && atomic_exchange(&s->hush, 0)) silence(s); }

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

/* ---- a voice ------------------------------------------------------------------------------------------------------- */
static float finger_bend(const synth *s, int ch) { return s->fingers && ch > 0 ? s->ch[ch].bend * s->p[I_PLAY_BEND_NOTE] : 0; }

/* what the note's own pitch turns by, a sample of the voice */
static double turns_of(const synth *s, const voice *v)
{
  const float own = v->state == V_HELD ? finger_bend(s, v->ch) : v->own;
  const float all = s->ch[s->fingers ? 0 : v->ch].bend * s->p[I_PLAY_BEND_ALL];
  return 440 * sm_exp2((v->key - 69 + (double)own + all) / 12) / s->vrate;
}

/* what the filter's cutoff comes to for this voice when this SYNTH_GRID is over. A cutoff that follows the keys stands
   where the knob says at middle C, and it follows the finger's bend too. */
static double cutoff_of(const synth *s, double turns)
{
  const glide *c = &s->g[G_CUTOFF], *k = &s->g[G_KEYS];
  const double keys = k->now + k->d * SYNTH_GRID;
  double octave = c->now + c->d * SYNTH_GRID;
  if (keys > 0) octave += keys * sm_log2(turns * s->vrate * (1 / 261.6255653005986));
  double hz = sm_exp2(octave);
  if (hz < 10) hz = 10;
  if (hz > 22000) hz = 22000;
  return filt_tan(hz > s->vrate * 0.25 ? 0.25 : hz / s->vrate);
}

/* the voice's filter as it begins */
static filt rested(const synth *s, uint32_t dice)
{
  const osc_line *k = &s->f[0].k;
  return filt_rest(s->type, k->from + k->d * (SYNTH_GRID * s->over), dice);
}

/* where the voice's oscillators and the heights of their sines are to stand a SYNTH_GRID from now, or (at_once) now */
static void tune(const synth *s, voice *v, int at_once)
{
  const double turns = turns_of(s, v), n = SYNTH_GRID * s->over;
  for (int k = 0; k < OSCS; k++) {
    double to = turns * (k == SUB ? s->ratio[OSC1] : s->ratio[k]);
    if (to > 0.49) to = 0.49;
    if (k == SUB) to *= 0.5;
    if (at_once) v->o[k].step = to;
    v->o[k].dstep = (to - v->o[k].step) / n;
    if (k == SUB) continue;
    const double high = 1 / osc_tilt(to);
    if (at_once) v->sine[k] = high;
    v->dsine[k] = (high - v->sine[k]) / n;
  }
  const double g = cutoff_of(s, turns);
  if (at_once) v->g = g;
  v->dg = (g - v->g) / n;
}

static void let_go(synth *s, voice *v, int kept)
{
  if (v->state == V_HELD) v->own = finger_bend(s, v->ch);
  v->state = kept ? V_KEPT : V_FREED;
  if (!kept) v->stage = E_RELEASE;
}

static int pedal(const synth *s, int ch) { return s->ch[s->fingers ? 0 : ch].pedal; }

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

static float unit(float v, float lo) { return !sm_sane(v) ? 0 : v < lo ? lo : v > 1 ? 1 : v; }

void synth_note_on(synth *s, int ch, int key, float strike)
{
  if (ch < 0 || ch > 15 || key < 0 || key > 127) return;
  obey(s);
  take(s);
  /* The same key again: the note before it is let go, with the pedal down too, or a key repeated under the pedal would
     pile up and push the pedal's chord out. With MPE the next strike of a key comes on another channel: there it is the
     note the pedal keeps, if no finger had bent it elsewhere. */
  for (int i = 0; i < VOICES; i++) {
    voice *v = &s->v[i];
    if ((v->state != V_HELD && v->state != V_KEPT) || v->key != key) continue;
    if (v->ch == ch || (s->fingers && v->state == V_KEPT && v->own > -0.5f && v->own < 0.5f)) let_go(s, v, 0);
  }
  voice *v = room(s);
  *v = (voice){ .state = V_HELD, .ch = ch, .key = key, .stage = E_ATTACK, .born = s->born++, .fade = 1 };
  const float c = strike_curve((int)s->p[I_PLAY_STRIKE_CURVE], unit(strike, 0)), much = s->p[I_AMP_STRIKE] * 0.01f;
  v->level = VOICE_GAIN * (1 - much + much * c * c);          /* (squared: 40 dB for ten times the strike, General MIDI's way) */
  v->o[OSC1].shape = (int)s->p[I_OSC1_SHAPE];
  v->o[OSC2].shape = (int)s->p[I_OSC2_SHAPE];
  v->o[SUB].shape = SYNTH_OSC1_SHAPE_PULSE;
  v->dice = v->born * 0x9E3779B1u + 0x7F4A7C15u;
  if (!v->dice) v->dice = 1;
  v->f[0] = rested(s, v->dice);
  tune(s, v, 1);
  atomic_fetch_add(&s->s_notes, 1);
}

void synth_note_off(synth *s, int ch, int key, float lift)
{
  (void)lift;                                     /* (moves nothing yet) */
  for (int i = 0; i < VOICES; i++)
    if (s->v[i].state == V_HELD && s->v[i].ch == ch && s->v[i].key == key) let_go(s, &s->v[i], pedal(s, ch));
}

/* The voice's tone, its next n samples. so_far: samples of the voice into this SYNTH_GRID. out: as it is heard without a
   filter; clean: as a filter gets it (synth_filt.h). Either may be null. */
#define MOST (SYNTH_GRID * OVER)
static void voice_tone(const synth *s, voice *v, float *out, float *clean, int n, int so_far)
{
  static const int LEVEL[OSCS] = { G_OSC1, G_OSC2, G_SUB };
  const int shape[OSCS] = { (int)s->p[I_OSC1_SHAPE], (int)s->p[I_OSC2_SHAPE], SYNTH_OSC1_SHAPE_PULSE };
  const double per = 1.0 / s->over;
  float tone[MOST + 2 * CLEAN_LAG];
  memcpy(tone, v->tone, sizeof v->tone);
  float *t = tone + 2 * CLEAN_LAG;
  memset(t, 0, (size_t)n * sizeof *t);
  for (int k = 0; k < OSCS; k++) {
    const glide *g = &s->g[LEVEL[k]];
    if (g->now == 0 && g->d == 0) { osc_rest(&v->o[k], shape[k], n); continue; }
    float e[MOST + OSC_CARRY] = { 0 };
    memcpy(e, v->o[k].e, sizeof v->o[k].e);
    osc_line width = { 0.5, 0 }, sine = { 0, 0 };
    if (k != SUB) { width = (osc_line){ s->g[G_WIDTH1 + k].now, s->g[G_WIDTH1 + k].d * per }; sine = (osc_line){ v->sine[k], v->dsine[k] }; }
    osc_run(&v->o[k], shape[k], e, n, so_far, width, sine);
    for (int i = 0; i < n; i++) t[i] += e[i] * (float)(g->now + g->d * per * (so_far + i + 1));
  }
  if (out) for (int i = 0; i < n; i++)
    out[i] = (float)TILT2 * (t[i - 4] + t[i]) + (float)TILT1 * (t[i - 3] + t[i - 1]) + (float)TILT0 * t[i - 2];
  if (clean) {
    const float *mid = t - CLEAN_LAG;
    for (int i = 0; i < n; i++) clean[i] = CLEAN[0] * mid[i];
    for (int k = 1; k <= CLEAN_LAG; k++) for (int i = 0; i < n; i++) clean[i] += CLEAN[k] * (mid[i - k] + mid[i + k]);
  }
  memcpy(v->tone, tone + n, sizeof v->tone);
  const glide *g = &s->g[G_NOISE];
  if (g->now == 0 && g->d == 0) return;
  for (int i = 0; i < n; i++) {
    uint32_t x = v->dice;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    v->dice = x;
    const float y = (float)(int32_t)x * (1 / 2147483648.0f) * (float)(g->now + g->d * per * (so_far + i + 1));
    if (out) out[i] += y;
    if (clean) clean[i] += y;
  }
}

/* Up to four voices' tones through their filters; while another type takes over, through both. */
static void voices_filtered(const synth *s, voice *const v[], int many, float x[][MOST], int n, int so_far)
{
  const int off = s->type == SYNTH_FILTER1_TYPE_OFF, was_off = s->was == SYNTH_FILTER1_TYPE_OFF;
  if (!s->turning && off) { for (int k = 0; k < many; k++) voice_tone(s, v[k], x[k], 0, n, so_far); return; }
  float clean[FILT_LANES][MOST], old[FILT_LANES][MOST];
  const float *in[FILT_LANES];
  float *now[FILT_LANES], *was[FILT_LANES];
  filt *f[2][FILT_LANES];
  osc_line g[FILT_LANES];
  for (int k = 0; k < many; k++) {
    voice_tone(s, v[k], !s->turning ? 0 : off ? x[k] : was_off ? old[k] : 0, clean[k], n, so_far);
    in[k] = clean[k]; now[k] = x[k]; was[k] = old[k];
    f[0][k] = &v[k]->f[0]; f[1][k] = &v[k]->f[1];
    g[k] = (osc_line){ v[k]->g, v[k]->dg };
  }
  if (!off) filt_run(f[0], many, s->type, in, now, n, so_far, g, &s->f[0], s->k_still);
  if (!s->turning) return;
  if (!was_off) filt_run(f[1], many, s->was, in, was, n, so_far, g, &s->f[1], s->k_still);
  const int whole = TURN * SYNTH_GRID * s->over, gone = whole - s->turning * SYNTH_GRID * s->over + so_far + 1;
  for (int k = 0; k < many; k++) for (int i = 0; i < n; i++) x[k][i] = old[k][i] + (x[k][i] - old[k][i]) * ((float)(gone + i) / (float)whole);
}

/* one voice's next n samples, x, under its envelope: added to out */
static void voice_add(const synth *s, voice *v, const float *x, float *out, int n)
{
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
    out[i] += x[i] * (float)v->y * v->level * v->fade;
  }
}

/* ---- fingers and controllers --------------------------------------------------------------------------------------- */
void synth_bend(synth *s, int ch, float v) { obey(s); if (ch >= 0 && ch < 16) s->ch[ch].bend = unit(v, -1); }
/* (the press and the slide are kept as MPE asks; they move something once there is a modulation matrix) */
void synth_press(synth *s, int ch, float v) { obey(s); if (ch >= 0 && ch < 16) s->ch[ch].press = unit(v, 0); }
void synth_slide(synth *s, int ch, float v) { obey(s); if (ch >= 0 && ch < 16) s->ch[ch].slide = unit(v, 0); }

static void clear_channel(channel *c) { *c = (channel){ .slide = 0.5f, .rpn_msb = 127, .rpn_lsb = 127 }; }

static void set_pedal(synth *s, int ch, int down)
{
  s->ch[ch].pedal = down;
  if (down) return;
  for (int i = 0; i < VOICES; i++)
    if (s->v[i].state == V_KEPT && (s->fingers || s->v[i].ch == ch)) let_go(s, &s->v[i], 0);
}

/* the registered parameters a controller sends when it is plugged in: 0 the bend range, 6 which channels are fingers */
static void rpn(synth *s, int ch, int v)
{
  const channel *c = &s->ch[ch];
  if (c->rpn_msb != 0) return;
  if (c->rpn_lsb == 0) {
    if (s->fingers && ch > s->fingers) return;    /* (another zone's range: the fingers here keep theirs) */
    take(s);
    put(s, s->fingers && ch > 0 ? I_PLAY_BEND_NOTE : I_PLAY_BEND_ALL, (float)v);
  } else if (c->rpn_lsb == 6 && ch == 15) {
    /* (an upper zone: its notes are fingers like the others here, but its first channel, the last there is, is none) */
    if (v > 0 && s->fingers == 15) s->fingers = 14;
  } else if (c->rpn_lsb == 6 && ch == 0) {
    take(s);
    s->fingers = v < 15 ? v : 15;
    for (int i = 0; i < VOICES; i++) if (s->v[i].state != V_NONE) s->v[i].state = V_LEFT;
    for (int i = 0; i < 16; i++) clear_channel(&s->ch[i]);
    put(s, I_PLAY_BEND_NOTE, 48);
    put(s, I_PLAY_BEND_ALL, 2);
  }
}

void synth_control(synth *s, int ch, int cc, int v)
{
  if (ch < 0 || ch > 15) return;
  obey(s);
  const int zone = !s->fingers || ch == 0;        /* (MPE: the pedal and "all sound off" on a finger's channel are nobody's) */
  switch (cc) {
  case 6: rpn(s, ch, v); break;
  case 64: if (zone) set_pedal(s, ch, v >= 64); break;
  case 74: synth_slide(s, ch, (float)v * (1 / 127.0f)); break;
  case 100: s->ch[ch].rpn_lsb = v; break;
  case 101: s->ch[ch].rpn_msb = v; break;
  case 98: case 99: s->ch[ch].rpn_msb = s->ch[ch].rpn_lsb = 127; break;       /* (what follows is for a parameter not registered) */
  case 120:
    if (!zone) break;
    for (int i = 0; i < VOICES; i++) {
      voice *n = &s->v[i];
      if (n->state != V_NONE && (s->fingers || n->ch == ch)) n->state = V_LEFT;
    }
    break;
  case 121:
    if (zone) set_pedal(s, ch, 0);
    for (int i = 0; i < 16; i++) if (i == ch || (s->fingers && ch == 0)) clear_channel(&s->ch[i]);
    break;
  case 123:
    for (int i = 0; i < VOICES; i++)
      if (s->v[i].state == V_HELD && (s->v[i].ch == ch || (s->fingers && ch == 0))) let_go(s, &s->v[i], pedal(s, s->v[i].ch));
    break;
  default: break;
  }
}

void synth_midi(synth *s, int status, int d1, int d2)
{
  const int ch = status & 15;
  d1 &= 127; d2 &= 127;
  switch (status & 0xF0) {
  case 0x80: synth_note_off(s, ch, d1, (float)d2 * (1 / 127.0f)); break;
  case 0x90: if (d2) synth_note_on(s, ch, d1, (float)d2 * (1 / 127.0f)); else synth_note_off(s, ch, d1, 64 / 127.0f); break;
  case 0xB0: synth_control(s, ch, d1, d2); break;
  case 0xD0: synth_press(s, ch, (float)d1 * (1 / 127.0f)); break;
  case 0xE0: { const int b = (d1 | d2 << 7) - 8192; synth_bend(s, ch, (float)b * (b < 0 ? 1 / 8192.0f : 1 / 8191.0f)); } break;
  default: break;
  }
}

/* ---- time ---------------------------------------------------------------------------------------------------------- */
static void silence(synth *s)
{
  for (int i = 0; s->ramping && i < SYNTH_PARAMS; i++) if (s->ramps[i].on) ramp_on(s, i, s->ramps[i].to);   /* (not left half way) */
  work_out(s);
  memset(s->v, 0, sizeof s->v);
  memset(s->ramps, 0, sizeof s->ramps);
  s->ramping = 0;
  s->down[0] = s->down[1] = (down){ 0 };
  s->ringing = 0;
  s->clock = 0;
  s->at = 0;
  s->born = 0;
  for (int i = 0; i < 16; i++) clear_channel(&s->ch[i]);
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
  to[G_CUTOFF] = sm_log2(s->p[I_FILTER1_CUTOFF]);
  to[G_RESONANCE] = s->p[I_FILTER1_RESONANCE] * 0.01;
  to[G_DRIVE] = s->p[I_FILTER1_DRIVE] * (3.32192809488736 / 20);
  to[G_KEYS] = s->p[I_FILTER1_KEYS] * 0.01;
}

/* what the voices' filters share, from here to the end of this SYNTH_GRID */
static osc_line line(const synth *s, double from, double to) { return (osc_line){ from, (to - from) / (SYNTH_GRID * s->over) }; }
static void share(synth *s)
{
  const glide *r = &s->g[G_RESONANCE], *d = &s->g[G_DRIVE];
  double far[2], drive[2];
  for (int e = 0; e < 2; e++) { far[e] = filt_far(r->now + r->d * SYNTH_GRID * e); drive[e] = sm_exp2(d->now + d->d * SYNTH_GRID * e); }
  for (int i = 0; i < 2; i++) {
    const int ladder = (i ? s->was : s->type) == SYNTH_FILTER1_TYPE_LOW_24;
    s->f[i].k = ladder ? line(s, filt_ladder(far[0]), filt_ladder(far[1])) : line(s, filt_damp(far[0]), filt_damp(far[1]));
    s->f[i].in = line(s, drive[0] / FILT_CEIL, drive[1] / FILT_CEIL);
    s->f[i].out = line(s, filt_tame(drive[0]), filt_tame(drive[1]));
  }
}

/* A voice struck this moment has made no sound yet: while none has, nobody hears a level jump, and they all do, so that
   a note never opens at a volume that was set before it. */
static void settle(synth *s)
{
  double to[GLIDES];
  goals(s, to);
  for (int i = 0; i < GLIDES; i++) s->g[i] = (glide){ to[i], 0 };
  const int other = s->type != (int)s->p[I_FILTER1_TYPE];
  s->type = (int)s->p[I_FILTER1_TYPE];
  s->turning = 0;
  share(s);
  for (int i = 0; i < VOICES; i++) {
    voice *v = &s->v[i];
    if (v->state == V_NONE) continue;
    v->g = cutoff_of(s, turns_of(s, v));
    v->dg = 0;
    if (other || (v->stage == E_ATTACK && v->y == 0)) v->f[0] = rested(s, v->dice);
  }
}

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
  double to[GLIDES];
  goals(s, to);
  for (int i = 0; i < GLIDES; i++) {
    const double way = to[i] - s->g[i].now;
    if (way < 1e-6 && way > -1e-6) s->g[i] = (glide){ to[i], 0 };
    else s->g[i].d = way * s->k_glide / SYNTH_GRID;
  }
  /* another type of filter: every voice begins it from rest while the one before it fades (a third waits its turn) */
  int turned = 1;
  if (!s->turning && s->type != (int)s->p[I_FILTER1_TYPE]) {
    s->was = s->type;
    s->type = (int)s->p[I_FILTER1_TYPE];
    s->turning = TURN;
  } else turned = 0;
  share(s);
  for (int i = 0; turned && i < VOICES; i++) { s->v[i].f[1] = s->v[i].f[0]; s->v[i].f[0] = rested(s, s->v[i].f[1].dice); }
  int any = 0;
  for (int i = 0; i < VOICES; i++) {
    voice *v = &s->v[i];
    if (v->state == V_NONE) continue;
    any = 1;
    if (v->state != V_LEFT) { tune(s, v, 0); continue; }
    for (int k = 0; k < OSCS; k++) v->o[k].dstep = 0;                /* (one fading out keeps its pitch) */
    v->dsine[OSC1] = v->dsine[OSC2] = v->dg = 0;
  }
  if (!any && s->ringing && down_quiet(&s->down[0]) && down_quiet(&s->down[1])) { s->down[0] = s->down[1] = (down){ 0 }; s->ringing = 0; }
}

/* a SYNTH_GRID is over: everything that moves in lines stands at the end of them */
static void arrive(synth *s)
{
  for (int i = 0; i < GLIDES; i++) s->g[i].now += s->g[i].d * SYNTH_GRID;
  for (int i = 0; i < VOICES; i++) {
    voice *v = &s->v[i];
    for (int k = 0; k < 2; k++) v->sine[k] += v->dsine[k] * (SYNTH_GRID * s->over);
    v->g += v->dg * (SYNTH_GRID * s->over);
  }
  if (s->turning) s->turning--;
}

void synth_render(synth *s, float *left, float *right, int32_t frames)
{
  obey(s);
  if (frames <= 0) return;
  atomic_fetch_add(&s->s_frames, (uint64_t)frames);
  float peak = 0;
  int sounding = 0;
  while (frames > 0) {
    if (!s->at) look(s);
    if (!heard(s)) settle(s);
    const int n = frames < SYNTH_GRID - s->at ? frames : SYNTH_GRID - s->at;
    const int m = n * s->over, so_far = s->at * s->over;
    float mix[MOST] = { 0 };
    sounding = 0;
    for (int i = 0; i < VOICES;) {
      voice *v[FILT_LANES];
      float x[FILT_LANES][MOST];
      int many = 0;
      for (; i < VOICES && many < FILT_LANES; i++) if (s->v[i].state != V_NONE) v[many++] = &s->v[i];
      if (!many) break;
      voices_filtered(s, v, many, x, m, so_far);
      for (int k = 0; k < many; k++) { voice_add(s, v[k], x[k], mix, m); sounding += v[k]->state != V_NONE; }
      s->ringing = 1;
    }
    /* (the master stands before the way down: what still rings there keeps the volume it was played at) */
    for (int c = 0; c < 2; c++) {
      float *out = c ? right : left, x[MOST];
      if (!s->ringing) { memset(out, 0, (size_t)n * sizeof *out); continue; }
      const osc_line g = { s->g[G_LEFT + c].now, s->g[G_LEFT + c].d / s->over };
      for (int i = 0; i < m; i++) x[i] = mix[i] * (float)(g.from + g.d * (so_far + i + 1));
      if (s->over == 1) memcpy(out, x, (size_t)n * sizeof *out);
      else for (int i = 0; i < n; i++) out[i] = down_run(&s->down[c], x[2 * i], x[2 * i + 1]);
      for (int i = 0; i < n; i++) { const float high = out[i] < 0 ? -out[i] : out[i]; if (high > peak) peak = high; }
    }
    left += n; right += n; frames -= n;
    s->clock += n;
    s->at += n;
    if (s->at == SYNTH_GRID) { s->at = 0; arrive(s); }
  }
  atomic_store(&s->s_voices, sounding);
  if (peak > atomic_load(&s->s_peak)) atomic_store(&s->s_peak, peak);
}

void synth_hush(synth *s) { atomic_store(&s->hush, 1); }

void synth_stats_read(synth *s, synth_stats *out)
{
  *out = (synth_stats){ atomic_load(&s->s_frames), atomic_load(&s->s_notes), atomic_load(&s->s_cut), atomic_load(&s->s_voices),
                        atomic_exchange(&s->s_peak, 0) };
}

/* ---- opening ------------------------------------------------------------------------------------------------------- */
int synth_set_rate(synth *s, double rate)
{
  if (!(rate >= SYNTH_RATE_MIN && rate <= SYNTH_RATE_MAX)) return 0;
  s->rate = rate;
  s->over = rate < OVER_BELOW ? OVER : 1;
  s->vrate = rate * s->over;
  s->fade_step = (float)(1 / (FADE_S * s->vrate));
  s->k_still = 1 - sm_exp2(-1.44269504088896 * 2 * 3.14159265358979 * FILT_CUT_HZ / s->vrate);
  s->k_glide = 1 - sm_exp2(-1.44269504088896 * SYNTH_GRID / (SMOOTH_S * rate));
  silence(s);
  take(s);
  work_out(s);
  return 1;
}

double synth_rate(const synth *s) { return s->rate; }

synth *synth_new(double rate)
{
  synth *s = calloc(1, sizeof *s);
  if (!s) return 0;
  for (int i = 0; i < SYNTH_PARAMS; i++) put(s, i, TABLE[i].start);
  s->fingers = 15;
  if (synth_set_rate(s, rate)) return s;
  free(s);
  return 0;
}

void synth_free(synth *s) { free(s); }
