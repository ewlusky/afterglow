/* GlowCore – a song kept in a file (include/glow_keep.h says what this is).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * A file: 32 bytes, "GLOWSONG", then little-endian 32-bit words: the version (1), the song's bytes, their CRC-32, its
 * loops, 0, the CRC-32 of these 28 bytes; then the song, and nothing after it. */
#define _POSIX_C_SOURCE 200809L
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#include "glow_keep.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef GLOW_KEEP_STEP
#define GLOW_KEEP_STEP(what) ((void)0)          /* (test/keeptest.c ends the program here, at each step in turn) */
#endif
#define HEAD 32
#define MOST (16 << 20)                         /* (a song is 145 KB at most: a file far over that is none) */
#define NAME 1024

static uint32_t crc32(const uint8_t *p, size_t n)
{
  uint32_t c = 0xFFFFFFFFu;
  static const uint32_t T[16] = { 0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
                                  0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C };
  while (n--) { c ^= *p++; c = T[c & 15] ^ c >> 4; c = T[c & 15] ^ c >> 4; }
  return ~c;
}
static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static uint32_t get32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static int named(char *out, const char *path, const char *end) { return snprintf(out, NAME, "%s%s", path, end) < NAME; }

/* a file read and judged -> GLOW_KEEP_*; *song (when it is asked for) and *n as glow_keep_read; *loops as it says */
static int judged(const char *name, uint8_t **song, int *n, int *loops)
{
  uint8_t head[HEAD], *p = 0;
  int fd, what = GLOW_KEEP_DAMAGED;
  size_t size = HEAD, at = 0;
  do fd = open(name, O_RDONLY | O_CLOEXEC); while (fd < 0 && errno == EINTR);
  if (fd < 0) return errno == ENOENT ? GLOW_KEEP_NONE : GLOW_KEEP_SHUT;
  for (;;) {                                          /* its head, its song, and a byte more, which must not be there */
    uint8_t more, *to = at < HEAD ? head + at : at < size ? p + (at - HEAD) : &more;
    const ssize_t got = read(fd, to, at < HEAD ? HEAD - at : at < size ? size - at : 1);
    if (got < 0) { if (errno == EINTR) continue; what = GLOW_KEEP_SHUT; break; }
    if (got == 0) { if (p && at == size && crc32(p, size - HEAD) == get32(head + 16)) what = GLOW_KEEP_WHOLE; break; }
    if (at >= size) break;
    at += (size_t)got;
    if (at == HEAD && !p) {
      const uint32_t len = get32(head + 12);
      if (memcmp(head, "GLOWSONG", 8) || get32(head + 28) != crc32(head, 28) || get32(head + 8) != 1 || len > MOST) break;
      if (!(p = (uint8_t *)malloc(len ? len : 1))) { what = GLOW_KEEP_SHUT; break; }
      size += len;
    }
  }
  close(fd);
  if (what == GLOW_KEEP_WHOLE) {
    if (loops) *loops = (int)get32(head + 20);
    if (song) { *song = p; *n = (int)(size - HEAD); return what; }
  }
  free(p);
  return what;
}

int glow_keep_read(const char *path, int which, uint8_t **song, int *n)
{
  char name[NAME];
  *song = 0; *n = 0;
  if (!named(name, path, which == GLOW_KEEP_BEFORE ? ".before" : "")) return GLOW_KEEP_NONE;
  const int what = judged(name, song, n, 0);
  /* (a program that ended before the last rename of glow_keep_write: the song is whole, under its first name, and newer
     than whatever PATH held) */
  if ((what != GLOW_KEEP_NONE && what != GLOW_KEEP_DAMAGED) || which == GLOW_KEEP_BEFORE || !named(name, path, ".new")) return what;
  return judged(name, song, n, 0) == GLOW_KEEP_WHOLE ? GLOW_KEEP_WHOLE : what;
}

static int all_of_it(int fd, const uint8_t *p, size_t n)   /* 0, or an errno */
{
  while (n) {
    const ssize_t k = write(fd, p, n);
    if (k < 0) { if (errno == EINTR) continue; return errno; }
    if (k == 0) return ENOSPC;
    p += k; n -= (size_t)k;
  }
  return 0;
}
/* What was written is on the storage before anything that comes after it: on Apple's systems a barrier is what that takes,
   and what Apple asks an app to use (a full flush makes the whole device wait); elsewhere, or where a file system has
   none, fsync. */
static int settled(int fd)
{
#ifdef F_BARRIERFSYNC
  if (fcntl(fd, F_BARRIERFSYNC) == 0) return 0;
#endif
  while (fsync(fd)) if (errno != EINTR) return errno;
  return 0;
}
static void folder_settled(const char *path)          /* the names too, where a folder can be asked (else they follow soon) */
{
  char dir[NAME];
  if (!named(dir, path, "")) return;
  char *cut = strrchr(dir, '/');
  if (cut) cut[cut == dir] = 0; else { dir[0] = '.'; dir[1] = 0; }
  const int fd = open(dir, O_RDONLY | O_CLOEXEC);
  if (fd < 0) return;
  (void)settled(fd);
  close(fd);
}

int glow_keep_write(const char *path, const uint8_t *song, int n, int loops)
{
  char fresh[NAME], before[NAME];
  uint8_t head[HEAD] = { 'G', 'L', 'O', 'W', 'S', 'O', 'N', 'G' };
  int fd, e, had = 0, moved = 0;
  if (n < 0 || n > MOST) return EINVAL;
  if (!named(fresh, path, ".new") || !named(before, path, ".before")) return ENAMETOOLONG;
  int was = judged(path, 0, 0, &had);
  if ((was == GLOW_KEEP_NONE || was == GLOW_KEEP_DAMAGED) && judged(fresh, 0, 0, &had) == GLOW_KEEP_WHOLE && !rename(fresh, path)) was = GLOW_KEEP_WHOLE;   /* (as
                                                         glow_keep_read: it is the last one kept) */
  if (was == GLOW_KEEP_SHUT) return EACCES;
  put32(head + 8, 1); put32(head + 12, (uint32_t)n); put32(head + 16, crc32(song, (size_t)n)); put32(head + 20, (uint32_t)loops);
  put32(head + 28, crc32(head, 28));
  do fd = open(fresh, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600); while (fd < 0 && errno == EINTR);
  if (fd < 0) return errno;
  GLOW_KEEP_STEP(1);
  e = all_of_it(fd, head, HEAD);
  GLOW_KEEP_STEP(2);
  if (!e) e = all_of_it(fd, song, (size_t)n / 2);
  GLOW_KEEP_STEP(3);
  if (!e) e = all_of_it(fd, song + n / 2, (size_t)(n - n / 2));
  GLOW_KEEP_STEP(4);
  if (!e) e = settled(fd);
  if (close(fd) && !e) e = errno;                     /* (a disk that turns out to be full may say so only now) */
  GLOW_KEEP_STEP(5);
  if (!e && was == GLOW_KEEP_WHOLE && had > 0) { if (rename(path, before)) e = errno; else moved = 1; }
  GLOW_KEEP_STEP(6);                                  /* (here PATH is not there: PATH.before is the song) */
  if (!e && rename(fresh, path)) { e = errno; if (moved) (void)rename(before, path); }
  GLOW_KEEP_STEP(7);
  if (e) { unlink(fresh); return e; }
  folder_settled(path);
  return 0;
}

int glow_keep_aside(const char *path)
{
  char other[NAME], end[] = ".other1";
  for (; end[6] <= '9'; end[6]++) {                   /* (what was put aside before stays too) */
    if (!named(other, path, end)) return ENAMETOOLONG;
    if (access(other, F_OK) && errno == ENOENT) return rename(path, other) ? errno : 0;
  }
  return EEXIST;
}
