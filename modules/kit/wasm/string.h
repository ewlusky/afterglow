/* string.h, for the kit's page only (see math.h beside it). page.c has them.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#ifndef KIT_WASM_STRING_H
#define KIT_WASM_STRING_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
void *memcpy(void *, const void *, size_t); void *memmove(void *, const void *, size_t); void *memset(void *, int, size_t);
int memcmp(const void *, const void *, size_t); size_t strlen(const char *); int strcmp(const char *, const char *);
int strncmp(const char *, const char *, size_t); char *strchr(const char *, int); char *strncpy(char *, const char *, size_t);
#ifdef __cplusplus
}
#endif
#endif
