/* GlowCore – SOLO and TRIO in a slot of the player's (glow_synth.h).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky). */
#include "glow_synth.h"
#include "solo/solo.h"
#include "trio/trio.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Neither engine takes a time with what it is told: it is told when its turn comes. So what the player says waits here
   until the block is made, which is cut there. A note is cut to the frame;
   what moves under a finger is told at the 64 frames it falls in (1.3 ms early at most), so that fingers do not
   cut the block into ever smaller ones. */
#define WAITING 256
typedef struct { int what, at, ch, note; float v; } word;
typedef struct {
  solo *s; trio *t;                    /* one of them */
  int kind; char *text; size_t len;    /* its preset, for another rate */
  double as_made[3];                   /* the macros as the preset has them */
  int n; word w[WAITING];
} synth;

static void tell(synth *y, const word *w)
{
  int ch = w->ch - 1;                  /* (the player's 2 .. 16; theirs 1 .. 15, 0 the master) */
  double v = w->v;
  switch (w->what) {
  case AGH_ON: if (y->s) solo_note_on(y->s, ch, w->note, v); else trio_note_on(y->t, ch, w->note, v); break;
  case AGH_OFF: if (y->s) solo_note_off(y->s, ch, w->note, v); else trio_note_off(y->t, ch, w->note, v); break;
  case AGH_BEND: if (y->s) solo_bend(y->s, ch, v / 48); else trio_bend(y->t, ch, v / 48); break;
  case AGH_PRESS: if (y->s) solo_press(y->s, ch, v); else trio_press(y->t, ch, v); break;
  case AGH_SLIDE: v = (v + 1) / 2; if (y->s) solo_slide(y->s, ch, v); else trio_slide(y->t, ch, v); break;
  case AGH_QUIET: if (y->s) solo_reset(y->s); else trio_reset(y->t); break;
  case AGH_TEMPO: if (y->s) solo_tempo(y->s, v); else trio_tempo(y->t, v); break;
  case AGH_MACRO: {
    if (w->note < 0 || w->note > 2) break;
    double m = y->as_made[w->note];
    m = v < 0 ? m * (1 + v) : m + (1 - m) * v;
    if (y->s) solo_macro(y->s, w->note, m); else trio_macro(y->t, w->note, m);
    break; }
  default: break;
  }
}
static void say(void *ctx, int what, int at, int ch, int note, float v)
{
  synth *y = (synth *)ctx;
  if (y->n == WAITING) { for (int i = 0; i < y->n; i++) tell(y, &y->w[i]); y->n = 0; }   /* (more than any hand: at once) */
  if (what != AGH_ON && what != AGH_OFF && what != AGH_QUIET) at &= ~63;
  if (at < 0) at = 0;
  if (y->n && at < y->w[y->n - 1].at) at = y->w[y->n - 1].at;   /* (in the order they were said) */
  y->w[y->n++] = (word){ what, at, ch, note, v };
}
static void render(void *ctx, float *l, float *r, int n)
{
  synth *y = (synth *)ctx;
  int k = 0;
  for (int pos = 0; pos < n;) {
    while (k < y->n && y->w[k].at <= pos) tell(y, &y->w[k++]);
    int to = k < y->n && y->w[k].at < n ? y->w[k].at : n;
    if (y->s) solo_render(y->s, l + pos, r + pos, to - pos); else trio_render(y->t, l + pos, r + pos, to - pos);
    pos = to;
  }
  for (int i = k; i < y->n; i++) { y->w[i - k] = y->w[i]; y->w[i - k].at -= n; }
  y->n -= k;
}
static void gone(void *ctx)
{
  synth *y = (synth *)ctx;
  solo_free(y->s); trio_free(y->t);
  free(y->text); free(y);
}
/* made anew at this rate, silent: 1, or 0 (no memory, or no preset of its kind: what was there stays) */
static int rate_of(void *ctx, float rate)
{
  synth *y = (synth *)ctx;
  solo *s = y->kind == GLOW_SYNTH_SOLO ? solo_new(rate) : 0;
  trio *t = y->kind == GLOW_SYNTH_TRIO ? trio_new(rate) : 0;
  if ((!s && !t) || (s ? solo_load(s, y->text, y->len) : trio_load(t, y->text, y->len))) { solo_free(s); trio_free(t); return 0; }
  solo_free(y->s); trio_free(y->t);
  y->s = s; y->t = t; y->n = 0;
  for (int i = 0; i < 3; i++) y->as_made[i] = s ? solo_macro_get(s, i) : trio_macro_get(t, i);
  return 1;
}

int glow_synth_kind(const char *file)
{
  static const char *const END[2] = { ".strobe2", ".cypher2" };
  size_t n = strlen(file);
  for (int k = 0; k < 2 && n > 8; k++) {
    size_t i = 0;
    while (i < 8 && (file[n - 8 + i] >= 'A' && file[n - 8 + i] <= 'Z' ? file[n - 8 + i] + 32 : file[n - 8 + i]) == END[k][i]) i++;
    if (i == 8) return k + 1;
  }
  return 0;
}
/* what a macro is called: <VString name="PerfName1" string="..."/> */
static void macro_name(char out[12], const char *p, size_t n, int k)
{
  char key[40];
  size_t kn = (size_t)snprintf(key, sizeof key, "name=\"PerfName%d\" string=\"", k + 1);
  snprintf(out, 12, "MACRO %d", k + 1);
  for (const char *q = p, *e = p + n; (size_t)(e - q) > kn && (q = (const char *)memchr(q, 'n', (size_t)(e - q) - kn)) != 0; q++) {
    int i = 0;
    if (memcmp(q, key, kn)) continue;
    for (q += kn; q < e && *q != '"' && *q != '&' && i < 11; q++) if (*q >= 32 && *q < 127) out[i++] = *q;
    if (i) out[i] = 0;
    return;
  }
}
glow_sound *glow_synth_prepare(int kind, const char *text, size_t len, const glow_psound *s, float rate, glow_tropic_made *made, char *why, size_t why_size)
{
  synth *y = (synth *)calloc(1, sizeof *y);
  if (y) y->text = (char *)malloc(len ? len : 1);
  if (!y || !y->text) { free(y); if (why) snprintf(why, why_size, "no memory"); return 0; }
  memcpy(y->text, text, len);
  y->len = len; y->kind = kind;
  if (!rate_of(y, rate)) { gone(y); if (why) snprintf(why, why_size, "it does not open"); return 0; }
  ag_host h = { y, say, render, 0, 0 };
  float load = 0;
  double lu = glow_host_loudness(&h, rate, 1.5, 0, &load);
  if (lu < -30 && rate_of(y, rate)) lu = glow_host_loudness(&h, rate, 6, 1, &load);
  double gain = lu > -100 ? pow(10, (GLOW_HOST_LEVEL - lu) / 20) : 1;
  if (!(gain <= 16)) gain = 16;
  if (gain < 0.02) gain = 0.02;
  if (!rate_of(y, rate)) { gone(y); if (why) snprintf(why, why_size, "no memory"); return 0; }
  agb_sound b;
  memset(&b, 0, sizeof b);
  for (int m = 0; m < 3; m++) macro_name(b.mac[m], text, len, m);
  for (int i = 0; i < 15 && s->name[i]; i++) b.name[i] = s->name[i] >= 32 && s->name[i] < 127 ? s->name[i] : ' ';
  b.cat = (uint8_t)s->cat; b.col[0] = s->col[0] & 0xffffffu; b.col[1] = s->col[1] & 0xffffffu;
  b.cut = 132; b.a = b.a2 = 0.002f; b.d = b.s = 1; b.r = 0.3f; b.d2 = 0.5f; b.r2 = 0.3f; b.gain = (float)gain;
  size_t bytes = len + sizeof *y;
  glow_sound *snd = glow_sound_host((const uint8_t *)&b, &h, bytes, rate_of, gone);
  if (!snd) { gone(y); if (why) snprintf(why, why_size, "no memory"); return 0; }
  if (made) { made->bytes = bytes; made->lufs = lu; made->gain = gain; made->load = load; }
  return snd;
}
