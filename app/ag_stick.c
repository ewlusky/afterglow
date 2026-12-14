/* AFTERGLOW for the FM-1 – a bank made from a USB stick's sound library: the fit and the merge (see ag_stick.h).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky). */
#include <stddef.h>
#include "ag_stick.h"

void *memcpy(void *, const void *, size_t);

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t rd16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static void wr32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static void wr16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static uint32_t up8(uint32_t n) { return (n + 7u) & ~7u; }

int agl_head_ok(const agl_head *h, uint32_t file_bytes)
{
  if (h->magic != AGL_MAGIC) return 1;
  if (agb_crc32(0, (const uint8_t *)h, 60) != h->hcrc) return 2;
  if (h->version != AGL_VERSION) return 3;
  if (!h->n_sounds || h->n_sounds > AGL_SOUNDS || h->n_steps != AGL_STEPS) return 4;
  if (h->index_end != AGL_HEAD + (uint32_t)h->n_sounds * (AGL_SOUND + AGL_STEPS * AGL_VAR)) return 5;
  if (h->file_bytes != file_bytes || h->index_end > file_bytes) return 6;
  return 0;
}
uint32_t agl_vars_at(const agl_head *h, int sound)
{
  return AGL_HEAD + (uint32_t)h->n_sounds * AGL_SOUND + (uint32_t)sound * AGL_STEPS * AGL_VAR;
}

/* ---- the fit ---------------------------------------------------------------------------------------------------- */
static uint32_t tabs(const agl_var *v) { return AGB_SOUND + AGB_ZONE * (uint32_t)v->nz + AGB_SAMPLE * (uint32_t)v->ns; }
static uint32_t slices(const agl_var *v) { return v->bytes - AGB_HEAD - v->tables; }

uint32_t agl_bytes(const agl_pick *p, int n)
{
  uint32_t t = 0, s = 0;
  for (int i = 0; i < n; i++) { const agl_var *v = &p[i].v[p[i].step]; t += tabs(v); s += slices(v); }
  return AGB_HEAD + up8(t) + s;
}
static int next_step(const agl_pick *p)              /* the next smaller size it has (-1: none) */
{
  for (int s = p->step + 1; s < AGL_STEPS; s++) if (p->v[s].bytes) return s;
  return -1;
}
uint32_t agl_fit(agl_pick *p, int n, uint32_t cap)
{
  if (n <= 0 || n > AGB_SOUNDS) return 0;
  for (int i = 0; i < n; i++) {
    int s = 0;
    while (s < AGL_STEPS && !p[i].v[s].bytes) s++;
    if (s == AGL_STEPS) return 0;
    p[i].step = (uint8_t)s;
  }
  for (;;) {
    uint32_t nz = 0, ns = 0, total = agl_bytes(p, n);
    for (int i = 0; i < n; i++) { nz += p[i].v[p[i].step].nz; ns += p[i].v[p[i].step].ns; }
    if (total <= cap && nz <= AGB_ZONES && ns <= AGB_SAMPLES) return total;
    int best = -1;
    int32_t save = 0;
    for (int i = 0; i < n; i++) {
      int nx = next_step(&p[i]);
      if (nx < 0) continue;
      const agl_var *a = &p[i].v[p[i].step], *b = &p[i].v[nx];
      int32_t d = (int32_t)(tabs(a) + slices(a)) - (int32_t)(tabs(b) + slices(b));
      if (best < 0 || d > save) { best = i; save = d; }
    }
    if (best < 0) return 0;
    p[best].step = (uint8_t)next_step(&p[best]);
  }
}

/* ---- the merge -------------------------------------------------------------------------------------------------- */
void agl_merge_begin(agl_merge *m, const agl_pick *p, int n)
{
  uint8_t *z = (uint8_t *)m;
  for (uint32_t k = 0; k < sizeof *m; k++) z[k] = 0;
  m->p = p; m->n = n;
  uint32_t t = 0, s = 0;
  for (int i = 0; i < n; i++) {
    const agl_var *v = &p[i].v[p[i].step];
    t += tabs(v); s += slices(v); m->nz += v->nz; m->ns += v->ns;
  }
  m->tables = up8(t);
  m->total = AGB_HEAD + m->tables + s;
  m->zones_at = AGB_HEAD + AGB_SOUND * (uint32_t)n;
  m->samples_at = m->zones_at + AGB_ZONE * m->nz;
  m->sl = AGB_HEAD + m->tables;
}
uint32_t agl_merge_done(const agl_merge *m) { return m->done + m->at; }
uint32_t agl_merge_all(const agl_merge *m)
{
  uint32_t a = 0;
  for (int i = 0; i < m->n; i++) a += m->p[i].v[m->p[i].step].bytes;
  return a;
}

int agl_merge_step(agl_merge *m, agl_rd rd, agl_wr wr, void *ctx, uint8_t *buf, uint32_t bufn, uint32_t budget)
{
  if (m->err) return m->err;
  while (m->i < m->n) {
    const agl_pick *q = &m->p[m->i];
    const agl_var *v = &q->v[q->step];
    uint32_t base = v->off, end_tab = AGB_HEAD + v->tables, k;
    uint32_t z0 = AGB_HEAD + AGB_SOUND, s0 = z0 + AGB_ZONE * v->nz, s1 = s0 + AGB_SAMPLE * v->ns;
    if (budget == 0) return 1;
    if (m->at == 0) {                                /* its own header: what the index said it is */
      if (rd(ctx, q->file, base, &m->h, AGB_HEAD)) return m->err = -1;
      if (m->h.magic != AGB_MAGIC || m->h.version != AGB_VERSION || agb_crc32(0, (const uint8_t *)&m->h, 60) != m->h.hcrc ||
          m->h.total != v->bytes || m->h.n_sounds != 1 || m->h.n_zones != v->nz || m->h.n_samples != v->ns ||
          m->h.tables != v->tables || v->tables < tabs(v) || v->bytes < end_tab || (v->tables & 7u) || (v->bytes & 7u))
        return m->err = -3;
      m->crc = 0; m->at = AGB_HEAD; k = AGB_HEAD;
    } else if (m->at < z0) {                         /* its sound: its zones from the bank's zb */
      if (rd(ctx, q->file, base + m->at, buf, AGB_SOUND)) return m->err = -1;
      m->crc = agb_crc32(m->crc, buf, AGB_SOUND);
      if (rd16(buf + 22) != 0 || rd16(buf + 24) != v->nz) return m->err = -3;
      wr16(buf + 22, m->zb);
      if (wr(ctx, AGB_HEAD + AGB_SOUND * (uint32_t)m->i, buf, AGB_SOUND)) return m->err = -2;
      m->at = z0; k = AGB_SOUND;
    } else if (m->at < s0) {                         /* its zones: their samples from the bank's sb */
      uint32_t j = (m->at - z0) / AGB_ZONE, c = (s0 - m->at) / AGB_ZONE, most = bufn / AGB_ZONE;
      if (c > most) c = most;
      k = c * AGB_ZONE;
      if (rd(ctx, q->file, base + m->at, buf, k)) return m->err = -1;
      m->crc = agb_crc32(m->crc, buf, k);
      for (uint32_t e = 0; e < c; e++) {
        uint8_t *z = buf + e * AGB_ZONE;
        if (rd16(z + 8) >= v->ns) return m->err = -3;
        wr16(z + 8, rd16(z + 8) + m->sb);
      }
      if (wr(ctx, m->zones_at + AGB_ZONE * (m->zb + j), buf, k)) return m->err = -2;
      m->at += k;
    } else if (m->at < s1) {                         /* its samples: their slices where the bank has them */
      uint32_t j = (m->at - s0) / AGB_SAMPLE, c = (s1 - m->at) / AGB_SAMPLE, most = bufn / AGB_SAMPLE;
      if (c > most) c = most;
      k = c * AGB_SAMPLE;
      if (rd(ctx, q->file, base + m->at, buf, k)) return m->err = -1;
      m->crc = agb_crc32(m->crc, buf, k);
      for (uint32_t e = 0; e < c; e++) {
        uint8_t *s = buf + e * AGB_SAMPLE;
        uint32_t d = rd32(s), n = rd32(s + 4);
        if (d < end_tab || n > (v->bytes - end_tab) / 8u || d - end_tab > v->bytes - end_tab - 8u * n) return m->err = -3;
        wr32(s, d - end_tab + m->sl);
      }
      if (wr(ctx, m->samples_at + AGB_SAMPLE * (m->sb + j), buf, k)) return m->err = -2;
      m->at += k;
    } else if (m->at < end_tab) {                    /* its tables' padding: counted, not copied */
      k = end_tab - m->at;
      if (rd(ctx, q->file, base + m->at, buf, k)) return m->err = -1;
      m->crc = agb_crc32(m->crc, buf, k);
      m->at = end_tab;
    } else if (m->at < v->bytes) {                   /* its slices, as they are */
      k = v->bytes - m->at;
      if (k > bufn) k = bufn;
      if (k > budget) k = budget < 8u ? 8u : budget & ~7u;
      if (rd(ctx, q->file, base + m->at, buf, k)) return m->err = -1;
      m->crc = agb_crc32(m->crc, buf, k);
      if (wr(ctx, m->sl + (m->at - end_tab), buf, k)) return m->err = -2;
      m->at += k;
    } else {                                         /* all of it: its CRC, then the next sound */
      if (m->crc != m->h.crc) return m->err = -3;
      m->zb += v->nz; m->sb += v->ns; m->sl += v->bytes - end_tab;
      m->done += v->bytes; m->at = 0; m->i++;
      continue;
    }
    budget = k >= budget ? 0 : budget - k;
  }
  {                                                  /* the bank's tables' padding: zeros, as the computer's */
    uint32_t a = m->samples_at + AGB_SAMPLE * m->ns, e = AGB_HEAD + m->tables;
    if (a < e) {
      uint8_t zero[8] = { 0 };
      if (wr(ctx, a, zero, e - a)) return m->err = -2;
    }
  }
  return 0;
}

void agl_merge_head(const agl_merge *m, const char *name, uint32_t crc, agb_head *h)
{
  uint8_t *z = (uint8_t *)h;
  for (uint32_t k = 0; k < sizeof *h; k++) z[k] = 0;
  h->magic = AGB_MAGIC; h->version = AGB_VERSION; h->total = m->total; h->crc = crc;
  h->n_sounds = (uint16_t)m->n; h->n_zones = (uint16_t)m->nz; h->n_samples = (uint16_t)m->ns; h->flags = 0;
  h->tables = m->tables;
  for (int i = 0; i < 31 && name && name[i]; i++) h->name[i] = (char)(name[i] & 0x7f);
  h->hcrc = agb_crc32(0, (const uint8_t *)h, 60);
}
