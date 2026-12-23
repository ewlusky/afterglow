/* GlowCore's tools – a person's own packs' synth sounds, played where the packs lie, for a judge to hear.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * A pack's preset without samples is read as a voice of the engine's own (glow_preset.c): a translation. How near it
 * comes to the original only a comparison says, and the original plays only where its owner's instrument is. This
 * plays every such voice of a folder of zips through GlowCore, into files, each with the same eight touches (a firm
 * one, a soft one, without pressure and pressed deep, a finger slid down and up, a low key and a high one), so that
 * whoever has the original can play it the same touches and hold the two against each other. No sound is made: no
 * audio device is opened.
 *
 *   voices FOLDER        what each zip of FOLDER holds: its sounds, how many of them are synth voices, how many are
 *                        left out
 *   voices FOLDER OUT    every synth voice, numbered in the order of the zips' names and of each pack's own list:
 *                        OUT/NNN.wav       the engine playing it (44.1 kHz, 32-bit float, the touches one after another;
 *                                          its track 12 dB down, under where the engine's output rounds a sound off)
 *                        OUT/NNN-dry.wav   the same without chorus, echo and room
 *                        OUT/NNN.preset    its preset as the pack has it (for whoever plays the original beside it)
 *                        OUT/NNN.txt       what the reader made of it: the engine's sound in words and numbers
 *                        OUT/voices.tsv    number, zip, pack, sound, kind, gain, measured
 *                        OUT/touches.json  the touches: when each starts, and every MIDI event of the whole
 *   voices read PRESET.. one preset file after another (an OUT/NNN.preset): what the reader made of it, and how it came
 *                        to it (what it took for the sound's parts, every route it thought of), printed
 *   voices self          this build's own check: an engine opened again is the same engine to the last bit
 *
 * OUT holds a person's own sounds and what was made from them: it stays on their machine, as the packs do. What is
 * printed is counts and the zips' names.
 *
 * Build: sh apple/Core/tools/voices.sh OUT [win]   (here with clang; for a Windows PC with x86_64-w64-mingw32-gcc) */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L          /* (fseeko, ftello: a zip may be larger than a long holds) */
#define _FILE_OFFSET_BITS 64
#endif
#include "glow_packs.h"
#include "glow_preset.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <direct.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif
enum { PE_SELECT = 3 };                               /* (app/ag_play.h: the track to select) */

/* ---- the touches ---------------------------------------------------------------------------------------------------- */
#define RATE 44100
#define SLOT 8.0                                      /* seconds a touch has: held three, five to ring out */
#define T_SLIDE 0.10                                  /* the finger's place said before the note */
#define T_ON 0.20
#define T_PRESS 0.21
#define T_MOVE 0.25
#define T_OFF 3.20
typedef struct { const char *name; int note, vel, press, slide; } touch;
static const touch TOUCHES[] = {
  { "firm", 60, 96, 64, 64 }, { "soft", 60, 32, 64, 64 }, { "light", 60, 96, 0, 64 }, { "deep", 60, 96, 127, 64 },
  { "down", 60, 96, 64, 0 }, { "up", 60, 96, 64, 127 }, { "low", 36, 96, 64, 64 }, { "high", 84, 96, 64, 64 },
};
#define NT ((int)(sizeof TOUCHES / sizeof TOUCHES[0]))
typedef struct { double t; int status, d1, d2; } event;
static event EV[NT * 6]; static int nev;
static void events(void)
{
  nev = 0;
  for (int k = 0; k < NT; k++) {
    const touch *c = &TOUCHES[k]; double t0 = k * SLOT;
    EV[nev++] = (event){ t0 + T_SLIDE, 0xB1, 74, 64 };
    EV[nev++] = (event){ t0 + T_ON, 0x91, c->note, c->vel };
    EV[nev++] = (event){ t0 + T_PRESS, 0xD1, c->press, 0 };
    if (c->slide != 64) EV[nev++] = (event){ t0 + T_MOVE, 0xB1, 74, c->slide };
    EV[nev++] = (event){ t0 + T_OFF, 0x81, c->note, 64 };
  }
}

/* ---- files ---------------------------------------------------------------------------------------------------------- */
#ifdef _WIN32
static FILE *open_at(const char *path, const wchar_t *mode)   /* (names are UTF-8 here; Windows' own fopen is not) */
{
  wchar_t wide[2048];
  return MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 2048) ? _wfopen(wide, mode) : 0;
}
#define OPEN_R(p) open_at(p, L"rb")
#define OPEN_W(p) open_at(p, L"wb")
#define SEEK(f, o, w) _fseeki64(f, o, w)
#define TELL(f) _ftelli64(f)
#else
#define OPEN_R(p) fopen(p, "rb")
#define OPEN_W(p) fopen(p, "wb")
#define SEEK(f, o, w) fseeko(f, o, w)
#define TELL(f) ftello(f)
#endif
static uint8_t *slurp(const char *dir, const char *name, size_t *n)
{
  char path[2048];
  snprintf(path, sizeof path, "%s/%s", dir, name);
  FILE *f = OPEN_R(path);
  if (!f) return 0;
  SEEK(f, 0, SEEK_END); long long sz = (long long)TELL(f); SEEK(f, 0, SEEK_SET);
  uint8_t *b = sz >= 0 ? (uint8_t *)malloc((size_t)sz + 1) : 0;
  *n = b ? fread(b, 1, (size_t)sz, f) : 0;
  fclose(f);
  if (b && *n != (size_t)sz) { free(b); b = 0; }
  return b;
}
static int spill(const char *dir, const char *name, const void *p, size_t n)
{
  char path[2048];
  snprintf(path, sizeof path, "%s/%s", dir, name);
  FILE *f = OPEN_W(path);
  if (!f) return 0;
  int ok = fwrite(p, 1, n, f) == n;
  return fclose(f) == 0 && ok;
}
static int by_name(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }
static char **zips_of(const char *dir, int *n)        /* the folder's zips, by name */
{
  char **v = 0; int cap = 0; *n = 0;
#ifdef _WIN32
  char pat[2048]; wchar_t wide[2048]; WIN32_FIND_DATAW fd;
  snprintf(pat, sizeof pat, "%s\\*.zip", dir);
  if (!MultiByteToWideChar(CP_UTF8, 0, pat, -1, wide, 2048)) return 0;
  HANDLE h = FindFirstFileW(wide, &fd);
  if (h == INVALID_HANDLE_VALUE) return 0;
  do {
    char name[1024];
    if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, name, sizeof name, 0, 0)) continue;
#else
  DIR *d = opendir(dir);
  if (!d) return 0;
  for (struct dirent *e; (e = readdir(d));) {
    const char *name = e->d_name; size_t l = strlen(name);
    if (l < 5 || strcmp(name + l - 4, ".zip")) continue;
#endif
    if (*n == cap) { cap = cap ? cap * 2 : 32; v = (char **)realloc(v, (size_t)cap * sizeof *v); if (!v) exit(2); }
    v[*n] = (char *)malloc(strlen(name) + 1);
    if (!v[*n]) exit(2);
    strcpy(v[(*n)++], name);
#ifdef _WIN32
  } while (FindNextFileW(h, &fd));
  FindClose(h);
#else
  }
  closedir(d);
#endif
  if (*n) qsort(v, (size_t)*n, sizeof *v, by_name);
  return v;
}
static void folder(const char *path)
{
#ifdef _WIN32
  wchar_t wide[2048];
  if (MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 2048)) _wmkdir(wide);
#else
  mkdir(path, 0777);
#endif
}
static int wav(const char *dir, const char *name, const float *x, uint32_t frames)   /* left, right, ...: 32-bit float */
{
  uint8_t h[44]; uint32_t data = frames * 8u;
  memcpy(h, "RIFF", 4); memcpy(h + 8, "WAVEfmt ", 8); memcpy(h + 36, "data", 4);
#define LE32(p, v) do { uint32_t v_ = (v); (p)[0] = (uint8_t)v_; (p)[1] = (uint8_t)(v_ >> 8); (p)[2] = (uint8_t)(v_ >> 16); (p)[3] = (uint8_t)(v_ >> 24); } while (0)
  LE32(h + 4, 36 + data); LE32(h + 16, 16); h[20] = 3; h[21] = 0; h[22] = 2; h[23] = 0;
  LE32(h + 24, RATE); LE32(h + 28, RATE * 8u); h[32] = 8; h[33] = 0; h[34] = 32; h[35] = 0; LE32(h + 40, data);
  char path[2048];
  snprintf(path, sizeof path, "%s/%s", dir, name);
  FILE *f = OPEN_W(path);
  if (!f) return 0;
  int ok = fwrite(h, 1, 44, f) == 44;
  for (uint32_t i = 0; ok && i < frames * 2u; i++) { uint32_t u; uint8_t b[4]; memcpy(&u, &x[i], 4); LE32(b, u); ok = fwrite(b, 1, 4, f) == 4; }
  return fclose(f) == 0 && ok;
}

/* ---- the engine plays one -------------------------------------------------------------------------------------------- */
/* a sound through an engine opened for it, the touches one after another: frames x 2 values, or 0 (the sound is the
   engine's from here, also when it is refused) */
static float *play(glow_sound *snd, uint32_t *frames, double *peak)
{
  static const glow_config cfg = { (float)RATE, 0, 0 };
  enum { Q = 64 };
  float l[Q], r[Q];
  uint32_t total = (uint32_t)(NT * SLOT * RATE); total -= total % Q;
  float *x = (float *)malloc((size_t)total * 2 * sizeof *x);
  glow *g = x ? glow_open(&cfg) : 0;
  if (!g || !glow_put(g, 0, snd)) { if (g) glow_close(g); else glow_sound_free(snd); free(x); return 0; }
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, 0, 0);
  glow_set(g, GS_SOUND, 0, (float)glow_names_of(g)->g_builtin_count());
  glow_set(g, GS_LEVEL, 0, 0.4f);                      /* (the track 12 dB down: the engine's output rounds a loud sound off, and what
                                                          each touch does to the level is to be heard as the voice does it) */
  for (int i = 0; i < 64; i++) glow_render(g, l, r, Q, 0);
  int e = 0; double pk = 0;
  for (uint32_t at = 0; at < total; at += Q) {
    for (; e < nev && EV[e].t * RATE < at + Q; e++) {
      double off = EV[e].t * RATE - at;
      glow_render_midi(g, off > 0 ? (int32_t)off : 0, 1, EV[e].status, EV[e].d1, EV[e].d2);
    }
    glow_render(g, l, r, Q, 0);
    for (int i = 0; i < Q; i++) {
      x[2 * (at + (uint32_t)i)] = l[i]; x[2 * (at + (uint32_t)i) + 1] = r[i];
      if (fabs((double)l[i]) > pk) pk = fabs((double)l[i]);
      if (fabs((double)r[i]) > pk) pk = fabs((double)r[i]);
    }
  }
  glow_close(g);
  *frames = total; *peak = pk;
  return x;
}
/* what the reader made of a preset, to read beside what is heard (app/ag_bank.h: agb_sound, agb_synth) */
static void say(FILE *f, const uint8_t *s, const uint8_t *y)
{
  static const char *const SRC[] = { "STRIKE", "PRESS", "SLIDE", "LIFT", "M1", "M2", "M3" };
  static const char *const DST[] = { "-", "CUT", "RES", "PITCH", "FINE", "MIX", "FM", "POS", "LEVEL", "DRIVE", "NOISE", "SUB", "VIB", "TREM", "LRATE", "LDEPTH", "ATK", "DEC", "REL", "E2", "DET", "PAN", "SPACE", "GLIDE", "SUS" };
  static const char *const RF[] = { "cut", "res", "ktrk", "drive", "a", "d", "s", "r", "a2", "d2", "s2", "r2", "e2cut", "lrate", "lvib", "lcut", "gain", "cho", "dly", "rev" };
  static const char *const YF[] = { "pos", "semi", "det", "mix", "fm", "spread", "sub", "noise", "e2pitch", "e2fm", "e2pos", "ldelay", "lamp", "lpos", "glide", "pan", "lzero", "e2zero" };
  static const char *const WAVE[] = { "none", "sine", "triangle", "saw", "pulse", "VOWELS", "SYNC", "CHIP", "GLASS", "GROWL", "BARS" };
  static const char *const FILT[] = { "off", "LP", "LP24", "BP", "HP" };
  static const char *const SIDE[] = { "", "either way", "up only", "down only" };
  fprintf(f, "waves %s + %s, oct %d, mono %d, filter %s, lfo shape %d, macros [%.11s|%.11s|%.11s]\n", y[0] < 11 ? WAVE[y[0]] : "?", y[1] < 11 ? WAVE[y[1]] : "?",
          (int)(int8_t)s[19], (int)s[18], s[20] < 5 ? FILT[s[20]] : "?", (int)s[21], (const char *)s + 36, (const char *)s + 48, (const char *)s + 60);
  for (int i = 0; i < 20; i++) { float v; memcpy(&v, s + 72 + 4 * i, 4); fprintf(f, "%s%s %.4g", i ? ", " : "", RF[i], (double)v); }
  fprintf(f, "\n");
  for (int i = 0; i < 18; i++) { float v; memcpy(&v, y + 4 + 4 * i, 4); fprintf(f, "%s%s %.4g", i ? ", " : "", YF[i], (double)v); }
  fprintf(f, ", falls %d, lets go %d, envelope 2 falls %d, lets go %d", (int)y[2], (int)y[3], (int)y[76], (int)y[77]);   /* (0 the engine's own way; 64 a straight line over on time, else bent: ag_sounds.h) */
  fprintf(f, "\nroutes:");
  for (int k = 0; k < 8; k++) { const uint8_t *r = s + 152 + 4 * k; if (r[1]) fprintf(f, " %s>%s %d%s", r[0] < 7 ? SRC[r[0]] : "?", r[1] < 25 ? DST[r[1]] : "?", (int)(int8_t)r[3], (r[2] & 15) == 1 ? " squared" : (r[2] & 15) ? " waits" : ""); if (r[1] && (r[2] & 15) > 1) fprintf(f, " %d", r[2] & 15);
    if (r[1] && r[2] >> 4) fprintf(f, " %s", SIDE[r[2] >> 4 & 3]); }
  fprintf(f, "\n");
}
static int words(const char *dir, const char *name, const uint8_t *s, const uint8_t *y)
{
  char path[2048];
  snprintf(path, sizeof path, "%s/%s", dir, name);
  FILE *f = OPEN_W(path);
  if (!f) return 0;
  say(f, s, y);
  return fclose(f) == 0;
}
static void tsv(FILE *f, const char *s)               /* a cell: no tab, no line end */
{
  for (; *s; s++) fputc(*s == '\t' || *s == '\n' || *s == '\r' ? ' ' : *s, f);
}
static const char *const KINDS[] = { "keys", "pluck", "bass", "lead", "pad", "fx", "drums" };

static int run(const char *dir, const char *out)
{
  int nz = 0, voices = 0, sounds = 0, left = 0, bad = 0;
  char **zips = zips_of(dir, &nz), name[64], path[2048];
  FILE *list = 0;
  if (!nz) { fprintf(stderr, "voices: no zip in %s\n", dir); return 2; }
  if (out) {
    folder(out);
    snprintf(path, sizeof path, "%s/voices.tsv", out);
    list = OPEN_W(path);
    snprintf(path, sizeof path, "%s/touches.json", out);
    FILE *t = OPEN_W(path);
    if (!list || !t) { fprintf(stderr, "voices: cannot write into %s\n", out); return 2; }
    fprintf(list, "number\tzip\tpack\tsound\tgiven\tkind\tgain\tmeasured\tpeak\tpeak dry\n");
    fprintf(t, "{\"rate\": %d, \"seconds\": %g, \"slot\": %g, \"on\": %g, \"off\": %g, \"channel\": 2,\n \"touches\": [", RATE, NT * SLOT, SLOT, T_ON, T_OFF);
    for (int k = 0; k < NT; k++) fprintf(t, "%s{\"name\": \"%s\", \"at\": %g, \"note\": %d, \"vel\": %d, \"press\": %d, \"slide\": %d}", k ? ", " : "", TOUCHES[k].name, k * SLOT, TOUCHES[k].note, TOUCHES[k].vel, TOUCHES[k].press, TOUCHES[k].slide);
    fprintf(t, "],\n \"events\": [");
    for (int e = 0; e < nev; e++) {
      int s = EV[e].status & 0xf0;
      if (e) fprintf(t, ", ");
      if (s == 0x90) fprintf(t, "[%g, \"on\", 2, %d, %d]", EV[e].t, EV[e].d1, EV[e].d2);
      else if (s == 0x80) fprintf(t, "[%g, \"off\", 2, %d, %d]", EV[e].t, EV[e].d1, EV[e].d2);
      else if (s == 0xD0) fprintf(t, "[%g, \"press\", 2, %d]", EV[e].t, EV[e].d1);
      else fprintf(t, "[%g, \"cc\", 2, %d, %d]", EV[e].t, EV[e].d1, EV[e].d2);
    }
    fprintf(t, "]}\n");
    fclose(t);
  }
  for (int zi = 0; zi < nz; zi++) {
    size_t n = 0; const char *why = 0;
    uint8_t *data = slurp(dir, zips[zi], &n);
    glow_zip *z = data ? glow_zip_open(data, n, &why) : 0;
    char base[1024];
    snprintf(base, sizeof base, "%s", zips[zi]); base[strlen(base) - 4] = 0;
    glow_scan *sc = z ? glow_scan_zip(z, base, &why) : 0;
    if (!sc) { printf("%s: not read (%s)\n", zips[zi], !data ? "no memory, or it does not open" : why ? why : "?"); bad++; if (z) glow_zip_close(z); free(data); continue; }
    int zs = 0, zv = 0, zl = 0;
    for (int pi = 0; pi < glow_scan_packs(sc); pi++) {
      const glow_ppack *p = glow_scan_pack(sc, pi);
      zl += p->nskipped;
      for (int si = 0; si < p->nsounds; si++) {
        const glow_psound *s = &p->sounds[si];
        zs++;
        if (!s->voice) continue;
        zv++; voices++;
        if (!out) continue;
        glow_made made; void *own = 0; size_t pn = 0; uint32_t frames = 0; double pk = 0, pkd = 0;
        const uint8_t *pre = glow_zip_bytes(z, s->voice->file, &pn, &own, &why);
        snprintf(name, sizeof name, "%03d.preset", voices);
        if (!pre || !spill(out, name, pre, pn)) { printf("%s: voice %d: its preset is not written\n", zips[zi], voices); bad++; }
        free(own);
        glow_sound *snd = glow_pack_prepare(z, s, 0, 0, 0, &made, &why);
        float *x = snd ? play(snd, &frames, &pk) : 0;
        snprintf(name, sizeof name, "%03d.wav", voices);
        if (!x || !wav(out, name, x, frames)) { printf("%s: voice %d: not played (%s)\n", zips[zi], voices, why ? why : "no engine, or the file is not written"); bad++; }
        free(x);
        uint8_t rec[GLOW_SOUND_BYTES]; float zero = 0;
        memcpy(rec, made.sound, sizeof rec);
        snprintf(name, sizeof name, "%03d.txt", voices);
        if (snd) words(out, name, rec, s->voice->synth);
        memcpy(rec + 72 + 4 * 17, &zero, 4); memcpy(rec + 72 + 4 * 18, &zero, 4); memcpy(rec + 72 + 4 * 19, &zero, 4);
        uint8_t syn[GLOW_SYNTH_BYTES];
        memcpy(syn, s->voice->synth, sizeof syn); syn[80] = 0;   /* (nor its own effects: app/ag_bank.h agb_pfx) */
        snd = x ? glow_sound_synth(rec, syn) : 0;
        x = snd ? play(snd, &frames, &pkd) : 0;
        snprintf(name, sizeof name, "%03d-dry.wav", voices);
        if (!x || !wav(out, name, x, frames)) { printf("%s: voice %d: not played dry\n", zips[zi], voices); bad++; }
        free(x);
        fprintf(list, "%03d\t", voices); tsv(list, base); fputc('\t', list); tsv(list, p->name); fputc('\t', list); tsv(list, s->name);
        fputc('\t', list); tsv(list, s->given); fprintf(list, "\t%s\t%.4f\t%d\t%.4f\t%.4f\n", s->cat >= 0 && s->cat < 7 ? KINDS[s->cat] : "?", made.gain, (int)made.measured, pk, pkd);
        fflush(list);
      }
    }
    printf("%s: %d sounds, %d of them synth voices, %d left out\n", zips[zi], zs, zv, zl);
    fflush(stdout);
    sounds += zs; left += zl;
    glow_scan_free(sc); glow_zip_close(z); free(data);
  }
  if (list) fclose(list);
  printf("%d zips: %d sounds, %d of them synth voices%s, %d left out%s\n", nz, sounds, voices, out ? " (each played into its files)" : "", left, bad ? "; SOMETHING WENT WRONG above" : "");
  return bad ? 1 : 0;
}

/* an engine opened again is the same engine: one of its own sounds, the touches, twice, and then with the other
   engine of the build having played in between */
static uint64_t once(int sound)
{
  static const glow_config cfg = { (float)RATE, 0, 0 };
  float l[64], r[64]; uint64_t h = 1469598103934665603ull;
  glow *g = glow_open(&cfg);
  if (!g) return 0;
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, 0, 0);
  glow_set(g, GS_SOUND, 0, (float)sound);
  int e = 0;
  for (uint32_t at = 0; at < 4u * RATE; at += 64) {
    for (; e < nev && EV[e].t * RATE < at + 64; e++) glow_render_midi(g, 0, 1, EV[e].status, EV[e].d1, EV[e].d2);
    glow_render(g, l, r, 64, 0);
    for (int i = 0; i < 64; i++) { uint32_t a, b; memcpy(&a, &l[i], 4); memcpy(&b, &r[i], 4); h = (h ^ a) * 1099511628211ull; h = (h ^ b) * 1099511628211ull; }
  }
  glow_close(g);
  return h;
}
static int self(void)
{
  uint64_t a = once(3), b = once(3), c = once(7), d = once(3), e = once(7);
  int ok = a && c && a == b && a == d && c == e && a != c;
  printf("%s an engine opened again is the same engine to the last bit (%016llx %016llx %016llx; another sound %016llx %016llx)\n",
         ok ? "ok  " : "FAIL", (unsigned long long)a, (unsigned long long)b, (unsigned long long)d, (unsigned long long)c, (unsigned long long)e);
  return ok ? 0 : 1;
}

/* a preset file read alone: what the reader made of it, and (a build that has it) how */
#ifdef GLOW_PRESET_TRACE
extern FILE *glow_preset_trace;
#endif
static int read_one(const char *path)
{
  static uint8_t t[1 << 20];
  uint8_t s[GLOW_SOUND_BYTES], y[GLOW_SYNTH_BYTES];
  FILE *f = OPEN_R(path);
  size_t n = f ? fread(t, 1, sizeof t, f) : 0;
  if (f) fclose(f);
  if (!n) { printf("== %s: not read\n", path); return 1; }
  printf("== %s\n", path);
#ifdef GLOW_PRESET_TRACE
  glow_preset_trace = stdout;
#endif
  if (glow_preset_voice((const char *)t, n, s, y)) say(stdout, s, y); else printf("nothing of it would be heard\n");
  return 0;
}

int main(int argc, char **argv)
{
  events();
  if (argc == 2 && !strcmp(argv[1], "self")) return self();
  if (argc >= 3 && !strcmp(argv[1], "read")) { int bad = 0; for (int i = 2; i < argc; i++) bad |= read_one(argv[i]); return bad; }
  if (argc == 2 || argc == 3) return run(argv[1], argc == 3 ? argv[2] : 0);
  fprintf(stderr, "voices FOLDER        what each zip holds\nvoices FOLDER OUT    every synth voice played into OUT (it stays on this machine)\nvoices read PRESET.. what the reader made of a preset file\nvoices self          this build's own check\n");
  return 2;
}
