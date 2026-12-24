/* GlowCore – big sample sets kept decoded in a folder (include/glow_store.h says what this is).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * A file: 8 bytes "GLOWSET1", the number of samples, a mark of what it was made from, then per sample its frames, channels and
 * rate; from the next PAGE on, each channel's 16-bit samples, every channel from a PAGE of its own. It is written under
 * another name and renamed when it is whole, so a file with the right name is a whole one. */
#define _POSIX_C_SOURCE 200809L
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#else
#define _DEFAULT_SOURCE
#endif
#include "glow_store.h"
#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __APPLE__
#include <dispatch/dispatch.h>
typedef dispatch_semaphore_t bell;
static int bell_new(bell *b) { return (*b = dispatch_semaphore_create(0)) != 0; }
static void bell_ring(bell *b) { dispatch_semaphore_signal(*b); }
static void bell_wait(bell *b) { dispatch_semaphore_wait(*b, DISPATCH_TIME_FOREVER); }
static void bell_free(bell *b) { dispatch_release(*b); }
#else
#include <semaphore.h>
typedef sem_t bell;
static int bell_new(bell *b) { return sem_init(b, 0, 0) == 0; }
static void bell_ring(bell *b) { sem_post(b); }
static void bell_wait(bell *b) { while (sem_wait(b)) { } }
static void bell_free(bell *b) { sem_destroy(b); }
#endif

#define PAGE 16384u                                   /* (iOS's; a multiple of the others') */
#define HELD_SECONDS 0.25
#define HELD_MOST (48u << 20)                         /* a set's held beginnings together */
#define NOTES 64                                      /* notes a set may be told of before the reader has got to them */

typedef struct { int lokey, hikey, lovel, hivel, sample; uint64_t from, bytes; } zone;   /* (from, bytes: in one channel) */
struct glow_kept {
  glow_store *st; glow_kept *next;
  uint8_t *map; size_t size;
  int ns, nz; uint32_t *ch; uint64_t *at;             /* at: where a sample's first channel lies; the second PAGEs on */
  uint64_t *step;                                     /* from a sample's first channel to its second */
  zone *z; uint64_t held;
  _Atomic uint32_t in; uint32_t out; _Atomic uint16_t note[NOTES];
};
struct glow_store {
  char dir[1024]; uint64_t most, big;
  pthread_mutex_t making, list;                       /* (list: the sets handed out. The reader holds it while it reads) */
  pthread_t reader; int runs; bell wake; _Atomic int stop;
  glow_kept *kept;
};

static uint64_t up(uint64_t n) { return (n + PAGE - 1) / PAGE * PAGE; }
static _Atomic uint32_t felt;                         /* (so that a read is not taken out as useless) */
static void touch(const uint8_t *p, uint64_t from, uint64_t bytes)
{
  uint32_t s = 0;
  for (uint64_t a = from / PAGE * PAGE; a < from + bytes; a += PAGE) s += p[a];
  atomic_fetch_add_explicit(&felt, s, memory_order_relaxed);
}
static void ahead(const glow_kept *k, int key, int vel)
{
  for (int i = 0; i < k->nz; i++) {
    const zone *z = &k->z[i];
    if (key < z->lokey || key > z->hikey || vel < z->lovel || vel > z->hivel) continue;
    for (uint32_t c = 0; c < k->ch[z->sample]; c++) touch(k->map, k->at[z->sample] + c * k->step[z->sample] + z->from, z->bytes);
  }
}
static void *reader(void *p)
{
  glow_store *st = (glow_store *)p;
  while (!atomic_load(&st->stop)) {
    bell_wait(&st->wake);
    pthread_mutex_lock(&st->list);
    for (glow_kept *k = st->kept; k; k = k->next) {
      uint32_t in = atomic_load_explicit(&k->in, memory_order_acquire);
      if (in - k->out > NOTES) k->out = in - NOTES;
      for (; k->out != in; k->out++) { uint16_t n = atomic_load_explicit(&k->note[k->out % NOTES], memory_order_relaxed); ahead(k, n >> 8, n & 255); }
    }
    pthread_mutex_unlock(&st->list);
  }
  return 0;
}

glow_store *glow_store_open(const char *dir, uint64_t most, uint64_t big)
{
  glow_store *st = (glow_store *)calloc(1, sizeof *st);
  if (!st) return 0;
  if (strlen(dir) + 64 > sizeof st->dir || !bell_new(&st->wake)) { free(st); return 0; }
  strcpy(st->dir, dir); st->most = most; st->big = big;
  pthread_mutex_init(&st->making, 0); pthread_mutex_init(&st->list, 0);
  st->runs = pthread_create(&st->reader, 0, reader, st) == 0;   /* (without it everything plays; a slow storage may be heard) */
  return st;
}
int glow_store_wants(const glow_store *st, uint64_t bytes) { return bytes >= st->big; }
void glow_store_close(glow_store *st)
{
  if (!st) return;
  if (st->runs) { atomic_store(&st->stop, 1); bell_ring(&st->wake); pthread_join(st->reader, 0); }
  bell_free(&st->wake); pthread_mutex_destroy(&st->making); pthread_mutex_destroy(&st->list);
  free(st);
}

/* ---- its files ------------------------------------------------------------------------------------------------------ */
static int ours(const char *n) { size_t k = strlen(n); return k > 5 && (!strcmp(n + k - 5, ".gset") || !strcmp(n + k - 5, ".part")); }
/* room for so many bytes more: the files used longest ago go (one that is mapped plays on: the system keeps it till then) */
static void make_room(glow_store *st, uint64_t need)
{
  for (;;) {
    DIR *d = opendir(st->dir);
    if (!d) return;
    char p[1400], old[1400] = ""; uint64_t sum = 0; time_t when = 0; struct stat s; struct dirent *e;
    while ((e = readdir(d)) != 0) {
      if (!ours(e->d_name) || snprintf(p, sizeof p, "%s/%s", st->dir, e->d_name) >= (int)sizeof p || stat(p, &s)) continue;
      sum += (uint64_t)s.st_size;
      if (!old[0] || s.st_mtime < when) { strcpy(old, p); when = s.st_mtime; }
    }
    closedir(d);
    if (sum + need <= st->most || !old[0] || unlink(old)) return;
  }
}
static int put(FILE *f, const void *p, size_t n) { return fwrite(p, 1, n, f) == n; }
static int fill(FILE *f, uint64_t to) { static const uint8_t no[PAGE]; long at = ftell(f); return at >= 0 && (uint64_t)at <= to && to - (uint64_t)at <= PAGE && put(f, no, (size_t)(to - (uint64_t)at)); }
static int make(const char *path, const uint32_t *head, size_t hn, glow_samples *set, const char **why)
{
  char part[1400];
  snprintf(part, sizeof part, "%s.part", path);
  FILE *f = fopen(part, "wb");
  if (!f) { *why = "the device's storage does not take it"; return 0; }
  int ok = put(f, head, hn) && fill(f, up(hn));
  uint64_t at = up(hn);
  if (!ok) *why = "the device's storage is full";
  for (int k = 0; ok && k < set->ns; k++) {
    if (!glow_samples_decode(set, k, why)) { ok = 0; break; }
    const glow_ssample *m = &set->samples[k];
    for (uint32_t c = 0; ok && c < m->ch; c++) {
      at += up((uint64_t)m->frames * 2);
      if (!(ok = put(f, m->pcm[c], (size_t)m->frames * 2) && fill(f, at))) *why = "the device's storage is full";
    }
    glow_samples_undo(set, k);
  }
  if (fclose(f) && ok) { ok = 0; *why = "the device's storage is full"; }
  if (ok && rename(part, path)) { ok = 0; *why = "the device's storage does not take it"; }
  if (!ok) unlink(part);
  return ok;
}
static uint64_t mark_of(const glow_samples *set)      /* what it is made from: another set of the same id has other sizes */
{
  uint64_t h = 1469598103934665603ull;
  for (int k = 0; k < set->ns; k++) {
    const glow_ssample *m = &set->samples[k];
    const uint64_t v[3] = { glow_samples_size(set, k), m->frames, (uint64_t)m->rate << 8 | m->ch };
    for (int i = 0; i < 3; i++) for (int b = 0; b < 64; b += 8) h = (h ^ ((v[i] >> b) & 255)) * 1099511628211ull;
  }
  return h;
}
static uint8_t *map_whole(const char *path, const uint32_t *head, size_t hn, uint64_t size)
{
  int fd = open(path, O_RDONLY | O_CLOEXEC); struct stat s;
  if (fd < 0) return 0;
  void *p = fstat(fd, &s) || (uint64_t)s.st_size != size ? MAP_FAILED : mmap(0, (size_t)size, PROT_READ, MAP_SHARED, fd, 0);
  close(fd);
  if (p == MAP_FAILED) return 0;
  if (memcmp(p, head, hn)) { munmap(p, (size_t)size); return 0; }
  return (uint8_t *)p;
}

glow_kept *glow_store_keep(glow_store *st, const char *id, glow_samples *set, const char **why)
{
  const char *none = 0; char path[1300]; size_t n = 0;
  if (!why) why = &none;
  *why = "no memory";
  const size_t hn = 20 + 12 * (size_t)set->ns;
  uint32_t *head = (uint32_t *)malloc(hn);
  glow_kept *k = (glow_kept *)calloc(1, sizeof *k);
  if (head && k) {
    k->ch = (uint32_t *)calloc((size_t)set->ns, sizeof *k->ch); k->at = (uint64_t *)calloc((size_t)set->ns, sizeof *k->at);
    k->step = (uint64_t *)calloc((size_t)set->ns, sizeof *k->step); k->z = (zone *)calloc((size_t)set->nz, sizeof *k->z);
  }
  if (!head || !k || !k->ch || !k->at || !k->step || !k->z) { free(head); glow_store_drop(k); return 0; }
  const uint64_t mark = mark_of(set);
  memcpy(head, "GLOWSET1", 8); head[2] = (uint32_t)set->ns; memcpy(head + 3, &mark, 8);
  uint64_t size = up(hn);
  for (int i = 0; i < set->ns; i++) {
    const glow_ssample *m = &set->samples[i];
    head[5 + 3 * i] = m->frames; head[6 + 3 * i] = m->ch; head[7 + 3 * i] = m->rate;
    k->ch[i] = m->ch; k->at[i] = size; k->step[i] = up((uint64_t)m->frames * 2);
    size += k->step[i] * m->ch;
  }
  k->ns = set->ns; k->size = (size_t)size;
  int at = snprintf(path, sizeof path, "%s/", st->dir);
  for (const char *p = id; *p && n < 48; p++) if ((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z')) { path[at++] = *p; n++; }
  snprintf(path + at, sizeof path - (size_t)at, "-%016llx.gset", (unsigned long long)mark);
  pthread_mutex_lock(&st->making);
  *why = 0;
  if (!(k->map = map_whole(path, head, hn, size))) {
    unlink(path);
    if (size > st->most) *why = "its samples are larger than the room set aside for them";
    else { make_room(st, size); if (make(path, head, hn, set, why) && !(k->map = map_whole(path, head, hn, size))) *why = "the device's storage does not take it"; }
  } else utimensat(AT_FDCWD, path, 0, 0);
  pthread_mutex_unlock(&st->making);
  free(head);
  if (!k->map) { glow_store_drop(k); return 0; }
  for (int i = 0; i < set->nz; i++) {
    const glow_szone *z = &set->zones[i]; const glow_ssample *m = &set->samples[z->sample];
    zone *o = &k->z[k->nz++];
    *o = (zone){ z->lokey, z->hikey, z->lovel, z->hivel, z->sample, (uint64_t)z->start * 2, (uint64_t)(z->end - z->start) * 2 };
    uint64_t first = (uint64_t)(HELD_SECONDS * m->rate) * 2;
    if (first > o->bytes) first = o->bytes;
    if (k->held + first * m->ch > HELD_MOST) continue;
    for (uint32_t c = 0; c < m->ch; c++) {
      uint64_t from = k->at[z->sample] + c * k->step[z->sample] + o->from, page = from / PAGE * PAGE;
      touch(k->map, from, first); (void)mlock(k->map + page, (size_t)(from + first - page));   /* (not allowed: it was read, and likely stays) */
    }
    k->held += first * m->ch;
  }
  pthread_mutex_lock(&st->list); k->st = st; k->next = st->kept; st->kept = k; pthread_mutex_unlock(&st->list);
  return k;
}
const int16_t *glow_kept_pcm(const glow_kept *k, int s, int c) { return (const int16_t *)(const void *)(k->map + k->at[s] + (c && k->ch[s] > 1 ? k->step[s] : 0)); }
uint64_t glow_kept_held(const glow_kept *k) { return k->held; }
void glow_kept_note(glow_kept *k, int key, int vel)
{
  uint32_t in = atomic_load_explicit(&k->in, memory_order_relaxed);
  atomic_store_explicit(&k->note[in % NOTES], (uint16_t)((key & 127) << 8 | (vel & 127)), memory_order_relaxed);
  atomic_store_explicit(&k->in, in + 1, memory_order_release);
  bell_ring(&k->st->wake);
}
void glow_store_drop(glow_kept *k)
{
  if (!k) return;
  if (k->st) {
    pthread_mutex_lock(&k->st->list);
    for (glow_kept **p = &k->st->kept; *p; p = &(*p)->next) if (*p == k) { *p = k->next; break; }
    pthread_mutex_unlock(&k->st->list);
  }
  if (k->map) munmap(k->map, k->size);
  free(k->ch); free(k->at); free(k->step); free(k->z); free(k);
}
