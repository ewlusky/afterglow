/* What the EQ's face shows (art/, `look` in module.json): an organ of glass, 32 pipes from low to high. Each stands as tall as the EQ lifts that
   pitch, and light rises in it as loud as that pitch comes out.
   SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

   view 0..63 are the curve, as before.
        64..95   the light in the 32 pipes, 0 to 1 of the height of the tallest one there can be
        96..127  how far each pipe has sunk: 0 where the curve is at its top (number 2k is 1), 1 at its bottom
   Only for a picture: nothing here touches the sound, and it runs only while somebody looks. */
#ifndef EQ_FACE_H
#define EQ_FACE_H

static void eq_look(eq_state *st, const agm_io *io)
{
    eq_face *f = &st->face;
    const float fall = expf(-(float)io->frames / (0.16f * (float)st->sr)), damp = 0.30f;
    if (!f->made) {
        f->made = 1;
        for (int b = 0; b < EQ_PIPES; ++b) f->k[b] = (float)(2.0 * sin(3.14159265358979 * fmin(20.0 * pow(750.0, 2.0 * b / 63.0) / st->sr, 0.16)));
    }
    for (int b = 0; b < EQ_PIPES; ++b) {
        float low = f->low[b], band = f->band[b], low2 = f->low2[b], band2 = f->band2[b], sum = 0.0f, v;
        for (int i = 0; i < io->frames; ++i) {
            float x = 0.5f * (io->out[0][i] + io->out[1][i]);
            if (!(fabsf(x) < 16.0f)) x = 0.0f;
            low += f->k[b] * band;
            band += f->k[b] * (damp * x - low - damp * band);
            low2 += f->k[b] * band2;
            band2 += f->k[b] * (damp * band - low2 - damp * band2);
            sum += band2 * band2;
        }
        f->low[b] = fabsf(low) < 1e-15f ? 0.0f : low;
        f->band[b] = fabsf(band) < 1e-15f ? 0.0f : band;
        f->low2[b] = fabsf(low2) < 1e-15f ? 0.0f : low2;
        f->band2[b] = fabsf(band2) < 1e-15f ? 0.0f : band2;
        /* (music has less in its high bands: they are helped by 3 dB for each two octaves) */
        v = (10.0f * log10f(sum / (float)io->frames + 1e-12f) + 0.45f * (float)b + 58.0f) / 46.0f;
        v = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
        f->lit[b] = v > f->lit[b] ? v : v + (f->lit[b] - v) * fall;
        /* a pipe is 56 high at the bottom of the curve and 346 at its top */
        io->view[64 + b] = f->lit[b] * (44.0f + 290.0f * st->curve[2 * b]) / 346.0f;
        io->view[96 + b] = 1.0f - st->curve[2 * b];
    }
}
#endif
