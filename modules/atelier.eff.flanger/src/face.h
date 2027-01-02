/* What the Flanger's face shows (art/, `look` in module.json): a lens with rings of colour in it, as thin air between two glasses has.
   From the middle outwards the pitch goes from 0 to 2 kHz, and a ring is dark where the flanger lets nothing through, so the rings
   crowd together as its delay grows and run outwards as it shrinks.
   SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

   view 0..63 and 64 are the wave and the level, as before.
        65..108  how brightly each of 44 rings shines, from the middle outwards: a third of it in silence, all while the sound is loud
        109      how loud it is that comes in, 0 to 1, from -50 to -10 dB
   Only for a picture: nothing here touches the sound, and it runs only while somebody looks. */
#ifndef FL_FACE_H
#define FL_FACE_H

#define FL_RINGS 44
typedef struct { float shine[FL_RINGS], loud; } fl_face;

static void fl_look(const fl_state *st, fl_face *f, const agm_io *io)
{
    const float fall = expf(-(float)io->frames / (0.25f * (float)st->sr)), walk = 1.0f - expf(-(float)io->frames / (0.020f * (float)st->sr));
    float peak = 0.0f, v;
    for (int i = 0; i < io->frames; ++i) {
        const float a = fabsf(io->in[0][i]), b = fabsf(io->in[1][i]);
        if (a > peak && a < 16.0f) peak = a;
        if (b > peak && b < 16.0f) peak = b;
    }
    v = (20.0f * log10f(peak + 1e-6f) + 50.0f) / 40.0f;
    v = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
    f->loud = v > f->loud ? v : v + (f->loud - v) * fall;
    io->view[109] = f->loud;
    for (int n = 0; n < FL_RINGS; ++n) {
        const double w = 2.0 * FL_PI * 2000.0 * (n + 0.5) / FL_RINGS / st->sr;
        double sum = 0.0;
        float to;
        for (int ch = 0; ch < 2; ++ch) {
            /* the sound once round the line: s g z / (1 - s f z), z the delay's turn; and the dry, that may wait for it */
            const double a = -w * (st->delay[ch] + 2.0), zr = st->sign * cos(a), zi = st->sign * sin(a);
            const double br = 1.0 - st->feedback * zr, bi = -st->feedback * zi, m = st->input_gain / (br * br + bi * bi + 1e-9);
            const double wr = m * (zr * br + zi * bi), wi = m * (zi * br - zr * bi), d = -w * st->dry_delay;
            const double re = st->dry_gain * cos(d) + st->wet_gain * wr, im = st->dry_gain * sin(d) + st->wet_gain * wi;
            sum += 0.5 * sqrt(re * re + im * im);
        }
        to = (float)(0.55 * pow(fmin(1.6, sum), 1.6)) * (0.32f + 0.68f * f->loud);
        f->shine[n] += walk * ((to > 1.0f ? 1.0f : to) - f->shine[n]);
        io->view[65 + n] = f->shine[n];
    }
}
#endif
