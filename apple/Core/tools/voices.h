/* GlowCore's tools – what every file of voices.exe is built with before its first line (voices.sh win: -include).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 * Windows' C library has no aligned_alloc, and what its _aligned_malloc gives must not meet free. GlowCore asks for an
 * engine's memory with aligned_alloc and frees it with free: so here every piece of memory of the program is an
 * aligned one, asked for and given back the same way. */
#ifndef VOICES_H
#define VOICES_H
#ifdef _WIN32
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
static inline void *voices_calloc(size_t n, size_t each)
{
  size_t all = n * each;
  void *p = n && each > (size_t)-1 / n ? 0 : _aligned_malloc(all ? all : 1, 64);
  if (p) memset(p, 0, all);
  return p;
}
#define malloc(n) _aligned_malloc((n) ? (n) : 1, 64)
#define calloc(n, each) voices_calloc(n, each)
#define realloc(p, n) _aligned_realloc(p, (n) ? (n) : 1, 64)
#define free(p) _aligned_free(p)
#define aligned_alloc(a, n) _aligned_malloc(n, a)
#endif
#endif
