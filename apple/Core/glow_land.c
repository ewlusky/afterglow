/* GlowCore – the land of a sound while it is played (include/glow_land.h).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky). */
#include "glow_engine.h"
#include "glow_land.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define COLS GLOW_LAND_COLUMNS
#define EARS 4                          /* the copies: as it is played, and without ... */
enum { ALL, NO_PRESS, NO_SLIDE, NO_REST };
#define N 4096                          /* the window: 85 ms at 48 kHz */
#define BLOCK 128
#define VOICES 24
#define FLOOR (-84.0f)                  /* dB: the ground */
#define TILT 20.0f                      /* dB more at the right edge: about how much less of it there is in music */
#define KEEP 0.35f                      /* of the picture before, in each new one */
#define MOST 0.1f                       /* seconds made up for at once, at most: after a pause the land goes on from now */

typedef struct { float re, im; } cpx;
typedef struct { int age, note, ch, held; } seen;

struct glow_land {
  const glow_engine *e[EARS]; int copy[EARS], ears;       /* ears: how many of them play (1: an instrument of its own) */
  float sr;
  int sound; glow_sound *mine;
  float knobs[3]; glow_way ways[GLOW_TOUCHES];
  float sent[EARS][20];                 /* the twenty knobs as each copy has them */
  seen v[VOICES]; int began;            /* what each of the player's voices was when it was last looked at; began: it has been */
  float hand[GLOW_TOUCHES]; int held;
  float used[GLOW_TOUCHES];             /* seconds since the hand last did each (pressing, gliding, sliding) */
  float since, quiet, owed;             /* seconds since a note began, of silence; frames owed */
  float ring[EARS][N]; int at;
  float mag[EARS][N / 2];
  float col[EARS][COLS];
  float high[COLS], less[COLS]; uint8_t who[COLS];        /* what is shown, on its way to what is */
  float win[N]; cpx turn[N / 2], x[N];
  float hz[COLS];
};

static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }

/* ---- what a hand does ------------------------------------------------------------------------------------------- */
void glow_ways_add(const glow_way *ways, const float *hand, int without, float *add)
{
  memset(add, 0, 20 * sizeof *add);
  for (int t = 0; t < GLOW_TOUCHES; t++) {
    static const int own[GLOW_TOUCHES] = { AGK_STRIKE, AGK_PRESS, AGK_GLIDE, AGK_SLIDE, AGK_LIFT };
    const glow_way w = ways[t];
    if (w.to < 0) { add[own[t]] += clampf(w.amount, -1.0f, 1.0f); continue; }
    if (w.to >= 20) continue;
    /* (sent somewhere else a touch leaves the sound alone; a glide still bends the note, for that is the finger's place) */
    if (t != GLOW_GLIDE) add[own[t]] -= 1.0f;
    if (t == without) continue;
    const float v = t == GLOW_GLIDE ? fabsf(hand[t]) / 3.0f : fabsf(hand[t]);
    add[w.to] += clampf(v, 0.0f, 1.0f) * clampf(w.amount, 0.0f, 1.0f);
  }
  for (int k = 0; k < 20; k++) add[k] = clampf(add[k], -1.0f, 1.0f);
}

/* a voice of the picture (glue.c g_snap: track, note, pitch, press, slide, how loud, -, the hand: ag_engine.h v_hand) */
typedef struct { int age, held, note; float force, bend, press, slide; } voice_t;
static int voice_of(const float *p, int track, voice_t *v)
{
  if ((int)p[0] != track || p[1] < 0 || (p[5] <= 0.0f && p[7] <= 0.0f)) return 0;
  const int k = (int)p[7];
  v->age = k >> 1; v->held = k & 1; v->force = clampf((p[7] - (float)k) * (1.0f / 0.98f), 0.0f, 1.0f);
  v->note = (int)p[1]; v->bend = p[2] - p[1]; v->press = p[3]; v->slide = p[4];
  return 1;
}
int glow_hand_of(const float *voices, int n, int track, float *hand)
{
  int held = 0, newest = 0;
  memset(hand, 0, GLOW_TOUCHES * sizeof *hand);
  for (int i = 0; i < n; i++) {
    voice_t v;
    if (!voice_of(voices + GLOW_SNAP_VOICE * i, track, &v)) continue;
    if (!v.held) { if (v.force > hand[GLOW_LIFT]) hand[GLOW_LIFT] = v.force; continue; }
    if (v.force > hand[GLOW_STRIKE]) hand[GLOW_STRIKE] = v.force;
    if (v.press > hand[GLOW_PRESSING]) hand[GLOW_PRESSING] = v.press;
    if (!held || ((v.age - newest) & 4095) < 2048) { newest = v.age; hand[GLOW_GLIDE] = v.bend; hand[GLOW_SLIDE] = v.slide; }
    held++;
  }
  if (held) hand[GLOW_LIFT] = 0;                            /* (a lift is the last finger's) */
  return held;
}

/* ---- the copies --------------------------------------------------------------------------------------------------- */
static void tell(glow_land *l, int i, int status, int d1, int d2) { l->e[i]->g_midi_pad(status, d1, d2); }
static int midi7(float v) { const int q = (int)(v * 127.0f + 0.5f); return q < 0 ? 0 : q > 127 ? 127 : q; }

static void moves(glow_land *l, const voice_t *v, int ch)
{
  for (int i = 0; i < l->ears; i++) {
    const int q = (int)clampf(8192.0f + (i == NO_REST ? 0.0f : v->bend) * (8192.0f / 48.0f) + 0.5f, 0.0f, 16383.0f);
    tell(l, i, 0xE0 | ch, q & 127, q >> 7);
    tell(l, i, 0xB0 | ch, 74, (int)(64.5f + 63.0f * (i == NO_SLIDE ? 0.0f : clampf(v->slide, -1.0f, 1.0f))));
    tell(l, i, 0xD0 | ch, midi7(i == NO_PRESS ? 0.0f : v->press), 0);
  }
}
static void begins(glow_land *l, const voice_t *v, int ch)
{
  moves(l, v, ch);
  for (int i = 0; i < l->ears; i++) { const int q = midi7(i == NO_REST ? 0.4f : v->force); tell(l, i, 0x90 | ch, v->note, q ? q : 1); }
  l->since = 0;
}
static void ends(glow_land *l, int note, int ch, float lift)
{
  for (int i = 0; i < l->ears; i++) { const int q = midi7(i == NO_REST ? 0.5f : lift); tell(l, i, 0x80 | ch, note, q ? q : 1); }
}
static int channel(const glow_land *l)                      /* one that no finger of ours is on */
{
  int used = 0;
  for (int i = 0; i < VOICES; i++) if (l->v[i].held) used |= 1 << l->v[i].ch;
  for (int c = 1; c < 16; c++) if (!(used >> c & 1)) return c;
  return 0;
}

void glow_land_follow(glow_land *l, const float *voices, int n, int track)
{
  if (n > VOICES) n = VOICES;
  l->held = glow_hand_of(voices, n, track, l->hand);
  for (int i = 0; i < n; i++) {
    voice_t v; seen *s = &l->v[i];
    if (!voice_of(voices + GLOW_SNAP_VOICE * i, track, &v)) { if (s->held) { ends(l, s->note, s->ch, 0.5f); s->held = 0; } s->age = -1; continue; }
    if (s->age != v.age || s->note != v.note) {
      seen old = *s;
      s->age = v.age; s->note = v.note;
      if (v.held || l->began) {                             /* (what rang out already when the page was opened is let be) */
        /* (not the channel of the note before, which is let go below: the same note struck again would go with it) */
        int ch = channel(l);
        if (!ch && old.held) { ends(l, old.note, old.ch, 0.5f); old.held = 0; ch = old.ch; }
        s->held = 0;
        if (ch) {
          s->ch = ch; begins(l, &v, ch);
          if (v.held) s->held = 1; else ends(l, v.note, ch, v.force);      /* (a tap that was over before anybody looked) */
        }
      }
      else s->held = 0;
      if (old.held) ends(l, old.note, old.ch, 0.5f);        /* (behind the new one: a sound of one voice goes over to it) */
    } else if (s->held && v.held) moves(l, &v, s->ch);
    else if (s->held) { ends(l, s->note, s->ch, v.force); s->held = 0; }
  }
  l->began = 1;
}

static void shapes(glow_land *l, int i)                     /* the twenty knobs of a copy, where the hand has them now */
{
  static const int WITHOUT[EARS] = { -1, GLOW_PRESSING, GLOW_SLIDE, -1 };
  float add[20], hand[GLOW_TOUCHES];
  memcpy(hand, l->hand, sizeof hand);
  if (i == NO_REST) hand[GLOW_STRIKE] = hand[GLOW_GLIDE] = hand[GLOW_LIFT] = 0;
  glow_ways_add(l->ways, hand, WITHOUT[i], add);
  for (int k = 0; k < 20; k++) if (fabsf(add[k] - l->sent[i][k]) > 0.002f || (add[k] == 0) != (l->sent[i][k] == 0)) { l->sent[i][k] = add[k]; l->e[i]->g_set(GS_SHAPE, k << 2, add[k]); }
}

static void fresh(glow_land *l)                             /* every copy as the program found it, with the sound on it */
{
  for (int i = 0; i < EARS; i++) {
    const glow_engine *e = l->e[i];
    glow_copy_again_(l->copy[i]);
    e->g_init(l->sr);
    e->g_set(GS_PRESS, 0, GLOW_APPS_PRESS);
    e->g_set(GS_LEVEL, 0, 0.62f); e->g_set(GS_VOLUME, 0, 0.8f); e->g_set(GS_SPACE, 0, 0.5f);
    memset(l->sent[i], 0, sizeof l->sent[i]);
  }
  for (int i = 0; i < VOICES; i++) { l->v[i].age = -1; l->v[i].held = 0; }
  memset(l->ring, 0, sizeof l->ring); memset(l->mag, 0, sizeof l->mag);
  memset(l->hand, 0, sizeof l->hand);
  l->began = l->held = l->at = 0; l->since = l->quiet = 9.0f; l->owed = 0;
  for (int t = 0; t < GLOW_TOUCHES; t++) l->used[t] = 9.0f;
  l->ears = EARS;
}
static void dressed(glow_land *l)
{
  for (int i = 0; i < l->ears; i++) for (int k = 0; k < 3; k++) l->e[i]->g_set(GS_MACRO, k << 2, l->knobs[k]);
}

int glow_land_sound(glow_land *l, int sound, glow_sound *mine)
{
  glow_sound *old = l->mine;
  int ok = 1, n = sound;
  fresh(l);                                                 /* (no copy holds the old one any more) */
  if (old) glow_sound_free(old);
  l->mine = 0;
  if (sound < 0) {
    if (!mine) return 0;
    if (glow_sound_alone_(mine)) l->ears = 1;
    for (int i = 0; i < l->ears; i++) ok &= glow_copy_slot_(l->e[i], 0, mine, l->sr) != 0;
    if (!ok) { fresh(l); glow_sound_free(mine); return 0; }
    l->mine = mine;
    n = l->e[0]->names.g_builtin_count();
  } else if (mine) glow_sound_free(mine);
  l->sound = n;
  for (int i = 0; i < l->ears; i++) l->e[i]->g_set(GS_SOUND, 0, (float)n);
  dressed(l);
  return l->ears == EARS ? 1 : 2;
}
void glow_land_knobs(glow_land *l, const float *knobs, const glow_way *ways)
{
  memcpy(l->knobs, knobs, sizeof l->knobs); memcpy(l->ways, ways, sizeof l->ways);
  dressed(l);
}

glow_land *glow_land_open(float sr)
{
  glow_land *l = (glow_land *)calloc(1, sizeof *l);
  if (!l || !(sr >= 8000.0f && sr <= 192000.0f)) { free(l); return 0; }
  for (int i = 0; i < EARS; i++) if (!(l->e[i] = glow_copy_take_(&l->copy[i]))) { while (i--) glow_copy_give_(l->copy[i]); free(l); return 0; }
  l->sr = sr;
  for (int i = 0; i < N; i++) { const float a = 6.2831853f * (float)i / N; l->win[i] = 0.42f - 0.5f * cosf(a) + 0.08f * cosf(2 * a); }
  for (int i = 0; i < N / 2; i++) { const float a = -6.2831853f * (float)i / N; l->turn[i].re = cosf(a); l->turn[i].im = sinf(a); }
  for (int c = 0; c < COLS; c++) l->hz[c] = 440.0f * powf(2.0f, ((float)GLOW_LAND_LOW - 69.0f) / 12.0f + (float)GLOW_LAND_OCTAVES * (float)c / (COLS - 1));
  for (int k = 0; k < 3; k++) l->knobs[k] = 0.5f;
  for (int t = 0; t < GLOW_TOUCHES; t++) l->ways[t].to = -1;
  glow_land_sound(l, 0, 0);
  return l;
}
void glow_land_close(glow_land *l)
{
  for (int i = 0; i < EARS; i++) { glow_copy_again_(l->copy[i]); glow_copy_give_(l->copy[i]); }
  if (l->mine) glow_sound_free(l->mine);
  free(l);
}

/* ---- how loud it is at every pitch --------------------------------------------------------------------------------- */
static void fft(cpx *x, const cpx *turn)
{
  for (int i = 1, j = 0; i < N; i++) {
    int bit = N >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) { const cpx t = x[i]; x[i] = x[j]; x[j] = t; }
  }
  for (int len = 2; len <= N; len <<= 1) for (int i = 0, step = N / len; i < N; i += len) for (int k = 0; k < len / 2; k++) {
    const cpx w = turn[k * step], a = x[i + k], b = x[i + k + len / 2], v = { b.re * w.re - b.im * w.im, b.re * w.im + b.im * w.re };
    x[i + k].re = a.re + v.re; x[i + k].im = a.im + v.im;
    x[i + k + len / 2].re = a.re - v.re; x[i + k + len / 2].im = a.im - v.im;
  }
}
static float db(float m) { return m > 1e-6f ? 20.0f * log10f(m) : -120.0f; }
/* each column in dB. Where two steps of the transform lie further apart than two columns, a smooth line goes through them */
static void columns(const glow_land *l, const float *m, float *out)
{
  const float step = l->sr / N;
  for (int c = 0; c < COLS; c++) {
    const float a = l->hz[c] / step, b = l->hz[c + 1 < COLS ? c + 1 : c] / step;
    float v = -120.0f;
    int k = (int)a;
    if (k > N / 2 - 3) { out[c] = -120.0f; continue; }
    if (b - a < 1.5f) {
      const float t = a - (float)k, p0 = db(m[k ? k - 1 : 0]), p1 = db(m[k]), p2 = db(m[k + 1]), p3 = db(m[k + 2]);
      v = p1 + 0.5f * t * (p2 - p0 + t * (2 * p0 - 5 * p1 + 4 * p2 - p3 + t * (3 * (p1 - p2) + p3 - p0)));
    } else for (; (float)k <= b && k < N / 2; k++) { const float d = db(m[k]); if (d > v) v = d; }
    out[c] = (v > -120.0f ? v : -120.0f) + TILT * (float)c / COLS;
  }
}
static void look(glow_land *l, float keep)                  /* two copies to a transform: one is its real part, one its imaginary one */
{
  for (int i = 0; i < l->ears; i += 2) {
    const int two = i + 1 < l->ears;
    for (int k = 0; k < N; k++) { const int p = (l->at + k) & (N - 1); l->x[k].re = l->ring[i][p] * l->win[k]; l->x[k].im = two ? l->ring[i + 1][p] * l->win[k] : 0.0f; }
    fft(l->x, l->turn);
    for (int k = 0; k < N / 2; k++) {
      const cpx p = l->x[k], q = l->x[(N - k) & (N - 1)];
      const float ar = 0.5f * (p.re + q.re), ai = 0.5f * (p.im - q.im), br = 0.5f * (p.im + q.im), bi = 0.5f * (q.re - p.re);
      l->mag[i][k] = keep * l->mag[i][k] + (1 - keep) * sqrtf(ar * ar + ai * ai) * (1.0f / N);
      if (two) l->mag[i + 1][k] = keep * l->mag[i + 1][k] + (1 - keep) * sqrtf(br * br + bi * bi) * (1.0f / N);
    }
  }
  for (int i = 0; i < l->ears; i++) columns(l, l->mag[i], l->col[i]);
}
static float height(float d) { const float u = clampf((d - FLOOR) / 62.0f, 0.0f, 1.12f); return u * u * (1.55f - 0.55f * u); }
static void evened(float *v) { float p = v[0]; for (int k = 0; k < COLS - 1; k++) { const float a = v[k]; v[k] = 0.25f * p + 0.5f * a + 0.25f * v[k + 1]; p = a; } }

/* a row: how high, how high without the touch that adds most there, and which that is. What the third silent copy has less is the
   strike's while it is fresh, the lift's once no finger is left, else the glide's, when there is one */
#define FADES 0.6f                      /* seconds after which a touch that is over is no longer named: what it left behind in the
                                           sound (where a wobble is in its round) is the sound's own again */
static float still_on(const glow_land *l, int t) { return clampf(1.0f - l->used[t] / FADES, 0.0f, 1.0f); }
static void row(const glow_land *l, float *high, float *less, uint8_t *who)
{
  const int rest = !l->held ? GLOW_LIFT : l->since < 0.35f ? GLOW_STRIKE : GLOW_GLIDE;
  const float part[EARS] = { 0, still_on(l, GLOW_PRESSING), still_on(l, GLOW_SLIDE), rest == GLOW_STRIKE ? 1.0f - l->since / 0.35f : rest == GLOW_LIFT ? 1.0f : still_on(l, GLOW_GLIDE) };
  for (int c = 0; c < COLS; c++) {
    const float h = height(l->col[ALL][c]);
    high[c] = less[c] = h; who[c] = 0;
    for (int i = 1; i < l->ears; i++) {
      const int t = i == NO_PRESS ? GLOW_PRESSING : i == NO_SLIDE ? GLOW_SLIDE : rest;
      const float q = h + (height(l->col[i][c]) - h) * part[i];
      if (q < less[c] - 0.012f) { less[c] = q; who[c] = (uint8_t)(t + 1); }
    }
  }
  evened(high); evened(less);
  for (int c = 0; c < COLS; c++) if (less[c] > high[c]) less[c] = high[c];
}

static void play(glow_land *l, int frames)
{
  for (; frames > 0; frames -= BLOCK) {
    for (int i = 0; i < l->ears; i++) {
      shapes(l, i);
      const float *a = l->e[i]->g_render(BLOCK), *b = l->e[i]->g_out_r();
      for (int k = 0; k < BLOCK; k++) l->ring[i][(l->at + k) & (N - 1)] = 0.5f * (a[k] + b[k]);
    }
    float top = 0;
    for (int k = 0; k < BLOCK; k++) { const float v = fabsf(l->ring[0][(l->at + k) & (N - 1)]); if (v > top) top = v; }
    l->at = (l->at + BLOCK) & (N - 1);
    const float s = BLOCK / l->sr;
    l->since += s;
    for (int t = GLOW_PRESSING; t <= GLOW_SLIDE; t++) l->used[t] = l->held && fabsf(l->hand[t]) > (t == GLOW_GLIDE ? 0.3f : 0.03f) ? 0 : l->used[t] + s;
    l->quiet = l->held || top > 2e-4f ? 0 : l->quiet + s;
  }
}

float glow_land_step(glow_land *l, float seconds, float *high, float *less, uint8_t *who)
{
  float h[COLS], b[COLS], top = 0; uint8_t w[COLS];
  const float dt = clampf(seconds, 0.0f, MOST), frames = dt * 60.0f;
  if (!l->held && l->quiet > 0.5f) {                        /* (nothing sounds: nothing is made, and what is shown goes down) */
    memset(h, 0, sizeof h); memset(b, 0, sizeof b); memset(w, 0, sizeof w); memset(l->mag, 0, sizeof l->mag); l->owed = 0;
  } else {
    l->owed += dt * l->sr;
    const int n = (int)l->owed / BLOCK * BLOCK;
    l->owed -= (float)n;
    play(l, n);
    look(l, powf(KEEP, frames));
    row(l, h, b, w);
  }
  const float up = 1 - powf(0.25f, frames), down = 1 - powf(0.7f, frames);
  for (int c = 0; c < COLS; c++) {
    const float k = h[c] > l->high[c] ? up : down;
    l->high[c] += (h[c] - l->high[c]) * k; l->less[c] += (b[c] - l->less[c]) * k;
    if (l->high[c] < 1e-4f) l->high[c] = 0;
    if (l->less[c] > l->high[c]) l->less[c] = l->high[c];
    if (w[c]) l->who[c] = w[c]; else if (l->high[c] - l->less[c] <= 0.03f) l->who[c] = 0;
    if (l->high[c] > top) top = l->high[c];
  }
  memcpy(high, l->high, sizeof l->high); memcpy(less, l->less, sizeof l->less); memcpy(who, l->who, sizeof l->who);
  return top;
}

/* ---- before anybody played ------------------------------------------------------------------------------------------ */
static float hill(float u) { return u <= 0 || u >= 1 ? 0 : sinf(u * 3.1415927f); }
void glow_land_portrait(glow_land *l, int rows, float per_second, float *high, float *less, uint8_t *who)
{
  const glow_names *n = &l->e[0]->names;
  const int kit = n->g_sound_is_kit(l->sound), low = n->g_sound_cat(l->sound) == 2, mono = n->g_sound_mono(l->sound);
  const int notes[3] = { kit ? 36 : low ? 36 : mono ? 60 : 48, 55, 63 }, many = kit || low || mono ? 1 : 3;
  static const int DRUMS[6] = { 36, 42, 38, 42, 36, 46 };
  float v[VOICES * GLOW_SNAP_VOICE];
  const float all = (float)rows / per_second;
  const int mine = l->sound;
  fresh(l);
  if (l->mine) { if (glow_sound_alone_(l->mine)) l->ears = 1; for (int i = 0; i < l->ears; i++) glow_copy_slot_(l->e[i], 0, l->mine, l->sr); }
  for (int i = 0; i < l->ears; i++) l->e[i]->g_set(GS_SOUND, 0, (float)mine);
  dressed(l);
  l->quiet = 0;
  play(l, (int)(0.1f * l->sr));                             /* (the knobs glide there first) */
  l->began = 1;
  const int parts = 6;
  for (int r = 0; r < rows; r++) for (int p = 0; p < parts; p++) {
    const float u = ((float)r + (float)p / (float)parts) / (float)rows;      /* 0 .. 1 of the whole */
    const float press = 0.15f + 0.8f * hill((u - 0.08f) / 0.45f), slide = 0.9f * hill((u - 0.5f) / 0.36f);
    memset(v, 0, sizeof v);
    for (int i = 0; i < VOICES; i++) v[i * GLOW_SNAP_VOICE] = -1;
    for (int i = 0; i < many; i++) {
      const int hit = (int)(u * 6), on = kit ? u * 6 - (float)hit < 0.5f : u < 0.88f;
      float *q = v + i * GLOW_SNAP_VOICE;
      q[0] = 0; q[1] = q[2] = (float)(kit ? DRUMS[hit > 5 ? 5 : hit] : notes[i]);
      q[3] = kit ? 0 : press; q[4] = kit ? 0 : slide; q[5] = 1;
      q[7] = (float)(2 * (kit ? 100 + hit : 1 + i) + on) + 0.98f * (on ? 0.78f : 0.8f);
    }
    glow_land_follow(l, v, VOICES, 0);
    play(l, (int)(all * l->sr / (float)(rows * parts)) / BLOCK * BLOCK);
    l->quiet = 0;
    if (p == parts - 1) { look(l, 0); const int k = rows - 1 - r; row(l, high + k * COLS, less + k * COLS, who + k * COLS); }
  }
  fresh(l);
  if (l->mine) { if (glow_sound_alone_(l->mine)) l->ears = 1; for (int i = 0; i < l->ears; i++) glow_copy_slot_(l->e[i], 0, l->mine, l->sr); }
  for (int i = 0; i < l->ears; i++) l->e[i]->g_set(GS_SOUND, 0, (float)mine);
  dressed(l);
}
