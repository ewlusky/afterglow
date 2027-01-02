/* What the Compressor's face shows (art/, `look` in module.json): a press with a lump of glowing jelly in it. The ram comes down as far as the
   compressor holds the sound down now, by the scale at its side, and the jelly shines with what comes out.
   SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

   view 0..63 and 64 are the wave and the level, 65 the reduction (whole at 24 dB), as before.
        66       the ram: 1 at the top, 0 at 24 dB
        67..75   the jelly, from round to flat: how solid each shape stands over the one before
        76..84   its light in each shape
   Only for a picture: nothing here touches the sound, and it runs only while somebody looks. */
#ifndef CP_FACE_H
#define CP_FACE_H

#define CP_SHAPES 9

static void cp_look(cp_state *st, const agm_io *io)
{
    const float t = (float)io->frames / (float)st->rate;
    float peak = 0.0f, at, v;
    for (int c = 0; c < 2; ++c) for (int i = 0; i < io->frames; ++i) { const float a = fabsf(io->out[c][i]); if (a > peak && a < 16.0f) peak = a; }
    v = (20.0f * log10f(peak + 1e-7f) + 42.0f) / 40.0f;
    v = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
    st->face_lit = v > st->face_lit ? v : v + (st->face_lit - v) * expf(-t / 0.14f);
    /* the picture is drawn 30 times a second: the ram takes 12 ms, so that it glides */
    st->face_down += (io->view[65] - st->face_down) * (1.0f - expf(-t / 0.012f));
    io->view[66] = 1.0f - st->face_down;
    at = st->face_down * (CP_SHAPES - 1);
    for (int k = 0; k < CP_SHAPES; ++k) {
        const float share = fmaxf(0.0f, 1.0f - fabsf(at - (float)k));
        io->view[67 + k] = (float)k >= at && share > 0.0f ? share : share > 0.0f ? 1.0f : 0.0f;
        io->view[76 + k] = share * st->face_lit;
    }
}
#endif
