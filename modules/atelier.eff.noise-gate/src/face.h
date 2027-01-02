/* What the Noise Gate's face shows (art/, `look` in module.json): an owl at night. Its eyes are open while the gate is, the left one for the left
   side and the right one for the right, and they shine with what comes through. With Chop it blinks the rhythm, with Wide it winks it.
   SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

   view 0..63 and 64 are the wave and the level, 65 the gate, 66 and 67 the rhythm, as before.
        68, 69   how far open the left and the right eye are
        70, 71   how brightly they shine
        72       how loud it is out there before the gate: the fireflies
   Only for a picture: nothing here touches the sound, and it runs only while somebody looks. */
#ifndef NG_FACE_H
#define NG_FACE_H

static float ng_shine(float a) { const float v = (20.0f * log10f(a + 1e-7f) + 50.0f) / 44.0f; return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }

static void ng_look(ng_state *st, const agm_io *io)
{
    const float t = (float)io->frames / (float)st->rate, fall = expf(-t / 0.12f), glide = 1.0f - expf(-t / 0.012f);
    float in = 0.0f, v;
    for (int c = 0; c < 2; ++c) {
        /* half open is about 9 dB down: an eye that opens evenly in dB would look shut through most of a fade */
        const float open = sqrtf(fmaxf(0.0f, (float)(st->gain * (1.0 - st->depth * (1.0 - st->chop[c])))));
        float out = 0.0f;
        for (int i = 0; i < io->frames; ++i) {
            const float a = fabsf(io->in[c][i]), b = fabsf(io->out[c][i]);
            if (a > in && a < 16.0f) in = a;
            if (b > out && b < 16.0f) out = b;
        }
        st->face_open[c] += ((open > 1.0f ? 1.0f : open) - st->face_open[c]) * glide;
        v = ng_shine(out);
        st->face_lit[c] = v > st->face_lit[c] ? v : v + (st->face_lit[c] - v) * fall;
        io->view[68 + c] = st->face_open[c];
        io->view[70 + c] = st->face_lit[c];
    }
    v = ng_shine(in);
    st->face_lit[2] = v > st->face_lit[2] ? v : v + (st->face_lit[2] - v) * fall;
    io->view[72] = st->face_lit[2];
}
#endif
