#include "glow_layout.h"
#include <stdio.h>
/* each layout with a sound's colours and a finger or two down: its rectangles as the pad's 25 words */
int main(void)
{
  static const struct { uint32_t a, b; int home; } SND[7] = { {0xFFB040,0xFF3AA0,48}, {0xFFD23C,0xFF8A1E,60}, {0x4AA8FF,0xB08CFF,36}, {0xFF2E93,0xFFE03C,60}, {0x9B7BFF,0x3FE0C8,48}, {0x38E08A,0x8A4DFF,48}, {0xFF5A36,0x3CA0FF,36} };
  static const uint32_t KIT[16] = { 0xFF3B30,0xFF6A3D,0xFF9F0A,0xFFC233, 0xFFE14A,0xB6E03A,0x30D158,0x2EC4A0, 0x64D2FF,0x3FA0FF,0x2F6BFF,0x5B5BE6, 0x8E5AF2,0xBF5AF2,0xFF5AC8,0xFF375F };
  for (int i = 0; i < 7; i++) {
    glow_lay l; glow_lay_event e[48]; glow_lay_rect r[25]; glow_lay_key k = { .home = SND[i].home, .scale = 0xAB5, .col = { SND[i].a, SND[i].b } };
    if (i == 6) k.drums = KIT;
    glow_lay_init(&l); glow_lay_set(&l, &GLOW_MADE[i], &k);
    if (i == 0) glow_lay_show(&l, 0, 0.6f); if (i == 5) { glow_lay_show(&l, 0, 0.7f); glow_lay_show(&l, 1, 0.8f); } if (i == 2) glow_lay_show(&l, 0, 0.8f);
    const int n = glow_lay_draw(&l, r, 25);
    printf("%s %d", GLOW_MADE[i].name, n);
    for (int j = 0; j < 25; j++) { uint32_t w = 0; if (j < n) { const uint32_t c = r[j].rgb; w = r[j].x | r[j].y << 4 | (r[j].w - 1u) << 8 | (r[j].h - 1u) << 12 | (c >> 19 & 31) << 27 | (c >> 10 & 63) << 21 | (c >> 3 & 31) << 16; } printf(" %08X", w); }
    uint32_t p[225] = { 0 }; for (int j = 0; j < n; j++) for (int y = 0; y < r[j].h; y++) for (int x = 0; x < r[j].w; x++) p[(r[j].y + y) * 15 + r[j].x + x] = r[j].rgb;
    printf(" |"); for (int j = 0; j < 225; j++) printf(" %06X", p[j]); printf("\n");
  }
}
