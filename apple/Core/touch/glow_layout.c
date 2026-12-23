/* glow_layout.c - a touch layout for every sound: fingers in, notes, control values and a picture out (layouts.md).
 * Drafted by another AI model against test/layout_check.c, read line by line and held against a second version before it came in.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "include/glow_layout.h"
#include <math.h>
#include <string.h>

/* per-finger state kept in glow_lay_finger.reserve[] */
enum { R_LEADER = 0, R_ZIDX = 1 };

#define SAME_EPS 0.0001

static double clampd(double v, double lo, double hi)
{ return v < lo ? lo : v > hi ? hi : v; }

/* where a control stands; a zone that names one there is not stands at 0 */
static double stands(const glow_lay *l, int ctl)
{ return ctl >= 0 && ctl < GLOW_LAY_CONTROLS ? (double)l->value[ctl] : 0; }

static uint32_t part_colour(uint32_t c, int n, int m)
{
  int r = (int)(((c >> 16) & 255u) * (uint32_t)n / (uint32_t)m);
  int g = (int)(((c >> 8) & 255u) * (uint32_t)n / (uint32_t)m);
  int b = (int)((c & 255u) * (uint32_t)n / (uint32_t)m);
  return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static uint32_t mix_colours(uint32_t a, uint32_t b, int S, int k)
{
  int ar = (int)((a >> 16) & 255u), ag = (int)((a >> 8) & 255u), ab = (int)(a & 255u);
  int br = (int)((b >> 16) & 255u), bg = (int)((b >> 8) & 255u), bb = (int)(b & 255u);
  int r = (ar * (S - k) + br * k + S / 2) / S;
  int g = (ag * (S - k) + bg * k + S / 2) / S;
  int bl = (ab * (S - k) + bb * k + S / 2) / S;
  return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)bl;
}

static int eff_steps(const glow_lay_key *k)
{
  int S = k->steps;
  if (S <= 0) S = 12;
  if (S > 32) S = 32;
  return S;
}

static uint32_t eff_scale(const glow_lay_key *k, int S)
{
  uint32_t mask = (S >= 32) ? 0xFFFFFFFFu : ((1u << S) - 1u);
  uint32_t sc = k->scale & mask;
  return sc ? sc : mask;
}

static int scale_list(const glow_lay_key *k, int *out, int *S_out)
{
  int S = eff_steps(k);
  uint32_t sc = eff_scale(k, S);
  int N = 0, i;
  for (i = 0; i < S; i++) if ((sc >> i) & 1u) out[N++] = i;
  *S_out = S;
  return N;
}

/* note of pad (c, r), c may be -1 or cols for a smooth glide; -1 if no note */
static int grid_note(const glow_zone *z, const glow_lay_key *k, int c, int r)
{
  int S = eff_steps(k), note;
  if (!z->degrees) {
    int R = z->row_step ? (int)z->row_step : S;
    note = k->home + (int)z->base + c + r * R;
  } else {
    int s[32], N, R, d, q, m;
    N = scale_list(k, s, &S);
    R = z->row_step ? (int)z->row_step : N;
    d = c + r * R;
    q = d / N;
    m = d % N;
    if (m < 0) { m += N; q -= 1; }
    note = k->home + (int)z->base + S * q + s[m];
  }
  return (note < 0 || note > 127) ? -1 : note;
}

static double note_pitch(const glow_lay_key *k, int note)
{ return k->tuning ? (double)k->tuning[note] : (double)note; }

static int grid_col(const glow_zone *z, double x)
{
  double lo, X;
  int c;
  if (z->cols == 0 || z->w == 0) return 0;
  lo = (double)z->x;
  X = clampd(x, lo, lo + (double)z->w);
  c = (int)floor((X - lo) * (double)z->cols / (double)z->w);
  if (c < 0) c = 0;
  if (c >= z->cols) c = (int)z->cols - 1;
  return c;
}

static int grid_row(const glow_zone *z, double y)
{
  int r;
  double top;
  if (z->rows == 0 || z->h == 0) return 0;
  top = (double)z->y + (double)z->h;
  r = (int)floor((top - y) * (double)z->rows / (double)z->h);
  if (r < 0) r = 0;
  if (r >= z->rows) r = (int)z->rows - 1;
  return r;
}

typedef struct { glow_lay_event *out; int cap, n; } evbuf;

static void emit(evbuf *b, uint8_t what, int id, int note, int control,
                 int tag, double v, double pitch)
{
  glow_lay_event *e;
  if (b->n >= b->cap) return;
  e = &b->out[b->n++];
  e->what = what;
  e->id = (uint8_t)id;
  e->note = (uint8_t)note;
  e->control = (uint8_t)control;
  e->tag = tag;
  e->v = (float)v;
  e->pitch = (float)pitch;
}

static void set_value(glow_lay *l, int ctl, double nv, int id, int tag, evbuf *b)
{
  double old;
  if (ctl < 0 || ctl >= GLOW_LAY_CONTROLS) return;
  nv = clampd(nv, 0, 1);
  old = (double)l->value[ctl];
  if (fabs(nv - old) < SAME_EPS) return;
  l->value[ctl] = (float)nv;
  emit(b, GLOW_E_CONTROL, id, 0, ctl, tag, nv, 0);
}

static void set_finger_value(glow_lay_finger *f, int id, int idx, int ctl,
                             double nv, evbuf *b)
{
  double old;
  nv = clampd(nv, 0, 1);
  old = (double)f->val[idx];
  if (fabs(nv - old) < SAME_EPS) return;
  f->val[idx] = (float)nv;
  emit(b, GLOW_E_CONTROL, id, 0, ctl, f->key.tag, nv, 0);
}

static int is_leader(const glow_lay_finger *f)
{ return f->reserve[R_LEADER] != 0.0f; }

static int strip_is_up(const glow_zone *z)
{ return z->w < z->h; }

static double strip_place(const glow_zone *z, double x, double y)
{
  double L, p, den;
  if (z->w >= z->h) { L = z->w; p = x - (double)z->x; }
  else { L = z->h; p = (double)z->y + (double)z->h - y; }
  den = L - 1.2;
  if (den <= 0) return 0;
  return clampd((p - 0.6) / den, 0, 1);
}

static double xy_place_x(const glow_zone *z, double x)
{
  double den = (double)z->w - 1.2;
  if (den <= 0) return 0;
  return clampd(((x - (double)z->x) - 0.6) / den, 0, 1);
}

static double xy_place_y(const glow_zone *z, double y)
{
  double den = (double)z->h - 1.2;
  if (den <= 0) return 0;
  return clampd((((double)z->y + (double)z->h - y) - 0.6) / den, 0, 1);
}

static double smooth_bend(const glow_lay_finger *f, double new_x)
{
  const glow_zone *z = &f->zone;
  const glow_lay_key *k = &f->key;
  double lo = (double)z->x, hi = lo + (double)z->w;
  double u, u0;
  double A = 0, B = 1, PA = 0, PB = 0, ff, s, g, pitch, own;
  int cols = z->cols, row = f->row, land = f->col;
  int ca = -1, cb = 0, c, na, nb, hasA, hasB;

  u = (clampd(new_x, lo, hi) - lo) * (double)cols / (double)z->w;
  u0 = (clampd((double)f->x0, lo, hi) - lo) * (double)cols / (double)z->w;

  for (c = -1; c < cols; c++) {
    double c0 = (c == land) ? u0 : (double)c + 0.5;
    double c1 = ((c + 1) == land) ? u0 : (double)(c + 1) + 0.5;
    if (u <= c1 || c == cols - 1) { A = c0; B = c1; ca = c; cb = c + 1; break; }
  }

  na = grid_note(z, k, ca, row);
  nb = grid_note(z, k, cb, row);
  hasA = (na >= 0);
  hasB = (nb >= 0);
  if (hasA) PA = note_pitch(k, na);
  if (hasB) PB = note_pitch(k, nb);
  if (hasA && !hasB) PB = PA;
  else if (!hasA && hasB) PA = PB;
  else if (!hasA && !hasB) { PA = PB = note_pitch(k, f->note); }

  ff = (u - A) / (B - A);
  ff = clampd(ff, 0, 1);
  s = 1.0 - (double)z->soft;
  if (ff <= 0.25) g = s * ff;
  else if (ff >= 0.75) g = 1.0 - s * (1.0 - ff);
  else g = s / 4.0 + (2.0 - s) * (ff - 0.25);
  pitch = PA + (PB - PA) * g;
  own = note_pitch(k, f->note);
  return pitch - own;
}

static void emit_slide_press(glow_lay_finger *f, int id, double y, double z,
                             evbuf *b)
{
  double slide;
  if (!f->sounding) return;
  slide = clampd(0.5 + ((double)f->y0 - y) / 6.0, 0, 1);
  if (fabs(slide - (double)f->slide) >= SAME_EPS) {
    f->slide = (float)slide;
    emit(b, GLOW_E_SLIDE, id, f->note, 0, f->key.tag, slide, 0);
  }
  if (fabs(z - (double)f->press) >= SAME_EPS) {
    f->press = (float)z;
    emit(b, GLOW_E_PRESS, id, f->note, 0, f->key.tag, z, 0);
  }
}

static void up_finger(glow_lay *l, int id, double z, evbuf *b)
{
  glow_lay_finger *f = &l->f[id];
  int cur;
  if (!f->down) return;
  if (!f->live) {
    f->down = 0;
    f->sounding = 0;
    return;
  }
  cur = (f->age == l->age);

  if (f->zone.kind == GLOW_Z_GRID) {
    if (f->sounding)
      emit(b, GLOW_E_OFF, id, f->note, 0, f->key.tag, z, 0);
    f->sounding = 0;
  } else if (f->zone.kind == GLOW_Z_STRIP || f->zone.kind == GLOW_Z_XY) {
    if (is_leader(f)) {
      int zi = (int)f->reserve[R_ZIDX];
      int is_xy = (f->zone.kind == GLOW_Z_XY);
      if (cur && zi >= 0 && zi < GLOW_LAY_ZONES && l->lead[zi] == id)
        l->lead[zi] = -1;
      if (f->zone.spring) {
        double rest = (double)f->zone.rest;
        if (cur) {
          set_value(l, f->zone.control, rest, id, f->key.tag, b);
          if (is_xy)
            set_value(l, f->zone.control2, rest, id, f->key.tag, b);
        } else {
          set_finger_value(f, id, 0, f->zone.control, rest, b);
          if (is_xy)
            set_finger_value(f, id, 1, f->zone.control2, rest, b);
        }
      }
    }
  } else if (f->zone.kind == GLOW_Z_BUTTON) {
    if (!f->zone.latch) {
      if (cur) {
        int others = 0, j, zi = (int)f->reserve[R_ZIDX];
        for (j = 0; j < GLOW_LAY_FINGERS; j++) {
          glow_lay_finger *o = &l->f[j];
          if (j == id) continue;
          if (o->down && o->live && o->age == l->age &&
              o->zone.kind == GLOW_Z_BUTTON && !o->zone.latch &&
              (int)o->reserve[R_ZIDX] == zi) { others = 1; break; }
        }
        if (!others)
          set_value(l, f->zone.control, 0, id, f->key.tag, b);
      } else {
        emit(b, GLOW_E_CONTROL, id, 0, f->zone.control, f->key.tag, 0, 0);
      }
    }
  }
  f->down = 0;
  f->live = 0;
  f->sounding = 0;
  f->reserve[R_LEADER] = 0;
}

static void down_finger(glow_lay *l, int id, double x, double y, double z,
                        evbuf *b)
{
  glow_lay_finger *f = &l->f[id];
  int zi = -1, i;
  const glow_zone *z0;

  f->down = 1;
  f->live = 0;
  f->sounding = 0;
  f->note = 0;
  f->age = l->age;
  f->row = 0;
  f->col = 0;
  f->x0 = f->x = (float)x;
  f->y0 = f->y = (float)y;
  f->bend = 0;
  f->slide = 0.5f;
  f->press = 0;
  f->val[0] = f->val[1] = 0;
  for (i = 0; i < 8; i++) f->reserve[i] = 0;
  memset(&f->zone, 0, sizeof f->zone);
  memset(&f->key, 0, sizeof f->key);

  for (i = 0; i < GLOW_LAY_ZONES; i++) {
    const glow_zone *g = &l->lay.zone[i];
    if (g->kind == GLOW_Z_NONE) continue;
    if (x >= (double)g->x && x < (double)g->x + (double)g->w &&
        y >= (double)g->y && y < (double)g->y + (double)g->h) {
      zi = i;
      break;
    }
  }
  if (zi < 0) return;

  f->zone = l->lay.zone[zi];
  f->key = l->key;
  f->reserve[R_ZIDX] = (float)zi;
  z0 = &f->zone;

  if (z0->kind == GLOW_Z_GRID) {
    int r, c, note;
    if (z0->cols == 0 || z0->rows == 0 || z0->w == 0 || z0->h == 0) return;
    c = grid_col(z0, x);
    r = grid_row(z0, y);
    f->row = r;
    f->col = c;
    note = grid_note(z0, &f->key, c, r);
    if (note < 0) return;
    f->live = 1;
    f->sounding = 1;
    f->note = (uint8_t)note;
    f->bend = 0;
    f->slide = 0.5f;
    f->press = 0;
    emit(b, GLOW_E_ON, id, note, 0, f->key.tag,
         z < 0.01 ? 0.01 : z, note_pitch(&f->key, note));
  } else if (z0->kind == GLOW_Z_STRIP || z0->kind == GLOW_Z_XY) {
    int old;
    f->live = 1;
    old = l->lead[zi];
    if (old >= 0 && old < GLOW_LAY_FINGERS)
      l->f[old].reserve[R_LEADER] = 0;
    l->lead[zi] = id;
    f->reserve[R_LEADER] = 1;
    if (!z0->grab) {
      if (z0->kind == GLOW_Z_STRIP) {
        set_value(l, z0->control, strip_place(z0, x, y), id, f->key.tag, b);
      } else {
        set_value(l, z0->control, xy_place_x(z0, x), id, f->key.tag, b);
        set_value(l, z0->control2, xy_place_y(z0, y), id, f->key.tag, b);
      }
    }
  } else if (z0->kind == GLOW_Z_BUTTON) {
    f->live = 1;
    if (z0->latch) {
      double target = stands(l, z0->control) > 0.5 ? 0.0 : 1.0;
      set_value(l, z0->control, target, id, f->key.tag, b);
    } else {
      set_value(l, z0->control, 1.0, id, f->key.tag, b);
    }
  }
}

static void move_finger(glow_lay *l, int id, double x, double y, double z,
                        evbuf *b)
{
  glow_lay_finger *f = &l->f[id];
  const glow_zone *z0 = &f->zone;
  double oldx, oldy;

  if (!f->live) return;
  oldx = (double)f->x;
  oldy = (double)f->y;
  f->x = (float)x;
  f->y = (float)y;

  if (z0->kind == GLOW_Z_GRID) {
    if (z0->glide == GLOW_G_SMOOTH) {
      double bend;
      if (!f->sounding) return;
      bend = smooth_bend(f, x);
      if (fabs(bend - (double)f->bend) >= SAME_EPS) {
        f->bend = (float)bend;
        emit(b, GLOW_E_BEND, id, f->note, 0, f->key.tag, bend, 0);
      }
      emit_slide_press(f, id, y, z, b);
    } else if (z0->glide == GLOW_G_STEP) {
      int target, cur;
      if (z0->cols == 0) return;
      target = grid_col(z0, x);
      cur = f->col;
      if (target != cur) {
        int dir = target > cur ? 1 : -1;
        int c = cur;
        for (;;) {
          c += dir;
          if (f->sounding) {
            emit(b, GLOW_E_OFF, id, f->note, 0, f->key.tag, 0, 0);
            f->sounding = 0;
          }
          {
            int note = grid_note(z0, &f->key, c, f->row);
            if (note >= 0) {
              f->note = (uint8_t)note;
              f->sounding = 1;
              f->bend = 0;
              f->slide = 0.5f;
              f->press = 0;
              emit(b, GLOW_E_ON, id, note, 0, f->key.tag,
                   z < 0.1 ? 0.1 : z, note_pitch(&f->key, note));
            }
          }
          if (c == target) break;
        }
        f->col = target;
      }
      emit_slide_press(f, id, y, z, b);
    } else { /* GLOW_G_STILL */
      emit_slide_press(f, id, y, z, b);
    }
    return;
  }

  if (z0->kind == GLOW_Z_STRIP || z0->kind == GLOW_Z_XY) {
    int cur, is_xy = (z0->kind == GLOW_Z_XY);
    if (!is_leader(f)) return;
    cur = (f->age == l->age);
    if (!z0->grab) {
      if (!is_xy) {
        double p = strip_place(z0, x, y);
        if (cur) set_value(l, z0->control, p, id, f->key.tag, b);
        else set_finger_value(f, id, 0, z0->control, p, b);
      } else {
        double px = xy_place_x(z0, x), py = xy_place_y(z0, y);
        if (cur) {
          set_value(l, z0->control, px, id, f->key.tag, b);
          set_value(l, z0->control2, py, id, f->key.tag, b);
        } else {
          set_finger_value(f, id, 0, z0->control, px, b);
          set_finger_value(f, id, 1, z0->control2, py, b);
        }
      }
    } else {
      double dx = x - oldx, dy = oldy - y;
      if (!is_xy) {
        double L = strip_is_up(z0) ? (double)z0->h : (double)z0->w;
        double den = L - 1.2;
        double delta = den > 0 ? (strip_is_up(z0) ? dy : dx) / den : 0;
        double basev = cur ? stands(l, z0->control) : (double)f->val[0];
        double nv = clampd(basev + delta, 0, 1);
        if (cur) set_value(l, z0->control, nv, id, f->key.tag, b);
        else set_finger_value(f, id, 0, z0->control, nv, b);
      } else {
        double denx = (double)z0->w - 1.2, deny = (double)z0->h - 1.2;
        double d0 = denx > 0 ? dx / denx : 0;
        double d1 = deny > 0 ? dy / deny : 0;
        double b0 = cur ? stands(l, z0->control) : (double)f->val[0];
        double b1 = cur ? stands(l, z0->control2) : (double)f->val[1];
        double n0 = clampd(b0 + d0, 0, 1);
        double n1 = clampd(b1 + d1, 0, 1);
        if (cur) {
          set_value(l, z0->control, n0, id, f->key.tag, b);
          set_value(l, z0->control2, n1, id, f->key.tag, b);
        } else {
          set_finger_value(f, id, 0, z0->control, n0, b);
          set_finger_value(f, id, 1, z0->control2, n1, b);
        }
      }
    }
  }
  /* buttons do nothing on move */
}

void glow_lay_init(glow_lay *l)
{
  int i;
  memset(l, 0, sizeof *l);
  l->value[0] = 0.5f;
  l->value[1] = 0.5f;
  l->value[2] = 0.5f;
  l->value[3] = 0.0f;
  for (i = 0; i < GLOW_LAY_ZONES; i++) l->lead[i] = -1;
}

void glow_lay_set(glow_lay *l, const glow_layout *g, const glow_lay_key *k)
{
  uint32_t old_age = l->age;
  int i;

  if (l->any) {
    for (i = 0; i < GLOW_LAY_FINGERS; i++) {
      glow_lay_finger *f = &l->f[i];
      if (!f->down || !f->live || f->age != old_age) continue;
      if (is_leader(f) &&
          (f->zone.kind == GLOW_Z_STRIP || f->zone.kind == GLOW_Z_XY)) {
        f->val[0] = (float)stands(l, f->zone.control);
        if (f->zone.kind == GLOW_Z_XY) f->val[1] = (float)stands(l, f->zone.control2);
      }
    }
  }
  l->lay = *g;
  l->key = *k;
  l->any = 1;
  l->age = old_age + 1;
  for (i = 0; i < GLOW_LAY_ZONES; i++) l->lead[i] = -1;
}

int glow_lay_touch(glow_lay *l, int phase, int id, float x, float y, float z,
                   glow_lay_event *out, int cap)
{
  evbuf b;
  glow_lay_finger *f;
  double cx, cy, cz;

  if (!l || !l->any) return 0;
  if (id < 0 || id >= GLOW_LAY_FINGERS) return 0;
  if (phase != GLOW_T_DOWN && phase != GLOW_T_MOVE && phase != GLOW_T_UP)
    return 0;
  b.out = out;
  b.cap = cap < 0 ? 0 : cap;
  b.n = 0;
  f = &l->f[id];

  if (phase == GLOW_T_UP) {
    if (!f->down) return 0;
    cz = isfinite((double)z) ? clampd((double)z, 0, 1) : 0;
    up_finger(l, id, cz, &b);
    return b.n;
  }

  if (!isfinite((double)x) || !isfinite((double)y) || !isfinite((double)z))
    return 0;
  cx = clampd((double)x, 0, 14.999);
  cy = clampd((double)y, 0, 14.999);
  cz = clampd((double)z, 0, 1);

  if (phase == GLOW_T_DOWN) {
    if (f->down) up_finger(l, id, 0, &b);
    down_finger(l, id, cx, cy, cz, &b);
  } else {
    if (!f->down) return 0;
    if (!f->live) return 0;
    move_finger(l, id, cx, cy, cz, &b);
  }
  return b.n;
}

int glow_lay_quiet(glow_lay *l, glow_lay_event *out, int cap)
{
  evbuf b;
  int i;
  if (!l || !l->any) return 0;
  b.out = out;
  b.cap = cap < 0 ? 0 : cap;
  b.n = 0;
  for (i = 0; i < GLOW_LAY_FINGERS; i++)
    if (l->f[i].down) up_finger(l, i, 0, &b);
  for (i = 0; i < GLOW_LAY_FINGERS; i++) {
    l->f[i].down = 0;
    l->f[i].live = 0;
    l->f[i].sounding = 0;
    l->f[i].reserve[R_LEADER] = 0;
  }
  for (i = 0; i < GLOW_LAY_ZONES; i++) l->lead[i] = -1;
  return b.n;
}

void glow_lay_show(glow_lay *l, int control, float v)
{
  if (!l) return;
  if (control < 0 || control >= GLOW_LAY_CONTROLS) return;
  if (!isfinite((double)v)) return;
  l->value[control] = (float)clampd((double)v, 0, 1);
}

typedef struct { glow_lay_rect *out; int cap, n; } rectbuf;

static void put_rect(rectbuf *b, int x, int y, int w, int h, uint32_t rgb)
{
  glow_lay_rect *r;
  if (w <= 0 || h <= 0) return;
  if (b->n >= b->cap) return;
  r = &b->out[b->n++];
  r->x = (uint8_t)x;
  r->y = (uint8_t)y;
  r->w = (uint8_t)w;
  r->h = (uint8_t)h;
  r->rgb = rgb;
}

static uint32_t pad_base_colour(const glow_lay_key *k, int note)
{
  int S, kk, diff;
  uint32_t sc;
  if (k->drums) {
    unsigned idx = (unsigned)(note - k->home) & 15u;
    return k->drums[idx];
  }
  S = eff_steps(k);
  diff = note - k->home;
  kk = diff % S;
  if (kk < 0) kk += S;
  if (kk == 0) return 0xFFFFFFu;
  sc = eff_scale(k, S);
  if (((sc >> kk) & 1u) == 0) return 0x373744u;
  return mix_colours(k->col[0], k->col[1], S, kk);
}

static int pad_lit(const glow_lay *l, int note)
{
  int j;
  for (j = 0; j < GLOW_LAY_FINGERS; j++) {
    const glow_lay_finger *f = &l->f[j];
    if (f->down && f->live && f->sounding && f->age == l->age &&
        f->note == note) return 1;
  }
  return 0;
}

static void draw_grid(const glow_lay *l, const glow_zone *z, rectbuf *b)
{
  int r, c;
  if (z->cols == 0 || z->rows == 0 || z->w == 0 || z->h == 0) return;
  for (r = 0; r < z->rows; r++) {
    int e0 = (2 * r * (int)z->h + z->rows) / (2 * (int)z->rows);
    int e1 = (2 * (r + 1) * (int)z->h + z->rows) / (2 * (int)z->rows);
    int y0 = (int)z->y + (int)z->h - e1;
    int hh = e1 - e0;
    if (hh <= 0) continue;
    for (c = 0; c < z->cols; c++) {
      int note = grid_note(z, &l->key, c, r);
      int x0, x1, ww;
      uint32_t base, rgb;
      if (note < 0) continue;
      x0 = (int)z->x + (2 * c * (int)z->w + z->cols) / (2 * (int)z->cols);
      x1 = (int)z->x + (2 * (c + 1) * (int)z->w + z->cols) / (2 * (int)z->cols);
      ww = x1 - x0;
      if (ww <= 0) continue;
      base = pad_base_colour(&l->key, note);
      if (pad_lit(l, note)) {
        rgb = (base == 0xFFFFFFu) ? l->key.col[0] : 0xFFFFFFu;
      } else {
        rgb = base;
        if (!l->key.drums && ((c + r) & 1))
          rgb = part_colour(rgb, 3, 4);
      }
      put_rect(b, x0, y0, ww, hh, rgb);
    }
  }
}

static void draw_strip(const glow_lay *l, const glow_zone *z, rectbuf *b)
{
  int up = strip_is_up(z);
  int x0 = z->x, y0 = z->y, dw = z->w, dh = z->h;
  int ctl = z->control, L, n;
  double v;
  uint32_t cf, ce;
  if (z->w >= 3 && z->h >= 3) {
    if (up) { x0 = (int)z->x + 1; dw = (int)z->w - 1; }
    else { y0 = (int)z->y + 1; dh = (int)z->h - 1; }
  }
  if (dw <= 0 || dh <= 0) return;
  v = stands(l, ctl);
  L = up ? (int)z->h : (int)z->w;
  n = (int)floor(v * (double)L + 0.5);
  if (n < 0) n = 0;
  if (n > L) n = L;
  cf = l->key.col[0];
  ce = part_colour(l->key.col[0], 1, 5);
  if (up) {
    if (n > 0) put_rect(b, x0, (int)z->y + (int)z->h - n, dw, n, cf);
    if ((int)z->h - n > 0) put_rect(b, x0, (int)z->y, dw, (int)z->h - n, ce);
  } else {
    if (n > 0) put_rect(b, (int)z->x, y0, n, dh, cf);
    if ((int)z->w - n > 0) put_rect(b, (int)z->x + n, y0, (int)z->w - n, dh, ce);
  }
}

static void draw_xy(const glow_lay *l, const glow_zone *z, rectbuf *b)
{
  int ctl = z->control, ctl2 = z->control2;
  double v0 = stands(l, ctl), v1 = stands(l, ctl2);
  int cx, cy, x0, x1, y0, y1;
  if (z->w <= 0 || z->h <= 0) return;
  put_rect(b, z->x, z->y, z->w, z->h, part_colour(l->key.col[1], 1, 5));
  v0 = clampd(v0, 0, 1);
  v1 = clampd(v1, 0, 1);
  cx = (int)z->x + (int)floor(v0 * ((double)z->w - 1) + 0.5);
  cy = (int)z->y + (int)z->h - 1 -
       (int)floor(v1 * ((double)z->h - 1) + 0.5);
  x0 = cx - 1; if (x0 < (int)z->x) x0 = (int)z->x;
  x1 = cx + 1; if (x1 > (int)z->x + (int)z->w - 1) x1 = (int)z->x + (int)z->w - 1;
  y0 = cy - 1; if (y0 < (int)z->y) y0 = (int)z->y;
  y1 = cy + 1; if (y1 > (int)z->y + (int)z->h - 1) y1 = (int)z->y + (int)z->h - 1;
  if (x1 >= x0 && y1 >= y0)
    put_rect(b, x0, y0, x1 - x0 + 1, y1 - y0 + 1, l->key.col[1]);
}

static void draw_button(const glow_lay *l, const glow_zone *z, rectbuf *b)
{
  int x0 = z->x, y0 = z->y, dw = z->w, dh = z->h, ctl = z->control;
  double v;
  uint32_t rgb;
  if (z->w >= 3 && z->h >= 3) { y0 = (int)z->y + 1; dh = (int)z->h - 1; }
  if (dw <= 0 || dh <= 0) return;
  v = stands(l, ctl);
  rgb = (v > 0.5) ? 0xFFFFFFu : part_colour(l->key.col[1], 1, 2);
  put_rect(b, x0, y0, dw, dh, rgb);
}

int glow_lay_draw(const glow_lay *l, glow_lay_rect *out, int cap)
{
  rectbuf b;
  int i;
  if (!l || !l->any) return 0;
  b.out = out;
  b.cap = cap < 0 ? 0 : cap;
  b.n = 0;
  for (i = 0; i < GLOW_LAY_ZONES; i++) {
    const glow_zone *z = &l->lay.zone[i];
    if (z->kind == GLOW_Z_GRID) draw_grid(l, z, &b);
    else if (z->kind == GLOW_Z_STRIP) draw_strip(l, z, &b);
    else if (z->kind == GLOW_Z_XY) draw_xy(l, z, &b);
    else if (z->kind == GLOW_Z_BUTTON) draw_button(l, z, &b);
  }
  return b.n;
}
