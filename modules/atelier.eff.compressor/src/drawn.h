/* drawn.h - the Compressor's face, drawn by the module (agm.h, "A face the module draws itself").
 *
 * A sweet factory, flat colour and one dark line. The jelly is the sound. On the left a ball floats as high as the sound comes in; when it
 * gets over the shelf (Threshold: drag it), the press comes down as far as the compressor turns the sound down, and the ruler says how
 * far. The weight on the press is the Ratio. The jelly's face knows how hard it is pressed. On the bench: a bomb with a fuse (Attack), a
 * parachute (Release), a slide with a sharp or a round corner (Knee), a glove on a spring (Punch), an accordion that breathes with the beat
 * (Pump), a flower (Make up) and a blender (Mix). view: 65 and src/face.h.
 * SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky). */
#ifndef CP_DRAWN_H
#define CP_DRAWN_H
#include "ink.h"

enum { JP_ROOM };
enum { JW_THRESHOLD, JW_RATIO, JW_DOWN, JW_ATTACK, JW_RELEASE, JW_KNEE, JW_PUNCH, JW_PUMP, JW_MAKEUP, JW_MIX };
enum { JH_SHELF, JH_WEIGHT, JH_ATTACK, JH_RELEASE, JH_KNEE, JH_PUNCH, JH_PUMP, JH_MAKEUP, JH_MIX };
#define JL_INK 0x3b2150ffu
#define JL_CRM 0xfff6dfffu
#define JL_MI 0x7fdcc4ffu
#define JL_TE 0x2e9c94ffu
#define JL_PK 0xff8db0ffu
#define JL_RD 0xe8506affu
#define JL_YE 0xffcb52ffu
#define JL_OR 0xf58a4bffu
#define JL_BL 0x6fb4f2ffu
#define JL_LI 0xb79af0ffu
#define JL_LATE 0xffe0a6ffu
#define JL_JELLY 0xff6f91ffu
#define JL_FLOOR 462.0f
#define JL_AT(i) (76 + (float)(i) * 141.4f)
static const ink_row JL_ROW[CP_ROWS] = { { 0.1, 100, 1, 0 }, { 10, 2000, 1, 0 }, { -60, 0, 0, 0 }, { 2, 51, 1, 0 }, { -40, 24, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 1 }, { 20, 500, 1, 0 }, { 0, 24, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { 0.25, 2, 1, 0 } };
typedef struct { float t, beat, down, lit, in, shelf, ratio, squash, speed, read, attack, release, knee, punch, hit, pump, makeup, mix; int woke; } jl_seen;

static float jl_y(float db) { return 430 - 366 * in1((db + 60) / 60); }                /* -60 to 0 dB on the glass pipe */
static void jl_name(ink *q, int word, int row, float x) { ink_word(q, word, x, 596, 16, JL_LATE, JL_INK, AGM_CENTER); ink_value(q, row, x, 618, 18, JL_CRM, JL_INK, AGM_CENTER); }
static void jl_fill(ink *q, uint32_t c, float w) { ink_both(q, c, w, w > 0 ? JL_INK : 0); }
static void jl_box(ink *q, float x, float y, float w, float h, float r, uint32_t c, float line) { ink_round(q, x, y, w, h, r); jl_fill(q, c, line); }
static void jl_oval(ink *q, float x, float y, float rx, float ry, float r, uint32_t c, float w) { if (w > 0) ink_oval(q, x, y, rx + w / 2, ry + w / 2, r, JL_INK, 0); ink_oval(q, x, y, rx - w / 2, ry - w / 2, r, c, 0); }
static void jl_line(ink *q, uint32_t c, float w, float edge) { const int first = q->first, n = q->to->corners - first; const float k = sheet_size(q); agm_line(q->to, first, (w + edge) * k, faint(JL_INK, q->seen))->j = n; agm_line(q->to, first, w * k, faint(c, q->seen))->j = n; }
#define STROKE(q, c, w, ...) do { PATH(q, __VA_ARGS__); jl_line(q, c, w, 5); } while (0)
static void jl_star(ink *q, float x, float y, float r, uint32_t c) { ink_begin(q); for (int k = 0; k < 8; k++) { const float a = (float)k * TAU / 8, d = k % 2 ? r * 0.28f : r; ink_to(q, x + d * sinf(a), y - d * cosf(a)); } ink_fill(q, c); }
/* the jelly: how high (h), how wide (w), how far it bulges to one side just now (j), sq 1 at its full height */
static void jl_body(ink *q, float x, float y, float w, float h, float sq, float j) {
  const float k = 1 + 0.16f * (1 - sq); ink_begin(q); ink_to(q, x - w * 0.80f, y); ink_curve(q, x - w * 0.80f, y, x - w * 1.12f - j, y - h * 0.22f, x - w * k - j, y - h * 0.96f, x - w * 0.46f, y - h, 12); ink_bend(q, x - w * 0.46f, y - h, x, y - h - 4 * sq, x + w * 0.52f, y - h, 5); ink_curve(q, x + w * 0.52f, y - h, x + w * k + j, y - h * 0.96f, x + w * 1.12f + j, y - h * 0.22f, x + w * 0.80f, y, 12);
}

static void jl_draw(void *keep, const agm_look *now, agm_list *to) {
  jl_seen *s = (jl_seen *)keep; ink pen = ink_on(to), *q = &pen; const float *view = now->view, dt = now->step; if (!now->calm) s->t = fmodf(s->t + dt, 100 * TAU); const float T = s->t; const agm_finger *f;
  const float dn = in1(near(&s->down, view[65], now, 0.018f)); float lt = 0; for (int k = 76; k < 85; k++) lt += view[k]; lt = near(&s->lit, in1(lt), now, 0.06f);
#define HOLD(keeps, h, row, reach) near(&s->keeps, ink_hold(now, to, JL_ROW, h, 0, row, reach, reach), now, 0.05f)
  const float ratio = HOLD(ratio, JH_WEIGHT, CP_RATIO, 260), attack = HOLD(attack, JH_ATTACK, CP_ATTACK, 220), release = HOLD(release, JH_RELEASE, CP_RELEASE, 220), knee = HOLD(knee, JH_KNEE, CP_KNEE, 220), punch = HOLD(punch, JH_PUNCH, CP_PUNCH, 220), pump = HOLD(pump, JH_PUMP, CP_PUMP, 220), makeup = HOLD(makeup, JH_MAKEUP, CP_MAKEUP, 220), mix = HOLD(mix, JH_MIX, CP_MIX, 220);
#undef HOLD
  float th = now->row[CP_THRESHOLD]; if ((f = agm_held(now, JH_SHELF))) agm_set(to, CP_THRESHOLD, th = maxf(-60, minf(0, f->was[0] - (f->y - f->y0) * 60 / 366)));
  agm_picture(to, JP_ROOM, 0, 0, 1000, 640, 1);
  { /* ---- the pipe: how loud it comes in, and the shelf ---- */
    const float x = 110, d = view[128] * 72 - 60; if (!s->woke) { s->woke = 1; s->in = -60; } const float ty = jl_y(near(&s->shelf, th, now, 0.04f)), by = jl_y(near(&s->in, maxf(-60, minf(0, d)), now, d > s->in ? 0.015f : 0.10f));
    ink_round(q, x - 36, 50, 72, 394, 34); { const int first = q->first, n = to->corners - first; ink_fill(q, 0xdff7f2ffu)->j = n; agm_window(to, first)->j = n; ink_box(q, x - 36, by + 4, 72, 440 - by, faint(JL_PK, 0.55f)); if (by < ty) ink_box(q, x - 36, by + 4, 72, ty - by, JL_RD);
      for (int i = 0; i < 7; i++) { const float u = fmodf(T * 0.22f + (float)i / 7, 1), r = 3 + (float)(i % 3); ink_oval(q, x - 22 + (float)((i * 17) % 44), 442 - u * (430 - by), r, r, 0, 0xffffff8cu, 0); } agm_back(to); agm_draw *l = agm_line(to, first, 3.5f, JL_INK); l->j = n; l->flags |= AGM_CLOSED; } ink_round(q, x - 25, 70, 8, 300, 4); ink_fill(q, 0xffffff99u);
    for (int i = 0; i < 5; i++) { const float y = jl_y(-12 * (float)i); LINE(q, 3, JL_INK, x + 36, y, x + 27, y); ink_number(q, -12 * (float)i, AGM_AS_PLAIN, x + 45, y + 1, 16, JL_CRM, JL_INK, 0); }
    jl_oval(q, x, by - 10, 18, 18, 0, JL_YE, 3); for (int e = -1; e <= 1; e += 2) ink_oval(q, x + (float)e * 6, by - 12, 2.3f, 3.2f, 0, JL_INK, 0); ink_begin(q); ink_arc(q, x, by - 7, 4, 4, 0.2f, TAU / 2 - 0.2f, 5); ink_line(q, 2.4f, JL_INK);
    const float h = agm_held(now, JH_SHELF) ? 4 : 0; jl_box(q, x - 58, ty - 7, 116, 14, 7, JL_OR, 3); for (int e = -1; e <= 1; e += 2) jl_box(q, x + (float)e * 58 - 12, ty - 16 - h / 2, 24, 32 + h, 9, JL_RD, 3); ink_bead(q, now, JH_SHELF, x + 58, ty, 0, JL_INK); ink_word(q, JW_THRESHOLD, 206, ty - 11, 16, JL_LATE, JL_INK, 0); ink_value(q, CP_THRESHOLD, 206, ty + 11, 20, JL_CRM, JL_INK, 0); agm_handle(to, JH_SHELF, 40, ty - 32, 280, 64, CP_THRESHOLD, -1); }
  /* ---- the press ---- */
  const float CX = 540, ram = mixf(262, 388, dn); for (int e = -1; e <= 1; e += 2) { const float x = CX + (float)e * 168; jl_box(q, x - 15, 40, 30, JL_FLOOR - 38, 6, 0xd98a5affu, 3); jl_box(q, x - 9, 48, 7, JL_FLOOR - 60, 3, 0xf4b98affu, 0); jl_box(q, x - 22, 46, 44, 20, 7, JL_YE, 3); jl_box(q, x - 22, JL_FLOOR - 26, 44, 20, 7, JL_YE, 3); } jl_box(q, CX - 196, 26, 392, 32, 12, JL_RD, 3); jl_box(q, CX - 184, 32, 368, 7, 3, 0xff9daeffu, 0);
  { /* Ratio: the weight on top */
    const float w = mixf(36, 86, ratio), h = mixf(28, 52, ratio), y = ram - 54; jl_box(q, CX - 11, 58, 22, maxf(6, y - 58), 3, 0xcbbde8ffu, 3); for (float Y = 66; Y < y - h; Y += 12) LINE(q, 2.4f, JL_INK, CX - 11, Y + 5, CX + 11, Y); PATH(q, CX - w * 0.8f, y - h, CX + w * 0.8f, y - h, CX + w, y, CX - w, y); jl_fill(q, JL_LI, 3); LINE(q, 4, 0xdccbffffu, CX - w * 0.8f + 8, y - h + 6, CX - w + 13, y - 7);
    ink_bead(q, now, JH_WEIGHT, CX, y - h, 0, JL_INK); ink_word(q, JW_RATIO, CX + w + 14, y - 33, 16, JL_LATE, JL_INK, 0); ink_value(q, CP_RATIO, CX + w + 14, y - 12, 20, JL_CRM, JL_INK, 0); agm_handle(to, JH_WEIGHT, 448, y - 66, 184, 66, CP_RATIO, -1); }
  jl_box(q, CX - 150, ram - 54, 300, 24, 8, JL_BL, 3); jl_box(q, CX - 150 + 4, ram - 50, 292, 6, 3, 0xbfe0ffffu, 0); jl_box(q, CX - 132, ram - 30, 264, 16, 6, 0x3f78c8ffu, 3);
  { /* ---- the jelly: as high as the press leaves it, and then it bulges ---- */
    const float H = JL_FLOOR - 10 - (ram - 14), sq = in1(H / 204), w = 124 + (1 - sq) * 72; if (dt <= 0 || now->calm || s->squash <= 0) { s->squash = sq; s->speed = 0; } else for (int i = 0; i < 8; i++) { const float h = minf(dt, 0.05f) / 8; s->speed += ((sq - s->squash) * 260 - s->speed * 13) * h; s->squash += s->speed * h; }
    const float j = maxf(-12, minf(12, (s->squash - sq) * 60)), h = H - 3, X = CX + 1.5f * sinf(T * 2), y = JL_FLOOR - 8, fy = y - h * 0.5f, es = mixf(0.45f, 1, sq), m = in1(lt * 1.1f); jl_box(q, CX - 206, JL_FLOOR - 10, 412, 20, 9, JL_YE, 3);
    jl_body(q, X, y, w, h, sq, j); const int first = q->first, n = to->corners - first; ink_cel(q, JL_JELLY, 0xa8205861u, -16, -8, 0, 0); agm_window(to, first)->j = n; ink_oval(q, X, y - h * 0.3f, w * 0.78f, h * 0.5f, 0, faint(0xffb99affu, 0.10f + 0.34f * lt), 0);
    for (int i = 0; i < 9; i++) { const float u = fmodf(T * 0.13f + (float)i * 0.37f, 1), r = 3.2f + (float)(i % 3) * 1.6f; ink_oval(q, X + w * 0.8f * sinf((float)i * 2.3f) * (0.6f + 0.4f * sq), y - u * h, r, r, 0, 0xffebdc99u, 0); } agm_back(to); { agm_draw *l = agm_line(to, first, 4, JL_INK); l->j = n; l->flags |= AGM_CLOSED; }
    ink_begin(q); ink_to(q, X - w * 0.74f, y - h * 0.50f); ink_bend(q, X - w * 0.74f, y - h * 0.50f, X - w * 0.74f, y - h * 0.80f, X - w * 0.50f, y - h * 0.87f, 7); ink_line(q, 8, 0xffffffbfu);
    for (int e = -1; e <= 1; e += 2) { const float g = (float)e, ex = X + g * w * 0.27f; if (dn > 0.34f) LINE(q, 4, JL_INK, ex - g * 8, fy - 8 * es, ex + g * 7, fy, ex - g * 8, fy + 8 * es); else if (T > 0 && fmodf(T, 3.6f) < 0.12f) LINE(q, 4, JL_INK, ex - 7, fy, ex + 7, fy); else { ink_oval(q, ex, fy, 6.5f, 8.5f * es, 0, JL_INK, 0); ink_oval(q, ex - 2, fy - 3, 2.2f, 2.6f, 0, 0xffffffffu, 0); } ink_oval(q, ex + g * 13, fy + 13 * es, 8, 4.6f, 0, 0xd6266073u, 0); }
    if (dn > 0.34f) { ink_begin(q); for (int i = 0; i <= 6; i++) ink_to(q, X - 15 + (float)i * 5, fy + 14 * es + (i % 2 ? 4 : -1)); ink_line(q, 3.6f, JL_INK); } else jl_oval(q, X, fy + 12 * es, 8.5f + 3 * m, 3.5f + 9 * m * es, 0, 0x8e1f54ffu, 3);
    if (dn > 0.5f && !now->calm) { q->seen = in1(dn * 3 - 1.5f); for (int e = -1; e <= 1; e += 2) for (int i = 0; i < 3; i++) { const float u = fmodf(T * 1.4f + (float)i / 3, 1); jl_oval(q, X + (float)e * (w + 18 + u * 46), y - h * 0.5f - 26 * sinf(u * TAU / 2) - (float)i * 9, 7 * (1 - u * 0.5f), 6 * (1 - u * 0.5f), 0, JL_JELLY, 2.6f); } q->seen = 1; } }
  { /* ---- how far down, on the ruler ---- */
    const float x = 826, y = 172 + 200 * dn, rd = floorf(near(&s->read, dn * 24, now, 0.12f) * 10 + 0.5f) / 10; jl_box(q, x, 150, 62, 246, 12, JL_CRM, 3); for (int i = 0; i < 5; i++) { const float Y = 172 + 50 * (float)i; LINE(q, 3, JL_INK, x, Y, x + 14, Y); ink_number(q, (float)i * 6, AGM_AS_PLAIN, x + 38, Y + 1, 16, JL_INK, 0, AGM_CENTER); }
    PATH(q, x - 4, y, x - 28, y - 13, x - 28, y + 13); jl_fill(q, JL_RD, 3); ink_word(q, JW_DOWN, x + 31, 132, 16, JL_LATE, JL_INK, AGM_CENTER); ink_number(q, rd > 0 ? -rd : 0, AGM_AS_DB, x + 31, 420, 21, JL_CRM, JL_INK, AGM_CENTER); }
  /* ---- the bench ---- */
  const float Y = 540;
  { const float x = JL_AT(0), n = mixf(0.12f, 1, sqrtf(attack)); float a = 0, b = 0; jl_oval(q, x - 24, Y + 10, 24, 24, 0, 0x5b3f86ffu, 3); ink_begin(q); ink_arc(q, x - 24, Y + 10, 16, 16, -2.7f, -1.8f, 6); ink_line(q, 4, 0xa78cd6ffu); jl_box(q, x - 15, Y - 16, 13, 11, 3, 0x8d74bcffu, 2.6f); /* a bomb: a long fuse takes its time */
    ink_begin(q); for (int i = 0; i <= 20; i++) { const float u = (float)i / 20 * n; a = x - 8 + 66 * u; b = Y - 18 - 16 * sinf(u * 5.2f) * (0.4f + 0.6f * u) - 4 * u; ink_to(q, a, b); } jl_line(q, JL_CRM, 3.6f, 4.4f); jl_star(q, a, b, 13 + 2.5f * sinf(T * 13), JL_OR); jl_star(q, a, b, 7, 0xffffffffu); ink_bead(q, now, JH_ATTACK, x - 22, Y + 13, 0, JL_INK); jl_name(q, JW_ATTACK, CP_ATTACK, x); }
  { const float x = JL_AT(1), p = sqrtf(release), w = mixf(18, 50, p), h = mixf(14, 34, p), y = Y - 6 + 2 * sinf(T * 1.6f); static const float E[4] = { -1, -0.34f, 0.34f, 1 }; for (int i = 0; i < 4; i++) LINE(q, 2.6f, JL_INK, x + E[i] * w, y, x, y + 30); /* a bigger parachute comes down slower */
    ink_begin(q); ink_to(q, x - w, y); ink_bend(q, x - w, y, x - w, y - h * 1.25f, x, y - h * 1.25f, 7); ink_bend(q, x, y - h * 1.25f, x + w, y - h * 1.25f, x + w, y, 7); for (int k = 2; k >= 0; k--) { const float a = x - w + (float)k * w * 2 / 3, b = a + w * 2 / 3; ink_bend(q, b, y, a + w / 3, y - 7, a, y, 4); } to->corners--; jl_fill(q, JL_OR, 3);
    ink_begin(q); ink_to(q, x - w / 3, y - 1); ink_bend(q, x - w / 3, y - 1, x - w * 0.3f, y - h * 1.2f, x, y - h * 1.25f, 5); ink_bend(q, x, y - h * 1.25f, x + w * 0.3f, y - h * 1.2f, x + w / 3, y - 1, 5); ink_bend(q, x + w / 3, y - 1, x, y - 8, x - w / 3, y - 1, 4); to->corners--; jl_fill(q, JL_CRM, 2.8f); jl_oval(q, x, y + 34, 10, 10, 0, JL_PK, 3); ink_bead(q, now, JH_RELEASE, x, y - h * 0.62f, 0, JL_INK); jl_name(q, JW_RELEASE, CP_RELEASE, x); }
  { const float x = JL_AT(2), u = in1((4 + knee * 40) / 62), ax = x - 46, ay = Y + 34, cx = x + 2, cy = Y - 12, ex = x + 54, ey = Y - 24, px = mixf(cx, ax, u), py = mixf(cy, ay, u), rx = mixf(cx, ex, u), ry = mixf(cy, ey, u); STROKE(q, JL_OR, 4, x + 46, Y - 12, x + 46, Y + 34); STROKE(q, JL_OR, 4, x + 18, Y - 4, x + 18, Y + 34); /* the corner of the slide, sharp or round */
    ink_begin(q); ink_to(q, ax, ay); ink_to(q, px, py); ink_bend(q, px, py, cx, cy, rx, ry, 8); ink_to(q, ex, ey); jl_line(q, JL_BL, 9, 6); jl_oval(q, x + 32, Y - 33, 12, 12, 0, JL_MI, 3); for (int e = -1; e <= 1; e += 2) ink_oval(q, x + 32 + (float)e * 4, Y - 34, 1.9f, 2.6f, 0, JL_INK, 0); ink_bead(q, now, JH_KNEE, (px + 2 * cx + rx) / 4, (py + 2 * cy + ry) / 4, 0, JL_INK); jl_name(q, JW_KNEE, CP_KNEE, x); }
  { const float x = JL_AT(3), hit = near(&s->hit, in1(dn * 2.2f), now, 0.05f), l = 14 + 46 * punch * (0.72f + 0.28f * hit), g = x - 32 + l; jl_box(q, x - 58, Y - 16, 26, 42, 7, JL_TE, 3); ink_begin(q); for (int i = 0; i <= 24; i++) ink_to(q, x - 32 + (float)i / 24 * l, Y + 5 + (i % 2 ? 10 : -10)); jl_line(q, JL_CRM, 3, 4); /* a glove on a spring */
    jl_box(q, g, Y - 17, 42, 42, 17, JL_RD, 3); jl_oval(q, g + 15, Y - 13, 14, 10, -0.3f, 0xff7c90ffu, 2.8f); jl_box(q, g - 5, Y - 9, 12, 27, 4, JL_CRM, 2.8f); ink_bead(q, now, JH_PUNCH, g + 25, Y + 9, 0, JL_INK); jl_name(q, JW_PUNCH, CP_PUNCH, x); }
  { const float x = JL_AT(4), b = ink_beat(&s->beat, now) / maxf(0.25f, now->row[CP_PUMPLEN]), o = mixf(0.5f, now->calm ? 0.5f : powf(b - floorf(b), 0.7f), pump), w = mixf(9, 40, 0.25f + 0.75f * o); /* an accordion that breathes with the beat */
#define TOP(i) ((i) == 0 || (i) == 6 ? -24 : (i) % 2 ? -29 : -20)
#define LOW(i) ((i) % 2 ? 33 : 25)
#define ACC(i) (x - w + w * 2 * (float)(i) / 6)
    ink_begin(q); for (int i = 0; i <= 6; i++) ink_to(q, ACC(i), Y + (float)TOP(i)); for (int i = 6; i >= 0; i--) ink_to(q, ACC(i), Y + (float)LOW(i)); jl_fill(q, JL_PK, 3); for (int i = 1; i < 6; i++) LINE(q, 2.6f, JL_INK, ACC(i), Y + (float)TOP(i), ACC(i), Y + (float)LOW(i));
#undef TOP
#undef LOW
#undef ACC
    for (int e = -1; e <= 1; e += 2) { jl_box(q, x + (float)e * w - (e < 0 ? 20 : 0), Y - 29, 20, 64, 6, e < 0 ? JL_LI : JL_MI, 3); for (int i = 0; i < 3; i++) if (e < 0 || i != 1) jl_oval(q, x + (float)e * (w + 10), Y - 15 + (float)i * 18, 4.4f, 4.4f, 0, JL_CRM, 2.2f); } ink_bead(q, now, JH_PUMP, x + w + 10, Y + 3, 0, JL_INK); jl_name(q, JW_PUMP, CP_PUMP, x); }
  { const float x = JL_AT(5), h = 12 + 42 * makeup, r = 7 + 4 * makeup, sway = sinf(T), fx = x + 2 * sway, y = Y + 3 - h; PATH(q, x - 20, Y + 10, x + 20, Y + 10, x + 14, Y + 36, x - 14, Y + 36); jl_fill(q, JL_OR, 3); jl_box(q, x - 24, Y + 5, 48, 10, 4, JL_RD, 2.8f); ink_begin(q); ink_to(q, x, Y + 5); ink_bend(q, x, Y + 5, x + 5 * sway, Y + 5 - h * 0.5f, fx, Y + 5 - h, 7); jl_line(q, 0x4bb07affu, 3.6f, 4.4f); /* what the press took, the flower gives back */
    for (int i = 0; i < 3; i++) { const float u = (float)(i + 1) / 3.6f, w = in1(makeup * 4 - (float)i), e = i % 2 ? 1 : -1; if (w <= 0.1f) continue; jl_oval(q, x + e * 10.5f * w, Y + 5 - h * u - 5.8f * w, 13 * w + 1, 6.5f * w + 1, -0.5f * e, 0x6fd08effu, 2.8f); } for (int i = 0; i < 6; i++) { const float a = (float)i / 6 * TAU + 0.2f * sway; jl_oval(q, fx + r * 1.15f * cosf(a), y + r * 1.15f * sinf(a), r * 0.8f, r * 0.8f, 0, JL_CRM, 2.6f); } ink_bead(q, now, JH_MAKEUP, fx, y, 0, JL_INK); jl_name(q, JW_MAKEUP, CP_MAKEUP, x); }
  { const float x = JL_AT(6), y = Y + 16 - 46 * mix; PATH(q, x - 25, Y - 30, x + 25, Y - 30, x + 18, Y + 16, x - 18, Y + 16); const int first = q->first, n = to->corners - first; ink_fill(q, 0xdff7f2ffu)->j = n; agm_window(to, first)->j = n; ink_begin(q); ink_to(q, x - 30, Y + 20); for (int i = 0; i <= 8; i++) ink_to(q, x - 28 + (float)i * 7, y + 2.6f * sinf(T * 5 + (float)i)); ink_to(q, x + 30, Y + 20); ink_fill(q, JL_LI); agm_back(to); { agm_draw *l = agm_line(to, first, 3.4f, JL_INK); l->j = n; l->flags |= AGM_CLOSED; } /* a blender */
    jl_box(q, x - 28, Y - 38, 56, 10, 5, JL_RD, 2.8f); jl_box(q, x - 22, Y + 15, 44, 22, 6, JL_TE, 3); { const float k = mix > 0 ? cosf(T * 7) : 1; LINE(q, 3.4f, JL_INK, x - 12 * k, Y + 7, x, Y + 12, x + 12 * k, Y + 7); } jl_oval(q, x, Y + 26, 5, 5, 0, JL_CRM, 2.4f); ink_bead(q, now, JH_MIX, x, maxf(Y - 20, minf(Y + 6, y)), 0, JL_INK); jl_name(q, JW_MIX, CP_MIX, x); }
  { static const int H[7][2] = { { JH_ATTACK, CP_ATTACK }, { JH_RELEASE, CP_RELEASE }, { JH_KNEE, CP_KNEE }, { JH_PUNCH, CP_PUNCH }, { JH_PUMP, CP_PUMP }, { JH_MAKEUP, CP_MAKEUP }, { JH_MIX, CP_MIX } }; for (int i = 0; i < 7; i++) agm_handle(to, H[i][0], JL_AT(i) - 66, 490, 132, 146, H[i][1], -1); }
}
#endif
