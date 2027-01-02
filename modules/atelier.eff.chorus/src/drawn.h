/* drawn.h - the Chorus's face, drawn by the module (agm.h, "A face the module draws itself").
 *
 * Line art at night. Every wolf on the ridge is a voice, three or six. The curtain of northern light over it sways as far as that voice is
 * late or early just then, and shines as loud as it sounds (view 65..118, src/face.h); the wolf lifts its head as far. Bright hangs the
 * curtains from a star on a string, Mix fills the moon, and a boat on the lake rocks as far (Depth) and as fast (Speed) as the voices
 * sway. On the shore: paw prints (Voices), two tents (Width), geese that lose their places (Drift), a fish and its wave (Vibrato),
 * the ground that stays dry (Dry below) and a camp fire (Level).
 * SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky). */
#ifndef CH_DRAWN_H
#define CH_DRAWN_H
#include "ink.h"

enum { NL_SKY };
enum { NW_BRIGHT, NW_MIX, NW_SPEED, NW_DEPTH, NW_VOICES, NW_WIDTH, NW_DRIFT, NW_VIBRATO, NW_LOW, NW_LEVEL };
enum { NH_STAR, NH_MOON, NH_BOAT, NH_PAWS, NH_TENTS, NH_GEESE, NH_FISH, NH_MOUND, NH_FIRE };
#define NL_INK 0x08101fffu
#define NL_CRM 0xf1f7eeffu
#define NL_DIM 0x8fb6c8ffu
#define NL_BLUE 0x58d9ffffu
#define NL_SEA 0x8fd6c8ffu
#define NL_ROSE 0xff7fc4ffu
#define NL_Y 386.0f                                                                  /* the ridge */
#define NL_LAKE 452.0f
static const uint32_t NL_VOICE[6] = { 0x5cf2b8ffu, 0x58d9ffffu, 0xb78cffffu, 0xf9f07affu, 0xff7fc4ffu, 0x7fa8ffffu };
static const ink_row NL_ROW[CH_ROWS] = { { 1, 5, 0, 0 }, { 0.1, 1, 1, 0 }, { 0, 60, 0, 0 }, { 0, 1, 0, 0 }, { 20, 500, 1, 0 }, { 1000, 16000, 1, 0 }, { 0, 1, 0, 1 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { -24, 12, 0, 0 } };
typedef struct { float t, ph, six, bright, mix, speed, depth, width, drift, vib, low, level, on[6], pos[6], head[6]; } nl_seen;

static float nl_x(int i, float six) { static const float P[6] = { 0, -1, 1, -2, 2, 3 }; return mixf(500 + P[i] * 205, 500 + (P[i] - 0.5f) * 140, six); }
static float nl_ridge(float x) { return NL_Y - 16 * sinf(x * 0.006f + 1) - 9 * sinf(x * 0.017f); }
static void nl_name(ink *q, int word, int row, float x, float y) { ink_word(q, word, x, y, 16, NL_DIM, NL_INK, AGM_CENTER); ink_value(q, row, x, y + 20, 18, NL_CRM, NL_INK, AGM_CENTER); }

/* one thread of a curtain: it stands at (x0, y0) and is bent to (x2, y2), brightest just over the ground */
static void nl_thread(ink *q, uint32_t c, float seen, float x0, float y0, float x1, float y1, float ax, float ay, float x2, float y2) {
  static const float at[4] = { 0, 0.16f, 0.62f, 1 }, light[4] = { 0, 0.90f, 0.44f, 0 };
  for (int s = 0; s < 3; s++) {
    float px[3], py[3]; const int n = s == 0 ? 2 : 3;
    for (int k = 0; k < n; k++) { const float t = mixf(at[s], at[s + 1], (float)k / (float)(n - 1)), u = 1 - t; px[k] = u * u * u * x0 + 3 * u * u * t * x1 + 3 * u * t * t * ax + t * t * t * x2; py[k] = u * u * u * y0 + 3 * u * u * t * y1 + 3 * u * t * t * ay + t * t * t * y2; }
    ink_begin(q); for (int k = 0; k < n; k++) ink_to(q, px[k] - 1.25f, py[k]); for (int k = n - 1; k >= 0; k--) ink_to(q, px[k] + 1.25f, py[k]);
    ink_run(q, faint(c, seen * light[s]), px[0], py[0], faint(c, seen * light[s + 1]), px[n - 1], py[n - 1])->flags |= AGM_ADD;
  }
}

/* a wolf that sits and howls. One line goes round all its parts: first every part's line, then every part's fill over it */
static void nl_wolf(ink *q, float x, float y, uint32_t c, float h, float z, int n, float T) {
  const float d = n % 2 ? -1 : 1, A = 0.34f - 1.02f * h - 0.05f * sinf(T * 1.1f + (float)n), tail = 5 * sinf(T * 1.5f + (float)n); const ink_sheet was = q->m; int from[7];
  sheet_move(q, x, y); sheet_grow(q, z * d * 1.2f, z * 1.2f); const ink_sheet body = q->m; sheet_move(q, 9, -50); sheet_turn(q, A); const ink_sheet head = q->m;
  from[0] = q->to->corners; q->m = body; ink_to(q, -18, -2); ink_curve(q, -18, -2, -44, 4, -56, -10, -50, -30 + tail, 6); ink_curve(q, -50, -30 + tail, -40, -20, -32, -18, -16, -16, 5);
  from[1] = q->to->corners; ink_to(q, -23, 0); ink_curve(q, -23, 0, -32, -26, -12, -36, -4, -56, 6); ink_to(q, 18, -50); ink_curve(q, 18, -50, 22, -34, 15, -20, 15, 0, 5);
  from[2] = q->to->corners; q->m = head; ink_to(q, -9, -6); ink_to(q, -15, -25); ink_to(q, 1, -12);
  from[3] = q->to->corners; ink_to(q, -1, -9); ink_to(q, 1, -28); ink_to(q, 11, -9);
  from[4] = q->to->corners; ink_to(q, -13, 2); ink_curve(q, -13, 2, -13, -14, 6, -16, 14, -8, 7); ink_to(q, 33, -3); ink_bend(q, 33, -3, 36, 1, 32, 3, 3); ink_to(q, 10, 4); ink_to(q, -4, 12);
  from[5] = q->to->corners; sheet_turn(q, 0.06f + 0.55f * h); ink_to(q, 0, 2); ink_to(q, 25, 3); ink_bend(q, 25, 3, 25, 8, 18, 9, 3); ink_to(q, -3, 12);
  from[6] = q->to->corners; q->m = body;
  for (int i = 0; i < 6; i++) { agm_draw *l = agm_line(q->to, from[i], 4.2f * sheet_size(q), faint(c, q->seen)); l->j = from[i + 1] - from[i]; l->flags |= AGM_CLOSED; }
  for (int i = 0; i < 6; i++) agm_shape(q->to, from[i], faint(0x0e2038ffu, q->seen))->j = from[i + 1] - from[i];
  LINE(q, 1.9f, c, 3, 0, 5, -17); LINE(q, 1.7f, c, -14, -1, -5, -13, -8, -22); LINE(q, 1.6f, c, 2, -40, 6, -33, 9, -39, 13, -31);
  q->m = head; if (h > 0.3f) LINE(q, 2, c, 6, -6, 9, -4, 12, -5); else ink_oval(q, 9, -5, 2, 2, 0, NL_CRM, 0);
  ink_oval(q, 33, -1, 2.8f, 2.8f, 0, c, 0); q->m = was;
}

static void nl_shore(ink *q, nl_seen *s, const agm_look *now) {
  const float Y = 556, T = s->t; agm_list *to = q->to; const ink_sheet was = q->m;
  LINE(q, 2, NL_SEA, 0, 515, 1000, 515); ink_box(q, 0, 516, 1000, 130, NL_INK);
  { const float x = 92; /* Voices: paw prints, three or six */
    for (int i = 0; i < 6; i++) { const float px = x - 36 + 36 * (float)(i % 3), py = Y - 16 + 28 * (float)(i / 3); q->seen = i < 3 ? 1 : mixf(0.16f, 1, s->six); ink_oval(q, px, py + 4, 7, 5.6f, 0, NL_VOICE[i], 0); for (int k = 0; k < 4; k++) ink_oval(q, px - 8.4f + 5.6f * (float)k, py - 5 - (k % 3 ? 3 : 0), 2.3f, 3.2f, 0, NL_VOICE[i], 0); }
    q->seen = 1; nl_name(q, NW_VOICES, CH_VOICE, x, 600); agm_handle(to, NH_PAWS, 30, 520, 124, 116, CH_VOICE, -1)->flags = AGM_STEPS; }
  { const float x = 262, d = mixf(17, 52, s->width); /* Width: two tents move apart */
    for (int e = -1; e <= 1; e += 2) { const float X = x + (float)e * d; const uint32_t c = e < 0 ? NL_BLUE : NL_ROSE; ink_begin(q); ink_to(q, X - 22, Y + 20); ink_to(q, X, Y - 22); ink_to(q, X + 22, Y + 20); ink_both(q, 0x1b2a48ffu, 2.5f, c); LINE(q, 2.2f, c, X - 6, Y + 20, X, Y - 22, X + 7, Y + 20); LINE(q, 1.8f, NL_CRM, X, Y - 22, X, Y - 32); }
    ink_bead(q, now, NH_TENTS, x + d, Y + 6, 0, NL_INK); nl_name(q, NW_WIDTH, CH_WIDTH, x, 600); agm_handle(to, NH_TENTS, x - 74, 520, 148, 116, CH_WIDTH, -1); }
  { const float x = 432; /* Drift: geese that lose their places */
    for (int i = 0; i < 7; i++) { const float u = (float)i, k = u - 3, a = k * 17 + s->drift * 20 * sinf(T * 0.9f + u * 2.3f), b = fabsf(k) * 9 - 16 + s->drift * 17 * cosf(T * 0.7f + u * 1.7f), w = 6 + 5 * sinf(T * 5 + u); LINE(q, 2.4f, NL_CRM, x + a - 11, Y + b - w, x + a, Y + b, x + a + 11, Y + b - w); if (i == 3) ink_bead(q, now, NH_GEESE, x + a, Y + b + 4, 0, NL_INK); }
    nl_name(q, NW_DRIFT, CH_DRIFT, x, 600); agm_handle(to, NH_GEESE, x - 74, 520, 148, 116, CH_DRIFT, -1); }
  { const float x = 602, a = 3 + 20 * s->vib, ph = s->ph * 1.6f; /* Vibrato: a fish, and the wave it swims */
#define WAVE(u) (Y - 2 + a * sinf((u) * TAU * 1.25f - ph))
    ink_begin(q); for (int i = 0; i <= 30; i += 2) ink_to(q, x - 66 + 3 * (float)i, WAVE((float)i / 40)); ink_line(q, 2.4f, NL_BLUE)->flags |= AGM_SMOOTH;
    sheet_move(q, x + 38, WAVE(0.80f)); sheet_turn(q, atan2f(WAVE(0.86f) - WAVE(0.74f), 16) * 0.8f);
    ink_begin(q); ink_to(q, -14, 0); ink_bend(q, -14, 0, 4, -17, 24, 0, 8); ink_bend(q, 24, 0, 4, 17, -14, 0, 8); ink_to(q, -25, -10); ink_to(q, -21, 0); ink_to(q, -25, 10); ink_both(q, 0x2a2a48ffu, 2.6f, 0xffb86bffu);
    ink_oval(q, 13, -3, 2.2f, 2.2f, 0, NL_CRM, 0); q->m = was; ink_bead(q, now, NH_FISH, x + 38, WAVE(0.80f), 0, NL_INK); nl_name(q, NW_VIBRATO, CH_VIBRATO, x, 600); agm_handle(to, NH_FISH, x - 74, 520, 148, 116, CH_VIBRATO, -1); }
#undef WAVE
  { const float x = 762, p = s->low, t = 44 * p; /* Dry below: how much of the low sound stays on the ground */
    ink_begin(q); ink_to(q, x - 56, Y + 20); ink_bend(q, x - 56, Y + 20, x - 50, Y + 14 - t, x - 12, Y + 10 - t, 7); ink_bend(q, x - 12, Y + 10 - t, x + 34, Y + 8 - t, x + 56, Y + 20, 7); ink_both(q, 0x12263fffu, 2.5f, NL_SEA);
    for (int i = 0; i < 4; i++) { const float u = (float)i / 4, h = Y + 14 - 38 * p * (1 - u * 0.8f); if (p > u * 0.9f) LINE(q, 1.6f, NL_SEA, x - 30 + u * 12, h, x + 12 - u * 8, h - 1); }
    for (int e = 0; e < 3; e++) LINE(q, 1.8f, NL_SEA, x - 14 + 13 * (float)e, Y + 8 - t, x - 16 + 15 * (float)e, Y - 1 - t);
    ink_bead(q, now, NH_MOUND, x - 2, Y + 8 - t, 0, NL_INK); nl_name(q, NW_LOW, CH_LOW, x, 600); agm_handle(to, NH_MOUND, x - 74, 520, 148, 116, CH_LOW, -1); }
  { const float x = 916, p = s->level, h = 14 + 44 * p; static const uint32_t C[3] = { 0xff7a5effu, 0xffb86bffu, 0xf9f07affu }; static const float Z[3] = { 1, 0.64f, 0.34f }; /* Level: the camp fire */
    for (int i = 0; i < 3; i++) {
      const float z = Z[i], o = 1.4f * (float)i, H = h * z * (1 + 0.09f * sinf(T * 6 + o)), w = (9 + 15 * p) * z + 2, b = Y + 16, tx = x + 3 * sinf(T * 4 + o);
      ink_begin(q); ink_to(q, x - w, b); ink_curve(q, x - w, b, x - w * 1.5f, b - H * 0.5f, x - 3, b - H * 0.6f, tx, b - H, 7); ink_curve(q, tx, b - H, x + w * 0.4f, b - H * 0.6f, x + w * 1.5f, b - H * 0.45f, x + w, b, 7); ink_both(q, i ? 0 : 0x2a1c38ffu, 2.5f, C[i]);
    }
    LINE(q, 3.4f, 0xc58a6affu, x - 27, Y + 22, x + 25, Y + 13); LINE(q, 3.4f, 0xc58a6affu, x + 27, Y + 22, x - 25, Y + 13); ink_bead(q, now, NH_FIRE, x, Y + 17, 0, NL_INK); nl_name(q, NW_LEVEL, CH_LEVEL, x, 600); agm_handle(to, NH_FIRE, x - 74, 520, 148, 116, CH_LEVEL, -1); }
}

static void nl_draw(void *keep, const agm_look *now, agm_list *to) {
  nl_seen *s = (nl_seen *)keep; ink pen = ink_on(to), *q = &pen; const float dt = now->step; const ink_sheet flat = q->m;
#define HOLD(handle, which, row, right, up) ink_hold(now, to, NL_ROW, handle, which, row, right, up)
  near(&s->bright, HOLD(NH_STAR, 0, CH_BRIGHT, 0, 196), now, 0.05f); near(&s->mix, HOLD(NH_MOON, 0, CH_MIX, 0, 208), now, 0.05f); near(&s->speed, HOLD(NH_BOAT, 0, CH_SPEED, 540, 0), now, 0.05f); near(&s->depth, HOLD(NH_BOAT, 1, CH_DEPTH, 0, 150), now, 0.05f);
  near(&s->width, HOLD(NH_TENTS, 0, CH_WIDTH, 200, 200), now, 0.05f); near(&s->drift, HOLD(NH_GEESE, 0, CH_DRIFT, 200, 200), now, 0.05f); near(&s->vib, HOLD(NH_FISH, 0, CH_VIBRATO, 200, 200), now, 0.05f); near(&s->low, HOLD(NH_MOUND, 0, CH_LOW, 200, 200), now, 0.05f); near(&s->level, HOLD(NH_FIRE, 0, CH_LEVEL, 200, 200), now, 0.05f);
#undef HOLD
  near(&s->six, now->row[CH_VOICE] > 0.5f ? 1 : 0, now, 0.2f);
  if (!now->calm) { s->t = fmodf(s->t + dt, 100 * TAU); s->ph = fmodf(s->ph + dt * TAU * row_of(&NL_ROW[CH_SPEED], s->speed), 5 * TAU); }      /* (every wave goes round whole in that) */
  const float T = s->t, six = s->six, yt = 250 - 196 * s->bright;
  for (int n = 0; n < 6; n++) { float a = 0, b = 0; for (int k = 0; k < CH_STANDS; k++) { const float z = now->view[65 + CH_STANDS * n + k]; a += z; b += z * (float)k; } near(&s->on[n], a, now, 0.10f); near(&s->pos[n], a > 0.01f ? b / a / 4 - 1 : 0, now, 0.05f); const float l = in1(s->on[n] * 1.1f); near(&s->head[n], l > 0.25f ? l : 0, now, 0.09f); }

  agm_picture(to, NL_SKY, 0, 0, 1000, 640, 1);
  { const float x = 868, y = mixf(300, 92, s->mix), r = 40, up = y + r - 80 * s->mix; /* Mix: how full the moon is */
    ink_oval(q, x, y, r * 1.9f, r * 1.9f, 0, 0xfff6cf1au, 0); ink_oval(q, x, y, r * 1.45f, r * 1.45f, 0, 0xfff6cf1au, 0); ink_oval(q, x, y, r, r, 0, 0x22385affu, 0);
    const float a = asinf(maxf(-1, minf(1, (up - y) / (r - 3)))); ink_begin(q); ink_arc(q, x, y, r - 3, r - 3, a, TAU / 2 - a, 24); if (s->mix > 0.01f) ink_fill(q, 0xfff6cfffu);
    ink_oval(q, x, y, r, r, 0, 0xfff6cfffu, 2.6f); ink_oval(q, x - 12, y - 10, 8, 8, 0, 0xb9a66affu, 1.8f); ink_oval(q, x + 12, y + 6, 11, 11, 0, 0xb9a66affu, 1.8f); ink_oval(q, x - 9, y + 17, 5, 5, 0, 0xb9a66affu, 1.8f); }
  /* the curtains: many thin threads that hang from the height Bright sets */
  for (int n = 0; n < 6; n++) {
    const float on = s->on[n], N = (float)n, cx = nl_x(n, six), sway = s->pos[n] * 92; if (on < 0.015f) continue;
    for (int i = 0; i < 34; i++) {
      const float I = (float)i, u = I / 33 * 2 - 1, e = 1 - u * u * 0.92f, x0 = cx + u * 56, base = nl_ridge(x0) - 22, wv = 12 * sinf(u * 3.1f + T * 0.5f + N * 1.3f) + 4 * sinf(u * 4 - T * 0.8f + N), x1 = x0 + sway * 0.35f + wv * 0.5f, x2 = x0 + sway + wv, tp = yt + 26 * sinf(u * 2.3f + N * 1.9f + T * 0.33f) + 18 * fabsf(u), m = (base + tp) / 2, g = sinf(I * 1.1f + N);
      nl_thread(q, NL_VOICE[n], in1(on * 1.05f) * e * (0.7f + 0.3f * g * g), x0, base, x0 + (x1 - x0) * 0.5f, mixf(base, m, 0.7f), x1, m, x2, tp);
    }
  }
  { const float x = 132, y = yt - 4, r = agm_held(now, NH_STAR) ? 21 : 18; /* Bright: a star on a string holds the curtains up */
    LINE(q, 1.6f, NL_DIM, x, y + 20, x - 4 + 4 * sinf(T), mixf(y, NL_Y, 0.5f), x, nl_ridge(x));
    ink_begin(q); for (int k = 0; k < 10; k++) { const float a = (float)k * TAU / 10 + 0.12f * sinf(T * 0.9f), d = k % 2 ? r * 0.48f : r; ink_to(q, x + d * sinf(a), y - d * cosf(a)); } ink_both(q, 0x22385affu, 2.6f, 0xf9f07affu);
    ink_bead(q, now, NH_STAR, x, y, 0, NL_INK); ink_word(q, NW_BRIGHT, x + 30, y - 9, 16, NL_DIM, NL_INK, 0); ink_value(q, CH_BRIGHT, x + 30, y + 11, 18, NL_CRM, NL_INK, 0); agm_handle(to, NH_STAR, x - 32, y - 32, 132, 64, CH_BRIGHT, -1); }
  /* mountains and the ridge */
  static const float M[12][2] = { { 0, 330 }, { 84, 286 }, { 150, 338 }, { 238, 262 }, { 330, 344 }, { 420, 308 }, { 520, 352 }, { 640, 276 }, { 730, 340 }, { 826, 290 }, { 910, 346 }, { 1010, 300 } };
  ink_begin(q); ink_to(q, -10, NL_Y); for (int i = 0; i < 12; i++) ink_to(q, M[i][0], M[i][1]); ink_to(q, 1010, 660); ink_to(q, -10, 660); ink_both(q, 0x0c1a30dbu, 1.8f, 0x4e86a6ffu);
  { ink_begin(q); for (int i = 1; i < 12; i += i == 1 ? 2 : i == 3 ? 4 : 2) { const float x = M[i][0], y = M[i][1]; if (i > 9) break; const float S[10][2] = { { x, y }, { x + 10, y + 26 }, { x + 10, y + 26 }, { x - 4, y + 44 }, { x + 16, y + 14 }, { x + 30, y + 46 }, { x - 16, y + 16 }, { x - 34, y + 50 } }; for (int k = 0; k < 8; k++) ink_to(q, S[k][0], S[k][1]); }
    ink_line(q, 1.2f, 0x4e86a6ffu)->flags |= AGM_PAIRS; }
  ink_begin(q); for (int x = -10; x <= 1010; x += 30) ink_to(q, (float)x, nl_ridge((float)x)); { const int top = to->corners - q->first, at = q->first; ink_to(q, 1010, 660); ink_to(q, -10, 660); ink_fill(q, 0x0b1a30ffu); agm_draw *l = agm_line(to, at, 2.4f, NL_SEA); l->j = top; }
  /* firs, where no wolf sits: every stroke of all of them is one entry */
  ink_begin(q);
  for (int i = 0; i < 17; i++) {
    const float x = (float)(24 + i * 62 + (i * 37) % 23), y = nl_ridge(x), h = (float)(26 + (i * 13) % 5 * 7); int taken = 0;
    for (int n = 0; n < 6; n++) if (fabsf(nl_x(n, six) - x) < 52 && (n < 3 || six > 0.3f)) taken = 1;
    if (taken) continue;
    for (int k = 0; k < 3; k++) { const float w = (float)(4 + k * 4), a = y - h + h * 0.28f * (float)k, b = a + h * 0.28f; ink_to(q, x - w, b); ink_to(q, x, a); ink_to(q, x, a); ink_to(q, x + w, b); }
    ink_to(q, x, y - h * 0.1f); ink_to(q, x, y);
  }
  if (to->corners > q->first + 1) ink_line(q, 1.7f, 0x3e7f86ffu)->flags |= AGM_PAIRS;
  for (int n = 5; n >= 0; n--) { const float there = n < 3 ? 1 : six, x = nl_x(n, six); if (there < 0.03f) continue; q->seen = there; nl_wolf(q, x, nl_ridge(x) + 4, NL_VOICE[n], s->head[n], n < 3 ? 1 : 0.86f, n, T); q->seen = 1; }
  /* the lake, and the lights on it */
  ink_box(q, 0, NL_LAKE, 1000, 200, 0x0a1830ffu); LINE(q, 2, NL_BLUE, 0, NL_LAKE, 1000, NL_LAKE);
  for (int i = 0; i < 6; i++) { const float on = s->on[i]; if (on < 0.03f) continue; for (int k = 0; k < 7; k++) { const float K = (float)k, y = NL_LAKE + 10 + K * 9, w = (46 - K * 4) * (0.5f + 0.5f * on), x = nl_x(i, six) + s->pos[i] * (16 + K * 7) + 5 * sinf(T * 1.3f + K * 1.4f + (float)i); LINE(q, 2.2f, faint(NL_VOICE[i], 0.34f * in1(on) * (1 - K / 8)), x - w, y, x + w, y); } }
  { const float dp = s->depth, x = mixf(230, 770, s->speed), y = NL_LAKE + 34 + 3 * cosf(s->ph); /* Depth and Speed: the boat rocks as far and as fast as the voices sway */
    for (int k = 0; k < 3; k++) { const float K = (float)k, w = 52 + K * 16 + 26 * dp; LINE(q, 1.8f, faint(NL_BLUE, 0.6f - 0.17f * K), x - w, y + 13 + K * 6, x + w, y + 13 + K * 6); }
    sheet_move(q, x, y + 8); sheet_turn(q, (0.05f + 0.36f * dp) * sinf(s->ph));
    ink_begin(q); ink_to(q, -44, -10); ink_to(q, 44, -10); ink_bend(q, 44, -10, 36, 10, 20, 10, 5); ink_to(q, -20, 10); ink_bend(q, -20, 10, -36, 10, -44, -10, 5); ink_both(q, 0x1b2a48ffu, 2.8f, 0xff9e6bffu); LINE(q, 2.8f, 0xff9e6bffu, 0, -10, 0, -66);
    ink_begin(q); ink_to(q, 4, -64); ink_bend(q, 4, -64, 36, -44, 38, -18, 7); ink_to(q, 4, -18); ink_both(q, 0x3a3050ffu, 2.6f, 0xff9e6bffu); ink_begin(q); ink_to(q, -4, -56); ink_to(q, -26, -18); ink_to(q, -4, -18); ink_both(q, 0x2a2a48ffu, 2.2f, 0xffc9a0ffu); ink_bead(q, now, NH_BOAT, 0, -1, 0, NL_INK); q->m = flat;
    ink_word(q, NW_SPEED, x - 66, y - 34, 16, NL_DIM, NL_INK, AGM_RIGHT); ink_value(q, CH_SPEED, x - 66, y - 14, 18, NL_CRM, NL_INK, AGM_RIGHT); ink_word(q, NW_DEPTH, x + 62, y - 34, 16, NL_DIM, NL_INK, 0); ink_value(q, CH_DEPTH, x + 62, y - 14, 18, NL_CRM, NL_INK, 0);
    agm_handle(to, NH_BOAT, x - 52, y - 60, 104, 86, CH_SPEED, CH_DEPTH); }
  nl_shore(q, s, now);
  { const float y = mixf(300, 92, s->mix); ink_bead(q, now, NH_MOON, 868, y + 40, 0, NL_INK); ink_word(q, NW_MIX, 864, y + 64, 16, NL_DIM, NL_INK, AGM_RIGHT); ink_value(q, CH_MIX, 872, y + 64, 18, NL_CRM, NL_INK, 0); agm_handle(to, NH_MOON, 822, y - 46, 92, 118, CH_MIX, -1); }
}
#endif
