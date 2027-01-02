/* drawn.h - the EQ's face, drawn by the module (agm.h, "A face the module draws itself").
 *
 * An organ with five small ghosts on its thirty-two pipes, from low tones to high. Every ghost is a band: where it sits is its pitch, and the
 * pipes rise or sink under it as far as its gain. The light in a pipe is how loud that pitch is in what comes out, and a pipe that is
 * nearly full lets off steam. Under the pipes lies how far each ghost reaches, and its fan is opened or closed for that.
 * view 0..63 is the curve of the whole, 64..95 how loud each pipe is (src/face.h).
 * SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky). */
#ifndef EQ_DRAWN_H
#define EQ_DRAWN_H
#include "ink.h"

enum { GO_HALL };
enum { GW_REACH, GW_OCT, GW_UP, GW_ZERO, GW_DOWN, GW_50 };
enum { GH_GHOST = 0, GH_FAN = 5 };
#define GO_INK 0x3a2358ffu
#define GO_CRM 0xfff6dfffu
#define GO_PIPES 32
#define GO_BY 452.0f
#define GO_PUFFS 46
static const uint32_t GO_C[5][2] = { { 0xff8fa3ffu, 0xe0567affu }, { 0xffc76bffu, 0xee9440ffu }, { 0x9be88fffu, 0x4db877ffu }, { 0x7fd3ffffu, 0x4598deffu }, { 0xcda8ffffu, 0x9069ddffu } };
static const ink_row GO_ROW[EQ_ROWS] = { { 20, 15000, 1, 0 }, { -24, 24, 0, 0 }, { 0.1, 10, 1, 0 }, { 20, 15000, 1, 0 }, { -24, 24, 0, 0 }, { 0.1, 10, 1, 0 }, { 20, 15000, 1, 0 }, { -24, 24, 0, 0 }, { 0.1, 10, 1, 0 }, { 20, 15000, 1, 0 }, { -24, 24, 0, 0 }, { 0.1, 10, 1, 0 }, { 20, 15000, 1, 0 }, { -24, 24, 0, 0 }, { 0.1, 10, 1, 0 } };
typedef struct { float x, y, t, hue, w; } go_puff;
typedef struct { int woke, puffs; float t, all, curve[64], light[GO_PIPES], x[5], y[5], lift[5], mouth[5], reach[5]; go_puff puff[GO_PUFFS]; } go_seen;

static float go_x(float hz) { return 63 + logf(hz / 20) / logf(750) * 888.3f; }
static float go_top(const go_seen *s, float x) { const float k = maxf(0, minf(63, (x - 63) / 14.1f)); const int i = k < 62 ? (int)k : 62; return GO_BY - 50 - 300 * mixf(s->curve[i], s->curve[i + 1], k - (float)i); }
static float go_octaves(float Q) { return 2 / 0.693147f * asinhf(1 / (2 * Q)); }

static void go_ghost(ink *q, go_seen *s, const agm_look *now, int i) {
  const float T = s->t, I = (float)i, x = s->x[i], u = s->lift[i], z = 1.06f + 0.22f * u, y = s->y[i] - 2 + 2.4f * sinf(T * 2 + I * 1.3f), db = now->row[3 * i + 1]; const uint32_t c = GO_C[i][0], d = GO_C[i][1]; const ink_sheet was = q->m; const int held = agm_held(now, GH_GHOST + i) != 0;
  sheet_move(q, x, y); sheet_grow(q, z, z); sheet_turn(q, 0.05f * sinf(T * 1.4f + I) + (held && !now->calm ? 0.05f * sinf(T * 9) : 0)); const ink_sheet body = q->m;
  /* arms: up when it lifts, over its ears when it cuts */
  for (int e = -1; e <= 1; e += 2) { const float E = (float)e; sheet_move(q, E * 24, -24); sheet_turn(q, u >= 0 ? -E * (1.5f * u - 1.4f) : -E * 2.6f); ink_oval(q, 0, 9, 6.5f, 12, 0, c, 0); ink_oval(q, 0, 9, 6.5f, 12, 0, GO_INK, 2.8f); q->m = body; }
  ink_begin(q); ink_to(q, -27, 0); ink_curve(q, -27, 0, -29, -46, -16, -58, 0, -58, 10); ink_curve(q, 0, -58, 16, -58, 29, -46, 27, 0, 10); for (int j = 0; j < 4; j++) { const float a = 27 - (float)j * 13.5f; ink_bend(q, a, 0, a - 3.4f, 10 + 3 * sinf(T * 4 + (float)j + I), a - 6.75f, 2, 3); ink_bend(q, a - 6.75f, 2, a - 10, -4, a - 13.5f, 0, 3); }
  ink_cel(q, c, (d & 0xffffff00u) | 0x88, -6, -5, 3, GO_INK);
  const int hush = u < -0.02f, blink = !now->calm && fmodf(T + I * 0.9f, 4.1f) < 0.12f;
  for (int e = -1; e <= 1; e += 2) { const float E = (float)e; if (hush || blink) { ink_begin(q); ink_arc(q, E * 10, -34, 4.4f, 4.4f, 0.2f, TAU / 2 - 0.2f, 6); ink_line(q, 2.6f, GO_INK); } else { ink_oval(q, E * 10, -34, 3.8f, 5, 0, GO_INK, 0); ink_oval(q, E * 10 - 1.2f, -36, 1.4f, 1.6f, 0, 0xffffffffu, 0); } ink_oval(q, E * 17, -25, 4.4f, 2.8f, 0, d, 0); }
  if (hush) LINE(q, 2.6f, GO_INK, -3.5f, -22, 3.5f, -22); else { const float m = s->mouth[i]; ink_oval(q, 0, -21, 3 + 3.4f * m, 2 + 6.4f * m, 0, 0x8e2f63ffu, 0); ink_oval(q, 0, -21, 3 + 3.4f * m, 2 + 6.4f * m, 0, GO_INK, 2.4f); }
  ink_bead(q, now, GH_GHOST + i, 0, -4, 0, GO_INK); q->m = was; (void)db; ink_value(q, 3 * i + 1, maxf(50, minf(950, x)), y - 74 * z, 19, GO_CRM, GO_INK, AGM_CENTER);
  agm_handle(q->to, GH_GHOST + i, x - 32, s->y[i] - 62, 64, 74, 3 * i, 3 * i + 1);
}
static void go_fan(ink *q, go_seen *s, const agm_look *now, int i) {
  const float T = s->t, I = (float)i, x = 104 + I * 198, o = s->reach[i], a = mixf(0.10f, 1.40f, in1(logf(o / 0.14f) / logf(6.7f / 0.14f))), h = agm_held(now, GH_FAN + i) ? 3 : 0; const ink_sheet was = q->m;
  sheet_move(q, x - 30, 600); sheet_turn(q, 0.03f * sinf(T * 1.3f + I) + (h > 0 && !now->calm ? 0.03f * sinf(T * 8) : 0)); const ink_sheet fan = q->m;
  for (int k = 9; k >= 0; k--) { sheet_turn(q, ((float)k / 9 * 2 - 1) * a); ink_begin(q); ink_to(q, -2.4f, 0); ink_to(q, -(5 + 8 * a), -64 - h); ink_bend(q, -(5 + 8 * a), -64 - h, 0, -76 - h, 5 + 8 * a, -64 - h, 4); ink_to(q, 2.4f, 0); ink_both(q, GO_C[i][k % 2 ? 0 : 1], 2.2f, GO_INK); ink_oval(q, 0, -56, 2.6f, 2.6f, 0, faint(GO_CRM, 0.75f), 0); q->m = fan; }
  ink_bead(q, now, GH_FAN + i, 0, 0, 0, GO_INK); q->m = was;
  ink_value(q, 3 * i, x + 88, 546, 18, GO_CRM, GO_INK, AGM_RIGHT); ink_word(q, GW_REACH, x + 86, 572, 16, 0xf3dcffffu, GO_INK, AGM_RIGHT); ink_number(q, o < 1 ? floorf(o * 100 + 0.5f) / 100 : floorf(o * 10 + 0.5f) / 10, AGM_AS_PLAIN, x + 54, 595, 18, GO_CRM, GO_INK, AGM_RIGHT); ink_word(q, GW_OCT, x + 86, 595, 17, GO_CRM, GO_INK, AGM_RIGHT);
  agm_handle(q->to, GH_FAN + i, x - 90, 496, 180, 134, 3 * i + 2, -1);
}

static void go_draw(void *keep, const agm_look *now, agm_list *to) {
  go_seen *s = (go_seen *)keep; ink pen = ink_on(to), *q = &pen; const float dt = now->step, *view = now->view; float hz[5], held = -1;
  for (int i = 0; i < 5; i++) { const float p = ink_hold(now, to, GO_ROW, GH_GHOST + i, 0, 3 * i, 888, 0), g = ink_hold(now, to, GO_ROW, GH_GHOST + i, 1, 3 * i + 1, 0, 300), r = ink_hold(now, to, GO_ROW, GH_FAN + i, 0, 3 * i + 2, -200, 0); hz[i] = row_of(&GO_ROW[3 * i], p); near(&s->lift[i], g * 2 - 1, now, 0.06f); near(&s->reach[i], go_octaves(row_of(&GO_ROW[3 * i + 2], r)), now, 0.05f); if (agm_held(now, GH_GHOST + i)) held = (float)i; }
  if (!now->calm) s->t = fmodf(s->t + dt, 100 * TAU); const float T = s->t; int heard = 0; for (int i = 0; i < 64; i++) if (view[i] > 0) heard = 1;
  /* (before anything is heard there is no curve yet: then it is flat) */
  for (int i = 0; i < 64; i++) near(&s->curve[i], heard ? view[i] : 0.5f, now, 0.05f);
  float all = 0; for (int k = 0; k < GO_PIPES; k++) { all += view[64 + k] / GO_PIPES; near(&s->light[k], view[64 + k], now, 0.05f); } near(&s->all, all, now, 0.15f);

  agm_picture(to, GO_HALL, 0, 0, 1000, 640, 1); static const uint32_t CLOTH[4] = { 0xc24e86ffu, 0xa83f78ffu, 0x8f3369ffu, 0x77295bffu };
  for (int e = -1; e <= 1; e += 2) for (int k = 3; k >= 0; k--) { /* curtains, breathing with the whole sound */
    const float E = (float)-e, x = e < 0 ? 0 : 1000, w = 40 + (float)k * 24 - 8 * s->all + 2 * sinf(T * 0.7f + (float)k), ex = x + E * (w * 0.72f + 4 * sinf(T * 0.8f + (float)k * 0.6f));
    ink_begin(q); ink_to(q, x, -6); ink_to(q, x + E * (w + 34), -6); ink_curve(q, x + E * (w + 34), -6, x + E * (w + 20), 170, x + E * w * 0.55f, 270, ex, 446, 14); ink_to(q, x, 446); ink_both(q, CLOTH[k], 2.6f, GO_INK); }
  ink_begin(q); ink_to(q, -5, -5); ink_to(q, 1005, -5); ink_to(q, 1000, 18); for (int k = 9; k >= 0; k--) { const float x = (float)k * 100; ink_bend(q, x + 100, 18, x + 50, 52 + 3 * sinf(T + (float)k), x, 18, 6); } ink_both(q, 0xe0679cffu, 3, GO_INK);
  for (int k = 0; k < 3; k++) { const float y = GO_BY - 50 - 300 * (0.75f - 0.25f * (float)k); agm_draw *d = LINE(q, 2.2f, faint(0xfff4dcffu, k == 1 ? 0.8f : 0.4f), 70, y, 930, y); d->p[0] = 2; d->p[1] = 12; ink_word(q, GW_UP + k, 994, y, 16, GO_CRM, GO_INK, AGM_RIGHT); }
  for (int k = 0; k < GO_PIPES; k++) {
    const float K = (float)k, x = 63 + K * 28.2f, h = 50 + 300 * s->curve[2 * k], li = s->light[k] * 346, lh = maxf(0, minf(h - 9, li * h / (50 + 300 * (heard ? view[2 * k] : 0.5f)))), y = GO_BY - h, top = GO_BY - lh, H = 348 + K * 9.4f; const uint32_t lit = hsl(H, 86, 66, 1);
    ink_begin(q); ink_to(q, x - 11, GO_BY); ink_to(q, x - 11, y + 9); ink_bend(q, x - 11, y + 9, x - 11, y, x, y, 4); ink_bend(q, x, y, x + 11, y, x + 11, y + 9, 4); ink_to(q, x + 11, GO_BY); const int p = q->first, n = to->corners - p; ink_fill(q, hsl(H, 45, 30, 0.72f));
    if (lh > 2) { ink_begin(q); ink_to(q, x - 11, GO_BY); ink_to(q, x - 11, minf(GO_BY, top + 1.5f * sinf(T * 5 + K))); ink_bend(q, x - 11, minf(GO_BY, top + 1.5f * sinf(T * 5 + K)), x, top - 4 * sinf(T * 5 + K * 0.8f), x + 11, minf(GO_BY, top + 1.5f * sinf(T * 5 + K + 1)), 5); ink_to(q, x + 11, GO_BY); ink_fill(q, lit); if (lh > 11) ink_box(q, x - 8, top + 6, 4.5f, lh - 10, hsl(H, 95, 82, 0.8f)); }
    { agm_draw *d = agm_line(to, p, 2.6f, GO_INK); d->j = n; d->flags |= AGM_CLOSED; } ink_round(q, x - 13, y + 12, 26, 7, 3); ink_both(q, 0xffe28affu, 2.2f, GO_INK); ink_oval(q, x, GO_BY - 14, 5, 4, 0, GO_INK, 0);
    if (!now->calm && lh > h * 0.62f && sinf(T * 6 + K * 2.1f) > 0.97f && s->puffs < GO_PUFFS) { const go_puff u = { x, y - 2, 0, H, K }; s->puff[s->puffs++] = u; }
  }
  for (int i = s->puffs - 1; i >= 0; i--) { go_puff *p = &s->puff[i]; p->t += dt / 1.1f; if (p->t >= 1 || now->calm) { *p = s->puff[--s->puffs]; continue; } const float x = p->x + 7 * sinf(p->t * 6 + p->w), y = p->y - 52 * p->t, r = 3 + 5 * p->t; ink_oval(q, x, y, r, r, 0, hsl(p->hue, 90, 84, 1 - p->t), 0); ink_oval(q, x, y, r, r, 0, faint(GO_INK, 1 - p->t), 2); }
  for (int i = 0; i < 5; i++) { near(&s->x[i], go_x(hz[i]), now, 0.05f); near(&s->y[i], go_top(s, s->x[i]), now, 0.05f); const float k = maxf(0, minf(30.99f, (s->x[i] - 63) / 28.2f)); const int a = (int)k; const float l = mixf(s->light[a], s->light[a + 1], k - (float)a) * 346 / maxf(60, GO_BY - s->y[i]); near(&s->mouth[i], in1(l * 1.1f - 0.25f), now, 0.06f);
    const float w = s->reach[i] / 2 * 0.693147f / logf(750) * 888, y = 457 + (float)(i % 2) * 9; LINE(q, 8, GO_INK, maxf(40, s->x[i] - w), y, minf(960, s->x[i] + w), y); LINE(q, 4.6f, GO_C[i][0], maxf(40, s->x[i] - w), y, minf(960, s->x[i] + w), y); }
  { static const float F[8] = { 50, 100, 200, 500, 1000, 2000, 5000, 10000 }; for (int i = 0; i < 8; i++) ink_word(q, GW_50 + i, go_x(F[i]), 479, 16, 0xe9d8ffffu, GO_INK, AGM_CENTER); }
  for (int i = 0; i < 5; i++) if (i != (int)held) go_ghost(q, s, now, i);
  if (held >= 0) go_ghost(q, s, now, (int)held);                                     /* the one in the hand last, before the others */
  for (int i = 0; i < 5; i++) go_fan(q, s, now, i);
}
#endif
