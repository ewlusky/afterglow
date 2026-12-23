/* synth.c - SynthCore: notes, voices and time (include/synthcore.h says what it is for).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * What stands here for good is the frame: events that are heard on their own frame, parameters that any thread may
 * set, MPE's rules, stealing without a click. What a voice plays is one plain sine for now: the oscillators, filters
 * and modulation come next, in its place (voice_add).
 *
 * Time. Whatever is looked at now and then (parameters, bends, the master's gain) is looked at every SYNTH_GRID frames
 * counted from the start, never at the borders of a host's buffer; whatever runs, runs frame by frame. So a render can
 * be cut anywhere and gives the same sound to the last bit. */
#include "synth_int.h"
#include "synth_math.h"
#include <stdlib.h>

#define FADE_S 0.003            /* a stolen note's way out */
#define SMOOTH_S 0.010          /* the master's gain goes to a new value like a capacitor of this time */
#define VOICE_GAIN 0.25f        /* one voice at full strike: room for a chord */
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
  s->k_attack = k_of(ATTACK_TURNS, s->p[I_AMP_ATTACK], s->rate);
  s->k_decay = k_of(FALL_TURNS, s->p[I_AMP_DECAY], s->rate);
  s->k_release = k_of(FALL_TURNS, s->p[I_AMP_RELEASE], s->rate);
  s->sustain = s->p[I_AMP_SUSTAIN] * 0.01;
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

static double step_of(const synth *s, const voice *v)
{
  const float own = v->state == V_HELD ? finger_bend(s, v->ch) : v->own;
  const float all = s->ch[s->fingers ? 0 : v->ch].bend * s->p[I_PLAY_BEND_ALL];
  double turns = 440 * sm_exp2((v->key - 69 + (double)own + all) / 12) / s->rate;
  if (turns > 0.49) turns = 0.49;
  return turns * 4294967296.0;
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
  v->step = step_of(s, v);
  atomic_fetch_add(&s->s_notes, 1);
}

void synth_note_off(synth *s, int ch, int key, float lift)
{
  (void)lift;                                     /* (moves nothing yet) */
  for (int i = 0; i < VOICES; i++)
    if (s->v[i].state == V_HELD && s->v[i].ch == ch && s->v[i].key == key) let_go(s, &s->v[i], pedal(s, ch));
}

/* one voice's next n frames, added to out */
static void voice_add(synth *s, voice *v, float *out, int n)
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
    out[i] += sm_sine(v->phase) * (float)v->y * v->level * v->fade;
    v->phase += (uint32_t)(int64_t)v->step;
    v->step += v->dstep;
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
  s->clock = 0;
  s->at = 0;
  s->born = 0;
  for (int i = 0; i < 16; i++) clear_channel(&s->ch[i]);
}

/* Where the master's gain is going. A voice struck this moment has made no sound yet: while none has, nobody hears the
   gain jump, and it does, so that a note never opens at a volume that was set before it. */
static void master(synth *s, float to[2])
{
  const float volume = s->p[I_MASTER_VOLUME], balance = s->p[I_MASTER_BALANCE] * 0.01f;
  const float gain = volume <= TABLE[I_MASTER_VOLUME].min ? 0 : (float)sm_exp2(volume * (3.32192809488736 / 20));   /* log2(10) / 20 */
  to[0] = balance > 0 ? gain * (1 - balance) : gain;
  to[1] = balance < 0 ? gain * (1 + balance) : gain;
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
  for (int i = 0; i < VOICES; i++) {
    voice *v = &s->v[i];
    if (v->state != V_NONE) v->dstep = v->state == V_LEFT ? 0 : (step_of(s, v) - v->step) / SYNTH_GRID;     /* (one fading out keeps its pitch) */
  }
  float to[2];
  master(s, to);
  const float k = (float)(1 - sm_exp2(-1.44269504088896 * SYNTH_GRID / (SMOOTH_S * s->rate)));
  for (int c = 0; c < 2; c++) {
    const float way = to[c] > s->gain[c] ? to[c] - s->gain[c] : s->gain[c] - to[c];
    if (way < 1e-6f) { s->gain[c] = to[c]; s->dgain[c] = 0; }
    else s->dgain[c] = (to[c] - s->gain[c]) * k / SYNTH_GRID;
  }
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
    if (!heard(s)) { master(s, s->gain); s->dgain[0] = s->dgain[1] = 0; }
    const int n = frames < SYNTH_GRID - s->at ? frames : SYNTH_GRID - s->at;
    float mono[SYNTH_GRID] = { 0 };
    sounding = 0;
    for (int i = 0; i < VOICES; i++) {
      if (s->v[i].state == V_NONE) continue;
      voice_add(s, &s->v[i], mono, n);
      sounding += s->v[i].state != V_NONE;
    }
    for (int i = 0; i < n; i++) {
      const float l = mono[i] * s->gain[0], r = mono[i] * s->gain[1];
      s->gain[0] += s->dgain[0]; s->gain[1] += s->dgain[1];
      left[i] = l; right[i] = r;
      const float al = l < 0 ? -l : l, ar = r < 0 ? -r : r;
      if (al > peak) peak = al;
      if (ar > peak) peak = ar;
    }
    left += n; right += n; frames -= n;
    s->clock += n;
    s->at = (s->at + n) % SYNTH_GRID;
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
  s->fade_step = (float)(1 / (FADE_S * rate));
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
