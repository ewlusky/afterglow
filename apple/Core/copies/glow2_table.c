/* GlowCore – MADE by tools/gen.sh: do not edit. Copy 2 of the engine: the table of its functions. */
#include "../glow_engine.h"
#define GLOW_COPY 2
#include "../glow_rename.h"
#ifdef __APPLE__
extern unsigned char glow_bss_a __asm("section$start$__DATA$__glow2_bss"), glow_bss_z __asm("section$end$__DATA$__glow2_bss");
extern unsigned char glow_data_a __asm("section$start$__DATA$__glow2_data"), glow_data_z __asm("section$end$__DATA$__glow2_data");
#define GLOW_BSS_A &glow_bss_a
#define GLOW_BSS_Z &glow_bss_z
#define GLOW_DATA_A &glow_data_a
#define GLOW_DATA_Z &glow_data_z
#else
extern unsigned char __start_glow2_bss[], __stop_glow2_bss[], __start_glow2_data[], __stop_glow2_data[];
#define GLOW_BSS_A __start_glow2_bss
#define GLOW_BSS_Z __stop_glow2_bss
#define GLOW_DATA_A __start_glow2_data
#define GLOW_DATA_Z __stop_glow2_data
#endif
#include "../glow_table.inc"
