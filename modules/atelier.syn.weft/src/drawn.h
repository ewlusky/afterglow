/* drawn.h - Weft's face, drawn by the module (agm.h, "A face the module draws itself").
 *
 * Embroidery on felt. The threads that hang down are the first sound from its beginning to its end, the ones that run across the second;
 * each shines as bright as the sound is there, and glints where a piece was just cut from it. A button is sewn on where they cross: one
 * drags it (Across, Up) and the sound travels, the threads are pulled along and tremble as loud as it sounds, and a small yellow bead shows
 * where the newest note really is. The spools choose the two sounds (tap), a zip lets the sound out (Tone), one ball of yarn grows as the
 * other is used up (Blend). Below is how the pieces are sewn together: swatches that overlap (Hold), stitches short or long (Grain),
 * buttons strewn about (Scatter), two cords (Weave) and a butterfly (Drift). view: 0 to 101, SPEC.md.
 * SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky). */
#ifndef WF_DRAWN_H
#define WF_DRAWN_H
#include "ink.h"

enum { CL_FELT };
enum { CW_ACROSS, CW_UP, CW_FIRST, CW_SECOND, CW_TONE, CW_BLEND, CW_HOLD, CW_GRAIN, CW_SCATTER, CW_WEAVE, CW_DRIFT };
enum { CH_BUTTON, CH_FIRST, CH_SECOND, CH_TONE, CH_BLEND, CH_HOLD, CH_GRAIN, CH_SCATTER, CH_WEAVE, CH_DRIFT };
#define CL_CRM 0xfff0d2ffu
#define CL_INK 0x1e1638ffu
#define CL_LATE 0xf7c79affu
#define CL_DARK 0x08041866u                                                          /* a shadow on the felt */
#define CL_WHITE 0xffffffffu
#define CL_X 252.0f                                                                  /* the cloth */
#define CL_Y 84.0f
#define CL_W 496.0f
#define CL_H 404.0f
#define CL_N 48
static const uint32_t CL_THREAD[8] = { 0xff86aeffu, 0xf39a4affu, 0x7bddeaffu, 0xf6cf57ffu, 0xb39bffffu, 0x5f97eeffu, 0xb4e858ffu, 0x4ccdb0ffu };
static const uint32_t CL_ALONG[8][2] = { { 0xff6fa0ffu, 0xffc27affu }, { 0xf0784affu, 0xffd86affu }, { 0x58c8f0ffu, 0xb8f4d8ffu }, { 0xf2a93effu, 0xfff08affu }, { 0x9a7bffffu, 0xf29be0ffu }, { 0x4a7cf0ffu, 0x6fe0e8ffu }, { 0x7fdc5affu, 0xf4f06affu }, { 0x2fb8b0ffu, 0x9be88fffu } };
static const ink_row CL_ROW[K_N] = { { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { 0, 7, 0, 1 }, { 0, 7, 0, 1 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { 20, 500, 1, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { -24, 24, 0, 0 }, { -24, 24, 0, 0 }, { 0.004, 4, 1, 0 }, { 0.05, 6, 1, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 } };
typedef struct { float t, beat, loud, x, y, vx, vy, a, b, over, nx, ny, turn[2], tone, blend, hold, grain, scatter, weave, drift, lit[2][CL_N]; int woke; } cl_seen;

static void cl_name(ink *q, int word, int row, float x, float y) { ink_word(q, word, x, y, 16, CL_LATE, CL_INK, AGM_CENTER); ink_value(q, row, x, y + 21, 18, CL_CRM, CL_INK, AGM_CENTER); }
static uint32_t cl_along(int k, float u, int pale) { const uint32_t c = blend(CL_ALONG[k][0], CL_ALONG[k][1], u); return pale ? blend(c, CL_WHITE, 0.34f) : c; }
/* stitches along the path: so long in, so long under */
static void cl_sew(ink *q, uint32_t c, float w, float in, float under) { agm_draw *l = ink_line(q, w, c); l->p[0] = in * sheet_size(q); l->p[1] = under * sheet_size(q); }
/* a cord along the path: dark edge, body, and the light on its twist */
static void cl_yarn(ink *q, uint32_t c, float w, int twist) {
  const int first = q->first, n = q->to->corners - first; const float k = sheet_size(q); agm_line(q->to, first, (w + 4) * k, faint(0x0e082273u, q->seen))->j = n; agm_line(q->to, first, w * k, faint(c, q->seen))->j = n;
  if (twist) { agm_draw *l = agm_line(q->to, first, w * 0.5f * k, faint(blend(c, CL_WHITE, 0.45f), q->seen)); l->j = n; l->p[0] = 2 * k; l->p[1] = w * 0.95f * k; l->flags &= ~(uint32_t)AGM_ROUND; }
}
#define YARN(q, c, w, twist, ...) do { PATH(q, __VA_ARGS__); cl_yarn(q, c, w, twist); } while (0)
static void cl_disc(ink *q, float x, float y, float r, uint32_t c) { ink_oval(q, x, y, r, r, 0, c, 0); }
/* an open ring or a part of one, as a cord */
static void cl_loop(ink *q, uint32_t c, float w, float x, float y, float rx, float ry) { ink_begin(q); ink_arc(q, x, y, rx, ry, 0, TAU, 16); cl_yarn(q, c, w, 0); }

/* the eight sounds, each a small stitched sign */
static void cl_sign(ink *q, int k, float x, float y, uint32_t c, float T) {
  const float w = 3; const ink_sheet was = q->m; sheet_move(q, x, y);
  switch (k) {
    case CHOIR: cl_loop(q, c, w, 0, 0, 13, 15); cl_loop(q, c, w, 0, 4, 5, 6 + 2 * sinf(T * 3)); break;
    case BOWED: YARN(q, c, w, 0, -15, 12, 14, -15); YARN(q, c, w, 0, -10, 16, 18, -11); YARN(q, c, w, 0, -16, -9, 12, 15); break;
    case GLASS: YARN(q, c, w, 0, -11, -15, -8, 0, 0, 4, 8, 0, 11, -15); YARN(q, c, w, 0, 0, 4, 0, 15); YARN(q, c, w, 0, -8, 15, 8, 15); break;
    case PIPES: YARN(q, c, w, 0, -11, 14, -11, -4); YARN(q, c, w, 0, 0, 14, 0, -15); YARN(q, c, w, 0, 11, 14, 11, -8); break;
    case BELLS: YARN(q, c, w, 0, -13, 9, -9, 4, -8, -7, 0, -14, 8, -7, 9, 4, 13, 9, -13, 9); cl_loop(q, c, w, 3 * sinf(T * 2.4f), 14, 2.4f, 2.4f); break;
    case STORM: ink_begin(q); for (int i = 0; i <= 30; i++) { const float a = (float)i / 30 * TAU * 1.7f + T * 0.8f, r = 2 + (float)i * 0.47f; ink_to(q, r * cosf(a), r * sinf(a)); } cl_yarn(q, c, w, 0); break;
    case VOLTAGE: YARN(q, c, w, 0, -15, 8, -15, -10, -5, -10, -5, 8, 5, 8, 5, -10, 15, -10, 15, 8); break;
    default: { static const float R[4][2] = { { -10, -8 }, { 3, -12 }, { 11, 0 }, { -4, 6 } }; for (int i = 0; i < 4; i++) { const float d = fmodf(T * 16 + R[i][0] * 5 + R[i][1] * 3 + 120, 12) - 6; YARN(q, c, w, 0, R[i][0], R[i][1] + d - 4, R[i][0] - 1.5f, R[i][1] + d + 4); } }
  }
  q->m = was;
}
/* a spool with the sound's colour; it turns as the button moves */
static void cl_spool(ink *q, int which, int k, uint32_t c, float y, float turn, float T) {
  const float x = 122, w = 33, h = 38, m = y - 25;
  for (int s = -1; s <= 1; s += 2) { const float Y = m + (float)s * (h + 7) - 8; ink_round(q, x - 46, Y + 3, 92, 16, 8); ink_fill(q, CL_DARK); ink_round(q, x - 46, Y, 92, 16, 8); ink_fill(q, 0xd99a5cffu); ink_round(q, x - 40, Y + 3, 80, 4, 2); ink_fill(q, 0xf4c78cffu); }
  ink_round(q, x - w, m - h, 2 * w, 2 * h, 8); { const int first = q->first, n = q->to->corners - first; ink_fill(q, blend(c, CL_INK, 0.35f))->j = n; agm_window(q->to, first)->j = n; }
  for (int j = -1; j < 11; j++) { const float Y = m - h + (float)j * 8.6f + turn; LINE(q, 6.4f, blend(c, CL_WHITE, 0.08f), x - w - 2, Y + 4, x + w + 2, Y - 3); LINE(q, 1.8f, blend(c, CL_WHITE, 0.5f), x - w + 8, Y + 1, x - 2, Y - 1.5f); } agm_back(q->to);
  cl_disc(q, x, m, 24, CL_CRM); cl_sign(q, k, x, m, blend(c, CL_INK, 0.42f), T); ink_word(q, CW_FIRST + which, x, y + 44, 16, CL_LATE, 0, AGM_CENTER); ink_value(q, which ? K_SECOND : K_FIRST, x, y + 69, 23, CL_CRM, 0, AGM_CENTER);
}
static void cl_ball(ink *q, float x, float y, float r, uint32_t c, float turn) {
  cl_disc(q, x + 2, y + 5, r, CL_DARK); cl_disc(q, x, y, r, blend(c, CL_INK, 0.28f));
  for (int k = 0; k < 3; k++) { const float a = (float)k * 1.05f + turn, ca = cosf(a), sa = sinf(a); for (int i = -3; i <= 3; i++) { ink_begin(q); for (int n = 0; n <= 10; n++) { const float b = (i < 0 ? TAU / 2 : 0) + (float)n / 10 * TAU / 2, u = r * 0.93f * cosf(b), v = (fabsf((float)i) * r * 0.29f + 1) * sinf(b); ink_to(q, x + u * ca - v * sa, y + u * sa + v * ca); } ink_line(q, r * 0.13f, blend(c, CL_WHITE, 0.06f + 0.12f * (float)k)); } }
}

static void cl_draw(void *keep, const agm_look *now, agm_list *to) {
  cl_seen *s = (cl_seen *)keep; ink pen = ink_on(to), *q = &pen; const float *view = now->view, dt = now->step; if (!now->calm) s->t = fmodf(s->t + dt, 100 * TAU); const float T = s->t; const ink_sheet was = q->m;
#define HOLD(h, which, row, right, up) ink_hold(now, to, CL_ROW, h, which, row, right, up)
  const float ax = near(&s->x, HOLD(CH_BUTTON, 0, K_ACROSS, CL_W, 0), now, 0.05f), ay = near(&s->y, HOLD(CH_BUTTON, 1, K_UP, 0, CL_H), now, 0.05f), loud = near(&s->loud, view[98], now, 0.08f), over = near(&s->over, view[98] > 0.001f ? view[101] : 0.5f, now, 0.06f), bl = near(&s->blend, HOLD(CH_BLEND, 0, K_BLEND, 170, 170), now, 0.06f), A = 1 - bl * 0.8f, B = 0.2f + bl * 0.8f;
  const float tone = near(&s->tone, HOLD(CH_TONE, 0, K_TONE, 0, -122), now, 0.05f), hold = near(&s->hold, HOLD(CH_HOLD, 0, K_HOLD, 200, 200), now, 0.05f), grain = near(&s->grain, HOLD(CH_GRAIN, 0, K_GRAIN, 200, 200), now, 0.05f), scatter = near(&s->scatter, HOLD(CH_SCATTER, 0, K_SCATTER, 200, 200), now, 0.05f), weave = near(&s->weave, HOLD(CH_WEAVE, 0, K_WEAVE, 200, 200), now, 0.05f), drift = near(&s->drift, HOLD(CH_DRIFT, 0, K_DRIFT, 200, 200), now, 0.05f);
#undef HOLD
  if (!s->woke) { s->woke = 1; s->vx = ax; s->vy = ay; } s->turn[0] = fmodf(s->turn[0] + (ax - s->vx) * 90 + 86, 8.6f); s->turn[1] = fmodf(s->turn[1] + (ay - s->vy) * 90 + 86, 8.6f); s->vx = ax; s->vy = ay;
  int k1 = (int)(now->row[K_FIRST] + 0.5f), k2 = (int)(now->row[K_SECOND] + 0.5f); k1 = k1 < 0 ? 0 : k1 > 7 ? 7 : k1; k2 = k2 < 0 ? 0 : k2 > 7 ? 7 : k2; const int same = k1 == k2; const uint32_t c1 = CL_THREAD[k1], c2 = same ? blend(CL_THREAD[k2], CL_WHITE, 0.5f) : CL_THREAD[k2]; const float bx = CL_X + CL_W * ax, by = CL_Y + CL_H * (1 - ay);
  agm_picture(to, CL_FELT, 0, 0, 1000, 640, 1);
  ink_begin(q); ink_to(q, CL_X - 5, CL_Y + CL_H * 0.5f); ink_curve(q, CL_X - 5, CL_Y + CL_H * 0.5f, CL_X - 50, CL_Y + CL_H * 0.5f, 196, 404, 150, 404, 12); cl_yarn(q, c2, 5, 1); ink_begin(q); ink_to(q, 150, 110); ink_curve(q, 150, 110, 200, 20, 230, 54, CL_X + 20, 54, 14); cl_yarn(q, c1, 5, 1);
  ink_round(q, CL_X - 4, CL_Y - 2, CL_W + 14, CL_H + 12, 8); ink_fill(q, 0x0804186bu); ink_round(q, CL_X - 4, CL_Y - 6, CL_W + 8, CL_H + 10, 6); ink_fill(q, blend(0x171033ffu, blend(c1, c2, 0.5f), 0.26f));
  /* ---- the cloth: the button pulls the threads to itself, and they tremble as loud as it sounds ---- */
  const float cw = CL_W / CL_N, ch = CL_H / CL_N, on = 2 * cw * mixf(0.25f, 0.75f, over);
#define PULL(x, y) expf(-(((x) - bx) * ((x) - bx) + ((y) - by) * ((y) - by)) / 5200)
  for (int i = 0; i < CL_N; i++) {
    const float x = CL_X + ((float)i + 0.5f) * cw, l = near(&s->lit[0][i], in1(view[i] * 1.5f), now, 0.06f), L = l * A + 0.30f; const uint32_t c = cl_along(k1, (float)i / CL_N, 0); ink_begin(q);
    for (int j = 0; j <= 14; j++) { const float y = CL_Y + CL_H * (float)j / 14, g = PULL(x, y); ink_to(q, x - (x - bx) * 0.09f * g + loud * 3.2f * g * sinf(T * 23 + (float)i * 1.7f + (float)j * 0.4f), y); }
    const int first = q->first, n = to->corners - first; agm_draw *d = agm_line(to, first, cw * 0.9f, blend(0x2a1850ffu, c, 0.12f + 1.02f * L)); d->j = n; d->flags &= ~(uint32_t)AGM_ROUND; d = agm_line(to, first, 1.6f, faint(blend(c, CL_WHITE, 0.35f + 0.4f * l), 0.10f + 0.75f * in1(L))); d->j = n; d->flags &= ~(uint32_t)AGM_ROUND;
  }
  for (int i = 0; i < CL_N; i++) { /* over one and under one: every dash is where this thread lies on top */
    const float y = CL_Y + CL_H - ((float)i + 0.5f) * ch, l = near(&s->lit[1][i], in1(view[48 + i] * 1.5f), now, 0.06f), L = l * B + 0.30f; const uint32_t c = cl_along(k2, (float)i / CL_N, same); ink_begin(q);
    for (int j = -1; j < CL_N / 2 + 1; j++) { const float from = ((float)j * 2 - (i % 2 ? 1 : 0)) * cw - on / 2 + cw / 2, a = maxf(0, from), b = minf(CL_W, from + on); if (b - a < 0.5f) continue; for (int e = 0; e < 2; e++) { const float x = CL_X + (e ? b : a), g = PULL(x, y); ink_to(q, x, y - (y - by) * 0.09f * g + loud * 3.2f * g * sinf(T * 21 + (float)i * 1.3f + x * 0.0161f)); } }
    const int first = q->first, n = to->corners - first; agm_draw *d = agm_line(to, first, ch * 0.9f, blend(0x2a1850ffu, c, 0.12f + 1.02f * L)); d->j = n; d->flags = AGM_PAIRS; d = agm_line(to, first, 1.5f, faint(blend(c, CL_WHITE, 0.35f + 0.4f * l), 0.10f + 0.75f * in1(L))); d->j = n; d->flags = AGM_PAIRS;
  }
#undef PULL
  for (int i = 0; i < 24; i++) { const float x = CL_X + ((float)i + 0.5f) * CL_W / 24, d = 4 * sinf(T * 1.3f + (float)i * 0.5f), y = CL_Y + CL_H; LINE(q, 5, blend(0x1b1240ffu, cl_along(k1, (float)i / 24, 0), 0.85f), x, y + 2, x + d * 0.4f, y + 12, x + d, y + 21); }
  ink_round(q, CL_X - 22, CL_Y - 22, CL_W + 44, 22, 11); ink_fill(q, 0xb9783fffu); ink_round(q, CL_X - 14, CL_Y - 19, CL_W + 28, 5, 2.5f); ink_fill(q, 0xf0bc7effu); PATH(q, bx, CL_Y, bx, CL_Y + CL_H); cl_sew(q, faint(CL_CRM, 0.9f), 2, 5, 7); PATH(q, CL_X, by, CL_X + CL_W, by); cl_sew(q, faint(CL_CRM, 0.9f), 2, 5, 7);
  { const float h = in1(loud * 3), x = CL_X + CL_W * near(&s->nx, h > 0.03f ? view[96] : ax, now, 0.04f), y = CL_Y + CL_H * (1 - near(&s->ny, h > 0.03f ? view[97] : ay, now, 0.04f)); if (h > 0.03f) { q->seen = h; PATH(q, bx, by, x, y); cl_sew(q, 0xffe07affu, 2.4f, 4, 4); cl_disc(q, x, y, 8, CL_INK); cl_disc(q, x, y, 5.5f, 0xffe07affu); q->seen = 1; } } /* where the newest note really is */
  { const float r = agm_held(now, CH_BUTTON) ? 30 : 27, ty = by > CL_Y + 70 ? by - r - 15 : by + r + 17, tx = maxf(CL_X + 88, minf(CL_X + CL_W - 88, bx)); cl_disc(q, bx + 3, by + 6, r, 0x08041880u); cl_disc(q, bx, by, r, 0xff6f61ffu); ink_begin(q); ink_arc(q, bx, by, r - 3, r - 3, -2.7f, -0.9f, 10); ink_line(q, 3.4f, 0xffc0b0ffu); ink_oval(q, bx, by, r - 8, r - 8, 0, 0xc9453fffu, 3); for (int i = 0; i < 4; i++) cl_disc(q, bx + (i % 2 ? 8 : -8), by + (i / 2 ? 8 : -8), 3.2f, CL_INK);
    YARN(q, CL_CRM, 3, 0, bx - 8, by - 8, bx + 8, by + 8); YARN(q, CL_CRM, 3, 0, bx + 8, by - 8, bx - 8, by + 8); ink_bead(q, now, CH_BUTTON, bx, by, 0, CL_INK); ink_pair(q, CW_ACROSS, K_ACROSS, tx - 25, ty, 17, CL_CRM, CL_CRM, CL_INK); ink_pair(q, CW_UP, K_UP, tx + 50, ty, 17, CL_CRM, CL_CRM, CL_INK); agm_handle(to, CH_BUTTON, bx - 36, by - 36, 72, 72, K_ACROSS, K_UP); }
  cl_spool(q, 0, k1, c1, 134, s->turn[0], T); cl_spool(q, 1, k2, c2, 366, s->turn[1], T); agm_handle(to, CH_FIRST, 34, 46, 176, 186, K_FIRST, -1)->flags = AGM_STEPS; agm_handle(to, CH_SECOND, 34, 278, 176, 186, K_SECOND, -1)->flags = AGM_STEPS;
  { /* ---- Tone: a zip that lets the sound out ---- */
    static const uint32_t C[7] = { 0xff6a5affu, 0xff9a4effu, 0xffd45effu, 0xb4e858ffu, 0x4ccdb0ffu, 0x5f97eeffu, 0xb39bffffu }; const float x = 870, y0 = 40, y1 = 194, y = mixf(y0 + 18, y1 - 14, tone);
#define OPEN(u) (maxf(0, (y - (u)) / (y1 - y0)) * 58)
    PATH(q, x - OPEN(y0), y0, x, y, x + OPEN(y0), y0); agm_window(to, q->first); ink_box(q, x - 70, y0 - 2, 140, 170, C[2]); for (int i = 0; i < 7; i++) { const float a = -TAU / 4 + ((float)i - 3.5f) * 0.20f, b = a + 0.21f; PATH(q, x, y + 6, x + 260 * cosf(a), y + 260 * sinf(a), x + 260 * cosf(b), y + 260 * sinf(b)); ink_fill(q, C[i]); } agm_back(to);
    for (int i = 0; i < 20; i++) { const float u = y0 + (float)i * 8, o = OPEN(u) + 3; ink_box(q, x - o - 4, u, 8, 4.5f, 0xf4d9a4ffu); if (i < 19) ink_box(q, x + o - 4, u + 4, 8, 4.5f, 0xf4d9a4ffu); }
#undef OPEN
    ink_round(q, x - 7, y + 15, 14, 20, 6); ink_both(q, 0xf7b65effu, 2.5f, CL_INK); ink_round(q, x - 15, y - 11, 30, 28, 8); ink_both(q, 0xe8933affu, 2.5f, CL_INK); ink_bead(q, now, CH_TONE, x, y + 3, 0, CL_INK); cl_name(q, CW_TONE, K_TONE, 870, 223); agm_handle(to, CH_TONE, 790, 30, 160, 226, K_TONE, -1); }
  { /* ---- Blend: one ball of yarn grows as the other is used up ---- */
    const float r1 = mixf(44, 15, bl), r2 = mixf(15, 44, bl), y = 424, x1 = 832, x2 = 908; ink_begin(q); ink_to(q, x1, y - 2 * r1 + 6); ink_curve(q, x1, y - 2 * r1 + 6, x1 + 20, y - 2 * r1 - 22, x2 - 20, y - 2 * r2 - 22, x2, y - 2 * r2 + 6, 16); cl_yarn(q, blend(c1, c2, bl), 4, 1); cl_ball(q, x1, y - r1, r1, c1, bl * 5); cl_ball(q, x2, y - r2, r2, c2, bl * 5); ink_bead(q, now, CH_BLEND, x2, y - r2, 0, CL_INK); cl_name(q, CW_BLEND, K_BLEND, 870, 441); agm_handle(to, CH_BLEND, 790, 296, 160, 190, K_BLEND, -1); }
  /* ---- below: how the pieces are sewn together ---- */
  const float Y = 560;
  { const float d = mixf(32, 9, hold); for (int i = 0; i < 5; i++) { const float a = 116 + ((float)i - 2) * d, l = in1(0.55f + 0.45f * sinf(T * 2.2f - (float)i * 1.1f) * in1(loud * 3)), y = Y - 26 - 3 * l; ink_round(q, a - 13, y + 4, 26, 38, 6); ink_fill(q, CL_DARK); ink_round(q, a - 14, y, 26, 38, 6); ink_fill(q, blend(0x1b1240ffu, blend(c1, c2, (float)i / 4), 0.55f + 0.4f * l)); PATH(q, a - 10, y + 4, a + 8, y + 4, a + 8, y + 34, a - 10, y + 34, a - 10, y + 4); cl_sew(q, CL_CRM, 1.5f, 4, 3); if (i == 4) ink_bead(q, now, CH_HOLD, a - 1, y + 19, 0, CL_INK); } cl_name(q, CW_HOLD, K_HOLD, 116, 594); }
  { const float x = 308, d = mixf(5, 64, grain), all = d + 9; for (int e = -1; e <= 1; e += 2) { const float y = Y - 4 + (float)e * 9, o = fmodf(T * 14 - (float)e * d * 0.25f + 4 * all, all); ink_begin(q); for (int i = -1; i < 24; i++) { const float u = x - 74 + o + (float)i * all, a = maxf(x - 74, u), b = minf(x + 56, u + d); if (b - a > 0.5f) { ink_to(q, a, y); ink_to(q, b, y); } } if (to->corners > q->first) ink_line(q, 7, e < 0 ? c1 : c2)->flags = AGM_PAIRS; }
    LINE(q, 4, 0xe8eef8ffu, x + 52, Y - 4, x + 80, Y - 4); ink_bead(q, now, CH_GRAIN, x + 56, Y - 4, 0, CL_INK); cl_name(q, CW_GRAIN, K_GRAIN, x, 594); }
  { const float x = 500; uint32_t dice = 3; const uint32_t C[4] = { c1, c2, 0xffd45effu, 0xff6f61ffu }; float mx = x, my = Y; for (int i = 0; i < 9; i++) { const float u = chance(&dice) * 2 - 1, w = chance(&dice) * 2 - 1, X = x + (float)(i % 3 - 1) * 26 + scatter * (48 * u + 4 * sinf(T * 1.3f + (float)i)), Z = Y - 7 + (float)(i / 3 - 1) * 19 + scatter * (18 * w + 3 * cosf(T * 1.1f + (float)i * 2)); if (i == 4) { mx = X; my = Z; continue; } cl_disc(q, X + 1.5f, Z + 3, 7.5f, CL_DARK); cl_disc(q, X, Z, 7.5f, C[i % 4]); cl_disc(q, X - 2.4f, Z, 1.5f, CL_INK); cl_disc(q, X + 2.4f, Z, 1.5f, CL_INK); } ink_bead(q, now, CH_SCATTER, mx, my, 0, CL_INK); cl_name(q, CW_SCATTER, K_SCATTER, x, 594); }
  { const float x = 692, h = 3 + 20 * weave, b = ink_beat(&s->beat, now), ph = now->calm ? 0 : now->playing ? (b - floorf(b)) * TAU : fmodf(T * 0.6f, TAU); float y = 0; for (int k = 0; k < 2; k++) { ink_begin(q); for (int i = 0; i <= 32; i++) { const float u = (float)i / 32; y = Y - 6 + h * sinf(u * TAU * 1.5f - ph + (float)k * TAU / 2); ink_to(q, x - 64 + u * 128, y); } cl_yarn(q, k ? c2 : c1, 7, 1); } ink_bead(q, now, CH_WEAVE, x + 64, y, 0, CL_INK); cl_name(q, CW_WEAVE, K_WEAVE, x, 594); }
  { const float x = 870, fx = x + drift * 34 * sinf(T * 0.9f) * cosf(T * 0.37f), fy = Y - 10 + drift * 13 * sinf(T * 1.3f), w = 0.35f + 0.65f * fabsf(sinf(T * 2.6f + 1)); PATH(q, x - 46, Y + 16, x - 20, Y + 12, fx - 4, fy + 9); cl_sew(q, 0xffe07affu, 2, 4, 5);
    for (int e = -1; e <= 1; e += 2) { sheet_move(q, fx, fy); sheet_grow(q, (float)e * w, 1); for (int k = 0; k < 2; k++) { ink_oval(q, 13, -7, k ? 15 : 17, k ? 12 : 14, 0.5f, k ? 0xffd45effu : 0xe8933affu, 0); ink_oval(q, 9, 6, k ? 9 : 11, k ? 8 : 10, -0.4f, k ? 0xff9a4effu : 0xe8933affu, 0); } q->m = was; } YARN(q, CL_INK, 4, 0, fx, fy - 13, fx, fy + 11); ink_bead(q, now, CH_DRIFT, fx, fy, 0, CL_INK); cl_name(q, CW_DRIFT, K_DRIFT, x, 594); }
  { static const int H[5][2] = { { CH_HOLD, K_HOLD }, { CH_GRAIN, K_GRAIN }, { CH_SCATTER, K_SCATTER }, { CH_WEAVE, K_WEAVE }, { CH_DRIFT, K_DRIFT } }; static const float X[5] = { 116, 308, 500, 692, 870 }; for (int i = 0; i < 5; i++) agm_handle(to, H[i][0], X[i] - 76, 520, 152, 112, H[i][1], -1); }
}
#endif
