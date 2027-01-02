/* drawn.h - the Echo Machine's face, drawn by the module (agm.h, "A face the module draws itself").
 *
 * Neon lines on a night road. The gate in front is what is played now; every gate behind it is the next echo, as far down the road as the
 * echo is late. The light walks from gate to gate as the sound comes back, the left half of each and the right half by itself, and bars
 * of light between them are the sound on its way. The sign on the first echo's gate sets the time, the sun at the end of the road how much
 * comes back. On the shoulder: the machine, a rainbow (Tone), a bolt (Drive), a snake (Wobble), a robot that backs away while one plays
 * (Step Back), a glass (Mix) and two paddles (Ping Pong). view: src/face.h.
 * SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky). */
#ifndef MD_DRAWN_H
#define MD_DRAWN_H
#include "ink.h"

enum { NR_SKY };
enum { NR_MACHINE, NR_TONE, NR_DRIVE, NR_WOBBLE, NR_DUCK, NR_MIX, NR_PING, NR_TIME, NR_REPEATS, NR_ONE, NR_MANY };
enum { NH_SIGN, NH_SUN, NH_MACHINE, NH_TONE, NH_DRIVE, NH_WOBBLE, NH_ROBOT, NH_GLASS, NH_PING };
#define NR_DARK 0x120a30ffu
#define NR_PK 0xff5fb8ffu
#define NR_CY 0x3fe0ffffu
#define NR_VI 0xa98bffffu
#define NR_YE 0xffd45effu
#define NR_OR 0xff9a4effu
#define NR_GR 0x6cf2b0ffu
#define NR_CR 0xfff2e4ffu
#define NR_X 500.0f                                                                  /* where the road ends, and the gate in front round it */
#define NR_Y 262.0f
#define NR_W 430.0f
#define NR_UP 214.0f
#define NR_DN 168.0f
#define NR_FLOOR 542.0f
#define NR_KEPT 256                                                                  /* hundredths of a second of what was played */
static const ink_row NR_ROW[MD_ROWS] = { { 0, 2000, 0, 0 }, { 0, 2000, 0, 0 }, { 0, 1, 0, 1 }, { 0, 1, 0, 1 }, { 0, 2, 0, 1 }, { 0, 1, 0, 1 }, { 20, 15000, 1, 0 }, { 20, 15000, 1, 0 }, { 0, 20, 0, 0 }, { 0, 100, 0, 0 }, { 0, 1, 0, 0 }, { 0, 100, 0, 0 }, { 0, 100, 0, 0 }, { 0, 100, 0, 0 }, { 0, 1, 0, 0 }, { 0, 20, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { -24, 12, 0, 0 } };
typedef struct { float t, beat, acc, apart, back, sun, tone, drive, wob, duck, duck0, walk, mix, ping, wet, lit[MD_GATES][2], heard[2][NR_KEPT]; int n, woke; } nr_seen;

static float nr_far(float ms) { return 0.07f + 0.86f * powf(in1(ms / 2000), 0.62f); }
static float nr_ms(float far) { return 2000 * powf(in1((far - 0.07f) / 0.86f), 1 / 0.62f); }
static float nr_size(float z) { return 1 / (1 + z); }
/* the path as a tube of light: two wide faint lines and a thin bright one. flags: AGM_CLOSED, AGM_SMOOTH */
static void nr_neon(ink *q, uint32_t c, float w, float g, uint32_t flags) {
  const int first = q->first, n = q->to->corners - first; const float k = sheet_size(q), W[3] = { w + g, w + 0.42f * g, w }, S[3] = { 0.16f, 0.28f, 1 };
  for (int i = g > 0 ? 0 : 2; i < 3; i++) { agm_draw *l = agm_line(q->to, first, W[i] * k, faint(c, q->seen * S[i])); l->j = n; l->flags |= flags; }
}
static void nr_line(ink *q, uint32_t c, float w, float g, float x0, float y0, float x1, float y1) { ink_begin(q); ink_to(q, x0, y0); ink_to(q, x1, y1); nr_neon(q, c, w, g, 0); }
static void nr_ring(ink *q, uint32_t c, float w, float g, float x, float y, float rx, float ry, float turn) { ink_oval(q, x, y, rx, ry, turn, faint(c, 0.16f), w + g); ink_oval(q, x, y, rx, ry, turn, faint(c, 0.28f), w + 0.42f * g); ink_oval(q, x, y, rx, ry, turn, c, w); }
static void nr_name(ink *q, int word, int row, float x) { ink_word(q, word, x, 602, 16, 0xb9a9f0ffu, 0, AGM_CENTER); ink_value(q, row, x, 623, 18, NR_CR, 0, AGM_CENTER); }
static float nr_was(const nr_seen *s, int c, float ago) { const int b = (int)(ago * 100); return b >= NR_KEPT ? -60 : s->heard[c][(s->n - b + NR_KEPT) % NR_KEPT]; }

/* half of a gate from the ground to its middle, as its machine draws it: clean, in steps, or as a tape that sways. side: -1 left, 1 right.
 * Or all of it (side 0), which has no seam */
static int nr_half(float *p, float side, float s, int machine, float wob, float T) {
  const float w = NR_W * s, x = NR_X + side * w, y0 = NR_Y - NR_UP * s, y1 = NR_Y + NR_DN * s; int k = 0;
#define PUT(X, Y) (p[2 * k] = (X), p[2 * k + 1] = (Y), k++)
  if (machine == 1) { const float c = 34 * s; PUT(x, y1); for (int i = 0; i <= 3; i++) { const float X = NR_X + side * (w - c * (float)i / 3); PUT(X, y0 + c * (float)(3 - i) / 3); if (i < 3) PUT(X, y0 + c * (float)(2 - i) / 3); } PUT(NR_X, y0); return k; }
  const float r = 46 * s, f = 1 / sqrtf(s), a = machine == 2 ? (2.6f + 12 * wob) / f : 0; const int n = machine == 2 ? 6 : 1;
  for (int i = 0; i <= n; i++) PUT(x, mixf(y1, y0 + r, (float)i / (float)n));
  for (int i = 1; i < 5; i++) { const float b = (float)i / 5 * TAU / 4; PUT(NR_X + side * (w - r + r * cosf(b)), y0 + r - r * sinf(b)); }
  for (int i = 0; i <= n; i++) PUT(mixf(NR_X + side * (w - r), NR_X, (float)i / (float)n), y0);
#undef PUT
  if (a > 0) for (int i = 0; i < k; i++) { const float u = p[2 * i], v = p[2 * i + 1]; p[2 * i] += a * sinf(v * 0.045f * f + T * 2.1f + s * 9); p[2 * i + 1] += a * 0.6f * sinf(u * 0.03f * f + T * 1.7f + s * 5); }
  return k;
}
static void nr_gate(ink *q, int side, float s, int machine, float wob, float T) {
  float p[40]; int n = nr_half(p, side > 0 ? 1 : -1, s, machine, wob, T); ink_points(q, p, n); if (side) return;
  n = nr_half(p, 1, s, machine, wob, T); for (int i = n - 2; i >= 0; i--) ink_to(q, p[2 * i], p[2 * i + 1]);
}

static void nr_draw(void *keep, const agm_look *now, agm_list *to) {
  nr_seen *s = (nr_seen *)keep; ink pen = ink_on(to), *q = &pen; const float *view = now->view, dt = now->step, tempo = now->tempo > 1 ? now->tempo : 120; const agm_finger *f; const int sync = now->row[MD_SYNC] > 0.5f, link = now->row[MD_LINK] > 0.5f; float len = now->row[MD_LEN_L];
  if ((f = agm_held(now, NH_SIGN))) {
    const float from = f->was[0], at = nr_size(nr_far(from) * 1.15f + 0.02f) + (f->x - f->x0) / NR_W, a = maxf(0.2f, minf(1.2f, at)); len = floorf(maxf(0, minf(2000, nr_ms((1 / a - 1 - 0.02f) / 1.15f))) + 0.5f);
    agm_set(to, MD_LEN_L, len); agm_set(to, MD_LEN_R, link ? len : minf(2000, len * f->was[1] / maxf(1, from)));
  }
  const float fb0 = ink_hold(now, to, NR_ROW, NH_SUN, 0, MD_FEEDBACK, 0, 150), tone0 = ink_hold(now, to, NR_ROW, NH_TONE, 0, MD_TONE, 200, 200), drive0 = ink_hold(now, to, NR_ROW, NH_DRIVE, 0, MD_DRIVE, 200, 200), wob0 = ink_hold(now, to, NR_ROW, NH_WOBBLE, 0, MD_WOBBLE, 200, 200), duck = ink_hold(now, to, NR_ROW, NH_ROBOT, 0, MD_DUCK, 200, 200), mix0 = ink_hold(now, to, NR_ROW, NH_GLASS, 0, MD_MIX, 200, 200);
  if (!now->calm) s->t = fmodf(s->t + dt, 100 * TAU); const float T = s->t; int machine = (int)(now->row[MD_MODEL] + 0.5f); machine = machine < 0 ? 0 : machine > 2 ? 2 : machine;
  if (!s->woke) { s->woke = 1; for (int i = 0; i < NR_KEPT; i++) s->heard[0][i] = s->heard[1][i] = -60; }
  float real = sync ? (float)(md_musical((double)len / 1000, (double)tempo) * 1000) : len, in[2]; real = maxf(3, real);
  for (int c = 0; c < 2; c++) in[c] = (view[65 + 10 * c] + view[85 + 10 * c] + view[105 + 10 * c]) * 46 - 46;
  s->acc = minf(s->acc + dt, 0.5f); while (s->acc >= 0.01f) { s->acc -= 0.01f; s->n = (s->n + 1) % NR_KEPT; for (int c = 0; c < 2; c++) s->heard[c][s->n] = in[c]; }
  const float sp = near(&s->apart, nr_far(real), now, 0.05f), fb = near(&s->back, fb0, now, 0.06f), tone = near(&s->tone, tone0, now, 0.05f), wob = near(&s->wob, wob0, now, 0.06f); const uint32_t TC = blend(0xff6a4effu, 0x4fe6ffffu, tone);
  agm_picture(to, NR_SKY, 0, 0, 1000, 640, 1);
  /* the sun: how much comes back */
  const float sr = near(&s->sun, 26 + 74 * fb, now, 0.05f), sy = NR_Y + 22 - sr * 0.95f * fb - 6;
  PATH(q, 0, 0, 1000, 0, 1000, NR_Y, 0, NR_Y); agm_window(to, q->first);
  ink_oval(q, NR_X, sy, sr * 1.5f, sr * 1.5f, 0, faint(NR_OR, 0.06f), 0); ink_oval(q, NR_X, sy, sr * 1.24f, sr * 1.24f, 0, faint(NR_OR, 0.10f), 0);
  { const float mid = (sy - sr + NR_Y) / 2, a = asinf(maxf(-1, minf(1, (mid - sy) / sr))); ink_begin(q); ink_arc(q, NR_X, sy, sr, sr, TAU / 2 - a, TAU + a, 24); ink_run(q, NR_YE, NR_X, sy - sr, NR_OR, NR_X, mid); ink_begin(q); ink_arc(q, NR_X, sy, sr, sr, a, TAU / 2 - a, 24); ink_run(q, NR_OR, NR_X, mid, NR_PK, NR_X, NR_Y); }
  for (int i = 0; i < 6; i++) { const float y = sy - sr * 0.1f + ((float)i + fmodf(T * 0.12f, 1)) / 6 * sr * 1.15f; ink_box(q, NR_X - sr - 2, y, sr * 2 + 4, 1 + 5 * (y - sy + sr * 0.1f) / sr, 0x2a1254ffu); }
  agm_back(to);
  /* hills of line, and the floor's grid, which comes toward you one square a beat */
  for (int k = 0; k < 2; k++) {
    ink_begin(q); for (int x = 0; x <= 1000; x += 20) { const float e = in1(fabsf((float)x - NR_X) / 330 - 0.18f); ink_to(q, (float)x, NR_Y - (k ? 24 : 40) * e * (0.55f + 0.45f * fabsf(sinf((float)x * (k ? 0.034f : 0.021f) + (k ? 2 : 0)))) * 1.5f - 1); }
    const int first = q->first, n = to->corners - first; ink_to(q, 1000, NR_Y); ink_to(q, 0, NR_Y); ink_fill(q, 0x120830b8u); agm_line(to, first, 6.5f, faint(k ? NR_PK : NR_VI, k ? 0.12f : 0.09f))->j = n; agm_line(to, first, 1.5f, faint(k ? NR_PK : NR_VI, k ? 0.75f : 0.55f))->j = n;
  }
  for (int i = -11; i <= 11; i++) LINE(q, 1, faint(NR_VI, 0.34f), NR_X + (float)i * 9, NR_Y, NR_X + (float)i * 150, NR_Y + 260);
  { const float beat = ink_beat(&s->beat, now), b = now->calm ? 0 : beat - floorf(beat); for (int i = 0; i < 9; i++) { const float z = ((float)i + 1 - b) * 0.42f, y = NR_Y + NR_DN * 1.5f * nr_size(z * 1.6f); LINE(q, 1.1f, faint(NR_VI, 0.3f * in1(3.6f - z)), 0, y, 1000, y); } }
  nr_line(q, NR_PK, 1.8f, 6, 0, NR_Y, 1000, NR_Y);
  /* the sound itself on its way down the road: every bar is a moment of what was played, left and right */
  { const float late = maxf(0.03f, real / 1000), wet = near(&s->wet, minf(1, mix0 * 1.6f + 0.2f), now, 0.1f);
    if (!now->calm) for (int i = 70; i >= 0; i--) {
      const float t = (float)i * 0.034f, z = t / late; if (z > 9) continue; const float a = nr_size(z * sp * 1.15f + 0.02f), less = z < 1 ? 0 : 20 * log10f(powf(fb, floorf(z) - 1) * wet + 1e-6f), y = NR_Y + NR_DN * a;
      for (int c = 0; c < 2; c++) { const float l = in1((nr_was(s, c, t + 0.01f) + less + 38) / 36), k = c ? 1 : -1; if (l < 0.04f) continue; LINE(q, maxf(1, 6 * a * a + 1), faint(z < 1 ? NR_CR : TC, 0.55f * l * (z < 1 ? 1 : 0.8f)), NR_X + k * 18 * a, y, NR_X + k * (18 + 230 * l) * a, y); }
    } }
  /* the gates, far to near */
  for (int n = MD_GATES - 1; n >= 0; n--) {
    const float a = nr_size((float)n * sp * 1.15f + 0.02f), st = n ? in1(powf(fb, (float)(n - 1)) * 1.15f) : 1, w = maxf(1.1f, 5.2f * a); const uint32_t c = n ? TC : NR_CR;
    float l[2]; for (int h = 0; h < 2; h++) { float v = 0; for (int m = 0; m < 3; m++) v += view[65 + 20 * m + 10 * h + n]; l[h] = near(&s->lit[n][h], in1(v), now, 0.045f); }
    const int whole = fabsf(l[0] - l[1]) < 0.02f, round = machine == 2 ? AGM_SMOOTH : 0; if (n && st < 0.02f && l[0] < 0.02f && l[1] < 0.02f) continue;
    nr_gate(q, 0, a, machine, wob, T); ink_line(q, w * 0.6f, faint(n ? blend(NR_VI, TC, 0.4f) : NR_VI, n ? 0.10f + 0.16f * st : 0.34f))->flags |= round;
    for (int h = 0; h < 2; h++) {
      if (l[h] < 0.01f) continue; if (!whole || !h) { nr_gate(q, whole ? 0 : h ? 1 : -1, a, machine, wob, T); q->seen = in1(l[h] * 1.15f) * (n ? 1 : 0.9f); nr_neon(q, c, w, 16 * a + 3, round); q->seen = 1; }
      ink_oval(q, NR_X + (h ? 1 : -1) * NR_W * a * 0.55f, NR_Y + NR_DN * a, NR_W * a * 0.45f, 9 * a, 0, faint(c, 0.10f * l[h]), 0);
    }
    if (n > 1 && n < 5 && a > 0.2f && st > 0.06f) { const float ms = (float)n * real; ink_number(q, ms, AGM_AS_MS, NR_X + maxf(132, NR_W * a * 0.74f) * (n % 2 ? 1 : -1), NR_Y - NR_UP * a - 9 * a, 16, 0xd9cbffffu, NR_DARK, AGM_CENTER); }
  }
  { /* the sign on the first echo's gate */
    const float a = nr_size(sp * 1.15f + 0.02f), x = NR_X + NR_W * a, y = NR_Y + NR_DN * a * 0.1f + 34, h = agm_held(now, NH_SIGN) ? 4 : 0; ink_round(q, x - 66, y - 30, 132, 62, 12); { const int first = q->first; ink_fill(q, 0x0e082ce6u); q->first = first; nr_neon(q, NR_YE, 2.4f, 9 + h, AGM_CLOSED); }
    ink_word(q, NR_TIME, x, y - 9, 16, NR_YE, 0, AGM_CENTER); ink_number(q, real, AGM_AS_MS, x, y + 14, 21, NR_CR, 0, AGM_CENTER); for (int k = -1; k <= 1; k += 2) { const float e = (float)k, d = x + e * (78 + 2 * sinf(T * 3)); ink_begin(q); ink_to(q, d - e * 4, y - 6); ink_to(q, d + e * 3, y); ink_to(q, d - e * 4, y + 6); nr_neon(q, NR_YE, 2.2f, 5, 0); }
    ink_bead(q, now, NH_SIGN, x, y - 30, 0, NR_DARK); agm_handle(to, NH_SIGN, x - 76, y - 42, 152, 80, MD_LEN_L, MD_LEN_R); }
  { const int many = fb0 < 0.005f ? 1 : (int)minf(99, 1 + floorf(-40 / (20 * log10f(maxf(0.01f, 0.95f * fb0))))); ink_word(q, NR_REPEATS, NR_X - 3, sy - sr - 35, 18, NR_CR, NR_DARK, AGM_RIGHT); ink_value(q, MD_FEEDBACK, NR_X + 5, sy - sr - 35, 19, NR_CR, NR_DARK, 0);
    if (many == 1) ink_word(q, NR_ONE, NR_X, sy - sr - 13, 16, NR_YE, NR_DARK, AGM_CENTER); else { ink_number(q, (float)many, AGM_AS_COUNT, NR_X - 72, sy - sr - 13, 16, NR_YE, NR_DARK, AGM_RIGHT); ink_word(q, NR_MANY, NR_X - 67, sy - sr - 13, 16, NR_YE, NR_DARK, 0); }
    ink_bead(q, now, NH_SUN, NR_X, minf(sy, NR_Y - 16), 0, NR_DARK); agm_handle(to, NH_SUN, NR_X - 70, sy - sr - 44, 140, maxf(70, NR_Y - sy + sr + 44), MD_FEEDBACK, -1); }
  /* ---- the shoulder of the road ---- */
  ink_box(q, 0, NR_Y + NR_DN + 48, 1000, 162, 0x08041cd1u); nr_line(q, NR_CY, 2, 7, 0, NR_Y + NR_DN + 48, 1000, NR_Y + NR_DN + 48); const float Y = NR_FLOOR;
  { const float x = 82; /* the machine: a round wave, steps, a cassette */
    if (machine == 2) {
      ink_round(q, x - 48, Y - 30, 96, 60, 9); nr_neon(q, NR_PK, 2.4f, 8, AGM_CLOSED);
      for (int k = -1; k <= 1; k += 2) { const float X = x + (float)k * 22; nr_ring(q, NR_PK, 2.6f, 8, X, Y - 4, 12, 12, 0); for (int i = 0; i < 3; i++) { const float a = T * 2.4f + (float)i * TAU / 3; LINE(q, 2.4f, NR_PK, X, Y - 4, X + 10 * cosf(a), Y - 4 + 10 * sinf(a)); } } nr_line(q, NR_PK, 2.6f, 8, x - 22, Y + 19, x + 22, Y + 19);
    } else {
      ink_begin(q); if (!machine) for (int i = 0; i <= 30; i++) ink_to(q, x - 48 + (float)i * 3.2f, Y - 20 * sinf((float)i / 30 * TAU * 1.5f - T * 2)); else for (int i = 0; i <= 12; i++) { const float y = Y - floorf(3.4f * sinf((float)i / 12 * TAU * 1.5f - T * 2) + 0.5f) / 3.4f * 20; ink_to(q, x - 48 + (float)i * 7.4f, y); ink_to(q, x - 48 + (float)(i + 1) * 7.4f, y); }
      nr_neon(q, machine ? NR_GR : NR_CY, 2.6f, 8, 0); }
    nr_name(q, NR_MACHINE, MD_MODEL, x); agm_handle(to, NH_MACHINE, 22, 498, 120, 138, MD_MODEL, -1)->flags = AGM_STEPS; }
  { const float x = 224; /* a rainbow: what the echoes lose of the high tones goes dark */
    for (int i = 0; i < 7; i++) { const float u = (float)i / 6, on = in1((tone * 1.15f - u) * 5 + 0.35f), r = 14 + (float)i * 7.4f; ink_begin(q); ink_arc(q, x, Y + 28, r, r, TAU / 2, TAU, 14); q->seen = 0.16f + 0.84f * on; nr_neon(q, blend(0xff5a4effu, 0x4fe6ffffu, u), 3, on > 0.4f ? 6 : 0, 0); q->seen = 1; }
    ink_bead(q, now, NH_TONE, x, Y + 28 - 14 - 44.4f * tone, 0, NR_DARK); nr_name(q, NR_TONE, MD_TONE, x); }
  { const float x = 362, p = near(&s->drive, drive0, now, 0.05f), z = 0.84f + 0.3f * p; /* a bolt that gets bigger and rougher */
#define J(i) p * 6 * sinf(T * 13 + (i) * 2.3f)
    PATH(q, x + 10 * z + J(1), Y - 34 * z, x - 16 * z + J(2), Y + 4 * z, x + z, Y + 2 * z + J(3), x - 9 * z + J(4), Y + 36 * z, x + 19 * z + J(5), Y - 8 * z, x + 3 * z, Y - 5 * z + J(6));
#undef J
    const int first = q->first; ink_fill(q, faint(NR_YE, 0.08f + 0.5f * p)); q->first = first; nr_neon(q, blend(NR_YE, 0xff7a3effu, p), 2.6f, 8, AGM_CLOSED); ink_bead(q, now, NH_DRIVE, x + 2, Y - 1, 0, NR_DARK); nr_name(q, NR_DRIVE, MD_DRIVE, x); }
  { const float x = 500; float X = 0, E = 0, mx = 0, my = 0; ink_begin(q); /* a snake that lies straight or winds */
    for (int i = 0; i <= 30; i++) { const float u = (float)i / 30; X = x - 46 + u * 88; E = Y + (1.5f + 25 * wob) * sinf(u * 9 - T * 3.2f) * (0.5f + 0.5f * u); ink_to(q, X, E); if (i == 14) { mx = X; my = E; } } nr_neon(q, NR_GR, 4.4f, 9, 0);
    ink_oval(q, X + 5, E, 9, 7, 0, 0x0e2a2cffu, 0); nr_ring(q, NR_GR, 2.4f, 6, X + 5, E, 9, 7, 0); ink_oval(q, X + 7, E - 2, 1.8f, 1.8f, 0, NR_CR, 0); if (T > 0 && fmodf(T, 2.6f) < 0.35f) { LINE(q, 1.8f, NR_PK, X + 14, E + 1, X + 21, E, X + 25, E - 4); LINE(q, 1.8f, NR_PK, X + 21, E, X + 25, E + 4); }
    ink_bead(q, now, NH_WOBBLE, mx, my, 0, NR_DARK); nr_name(q, NR_WOBBLE, MD_WOBBLE, x); }
  { /* a robot that backs away while one plays */
    const float x = 638, l = in1((maxf(in[0], in[1]) + 40) / 34), d = near(&s->duck, duck * l, now, l > 0.3f ? 0.06f : 0.25f), z = 1 - 0.62f * d, y = Y + 36 - 44 * d, w = near(&s->walk, now->calm ? 0 : in1(fabsf(s->duck0 - d) * 40), now, 0.08f) * sinf(T * 9), up = l * duck * 16; const ink_sheet was = q->m; s->duck0 = d;
    for (int i = 0; i < 4; i++) { const float u = (float)i / 3, a = 1 - 0.62f * u, yy = Y + 36 - 44 * u; LINE(q, 1.4f, faint(NR_VI, u <= duck + 0.01f ? 0.7f : 0.3f), x - 34 * a, yy, x + 34 * a, yy); }
    sheet_move(q, x, y); sheet_grow(q, z, z); nr_line(q, NR_CY, 2.4f, 4, -7, -15, -7, -1 - 3 * w); nr_line(q, NR_CY, 2.4f, 4, 7, -15, 7, -1 + 3 * w); nr_line(q, NR_CY, 2.2f, 4, -13, -32, -23, -26 - up); nr_line(q, NR_CY, 2.2f, 4, 13, -32, 23, -26 - up); nr_line(q, NR_PK, 2, 4, 0, -66, 0, -75);
    ink_round(q, -17, -66, 34, 24, 7); { const int first = q->first; ink_fill(q, 0x1a1040ffu); q->first = first; nr_neon(q, NR_CY, 2.2f, 6, AGM_CLOSED); } ink_round(q, -13, -38, 26, 22, 5); { const int first = q->first; ink_fill(q, 0x1a1040ffu); q->first = first; nr_neon(q, NR_CY, 2.2f, 6, AGM_CLOSED); }
    for (int k = -1; k <= 1; k += 2) ink_oval(q, (float)k * 7, -54, 2.9f, 2.9f, 0, NR_YE, 0); ink_bead(q, now, NH_ROBOT, 0, -27, 0, NR_DARK); q->m = was; nr_name(q, NR_DUCK, MD_DUCK, x); }
  { const float x = 776, p = near(&s->mix, mix0, now, 0.05f), top = Y + 32 - 64 * p, w = mixf(18, 31, p); /* a glass filled with the echoes */
    PATH(q, x - 18, Y + 32, x + 18, Y + 32, x + w, top, x - w, top); ink_fill(q, faint(NR_PK, 0.38f)); ink_begin(q); for (int i = 0; i <= 12; i++) { const float u = (float)i / 12; ink_to(q, x - w + 2 * w * u, top + (p > 0.02f ? 2 * sinf(u * 9 + T * 4) : 0)); } nr_neon(q, NR_PK, 2.6f, 8, 0);
    PATH(q, x + 6, Y + 24, x + 24, Y - 48, x + 38, Y - 54); nr_neon(q, NR_YE, 2.4f, 5, 0); PATH(q, x - 31, Y - 32, x - 18, Y + 32, x + 18, Y + 32, x + 31, Y - 32); nr_neon(q, NR_CR, 2.4f, 6, 0); ink_bead(q, now, NH_GLASS, x - 8, top, 0, NR_DARK); nr_name(q, NR_MIX, MD_MIX, x); }
  { const float x = 914, on = near(&s->ping, now->row[MD_PING] > 0.5f ? 1 : 0, now, 0.1f), b = fmodf(T * 1.1f, 2), u = b < 1 ? b : 2 - b; q->seen = 0.4f + 0.6f * on; /* ping pong */
    for (int k = -1; k <= 1; k += 2) { const float e = (float)k; const uint32_t c = k < 0 ? NR_PK : NR_CY; ink_oval(q, x + e * 40, Y - 4, 9, 19, e * 0.18f, faint(c, 0.24f), 0); nr_ring(q, c, 2.4f, 7, x + e * 40, Y - 4, 9, 19, e * 0.18f); nr_line(q, c, 3.4f, 4, x + e * 41, Y + 15, x + e * 43, Y + 30); } nr_line(q, NR_VI, 2, 3, x, Y + 32, x, Y + 12); q->seen = 1;
    const float bx = x - 28 + 56 * mixf(0.5f, u, on), by = Y - 4 - 104 * on * u * (1 - u) + 26 * (1 - on); ink_oval(q, bx, by, 8, 8, 0, faint(NR_CR, 0.2f), 0); ink_oval(q, bx, by, 5.5f, 5.5f, 0, NR_CR, 0); nr_name(q, NR_PING, MD_PING, x); }
  for (int i = 0; i < 5; i++) { static const int H[5][2] = { { NH_TONE, MD_TONE }, { NH_DRIVE, MD_DRIVE }, { NH_WOBBLE, MD_WOBBLE }, { NH_ROBOT, MD_DUCK }, { NH_GLASS, MD_MIX } }; agm_handle(to, H[i][0], 160 + 138 * (float)i, 498, 128, 138, H[i][1], -1); }
  agm_handle(to, NH_PING, 852, 498, 126, 138, MD_PING, -1)->flags = AGM_STEPS;
}
#endif
