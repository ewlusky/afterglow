/* Chops: a beat of two bars in sixteen pieces, to be played and taken apart while it runs.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * The idea is PIKOVIBE's (ewlusky/pikovibe, MIT, the same author), which cuts recorded breaks. Here a beat is not a recording but the hits
 * of a drummer, so it follows any tempo with whole tails, and "the kick from another kit" is exact. ../SPEC.md says how all behaves.
 *
 * Two layers of voices: 0 is the beat, which runs on whatever happens; 1 is what stands in front of it (a slice under a finger, ROLL,
 * BUILD). While there is something in front, the beat plays on unheard. So letting go is only hearing it again: it is where it
 * would have been, tails and all.
 *
 * Time is counted in ticks, a 64th note (four to a step, sixteen to a beat), and all that begins, begins on one, but the slice that
 * a finger strikes: that one sounds at once.
 *
 * Chance is worked out from where it is asked (db_dice.h), never drawn: the same DICE, the same phrase. */
#include "agm.h"
#include "chops_beats.h"
#include "chops_kit.h"
#include "chops_rows.h"
#include "db_dice.h"
#include <math.h>
#include <stdint.h>
#include <string.h>

#define VOICES 40
#define SUB 32                                              /* frames between two looks at the knobs */
#define TICKS 4                                             /* to a step */
#define FIRST 36                                            /* the first slice's note */
#define HITS 8                                              /* drums at once, at most */
#define TOUCHES 16
#define LATE 0.045f                                         /* let go this soon after a hit, and it is heard from its start */
#define PI 3.14159265f

typedef struct { int kit, drum; float vel, dark, wait; int take; } hit_t;      /* wait: steps */
typedef struct {
  int on, swung, layer, kit, drum, len, told; const int16_t *pcm;
  double at; int wait; uint32_t age;
  float gl, gr, vel, dark, l1, r1;                              /* dark: -1 dull .. 0 as it is .. 1 thin */
  float m, mt, mstep;                                       /* how much of it is heard, where that goes, and how fast */
  float ol, or;                                             /* its last sample */
  float cut, cutstep;                                       /* 1, or on its way out */
} voice_t;
typedef struct { int down, id, slice; float vel, press, slide, bend; uint32_t age; } touch_t;
typedef struct { int id, note, left; } told_t;

typedef struct {
  float rate, irate, drate;
  float want[ROWS], now[ROWS];                              /* the knobs as told, and as they are (eased) */
  int started;                                              /* it has rendered: from now on the knobs glide */
  /* time */
  int running, hushed, lost; float tempo; double pos; int64_t next;                  /* in ticks */
  /* the beat */
  int16_t *pcm[KITS][DRUMS][TAKES]; int len[DRUMS];
  voice_t v[VOICES]; uint32_t age; float sl, sr;            /* sl, sr: what a voice left behind that had to go at once, dying away */
  int src_beat, src_step;                                   /* where the last step came from */
  hit_t last[HITS]; int nlast;                              /* the last step that had a hit */
  /* what stands in front */
  touch_t t[TOUCHES]; int turn, hand; int64_t hbase, hskip; int hslice; float hvel, bend;
  int rolling, building, front; int64_t bbase;
  /* the tape */
  float *ring; int nring, w; int tape, rev_left; double head, rate_now; float tmix, tk; int whave;
  int old_tape; double old_head, old_rate;
  /* colours */
  svf_t fl, fr, hl, hr; float cph, cl, cr; float *echo; int necho, ew, ehave; float el, er, eh[2], edly;
  float *room; int nroom[4], rw[4]; float rl[4];
  float out_g, hush, kick, loud, light[25], view[96]; int vn; float vpk;
  int nid; told_t told[32];
  const agm_io *io; int frame;                              /* while it renders */
} chops;

enum { T_LIVE, T_REV, T_STOP };                             /* what the tape does */

/* ---- small things ------------------------------------------------------------------------------------------------- */
static inline float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static inline int knob(const chops *c, int r) { return (int)(c->want[r] + (c->want[r] < 0 ? -0.5f : 0.5f)); }
static inline uint32_t chance(float x) { return x <= 0 ? 0 : x >= 1 ? 65536u : (uint32_t)(x * 65536.0f); }
/* below 0.7 as it is; above it bends towards 1 and never gets there */
static inline float soft(float x)
{
  float a = fabsf(x);
  if (a <= 0.7f) return x;
  a = (a - 0.7f) * (1.0f / 0.29f); a = 0.7f + 0.29f * (a / (1.0f + a));
  return x < 0 ? -a : a;
}
static int digit(const char *s, int step)                   /* a beat's string: its step, past the bar lines */
{
  if (!s) return 0;
  for (; *s; s++) { if (*s == '|') continue; if (step-- == 0) return *s == '.' ? 0 : *s - '0'; }
  return 0;
}

/* ---- voices ------------------------------------------------------------------------------------------------------- */
static const float PAN[DRUMS] = { 0, 0.04f, 0.28f, 0.30f, -0.34f, -0.22f, -0.42f, 0.10f };
static const float LVL[KITS][DRUMS] = {
  { 0.70f, 0.74f, 0.56f, 0.52f, 0.55f, 0.58f, 0.34f, 0.48f },
  { 0.72f, 0.74f, 0.50f, 0.48f, 0.50f, 0.56f, 0.34f, 0.46f },
  { 0.72f, 0.70f, 0.50f, 0.56f, 0.48f, 0.56f, 0.30f, 0.54f },
  { 0.68f, 0.74f, 0.58f, 0.52f, 0.58f, 0.64f, 0.50f, 0.46f },
};
static const int GM[DRUMS] = { 36, 38, 42, 46, 51, 45, 39 + 24, 39 };          /* the notes it tells others: General MIDI's drums */

static void v_cut(chops *c, voice_t *v, float secs) { float s = c->irate / secs; if (v->on && (v->cutstep == 0 || s > v->cutstep)) v->cutstep = s; }
static void layer_cut(chops *c, int layer, float secs) { for (int i = 0; i < VOICES; i++) if (c->v[i].on && c->v[i].layer == layer) v_cut(c, &c->v[i], secs); }

/* a drum has one skin, and a shut hat shuts the open one */
static void choke(chops *c, int layer, int drum, const voice_t *but)
{
  for (int i = 0; i < VOICES; i++) {
    voice_t *o = &c->v[i];
    if (o->on && o != but && o->layer == layer && o->wait <= 0 && (o->drum == drum || (drum == D_HAT && o->drum == D_OPEN) || (drum == D_OPEN && o->drum == D_HAT)))
      v_cut(c, o, drum == D_RIDE ? 0.06f : 0.012f);
  }
}
static void strike(chops *c, int layer, const hit_t *h, float gain)
{
  voice_t *v = 0;
  if (h->wait <= 0) choke(c, layer, h->drum, 0);            /* (a swung hit does it when it comes: see voices_run) */
  for (int i = 0; i < VOICES && !v; i++) if (!c->v[i].on) v = &c->v[i];
  if (!v) {                                                 /* the one heard least makes room, without a click */
    v = &c->v[0]; for (int i = 1; i < VOICES; i++) { voice_t *o = &c->v[i]; float a = o->cut * o->m, b = v->cut * v->m; if (a < b || (a == b && o->age < v->age)) v = o; }
    c->sl += v->ol; c->sr += v->or;
  }
  memset(v, 0, sizeof *v);
  v->age = ++c->age; v->on = 1; v->layer = layer; v->kit = h->kit; v->drum = h->drum;
  v->pcm = c->pcm[h->kit][h->drum][(layer ? (int)v->age : h->take) & 1]; v->len = c->len[h->drum];
  v->wait = (int)(h->wait * 0.25f * 60.0f / c->tempo * c->rate);
  v->swung = v->wait > 0;
  v->vel = clampf(h->vel * gain, 0, 1.6f); v->dark = clampf(h->dark - 0.22f * (1 - clampf(v->vel, 0, 1)), -1, 1);      /* (struck softly it is duller) */
  float g = LVL[h->kit][h->drum] * v->vel * (0.35f + 0.65f * (v->vel > 1 ? 1 : v->vel)), a = (PAN[h->drum] + 1) * 0.25f * PI;
  v->gl = g * cosf(a) * 1.41421f; v->gr = g * sinf(a) * 1.41421f;
  v->cut = 1; v->m = v->mt = layer == 0 && c->front ? 0.0f : 1.0f;
}

static void say_note(chops *c, voice_t *v, int at)          /* the hit, to whoever is wired to it */
{
  v->told = 1;
  if (c->tape == T_STOP && c->rate_now <= 0) return;        /* the tape stands still: nobody hears it */
  if (v->drum == D_KICK) c->kick = 1.0f;
  if (c->hushed || !c->io->emit) return;
  told_t *o = 0; for (int i = 0; i < 32; i++) if (!c->told[i].left) { o = &c->told[i]; break; }
  if (!o) return;
  o->id = c->nid = c->nid >= 0x3FFFFFFF ? 1 : c->nid + 1; o->note = GM[v->drum]; o->left = (int)(0.06f * c->rate);
  agm_event e = { AGM_NOTE_ON, at, o->id, o->note, clampf(v->vel, 0.01f, 1) }; c->io->emit(c->io->ctx, 0, &e);
}
static void told_run(chops *c, int n)                       /* and its end, a sixteenth of a second later */
{
  for (int i = 0; i < 32; i++) if (c->told[i].left) {
    if (c->hushed && c->told[i].left > n) c->told[i].left = n;
    if (c->told[i].left > n) { c->told[i].left -= n; continue; }
    agm_event e = { AGM_NOTE_OFF, c->frame + c->told[i].left - 1, c->told[i].id, c->told[i].note, 0 };
    c->told[i].left = 0; if (c->io->emit) c->io->emit(c->io->ctx, 0, &e);
  }
}

static void voices_run(chops *c, float *L, float *R, int n, float pitch, float hold, int at)
{
  for (int k = 0; k < VOICES; k++) {
    voice_t *v = &c->v[k]; int i = 0;
    if (!v->on) continue;
    if (v->wait >= n) { v->wait -= n; continue; }
    i = v->wait; v->wait = 0;
    if (i || v->swung) { choke(c, v->layer, v->drum, v); v->swung = 0; }
    if (!v->told) { if (v->mt > 0) say_note(c, v, at + i); }
    double inc = pitch * (c->drate / (double)c->rate); float g = v->cut, m = v->m, l1 = v->l1, r1 = v->r1; const float dk = v->dark, ma = fabsf(dk);
    if (v->layer && c->bend != 0) inc *= exp2f(c->bend * (1.0f / 12.0f));
    /* DECAY: the tail falls faster the lower it is, and the hit itself stays */
    float dec = hold < 0.995f ? expf(-(1.0f - hold) * (1.0f - hold) * 60.0f * c->irate) : 1.0f, dg = v->cutstep;
    float lc = dk < 0 ? 1.0f - expf(-2 * PI * 18000.0f * exp2f(4.6f * dk) * c->irate) : 1.0f - expf(-2 * PI * 120.0f * exp2f(4.5f * dk) * c->irate);
    for (; i < n; i++) {
      int p = (int)v->at; if (p >= v->len - 2) { v->on = 0; break; }
      const int16_t *s = v->pcm + 2 * p; float f = (float)(v->at - p), y[2];
      for (int k = 0; k < 2; k++, s++) {                    /* (Hermite, four points) */
        float a = p ? s[-2] : 0, b = s[0], d = s[2], e = s[4];
        y[k] = (b + 0.5f * f * (d - a + f * (2 * a - 5 * b + 4 * d - e + f * (3 * (b - d) + e - a)))) * (1.0f / 32768.0f) * g * m;
      }
      if (ma > 0.001f) { l1 += lc * (y[0] - l1); r1 += lc * (y[1] - r1); if (dk < 0) { y[0] = l1; y[1] = r1; } else { y[0] -= l1; y[1] -= r1; } }
      v->ol = y[0] * v->gl; v->or = y[1] * v->gr; L[i] += v->ol; R[i] += v->or;
      v->at += inc; g = g * dec - dg; if (g <= 0) { v->on = 0; break; }
      if (m != v->mt) { m += m < v->mt ? v->mstep : -v->mstep; if (fabsf(m - v->mt) <= v->mstep) m = v->mt; }
    }
    v->cut = g; v->m = m; v->l1 = fabsf(l1) < 1e-15f ? 0 : l1; v->r1 = fabsf(r1) < 1e-15f ? 0 : r1;
  }
}

/* something comes in front of the beat, or goes */
static void front_set(chops *c, int on)
{
  if (c->front == on) return;
  c->front = on;
  if (!on) layer_cut(c, 1, 0.006f);
  for (int i = 0; i < VOICES; i++) {
    voice_t *v = &c->v[i];
    if (!v->on || v->layer) continue;
    v->mt = on ? 0.0f : 1.0f; v->mstep = c->irate / 0.004f;
    if (on && v->at == 0) v->m = 0;
    if (!on && v->cutstep == 0 && v->at < LATE * c->drate) { v->at = 0; v->m = 1; v->l1 = v->r1 = 0; }    /* just struck: from its start */
    if (!on) v->told = v->told || v->at > 0;                /* (one that rang on unheard is no new hit) */
  }
}

/* ---- what the beat plays at a step -------------------------------------------------------------------------------- */
static int raw(int kit, int beat, int step, hit_t *h)
{
  int n = 0;
  for (int d = 0; d < DRUMS && n < HITS; d++) {
    int x = digit(CHOPS_BEAT[kit][beat][d], step & 31);
    if (x) h[n++] = (hit_t){ kit, d, (float)x * (1.0f / 9.0f), 0, 0, step >> 1 & 1 };
  }
  return n;
}
static uint32_t lane_of(const chops *c, uint32_t what) { return dice_lane(0x43484F50u + (uint32_t)knob(c, R_DICE) * 7919u, what); }

/* WANDER: how many steps from its own place the beat is read, in the phrase's quarter q. Worked out from the phrase's start each time,
 * so that it does not matter how one got here */
static int wander(const chops *c, int q, float x)
{
  uint32_t lane = lane_of(c, 0x57414C4Bu); int o = 0;
  for (int i = 1; i <= q; i++) {
    if (!dice_hit(lane, 0, (uint32_t)i, chance(x * 0.8f))) continue;
    int dir = dice_roll(lane, 1, (uint32_t)i) & 1u ? 4 : -4;
    if (o && dice_hit(lane, 2, (uint32_t)i, chance(0.45f))) dir = o > 0 ? -4 : 4;      /* its own place draws it */
    if (o + dir > 8 || o + dir < -8) dir = 0;
    o += dir;
  }
  return o;
}
static int accented(const chops *c, int kit, int beat, int step, float x)              /* ACCENT: is this one of the louder steps? */
{
  uint32_t lane = lane_of(c, 0x41434E54u), me = dice_u16(lane, 0, (uint32_t)step); int before = 0; hit_t h[HITS];
  if (!raw(kit, beat, step, h) || x <= 0) return 0;
  for (int i = 0; i < STEPS; i++) {
    uint32_t o = dice_u16(lane, 0, (uint32_t)i);
    if (i != step && (o < me || (o == me && i < step)) && raw(kit, beat, i, h)) before++;
  }
  return before < (int)(x * 8.0f + 0.999f);
}
static int beat_step(chops *c, int64_t abs, hit_t *h, int *jump)
{
  const int kit = knob(c, R_KIT), beat = knob(c, R_BEAT), phrase = 32 << knob(c, R_PHRASE);
  const int p = (int)(abs & (phrase - 1)), s = p & 31, q = p >> 2;
  int from = beat, t = s, n; hit_t own[HITS]; int nown = raw(kit, beat, s, own);
  const float wx = c->want[R_WANDER], tx = c->want[R_TRADE], sx = c->want[R_SWAP], ax = c->want[R_ACCENT], hx = c->want[R_HUMAN];
  *jump = 0;
  if (c->want[R_FILL] > 0.02f) {                            /* the drummer turns the corner */
    const char *const *f = CHOPS_FILL[dice_pick(lane_of(c, 0x46494C4Cu), 0, (uint32_t)(p >> 4), FILLS)];
    n = 0;
    for (int d = 0; d < DRUMS && n < HITS; d++) { int x = digit(f[d], s & 15); if (x) h[n++] = (hit_t){ kit, d, (float)x / 9.0f * (0.75f + 0.35f * c->want[R_FILL]), 0, 0, s & 1 }; }
    from = -1; t = s;
  } else {
    if (wx > 0) t = (s + wander(c, q, wx)) & 31;
    if (tx > 0) { uint32_t l = lane_of(c, 0x54524144u); if ((q & 7) && dice_hit(l, 0, (uint32_t)q, chance(tx * 0.8f))) { from = (int)dice_pick(l, 1, (uint32_t)q, BEATS - 1); from += from >= beat; } }
    n = raw(kit, from, t, h);
    if (!n && nown) { hit_t o[HITS]; if (!raw(kit, from, t ^ 1, o)) { from = beat; t = s; memcpy(h, own, sizeof own); n = nown; } }   /* never a hole where a hit was */
  }
  if (c->src_step >= 0 && c->src_beat >= 0 && (from != c->src_beat || t != ((c->src_step + 1) & 31))) *jump = 1;
  c->src_beat = from; c->src_step = t;
  if (sx > 0) {
    const int part = knob(c, R_PART), other = (kit + 1 + knob(c, R_FROM)) & 3; uint32_t l = lane_of(c, 0x53574150u);
    for (int i = 0; i < n; i++)
      if ((part == 2 || (part == 0 && h[i].drum == D_KICK) || (part == 1 && (h[i].drum == D_SNARE || h[i].drum == D_CLAP))) &&
          dice_hit(l, (uint32_t)h[i].drum, (uint32_t)p, chance(sx))) h[i].kit = other;
  }
  if (ax > 0 && n) { float g = accented(c, kit, beat, s, ax) ? 1.45f : 0.86f; for (int i = 0; i < n; i++) h[i].vel *= g; }
  if (hx > 0) {                                             /* softer and duller, never late; and by the phrase, so it is a habit */
    uint32_t l = lane_of(c, 0x48554D4Eu);
    for (int i = 0; i < n; i++) {
      float r = (float)dice_u16(l, (uint32_t)h[i].drum, (uint32_t)p) / 65536.0f; r *= (s & 1) ? r : 0.5f * r;
      h[i].vel *= 1.0f - 0.7f * hx * r; h[i].dark = -0.55f * hx * r;
    }
  }
  if (s & 1) for (int i = 0; i < n; i++) h[i].wait = 0.5f * c->want[R_SWING];
  return n;
}

/* ---- what stands in front ----------------------------------------------------------------------------------------- */
static touch_t *touch_of(chops *c, int id) { for (int i = 0; i < TOUCHES; i++) if (c->t[i].down && c->t[i].id == id) return &c->t[i]; return 0; }
static int held(const chops *c) { int n = 0; for (int i = 0; i < TOUCHES; i++) n += c->t[i].down; return n; }

static void keep_last(chops *c, const hit_t *h, int n) { for (int i = 0; i < n; i++) { c->last[i] = h[i]; c->last[i].wait = 0; } c->nlast = n; }
static void slice_step(chops *c, int slice, int sub, const touch_t *t, float vel)      /* a step of a slice (sub 0, 1), under a finger */
{
  hit_t h[HITS]; int kit = knob(c, R_KIT), n = raw(kit, knob(c, R_BEAT), slice * 2 + sub, h);
  if (!n && !sub) {                                         /* it begins with silence: the last drum before it, so that every square answers at once */
    for (int b = 1; b < STEPS && !n; b++) n = raw(kit, knob(c, R_BEAT), slice * 2 - b + 32, h);
  }
  for (int i = 0; i < n; i++) { h[i].dark = t ? clampf(t->slide, -1, 1) : 0; if (sub) h[i].wait = 0.5f * c->want[R_SWING]; strike(c, 1, &h[i], 0.35f + 0.85f * vel); }
  if (n) keep_last(c, h, n);
}
static int next_turn(chops *c)                              /* several fingers take turns */
{
  for (int i = 1; i <= TOUCHES; i++) { int k = (c->turn + i) % TOUCHES; if (c->t[k].down) { c->turn = k; return 1; } }
  return 0;
}
static int roll_every(float x) { return x < 0.3f ? 8 : x < 0.6f ? 4 : x < 0.86f ? 2 : 1; }                       /* in ticks */

static void hand_on(chops *c, const agm_event *e)
{
  int slot = -1;
  for (int i = 0; i < TOUCHES; i++) if (!c->t[i].down) { slot = i; break; }
  if (slot < 0) { slot = 0; for (int i = 1; i < TOUCHES; i++) if (c->t[i].age < c->t[slot].age) slot = i; }
  c->t[slot] = (touch_t){ 1, e->id, (e->index - FIRST) & 15, clampf(e->v, 0, 1), 0, 0, 0, ++c->age };
  c->turn = slot; c->hslice = c->t[slot].slice; c->hvel = c->t[slot].vel;
  if (!c->running && !c->hand) { c->pos = ceil(c->pos / TICKS) * TICKS; c->next = (int64_t)c->pos; }              /* nothing runs: the touch is the clock */
  /* it sounds now; what follows it falls on the grid: a finger a little late is this step's, one early is the next one's */
  int64_t step = (int64_t)floor(c->pos / TICKS); double f = c->pos / TICKS - (double)step;
  c->hbase = (f < 0.6 ? step : step + 1) * TICKS; c->hskip = c->hbase;
  c->hand = 1; c->bend = 0; front_set(c, 1); layer_cut(c, 1, 0.004f);
  slice_step(c, c->hslice, 0, &c->t[slot], c->hvel);
}
/* a finger lifts. The slice is played to its end; flicked off, it is chopped off there and then, and the next finger has its turn */
static void hand_off(chops *c, int id, float lift)
{
  touch_t *t = touch_of(c, id); int mine = t == &c->t[c->turn];
  if (!t) return;
  t->down = 0;
  if (lift <= 0.75f || !mine) return;
  if (!c->rolling && !c->building) layer_cut(c, 1, 0.006f);
  c->bend = 0;
  if (next_turn(c)) { c->hslice = c->t[c->turn].slice; c->hvel = c->t[c->turn].vel; }
  else { c->hand = 0; if (!c->rolling && !c->building) front_set(c, 0); }
}

static void last_again(chops *c, float g, float dark)       /* ROLL and BUILD: the last hit once more */
{
  layer_cut(c, 1, 0.003f);
  for (int i = 0; i < c->nlast; i++) { hit_t h = c->last[i]; if (dark != 0) h.dark = dark; strike(c, 1, &h, g); }
}

static void tick(chops *c, int64_t t)
{
  const float roll = c->want[R_ROLL], build = c->want[R_BUILD]; const int step = t % TICKS == 0;
  if (c->hand && t > c->hbase && (t - c->hbase) % 8 == 0 && !held(c)) { c->hand = 0; c->bend = 0; }                               /* let go, and the slice is over */
  /* the beat, whether it is heard or not */
  const int was = c->rolling, wasb = c->building;
  c->rolling = roll > 0.02f && (c->rolling || t % roll_every(roll) == 0);
  c->building = build > 0.02f && (c->building || step);
  if (c->building && !wasb) c->bbase = t;
  if (!(c->hand || ((c->rolling || c->building) && (c->nlast || c->running)))) front_set(c, 0);
  if (step && c->running && !c->hushed && c->want[R_RUN] > 0.5f) {
    hit_t h[HITS]; int jump, n = beat_step(c, t / TICKS, h, &jump);
    if (jump) layer_cut(c, 0, 0.040f);
    for (int i = 0; i < n; i++) strike(c, 0, &h[i], 1.0f);
    if (n && !c->hand && !was && !wasb) keep_last(c, h, n);
  }
  if (!c->running && !c->hand) c->rolling = c->building = 0;                   /* nothing to repeat */
  if (c->building) {                                        /* eighths, sixteenths, and twice as many again; louder on the way */
    int64_t in = t - c->bbase; int every = in < 32 ? 8 : in < 48 ? 4 : in < 60 ? 2 : 1; float up = clampf((float)in / 64.0f, 0, 1);
    if (in % every == 0 && c->nlast) { front_set(c, 1); last_again(c, (in % 16 == 0 ? 0.75f : 0.6f) + 0.35f * up, 0); }
  } else if (c->rolling) {
    if (t % roll_every(roll) == 0 && c->nlast) { front_set(c, 1); last_again(c, t % 16 == 0 ? 1.0f : t % 8 == 0 ? 0.88f : 0.76f, 0); }
  } else if (c->hand) {
    int64_t in = t - c->hbase; const touch_t *th = c->t[c->turn].down ? &c->t[c->turn] : 0; float pr = th ? th->press : 0;
    int every = pr > 0.82f ? 2 : pr > 0.5f ? 4 : 8;
    if (in < 0 || t == c->hskip) { }
    else if (in % 8 == 0) {                                 /* round again, or the next finger's turn */
      if (next_turn(c)) { c->hslice = c->t[c->turn].slice; c->hvel = c->t[c->turn].vel; th = &c->t[c->turn]; }
      layer_cut(c, 1, 0.004f); slice_step(c, c->hslice, 0, th, c->hvel);
    } else if (every < 8 && in >= 8) { if (in % every == 0) last_again(c, 0.6f + 0.3f * pr, 0); }                /* leaning in: it rolls */
    else if (in % 8 == 4) slice_step(c, c->hslice, 1, th, c->hvel);
  }
}

/* ---- events ------------------------------------------------------------------------------------------------------- */
static void locate(chops *c, double beats, int hard)
{
  if (!(fabs(beats) < 1e7)) return;                         /* (no place at all) */
  double p = beats * 4 * TICKS, d = p - c->pos;
  if (!hard && fabs(d) < 0.02) return;                      /* (what rounding makes of it) */
  c->pos = p;
  if (hard || fabs(d) > 0.6) { int64_t was = c->next; c->next = (int64_t)ceil(p - 1e-4); c->bbase += c->next - was; c->src_step = -1; if (c->hand) { c->hbase = c->next + (-c->next & (TICKS - 1)); c->hskip = c->hbase - 1; } }
}
static void wake(chops *c) { c->hushed = 0; if (c->hush <= 0) c->hush = 1; }      /* (caught on its way down, it climbs back: see render) */
static void act(chops *c, const agm_event *e)
{
  touch_t *t;
  switch (e->what) {
  case AGM_NOTE_ON: wake(c); if ((t = touch_of(c, e->id))) t->down = 0; hand_on(c, e); break;
  case AGM_NOTE_OFF: hand_off(c, e->id, e->v); break;
  case AGM_BEND: if ((t = touch_of(c, e->id))) t->bend = clampf(e->v, -48, 48); break;
  case AGM_PRESS: if ((t = touch_of(c, e->id))) t->press = clampf(e->v, 0, 1); break;
  case AGM_SLIDE: if ((t = touch_of(c, e->id))) t->slide = clampf(e->v, -1, 1); break;
  case AGM_KNOB: if (e->index >= 0 && e->index < ROWS && e->v == e->v) c->want[e->index] = clampf(e->v, ROW[e->index][0], ROW[e->index][1]); break;
  case AGM_TEMPO: if (e->v == e->v) c->tempo = clampf(e->v, 20, 400); break;
  case AGM_PLAY: c->running = 1; wake(c); locate(c, 0, 1); c->lost = 1; break;       /* where, the first beat says */
  case AGM_BEAT: if (!c->running) { c->running = 1; c->lost = 1; }                /* (put in while the song runs: the beat is all it hears of it) */
                 locate(c, e->v, c->lost); c->lost = 0; break;
  case AGM_STOP: c->running = 0; c->rolling = c->building = 0; if (!c->hand) front_set(c, 0); break;
  case AGM_QUIET: c->hushed = 1; c->hand = 0; c->rolling = c->building = 0; memset(c->t, 0, sizeof c->t); layer_cut(c, 0, 0.008f); layer_cut(c, 1, 0.008f); break;
  default: break;
  }
}

/* ---- the tape and the colours, on 32 frames ----------------------------------------------------------------------- */
static inline void ring_at(const chops *c, double p, float *l, float *r)
{
  p = p < 0 ? p + c->nring : p >= c->nring ? p - c->nring : p;
  { double back = c->w - p; if (back < 0) back += c->nring; if (back > c->whave) { *l = *r = 0; return; } }        /* from before it was made quiet */
  int i = (int)p, j = i + 1 >= c->nring ? 0 : i + 1; float f = (float)(p - i);
  *l = c->ring[2 * i] + f * (c->ring[2 * j] - c->ring[2 * i]); *r = c->ring[2 * i + 1] + f * (c->ring[2 * j + 1] - c->ring[2 * i + 1]);
}
static void tape_to(chops *c, int mode) { c->old_tape = c->tape; c->old_head = c->head; c->old_rate = c->rate_now; c->tape = mode; c->head = c->w; c->rate_now = 1; c->tmix = 0; }

static void tape_run(chops *c, float *L, float *R)
{
  const float rev = c->want[R_REVERSE], stop = c->want[R_STOP], k = c->irate / 0.005f; const int beat = (int)(60.0f / c->tempo * c->rate);
  int want = stop > 0.02f ? T_STOP : rev > 0.02f ? T_REV : T_LIVE;
  if (want != c->tape && c->tmix >= 1) { tape_to(c, want); c->rev_left = rev > 0.66f ? beat / 2 : beat; }
  for (int i = 0; i < SUB; i++) {
    c->ring[2 * c->w] = L[i]; c->ring[2 * c->w + 1] = R[i];
    if (c->tape == T_REV && c->rev_left-- <= 0 && c->tmix >= 1) { tape_to(c, T_REV); c->rev_left = rev > 0.66f ? beat / 2 : beat; }
    float l = L[i], r = R[i];
    if (c->tape != T_LIVE || c->tmix < 1) {
      float al = l, ar = r, bl = l, br = r;
      if (c->tape == T_REV) { ring_at(c, c->head, &al, &ar); c->head -= 1; if (c->head < 0) c->head += c->nring; }
      if (c->tape == T_STOP) {                              /* the brake: a light touch takes a beat, all of it an eighth of one */
        if (c->rate_now > 0) { ring_at(c, c->head, &al, &ar); float g = (float)c->rate_now * 4; if (g < 1) { al *= g; ar *= g; } } else al = ar = 0;
        c->head += c->rate_now; if (c->head >= c->nring) c->head -= c->nring;
        c->rate_now -= 1.0 / (beat * (1.0f - 0.875f * stop)); if (c->rate_now < 0) c->rate_now = 0;
      }
      if (c->tmix < 1) {                                    /* what was there before goes on under the change */
        if (c->old_tape == T_REV) { ring_at(c, c->old_head, &bl, &br); c->old_head -= 1; if (c->old_head < 0) c->old_head += c->nring; }
        else if (c->old_tape == T_STOP) {                   /* (as slow as it was) */
          float g = clampf((float)c->old_rate * 4, 0, 1); ring_at(c, c->old_head, &bl, &br); bl *= g; br *= g;
          c->old_head += c->old_rate; if (c->old_head >= c->nring) c->old_head -= c->nring;
        }
        c->tmix += k; if (c->tmix > 1) c->tmix = 1;
        al = bl + c->tmix * (al - bl); ar = br + c->tmix * (ar - br);
      }
      l = al; r = ar;
    }
    L[i] = l; R[i] = r;
    if (++c->w >= c->nring) c->w = 0;
    if (c->whave < c->nring - 2) c->whave++;
  }
}

static void colours(chops *c, float *L, float *R, const float *from)            /* from: the knobs at the start of these 32 frames */
{
  const float *now = c->now; const float N = 1.0f / SUB;
  /* DRIVE: into a soft curve, and as loud after it */
  float d0 = 1 + 5 * from[R_DRIVE] * from[R_DRIVE], d1 = 1 + 5 * now[R_DRIVE] * now[R_DRIVE], g0 = 1 / sqrtf(d0), g1 = 1 / sqrtf(d1);
  for (int i = 0; i < SUB; i++) {
    float u = (float)i * N, d = d0 + u * (d1 - d0), g = g0 + u * (g1 - g0), x = L[i] * d, y = R[i] * d;
    L[i] = g * x / sqrtf(1 + 0.6f * x * x); R[i] = g * y / sqrtf(1 + 0.6f * y * y);
  }
  /* BUILD drains the lows while it climbs; FILTER closes from the top */
  float up = c->building ? clampf((float)(c->pos - (double)c->bbase) / 64.0f, 0, 1) * (0.4f + 0.6f * c->want[R_BUILD]) : 0;
  c->tk += 0.05f * (up - c->tk); if (c->tk < 1e-6f) c->tk = 0;
  if (c->tk > 0.001f) {
    svf_set(&c->hl, 20.0f * exp2f(5.2f * c->tk), 0.7f, c->rate); c->hr.g = c->hl.g; c->hr.k = c->hl.k; c->hr.a1 = c->hl.a1; c->hr.a2 = c->hl.a2; c->hr.a3 = c->hl.a3;
    for (int i = 0; i < SUB; i++) { float lo, b = svf_run(&c->hl, L[i], &lo); L[i] -= c->hl.k * b + lo; b = svf_run(&c->hr, R[i], &lo); R[i] -= c->hr.k * b + lo; }
  }
  if (now[R_FILTER] > 0.0005f) {
    float x = now[R_FILTER], mix0 = clampf(from[R_FILTER] * 30, 0, 1), mix1 = clampf(x * 30, 0, 1);
    svf_set(&c->fl, 18000.0f * exp2f(-6.6f * x), 0.8f + 2.2f * x, c->rate); c->fr.g = c->fl.g; c->fr.k = c->fl.k; c->fr.a1 = c->fl.a1; c->fr.a2 = c->fl.a2; c->fr.a3 = c->fl.a3;
    for (int i = 0; i < SUB; i++) { float m = mix0 + (float)i * N * (mix1 - mix0), lo; svf_run(&c->fl, L[i], &lo); L[i] += m * (lo - L[i]); svf_run(&c->fr, R[i], &lo); R[i] += m * (lo - R[i]); }
  }
  if (now[R_CRUSH] > 0.0005f || from[R_CRUSH] > 0.0005f) {
    float x = now[R_CRUSH], inc = clampf(44100.0f * exp2f(-4.4f * x) * c->irate, 0, 1), q = exp2f(11.0f - 7.5f * x), mix0 = clampf(from[R_CRUSH] * 20, 0, 1), mix1 = clampf(x * 20, 0, 1);
    for (int i = 0; i < SUB; i++) {
      float m = mix0 + (float)i * N * (mix1 - mix0);
      c->cph += inc; if (c->cph >= 1) { c->cph -= 1; c->cl = floorf(L[i] * q + 0.5f) / q; c->cr = floorf(R[i] * q + 0.5f) / q; }
      L[i] += m * (c->cl - L[i]); R[i] += m * (c->cr - R[i]);
    }
  }
  /* ECHO: only what plays while it is held goes in; the repeats ring on. Three sixteenths, a little darker each time, from side to side */
  float want = clampf(0.75f * 60.0f / c->tempo * c->rate, 64, (float)(c->necho - SUB - 4)), lc = 1 - expf(-2 * PI * 3800 * c->irate), hc = 1 - expf(-2 * PI * 220 * c->irate);
  if (c->edly == 0) c->edly = want;
  for (int i = 0; i < SUB; i++) {
    float s = from[R_ECHO] + (float)i * N * (now[R_ECHO] - from[R_ECHO]), a = 0, b = 0;
    c->edly += clampf(want - c->edly, -0.25f, 0.25f);
    if (c->ehave > c->edly + 2) {
      float p = (float)c->ew - c->edly; if (p < 0) p += (float)c->necho; int j = (int)p, k = j + 1 >= c->necho ? 0 : j + 1; float f = p - (float)j;
      a = c->echo[2 * j] + f * (c->echo[2 * k] - c->echo[2 * j]); b = c->echo[2 * j + 1] + f * (c->echo[2 * k + 1] - c->echo[2 * j + 1]);
    }
    c->el += lc * (a - c->el); c->er += lc * (b - c->er); c->eh[0] += hc * (c->el - c->eh[0]); c->eh[1] += hc * (c->er - c->eh[1]);
    float x = c->el - c->eh[0], y = c->er - c->eh[1];
    c->echo[2 * c->ew] = soft(L[i] * s * 0.8f + 0.58f * y) + 1e-18f; c->echo[2 * c->ew + 1] = soft(R[i] * s * 0.4f + 0.58f * x) + 1e-18f;
    if (++c->ew >= c->necho) c->ew = 0;
    if (c->ehave < c->necho) c->ehave++;
    L[i] += 0.75f * x; R[i] += 0.75f * y;
  }
  /* ROOM: four delays that feed each other */
  { float *b[4]; b[0] = c->room; for (int k = 1; k < 4; k++) b[k] = b[k - 1] + c->nroom[k - 1];
    float dc = 1 - expf(-2 * PI * 5200 * c->irate);
    for (int i = 0; i < SUB; i++) {
      float s = (from[R_ROOM] + (float)i * N * (now[R_ROOM] - from[R_ROOM])), in = (L[i] + R[i]) * 0.35f, y[4], sum = 0;
      for (int k = 0; k < 4; k++) { y[k] = b[k][c->rw[k]]; c->rl[k] += dc * (y[k] - c->rl[k]); sum += c->rl[k]; }
      for (int k = 0; k < 4; k++) { b[k][c->rw[k]] = in + 0.80f * (c->rl[k] - 0.5f * sum) + 1e-18f; if (++c->rw[k] >= c->nroom[k]) c->rw[k] = 0; }
      L[i] += s * 0.7f * (y[0] - y[2]); R[i] += s * 0.7f * (y[1] - y[3]);
    } }
}

/* ---- the module --------------------------------------------------------------------------------------------------- */
static float loudness(float db) { return db <= -39.9f ? 0 : exp2f(db * (1.0f / 6.0206f)); }
static void render(void *me, const agm_io *io)
{
  chops *c = me; float L[SUB], R[SUB];
  c->io = io;
  if (!c->started) { c->started = 1; memcpy(c->now, c->want, sizeof c->now); c->out_g = loudness(c->now[R_LEVEL]); }
  for (int at = 0; at + SUB <= io->frames; at += SUB) {
    float from[ROWS]; memset(L, 0, sizeof L); memset(R, 0, sizeof R);
    memcpy(from, c->now, sizeof from);
    if (c->hand && c->t[c->turn].down) c->bend += (1 - expf(-SUB * c->irate / 0.006f)) * (c->t[c->turn].bend - c->bend);
    c->frame = at;
    for (int i = 0; i < SUB;) {
      const double inc = c->tempo * (4.0 * TICKS / 60.0) / c->rate; const int moves = (c->running && !c->hushed) || c->hand;
      if (moves && c->pos >= (double)c->next - 1e-6) { tick(c, c->next); c->next++; continue; }
      int n = SUB - i;
      if (moves) { double k = ceil(((double)c->next - 1e-6 - c->pos) / inc); if (k < n) n = k < 1 ? 1 : (int)k; }
      float sink = c->now[R_SINK];
      voices_run(c, L + i, R + i, n, exp2f((c->now[R_TUNE] - 12.0f * sink) * (1.0f / 12.0f)), c->now[R_DECAY], at + i);
      if (moves) c->pos += inc * n;
      i += n;
    }
    /* the knobs glide to where they were put, so that none of them clicks */
    for (int k = 0; k < ROWS; k++) { c->now[k] += (1 - expf(-SUB * c->irate / (k == R_SINK ? 0.09f : 0.012f))) * (c->want[k] - c->now[k]); if (fabsf(c->now[k] - c->want[k]) < 1e-5f) c->now[k] = c->want[k]; }
    if (c->sl != 0 || c->sr != 0) { float k = expf(-c->irate / 0.0015f); for (int i = 0; i < SUB; i++) { c->sl *= k; c->sr *= k; L[i] += c->sl; R[i] += c->sr; } if (fabsf(c->sl) + fabsf(c->sr) < 1e-7f) c->sl = c->sr = 0; }
    tape_run(c, L, R);
    colours(c, L, R, from);
    float g1 = loudness(c->now[R_LEVEL]), g0 = c->out_g; c->out_g = g1;
    float pk = 0, *ol = io->out && io->out[0] ? io->out[0] + at : 0, *or = ol && io->out[1] ? io->out[1] + at : 0;
    for (int i = 0; i < SUB; i++) {
      if (c->hushed) { c->hush -= c->irate / 0.008f; if (c->hush < 0) c->hush = 0; }
      else if (c->hush < 1) { c->hush += c->irate / 0.002f; if (c->hush > 1) c->hush = 1; }
      float g = (g0 + (float)i * (1.0f / SUB) * (g1 - g0)) * c->hush, l = soft(L[i] * g), r = soft(R[i] * g), a = fabsf(l) > fabsf(r) ? fabsf(l) : fabsf(r);
      if (a > pk) pk = a;
      if (ol) ol[i] = l;
      if (or) or[i] = r;
    }
    if (c->hushed && c->hush <= 0) {                        /* quiet: and nothing is left to come back */
      for (int k = 0; k < VOICES; k++) c->v[k].on = 0;
      int n = 0; for (int k = 0; k < 4; k++) n += c->nroom[k];
      memset(c->room, 0, sizeof(float) * (size_t)n); memset(c->rl, 0, sizeof c->rl); c->ehave = 0; c->el = c->er = c->eh[0] = c->eh[1] = 0;
      front_set(c, 0); c->tape = T_LIVE; c->tmix = 1; c->whave = 0; c->sl = c->sr = 0;
    }
    c->kick *= expf(-SUB * c->irate / 0.12f); c->loud = pk > c->loud ? pk : c->loud * expf(-SUB * c->irate / 0.15f);
    told_run(c, SUB);
    if (pk > c->vpk) c->vpk = pk;
    if (++c->vn >= 32) { c->vn = 0; memmove(c->view + 32, c->view + 33, 63 * sizeof(float)); c->view[95] = clampf(0.5f + 0.5f * c->vpk, 0, 1); c->vpk = 0; }
    for (int k = 0; k < 16; k++) c->view[k] *= 0.985f;
    for (int k = 0; k < 25; k++) c->light[k] *= 0.985f;
  }
  if (io->control) { io->control[0] = clampf(c->kick, 0, 1); io->control[1] = clampf(c->loud, 0, 1); }
  /* the lights, from the top left: the slice one hears, and how far each effect is in. The face: the sixteen pieces, how loud, where the
   * scissors are, and the last second and a half as a line; 18 is the place in the bar */
  { static const int8_t HOLD[25] = { R_SINK, R_FILTER, R_CRUSH, R_ECHO, R_FILL, -1, -1, -1, -1, R_STOP, -1, -1, -1, -1, R_REVERSE, -1, -1, -1, -1, R_BUILD, -1, -1, -1, -1, R_ROLL };
    int s = c->hand ? c->hslice : c->running && !c->hushed && c->src_step >= 0 && c->want[R_RUN] > 0.5f ? c->src_step >> 1 : -1;
    if (s >= 0) { c->light[(4 - (s >> 2)) * 5 + (s & 3)] = c->hand ? 1.0f : 0.6f; c->view[s] = 1; }
    for (int k = 0; k < 25; k++) if (HOLD[k] >= 0) c->light[k] = clampf(c->now[HOLD[k]], 0, 1);
    c->view[16] = clampf(c->loud, 0, 1); { double b = c->pos / (32 * TICKS); c->view[17] = clampf((float)(b - floor(b)), 0, 1); c->view[18] = clampf((float)(2 * b - floor(2 * b)), 0, 1); }
    if (io->light) memcpy(io->light, c->light, sizeof c->light);
    if (io->view) memcpy(io->view, c->view, sizeof c->view); }
}
static void say(void *me, const agm_event *e) { act(me, e); }

static size_t up16(size_t n) { return (n + 15) & ~(size_t)15; }
static int room_len(float rate, int k) { static const float MS[4] = { 11.7f, 17.3f, 23.9f, 31.1f }; return (int)(MS[k] * 0.001f * rate) | 1; }
static float drum_rate(float rate) { return rate > 100000 ? rate * 0.5f : rate; }        /* (a copy stays under the 32 MB it may have) */
static size_t lay(float rate, chops *c, float **tmp)        /* where everything lies in a copy's one piece of memory; and how much that is */
{
  size_t at = up16(sizeof(chops)); char *b = (char *)c; int longest = 0;
  for (int k = 0; k < KITS; k++) for (int d = 0; d < DRUMS; d++) for (int t = 0; t < TAKES; t++) {
    int n = (int)(DRUM_SECS[d] * drum_rate(rate)); if (n > longest) longest = n;
    if (c) { c->pcm[k][d][t] = (int16_t *)(b + at); c->len[d] = n; }
    at += up16(2 * sizeof(int16_t) * (size_t)n);
  }
  int nring = (int)(6.2f * rate), necho = (int)(2.4f * rate), nroom = 0;       /* (two beats at 20 a minute; three sixteenths there) */
  if (c) { c->ring = (float *)(b + at); c->nring = nring; }
  if (tmp) { tmp[0] = (float *)(b + at); tmp[1] = tmp[0] + longest; tmp[2] = tmp[1] + longest; }          /* (the ring is where the drums are worked out) */
  at += up16(2 * sizeof(float) * (size_t)nring);
  if (c) { c->echo = (float *)(b + at); c->necho = necho; }
  at += up16(2 * sizeof(float) * (size_t)necho);
  for (int k = 0; k < 4; k++) { nroom += room_len(rate, k); if (c) c->nroom[k] = room_len(rate, k); }
  if (c) c->room = (float *)(b + at);
  return at + up16(sizeof(float) * (size_t)nroom);
}
static int rate_ok(float rate) { return rate >= 8000 && rate <= 192000; }
static size_t size(float rate, const agm_files *f) { (void)f; return rate_ok(rate) ? lay(rate, 0, 0) : 0; }

static int open_(void *me, float rate, const agm_files *f)
{
  chops *c = me; float *tmp[3]; (void)f;
  if (!me || !rate_ok(rate)) return 0;
  lay(rate, c, tmp);
  c->rate = rate; c->irate = 1 / rate; c->drate = drum_rate(rate); c->tempo = 120; c->hush = 1; c->tmix = 1; c->src_step = -1;
  for (int k = 0; k < KITS; k++) for (int d = 0; d < DRUMS; d++) for (int t = 0; t < TAKES; t++) {
    kit_drum(tmp[0], tmp[1], tmp[2], c->len[d], c->drate, k, d, t);
    for (int i = 0; i < c->len[d]; i++) { c->pcm[k][d][t][2 * i] = (int16_t)lrintf(tmp[0][i] * 32000.0f); c->pcm[k][d][t][2 * i + 1] = (int16_t)lrintf(tmp[1][i] * 32000.0f); }
  }
  memset(c->ring, 0, 2 * sizeof(float) * (size_t)c->nring);
  for (int i = 32; i < 96; i++) c->view[i] = 0.5f;
  return 1;
}
AGM_EXPORT(atelier_drum_chops) = { sizeof(agm_module), AGM_ABI, "atelier.drum.chops", size, open_, 0, say, render, 0, 0, 0 };
