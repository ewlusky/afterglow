/* The example of a module that draws its own face: the kit's plain echo, and in face.h what is seen of it.
 * What the face shows of the sound it gets through `view`: render writes plain numbers there, and all the drawing, with its
 * curves and roots, happens on the screen's side.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "parts.h"

enum { K_TIME, K_AGAIN, K_TONE, K_TAPE, K_MIX, K_N };                     /* the rows of module.json, in order */
#define LONGEST 1.5f                                                      /* seconds: the top of time, and how much tape is seen */
enum { V_IN, V_WET, V_PHASE, V_TAPE, SLICES = 64 };                       /* view: how loud it goes in and the echo comes out, how far
                                                                             the newest slice is written, and SLICES slices, oldest first */
#include "face.h"

typedef struct {                                                          /* one copy. Nothing that changes lives outside it */
  float rate, time;
  pt_walk again, tone, mix;
  pt_pick tape;
  pt_line line[2]; pt_spot spot[2];
  float low[2], dc[2];
  float in, wet, top, slice[SLICES]; int per, n, at;                      /* for the face */
} Me;

static size_t size(float rate, const agm_files *f) { (void)f; return sizeof(Me) + 2 * pt_frames(LONGEST, rate) * sizeof(float); }
static int open(void *me, float rate, const agm_files *f) {
  Me *m = me; size_t n = pt_frames(LONGEST, rate); (void)f;
  m->rate = rate; m->time = 0.3f * rate; m->per = (int)(LONGEST * rate / SLICES);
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
  }
  if (e->what == AGM_QUIET) for (int s = 0; s < 2; s++) { pt_forget(&m->line[s]); m->low[s] = m->dc[s] = 0; }
}

static float louder(float top, float v) { v = fabsf(v); return v > top ? v : top * 0.9995f; }

static void render(void *me, const agm_io *io) {
  Me *m = me;
  for (int i = 0; i < io->frames; i++) {
    float again = pt_next(&m->again), tone = pt_next(&m->tone), mix = pt_next(&m->mix);
    float up = pt_choice(&m->tape, m->rate), on[2], read[2];
    for (int s = 0; s < 2; s++) {
      float dry = io->in[s][i], wet = pt_low(&m->low[s], pt_place(&m->line[s], &m->spot[s], m->time, m->rate), tone);
      if (m->tape.now) wet = tanhf(1.6f * wet) / 1.6f;                     /* tape: loud echoes get rounder */
      wet *= up; read[s] = wet;
      on[s] = dry + again * pt_dc(&m->dc[s], wet, m->rate);
      pt_write(&m->line[s], on[s]);
      io->out[s][i] = pt_out(pt_mix(dry, wet, mix));
    }
    m->in = louder(m->in, 0.5f * (io->in[0][i] + io->in[1][i])); m->wet = louder(m->wet, 0.5f * (read[0] + read[1]));
    float a = fabsf(0.5f * (on[0] + on[1]));                               /* what goes onto the tape: the loudest of each slice */
    if (a > m->top) m->top = a;
    if (++m->n >= m->per) { m->slice[m->at] = m->top; m->at = (m->at + 1) % SLICES; m->top = 0; m->n = 0; }
  }
  if (io->light) for (int i = 0; i < AGM_SQUARES; i++) io->light[i] = 0;
  if (io->view) {                                                          /* numbers only: no curve is worked out here */
    io->view[V_IN] = pt_clamp(m->in, 0, 1); io->view[V_WET] = pt_clamp(m->wet, 0, 1); io->view[V_PHASE] = (float)m->n / (float)m->per;
    for (int i = 0; i < SLICES; i++) io->view[V_TAPE + i] = pt_clamp(m->slice[(m->at + i) % SLICES], 0, 1);
  }
}

AGM_EXPORT(atelier_eff_example) = { sizeof(agm_module), AGM_ABI, "atelier.eff.example", size, open, 0, say, render, 0, 0, 0 };
AGM_FACE(atelier_eff_example) = { sizeof(agm_face), sizeof(Seen), draw };
