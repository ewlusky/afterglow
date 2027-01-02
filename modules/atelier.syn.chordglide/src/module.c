/* Murmuration - chords that fly. Play a chord, then the next one: nothing is struck again, every voice slides to a note of the new
 * chord by its own way, opens up while it travels and settles when it arrives.
 * A finger is what the player holds, a voice is what sounds. A new chord gives the voices that are free to its fingers.
 * SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky). */
#include <math.h>
#include <string.h>
#include "agm.h"

#define VOICES  24                      /* 16 can be held; the rest ring out, or wait for the next chord */
#define LEAVING 16                      /* places for voices a new note has taken over: they fade out there */
#define BIRDS   12
#define NEARBY  7.5f                    /* semitones: a chord takes the voices of one still held that lies no farther */
#define GATHER  0.040f                  /* notes that land within so many seconds are one chord */
#define TAU     6.2831853f
#define GAIN    0.040f                  /* one hard note at Level 0.8 */

enum { K_TIME, K_GLOW, K_TONE, K_WAVE, K_TRAIL, K_LEAN, K_WAYS, K_BODY, K_AIR, K_RING, K_SUB, K_SPREAD, K_VIB,
       K_SYNC, K_BEATS, K_MEMORY, K_WHOLE, K_ATTACK, K_RELEASE, K_WIDTH, K_LEVEL, K_N };     /* the rows of module.json, in order */
enum { NEAR, CROSS, WANDER };

static const float BEATS[] = { 0.25f, 0.5f, 1, 2, 3, 4, 8 };
static const float BODY[3][3] = { { 590, 110, 1.0f }, { 1180, 170, 0.55f }, { 2750, 320, 0.3f } };    /* where a body rings, how wide, how strong */

typedef struct { float now, step; } Ramp;       /* walks evenly through one step */
typedef struct { int id, held, young; uint32_t chord; float key, strike, bend, press, slide; } Finger;     /* young: 1 it belongs to the chord that is landing, 2 it gets its voices back. chord: which one it came with */
typedef struct {
  int on, finger, leaving, fresh, mine, quickly;      /* finger: -1 let go. mine: 1 flew here in this chord, 2 was born in it. quickly: steps the level follows fast */
  uint32_t age, rng;
  float gone;                                   /* seconds since it was let go */
  float from, to, pos, vel, origin;             /* semitones; vel in semitones a second */
  float phase, wait, carry, ct;                 /* how far along (0 to 1, after wait), and the speed it came with */
  float strike, strike_to, bend, bend_w, press, press_w, slide, slide_w, share, share_w, lift, slow;
  float env, glow, settled, vib_ph, drift, drift_to, side;
  float pa, pb, ps, power;
  Ramp ia, ib, a1, a2, a3, air, bite, gain;
  float z1[2], z2[2], b1[2][3], b2[2][3], nz;
} Voice;
typedef struct {                        /* one copy. Nothing that changes lives outside it */
  float rate, tempo, knob[K_N], now[K_N], was[K_N];
  Finger f[AGM_NOTES];
  Voice v[VOICES + LEAVING];
  uint32_t age, chords;
  int started, dirty, landing;          /* landing: steps until the chord that lands is complete */
  float bq[3][3], loud, motion, bird[BIRDS];
  float past[2][32];
} Me;

static float clampf(float x, float lo, float hi) { return x > lo ? (x < hi ? x : hi) : lo; }
static float walkf(float sec, float rate) { return 1 - expf(-(float)AGM_STEP / (sec * rate)); }       /* most of the way in `sec` seconds */
static void go(Ramp *r, float to, int at_once) { if (at_once) r->now = to; r->step = (to - r->now) * (1.0f / AGM_STEP); }
static uint32_t dice(uint32_t *r) { *r ^= *r << 13; *r ^= *r >> 17; *r ^= *r << 5; return *r; }        /* chance, seeded, never from outside */
static float noise(uint32_t *r) { return (float)(int32_t)dice(r) * (1.0f / 2147483648.0f); }

static size_t size(float rate, const agm_files *f) { (void)rate; (void)f; return sizeof(Me); }
static int open(void *me, float rate, const agm_files *f) {
  Me *m = me; (void)f; m->rate = rate; m->tempo = 120;
  for (int q = 0; q < 3; q++) {         /* band-passes that let their middle through as it is */
    const float w = TAU * BODY[q][0] / rate, al = sinf(w) * BODY[q][1] / (2 * BODY[q][0]);
    m->bq[q][0] = al / (1 + al); m->bq[q][1] = 2 * cosf(w) / (1 + al); m->bq[q][2] = -(1 - al) / (1 + al);
  }
  return 1;
}

/* ---- who plays ---- */
static Finger *find(Me *m, int id) { for (int i = 0; i < AGM_NOTES; i++) if (m->f[i].held && m->f[i].id == id) return &m->f[i]; return 0; }
static int voices_of(const Me *m, int finger) { int n = 0; for (int i = 0; i < VOICES; i++) n += m->v[i].on && m->v[i].finger == finger; return n; }
static void land(Me *m) { if (!m->landing) { m->landing = 1 + (int)(GATHER * m->rate / AGM_STEP); m->chords++; for (int i = 0; i < VOICES; i++) m->v[i].mine = 0; } m->dirty = 1; }
static void let_go(Voice *v, float lift) { v->finger = -1; v->gone = 0; v->lift = lift; }
static void leave(Me *m, Voice *v) {    /* its place is needed: what it still sounds fades out elsewhere */
  if (v->on && v->env > 1e-4f && !v->fresh) {
    Voice *w = &m->v[VOICES];
    for (int i = VOICES; i < VOICES + LEAVING; i++) if (m->v[i].env * (float)m->v[i].on < w->env * (float)w->on) w = &m->v[i];
    *w = *v; w->finger = -1; if (!w->leaving) w->leaving = 1;
  }
  memset(v, 0, sizeof *v);
}

static void say(void *me, const agm_event *e) {
  Me *m = me; Finger *f;
  switch (e->what) {
    case AGM_NOTE_ON:
      for (f = m->f; f < m->f + AGM_NOTES && f->held; f++) ;
      if (f == m->f + AGM_NOTES) break;
      for (int i = 0; i < AGM_NOTES; i++) if (m->f[i].young == 2) { m->f[i].young = 0; m->landing = 0; }        /* a new chord, not more of the one that came back */
      land(m);
      *f = (Finger){ e->id, 1, 1, m->chords, (float)e->index, clampf(e->v, 0, 1), 0, 0, 0 }; break;
    case AGM_NOTE_OFF:
      if (!(f = find(m, e->id))) break;
      f->held = f->young = 0;
      for (int i = 0; i < VOICES; i++) if (m->v[i].on && m->v[i].finger == (int)(f - m->f)) let_go(&m->v[i], clampf(e->v, 0, 1));
      m->dirty = 1; break;
    case AGM_BEND:  if ((f = find(m, e->id)) && fabsf(e->v) < 1000) f->bend = e->v; break;
    case AGM_PRESS: if ((f = find(m, e->id))) f->press = clampf(e->v, 0, 1); break;
    case AGM_SLIDE: if ((f = find(m, e->id))) f->slide = clampf(e->v, -1, 1); break;
    case AGM_KNOB:  if (e->index >= 0 && e->index < K_N) { m->knob[e->index] = e->v; if (e->index == K_WHOLE) m->dirty = 1; } break;
    case AGM_TEMPO: m->tempo = clampf(e->v, 20, 400); break;
    case AGM_QUIET:
      for (int i = 0; i < AGM_NOTES; i++) m->f[i].held = m->f[i].young = 0;
      for (int i = 0; i < VOICES + LEAVING; i++) { m->v[i].finger = -1; m->v[i].leaving = 2; }
      m->landing = 0; break;
    default: break;
  }
}

/* ---- who goes where ---- */
/* Two rows of places, `few` and `many`: every one of the few gets one of the many, lines never cross, and the way altogether is
 * the shortest there is. got[i]: which of the many the i-th of the few has */
static void shortest(const float *few, int n, const float *many, int k, int *got) {
  float way[AGM_NOTES + VOICES + 1]; unsigned char took[VOICES + 1][VOICES + 1];
  for (int j = 0; j <= k; j++) way[j] = 0;
  for (int i = 1; i <= n; i++) {
    float corner = way[i - 1]; way[i - 1] = 1e9f;
    for (int j = i; j <= k; j++) {
      const float here = corner + fabsf(few[i - 1] - many[j - 1]), up = way[j];
      took[i][j] = here < way[j - 1]; way[j] = took[i][j] ? here : way[j - 1]; corner = up;
    }
  }
  for (int i = n, j = k; i > 0; j--) if (took[i][j]) got[--i] = j - 1;
}
static void fly(Me *m, Voice *v, int finger, float wait) {        /* from where it is, at the speed it has, to the finger's note */
  const Finger *f = &m->f[finger];
  v->pos += v->bend_w - f->bend; v->bend = v->bend_w = f->bend;   /* the last finger's bend becomes part of the way */
  v->from = v->pos; v->to = f->key; v->carry = v->vel; v->ct = 0; v->phase = 0; v->wait = wait; v->finger = finger; v->strike_to = f->strike; v->mine = 1;
}
static void born(Me *m, int finger, float slow) {
  const Finger *f = &m->f[finger]; Voice *v = 0;
  for (int i = 0; i < VOICES && !v; i++) if (!m->v[i].on) v = &m->v[i];
  if (!v) for (int i = 0; i < VOICES; i++) if (m->v[i].finger < 0 && (!v || m->v[i].env < v->env)) v = &m->v[i];
  if (!v) for (int i = 0; i < VOICES; i++) if (voices_of(m, m->v[i].finger) > 1) { v = &m->v[i]; break; }
  if (!v) return;
  leave(m, v);
  v->on = v->fresh = 1; v->finger = finger; v->mine = 2; v->age = ++m->age; v->slow = slow;
  v->pos = v->from = v->to = v->origin = f->key; v->phase = 1; v->strike = v->strike_to = f->strike; v->bend = v->bend_w = f->bend;
  v->press = v->press_w = f->press; v->slide = v->slide_w = f->slide; v->lift = 0.5f; v->settled = 0;
  v->side = (m->age & 1) ? -1.0f : 1.0f;
  v->rng = 0x9E3779B9u ^ (m->age * 2654435761u); if (!v->rng) v->rng = 1;
  v->pa = 0.5f + 0.5f * noise(&v->rng); v->pb = 0.5f + 0.5f * noise(&v->rng); v->ps = 0.5f + 0.5f * noise(&v->rng); v->vib_ph = 0.5f + 0.5f * noise(&v->rng);
}
static float seconds(const Me *m) {
  const int b = (int)clampf(m->knob[K_BEATS] + 0.5f, 0, 6);
  return m->knob[K_SYNC] > 0.5f ? BEATS[b] * 60 / m->tempo : m->knob[K_TIME] * 0.001f;
}
static int beside(const Voice *v, const float *key, int n) { for (int i = 0; i < n; i++) if (fabsf(key[i] - v->pos - v->bend_w) < NEARBY) return 1; return 0; }
static void settle(Me *m) {
  const int whole = m->knob[K_WHOLE] > 0.5f, ways = (int)clampf(m->knob[K_WAYS] + 0.5f, 0, 2);
  int nt = 0, ns = 0, fi[AGM_NOTES], vi[VOICES], to[VOICES], got[VOICES], back = 0, fresh = 0, near = 0;
  float tk[AGM_NOTES], sk[VOICES];
  const int steps = 1 + (int)(GATHER * m->rate / AGM_STEP);
  m->dirty = 0;
  for (int i = 0; i < AGM_NOTES; i++) if (m->f[i].held && !m->f[i].young && !voices_of(m, i)) {       /* a finger whose voice went on to a newer chord gets it back when that is let go */
    int wait = 0; for (int j = 0; j < AGM_NOTES; j++) wait |= m->f[j].held && m->f[j].chord > m->f[i].chord && (m->f[j].young == 1 || voices_of(m, j));
    if (!wait) { m->f[i].young = 2; back = 1; }
  }
  if (back) { land(m); m->dirty = 0; }
  if (!m->landing) return;
  for (int i = 0; i < AGM_NOTES; i++) if (m->f[i].held && m->f[i].young) {       /* the chord that lands, from low to high */
    fresh += m->f[i].young == 1;
    int j = nt++; for (; j > 0 && tk[j - 1] > m->f[i].key; j--) { tk[j] = tk[j - 1]; fi[j] = fi[j - 1]; }
    tk[j] = m->f[i].key; fi[j] = i;
  }
  if (!nt) return;
  const float since = (float)(steps - m->landing) * AGM_STEP / m->rate;         /* Memory counts up to the chord's first note */
  int take = 0;                           /* three notes or more are a new chord, and not fingers added to the one that is held: it takes those voices too */
  if (!whole && fresh >= 3) { for (int i = 0; i < VOICES; i++) near += m->v[i].on && m->v[i].mine != 2 && m->v[i].finger >= 0 && (m->v[i].mine == 1 || (!m->f[m->v[i].finger].young && beside(&m->v[i], tk, nt))); take = near >= 2; }
  for (int i = 0; i < VOICES; i++) {      /* and the voices that are free to go, from low to high */
    Voice *v = &m->v[i]; if (!v->on || v->leaving || v->mine == 2) continue;
    if (v->finger < 0 ? v->gone - since > m->knob[K_MEMORY] + 1e-3f : !(whole || m->f[v->finger].young || (take && beside(v, tk, nt)))) continue;
    if (!v->mine) v->origin = v->pos + v->bend_w;
    int j = ns++; for (; j > 0 && sk[j - 1] > v->origin; j--) { sk[j] = sk[j - 1]; vi[j] = vi[j - 1]; }
    sk[j] = v->origin; vi[j] = i;
  }
  for (int i = 0; i < ns; i++) to[i] = -1;
  if (ways == CROSS) for (int i = 0; i < nt / 2; i++) { const float a = tk[i]; const int b = fi[i]; tk[i] = tk[nt - 1 - i]; fi[i] = fi[nt - 1 - i]; tk[nt - 1 - i] = a; fi[nt - 1 - i] = b; }
  if (ways == WANDER) {                   /* another pairing for every chord, the same one when the song is played again */
    uint32_t r = m->chords * 2654435761u ^ 0x5bd1e995u; if (!r) r = 1;
    int p[VOICES]; const int most = ns > nt ? ns : nt; for (int i = 0; i < most; i++) p[i] = i;
    for (int i = most - 1; i > 0; i--) { const int j = (int)(dice(&r) % (uint32_t)(i + 1)), x = p[i]; p[i] = p[j]; p[j] = x; }
    for (int i = 0; i < most; i++) { if (ns >= nt) { if (i < nt) to[p[i]] = i; } else if (i < ns) to[i] = p[i]; }
  } else if (ns >= nt) { shortest(tk, nt, sk, ns, got); for (int i = 0; i < nt; i++) to[got[i]] = i; }
  else if (ns) { shortest(sk, ns, tk, nt, got); for (int i = 0; i < ns; i++) to[i] = got[i]; }
  if (whole) for (int i = 0; i < ns; i++) if (to[i] < 0) for (int j = 0; j < nt; j++) if (to[i] < 0 || fabsf(tk[j] - sk[i]) < fabsf(tk[to[i]] - sk[i])) to[i] = j;     /* nobody is left behind */
  for (int i = 0; i < ns; i++) if (to[i] < 0 && m->v[vi[i]].finger >= 0 && (whole || m->f[m->v[vi[i]].finger].young)) { m->v[vi[i]].mine = 0; let_go(&m->v[vi[i]], 0.5f); }

  const float trail = m->knob[K_TRAIL] * 0.01f;
  int taken[AGM_NOTES] = { 0 };
  for (int i = 0; i < ns; i++) if (to[i] >= 0) {
    int rank = 0; for (int j = 0; j < nt; j++) rank += tk[j] < tk[to[i]];
    if (trail < 0) rank = nt - 1 - rank;
    fly(m, &m->v[vi[i]], fi[to[i]], nt > 1 ? fabsf(trail) * (float)rank / (float)(nt - 1) : 0); taken[to[i]] = 1;
  }
  for (int i = 0; i < nt; i++) {
    int has = 0;
    for (int n = 0; n < VOICES; n++) if (m->v[n].on && m->v[n].mine == 2 && m->v[n].finger == fi[i]) { if (taken[i]) leave(m, &m->v[n]); else has = 1; }
    if (!taken[i] && !has) born(m, fi[i], ns ? 0.5f * seconds(m) : 0);      /* in a chord that flies, a new note fades in on the way */
  }
}

/* ---- how it moves ---- */
/* The way a hand goes from one place to another: smooth in speed and in push (Flash and Hogan, 1985). Lean hurries its first or its last half */
static float reach(float u, float k) { const float s = u / (u + k * (1 - u)); return s * s * s * (10 + s * (6 * s - 15)); }
static float sine(float p) { const float y = 2 * p - 1, q = -4 * y * (1 - fabsf(y)); return q * (0.775f + 0.225f * fabsf(q)); }      /* p from 0 to 1 */

static void move(Me *m, Voice *v, float dt, float sec) {
  const float end = 1 + v->wait, was = v->pos;
  if (v->phase < end) {
    v->phase += dt / sec; v->ct += dt;
    const float u = clampf(v->phase - v->wait, 0, 1), lean = exp2f(m->now[K_LEAN] * 0.022f);
    const float soft = clampf(sec * end, 0.01f, 0.12f), c = v->ct < soft ? 1 - v->ct / soft : 0;
    v->pos = v->from + (v->to - v->from) * reach(u, 1 / lean) + v->carry * v->ct * c * c * c;       /* the speed it came with dies away in a tenth of a second */
    if (v->phase >= end && c <= 0) v->pos = v->to; else if (v->phase >= end) v->phase = end - 1e-6f;
  }
  v->vel = (v->pos - was) / dt;
  const float far = fabsf(v->to - v->from), fast = far > 0.05f ? clampf(fabsf(v->vel) * sec / (1.875f * far), 0, 1) * clampf(0.35f + far * 0.13f, 0, 1) : 0;
  v->glow += (fast - v->glow) * walkf(fast > v->glow ? 0.04f : 0.05f + 0.35f * clampf(sec, 0, 1), m->rate);
}

/* Once per 32 frames: where this voice is going */
static void aim(Me *m, Voice *v, float sec) {
  const float *k = m->now, rate = m->rate, dt = AGM_STEP / rate, quick = walkf(0.008f, rate);
  const int fresh = v->fresh;
  if (v->finger >= 0) { const Finger *f = &m->f[v->finger]; v->bend = f->bend; v->press = f->press; v->slide = f->slide; v->share = 1 / sqrtf((float)voices_of(m, v->finger)); }
  else { v->press = 0; v->gone += dt; }
  move(m, v, dt, sec);
  if (fresh) { v->bend_w = v->bend; v->press_w = v->press; v->slide_w = v->slide; v->share_w = v->share; v->power = 0.1f; v->quickly = (int)(0.06f / dt); }
  const float turn = v->env < 0.01f ? 1 : walkf(clampf(0.4f * sec, 0.02f, 0.3f), rate);
  v->bend_w += (v->bend - v->bend_w) * quick; v->press_w += (v->press - v->press_w) * quick; v->slide_w += (v->slide - v->slide_w) * quick;
  v->strike += (v->strike_to - v->strike) * turn; v->share_w += (v->share - v->share_w) * turn;

  const float glow = v->glow * k[K_GLOW];
  v->settled += ((v->glow < 0.1f ? 1.0f : 0.0f) - v->settled) * walkf(v->glow < 0.1f ? 0.5f : 0.08f, rate);
  v->drift_to += walkf(0.05f, rate) * (noise(&v->rng) * 3 * sqrtf(rate / 48000) - v->drift_to);
  v->drift += walkf(0.1f, rate) * (v->drift_to - v->drift);
  const float wave = sine(v->vib_ph) * v->settled * k[K_VIB] * (0.6f + 0.6f * v->press_w);
  v->vib_ph += (4.9f + 0.5f * v->drift) * dt; v->vib_ph -= floorf(v->vib_ph);
  const float hz = clampf(440 * exp2f((v->pos + v->bend_w - 69 + 0.45f * wave + 0.05f * v->drift) * (1.0f / 12)), 12, 0.23f * rate);
  const float apart = exp2f((0.01f + 0.22f * k[K_SPREAD] * k[K_SPREAD] + 0.10f * glow) * (1.0f / 24));
  go(&v->ia, hz * apart / rate, fresh); go(&v->ib, hz / apart / rate, fresh);

  /* the filter opens with strike, press, slide and the way */
  const float oct = 7.0f * k[K_TONE] + 3.4f * (v->strike - 0.7f) + 1.8f * v->press_w + 2.2f * v->slide_w + 2.8f * glow;
  const float g = tanf(3.14159265f * clampf(150 * exp2f(oct) * powf(hz * (1.0f / 261.6f), 0.55f), 50, 0.42f * rate) / rate);
  const float damp = 1.35f * exp2f(-4.2f * k[K_RING]), a1 = 1 / (1 + g * (g + damp));
  go(&v->a1, a1, fresh); go(&v->a2, g * a1, fresh); go(&v->a3, g * g * a1, fresh);
  go(&v->bite, 0.46f * clampf((oct - 0.6f) * 0.155f, 0, 1) * clampf(1.5f - hz * 5 / rate * 4, 0.1f, 1), fresh);      /* the soft wave is bent by its own octave: a sine at rest, glass when it opens */
  go(&v->air, 0.9f * k[K_AIR] * k[K_AIR] * (1 + 0.8f * glow), fresh);
  const float amp = 0.17f + 0.83f * powf(v->strike, 1.4f);
  go(&v->gain, GAIN * (0.06f + 1.18f * k[K_LEVEL]) * amp * v->share_w * exp2f(0.75f * v->press_w + 0.45f * glow) * powf(261.6f / clampf(hz, 60, 2000), 0.25f), fresh);
}

static float saw(float p, float inc) {          /* rising, its edge rounded over two samples against foldover */
  float y = 2 * p - 1;
  if (p < inc) { p = 1 - p / inc; y += p * p; } else if (p > 1 - inc) { p = 1 - (1 - p) / inc; y -= p * p; }
  return y;
}
typedef struct { float sine, saw, pulse, sub, far, body, dry, l, r; } Mix;
static Mix mix(const float *k, float side) {
  const float w = k[K_WAVE], pan = side * k[K_WIDTH] * 0.4f, b = k[K_BODY];
  const float s = clampf(w * 2, 0, 1), p = clampf(w * 2 - 1, 0, 1);
  return (Mix){ 1 - s, 0.75f * s, 0.75f * p, 0.9f * k[K_SUB], 1 - 0.85f * k[K_WIDTH], 2.2f * b, 1 - 0.85f * b, sqrtf(1 - pan), sqrtf(1 + pan) };
}
static void sing(Me *m, Voice *v, float *l, float *r) {
  const float *k = m->now, rate = m->rate; const int held = v->finger >= 0;
  float sec = v->leaving ? (v->leaving > 1 ? 0.0009f : 0.012f) : held ? (v->slow > k[K_ATTACK] ? v->slow : k[K_ATTACK]) * (1.3f - 0.6f * v->strike) : k[K_RELEASE] * (1.4f - 0.8f * v->lift);
  if (!held && !v->leaving && v->env < 0.004f) sec = 0.02f;
  const float goal = held ? 1 : 0, rate_env = 1 - expf(-1 / (clampf(sec, 0.0009f, 8) * 0.4f * rate));
  const float follow = 1 - expf(-1 / ((v->quickly > 0 ? 0.012f : 0.070f) * rate));
  const Mix a = mix(m->was, v->side), b = mix(k, v->side);
  if (v->quickly > 0) v->quickly--;
  for (int i = 0; i < AGM_STEP; i++) {
    const float t = (float)(i + 1) / AGM_STEP;
    float s[2], x[2], lvl = 0;
#define AT(q) (a.q + (b.q - a.q) * t)
    v->ia.now += v->ia.step; v->ib.now += v->ib.step; v->a1.now += v->a1.step; v->a2.now += v->a2.step; v->a3.now += v->a3.step; v->air.now += v->air.step; v->bite.now += v->bite.step; v->gain.now += v->gain.step;
    v->env += rate_env * (goal - v->env);
    v->pa += v->ia.now; if (v->pa >= 1) v->pa -= 1;
    v->pb += v->ib.now; if (v->pb >= 1) v->pb -= 1;
    v->ps += 0.25f * (v->ia.now + v->ib.now); if (v->ps >= 1) v->ps -= 1;
    const float ws = AT(sine), wa = AT(saw), wp = AT(pulse);
    for (int o = 0; o < 2; o++) {
      const float p = o ? v->pb : v->pa, inc = o ? v->ib.now : v->ia.now; float y = 0;
      if (ws > 0) { float q = 2 * p; if (q >= 1) q -= 1; q = p + v->bite.now * sine(q); y += ws * sine(q - floorf(q)); }
      if (wa > 0) y += wa * saw(p, inc);
      if (wp > 0) { float q = p + 0.5f; if (q >= 1) q -= 1; y -= wp * saw(q, inc); }
      s[o] = y;
    }
    const float n = noise(&v->rng), sub = AT(sub) * sine(v->ps); v->nz += 0.35f * (n - v->nz);
    const float far = AT(far), air = v->air.now * (n - v->nz), dry = AT(dry), body = AT(body);
    x[0] = s[0] + far * s[1] + sub + air; x[1] = s[1] + far * s[0] + sub + air;
    for (int e = 0; e < 2; e++) {
      const float v3 = x[e] - v->z2[e], v1 = v->a1.now * v->z1[e] + v->a2.now * v3, v2 = v->z2[e] + v->a2.now * v->z1[e] + v->a3.now * v3;
      v->z1[e] = 2 * v1 - v->z1[e]; v->z2[e] = 2 * v2 - v->z2[e];
      const float u = v2 + 0.12f * air; float y = dry * u;
      if (body > 0) for (int q = 0; q < 3; q++) {
        const float *c = m->bq[q], in = c[0] * u, out = in + v->b1[e][q];         /* a band-pass, its two memories */
        v->b1[e][q] = c[1] * out + v->b2[e][q]; v->b2[e][q] = c[2] * out - in;
        y += body * BODY[q][2] * out;
      }
      x[e] = y; lvl += y * y;
    }
    v->power += follow * (0.5f * lvl - v->power);
    const float u = v->gain.now * v->env / sqrtf(v->power + 2e-4f);
    l[i] += x[0] * u * AT(l); r[i] += x[1] * u * AT(r);
  }
#undef AT
}

static void step(Me *m, float *l, float *r) {        /* AGM_STEP frames */
  const float w = walkf(0.012f, m->rate), dt = AGM_STEP / m->rate;
  if (!m->started) { memcpy(m->now, m->knob, sizeof m->now); m->started = 1; }
  memcpy(m->was, m->now, sizeof m->was);
  float moves = 0;
  for (int i = 0; i < K_N; i++) { const float d = m->knob[i] - m->now[i]; if (fabsf(d) < 1e-5f) m->now[i] = m->knob[i]; else m->now[i] += d * w; if (i == K_TONE || (i >= K_BODY && i <= K_SUB) || i == K_WAVE) moves += fabsf(d); }
  if (m->dirty) settle(m);
  if (m->landing && !--m->landing) for (int i = 0; i < AGM_NOTES; i++) m->f[i].young = 0;
  const float sec = clampf(seconds(m), 0.01f, 60);
  float power = 0, motion = 0;
  for (int i = 0; i < AGM_STEP; i++) l[i] = r[i] = 0;
  for (int n = 0; n < VOICES + LEAVING; n++) {
    Voice *v = &m->v[n]; if (!v->on) continue;
    if (moves > 0.002f && v->quickly < (int)(0.02f / dt)) v->quickly = (int)(0.02f / dt);
    aim(m, v, sec); v->fresh = 0;
    if (v->finger >= 0 || v->env > 1e-4f) { sing(m, v, l, r); power += v->env * v->share_w * (0.3f + 0.7f * v->strike) * (0.7f + 0.5f * v->press_w); if (v->glow * v->env > motion) motion = v->glow * v->env; }
    if (v->finger < 0 && v->env <= 1e-4f) {       /* silent, but it remembers where it was */
      v->env = 0; if (v->leaving || v->gone > m->knob[K_MEMORY] + 2 * GATHER) memset(v, 0, sizeof *v);
    }
  }
  m->loud += (clampf(power * 0.5f, 0, 1) - m->loud) * w; m->motion += (motion - m->motion) * w;
}

static float height(float key) { return clampf((key - 24) / 84, 0, 1); }        /* three octaves and a half each way from the middle of the keys */
static void flock(const Me *m, float *out, int n) {       /* the voices on a line, low to the left: a hill for each */
  for (int j = 0; j < n; j++) out[j] = 0;
  for (int i = 0; i < VOICES; i++) { const Voice *v = &m->v[i]; if (!v->on || v->env < 0.004f) continue;
    const float at = height(v->pos + v->bend_w) * (float)(n - 1), top = v->env * v->share_w * (0.35f + 0.35f * v->strike + 0.15f * v->press_w + 0.25f * v->glow), wide = (float)n * (0.014f + 0.012f * v->glow);
    for (int j = 0; j < n; j++) { const float d = ((float)j - at) / wide; if (d * d < 12) out[j] += top * expf(-0.5f * d * d); } }
  for (int j = 0; j < n; j++) out[j] = clampf(out[j], 0, 1);
}
static void render(void *me, const agm_io *io) {
  Me *m = me;
  for (int f = 0; f < io->frames; f += AGM_STEP) step(m, io->out[0] + f, io->out[1] + f);
  io->control[0] = m->loud; io->control[1] = m->motion;
  if (io->view) {
    float *view = io->view; const float w = 1 - expf(-(float)io->frames / (0.06f * m->rate));
    flock(m, view, 48);
    for (int q = 0; q < 2; q++) for (int j = 0; j < 32; j++) {        /* where they have just been: two veils that follow more and more slowly */
      const float x = (float)j * 47 / 31; const int a = (int)x; const float now = view[a] + (view[a < 47 ? a + 1 : 47] - view[a]) * (x - (float)a);
      m->past[q][j] += (now - m->past[q][j]) * (1 - expf(-(float)io->frames / ((now > m->past[q][j] ? 0.03f : q ? 0.9f : 0.3f) * m->rate)));
      view[48 + 32 * q + j] = m->past[q][j];
    }
    view[112] = m->loud; view[113] = m->motion; view[114] = clampf(m->now[K_AIR] * m->loud, 0, 1); view[115] = m->landing ? 1 : 0;
    for (int b = 0; b < BIRDS; b++) {     /* a bird for each of the first twelve voices: it sits at 0, and flies as high as its note */
      const Voice *v = &m->v[b]; const float to = v->on && v->finger >= 0 ? 0.08f + 0.92f * height(v->pos + v->bend_w) : 0;
      m->bird[b] += (to - m->bird[b]) * (to > 0 ? w : 0.25f * w); view[116 + b] = m->bird[b];
    }
    for (int b = 0; b < BIRDS; b++) {     /* for the face the module draws (drawn.h), each of them in five numbers from 160 on: where it is, where it came from and where it goes on the line of pitch, how loud, how much it is on its way */
      const Voice *v = &m->v[b]; const int on = v->on && !v->leaving; float *o = view + 160 + 5 * b;
      o[0] = on ? height(v->pos + v->bend_w) : 0; o[1] = on ? height(v->origin) : 0; o[2] = on ? height(v->to) : 0; o[3] = on ? clampf(v->env, 0, 1) * (v->finger >= 0 ? 1 : 0.5f) : 0; o[4] = on ? clampf(v->glow, 0, 1) : 0;
    }
  }
  if (io->light) {                      /* on a pad: a row for the flock, lifted by the way it makes */
    float line[5]; flock(m, line, 5);
    for (int i = 0; i < AGM_SQUARES; i++) { const float up = (float)(4 - i / 5), d = up - 1 - 2.5f * m->motion; io->light[i] = clampf(line[i % 5] * clampf(1.2f - 0.5f * fabsf(d), 0, 1), 0, 1); }
  }
}

AGM_EXPORT(atelier_syn_chordglide) = { sizeof(agm_module), AGM_ABI, "atelier.syn.chordglide", size, open, 0, say, render, 0, 0, 0 };

#include "drawn.h"
AGM_FACE(atelier_syn_chordglide) = { sizeof(agm_face), sizeof(mu_seen), mu_draw };
