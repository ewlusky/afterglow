/* GlowCore – the chord pad (include/glow_quads.h).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky). */
#include "glow_engine.h"
#include "ag_grid.h"
#include "ag_play.h"
#include "include/glow_quads.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Lengths are a Lightpad's: 2000 across its 94 mm, so 100 is 4.7 mm. */
#define Q_SIDE 800                       /* a quadrant's side: two lights of five */
#define Q_MID 1000
#define Q_PUSH 130                       /* a finger pushed this far from where it landed has a direction, */
#define Q_REST 85                        /* and back within this it has none */
#define Q_LAND 260                       /* it counts as landed at least this far from the quadrant's edges */
#define Q_TURN_MS 40                     /* another direction counts when the finger stayed there so long: a sweep from sus4
                                            round to a seventh does not flash what lies between */
#define Q_LIFT_MS 60                     /* a soft pad loses a finger that eases off for a moment: it is gone after this */
#define Q_SAME 160                       /* and one that lands this near within that time is the same one */
#define Q_WIDER 8.0                      /* degrees a direction reaches past its own eighth, once it is taken */
#define Q_STICK 30                       /* a shape's step reaches this far into the next */
#define Q_FINGERS 16
#define Q_STRUM_MS 15                    /* at most this long from a string to the next in one report */

typedef struct { int on, who, quad; int x0, y0, x, y; uint32_t t; } qfinger;
struct glow_quads {
  glow *g;
  int track, slot;
  int colour, turn, wide, hold, sent;    /* sent: the style the player has, -1 not told */
  int want; uint32_t want_t;             /* the direction the finger is in now, and since when */
  int lifted; uint32_t lift_t; int lx0, ly0, lx, ly;   /* COLOUR's finger has just left: from where, and where it was */
  int fx_on, fx_x, fx_y, string, plucks; uint32_t pluck_t;
  uint32_t ms; int rev;
  qfinger f[Q_FINGERS];
};

static int lim(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void say(glow_quads *q, int ev, int a, int b) { glow_post(q->g, GLOW_PORT_SCREEN, 0, ev, a, b); }

static void send_style(glow_quads *q)
{
  const int up = q->turn, turn = up > 0 ? 2 * up - 1 : -2 * up;   /* (ag_play.h: 1 up, 2 down, 3 up ..) */
  const int style = AGQ_STYLE(q->colour, turn, q->wide);
  if (style == q->sent) return;
  q->sent = style; q->rev++;
  say(q, PE_STYLE, q->track, style);
}
static qfinger *in_quad(glow_quads *q, int quad)     /* the finger that has the quadrant (the first that came) */
{
  qfinger *f = 0;
  for (int i = 0; i < Q_FINGERS; i++) if (q->f[i].on && q->f[i].quad == quad && (!f || (int32_t)(q->f[i].t - f->t) < 0)) f = &q->f[i];
  return f;
}
static qfinger *of(glow_quads *q, int who) { for (int i = 0; i < Q_FINGERS; i++) if (q->f[i].on && q->f[i].who == who) return &q->f[i]; return 0; }

/* ---- COLOUR ---------------------------------------------------------------------------------------------------------- */
static int direction(int dx, int dy, int now)        /* 0 none, 1 up, then clockwise; now: the one it has */
{
  const double r = sqrt((double)dx * dx + (double)dy * dy);
  if (r < (now ? Q_REST : Q_PUSH)) return 0;
  double a = atan2((double)dx, (double)-dy) * (180.0 / 3.14159265358979); /* 0 up, 90 right */
  if (a < 0) a += 360.0;
  if (now) {
    double off = fabs(a - 45.0 * (now - 1));
    if (off > 180.0) off = 360.0 - off;
    if (off <= 22.5 + Q_WIDER) return now;
  }
  return (int)((a + 22.5) / 45.0) % 8 + 1;
}
static void colour_is(glow_quads *q, int c) { if (c != q->colour) { q->colour = c; q->rev++; } send_style(q); }
static void colour_at(glow_quads *q, const qfinger *f, uint32_t ms)
{
  const int d = direction(f->x - f->x0, f->y - f->y0, q->colour);
  if (d != q->want) { q->want = d; q->want_t = ms; }
  if (d == q->colour) return;
  if (!d || !q->colour || ms - q->want_t >= Q_TURN_MS) colour_is(q, d);   /* (from none, or to none: at once) */
}
static void colour_gone(glow_quads *q) { q->lifted = 0; q->want = 0; colour_is(q, 0); }

/* ---- SHAPE ----------------------------------------------------------------------------------------------------------- */
static int step_of(int v, int n, int now)            /* v in 0..Q_SIDE as one of n steps; now: the step it is on */
{
  const int size = Q_SIDE / n;
  if (now >= 0 && now < n && v >= now * size - Q_STICK && v < (now + 1) * size + Q_STICK) return now;
  return lim(v / size, 0, n - 1);
}
static void shape_at(glow_quads *q, const qfinger *f, int landed)
{
  const int x = lim(f->x - (2000 - Q_SIDE), 0, Q_SIDE), y = lim(f->y, 0, Q_SIDE);
  q->turn = 3 - step_of(y, 7, landed ? -1 : 3 - q->turn);
  q->wide = step_of(x, 3, landed ? -1 : q->wide);
  send_style(q);
}

/* ---- STRUM ----------------------------------------------------------------------------------------------------------- */
static int string_at(int x) { return lim(x * GLOW_QUADS_STRINGS / Q_SIDE, 0, GLOW_QUADS_STRINGS - 1); }
static void pluck(glow_quads *q, const qfinger *f, int s, int hard, uint32_t ms)
{
  say(q, PE_PLUCK, (int)(f - q->f) | q->track << 4, s | lim(hard, 1, 255) << 7);
  q->string = s; q->plucks++; q->pluck_t = ms; q->rev++;
}
static void strum_to(glow_quads *q, qfinger *f, int x, int z, uint32_t ms)
{
  int a = string_at(f->x), b = string_at(x), n = a > b ? a - b : b - a;
  if (n) {
    const int dt = ms - f->t ? lim((int)(ms - f->t), 1, 200) : 1, far = abs(x - f->x);
    const int hard = 70 + lim(far * 18 / dt, 0, 110) + z * 75 / 1000;     /* (a quick hand plays louder than a slow one) */
    say(q, PE_SCR_GAP, (int)(f - q->f), lim(dt / n, 2, Q_STRUM_MS));
    while (a != b) { a += b > a ? 1 : -1; pluck(q, f, a, hard, ms); }
  }
}

/* ---- EFFECT ---------------------------------------------------------------------------------------------------------- */
static void fx_at(glow_quads *q, const qfinger *f)
{
  q->fx_x = lim((f->x - (2000 - Q_SIDE)) * 1000 / Q_SIDE, 0, 1000);
  q->fx_y = lim(1000 - (f->y - (2000 - Q_SIDE)) * 1000 / Q_SIDE, 0, 1000);
  glow_set(q->g, GS_FX_X, q->slot, (float)q->fx_x * 0.001f);
  glow_set(q->g, GS_FX_Y, q->slot, (float)q->fx_y * 0.001f);
  q->rev++;
}
static void fx_is(glow_quads *q, int on) { if (on != q->fx_on) { q->fx_on = on; q->rev++; say(q, PE_FX, q->slot, on); } }

/* ---- fingers --------------------------------------------------------------------------------------------------------- */
static int quad_at(int x, int y)
{
  if (x >= Q_SIDE && x <= 2000 - Q_SIDE && y >= Q_SIDE && y <= 2000 - Q_SIDE) return GLOW_QUAD_HOLD;
  return (x >= Q_MID) + 2 * (y >= Q_MID);            /* (between two quadrants: the nearer) */
}
static void hold_is(glow_quads *q, int on) { if (on != q->hold) { q->hold = on; q->rev++; say(q, PE_RING, q->track, on); } }
static void up(glow_quads *q, qfinger *f, int z, uint32_t ms)
{
  const int first = in_quad(q, f->quad) == f;
  f->on = 0; q->rev++;
  if (f->quad == GLOW_QUAD_STRUM) say(q, PE_SCR_OFF, (int)(f - q->f), lim(z * 255 / 1000, 0, 255));
  else if (f->quad == GLOW_QUAD_COLOUR && first) { q->lifted = 1; q->lift_t = ms; q->lx0 = f->x0; q->ly0 = f->y0; q->lx = f->x; q->ly = f->y; }
  else if (f->quad == GLOW_QUAD_FX && first && !in_quad(q, GLOW_QUAD_FX)) fx_is(q, 0);
}
static void down(glow_quads *q, int who, int x, int y, int z, uint32_t ms)
{
  qfinger *f = 0;
  for (int i = 0; i < Q_FINGERS && !f; i++) if (!q->f[i].on) f = &q->f[i];
  if (!f) return;
  const int quad = quad_at(x, y), free_ = !in_quad(q, quad);
  f->on = 1; f->who = who; f->quad = quad; f->x = f->x0 = x; f->y = f->y0 = y; f->t = ms; q->rev++;
  switch (quad) {
  case GLOW_QUAD_COLOUR:
    if (!free_) break;
    if (q->lifted && abs(x - q->lx) <= Q_SAME && abs(y - q->ly) <= Q_SAME) { f->x0 = q->lx0; f->y0 = q->ly0; }   /* (it never left) */
    else { f->x0 = lim(x, Q_LAND, Q_SIDE - Q_LAND); f->y0 = lim(y, Q_LAND, Q_SIDE - Q_LAND); if (q->lifted) { q->colour = 0; q->want = 0; } }
    q->lifted = 0;
    colour_at(q, f, ms);
    send_style(q);
    break;
  case GLOW_QUAD_SHAPE: if (free_) shape_at(q, f, 1); break;
  case GLOW_QUAD_STRUM: pluck(q, f, string_at(x), 70 + z * 185 / 1000, ms); break;
  case GLOW_QUAD_FX: if (free_) { fx_at(q, f); fx_is(q, 1); } break;
  default: if (free_) hold_is(q, !q->hold); break;
  }
}
void glow_quads_touch(glow_quads *q, int finger, int what, int x, int y, int z, uint32_t ms)
{
  qfinger *f = of(q, finger);
  x = lim(x, 0, 2000); y = lim(y, 0, 2000); z = lim(z, 0, 1000);
  q->ms = ms;
  if (what == GLOW_QUADS_DOWN) {
    if (f) up(q, f, 0, ms);
    down(q, finger, x, y, z, ms);
    return;
  }
  if (!f) return;
  if (what == GLOW_QUADS_UP) { up(q, f, z, ms); return; }
  const int first = in_quad(q, f->quad) == f;
  if (f->quad == GLOW_QUAD_STRUM) { strum_to(q, f, x, z, ms); f->t = ms; }
  f->x = x; f->y = y;
  if (!first) return;
  if (f->quad == GLOW_QUAD_COLOUR) colour_at(q, f, ms);
  else if (f->quad == GLOW_QUAD_SHAPE) shape_at(q, f, 0);
  else if (f->quad == GLOW_QUAD_FX) fx_at(q, f);
}
void glow_quads_tick(glow_quads *q, uint32_t ms)
{
  q->ms = ms;
  if (q->lifted && ms - q->lift_t >= Q_LIFT_MS) colour_gone(q);
  const qfinger *f = in_quad(q, GLOW_QUAD_COLOUR);
  if (f && !q->lifted) colour_at(q, f, ms);
}
void glow_quads_let_go(glow_quads *q)
{
  for (int i = 0; i < Q_FINGERS; i++) if (q->f[i].on) up(q, &q->f[i], 500, q->ms);
  colour_gone(q);
  fx_is(q, 0);
}

/* ---- its settings ---------------------------------------------------------------------------------------------------- */
glow_quads *glow_quads_new(glow *g, int track, int slot)
{
  glow_quads *q = (glow_quads *)calloc(1, sizeof *q);
  if (!q) return 0;
  q->g = g; q->track = track & 3; q->slot = lim(slot, 0, AG_FX_SLOTS - 1); q->string = -1;
  return q;
}
void glow_quads_free(glow_quads *q)
{
  if (!q) return;
  glow_quads_let_go(q);
  q->turn = q->wide = 0; send_style(q); hold_is(q, 0);
  free(q);
}
void glow_quads_set(glow_quads *q, int what, int v)
{
  switch (what) {
  case GLOW_QUADS_TRACK:
    if (v < 0 || v > 3 || v == q->track) return;
    glow_quads_let_go(q);
    say(q, PE_STYLE, q->track, 0);
    if (q->hold) { say(q, PE_RING, q->track, 0); say(q, PE_RING, v, 1); }
    q->track = v; q->sent = 0; q->rev++;
    send_style(q);
    break;
  case GLOW_QUADS_SLOT: if (v >= 0 && v < AG_FX_SLOTS && v != q->slot) {
    const qfinger *f = in_quad(q, GLOW_QUAD_FX);
    fx_is(q, 0); q->slot = v; q->rev++;
    if (f) { fx_at(q, f); fx_is(q, 1); }             /* (a finger that is there has the new one) */
  } break;
  case GLOW_QUADS_TURN: q->turn = lim(v, -3, 3); send_style(q); break;
  case GLOW_QUADS_WIDE: q->wide = lim(v, 0, 2); send_style(q); break;
  case GLOW_QUADS_HOLD: hold_is(q, v != 0); break;
  }
}
int glow_quads_get(const glow_quads *q, int what)
{
  int n = 0;
  switch (what) {
  case GLOW_QUADS_TRACK: return q->track;
  case GLOW_QUADS_SLOT: return q->slot;
  case GLOW_QUADS_COLOUR: return q->colour;
  case GLOW_QUADS_TURN: return q->turn;
  case GLOW_QUADS_WIDE: return q->wide;
  case GLOW_QUADS_HOLD: return q->hold;
  case GLOW_QUADS_FX_ON: return q->fx_on;
  case GLOW_QUADS_FX_X: return q->fx_x;
  case GLOW_QUADS_FX_Y: return q->fx_y;
  case GLOW_QUADS_STRING: return q->string;
  case GLOW_QUADS_PLUCKS: return q->plucks;
  case GLOW_QUADS_FINGERS: for (int i = 0; i < Q_FINGERS; i++) if (q->f[i].on) n |= 1 << q->f[i].quad; return n;
  case GLOW_QUADS_REV: return q->rev;
  }
  return 0;
}

/* ---- its lights ------------------------------------------------------------------------------------------------------ */
static uint32_t dim(uint32_t c, int pc)
{
  uint32_t o = 0;
  for (int sh = 0; sh <= 16; sh += 8) o |= (uint32_t)((int)((c >> sh) & 255u) * pc / 100) << sh;
  return o;
}
void glow_quads_lights(const glow_quads *q, uint32_t ms, uint32_t w[25])
{
  /* the lights of a direction: bit 0 top left, 1 top right, 2 bottom left, 3 bottom right */
  static const uint8_t WAY[9] = { 0, 3, 2, 10, 8, 12, 4, 5, 1 };
  const glow_engine *e = glow_ui_(q->g);
  const uint32_t warm = 0xFFA94D, blue = 0x4D9DFF, green = 0x5CE08A;
  const uint32_t fx = e->names.g_fx_col((int)e->g_get(GS_FX_KIND, q->slot), 0) & 0xFFFFFFu;
  const int fingers = glow_quads_get(q, GLOW_QUADS_FINGERS);
  for (int i = 0; i < 25; i++) w[i] = AGRID_LOOK(AGRID_DARK);
  for (int i = 0; i < 4; i++) {
    const int c = i & 1, r = i >> 1;
    const int turned = q->turn > 0 ? r == 0 : q->turn < 0 ? r == 1 : 1, opened = q->wide == 0 ? c == 0 : q->wide == 2 ? c == 1 : 1;
    const int rung = q->plucks && ms - q->pluck_t < 140 && (q->string >= GLOW_QUADS_STRINGS / 2) == c;
    const int here = q->fx_on && (q->fx_x >= 500) == c && (q->fx_y >= 500) == (r == 0);
    w[r * 5 + c] = !q->colour ? AGRID_LOOK(AGRID_GRADIENT) | dim(warm, 55)
                 : WAY[q->colour] >> i & 1 ? AGRID_LOOK(AGRID_SOLID) | 0xFFFFFFu : AGRID_LOOK(AGRID_GRADIENT) | dim(warm, 25);
    w[r * 5 + 3 + c] = AGRID_LOOK(turned && opened ? AGRID_SOLID : AGRID_GRADIENT) | dim(blue, turned && opened ? (fingers >> GLOW_QUAD_SHAPE & 1 ? 100 : 75) : 25);
    w[(3 + r) * 5 + c] = rung ? AGRID_LOOK(AGRID_SOLID) | 0xFFFFFFu : AGRID_LOOK(AGRID_GRADIENT) | dim(green, 55);
    w[(3 + r) * 5 + 3 + c] = here ? AGRID_LOOK(AGRID_SOLID) | 0xFFFFFFu : AGRID_LOOK(AGRID_GRADIENT) | dim(fx, q->fx_on ? 80 : 50);
  }
  w[12] = q->hold ? AGRID_LOOK(AGRID_PULSE) | 0xFFFFFFu : AGRID_LOOK(AGRID_OUTLINE) | 0x9C93A8u;
}
