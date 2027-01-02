/* The FX pad's effects on one player (AG_FX_TO, GS_FX_TO): that it is that player's alone, that two players can have the same
 * effect, that one which is given to another goes there without a click and rings out where it was, and that every effect of the
 * pad can be there. With every slot on everything the sound is the page engine's, bit for bit: the goldens (run.sh).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "glow_build.h"
#include "glowcore.h"
#include "ag_play.h"

static const char *const NAME[14] = { "low & high", "low-pass", "high-pass", "wobble", "crush low", "crush high", "soft drive", "hard drive", "emulsion", "wobbler", "dub delay", "fragments", "strange dream", "variverb" };
static int fails;
#define OK(c, ...) do { const int ok_ = (c); printf(ok_ ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)
enum { N = 48000 * 2 };
typedef struct { float l[N], r[N]; } snd;
typedef struct { int kind, to, on; } slot;                 /* an effect of the pad, latched from the start */

static glow *open_g(const slot *s, int n)
{
  glow_config cfg = { 48000.0f, 0, 32 };
  glow *g = glow_open_views(&cfg, 1);
  if (!g) { printf("FAIL no engine\n"); exit(1); }
  glow_set(g, GS_CLICK, 0, 3.0f); glow_set(g, GS_HEADROOM, 0, 1.0f); glow_set(g, GS_MIX_DB, 0, 24.0f); glow_set(g, GS_FX_LINE, 0, 1.0f);
  for (int t = 0; t < 4; t++) { glow_set(g, GS_SOUND, t, 11.0f + (float)(t & 1)); glow_source(g, 1 + t, 1); glow_source_track(g, 1 + t, t); }
  for (int i = 0; i < n; i++) {
    glow_set(g, GS_FX_KIND, i, (float)s[i].kind); glow_set(g, GS_FX_TO, i, (float)s[i].to); glow_set(g, GS_FX_LATCH, i, (float)s[i].on);
    glow_set(g, GS_FX_X, i, s[i].kind == 2 ? 0.7f : 0.3f); glow_set(g, GS_FX_Y, i, 0.4f);
  }
  float l[64], r[64];
  for (int i = 0; i < 200; i++) glow_render(g, l, r, 64, 0);
  return g;
}
/* the players of `who` (a bit each) hold a fifth for most of it */
static void play(glow *g, int who, snd *o, void (*mid)(glow *))
{
  for (int t = 0; t < 4; t++) if (who >> t & 1) { glow_midi_from(g, GLOW_PORT_MIDI, 1 + t, 0, 1, 0x91, 48 + 5 * t, 100); glow_midi_from(g, GLOW_PORT_MIDI, 1 + t, 0, 1, 0x92, 55 + 5 * t, 100); }
  for (int i = 0; i + 64 <= N; i += 64) {
    if (i == N / 2 && mid) mid(g);
    if (i == N * 7 / 8) for (int t = 0; t < 4; t++) if (who >> t & 1) { glow_midi_from(g, GLOW_PORT_MIDI, 1 + t, 0, 1, 0x81, 48 + 5 * t, 0); glow_midi_from(g, GLOW_PORT_MIDI, 1 + t, 0, 1, 0x82, 55 + 5 * t, 0); }
    glow_render(g, o->l + i, o->r + i, 64, 0);
  }
}
static snd *run(const slot *s, int n, int who, void (*mid)(glow *))
{
  snd *o = calloc(1, sizeof *o);
  glow *g = open_g(s, n); play(g, who, o, mid); glow_close(g);
  return o;
}
static double power(const snd *a, const snd *b)            /* of a, or of what is between the two */
{
  double e = 1e-20;
  for (int i = 0; i < N; i++) { double x = a->l[i] - (b ? b->l[i] : 0), y = a->r[i] - (b ? b->r[i] : 0); e += x * x + y * y; }
  return e;
}
static double dB(double a, double b) { return 10.0 * log10(a / b); }
/* the sharpest corner in a stretch (the second difference): a click is one */
static double corner(const snd *a, int from, int to)
{
  double m = 0;
  for (int i = from + 2; i < to; i++) { double d = fabs(a->l[i] - 2 * a->l[i - 1] + a->l[i - 2]); if (d > m) m = d; }
  return m;
}
static int whole(const snd *a) { for (int i = 0; i < N; i++) if (!isfinite(a->l[i]) || !isfinite(a->r[i]) || fabsf(a->l[i]) > 1 || fabsf(a->r[i]) > 1) return 0; return 1; }

static void give(glow *g) { glow_set(g, GS_FX_TO, 0, 1.0f); }
static void leave(glow *g) { glow_set(g, GS_FX_LATCH, 0, 0.0f); }

int main(void)
{
  glow *g = open_g(0, 0);
  OK(glow_get(g, GS_FX_TO, 0) == 0 && glow_get(g, GS_FX_TO, 6) == 0, "every slot works on everything as it comes");
  glow_set(g, GS_FX_TO, 2, 3); OK(glow_get(g, GS_FX_TO, 2) == 3 && glow_get(g, GS_FX_TO, 1) == 0, "one is given to the third player");
  glow_set(g, GS_FX_TO, 2, 9); OK(glow_get(g, GS_FX_TO, 2) == 0, "there is no ninth player: everything");
  glow_close(g);

  /* a high-pass (2) on the second player */
  const slot two[] = { { 2, 2, 1 } }, all[] = { { 2, 0, 1 } };
  snd *dry1 = run(0, 0, 1, 0), *dry2 = run(0, 0, 2, 0), *one1 = run(two, 1, 1, 0), *one2 = run(two, 1, 2, 0), *all2 = run(all, 1, 2, 0);
  OK(dB(power(one1, dry1), power(dry1, 0)) < -90, "the first player is as it was: %.0f dB between the two", dB(power(one1, dry1), power(dry1, 0)));
  OK(dB(power(one2, 0), power(dry2, 0)) < -3, "the second has lost its lows: %.1f dB", dB(power(one2, 0), power(dry2, 0)));
  OK(fabs(dB(power(one2, 0), power(all2, 0))) < 3, "about as the effect on everything takes them: %.1f dB", dB(power(one2, 0), power(all2, 0)));

  /* a low-pass (1) on the first and a high-pass (2) on the second: one kind of processor, both heard */
  const slot both[] = { { 1, 1, 1 }, { 2, 2, 1 } }, low[] = { { 1, 1, 1 } };
  snd *b1 = run(both, 2, 1, 0), *b2 = run(both, 2, 2, 0), *l1 = run(low, 1, 1, 0);
  OK(dB(power(b1, l1), power(l1, 0)) < -90 && dB(power(l1, dry1), power(dry1, 0)) > -30, "the first player has its low-pass (%.0f dB from it alone)", dB(power(b1, l1), power(l1, 0)));
  OK(dB(power(b2, one2), power(one2, 0)) < -90, "and the second its high-pass at the same time (%.0f dB from it alone)", dB(power(b2, one2), power(one2, 0)));

  /* from the second to the first while both hold: no sharper corner than the sound has without it */
  for (int k = 0; k < 14; k++) {
    const slot s[] = { { k, 2, 1 } }, t[] = { { k, 1, 1 } };
    snd *a = run(s, 1, 3, give), *x = run(s, 1, 3, 0), *y = run(t, 1, 3, 0), *z = run(s, 1, 3, leave);
    const double c = corner(a, N / 2 - 64, N / 2 + 9600), u = fmax(corner(x, N / 4, N * 3 / 4), fmax(corner(y, N / 4, N * 3 / 4), corner(z, N / 4, N * 3 / 4)));
    const double moved = dB(power(a, x), power(x, 0));
    OK(whole(a) && c < 1.5 * u + 1e-4 && moved > -60, "%-13s goes from one player to another: corner %.4f, %.4f without", NAME[k], c, u);
    free(a); free(x); free(y); free(z);
  }

  /* what rings in a delay stays where it was, and dies there as one that is let go */
  const slot dub[] = { { 10, 1, 1 } };
  snd *o = calloc(1, sizeof *o), *q[3];
  for (int k = 0; k < 3; k++) {                            /* (without it; it is let go as the notes end; it is given to another then) */
    q[k] = calloc(1, sizeof *q[k]);
    g = open_g(dub, k > 0); play(g, 1, o, 0); if (k == 1) leave(g); if (k == 2) glow_set(g, GS_FX_TO, 0, 2); play(g, 0, q[k], 0); glow_close(g);
  }
  const double left = power(q[1], q[0]), given = power(q[2], q[0]);
  OK(left > 1e-3 && fabs(dB(given, left)) < 1, "a delay given to another rings out: %.1f dB from one that is let go", dB(given, left));
  snd *const mine[] = { dry1, dry2, one1, one2, all2, b1, b2, l1, o, q[0], q[1], q[2] };
  for (size_t i = 0; i < sizeof mine / sizeof *mine; i++) free(mine[i]);
  printf(fails ? "fxto: %d FAILED\n" : "fxto: all passed\n", fails);
  return fails != 0;
}
