/* GlowCore, inside – the table of one copy (copies/glowN_table.c includes this after glow_engine.h, GLOW_COPY and the
 * renames, so every name below is that copy's).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky). */
GLUE_PLAY(GLUE_DECL)
GLUE_QUERY(GLUE_DECL)
GLUE_PAD(GLUE_DECL)
GLUE_PCM_QUERY(GLUE_DECL)
GLUE_PCM(GLUE_DECL)
GLUE_GROOVE(GLUE_DECL)
GLUE_SLOTS(GLUE_DECL)
#ifdef AG_HUB
GLUE_HUB(GLUE_DECL)
#endif
GLUE_HOSTPAD(GLUE_DECL)
int ag_pcm_slot(int slot, const agb_sound *b, const agb_zone *z, int nz, const ag_pcm *sm, int ns);
int ag_pcm_slot_synth(int slot, const agb_sound *b, const agb_synth *o);
int ag_pcm_slot_host(int slot, const agb_sound *b, const ag_host *h);
int ag_fx_place(int place, const ag_host *h);
void ag_says(float *to);
void ag_click_to(float *to);

#define GLOW_VALUE(r, n, p) n,
const glow_engine GLOW_NS(table) = {
  { GLUE_QUERY(GLOW_VALUE) GLUE_GROOVE(GLOW_VALUE) GLUE_PCM_QUERY(GLOW_VALUE) },
  GLUE_PLAY(GLOW_VALUE)
  GLUE_PCM(GLOW_VALUE)
  GLUE_PAD(GLOW_VALUE)
  GLUE_SLOTS(GLOW_VALUE)
#ifdef AG_HUB
  GLUE_HUB(GLOW_VALUE)
#endif
  GLUE_HOSTPAD(GLOW_VALUE)
  ag_pcm_slot,
  ag_pcm_slot_synth,
  ag_pcm_slot_host,
  ag_fx_place,
  ag_says,
  ag_click_to,
  GLOW_BSS_A, GLOW_BSS_Z, GLOW_DATA_A, GLOW_DATA_Z
};
