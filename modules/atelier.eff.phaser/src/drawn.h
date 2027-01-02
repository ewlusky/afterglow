/* drawn.h - the Phaser's face, drawn by the module (agm.h, "A face the module draws itself").
 *
 * A pale morning above the clouds. Two little cloud sheep hold up a soap film: low tones on its left, high ones on its right. It shines
 * where the sound gets through, and the bands that go dark are the notches. A butterfly sits where the sweep has its middle (Pitch), and
 * its path shows how far it flies to and fro (Depth): one finger moves both. In front, on the cloud: a flower with as many petals as there
 * are stages, a windmill (Rate), a bird that beats time (Sync), two bees (Phase), a frog that blows itself up (Resonance), soapy water in
 * a cup (Mix), dandelion seeds (Drift), an umbrella (Invert), a duck (Dry below) and a balloon (Level). view: src/face.h.
 * SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky). */
#ifndef PH_DRAWN_H
#define PH_DRAWN_H
#include "ink.h"

enum { MO_SKY };
enum { MW_100, MW_300, MW_1K, MW_3K, MW_10K, MW_PITCH, MW_DEPTH, MW_STAGES, MW_RATE, MW_SYNC, MW_PHASE, MW_RESONANCE, MW_MIX, MW_DRIFT, MW_INVERT, MW_LOW, MW_LEVEL, MW_L };
enum { MH_BUTTERFLY, MH_STAGES, MH_RATE, MH_SYNC, MH_PHASE, MH_RESONANCE, MH_MIX, MH_DRIFT, MH_INVERT, MH_LOW, MH_LEVEL };
#define MO_INK 0x5b3a78ffu
#define MO_TXT 0x4a2c68ffu
#define MO_CRM 0xfffdf4ffu
#define MO_PK 0xff9cc2ffu
#define MO_MI 0x9fe8cfffu
#define MO_LE 0xffe38affu
#define MO_SK 0x9ccbffffu
#define MO_LI 0xc9aeffffu
#define MO_PE 0xffb99affu
#define MO_STEM 0x6fc79affu
#define MO_X 500.0f
#define MO_Y 196.0f
#define MO_RX 440.0f
#define MO_RY 150.0f
#define MO_AT(i) (56 + (float)(i) * 98.6f)
#define MO_BUBBLES 16
static const ink_row MO_ROW[PH_ROWS] = { { 20, 20000, 1, 0 }, { 0, 100, 0, 0 }, { -60, 60, 0, 0 }, { 0.03, 64, 1, 0 }, { 0, 359, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 1 }, { 0, 1, 0, 1 }, { 0, 3, 0, 1 }, { 20, 800, 1, 0 }, { 0, 1, 0, 0 }, { -24, 12, 0, 0 } };
typedef struct { float t, x, y, r, h; } mo_bubble;
typedef struct { float t, turn, beat, next, x, far, sync, phase, res, mix, drift, over, low, level, strip[PH_STRIPS]; uint32_t dice; int n; mo_bubble b[MO_BUBBLES]; } mo_seen;

static float mo_x(float hz) { return MO_X - MO_RX + 2 * MO_RX * logf(hz / 40) / logf(400); }
static float mo_edge(float x) { return MO_RY * sqrtf(maxf(0, 1 - powf(fabsf(x - MO_X) / MO_RX, 2.6f))); }
static void mo_name(ink *q, int word, int row, float x) { ink_word(q, word, x, 597, 16, 0x7a58a0ffu, MO_CRM, AGM_CENTER); ink_value(q, row, x, 618, 17.5f, MO_TXT, MO_CRM, AGM_CENTER); }
static void mo_fill(ink *q, uint32_t c, float w) { ink_both(q, c, w, w > 0 ? MO_INK : 0); }
static void mo_oval(ink *q, float x, float y, float rx, float ry, float r, uint32_t c, float w) { if (w > 0) ink_oval(q, x, y, rx + w / 2, ry + w / 2, r, MO_INK, 0); ink_oval(q, x, y, rx - w / 2, ry - w / 2, r, c, 0); }
static void mo_line(ink *q, uint32_t c, float w, float edge) { const int first = q->first, n = q->to->corners - first; const float k = sheet_size(q); agm_line(q->to, first, (w + edge) * k, faint(MO_INK, q->seen))->j = n; agm_line(q->to, first, w * k, faint(c, q->seen))->j = n; }
#define STROKE(q, c, w, ...) do { PATH(q, __VA_ARGS__); mo_line(q, c, w, 5); } while (0)
/* the rim of the film */
static void mo_film(ink *q, float T) { ink_begin(q); for (int i = 0; i < 64; i++) { const float a = ((float)i + 0.5f) / 64 * TAU, c = cosf(a), s = sinf(a), x = MO_X + MO_RX * (c < 0 ? -1 : 1) * powf(fabsf(c), 2 / 2.6f); ink_to(q, x, MO_Y + (MO_RY + 4 * sinf(T * 1.2f + x * 0.012f)) * s); } }

static void mo_sheep(ink *q, float x, float y, float e, float open, float T) {
  static const float P[6][3] = { { -22, 0, 16 }, { -10, -14, 17 }, { 8, -15, 17 }, { 22, -3, 16 }, { 12, 10, 16 }, { -8, 12, 17 } }, K[4] = { -14, -4, 12, 20 }; const ink_sheet was = q->m; sheet_move(q, x, y); sheet_grow(q, -e, 1);
  for (int i = 0; i < 4; i++) { PATH(q, K[i], 16, K[i], 32); mo_line(q, MO_LI, 3, 4); } for (int k = 0; k < 2; k++) for (int i = 0; i < 6; i++) ink_oval(q, P[i][0], P[i][1], P[i][2] + (k ? 0 : 3), P[i][2] + (k ? 0 : 3), 0, k ? MO_CRM : MO_INK, 0);
  ink_begin(q); ink_to(q, 14, -6); ink_bend(q, 14, -6, 24, -18, 30, -27, 5); mo_line(q, MO_CRM, 4.6f, 4); mo_oval(q, -27, -12, 14, 16, -0.15f, MO_LI, 3); for (int s = -1; s <= 1; s += 2) mo_oval(q, -27 + (float)s * 15, -18, 9, 5, (float)s * 0.5f, MO_LI, 2.6f);
  for (int s = -5; s <= 5; s += 10) if (T > 0 && fmodf(T + x * 0.01f, 3.9f) < 0.13f) LINE(q, 2.4f, MO_INK, -33 + (float)s, -12, -27 + (float)s, -12); else ink_oval(q, -30 + (float)s, -12, 2.6f, 3.6f, 0, MO_INK, 0); mo_oval(q, -31, -4, 3 + 1.5f * open, 2.4f + 4 * open, 0, 0xb0547effu, 2); q->m = was;
}

static void mo_draw(void *keep, const agm_look *now, agm_list *to) {
  mo_seen *s = (mo_seen *)keep; ink pen = ink_on(to), *q = &pen; const float *view = now->view, dt = now->step, rate = now->row[PH_RATE]; if (!now->calm) { s->t = fmodf(s->t + dt, 100 * TAU); s->turn = fmodf(s->turn + dt * minf(3, rate) * TAU, TAU); } const float T = s->t, open = view[128] > 0.02f ? in1(2 * powf(10, (view[128] * 40 - 50) / 20)) : 0; const ink_sheet was = q->m;
  const float pitch = ink_hold(now, to, MO_ROW, MH_BUTTERFLY, 0, PH_PITCH, 2 * MO_RX * logf(1000) / logf(400), 0), depth = ink_hold(now, to, MO_ROW, MH_BUTTERFLY, 1, PH_DEPTH, 0, 220) * 120 - 60;
#define HOLD(keeps, h, row) near(&s->keeps, ink_hold(now, to, MO_ROW, h, 0, row, 200, 200), now, 0.05f)
  const float phase = HOLD(phase, MH_PHASE, PH_PHASE), res = HOLD(res, MH_RESONANCE, PH_RESONANCE), mix = HOLD(mix, MH_MIX, PH_MIX), drift = HOLD(drift, MH_DRIFT, PH_DRIFT), low = HOLD(low, MH_LOW, PH_LOW), level = HOLD(level, MH_LEVEL, PH_LEVEL); ink_hold(now, to, MO_ROW, MH_RATE, 0, PH_RATE, 200, 200);
#undef HOLD
  agm_picture(to, MO_SKY, 0, 0, 1000, 640, 1);
  /* ---- the film ---- */
  mo_film(q, T); agm_window(to, q->first); ink_box(q, MO_X - MO_RX, MO_Y - MO_RY - 10, 2 * MO_RX, 2 * MO_RY + 20, 0x4a3a86ffu);
  { const float w = 2 * MO_RX / PH_STRIPS, soft = maxf(0.05f, minf(0.45f, rate * 0.09f));
#define SIDE(y, k) (x0 + (k) * w + 9 * sinf((y) * 0.016f + T * 0.45f) + 5 * sinf((y) * 0.037f - T * 0.3f + (float)i * 0.02f))
    for (int i = 0; i < PH_STRIPS; i++) { const float l = in1(near(&s->strip[i], view[65 + i], now, soft) * 1.08f), x0 = MO_X - MO_RX + (float)i * w, h = 300 + (float)i * 5.2f + 10 * sinf(T * 0.25f); const uint32_t C[3] = { hsl(h + 40, 64, 33 + 54 * l, 1), hsl(h, 64, 31 + 50 * l, 1), hsl(h + 320, 66, 34 + 52 * l, 1) };
      for (int k = 0; k < 2; k++) { const float a = MO_Y - 158 + 158 * (float)k; ink_begin(q); for (int j = 0; j <= 4; j++) { const float y = a + 39.5f * (float)j; ink_to(q, SIDE(y, -0.6f), y); } for (int j = 4; j >= 0; j--) { const float y = a + 39.5f * (float)j; ink_to(q, SIDE(y, 1.6f), y); } ink_run(q, C[k], 0, a, C[k + 1], 0, a + 158); } }
#undef SIDE
    for (int k = 0; k < 5; k++) { const float K = (float)k; ink_begin(q); for (int x = 60; x <= 940; x += 40) ink_to(q, (float)x, MO_Y - MO_RY * 0.72f + K * MO_RY * 0.36f + 16 * sinf((float)x * 0.009f + K * 1.7f + T * 0.35f) + 7 * sinf((float)x * 0.021f - T * 0.5f + K)); ink_line(q, 5 + 3 * sinf(K * 2), 0xffffff21u)->flags |= AGM_SMOOTH; } }
  agm_back(to); mo_film(q, T); { const int first = q->first; ink_line(q, 13, MO_INK)->flags |= AGM_CLOSED; q->first = first; ink_line(q, 7.5f, MO_LE)->flags |= AGM_CLOSED; } ink_oval(q, MO_X - MO_RX * 0.66f, MO_Y - MO_RY * 0.60f, 64, 13, -0.33f, 0xffffff9eu, 0);
  { static const float F[5] = { 100, 300, 1000, 3000, 10000 }; for (int i = 0; i < 5; i++) { const float x = mo_x(F[i]); ink_word(q, MW_100 + i, x, MO_Y + 22 + mo_edge(x), 16, MO_TXT, MO_CRM, AGM_CENTER); } }
  for (int e = -1; e <= 1; e += 2) { const float g = (float)e, x = MO_X + g * 268, y = 416 + 3 * sinf(T * 1.7f + g); STROKE(q, MO_LE, 6, x - g * 6, y - 26, x - g * 12, MO_Y + mo_edge(x - g * 12) + 4); mo_sheep(q, x, y, g, open, T); }
  { /* ---- Pitch and Depth ---- */
    const float lo = MO_X - MO_RX, hi = MO_X + MO_RX, px = near(&s->x, maxf(lo + 34, minf(hi - 34, mo_x(20 * powf(1000, pitch)))), now, 0.05f), d = near(&s->far, depth, now, 0.05f), o = fabsf(d) / 12 * 2 * MO_RX / (logf(400) / logf(2)), y = MO_Y, a = maxf(lo + 8, minf(hi - 8, px - o)), b = maxf(lo + 8, minf(hi - 8, px + o)), up = d > 0 ? 24 : -24;
    if (fabsf(d) > 0.3f) { ink_begin(q); ink_to(q, a, y); ink_bend(q, a, y, (a + px) / 2, y - up, px, y, 10); ink_bend(q, px, y, (b + px) / 2, y + up, b, y, 10); ink_line(q, 7.5f, MO_INK);
      const int n = (int)minf(60, (b - a) / 13); for (int i = 0; i <= n; i++) { const float x = a + (b - a) * (float)i / (float)(n > 0 ? n : 1), u = x < px ? (x - a) / maxf(1, px - a) : (x - px) / maxf(1, b - px); ink_oval(q, x, y + (x < px ? -1 : 1) * up * 2 * u * (1 - u), 2.2f, 2.2f, 0, MO_CRM, 0); } mo_oval(q, a, y, 7, 7, 0, MO_CRM, 2.6f); mo_oval(q, b, y, 7, 7, 0, MO_CRM, 2.6f); }
    const float fl = 0.45f + 0.55f * fabsf(sinf(T * 3.4f + 1.2f)), by = y + 3 * sinf(T * 2);
    for (int e = -1; e <= 1; e += 2) { sheet_move(q, px, by); sheet_grow(q, 1.18f * (float)e * fl, 1.18f); ink_begin(q); ink_to(q, 2, -2); ink_curve(q, 2, -2, 10, -34, 44, -32, 34, -6, 9); ink_curve(q, 34, -6, 30, 4, 12, 4, 2, 0, 5); mo_fill(q, MO_PK, 3); ink_begin(q); ink_to(q, 2, 1); ink_curve(q, 2, 1, 22, 2, 32, 14, 20, 24, 7); ink_curve(q, 20, 24, 10, 29, 4, 12, 2, 1, 6); to->corners--; mo_fill(q, MO_LE, 3); mo_oval(q, 24, -16, 7, 7, 0, MO_CRM, 2.2f); q->m = was; }
    sheet_move(q, px, by); sheet_grow(q, 1.18f, 1.18f); mo_oval(q, 0, 0, 6, 16, 0, MO_LI, 2.8f); for (int e = -1; e <= 1; e += 2) { ink_begin(q); ink_to(q, 0, -13); ink_bend(q, 0, -13, (float)e * 4, -24, (float)e * 11, -25, 5); ink_line(q, 2.4f, MO_INK); } ink_bead(q, now, MH_BUTTERFLY, 0, 2, 0, MO_TXT); q->m = was;
    const float X = maxf(lo + 120, minf(hi - 120, px)); ink_pair(q, MW_PITCH, PH_PITCH, X - 8, y - 58, 19, MO_CRM, MO_CRM, MO_TXT); ink_pair(q, MW_DEPTH, PH_DEPTH, X, y + 62, 17, MO_LE, MO_LE, MO_TXT); agm_handle(to, MH_BUTTERFLY, px - 46, y - 42, 92, 84, PH_PITCH, PH_DEPTH); }
  /* bubbles come off it with the sound */
  if (now->calm) s->n = 0; else if (dt > 0) {
    s->next -= dt; if (open > 0.32f && s->next <= 0 && s->n < MO_BUBBLES) { mo_bubble *b = &s->b[s->n++]; b->t = 0; b->x = MO_X + (chance(&s->dice) - 0.5f) * 700; b->r = 7 + chance(&s->dice) * 13; b->h = chance(&s->dice) * 360; b->y = MO_Y + 145; s->next = 0.30f + 0.3f * chance(&s->dice); }
    for (int i = s->n - 1; i >= 0; i--) { s->b[i].t += dt; if (s->b[i].t > 4) s->b[i] = s->b[--s->n]; }
  }
  for (int i = 0; i < s->n; i++) { const mo_bubble *b = &s->b[i]; const float x = b->x + 16 * sinf(b->t * 1.3f + b->h), y = b->y + b->t * 22; q->seen = in1(4 - b->t) * in1(b->t * 3); ink_oval(q, x, y, b->r, b->r, 0, hsl(b->h, 90, 84, 0.45f), 0); ink_oval(q, x, y, b->r, b->r, 0, hsl(b->h, 60, 66, 1), 2.4f); ink_begin(q); ink_arc(q, x, y, b->r * 0.62f, b->r * 0.62f, -2.7f, -1.7f, 5); ink_line(q, 2.6f, 0xffffffffu); q->seen = 1; }
  /* ---- in front, on the cloud ---- */
  const float Y = 546;
  { const float x = MO_AT(0); static const int N[4] = { 4, 6, 8, 12 }; int k = (int)(now->row[PH_STAGES] + 0.5f); k = k < 0 ? 0 : k > 3 ? 3 : k; const int n = N[k]; /* a flower with as many petals */
    STROKE(q, MO_STEM, 4, x, Y, x + 2, Y + 30); mo_oval(q, x + 13, Y + 20, 12, 6.5f, -0.5f, MO_MI, 2.6f); for (int i = 0; i < n; i++) { const float a = (float)i / (float)n * TAU + 0.1f * sinf(T); mo_oval(q, x + 19 * sinf(a), Y - 10 - 19 * cosf(a), n > 8 ? 6.4f : 8.8f, 14, a, i % 2 ? MO_PK : 0xffc2daffu, 2.6f); } mo_oval(q, x, Y - 10, 11, 11, 0, MO_CRM, 3); mo_name(q, MW_STAGES, PH_STAGES, x); }
  { const float x = MO_AT(1); static const uint32_t C[4] = { MO_PK, MO_LE, MO_MI, MO_SK }; STROKE(q, MO_CRM, 3.4f, x, Y - 8, x, Y + 32); sheet_move(q, x, Y - 10); sheet_turn(q, s->turn); /* a windmill */
    for (int i = 0; i < 4; i++) { sheet_turn(q, TAU / 4); ink_begin(q); ink_to(q, 0, 0); ink_to(q, 0, -32); ink_bend(q, 0, -32, 22, -26, 0, 0, 7); to->corners--; mo_fill(q, C[i], 2.8f); } q->m = was; ink_bead(q, now, MH_RATE, x, Y - 10, 0, MO_TXT); mo_name(q, MW_RATE, PH_RATE, x); }
  { const int set = now->row[PH_SYNC] > 0.5f; const float x = MO_AT(2), on = near(&s->sync, set ? 1 : 0, now, 0.12f), b = ink_beat(&s->beat, now), a = now->calm ? 0 : on * 0.45f * sinf(fmodf(b, 2) * TAU / 2); /* the bird beats time */
    sheet_move(q, x, Y + 28); sheet_turn(q, a * 0.5f); mo_oval(q, 0, -26, 23, 26, 0, on > 0.5f ? MO_SK : 0xcfcbe2ffu, 3); ink_oval(q, -2, -16, 13, 13, 0, MO_CRM, 0);
    for (int e = -1; e <= 1; e += 2) { const float g = (float)e, w = g * (-0.3f - on * 0.9f - a * g); mo_oval(q, g * 20 - 9 * sinf(w), -28 + 9 * cosf(w), 7, 15, w, on > 0.5f ? 0x7bb4f5ffu : 0xb9b4d4ffu, 2.6f); if (on > 0.5f) ink_oval(q, g * 8, -35, 2.8f, 3.8f, 0, MO_INK, 0); else { ink_begin(q); ink_arc(q, g * 8, -36, 3.4f, 3.4f, 0.2f, TAU / 2 - 0.2f, 5); ink_line(q, 2.4f, MO_INK); } } PATH(q, -5, -29, 5, -29, 0, -22); mo_fill(q, MO_PE, 2.4f); q->m = was; mo_name(q, MW_SYNC, PH_SYNC, x); }
  { const float x = MO_AT(3), b = phase * 359.0f / 360 * TAU - TAU / 4; for (int i = 0; i < 22; i++) { const float u = (float)i * TAU / 22; LINE(q, 2.8f, MO_LI, x + 34 * cosf(u), Y - 4 + 29 * sinf(u), x + 34 * cosf(u + 0.06f), Y - 4 + 29 * sinf(u + 0.06f)); } mo_oval(q, x, Y - 4, 11, 11, 0, MO_CRM, 3); /* the right bee follows the left one */
    for (int k = 0; k < 2; k++) { const float t = k ? b : -TAU / 4, u = x + 34 * cosf(t), w = Y - 4 + 29 * sinf(t); for (int e = -1; e <= 1; e += 2) mo_oval(q, u + (float)e * 7, w - 10, 6, 8, (float)e * 0.5f, 0xfffffff0u, 2); mo_oval(q, u, w, 12.5f, 11, 0, k ? MO_PK : 0xffd45effu, 2.8f); if (k) ink_bead(q, now, MH_PHASE, u, w, 0, MO_TXT); else ink_word(q, MW_L, u, w + 1, 16, MO_TXT, 0, AGM_CENTER); } mo_name(q, MW_PHASE, PH_PHASE, x); }
  { const float x = MO_AT(4), r = 10 + 21 * res + 1.6f * sinf(T * 3); for (int e = -1; e <= 1; e += 2) mo_oval(q, x + (float)e * 17, Y + 27, 13, 7, 0, MO_MI, 2.8f); mo_oval(q, x, Y + 8, 26, 23, 0, MO_MI, 3); /* the frog blows itself up */
    for (int e = -1; e <= 1; e += 2) { mo_oval(q, x + (float)e * 12, Y - 13, 10, 10, 0, MO_MI, 2.8f); ink_oval(q, x + (float)e * 12, Y - 14, 3, 4, 0, MO_INK, 0); } mo_oval(q, x, Y + 12, r, r * 0.92f, 0, 0xfff3c4ffu, 2.8f); ink_begin(q); ink_arc(q, x, Y + 12, r * 0.68f, r * 0.68f, -2.6f, -1.7f, 6); ink_line(q, 3, 0xffffffffu); ink_begin(q); ink_arc(q, x, Y - 6, 6, 5, 0.3f, TAU / 2 - 0.3f, 6); ink_line(q, 2.4f, MO_INK); ink_bead(q, now, MH_RESONANCE, x, Y + 14, 0, MO_TXT); mo_name(q, MW_RESONANCE, PH_RESONANCE, x); }
  { const float x = MO_AT(5), top = Y + 32 - 60 * mix, w = mixf(18, 26, mix); PATH(q, x - 18, Y + 32, x + 18, Y + 32, x + 26, Y - 28, x - 26, Y - 28); ink_fill(q, 0xffffffd9u); ink_begin(q); ink_to(q, x - 18, Y + 32); ink_to(q, x + 18, Y + 32); for (int i = 5; i >= 0; i--) ink_to(q, x - w + 2 * w * (float)i / 5, top + 1.8f * sinf(T * 2.6f + (float)i)); ink_fill(q, MO_LI); /* soapy water in a cup */
    STROKE(q, MO_PK, 3.6f, x + 4, Y + 20, x + 17, Y - 42); LINE(q, 3.4f, MO_INK, x - 26, Y - 28, x - 18, Y + 32, x + 18, Y + 32, x + 26, Y - 28); ink_bead(q, now, MH_MIX, x - 6, minf(Y + 24, top), 0, MO_TXT); mo_name(q, MW_MIX, PH_MIX, x); }
  { const float x = MO_AT(6) - 10; STROKE(q, MO_STEM, 3.4f, x - 4, Y + 32, x, Y - 6); /* dandelion seeds on the wind */
    for (int i = 0; i < 8; i++) { const float a = (float)i / 8 * TAU, o = drift * (0.4f + 0.6f * (float)((i * 5) % 8) / 8), u = x + 19 * cosf(a) + o * (32 + 9 * sinf(T * 0.8f + (float)i)), w = Y - 9 + 19 * sinf(a) + o * (14 * sinf(T * 0.9f + (float)i * 1.9f) - 6); if (drift < 0.5f) LINE(q, 2, faint(MO_INK, 1 - drift * 2), x, Y - 9, u, w); for (int k = -1; k <= 1; k++) { const float b = a * (1 - o) + (float)k * 0.7f; LINE(q, 2, MO_INK, u, w, u + 8 * cosf(b), w + 8 * sinf(b)); } mo_oval(q, u, w, 3.5f, 3.5f, 0, MO_CRM, 1.8f); }
    ink_bead(q, now, MH_DRIFT, x, Y - 9, 0, MO_TXT); mo_name(q, MW_DRIFT, PH_DRIFT, MO_AT(6)); }
  { const float x = MO_AT(7), k = near(&s->over, now->row[PH_FEEDBACK] > 0.5f ? 1 : 0, now, 0.13f), h = mixf(-34, 24, k), y = Y - 4; STROKE(q, MO_CRM, 3.4f, x, y - 26, x, y + 30); ink_begin(q); ink_arc(q, x + 6, y + 30, 6, 6, 0, TAU / 2, 7); mo_line(q, MO_CRM, 3, 4.4f); /* the umbrella turns inside out */
    for (int i = 0; i < 4; i++) { const float a = x - 38 + (float)i * 19, b = a + 19, px = x, py = y + h * 0.95f + 6; ink_begin(q); ink_to(q, px, py); ink_bend(q, px, py, mixf(x, a, 0.75f), y + h * 0.8f + 4, a, y - 4, 6); ink_bend(q, a, y - 4, (a + b) / 2, y - 9 * (1 - 2 * k) - 2, b, y - 4, 4); ink_bend(q, b, y - 4, mixf(x, b, 0.75f), y + h * 0.8f + 4, px, py, 6); to->corners--; mo_fill(q, i % 2 ? MO_CRM : MO_PK, 2.8f); } mo_name(q, MW_INVERT, PH_FEEDBACK, x); }
  { const float x = MO_AT(8), y = Y + 22 - 34 * low; sheet_move(q, x, y + 2 * sinf(T * 2)); ink_begin(q); ink_to(q, -22, -8); ink_bend(q, -22, -8, -16, 8, 4, 8, 5); ink_bend(q, 4, 8, 24, 8, 22, -8, 5); ink_bend(q, 22, -8, 12, -4, 6, -8, 4); mo_fill(q, MO_LE, 3); mo_oval(q, 8, -18, 12, 12, 0, MO_LE, 3); PATH(q, 17, -20, 29, -16, 17, -12); mo_fill(q, MO_PE, 2.4f); ink_oval(q, 11, -20, 2, 2.8f, 0, MO_INK, 0); ink_bead(q, now, MH_LOW, -7, -4, 0, MO_TXT); q->m = was; /* the duck swims on what stays as it was */
    ink_begin(q); ink_to(q, x - 38, Y + 34); for (int i = 0; i <= 8; i++) ink_to(q, x - 38 + (float)i * 9.5f, y + 5 + 2.4f * sinf(T * 2.6f + (float)i * 1.2f)); ink_to(q, x + 38, Y + 34); mo_fill(q, 0x9ccbffebu, 2.8f); mo_name(q, MW_LOW, PH_LOW, x); }
  { const float x = MO_AT(9), r = 13 + 19 * level, y = Y + 6 - 16 * level + 2 * sinf(T * 1.4f); ink_begin(q); ink_to(q, x, y + r); ink_bend(q, x, y + r, x + 7, y + r + 10, x - 1, Y + 34, 6); ink_line(q, 2.4f, MO_INK); mo_oval(q, x, y, r * 0.92f + 1, r, 0, MO_PE, 3); PATH(q, x - 4, y + r + 5, x + 4, y + r + 5, x, y + r - 1); mo_fill(q, MO_PE, 2.4f); ink_begin(q); ink_arc(q, x, y, r * 0.66f, r * 0.66f, -2.7f, -1.8f, 6); ink_line(q, 3.4f, 0xffffffffu); ink_bead(q, now, MH_LEVEL, x + 1, y + 1, 0, MO_TXT); mo_name(q, MW_LEVEL, PH_LEVEL, x); } /* a balloon */
  { static const int H[10][3] = { { MH_STAGES, PH_STAGES, 1 }, { MH_RATE, PH_RATE, 0 }, { MH_SYNC, PH_SYNC, 1 }, { MH_PHASE, PH_PHASE, 0 }, { MH_RESONANCE, PH_RESONANCE, 0 }, { MH_MIX, PH_MIX, 0 }, { MH_DRIFT, PH_DRIFT, 0 }, { MH_INVERT, PH_FEEDBACK, 1 }, { MH_LOW, PH_LOW, 0 }, { MH_LEVEL, PH_LEVEL, 0 } }; for (int i = 0; i < 10; i++) { agm_draw *h = agm_handle(to, H[i][0], MO_AT(i) - 46, 490, 92, 146, H[i][1], -1); if (H[i][2]) h->flags = AGM_STEPS; } }
}
#endif
