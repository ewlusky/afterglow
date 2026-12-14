/* AFTERGLOW for the FM-1 – the bench's check of a bank made from a USB stick's library (0.10, app/ag_stick.c): the FM-1's
 * fit and merge make the same bytes as the computer's (tools/bank/agl.mjs, "agbank.mjs merge"), in any size of piece;
 * the bank is whole (ag_bank.c's check); a damaged file, a stick that fails, a flash that refuses and too little room are
 * each refused, and leave no bank.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *   sticktest ONE.agl TWO.agl BIG.agb SMALL.agb    (BIG: sounds 0 1 2 of ONE and 0 of TWO fitted to 386304 bytes;
 *                                                   SMALL: the same fitted to 40000) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ag_stick.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

typedef struct { uint8_t *b; uint32_t n; } blob;
static blob load(const char *path)
{
  blob r = { 0, 0 };
  FILE *f = fopen(path, "rb");
  if (!f) { printf("sticktest: cannot read %s\n", path); exit(2); }
  fseek(f, 0, SEEK_END); r.n = (uint32_t)ftell(f); fseek(f, 0, SEEK_SET);
  r.b = malloc(r.n ? r.n : 1);
  if (fread(r.b, 1, r.n, f) != r.n) { printf("sticktest: short read %s\n", path); exit(2); }
  fclose(f);
  return r;
}

/* the stick: the files in memory (a read past a file's end, or of file -1, fails), and a read that fails on purpose */
static blob files[2];
static int fail_rd_after = -1, rds;
static int rd(void *ctx, int f, uint32_t off, void *dst, uint32_t n)
{
  (void)ctx;
  if (fail_rd_after >= 0 && rds++ >= fail_rd_after) return -1;
  if (f < 0 || f > 1 || off > files[f].n || n > files[f].n - off) return -1;
  memcpy(dst, files[f].b + off, n);
  return 0;
}
/* the flash: a bank's room, erased; each byte written once (as the FM-1's flash, whose bits only clear) */
#define ROOM 386304u
static uint8_t flash[ROOM], wrote[ROOM];
static int fail_wr_after = -1, wrs, twice;
static int wr(void *ctx, uint32_t off, const void *src, uint32_t n)
{
  (void)ctx;
  if (fail_wr_after >= 0 && wrs++ >= fail_wr_after) return -1;
  if (off > ROOM || n > ROOM - off) return -1;
  for (uint32_t i = 0; i < n; i++) {
    if (wrote[off + i]) twice++;
    wrote[off + i] = 1;
    flash[off + i] &= ((const uint8_t *)src)[i];
  }
  return 0;
}

static int sound_of(int f, int k, agl_pick *p)       /* a sound of a file, its variants read as the app reads them */
{
  agl_head h;
  memcpy(&h, files[f].b, sizeof h);
  if (agl_head_ok(&h, files[f].n) || k >= h.n_sounds) return -1;
  memset(p, 0, sizeof *p);
  p->file = (uint8_t)f; p->idx = (uint8_t)k;
  return rd(0, f, agl_vars_at(&h, k), p->v, sizeof p->v);
}

static int make(agl_pick *p, int n, uint32_t cap, uint32_t budget, uint32_t *total, int *steps_out)
{
  agl_merge m;
  uint8_t buf[512];
  memset(flash, 0xFF, sizeof flash); memset(wrote, 0, sizeof wrote); twice = 0;
  uint32_t t = agl_fit(p, n, cap);
  if (!t) return -10;
  for (int i = 0; i < n; i++) steps_out[i] = p[i].step;
  agl_merge_begin(&m, p, n);
  if (m.total != t || t > ROOM) return -11;
  int rc, calls = 0;
  uint32_t last = 0;
  while ((rc = agl_merge_step(&m, rd, wr, 0, buf, sizeof buf, budget)) == 1) {
    calls++;
    if (agl_merge_done(&m) < last) return -12;       /* (how far never goes back) */
    last = agl_merge_done(&m);
  }
  if (rc) return rc;
  if (agl_merge_done(&m) != agl_merge_all(&m)) return -13;
  /* the header last: the CRC of what was written, the name as the app makes it */
  agb_head h;
  uint32_t crc = agb_crc32(0, flash + AGB_HEAD, m.total - AGB_HEAD);
  int uniq = files[1].n && (p[0].file != p[n - 1].file);   /* (the bench's picks: one file, or both) */
  char name[32];
  agl_head lh;
  memcpy(&lh, files[p[0].file].b, sizeof lh);
  if (uniq) snprintf(name, sizeof name, "%.28s +1", lh.name); else snprintf(name, sizeof name, "%.31s", lh.name);
  agl_merge_head(&m, name, crc, &h);
  if (wr(0, 0, &h, sizeof h)) return -14;
  *total = m.total;
  (void)calls;
  return 0;
}

int main(int argc, char **argv)
{
  if (argc < 5) { printf("usage: sticktest ONE.agl TWO.agl BIG.agb SMALL.agb\n"); return 2; }
  files[0] = load(argv[1]); files[1] = load(argv[2]);
  blob big = load(argv[3]), small = load(argv[4]);
  agl_pick p[4];
  int steps[4];
  uint32_t total = 0;

  /* the files' heads and indexes, as the FM-1 lists them */
  for (int f = 0; f < 2; f++) {
    agl_head h;
    memcpy(&h, files[f].b, sizeof h);
    CHECK(agl_head_ok(&h, files[f].n) == 0, "file %d: its head is refused", f);
    CHECK(agb_crc32(0, files[f].b + AGL_HEAD, h.index_end - AGL_HEAD) == h.icrc, "file %d: its index CRC", f);
    CHECK(agl_head_ok(&h, files[f].n + 8) != 0, "file %d: a file of another length is refused", f);
  }

  /* the bank of four sounds with room to spare: every sound at its best, the computer's bytes, in any size of piece */
  static const uint32_t BUDGETS[4] = { 8, 100, 4096, 1u << 30 };
  for (int b = 0; b < 4; b++) {
    CHECK(!sound_of(0, 0, &p[0]) && !sound_of(0, 1, &p[1]) && !sound_of(0, 2, &p[2]) && !sound_of(1, 0, &p[3]), "the picks");
    int rc = make(p, 4, ROOM, BUDGETS[b], &total, steps);
    CHECK(rc == 0, "big, budget %u: rc %d", BUDGETS[b], rc);
    CHECK(total == big.n && !memcmp(flash, big.b, big.n), "big, budget %u: not the computer's bytes (%u, %u)", BUDGETS[b], total, big.n);
    CHECK(steps[0] == 0 && steps[1] == 0 && steps[2] == 0 && steps[3] == 0, "big: every sound at its best");
    CHECK(twice == 0, "big: a byte written twice");
  }
  {
    agb_span sp = { flash, ROOM };
    agb_head h;
    CHECK(agb_check(&sp, 1, &h, 1) == 0 && h.n_sounds == 4 && h.total == big.n, "big: the bank as the FM-1 checks it");
  }

  /* fitted to 40000 bytes: the pad, whose smaller size saves most, a size down; the computer's bytes again */
  CHECK(!sound_of(0, 0, &p[0]) && !sound_of(0, 1, &p[1]) && !sound_of(0, 2, &p[2]) && !sound_of(1, 0, &p[3]), "the picks");
  {
    int rc = make(p, 4, 40000, 512, &total, steps);
    CHECK(rc == 0, "small: rc %d", rc);
    CHECK(total == small.n && total <= 40000 && !memcmp(flash, small.b, small.n), "small: not the computer's bytes (%u, %u)", total, small.n);
    CHECK(steps[0] == 0 && steps[1] == 0 && steps[2] == 2 && steps[3] == 0, "small: steps %d %d %d %d", steps[0], steps[1], steps[2], steps[3]);
  }

  /* too little room even at the smallest sizes: refused before anything is written */
  CHECK(!sound_of(0, 0, &p[0]) && !sound_of(0, 1, &p[1]) && !sound_of(0, 2, &p[2]) && !sound_of(1, 0, &p[3]), "the picks");
  CHECK(agl_fit(p, 4, 20000) == 0, "20000 bytes: does not fit");
  CHECK(agl_fit(p, 0, ROOM) == 0, "no sound: nothing");
  {                                                  /* the smallest each has, together */
    uint32_t t = agl_fit(p, 4, 1);
    CHECK(t == 0, "1 byte: nothing");
    for (int i = 0; i < 4; i++) { int s = AGL_STEPS - 1; while (!p[i].v[s].bytes) s--; p[i].step = (uint8_t)s; }
    uint32_t least = agl_bytes(p, 4);
    CHECK(agl_fit(p, 4, least) == least, "the smallest sizes fit exactly %u bytes", least);
    CHECK(agl_fit(p, 4, least - 1) == 0, "one byte fewer does not");
  }

  /* a byte of a sound's slices damaged in the file: its CRC refuses it */
  {
    agl_pick q;
    CHECK(!sound_of(0, 2, &q), "the pad");
    agl_fit(&q, 1, ROOM);
    uint32_t at = q.v[q.step].off + q.v[q.step].bytes - 9u;
    files[0].b[at] ^= 0x10;
    int rc = make(&q, 1, ROOM, 512, &total, steps);
    CHECK(rc == -3, "a damaged slice: rc %d", rc);
    files[0].b[at] ^= 0x10;
    /* its zone pointing past its samples */
    uint32_t z = q.v[q.step].off + AGB_HEAD + AGB_SOUND + 8u;
    files[0].b[z] = 9;
    rc = make(&q, 1, ROOM, 512, &total, steps);
    CHECK(rc == -3, "a zone past its samples: rc %d", rc);
    files[0].b[z] = 0;
    rc = make(&q, 1, ROOM, 512, &total, steps);
    CHECK(rc == 0, "put back: rc %d", rc);
  }

  /* the stick gone half way, the flash refusing half way */
  CHECK(!sound_of(0, 0, &p[0]) && !sound_of(0, 1, &p[1]) && !sound_of(0, 2, &p[2]) && !sound_of(1, 0, &p[3]), "the picks");
  fail_rd_after = 20; rds = 0;
  CHECK(make(p, 4, ROOM, 512, &total, steps) == -1, "the stick gone");
  fail_rd_after = -1;
  fail_wr_after = 20; wrs = 0;
  CHECK(make(p, 4, ROOM, 512, &total, steps) == -2, "the flash refusing");
  fail_wr_after = -1;

  printf("sticktest: %d checks, %d failed\n", checks, fails);
  return fails ? 1 : 0;
}
