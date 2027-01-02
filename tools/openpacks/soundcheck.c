/* Every sound of a person's packs played once by the apps' own engine, and what it is like written down: whether it plays, what it takes,
 * how bright and how long it is, what a harder strike does, and its picture. soundcheck.py builds this, runs several side by side and reads
 * what they write. Nothing of a pack is kept in the repository.
 *   soundcheck ZIPS PART PARTS [LIST]      LIST: a file with "zip<tab>the sound's id or its name" a line; without it every sound
 *   soundcheck own 0 1                     the engine's own sounds instead
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#define _FILE_OFFSET_BITS 64
#include <dirent.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "glow_tropic.h"
#include "glowcore.h"
#include "glue.h"

enum { MOST = 1024, RATE = 48000, BLOCK = 128, LEN = RATE * 24 / 10, ROWS = 7, STEPS = 40, FINE = 24, CUTS = 32, EV_SELECT = 3 };   /* (app/ag_play.h PE_SELECT) */
static const glow_scan *scans[MOST];
static struct { glow_zip *z; glow_scan *s; char name[512]; } zips[MOST];
static int nzips;
static char **list; static int nlist;

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + t.tv_nsec * 1e-9; }
/* this thread's own time on the processor: what a sound costs, whatever else the machine is doing */
static double spent(void) { struct timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return (double)t.tv_sec + t.tv_nsec * 1e-9; }
static int reads(void *me, uint64_t at, void *to, size_t n)
{
  size_t done = 0;
  while (done < n) { const ssize_t k = pread((int)(intptr_t)me, (char *)to + done, n - done, (off_t)(at + done)); if (k <= 0) return 0; done += (size_t)k; }
  return 1;
}
static int by_name(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

static void open_zips(const char *dir)
{
  char *names[MOST]; int n = 0; DIR *d = opendir(dir); struct dirent *e;
  if (!d) { fprintf(stderr, "%s: no such folder\n", dir); exit(2); }
  while ((e = readdir(d)) && n < MOST) { const size_t l = strlen(e->d_name); if (l > 4 && e->d_name[0] != '.' && !strcasecmp(e->d_name + l - 4, ".zip")) names[n++] = strdup(e->d_name); }
  closedir(d); qsort(names, (size_t)n, sizeof *names, by_name);
  for (int i = 0; i < n; i++) {
    char path[4096], plain[512]; struct stat st; const char *why = 0;
    snprintf(path, sizeof path, "%s/%s", dir, names[i]); snprintf(plain, sizeof plain, "%.*s", (int)strlen(names[i]) - 4, names[i]);
    const int f = open(path, O_RDONLY);
    if (f < 0 || fstat(f, &st)) continue;
    glow_zip *z = glow_zip_open_read(reads, (void *)(intptr_t)f, (uint64_t)st.st_size, &why);
    glow_scan *s = z ? glow_scan_zip(z, plain, &why) : 0;
    if (!s) { fprintf(stderr, "%s: %s\n", names[i], why ? why : "it does not open"); continue; }
    snprintf(zips[nzips].name, sizeof zips[nzips].name, "%s", names[i]); zips[nzips].z = z; zips[nzips].s = s; nzips++;
  }
}

static void read_list(const char *path)
{
  FILE *f = fopen(path, "rb"); char line[2048];
  if (!f) { perror(path); exit(2); }
  while (fgets(line, sizeof line, f)) { line[strcspn(line, "\r\n")] = 0; if (!line[0]) continue; list = realloc(list, (size_t)(nlist + 1) * sizeof *list); list[nlist++] = strdup(line); }
  fclose(f);
}
static int listed(const char *zip, const glow_psound *s)
{
  const size_t l = strlen(zip);
  if (!list) return 1;
  for (int i = 0; i < nlist; i++) if (!strncasecmp(list[i], zip, l) && list[i][l] == '\t' && (!strcasecmp(list[i] + l + 1, s->id) || !strcasecmp(list[i] + l + 1, s->name))) return 1;
  return 0;
}

static void text(const char *s)                                    /* a JSON string */
{
  putchar('"');
  for (; *s; s++) { const unsigned char c = (unsigned char)*s; if (c == '"' || c == '\\') printf("\\%c", c); else if (c < 32) printf("\\u%04x", c); else putchar(c); }
  putchar('"');
}

static float L[LEN + BLOCK], R[LEN + BLOCK];
/* one note struck that hard and let go after a second and a half; of a kit kick, clap, hat and snare. The part of the time it took to make */
static double play(glow *g, int sound, int strike)
{
  static const int HIT[4] = { 36, 39, 42, 38 };
  const glow_names *n = glow_names_of(g); const glow_config cfg = { RATE, 0, 0 };
  const int kit = n->g_sound_is_kit(sound), note = n->g_sound_cat(sound) == 2 ? 36 : 60; float l[BLOCK], r[BLOCK];
  glow_reopen(g, &cfg);
  glow_set(g, GS_PRESS, 0, GLOW_APPS_PRESS); glow_post(g, GLOW_PORT_SCREEN, 0, EV_SELECT, 0, 0);
  glow_set(g, GS_SPACE, 0, 0); glow_set(g, GS_SOUND, 0, (float)sound); glow_set(g, GS_LEVEL, 0, 0.4f);
  for (int i = 0; i < 100; i++) glow_render(g, l, r, BLOCK, 0);
  const double t0 = spent();
  for (int t = 0, h = 0; t < LEN; t += BLOCK) {
    if (kit) { if (h < 4 && t >= h * LEN / 4) glow_render_midi(g, 0, 1, 0x90, HIT[h++], strike); }
    else if (t == 0) glow_render_midi(g, 0, 1, 0x90, note, strike);
    else if (!h && t >= LEN * 5 / 8) { glow_render_midi(g, 0, 1, 0x80, note, 64); h = 1; }
    glow_render(g, L + t, R + t, BLOCK, 0);
  }
  return (spent() - t0) / 2.4;
}

/* six notes held for two seconds (of a kit four pads, over and over): the part of the time they took. With `load`, one note's, it
   says what a sound costs by itself and what each further note adds */
static double chord(glow *g, int sound)
{
  static const int HIT[4] = { 36, 39, 42, 38 }, NOTE[6] = { 0, 7, 12, 16, 19, 24 };
  const glow_names *n = glow_names_of(g); const glow_config cfg = { RATE, 0, 0 };
  const int kit = n->g_sound_is_kit(sound), low = n->g_sound_cat(sound) == 2 ? 36 : 48; float l[BLOCK], r[BLOCK];
  glow_reopen(g, &cfg);
  glow_set(g, GS_PRESS, 0, GLOW_APPS_PRESS); glow_post(g, GLOW_PORT_SCREEN, 0, EV_SELECT, 0, 0);
  glow_set(g, GS_SPACE, 0, 0); glow_set(g, GS_SOUND, 0, (float)sound); glow_set(g, GS_LEVEL, 0, 0.4f);
  for (int i = 0; i < 100; i++) glow_render(g, l, r, BLOCK, 0);
  const double t0 = spent();
  for (int t = 0, h = 0; t < 2 * RATE; t += BLOCK) {
    if (kit) { if (t >= h * RATE / 8) { glow_render_midi(g, 0, 1, 0x90, HIT[h & 3], 100); h++; } }
    else if (t == 0) for (int i = 0; i < 6; i++) glow_render_midi(g, 0, 1, 0x90, low + NOTE[i], 100);
    glow_render(g, l, r, BLOCK, 0);
  }
  return (spent() - t0) / 2;
}

/* how loud each band is over the time: band-passes from `lo` up by `step`, `cuts` pieces of the time */
static void bands(int n, const float *f, float q, int cuts, double *out)
{
  for (int b = 0; b < n; b++) {
    const double w = 2 * M_PI * f[b] / RATE, al = sin(w) / 2 / q, a0 = 1 + al, b0 = al / a0, a1 = -2 * cos(w) / a0, a2 = (1 - al) / a0; double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    for (int i = 0; i < cuts; i++) out[b * cuts + i] = 0;
    for (int t = 0; t < LEN; t++) { const double x = 0.5 * (L[t] + R[t]), y = b0 * (x - x2) - a1 * y1 - a2 * y2; x2 = x1; x1 = x; y2 = y1; y1 = y; out[b * cuts + (int)((int64_t)t * cuts / LEN)] += y * y; }
    for (int i = 0; i < cuts; i++) out[b * cuts + i] = sqrt(out[b * cuts + i] * cuts / LEN);
  }
}
static double loud(void) { double s = 0; for (int t = 0; t < LEN * 5 / 8; t++) s += L[t] * L[t] + R[t] * R[t]; return 10 * log10(s / (LEN * 5 / 4) + 1e-12); }

static void report(glow *g, int n, double bytes, double load, double took);
static void check(glow *g, int zip, const glow_psound *s)
{
  char why[256] = ""; const char *said = 0; glow_sound *made = 0; double bytes = 0, load = 0; const double t0 = now();
  printf("{\"zip\":"); text(zips[zip].name); printf(",\"id\":"); text(s->id); printf(",\"name\":"); text(s->name); printf(",\"pack\":"); text(s->pack); printf(",\"kit\":%d,\"preset\":%d", s->kit != 0, s->preset >= 0);
  if (s->preset >= 0) {
    glow_tropic_made m; memset(&m, 0, sizeof m); scans[0] = zips[zip].s;
    for (int i = 0, k = 1; i < nzips; i++) if (i != zip) scans[k++] = zips[i].s;
    made = glow_tropic_prepare(zips[zip].z, s, scans, nzips, RATE, 6e9, 0, &m, why, sizeof why);
    bytes = (double)m.bytes; load = m.load;
  }
  if (!made && (s->preset < 0 || s->nz || s->voice)) {
    glow_made m; memset(&m, 0, sizeof m); made = glow_pack_prepare(zips[zip].z, s, 128.0 * 1048576, 0, 0, &m, &said); bytes = (double)m.bytes;
    if (made && why[0]) { printf(",\"instead\":"); text(why); }   /* (a plain sample or a voice stands in for the preset: heard, but not as it was made) */
    if (made) why[0] = 0;
  }
  const double took = now() - t0;
  if (!made || !glow_put(g, 0, made)) { printf(",\"wrong\":"); text(why[0] ? why : said ? said : "it could not be made ready"); puts("}"); fflush(stdout); return; }
  report(g, glow_names_of(g)->g_builtin_count(), bytes, load, took);
}

/* what sound n is like, as it is heard */
static void report(glow *g, int n, double bytes, double load, double took)
{
  static const float ROW[ROWS] = { 90, 200, 420, 900, 1900, 4200, 9000 };
  static double d[FINE * CUTS]; float fine[FINE];
  play(g, n, 30); const double soft = loud(); play(g, n, 120); const double hard = loud();
  const double six = chord(g, n), cost = play(g, n, 100), level = loud(); if (cost > load) load = cost;
  float peak = 0; double side = 0, mid = 0;
  for (int t = 0; t < LEN; t++) { const float a = fabsf(L[t]), b = fabsf(R[t]); if (a > peak) peak = a; if (b > peak) peak = b; side += (L[t] - R[t]) * (L[t] - R[t]); mid += (L[t] + R[t]) * (L[t] + R[t]); }
  printf(",\"memory_mb\":%.1f,\"load\":%.4f,\"load_6\":%.4f,\"seconds\":%.2f,\"level\":%.1f,\"peak\":%.3f,\"strike\":%.1f,\"width\":%.2f", bytes / 1048576, load, six, took, level, peak, hard - soft, sqrt(side / (side + mid + 1e-12)));
  for (int i = 0; i < FINE; i++) fine[i] = 50.0f * powf(2.0f, (float)i * 8.0f / (FINE - 1));
  bands(FINE, fine, 3.0f, CUTS, d); double top = 1e-9, sum = 0, at = 0;
  for (int i = 0; i < FINE * CUTS; i++) { if (d[i] > top) top = d[i]; }
  for (int b = 0; b < FINE; b++) for (int i = 0; i < CUTS; i++) { const double e = d[b * CUTS + i] * d[b * CUTS + i]; sum += e; at += e * b; }
  printf(",\"bright\":%.0f,\"fine\":\"", 50.0 * pow(2.0, sum > 0 ? at / sum * 8 / (FINE - 1) : 0));
  /* (the loudest 48 dB, a letter for each 2 dB: what two sounds are held against each other by) */
  for (int i = 0; i < FINE * CUTS; i++) { const double k = 24 + 20 * log10(d[i] / top + 1e-9) / 2; putchar('a' + (k < 0 ? 0 : (int)k)); }
  printf("\",\"shape\":["); bands(ROWS, ROW, 1.1f, STEPS, d); top = 1e-9;
  for (int i = 0; i < ROWS * STEPS; i++) if (d[i] > top) top = d[i];
  for (int b = 0; b < ROWS; b++) { printf(b ? ",[" : "["); for (int i = 0; i < STEPS; i++) printf(i ? ",%d" : "%d", (int)lround(99 * sqrt(d[b * STEPS + i] / top))); putchar(']'); }
  puts("]}"); fflush(stdout);
}

int main(int argc, char **argv)
{
  if (argc < 4) { fputs("soundcheck ZIPS PART PARTS [LIST]\n", stderr); return 2; }
  const int part = atoi(argv[2]), parts = atoi(argv[3]); int k = 0; const glow_config cfg = { RATE, 0, 0 };
  if (argc > 4) read_list(argv[4]);
  glow *g = glow_open(&cfg);
  if (!g) { fputs("no engine\n", stderr); return 2; }
  if (!strcmp(argv[1], "own")) {
    const glow_names *names = glow_names_of(g);
    for (int n = 0; n < names->g_builtin_count(); n++) { printf("{\"zip\":\"own\",\"id\":"); text(names->g_sound_name(n)); printf(",\"name\":"); text(names->g_sound_name(n)); printf(",\"pack\":\"\",\"kit\":%d,\"preset\":0", names->g_sound_is_kit(n)); report(g, n, 0, 0, 0); }
    glow_close(g);
    return 0;
  }
  open_zips(argv[1]);
  for (int z = 0; z < nzips; z++) for (int p = 0; p < glow_scan_packs(zips[z].s); p++) {
    const glow_ppack *q = glow_scan_pack(zips[z].s, p);
    for (int i = 0; i < q->nsounds; i++) if (listed(zips[z].name, &q->sounds[i]) && k++ % parts == part) check(g, z, &q->sounds[i]);
  }
  glow_close(g);
  return 0;
}
