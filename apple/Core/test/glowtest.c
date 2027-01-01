/* GlowCore's tests – the native engine plays the scripts the page's engine played (golden.mjs), and the layer around it
 * is checked on its own.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 *   glowtest play <script> [quantum] [plain|chunks|stamp|host] [seed] [dump.f32]
 *       the script's checkpoints, one a line, as golden.mjs prints them. How the sound is asked for must not matter:
 *       plain   each event at once, the sound in blocks of the quantum
 *       chunks  the sound in blocks of any length (1 .. 700 frames, from the seed)
 *       stamp   events sent ahead with the time they should play at, the sound in blocks of any length
 *       host    MIDI through the host's own list with frame offsets (an Audio Unit's render events)
 *       With quantum 128 every mode must print exactly golden/<name>.expect.
 *   glowtest unit      the layer's own checks
 *   glowtest threads [seconds] [golden dir]   a screen, a MIDI thread and the audio thread at once (for
 *       -fsanitize=thread); with the scripts' folder, a person's sounds come and go in the slots meanwhile
 *   glowtest diff <a.f32> <b.f32>   how far two dumps are apart
 * test/run.sh builds and runs all of it. */
#define _POSIX_C_SOURCE 200809L
#include "glowcore.h"
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ag_play.h's events, the few these tests send (the engine says what its last one is: checked in unit) */
enum { PE_SELECT = 3, PE_SUSTAIN = 6, PE_PANIC = 17, PE_LAST_KNOWN = 34 };

static int fails;
#define OK(c, ...) do { int ok_ = (c); printf(ok_ ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

/* ---- a script ---------------------------------------------------------------------------------------------------- */
/* a made-up sound for a slot ('z'): its record, its zones, and how each of its samples is made (made.mjs's rule) */
typedef struct { uint32_t frames, rate, ls, le, ch, period, decay, seed; } zsm_t;
typedef struct { int slot, nz, ns; uint8_t sound[GLOW_SOUND_BYTES]; uint8_t *zones; zsm_t *sm; } zop_t;
typedef struct { char op; long a, b, c; uint32_t bits; char name[48]; zop_t *z; } op_t;
static op_t *ops; static int nops;
static int unhex(const char *t, uint8_t *out, size_t n)
{
  if (!t || strlen(t) != 2 * n) return 0;
  for (size_t i = 0; i < n; i++) { unsigned v; if (sscanf(t + 2 * i, "%2x", &v) != 1) return 0; out[i] = (uint8_t)v; }
  return 1;
}
static zop_t *zop_read(char *text)
{
  zop_t *z = (zop_t *)calloc(1, sizeof *z); char *save = 0, *t = strtok_r(text, " \t\r\n", &save);
  if (!t) return 0;
  z->slot = atoi(t);
  t = strtok_r(0, " \t\r\n", &save); z->nz = t ? atoi(t) : 0;
  if (!z->nz) return z;
  t = strtok_r(0, " \t\r\n", &save); z->ns = t ? atoi(t) : 0;
  z->zones = (uint8_t *)malloc((size_t)z->nz * GLOW_ZONE_BYTES); z->sm = (zsm_t *)calloc((size_t)z->ns + 1, sizeof *z->sm);
  if (!unhex(strtok_r(0, " \t\r\n", &save), z->sound, sizeof z->sound)) return 0;
  if (!unhex(strtok_r(0, " \t\r\n", &save), z->zones, (size_t)z->nz * GLOW_ZONE_BYTES)) return 0;
  for (int k = 0; k < z->ns; k++) {
    uint32_t *v = &z->sm[k].frames;
    for (int j = 0; j < 8; j++) { t = strtok_r(0, " \t\r\n", &save); if (!t) return 0; v[j] = (uint32_t)strtoul(t, 0, 10); }
  }
  return z;
}
static long long fdiv(long long a, long long b) { long long q = a / b; if (a % b && (a < 0) != (b < 0)) q--; return q; }
static void made(int16_t *d, const zsm_t *m)
{
  for (uint32_t i = 0; i < m->frames; i++) {
    long long env = m->decay ? 32768 - (long long)((uint64_t)i * m->decay / 16u) : 32768;
    if (env < 0) env = 0;
    for (uint32_t c = 0; c < m->ch; c++) {
      uint32_t ph = (uint32_t)((uint64_t)((i + c * (m->period >> 2)) % m->period) * 65536u / m->period);
      long long tri = ph < 32768u ? (long long)ph * 2 - 32768 : 98303 - (long long)ph * 2;
      uint32_t h = (i * 2u + c + m->seed) * 2654435761u;
      h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
      long long v = fdiv(tri * 3 + ((long long)(h & 0x3fffu) - 8192), 4);
      d[i * m->ch + c] = (int16_t)fdiv(v * env, 32768);
    }
  }
}
static int freed_n;                                   /* sounds the engine has freed (unit counts them) */
static void freed(void *x) { (void)x; freed_n++; }
static glow_sound *zop_sound(const zop_t *z)
{
  glow_sound *s = glow_sound_new(z->sound, z->zones, z->nz, z->ns);
  if (!s) return 0;
  glow_sound_on_free(s, freed, 0);
  for (int k = 0; k < z->ns; k++) {
    const zsm_t *m = &z->sm[k];
    int16_t *p = glow_sound_sample(s, k, m->frames, m->ch, m->rate, m->ls, m->le);
    if (!p) { glow_sound_free(s); return 0; }
    made(p, m);
  }
  return s;
}
static int zop_play(glow *g, const zop_t *z) { return z->nz ? glow_put(g, z->slot, zop_sound(z)) : glow_clear(g, z->slot); }

static int load(const char *path)
{
  FILE *f = fopen(path, "r"); char *line = 0; size_t lcap = 0; int cap = 0;
  if (!f) { fprintf(stderr, "glowtest: no %s\n", path); return 0; }
  for (int i = 0; i < nops; i++) if (ops[i].z) { free(ops[i].z->zones); free(ops[i].z->sm); free(ops[i].z); }
  nops = 0;
  while (getline(&line, &lcap, f) > 0) {
    op_t o; memset(&o, 0, sizeof o); o.op = line[0];
    unsigned long u = 0;
    switch (o.op) {
    case 'z': o.z = zop_read(line + 1); if (!o.z) { fprintf(stderr, "glowtest: a sound's line of %s does not read\n", path); fclose(f); return 0; } break;
    case 'i': case 'r': sscanf(line + 1, "%ld", &o.a); break;
    case 's': sscanf(line + 1, "%ld %ld %lx", &o.a, &o.b, &u); o.bits = (uint32_t)u; break;
    case 'e': case 'm': case 'p': sscanf(line + 1, "%ld %ld %ld", &o.a, &o.b, &o.c); break;
    case 'c': sscanf(line + 1, "%47s %ld", o.name, &o.a); break;
    default: continue;
    }
    if (nops == cap) { cap = cap ? cap * 2 : 1024; ops = (op_t *)realloc(ops, (size_t)cap * sizeof *ops); }
    ops[nops++] = o;
  }
  free(line);
  fclose(f);
  return 1;
}

/* ---- the sound so far: golden.mjs's hash, RMS and peak ---------------------------------------------------------- */
static uint32_t h1, h2; static double ss, pk; static long long hn;
static FILE *dump;
static void heard_reset(void) { h1 = 2166136261u; h2 = 0x12345678u; ss = 0; pk = 0; hn = 0; }
static void heard(const float *l, const float *r, int n)
{
  for (int i = 0; i < n; i++) {
    uint32_t w[2]; memcpy(&w[0], &l[i], 4); memcpy(&w[1], &r[i], 4);
    for (int k = 0; k < 2; k++) { h1 = (h1 ^ w[k]) * 16777619u; h2 = (((h2 << 5) | (h2 >> 27)) ^ w[k]) * 0x85EBCA6Bu; }
    double a = (double)l[i], b = (double)r[i];
    ss += a * a; ss += b * b; hn += 2;
    a = fabs(a); b = fabs(b); if (a > pk) pk = a; if (b > pk) pk = b;
    if (dump) { fwrite(&l[i], 4, 1, dump); fwrite(&r[i], 4, 1, dump); }
  }
}
static int checkpoint(const op_t *o, char *line, size_t cap)
{
  long long rms = (long long)floor(sqrt(hn ? ss / (double)hn : 0.0) * 1e6), peak = (long long)floor(pk * 1e6);
  snprintf(line, cap, "%s %08x%08x rms=%lld peak=%lld", o->name, h1, h2, rms, peak);
  ss = 0; pk = 0; hn = 0;
  return rms >= o->a;
}

static uint32_t rng;
static uint32_t rnd(void) { rng = rng * 1664525u + 1013904223u; return rng >> 8; }

enum { PLAIN, CHUNKS, STAMP, HOST };
#define BASE_NS 5000000000ull
#define MAXB 4096
static float BL[MAXB], BR[MAXB];

/* the script through a glow: its checkpoints into out (lines), -> 0 when one was too quiet or the engine did not open */
static int play(int quantum, int mode, uint32_t seed, char *out, size_t cap)
{
  glow *g = 0; int good = 1; size_t used = 0;
  const double nsf = 1e9 / 48000.0;
  long long pos = 0;                                  /* frames made so far */
  rng = seed; heard_reset(); out[0] = 0;
  for (int i = 0; i < nops; ) {
    const op_t *o = &ops[i];
    if (o->op == 'i') {
      glow_config cfg = { (float)o->a, quantum, 0 };
      if (g) glow_close(g);
      g = glow_open(&cfg);
      if (!g) { fprintf(stderr, "glowtest: the engine did not open\n"); return 0; }
      { const char *kept = getenv("GLOW_KEPT_BACK");  /* (run.sh: voices kept back, as the apps start their engine) */
        if (kept && atoi(kept) > 0) glow_set(g, GS_VOICE_SPARE, 0, (float)atoi(kept)); }
      i++; continue;
    }
    if (!g) return 0;
    if (o->op == 'c') {
      char line[160];
      if (!checkpoint(o, line, sizeof line)) { fprintf(stderr, "glowtest: %s is too quiet: the script proves nothing there\n", o->name); good = 0; }
      used += (size_t)snprintf(out + used, cap - used, "%s\n", line);
      i++; continue;
    }
    /* a window: what happens before any sound of it, then sound with (stamp, host) the events that fall inside it */
    int j = i; long frames = 0; int inside = 0;
    struct { long at; const op_t *o; int idx; } ev[400]; int nev = 0;
    for (; j < nops; j++) {
      const op_t *q = &ops[j];
      if (q->op == 'c' || q->op == 'i') break;
      if (q->op == 'r') { frames += q->a; continue; }
      if (frames == 0) {                              /* before the window's sound: as it comes */
        float v; memcpy(&v, &q->bits, 4);
        uint64_t when = mode == STAMP ? BASE_NS + (uint64_t)((double)pos * nsf) : 0;
        if (q->op == 's') glow_set(g, (int)q->a, (int)q->b, v);
        else if (q->op == 'z') { if (!zop_play(g, q->z)) { fprintf(stderr, "glowtest: slot %d did not take its sound\n", q->z->slot); good = 0; } }
        else if (q->op == 'e') glow_post(g, GLOW_PORT_SCREEN, when, (int)q->a, (int)q->b, (int)q->c);
        else glow_midi(g, GLOW_PORT_SCREEN, when, q->op == 'p', (int)q->a, (int)q->b, (int)q->c);
        continue;
      }
      /* after some sound: only a mode that can say when (and never a setting or a sound, which have no time of
         their own) */
      if (mode == PLAIN || mode == CHUNKS || q->op == 's' || q->op == 'z' || (mode == HOST && q->op == 'e') || nev == 400 || frames > 6000) break;
      ev[nev].at = frames; ev[nev].o = q; ev[nev].idx = j; nev++; inside = 1;
    }
    /* (host) a message at the very end of the window's sound has no frame of this window to fall in: it opens the next */
    while (mode == HOST && nev && ev[nev - 1].at == frames) { nev--; j = ev[nev].idx; }
    if (mode == STAMP)                                /* sent now, to play half a quantum into the frames they belong to */
      for (int k = 0; k < nev; k++) {
        const op_t *q = ev[k].o;
        uint64_t when = BASE_NS + (uint64_t)((double)(pos + ev[k].at) * nsf) + (uint64_t)((double)(quantum / 2) * nsf);
        if (q->op == 'e') glow_post(g, GLOW_PORT_SCREEN, when, (int)q->a, (int)q->b, (int)q->c);
        else glow_midi(g, GLOW_PORT_SCREEN, when, q->op == 'p', (int)q->a, (int)q->b, (int)q->c);
      }
    (void)inside;
    int next = 0;
    for (long done = 0; done < frames; ) {
      long n = mode == PLAIN ? quantum : 1 + (long)(rnd() % 700u);
      if (n > frames - done) n = frames - done;
      if (mode == HOST)
        for (; next < nev && ev[next].at < done + n; next++)
          glow_render_midi(g, (int32_t)(ev[next].at - done), ev[next].o->op == 'p', (int)ev[next].o->a, (int)ev[next].o->b, (int)ev[next].o->c);
      glow_render(g, BL, BR, (int32_t)n, mode == STAMP || mode == HOST ? BASE_NS + (uint64_t)((double)(pos + done) * nsf) : 0);
      heard(BL, BR, (int)n);
      done += n;
    }
    pos += frames;
    i = j;
  }
  if (g) {
    glow_stats st; glow_stats_read(g, &st);
    if (st.dropped) { fprintf(stderr, "glowtest: %llu events were dropped\n", (unsigned long long)st.dropped); good = 0; }
    glow_close(g);
  }
  return good;
}

/* ---- the layer's own checks ------------------------------------------------------------------------------------- */
static void render(glow *g, int frames)
{
  while (frames > 0) { int n = frames > MAXB ? MAXB : frames; glow_render(g, BL, BR, n, 0); heard(BL, BR, n); frames -= n; }
}
static void unit(const char *golden_dir)
{
  static float snap[1024];
  glow_config cfg = { 48000.0f, 0, 0 };
  glow_stats st;
  /* opening */
  { glow_config bad = cfg; bad.sample_rate = 100.0f; OK(glow_open(&bad) == 0, "a sample rate that is none is refused");
    bad = cfg; bad.quantum = 48; OK(glow_open(&bad) == 0, "a quantum that is no multiple of 32 is refused");
    bad = cfg; bad.quantum = 512; OK(glow_open(&bad) == 0, "and one over the engine's block"); }
  glow *g = glow_open(&cfg);
  OK(g != 0 && glow_quantum(g) == 32 && glow_sample_rate(g) == 48000.0f, "an engine opens: 32 frames at a time, 48 kHz");
  if (!g) return;
  { int n = glow_engines(); glow *more[16]; int got = 0;
    for (int k = 0; k < n + 1 && k < 16; k++) { more[k] = glow_open(&cfg); got += more[k] != 0; }
    OK(got == n - 1, "this build holds %d engine(s): no more open at once (%d more opened)", n, got);
    for (int k = 0; k < n + 1 && k < 16; k++) glow_close(more[k]); }
  /* the screens' copy */
  const glow_names *q = glow_names_of(g);
  OK(q->g_sound_count() >= 31 && !strcmp(q->g_sound_name(0), "AFTERGLOW"), "%d sounds, the first %s", q->g_sound_count(), q->g_sound_name(0));
  OK(glow_snap_len(g) == 16 + (int)glow_get(g, GS_N_VOICES, 0) * 8 + (int)glow_get(g, GS_N_FX_SLOTS, 0) * 2 + 52 + 4 * (2 + 12) + 9 + 4 + 24 + 28, "a picture is %d floats (after the slots 4 are the punch-ins, 24 the letters, 28 the hub's live modulation)", glow_snap_len(g));
  OK((int)glow_get(g, GS_PE_LAST, 0) == PE_LAST_KNOWN, "the player's events are numbered as this test has them (the last is %d)", (int)glow_get(g, GS_PE_LAST, 0));
  { /* the loop slots in the picture, after the tail: a 1-bar loop in slot 1 of track 1, slot 2 queued, then in */
    static float s[1024];
    int o = 16 + (int)glow_get(g, GS_N_VOICES, 0) * 8 + (int)glow_get(g, GS_N_FX_SLOTS, 0) * 2 + 52, at = o + 4 * 14;
    glow_set(g, GS_CLICK, 0, 3); glow_set(g, GS_TEMPO, 0, 120);
    glow_post(g, GLOW_PORT_SCREEN, 0, 10, 0, 0); render(g, 2400);
    glow_post(g, GLOW_PORT_SCREEN, 0, 1, 7, 100); render(g, 4800); glow_post(g, GLOW_PORT_SCREEN, 0, 1, 7, 0);
    render(g, 4800 * 16);
    glow_post(g, GLOW_PORT_SCREEN, 0, 10, 0, 0); render(g, 4800 * 4);
    while (glow_snapshot(g, s, 1024)) { }
    int laid = s[o] == 0 && s[o + 1] == -1 && s[o + 2] == 1 && s[o + 3] == 0 && s[at] == -1 && s[at + 1] == 1 && s[at + 3] == -1;
    glow_post(g, GLOW_PORT_SCREEN, 0, 24, 0, 1); render(g, 2400);
    while (glow_snapshot(g, s, 1024)) { }
    int queued = s[o + 1] == 1 && s[at] > 0 && s[at] <= 4;
    render(g, 4800 * 22);
    while (glow_snapshot(g, s, 1024)) { }
    int in = s[o] == 1 && s[o + 1] == -1 && s[o + 2] == 1 && s[o + 3] == 0 && s[at] == -1;
    OK(laid && queued && in, "the picture's loop slots: a bar in slot 1, slot 2 queued, then in on the bar line (%d %d %d)", laid, queued, in);
    glow_post(g, GLOW_PORT_SCREEN, 0, 13, 0, 0); render(g, 4800 * 4);
    glow_post(g, GLOW_PORT_SCREEN, 0, 17, 0, 0); render(g, 4800 * 200);   /* (the room rings out) */
    glow_set(g, GS_CLICK, 0, 0);
  }
  glow_set(g, GS_KEY, 0, 0); glow_set(g, GS_SCALE, 0, 1); glow_set(g, GS_CH_ON, 0, 1);
  { char names[96] = ""; for (int d = 0; d < 7; d++) { int n = q->g_degree_chord(0, d); strcat(names, q->g_chord_name(q->g_degree_root(), q->g_degree_ivs(), n)); strcat(names, d < 6 ? " " : ""); }
    OK(!strcmp(names, "Cm Ddim Eb Fm Gm Ab Bb"), "the screens' copy names C minor's chords at once: %s", names); }
  glow_set(g, GS_CH_ON, 0, 0);
  glow_view(g, 3); int kn = q->g_grid_n(), k0 = q->g_grid_note(3, 0, 0);
  glow_view(g, 0); int mn = q->g_grid_n(), m0 = q->g_grid_note(0, 0, 0);
  OK(kn == 4 && k0 == 36 && mn == 5 && m0 == 48, "the grid of the track it shows: a kit's 4 x 4 from C1, a melodic one's 5 x 5 from the key");
  /* silence, a finger, the picture */
  heard_reset(); render(g, 4800);
  OK(pk == 0.0, "nothing played: silence");
  OK(glow_snapshot(g, snap, 1024) == 1 && snap[1] == 0.0f, "a picture comes, with no voice in it");
  OK(glow_snapshot(g, snap, 1024) == 0, "and no second one until the engine has made more sound");
  glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0xB1, 74, 64); glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x91, 60, 100);
  OK(!glow_idle(g), "a note sent waits for the audio thread");
  heard_reset(); render(g, 12800);
  OK(glow_idle(g) && pk > 0.05 && pk <= 1.0, "a finger sounds (peak %.3f)", pk);
  OK(glow_snapshot(g, snap, 1024) == 1 && snap[1] >= 1.0f && snap[3] == 1.0f, "the picture has its voice and its finger (%g voices)", (double)snap[1]);
  glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x81, 60, 0);
  render(g, 48000 * 8);
  glow_snapshot(g, snap, 1024);
  OK(snap[1] == 0.0f && snap[3] == 0.0f, "let go, it ends");
  /* the host's own blocks: any length */
  { static const int LEN[] = { 1, 31, 32, 33, 63, 64, 100, 128, 255, 441, 480, 512, 1024, 4096, 7, 1 };
    glow_stats_read(g, &st); uint64_t f0 = st.frames, b0 = st.blocks; long asked = 0;
    for (unsigned k = 0; k < sizeof LEN / sizeof LEN[0]; k++) { glow_render(g, BL, BR, LEN[k], 0); asked += LEN[k]; }
    glow_stats_read(g, &st);
    OK(st.frames - f0 >= (uint64_t)asked && st.frames - f0 < (uint64_t)asked + 32 && st.blocks - b0 == sizeof LEN / sizeof LEN[0] && st.longest == 4096,
       "blocks of any length: %ld frames asked, %llu made (never 32 ahead)", asked, (unsigned long long)(st.frames - f0)); }
  /* the screen's port never drops: 5000 events with no sound between them wait, in order */
  { glow_stats_read(g, &st); uint64_t e0 = st.events;
    for (int k = 0; k < 4999; k++) glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, k & 3, 0);
    glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, 2, 0);
    glow_stats_read(g, &st);
    OK(st.waited >= 3000 && st.dropped == 0 && !glow_idle(g), "5000 of the screen's events with no sound between: %llu wait for room, none dropped", (unsigned long long)st.waited);
    for (int k = 0; k < 100 && !glow_idle(g); k++) { glow_pump(g); render(g, 32); }   /* (the engine takes 120 before a block) */
    render(g, 4800); glow_snapshot(g, snap, 1024); glow_stats_read(g, &st);
    OK(glow_idle(g) && st.events - e0 == 5000 && snap[2] == 2.0f, "all 5000 played in order (the last selected track 3: the picture says %g)", (double)snap[2] + 1); }
  /* another port's queue is bounded: it drops and counts */
  { int sent = 0; for (int k = 0; k < 3000; k++) sent += glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0xB0, 1, k & 127);
    glow_stats_read(g, &st);
    OK(sent == 1024 && st.dropped == 3000 - 1024, "a MIDI port holds 1024 events between two blocks: %d queued, %llu dropped and counted", sent, (unsigned long long)st.dropped);
    render(g, 64); OK(glow_idle(g), "and they are taken with the next frames"); }
  /* times: an event waits for its time, one stamped absurdly far ahead does not */
  { const uint64_t T0 = 77000000000ull; const double nsf = 1e9 / 48000.0;
    glow_post(g, GLOW_PORT_AUX, T0 + (uint64_t)(1000 * nsf), PE_SELECT, 1, 0);
    glow_render(g, BL, BR, 512, T0); OK(!glow_idle(g), "an event for frame 1000 does not play in frames 0..511");
    glow_render(g, BL, BR, 512, T0 + (uint64_t)(512 * nsf)); OK(glow_idle(g), "it plays in 512..1023");
    glow_post(g, GLOW_PORT_AUX, T0 + 3600000000000ull, PE_SELECT, 0, 0);
    glow_render(g, BL, BR, 64, T0 + (uint64_t)(1024 * nsf)); OK(glow_idle(g), "an event an hour ahead is on no clock of ours: it plays at once"); }
  glow_close(g);

  /* a person's own sounds in the slots (the made-up ones of golden/slots.txt) */
  { char path[512]; const zop_t *zs[8]; int nzs = 0;
    snprintf(path, sizeof path, "%s/slots.txt", golden_dir);
    if (load(path)) for (int k = 0; k < nops && nzs < 8; k++) if (ops[k].op == 'z' && ops[k].z->nz) zs[nzs++] = ops[k].z;
    g = nzs >= 4 ? glow_open(&cfg) : 0;
    OK(g != 0, "the made-up sounds of %s: %d", path, nzs);
    if (g) {
      q = glow_names_of(g);
      const int B = q->g_builtin_count(); int made_n = 0; freed_n = 0;
      OK(q->g_slots() == 24 && q->g_slot_zones() == 512 && B == 31, "%d slots of %d zones after the %d built-in sounds", q->g_slots(), q->g_slot_zones(), B);
      glow_sound *s = zop_sound(zs[0]); made_n++;
      size_t bytes = s ? glow_sound_bytes(s) : 0;
      OK(bytes == (size_t)(24000 + 2 * 30000 + 9000) * 2 && glow_slot(g, 2) == GLOW_SLOT_EMPTY, "a sound of three samples is made: %zu bytes", bytes);
      OK(glow_put(g, 2, s) == 1 && glow_slot(g, 2) == GLOW_SLOT_COMING && glow_slot_bytes(g, 2) == bytes && !strcmp(q->g_sound_name(B + 2), "MADE KEYS") && !q->g_sound_is_kit(B + 2),
         "put in slot 3, the screens' copy names it at once (%s); the audio thread has not taken it yet", q->g_sound_name(B + 2));
      OK(glow_put(g, 3, s) == 0 && freed_n == 0, "a sound an engine has is not put twice");
      glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, 0, 0); glow_set(g, GS_SOUND, 0, (float)(B + 2));
      glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x91, 50, 100);
      heard_reset(); render(g, 9600);
      OK(glow_slot(g, 2) == GLOW_SLOT_PLAYS && pk > 0.02, "with the next frames it plays (peak %.3f)", pk);
      /* another sound into the slot while the note rings */
      OK(glow_put(g, 2, zop_sound(zs[1])) == 1 && freed_n == 0, "another put in its slot: the first is not freed while the audio thread may read it"); made_n++;
      render(g, 4800); while (glow_snapshot(g, snap, 1024)) { }
      OK(freed_n == 1 && snap[1] == 0.0f && !strcmp(q->g_sound_name(B + 2), "MADE PAD"), "after the next frames the note has stopped and the first sound is freed, once, on this thread");
      /* what is not sane is refused, and freed */
      { uint8_t zb[3 * GLOW_ZONE_BYTES]; memcpy(zb, zs[0]->zones, sizeof zb); zb[GLOW_ZONE_BYTES + 8] = 7;
        zop_t bad = *zs[0]; bad.zones = zb;
        int f0 = freed_n;
        int r1 = glow_put(g, 2, zop_sound(&bad)); made_n++;                       /* a zone names a sample that is not there */
        glow_sound *half = glow_sound_new(zs[0]->sound, zs[0]->zones, 3, 3); glow_sound_on_free(half, freed, 0); made_n++;
        int16_t *p0 = glow_sound_sample(half, 0, 100, 1, 48000, 0, 0);
        int twice = glow_sound_sample(half, 0, 100, 1, 48000, 0, 0) != 0, loop = glow_sound_sample(half, 1, 100, 1, 48000, 50, 101) != 0;
        int chans = glow_sound_sample(half, 1, 100, 3, 48000, 0, 0) != 0, rate = glow_sound_sample(half, 1, 100, 1, 100, 0, 0) != 0, far = glow_sound_sample(half, 3, 100, 1, 48000, 0, 0) != 0;
        int r2 = glow_put(g, 2, half);                                             /* two of its samples were never given */
        int r3 = glow_put(g, 24, zop_sound(zs[0])), r4 = glow_put(g, -1, zop_sound(zs[0])); made_n += 2;
        static uint8_t many[513 * GLOW_ZONE_BYTES]; for (int k = 0; k < 513; k++) memcpy(many + k * GLOW_ZONE_BYTES, zs[1]->zones, GLOW_ZONE_BYTES);
        zop_t wide = *zs[1]; wide.zones = many; wide.nz = 513;
        int r5 = glow_put(g, 2, zop_sound(&wide)); made_n++;
        OK(p0 && !twice && !loop && !chans && !rate && !far, "a sample given twice, a loop past its end, three channels, a rate of 100 Hz, a sample past the last: refused");
        OK(!r1 && !r2 && !r3 && !r4 && !r5 && freed_n - f0 == 5, "a zone without its sample, a sound not whole, a slot that is none, 513 zones: refused, and each freed (%d)", freed_n - f0);
        render(g, 64);
        OK(glow_slot(g, 2) == GLOW_SLOT_PLAYS && !strcmp(q->g_sound_name(B + 2), "MADE PAD"), "and the slot holds what it held"); }
      /* samples the host keeps */
      { static int16_t mine[4000]; zsm_t m = { 2000, 48000, 0, 0, 2, 60, 0, 5 }; made(mine, &m);
        glow_sound *h = glow_sound_new(zs[1]->sound, zs[1]->zones, 1, 1); glow_sound_on_free(h, freed, 0); made_n++;
        int at = glow_sound_sample_at(h, 0, mine, 2000, 2, 48000, 500, 1500), f0 = freed_n;
        OK(at && glow_put(g, 7, h) == 1, "a sound whose samples the host keeps is put");
        glow_set(g, GS_SOUND, 1, (float)(B + 7)); glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, 1, 0);
        render(g, 64);                                /* (a track is selected with the next frames: then its note) */
        glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x92, 57, 110);
        heard_reset(); render(g, 9600);
        OK(pk > 0.02 && glow_clear(g, 7) == 1 && glow_slot(g, 7) == GLOW_SLOT_EMPTY && freed_n == f0, "it plays from there (peak %.3f); its slot emptied, it is not told yet", pk);
        heard_reset(); render(g, 64); render(g, 48000 * 3); heard_reset(); render(g, 4800); glow_pump(g);
        OK(freed_n == f0 + 1 && pk < 1e-4, "after the next frames the host is told once that its memory is free, and its note has ended (%d told, peak %.6f)", freed_n - f0, pk); }
      /* an audio thread that is not running: 64 sounds may wait for it, no more */
      { int took = 0, f0 = freed_n;
        for (int k = 0; k < 70; k++) { took += glow_put(g, k % 24, zop_sound(zs[3])); made_n++; }
        OK(took == 64 && freed_n - f0 == 6 && !glow_idle(g), "70 puts with no sound between: 64 wait for the audio thread, 6 are refused and freed");
        render(g, 64); glow_pump(g);
        int plays = 0; for (int k = 0; k < 24; k++) plays += glow_slot(g, k) == GLOW_SLOT_PLAYS;
        OK(glow_idle(g) && plays == 24 && freed_n - f0 == 6 + 40 + 1, "taken with the next frames: 24 slots play, the 40 they replaced and the pad are freed (%d)", freed_n - f0); }
      /* what the engine's sounds weigh: its slots', and what the audio thread has not let go of yet */
      { glow_sound *a = zop_sound(zs[0]), *b = zop_sound(zs[1]); made_n += 2;
        const size_t w3 = glow_slot_bytes(g, 9), wa = glow_sound_bytes(a), wb = glow_sound_bytes(b); int f0 = freed_n;
        OK(w3 > 0 && glow_sounds_bytes(g) == 24 * w3, "the engine's sounds weigh what its 24 slots hold (%zu bytes)", glow_sounds_bytes(g));
        int p1 = glow_put(g, 0, a); size_t before = glow_sounds_bytes(g);
        render(g, 64);
        OK(p1 && before == 24 * w3 + wa && glow_sounds_bytes(g) == 23 * w3 + wa && freed_n == f0 + 1,
           "a sound put over another: both weigh until the audio thread has let go of the first");
        /* the same engine at another rate, where it is */
        glow_set(g, GS_SOUND, 3, (float)(B + 5));
        int p2 = glow_put(g, 1, b);                   /* (the audio thread never takes this one: no frames before the reopen) */
        glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0x90, 60, 100);
        glow_config c44 = { 44100.0f, 0, 0 }, none = { 100.0f, 0, 0 };
        OK(p2 && glow_reopen(g, &none) == 0 && glow_sample_rate(g) == 48000.0f && glow_slot(g, 1) == GLOW_SLOT_COMING, "a reopen at a rate that is none is refused: the engine is as it was");
        int ok = glow_reopen(g, &c44); q = glow_names_of(g);
        int plays = 0; for (int k = 0; k < 24; k++) plays += glow_slot(g, k) == GLOW_SLOT_PLAYS;
        glow_stats_read(g, &st);
        OK(ok == 1 && glow_sample_rate(g) == 44100.0f && glow_quantum(g) == 32 && glow_idle(g) && st.frames == 0 && glow_get(g, GS_SOUND, 3) != (float)(B + 5),
           "opened again at 44.1 kHz in its place: a fresh engine, nothing waits in its queues");
        OK(plays == 24 && !strcmp(q->g_sound_name(B), "MADE KEYS") && !strcmp(q->g_sound_name(B + 1), "MADE PAD") && glow_sounds_bytes(g) == 22 * w3 + wa + wb && freed_n == f0 + 2,
           "its 24 slots hold what was last put in them (%s, %s, ...), and the sound that waited to be let go is freed", q->g_sound_name(B), q->g_sound_name(B + 1));
        heard_reset(); render(g, 4410); glow_stats_read(g, &st);
        OK(pk == 0.0 && st.quiet == 4410 && st.frames >= 4410, "a tenth of a second of nothing: the engine says it has been quiet for 4410 frames");
        glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, 0, 0); glow_set(g, GS_SOUND, 0, (float)B);
        render(g, 64); glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x91, 50, 100);
        heard_reset(); render(g, 4410); glow_stats_read(g, &st);
        OK(pk > 0.02 && st.quiet < 4410, "and a slot's sound plays at the new rate (peak %.3f): quiet no longer (%llu frames)", pk, (unsigned long long)st.quiet); }
      glow_close(g);
      OK(freed_n == made_n, "closed: every sound made was freed once (%d of %d)", freed_n, made_n);
    }
  }

  /* opened again, the engine is the one the program started with: a whole script after another equals it alone */
  { char first[4096], again[4096], path[512];
    snprintf(path, sizeof path, "%s/player.txt", golden_dir);
    if (load(path)) {
      int a = play(128, PLAIN, 1, first, sizeof first);
      snprintf(path, sizeof path, "%s/fx.txt", golden_dir); load(path);
      char other[4096]; play(32, CHUNKS, 7, other, sizeof other);
      snprintf(path, sizeof path, "%s/player.txt", golden_dir); load(path);
      int b = play(128, PLAIN, 1, again, sizeof again);
      OK(a && b && !strcmp(first, again), "opened again after another script played, the engine makes the same sound to the last bit");
    } else OK(0, "the scripts of %s", golden_dir);
  }
}

/* ---- two instruments at once -------------------------------------------------------------------------------------- */
/* What a Lightpad and a LUMI send when a hand is on each: both count their fingers from channel 2. The judge is the same
   music with the channels kept apart by hand (the second instrument's moved to 9 and up), played by an engine that is
   told nothing of sources: the engine keeps nothing else by a channel, so the two must make the same sound. */
typedef struct { int src, pad, status, d1, d2; } msg_t;
enum { T_LP = 1, T_LUMI = 2 };
static const msg_t TWO[] = {
  { T_LP, 1, 0xE1, 0, 64 }, { T_LP, 1, 0xD1, 30, 0 }, { T_LP, 1, 0xB1, 74, 64 }, { T_LP, 1, 0x91, 60, 100 }, { 0 },
  { T_LUMI, 0, 0xE1, 0, 64 }, { T_LUMI, 0, 0x91, 67, 90 }, { 0 },                     /* (the LUMI's first finger: channel 2 too) */
  { T_LP, 1, 0xE1, 0, 70 }, { T_LP, 1, 0xD1, 90, 0 }, { 0 },                           /* the pad's finger glides up and presses */
  { T_LUMI, 0, 0xD1, 40, 0 }, { T_LUMI, 0, 0xE1, 0, 60 }, { T_LUMI, 0, 0xB1, 74, 20 }, { 0 },   /* the key bends down */
  { T_LP, 1, 0xE2, 0, 64 }, { T_LP, 1, 0x92, 64, 80 }, { 0 },
  { T_LP, 1, 0x81, 60, 40 }, { T_LP, 1, 0xE1, 0, 64 }, { T_LP, 1, 0xD1, 0, 0 }, { 0 },  /* the pad's first finger leaves; its channel is put back */
  { T_LUMI, 0, 0xE1, 0, 72 }, { 0 },                                                   /* the key still bends */
  { T_LP, 1, 0xD1, 50, 0 }, { T_LP, 1, 0x91, 55, 110 }, { 0 },
  { T_LUMI, 0, 0x81, 67, 30 }, { T_LP, 1, 0xE1, 0, 58 }, { 0 },
  { T_LP, 1, 0x81, 55, 0 }, { T_LP, 1, 0x82, 64, 0 }, { 0 } };
static uint32_t two(int how, double *peak)            /* 0: as the instruments send it, sources told; 1: channels apart by hand; 2: no source told */
{
  glow_config cfg = { 48000.0f, 0, 0 };
  glow *g = glow_open(&cfg);
  if (!g) return 0;
  heard_reset();
  for (unsigned i = 0; i < sizeof TWO / sizeof TWO[0]; i++) {
    const msg_t *m = &TWO[i];
    if (!m->src) { render(g, 4800); continue; }
    if (how == 0) glow_midi_from(g, GLOW_PORT_MIDI, m->src, 0, m->pad, m->status, m->d1, m->d2);
    else glow_midi(g, GLOW_PORT_MIDI, 0, m->pad, how == 1 && m->src == T_LUMI ? m->status + 7 : m->status, m->d1, m->d2);
  }
  render(g, 9600);
  glow_close(g);
  if (peak) *peak = pk;
  return h1;
}
static float held(glow *g) { static float s[1024]; render(g, 4800); while (glow_snapshot(g, s, 1024)) { } return s[3]; }   /* the fingers down, as the picture has them */
static float bend_of(glow *g, int note)               /* how far the voice that plays this note is bent, in semitones */
{
  static float s[1024];
  render(g, 4800); while (glow_snapshot(g, s, 1024)) { }
  for (int v = 0, n = (int)glow_get(g, GS_N_VOICES, 0); v < n; v++) { const float *p = s + 16 + v * 8; if ((int)p[1] == note && p[5] > 0.0f) return p[2] - p[1]; }
  return -99.0f;
}
static float press_of(glow *g, int note)              /* how hard the voice that plays this note is pressed */
{
  static float s[1024];
  render(g, 4800); while (glow_snapshot(g, s, 1024)) { }
  for (int v = 0, n = (int)glow_get(g, GS_N_VOICES, 0); v < n; v++) { const float *p = s + 16 + v * 8; if ((int)p[1] == note && p[5] > 0.0f) return p[3]; }
  return -99.0f;
}
static void together(void)
{
  double p = 0; const uint32_t apart = two(1, &p), told = two(0, 0), mixed = two(2, 0);
  OK(p > 0.02 && told == apart, "a Lightpad and a LUMI at once, both from channel 2: each finger bends its own note, to the last bit as with the channels kept apart by hand");
  OK(mixed != apart, "(without a number for each instrument it is another sound: they bent each other's notes)");
  glow_config cfg = { 48000.0f, 0, 0 };
  glow *g = glow_open(&cfg);
  if (!g) { OK(0, "an engine"); return; }
#define FROM(src, pad, st, a, b) glow_midi_from(g, GLOW_PORT_MIDI, src, 0, pad, st, a, b)
  FROM(1, 1, 0x91, 60, 100); FROM(2, 0, 0x91, 67, 90); FROM(2, 0, 0x92, 71, 90);
  OK(held(g) == 3.0f, "three fingers on two instruments");
  FROM(2, 0, 0xB1, 123, 0);
  OK(held(g) == 1.0f, "one of them says ALL NOTES OFF: its own two let go, the other's finger stays");
  FROM(2, 0, 0x91, 67, 90); FROM(2, 0, 0x94, 72, 90); held(g);
  glow_source(g, 2, 0); FROM(2, 0, 0x93, 70, 90);
  OK(held(g) == 1.0f, "one unplugged with two notes down: they let go, and what it had still on its way is passed over");
  glow_source(g, 2, 1); FROM(2, 0, 0x91, 67, 90);
  OK(held(g) == 2.0f, "plugged in again it plays");
  FROM(1, 1, 0x81, 60, 0); FROM(2, 0, 0x81, 67, 0);
  OK(held(g) == 0.0f, "and nothing is left held");
  /* more fingers than channels, from three instruments: every one of them lets go again */
  for (int s = 1; s <= 3; s++) for (int k = 0; k < 8; k++) FROM(s, 1, 0x91 + k, 36 + s * 12 + k, 90);
  held(g);
  for (int s = 1; s <= 3; s++) for (int k = 0; k < 8; k++) FROM(s, 1, 0x81 + k, 36 + s * 12 + k, 0);
  OK(held(g) == 0.0f, "24 fingers on three instruments, more than MPE has channels: all of them let go again");
  /* a screen's letGo() with fingers down, then new ones: the channels are free again */
  FROM(1, 1, 0x91, 60, 100); FROM(2, 0, 0x91, 67, 90); held(g);
  glow_post(g, GLOW_PORT_SCREEN, 0, 4, 0, 0);
  OK(held(g) == 0.0f, "everything let go by the app (PE_LINK_LOST)");
  FROM(1, 1, 0x91, 62, 100); FROM(1, 1, 0x81, 62, 0);
  OK(held(g) == 0.0f, "and a finger after it comes and goes");
  /* how far a full bend goes (RPN 0, three messages), with another instrument's in between on the same channel */
  FROM(1, 1, 0xB1, 101, 0); FROM(2, 0, 0xB1, 99, 1);
  FROM(1, 1, 0xB1, 100, 0); FROM(2, 0, 0xB1, 98, 5); FROM(2, 0, 0x91, 40, 90);
  FROM(1, 1, 0xB1, 6, 24); FROM(2, 0, 0xB1, 6, 1);
  FROM(1, 1, 0x91, 60, 100); FROM(1, 1, 0xE1, 0, 0);
  { const float b = bend_of(g, 60); OK(fabsf(b + 24.0f) < 0.01f, "one says a full bend is 24 semitones while the other sets something else on the same channel: 24 it is (%.2f)", (double)-b); }
  FROM(1, 1, 0xB1, 101, 0); FROM(1, 1, 0xB1, 100, 6); FROM(1, 1, 0xB1, 6, 15); FROM(1, 1, 0xB2, 6, 7); FROM(1, 1, 0xE1, 0, 0);
  { const float b = bend_of(g, 60); OK(fabsf(b + 24.0f) < 0.01f, "how many channels it plays on (RPN 6), and a CC 6 that chose nothing, leave it so (%.2f)", (double)-b); }
  /* a key let go late: its instrument's notes were ended for it (unplugged and back, ALL NOTES OFF, the app's letGo),
     and the key's own lift arrives afterwards. Its channel's number is by then another instrument's finger. */
  FROM(1, 1, 0x81, 60, 0); FROM(2, 0, 0x81, 40, 0);
  FROM(1, 1, 0x91, 84, 100); FROM(2, 0, 0x91, 84, 90); held(g);
  glow_source(g, 2, 0); glow_source(g, 2, 1); FROM(2, 0, 0x81, 84, 0);
  OK(held(g) == 1.0f, "an instrument's notes are ended for it, then its key lifts: the other's same note on that channel plays on");
  FROM(2, 0, 0x91, 84, 90); FROM(2, 0, 0xB1, 123, 0); FROM(2, 0, 0x81, 84, 0);
  OK(held(g) == 1.0f, "the same after its ALL NOTES OFF");
  glow_post(g, GLOW_PORT_SCREEN, 0, 4, 0, 0); held(g); FROM(1, 1, 0x91, 84, 100); FROM(2, 0, 0x81, 84, 0);
  OK(held(g) == 1.0f, "and after the app let everything go: a finger that came since stays down");
  FROM(1, 1, 0x81, 84, 0);
  OK(held(g) == 0.0f, "its own lift lets it go");
  FROM(1, 0, 0x92, 86, 100); FROM(2, 0, 0x92, 86, 90);
  { const float was = press_of(g, 86); glow_source(g, 2, 0); glow_source(g, 2, 1); FROM(2, 0, 0xA2, 86, 127);
    const float is = press_of(g, 86); OK(was > -1.0f && is == was, "nor does its pressure on such a key press the other's (%.2f, %.2f)", (double)was, (double)is); }
  FROM(1, 0, 0x82, 86, 0);
  OK(held(g) == 0.0f, "(and that one lets go)");
#undef FROM
  glow_close(g);
}

/* ---- a stage: three instruments, a track each ---------------------------------------------------------------------- */
/* A Lightpad either side of a keyboard, each with an instrument of its own (glow_source_track), played at once while a
   fourth track is the one selected. The judge is the engine itself, told nothing of sources: the same music with every
   instrument's channels kept apart by hand and its track selected just before it plays (the engine takes a PE_SELECT
   with its next 32 frames, so both ways wait that long before each instrument's turn). The engine keeps a note on the
   track it started on, and nothing else it does asks which track is selected: so the two must make the same sound, to
   the last bit. */
enum { S_LEFT = 1, S_KEYS = 2, S_RIGHT = 3, S_BOTH = 4, S_POST = -1, S_REST = -2 };
enum { PE_SIDE = 5, PE_REC = 10 };
static const int SEAT[4] = { 0, 3, 0, 1 };            /* the left pad plays the kit's track, the keys the first, the right pad the second */
static const int APART[4] = { 0, 0, 5, 10 };          /* by hand: the keys' fingers from channel 7, the right pad's from 12 */
static const msg_t STAGE[] = {
  { S_KEYS, 0, 0x90, 60, 100 }, { 0 },                                                 /* a key on channel 1 */
  { S_LEFT, 1, 0x91, 36, 110 }, { 0 },                                                 /* the left pad: a drum */
  { S_RIGHT, 1, 0xE1, 0, 64 }, { S_RIGHT, 1, 0xB1, 74, 64 }, { S_RIGHT, 1, 0x91, 67, 90 }, { 0 },   /* the right pad's first finger: channel 2 too */
  { S_KEYS, 0, 0xE1, 0, 64 }, { S_KEYS, 0, 0x91, 64, 80 }, { 0 },                      /* and so is the keyboard's */
  { S_RIGHT, 1, 0xE1, 0, 72 }, { S_RIGHT, 1, 0xD1, 80, 0 }, { 0 },                     /* the right pad's finger glides and presses */
  { S_LEFT, 1, 0x81, 36, 0 }, { S_LEFT, 1, 0x92, 38, 100 }, { S_LEFT, 1, 0x93, 42, 70 }, { 0 },
  { S_KEYS, 0, 0xD1, 60, 0 }, { S_KEYS, 0, 0xE1, 0, 56 }, { 0 },                       /* the key bends down */
  { S_RIGHT, 1, 0x92, 71, 100 }, { S_RIGHT, 1, 0xB2, 74, 90 }, { 0 },
  { S_LEFT, 1, 0x82, 38, 0 }, { S_LEFT, 1, 0x83, 42, 0 }, { S_LEFT, 1, 0x91, 41, 120 }, { 0 },
  { S_KEYS, 0, 0x80, 60, 0 }, { S_KEYS, 0, 0x90, 55, 90 }, { 0 },
  { S_RIGHT, 1, 0x81, 67, 40 }, { S_RIGHT, 1, 0xE2, 0, 60 }, { 0 },
  { S_KEYS, 0, 0x81, 64, 30 }, { S_KEYS, 0, 0x80, 55, 0 }, { 0 },
  { S_LEFT, 1, 0x81, 41, 0 }, { 0 },
  { S_RIGHT, 1, 0x82, 71, 0 }, { 0 }, { 0 } };
/* how 0: every instrument a source with its track; 1: by hand; 2: sources, and no track told; 3: the two pads snapped
   together, one source, told apart by their channels (the right one's from 9); 4: as 0, and the selected track is
   changed before every turn, in the same 32 frames as the instrument's notes (*ends_on: the track selected at the end,
   as the engine's picture has it, and as the changes add up to) */
static uint32_t stage(int how, int selected, double *peak, int *ends_on, int *should_end_on)
{
  static float snap[1024];
  int sel = selected;
  glow_config cfg = { 48000.0f, 0, 0 };
  glow *g = how == 1 ? glow_open(&cfg) : glow_open_views(&cfg, 3);
  if (!g) return 0;
  glow_set(g, GS_SOUND, 0, 0); glow_set(g, GS_SOUND, 1, 5); glow_set(g, GS_SOUND, 2, 9);
  glow_post(g, GLOW_PORT_MIDI, 0, PE_SELECT, selected, 0);
  if (how == 0 || how == 4) for (int s = S_LEFT; s <= S_RIGHT; s++) glow_source_track(g, s, SEAT[s]);
  if (how == 3) { glow_source_track(g, S_KEYS, SEAT[S_KEYS]); glow_source_channels(g, S_BOTH, 2, 8, SEAT[S_LEFT]); glow_source_channels(g, S_BOTH, 9, 16, SEAT[S_RIGHT]); }
  render(g, 4800);
  heard_reset();
  for (unsigned i = 0; i < sizeof STAGE / sizeof STAGE[0]; ) {
    const int who = STAGE[i].src;
    if (!who) { render(g, 4800); i++; continue; }
    if (how == 1) glow_post(g, GLOW_PORT_MIDI, 0, PE_SELECT, SEAT[who], 0);
    render(g, 32);
    if (how == 4) {                                   /* (the engine has not taken this yet when the notes below arrive) */
      if (i % 3) { glow_post(g, GLOW_PORT_MIDI, 0, PE_SIDE, 0, 0); sel = (sel + 1) & 3; }
      else { glow_post(g, GLOW_PORT_MIDI, 0, PE_SELECT, (int)(i & 3u), 0); sel = (int)(i & 3u); }
    }
    for (; STAGE[i].src; i++) {
      const msg_t *m = &STAGE[i];
      const int finger = m->pad || (m->status & 15);
      if (how == 1) glow_midi(g, GLOW_PORT_MIDI, 0, m->pad, finger ? m->status + APART[who] : m->status, m->d1, m->d2);
      else if (how == 3 && who != S_KEYS) glow_midi_from(g, GLOW_PORT_MIDI, S_BOTH, 0, 1, who == S_RIGHT ? m->status + 7 : m->status, m->d1, m->d2);
      else glow_midi_from(g, GLOW_PORT_MIDI, who, 0, m->pad, m->status, m->d1, m->d2);
    }
    render(g, 4800 - 32); i++;
  }
  render(g, 9600);
  const uint32_t sound = h1; const double top = pk;
  while (glow_snapshot(g, snap, 1024)) { }
  if (ends_on) *ends_on = (int)snap[2];
  if (should_end_on) *should_end_on = sel;
  glow_close(g);
  if (peak) *peak = top;
  return sound;
}
static int voices_on(glow *g, int track)              /* the voices that sound on a track now, as the picture has them */
{
  static float s[1024]; int n = 0;
  while (glow_snapshot(g, s, 1024)) { }
  for (int v = 0, nv = (int)glow_get(g, GS_N_VOICES, 0); v < nv; v++) { const float *p = s + 16 + v * 8; n += (int)p[0] == track && p[5] > 0.0f; }
  return n;
}
/* A loop takes what is played on its track, by whichever instrument: the left pad's drums are laid into the kit's loop
   while the keys play over them, and the keys' notes are not in it. who: S_LEFT the pad and the keys play during the
   take, S_KEYS the keys alone -> how loud the loop is when it comes round with every hand off (*on_kit, *on_keys: the
   voices on the kit's track and on the keys' then) */
static double looped(int who, int *on_kit, int *on_keys, int *selected_after)
{
  static float s[1024];
  glow_config cfg = { 48000.0f, 0, 0 };
  glow *g = glow_open_views(&cfg, 3);
  if (!g) return -1.0;
  glow_set(g, GS_TEMPO, 0, 240.0f); glow_set(g, GS_CLICK, 0, 3);          /* a bar a second; no click */
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, 2, 0);
  for (int k = S_LEFT; k <= S_RIGHT; k++) glow_source_track(g, k, SEAT[k]);
  render(g, 4800);
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_REC, SEAT[S_LEFT], 0);             /* the kit's loop: a bar is counted in, then it is laid */
  render(g, 48000 + 4800);
  for (int beat = 0; beat < 3; beat++) {
    if (who == S_LEFT) glow_midi_from(g, GLOW_PORT_MIDI, S_LEFT, 0, 1, 0x91, 36 + beat, 110);
    glow_midi_from(g, GLOW_PORT_MIDI, S_KEYS, 0, 0, 0x90, 60 + beat, 100);
    render(g, 4800);
    if (who == S_LEFT) glow_midi_from(g, GLOW_PORT_MIDI, S_LEFT, 0, 1, 0x81, 36 + beat, 0);
    glow_midi_from(g, GLOW_PORT_MIDI, S_KEYS, 0, 0, 0x80, 60 + beat, 0);
    render(g, 7200);
  }
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_REC, SEAT[S_LEFT], 0);             /* closed: it goes round from its bar's end */
  render(g, 4 * 48000);                                                   /* (what the hands played has died away) */
  heard_reset(); *on_kit = 0; *on_keys = 0;
  for (int k = 0; k < 40; k++) { render(g, 2400); *on_kit += voices_on(g, SEAT[S_LEFT]); *on_keys += voices_on(g, SEAT[S_KEYS]); }
  const double loud = pk;
  while (glow_snapshot(g, s, 1024)) { }
  render(g, 480); glow_snapshot(g, s, 1024); *selected_after = (int)s[2];
  glow_close(g);
  return loud;
}
/* The same judge over a long time: three players who never stop, each with four fingers of its own that glide, press
   and slide, and the keyboard's own keys on channel 1 beside them; a made-up score from one seed, so both ways get the
   same. how 0: every instrument a source with its track; 1: by hand, as stage(); 2: as 0, with four voices kept back
   (GS_VOICE_SPARE), sounds that answer to leaning in (GS_PRESS) and chords kept clean (GS_HEADROOM) and effects without a click (GS_FX_LINE), which is how the apps start their engine. -> the
   sound's hash (*peak: how loud it got; *st: what
   the engine counted; *sent: the events given; *hung: voices that still sound three seconds after every finger
   lifted) */
static uint32_t soak(int how, double secs, double *peak, glow_stats *st, long *sent_out, int *hung)
{
  enum { TURN = 2400, FING = 4 };
  static const int LOW[4] = { 0, 36, 48, 60 }, SPAN[4] = { 0, 16, 25, 25 };
  static float snap[1024];
  glow_config cfg = { 48000.0f, 0, 0 };
  glow *g = how == 1 ? glow_open(&cfg) : glow_open_views(&cfg, 3);
  if (!g) return 0;
  if (how == 2) { glow_set(g, GS_VOICE_SPARE, 0, 4); glow_set(g, GS_PRESS, 0, GLOW_APPS_PRESS); glow_set(g, GS_HEADROOM, 0, 1); glow_set(g, GS_FX_LINE, 0, 1); }
  int note[4][FING + 1];                              /* the note each finger holds, 0: none ([0]: the keyboard's key on channel 1) */
  uint32_t s = 20261222u; long sent = 0;
  memset(note, 0, sizeof note);
  glow_set(g, GS_SOUND, 0, 0); glow_set(g, GS_SOUND, 1, 5); glow_set(g, GS_SOUND, 2, 9);
  glow_post(g, GLOW_PORT_MIDI, 0, PE_SELECT, 2, 0);
  if (how != 1) for (int k = S_LEFT; k <= S_RIGHT; k++) glow_source_track(g, k, SEAT[k]);
  render(g, 4800);
  heard_reset();
  const long turns = (long)(secs * 48000.0 / TURN);
#define SEND(status, d1, d2) do { const int st_ = (status); \
    sent += how == 1 ? glow_midi(g, GLOW_PORT_MIDI, 0, pad, pad || (st_ & 15) ? st_ + APART[who] : st_, (d1), (d2)) \
                : glow_midi_from(g, GLOW_PORT_MIDI, who, 0, pad, st_, (d1), (d2)); } while (0)
  for (long t = 0; t < turns + 3; t++) {
    const int closing = t >= turns;                   /* the last three turns: each player lifts every finger */
    s = s * 1664525u + 1013904223u;
    const int who = closing ? 1 + (int)(t - turns) : 1 + (int)((s >> 9) % 3u), pad = who != S_KEYS;
    if (how == 1) glow_post(g, GLOW_PORT_MIDI, 0, PE_SELECT, SEAT[who], 0);
    render(g, 32);
    for (int k = 0, n = closing ? FING + 1 : 1 + (int)((s >> 13) % 3u); k < n; k++) {
      s = s * 1664525u + 1013904223u;
      const int f = closing ? k : pad ? 1 + (int)((s >> 8) % FING) : (int)((s >> 8) % (FING + 1u));
      const int v = (int)((s >> 16) & 127u), act = (int)((s >> 23) % 8u);
      if (pad && !f) continue;                        /* (a pad has no channel 1 key here) */
      if (!note[who][f]) {
        const int n2 = LOW[who] + (int)((s >> 4) % (unsigned)SPAN[who]);
        int held = closing;
        for (int j = 0; j <= FING; j++) held |= note[who][j] == n2;
        if (held) continue;                           /* (no instrument sends one note from two fingers) */
        if (f) { SEND(0xE0 | f, 0, 64); SEND(0xB0 | f, 74, v); }
        SEND(0x90 | f, n2, 40 + (v & 63));
        note[who][f] = n2;
      } else if (closing || act >= 5) {
        SEND(0x80 | f, note[who][f], 0);
        note[who][f] = 0;
      } else if (f && act < 2) SEND(0xE0 | f, (int)(s & 127u), 40 + (v % 48));     /* it glides: up to three quarters of its range */
      else if (f && act < 4) SEND(0xD0 | f, v, 0);                                 /* it presses */
      else if (f) SEND(0xB0 | f, 74, v);                                           /* it slides */
    }
    render(g, TURN - 32);
  }
#undef SEND
  render(g, 3 * 48000);
  const uint32_t sound = h1; const double top = pk;
  while (glow_snapshot(g, snap, 1024)) { }
  *hung = 0;
  for (int v = 0, nv = (int)glow_get(g, GS_N_VOICES, 0); v < nv; v++) { const float *q = snap + 16 + v * 8; *hung += q[0] >= 0.0f && q[1] >= 0.0f && q[5] > 0.01f; }
  glow_stats_read(g, st);
  glow_close(g);
  *peak = top; *sent_out = sent;
  return sound;
}
/* those players with none kept back, as staged() made them: kept_back() holds its four against them, and the same ten
   minutes are not made twice */
static struct { double secs, loud; long sent; uint32_t sound; } SOAK_NONE;
static void staged(void)
{
  glow_config cfg = { 48000.0f, 0, 0 };
  double p = 0;
  int ends = -1, should = -2;
  const uint32_t hand = stage(1, 2, &p, 0, 0), told = stage(0, 2, 0, 0, 0), told_kit = stage(0, 3, 0, 0, 0), untold = stage(2, 2, 0, 0, 0),
                 snapped = stage(3, 2, 0, 0, 0), restless = stage(4, 2, 0, &ends, &should);
  OK(p > 0.02 && told == hand, "three instruments, a track each, a fourth selected: to the last bit the engine's own sound with each one's track selected by hand before it plays");
  OK(told_kit == hand, "the same with one of their tracks the selected one: which track is selected is nothing they hear");
  OK(untold != hand, "(without a track for each it is another sound: all three played the selected track)");
  OK(snapped == hand, "two pads that come in as one source, told apart by their channels: the same sound again");
  OK(restless == hand && ends == should, "and with the selected track changed before every turn, by number and by the side button: the same sound, and the engine ends on the track the changes add up to (%d)", ends);
  { int kit = 0, keyed = 0, sel = -1, kit2 = 0, keyed2 = 0, sel2 = -1;
    const double drums = looped(S_LEFT, &kit, &keyed, &sel), keys = looped(S_KEYS, &kit2, &keyed2, &sel2);
    OK(drums > 0.02 && kit > 0 && !keyed && sel == 2, "the left pad's drums laid into the kit's loop while the keys play over them and another track is selected: the loop plays the drums back (peak %.3f) and no key", drums);
    OK(keys >= 0.0 && keys < 1e-4 && !kit2 && !keyed2, "and with the keys alone during the take the loop is empty: a loop takes its own track's notes (peak %.6f)", keys); }
  { /* ten minutes of it (GLOW_SOAK_SECS says how long: the sanitizers' builds and qemu take a minute) */
    const char *env = getenv("GLOW_SOAK_SECS");
    const double secs = env && atof(env) > 0 ? atof(env) : 600.0;
    double loud = 0, loud2 = 0; glow_stats st, st2; long sent = 0, sent2 = 0; int hung = -1, hung2 = -1;
    struct timespec t0, t1; clock_gettime(CLOCK_MONOTONIC, &t0);
    const uint32_t told2 = soak(0, secs, &loud, &st, &sent, &hung);
    SOAK_NONE.secs = secs; SOAK_NONE.loud = loud; SOAK_NONE.sent = sent; SOAK_NONE.sound = told2;
    clock_gettime(CLOCK_MONOTONIC, &t1);
    const uint32_t hand2 = soak(1, secs, &loud2, &st2, &sent2, &hung2);
    const double took = (double)(t1.tv_sec - t0.tv_sec) + (double)(t1.tv_nsec - t0.tv_nsec) * 1e-9;
    OK(told2 && told2 == hand2 && loud > 0.02, "three players for %.0f s, twelve fingers that glide, press and slide and the keyboard's own keys (%ld events): "
       "to the last bit the engine's own sound with each one's track selected by hand, so no finger bent another's note (peak %.3f)", secs, sent, loud);
    OK(sent > (long)(secs * 20.0) && st.dropped == 0 && sent2 == sent, "every one of those events was taken, none dropped (%llu dropped)", (unsigned long long)st.dropped);
    OK(hung == 0 && hung2 == 0, "three seconds after the last finger lifted nothing sounds: no note hung (%d voices)", hung);
    printf("     (those %.0f s were made in %.1f s: %.0f times as fast as they play, on this machine)\n", secs, took, took > 0 ? secs / took : 0.0); }
  /* views: so many screens' copies, each showing a track of its own */
  OK(glow_open_views(&cfg, 0) == 0 && glow_open_views(&cfg, GLOW_VIEWS + 1) == 0, "an engine of no view, or of more than %d, is refused", GLOW_VIEWS);
  { glow *a = glow_open_views(&cfg, 3), *more[16]; int got = 0, n = glow_engines();
    OK(a != 0 && glow_views(a) == 3, "an engine of three views opens (four of the build's %d copies)", 2 * n);
    for (int k = 0; k < 16; k++) { more[k] = glow_open(&cfg); got += more[k] != 0; }
    OK(got == n - 2, "%d more of one view open beside it, and no more", got);
    OK(glow_open_views(&cfg, 2) == 0, "one of two views finds no room then");
    glow_close(more[0]);
    { glow *b = glow_open_views(&cfg, 2); OK(b == 0, "nor with two copies free: it takes three, or none"); glow_close(b); }
    more[0] = glow_open(&cfg); OK(more[0] != 0, "and the two it did not take are still there");
    for (int k = 0; k < 16; k++) glow_close(more[k]);
    if (a) {
      glow_config c44 = { 44100.0f, 0, 0 };
      glow_view_at(a, 1, 3); glow_view_at(a, 2, 1); glow_view_at(a, 7, 2);
      OK(glow_reopen(a, &c44) && glow_views(a) == 3 && glow_sample_rate(a) == 44100.0f, "opened again at another rate it has its three views");
      glow_close(a);
    }
    got = 0; for (int k = 0; k < 16; k++) { more[k] = glow_open(&cfg); got += more[k] != 0; }
    OK(got == n, "closed, all its copies are free again (%d engines open)", got);
    for (int k = 0; k < 16; k++) glow_close(more[k]); }
}
/* ---- who played last (glow_played): the track of a person's last note, for a screen's one REC button ------------------ */
static void played_last(void)
{
  glow_config cfg = { 48000.0f, 0, 0 };
  glow *g = glow_open_views(&cfg, 3);
  uint32_t n = 99, n2 = 0;
  if (!g) { OK(0, "an engine for the test of who played last"); return; }
  glow_set(g, GS_TEMPO, 0, 240.0f); glow_set(g, GS_CLICK, 0, 3);          /* a bar a second; no click, no count-in */
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, 2, 0);                     /* (the track that is nobody's seat here) */
  for (int k = S_LEFT; k <= S_RIGHT; k++) glow_source_track(g, k, SEAT[k]);
  render(g, 480);
  OK(glow_played(g, &n) == -1 && n == 0 && glow_played(g, 0) == -1, "before the first note nobody has played");
  glow_midi_from(g, GLOW_PORT_MIDI, S_KEYS, 0, 0, 0x90, 60, 100); render(g, 480);
  OK(glow_played(g, &n) == SEAT[S_KEYS] && n == 1, "a key: the keys' track played last (%d, %u note)", glow_played(g, 0), n);
  glow_midi_from(g, GLOW_PORT_MIDI, S_LEFT, 0, 1, 0x91, 36, 110); render(g, 480);
  OK(glow_played(g, &n) == SEAT[S_LEFT] && n == 2, "a drum on the left pad while the key is held: the left pad's track");
  glow_midi_from(g, GLOW_PORT_MIDI, S_LEFT, 0, 1, 0x81, 36, 0);
  glow_midi_from(g, GLOW_PORT_MIDI, S_KEYS, 0, 0, 0xD0, 90, 0); glow_midi_from(g, GLOW_PORT_MIDI, S_KEYS, 0, 0, 0xE0, 0, 80);
  glow_midi_from(g, GLOW_PORT_MIDI, S_KEYS, 0, 0, 0x80, 60, 0); render(g, 480);
  OK(glow_played(g, &n) == SEAT[S_LEFT] && n == 2, "lifts, pressure and a bend are no new note: still the left pad's");
  glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x93, 64, 100); render(g, 480);
  OK(glow_played(g, &n) == 2 && n == 3, "a note of the screen's own, which has no seat: the selected track (%d)", glow_played(g, 0));
  glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x83, 64, 0);
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, 1, 0); render(g, 480);
  glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x93, 65, 100); render(g, 480);
  OK(glow_played(g, &n) == 1 && n == 4, "and after another track is selected, that one");
  glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x83, 65, 0);
  glow_render_midi(g, 0, 0, 0x90, 62, 90); render(g, 480); glow_render_midi(g, 0, 0, 0x80, 62, 0); render(g, 480);
  OK(glow_played(g, &n) == 1 && n == 5, "a note from the host's own list counts as the selected track's too");
  /* the right pad lays a loop; when it comes round by itself, its notes are nobody's */
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_REC, SEAT[S_RIGHT], 0); render(g, 4800);
  for (int beat = 0; beat < 3; beat++) {
    glow_midi_from(g, GLOW_PORT_MIDI, S_RIGHT, 0, 1, 0x91, 60 + beat, 100); render(g, 4800);
    glow_midi_from(g, GLOW_PORT_MIDI, S_RIGHT, 0, 1, 0x81, 60 + beat, 0); render(g, 7200);
  }
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_REC, SEAT[S_RIGHT], 0); render(g, 48000);
  glow_midi_from(g, GLOW_PORT_MIDI, S_KEYS, 0, 0, 0x90, 67, 100); render(g, 480);
  glow_midi_from(g, GLOW_PORT_MIDI, S_KEYS, 0, 0, 0x80, 67, 0);
  OK(glow_played(g, &n) == SEAT[S_KEYS] && n == 9, "three notes laid into the right pad's loop, then a key: the keys' (%u notes so far)", n);
  { int round = 0; heard_reset();
    for (int k = 0; k < 80; k++) { render(g, 2400); round += voices_on(g, SEAT[S_RIGHT]); }
    OK(round > 0 && pk > 0.01 && glow_played(g, &n2) == SEAT[S_KEYS] && n2 == n,
       "the loop goes round four times and sounds (peak %.3f): its notes are nobody's, the keys still played last", pk); }
  glow_source_track(g, S_LEFT, -1); render(g, 480);
  glow_midi_from(g, GLOW_PORT_MIDI, S_LEFT, 0, 1, 0x91, 38, 110); render(g, 480);
  OK(glow_played(g, 0) == 1, "the left pad without a seat plays the selected track, and is counted there");
  glow_close(g);
}
/* ---- the dense room (GS_ROOM_DENSE): a switch that is off until it is set ------------------------------------------- */
static uint32_t roomy(int dense, double *peak, double *power)   /* -1: the switch never touched */
{
  glow_config cfg = { 48000.0f, 0, 0 };
  glow *g = glow_open(&cfg);
  if (!g) return 0;
  heard_reset();
  glow_set(g, GS_SPACE, 0, 0.9f);
  if (dense >= 0) glow_set(g, GS_ROOM_DENSE, 0, (float)dense);
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0x90, 72, 110); render(g, 2400);
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0x80, 72, 0); render(g, 96000);
  glow_close(g);
  if (peak) *peak = pk;
  if (power) *power = ss;
  return h1;
}
static void room(void)
{
  double pk0, pk1, ss0, ss1;
  const uint32_t never = roomy(-1, &pk0, &ss0), off = roomy(0, 0, 0), on = roomy(1, &pk1, &ss1);
  OK(never == off, "the dense room is off until it is set: a short note in a big room is the same sound, to the last bit");
  OK(on != off && pk1 > 0.02 && pk1 <= 1.0 && ss1 == ss1, "set, it is another sound (peak %.3f, plain %.3f)", pk1, pk0);
  OK(fabs(10.0 * log10(ss1 / ss0)) < 1.0, "as loud as the plain one (%+.2f dB)", 10.0 * log10(ss1 / ss0));
}

/* ---- voices kept back (GS_VOICE_SPARE): a setting, none until it is set --------------------------------------------- */
/* Twenty-six keys of WARM PAD held one after the other, two more than there are voices: the last ones can only sound
   when held notes give way. -> the sound's hash; *on the voices that sound at the end */
static uint32_t crowded(int spare, int *on)           /* -1: the setting never touched */
{
  static float s[1024];
  glow_config cfg = { 48000.0f, 0, 0 };
  glow *g = glow_open(&cfg);
  if (!g) return 0;
  heard_reset();
  glow_set(g, GS_SOUND, 0, 21); glow_set(g, GS_SPACE, 0, 0);
  if (spare >= 0) glow_set(g, GS_VOICE_SPARE, 0, (float)spare);
  for (int i = 0; i < 26; i++) { glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0x90, 36 + i, 90); render(g, 2400); }
  render(g, 9600); while (glow_snapshot(g, s, 1024)) { }
  int n = 0; for (int v = 0, nv = (int)glow_get(g, GS_N_VOICES, 0); v < nv; v++) n += s[16 + v * 8 + 5] > 0.0f;
  const int got = (int)glow_get(g, GS_VOICE_SPARE, 0);
  glow_close(g);
  if (on) *on = n;
  return spare > 0 && got != spare ? 0 : h1;
}
/* Two keys of WARM PAD held and a third struck, with two voices to sound on: the first key's note gives way. With
   `limit` 2 and none kept back the third takes its voice; with 3 and one kept back it fades in its own. -> the largest
   step between two frames in the tenth of a second after the third key */
static double handover(int limit, int spare)
{
  glow_config cfg = { 48000.0f, 0, 0 };
  glow *g = glow_open(&cfg);
  if (!g) return -1.0;
  heard_reset();
  glow_set(g, GS_SOUND, 0, 21); glow_set(g, GS_SPACE, 0, 0);
  glow_set(g, GS_VOICE_LIMIT, 0, (float)limit); glow_set(g, GS_VOICE_SPARE, 0, (float)spare);
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0x90, 57, 90); render(g, 4 * MAXB);
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0x90, 64, 90); render(g, 8 * MAXB);
  double m = 0; float l0 = BL[MAXB - 1], r0 = BR[MAXB - 1];   /* (the last frame made) */
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0x90, 72, 90);
  for (int f = 0; f < 4800; f += 480) {
    glow_render(g, BL, BR, 480, 0); heard(BL, BR, 480);
    for (int i = 0; i < 480; i++) {
      double d = fabs((double)BL[i] - l0), e = fabs((double)BR[i] - r0);
      if (d > m) m = d;
      if (e > m) m = e;
      l0 = BL[i]; r0 = BR[i];
    }
  }
  glow_close(g);
  return m;
}
/* A bass with one voice: a key, let go, and while it rings out a second key and 10 ms on a third, the second still
   down; then both up. With voices kept back the note before is on its way out for a moment when the third key lands,
   and the third must still find the sound's own voice (the engine's mono_voice: it once found the one on its way out,
   two notes sounded and one was never let go). -> voices that still sound three seconds after the keys are up, -1 if
   the engine has no sound of that name */
static int struck_thrice(int spare)
{
  static float s[1024];
  glow_config cfg = { 48000.0f, 0, 0 };
  glow *g = glow_open(&cfg);
  if (!g) return -1;
  const glow_names *q = glow_names_of(g);
  int bass = -1, n = 0;
  for (int i = 0; i < q->g_sound_count(); i++) if (!strcmp(q->g_sound_name(i), "SUB PRESS")) bass = i;
  if (bass < 0) { glow_close(g); return -1; }
  heard_reset();
  glow_set(g, GS_SOUND, 0, (float)bass); glow_set(g, GS_SPACE, 0, 0); glow_set(g, GS_VOICE_SPARE, 0, (float)spare);
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0x90, 48, 100); render(g, 9600);
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0x80, 48, 0); render(g, 4800);     /* it rings out */
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0x90, 50, 100); render(g, 480);    /* struck again */
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0x90, 52, 100); render(g, 14400);  /* a second key 10 ms on, the first still down */
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0x80, 50, 0); render(g, 9600);
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0x80, 52, 0); render(g, 3 * 48000);
  while (glow_snapshot(g, s, 1024)) { }
  for (int v = 0, nv = (int)glow_get(g, GS_N_VOICES, 0); v < nv; v++) { const float *x = s + 16 + v * 8; n += x[0] >= 0.0f && x[1] >= 0.0f && x[5] > 0.01f; }
  glow_close(g);
  return pk > 0.02 ? n : -1;                            /* (and it was heard) */
}
/* keys held on a pad's sound by four players, ten each: how many voices sound, with room asked for that many (0: as it starts) */
static int many_held(int room, int after)
{
  static float s[1024];
  glow_config cfg = { 48000.0f, 0, 0 };
  glow *g = glow_open(&cfg); int n = 0;
  if (!g) return -1;
  if (room) glow_set(g, GS_VOICE_LIMIT, 0, (float)room);
  for (int t = 0; t < 4; t++) { glow_set(g, GS_SOUND, t, 21); glow_source(g, 1 + t, 1); glow_source_track(g, 1 + t, t); }
  render(g, 4800);
  for (int t = 0; t < 4; t++, render(g, 480)) for (int k = 0; k < 10; k++) glow_midi_from(g, GLOW_PORT_MIDI, 1 + t, 0, 0, 0x90, 36 + 12 * t + k, 100);
  render(g, 24000);
  if (after) { glow_set(g, GS_VOICE_LIMIT, 0, (float)after); render(g, 24000); }
  while (glow_snapshot(g, s, 1024)) { }
  for (int v = 0, nv = (int)glow_get(g, GS_N_VOICES, 0); v < nv; v++) n += s[16 + v * 8] >= 0.0f && s[16 + v * 8 + 5] > 0.0f;
  glow_close(g);
  return n;
}
static void kept_back(void)
{
  const int first = many_held(0, 0), all = many_held(64, 0), fewer = many_held(64, 24);
  OK(first == 24 && all == 40 && fewer > 0 && fewer <= 24, "forty keys held by four players: an engine begins with 24 voices (%d), plays all of them when 64 are asked for (%d), and lets go again (%d)", first, all, fewer);
  int on0, on4;
  const uint32_t never = crowded(-1, 0), off = crowded(0, &on0), four = crowded(4, &on4);
  OK(never && never == off, "no voice is kept back until it is set: 26 keys held on 24 voices are the same sound, to the last bit");
  OK(four && four != off && on0 == 24 && on4 == 20, "four kept back: twenty voices sound on (%d), with none all (%d)", on4, on0);
  const double cut = handover(2, 0), fade = handover(3, 1);
  OK(fade > 0.0 && fade * 3.0 < cut, "a held note that gives way to a new key fades in a voice of its own: the largest step is %.4f where it was %.4f", fade, cut);
  const int hung0 = struck_thrice(0), hung4 = struck_thrice(4);
  OK(hung0 == 0 && hung4 == 0, "a one-voice bass struck again while it rings out, and a second key 10 ms on with the first still down: three seconds after both are up "
     "nothing sounds, with four kept back (%d voices) as with none (%d)", hung4, hung0);
  { /* the stage's three players (soak), as the apps start their engine: the long scenes above all play with none kept
       back, as the pages' engine does, and no app does */
    const char *env = getenv("GLOW_SOAK_SECS");
    const double secs = env && atof(env) > 0 ? atof(env) : 600.0;
    double loud4 = 0; glow_stats st4; long sent4 = 0; int hung4 = -1;
    if (SOAK_NONE.secs != secs) {                       /* (staged() has not run: made here) */
      glow_stats st; int hung = -1;
      SOAK_NONE.sound = soak(0, secs, &SOAK_NONE.loud, &st, &SOAK_NONE.sent, &hung); SOAK_NONE.secs = secs;
    }
    const double loud = SOAK_NONE.loud; const long sent = SOAK_NONE.sent;
    const uint32_t none = SOAK_NONE.sound, four4 = soak(2, secs, &loud4, &st4, &sent4, &hung4);
    OK(none && four4 && sent4 == sent && st4.dropped == 0 && hung4 == 0 && loud4 > 0.02 && loud4 < 2.0 * loud,
       "three players for %.0f s with four voices kept back, as the apps start their engine: every one of the %ld events taken, no note hung (%d voices), "
       "peak %.3f where it is %.3f with none kept back (%s)", secs, sent4, hung4, loud4, loud,
       four4 == none ? "the same sound to the last bit: these players never ran out of voices" : "another sound: these players run out of twenty voices"); }
}

/* ---- leaning in (GS_PRESS): a switch that is off until it is set ----------------------------------------------------- */
enum { LEAN_FRAMES = 3 * 48000 / 2 };
/* One note of a built-in sound for a second and a half, the finger at `rests` of its weight (0..127) and from 0.3 s on
   its way to `leans`, there at 0.6 s -> its sound (left and right in turn) in `out`, how loud its last half second is */
static double leant(int sound, int on, int rests, int leans, int strike, float *out)
{
  glow_config cfg = { 48000.0f, 0, 0 };
  glow *g = glow_open(&cfg);
  double p = 1e-12;
  if (!g) return -1.0;
  glow_set(g, GS_SOUND, 0, (float)sound); glow_set(g, GS_SPACE, 0, 0);
  if (on >= 0) glow_set(g, GS_PRESS, 0, (float)on);
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0x90, 60, strike);
  for (int f = 0; f < LEAN_FRAMES; f += 480) {
    const int to = f < 14400 ? rests : f < 28800 ? rests + (leans - rests) * (f - 14400) / 14400 : leans;
    glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0xD0, to, 0);
    glow_render(g, BL, BR, 480, 0);
    for (int i = 0; i < 480; i++) {
      out[2 * (f + i)] = BL[i]; out[2 * (f + i) + 1] = BR[i];
      if (f >= 48000) p += (double)BL[i] * BL[i] + (double)BR[i] * BR[i];
    }
  }
  glow_close(g);
  return 10.0 * log10(p);
}
/* Two keys of WARM PAD, two of KALIMBA on another track held until they have died away, and a third of the pad with four
   voices to sound on: a key that nobody hears gives way, not one of the pad's -> the pad's voices that sound */
static int gave_way(int on)
{
  glow_config cfg = { 48000.0f, 0, 0 };
  glow *g = glow_open(&cfg);
  if (!g) return -1;
  glow_set(g, GS_SOUND, 0, 6); glow_set(g, GS_SOUND, 1, 21); glow_set(g, GS_PRESS, 0, (float)on);
  glow_set(g, GS_VOICE_LIMIT, 0, 5); glow_set(g, GS_VOICE_SPARE, 0, 1);   /* (as the apps have it: voices kept back) */
  glow_post(g, GLOW_PORT_MIDI, 0, PE_SELECT, 1, 0); render(g, 32);
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0x90, 48, 90); glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0x90, 52, 90); render(g, 4800);
  glow_post(g, GLOW_PORT_MIDI, 0, PE_SELECT, 0, 0); render(g, 32);
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0x90, 72, 90); glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0x90, 76, 90); render(g, 8 * 48000);
  glow_post(g, GLOW_PORT_MIDI, 0, PE_SELECT, 1, 0); render(g, 32);
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0x90, 55, 90); render(g, 9600);
  const int n = voices_on(g, 1);
  glow_close(g);
  return n;
}
static double level_of(glow *g, int frames)           /* how loud it is for so long, in dB */
{
  double p = 1e-12;
  for (int f = 0; f < frames; f += 480) { glow_render(g, BL, BR, 480, 0); for (int i = 0; i < 480; i++) p += (double)BL[i] * BL[i] + (double)BR[i] * BR[i]; }
  return 10.0 * log10(p / frames);
}
/* SUB PRESS, one voice: a key held by a finger that rests, a second finger over it that lifts through nothing, and back
   to the first, which never moved -> how loud that is */
static double came_back(int on)
{
  static const int UP[3] = { 40, 15, 0 };
  glow_config cfg = { 48000.0f, 0, 0 };
  glow *g = glow_open(&cfg);
  if (!g) return 0;
  glow_set(g, GS_SOUND, 0, 10); glow_set(g, GS_SPACE, 0, 0); glow_set(g, GS_PRESS, 0, (float)on);
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0xD1, 70, 0); glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0x91, 40, 90); glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0xD1, 70, 0); render(g, 24000);
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0xD2, 70, 0); glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0x92, 43, 90); glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0xD2, 70, 0); render(g, 19200);
  for (int k = 0; k < 3; k++) { glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0xD2, UP[k], 0); render(g, 960); }
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0x82, 43, 64); render(g, 24000);
  const double l = level_of(g, 24000);
  glow_close(g);
  return l;
}
/* KALIMBA with the pedal down: a key leaned on as hard as it goes, let go at once -> how loud it is three seconds on
   (*on_: the voices it still has) */
static double pedalled(int on, int *on_)
{
  glow_config cfg = { 48000.0f, 0, 0 };
  glow *g = glow_open(&cfg);
  if (!g) return 0;
  glow_set(g, GS_SOUND, 0, 6); glow_set(g, GS_SPACE, 0, 0); glow_set(g, GS_PRESS, 0, (float)on);
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0xB0, 64, 127); glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0x91, 67, 90);
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0xD1, 45, 0); render(g, 14400);
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0xD1, 127, 0); render(g, 24000);
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0x81, 67, 64); render(g, 3 * 48000);
  const double l = level_of(g, 4800);
  render(g, 4 * 48000); *on_ = voices_on(g, 0);
  glow_close(g);
  return l;
}
/* SUB PRESS: a key held, the switch set, a second key over it -> the voices that sound (*after: two seconds after both
   are up) */
static int switched_between(int *after)
{
  glow_config cfg = { 48000.0f, 0, 0 };
  glow *g = glow_open(&cfg);
  if (!g) return -1;
  glow_set(g, GS_SOUND, 0, 10);
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0x90, 40, 90); render(g, 4800);
  glow_set(g, GS_PRESS, 0, 1);
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0x90, 43, 90); render(g, 4800);
  const int n = voices_on(g, 0);
  glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0x80, 43, 0); glow_midi(g, GLOW_PORT_MIDI, 0, 0, 0x80, 40, 0); render(g, 96000);
  *after = voices_on(g, 0);
  glow_close(g);
  return n;
}
static void leaning(void)
{
  /* the sounds that LEAN (app/ag_sounds.h) names */
  static const char *const MORE[] = { "AFTERGLOW", "GLASS EP", "MUSIC BOX", "CLAV", "CLUB PLUCK", "KALIMBA", "SOFT PLUCK",
                                      "JAWARI", "CHIP PLUCK", "SUB PRESS", "CHIP LEAD", "LASER" };
  enum { N_MORE = sizeof MORE / sizeof MORE[0] };
  static float was[2 * LEAN_FRAMES], is[2 * LEAN_FRAMES];
  glow_config cfg = { 48000.0f, 0, 0 };
  glow *g = glow_open(&cfg);
  if (!g) { OK(0, "the engine opens"); return; }
  const glow_names *q = glow_names_of(g);
  const int sounds = q->g_builtin_count();
  OK(glow_get(g, GS_PRESS, 0) == 0.0f, "the sounds answer to pressing as they were made until GS_PRESS is set");
  int found = 0, same_off = 0, same_rest = 0, same_lean = 0, pitched = 0, more = 0;
  double least = 1e9, most_apart = 0; const char *weakest = "", *apart_in = "";
  for (int s = 0; s < sounds; s++) {
    int named = 0;
    for (int k = 0; k < N_MORE; k++) named |= !strcmp(q->g_sound_name(s), MORE[k]);
    found += named; pitched++;
    leant(s, -1, 50, 127, 90, was); leant(s, 0, 50, 127, 90, is);
    same_off += !memcmp(was, is, sizeof was);
    const double before = leant(s, 0, 50, 127, 90, was), after = leant(s, 1, 50, 127, 90, is);
    if (!named) same_lean += !memcmp(was, is, sizeof was);
    else { more++; if (after - before < least) { least = after - before; weakest = q->g_sound_name(s); } }
    /* a finger that rests, light, as heavy as a phone's glass has it or heavier than that, struck hard or not: the
       sound as it was */
    for (int k = 0; k < 3; k++) {
      static const int REST[3] = { 0, 70, 100 }, STRIKE[3] = { 60, 90, 127 };
      double pk0 = 0, d = 0;
      leant(s, 0, REST[k], REST[k], STRIKE[k], was); leant(s, 1, REST[k], REST[k], STRIKE[k], is);
      for (int i = 0; i < 2 * LEAN_FRAMES; i++) {
        const double x = fabs((double)was[i]), e = fabs((double)is[i] - was[i]);
        if (x > pk0) pk0 = x;
        if (e > d) d = e;
      }
      if (pk0 > 0 && d / pk0 > most_apart) { most_apart = d / pk0; apart_in = q->g_sound_name(s); }
      same_rest += pk0 > 0.005 && d <= pk0 * 1e-3;
    }
  }
  glow_close(g);
  OK(found == N_MORE && more == N_MORE, "every sound that is to answer more is there by its name (%d of %d)", found, (int)N_MORE);
  OK(same_off == pitched, "switched off, all %d built-in sounds are to the last bit what they were with the switch never touched", pitched);
  OK(same_rest == 3 * pitched, "switched on, a finger that only rests plays every sound as it was (%d of %d notes; the furthest is %.1f dB under the note's peak, %s)",
     same_rest, 3 * pitched, 20.0 * log10(most_apart + 1e-12), apart_in);
  OK(same_lean == pitched - N_MORE, "and the other %d sounds answer to leaning in as they did, to the last bit", pitched - N_MORE);
  OK(least > 2.0, "leaning in, the %d are all louder than they were: the least by %.1f dB (%s)", (int)N_MORE, least, weakest);
  const double back0 = came_back(0), back1 = came_back(1);
  OK(back0 > -60.0 && fabs(back1 - back0) < 0.1, "back to a key whose finger never moved, the second finger's lift is no lean: %+.2f dB", back1 - back0);
  int left0, left1;
  const double ped0 = pedalled(0, &left0), ped1 = pedalled(1, &left1);
  OK(ped1 < -50.0 && left0 == 0 && left1 == 0, "a pluck let go while it is leaned on dies away under the pedal (%.0f dB three seconds on, %.0f with the switch off) and gives its voice back", ped1, ped0);
  int after = -1;
  const int both = switched_between(&after);
  OK(both == 1 && after == 0, "the switch set under a held key: a bass is still one voice (%d), and it ends (%d)", both, after);
  const int off = gave_way(0), on = gave_way(1);
  OK(off == 3 && on == 3, "a held note that has died away and only waits for the finger to lean in gives its voice before a note that sounds (%d of 3 sound; %d with the switch off)", on, off);
}

/* ---- the song (glow_song_*): copied out as it plays, and into another engine ----------------------------------------- */
enum { PE_TRANSPORT = 14, PE_CLEAR_ALL = 13, PE_QUEUE = 24, PE_KEEP = 26, PE_CLEAR_SLOT = 27 };
static void song_quiet(glow *g) { glow_set(g, GS_TEMPO, 0, 240.0f); glow_set(g, GS_CLICK, 0, 3.0f); }
/* a bar with a finger that presses all the way through, into slot `slot` of a track */
static void song_lay(glow *g, int track, int slot, int note, int moves)
{
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, track, 0); glow_post(g, GLOW_PORT_SCREEN, 0, PE_QUEUE, track, slot); render(g, 48480);
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_REC, track, 0); render(g, 64);
  glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x91, note, 90);
  for (int i = 0; i < moves; i++) { glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0xD1, i & 1 ? 120 : 20, 0); render(g, 44000 / moves); }
  glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x81, note, 64);
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_REC, track, 0); render(g, 6000);
}
static uint8_t *song_copy(glow *g, int *n, uint32_t *of)   /* asked for, and played until it is there */
{
  uint8_t *p = 0;
  *n = 0;
  if (!glow_song_ask(g)) return 0;
  for (int i = 0; i < 400 && !(p = glow_song_take(g, n, of)) && !*n; i++) render(g, 32);
  return p;
}
static double secs_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + 1e-9 * (double)t.tv_nsec; }
/* the same playing, with a copy asked for all the time or never: what is heard */
static uint32_t song_heard(int copies, int *made)
{
  glow_config cfg = { 48000.0f, 0, 0 };
  glow *g = glow_open(&cfg);
  int n; uint32_t of;
  if (!g) return 0;
  heard_reset(); *made = 0;
  song_quiet(g);
  for (int i = 0; i < 3000; i++) {
    if (i == 20 || i == 700) glow_post(g, GLOW_PORT_SCREEN, 0, PE_REC, 0, 0);
    if (i % 50 == 25) glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x91, 60 + i / 50 % 12, 90);
    if (i % 50 == 45) glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x81, 60 + i / 50 % 12, 0);
    if (i == 1500) glow_post(g, GLOW_PORT_SCREEN, 0, PE_CLEAR_ALL, 0, 0);
    if (copies) { uint8_t *p = glow_song_take(g, &n, &of); if (p) { ++*made; free(p); } glow_song_ask(g); }
    glow_render(g, BL, BR, 64, 0); heard(BL, BR, 64);
  }
  glow_close(g);
  return h1 ^ h2;
}
/* "Keep that" after a song came: what was played before it was played in the other one */
static int song_kept(glow *g, int note)              /* a note played (0: none), then keep that: the loops there are */
{
  int n; uint32_t of;
  if (note) { glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x91, note, 90); render(g, 6000); glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x81, note, 0); render(g, 6000); }
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_KEEP, 0, 0); render(g, 320);
  uint8_t *p = song_copy(g, &n, &of);
  const int loops = p ? glow_song_loops(p, n) : -1;
  free(p);
  return loops;
}
static void song_begins_unplayed(glow *g)
{
  int n; uint32_t of;
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, 0, 0); glow_post(g, GLOW_PORT_SCREEN, 0, PE_CLEAR_ALL, 0, 0); render(g, 320);
  uint8_t *none = song_copy(g, &n, &of);
  glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x91, 60, 90); render(g, 6000); glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x81, 60, 0); render(g, 6000);
  const int put = glow_song_put(g, none, n);
  render(g, 320); glow_song_waits(g); free(none);
  const int old = song_kept(g, 0), own = song_kept(g, 72);
  OK(put == 1 && old == 0 && own == 1, "what was played before a song came is not kept into it (%d loops), what is played in it is (%d)", old, own);
}
static void song(void)
{
  glow_config cfg = { 48000.0f, 0, 0 };
  glow *g = glow_open(&cfg), *o;
  int n = 9, m, k; uint32_t of = 9, was; uint8_t *a, *b;
  if (!g) { OK(0, "the engine opens"); return; }
  a = glow_song_take(g, &n, &of);
  OK(!a && n == 0 && glow_song_ask(g) == 1 && glow_song_ask(g) == 1 && !glow_song_take(g, &n, &of) && n == 0, "a song's copy: none before it is asked for, and none while nothing renders");
  render(g, 32); a = glow_song_take(g, &n, &of);
  OK(a && n == 24 && glow_song_loops(a, n) == 0 && of == glow_song_changes(g) && !glow_song_take(g, &m, &of) && m == 0, "with the next frames it is there, once: a song with no loop (%d bytes)", n);
  free(a);
  song_quiet(g);
  was = glow_song_changes(g);
  for (int t = 0; t < 4; t++) for (int s = 0; s < 12; s++) song_lay(g, t, s, 40 + t * 12 + s, 300);
  a = song_copy(g, &n, &of);
  OK(a && glow_song_loops(a, n) == 48 && glow_song_changes(g) != was && of == glow_song_changes(g), "48 loops of 300 moves each laid: all in the copy, %d bytes", n);
  if (!a) return;
  /* how long the audio thread is held for it */
  double whole = 0, worst = 0, t0; int pieces = 0;
  for (int turn = 0; turn < 8; turn++) {
    glow_song_ask(g); b = 0; pieces = 0;
    while (!b && pieces < 400) {
      double x; for (int i = 0; i < 1; i++) { t0 = secs_now(); glow_render(g, BL, BR, 32, 0); x = secs_now() - t0; if (x > worst) worst = x; }
      pieces++; b = glow_song_take(g, &m, &of);
    }
    free(b);
  }
  OK(pieces == (n + 1023) / 1024, "it is copied a piece with every 32 frames, never more: %d of them, %.0f ms of sound", pieces, pieces * 32 / 48.0);
  /* a change in the middle of a copy */
  glow_song_ask(g); render(g, 32 * (pieces / 2));
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_CLEAR_SLOT, 0, 3); render(g, 64);
  b = 0; for (k = 0; k < 400 && !(b = glow_song_take(g, &m, &of)); k++) render(g, 32);
  OK(b && glow_song_loops(b, m) == 47 && m < n && of == glow_song_changes(g) && k > pieces / 2, "a loop goes in the middle of a copy: it is begun again, and is of the song after it (%d loops)", b ? glow_song_loops(b, m) : -1);
  free(b);
  /* another engine, as when the app opens again */
  o = glow_open(&cfg);
  if (!o) { OK(0, "a second engine opens"); return; }
  t0 = secs_now(); k = glow_song_put(o, a, n); whole = secs_now() - t0;
  song_quiet(o); glow_post(o, GLOW_PORT_SCREEN, 0, PE_TRANSPORT, 1, 0);
  OK(k == 1 && glow_song_waits(o) == 1 && !glow_song_ask(o) && !glow_song_put(o, a, n), "put into another engine: it waits for the audio thread, and until then no copy is made and no other song taken");
  t0 = secs_now(); render(o, 32); worst = secs_now() - t0;
  OK(!glow_song_waits(o), "the next frames take it (these were made in %.0f us, the check before them on the screens' thread took %.0f)", worst * 1e6, whole * 1e6);
  b = song_copy(o, &m, &of);
  OK(b && m == n && !memcmp(a, b, (size_t)n), "and its song is the same, byte for byte");
  free(b);
  static float snap[1024];
  render(o, 9600); while (glow_snapshot(o, snap, 1024)) { }
  const int tail = 16 + (int)glow_get(o, GS_N_VOICES, 0) * 8 + (int)glow_get(o, GS_N_FX_SLOTS, 0) * 2 + 52; int bars = 0;
  for (int t = 0; t < 4; t++) for (int s = 0; s < 12; s++) bars += snap[tail + t * 14 + 2 + s] == 1.0f;
  int plays = 0;                                      /* (each track's loop has its finger somewhere in the bar) */
  for (int i = 0; i < 12; i++) { for (int t = 0; t < 4; t++) if (voices_on(o, t) > 0) plays |= 1 << t; render(o, 4800); }
  OK(bars == 48 && plays == 15, "the screens' picture has all 48 (%d), and PLAY sent right behind the song plays them (tracks heard: %x)", bars, plays);
  /* damage: refused before it gets to the loops, or taken as it says; nothing breaks (the sanitizers watch) */
  uint8_t *bad = (uint8_t *)malloc((size_t)n + 64); uint32_t s = 5; int refused = 0, took = 0, kept = 1;
  uint8_t *now = song_copy(o, &m, &of);
  for (int i = 0; i < 400; i++) {
    int len = n;
    memcpy(bad, a, (size_t)n);
    for (int d = 0; d <= i % 3; d++) { s = s * 1664525u + 1013904223u; bad[(i & 1 ? s >> 4 : (s >> 8) % 600u) % (uint32_t)n] ^= (uint8_t)(1u << (s >> 29)); }
    if (i % 7 == 0) len = (int)((s >> 6) % (uint32_t)n);
    if (glow_song_put(o, bad, len) > 0) { took++; render(o, 320); glow_song_waits(o); }
    else { refused++; if (refused == 1) { b = song_copy(o, &k, &of); kept = took || (b && k == m && !memcmp(b, now, (size_t)m)); free(b); } }
  }
  OK(refused > 150 && refused + took == 400 && kept, "damaged 400 ways: %d refused, %d taken with other values in range, the loops there untouched by a refusal", refused, took);
  free(now);
  OK(glow_song_put(o, a, 0) == -1 && glow_song_put(o, (const uint8_t *)"AGLK", 4) == -1 && glow_song_loops((const uint8_t *)"PK", 2) == -1, "nothing, or something else: refused");
  song_begins_unplayed(o);
  /* an engine closed, or opened at another rate, with songs on their way */
  glow_song_put(o, a, n); cfg.sample_rate = 44100.0f; k = glow_reopen(o, &cfg); render(o, 64);
  b = song_copy(o, &m, &of);
  OK(k && b && m == 24, "opened again at another rate with a song on its way: none of it, as for its loops");
  free(b);
  glow_song_put(o, a, n); glow_close(o); glow_song_ask(g); glow_close(g);
  free(a); free(bad);
  int made = 0, none = 0;
  const uint32_t with = song_heard(1, &made), without = song_heard(0, &none);
  OK(with && with == without && made > 1000, "%d copies made while it plays: what is heard is the same to the last bit as with none", made);
}

/* ---- threads: a screen and a MIDI thread play while the audio thread makes the sound ------------------------------- */
static glow *TG; static _Atomic int stop_all, stop_midi; static _Atomic uint64_t sent_n;
/* ---- all that is heard, for a sound file (glow_heard): with the click in the player's ears and not in the file --------- */
/* A loop recorded as the app does it, with the click as `click` has it, and a note after a bar and a half. What the host
   gets goes to `out`, what the file gets to `file` (none: not asked for), `n` frames of the left channel. -> what the
   file got */
static int heard_take(int click, float *out, float *file, int n)
{
  glow_config cfg = { 48000.0f, 0, 0 };
  static float l[MAXB], r[MAXB];
  glow *g = glow_open(&cfg);
  if (!g) return -1;
  int got = 0, k;
  glow_set(g, GS_CLICK, 0, (float)click); glow_set(g, GS_SOUND, 0, 21); glow_set(g, GS_HEADROOM, 0, 1);
  if (file && !glow_heard(g, 1)) got = -1;
  glow_post(g, GLOW_PORT_SCREEN, 0, PE_REC, 0, 0);
  for (int at = 0; at < n; at += 100) {
    if (at == 144000) glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x91, 60, 100);
    glow_render(g, l, r, 100, 0); memcpy(out + at, l, 100 * sizeof *l);
    if (file && at % 700 == 0) while ((k = glow_heard_read(g, l, r, MAXB)) > 0) { if (got + k <= n) memcpy(file + got, l, (size_t)k * sizeof *l); got += k; }
  }
  if (file) glow_heard(g, 0);
  glow_close(g);
  return got;
}
static float top_of(const float *x, int from, int to) { float m = 0; for (int i = from; i < to; i++) if (fabsf(x[i]) > m) m = fabsf(x[i]); return m; }
static void for_a_file(void)
{
  enum { N = 192000 };                                /* (two bars at 120) */
  static float with[N], file[N], plain[N];
  const int got = heard_take(0, with, file, N);
  float far = 0;
  heard_take(0, plain, 0, N);
  OK(got > N - 1000 && top_of(with, 0, 95000) > 0.05f && top_of(file, 0, 144000) == 0.0f,
     "a loop recorded while a file is made: the count-in and the click are heard (%.3f), and the file has neither", top_of(with, 0, 95000));
  for (int i = 0; i < 144000; i++) if (fabsf(with[i] - plain[i]) > far) far = fabsf(with[i] - plain[i]);
  OK(far < 0.002f, "the click is the one there always is (%.4f apart at most)", far);
  float note = 0;
  for (int i = 145000; i < got - 1000 && i < N - 1000; i++) if (fabsf(file[i]) > note) note = fabsf(file[i]);
  OK(note > 0.02f, "and the file has the notes (%.3f)", note);
  far = 0;                                            /* (between two clicks the player and the file hear the same) */
  for (int i = 150000; i < 166000; i++) if (fabsf(with[i] - file[i]) > far) far = fabsf(with[i] - file[i]);
  OK(far == 0.0f, "to the last bit what is heard, between the clicks (%g apart)", far);
  /* nobody reads for a while: what fits stays whole, and a new turn begins with nothing old */
  glow_config cfg = { 48000.0f, 0, 0 };
  static float l[MAXB], r[MAXB];
  glow *g = glow_open(&cfg);
  int all = 0, k;
  if (!g) { OK(0, "the engine opens"); return; }
  const int none = glow_heard_read(g, l, r, MAXB);
  glow_heard(g, 1); render(g, 200000);
  while ((k = glow_heard_read(g, l, r, MAXB)) > 0) all += k;
  render(g, 6400); glow_heard(g, 0); render(g, 6400); glow_heard(g, 1);
  const int old = glow_heard_read(g, l, r, MAXB);
  render(g, 64); k = glow_heard_read(g, l, r, MAXB);
  OK(none == 0 && all == 131072 && old == 0 && k == 64, "unread it keeps %d frames, and begins anew when asked again (%d old, %d new)", all, old, k);
  glow_close(g);
}

static void nap(long ns) { struct timespec t = { 0, ns }; nanosleep(&t, 0); }
static void *audio_main(void *x)
{
  static float l[2048], r[2048]; uint32_t s = 99; (void)x;
  while (!atomic_load(&stop_all)) { s = s * 1664525u + 1013904223u; glow_render(TG, l, r, 1 + (int)((s >> 8) % 1024u), 0); nap(200000); }
  for (int k = 0; k < 64; k++) glow_render(TG, l, r, 512, 0);
  return 0;
}
static void *midi_main(void *x)
{
  uint32_t s = 7; (void)x;
  while (!atomic_load(&stop_midi)) {
    s = s * 1664525u + 1013904223u; int n = 48 + (int)((s >> 8) % 24u);
    atomic_fetch_add(&sent_n, (uint64_t)glow_midi(TG, GLOW_PORT_MIDI, 0, 0, 0x90, n, 100));
    nap(300000);
    atomic_fetch_add(&sent_n, (uint64_t)glow_midi(TG, GLOW_PORT_MIDI, 0, 0, 0x80, n, 0));
  }
  return 0;
}
static void threads(double secs, const char *golden_dir)
{
  static float snap[1024], heard_l[512], heard_r[512];
  glow_config cfg = { 48000.0f, 0, 0 };
  const zop_t *zs[8]; int nzs = 0, made_n = 0, turn = 0; char path[512];
  snprintf(path, sizeof path, "%s/slots.txt", golden_dir ? golden_dir : ".");
  if (golden_dir && load(path)) for (int k = 0; k < nops && nzs < 8; k++) if (ops[k].op == 'z' && ops[k].z->nz) zs[nzs++] = ops[k].z;
  TG = glow_open(&cfg);
  if (!TG) { OK(0, "the engine opens"); return; }
  const int B = glow_names_of(TG)->g_builtin_count();
  freed_n = 0;
  pthread_t a, m; uint32_t s = 3; int pictures = 0; uint64_t mine = 0;
  glow_set(TG, GS_VOICE_SPARE, 0, 4); mine++;         /* (as the apps start their engine: GlowHost.voicesKeptBack, leansIn) */
  glow_set(TG, GS_PRESS, 0, GLOW_APPS_PRESS); mine++;
  pthread_create(&a, 0, audio_main, 0); pthread_create(&m, 0, midi_main, 0);
  struct timespec t0, t1; clock_gettime(CLOCK_MONOTONIC, &t0);
  int songs = 0, torn = 0, ahead = 0; uint32_t of = 0, last = 0;
  for (;;) {                                          /* this thread is the screen */
    if (turn % 40 == 10) { glow_post(TG, GLOW_PORT_SCREEN, 0, PE_REC, turn / 40 % 4, 0); mine++; }   /* (loops come and go, and the song is kept) */
    if (turn % 160 == 150) { glow_post(TG, GLOW_PORT_SCREEN, 0, PE_CLEAR_SLOT, turn / 160 % 4, 0); mine++; }
    {
      int sn; uint8_t *p = glow_song_take(TG, &sn, &of);
      if (p) { songs++; if (of < last || of > glow_song_changes(TG)) ahead++; last = of; if (songs % 50 == 0) { while (glow_song_put(TG, p, sn) != 1) nap(10000); mine++; } free(p); }
      if (sn < 0) torn++;
      glow_song_ask(TG);
    }
    if (turn % 64 == 0) glow_heard(TG, turn / 64 & 1);   /* (a sound file is made, now and then) */
    while (glow_heard_read(TG, heard_l, heard_r, 512) > 0) {}
    s = s * 1664525u + 1013904223u;
    int ch = 1 + (int)((s >> 8) % 8u), n = 50 + (int)((s >> 12) % 20u);
    glow_set(TG, GS_MACRO, (int)((s >> 20) % 12u), (float)((s >> 8) & 255u) / 255.0f); mine++;
    if (nzs && ++turn % 6 == 0) {                     /* a person's sounds come and go under the notes */
      int slot = (turn / 6) % 3;
      if ((turn / 6) % 7 == 6) mine += (uint64_t)glow_clear(TG, slot);
      else { made_n++; mine += (uint64_t)glow_put(TG, slot, zop_sound(zs[(turn / 6) % nzs])); glow_set(TG, GS_SOUND, (int)((s >> 5) & 3u), (float)(B + slot)); mine++; }
    }
    glow_midi(TG, GLOW_PORT_SCREEN, 0, 1, 0x90 | ch, n, 90); mine++;
    glow_midi(TG, GLOW_PORT_SCREEN, 0, 1, 0xD0 | ch, (int)((s >> 9) & 127u), 0); mine++;
    pictures += glow_snapshot(TG, snap, 1024);
    (void)glow_names_of(TG)->g_grid_note(0, (int)(s % 5u), (int)((s >> 4) % 5u));
    nap(400000);
    glow_midi(TG, GLOW_PORT_SCREEN, 0, 1, 0x80 | ch, n, 0); mine++;
    clock_gettime(CLOCK_MONOTONIC, &t1);
    if ((double)(t1.tv_sec - t0.tv_sec) + (double)(t1.tv_nsec - t0.tv_nsec) * 1e-9 > secs) break;
  }
  /* (the one who sends goes first, and who plays only when all is played: on a slow machine a last note came after the last block) */
  atomic_store(&stop_midi, 1);
  pthread_join(m, 0);
  for (int k = 0; k < 5000 && !glow_idle(TG); k++) { glow_pump(TG); nap(1000000); }
  atomic_store(&stop_all, 1);
  pthread_join(a, 0);
  glow_stats st; glow_stats_read(TG, &st);
  OK(st.events + st.dropped == mine + atomic_load(&sent_n) + st.dropped && st.events == mine + atomic_load(&sent_n),
     "three threads for %.1f s: every event sent was played once (%llu), %llu dropped by a full queue", secs, (unsigned long long)st.events, (unsigned long long)st.dropped);
  OK(songs > 20 && !torn && !ahead, "the song copied %d times while it changed: every copy whole and of one moment (%d torn, %d of no change there was)", songs, torn, ahead);
  OK(pictures > 10 && st.snaps >= (uint32_t)pictures, "the screen got %d pictures of %u", pictures, st.snaps);
  glow_pump(TG);
  int before = freed_n;
  glow_close(TG);
  if (nzs) OK(made_n > 3 && before >= made_n - 3 - 64 && freed_n == made_n, "%d made-up sounds came and went in three slots under the notes: %d freed while it played, all of them once closed", made_n, before);
}

/* ---- how far two dumps are apart ------------------------------------------------------------------------------- */
static int diff(const char *pa, const char *pb)
{
  FILE *a = fopen(pa, "rb"), *b = fopen(pb, "rb"); float x[512], y[512]; double sd = 0, sa = 0, md = 0; long long n = 0, differ = 0;
  if (!a || !b) return 2;
  for (;;) {
    size_t k = fread(x, 4, 512, a), k2 = fread(y, 4, 512, b);
    if (k != k2) { printf("the two are not the same length\n"); return 1; }
    if (!k) break;
    for (size_t i = 0; i < k; i++) { double d = (double)x[i] - (double)y[i]; sd += d * d; sa += (double)x[i] * (double)x[i]; if (fabs(d) > md) md = fabs(d); differ += d != 0; n++; }
  }
  double rd = sqrt(n ? sd / (double)n : 0), ra = sqrt(n ? sa / (double)n : 0);
  printf("%lld values, %lld differ; the most by %.6f; the difference is %.1f dB under the sound (rms %.6f of %.6f)\n", n, differ, md,
         rd > 0 && ra > 0 ? 20.0 * log10(ra / rd) : 999.0, rd, ra);
  return 0;
}

/* How long a note waits (glow_waits): from the time on it to the time its frames are due out, for each link apart.
   The test is the clock: a block of 128 frames is due out at `now`, and each note says how long before that it came. */
static void waits(void)
{
  glow_config cfg = { 48000.0f, 0, 0 };
  glow *g = glow_open(&cfg);
  if (!g) { OK(0, "an engine"); return; }
  static float l[128], r[128];
  const uint64_t ms = 1000000ull, block = (uint64_t)(128.0 * 1e9 / 48000.0);
  uint64_t now = 5000ull * ms;
  glow_waits c, b, o;
#define NEXT() do { glow_pump(g); glow_render(g, l, r, 128, now); now += block; } while (0)
#define READ() do { glow_waits_read(g, GLOW_LINK_CABLE, &c); glow_waits_read(g, GLOW_LINK_BLUETOOTH, &b); glow_waits_read(g, GLOW_LINK_OTHER, &o); } while (0)
#define NOTE(src, ago_us, st, a, v) glow_midi_from(g, GLOW_PORT_MIDI, src, now - (uint64_t)(ago_us) * 1000u, 1, st, a, v)
  glow_source(g, 5, 1); glow_source_link(g, 5, GLOW_LINK_CABLE);
  glow_source(g, 6, 1); glow_source_link(g, 6, GLOW_LINK_BLUETOOTH);
  glow_source(g, 7, 1);
  NEXT(); READ();
  OK(!c.notes && !c.bare && !c.over && !c.median_us && !c.worst_us && !b.notes && !o.notes, "how long a note waits: before any note nothing is counted");
  /* by cable: three fingers that came 1, 2 and 3 ms before their frames are due, each with a bend and a pressure, and their lifts */
  for (int i = 0; i < 3; i++) {
    NOTE(5, 1000 * (i + 1), 0xE1 + i, 0, 70); NOTE(5, 1000 * (i + 1), 0x91 + i, 60 + i, 100); NOTE(5, 1000 * (i + 1), 0xD1 + i, 90, 0);
    NEXT();
    NOTE(5, 9000, 0x81 + i, 60 + i, 0); NOTE(5, 9000, 0x91 + i, 60 + i, 0);
    NEXT();
  }
  READ();
  OK(c.notes == 3 && c.bare == 0 && c.over == 0 && c.worst_us == 3000 && c.median_us >= 2000 && c.median_us < 2125,
     "three notes by cable that came 1, 2 and 3 ms before their frames: the median 2 ms (%u us), the worst 3 ms, none over 5; bends, pressure and lifts are not notes", c.median_us);
  OK(b.notes == 0 && o.notes == 0, "and nothing of it is counted under another link");
  /* by Bluetooth, 12 ms late; a source nobody said the link of; a late one by cable */
  NOTE(6, 12000, 0x91, 67, 100); NOTE(7, 4000, 0x91, 72, 100); NOTE(5, 7000, 0x92, 64, 100);
  NEXT(); READ();
  OK(b.notes == 1 && b.over == 1 && b.worst_us == 12000 && b.median_us >= 12000 && b.median_us < 12125, "a note by Bluetooth that came 12 ms before: counted there, over the 5 ms (%u us)", b.median_us);
  OK(o.notes == 1 && o.over == 0 && o.worst_us == 4000, "a source whose link nobody said: counted apart from both");
  OK(c.notes == 4 && c.over == 1 && c.worst_us == 7000 && c.median_us >= 2000 && c.median_us < 2125, "a late one by cable, 7 ms: the worst, one over, and Bluetooth's 12 ms is not in the cable's numbers");
  NOTE(6, 12000, 0x81, 67, 0); NOTE(7, 4000, 0x81, 72, 0); NOTE(5, 7000, 0x82, 64, 0);
  NEXT();
  /* a note whose time is inside the block being made is on time; one with no time, and one from another clock, are counted apart */
  glow_midi_from(g, GLOW_PORT_MIDI, 5, now + ms, 1, 0x91, 60, 100);
  NEXT();
  glow_midi_from(g, GLOW_PORT_MIDI, 5, 0, 1, 0x92, 62, 100);
  glow_midi_from(g, GLOW_PORT_MIDI, 5, now + 3000ull * ms, 1, 0x93, 64, 100);
  glow_midi_from(g, GLOW_PORT_MIDI, 0, now - 2 * ms, 1, 0x94, 65, 100);
  NEXT(); READ();
  OK(c.notes == 5 && c.worst_us == 7000 && c.over == 1, "a note whose time is in the block being made: on time (no wait), counted");
  OK(c.bare == 2 && o.bare == 0 && o.notes == 1, "a note with no time and one whose time is of another clock: not counted, but told; an unnamed source's nowhere");
  /* a host that tells no time: nothing can be counted */
  NOTE(5, 2000, 0x95, 66, 100);
  glow_pump(g); glow_render(g, l, r, 128, 0); now += block; READ();
  OK(c.notes == 5 && c.bare == 2, "a block made without its time: its notes are not counted either way");
  /* a source that went and came is nobody's link again */
  glow_source(g, 5, 0); glow_source(g, 5, 1);
  NOTE(5, 1000, 0x96, 68, 100);
  NEXT(); READ();
  OK(c.notes == 5 && o.notes == 2, "a number that went and came back (another instrument): its link is unsaid again");
  glow_waits_reset(g);
  NEXT(); READ();
  OK(!c.notes && !c.bare && !c.over && !c.worst_us && !c.median_us && !b.notes && !b.worst_us && !o.notes, "counting starts anew when asked");
  glow_source_link(g, 5, GLOW_LINK_CABLE);
  NOTE(5, 70000, 0x97, 70, 100);
  NEXT(); READ();
  OK(c.notes == 1 && c.over == 1 && c.worst_us == 70000 && c.median_us >= 63875, "a wait longer than the table (70 ms): the worst says how long, the median says 64 ms or more (%u us)", c.median_us);
  glow_waits_read(g, -1, &c); glow_waits_read(g, GLOW_LINKS, &b);
  OK(!c.notes && !b.notes, "a link that is none: nothing");
#undef NEXT
#undef READ
#undef NOTE
  glow_close(g);
}

int main(int argc, char **argv)
{
  if (argc >= 3 && !strcmp(argv[1], "play")) {
    static char out[16384];
    int quantum = argc > 3 ? atoi(argv[3]) : 128, mode = PLAIN;
    if (argc > 4) mode = !strcmp(argv[4], "chunks") ? CHUNKS : !strcmp(argv[4], "stamp") ? STAMP : !strcmp(argv[4], "host") ? HOST : PLAIN;
    if (argc > 6) dump = fopen(argv[6], "wb");
    if (!load(argv[2])) return 2;
    int good = play(quantum, mode, argc > 5 ? (uint32_t)atoi(argv[5]) : 1u, out, sizeof out);
    fputs(out, stdout);
    if (dump) fclose(dump);
    return good ? 0 : 1;
  }
  if (argc >= 2 && !strcmp(argv[1], "unit")) { unit(argc > 2 ? argv[2] : "golden"); together(); staged(); played_last(); waits(); room(); kept_back(); leaning(); song(); for_a_file(); printf(fails ? "%d FAILED\n" : "all passed\n", fails); return fails ? 1 : 0; }
  if (argc >= 2 && !strcmp(argv[1], "song")) { song(); return fails != 0; }
  if (argc >= 2 && !strcmp(argv[1], "file")) { for_a_file(); return fails != 0; }
  if (argc >= 2 && !strcmp(argv[1], "threads")) { threads(argc > 2 ? atof(argv[2]) : 3.0, argc > 3 ? argv[3] : 0); printf(fails ? "%d FAILED\n" : "all passed\n", fails); return fails ? 1 : 0; }
  if (argc >= 4 && !strcmp(argv[1], "diff")) return diff(argv[2], argv[3]);
  fprintf(stderr, "glowtest play <script> [quantum] [plain|chunks|stamp|host] [seed] [dump.f32] | unit [golden dir] | threads [seconds] [golden dir] | diff a b\n");
  return 2;
}
