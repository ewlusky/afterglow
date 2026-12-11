/* AFTERGLOW for the FM-1 – a sample bank's checks: its CRC, reading its logical bytes, the header's sense.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * No hardware here: the app hands over the bank's spans (ag_bank.h), the bench and the host a buffer. */
#include <stddef.h>
#include "ag_bank.h"

void *memcpy(void *, const void *, size_t);

static uint32_t crc_tab[256];
static int crc_ready;

uint32_t agb_crc32(uint32_t crc, const uint8_t *p, uint32_t n)
{
  if (!crc_ready) {
    for (uint32_t i = 0; i < 256; i++) {
      uint32_t c = i;
      for (int k = 0; k < 8; k++) c = c & 1u ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      crc_tab[i] = c;
    }
    crc_ready = 1;
  }
  crc = ~crc;
  while (n--) crc = crc_tab[(crc ^ *p++) & 0xFFu] ^ (crc >> 8);
  return ~crc;
}

uint32_t agb_capacity(const agb_span *sp, int nsp)
{
  uint32_t n = 0;
  for (int i = 0; i < nsp; i++) n += sp[i].n;
  return n;
}

/* the logical bytes [off, off + n) into dst: 0, or -1 past the end */
int agb_read(const agb_span *sp, int nsp, uint32_t off, void *dst, uint32_t n)
{
  uint8_t *d = (uint8_t *)dst;
  for (int i = 0; i < nsp && n; i++) {
    if (off >= sp[i].n) { off -= sp[i].n; continue; }
    uint32_t k = sp[i].n - off; if (k > n) k = n;
    memcpy(d, sp[i].p + off, k);
    d += k; n -= k; off = 0;
  }
  return n ? -1 : 0;
}

/* the CRC of the logical bytes [off, off + n), span by span (past the end: not the CRC of anything) */
uint32_t agb_crc_range(const agb_span *sp, int nsp, uint32_t off, uint32_t n)
{
  uint32_t c = 0;
  for (int i = 0; i < nsp && n; i++) {
    if (off >= sp[i].n) { off -= sp[i].n; continue; }
    uint32_t k = sp[i].n - off; if (k > n) k = n;
    c = agb_crc32(c, sp[i].p + off, k);
    n -= k; off = 0;
  }
  return n ? ~c : c;
}

/* the header read and its sense checked (and with full, the whole bank's CRC): 0 = a bank; else why not */
int agb_check(const agb_span *sp, int nsp, agb_head *h, int full)
{
  uint32_t cap = agb_capacity(sp, nsp);
  if (agb_read(sp, nsp, 0, h, sizeof *h)) return 1;
  if (h->magic != AGB_MAGIC) return 2;                      /* (erased flash, another firmware's data: no bank) */
  if (agb_crc32(0, (const uint8_t *)h, 60) != h->hcrc) return 3;
  if (h->version != AGB_VERSION) return 4;
  if (h->total < AGB_HEAD || h->total > cap || (h->total & 7u)) return 5;
  if (!h->n_sounds || h->n_sounds > AGB_SOUNDS || h->n_zones > AGB_ZONES || h->n_samples > AGB_SAMPLES) return 6;
  uint32_t t = (uint32_t)h->n_sounds * AGB_SOUND + (uint32_t)h->n_zones * AGB_ZONE + (uint32_t)h->n_samples * AGB_SAMPLE;
  if (h->tables < t || (h->tables & 7u) || AGB_HEAD + h->tables > h->total) return 7;
  if (full && agb_crc_range(sp, nsp, AGB_HEAD, h->total - AGB_HEAD) != h->crc) return 8;
  return 0;
}
