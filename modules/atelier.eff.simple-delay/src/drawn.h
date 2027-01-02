/* drawn.h - the Simple Delay's face, drawn by the module (agm.h, "A face the module draws itself").
 *
 * Echo cats. The neon cat on the right leaps to what is played now, and the ground it stands on is what was played, rolling back over two
 * seconds and a half with a scale under it. As far back as the echo is late runs the same cat, leaping what was played then, and behind
 * it the next, fainter each time. Left is the upper lane and right the lower. A collar tag over each lane is dragged back along the scale
 * for the length; a ball of yarn is what comes round again, a bowl how loud the echoes are. Below: two collars (Link), a game of
 * ping-pong, a fish bone that ends where the tones are cut (Low cut, Tone), a mouse that goes into its hole while you play (Step back)
 * and a watch (Sync). What it hears is in src/seen.h.
 * SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky). */
#ifndef DL_DRAWN_H
#define DL_DRAWN_H
#include "ink.h"

enum { CT_SKY, CT_CAT };                                                             /* CT_CAT, and after it the right lane's: a run of 24 steps, 6 in a row */
enum { CW_LENGTH_L, CW_LENGTH_R, CW_FEEDBACK, CW_WET, CW_LINK, CW_CROSS, CW_CUT, CW_TONE, CW_DUCK, CW_SYNC, CW_NOW };
enum { CH_LENGTH, CH_FEEDBACK = 2, CH_WET = 4, CH_LINK = 6, CH_CROSS, CH_CUT, CH_TONE, CH_DUCK, CH_SYNC };
#define CT_PINK 0xff5fa8ffu
#define CT_BLUE 0x3fe0ffffu
#define CT_VIO 0xb69bffffu
#define CT_YEL 0xffd45effu
#define CT_CRM 0xfff2dcffu
#define CT_IN 0x100d2cffu
#define CT_PX 340.0f                                                                 /* this far back a second */
#define CT_X 806.0f                                                                  /* where now is */
#define CT_KEPT 300                                                                  /* hundredths of a second of what was played */
static const float CT_Y[2] = { 238, 446 };
static const uint32_t CT_C[2] = { CT_PINK, CT_BLUE };
static const ink_row CT_ROW[DL_ROWS] = { { 0, 2000, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { 0, 2000, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 1 }, { 0, 1, 0, 1 }, { 500, 15000, 1, 0 }, { 20, 1000, 1, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { -24, 12, 0, 0 } };
typedef struct { int n; float t, run, beat, acc, late[2], again[2], wet[2], cross, back, link, cut, tone, duck, in[2]; float was[2][CT_KEPT]; } ct_seen;

static float ct_was(const ct_seen *s, int c, float ago) {
  const float d = ago * 100; if (d <= 0) return s->in[c]; if (d >= CT_KEPT - 2) return 0;
  const int i = (int)d; const float a = s->was[c][(s->n - i + CT_KEPT) % CT_KEPT], b = s->was[c][(s->n - i - 1 + CT_KEPT) % CT_KEPT]; return a + (b - a) * (d - (float)i);
}
static void ct_neon(ink *q, uint32_t c, float w, float glow, uint32_t flags) {
  if (glow > 0) { ink_line(q, w + glow, faint(c, 0.16f))->flags |= flags; ink_line(q, w + glow * 0.42f, faint(c, 0.28f))->flags |= flags; }
  ink_line(q, w, c)->flags |= flags;
}
#define NEON(q, c, w, glow, ...) do { const float P_[] = { __VA_ARGS__ }; ink_begin(q); for (int i_ = 0; i_ < (int)(sizeof P_ / 8); i_++) ink_to(q, P_[2 * i_], P_[2 * i_ + 1]); ct_neon(q, c, w, glow, 0); } while (0)
static void ct_ring(ink *q, float x, float y, float r, uint32_t fill, uint32_t c, float w, float glow) { if (fill) ink_oval(q, x, y, r, r, 0, fill, 0); if (glow > 0) { ink_oval(q, x, y, r, r, 0, faint(c, 0.16f), w + glow); ink_oval(q, x, y, r, r, 0, faint(c, 0.28f), w + glow * 0.42f); } ink_oval(q, x, y, r, r, 0, c, w); }
static void ct_name(ink *q, int word, int row, float x, float y, uint32_t c) { ink_word(q, word, x, y, 16, c, CT_IN, AGM_CENTER); ink_value(q, row, x, y + 20, 18, CT_CRM, CT_IN, AGM_CENTER); }
static void ct_cat(ink *q, int c, float x, float y, float step, float z, float seen) {
  const int f = (((int)floorf(step * 24 + 0.5f)) % 24 + 24) % 24; agm_draw *d = agm_picture(q->to, CT_CAT + c, x - 115 * z, y - 127 * z, 230 * z, 170 * z, seen);
  d->p[0] = (float)(f % 6) / 6; d->p[1] = (float)(f / 6) / 4; d->p[2] = d->p[0] + 1 / 6.0f; d->p[3] = d->p[1] + 0.25f;
}

/* the town they run through: two rows of roofs behind each lane, all of a row in one line of many strokes */
static void ct_town(ink *q, const ct_seen *s) {
  for (int c = 0; c < 2; c++) for (int far = 0; far < 2; far++) {
    const float z = far ? 1 : 0.62f, off = fmodf(s->run / 1.5f * (far ? 38 : 16), 960), y = CT_Y[c] + 17; const int sd = far ? 9 : 5; ink_begin(q);
#define GO(a, b, c, d) (ink_to(q, a, b), ink_to(q, c, d))
    for (int k = 0; k < 24; k++) {
      const int i = k % 12, t = i * sd % 4; const float x = 80 * (float)k - off, w = 80, h = (float)(26 + i * sd * 7 % 5 * 13) * z, u = y - h, e = x + w - 8; if (x > 1010 || x < -90) continue;
      GO(x, y, x, u);
      if (t == 0) { GO(x, u, x + w / 2, u - 16 * z); GO(x + w / 2, u - 16 * z, e, u); GO(e, u, e, y); }
      else if (t == 1) { GO(x, u, x + 18, u); GO(x + 18, u, x + 18, u - 14 * z); GO(x + 18, u - 14 * z, x + 30, u - 14 * z); GO(x + 30, u - 14 * z, x + 30, u); GO(x + 30, u, e, u); GO(e, u, e, y); }
      else if (t == 2) { GO(x, u, e, u); GO(x + w - 26, u, x + w - 26, u - 26 * z); GO(x + w - 34, u - 20 * z, x + w - 18, u - 20 * z); GO(e, u, e, y); }
      else { GO(x, u, e, u - 10 * z); GO(e, u - 10 * z, e, y); }
      if (far && h > 30) for (int v = 18; v <= 42; v += 24) { const float a = x + (float)v; GO(a, u + 12, a + 9, u + 12); GO(a + 9, u + 12, a + 9, u + 23); GO(a + 9, u + 23, a, u + 23); GO(a, u + 23, a, u + 12); }
    }
#undef GO
    ink_line(q, 1.4f, faint(CT_VIO, far ? 0.27f : 0.20f))->flags |= AGM_PAIRS;
  }
}

static void ct_low(ink *q, ct_seen *s, const agm_look *now) {
  const float Y = 560, T = s->t; agm_list *to = q->to; const ink_sheet was = q->m;
  { const float x = 78; /* Link: two collars, ringed together or apart */
    for (int e = -1; e <= 1; e += 2) { const float E = (float)e; ct_ring(q, x + E * s->link, Y, 17, 0, CT_C[e > 0], 3, 9); ct_ring(q, x + E * (s->link + 17), Y + 2 + 1.5f * sinf(T * 3 + E), 3.4f, 0, CT_CRM, 1.8f, 3); }
    if (now->row[DL_LINK] > 0.5f) { ink_begin(q); ink_arc(q, x - s->link, Y, 17, 17, -0.9f, 0.1f, 6); ink_line(q, 3, CT_PINK); }
    ct_name(q, CW_LINK, DL_LINK, x, 602, CT_VIO); agm_handle(to, CH_LINK, 24, 520, 108, 112, DL_LINK, -1)->flags = AGM_STEPS; }
  { const float x = 232, p = s->cross, ph = now->playing ? s->beat : T, tr = 1 - fabsf(fmodf(ph, 2) - 1), w = 16 + 44 * p, bx = x + w * (2 * tr - 1), by = Y + 8 - 34 * fabsf(sinf(ph * TAU / 2)) * (0.35f + 0.65f * p); /* Ping-pong: the ball crosses as far as the echoes do */
    for (int e = -1; e <= 1; e += 2) { const float E = (float)e, d = bx - (x + E * w), hit = expf(-d * d / 50); sheet_move(q, x + E * (w + 15), Y + 2); sheet_turn(q, E * (0.34f - 0.3f * hit)); ink_begin(q); ink_arc(q, 0, -6, 10, 15, 0, TAU * 15 / 16, 15); ink_fill(q, CT_IN); ct_neon(q, CT_C[e > 0], 2.4f, 8, AGM_CLOSED); NEON(q, CT_C[e > 0], 3.4f, 5, 0, 9, 0, 23); if (e > 0) ink_bead(q, now, CH_CROSS, 0, -5, 0, CT_IN); q->m = was; }
    NEON(q, CT_VIO, 1.6f, 0, x - 9, Y + 25, x + 9, Y + 25); NEON(q, CT_VIO, 1.6f, 3, x, Y + 25, x, Y + 8); ct_ring(q, bx, by, 5.4f, CT_YEL, CT_YEL, 1.6f, 9); ct_name(q, CW_CROSS, DL_CROSS, x, 602, CT_YEL); agm_handle(to, CH_CROSS, 150, 520, 164, 112, DL_CROSS, -1); }
  { const float x0 = 370, x1 = 660, a = s->cut, b = s->tone; /* Low cut and Tone: a fish bone from the lowest tone to the highest. What is cut off is gone */
#define SWIM(x) (Y + 3.2f * sinf(T * 4 - (x) * 0.03f))
    { agm_draw *d = LINE(q, 1.4f, faint(CT_VIO, 0.5f), x0, Y, x1, Y); d->p[0] = 2; d->p[1] = 7; }
    ink_begin(q); ink_to(q, a, SWIM(a)); for (float x = a + 12; x <= b - 12; x += 12) ink_to(q, x, SWIM(x)); ink_to(q, b - 10, SWIM(b - 10)); ct_neon(q, CT_CRM, 2.2f, 6, 0);
    for (int pass = 0; pass < 2; pass++) { ink_begin(q); for (int k = 0; k < 17; k++) { const float x = x0 + 12 + (float)k * (x1 - x0 - 20) / 17; const int on = x > a + 6 && x < b - 20; if (on != pass) continue; const float h = on ? 9 + 13 * sinf(TAU / 2 * in1((x - a) / (b - a + 1))) : 2, y = SWIM(x); ink_to(q, x - 4, y - h); ink_to(q, x, y); ink_to(q, x, y); ink_to(q, x - 4, y + h); } if (to->corners > q->first) ct_neon(q, faint(CT_CRM, pass ? 1 : 0.3f), 2, pass ? 5 : 0, AGM_PAIRS); }
    { const float y = SWIM(a), v = SWIM(a - 20) - Y, m = SWIM(a - 16); ink_begin(q); ink_to(q, a, y); ink_to(q, a - 20, Y - 16 + v * 2); ink_to(q, a - 13, m); ink_to(q, a - 20, Y + 16 + v * 2); ct_neon(q, CT_PINK, 2.4f, 8, AGM_CLOSED); ink_bead(q, now, CH_CUT, a, y, 0, CT_IN); }
    { const float u = SWIM(b); ink_begin(q); ink_to(q, b - 15, u - 19); ink_bend(q, b - 15, u - 19, b + 16, u - 16, b + 25, u + 1, 7); ink_bend(q, b + 25, u + 1, b + 14, u + 16, b - 15, u + 19, 7); ink_bend(q, b - 15, u + 19, b - 7, u, b - 15, u - 19, 5); ink_fill(q, CT_IN); ct_neon(q, CT_BLUE, 2.4f, 8, AGM_CLOSED); LINE(q, 2, CT_CRM, b + 8, u - 9, b + 14, u - 3); LINE(q, 2, CT_CRM, b + 14, u - 9, b + 8, u - 3); ink_bead(q, now, CH_TONE, b - 4, u, 0, CT_IN); }
#undef SWIM
    ct_name(q, CW_CUT, DL_CUT, 416, 602, CT_PINK); ct_name(q, CW_TONE, DL_TONE, 624, 602, CT_BLUE); agm_handle(to, CH_CUT, 330, 520, 170, 112, DL_CUT, -1); agm_handle(to, CH_TONE, 520, 520, 166, 112, DL_TONE, -1); }
  { const float x = 778, p = s->duck, hx = x - 14 + 30 * p - 65 * (1 - s->back), my = Y + 13 + 0.8f * sinf(T * 9), see = 0.45f + 0.55f * in1(p * 3 + 0.2f); /* Step back: the mouse goes in while you play */
    ink_begin(q); ink_to(q, x - 46, Y + 26); ink_arc(q, x - 22, Y - 2, 24, 24, TAU / 2, TAU, 14); ink_to(q, x + 2, Y + 26); ink_fill(q, 0x070616ffu); ct_neon(q, CT_VIO, 2.4f, 8, AGM_CLOSED);
    ink_begin(q); ink_to(q, x - 45, Y - 40); ink_to(q, x + 95, Y - 40); ink_to(q, x + 95, Y + 30); ink_to(q, x - 45, Y + 30); agm_window(to, q->first); q->seen = see;
    ink_begin(q); ink_to(q, hx - 26, my + 10); ink_bend(q, hx - 26, my + 10, hx - 50, my + 14, hx - 62, my + 2, 6); ct_neon(q, CT_YEL, 2, 4, 0);
    ink_begin(q); ink_to(q, hx + 34, my + 6); ink_bend(q, hx + 34, my + 6, hx + 22, my - 10, hx + 6, my - 10, 5); ink_bend(q, hx + 6, my - 10, hx - 24, my - 14, hx - 28, my + 12, 7); ink_to(q, hx + 22, my + 12); ink_bend(q, hx + 22, my + 12, hx + 32, my + 12, hx + 34, my + 6, 3); ink_fill(q, CT_IN); ct_neon(q, CT_YEL, 2.2f, 7, AGM_CLOSED);
    ct_ring(q, hx + 4, my - 13, 8, CT_IN, CT_YEL, 2, 5); ct_ring(q, hx + 13, my - 13, 7, CT_IN, CT_YEL, 2, 5); ink_oval(q, hx + 20, my - 1, 1.9f, 1.9f, 0, CT_CRM, 0); ink_oval(q, hx + 34, my + 6, 2.2f, 2.2f, 0, CT_PINK, 0); LINE(q, 1.1f, CT_CRM, hx + 28, my + 7, hx + 17, my + 4); LINE(q, 1.1f, CT_CRM, hx + 28, my + 8, hx + 17, my + 10);
    q->seen = 1; ink_bead(q, now, CH_DUCK, hx - 10, my + 2, 0, CT_IN); agm_back(to); NEON(q, CT_VIO, 1.8f, 4, x + 4, Y + 26, x + 52, Y + 26); ct_name(q, CW_DUCK, DL_DUCK, x, 602, CT_YEL); agm_handle(to, CH_DUCK, 712, 520, 132, 112, DL_DUCK, -1); }
  { const float x = 922; const int on = now->row[DL_SYNC] > 0.5f; const float f = in1((s->beat - floorf(s->beat)) * 5), a = on ? (now->playing ? fmodf(floorf(s->beat), 4) + f * f * (3 - 2 * f) : 0) * TAU / 4 : T * 0.9f; const uint32_t c = on ? CT_BLUE : CT_VIO; /* Sync: a watch that keeps the song's time, or its own */
    ct_ring(q, x, Y + 3, 23, CT_IN, c, 2.6f, on ? 10 : 4); ct_ring(q, x, Y - 25, 5, 0, c, 2.2f, 4); for (int k = 0; k < 4; k++) { const float b = (float)k * TAU / 4, r = on ? 12 : 15; LINE(q, on ? 2.4f : 1.4f, CT_CRM, x + 18 * sinf(b), Y + 3 - 18 * cosf(b), x + r * sinf(b), Y + 3 - r * cosf(b)); }
    NEON(q, on ? CT_YEL : CT_VIO, 2.6f, on ? 5 : 0, x, Y + 3, x + 14 * sinf(a), Y + 3 - 14 * cosf(a)); ct_name(q, CW_SYNC, DL_SYNC, x, 602, CT_VIO); agm_handle(to, CH_SYNC, 864, 520, 116, 112, DL_SYNC, -1)->flags = AGM_STEPS; }
}

static void ct_draw(void *keep, const agm_look *now, agm_list *to) {
  ct_seen *s = (ct_seen *)keep; ink pen = ink_on(to), *q = &pen; const float dt = now->step, *view = now->view; const agm_finger *f; const int link = now->row[DL_LINK] > 0.5f; const ink_sheet flat = q->m;
#define HOLD(handle, which, row, right, up) ink_hold(now, to, CT_ROW, handle, which, row, right, up)
  const int row[3][2] = { { DL_LEN_L, link ? DL_LEN_L : DL_LEN_R }, { DL_FB_L, link ? DL_FB_L : DL_FB_R }, { DL_WET_L, link ? DL_WET_L : DL_WET_R } };
  for (int c = 0; c < 2; c++) {
    if ((f = agm_held(now, CH_LENGTH + c))) agm_set(to, row[0][c], maxf(0, minf(2000, f->was[0] - (f->x - f->x0) / CT_PX * 1000)));
    near(&s->again[c], HOLD(CH_FEEDBACK + c, 0, row[1][c], 200, 200), now, 0.05f); near(&s->wet[c], HOLD(CH_WET + c, 0, row[2][c], 570, 170), now, 0.05f);
    near(&s->late[c], view[DL_SEEN_LATE + c] > 0 ? view[DL_SEEN_LATE + c] * 2.4f : now->row[row[0][c]] / 1000, now, 0.045f);
    const float p = in1((view[DL_SEEN_IN + c] * 60 - 26) / 27), v = powf(p, 1.3f); near(&s->in[c], v, now, v > s->in[c] ? 0.022f : 0.10f);
  }
  const float tone = HOLD(CH_TONE, 0, DL_TONE, 290 * logf(30) / logf(750), 0), cut = HOLD(CH_CUT, 0, DL_CUT, 290 * logf(50) / logf(750), 0);
  near(&s->cross, HOLD(CH_CROSS, 0, DL_CROSS, 220, 0), now, 0.05f); near(&s->duck, HOLD(CH_DUCK, 0, DL_DUCK, 200, 0), now, 0.05f); near(&s->link, link ? 10 : 23, now, 0.07f);
#undef HOLD
  near(&s->cut, 370 + 290 * logf(row_of(&CT_ROW[DL_CUT], cut) / 20) / logf(750), now, 0.05f); near(&s->tone, 370 + 290 * logf(row_of(&CT_ROW[DL_TONE], tone) / 20) / logf(750), now, 0.05f); near(&s->back, 1 / (1 + s->duck * 3.2f * maxf(s->in[0], s->in[1])), now, 0.05f);
  ink_beat(&s->beat, now); if (!now->calm) { s->t = fmodf(s->t + dt, 100 * TAU); s->run = fmodf(s->run + dt * (now->playing ? 1.5f : 0.8f), 1440); }
  s->acc = minf(s->acc + dt, 0.3f); while (s->acc >= 0.01f) { s->acc -= 0.01f; s->n = (s->n + 1) % CT_KEPT; for (int c = 0; c < 2; c++) s->was[c][s->n] = s->in[c]; }
  const float T = s->t, c0 = s->cross;

  agm_picture(to, CT_SKY, 0, 0, 1000, 640, 1); q->seen = 0.8f; ct_ring(q, 232, 92, 46, faint(CT_YEL, 0.12f), CT_YEL, 2, 10); q->seen = 0.5f; ct_ring(q, 216, 80, 9, 0, CT_YEL, 1.4f, 0); ct_ring(q, 248, 102, 6, 0, CT_YEL, 1.4f, 0); ct_ring(q, 240, 72, 4, 0, CT_YEL, 1.4f, 0); q->seen = 1; ct_town(q, s);
  /* the beats go by behind: a line for each, and where a bar begins a brighter one */
  if (now->playing && now->tempo > 1) for (float b = floorf(s->beat); b > s->beat - 40; b -= 1) { const float x = CT_X - (s->beat - b) * 60 / now->tempo * CT_PX; const int bar = fmodf(b, 4) == 0; if (x < 20) break; LINE(q, bar ? 2 : 1.4f, faint(CT_VIO, bar ? 0.42f : 0.16f), x, 74, x, 486); }
  /* how long ago: the scale both lanes share */
  ink_begin(q); ink_to(q, CT_X - 2 * CT_PX, 498); ink_to(q, CT_X, 498); for (int k = 0; k <= 20; k++) { const float x = CT_X - (float)k * 0.1f * CT_PX; ink_to(q, x, 498); ink_to(q, x, k % 5 ? 493 : 487); } ink_line(q, 1.6f, faint(CT_VIO, 0.6f))->flags |= AGM_PAIRS;
  for (int k = 0; k < 5; k++) ink_word(q, CW_NOW + k, CT_X - 0.5f * (float)k * CT_PX, 511, 16, 0xb7a9eeffu, CT_IN, AGM_CENTER);
  for (int c = 0; c < 2; c++) { /* the ground is what was played, rolling back */
    ink_begin(q); for (int x = 0; x <= 1000; x += 10) { const float X = (float)x, e = in1((X - CT_X) / 90); ink_to(q, X, CT_Y[c] + 18 - 30 * (X > CT_X ? s->in[c] * (1 - e * e * (3 - 2 * e)) : ct_was(s, c, (CT_X - X) / CT_PX)) * in1((X - 20) / 70)); }
    const int first = q->first, n = to->corners - first; ink_to(q, 1000, CT_Y[c] + 48); ink_to(q, 0, CT_Y[c] + 48); ink_run(q, faint(CT_C[c], 0.26f), 0, CT_Y[c] - 16, 0x14103600u, 0, CT_Y[c] + 46);
    for (int k = 0; k < 3; k++) agm_line(to, first, k == 0 ? 10.4f : k == 1 ? 5.8f : 2.4f, faint(CT_C[c], k == 0 ? 0.16f : k == 1 ? 0.28f : 1))->j = n;
  }
  /* the echoes, the last one first. How much of left and right is in each: Wet, then Feedback and the way across once more each time */
  float G[9][2][2], W[2][2] = { { 1 - c0 + 0.7071f * c0, 0.7071f * c0 }, { 0, 1 - c0 } }, px[10][2]; int there[10] = { 0 };
  for (int n = 0; n < 9; n++) {
    if (n) { float B[2][2]; for (int c = 0; c < 2; c++) for (int i = 0; i < 2; i++) B[c][i] = W[c][i] * s->again[c]; for (int c = 0; c < 2; c++) for (int i = 0; i < 2; i++) W[c][i] = B[c][i] + c0 * (B[1 - c][i] - B[c][i]); }
    for (int c = 0; c < 2; c++) for (int i = 0; i < 2; i++) G[n][c][i] = W[c][i];
  }
  for (int n = 9; n >= 1; n--) for (int c = 0; c < 2; c++) {
    const float each = c0 > 0.5f ? (s->late[0] + s->late[1]) / 2 : s->late[c], t = (float)n * each, x = CT_X - t * CT_PX, *w = G[n - 1][c]; if (x < -90) continue;
    const float lv = in1((20 * log10f(minf(1, w[0] + w[1]) * s->wet[c] + 1e-5f) + 40) / 35); if (lv < 0.03f) continue;
    const float e = in1((w[0] * ct_was(s, 0, t) + w[1] * ct_was(s, 1, t)) / (w[0] + w[1] + 1e-6f)), hop = e * (20 + 58 * lv) * s->back, seen = in1((x - 70) / 60) * powf(lv, 0.6f) * (0.72f + 0.28f * e * s->back);
    if (c == (n % 2 ? 0 : 1)) { there[n] = 1; px[n][0] = x; px[n][1] = CT_Y[c] - hop; }
    if (seen > 0.02f) ct_cat(q, c, x, CT_Y[c] + 18 - hop, s->run - t * 1.5f, 0.60f + 0.34f * lv, seen);
  }
  if (c0 > 0.04f) { /* ping-pong: the way from one lane to the other */
    float x = CT_X, y = CT_Y[0] - 20; ink_begin(q); ink_to(q, x, y); for (int n = 1; n < 10; n++) if (there[n]) { const float X = px[n][0], Y = CT_Y[n % 2 ? 0 : 1] - 22; ink_bend(q, x, y, (x + X) / 2 + 18, (y + Y) / 2, X, Y, 6); x = X; y = Y; }
    if (to->corners > q->first + 1) { agm_draw *d = ink_line(q, 2.2f, faint(CT_YEL, 0.75f * c0)); d->p[0] = 3; d->p[1] = 9; } }
  for (int c = 0; c < 2; c++) ct_cat(q, c, CT_X, CT_Y[c] + 18 - 78 * s->in[c], s->run, 1, 1);
  for (int c = 0; c < 2; c++) { /* Length: from the cat to its first echo. A collar tag to hold it by */
    const uint32_t C = CT_C[c]; const float x = minf(CT_X - 4, maxf(70, CT_X - s->late[c] * CT_PX)), y = CT_Y[c] - 152;
    NEON(q, C, 2.4f, 6, x, y - 9, x, y + 9); NEON(q, C, 2.4f, 6, CT_X, y - 9, CT_X, y + 9); NEON(q, C, 1.6f, 4, x, y, CT_X, y); if (CT_X - x > 50) { NEON(q, C, 1.8f, 0, x + 9, y - 5, x, y, x + 9, y + 5); NEON(q, C, 1.8f, 0, CT_X - 9, y - 5, CT_X, y, CT_X - 9, y + 5); }
    sheet_move(q, x, y); sheet_turn(q, 0.1f * sinf(T * 2 + (float)c)); ct_ring(q, 0, 22, 15, 0x141036ffu, C, 2.4f, 8); ct_ring(q, 0, 4, 4, 0, C, 2, 4); ink_bead(q, now, CH_LENGTH + c, 0, 22, 0, CT_IN); q->m = flat;
    const int in = CT_X - x > 210; const float lx = in ? (x + CT_X) / 2 : maxf(124, x - 98), ly = y - (in ? 15 : -10); ink_word(q, CW_LENGTH_L + c, lx - 4, ly, 16, C, CT_IN, AGM_RIGHT); ink_value(q, row[0][c], lx + 6, ly, 19, CT_CRM, CT_IN, 0);
    agm_handle(to, CH_LENGTH + c, x - 42, CT_Y[c] - 170, 84, 150, row[0][c], -1); }
  for (int c = 0; c < 2; c++) { /* Feedback: a ball of yarn, the more goes round again the bigger */
    const uint32_t C = CT_C[c]; const float p = s->again[c], r = 15 + 21 * p, x = 54, y = CT_Y[c] + 18 - r; ct_ring(q, x, y, r, CT_IN, C, 2.4f, 8); sheet_move(q, x, y); sheet_turn(q, -s->run * (1.2f + 2 * p) * 1.2f);
    for (int a = 0; a < 3; a++) { sheet_turn(q, a ? 2.1f : 0); for (int k = 0; k < 2 + (int)(4 * p + 0.5f); k++) { /* the threads, as far as they lie on the ball */ const float R = r * (0.55f + (float)k * 0.27f), d = 1.15f * r, cs = (R * R + d * d - r * r) / (2 * R * d), reach = cs >= 1 ? 0 : acosf(maxf(-1, cs)); if (reach < 0.05f) continue; ink_begin(q); ink_arc(q, -d, 0, R, R, -reach, reach, 8); ink_line(q, 1.6f, C); } }
    q->m = flat; NEON(q, C, 2, 3, x + r * 0.4f, y + r * 0.9f, x + r + 16, CT_Y[c] + 18); ink_bead(q, now, CH_FEEDBACK + c, x, y, 0, CT_IN); ct_name(q, CW_FEEDBACK, row[1][c], 62, CT_Y[c] + 34, C); agm_handle(to, CH_FEEDBACK + c, 8, CT_Y[c] - 46, 104, 106, row[1][c], -1); }
  for (int c = 0; c < 2; c++) { /* Wet: a bowl of water, as full as the echoes are loud */
    const uint32_t C = CT_C[c]; const float x = 938, y = CT_Y[c] - 2, w = (1 + 4 * ct_was(s, c, s->late[c]) * s->back), ly = y + 16 - 36 * s->wet[c];
    ink_begin(q); ink_to(q, x - 38, y - 24); ink_to(q, x + 38, y - 24); ink_bend(q, x + 38, y - 24, x + 32, y + 18, x + 16, y + 18, 7); ink_to(q, x - 16, y + 18); ink_bend(q, x - 16, y + 18, x - 32, y + 18, x - 38, y - 24, 7); const int bowl = q->first, n = to->corners - bowl; ink_fill(q, CT_IN);
    agm_window(to, bowl)->j = n; ink_begin(q); for (int u = -44; u <= 44; u += 4) ink_to(q, x + (float)u, ly + w * sinf((float)u * 0.15f - T * 7)); const int top = q->first, m = to->corners - top; ink_to(q, x + 44, y + 30); ink_to(q, x - 44, y + 30); ink_fill(q, faint(C, 0.34f)); agm_line(to, top, 3.5f, faint(CT_CRM, 0.28f))->j = m; agm_line(to, top, 1.8f, CT_CRM)->j = m; agm_back(to);
    for (int k = 0; k < 3; k++) { agm_draw *d = agm_line(to, bowl, k == 0 ? 10.4f : k == 1 ? 5.8f : 2.4f, faint(C, k == 0 ? 0.16f : k == 1 ? 0.28f : 1)); d->j = n; d->flags |= AGM_CLOSED; }
    ink_bead(q, now, CH_WET + c, x, y - 2, 0, CT_IN); ct_name(q, CW_WET, row[2][c], x, CT_Y[c] + 34, C); agm_handle(to, CH_WET + c, 886, CT_Y[c] - 40, 104, 102, row[2][c], -1); }
  ct_low(q, s, now);
}
#endif
