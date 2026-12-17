/* GlowKit's tests – the pretend instruments of Core/test/roli_fakes.h for Swift (Pretend.h).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky). */
#include "Pretend.h"
#include <stdlib.h>
#include "../Core/test/roli_fakes.h"
#include "ag_grid_bin.h"               /* AFTERGLOW GRID's bytes, as the engine's driver sends them */

struct pretend {
  int is_pad, taken;
  fpad pad;
  fkeys keys;
};

pretend *pretend_pad(void)
{
  pretend *p = (pretend *)calloc(1, sizeof *p);
  if (!p) return 0;
  p->is_pad = 1;
  fp_init(&p->pad, AGRID_BIN, AGRID_BIN_N);
  return p;
}
pretend *pretend_keys(int index)
{
  pretend *p = (pretend *)calloc(1, sizeof *p);
  if (!p) return 0;
  fk_init(&p->keys, index);
  return p;
}
void pretend_free(pretend *p) { free(p); }
void pretend_at(pretend *p, uint32_t ms) { if (p->is_pad) fp_at(&p->pad, ms); else p->keys.now = ms; }
void pretend_receive(pretend *p, const uint8_t *msg, int n, uint32_t ms)
{
  if (p->is_pad) fp_receive(&p->pad, msg, n, ms); else fk_receive(&p->keys, msg, n, ms);
}
int pretend_take(pretend *p, uint8_t *out, int cap)
{
  outq_t *q = p->is_pad ? &p->pad.out : &p->keys.out;
  if (p->taken >= q->n) { q->n = 0; p->taken = 0; return 0; }
  const int n = q->len[p->taken];
  if (n > cap) return 0;
  memcpy(out, q->m[p->taken], (size_t)n);
  p->taken++;
  return n;
}
void pretend_press(pretend *p, int down) { if (p->is_pad) fp_press(&p->pad, down); }
int pretend_config(const pretend *p, int id) { return id < 0 || id > 255 ? 0 : p->is_pad ? p->pad.cfg[id] : p->keys.cfg[id]; }
int pretend_sets(const pretend *p) { return p->is_pad ? p->pad.sets_n : p->keys.sets_n; }
int pretend_running(const pretend *p) { return p->is_pad && p->pad.api && p->pad.running; }
uint32_t pretend_word(const pretend *p, int i) { return p->is_pad && i >= 0 && i < 25 ? fp_word(&p->pad, i) : 0; }
const char *pretend_bad(const pretend *p) { return p->is_pad ? p->pad.bad : p->keys.bad; }
