/* GlowCore – TROPIC, the Equator2 engine, in a slot of the player's (include/glow_tropic.h says what for).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky). */
#define _POSIX_C_SOURCE 200809L                         /* (clock_gettime) */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#include "glow_engine.h"
#include "glow_tropic.h"
#include "glow_synth.h"
#include "tropic/tropic.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---- what the player says to it (ag_engine.h ag_host), on the audio thread ----------------------------------------- */
#define SETS 12                                       /* big sets a preset may have (it has six sources) */
typedef struct { tropic *t; int n; glow_kept *kept[SETS]; } hosted;
static int seven(float v) { return v <= 0 ? 0 : v >= 1 ? 127 : (int)(v * 127.0f + 0.5f); }
static void say(void *ctx, int what, int at, int ch, int note, float v)
{
  const hosted *h = (const hosted *)ctx;
  tropic *t = h->t;
  switch (what) {
  case AGH_ON: { int s = seven(v); for (int i = 0; i < h->n; i++) glow_kept_note(h->kept[i], note, s ? s : 1); tropic_note_on(t, at, ch, note, s ? s : 1); break; }
  case AGH_OFF: tropic_note_off(t, at, ch, note, seven(v)); break;
  case AGH_BEND: {                                    /* (a finger's whole way is 48 semitones, as every MPE instrument
                                                         sends it; how far the preset goes along is the preset's) */
    float b = v * (8192.0f / 48.0f) + 8192.5f;
    tropic_bend(t, at, ch, b <= 0 ? 0 : b >= 16383 ? 16383 : (int)b);
    break; }
  case AGH_PRESS: tropic_press(t, at, ch, seven(v)); break;
  case AGH_SLIDE: { int c = (int)(64.5f + v * (v < 0 ? 64.0f : 63.0f)); tropic_cc(t, at, ch, 74, c < 0 ? 0 : c > 127 ? 127 : c); break; }
  case AGH_QUIET: tropic_all_sound_off(t, at); break;
  case AGH_MACRO: { float s = tropic_macro_stored(t, note + 1); tropic_macro(t, note + 1, v < 0 ? s * (1.0f + v) : s + (1.0f - s) * v); break; }
  case AGH_TEMPO: tropic_tempo(t, v); break;
  default: break;
  }
}
static void render(void *ctx, float *l, float *r, int n) { tropic_render(((hosted *)ctx)->t, l, r, n); }
static int rate_of(void *ctx, float sr) { return tropic_restart(((hosted *)ctx)->t, sr); }
static void gone(void *ctx)
{
  hosted *h = (hosted *)ctx;
  if (h->t) tropic_close(h->t);                       /* (first: it reads them) */
  for (int i = 0; i < h->n; i++) glow_store_drop(h->kept[i]);
  free(h);
}

/* ---- its samples and wavetables, from whichever zip has them ------------------------------------------------------- */
typedef struct {
  const glow_scan *const *shelf; int n;
  double budget; uint64_t bytes, stored;
  glow_store *store; hosted *h;
  glow_samples *set; glow_table *table;               /* the last ones handed over (the engine has copied them by now) */
  tropic_audio *audio; tropic_region *regions;
  const short **ch;
  char lost[96];                                      /* what the first that was not to be had said */
} finder;
static void put_away(finder *f)
{
  glow_samples_free(f->set); glow_table_free(f->table);
  free(f->audio); free(f->regions); free((void *)f->ch);
  f->set = 0; f->table = 0; f->audio = 0; f->regions = 0; f->ch = 0;
}
static const glow_scan *who_has(finder *f, const char *id, int table)
{
  for (int i = 0; i < f->n; i++) if (glow_scan_has(f->shelf[i], id, table)) return f->shelf[i];
  if (!f->lost[0]) {
    const char *in = f->n ? glow_scan_need(f->shelf[0], id) : 0;
    if (in) snprintf(f->lost, sizeof f->lost, "it needs the zip \"%.60s\"", in);
    else snprintf(f->lost, sizeof f->lost, table ? "a wavetable of it is in none of the zips" : "samples of it are in none of the zips");
  }
  return 0;
}
static int refuse(finder *f, const char *w) { if (!f->lost[0]) snprintf(f->lost, sizeof f->lost, "%s", w ? w : "its samples do not read"); return 0; }
static int find_set(void *ctx, const char *id, tropic_set *out)
{
  finder *f = (finder *)ctx;
  const char *w = 0;
  put_away(f);
  const glow_scan *s = who_has(f, id, 0);
  if (!s) return 0;
  if (!(f->set = glow_samples_open(s, id, &w))) return refuse(f, w);
  glow_samples *g = f->set;
  glow_kept *big = 0;
  if (f->store && glow_store_wants(f->store, g->bytes) && f->h->n < SETS) {
    if (!(big = glow_store_keep(f->store, id, g, &w))) return refuse(f, w);
    f->h->kept[f->h->n++] = big; f->stored += g->bytes; f->bytes += glow_kept_held(big);
  } else {
    if ((double)(f->bytes + g->bytes) > f->budget) return refuse(f, "its samples are larger than a sound may be");
    f->bytes += g->bytes;
  }
  f->audio = (tropic_audio *)calloc((size_t)g->ns, sizeof *f->audio);
  f->ch = (const short **)calloc((size_t)g->ns * 2, sizeof *f->ch);
  f->regions = (tropic_region *)calloc((size_t)g->nz, sizeof *f->regions);
  if (!f->audio || !f->ch || !f->regions) return refuse(f, "no memory");
  for (int k = 0; k < g->ns; k++) {
    if (!big && !glow_samples_decode(g, k, &w)) return refuse(f, w);
    const glow_ssample *m = &g->samples[k];
    for (int c = 0; c < 2; c++) f->ch[2 * k + c] = big ? glow_kept_pcm(big, k, c) : m->pcm[c];
    f->audio[k] = (tropic_audio){ 0, (int)m->ch, (long)m->frames, (double)m->rate, &f->ch[2 * k], big != 0 };
  }
  int nr = 0;
  for (int i = 0; i < g->nz; i++) {
    const glow_szone *z = &g->zones[i];
    if (z->seq != 1) continue;                        /* (the engine takes no turns: the first of them) */
    double root = floor(z->root + 0.5);
    f->regions[nr++] = (tropic_region){ z->sample, (int)root, z->lokey, z->hikey, z->lovel, z->hivel, (long)z->start, (long)z->end,
      z->loop, (long)z->ls, (long)z->le, (float)z->tune, (float)(root - z->root), (float)z->vol, (float)z->pan };
  }
  *out = (tropic_set){ f->audio, g->ns, f->regions, nr };
  return 1;
}
/* A slot may name a wave the synth has by itself ("digital_7") where others have an id. In a library's zips such a wave goes by
   its name's first sixteen letters and digits, written as the 32 hex digits of an id (tools/openpacks: spelled). */
static const char *spelled(const char *id, char out[33])
{
  int hex = 0, other = 0, n = 0;
  for (const char *p = id; *p; p++) {
    int c = *p >= 'A' && *p <= 'Z' ? *p + 32 : *p;
    if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')) hex++; else if (c != '-' && c != '{' && c != '}') other = 1;
  }
  if (hex == 32 && !other) return id;
  for (const char *p = id; *p && n < 32; p++) {
    int c = *p >= 'A' && *p <= 'Z' ? *p + 32 : *p;
    if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z')) { out[n++] = "0123456789abcdef"[c >> 4]; out[n++] = "0123456789abcdef"[c & 15]; }
  }
  while (n < 32) out[n++] = '0';
  out[32] = 0;
  return out;
}
static int find_table(void *ctx, const char *name, tropic_table *out)
{
  char named[33];
  const char *id = spelled(name, named);
  finder *f = (finder *)ctx;
  const char *w = 0;
  put_away(f);
  const glow_scan *s = who_has(f, id, 1);
  if (!s) return 0;
  if (!(f->table = glow_table_open(s, id, &w))) return refuse(f, w);
  f->bytes += (uint64_t)f->table->cycles * GLOW_CYCLE * 2;
  *out = (tropic_table){ f->table->pcm, f->table->cycles };
  return 1;
}

/* ---- made ready ------------------------------------------------------------------------------------------------------ */
/* Middle C with a firm touch that goes on pressing, for so many seconds: its loudest 400 ms, as a sample is measured
   (glow_packs.c voice_loudness does the same with a voice of our own). -200: nothing was heard. A second and a half says
   it for most; one that is still faint then may only be slow, or closed until or unless it is pressed: it is heard for
   longer, pressed after a second, and as hard as can be at the end. */
#define HEAR 1.5
#define HEAR_ON 6.0
#define FAINT (-30.0)
static double spent(void)                             /* this thread's time on the processor, seconds */
{
  struct timespec t;
  return clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t) ? 0 : (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}
double glow_host_loudness(const ag_host *h, float rate, double secs, int faint, float *load)
{
  enum { N = 256 };
  float l[N], r[N], top = 0;
  uint32_t frames = (uint32_t)(secs * rate) / N * N;
  float *x = (float *)malloc((size_t)frames * 2 * sizeof *x);
  int16_t *d = (int16_t *)malloc((size_t)frames * 2 * sizeof *d);
  double lu = -200;
  if (x && d) {
    double c0 = spent();
    int on = 0;
    h->say(h->ctx, AGH_ON, 0, 2, 60, 100 / 127.0f);
    for (uint32_t at = 0; at < frames; at += N) {
      if (on < 1 && at >= (faint ? 1.0 : 0.0) * rate) { h->say(h->ctx, AGH_PRESS, 0, 2, 0, 64 / 127.0f); on = 1; }
      if (on < 2 && faint && at >= 3.5 * rate) { h->say(h->ctx, AGH_PRESS, 0, 2, 0, 1); on = 2; }
      h->render(h->ctx, l, r, N);
      for (int i = 0; i < N; i++) {
        x[2 * (at + (uint32_t)i)] = l[i]; x[2 * (at + (uint32_t)i) + 1] = r[i];
        if (fabsf(l[i]) > top) top = fabsf(l[i]);
        if (fabsf(r[i]) > top) top = fabsf(r[i]);
      }
    }
    *load = (float)((spent() - c0) / secs);
    if (top > 1e-5f) {
      for (uint32_t i = 0; i < frames * 2; i++) d[i] = (int16_t)(x[i] / top * 32000.0f);
      lu = glow_loudness(d, frames, 2, (uint32_t)rate) + 20 * log10(top / 32000.0 * 32768.0);
    }
  }
  free(x); free(d);
  return lu;
}
/* what a macro is called (<MacroDescription:0 Value="...">, or <MacroDescripton:0 as the first presets of Equator 1 have
   it), or MACRO 1 .. */
static void macro_name(char out[12], const char *p, size_t n, int k)
{
  snprintf(out, 12, "MACRO %d", k + 1);
  for (int how = 0; how < 2; how++) {
    char key[40];
    size_t kn = (size_t)snprintf(key, sizeof key, "<MacroDescript%son:%d Value=\"", how ? "" : "i", k);
    for (const char *q = p, *e = p + n; (size_t)(e - q) > kn && (q = (const char *)memchr(q, '<', (size_t)(e - q) - kn)) != 0; q++) {
      int i = 0;
      if (memcmp(q, key, kn)) continue;
      for (q += kn; q < e && *q != '"' && *q != '&' && i < 11; q++) if (*q >= 32 && *q < 127) out[i++] = *q;
      if (i) out[i] = 0;
      return;
    }
  }
}
glow_sound *glow_tropic_prepare(const glow_zip *z, const glow_psound *s, const glow_scan *const *shelf, int n, float rate, double budget,
                                glow_store *store, glow_tropic_made *made, char *why, size_t why_size)
{ return glow_tropic_prepare_with(z, s, shelf, n, 0, 0, rate, budget, store, made, why, why_size); }
glow_sound *glow_tropic_prepare_with(const glow_zip *z, const glow_psound *s, const glow_scan *const *shelf, int n,
                                     const glow_module *const *mods, int nmods, float rate, double budget,
                                     glow_store *store, glow_tropic_made *made, char *why, size_t why_size)
{
  size_t len = 0; void *own = 0; const char *w = 0; char said[256] = "";
  finder f;
  memset(&f, 0, sizeof f);
  if (made) memset(made, 0, sizeof *made);
  if (why && why_size) why[0] = 0;
  const uint8_t *text = s->preset < 0 ? 0 : glow_zip_bytes(z, s->preset, &len, &own, &w);
  if (!text) { if (why) snprintf(why, why_size, "%s", w ? w : "it is no sound for the Equator2 engine"); return 0; }
  int own_synth = glow_synth_kind(glow_zip_name(z, s->preset));
  if (own_synth) {
    glow_sound *snd = 0;
    if (nmods) { if (why) snprintf(why, why_size, "%s: only an Equator2 sound takes it", mods[0]->name); }
    else snd = glow_synth_prepare(own_synth, (const char *)text, len, s, rate, made, why, why_size);
    free(own);
    return snd;
  }
  for (int m = 0; m < nmods; m++) {
    size_t more = 0;
    char *with = tropic_with_module((const char *)text, len, mods[m]->text, mods[m]->n, &more, said, sizeof said);
    free(own);
    if (!with) { if (why) snprintf(why, why_size, "%s: %s", mods[m]->name, said); return 0; }
    own = with; text = (const uint8_t *)with; len = more;   /* (tropic_with_module's texts are malloc's, as the zip's are) */
  }
  hosted *host = (hosted *)calloc(1, sizeof *host);
  if (!host) { free(own); if (why) snprintf(why, why_size, "no memory"); return 0; }
  f.shelf = shelf; f.n = n; f.budget = budget; f.store = store; f.h = host;
  tropic_assets a = { find_set, &f, find_table };
  tropic *t = tropic_open((const char *)text, len, rate, &a, said, sizeof said);
  host->t = t;
  put_away(&f);
  agb_sound b;
  memset(&b, 0, sizeof b);
  for (int m = 0; m < 3; m++) macro_name(b.mac[m], (const char *)text, len, m);
  free(own);
  if (!t) { if (why) snprintf(why, why_size, "%s", f.lost[0] ? f.lost : said[0] ? said : "it does not open"); gone(host); return 0; }
  /* The level of the others: a sample of -11 LUFS, played the same way, comes to this before the volume knob. */
  float load = 0;
  ag_host h = { host, say, render };
  double lu = glow_host_loudness(&h, rate, HEAR, 0, &load);
  if (lu < FAINT && tropic_restart(t, rate)) lu = glow_host_loudness(&h, rate, HEAR_ON, 1, &load);
  double gain = lu > -100 ? pow(10, (GLOW_HOST_LEVEL - lu) / 20) : 1;
  if (!(gain <= 16)) gain = 16;                       /* (floats all the way: nothing coarse is brought up) */
  if (gain < 0.02) gain = 0.02;
  size_t bytes = tropic_bytes(t);
  for (int i = 0; i < host->n; i++) bytes += (size_t)glow_kept_held(host->kept[i]);
  if (tropic_failed(t) || !tropic_restart(t, rate)) { gone(host); if (why) snprintf(why, why_size, "it stopped by itself"); return 0; }
  for (int i = 0; i < 15 && s->name[i]; i++) b.name[i] = s->name[i] >= 32 && s->name[i] < 127 ? s->name[i] : ' ';
  b.cat = (uint8_t)s->cat; b.col[0] = s->col[0] & 0xffffffu; b.col[1] = s->col[1] & 0xffffffu;
  b.cut = 132; b.a = b.a2 = 0.002f; b.d = b.s = 1; b.r = 0.3f; b.d2 = 0.5f; b.r2 = 0.3f; b.gain = (float)gain;
  glow_sound *snd = glow_sound_host((const uint8_t *)&b, &h, bytes, rate_of, gone);
  if (!snd) { gone(host); if (why) snprintf(why, why_size, "no memory"); return 0; }
  if (made) { made->bytes = bytes; made->stored = f.stored; made->lufs = lu; made->gain = gain; made->load = load; }
  return snd;
}
