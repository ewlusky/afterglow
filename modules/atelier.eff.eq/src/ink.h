/* ink.h - what the faces of Atelier's effects draw with: a pencil over the list of agm.h. The same file lies in every module whose face
 * was drawn with it, since a module uses nothing outside its own folder.
 *
 * Everything that is drawn through an `ink` goes through its sheet (place, turn, size), which is worked out here and costs no entry, and
 * lines are as much thinner as the sheet is smaller. Functions that begin with ink_ and take (q, ...) add to the list.
 * SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky). */
#ifndef INK_H
#define INK_H
#include <math.h>
#include "agm.h"
#define TAU 6.2831853f

typedef struct { float a, b, c, d, e, f; } ink_sheet;                             /* x' = a x + c y + e, y' = b x + d y + f */
typedef struct { agm_list *to; ink_sheet m; float seen; int first; } ink;          /* seen: how much of what is drawn is seen, 0..1 */
typedef struct { float lo, hi; int log, steps; } ink_row;                          /* a row's ends, as module.json has them */

static inline float in1(float v) { return v > 0 ? (v < 1 ? v : 1) : 0; }
static inline float mixf(float a, float b, float t) { return a + (b - a) * t; }
static inline float minf(float a, float b) { return a < b ? a : b; }
static inline float maxf(float a, float b) { return a > b ? a : b; }
/* v goes to `to`, most of the way in `s` seconds; at once in the first frame and when less motion is asked for */
static inline float near(float *v, float to, const agm_look *now, float s) {
  return *v = now->step > 0 && !now->calm ? to + (*v - to) * expf(-now->step / s) : to;
}
/* the song's place in beats, going on evenly between the blocks of sound (now->beat goes a block at a time) */
static inline float ink_beat(float *v, const agm_look *now) {
  if (!now->playing) return *v = now->beat;
  *v += now->step * now->tempo / 60; const float off = now->beat - *v;
  return *v += fabsf(off) > 0.5f ? off : off * (1 - expf(-now->step / 0.15f));
}
/* chance that is the same each time: seeds its own number */
static inline float chance(uint32_t *s) {
  uint32_t t = *s += 0x6D2B79F5u;
  t = (t ^ t >> 15) * (1 | t); t ^= t + (t ^ t >> 7) * (61 | t);
  return (float)((t ^ t >> 14) >> 8) / 16777216.0f;
}

/* ---- rows: where a knob stands, 0..1, and back ---- */
static inline float row_at(const ink_row *r, float v) { return in1(r->log ? logf(v / r->lo) / logf(r->hi / r->lo) : (v - r->lo) / (r->hi - r->lo)); }
static inline float row_of(const ink_row *r, float p) {
  p = in1(p); const float v = r->log ? r->lo * powf(r->hi / r->lo, p) : r->lo + (r->hi - r->lo) * p;
  const float w = r->steps ? floorf(v + 0.5f) : v;
  return minf(r->hi, maxf(r->lo, w));
}

/* where row `row` stands (0..1) while a finger may hold `handle`, whose first or second row it is (which 0 or 1). right: how far to the
 * right a finger goes for the whole of it, up: how far up (less than 0: the other way, 0: that way does nothing). It is turned here too */
static inline float ink_hold(const agm_look *now, agm_list *to, const ink_row *rows, int handle, int which, int row, float right, float up) {
  const agm_finger *f = agm_held(now, handle); if (!f) return row_at(&rows[row], now->row[row]);
  const float p = in1(row_at(&rows[row], f->was[which]) + (right != 0 ? (f->x - f->x0) / right : 0) - (up != 0 ? (f->y - f->y0) / up : 0));
  const float v = row_of(&rows[row], p); agm_set(to, row, v); return rows[row].steps ? row_at(&rows[row], v) : p;
}

/* ---- colours: 0xRRGGBBAA ---- */
static inline uint32_t faint(uint32_t c, float seen) { return (c & 0xffffff00u) | (uint32_t)((float)(c & 255) * in1(seen) + 0.5f); }
static inline uint32_t blend(uint32_t a, uint32_t b, float t) {
  uint32_t out = 0; t = in1(t);
  for (int k = 0; k < 32; k += 8) { const float x = (float)(a >> k & 255), y = (float)(b >> k & 255); out |= (uint32_t)(x + (y - x) * t + 0.5f) << k; }
  return out;
}
static inline uint32_t ramp(const uint32_t *c, int n, float u) { const float p = in1(u) * (float)(n - 1); const int i = p < (float)(n - 2) ? (int)p : n - 2; return blend(c[i], c[i + 1], p - (float)i); }
/* h in degrees, s and l in parts of a hundred, as a style sheet writes them */
static inline uint32_t hsl(float h, float s, float l, float seen) {
  s /= 100; l /= 100; h = fmodf(h, 360); if (h < 0) h += 360;
  const float a = s * minf(l, 1 - l); uint32_t out = 0;
  for (int i = 0; i < 3; i++) {
    const float k = fmodf((i == 0 ? 0.0f : i == 1 ? 8.0f : 4.0f) + h / 30, 12);
    out = out << 8 | (uint32_t)(in1(l - a * maxf(-1, minf(minf(k - 3, 9 - k), 1))) * 255 + 0.5f);
  }
  return out << 8 | (uint32_t)(in1(seen) * 255 + 0.5f);
}

/* ---- the sheet ---- */
static inline ink ink_on(agm_list *to) { const ink q = { to, { 1, 0, 0, 1, 0, 0 }, 1, 0 }; return q; }
static inline void sheet_move(ink *q, float x, float y) { ink_sheet *m = &q->m; m->e += m->a * x + m->c * y; m->f += m->b * x + m->d * y; }
static inline void sheet_turn(ink *q, float r) { const ink_sheet m = q->m; const float s = sinf(r), c = cosf(r); q->m.a = m.a * c + m.c * s; q->m.b = m.b * c + m.d * s; q->m.c = m.c * c - m.a * s; q->m.d = m.d * c - m.b * s; }
static inline void sheet_grow(ink *q, float x, float y) { q->m.a *= x; q->m.b *= x; q->m.c *= y; q->m.d *= y; }
static inline float sheet_size(const ink *q) { return sqrtf(fabsf(q->m.a * q->m.d - q->m.b * q->m.c)); }

/* ---- a path: ink_begin, corners, then a fill and a line round the same corners ---- */
static inline void ink_begin(ink *q) { q->first = q->to->corners; }
static inline void ink_to(ink *q, float x, float y) { const ink_sheet *m = &q->m; agm_corner(q->to, m->a * x + m->c * y + m->e, m->b * x + m->d * y + m->f); }
/* from (x0, y0), which is there already, to (x2, y2), drawn to (x1, y1) */
static inline void ink_bend(ink *q, float x0, float y0, float x1, float y1, float x2, float y2, int n) {
  for (int k = 1; k <= n; k++) { const float t = (float)k / (float)n, u = 1 - t; ink_to(q, u * u * x0 + 2 * u * t * x1 + t * t * x2, u * u * y0 + 2 * u * t * y1 + t * t * y2); }
}
static inline void ink_curve(ink *q, float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, int n) {
  for (int k = 1; k <= n; k++) { const float t = (float)k / (float)n, u = 1 - t, a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, d = t * t * t; ink_to(q, a * x0 + b * x1 + c * x2 + d * x3, a * y0 + b * y1 + c * y2 + d * y3); }
}
static inline void ink_arc(ink *q, float x, float y, float rx, float ry, float from, float to, int n) {
  for (int k = 0; k <= n; k++) { const float a = from + (to - from) * (float)k / (float)n; ink_to(q, x + rx * cosf(a), y + ry * sinf(a)); }
}
static inline agm_draw *ink_fill(ink *q, uint32_t c) { return agm_shape(q->to, q->first, faint(c, q->seen)); }
static inline agm_draw *ink_line(ink *q, float thick, uint32_t c) { return agm_line(q->to, q->first, thick * sheet_size(q), faint(c, q->seen)); }
/* filled, and a line all the way round it. Either is left out with a colour of 0 */
static inline void ink_both(ink *q, uint32_t c, float thick, uint32_t line) { if (c) ink_fill(q, c); if (line) ink_line(q, thick, line)->flags |= AGM_CLOSED; }
/* a colour that runs from (x0, y0) to (x1, y1), as the sheet lies now */
static inline agm_draw *ink_run(ink *q, uint32_t c, float x0, float y0, uint32_t c2, float x1, float y1) {
  const ink_sheet *m = &q->m; agm_draw *d = ink_fill(q, c); d->flags |= AGM_RUN; d->color2 = faint(c2, q->seen);
  d->p[0] = m->a * x0 + m->c * y0 + m->e; d->p[1] = m->b * x0 + m->d * y0 + m->f; d->p[2] = m->a * x1 + m->c * y1 + m->e; d->p[3] = m->b * x1 + m->d * y1 + m->f;
  return d;
}
/* a line through n points */
static inline agm_draw *ink_path(ink *q, float thick, uint32_t c, const float *p, int n) { ink_begin(q); for (int i = 0; i < n; i++) ink_to(q, p[2 * i], p[2 * i + 1]); return ink_line(q, thick, c); }
#define LINE(q, thick, c, ...) ink_path(q, thick, c, (const float[]){ __VA_ARGS__ }, (int)(sizeof((const float[]){ __VA_ARGS__ }) / 8))
static inline agm_draw *ink_box(ink *q, float x, float y, float w, float h, uint32_t c) { ink_begin(q); ink_to(q, x, y); ink_to(q, x + w, y); ink_to(q, x + w, y + h); ink_to(q, x, y + h); return ink_fill(q, c); }
/* the path as a flat thing in two tones: its own colour c, and a shadow where the same shape moved by (dx, dy) leaves it bare. Then its line */
static inline void ink_cel(ink *q, uint32_t c, uint32_t shade, float dx, float dy, float thick, uint32_t line) {
  agm_list *to = q->to; const int first = q->first, n = to->corners - first; const float X = q->m.a * dx + q->m.c * dy, Y = q->m.b * dx + q->m.d * dy;
  ink_fill(q, blend(c, shade | 255, (float)(shade & 255) / 255) | 255); agm_window(to, first)->j = n;
  const int next = to->corners; for (int i = 0; i < n; i++) agm_corner(to, to->xy[2 * (first + i)] + X, to->xy[2 * (first + i) + 1] + Y);
  agm_shape(to, next, faint(c, q->seen)); agm_back(to);
  if (line) { agm_draw *l = agm_line(to, first, thick * sheet_size(q), faint(line, q->seen)); l->j = n; l->flags |= AGM_CLOSED; }
}
/* the path as a sheet of cut paper: up to three soft dark edges behind it (how wide each is), its colour, and light on the inside of its rim */
static inline void ink_cut(ink *q, uint32_t c, uint32_t rim, float thick, float a, float b, float d) {
  agm_list *to = q->to; const int first = q->first, n = to->corners - first; const float S[3] = { a, b, d }, k = sheet_size(q);
  for (int i = 0; i < 3; i++) if (S[i] > 0) { agm_draw *l = agm_line(to, first, S[i] * k, faint(0x03041233u, q->seen)); l->j = n; l->flags |= AGM_CLOSED; }
  agm_shape(to, first, faint(c, q->seen))->j = n;
  if (rim) { agm_window(to, first)->j = n; agm_draw *l = agm_line(to, first, thick * k, faint(rim, q->seen)); l->j = n; l->flags |= AGM_CLOSED; agm_back(to); }
}
/* the path through these points */
static inline void ink_points(ink *q, const float *p, int n) { ink_begin(q); for (int i = 0; i < n; i++) ink_to(q, p[2 * i], p[2 * i + 1]); }
#define PATH(q, ...) ink_points(q, (const float[]){ __VA_ARGS__ }, (int)(sizeof((const float[]){ __VA_ARGS__ }) / 8))
/* the path of a box with round corners */
static inline void ink_round(ink *q, float x, float y, float w, float h, float r) { ink_begin(q); ink_arc(q, x + w - r, y + r, r, r, -TAU / 4, 0, 4); ink_arc(q, x + w - r, y + h - r, r, r, 0, TAU / 4, 4); ink_arc(q, x + r, y + h - r, r, r, TAU / 4, TAU / 2, 4); ink_arc(q, x + r, y + r, r, r, TAU / 2, TAU * 0.75f, 4); }
/* an oval, turned by r. It is an oval of the list while the sheet is straight, else a smooth shape of twelve corners */
static inline agm_draw *ink_oval(ink *q, float x, float y, float rx, float ry, float r, uint32_t c, float thick) {
  const ink_sheet *m = &q->m; agm_draw *d;
  if ((fabsf(m->b) < 1e-4f && fabsf(m->c) < 1e-4f && r == 0) || (fabsf(rx - ry) < 1e-3f && fabsf(m->a * m->a + m->b * m->b - m->c * m->c - m->d * m->d) < 1e-3f)) {
    const float sx = sqrtf(m->a * m->a + m->b * m->b), sy = sqrtf(m->c * m->c + m->d * m->d);
    d = agm_oval(q->to, m->a * x + m->c * y + m->e, m->b * x + m->d * y + m->f, rx * sx, ry * sy, faint(c, q->seen)); d->a = thick * sheet_size(q);
    return d;
  }
  const float s = sinf(r), k = cosf(r); ink_begin(q);
  for (int i = 0; i < 12; i++) { const float u = rx * cosf((float)i * TAU / 12), v = ry * sinf((float)i * TAU / 12); ink_to(q, x + u * k - v * s, y + u * s + v * k); }
  if (thick > 0) { d = ink_line(q, thick, c); d->flags |= AGM_SMOOTH | AGM_CLOSED; } else { d = ink_fill(q, c); d->flags |= AGM_SMOOTH; }
  return d;
}

/* a flat piece of 3 or 4 corners beside others of its kind: a third of a point larger all round, so that no gap shines between them */
static inline agm_draw *facet(ink *q, uint32_t c, const float *p, int n) {
  float mx = 0, my = 0; for (int i = 0; i < n; i++) { mx += p[2 * i] / (float)n; my += p[2 * i + 1] / (float)n; }
  ink_begin(q);
  for (int i = 0; i < n; i++) { const float x = p[2 * i] - mx, y = p[2 * i + 1] - my, l = sqrtf(x * x + y * y) + 1e-6f; ink_to(q, p[2 * i] + 0.6f * x / l, p[2 * i + 1] + 0.6f * y / l); }
  return ink_fill(q, c);
}
#define TRI(q, c, ...)  facet(q, c, (const float[6]){ __VA_ARGS__ }, 3)
#define QUAD(q, c, ...) facet(q, c, (const float[8]){ __VA_ARGS__ }, 4)

/* ---- words round a point (at its middle; AGM_RIGHT: left of it, 0 with no AGM_CENTER: right of it), with an edge to be read on a picture (0: none) ---- */
#define INK_AT(q, x, y) (q)->m.a * (x) + (q)->m.c * (y) + (q)->m.e, (q)->m.b * (x) + (q)->m.d * (y) + (q)->m.f
static inline void ink_word_on(ink *q, int id, float x, float y, float size, uint32_t c, uint32_t edge, uint32_t flags) { agm_words(q->to, id, INK_AT(q, x, y), 0, 0, size, faint(c, q->seen), flags | (edge ? AGM_EDGE : 0))->color2 = faint(edge, q->seen); }
static inline void ink_value_on(ink *q, int row, float x, float y, float size, uint32_t c, uint32_t edge, uint32_t flags) { agm_value(q->to, row, INK_AT(q, x, y), 0, 0, size, faint(c, q->seen), flags | (edge ? AGM_EDGE : 0))->color2 = faint(edge, q->seen); }
static inline void ink_number_on(ink *q, float v, int as, float x, float y, float size, uint32_t c, uint32_t edge, uint32_t flags) { agm_number(q->to, v, as, INK_AT(q, x, y), 0, 0, size, faint(c, q->seen), flags | (edge ? AGM_EDGE : 0))->color2 = faint(edge, q->seen); }

/* The names and numbers beside the controls. They move to the app's own bar at the top once it is there: then INK_WORDS becomes 0, and
 * this is the only place to change. What belongs to the picture itself (the scale of an axis, a meter's reading, the name of what was
 * chosen) is written with the functions that end in _on, and stays. */
#define INK_WORDS 1
static inline void ink_word(ink *q, int id, float x, float y, float size, uint32_t c, uint32_t edge, uint32_t flags) { if (INK_WORDS) ink_word_on(q, id, x, y, size, c, edge, flags); }
static inline void ink_value(ink *q, int row, float x, float y, float size, uint32_t c, uint32_t edge, uint32_t flags) { if (INK_WORDS) ink_value_on(q, row, x, y, size, c, edge, flags); }
static inline void ink_number(ink *q, float v, int as, float x, float y, float size, uint32_t c, uint32_t edge, uint32_t flags) { if (INK_WORDS) ink_number_on(q, v, as, x, y, size, c, edge, flags); }

/* a row's name and its value side by side, round (x, y) */
static inline void ink_pair(ink *q, int id, int row, float x, float y, float size, uint32_t c, uint32_t c2, uint32_t edge) { ink_word(q, id, x - size * 0.2f, y, size, c, edge, AGM_RIGHT); ink_value(q, row, x + size * 0.2f, y, size + 1, c2, edge, 0); }
#endif
