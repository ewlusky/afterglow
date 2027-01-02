/* What the Phaser's face shows (art/, `look` in module.json): a film like that of a soap bubble, from 40 Hz on its left to 16 kHz on its
   right. It shines where the sound comes through, and the phaser's notches are the dark bands that sweep over it.
   SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

   view 0..63 and 64 are the wave and the level, as before.
        65..127  how brightly each of 63 strips shines: how much of a tone of that pitch comes out, a third of it in silence, all while it is loud
        128      how loud it is that comes in, 0 to 1, from -50 to -10 dB
   Only for a picture: nothing here touches the sound, and it runs only while somebody looks. */
#ifndef PH_FACE_H
#define PH_FACE_H

#define PH_STRIPS 63
typedef struct { double cosine[PH_STRIPS], sine[PH_STRIPS]; float shine[PH_STRIPS], loud; int made; } ph_face;

typedef struct { double re, im; } ph_c;
static ph_c ph_cmul(ph_c a, ph_c b) { return (ph_c){ a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re }; }
static ph_c ph_cdiv(ph_c a, ph_c b)
{
    const double n = b.re * b.re + b.im * b.im + 1e-18;
    return (ph_c){ (a.re * b.re + a.im * b.im) / n, (a.im * b.re - a.re * b.im) / n };
}
/* how loud a tone comes out on one side, with the stages where they stand now; z1 is a turn of one frame back */
static double ph_passes(const ph_state *st, int ch, ph_c z1)
{
    const double k = st->coefficient[ch].now, q = 1.0 - k, s = st->split.now, a = st->resonance.now * st->feedback_sign;
    /* one stage: h' = k (-x - x') + (1 - k) h', y = x + h' (primes: one frame back) */
    const ph_c one = { 1, 0 }, stage = ph_cdiv((ph_c){ q - z1.re, -z1.im }, (ph_c){ 1.0 - q * z1.re, -q * z1.im });
    const ph_c low = ph_cdiv((ph_c){ s, 0 }, (ph_c){ 1.0 - (1.0 - s) * z1.re, -(1.0 - s) * z1.im }), high = { 1.0 - low.re, -low.im };
    const ph_c band = ph_cmul(high, high);
    ph_c all = one, loop, wet;
    for (int i = 0; i < st->stage_count; ++i) all = ph_cmul(all, stage);
    loop = ph_cmul(all, z1);                     /* what comes round is one frame late */
    wet = ph_cmul(ph_cdiv((ph_c){ st->feedback_sign * all.re, st->feedback_sign * all.im }, (ph_c){ 1.0 - a * loop.re, -a * loop.im }), band);
    wet.re = 1.0 + st->dry_gain.now * band.re + st->wet_gain.now * wet.re;
    wet.im = st->dry_gain.now * band.im + st->wet_gain.now * wet.im;
    return sqrt(wet.re * wet.re + wet.im * wet.im);
}
static void ph_look(const ph_state *st, ph_face *f, const agm_io *io)
{
    const float fall = expf(-(float)io->frames / (0.25f * (float)st->sr)), walk = 1.0f - expf(-(float)io->frames / (0.020f * (float)st->sr));
    float peak = 0.0f, v;
    if (!f->made) {
        f->made = 1;
        for (int n = 0; n < PH_STRIPS; ++n) {
            const double w = PH_TWO_PI * fmin(0.49, 40.0 * pow(400.0, (n + 0.5) / PH_STRIPS) / st->sr);
            f->cosine[n] = cos(w);
            f->sine[n] = sin(w);
        }
    }
    for (int i = 0; i < io->frames; ++i) {
        const float a = fabsf(io->in[0][i]), b = fabsf(io->in[1][i]);
        if (a > peak && a < 16.0f) peak = a;
        if (b > peak && b < 16.0f) peak = b;
    }
    v = (20.0f * log10f(peak + 1e-6f) + 50.0f) / 40.0f;
    v = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
    f->loud = v > f->loud ? v : v + (f->loud - v) * fall;
    io->view[128] = f->loud;
    for (int n = 0; n < PH_STRIPS; ++n) {
        const ph_c z1 = { f->cosine[n], -f->sine[n] };
        const double out = sqrt(ph_passes(st, 0, z1) * ph_passes(st, 1, z1));     /* (a notch on one side is seen too) */
        const float to = (float)(0.72 * pow(fmin(1.2, out), 2.0)) * (0.32f + 0.68f * f->loud);
        f->shine[n] += walk * ((to > 1.0f ? 1.0f : to) - f->shine[n]);
        io->view[65 + n] = f->shine[n];
    }
}
#endif
