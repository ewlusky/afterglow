/* What the Big Reverb tells its face: the numbers `render` writes to `view` while somebody looks. Only for a picture: nothing here
   touches the sound (kit/same.py holds it against the sound before), and it runs only while somebody looks.
   SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky).

   view 0..63, 64   the wave and the level of what comes out, as in every effect
        128..147    the reverb alone on the left, before Mix and Level, in 20 bands from low to high: how strong each is,
                    (dB + 72) / 72, so 0 is -72 dB or less and 1 is 0 dB
        148..167    the same on the right
        168         the level going in, the louder side: (dB + 60) / 60. It rises at once and falls half the way in a tenth of a second

   Band n (from 0) lies round 40 * 400^(n / 19) Hz: 40, 55, 75, 103, 141, 194, 265, 364, 498, 683, 936, 1283, 1759, 2410, 3303,
   4528, 6206, 8506, 11657 and 15977 Hz, each nearly half an octave wide: a steady tone in the middle of a band reads as loud as
   it is there, about 10 dB less in the bands beside it and next to nothing far away. A band rises in a hundredth of a second and
   falls in about a seventh, so a short tail is drawn a little longer than it is and a long one as it is. A band this rate cannot
   carry stays 0. "Alone" is what Mix at its most would let through: what is played is not in it, Duck is. */
#ifndef BR_SEEN_H
#define BR_SEEN_H

enum { BR_SEEN_LEFT = 128, BR_SEEN_RIGHT = 128 + BR_SEEN_BANDS, BR_SEEN_IN = 128 + 2 * BR_SEEN_BANDS };

/* one frame of the reverb alone, kept for br_look. A number that is broken or far too large is kept as silence, so that the
   bands' filters never have to carry it */
static void br_hear(br_state *st, int i)
{
    const float l = (float)st->seen_l, r = (float)st->seen_r;
    st->seen.wet[0][i] = l > -64.0f && l < 64.0f ? l : 0.0f;
    st->seen.wet[1][i] = r > -64.0f && r < 64.0f ? r : 0.0f;
}

static void br_look(br_state *st, const agm_io *io)
{
    br_seen *f = &st->seen;
    const int n = io->frames < AGM_BLOCK ? io->frames : AGM_BLOCK;
    const float up = 1.0f - expf(-(float)n / (0.010f * (float)st->sr)), down = 1.0f - expf(-(float)n / (0.150f * (float)st->sr));
    if (!f->made) {                    /* each band's filter: a band-pass that lets its middle through as it is, used twice over */
        for (int b = 0; b < BR_SEEN_BANDS; ++b) {
            const double hz = 40.0 * pow(400.0, (double)b / (BR_SEEN_BANDS - 1)), w = 6.283185307179586 * hz / st->sr;
            const double alpha = sin(w) / (2.0 * 2.2);
            if (hz > 0.45 * st->sr) { f->k[b][0] = f->k[b][1] = f->k[b][2] = 0.0; continue; }
            f->k[b][0] = alpha / (1.0 + alpha); f->k[b][1] = -2.0 * cos(w) / (1.0 + alpha); f->k[b][2] = (1.0 - alpha) / (1.0 + alpha);
        }
        f->made = 1;
    }
    if (!f->looked) { memset(f->z, 0, sizeof f->z); memset(f->power, 0, sizeof f->power); f->looked = 1; }
    for (int ch = 0; ch < 2; ++ch) for (int b = 0; b < BR_SEEN_BANDS; ++b) {
        const double b0 = f->k[b][0], a1 = f->k[b][1], a2 = f->k[b][2];
        double *z = f->z[ch][b], z1 = z[0], z2 = z[1], z3 = z[2], z4 = z[3], sum = 0.0;
        float p = f->power[ch][b], mean, v;
        const float *x = f->wet[ch];
        if (b0 == 0.0) { io->view[BR_SEEN_LEFT + ch * BR_SEEN_BANDS + b] = 0.0f; continue; }
        for (int i = 0; i < n; ++i) {
            const double y = b0 * x[i] + z1, u = b0 * y + z3;
            z1 = z2 - a1 * y;
            z2 = -b0 * x[i] - a2 * y;
            z3 = z4 - a1 * u;
            z4 = -b0 * y - a2 * u;
            sum += u * u;
        }
        z[0] = fabs(z1) < 1e-30 ? 0.0 : z1; z[1] = fabs(z2) < 1e-30 ? 0.0 : z2;
        z[2] = fabs(z3) < 1e-30 ? 0.0 : z3; z[3] = fabs(z4) < 1e-30 ? 0.0 : z4;
        mean = (float)(sum / n);
        p += (mean - p) * (mean > p ? up : down);
        f->power[ch][b] = p = p < 1e-20f ? 0.0f : p;
        v = (10.0f * log10f(p + 1e-12f) + 72.0f) / 72.0f;
        io->view[BR_SEEN_LEFT + ch * BR_SEEN_BANDS + b] = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
    }
    {
        float peak = 0.0f, v;
        for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < n; ++i) { const float a = fabsf(io->in[ch][i]); if (a > peak && a < 64.0f) peak = a; }
        f->in *= expf(-6.931f * (float)n / (float)st->sr);
        if (peak > f->in) f->in = peak;
        v = (20.0f * log10f(f->in + 1e-6f) + 60.0f) / 60.0f;
        io->view[BR_SEEN_IN] = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
    }
}
#endif
