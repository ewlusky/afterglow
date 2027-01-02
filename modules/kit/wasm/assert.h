/* assert.h, for the kit's page only (see math.h beside it): what is not so stops the page.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#undef assert
#ifdef NDEBUG
#define assert(x) ((void)0)
#else
#define assert(x) ((x) ? (void)0 : __builtin_trap())
#endif
#ifndef __cplusplus
#define static_assert _Static_assert
#endif
