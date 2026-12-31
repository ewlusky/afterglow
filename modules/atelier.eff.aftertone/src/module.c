/* A plain echo, made of the parts in parts.h. It is where new.py starts an effect: change its sound, keep its shape.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "parts.h"

enum { K_TIME, K_AGAIN, K_TONE, K_TAPE, K_MIX, K_LEVEL, K_N };             /* the rows of module.json, in order */
#define LONGEST 1.5f                                                      /* seconds: the top of time */

typedef struct {                                                          /* one copy. Nothing that changes lives outside it */
  float rate, time;
  pt_walk again, tone, mix, level;
  pt_pick tape;
  pt_line line[2]; pt_spot spot[2];
  float low[2], dc[2];
  pt_wave wave;
} Me;

static size_t size(float rate, const agm_files *f) { (void)f; return sizeof(Me) + 2 * pt_frames(LONGEST, rate) * sizeof(float); }
static int open(void *me, float rate, const agm_files *f) {
  Me *m = me; size_t n = pt_frames(LONGEST, rate); (void)f;
  m->rate = rate; m->time = 0.3f * rate;
  for (int s = 0; s < 2; s++) pt_lay(&m->line[s], (float *)(m + 1) + (size_t)s * n, n);
  return 1;
}

static void say(void *me, const agm_event *e) {
  Me *m = me;
  if (e->what == AGM_KNOB) switch (e->index) {
    case K_TIME:  m->time = e->v * 0.001f * m->rate; break;                /* (pt_place does the walking) */
    case K_AGAIN: pt_to(&m->again, e->v, m->rate); break;
    case K_TONE:  pt_to(&m->tone, pt_pole(e->v, m->rate), m->rate); break;
    case K_TAPE:  pt_choose(&m->tape, e->v); break;
    case K_MIX:   pt_to(&m->mix, e->v, m->rate); break;
    case K_LEVEL: pt_to(&m->level, pt_gain(e->v), m->rate); break;
  }
  if (e->what == AGM_QUIET) for (int s = 0; s < 2; s++) { pt_forget(&m->line[s]); m->low[s] = m->dc[s] = 0; }
}

static void render(void *me, const agm_io *io) {
  Me *m = me;
  for (int i = 0; i < io->frames; i++) {
    float again = pt_next(&m->again), tone = pt_next(&m->tone), mix = pt_next(&m->mix), level = pt_next(&m->level);
    float up = pt_choice(&m->tape, m->rate), out[2];
    for (int s = 0; s < 2; s++) {
      float dry = io->in[s][i], wet = pt_low(&m->low[s], pt_place(&m->line[s], &m->spot[s], m->time, m->rate), tone);
      if (m->tape.now) wet = tanhf(1.6f * wet) / 1.6f;                     /* tape: loud echoes get rounder */
      wet *= up;
      pt_write(&m->line[s], dry + again * pt_dc(&m->dc[s], wet, m->rate));
      out[s] = io->out[s][i] = pt_out(level * pt_mix(dry, wet, mix));
    }
    pt_seen(&m->wave, out[0], out[1]);
  }
  if (io->light) for (int i = 0; i < AGM_SQUARES; i++) io->light[i] = 0;
  pt_show(&m->wave, io->view);
}

AGM_EXPORT(atelier_eff_aftertone) = { sizeof(agm_module), AGM_ABI, "atelier.eff.aftertone", size, open, 0, say, render, 0, 0, 0 };
