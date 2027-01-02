/* drawn.h - the Grain Delay's face, drawn by the module (agm.h, "A face the module draws itself").
 *
 * A sea of what was played: it enters on the left and rolls off to the right, two seconds of it. A newt in a teacup sits at Time and
 * fishes grains out of it: a bubble for each, over the place its sound comes from, as high as it is pitched and as big as it is loud. Its
 * net reaches as far as Spread, and it flies a kite (Pitch). In the deep: a school of fish (Rate), a puffer (Density), a whirlpool
 * (Feedback), a shell with a pearl for each note (Chord), a lump of ice that stops the sea (Freeze) and two bottles (Dry, Wet).
 * What it hears is in src/seen.h.
 * SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky). */
#ifndef GD_DRAWN_H
#define GD_DRAWN_H
#include "ink.h"

enum { NS_SKY };
enum { NW_SPREAD, NW_TIME, NW_PITCH, NW_RATE, NW_DENSITY, NW_FEEDBACK, NW_CHORD, NW_FREEZE, NW_DRY, NW_WET, NW_UP, NW_ZERO, NW_DOWN, NW_Z };
enum { NH_CUP, NH_KITE, NH_NET, NH_RATE, NH_DENSITY, NH_FEEDBACK, NH_DRY, NH_WET, NH_CHORD, NH_FREEZE };
#define NS_INK 0x3a2358ffu
#define NS_CRM 0xfff6dfffu
#define NS_SHELL 0xfff1d0ffu
#define NS_EDGE 0x1f2b66ffu
#define NS_DUSK 0x6a4590ffu
#define NS_CELLS 90
#define NS_KEPT 220                                                                  /* hundredths of a second of what came in */
#define NS_BUBBLES 46
#define NS_POPS 24
static const ink_row NS_ROW[GD_ROWS] = { { 0.1, 2, 0, 0 }, { 0, 50, 0, 0 }, { 0, 100, 0, 0 }, { 0, 100, 0, 0 }, { 0, 100, 0, 0 }, { 1, 2, 0, 0 }, { -12, 12, 0, 0 }, { 0, 100, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 1 }, { 0, 1, 0, 0 }, { 0, 4, 0, 1 }, { 0, 1, 0, 1 }, { 20, 2000, 1, 0 }, { 500, 15000, 1, 0 }, { -24, 12, 0, 0 } };
static const uint32_t NS_TINT[6] = { 0x8fd8ffffu, 0x9cf0d2ffu, 0xfff0a0ffu, 0xffc3a0ffu, 0xffa6cfffu, 0xcdb2ffffu };
typedef struct { int key, on; float x, y, s, l, top, off, r, sway, jit; uint32_t c; } ns_bubble;
typedef struct { float x, y, t, r; uint32_t c; } ns_pop;
typedef struct {
  int woke, n, pops, chord; float t, acc, ice, x, y, lean, kite, net, time, pitch, spread, rate, density, feedback, dry, wet, in, out, blink, fish, orb, shell, nudge, sea[NS_CELLS], was[NS_KEPT];
  ns_bubble bubble[NS_BUBBLES]; ns_pop pop[NS_POPS]; } ns_seen;

static float ns_x(float s) { return 58 + 884 * powf(maxf(0, s) / 2.1f, 0.6f); }                     /* where what was played s seconds ago lies */
static float ns_ago(float x) { return 2.1f * powf(in1((x - 58) / 884), 1 / 0.6f); }
static float ns_high(float semis) { return semis <= 12 ? 226 - semis * 12.4f : 77 - (semis - 12) * 4.4f; }
static void ns_star(ink *q, float x, float y, float r, uint32_t c) { ink_begin(q); for (int k = 0; k < 8; k++) { const float a = (float)k * TAU / 8, d = k % 2 ? r * 0.28f : r; ink_to(q, x + d * sinf(a), y - d * cosf(a)); } ink_fill(q, c); }
static void ns_name(ink *q, int word, int row, float x) { ink_word(q, word, x, 602, 16, 0xbff6eaffu, NS_EDGE, AGM_CENTER); ink_value(q, row, x, 623, 19, NS_CRM, NS_EDGE, AGM_CENTER); }
static void ns_disc(ink *q, float x, float y, float rx, float ry, uint32_t c, float thick) { ink_oval(q, x, y, rx, ry, 0, c, 0); if (thick > 0) ink_oval(q, x, y, rx, ry, 0, NS_INK, thick); }
static void ns_cloud(ink *q, float x, float y, float z) {
  static const float B[5][3] = { { -62, 0, 26 }, { -30, -16, 32 }, { 8, -26, 38 }, { 46, -10, 30 }, { 72, 4, 20 } }; agm_list *to = q->to;
  ink_begin(q); ink_to(q, x - 120 * z, y - 90 * z); ink_to(q, x + 120 * z, y - 90 * z); ink_to(q, x + 120 * z, y + 20 * z); ink_to(q, x - 120 * z, y + 20 * z); agm_window(to, q->first);
  for (int k = 0; k < 2; k++) { const float X = k ? x - 5 * z : x, Y = k ? y - 7 * z : y; const uint32_t c = k ? 0xffe3eaffu : 0xe7a6c8ffu; for (int i = 0; i < 5; i++) ink_oval(q, X + B[i][0] * z, Y + B[i][1] * z, B[i][2] * z, B[i][2] * z, 0, c, 0); ink_box(q, X - 64 * z, Y, 136 * z, 24 * z, c); }
  agm_back(to);
}
static float ns_sea(const ns_seen *s, float x) {
  const float u = in1((x - 58) / 884), p = u * (NS_CELLS - 1); const int i = p < NS_CELLS - 2 ? (int)p : NS_CELLS - 2; const float mv = 1 - s->ice;
  return 446 - 82 * mixf(s->sea[i], s->sea[i + 1], p - (float)i) * in1((x + 30) / 90) * (1 - 0.18f * u) + 4 * sinf(x * 0.013f - s->t * 1.7f * mv) * mv;
}
/* the top of the water: smooth, or broken into floes when it is frozen */
static int ns_surface(ink *q, const ns_seen *s) { const int ice = s->ice > 0.5f; ink_begin(q); for (int x = -10, k = 0; x <= 1020; x += ice ? 26 : 10, k++) ink_to(q, (float)x, ns_sea(s, (float)x) + (ice ? (k % 2 ? 5 : -5) * s->ice : 0)); ink_to(q, 1024, ns_sea(s, 1024)); return q->to->corners - q->first; }

static void ns_cup(ink *q, ns_seen *s, const agm_look *now) {
  const float T = s->t, l = s->in; const ink_sheet was = q->m; sheet_move(q, s->x, s->y - 20); sheet_turn(q, maxf(-0.35f, minf(0.35f, s->lean))); const ink_sheet cup = q->m;
  /* the newt: gills that fan out with what you play */
  sheet_move(q, 0, -42 + 2 * sinf(T * 2.2f)); const ink_sheet newt = q->m;
  for (int e = -1; e <= 1; e += 2) for (int k = 0; k < 3; k++) { const float E = (float)e, K = (float)k, L = 25 + 11 * l; sheet_move(q, E * 25, -7 + K * 4); sheet_turn(q, E * (0.55f + 0.42f * K) + E * 0.22f * l + 0.06f * sinf(T * 3 + K)); ink_begin(q); ink_to(q, -4, 2); ink_bend(q, -4, 2, -9, -L * 0.6f, 0, -L, 6); ink_bend(q, 0, -L, 9, -L * 0.6f, 4, 2, 6); ink_both(q, k % 2 ? 0xff7fa8ffu : 0xff9cbbffu, 3, NS_INK); q->m = newt; }
  ink_round(q, -20, 8, 40, 42, 14); ink_both(q, 0xffc9d6ffu, 3, NS_INK);
  ink_begin(q); ink_to(q, -34, 4); ink_curve(q, -34, 4, -38, -30, 38, -30, 34, 4, 14); ink_curve(q, 34, 4, 32, 26, -32, 26, -34, 4, 14); ink_cel(q, 0xffd6dfffu, 0xe26ea061u, -5, -6, 3, NS_INK);
  for (int e = -1; e <= 1; e += 2) { const float x = (float)e * 16; if (s->blink < 0.13f && !now->calm) LINE(q, 3, NS_INK, x - 4, 1, x + 4, 1); else { ink_oval(q, x, 0, 4.2f, 5.4f, 0, NS_INK, 0); ink_oval(q, x - 1.3f, -2, 1.5f, 1.7f, 0, 0xffffffffu, 0); } ink_oval(q, (float)e * 23, 9, 5, 3, 0, 0xff8fafffu, 0); }
  if (l > 0.45f) ns_disc(q, 0, 7, 3.4f + 2 * l, 2 + 4 * l, 0xb8406fffu, 2.4f); else for (int e = -1; e <= 1; e += 2) { ink_begin(q); ink_arc(q, (float)e * 3.2f, 5, 3.2f, 3.2f, 0, TAU / 2, 6); ink_line(q, 2.4f, NS_INK); }
  q->m = cup; ink_begin(q); ink_arc(q, 56, 2, 15, 15, -1.5f, 1.9f, 12); ink_line(q, 12, NS_INK); ink_line(q, 6, NS_SHELL);
  ink_begin(q); ink_to(q, -52, -18); ink_to(q, 52, -18); ink_curve(q, 52, -18, 50, 30, 26, 42, 0, 42, 10); ink_curve(q, 0, 42, -26, 42, -50, 30, -52, -18, 10); const int c = q->first, n = q->to->corners - c; ink_cel(q, NS_SHELL, 0xd68c786bu, -7, -7, 0, 0);
  agm_window(q->to, c)->j = n; ink_box(q, -60, -6, 120, 9, 0xf2617affu); for (int k = -3; k < 4; k++) ns_star(q, (float)k * 17, 11, 5, 0xf7a64affu); agm_back(q->to); { agm_draw *d = agm_line(q->to, c, 3, NS_INK); d->j = n; d->flags |= AGM_CLOSED; }
  for (int e = -1; e <= 1; e += 2) ns_disc(q, (float)e * 24, -19, 9, 7, 0xffd6dfffu, 3);
  ink_bead(q, now, NH_CUP, 0, -1, 0, NS_INK); q->m = was;
}
/* Spread: a line of corks from the cup to its float. The net can fish anywhere between */
static void ns_net(ink *q, ns_seen *s, const agm_look *now) {
  const ink_sheet was = q->m; const float T = s->t, x = s->net, y = 434 + 2 * sinf(T * 1.9f), x0 = s->x - 46, y0 = s->y - 14, mx = (s->x + x) / 2, my = s->y + 42; const int n = (int)maxf(1, (x0 - x) / 22 + 0.5f);
  ink_begin(q); ink_to(q, x0, y0); ink_bend(q, x0, y0, mx, my, x, y + 6, 20); ink_line(q, 3, NS_SHELL);
  for (int k = 1; k < n; k++) { const float t = (float)k / (float)n, u = 1 - t; ns_disc(q, u * u * x0 + 2 * u * t * mx + t * t * x, u * u * y0 + 2 * u * t * my + t * t * (y + 6), 5, 4, 0xf7a64affu, 2.2f); }
  sheet_move(q, x, y); sheet_turn(q, 0.14f * sinf(T * 1.6f)); ink_oval(q, 0, 0, 15, 15, 0, 0xf2617affu, 0); { const float a = asinf(4 / 14.0f); ink_begin(q); ink_arc(q, 0, 0, 14, 14, -a, a, 4); ink_arc(q, 0, 0, 14, 14, TAU / 2 - a, TAU / 2 + a, 4); ink_fill(q, NS_SHELL); } ink_oval(q, 0, 0, 15, 15, 0, NS_INK, 3);
  LINE(q, 3, NS_INK, 0, -15, 0, -28); ink_begin(q); ink_to(q, 0, -29); ink_to(q, 13, -24); ink_to(q, 0, -19); ink_both(q, 0xffe28affu, 2.4f, NS_INK); ink_bead(q, now, NH_NET, 0, 0, 0, NS_INK); q->m = was;
  ink_pair(q, NW_SPREAD, GD_SPREAD, maxf(x, 78), y - 46, 16, NS_CRM, NS_CRM, NS_DUSK); ink_pair(q, NW_TIME, GD_TIME, maxf(70, minf(900, s->x)), s->y + 30, 17, NS_CRM, NS_CRM, 0x1f4d84ffu);
  agm_handle(q->to, NH_NET, x - 32, 404, 64, 68, GD_SPREAD, -1); agm_handle(q->to, NH_CUP, s->x - 50, s->y - 96, 110, 140, GD_TIME, -1);
}
static void ns_kite(ink *q, ns_seen *s, const agm_look *now) {
  const ink_sheet was = q->m; const float T = s->t, f = s->x > 780 ? -1 : 1, kx = s->x > 790 ? s->x - 128 : s->x + 128, x = kx + 5 * sinf(T * 0.9f), y = s->kite + 4 * sinf(T * 1.3f);
  ink_begin(q); ink_to(q, s->x + 24 * f, s->y - 42); ink_bend(q, s->x + 24 * f, s->y - 42, mixf(s->x, x, 0.5f) + 22 * f, mixf(s->y, y, 0.35f) + 44, x, y + 4, 16); ink_line(q, 2.4f, faint(NS_CRM, 0.85f));
  sheet_move(q, x, y); sheet_turn(q, 0.10f * sinf(T * 1.1f) + 0.2f * f); const ink_sheet kite = q->m; static const uint32_t B[4] = { 0xffe28affu, 0x8fe3d2ffu, 0xff9cbbffu, 0xcdb2ffffu };
  for (int k = 1; k < 5; k++) { const float K = (float)k; sheet_move(q, 7 * sinf(T * 3 - K * 0.9f) - 1.6f * K, 35.2f + K * 10.8f); sheet_turn(q, 0.5f * sinf(T * 3 - K)); ink_begin(q); ink_to(q, 0, 0); ink_to(q, -8, -5); ink_to(q, -8, 5); ink_to(q, 0, 0); ink_to(q, 8, -5); ink_to(q, 8, 5); ink_both(q, B[k - 1], 2, NS_INK); q->m = kite; }
  ink_begin(q); ink_to(q, 0, -32); ink_to(q, 25, -3); ink_to(q, 0, 31); ink_to(q, -25, -3); const int first = q->first, n = 4; ink_fill(q, 0x8fe3d2ffu);
  ink_begin(q); ink_to(q, 0, -32); ink_to(q, 25, -3); ink_to(q, 0, -3); ink_fill(q, 0xffe28affu); ink_begin(q); ink_to(q, -25, -3); ink_to(q, 0, -3); ink_to(q, 0, 31); ink_fill(q, 0xff9cbbffu); ink_begin(q); ink_to(q, 0, -3); ink_to(q, 25, -3); ink_to(q, 0, 31); ink_fill(q, 0xf2617affu);
  { agm_draw *d = agm_line(q->to, first, 3, NS_INK); d->j = n; d->flags |= AGM_CLOSED; } LINE(q, 2.4f, NS_INK, 0, -32, 0, 31); LINE(q, 2.4f, NS_INK, -25, -3, 25, -3); ink_bead(q, now, NH_KITE, 0, -3, 0, NS_INK); q->m = was;
  const uint32_t side = f > 0 ? 0 : AGM_RIGHT; ink_word(q, NW_PITCH, x + 44 * f, y - 11, 16, 0xffe9f0ffu, NS_DUSK, side); ink_value(q, GD_PITCH, x + 44 * f, y + 10, 20, NS_CRM, NS_DUSK, side); agm_handle(q->to, NH_KITE, kx - 36, s->kite - 38, 112, 78, GD_PITCH, -1);
}

static void ns_bubbles(ink *q, ns_seen *s, const agm_look *now) {
  const float T = s->t; for (int i = 0; i < NS_BUBBLES; i++) s->bubble[i].on = 0;
  for (int p = 0; p < GD_SEEN_PLACES; p++) {
    const float *v = now->view + GD_SEEN_FIRST + GD_SEEN_EACH * p; const int t = (int)(v[GD_SEEN_NUMBER] * 256 + 0.5f), key = 1 + p * 256 + t; if (!t) continue;
    const float x = ns_x(v[GD_SEEN_AGO] * 16), l = v[GD_SEEN_LOUD] > 0 ? in1((v[GD_SEEN_LOUD] * 60 - 14) / 34) : 0; ns_bubble *b = 0, *old = &s->bubble[0];
    for (int i = 0; i < NS_BUBBLES && !b; i++) { if (s->bubble[i].key == key) b = &s->bubble[i]; else if (!s->bubble[i].key) old = &s->bubble[i]; }
    if (!b) { if (v[GD_SEEN_LIFE] >= 1 || (old->key && old->on)) continue; const ns_bubble none = { 0 }; b = old; *b = none; b->key = key; b->x = x; b->y = 432; b->s = v[GD_SEEN_PITCH] * 72 - 36; b->sway = fmodf((float)t * 1.7f, 6.28f); b->jit = (float)((t * 7) % 11 - 5) * 2.2f; }
    if (v[GD_SEEN_LIFE] >= 1) continue;
    b->on = 1; b->off = 0; near(&b->x, x, now, 0.05f); near(&b->l, l, now, l > b->l ? 0.05f : 0.16f); b->top = maxf(b->top, l);
  }
  for (int i = 0; i < NS_BUBBLES; i++) {
    ns_bubble *b = &s->bubble[i]; if (!b->key) continue; if (!b->on) { b->off += now->step; near(&b->l, b->top * 0.5f, now, 0.2f); }
    near(&b->y, ns_high(maxf(-14, minf(24, b->s))) + b->jit, now, 0.085f);
    if (b->off > 0.55f || (now->calm && !b->on)) { if (b->top > 0.08f && s->pops < NS_POPS && !now->calm) { const ns_pop p = { b->x, b->y, 0, b->r, b->c }; s->pop[s->pops++] = p; } b->key = 0; continue; }
    const float r = b->r = 5 + 30 * b->l, w = 1 + 0.06f * sinf(T * 11 + b->sway), x = b->x + 3 * sinf(T * 3 + b->sway); b->c = NS_TINT[((((int)floorf(b->s + 0.5f)) % 12 + 12) % 12) / 2]; if (b->l < 0.03f) continue;
    ink_oval(q, x, b->y, r * w, r / w, 0, faint(b->c, 0.34f), 0); ink_oval(q, x, b->y, r * w, r / w, 0, NS_INK, 2.6f); ink_oval(q, x, b->y, r * w - 2.5f, r / w - 2.5f, 0, b->c, 2.6f);
    ink_begin(q); for (int k = -6; k <= 6; k++) { const float u = (float)k / 6; ink_to(q, x + u * r * 0.56f, b->y + r * 0.3f * sinf(u * 9 + T * 20 + b->sway) * (1 - u * u)); } ink_line(q, 2.2f, 0xffffffffu)->flags |= AGM_SMOOTH;
    agm_arc(q->to, x, b->y, r * 0.72f, r * 0.72f, maxf(2, r * 0.13f), -143, 46, 0xffffffffu)->flags |= AGM_ROUND;
  }
  for (int i = s->pops - 1; i >= 0; i--) { ns_pop *p = &s->pop[i]; p->t += now->step / 0.28f; if (p->t >= 1 || now->calm) { *p = s->pop[--s->pops]; continue; } for (int k = 0; k < 6; k++) { const float a = (float)k * TAU / 6 + p->r, d = p->r * (1 + 0.7f * p->t), r = 3.2f * (1 - p->t); ink_oval(q, p->x + d * cosf(a), p->y + d * sinf(a) + 10 * p->t * p->t, r, r, 0, p->c, 0); } }
}

static void ns_shell(ink *q) { ink_begin(q); float x = -38, y = -16; ink_to(q, -8, 10); ink_bend(q, -8, 10, -48, 2, x, y, 5); for (int k = 0; k < 5; k++) { const float K = (float)k, u = -38 + K * 19, X = u + 15.5f, Y = -21 + fabsf(K - 1.7f) * 2; ink_bend(q, x, y, u + 3, -38 + fabsf(K - 1.5f) * 3, X, Y, 4); x = X; y = Y; } ink_bend(q, x, y, 46, 0, 8, 10, 5); }
static void ns_deep(ink *q, ns_seen *s, const agm_look *now) {
  const float Y = 553, T = s->t; const ink_sheet was = q->m; agm_list *to = q->to;
  { const float x = 78; const int n = 1 + (int)(s->rate * 9 + 0.5f); static const uint32_t A[3] = { 0xffc36bffu, 0xff9cbbffu, 0x8fe3d2ffu }, B[3] = { 0xf2894bffu, 0xf2617affu, 0x4fb6c8ffu }; /* Rate: a school, one fish for about every five grains a second, round a crumb */
    ink_bead(q, now, NH_RATE, x, Y, 0, NS_INK);
    for (int i = 0; i < n; i++) { const float a = s->fish + (float)i * TAU / (float)n, z = 0.72f + 0.14f * sinf(a), tail = 5 * sinf(T * (8 + 20 * floorf(s->rate * 10) / 10) + (float)i); sheet_move(q, x + 42 * cosf(a), Y + 20 * sinf(a)); sheet_grow(q, sinf(a) > 0 ? -z : z, z);
      ink_begin(q); ink_to(q, -11, 0); ink_to(q, -22, -8 + tail); ink_to(q, -22, 8 + tail); ink_both(q, B[i % 3], 2.4f, NS_INK); ink_begin(q); ink_to(q, 15, 0); ink_bend(q, 15, 0, 2, -13, -13, 0, 7); ink_bend(q, -13, 0, 2, 13, 15, 0, 7); ink_both(q, A[i % 3], 2.4f, NS_INK); ink_oval(q, 7, -2, 2, 2.3f, 0, NS_INK, 0); q->m = was; }
    ns_name(q, NW_RATE, GD_RATE, x); agm_handle(to, NH_RATE, x - 56, 508, 112, 128, GD_RATE, -1); }
  { const float p = s->density, r = 17 + 20 * p + 1.2f * sinf(T * 2.4f), x = 212; /* Density: how round the puffer is */
    sheet_move(q, x, Y + 3 * sinf(T * 1.4f)); for (int k = 0; k < 14; k++) { const float a = (float)k * TAU / 14 + 0.1f, R = r + 3 + 8 * p; ink_begin(q); ink_to(q, (r - 2) * cosf(a - 0.1f), (r - 2) * sinf(a - 0.1f)); ink_to(q, R * cosf(a), R * sinf(a)); ink_to(q, (r - 2) * cosf(a + 0.1f), (r - 2) * sinf(a + 0.1f)); ink_both(q, 0xf7a64affu, 2, NS_INK); }
    ink_begin(q); ink_to(q, -r, 0); ink_to(q, -r - 14, -9 + 4 * sinf(T * 7)); ink_to(q, -r - 14, 9 + 4 * sinf(T * 7)); ink_both(q, 0xf7a64affu, 3, NS_INK);
    ink_begin(q); ink_arc(q, 0, 0, r, r * 0.94f, 0, TAU * 23 / 24, 23); const int b = q->first, n = to->corners - b; ink_cel(q, 0xffd67affu, 0xec824673u, -4, -5, 0, 0); agm_window(to, b)->j = n; ink_oval(q, 4, r * 0.8f, r * 0.95f, r * 0.5f, 0, 0xfff3cfffu, 0); agm_back(to); { agm_draw *d = agm_line(to, b, 3, NS_INK); d->j = n; d->flags |= AGM_CLOSED; }
    for (int e = -1; e <= 1; e += 2) ink_oval(q, r * 0.3f + (float)e * r * 0.3f, -r * 0.22f, 4, 5, 0, NS_INK, 0); ns_disc(q, r * 0.34f, r * 0.18f, 3 + 2 * p, 2.4f + 2 * p, 0xb8406fffu, 2); ink_bead(q, now, NH_DENSITY, -r * 0.45f, r * 0.42f, 0, NS_INK); q->m = was;
    ns_name(q, NW_DENSITY, GD_DENSITY, x); agm_handle(to, NH_DENSITY, x - 56, 508, 112, 128, GD_DENSITY, -1); }
  { const float p = s->feedback, x = 350, R = 12 + 30 * p, turns = 1.2f + 2.6f * p; /* Feedback: a whirlpool, the more goes round again the wider and the quicker */
    ink_begin(q); for (int i = 0; i <= 60; i++) { const float u = (float)i / 60, a = u * turns * TAU - s->orb, d = 3 + R * u; ink_to(q, x + d * 1.25f * cosf(a), Y + d * 0.8f * sinf(a)); } ink_line(q, 10, NS_INK); ink_line(q, 5, 0xa6f1dcffu);
    for (int k = 0; k < 3; k++) { const float a = -s->orb + (float)k * TAU / 3, d = R * (0.5f + 0.25f * (float)k) + 5; ns_disc(q, x + d * 1.25f * cosf(a), Y + d * 0.8f * sinf(a), 4, 4, NS_CRM, 2); } ink_bead(q, now, NH_FEEDBACK, x, Y, 0, NS_INK);
    ns_name(q, NW_FEEDBACK, GD_FEEDBACK, x); agm_handle(to, NH_FEEDBACK, x - 56, 508, 112, 128, GD_FEEDBACK, -1); }
  { const float x = 492, o = s->shell + 0.03f * sinf(T * 1.6f); int c = (int)(now->row[GD_CHORD] + 0.5f); c = c < 0 ? 0 : c > 4 ? 4 : c; /* Chord: a pearl for each note */
    static const int N[5] = { 1, 2, 3, 4, 4 }; static const uint32_t P[5][4] = { { 0xfff6dfffu }, { 0x8fd8ffffu, 0xcdb2ffffu }, { 0x8fd8ffffu, 0xfff0a0ffu, 0xcdb2ffffu }, { 0x8fd8ffffu, 0xffc36bffu, 0xfff0a0ffu, 0xcdb2ffffu }, { 0x8fd8ffffu, 0xff9cbbffu, 0xfff0a0ffu, 0xcdb2ffffu } };
    sheet_move(q, x, Y + 8 + 3 * s->nudge * sinf(T * 40)); const ink_sheet shell = q->m; sheet_move(q, 0, -4); sheet_grow(q, 1, 0.35f + o * 0.75f); ns_shell(q); ink_both(q, 0xe58fd0ffu, 3, NS_INK); for (int k = 0; k < 4; k++) { static const float X[4] = { -20, -7, 7, 20 }; LINE(q, 2.4f, faint(NS_INK, 0.5f), X[k] * 0.25f, 6, X[k], -22); } q->m = shell;
    for (int i = 0; i < N[c]; i++) { const float u = ((float)i - (float)(N[c] - 1) / 2) * 17; ns_disc(q, u, 2 - 4 * o + 1.5f * sinf(T * 2 + (float)i), 8.2f, 8.2f, P[c][i], 2.4f); ink_oval(q, u - 2.6f, -1 - 4 * o, 2, 2, 0, 0xffffffffu, 0); }
    sheet_move(q, 0, 7.5f); sheet_grow(q, 1, -0.62f); ns_shell(q); ink_both(q, 0xf7b4dfffu, 3, NS_INK); q->m = was; ns_name(q, NW_CHORD, GD_CHORD, x); agm_handle(to, NH_CHORD, x - 58, 508, 116, 128, GD_CHORD, -1)->flags = AGM_STEPS; }
  { const float ice = s->ice, x = 630, y = Y + 2 * sinf(T * 1.3f) * (1 - ice), z = 1 + 0.1f * ice; static const float P[7][2] = { { -30, -14 }, { -14, -30 }, { 20, -27 }, { 33, -8 }, { 28, 22 }, { -4, 31 }, { -31, 19 } }; /* Freeze: a sleepy lump of ice. Awake, it stops the sea */
    sheet_move(q, x, y); sheet_grow(q, z, z); sheet_turn(q, 0.05f * sinf(T * 0.9f) * (1 - ice)); ink_begin(q); for (int i = 0; i < 7; i++) ink_to(q, P[i][0], P[i][1]); const int b = q->first; ink_fill(q, ice > 0.5f ? 0xe9fbffffu : 0x8fc6eeffu);
    ink_begin(q); ink_to(q, -30, -14); ink_to(q, -8, -10); ink_to(q, 20, -27); ink_to(q, -14, -30); ink_fill(q, 0xffffff8cu); ink_begin(q); ink_to(q, -8, -10); ink_to(q, -4, 31); ink_to(q, -31, 19); ink_to(q, -30, -14); ink_fill(q, 0x466ec838u); { agm_draw *d = agm_line(to, b, 3 * z, NS_INK); d->j = 7; d->flags |= AGM_CLOSED; }
    for (int e = -1; e <= 1; e += 2) { const float X = 6 + (float)e * 10; if (ice > 0.5f) ink_oval(q, X, 2, 3.6f, 4.8f, 0, NS_INK, 0); else { ink_begin(q); ink_arc(q, X, 0, 4, 4, 0.3f, TAU / 2 - 0.3f, 6); ink_line(q, 2.6f, NS_INK); } } ink_begin(q); ink_arc(q, 6, 9, 2.6f, 2.6f, 0, TAU / 2, 6); ink_line(q, 2.4f, NS_INK); q->m = was;
    if (ice < 0.5f) { const float u = fmodf(T * 0.5f, 1); ink_word(q, NW_Z, x + 34 + 8 * u, y - 24 - 16 * u, 16 + 4 * u, faint(NS_CRM, 1 - u), 0, AGM_CENTER); } else for (int k = 0; k < 6; k++) { const float a = T * 0.3f + (float)k * TAU / 6; ns_star(q, x + 46 * cosf(a), y + 40 * sinf(a), 5, 0xf3fdffffu); }
    ns_name(q, NW_FREEZE, GD_FREEZE, x); agm_handle(to, NH_FREEZE, x - 58, 508, 116, 128, GD_FREEZE, -1)->flags = AGM_STEPS; }
  for (int k = 0; k < 2; k++) { /* Dry and wet: two bottles, as full as they are loud */
    const float p = k ? s->wet : s->dry, x = k ? 905 : 780, top = 31 - 58 * p, wave = 1.2f + 3 * (k ? s->out : s->in); sheet_move(q, x, Y + 3 * sinf(T * 1.2f + x)); sheet_turn(q, 0.07f * sinf(T * 0.9f + x));
    ink_begin(q); ink_to(q, -9, -34); ink_to(q, 9, -34); ink_to(q, 9, -22); ink_bend(q, 9, -22, 26, -16, 26, 4, 6); ink_to(q, 26, 20); ink_bend(q, 26, 20, 26, 31, 14, 31, 4); ink_to(q, -14, 31); ink_bend(q, -14, 31, -26, 31, -26, 20, 4); ink_to(q, -26, 4); ink_bend(q, -26, 4, -26, -16, -9, -22, 6); const int b = q->first, n = to->corners - b; ink_fill(q, 0xe9fbff4cu);
    agm_window(to, b)->j = n; ink_begin(q); for (int u = -40; u <= 40; u += 5) ink_to(q, (float)u, top + wave * sinf((float)u * 0.16f + T * 5)); ink_to(q, 40, 60); ink_to(q, -40, 60); ink_fill(q, k ? 0x8fe3d2ffu : 0xffc36bffu); ink_box(q, 6, top + 5, 30, 70, k ? 0x3fb4b480u : 0xf2894b80u); agm_back(to); { agm_draw *d = agm_line(to, b, 3, NS_INK); d->j = n; d->flags |= AGM_CLOSED; }
    ink_round(q, -11, -43, 22, 12, 3); ink_both(q, 0xc98b5effu, 2.6f, NS_INK); LINE(q, 3.4f, 0xffffffbfu, -17, 4, -17, 16); ink_bead(q, now, NH_DRY + k, 0, 8, 0, NS_INK); q->m = was; ns_name(q, NW_DRY + k, GD_DRY + k, x); agm_handle(to, NH_DRY + k, x - 56, 508, 112, 128, GD_DRY + k, -1);
  }
}

static void ns_draw(void *keep, const agm_look *now, agm_list *to) {
  ns_seen *s = (ns_seen *)keep; ink pen = ink_on(to), *q = &pen; const float dt = now->step; const agm_finger *f; float time = now->row[GD_TIME];
#define HOLD(handle, row, right, up) ink_hold(now, to, NS_ROW, handle, 0, row, right, up)
  if ((f = agm_held(now, NH_CUP))) agm_set(to, GD_TIME, time = maxf(0.1f, minf(2, ns_ago(ns_x(f->was[0]) + f->x - f->x0))));
  near(&s->time, time, now, 0.03f); near(&s->kite, ns_high(row_of(&NS_ROW[GD_PITCH], HOLD(NH_KITE, GD_PITCH, 0, 298))), now, 0.08f); near(&s->spread, HOLD(NH_NET, GD_SPREAD, -230, 0), now, 0.05f);
  near(&s->rate, HOLD(NH_RATE, GD_RATE, 230, 230), now, 0.06f); near(&s->density, HOLD(NH_DENSITY, GD_DENSITY, 230, 230), now, 0.06f); near(&s->feedback, HOLD(NH_FEEDBACK, GD_FEEDBACK, 230, 230), now, 0.06f); near(&s->dry, HOLD(NH_DRY, GD_DRY, 230, 230), now, 0.05f); near(&s->wet, HOLD(NH_WET, GD_WET, 230, 230), now, 0.05f);
#undef HOLD
  const int frozen = now->row[GD_FREEZE] > 0.5f, chord = (int)(now->row[GD_CHORD] + 0.5f); near(&s->ice, frozen ? 1 : 0, now, 0.16f); near(&s->shell, chord ? 0.9f : 0.34f, now, 0.12f); const float mv = 1 - s->ice;
  if (s->woke && chord != s->chord) s->nudge = 1; s->chord = chord; s->nudge = now->calm ? 0 : s->nudge * expf(-dt / 0.15f);
  if (!now->calm) { s->t = fmodf(s->t + dt, 100 * TAU); s->blink = fmodf(s->blink + dt, 4.3f); if (!s->woke) s->blink = 1; s->fish = fmodf(s->fish + dt * (0.5f + s->rate * 4.5f), TAU); s->orb = fmodf(s->orb + dt * (0.8f + 6 * s->feedback), TAU); }
  const float T = s->t, in = now->view[GD_SEEN_IN] * 60, out = now->view[GD_SEEN_OUT] * 60; near(&s->in, in1((in - 15) / 45), now, 0.05f); near(&s->out, in1((out - 15) / 45), now, 0.06f);
  s->acc = minf(s->acc + dt, 0.3f); while (s->acc >= 0.01f) { s->acc -= 0.01f; s->n = (s->n + 1) % NS_KEPT; s->was[s->n] = powf(in1((in - 33) / 24), 1.4f); }
  if (mv > 0.5f) for (int i = 0; i < NS_CELLS; i++) near(&s->sea[i], s->was[(s->n - (int)(minf(2.1f, ns_ago(58 + 884 * (float)i / (NS_CELLS - 1))) * 100) + 2 * NS_KEPT) % NS_KEPT], now, 0.045f);

  agm_picture(to, NS_SKY, 0, 0, 1000, 640, 1); for (int i = 0; i < 22; i++) ns_star(q, (float)(i * 211 % 1000), (float)(14 + i * 67 % 200), (3 + (float)(i % 4) * 1.5f) * (1 + 0.18f * sinf(T * 1.3f + (float)i * 2)), i % 3 ? 0xfff3cfffu : 0xc6f4ffffu);
  { static const float C[4][4] = { { 120, 150, 0.9f, 7 }, { 420, 96, 0.62f, 4 }, { 930, 300, 1, 9 }, { 300, 330, 0.7f, 6 } }; for (int i = 0; i < 4; i++) ns_cloud(q, fmodf(C[i][0] + T * C[i][3] + 150, 1300) - 150, C[i][1], C[i][2]); }
  for (int k = 0; k < 3; k++) { const float y = ns_high(12 - 12 * (float)k); agm_draw *d = LINE(q, 2.4f, 0xfff4dc80u, 20, y, 944, y); d->p[0] = 2; d->p[1] = 13; ink_word(q, NW_UP + k, 972, y, 16, NS_CRM, NS_DUSK, AGM_CENTER); }      /* the height of a bubble is its pitch */
  ink_begin(q); for (int x = -10; x <= 1010; x += 30) ink_to(q, (float)x, 410 + 11 * sinf((float)x * 0.011f + T * 0.5f * mv) + 6 * sinf((float)x * 0.027f - T * 0.7f * mv)); ink_to(q, 1010, 660); ink_to(q, -10, 660); ink_fill(q, 0x8e86d6ffu);
  near(&s->x, ns_x(s->time), now, 0.07f); near(&s->net, minf(ns_x(s->time - 0.5f * s->time * s->spread) - 34 - 26 * s->spread, s->x - 62), now, 0.06f);
  near(&s->y, (ns_sea(s, s->x - 16) + ns_sea(s, s->x) + ns_sea(s, s->x + 16)) / 3, now, 0.06f); near(&s->lean, (ns_sea(s, s->x + 22) - ns_sea(s, s->x - 22)) / 44 * 0.7f * mv, now, 0.09f);
  ns_cup(q, s, now);
  { /* the water before it */
    const int ice = s->ice > 0.5f, n = ns_surface(q, s), first = q->first; const uint32_t a = ice ? 0xc9f3ffffu : 0x54d0c4ffu, b = ice ? 0x8ccbf0ffu : 0x35a0beffu;
    ink_to(q, 1024, 463.5f); ink_to(q, -10, 463.5f); ink_run(q, a, 0, 380, b, 0, 463); ink_begin(q); ink_to(q, -10, 463); ink_to(q, 1010, 463); ink_to(q, 1010, 541.5f); ink_to(q, -10, 541.5f); ink_run(q, b, 0, 463, 0x3468acffu, 0, 541); ink_begin(q); ink_to(q, -10, 541); ink_to(q, 1010, 541); ink_to(q, 1010, 650); ink_to(q, -10, 650); ink_run(q, 0x3468acffu, 0, 541, 0x2a3a86ffu, 0, 640);
    ink_begin(q); for (int i = 0; i < n; i++) agm_corner(to, to->xy[2 * (first + i)], to->xy[2 * (first + i) + 1] + 6.5f); ink_line(q, 9, ice ? 0xf3fdffffu : 0xa6f1dcffu); agm_line(to, first, 3.4f, NS_INK)->j = n;
    if (s->ice > 0.05f) { ink_begin(q); for (int k = 0; k < 12; k++) { const float x = 40 + (float)k * 86, y = 470 + (float)(k % 3) * 8; ink_to(q, x, ns_sea(s, x) + 6); ink_to(q, x + 22, y); ink_to(q, x + 22, y); ink_to(q, x + 8, 500); ink_to(q, x + 22, y); ink_to(q, x + 48, 486); } ink_line(q, 2.6f, faint(0xf3fdffffu, 0.55f * s->ice))->flags |= AGM_PAIRS; }
  }
  for (int i = 0; i < 26; i++) { const float x = (float)(i * 157 % 1000), h = (float)(24 + i * 31 % 34), I = (float)i; static const uint32_t C[3] = { 0x2f4c98ffu, 0x3f5aa8ffu, 0x29417fffu }; ink_begin(q); ink_to(q, x, 642); ink_bend(q, x, 642, x + 6 * sinf(T + I), 642 - h * 0.5f, x + 14 * sinf(T * 0.9f + I), 642 - h, 5); ink_line(q, 7, C[i % 3]); }
  ns_net(q, s, now); ns_bubbles(q, s, now); ns_kite(q, s, now); ns_deep(q, s, now); s->woke = 1;
}
#endif
