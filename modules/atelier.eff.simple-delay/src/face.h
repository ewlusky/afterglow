/* What Simple Delay's face shows (art/, `look` in module.json): paper lanterns on a lake at night, a row on the left and one on the right. How far
   out a lantern floats is how late its echo comes, so a short Length lights lanterns near by and close together, a long one far ones.
   SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

   view 0..63 and 64 are the wave and the level, as before.
        65..76   the twelve lanterns on the left, the nearest first; 77..88 those on the right
        89..97   the rings that run out from the nearest nine on the left, a moment later; 98..106 on the right
        107      the northern light: how loud the playing is that goes in
   Only for a picture: nothing here touches the sound, and it runs only while somebody looks. */
#ifndef DL_FACE_H
#define DL_FACE_H

#define DL_NEAR 9

static float dl_shine(float a, float floor_db) { const float v = (20.0f * log10f(a + 1e-7f) + floor_db) / floor_db; return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }

static void dl_look(dl_state *st, const agm_io *io)
{
    dl_face *f = &st->face;
    const double step = 0.005 * st->sr;
    const float t = (float)io->frames / (float)st->sr, fall = expf(-t / 0.13f), rise = 1.0f - expf(-t / 0.09f), c = (float)st->now.cross;
    const double far = st->loud / (st->loud + 0.06), back = 1.0 / (1.0 + st->now.duck * 7.6 * far * far);
    float now[2][DL_PLACES] = {{0.0f}}, v;
    for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < io->frames; ++i) {
        const float a = fabsf(io->in[ch][i]);
        if (a > f->peak[ch] && a < 16.0f) f->peak[ch] = a;
    }
    f->time += io->frames;
    if (f->time >= step) {
        int steps = (int)(f->time / step);
        f->time -= steps * step;
        f->heard = fmaxf(f->peak[0], f->peak[1]);
        for (; steps > 0; --steps) {
            f->at = (f->at + 1) % DL_KEPT;
            /* what enters the loop, then what has gone round once, twice ... as dl_process_sample sends it round */
            f->way[0][0][f->at] = f->peak[0] + c * (0.7071f * (f->peak[0] + f->peak[1]) - f->peak[0]);
            f->way[0][1][f->at] = (1.0f - c) * f->peak[1];
            for (int n = 1; n < DL_ROUNDS; ++n) {
                float b[2];
                for (int ch = 0; ch < 2; ++ch) {
                    int d = (int)(st->to[ch] / step + 0.5);
                    d = d < 1 ? 1 : d > DL_KEPT - 1 ? DL_KEPT - 1 : d;
                    b[ch] = f->way[n - 1][ch][(f->at + DL_KEPT - d) % DL_KEPT] * (n > 1 ? (float)st->now.feedback[ch] : 1.0f);
                }
                f->way[n][0][f->at] = n > 1 ? b[0] + c * (b[1] - b[0]) : b[0];
                f->way[n][1][f->at] = n > 1 ? b[1] + c * (b[0] - b[1]) : b[1];
            }
        }
        f->peak[0] = f->peak[1] = 0.0f;
    }
    for (int n = 1; n < DL_ROUNDS; ++n) for (int ch = 0; ch < 2; ++ch) {
        const double each = c > 0.5f ? 0.5 * (st->to[0] + st->to[1]) : st->to[ch], late = n * each / st->sr;
        int p = (int)(log(1.0 + late / 0.6) / 0.22314355131 - 0.5);      /* each lantern floats at 0.8 of the last one's height on the picture */
        const float a = f->way[n][ch][f->at] * (float)(st->now.wet[ch] * back);
        p = p < 0 ? 0 : p > DL_PLACES - 1 ? DL_PLACES - 1 : p;
        if (a > now[ch][p]) now[ch][p] = a;
    }
    for (int ch = 0; ch < 2; ++ch) for (int p = 0; p < DL_PLACES; ++p) {
        v = dl_shine(now[ch][p], 44.0f);
        f->lit[ch][p] = v > f->lit[ch][p] ? v : v + (f->lit[ch][p] - v) * fall;
        f->ring[ch][p] += (f->lit[ch][p] - f->ring[ch][p]) * rise;
        io->view[65 + DL_PLACES * ch + p] = f->lit[ch][p];
        if (p < DL_NEAR) io->view[89 + DL_NEAR * ch + p] = f->ring[ch][p];
    }
    io->view[107] = dl_shine(f->heard, 40.0f);
}
#endif
