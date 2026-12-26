/* The song's file (glow_keep.c) – written, read, and ended in the middle of everything.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 *   keeptest <an empty folder> [seconds of being killed: 2]
 * A program that writes song after song is ended at every step of a write in turn, then killed (SIGKILL, as iOS does it)
 * at moments of no one's choosing: what is read afterwards must be a whole song, and never an older one than the last that
 * glow_keep_write said was kept. What no test here can do is take the power from a device. */
#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#include <stdint.h>
static void step(int at);
#define GLOW_KEEP_STEP(what) step(what)
#include "../glow_keep.c"
#include <signal.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>

static int fails, end_at;
#define OK(c, ...) do { int ok_ = (c); printf(ok_ ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)
static void step(int at) { if (at == end_at) _exit(0); }

static char path[900];
static uint8_t song[150000];
/* song number k, of a length of its own, its number all through it */
static int made(uint32_t k)
{
  const int n = 24 + (int)(k * 7919u % 145000u);
  for (int i = 0; i < n; i++) song[i] = (uint8_t)(k >> (8 * (i & 3))) ^ (uint8_t)(i * 31);
  return n;
}
static long number(int which, int *what)             /* the number of the song that is there; -1: none, or not one of ours */
{
  uint8_t *p; int n;
  *what = glow_keep_read(path, which, &p, &n);
  if (*what != GLOW_KEEP_WHOLE) return -1;
  long k = -1;
  if (n >= 24) {
    uint32_t v = 0;
    for (int i = 0; i < 4; i++) v |= (uint32_t)(uint8_t)(p[i] ^ (uint8_t)(i * 31)) << (8 * i);
    if (made(v) == n && !memcmp(song, p, (size_t)n)) k = (long)v;
  }
  free(p);
  return k;
}
static const char *file(const char *end) { static char f[4][1000]; static int i; i = (i + 1) & 3; snprintf(f[i], sizeof f[i], "%s%s", path, end); return f[i]; }
static long size_of(const char *f) { struct stat s; return stat(f, &s) ? -1 : (long)s.st_size; }
static void none(void)
{
  char end[] = ".other1";
  unlink(path); unlink(file(".before")); unlink(file(".new"));
  for (; end[6] <= '9'; end[6]++) unlink(file(end));
}
static void hurt(void) { FILE *f = fopen(path, "r+b"); if (f) { fseek(f, 40, SEEK_SET); fputc('?', f); fputc('!', f); fclose(f); } }
static int keep(uint32_t k, int loops) { const int n = made(k); return glow_keep_write(path, song, n, loops); }

int main(int argc, char **argv)
{
  int what, w2;
  if (argc < 2) return 2;
  const double secs = argc > 2 ? atof(argv[2]) : 2.0;
  snprintf(path, sizeof path, "%s/song", argv[1]);
  none();
  OK(crc32((const uint8_t *)"123456789", 9) == 0xCBF43926u, "the sum is CRC-32's (its check value)");
  long a = number(GLOW_KEEP_LAST, &what), b = number(GLOW_KEEP_BEFORE, &w2);
  OK(a == -1 && what == GLOW_KEEP_NONE && w2 == GLOW_KEEP_NONE, "nothing kept yet: none");
  int e = keep(1, 3), n = made(1);
  a = number(GLOW_KEEP_LAST, &what);
  OK(!e && a == 1 && size_of(path) == 32 + n && size_of(file(".new")) == -1 && size_of(file(".before")) == -1, "a song kept, and read: the same bytes, and nothing else left lying");
  keep(2, 1); a = number(GLOW_KEEP_LAST, &what); b = number(GLOW_KEEP_BEFORE, &w2);
  OK(a == 2 && b == 1, "another: it is the last, and the one before it is there");
  keep(3, 0); keep(4, 0); a = number(GLOW_KEEP_LAST, &what); b = number(GLOW_KEEP_BEFORE, &w2);
  OK(a == 4 && b == 2, "songs with no loop: the last is kept, and does not push out the one that had loops (%ld, %ld)", a, b);

  /* ---- damage */
  int bad = 0; keep(5, 2); keep(6, 2); n = 32 + made(6);
  uint8_t *whole = (uint8_t *)malloc((size_t)n + 1);
  FILE *f = fopen(path, "rb"); if (!f || fread(whole, 1, (size_t)n, f) != (size_t)n) return 2; fclose(f);
  for (int i = 0; i < 3000; i++) {
    const int at = i < 32 ? i : (int)((uint32_t)i * 2654435761u % (uint32_t)n), cut = i % 3 == 0;
    whole[at] ^= (uint8_t)(1 << (i & 7));
    f = fopen(path, "wb"); fwrite(whole, 1, (size_t)(cut ? at : n), f); fclose(f);
    whole[at] ^= (uint8_t)(1 << (i & 7));
    const long k = number(GLOW_KEEP_LAST, &what);
    if (k != -1 || what != GLOW_KEEP_DAMAGED) bad++;
  }
  whole[n] = 0; f = fopen(path, "wb"); fwrite(whole, 1, (size_t)n + 1, f); fclose(f);
  number(GLOW_KEEP_LAST, &what); if (what != GLOW_KEEP_DAMAGED) bad++;
  OK(!bad && number(GLOW_KEEP_BEFORE, &w2) == 5, "cut short, a bit turned, a byte too many (3,001 ways): known as damaged, the one before it there (%d not)", bad);
  e = keep(7, 2); a = number(GLOW_KEEP_LAST, &what); b = number(GLOW_KEEP_BEFORE, &w2);
  OK(!e && a == 7 && b == 5, "a song kept over a damaged one: that one does not become the one before (%ld, %ld)", a, b);

  /* ---- a file that cannot be read now (a folder in its place: it opens and does not read, for root too) */
  unlink(path); mkdir(path, 0700);
  a = number(GLOW_KEEP_LAST, &what); e = keep(8, 1);
  OK(a == -1 && what == GLOW_KEEP_SHUT && e == EACCES && number(GLOW_KEEP_BEFORE, &w2) == 5 && size_of(file(".new")) == -1, "one that cannot be read now: said so, nothing is written over it, and the one before stays");
  rmdir(path); keep(8, 1);
  OK(!glow_keep_aside(path) && number(GLOW_KEEP_LAST, &what) == -1 && what == GLOW_KEEP_NONE && size_of(file(".other1")) == 32 + made(8), "a song that this engine does not take is put aside, whole");
  keep(9, 1);
  OK(!glow_keep_aside(path) && size_of(file(".other1")) == 32 + made(8) && size_of(file(".other2")) == 32 + made(9), "and a second one beside it, not over it");

  /* ---- no room */
  none(); keep(9, 1);
  struct rlimit had, room;
  getrlimit(RLIMIT_FSIZE, &had); room = had; signal(SIGXFSZ, SIG_IGN);
  bad = 0;
  for (int i = 0; i < 60; i++) {
    n = 32 + made(10); room.rlim_cur = (rlim_t)(i * n / 60); setrlimit(RLIMIT_FSIZE, &room);
    e = keep(10, 1); setrlimit(RLIMIT_FSIZE, &had);
    if (!e || number(GLOW_KEEP_LAST, &what) != 9 || size_of(file(".new")) != -1) bad++;
  }
  e = keep(10, 1);
  OK(!bad && !e && number(GLOW_KEEP_LAST, &what) == 10 && number(GLOW_KEEP_BEFORE, &w2) == 9, "no room after any number of bytes (60 ways): said so, the last song there, nothing left lying; and with room again it is kept");

  /* ---- ended at every step */
  bad = 0; int newest = 0;
  for (int at = 1; at <= 7; at++) for (int after = 0; after < 2; after++) {
    none(); keep(20, 1); keep(21, 1);
    if (after) keep(22, 1);
    const long last = 21 + after;
    fflush(stdout);
    const pid_t p = fork();
    if (!p) { end_at = at; keep(23, 1); _exit(1); }
    int st; waitpid(p, &st, 0);
    a = number(GLOW_KEEP_LAST, &what);
    if (WEXITSTATUS(st) != 0 || (a != last && a != 23)) { bad++; printf("     ended at step %d: %ld (%d)\n", at, a, what); }
    newest += a == 23;
    if (keep(24, 1) || number(GLOW_KEEP_LAST, &what) != 24 || number(GLOW_KEEP_BEFORE, &w2) != a) { bad++; printf("     after step %d: the next one\n", at); }
  }
  OK(!bad && newest == 4, "ended at each of the 7 steps of a write: the last song or the new one is there, whole, and the next one is kept (%d wrong)", bad);

  /* a write that ended when its song was whole, and then what PATH holds goes bad: the whole one counts */
  bad = 0;
  for (int at = 5; at <= 6; at++) {
    none(); keep(30, 1); keep(31, 1);
    fflush(stdout);
    const pid_t p = fork();
    if (!p) { end_at = at; keep(32, 1); _exit(1); }
    int st; waitpid(p, &st, 0); hurt();
    if (number(GLOW_KEEP_LAST, &what) != 32 || keep(33, 1) || number(GLOW_KEEP_LAST, &what) != 33 || number(GLOW_KEEP_BEFORE, &w2) != 32) bad++;
  }
  OK(!bad, "the file damaged after a write was cut off with its song whole: that song is the last, and then the one before");

  /* ---- killed at any moment */
  none();
  volatile uint32_t *told = (volatile uint32_t *)mmap(0, 4096, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);
  struct timespec t0, t; clock_gettime(CLOCK_MONOTONIC, &t0);
  uint32_t s = 1; long kills = 0, older = 0, notwhole = 0, kept = 0;
  do {
    fflush(stdout);
    const uint32_t from = told[0] + 1;
    const pid_t p = fork();
    if (!p) for (uint32_t k = from; ; k++) { told[1] = 1; if (keep(k, 1)) _exit(3); told[0] = k; }
    s = s * 1664525u + 1013904223u;
    /* (from its first write on, 4 to 32 ms at most: a machine that is slow, or pretended, gets to its later steps too) */
    struct timespec nap = { 0, 50000 };
    for (int i = 0; i < 20000 && !told[1]; i++) nanosleep(&nap, 0);
    nap.tv_nsec = (long)((s >> 8) % (4000000u << (s >> 30))); nanosleep(&nap, 0);
    kill(p, SIGKILL); int st; waitpid(p, &st, 0); kills++; told[1] = 0;
    a = number(GLOW_KEEP_LAST, &what);
    if (told[0] && a < 0) notwhole++; else if (a < (long)told[0]) older += told[0] > 0;
    if (a > (long)told[0]) told[0] = (uint32_t)a;
    kept = (long)told[0];
    clock_gettime(CLOCK_MONOTONIC, &t);
  } while ((double)(t.tv_sec - t0.tv_sec) + 1e-9 * (double)(t.tv_nsec - t0.tv_nsec) < secs);
  OK(kills > 20 && kept > 20 && !notwhole && !older, "killed %ld times while it kept %ld songs: every time a whole one was there, and never an older one than the last that was said to be kept (%ld, %ld)", kills, kept, notwhole, older);
  none(); free(whole);
  printf(fails ? "keeptest: %d FAILED\n" : "keeptest: all passed\n", fails);
  return fails != 0;
}
