/* layout_check.c - the check of touch/glow_layout.c against touch/layouts.md, 40 cases. Built and run by run.sh.
 * The notes of the grid are held against ROLI's own code (layout_roli.h); the rest against the numbers in the spec.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "glow_layout.h"
#include "layout_roli.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAJOR 0xAB5u
#define DOWN GLOW_T_DOWN
#define MOVE GLOW_T_MOVE
#define UP GLOW_T_UP
static int fails, said;
static const char *in_case;
static void bad(const char *f, ...)
{ va_list a; va_start(a, f); fails++; if (said++ < 4) { printf("  %s: ", in_case); vprintf(f, a); printf("\n"); } va_end(a); }
static int near_(double a, double b) { return fabs(a - b) < 2e-3; }

/* the layout engine between two fences, so that a write outside it shows */
#define FENCE 4096
static struct { unsigned char a[FENCE]; glow_lay l; unsigned char b[FENCE]; } box_;
#define L (&box_.l)
static glow_lay_event ev[GLOW_LAY_EVENTS + 8]; static int nev;
static void fences(void) { for (int i = 0; i < FENCE; i++) if (box_.a[i] != 0xA5 || box_.b[i] != 0xA5) { bad("memory outside glow_lay was written"); memset(box_.a, 0xA5, FENCE); memset(box_.b, 0xA5, FENCE); return; } }
static void fresh(void) { memset(&box_, 0xA5, sizeof box_); glow_lay_init(L); }
static int go(int phase, int id, double x, double y, double z)
{
  memset(ev, 0xA5, sizeof ev);
  nev = glow_lay_touch(L, phase, id, (float)x, (float)y, (float)z, ev, GLOW_LAY_EVENTS);
  for (size_t i = 0; i < 8 * sizeof ev[0]; i++) if (((unsigned char *)&ev[GLOW_LAY_EVENTS])[i] != 0xA5) { bad("wrote past cap events"); break; }
  if (nev < 0 || nev > GLOW_LAY_EVENTS) { bad("returned %d events", nev); nev = 0; }
  return nev;
}
static const char *WHAT[] = { "ON", "OFF", "BEND", "SLIDE", "PRESS", "CONTROL" };
static void show_events(void)
{ if (said <= 4) { printf("      it sent:"); for (int i = 0; i < nev; i++) printf(" %s(%s%d %.3f)", ev[i].what < 6 ? WHAT[ev[i].what] : "?", ev[i].what == GLOW_E_CONTROL ? "c" : "n", ev[i].what == GLOW_E_CONTROL ? ev[i].control : ev[i].note, ev[i].v); printf(" (%d events)\n", nev); } }
/* event i is what / note or control / v */
static int is(int i, int what, int which, double v)
{
  if (i < nev && ev[i].what == what && (what == GLOW_E_CONTROL ? ev[i].control : ev[i].note) == which && near_(ev[i].v, v)) return 1;
  bad("event %d should be %s(%s%d %.3f)", i, WHAT[what], what == GLOW_E_CONTROL ? "c" : "n", which, v); show_events(); return 0;
}
static int count(int n) { if (nev == n) return 1; bad("%d events where %d were due", nev, n); show_events(); return 0; }
static const glow_lay_event *find(int what) { for (int i = 0; i < nev; i++) if (ev[i].what == what) return &ev[i]; return 0; }

static const uint32_t KIT[16] = { 0x101010, 0x201010, 0x301010, 0x401010, 0x501010, 0x601010, 0x701010, 0x801010, 0xFFFFFF, 0xA01010, 0xB01010, 0xC01010, 0xD01010, 0xE01010, 0xF01010, 0x102030 };
static glow_lay_key key(int home, uint32_t scale, int tag)
{ glow_lay_key k; memset(&k, 0, sizeof k); k.home = home; k.steps = 12; k.scale = scale; k.col[0] = 0xF0780A; k.col[1] = 0x0050C8; k.tag = tag; return k; }
static void set1(glow_zone z, glow_lay_key k) { glow_layout g; memset(&g, 0, sizeof g); g.name = "one"; g.zone[0] = z; glow_lay_set(L, &g, &k); memset(&g, 0x77, sizeof g); memset(&k, 0x77, sizeof k); }
static void made(int i, glow_lay_key k) { glow_lay_set(L, &GLOW_MADE[i], &k); }
static glow_zone grid(int cols, int rows, int degrees, int row_step, int glide, double soft)
{ glow_zone z; memset(&z, 0, sizeof z); z.kind = GLOW_Z_GRID; z.w = z.h = 15; z.cols = (uint8_t)cols; z.rows = (uint8_t)rows; z.degrees = (uint8_t)degrees; z.row_step = (uint8_t)row_step; z.glide = (uint8_t)glide; z.soft = (float)soft; return z; }
static glow_zone strip(int x, int y, int w, int h, int control)
{ glow_zone z; memset(&z, 0, sizeof z); z.kind = GLOW_Z_STRIP; z.x = (uint8_t)x; z.y = (uint8_t)y; z.w = (uint8_t)w; z.h = (uint8_t)h; z.control = (uint8_t)control; z.rest = 0.5f; return z; }
static unsigned rng = 1; static double rnd(void) { rng = rng * 1664525u + 1013904223u; return (rng >> 8) / 16777216.0; }

/* ==== the notes ==== */
static void c_roli(void)
{
  for (int i = 0; i < (int)(sizeof ROLI_GRID / sizeof ROLI_GRID[0]); i++) {
    const roli_row *q = &ROLI_GRID[i];
    fresh(); set1(grid(5, 5, q->degrees, 5, GLOW_G_SMOOTH, 0.5), key(q->home, q->scale, 0));
    for (int p = 0; p < 25; p++) {
      go(DOWN, 0, (p % 5 + q->fx) * 3, (p / 5 + q->fy) * 3, 0.5);
      if (nev != 1 || ev[0].what != GLOW_E_ON || ev[0].note != q->note[p] || !near_(ev[0].pitch, q->note[p]))
      { bad("scale %03X, %s, home %d: pad %d from the top left should play %d", q->scale, q->degrees ? "degrees" : "semitones", q->home, p, q->note[p]); show_events(); }
      go(UP, 0, 0, 0, 0.2);
    }
  }
}
static void one_note(double x, double y, int note)
{ go(DOWN, 3, x, y, 0.5); if (note < 0) count(0); else if (count(1)) is(0, GLOW_E_ON, note, 0.5); go(UP, 3, x, y, 0.4); if (note < 0) count(0); else if (count(1)) is(0, GLOW_E_OFF, note, 0.4); }
static void c_octaves(void)
{
  fresh(); set1(grid(8, 2, 1, 0, GLOW_G_SMOOTH, 0), key(48, MAJOR, 0));             /* a row an octave: 7 notes of the scale */
  one_note(0.5, 14, 48); one_note(14.5, 14, 60); one_note(0.5, 1, 60); one_note(14.5, 1, 72); one_note(5, 1, 64);
  set1(grid(8, 2, 1, 0, GLOW_G_SMOOTH, 0), key(48, 0x4A9, 0));                      /* five notes: 0 3 5 7 10 */
  one_note(0.5, 1, 60); one_note(14.5, 14, 48 + 17);
  glow_zone z = grid(5, 4, 0, 0, GLOW_G_SMOOTH, 0); z.base = -5; set1(z, key(60, MAJOR, 0));   /* semitones, rows an octave, five below */
  one_note(0.5, 14, 55); one_note(0.5, 10, 67); one_note(14, 1, 55 + 4 + 36);
  z = grid(5, 4, 1, 2, GLOW_G_SMOOTH, 0); z.base = -12; set1(z, key(60, MAJOR, 0));            /* rows two notes of the scale apart: a column is a chord */
  one_note(1, 14, 48); one_note(1, 10, 52); one_note(1, 6, 55); one_note(1, 1, 59);
}
static void c_silent(void)
{
  fresh(); glow_zone z = grid(5, 5, 0, 5, GLOW_G_SMOOTH, 0); z.base = -10; set1(z, key(4, MAJOR, 0));   /* -6 .. 18 */
  one_note(0.5, 14, -1); one_note(4, 11, 0); one_note(1, 11, -1); one_note(7, 11, 1);
  go(DOWN, 1, 0.5, 14, 0.5); go(MOVE, 1, 14, 14, 0.5); count(0); go(UP, 1, 0, 0, 0);  count(0);
  set1(grid(5, 5, 0, 5, GLOW_G_SMOOTH, 0), key(115, MAJOR, 0)); one_note(7, 8, 127); one_note(10, 8, -1);
  z = grid(5, 5, 1, 5, GLOW_G_SMOOTH, 0); z.base = -24; set1(z, key(12, MAJOR, 0)); one_note(1, 14, -1); one_note(7, 11, 0);
}
static void c_steps(void)
{
  fresh(); glow_lay_key k = key(30, 1u | 1u << 3 | 1u << 6 | 1u << 8 | 1u << 11 | 1u << 14 | 1u << 17, 0); k.steps = 19;  /* 19 notes an octave, a scale of 7 */
  set1(grid(5, 5, 1, 7, GLOW_G_SMOOTH, 0), k); one_note(1, 14, 30); one_note(4, 14, 33); one_note(1, 11, 49); one_note(13, 11, 60);
  set1(grid(5, 5, 0, 0, GLOW_G_SMOOTH, 0), k); one_note(4, 11, 50);
  k.scale = 0; set1(grid(5, 5, 1, 0, GLOW_G_SMOOTH, 0), k); one_note(4, 11, 50);          /* no scale: every step */
  k = key(30, 0xFFFFF000u, 0); set1(grid(5, 5, 1, 5, GLOW_G_SMOOTH, 0), k); one_note(4, 11, 36);   /* bits past the octave do not count */
  k.steps = 0; k.scale = MAJOR; set1(grid(5, 5, 1, 7, GLOW_G_SMOOTH, 0), k); one_note(4, 11, 44);
}
static float TUNED[128];
static void c_tuning(void)
{
  for (int i = 0; i < 128; i++) TUNED[i] = (float)(60 + (i - 60) * 12.0 / 19.0);
  fresh(); glow_lay_key k = key(60, 0, 0); k.steps = 19; k.tuning = TUNED; set1(grid(5, 5, 0, 5, GLOW_G_SMOOTH, 0.5), k);
  go(DOWN, 0, 1.5, 13, 0.5); if (is(0, GLOW_E_ON, 60, 0.5) && !near_(ev[0].pitch, 60)) bad("pitch %.3f, not 60", ev[0].pitch);
  go(MOVE, 0, 7.5, 13, 0.5); is(0, GLOW_E_BEND, 60, 24.0 / 19.0);
  go(DOWN, 1, 4.5, 10, 0.5); if (is(0, GLOW_E_ON, 66, 0.5) && !near_(ev[0].pitch, TUNED[66])) bad("pitch %.3f, not %.3f", ev[0].pitch, TUNED[66]);
  go(UP, 0, 0, 0, 0); for (int i = 0; i < 128; i++) TUNED[i] = (float)i; TUNED[61] = 60.8f; TUNED[62] = 62.4f; k.steps = 12; set1(grid(5, 5, 0, 5, GLOW_G_SMOOTH, 0), k);   /* steps of 0.8, 1.6, 0.6 */
  static const struct { double x, b; } Q[] = { { 3, -0.4 }, { 1.5, -0.8 }, { 6, 0.8 }, { 7.5, 1.6 }, { 9, 1.9 }, { 10.5, 2.2 } };
  for (int i = 0; i < 6; i++) { go(DOWN, 0, 4.5, 13, 0.5); go(MOVE, 0, Q[i].x, 13, 0); is(0, GLOW_E_BEND, 61, Q[i].b); go(UP, 0, 0, 0, 0); }
}
/* ==== gliding ==== */
static double bend_to(double x0, double x, double y)
{ go(DOWN, 0, x0, y, 0.5); go(MOVE, 0, x, y, 0); const glow_lay_event *e = find(GLOW_E_BEND); const double b = e ? e->v : 0; go(UP, 0, 0, 0, 0); return b; }
static void c_landing(void)
{
  rng = 5; fresh(); set1(grid(8, 2, 1, 0, GLOW_G_SMOOTH, 0.4), key(48, MAJOR, 0));
  for (int i = 0; i < 400; i++) { const double x = rnd() * 14.99, b = bend_to(x, x, 3); if (!near_(b, 0)) { bad("landed at x %.3f and did not move, yet the bend is %.3f", x, b); return; } }
}
static void c_centres(void)
{
  static const int N[8] = { 0, 2, 4, 5, 7, 9, 11, 12 };
  rng = 6; fresh(); set1(grid(8, 2, 1, 0, GLOW_G_SMOOTH, 0.4), key(48, MAJOR, 0));
  for (int i = 0; i < 600; i++) {
    const double x0 = rnd() * 14.99; const int a = (int)(x0 * 8 / 15), c = (int)(rnd() * 8); if (a == c) continue;
    const double b = bend_to(x0, (c + 0.5) * 15 / 8, 3);
    if (!near_(b, N[c] - N[a])) { bad("landed at x %.3f (pad %d), slid to the middle of pad %d: bend %.3f, not %d", x0, a, c, b, N[c] - N[a]); return; }
  }
}
static void c_curve(void)
{
  /* 5 pads, 3 cells each, a semitone apart; landed in the middle of pad 1 (x 4.5): pad 2's middle is x 7.5 */
  static const struct { double soft, x, b; } Q[] = {
    { 0, 5.25, 0.25 }, { 0, 6, 0.5 }, { 0, 6.9, 0.8 }, { 0.5, 4.8, 0.05 }, { 0.5, 5.25, 0.125 }, { 0.5, 5.7, 0.35 }, { 0.5, 6, 0.5 }, { 0.5, 6.75, 0.875 }, { 0.5, 7.2, 0.95 },
    { 1, 5.1, 0 }, { 1, 5.25, 0 }, { 1, 5.7, 0.3 }, { 1, 6, 0.5 }, { 1, 6.9, 1 }, { 0.5, 3.9, -0.1 }, { 0.5, 3, -0.5 }, { 1, 2.7, -0.7 }, { 0.5, 13.8, 3.05 } };
  fresh();
  for (int i = 0; i < (int)(sizeof Q / sizeof Q[0]); i++) {
    set1(grid(5, 5, 0, 5, GLOW_G_SMOOTH, Q[i].soft), key(48, MAJOR, 0));
    const double b = bend_to(4.5, Q[i].x, 7); if (!near_(b, Q[i].b)) bad("soft %.1f, from x 4.5 to x %.2f: bend %.3f, not %.3f", Q[i].soft, Q[i].x, b, Q[i].b);
  }
  /* landed off the middle (x 5.4, 0.8 of the way through pad 1): that is where its note is; pad 2 stays at 7.5, pad 0 at 1.5 */
  static const struct { double x, b; } P[] = { { 6.45, 0.5 }, { 5.925, 0.125 }, { 6.975, 0.875 }, { 3.45, -0.5 }, { 4.62, -0.1 }, { 9, 1.5 } };
  set1(grid(5, 5, 0, 5, GLOW_G_SMOOTH, 0.5), key(48, MAJOR, 0));
  for (int i = 0; i < (int)(sizeof P / sizeof P[0]); i++) { const double b = bend_to(5.4, P[i].x, 7); if (!near_(b, P[i].b)) bad("landed at x 5.4, slid to x %.3f: bend %.3f, not %.3f", P[i].x, b, P[i].b); }
}
static void c_smooth(void)
{
  rng = 9; fresh(); set1(grid(8, 2, 1, 0, GLOW_G_SMOOTH, 0.7), key(48, MAJOR, 0));
  for (int i = 0; i < 40; i++) {
    const double x0 = rnd() * 14.99; go(DOWN, 0, x0, 3, 0.5); double was = -99;
    for (double x = 0; x < 15; x += 0.02) {
      go(MOVE, 0, x, 3, 0); const glow_lay_event *e = find(GLOW_E_BEND); const double b = e ? e->v : was < -98 ? -99 : was;
      if (was > -98 && (b < was - 1e-4 || b > was + 0.15)) { bad("landed at x %.3f: at x %.2f the pitch goes from %.3f to %.3f (it should only rise, without a jump)", x0, x, was, b); go(UP, 0, 0, 0, 0); return; }
      was = b;
    }
    go(UP, 0, 0, 0, 0);
  }
}
static void c_edges(void)
{
  fresh(); glow_zone z = grid(4, 1, 1, 0, GLOW_G_SMOOTH, 0); z.x = 3; z.w = 8; z.h = 6; set1(z, key(60, MAJOR, 0));     /* 60 62 64 65, pads 2 cells wide from x 3 to 11; beyond: 59 and 67 */
  double b = bend_to(4, 3, 3); if (!near_(b, -0.5)) bad("the left edge of the first pad: bend %.3f, not -0.5 (half way to the note below)", b);
  b = bend_to(4, 0.2, 3); if (!near_(b, -0.5)) bad("past the zone's left edge: bend %.3f, not -0.5 (it stays at the edge)", b);
  b = bend_to(4, 14.9, 3); if (!near_(b, 6)) bad("past the zone's right edge: bend %.3f, not 6 (half way from 65 to 67)", b);
  z.x = 0; z.w = 15; z.cols = 5; z.degrees = 0; set1(z, key(0, MAJOR, 0));                                             /* nothing below note 0 */
  b = bend_to(1.5, 0, 3); if (!near_(b, 0)) bad("no note below: bend %.3f, not 0", b);
  set1(z, key(125, MAJOR, 0)); b = bend_to(1.5, 9, 3); if (!near_(b, 2)) bad("no note above 127: bend %.3f, not 2", b);
  z.cols = 1; set1(z, key(60, MAJOR, 0)); b = bend_to(7.5, 11.25, 3); if (!near_(b, 0.25)) bad("one wide pad: bend %.3f, not 0.25", b);
}
static void c_slide(void)
{
  fresh(); made(GLOW_MADE_KEYS, key(48, MAJOR, 0));
  go(DOWN, 0, 4.5, 6.5, 0.5); go(MOVE, 0, 4.5, 5, 0); if (count(1)) is(0, GLOW_E_SLIDE, 54, 0.75);
  go(MOVE, 0, 4.5, 8, 0); if (count(1)) is(0, GLOW_E_SLIDE, 54, 0.25);
  go(MOVE, 0, 4.5, 1, 0); if (count(1)) is(0, GLOW_E_SLIDE, 54, 1);
  go(MOVE, 0, 4.5, 0, 0); count(0);
  go(MOVE, 0, 4.5, 14.9, 0); if (count(1)) is(0, GLOW_E_SLIDE, 54, 0);
  go(MOVE, 0, 4.5, 6.5, 0); if (count(1)) is(0, GLOW_E_SLIDE, 54, 0.5);
}
static void c_sent_once(void)
{
  fresh(); made(GLOW_MADE_KEYS, key(48, MAJOR, 7));
  go(DOWN, 5, 4.5, 6.5, 0.8); if (count(1) && is(0, GLOW_E_ON, 54, 0.8)) if (ev[0].id != 5 || ev[0].tag != 7) bad("id %d tag %d, not 5 and 7", ev[0].id, ev[0].tag);
  go(MOVE, 5, 4.5, 6.5, 0); count(0);
  go(MOVE, 5, 6, 5, 0.3); if (count(3)) { is(0, GLOW_E_BEND, 54, 0.5); is(1, GLOW_E_SLIDE, 54, 0.75); is(2, GLOW_E_PRESS, 54, 0.3); }
  go(MOVE, 5, 6, 5, 0.3); count(0); go(MOVE, 5, 6, 5, 0.4); if (count(1)) is(0, GLOW_E_PRESS, 54, 0.4);
  go(MOVE, 5, 7.5, 5, 0.4); if (count(1)) is(0, GLOW_E_BEND, 54, 1);
  go(UP, 5, 0, 0, 0.9); if (count(1)) is(0, GLOW_E_OFF, 54, 0.9);
  go(MOVE, 5, 6, 5, 0.6); count(0); go(UP, 5, 6, 5, 0.6); count(0);
}
static void c_strike(void)
{
  fresh(); made(GLOW_MADE_BASS, key(36, MAJOR, 0));
  go(DOWN, 0, 1, 11, 0); is(0, GLOW_E_ON, 36, 0.01); go(DOWN, 1, 4, 11, 1.7); is(0, GLOW_E_ON, 37, 1); go(DOWN, 2, 7, 11, -3); is(0, GLOW_E_ON, 38, 0.01);
  go(MOVE, 1, 4, 11, 1.4); is(0, GLOW_E_PRESS, 37, 1); go(UP, 1, 0, 0, 2); is(0, GLOW_E_OFF, 37, 1);
}
/* ==== the harp, the kit ==== */
static void c_strum(void)
{
  fresh(); made(GLOW_MADE_PLUCK, key(48, MAJOR, 0));                              /* pads 1.875 wide: 48 50 52 53 55 57 59 60 */
  go(DOWN, 0, 0.9, 10, 0.6); is(0, GLOW_E_ON, 48, 0.6);
  go(MOVE, 0, 1.5, 10, 0.2); if (count(1)) is(0, GLOW_E_PRESS, 48, 0.2);          /* still on the pad: no bend */
  go(MOVE, 0, 2.5, 10, 0.3); if (count(3)) { is(0, GLOW_E_OFF, 48, 0); is(1, GLOW_E_ON, 50, 0.3); is(2, GLOW_E_PRESS, 50, 0.3); }
  go(MOVE, 0, 8, 8.5, 0.02);
  if (count(8)) { is(0, GLOW_E_OFF, 50, 0); is(1, GLOW_E_ON, 52, 0.1); is(2, GLOW_E_OFF, 52, 0); is(3, GLOW_E_ON, 53, 0.1); is(4, GLOW_E_OFF, 53, 0); is(5, GLOW_E_ON, 55, 0.1); is(6, GLOW_E_SLIDE, 55, 0.75); is(7, GLOW_E_PRESS, 55, 0.02); }
  go(MOVE, 0, 5, 8.5, 0.5); if (count(6)) { is(0, GLOW_E_OFF, 55, 0); is(1, GLOW_E_ON, 53, 0.5); is(2, GLOW_E_OFF, 53, 0); is(3, GLOW_E_ON, 52, 0.5); is(4, GLOW_E_SLIDE, 52, 0.75); is(5, GLOW_E_PRESS, 52, 0.5); }
  go(MOVE, 0, 5, 2, 0.5); if (nev != 1) count(1); else is(0, GLOW_E_SLIDE, 52, 1);   /* up into the other harp: still this row */
  go(UP, 0, 0, 0, 0.1); if (count(1)) is(0, GLOW_E_OFF, 52, 0.1);
}
static void c_strum_gap(void)
{
  fresh(); glow_zone z = grid(5, 1, 0, 5, GLOW_G_STEP, 0); set1(z, key(125, MAJOR, 0));     /* 125 126 127 - - */
  go(DOWN, 0, 4, 5, 0.5); is(0, GLOW_E_ON, 126, 0.5);
  go(MOVE, 0, 13, 5, 0.5); if (count(3)) { is(0, GLOW_E_OFF, 126, 0); is(1, GLOW_E_ON, 127, 0.5); is(2, GLOW_E_OFF, 127, 0); }
  go(MOVE, 0, 13, 3, 0.7); count(0);
  go(MOVE, 0, 7, 5, 0.4); if (count(2)) { is(0, GLOW_E_ON, 127, 0.4); is(1, GLOW_E_PRESS, 127, 0.4); }
  go(MOVE, 0, 13, 5, 0.4); if (count(1)) is(0, GLOW_E_OFF, 127, 0);
  go(UP, 0, 0, 0, 0.4); count(0);
}
static void c_still(void)
{
  fresh(); glow_lay_key k = key(36, 0, 0); k.drums = KIT; made(GLOW_MADE_DRUMS, k);
  one_note(1, 11, 36); one_note(14, 11, 39); one_note(1, 1, 48); one_note(14, 1, 51); one_note(7.4, 7, 41);
  go(DOWN, 0, 1, 11, 0.9); go(MOVE, 0, 14, 11, 0.4); if (count(1)) is(0, GLOW_E_PRESS, 36, 0.4); go(MOVE, 0, 14, 8, 0.4); if (count(1)) is(0, GLOW_E_SLIDE, 36, 1); go(UP, 0, 0, 0, 0); is(0, GLOW_E_OFF, 36, 0);
}
/* ==== whose finger it is ==== */
static void c_owner(void)
{
  fresh(); made(GLOW_MADE_KEYS, key(48, MAJOR, 0));
  go(DOWN, 0, 13.5, 11, 0.5); is(0, GLOW_E_ON, 52, 0.5);
  go(MOVE, 0, 13.5, 14, 0); if (count(1)) is(0, GLOW_E_SLIDE, 52, 0); if (!near_(L->value[0], 0.5)) bad("a finger from the grid moved the strip");
  go(DOWN, 1, 10, 14, 0.5); count(0); go(MOVE, 1, 10, 3, 0.9); count(0); go(MOVE, 1, 12.2, 3, 0.9); if (count(1)) is(0, GLOW_E_CONTROL, 0, 0.75); go(UP, 1, 0, 0, 0); count(0);
  go(DOWN, 2, 4.5, 13, 0.5); count(0); go(MOVE, 2, 4.5, 3, 0.9); count(0); go(UP, 2, 0, 0, 0.5); count(0);     /* between the pedal and the strip: nothing */
  go(DOWN, 2, 14.999, 11.999, 0.5); is(0, GLOW_E_ON, 52, 0.5); go(DOWN, 3, 15, -4, 0.5); is(0, GLOW_E_ON, 67, 0.5); go(DOWN, 4, 90, 90, 0.5); count(0); if (L->lead[2] != 4) bad("a finger at the bottom right corner is on the strip");
}
static void c_first_zone(void)
{
  glow_layout g; memset(&g, 0, sizeof g); g.zone[1] = strip(0, 0, 15, 5, 1); g.zone[2] = strip(0, 3, 15, 5, 2); g.zone[4] = strip(0, 0, 15, 15, 0); glow_lay_key k = key(48, 0, 0);
  fresh(); glow_lay_set(L, &g, &k);
  go(DOWN, 0, 14.9, 4, 0.5); if (count(1)) is(0, GLOW_E_CONTROL, 1, 1); go(DOWN, 1, 14.9, 5, 0.5); if (count(1)) is(0, GLOW_E_CONTROL, 2, 1); go(DOWN, 2, 14.9, 8, 0.5); if (count(1)) is(0, GLOW_E_CONTROL, 0, 1);
}
static void c_nonsense(void)
{
  fresh(); made(GLOW_MADE_KEYS, key(48, MAJOR, 0));
  go(DOWN, 0, NAN, 3, 0.5); count(0); go(MOVE, 0, 3, 3, 0.5); count(0); go(DOWN, 0, 3, INFINITY, 0.5); count(0); go(DOWN, 0, 3, 3, NAN); count(0);
  go(DOWN, 0, 4.5, 6.5, 0.5); go(MOVE, 0, NAN, 3, 0.5); count(0); go(MOVE, 0, 3, NAN, 0.5); count(0); go(MOVE, 0, 3, 3, -INFINITY); count(0);
  go(MOVE, 0, 4.5, 6.5, 0.25); if (count(1)) is(0, GLOW_E_PRESS, 54, 0.25);
  go(UP, 0, NAN, NAN, NAN); if (count(1)) is(0, GLOW_E_OFF, 54, 0);
  go(DOWN, -1, 3, 3, 0.5); count(0); go(DOWN, 16, 3, 3, 0.5); count(0); go(DOWN, 1000000, 3, 3, 0.5); count(0); go(0, 0, 3, 3, 0.5); count(0); go(4, 0, 3, 3, 0.5); count(0);
  go(MOVE, 9, 3, 3, 0.5); count(0); go(UP, 9, 3, 3, 0.5); count(0); go(DOWN, 15, 1, 1, 0.5); is(0, GLOW_E_ON, 63, 0.5);
}
static void c_twice(void)
{
  fresh(); made(GLOW_MADE_BASS, key(36, MAJOR, 0));
  go(DOWN, 0, 1, 11, 0.5); go(DOWN, 0, 4, 11, 0.7); if (count(2)) { is(0, GLOW_E_OFF, 36, 0); is(1, GLOW_E_ON, 37, 0.7); }
  go(DOWN, 0, 14.9, 14, 0.7); if (count(2)) { is(0, GLOW_E_OFF, 37, 0); is(1, GLOW_E_CONTROL, 0, 1); }
  go(DOWN, 0, 1, 11, 0.7); if (count(2)) { is(0, GLOW_E_CONTROL, 0, 0.5); is(1, GLOW_E_ON, 36, 0.7); }
}
static void c_unset(void)
{
  fresh(); if (!near_(L->value[0], 0.5) || !near_(L->value[1], 0.5) || !near_(L->value[2], 0.5) || !near_(L->value[3], 0)) bad("the controls do not start at 0.5 0.5 0.5 0");
  go(DOWN, 0, 3, 3, 0.5); count(0); go(MOVE, 0, 5, 3, 0.5); count(0);
  glow_lay_rect r[4]; if (glow_lay_draw(L, r, 4) != 0) bad("something is drawn before a layout is set");
  made(GLOW_MADE_BASS, key(36, MAJOR, 0)); go(MOVE, 0, 5, 3, 0.5); count(0); go(UP, 0, 5, 3, 0.5); count(0); go(DOWN, 0, 1, 11, 0.5); is(0, GLOW_E_ON, 36, 0.5);
}
static void c_cap(void)
{
  fresh(); made(GLOW_MADE_PLUCK, key(48, MAJOR, 0)); go(DOWN, 0, 0.5, 10, 0.5);
  glow_lay_event e[6]; memset(e, 0xA5, sizeof e); const int n = glow_lay_touch(L, MOVE, 0, 14.5f, 10, 0.5f, e, 3);
  if (n != 3 || e[0].what != GLOW_E_OFF || e[1].note != 50) bad("room for 3 events: it returned %d", n);
  for (size_t i = 0; i < 3 * sizeof e[0]; i++) if (((unsigned char *)&e[3])[i] != 0xA5) { bad("room for 3 events: a fourth was written"); break; }
  glow_lay_rect r[8]; memset(r, 0xA5, sizeof r); if (glow_lay_draw(L, r, 5) != 5) bad("room for 5 rectangles: it should return 5"); if (r[5].x != 0xA5) bad("room for 5 rectangles: a sixth was written");
}
/* ==== strips, squares, buttons ==== */
static void c_strip(void)
{
  fresh(); set1(strip(0, 12, 15, 3, 2), key(48, 0, 9));
  go(DOWN, 0, 0.5, 13, 0.5); if (count(1) && is(0, GLOW_E_CONTROL, 2, 0) && ev[0].tag != 9) bad("tag %d, not 9", ev[0].tag); go(MOVE, 0, 14.5, 13, 0.5); is(0, GLOW_E_CONTROL, 2, 1); go(MOVE, 0, 14.8, 13, 0.5); count(0);
  go(MOVE, 0, 7.5, 13, 0.5); is(0, GLOW_E_CONTROL, 2, 0.5); go(MOVE, 0, 4.05, 2, 0.5); if (count(1)) is(0, GLOW_E_CONTROL, 2, 0.25); if (!near_(L->value[2], 0.25)) bad("value[2] is %.3f, not 0.25", L->value[2]);
  go(UP, 0, 0, 0, 0.5); count(0);
  set1(strip(2, 1, 3, 10, 1), key(48, 0, 0));                                                   /* upwards */
  go(DOWN, 0, 3, 10.7, 0.5); is(0, GLOW_E_CONTROL, 1, 0); go(MOVE, 0, 3, 1.5, 0.5); is(0, GLOW_E_CONTROL, 1, 1); go(MOVE, 0, 14, 8.2, 0.5); is(0, GLOW_E_CONTROL, 1, 0.25); go(UP, 0, 0, 0, 0);
  set1(strip(3, 3, 6, 6, 1), key(48, 0, 0)); go(DOWN, 0, 8.4, 5, 0.5); is(0, GLOW_E_CONTROL, 1, 1);   /* as wide as high: across */
}
static void c_newest(void)
{
  fresh(); set1(strip(0, 0, 15, 3, 0), key(48, 0, 0));
  go(DOWN, 4, 14.5, 1, 0.5); is(0, GLOW_E_CONTROL, 0, 1); go(DOWN, 1, 7.5, 1, 0.5); is(0, GLOW_E_CONTROL, 0, 0.5);
  go(MOVE, 4, 0.2, 1, 0.5); count(0); go(MOVE, 1, 4.05, 1, 0.5); is(0, GLOW_E_CONTROL, 0, 0.25);
  go(UP, 1, 0, 0, 0); count(0); go(MOVE, 4, 14.5, 1, 0.5); count(0); go(UP, 4, 0, 0, 0); count(0); go(DOWN, 4, 14.5, 1, 0.5); is(0, GLOW_E_CONTROL, 0, 1);
}
static void c_grab(void)
{
  fresh(); glow_zone z = strip(0, 0, 15, 3, 0); z.grab = 1; set1(z, key(48, 0, 0));
  go(DOWN, 0, 2, 1, 0.5); count(0); go(MOVE, 0, 2 + 1.38, 1, 0.5); if (count(1)) is(0, GLOW_E_CONTROL, 0, 0.6); go(MOVE, 0, 2, 1, 0.5); is(0, GLOW_E_CONTROL, 0, 0.5); go(UP, 0, 0, 0, 0); count(0);
  go(DOWN, 1, 1, 1, 0.5); count(0); go(MOVE, 1, 14.8, 1, 0.5); is(0, GLOW_E_CONTROL, 0, 1);                       /* 0.5 + 1: past the end */
  go(MOVE, 1, 14.8 - 1.38, 1, 0.5); if (count(1)) is(0, GLOW_E_CONTROL, 0, 0.9);                                  /* turning back moves it at once */
  glow_lay_show(L, 0, 0.2f); go(MOVE, 1, 14.8, 1, 0.5); is(0, GLOW_E_CONTROL, 0, 0.3);                            /* moved elsewhere meanwhile: on from there */
  go(DOWN, 2, 5, 1, 0.5); count(0); go(MOVE, 1, 10, 1, 0.5); count(0); go(MOVE, 2, 5 + 2.76, 1, 0.5); is(0, GLOW_E_CONTROL, 0, 0.5);
}
static void c_spring(void)
{
  fresh(); made(GLOW_MADE_BASS, key(36, MAJOR, 0));
  go(DOWN, 0, 14.5, 13, 0.5); is(0, GLOW_E_CONTROL, 0, 1); go(DOWN, 1, 0.3, 13, 0.5); is(0, GLOW_E_CONTROL, 0, 0); go(UP, 0, 0, 0, 0); count(0); go(UP, 1, 0, 0, 0); if (count(1)) is(0, GLOW_E_CONTROL, 0, 0.5);
  go(DOWN, 0, 7.5, 13, 0.5); count(0); go(UP, 0, 0, 0, 0); count(0);
}
static void c_square(void)
{
  fresh(); made(GLOW_MADE_FX, key(48, MAJOR, 0));                                       /* the square: x 0..15, y 6..12 */
  go(DOWN, 0, 14.6, 6.3, 0.5); if (count(2)) { is(0, GLOW_E_CONTROL, 0, 1); is(1, GLOW_E_CONTROL, 1, 1); }
  go(MOVE, 0, 7.5, 6.3, 0.5); if (count(1)) is(0, GLOW_E_CONTROL, 0, 0.5); go(MOVE, 0, 7.5, 10.2, 0.5); if (count(1)) is(0, GLOW_E_CONTROL, 1, 0.25); go(UP, 0, 0, 0, 0); count(0);
  glow_zone z = strip(0, 0, 15, 15, 1); z.kind = GLOW_Z_XY; z.control2 = 2; z.spring = 1; z.rest = 0.25f; set1(z, key(48, 0, 0));
  go(DOWN, 0, 14.6, 14.6, 0.5); if (count(2)) { is(0, GLOW_E_CONTROL, 1, 1); is(1, GLOW_E_CONTROL, 2, 0); } go(UP, 0, 0, 0, 0); if (count(2)) { is(0, GLOW_E_CONTROL, 1, 0.25); is(1, GLOW_E_CONTROL, 2, 0.25); }
  z.grab = 1; z.spring = 0; set1(z, key(48, 0, 0)); go(DOWN, 0, 5, 5, 0.5); count(0); go(MOVE, 0, 6.38, 3.62, 0.5); if (count(2)) { is(0, GLOW_E_CONTROL, 1, 0.35); is(1, GLOW_E_CONTROL, 2, 0.35); }
}
static void c_latch(void)
{
  fresh(); made(GLOW_MADE_KEYS, key(48, MAJOR, 0));
  go(DOWN, 0, 1, 13, 0.5); if (count(1)) is(0, GLOW_E_CONTROL, 3, 1); go(MOVE, 0, 9, 13, 0.5); count(0); go(DOWN, 1, 2, 14, 0.5); if (count(1)) is(0, GLOW_E_CONTROL, 3, 0); go(UP, 0, 0, 0, 0); count(0); go(UP, 1, 0, 0, 0); count(0);
  glow_lay_show(L, 3, 0.8f); go(DOWN, 0, 1, 13, 0.5); if (count(1)) is(0, GLOW_E_CONTROL, 3, 0); go(UP, 0, 0, 0, 0); glow_lay_show(L, 3, 0.5f); go(DOWN, 0, 1, 13, 0.5); if (count(1)) is(0, GLOW_E_CONTROL, 3, 1);
}
static void c_momentary(void)
{
  fresh(); glow_zone z = strip(0, 0, 6, 6, 3); z.kind = GLOW_Z_BUTTON; set1(z, key(48, 0, 0));
  go(DOWN, 0, 1, 1, 0.5); is(0, GLOW_E_CONTROL, 3, 1); go(DOWN, 1, 2, 2, 0.5); count(0); go(UP, 0, 0, 0, 0); count(0); go(UP, 1, 0, 0, 0); if (count(1)) is(0, GLOW_E_CONTROL, 3, 0);
  go(DOWN, 0, 1, 1, 0.5); is(0, GLOW_E_CONTROL, 3, 1); go(MOVE, 0, 14, 14, 0.5); count(0); go(UP, 0, 0, 0, 0); is(0, GLOW_E_CONTROL, 3, 0);
}
/* ==== another layout while fingers are down ==== */
static void c_change_note(void)
{
  fresh(); made(GLOW_MADE_LEAD, key(48, MAJOR, 1)); go(DOWN, 0, 0.9, 10, 0.5); is(0, GLOW_E_ON, 48, 0.5); go(DOWN, 1, 14, 10, 0.5); is(0, GLOW_E_ON, 60, 0.5);
  made(GLOW_MADE_BASS, key(24, 0x5AD, 2));
  go(MOVE, 0, 4.6875, 10, 0.5); if (count(2)) { is(0, GLOW_E_BEND, 48, 4); is(1, GLOW_E_PRESS, 48, 0.5); if (ev[0].tag != 1) bad("a held note's tag became %d", ev[0].tag); }
  go(DOWN, 2, 1, 11, 0.5); if (is(0, GLOW_E_ON, 24, 0.5) && ev[0].tag != 2) bad("the new note's tag is %d, not 2", ev[0].tag);
  made(GLOW_MADE_BASS, key(25, 0x5AD, 3));                                                       /* and another key under that one */
  go(MOVE, 2, 7.5, 11, 0); if (is(0, GLOW_E_BEND, 24, 2) && ev[0].tag != 2) bad("tag %d, not 2", ev[0].tag);
  go(UP, 1, 0, 0, 0.3); if (count(1) && is(0, GLOW_E_OFF, 60, 0.3) && ev[0].tag != 1) bad("tag %d, not 1", ev[0].tag); go(UP, 0, 0, 0, 0); is(0, GLOW_E_OFF, 48, 0); go(UP, 2, 0, 0, 0); is(0, GLOW_E_OFF, 24, 0);
}
static void c_change_strip(void)
{
  fresh(); made(GLOW_MADE_BASS, key(36, MAJOR, 1)); go(DOWN, 0, 14.5, 13, 0.5); is(0, GLOW_E_CONTROL, 0, 1);
  made(GLOW_MADE_LEAD, key(48, MAJOR, 2)); if (!near_(L->value[0], 1)) bad("another layout changed value[0] to %.3f", L->value[0]);
  glow_lay_show(L, 0, 0.125f);
  go(MOVE, 0, 14.6, 13, 0.5); count(0);                                                          /* its own value is still 1 */
  go(MOVE, 0, 7.5, 13, 0.5); if (count(1) && is(0, GLOW_E_CONTROL, 0, 0.5) && ev[0].tag != 1) bad("tag %d, not 1", ev[0].tag); if (!near_(L->value[0], 0.125)) bad("a finger of the old layout moved the new one's value to %.3f", L->value[0]);
  go(DOWN, 1, 0.2, 13, 0.5); if (count(1) && is(0, GLOW_E_CONTROL, 0, 0) && ev[0].tag != 2) bad("tag %d, not 2", ev[0].tag);
  go(MOVE, 0, 4.05, 13, 0.5); if (count(1)) is(0, GLOW_E_CONTROL, 0, 0.25); go(UP, 0, 0, 0, 0); if (count(1)) is(0, GLOW_E_CONTROL, 0, 0.5); if (!near_(L->value[0], 0)) bad("the old finger's spring moved the new value to %.3f", L->value[0]);
  go(MOVE, 1, 14.5, 13, 0.5); if (count(1)) is(0, GLOW_E_CONTROL, 0, 1); go(UP, 1, 0, 0, 0); is(0, GLOW_E_CONTROL, 0, 0.5);
}
static void c_change_grab(void)
{
  fresh(); made(GLOW_MADE_KEYS, key(48, MAJOR, 1)); go(DOWN, 0, 7, 13, 0.5); made(GLOW_MADE_KEYS, key(48, MAJOR, 1)); glow_lay_show(L, 0, 0.9f);
  go(MOVE, 0, 7.88, 13, 0.5); if (count(1)) is(0, GLOW_E_CONTROL, 0, 0.6); if (!near_(L->value[0], 0.9)) bad("the same layout set again: the old finger still moves value[0] (%.3f)", L->value[0]);
  go(DOWN, 1, 6, 13, 0.5); go(DOWN, 2, 8, 13, 0.5); made(GLOW_MADE_KEYS, key(48, MAJOR, 1)); go(MOVE, 1, 9, 13, 0.5); count(0); go(MOVE, 2, 7.12, 13, 0.5); if (count(1)) is(0, GLOW_E_CONTROL, 0, 0.8);
}
static void c_change_button(void)
{
  fresh(); glow_zone z = strip(0, 0, 6, 6, 3); z.kind = GLOW_Z_BUTTON; set1(z, key(48, 0, 4)); go(DOWN, 0, 1, 1, 0.5); set1(z, key(48, 0, 5)); if (!near_(L->value[3], 1)) bad("value[3] should stay 1");
  go(DOWN, 1, 1, 1, 0.5); count(0); go(UP, 0, 0, 0, 0); if (count(1) && is(0, GLOW_E_CONTROL, 3, 0) && ev[0].tag != 4) bad("tag %d, not 4", ev[0].tag); if (!near_(L->value[3], 1)) bad("the old finger changed value[3]");
  go(UP, 1, 0, 0, 0); if (count(1) && is(0, GLOW_E_CONTROL, 3, 0) && ev[0].tag != 5) bad("tag %d, not 5", ev[0].tag);
}
static void c_quiet(void)
{
  fresh(); made(GLOW_MADE_BASS, key(36, MAJOR, 1)); go(DOWN, 7, 1, 11, 0.5); go(DOWN, 3, 4, 11, 0.5); go(DOWN, 5, 14.5, 13, 0.5); made(GLOW_MADE_BASS, key(36, MAJOR, 2)); go(DOWN, 9, 0.3, 13, 0.5);
  nev = glow_lay_quiet(L, ev, GLOW_LAY_EVENTS); if (count(4)) { is(0, GLOW_E_OFF, 37, 0); is(1, GLOW_E_CONTROL, 0, 0.5); is(2, GLOW_E_OFF, 36, 0); is(3, GLOW_E_CONTROL, 0, 0.5); }
  go(MOVE, 7, 8, 11, 0.5); count(0); go(MOVE, 9, 8, 13, 0.5); count(0); go(MOVE, 5, 8, 13, 0.5); count(0); go(UP, 5, 0, 0, 0); count(0); go(UP, 7, 0, 0, 0.5); count(0); go(UP, 9, 0, 0, 0); count(0); go(DOWN, 7, 1, 11, 0.5); is(0, GLOW_E_ON, 36, 0.5); go(DOWN, 3, 4, 11, 0.5); if (count(1)) is(0, GLOW_E_ON, 37, 0.5);
  fresh(); made(GLOW_MADE_PLUCK, key(48, MAJOR, 1)); go(DOWN, 0, 1, 10, 0.5); nev = glow_lay_quiet(L, ev, GLOW_LAY_EVENTS); count(1); go(MOVE, 0, 8, 10, 0.5); count(0); nev = glow_lay_quiet(L, ev, GLOW_LAY_EVENTS); count(0);
}
static void c_show(void)
{
  fresh(); made(GLOW_MADE_BASS, key(36, MAJOR, 1)); glow_lay_show(L, 1, 3); glow_lay_show(L, 2, -3); glow_lay_show(L, 0, 0.3f); glow_lay_show(L, 0, NAN); glow_lay_show(L, -1, 1); glow_lay_show(L, 4, 1);
  if (!near_(L->value[0], 0.3) || !near_(L->value[1], 1) || !near_(L->value[2], 0) || !near_(L->value[3], 0)) bad("values %.2f %.2f %.2f %.2f, not 0.3 1 0 0", L->value[0], L->value[1], L->value[2], L->value[3]);
  go(DOWN, 0, 14.5, 13, 0.5); is(0, GLOW_E_CONTROL, 0, 1); glow_lay_show(L, 0, 0.5f); go(UP, 0, 0, 0, 0); count(0);           /* already at rest */
}
/* ==== the picture ==== */
static uint32_t px[15][15];
static int paint(void)
{
  glow_lay_rect r[64]; const int n = glow_lay_draw(L, r, 64); memset(px, 0, sizeof px);
  if (n < 0 || n > 64) { bad("%d rectangles", n); return 0; }
  for (int i = 0; i < n; i++) {
    if (!r[i].w || !r[i].h || r[i].x + r[i].w > 15 || r[i].y + r[i].h > 15) { bad("rectangle %d: x %d y %d w %d h %d", i, r[i].x, r[i].y, r[i].w, r[i].h); return 0; }
    for (int y = 0; y < r[i].h; y++) for (int x = 0; x < r[i].w; x++) px[r[i].y + y][r[i].x + x] = r[i].rgb;
  }
  return n;
}
static void at(int x, int y, uint32_t c, const char *what) { if (px[y][x] != c) bad("%s: cell %d, %d is %06X, not %06X", what, x, y, px[y][x], c); }
/* the picture against letters: a letter a colour, '.' dark */
typedef struct { char k; uint32_t c; } paintbox;
static void like(const char *what, const char *const *rows, const paintbox *p)
{
  for (int y = 0; y < 15; y++) for (int x = 0; x < 15; x++) {
    uint32_t c = 0; for (const paintbox *q = p; q->k; q++) if (q->k == rows[y][x]) c = q->c;
    if (px[y][x] != c) { bad("%s: cell %d, %d (from the top left) is %06X, not %06X. The row should be %s", what, x, y, px[y][x], c, rows[y]); return; }
  }
}
#include "layout_pictures.h"
static void c_pictures(void)
{
  for (int i = 0; i < GLOW_MADE_N; i++) {
    glow_lay_key k = key(i == GLOW_MADE_DRUMS ? 36 : 48, MAJOR, 0); if (i == GLOW_MADE_DRUMS) k.drums = KIT;
    fresh(); made(i, k); const int n = paint(); if (n > 25) bad("%s: %d rectangles, more than 25", GLOW_MADE[i].name, n); if (n) like(GLOW_MADE[i].name, PICTURE[i], PAINT);
  }
}
static void c_lit(void)
{
  fresh(); made(GLOW_MADE_KEYS, key(48, MAJOR, 0)); go(DOWN, 0, 13.5, 11, 0.5); go(DOWN, 1, 1, 11, 0.5); paint();        /* 52; and 48, the home note */
  at(13, 10, 0xFFFFFF, "the pad held"); at(0, 10, 0xF0780A, "the home note held");
  go(MOVE, 0, 1, 11, 0.5); paint(); at(13, 10, 0xFFFFFF, "the pad held, the finger slid away"); go(UP, 0, 0, 0, 0); paint(); at(13, 10, PAINT_E, "the pad let go");
  made(GLOW_MADE_PAD, key(48, MAJOR, 0)); paint(); at(0, 10, 0xFFFFFF, "another layout: the home note, held on the old one, is not lit here"); 
  go(DOWN, 2, 7, 11, 0.5); paint(); at(7, 10, 0xFFFFFF, "52 held"); at(1, 7, 0xFFFFFF, "52 is on another pad too: lit as well");
  glow_lay_key k = key(36, 0, 0); k.drums = KIT; made(GLOW_MADE_DRUMS, k); go(DOWN, 3, 1, 5, 0.5); go(DOWN, 4, 1, 2, 0.5); paint(); at(1, 5, 0xF0780A, "a white drum held"); at(1, 1, 0xFFFFFF, "a drum held");
  nev = glow_lay_quiet(L, ev, GLOW_LAY_EVENTS); paint(); at(1, 1, 0xD01010, "after quiet nothing is lit");
}
static void c_draw_controls(void)
{
  fresh(); glow_layout g; memset(&g, 0, sizeof g); g.zone[0] = strip(0, 0, 2, 10, 0); g.zone[1] = strip(3, 0, 4, 10, 1); g.zone[2] = strip(8, 0, 7, 2, 2); g.zone[3] = strip(8, 3, 7, 7, 0); g.zone[3].kind = GLOW_Z_XY; g.zone[3].control2 = 1; g.zone[4] = strip(0, 12, 3, 3, 3); g.zone[4].kind = GLOW_Z_BUTTON; g.zone[5] = strip(5, 13, 6, 2, 3); g.zone[5].kind = GLOW_Z_BUTTON;
  glow_lay_key k = key(48, 0, 0); glow_lay_set(L, &g, &k); glow_lay_show(L, 0, 0.34f); glow_lay_show(L, 1, 1); glow_lay_show(L, 2, 0);
  static const char *const A[15] = { "dd..bbb.ddddddd", "dd..bbb.ddddddd", "dd..bbb........", "dd..bbb.xBBBxxx", "dd..bbb.xBBBxxx", "dd..bbb.xxxxxxx", "dd..bbb.xxxxxxx", "bb..bbb.xxxxxxx", "bb..bbb.xxxxxxx", "bb..bbb.xxxxxxx", "...............", "...............", "...............", "hhh..hhhhhh....", "hhh..hhhhhh...." };
  static const paintbox P[] = { { 'd', 0x301802 }, { 'b', 0xF0780A }, { 'x', 0x001028 }, { 'B', 0x0050C8 }, { 'h', 0x002864 }, { 'W', 0xFFFFFF }, { 0, 0 } };
  paint(); like("strips, a square, buttons", A, P);
  glow_lay_show(L, 0, 0.96f); glow_lay_show(L, 1, 0.5f); glow_lay_show(L, 2, 0.5f); glow_lay_show(L, 3, 1);
  static const char *const B[15] = { "bb..ddd.bbbbddd", "bb..ddd.bbbbddd", "bb..ddd........", "bb..ddd.xxxxxxx", "bb..ddd.xxxxxxx", "bb..bbb.xxxxxBB", "bb..bbb.xxxxxBB", "bb..bbb.xxxxxBB", "bb..bbb.xxxxxxx", "bb..bbb.xxxxxxx", "...............", "...............", "...............", "WWW..WWWWWW....", "WWW..WWWWWW...." };
  paint(); like("the same, moved", B, P);
}
static void c_draw_edges(void)
{
  fresh(); glow_zone z = grid(5, 5, 0, 5, GLOW_G_SMOOTH, 0); z.base = -10; set1(z, key(4, MAJOR, 0)); paint(); at(0, 14, 0, "no note: dark"); at(3, 10, PAINT_LOW, "note 0"); at(14, 14, 0, "no note: dark");
  glow_lay_key k = key(30, 1u | 1u << 3 | 1u << 11, 0); k.steps = 19; set1(grid(5, 5, 0, 0, GLOW_G_SMOOTH, 0), k); paint();
  at(0, 14, 0xFFFFFF, "19 notes an octave, home"); at(0, 11, 0xBFBFBF, "an octave above home, a dimmed pad"); at(9, 14, 0x97551E, "step 3 of 19"); at(3, 11, 0x373744, "a step that is not in the scale");
}
/* ==== everything at once ==== */
static void c_storm(void)
{
  rng = 77; fresh(); int down[16] = { 0 }, note[16], tag[16] = { 0 }, now = 0; float val[4] = { 0.5f, 0.5f, 0.5f, 0 }; for (int i = 0; i < 16; i++) note[i] = -1;
  made(0, key(48, MAJOR, 0));
  for (long s = 0; s < 300000; s++) {
    const int id = (int)(rnd() * 16), w = (int)(rnd() * 1000);
    if (w < 6) { now++; const int m = (int)(rnd() * 7); made(m, key((int)(rnd() * 140) - 10, (uint32_t)(rnd() * 4096), now)); if (paint() > 25) bad("more than 25 rectangles"); continue; }
    if (w < 8) { nev = glow_lay_quiet(L, ev, GLOW_LAY_EVENTS); for (int i = 0; i < 16; i++) down[i] = 0; }
    else { const int ph = !down[id] || w < 12 ? DOWN : w < 300 ? UP : MOVE; go(ph, id, rnd() * 16 - 0.5, rnd() * 16 - 0.5, rnd()); if (ph == DOWN) down[id] = 1; if (ph == UP) down[id] = 0; }
    for (int i = 0; i < nev; i++) {
      const glow_lay_event *e = &ev[i]; const int f = e->id;
      if (f > 15 || (w >= 8 && f != id)) { bad("step %ld: an event of finger %d", s, f); return; }
      if (!(e->what == GLOW_E_BEND ? fabsf(e->v) < 130 : e->v >= 0 && e->v <= 1)) { bad("step %ld: %s %.3f", s, WHAT[e->what], e->v); return; }
      if (e->what == GLOW_E_ON) { if (note[f] >= 0) { bad("step %ld: finger %d starts %d while it holds %d", s, f, e->note, note[f]); return; } note[f] = e->note; tag[f] = e->tag; }
      else if (e->what == GLOW_E_CONTROL) { if (e->tag == now) val[e->control & 3] = e->v; }
      else { if (note[f] != e->note || tag[f] != e->tag) { bad("step %ld: %s for note %d tag %d, but finger %d holds %d tag %d", s, WHAT[e->what], e->note, e->tag, f, note[f], tag[f]); return; } if (e->what == GLOW_E_OFF) note[f] = -1; }
    }
    if (w < 8) for (int i = 0; i < 16; i++) if (note[i] >= 0) { bad("step %ld: quiet left note %d of finger %d", s, note[i], i); return; }
    if (!down[id] && note[id] >= 0) { bad("step %ld: finger %d lifted and note %d goes on", s, id, note[id]); return; }
    for (int i = 0; i < 4; i++) if (!near_(val[i], L->value[i])) { bad("step %ld: value[%d] is %.3f, the last one sent %.3f", s, i, L->value[i], val[i]); return; }
  }
}

typedef struct { const char *name; void (*run)(void); } one;
static const one CASES[] = {
  { "2.1-2.3 the notes, as ROLI's own grid plays them", c_roli }, { "2.2-2.3 rows an octave or a third apart, base", c_octaves }, { "2.4 pads without a note", c_silent },
  { "2 other numbers of notes in an octave, empty scales", c_steps }, { "2.5 a tuning", c_tuning }, { "3.1 the strike", c_strike },
  { "3.2 in tune where the finger lands", c_landing }, { "3.2 in tune in the middle of every other pad", c_centres }, { "3.2 the way between two pads", c_curve }, { "3.2 the pitch rises without a jump", c_smooth },
  { "3.2 the edges of the grid", c_edges }, { "3.5 slide", c_slide }, { "3.7 order, and each value once", c_sent_once }, { "3.3 strumming", c_strum }, { "3.3 strumming over silent pads", c_strum_gap }, { "3.4 a kit", c_still },
  { "1.2 a finger stays with its zone", c_owner }, { "1.1 the first zone that holds the point", c_first_zone }, { "1.3-1.4 nonsense", c_nonsense }, { "1.5 down twice", c_twice }, { "1.6 before a layout", c_unset }, { "1.8 no room", c_cap },
  { "4.1-4.2 a strip", c_strip }, { "4.3 the newest finger leads", c_newest }, { "4.4 grab", c_grab }, { "4.5 spring", c_spring }, { "4 the square", c_square }, { "5.1 a latching button", c_latch }, { "5.2 a momentary button", c_momentary },
  { "6 another layout under a held note", c_change_note }, { "6.3 another layout under a strip", c_change_strip }, { "6.3-6.4 the same with grab", c_change_grab }, { "6.3 another layout under a button", c_change_button },
  { "7.1 quiet", c_quiet }, { "7.2 show", c_show }, { "8 the seven pictures", c_pictures }, { "8.3 what sounds is lit", c_lit }, { "8.4-8.7 strips, square and buttons drawn", c_draw_controls }, { "8.1-8.2 other grids drawn", c_draw_edges },
  { "300,000 random touches: no note hangs", c_storm } };

int main(void)
{
  const int due = (int)(sizeof CASES / sizeof CASES[0]); int passed = 0;
  for (int i = 0; i < due; i++) {
    in_case = CASES[i].name; fails = 0; said = 0; CASES[i].run(); fences();
    if (!fails) passed++; else printf("FAIL %s (%d wrong)\n", CASES[i].name, fails);
    fflush(stdout);
  }
  printf("%d of %d cases pass\n", passed, due);
  return passed == due ? 0 : 1;
}
