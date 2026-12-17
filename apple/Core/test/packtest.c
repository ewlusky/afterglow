/* GlowCore's tests – the native pack reader against the pages' own (test/packgold.mjs is the judge).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 *   packtest DIR            DIR is what `node packgold.mjs DIR` made: made-up zips and sound files, and expect.txt, what
 *                           the pages' code answers for each. Every "> ..." line there is done here in C, and what comes
 *                           of it must be the lines under it: to the letter, but for a line that starts with ~, whose
 *                           number may differ in its last bits. Then a sound of those packs goes into an engine and is
 *                           played, and a file this reader cannot decode goes through a host's decoder.
 *   packtest DIR fuzz N     the same zips and sound files, each damaged N different ways (bytes changed, cut short):
 *                           whatever they hold, reading them must end, and touch no memory that is not its own
 *                           (run.sh asan is where that shows)
 *   packtest DIR real FOLDER   a person's own packs: DIR/expect.txt is what `node packgold.mjs DIR real FOLDER` wrote of
 *                           the zips in FOLDER, which are read here and compared in the same way. Nothing is played and
 *                           nothing written (test/real.sh does both halves; with test/nocopies.c the program needs no
 *                           engine, and so builds for a Windows PC too).
 * No sound of anybody's is here: all of it is made up by packgold.mjs, and a person's own stay where they are. */
#include "glow_packs.h"
enum { PE_SELECT = 3 };                              /* (app/ag_play.h: the track to select) */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#include <wchar.h>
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
static uint8_t *slurp(const char *dir, const char *name, size_t *n)
{
  char path[1024];
  snprintf(path, sizeof path, "%s/%s", dir, name);
#ifdef _WIN32
  wchar_t wide[1024];                                /* (the judge's names are UTF-8; Windows' own fopen is not) */
  FILE *f = MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 1024) ? _wfopen(wide, L"rb") : 0;
#else
  FILE *f = fopen(path, "rb");
#endif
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
static void zip_shut(void) { glow_scan_free(scan); scan = 0; glow_zip_close(zip); zip = 0; free(zbytes); zbytes = 0; }

static void do_zip(const char *dir, const char *name)
{
  const char *why = 0;
  char stem[256];
  zip_shut();
  zbytes = slurp(dir, name, &zn);
  if (!zbytes) { say("the file is not there"); end(); return; }
  zip = glow_zip_open(zbytes, zn, &why);
  if (!zip) { say("no"); quoted(why ? why : ""); end(); return; }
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
  if (!scan) { say("scan fails"); end(); return; }
  say("packs %d", glow_scan_packs(scan)); end();
  for (int pi = 0; pi < glow_scan_packs(scan); pi++) {
    static const char *const KIND[3] = { "noise", "kits", "sfz" };
    const glow_ppack *p = glow_scan_pack(scan, pi);
    say("pack"); quoted(p->id); quoted(p->name); say(" %s %d %d", KIND[p->kind], p->nsounds, p->nskipped); end();
    for (int si = 0; si < p->nsounds; si++) {
      const glow_psound *s = &p->sounds[si];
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
    for (int k = 0; k < p->nskipped; k++) { say("skip"); quoted(p->skipped[k].name); quoted(p->skipped[k].why); end(); }
  }
}
static const glow_psound *sound_at(int pi, int si)
{
  if (!scan || pi < 0 || pi >= glow_scan_packs(scan)) return 0;
  const glow_ppack *p = glow_scan_pack(scan, pi);
  return si >= 0 && si < p->nsounds ? &p->sounds[si] : 0;
}
static void do_prepare(int pi, int si, double budget)
{
  const glow_psound *s = sound_at(pi, si);
  glow_plan plan; glow_made made; const char *why = 0;
  if (!s || !glow_pack_plan(zip, s, budget, &plan)) { say("no such sound"); end(); return; }
  say("plan %d %d %d", plan.nz, plan.mono, plan.firm); num(plan.cap); num(plan.bytes); say(" %d", plan.fits); end();
  free(plan.zones);
  glow_sound *snd = glow_pack_prepare(zip, s, budget, 0, 0, &made, &why);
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
    if (!strncmp(c, "> zip ", 6)) { char *nm = unquote(c + 6, 0); snprintf(zname, sizeof zname, "%s", nm); do_zip(from, nm); free(nm); }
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
  do_zip(dir, "Test Pack.zip"); drop(&got);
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
  do_zip(dir, "Odd.zip"); drop(&got);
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

/* ---- damaged files -------------------------------------------------------------------------------------------------------
   Each file of DIR, hurt a different way each time: bytes changed (a few, or a run), or cut short. Nothing is expected
   of what comes out but that it comes: no crash, no read outside its memory (asan), no endless loop. */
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
  static const char *const ZIPS[] = { "Test Pack.zip", "Test Kits.zip", "Loose Sfz.zip", "Odd.zip", "Hard.zip", "Odd Stored.zip" };
  static const char *const AUDIO[] = { "stereo16-mid-side.flac", "stereo24-lpc32.flac", "mono16-wasted-bits.flac", "verbatim.flac", "i16.wav", "i24.wav", "f32.wav",
    "ext24.wav", "listed.wav", "m16.aiff", "s24.aiff", "sowt.aifc", "fl32.aifc" };
  long opened = 0, scanned = 0, sounds = 0, prepared = 0, decoded = 0, files = 0;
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
      glow_zip *z = glow_zip_open(exact, n, &why);
      if (z) {
        opened++;
        glow_scan *sc = glow_scan_zip(z, "Hurt", &why);
        if (sc) {
          scanned++;
          for (int pi = 0; pi < glow_scan_packs(sc); pi++) {
            const glow_ppack *p = glow_scan_pack(sc, pi);
            for (int si = 0; si < p->nsounds && si < 6; si++) {
              glow_made made;
              glow_sound *s = glow_pack_prepare(z, &p->sounds[si], (t & 1) ? 128.0 * 1048576 : 60000.0, silent_decoder, 0, &made, &why);
              sounds++; prepared += s != 0;
              glow_sound_free(s);
            }
          }
          glow_scan_free(sc);
        }
        if (t % 16 == 0) for (int i = 0; i < glow_zip_count(z); i++) { size_t k; void *own; uint8_t head[64]; glow_zip_head(z, i, head, sizeof head); glow_zip_bytes(z, i, &k, &own, &why); free(own); }
        glow_zip_close(z);
      }
      free(exact);
    }
    free(b); free(from);
  }
  OK(files == (long)(sizeof ZIPS / sizeof *ZIPS) && opened > 0 && scanned > 0 && prepared > 0,
     "%ld zips, each damaged %d ways: %ld still opened, %ld of those still scanned, %ld of their %ld sounds still made ready; every one came to an end", files, turns, opened, scanned, prepared, sounds);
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
  printf(fails ? "packtest: %d FAILED\n" : "packtest: all passed\n", fails);
  return fails;
}
#else
int main(int argc, char **argv)
{
  if (argc < 2) { fprintf(stderr, "packtest DIR [fuzz N | real FOLDER]\n"); return 2; }
  if (argc >= 4 && !strcmp(argv[2], "fuzz")) fuzz(argv[1], atoi(argv[3]));
  else if (argc >= 4 && !strcmp(argv[2], "real")) { if (!compare(argv[1], argv[3], 1)) return 2; zip_shut(); }
  else { if (!compare(argv[1], argv[1], 0)) return 2; plays(argv[1]); }
  free(linebuf); free(got.l);
  printf(fails ? "packtest: %d FAILED\n" : "packtest: all passed\n", fails);
  return fails ? 1 : 0;
}
#endif
