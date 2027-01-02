/* drawn.h - Utility Gain's face, drawn by the module (agm.h, "A face the module draws itself").
 *
 * Low poly dusk. A balloon carries a scale with two moons. How high it flies is the Gain, held against a ruler on the left; how the scale
 * leans the Pan, how far apart the moons hang the Width. Each moon is as big as its side is loud, and a small house stands on it, so that
 * one sees when it is flipped (tap it). Sparks of what is played fall from each pan into the ears it feeds (Output: tap between them),
 * and the two numbers say how loud each ear gets it. view: src/face.h.
 * SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky). */
#ifndef UG_DRAWN_H
#define UG_DRAWN_H
#include "ink.h"

enum { BL_DUSK };
enum { BW_GAIN, BW_PAN, BW_WIDTH, BW_OUTPUT, BW_FLIPPED, BW_QUIET, BW_L, BW_R, BW_24, BW_12, BW_0, BW_M12, BW_M24, BW_M60 };
enum { BH_BALLOON, BH_PAN_L, BH_PAN_R, BH_MOON_L, BH_MOON_R, BH_OUTPUT };
#define BL_INK 0x1c1740ffu
#define BL_ROPE 0xffe6a0ffu
#define BL_KEPT 120                                                                  /* hundredths of a second of what came in */
static const uint32_t BL_WARM[5] = { 0x4a2a66ffu, 0xa9487affu, 0xf0826affu, 0xffc68affu, 0xfff0c8ffu }, BL_COOL[5] = { 0x232f72ffu, 0x3a62b4ffu, 0x4fb0d0ffu, 0xa0e8dcffu, 0xf0fff0ffu }, BL_GOLD[4] = { 0x5a2f5affu, 0xb5645affu, 0xf2ae5effu, 0xffe6a0ffu };
#define GOLD(u) ramp(BL_GOLD, 4, u)
#define SIDE(i, u) ramp((i) ? BL_COOL : BL_WARM, 5, u)
static const ink_row BL_ROW[UG_ROWS] = { { -100, 36, 0, 0 }, { -1, 1, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 1 }, { 0, 1, 0, 1 }, { 0, 3, 0, 1 } };
typedef struct { float p[162][3], s[320]; } bl_ball;
typedef struct { int woke, n; float t, acc, y, lean, apart, loud[2], size[2], flip[2], way[4], ear[2], real[2], heard[2][BL_KEPT]; unsigned char f[320][3]; bl_ball moon[2]; } bl_seen;

/* the balloon's height: most of the way for -36 to +36 dB, the rest for what is almost silence */
static float bl_up(float d) { return d >= -36 ? 0.16f + 0.84f * (d + 36) / 72 : 0.16f * (d + 100) / 64; }
static float bl_db(float u) { return maxf(-100, minf(36, u >= 0.16f ? (u - 0.16f) / 0.84f * 72 - 36 : u / 0.16f * 64 - 100)); }
static float bl_y(float d) { return 306 - 214 * bl_up(d); }
static void bl_normal(float *p) { const float l = sqrtf(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]); for (int k = 0; k < 3; k++) p[k] /= l; }

/* a moon: the twenty sides of an icosahedron, each cut in four and in four again, the corners pushed in by chance */
static void bl_make(bl_seen *s, bl_ball *b, float bump, uint32_t seed) {
  static const float P[12][3] = { { -1, 1.618034f, 0 }, { 1, 1.618034f, 0 }, { -1, -1.618034f, 0 }, { 1, -1.618034f, 0 }, { 0, -1, 1.618034f }, { 0, 1, 1.618034f }, { 0, -1, -1.618034f }, { 0, 1, -1.618034f }, { 1.618034f, 0, -1 }, { 1.618034f, 0, 1 }, { -1.618034f, 0, -1 }, { -1.618034f, 0, 1 } };
  static const unsigned char F[20][3] = { { 0, 11, 5 }, { 0, 5, 1 }, { 0, 1, 7 }, { 0, 7, 10 }, { 0, 10, 11 }, { 1, 5, 9 }, { 5, 11, 4 }, { 11, 10, 2 }, { 10, 7, 6 }, { 7, 1, 8 }, { 3, 9, 4 }, { 3, 4, 2 }, { 3, 2, 6 }, { 3, 6, 8 }, { 3, 8, 9 }, { 4, 9, 5 }, { 2, 4, 11 }, { 6, 2, 10 }, { 8, 6, 7 }, { 9, 8, 1 } };
  unsigned char edge[120][3], now[80][3], next[320][3]; int n = 12, faces = 20;
  for (int i = 0; i < 12; i++) { for (int k = 0; k < 3; k++) b->p[i][k] = P[i][k]; bl_normal(b->p[i]); }
  for (int i = 0; i < 20; i++) for (int k = 0; k < 3; k++) now[i][k] = F[i][k];
  for (int round = 0; round < 2; round++) {
    int edges = 0;
    for (int i = 0; i < faces; i++) {
      unsigned char m[3];
      for (int e = 0; e < 3; e++) {
        const unsigned char a = now[i][e], c = now[i][(e + 1) % 3], lo = a < c ? a : c, hi = a < c ? c : a; int j = 0; while (j < edges && !(edge[j][0] == lo && edge[j][1] == hi)) j++;
        if (j == edges) { edge[j][0] = lo; edge[j][1] = hi; edge[j][2] = (unsigned char)n; edges++; for (int k = 0; k < 3; k++) b->p[n][k] = b->p[a][k] + b->p[c][k]; bl_normal(b->p[n++]); }
        m[e] = edge[j][2];
      }
      const unsigned char four[4][3] = { { now[i][0], m[0], m[2] }, { now[i][1], m[1], m[0] }, { now[i][2], m[2], m[1] }, { m[0], m[1], m[2] } }; for (int j = 0; j < 4; j++) for (int k = 0; k < 3; k++) next[4 * i + j][k] = four[j][k];
    }
    faces *= 4; for (int i = 0; i < faces; i++) for (int k = 0; k < 3; k++) { if (round == 0) now[i][k] = next[i][k]; else s->f[i][k] = next[i][k]; }
  }
  for (int i = 0; i < 162; i++) { const float r = chance(&seed), k = 1 - bump * r * r; for (int c = 0; c < 3; c++) b->p[i][c] *= k; }
  for (int i = 0; i < 320; i++) b->s[i] = chance(&seed);
}
static void bl_moon(ink *q, const bl_seen *s, int which, float x, float y, float r, float turn, float roll) {
  const bl_ball *b = &s->moon[which]; const float cy = cosf(turn), sy = sinf(turn), cr = cosf(roll), sr = sinf(roll); float p[162][3];
  for (int i = 0; i < 162; i++) { const float X = b->p[i][0] * cy + b->p[i][2] * sy, Y = b->p[i][1]; p[i][0] = X * cr - Y * sr; p[i][1] = X * sr + Y * cr; p[i][2] = b->p[i][2] * cy - b->p[i][0] * sy; }
  for (int i = 0; i < 320; i++) {
    const float *A = p[s->f[i][0]], *B = p[s->f[i][1]], *D = p[s->f[i][2]], ux = B[0] - A[0], uy = B[1] - A[1], uz = B[2] - A[2], vx = D[0] - A[0], vy = D[1] - A[1], vz = D[2] - A[2];
    float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx, l = sqrtf(nx * nx + ny * ny + nz * nz) + 1e-9f; if (nx * A[0] + ny * A[1] + nz * A[2] < 0) l = -l; nx /= l; ny /= l; nz /= l; if (nz <= 0) continue;
    TRI(q, SIDE(which, 0.34f + 0.58f * (nx * -0.4516f + ny * -0.7226f + nz * 0.5319f) + 0.1f * b->s[i]), x + A[0] * r, y + A[1] * r, x + B[0] * r, y + B[1] * r, x + D[0] * r, y + D[1] * r);
  }
}
static float bl_was(const bl_seen *s, int c, float ago) { return s->heard[c][(s->n - (int)(ago * 100) + 2 * BL_KEPT) % BL_KEPT]; }

static void bl_draw(void *keep, const agm_look *now, agm_list *to) {
  bl_seen *s = (bl_seen *)keep; ink pen = ink_on(to), *q = &pen; const float dt = now->step, *view = now->view; const agm_finger *f; float gain = now->row[UG_GAIN], pan = now->row[UG_PAN], width = now->row[UG_WIDTH];
  if ((f = agm_held(now, BH_BALLOON))) agm_set(to, UG_GAIN, gain = bl_db(in1(bl_up(f->was[0]) - (f->y - f->y0) / 214)));
  for (int i = 0; i < 2; i++) if ((f = agm_held(now, BH_PAN_L + i))) { const float e = i ? 1 : -1; agm_set(to, UG_WIDTH, width = in1(f->was[0] + (f->x - f->x0) * e / 184)); agm_set(to, UG_PAN, pan = maxf(-1, minf(1, f->was[1] + (f->y - f->y0) * e / 72))); break; }
  if (!s->woke) { s->woke = 1; bl_make(s, &s->moon[0], 0.17f, 4); bl_make(s, &s->moon[1], 0.17f, 9); s->real[0] = s->real[1] = -60; for (int i = 0; i < BL_KEPT; i++) s->heard[0][i] = s->heard[1][i] = -60; }
  if (!now->calm) s->t = fmodf(s->t + dt, 100 * TAU); const float T = s->t;
  s->acc = minf(s->acc + dt, 0.3f); while (s->acc >= 0.01f) { s->acc -= 0.01f; s->n = (s->n + 1) % BL_KEPT; for (int c = 0; c < 2; c++) s->heard[c][s->n] = view[70 + c] * 72 - 60; }
  const float BY = near(&s->y, bl_y(gain), now, 0.05f) + 2 * sinf(T * 1.1f), heard = view[70] + view[71] > 0 ? view[65] * 2 - 1 : 0, lean = near(&s->lean, pan * 0.8f + heard * 0.2f, now, 0.07f), an = lean * 0.24f + 0.006f * sinf(T * 0.9f), sp = near(&s->apart, mixf(128, 312, width), now, 0.05f);
  for (int c = 0; c < 2; c++) { const float l = in1((view[72 + c] * 72 - 12) / 54); near(&s->loud[c], l, now, l > s->loud[c] ? 0.05f : 0.18f); }
  agm_picture(to, BL_DUSK, 0, 0, 1000, 640, 1);
  { static const float D[6] = { 24, 12, 0, -12, -24, -60 }; for (int i = 0; i < 6; i++) { const float y = bl_y(D[i]); TRI(q, i == 2 ? BL_ROPE : 0xffd9b88cu, 14, y - 2, i == 2 ? 38 : 28, y, 14, y + 2); ink_word(q, BW_24 + i, 46, y + 1, 16, i == 2 ? BL_ROPE : 0xf4d2dcffu, BL_INK, 0); } TRI(q, 0xffffffffu, 10, BY - 8, 30, BY, 10, BY + 8); }
  { /* the balloon */
    const float x = 500 + 5 * sinf(T * 0.7f), y = BY - 34; static const float K[5] = { 0, 0.3f, 0.62f, 0.88f, 1 }, W[5] = { 0.12f, 0.74f, 1, 0.72f, 0.2f };
#define BAG(j, a) x + 54 * W[j] * sinf(a), y - 52 + 104 * K[j] - 1
    for (int j = 0; j < 4; j++) for (int i = 0; i < 8; i++) { const float a = (float)i / 8 * TAU / 2 - TAU / 4, b = a + TAU / 16, l = 0.5f - 0.42f * sinf((a + b) / 2) + 0.12f * (1.6f - (float)j); QUAD(q, SIDE(!(i % 2), (i % 2 ? 0.25f : 0.3f) + 0.6f * l), BAG(j, a), BAG(j, b), BAG(j + 1, b), BAG(j + 1, a)); }
#undef BAG
    for (int e = -1; e <= 1; e += 2) LINE(q, 2, BL_ROPE, x + (float)e * 10, y + 52, 500 + (float)e * 7, BY + 38); ink_bead(q, now, BH_BALLOON, x, y + 8, 6, BL_INK); agm_handle(to, BH_BALLOON, 440, BY - 90, 120, 118, UG_GAIN, -1); }
  const float PY = BY + 44; const ink_sheet was = q->m; sheet_move(q, 500, PY); sheet_turn(q, an); /* the beam, its marks of width and the hub */
  for (int e = -1; e <= 1; e += 2) { const float L = 332 * (float)e; QUAD(q, GOLD(0.92f), 0, -11, L * 0.5f, -7, L * 0.5f, 0, 0, 0); QUAD(q, GOLD(0.72f), L * 0.5f, -7, L, -3, L, 0, L * 0.5f, 0); QUAD(q, GOLD(0.45f), 0, 11, L * 0.5f, 7, L * 0.5f, 0, 0, 0); QUAD(q, GOLD(0.3f), L * 0.5f, 7, L, 3, L, 0, L * 0.5f, 0); for (int k = 0; k < 5; k++) { const float X = (float)e * mixf(128, 312, (float)k / 4); QUAD(q, k == 2 ? 0xffffffffu : BL_INK, X - 2.5f, 0, X, -5, X + 2.5f, 0, X, 5); } }
  for (int i = 0; i < 8; i++) { const float a = (float)i * TAU / 8, b = a + TAU / 8; TRI(q, GOLD(0.55f + 0.4f * cosf((a + b) / 2 + an + 2.2f)), 0, 0, 19 * cosf(a), 19 * sinf(a), 19 * cosf(b), 19 * sinf(b)); } q->m = was;
  float px[2], py[2];
  for (int i = 0; i < 2; i++) {
    const int row = i ? UG_PHASER : UG_PHASEL, over = now->row[row] > 0.5f; const float e = i ? 1 : -1, x = 500 + e * sp * cosf(an), y = PY + e * sp * sinf(an), R = near(&s->size[i], 30 + 34 * s->loud[i], now, 0.03f), fl = near(&s->flip[i], over ? 1 : 0, now, 0.12f); const float X = px[i] = x + 142 * 0.03f * sinf(T * 1.3f + (float)i * 2), Y = py[i] = y + 142, my = Y - R + 3 - 26 * fl;
    LINE(q, 2, BL_ROPE, x, y, X - 62, Y); LINE(q, 2, BL_ROPE, x, y, X + 62, Y);
    for (int k = 0; k < 2; k++) { const float r = R * (k ? 1.26f : 1.5f); ink_begin(q); for (int a = 0; a < 9; a++) ink_to(q, X + r * cosf((float)a * TAU / 9 + T * 0.1f), my + r * sinf((float)a * TAU / 9 + T * 0.1f)); ink_fill(q, faint(i ? 0xa0e8dcffu : 0xffc68affu, 0.13f + 0.10f * s->loud[i])); }
    bl_moon(q, s, i, X, my, R, T * 0.22f * (i ? -1 : 1), fl * TAU / 2);
    { /* a small house stands on it, so that upside down shows */
      const float z = 0.62f + 0.38f * R / 64; sheet_move(q, X, my); sheet_turn(q, fl * TAU / 2); sheet_move(q, 0, -0.93f * R); sheet_grow(q, z, z); QUAD(q, i ? 0xf0fff0ffu : 0xfff0c8ffu, -11, 0, 0, 0, 0, -17, -11, -17); QUAD(q, i ? 0x7cc6d0ffu : 0xe59a78ffu, 0, 0, 10, 0, 10, -17, 0, -17); TRI(q, i ? 0x3a62b4ffu : 0xa9487affu, -15, -16, -3, -31, 0, -16); QUAD(q, i ? 0x232f72ffu : 0x5e2c66ffu, 0, -16, -3, -31, 9, -30, 14, -16); QUAD(q, 0xffd45effu, -8, -5, -3, -5, -3, -12, -8, -12); q->m = was; }
    QUAD(q, GOLD(0.95f), X - 70, Y, X + 70, Y, X + 52, Y + 6, X - 52, Y + 6); for (int k = 0; k < 5; k++) { const float a = -52 + (float)k * 20.8f, b = a + 20.8f; QUAD(q, GOLD(0.78f - 0.14f * (float)k), X + a, Y + 6, X + b, Y + 6, X + b * 0.62f, Y + 20, X + a * 0.62f, Y + 20); }
    ink_bead(q, now, BH_PAN_L + i, X, Y + 11, 6, BL_INK); if (over) ink_word(q, BW_FLIPPED, X + e * 102, Y - 44, 16, 0xffd9b8ffu, BL_INK, AGM_CENTER);
    agm_handle(to, BH_PAN_L + i, X - 74, Y - 2, 148, 60, UG_WIDTH, UG_PAN); agm_handle(to, BH_MOON_L + i, X - 52, Y - 112, 104, 106, row, -1)->flags = AGM_STEPS;
  }
  /* the way out: sparks of what is played fall from each pan into the ears it feeds */
  int out = (int)(now->row[UG_OUTPUT] + 0.5f); out = out < 0 ? 0 : out > 3 ? 3 : out; static const float M[4][4] = { { 1, 0, 0, 1 }, { 1, 0, 1, 0 }, { 0, 1, 0, 1 }, { 0, 1, 1, 0 } }; for (int i = 0; i < 4; i++) near(&s->way[i], M[out][i], now, 0.1f);
  for (int i = 0; i < 2; i++) for (int e = 0; e < 2; e++) {
    const float w = s->way[e * 2 + i], ax = px[i], ay = py[i] + 22, bx = e ? 644 : 356, by = 586, cx = mixf(ax, bx, 0.15f), cy = by - 30; if (w < 0.02f) continue;
    ink_begin(q); ink_to(q, ax, ay); ink_bend(q, ax, ay, cx, cy, bx, by, 14); ink_line(q, 12, faint(i ? 0x4fb0d0ffu : 0xf0826affu, 0.34f * w));
    for (int k = 0; k < 9; k++) { const float u = fmodf((float)k / 9 + T * 0.42f, 1), v = 1 - u, x = v * v * ax + 2 * v * u * cx + u * u * bx, y = v * v * ay + 2 * v * u * cy + u * u * by, l = in1((bl_was(s, i, u * 1.1f) + 44 + maxf(-30, minf(12, gain))) / 46), r = 2 + 7 * l; QUAD(q, faint(SIDE(i, i ? 0.8f : 0.85f), w * minf(1, u * 8) * (0.35f + 0.65f * l)), x, y - r * 1.3f, x + r, y, x, y + r * 1.3f, x - r, y); }
  }
  for (int e = 0; e < 2; e++) {
    const float x = e ? 644 : 356, y = 586, d = view[74 + e] * 72 - 60, k = near(&s->ear[e], in1((d + 48) / 54), now, 0.08f), r = 23 + 8 * k; for (int i = 0; i < 6; i++) { const float a = (float)i * TAU / 6 + 0.3f, b = a + TAU / 6; TRI(q, GOLD(0.25f + 0.5f * k + 0.24f * cosf((a + b) / 2 + 2.2f)), x, y, x + r * cosf(a), y + r * sinf(a), x + r * cosf(b), y + r * sinf(b)); }
    ink_word(q, BW_L + e, x, y + 1, 19, 0xffffffffu, BL_INK, AGM_CENTER); near(&s->real[e], d, now, d > s->real[e] ? 0.02f : 0.5f); const float X = x + (e ? 48 : -48); const uint32_t flags = e ? 0 : AGM_RIGHT; if (s->real[e] <= -58) ink_word(q, BW_QUIET, X, y + 1, 18, 0xffffffffu, BL_INK, flags); else ink_number(q, floorf(s->real[e] + 0.5f), AGM_AS_DB, X, y + 1, 18, 0xffffffffu, BL_INK, flags);
  }
  static const int R[4] = { UG_GAIN, UG_PAN, UG_WIDTH, UG_OUTPUT }; const float X[4] = { 604, 92, 910, 500 }, Y[4] = { maxf(24, BY - 52), 560, 560, 572 };
  for (int i = 0; i < 4; i++) { ink_word(q, BW_GAIN + i, X[i], Y[i], 16, 0xffd9b8ffu, BL_INK, i ? AGM_CENTER : 0); ink_value(q, R[i], X[i], Y[i] + 23, 23, 0xffffffffu, BL_INK, i ? AGM_CENTER : 0); }
  agm_handle(to, BH_OUTPUT, 418, 548, 164, 80, UG_OUTPUT, -1)->flags = AGM_STEPS;
}
#endif
