/* GlowCore – a zip of sounds, read where it lies (include/glow_packs.h says what this is for).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * The central directory from the end of the file, then only the entries that are asked for, as ipad/core/zip.js reads
 * a zip for the pages (the same entries, in the same order, under the same names). The zip is memory the host keeps
 * (a file it has mapped), where an entry that was stored is handed out as it lies there, or whatever a host's own
 * function reads from (a file of gigabytes, a piece at a time: only the directory is kept). One that was deflated is
 * inflated here (RFC 1951). Plain C11, no Apple header. */
#include "include/glow_packs.h"
#include <stdlib.h>
#include <string.h>

static uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t u32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint64_t u64(const uint8_t *p) { return (uint64_t)u32(p) | (uint64_t)u32(p + 4) << 32; }

/* ---- inflate ------------------------------------------------------------------------------------------------------
   Codes are read through a table of the next FAST bits; the few longer ones are finished a bit at a time from the
   counts of each length (a canonical code needs nothing else). */
#define FAST 10
typedef struct {
  uint16_t fast[1 << FAST];             /* the next FAST bits -> length << 12 | symbol (0: a longer code) */
  uint16_t count[16], sym[288];         /* codes of each length; the symbols in the order of their codes */
} huff_t;
typedef struct {
  const uint8_t *in; size_t n, pos;
  uint64_t buf; int cnt;                /* bits not read yet, the next one lowest */
  uint8_t *out; size_t cap, len;
  int bad;
} inf_t;

static int huff_make(huff_t *h, const uint8_t *len, int n)
{
  uint16_t offs[16]; int left = 1;
  memset(h, 0, sizeof *h);
  for (int i = 0; i < n; i++) h->count[len[i]]++;
  h->count[0] = 0;
  for (int l = 1; l < 16; l++) { left = (left << 1) - h->count[l]; if (left < 0) return 0; }   /* more codes than fit */
  offs[1] = 0;
  for (int l = 1; l < 15; l++) offs[l + 1] = (uint16_t)(offs[l] + h->count[l]);
  for (int i = 0; i < n; i++) if (len[i]) h->sym[offs[len[i]]++] = (uint16_t)i;
  /* the table: each short code, its bits turned round (deflate sends a code's first bit first), in every place the
     bits after it may take */
  int code = 0, k = 0;
  for (int l = 1; l <= FAST; l++) {
    for (int c = 0; c < h->count[l]; c++, code++, k++) {
      int rev = 0;
      for (int b = 0; b < l; b++) if (code & (1 << b)) rev |= 1 << (l - 1 - b);
      for (int j = rev; j < (1 << FAST); j += 1 << l) h->fast[j] = (uint16_t)(l << 12 | h->sym[k]);
    }
    code <<= 1;
  }
  return 1;
}
static void fill(inf_t *s) { while (s->cnt <= 56 && s->pos < s->n) { s->buf |= (uint64_t)s->in[s->pos++] << s->cnt; s->cnt += 8; } }
static uint32_t bits(inf_t *s, int n)
{
  if (s->cnt < n) { fill(s); if (s->cnt < n) { s->bad = 1; return 0; } }
  uint32_t v = (uint32_t)(s->buf & ((1ull << n) - 1));
  s->buf >>= n; s->cnt -= n;
  return v;
}
static int decode(inf_t *s, const huff_t *h)
{
  if (s->cnt < 15) fill(s);
  uint16_t f = h->fast[s->buf & ((1u << FAST) - 1)];
  if (f) {
    int l = f >> 12;
    if (l > s->cnt) { s->bad = 1; return -1; }
    s->buf >>= l; s->cnt -= l;
    return f & 0xFFF;
  }
  int code = 0, first = 0, index = 0;                 /* a longer code: a bit at a time */
  for (int l = 1; l < 16; l++) {
    if (!s->cnt) { s->bad = 1; return -1; }
    code |= (int)(s->buf & 1); s->buf >>= 1; s->cnt--;
    int c = h->count[l];
    if (code - c < first) return h->sym[index + (code - first)];
    index += c; first += c; first <<= 1; code <<= 1;
  }
  s->bad = 1;
  return -1;
}
static const uint16_t LEN_BASE[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
static const uint8_t LEN_MORE[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
static const uint16_t DIST_BASE[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
static const uint8_t DIST_MORE[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };

/* a block's codes: 1 its end was reached, 0 the output is full (the caller asked for the start only), -1 damaged */
static int codes(inf_t *s, const huff_t *lit, const huff_t *dist)
{
  for (;;) {
    int sym = decode(s, lit);
    if (sym < 0) return -1;
    if (sym < 256) { if (s->len == s->cap) return 0; s->out[s->len++] = (uint8_t)sym; continue; }
    if (sym == 256) return 1;
    sym -= 257;
    if (sym >= 29) return -1;
    uint32_t len = LEN_BASE[sym] + bits(s, LEN_MORE[sym]);
    int ds = decode(s, dist);
    if (ds < 0 || ds >= 30) return -1;
    size_t d = (size_t)DIST_BASE[ds] + bits(s, DIST_MORE[ds]);
    if (s->bad || d > s->len) return -1;
    for (; len; len--) { if (s->len == s->cap) return 0; s->out[s->len] = s->out[s->len - d]; s->len++; }
  }
}
/* Deflated bytes into out (cap bytes of room). -> the bytes made, or -1: damaged. whole says whether the stream ended
   (0: the room ran out first, which is no error: a caller may want only a file's first bytes) */
static long long inflate(const uint8_t *in, size_t n, uint8_t *out, size_t cap, int *whole)
{
  static const uint8_t ORDER[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
  inf_t s; memset(&s, 0, sizeof s);
  huff_t *lit = (huff_t *)malloc(2 * sizeof(huff_t)), *dist = lit ? lit + 1 : 0;
  if (!lit) return -1;
  s.in = in; s.n = n; s.out = out; s.cap = cap;
  *whole = 0;
  for (int last = 0; !last; ) {
    last = (int)bits(&s, 1);
    uint32_t type = bits(&s, 2);
    int r;
    if (s.bad) goto damaged;
    if (type == 0) {                                  /* stored: from the next whole byte, its length twice */
      s.buf >>= s.cnt & 7; s.cnt -= s.cnt & 7;
      uint32_t len = bits(&s, 16), nlen = bits(&s, 16);
      if (s.bad || (len ^ 0xFFFFu) != nlen) goto damaged;
      for (; len; len--) {
        if (s.len == s.cap) goto full;
        uint32_t b = bits(&s, 8);
        if (s.bad) goto damaged;
        s.out[s.len++] = (uint8_t)b;
      }
      continue;
    }
    if (type == 1) {                                  /* the fixed codes */
      uint8_t l[288 + 30]; int i = 0;
      for (; i < 144; i++) l[i] = 8;
      for (; i < 256; i++) l[i] = 9;
      for (; i < 280; i++) l[i] = 7;
      for (; i < 288; i++) l[i] = 8;
      for (i = 0; i < 30; i++) l[288 + i] = 5;
      huff_make(lit, l, 288); huff_make(dist, l + 288, 30);
    } else if (type == 2) {                           /* codes of this block's own, their lengths coded too */
      uint8_t l[288 + 32], cl[19]; huff_t *lens = (huff_t *)malloc(sizeof(huff_t));
      if (!lens) goto damaged;
      int nlit = (int)bits(&s, 5) + 257, ndist = (int)bits(&s, 5) + 1, ncl = (int)bits(&s, 4) + 4, i = 0, ok = 1;
      memset(cl, 0, sizeof cl);
      for (int k = 0; k < ncl; k++) cl[ORDER[k]] = (uint8_t)bits(&s, 3);
      if (s.bad || nlit > 286 || ndist > 30 || !huff_make(lens, cl, 19)) ok = 0;
      while (ok && i < nlit + ndist) {
        int sym = decode(&s, lens);
        if (sym < 0) { ok = 0; break; }
        if (sym < 16) { l[i++] = (uint8_t)sym; continue; }
        int rep, v = 0;
        if (sym == 16) { if (!i) { ok = 0; break; } v = l[i - 1]; rep = 3 + (int)bits(&s, 2); }
        else if (sym == 17) rep = 3 + (int)bits(&s, 3);
        else rep = 11 + (int)bits(&s, 7);
        if (s.bad || i + rep > nlit + ndist) { ok = 0; break; }
        while (rep--) l[i++] = (uint8_t)v;
      }
      free(lens);
      if (!ok || !l[256] || !huff_make(lit, l, nlit) || !huff_make(dist, l + nlit, ndist)) goto damaged;
    } else goto damaged;
    r = codes(&s, lit, dist);
    if (r < 0 || s.bad) goto damaged;
    if (r == 0) goto full;
  }
  *whole = 1;
full:
  free(lit);
  return (long long)s.len;
damaged:
  free(lit);
  return -1;
}

/* ---- the zip ------------------------------------------------------------------------------------------------------ */
typedef struct { char *name; uint32_t method; uint64_t csize, usize, local; } zent;
struct glow_zip {
  const uint8_t *d; uint64_t n;         /* the zip in memory (0: read by rd), and its length */
  glow_read rd; void *ctx;
  zent *e; int count, cap;
  int *exact, *lower; int hcap;         /* name -> entry + 1, by its letters; by its letters in lower case (the last) */
};
static uint32_t hash(const char *s, int fold)
{
  uint32_t h = 2166136261u;
  for (; *s; s++) { unsigned char c = (unsigned char)*s; if (fold && c >= 'A' && c <= 'Z') c = (unsigned char)(c + 32); h = (h ^ c) * 16777619u; }
  return h;
}
static int same_fold(const char *a, const char *b)
{
  for (;; a++, b++) {
    unsigned char x = (unsigned char)*a, y = (unsigned char)*b;
    if (x >= 'A' && x <= 'Z') x = (unsigned char)(x + 32);
    if (y >= 'A' && y <= 'Z') y = (unsigned char)(y + 32);
    if (x != y) return 0;
    if (!x) return 1;
  }
}
static int find_exact(const glow_zip *z, const char *name)
{
  if (!z->hcap) return -1;
  for (uint32_t i = hash(name, 0) & (uint32_t)(z->hcap - 1); z->exact[i]; i = (i + 1) & (uint32_t)(z->hcap - 1))
    if (!strcmp(z->e[z->exact[i] - 1].name, name)) return z->exact[i] - 1;
  return -1;
}
/* the entries as the directory lists them (n of them) into the zip's own list and its two indexes. A name met twice:
   the later entry, in the first one's place (a page's Map does the same) */
static void index_all(glow_zip *z, int n)
{
  z->count = 0;
  for (int k = 0; k < n; k++) {
    int have = find_exact(z, z->e[k].name);
    if (have >= 0) { free(z->e[have].name); z->e[have] = z->e[k]; continue; }
    uint32_t i = hash(z->e[k].name, 0) & (uint32_t)(z->hcap - 1);
    while (z->exact[i]) i = (i + 1) & (uint32_t)(z->hcap - 1);
    z->e[z->count] = z->e[k];
    z->exact[i] = ++z->count;
  }
  for (int k = 0; k < z->count; k++) {
    uint32_t i = hash(z->e[k].name, 1) & (uint32_t)(z->hcap - 1);
    while (z->lower[i] && !same_fold(z->e[z->lower[i] - 1].name, z->e[k].name)) i = (i + 1) & (uint32_t)(z->hcap - 1);
    z->lower[i] = k + 1;                              /* (two names that differ in case only: the later one) */
  }
}

void glow_zip_close(glow_zip *z)
{
  if (!z) return;
  for (int i = 0; i < z->count; i++) free(z->e[i].name);
  free(z->e); free(z->exact); free(z->lower); free(z);
}
/* n bytes of the zip from `at` on: where they lie, or read into memory of their own (*own). 0: they are not there, or
   the host could not read them */
static const uint8_t *part(const glow_zip *z, uint64_t at, uint64_t n, void **own, const char **why)
{
  *own = 0;
  if (at > z->n || n > z->n - at) { if (why) *why = "a zip cut short"; return 0; }
  if (z->d) return z->d + at;
  uint8_t *b = n < (uint64_t)SIZE_MAX ? (uint8_t *)malloc((size_t)n + 1) : 0;
  if (!b) { if (why) *why = "no memory"; return 0; }
  if (n && !z->rd(z->ctx, at, b, (size_t)n)) { free(b); if (why) *why = "the file could not be read"; return 0; }
  *own = b;
  return b;
}
static const char *directory(glow_zip *z);
static glow_zip *opened(glow_zip *z, const char **why)
{
  const char *w = z ? directory(z) : "no memory";
  if (why) *why = w;
  if (!w) return z;
  glow_zip_close(z);
  return 0;
}
glow_zip *glow_zip_open(const uint8_t *d, size_t n, const char **why)
{
  glow_zip *z = (glow_zip *)calloc(1, sizeof *z);
  static const uint8_t nothing = 0;
  if (z) { z->d = d ? d : &nothing; z->n = d ? n : 0; }
  return opened(z, why);
}
glow_zip *glow_zip_open_read(glow_read rd, void *ctx, uint64_t n, const char **why)
{
  glow_zip *z = (glow_zip *)calloc(1, sizeof *z);
  if (z) { z->rd = rd; z->ctx = ctx; z->n = n; }
  return opened(z, why);
}

static const char *entries(glow_zip *z, const uint8_t *cd, uint64_t cd_size, uint64_t count);
static const char *directory(glow_zip *z)          /* the zip's entries read: 0, or what is wrong with it */
{
  const char *w = 0;
  void *own = 0;
  /* the end of central directory record: in the last 22 bytes, or before a comment of up to 65535 */
  const size_t tail = z->n < 22 + 65535 + 20 ? (size_t)z->n : 22 + 65535 + 20;
  const uint8_t *t = part(z, z->n - tail, tail, &own, &w);
  if (!t) return w;
  size_t e = (size_t)-1;
  if (tail >= 22) for (size_t i = tail - 22 + 1; i-- > 0; ) if (u32(t + i) == 0x06054b50u) { e = i; break; }
  if (e == (size_t)-1) { free(own); return "not a zip file"; }
  uint64_t count = u16(t + e + 10), cd_size = u32(t + e + 12), cd_off = u32(t + e + 16), at = 0;
  const int far = count == 0xffff || cd_size == 0xffffffffu || cd_off == 0xffffffffu;   /* ZIP64: its locator sits just before */
  if (far && (e < 20 || u32(t + e - 20) != 0x07064b50u)) { free(own); return "a ZIP64 file without its locator"; }
  if (far) at = u64(t + e - 20 + 8);
  free(own);
  if (far) {
    if (at > z->n || z->n - at < 56) return "a damaged ZIP64 record";
    const uint8_t *r = part(z, at, 56, &own, &w);
    if (!r) return w;
    if (u32(r) != 0x06064b50u) w = "a damaged ZIP64 record";
    count = u64(r + 32); cd_size = u64(r + 40); cd_off = u64(r + 48);
    free(own);
    if (w) return w;
  }
  if (cd_off > z->n || cd_size > z->n - cd_off) return "a damaged central directory";
  const uint8_t *cd = part(z, cd_off, cd_size, &own, &w);
  if (!cd) return w;
  w = entries(z, cd, cd_size, count);
  free(own);
  return w;
}
static const char *entries(glow_zip *z, const uint8_t *cd, uint64_t cd_size, uint64_t count)
{
  uint64_t o = 0;
  for (uint64_t k = 0; k < count && o + 46 <= cd_size; k++) {
    if (u32(cd + o) != 0x02014b50u) return "a damaged central directory";
    uint32_t method = u16(cd + o + 10);
    uint64_t csize = u32(cd + o + 20), usize = u32(cd + o + 24), local = u32(cd + o + 42);
    uint64_t nl = u16(cd + o + 28), xl = u16(cd + o + 30), cl = u16(cd + o + 32);
    uint64_t x = o + 46 + nl, xe = x + xl;
    if (xe > cd_size) return "a damaged central directory";
    while (x + 4 <= xe) {                             /* ZIP64 sizes and offset, where the 32-bit ones are full */
      uint32_t id = u16(cd + x), len = u16(cd + x + 2);
      if (id == 1) {
        uint64_t p = x + 4;
        if (usize == 0xffffffffu) { if (p + 8 > xe) return "a damaged central directory"; usize = u64(cd + p); p += 8; }
        if (csize == 0xffffffffu) { if (p + 8 > xe) return "a damaged central directory"; csize = u64(cd + p); p += 8; }
        if (local == 0xffffffffu) { if (p + 8 > xe) return "a damaged central directory"; local = u64(cd + p); }
      }
      x += 4 + len;
    }
    if (nl && cd[o + 46 + nl - 1] != '/' && cd[o + 46 + nl - 1] != '\\') {   /* (a folder's own entry: left out) */
      char *name = (char *)malloc((size_t)nl + 1);
      if (!name) return "no memory";
      memcpy(name, cd + o + 46, (size_t)nl); name[nl] = 0;
      for (uint64_t i = 0; i < nl; i++) if (name[i] == '\\') name[i] = '/';
      if (z->count == z->cap) {
        int cap = z->cap ? z->cap * 2 : 256; zent *ne = (zent *)realloc(z->e, (size_t)cap * sizeof *ne);
        if (!ne) { free(name); return "no memory"; }
        z->e = ne; z->cap = cap;
      }
      zent *en = &z->e[z->count++];
      en->name = name; en->method = method; en->csize = csize; en->usize = usize; en->local = local;
    }
    o = xe + cl;
  }
  z->hcap = 64; while (z->hcap < z->count * 2 + 2) z->hcap *= 2;
  z->exact = (int *)calloc((size_t)z->hcap, sizeof(int)); z->lower = (int *)calloc((size_t)z->hcap, sizeof(int));
  if (!z->exact || !z->lower) return "no memory";
  index_all(z, z->count);
  return 0;
}

int glow_zip_count(const glow_zip *z) { return z->count; }
const char *glow_zip_name(const glow_zip *z, int i) { return i >= 0 && i < z->count ? z->e[i].name : ""; }
uint64_t glow_zip_size(const glow_zip *z, int i) { return i >= 0 && i < z->count ? (z->e[i].method ? z->e[i].usize : z->e[i].csize) : 0; }
int glow_zip_find(const glow_zip *z, const char *name)
{
  int k = find_exact(z, name);
  if (k >= 0 || !z->hcap) return k;
  for (uint32_t i = hash(name, 1) & (uint32_t)(z->hcap - 1); z->lower[i]; i = (i + 1) & (uint32_t)(z->hcap - 1))
    if (same_fold(z->e[z->lower[i] - 1].name, name)) return z->lower[i] - 1;
  return -1;
}

/* the first `most` of an entry's packed bytes (all of them: most = its csize), where they lie in the zip or in memory
   of their own (*own): 0 when their place is not in the file */
static const uint8_t *packed(const glow_zip *z, const zent *en, uint64_t most, void **own, const char **why)
{
  *own = 0;
  if (en->local > z->n || z->n - en->local < 30) { if (why) *why = "a damaged entry"; return 0; }
  const uint8_t *h = part(z, en->local, 30, own, why);
  if (!h) return 0;
  const int good = u32(h) == 0x04034b50u;
  const uint64_t start = en->local + 30 + u16(h + 26) + u16(h + 28);
  free(*own); *own = 0;
  if (!good) { if (why) *why = "a damaged entry"; return 0; }
  if (start > z->n || en->csize > z->n - start) { if (why) *why = "an entry cut short"; return 0; }
  return part(z, start, most < en->csize ? most : en->csize, own, why);
}
const uint8_t *glow_zip_bytes(const glow_zip *z, int i, size_t *n, void **own, const char **why)
{
  *n = 0; *own = 0;
  if (why) *why = 0;
  if (i < 0 || i >= z->count) { if (why) *why = "not in the zip"; return 0; }
  const zent *en = &z->e[i];
  /* a size the packed bytes could never reach is refused before any memory is asked for: deflate at its very best
     makes 258 bytes of 2 bits (1032 to 1), so a damaged directory cannot ask for the whole machine */
  if (en->method == 8 && (en->usize / 1032 > en->csize || en->usize >= (uint64_t)SIZE_MAX)) { if (why) *why = "an entry that does not unpack to its size"; return 0; }
  if (en->method != 0 && en->method != 8) { if (why) *why = "packed in a way this reader does not know"; return 0; }
  const uint8_t *raw = packed(z, en, en->csize, own, why);
  if (!raw) return 0;
  if (en->method == 0) { *n = (size_t)en->csize; return raw; }
  void *in = *own;
  uint8_t *out = (uint8_t *)malloc((size_t)en->usize + 1);   /* (a byte more: a stream longer than it says is seen) */
  *own = 0;
  if (!out) { free(in); if (why) *why = "no memory"; return 0; }
  int whole = 0;
  long long got = inflate(raw, (size_t)en->csize, out, (size_t)en->usize + 1, &whole);
  free(in);
  if (got < 0 || (uint64_t)got != en->usize || !whole) { free(out); if (why) *why = "an entry that does not unpack to its size"; return 0; }
  *n = (size_t)got; *own = out;
  return out;
}
size_t glow_zip_head(const glow_zip *z, int i, uint8_t *out, size_t cap)
{
  if (i < 0 || i >= z->count) return 0;
  const zent *en = &z->e[i];
  if (en->method != 0 && en->method != 8) return 0;
  /* (deflate may take a little more room than what it packs, a stream made to be awkward much more: then all of it) */
  for (uint64_t most = en->method ? (uint64_t)cap * 2 + 4096 : cap; ; most = en->csize) {
    void *own = 0;
    const uint8_t *raw = packed(z, en, most, &own, 0);
    if (!raw) return 0;
    const size_t have = (size_t)(most < en->csize ? most : en->csize);
    long long got = (long long)have;
    int whole = 0;
    if (en->method == 0) memcpy(out, raw, have); else got = inflate(raw, have, out, cap, &whole);
    free(own);
    if (got >= 0) return (size_t)got;
    if (most >= en->csize) return 0;
  }
}
