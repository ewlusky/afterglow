/* GlowCore – MADE by tools/gen.sh: do not edit. Copy 8 of the engine: what each of its files starts with. */
#define GLOW_COPY 8
#include "../glow_copy.h"
/* everything this copy may change, in two places of its own (glow_engine.h) */
#ifdef __APPLE__
#pragma clang section bss = "__DATA,__glow8_bss" data = "__DATA,__glow8_data"
#else
#pragma clang section bss = "glow8_bss" data = "glow8_data"
#endif
