/* drawn.h - the Flanger's face, drawn by the module (agm.h, "A face the module draws itself").
 *
 * The cabin of a small spaceship, flat colour and one dark line. Through the porthole: rings for the tones from deep (the middle) to 2 kHz
 * (the rim). A ring is dark where the flanger lets that tone through least, so they crowd together and run as it sweeps. The ship stands
 * where the sweep starts (Position) and the bar under it reaches as far as it goes (Depth): one finger moves both. Round it: a radar that
 * goes round once in every sweep (Rate), two magnets (Feedback), two satellites (Width), a tank (Mix), and on the desk a lever past a gate
 * (Through zero), two moons (Phase), a metronome (Sync), a cat afloat (Invert), crystals (Dry below), a loudspeaker (Level).
 * view: src/face.h.
 * SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky). */
#ifndef FL_DRAWN_H
#define FL_DRAWN_H
#include "ink.h"

enum { SP_CABIN };
enum { SW_POSITION, SW_DEPTH, SW_RATE, SW_FEEDBACK, SW_WIDTH, SW_MIX, SW_THROUGH, SW_PHASE, SW_SYNC, SW_INVERT, SW_LOW, SW_LEVEL, SW_L };
enum { SH_SHIP, SH_RATE, SH_FEEDBACK, SH_WIDTH, SH_MIX, SH_THROUGH, SH_PHASE, SH_SYNC, SH_INVERT, SH_LOW, SH_LEVEL };
#define SP_INK 0x2b1a3fffu
#define SP_CRM 0xfff0cfffu
#define SP_OR 0xf2783cffu
#define SP_TE 0x2fa6a0ffu
#define SP_YE 0xffc24affu
#define SP_PK 0xf2668bffu
#define SP_VI 0x8e74ccffu
#define SP_BL 0x5e8fe0ffu
#define SP_MINT 0x7fd8c8ffu
#define SP_SKY 0x7fd3ffffu
#define SP_X 500.0f
#define SP_Y 244.0f
#define SP_R 212.0f
static const ink_row SP_ROW[FL_ROWS] = { { 0.1, 5, 1, 0 }, { 0, 10, 0, 0 }, { 0, 10, 0, 0 }, { 0, 1, 0, 0 }, { 0, 100, 0, 0 }, { 0, 359, 0, 0 }, { 0, 1, 0, 1 }, { 0, 1, 0, 0 }, { 0, 1, 0, 1 }, { 0, 1, 0, 0 }, { 20, 800, 1, 0 }, { -24, 12, 0, 0 } };
typedef struct { float t, turn, beat, place, depth, fb, width, mix, zero, phase, sync, over, low, level, ring[FL_RINGS]; } sp_seen;

static float sp_x(float ms) { return SP_X + 14 + ms * 18.4f; }
static void sp_name(ink *q, int word, int row, float x, float y) { ink_word(q, word, x, y, 16, 0xffd79affu, SP_INK, AGM_CENTER); ink_value(q, row, x, y + 21, 18, SP_CRM, SP_INK, AGM_CENTER); }
/* the path in one flat colour with the dark line round it */
static void sp_fill(ink *q, uint32_t c, float w) { ink_both(q, c, w, w > 0 ? SP_INK : 0); }
static void sp_box(ink *q, float x, float y, float w, float h, float r, uint32_t c, float line) { ink_round(q, x, y, w, h, r); sp_fill(q, c, line); }
static void sp_oval(ink *q, float x, float y, float rx, float ry, float r, uint32_t c, float w) { if (w > 0) ink_oval(q, x, y, rx + w / 2, ry + w / 2, r, SP_INK, 0); ink_oval(q, x, y, rx - w / 2, ry - w / 2, r, c, 0); }
/* an open line in colour with a dark edge */
static void sp_line(ink *q, uint32_t c, float w, float edge) { const int first = q->first, n = q->to->corners - first; const float k = sheet_size(q); agm_line(q->to, first, (w + edge) * k, faint(SP_INK, q->seen))->j = n; agm_line(q->to, first, w * k, faint(c, q->seen))->j = n; }
#define STROKE(q, c, w, ...) do { PATH(q, __VA_ARGS__); sp_line(q, c, w, 5); } while (0)

static void sp_draw(void *keep, const agm_look *now, agm_list *to) {
  sp_seen *s = (sp_seen *)keep; ink pen = ink_on(to), *q = &pen; const float *view = now->view, dt = now->step; if (!now->calm) { s->t = fmodf(s->t + dt, 100 * TAU); s->turn = fmodf(s->turn + dt * now->row[FL_RATE], 1); } const float T = s->t, loud = in1(view[109]);
#define HOLD(h, row) ink_hold(now, to, SP_ROW, h, 0, row, 200, 200)
  const float p = near(&s->place, ink_hold(now, to, SP_ROW, SH_SHIP, 0, FL_POSITION, 184, 0) * 10, now, 0.05f), d = near(&s->depth, ink_hold(now, to, SP_ROW, SH_SHIP, 1, FL_DEPTH, 0, 150) * 10, now, 0.05f), fb = near(&s->fb, HOLD(SH_FEEDBACK, FL_FEEDBACK), now, 0.05f), wide = near(&s->width, HOLD(SH_WIDTH, FL_WIDTH), now, 0.05f), mix = near(&s->mix, HOLD(SH_MIX, FL_MIX), now, 0.05f), zero = near(&s->zero, HOLD(SH_THROUGH, FL_THROUGH), now, 0.05f), low = near(&s->low, HOLD(SH_LOW, FL_LOW), now, 0.05f), level = near(&s->level, HOLD(SH_LEVEL, FL_LEVEL), now, 0.05f), phase = near(&s->phase, HOLD(SH_PHASE, FL_PHASE), now, 0.05f); HOLD(SH_RATE, FL_RATE);
#undef HOLD
  agm_picture(to, SP_CABIN, 0, 0, 1000, 640, 1);
  /* ---- the rings, from the rim inwards ---- */
  ink_oval(q, SP_X, SP_Y, SP_R, SP_R, 0, 0x140f33ffu, 0);
  for (int i = FL_RINGS - 1; i >= 0; i--) { const float l = near(&s->ring[i], view[65 + i], now, 0.045f), r = (float)(i + 1) * SP_R / FL_RINGS, w = 1 + 0.006f * sinf(T * 0.9f + (float)i * 0.5f) * (i < FL_RINGS - 1 ? 1 : 0); ink_oval(q, SP_X, SP_Y, r * w, r / w, 0, hsl(330 + (float)i * 7.2f, 62 + 22 * l, 13 + 60 * in1(l * 1.05f), 1), 0); }
  { uint32_t dice = 2; for (int i = 0; i < 40; i++) { const float a = chance(&dice) * TAU, z = fmodf(chance(&dice) + T * 0.05f, 1), r = z * (SP_R - 3), k = 0.6f + 2.2f * z; ink_oval(q, SP_X + r * cosf(a), SP_Y + r * sinf(a), k, k, 0, faint(0xfffae6ffu, 0.25f + 0.6f * z), 0); } }
  /* how far the delay sweeps, and the ship that stands where it starts */
  for (int i = 0; i <= 10; i += 2) LINE(q, 2.4f, 0xfff0cfccu, sp_x((float)i), SP_Y + 34, sp_x((float)i), SP_Y + (i % 10 ? 41 : 46)); PATH(q, sp_x(p), SP_Y + 34, sp_x(minf(9.9f, p + d)), SP_Y + 34); sp_line(q, SP_YE, 5, 4);
  { const ink_sheet was = q->m; const float x = sp_x(p), f = 10 + 13 * loud + 2 * sinf(T * 19); sheet_move(q, x, SP_Y + 2 * sinf(T * 2)); sheet_turn(q, 0.08f * sinf(T * 1.3f));
    for (int i = 0; i < 2; i++) { const float k = i ? 0.55f : 1; ink_begin(q); ink_to(q, -8 * k, 25); ink_bend(q, -8 * k, 25, 0, 25 + f * 2 * k, 8 * k, 25, 6); sp_fill(q, i ? SP_YE : SP_OR, i ? 0 : 2.6f); } for (int e = -1; e <= 1; e += 2) { const float g = (float)e; PATH(q, g * 11, 6, g * 24, 25, g * 9, 22); sp_fill(q, SP_PK, 2.6f); }
    ink_begin(q); ink_to(q, 0, -40); ink_bend(q, 0, -40, 19, -16, 12, 25, 7); ink_to(q, -12, 25); ink_bend(q, -12, 25, -19, -16, 0, -40, 7); to->corners--; sp_fill(q, SP_CRM, 3); ink_begin(q); ink_to(q, 0, -40); ink_bend(q, 0, -40, 10, -28, 13.4f, -17, 4); ink_to(q, -13.4f, -17); ink_bend(q, -13.4f, -17, -10, -28, 0, -40, 4); to->corners--; sp_fill(q, SP_OR, 2.6f);
    sp_oval(q, 0, -5, 6, 6, 0, SP_SKY, 2.6f); ink_bead(q, now, SH_SHIP, 0, 14, 0, SP_INK); q->m = was;
    ink_begin(q); ink_arc(q, SP_X, SP_Y, SP_R - 16, SP_R - 16, -2.75f, -1.95f, 12); ink_line(q, 11, 0xffffff38u); ink_begin(q); ink_arc(q, SP_X, SP_Y, SP_R - 16, SP_R - 16, -1.82f, -1.72f, 3); ink_line(q, 11, 0xffffff38u); ink_oval(q, SP_X, SP_Y, SP_R, SP_R, 0, SP_INK, 4);
    const float X = maxf(SP_X - 60, minf(SP_X + 112, x)); ink_pair(q, SW_POSITION, FL_POSITION, X + 12, SP_Y - 64, 17, SP_CRM, SP_CRM, SP_INK); ink_pair(q, SW_DEPTH, FL_DEPTH, X, SP_Y + 66, 17, SP_YE, SP_YE, SP_INK); agm_handle(to, SH_SHIP, x - 42, SP_Y - 50, 84, 104, FL_POSITION, FL_DEPTH); }
  /* ---- at the sides ---- */
  { const float x = 126, y = 116, c = cosf(s->turn * TAU); const ink_sheet was = q->m; /* a radar that goes round once in every sweep */
    STROKE(q, SP_VI, 9, x, y + 40, x, y + 70); sp_box(q, x - 34, y + 62, 68, 13, 6, SP_VI, 3); sheet_move(q, x, y); sheet_grow(q, c * 0.35f + (c < 0 ? -0.65f : 0.65f), 1); ink_begin(q); ink_to(q, -10, -46); ink_bend(q, -10, -46, 46, 0, -10, 46, 9); ink_bend(q, -10, 46, -34, 0, -10, -46, 9); to->corners--; sp_fill(q, SP_MINT, 3);
    ink_begin(q); ink_to(q, -10, -46); ink_bend(q, -10, -46, 14, 0, -10, 46, 8); ink_bend(q, -10, 46, -34, 0, -10, -46, 8); to->corners--; sp_fill(q, SP_TE, 2.6f); STROKE(q, SP_YE, 3, 4, 0, 40, 0); sp_oval(q, 42, 0, 7, 7, 0, SP_OR, 2.6f); q->m = was; ink_bead(q, now, SH_RATE, x, y + 68, 0, SP_INK); sp_name(q, SW_RATE, FL_RATE, x, y + 94); }
  { const float x = 126, y = 330, g = mixf(44, 13, fb); const ink_sheet was = q->m; /* two magnets, closer and closer, and what jumps between them */
    for (int e = -1; e <= 1; e += 2) { sheet_move(q, x + (float)e * (g + 22), y); sheet_grow(q, (float)e, 1); ink_begin(q); ink_to(q, -20, -34); ink_arc(q, 4, 0, 34, 34, -TAU / 4, TAU / 4, 12); ink_to(q, -20, 34); ink_to(q, -20, 14); ink_arc(q, 4, 0, 14, 14, TAU / 4, -TAU / 4, 8); ink_to(q, -20, -14); sp_fill(q, e < 0 ? SP_PK : SP_BL, 3); for (int k = 0; k < 2; k++) { ink_box(q, -20, k ? 14 : -34, 12, 20, SP_CRM); ink_line(q, 2.6f, SP_INK)->flags |= AGM_CLOSED; } q->m = was; }
    for (int o = -24; o <= 24; o += 48) { const int n = 1 + (int)(fb * 3 + 0.5f); for (int k = 0; k < n; k++) { ink_begin(q); for (int i = 0; i <= 5; i++) ink_to(q, x - g + (float)i / 5 * 2 * g, y + (float)o + (i % 5 ? ((float)k - (float)(n - 1) / 2) * 5 + 4 * fb * sinf(T * 7 + (float)i * 2.4f + (float)k * 1.9f) : 0)); sp_line(q, SP_YE, 2.2f, 2.2f); } }
    ink_bead(q, now, SH_FEEDBACK, x - g - 46, y, 0, SP_INK); sp_name(q, SW_FEEDBACK, FL_FEEDBACK, x, y + 58); }
  { const float x = 874, y = 122, e0 = mixf(15, 58, wide); /* two satellites, each on its side */
    for (int e = -1; e <= 1; e += 2) { const float X = x + (float)e * e0, Y = y + 4 * sinf(T * 1.6f + (float)e); sp_box(q, X - 24, Y - 9, 10, 18, 2, SP_BL, 2.4f); sp_box(q, X + 14, Y - 9, 10, 18, 2, SP_BL, 2.4f); sp_box(q, X - 10, Y - 16, 20, 32, 6, e < 0 ? SP_YE : SP_PK, 3); sp_oval(q, X, Y - 22, 9, 5, 0, SP_CRM, 2.4f); if (e < 0) ink_oval(q, X, Y + 2, 4, 4, 0, SP_INK, 0); else ink_bead(q, now, SH_WIDTH, X, Y + 1, 0, SP_INK); }
    for (int i = 0; i < 9; i++) { const float u = ((float)i + 0.3f) / 9, v = u + 0.03f; LINE(q, 3, SP_CRM, x - e0 + 2 * e0 * u, y + 34 + 4 * u * (1 - u) * e0 * 0.175f, x - e0 + 2 * e0 * v, y + 34 + 4 * v * (1 - v) * e0 * 0.175f); } sp_name(q, SW_WIDTH, FL_WIDTH, x, y + 70); }
  { const float x = 874, y = 326, h = y + 46 - 92 * mix; /* the tank */
    ink_round(q, x - 30, y - 46, 60, 92, 22); { const int first = q->first, n = to->corners - first; ink_fill(q, 0x2b3a78ffu)->j = n; agm_window(to, first)->j = n;
      for (int k = 0; k < 2; k++) { ink_begin(q); ink_to(q, x - 32, y + 50); for (int i = 0; i <= 8; i++) ink_to(q, x - 32 + (float)i * 8, h + (k ? 0 : -5) + 2.6f * sinf(T * 2.4f + (float)i * 0.8f + (k ? 0 : 1.6f))); ink_to(q, x + 32, y + 50); ink_fill(q, k ? SP_PK : 0xf28fb0ffu); } ink_box(q, x - 21, y - 34, 7, 64, 0xffffff59u); agm_back(to); agm_draw *l = agm_line(to, first, 3, SP_INK); l->j = n; l->flags |= AGM_CLOSED; }
    sp_box(q, x - 20, y - 58, 40, 14, 5, SP_YE, 3); sp_box(q, x - 34, y + 42, 68, 13, 5, SP_VI, 3); for (int i = 1; i < 4; i++) LINE(q, 2.4f, SP_CRM, x + 30, y + 46 - 23 * (float)i, x + 20, y + 46 - 23 * (float)i); ink_bead(q, now, SH_MIX, x, maxf(y - 32, minf(y + 32, h)), 0, SP_INK); sp_name(q, SW_MIX, FL_MIX, x, y + 73); }
  /* ---- the desk ---- */
  const float Y = 546; const ink_sheet was = q->m;
  { const float x = 100, a = mixf(-0.72f, 0.72f, zero); /* the lever passes the gate in the middle when one tape overtakes the other */
    sp_box(q, x - 46, Y + 8, 92, 24, 9, 0x5e4a9cffu, 3); LINE(q, 3, SP_YE, x, Y + 10, x, Y + 30); sheet_move(q, x, Y + 22); sheet_turn(q, a); STROKE(q, 0xd9cdf6ffu, 6, 0, 0, 0, -48); sp_oval(q, 0, -54, 15, 15, 0, SP_OR, 3); ink_bead(q, now, SH_THROUGH, 0, -54, 0, SP_INK); q->m = was; sp_name(q, SW_THROUGH, FL_THROUGH, x, 592); }
  { const float x = 260, y = Y - 8, b = phase * 359.0f / 360 * TAU - TAU / 4; /* how far the right ear's sweep runs behind the left one */
    for (int i = 0; i < 24; i++) { const float u = (float)i * TAU / 24; LINE(q, 3, 0xb9a6eeffu, x + 52 * cosf(u), y + 31 * sinf(u), x + 52 * cosf(u + 0.08f), y + 31 * sinf(u + 0.08f)); } sp_oval(q, x, y, 17, 17, 0, SP_TE, 3); ink_oval(q, x, y, 27, 7, -0.3f, SP_INK, 6); ink_oval(q, x, y, 27, 7, -0.3f, SP_YE, 3);
    sp_oval(q, x, y - 31, 15, 15, 0, SP_CRM, 3); if (fabsf(b + TAU / 4) >= 0.45f) ink_word(q, SW_L, x, y - 30, 16, SP_INK, 0, AGM_CENTER); const float X = x + 52 * cosf(b), Z = y + 31 * sinf(b); sp_oval(q, X, Z, 13, 13, 0, SP_PK, 3); ink_bead(q, now, SH_PHASE, X, Z, 0, SP_INK); sp_name(q, SW_PHASE, FL_PHASE, x, 592); }
  { const int set = now->row[FL_SYNC] > 0.5f; const float x = 420, on = near(&s->sync, set ? 1 : 0, now, 0.12f), b = ink_beat(&s->beat, now), a = now->calm ? 0 : on * 0.5f * sinf(fmodf(b, 2) * TAU / 2); /* the metronome wakes up and keeps the song's time */
    PATH(q, x - 16, Y - 44, x + 16, Y - 44, x + 33, Y + 32, x - 33, Y + 32); sp_fill(q, on > 0.5f ? SP_YE : 0x7c69b4ffu, 3); PATH(q, x - 10, Y - 34, x + 10, Y - 34, x + 18, Y + 10, x - 18, Y + 10); sp_fill(q, SP_CRM, 2.4f); sheet_move(q, x, Y + 14); sheet_turn(q, a + (1 - on) * 0.3f); STROKE(q, SP_OR, 3.4f, 0, 0, 0, -60); sp_box(q, -8, -46, 16, 13, 3, SP_PK, 2.6f); q->m = was;
    for (int e = -1; e <= 1; e += 2) { const float X = x + (float)e * 11; if (on > 0.5f) ink_oval(q, X, Y + 20, 2.6f, 3.4f, 0, SP_INK, 0); else { ink_begin(q); ink_arc(q, X, Y + 19, 3.6f, 3.6f, 0.2f, TAU / 2 - 0.2f, 5); ink_line(q, 2.4f, SP_INK); } } sp_name(q, SW_SYNC, FL_SYNC, x, 592); agm_handle(to, SH_SYNC, 348, 490, 144, 144, FL_SYNC, -1)->flags = AGM_STEPS; }
  { const float x = 580, a = near(&s->over, now->row[FL_MODE] > 0.5f ? 1 : 0, now, 0.14f) * TAU / 2 + 0.10f * sinf(T * 1.2f); /* the cat floats the other way up */
    sheet_move(q, x, Y - 6 + 3 * sinf(T * 1.5f)); sheet_turn(q, a); sp_oval(q, 0, 0, 37, 35, 0, 0xbee8ffffu, 3); ink_begin(q); ink_to(q, -23, -4); ink_to(q, -21, -27); ink_to(q, -8, -18); ink_bend(q, -8, -18, 0, -20, 8, -18, 3); ink_to(q, 21, -27); ink_to(q, 23, -4); ink_bend(q, 23, -4, 22, 18, 0, 19, 6); ink_bend(q, 0, 19, -22, 18, -23, -4, 6); to->corners--; sp_fill(q, SP_OR, 3);
    for (int e = -1; e <= 1; e += 2) { const float X = (float)e * 10; if (T > 0 && fmodf(T, 4.3f) < 0.13f) LINE(q, 2.6f, SP_INK, X - 4, -2, X + 4, -2); else { ink_oval(q, X, -2, 3.6f, 4.8f, 0, SP_INK, 0); ink_oval(q, X - 1.2f, -4, 1.3f, 1.5f, 0, 0xffffffffu, 0); } } ink_begin(q); ink_to(q, -5, 7); ink_bend(q, -5, 7, -2.5f, 11, 0, 7, 4); ink_bend(q, 0, 7, 2.5f, 11, 5, 7, 4); ink_line(q, 2.4f, SP_INK);
    for (int i = -1; i <= 1; i++) LINE(q, 2.4f, SP_INK, (float)i * 5.4f, -18, (float)i * 4.2f, -11); ink_begin(q); ink_arc(q, 0, 0, 29, 29, -2.6f, -1.9f, 6); ink_line(q, 4, 0xffffffd9u); q->m = was; sp_name(q, SW_INVERT, FL_MODE, x, 592); agm_handle(to, SH_INVERT, 508, 490, 144, 144, FL_MODE, -1)->flags = AGM_STEPS; }
  { const float x = 740; static const uint32_t C[5] = { SP_PK, SP_OR, SP_YE, SP_MINT, SP_SKY }; static const float H[5] = { 30, 46, 62, 50, 34 }; /* crystals under that pitch keep their own plain colour */
    for (int i = 0; i < 5; i++) { const float u = x - 46 + (float)i * 23, h = H[i]; PATH(q, u - 10, Y + 30, u - 10, Y + 30 - h * 0.72f, u, Y + 30 - h, u + 10, Y + 30 - h * 0.72f, u + 10, Y + 30); sp_fill(q, blend(C[i], 0x8c86a6ffu, low * 5 - (float)i), 2.8f); LINE(q, 2.6f, 0xffffff8cu, u - 4, Y + 24, u - 4, Y + 33 - h * 0.72f); } ink_bead(q, now, SH_LOW, x - 46 + 92 * low, Y + 18, 0, SP_INK); sp_name(q, SW_LOW, FL_LOW, x, 592); }
  { const float x = 900; /* a loudspeaker with a bigger and bigger voice */
    sheet_move(q, x - 22, Y - 4); sheet_turn(q, -0.12f); sp_box(q, -20, -13, 18, 26, 5, SP_TE, 3); PATH(q, -3, -12, 26, -30, 26, 30, -3, 12); sp_fill(q, SP_YE, 3); sp_oval(q, 26, 0, 7, 30, 0, SP_OR, 3); ink_bead(q, now, SH_LEVEL, 10, 0, 0, SP_INK); q->m = was;
    for (int i = 0; i < 4; i++) { const float w = in1(level * 4 - (float)i + 0.1f), r = 20 + (float)i * 11 + 1.6f * sinf(T * 5 - (float)i); if (w <= 0) continue; q->seen = w; ink_begin(q); ink_arc(q, x + 2, Y - 7, r, r, -0.62f, 0.50f, 8); sp_line(q, SP_CRM, 4, 3.4f); q->seen = 1; } sp_name(q, SW_LEVEL, FL_LEVEL, x, 592); }
  { static const short B[8][6] = { { SH_RATE, 56, 62, 142, 172, FL_RATE }, { SH_FEEDBACK, 46, 288, 160, 132, FL_FEEDBACK }, { SH_WIDTH, 794, 72, 160, 154, FL_WIDTH }, { SH_MIX, 804, 262, 142, 166, FL_MIX }, { SH_THROUGH, 28, 484, 144, 150, FL_THROUGH }, { SH_PHASE, 188, 484, 144, 150, FL_PHASE }, { SH_LOW, 668, 484, 144, 150, FL_LOW }, { SH_LEVEL, 828, 484, 144, 150, FL_LEVEL } }; for (int i = 0; i < 8; i++) agm_handle(to, B[i][0], B[i][1], B[i][2], B[i][3], B[i][4], B[i][5], -1); }
}
#endif
