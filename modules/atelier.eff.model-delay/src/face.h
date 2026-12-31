/* What the Echo Machine's face shows (art/, `look` in module.json): ten gates down a corridor. The first is what you play, each next one the
   echo after it, and the light walks from gate to gate as long as an echo takes.
   SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

   view 0..63 and 64 are the wave and the level, as before.
        65..74   the left half of gates 1 to 10 while the machine is Clean, 75..84 their right half
        85..104  the same for Digital, 105..124 for Tape (a change of machine fades from one to the other)
   Only for a picture: nothing here touches the sound, and it runs only while somebody looks. */
#ifndef MD_FACE_H
#define MD_FACE_H

#define MD_GATES 10
#define MD_KEPT 512           /* so many steps of 5 ms: longer than the longest echo */
typedef struct { float way[MD_GATES][2][MD_KEPT], peak[2], lit[MD_GATES][2]; double time; int at; } md_face;

static void md_look(const md_state *st, md_face *f, const agm_io *io)
{
    const double step = 0.005 * st->sr;
    const float fall = expf(-(float)io->frames / (0.10f * (float)st->sr)), c = (float)st->now.cross;
    float in[2];
    for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < io->frames; ++i) {
        const float a = fabsf(io->in[ch][i]);
        if (a > f->peak[ch] && a < 16.0f) f->peak[ch] = a;
    }
    f->time += io->frames;
    if (f->time >= step) {
        int steps = (int)(f->time / step);
        f->time -= steps * step;
        in[0] = f->peak[0] + c * (0.7071f * (f->peak[0] + f->peak[1]) - f->peak[0]);
        in[1] = (1.0f - c) * f->peak[1];
        for (; steps > 0; --steps) {
            f->at = (f->at + 1) % MD_KEPT;
            for (int ch = 0; ch < 2; ++ch) f->way[0][ch][f->at] = f->peak[ch];
            for (int n = 1; n < MD_GATES; ++n) for (int ch = 0; ch < 2; ++ch) {
                /* gate 1 is the first echo of what goes in; after that they come round, and with Crossover they change sides */
                double back = (st->to[ch] + st->sway[ch]) / step;
                int b = (int)(back + 0.5);
                b = b < 1 ? 1 : b > MD_KEPT - 1 ? MD_KEPT - 1 : b;
                b = (f->at + MD_KEPT - b) % MD_KEPT;
                f->way[n][ch][f->at] = n == 1 ? (float)st->now.in * (f->way[0][ch][b] + c * ((ch ? 0.0f : 0.7071f * (f->way[0][0][b] + f->way[0][1][b])) - f->way[0][ch][b]))
                    : (float)st->now.feedback * (f->way[n - 1][ch][b] + c * (f->way[n - 1][1 - ch][b] - f->way[n - 1][ch][b]));
            }
        }
        f->peak[0] = f->peak[1] = 0.0f;
    }
    {
        const double far = st->loud / (st->loud + 0.06);
        const float wet = (float)(st->now.wet / (1.0 + st->now.duck * 7.6 * far * far));
        for (int n = 0; n < MD_GATES; ++n) for (int ch = 0; ch < 2; ++ch) {
            const float a = f->way[n][ch][f->at] * (n ? wet : 1.0f);
            float v = (20.0f * log10f(a + 1e-6f) + 46.0f) / 46.0f;
            v = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
            f->lit[n][ch] = v > f->lit[n][ch] ? v : v + (f->lit[n][ch] - v) * fall;
            for (int m = 0; m < 3; ++m) io->view[65 + 20 * m + 10 * ch + n] = f->lit[n][ch] * (float)st->now.machine[m];
        }
    }
}
#endif
