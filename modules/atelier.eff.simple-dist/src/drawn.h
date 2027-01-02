/* drawn.h - Simple Dist's face, drawn by the module (agm.h, "A face the module draws itself").
 *
 * Nine low volcanoes stand in a row from the deep tones to the high ones, and each throws its lava as high as what comes out is loud
 * there (view 65..127, src/face.h). So one sees new overtones light the mountains on the right. A dragon stokes them: how far to the right
 * it flies is Tone, how high it flies and how long its flame is, Drive. Below stand the other rows as things: a boulder (Bass), a cactus
 * that grows its spines (Fuzz), jaws (Bite), a bridge that gives way (Sag), a gate that comes down (Gate), a kite (Air), a crucible that
 * fills (Mix) and a horn (Level).
 * SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky). */
#ifndef SD_DRAWN_H
#define SD_DRAWN_H
#include "ink.h"

enum { LV_BG };                                                                     /* look.face.draw.pictures */
enum { LW_DRIVE, LW_TONE, LW_BASS, LW_FUZZ, LW_BITE, LW_SAG, LW_GATE, LW_AIR, LW_MIX, LW_LEVEL, LW_60 };      /* look.face.draw.words; from LW_60 the tones */
#define LV_INK 0x1a0e24ffu
#define LV_CRM 0xfff1dcffu
#define LV_SUN 0xffc79affu
#define LV_BASE 452.0f
#define LV_MOST 90                                                                  /* pieces of lava in the air */
static const uint32_t LV_ROCK[] = { 0x1e1230ffu, 0x3b2146ffu, 0x6a3658ffu, 0xa85a62ffu, 0xe8946effu }, LV_HOT[] = { 0x8e1e3affu, 0xe83a34ffu, 0xff7a2effu, 0xffc04affu, 0xfff4b0ffu },
  LV_GRN[] = { 0x123a4affu, 0x1f7a74ffu, 0x4fc48effu, 0xb8f09affu, 0xf4ffd0ffu }, LV_STL[] = { 0x2b2a52ffu, 0x55609effu, 0x93a8d8ffu, 0xdce8ffffu, 0xffffffffu }, LV_WOOD[] = { 0x3a1e34ffu, 0x7a3e44ffu, 0xc07850ffu, 0xf0b878ffu };
#define ROCK(u) ramp(LV_ROCK, 5, u)
#define HOT(u) ramp(LV_HOT, 5, u)
#define GRN(u) ramp(LV_GRN, 5, u)
#define STL(u) ramp(LV_STL, 5, u)
#define WOOD(u) ramp(LV_WOOD, 4, u)
/* in module.json's order: Drive, Bass, Tone, Fuzz, Bite, Mix, Level, Air, Gate, Sag */
static const ink_row LV_ROW[SD_ROWS] = { { 0, 80, 0, 0 }, { 0, 1, 0, 0 }, { 200, 15000, 1, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 } };
static const int LV_THING[8] = { SD_BASS, SD_FUZZ, SD_BITE, SD_SAG, SD_GATE, SD_AIR, SD_MIX, SD_LEVEL };       /* from left to right; handle 1 + n */

typedef struct { float p[42][3], s[80]; } lv_ball;                                  /* a ball of 80 flat pieces with bumps */
typedef struct { float x, y, vx, vy, s, a, w, t; int from; } lv_bit;
typedef struct { int woke, bits; uint32_t luck; float t, heat[SD_FIELDS], row[SD_ROWS], x, y; unsigned char f[80][3]; lv_ball smooth, rough; lv_bit bit[LV_MOST]; } lv_seen;

/* a ball: the twenty sides of an icosahedron, each cut in four, the corners pushed in a little by chance */
static void lv_make(lv_seen *s, lv_ball *b, float bump, uint32_t seed) {
  static const signed char P[12][3] = { { -1, 2, 0 }, { 1, 2, 0 }, { -1, -2, 0 }, { 1, -2, 0 }, { 0, -1, 2 }, { 0, 1, 2 }, { 0, -1, -2 }, { 0, 1, -2 }, { 2, 0, -1 }, { 2, 0, 1 }, { -2, 0, -1 }, { -2, 0, 1 } };
  static const unsigned char F[20][3] = { { 0, 11, 5 }, { 0, 5, 1 }, { 0, 1, 7 }, { 0, 7, 10 }, { 0, 10, 11 }, { 1, 5, 9 }, { 5, 11, 4 }, { 11, 10, 2 }, { 10, 7, 6 }, { 7, 1, 8 }, { 3, 9, 4 }, { 3, 4, 2 }, { 3, 2, 6 }, { 3, 6, 8 }, { 3, 8, 9 }, { 4, 9, 5 }, { 2, 4, 11 }, { 6, 2, 10 }, { 8, 6, 7 }, { 9, 8, 1 } };
  unsigned char mid[12][12] = { { 0 } }; int n = 12;
  for (int i = 0; i < 12; i++) { float l = 0; for (int k = 0; k < 3; k++) { b->p[i][k] = P[i][k] == 2 ? 1.618034f : P[i][k] == -2 ? -1.618034f : (float)P[i][k]; l += b->p[i][k] * b->p[i][k]; } for (int k = 0; k < 3; k++) b->p[i][k] /= sqrtf(l); }
  for (int i = 0; i < 20; i++) {
    unsigned char m[3];
    for (int e = 0; e < 3; e++) {
      const int a = F[i][e], c = F[i][(e + 1) % 3], lo = a < c ? a : c, hi = a < c ? c : a;
      if (!mid[lo][hi]) { float l = 0; for (int k = 0; k < 3; k++) { b->p[n][k] = b->p[a][k] + b->p[c][k]; l += b->p[n][k] * b->p[n][k]; } for (int k = 0; k < 3; k++) b->p[n][k] /= sqrtf(l); mid[lo][hi] = (unsigned char)n++; }
      m[e] = mid[lo][hi];
    }
    const unsigned char four[4][3] = { { F[i][0], m[0], m[2] }, { F[i][1], m[1], m[0] }, { F[i][2], m[2], m[1] }, { m[0], m[1], m[2] } };
    for (int j = 0; j < 4; j++) for (int k = 0; k < 3; k++) s->f[4 * i + j][k] = four[j][k];
  }
  for (int i = 0; i < 42; i++) { const float r = chance(&seed), k = 1 - bump * r * r; for (int c = 0; c < 3; c++) b->p[i][c] *= k; }
  for (int i = 0; i < 80; i++) b->s[i] = chance(&seed);
}
/* the ball at (x, y), turned by `turn`, each side as light as it faces the sun above on the left */
static void lv_solid(ink *q, const lv_seen *s, const lv_ball *b, float x, float y, float r, float turn, const uint32_t *c, int n, float from, float by) {
  const float cy = cosf(turn), sy = sinf(turn); float p[42][3];
  for (int i = 0; i < 42; i++) { p[i][0] = b->p[i][0] * cy + b->p[i][2] * sy; p[i][1] = b->p[i][1]; p[i][2] = b->p[i][2] * cy - b->p[i][0] * sy; }
  for (int i = 0; i < 80; i++) {
    const float *A = p[s->f[i][0]], *B = p[s->f[i][1]], *D = p[s->f[i][2]], ux = B[0] - A[0], uy = B[1] - A[1], uz = B[2] - A[2], vx = D[0] - A[0], vy = D[1] - A[1], vz = D[2] - A[2];
    float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx, l = sqrtf(nx * nx + ny * ny + nz * nz) + 1e-9f;
    if (nx * A[0] + ny * A[1] + nz * A[2] < 0) l = -l;
    nx /= l; ny /= l; nz /= l; if (nz <= 0) continue;
    TRI(q, ramp(c, n, from + by * (0.34f + 0.58f * (nx * -0.4516f + ny * -0.7226f + nz * 0.5319f) + 0.1f * b->s[i])), x + A[0] * r, y + A[1] * r, x + B[0] * r, y + B[1] * r, x + D[0] * r, y + D[1] * r);
  }
}

static float lv_x(int i) { return 104 + 99 * (float)i; }
static const float LV_HIGH[SD_FIELDS] = { 150, 118, 138, 104, 146, 112, 130, 98, 122 };

static void lv_volcano(ink *q, int i, float l, float T) {
  const float x = lv_x(i), t = LV_BASE - LV_HIGH[i], c = 19, w = 84, u = (float)i; 
  /* the light over it, in soft steps */
  for (int r = 58; r >= 28; r -= r > 50 ? 16 : 14) { ink_begin(q); for (int k = 0; k < 8; k++) ink_to(q, x + (float)r * (0.5f + 0.6f * l) * cosf((float)k * TAU / 8 + 0.2f), t - 6 - 10 * l + (float)r * (0.5f + 0.7f * l) * sinf((float)k * TAU / 8 + 0.2f)); ink_fill(q, faint(0xff8a3effu, 0.03f + 0.07f * l)); }
  /* the fountain: as high as it is loud there */
  const float h = 8 + 112 * l, s = 4 * sinf(T * 5 + u * 2);
  for (int e = -1; e <= 1; e += 2) {
    const float k = e < 0 ? 0.56f : 0.66f, ph = e < 0 ? 1 : 2.4f, E = (float)e, X = x + E * (13 + 9 * l) + 3 * sinf(T * 4.3f + u + ph), hh = h * k * (1 + 0.07f * sinf(T * 6 + u + ph));
    TRI(q, HOT(0.48f + 0.25f * l), x + E * 4 - 7, t + 4, X, t - hh, x + E * 4 + 2, t + 4); TRI(q, HOT(0.34f + 0.25f * l), x + E * 4 + 2, t + 4, X, t - hh, x + E * 4 + 9, t + 4);
  }
  TRI(q, HOT(0.55f + 0.3f * l), x - c + 2, t + 4, x - 4 + s, t - h * 0.55f, x + s * 0.6f, t - h); TRI(q, HOT(0.80f + 0.2f * l), x - c + 2, t + 4, x + s * 0.6f, t - h, x + 5, t + 4); TRI(q, HOT(0.42f + 0.3f * l), x + 5, t + 4, x + s * 0.6f, t - h, x + c - 2, t + 4);
  const float y1 = mixf(t, LV_BASE, 0.42f), y2 = LV_BASE + 4, g = 0.20f * l;
  TRI(q, ROCK(0.62f + 0.7f * g), x - c, t, x - 3, t + 7, x - 46, y1 + 8); TRI(q, ROCK(0.52f + 0.9f * g), x - 3, t + 7, x - 6, y1 - 5, x - 46, y1 + 8); TRI(q, ROCK(0.40f + 0.9f * g), x - 3, t + 7, x + c, t, x - 6, y1 - 5);
  TRI(q, ROCK(0.26f + 0.6f * g), x + c, t, x + 43, y1 + 2, x - 6, y1 - 5); TRI(q, ROCK(0.50f + 0.3f * g), x - 46, y1 + 8, x - 16, y2, x - w, y2); TRI(q, ROCK(0.42f + 0.3f * g), x - 46, y1 + 8, x - 6, y1 - 5, x - 16, y2);
  TRI(q, ROCK(0.30f + 0.3f * g), x - 6, y1 - 5, x + 20, y2, x - 16, y2); TRI(q, ROCK(0.24f + 0.3f * g), x - 6, y1 - 5, x + 43, y1 + 2, x + 20, y2); TRI(q, ROCK(0.15f + 0.2f * g), x + 43, y1 + 2, x + w, y2, x + 20, y2);
  /* lava runs down it, further the louder */
  const float L = in1(l * 1.25f), Q[5][2] = { { x - 4, t + 6 }, { x - 12, mixf(t, LV_BASE, 0.24f) }, { x - 4, mixf(t, LV_BASE, 0.46f) }, { x - 16, mixf(t, LV_BASE, 0.68f) }, { x - 8, mixf(t, LV_BASE, 0.93f) } };
  for (int k = 0; k < 4; k++) {
    const float v = in1(L * 4 - (float)k); if (v <= 0) break;
    const float ax = Q[k][0], ay = Q[k][1], ex = mixf(ax, Q[k + 1][0], v), ey = mixf(ay, Q[k + 1][1], v), z = 6.5f - 0.9f * (float)k;
    TRI(q, HOT(0.72f - 0.05f * (float)k + 0.2f * l), ax - z, ay, ex - z * 0.9f, ey, ex + z * 0.3f, ey); TRI(q, HOT(0.50f - 0.04f * (float)k + 0.2f * l), ax - z, ay, ex + z * 0.3f, ey, ax + z, ay); TRI(q, HOT(0.36f + 0.2f * l), ax + z, ay, ex + z * 0.3f, ey, ex + z * 0.9f, ey);
  }
  if (i % 2 == 0) ink_word(q, LW_60 + i / 2, x, LV_BASE + 16, 16, LV_SUN, LV_INK, AGM_CENTER);
}

/* it looks to the left, at the mountains it lights */
#define G(a, b) -1.4f * (a), 1.4f * (b)
static void lv_dragon(ink *q, lv_seen *s, const agm_look *now, float drv, float ton) {
  const float T = s->t, x = near(&s->x, mixf(150, 872, ton), now, 0.05f), y = near(&s->y, mixf(190, 92, drv), now, 0.05f) + 4 * sinf(T * 1.7f), f = sinf(T * 5.2f);
  /* the flame, down to the mountains */
  const float L = 18 + 134 * drv * (1 + 0.05f * sinf(T * 17)), W = 8 + 19 * drv, a = x - 85, b = y + 9, c = a - L * 0.72f, d = b + L * 0.62f;
  TRI(q, HOT(0.95f), a, b - 3, mixf(a, c, 0.5f) + W * 0.5f, mixf(b, d, 0.5f) + W * 0.7f, c, d); TRI(q, HOT(0.72f), a, b - 3, c, d, mixf(a, c, 0.5f) - W * 0.6f, mixf(b, d, 0.5f) - W * 0.6f);
  TRI(q, HOT(0.5f), mixf(a, c, 0.45f) + W * 0.5f, mixf(b, d, 0.45f) + W * 0.7f, c, d, mixf(a, c, 0.72f) + W * 0.9f, mixf(b, d, 0.72f) + W * 0.4f);
  const ink_sheet was = q->m; sheet_move(q, x, y);
  /* far wing, tail, body */
  const float wy = -44 * f - 14, t1 = 5 * sinf(T * 2.6f), t2 = 10 * sinf(T * 2.6f - 0.8f);
  TRI(q, GRN(0.22f), G(-4, -8), G(4, wy * 0.9f - 8), G(-44, wy * 0.6f)); TRI(q, GRN(0.16f), G(-4, -8), G(-44, wy * 0.6f), G(-30, 0));
  TRI(q, GRN(0.40f), G(-26, -6), G(-62, -2 + t1), G(-28, 9)); TRI(q, GRN(0.30f), G(-60, -6 + t1), G(-92, -10 + t2), G(-60, 4 + t1)); TRI(q, HOT(0.55f), G(-90, -18 + t2), G(-112, -12 + t2), G(-90, -3 + t2));
  TRI(q, GRN(0.66f), G(20, -12), G(-28, -8), G(-4, -19)); TRI(q, GRN(0.50f), G(20, -12), G(-28, -8), G(-2, 4)); TRI(q, GRN(0.36f), G(-28, -8), G(-28, 9), G(-2, 4)); TRI(q, GRN(0.90f), G(22, -10), G(-2, 4), G(14, 13));
  TRI(q, GRN(0.78f), G(-2, 4), G(-28, 9), G(14, 13)); TRI(q, GRN(0.30f), G(-16, 8), G(-24, 22), G(-26, 8)); TRI(q, GRN(0.38f), G(8, 11), G(4, 24), G(-3, 11));
  for (int k = 0; k < 4; k++) { const float n = (float)k; TRI(q, HOT(0.62f - 0.06f * n), G(14 - n * 12, -14 + fabsf(n - 1) * 1.5f), G(7 - n * 12, -25 + n * 2), G(3 - n * 12, -13 + n * 1.6f)); }
  /* neck and head */
  const float jaw = 3 + 6 * drv + 2 * sinf(T * 9) * drv;
  TRI(q, GRN(0.62f), G(18, -13), G(38, -20), G(40, -8)); TRI(q, GRN(0.48f), G(18, -13), G(40, -8), G(18, 8)); TRI(q, GRN(0.72f), G(34, -22), G(50, -23), G(44, -5)); TRI(q, GRN(0.84f), G(50, -23), G(66, -8), G(44, -5));
  TRI(q, GRN(0.46f), G(34, -22), G(44, -5), G(34, -5)); TRI(q, GRN(0.58f), G(44, -5), G(65, -5), G(46, 1)); TRI(q, GRN(0.40f), G(38, -3), G(60, jaw + 2), G(40, 6)); TRI(q, HOT(0.75f), G(38, -22), G(26, -38), G(44, -23)); TRI(q, HOT(0.6f), G(46, -23), G(38, -39), G(50, -22));
  ink_oval(q, G(50, -14), 4.6f, 4.6f, 0, 0xfff4b0ffu, 0); ink_oval(q, G(51, -14), 2.2f, 2.2f, 0, LV_INK, 0);
  /* near wing */
  TRI(q, GRN(0.82f), G(8, -10), G(20, wy - 10), G(-10, wy - 2)); TRI(q, GRN(0.64f), G(8, -10), G(-10, wy - 2), G(-42, wy * 0.7f + 6)); TRI(q, GRN(0.44f), G(8, -10), G(-42, wy * 0.7f + 6), G(-20, -4));
  ink_bead(q, now, 0, G(-2, 2), 6, LV_INK); q->m = was;
  const float X = minf(880, maxf(120, x + 24)), up = maxf(20, y - 72), below = y + 60, XX = X + (x < 300 ? 60 : 10);
  ink_word(q, LW_DRIVE, X - 5, up, 19, LV_CRM, LV_INK, AGM_RIGHT); ink_value(q, SD_DRIVE, X + 5, up, 19, LV_CRM, LV_INK, 0);
  ink_word(q, LW_TONE, XX - 5, below, 17, LV_SUN, LV_INK, AGM_RIGHT); ink_value(q, SD_TONE, XX + 5, below, 17, LV_SUN, LV_INK, 0);
  agm_handle(q->to, 0, x - 88, y - 46, 170, 94, SD_TONE, SD_DRIVE);
}

static float lv_hang(float x, float Y, float d, float u, int up) { return up ? Y - 10 + d * 4 * u * (1 - u) : x - 46 + 92 * u; }
static void lv_things(ink *q, lv_seen *s, const agm_look *now, const float *p) {
  const float Y = 550, T = s->t; const ink_sheet was = q->m; float x = 64;
  { /* Bass: the boulder that goes into the fire first */
    const float r = 13 + 23 * p[SD_BASS]; lv_solid(q, s, &s->rough, x, Y + 30 - r, r, T * 0.25f, LV_ROCK, 5, 0.12f, 0.95f); ink_bead(q, now, 1, x, Y + 30 - r, 6, LV_INK); }
  { x += 124.5f; const float y = Y - 2, R = 25; /* Fuzz: the cactus grows its spines */
    for (int i = 0; i < 14; i++) {
      const float a = (float)i / 14 * TAU + 0.1f, L = 3 + 18 * p[SD_FUZZ] * (1 + 0.06f * sinf(T * 11 + (float)i * 2));
      TRI(q, STL(0.95f - 0.3f * (float)(i % 2)), x + (R - 3) * cosf(a - 0.1f), y + (R - 3) * sinf(a - 0.1f), x + (R + L) * cosf(a), y + (R + L) * sinf(a), x + (R - 3) * cosf(a + 0.1f), y + (R - 3) * sinf(a + 0.1f));
    }
    lv_solid(q, s, &s->smooth, x, y, 26, 0.3f + 0.1f * sinf(T), LV_GRN, 5, 0.1f, 0.8f); TRI(q, HOT(0.6f), x - 9, y - 24, x - 3, y - 36, x + 1, y - 24); TRI(q, HOT(0.8f), x - 3, y - 24, x + 5, y - 37, x + 9, y - 23); ink_bead(q, now, 2, x, y + 2, 6, LV_INK); }
  { x += 124.5f; const float o = (0.08f + 0.50f * p[SD_BITE]) * (1 + 0.05f * sinf(T * 3)); /* Bite: jaws */
    for (int e = -1; e <= 1; e += 2) {
      const float E = (float)e, c = e < 0 ? 0.44f : 0.72f; sheet_move(q, x + 30, Y + 4); sheet_turn(q, E * o);
      TRI(q, GRN(c), 6, 0, -20, E * -19, -62, E * -5); TRI(q, GRN(c - 0.16f), 6, 0, -62, E * -5, -60, 0);
      for (int k = 0; k < 5; k++) { const float n = (float)k * 11; TRI(q, STL(0.95f - 0.2f * (float)(k % 2)), -56 + n, 0, -46 + n, 0, -51 + n, E * (7 + 5 * p[SD_BITE])); }
      if (e > 0) { ink_oval(q, -22, -11, 4.4f, 4.4f, 0, 0xfff4b0ffu, 0); ink_oval(q, -23, -11, 2, 2, 0, LV_INK, 0); }
      q->m = was;
    }
    TRI(q, GRN(0.3f), x + 28, Y - 10, x + 48, Y + 6, x + 28, Y + 18); ink_bead(q, now, 3, x + 32, Y + 4, 6, LV_INK); }
  { x += 124.5f; const float d = 4 + 38 * p[SD_SAG] * (1 + 0.08f * sinf(T * 2.2f)); /* Sag: the bridge gives way under a load */
    for (int e = -1; e <= 1; e += 2) { const float X = x + (float)e * 50; TRI(q, WOOD(0.7f), X - 5, Y - 28, X, Y - 28, X - 4, Y + 36); QUAD(q, WOOD(0.35f), X, Y - 28, X + 5, Y - 28, X + 4, Y + 36, X - 4, Y + 36); }
    for (int i = 0; i < 7; i++) {
      const float u = ((float)i + 0.08f) / 7, v = ((float)i + 0.92f) / 7, ax = lv_hang(x, Y, d, u, 0), ay = lv_hang(x, Y, d, u, 1), bx = lv_hang(x, Y, d, v, 0), by = lv_hang(x, Y, d, v, 1);
      TRI(q, WOOD(0.9f - 0.12f * (float)(i % 2)), ax, ay, bx, by, bx, by + 4); TRI(q, WOOD(0.5f), ax, ay, bx, by + 4, ax, ay + 6);
    }
    const float my = lv_hang(x, Y, d, 0.5f, 1); lv_solid(q, s, &s->smooth, x, my - 10, 12, T * 0.3f, LV_HOT, 5, 0.2f, 0.8f); ink_bead(q, now, 4, x, my - 10, 6, LV_INK); }
  { x += 124.5f; const float y0 = Y - 32, h = 12 + 50 * p[SD_GATE]; /* Gate: it comes down on what is quiet */
    for (int e = -1; e <= 1; e += 2) { const float X = x + (float)e * 42; TRI(q, ROCK(0.72f), X - 9, Y + 34, X - 9, Y - 38, X + 2, Y + 34); TRI(q, ROCK(0.5f), X - 9, Y - 38, X + 9, Y - 38, X + 2, Y + 34); TRI(q, ROCK(0.34f), X + 9, Y - 38, X + 9, Y + 34, X + 2, Y + 34); }
    for (int i = 0; i < 5; i++) { const float a = x - 27 + 13.5f * (float)i; QUAD(q, STL(0.72f), a - 2.6f, y0, a, y0, a, y0 + h, a - 2.6f, y0 + h - 6); QUAD(q, STL(0.45f), a, y0, a + 2.6f, y0, a + 2.6f, y0 + h - 6, a, y0 + h); }
    for (float k = 0; k < h - 8; k += 16) QUAD(q, STL(0.58f), x - 32, y0 + 8 + k, x + 32, y0 + 8 + k, x + 32, y0 + 11 + k, x - 32, y0 + 11 + k);
    TRI(q, ROCK(0.85f), x - 54, Y - 40, x, Y - 53, x + 54, Y - 40); QUAD(q, ROCK(0.6f), x - 54, Y - 40, x + 54, Y - 40, x + 50, Y - 31, x - 50, Y - 31); ink_bead(q, now, 5, x, y0 + h - 4, 6, LV_INK); }
  { x += 124.5f; const float X = x + 8 * sinf(T * 1.2f), y = Y + 14 - 38 * p[SD_AIR] + 2 * sinf(T * 2); /* Air: a kite that wants higher */
    ink_begin(q); ink_to(q, x - 28, Y + 36); ink_bend(q, x - 28, Y + 36, x - 20, y + 24, X, y + 6, 8); ink_line(q, 1.8f, 0xdce8ffffu);
    sheet_move(q, X, y); sheet_turn(q, 0.16f * sinf(T * 1.4f)); TRI(q, STL(0.9f), 0, -25, -18, -4, 0, -2); TRI(q, STL(0.66f), 0, -25, 18, -4, 0, -2); TRI(q, HOT(0.8f), -18, -4, 0, 24, 0, -2); TRI(q, HOT(0.55f), 18, -4, 0, 24, 0, -2); ink_bead(q, now, 6, 0, -4, 6, LV_INK); q->m = was;
    for (int k = 0; k < 3; k++) { const float n = (float)k, u = X + 5 * sinf(T * 3 - n) - n * 5, w = y + 30 + n * 9; if (w > Y + 34) break; TRI(q, HOT(0.85f - 0.1f * n), u - 5, w - 3, u, w, u - 5, w + 3); TRI(q, HOT(0.6f), u + 5, w - 3, u, w, u + 5, w + 3); } }
  { x += 124.5f; const float m = p[SD_MIX], y = Y + 32, h = 56, t = y - 4 - (h - 8) * m, w = mixf(22, 36, m * 0.9f) - 4; /* Mix: how full the crucible is */
    QUAD(q, STL(0.34f), x - 22, y, x - 36, y - h, x + 36, y - h, x + 22, y);
    if (m > 0.01f) {
      TRI(q, HOT(0.46f), x - 18, y - 4, x - w, t, x, y - 4); TRI(q, HOT(0.66f), x - w, t, x + w, t, x, y - 4); TRI(q, HOT(0.34f), x + w, t, x + 18, y - 4, x, y - 4);
      for (int k = 0; k < 4; k++) { const float n = (float)k; TRI(q, HOT(0.95f - 0.12f * (float)(k % 2)), x - w + n * w / 2, t, x - w + (n + 1) * w / 2, t, x - w + (n + 0.5f) * w / 2, t - 3 - 3 * sinf(T * 3 + n * 2)); }
    }
    QUAD(q, STL(0.85f), x - 27, y, x - 41, y - h, x - 36, y - h, x - 22, y); QUAD(q, STL(0.5f), x + 22, y, x + 36, y - h, x + 41, y - h, x + 27, y); QUAD(q, STL(0.68f), x - 27, y, x + 27, y, x + 22, y + 6, x - 22, y + 6); ink_bead(q, now, 7, x, t, 6, LV_INK); }
  { x += 124.5f; /* Level: a horn */
    TRI(q, WOOD(0.9f), x - 42, Y - 5, x + 4, Y - 28, x + 4, Y - 2); TRI(q, WOOD(0.66f), x - 42, Y - 5, x + 4, Y - 2, x - 42, Y + 7); TRI(q, WOOD(0.4f), x - 42, Y + 7, x + 4, Y - 2, x + 4, Y + 28); TRI(q, WOOD(0.24f), x + 4, Y - 28, x + 12, Y, x + 4, Y + 28);
    for (int i = 0; i < 4; i++) { const float on = in1(p[SD_LEVEL] * 4.2f - (float)i), r = 20 + 9 * (float)i + 1.5f * sinf(T * 5 - (float)i); if (on <= 0) continue; q->seen = on; QUAD(q, HOT(0.9f - 0.1f * (float)i), x + r * 0.7317f, Y - r * 0.818f, x + r + 5, Y, x + r * 0.7317f, Y + r * 0.818f, x + r - 1, Y); q->seen = 1; }
    ink_bead(q, now, 8, x - 8, Y - 1, 6, LV_INK); }
  for (int i = 0; i < 8; i++) { x = 64 + 124.5f * (float)i; ink_word(q, LW_BASS + i, x, 604, 16, 0xffb98affu, LV_INK, AGM_CENTER); ink_value(q, LV_THING[i], x, 624, 18, LV_CRM, LV_INK, AGM_CENTER); agm_handle(q->to, 1 + i, x - 58, 488, 116, 148, LV_THING[i], -1); }
}

static void lv_draw(void *keep, const agm_look *now, agm_list *to) {
  lv_seen *s = (lv_seen *)keep; ink q = ink_on(to); const agm_finger *f; float p[SD_ROWS];
  for (int i = 0; i < SD_ROWS; i++) p[i] = row_at(&LV_ROW[i], now->row[i]);
  if ((f = agm_held(now, 0))) {
    agm_set(to, SD_TONE, row_of(&LV_ROW[SD_TONE], p[SD_TONE] = in1(row_at(&LV_ROW[SD_TONE], f->was[0]) + (f->x - f->x0) / 722)));
    agm_set(to, SD_DRIVE, row_of(&LV_ROW[SD_DRIVE], p[SD_DRIVE] = in1(row_at(&LV_ROW[SD_DRIVE], f->was[1]) - (f->y - f->y0) / 180)));
  }
  for (int i = 0; i < 8; i++) if ((f = agm_held(now, 1 + i))) { const int r = LV_THING[i]; agm_set(to, r, row_of(&LV_ROW[r], p[r] = in1(row_at(&LV_ROW[r], f->was[0]) + ((f->x - f->x0) - (f->y - f->y0)) / 200))); }
  if (!s->woke) { s->woke = 1; s->luck = 8; lv_make(s, &s->smooth, 0.10f, 3); lv_make(s, &s->rough, 0.28f, 6); }
  const float dt = now->step; if (!now->calm) s->t = fmodf(s->t + dt, 20 * TAU);     /* (every sine goes round whole in that) */
  for (int i = 0; i < SD_ROWS; i++) p[i] = near(&s->row[i], p[i], now, 0.05f);
  for (int i = 0; i < SD_FIELDS; i++) { float a = 0; for (int g = 0; g < SD_GLOWS; g++) a += now->view[65 + SD_GLOWS * i + g]; near(&s->heat[i], powf(in1(a / SD_GLOWS * 1.05f), 1.25f), now, 0.08f); }

  agm_picture(to, LV_BG, 0, 0, 1000, 640, 1);
  /* pieces of lava that are thrown up and fall: more and higher where it is louder */
  if (now->calm) s->bits = 0;
  else for (int i = 0; i < SD_FIELDS; i++) {
    const float l = s->heat[i]; if (l <= 0.1f || s->bits >= LV_MOST || chance(&s->luck) >= l * dt * 26) continue;
    lv_bit *b = &s->bit[s->bits++]; b->from = i; b->t = 0; b->x = lv_x(i) + (chance(&s->luck) - 0.5f) * 16; b->y = LV_BASE - LV_HIGH[i] + 6; b->vx = (chance(&s->luck) - 0.5f) * 64;
    b->vy = -(70 + 220 * l) * (0.75f + 0.4f * chance(&s->luck)); b->s = 5 + 7 * chance(&s->luck) * l + 2 * l; b->a = chance(&s->luck) * 6; b->w = (chance(&s->luck) - 0.5f) * 7;
  }
  for (int i = s->bits - 1; i >= 0; i--) {
    lv_bit *b = &s->bit[i]; b->t += dt; b->vy += 310 * dt; b->x += b->vx * dt; b->y += b->vy * dt; b->a += b->w * dt;
    if (b->y > LV_BASE - LV_HIGH[b->from] * 0.35f || b->t > 2.4f) { *b = s->bit[--s->bits]; continue; }
    float c[3][2]; for (int k = 0; k < 3; k++) { c[k][0] = b->x + b->s * cosf(b->a + (float)k * 2.1f); c[k][1] = b->y + b->s * sinf(b->a + (float)k * 2.1f); }
    TRI(&q, HOT(0.9f - b->t * 0.34f), c[0][0], c[0][1], c[1][0], c[1][1], b->x, b->y); TRI(&q, HOT(0.68f - b->t * 0.30f), c[1][0], c[1][1], c[2][0], c[2][1], b->x, b->y); TRI(&q, HOT(0.5f - b->t * 0.26f), c[2][0], c[2][1], c[0][0], c[0][1], b->x, b->y);
  }
  for (int i = 0; i < SD_FIELDS; i++) lv_volcano(&q, i, s->heat[i], s->t);
  lv_dragon(&q, s, now, p[SD_DRIVE], p[SD_TONE]);
  lv_things(&q, s, now, p);
}
#endif
