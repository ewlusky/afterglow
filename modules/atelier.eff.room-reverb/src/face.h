/* What Room Reverb's face shows (art/, `look` in module.json): a room as a paper theatre, cards one behind the other. Its back wall moves away
   as Size goes up, and behind each card a lamp glows with the room's sound, the far ones a moment later.
   SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

   view 0..63 and 64 are the wave and the level, as before.
        65..69   how solid the back wall stands after the first, second ... fifth card (the sixth is always there, behind them all)
        70..90   the lamps: one in the smallest room, two in the next ... six in the largest, the nearest first
        128      the level going in, the louder side:  (dB + 60) / 72
   Only for a picture: nothing here touches the sound, and it runs only while somebody looks. */
#ifndef RV_FACE_H
#define RV_FACE_H

static void rv_hear(rv_face *f, double l, double r) { const float a = (float)(fabs(l) + fabs(r)) * 0.5f; if (a > f->peak && a < 16.0f) f->peak = a; }

static void rv_look(rv_state *st, const agm_io *io)
{
    rv_face *f = &st->face;
    const double step = 0.005 * st->rate;
    const float fall = expf(-(float)io->frames / (0.10f * (float)st->rate)), wide = 5.0f * (st->rows_s[RV_SIZE] < 0.0f ? 0.0f : st->rows_s[RV_SIZE] > 1.0f ? 1.0f : st->rows_s[RV_SIZE]),
                /* one room gives way to the next on a short stretch between them: elsewhere the picture is of one room alone */
                part = (wide - floorf(wide) - 0.36f) * 10.0f + 0.5f, size = floorf(wide) + (part < 0.0f ? 0.0f : part > 1.0f ? 1.0f : part);
    f->time += io->frames;
    for (; f->time >= step; f->time -= step) { f->at = (f->at + 1) % RV_FACE_KEPT; f->way[f->at] = f->peak; }
    f->peak = 0.0f;
    for (int k = 0; k < 6; ++k) {
        const float a = f->way[(f->at + RV_FACE_KEPT - 7 * k) % RV_FACE_KEPT];      /* 35 ms from card to card */
        float v = (20.0f * log10f(a + 1e-7f) + 62.0f) / 44.0f;
        v = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
        f->lit[k] = v > f->lit[k] ? v : v + (f->lit[k] - v) * fall;
    }
    for (int s = 0; s < 6; ++s) {
        const float share = fmaxf(0.0f, 1.0f - fabsf(size - (float)s));
        /* a nearer wall is drawn over the farther ones, so it thins out while the next one behind it stands already */
        if (s < 5) io->view[65 + s] = share > 0.0f && size > (float)s ? share : share > 0.0f ? 1.0f : 0.0f;
        for (int k = 0; k <= s; ++k) io->view[70 + s * (s + 1) / 2 + k] = share * f->lit[k];
    }
    {
        float v;
        f->in *= expf(-6.931f * (float)io->frames / (float)st->rate);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < io->frames; ++i) { const float a = fabsf(io->in[c][i]); if (a > f->in && a < 64.0f) f->in = a; }
        v = (20.0f * log10f(f->in + 1e-6f) + 60.0f) / 72.0f;
        io->view[128] = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
    }
}
#endif
