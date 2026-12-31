/* What Simple Dist's face shows (art/, `look` in module.json): lava under a cooled crust. Nine fields side by side, from the lowest tones to
   the highest, and in each the cracks glow open as far as what comes out is loud there. So one sees new overtones burn their way to the right.
   SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

   view 0..63 and 64 are the wave and the level, as before.
        65..127  nine fields with seven glows each, from the first red thread to open lava: how far each has come up
   Only for a picture: nothing here touches the sound, and it runs only while somebody looks. */
#ifndef SD_FACE_H
#define SD_FACE_H

#define SD_FIELDS 9
#define SD_GLOWS 7
typedef struct { float k[SD_FIELDS], low[SD_FIELDS], band[SD_FIELDS], low2[SD_FIELDS], band2[SD_FIELDS], heat[SD_FIELDS]; int made; } sd_face;

static void sd_look(const sd_state *st, sd_face *f, const agm_io *io)
{
    const float fall = expf(-(float)io->frames / (0.30f * (float)st->sr)), rise = 1.0f - expf(-(float)io->frames / (0.015f * (float)st->sr)), damp = 0.9f;
    if (!f->made) {
        f->made = 1;
        for (int b = 0; b < SD_FIELDS; ++b) f->k[b] = (float)(2.0 * sin(3.14159265358979 * fmin(60.0 * pow(200.0, (b + 0.5) / SD_FIELDS) / st->sr, 0.16)));
    }
    for (int b = 0; b < SD_FIELDS; ++b) {
        float low = f->low[b], band = f->band[b], low2 = f->low2[b], band2 = f->band2[b], sum = 0.0f, v;     /* (twice the same band: a loud bass does not leak upwards) */
        for (int i = 0; i < io->frames; ++i) {
            low += f->k[b] * band;
            band += f->k[b] * (0.5f * (io->out[0][i] + io->out[1][i]) - low - damp * band);
            low2 += f->k[b] * band2;
            band2 += f->k[b] * (damp * band - low2 - damp * band2);
            sum += band2 * band2;
        }
        f->low[b] = fabsf(low) < 1e-15f ? 0.0f : low;
        f->band[b] = fabsf(band) < 1e-15f ? 0.0f : band;
        f->low2[b] = fabsf(low2) < 1e-15f ? 0.0f : low2;
        f->band2[b] = fabsf(band2) < 1e-15f ? 0.0f : band2;
        v = (10.0f * log10f(sum * damp * damp / (float)io->frames + 1e-12f) + 1.6f * (float)b + 50.0f) / 44.0f * (0.66f + 0.60f * st->rows_s[SD_DRIVE] / 80.0f);     /* the harder it is driven, the hotter */
        v = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
        f->heat[b] += (v > f->heat[b] ? rise : 1.0f - fall) * (v - f->heat[b]);
        for (int g = 0; g < SD_GLOWS; ++g) {
            const float up = f->heat[b] * (SD_GLOWS + 0.5f) - (float)g;
            io->view[65 + SD_GLOWS * b + g] = up < 0.0f ? 0.0f : up > 1.0f ? 1.0f : up;
        }
    }
}
#endif
