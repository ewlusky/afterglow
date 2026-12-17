/* GlowCore – a sound file decoded, and how loud it is (include/glow_packs.h says what this is for).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * FLAC as ipad/core/flac.js decodes it for the pages (every subframe type, wasted bits, both Rice codings with
 * escapes, the three stereo decorrelations; to 24 bits), WAV and AIFF as a browser's own decoder gives them: each
 * value the file's whole number over its full scale, so a page and a native app start from the same numbers. Plain
 * C11, no Apple header; built without -ffast-math and with -ffp-contract=off, as the engine is. */
#include "include/glow_packs.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static uint32_t le16(const uint8_t *p) { return (uint32_t)(p[0] | p[1] << 8); }
static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t be16(const uint8_t *p) { return (uint32_t)(p[0] << 8 | p[1]); }
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | (uint32_t)p[3]; }
static int tag(const uint8_t *b, size_t n, size_t o, const char *t) { return o + 4 <= n && !memcmp(b + o, t, 4); }
static int fail(const char **why, const char *text) { if (why) *why = text; return 0; }
/* an AIFF's rate: an 80-bit float, its exponent and the first 32 bits of its fraction */
static double ext80(const uint8_t *p) { return (double)be32(p + 2) * pow(2.0, (double)((int)(be16(p) & 0x7fff) - 16383 - 31)); }

/* ---- what a file holds, from its first bytes (packs.js audioInfo) -------------------------------------------- */
static uint32_t rate80(const uint8_t *p)             /* an AIFF's rate, a whole number (0: one that is none) */
{
  double v = floor(ext80(p) + 0.5);
  return v >= 0 && v < 4294967295.0 ? (uint32_t)v : 0;
}
int glow_audio_info(const uint8_t *b, size_t n, glow_ainfo *out)
{
  memset(out, 0, sizeof *out);
  if (n >= 26 && tag(b, n, 0, "fLaC")) {
    out->rate = (uint32_t)b[18] << 12 | (uint32_t)b[19] << 4 | (uint32_t)b[20] >> 4;
    out->ch = ((b[20] >> 1) & 7u) + 1u;
    out->bits = (((b[20] & 1u) << 4) | (uint32_t)(b[21] >> 4)) + 1u;
    out->frames = (uint64_t)(b[21] & 15u) << 32 | be32(b + 22);
    return out->rate != 0;
  }
  if (n >= 12 && tag(b, n, 0, "RIFF") && tag(b, n, 8, "WAVE")) {
    uint32_t ch = 0, rate = 0, align = 0, bits = 0; int fmt = 0;
    for (size_t o = 12; o + 8 <= n; ) {
      uint32_t len = le32(b + o + 4);
      if (tag(b, n, o, "fmt ") && o + 24 <= n) { fmt = 1; ch = le16(b + o + 10); rate = le32(b + o + 12); align = le16(b + o + 20); bits = le16(b + o + 22); }
      if (tag(b, n, o, "data")) {
        if (!fmt || !align) return 0;
        out->rate = rate; out->frames = len / align; out->ch = ch; out->bits = bits;
        return 1;
      }
      o += 8 + (size_t)len + (len & 1u);
    }
    return 0;
  }
  if (n >= 12 && tag(b, n, 0, "FORM") && (tag(b, n, 8, "AIFF") || tag(b, n, 8, "AIFC"))) {
    for (size_t o = 12; o + 8 <= n; ) {
      uint32_t len = be32(b + o + 4);
      if (tag(b, n, o, "COMM") && o + 26 <= n) {
        out->ch = be16(b + o + 8); out->frames = be32(b + o + 10); out->bits = be16(b + o + 14);
        out->rate = rate80(b + o + 16);
        return 1;
      }
      o += 8 + (size_t)len + (len & 1u);
    }
  }
  return 0;
}

void glow_audio_free(glow_audio *a) { free(a->x); a->x = 0; a->frames = 0; }
/* room for frames x ch values (ch: what is kept, two at most) */
static int audio_room(glow_audio *a, uint32_t rate, uint32_t ch, uint64_t frames)
{
  a->rate = rate; a->ch = ch > 2 ? 2 : ch; a->frames = frames;
  if (frames > (SIZE_MAX / sizeof(float)) / 2) return 0;
  a->x = (float *)malloc((size_t)(frames ? frames : 1) * a->ch * sizeof(float));
  return a->x != 0;
}

/* ---- FLAC (flac.js, line for line where it matters: what it skips, this skips) -------------------------------- */
typedef struct {
  const uint8_t *b; size_t n, pos; int bit;           /* the read position: a byte, and the bits of it already read */
  int cut;                                            /* a frame cut short was met */
} fl_t;
static uint32_t fl_at(const fl_t *f, size_t p) { return p < f->n ? f->b[p] : 0u; }
static uint64_t fl_bits(fl_t *f, int n)               /* n (<= 32) bits, unsigned */
{
  uint64_t v = 0;
  while (n > 0) {
    int avail = 8 - f->bit, take = avail < n ? avail : n;
    v = (v << take) | ((fl_at(f, f->pos) >> (avail - take)) & ((1u << take) - 1u));
    n -= take; f->bit += take;
    if (f->bit == 8) { f->bit = 0; f->pos++; }
  }
  return v;
}
static int64_t fl_sbits(fl_t *f, int n)
{
  if (!n) return 0;
  int64_t v = (int64_t)fl_bits(f, n), h = (int64_t)1 << (n - 1);
  return v >= h ? v - 2 * h : v;
}
static int64_t fl_unary(fl_t *f)                      /* zeros up to a one */
{
  int64_t q = 0;
  for (;;) {
    if (f->pos >= f->n) { f->cut = 1; return 0; }
    uint32_t cur = (f->b[f->pos] << f->bit) & 0xffu;
    if (!cur) { q += 8 - f->bit; f->bit = 0; f->pos++; continue; }
    int lz = 0;
    while (!(cur & 0x80u)) { cur <<= 1; lz++; }
    q += lz; f->bit += lz + 1;
    if (f->bit == 8) { f->bit = 0; f->pos++; }
    return q;
  }
}
/* Sums and products that wrap: a sound file's own numbers never come near 64 bits, a damaged one's may, and what
   comes of those must still be defined (its frame's check fails then, and it is left out). */
#define WADD(a, b) ((int64_t)((uint64_t)(a) + (uint64_t)(b)))
#define WSUB(a, b) ((int64_t)((uint64_t)(a) - (uint64_t)(b)))
#define WMUL(a, b) ((int64_t)((uint64_t)(a) * (uint64_t)(b)))
/* the residual of a subframe, into out[order..bs): 0 when it is coded in a way this does not know */
static int fl_residual(fl_t *f, int64_t *out, int bs, int order)
{
  int method = (int)fl_bits(f, 2);
  if (method > 1) return 0;
  int pb = method == 0 ? 4 : 5, esc = method == 0 ? 15 : 31, po = (int)fl_bits(f, 4), i = order;
  for (int p = 0; p < 1 << po; p++) {
    int n = po == 0 ? bs - order : (bs >> po) - (p == 0 ? order : 0);
    int k = (int)fl_bits(f, pb);
    if (n < 0 || i + n > bs) return 0;
    if (k == esc) { int nb = (int)fl_bits(f, 5); for (int j = 0; j < n; j++) out[i++] = fl_sbits(f, nb); continue; }
    for (int j = 0; j < n; j++) {
      uint64_t u = ((uint64_t)fl_unary(f) << k) + (k ? fl_bits(f, k) : 0u);
      if (f->cut) return 0;
      out[i++] = (u & 1u) ? -(int64_t)((u + 1u) >> 1) : (int64_t)(u >> 1);
    }
  }
  return 1;
}
static int fl_subframe(fl_t *f, int64_t *out, int bs, int size)
{
  if (fl_bits(f, 1)) return 0;
  int type = (int)fl_bits(f, 6), wasted = 0;
  if (fl_bits(f, 1)) { wasted = (int)fl_unary(f) + 1; if (f->cut) return 0; }
  int sb = size - wasted;
  if (sb < 0 || sb > 32 || wasted > 32) return 0;
  if (type == 0) { int64_t v = fl_sbits(f, sb); for (int i = 0; i < bs; i++) out[i] = v; }
  else if (type == 1) { for (int i = 0; i < bs; i++) out[i] = fl_sbits(f, sb); }
  else if (type >= 8 && type <= 12) {
    int order = type - 8;
    if (order > bs) return 0;
    for (int i = 0; i < order; i++) out[i] = fl_sbits(f, sb);
    if (!fl_residual(f, out, bs, order)) return 0;
    for (int i = order; i < bs; i++) {
      int64_t a = i >= 1 ? out[i - 1] : 0, c = i >= 2 ? out[i - 2] : 0, d = i >= 3 ? out[i - 3] : 0, e = i >= 4 ? out[i - 4] : 0;
      out[i] = WADD(out[i], order == 0 ? 0 : order == 1 ? a : order == 2 ? WSUB(WMUL(2, a), c) : order == 3 ? WADD(WSUB(WMUL(3, a), WMUL(3, c)), d)
                             : WSUB(WADD(WSUB(WMUL(4, a), WMUL(6, c)), WMUL(4, d)), e));
    }
  } else if (type >= 32) {
    int order = type - 31; int64_t q[32];
    if (order > bs) return 0;
    for (int i = 0; i < order; i++) out[i] = fl_sbits(f, sb);
    int prec = (int)fl_bits(f, 4) + 1;
    if (prec == 16) return 0;
    int shift = (int)fl_sbits(f, 5);
    for (int j = 0; j < order; j++) q[j] = fl_sbits(f, prec);
    if (!fl_residual(f, out, bs, order)) return 0;
    for (int i = order; i < bs; i++) {
      int64_t s = 0;
      for (int j = 0; j < order; j++) s = WADD(s, WMUL(q[j], out[i - 1 - j]));
      out[i] = WADD(out[i], shift >= 0 ? s >> shift : (int64_t)((uint64_t)s << -shift));   /* (>> of a negative number rounds down here, as the page's floor) */
    }
  } else return 0;
  if (wasted) for (int i = 0; i < bs; i++) out[i] = (int64_t)((uint64_t)out[i] << wasted);
  return 1;
}
static int flac_decode(const uint8_t *b, size_t n, glow_audio *a, const char **why)
{
  static const uint8_t SS[8] = { 0, 8, 12, 0, 16, 20, 24, 0 };
  uint8_t crc8[256]; uint16_t crc16[256];
  for (int k = 0; k < 256; k++) {
    uint32_t c = (uint32_t)k, d = (uint32_t)k << 8;
    for (int j = 0; j < 8; j++) { c = c & 0x80u ? ((c << 1) ^ 0x07u) & 0xffu : (c << 1) & 0xffu; d = d & 0x8000u ? ((d << 1) ^ 0x8005u) & 0xffffu : (d << 1) & 0xffffu; }
    crc8[k] = (uint8_t)c; crc16[k] = (uint16_t)d;
  }
  fl_t f = { b, n, 4, 0, 0 };
  /* ---- metadata: STREAMINFO (the others skipped) */
  uint32_t rate = 0, nch = 0, bps = 0; uint64_t total = 0;
  for (int last = 0; !last; ) {
    if (f.pos + 4 > n) return fail(why, "a FLAC file cut short");
    last = (b[f.pos] & 0x80) != 0;
    uint32_t type = b[f.pos] & 0x7fu, len = (uint32_t)b[f.pos + 1] << 16 | (uint32_t)b[f.pos + 2] << 8 | b[f.pos + 3];
    f.pos += 4;
    if (type == 0 && f.pos + 18 <= n) {
      const uint8_t *p = b + f.pos;
      rate = (uint32_t)p[10] << 12 | (uint32_t)p[11] << 4 | (uint32_t)p[12] >> 4;
      nch = ((p[12] >> 1) & 7u) + 1u;
      bps = (((p[12] & 1u) << 4) | (uint32_t)(p[13] >> 4)) + 1u;
      total = (uint64_t)(p[13] & 15u) << 32 | be32(p + 14);
    }
    f.pos += len;
  }
  if (!rate || bps > 24) return fail(why, bps > 24 ? "a FLAC of more than 24 bits" : "a FLAC without its STREAMINFO");
  /* ---- frames */
  const uint32_t keep = nch > 2 ? 2 : nch;
  /* (room for what it says it holds, as long as the file is of a size to hold it: a damaged header may say anything,
     and what is past that room is made as it comes) */
  uint64_t at = 0, cap = total, room = total < 4 * (uint64_t)n + 65536 ? total : 4 * (uint64_t)n + 65536;
  int64_t *work = (int64_t *)malloc((size_t)nch * 65536 * sizeof(int64_t));
  if (!work || !audio_room(a, rate, nch, room)) { free(work); return fail(why, "no memory"); }
  const double scale = 1.0 / (double)((int64_t)1 << (bps - 1));
  while (f.pos + 2 <= n) {
    if (b[f.pos] != 0xff || (b[f.pos + 1] & 0xfe) != 0xf8) { f.pos++; continue; }   /* (to the next frame's sync) */
    const size_t start = f.pos;
    int good = 0, bs = 0;
    uint32_t fch = 0, ch_code = 0;
    do {
      f.pos += 2; f.bit = 0; f.cut = 0;
      uint32_t bs_code = fl_at(&f, f.pos) >> 4, sr_code = fl_at(&f, f.pos) & 15u; f.pos++;
      ch_code = fl_at(&f, f.pos) >> 4; uint32_t ss_code = (fl_at(&f, f.pos) >> 1) & 7u; f.pos++;
      uint32_t x = fl_at(&f, f.pos++);
      if (x >= 0x80u) { int k = x >= 0xfeu ? 6 : x >= 0xfcu ? 5 : x >= 0xf8u ? 4 : x >= 0xf0u ? 3 : x >= 0xe0u ? 2 : x >= 0xc0u ? 1 : -1; if (k < 0) break; f.pos += (size_t)k; }
      if (bs_code == 1) bs = 192;
      else if (bs_code >= 2 && bs_code <= 5) bs = 576 << (bs_code - 2);
      else if (bs_code == 6) bs = (int)fl_at(&f, f.pos++) + 1;
      else if (bs_code == 7) { bs = (int)((fl_at(&f, f.pos) << 8) | fl_at(&f, f.pos + 1)) + 1; f.pos += 2; }
      else if (bs_code >= 8) bs = 256 << (bs_code - 8);
      else break;
      if (sr_code == 12) f.pos += 1; else if (sr_code == 13 || sr_code == 14) f.pos += 2; else if (sr_code == 15) break;
      uint32_t c8 = 0;
      for (size_t i = start; i < f.pos; i++) c8 = crc8[c8 ^ fl_at(&f, i)];
      if (c8 != fl_at(&f, f.pos)) break;              /* (the header's CRC-8: not a frame) */
      f.pos += 1;
      uint32_t fb = ss_code == 0 ? bps : SS[ss_code];
      fch = ch_code < 8 ? ch_code + 1 : ch_code <= 10 ? 2 : 0;
      if (!fb || !fch || fch > nch || bs > 65536) break;
      int ok = 1;
      for (uint32_t c = 0; c < fch && ok; c++) {
        int side = (ch_code == 8 && c == 1) || (ch_code == 9 && c == 0) || (ch_code == 10 && c == 1);
        ok = fl_subframe(&f, work + (size_t)c * 65536, bs, (int)fb + side);
      }
      if (!ok || f.cut) break;
      int64_t *L = work, *R = work + 65536;
      if (ch_code == 8) for (int i = 0; i < bs; i++) R[i] = WSUB(L[i], R[i]);
      else if (ch_code == 9) for (int i = 0; i < bs; i++) L[i] = WADD(L[i], R[i]);
      else if (ch_code == 10) for (int i = 0; i < bs; i++) { int64_t s = R[i], m = WADD(WMUL(L[i], 2), s & 1); L[i] = WADD(m, s) >> 1; R[i] = WSUB(m, s) >> 1; }
      if (f.bit) { f.bit = 0; f.pos++; }
      uint32_t c16 = 0;
      for (size_t i = start; i < f.pos; i++) c16 = ((c16 << 8) & 0xffffu) ^ crc16[(c16 >> 8) ^ fl_at(&f, i)];
      if (f.pos + 2 > n || c16 != ((fl_at(&f, f.pos) << 8) | fl_at(&f, f.pos + 1))) break;   /* (the frame's CRC-16) */
      f.pos += 2;
      good = 1;
    } while (0);
    if (!good) { f.pos = start + 1; f.bit = 0; continue; }   /* not a frame after all, or a damaged one: on to the next */
    if (cap && at + (uint64_t)bs > cap) bs = (int)(cap - at);   /* (a last frame past the stated length) */
    if (at + (uint64_t)bs > room) {                   /* (the length was not stated: more room as it comes) */
      uint64_t more = room ? room * 2 : 1u << 16;
      while (more < at + (uint64_t)bs) more *= 2;
      float *nx = (float *)realloc(a->x, (size_t)more * keep * sizeof(float));
      if (!nx) { free(work); glow_audio_free(a); return fail(why, "no memory"); }
      a->x = nx; room = more;
    }
    for (uint32_t c = 0; c < keep; c++) {
      const int64_t *w = work + (size_t)(c < fch ? c : fch - 1) * 65536;
      for (int i = 0; i < bs; i++) a->x[(at + (uint64_t)i) * keep + c] = (float)((double)w[i] * scale);
    }
    at += (uint64_t)bs;
    if (cap && at >= cap) break;
  }
  free(work);
  a->frames = at;
  return 1;
}

/* ---- WAV and AIFF: whole numbers of 8 to 32 bits, or floats, each over its full scale ----------------------- */
enum { K_U8, K_LE, K_BE, K_F32LE, K_F64LE, K_F32BE, K_F64BE };
static int pcm_decode(const uint8_t *d, size_t bytes, int kind, uint32_t width, uint32_t bits, uint32_t ch, uint32_t rate, uint64_t frames, glow_audio *a, const char **why)
{
  if (!ch || !width || width > 8 || rate < 1) return fail(why, "a sound file whose header makes no sense");
  if (frames > bytes / ((uint64_t)width * ch)) frames = bytes / ((uint64_t)width * ch);   /* (a header that says more than the file holds) */
  if (!audio_room(a, rate, ch, frames)) return fail(why, "no memory");
  const uint32_t keep = a->ch;
  const int whole = kind == K_LE || kind == K_BE;
  if (whole && (bits < 1 || bits > 8 * width || bits > 32)) return fail(why, "a sound file whose header makes no sense");
  const double full = whole ? (double)((uint64_t)1 << (bits - 1)) : 128.0;
  for (uint64_t i = 0; i < frames; i++)
    for (uint32_t c = 0; c < keep; c++) {
      const uint8_t *p = d + (i * ch + c) * width;
      double v;
      switch (kind) {
      case K_U8: v = ((double)p[0] - 128.0) / full; break;
      case K_F32LE: case K_F32BE: { uint32_t u = kind == K_F32LE ? le32(p) : be32(p); float x; memcpy(&x, &u, 4); v = (double)x; break; }
      case K_F64LE: case K_F64BE: { uint64_t u = kind == K_F64LE ? (uint64_t)le32(p) | (uint64_t)le32(p + 4) << 32 : (uint64_t)be32(p) << 32 | be32(p + 4); memcpy(&v, &u, 8); break; }
      default: {                                      /* a whole number, its sign in its top bit; bits kept: the top ones */
        int64_t s = 0;
        if (kind == K_LE) for (uint32_t k = width; k-- > 0; ) s = s << 8 | p[k]; else for (uint32_t k = 0; k < width; k++) s = s << 8 | p[k];
        s = (int64_t)((uint64_t)s << (64 - 8 * width)) >> (64 - bits);
        v = (double)s / full; break; }
      }
      a->x[i * keep + c] = (float)v;
    }
  return 1;
}
static int wav_decode(const uint8_t *b, size_t n, glow_audio *a, const char **why)
{
  uint32_t fmt = 0, ch = 0, rate = 0, align = 0, bits = 0, valid = 0; int have = 0;
  for (size_t o = 12; o + 8 <= n; ) {
    uint32_t len = le32(b + o + 4);
    if (tag(b, n, o, "fmt ") && o + 24 <= n) {
      have = 1; fmt = le16(b + o + 8); ch = le16(b + o + 10); rate = le32(b + o + 12); align = le16(b + o + 20); bits = le16(b + o + 22); valid = bits;
      if (fmt == 0xFFFEu && len >= 40 && o + 48 <= n) { valid = le16(b + o + 26); fmt = le16(b + o + 32); }   /* WAVE_FORMAT_EXTENSIBLE */
    }
    if (tag(b, n, o, "data")) {
      if (!have || !ch || !align || align % ch) return fail(why, "a WAV without its format");
      uint32_t width = align / ch;
      size_t bytes = n - (o + 8) < len ? n - (o + 8) : len;
      if (fmt == 1 && width >= 1 && width <= 4) {
        if (!valid || valid > 8 * width) valid = 8 * width;
        return pcm_decode(b + o + 8, bytes, width == 1 ? K_U8 : K_LE, width, width == 1 ? 8 : valid, ch, rate, bytes / align, a, why);
      }
      if (fmt == 3 && (width == 4 || width == 8)) return pcm_decode(b + o + 8, bytes, width == 4 ? K_F32LE : K_F64LE, width, 0, ch, rate, bytes / align, a, why);
      return fail(why, "a WAV that is packed in a way this reader does not know");
    }
    o += 8 + (size_t)len + (len & 1u);
  }
  return fail(why, "a WAV without its sound");
}
static int aiff_decode(const uint8_t *b, size_t n, glow_audio *a, const char **why)
{
  uint32_t ch = 0, bits = 0, rate = 0; uint64_t frames = 0; int have = 0, kind = K_BE;
  const int aifc = tag(b, n, 8, "AIFC");
  for (size_t o = 12; o + 8 <= n; ) {
    uint32_t len = be32(b + o + 4);
    if (tag(b, n, o, "COMM") && o + 26 <= n) {
      have = 1; ch = be16(b + o + 8); frames = be32(b + o + 10); bits = be16(b + o + 14); rate = rate80(b + o + 16);
      if (aifc && o + 30 <= n) {
        if (tag(b, n, o + 26, "NONE") || tag(b, n, o + 26, "twos")) kind = K_BE;
        else if (tag(b, n, o + 26, "sowt")) kind = K_LE;
        else if (tag(b, n, o + 26, "fl32") || tag(b, n, o + 26, "FL32")) kind = K_F32BE;
        else if (tag(b, n, o + 26, "fl64") || tag(b, n, o + 26, "FL64")) kind = K_F64BE;
        else return fail(why, "an AIFF that is packed in a way this reader does not know");
      }
    }
    if (tag(b, n, o, "SSND") && o + 16 <= n) {
      if (!have || !ch || !bits || bits > 32) return fail(why, "an AIFF without its format");
      uint32_t width = kind == K_F32BE ? 4 : kind == K_F64BE ? 8 : (bits + 7) / 8, skip = be32(b + o + 8);
      size_t d0 = o + 16 + (size_t)skip;
      if (d0 > n) return fail(why, "an AIFF cut short");
      size_t bytes = n - d0;
      if (len >= 8 + skip && (size_t)(len - 8 - skip) < bytes) bytes = len - 8 - skip;
      return pcm_decode(b + d0, bytes, kind, width, bits, ch, rate, frames, a, why);
    }
    o += 8 + (size_t)len + (len & 1u);
  }
  return fail(why, "an AIFF without its sound");
}

int glow_audio_decode(const uint8_t *b, size_t n, glow_audio *out, const char **why)
{
  memset(out, 0, sizeof *out);
  if (why) *why = 0;
  if (n >= 4 && tag(b, n, 0, "fLaC")) return flac_decode(b, n, out, why);
  if (n >= 12 && tag(b, n, 0, "RIFF") && tag(b, n, 8, "WAVE")) return wav_decode(b, n, out, why);
  if (n >= 12 && tag(b, n, 0, "FORM") && (tag(b, n, 8, "AIFF") || tag(b, n, 8, "AIFC"))) return aiff_decode(b, n, out, why);
  return fail(why, "a sound file this reader does not know");
}

/* ---- loudness (library.js momentaryMax: ITU-R BS.1770's K weighting, the loudest 400 ms) ---------------------
   A page keeps the samples and each stage's output as 32-bit floats and sums in doubles: so does this. */
static void biquad(const float *x, float *y, size_t n, double b0, double b1, double b2, double a1, double a2)
{
  double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
  for (size_t i = 0; i < n; i++) {
    const double in = (double)x[i], v = b0 * in + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
    x2 = x1; x1 = in; y2 = y1; y1 = v; y[i] = (float)v;
  }
}
double glow_loudness(const int16_t *d, uint32_t frames, uint32_t ch, uint32_t rate)
{
  const double fs = (double)rate, PI = 3.141592653589793;
  uint64_t n64 = (uint64_t)rate * 4u; size_t n = frames < n64 ? frames : (size_t)n64;
  float *x = (float *)malloc((n ? n : 1) * sizeof(float)), *y = (float *)malloc((n ? n : 1) * sizeof(float));
  double best = -200.0;
  if (!x || !y || !ch) { free(x); free(y); return best; }
  for (size_t i = 0; i < n; i++) { double v = 0; for (uint32_t c = 0; c < ch; c++) v += (double)d[i * ch + c]; x[i] = (float)(v / ((double)ch * 32768.0)); }
  double K = tan(PI * 1681.974450955533 / fs);
  const double Vh = pow(10.0, 3.999843853973347 / 20.0), Vb = pow(Vh, 0.4996667741545416), Q1 = 0.7071752369554196, a0 = 1.0 + K / Q1 + K * K;
  biquad(x, y, n, (Vh + Vb * K / Q1 + K * K) / a0, 2.0 * (K * K - Vh) / a0, (Vh - Vb * K / Q1 + K * K) / a0, 2.0 * (K * K - 1.0) / a0, (1.0 - K / Q1 + K * K) / a0);
  K = tan(PI * 38.13547087602444 / fs);
  const double Q2 = 0.5003270373238773, c0 = 1.0 + K / Q2 + K * K;
  biquad(y, x, n, 1.0 / c0, -2.0 / c0, 1.0 / c0, 2.0 * (K * K - 1.0) / c0, (1.0 - K / Q2 + K * K) / c0);
  const size_t w = (size_t)floor(0.4 * fs + 0.5), hop = (size_t)floor(0.1 * fs + 0.5);
  if (!w || !hop) { free(x); free(y); return best; }   /* (a rate that is none) */
  for (size_t o = 0; o == 0 || o + w <= n; o += hop) {
    double e = 0; const size_t k = w < n - o ? w : n - o;
    for (size_t i = 0; i < k; i++) e += (double)x[o + i] * (double)x[o + i];
    const double l = -0.691 + 10.0 * log10(e / (double)w + 1e-20);
    if (l > best) best = l;
    if (o + w >= n) break;
  }
  free(x); free(y);
  return best;
}
