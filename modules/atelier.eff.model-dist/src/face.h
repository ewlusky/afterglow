/* What Drive Lab's face shows (art/, `look` in module.json): two neon signs. The left one is bent into the curve that the drive works with
   now, what goes in from left to right and what comes out from below to above; the right one is the wave that comes out.
   SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

   view 0..63 and 64 are the wave and the level, as before.
        65..127  the curve, 0 (all the way down) to 1, for a sound from -1 to 1 before Push; it bends over when Kind changes
   Only for a picture: nothing here touches the sound, and it runs only while somebody looks. */
#ifndef MD_FACE_H
#define MD_FACE_H

#define MD_POINTS 63
typedef struct { float y[MD_POINTS]; int made; } md_face;

static void md_look(const md_state *st, md_face *f, const agm_io *io)
{
    const float walk = 1.0f - expf(-(float)io->frames / (0.045f * (float)st->sr));
    float to[MD_POINTS], most = 1e-6f;
    for (int n = 0; n < MD_POINTS; ++n) {
        float x = (float)(2 * n - (MD_POINTS - 1)) / (float)(MD_POINTS - 1);
        if (st->kind == 24) {        /* Rate Step holds in time, not in height: steps as wide as it holds */
            const float open = 1.0f - st->drive, wide = 0.04f + 0.30f * (1.0f - (0.01f + 0.99f * open * open * open));
            x = floorf(x / wide + 0.5f) * wide;
        }
        x *= 0.5f * st->input_gain;
        to[n] = st->kind == 6 ? md_tube_sample(st, x * (st->drive * 1.6902757883f + 0.46415886283f)) : md_shape(st, st->kind, x, st->drive);
        if (st->kind == 6) to[n] -= md_tube_sample(st, 0.0f);
        if (!(fabsf(to[n]) < 1e6f)) to[n] = 0.0f;
    }
    if (st->kind == 6 && to[MD_POINTS - 1] < to[0]) for (int n = 0; n < MD_POINTS; ++n) to[n] = -to[n];
    for (int n = 0; n < MD_POINTS; ++n) if (fabsf(to[n]) > most) most = fabsf(to[n]);
    for (int n = 0; n < MD_POINTS; ++n) {
        const float y = 0.5f + 0.46f * to[n] / most;
        f->y[n] = f->made ? f->y[n] + walk * (y - f->y[n]) : y;
        io->view[65 + n] = f->y[n];
    }
    f->made = 1;
}
#endif
