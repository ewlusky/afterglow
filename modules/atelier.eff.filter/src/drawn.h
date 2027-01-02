/* drawn.h - the Filter's face, drawn by the module (agm.h, "A face the module draws itself").
 *
 * Cut paper with the light behind it. Thirty-one strips from the low tones to the high ones: each stands as high as the filter lets that pitch
 * through, and glows as loud as that pitch comes in (view 65..126, src/face.h). A fox walks on them at the Cutoff, and is carried up by
 * the Resonance it makes. In the tree hangs a lantern: how far it swings is Wobble, and its string is the Rate, for a longer pendulum
 * goes slower. In front: a tag with the Type on it, a fire (Drive), a sunflower that lifts its head when you play loud (Follow) and a jar
 * of fireflies (Mix).
 * SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky). */
#ifndef FL_DRAWN_H
#define FL_DRAWN_H
#include "ink.h"

enum { FX_DUSK, FX_MOUNT };
enum { FW_RES, FW_WOBBLE, FW_RATE, FW_TYPE, FW_DRIVE, FW_FOLLOW, FW_MIX, FW_50, FW_200, FW_1K, FW_5K };
enum { FH_FOX, FH_LAMP, FH_TYPE, FH_TYPE_BACK, FH_DRIVE, FH_FOLLOW, FH_MIX };
#define FX_NITE 0x0e1533ffu
#define FX_CRM 0xfff3daffu
#define FX_SUN 0xffc88affu
#define FX_BY 470.0f
#define FX_W 24.2f                                                                   /* a strip */
static const ink_row FX_ROW[FL_ROWS] = { { 0, 14, 0, 1 }, { 20, 15000, 1, 0 }, { 0, 100, 0, 0 }, { 0, 24, 0, 0 }, { 0.2, 20, 0, 0 }, { -1, 1, 0, 0 }, { -1, 1, 0, 0 }, { 0, 100, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 1 }, { 0, 1, 0, 1 }, { 10, 11859.3, 1, 0 }, { 10, 11859.3, 1, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { 0.05, 12, 1, 0 }, { 0, 1, 0, 1 }, { -1, 1, 0, 0 }, { 0, 1, 0, 0 }, { -24, 12, 0, 0 } };
static const uint32_t FX_LAMP[12] = { 0xff5a3cffu, 0xff7a3affu, 0xff9a3effu, 0xffb94affu, 0xffd86affu, 0xffefb0ffu, 0xeaf6ffffu, 0xbfe6ffffu, 0x8ccbffffu, 0x7aa6ffffu, 0x8f86ffffu, 0xb07affffu };
typedef struct { int type; float t, h[FL_BANDS], l[FL_BANDS], x, y, run, side, cut, res, wobble, string, swing, drive, loud, follow, head, mix, nudge; } fx_seen;

static float fx_x(float hz) { return 58 + FX_W * FL_BANDS * logf(hz / 20) / logf(750); }
static float fx_top(const fx_seen *s, int b) { return FX_BY - 34 - 370 * s->h[b]; }
static float fx_hill(const fx_seen *s, float x) { const float k = maxf(0, minf(FL_BANDS - 1, (x - 58) / FX_W - 0.5f)); const int i = k < FL_BANDS - 2 ? (int)k : FL_BANDS - 2; return mixf(fx_top(s, i), fx_top(s, i + 1), k - (float)i); }
static void fx_name(ink *q, int word, int row, float x) { ink_word(q, word, x, 597, 16, FX_SUN, FX_NITE, AGM_CENTER); ink_value(q, row, x, 618, 19, FX_CRM, FX_NITE, AGM_CENTER); }

static void fx_leg(ink *q, float u, float s) { PATH(q, u - 4, -20, u + 4, -20, u + 2 + s, -1, u - 4 + s, -1); ink_cut(q, 0xb4472affu, 0, 0, 4, 0, 0); }
static void fx_fox(ink *q, fx_seen *s, const agm_look *now, float a) {
  const ink_sheet was = q->m; const float T = s->t, w = 9 * sinf(T * 16) * s->run; const uint32_t c = 0xf4873cffu, sun = 0xffd9a0e6u, white = 0xfff0d8ffu;
  sheet_move(q, s->x, s->y + 2); sheet_turn(q, a); sheet_grow(q, s->side * 1.12f, 1.12f); const ink_sheet fox = q->m; fx_leg(q, -20, w); fx_leg(q, 14, -w);
  sheet_move(q, -30, -28); sheet_turn(q, 0.22f * sinf(T * 1.9f) - 0.25f); ink_begin(q); ink_to(q, 4, 4); ink_curve(q, 4, 4, -22, 12, -46, -4, -44, -32, 9); ink_curve(q, -44, -32, -30, -22, -8, -22, 6, -8, 8); ink_cut(q, c, sun, 3, 14, 8, 3.5f); ink_begin(q); ink_to(q, -33, -8); ink_bend(q, -33, -8, -46, -18, -44, -32, 5); ink_bend(q, -44, -32, -36, -25, -25, -20, 4); ink_cut(q, white, 0xffffffe6u, 3, 3, 0, 0); q->m = fox;
  ink_begin(q); ink_to(q, -34, -20); ink_curve(q, -34, -20, -34, -44, -6, -40, 16, -42, 9); ink_curve(q, 16, -42, 32, -40, 28, -16, 18, -14, 7); ink_curve(q, 18, -14, 0, -9, -30, -8, -34, -20, 8); ink_cut(q, c, sun, 3, 14, 8, 3.5f); fx_leg(q, -26, -w); fx_leg(q, 20, w); ink_bead(q, now, FH_FOX, -6, -27, 0, FX_NITE);
  sheet_move(q, 24, -44 + 1.2f * sinf(T * 2)); sheet_turn(q, -0.08f + 0.06f * sinf(T * 1.1f)); PATH(q, -9, -10, -12, -32, 4, -16); ink_cut(q, 0xb4472affu, 0, 0, 4, 0, 0);
  ink_begin(q); ink_to(q, -14, -8); ink_bend(q, -14, -8, 0, -22, 15, -10, 6); ink_to(q, 32, 5); ink_bend(q, 32, 5, 14, 15, -4, 11, 5); ink_bend(q, -4, 11, -16, 6, -14, -8, 4); ink_cut(q, c, sun, 3, 14, 8, 3.5f); ink_begin(q); ink_to(q, 8, 6); ink_to(q, 31, 5); ink_bend(q, 31, 5, 14, 15, -4, 11, 5); ink_cut(q, white, 0, 0, 2, 0, 0);
  PATH(q, 2, -13, 10, -34, 17, -9); ink_cut(q, c, sun, 3, 5, 0, 0); ink_oval(q, 31, 5, 3.2f, 3.2f, 0, FX_NITE, 0); ink_oval(q, 12, -2, 2.2f, 2.9f, 0, FX_NITE, 0); q->m = was;
}

static void fx_tree(ink *q, fx_seen *s, const agm_look *now) {
  const ink_sheet was = q->m; const float T = s->t; const uint32_t r = 0x51609ce6u;
  ink_begin(q); ink_to(q, 930, 650); ink_bend(q, 930, 650, 946, 340, 960, 90, 8); ink_bend(q, 960, 90, 900, 72, 800, 96, 7); ink_bend(q, 800, 96, 900, 52, 962, 58, 7); ink_to(q, 972, -10); ink_to(q, 1010, -10); ink_to(q, 1010, 650); ink_cut(q, 0x1a2149ffu, r, 3, 14, 8, 3.5f);
  for (int i = 0; i < 11; i++) { static const uint32_t C[3] = { 0x27315fffu, 0x1f3a5cffu, 0x31305fffu }; const float I = (float)i, u = I / 10; sheet_move(q, 806 + u * 190, 88 - 26 * sinf(u * 2.4f) + (float)(i * 7 % 5) * 5); sheet_turn(q, fmodf(I * 1.9f, 3) - 1.2f + 0.12f * sinf(T * 1.1f + I)); ink_begin(q); ink_to(q, 0, 0); ink_bend(q, 0, 0, 20, -15, 44, 0, 6); ink_bend(q, 44, 0, 20, 13, 0, 0, 6); ink_cut(q, C[i % 3], r, 3, 8, 4, 0); q->m = was; }
  const float a = s->wobble * 0.5f * sinf(s->swing), x = 866 + s->string * sinf(a), y = 96 + s->string * cosf(a); LINE(q, 2.4f, 0xc9a06affu, 866, 82, x, y);
  { static const float R[3] = { 74, 54, 38 }; for (int i = 0; i < 3; i++) ink_oval(q, x, y + 20, R[i], R[i], 0, faint(0xffbe5affu, 0.10f + 0.05f * sinf(T * 3)), 0); }
  sheet_move(q, x, y); sheet_turn(q, -a * 0.8f); PATH(q, -9, 0, 9, 0, 20, 15, 14, 40, -14, 40, -20, 15); ink_cut(q, 0xffb54affu, 0xfff3c4e6u, 3, 9, 5, 0); PATH(q, -5, 13, 5, 13, 9, 20, 6, 34, -6, 34, -9, 20); ink_cut(q, 0xffe9a0ffu, 0, 0, 2, 0, 0); PATH(q, -12, -5, 12, -5, 9, 3, -9, 3); ink_cut(q, 0x7c3a35ffu, 0xd98a5ae6u, 3, 3, 0, 0); ink_bead(q, now, FH_LAMP, 0, 24, 0, FX_NITE); q->m = was;
  ink_pair(q, FW_WOBBLE, FL_WOBBLE, 900, 390, 16, FX_CRM, FX_CRM, FX_NITE); ink_pair(q, FW_RATE, FL_WRATE, 892, 412, 16, FX_SUN, FX_SUN, FX_NITE); agm_handle(q->to, FH_LAMP, x - 36, y - 12, 72, 68, FL_WOBBLE, FL_WRATE);
}

/* what a type does to a sound, as one small line: u from low to high */
static float fx_shape(int t, float u) {
  const float l = u < 0.5f ? 0 : -(u - 0.5f), h = u > 0.5f ? 0 : -(0.5f - u), b = -fabsf(u - 0.5f);
  switch (t) { case 0: case 7: return l * 2.2f; case 1: case 10: return l * 3.6f; case 2: case 8: return b * 2.4f; case 3: return -expf(-(u - 0.5f) * (u - 0.5f) * 160) * 1.1f; case 4: case 9: return h * 2.2f; case 5: case 12: return h * 3.6f; case 6: return -0.5f - 0.5f * cosf(u * 22); case 11: return b * 3.8f; case 13: return tanhf((u - 0.5f) * 9) * 0.5f - 0.5f; default: return -0.5f + 0.5f * sinf((u - 0.5f) * 16); }
}
static void fx_front(ink *q, fx_seen *s, const agm_look *now) {
  const float Y = 574, T = s->t; const ink_sheet was = q->m; agm_list *to = q->to;
  { const float x = 150; /* Type: a tag on a string. Its left end goes back, the rest goes on */
    sheet_move(q, x, 548); sheet_turn(q, 0.015f * sinf(T * 0.9f) + 0.07f * s->nudge * sinf(T * 34)); PATH(q, -104, -31, 92, -31, 106, 0, 92, 31, -104, 31, -116, 0); ink_cut(q, 0xe9b070ffu, 0xfff0cfe6u, 3, 14, 8, 4); PATH(q, -96, -24, 88, -24, 99, 0, 88, 24, -96, 24); ink_cut(q, 0xffe2b4ffu, 0, 0, 3, 0, 0);
    ink_begin(q); for (int i = 0; i <= 36; i++) { const float u = (float)i / 36; ink_to(q, -86 + u * 54, -13 - 26 * maxf(-1, minf(0.1f, fx_shape(s->type, u)))); } ink_line(q, 3.4f, 0xb4472affu); const float *m = &q->m.a; (void)m; agm_value(to, FL_TYPE, x - 24, 534, 112, 32, 19, 0x4a2340ffu, AGM_CENTER); q->m = was;
    ink_word(q, FW_TYPE, x, 598, 16, FX_SUN, FX_NITE, AGM_CENTER); agm_handle(to, FH_TYPE_BACK, 32, 512, 74, 100, FL_TYPE, -1); agm_handle(to, FH_TYPE, 106, 512, 152, 100, FL_TYPE, -1)->flags = AGM_STEPS; }
  { const float x = 372, p = s->drive; static const uint32_t C[3] = { 0xc9402cffu, 0xf4873cffu, 0xffd35effu }; static const float Z[3] = { 1, 0.74f, 0.46f }, F[3] = { 0, 1.3f, 2.6f }; /* Drive: a fire, hotter and taller */
    for (int i = 0; i < 2; i++) ink_oval(q, x, Y - 28, (i ? 46 : 62) * (0.8f + 0.5f * p), (i ? 46 : 62) * (0.8f + 0.5f * p), 0, faint(0xff8c3cffu, 0.07f + 0.10f * p), 0);
    for (int i = 0; i < 3; i++) { const float z = Z[i], h = (30 + 52 * p) * z * (1 + 0.10f * sinf(T * 7 + F[i]) + 0.10f * s->loud * p), w = (17 + 12 * p) * z, b = 3 * sinf(T * 5 + F[i]), y = Y - 2 * (float)i; ink_begin(q); ink_to(q, x - w, y); ink_curve(q, x - w, y, x - w * 1.5f, Y - h * 0.45f, x - w * 0.2f + b, Y - h * 0.55f, x + b * 2, Y - h, 8); ink_curve(q, x + b * 2, Y - h, x + w * 0.5f + b, Y - h * 0.6f, x + w * 1.5f, Y - h * 0.4f, x + w, y, 8); ink_cut(q, C[i], i ? 0 : 0xff9a5ae6u, 3, 6, 0, 0); }
    for (int e = -1; e <= 1; e += 2) { const float E = (float)e; PATH(q, x - 30 * E, Y + 5, x + 28 * E, Y - 7, x + 30 * E, Y, x - 28 * E, Y + 12); ink_cut(q, 0x6b3340ffu, 0xb0705ae6u, 3, 5, 0, 0); } ink_bead(q, now, FH_DRIVE, x, Y + 2, 0, FX_NITE); fx_name(q, FW_DRIVE, FL_DRIVE, x); agm_handle(to, FH_DRIVE, 308, 490, 128, 140, FL_DRIVE, -1); }
  { const float x = 548, p = s->follow, a = s->head, hx = x + 34 * sinf(a * 1.1f), hy = Y - 62 - 18 * a; /* Follow: the flower lifts its head when you play loud, or hangs it */
    ink_begin(q); ink_to(q, x - 6, Y + 8); ink_bend(q, x - 6, Y + 8, x - 10, Y - 34, hx, hy, 9); ink_line(q, 11, 0x0304124cu); ink_line(q, 6, 0x3e7a62ffu);
    for (int e = -1; e <= 1; e += 2) { const float E = (float)e; sheet_move(q, x - 7, Y - 20); sheet_turn(q, E * 0.7f + (e < 0 ? TAU / 2 : 0) - 0.25f * a * E); ink_begin(q); ink_to(q, 0, 0); ink_bend(q, 0, 0, 14, -12, 32, 0, 6); ink_bend(q, 32, 0, 14, 10, 0, 0, 6); ink_cut(q, 0x4e9a74ffu, 0xb6e6b0e6u, 3, 6, 0, 0); q->m = was; }
    sheet_move(q, hx, hy); sheet_turn(q, -a * 0.5f + 0.05f * sinf(T)); const ink_sheet head = q->m; for (int i = 0; i < 11; i++) { sheet_turn(q, (float)i / 11 * TAU + 0.1f * a); const float top = -32 - 6 * fabsf(p); ink_begin(q); ink_to(q, -6, 0); ink_bend(q, -6, 0, -9, -24, 0, top, 5); ink_bend(q, 0, top, 9, -24, 6, 0, 5); ink_cut(q, p < -0.004f ? 0x7aa6ffffu : 0xffc247ffu, p < -0.004f ? 0xd6e6ffe6u : 0xfff3c4e6u, 3, 4, 0, 0); q->m = head; }
    ink_oval(q, 0, 0, 15.5f, 15.5f, 0, 0x03041255u, 0); ink_oval(q, 0, 0, 13, 13, 0, 0x7c3a35ffu, 0); ink_bead(q, now, FH_FOLLOW, 0, 0, 0, FX_NITE); q->m = was;
    ink_word(q, FW_FOLLOW, x, 597, 16, FX_SUN, FX_NITE, AGM_CENTER); ink_number(q, floorf(now->row[FL_FOLLOW] * 100 + 0.5f), AGM_AS_SEMIS, x, 618, 19, FX_CRM, FX_NITE, AGM_CENTER); agm_handle(to, FH_FOLLOW, 484, 476, 128, 154, FL_FOLLOW, -1); }
  { const float x = 712, n = s->mix * 14; /* Mix: fireflies in a jar */
    ink_begin(q); ink_to(q, x - 22, Y - 62); ink_to(q, x + 22, Y - 62); ink_bend(q, x + 22, Y - 62, x + 34, Y - 54, x + 34, Y - 38, 4); ink_to(q, x + 32, Y); ink_bend(q, x + 32, Y, x + 30, Y + 10, x + 20, Y + 10, 4); ink_to(q, x - 20, Y + 10); ink_bend(q, x - 20, Y + 10, x - 30, Y + 10, x - 32, Y, 4); ink_to(q, x - 34, Y - 38); ink_bend(q, x - 34, Y - 38, x - 34, Y - 54, x - 22, Y - 62, 4); ink_cut(q, 0x24406effu, 0xa9d6f2e6u, 3, 10, 5, 0);
    for (int i = 0; i < 14; i++) { const float on = in1(n - (float)i), r = 0.3f + 0.07f * (float)(i * 37 % 10), fx = x + 24 * r * sinf(T * floorf((0.7f + r) * 100) / 100 + (float)i * 2.4f), fy = Y - 26 + 25 * cosf(T * floorf((0.5f + r * 0.8f) * 100) / 100 + (float)i * 1.7f); if (on <= 0) continue; ink_oval(q, fx, fy, 8, 8, 0, faint(0xffe27affu, 0.25f * on), 0); q->seen = on; PATH(q, fx - 4, fy, fx, fy - 4, fx + 4, fy, fx, fy + 4); ink_cut(q, 0xfff0a0ffu, 0, 0, 2, 0, 0); q->seen = 1; }
    PATH(q, x - 25, Y - 72, x + 25, Y - 72, x + 25, Y - 60, x - 25, Y - 60); ink_cut(q, 0xc9573cffu, 0xffb48ae6u, 3, 5, 0, 0); ink_bead(q, now, FH_MIX, x, Y - 66, 0, FX_NITE); fx_name(q, FW_MIX, FL_MIX, x); agm_handle(to, FH_MIX, 652, 490, 120, 140, FL_MIX, -1); }
}

static void fx_draw(void *keep, const agm_look *now, agm_list *to) {
  fx_seen *s = (fx_seen *)keep; ink pen = ink_on(to), *q = &pen; const float dt = now->step, *view = now->view; const agm_finger *f; const int first = s->side == 0;
#define HOLD(handle, which, row, right, up) ink_hold(now, to, FX_ROW, handle, which, row, right, up)
  const float cut = row_of(&FX_ROW[FL_CUTOFF], HOLD(FH_FOX, 0, FL_CUTOFF, FX_W * FL_BANDS, 0)); near(&s->res, HOLD(FH_FOX, 1, FL_RES, 0, 260), now, 0.05f);
  float wobble = now->row[FL_WOBBLE]; if ((f = agm_held(now, FH_LAMP))) agm_set(to, FL_WOBBLE, wobble = in1(f->was[0] + (fabsf(f->x - 866) - fabsf(f->x0 - 866)) / 110)); const float rate = HOLD(FH_LAMP, 1, FL_WRATE, 0, 154);
  near(&s->drive, HOLD(FH_DRIVE, 0, FL_DRIVE, 200, 200), now, 0.06f); near(&s->follow, 2 * HOLD(FH_FOLLOW, 0, FL_FOLLOW, 220, 220) - 1, now, 0.06f); near(&s->mix, HOLD(FH_MIX, 0, FL_MIX, 200, 200), now, 0.06f);
#undef HOLD
  int type = (int)(now->row[FL_TYPE] + 0.5f); type = type < 0 ? 0 : type > 14 ? 14 : type; if ((f = agm_held(now, FH_TYPE_BACK))) agm_set(to, FL_TYPE, (float)(((int)(f->was[0] + 0.5f) + 14) % 15));
  if (!first && type != s->type) s->nudge = 1; s->type = type; s->nudge = now->calm ? 0 : s->nudge * expf(-dt / 0.18f);
  if (!now->calm) { s->t = fmodf(s->t + dt, 100 * TAU); s->swing = fmodf(s->swing + dt * TAU * minf(4, row_of(&FX_ROW[FL_WRATE], rate)), TAU); } const float T = s->t;
  near(&s->wobble, wobble, now, 0.06f); near(&s->string, mixf(212, 58, rate), now, 0.07f); near(&s->loud, in1(view[64] * 0.8f), now, 0.06f); near(&s->head, s->follow * s->loud, now, 0.07f);
  int heard = 0; for (int b = 0; b < FL_BANDS; b++) if (view[65 + b] > 0) heard = 1;
  /* (before anything is heard nobody has said how high the strips stand: then they are a low hill) */
  for (int b = 0; b < FL_BANDS; b++) { near(&s->h[b], heard ? view[65 + b] : 0.45f, now, 0.13f); near(&s->l[b], view[96 + b], now, 0.07f); }

  agm_picture(to, FX_DUSK, 0, 0, 1000, 640, 1);
  for (int b = 0; b < FL_BANDS; b++) {
    const float B = (float)b, x = 58 + B * FX_W, y = fx_top(s, b), nl = b ? fx_top(s, b - 1) : y, nr = b < FL_BANDS - 1 ? fx_top(s, b + 1) : y, tl = maxf(-9, minf(9, (nl - y) * 0.1f)), tr = maxf(-9, minf(9, (nr - y) * 0.1f)), w = FX_W - 1.5f, l = s->l[b] * in1(s->h[b] * 1.9f), y1 = y + tl + 2 * sinf(B * 3.1f), y3 = y + tr + 2 * sinf(B * 3.1f + 3.1f); const uint32_t c = ramp(FX_LAMP, 12, B / (FL_BANDS - 1));
    PATH(q, x, FX_BY + 20, x, y1, x + w * 0.5f, y - 2, x + w, y3, x + w, FX_BY + 20); ink_line(q, 7, 0x06041859u)->flags |= AGM_CLOSED; ink_run(q, blend(0x2a1a38ffu, c, 0.30f + 0.70f * l), 0, FX_BY, blend(0x2a1a38ffu, c, 0.16f + 0.52f * l), 0, y);
    LINE(q, 2, faint(blend(c, 0xffffffffu, 0.25f + 0.4f * l), 0.45f + 0.5f * l), x + 1, y1 + 1, x + w * 0.5f, y - 1, x + w - 1, y3 + 1);
  }
  agm_picture(to, FX_MOUNT, 0, 0, 1000, 640, 1); fx_tree(q, s, now); fx_front(q, s, now);
  { static const float F[4] = { 50, 200, 1000, 5000 }; for (int i = 0; i < 4; i++) ink_word(q, FW_50 + i, fx_x(F[i]), FX_BY + 14, 16, 0xf2b98affu, FX_NITE, AGM_CENTER); }
  const float was = s->x, x = near(&s->x, fx_x(cut), now, 0.06f), speed = dt > 0 && !first ? (x - was) / dt : 0; if (first) s->side = 1; if (fabsf(speed) > 14) s->side = speed > 0 ? 1 : -1; near(&s->run, in1(fabsf(speed) / 240), now, 0.07f);
  near(&s->y, fx_hill(s, x), now, 0.05f); const float a = atan2f(fx_hill(s, x + 22) - fx_hill(s, x - 22), 44); fx_fox(q, s, now, maxf(-0.6f, minf(0.6f, a)) * 0.7f);
  const float lx = maxf(120, minf(716, x)), ly = maxf(52, s->y - 104); ink_value(q, FL_CUTOFF, lx, ly, 22, FX_CRM, FX_NITE, AGM_CENTER); ink_pair(q, FW_RES, FL_RES, lx + 20, ly + 22, 16, FX_SUN, FX_SUN, FX_NITE); agm_handle(to, FH_FOX, x - 46, s->y - 84, 92, 92, FL_CUTOFF, FL_RES); (void)T;
}
#endif
