/* GlowCore – a module in a slot of the player's (include/glow_agm.h).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky). */
#include "glow_engine.h"
#include "glow_agm.h"
#include "glow_synth.h"
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

_Static_assert(AGM_STEP == AG_SUB && AGM_BLOCK == AG_BLOCK, "a module's blocks are the engine's");
#define WAITING 256
#define SOCKETS 8
#define WORDS ((GLOW_AGM_ROWS + 31) / 32)
#define LOUDEST 64.0f                    /* (36 dB over full scale: past it, and what is no number, is not sound) */
typedef struct { int what, at, ch, note; float v; } word;
#define NO_LANE 0xffffu
typedef struct { uint32_t lane, row; float depth, is, told; } wire;   /* a cable, as the audio thread has it: is, what it adds now */
struct glow_agm {
  _Atomic int holders;                   /* the sound, and the hand */
  const agm_module *m;
  int nrows;
  glow_agm_row row[GLOW_AGM_ROWS];
  int macro[3];
  char name[128];
  agm_files files;
  /* the copy: the audio thread's while it plays */
  void *raw, *me;
  int32_t id_of[17], ids;                /* the note each channel holds (0: none) */
  float bend[17], press[17], slide[17];  /* the finger on each channel */
  float mac[3], rate, tempo, beat;       /* beat: the song's place at the next frame */
  int run, was_run, key, scale, root, chord, told;   /* the song; told: bit 0 the key, bit 1 the chord is to be told */
  int n; word w[WAITING];
  float spare[SOCKETS][2][AGM_BLOCK];    /* the outputs after the first */
  float came[2][AGM_BLOCK];              /* (an effect) what goes in */
  wire wire[GLOW_AGM_CABLES]; int wired; /* (wired: any of them may move a knob) */
  double wave;                           /* beats, for the waves, going on while the song stands */
  int outs, seat; glow_lanes *lanes;     /* what it says to the lanes; 0: it sits nowhere */
  /* between the threads */
  _Atomic uint64_t cable[GLOW_AGM_CABLES]; _Atomic int strung;   /* lane | row << 16 | the depth's bits << 32; strung: how many to look at */
  _Atomic float want[GLOW_AGM_ROWS]; _Atomic uint32_t turned[WORDS];
  _Atomic float light[AGM_SQUARES], view[AGM_VIEW];
  _Atomic int see_light, see_view, failed;
  _Atomic int song_run; _Atomic float song_tempo, song_beat;   /* the song as the last block had it, for a face that is watched */
};
static const float SILENCE[AGM_BLOCK];

static void tell(glow_agm *a, int what, int32_t id, int32_t index, float v)
{
  agm_event e = { what, 0, id, index, v };
  a->m->say(a->me, &e);
}
/* ---- knobs --------------------------------------------------------------------------------------------------------------- */
static float travel(const glow_agm_row *r, float v)
{
  if (!(r->max > r->min)) return 0;
  return r->log && r->min > 0 ? logf(v / r->min) / logf(r->max / r->min) : (v - r->min) / (r->max - r->min);
}
static float held_in(const glow_agm_row *r, float v)
{
  if (!(v >= r->min)) v = r->min;        /* (and what is no number) */
  if (v > r->max) v = r->max;
  return r->steps ? floorf(v + 0.5f) : v;
}
static float along(const glow_agm_row *r, float p) { return held_in(r, r->log && r->min > 0 ? r->min * powf(r->max / r->min, p) : r->min + (r->max - r->min) * p); }
/* what the cables add to a row, in parts of its travel */
static float pulled(const glow_agm *a, int row)
{
  float s = 0;
  for (int i = 0; i < GLOW_AGM_CABLES; i++) if (a->wire[i].is != 0 && a->wire[i].row == (uint32_t)row) s += a->wire[i].is;
  return s;
}
/* where a knob stands with the track's knobs and the cables over it */
static float stands(const glow_agm *a, int row)
{
  const glow_agm_row *r = &a->row[row];
  float v = atomic_load_explicit(&a->want[row], memory_order_relaxed);
  for (int m = 0; m < 3; m++) {
    if (a->macro[m] != row || a->mac[m] == 0) continue;
    float p = travel(r, v), k = a->mac[m];
    p = k < 0 ? p * (1 + k) : p + (1 - p) * k;
    v = along(r, p);
  }
  float more = a->wired ? pulled(a, row) : 0;
  return more == 0 ? v : along(r, travel(r, v) + more);
}
static void turn(glow_agm *a)            /* what the screens' thread turned since the last block */
{
  for (int i = 0; i < (a->nrows + 31) / 32; i++) {
    uint32_t bits = atomic_load_explicit(&a->turned[i], memory_order_relaxed);
    if (!bits) continue;
    bits = atomic_exchange_explicit(&a->turned[i], 0, memory_order_acquire);
    for (int b = 0; b < 32; b++) if (bits >> b & 1) tell(a, AGM_KNOB, 0, 32 * i + b, stands(a, 32 * i + b));
  }
}
/* ---- cables ---------------------------------------------------------------------------------------------------------------- */
static float chance(uint32_t n) { n = (n ^ n >> 15) * 0x2c1b3c6du; n = (n ^ n >> 12) * 0x297a2d39u; n ^= n >> 15; return (float)(n >> 8) / 8388608.0f - 1; }
static float comes(const glow_agm *a, uint32_t lane)
{
  if (lane < GLOW_LANES) return atomic_load_explicit(&a->lanes->v[lane], memory_order_relaxed);
  int k = (int)lane - GLOW_LANE_WAVE, w = k / GLOW_WAVES;
  double t = a->wave / (1 << k % GLOW_WAVES), n = floor(t); float p = (float)(t - n);
  return w == 0 ? sinf(6.2831853f * p) : w == 1 ? 2 * p - 1 : chance((uint32_t)(int64_t)n * 31u + (uint32_t)k);
}
/* before each block: the cables followed, each by itself and never at once (5 ms), so that one that is put in, pulled out or
   leaps moves its knob as a hand would */
static void pull(glow_agm *a, int n)
{
  int look = atomic_load_explicit(&a->strung, memory_order_acquire);
  a->wave = a->run ? a->beat : a->wave + n * a->tempo / (60.0 * a->rate);
  if (!a->lanes || (!look && !a->wired)) return;
  const float k = 1 - expf(-(float)n / (0.005f * a->rate));
  int busy = 0;
  for (int i = 0; i < GLOW_AGM_CABLES; i++) {
    wire *w = &a->wire[i];
    uint64_t c = atomic_load_explicit(&a->cable[i], memory_order_relaxed);
    uint32_t lane = (uint32_t)c & 0xffffu, row = (uint32_t)(c >> 16) & 0xffffu, bits = (uint32_t)(c >> 32);
    if (lane != NO_LANE && row != w->row) {             /* (another knob: the one it had is let go at once) */
      uint32_t had = w->row; int moved = w->is != 0 || w->told != 0;
      w->is = w->told = 0; w->row = row;
      if (moved) {
        float left = pulled(a, (int)had); int one = 0;     /* (another cable into it remembers what it was told) */
        for (int j = 0; j < GLOW_AGM_CABLES; j++) if (a->wire[j].row == had) { a->wire[j].told = one ? 0 : left; one = 1; }
        tell(a, AGM_KNOB, 0, (int32_t)had, stands(a, (int)had));
      }
    }
    w->lane = lane; memcpy(&w->depth, &bits, sizeof bits);
    float to = lane == NO_LANE ? 0 : comes(a, lane) * w->depth;
    w->is += (to - w->is) * k;
    if (fabsf(to - w->is) < 1e-5f) w->is = to;
    busy |= lane != NO_LANE || w->is != 0;
  }
  int was = a->wired; a->wired = busy;
  if (!busy && !was) return;
  for (int i = 0; i < GLOW_AGM_CABLES; i++) {           /* (told once for a knob, by the first of its cables) */
    wire *w = &a->wire[i]; int first = 1;
    for (int j = 0; j < i; j++) first &= a->wire[j].row != w->row;
    if (!first) continue;
    for (int j = i + 1; j < GLOW_AGM_CABLES; j++) if (a->wire[j].row == w->row) { w->told += a->wire[j].told; a->wire[j].told = 0; }   /* (one of them has it) */
    float s = pulled(a, (int)w->row);
    if (s == w->told || (s != 0 && fabsf(s - w->told) < 1e-4f)) continue;
    w->told = s; tell(a, AGM_KNOB, 0, (int32_t)w->row, stands(a, (int)w->row));
  }
}
void glow_agm_sit(glow_agm *a, glow_lanes *b, int seat) { a->seat = seat < 0 || seat >= GLOW_SEATS ? 0 : seat; a->lanes = seat < 0 || seat >= GLOW_SEATS ? 0 : b; }
int glow_agm_cable(glow_agm *a, int i, int lane, int row, float depth)
{
  if (i < 0 || i >= GLOW_AGM_CABLES || lane < 0 || lane >= GLOW_LANE_END || row < 0 || row >= a->nrows || a->row[row].steps) return 0;
  if (!(depth >= -1)) depth = -1;
  if (depth > 1) depth = 1;
  uint32_t bits; memcpy(&bits, &depth, sizeof bits);
  atomic_store_explicit(&a->cable[i], (uint64_t)bits << 32 | (uint64_t)row << 16 | (uint32_t)lane, memory_order_relaxed);
  atomic_store_explicit(&a->strung, 1, memory_order_release);
  return 1;
}
void glow_agm_uncable(glow_agm *a, int i)
{
  if (i < 0 || i >= GLOW_AGM_CABLES) return;
  uint64_t c = atomic_load_explicit(&a->cable[i], memory_order_relaxed);
  atomic_store_explicit(&a->cable[i], c | NO_LANE, memory_order_relaxed);
}
/* ---- what the player says to it (ag_engine.h ag_host), on the audio thread ----------------------------------------------- */
/* The player knows a note by its channel (one note each), a module by a number of its own. A finger's place that comes
   before the note is the note's from the start. */
static void hear(glow_agm *a, const word *w)
{
  int c = w->ch;
  if (w->what <= AGH_SLIDE && (c < 1 || c > 16)) return;
  switch (w->what) {
  case AGH_ON:
    if (a->id_of[c]) tell(a, AGM_NOTE_OFF, a->id_of[c], 0, 0.5f);
    a->ids = a->ids >= 0x3fffffff ? 1 : a->ids + 1;
    a->id_of[c] = a->ids;
    tell(a, AGM_NOTE_ON, a->ids, w->note, w->v);
    if (a->bend[c] != 0) tell(a, AGM_BEND, a->ids, 0, a->bend[c]);
    if (a->press[c] != 0) tell(a, AGM_PRESS, a->ids, 0, a->press[c]);
    if (a->slide[c] != 0) tell(a, AGM_SLIDE, a->ids, 0, a->slide[c]);
    break;
  case AGH_OFF:
    if (a->id_of[c]) tell(a, AGM_NOTE_OFF, a->id_of[c], 0, w->v);
    a->id_of[c] = 0;
    break;
  case AGH_BEND: a->bend[c] = w->v; if (a->id_of[c]) tell(a, AGM_BEND, a->id_of[c], 0, w->v); break;
  case AGH_PRESS: a->press[c] = w->v; if (a->id_of[c]) tell(a, AGM_PRESS, a->id_of[c], 0, w->v); break;
  case AGH_SLIDE: a->slide[c] = w->v; if (a->id_of[c]) tell(a, AGM_SLIDE, a->id_of[c], 0, w->v); break;
  case AGH_QUIET:
    for (int i = 0; i < 17; i++) { if (a->id_of[i]) tell(a, AGM_NOTE_OFF, a->id_of[i], 0, 0.5f); a->id_of[i] = 0; }
    tell(a, AGM_QUIET, 0, 0, 0);
    break;
  case AGH_MACRO:
    if (w->note < 0 || w->note > 2) break;
    a->mac[w->note] = w->v < -1 ? -1 : w->v > 1 ? 1 : w->v;
    if (a->macro[w->note] >= 0) tell(a, AGM_KNOB, 0, a->macro[w->note], stands(a, a->macro[w->note]));
    break;
  case AGH_TEMPO: a->tempo = w->v; tell(a, AGM_TEMPO, 0, 0, w->v); break;
  default: break;
  }
}
/* What is said waits for the block it is for, which is cut there: at the 32 frames it falls in, as a module's are. */
static void say(void *ctx, int what, int at, int ch, int note, float v)
{
  glow_agm *a = (glow_agm *)ctx;
  switch (what) {                         /* (the song's place is the whole block's: it goes before the notes) */
  case AGH_SONG: a->run = note; if (note) a->beat = v; return;
  case AGH_KEY: a->key = note; a->scale = ch; a->told |= 1; return;
  case AGH_CHORD: a->root = note; a->chord = ch; a->told |= 2; return;
  default: break;
  }
  if (a->n == WAITING) { for (int i = 0; i < a->n; i++) hear(a, &a->w[i]); a->n = 0; }   /* (more than any hand: at once) */
  at = at < 0 ? 0 : at & ~(AGM_STEP - 1);
  if (a->n && at < a->w[a->n - 1].at) at = a->w[a->n - 1].at;                            /* (in the order they were said) */
  a->w[a->n++] = (word){ what, at, ch, note, v };
}
static void no_notes_out(void *ctx, int socket, const agm_event *e) { (void)ctx; (void)socket; (void)e; }
static void play(glow_agm *a, const float *il, const float *ir, float *l, float *r, int n)
{
  const float *in[2 * SOCKETS]; float *out[2 * SOCKETS], control[SOCKETS] = { 0 }, light[AGM_SQUARES], view[AGM_VIEW];
  int sl = atomic_load_explicit(&a->see_light, memory_order_relaxed), sv = atomic_load_explicit(&a->see_view, memory_order_relaxed);
  for (int s = 0; s < 2 * SOCKETS; s++) { in[s] = SILENCE; out[s] = a->spare[s / 2][s & 1]; }
  in[0] = il; in[1] = ir; out[0] = l; out[1] = r;
  if (sl) memset(light, 0, sizeof light);
  if (sv) memset(view, 0, sizeof view);
  if (a->run) { tell(a, AGM_BEAT, 0, 0, a->beat); a->beat += (float)n * a->tempo / (60 * a->rate); }
  agm_io io = { sizeof io, n, in, out, control, a, no_notes_out, sl ? light : 0, sv ? view : 0 };
  a->m->render(a->me, &io);
  if (a->lanes && a->outs) glow_lane_say(a->lanes, a->seat, control, a->outs);
  if (sl) for (int i = 0; i < AGM_SQUARES; i++) atomic_store_explicit(&a->light[i], light[i], memory_order_relaxed);
  if (sv) {
    for (int i = 0; i < AGM_VIEW; i++) atomic_store_explicit(&a->view[i], view[i], memory_order_relaxed);
    atomic_store_explicit(&a->song_run, a->run, memory_order_relaxed); atomic_store_explicit(&a->song_tempo, a->tempo, memory_order_relaxed);
    atomic_store_explicit(&a->song_beat, a->beat, memory_order_relaxed);
  }
}
/* a block of it, from il and ir (0: silence): 1, or 0 when it is out of order (l and r are then to be made by others) */
static int block(glow_agm *a, const float *il, const float *ir, float *l, float *r, int n)
{
  if (atomic_load_explicit(&a->failed, memory_order_relaxed)) { a->n = 0; return 0; }
  pull(a, n);
  turn(a);
  if (a->told & 1) tell(a, AGM_KEY, a->scale, a->key, 0);
  if (a->told & 2) tell(a, AGM_CHORD, a->chord, a->root, 0);
  if (a->run != a->was_run) tell(a, a->run ? AGM_PLAY : AGM_STOP, 0, 0, 0);
  a->told = 0; a->was_run = a->run;
  int k = 0;
  for (int pos = 0; pos < n;) {
    while (k < a->n && a->w[k].at <= pos) hear(a, &a->w[k++]);
    int to = k < a->n && a->w[k].at < n ? a->w[k].at : n;
    play(a, il ? il + pos : SILENCE, ir ? ir + pos : SILENCE, l + pos, r + pos, to - pos);
    pos = to;
  }
  for (int i = k; i < a->n; i++) { a->w[i - k] = a->w[i]; a->w[i - k].at -= n; }
  a->n -= k;
  int bad = 0;
  for (int i = 0; i < n; i++) bad |= !(fabsf(l[i]) < LOUDEST) | !(fabsf(r[i]) < LOUDEST);
  if (bad) atomic_store_explicit(&a->failed, 1, memory_order_relaxed);
  return !bad;
}
/* one module that goes wrong must not take the others' sound with it: an instrument is then silent, an effect lets all through */
static void render(void *ctx, float *l, float *r, int n)
{
  if (!block((glow_agm *)ctx, 0, 0, l, r, n)) { memset(l, 0, (size_t)n * sizeof *l); memset(r, 0, (size_t)n * sizeof *r); }
}
static void effect(void *ctx, float *l, float *r, int n)
{
  glow_agm *a = (glow_agm *)ctx;
  memcpy(a->came[0], l, (size_t)n * sizeof *l); memcpy(a->came[1], r, (size_t)n * sizeof *r);
  if (!block(a, a->came[0], a->came[1], l, r, n)) { memcpy(l, a->came[0], (size_t)n * sizeof *l); memcpy(r, a->came[1], (size_t)n * sizeof *r); }
}
/* an effect tried out before anyone hears it: a second and a half of a made-up chord with gaps, a note on it. How much of
   a core it takes */
static float tried(glow_agm *a, float rate)
{
  float l[AGM_BLOCK], r[AGM_BLOCK], ph[3] = { 0, 0, 0 };
  const float hz[3] = { 110, 277, 659 }; const int blocks = (int)(1.5f * rate) / AGM_BLOCK;
  clock_t t0 = clock();
  for (int b = 0; b < blocks; b++) {
    if (b == blocks / 4) { say(a, AGH_ON, 0, 2, 36, 0.8f); say(a, AGH_PRESS, 0, 2, 0, 0.5f); }
    if (b == blocks / 2) say(a, AGH_OFF, 0, 2, 36, 0.5f);
    for (int i = 0; i < AGM_BLOCK; i++) {
      float x = 0;
      for (int k = 0; k < 3; k++) { ph[k] += hz[k] / rate; ph[k] -= floorf(ph[k]); x += 0.1f * (2 * ph[k] - 1); }
      l[i] = r[i] = b % 40 < 30 ? x : 0;
    }
    effect(a, l, r, AGM_BLOCK);
  }
  return (float)((double)(clock() - t0) / CLOCKS_PER_SEC / 1.5);
}
/* ---- a copy, from start to end -------------------------------------------------------------------------------------------- */
static void shut(glow_agm *a)
{
  if (a->me && a->m->close) a->m->close(a->me);
  free(a->raw); a->raw = a->me = 0;
}
/* made anew at this rate, silent: 1, or 0 (what was there stays) */
static int rate_of(void *ctx, float rate)
{
  glow_agm *a = (glow_agm *)ctx;
  const agm_files *f = &a->files;
  size_t n = a->m->size(rate, f);
  if (!n || n > (size_t)32 << 20) return 0;
  void *raw = calloc(1, n + 64);
  if (!raw) return 0;
  void *me = (void *)(((uintptr_t)raw + 63) & ~(uintptr_t)63);
  if (!a->m->open(me, rate, f) || (a->m->sound && !a->m->sound(me, a->name))) { if (a->m->close) a->m->close(me); free(raw); return 0; }
  shut(a);
  a->raw = raw; a->me = me; a->n = 0; a->rate = rate; a->tempo = 120; a->run = a->was_run = a->told = 0;
  memset(a->id_of, 0, sizeof a->id_of); memset(a->bend, 0, sizeof a->bend); memset(a->press, 0, sizeof a->press); memset(a->slide, 0, sizeof a->slide);
  atomic_store(&a->failed, 0);
  memset(a->wire, 0, sizeof a->wire); a->wired = 0; a->wave = 0;
  for (int i = 0; i < WORDS; i++) atomic_store(&a->turned[i], 0);
  for (int i = 0; i < a->nrows; i++) tell(a, AGM_KNOB, 0, i, stands(a, i));
  tell(a, AGM_TEMPO, 0, 0, 120);          /* (the engine says its own before the first block) */
  tell(a, AGM_KEY, 0xAB5, 0, 0);
  tell(a, AGM_CHORD, 0, 0, 0);
  return 1;
}
void glow_agm_drop(glow_agm *a) { if (a && atomic_fetch_sub(&a->holders, 1) == 1) { shut(a); free(a); } }
static void gone(void *ctx) { glow_agm_drop((glow_agm *)ctx); }
static const void *no_file(void *ctx, const char *name, size_t *bytes) { (void)ctx; (void)name; if (bytes) *bytes = 0; return 0; }
static void no_ahead(void *ctx, const void *from, size_t bytes) { (void)ctx; (void)from; (void)bytes; }

static glow_sound *refuse(glow_agm *a, char *why, size_t size, const char *w)
{
  if (why && size) snprintf(why, size, "%s", w);
  if (a) { atomic_store(&a->holders, 1); glow_agm_drop(a); }
  return 0;
}
static glow_sound *prepare(int fx, const glow_agm_kind *k, const glow_agm_sound *s, const agm_files *files, float rate, glow_agm **hand,
                           glow_tropic_made *made, char *why, size_t why_size)
{
  const agm_module *m = k->code;
  if (made) memset(made, 0, sizeof *made);
  if (why && why_size) why[0] = 0;
  if (hand) *hand = 0;
  if (!m || m->bytes < (int32_t)sizeof *m || m->abi != AGM_ABI || !m->size || !m->open || !m->say || !m->render) return refuse(0, why, why_size, "it is made for another version of the app");
  if (k->nrows < 0 || k->nrows > GLOW_AGM_ROWS || (k->nrows && !k->rows) || k->sound_out < 1 || k->sound_out > SOCKETS ||
      k->sound_in < 0 || k->sound_in > SOCKETS || k->control_out < 0 || k->control_out > SOCKETS || (fx && !k->sound_in)) return refuse(0, why, why_size, fx ? "it is no effect" : "it is no instrument");
  glow_agm *a = (glow_agm *)calloc(1, sizeof *a);
  if (!a) return refuse(0, why, why_size, "no memory");
  atomic_init(&a->holders, 1);
  a->m = m; a->nrows = k->nrows; a->outs = k->control_out;
  for (int i = 0; i < GLOW_AGM_CABLES; i++) atomic_init(&a->cable[i], NO_LANE);
  if (k->nrows) memcpy(a->row, k->rows, (size_t)k->nrows * sizeof *a->row);
  for (int i = 0; i < k->nrows; i++) atomic_init(&a->want[i], held_in(&a->row[i], s->knobs ? s->knobs[i] : a->row[i].def));
  for (int i = 0; i < 3; i++) a->macro[i] = s->macro[i] >= 0 && s->macro[i] < k->nrows && !k->rows[s->macro[i]].steps ? s->macro[i] : -1;
  snprintf(a->name, sizeof a->name, "%s", s->name);
  a->files = files ? *files : (agm_files){ sizeof a->files, 0, no_file, no_ahead };
  if (!rate_of(a, rate)) return refuse(a, why, why_size, "it does not open");
  /* brought to the level of the others, as TROPIC's are (glow_tropic.c) */
  ag_host h = { a, say, render, 1, fx ? effect : 0 };
  float load = 0;
  double lu = 0;
  if (fx) load = tried(a, rate); else lu = glow_host_loudness(&h, rate, 1.5, 0, &load);
  if (!fx && lu < -30 && rate_of(a, rate)) lu = glow_host_loudness(&h, rate, 6, 1, &load);
  if (atomic_load(&a->failed)) return refuse(a, why, why_size, "it makes something that is no sound");
  double gain = !fx && lu > -100 ? pow(10, (GLOW_HOST_LEVEL - lu) / 20) : 1;
  if (!(gain <= 16)) gain = 16;
  if (gain < 0.02) gain = 0.02;
  if (!rate_of(a, rate)) return refuse(a, why, why_size, "no memory");
  agb_sound b;
  memset(&b, 0, sizeof b);
  for (int i = 0; i < 3; i++) {
    const char *n = s->macro_name[i];
    if (a->macro[i] < 0) snprintf(b.mac[i], sizeof b.mac[i], "-");
    else if (n && n[0]) snprintf(b.mac[i], sizeof b.mac[i], "%.*s", (int)sizeof b.mac[i] - 1, n);
    else snprintf(b.mac[i], sizeof b.mac[i], "MACRO %d", i + 1);
  }
  for (int i = 0; i < 15 && s->name[i]; i++) b.name[i] = s->name[i] >= 32 && s->name[i] < 127 ? s->name[i] : ' ';
  b.cat = (uint8_t)s->cat; b.col[0] = s->col[0] & 0xffffffu; b.col[1] = s->col[1] & 0xffffffu;
  b.cut = 132; b.a = b.a2 = 0.002f; b.d = b.s = 1; b.r = 0.3f; b.d2 = 0.5f; b.r2 = 0.3f; b.gain = (float)gain;
  size_t bytes = sizeof *a + m->size(rate, &a->files);
  glow_sound *snd = glow_sound_host((const uint8_t *)&b, &h, bytes, rate_of, gone);
  if (!snd) return refuse(a, why, why_size, "no memory");
  if (made) { made->bytes = bytes; made->lufs = lu; made->gain = gain; made->load = load; }
  if (hand) { atomic_fetch_add(&a->holders, 1); *hand = a; }
  return snd;
}
glow_sound *glow_agm_prepare(const glow_agm_kind *k, const glow_agm_sound *s, const agm_files *files, float rate, glow_agm **hand,
                             glow_tropic_made *made, char *why, size_t why_size)
{ return prepare(0, k, s, files, rate, hand, made, why, why_size); }
glow_sound *glow_agm_prepare_effect(const glow_agm_kind *k, const glow_agm_sound *s, const agm_files *files, float rate, glow_agm **hand,
                                    glow_tropic_made *made, char *why, size_t why_size)
{ return prepare(1, k, s, files, rate, hand, made, why, why_size); }
/* ---- the hand -------------------------------------------------------------------------------------------------------------- */
void glow_agm_knob(glow_agm *a, int row, float v)
{
  if (row < 0 || row >= a->nrows) return;
  atomic_store_explicit(&a->want[row], held_in(&a->row[row], v), memory_order_relaxed);
  atomic_fetch_or_explicit(&a->turned[row / 32], 1u << (row & 31), memory_order_release);
}
float glow_agm_knob_at(const glow_agm *a, int row) { return row < 0 || row >= a->nrows ? 0 : atomic_load_explicit(&a->want[row], memory_order_relaxed); }
void glow_agm_light(const glow_agm *a, float *to) { for (int i = 0; i < AGM_SQUARES; i++) to[i] = atomic_load_explicit(&a->light[i], memory_order_relaxed); }
void glow_agm_view(const glow_agm *a, float *to) { for (int i = 0; i < AGM_VIEW; i++) to[i] = atomic_load_explicit(&a->view[i], memory_order_relaxed); }
void glow_agm_watch(glow_agm *a, int light, int view)
{
  atomic_store_explicit(&a->see_light, light != 0, memory_order_relaxed);
  atomic_store_explicit(&a->see_view, view != 0, memory_order_relaxed);
}
int glow_agm_failed(const glow_agm *a) { return atomic_load_explicit(&a->failed, memory_order_relaxed); }
void glow_agm_song(const glow_agm *a, glow_song *to)
{
  to->playing = atomic_load_explicit(&a->song_run, memory_order_relaxed); to->tempo = atomic_load_explicit(&a->song_tempo, memory_order_relaxed);
  to->beat = atomic_load_explicit(&a->song_beat, memory_order_relaxed);
  if (!(to->tempo > 0)) to->tempo = 120;
}

/* ---- a face the module draws itself ------------------------------------------------------------------------------------------ */
#include "../../modules/kit/list.h"
struct glow_face {
  const agm_face *face; int nrows, pictures, words; float height;
  float *lo, *hi; unsigned char *steps;
  void *kept, *keep; agm_draw *draw; float *xy;      /* kept: as it came from calloc; keep: 16-byte aligned, inside it */
  agm_list list; agm_stage stage;
};
glow_face *glow_face_open(const agm_face *face, const glow_agm_row *rows, int nrows, int pictures, int words, float height)
{
  if (!face || face->bytes != (int)sizeof *face || !face->draw || face->keep < 0 || face->keep > AGM_KEEP || nrows < 0 || nrows > GLOW_AGM_ROWS || (nrows && !rows)) return 0;
  glow_face *f = calloc(1, sizeof *f);
  if (!f) return 0;
  f->face = face; f->nrows = nrows; f->pictures = pictures < 0 ? 0 : pictures; f->words = words < 0 ? 0 : words; f->height = height;
  f->lo = calloc((size_t)nrows + 1, sizeof *f->lo); f->hi = calloc((size_t)nrows + 1, sizeof *f->hi); f->steps = calloc((size_t)nrows + 1, 1);
  f->draw = calloc(AGM_DRAWS, sizeof *f->draw); f->xy = calloc(2 * AGM_CORNERS, sizeof *f->xy);
  f->kept = calloc(1, (size_t)face->keep + 32);
  if (!f->lo || !f->hi || !f->steps || !f->draw || !f->xy || !f->kept) { glow_face_close(f); return 0; }
  f->keep = (void *)(((uintptr_t)f->kept + 15) & ~(uintptr_t)15);
  for (int i = 0; i < nrows; i++) { f->lo[i] = rows[i].min; f->hi[i] = rows[i].max; f->steps[i] = rows[i].steps != 0; }
  agm_stage_start(&f->stage);
  return f;
}
void glow_face_close(glow_face *f)
{
  if (!f) return;
  free(f->lo); free(f->hi); free(f->steps); free(f->draw); free(f->xy); free(f->kept); free(f);
}
int glow_face_frame(glow_face *f, const float *row, const float *view, const glow_song *song, double time, float step, int calm)
{
  agm_look now = { sizeof now, calm != 0, (float)time, step >= 0 && step < 1 ? step : 0, f->height, f->nrows, row, view, 0, 0,
                   song ? song->playing != 0 : 0, song && song->tempo > 0 ? song->tempo : 120, song && song->beat == song->beat ? song->beat : 0 };
  f->list = (agm_list){ sizeof f->list, AGM_DRAWS, 0, f->draw, AGM_CORNERS, 0, f->xy };
  agm_frame(&f->stage, f->face, f->keep, &now, &f->list, f->pictures, f->words, f->lo, f->hi);
  return f->list.count;
}
const agm_draw *glow_face_list(const glow_face *f) { return f->draw; }
const float *glow_face_corners(const glow_face *f, int *count) { if (count) *count = f->list.corners; return f->xy; }
int glow_face_turned(const glow_face *f, int n, float *v)
{
  if (n < 0 || n >= f->stage.seen.sets) return -1;
  const agm_turn *t = &f->stage.seen.set[n];
  *v = f->steps[t->row] ? floorf(t->v + 0.5f) : t->v;
  return t->row;
}
int glow_face_handle(const glow_face *f, int n, float *box, int *rows, int *steps)
{
  if (n < 0 || n >= f->stage.seen.hands) return 0;
  const agm_hand *h = &f->stage.seen.hand[n];
  box[0] = h->x; box[1] = h->y; box[2] = h->w; box[3] = h->h; rows[0] = h->row[0]; rows[1] = h->row[1]; *steps = h->steps;
  return 1;
}
int glow_face_down(glow_face *f, int who, float x, float y, double time, const float *row) { return agm_down(&f->stage, who, x, y, time, row); }
void glow_face_moved(glow_face *f, int who, float x, float y) { agm_moved(&f->stage, who, x, y); }
int glow_face_up(glow_face *f, int who, double time, int lost, int *rows)
{
  const agm_did did = agm_up(&f->stage, who, time, lost);
  rows[0] = did.row[0]; rows[1] = did.did == AGM_DID_HOME && did.rows > 1 ? did.row[1] : -1;
  return did.did;
}
float glow_face_stepped(const glow_face *f, int row, float v) { return row < 0 || row >= f->nrows ? v : agm_stepped(v, f->lo[row], f->hi[row]); }
void glow_face_faults(const glow_face *f, int *dropped, int *full) { *dropped = f->stage.seen.dropped; *full = f->stage.seen.full; }
