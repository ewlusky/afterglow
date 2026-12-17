/* GlowCore – MADE by tools/gen.sh: do not edit. Copy 3 of the engine: what each of its files starts with. */
#define GLOW_COPY 3
#include "../glow_copy.h"
/* everything this copy may change, in two places of its own (glow_engine.h) */
#ifdef __APPLE__
#pragma clang section bss = "__DATA,__glow3_bss" data = "__DATA,__glow3_data"
#else
#pragma clang section bss = "glow3_bss" data = "glow3_data"
#endif
