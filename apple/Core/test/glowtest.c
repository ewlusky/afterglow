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
 *   glowtest threads [seconds]   a screen, a MIDI thread and the audio thread at once (for -fsanitize=thread)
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
enum { PE_SELECT = 3, PE_SUSTAIN = 6, PE_PANIC = 17, PE_LAST_KNOWN = 23 };

static int fails;
#define OK(c, ...) do { int ok_ = (c); printf(ok_ ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

/* ---- a script ---------------------------------------------------------------------------------------------------- */
typedef struct { char op; long a, b, c; uint32_t bits; char name[48]; } op_t;
static op_t *ops; static int nops;
static int load(const char *path)
{
  FILE *f = fopen(path, "r"); char line[256]; int cap = 0;
  if (!f) { fprintf(stderr, "glowtest: no %s\n", path); return 0; }
  nops = 0;
  while (fgets(line, sizeof line, f)) {
    op_t o; memset(&o, 0, sizeof o); o.op = line[0];
    unsigned long u = 0;
    switch (o.op) {
    case 'i': case 'r': sscanf(line + 1, "%ld", &o.a); break;
    case 's': sscanf(line + 1, "%ld %ld %lx", &o.a, &o.b, &u); o.bits = (uint32_t)u; break;
    case 'e': case 'm': case 'p': sscanf(line + 1, "%ld %ld %ld", &o.a, &o.b, &o.c); break;
    case 'c': sscanf(line + 1, "%47s %ld", o.name, &o.a); break;
    default: continue;
    }
    if (nops == cap) { cap = cap ? cap * 2 : 1024; ops = (op_t *)realloc(ops, (size_t)cap * sizeof *ops); }
    ops[nops++] = o;
  }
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
        else if (q->op == 'e') glow_post(g, GLOW_PORT_SCREEN, when, (int)q->a, (int)q->b, (int)q->c);
        else glow_midi(g, GLOW_PORT_SCREEN, when, q->op == 'p', (int)q->a, (int)q->b, (int)q->c);
        continue;
      }
      /* after some sound: only a mode that can say when (and never a setting, which has no time of its own) */
      if (mode == PLAIN || mode == CHUNKS || q->op == 's' || (mode == HOST && q->op == 'e') || nev == 400 || frames > 6000) break;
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
  OK(glow_snap_len(g) == 16 + (int)glow_get(g, GS_N_VOICES, 0) * 8 + (int)glow_get(g, GS_N_FX_SLOTS, 0) * 2 + 52, "a picture is %d floats", glow_snap_len(g));
  OK((int)glow_get(g, GS_PE_LAST, 0) == PE_LAST_KNOWN, "the player's events are numbered as this test has them (the last is %d)", (int)glow_get(g, GS_PE_LAST, 0));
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

/* ---- threads: a screen and a MIDI thread play while the audio thread makes the sound ------------------------------- */
static glow *TG; static _Atomic int stop_all; static _Atomic uint64_t sent_n;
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
  while (!atomic_load(&stop_all)) {
    s = s * 1664525u + 1013904223u; int n = 48 + (int)((s >> 8) % 24u);
    atomic_fetch_add(&sent_n, (uint64_t)glow_midi(TG, GLOW_PORT_MIDI, 0, 0, 0x90, n, 100));
    nap(300000);
    atomic_fetch_add(&sent_n, (uint64_t)glow_midi(TG, GLOW_PORT_MIDI, 0, 0, 0x80, n, 0));
  }
  return 0;
}
static void threads(double secs)
{
  static float snap[1024];
  glow_config cfg = { 48000.0f, 0, 0 };
  TG = glow_open(&cfg);
  if (!TG) { OK(0, "the engine opens"); return; }
  pthread_t a, m; uint32_t s = 3; int pictures = 0; uint64_t mine = 0;
  pthread_create(&a, 0, audio_main, 0); pthread_create(&m, 0, midi_main, 0);
  struct timespec t0, t1; clock_gettime(CLOCK_MONOTONIC, &t0);
  for (;;) {                                          /* this thread is the screen */
    s = s * 1664525u + 1013904223u;
    int ch = 1 + (int)((s >> 8) % 8u), n = 50 + (int)((s >> 12) % 20u);
    glow_set(TG, GS_MACRO, (int)((s >> 20) % 12u), (float)((s >> 8) & 255u) / 255.0f); mine++;
    glow_midi(TG, GLOW_PORT_SCREEN, 0, 1, 0x90 | ch, n, 90); mine++;
    glow_midi(TG, GLOW_PORT_SCREEN, 0, 1, 0xD0 | ch, (int)((s >> 9) & 127u), 0); mine++;
    pictures += glow_snapshot(TG, snap, 1024);
    (void)glow_names_of(TG)->g_grid_note(0, (int)(s % 5u), (int)((s >> 4) % 5u));
    nap(400000);
    glow_midi(TG, GLOW_PORT_SCREEN, 0, 1, 0x80 | ch, n, 0); mine++;
    clock_gettime(CLOCK_MONOTONIC, &t1);
    if ((double)(t1.tv_sec - t0.tv_sec) + (double)(t1.tv_nsec - t0.tv_nsec) * 1e-9 > secs) break;
  }
  atomic_store(&stop_all, 1);
  pthread_join(m, 0);
  for (int k = 0; k < 200 && !glow_idle(TG); k++) { glow_pump(TG); nap(1000000); }
  pthread_join(a, 0);
  glow_stats st; glow_stats_read(TG, &st);
  OK(st.events + st.dropped == mine + atomic_load(&sent_n) + st.dropped && st.events == mine + atomic_load(&sent_n),
     "three threads for %.1f s: every event sent was played once (%llu), %llu dropped by a full queue", secs, (unsigned long long)st.events, (unsigned long long)st.dropped);
  OK(pictures > 10 && st.snaps >= (uint32_t)pictures, "the screen got %d pictures of %u", pictures, st.snaps);
  glow_close(TG);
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
  if (argc >= 2 && !strcmp(argv[1], "unit")) { unit(argc > 2 ? argv[2] : "golden"); printf(fails ? "%d FAILED\n" : "all passed\n", fails); return fails ? 1 : 0; }
  if (argc >= 2 && !strcmp(argv[1], "threads")) { threads(argc > 2 ? atof(argv[2]) : 3.0); printf(fails ? "%d FAILED\n" : "all passed\n", fails); return fails ? 1 : 0; }
  if (argc >= 4 && !strcmp(argv[1], "diff")) return diff(argv[2], argv[3]);
  fprintf(stderr, "glowtest play <script> [quantum] [plain|chunks|stamp|host] [seed] [dump.f32] | unit [golden dir] | threads [seconds] | diff a b\n");
  return 2;
}
