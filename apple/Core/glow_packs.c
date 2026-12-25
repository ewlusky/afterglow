/* GlowCore – what a zip of sounds holds, and a sound of it made ready for the engine (include/glow_packs.h).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * ipad/core/packs.js (scanZip, slotPlan) and library.js (prepare) in plain C11, answer for answer: test/packtest.c
 * compares every number here with what those give for the same made-up zips (test/packgold.mjs). So the JavaScript's
 * ways are kept where they show: a zone's numbers are doubles, an opcode's value is read as Number() reads a string,
 * Math.min and Math.max let a NaN through, and a text is searched as the page's regular expressions search it (each
 * is quoted beside its port). Letters are folded as ASCII only, where a page folds all of Unicode: the one difference,
 * and it shows only where names differ in the case of letters outside ASCII.
 *
 * The NOISE layout facts are those of tools/bank/agbank.mjs (the FM-1's bank tool), which was checked on real packs.
 *
 * Beyond the pages: a preset with no samples at all is read as a synth voice (glow_preset.c), where a page leaves it
 * out as "a synth sound (no samples)". Nothing a page answers changes by it: such a sound is named after the sampled
 * ones are, and test/packtest.c prints it as the page's own line. */
#include "include/glow_packs.h"
#include "glow_preset.h"
#include <math.h>
#include <setjmp.h>
#include <stdlib.h>
#include <string.h>

/* ---- texts -------------------------------------------------------------------------------------------------------- */
typedef struct { const char *p; size_t n; } str;
#define LIT(s) ((str){ (s), sizeof(s) - 1 })
#define NPOS ((size_t)-1)

static int is_digit(int c) { return c >= '0' && c <= '9'; }
static int is_word(int c) { return is_digit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }   /* \w */
static int low(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static str cstr(const char *s) { return (str){ s, strlen(s) }; }

static size_t ws_at(const char *p, size_t n)       /* the bytes of a space at p as JavaScript's \s knows them, 0: none */
{
  const unsigned char *u = (const unsigned char *)p;
  if (!n) return 0;
  if (u[0] == ' ' || (u[0] >= 9 && u[0] <= 13)) return 1;
  if (n >= 2 && u[0] == 0xC2 && u[1] == 0xA0) return 2;
  if (n >= 3) {
    if (u[0] == 0xE1 && u[1] == 0x9A && u[2] == 0x80) return 3;
    if (u[0] == 0xE2 && u[1] == 0x80 && ((u[2] >= 0x80 && u[2] <= 0x8A) || u[2] == 0xA8 || u[2] == 0xA9 || u[2] == 0xAF)) return 3;
    if (u[0] == 0xE2 && u[1] == 0x81 && u[2] == 0x9F) return 3;
    if (u[0] == 0xE3 && u[1] == 0x80 && u[2] == 0x80) return 3;
    if (u[0] == 0xEF && u[1] == 0xBB && u[2] == 0xBF) return 3;
  }
  return 0;
}
static size_t ws_before(const char *p, size_t n)   /* the bytes of a space that ends at p + n */
{
  for (size_t k = 1; k <= 3 && k <= n; k++) if (ws_at(p + n - k, k) == k) return k;
  return 0;
}
static str trim(str s)
{
  size_t k;
  while ((k = ws_at(s.p, s.n)) != 0) { s.p += k; s.n -= k; }
  while ((k = ws_before(s.p, s.n)) != 0) s.n -= k;
  return s;
}
static int eq(str a, str b) { return a.n == b.n && (!a.n || !memcmp(a.p, b.p, a.n)); }
static int eqi(str a, str b)
{
  if (a.n != b.n) return 0;
  for (size_t i = 0; i < a.n; i++) if (low((unsigned char)a.p[i]) != low((unsigned char)b.p[i])) return 0;
  return 1;
}
static str sub(str s, size_t from, size_t to) { return (str){ s.p + from, to - from }; }
static int starts(str s, str pre) { return s.n >= pre.n && eq(sub(s, 0, pre.n), pre); }
static int startsi(str s, str pre) { return s.n >= pre.n && eqi(sub(s, 0, pre.n), pre); }
static int endsi(str s, str post) { return s.n >= post.n && eqi(sub(s, s.n - post.n, s.n), post); }
static size_t find(str h, str nd, size_t from)     /* where nd lies in h, from `from` on */
{
  if (!nd.n) return from <= h.n ? from : NPOS;
  while (from <= h.n && h.n - from >= nd.n) {
    const char *q = (const char *)memchr(h.p + from, nd.p[0], h.n - from - nd.n + 1);
    if (!q) return NPOS;
    if (!memcmp(q, nd.p, nd.n)) return (size_t)(q - h.p);
    from = (size_t)(q - h.p) + 1;
  }
  return NPOS;
}
static size_t findi(str h, str nd, size_t from)    /* the same, letter case aside */
{
  for (; from <= h.n && h.n - from >= nd.n; from++) if (eqi(sub(h, from, from + nd.n), nd)) return from;
  return NPOS;
}
static size_t rchr(str s, int c) { for (size_t i = s.n; i > 0; i--) if (s.p[i - 1] == c) return i - 1; return NPOS; }
static str dir_of(str p) { size_t i = rchr(p, '/'); return i == NPOS ? (str){ p.p, 0 } : sub(p, 0, i + 1); }
static str base_of(str p) { size_t i = rchr(p, '/'); return i == NPOS ? p : sub(p, i + 1, p.n); }

/* ---- numbers as JavaScript has them ------------------------------------------------------------------------------- */
static double jmin(double a, double b) { return a != a || b != b ? NAN : a < b ? a : b; }   /* Math.min, Math.max */
static double jmax(double a, double b) { return a != a || b != b ? NAN : a > b ? a : b; }
static double jround(double x) { double r = floor(x); return x - r >= 0.5 ? r + 1 : r; }    /* Math.round */
static int truthy(double x) { return x == x && x != 0; }
static int32_t to_int32(double x)                  /* x | 0 */
{
  if (!isfinite(x)) return 0;
  double m = fmod(trunc(x), 4294967296.0);
  if (m < 0) m += 4294967296.0;
  return (int32_t)(uint32_t)m;
}
static int32_t clampi(double v, int32_t a, int32_t b) { int32_t i = to_int32(v); return i < a ? a : i > b ? b : i; }

/* Number(text): what a page makes of an opcode's value. Blank is 0; anything that is not a number through and
   through is NaN. Up to 15 digits and a small exponent are worked out here, exactly; the rare longer one by strtod. */
static double js_number(str s)
{
  s = trim(s);
  if (!s.n) return 0;
  const char *p = s.p, *e = p + s.n;
  if (s.n > 2 && p[0] == '0' && (low(p[1]) == 'x' || low(p[1]) == 'o' || low(p[1]) == 'b')) {
    int base = low(p[1]) == 'x' ? 16 : low(p[1]) == 'o' ? 8 : 2;
    double v = 0;
    for (p += 2; p < e; p++) {
      int c = low((unsigned char)*p), d = is_digit(c) ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : 99;
      if (d >= base) return NAN;
      v = v * base + d;
    }
    return v;
  }
  int neg = *p == '-';
  if (*p == '+' || *p == '-') p++;
  if (e - p == 8 && !memcmp(p, "Infinity", 8)) return neg ? -INFINITY : INFINITY;
  uint64_t m = 0; int sig = 0, exp10 = 0, any = 0, big = 0;
  for (; p < e && is_digit(*p); p++) { any = 1; if (sig || *p != '0') { if (sig < 18) { m = m * 10 + (uint64_t)(*p - '0'); sig++; } else big = 1; } }
  if (p < e && *p == '.') {
    for (p++; p < e && is_digit(*p); p++) { any = 1; if (sig || *p != '0') { if (sig < 18) { m = m * 10 + (uint64_t)(*p - '0'); sig++; } else big = 1; } if (!big) exp10--; }
  }
  if (!any) return NAN;
  if (p < e && low(*p) == 'e') {
    int en = 0, ev = 0, ed = 0;
    p++;
    if (p < e && (*p == '+' || *p == '-')) { en = *p == '-'; p++; }
    for (; p < e && is_digit(*p); p++) { ed = 1; if (ev < 100000) ev = ev * 10 + (*p - '0'); }
    if (!ed) return NAN;
    exp10 += en ? -ev : ev;
  }
  if (p != e) return NAN;
  double v;
  if (!big && sig <= 15 && exp10 >= -22 && exp10 <= 22) {
    static const double P10[23] = { 1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11, 1e12, 1e13, 1e14, 1e15, 1e16, 1e17,
      1e18, 1e19, 1e20, 1e21, 1e22 };
    v = exp10 < 0 ? (double)m / P10[-exp10] : (double)m * P10[exp10];
    return neg ? -v : v;
  }
  char small[64], *buf = s.n < sizeof small ? small : (char *)malloc(s.n + 1);
  if (!buf) return NAN;
  memcpy(buf, s.p, s.n); buf[s.n] = 0;
  v = strtod(buf, 0);
  if (buf != small) free(buf);
  return v;
}
static double js_parseint(str s)                   /* parseInt(text, 10) */
{
  size_t k, i = 0; int neg = 0, any = 0; double v = 0;
  while ((k = ws_at(s.p, s.n)) != 0) { s.p += k; s.n -= k; }
  if (i < s.n && (s.p[i] == '+' || s.p[i] == '-')) neg = s.p[i++] == '-';
  for (; i < s.n && is_digit(s.p[i]); i++) { v = v * 10 + (s.p[i] - '0'); any = 1; }
  return !any ? NAN : neg ? -v : v;
}

/* ---- memory: everything a scan makes, freed at once; out of it, the scan gives up through `out` ------------------- */
typedef union blk { union blk *next; max_align_t a; } blk;
typedef struct held { struct held *next; void *p; } held;
typedef struct { blk *blocks; held *holds; char *at; size_t left; jmp_buf *out; } arena;

static void *get(arena *a, size_t n)
{
  if (n > (size_t)-1 - 65536u) longjmp(*a->out, 1);
  n = (n + 15u) & ~(size_t)15u;
  if (n > a->left) {
    size_t sz = n > 65536u ? n : 65536u;
    blk *b = (blk *)malloc(sizeof *b + sz);
    if (!b) longjmp(*a->out, 1);
    b->next = a->blocks; a->blocks = b; a->at = (char *)(b + 1); a->left = sz;
  }
  void *p = a->at;
  a->at += n; a->left -= n;
  return p;
}
static void drop(arena *a)
{
  for (held *h = a->holds; h; h = h->next) free(h->p);
  for (blk *b = a->blocks, *nx; b; b = nx) { nx = b->next; free(b); }
  a->blocks = 0; a->holds = 0; a->at = 0; a->left = 0;
}
static void *grow(arena *a, void *v, int n, int *cap, size_t each)
{
  if (n < *cap) return v;
  int nc = *cap ? *cap * 2 : 8;
  void *nv = get(a, (size_t)nc * each);
  if (n) memcpy(nv, v, (size_t)n * each);
  *cap = nc;
  return nv;
}
#define PUSH(a, v, n, cap) ((v) = grow((a), (v), (n), &(cap), sizeof *(v)), &(v)[(n)++])
static char *dup_s(arena *a, str s)
{
  char *o = (char *)get(a, s.n + 1);
  if (s.n) memcpy(o, s.p, s.n);
  o[s.n] = 0;
  return o;
}
static str join(arena *a, str x, str y, str z)
{
  char *o = (char *)get(a, x.n + y.n + z.n + 1);
  if (x.n) memcpy(o, x.p, x.n);
  if (y.n) memcpy(o + x.n, y.p, y.n);
  if (z.n) memcpy(o + x.n + y.n, z.p, z.n);
  o[x.n + y.n + z.n] = 0;
  return (str){ o, x.n + y.n + z.n };
}

typedef struct { char id[32]; int f; } idrow;            /* an id and the entry it stands for */
typedef struct { idrow *v; int n, cap; } idlist;
struct glow_scan {
  arena keep, pack, one;                /* what is handed out; a pack's texts while it is read; one sound's */
  idlist needs; const char **need; int nneed, cneed;   /* and what its presets need of another zip's (glowneeds.txt): its name */
  glow_module *mods; int nmods, cmods;  /* its effects, curves and modulators (glowmodules.txt) */
  idlist sets, tables;                  /* what the zip lists by ids: its sample sets' .sfz (glowsets.txt), its wavetables (glowtables.txt) */
  jmp_buf out;
  const glow_zip *z;
  const char *why;
  glow_ppack *packs; int npacks, cpacks;
};
static void give_up(glow_scan *sc, const char *why) { sc->why = why; longjmp(sc->out, 2); }

/* an entry as text (UTF-8, a byte order mark left out), kept as long as the arena */
static str text_of(glow_scan *sc, arena *a, int entry)
{
  held *h = (held *)get(a, sizeof *h);
  h->p = 0; h->next = a->holds; a->holds = h;
  size_t n = 0; const char *why = 0;
  const uint8_t *b = glow_zip_bytes(sc->z, entry, &n, &h->p, &why);
  if (!b) give_up(sc, why ? why : "an entry that does not unpack");
  if (n >= 3 && b[0] == 0xEF && b[1] == 0xBB && b[2] == 0xBF) { b += 3; n -= 3; }
  return (str){ (const char *)b, n };
}
static int has(glow_scan *sc, str path)            /* an entry by its name, letter case aside: or -1 */
{
  if (!path.n || memchr(path.p, 0, path.n)) return -1;
  return glow_zip_find(sc->z, path.p);               /* (every path here ends in a 0: norm_path) */
}
static str name_of(glow_scan *sc, int entry) { return cstr(glow_zip_name(sc->z, entry)); }

static str norm_path(arena *a, str p)              /* a/b/../c -> a/c, \ as / */
{
  char *o = (char *)get(a, p.n + 1);
  size_t on = 0, i = 0;
  while (i <= p.n) {
    size_t j = i;
    while (j < p.n && p.p[j] != '/' && p.p[j] != '\\') j++;
    str seg = sub(p, i, j);
    if (eq(seg, LIT(".."))) { while (on > 0 && o[on - 1] != '/') on--; if (on > 0) on--; }
    else if (seg.n && !eq(seg, LIT("."))) { if (on) o[on++] = '/'; memcpy(o + on, seg.p, seg.n); on += seg.n; }
    i = j + 1;
  }
  o[on] = 0;
  return (str){ o, on };
}

/* ---- XML, as far as the packs need it ------------------------------------------------------------------------------ */
static str unxml(arena *a, str s)                  /* &quot; &apos; &lt; &gt; &amp; */
{
  static const struct { const char *e; char c; } E[5] = { { "&quot;", '"' }, { "&apos;", '\'' }, { "&lt;", '<' }, { "&gt;", '>' }, { "&amp;", '&' } };
  if (!memchr(s.p, '&', s.n)) return s;
  char *o = (char *)get(a, s.n + 1);
  size_t on = 0;
  for (size_t i = 0; i < s.n;) {
    int k = 5;
    if (s.p[i] == '&') for (k = 0; k < 5; k++) if (starts(sub(s, i, s.n), cstr(E[k].e))) break;
    if (k < 5) { o[on++] = E[k].c; i += strlen(E[k].e); } else o[on++] = s.p[i++];
  }
  o[on] = 0;
  return (str){ o, on };
}
/* new RegExp(`\\b${name}="([^"]*)"`): an attribute's value, or nothing */
static str xmlattr(arena *a, str s, const char *name)
{
  str nm = cstr(name);
  for (size_t at = 0; (at = find(s, nm, at)) != NPOS; at++) {
    size_t v = at + nm.n;
    if ((at > 0 && is_word((unsigned char)s.p[at - 1])) || s.n - v < 2 || s.p[v] != '=' || s.p[v + 1] != '"') continue;
    const char *q = (const char *)memchr(s.p + v + 2, '"', s.n - v - 2);
    return q ? unxml(a, sub(s, v + 2, (size_t)(q - s.p))) : (str){ s.p, 0 };
  }
  return (str){ s.p, 0 };
}
static str element(str text, str open)             /* /<Open[^>]*>/: the first such tag, or nothing */
{
  size_t at = find(text, open, 0);
  if (at == NPOS) return (str){ text.p, 0 };
  const char *q = (const char *)memchr(text.p + at + open.n, '>', text.n - at - open.n);
  return q ? sub(text, at, (size_t)(q - text.p) + 1) : (str){ text.p, 0 };
}

/* ---- .sfz ---------------------------------------------------------------------------------------------------------- */
static int note_num(str v, int given, double *out)   /* 60, c4, c#4, db4 (sfz: c4 = 60). 0: not a note */
{
  static const int NOTE[7] = { 9, 11, 0, 2, 4, 5, 7 };   /* a b c d e f g */
  if (!given) return 0;
  str t = trim(v);
  size_t i = t.n && t.p[0] == '-' ? 1 : 0, j = i;
  while (j < t.n && is_digit(t.p[j])) j++;
  if (j > i && j == t.n) { *out = js_number(t); return 1; }            /* /^-?\d+$/ */
  if (!t.n || low(t.p[0]) < 'a' || low(t.p[0]) > 'g') return 0;         /* /^([a-gA-G])([#b]?)(-?\d+)$/ */
  int acc = t.n > 1 && t.p[1] == '#' ? 1 : t.n > 1 && t.p[1] == 'b' ? -1 : 0;
  str oct = sub(t, acc ? 2 : 1, t.n);
  i = oct.n && oct.p[0] == '-' ? 1 : 0; j = i;
  while (j < oct.n && is_digit(oct.p[j])) j++;
  if (j == i || j != oct.n) return 0;
  *out = NOTE[low(t.p[0]) - 'a'] + acc + 12 * (js_number(oct) + 1);
  return 1;
}
enum { K_SAMPLE, K_KEY, K_LOKEY, K_HIKEY, K_CENTER, K_TRANSPOSE, K_LOOP_MODE, K_LOOPMODE, K_LOOP_START, K_LOOPSTART, K_LOOP_END,
  K_LOOPEND, K_LOVEL, K_HIVEL, K_VOLUME, K_TUNE, K_OFFSET, K_END, K_RELEASE, K_SEQ, K_SEQ_OF, K_PAN, NK };
static const char *const OPCODE[NK] = { "sample", "key", "lokey", "hikey", "pitch_keycenter", "transpose", "loop_mode", "loopmode",
  "loop_start", "loopstart", "loop_end", "loopend", "lovel", "hivel", "volume", "tune", "offset", "end", "ampeg_release",
  "seq_position", "seq_length", "pan" };
typedef struct { str v[NK]; uint32_t given; } ops;   /* the opcodes this reader asks for, as a header or a region gives them */
typedef struct {
  str sample;                           /* the entry's path */
  double lokey, hikey, root, lovel, hivel, volume, tune, offset, end, ls, le, release;
  double seq, seq_of, pan;              /* its place in a round of samples that take turns, and how many they are */
  int has_end, has_loop, has_release;
} region;

static int given(const ops *o, int k) { return (o->given >> k) & 1u; }
static int filled(const ops *o, int k) { return given(o, k) && o->v[k].n; }
/* -> regions (ls, le: the loop in frames, le past its last frame) */
static region *parse_sfz(arena *a, str text, str dir, int *count)
{
  /* comments out, as the page takes them out: first every // to its line's end, then every slash-star to the next
     star-slash, a space for each */
  char *c1 = (char *)get(a, text.n + 1), *c2 = (char *)get(a, text.n + 1);
  size_t n1 = 0, n2 = 0;
  for (size_t i = 0; i < text.n;) {
    if (text.p[i] == '/' && i + 1 < text.n && text.p[i + 1] == '/') { while (i < text.n && text.p[i] != '\n') i++; c1[n1++] = ' '; }
    else c1[n1++] = text.p[i++];
  }
  for (size_t i = 0; i < n1;) {
    size_t e = NPOS;
    if (c1[i] == '/' && i + 1 < n1 && c1[i + 1] == '*') e = find((str){ c1, n1 }, LIT("*/"), i + 2);
    if (e != NPOS) { c2[n2++] = ' '; i = e + 2; } else c2[n2++] = c1[i++];
  }
  str t = { c2, n2 };

  ops global, master, group, reg, *all = 0;
  int nall = 0, call = 0, in_region = 0, pend = -3;   /* pend: the opcode whose value is being read (-1 default_path, -2 another, -3 none) */
  enum { S_NONE, S_CONTROL, S_GLOBAL, S_MASTER, S_GROUP, S_REGION, S_OTHER } section = S_NONE;
  str def_path = { t.p, 0 };
  size_t pos = 0;
  memset(&global, 0, sizeof global); memset(&master, 0, sizeof master); memset(&group, 0, sizeof group); memset(&reg, 0, sizeof reg);
  /* /<(\w+)>|([A-Za-z0-9_]+)=/g: a header, or an opcode whose value runs to the next of either */
  for (size_t i = 0;; ) {
    size_t at = NPOS, end = 0; int header = 0;
    while (i < t.n) {
      if (t.p[i] == '<') {
        size_t j = i + 1;
        while (j < t.n && is_word((unsigned char)t.p[j])) j++;
        if (j > i + 1 && j < t.n && t.p[j] == '>') { at = i; end = j + 1; header = 1; break; }
        i++;
      } else if (is_word((unsigned char)t.p[i])) {
        size_t j = i;
        while (j < t.n && is_word((unsigned char)t.p[j])) j++;
        if (j < t.n && t.p[j] == '=') { at = i; end = j + 1; break; }
        i = j;
      } else i++;
    }
    if (pend != -3) {                               /* put(pend, the text up to here) */
      str v = trim(sub(t, pos, at == NPOS ? t.n : at));
      if (section == S_CONTROL) { if (pend == -1) def_path = v; }
      else if (pend >= 0) {
        ops *tgt = section == S_REGION ? &reg : section == S_GROUP ? &group : section == S_MASTER ? &master : section == S_GLOBAL ? &global : 0;
        if (tgt) { tgt->v[pend] = v; tgt->given |= 1u << pend; }
      }
      pend = -3;
    }
    if (at == NPOS || header) {                     /* flush(): a region that names a sample, under its headers */
      if (in_region && filled(&reg, K_SAMPLE)) {
        ops *m = PUSH(a, all, nall, call);
        *m = global;
        for (int k = 0; k < NK; k++) {
          if (given(&master, k)) m->v[k] = master.v[k];
          if (given(&group, k)) m->v[k] = group.v[k];
          if (given(&reg, k)) m->v[k] = reg.v[k];
        }
        m->given = global.given | master.given | group.given | reg.given;
      }
      in_region = 0;
    }
    if (at == NPOS) break;
    if (header) {
      str h = sub(t, at + 1, end - 1);
      if (eqi(h, LIT("region"))) { memset(&reg, 0, sizeof reg); in_region = 1; section = S_REGION; }
      else if (eqi(h, LIT("group"))) { memset(&group, 0, sizeof group); section = S_GROUP; }
      else if (eqi(h, LIT("master"))) { memset(&master, 0, sizeof master); memset(&group, 0, sizeof group); section = S_MASTER; }
      else if (eqi(h, LIT("global"))) { memset(&global, 0, sizeof global); section = S_GLOBAL; }
      else section = eqi(h, LIT("control")) ? S_CONTROL : S_OTHER;
    } else {
      str k = sub(t, at, end - 1);
      pend = eqi(k, LIT("default_path")) ? -1 : -2;
      for (int q = 0; q < NK && pend == -2; q++) if (eqi(k, cstr(OPCODE[q]))) pend = q;
      pos = end;
    }
    i = end;
  }

  region *out = (region *)get(a, (size_t)(nall ? nall : 1) * sizeof *out);
  for (int q = 0; q < nall; q++) {
    const ops *r = &all[q]; region *o = &out[q];
    double key = 0, v = 0;
    int has_key = note_num(r->v[K_KEY], given(r, K_KEY), &key);
    o->lokey = note_num(r->v[K_LOKEY], given(r, K_LOKEY), &v) ? v : has_key ? key : 0;
    o->hikey = note_num(r->v[K_HIKEY], given(r, K_HIKEY), &v) ? v : has_key ? key : 127;
    o->root = (note_num(r->v[K_CENTER], given(r, K_CENTER), &v) ? v : has_key ? key : o->lokey) - (filled(r, K_TRANSPOSE) ? js_number(r->v[K_TRANSPOSE]) : 0);
    str mode = filled(r, K_LOOP_MODE) ? r->v[K_LOOP_MODE] : filled(r, K_LOOPMODE) ? r->v[K_LOOPMODE] : (str){ t.p, 0 };
    int ks = given(r, K_LOOP_START) ? K_LOOP_START : K_LOOPSTART, ke = given(r, K_LOOP_END) ? K_LOOP_END : K_LOOPEND;
    o->has_loop = given(r, ks) && given(r, ke) && !eqi(mode, LIT("no_loop")) && !eqi(mode, LIT("one_shot")) && js_number(r->v[ke]) > js_number(r->v[ks]);
    o->sample = norm_path(a, join(a, dir, def_path, r->v[K_SAMPLE]));
    o->lovel = given(r, K_LOVEL) ? js_number(r->v[K_LOVEL]) : 0;
    o->hivel = given(r, K_HIVEL) ? js_number(r->v[K_HIVEL]) : 127;
    o->volume = filled(r, K_VOLUME) ? js_number(r->v[K_VOLUME]) : 0;
    o->tune = filled(r, K_TUNE) ? js_number(r->v[K_TUNE]) : 0;
    o->offset = filled(r, K_OFFSET) ? js_number(r->v[K_OFFSET]) : 0;
    o->has_end = given(r, K_END); o->end = o->has_end ? js_number(r->v[K_END]) : 0;
    o->ls = o->has_loop ? js_number(r->v[ks]) : 0; o->le = o->has_loop ? js_number(r->v[ke]) + 1 : 0;
    o->has_release = given(r, K_RELEASE); o->release = o->has_release ? js_number(r->v[K_RELEASE]) : 0;
    o->seq = filled(r, K_SEQ) ? js_number(r->v[K_SEQ]) : 1; o->seq_of = filled(r, K_SEQ_OF) ? js_number(r->v[K_SEQ_OF]) : 1;
    o->pan = filled(r, K_PAN) ? js_number(r->v[K_PAN]) : 0;
  }
  *count = nall;
  return out;
}

/* ---- what a sound is called and how it is played ------------------------------------------------------------------- */
/* Does s hold one of pats ("a|b>|<c": < and > stand for a word's edge there, a regular expression's \b)? Letter case aside. */
static int holds(str s, const char *pats)
{
  for (const char *p = pats; *p;) {
    const char *e = strchr(p, '|');
    if (!e) e = p + strlen(p);
    int lead = *p == '<', tail = e > p && e[-1] == '>';
    str nd = { p + lead, (size_t)(e - p) - (size_t)lead - (size_t)tail };
    for (size_t at = 0; (at = findi(s, nd, at)) != NPOS; at++) {
      if (lead && at > 0 && is_word((unsigned char)s.p[at - 1])) continue;
      if (tail && at + nd.n < s.n && is_word((unsigned char)s.p[at + nd.n])) continue;
      return 1;
    }
    p = *e ? e + 1 : e;
  }
  return 0;
}
static int guess_cat(arena *a, str name, str tags)   /* a NOISE preset's first tag says what it is (Bass, Pad, Pluck, ...) */
{
  static const struct { const char *tag; int cat; } FIRST[] = { { "bass", GLOW_CAT_BASS }, { "pad", GLOW_CAT_PAD }, { "strings", GLOW_CAT_PAD },
    { "string", GLOW_CAT_PAD }, { "orchestral", GLOW_CAT_PAD }, { "vocal", GLOW_CAT_PAD }, { "lead", GLOW_CAT_LEAD }, { "brass", GLOW_CAT_LEAD },
    { "woodwind", GLOW_CAT_LEAD }, { "pluck", GLOW_CAT_PLUCK }, { "mallet", GLOW_CAT_PLUCK }, { "bells", GLOW_CAT_PLUCK },
    { "percussion", GLOW_CAT_PLUCK }, { "piano", GLOW_CAT_KEYS }, { "synth keys", GLOW_CAT_KEYS }, { "organ", GLOW_CAT_KEYS }, { "effect", GLOW_CAT_FX } };
  const char *comma = (const char *)memchr(tags.p, ',', tags.n);
  str first = trim(comma ? sub(tags, 0, (size_t)(comma - tags.p)) : tags);
  for (size_t i = 0; i < sizeof FIRST / sizeof *FIRST; i++) if (eqi(first, cstr(FIRST[i].tag))) return FIRST[i].cat;
  str t = join(a, name, LIT(" "), tags);
  if (holds(t, "<bass|<sub>|808")) return GLOW_CAT_BASS;
  if (holds(t, "<pad|choir|string|ambient|atmos|drone|swell|texture")) return GLOW_CAT_PAD;
  if (holds(t, "<lead|solo|sync|saw lead")) return GLOW_CAT_LEAD;
  if (holds(t, "pluck|guitar|harp|kalimba|marimba|mallet|koto|pizz|bell")) return GLOW_CAT_PLUCK;
  if (holds(t, "<fx>|riser|noise|impact|sweep")) return GLOW_CAT_FX;
  return GLOW_CAT_KEYS;
}
/* the ".Strobe2" and ".Cypher2" presets' own habit: two letters say what a sound is ("BA Name") */
static int letters_cat(arena *a, str name)
{
  static const char TWO[][3] = { "BA", "PD", "ST", "TX", "CH", "VO", "LD", "SQ", "BR", "WI", "AR", "PL", "MT", "PS", "DR", "FX", "KB", "OR", "SY" };
  static const uint8_t CAT[] = { GLOW_CAT_BASS, GLOW_CAT_PAD, GLOW_CAT_PAD, GLOW_CAT_PAD, GLOW_CAT_PAD, GLOW_CAT_PAD, GLOW_CAT_LEAD, GLOW_CAT_LEAD, GLOW_CAT_LEAD, GLOW_CAT_LEAD,
    GLOW_CAT_PLUCK, GLOW_CAT_PLUCK, GLOW_CAT_PLUCK, GLOW_CAT_PLUCK, GLOW_CAT_FX, GLOW_CAT_FX, GLOW_CAT_KEYS, GLOW_CAT_KEYS, GLOW_CAT_KEYS };
  if (name.n > 3 && name.p[2] == ' ') for (size_t i = 0; i < sizeof CAT; i++) if (!memcmp(name.p, TWO[i], 2)) return CAT[i];
  return guess_cat(a, name, LIT(""));
}
/* text.toUpperCase(), a byte for each of JavaScript's letters: A-Z, 0-9 and the rest of ASCII as they are, any other
   letter 0x7F (which no name keeps). The few that a page turns into ASCII are turned here too. */
static size_t upper_units(str s, char *o, size_t cap)
{
  size_t on = 0;
  for (size_t i = 0; i < s.n && on < cap;) {
    unsigned char c = (unsigned char)s.p[i];
    if (c < 0x80) { o[on++] = (char)(c >= 'a' && c <= 'z' ? c - 32 : c); i++; continue; }
    size_t len = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
    if (len > s.n - i) len = 1;
    for (size_t k = 1; k < len; k++) if (((unsigned char)s.p[i + k] & 0xC0) != 0x80) { len = 1; break; }
    unsigned char d = len == 2 ? (unsigned char)s.p[i + 1] : 0;
    if (c == 0xC3 && d == 0x9F) { o[on++] = 'S'; if (on < cap) o[on++] = 'S'; }            /* ß */
    else if (c == 0xC4 && d == 0xB1) o[on++] = 'I';                                      /* ı */
    else if (c == 0xC5 && d == 0xBF) o[on++] = 'S';                                      /* ſ */
    else { o[on++] = 0x7F; if (len == 4 && on < cap) o[on++] = 0x7F; }                   /* (two UTF-16 units) */
    i += len;
  }
  return on;
}
static str upper(arena *a, str s)
{
  char *o = (char *)get(a, s.n * 2 + 1);
  size_t on = upper_units(s, o, s.n * 2);
  o[on] = 0;
  return (str){ o, on };
}
static int is_an(int c) { return is_digit(c) || (c >= 'A' && c <= 'Z'); }
static str *words(arena *a, str u, int *count)     /* an upper-cased text's runs of A-Z and 0-9 */
{
  str *w = 0; int n = 0, cap = 0;
  for (size_t i = 0; i < u.n;) {
    if (!is_an((unsigned char)u.p[i])) { i++; continue; }
    size_t j = i;
    while (j < u.n && is_an((unsigned char)u.p[j])) j++;
    *PUSH(a, w, n, cap) = sub(u, i, j);
    i = j;
  }
  *count = n;
  return w;
}
static int all_digits(str s) { for (size_t i = 0; i < s.n; i++) if (!is_digit(s.p[i])) return 0; return s.n > 0; }
static int one_of(str x, const char *const *list, int n) { for (int i = 0; i < n; i++) if (eq(x, cstr(list[i]))) return i; return -1; }
/* a pad's name in 8 letters: the words the kit's own name leaves out, without numbers and sample-file words */
static void pad_name(arena *a, str s, str kit, char out[12])
{
  static const char *const DROP[] = { "ROLI", "NOR", "VIN", "KIT", "SL", "STEM", "NORMAL", "VINTAGE", "NOISE", "BLOCKS", "SAMPLE", "DRUM",
    "DRUMS", "ONESHOT", "ONE", "SHOT", "HIT", "WAV", "PAD" };
  static const char *const LONG[] = { "HHC", "HHO", "HIHAT", "CLOSED", "OPEN", "GUITAR", "PIANO", "ACOUSTIC", "CYMBAL", "PERCUSSION",
    "TAMBOURINE", "COWBELL", "SHAKER", "LOUDER" };
  static const char *const SHORT[] = { "HAT", "OPEN HAT", "HAT", "CL", "OPEN", "GTR", "PNO", "AC", "CYM", "PERC", "TAMB", "COWBL", "SHAKE", "LOUD" };
  int nk, nall, nw = 0, n = 0;
  str *kw = words(a, upper(a, kit), &nk), *all = words(a, upper(a, s), &nall);
  str *w = (str *)get(a, (size_t)(nall ? nall : 1) * sizeof *w), *own = (str *)get(a, (size_t)(nall ? nall : 1) * sizeof *own);
  for (int i = 0; i < nall; i++) if (!all_digits(all[i])) w[nw++] = all[i];
  for (int pass = 0; pass < 3 && !n; pass++) {       /* the kit's words left out; else every word; else as they came */
    for (int i = 0; i < nw; i++) {
      str x = w[i]; int k;
      if (pass == 0) { for (k = 0; k < nk; k++) if (eq(kw[k], x)) break; if (k < nk) continue; }
      if (pass < 2) {
        if (one_of(x, DROP, (int)(sizeof DROP / sizeof *DROP)) >= 0) continue;
        if ((k = one_of(x, LONG, (int)(sizeof LONG / sizeof *LONG))) >= 0) x = cstr(SHORT[k]);
        else while (x.n && is_digit(x.p[x.n - 1])) x.n--;                 /* x.replace(/(\D)\d+$/, '$1') */
      }
      own[n++] = x;
    }
  }
  size_t on = 0;
  memset(out, 0, 12);
  for (int i = 0; i < n; i++) {
    size_t need = on ? on + 1 + own[i].n : own[i].n;
    if (need > 8) break;
    if (on) out[on++] = ' ';
    memcpy(out + on, own[i].p, own[i].n); on += own[i].n;
  }
  if (!on && n) memcpy(out, own[0].p, own[0].n < 8 ? own[0].n : 8);
}
/* a drum's colour from its name, for kits that come without NOISE's (warm for the low hits, cool for metal) */
static int32_t drum_colour(str name)
{
  static const struct { const char *pats; int32_t c; } COL[] = { { "kick|bd>|bass drum|808|boom", 0xff6b3d }, { "snare|sd>|rim|stick", 0xffd23f },
    { "clap|snap", 0xff9f43 }, { "open", 0x5ce1ff }, { "hat|hh", 0x7bffe0 }, { "crash|ride|cym|bell|splash|china", 0x6c8cff },
    { "tom|conga|bongo|tabla|taiko|kettle", 0xb57bff }, { "perc|shak|tamb|cowb|clave|wood|block", 0x9bff5b },
    { "fx|zap|sweep|noise|glide|synth|vox|voc", 0xff3d9a } };
  for (size_t i = 0; i < sizeof COL / sizeof *COL; i++) if (holds(name, COL[i].pats)) return COL[i].c;
  return 0xc9ccd9;
}
/* s.replace(/\s+(4x4|2x2)$/i, '').replace(/\s+/g, ' ').trim() */
static str tidy(arena *a, str s)
{
  if (s.n > 3 && (endsi(s, LIT("4x4")) || endsi(s, LIT("2x2"))) && ws_before(s.p, s.n - 3)) {
    size_t k;
    s.n -= 3;
    while ((k = ws_before(s.p, s.n)) != 0) s.n -= k;
  }
  char *o = (char *)get(a, s.n + 1);
  size_t on = 0, k;
  for (size_t i = 0; i < s.n;) {
    if ((k = ws_at(s.p + i, s.n - i)) != 0) { do i += k; while ((k = ws_at(s.p + i, s.n - i)) != 0); o[on++] = ' '; }
    else o[on++] = s.p[i++];
  }
  o[on] = 0;
  return trim((str){ o, on });
}
static uint32_t *colours(arena *a, str text, int *count)   /* every argb="AARRGGBB" of a .colours file, as 0xRRGGBB */
{
  uint32_t *c = 0; int n = 0, cap = 0;
  for (size_t at = 0; (at = find(text, LIT("argb=\""), at)) != NPOS; at++) {
    size_t v = at + 6, k; uint32_t x = 0;
    if (text.n - v < 9 || text.p[v + 8] != '"') continue;
    for (k = 0; k < 8; k++) {
      int ch = low((unsigned char)text.p[v + k]), d = is_digit(ch) ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : -1;
      if (d < 0) break;
      x = x << 4 | (uint32_t)d;
    }
    if (k < 8) continue;
    *PUSH(a, c, n, cap) = x & 0xffffffu;
    at = v + 8;
  }
  *count = n;
  return c;
}

/* ---- the packs being made ------------------------------------------------------------------------------------------ */
typedef struct { glow_psound *s; int n, cap; glow_pskip *skip; int nskip, cskip, at; } making;

static void skipped(glow_scan *sc, making *m, str name, str why)
{
  glow_pskip *k = PUSH(&sc->keep, m->skip, m->nskip, m->cskip);
  k->name = dup_s(&sc->keep, name); k->why = dup_s(&sc->keep, why); k->at = m->at++;
}
static glow_psound *sound(glow_scan *sc, making *m, str name, int kit, int cat, str tags, str desc, uint32_t c0, uint32_t c1,
                          const glow_pzone *zones, int nz)
{
  glow_psound *s = PUSH(&sc->keep, m->s, m->n, m->cap);
  memset(s, 0, sizeof *s);
  s->given = s->name = dup_s(&sc->keep, name); s->tags = dup_s(&sc->keep, tags); s->desc = dup_s(&sc->keep, desc);
  s->kit = kit; s->cat = cat; s->col[0] = c0; s->col[1] = c1; s->at = m->at++;
  glow_pzone *z = (glow_pzone *)get(&sc->keep, (size_t)(nz > 0 ? nz : 1) * sizeof *z);
  if (nz > 0) memcpy(z, zones, (size_t)nz * sizeof *z);
  s->zones = z; s->nz = nz; s->preset = GLOW_NONE;
  return s;
}
#define OWN_SYNTH(n) (endsi(n, LIT(".strobe2")) || endsi(n, LIT(".cypher2")))
#define OWN(s) ((s)->voice != 0 || (s)->page != 0)          /* (a sound of this reader's own: a page leaves it out) */
static void pack_done(glow_scan *sc, making *m, str id, int kind)
{
  glow_ppack *p = PUSH(&sc->keep, sc->packs, sc->npacks, sc->cpacks);
  const char *pid = dup_s(&sc->keep, id);
  /* (two sounds of one name in a pack: the second is NAME 2. The sampled ones first, among themselves as on a page;
     then the synth voices and TROPIC's, each unlike every name there is by then) */
  for (int voices = 0; voices < 2; voices++) for (int i = 0; i < m->n; i++) {
    glow_psound *s = &m->s[i];
    if (OWN(s) != voices) continue;
    str base = cstr(s->name), n = base;
    for (int k = 2;; k++) {
      int j;
      for (j = 0; j < m->n; j++) if (j != i && (j < i || (voices && !OWN(&m->s[j]))) && (voices || !OWN(&m->s[j])) && eqi(cstr(m->s[j].name), n)) break;
      if (j == m->n) break;
      char num[16]; int d = 0, v = k;
      num[15] = 0;
      do num[14 - d++] = (char)('0' + v % 10); while ((v /= 10) != 0);
      n = join(&sc->keep, base, LIT(" "), (str){ num + 15 - d, (size_t)d });
    }
    s->name = n.p; s->pack = pid;
    s->id = join(&sc->keep, id, LIT("/"), n).p;
  }
  p->id = p->name = pid; p->kind = kind;
  p->sounds = m->s; p->nsounds = m->n; p->skipped = m->skip; p->nskipped = m->nskip;
}
/* A zone of a set tuned by a preset's knobs (packs.js tuned): a sampler plays the sample of the key that sounds, not of
   the key that is held, so a zone's keys move as its root does. The first and last zones keep the ends of the keyboard;
   0 = no key reaches it any more. */
typedef struct { double semis, cents; } tuning;
static int tuned(glow_pzone *o, tuning t)
{
  if (t.semis != 0) {
    o->lokey = o->lokey <= 0 ? 0 : o->lokey - t.semis; o->hikey = o->hikey >= 127 ? 127 : o->hikey - t.semis;
    if (o->lokey > 127 || o->hikey < 0) return 0;
    if (o->lokey < 0) o->lokey = 0;
    if (o->hikey > 127) o->hikey = 127;
    o->root -= t.semis;
  }
  if (t.cents != 0) o->tune += t.cents;
  return 1;
}
/* a melodic sound's zones from an .sfz's regions: those whose sample is in the zip, and of samples that take turns the
   first (a slot would play them all at once), tuned as the preset says; the release is the first's that says one */
static glow_pzone *sfz_zones(glow_scan *sc, arena *a, int sfz, tuning how, int *count, int *has_release, double *release)
{
  int nr = 0, n = 0;
  region *r = parse_sfz(a, text_of(sc, a, sfz), dir_of(name_of(sc, sfz)), &nr);
  glow_pzone *z = (glow_pzone *)get(a, (size_t)(nr ? nr : 1) * sizeof *z);
  *has_release = 0; *release = 0;
  for (int i = 0; i < nr; i++) {
    int f = has(sc, r[i].sample);
    if (f < 0 || r[i].seq > 1) continue;
    glow_pzone *o = &z[n];
    memset(o, 0, sizeof *o);
    o->file = f; o->lokey = r[i].lokey; o->hikey = r[i].hikey; o->root = r[i].root; o->lovel = r[i].lovel; o->hivel = r[i].hivel;
    o->tune = r[i].tune; o->vol = r[i].volume; o->off = r[i].offset;
    o->has_end = r[i].has_end; o->end = r[i].end; o->has_loop = r[i].has_loop; o->ls = r[i].ls; o->le = r[i].le;
    o->pad = GLOW_NONE; o->pcol = GLOW_NONE;
    if (!tuned(o, how)) continue;
    n++;
    if (!*has_release && r[i].has_release) { *has_release = 1; *release = r[i].release; }
  }
  *count = n;
  return z;
}

/* ---- NOISE packs --------------------------------------------------------------------------------------------------- */
typedef struct { double nnn, lo, hi; str stem; int f; } kfile;
typedef struct { double idx; int kit; } patch;

static int audio_name(str n)                        /* /\.(wav|flac|aif|aiff|ogg|mp3|m4a|caf)$/i */
{
  static const char *const EXT[] = { ".wav", ".flac", ".aif", ".aiff", ".ogg", ".mp3", ".m4a", ".caf" };
  for (size_t i = 0; i < sizeof EXT / sizeof *EXT; i++) if (endsi(n, cstr(EXT[i]))) return 1;
  return 0;
}
static int kit_file(str base, kfile *o)             /* /^(\d{3}) (.*?)(?:-(\d+)-(\d+))?\.\w+$/: "001 Snare-65-127.wav" */
{
  if (base.n < 4 || !is_digit(base.p[0]) || !is_digit(base.p[1]) || !is_digit(base.p[2]) || base.p[3] != ' ') return 0;
  size_t dot = rchr(base, '.');
  if (dot == NPOS || dot < 4 || dot + 1 == base.n) return 0;
  for (size_t i = dot + 1; i < base.n; i++) if (!is_word((unsigned char)base.p[i])) return 0;
  str mid = sub(base, 4, dot);
  size_t e = mid.n, d2 = e;
  o->nnn = js_number(sub(base, 0, 3)); o->stem = mid; o->lo = 1; o->hi = 127;
  while (d2 > 0 && is_digit(mid.p[d2 - 1])) d2--;
  if (d2 < e && d2 > 0 && mid.p[d2 - 1] == '-') {
    size_t e1 = d2 - 1, d1 = e1;
    while (d1 > 0 && is_digit(mid.p[d1 - 1])) d1--;
    if (d1 < e1 && d1 > 0 && mid.p[d1 - 1] == '-') { o->stem = sub(mid, 0, d1 - 1); o->lo = js_number(sub(mid, d1, e1)); o->hi = js_number(sub(mid, d2, e)); }
  }
  return 1;
}
static int param(str b, str name, str *out)         /* /name="NAME"\s+val="([^"]*)"/: the first in b */
{
  for (size_t at = 0; (at = find(b, LIT("name=\""), at)) != NPOS; at++) {
    size_t i = at + 6, k, w;
    if (!starts(sub(b, i, b.n), name) || i + name.n >= b.n || b.p[i + name.n] != '"') continue;
    i += name.n + 1; w = i;
    while ((k = ws_at(b.p + i, b.n - i)) != 0) i += k;
    if (i == w || !starts(sub(b, i, b.n), LIT("val=\""))) continue;
    i += 5;
    const char *q = (const char *)memchr(b.p + i, '"', b.n - i);
    if (!q) return 0;
    *out = sub(b, i, (size_t)(q - b.p));
    return 1;
  }
  return 0;
}
/* a .Multisynth kit's zones: its pads (0..15, bottom left first), each with its layers. files: the samples of its
   .resources folder; cols: NOISE's colours for it */
static glow_pzone *kit_zones(arena *a, str xml, const kfile *files, int nf, str kit_name, str kn, const uint32_t *cols, int ncols, int *count)
{
  patch pt[16]; int np = 0;
  for (size_t at = find(xml, LIT("<SynthStringState"), 0); at != NPOS && np < 16;) {
    size_t b0 = at + 17, nx = find(xml, LIT("<SynthStringState"), b0);
    str b = sub(xml, b0, nx == NPOS ? xml.n : nx), v;
    pt[np].idx = param(b, LIT("SampIndex"), &v) ? js_parseint(v) : -1;
    pt[np].kit = param(b, LIT("SampContext"), &v) ? findi(v, LIT("kit"), 0) != NPOS : 0;
    np++; at = nx;
  }
  int size = np > 4 ? 4 : np > 0 ? 2 : findi(kit_name, LIT("2x2"), 0) != NPOS ? 2 : 4;
  int CS = ncols >= 16 ? 4 : ncols >= 4 ? 2 : 0;
  glow_pzone *z = 0; int nz = 0, cz = 0;
  int *lay = (int *)get(a, (size_t)(nf ? nf : 1) * sizeof *lay);
  for (int j = 0; j < size * size; j++) {
    str group = { 0, 0 }; int found = 0;
    if (j < np && pt[j].kit && pt[j].idx >= 0) {
      for (int k = 0; k < nf && !found; k++) if (files[k].nnn == pt[j].idx) { group = files[k].stem; found = 1; }
    } else if (!np) {                                 /* a kit that says nothing of its pads: its samples in their order */
      for (int k = 0, u = 0; k < nf && !found; k++) {
        int q;
        for (q = 0; q < k; q++) if (eq(files[q].stem, files[k].stem)) break;
        if (q == k && u++ == j) { group = files[k].stem; found = 1; }
      }
    }
    if (!found || !group.n) continue;
    int nl = 0;                                       /* its layers, the softest first */
    for (int k = 0; k < nf; k++) if (eq(files[k].stem, group)) {
      int pos = nl++;
      for (; pos > 0 && files[lay[pos - 1]].lo > files[k].lo; pos--) lay[pos] = lay[pos - 1];
      lay[pos] = k;
    }
    char nm[12];
    pad_name(a, group, kn, nm);
    int32_t own = drum_colour(group);
    for (int q = 0; q < (size == 4 ? 1 : 4); q++) {    /* a 2x2 kit's pad is four of the grid's squares */
      static const int Q[4] = { 0, 1, 4, 5 };
      int sq = size == 4 ? j : Q[q] + (j % 2) * 2 + (j / 2) * 8;
      int32_t col = own;
      if (CS) {                                       /* NOISE lists a kit's colours from the top left */
        int c = CS == 4 ? sq : (sq / 8) * 2 + (sq % 4) / 2;
        col = (int32_t)cols[(CS - 1 - c / CS) * CS + c % CS];
      }
      for (int l = 0; l < nl; l++) {
        glow_pzone *o = PUSH(a, z, nz, cz);
        memset(o, 0, sizeof *o);
        o->file = files[lay[l]].f; o->lokey = o->hikey = o->root = 36 + sq; o->lovel = files[lay[l]].lo; o->hivel = files[lay[l]].hi;
        o->pad = sq; o->pcol = col; memcpy(o->name, nm, sizeof nm);
      }
    }
  }
  *count = nz;
  return z;
}
static int sampler_on(str pre, int k)               /* new RegExp(`id="Sampler ${k}Enabled" value="([^"]*)"`), over a half */
{
  char pat[] = "id=\"Sampler ?Enabled\" value=\"";
  pat[12] = (char)('0' + k);
  size_t at = find(pre, cstr(pat), 0), v = at + sizeof pat - 1;
  if (at == NPOS) return 0;
  const char *q = (const char *)memchr(pre.p + v, '"', pre.n - v);
  return q && js_number(sub(pre, v, (size_t)(q - pre.p))) > 0.5;
}
/* new RegExp(`<Module_${k}>[\\s\\S]*?<Instrument[^>]*Name="([^"]*)"`): the sample set a preset's sampler plays, and its tag */
static int module_set(str pre, int k, str *out, str *tag)
{
  char pat[] = "<Module_?>";
  pat[8] = (char)('0' + k);
  size_t from = find(pre, cstr(pat), 0);
  if (from == NPOS) return 0;
  for (from += sizeof pat - 1;; from++) {
    from = find(pre, LIT("<Instrument"), from);
    if (from == NPOS) return 0;
    size_t a0 = from + 11;
    const char *gt = (const char *)memchr(pre.p + a0, '>', pre.n - a0);
    size_t stop = gt ? (size_t)(gt - pre.p) : pre.n;
    for (size_t j = stop; j >= a0 + 6; j--) {         /* the last Name=" of the tag that is closed again */
      if (memcmp(pre.p + j - 6, "Name=\"", 6)) continue;
      const char *q = (const char *)memchr(pre.p + j, '"', pre.n - j);
      if (!q) continue;
      const char *e = (const char *)memchr(q, '>', pre.n - (size_t)(q - pre.p));
      *out = sub(pre, j, (size_t)(q - pre.p)); *tag = sub(pre, from, e ? (size_t)(e - pre.p) : pre.n);
      return 1;
    }
  }
}
/* ---- sample sets by their id (packs.js setsById, idOf, knob, coarse, fine, equator2), and wavetables ---- */
static void list_by_id(glow_scan *sc, const char *name, idlist *o)
{
  int f = glow_zip_find(sc->z, name);
  if (f < 0) return;
  str t = text_of(sc, &sc->keep, f);
  for (size_t at = 0; at <= t.n;) {
    size_t e = find(t, LIT("\n"), at), n = 0;
    if (e == NPOS) e = t.n;
    str l = sub(t, at, e);
    at = e + 1;
    if (l.n && l.p[l.n - 1] == '\r') l.n--;
    while (n < l.n && n < 32 && (is_digit(l.p[n]) || (l.p[n] >= 'a' && l.p[n] <= 'f'))) n++;
    if (n < 32 || l.n < 34 || l.p[32] != ' ' || memchr(l.p, '\r', l.n)) continue;
    int s = has(sc, cstr(dup_s(&sc->keep, sub(l, 33, l.n)))), k;
    for (k = 0; k < o->n; k++) if (!memcmp(o->v[k].id, l.p, 32)) break;
    if (s < 0 || k < o->n) continue;
    idrow *r = PUSH(&sc->keep, o->v, o->n, o->cap);
    memcpy(r->id, l.p, 32); r->f = s;
  }
}
static void list_needs(glow_scan *sc)               /* glowneeds.txt: ids that another zip has, and which (n: its name's place) */
{
  int f = glow_zip_find(sc->z, "glowneeds.txt");
  if (f < 0) return;
  str t = text_of(sc, &sc->keep, f);
  for (size_t at = 0; at <= t.n;) {
    size_t e = find(t, LIT("\n"), at), n = 0;
    if (e == NPOS) e = t.n;
    str l = sub(t, at, e);
    at = e + 1;
    if (l.n && l.p[l.n - 1] == '\r') l.n--;
    while (n < l.n && n < 32 && (is_digit(l.p[n]) || (l.p[n] >= 'a' && l.p[n] <= 'f'))) n++;
    if (n < 32 || l.n < 34 || l.p[32] != ' ') continue;
    idrow *r = PUSH(&sc->keep, sc->needs.v, sc->needs.n, sc->needs.cap);
    memcpy(r->id, l.p, 32); r->f = sc->needs.n - 1;
    const char **w = PUSH(&sc->keep, sc->need, sc->nneed, sc->cneed);
    *w = dup_s(&sc->keep, sub(l, 33, l.n));
  }
}
static str field(str l, int k)                      /* a line's k-th part, parted by tabs; nothing past the last */
{
  size_t at = 0;
  while (k-- > 0) { size_t e = find(l, LIT("\t"), at); if (e == NPOS) return sub(l, l.n, l.n); at = e + 1; }
  size_t e = find(l, LIT("\t"), at);
  return sub(l, at, e == NPOS ? l.n : e);
}
static void list_modules(glow_scan *sc)             /* glowmodules.txt: "module", id, kind, name, and its lines up to the next */
{
  static const char *const KIND[4] = { "effect", "chain", "curve", "modulator" };
  static const char *const EFFECT[17] = { "None", "Bitcrusher", "Simple Distortion", "EQ", "Chorus", "Simple Delay", "Model Delay", "Grain Delay", "Room Reverb", "Big Reverb", "Filter",
    "Compressor", "Model Distortion", "Flanger", "Phaser", "Noise Gate", "Utility Gain" };
  int f = glow_zip_find(sc->z, "glowmodules.txt");
  if (f < 0) return;
  str t = text_of(sc, &sc->keep, f);
  glow_module *m = 0;
  for (size_t at = 0; at < t.n;) {
    size_t e = find(t, LIT("\n"), at);
    if (e == NPOS) e = t.n;
    str l = sub(t, at, e);
    if (l.n && l.p[l.n - 1] == '\r') l.n--;
    if (eqi(field(l, 0), LIT("module"))) {
      int k = 0;
      m = 0;
      while (k < 4 && !eqi(field(l, 2), cstr(KIND[k]))) k++;
      if (k < 4 && field(l, 1).n && field(l, 3).n) {
        m = PUSH(&sc->keep, sc->mods, sc->nmods, sc->cmods);
        m->id = dup_s(&sc->keep, field(l, 1)); m->name = dup_s(&sc->keep, field(l, 3)); m->kind = k;
        m->group = k == GLOW_MOD_CHAIN ? "Effect chains" : k == GLOW_MOD_CURVE ? "Touch curves" : k == GLOW_MOD_MODULATOR ? "Modulators" : EFFECT[0];
        m->text = t.p + at; m->n = 0;
      }
    } else if (m && m->kind == GLOW_MOD_EFFECT && m->group == EFFECT[0] && eqi(field(l, 0), LIT("slot"))) {
      const char *s = dup_s(&sc->keep, field(l, 2)); int k = atoi(s);
      if (k > 0 && k < 17) m->group = EFFECT[k];
    }
    at = e + 1;
    if (m) m->n = (uint32_t)((at < t.n ? at : t.n) - (size_t)(m->text - t.p));
  }
}
int glow_scan_modules(const glow_scan *s) { return s->nmods; }
const glow_module *glow_scan_module(const glow_scan *s, int i) { return i >= 0 && i < s->nmods ? &s->mods[i] : 0; }
static int by_id(const idlist *l, const char *id, size_t n)   /* the entry of an id written with or without its dashes, or -1 */
{
  char h[32]; size_t k = 0;
  for (size_t i = 0; i < n; i++) {
    if (id[i] == '-') continue;
    if (k == 32) return -1;
    h[k++] = (char)low(id[i]);
  }
  if (k == 32) for (int i = 0; i < l->n; i++) if (!memcmp(l->v[i].id, h, 32)) return l->v[i].f;
  return -1;
}
static int set_by_tag(const glow_scan *sc, str tag) /* the set a preset's tag names by its uuid="..." (any letter case), or -1 */
{
  for (size_t at = 0; (at = findi(tag, LIT("uuid=\""), at)) != NPOS; at++) {
    if (at > 0 && is_word((unsigned char)tag.p[at - 1])) continue;
    const char *v = tag.p + at + 6, *q = (const char *)memchr(v, '"', tag.n - at - 6);
    if (q) return by_id(&sc->sets, v, (size_t)(q - v));
  }
  return -1;
}
/* a preset's number (id: "Source ? Level", the ? its number), or `none` where it does not give it */
static double knob(str pre, const char *id, int k, double none)
{
  char pat[64]; size_t n = 0;
  memcpy(pat, "id=\"", 4); n = 4;
  for (; *id; id++) pat[n++] = *id == '?' ? (char)('0' + k) : *id;
  memcpy(pat + n, "\" value=\"", 9); n += 9;
  for (size_t at = 0; (at = find(pre, (str){ pat, n }, at)) != NPOS; at++) {
    if (at > 0 && is_word((unsigned char)pre.p[at - 1])) continue;
    const char *v = pre.p + at + n, *q = (const char *)memchr(v, '"', pre.n - at - n);
    if (!q) continue;
    double x = js_number((str){ v, (size_t)(q - v) });
    return x == x ? x : none;
  }
  return none;
}
/* semitones a sampler is tuned by: a knob of four octaves either way that stops at whole ones (an octave is saved as
   11.6 to 12.4 of them, wherever the hand let go) */
static double coarse(str pre, const char *id, int k) { double v = jround(48 * knob(pre, id, k, 0)); return truthy(v) ? v : 0; }
/* cents its fine knob adds: slow about the middle, 99 at either end */
static double fine(str pre, const char *id, int k) { double v = knob(pre, id, k, 0); v = 99 * v * v * v; return truthy(v) ? v : 0; }
static int is_equator2(str head)                    /* /\sversion="2/ */
{
  for (size_t at = 0; (at = find(head, LIT("version=\"2"), at)) != NPOS; at++) if (at > 0 && ws_before(head.p, at)) return 1;
  return 0;
}
/* What an Equator2 preset plays in a slot: a set's .sfz and how it is tuned, or -1 and why.
   Only a sound that is nothing but samples is one here, played by the loudest of its sources; every other is for its own
   engine (glow_tropic.h). -2: nothing of it sounds. */
static int equator2(glow_scan *sc, arena *a, str pre, tuning *how, str *why)
{
  size_t b0 = find(pre, LIT("<SAMPLER>"), 0), b1 = b0 == NPOS ? NPOS : find(pre, LIT("</SAMPLER>"), b0 + 9);
  str block = b1 == NPOS ? (str){ pre.p, 0 } : sub(pre, b0, b1 + 10), lost = { 0, 0 };
  int best = -1, other = 0, gone = 0; double most = 0;
  for (int k = 1; k <= 6; k++) {
    if (!(knob(pre, "Source ? Enabled", k, 0) > 0)) continue;
    if (trunc(knob(pre, "Source ? Type", k, 0)) != 1) { other = 1; continue; }
    char pat[] = "<MODULE?>";
    str tag = { pre.p, 0 };
    pat[7] = (char)('0' + k - 1);
    for (size_t at = 0; !tag.n && (at = find(block, cstr(pat), at)) != NPOS; at++) {
      size_t v = at + sizeof pat - 1, w;
      while (v < block.n && (w = ws_at(block.p + v, block.n - v)) != 0) v += w;
      if (starts(sub(block, v, block.n), LIT("<INSTRUMENT"))) {
        const char *q = (const char *)memchr(block.p + v, '>', block.n - v);
        if (q) tag = sub(block, at, (size_t)(q - block.p) + 1);
      }
    }
    int sfz = set_by_tag(sc, tag); double level = knob(pre, "Source ? Level", k, 0);
    if (sfz < 0) { if (!gone) { lost = xmlattr(a, tag, "name"); if (!lost.n) lost = LIT("?"); } gone = 1; continue; }
    if (best < 0 || level > most) { best = sfz; most = level; *how = (tuning){ coarse(pre, "Source ? Coarse", k), fine(pre, "Source ? Fine", k) }; }
  }
  if (other) { *why = LIT("a sound for the Equator2 engine"); return -1; }
  if (gone) { *why = join(a, LIT("its samples ("), lost, LIT(") are not in this pack")); return -1; }
  if (best < 0) { *why = LIT("none of its sources is on"); return -2; }
  return best;
}

static void noise_pack(glow_scan *sc, int man)
{
  arena *pa = &sc->pack, *oa = &sc->one;
  making m;
  memset(&m, 0, sizeof m);
  str man_name = name_of(sc, man), text = text_of(sc, pa, man), base = dir_of(man_name);
  str pack = xmlattr(pa, element(text, LIT("<SoundPack")), "name");
  if (!pack.n) { pack = base_of(man_name); if (endsi(pack, LIT(".manifest"))) pack.n -= 9; }
  for (size_t at = 0; (at = find(text, LIT("<Preset"), at)) != NPOS;) {   /* /<Preset\b[^>]*\/?>/g */
    size_t v = at + 7;
    if (v < text.n && is_word((unsigned char)text.p[v])) { at++; continue; }
    const char *gt = (const char *)memchr(text.p + v, '>', text.n - v);
    if (!gt) break;
    str e = sub(text, at, (size_t)(gt - text.p) + 1);
    at = (size_t)(gt - text.p) + 1;
    drop(oa);
    str name = xmlattr(oa, e, "name"), engine = xmlattr(oa, e, "engine"), path = xmlattr(oa, e, "path"), colp = xmlattr(oa, e, "colours");
    if (!name.n) name = LIT("?");
    int ncols = 0; uint32_t *cols = 0;
    if (colp.n) {
      int ce = has(sc, norm_path(oa, join(oa, base, colp, LIT(""))));
      if (ce >= 0) cols = colours(oa, text_of(sc, oa, ce), &ncols);
    }
    int p = has(sc, norm_path(oa, join(oa, base, path, LIT(""))));
    if (startsi(engine, LIT("equator")) && p >= 0) {
      str pre = text_of(sc, oa, p), head = element(pre, LIT("<EQUATOR_PRESET"));
      str tags = xmlattr(oa, head, "tags"), desc = trim(xmlattr(oa, head, "description")), set = { 0, 0 };
      int sfz = -1; tuning how = { 0, 0 };
      if (is_equator2(head)) {
        str why = { 0, 0 };
        sfz = equator2(sc, oa, pre, &how, &why);
        if (sfz == -2) { skipped(sc, &m, name, why); continue; }
        if (sfz < 0) {                                     /* (TROPIC plays it: its sets may lie in another zip) */
          glow_psound *s = sound(sc, &m, name, 0, guess_cat(oa, name, tags), tags, desc, ncols > 0 ? cols[0] : 0xff8a3du,
                                 ncols > 1 ? cols[1] : ncols > 0 ? cols[0] : 0xff3d9au, 0, 0);
          s->preset = p; s->page = dup_s(&sc->keep, why);
          continue;
        }
      } else for (int k = 0; k < 2 && sfz < 0; k++) {
        str raw, tag;
        if (!sampler_on(pre, k + 1) || !module_set(pre, k, &raw, &tag)) continue;
        set = unxml(oa, raw); sfz = set_by_tag(sc, tag); how = (tuning){ coarse(pre, "Sampler ?Coarse", k + 1), fine(pre, "Sampler ?Fine", k + 1) };
        if (sfz < 0) sfz = has(sc, norm_path(oa, join(oa, join(oa, base, LIT("Equator/Samples/"), set), LIT("/"), join(oa, set, LIT(".sfz"), LIT("")))));
      }
      if (sfz < 0) {
        /* no samples at all: its oscillators as a voice of the engine's own, if anything of them is heard */
        glow_pvoice *v = set.n ? 0 : (glow_pvoice *)get(&sc->keep, sizeof *v);
        if (v && glow_preset_voice(pre.p, pre.n, v->sound, v->synth)) {
          glow_psound *s = sound(sc, &m, name, 0, guess_cat(oa, name, tags), tags, desc, ncols > 0 ? cols[0] : 0xff8a3du,
                                 ncols > 1 ? cols[1] : ncols > 0 ? cols[0] : 0xff3d9au, 0, 0);
          v->file = p;
          s->voice = v; s->preset = p;                     /* (TROPIC plays it; the voice is there where it does not) */
          continue;
        }
        str why = set.n ? join(oa, LIT("its samples ("), set, LIT(") are not in this pack")) : LIT("a synth sound (no samples)");
        /* (one that names no set and has no oscillator heard is silent there too, and one torn off does not read) */
        if (!set.n || find(pre, LIT("</EQUATOR_PRESET>"), 0) == NPOS) { skipped(sc, &m, name, why); continue; }
        /* a page leaves it out, TROPIC plays it once another zip has the set */
        glow_psound *s = sound(sc, &m, name, 0, guess_cat(oa, name, tags), tags, desc, ncols > 0 ? cols[0] : 0xff8a3du,
                               ncols > 1 ? cols[1] : ncols > 0 ? cols[0] : 0xff3d9au, 0, 0);
        s->preset = p; s->page = dup_s(&sc->keep, why);
        continue;
      }
      int nz = 0, has_release = 0; double release = 0;
      glow_pzone *z = sfz_zones(sc, oa, sfz, how, &nz, &has_release, &release);
      if (!nz) { skipped(sc, &m, name, LIT("its .sfz names no sample that is here")); continue; }
      glow_psound *s = sound(sc, &m, name, 0, guess_cat(oa, name, tags), tags, desc, ncols > 0 ? cols[0] : 0xff8a3du,
                             ncols > 1 ? cols[1] : ncols > 0 ? cols[0] : 0xff3d9au, z, nz);
      s->has_release = has_release; s->release = release;
      s->preset = p;
    } else if (p >= 0 && OWN_SYNTH(name_of(sc, p))) {          /* SOLO's or TRIO's (glow_synth.c): a page leaves it out */
      glow_psound *s = sound(sc, &m, name, 0, letters_cat(oa, name), LIT(""), LIT(""), ncols > 0 ? cols[0] : 0xff8a3du,
                             ncols > 1 ? cols[1] : ncols > 0 ? cols[0] : 0xff3d9au, 0, 0);
      s->preset = p; s->page = dup_s(&sc->keep, join(oa, engine.n ? engine : LIT("this"), LIT(" sounds are not played here"), LIT("")));
    } else if (startsi(engine, LIT("multisynth")) && p >= 0) {
      str res_dir = join(oa, name_of(sc, p), LIT(".resources/"), LIT(""));
      kfile *files = 0; int nf = 0, cf = 0, nres = 0, total = glow_zip_count(sc->z);
      for (int i = 0; i < total; i++) {
        str n = name_of(sc, i); kfile f;
        if (!starts(n, res_dir) || !audio_name(n)) continue;
        nres++;
        if (kit_file(base_of(n), &f)) { f.f = i; *PUSH(oa, files, nf, cf) = f; }
      }
      if (!nres) { skipped(sc, &m, name, LIT("a synth kit (no samples): the rendered kits have it")); continue; }
      str kn = tidy(oa, name);
      int nz = 0;
      glow_pzone *z = kit_zones(oa, text_of(sc, oa, p), files, nf, name, kn, cols, ncols, &nz);
      if (!nz) { skipped(sc, &m, name, LIT("no pad found its samples")); continue; }
      sound(sc, &m, kn, 1, GLOW_CAT_DRUMS, LIT(""), LIT(""), ncols > 0 ? cols[0] : 0xff6b3du, ncols > 1 ? cols[1] : ncols > 0 ? cols[0] : 0xffd23fu, z, nz);
    } else skipped(sc, &m, name, join(oa, engine.n ? engine : LIT("this"), LIT(" sounds are not played here"), LIT("")));
  }
  pack_done(sc, &m, pack, GLOW_PACK_NOISE);
  drop(oa); drop(pa);
}

/* ---- rendered kits (renders.json) ---------------------------------------------------------------------------------- */
typedef struct jv { char t; double num; str s; int n, cap; struct jv *v; str *k; } jv;   /* t: o a s n, b true, f false, z null */
typedef struct { glow_scan *sc; arena *a; const char *p, *e; int depth; } jp;

static void jbad(jp *j) { give_up(j->sc, "a renders.json that does not read"); }
static void jws(jp *j) { while (j->p < j->e && (*j->p == ' ' || *j->p == '\t' || *j->p == '\n' || *j->p == '\r')) j->p++; }
static int jhex(jp *j)
{
  int v = 0;
  if (j->e - j->p < 4) jbad(j);
  for (int k = 0; k < 4; k++) {
    int c = low((unsigned char)j->p[k]), d = is_digit(c) ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
    if (d < 0) jbad(j);
    v = v << 4 | d;
  }
  j->p += 4;
  return v;
}
static str jstring(jp *j)                           /* at its opening quote */
{
  const char *q = j->p + 1, *end = q;
  while (end < j->e && *end != '"') end += *end == '\\' ? 2 : 1;
  if (end >= j->e) jbad(j);
  char *o = (char *)get(j->a, (size_t)(end - q) + 1);
  size_t on = 0;
  while (q < end) {
    unsigned c = (unsigned char)*q++;
    if (c < 0x20) jbad(j);
    if (c != '\\') { o[on++] = (char)c; continue; }
    switch (c = (unsigned char)*q++) {
      case '"': case '\\': case '/': o[on++] = (char)c; break;
      case 'b': o[on++] = 8; break;
      case 'f': o[on++] = 12; break;
      case 'n': o[on++] = 10; break;
      case 'r': o[on++] = 13; break;
      case 't': o[on++] = 9; break;
      case 'u': {
        j->p = q;
        unsigned u = (unsigned)jhex(j);
        if (u >= 0xD800 && u < 0xDC00 && j->e - j->p >= 6 && j->p[0] == '\\' && j->p[1] == 'u') {
          const char *back = j->p;
          j->p += 2;
          unsigned lo = (unsigned)jhex(j);
          if (lo >= 0xDC00 && lo < 0xE000) u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00); else j->p = back;
        }
        q = j->p;
        if (u >= 0xD800 && u < 0xE000) u = 0xFFFD;
        if (u < 0x80) o[on++] = (char)u;
        else if (u < 0x800) { o[on++] = (char)(0xC0 | u >> 6); o[on++] = (char)(0x80 | (u & 63)); }
        else if (u < 0x10000) { o[on++] = (char)(0xE0 | u >> 12); o[on++] = (char)(0x80 | ((u >> 6) & 63)); o[on++] = (char)(0x80 | (u & 63)); }
        else { o[on++] = (char)(0xF0 | u >> 18); o[on++] = (char)(0x80 | ((u >> 12) & 63)); o[on++] = (char)(0x80 | ((u >> 6) & 63)); o[on++] = (char)(0x80 | (u & 63)); }
        break;
      }
      default: jbad(j);
    }
  }
  o[on] = 0;
  j->p = end + 1;
  return (str){ o, on };
}
static void jvalue(jp *j, jv *o)
{
  memset(o, 0, sizeof *o);
  jws(j);
  if (j->p >= j->e || ++j->depth > 64) jbad(j);
  char c = *j->p;
  if (c == '{' || c == '[') {
    char close = c == '{' ? '}' : ']';
    o->t = c == '{' ? 'o' : 'a';
    j->p++; jws(j);
    if (j->p < j->e && *j->p == close) j->p++;
    else for (;;) {
      str k = { 0, 0 }; jv v; int i = o->n;
      if (o->t == 'o') {
        jws(j);
        if (j->p >= j->e || *j->p != '"') jbad(j);
        k = jstring(j);
        jws(j);
        if (j->p >= j->e || *j->p++ != ':') jbad(j);
        for (i = 0; i < o->n; i++) if (eq(o->k[i], k)) break;   /* (a key given twice: its last value, in its first place) */
      }
      jvalue(j, &v);
      if (i == o->n) {
        if (o->n == o->cap) {
          int nc = o->cap ? o->cap * 2 : 8;
          jv *nv = (jv *)get(j->a, (size_t)nc * sizeof *nv); str *nk = (str *)get(j->a, (size_t)nc * sizeof *nk);
          if (o->n) { memcpy(nv, o->v, (size_t)o->n * sizeof *nv); memcpy(nk, o->k, (size_t)o->n * sizeof *nk); }
          o->v = nv; o->k = nk; o->cap = nc;
        }
        o->n++;
      }
      o->v[i] = v; o->k[i] = k;
      jws(j);
      if (j->p >= j->e) jbad(j);
      if (*j->p == ',') { j->p++; continue; }
      if (*j->p++ != close) jbad(j);
      break;
    }
  } else if (c == '"') { o->t = 's'; o->s = jstring(j); }
  else if (c == '-' || is_digit(c)) {                 /* -?(0|[1-9]\d*)(\.\d+)?([eE][+-]?\d+)? */
    const char *q = j->p, *d;
    if (*q == '-') q++;
    if (q < j->e && *q == '0') q++; else { d = q; while (q < j->e && is_digit(*q)) q++; if (q == d) jbad(j); }
    if (q < j->e && *q == '.') { d = ++q; while (q < j->e && is_digit(*q)) q++; if (q == d) jbad(j); }
    if (q < j->e && (*q == 'e' || *q == 'E')) { q++; if (q < j->e && (*q == '+' || *q == '-')) q++; d = q; while (q < j->e && is_digit(*q)) q++; if (q == d) jbad(j); }
    o->t = 'n'; o->num = js_number((str){ j->p, (size_t)(q - j->p) });
    j->p = q;
  } else {
    str rest = { j->p, (size_t)(j->e - j->p) };
    if (starts(rest, LIT("true"))) { o->t = 'b'; j->p += 4; }
    else if (starts(rest, LIT("false"))) { o->t = 'f'; j->p += 5; }
    else if (starts(rest, LIT("null"))) { o->t = 'z'; j->p += 4; }
    else jbad(j);
  }
  j->depth--;
}
static const jv *jget(const jv *o, const char *key)
{
  if (o && o->t == 'o') for (int i = 0; i < o->n; i++) if (eq(o->k[i], cstr(key))) return &o->v[i];
  return 0;
}
static int is_index(str k, double *v)               /* a key JavaScript lists as a number: "0", "17" */
{
  double x = 0;
  if (!k.n || k.n > 10 || (k.n > 1 && k.p[0] == '0')) return 0;
  for (size_t i = 0; i < k.n; i++) { if (!is_digit(k.p[i])) return 0; x = x * 10 + (k.p[i] - '0'); }
  *v = x;
  return x < 4294967295.0;
}
static int *entries(arena *a, const jv *o)          /* Object.entries' order: the number keys rising, then the rest as written */
{
  int *ord = (int *)get(a, (size_t)(o->n ? o->n : 1) * sizeof *ord), n = 0;
  double v, w;
  for (int i = 0; i < o->n; i++) if (o->t == 'o' && is_index(o->k[i], &v)) {
    int pos = n++;
    for (; pos > 0 && is_index(o->k[ord[pos - 1]], &w) && w > v; pos--) ord[pos] = ord[pos - 1];
    ord[pos] = i;
  }
  for (int i = 0; i < o->n; i++) if (o->t != 'o' || !is_index(o->k[i], &v)) ord[n++] = i;
  return ord;
}
static void rendered_kits(glow_scan *sc, int json, str zip_name)
{
  arena *pa = &sc->pack, *oa = &sc->one;
  making m;
  memset(&m, 0, sizeof m);
  str base = dir_of(name_of(sc, json)), text = text_of(sc, pa, json);
  jp j = { sc, pa, text.p, text.p + text.n, 0 };
  jv root;
  jvalue(&j, &root); jws(&j);
  if (j.p != j.e) jbad(&j);
  if (root.t != 'o' && root.t != 'a') give_up(sc, "a renders.json that is not a list of kits");
  str pack = base.n ? base_of(sub(base, 0, base.n - 1)) : zip_name;
  int *ord = entries(pa, &root);
  for (int q = 0; q < root.n; q++) {
    const jv *k = &root.v[ord[q]], *pads = jget(k, "pads"), *folder = jget(k, "folder");
    char num[12]; int nd = 0, iv = ord[q];
    size_t w;
    drop(oa);
    do num[11 - nd++] = (char)('0' + iv % 10); while ((iv /= 10) != 0);
    str kit = root.t == 'o' ? root.k[ord[q]] : (str){ num + 12 - nd, (size_t)nd };   /* (a list's kits are called 0, 1, ...) */
    str kn = kit, desc = LIT("");
    if (starts(kn, LIT("NOISE")) && ws_at(kn.p + 5, kn.n - 5)) {   /* kit.replace(/^NOISE\s+/, '') */
      kn = sub(kn, 5, kn.n);
      while ((w = ws_at(kn.p, kn.n)) != 0) { kn.p += w; kn.n -= w; }
    }
    kn = tidy(oa, kn);
    size_t from = find(kn, LIT(" / "), 0);            /* (Pack / Kit: the kit's name, its pack said below it) */
    if (from != NPOS) { desc = join(oa, LIT("from "), sub(kn, 0, from), LIT("")); kn = sub(kn, from + 3, kn.n); }
    str fold = folder && folder->t == 's' && folder->s.n ? folder->s : kit;
    glow_pzone *z = 0; int nz = 0, cz = 0;
    for (int i = 0; pads && pads->t == 'a' && i < pads->n; i++) {
      const jv *p = &pads->v[i], *file = jget(p, "file"), *pad = jget(p, "pad"), *part = jget(p, "part");
      if (!file || file->t != 's') continue;
      int f = has(sc, norm_path(oa, join(oa, join(oa, base, fold, LIT("/")), file->s, LIT(""))));
      double pn = !pad ? NAN : pad->t == 'n' ? pad->num : pad->t == 's' ? js_number(pad->s) : pad->t == 'b' ? 1 : pad->t == 'f' || pad->t == 'z' ? 0 : NAN;
      if (f < 0 || !(pn >= 1 && pn <= 16)) continue;
      str pt = part && part->t == 's' && part->s.n ? part->s : base_of(file->s);
      if (!(part && part->t == 's' && part->s.n)) {     /* .replace(/\.\w+$/, '') */
        size_t dot = rchr(pt, '.'), x;
        if (dot != NPOS && dot + 1 < pt.n) { for (x = dot + 1; x < pt.n && is_word((unsigned char)pt.p[x]); x++) { } if (x == pt.n) pt.n = dot; }
      }
      glow_pzone *o = PUSH(oa, z, nz, cz);
      memset(o, 0, sizeof *o);
      o->file = f; o->lokey = o->hikey = o->root = 36 + (pn - 1); o->lovel = 0; o->hivel = 127;
      o->pad = (int32_t)(pn - 1); o->pcol = drum_colour(pt);
      pad_name(oa, pt, kn, o->name);
    }
    if (!nz) { skipped(sc, &m, kn, LIT("none of its pads is here")); continue; }
    int32_t c0 = z[0].pcol, c1 = c0;
    for (int i = 0; i < nz; i++) if (z[i].pcol != c0) { c1 = z[i].pcol; break; }
    sound(sc, &m, kn, 1, GLOW_CAT_DRUMS, LIT(""), desc, (uint32_t)c0, (uint32_t)c1, z, nz);
  }
  pack_done(sc, &m, pack, GLOW_PACK_KITS);
  drop(oa); drop(pa);
}

/* ---- any .sfz ------------------------------------------------------------------------------------------------------ */
static void sfz_sounds(glow_scan *sc, const int *list, int n, str zip_name)
{
  arena *oa = &sc->one;
  making m;
  memset(&m, 0, sizeof m);
  for (int i = 0; i < n; i++) {
    int nz = 0, has_release = 0; double release = 0;
    drop(oa);
    str name = base_of(name_of(sc, list[i]));
    if (endsi(name, LIT(".sfz"))) name.n -= 4;
    glow_pzone *z = sfz_zones(sc, oa, list[i], (tuning){ 0, 0 }, &nz, &has_release, &release);
    if (!nz) { skipped(sc, &m, name, LIT("its samples are not in the zip")); continue; }
    glow_psound *s = sound(sc, &m, name, 0, guess_cat(oa, name, LIT("")), LIT(""), LIT(""), 0x7199ffu, 0x6fe6ffu, z, nz);
    s->has_release = has_release; s->release = release;
  }
  pack_done(sc, &m, zip_name, GLOW_PACK_SFZ);
  drop(oa);
}

/* a zip's packs: its NOISE packs (one a manifest), its folders of rendered kits, and the .sfz files outside both */
glow_scan *glow_scan_zip(const glow_zip *z, const char *zip_name, const char **why)
{
  glow_scan *sc = (glow_scan *)calloc(1, sizeof *sc);
  if (why) *why = 0;
  if (!sc) { if (why) *why = "no memory"; return 0; }
  sc->z = z; sc->keep.out = sc->pack.out = sc->one.out = &sc->out;
  int code = setjmp(sc->out);
  if (code) { if (why) *why = code == 1 ? "no memory" : sc->why; glow_scan_free(sc); return 0; }
  int total = glow_zip_count(z), nloose = 0, nman = 0;
  list_by_id(sc, "glowsets.txt", &sc->sets); list_by_id(sc, "glowtables.txt", &sc->tables);
  list_needs(sc);
  list_modules(sc);
  for (int i = 0; i < total; i++) if (endsi(name_of(sc, i), LIT(".manifest"))) { nman++; noise_pack(sc, i); }
  for (int i = 0; i < total; i++) if (eqi(base_of(name_of(sc, i)), LIT("renders.json"))) rendered_kits(sc, i, cstr(zip_name));
  int *loose = (int *)get(&sc->pack, (size_t)(total ? total : 1) * sizeof *loose);
  str *mdir = (str *)get(&sc->pack, (size_t)(nman ? nman : 1) * sizeof *mdir);
  for (int i = 0, k = 0; i < total; i++) if (endsi(name_of(sc, i), LIT(".manifest"))) mdir[k++] = dir_of(name_of(sc, i));
  for (int i = 0; i < total; i++) {
    str n = name_of(sc, i); int k;
    if (!endsi(n, LIT(".sfz"))) continue;
    for (k = 0; k < nman; k++) if (starts(n, mdir[k])) break;
    if (k == nman) loose[nloose++] = i;
  }
  if (nloose) sfz_sounds(sc, loose, nloose, cstr(zip_name));
  /* presets of SOLO's and TRIO's that no pack lists: a pack of the zip's name, each by its file's */
  making pre;
  memset(&pre, 0, sizeof pre);
  for (int i = 0; i < total; i++) {
    str n = name_of(sc, i); int k;
    if (!OWN_SYNTH(n) || starts(base_of(n), LIT("._"))) continue;
    for (k = 0; k < nman; k++) if (starts(n, mdir[k])) break;
    if (k < nman) continue;
    str name = base_of(n);
    name.n -= 8;
    glow_psound *s = sound(sc, &pre, name, 0, letters_cat(&sc->one, name), LIT(""), dir_of(n), 0xff8a3du, 0xff3d9au, 0, 0);
    s->preset = i; s->page = "a preset that no pack lists";
  }
  if (pre.n) {                                               /* (two packs of one id would hide each other's sounds) */
    str id = cstr(zip_name); int k;
    for (k = 0; k < sc->npacks && !eqi(cstr(sc->packs[k].id), id); k++) {}
    pack_done(sc, &pre, k < sc->npacks ? join(&sc->keep, id, LIT(" "), LIT("presets")) : id, GLOW_PACK_NOISE);
  }
  drop(&sc->pack); drop(&sc->one);
  return sc;
}
int glow_scan_packs(const glow_scan *s) { return s->npacks; }
const glow_ppack *glow_scan_pack(const glow_scan *s, int i) { return &s->packs[i]; }
void glow_scan_free(glow_scan *s)
{
  if (!s) return;
  drop(&s->keep); drop(&s->pack); drop(&s->one);
  free(s);
}

/* ---- a sound into a slot ------------------------------------------------------------------------------------------- */
typedef struct { int has; double ls, le; } loop_t;
typedef struct { uint8_t known; uint32_t ch; double frames; } meta;
typedef struct { const glow_zip *z; meta *all; int total; uint8_t *head; } metas;

static double off_of(const glow_pzone *z) { return truthy(z->off) ? z->off : 0; }   /* z.off || 0 */
/* a zone's loop in a file that holds `frames`, or none when it has none or it does not fit. Many sample sets give
   loop_end as the file's length, one past its last frame: that loop ends at the file's end. */
static loop_t loop_in(const glow_pzone *z, double frames)
{
  loop_t L = { 0, 0, 0 };
  if (!z->has_loop) return L;
  double off = jmax(0, jmin(frames, off_of(z))), end = z->has_end ? jmin(frames, z->end + 1) : frames, le = z->le;
  if (le > end && le <= end + 2) le = end;
  if (z->ls < off || le <= z->ls + 1 || le > end) return L;
  L.has = 1; L.ls = z->ls; L.le = le;
  return L;
}
/* a zone's frames of a file that holds `frames` (its offset, end, loop and cap as cut() takes them) */
static double zone_frames(const glow_pzone *z, double frames)
{
  double off = jmax(0, jmin(frames, off_of(z)));
  loop_t L = loop_in(z, frames);
  double end = L.has ? L.le : z->has_end ? jmin(frames, z->end + 1) : frames, n = jmax(0, end - off);
  return truthy(z->cap) && !L.has ? jmin(n, z->cap) : n;
}
static int head_info(const glow_zip *z, int f, uint8_t *head, glow_ainfo *ai)   /* (head: 65536 bytes of room; a FLAC says it all in the first few) */
{
  size_t n = glow_zip_head(z, f, head, 4096);
  if (n && glow_audio_info(head, n, ai)) return 1;
  n = n < 4096 ? 0 : glow_zip_head(z, f, head, 65536);
  return n && glow_audio_info(head, n, ai);
}
/* a file's frames and channels from its first bytes (one whose header does not say counts as 10 s of stereo) */
static const meta *meta_of(metas *ms, int f)
{
  static const meta none = { 2, 2, 441000 };
  if (f < 0 || f >= ms->total) return &none;
  meta *m = &ms->all[f];
  if (!m->known) {
    glow_ainfo ai;
    *m = none;
    if (head_info(ms->z, f, ms->head, &ai)) { m->known = 1; m->ch = ai.ch; m->frames = (double)ai.frames; }
  }
  return m;
}
#define SAME(x, y) ((x) == (y) || ((x) != (x) && (y) != (y)))
static int key_same(const glow_pzone *a, const glow_pzone *b)   /* the same frames of the same file: one sample */
{
  return a->file == b->file && SAME(off_of(a), off_of(b)) && a->has_end == b->has_end && (!a->has_end || SAME(a->end, b->end))
    && a->has_loop == b->has_loop && (!a->has_loop || (SAME(a->ls, b->ls) && SAME(a->le, b->le)));
}
static void firsts(const glow_pzone *zs, int n, uint8_t *first)   /* first[i]: zone i is the first that plays its sample */
{
  for (int i = 0; i < n; i++) {
    first[i] = 1;
    for (int j = 0; j < i && first[i]; j++) if (first[j] && key_same(&zs[j], &zs[i])) first[i] = 0;
  }
}
static double pcm_bytes(const glow_pzone *zs, int n, const uint8_t *first, metas *ms, int mono)
{
  double sum = 0;
  for (int i = 0; i < n; i++) if (first[i]) {
    const meta *m = meta_of(ms, zs[i].file);
    sum += zone_frames(&zs[i], m->frames) * (mono ? 1 : m->ch < 2 ? m->ch : 2) * 2;
  }
  return sum;
}
static int firm_layer(glow_pzone *zs, int n)        /* the zones a firm touch plays, for every touch: how many */
{
  int k = 0;
  for (int i = 0; i < n; i++) if (zs[i].lovel <= 100 && zs[i].hivel >= 100) zs[k++] = zs[i];
  if (!k) k = n;
  for (int i = 0; i < k; i++) { zs[i].lovel = 0; zs[i].hivel = 127; }
  return k;
}
static double capped(glow_pzone *zs, int n, const uint8_t *first, metas *ms, int mono, double cap)
{
  for (int i = 0; i < n; i++) zs[i].cap = cap;
  return pcm_bytes(zs, n, first, ms, mono);
}
int glow_pack_plan(const glow_zip *z, const glow_psound *s, double budget, glow_plan *out)
{
  int n = s->nz, firm = 0, mono = 0;
  double cap = 0;
  metas ms = { z, 0, glow_zip_count(z), 0 };
  glow_pzone *zs = (glow_pzone *)malloc((size_t)(n > 0 ? n : 1) * sizeof *zs);
  uint8_t *first = (uint8_t *)malloc((size_t)(n > 0 ? n : 1));
  memset(out, 0, sizeof *out);
  ms.all = (meta *)calloc((size_t)(ms.total > 0 ? ms.total : 1), sizeof *ms.all);
  ms.head = (uint8_t *)malloc(65536);
  if (!zs || !first || !ms.all || !ms.head || n < 0) { free(zs); free(first); free(ms.all); free(ms.head); return 0; }
  for (int i = 0; i < n; i++) { zs[i] = s->zones[i]; zs[i].cap = 0; }
  if (n > 512) { n = firm_layer(zs, n); if (n > 512) n = 512; firm = 1; }
  firsts(zs, n, first);
  if (pcm_bytes(zs, n, first, &ms, 0) > budget) {
    int layered = 0;
    mono = 1;
    for (int i = 0; i < n; i++) if (zs[i].lovel > 0 || zs[i].hivel < 127) layered = 1;
    if (pcm_bytes(zs, n, first, &ms, 1) > budget && !firm && layered) { n = firm_layer(zs, n); firm = 1; firsts(zs, n, first); }
  }
  if (pcm_bytes(zs, n, first, &ms, mono) > budget) {  /* long notes that do not loop shortened: half a second at the least */
    double lo = 22050, hi = 0;
    for (int i = 0; i < n; i++) hi = jmax(hi, zone_frames(&zs[i], meta_of(&ms, zs[i].file)->frames));
    if (capped(zs, n, first, &ms, mono, lo) <= budget) {
      for (int turn = 0; turn < 64 && hi - lo > 4410; turn++) {
        double mid = (double)(to_int32(lo + hi) >> 1);
        if (capped(zs, n, first, &ms, mono, mid) <= budget) lo = mid; else hi = mid;
      }
      cap = lo;
    }
    for (int i = 0; i < n; i++) zs[i].cap = cap;
  }
  out->bytes = pcm_bytes(zs, n, first, &ms, mono);
  out->zones = zs; out->nz = n; out->mono = mono; out->firm = firm; out->cap = cap; out->fits = out->bytes <= budget;
  free(first); free(ms.all); free(ms.head);
  return 1;
}

static int16_t pcm16(double v) { return v != v ? 0 : v > 32767 ? 32767 : v < -32768 ? -32768 : (int16_t)jround(v); }
/* a zone's part of a decoded file into sample k of the sound, as 16-bit PCM (two channels at most, or the two as one)
   with its loop; a note that does not loop and is longer than its cap ends there, faded */
static int cut(glow_sound *snd, int k, const glow_audio *ab, const glow_pzone *z, int mono)
{
  double len = (double)ab->frames;
  uint32_t src = ab->ch < 2 ? ab->ch : 2, ch = mono ? 1 : src;
  double off = jmax(0, jmin(len, off_of(z)));
  loop_t L = loop_in(z, len);
  double end = L.has ? L.le : z->has_end ? jmin(len, z->end + 1) : len;    /* (past a loop's end is never heard) */
  if (!L.has && truthy(z->cap) && end - off > z->cap) end = off + z->cap;
  double frames = jmax(0, end - off);
  double fade = !L.has && truthy(z->cap) && frames == z->cap ? jmin(11025, (double)(to_int32(frames) >> 2)) : 0;
  double ls = L.has ? L.ls - off : 0, le = L.has ? L.le - off : 0;
  /* whole frames from here: a file's own numbers are. What an .sfz gets wrong is held to what the file has. */
  if (!(frames >= 0)) frames = 0;
  uint64_t o = (uint64_t)off, nf = frames < len ? (uint64_t)frames : ab->frames;
  if (nf > ab->frames - o) nf = ab->frames - o;
  if (nf > 0x7fffffffu || !(ls >= 0 && le >= 0 && le <= 2147483647.0)) return 0;
  int16_t *d = glow_sound_sample(snd, k, (uint32_t)nf, ch, ab->rate, (uint32_t)ls, (uint32_t)le);
  if (!d) return 0;
  const float *x = ab->x + o * ab->ch;
  for (uint64_t i = 0; i < nf; i++) {
    double g = fade != 0 && (double)i >= frames - fade ? (frames - (double)i) / fade : 1;
    if (ch == 1 && src == 2) d[i] = pcm16(((double)x[2 * i] + (double)x[2 * i + 1]) * 16383.5 * g);
    else for (uint32_t c = 0; c < ch; c++) d[i * ch + c] = pcm16((double)x[i * ab->ch + c] * 32767 * g);
  }
  return 1;
}

/* ---- the engine's sound (app/ag_bank.h agb_sound and agb_zone, as tools/bank/agb.mjs writes them) ------------------ */
static void ascii(uint8_t *o, str t, size_t n)      /* a name in capitals, what is not plain ASCII a space, n letters */
{
  char u[16];
  size_t k = upper_units(t, u, n < sizeof u ? n : sizeof u);
  for (size_t i = 0; i < n; i++) o[i] = i < k ? (uint8_t)(u[i] >= ' ' && u[i] <= '~' ? u[i] : ' ') : 0;
}
static void put32(uint8_t *o, uint32_t v) { o[0] = (uint8_t)v; o[1] = (uint8_t)(v >> 8); o[2] = (uint8_t)(v >> 16); o[3] = (uint8_t)(v >> 24); }
/* The five dimensions as ROLI's own presets mostly wire them (STRIKE level and brightness, PRESS swell and vibrato,
   SLIDE the filter, LIFT the release) and three macros named for what they do; in the middle each leaves the sound as
   it was made (library.js melodicSound and kitSound). */
static void record(uint8_t b[GLOW_SOUND_BYTES], const glow_psound *s, double gain)
{
  enum { STRIKE, PRESS, SLIDE, LIFT, M1, M2, M3, CUT = 1, DRIVE = 9, VIB = 12, ATK = 16, REL = 18 };
  static const int8_t RM[8][4] = { { STRIKE, CUT, 0, 28 }, { PRESS, CUT, 0, 22 }, { PRESS, VIB, 1, 18 }, { SLIDE, CUT, 0, 25 },
    { LIFT, REL, 0, -50 }, { M1, CUT, 0, 35 }, { M2, ATK, 0, 100 }, { M3, REL, 0, 70 } };
  static const int8_t RK[6][4] = { { STRIKE, CUT, 0, 20 }, { PRESS, DRIVE, 0, 30 }, { SLIDE, CUT, 0, 25 }, { M1, CUT, 0, 40 },
    { M2, DRIVE, 0, 50 }, { M3, REL, 0, -90 } };
  static const char *const MM[3] = { "TONE", "SWELL", "RELEASE" }, *const MK[3] = { "TONE", "PUNCH", "LENGTH" };
  int kit = s->kit != 0, pad = s->cat == GLOW_CAT_PAD;
  double r = jmin(4, jmax(0.08, s->has_release ? s->release : pad ? 1.2 : 0.4));
  /* cut res ktrk drive, a d s r, a2 d2 s2 r2, e2cut lrate lvib lcut, gain cho dly rev */
  const double fm[20] = { 118, 0.1, 0.25, 0, 0.002, 1, 1, r, 0.002, 0.5, 0, 0.3, 0, 0, 0, 0, gain, pad ? 0.3 : 0.15, 0.15, pad ? 0.45 : 0.3 };
  const double fk[20] = { 132, 0, 0, 0, 0.0005, 1, 1, 8, 0.001, 0.5, 0, 0.3, 0, 0, 0, 0, gain, 0, 0.05, 0.12 };
  memset(b, 0, GLOW_SOUND_BYTES);
  ascii(b, cstr(s->name), 15);
  b[16] = (uint8_t)(kit ? GLOW_CAT_DRUMS : s->cat); b[17] = (uint8_t)kit; b[20] = 1;   /* (18 mono, 19 oct, 21 lshape: 0) */
  put32(b + 28, s->col[0] & 0xffffffu); put32(b + 32, s->col[1] & 0xffffffu);
  for (int m = 0; m < 3; m++) ascii(b + 36 + 12 * m, cstr(kit ? MK[m] : MM[m]), 11);
  for (int i = 0; i < 20; i++) { float f = (float)(kit ? fk[i] : fm[i]); uint32_t u; memcpy(&u, &f, 4); put32(b + 72 + 4 * i, u); }
  for (int i = 0; i < (kit ? 6 : 8); i++) memcpy(b + 152 + 4 * i, kit ? RK[i] : RM[i], 4);
}
static void pack_zones(uint8_t *zb, const glow_pzone *zs, int n, const int *at)
{
  for (int i = 0; i < n; i++) {
    uint8_t *o = zb + GLOW_ZONE_BYTES * i;
    const glow_pzone *z = &zs[i];
    int32_t c = z->pcol == GLOW_NONE ? 0x373744 : z->pcol;
    o[0] = (uint8_t)clampi(z->lokey, 0, 127); o[1] = (uint8_t)clampi(z->hikey, 0, 127); o[2] = (uint8_t)clampi(jround(z->root), 0, 127);
    o[3] = (uint8_t)clampi(z->lovel, 0, 127); o[4] = (uint8_t)clampi(z->hivel, 0, 127);
    o[6] = (uint8_t)(int8_t)clampi(jround(truthy(z->tune) ? z->tune : 0), -128, 127);
    o[7] = (uint8_t)(int8_t)clampi(jround(4 * (truthy(z->vol) ? z->vol : 0)), -128, 127);
    o[8] = (uint8_t)at[i]; o[9] = (uint8_t)(at[i] >> 8);
    o[10] = (uint8_t)(c >> 16); o[11] = (uint8_t)(c >> 8); o[12] = (uint8_t)c;
    ascii(o + 16, cstr(z->name), 8);
  }
}

static double loudness_of(const glow_sound *snd, int k)
{
  uint32_t fr, ch, rate, ls, le;
  const int16_t *d = glow_sound_pcm(snd, k, &fr, &ch, &rate, &ls, &le);
  return d ? glow_loudness(d, fr, ch, rate) : -200;
}
/* ---- a synth voice ------------------------------------------------------------------------------------------------- */
/* its record: what the preset's reader wrote (the filter, the envelopes, the LFO, the routes, the macros' names), with
   the sound's name, kind and colours, and its level */
static void voice_record(uint8_t b[GLOW_SOUND_BYTES], const glow_psound *s, double gain)
{
  float g = (float)gain; uint32_t u;
  memcpy(b, s->voice->sound, GLOW_SOUND_BYTES);
  ascii(b, cstr(s->name), 15); b[15] = 0;
  b[16] = (uint8_t)s->cat; b[17] = 0;
  put32(b + 28, s->col[0] & 0xffffffu); put32(b + 32, s->col[1] & 0xffffffu);
  memcpy(&u, &g, 4); put32(b + 72 + 4 * 16, u);
}
/* How loud a voice is, no sample can say: so it is played once where nobody hears it. An engine that is free (the
   apps keep one for this) plays middle C with a firm touch that goes on pressing, dry, at a quarter of its level so
   that nothing is held back at the output, as long as its attack takes and a second more; its loudest 400 ms are
   measured as a sample's are. 1 and *lufs (what it would measure at its full level), or 0: no engine is free. */
enum { PE_SELECT = 3 };                               /* (app/ag_play.h: the track to select) */
#define VOICE_RATE 48000
static int voice_loudness(const glow_psound *s, double *lufs)
{
  static const glow_config cfg = { (float)VOICE_RATE, 0, 0 };
  uint8_t rec[GLOW_SOUND_BYTES];
  float atk, zero = 0, l[128], r[128];
  voice_record(rec, s, 0.25);
  memcpy(rec + 72 + 4 * 17, &zero, 4); memcpy(rec + 72 + 4 * 18, &zero, 4); memcpy(rec + 72 + 4 * 19, &zero, 4);   /* (no chorus, echo or room) */
  memcpy(&atk, rec + 72 + 4 * 4, 4);
  if (!(atk >= 0)) atk = 0;
  uint32_t frames = (uint32_t)((atk > 8 ? 8 : atk) * 1.5 * VOICE_RATE) + VOICE_RATE + VOICE_RATE / 2, at = 0;
  frames -= frames % 128u;
  int16_t *d = (int16_t *)malloc((size_t)frames * 2 * sizeof *d);
  glow *g = d ? glow_open(&cfg) : 0;
  glow_sound *snd = g ? glow_sound_synth(rec, s->voice->synth) : 0;
  if (!snd || !glow_put(g, 0, snd)) { if (g) glow_close(g); free(d); return 0; }   /* (glow_put frees what it refuses) */
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, 0, 0);
  glow_set(g, GS_SOUND, 0, (float)glow_names_of(g)->g_builtin_count());
  glow_render(g, l, r, 128, 0);
  glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x91, 60, 100);
  glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0xD1, 64, 0);
  for (; at < frames; at += 128) {
    glow_render(g, l, r, 128, 0);
    for (int i = 0; i < 128; i++) { d[2 * (at + (uint32_t)i)] = pcm16((double)l[i] * 32767); d[2 * (at + (uint32_t)i) + 1] = pcm16((double)r[i] * 32767); }
  }
  glow_close(g);
  double lu = glow_loudness(d, frames, 2, VOICE_RATE);          /* (which hears a sound's first four seconds) */
  if (frames > 4u * VOICE_RATE) lu = jmax(lu, glow_loudness(d + 2 * (size_t)(frames - 4u * VOICE_RATE), 4u * VOICE_RATE, 2, VOICE_RATE));
  *lufs = lu + 12.0412;
  free(d);
  return 1;
}
/* A sampled sound whose sample measures -11 LUFS comes out of that same engine, played the same way, at VOICE_LEVEL
   (test/packtest.c holds the two against each other): a voice is brought there. With no engine to ask, the level of
   a usual voice (two oscillators through a filter half open). */
#define VOICE_LEVEL (-13.8)
#define VOICE_USUAL 0.7
static glow_sound *voice_prepare(const glow_psound *s, glow_made *made, const char **why)
{
  uint8_t rec[GLOW_SOUND_BYTES];
  double lu = 0, gain = VOICE_USUAL;
  int measured = voice_loudness(s, &lu);
  if (measured) gain = jmin(4, jmax(0.05, pow(10, (VOICE_LEVEL - lu) / 20)));
  if (!(gain == gain)) gain = VOICE_USUAL;
  voice_record(rec, s, gain);
  glow_sound *snd = glow_sound_synth(rec, s->voice->synth);
  if (!snd) { if (why) *why = "no memory"; return 0; }
  if (made) {
    made->lufs = measured ? lu - VOICE_LEVEL - 11 : -11 - 20 * log10(VOICE_USUAL);   /* (as a sample's measure would read) */
    made->gain = gain; made->measured = measured;
    memcpy(made->sound, rec, sizeof rec);
  }
  return snd;
}

/* A sound decoded for the engine. One file is decoded at a time and cut into its zones' samples straight away. How
   loud: a melodic sound's middle zone (a firm touch), a kit's loudest pad, to -11 / -12 LUFS as the FM-1's banks. */
glow_sound *glow_pack_prepare(const glow_zip *z, const glow_psound *s, double budget, glow_decoder decode, void *ctx,
                              glow_made *made, const char **why)
{
  const char *w = 0;
  glow_sound *snd = 0;
  glow_plan plan;
  int *at = 0, *rep = 0, nz, ns = 0;
  double *loud = 0, lu, gain;
  uint8_t *zb = 0, *done = 0, rec[GLOW_SOUND_BYTES];
  if (made) memset(made, 0, sizeof *made);
  if (why) *why = 0;
  if (s->voice) return voice_prepare(s, made, why);
  if (s->nz < 1) { if (why) *why = s->page ? "a sound for the Equator2 engine" : "a sound without a sample"; return 0; }
  if (!glow_pack_plan(z, s, budget, &plan)) { if (why) *why = "no memory"; return 0; }
  nz = plan.nz;
  if (!plan.fits) { w = "its samples are larger than a sound may be"; goto out; }
  at = (int *)malloc((size_t)nz * sizeof *at); rep = (int *)malloc((size_t)nz * sizeof *rep);
  loud = (double *)malloc((size_t)nz * sizeof *loud); zb = (uint8_t *)calloc((size_t)nz, GLOW_ZONE_BYTES); done = (uint8_t *)calloc((size_t)nz, 1);
  if (!at || !rep || !loud || !zb || !done) { w = "no memory"; goto out; }
  for (int i = 0; i < nz; i++) {                      /* a sample for each part of a file that is played */
    int j;
    for (j = 0; j < i; j++) if (key_same(&plan.zones[j], &plan.zones[i])) break;
    if (j < i) at[i] = at[j]; else { at[i] = ns; rep[ns++] = i; }
  }
  pack_zones(zb, plan.zones, nz, at);
  record(rec, s, 1);
  snd = glow_sound_new(rec, zb, nz, ns);
  if (!snd) { w = "no memory"; goto out; }
  for (int k = 0; k < ns; k++) {
    if (done[k]) continue;
    int f = plan.zones[rep[k]].file, ok;
    size_t n = 0; void *own = 0; const char *dw = 0;
    glow_audio ab;
    const uint8_t *b = glow_zip_bytes(z, f, &n, &own, &dw);
    if (!b) { w = dw ? dw : "a sample that does not unpack"; goto out; }
    memset(&ab, 0, sizeof ab);
    ok = glow_audio_decode(b, n, &ab, &dw);
    if (!ok && decode) {
      memset(&ab, 0, sizeof ab);
      ok = decode(ctx, glow_zip_name(z, f), b, n, &ab) && ab.x && (ab.ch == 1 || ab.ch == 2);
      if (!ok) { free(ab.x); dw = "a sample that could not be decoded"; }
    }
    free(own);
    if (!ok) { w = dw ? dw : "a sample that could not be decoded"; goto out; }
    for (int q = k; q < ns; q++) if (!done[q] && plan.zones[rep[q]].file == f) {
      if (!cut(snd, q, &ab, &plan.zones[rep[q]], plan.mono)) { glow_audio_free(&ab); w = "a sample that does not fit its file"; goto out; }
      done[q] = 1;
    }
    glow_audio_free(&ab);
  }
  if (s->kit) {
    lu = -200;
    for (int k = 0; k < ns; k++) loud[k] = loudness_of(snd, k);
    for (int i = 0; i < nz; i++) lu = jmax(lu, loud[at[i]] + (truthy(plan.zones[i].vol) ? plan.zones[i].vol : 0));
  } else {
    int any = 0, mid = -1;
    for (int i = 0; i < nz; i++) if (plan.zones[i].lovel <= 100 && plan.zones[i].hivel >= 100) any = 1;
    for (int i = 0; i < nz; i++) {
      if (any && !(plan.zones[i].lovel <= 100 && plan.zones[i].hivel >= 100)) continue;
      if (mid < 0 || fabs(plan.zones[i].root - 60) < fabs(plan.zones[mid].root - 60)) mid = i;
    }
    lu = loudness_of(snd, at[mid]) + (truthy(plan.zones[mid].vol) ? plan.zones[mid].vol : 0);
  }
  gain = jmin(8, pow(10, ((s->kit ? -12 : -11) - lu) / 20));
  record(rec, s, gain);
  glow_sound_describe(snd, rec);
  if (made) {
    made->nz = nz; made->ns = ns; made->mono = plan.mono; made->firm = plan.firm; made->cap = plan.cap;
    made->bytes = glow_sound_bytes(snd); made->lufs = lu; made->gain = gain;
    memcpy(made->sound, rec, sizeof rec);
  }
out:
  if (w) { glow_sound_free(snd); snd = 0; if (why) *why = w; }
  free(plan.zones); free(at); free(rep); free(loud); free(zb); free(done);
  return snd;
}

const char *glow_scan_need(const glow_scan *s, const char *id)
{
  int k = by_id(&s->needs, id, strlen(id));
  return k < 0 ? 0 : s->need[k];
}
int glow_scan_has(const glow_scan *s, const char *id, int table) { return by_id(table ? &s->tables : &s->sets, id, strlen(id)) >= 0; }

/* ---- a sample set, whole -------------------------------------------------------------------------------------------- */
/* (set first: the two are one address; a scan of its own holds its texts and its lists, so the caller's is only read) */
typedef struct { glow_samples set; glow_scan sc; } whole;

static int32_t midi(double v, int32_t none) { return v == v ? clampi(jround(v), 0, 127) : none; }
static uint32_t frame_of(double v, uint32_t most) { return !(v > 0) ? 0 : v >= (double)most ? most : (uint32_t)v; }
glow_samples *glow_samples_open(const glow_scan *s, const char *uuid, const char **why)
{
  whole *w = (whole *)calloc(1, sizeof *w);
  if (why) *why = 0;
  if (!w) { if (why) *why = "no memory"; return 0; }
  glow_scan *sc = &w->sc;
  sc->z = s->z; sc->keep.out = sc->pack.out = sc->one.out = &sc->out;
  int code = setjmp(sc->out);
  if (code) { if (why) *why = code == 1 ? "no memory" : sc->why; glow_samples_free(&w->set); return 0; }
  int sfz = by_id(&s->sets, uuid, strlen(uuid)), nr = 0, total = glow_zip_count(s->z), nz = 0, ns = 0;
  if (sfz < 0) { if (why) *why = "a sample set that is not in this zip"; glow_samples_free(&w->set); return 0; }
  region *r = parse_sfz(&sc->one, text_of(sc, &sc->one, sfz), dir_of(name_of(sc, sfz)), &nr);
  glow_szone *z = (glow_szone *)get(&sc->keep, (size_t)(nr ? nr : 1) * sizeof *z);
  glow_ssample *m = (glow_ssample *)get(&sc->keep, (size_t)(nr ? nr : 1) * sizeof *m);
  int *at = (int *)get(&sc->one, (size_t)(total ? total : 1) * sizeof *at);   /* an entry -> its sample + 1 (-1: no good) */
  uint8_t *head = (uint8_t *)get(&sc->one, 65536);
  memset(at, 0, (size_t)(total ? total : 1) * sizeof *at);
  for (int i = 0; i < nr; i++) {
    int f = has(sc, r[i].sample);
    if (f < 0 || at[f] < 0) continue;
    if (!at[f]) {
      glow_ainfo ai;
      if (!head_info(s->z, f, head, &ai) || ai.ch < 1 || ai.frames < 1 || ai.frames > 0x7fffffffu) { at[f] = -1; continue; }
      glow_ssample *o = &m[ns];
      memset(o, 0, sizeof *o);
      o->file = f; o->rate = ai.rate; o->ch = ai.ch < 2 ? 1 : 2; o->frames = (uint32_t)ai.frames;
      w->set.bytes += (uint64_t)o->frames * o->ch * 2;
      at[f] = ++ns;
    }
    glow_szone *o = &z[nz];
    uint32_t n = m[at[f] - 1].frames;
    memset(o, 0, sizeof *o);
    o->sample = at[f] - 1;
    o->lokey = midi(r[i].lokey, 0); o->hikey = midi(r[i].hikey, 127); o->lovel = midi(r[i].lovel, 0); o->hivel = midi(r[i].hivel, 127);
    o->root = r[i].root == r[i].root ? r[i].root : 60;
    o->tune = truthy(r[i].tune) ? r[i].tune : 0; o->vol = truthy(r[i].volume) ? r[i].volume : 0; o->pan = truthy(r[i].pan) ? r[i].pan : 0;
    o->seq = clampi(r[i].seq, 1, 9999); o->seq_of = clampi(r[i].seq_of, o->seq, 9999);
    o->start = frame_of(r[i].offset, n); o->end = r[i].has_end ? frame_of(r[i].end + 1, n) : n;
    if (o->end <= o->start) continue;                 /* (nothing of it is played) */
    if (r[i].has_loop) {
      uint32_t ls = frame_of(r[i].ls, n), le = frame_of(r[i].le, o->end);   /* (one that gives the file's length ends with the file) */
      if (ls >= o->start && le > ls + 1) { o->loop = 1; o->ls = ls; o->le = le; }
    }
    nz++;
  }
  drop(&sc->one);
  if (!nz) { if (why) *why = "its .sfz names no sample that is here"; glow_samples_free(&w->set); return 0; }
  w->set.nz = nz; w->set.ns = ns; w->set.zones = z; w->set.samples = m;
  return &w->set;
}
int glow_samples_decode(glow_samples *set, int k, const char **why)
{
  size_t n = 0; void *own = 0;
  glow_audio ab;
  if (why) *why = 0;
  if (k < 0 || k >= set->ns) { if (why) *why = "not a sample of this set"; return 0; }
  glow_ssample *m = &set->samples[k];
  if (m->pcm[0]) return 1;
  const uint8_t *b = glow_zip_bytes(((whole *)(void *)set)->sc.z, m->file, &n, &own, why);
  if (!b) return 0;
  memset(&ab, 0, sizeof ab);
  int ok = glow_audio_decode(b, n, &ab, why);
  free(own);
  if (!ok) return 0;
  int16_t *d = ab.ch == m->ch ? (int16_t *)calloc((size_t)m->frames, m->ch * sizeof *d) : 0;
  if (!d) { if (why) *why = ab.ch == m->ch ? "no memory" : "a sound file whose header makes no sense"; glow_audio_free(&ab); return 0; }
  uint64_t have = ab.frames < m->frames ? ab.frames : m->frames;
  for (uint32_t c = 0; c < m->ch; c++) for (uint64_t i = 0; i < have; i++) d[(uint64_t)c * m->frames + i] = pcm16((double)ab.x[i * ab.ch + c] * 32768);
  glow_audio_free(&ab);
  m->pcm[1] = m->ch == 2 ? d + m->frames : d;
  m->pcm[0] = d;
  return 1;
}
void glow_samples_undo(glow_samples *set, int k)
{
  if (k < 0 || k >= set->ns) return;
  free((void *)(uintptr_t)set->samples[k].pcm[0]);
  set->samples[k].pcm[0] = set->samples[k].pcm[1] = 0;
}
uint64_t glow_samples_size(const glow_samples *set, int k)
{
  return k < 0 || k >= set->ns ? 0 : glow_zip_size(((const whole *)(const void *)set)->sc.z, set->samples[k].file);
}
void glow_samples_free(glow_samples *set)
{
  if (!set) return;
  whole *w = (whole *)(void *)set;
  for (int i = 0; i < set->ns; i++) free((void *)(uintptr_t)set->samples[i].pcm[0]);
  drop(&w->sc.keep); drop(&w->sc.one);
  free(w);
}

/* ---- a wavetable ---------------------------------------------------------------------------------------------------- */
glow_table *glow_table_open(const glow_scan *s, const char *id, const char **why)
{
  int f = by_id(&s->tables, id, strlen(id));
  size_t n = 0; void *own = 0;
  glow_audio ab;
  glow_table *t = 0;
  if (why) *why = 0;
  if (f < 0) { if (why) *why = "a wavetable that is not in this zip"; return 0; }
  const uint8_t *b = glow_zip_bytes(s->z, f, &n, &own, why);
  if (!b) return 0;
  memset(&ab, 0, sizeof ab);
  int ok = glow_audio_decode(b, n, &ab, why);
  free(own);
  if (!ok) return 0;
  if (ab.ch != 1 || !ab.frames || ab.frames % GLOW_CYCLE || ab.frames / GLOW_CYCLE > 4096) { if (why) *why = "a wavetable that is not whole waves of 2048 samples"; }
  else if (!(t = (glow_table *)malloc(sizeof *t + (size_t)ab.frames * sizeof(int16_t)))) { if (why) *why = "no memory"; }
  else {
    int16_t *d = (int16_t *)(void *)(t + 1);            /* (in one piece with it) */
    for (uint64_t i = 0; i < ab.frames; i++) d[i] = pcm16((double)ab.x[i] * 32768);
    t->cycles = (int32_t)(ab.frames / GLOW_CYCLE); t->pcm = d;
  }
  glow_audio_free(&ab);
  return t;
}
void glow_table_free(glow_table *t) { free(t); }
