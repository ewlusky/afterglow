/* drawn.h - the Room Reverb's face, drawn by the module (agm.h, "A face the module draws itself").
 *
 * A room in a paper theatre. Its walls stand one behind the other, and the armchair at the far end is as far away as the room is big
 * (Size: drag it). Behind each wall is a light that glows when the sound gets there, and what one plays flies out as paper birds of light,
 * touches the far wall and comes back. The carpet soaks up the high tones (Damping), the window freezes the room over (Freeze: tap), a
 * mobile swings as the room moves (Motion). On the ledge: a cuckoo that calls so late (Pre-delay), a bear that hides with the low tones
 * (Low cut), a mouse that ducks while one plays (Step back), a lantern (Mix) and books (Level). view: src/face.h.
 * SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky). */
#ifndef RV_DRAWN_H
#define RV_DRAWN_H
#include "ink.h"

enum { PR_STAGE };
enum { PW_SIZE, PW_DAMP, PW_FREEZE, PW_FROZEN, PW_MOTION, PW_DELAY, PW_LOW, PW_DUCK, PW_MIX, PW_LEVEL };
enum { PH_CHAIR, PH_CARPET, PH_WINDOW, PH_MOBILE, PH_CUCKOO, PH_BEAR, PH_MOUSE, PH_LANTERN, PH_BOOKS };
#define PR_NITE 0x1b1236ffu
#define PR_CRM 0xfff1d8ffu
#define PR_TAN 0xf0b078ffu
#define PR_MINT 0x9be0d8ffu
#define PR_GOLD 0xf3c05effu
#define PR_RED 0xc9485affu
#define PR_TEAL 0x2e7f86ffu
#define PR_SEA 0x3ba39fffu
#define PR_BROWN 0x8a4a3effu
#define PR_LATE 0xffc88affu
#define PR_X 500.0f                                                                  /* where the room runs to, and the front wall round it */
#define PR_Y 232.0f
#define PR_W 440.0f
#define PR_UP 222.0f
#define PR_DN 226.0f
#define PR_BIRDS 14
static const uint32_t PR_WALL[6] = { 0xe58a5cffu, 0xd9694fffu, 0xb9506affu, 0x8c4580ffu, 0x5f3f8cffu, 0x43377fffu }, PR_GLOW[6] = { 0xffe2a0ffu, 0xffcf86ffu, 0xffb184ffu, 0xff9aa0ffu, 0xe79ad8ffu, 0xb7a2ffffu };
static const ink_row PR_ROW[RV_ROWS] = { { 0, 100, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { 20, 600, 1, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 1 }, { -24, 12, 0, 0 } };
typedef struct { float t, x, y, c; } pr_bird;
typedef struct { float t, swing, ice, size, level, was, lit[6], damp, motion, delay, low, duck, mix, loud; uint32_t dice; int n, hop; pr_bird bird[PR_BIRDS]; } pr_seen;

static float pr_far(float z) { return 1 / (1 + z * 0.42f); }
static void pr_cut(ink *q, uint32_t c, uint32_t rim) { ink_cut(q, c, rim, 3, 14, 8, 3.5f); }
static void pr_small(ink *q, uint32_t c, uint32_t rim, float a, float b) { ink_cut(q, c, rim, 3, a, b, 0); }
#define CUT(q, c, rim, a, b, ...) do { PATH(q, __VA_ARGS__); pr_small(q, c, rim, a, b); } while (0)
static void pr_disc(ink *q, float x, float y, float rx, float ry) { ink_begin(q); ink_arc(q, x, y, rx, ry, 0, TAU * 23 / 24, 23); }
static void pr_name(ink *q, int word, int row, float x) { ink_word(q, word, x, 597, 16, PR_LATE, PR_NITE, AGM_CENTER); ink_value(q, row, x, 619, 18, PR_CRM, PR_NITE, AGM_CENTER); }

/* a wall with a round opening, its paper edge a little uneven */
static void pr_arch(ink *q, float s, float sway, uint32_t c, uint32_t rim) {
  const float x0 = PR_X - PR_W * s, x1 = PR_X + PR_W * s, yt = PR_Y - PR_UP * s, yb = PR_Y + PR_DN * s; agm_list *to = q->to;
  PATH(q, 1030, yb, 1030, -30, -30, -30, -30, yb); const int first = q->first, inner = to->corners; ink_to(q, x0, yb); ink_to(q, x0 + sway, yt + 96 * s);
  for (int i = 1; i < 15; i++) { const float u = (float)i / 15; ink_to(q, mixf(x0, x1, u) + sway * (1 - u) * 0.5f, yt + 96 * s * (1 - powf(sinf(u * TAU / 2), 0.62f)) + (float)((i * 5) % 3 - 1) * 3 * s); }
  ink_to(q, x1, yt + 96 * s); ink_to(q, x1, yb); const int n = to->corners; for (int i = 0; i < 2; i++) agm_line(to, inner, i ? 7 : 14, faint(0x03041233u, q->seen))->j = n - inner;
  agm_shape(to, first, faint(c, q->seen))->j = n - first; agm_line(to, inner, 3, faint(rim, q->seen))->j = n - inner;
}
static void pr_shelf(ink *q, float s) {
  static const uint32_t C[5] = { PR_TEAL, PR_GOLD, PR_RED, 0x8c4580ffu, PR_CRM };
  for (int k = 0; k < 2; k++) { const float x = PR_X - PR_W * s - 6, Y = PR_Y + (k ? 8 : -70) * s; const int n = k ? 5 : 6, o = k ? 3 : 0; float u = x - 84;
    for (int i = 0; i < n; i++) { const float w = 9 + (float)((i * 7 + o) % 4) * 2, h = 38 + (float)((i * 11 + o) % 5) * 5; CUT(q, C[(i + o) % 5], 0, 3, 0, u, Y, u, Y - h, u + w, Y - h, u + w, Y); u += w + 1; } CUT(q, PR_BROWN, PR_LATE, 6, 0, x - 90, Y, x - 8, Y, x - 8, Y + 9, x - 90, Y + 9); }
  const float x = PR_X + PR_W * s + 52, Y = PR_Y + 62; CUT(q, PR_TAN, 0xfff0cfffu, 8, 4, x - 30, Y - 96, x + 26, Y - 96, x + 26, Y - 22, x - 30, Y - 22); CUT(q, 0x27408fffu, 0, 2, 0, x - 22, Y - 88, x + 18, Y - 88, x + 18, Y - 30, x - 22, Y - 30); CUT(q, PR_SEA, 0xd6fff0ffu, 2, 0, x - 22, Y - 30, x - 6, Y - 60, x + 6, Y - 44, x + 18, Y - 56, x + 18, Y - 30);
}
static void pr_garland(ink *q, float s, float T) {
  static const uint32_t C[3] = { PR_GOLD, 0xff9aa0ffu, PR_SEA };
  for (int i = 0; i < 9; i++) { const float u = ((float)i + 0.5f) / 9, x = PR_X + (u - 0.5f) * PR_W * 1.7f * s, y = PR_Y - PR_UP * s + (26 + 139 * powf(fabsf(u - 0.5f), 1.3f)) * s + 22 * s * sinf(u * TAU / 2), w = 17 * s; CUT(q, C[i % 3], 0xffffffffu, 3, 0, x - w, y, x + w, y, x + w * 0.3f * sinf(T + (float)i), y + 34 * s); }
}
static void pr_plant(ink *q, float s, int k, float T, float still) {
  for (int e = -1; e <= 1; e += 2) { const float x = PR_X + (float)e * PR_W * s * 0.97f, y = PR_Y + PR_DN * s; const ink_sheet was = q->m;
    for (int i = 0; i < 5; i++) { const float l = (92 - 8 * fabsf((float)i - 2)) * s * 1.15f; sheet_move(q, x, y - 30 * s); sheet_turn(q, ((float)i - 2) * 0.42f - (float)e * 0.35f + 0.05f * sinf(T * 1.1f + (float)(i + k)) * still); ink_begin(q); ink_to(q, 0, 0); ink_bend(q, 0, 0, -17 * s, -l * 0.5f, 0, -l, 5); ink_bend(q, 0, -l, 17 * s, -l * 0.5f, 0, 0, 5); q->to->corners--; pr_small(q, i % 2 ? 0x2e7f6affu : 0x3e9c78ffu, 0xb6efb4ffu, 4, 0); q->m = was; }
    CUT(q, 0xf0885affu, 0xffd8a0ffu, 5, 0, x - 22 * s, y - 34 * s, x + 22 * s, y - 34 * s, x + 16 * s, y, x - 16 * s, y); }
}
/* what was played, on its way: between the depths a and b */
static void pr_birds(ink *q, const pr_seen *s, float a, float b, float zb, float late, float trip, float T) {
  static const uint32_t C[4] = { PR_CRM, 0xffc247ffu, PR_MINT, 0xff9aa0ffu }; const ink_sheet was = q->m;
  for (int i = 0; i < s->n; i++) {
    const pr_bird *p = &s->bird[i]; const float u = (p->t - late) / maxf(0.2f, trip * 0.5f), r = fmodf(maxf(0, u), 2), w = r < 1 ? r : 2 - r, z = 0.1f + w * (zb - 0.35f), seen = in1((1.1f - u / (2 + s->size * 2.4f)) * 1.6f); if (z < a || z >= b || seen <= 0) continue;
    const float k = pr_far(z); const uint32_t c = C[(int)p->c]; q->seen = seen; sheet_move(q, PR_X + p->x * k, PR_Y + (p->y + 10 * sinf(T * 3 + p->x)) * k); sheet_turn(q, (r > 1 ? -0.25f : 0.2f) + 0.14f * sinf(T * 4 + p->x)); sheet_grow(q, k * 1.5f, k * 1.5f);
    CUT(q, c, 0xffffffffu, 3, 0, -15, 3, 16, -9, 4, 10, -1, 4); CUT(q, blend(c, PR_NITE, 0.3f), 0, 2, 0, 16, -9, -1, 4, 1, 12); q->m = was; q->seen = 1;
  }
}

static void pr_draw(void *keep, const agm_look *now, agm_list *to) {
  pr_seen *s = (pr_seen *)keep; ink pen = ink_on(to), *q = &pen; const float *view = now->view, dt = now->step; if (!now->calm) s->t = fmodf(s->t + dt, 100 * TAU); const float T = s->t; const agm_finger *f; const int frozen = now->row[RV_FREEZE] > 0.5f;
  float damp = row_at(&PR_ROW[RV_DAMPING], now->row[RV_DAMPING]); if ((f = agm_held(now, PH_CARPET))) agm_set(to, RV_DAMPING, damp = in1(f->was[0] - (f->y - f->y0) / 150 + (f->x - f->x0) / 300));
  const float size = near(&s->size, ink_hold(now, to, PR_ROW, PH_CHAIR, 0, RV_SIZE, 0, 150), now, 0.05f), motion = near(&s->motion, ink_hold(now, to, PR_ROW, PH_MOBILE, 0, RV_MOTION, 200, 200), now, 0.06f), late0 = ink_hold(now, to, PR_ROW, PH_CUCKOO, 0, RV_DELAY, 200, 200), low = near(&s->low, ink_hold(now, to, PR_ROW, PH_BEAR, 0, RV_LOW, 200, 200), now, 0.06f), duck = ink_hold(now, to, PR_ROW, PH_MOUSE, 0, RV_DUCK, 200, 200), mix = near(&s->mix, ink_hold(now, to, PR_ROW, PH_LANTERN, 0, RV_MIX, 200, 200), now, 0.05f), loud = near(&s->loud, ink_hold(now, to, PR_ROW, PH_BOOKS, 0, RV_LEVEL, 200, 200), now, 0.05f);
  const float ice = near(&s->ice, frozen ? 1 : 0, now, 0.25f), zb = 1.1f + size * 5.4f, sb = pr_far(zb), still = 1 - ice * 0.9f, heard = view[128] > 0.03f ? powf(10, (view[128] * 72 - 60) / 20) : 0, lvl = near(&s->level, heard, now, heard > s->level ? 0.02f : 0.14f);
  float L[6]; for (int k = 0; k < 6; k++) { float a = 0; for (int i = k; i < 6; i++) a += view[70 + i * (i + 1) / 2 + k]; L[k] = near(&s->lit[k], in1(a), now, 0.06f); }
  /* ---- the far wall, with its window and the armchair ---- */
  const float yb = PR_Y + PR_DN * sb, wy = PR_Y - 92 * sb, wr = 74 * sb; int far = (int)(zb - 0.1f); far = far > 5 ? 5 : far; float cy1, cs1, rr;
  ink_box(q, 0, 0, 1000, 480, blend(blend(PR_WALL[far], PR_NITE, 0.45f), PR_GLOW[far], 0.5f * L[(int)(size * 5 + 0.5f)])); for (int i = -8; i <= 8; i++) { const float x = PR_X + (float)i * 64 * sb; if (x > -20 && x < 1020) ink_box(q, x - 9 * sb, 0, 18 * sb, 480, 0xfff0dc12u); }
  for (int i = -28; i < 28; i++) { const float a = PR_X + (float)i * 100 * sb, b = PR_X + (float)(i + 1) * 100 * sb, c = PR_X + (float)i * 114, d = PR_X + (float)(i + 1) * 114; if ((b < 0 && d < 0) || (a > 1000 && c > 1000)) continue; QUAD(q, blend(i & 1 ? PR_BROWN : 0x9a5644ffu, PR_GLOW[0], 0.14f * L[0]), a, yb, b, yb, d, 490, c, 490); } ink_box(q, 0, yb - 5 * sb, 1000, 5 * sb, 0xffd8a0ffu);
  { /* the carpet, unrolled as far as Damping */
    const float p = near(&s->damp, damp, now, 0.05f), zc = mixf(0.12f, zb - 0.1f, p), s1 = cs1 = pr_far(zc), ya = PR_Y + PR_DN * pr_far(0.02f) + 4, y1 = cy1 = PR_Y + PR_DN * s1; static const float G[3] = { 1, 0.82f, 0.70f }; static const uint32_t C[3] = { PR_TEAL, PR_GOLD, PR_RED };
    for (int i = 0; i < 3; i++) { const float g = 190 * G[i]; PATH(q, PR_X - g, ya, PR_X + g, ya, PR_X + g * s1, y1, PR_X - g * s1, y1); ink_both(q, i ? C[i] : 0, 8, i ? 0 : 0x0602164du); if (!i) { PATH(q, PR_X - g, ya, PR_X + g, ya, PR_X + g * s1, y1, PR_X - g * s1, y1); ink_fill(q, C[0]); } }
    for (float z = 0.3f; z < zc; z += 0.45f) { const float a = pr_far(z), y = PR_Y + PR_DN * a; PATH(q, PR_X, y - 15 * a, PR_X + 44 * a, y, PR_X, y + 15 * a, PR_X - 44 * a, y); ink_fill(q, PR_GOLD); }
    rr = mixf(30, 9, p) * (0.45f + 0.55f * s1); ink_round(q, PR_X - 196 * s1, y1 - rr * 2, 392 * s1, rr * 2, rr); pr_small(q, PR_TEAL, PR_MINT, 8, 4); for (int e = -1; e <= 1; e += 2) { pr_disc(q, PR_X + (float)e * 196 * s1, y1 - rr, rr * 0.55f, rr); pr_small(q, PR_GOLD, 0xfff0c0ffu, 3, 0); } }
  { /* the window: night, or snow and ice while the room is frozen */
    pr_disc(q, PR_X, wy, wr + 9 * sb, wr + 9 * sb); pr_small(q, PR_TAN, 0xfff0cfffu, 10, 5); pr_disc(q, PR_X, wy, wr, wr); agm_window(to, q->first); ink_oval(q, PR_X, wy, wr + 2, wr + 2, 0, blend(0x27408fffu, 0x9adcf2ffu, ice), 0); ink_oval(q, PR_X + 20 * sb, wy - 18 * sb, 24 * sb, 24 * sb, 0, 0xfff3c4ffu, 0);
    for (int i = 0; i < 12; i++) { const float a = (float)i * 2.4f, y = ice > 0.1f ? (fmodf((float)i * 17 + T * 26, 150) - 75) * sb : -62 * cosf(a * 1.7f) * sb, r = (ice > 0.1f ? 4.4f : 1.8f) * sb; ink_oval(q, PR_X + 62 * sinf(a) * sb, wy + y, r, r, 0, 0xffffffffu, 0); } agm_back(to);
    LINE(q, 7 * sb, PR_TAN, PR_X - wr, wy, PR_X + wr, wy); LINE(q, 7 * sb, PR_TAN, PR_X, wy - wr, PR_X, wy + wr);
    if (ice > 0.02f) { q->seen = ice; for (int i = 0; i < 7; i++) { const float a = (float)i / 7 * TAU + 0.3f, x = PR_X + (wr + 4 * sb) * cosf(a), y = wy + (wr + 4 * sb) * sinf(a), d = 12 * sb; CUT(q, 0xdff8ffffu, 0xffffffffu, 3, 0, x - d, y, x, y - d, x + d, y, x, y + d); } q->seen = 1; } }
  const float z = sb * 1.28f, cy = yb + 6 * sb;
  { /* the armchair */
    const uint32_t rim = agm_held(now, PH_CHAIR) ? 0xfff6d8ffu : PR_MINT; ink_round(q, PR_X - 52 * z, cy - 104 * z, 104 * z, 92 * z, 26 * z); pr_cut(q, 0x23737cffu, rim); ink_round(q, PR_X - 42 * z, cy - 52 * z, 84 * z, 34 * z, 10 * z); pr_small(q, PR_SEA, 0xd6fff0ffu, 5, 0);
    for (int e = -1; e <= 1; e += 2) { const float x = PR_X + (float)e * 50 * z; ink_round(q, PR_X + (float)e * 56 * z - 15 * z, cy - 64 * z, 30 * z, 54 * z, 13 * z); pr_small(q, 0x2b8a8effu, rim, 6, 3); CUT(q, PR_TAN, 0, 3, 0, x - 5 * z, cy - 12 * z, x + 5 * z, cy - 12 * z, x + 3 * z, cy + 2 * z, x - 3 * z, cy + 2 * z); } ink_bead(q, now, PH_CHAIR, PR_X, cy - 72 * z, 0, PR_NITE); }
  /* the sound on its way: paper birds that fly out, touch the far wall and come back smaller */
  const float late = now->row[RV_DELAY] / 1000, trip = late + 0.25f + 1.5f * size;
  if (now->calm) s->n = 0;
  else {
    if (heard > 0.14f && s->was < 0.10f && s->n < PR_BIRDS) { pr_bird *p = &s->bird[s->n++]; p->t = 0; p->x = (chance(&s->dice) - 0.5f) * 300; p->y = -40 - 90 * chance(&s->dice); p->c = (float)(s->hop++ % 4); } s->was = heard;
    for (int i = s->n - 1; i >= 0; i--) { s->bird[i].t += dt; const float u = (s->bird[i].t - late) / maxf(0.2f, trip * 0.5f); if (u > 4 || u > 2 + size * 3) s->bird[i] = s->bird[--s->n]; }
  }
  /* ---- the walls, far to near, each lit from behind ---- */
  for (int k = 5; k >= 0; k--) {
    const float d = (float)k + 0.15f; if (d > zb - 0.25f) { if (d - 1 < zb - 0.25f) pr_birds(q, s, d - 1, d, zb, late, trip, T); continue; } pr_birds(q, s, d, d + 1, zb, late, trip, T);
    const float a = pr_far(d); q->seen = in1((zb - 0.25f - d) * 3); pr_arch(q, a, 2.2f * sinf(T * 0.6f + (float)k * 1.3f) * a * (motion * 3 + 0.3f) * still, blend(blend(PR_WALL[k], PR_NITE, 0.34f), PR_GLOW[k], 0.10f + 0.34f * L[k]), blend(PR_WALL[k], PR_GLOW[k], 0.35f + 0.65f * L[k]));
    if (k == 1) pr_shelf(q, a); if (k == 1 || k == 3) pr_garland(q, a, T); if (k == 2 || k == 4) pr_plant(q, a, k, T, still); q->seen = 1;
  }
  pr_birds(q, s, 0, 0.15f, zb, late, trip, T); agm_picture(to, PR_STAGE, 0, 0, 1000, 640, 1);
  { /* ---- Motion: a mobile of birds under the curtain swings wider and turns faster ---- */
    static const uint32_t C[3] = { 0xff9aa0ffu, 0xffc247ffu, PR_MINT }; if (!now->calm) s->swing = fmodf(s->swing + dt * (0.25f + 2.1f * motion) * still, 100 * TAU); const float x = 812, y = 74, a = (0.05f + 0.30f * motion) * sinf(s->swing * 1.3f) * still, ex = 74 * cosf(a), ey = 66.6f * sinf(a); const ink_sheet was = q->m;
    LINE(q, 2, 0xffe2a0ffu, x, 20, x, y); CUT(q, PR_TAN, 0xfff0cfffu, 4, 0, x - ex, y - ey - 3, x + ex, y + ey - 3, x + ex, y + ey + 4, x - ex, y - ey + 4);
    for (int i = 0; i < 3; i++) { const float e = (float)i - 1, h = i == 1 ? 70 : 46, X = x + e * ex, Y = y + e * ey, tw = cosf(s->swing * 1.7f + (float)i * 2), bx = X + h * 0.28f * motion * sinf(s->swing * 1.9f + (float)i) * still, by = Y + h; LINE(q, 2, 0xffe2a0ffu, X, Y, bx, by - 8); sheet_move(q, bx, by); sheet_grow(q, (fabsf(tw) * 0.45f + 0.55f) * (tw < 0 ? -1 : 1), 1); CUT(q, C[i], 0xffffffffu, 4, 0, -20, -2, -6, -9, 10, -8, 21, -3, 9, 5, -6, 5); CUT(q, blend(C[i], PR_NITE, 0.25f), 0, 2, 0, -4, -4, 8, -4, -5, -22 - 6 * sinf(T * 6 * still)); q->m = was; }
    ink_bead(q, now, PH_MOBILE, x, y, 0, PR_NITE); ink_pair(q, PW_MOTION, RV_MOTION, x + 14, y + 104, 16, PR_LATE, PR_CRM, PR_NITE); agm_handle(to, PH_MOBILE, 722, 54, 180, 140, RV_MOTION, -1); }
  { const float x = PR_X - maxf(66, 62 * z) - 10, y = cy - 34 * maxf(0.8f, z); ink_word(q, PW_SIZE, x - 34, y, 17, PR_CRM, PR_NITE, AGM_RIGHT); ink_value(q, RV_SIZE, x - 27, y, 18, PR_CRM, PR_NITE, 0); }
  { ink_bead(q, now, PH_CARPET, PR_X, minf(cy1 - rr, 448), 0, PR_NITE); ink_pair(q, PW_DAMP, RV_DAMPING, 806, 438, 16, PR_LATE, PR_CRM, PR_NITE); agm_handle(to, PH_CARPET, PR_X - 196 * cs1, minf(cy1 - 40, 408), 392 * cs1, 54, RV_DAMPING, -1); }
  ink_word(q, frozen ? PW_FROZEN : PW_FREEZE, PR_X, maxf(18, wy - wr - 22 * maxf(0.5f, sb)), 16, frozen ? 0xbff2ffffu : PR_LATE, PR_NITE, AGM_CENTER);
  agm_handle(to, PH_WINDOW, PR_X - maxf(34, wr), wy - maxf(34, wr) - 8, maxf(68, wr * 2), maxf(64, wr * 2), RV_FREEZE, -1)->flags = AGM_STEPS; agm_handle(to, PH_CHAIR, PR_X - maxf(34, 62 * z), cy - maxf(66, 104 * z), maxf(68, 124 * z), maxf(62, 98 * z), RV_SIZE, -1);
  /* ---- the ledge ---- */
  const float Y = 574;
  { const float x = 120, d = 16 + 78 * near(&s->delay, late0, now, 0.05f) + 6 * in1(lvl * 2), o = 7 * in1(lvl * 3), pe = 0.5f * sinf(T * 3 * still), bx = x - 46 + d; /* a cuckoo on a spring, as far out as the room waits */
    CUT(q, PR_RED, 0xffae90ffu, 7, 4, x - 76, Y - 46, x - 46, Y - 76, x - 16, Y - 46); CUT(q, PR_BROWN, PR_TAN, 7, 4, x - 70, Y - 48, x - 22, Y - 48, x - 22, Y + 6, x - 70, Y + 6); ink_oval(q, x - 46, Y - 24, 15, 15, 0, 0x03041233u, 0); ink_oval(q, x - 46, Y - 24, 14, 14, 0, PR_NITE, 0); LINE(q, 2.5f, PR_GOLD, x - 46, Y + 6, x - 46 + 12 * pe, Y + 17); ink_oval(q, x - 46 + 12 * pe, Y + 18, 4, 4, 0, PR_GOLD, 0);
    ink_begin(q); for (int i = 0; i <= 42; i++) ink_to(q, x - 46 + (float)i / 42 * d, Y - 22 + 6 * sinf((float)i)); ink_line(q, 2.4f, 0xffe2a0ffu); pr_disc(q, bx + 6, Y - 25, 18, 16); pr_small(q, 0xffe08affu, 0xfff6c8ffu, 5, 0); CUT(q, 0xf0885affu, 0, 2, 0, bx + 22, Y - 31, bx + 37, Y - 29 - o * 0.6f, bx + 22, Y - 25); CUT(q, PR_RED, 0, 2, 0, bx + 22, Y - 27, bx + 34, Y - 24 + o * 0.6f, bx + 21, Y - 21);
    ink_oval(q, bx + 14, Y - 32, 2.4f, 2.4f, 0, PR_NITE, 0); ink_bead(q, now, PH_CUCKOO, bx, Y - 21, 0, PR_NITE); pr_name(q, PW_DELAY, RV_DELAY, x); }
  { const float x = 308, y = Y + 6 + 62 * low; /* a bear that hides behind the ledge as the low tones go */
    PATH(q, x - 70, Y - 100, x + 70, Y - 100, x + 70, Y + 8, x - 70, Y + 8); agm_window(to, q->first); for (int e = -1; e <= 1; e += 2) { pr_disc(q, x + (float)e * 27, y - 66, 12, 12); pr_small(q, PR_BROWN, PR_TAN, 5, 0); } pr_disc(q, x, y - 38, 40, 36); pr_small(q, 0xa55a44ffu, PR_LATE, 9, 5); ink_oval(q, x, y - 27, 18, 13, 0, 0xf0c49affu, 0);
    for (int e = -1; e <= 1; e += 2) ink_oval(q, x + (float)e * 15, y - 47, 3, T > 0 && fmodf(T, 3.7f) < 0.13f ? 0.6f : 3.6f, 0, PR_NITE, 0); ink_oval(q, x, y - 33, 6, 4, 0, PR_NITE, 0); ink_oval(q, x, y - 22, 5, 1.5f + 5 * in1(lvl * 2.4f), 0, 0x8e2a4cffu, 0); ink_bead(q, now, PH_BEAR, x, y - 64, 0, PR_NITE); agm_back(to);
    CUT(q, PR_TEAL, PR_MINT, 5, 0, x - 60, Y + 2, x + 60, Y + 2, x + 56, Y + 14, x - 56, Y + 14); pr_name(q, PW_LOW, RV_LOW, x); }
  { const float x = 500, p = near(&s->duck, duck * in1(lvl * 3.2f), now, 0.05f); const ink_sheet was = q->m; /* a mouse that ducks while one plays */
    sheet_move(q, x, Y + 8); ink_begin(q); ink_to(q, -20, -4); ink_curve(q, -20, -4, -50, -2, -44, -30, -62, -22 + 4 * sinf(T * 2), 8); ink_line(q, 4, 0xe79ad8ffu); sheet_grow(q, 1 + 0.25f * p, 1 - 0.62f * p); pr_disc(q, 0, -20, 25, 22); pr_small(q, 0x8f84c8ffu, 0xdcd4ffffu, 7, 4); for (int e = -1; e <= 1; e += 2) { pr_disc(q, (float)e * 17, -60 + 5 * p, 13, 13); ink_cut(q, 0xff9aa0ffu, 0xdcd4ffffu, 7, 5, 0, 0); } pr_disc(q, 0, -45 + 5 * p, 20, 17); pr_small(q, 0x8f84c8ffu, 0xdcd4ffffu, 5, 0);
    for (int e = -1; e <= 1; e += 2) ink_oval(q, (float)e * 8, -48 + 5 * p, 2.6f, p > 0.3f ? 0.9f : 3.4f, 0, PR_NITE, 0); ink_oval(q, 0, -39 + 5 * p, 3, 3, 0, 0xff6f7affu, 0); const float by = Y + 8 - 14 * (1 - 0.62f * p); q->m = was; ink_bead(q, now, PH_MOUSE, x, by, 0, PR_NITE); pr_name(q, PW_DUCK, RV_DUCK, x); }
  { const float x = 692, h = 8 + 36 * mix; /* how bright the lantern burns */
    for (int i = 0; i < 3; i++) { const float r = (62 - 13 * (float)i) * (0.6f + 0.5f * mix); ink_oval(q, x, Y - 32, r, r, 0, faint(0xffcf71ffu, 0.05f + 0.16f * mix), 0); } CUT(q, blend(0x43377fffu, 0xffc247ffu, 0.12f + 0.88f * mix), 0xfff6c8ffu, 8, 4, x - 22, Y - 62, x + 22, Y - 62, x + 28, Y, x - 28, Y); const float tx = x + 2 * sinf(T * 5), ty = Y - 10 - h; ink_begin(q); ink_to(q, x - 9, Y - 6); ink_bend(q, x - 9, Y - 6, x - 15, Y - 6 - h * 0.5f, tx, ty, 6); ink_bend(q, tx, ty, x + 15, Y - 6 - h * 0.5f, x + 9, Y - 6, 6); pr_small(q, 0xfff6c8ffu, 0xffffffffu, 3, 0);
    for (int i = 0; i < 2; i++) { const float y = Y - (i ? 0 : 70); CUT(q, PR_RED, 0xffae90ffu, 5, 0, x - 30, y, x + 30, y, x + 26, y + 10, x - 26, y + 10); } ink_begin(q); ink_arc(q, x, Y - 72, 14, 14, TAU / 2, TAU, 10); ink_line(q, 4, PR_GOLD); ink_bead(q, now, PH_LANTERN, x, Y - 65, 0, PR_NITE); pr_name(q, PW_MIX, RV_MIX, x); }
  { const float x = 880, n = loud * 6; static const uint32_t C[6] = { PR_TEAL, PR_GOLD, PR_RED, 0x8c4580ffu, PR_SEA, 0xf0885affu }; float bx = x, by = Y + 2; /* books: the higher the pile, the louder */
    for (int i = 0; i < 6; i++) { const float a = in1(n - (float)i + 0.15f), w = 40 - (float)((i * 5) % 3) * 5, o = (float)((i * 7) % 5 - 2) * 3, y = Y + 8 - (float)i * 13; if (a <= 0) break; q->seen = a; CUT(q, C[i], PR_CRM, 4, 0, x - w + o, y - 12, x + w + o, y - 12, x + w + o, y, x - w + o, y); CUT(q, PR_CRM, 0, 1, 0, x + w + o - 9, y - 9, x + w + o - 1, y - 9, x + w + o - 1, y - 3, x + w + o - 9, y - 3); bx = mixf(bx, x + o, a); by = mixf(by, y - 6, a); q->seen = 1; }
    ink_bead(q, now, PH_BOOKS, bx, by, 0, PR_NITE); pr_name(q, PW_LEVEL, RV_LEVEL, x); }
  { static const int H[5][2] = { { PH_CUCKOO, RV_DELAY }, { PH_BEAR, RV_LOW }, { PH_MOUSE, RV_DUCK }, { PH_LANTERN, RV_MIX }, { PH_BOOKS, RV_LEVEL } }; static const float X[5] = { 120, 308, 500, 692, 880 }; for (int i = 0; i < 5; i++) agm_handle(to, H[i][0], X[i] - 78, 490, 156, 144, H[i][1], -1); }
}
#endif
