/* drawn.h - Murmuration's face, drawn by the module (agm.h, "A face the module draws itself").
 *
 * An evening over telegraph wires. Every voice is a bird: where it sits along the wire is its note, low to the left. The next chord sends
 * each one to its new place along a dotted arc, and the flock far off turns with them. The sun opens rings with Glow, the near hill has the
 * shape of the sound's wave (Wave). Below: a lighthouse that opens its beam (Tone), a clock tower whose hand goes round once in every
 * flight (Time, or Beats when the bell on its roof rings: tap the bell), a tree in the wind (Lean), a signpost (Ways), a row of swifts that
 * set off one after the other (Trail), a wooden birdhouse (Body) and a scarecrow (Whole chord). view: 112, 113 and from 160 on (module.c).
 * SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky). */
#ifndef CG_DRAWN_H
#define CG_DRAWN_H
#include "ink.h"

enum { MU_SKY };
enum { MW_GLOW, MW_WAVE, MW_TONE, MW_TIME, MW_BEATS, MW_LEAN, MW_WAYS, MW_TRAIL, MW_BODY, MW_WHOLE };
enum { MH_GLOW, MH_WAVE, MH_TONE, MH_TIME, MH_BELL, MH_LEAN, MH_WAYS, MH_TRAIL, MH_BODY, MH_WHOLE };
#define MU_INK 0x131d35ffu
#define MU_CRM 0xfff1d6ffu
#define MU_RED 0xe2543fffu
#define MU_YEL 0xf4b23cffu
#define MU_WOOD 0xb5654affu
#define MU_HILL 0x1b2846ffu
#define MU_FLOCK 230
#define MU_G 578.0f                                                                  /* the ground */
static const uint32_t MU_COL[6] = { MU_RED, MU_YEL, 0x2fa79cffu, 0xe98aa6ffu, 0x62b8e0ffu, 0xf08a3cffu };
static const ink_row MU_ROW[K_N] = { { 10, 8000, 1, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { -100, 100, 0, 0 }, { -100, 100, 0, 0 }, { 0, 2, 0, 1 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 1 }, { 0, 6, 0, 1 }, { 0, 6, 0, 0 }, { 0, 1, 0, 1 }, { 0.004, 4, 1, 0 }, { 0.05, 6, 1, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 0 } };
typedef struct { float x, x0, x1, v, d, p, h, l, flap, way; } mu_bird;
typedef struct { float t, turn, beat, loud, motion, glow, tone, wave, lean, trail, body, arm, mid, bx[MU_FLOCK], by[MU_FLOCK], vx[MU_FLOCK], vy[MU_FLOCK]; int woke; mu_bird b[BIRDS]; } mu_seen;

static float mu_x(float h) { return maxf(40, minf(960, 66 + (h * 84 + 24 - 36) / 48 * 868)); }
static float mu_wire(int i, float x) { static const float Y[3] = { 262, 300, 338 }; const float u = (x - 500) / 500; return Y[i] + 30 * (1 - u * u); }
static float mu_arc(const mu_bird *b, int i, float p, float *x) { *x = mixf(b->x0, b->x1, p); return mu_wire(i % 3, *x) - 4 * b->h * p * (1 - p); }
#define POLY(q, c, ...) do { PATH(q, __VA_ARGS__); ink_fill(q, c); } while (0)
static void mu_disc(ink *q, float x, float y, float r, uint32_t c) { ink_oval(q, x, y, r, r, 0, c, 0); }
static void mu_name(ink *q, int word, int row, float x) { ink_word(q, word, x, 601, 16, 0xf7c886ffu, 0, AGM_CENTER); ink_value(q, row, x, 622, 18, MU_CRM, 0, AGM_CENTER); }

/* a bird: a few flat cuts of colour. flap: 2 and more sits still */
static void mu_draw_bird(ink *q, float x, float y, float s, float d, uint32_t c, float flap, float tilt, float sing, float T) {
  const ink_sheet was = q->m; const int f = flap < 2; sheet_move(q, x, y); sheet_grow(q, s * d, s); sheet_turn(q, tilt);
  if (f) POLY(q, MU_INK, 2, -16, -9, -16, -18, -18 - 26 * flap); else { LINE(q, 2.2f, MU_INK, -2, -3, -2, 2); LINE(q, 2.2f, MU_INK, 5, -3, 5, 2); } POLY(q, MU_INK, -12, -15, -40, -9 + 3 * sinf(T * 2 + x), -38, -2, -10, -6);
  ink_begin(q); ink_to(q, -18, -12); ink_bend(q, -18, -12, -8, -30, 8, -34, 6); ink_arc(q, 13, -25, 10.5f, 10.5f, -2.1f, 0.6f, 8); ink_bend(q, 21.7f, -19, 20, 0, 0, -1, 7); ink_bend(q, 0, -1, -14, -2, -18, -12, 5); q->to->corners--; const int first = q->first, n = q->to->corners - first;
  ink_fill(q, c)->j = n; agm_window(q->to, first)->j = n; ink_oval(q, 12, -4, 15, 13, 0, MU_CRM, 0); POLY(q, MU_INK, 0, -40, 30, -40, 24, -28, 4, -27); agm_back(q->to);
  if (f) POLY(q, MU_INK, 8, -17, -9, -18, -16, -20 - 34 * flap, -6, -22 - 20 * flap); else { ink_begin(q); ink_to(q, -16, -13); ink_bend(q, -16, -13, -4, -24, 7, -18, 6); ink_bend(q, 7, -18, 2, -7, -16, -9, 6); ink_fill(q, MU_INK); LINE(q, 1.6f, MU_CRM, -9, -13, 2, -15); }
  mu_disc(q, 16, -26, 2.5f, MU_CRM); mu_disc(q, 16.6f, -26, 1.3f, MU_INK); POLY(q, MU_YEL, 22, -26, 33, -25 - sing * 3.5f, 22, -22); POLY(q, 0xd98a25ffu, 22, -23, 31, -22 + sing * 3.5f, 21, -20); q->m = was;
}
/* the sound's wave: soft, then a saw, then square */
static float mu_shape(float p, float w) { p -= floorf(p); const float saw = p < 0.06f ? mixf(-1, 1, p / 0.06f) : 1 - 2 * (p - 0.06f) / 0.94f, s = sinf(p * TAU); return w < 0.5f ? mixf(s, saw, w * 2) : mixf(saw, tanhf(s * 7), w * 2 - 1); }

static void mu_draw(void *keep, const agm_look *now, agm_list *to) {
  mu_seen *s = (mu_seen *)keep; ink pen = ink_on(to), *q = &pen; const float *view = now->view, dt = now->step; if (!now->calm) { s->t = fmodf(s->t + dt, 100 * TAU); } const float T = s->t; const ink_sheet was = q->m; const int still = now->calm || dt <= 0;
  const float loud = near(&s->loud, view[112], now, 0.08f), motion = near(&s->motion, view[113], now, 0.10f), glow = near(&s->glow, ink_hold(now, to, MU_ROW, MH_GLOW, 0, K_GLOW, 220, 220), now, 0.06f), tone = near(&s->tone, ink_hold(now, to, MU_ROW, MH_TONE, 0, K_TONE, 220, 220), now, 0.05f), wave = near(&s->wave, ink_hold(now, to, MU_ROW, MH_WAVE, 0, K_WAVE, 300, 300), now, 0.05f);
  const float lean = near(&s->lean, 2 * ink_hold(now, to, MU_ROW, MH_LEAN, 0, K_LEAN, 360, 0) - 1, now, 0.07f), trail = near(&s->trail, 2 * ink_hold(now, to, MU_ROW, MH_TRAIL, 0, K_TRAIL, 360, -360) - 1, now, 0.06f), body = near(&s->body, ink_hold(now, to, MU_ROW, MH_BODY, 0, K_BODY, 190, 190), now, 0.06f); const int sync = now->row[K_SYNC] > 0.5f; ink_hold(now, to, MU_ROW, MH_TIME, 0, sync ? K_BEATS : K_TIME, 240, 240);
  agm_picture(to, MU_SKY, 0, 0, 1000, 640, 1);
  { /* ---- the sun, with a ring for every step that Glow opens it ---- */
    const float x = 742, y = 392, r = 74; for (int k = 5; k > 0; k--) { const float on = in1(glow * 5 - (float)k + 1); if (on > 0) mu_disc(q, x, y, r + (float)k * (15 + 11 * motion) + 2 * sinf(T * 1.2f + (float)k), faint(0xfff0b8ffu, 0.16f * on)); } mu_disc(q, x, y, r, 0xf2604affu);
    ink_begin(q); ink_arc(q, x, y, r, r, 0, TAU * 35 / 36, 35); agm_window(to, q->first); for (int k = 0; k < 6; k++) ink_box(q, x - 90, y - 62 + (float)k * 17 + 3 * sinf(T * 0.5f), 180, 3 + (float)k * 1.3f, 0xf98e5accu); agm_back(to); }
  { /* ---- the flock far off: it turns as one, goes where the chord goes, and spreads while the voices travel ---- */
    float sum = 0, all = 0; for (int i = 0; i < BIRDS; i++) { const float *o = view + 160 + 5 * i; if (o[3] > 0.02f) { sum += mu_x(o[0]) * o[3]; all += o[3]; } } if (!s->woke) s->mid = 500; const float mid = near(&s->mid, all > 0 ? mixf(500, sum / all, 0.8f) : 500, now, 0.9f), ph = T * 0.34f, h = minf(dt, 0.05f); uint32_t dice = 4; int first[3], count[3] = { 0, 0, 0 };
    float V[MU_FLOCK][6]; unsigned char part[MU_FLOCK];
    for (int i = 0; i < MU_FLOCK; i++) {
      const float u = chance(&dice), a = chance(&dice) * TAU, d = sqrtf(chance(&dice)), f = chance(&dice) * TAU, lag = u * 2.2f, rr = (26 + 74 * motion + 22 * loud) * d, gx = mid + 150 * sinf(ph * 1.7f - lag) + 70 * sinf(ph * 2.9f - lag * 1.6f) + rr * 1.7f * cosf(a + T * 0.5f), gy = 112 + 42 * sinf(ph * 1.3f - lag * 1.3f + 1) + 12 * cosf(ph * 3.1f - lag) + rr * 0.62f * sinf(a + T * 0.5f);
      if (!s->woke || now->calm) { s->bx[i] = gx; s->by[i] = gy; s->vx[i] = s->vy[i] = 0; } else { s->vx[i] += ((gx - s->bx[i]) * 9 - s->vx[i] * 5) * h; s->vy[i] += ((gy - s->by[i]) * 9 - s->vy[i] * 5) * h; s->bx[i] += s->vx[i] * h; s->by[i] += s->vy[i] * h; }
      const float w = 2.6f + 1.8f * u, k = w * sinf(T * 9 + f) * 0.8f; V[i][0] = s->bx[i] - w; V[i][1] = s->by[i] - k; V[i][2] = s->bx[i]; V[i][3] = s->by[i]; V[i][4] = s->bx[i] + w; V[i][5] = s->by[i] - k; part[i] = (unsigned char)(u < 0.33f ? 0 : u < 0.67f ? 1 : 2); count[part[i]]++; }
    s->woke = 1; for (int k = 0; k < 3; k++) { first[k] = to->corners; for (int i = 0; i < MU_FLOCK; i++) if (part[i] == k) { ink_to(q, V[i][0], V[i][1]); ink_to(q, V[i][2], V[i][3]); ink_to(q, V[i][2], V[i][3]); ink_to(q, V[i][4], V[i][5]); } if (count[k]) agm_line(to, first[k], 1.5f, faint(0x14223fffu, 0.62f + 0.15f * (float)k))->flags |= AGM_PAIRS; } }
  for (int i = 0; i < 2; i++) { const float y = i ? 420 : 398, h = i ? 22 : 26, k = i ? 0.011f : 0.007f, o = i ? 6 : 3; ink_begin(q); ink_to(q, 0, 640); for (int x = 0; x <= 1000; x += 20) ink_to(q, (float)x, y - h * (0.5f + 0.5f * sinf((float)x * k + o)) - h * 0.5f * sinf((float)x * k * 2.3f + o * 2) + 2 * sinf(T * 0.2f + o)); ink_to(q, 1000, 640); ink_fill(q, i ? 0x2b3a5effu : 0x3f4a70ffu); }
  /* ---- the voices ---- */
  for (int i = 0; i < BIRDS; i++) {
    mu_bird *b = &s->b[i]; const float *o = view + 160 + 5 * i, e = o[3]; if (b->d == 0) { b->d = 1; b->flap = (float)i; } if (e > 0.005f && b->l < 0.01f) b->x = mu_x(o[0]); b->l = e; if (e <= 0.005f) continue;
    const float x = mu_x(o[0]), D = mu_x(o[2]) - mu_x(o[1]); if (fabsf(x - b->x) > 0.3f) b->d = x > b->x ? 1 : -1; b->v = dt > 0 ? (x - b->x) / dt : 0; b->x = x; b->x0 = mu_x(o[1]); b->x1 = mu_x(o[2]); b->p = fabsf(D) < 4 ? 1 : in1((x - b->x0) / D); b->h = minf(128, 34 + fabsf(D) * 0.34f);
  }
  for (int i = 0; i < BIRDS; i++) { /* dotted arcs from where each bird was to where it goes */
    mu_bird *b = &s->b[i]; if (b->l < 0.01f) { b->way = 0; continue; } const float on = near(&b->way, b->p < 0.995f && b->p > 0.002f ? 1 : 0, now, b->p < 0.995f ? 0.05f : 0.45f); if (on < 0.03f || fabsf(b->x1 - b->x0) <= 6) continue;
    for (int k = 0; k <= 22; k++) { const float u = (float)k / 22; float x; const float y = mu_arc(b, i, u, &x); mu_disc(q, x, y - 14, u <= b->p ? 2.7f : 1.6f, faint(u <= b->p ? MU_COL[i % 6] : MU_CRM, on * 0.95f)); } }
  for (int w = 0; w < 3; w++) { /* the wires shake under the birds that sing */
    ink_begin(q); for (int k = 20; k <= 980; k += 10) { const float x = (float)k; float y = mu_wire(w, x); for (int i = w; i < BIRDS; i += 3) { const mu_bird *b = &s->b[i]; if (b->l <= 0.02f || b->p <= 0.97f) continue; const float d = (x - b->x) / 120, g = expf(-d * d); y += 3.5f * g * g + b->l * 2.6f * g * sinf(x * 0.09f + b->x) * sinf(T * 38 + (float)w * 2); } ink_to(q, x, y); } ink_line(q, 2.6f, MU_INK); }
  for (int e = -1; e <= 1; e += 2) { const float x = e < 0 ? 20 : 980; ink_box(q, x - 7, 196, 14, 330, MU_INK); for (int i = 0; i < 3; i++) { const float y = 262 + 38 * (float)i; ink_box(q, x - 22, y - 3, 44, 7, MU_INK); mu_disc(q, x - (float)e * 17, y - 6, 5, MU_CRM); } POLY(q, MU_INK, x - 9, 196, x, 186, x + 9, 196); }
  for (int i = 0; i < BIRDS; i++) {
    mu_bird *b = &s->b[i]; if (b->l < 0.006f) continue; const int fly = b->p < 0.985f; const float a = in1(b->l * 2.4f); float ax; const float ay = mu_arc(b, i, b->p, &ax), y = (fly ? ay : mu_wire(i % 3, b->x) + 3) - (1 - a) * 150, z = (0.86f + 0.22f * view[164 + 5 * i] + 0.10f * b->l) * (0.55f + 0.45f * a); q->seen = in1(a * 1.6f);
    if (!still) b->flap = fmodf(b->flap + dt * (7 + 10 * in1(fabsf(b->v) / 500)), TAU); const float tilt = fly ? maxf(-0.5f, minf(0.5f, -(1 - 2 * b->p) * 0.55f)) : 0.03f * sinf(T * 2 + (float)i); mu_draw_bird(q, b->x, y + (fly || a < 0.9f ? 0 : 1.4f * sinf(T * 3 + (float)i)), z, b->d, MU_COL[i % 6], fly || a < 0.85f ? sinf(b->flap) : 9, tilt, b->l * (0.55f + 0.45f * sinf(T * 5 + (float)i * 2)), T); q->seen = 1; }
  { /* ---- the near hill has the shape of the sound's wave ---- */
#define HILL(x) (462 - 17 * mu_shape(((x) + T * 16) / 166, wave))
    ink_begin(q); for (int x = 0; x <= 1000; x += 5) ink_to(q, (float)x, HILL((float)x)); const int first = q->first, n = to->corners - first; ink_to(q, 1000, 640); ink_to(q, 0, 640); ink_fill(q, MU_HILL); agm_line(to, first, 3.4f, 0x5e7fb0ffu)->j = n; const float by = HILL(486.0f);
#undef HILL
    ink_begin(q); ink_to(q, 0, 640); for (int x = 0; x <= 1008; x += 14) ink_to(q, (float)x, MU_G + 5 * sinf((float)x * 0.013f + 1) + 3 * sinf((float)x * 0.05f)); ink_to(q, 1000, 640); ink_fill(q, MU_INK); ink_bead(q, now, MH_WAVE, 486, by, 0, MU_INK); ink_pair(q, MW_WAVE, K_WAVE, 578, 489, 17, 0x9db7ddffu, MU_CRM, 0); agm_handle(to, MH_WAVE, 280, 428, 360, 58, K_WAVE, -1); }
  ink_bead(q, now, MH_GLOW, 742, 343, 0, MU_INK); ink_pair(q, MW_GLOW, K_GLOW, 878, 333, 18, MU_INK, MU_INK, 0); agm_handle(to, MH_GLOW, 668, 300, 260, 110, K_GLOW, -1);
  /* ---- on the ground ---- */
  const float Y = MU_G;
  { const float x = 78, ly = Y - 78, a = -0.20f + 0.06f * sinf(T * 0.5f), w = 0.05f + 0.36f * tone; POLY(q, faint(0xffe9a8ffu, 0.34f + 0.22f * loud), x, ly, x + 330 * cosf(a - w), ly + 330 * sinf(a - w), x + 330 * cosf(a + w), ly + 330 * sinf(a + w)); /* a lighthouse opens its beam */
    POLY(q, MU_CRM, x - 15, Y + 4, x - 9, Y - 66, x + 9, Y - 66, x + 15, Y + 4); for (int k = 0; k < 3; k++) { const float i = (float)k, y = Y - i * 22; POLY(q, MU_RED, x - 14 + i * 2, y - 8, x - 13 + i * 2, y - 19, x + 13 - i * 2, y - 19, x + 14 - i * 2, y - 8); } ink_box(q, x - 13, Y - 70, 26, 5, 0x0c1428ffu); ink_box(q, x - 9, Y - 90, 18, 20, 0xffe9a8ffu); POLY(q, MU_RED, x - 13, Y - 90, x, Y - 105, x + 13, Y - 90); ink_bead(q, now, MH_TONE, x, Y - 79, 0, MU_INK); mu_name(q, MW_TONE, K_TONE, x); agm_handle(to, MH_TONE, 22, 474, 112, 160, K_TONE, -1); }
  { const float x = 214; const mu_bird *far = 0; for (int i = 0; i < BIRDS; i++) { const mu_bird *b = &s->b[i]; const float d = fabsf(b->x1 - b->x0); if (b->l > 0.02f && d > 4 && (!far || d > fabsf(far->x1 - far->x0))) far = b; } const float a = far ? far->p * TAU : 0; /* the hand goes round once for every flight */
    ink_box(q, x - 22, Y - 74, 44, 78, 0x8b4a6effu); ink_box(q, x - 22, Y - 74, 13, 78, 0xa85c80ffu); POLY(q, MU_YEL, x - 29, Y - 74, x, Y - 106, x + 29, Y - 74); mu_disc(q, x, Y - 48, 20, MU_CRM); if (a > 0.05f) { ink_begin(q); ink_to(q, x, Y - 48); ink_arc(q, x, Y - 48, 19, 19, -TAU / 4, -TAU / 4 + a, 18); ink_fill(q, faint(MU_RED, 0.35f)); } for (int k = 0; k < 4; k++) { const float c = cosf((float)k * TAU / 4), d = sinf((float)k * TAU / 4); LINE(q, 2, MU_INK, x + 17 * d, Y - 48 - 17 * c, x + 14 * d, Y - 48 - 14 * c); }
    LINE(q, 3, MU_INK, x, Y - 48, x + 17 * sinf(a), Y - 48 - 17 * cosf(a)); ink_bead(q, now, MH_TIME, x, Y - 48, 0, MU_INK); ink_round(q, x - 7, Y - 20, 14, 24, 7); ink_fill(q, MU_INK); const float beat = ink_beat(&s->beat, now), sw = sync && !now->calm ? 0.5f * sinf((now->playing ? fmodf(beat, 2) : fmodf(T * 1.4f, 2)) * TAU / 2) : 0;
    sheet_move(q, x, Y - 112); sheet_turn(q, sw); ink_begin(q); ink_to(q, -13, 17); ink_bend(q, -13, 17, -8, 14, -7, 5, 3); ink_bend(q, -7, 5, -5, -3, 0, -3, 3); ink_bend(q, 0, -3, 5, -3, 7, 5, 3); ink_bend(q, 7, 5, 8, 14, 13, 17, 3); ink_fill(q, sync ? 0xffe08affu : 0x7c8ba8ffu); mu_disc(q, 0, 20, 3.6f, sync ? MU_RED : 0x55637fffu); q->m = was; mu_name(q, sync ? MW_BEATS : MW_TIME, sync ? K_BEATS : K_TIME, x); agm_handle(to, MH_TIME, 156, 502, 116, 132, sync ? K_BEATS : K_TIME, -1); agm_handle(to, MH_BELL, 180, 442, 68, 60, K_SYNC, -1)->flags = AGM_STEPS; }
  { const float x = 346; float px = x, py = Y + 4, a = 0; for (int k = 0; k < 7; k++) { a += lean * 0.17f + 0.012f * sinf(T * 1.6f + (float)k * 0.4f); const float nx = px + 10.5f * sinf(a), ny = py - 10.5f * cosf(a); LINE(q, 8 - (float)k * 0.8f, MU_WOOD, px, py, nx, ny); px = nx; py = ny; } /* a tree in the wind, early or late */
    static const float L[4][3] = { { -15, 6, 17 }, { 14, 2, 18 }, { -2, -13, 20 }, { 17, -16, 12 } }; static const uint32_t C[4] = { 0x1f7f7bffu, 0x2fa79cffu, 0x37b7a6ffu, 0x8fd9c0ffu }; for (int k = 0; k < 4; k++) ink_oval(q, px + L[k][0] + lean * 9 + 2 * sinf(T * 1.8f + L[k][0]), py + L[k][1], L[k][2], L[k][2] * 0.86f, 0, C[k], 0);
    for (int k = 0; k < 3; k++) { const float u = fmodf(T * 0.28f + (float)k / 3, 1), fx = px + (lean < 0 ? -1 : 1) * (14 + 60 * u), fy = py + 10 + 30 * u + 5 * sinf(u * 9), on = sinf(u * TAU / 2) * in1(fabsf(lean) * 3); if (on > 0.01f) POLY(q, faint(0x8fd9c0ffu, on), fx - 5, fy, fx, fy - 3, fx + 5, fy, fx, fy + 3); } ink_bead(q, now, MH_LEAN, px + lean * 6, py - 1, 0, MU_INK); mu_name(q, MW_LEAN, K_LEAN, x); agm_handle(to, MH_LEAN, 288, 490, 116, 144, K_LEAN, -1); }
  { const float x = 474; const int way = (int)(now->row[K_WAYS] + 0.5f); static const uint32_t C[3] = { 0xffd98affu, MU_RED, 0x2fa79cffu }; ink_box(q, x - 4, Y - 80, 8, 84, MU_WOOD); /* a signpost that shows how they pair up */
    for (int k = 0; k < 3; k++) { const float y = Y - 68 + (float)k * 23, d = k % 2 ? -1 : 1; const uint32_t c = k == way ? MU_INK : MU_HILL; sheet_move(q, x, y); sheet_turn(q, k == way ? 0.05f * sinf(T * 3) : 0); sheet_grow(q, d, 1); POLY(q, k == way ? C[k] : 0x4a5c80ffu, -26, -10, 25, -10, 37, 0, 25, 10, -26, 10); q->m = was;
      for (int e = -1; e <= 1; e += 2) { const float g = (float)e; if (k == 0) LINE(q, 2.2f, c, x - 16, y + g * 4, x + 14, y + g * 4); else if (k == 1) LINE(q, 2.2f, c, x - 14, y + g * 5, x + 14, y - g * 5); else { ink_begin(q); for (int u = -15; u <= 15; u += 3) ink_to(q, x + (float)u, y + g * 3 + 3.4f * sinf((float)u * 0.35f + g * 1.4f)); ink_line(q, 2.2f, c); } } } mu_name(q, MW_WAYS, K_WAYS, x); agm_handle(to, MH_WAYS, 418, 490, 112, 144, K_WAYS, -1)->flags = AGM_STEPS; }
  { const float x = 604; LINE(q, 1.8f, 0x9db7dd8cu, x - 42, Y - 10 - trail * 30, x + 42, Y - 10 + trail * 30); /* who sets off first */
    for (int k = 0; k < 5; k++) { const float u = ((float)k - 2) / 2, X = x + u * 42, y = Y - 42 + u * trail * 30 + 2 * sinf(T * 2 + (float)k), f = sinf(T * 8 + (float)k * 1.2f); POLY(q, MU_COL[k], X + 13, y, X - 10, y - 5, X - 10, y + 6); POLY(q, MU_CRM, X + 3, y - 1, X - 6, y - 2, X - 4, y - 5 - 11 * f); if (fabsf(trail) > 0.04f) ink_number(q, trail > 0 ? (float)k + 1 : 5 - (float)k, AGM_AS_COUNT, X, y - 19, 16, 0x9db7ddffu, 0, AGM_CENTER); } ink_bead(q, now, MH_TRAIL, x + 42, Y - 10 + trail * 30, 0, MU_INK); mu_name(q, MW_TRAIL, K_TRAIL, x); agm_handle(to, MH_TRAIL, 542, 496, 126, 138, K_TRAIL, -1); }
  { const float x = 742, w = 18 + 13 * body, h = 22 + 20 * body, by = Y - 26, hy = by - h * 0.55f; ink_box(q, x - 4, Y - 28, 8, 32, MU_WOOD); ink_box(q, x - w, by - h, 2 * w, h, 0xc98250ffu); for (int k = 1; k < 5; k++) { const float y = by - h * (float)k / 5 + 1.4f * loud * sinf(T * 30 + (float)k); LINE(q, 1.5f, 0x7a3e2b59u, x - w + 2, y, x + w - 2, y); } /* a house of wood round the sound */
    POLY(q, MU_RED, x - w - 9, by - h + 2, x, by - h - 15 - 9 * body, x + w + 9, by - h + 2); mu_disc(q, x, hy, 5 + 5.5f * body + 1.5f * loud * body, 0x2a1420ffu); LINE(q, 3, MU_CRM, x, hy + 11 + 6 * body, x, hy + 17 + 6 * body); for (int k = 0; k < 2; k++) { const float u = fmodf(T * 0.9f + (float)k * 0.5f, 1), on = (1 - u) * body * loud * 1.4f; if (on < 0.02f) continue; ink_begin(q); ink_arc(q, x, hy, 10 + 34 * u, 10 + 34 * u, -0.7f, 0.7f, 8); ink_line(q, 2.4f, faint(MU_CRM, on)); } ink_bead(q, now, MH_BODY, x, by - h - 7 - 4 * body, 0, MU_INK); mu_name(q, MW_BODY, K_BODY, x); agm_handle(to, MH_BODY, 684, 490, 116, 144, K_BODY, -1); }
  { const int set = now->row[K_WHOLE] > 0.5f; const float x = 888, o = near(&s->arm, set ? 1 : 0, now, 0.10f), a = mixf(0.55f, -0.75f, o) + (set ? 0.10f * sinf(T * 4) : 0), c = cosf(a), d = sinf(a); LINE(q, 5, MU_WOOD, x, Y + 4, x, Y - 52); /* the scarecrow lifts its arms, and every bird has to go */
    for (int e = -1; e <= 1; e += 2) { const float g = (float)e, ex = x + g * 36 * c, ey = Y - 46 + 36 * d; LINE(q, 9, MU_YEL, x, Y - 46, ex, ey); for (int k = -1; k <= 1; k++) LINE(q, 2.2f, 0xffe08affu, ex, ey, ex + g * 8 * cosf(a + (float)k * 0.5f), ey + 8 * sinf(a + (float)k * 0.5f)); } POLY(q, 0x2f6fa0ffu, x - 15, Y - 52, x + 15, Y - 52, x + 19, Y - 14, x - 19, Y - 14); POLY(q, MU_RED, x - 5, Y - 32, x + 7, Y - 32, x + 7, Y - 20, x - 5, Y - 20); mu_disc(q, x, Y - 63, 12, 0xf2d3a0ffu); POLY(q, 0x8b4a6effu, x - 19, Y - 70, x + 19, Y - 70, x + 9, Y - 74, x + 2, Y - 92, x - 9, Y - 74);
    mu_disc(q, x - 4, Y - 63, 1.8f, MU_INK); mu_disc(q, x + 5, Y - 63, 1.8f, MU_INK); LINE(q, 2, MU_INK, x - 4, Y - 56 + 1.5f * o, x + 1, Y - 54 - 1.5f * o, x + 6, Y - 56 + 1.5f * o); mu_name(q, MW_WHOLE, K_WHOLE, x); agm_handle(to, MH_WHOLE, 828, 484, 122, 150, K_WHOLE, -1)->flags = AGM_STEPS; }
}
#endif
