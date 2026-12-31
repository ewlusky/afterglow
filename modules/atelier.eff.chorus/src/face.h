/* What the Chorus's face shows (art/, `look` in module.json): northern lights over a lake. Every voice is a curtain that sways as far as
   that voice's delay does, and shines as loudly as it sounds; the fourth to sixth come in with Voices at Six.
   SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

   view 0..63 and 64 are the wave and the level, as before.
        65..118  six curtains with nine pictures each, from as far left as a voice sways to as far right: how brightly each shines
        119      how brightly the sound as it came shines (on the water)
   Only for a picture: nothing here touches the sound, and it runs only while somebody looks. */
#ifndef CH_FACE_H
#define CH_FACE_H

#define CH_STANDS 9
typedef struct { float loud, on[CH_VOICES]; } ch_face;

static void ch_look(const ch_state *st, ch_face *f, const agm_io *io)
{
    static const double centre[CH_VOICES] = { 15.0, 15.0, 15.0, 9.5, 19.0, 12.0 };       /* ms, as in ch_recompute */
    const float fall = expf(-(float)io->frames / (0.35f * (float)st->rate)), walk = 1.0f - expf(-(float)io->frames / (0.060f * (float)st->rate));
    float peak = 0.0f, v;
    for (int i = 0; i < io->frames; ++i) {
        const float a = fabsf(io->in[0][i]), b = fabsf(io->in[1][i]);
        if (a > peak && a < 16.0f) peak = a;
        if (b > peak && b < 16.0f) peak = b;
    }
    v = (20.0f * log10f(peak + 1e-6f) + 50.0f) / 40.0f;
    v = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
    f->loud += (v > f->loud ? walk : 1.0f - fall) * (v - f->loud);
    for (int n = 0; n < CH_VOICES; ++n) {
        const double away = 0.5 * (st->now.place[n][0] + st->now.place[n][1]) * 1000.0 / st->delay_rate - centre[n];
        const double place = fmin(CH_STANDS - 1.001, fmax(0.0, (away / 6.5 + 1.0) * 0.5 * (CH_STANDS - 1)));
        const int at = (int)place;
        const float over = (float)(place - at);
        /* alone in the vibrato is the first voice; three more come in with Voices */
        const float here = (float)(st->now.wet * (n == 0 ? 1.0 : 1.0 - st->now.vibrato) * (n < 3 ? 1.0 : st->now.more));
        f->on[n] += walk * (sqrtf(here) * (0.22f + 0.78f * f->loud) - f->on[n]);
        for (int k = 0; k < CH_STANDS; ++k) io->view[65 + CH_STANDS * n + k] = k == at ? (1.0f - over) * f->on[n] : k == at + 1 ? over * f->on[n] : 0.0f;
    }
    io->view[119] = f->loud * (float)((1.0 - st->now.vibrato) * fmin(1.0, st->now.dry));
}
#endif
