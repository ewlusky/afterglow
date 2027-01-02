/* drawn.h - the Noise Gate's face, drawn by the module (agm.h, "A face the module draws itself").
 *
 * A paper theatre at night. On the left fly seven moths, as high as it is loud going in, the newest at the left; the top of the cloud is
 * the Threshold. Above it the owl opens its eyes, as far as the gate is open, and on the right come the moths it lets out. The hill
 * below is how the gate opens, stays and shuts: a hare runs up it (Attack), a dormouse sleeps on top (Hold), a snail goes down
 * (Release), and a star lies where the gate is on it now. The garland is a bar of the rhythm, and a bird hops along it: across is
 * Length, down is Chop, and the tag under it is tapped for the next Pattern. The moon is Mix.
 * What it hears is in src/seen.h. The pieces in art/ were cut and shaded by a program for this module.
 * SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky). */
#ifndef NG_DRAWN_H
#define NG_DRAWN_H
#include "ink.h"

enum { OW_SKY, OW_BEAK, OW_BIRD, OW_BODY, OW_BOUGH, OW_CLOUD, OW_DORM, OW_EAR, OW_FEET, OW_FRONT, OW_HARE, OW_HEAD, OW_HILL0, OW_HILL1, OW_HILL2, OW_IRIS, OW_LEAF0, OW_LEAF1, OW_LEAF2, OW_LEAF3, OW_LID, OW_MOON, OW_MOTHBODY, OW_MOTHWING, OW_PUPIL, OW_SHADE, OW_SNAIL, OW_STAR, OW_TAG, OW_TUFT, OW_WING };
static const float OW_BOX[][4] = {
  { 0, 0, 1000, 640 },
  { 465.5, 201.5, 69, 82.5 },
  { 441, 192.5, 107.5, 72.5 },
  { 286.5, 119, 427, 423 },
  { -20, 228, 1040, 275.5 },
  { 355, 202, 290, 87.5 },
  { 453, 207, 99.5, 58 },
  { 251.5, -2.5, 167, 167 },
  { 405.5, 434.5, 189, 55 },
  { -24, 559.5, 1048, 104.5 },
  { 431, 160.5, 129.5, 109 },
  { 233, 11.5, 534, 385 },
  { -18, 256, 1036, 402 },
  { -20, 289.5, 1040, 370.5 },
  { -20, 337, 1040, 323 },
  { 428, 163, 144, 144 },
  { 427, 203, 146.5, 64 },
  { 427, 203, 146.5, 64 },
  { 427, 203, 146.5, 64 },
  { 427, 203, 146.5, 64 },
  { 413, 148.5, 174, 173.5 },
  { 405, 140, 190, 190 },
  { 483.5, 209.5, 33, 51.5 },
  { 487.5, 194.5, 64, 81 },
  { 466, 201, 68, 68 },
  { 411, 146, 178, 178 },
  { 448.5, 184, 113.5, 81 },
  { 467, 201, 66, 64 },
  { 389, 198, 220, 74 },
  { 435, 32.5, 129.5, 155 },
  { 271, 254.5, 101.5, 255 } };
typedef struct { int what; float x, y, turn, size, sway; } ow_leaf;
static const ow_leaf OW_BACK[] = { { OW_LEAF0, 858.3, 397.2, 5.931, 0.8111, 0.01369 }, { OW_LEAF2, 920.4, 394.9, 4.64, 0.7622, 0.9281 }, { OW_LEAF1, 906.7, 412.5, 4.111, 0.9625, 0.7981 }, { OW_LEAF3, 876.5, 372.4, 5.618, 0.9051, 0.4288 }, { OW_LEAF0, 864.5, 381, 0.3416, 0.8589, 0.2972 }, { OW_LEAF1, 868.7, 399.6, 3.898, 0.8625, 0.5311 }, { OW_LEAF1, 877, 381, 4.745, 0.8184, 0.01601 }, { OW_LEAF1, 906.2, 358.5, 0.6393, 1.033, 0.3738 }, { OW_LEAF0, 891.6, 382.1, 5.378, 0.7781, 0.7408 }, { OW_LEAF1, 35.66, 384.5, 0.3727, 1.053, 0.002199 }, { OW_LEAF0, 76.49, 393.8, 2.85, 0.9179, 0.187 }, { OW_LEAF0, 69.91, 397.7, 5.998, 1.051, 0.2537 }, { OW_LEAF2, 97.91, 373, 6.008, 0.8314, 0.8758 }, { OW_LEAF0, 108.7, 353.1, 1.602, 1.137, 0.2383 }, { OW_LEAF1, 44.33, 393.3, 2.481, 1.049, 0.1228 }, { OW_LEAF3, 69.68, 428.1, 6.101, 0.7929, 0.4701 }, { OW_LEAF1, 34.05, 424.1, 1.643, 0.7715, 0.3615 }, { OW_LEAF2, 102.4, 393, 1.375, 0.8502, 0.04147 } };
static const ow_leaf OW_FRONT_LEAVES[] = { { OW_LEAF3, 965.4, 451.8, 2.835, 0.8728, 0.7096 }, { OW_LEAF0, 976.7, 455.4, 2.947, 1.105, 0.3631 }, { OW_LEAF0, 989.3, 441.4, 3.016, 1.061, 0.08516 }, { OW_LEAF1, 1008, 444, 2.44, 1.064, 0.8893 }, { OW_LEAF1, 1004, 440, 2.284, 0.8425, 0.08033 }, { OW_LEAF1, -5.829, 459.9, 0.4391, 1.106, 0.4969 }, { OW_LEAF0, -12.93, 460, -0.2843, 0.9473, 0.7561 }, { OW_LEAF0, -7.625, 451.4, -0.2479, 1.048, 0.08453 }, { OW_LEAF0, 9.007, 454.9, 0.3833, 1.113, 0.6122 }, { OW_LEAF2, 19.81, 447.9, 0.9502, 1.083, 0.7128 } };
enum { OW_W_THRESHOLD, OW_W_MIX, OW_W_ATTACK, OW_W_HOLD, OW_W_RELEASE, OW_W_LENGTH, OW_W_CHOP };
enum { OH_CLOUD, OH_HARE, OH_DORM, OH_SNAIL, OH_MOON, OH_FLAGS, OH_TAG };
#define OW_INK 0x1b1a4affu
#define OW_KEPT 32
static const ink_row OW_ROW[NG_ROWS] = { { 0.0001, 5, 1, 0 }, { 0.0001, 5, 1, 0 }, { 0.0001, 5, 1, 0 }, { -60, 0, 0, 0 }, { -12, 0, 0, 0 }, { 0, 1, 0, 0 }, { 20, 20000, 1, 0 }, { 20, 20000, 1, 0 }, { 0, 1, 0, 0 }, { 0, 7, 0, 1 }, { 0.05, 1, 0, 0 }, { 0.5, 80, 1, 0 }, { -90, 0, 0, 0 }, { 0, 1, 0, 0 }, { -24, 12, 0, 0 } };
typedef struct { float y, f; } ow_moth;
typedef struct {
  int woke, n; float t, beat, acc, open[2], lit[2], in, out, length, chop, mix, leaf, was, ear, ear_speed, tilt, tilt_speed, wing, look, star, rise, gate, wiggle, flag[16], heard[2][OW_KEPT];
  ow_moth moth[2][7]; } ow_seen;

static float ow_y(float db) { return 66 + in1(-db / 60) * 300; }
static float ow_ease(float t) { t = in1(t); return t * t * (3 - 2 * t); }
/* a piece where it was cut, on the sheet as it lies */
static void ow_at(agm_list *to, int what, float x, float y) { const float *b = OW_BOX[what]; agm_picture(to, what, b[0] + x, b[1] + y, b[2], b[3], 1); }
/* a piece that is taken by its own point (ox, oy), put at (x, y), turned by r and grown w and h times (w less than 0: turned over) */
static void ow_put(agm_list *to, int what, float ox, float oy, float x, float y, float r, float w, float h, float seen) {
  const float *b = OW_BOX[what]; agm_draw *m = agm_move(to, x, y, r * 360 / TAU); m->w = w; m->h = h; agm_picture(to, what, b[0] - ox, b[1] - oy, b[2], b[3], seen); agm_back(to);
}
static void ow_leaves(agm_list *to, const ow_seen *s, const ow_leaf *l, int n) { for (int i = 0; i < n; i++, l++) ow_put(to, l->what, 440, 235, l->x, l->y, l->turn + 0.10f * sinf(s->t * (0.7f + l->sway * 0.5f) + l->sway * 6) + 0.05f * s->leaf * sinf(s->t * 9 + l->sway * 9), l->size, l->size, 1); }
/* a round window at (x, y) */
static void ow_hole(agm_list *to, float x, float y, float r) { const int first = to->corners; for (int i = 0; i < 16; i++) agm_corner(to, x + r * cosf((float)i * TAU / 16), y + r * sinf((float)i * TAU / 16)); agm_window(to, first)->flags = AGM_SMOOTH; }
/* the other side of a thing that is the same on both */
static void ow_over(agm_list *to, int over) { agm_draw *m = agm_move(to, over ? 1000 : 0, 0, 0); m->w = over ? -1 : 1; }

static void ow_owl(agm_list *to, ow_seen *s, const agm_look *now) {
  const float T = s->t, op = (s->open[0] + s->open[1]) / 2, br = 1 + 0.008f * sinf(T * 1.5f) + 0.006f * op;
  ow_at(to, OW_BOUGH, 0, 0); ow_leaves(to, s, OW_BACK, (int)(sizeof OW_BACK / sizeof *OW_BACK));
  { agm_draw *m = agm_move(to, 500, 452, 0); m->w = 1 / powf(br, 0.4f); m->h = br; agm_move(to, -500, -452, 0); } ow_at(to, OW_BODY, 0, 0);
  for (int e = 0; e < 2; e++) { ow_over(to, e); ow_put(to, OW_WING, 360, 268, 360, 268, 0.03f + 0.13f * s->wing + 0.02f * sinf(T * 1.5f + (float)e), 1, 1, 1); agm_back(to); }
  agm_back(to); agm_back(to); ow_at(to, OW_FEET, 0, 0);
  agm_move(to, 500, 300, s->tilt * 360 / TAU); agm_move(to, -500, -300 - 700 * (br - 1), 0);
  for (int e = 0; e < 2; e++) { ow_over(to, e); ow_put(to, OW_EAR, 330, 130, 330, 130, -0.5f * s->ear + 0.03f * sinf(T * 1.1f + (float)e * 2), 1, 1, 1); agm_back(to); }
  for (int e = 0; e < 2; e++) {
    const float u = e ? 579 : 421, w = 196, g = 0.78f + 0.42f * s->lit[e], o = in1(s->open[e]); ow_hole(to, u, w, 68); ow_put(to, OW_IRIS, 500, 235, u, w, 0.06f * sinf(T * 0.4f) + 0.12f * s->lit[e], 1, 1, 1);
    ow_put(to, OW_PUPIL, 500, 235, u - 8 * s->look * (now->playing ? 1 : 0.2f) + 2 * sinf(T * 0.37f), w + 9 * (0.55f - s->look) + 1.5f * sinf(T * 0.53f), 0, g, g, 1);
    ow_put(to, OW_LID, 500, 235, u, w + 13 - 150 * o, 0, 1, 1, 1); ow_put(to, OW_LID, 500, 235, u, w + 62 + 92 * o, 0, 1, -1, 1); agm_back(to);
  }
  ow_at(to, OW_HEAD, 0, 0); ow_put(to, OW_TUFT, 500, 150, 500, 150 + 1.2f * sinf(T * 1.5f), 0.02f * sinf(T * 0.9f) - 0.1f * s->ear, 1, 1 + 0.06f * op, 1); ow_put(to, OW_BEAK, 500, 232, 500, 232, 0, 1, 1 + 0.05f * s->lit[0], 1);
  agm_back(to); agm_back(to); ow_leaves(to, s, OW_FRONT_LEAVES, (int)(sizeof OW_FRONT_LEAVES / sizeof *OW_FRONT_LEAVES));
}

static void ow_moths(agm_list *to, ow_seen *s, const agm_look *now) {
  for (int side = 0; side < 2; side++) for (int k = 0; k < 7; k++) {
    ow_moth *m = &s->moth[side][k]; const float K = (float)k, x = (side ? 762 : 24) + K * 36, level = s->heard[side][(s->n - (int)(0.5f + K * 2.6f) + OW_KEPT) % OW_KEPT], goal = ow_y(level * 60 - 60), r = 0.9f + 0.25f * (float)(k * (side ? 53 : 37) % 5) / 4;
    near(&m->y, goal, now, goal < m->y ? 0.075f : 0.22f); const float loud = in1((366 - m->y) / 300); if (!now->calm) m->f = fmodf(m->f + now->step * (1.1f + 6.2f * loud), TAU);
    const float open = loud < 0.03f ? 0.34f : 0.45f + 0.55f * fabsf(sinf(m->f + K * 0.8f)), y = m->y + (loud > 0.03f ? 2.2f * sinf(s->t * 3 + (K + (float)side * 3) * 1.7f) : 0), z = r * (0.92f + 0.25f * loud);
    for (int f = 0; f < 2; f++) ow_put(to, OW_MOTHWING, 498, 235, x, y, f ? 0.12f : -0.12f, (f ? -open : open) * z, z, 1);
    ow_put(to, OW_MOTHBODY, 500, 235, x, y, 0, z, z, 1);
  }
}

/* one sheet of the hill: a soft dark edge behind it, its colour, and the light on its rim. i: how far in front */
static void ow_sheet(ink *q, const float *X, float top, int i, uint32_t c, float deep, uint32_t rim) {
  const float I = (float)i, e = I * 9, t = top + I * 19, x0 = X[0] + e * 1.3f, x1 = X[1] + e * 0.5f, x2 = X[2] - e * 0.5f, x3 = X[3] - e * 1.6f; agm_list *to = q->to;
  ink_begin(q); ink_to(q, x0, 628); for (int k = 0; k <= 12; k++) { const float u = (float)k / 12; ink_to(q, mixf(x0, x1, u), mixf(612, t, ow_ease(u))); } for (int k = 0; k <= 14; k++) { const float u = (float)k / 14; ink_to(q, mixf(x2, x3, u), mixf(t, 612, 1 - powf(1 - u, 2.2f))); } ink_to(q, x3, 628);
  const int first = q->first, n = to->corners - first; static const float S[3] = { 2.4f, 1.5f, 0.7f };
  for (int k = 0; k < 3; k++) ink_line(q, deep * S[k], 0x04041621u)->flags |= AGM_CLOSED;
  ink_fill(q, c); agm_window(to, first)->j = n; { agm_draw *l = agm_line(to, first, 2.6f, faint(rim, 0.34f)); l->j = n; l->flags |= AGM_CLOSED; } agm_back(to);
}
static float ow_string(float x) { return 484 + 30 * sinf((x - 536) / 442 * TAU / 2); }
/* the rhythms of module.c, as places in a bar: how many steps, and which of them let through */
static const struct { int steps, n; unsigned char at[16]; } OW_BAR[8] = { { 16, 8, { 0, 2, 4, 6, 8, 10, 12, 14 } }, { 16, 16, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 } }, { 12, 12, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } }, { 16, 4, { 2, 6, 10, 14 } },
  { 16, 12, { 0, 2, 3, 4, 6, 7, 8, 10, 11, 12, 14, 15 } }, { 16, 5, { 0, 3, 6, 9, 12 } }, { 16, 6, { 0, 3, 6, 8, 11, 14 } }, { 16, 11, { 0, 1, 2, 4, 6, 7, 8, 10, 12, 13, 14 } } };
static void ow_garland(ink *q, ow_seen *s, const agm_look *now) {
  agm_list *to = q->to; const float T = s->t, place = (s->beat - 4 * floorf(s->beat / 4)) / 4; int p = (int)(now->row[NG_PATTERN] + 0.5f); p = p < 0 ? 0 : p > 7 ? 7 : p; static const uint32_t C[4][2] = { { 0xe5566dffu, 0xffb3a6ffu }, { 0xf19a4bffu, 0xffe0a0ffu }, { 0x4fb6a8ffu, 0xb8f2dcffu }, { 0x8c7beaffu, 0xd6ccffffu } };
  for (int k = 0; k < 3; k++) { ink_begin(q); for (int x = 476; x <= 1018; x += 16) ink_to(q, (float)x, ow_string((float)x) + (k == 0 ? 5 : k == 1 ? 4 : 0)); ink_line(q, k == 0 ? 6 : k == 1 ? 4 : 3, k == 0 ? 0x04041629u : k == 1 ? 0x0404164du : 0xf2d9a6ffu); }
  for (int i = 0; i < OW_BAR[p].n; i++) {
    const float steps = (float)OW_BAR[p].steps, a = (float)OW_BAR[p].at[i] / steps, b = i + 1 < OW_BAR[p].n ? (float)OW_BAR[p].at[i + 1] / steps : 1 + (float)OW_BAR[p].at[0] / steps, len = (b - a) * s->length, x = 536 + a * 442, w = maxf(5, len * 442 - 3);
    const int here = now->playing && place >= a && place < a + len; near(&s->flag[i], here ? 1 : 0, now, 0.05f); const float o = s->flag[i], h = (20 + 50 * s->chop) * (1 + 0.14f * o), tip = minf(12, w * 0.4f); const uint32_t *c = C[(int)(a * 4)];
    const ink_sheet was = q->m; sheet_move(q, x, ow_string(x + w / 2) + 1); sheet_turn(q, 0.05f * sinf(T * 1.7f + (float)i) * (1 - o) + 0.10f * o * sinf(T * 13)); q->seen = 0.45f + 0.55f * in1(s->chop * 1.4f + 0.1f);
    for (int k = 0; k < 4; k++) { static const float D[4][3] = { { 3, 7, 3 }, { 2.5f, 5, 1.5f }, { 2, 4, 0 }, { 0, 0, 0 } }; const float X = D[k][0], Y = D[k][1], e = D[k][2]; ink_begin(q); ink_to(q, X - e, Y); ink_to(q, X + w + e, Y); ink_to(q, X + w + e, Y + h + e); ink_to(q, X + w / 2, Y + h - tip + e); ink_to(q, X - e, Y + h + e); ink_fill(q, k < 3 ? 0x04041626u : c[0]); }
    ink_box(q, w * 0.14f, 3, w * 0.72f, h * 0.55f, faint(c[1], 0.25f + 0.6f * o)); q->seen = 1; q->m = was;
  }
  const float bx = 536 + place * 442, hop = fabsf(sinf(s->beat * TAU)); if (now->playing) ow_put(to, OW_BIRD, 500, 252, bx, ow_string(bx) + 2 - 11 * hop, -0.10f * hop, 0.9f, 0.9f, 1); else ow_put(to, OW_BIRD, 500, 252, 520, ow_string(536) + 2, 0, 0.9f, 0.9f, 1);
  ink_bead(q, now, OH_FLAGS, 990, ow_string(990) + 1, 0, OW_INK); agm_handle(to, OH_FLAGS, 526, 470, 474, 112, NG_LENGTH, NG_CHOP);
}

static void ow_draw(void *keep, const agm_look *now, agm_list *to) {
  ow_seen *s = (ow_seen *)keep; ink pen = ink_on(to), *q = &pen; const float dt = now->step, *view = now->view;
#define HOLD(handle, which, row, right, up) ink_hold(now, to, OW_ROW, handle, which, row, right, up)
  const float cloud = HOLD(OH_CLOUD, 0, NG_THRESHOLD, 0, 300), attack = HOLD(OH_HARE, 0, NG_ATTACK, 130, 0), hold = HOLD(OH_DORM, 0, NG_HOLD, 130, 0), release = HOLD(OH_SNAIL, 0, NG_RELEASE, 150, 0);
  near(&s->mix, HOLD(OH_MOON, 0, NG_MIX, -190, 0), now, 0.05f); near(&s->length, row_of(&OW_ROW[NG_LENGTH], HOLD(OH_FLAGS, 0, NG_LENGTH, 300, 0)), now, 0.05f); near(&s->chop, HOLD(OH_FLAGS, 1, NG_CHOP, 0, -90), now, 0.05f);
#undef HOLD
  ink_beat(&s->beat, now); if (!now->calm) s->t = fmodf(s->t + dt, 100 * TAU); const float T = s->t;
  /* what the module says: how far open each side is, what comes in and what is let out, and the last third of a second of both */
  for (int c = 0; c < 2; c++) { near(&s->open[c], view[NG_SEEN_OPEN + c], now, 0.085f); near(&s->lit[c], view[NG_SEEN_THROUGH + c], now, 0.16f); }
  const float in = view[NG_SEEN_IN], loud = maxf(view[NG_SEEN_THROUGH], view[NG_SEEN_THROUGH + 1]), out = loud > 0 ? in1((44 * loud + 10) / 60) : 0; near(&s->in, in, now, in > s->in ? 0.03f : 0.16f); near(&s->out, out, now, out > s->out ? 0.03f : 0.16f);
  s->acc = minf(s->acc + dt, 0.3f); if (!s->woke || now->calm) { for (int i = 0; i < OW_KEPT; i++) { s->heard[0][i] = in; s->heard[1][i] = out; } } while (s->acc >= 0.01f) { s->acc -= 0.01f; s->n = (s->n + 1) % OW_KEPT; s->heard[0][s->n] = in; s->heard[1][s->n] = out; }
  near(&s->leaf, s->out, now, 0.25f); near(&s->wing, s->out, now, 0.10f); near(&s->look, s->in, now, 0.12f);
  /* its ears fly up as it opens its eyes, and its head nods with the bar: both on springs */
  const float op = (s->open[0] + s->open[1]) / 2, up = s->woke ? op - s->was : 0; s->was = op; if (up > 0.02f) s->ear_speed += up * 9;
  if (now->calm) s->ear = s->ear_speed = s->tilt = s->tilt_speed = 0;
  else { const float h = minf(dt, 0.1f) / 4, want = now->playing ? 0.018f * sinf(s->beat * TAU / 4) - 0.030f * (s->in - 0.5f) : 0.012f * sinf(T * 0.6f); for (int k = 0; k < 4; k++) { s->ear_speed += (-s->ear * 190 - s->ear_speed * 15) * h; s->ear += s->ear_speed * h; s->tilt_speed += ((want - s->tilt) * 60 - s->tilt_speed * 11) * h; s->tilt += s->tilt_speed * h; } }

  agm_picture(to, OW_SKY, -14 + 6 * sinf(T * 0.11f), -9 + 3 * sinf(T * 0.17f), 1028, 658, 1);
  const float mx = 846, my = 104 + 2 * sinf(T * 0.5f); ow_put(to, OW_MOON, 500, 235, mx, my, 0.05f * sinf(T * 0.2f), 0.9f, 0.9f, 1); ow_hole(to, mx, my, 67.2f); ow_put(to, OW_SHADE, 500, 235, mx - s->mix * 136.8f, my + s->mix * 9, 0, 0.918f, 0.918f, 1); agm_back(to);
#define WIDE(n, X, Y) do { const float *b_ = OW_BOX[n]; agm_picture(to, n, b_[0] - 20 + (X), b_[1] + (Y), b_[2] + 40, b_[3] * 1.03f, 1); } while (0)
  WIDE(OW_HILL0, 5 * sinf(T * 0.13f), 2 * sinf(T * 0.21f)); WIDE(OW_HILL1, 7 * sinf(T * 0.16f + 1), 2 * sinf(T * 0.27f + 1));
  ow_owl(to, s, now); ow_moths(to, s, now);
  { const float x = 130 + 3 * sinf(T * 0.4f), y = ow_y(cloud * 60 - 60); ow_put(to, OW_CLOUD, 500, 235, x, y + 14, 0, agm_held(now, OH_CLOUD) ? 1.02f : 1, 1, 1); /* the cloud: everything under it stays asleep */
    ink_bead(q, now, OH_CLOUD, x - 102, y + 22, 0, OW_INK); ink_word(q, OW_W_THRESHOLD, x + 2, y + 24, 16, 0x2c2b66ffu, 0, AGM_RIGHT); ink_value(q, NG_THRESHOLD, x + 12, y + 24, 19, OW_INK, 0, 0); agm_handle(to, OH_CLOUD, 6, y - 16, 250, 62, NG_THRESHOLD, -1); }
  ink_word(q, OW_W_MIX, mx - 4, 196, 17, 0xffe3b0ffu, OW_INK, AGM_RIGHT); ink_value(q, NG_MIX, mx + 4, 196, 18, 0xffe3b0ffu, OW_INK, 0); ink_bead(q, now, OH_MOON, mx, my + 50, 0, OW_INK); agm_handle(to, OH_MOON, 776, 34, 140, 186, NG_MIX, -1);

  /* below the branch: the hill is how the gate opens, stays and shuts */
  WIDE(OW_HILL2, 5 * sinf(T * 0.2f + 2), 104);
#undef WIDE
  const float X0 = 18, X1 = X0 + 78 + 74 * attack, X2 = X1 + 74 + 62 * hold, X3 = X2 + 84 + 104 * release, top = 512, X[4] = { X0, X1, X2, X3 };
  ow_sheet(q, X, top, 0, 0x8a3f6effu, 8, 0xf6a6c4ffu); ow_sheet(q, X, top, 1, 0xc25a62ffu, 6, 0xffc0a8ffu); ow_sheet(q, X, top, 2, 0xee8a55ffu, 5, 0xffd9a8ffu);
  { /* where the gate is on that hill now */
    const float g = in1(view[65]); if (g > s->gate + 0.002f) s->rise = 1; else if (g < s->gate - 0.002f) s->rise = 0; s->gate = g; float lo = 0, hi = 1; for (int i = 0; i < 12; i++) { const float m = (lo + hi) / 2; if (ow_ease(m) < g) lo = m; else hi = m; }
    const float x = g > 0.985f ? mixf(X1, X2, 0.5f) : s->rise > 0.5f ? mixf(X0, X1, lo) : mixf(X2, X3, 1 - powf(g, 1 / 2.2f)), y = mixf(612, top, g); near(&s->star, x, now, 0.05f);
    const float ax = mixf(X0, X1, 0.55f), ay = mixf(612, top, ow_ease(0.55f)), hx = (X1 + X2) / 2, rx = mixf(X2, X3, 0.46f), ry = mixf(top, 612, 1 - powf(0.54f, 2.2f));
#define HOP(h) (agm_held(now, h) && !now->calm ? -5 * fabsf(sinf(T * 9)) : 0)
    ow_put(to, OW_HARE, 500, 252, ax, ay - 6 + HOP(OH_HARE), -0.42f * in1((612 - top) / (X1 - X0)), 1.02f, 1.02f, 1); ow_put(to, OW_DORM, 505, 252, hx, top + 2 + HOP(OH_DORM), 0, 1, 1 + 0.03f * sinf(T * 1.2f), 1); ow_put(to, OW_SNAIL, 500, 252, rx, ry - 1 + HOP(OH_SNAIL), 0.24f, 0.96f, 0.96f, 1);
    ow_put(to, OW_STAR, 500, 235, s->star, y - 62 * (g > 0.985f ? 1 : 0.2f + 0.8f * g) - 6, T * 0.5f * (g > 0.01f ? 1 : 0), 0.55f + 0.35f * g, 0.55f + 0.35f * g, 1);
    ink_bead(q, now, OH_HARE, ax - 10, ay - 20 + HOP(OH_HARE), 0, OW_INK); ink_bead(q, now, OH_DORM, hx + 10, top - 10 + HOP(OH_DORM), 0, OW_INK); ink_bead(q, now, OH_SNAIL, rx - 2, ry - 24 + HOP(OH_SNAIL), 0, OW_INK);
#undef HOP
    agm_handle(to, OH_HARE, ax - 34, ay - 56, 68, 66, NG_ATTACK, -1); agm_handle(to, OH_DORM, hx - 34, top - 46, 68, 66, NG_HOLD, -1); agm_handle(to, OH_SNAIL, rx - 36, ry - 58, 72, 70, NG_RELEASE, -1);
    ow_garland(q, s, now); ow_at(to, OW_FRONT, 0, 6);
    const float l0 = maxf(40, ax), l1 = maxf(hx, l0 + 82), l2 = maxf(rx, l1 + 82), at[5] = { l0, l1, l2, 578, 940 }; static const int R[5] = { NG_ATTACK, NG_HOLD, NG_RELEASE, NG_LENGTH, NG_CHOP };
    for (int i = 0; i < 5; i++) { ink_word(q, OW_W_ATTACK + i, at[i], 605, 16, 0xbfebddffu, OW_INK, AGM_CENTER); ink_value(q, R[i], at[i], 625, 17, 0xfff3daffu, OW_INK, AGM_CENTER); }
  }
  ow_put(to, OW_TAG, 500, 235, 758, 612, 0.012f * sinf(T * 0.8f), 1, 1, 1); ink_value(q, NG_PATTERN, 764, 614, 18, 0x5a2c4cffu, 0, AGM_CENTER); agm_handle(to, OH_TAG, 668, 584, 186, 56, NG_PATTERN, -1)->flags = AGM_STEPS; s->woke = 1;
}
#endif
