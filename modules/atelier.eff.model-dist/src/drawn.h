/* drawn.h - the Drive Lab's face, drawn by the module (agm.h, "A face the module draws itself").
 *
 * An alley behind a repair shop, in neon tubes. The sign on the left is bent into the curve that the distortion works with, in from the
 * left and out upwards, and two lights run on it as far as the sound swings now; one bends it with a finger (Drive). The sign on the right
 * is the wave that comes out. Below: the sign with the Kind (its two arrows step it), two cats on a row of tubes that sit where the lows
 * and the highs are cut, a plunger (Push), a plain wave that turns into the bent one (Mix) and a horn (Level). view: src/face.h.
 * SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky). */
#ifndef DL_DRAWN_H
#define DL_DRAWN_H
#include "ink.h"

enum { DS_WALL };
enum { DW_IN, DW_OUT, DW_DRIVE, DW_COMES, DW_QUIET, DW_KIND, DW_LOWS, DW_HIGHS, DW_50, DW_200, DW_1K, DW_5K, DW_20K, DW_PUSH, DW_MIX, DW_LEVEL };
enum { DH_CURVE, DH_KIND, DH_LOW, DH_HIGH, DH_PUSH, DH_MIX, DH_LEVEL };
#define DL_CY 0x45e0ffffu
#define DL_PK 0xff5fa8ffu
#define DL_YE 0xffd45effu
#define DL_GR 0x7cf29affu
#define DL_VI 0xa98bffffu
#define DL_OR 0xff9a55ffu
#define DL_CR 0xfff2e0ffu
#define DL_BK 0x120b26ffu
#define DL_DIM 0xb7a6eeffu
static const ink_row DL_ROW[MD_ROWS] = { { 0, 100, 0, 0 }, { 0, 24, 0, 1 }, { 500, 22000, 1, 0 }, { 20, 1000, 1, 0 }, { -12, 36, 0, 0 }, { -24, 12, 0, 0 }, { 0, 1, 0, 0 } };
typedef struct { float t, swing, out, wave[64], kicked, lo, hi, push, mix, level, real; int kind, woke; } dl_seen;

/* the path as a glass tube: its dark on the wall, the glow, the colour and the white hot middle. on: how much it is lit */
static void dl_tube(ink *q, uint32_t c, float w, float on, int closed) {
  const int first = q->first, n = q->to->corners - first; const float k = sheet_size(q), W[5] = { w + 5, w * 5.5f, w * 3, w, w * 0.36f }, S[5] = { 1, 0.13f * on, 0.20f * on, 0.28f + 0.72f * on, 0.10f + 0.80f * on };
  for (int i = 0; i < 5; i++) { if (S[i] < 0.01f) continue; agm_draw *l = agm_line(q->to, first, W[i] * k, i ? faint(i == 4 ? blend(c, 0xffffffffu, 0.78f) : c, q->seen * S[i]) : faint(0x06031280u, q->seen)); l->j = n; if (closed) l->flags |= AGM_CLOSED; }
}
#define TUBE(q, c, w, on, ...) do { PATH(q, __VA_ARGS__); dl_tube(q, c, w, on, 0); } while (0)
static void dl_name(ink *q, int word, int row, float x) { ink_word(q, word, x, 602, 16, DL_DIM, DL_BK, AGM_CENTER); ink_value(q, row, x, 623, 18, DL_CR, DL_BK, AGM_CENTER); }
static float dl_x(float hz) { return 420 + 520 * logf(hz / 20) / logf(1100); }

/* a cat out of one tube, on its way to the right (d 1) or the left (-1) */
static void dl_cat(ink *q, const agm_look *now, int handle, float x, float y, float d, uint32_t c, float T) {
  const ink_sheet was = q->m; const float z = agm_held(now, handle) ? 1.1f : 1, t = 5 * sinf(T * 1.5f + d), wink = fmodf(T + d + 4, 4) < 0.13f; sheet_move(q, x, y); sheet_grow(q, d * z, z);
  ink_begin(q); ink_to(q, -28, -30 + t); ink_curve(q, -28, -30 + t, -38, -20 + t, -36, 2, -14, 0, 8); dl_tube(q, c, 4, 1, 0);
  ink_begin(q); ink_to(q, 14, -30); ink_to(q, 14, 0); ink_to(q, -14, 0); ink_curve(q, -14, 0, -20, -24, -10, -36, -2, -42, 7); { const int first = q->first; ink_fill(q, 0x080416d9u); q->first = first; } dl_tube(q, c, 4, 1, 0);
  ink_begin(q); ink_to(q, -5, -40); ink_to(q, -8, -62); ink_to(q, 2, -54); ink_to(q, 13, -54); ink_to(q, 22, -63); ink_to(q, 21, -42); ink_bend(q, 21, -42, 18, -30, 8, -30, 4); ink_bend(q, 8, -30, -3, -30, -5, -40, 4); { const int first = q->first; ink_fill(q, DL_BK); q->first = first; } dl_tube(q, c, 4, 1, 1);
  for (int e = 2; e <= 14; e += 12) if (wink) LINE(q, 2, DL_YE, (float)e - 3, -43, (float)e + 3, -43); else ink_oval(q, (float)e, -43, 2.6f, 4, 0, DL_YE, 0);
  ink_bead(q, now, handle, 1, -12, 0, DL_BK); q->m = was;
}

static void dl_draw(void *keep, const agm_look *now, agm_list *to) {
  dl_seen *s = (dl_seen *)keep; ink pen = ink_on(to), *q = &pen; const float *view = now->view, dt = now->step; const agm_finger *f; if (!now->calm) s->t = fmodf(s->t + dt, 100 * TAU); const float T = s->t;
  float drive = row_at(&DL_ROW[MD_DRIVE], now->row[MD_DRIVE]); if ((f = agm_held(now, DH_CURVE))) { drive = in1(row_at(&DL_ROW[MD_DRIVE], f->was[0]) + ((f->x - f->x0) * 0.5f - (f->y - f->y0)) / 200); agm_set(to, MD_DRIVE, row_of(&DL_ROW[MD_DRIVE], drive)); }
  float cut[2]; for (int i = 0; i < 2; i++) { const int row = i ? MD_LOW : MD_HIGH; cut[i] = now->row[row]; if ((f = agm_held(now, DH_LOW + i))) { cut[i] = maxf(DL_ROW[row].lo, minf(DL_ROW[row].hi, 20 * powf(1100, logf(f->was[0] / 20) / logf(1100) + (f->x - f->x0) / 520))); agm_set(to, row, cut[i]); } }
  const float push = near(&s->push, ink_hold(now, to, DL_ROW, DH_PUSH, 0, MD_IN, 220, 220), now, 0.05f), mix = near(&s->mix, ink_hold(now, to, DL_ROW, DH_MIX, 0, MD_MIX, 220, 220), now, 0.05f), level = near(&s->level, ink_hold(now, to, DL_ROW, DH_LEVEL, 0, MD_OUT, 220, 220), now, 0.05f);
  const float in = powf(10, (view[128] * 72 - 60) / 20), out = near(&s->out, powf(10, (view[129] * 72 - 60) / 20), now, 0.07f), swing = in1(near(&s->swing, in > 0.0011f ? in : 0, now, 0.05f));
  float curve[63], wave[64], sum = 0; for (int i = 0; i < 63; i++) sum += view[65 + i]; /* before the first sound has been worked out the curve lies straight */
  for (int i = 0; i < 63; i++) curve[i] = sum > 0 ? view[65 + i] : (float)i / 62; for (int i = 0; i < 64; i++) wave[i] = sum > 0 ? view[i] : 0.5f;
  agm_picture(to, DS_WALL, 0, 0, 1000, 640, 1);
  { /* ---- the curve ---- */
    const float x = 52, y = 42, w = 396, h = 262;
#define X(u) (x + 22 + (u) * (w - 44))
#define Y(u) (y + h - 26 - (u) * (h - 52))
    for (int i = 0; i < 30; i++) { const float u = (float)i / 30, v = u + 0.01f; LINE(q, 2, 0xfff2e073u, X(u), Y(u), X(v), Y(v)); }
    ink_begin(q); for (int i = 0; i < 63; i++) ink_to(q, X((float)i / 62), Y(curve[i])); dl_tube(q, blend(DL_CY, 0xb8ff6effu, drive), 6.5f, 1, 0);
    for (int e = -1; e <= 1; e += 2) { const float u = 0.5f + (float)e * swing * 0.5f, p = u * 62; const int k = p < 61 ? (int)p : 61; const float yy = Y(mixf(curve[k], curve[k + 1], p - (float)k)); LINE(q, 1.6f, 0xfff2e061u, X(u), yy, X(u), Y(0) + 6); ink_oval(q, X(u), yy, 9.5f, 9.5f, 0, DL_BK, 0); ink_oval(q, X(u), yy, 7, 7, 0, DL_CR, 0); }
    ink_word(q, DW_IN, X(1) - 2, Y(0) + 11, 16, DL_CR, DL_BK, AGM_RIGHT); ink_word(q, DW_OUT, X(0), Y(1) - 10, 16, DL_CR, DL_BK, 0);
    const float gx = X(50.0f / 62), gy = Y(curve[50]), ny = gy > y + h * 0.5f ? y + 28 : y + h - 52; ink_bead(q, now, DH_CURVE, gx, gy, 0, DL_BK); ink_word(q, DW_DRIVE, x + w - 82, ny, 19, DL_YE, DL_BK, AGM_RIGHT); ink_value(q, MD_DRIVE, x + w - 76, ny, 20, DL_YE, DL_BK, 0);
    agm_handle(to, DH_CURVE, gx - 38, gy - 38, 76, 76, MD_DRIVE, -1);
#undef X
#undef Y
  }
  { /* ---- the wave ---- */
    const float x = 552, y = 42, w = 396, h = 262; ink_begin(q); for (int i = 0; i < 64; i++) ink_to(q, x + 22 + (float)i / 63 * (w - 44), y + h / 2 - (near(&s->wave[i], wave[i], now, 0.045f) - 0.5f) * 2 * h * 0.46f); dl_tube(q, DL_PK, 6.5f, 1, 0);
    if (!s->woke) { s->woke = 1; s->real = -60; } const float d = near(&s->real, maxf(-60, minf(0, view[129] * 72 - 60)), now, 0.25f); ink_word(q, DW_COMES, x + 24, y + 24, 16, 0xffc2dcffu, DL_BK, 0); if (d < -58) ink_word(q, DW_QUIET, x + w - 24, y + 24, 16, DL_CR, DL_BK, AGM_RIGHT); else ink_number(q, floorf(d + 0.5f), AGM_AS_DB, x + w - 24, y + 24, 16, DL_CR, DL_BK, AGM_RIGHT); }
  { /* ---- the sign with the Kind ---- */
    int kind = (int)(now->row[MD_KIND] + 0.5f); if ((f = agm_held(now, DH_KIND))) agm_set(to, MD_KIND, (float)(kind = ((int)(f->was[0] + 0.5f) + (f->x0 < 200 ? 24 : 1)) % 25)); if (kind != s->kind) { s->kind = kind; s->kicked = dt > 0 && !now->calm ? 1 : 0; } s->kicked *= expf(-dt / 0.16f); const float x = 200, y = 396 + 2 * s->kicked * sinf(T * 40);
    ink_round(q, x - 150, y - 46, 300, 92, 46); { const int first = q->first; ink_fill(q, 0x080416dbu); q->first = first; } dl_tube(q, DL_VI, 5, 1, 1);
    ink_word(q, DW_KIND, x, y - 26, 16, 0xcdbeffffu, 0, AGM_CENTER); ink_value(q, MD_KIND, x, y + 2, 29, DL_CR, 0, AGM_CENTER); for (int e = -1; e <= 1; e += 2) TUBE(q, DL_YE, 4, 1, x + (float)e * 112, y - 11, x + (float)e * 126, y, x + (float)e * 112, y + 11);
    for (int i = 0; i < 25; i++) ink_oval(q, x - 84 + (float)i * 7, y + 30, i == kind ? 4 : 2, i == kind ? 4 : 2, 0, i == kind ? DL_YE : 0x5b4a96ffu, 0);
    agm_handle(to, DH_KIND, 50, 350, 300, 92, MD_KIND, -1); }
  { /* ---- two cats on the row of what is let through ---- */
    const float y = 446, lo = near(&s->lo, dl_x(cut[0]), now, 0.05f), hi = near(&s->hi, dl_x(cut[1]), now, 0.05f); static const uint32_t C[4] = { DL_OR, DL_YE, DL_GR, DL_CY }; static const float M[5] = { 50, 200, 1000, 5000, 20000 };
    for (int i = 0; i < 26; i++) { const float x = 420 + ((float)i + 0.5f) * 20, u = ((float)i + 0.5f) / 26, h = 16 + 12 * sinf(u * TAU / 2) + 20 * in1(out * 1.5f) * (0.5f + 0.5f * sinf((float)i * 1.7f + T * 3)), on = in1((x - lo) / 12 + 0.5f) * in1((hi - x) / 12 + 0.5f); TUBE(q, C[(int)((float)i / 6.5f)], 6, 0.05f + 0.95f * on, x, y, x, y - h); }
    TUBE(q, 0x6e59b8ffu, 3, 0.5f, 416, y + 12, 944, y + 12); for (int i = 0; i < 5; i++) ink_word(q, DW_50 + i, dl_x(M[i]), y + 29, 16, DL_DIM, DL_BK, AGM_CENTER);
    dl_cat(q, now, DH_LOW, lo, y + 10, 1, DL_GR, T); dl_cat(q, now, DH_HIGH, hi, y + 10, -1, DL_CY, T); const float a = maxf(452, minf(940, lo)) + 20, b = minf(914, maxf(maxf(hi, lo + 150), 480)) - 44;
    ink_pair(q, DW_LOWS, MD_HIGH, a + 8, y - 92, 16, DL_DIM, DL_CR, DL_BK); ink_pair(q, DW_HIGHS, MD_LOW, b + 8, y - 92, 16, DL_DIM, DL_CR, DL_BK);
    agm_handle(to, DH_LOW, lo - 34, 386, 68, 74, MD_HIGH, -1); agm_handle(to, DH_HIGH, hi - 34, 386, 68, 74, MD_LOW, -1); }
  const float Y = 548;
  { const float x = 180, d = mixf(-34, 10, push); /* a plunger */
    PATH(q, x - 34, Y + 12, x - 34, Y + 38, x + 34, Y + 38, x + 34, Y + 12); { const int first = q->first; ink_fill(q, 0x080416ccu); q->first = first; } dl_tube(q, DL_OR, 4.5f, 1, 1); TUBE(q, DL_CR, 4, 1, x, Y + 12, x, Y + d); TUBE(q, DL_PK, 6, 1, x - 27, Y + d, x + 27, Y + d);
    for (int i = 0; i < 5; i++) { const float on = in1(push * 5 - (float)i + 0.2f), e = i % 2 ? 1 : -1, a = -0.3f - (float)i * 0.28f, o = 5 * sinf(T * 6 + (float)i); if (on < 0.05f) continue; q->seen = on; TUBE(q, DL_YE, 3, 1, x + e * (44 + o), Y + 22 + a * 14, x + e * (56 + o), Y + 22 + a * 24); q->seen = 1; }
    ink_bead(q, now, DH_PUSH, x, Y + d, 0, DL_BK); dl_name(q, DW_PUSH, MD_IN, x); }
  { const float x = 500; float by = Y; /* the plain wave turns into the bent one */
    for (int k = 0; k < 2; k++) { const float p = k ? mix : 1 - mix; ink_begin(q); for (int i = 0; i <= 50; i++) { const float u = (float)i / 50, v = sinf(u * TAU * 2 - T * 2), b = maxf(-0.72f, minf(0.72f, v * 2.6f)) * 1.18f; ink_to(q, x - 78 + u * 156, Y + 4 - 25 * (k ? b : v)); if (i == 25) by = Y + 4 - 25 * mixf(v, b, mix); } q->seen = 0.18f + 0.82f * p; dl_tube(q, k ? DL_PK : DL_CY, 4, 0.2f + 0.8f * p, 0); q->seen = 1; }
    ink_bead(q, now, DH_MIX, x, by, 0, DL_BK); dl_name(q, DW_MIX, MD_MIX, x); }
  { const float x = 812; /* a horn */
    PATH(q, x - 48, Y - 7, x - 30, Y - 7, x + 4, Y - 31, x + 4, Y + 38, x - 30, Y + 14, x - 48, Y + 14); { const int first = q->first; ink_fill(q, 0x080416ccu); q->first = first; } dl_tube(q, DL_GR, 4.5f, 1, 1);
    for (int i = 0; i < 4; i++) { const float on = in1(level * 4.3f - (float)i), r = 24 + (float)i * 14 + 1.5f * sinf(T * 5 - (float)i); ink_begin(q); ink_arc(q, x - 4, Y + 3, r, r, -0.62f, 0.62f, 8); q->seen = 0.14f + 0.86f * on; dl_tube(q, DL_YE, 4, on, 0); q->seen = 1; }
    ink_bead(q, now, DH_LEVEL, x - 18, Y + 3, 0, DL_BK); dl_name(q, DW_LEVEL, MD_OUT, x); }
  agm_handle(to, DH_PUSH, 88, 500, 184, 138, MD_IN, -1); agm_handle(to, DH_MIX, 408, 500, 184, 138, MD_MIX, -1); agm_handle(to, DH_LEVEL, 720, 500, 184, 138, MD_OUT, -1);
}
#endif
