/* What the Grain Delay's face shows (art/, `look` in module.json): 63 splinters of glass in the air, nine wide and seven high. A grain that
   sounds lights the splinter where it belongs, and a little the ones beside it: across, how long ago it was played (0.1 to 2 seconds, as Time); up, its pitch (as Pitch).
   SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

   view 0..63 and 64 are the wave and the level, as before.
        65..127  how brightly each splinter burns, row by row from the lowest pitch, each row from now to long ago
   Only for a picture: nothing here touches the sound, and it runs only while somebody looks. */
#ifndef GD_FACE_H
#define GD_FACE_H

#define GD_WIDE 9
#define GD_HIGH 7

static void gd_look(gd_state *st, gd_face *f, const float *ring, const agm_io *io)
{
    const float fall = expf(-(float)io->frames / (0.14f * (float)st->sr)), up = 1.0f - expf(-(float)io->frames / (0.012f * (float)st->sr));
    float now[GD_WIDE * GD_HIGH];
    memset(now, 0, sizeof now);
    for (int i = 0; i < st->active; ++i) {
        const gd_grain *g = &st->grains[i];
        const double window = g->age < g->peak ? (double)g->age / g->peak : (double)(g->end - g->age) / (g->end - g->peak);
        const double tap = (double)st->block_offset + 1.0 + g->from - g->position, ago = tap / st->sr, semis = 12.0 * log(fabs(g->step) + 1e-9) / log(2.0);
        double x = (ago - 0.1) / 1.9 * GD_WIDE, y = (semis + 12.0) / 24.0 * GD_HIGH, loud = 0.0;
        int a, b;
        if (tap < 1.0) continue;
        /* how loud the piece is that it plays: a few looks into the ring round where it stands */
        for (int k = 0; k < 6; ++k) loud = fmax(loud, fmax(fabs(gd_read(st, ring, 0, tap + 97.0 * k)), fabs(gd_read(st, ring, 1, tap + 97.0 * k))));
        loud *= window * fmax(g->left, g->right);
        x = fmin(GD_WIDE - 0.5, fmax(0.5, x)) - 0.5;
        y = fmin(GD_HIGH - 0.5, fmax(0.5, y)) - 0.5;
        /* the splinter at that place, and a little of it on the ones beside it */
        for (b = (int)y - 1; b <= (int)y + 2; ++b) for (a = (int)x - 1; a <= (int)x + 2; ++a)
            if (a >= 0 && a < GD_WIDE && b >= 0 && b < GD_HIGH) now[b * GD_WIDE + a] += (float)(loud * exp(-1.1 * ((a - x) * (a - x) + (b - y) * (b - y))));
    }
    for (int n = 0; n < GD_WIDE * GD_HIGH; ++n) {
        float v = (20.0f * log10f(now[n] * (float)st->wet + 1e-6f) + 52.0f) / 34.0f;
        v = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
        f->lit[n] = v > f->lit[n] ? f->lit[n] + up * (v - f->lit[n]) : v + (f->lit[n] - v) * fall;
        io->view[65 + n] = f->lit[n];
    }
}
#endif
