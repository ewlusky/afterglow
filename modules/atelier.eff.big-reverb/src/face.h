/* What Big Reverb's face shows (art/, `look` in module.json): the nave of a cathedral at night. The windows light up with what the reverb adds:
   the low ones along the aisles with its low tones, the high ones under the vault with its high tones, left and right. The light walks from bay to
   bay towards the rose at the far end, slower the larger Size is.
   SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

   view 0..63 and 64 are the wave and the level, as before.
        65..71   the low windows on the left, from the nearest bay to the farthest, 72..78 on the right
        79..85   the high windows on the left, 86..92 on the right
        93       the rose
        94..96   gold dust in the air: the high tones, as far as Shimmer is up
   Only for a picture: nothing here touches the sound, and it runs only while somebody looks. */
#ifndef BR_FACE_H
#define BR_FACE_H

static void br_hear(br_state *st)
{
    br_face *f = &st->face;
    const double wet[2] = { st->seen_l, st->seen_r };
    for (int ch = 0; ch < 2; ++ch) {
        const float x = (float)wet[ch];
        float low, high;
        if (!(fabsf(x) < 16.0f)) continue;
        f->low[ch] += st->face_low * (x - f->low[ch]);
        f->mid[ch] += st->face_high * (x - f->mid[ch]);
        low = fabsf(f->low[ch]);
        high = 3.0f * fabsf(x - f->mid[ch]);
        if (low > f->peak[0][ch]) f->peak[0][ch] = low;
        if (high > f->peak[1][ch]) f->peak[1][ch] = high;
    }
}

static void br_look(br_state *st, const agm_io *io)
{
    br_face *f = &st->face;
    const double step = 0.005 * st->sr;
    const float fall = expf(-(float)io->frames / (0.12f * (float)st->sr)), walk = 4.0f + 0.12f * (float)st->rows_s[BR_SIZE];      /* 20 to 80 ms a bay */
    float all = 0.0f;
    f->time += io->frames;
    if (f->time >= step) {
        for (; f->time >= step; f->time -= step) { f->at = (f->at + 1) % BR_FACE_KEPT; memcpy(f->way[f->at], f->peak, sizeof f->peak); }
        memset(f->peak, 0, sizeof f->peak);
    }
    for (int t = 0; t < 2; ++t) for (int ch = 0; ch < 2; ++ch) for (int k = 0; k < BR_BAYS + 1; ++k) {
        const float a = f->way[(f->at + BR_FACE_KEPT - (int)(walk * (float)k)) % BR_FACE_KEPT][t][ch];
        float v = (20.0f * log10f(a + 1e-7f) + 54.0f) / 46.0f, *lit = &f->lit[t][ch][k];
        v = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
        *lit = v > *lit ? v : v + (*lit - v) * fall;
        if (k < BR_BAYS) io->view[65 + 14 * t + BR_BAYS * ch + k] = *lit;
        else all += 0.25f * *lit;
    }
    io->view[93] = all;
    for (int k = 0; k < 3; ++k) io->view[94 + k] = (float)st->rows_s[BR_SHIMMER] * 0.5f * (f->lit[1][0][2 * k] + f->lit[1][1][2 * k]);
}
#endif
