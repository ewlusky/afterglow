/* What Utility Gain's face shows (art/, `look` in module.json): a balance at night. It leans to the louder side, and behind each of its pans a
   moon shines as loud as that side comes out.
   SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

   view 0..63 and 64 are the wave and the level, as before.
        65       the beam: 0.5 is level, 0 all the way down on the left, 1 on the right (12 dB between the two sides)
        66, 67   how high the left and the right pan hang, 0 to 1
        68, 69   the left and the right moon
        70, 71   the level going in, left and right:  (dB + 60) / 72
        72, 73   how loud each side is after Width, Gain and Pan, before Output sends it anywhere:  the same scale
        74, 75   the level coming out, left and right
   Only for a picture: nothing here touches the sound, and it runs only while somebody looks. */
#ifndef UG_FACE_H
#define UG_FACE_H

/* a level as a face reads it: the highest of the last moments, which rises at once and falls half the way in a tenth of a second, as
   (dB + 60) / 72 */
static float ug_level(float *kept, const float *x, int frames, float rate)
{
    float v; *kept *= expf(-6.931f * (float)frames / rate);
    for (int i = 0; i < frames; ++i) { const float a = fabsf(x[i]); if (a > *kept && a < 64.0f) *kept = a; }
    v = (20.0f * log10f(*kept + 1e-6f) + 60.0f) / 60.0f;
    return v < 0.0f ? 0.0f : v > 1.2f ? 1.0f : v / 1.2f;
}

static void ug_look(ug_state *st, const agm_io *io)
{
    const float t = (float)io->frames / st->rate, fall = expf(-t / 0.15f), soft = 1.0f - expf(-t / 0.20f);
    float lean = 0.0f;
    for (int c = 0; c < 2; ++c) {
        float sum = 0.0f, peak = 0.0f, v;
        for (int i = 0; i < io->frames; ++i) { const float a = fabsf(io->out[c][i]); if (a < 16.0f) { sum += a * a; if (a > peak) peak = a; } }
        st->face_loud[c] += (sum / (float)io->frames - st->face_loud[c]) * soft;
        if (st->face_loud[c] < 1e-20f) st->face_loud[c] = 0.0f;
        v = (20.0f * log10f(peak + 1e-7f) + 50.0f) / 48.0f;
        v = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
        st->face_lit[c] = v > st->face_lit[c] ? v : v + (st->face_lit[c] - v) * fall;
        io->view[68 + c] = st->face_lit[c];
    }
    /* in silence it comes to rest level */
    lean = 10.0f * log10f((st->face_loud[1] + 1e-8f) / (st->face_loud[0] + 1e-8f)) / 12.0f;
    lean = lean < -1.0f ? -1.0f : lean > 1.0f ? 1.0f : lean;
    st->face_lean += (lean - st->face_lean) * (1.0f - expf(-t / 0.12f));
    io->view[65] = 0.5f + 0.5f * st->face_lean;
    /* the pans hang from the ends of a beam that turns by up to 9 degrees */
    {
        const float up = sinf(0.157080f * st->face_lean) / 0.156434f, l = 0.5f + 0.5f * up, r = 0.5f - 0.5f * up;
        io->view[66] = l < 0.0f ? 0.0f : l > 1.0f ? 1.0f : l;
        io->view[67] = r < 0.0f ? 0.0f : r > 1.0f ? 1.0f : r;
    }
    {
        const float gain = powf(10.0f, 0.05f * st->rows[UG_GAIN]), side = 2.0f * st->rows[UG_WIDTH], a = 0.5f * (1.0f + side), b = 0.5f * (1.0f - side), at = 0.785398f * (1.0f + st->rows[UG_PAN]);
        const float to[2] = { 1.414214f * gain * cosf(at), 1.414214f * gain * sinf(at) };
        float way[AGM_BLOCK];
        const int n = io->frames < AGM_BLOCK ? io->frames : AGM_BLOCK;
        for (int c = 0; c < 2; ++c) {
            for (int i = 0; i < n; ++i) way[i] = to[c] * (a * io->in[c][i] + b * io->in[1 - c][i]);
            io->view[70 + c] = ug_level(&st->face_level[c], io->in[c], n, st->rate);
            io->view[72 + c] = ug_level(&st->face_level[2 + c], way, n, st->rate);
            io->view[74 + c] = ug_level(&st->face_level[4 + c], io->out[c], n, st->rate);
        }
    }
}
#endif
