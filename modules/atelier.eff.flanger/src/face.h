/* What the Flanger's face shows (src/drawn.h): the delay of each ear, which bends the streaks of light, and the deep part of the sound that
   the sweep leaves alone, which runs along the strings below the line.
   SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

   view 0..63 and 64 are the wave and the level, as before.
        109       how loud it is that comes in, 0 to 1, from -50 to -10 dB
        110, 111  the delay of the left and the right ear, 112 how long the dry waits: milliseconds, each divided by 24
        113       how loud the part below Dry below is, 0 to 1, from -50 to -10 dB
   Only for a picture: nothing here touches the sound, and it runs only while somebody looks. */
#ifndef FL_FACE_H
#define FL_FACE_H

typedef struct { float loud, deep, low[2]; } fl_face;

static float fl_seen(float was, float peak, float fall)
{
    float v = (20.0f * log10f(peak + 1e-6f) + 50.0f) / 40.0f;
    v = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
    return v > was ? v : v + (was - v) * fall;
}

static void fl_look(const fl_state *st, fl_face *f, const agm_io *io)
{
    const float fall = expf(-(float)io->frames / (0.25f * (float)st->sr)), split = (float)st->split;
    float peak = 0.0f, deep = 0.0f;
    for (int i = 0; i < io->frames; ++i)
        for (int ch = 0; ch < 2; ++ch) {
            const float x = io->in[ch][i], a = fabsf(x);
            if (!(a < 16.0f)) continue;
            if (a > peak) peak = a;
            f->low[ch] += split * (x - f->low[ch]);
            if (fabsf(f->low[ch]) > deep) deep = fabsf(f->low[ch]);
        }
    io->view[109] = f->loud = fl_seen(f->loud, peak, fall);
    io->view[113] = f->deep = fl_seen(f->deep, deep, fall);
    io->view[112] = (float)(st->dry_delay / st->sr * 1000.0 / 24.0);
    for (int ch = 0; ch < 2; ++ch) io->view[110 + ch] = (float)((st->delay[ch] + 2.0) / st->sr * 1000.0 / 24.0);
}
#endif
