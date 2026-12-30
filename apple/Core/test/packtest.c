/* GlowCore's tests – the native pack reader against the pages' own (test/packgold.mjs is the judge).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 *   packtest DIR            DIR is what `node packgold.mjs DIR` made: made-up zips and sound files, and expect.txt, what
 *                           the pages' code answers for each. Every "> ..." line there is done here in C, and what comes
 *                           of it must be the lines under it: to the letter, but for a line that starts with ~, whose
 *                           number may differ in its last bits. Then a sound of those packs goes into an engine and is
 *                           played, and a file this reader cannot decode goes through a host's decoder. Every zip is
 *                           read twice: in memory, and by a function as the apps read theirs (which may fail: `lame`).
 *   packtest DIR fuzz N     the same zips and sound files, each damaged N different ways (bytes changed, cut short):
 *                           whatever they hold, reading them must end, and touch no memory that is not its own
 *                           (run.sh asan is where that shows)
 *   packtest DIR real FOLDER   a person's own packs: DIR/expect.txt is what `node packgold.mjs DIR real FOLDER` wrote of
 *                           the zips in FOLDER, which are read here and compared in the same way. Nothing is played and
 *                           nothing written (test/real.sh does both halves; with test/nocopies.c the program needs no
 *                           engine, and so builds for a Windows PC too).
 * No sound of anybody's is here: all of it is made up by packgold.mjs, and a person's own stay where they are. */
#include "glow_packs.h"
#include "glow_preset.h"
enum { PE_SELECT = 3 };                              /* (app/ag_play.h: the track to select) */
#include <complex.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
/* a sound this reader has of its own (a synth voice, or one for TROPIC): a page leaves it out */
#define OWN(s) ((s)->voice != 0 || (s)->page != 0)
#define PT_PI 3.14159265358979323846
#ifdef _WIN32
#include <windows.h>
#include <wchar.h>
#undef near      /* (windows.h's; a check here is called so) */
#endif

static int fails = 0;
#define OK(c, ...) do { int ok_ = (c); printf("%s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

/* ---- lines ---------------------------------------------------------------------------------------------------------- */
typedef struct { char **l; int n, cap; } lines;
static void add(lines *ls, const char *s, size_t n)
{
  if (ls->n == ls->cap) { ls->cap = ls->cap ? ls->cap * 2 : 1024; ls->l = (char **)realloc(ls->l, (size_t)ls->cap * sizeof *ls->l); }
  char *c = (char *)malloc(n + 1);
  if (!ls->l || !c) { fprintf(stderr, "packtest: no memory\n"); exit(2); }
  memcpy(c, s, n); c[n] = 0;
  ls->l[ls->n++] = c;
}
static void drop(lines *ls) { for (int i = 0; i < ls->n; i++) free(ls->l[i]); ls->n = 0; }
static lines got;
static char *linebuf; static size_t linecap, linelen;
static void put(const char *s, size_t n)
{
  if (linelen + n + 1 > linecap) { linecap = (linelen + n + 1) * 2; linebuf = (char *)realloc(linebuf, linecap); if (!linebuf) exit(2); }
  memcpy(linebuf + linelen, s, n); linelen += n;
}
static void say(const char *fmt, ...)               /* a piece of the line being made */
{
  char b[512]; va_list ap;
  va_start(ap, fmt); int n = vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
  put(b, (size_t)(n < (int)sizeof b ? n : (int)sizeof b - 1));
}
static void end(void) { add(&got, linebuf ? linebuf : "", linelen); linelen = 0; }
static void quoted(const char *s)                   /* as packgold.mjs q() */
{
  if (linelen) put(" ", 1);
  put("\"", 1);
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    if (*p == '\\' || *p == '"') { put("\\", 1); put((const char *)p, 1); }
    else if (*p < 0x20 || *p == 0x7f) say("\\x%02x", *p);
    else put((const char *)p, 1);
  }
  put("\"", 1);
}
static void num(double v)                           /* as packgold.mjs num() */
{
  uint64_t u;
  if (v != v) say(" nan");
  else if (v == floor(v) && fabs(v) < 9007199254740992.0) say(" %lld", (long long)v);
  else { memcpy(&u, &v, 8); say(" x%016llx", (unsigned long long)u); }
}
static void opt(int has, double v) { if (has) num(v); else say(" -"); }
static void hash(const void *p, size_t n)
{
  const uint8_t *b = (const uint8_t *)p;
  uint32_t h1 = 0x811c9dc5u, h2 = 0x01234567u;
  for (size_t i = 0; i < n; i++) { h1 = (h1 ^ b[i]) * 0x01000193u; h2 = (h2 + b[i]) * 0x5bd1e995u; h2 ^= h2 >> 15; }
  say(" %08x%08x", h1, h2);
}
static char *unquote(const char *s, const char **after)   /* a "..." of a command line */
{
  char *o = (char *)malloc(strlen(s) + 1); size_t n = 0;
  if (*s == '"') s++;
  for (; *s && *s != '"'; s++) {
    if (*s == '\\' && s[1] == 'x') { unsigned v = 0; sscanf(s + 2, "%2x", &v); o[n++] = (char)v; s += 3; }
    else { if (*s == '\\') s++; o[n++] = *s; }
  }
  o[n] = 0;
  if (after) *after = *s ? s + 1 : s;
  return o;
}
static FILE *opened(const char *dir, const char *name)
{
  char path[1024];
  snprintf(path, sizeof path, "%s/%s", dir, name);
#ifdef _WIN32
  wchar_t wide[1024];                                /* (the judge's names are UTF-8; Windows' own fopen is not) */
  return MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 1024) ? _wfopen(wide, L"rb") : 0;
#else
  return fopen(path, "rb");
#endif
}
static uint8_t *slurp(const char *dir, const char *name, size_t *n)
{
  FILE *f = opened(dir, name);
  if (!f) return 0;
  fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
  uint8_t *b = (uint8_t *)malloc((size_t)sz + 1);
  *n = b ? fread(b, 1, (size_t)sz, f) : 0;
  fclose(f);
  return b;
}
static int same(const char *a, const char *b)       /* two lines: the same, or a ~ line's numbers as good as the same */
{
  if (a[0] != '~' || b[0] != '~') return !strcmp(a, b);
  const char *va = strrchr(a, ' '), *vb = strrchr(b, ' ');
  if (!va || !vb || va - a != vb - b || strncmp(a, b, (size_t)(va - a))) return 0;
  double x = strtod(va, 0), y = strtod(vb, 0), big = fabs(x) > fabs(y) ? fabs(x) : fabs(y);
  return (x != x && y != y) || x == y || fabs(x - y) <= 1e-9 * (big > 1 ? big : 1);
}

/* ---- what a "> ..." line asks for ------------------------------------------------------------------------------------ */
static uint8_t *zbytes; static size_t zn; static glow_zip *zip; static glow_scan *scan;
/* the same zip again, read by a function and not in memory; of a person's own packs, which may be larger than a
   program reads in one piece, the only way they are read */
typedef struct { const uint8_t *b; FILE *f; uint64_t n; long asked, past, fail_at; } source;   /* fail_at: the read that fails (0: none does) */
static source src; static glow_zip *zip2;
static int src_read(void *ctx, uint64_t at, void *into, size_t n)
{
  source *s = (source *)ctx;
  s->asked++;
  if (s->fail_at && s->asked >= s->fail_at) return 0;
  if (at > s->n || n > s->n - at) { s->past++; return 0; }
  if (s->b) { memcpy(into, s->b + at, n); return 1; }
#ifdef _WIN32
  return !_fseeki64(s->f, (long long)at, SEEK_SET) && fread(into, 1, n, s->f) == n;
#else
  return !fseek(s->f, (long)at, SEEK_SET) && fread(into, 1, n, s->f) == n;
#endif
}
static void zip_shut(void)
{
  glow_scan_free(scan); scan = 0; glow_zip_close(zip); zip = 0; glow_zip_close(zip2); zip2 = 0; free(zbytes); zbytes = 0;
  if (src.f) fclose(src.f);
  memset(&src, 0, sizeof src);
}
/* the zip read by a function (zip2) holds what the one in memory does: the same entries, bytes and first bytes, each in
   memory of its own, and the same packs. Said only when it is not so: the page has no such line. */
static void as_read(const char *stem)
{
  const char *why = 0, *bad = 0;
  uint8_t h1[5000], h2[5000];
  zip2 = glow_zip_open_read(src_read, &src, src.n, &why);
  if (!zip2 || glow_zip_count(zip2) != glow_zip_count(zip)) { say("read by a function it does not open"); end(); return; }
  for (int i = 0; i < glow_zip_count(zip) && !bad; i++) {
    size_t n1 = 0, n2 = 0; void *o1 = 0, *o2 = 0; const char *w1 = 0, *w2 = 0;
    const uint8_t *a = glow_zip_bytes(zip, i, &n1, &o1, &w1), *b = glow_zip_bytes(zip2, i, &n2, &o2, &w2);
    if (strcmp(glow_zip_name(zip, i), glow_zip_name(zip2, i)) || !a != !b || n1 != n2 || (a && memcmp(a, b, n1)) || (b && o2 != (const void *)b)) bad = "bytes";
    if (!a && (!w1 || !w2 || strcmp(w1, w2))) bad = "why";
    n1 = glow_zip_head(zip, i, h1, sizeof h1); n2 = glow_zip_head(zip2, i, h2, sizeof h2);
    if (n1 != n2 || memcmp(h1, h2, n1)) bad = "first bytes";
    free(o1); free(o2);
  }
  glow_scan *s2 = glow_scan_zip(zip2, stem, &why);
  if (!s2 != !scan || (s2 && glow_scan_packs(s2) != glow_scan_packs(scan))) bad = "packs";
  for (int i = 0; s2 && !bad && i < glow_scan_packs(s2); i++) {
    const glow_ppack *a = glow_scan_pack(scan, i), *b = glow_scan_pack(s2, i);
    if (strcmp(a->id, b->id) || a->nsounds != b->nsounds || a->nskipped != b->nskipped) bad = "packs";
    for (int k = 0; !bad && k < a->nsounds; k++) if (strcmp(a->sounds[k].id, b->sounds[k].id) || a->sounds[k].nz != b->sounds[k].nz) bad = "sounds";
  }
  glow_scan_free(s2);
  if (src.past) bad = "length";
  if (bad) { say("read by a function its %s differ", bad); end(); }
}

static void do_zip(const char *dir, const char *name, int real)
{
  const char *why = 0;
  char stem[256];
  zip_shut();
  if (real) {
    src.f = opened(dir, name);
    if (!src.f) { say("the file is not there"); end(); return; }
#ifdef _WIN32
    _fseeki64(src.f, 0, SEEK_END); src.n = (uint64_t)_ftelli64(src.f);
#else
    fseek(src.f, 0, SEEK_END); src.n = (uint64_t)ftell(src.f);
#endif
    zip = glow_zip_open_read(src_read, &src, src.n, &why);
  } else {
    zbytes = slurp(dir, name, &zn);
    if (!zbytes) { say("the file is not there"); end(); return; }
    src.b = zbytes; src.n = zn;
    zip = glow_zip_open(zbytes, zn, &why);
  }
  if (!zip) {
    const char *w2 = why;
    if (!real) glow_zip_close(glow_zip_open_read(src_read, &src, src.n, &w2));
    say("no"); quoted(why ? why : ""); if (!w2 || strcmp(why, w2)) quoted("(read by a function: another why)"); end(); return;
  }
  say("entries %d", glow_zip_count(zip)); end();
  for (int i = 0; i < glow_zip_count(zip); i++) {
    size_t n = 0; void *own = 0;
    const uint8_t *b = glow_zip_bytes(zip, i, &n, &own, &why);
    say("entry"); quoted(glow_zip_name(zip, i));
    if (b) { say(" %zu", n); hash(b, n); } else say(" bad");
    end();
    free(own);
  }
  snprintf(stem, sizeof stem, "%s", name);
  size_t sl = strlen(stem);
  if (sl > 4 && stem[sl - 4] == '.' && (stem[sl - 3] | 32) == 'z' && (stem[sl - 2] | 32) == 'i' && (stem[sl - 1] | 32) == 'p') stem[sl - 4] = 0;
  scan = glow_scan_zip(zip, stem, &why);
  if (!real) as_read(stem);
  if (!scan) { say("scan fails"); end(); return; }
  say("packs %d", glow_scan_packs(scan)); end();
  for (int pi = 0; pi < glow_scan_packs(scan); pi++) {
    static const char *const KIND[3] = { "noise", "kits", "sfz" };
    const glow_ppack *p = glow_scan_pack(scan, pi);
    /* a synth voice is this reader's own: a page leaves the sound out, so here it is said as the page says it */
    int voices = 0;
    for (int si = 0; si < p->nsounds; si++) voices += OWN(&p->sounds[si]);
    say("pack"); quoted(p->id); quoted(p->name); say(" %s %d %d", KIND[p->kind], p->nsounds - voices, p->nskipped + voices); end();
    for (int si = 0; si < p->nsounds; si++) {
      const glow_psound *s = &p->sounds[si];
      if (OWN(s)) continue;
      say("sound"); quoted(s->id); quoted(s->pack); quoted(s->name); say(" %d %d %06x %06x", s->kit, s->cat, s->col[0], s->col[1]);
      quoted(s->tags); quoted(s->desc); opt(s->has_release, s->release); say(" %d", s->nz); end();
      for (int k = 0; k < s->nz; k++) {
        const glow_pzone *z = &s->zones[k];
        say("zone"); quoted(glow_zip_name(zip, z->file));
        num(z->lokey); num(z->hikey); num(z->root); num(z->lovel); num(z->hivel); num(z->tune); num(z->vol); num(z->off != z->off ? 0 : z->off);
        opt(z->has_end, z->end); opt(z->has_loop, z->ls); opt(z->has_loop, z->le);
        if (z->pad == GLOW_NONE) say(" -"); else say(" %d", z->pad);
        if (z->pcol == GLOW_NONE) say(" -"); else say(" %06x", (unsigned)z->pcol);
        quoted(z->name); end();
      }
    }
    for (int k = 0, si = 0; k < p->nskipped || si < p->nsounds;) {   /* (in the pack's order, as a page lists them) */
      while (si < p->nsounds && !OWN(&p->sounds[si])) si++;
      if (si < p->nsounds && (k >= p->nskipped || p->sounds[si].at < p->skipped[k].at)) { say("skip"); quoted(p->sounds[si].given); quoted(p->sounds[si].page ? p->sounds[si].page : "a synth sound (no samples)"); end(); si++; }
      else if (k < p->nskipped) { say("skip"); quoted(p->skipped[k].name); quoted(p->skipped[k].why); end(); k++; }
    }
  }
}
static const glow_psound *sound_at(int pi, int si)      /* a pack's sound as a page counts them: the synth voices left out */
{
  if (!scan || pi < 0 || pi >= glow_scan_packs(scan)) return 0;
  const glow_ppack *p = glow_scan_pack(scan, pi);
  for (int i = 0; si >= 0 && i < p->nsounds; i++) if (!OWN(&p->sounds[i]) && !si--) return &p->sounds[i];
  return 0;
}
static void do_prepare(int pi, int si, double budget)
{
  static int turn;
  const glow_zip *z = zip2 && turn++ % 2 ? zip2 : zip;  /* (by turns the zip in memory and the one read by a function) */
  const glow_psound *s = sound_at(pi, si);
  glow_plan plan; glow_made made; const char *why = 0;
  if (!s || !glow_pack_plan(z, s, budget, &plan)) { say("no such sound"); end(); return; }
  say("plan %d %d %d", plan.nz, plan.mono, plan.firm); num(plan.cap); num(plan.bytes); say(" %d", plan.fits); end();
  free(plan.zones);
  glow_sound *snd = glow_pack_prepare(z, s, budget, 0, 0, &made, &why);
  if (!snd) { say("fails"); end(); return; }
  uint8_t rec[GLOW_SOUND_BYTES]; int nz = 0; float g;
  const uint8_t *zb = glow_sound_zones(snd, &nz);
  memcpy(rec, glow_sound_record(snd), sizeof rec);
  memcpy(&g, rec + 136, 4); memset(rec + 136, 0, 4);
  say("made %d %d %llu", made.nz, made.ns, (unsigned long long)made.bytes); end();
  say("~ lufs %.17g", made.lufs); end();
  say("~ gain %.17g", made.gain); end();
  say("record "); for (int i = 0; i < GLOW_SOUND_BYTES; i++) say("%02x", rec[i]); end();
  say("zones "); for (int i = 0; i < nz * GLOW_ZONE_BYTES; i++) say("%02x", zb[i]); end();
  for (int i = 0; i < glow_sound_samples(snd); i++) {
    uint32_t fr, ch, rate, ls, le;
    const int16_t *d = glow_sound_pcm(snd, i, &fr, &ch, &rate, &ls, &le);
    say("pcm %d %u %u %u %u %u", i, fr, rate, ls, le, ch); hash(d, (size_t)fr * ch * 2); end();
  }
  if (g != (float)made.gain || memcmp(rec, made.sound, 136) || nz != made.nz || glow_sound_samples(snd) != made.ns || glow_sound_bytes(snd) != made.bytes) {
    say("what it says it made is not what it made"); end();
  }
  glow_sound_free(snd);
}
static void do_audio(const char *dir, const char *name)
{
  size_t n = 0; glow_ainfo ai; glow_audio a; const char *why = 0;
  uint8_t *b = slurp(dir, name, &n);
  if (!b) { say("the file is not there"); end(); return; }
  if (glow_audio_info(b, n < 65536 ? n : 65536, &ai)) say("info %u %llu %u %u", ai.rate, (unsigned long long)ai.frames, ai.ch, ai.bits); else say("info none");
  end();
  if (!glow_audio_decode(b, n, &a, &why)) say("fails");
  else { say("audio %u %u %llu", a.rate, a.ch, (unsigned long long)a.frames); hash(a.x, (size_t)a.frames * a.ch * sizeof(float)); glow_audio_free(&a); }
  end();
  free(b);
}

/* ---- the judge's lines, a command at a time --------------------------------------------------------------------------- */
static int compare(const char *dir, const char *from, int real)   /* from: where the zips and sound files are */
{
  size_t n = 0; lines want = { 0, 0, 0 };
  int shown = 0, tpreps = 0, tmade = 0, trefused = 0, tbad = 0;
  char *text = (char *)slurp(dir, "expect.txt", &n);
  if (!text) { fprintf(stderr, "packtest: %s/expect.txt is not there (node apple/Core/test/packgold.mjs %s)\n", dir, dir); return 0; }
  for (size_t i = 0, j; i < n; i = j + 1) { for (j = i; j < n && text[j] != '\n'; j++) { } add(&want, text + i, j - i); }
  free(text);
  int zips = 0, zok = 0, preps = 0, pbad = 0, made = 0, refused = 0, audios = 0, abad = 0;
  char zname[256] = "";
  for (int i = 0; i < want.n;) {
    const char *c = want.l[i];
    int j = i + 1, bad = -1;
    while (j < want.n && strncmp(want.l[j], "> ", 2)) j++;
    drop(&got);
    if (!strncmp(c, "> zip ", 6)) { char *nm = unquote(c + 6, 0); snprintf(zname, sizeof zname, "%s", nm); do_zip(from, nm, real); free(nm); }
    else if (!strncmp(c, "> prepare ", 10)) { int pi = 0, si = 0; double budget = 0; sscanf(c + 10, "%d %d %lf", &pi, &si, &budget); do_prepare(pi, si, budget); }
    else if (!strncmp(c, "> audio ", 8)) { char *nm = unquote(c + 8, 0); do_audio(from, nm); free(nm); }
    else if (strncmp(c, "> ", 2)) { printf("FAIL expect.txt begins with something that is not a command: %s\n", c); fails++; break; }
    for (int k = 0; k < got.n || k < j - i - 1; k++) if (k >= got.n || k >= j - i - 1 || !same(got.l[k], want.l[i + 1 + k])) { bad = k; break; }
    if (bad >= 0 && real && ++shown > 40) fails++;    /* (of a person's hundreds of sounds, the first forty are enough to say) */
    else if (bad >= 0) {
      const char *w = bad < j - i - 1 ? want.l[i + 1 + bad] : "(nothing more)", *g = bad < got.n ? got.l[bad] : "(nothing more)";
      size_t d = 0;
      while (w[d] && w[d] == g[d]) d++;
      printf("FAIL %s%s%s: line %d of %d is not the page's (from letter %zu)\n       page: %.400s\n       here: %.400s\n", c + 2, c[2] == 'p' ? " of " : "", c[2] == 'p' ? zname : "",
             bad + 1, j - i - 1, d, w + (d > 60 ? d - 60 : 0), g + (d > 60 ? d - 60 : 0));
      fails++;
    }
    if (c[2] == 'z') {
      if (zips && preps) OK(!pbad, "     its sounds made ready %d times (the page's budget and smaller ones): %d as the page makes them, to the last bit of every sample; %d not made (too large, or a sample that does not read), as on the page",
                            preps, made - pbad, refused);
      preps = pbad = made = refused = 0;
      zips++; zok += bad < 0;
      if (bad < 0) printf("ok   %s: read as the page reads it (%d lines: its entries, packs, sounds, zones and what is left out)\n", c + 6, j - i - 1);
    } else if (c[2] == 'p') {
      preps++; pbad += bad >= 0; tpreps++; tbad += bad >= 0;
      if (got.n && !strcmp(got.l[got.n - 1], "fails")) refused++, trefused++; else made++, tmade++;
    }
    else { audios++; abad += bad >= 0; }
    i = j;
  }
  if (preps) OK(!pbad, "     its sounds made ready %d times: %d as the page makes them, %d not made", preps, made - pbad, refused);
  OK(zips > 0 && zok == zips, "%d of %d zips read as the pages read them", zok, zips);
  if (real) OK(tpreps > 0 && !tbad, "their sounds made ready %d times in all: %d as the pages make them, to the last bit of every sample; %d not made, as on the pages; %d differ", tpreps, tmade - tbad, trefused, tbad);
  else OK(audios > 0 && !abad, "%d sound files (FLAC, WAV, AIFF; whole, damaged, cut short) decoded as the pages decode them: %d differ", audios, abad);
  drop(&got); drop(&want); free(want.l);
  return 1;
}

/* ---- a sound of a pack in an engine; a host's decoder ------------------------------------------------------------------ */
static int decoder_calls; static char decoder_name[256];
static int host_decoder(void *ctx, const char *name, const uint8_t *b, size_t n, glow_audio *out)
{
  (void)ctx; (void)b;
  decoder_calls++; snprintf(decoder_name, sizeof decoder_name, "%s", name);
  if (n < 4 || memcmp(b, "OggS", 4)) return 0;
  out->rate = 44100; out->ch = 1; out->frames = 22050;
  out->x = (float *)malloc(22050 * sizeof(float));
  if (!out->x) return 0;
  for (int i = 0; i < 22050; i++) out->x[i] = (float)((i % 100 < 50 ? 0.5 : -0.5) * (1.0 - i / 22050.0));
  return 1;
}
static double play(glow *g, int sound, int note)
{
  static float L[256], R[256];
  double pk = 0;
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, 0, 0); glow_set(g, GS_SOUND, 0, (float)sound);
  glow_render(g, L, R, 128, 0);
  glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x91, (uint8_t)note, 110);
  for (int k = 0; k < 75; k++) { glow_render(g, L, R, 128, 0); for (int i = 0; i < 128; i++) { if (fabs(L[i]) > pk) pk = fabs(L[i]); if (fabs(R[i]) > pk) pk = fabs(R[i]); } }
  glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x81, (uint8_t)note, 0);
  for (int k = 0; k < 40; k++) glow_render(g, L, R, 128, 0);
  return pk;
}
static void plays(const char *dir)
{
  const char *why = 0;
  glow_config cfg = { 48000.0f, 0, 0 };
  glow *g = glow_open(&cfg);
  OK(g != 0, "an engine for the packs' sounds");
  if (!g) return;
  const int B = glow_names_of(g)->g_builtin_count();
  do_zip(dir, "Test Pack.zip", 0); drop(&got);
  const glow_psound *keys = sound_at(0, 0), *kit = sound_at(0, 1);
  glow_made mk, mt;
  glow_sound *a = keys ? glow_pack_prepare(zip, keys, 128.0 * 1048576, 0, 0, &mk, &why) : 0;
  glow_sound *b = kit ? glow_pack_prepare(zip, kit, 128.0 * 1048576, 0, 0, &mt, &why) : 0;
  OK(a && b && glow_put(g, 0, a) && glow_put(g, 1, b), "Test Pack's two sounds made ready and put in slots 1 and 2 (%s; %s)", keys ? keys->name : "?", kit ? kit->name : "?");
  if (a && b) {
    const glow_names *q = glow_names_of(g);
    double p1 = play(g, B, 48), p2 = play(g, B, 72), p3 = play(g, B + 1, 36), p4 = play(g, B + 1, 37);
    OK(!strcmp(q->g_sound_name(B), "SINE KEYS") && !q->g_sound_is_kit(B) && !strcmp(q->g_sound_name(B + 1), "TEST KIT") && q->g_sound_is_kit(B + 1),
       "the engine names them %s and %s, the second a kit", q->g_sound_name(B), q->g_sound_name(B + 1));
    OK(p1 > 0.05 && p2 > 0.05 && p3 > 0.05 && p4 > 0.05 && p1 < 0.9 && p3 < 0.9,
       "and plays them: the keys low and high (peaks %.3f, %.3f, at %.1f LUFS brought up by %.2f), the kit's kick and snare (%.3f, %.3f)", p1, p2, mk.lufs, mk.gain, p3, p4);
  }
  /* a file this reader does not decode: the host's decoder is asked, by the file's name */
  do_zip(dir, "Odd.zip", 0); drop(&got);
  const glow_psound *deaf = 0;
  for (int pi = 0; scan && pi < glow_scan_packs(scan); pi++) for (int si = 0; si < glow_scan_pack(scan, pi)->nsounds; si++)
    if (!strcmp(glow_scan_pack(scan, pi)->sounds[si].name, "Deaf")) deaf = &glow_scan_pack(scan, pi)->sounds[si];
  glow_made md;
  glow_sound *none = deaf ? glow_pack_prepare(zip, deaf, 128.0 * 1048576, 0, 0, 0, &why) : 0;
  OK(deaf && !none && why && *why, "a sound whose sample is no FLAC, WAV or AIFF is not made (%s)", why ? why : "?");
  glow_sound *d = deaf ? glow_pack_prepare(zip, deaf, 128.0 * 1048576, host_decoder, 0, &md, &why) : 0;
  OK(d && decoder_calls == 1 && !strcmp(decoder_name, "Deaf/noise.ogg") && md.ns == 1 && md.bytes == 44100, "with a host's decoder it is: asked once, for %s (%llu bytes of sound)", decoder_name, (unsigned long long)md.bytes);
  if (d) { OK(glow_put(g, 2, d), "and into a slot it goes"); double p = play(g, B + 2, 60); OK(p > 0.05, "where it plays (peak %.3f)", p); }
  zip_shut();
  glow_close(g);
}

/* ---- synth voices: the sounds a page leaves out and this reader plays --------------------------------------------------- */
static float rec_f(const uint8_t *rec, int i) { float v; memcpy(&v, rec + 72 + 4 * i, 4); return v; }       /* (app/ag_bank.h agb_sound) */
static float syn_f(const uint8_t *syn, int i) { float v; memcpy(&v, syn + 4 + 4 * i, 4); return v; }        /* (agb_synth) */
static int route(const uint8_t *rec, int src, int dst)   /* the amount of the route from src to dst, 0: none */
{
  for (int k = 0; k < 8; k++) if (rec[152 + 4 * k] == src && rec[153 + 4 * k] == dst && rec[155 + 4 * k]) return (int8_t)rec[155 + 4 * k];
  return 0;
}
static int near(double a, double b, double tol) { return fabs(a - b) <= tol; }
static const glow_psound *named(const glow_ppack *p, const char *name)
{
  for (int i = 0; i < p->nsounds; i++) if (!strcmp(p->sounds[i].name, name)) return &p->sounds[i];
  return 0;
}
/* how loud a sound comes out of an engine: middle C, a firm touch that presses on, held secs; its loudest 400 ms */
static double level(glow *g, int sound, double secs, double *peak)
{
  static float L[128], R[128];
  uint32_t frames = (uint32_t)(secs * 48000.0); frames -= frames % 128u;
  int16_t *d = (int16_t *)malloc((size_t)frames * 2 * sizeof *d);
  double pk = 0, lu;
  if (!d) return -200;
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, 0, 0); glow_set(g, GS_SOUND, 0, (float)sound);
  glow_render(g, L, R, 128, 0);
  glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x91, 60, 100); glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0xD1, 64, 0);
  for (uint32_t at = 0; at < frames; at += 128) {
    glow_render(g, L, R, 128, 0);
    for (int i = 0; i < 128; i++) {
      double l = L[i], r = R[i];
      if (fabs(l) > pk) pk = fabs(l);
      if (fabs(r) > pk) pk = fabs(r);
      d[2 * (at + (uint32_t)i)] = (int16_t)(l > 1 ? 32767 : l < -1 ? -32767 : l * 32767); d[2 * (at + (uint32_t)i) + 1] = (int16_t)(r > 1 ? 32767 : r < -1 ? -32767 : r * 32767);
    }
  }
  glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x81, 60, 0);
  for (int k = 0; k < 1500; k++) glow_render(g, L, R, 128, 0);          /* (four seconds: its release and its echoes gone) */
  lu = glow_loudness(d, frames, 2, 48000);
  if (frames > 4u * 48000u) { double end = glow_loudness(d + 2 * (size_t)(frames - 4u * 48000u), 4u * 48000u, 2, 48000); if (end > lu) lu = end; }
  free(d);
  if (peak) *peak = pk;
  return lu;
}
/* how bright it is under a pressure: what changes from one frame to the next, beside what is there */
static double bright(glow *g, int sound, int pressure)
{
  static float L[128], R[128];
  double d2 = 0, x2 = 0, last = 0;
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, 0, 0); glow_set(g, GS_SOUND, 0, (float)sound);
  glow_render(g, L, R, 128, 0);
  glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x91, 60, 100); glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0xD1, pressure, 0);
  for (int k = 0; k < 375; k++) {                     /* a second: the last half of it is measured */
    glow_render(g, L, R, 128, 0);
    for (int i = 0; i < 128 && k >= 188; i++) { d2 += ((double)L[i] - last) * ((double)L[i] - last); x2 += (double)L[i] * (double)L[i]; last = L[i]; }
  }
  glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x81, 60, 0);
  for (int k = 0; k < 1500; k++) glow_render(g, L, R, 128, 0);
  return x2 > 0 ? d2 / x2 : 0;
}

/* A preset whose pitch is moved out of all reach (a damaged file) is still read to its end: its reader once never came back. */
static void far_pitch(void)
{
  static const char *const FAR[4] = { "1e6", "1e18", "-1e18", "1e300" };
  uint8_t r[GLOW_SOUND_BYTES], y[GLOW_SYNTH_BYTES];
  int read = 0;
  for (int i = 0; i < 4; i++) {
    char text[512];
    int n = snprintf(text, sizeof text, "<EQUATOR_PRESET><PARAM id=\"OSC 1Enabled\" value=\"1\"/><PARAM id=\"OSC 1Level\" value=\"1\"/><PARAM id=\"OSC 1Dry\" value=\"1\"/>"
      "<CONNECTION source=\"Amp Envelope:0\" dest=\"Oscillator Level:0\" weight=\"1\"/><Macro:0 Value=\"1\"/><CONNECTION source=\"Macro:0\" dest=\"Oscillator Coarse:0\" weight=\"%s\"/></EQUATOR_PRESET>", FAR[i]);
    read += glow_preset_voice(text, (size_t)n, r, y) && y[0] == 1 && (int8_t)r[19] >= -48 && (int8_t)r[19] <= 48;
  }
  OK(read == 4, "a preset with a pitch out of all reach is read to its end (%d of 4), its octave one the engine has", read);
}

static void voices(const char *dir)
{
  enum { W_SINE = 1, W_TRI, W_SAW, F_LAD24 = 6, S_STRIKE = 0, S_PRESS, S_SLIDE, S_LIFT, S_M1, D_CUT = 1, D_FM = 6, D_LEVEL = 8, D_LDEPTH = 15, D_REL = 18 };
  enum { R_CUT, R_A = 4, R_S = 6, R_E2CUT = 12, R_LRATE, R_LVIB, R_GAIN = 16, R_CHO, R_REV = 19, Y_SEMI = 1, Y_DET, Y_MIX, Y_FM, Y_SUB = 6, Y_NOISE, Y_E2FM = 9, Y_LZERO = 16 };
  static const char *const NAMES[7] = { "Glass Sine", "Deep Saw", "Bell FM", "keys 2", "Hiss", "Slow Swell", "Glass Sine 2" };
  const char *why = 0;
  do_zip(dir, "Synth Pack.zip", 0); drop(&got);
  const glow_ppack *p = scan && glow_scan_packs(scan) == 1 ? glow_scan_pack(scan, 0) : 0;
  OK(p && p->nsounds == 8 && p->nskipped == 2, "Synth Pack: %d sounds and %d left out, where a page has 1 and 9", p ? p->nsounds : -1, p ? p->nskipped : -1);
  if (!p || p->nsounds != 8 || p->nskipped != 2) return;
  const glow_psound *v[7], *keys = named(p, "Keys");
  int all = keys && !keys->voice && keys->nz == 1, order = 1;
  for (int i = 0; i < 7; i++) { v[i] = named(p, NAMES[i]); all = all && v[i] && v[i]->voice && v[i]->nz == 0 && !v[i]->kit; }
  for (int i = 0; i + 1 < p->nsounds; i++) order = order && p->sounds[i].at < p->sounds[i + 1].at;
  OK(all, "seven of them are synth voices, each with a name of its own; the eighth is the sampled one");
  if (!all) return;
  OK(order && v[0]->at == 0 && keys->at == 2 && v[5]->at == 7 && p->skipped[0].at == 6 && p->skipped[1].at == 9 && !strcmp(p->skipped[0].name, "Nothing") && !strcmp(p->skipped[1].name, "Torn"),
     "in the pack's own order, the two that are left out counted (nothing of %s is heard; %s does not read)", p->skipped[0].name, p->skipped[1].name);
  OK(!strcmp(v[3]->given, "keys") && !strcmp(v[3]->id, "Synth Pack/keys 2") && !strcmp(v[6]->given, "Glass Sine") && !strcmp(keys->name, "Keys") && !strcmp(keys->id, "Synth Pack/Keys"),
     "a voice named as another sound is NAME 2 (%s, %s); the sampled sound keeps the name a page gives it", v[3]->name, v[6]->name);
  OK(v[0]->cat == GLOW_CAT_KEYS && v[1]->cat == GLOW_CAT_BASS && v[2]->cat == GLOW_CAT_PLUCK && v[3]->cat == GLOW_CAT_PAD && v[4]->cat == GLOW_CAT_FX && v[6]->cat == GLOW_CAT_LEAD,
     "each of the kind its first tag says");
  {
    const uint8_t *r = v[0]->voice->sound, *y = v[0]->voice->synth;
    OK(y[0] == W_SINE && y[1] == 0 && r[20] == 0 && (int8_t)r[19] == 0 && near(rec_f(r, R_A), 0.00238, 5e-5) && near(rec_f(r, R_S), 0.677, 0.01) && route(r, S_STRIKE, D_LEVEL) == -50,
       "Glass Sine: one sine, no filter, the level's envelope as it is heard (up in %.4f s: a straight line through where the written 0.002 s is half way up and nearly up; held at %.3f); its strike makes it no louder (STRIKE to LEVEL %d takes the engine's own away)",
       rec_f(r, R_A), rec_f(r, R_S), route(r, S_STRIKE, D_LEVEL));
    r = v[1]->voice->sound; y = v[1]->voice->synth;
    OK(y[0] == W_SAW && (int8_t)r[19] == -12 && r[20] == F_LAD24 && near(rec_f(r, R_CUT), 71.6, 0.2) && near(rec_f(r, R_E2CUT), 34.4, 0.2) && !strncmp((const char *)r + 36, "BRIGHT", 7),
       "Deep Saw: a saw an octave down through a 24 dB ladder low-pass at note %.1f, which envelope 2 opens by %.1f semitones; its macro is %.11s", rec_f(r, R_CUT), rec_f(r, R_E2CUT), r + 36);
    OK(route(r, S_PRESS, D_CUT) == 48 && route(r, S_M1, D_CUT) == 31 && route(r, S_LIFT, D_REL) == 79 && route(r, S_STRIKE, D_LEVEL) == 17,
       "its routes: PRESS to CUT %d, the macro to CUT %d, LIFT to REL %d, STRIKE to LEVEL %d", route(r, S_PRESS, D_CUT), route(r, S_M1, D_CUT), route(r, S_LIFT, D_REL), route(r, S_STRIKE, D_LEVEL));
    r = v[2]->voice->sound; y = v[2]->voice->synth;
    OK(y[0] == W_SINE && y[1] == W_SINE && near(syn_f(y, Y_SEMI), 12, 1e-6) && near(syn_f(y, Y_MIX), 0, 1e-6) && near(syn_f(y, Y_E2FM), 1.59, 0.02) && route(r, S_PRESS, D_FM) == 80,
       "Bell FM: a sine moved by one an octave up that is not heard itself, as far as the level's envelope has come (%.2f quarter turns), further with pressure (PRESS to FM %d)",
       syn_f(y, Y_E2FM), route(r, S_PRESS, D_FM));
    OK(near(rec_f(r, R_LRATE), 6, 0.01) && near(rec_f(r, R_LVIB), 0.297, 0.005) && near(syn_f(y, Y_LZERO), 1, 0.01) && route(r, S_SLIDE, D_LDEPTH) == 100,
       "its vibrato (%.1f Hz, %.2f semitones) waits for the slide: none of it where the finger comes down, SLIDE to LDEPTH %d", rec_f(r, R_LRATE), rec_f(r, R_LVIB), route(r, S_SLIDE, D_LDEPTH));
    r = v[3]->voice->sound; y = v[3]->voice->synth;
    OK(y[0] == W_SAW && y[1] == W_SAW && near(syn_f(y, Y_DET), 12.4, 0.2) && near(syn_f(y, Y_MIX), 0.5, 0.01) && near(syn_f(y, Y_SUB), 0.225, 0.01) && near(rec_f(r, R_A), 0.95, 0.01)
       && near(rec_f(r, R_CHO), 0.35, 0.01) && near(rec_f(r, R_REV), 0.27, 0.01),
       "keys 2: two saws %.1f cents apart, the third oscillator as the sub, as loud beside the two of them as it was (%.3f), chorus and room", syn_f(y, Y_DET), syn_f(y, Y_SUB));
    y = v[4]->voice->synth;
    OK(y[0] == 0 && y[1] == 0 && near(syn_f(y, Y_NOISE), 1, 1e-6), "Hiss: no oscillator, all noise");
    OK(v[5]->voice->synth[0] == W_TRI && near(rec_f(v[5]->voice->sound, R_A), 4.81, 0.02), "Slow Swell: %.2f s to come up", rec_f(v[5]->voice->sound, R_A));
  }
  /* made ready: no samples, no memory; its level from an engine nobody hears */
  glow_sound *made[8]; glow_made m[8]; glow_plan plan;
  int ready = 1, measured = 1, plans = 1;
  for (int i = 0; i < 8; i++) {
    const glow_psound *s = i < 7 ? v[i] : keys;
    plans = plans && glow_pack_plan(zip, s, 1000, &plan) && (i == 7 || (plan.nz == 0 && plan.bytes == 0 && plan.fits));
    free(plan.zones);
    made[i] = glow_pack_prepare(zip, s, 128.0 * 1048576, 0, 0, &m[i], &why);
    ready = ready && made[i] && glow_sound_is_synth(made[i]) == (i < 7);
    if (i < 7) measured = measured && m[i].measured && m[i].nz == 0 && m[i].ns == 0 && m[i].bytes == 0 && m[i].gain > 0.05 && m[i].gain < 4 && near(rec_f(m[i].sound, R_GAIN), m[i].gain, 1e-6);
  }
  OK(ready && plans, "all eight made ready; a voice asks for no memory at any budget");
  OK(ready && measured && !strncmp((const char *)m[3].sound, "KEYS 2", 7) && m[3].sound[16] == GLOW_CAT_PAD,
     "each voice's level measured on a spare engine (gains %.2f %.2f %.2f %.2f %.2f %.2f %.2f); its record has its name and kind", m[0].gain, m[1].gain, m[2].gain, m[3].gain, m[4].gain, m[5].gain, m[6].gain);
  if (!ready) { for (int i = 0; i < 8; i++) glow_sound_free(made[i]); zip_shut(); return; }
  glow_config cfg = { 48000.0f, 0, 0 };
  glow *g = glow_open(&cfg), *more[16];
  int taken = 0;
  while (taken < 16 && (more[taken] = glow_open(&cfg)) != 0) taken++;   /* (every engine this build has left) */
  OK(g != 0, "an engine to play them");
  if (g) {                                            /* with none to spare: a usual level, and it says so */
    glow_made mu;
    glow_sound *u = glow_pack_prepare(zip, v[0], 0, 0, 0, &mu, &why);
    OK(u && !mu.measured && near(mu.gain, 0.7, 1e-6) && near(rec_f(mu.sound, R_GAIN), 0.7, 1e-6), "with no engine to spare a voice is still made, at a usual level (gain %.2f)", mu.gain);
    glow_sound_free(u);
  }
  while (taken) glow_close(more[--taken]);
  if (g) {
    const glow_names *q = glow_names_of(g);
    const int B = q->g_builtin_count();
    int put = q->g_slots() >= 8, loud = 1, sane = 1, given = 0;
    double lu[8], pk[8];
    glow_set(g, GS_SPACE, 0, 0);                      /* (dry: the levels are of the sounds, not of their echoes) */
    for (; given < 8 && put; given++) put = glow_put(g, given, made[given]);   /* (a sound it refuses, glow_put frees) */
    for (int i = given; i < 8; i++) glow_sound_free(made[i]);
    OK(put && !strcmp(q->g_sound_name(B), "GLASS SINE") && !strcmp(q->g_sound_name(B + 3), "KEYS 2") && !q->g_sound_is_kit(B + 2), "and put in the engine's slots, which names them (%s ... %s)",
       put ? q->g_sound_name(B) : "?", put ? q->g_sound_name(B + 6) : "?");
    if (put) {
      for (int i = 0; i < 8; i++) lu[i] = level(g, B + i, i == 5 ? 8.0 : 2.0, &pk[i]);
      for (int i = 0; i < 7; i++) { loud = loud && near(lu[i], lu[7], i == 3 ? 2.5 : 1.5); sane = sane && pk[i] > 0.05 && pk[i] < 0.95; }
      OK(loud && sane, "every voice plays as loud as the sampled sound beside it (%.1f LUFS): %.1f %.1f %.1f %.1f %.1f %.1f %.1f (peaks %.2f to %.2f)", lu[7], lu[0], lu[1], lu[2], lu[3], lu[4], lu[5], lu[6],
         fmin(fmin(fmin(pk[0], pk[1]), fmin(pk[2], pk[3])), fmin(fmin(pk[4], pk[5]), pk[6])), fmax(fmax(fmax(pk[0], pk[1]), fmax(pk[2], pk[3])), fmax(fmax(pk[4], pk[5]), pk[6])));
      /* what the routes do is heard: pressure opens Deep Saw's filter and deepens Bell FM; the plain sine stays as it is */
      double saw0 = bright(g, B + 1, 0), saw1 = bright(g, B + 1, 127), fm0 = bright(g, B + 2, 0), fm1 = bright(g, B + 2, 127), si0 = bright(g, B, 0), si1 = bright(g, B, 127);
      OK(saw1 > 3 * saw0 && fm1 > 3 * fm0 && si1 < 1.2 * si0 && si1 > 0.8 * si0,
         "pressure brightens Deep Saw %.0f times and Bell FM %.0f times, and leaves Glass Sine as it is (%.2f)", saw1 / saw0, fm1 / fm0, si1 / si0);
      glow_stats st; glow_stats_read(g, &st);
      OK(st.quiet > 48000, "and each ends when its key is let go");
      /* a voice that names a wave the engine does not have is refused, and the slot keeps its sound */
      uint8_t bad[GLOW_SYNTH_BYTES];
      memcpy(bad, v[0]->voice->synth, sizeof bad); bad[0] = 11;
      glow_sound *b = glow_sound_synth(m[0].sound, bad);
      OK(b && !glow_put(g, 0, b) && glow_slot(g, 0) == GLOW_SLOT_PLAYS && play(g, B, 60) > 0.05, "a voice with a wave that is none is refused; the slot plays what it held");
      /* the engine at another rate (a host that changes it): the voices are still in their slots, and play */
      glow_config other = { 44100.0f, 0, 0 };
      OK(glow_reopen(g, &other) && !strcmp(q->g_sound_name(B + 1), "DEEP SAW") && play(g, B + 1, 48) > 0.05 && play(g, B + 4, 60) > 0.05, "at another rate the engine has them still");
    }
    glow_close(g);
  } else for (int i = 0; i < 8; i++) glow_sound_free(made[i]);
  zip_shut();
}

/* ---- synth voices wired in other ways: packgold's "Synth Ways", a preset for each thing the reader has to know ------------ */
/* a note that is down: how loud the last tenth of a second is after secs under a pressure */
static double under(glow *g, int pressure, double secs)
{
  static float L[128], R[128];
  double x2 = 0;
  int n = 0, steps = (int)(secs * 375.0);
  glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0xD1, pressure, 0);
  for (int k = 0; k < steps; k++) {
    glow_render(g, L, R, 128, 0);
    for (int i = 0; i < 128 && k >= steps - 37; i++) { x2 += (double)L[i] * (double)L[i]; n++; }
  }
  return n ? sqrt(x2 / n) : 0;
}
/* how loud the last fiftieth of a second is after secs more */
static double after(glow *g, double secs)
{
  static float L[128], R[128];
  double x2 = 0;
  int n = 0, steps = (int)(secs * 375.0 + 0.5);
  for (int k = 0; k < steps; k++) {
    glow_render(g, L, R, 128, 0);
    for (int i = 0; i < 128 && k >= steps - 8; i++) { x2 += (double)L[i] * (double)L[i]; n++; }
  }
  return n ? sqrt(x2 / n) : 0;
}
/* the pitch (Hz) of the next secs, by where the wave crosses zero going up */
static double pitch_of(glow *g, double secs)
{
  static float L[128], R[128];
  double first = -1, last = -1, prev = 0; long n = 0, at = 0;
  int steps = (int)(secs * 375.0 + 0.5);
  for (int k = 0; k < steps; k++) {
    glow_render(g, L, R, 128, 0);
    for (int i = 0; i < 128; i++, at++) {
      if (at && prev <= 0 && L[i] > 0) { double x = (double)at - 1 + prev / (prev - L[i]); if (first < 0) first = x; last = x; n++; }
      prev = L[i];
    }
  }
  return n > 1 ? (n - 1) * 48000.0 / (last - first) : 0;
}
/* the same after secs with the finger slid to a place (controller 74: 64 is where it came down) */
static double slid(glow *g, int place, double secs)
{
  glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0xB1, 74, place);
  return under(g, 0, secs);
}
static int squared(const uint8_t *rec, int src, int dst)  /* how the route from src to dst takes its source: 0 as it is, 1 squared, 2 to 9 one that waits so many tenths */
{
  for (int k = 0; k < 8; k++) if (rec[152 + 4 * k] == src && rec[153 + 4 * k] == dst && rec[155 + 4 * k]) return rec[154 + 4 * k];
  return 0;
}
/* The four-pole ladder as a formula (app/ag_engine.c LAD_STEP): each pole 1 / (1 + s) with s = j tan(pi f / sr) / tan(pi fc
   / sr), the fourth fed back by 3.96 (0.1 + 0.9 r); heard after the fourth pole (low) or as the input less two poles (high) */
static double ladder_db(int high, double f, double fc, double r, double sr)
{
  double complex s = I * tan(PT_PI * f / sr) / tan(PT_PI * fc / sr), lp = 1 / (1 + s), d = 1 / (1 + 3.96 * (0.1 + 0.9 * r) * lp * lp * lp * lp);
  double complex h = high ? d * (1 - lp) * (1 - lp) : d * lp * lp * lp * lp;
  return 20 * log10(cabs(h) + 1e-12);
}
/* each harmonic of a held note (dB), from a second of it: the strongest within a percent of where it should be */
static int harmonics(glow *g, int sound, int note, double *db, int most)
{
  static float L[128], R[128];
  enum { N = 48000 };
  float *x = (float *)malloc(N * sizeof *x);
  double f0 = 440.0 * pow(2, (note - 69) / 12.0);
  int n = 0;
  if (!x) return 0;
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, 0, 0); glow_set(g, GS_SOUND, 0, (float)sound);
  glow_render(g, L, R, 128, 0);
  glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x91, (uint8_t)note, 100);
  for (int k = 0; k < 150; k++) glow_render(g, L, R, 128, 0);   /* (0.4 s: up and steady) */
  for (int at = 0; at < N; at += 128) { glow_render(g, L, R, 128, 0); memcpy(x + at, L, (size_t)(N - at < 128 ? N - at : 128) * sizeof *x); }
  glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x81, (uint8_t)note, 0);
  for (int k = 0; k < 750; k++) glow_render(g, L, R, 128, 0);
  for (; n < most && (n + 1) * f0 < 12000; n++) {
    double best = 0;
    for (int d = -10; d <= 10; d++) {
      double w = 2 * PT_PI * (n + 1) * f0 * (1 + d * 0.001) / 48000, c = 2 * cos(w), s1 = 0, s2 = 0;
      for (int i = 0; i < N; i++) { double h = 0.5 - 0.5 * cos(2 * PT_PI * i / N), s0 = x[i] * h + c * s1 - s2; s2 = s1; s1 = s0; }
      double m = s1 * s1 + s2 * s2 - c * s1 * s2;
      if (m > best) best = m;
    }
    db[n] = 10 * log10(best + 1e-30);
  }
  free(x);
  return n;
}
/* a note held for `on` seconds out of `secs`, both sides kept (48 kHz) */
static void capture(glow *g, int sound, int note, double on, double secs, float *L, float *R)
{
  static float l[128], r[128];
  int n = (int)(secs * 48000) / 128 * 128, off = (int)(on * 48000);
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, 0, 0); glow_set(g, GS_SOUND, 0, (float)sound);
  glow_render(g, l, r, 128, 0);
  glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x91, (uint8_t)note, 100);
  for (int at = 0; at < n; at += 128) {
    if (at <= off && off < at + 128) glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x81, (uint8_t)note, 0);
    glow_render(g, l, r, 128, 0); memcpy(L + at, l, sizeof l); memcpy(R + at, r, sizeof r);
  }
}
static double rms_at(const float *x, double from, double to)
{
  double e = 0; int a = (int)(from * 48000), b = (int)(to * 48000);
  for (int i = a; i < b; i++) e += (double)x[i] * x[i];
  return sqrt(e / (b - a > 0 ? b - a : 1));
}
static void ways(const char *dir)
{
  enum { W_NONE = 0, W_SINE = 1, W_TRI = 2, W_SAW = 3, F_OFF = 0, F_LP = 1, F_LP24 = 2, F_HP = 4, F_LAD12 = 5, F_LAD24 = 6, F_LHP12 = 7, S_STRIKE = 0, S_PRESS = 1, S_SLIDE = 2, S_LIFT = 3, S_M1 = 4,
         D_CUT = 1, D_RES = 2, D_FINE = 4, D_LEVEL = 8, D_LDEPTH = 15, D_ATK = 16, D_REL = 18, D_E2 = 19, D_SUS = 24 };
  enum { R_CUT, R_RES, R_KTRK, R_A = 4, R_D, R_S, R_R, R_D2 = 9, R_E2CUT = 12, R_LCUT = 15, Y_SEMI = 1, Y_DET, Y_MIX, Y_FM, Y_SPREAD, Y_SUB, Y_NOISE, Y_E2FM = 9, Y_LZERO = 16 };
  enum { WAYS = 53 };
  static const char *const NAMES[WAYS] = { "Two Gates", "Side Door", "Side By Side", "Other Way", "Off Switch", "Ring Bell", "Soft Hiss", "Breath", "Dull Breath",
    "Late Press", "Held Open", "Wobble", "Slide Rel", "Slide Abs", "Other Envelope", "Hold Me", "Two Layers", "Gate", "Once", "Round", "Full", "Late Hold", "Knob Loop",
    "Busy Hands", "Key Scale", "Key Alone", "Either Way", "One Way", "Down Way", "Thick Low", "High Pair", "Faint Bell", "High Up", "Press On", "Bent Down", "Lift Off", "Pitch Drop",
    "Ladder Low", "Ladder High", "No Ladder", "In Time", "Free Time", "Own Echo", "Own Room", "Own Chorus", "Echo Unsent", "SV Low", "SV Low 24", "Echo In Time", "Echo Linked",
    "Echo Steps", "Half Room", "Still Chorus" };
  const uint8_t *r[WAYS], *y[WAYS];
  do_zip(dir, "Synth Ways.zip", 0); drop(&got);
  const glow_ppack *p = scan && glow_scan_packs(scan) == 1 ? glow_scan_pack(scan, 0) : 0;
  int all = p && p->nsounds == WAYS && p->nskipped == 0;
  for (int i = 0; i < WAYS && all; i++) {
    const glow_psound *v = named(p, NAMES[i]);
    all = v && v->voice;
    if (all) { r[i] = v->voice->sound; y[i] = v->voice->synth; }
  }
  OK(all, "Synth Ways: %d sounds, every one a synth voice", p ? p->nsounds : -1);
  if (!all) { zip_shut(); return; }
  OK(r[0][20] == F_LAD12 && near(rec_f(r[0], R_CUT), 55.6, 0.2) && near(rec_f(r[0], R_CUT) + rec_f(r[0], R_E2CUT), 84.26, 0.2),
     "Two Gates: two low-passes one after the other: the engine's is the one envelope 2 opens (note %.1f), and it opens no further than the one behind it stands (%.1f)",
     rec_f(r[0], R_CUT), rec_f(r[0], R_CUT) + rec_f(r[0], R_E2CUT));
  OK(y[1][0] == W_SAW && y[1][1] == W_NONE, "Side Door: one after the other, what is sent to filter 2 alone is not heard");
  OK(r[2][20] == F_OFF, "Side By Side: as much goes round the low-pass as through it: no filter");
  OK(r[3][20] == F_LHP12 && near(rec_f(r[3], R_CUT), 95.72, 0.2), "Other Way: side by side, the louder way's filter is the sound's (a high-pass at note %.1f)", rec_f(r[3], R_CUT));
  OK(y[4][0] == W_SAW && r[4][20] == F_OFF, "Off Switch: a filter that is switched off passes the sound on as it came");
  OK(y[5][0] == W_SINE && y[5][1] == W_SINE && (int8_t)r[5][19] == -12 && near(syn_f(y[5], Y_SEMI), 24, 1e-6) && near(syn_f(y[5], Y_DET), -2.9, 0.2) && near(syn_f(y[5], Y_MIX), 0.279, 0.01),
     "Ring Bell: two sines a twelfth apart that are not heard themselves ring as a tone at their difference, two octaves (%.1f cents) over the sine that is; %.2f of the sound in the body of a note",
     syn_f(y[5], Y_DET), syn_f(y[5], Y_MIX));
  OK(y[6][0] == W_NONE && near(syn_f(y[6], Y_NOISE), 1, 1e-6) && r[6][20] == F_LAD12 && near(rec_f(r[6], R_CUT), 89.99, 0.2),
     "Soft Hiss: noise alone: its own low-pass is the engine's filter (note %.1f)", rec_f(r[6], R_CUT));
  OK(near(syn_f(y[7], Y_NOISE), 0.33, 0.01) && near(syn_f(y[8], Y_NOISE) / syn_f(y[7], Y_NOISE), 0.128, 0.01),
     "Breath: noise beside a saw, into a filter at half of what it is dry (%.2f); behind a low-pass of its own at 282 Hz an eighth of it is left (%.3f)", syn_f(y[7], Y_NOISE), syn_f(y[8], Y_NOISE));
  OK(route(r[9], S_PRESS, D_CUT) == 76 && squared(r[9], S_PRESS, D_CUT) == 6 && near(rec_f(r[9], R_CUT), 61.33, 0.1),
     "Late Press: a pressure that does nothing over its first six tenths opens the filter by a route that waits as long (PRESS to CUT %d, waits %d tenths)",
     route(r[9], S_PRESS, D_CUT), squared(r[9], S_PRESS, D_CUT));
  OK(route(r[10], S_PRESS, D_CUT) == 96 && !squared(r[10], S_PRESS, D_CUT) && near(rec_f(r[10], R_E2CUT), 57.3, 0.1),
     "Held Open: a pressure that holds envelope 2 up holds the filter open (PRESS to CUT %d, as far as the envelope opens it: %.1f semitones)", route(r[10], S_PRESS, D_CUT), rec_f(r[10], R_E2CUT));
  OK(near(rec_f(r[11], R_CUT), 61.33, 0.1) && near(rec_f(r[11], R_LCUT), 22.9, 0.1) && near(syn_f(y[11], Y_LZERO), 1, 1e-6) && route(r[11], S_M1, D_LDEPTH) == 100,
     "Wobble: a wobble that waits for its knob leaves the filter where it stands (note %.1f) until the knob brings it", rec_f(r[11], R_CUT));
  OK(near(rec_f(r[12], R_CUT), 61.33, 0.1) && route(r[12], S_SLIDE, D_CUT) == 57 && near(rec_f(r[13], R_CUT), 78.53, 0.1) && route(r[13], S_SLIDE, D_CUT) == 29,
     "Slide Rel, Slide Abs: a slide counts from where the finger came down unless the preset says otherwise (filter at %.1f, SLIDE to CUT %d); from the key's edge, the filter rests half way (%.1f, %d)",
     rec_f(r[12], R_CUT), route(r[12], S_SLIDE, D_CUT), rec_f(r[13], R_CUT), route(r[13], S_SLIDE, D_CUT));
  /* the level in time: the engine's one envelope is the one whose curve passes where the preset's level does */
  OK(near(rec_f(r[14], R_S), 0, 1e-6) && near(rec_f(r[14], R_D), 0.45, 0.005) && near(rec_f(r[14], R_R), 0.2, 0.005) && abs(y[14][2] - 88) <= 1 && y[14][3] > 64 && y[14][3] < 88,
     "Other Envelope: a level on envelope 2 alone is a pluck of envelope 2's, whatever the first envelope says: it dies away in the envelope's own time (%.3f s), over when that is, by the curve a level is heard by (%d); let go of early, gone in its release's time (%.3f s)",
     rec_f(r[14], R_D), y[14][2], rec_f(r[14], R_R));
  OK(near(rec_f(r[15], R_S), 0, 1e-6) && route(r[15], S_PRESS, D_SUS) == 100 && squared(r[15], S_PRESS, D_SUS) == 1 && route(r[15], S_PRESS, D_LEVEL) == 0,
     "Hold Me: a pluck that pressure holds up: the pressure is on where the level stays (PRESS to SUS %d, squared as a level is heard), not on the level", route(r[15], S_PRESS, D_SUS));
  OK(y[16][0] == W_SINE && y[16][1] == W_SINE && near(syn_f(y[16], Y_SEMI), 12, 1e-6) && near(rec_f(r[16], R_S), 0.5, 0.005) && near(rec_f(r[16], R_D), 0.2, 0.005) && near(syn_f(y[16], Y_MIX), 0.121, 0.005),
     "Two Layers: one that stays and a pluck of another envelope's over it: the level falls to %.2f as fast as the pluck does (%.3f), and little of the pluck is in the body of the note (%.3f)",
     rec_f(r[16], R_S), rec_f(r[16], R_D), syn_f(y[16], Y_MIX));
  OK(near(rec_f(r[17], R_S), 1, 1e-6) && rec_f(r[17], R_A) <= 0.0011 && rec_f(r[17], R_R) <= 0.011, "Gate: a level that no envelope moves is there while the key is down and gone with it (let go %.3f)", rec_f(r[17], R_R));
  OK(near(rec_f(r[18], R_S), 0, 1e-6) && near(rec_f(r[18], R_D), 0.63, 0.03) && y[18][2] > 0 && y[18][2] < 40 && rec_f(r[18], R_R) > 0.4,
     "Once: an envelope that plays its course once does not stay (slowly down to where the others stay, then quickly to nothing: %.2f s in all, by a curve that is slow first, %d), and does not hurry when the key is let go (%.2f)",
     rec_f(r[18], R_D), y[18][2], rec_f(r[18], R_R));
  OK(near(rec_f(r[19], R_S), 0.381, 0.005) && near(rec_f(r[19], R_D), 0.2, 0.01), "Round: one that goes round stays, for the engine, in its middle (%.3f of the level)", rec_f(r[19], R_S));
  OK(near(rec_f(r[20], R_S), 0.677, 0.005) && near(rec_f(r[20], R_D), 0.47, 0.03) && y[20][2] > 0 && y[20][2] < 20 && near(rec_f(r[20], R_A), 0.00119, 5e-5),
     "Full: two envelopes on one level add up, and the level is never more than all of it: up twice as fast (%.4f s), full until one of them has nearly gone, then down at once (%.2f s, by the engine's curve that is slowest first, %d)",
     rec_f(r[20], R_A), rec_f(r[20], R_D), y[20][2]);
  OK(near(rec_f(r[21], R_S), 0, 1e-6) && route(r[21], S_PRESS, D_SUS) == 100 && squared(r[21], S_PRESS, D_SUS) == 7,
     "Late Hold: the same pluck under a pressure that does nothing over its first seven tenths: PRESS to SUS %d, waits %d tenths", route(r[21], S_PRESS, D_SUS), squared(r[21], S_PRESS, D_SUS));
  OK(near(rec_f(r[22], R_S), 0, 1e-6) && route(r[22], S_M1, D_SUS) > 20 && route(r[22], S_M1, D_E2) == 100,
     "Knob Loop: an envelope on the level that waits for its knob is not in the level until the knob brings it: the pluck dies away (stays %.3f), M1 to SUS %d, M1 to E2 %d",
     rec_f(r[22], R_S), route(r[22], S_M1, D_SUS), route(r[22], S_M1, D_E2));
  {
    int lift = 0, m[3] = { 0, 0, 0 }, n = 0;
    for (int k = 0; k < 8; k++) { const uint8_t *q = r[23] + 152 + 4 * k; if (!q[3]) continue; n++; lift |= q[0] == S_LIFT; if (q[0] >= S_M1 && q[0] < S_M1 + 3) m[q[0] - S_M1]++; }
    OK(n == 8 && route(r[23], S_PRESS, D_CUT) && route(r[23], S_PRESS, D_SUS) && route(r[23], S_SLIDE, D_RES) && route(r[23], S_SLIDE, D_FINE) && route(r[23], S_STRIKE, D_LEVEL)
       && m[0] == 1 && m[1] == 1 && m[2] == 1 && !lift,
       "Busy Hands: more wired than there are routes: the playing hand first (PRESS to CUT %d and SUS %d, SLIDE to RES %d and FINE %d, the strike), then a route for each knob (%d %d %d); the lift goes without",
       route(r[23], S_PRESS, D_CUT), route(r[23], S_PRESS, D_SUS), route(r[23], S_SLIDE, D_RES), route(r[23], S_SLIDE, D_FINE), m[0], m[1], m[2]);
  }
  OK(near(rec_f(r[24], R_CUT), 55.6, 0.2) && near(rec_f(r[25], R_CUT), 15.49 + 114.61 * 0.7, 0.2),
     "Key Scale, Key Alone: the key on the filter by a curve that scales (here to half) halves what a knob adds to it (note %.1f), and alone adds itself (%.1f)",
     rec_f(r[24], R_CUT), rec_f(r[25], R_CUT));
  OK(route(r[26], S_SLIDE, D_LEVEL) == 75 && squared(r[26], S_SLIDE, D_LEVEL) == 16 && route(r[27], S_SLIDE, D_LEVEL) == 75 && squared(r[27], S_SLIDE, D_LEVEL) == 32
     && route(r[28], S_SLIDE, D_LEVEL) == 75 && squared(r[28], S_SLIDE, D_LEVEL) == 48,
     "Either Way, One Way, Down Way: a slide by a curve that does the same either way, or works one way only, is a route that takes its source so (SLIDE to LEVEL %d, %d, %d)",
     route(r[26], S_SLIDE, D_LEVEL), route(r[27], S_SLIDE, D_LEVEL), route(r[28], S_SLIDE, D_LEVEL));
  OK(y[29][0] == W_SAW && y[29][1] == W_TRI && near(syn_f(y[29], Y_SEMI), -24, 1e-6) && near(syn_f(y[29], Y_SPREAD), 6.34, 0.05) && near(syn_f(y[29], Y_MIX), 0.4142, 0.005)
     && near(syn_f(y[29], Y_SUB), 0, 1e-6),
     "Thick Low: two saws %.1f cents apart are one oscillator and its partner, the triangle two octaves under them the other (%.0f), as loud beside the pair as it was (mix %.3f)",
     syn_f(y[29], Y_SPREAD), syn_f(y[29], Y_SEMI), syn_f(y[29], Y_MIX));
  OK(y[30][0] == W_SAW && y[30][1] == W_SINE && (int8_t)r[30][19] == 12 && near(syn_f(y[30], Y_SEMI), -12, 1e-6) && near(syn_f(y[30], Y_SPREAD), 12.4, 0.1)
     && near(syn_f(y[30], Y_MIX), 0.564, 0.015),
     "High Pair: a sine and, quieter each, two saws an octave over it: the pair is the first oscillator all the same (spread %.1f), the sine the second (%.0f, mix %.3f)",
     syn_f(y[30], Y_SPREAD), syn_f(y[30], Y_SEMI), syn_f(y[30], Y_MIX));
  OK(y[31][0] == W_SAW && y[31][1] == W_SINE && near(syn_f(y[31], Y_FM), 0, 1e-6) && near(syn_f(y[31], Y_E2FM), 0, 1e-6) && near(syn_f(y[31], Y_MIX), 0.404, 0.01),
     "Faint Bell: a little FM on the quieter oscillator: the louder one is not given up for it (a saw first, the sine beside it at %.3f, no FM)", syn_f(y[31], Y_MIX));
  for (int way = 0; way < 3; way++) {
    const char *why = 0, *name = NAMES[26 + way]; glow_made m;
    glow_sound *snd = glow_pack_prepare(zip, named(p, name), 128.0 * 1048576, 0, 0, &m, &why);
    glow_config cfg = { 48000.0f, 0, 0 };
    glow *g = snd ? glow_open(&cfg) : 0;
    int put = g && glow_put(g, 0, snd);
    if (!put && snd && !g) glow_sound_free(snd);
    OK(put, "%s is made ready and put in a slot", name);
    if (put) {
      static float L[128], R[128];
      glow_set(g, GS_SPACE, 0, 0);
      glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, 0, 0); glow_set(g, GS_SOUND, 0, (float)glow_names_of(g)->g_builtin_count());
      glow_render(g, L, R, 128, 0);
      glow_set(g, GS_LEVEL, 0, 0.2f);                  /* (quietly: the engine's output rounds a loud sound off) */
      glow_render(g, L, R, 128, 0);
      glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0xB1, 74, 64);
      glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x91, 60, 100);
      double a0 = slid(g, 64, 0.4), up = slid(g, 127, 0.4), a1 = slid(g, 64, 0.4), dn = slid(g, 0, 0.4);
      glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x81, 60, 0);
      OK(a0 > 0.01 && near(a1 / a0, 1, 0.05) && near(up / a0, way == 2 ? 1 : 4, way == 2 ? 0.05 : 0.4) && near(dn / a0, way == 1 ? 1 : 4, way == 1 ? 0.05 : 0.4),
         "%s on an engine: the finger where it came down %.3f, slid up %.3f, back %.3f, slid down %.3f", name, a0, up, a1, dn);
    }
    if (g) glow_close(g);
  }
  /* envelopes that are bent, and a release the lift makes */
  {
    double rel = rec_f(r[35], R_R) * pow(2, 4 * 0.5 * route(r[35], S_LIFT, D_REL) / 100.0);
    OK(y[34][2] >= 250 && rec_f(r[34], R_D) > 0.3 && rec_f(r[34], R_D) < 0.4 && near(rec_f(r[34], R_D2), 0.45, 0.005) && y[34][76] == 151,
       "Bent Down: a fall bent as far as it goes is steep first and ever slower, yet over on time: the engine's steepest curve (%d) over most of the envelope's time (%.3f of 0.45 s); the filter's envelope, bent half as far, over its whole time (%.3f s) by the curve the original has (%d)",
       y[34][2], rec_f(r[34], R_D), rec_f(r[34], R_D2), y[34][76]);
    OK(near(syn_f(y[36], 8), 12, 1e-6) && near(rec_f(r[36], R_D2), 1, 0.005) && y[36][76] == 64,
       "Pitch Drop: envelope 2 on the pitch takes it down an octave (%.1f semitones) in a straight line (%d) over its whole time (%.3f s)", syn_f(y[36], 8), y[36][76], rec_f(r[36], R_D2));
    OK(route(r[35], S_LIFT, D_REL) > 0 && near(rel, 0.45, 0.03) && abs(y[35][3] - 88) <= 1,
       "Lift Off: a release that only the finger's lift makes is read at a lift neither quick nor slow (%.3f s there, LIFT to REL %d), over on time by the curve a level is heard by (%d)",
       rel, route(r[35], S_LIFT, D_REL), y[35][3]);
  }
  /* on an engine: a fall and a release are over when the preset's envelope is, and half way through its time the
     level is where a level is heard at half (a third of it), not where a straight line or the engine's own fall has it */
  for (int which = 0; which < 5; which++) {
    const char *why = 0, *name = which == 4 ? "Lift Off" : which == 3 ? "Bent Down" : which == 2 ? "Once" : which ? "Either Way" : "Other Envelope"; glow_made m;
    glow_sound *snd = glow_pack_prepare(zip, named(p, name), 128.0 * 1048576, 0, 0, &m, &why);
    glow_config cfg = { 48000.0f, 0, 0 };
    glow *g = snd ? glow_open(&cfg) : 0;
    int put = g && glow_put(g, 0, snd);
    if (!put && snd && !g) glow_sound_free(snd);
    OK(put, "%s is made ready and put in a slot", name);
    if (put) {
      static float L[128], R[128];
      glow_set(g, GS_SPACE, 0, 0);
      glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, 0, 0); glow_set(g, GS_SOUND, 0, (float)glow_names_of(g)->g_builtin_count());
      glow_render(g, L, R, 128, 0);
      glow_set(g, GS_LEVEL, 0, 0.2f);
      after(g, 0.3);                                   /* (the track's level takes a moment to get there) */
      glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0xB1, 74, 64);
      glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x91, 60, 100);
      if (!which) {
        double a0 = after(g, 0.025), a1 = after(g, 0.2125), a2 = after(g, 0.25);   /* (at 0.015, 0.2275 and 0.4775 s, each the middle of its fiftieth) */
        glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x81, 60, 64);
        OK(a0 > 0.005 && near(a1 / a0, 0.345, 0.04) && a2 < 0.001 * a0,
           "Other Envelope on an engine: struck %.4f; half way through the envelope's time %.4f (%.2f of it); as the envelope ends %.6f", a0, a1, a1 / a0, a2);
      } else if (which == 1) {
        double a0 = after(g, 0.3);
        glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x81, 60, 64);
        double a1 = after(g, 0.11), a2 = after(g, 0.12);                            /* (0.1 and 0.22 s after the key) */
        OK(a0 > 0.005 && a1 > 0.3 * a0 && a1 < 0.5 * a0 && a2 < 0.001 * a0,
           "Either Way on an engine: held %.4f; half way through the release %.4f (%.2f of it); as the release ends %.6f", a0, a1, a1 / a0, a2);
      } else if (which == 2) {
        double a0 = after(g, 0.025), a1 = after(g, 0.295), a2 = after(g, 0.35);     /* (at 0.015, 0.31 and 0.66 s) */
        glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x81, 60, 64);
        OK(a0 > 0.005 && a1 > 0.7 * a0 && a1 < 0.92 * a0 && a2 < 0.001 * a0,
           "Once on an engine: struck %.4f; half way through its course still %.4f (%.2f of it: slow first); as its course ends %.6f", a0, a1, a1 / a0, a2);
      } else if (which == 3) {
        double a0 = after(g, 0.0225), a1 = after(g, 0.045), a2 = after(g, 0.4);     /* (at 0.0125, 0.0575 and 0.4575 s) */
        glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x81, 60, 64);
        OK(a0 > 0.003 && near(a1 / a0, 0.25, 0.05) && a2 < 0.001 * a0,
           "Bent Down on an engine: just struck %.4f; a tenth of the envelope's time on %.4f (%.2f of it, where the original has 0.25); as the envelope ends %.6f", a0, a1, a1 / a0, a2);
      } else {
        double a0 = after(g, 0.3), a[3], b[3];
        for (int k = 0; k < 3; k++) {                                               /* let go of quickly, neither way, slowly */
          if (k) { glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x91, 60, 100); after(g, 0.3); }
          glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x81, 60, k == 0 ? 127 : k == 1 ? 64 : 1);
          a[k] = after(g, 0.11); b[k] = after(g, 0.4);                              /* (0.1 and 0.5 s after the key) */
          after(g, 3.0);
        }
        OK(a0 > 0.005 && a[0] > 0.85 * a0 && b[0] > 0.4 * a0 && near(a[1] / a0, 0.65, 0.06) && b[1] < 0.001 * a0 && a[2] < 0.001 * a0,
           "Lift Off on an engine: held %.4f; a tenth of a second after a quick lift %.4f and half a second after %.4f; after a lift neither quick nor slow %.4f (%.2f of it) and %.6f; after a slow one %.6f",
           a0, a[0], b[0], a[1], a[1] / a0, b[1], a[2]);
      }
    }
    if (g) glow_close(g);
  }
  /* on an engine: envelope 2 is over on time too, in a straight line where the original's is */
  {
    const char *why = 0, *name = "Pitch Drop"; glow_made m;
    glow_sound *snd = glow_pack_prepare(zip, named(p, name), 128.0 * 1048576, 0, 0, &m, &why);
    glow_config cfg = { 48000.0f, 0, 0 };
    glow *g = snd ? glow_open(&cfg) : 0;
    int put = g && glow_put(g, 0, snd);
    if (!put && snd && !g) glow_sound_free(snd);
    OK(put, "%s is made ready and put in a slot", name);
    if (put) {
      static float L[128], R[128];
      glow_set(g, GS_SPACE, 0, 0);
      glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, 0, 0); glow_set(g, GS_SOUND, 0, (float)glow_names_of(g)->g_builtin_count());
      glow_render(g, L, R, 128, 0);
      glow_set(g, GS_LEVEL, 0, 0.2f);
      after(g, 0.3);
      glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x91, 60, 100);
      after(g, 0.48);
      double h = pitch_of(g, 0.04);                    /* (0.48 to 0.52 s: half way down) */
      after(g, 0.58);
      double e = pitch_of(g, 0.1);                     /* (1.1 to 1.2 s: down) */
      glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x81, 60, 64);
      double c = 440.0 * pow(2, -9 / 12.0);
      OK(near(12 * log2(h / c), 6, 0.35) && near(12 * log2(e / c), 0, 0.1),
         "Pitch Drop on an engine: half way through envelope 2's time %.2f semitones over the key (a straight line: 6), once it is over %.2f", 12 * log2(h / c), 12 * log2(e / c));
    }
    if (g) glow_close(g);
  }
  /* on an engine: struck and left alone a pluck dies away under the held key; pressed, it is back; let go of, gone again */
  for (int late = 0; late < 2; late++) {
    const char *why = 0, *name = late ? "Late Hold" : "Hold Me"; glow_made m;
    glow_sound *snd = glow_pack_prepare(zip, named(p, name), 128.0 * 1048576, 0, 0, &m, &why);
    glow_config cfg = { 48000.0f, 0, 0 };
    glow *g = snd ? glow_open(&cfg) : 0;
    int put = g && glow_put(g, 0, snd);
    if (!put && snd && !g) glow_sound_free(snd);
    OK(put, "%s is made ready and put in a slot", name);
    if (put) {
      static float L[128], R[128];
      glow_set(g, GS_SPACE, 0, 0);
      glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, 0, 0); glow_set(g, GS_SOUND, 0, (float)glow_names_of(g)->g_builtin_count());
      glow_render(g, L, R, 128, 0);
      glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x91, 60, 100);
      double a0 = under(g, 0, 0.1), a1 = under(g, 0, 2.0), a2 = under(g, 127, 0.3), a3 = under(g, 64, 0.3), a4 = under(g, 0, 0.3), a5 = under(g, 127, 0.3);
      glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x81, 60, 0);
      double a6 = under(g, 127, 1.5);
      OK(a0 > 0.02 && a1 < 0.01 * a0 && a2 > 0.9 * a0 && (late ? a3 < 0.02 * a2 : near(a3 / a2, 0.25, 0.03)) && a4 < 0.02 * a2 && a5 > 0.9 * a2 && a6 < 0.01 * a2,
         "%s on an engine: struck %.3f, left alone under the held key %.5f, pressed %.3f, half pressed %.3f, pressure gone %.5f, pressed again %.3f, key let go %.5f",
         name, a0, a1, a2, a3, a4, a5, a6);
    }
    if (g) glow_close(g);
  }
  OK((int8_t)r[32][19] == 34 && route(r[33], S_PRESS, D_REL) == 127 && !route(r[33], S_PRESS, D_ATK),
     "High Up, Press On: a voice %d semitones over the key is written there; pressure on the release is a route (PRESS to REL %d), on the attack none (no finger has pressed when a note starts)",
     (int8_t)r[32][19], route(r[33], S_PRESS, D_REL));
  for (int which = 0; which < 2; which++) {
    const char *why = 0, *name = NAMES[32 + which]; glow_made m;
    glow_sound *snd = glow_pack_prepare(zip, named(p, name), 128.0 * 1048576, 0, 0, &m, &why);
    glow_config cfg = { 48000.0f, 0, 0 };
    glow *g = snd ? glow_open(&cfg) : 0;
    int put = g && glow_put(g, 0, snd);
    if (!put && snd && !g) glow_sound_free(snd);
    OK(put, "%s is made ready and put in a slot", name);
    if (put) {
      static float L[128], R[128];
      glow_set(g, GS_SPACE, 0, 0);
      glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, 0, 0); glow_set(g, GS_SOUND, 0, (float)glow_names_of(g)->g_builtin_count());
      glow_render(g, L, R, 128, 0);
      glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x91, 60, 100);
      if (!which) {
        int ups = 0; float last = 0;
        under(g, 0, 0.2);
        for (int k = 0; k < 375; k++) {                 /* (a second of it) */
          glow_render(g, L, R, 128, 0);
          for (int i = 0; i < 128; i++) { if (last <= 0 && L[i] > 0) ups++; last = L[i]; }
        }
        glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x81, 60, 0);
        OK(near(ups, 440.0 * pow(2, (60 + 34 - 69) / 12.0), 3), "High Up on an engine: middle C sounds at %d Hz, %d semitones up", ups, (int8_t)r[32][19]);
      } else {
        double a0 = under(g, 127, 0.3);
        glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x81, 60, 0);
        double a1 = under(g, 127, 0.3), a2 = under(g, 127, 6.0);
        glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x91, 60, 100);
        double b0 = (under(g, 127, 0.2), under(g, 0, 0.3));
        glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x81, 60, 0);
        double b1 = under(g, 0, 0.3);
        OK(a0 > 0.02 && a1 > 0.4 * a0 && a2 < 0.02 * a0 && near(b0 / a0, 1, 0.1) && b1 < 0.01 * a0,
           "Press On on an engine: held and pressed %.3f; let go of with the finger pressed down, 0.3 s on %.3f (6 s on %.5f); let go of with no pressure left, 0.3 s on %.5f",
           a0, a1, a2, b1);
      }
    }
    if (g) glow_close(g);
  }
  OK(near(rec_f(r[40], R_A), 1.19 / 12, 0.002) && near(rec_f(r[40], R_A), rec_f(r[41], R_A), 1e-4) && near(rec_f(r[40], R_D), rec_f(r[41], R_D), 0.01 * rec_f(r[41], R_D)) &&
     near(rec_f(r[40], R_R), rec_f(r[41], R_R), 1e-4),
     "In Time: an envelope in time with the tempo comes up and falls on note lengths (attack %.3f s, fall %.3f s), as one given those times in seconds (%.3f, %.3f); its release its own",
     rec_f(r[40], R_A), rec_f(r[40], R_D), rec_f(r[41], R_A), rec_f(r[41], R_D));
  /* Its own effects: written as the preset has them; on an engine, the echo half a second after the blip, the next one
     half as loud, a room that rings on, a chorus that makes the two sides differ */
  {
    float t0, fb, tl, tr, k[6], s0, s1, w0, w1;
    memcpy(&t0, y[42] + 84 + 4 * 7, 4); memcpy(&fb, y[42] + 84 + 4 * 9, 4); memcpy(&tl, y[48] + 84 + 4 * 7, 4); memcpy(&tr, y[48] + 84 + 4 * 8, 4);
    for (int i = 0; i < 6; i++) memcpy(&k[i], y[49] + 84 + 4 * (7 + i), 4);
    memcpy(&s0, y[50] + 84 + 4 * 7, 4); memcpy(&s1, y[50] + 84 + 4 * 8, 4); memcpy(&w0, y[43] + 84 + 4 * 16, 4); memcpy(&w1, y[51] + 84 + 4 * 16, 4);
    OK(y[42][80] == 2 && near(t0, 0.5, 1e-6) && near(fb, 0.5, 1e-6) && y[43][80] == 4 && y[44][80] == 1 && y[45][80] == 2 && y[48][80] == (2 | 8) && near(tl, 2 / 3.0, 1e-6) && near(tr, 8 / 3.0, 1e-6),
       "Own Echo, Own Room, Own Chorus: each preset's own effects are written as it has them (a delay of %.2f s, feedback %.2f; in time: %.3f and %.3f beats); the delay of one that goes out by the Reverb way is on all the same", t0, fb, tl, tr);
    OK(near(k[0], 1, 1e-6) && near(k[1], 1, 1e-6) && near(k[2], 0.25, 1e-6) && near(k[3], 0.25, 1e-6) && near(k[4], 0.5, 1e-6) && near(k[5], 0.5, 1e-6) &&
       near(s0, 1.5, 1e-6) && near(s1, 6, 1e-6) && near(w0, 1, 1e-6) && near(w1, 0.25, 1e-6),
       "Echo Linked, Echo Steps, Half Room: linked, both sides are the right's (%.2f s, feedback %.2f, level %.2f); a synced step half way goes to the even one (%.1f and %.0f beats); the wet is its square (%.2f)",
       k[1], k[3], k[5], s0, s1, w1);
    glow_config cfg = { 48000.0f, 0, 0 };
    glow *g = glow_open(&cfg);
    int put = g != 0;
    for (int i = 0; i < 5 && put; i++) {
      const char *why = 0; glow_made m;
      glow_sound *snd = glow_pack_prepare(zip, named(p, NAMES[i < 3 ? 42 + i : 48 + i]), 128.0 * 1048576, 0, 0, &m, &why);
      put = snd && glow_put(g, i, snd);
    }
    float *L = (float *)malloc(4 * 48000 * sizeof *L), *Rt = (float *)malloc(4 * 48000 * sizeof *Rt);
    if (put && L && Rt) {
      const int B = glow_names_of(g)->g_builtin_count();
      glow_set(g, GS_SPACE, 0, 0.5f); glow_set(g, GS_LEVEL, 0, 0.2f);   /* (SPACE in the middle: the sends as the presets have them) */
      capture(g, B, 60, 0.05, 3.0, L, Rt);
      double blip = rms_at(L, 0, 0.05), gap = rms_at(L, 0.2, 0.45), e1 = rms_at(L, 0.48, 0.56), e2 = rms_at(L, 0.98, 1.06);
      OK(blip > 0.005 && e1 > 20 * gap && near(e2 / e1, 0.5, 0.1), "Own Echo on an engine: the blip %.4f, nothing after it %.5f, its echo at 0.5 s %.4f, the next at 1 s %.2f of that", blip, gap, e1, e2 / e1);
      capture(g, B + 1, 60, 0.05, 3.0, L, Rt);
      double r0 = rms_at(L, 0, 0.05), r1 = rms_at(L, 0.5, 1.0), r2 = rms_at(L, 2.0, 2.5);
      OK(r1 > 0.05 * r0 && r2 < r1 && r2 > 0.001 * r1, "Own Room on an engine: after the blip (%.4f) the room rings on (%.4f half a second later), dying away (%.5f at 2 s)", r0, r1, r2);
      capture(g, B + 3, 60, 0.05, 3.0, L, Rt);
      double h0 = rms_at(L, 0, 0.05), h1 = rms_at(L, 0.5, 1.0);
      OK(near((h1 / h0) / (r1 / r0), 0.25, 0.01), "Half Room on an engine: beside its blip the room is a quarter of Own Room's (%.3f; each sound brought to the same loudness first)", (h1 / h0) / (r1 / r0));
      capture(g, B + 2, 69, 2.5, 3.0, L, Rt);
      double lr = 0, ll = 0, rr = 0;
      for (int i = 48000; i < 96000; i++) { lr += (double)L[i] * Rt[i]; ll += (double)L[i] * L[i]; rr += (double)Rt[i] * Rt[i]; }
      double corr = lr / sqrt(ll * rr + 1e-30);
      OK(ll > 0 && corr < 0.9 && corr > -0.9, "Own Chorus on an engine: at full width its two sides differ (correlation %.3f)", corr);
      {                                                    /* the dry that gives way to it stays the dry, at any SPACE */
        float *L0 = (float *)malloc(4 * 48000 * sizeof *L0), *R0 = (float *)malloc(4 * 48000 * sizeof *R0);
        float *L1 = (float *)malloc(4 * 48000 * sizeof *L1), *R1 = (float *)malloc(4 * 48000 * sizeof *R1);
        double a0 = 0, a1 = 0, a2 = 0;
        if (L0 && R0 && L1 && R1) {                        /* (Still Chorus does not move: a sine and one copy of it 14 ms on, the dry 0.3 from the middle on) */
          glow_set(g, GS_SPACE, 0, 0); capture(g, B + 4, 69, 2.5, 3.0, L0, R0);
          glow_set(g, GS_SPACE, 0, 0.5f); capture(g, B + 4, 69, 2.5, 3.0, L1, R1);
          glow_set(g, GS_SPACE, 0, 1); capture(g, B + 4, 69, 2.5, 3.0, L, Rt);
          a0 = rms_at(L0, 1, 2); a1 = rms_at(L1, 1, 2) / (a0 + 1e-30); a2 = rms_at(L, 1, 2) / (a0 + 1e-30);
        }
        const double ph = 2 * PT_PI * 440 * 0.014, w1 = sqrt(0.09 + 1 + 0.6 * cos(ph)), w2 = sqrt(0.09 + 4 + 1.2 * cos(ph));
        OK(L0 && R0 && L1 && R1 && near(a1, w1, 0.04 * w1) && near(a2, w2, 0.04 * w2),
           "Still Chorus: beside the dry alone, %.3f in the middle and %.3f at full SPACE (a sine and its copy 14 ms on, the dry given way to 0.3 and never turned over: %.3f, %.3f)", a1, a2, w1, w2);
        free(L0); free(R0); free(L1); free(R1);
        glow_set(g, GS_SPACE, 0, 0.5f);
      }
      glow_set(g, GS_SPACE, 0, 0);
      capture(g, B, 60, 0.05, 3.0, L, Rt);
      OK(rms_at(L, 0.48, 0.56) < 0.002 * rms_at(L, 0, 0.05) && rms_at(L, 0, 0.05) > 0.005, "and with SPACE at nothing, Own Echo is the blip alone (%.4f; at 0.5 s %.6f), as the shared effects are then none", rms_at(L, 0, 0.05), rms_at(L, 0.48, 0.56));
    } else OK(0, "the five with their own effects are made ready and put in slots");
    free(L); free(Rt);
    if (g) glow_close(g);
  }
  OK(r[46][20] == F_LP && near(rec_f(r[46], R_RES), 0.85 / 4.3, 1e-4) && r[47][20] == F_LP24 && near(rec_f(r[47], R_RES), (log2(0.726 / 0.5) + 0.36) / 4.3, 1e-4),
     "SV Low, SV Low 24: a state-variable filter's resonance by its own law (Q %.3f, and two of %.3f)", 0.5 * pow(2, 4.3 * rec_f(r[46], R_RES)), 0.5 * pow(2, 4.3 * rec_f(r[47], R_RES)));
  /* The ladder: the record names it and takes the preset's resonance as it is; on an engine, what it takes from each
     harmonic of a saw (beside the same saw with no filter) is what the formula says, within a few tenths of a dB. */
  OK(r[37][20] == F_LAD24 && near(rec_f(r[37], R_RES), 0.6, 1e-6) && near(rec_f(r[37], R_CUT), 15.49 + 114.61 * 0.5, 0.05) &&
     r[38][20] == F_LHP12 && near(rec_f(r[38], R_RES), 0.3, 1e-6) && r[39][20] == F_OFF,
     "Ladder Low, Ladder High: the original's first low-pass and high-pass are the engine's ladder (kinds %d, %d), its resonance the preset's own (%.2f, %.2f)",
     r[37][20], r[38][20], rec_f(r[37], R_RES), rec_f(r[38], R_RES));
  {
    glow_config cfg = { 48000.0f, 0, 0 };
    glow *g = glow_open(&cfg);
    int put = g != 0;
    for (int i = 0; i < 3 && put; i++) {
      const char *why = 0; glow_made m;
      glow_sound *snd = glow_pack_prepare(zip, named(p, NAMES[37 + i]), 128.0 * 1048576, 0, 0, &m, &why);
      put = snd && glow_put(g, i, snd);
    }
    OK(put, "the three are made ready and put in slots");
    if (put) {
      enum { H = 96, NOTE = 48 };
      double open[H], low[H], high[H], err[2] = { 0, 0 }, worst[2] = { 0, 0 };
      const int B = glow_names_of(g)->g_builtin_count();
      glow_set(g, GS_SPACE, 0, 0); glow_set(g, GS_LEVEL, 0, 0.2f);
      int n = harmonics(g, B + 2, NOTE, open, H);
      harmonics(g, B, NOTE, low, H); harmonics(g, B + 1, NOTE, high, H);
      for (int w = 0; w < 2; w++) {
        const uint8_t *q = r[37 + w];
        double *got = w ? high : low, fc = 440 * pow(2, (rec_f(q, R_CUT) + rec_f(q, R_KTRK) * (NOTE - 60) - 69) / 12), d[H], top = -1e9, wsum = 0, off = 0, e2 = 0;
        for (int k = 0; k < n; k++) { d[k] = got[k] - open[k]; if (d[k] > top) top = d[k]; }
        for (int k = 0; k < n; k++) if (d[k] > top - 40) { double f = (k + 1) * 440.0 * pow(2, (NOTE - 69) / 12.0); d[k] -= ladder_db(w, f, fc, rec_f(q, R_RES), 48000); off += d[k] / (k + 1); wsum += 1.0 / (k + 1); }
        off /= wsum;
        for (int k = 0; k < n; k++) if (d[k] + ladder_db(w, (k + 1) * 440.0 * pow(2, (NOTE - 69) / 12.0), fc, rec_f(q, R_RES), 48000) > top - 40) {
          double e = d[k] - off; e2 += e * e / (k + 1); if (fabs(e) > worst[w]) worst[w] = fabs(e);
        }
        err[w] = sqrt(e2 / wsum);
      }
      OK(n > 60 && err[0] < 0.3 && err[1] < 0.3 && worst[0] < 1.5 && worst[1] < 1.5,
         "Ladder Low, Ladder High on an engine: over %d harmonics of a saw each is the formula's to %.2f and %.2f dB (worst %.2f, %.2f)", n, err[0], err[1], worst[0], worst[1]);
    }
    if (g) glow_close(g);
  }
  zip_shut();
}

/* ---- damaged files -------------------------------------------------------------------------------------------------------
   Each file of DIR, hurt a different way each time: bytes changed (a few, or a run), or cut short. Nothing is expected
   of what comes out but that it comes: no crash, no read outside its memory (asan), no endless loop. */
/* ---- a sample set taken out whole, for an engine of its own (glow_samples_open) ------------------------------------------- */
static int entry_of(const char *name) { return glow_zip_find(zip, name); }
static void sets(const char *dir)
{
  static const char ONE[] = "0123456789abcdef0123456789abcdef", DASHED[] = "01234567-89AB-CDEF-0123-456789ABCDEF";
  const char *why = 0;
  drop(&got);
  do_zip(dir, "Open Packs.zip", 0);
  OK(scan != 0, "Open Packs.zip: opened again for its sample sets");
  if (!scan) { zip_shut(); return; }
  glow_samples *a = glow_samples_open(scan, ONE, &why), *b = glow_samples_open(scan, DASHED, &why), *none = glow_samples_open(scan, "99999999999999999999999999999999", &why);
  OK(!none && why && !strcmp(why, "a sample set that is not in this zip"), "a set that is not there: \"%s\"", why ? why : "");
  OK(!glow_samples_open(scan, "", 0) && !glow_samples_open(scan, "0123456789abcdef0123456789abcdef0", 0), "an id that is none names no set");
  OK(a && b && a->nz == 6 && b->nz == 6 && a->ns == 6, "a set by its id, with and without its dashes: 6 zones of the 7 its .sfz has (one names a file that is not there), 6 samples");
  if (!a || !b) { glow_samples_free(a); glow_samples_free(b); zip_shut(); return; }
  int turns = 1;
  for (int k = 0; k < 3; k++) { const glow_szone *z = &a->zones[k]; if (z->seq != k + 1 || z->seq_of != 3 || z->loop || z->root != 36 || z->lokey != 0 || z->hikey != 47 || z->start != 0 || z->end != 3100u + 100u * (unsigned)k) turns = 0; }
  OK(turns, "three samples that take turns on one key: all three are given, each with its turn, and each plays through once");
  const glow_szone *h = &a->zones[3], *q = &a->zones[4];
  OK(h->loop && h->ls == 1000 && h->le == 9000 && h->end == 9000 && h->root == 60 && h->tune == -7 && h->vol == -3.5 && h->pan == -20 && h->lovel == 64 && h->hivel == 127 && h->seq_of == 1,
     "a held one: its loop to the file's last frame, its key with the transpose in it (%g), its tuning, level and place", h->root);
  OK(q->loop && q->start == 100 && q->end == 4000 && q->ls == 200 && q->le == 3001 && a->samples[q->sample].rate == 96000 && a->samples[h->sample].rate == 48000 && a->samples[0].rate == 44100,
     "one that starts and ends inside its file; and each sample at its own rate");
  uint64_t bytes = 0; int same_ = 1, still = 1, first = 1;
  for (int k = 0; k < a->ns; k++) { bytes += (uint64_t)a->samples[k].frames * a->samples[k].ch * 2; if (a->samples[k].pcm[0]) first = 0; }
  OK(bytes == a->bytes && first, "what it will take in memory is said before a sample of it is decoded: %llu bytes", (unsigned long long)a->bytes);
  for (int k = a->ns - 1; k >= 0; k--) if (!glow_samples_decode(a, k, &why)) same_ = 0;
  for (int k = 0; k < a->ns && same_; k++) {          /* each FLAC of it against the same sound as a WAV beside it, whose bytes say what is in it */
    const glow_ssample *m = &a->samples[k];
    char name[256]; size_t n = 0; void *own = 0;
    snprintf(name, sizeof name, "%s", glow_zip_name(zip, m->file));
    strcpy(strrchr(name, '.'), ".wav");
    const uint8_t *w = glow_zip_bytes(zip, entry_of(name), &n, &own, &why);
    if (!w || n != 44 + (size_t)m->frames * m->ch * 2 || !m->pcm[0] || (m->pcm[1] == m->pcm[0]) != (m->ch == 1)) { same_ = 0; free(own); break; }
    for (uint32_t i = 0; i < m->frames && same_; i++) for (uint32_t c = 0; c < m->ch; c++) {
      const uint8_t *p = w + 44 + ((size_t)i * m->ch + c) * 2;
      if (m->pcm[c][i] != (int16_t)(uint16_t)(p[0] | p[1] << 8)) same_ = 0;
    }
    free(own);
  }
  OK(same_, "its samples decoded, each channel apart: to the bit what the same sounds hold as WAVs");
  const int16_t *was = a->samples[0].pcm[0];
  if (!glow_samples_decode(a, 0, &why) || a->samples[0].pcm[0] != was) still = 0;
  OK(still && !glow_samples_decode(a, a->ns, &why) && !glow_samples_decode(a, -1, 0), "one asked for again stays as it is; one that it does not have is refused");
  OK(!b->samples[0].pcm[0] && glow_samples_decode(b, 0, 0) && b->samples[0].pcm[0] != was, "two that opened the same set have each their own");
  glow_samples_free(b); glow_samples_free(a); glow_samples_free(0);
  zip_shut();
  drop(&got);
}
/* its wavetables */
static int as_wav(const glow_table *t, const char *name)   /* the same samples as a WAV of the zip, whose bytes say what is in it */
{
  size_t n = 0; void *own = 0; const char *why;
  const uint8_t *w = glow_zip_bytes(zip, entry_of(name), &n, &own, &why);
  int ok = w && n == 44 + (size_t)t->cycles * GLOW_CYCLE * 2;
  for (size_t i = 0; ok && i < (size_t)t->cycles * GLOW_CYCLE; i++) if (t->pcm[i] != (int16_t)(uint16_t)(w[44 + 2 * i] | w[45 + 2 * i] << 8)) ok = 0;
  free(own);
  return ok;
}
static void tables(const char *dir)
{
  static const char DIR[] = "First Pack/Equator2/Wavetables/";
  char five[64], one[64]; const char *why = 0;
  snprintf(five, sizeof five, "%sFive.wav", DIR); snprintf(one, sizeof one, "%sOne Wave.wav", DIR);
  drop(&got);
  do_zip(dir, "Open Packs.zip", 0);
  if (!scan) { OK(0, "Open Packs.zip: opened again for its wavetables"); zip_shut(); return; }
  glow_table *a = glow_table_open(scan, "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", &why), *b = glow_table_open(scan, "BBBBBBBB-BBBB-BBBB-BBBB-BBBBBBBBBBBB", &why);
  OK(a && a->cycles == 5 && as_wav(a, five), "a wavetable by its id: five waves of 2048 samples, to the bit what the same waves hold as a WAV");
  OK(b && b->cycles == 1 && as_wav(b, one), "one of a single wave, its id written with dashes and in capitals, its file's name in another case");
  static const char *const NONE[][2] = { { "cccccccccccccccccccccccccccccccc", "a wavetable that is not whole waves of 2048 samples" }, { "dddddddddddddddddddddddddddddddd", "a wavetable that is not whole waves of 2048 samples" },
    { "eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee", "a wavetable that is not in this zip" }, { "sine", "a wavetable that is not in this zip" }, { "", "a wavetable that is not in this zip" }, { "0123456789abcdef0123456789abcdef", "a wavetable that is not in this zip" } };
  int said = 1;
  for (size_t i = 0; i < sizeof NONE / sizeof *NONE; i++) if (glow_table_open(scan, NONE[i][0], &why) || !why || strcmp(why, NONE[i][1])) { said = 0; printf("     %s: %s\n", NONE[i][0], why ? why : "(opened, or unsaid)"); }
  OK(said && !glow_table_open(scan, "ffffffffffffffffffffffffffffffff", &why) && why, "two channels, a wave cut short, a file that is not there, the name of a shape, a sample set's id, a file that is no sound (\"%s\"): each refused, with its why", why ? why : "");
  zip_shut();
  long sum = 0;
  for (int i = 0; a && i < a->cycles * GLOW_CYCLE; i++) sum += a->pcm[i] != 0;
  OK(sum > 5000, "a wavetable stays when its zip is closed");
  glow_table_free(a); glow_table_free(b); glow_table_free(0);
  drop(&got);
}
/* A zip read by a function that fails: at its first read, at its second and so on, whatever is being done then. All of it
   must end, and say why. */
static void lame(const char *dir)
{
  size_t n = 0; int opened_ = 0, scanned = 0, made = 0, unsaid = 0; long k = 0, reads = 0;
  uint8_t *b = slurp(dir, "Open Packs.zip", &n);
  if (!b) { OK(0, "Open Packs.zip is not there"); return; }
  for (k = 1; !reads; k++) {
    source s = { b, 0, n, 0, 0, k };
    const char *why = 0;
    glow_zip *z = glow_zip_open_read(src_read, &s, n, &why);
    if (!z && !why) unsaid++;
    opened_ += z != 0;
    glow_scan *sc = z ? glow_scan_zip(z, "x", &why) : 0;
    if (z && !sc && !why) unsaid++;
    scanned += sc != 0;
    glow_samples *w = sc ? glow_samples_open(sc, "0123456789abcdef0123456789abcdef", &why) : 0;
    for (int i = 0; w && i < w->ns; i++) if (!glow_samples_decode(w, i, &why) && !why) unsaid++;
    glow_table *t = sc ? glow_table_open(sc, "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", &why) : 0;
    if (sc && !t && !why) unsaid++;
    glow_sound *snd = sc ? glow_pack_prepare(z, &glow_scan_pack(sc, 0)->sounds[0], 1e9, 0, 0, 0, &why) : 0;
    if (sc && !snd && !why) unsaid++;
    made += snd != 0;
    glow_sound_free(snd); glow_table_free(t); glow_samples_free(w); glow_scan_free(sc); glow_zip_close(z);
    if (s.asked < k) reads = s.asked;                 /* (none failed: it was asked for less than that) */
    if (k > 5000) break;
  }
  OK(reads > 20 && opened_ > scanned && scanned > made && made == 1 && !unsaid, "a disk that fails at any of the %ld reads that opening a zip, scanning it and making a sound take: each time it ends and says why", reads);
  free(b);
}

static uint32_t rnd_state = 0x9e3779b9u;
static uint32_t rnd(void) { rnd_state ^= rnd_state << 13; rnd_state ^= rnd_state >> 17; rnd_state ^= rnd_state << 5; return rnd_state; }
static int silent_decoder(void *ctx, const char *name, const uint8_t *b, size_t n, glow_audio *out) { (void)ctx; (void)name; (void)b; (void)n; (void)out; return 0; }
static void hurt(uint8_t *b, size_t *n, const uint8_t *from, size_t n0)
{
  memcpy(b, from, n0); *n = n0;
  if (!n0) return;
  switch (rnd() % 5) {
  case 0: *n = rnd() % n0; break;                                                          /* cut short */
  case 1: for (int k = 1 + (int)(rnd() % 4); k > 0; k--) b[rnd() % n0] ^= (uint8_t)(1u << (rnd() % 8)); break;   /* a few bits */
  case 2: for (int k = 1 + (int)(rnd() % 8); k > 0; k--) b[rnd() % n0] = (uint8_t)rnd(); break;                  /* a few bytes */
  case 3: { size_t at = rnd() % n0, len = 1 + rnd() % 64; for (size_t i = at; i < n0 && i < at + len; i++) b[i] = (uint8_t)rnd(); break; }
  default: { size_t at = n0 > 4096 ? n0 - 1 - rnd() % 4096 : rnd() % n0; b[at] = (uint8_t)rnd(); if (at + 1 < n0) b[at + 1] ^= 0xff; break; }   /* the directory */
  }
}
static void fuzz(const char *dir, int turns)
{
  static const char *const ZIPS[] = { "Test Pack.zip", "Test Kits.zip", "Loose Sfz.zip", "Odd.zip", "Hard.zip", "Odd Stored.zip", "Synth Pack.zip", "Synth Stored.zip", "Open Packs.zip" };
  static const char *const AUDIO[] = { "stereo16-mid-side.flac", "stereo24-lpc32.flac", "mono16-wasted-bits.flac", "verbatim.flac", "i16.wav", "i24.wav", "f32.wav",
    "ext24.wav", "listed.wav", "m16.aiff", "s24.aiff", "sowt.aifc", "fl32.aifc" };
  long opened = 0, scanned = 0, sounds = 0, prepared = 0, decoded = 0, files = 0, whole = 0, waves = 0, past = 0;
  for (size_t f = 0; f < sizeof ZIPS / sizeof *ZIPS; f++) {
    size_t n0 = 0, n = 0;
    uint8_t *from = slurp(dir, ZIPS[f], &n0), *b = from ? (uint8_t *)malloc(n0 + 1) : 0;
    if (!b) { OK(0, "%s is not there", ZIPS[f]); free(from); continue; }
    files++;
    for (int t = 0; t < turns; t++) {
      const char *why = 0;
      hurt(b, &n, from, n0);
      uint8_t *exact = (uint8_t *)malloc(n ? n : 1);           /* (memory of just its size: a read past it is seen) */
      memcpy(exact, b, n);
      source from_fn = { exact, 0, n, 0, 0, 0 };                /* (one in four is read by a function) */
      glow_zip *z = t % 4 == 3 ? glow_zip_open_read(src_read, &from_fn, n, &why) : glow_zip_open(exact, n, &why);
      if (z) {
        opened++;
        glow_scan *sc = glow_scan_zip(z, "Hurt", &why);
        if (sc) {
          scanned++;
          for (int pi = 0; pi < glow_scan_packs(sc); pi++) {
            const glow_ppack *p = glow_scan_pack(sc, pi);
            for (int si = 0; si < p->nsounds && si < 6; si++) {
              glow_made made;
              if (p->sounds[si].voice && (t + si) % 8) continue;         /* (a voice is played for its level: one in eight will do) */
              glow_sound *s = glow_pack_prepare(z, &p->sounds[si], (t & 1) ? 128.0 * 1048576 : 60000.0, silent_decoder, 0, &made, &why);
              sounds++; prepared += s != 0;
              glow_sound_free(s);
            }
          }
          glow_samples *w = glow_samples_open(sc, t & 4 ? "0123456789abcdef0123456789abcdef" : "fedcba98765432100123456789abcdef", &why);
          for (int i = 0; w && i < w->ns; i++) whole += glow_samples_decode(w, i, &why);
          glow_samples_free(w);
          glow_table *w2 = glow_table_open(sc, "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", &why);
          waves += w2 != 0;
          glow_table_free(w2);
          glow_scan_free(sc);
        }
        past += from_fn.past;
        if (t % 16 == 0) for (int i = 0; i < glow_zip_count(z); i++) { size_t k; void *own; uint8_t head[64]; glow_zip_head(z, i, head, sizeof head); glow_zip_bytes(z, i, &k, &own, &why); free(own); }
        glow_zip_close(z);
      }
      free(exact);
    }
    free(b); free(from);
  }
  OK(files == (long)(sizeof ZIPS / sizeof *ZIPS) && opened > 0 && scanned > 0 && prepared > 0 && whole > 0 && waves > 0 && !past,
     "%ld zips, each damaged %d ways: %ld still opened, %ld of those still scanned, %ld of their %ld sounds still made ready, %ld samples of whole sets, %ld wavetables; every one came to an end, and nothing past a zip's end was asked for",
     files, turns, opened, scanned, prepared, sounds, whole, waves);
  files = 0;
  for (size_t f = 0; f < sizeof AUDIO / sizeof *AUDIO; f++) {
    size_t n0 = 0, n = 0;
    uint8_t *from = slurp(dir, AUDIO[f], &n0), *b = from ? (uint8_t *)malloc(n0 + 1) : 0;
    if (!b) { OK(0, "%s is not there", AUDIO[f]); free(from); continue; }
    files++;
    for (int t = 0; t < turns * 4; t++) {
      glow_audio a; glow_ainfo ai; const char *why = 0;
      hurt(b, &n, from, n0);
      uint8_t *exact = (uint8_t *)malloc(n ? n : 1);
      memcpy(exact, b, n);
      glow_audio_info(exact, n, &ai);
      if (glow_audio_decode(exact, n, &a, &why)) { decoded++; if (a.frames && a.ch) glow_loudness((int16_t *)(void *)a.x, (uint32_t)(a.frames < 1000 ? a.frames : 1000), 1, a.rate ? a.rate : 1); glow_audio_free(&a); }
      free(exact);
    }
    free(b); free(from);
  }
  OK(files == (long)(sizeof AUDIO / sizeof *AUDIO) && decoded > 0, "%ld sound files, each damaged %d ways: %ld still decoded; every one came to an end", files, turns * 4, decoded);
}

#ifdef PACKTEST_LIB
/* Inside another program (the apps' own tests in an iPhone simulator, KitTests/LibraryTests.swift: the reader as Xcode
   builds it for a device): everything but the damage, once. 0 when all of it is as the pages have it. */
int packtest_run(const char *dir);
int packtest_run(const char *dir)
{
  fails = 0; decoder_calls = 0;
  if (!compare(dir, dir, 0)) return 2;
  plays(dir);
  voices(dir);
  ways(dir);
  sets(dir);
  tables(dir);
  lame(dir);
  printf(fails ? "packtest: %d FAILED\n" : "packtest: all passed\n", fails);
  return fails;
}
#else
int main(int argc, char **argv)
{
  if (argc < 2) { fprintf(stderr, "packtest DIR [fuzz N | real FOLDER]\n"); return 2; }
  if (argc >= 4 && !strcmp(argv[2], "fuzz")) fuzz(argv[1], atoi(argv[3]));
  else if (argc >= 4 && !strcmp(argv[2], "real")) { if (!compare(argv[1], argv[3], 1)) return 2; zip_shut(); }
  else { if (!compare(argv[1], argv[1], 0)) return 2; plays(argv[1]); far_pitch(); voices(argv[1]); ways(argv[1]); sets(argv[1]); tables(argv[1]); lame(argv[1]); }
  free(linebuf); free(got.l);
  printf(fails ? "packtest: %d FAILED\n" : "packtest: all passed\n", fails);
  return fails ? 1 : 0;
}
#endif
