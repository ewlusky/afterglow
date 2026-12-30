/* The module hub's FX mask (AG_HUB, ADR-001 Slice 3, D8): GS_FX_MASK is a bit a track; 1 = its dry goes through the
 * shared effects and the FX pad (as before); 0 = its dry goes to the second mix pair (B_L2/B_R2), summed after the
 * FX pad and before the click. 0xF (all through) is the default and today's sound; the goldens (run.sh) are the check
 * that it stays bit for bit the page engine's. Here: the default and the clamp, that 0xF is the same sound as the
 * default, that a masked-out track is the dry voice (bit for bit), a bit a track, and a mask change under a note is
 * heard on the next block without a crash.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 *   hub_fx_mask           run every check (exit 0 when all pass)
 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include "glow_build.h"
#include "glowcore.h"
#include "ag_play.h"                    /* PE_SELECT */

static int fails;
#define OK(c, ...) do { const int ok_ = (c); printf(ok_ ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

static float LB[32], RB[32];
static void blocks(glow *g, int n) { for (int i = 0; i < n; i++) glow_render(g, LB, RB, 32, 0); }
static void hash_block(uint32_t *h)
{
  for (int k = 0; k < 32; k++) {
    uint32_t u; memcpy(&u, &LB[k], 4); *h = (*h ^ u) * 16777619u;
    memcpy(&u, &RB[k], 4); *h = (*h ^ u) * 16777619u;
  }
}

/* the engine with no shared sends (SPACE 0) and a sound with no chorus send: the dry voice is alone, so a bypassed
   track can be told from the FX path */
static glow *open_g(void)
{
  glow_config cfg = { 48000.0f, 0, 32 };
  glow *g = glow_open_views(&cfg, 1);
  if (!g) return 0;
  glow_set(g, GS_TEMPO, 0, 240.0f);
  glow_set(g, GS_CLICK, 0, 3.0f);
  glow_set(g, GS_VOLUME, 0, 0.5f);
  glow_set(g, GS_SPACE, 0, 0.0f);
  glow_set(g, GS_SOUND, 0, 10.0f);                        /* SUB PRESS: no chorus send (and no echo send), so SPACE 0 leaves the dry voice alone */
  glow_set(g, GS_SOUND, 1, 10.0f);
  return g;
}

/* select a track, strike one note, render n blocks: the hash of every output sample and the energy */
static void strike(glow *g, int track, int n, uint32_t *hash, double *energy)
{
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, track, 0);
  blocks(g, 2);
  glow_midi(g, GLOW_PORT_MIDI, 0, 1, 0x91, 60, 100);
  uint32_t h = 2166136261u; double e = 0;
  for (int i = 0; i < n; i++) {
    glow_render(g, LB, RB, 32, 0);
    hash_block(&h);
    for (int k = 0; k < 32; k++) e += (double)LB[k] * LB[k] + (double)RB[k] * RB[k];
  }
  if (hash) *hash = h;
  if (energy) *energy = e;
}

/* a fresh engine with slot 0 (LOW & HIGH, a low-pass at its default X) latched on, its gate open before the note */
static glow *open_fx(float mask)
{
  glow *g = open_g();
  if (!g) return 0;
  glow_set(g, GS_FX_MASK, 0, mask);
  glow_set(g, GS_FX_LATCH, 0, 1.0f);
  blocks(g, 250);
  return g;
}

/* 1. the default is 0xF; the setter keeps the four tracks' bits; 0xF is the same sound as the default */
static void defaults(void)
{
  glow *g = open_g();
  if (!g) { OK(0, "engine opens"); return; }
  OK(glow_get(g, GS_FX_MASK, 0) == 15.0f, "GS_FX_MASK comes 0xF: %g", (double)glow_get(g, GS_FX_MASK, 0));
  glow_set(g, GS_FX_MASK, 0, 31.0f);
  OK(glow_get(g, GS_FX_MASK, 0) == 15.0f, "GS_FX_MASK keeps the four tracks' bits (31 -> %g)", (double)glow_get(g, GS_FX_MASK, 0));
  glow_set(g, GS_FX_MASK, 0, 15.0f);
  glow_set(g, GS_FX_LATCH, 0, 1.0f);
  blocks(g, 250);
  uint32_t ha = 0, hb = 0;
  strike(g, 0, 120, &ha, 0);
  glow_close(g);

  g = open_fx(15.0f);
  if (!g) { OK(0, "engine opens (explicit 15)"); return; }
  strike(g, 0, 120, &hb, 0);
  glow_close(g);
  OK(ha != 0 && ha == hb, "GS_FX_MASK 0xF makes the same sound as the default (hash %08x)", ha);
}

/* 2. track 0 masked out (mask 0xE) is the dry voice, bit for bit, while the FX slot is latched and open */
static void track0_bypass(void)
{
  uint32_t hd = 0, hm = 0, hf = 0;
  double ed = 0, em = 0, ef = 0;
  glow *g = open_g();
  if (!g) { OK(0, "engine opens (dry)"); return; }
  strike(g, 0, 150, &hd, &ed);
  glow_close(g);

  g = open_fx(14.0f);                                     /* 0xE: track 0's bit is 0 */
  if (!g) { OK(0, "engine opens (masked)"); return; }
  strike(g, 0, 150, &hm, &em);
  glow_close(g);

  g = open_fx(15.0f);
  if (!g) { OK(0, "engine opens (through)"); return; }
  strike(g, 0, 150, &hf, &ef);
  glow_close(g);

  OK(ed > 1e-4 && hd != 0 && hd == hm && em == ed,
     "mask 0xE: track 0's bit clear is the dry voice, bit for bit (hash %08x, energy %.6g)", hd, ed);
  OK(hf != hd && fabs(ef - ed) > ed * 0.05,
     "mask 0xF: the latched FX slot changes it (energy %.6g vs dry %.6g)", ef, ed);
}

/* 3. a bit a track: track 1 follows bit 1, not bit 0 */
static void track1_bit(void)
{
  uint32_t hd = 0, ho = 0, hx = 0;
  double ed = 0, eo = 0, ex = 0;
  glow *g = open_g();
  if (!g) { OK(0, "engine opens (track 1 dry)"); return; }
  strike(g, 1, 150, &hd, &ed);
  glow_close(g);

  g = open_fx(13.0f);                                     /* 0xD: bit 1 clear, track 0 through */
  if (!g) { OK(0, "engine opens (track 1 out)"); return; }
  strike(g, 1, 150, &ho, &eo);
  glow_close(g);

  g = open_fx(14.0f);                                     /* 0xE: bit 1 set, track 0 out */
  if (!g) { OK(0, "engine opens (track 1 through)"); return; }
  strike(g, 1, 150, &hx, &ex);
  glow_close(g);

  OK(ed > 1e-4 && hd == ho && eo == ed, "mask 0xD: track 1's bit clear is the dry voice, bit for bit (hash %08x)", hd);
  OK(hx != hd && fabs(ex - ed) > ed * 0.05, "mask 0xE: track 1's bit set goes through the FX slot (energy %.6g vs dry %.6g)", ex, ed);
}

/* 4. a mask change under a sounding note is heard on the next block (no crossfade yet: ADR-001 D8), and stays finite */
static void change_under_note(void)
{
  uint32_t h1c = 2166136261u, h2c = 2166136261u, h1s = 2166136261u, h2s = 2166136261u;
  int finite = 1;

  glow *g = open_fx(15.0f);                               /* constant 0xF */
  if (!g) { OK(0, "engine opens (change, constant)"); return; }
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, 0, 0);
  blocks(g, 2);
  glow_midi(g, GLOW_PORT_MIDI, 0, 1, 0x91, 60, 100);
  for (int i = 0; i < 30; i++) { glow_render(g, LB, RB, 32, 0); hash_block(&h1c); }
  for (int i = 0; i < 30; i++) { glow_render(g, LB, RB, 32, 0); hash_block(&h2c); }
  glow_close(g);

  g = open_fx(15.0f);                                     /* the same, with the mask changed after 30 blocks */
  if (!g) { OK(0, "engine opens (change, switched)"); return; }
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, 0, 0);
  blocks(g, 2);
  glow_midi(g, GLOW_PORT_MIDI, 0, 1, 0x91, 60, 100);
  for (int i = 0; i < 30; i++) { glow_render(g, LB, RB, 32, 0); hash_block(&h1s); }
  glow_set(g, GS_FX_MASK, 0, 14.0f);
  for (int i = 0; i < 30; i++) {
    glow_render(g, LB, RB, 32, 0); hash_block(&h2s);
    for (int k = 0; k < 32; k++) if (!isfinite(LB[k]) || !isfinite(RB[k])) finite = 0;
  }
  glow_close(g);

  OK(h1c == h1s && h2c != h2s && finite, "mask change under a note: before the switch the same, after it another sound, all finite");
}

int main(void)
{
  defaults();
  track0_bypass();
  track1_bit();
  change_under_note();
  printf(fails ? "hub_fx_mask: %d FAILED\n" : "hub_fx_mask: all passed\n", fails);
  return fails ? 1 : 0;
}
