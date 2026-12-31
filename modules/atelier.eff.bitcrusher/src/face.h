/* What the Bitcrusher's face shows (art/, `look` in module.json): a cat on a roof at night. Reduce makes the picture out of bigger and bigger
   blocks and Crush out of fewer and fewer colours, as they do with the sound. The windows of the town light up with what comes out.
   SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

   view 0..63 and 64 are the wave and the level, as before.
        65..88   the night, six sizes of blocks by four depths of colour (sizes run slower): their shares add up to 1
        89..97   nine parts of the town, the lowest tones on the left
   Only for a picture: nothing here touches the sound, and it runs only while somebody looks. */
#ifndef BC_FACE_H
#define BC_FACE_H

#define BC_SIZES 6
#define BC_DEPTHS 4
#define BC_TOWN 9
typedef struct { float k[BC_TOWN], low[BC_TOWN], band[BC_TOWN], low2[BC_TOWN], band2[BC_TOWN], lit[BC_TOWN]; int made; } bc_face;

static void bc_look(const bc_state *st, bc_face *f, const agm_io *io)
{
    const float fall = expf(-(float)io->frames / (0.22f * (float)st->sr)), damp = 0.9f;
    /* Mix takes the picture back to the clear one as it does the sound */
    const float size = st->rows_s[BC_REDUCE] * sqrtf(st->rows_s[BC_MIX]) * (BC_SIZES - 1), depth = st->rows_s[BC_CRUSH] * sqrtf(st->rows_s[BC_MIX]) * (BC_DEPTHS - 1);
    if (!f->made) {
        f->made = 1;
        for (int b = 0; b < BC_TOWN; ++b) f->k[b] = (float)(2.0 * sin(3.14159265358979 * fmin(60.0 * pow(200.0, (b + 0.5) / BC_TOWN) / st->sr, 0.16)));
    }
    for (int s = 0; s < BC_SIZES; ++s) for (int d = 0; d < BC_DEPTHS; ++d)
        io->view[65 + BC_DEPTHS * s + d] = fmaxf(0.0f, 1.0f - fabsf(size - (float)s)) * fmaxf(0.0f, 1.0f - fabsf(depth - (float)d));
    for (int b = 0; b < BC_TOWN; ++b) {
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
        v = (10.0f * log10f(sum * damp * damp / (float)io->frames + 1e-12f) + 1.6f * (float)b + 50.0f) / 34.0f;
        v = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
        f->lit[b] = v > f->lit[b] ? v : v + (f->lit[b] - v) * fall;
        io->view[89 + b] = f->lit[b];
    }
}
#endif
