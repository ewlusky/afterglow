/* What the Filter's face shows (art/, `look` in module.json): 31 lamps behind 31 shutters, from 20 Hz to 15 kHz in even steps.
   SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

   view 0..63 and 64 are the wave and the level, as before.
        65..95   how far each shutter stands open: 0 shut, 0.8 the sound passes as it came, 1 it is made much louder there
        96..126  how brightly each lamp burns: how much of the sound that comes in lies in its band
   Only for a picture: nothing here touches the sound, and it runs only while somebody looks. */
#ifndef FL_FACE_H
#define FL_FACE_H

#define FL_BANDS 31
typedef struct { float k[FL_BANDS], d, low[FL_BANDS], band[FL_BANDS], lit[FL_BANDS], open[FL_BANDS]; double hz[FL_BANDS]; int made; } fl_face;

typedef struct { double re, im; } fl_c;
static fl_c fl_cmul(fl_c a, fl_c b) { return (fl_c){ a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re }; }
static fl_c fl_cadd(fl_c a, fl_c b) { return (fl_c){ a.re + b.re, a.im + b.im }; }
static fl_c fl_cby(fl_c a, double k) { return (fl_c){ a.re * k, a.im * k }; }
static fl_c fl_cdiv(fl_c a, fl_c b)
{
    const double n = b.re * b.re + b.im * b.im + 1e-18;
    return (fl_c){ (a.re * b.re + a.im * b.im) / n, (a.im * b.re - a.re * b.im) / n };
}
static fl_c fl_at(const fl_bq *f, fl_c z1)
{
    const fl_c one = { 1, 0 }, z2 = fl_cmul(z1, z1);
    return fl_cdiv(fl_cadd(fl_cby(one, f->b0), fl_cadd(fl_cby(z1, f->b1), fl_cby(z2, f->b2))), fl_cadd(one, fl_cadd(fl_cby(z1, f->a1), fl_cby(z2, f->a2))));
}
/* what one core does to a tone of this pitch, as it stands now */
static fl_c fl_passes(const fl_state *st, double hz)
{
    const double w = 2.0 * FL_PI * hz / st->sr;
    const fl_c one = { 1, 0 }, z1 = { cos(w), -sin(w) };
    fl_c h = one;
    switch (st->type) {
    case 0: case 1: case 4: case 5: {
        const double p = st->ladder_pole, g = 1.0 - p, r = 4.0 * st->ladder_reso;
        const fl_c s = fl_cdiv(fl_cadd(fl_cby(one, g / 1.3), fl_cby(z1, 0.3 * g / 1.3)), fl_cadd(one, fl_cby(z1, -p)));
        fl_c all[5], sum = { 0, 0 };
        all[0] = one;
        for (int i = 1; i < 5; ++i) all[i] = fl_cmul(all[i - 1], s);
        for (int i = 0; i < 5; ++i) sum = fl_cadd(sum, fl_cby(all[i], st->ladder_mix[i]));
        h = fl_cdiv(fl_cby(sum, 1.0 + r * st->ladder_comp), fl_cadd(one, fl_cby(fl_cmul(z1, all[4]), r)));
        break;
    }
    case 2: case 3: h = fl_at(&st->first, z1); break;
    case 10: case 11: case 12: h = fl_cby(fl_cmul(fl_at(&st->first, z1), fl_at(&st->second, z1)), st->type == 11 ? 0.684 : 1.0); break;
    case 7: case 8: case 9: {
        const double f = st->sv_step;
        const fl_c d = { 1.0 - z1.re, -z1.im }, back = fl_cdiv(fl_cby(z1, f), d), band = fl_cdiv(fl_cby(one, f), d), low = fl_cmul(back, band);
        const fl_c high = fl_cdiv(one, fl_cadd(one, fl_cadd(low, fl_cby(back, st->sv_damp))));
        h = st->type == 9 ? high : st->type == 7 ? fl_cmul(low, high) : fl_cby(fl_cmul(band, high), 2.0);
        break;
    }
    case 6: {
        const double a = w * st->comb_delay_cur;
        const fl_c zd = { cos(a), -sin(a) };
        h = fl_cadd(one, fl_cby(fl_cdiv(zd, fl_cadd(one, fl_cby(zd, -st->comb_feedback))), st->comb_mix));
        break;
    }
    default: break;
    }
    h = fl_cby(h, st->even);
    if (st->tone_on) h = fl_cmul(h, fl_cmul(fl_at(&st->tone_hp, z1), fl_at(&st->tone_lp, z1)));
    return fl_cadd(fl_cby(h, 1.0 - st->open), fl_cby(one, st->open));
}
static float fl_stands(double gain)
{
    const double db = 20.0 * log10(gain + 1e-6);
    return (float)(db >= 0.0 ? 0.8 + 0.2 * fmin(1.0, db / 18.0) : 0.8 * fmax(0.0, 1.0 + db / 40.0));
}
static void fl_look(fl_me *me, fl_face *f, const agm_io *io)
{
    const float walk = 1.0f - expf(-(float)io->frames / (0.030f * (float)me->sr)), fall = expf(-(float)io->frames / (0.16f * (float)me->sr));
    if (!f->made) {
        f->made = 1;
        f->d = 0.32f;
        for (int b = 0; b < FL_BANDS; ++b) {
            f->hz[b] = 20.0 * pow(750.0, (b + 0.5) / FL_BANDS);
            f->k[b] = (float)(2.0 * sin(FL_PI * fmin(f->hz[b] / me->sr, 0.16)));
        }
    }
    for (int b = 0; b < FL_BANDS; ++b) {
        float low = f->low[b], band = f->band[b], sum = 0.0f;
        const float k = f->k[b], d = f->d;
        for (int i = 0; i < io->frames; ++i) {
            float x = 0.5f * (io->in[0][i] + io->in[1][i]);
            if (!(x > -16.0f && x < 16.0f)) x = 0.0f;
            low += k * band;
            band += k * (x - low - d * band);
            sum += band * band;
        }
        f->low[b] = fabsf(low) < 1e-15f ? 0.0f : low;
        f->band[b] = fabsf(band) < 1e-15f ? 0.0f : band;
        {   /* (high bands hold less of any music: they are helped by 2.4 dB an octave) */
            const float db = 10.0f * log10f(sum * d * d / (float)io->frames + 1e-12f) + 2.4f * 9.55f * (float)b / FL_BANDS;
            float v = (db + 52.0f) / 40.0f;
            v = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
            f->lit[b] = v > f->lit[b] ? v : v + (f->lit[b] - v) * fall;
        }
    }
    for (int b = 0; b < FL_BANDS; ++b) {
        const fl_state *st = &me->now[0];
        float to;
        if (st->type >= 13) {     /* these bend the wave and leave the pitches: the shutters show the bend, from its lowest to its highest place */
            const double x = 2.0 * b / (FL_BANDS - 1) - 1.0, y = st->type == 13 ? tanh(st->shape_drive * x) : fl_fold(st->shape_drive * x);
            to = (float)(0.8 - me->mix * (0.8 - (0.12 + 0.78 * fabs(y) * fmin(1.0, 0.2 + 0.8 * st->shape_level))));
        } else {
            const fl_c h = fl_passes(st, f->hz[b]), one = { 1, 0 }, m = fl_cadd(fl_cby(one, 1.0 - me->mix), fl_cby(h, me->mix));
            to = fl_stands(sqrt(m.re * m.re + m.im * m.im));
        }
        f->open[b] += walk * (to - f->open[b]);
        io->view[65 + b] = f->open[b];
        io->view[96 + b] = f->lit[b];
    }
    io->view[127] = 0.0f;
}
#endif
