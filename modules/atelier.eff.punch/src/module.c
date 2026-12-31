/* Punch-ins: sixteen pads that do something to whatever plays, for as long as they are held. An effect for Atelier.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 *     12 THIN      13 CLOSE    14 CRUSH    15 ECHO      on top of the others, by how far a finger leans in
 *      8 SHUFFLE    9 GLITCH   10 GATE     11 FREEZE    dealt again by the dice; cut in rhythm; held still
 *      4 STOP       5 REVERSE   6 SCRATCH   7 HALF      the tape
 *      0 ROLL       1 TRIPLET   2 GALLOP    3 BUILD     what was just heard, again
 *
 * It began as app/ag_punch.h of this repository (the first twelve pads), which works on the whole mix of the app's own engine. Here
 * every copy has its state in its own memory, so that one can stand on an instrument and another on everything.
 *
 *   - In time by itself. Every repeat, turn and deal falls on the song's own bar (or, while it is stopped, on a grid that starts with
 *     the touch), whenever the finger came. A finger a little before the beat catches that beat.
 *   - A light touch is the effect as it is meant to be; leaning in takes it further, in four steps for the first twelve.
 *   - Letting go is always home: the music went on underneath. When a pad lets go is a knob (Stay).
 *   - Chance is a pattern: what the dice deal comes round every two bars.
 *   - While nothing is held and no tail rings, what goes in comes out, the same to the last bit. */
#include <math.h>
#include <string.h>
#include "agm.h"
#include "db_dice.h"

enum { SUB = AGM_STEP, HEADS = 4, TOUCHES = 24, PADS = 16, NOTE0 = 36, LATE = 12, COLS = 64 };
enum { R_STAY, R_DICE, R_TOUCH, R_TIGHT, R_CLIMB, R_MIX, R_GRIT, R_FLICK, R_TIME, R_AGAIN, R_CRUSH, R_EDGE, ROWS };   /* module.json's rows, in its order */
enum { ROLL, TRIPLET, GALLOP, BUILD, STOP, REVERSE, SCRATCH, HALF, SHUFFLE, GLITCH, GATE, FREEZE, THIN, CLOSE, CRUSH, ECHO };
enum { WITH_FINGER, TO_BEAT, TO_BAR, TILL_TOUCH };
#define BEAT 24576.0f                                      /* the clock's units */
#define BAR (4.0f * BEAT)

typedef struct { int on, fin, off, id; uint32_t age; int pad, held; float press, slide, bend, late[LATE]; } touch;   /* on: 0 none; fin: a finger is
                                                              there; off: it goes at the next line of (1) a beat, (2) a bar; held: frames */
typedef struct { int on, wait, life; uint32_t i; float f, sp, dsp, g, up, dn, amp, damp; int out, thin, kept; } head;   /* out: frames to its
                                                              end's beginning in this step (-1: it stays); thin: through BUILD's high-pass;
                                                              kept: from a copy (1, 2), not the ring */
typedef struct { float a, b; } svf;

typedef struct {
  float rate, row[ROWS], tempo;
  int S;                                                   /* 1, or 2 at twice the rate: what is counted in frames */
  uint32_t N, KN, EN, ON;                                  /* the lengths of the ring, of a copy, of the echo, of what was heard: powers of two */
  float *ring[2], *pk, *kb[2][2], *eb[2], *ob[2];
  touch t[TOUCHES]; uint32_t ages;
  /* the clock */
  int told, run, was_run; float said; double pos;          /* in beats */
  int free; float fu; int fbar;
  double show;                                             /* the place in the bar, for the picture: it goes on while the song stands */
  /* the ring */
  uint32_t w, full; float x1;
  struct { uint32_t from, to; int n; } k;
  head h[HEADS]; uint32_t cuts;
  float tk, tk_up, tk_dn; int tk_at, tk_to;                /* how much of the music the heads have taken over, 0..1 */
  struct { svf l, r; float m; int tail; } hp;
  struct {                                                 /* what the pad that plays is doing */
    uint32_t age; int pad, z, n, fresh; uint32_t src; int have, hit; uint32_t from; float line, m, ph, base_u;
    uint32_t base; float back; int kind, sub_n; float sub_iv, step_u; uint32_t step_src; int step_hit, land;
  } c;
  float gate; uint32_t gate_age; int gate_z;
  /* the four on top */
  float on[4], lean[4], mix, grit, crushed;                /* smoothed */
  svf fl[2][2]; float g0[2];
  float hold[2], hold_at;
  struct { uint32_t w, full; int ring; float in, gain, again, lp[2], lo[2], t, t1; int fade, fade_n; float top; int quiet; } e;
  struct { int left, n, back; float amp; } thrown; uint32_t ow, ofull;
  float col[COLS]; int col_at; float glow[PADS], pulse;
} pn;

static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float ease(float g) { return g * g * (3.0f - 2.0f * g); }
static int ms(const pn *p, float t) { int n = (int)(t * 0.001f * p->rate); return n < 1 ? 1 : n; }
static float walk(float a, float to, float by) { return a < to ? (a + by > to ? to : a + by) : (a - by < to ? to : a - by); }

/* ---- the fingers -------------------------------------------------------------------------------------------------- */
static touch *find(pn *p, int id) { for (int i = 0; i < TOUCHES; i++) if (p->t[i].on && p->t[i].fin && p->t[i].id == id) return &p->t[i]; return 0; }
/* how far a finger leans in, 0..1: its pressure, or how far it slid up, past the little that any finger does. Touch in the middle: as
   it comes; right: sooner; left: later (all of it is all of it wherever Touch is) */
static float lean_of(const pn *p, const touch *t)
{
  float s = (t->slide - 0.15f) * (1.0f / 0.85f), a = clampf(t->press > s ? t->press : s, 0.0f, 1.0f);
  if (!t->fin) for (int i = 0; i < LATE; i++) if (t->late[i] > a) a = t->late[i];   /* (a finger eases off before it leaves) */
  return a / (a + (1.0f - a) * exp2f(2.0f - 4.0f * p->row[R_TOUCH]) + 1e-9f);
}
static void finger(pn *p, int id, int key)
{
  const int pad = (key - NOTE0) & (PADS - 1);
  touch *t = find(p, id);
  if (t) t->on = 0;
  for (int i = 0; i < TOUCHES; i++) if (p->t[i].on && !p->t[i].fin && p->t[i].pad == pad) {   /* one that stayed: this touch takes it off, or takes it over */
    p->t[i].on = 0;
    if (!p->t[i].off) return;
  }
  t = 0;
  for (int i = 0; !t && i < TOUCHES; i++) if (!p->t[i].on) t = &p->t[i];
  if (!t) { t = &p->t[0]; for (int i = 1; i < TOUCHES; i++) if ((int32_t)(p->t[i].age - t->age) < 0) t = &p->t[i]; }
  memset(t, 0, sizeof *t);
  t->on = t->fin = 1; t->id = id; t->pad = pad; t->age = ++p->ages;
}
static void leave(pn *p, int id, float lift)
{
  touch *t = find(p, id);
  if (!t) return;
  const int stay = (int)p->row[R_STAY];
  if (lift > 0.75f && p->row[R_FLICK] > 0.001f && t->pad != ECHO) {   /* a flick throws what was just heard into the echo */
    int n = (int)(30.0f / p->tempo * p->rate); if (n > (int)p->ON - 4096) n = (int)p->ON - 4096;
    if ((uint32_t)n <= p->ofull) { p->thrown.n = p->thrown.left = n; p->thrown.back = n; p->thrown.amp = p->row[R_FLICK]; }
  }
  if (stay == WITH_FINGER) { t->on = 0; return; }
  t->fin = 0; t->off = stay == TILL_TOUCH ? 0 : stay;
}
static void all_off(pn *p, int fingers_too) { for (int i = 0; i < TOUCHES; i++) if (fingers_too || !p->t[i].fin) p->t[i].on = 0; }

/* ---- the ring ------------------------------------------------------------------------------------------------------ */
static inline float at4(const float *b, uint32_t M, uint32_t i, float f)   /* four points, a cubic (Hermite): the tape at any speed */
{
  float a = b[(i - 1u) & M], y = b[i & M], c = b[(i + 1u) & M], d = b[(i + 2u) & M];
  float c1 = 0.5f * (c - a), c2 = a - 2.5f * y + 2.0f * c - 0.5f * d, c3 = 0.5f * (d - a) + 1.5f * (y - c);
  return ((c3 * f + c2) * f + c1) * f + y;
}
static void keep_on(pn *p)                                 /* what a pad holds on to, copied out of the ring as it comes */
{
  uint32_t end = p->k.from + p->KN; if ((int32_t)(end - p->w) > 0) end = p->w;
  while ((int32_t)(end - p->k.to) > 0) {                   /* (in whole stretches: KN divides N) */
    uint32_t at = p->k.to & (p->KN - 1), n = end - p->k.to; if (n > p->KN - at) n = p->KN - at;
    for (int c = 0; c < 2; c++) memcpy(&p->kb[p->k.n][c][at], &p->ring[c][p->k.to & (p->N - 1)], n * sizeof(float));
    p->k.to += n;
  }
}
static void keep(pn *p, uint32_t from) { p->k.n ^= 1; p->k.from = p->k.to = from; keep_on(p); }
static int has(const pn *p, uint32_t back) { return back + 4096u <= p->full; }
static float loud(const pn *p, uint32_t from, int n)       /* the loudest between two places */
{
  float m = 0;
  for (int i = 0; i <= n; i += SUB) { float v = p->pk[((from + (uint32_t)i) / SUB) & (p->N / SUB - 1)]; if (v > m) m = v; }
  return m;
}
/* where the strongest hit between two places begins (a millisecond before it, for the fade in), or 0 and *hit = 0 */
static uint32_t hit_in(const pn *p, uint32_t from, uint32_t to, int *hit)
{
  const uint32_t M = p->N / SUB - 1;
  float best = 0; uint32_t at = 0;
  *hit = 0;
  if ((int32_t)(to - p->w) > 0) to = p->w;
  for (uint32_t k = from / SUB; (int32_t)(to - k * SUB) >= SUB; k++) {
    float v = p->pk[k & M], a = p->pk[(k - 2u) & M], q = p->pk[(k - 4u) & M], r = p->pk[(k - 1u) & M];
    if (q > a) a = q;
    if (r > v * 0.7f) continue;                            /* (it rose before: that place was the one) */
    if (v > 1.7f * a + 0.02f && v - a > best) { best = v - a; at = k * SUB; *hit = 1; }
  }
  return at - (uint32_t)(0.0012f * p->rate);
}

/* ---- the heads that play from it ---------------------------------------------------------------------------------- */
static void cut(pn *p, int k, float t)                     /* every head that plays fades out from frame k on */
{
  const float dn = 1.0f / (float)ms(p, t);
  for (int i = 0; i < HEADS; i++) { head *h = &p->h[i]; if (h->on) {
    if (h->dn <= 0) { h->out = k; h->dn = dn; }
    else if (h->dn < dn) h->dn = dn; } }
}
static head *play(pn *p, int k, uint32_t i, float sp, float amp, float in, int life)   /* a head from frame k; life: frames to its own fade
                                                              (0: until it is cut) */
{
  head *h = 0;
  for (int j = 0; !h && j < HEADS; j++) if (!p->h[j].on) h = &p->h[j];
  if (!h) { h = &p->h[0]; for (int j = 1; j < HEADS; j++) if (p->h[j].g < h->g) h = &p->h[j]; }   /* (the faintest gives way) */
  memset(h, 0, sizeof *h);
  const uint32_t here = p->w - SUB + (uint32_t)k;
  if ((int32_t)(i + 3u - here) > 0) i = here - 3u;         /* (never past what is there: the cubic reads two frames on) */
  h->on = 1; h->wait = k; h->life = life; h->i = i; h->sp = sp; h->amp = amp; h->up = 1.0f / (float)ms(p, in); h->out = -1;
  return h;
}
static void take(pn *p, int k, float t) { if (p->tk_to != 1) { p->tk_to = 1; p->tk_at = k; p->tk_up = 1.0f / (float)ms(p, t); } }
static void give(pn *p, int k, float t) { if (p->tk_to != 0) { p->tk_to = 0; p->tk_at = k; p->tk_dn = 1.0f / (float)ms(p, t); } }
/* a cut: what plays goes, this comes, in one crossfade: short where a hit begins, longer inside a sound */
static head *jump(pn *p, int k, uint32_t i, float sp, float amp, int hit, int life)
{
  p->cuts++; p->pulse = 1.0f;
  cut(p, k, hit ? 2.5f : 5.0f);
  take(p, k, hit ? 1.0f : 5.0f);
  return play(p, k, i, sp, amp, hit ? 1.0f : 5.0f, life);
}
static void dry(pn *p, int k) { cut(p, k, 5.0f); give(p, k, 5.0f); }

/* ---- the pad that plays ------------------------------------------------------------------------------------------- */
static int zone(int z, float a)                            /* four steps, with some hold at each edge */
{
  static const float EDGE[3] = { 0.22f, 0.50f, 0.80f };
  while (z < 3 && a > EDGE[z] + 0.02f) z++;
  while (z > 0 && a < EDGE[z - 1] - 0.05f) z--;
  return z;
}
static float tight(const pn *p) { float m = p->row[R_TIGHT]; return m < 0.5f ? 1.0f - 0.3f * m : 0.85f - 1.3f * (m - 0.5f); }   /* all of each
                                                              repeat .. a fifth */
static float line(float u, float u1, float iv)             /* the first line of a grid of iv units in [u, u1), or -1 */
{
  int n = (int)(u / iv); float l = (float)n * iv;
  if (l < u) l += iv;
  return l < u1 ? l : -1.0f;
}
static uint32_t near(const pn *p, uint32_t l, int *hit)    /* a hit a little before a line is taken with it, so that no attack is chopped */
{
  uint32_t at = hit_in(p, l - (uint32_t)ms(p, 30.0f), l + (uint32_t)ms(p, 6.0f), hit);
  return *hit ? at : l;
}
static uint32_t slice(pn *p)                               /* the slice a roll repeats: the hit at the line it caught */
{
  if (!p->c.have) {
    uint32_t l = p->c.from + (uint32_t)(int32_t)p->c.line;
    uint32_t at = hit_in(p, l - (uint32_t)ms(p, 45.0f), l + (uint32_t)ms(p, 45.0f), &p->c.hit);
    p->c.src = p->c.hit ? at : l; p->c.have = 1;
    keep(p, p->c.src - 8u);
  }
  return p->c.src;
}
static float again_amp(const pn *p, float iv)              /* one hit again and again is louder than a bar that breathes */
{
  float s = iv * (60.0f / BEAT) / p->tempo;
  return s >= 0.12f ? 0.86f : 0.62f + 0.24f * (s / 0.12f);
}
static void begin(pn *p, const touch *t, float u, float fpu)
{
  const float G = BEAT / 4;
  float f = u / G; int k = (int)f;
  if (f - (float)k > 0.65f) k++;                           /* a little early: that beat is meant, not the one before */
  memset(&p->c, 0, sizeof p->c);
  p->c.age = t->age; p->c.pad = t->pad; p->c.z = zone(0, lean_of(p, t)); p->c.fresh = 1;
  p->c.from = p->w - SUB; p->c.line = ((float)k * G - u) * fpu; p->c.base_u = (float)k * G - u;
  p->c.m = 1.0f;
}
/* one step of it: u .. u1 the clock's units, fpu frames a unit; the step's 32 frames are in the ring already and begin at `now` */
static void run(pn *p, const touch *t, int bar, float u, float u1, float fpu, uint32_t now)
{
  static const float IV[3][4] = { { BEAT / 2, BEAT / 4, BEAT / 8, BEAT / 16 }, { BEAT / 3, BEAT / 6, BEAT / 12, BEAT / 24 }, { BEAT / 4, BEAT / 4, BEAT / 8, BEAT / 8 } };
  static const uint8_t FIG[4] = { 0xDD, 0x49, 0xDD, 0x49 };   /* da, da-da; harder, 3-3-2; harder still, twice as fast */
  const float a = lean_of(p, t), beat = BEAT * fpu;
  float b = t->bend; b = b > 0.4f ? b - 0.4f : b < -0.4f ? b + 0.4f : 0.0f;
  float bend = exp2f(clampf(b, -12.0f, 12.0f) * (1.0f / 12.0f));   /* (a glide bends what repeats) */
  const int z = p->c.z = zone(p->c.z, a), fresh = p->c.fresh;
  p->c.fresh = 0; p->c.ph += u1 - u;
  switch (p->c.pad) {
  case ROLL: case TRIPLET: case GALLOP: case BUILD: {
    float iv, amp = 1.0f, since = p->c.ph - p->c.base_u;   /* (units since the line it caught) */
    float sp = bend * exp2f(clampf(p->row[R_CLIMB] * since * (1.0f / BAR), -24.0f, 24.0f) * (1.0f / 12.0f));
    uint32_t fig = 0xFFu;
    if (p->c.pad == BUILD) {                               /* quarters, eighths, sixteenths, 32nds, half a bar each */
      float q = clampf(since * (1.0f / (8.0f * BEAT)) + 0.25f * (float)z, 0.0f, 1.0f);
      iv = q >= 0.75f ? BEAT / 8 : q >= 0.5f ? BEAT / 4 : q >= 0.25f || !p->c.n ? BEAT / 2 : BEAT;   /* (the first soon) */
      amp = 0.85f + 0.45f * q; sp *= exp2f(0.3f * q);      /* (louder, for what the high-pass takes) */
      if (!p->c.n) p->hp.m = q; else p->hp.m += (q - p->hp.m) * 0.01f;
    } else { iv = IV[p->c.pad][z]; if (p->c.pad == GALLOP) fig = FIG[z]; }
    float l = line(u, u1, iv);
    if (l >= 0 && since > 0.45f * iv) {
      int c = (int)(l / iv + 0.5f);
      if (fig >> (c & 7) & 1u) {
        int k = (int)((l - u) * fpu), life = (int)((p->c.pad == BUILD && !p->c.n && z == 0 ? BEAT : iv) * fpu * tight(p)), most = (int)p->KN - 4096;
        if (p->c.pad == GALLOP && !(fig >> ((c + 1) & 7) & 1u)) life *= 2;   /* (the long one of the figure) */
        uint32_t s = slice(p);
        head *h = jump(p, k, s, sp, amp * again_amp(p, iv), p->c.hit, life < most ? life : most);
        h->thin = p->c.pad == BUILD; h->kept = 1 + p->k.n;
        p->c.n++;
      }
    }
    for (int i = 0; i < HEADS; i++) if (p->h[i].on && p->h[i].dn <= 0) p->h[i].dsp = (sp - p->h[i].sp) * (1.0f / SUB);
    break; }
  case STOP: {                                             /* the tape brakes: over two beats, one, a half, a quarter */
    static const float T[4] = { 2.0f, 1.0f, 0.5f, 0.25f };
    if (fresh) jump(p, 0, now, 1.0f, 1.0f, 0, 0);
    p->c.m -= (float)SUB / (T[z] * beat); if (p->c.m < 0) p->c.m = 0;
    float sp = p->c.m * p->c.m, amp = sp < 0.125f ? sp * 8.0f : 1.0f;
    for (int i = 0; i < HEADS; i++) { head *h = &p->h[i]; if (h->on && h->dn <= 0) { h->dsp = (sp - h->sp) * (1.0f / SUB); h->damp = (amp - h->amp) * (1.0f / SUB); } }
    break; }
  case REVERSE: {                                          /* each beat backwards (a half, a quarter, an eighth of one) */
    static const float W[4] = { BEAT, BEAT / 2, BEAT / 4, BEAT / 8 };
    if (fresh) jump(p, 0, now - 1u, -1.0f, 1.0f, 0, 0);
    float l = line(u, u1, W[z]);
    if (l >= 0 && !(fresh && l == u)) { int k = (int)((l - u) * fpu); jump(p, k, now + (uint32_t)k - 1u, -1.0f, 1.0f, 0, 0); }
    break; }
  case SCRATCH: {                                          /* pushed and pulled over the last hit, in time */
    static const float P[4] = { BEAT, BEAT / 2, BEAT / 3, BEAT / 4 };
    const float most = (float)(p->KN - 8400);
    float per = P[z], reach = 0.7f * per * fpu, ph = u1 / per; ph -= (float)(int)ph;
    if (reach > most) reach = most;
    if (fresh) {
      int hit; uint32_t at = hit_in(p, now - (uint32_t)(0.6f * beat), now, &hit), behind = (uint32_t)clampf(0.75f * beat, 0.0f, most) + 4200u;
      p->c.base = hit && (int32_t)(at + (uint32_t)(0.35f * beat) - now) < 0 ? at + (uint32_t)(0.35f * beat) : now;
      p->c.back = 0.5f * reach * (1.0f - cosf(6.2831853f * (u / per - (float)(int)(u / per)))); p->c.m = 0;
      keep(p, p->c.base - behind);
      jump(p, 0, p->c.base - (uint32_t)p->c.back - 1u, 0.0f, 0.0f, 0, 0)->kept = 1 + p->k.n;
    }
    const float to = 0.5f * reach * (1.0f - cosf(6.2831853f * ph));   /* how far back the hand is at the step's end */
    const float was = p->c.m, sp = was + clampf((clampf((p->c.back - to) * (0.5f / SUB), -4.0f, 4.0f) - was) * 0.5f, -0.35f, 0.35f);   /* (a hand does not turn a corner) */
    const float v = fabsf(sp), amp = v < 1.0f ? ease(v) : 1.0f;   /* (a needle that stands gives nothing) */
    p->c.m = sp; p->c.back -= 0.5f * (was + sp) * (float)SUB;
    for (int i = 0; i < HEADS; i++) { head *h = &p->h[i]; if (h->on && h->dn <= 0) { h->sp = was; h->dsp = (sp - was) * (1.0f / SUB); h->damp = (amp - h->amp) * (1.0f / SUB); } }
    break; }
  case HALF: {                                             /* half speed; it catches up on the bar (half, a beat, half a beat) */
    static const float W[4] = { BAR, 2 * BEAT, BEAT, BEAT / 2 };
    if (fresh) jump(p, 0, now, 0.5f, 1.0f, 0, 0);
    float l = line(u, u1, W[z]);
    if (l >= 0 && !(fresh && l == u)) { int k = (int)((l - u) * fpu), hit; uint32_t at = near(p, now + (uint32_t)k, &hit); jump(p, k, at, 0.5f, 1.0f, hit, 0); }
    break; }
  case SHUFFLE: case GLITCH: {
    /* eighths. On each line the dice say what this one is, by its place in two bars; between the lines a ratchet goes on. It
       begins on the next sixteenth: an eighth that is half over is dealt as it would have been */
    const float S = BEAT / 2, H = BEAT / 4;
    const uint32_t lane = dice_lane((uint32_t)p->row[R_DICE] + 1u, (uint32_t)p->c.pad);
    float l = line(u, u1, p->c.n ? S : H);
    if (l >= 0) {
      int k = (int)((l - u) * fpu), s = (int)(l / S), hit = 0;
      float in = l - (float)s * S;                         /* (H when it begins in the middle of one) */
      uint32_t at = now + (uint32_t)k, len = (uint32_t)(S * fpu), step = at - (uint32_t)(in * fpu);
      uint32_t w = (uint32_t)(((bar & 1) * 8 + s) & 15), r = dice_roll(lane, 1u, w);
      float was = has(p, 9u * len) ? loud(p, step - 8u * len, (int)len) : 0;   /* what was here a bar ago: a hit is not traded for a hole,
                                                              nor anything for silence */
      for (uint32_t q = 1; q < 4; q++) { float v = 0.3f * loud(p, step - q * len, (int)len); if (v > was) was = v; }
      static const uint32_t PS[4] = { 36000, 46000, 56000, 65536 }, PG[4] = { 26000, 38000, 50000, 62000 };
      p->c.kind = 0; p->c.sub_iv = 0; p->c.step_u = l - in; p->c.n++;
      if (dice_hit(lane, 0u, w, p->c.pad == SHUFFLE ? PS[z] : PG[z])) {
        if (p->c.pad == SHUFFLE) {
          for (uint32_t j = 0; j < 4 && !p->c.kind; j++) { /* another eighth of the last half bar (leaning in: of the last bar) */
            uint32_t d = 1u + ((r >> (8u * j)) & 255u) % (z < 2 ? 3u : 7u), q = step - d * len;
            if (!has(p, d * len) || loud(p, q, (int)len) < 0.35f * was) continue;
            if (in <= 0) q = near(p, q, &hit);
            jump(p, k, q + (uint32_t)(in * fpu), 1.0f, 1.0f, hit, 0); p->c.kind = 1;
          }
        } else {
          uint32_t what = r & 15u, d = 1u + ((r >> 8) & 255u) % 7u;
          if (what < 7) {                                  /* a ratchet: this eighth's own beginning, again and again */
            static const uint8_t N[4][4] = { { 2, 3, 4, 2 }, { 3, 4, 4, 6 }, { 4, 6, 8, 3 }, { 6, 8, 8, 4 } };
            p->c.kind = 2; p->c.sub_iv = S / (float)N[z][(r >> 4) & 3u]; p->c.step_src = step; p->c.step_hit = -1;
          } else if (what < 10) { if (loud(p, at - len, (int)len) >= 0.35f * was) { jump(p, k, at - 1u, -1.0f, 1.0f, 0, 0); p->c.kind = 3; } }
          else if (what < 12) { uint32_t q = near(p, at, &hit); jump(p, k, q, 0.5f, 1.0f, hit, 0); p->c.kind = 4; }
          else if (what < 14) { if (loud(p, at - 2u * len, (int)(2u * len)) >= 0.35f * was) { uint32_t q = near(p, at - 2u * len, &hit); jump(p, k, q, 2.0f, 1.0f, hit, 0); p->c.kind = 5; } }
          else if (has(p, d * len) && loud(p, step - d * len, (int)len) >= 0.35f * was) { uint32_t q = near(p, step - d * len, &hit); jump(p, k, q + (uint32_t)(in * fpu), 1.0f, 1.0f, hit, 0); p->c.kind = 6; }
        }
      }
      if (!p->c.kind || p->c.kind == 2) dry(p, k);         /* what is played now is heard between the dice's own */
    }
    if (p->c.kind == 2) {
      float o = u - p->c.step_u; if (o < -0.5f * BAR) o += BAR;   /* (it began on the bar's line, and the bar went round) */
      float q = line(o < 0 ? 0 : o, o + (u1 - u), p->c.sub_iv);
      if (q > 0.5f * p->c.sub_iv && q < S - 0.5f * p->c.sub_iv) {
        if (p->c.step_hit < 0) p->c.step_src = near(p, p->c.step_src, &p->c.step_hit);
        int k = (int)((q - o) * fpu); if (k < 0) k = 0; if (k > SUB - 1) k = SUB - 1;
        jump(p, k, p->c.step_src, 1.0f, again_amp(p, p->c.sub_iv), p->c.step_hit, (int)(p->c.sub_iv * fpu * tight(p)));
      }
    }
    break; }
  case FREEZE: {                                           /* the tape slows to a stand, the pitch stays: grains, each laid where it
                                                              fits the one before (Verhelst and Moulines' WSOLA) */
    const int hop = ms(p, 48.0f), look = 768 * p->S;
    float r = 0.35f * (1.0f - a * 1.25f); if (r < 0) r = 0;
    const uint32_t before = (uint32_t)(ms(p, 33.0f) + look + 64);
    if (fresh) { p->c.base = now; p->c.sub_n = 0; }
    /* what is kept does not last for ever where it still creeps on: it comes back to the music on a bar's line */
    uint32_t far = p->c.base - p->k.from;
    if (p->c.n && ((far > p->KN / 2 && line(u, u1, BAR) >= 0) || far > p->KN - (uint32_t)(4 * hop))) { p->c.base = now; p->c.sub_n = 0; p->c.have = 0; }
    p->c.back += r * (float)SUB; { int w = (int)p->c.back; p->c.base += (uint32_t)w; p->c.back -= (float)w; }
    if (p->c.sub_n <= 0) {
      uint32_t at = p->c.base;
      const head *o = 0;
      for (int i = 0; i < HEADS; i++) if (p->h[i].on && (!o || p->h[i].g > o->g)) o = &p->h[i];
      if (!p->c.have) { p->c.have = 1; keep(p, at - before); }
      if (p->c.n && o) {
        const float *kl = p->kb[p->k.n][0], *kr = p->kb[p->k.n][1], *ol = o->kept ? p->kb[o->kept - 1][0] : p->ring[0], *or_ = o->kept ? p->kb[o->kept - 1][1] : p->ring[1];
        const uint32_t OM = o->kept ? p->KN - 1 : p->N - 1, KM = p->KN - 1;
        const int st = 6 * p->S, span = ms(p, 9.0f); int best = 0; float top = -1e30f;
        at -= (uint32_t)(dice_roll(0x46525aU, 0u, (uint32_t)p->c.n) % (uint32_t)ms(p, 24.0f));   /* (never the same grain twice: no buzz) */
        for (int pass = 0; pass < 2; pass++) {
          int c0 = pass ? best - st : -span, c1 = pass ? best + st : span, dc = pass ? p->S : st;
          for (int c = c0; c <= c1; c += dc) {
            float s = 0, e = 1e-6f;
            for (int i = -look; i < 0; i += st) {          /* (what came before both: after them, it may not be there yet) */
              float x = ol[(o->i + (uint32_t)i) & OM] + or_[(o->i + (uint32_t)i) & OM], y = kl[(at + (uint32_t)(c + i)) & KM] + kr[(at + (uint32_t)(c + i)) & KM];
              s += x * y; e += y * y;
            }
            s = s > 0 ? s * s / e : -s * s / e;
            if (s > top) { top = s; best = c; }
          }
        }
        at += (uint32_t)best;
        if ((int32_t)(at + (uint32_t)(2 * hop) - now) > hop) at = now - (uint32_t)hop;   /* (never past what is there) */
      }
      cut(p, 0, p->c.n ? 48.0f : 5.0f); take(p, 0, 5.0f);
      play(p, 0, at, 1.0f, 1.0f, p->c.n ? 48.0f : 5.0f, 0)->kept = 1 + p->k.n;
      p->c.n++; p->c.sub_n += hop;
    }
    p->c.sub_n -= SUB;
    break; }
  default: break;
  }
}
static void land(pn *p, uint32_t now)                      /* the pad let go: the music is where it would have been. A hit that came just
                                                              before is still heard, late by as much */
{
  int hit;
  uint32_t at = hit_in(p, now - (uint32_t)ms(p, 45.0f), now, &hit);
  int covered = p->tk_to == 1;                             /* (the heads had the music: the hit was not heard) */
  p->c.pad = -1;
  if (covered && hit) { jump(p, 0, at, 1.0f, 1.0f, 1, ms(p, 70.0f)); p->c.land = ms(p, 70.0f); }
  else { dry(p, 0); p->c.land = 0; }
}

/* ---- the four on top ----------------------------------------------------------------------------------------------- */
static inline void svf_step(svf *s, float g, float k, float x, float *lp, float *hp)   /* (Simper's trapezoidal state-variable filter) */
{
  float a1 = 1.0f / (1.0f + g * (g + k)), v3 = x - s->b, v1 = a1 * s->a + g * a1 * v3, v2 = s->b + g * v1;
  s->a = 2.0f * v1 - s->a; s->b = 2.0f * v2 - s->b;
  *lp = v2; *hp = x - k * v1 - v2;
}
static float g_of(const pn *p, float hz) { float f = hz / p->rate; return tanf(3.14159265f * (f > 0.45f ? 0.45f : f)); }
static void echo_wake(pn *p) { if (!p->e.ring) { p->e.ring = 1; p->e.full = 0; p->e.lp[0] = p->e.lp[1] = p->e.lo[0] = p->e.lo[1] = 0; p->e.t = p->e.t1 = 0; p->e.fade = 0; p->e.quiet = 0; } }

/* THIN, CLOSE, CRUSH, ECHO, on 32 frames of what is heard */
static void on_top(pn *p, float *l, float *r)
{
  float want[4] = { -1, -1, -1, -1 };
  for (int i = 0; i < TOUCHES; i++) { const touch *t = &p->t[i]; if (t->on && t->pad >= THIN) { float a = lean_of(p, t); if (a > want[t->pad - THIN]) want[t->pad - THIN] = a; } }
  const float step = (float)SUB / (float)ms(p, 6.0f), slow = 1.0f - expf(-(float)SUB / (0.012f * p->rate));
  float was[4];
  for (int j = 0; j < 4; j++) {
    was[j] = p->on[j];
    if (want[j] >= 0) p->lean[j] = p->on[j] <= 0 ? want[j] : p->lean[j] + (want[j] - p->lean[j]) * slow;
    p->on[j] = walk(p->on[j], want[j] >= 0 ? 1.0f : 0.0f, step);
  }
  for (int f = 0; f < 2; f++) {                            /* what is under the hand leaves from the bottom, or from the top */
    if (was[f] <= 0 && p->on[f] <= 0) { p->fl[f][0].a = p->fl[f][0].b = p->fl[f][1].a = p->fl[f][1].b = 0; continue; }
    const float hz = f ? 1400.0f * exp2f(-3.6f * p->lean[1]) : 260.0f * exp2f(4.2f * p->lean[0]), k = 1.6f - 1.42f * p->row[R_EDGE];
    const float g1 = g_of(p, hz), g0 = was[f] <= 0 ? g1 : p->g0[f]; p->g0[f] = g1;
    for (int j = 0; j < SUB; j++) {
      const float q = (float)(j + 1) * (1.0f / SUB), g = g0 + (g1 - g0) * q, m = ease(was[f] + (p->on[f] - was[f]) * q);
      float lp, hp;
      svf_step(&p->fl[f][0], g, k, l[j], &lp, &hp); l[j] += m * ((f ? lp : hp) - l[j]);
      svf_step(&p->fl[f][1], g, k, r[j], &lp, &hp); r[j] += m * ((f ? lp : hp) - r[j]);
    }
  }
  p->crushed += (p->row[R_CRUSH] - p->crushed) * slow;
  if (was[2] > 0 || p->on[2] > 0) {                        /* fewer samples, and fewer steps */
    const float a = p->crushed * (0.35f + 0.65f * p->lean[2]), hop = p->rate / (15000.0f * exp2f(-4.2f * a)), st = exp2f(10.0f - 7.5f * a);
    for (int j = 0; j < SUB; j++) {
      p->hold_at += 1.0f;
      if (p->hold_at >= hop) { p->hold_at -= hop; if (p->hold_at > 1.0f) p->hold_at = 0; p->hold[0] = floorf(l[j] * st + 0.5f) / st; p->hold[1] = floorf(r[j] * st + 0.5f) / st; }
      const float m = ease(was[2] + (p->on[2] - was[2]) * (float)(j + 1) * (1.0f / SUB));
      l[j] += m * (p->hold[0] - l[j]); r[j] += m * (p->hold[1] - r[j]);
    }
  } else p->hold_at = 1e9f;

  /* the echo: from side to side, a little darker and thinner each time. It rings on when the pad lets go */
  if (want[3] >= 0 || p->thrown.left > 0) echo_wake(p);
  if (!p->e.ring) return;
  static const float T[5] = { 0.25f, 0.5f, 0.75f, 1.0f, 1.5f };
  float t = floorf(T[(int)p->row[R_TIME]] * 60.0f / p->tempo * p->rate); if (t > (float)(p->EN - 64)) t = (float)(p->EN - 64);
  if (p->e.t <= 0) p->e.t = p->e.t1 = t;
  if (t != p->e.t1 && p->e.fade <= 0) { p->e.t = p->e.t1; p->e.t1 = t; p->e.fade = p->e.fade_n = ms(p, 30.0f); }   /* (another length: one crossfade) */
  const float lasts = p->run ? 14.0f : 7.0f;               /* (seconds to a thousandth, at most) */
  float again = 0.15f + 0.8f * p->row[R_AGAIN], cap = powf(10.0f, -3.0f * t / (p->rate * lasts)); if (again > cap) again = cap;
  const float in1 = want[3] >= 0 ? 0.45f + 0.55f * p->lean[3] : 0.0f, din = (in1 - p->e.in) * (1.0f / SUB), dag = (again - p->e.again) * (1.0f / SUB);
  const float c = 1.0f - expf(-6.2831853f * 4200.0f / p->rate), d = 1.0f - expf(-6.2831853f * 140.0f / p->rate);
  const uint32_t M = p->EN - 1, OM = p->ON - 1;
  float top = 0;
  for (int j = 0; j < SUB; j++) {
    p->e.in += din; p->e.again += dag;
    float x[2] = { l[j] * p->e.in, r[j] * p->e.in }, y[2];
    if (p->thrown.left > 0) {
      const int n = p->thrown.n, at = n - p->thrown.left, ed = ms(p, 4.0f); float g = p->thrown.amp;
      if (at < ed) g *= (float)at / (float)ed;
      if (p->thrown.left < ed) g *= (float)p->thrown.left / (float)ed;
      const uint32_t o = p->ow - SUB + (uint32_t)j - (uint32_t)p->thrown.back;
      x[0] += p->ob[0][o & OM] * g; x[1] += p->ob[1][o & OM] * g; p->thrown.left--;
    }
    const uint32_t t0 = (uint32_t)p->e.t, t1 = (uint32_t)p->e.t1;
    const float fd = p->e.fade > 0 ? (float)p->e.fade / (float)p->e.fade_n : 0.0f;
    for (int s = 0; s < 2; s++) {
      float v = t1 <= p->e.full ? p->eb[s][(p->e.w - t1) & M] : 0.0f;
      if (fd > 0) { float o = t0 <= p->e.full ? p->eb[s][(p->e.w - t0) & M] : 0.0f; v += (o - v) * fd; }
      y[s] = v;
    }
    if (p->e.fade > 0) p->e.fade--;
    const float mid = 0.5f * (x[0] + x[1]);
    const float fb[2] = { mid + 0.35f * (x[0] - x[1]) + y[1] * p->e.again, y[0] };   /* (in on the left, then over to the other side) */
    for (int s = 0; s < 2; s++) {
      float v = fb[s]; v = v / (1.0f + 0.12f * fabsf(v));
      p->e.lp[s] += c * (v - p->e.lp[s]); p->e.lo[s] += d * (p->e.lp[s] - p->e.lo[s]);
      p->eb[s][p->e.w & M] = p->e.lp[s] - p->e.lo[s];
      float q = fabsf(y[s]) + fabsf(p->eb[s][p->e.w & M]); if (q > top) top = q;
    }
    p->e.w++; if (p->e.full < p->EN) p->e.full++;
    p->e.gain = walk(p->e.gain, p->e.quiet ? 0.0f : 1.0f, 1.0f / (float)ms(p, 4.0f));
    l[j] += y[0] * p->e.gain * 0.9f; r[j] += y[1] * p->e.gain * 0.9f;
  }
  if (top > 6e-5f || want[3] >= 0 || p->thrown.left > 0) p->e.top = 0; else p->e.top += SUB;
  if (p->e.top > t + (float)(4 * SUB) || (p->e.quiet && p->e.gain <= 0)) { p->e.ring = 0; p->e.quiet = 0; p->e.gain = 0; p->e.in = 0; p->e.top = 0; }
}

/* ---- 32 frames ----------------------------------------------------------------------------------------------------- */
static void sub32(pn *p, const float *il, const float *ir, float *l, float *r)
{
  const uint32_t now = p->w, NM = p->N - 1;
  const float upf = p->tempo * BEAT / (60.0f * p->rate), fpu = 1.0f / upf, du = upf * (float)SUB;
  float top = 0, x1 = p->x1;
  for (int j = 0; j < SUB; j++) {                          /* into the ring, always: a pad needs what was before it */
    const uint32_t i = (now + (uint32_t)j) & NM;
    l[j] = p->ring[0][i] = il[j]; r[j] = p->ring[1][i] = ir[j];
    float m = 0.5f * (l[j] + r[j]), a = fabsf(l[j]), b = fabsf(r[j]), v = (a > b ? a : b) + 3.0f * fabsf(m - x1); x1 = m;
    if (v > top) top = v;
  }
  p->x1 = x1; p->pk[(now / SUB) & (p->N / SUB - 1)] = top;
  p->w = now + SUB; if (p->full < p->N) p->full += SUB;

  /* the grid */
  int any = 0; for (int i = 0; i < TOUCHES; i++) any |= p->t[i].on;
  float u; int bar;
  if (p->run) {
    const double b4 = floor(p->pos * 0.25); bar = (int)b4; u = (float)((p->pos - 4.0 * b4) * (double)BEAT);
    p->pos += (double)p->tempo * SUB / (60.0 * (double)p->rate); p->free = 0;
  } else {
    if (!any) p->free = 0;
    else if (!p->free) { p->free = 1; p->fu = 0; p->fbar = 0; }
    else { p->fu += du; if (p->fu >= BAR) { p->fu -= BAR; p->fbar++; } }
    u = p->fu; bar = p->fbar;
  }
  /* what stayed after its finger left goes on a line: the first one that leaves it a fair share of a beat, or of a bar */
  for (int i = 0; i < TOUCHES; i++) {
    touch *t = &p->t[i];
    if (!t->on) continue;
    if (t->fin) t->late[(t->held / ms(p, 10.0f)) % LATE] = t->press > t->slide ? t->press : (t->slide - 0.15f) * (1.0f / 0.85f);
    t->held += SUB;
    if (t->fin || !t->off) continue;
    const float iv = t->off == TO_BAR ? BAR : BEAT, been = (float)t->held * upf;
    if (been > 0.65f * iv && (line(u, u + du, iv) >= 0 || (t->id >= 0 && u - iv * floorf(u / iv) < 0.06f * p->rate * upf))) t->on = 0;   /* (a finger that left
                                                              just after the line meant that line) */
    t->id = -1;
  }

  const touch *t = 0, *gt = 0;                            /* the newest finger on a pad that plays, and on GATE */
  for (int i = 0; i < TOUCHES; i++) {
    const touch *q = &p->t[i];
    if (!q->on || q->pad >= THIN) continue;
    if (q->pad == GATE) { if (!gt || (int32_t)(q->age - gt->age) > 0) gt = q; }
    else if (!t || (int32_t)(q->age - t->age) > 0) t = q;
  }
  any = 0; for (int i = 0; i < TOUCHES; i++) any |= p->t[i].on;
  int busy = any || p->c.pad >= 0 || p->tk > 0 || p->tk_to || p->gate < 1.0f || p->hp.tail > 0 || p->e.ring || p->thrown.left > 0;
  for (int i = 0; i < 4; i++) busy |= p->on[i] > 0;
  for (int i = 0; i < HEADS; i++) busy |= p->h[i].on;
  const float slew = (float)SUB / (0.02f * p->rate), mix0 = p->mix, grit0 = p->grit;
  p->mix = walk(p->mix, p->row[R_MIX], slew); p->grit = walk(p->grit, p->row[R_GRIT], slew);
  if (!busy) { p->ofull = 0; return; }                    /* (as it came, to the last bit) */

  keep_on(p);
  if (t && (p->c.pad < 0 || p->c.age != t->age)) { begin(p, t, u, fpu); if (t->pad <= BUILD || t->pad == SHUFFLE || t->pad == GLITCH) dry(p, 0); }
  else if (!t && p->c.pad >= 0) land(p, now);
  if (t) run(p, t, bar, u, u + du, fpu, now);
  else if (p->c.land > 0) { p->c.land -= SUB; if (p->c.land <= 0) dry(p, 0); }

  float wl[SUB] = { 0 }, wr[SUB] = { 0 }, tl[SUB] = { 0 }, tr[SUB] = { 0 }; int thin = 0;
  for (int i = 0; i < HEADS; i++) {
    head *h = &p->h[i];
    if (!h->on) continue;
    float *ol = h->thin ? tl : wl, *or_ = h->thin ? tr : wr; thin |= h->thin;
    float up = h->sp + (float)SUB * h->dsp; if (up < h->sp) up = h->sp;
    const uint32_t end = h->kept && (int32_t)(p->k.to - h->i) > 0 && h->kept == 1 + p->k.n ? p->k.to : p->w;
    if (h->wait <= 0 && up > 1.0f && (int32_t)(h->i + (uint32_t)(up * (float)SUB) + 4u - end) > 0) {   /* (it caught up with now, or with the end
                                                              of what was kept: now goes on, the other fades) */
      if (end == p->w) { if (h->sp > 1.0f) h->sp = 1.0f; h->dsp = 0; }
      else if (h->dn <= 0) { h->dn = 1.0f / (float)SUB; h->out = 0; }
    }
    const float *b0 = h->kept ? p->kb[h->kept - 1][0] : p->ring[0], *b1 = h->kept ? p->kb[h->kept - 1][1] : p->ring[1];
    const uint32_t M = h->kept ? p->KN - 1 : NM;
    for (int j = 0; j < SUB; j++) {
      if (h->wait > 0) { h->wait--; if (h->out > 0) h->out--; continue; }
      const int going = h->dn > 0 && h->out <= 0;
      if (h->out > 0) h->out--;
      if (going) { h->g -= h->dn; if (h->g <= 0) { h->on = 0; break; } }
      else if (h->g < 1.0f) { h->g += h->up; if (h->g > 1.0f) h->g = 1.0f; }
      if (h->life > 0 && --h->life == 0 && h->dn <= 0) { h->dn = 1.0f / (float)ms(p, 4.0f); h->out = 0; }
      const float g = ease(h->g) * h->amp;
      ol[j] += at4(b0, M, h->i, h->f) * g; or_[j] += at4(b1, M, h->i, h->f) * g;
      h->sp += h->dsp; h->amp += h->damp; h->f += h->sp;
      const int w = (int)floorf(h->f); h->i += (uint32_t)w; h->f -= (float)w;
    }
    h->dsp = h->damp = 0; if (h->on && h->dn > 0) h->out = 0;
  }
  if (thin) p->hp.tail = ms(p, 60.0f);
  if (p->hp.tail > 0) {                                    /* the lows drain on the way up */
    const float g = g_of(p, 20.0f * exp2f(5.6f * p->hp.m)); float lp, hp;
    for (int j = 0; j < SUB; j++) { svf_step(&p->hp.l, g, 1.2f, tl[j], &lp, &hp); wl[j] += hp; svf_step(&p->hp.r, g, 1.2f, tr[j], &lp, &hp); wr[j] += hp; }
    p->hp.tail -= SUB; if (p->hp.tail <= 0) memset(&p->hp, 0, sizeof p->hp);
  }
  float tk = p->tk;
  for (int j = 0; j < SUB; j++) {
    if (p->tk_at > 0) p->tk_at--;
    else if (p->tk_to) { tk += p->tk_up; if (tk > 1.0f) tk = 1.0f; }
    else { tk -= p->tk_dn; if (tk < 0) tk = 0; }
    const float q = (float)(j + 1) * (1.0f / SUB), mix = mix0 + (p->mix - mix0) * q, gr = grit0 + (p->grit - grit0) * q, d = 1.0f - mix * ease(tk);
    if (gr > 0) {                                          /* a tape driven too hard: the odd harmonics, and a little of the even */
      const float in = 1.0f + 9.0f * gr * gr, off = 0.15f * gr, z = off / (1.0f + off), out = 1.3f / (1.0f + 2.0f * gr), w = gr < 0.2f ? gr * 5.0f : 1.0f;
      const float a = wl[j] * in + off, b = wr[j] * in + off;
      wl[j] += ((a / (1.0f + fabsf(a)) - z) * out - wl[j]) * w; wr[j] += ((b / (1.0f + fabsf(b)) - z) * out - wr[j]) * w;
    }
    l[j] = l[j] * d + wl[j] * mix; r[j] = r[j] * d + wr[j] * mix;
  }
  p->tk = tk;

  /* GATE, on what is heard now: every sixteenth cut in half; 3-3-2; ten of sixteen, as evenly as they go; every 32nd */
  if (gt || p->gate < 1.0f) {
    static const uint32_t PAT[4] = { 0xFFFFu, 0x4949u, 0x5B5Bu, 0xFFFFu };
    const float up = 1.0f / (float)ms(p, 1.5f), dn = 1.0f / (float)ms(p, 7.0f); float iv = BEAT / 4, part = 0.8f;
    if (gt) {
      if (gt->age != p->gate_age) { p->gate_age = gt->age; p->gate_z = 0; }
      p->gate_z = zone(p->gate_z, lean_of(p, gt)); part = (p->gate_z == 1 || p->gate_z == 2 ? 0.94f : 0.59f) * tight(p);
      if (p->gate_z == 3) iv = BEAT / 8;
    } else p->gate_age = 0;
    for (int j = 0; j < SUB; j++) {
      float want = 1.0f;
      if (gt) { float q = (u + upf * (float)j) / iv; int s = (int)q; want = (p->gate_z == 3 || (PAT[p->gate_z] >> (s & 15) & 1u)) && q - (float)s < part ? 1.0f : 0.0f; }
      p->gate = walk(p->gate, want, p->gate < want ? up : dn);
      const float g = 1.0f - p->mix * (1.0f - ease(p->gate));
      l[j] *= g; r[j] *= g;
    }
  }
  on_top(p, l, r);
  for (int j = 0; j < SUB; j++) { const uint32_t i = (p->ow + (uint32_t)j) & (p->ON - 1); p->ob[0][i] = l[j]; p->ob[1][i] = r[j]; }   /* what was heard, for a flick */
  p->ow += SUB; if (p->ofull < p->ON) p->ofull += SUB;
}

/* ---- what the app calls -------------------------------------------------------------------------------------------- */
static size_t up64(size_t n) { return (n + 63u) & ~(size_t)63u; }
static void lengths(float rate, uint32_t *N, uint32_t *KN, uint32_t *EN, uint32_t *ON)
{
  const uint32_t S = rate > 60000.0f ? 2u : 1u;
  *N = 262144u * S; *KN = 65536u * S; *EN = 131072u * S; *ON = 65536u * S;   /* at 48 kHz: 5.4 s, 1.4 s, 2.7 s, 1.4 s */
}
static size_t size(float rate, const agm_files *f)
{
  uint32_t N, KN, EN, ON; (void)f; lengths(rate, &N, &KN, &EN, &ON);
  return up64(sizeof(pn)) + ((size_t)2 * N + N / SUB + (size_t)4 * KN + (size_t)2 * EN + (size_t)2 * ON) * sizeof(float);
}
static void home(pn *p)                                    /* as it was opened: what is kept of the knobs and the clock stays */
{
  memset(p->t, 0, sizeof p->t); memset(p->h, 0, sizeof p->h); memset(&p->c, 0, sizeof p->c); memset(&p->hp, 0, sizeof p->hp); memset(&p->k, 0, sizeof p->k);
  p->c.pad = -1; p->w = p->N; p->full = 0; p->gate = 1.0f; p->hold_at = 1e9f;
}
static int open(void *me, float rate, const agm_files *f)
{
  pn *p = me; float *m = (float *)((char *)me + up64(sizeof(pn))); (void)f;
  p->rate = rate; p->S = rate > 60000.0f ? 2 : 1; p->tempo = 120.0f;
  lengths(rate, &p->N, &p->KN, &p->EN, &p->ON);
  for (int c = 0; c < 2; c++) { p->ring[c] = m; m += p->N; }
  p->pk = m; m += p->N / SUB;
  for (int n = 0; n < 2; n++) for (int c = 0; c < 2; c++) { p->kb[n][c] = m; m += p->KN; }
  for (int c = 0; c < 2; c++) { p->eb[c] = m; m += p->EN; }
  for (int c = 0; c < 2; c++) { p->ob[c] = m; m += p->ON; }
  p->mix = 1.0f; p->row[R_MIX] = 1.0f; home(p);
  return 1;
}
static void say(void *me, const agm_event *e)
{
  static const float TOP[ROWS] = { 3, 15, 1, 1, 24, 1, 1, 1, 4, 1, 1, 1 };
  pn *p = me; touch *t;
  switch (e->what) {
  case AGM_NOTE_ON: finger(p, e->id, e->index); break;
  case AGM_NOTE_OFF: leave(p, e->id, e->v); break;
  case AGM_BEND: if ((t = find(p, e->id))) t->bend = e->v; break;
  case AGM_PRESS: if ((t = find(p, e->id))) t->press = clampf(e->v, 0.0f, 1.0f); break;
  case AGM_SLIDE: if ((t = find(p, e->id))) t->slide = clampf(e->v, -1.0f, 1.0f); break;
  case AGM_KNOB:
    if (e->index < 0 || e->index >= ROWS) break;
    p->row[e->index] = clampf(e->v, e->index == R_CLIMB ? -24.0f : 0.0f, TOP[e->index]);
    if (e->index == R_STAY && p->row[R_STAY] < 0.5f) all_off(p, 0);   /* (With the finger: what stayed goes) */
    break;
  case AGM_TEMPO: p->tempo = clampf(e->v, 40.0f, 300.0f); break;
  case AGM_BEAT: p->told = 1; p->said = e->v; break;
  case AGM_STOP: p->told = 0; all_off(p, 0); break;        /* (nothing stays on by itself while the song stands) */
  case AGM_QUIET:
    all_off(p, 1); cut(p, 0, 3.0f); give(p, 0, 3.0f); p->c.pad = -1; p->c.land = 0; p->thrown.left = 0; p->e.quiet = p->e.ring; p->ofull = 0;
    break;
  default: break;
  }
}
static void show(pn *p, const agm_io *io)
{
  int down[PADS] = { 0 };
  for (int i = 0; i < TOUCHES; i++) if (p->t[i].on) down[p->t[i].pad] |= p->t[i].fin ? 1 : 2;
  const float q = 1.0f - expf(-(float)io->frames / (0.03f * p->rate));
  for (int i = 0; i < PADS; i++) {
    const float to = down[i] & 1 ? 1.0f : down[i] ? 0.75f : 0.0f;
    p->glow[i] = to > p->glow[i] ? to : p->glow[i] + (to - p->glow[i]) * q;
  }
  p->pulse += (0.0f - p->pulse) * q;
  const int at = (int)(p->show * (COLS / 4.0)) & (COLS - 1); float top = 0;
  for (int j = 0; j < io->frames; j++) { float v = fabsf(io->out[0][j]) + fabsf(io->out[1][j]); if (v > top) top = v; }
  if (at != p->col_at) { p->col_at = at; p->col[at] = 0; }
  top = sqrtf(top * 0.5f); if (top > 1.0f) top = 1.0f; if (top > p->col[at]) p->col[at] = top;
  if (io->control) {
    float a = 0; for (int i = 0; i < TOUCHES; i++) if (p->t[i].on) { float v = 0.25f + 0.75f * lean_of(p, &p->t[i]); if (v > a) a = v; }
    io->control[0] = clampf(p->pulse, 0.0f, 1.0f); io->control[1] = clampf(a, 0.0f, 1.0f);
  }
  if (io->view) {
    for (int i = 0; i < PADS; i++) io->view[i] = clampf(p->glow[i], 0.0f, 1.0f);
    for (int i = 0; i < COLS; i++) io->view[16 + i] = p->col[i];
    io->view[80] = clampf((float)(p->show * 0.25), 0.0f, 1.0f); io->view[81] = clampf(p->pulse, 0.0f, 1.0f);
  }
  if (io->light) {
    for (int i = 0; i < AGM_SQUARES; i++) io->light[i] = 0;
    for (int i = 0; i < PADS; i++) { float v = p->glow[i]; if (i == p->c.pad) v = 0.6f + 0.4f * p->pulse; io->light[(4 - i / 4) * 5 + i % 4] = clampf(v < 0.12f ? 0.12f : v, 0.0f, 1.0f); }
    io->light[24 - 5 * (int)p->row[R_STAY]] = 0.8f;        /* how the pads let go: the column at the right, from the bottom */
  }
}
static void render(void *me, const agm_io *io)
{
  pn *p = me;
  const double per = (double)p->tempo / (60.0 * (double)p->rate);
  p->run = p->told; p->told = 0;
  if (p->run) {                                            /* its own count, held to the song's: what is said is a float, and a line must not
                                                              be met twice for that */
    const double off = (double)p->said - p->pos, frames = off / per;
    if (!p->was_run || fabs(frames) > 64.0) p->pos = p->said;
    else if (fabs(frames) > 6.0) p->pos += off * 0.05;
    p->show = p->pos - 4.0 * floor(p->pos * 0.25);
  } else p->show = fmod(p->show + per * io->frames, 4.0);
  p->was_run = p->run;
  for (int k = 0; k < io->frames; k += SUB) sub32(p, io->in[0] + k, io->in[1] + k, io->out[0] + k, io->out[1] + k);
  show(p, io);
}

AGM_EXPORT(atelier_eff_punch) = { sizeof(agm_module), AGM_ABI, "atelier.eff.punch", size, open, 0, say, render, 0, 0, 0 };
