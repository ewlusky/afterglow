/* drawn.h - the Big Reverb's face, drawn by the module (agm.h, "A face the module draws itself").
 *
 * A valley at sunset. Every 90 ms a new ridge rises in front: the reverb alone just then, low tones by the road and high ones outside,
 * left and right (view 128..167, src/seen.h). It rolls away as time passes, so a long tail fills the valley to the horizon, and a neon
 * gate stands on the road where the tail has died away: drag it nearer or further for Decay. The plain before the first ridge is the
 * Pre-delay, and the car stands at its edge; two palms set the valley's width (Size), the sun its Mix, a star the Shimmer, a neon sign
 * shows what is kept of every pitch (Low, Damping), and the duck puts its head under while you play (Duck).
 * SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky). */
#ifndef BR_DRAWN_H
#define BR_DRAWN_H
#include "ink.h"

enum { VL_SKY };
enum { VW_DECAY, VW_MIX, VW_SIZE, VW_PRE, VW_LOW, VW_DAMP, VW_DUCK, VW_SHIMMER };
enum { VH_GATE, VH_SUN, VH_PALM_L, VH_PALM_R, VH_CAR, VH_LOW, VH_DAMP, VH_DUCK, VH_STAR };
#define VL_BANDS BR_SEEN_BANDS
#define VL_RIDGES 92
#define VL_COLS (2 * VL_BANDS + 6)
#define VL_EVERY 0.09f                                                               /* seconds from ridge to ridge */
#define VL_Y 252.0f                                                                  /* the horizon */
#define VL_CREAM 0xfff1d6ffu
#define VL_PINK 0xff4fa3ffu
#define VL_CYAN 0x49e8ffffu
#define VL_SUN 0xffd75effu
#define VL_VIOLET 0xa884ffffu
#define VL_MINT 0x7cffcbffu
#define VL_DARK 0x1a0a3cffu
#define VL_BLACK 0x14082fffu
static const ink_row VL_ROW[BR_ROWS] = { { 0, 100, 0, 0 }, { 0, 100, 0, 0 }, { 0, 100, 0, 0 }, { -24, -2, 0, 0 }, { 500, 20000, 1, 0 }, { 0.1, 120, 0, 0 }, { 0, 100, 0, 0 }, { 0, 100, 0, 0 }, { 0, 100, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { 20, 600, 1, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { -24, 12, 0, 0 } };
typedef struct { int woke, n, held; float t, acc, size, pre, shim, mix, decay, high, in, wet, low, damp, gain, duck, under; float now[2 * VL_BANDS], was[VL_RIDGES][2 * VL_BANDS], gate[4], held_y; } vl_seen;

/* how large a thing is that lies `t` seconds away, where its foot is, and how wide the valley is there */
static float vl_far(float t) { return 1 / (1 + 1.1f * t); }
static float vl_y(float t) { return VL_Y + 318 * vl_far(t); }
static float vl_x(float t) { return powf(vl_far(t), 0.36f); }
static float vl_part(float v) { return v - floorf(v); }

/* a line that glows: a wide faint one, a narrower one and the line itself over the same corners */
static void vl_neon(ink *q, uint32_t c, float w, float glow, uint32_t flags) {
  if (glow > 0) { ink_line(q, w + glow, faint(c, 0.16f))->flags |= flags; ink_line(q, w + glow * 0.42f, faint(c, 0.28f))->flags |= flags; }
  ink_line(q, w, c)->flags |= flags;
}
static void vl_star(ink *q, float x, float y, float r, uint32_t c) { ink_begin(q); for (int k = 0; k < 8; k++) { const float a = (float)k * TAU / 8, d = k % 2 ? r * 0.24f : r; ink_to(q, x + d * sinf(a), y - d * cosf(a)); } ink_fill(q, c); }
static void vl_name(ink *q, int word, int row, float x, float y, uint32_t c, uint32_t flags) { ink_word(q, word, x, y, 16, c, VL_DARK, flags); ink_value(q, row, x, y + 21, 19, VL_CREAM, VL_DARK, flags); }

static void vl_sky(ink *q, vl_seen *s) {
  const float T = s->t, shim = s->shim; static const uint32_t C[3] = { VL_CYAN, VL_MINT, VL_VIOLET };
  /* Shimmer: lights in the sky, as far as it is up, that move with the high tones of the reverb */
  if (shim > 0.01f) for (int b = 0; b < 3; b++) for (int k = 0; k < 2; k++) {
    const float B = (float)b, top = 58 + B * 30 + (float)k * 3; ink_begin(q);
    for (int x = -20; x <= 1020; x += 40) ink_to(q, (float)x, top + (16 + 12 * B) * sinf((float)x * 0.006f + T * (0.35f + B * 0.1f) + B * 2) + 10 * sinf((float)x * 0.017f - T * 0.5f));
    if (k) vl_neon(q, faint(C[b], 0.8f * shim), 1.6f, 6, AGM_SMOOTH);
    else { ink_to(q, 1020, 300); ink_to(q, -20, 300); ink_run(q, faint(C[b], 0.30f * shim), 0, 40 + B * 30, faint(C[b], 0), 0, 60 + B * 30 + shim * (34 + 70 * s->high)); }
  }
  for (int i = 0; i < (int)(shim * 26 + 0.5f); i++) vl_star(q, (float)((i * 277 + 40) % 1000), (float)(14 + (i * 83) % 170), maxf(1, 1.6f * (2.4f + (float)(i % 3) + 1.6f * s->high * sinf(T * 3 + (float)i))), i % 2 ? 0xcffbffffu : VL_CREAM);
  /* Mix: the sun stands higher the more there is of the reverb. Its dark stripes sink through it */
  const float y = 270 - 150 * s->mix, r = 92; const uint32_t halo = 0xffb15e33u;
  for (int k = 0; k < 2; k++) { const float R = r * (k ? 1.25f : 1.5f) + 4 * sinf(T * 0.8f), down = minf(1, (VL_Y + 6 - y) / R), a = asinf(maxf(-1, down)); ink_begin(q); ink_arc(q, 500, y, R, R, TAU / 2 - a, TAU + a, 32); ink_fill(q, halo); }
  float from = y - r;
  for (int k = 0; k <= 11; k++) {
    const float u = ((float)k + vl_part(T * 0.05f)) / 8, to = k < 11 ? y - r * 0.15f + u * r * 1.2f : y + r, a = maxf(from, y - r), b = minf(minf(to, y + r), VL_Y + 6); if (b > a + 0.3f) {
      const float a0 = asinf((a - y) / r), a1 = asinf((b - y) / r); const int n = k ? 4 : 12; ink_begin(q); ink_arc(q, 500, y, r, r, a0, a1, n); ink_arc(q, 500, y, r, r, TAU / 2 - a1, TAU / 2 - a0, n);
      const float t0 = (a - y + r) / (2 * r), t1 = (b - y + r) / (2 * r);
#define SUN(t) ((t) < 0.5f ? blend(0xfff08affu, 0xffa24effu, (t) * 2) : blend(0xffa24effu, 0xff3f8effu, (t) * 2 - 1))
      if (!k && t1 > 0.5f) { ink_run(q, SUN(t0), 0, a, SUN(t1), 0, b); } else ink_run(q, SUN(t0), 0, a, SUN(t1), 0, b);
#undef SUN
    }
    from = to + 2 + u * 9;
  }
}

static void vl_gate(ink *q, vl_seen *s, float t, float wide, int held) {
  const float x = maxf(0.30f, vl_x(t)) * 0.98f, w = maxf(30, (wide - 14) * x), b = vl_y(t), h = maxf(44, 182 * powf(vl_far(t), 0.55f)), r = 10;
  s->gate[0] = 500 - w; s->gate[1] = b - h; s->gate[2] = w * 2; s->gate[3] = h;
  ink_begin(q); ink_to(q, 500 - w, b); ink_to(q, 500 - w, b - h + r); ink_bend(q, 500 - w, b - h + r, 500 - w, b - h, 500 - w + r, b - h, 4); ink_to(q, 500 + w - r, b - h); ink_bend(q, 500 + w - r, b - h, 500 + w, b - h, 500 + w, b - h + r, 4); ink_to(q, 500 + w, b);
  ink_fill(q, 0xffd0f01au); vl_neon(q, VL_PINK, held ? 6 : 5, 20, 0); ink_line(q, 2.6f, 0xffeaf6ffu);
  ink_begin(q); ink_to(q, 500 - w * 1.25f, b); ink_to(q, 500 + w * 1.25f, b); vl_neon(q, 0xff9ed080u, 1.6f, 8, 0);
}

static void vl_land(ink *q, vl_seen *s, const agm_look *now, float tail) {
  agm_list *to = q->to; const float T = s->t, wide = 70 + 150 * s->size, fr = now->calm ? 0 : s->acc / VL_EVERY; int gated = 0, behind = 0; float bx[VL_COLS], by[VL_COLS], back = 0;
  ink_begin(q); ink_to(q, 0, VL_Y + 3); ink_to(q, 1000, VL_Y + 3); ink_to(q, 1000, 640); ink_to(q, 0, 640); ink_run(q, 0x8a2472ffu, 0, VL_Y, 0x4a1560ffu, 0, VL_Y + 90);
  for (int i = VL_RIDGES - 1; i >= -1; i--) {
    /* ridge i: how long ago it was heard, and its line from the far left over the road to the far right */
    const float t = (i < 0 ? 0 : ((float)i + fr) * VL_EVERY) + s->pre, before = ((float)i + 1 + fr) * VL_EVERY + s->pre, y0 = vl_y(t), x = vl_x(t), size = powf(vl_far(t), 0.62f), gap = y0 - vl_y(before), far = in1(t / 5.5f);
    float still[2 * VL_BANDS]; const float *row = i < 0 ? s->now : s->was[i]; const int id = now->calm ? i + 1 : (i < 0 ? s->n : s->n - i - 1) & 1023;
    /* with less motion nothing rolls: the valley is what sounds now, as it will have died away by then */
    if (now->calm && i >= 0) { for (int k = 0; k < 2 * VL_BANDS; k++) still[k] = maxf(0, s->now[k] - 1.2f * (float)(i + 1) * VL_EVERY / maxf(0.1f, tail - s->pre)); row = still; }
    if (!gated && before < tail) { gated = 1; vl_gate(q, s, tail, wide, now->fingers && agm_held(now, VH_GATE)); }
    if (gap < 0.25f && i % 3 && i >= 0) continue;
    ink_begin(q); const int first = to->corners; float top[VL_COLS];
    for (int c = 0; c < VL_COLS; c++) {
      const int side = c < VL_COLS / 2 ? -1 : 1, k = side < 0 ? VL_COLS / 2 - 1 - c : c - VL_COLS / 2; const float K = (float)k, v = k < VL_BANDS ? row[(side < 0 ? 0 : VL_BANDS) + k] : 0;
      const float X = (float)side * (wide + K * (30 + K * 0.8f) + (k >= VL_BANDS ? 220 * (float)(k - VL_BANDS + 1) : 0)), jag = 0.80f + 0.306f * vl_part(sinf(K * 12.9f + (float)id * 4.1f) * 437.585f);
      top[c] = y0 - (v > 0 ? 176 * powf(v, 1.45f) * (k == 0 ? 0 : k == 1 ? 0.62f : 1) * jag * size : 0); ink_to(q, 500 + X * x, top[c]);
    }
    const int line = to->corners - first;
    if (i >= 0) {
      const float foot = vl_y(((float)i - 1 < 0 ? 0 : ((float)i - 1 + fr) * VL_EVERY) + s->pre) + 1; ink_to(q, 1000 + 900, foot); ink_to(q, -900, foot); ink_fill(q, blend(0x1d0b45ffu, 0x82226fffu, powf(far, 0.7f)));
      agm_line(to, first, mixf(2, 1, far), faint(blend(VL_PINK, 0xffb469ffu, powf(far, 0.8f)), 0.9f * (1 - far * 0.86f)))->j = line;
    }
    /* the lines that run up the valley, from ridge to ridge */
    if (behind && y0 - back > 1.4f) { ink_begin(q); for (int c = 0; c < VL_COLS; c++) { const float X = to->xy[2 * (first + c)]; if ((X < -60 && bx[c] < -60) || (X > 1060 && bx[c] > 1060)) continue; ink_to(q, bx[c], by[c]); ink_to(q, X, top[c]); } ink_line(q, 1.1f, faint(blend(VL_PINK, 0xffb469ffu, powf(far, 0.8f)), 0.5f * (1 - far * 0.55f)))->flags |= AGM_PAIRS; }
    for (int c = 0; c < VL_COLS; c++) { bx[c] = to->xy[2 * (first + c)]; by[c] = top[c]; } behind = 1; back = y0;
    if (i >= 0) continue;
    /* the newest ridge: the plain before it is the pre-delay, and through its cut one sees what sounds this moment, tone by tone */
    ink_to(q, 1500, 660); ink_to(q, -500, 660); ink_run(q, 0x1d0b45ffu, 0, y0, 0x10072effu, 0, 640);
    for (int k = 0; k < 3; k++) agm_line(to, first, k == 0 ? 11.4f : k == 1 ? 6.2f : 2.4f, faint(VL_PINK, k == 0 ? 0.16f : k == 1 ? 0.28f : 1))->j = line;
    ink_begin(q); for (int c = 0; c < VL_COLS; c++) ink_to(q, to->xy[2 * (first + c)], top[c]); ink_to(q, 1900, y0 + 1); ink_to(q, -900, y0 + 1); ink_run(q, 0xff4fa38cu, 0, y0 - 170, 0x7828a01au, 0, y0);
    ink_begin(q); for (int c = 0; c < VL_COLS; c++) if (top[c] < y0 - 2) { const float X = to->xy[2 * (first + c)]; ink_to(q, X, top[c]); ink_to(q, X, y0); }
    if (to->corners > q->first) ink_line(q, 1.6f, 0xff9ed08cu)->flags |= AGM_PAIRS;
    ink_begin(q); const float X = vl_x(s->pre);
    for (int k = -14; k <= 14; k++) { ink_to(q, 500 + 70 * (float)k * X, y0); ink_to(q, 500 + 94.5f * (float)k, 640); }
    for (int k = 0; k < 5; k++) { const float u = ((float)k + 1 - vl_part(T * 0.5f)) / 5, y = mixf(y0, 640, u * u); ink_to(q, 0, y); ink_to(q, 1000, y); }
    ink_line(q, 1.1f, faint(VL_VIOLET, 0.34f))->flags |= AGM_PAIRS;
  }
  if (!gated) vl_gate(q, s, tail, wide, agm_held(now, VH_GATE) != 0);
  /* the road, and its dashes going the way the sound goes */
  for (int e = -1; e <= 1; e += 2) { ink_begin(q); float t = -0.16f; for (int k = 0; k < 60 && t < tail; k++, t += 0.12f * (1 + maxf(0, t) * 0.5f)) ink_to(q, 500 + (float)e * 42.5f * vl_x(t), vl_y(t)); ink_to(q, 500 + (float)e * 42.5f * vl_x(tail), vl_y(tail)); vl_neon(q, VL_CYAN, 1.8f, 6, 0); }
  for (int k = 0; k < 26; k++) { const float t = ((float)k + vl_part(T * 0.8f)) * 0.32f - 0.16f; if (t > tail - 0.1f) break; LINE(q, 4 * vl_far(t) + 0.6f, VL_CREAM, 500, vl_y(t), 500, vl_y(t + 0.12f)); }
}

static float vl_palm_x(const vl_seen *s) { return (110 + 150 * s->size) * 1.16f; }
static void vl_palms(ink *q, vl_seen *s, const agm_look *now) {
  const float T = s->t, foot = vl_y(0.16f + s->pre * 0.4f), px = vl_palm_x(s);
  for (int e = -1; e <= 1; e += 2) {
    const float E = (float)e, x = 500 + E * px, y = foot + 10, h = 150, sw = 0.03f * sinf(T * 1.1f + E) + 0.05f * s->wet * sinf(T * 2.3f + E), tx = x - E * 26 + h * sw, ty = y - h;
    ink_begin(q); ink_to(q, x - 5, y); ink_bend(q, x - 5, y, x + E * 10, y - h * 0.55f, tx - 3, ty, 8); ink_to(q, tx + 3, ty); ink_bend(q, tx + 3, ty, x + E * 10 + 9, y - h * 0.5f, x + 6, y, 8); ink_fill(q, VL_BLACK); vl_neon(q, VL_VIOLET, 2, 7, AGM_CLOSED);
    for (int k = 0; k < 6; k++) {
      const float K = (float)k, a = -TAU / 4 + (K - 2.5f) * 0.62f + sw * 2 + 0.05f * sinf(T * 1.7f + K), L = 58 - 4 * fabsf(K - 2.5f), ex = tx + L * cosf(a), ey = ty + L * sinf(a) * 0.62f + 20 * cosf(a) * cosf(a), mx = (tx + ex) / 2, my = (ty + ey) / 2 - 16;
      ink_begin(q); ink_to(q, tx, ty); ink_bend(q, tx, ty, mx, my - 7, ex, ey, 7); ink_bend(q, ex, ey, mx, my + 10, tx, ty, 6); ink_fill(q, VL_BLACK); vl_neon(q, VL_MINT, 1.9f, 7, AGM_CLOSED);
    }
    ink_bead(q, now, e < 0 ? VH_PALM_L : VH_PALM_R, tx, ty, 0, VL_BLACK);
    agm_handle(q->to, e < 0 ? VH_PALM_L : VH_PALM_R, x - (e < 0 ? 56 : 44), vl_y(0.16f) - 160, 100, e < 0 ? 206 : 170, BR_SIZE, -1);
  }
  vl_name(q, VW_SIZE, BR_SIZE, 500 - px, foot + 28, VL_MINT, AGM_CENTER);
}

static void vl_car(ink *q, vl_seen *s, const agm_look *now) {
  const ink_sheet was = q->m; const float foot = vl_y(maxf(-0.02f, s->pre - 0.05f)) + 24, z = mixf(1, 0.72f, in1(s->pre / 0.43f));
  sheet_move(q, 500, foot + 1.2f * sinf(s->t * 13)); sheet_grow(q, z, z);
  ink_oval(q, 0, 6, 66, 8, 0, 0x080318b3u, 0); ink_box(q, -53, -6, 18, 13, 0x090318ffu); ink_box(q, 35, -6, 18, 13, 0x090318ffu);
  static const float B[12][2] = { { -56, 0 }, { -58, -18 }, { -50, -26 }, { -34, -29 }, { -24, -46 }, { 24, -46 }, { 34, -29 }, { 50, -26 }, { 58, -18 }, { 56, 0 } };
  ink_begin(q); for (int i = 0; i < 10; i++) ink_to(q, B[i][0], B[i][1]); ink_fill(q, 0x2a1160ffu); vl_neon(q, VL_CYAN, 2.3f, 8, AGM_CLOSED);
  ink_begin(q); ink_to(q, -29, -31); ink_to(q, -20, -43); ink_to(q, 20, -43); ink_to(q, 29, -31); ink_fill(q, 0xff7a6bbfu);
  ink_begin(q); for (int k = 0; k < 4; k++) { const float K = (float)k; ink_to(q, -28 + K * 2.4f, -33 - K * 3); ink_to(q, 28 - K * 2.4f, -33 - K * 3); } ink_line(q, 1.5f, 0x2a1160ffu)->flags |= AGM_PAIRS;
  /* its tail lights: what goes in */
  for (int e = -1; e <= 1; e += 2) { const float x = (float)e * 35; ink_begin(q); ink_to(q, x - 13, -21); ink_to(q, x + 13, -21); ink_to(q, x + 15, -19); ink_to(q, x + 15, -15); ink_to(q, x + 13, -13); ink_to(q, x - 13, -13); ink_to(q, x - 15, -15); ink_to(q, x - 15, -19); ink_fill(q, blend(0x6b1440ffu, 0xff5a7effu, 0.25f + 0.75f * s->in)); vl_neon(q, faint(0xff5a7effu, 0.5f * s->in), 2, 12, AGM_CLOSED); }
  ink_begin(q); ink_to(q, -52, -7); ink_to(q, 52, -7); vl_neon(q, VL_PINK, 1.8f, 4, 0); ink_bead(q, now, VH_CAR, 0, -20, 0, VL_BLACK); q->m = was;
  ink_word(q, VW_PRE, 504, 621, 16, VL_CREAM, 0x10072effu, AGM_RIGHT); ink_number(q, floorf(now->row[BR_PREDELAY] * 10 + 0.5f) / 10, AGM_AS_MS, 512, 621, 18, VL_CREAM, 0x10072effu, 0);
  agm_handle(q->to, VH_CAR, 430, foot - 60, 140, 76 + maxf(0, 560 - foot), BR_PREDELAY, -1);
}

/* the neon sign: what the reverb keeps of every pitch from 20 Hz to 20 kHz, and in it what sounds of it now */
#define SX 30.0f
#define SY 38.0f
#define SW 206.0f
#define SH 92.0f
static float vl_keeps(const vl_seen *s, float hz) { const float a = hz / expf(s->low), a4 = a * a * a * a, b = hz / expf(s->damp), b2 = b * b, d = 10 * log10f(a4 / (1 + a4) + 1e-6f) + s->gain * b2 / (1 + b2); return SY + 10 + in1(-d / 26) * (SH - 14); }
static float vl_pitch(float hz) { return SX + SW * logf(hz / 20) / logf(1000); }
static void vl_sign(ink *q, vl_seen *s, const agm_look *now) {
  for (int k = 0; k < 2; k++) { const float x = SX + SW * (k ? 0.8f : 0.2f); ink_begin(q); ink_to(q, x, SY + SH); ink_to(q, x, SY + SH + 64); vl_neon(q, VL_VIOLET, 2, 3, 0); }
  { const float x = SX - 10, y = SY - 12, w = SW + 20, h = SH + 20, r = 12; ink_begin(q); ink_arc(q, x + w - r, y + r, r, r, -TAU / 4, 0, 4); ink_arc(q, x + w - r, y + h - r, r, r, 0, TAU / 4, 4); ink_arc(q, x + r, y + h - r, r, r, TAU / 4, TAU / 2, 4); ink_arc(q, x + r, y + r, r, r, TAU / 2, TAU * 0.75f, 4); ink_fill(q, 0x140834e6u); vl_neon(q, VL_PINK, 2.6f, 10, AGM_CLOSED); }
  ink_begin(q); for (float hz = 100; hz < 20000; hz *= 10) { ink_to(q, vl_pitch(hz), SY); ink_to(q, vl_pitch(hz), SY + SH); } ink_line(q, 1, faint(VL_VIOLET, 0.35f))->flags |= AGM_PAIRS;
  for (int k = 0; k < 26; k++) {
    const float hz = 20 * powf(1000, ((float)k + 0.5f) / 26), x = SX + SW * (float)k / 26, t = vl_keeps(s, hz), h = SY + SH - t; const int i = (int)(in1(logf(hz / 40) / logf(400)) * (VL_BANDS - 1) + 0.5f); const float l = (s->now[i] + s->now[VL_BANDS + i]) / 2 * (hz < 35 ? 0.3f : 1);
    ink_box(q, x + 1, t, SW / 26 - 2, h, faint(VL_VIOLET, 0.20f)); if (l > 0.01f) ink_box(q, x + 1, SY + SH - h * l, SW / 26 - 2, h * l, faint(blend(VL_PINK, VL_SUN, (float)k / 26), 0.85f));
  }
  ink_begin(q); for (int k = 0; k <= 40; k++) { const float hz = 20 * powf(1000, (float)k / 40); ink_to(q, vl_pitch(hz), vl_keeps(s, hz)); } vl_neon(q, VL_CYAN, 2.6f, 8, 0);
  const float lo = maxf(24, expf(s->low)), hi = expf(s->damp); ink_bead(q, now, VH_LOW, vl_pitch(lo), vl_keeps(s, lo), 0, VL_BLACK); ink_bead(q, now, VH_DAMP, minf(SX + SW - 4, vl_pitch(hi)), vl_keeps(s, hi), 0, VL_BLACK);
  const float y = SY + SH + 23; ink_word(q, VW_LOW, SX - 4, y, 16, VL_SUN, VL_DARK, 0); ink_value(q, BR_LOW, SX - 4, y + 20, 17, VL_CREAM, VL_DARK, 0); ink_word(q, VW_DAMP, SX + SW + 4, y, 16, VL_CYAN, VL_DARK, AGM_RIGHT); ink_value(q, BR_DAMPFREQ, SX + SW + 4, y + 20, 17, VL_CREAM, VL_DARK, AGM_RIGHT); ink_value(q, BR_DAMPGAIN, SX + SW + 4, y + 40, 17, VL_CREAM, VL_DARK, AGM_RIGHT);
  agm_handle(q->to, VH_LOW, 18, 26, 92, 166, BR_LOW, -1); agm_handle(q->to, VH_DAMP, 112, 26, 138, 166, BR_DAMPFREQ, BR_DAMPGAIN);
}

/* Duck does what it says: it puts its head under while you play */
static void vl_duck(ink *q, vl_seen *s, const agm_look *now) {
  const ink_sheet was = q->m; const float T = s->t, x = 900, y = 556, d = s->under;
  sheet_move(q, x, y + 2 * sinf(T * 1.5f)); sheet_turn(q, 0.05f * sinf(T * 1.1f) + 0.34f * d);
  ink_begin(q); ink_to(q, -42, -8); ink_bend(q, -42, -8, -50, -24, -38, -20, 4); ink_bend(q, -38, -20, -10, -10, 8, -16, 6); ink_bend(q, 8, -16, 38, -16, 36, 4, 6); ink_bend(q, 36, 4, 30, 24, -6, 23, 6); ink_bend(q, -6, 23, -36, 22, -42, -8, 6); ink_fill(q, VL_BLACK); vl_neon(q, VL_SUN, 2.4f, 9, AGM_CLOSED);
  ink_begin(q); ink_to(q, -20, 2); ink_bend(q, -20, 2, -6, 16, 12, 4, 6); vl_neon(q, VL_SUN, 1.8f, 3, 0); const ink_sheet body = q->m;
  sheet_move(q, 18, -14); sheet_turn(q, 1.9f * d); ink_begin(q); ink_to(q, -12, 8); ink_bend(q, -12, 8, -10, -10, -7, -14, 4); ink_arc(q, 6, -22, 16, 16, TAU * 0.43f, TAU * 1.125f, 14); { const float ax = 6 + 16 * cosf(TAU * 1.125f), ay = -22 + 16 * sinf(TAU * 1.125f); ink_bend(q, ax, ay, 12, -4, 14, 8, 4); } ink_fill(q, VL_BLACK); vl_neon(q, VL_SUN, 2.4f, 9, 0);
  ink_begin(q); ink_to(q, 21, -26); ink_to(q, 38, -21); ink_to(q, 21, -16); vl_neon(q, 0xff9a56ffu, 2.6f, 7, 0); ink_oval(q, 9, -26, 2.3f, 2.3f, 0, VL_CREAM, 0);
  q->m = body; ink_bead(q, now, VH_DUCK, -20, -2, 0, VL_BLACK); q->m = was;
  ink_begin(q); for (int u = -58; u <= 58; u += 4) ink_to(q, x + (float)u, y + 20 + 2.5f * sinf((float)u * 0.16f - T * 3)); vl_neon(q, VL_CYAN, 2, 6, AGM_SMOOTH);
  vl_name(q, VW_DUCK, BR_DUCK, x, y + 44, VL_SUN, AGM_CENTER); agm_handle(q->to, VH_DUCK, 838, 500, 124, 130, BR_DUCK, -1);
}
static void vl_shimmer(ink *q, vl_seen *s, const agm_look *now) {
  const ink_sheet was = q->m; const float T = s->t, x = 900, y = 74, v = s->shim, r = 20 + 22 * v; sheet_move(q, x, y); sheet_turn(q, 0.12f * sinf(T * 0.7f));
  for (int k = 0; k < 2; k++) { ink_begin(q); for (int i = 0; i < 16; i++) { const float a = (float)i * TAU / 16, d = (i % 2 ? r * 0.20f : i % 4 ? r * 0.52f : r) * (k ? 0.58f : 1); ink_to(q, d * sinf(a), -d * cosf(a)); } if (k) ink_fill(q, faint(VL_CREAM, 0.35f + 0.6f * v)); else vl_neon(q, VL_CYAN, 2.2f, 10, AGM_CLOSED); }
  q->m = was; for (int i = 0; i < 5; i++) { const float a = T * 0.4f + (float)i * TAU / 5; vl_star(q, x + (r + 12) * cosf(a), y + (r + 12) * 0.8f * sinf(a), 2 + 4 * v, 0xcffbffffu); }
  ink_bead(q, now, VH_STAR, x, y, 0, VL_BLACK); vl_name(q, VW_SHIMMER, BR_SHIMMER, x, y + 62, VL_CYAN, AGM_CENTER); agm_handle(q->to, VH_STAR, 836, 20, 128, 140, BR_SHIMMER, -1);
}

static void vl_draw(void *keep, const agm_look *now, agm_list *to) {
  vl_seen *s = (vl_seen *)keep; ink pen = ink_on(to), *q = &pen; const float dt = now->step, *view = now->view; const agm_finger *f; float decay = row_at(&VL_ROW[BR_DECAY], now->row[BR_DECAY]);
#define HOLD(handle, which, row, right, up) ink_hold(now, to, VL_ROW, handle, which, row, right, up)
  const int right = agm_held(now, VH_PALM_R) != 0; near(&s->size, HOLD(right ? VH_PALM_R : VH_PALM_L, 0, BR_SIZE, right ? 174 : -174, 0), now, 0.06f);
  near(&s->pre, HOLD(VH_CAR, 0, BR_PREDELAY, 260, 110) * 0.43f, now, 0.06f); near(&s->shim, HOLD(VH_STAR, 0, BR_SHIMMER, 190, 190), now, 0.07f); near(&s->mix, HOLD(VH_SUN, 0, BR_MIX, 0, 150), now, 0.06f); near(&s->duck, HOLD(VH_DUCK, 0, BR_DUCK, 180, -180), now, 0.05f);
  const float wl = SW / (logf(1000) / logf(30)), wd = SW / (logf(1000) / logf(40)); near(&s->low, logf(row_of(&VL_ROW[BR_LOW], HOLD(VH_LOW, 0, BR_LOW, wl, 0))), now, 0.05f); near(&s->damp, logf(row_of(&VL_ROW[BR_DAMPFREQ], HOLD(VH_DAMP, 0, BR_DAMPFREQ, wd, 0))), now, 0.05f); near(&s->gain, row_of(&VL_ROW[BR_DAMPGAIN], HOLD(VH_DAMP, 1, BR_DAMPGAIN, 0, 110)), now, 0.05f);
#undef HOLD
  /* the gate is dragged over the road itself: its foot goes where the finger goes */
  if ((f = agm_held(now, VH_GATE))) { const float y = maxf(VL_Y + 8.5f, minf(VL_Y + 318 * vl_far(0.3f), vl_y(0.3f * powf(100, in1(f->was[0] / 100))) + f->y - f->y0)), t = (318 / (y - VL_Y) - 1) / 1.1f; decay = in1(logf(maxf(0.3f, t) / 0.3f) / logf(100)); agm_set(to, BR_DECAY, 100 * decay); }
  near(&s->decay, decay, now, 0.07f); if (!now->calm) s->t = fmodf(s->t + dt, 100 * TAU);
  /* what the reverb sounds of now, and every 90 ms one more ridge of it */
  float high = 0, all = 0; for (int i = 0; i < 2 * VL_BANDS; i++) { const int k = i % VL_BANDS; const float v = in1((view[BR_SEEN_LEFT + i] * 72 - 5 + 0.55f * (float)k) / 50), b = view[BR_SEEN_LEFT + i] > 0 ? v : 0; near(&s->now[i], b, now, 0.03f); if (k >= VL_BANDS - 7) high += s->now[i] / 14; all = maxf(all, s->now[i]); }
  near(&s->high, high, now, 0.18f); near(&s->wet, all, now, 0.06f); { const float in = in1((view[BR_SEEN_IN] * 60 - 22) / 32); near(&s->in, in, now, in > s->in ? 0.02f : 0.05f); } near(&s->under, in1(s->duck * s->in * 1.7f), now, 0.05f);
  s->acc += dt; for (int go = 0; s->acc >= VL_EVERY && go < 12; go++) { s->acc -= VL_EVERY; for (int i = VL_RIDGES - 1; i > 0; i--) for (int k = 0; k < 2 * VL_BANDS; k++) s->was[i][k] = s->was[i - 1][k]; for (int k = 0; k < 2 * VL_BANDS; k++) s->was[0][k] = s->now[k]; s->n = (s->n + 1) & 1023; } if (s->acc > VL_EVERY) s->acc = 0;

  const float tail = 0.3f * powf(100, s->decay) + s->pre, sec = 0.3f * powf(100, now->row[BR_DECAY] / 100);
  agm_picture(to, VL_SKY, 0, 0, 1000, 640, 1); vl_sky(q, s); vl_land(q, s, now, tail); vl_palms(q, s, now); vl_car(q, s, now);
  { const float *g = s->gate, x = minf(810, g[0] + g[2] + 14), y = maxf(150, g[1] + 8), sun = 270 - 150 * s->mix; /* (words) */
    ink_bead(q, now, VH_GATE, 500, g[1], 0, VL_BLACK); ink_word(q, VW_DECAY, x, y, 16, 0xff9ed0ffu, VL_DARK, 0); ink_number(q, sec < 10 ? floorf(sec * 10 + 0.5f) / 10 : floorf(sec + 0.5f), AGM_AS_S, x, y + 21, 19, VL_CREAM, VL_DARK, 0); agm_handle(to, VH_GATE, g[0] - maxf(0, 45 - g[2] / 2), g[1] - 4, maxf(g[2], 90), maxf(64, g[3]), BR_DECAY, -1);
    ink_bead(q, now, VH_SUN, 500, sun - 92, 0, VL_BLACK); vl_name(q, VW_MIX, BR_MIX, 392, minf(214, sun - 26), VL_SUN, AGM_RIGHT); agm_handle(to, VH_SUN, 408, sun - 92, 184, maxf(70, minf(150, 90 + 150 * s->mix)), BR_MIX, -1); }
  vl_sign(q, s, now); vl_duck(q, s, now); vl_shimmer(q, s, now);
}
#endif
