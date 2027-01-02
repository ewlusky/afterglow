/* What the Noise Gate tells its face: the numbers `render` writes to `view` while somebody looks. Only for a picture: nothing here
   touches the sound (kit/same.py holds it against the sound before), and it runs only while somebody looks.
   SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

   view 0..63, 64   the wave and the level of what comes out, as in every effect
        65          the gate: 0 shut, 1 open
        66, 67      the rhythm (Chop), left and right: 1 lets through, 1 - Chop holds back
        68, 69      how far open the left and the right side are, gate and rhythm together. Half is about 9 dB down: a thing that
                    opens evenly in dB would look shut through most of a fade
        70, 71      how loud what comes through is, left and right                      (dB + 50) / 44: 0 at -50 dB, 1 at -6 dB
        72          how loud it is before the gate                                      the same scale
        73          the level going in as the gate hears it, after its own Low cut and High cut: hold it against Threshold.
                    (dB + 60) / 60, which is where the Threshold row stands between its least and its most
        74          what the gate keeps of that level: it falls as Release says, and the gate shuts when it is under 76
        75, 76      where the gate opens (Threshold) and where it shuts (Threshold and Hysteresis), as they are now.  Scale of 73
   70 to 73 show the highest of the last moments: they rise at once and fall in about a tenth of a second. */
#ifndef NG_SEEN_H
#define NG_SEEN_H

enum { NG_SEEN_OPEN = 68, NG_SEEN_THROUGH = 70, NG_SEEN_BEFORE = 72, NG_SEEN_IN = 73, NG_SEEN_KEPT = 74, NG_SEEN_OPENS = 75, NG_SEEN_SHUTS = 76 };

static float ng_shine(float a) { const float v = (20.0f * log10f(a + 1e-7f) + 50.0f) / 44.0f; return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }
static float ng_db(double a) { const float v = (20.0f * log10f((float)a + 1e-9f) + 60.0f) / 60.0f; return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }

/* heard: the highest the gate's own listening got to in this block */
static void ng_look(ng_state *st, const agm_io *io, double heard)
{
    const float t = (float)io->frames / (float)st->rate, fall = expf(-t / 0.12f), glide = 1.0f - expf(-t / 0.012f);
    float in = 0.0f, v;
    for (int c = 0; c < 2; ++c) {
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
        io->view[NG_SEEN_OPEN + c] = st->face_open[c];
        io->view[NG_SEEN_THROUGH + c] = st->face_lit[c];
    }
    v = ng_shine(in);
    st->face_lit[2] = v > st->face_lit[2] ? v : v + (st->face_lit[2] - v) * fall;
    io->view[NG_SEEN_BEFORE] = st->face_lit[2];
    v = ng_db(heard);
    st->face_lit[3] = v > st->face_lit[3] ? v : v + (st->face_lit[3] - v) * fall;
    io->view[NG_SEEN_IN] = st->face_lit[3];
    io->view[NG_SEEN_KEPT] = ng_db(st->peak);
    io->view[NG_SEEN_OPENS] = ng_db(st->opening);
    io->view[NG_SEEN_SHUTS] = ng_db(st->closing);
}
#endif
