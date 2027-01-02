/* drawn.h - the Flanger's face, drawn by the module (agm.h, "A face the module draws itself").
 *
 * Straight ahead down a corridor of light. In the middle is now; what the left ear's comb lifts runs off to the left, the right ear's to the
 * right, low tones at the foot and high ones at the top, so every streak is a tone the flanger lifts and bends as the sweep bends it. Below
 * the line that a finger drags (Dry below) nothing is swept: the streaks are combed out into straight strings, and the deep part of the
 * sound that is let past runs along them as it is heard. Under it the sweep on its scale of milliseconds, from Position as far as Depth, with
 * a mark for each ear; then the dials. What is solid ivory can be taken hold of, and nothing else is.
 * view: src/face.h.
 * SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky). */
#ifndef FL_DRAWN_H
#define FL_DRAWN_H
#include "ink.h"

enum { SW_RATE, SW_SYNC, SW_PHASE, SW_FEEDBACK, SW_INVERT, SW_WIDTH, SW_THROUGH, SW_MIX, SW_LEVEL, SW_POSITION, SW_DEPTH, SW_LOW, SW_100, SW_1K, SW_10K, SW_0, SW_5, SW_10MS };
enum { SH_DIAL, SH_POSITION = 9, SH_DEPTH, SH_LOW };
#define SP_ICE 0x9fe8ffffu
#define SP_EMB 0xff6a32ffu
#define SP_PAPER 0xf1eee6ffu
#define SP_KEPT 168                      /* 2.6 s and a little, sixty a second */
#define SP_SAMPLES 53
#define SP_MID 220.0f
#define SP_FOOT 452.0f
#define SP_LO 70.0f
#define SP_HI 13000.0f
static const ink_row SP_ROW[FL_ROWS] = { { 0.1, 5, 1, 0 }, { 0, 10, 0, 0 }, { 0, 10, 0, 0 }, { 0, 1, 0, 0 }, { 0, 100, 0, 0 }, { 0, 359, 0, 0 }, { 0, 1, 0, 1 }, { 0, 1, 0, 0 }, { 0, 1, 0, 1 }, { 0, 1, 0, 0 }, { 20, 800, 1, 0 }, { -24, 12, 0, 0 } };
typedef struct { float turn, beat, place, depth, fb, mix, low, dial[9], delay[2][SP_KEPT], loud[SP_KEPT], deep[SP_KEPT], since; int full; } sp_seen;

/* ---- the corridor: where a tone stands at the slit, how far out `a` seconds ago is, and how much larger things are there ---- */
static float sp_y(float f) { return f < SP_LO ? SP_FOOT - 22 + 14 * logf(SP_LO / f) / logf(SP_LO / 20) : SP_FOOT - 22 - 414 * logf(f / SP_LO) / logf(SP_HI / SP_LO); }
static float sp_f(float y) { return y > SP_FOOT - 22 ? SP_LO * powf(20 / SP_LO, (y - SP_FOOT + 22) / 14) : SP_LO * powf(SP_HI / SP_LO, (SP_FOOT - 22 - y) / 414); }
static float sp_ago(float far) { return logf(1 + far * 11.4287f) / 1.05f; }
static float sp_up(float y, float far) { return SP_MID + (y - SP_MID) * (1 + 0.45f * far); }
/* the sweep as the sound makes it, 0..1 */
static float sp_wave(float u) { u -= floorf(u); const float k = 4 * u, t = k < 1 ? k : k < 2 ? 2 - k : k < 3 ? k - 2 : 4 - k; return 0.5f + 0.5f * (1 - t * t) * (k < 1 || k >= 3 ? 1.0f : -1.0f); }
static float sp_then(const float *h, float a, float since) { const float p = a * 60 - since * 60 + 1; if (p <= 0) return h[0]; const int i = p < SP_KEPT - 2 ? (int)p : SP_KEPT - 2; return mixf(h[i], h[i + 1], minf(1, p - (float)i)); }
static uint32_t sp_side(int c, float white) { return blend(c ? 0xff6a32ffu : 0x78d6ffffu, 0xfffaf0ffu, white); }

/* ---- what a finger can take hold of ---- */
static void sp_grip(ink *q, float x, float y, float w, float h, int held) {
  ink_round(q, x - w / 2 - 3, y - h / 2 - 3, w + 6, h + 6, 6); ink_fill(q, 0x0000008cu);
  ink_round(q, x - w / 2, y - h / 2, w, h, 4); ink_run(q, held ? 0xffffffffu : SP_PAPER, 0, y - h / 2, held ? 0xe8e4daffu : 0xbdb9aeffu, 0, y + h / 2);
  for (int i = -1; i <= 1; i++) { if (w > h) ink_box(q, x + (float)i * 6 - 0.8f, y - h * 0.22f, 1.6f, h * 0.44f, 0x3a3a38ffu); else ink_box(q, x - w * 0.22f, y + (float)i * 5 - 0.8f, w * 0.44f, 1.6f, 0x3a3a38ffu); }
}
static void sp_ring(ink *q, float x, float y, float r, float from, float to, float thick, uint32_t c) { agm_arc(q->to, x, y, r, r, thick, from * 360 / TAU, (to - from) * 360 / TAU, c); }

static void sp_dial(ink *q, float x, float y, int which, float u, float p, float zero, int held, float turn) {
  const float a0 = TAU * 0.375f, all = TAU * 0.75f, a = a0 + p * all, R = 46 * u; const uint32_t ivory = held ? 0xffffffffu : SP_PAPER, w = 0xaebbc4ffu;
  ink_begin(q); for (int i = 0; i <= 20; i++) if (i % 5) { const float b = a0 + (float)i / 20 * all; ink_to(q, x + R * cosf(b), y + R * sinf(b)); ink_to(q, x + (R + 4) * cosf(b), y + (R + 4) * sinf(b)); } ink_line(q, 1, 0x2d3840ffu)->flags = AGM_PAIRS;
  ink_begin(q); for (int i = 0; i <= 20; i += 5) { const float b = a0 + (float)i / 20 * all; ink_to(q, x + R * cosf(b), y + R * sinf(b)); ink_to(q, x + (R + 6) * cosf(b), y + (R + 6) * sinf(b)); } ink_line(q, 1.5f, 0x66747fffu)->flags = AGM_PAIRS;
  sp_ring(q, x, y, 41 * u, a0, maxf(a, a0 + 0.02f), 3.6f, ivory);
  if (zero >= 0) { const float b = a0 + zero * all; LINE(q, 2, SP_PAPER, x + (R - 1) * cosf(b), y + (R - 1) * sinf(b), x + (R + 9) * cosf(b), y + (R + 9) * sinf(b)); }
  ink_begin(q); ink_arc(q, x, y, 35 * u, 35 * u, 0, TAU * 0.96875f, 31); ink_run(q, 0x2a333bffu, 0, y - 35 * u, 0x10151affu, 0, y + 35 * u); sp_ring(q, x, y, 35 * u - 0.6f, TAU * 0.55f, TAU * 0.95f, 1.2f, 0xffffff38u);
  LINE(q, 4, ivory, x + 24 * u * cosf(a), y + 24 * u * sinf(a), x + 35 * u * cosf(a), y + 35 * u * sinf(a));
  /* in the middle, what it does */
  const ink_sheet was = q->m; sheet_move(q, x, y); sheet_grow(q, u * 1.14f, u * 1.14f); const float k = u * 1.14f;
  switch (which) {
  case 0: { const float t = (turn - 0.25f) * TAU; ink_oval(q, 0, 0, 11, 11, 0, 0x4a5963ffu, 1.5f); ink_oval(q, 11 * cosf(t), 11 * sinf(t), 3.2f, 3.2f, 0, SP_ICE, 0); break; }
  case 2: { const float o = p * TAU * 359 / 360; ink_oval(q, 0, 0, 11, 11, 0, 0x4a5963ffu, 1.5f); ink_oval(q, 0, -11, 5, 5, 0, SP_ICE, 0); ink_oval(q, 11 * sinf(o), -11 * cosf(o), 3.1f, 3.1f, 0, SP_EMB, 0); break; }
  case 3: ink_begin(q); for (int i = -14; i <= 14; i++) ink_to(q, (float)i, 9 - (7 + 14 * p) * powf(maxf(0, cosf((float)i / 14 * TAU / 4)), 1 + 22 * p * p)); ink_line(q, 2, w); break;
  case 5: for (int e = -1; e <= 1; e += 2) ink_box(q, (float)e * (2.5f + 10 * p) - 1.6f, -10, 3.2f, 20, e < 0 ? SP_ICE : SP_EMB); break;
  case 6: LINE(q, 2, 0x6b7a85ffu, -13, 0, 13, 0); ink_begin(q); for (int i = -13; i <= 13; i++) ink_to(q, (float)i, 3 * p - 11 * (1 - p) + (7 * p - 3 * (1 - p)) * cosf((float)i / 13 * TAU / 2)); ink_line(q, 2.4f, w); break;
  case 7: { const float h = 2 * p - 1, b = asinf(maxf(-1, minf(1, h))); if (p > 0.004f) { ink_begin(q); ink_arc(q, 0, 0, 11, 11, -b, TAU / 2 + b, 20); ink_fill(q, w); } ink_oval(q, 0, 0, 11, 11, 0, 0x6b7a85ffu, 1.5f); break; }
  case 8: for (int i = 0; i < 5; i++) { const float h = 4 + (float)i * 3.6f; ink_box(q, -12 + (float)i * 5.2f, 9 - h, 3.4f, h, p * 5 > (float)i + 0.4f ? w : 0x35414affu); } break;
  default: break;
  }
  (void)k; q->m = was;
}

/* a switch: a key with a lamp under what it does */
static void sp_key(ink *q, float x, float y, int sync, float a, int held, float swing) {
  ink_round(q, x - 28, y - 28, 56, 56, 8); ink_run(q, blend(0x2a333bffu, 0xffffffffu, a), 0, y - 31, blend(0x10151affu, 0xd6d2c6ffu, a), 0, y + 31);
  ink_round(q, x - 28, y - 28, 56, 56, 8); ink_line(q, 1.6f, held ? 0xffffffffu : blend(0x5c6b76ffu, 0xffffffffu, a))->flags |= AGM_CLOSED;
  ink_box(q, x - 9, y + 19, 18, 3, blend(0x3a4750ffu, SP_EMB, a));
  const ink_sheet was = q->m; const uint32_t c = blend(0xaebbc4ffu, 0x12171bffu, a); sheet_move(q, x, y - 4); sheet_grow(q, 0.84f, 0.84f);
  if (sync) { PATH(q, -9, 15, -5, -15, 5, -15, 9, 15); ink_line(q, 2.6f, c)->flags |= AGM_CLOSED; LINE(q, 2.6f, c, 0, 10, 26 * sinf(swing), 10 - 26 * cosf(swing)); }
  else { const float s = 1 - 2 * a; ink_begin(q); for (int i = -17; i <= 17; i++) ink_to(q, (float)i, s * (7 - 16 * powf(fabsf(cosf((float)i / 17 * TAU / 2)), 2.4f))); ink_line(q, 2.6f, c); }
  q->m = was;
}

static void sp_draw(void *keep, const agm_look *now, agm_list *to) {
  sp_seen *s = (sp_seen *)keep; ink pen = ink_on(to), *q = &pen; const float *v = now->view, dt = minf(now->step, 0.1f);
  static const short FX[9] = { 84, 180, 266, 402, 498, 586, 680, 822, 922 }; static const signed char ROW[9] = { FL_RATE, FL_SYNC, FL_PHASE, FL_FEEDBACK, FL_MODE, FL_WIDTH, FL_THROUGH, FL_MIX, FL_LEVEL };
  /* ---- what fingers do ---- */
  float pos = now->row[FL_POSITION], deep = now->row[FL_DEPTH], low = now->row[FL_LOW], dial[9]; const agm_finger *hp = agm_held(now, SH_POSITION), *hd = agm_held(now, SH_DEPTH), *hl = agm_held(now, SH_LOW);
  if (hp) { pos = maxf(0, minf(10, hp->was[0] + (hp->x - hp->x0) / 88)); agm_set(to, FL_POSITION, pos); }
  if (hd) { deep = maxf(0, minf(10, minf(hd->was[0], 10 - pos) + (hd->x - hd->x0) / 88)); agm_set(to, FL_DEPTH, deep); }
  if (hl) { low = maxf(20, minf(800, sp_f(minf(SP_FOOT - 8, sp_y(hl->was[0]) + hl->y - hl->y0)))); agm_set(to, FL_LOW, low); }
  for (int i = 0; i < 9; i++) dial[i] = near(&s->dial[i], i == 1 || i == 4 ? row_at(&SP_ROW[ROW[i]], now->row[ROW[i]]) : ink_hold(now, to, SP_ROW, SH_DIAL + i, 0, ROW[i], 200, 200), now, i == 1 || i == 4 ? 0.05f : 0.035f);
  pos = near(&s->place, pos, now, 0.03f); deep = near(&s->depth, deep, now, 0.03f); low = expf(near(&s->low, logf(low), now, 0.04f));
  const float fb = near(&s->fb, now->row[FL_FEEDBACK], now, 0.05f), mix = near(&s->mix, now->row[FL_MIX], now, 0.05f), rate = now->row[FL_RATE], dry = v[112] * 24;
  /* ---- the last moments: each ear's delay against the dry, how loud, and how much of what is deep was let past ---- */
  const float seen[4] = { fabsf(v[110] * 24 - dry), fabsf(v[111] * 24 - dry), v[109], v[113] }; float *const H[4] = { s->delay[0], s->delay[1], s->loud, s->deep };
  const int live = v[110] > 0;
  if (!s->full || now->calm || !live) { /* nothing is known yet, or nothing may run by itself: the sweep as its knobs say it goes */
    const float side = now->row[FL_PHASE] / 360 + 0.25f * now->row[FL_WIDTH] / 100, at = now->calm || !live || deep < 0.01f ? 0 : 0.25f - 0.25f * (2 * in1((v[110] * 24 - pos) / deep) - 1);
    for (int i = 0; i < SP_KEPT; i++) { for (int c = 0; c < 2; c++) s->delay[c][i] = fabsf(pos + deep * sp_wave(at - (float)i / 60 * rate + (c ? side : 0)) - dry); s->loud[i] = seen[2]; s->deep[i] = seen[3]; }
    s->since = 0; s->full = live;
  } else {
    for (s->since += dt; s->since >= 1.0f / 60; s->since -= 1.0f / 60) for (int k = 0; k < 4; k++) { float last = H[k][0]; for (int i = 1; i < SP_KEPT; i++) { const float t = H[k][i]; H[k][i] = last; last = t; } }
    for (int k = 0; k < 4; k++) H[k][0] = k < 2 ? seen[k] : seen[k] + (H[k][0] - seen[k]) * expf(-dt / 0.05f);
  }
  if (!now->calm) s->turn = fmodf(s->turn + dt * rate, 1);
  /* ---- the corridor ---- */
  ink_box(q, 0, 0, 1000, 640, 0x030406ffu); PATH(q, 0, 0, 1000, 0, 1000, SP_FOOT, 0, SP_FOOT); agm_window(to, q->first);
  { static const float F[7] = { 100, 200, 500, 1000, 2000, 5000, 10000 }; for (int i = 0; i < 7; i++) { const float y = sp_y(F[i]); for (int e = -1; e <= 1; e += 2) LINE(q, 1, i % 3 ? 0x10171effu : 0x1a2530ffu, 500 + (float)e * 8, y, 500 + (float)e * 510, sp_up(y, 1)); } }
  const float line = sp_y(low), cut = in1((low - 20) / 6); float far[SP_SAMPLES], ago[SP_SAMPLES];
  for (int i = 0; i < SP_SAMPLES; i++) { far[i] = powf((float)i / (SP_SAMPLES - 1), 1.5f); ago[i] = sp_ago(far[i]); }
  for (int c = 0; c < 2; c++) {
    const float e = c ? 1 : -1; float t[SP_SAMPLES], l[SP_SAMPLES]; for (int i = 0; i < SP_SAMPLES; i++) { t[i] = maxf(0.02f, sp_then(s->delay[c], ago[i], s->since)); l[i] = sp_then(s->loud, ago[i], s->since); }
    for (int n = 1; n <= 34; n++) {
      const float k = now->row[FL_MODE] > 0.5f ? (float)n - 0.5f : (float)n; float a[SP_SAMPLES], b[SP_SAMPLES], sum = 0;
      for (int i = 0; i < SP_SAMPLES; i++) {
        const float f = k / t[i] * 1000, y = sp_y(f), gap = minf(90, y - sp_y((k + 1) / t[i] * 1000)), th = gap * (0.34f - 0.27f * fb) * (0.55f + 0.45f * l[i]) * 0.5f + 0.35f;
        sum += f < SP_HI * 1.3f ? in1((gap - 2.2f) / 7) : 0; a[i] = sp_up(minf(y - th, line), far[i]); b[i] = sp_up(minf(y + th, line), far[i]);
      }
      const float vis = sum / SP_SAMPLES; if (vis < 0.03f) continue; q->seen = vis * (0.18f + 0.82f * minf(1, mix * 1.7f)) * (0.78f + 0.22f * fb);
      for (int pass = 0; pass < 2; pass++) { /* its colour, and the white heat of now over the first stretch of it */
        int m = SP_SAMPLES; if (pass) while (m > 3 && far[m - 2] > 0.3f) m--;
        ink_begin(q); for (int i = 0; i < m; i++) ink_to(q, 500 + e * (5 + 500 * far[i]), a[i]); for (int i = m - 1; i >= 0; i--) ink_to(q, 500 + e * (5 + 500 * far[i]), b[i]);
        if (pass) ink_run(q, 0xfffaf0dcu, 500, 0, 0xfffaf000u, 500 + e * 130, 0); else ink_run(q, sp_side(c, 0), 500, 0, faint(sp_side(c, 0), 0.16f), 500 + e * 500, 0);
      }
      q->seen = 1;
    }
  }
  { const float x = 498.8f; PATH(q, x, 10, x + 2.4f, 10, x + 2.4f, 62, x, 62); ink_run(q, 0xfffcf400u, 0, 10, 0xfffcf4f2u, 0, 62); ink_box(q, x, 62, 2.4f, 342, 0xfffcf4f2u); PATH(q, x, 404, x + 2.4f, 404, x + 2.4f, 450, x, 450); ink_run(q, 0xfffcf4f2u, 0, 404, 0xfffcf400u, 0, 450); }
  { static const float F[3] = { 100, 1000, 10000 }; for (int i = 0; i < 3; i++) { const float y = sp_y(F[i]); ink_box(q, 504, y - 13, i ? 42 : 46, 26, 0x030406ffu); ink_word_on(q, SW_100 + i, 511, y, 16, 0xc3ced6ffu, 0, 0); } }
  /* ---- below the line the sweep does not reach ---- */
  if (cut > 0) {
    const float now_deep = s->deep[0], edge = sp_up(line, 1); q->seen = cut;
    for (int c = 0; c < 2; c++) {
      const float e = c ? 1 : -1, X = 500 + e * 500; const uint32_t own = sp_side(c, 0.35f);
      PATH(q, 500, line, X, edge, X, SP_FOOT, 500, SP_FOOT); ink_run(q, blend(0x131b22ffu, sp_side(c, 0), 0.05f), 0, line, 0x06080bffu, 0, maxf(line + 30, SP_FOOT));
      /* the light the line throws down, as strong as what is let past */
      PATH(q, 500, line, X, edge, X, edge + 70, 500, line + 70); ink_run(q, faint(own, 0.10f + 0.24f * now_deep), 0, line, faint(own, 0), 0, line + 74);
      float d[SP_SAMPLES]; for (int i = 0; i < SP_SAMPLES; i++) d[i] = sp_then(s->deep, ago[i], s->since);
      for (int n = 0; n < 16; n++) { /* the strings: straight whatever the sweep does, and as thick as the deep sound was loud */
        const float y = SP_FOOT - 10 - (float)n * 15.5f, room = y - line; if (room < 5) break; q->seen = cut * in1((room - 5) / 12);
        ink_begin(q); for (int i = 0; i < SP_SAMPLES; i += 2) ink_to(q, 500 + e * (5 + 500 * far[i]), sp_up(y - 0.5f - 5.2f * d[i] * d[i], far[i])); for (int i = SP_SAMPLES - 1; i >= 0; i -= 2) ink_to(q, 500 + e * (5 + 500 * far[i]), sp_up(y + 0.5f + 5.2f * d[i] * d[i], far[i]));
        ink_run(q, faint(blend(own, 0xfffaf0ffu, 0.5f), 0.95f), 500 + e * 5, 0, faint(own, 0.14f), 500 + e * 500, 0);
      }
      q->seen = cut; LINE(q, hl ? 2.4f : 1.6f, blend(own, hl ? 0xffffffffu : 0x8a98a3ffu, 0.4f), 500, line, X, edge);
    }
    q->seen = 1; if (line < sp_y(100) - 16) { ink_box(q, 504, sp_y(100) - 12, 42, 24, 0x0d1318ffu); ink_word_on(q, SW_100, 511, sp_y(100), 16, 0xc3ced6ffu, 0, 0); }
  }
  agm_back(to); sp_grip(q, 500, line, 64, 13, hl != 0); agm_handle(to, SH_LOW, 440, line - 30, 120, 60, FL_LOW, -1);
  /* ---- the sweep: where the delay may go, and where it is at this moment in each ear ---- */
  { const float y = 486, x0 = 60, a = x0 + 88 * pos, end = minf(x0 + 880, a + 88 * deep), b = maxf(end, a + 22); ink_box(q, 0, SP_FOOT, 1000, 70, 0x0a0e12ffu);
    ink_begin(q); for (int i = 0; i <= 100; i++) if (i % 10) { const float x = x0 + 8.8f * (float)i; ink_to(q, x, y + 14); ink_to(q, x, y + 19); } ink_line(q, 1, 0x2d3840ffu)->flags = AGM_PAIRS;
    ink_begin(q); for (int i = 0; i <= 10; i++) { const float x = x0 + 88 * (float)i; ink_to(q, x, y + 14); ink_to(q, x, y + (i % 5 ? 25 : 30)); } ink_line(q, 1.5f, 0x66747fffu)->flags = AGM_PAIRS;
    for (int i = 0; i < 3; i++) ink_word_on(q, SW_0 + i, x0 + 440 * (float)i + 6, y + 25, 16, 0x8a98a3ffu, 0, 0);
    ink_round(q, x0 - 6, y - 12, 892, 24, 4); ink_fill(q, 0x141b21ffu); ink_box(q, a, y - 9, maxf(1, end - a), 18, 0x39454effu);
    for (int c = 0; c < 2; c++) { const float x = x0 + 88 * maxf(0, minf(10, now->calm || !live ? s->delay[c][0] + dry : v[110 + c] * 24)); ink_box(q, x - 1.8f, c ? y : y - 9, 3.6f, 9, c ? SP_EMB : SP_ICE); }
    if (dry > 0.06f) { const float x = x0 + 88 * minf(10, dry); LINE(q, 1.6f, SP_PAPER, x, y - 15, x, y + 13); PATH(q, x - 5, y - 18, x + 5, y - 18, x, y - 11); ink_fill(q, SP_PAPER); } /* through zero: the dry waits here and the sweep runs over it */
    sp_grip(q, a, y, 15, 38, hp != 0); sp_grip(q, b, y, 15, 38, hd != 0); agm_handle(to, SH_POSITION, a - 48, y - 30, 48 + (b - a) * 0.5f, 60, FL_POSITION, -1); agm_handle(to, SH_DEPTH, (a + b) * 0.5f, y - 30, (b - a) * 0.5f + 48, 60, FL_DEPTH, -1);
    ink_pair(q, SW_POSITION, FL_POSITION, maxf(90, a), y - 30, 16, 0xc9d2d8ffu, SP_PAPER, 0x030406ffu); if (b - a > 190) ink_pair(q, SW_DEPTH, FL_DEPTH, b, y - 30, 16, 0xc9d2d8ffu, SP_PAPER, 0x030406ffu); }
  /* ---- the dials ---- */
  const float y = INK_WORDS ? 566 : 580, small = INK_WORDS ? 0.86f : 1; ink_box(q, 0, 522, 1000, 118, 0x07090cffu); LINE(q, 1.5f, 0x28323affu, 334, 540, 334, 622); LINE(q, 1.5f, 0x28323affu, 751, 540, 751, 622);
  const float beat = ink_beat(&s->beat, now), swing = now->row[FL_SYNC] > 0.5f && now->playing && !now->calm ? 0.5f * sinf(fmodf(beat, 2) * TAU / 2) : 0.45f;
  for (int i = 0; i < 9; i++) {
    const float x = FX[i]; const int held = agm_held(now, SH_DIAL + i) != 0, key = i == 1 || i == 4;
    if (key) { const ink_sheet was = q->m; sheet_move(q, x, y); sheet_grow(q, small, small); sp_key(q, 0, 0, i == 1, dial[i], held, swing); q->m = was; }
    else sp_dial(q, x, y, i, (i == 0 || i == 3 || i == 7 ? 1 : 0.78f) * small, dial[i], i == 8 ? 24.0f / 36 : -1, held, now->calm ? 0 : s->turn);
    ink_word(q, SW_RATE + i, x, 609, 16, 0xc9d2d8ffu, 0, AGM_CENTER); ink_value(q, ROW[i], x, 627, 16, 0x8a98a3ffu, 0, AGM_CENTER);
    agm_handle(to, SH_DIAL + i, x - 43, 524, 86, 114, ROW[i], -1)->flags = key ? AGM_STEPS : 0;
  }
  ink_word(q, SW_LOW, 590, line - 14, 16, 0xc9d2d8ffu, 0x030406ffu, AGM_CENTER); ink_value(q, FL_LOW, 672, line - 14, 16, SP_PAPER, 0x030406ffu, AGM_CENTER);
}
#endif
