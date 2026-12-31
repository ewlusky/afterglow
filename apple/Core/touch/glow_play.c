/* GlowCore – a touch layout played on the engine (glow_play.h).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky). */
#include "include/glow_play.h"
#include "glow_engine.h"
#include "ag_engine.h"
#include "ag_play.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { HOLD = 3,                         /* the control that is the pedal; those before it are the macros */
       HOLD_WAIT = 60 };                 /* pictures a tapped pedal waits for the engine to say so (half a second or more) */
typedef struct { uint8_t on, key; float off; int bend, slide, press; } voice;   /* key: as sent; off: what the pad's
                                            pitch has over it, in semitones; then the last values sent */
struct glow_play {
  glow *g; const glow_engine *e;
  int src, made, shown;
  glow_lay lay;
  glow_lay_key key;                      /* as last given to lay */
  uint32_t drums[16];
  voice f[GLOW_LAY_FINGERS];
  int hold, hold_wait;
  int two;                               /* the strips move the macros of the track's second sound */
  int tuned, t_keys, t_middle; uint32_t t_scale;   /* keys before the tuning repeats, one it starts on, those with a note */
  float pitch[128];
};

/* ---- out -------------------------------------------------------------------------------------------------------- */
static void midi(glow_play *p, int id, int st, int d1, int d2)
{
  glow_midi_from(p->g, GLOW_PORT_SCREEN, p->src, 0, 1, st | ((id + 1) & 15), d1, d2);
}
static int seven(float v) { return v <= 0.0f ? 0 : v >= 1.0f ? 127 : (int)(v * 127.0f + 0.5f); }
static int bend14(const glow_play *p, float st)
{
  static const float RANGE[6] = { 48.0f, 2.0f, 12.0f, 24.0f, 48.0f, 96.0f };     /* (ag_play.h: AUTO, 2, 12, 24, 48, 96) */
  const int b = glow_bend_(p->g);
  const float s = st > -200.0f ? st < 200.0f ? st : 200.0f : -200.0f;                 /* (a tuning file may say anything) */
  const int v = (int)floorf(8192.0f + s * 8192.0f / RANGE[b >= 0 && b < 6 ? b : 0] + 0.5f);
  return v < 0 ? 0 : v > 16383 ? 16383 : v;
}
/* the strips move, and show, the sound that is up; but a finger that holds one keeps it on the sound it landed on, or a strip
 * let go after a flip would spring back in the other one */
static void place(glow_play *p, int t)
{
  for (int i = 0; i < GLOW_LAY_FINGERS; i++) {
    const glow_lay_finger *f = &p->lay.f[i];
    if (f->down && f->live && (f->zone.kind == GLOW_Z_STRIP || f->zone.kind == GLOW_Z_XY)) return;
  }
  p->two = p->e->g_get(GS_TWO, t) > 0.5f && p->e->g_get(GS_TWO_SOUND, t) >= 0.0f;
}
static void send(glow_play *p, const glow_lay_event *ev, int n)
{
  for (int i = 0; i < n; i++) {
    const glow_lay_event *e = &ev[i];
    voice *v = &p->f[e->id & 15];
    const int id = e->id & 15;
    switch (e->what) {
    case GLOW_E_ON: {
      const float at = e->pitch > -100.0f ? e->pitch < 227.0f ? e->pitch : 227.0f : -100.0f;
      const int near = (int)floorf(at + 0.5f), key = near < 0 ? 0 : near > 127 ? 127 : near;
      const int hit = (int)(e->v * 127.0f + 0.5f);
      v->on = 1; v->key = (uint8_t)key; v->off = at - (float)key;
      v->bend = bend14(p, v->off); v->slide = 64; v->press = 0;
      midi(p, id, 0xE0, v->bend & 127, v->bend >> 7);
      midi(p, id, 0xB0, 74, v->slide);
      midi(p, id, 0xD0, v->press, 0);
      midi(p, id, 0x90, key, hit < 1 ? 1 : hit > 127 ? 127 : hit);
      break;
    }
    case GLOW_E_OFF: if (v->on) midi(p, id, 0x80, v->key, seven(e->v)); v->on = 0; break;
    case GLOW_E_BEND: { const int b = bend14(p, v->off + e->v); if (v->on && b != v->bend) midi(p, id, 0xE0, b & 127, b >> 7); v->bend = b; break; }
    case GLOW_E_SLIDE: { const int s = (int)floorf(64.0f + (e->v - 0.5f) * 126.0f + 0.5f); if (v->on && s != v->slide) midi(p, id, 0xB0, 74, s); v->slide = s; break; }
    case GLOW_E_PRESS: { const int s = seven(e->v); if (v->on && s != v->press) midi(p, id, 0xD0, s, 0); v->press = s; break; }
    case GLOW_E_CONTROL:
      if (e->control < HOLD) glow_set(p->g, p->two ? GS_TWO_MACRO : GS_MACRO, (e->tag & 3) | e->control << 2, e->v);
      else {
        const int on = e->v > 0.5f;
        glow_post(p->g, GLOW_PORT_SCREEN, 0, PE_SUSTAIN, on, 0);
        p->hold = on; p->hold_wait = HOLD_WAIT;
      }
      break;
    default: break;
    }
  }
}

/* ---- what is shown ---------------------------------------------------------------------------------------------- */
static int same_key(const glow_lay_key *a, const glow_lay_key *b)
{
  return a->home == b->home && a->steps == b->steps && a->scale == b->scale && a->tuning == b->tuning && a->col[0] == b->col[0]
      && a->col[1] == b->col[1] && a->drums == b->drums && a->tag == b->tag;
}
/* the note of a tuning that does not repeat after twelve keys to count from: one it starts on, nearest to where C is */
static int tuned_home(const glow_play *p, float c)
{
  int best = p->t_middle;
  for (int n = p->t_middle % p->t_keys; n < 128; n += p->t_keys)
    if (fabsf(p->pitch[n] - c) < fabsf(p->pitch[best] - c)) best = n;
  return best;
}
int glow_play_follow(glow_play *p, int track, int made, int hold)
{
  const glow_engine *e = p->e;
  const int t = track < 0 ? 0 : track > 3 ? 3 : track;
  const int s = (int)e->g_get(GS_NOW_SOUND, t), kit = e->names.g_sound_is_kit(s), cat = e->names.g_sound_cat(s);
  /* (a layout's number is its category's: glow_layout.h. A sound filed under the drums that is no kit has notes) */
  const int own = cat >= 0 && cat < CAT_DRUMS ? cat : GLOW_MADE_KEYS;
  const int m = kit ? GLOW_MADE_DRUMS : made >= 0 && made < GLOW_MADE_N ? made : own;
  glow_lay_key k;
  uint32_t drums[16];
  int other = 0;
  _Static_assert((int)CAT_KEYS == GLOW_MADE_KEYS && (int)CAT_PLUCK == GLOW_MADE_PLUCK && (int)CAT_BASS == GLOW_MADE_BASS && (int)CAT_LEAD == GLOW_MADE_LEAD
                 && (int)CAT_PAD == GLOW_MADE_PAD && (int)CAT_FX == GLOW_MADE_FX && (int)CAT_DRUMS == GLOW_MADE_DRUMS, "a layout for every category, in their order");
  memset(&k, 0, sizeof k);
  k.tag = t; k.steps = 12; k.home = 36;               /* (a kit: sixteen drums from 36, ag_play.c agp_grid_note) */
  for (int i = 0; i < 2; i++) k.col[i] = e->names.g_sound_col(s, i) & 0xFFFFFFu;
  if (kit) {
    for (int i = 0; i < 16; i++) { drums[i] = e->names.g_kit_col(s, i) & 0xFFFFFFu; other |= drums[i] != p->drums[i]; }
    memcpy(p->drums, drums, sizeof drums);
    k.drums = p->drums;
  } else {
    const int c = 48 + 12 * glow_grid_oct_(p->g), key = (int)e->g_get(GS_KEY, 0);
    if (p->tuned) k.tuning = p->pitch;
    if (p->tuned && (p->t_keys != 12 || p->t_scale != 0xFFFu)) { k.steps = p->t_keys; k.scale = p->t_scale; k.home = tuned_home(p, (float)c); }
    else { k.home = c + key; for (int i = 0; i < 12; i++) k.scale |= (uint32_t)(e->names.g_in_scale(60 + key + i) != 0) << i; }
  }
  if (!p->shown || m != p->made || other || !same_key(&k, &p->key)) {
    glow_lay_set(&p->lay, &GLOW_MADE[m], &k);
    p->shown = 1; p->made = m; p->key = k;
  }
  place(p, t);
  for (int i = 0; i < HOLD; i++) glow_lay_show(&p->lay, i, e->g_get(p->two ? GS_TWO_MACRO : GS_MACRO, t | i << 2));
  /* a pedal just tapped is as it was tapped until the engine says the same: its picture is a few milliseconds old */
  if (hold >= 0) {
    if (p->hold_wait && (hold != 0) != p->hold) p->hold_wait--;
    else { p->hold_wait = 0; p->hold = hold != 0; }
    glow_lay_show(&p->lay, HOLD, (float)p->hold);
  }
  return m;
}
const char *glow_play_name(int made) { return made >= 0 && made < GLOW_MADE_N ? GLOW_MADE[made].name : ""; }
int glow_play_draw(const glow_play *p, glow_lay_rect *out, int cap) { return glow_lay_draw(&p->lay, out, cap); }

/* ---- fingers ---------------------------------------------------------------------------------------------------- */
void glow_play_touch(glow_play *p, int phase, int id, float x, float y, float z)
{
  glow_lay_event ev[GLOW_LAY_EVENTS];
  send(p, ev, glow_lay_touch(&p->lay, phase, id, x, y, z, ev, GLOW_LAY_EVENTS));
}
void glow_play_quiet(glow_play *p)
{
  glow_lay_event ev[GLOW_LAY_EVENTS];
  send(p, ev, glow_lay_quiet(&p->lay, ev, GLOW_LAY_EVENTS));
}

/* ---- a tuning --------------------------------------------------------------------------------------------------- */
int glow_play_tune(glow_play *p, const glow_scale *s, const glow_map *m)
{
  float pitch[128]; int16_t step[128];
  int keys = 0, middle = 0; uint32_t scale = 0;
  if (s) {
    const int mapped = m && m->size > 0, r = glow_tune_make(s, m, pitch, step);
    if (r != GLOW_TUNE_OK) return r;
    keys = mapped ? m->size : s->count; middle = m ? m->middle : 60;
    if (keys > 32) return GLOW_TUNE_BIG;
    for (int i = 0; i < keys; i++) scale |= (uint32_t)(!mapped || m->key[i] != GLOW_TUNE_X) << i;
  }
  glow_play_quiet(p);                                 /* (a held finger still reads the old table) */
  if (s) memcpy(p->pitch, pitch, sizeof pitch);
  p->tuned = s != 0; p->t_keys = keys; p->t_middle = middle; p->t_scale = scale;
  p->shown = 0;                                       /* the next glow_play_follow puts it on the pads */
  return GLOW_TUNE_OK;
}

/* ---- opening ---------------------------------------------------------------------------------------------------- */
glow_play *glow_play_new(glow *g, int src)
{
  glow_play *p = (glow_play *)calloc(1, sizeof *p);
  if (!p) return 0;
  p->g = g; p->e = glow_ui_(g); p->src = src;
  glow_lay_init(&p->lay);
  return p;
}
void glow_play_free(glow_play *p)
{
  if (!p) return;
  glow_play_quiet(p);
  free(p);
}
