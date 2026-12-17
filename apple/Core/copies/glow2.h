/* GlowCore – MADE by tools/gen.sh: do not edit. Copy 2 of the engine: what each of its files starts with. */
#define GLOW_COPY 2
#include "../glow_copy.h"
/* everything this copy may change, in two places of its own (glow_engine.h) */
#ifdef __APPLE__
#pragma clang section bss = "__DATA,__glow2_bss" data = "__DATA,__glow2_data"
#else
#pragma clang section bss = "glow2_bss" data = "glow2_data"
#endif
