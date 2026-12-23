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
  int is_chain, queue;                 /* blocks snapped together: what answers for them all, and whose answers are next */
  fchain chain;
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
pretend *pretend_pad_serial(const char *serial)
{
  pretend *p = pretend_pad();
  if (p && serial && strlen(serial) < sizeof p->pad.serial) strcpy(p->pad.serial, serial);
  return p;
}
pretend *pretend_snapped(pretend *keys, pretend *left, pretend *right)
{
  pretend *p = (pretend *)calloc(1, sizeof *p);
  if (!p || !keys || !left) { free(p); return 0; }
  p->is_chain = 1;
  p->chain.keys = &keys->keys; p->chain.keys_first = 1;
  p->chain.pad = &left->pad; p->chain.pad_side = -1; left->pad.index = 11;
  if (right) { p->chain.pad2 = &right->pad; p->chain.pad2_side = 1; right->pad.index = 12; }
  return p;
}
void pretend_free(pretend *p) { free(p); }
void pretend_at(pretend *p, uint32_t ms)
{
  if (p->is_chain) {
    fp_at(p->chain.pad, ms); if (p->chain.pad2) fp_at(p->chain.pad2, ms);
    p->chain.keys->now = ms;
  } else if (p->is_pad) fp_at(&p->pad, ms); else p->keys.now = ms;
}
void pretend_receive(pretend *p, const uint8_t *msg, int n, uint32_t ms)
{
  if (p->is_chain) fc_receive(&p->chain, msg, n, ms);
  else if (p->is_pad) fp_receive(&p->pad, msg, n, ms); else fk_receive(&p->keys, msg, n, ms);
}
static int take(outq_t *q, int *taken, uint8_t *out, int cap)
{
  if (*taken >= q->n) { q->n = 0; *taken = 0; return 0; }
  const int n = q->len[*taken];
  if (n > cap) return 0;
  memcpy(out, q->m[*taken], (size_t)n);
  (*taken)++;
  return n;
}
int pretend_take(pretend *p, uint8_t *out, int cap)
{
  if (!p->is_chain) return take(p->is_pad ? &p->pad.out : &p->keys.out, &p->taken, out, cap);
  for (; p->queue < 4; p->queue++) {   /* what the port itself says, then each block's own, in turn */
    outq_t *q = p->queue == 0 ? &p->chain.out : p->queue == 1 ? &p->chain.pad->out : p->queue == 2 ? &p->chain.keys->out : p->chain.pad2 ? &p->chain.pad2->out : 0;
    const int n = q ? take(q, &p->taken, out, cap) : 0;
    if (n) return n;
  }
  p->queue = 0;
  return 0;
}
void pretend_press(pretend *p, int down) { if (p->is_pad) fp_press(&p->pad, down); }
int pretend_config(const pretend *p, int id) { return id < 0 || id > 255 ? 0 : p->is_pad ? p->pad.cfg[id] : p->keys.cfg[id]; }
int pretend_sets(const pretend *p) { return p->is_pad ? p->pad.sets_n : p->keys.sets_n; }
int pretend_running(const pretend *p) { return p->is_pad && p->pad.api && p->pad.running; }
uint32_t pretend_word(const pretend *p, int i) { return p->is_pad && i >= 0 && i < 25 ? fp_word(&p->pad, i) : 0; }
const char *pretend_bad(const pretend *p) { return p->is_pad ? p->pad.bad : p->keys.bad; }
