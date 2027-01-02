/* What the Grain Delay tells a face that draws its grains one by one: the numbers `render` writes to `view` from 128 on while
   somebody looks. Only for a picture: nothing here touches the
   sound (kit/same.py holds it against the sound before), and it runs only while somebody looks.
   SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky).

   Fifteen places, each for one grain, seven numbers a place: place p (from 0) begins at 128 + 7 * p.
        + 0   which grain it is: 0 while the place has never held one, then 1/256 for its first, 2/256 for its second and so on
              to 255/256, and from 1/256 again. It changes exactly when another grain takes the place, so a face that
              remembers it knows a new grain from the one it was drawing
        + 1   how long ago what it plays was played: seconds / 16. It moves while the grain sounds
        + 2   its pitch beside what was played: (semitones + 36) / 72, so 0.5 is as played
        + 3   how loud it is in what comes out just now: (dB + 60) / 60. It rises at once and falls in a twentieth of a second
        + 4   its side: 0 left, 0.5 the middle, 1 right
        + 5   which way it plays: 0 backwards (what this delay does by itself), 1 forwards (the Forward row)
        + 6   how far through it is: 0 just begun, 1 over. A place whose grain is over keeps its other numbers as they were,
              but for its loudness, which falls to nothing

   A grain keeps its place as long as it sounds. A new one takes the place that has been free the longest, so a face has time to
   let the old one go. Two grains begin at a time, one more to each side; with Rate and Density at their most about ten sound at
   once. Should there ever be more than fifteen, the ones that find no place are not shown.

   233, 234   the level going in and the level coming out, the louder side of each: (dB + 60) / 60. They rise at once and fall half the
              way in a tenth of a second */
#ifndef GD_SEEN_H
#define GD_SEEN_H

enum { GD_SEEN_FIRST = 128, GD_SEEN_EACH = 7, GD_SEEN_IN = 233, GD_SEEN_OUT = 234,
       GD_SEEN_NUMBER = 0, GD_SEEN_AGO = 1, GD_SEEN_PITCH = 2, GD_SEEN_LOUD = 3, GD_SEEN_SIDE = 4, GD_SEEN_WAY = 5, GD_SEEN_LIFE = 6 };   /* GD_SEEN_PLACES: module.c */

/* how loud a block is beside what was kept of the last ones */
static float gd_seen_level(float kept, const float *l, const float *r, int frames, double rate)
{
    kept *= expf(-6.931f * (float)frames / (float)rate);
    for (int i = 0; i < frames; ++i) {
        const float a = fabsf(l[i]), b = fabsf(r[i]);
        if (a > kept && a < 64.0f) kept = a;
        if (b > kept && b < 64.0f) kept = b;
    }
    return kept;
}
static float gd_seen_db(float a) { const float v = (20.0f * log10f(a + 1e-6f) + 60.0f) / 60.0f; return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }

static void gd_seen_look(gd_state *st, const float *ring, const agm_io *io)
{
    gd_seen *f = &st->seen;
    const float fall = expf(-(float)io->frames / (0.05f * (float)st->sr));
    int grain[GD_SEEN_PLACES];                      /* which grain each place holds now, or -1 */
    if (!f->looked) { memset(f, 0, sizeof *f); f->looked = 1; }
    for (int p = 0; p < GD_SEEN_PLACES; ++p) grain[p] = -1;
    for (int i = 0; i < st->active; ++i)
        for (int p = 0; p < GD_SEEN_PLACES; ++p) if (f->number[p] == st->grains[i].number) { grain[p] = i; break; }
    for (int i = 0; i < st->active; ++i) {          /* the ones that have no place yet */
        int p = 0, k;
        while (p < GD_SEEN_PLACES && grain[p] != i) ++p;
        if (p < GD_SEEN_PLACES) continue;
        for (k = 0; k < GD_SEEN_PLACES && grain[(f->next + k) % GD_SEEN_PLACES] >= 0; ++k) { }
        if (k == GD_SEEN_PLACES) break;
        p = (f->next + k) % GD_SEEN_PLACES;
        grain[p] = i; f->number[p] = st->grains[i].number; f->next = (p + 1) % GD_SEEN_PLACES;
        f->shown[p][GD_SEEN_NUMBER] = (float)(1 + f->held[p]++ % 255) / 256.0f;
        f->shown[p][GD_SEEN_LOUD] = 0.0f;
    }
    for (int p = 0; p < GD_SEEN_PLACES; ++p) {
        float *to = f->shown[p], loud = 0.0f;
        if (grain[p] >= 0) {
            const gd_grain *g = &st->grains[grain[p]];
            const double window = g->age < g->peak ? (double)g->age / g->peak : (double)(g->end - g->age) / (g->end - g->peak);
            const double tap = (double)st->block_offset + 1.0 + g->from - g->position, speed = fabs(g->step);
            double top = 0.0, a;
            /* how loud the piece is that it plays: a few looks into the ring round where it stands */
            if (tap >= 1.0) for (int k = -4; k <= 4; ++k) {
                a = fabs(gd_read(st, ring, 0, tap + 61.0 * k)); if (a > top) top = a;
                a = fabs(gd_read(st, ring, 1, tap + 61.0 * k)); if (a > top) top = a;
            }
            top *= 2.0 * window * fmax(g->left, g->right) * st->wet * st->level;
            loud = (20.0f * log10f((float)top + 1e-9f) + 60.0f) / 60.0f;
            loud = loud < 0.0f ? 0.0f : loud > 1.0f ? 1.0f : loud;
            to[GD_SEEN_AGO] = (float)fmin(1.0, fmax(0.0, tap / (16.0 * st->sr)));
            to[GD_SEEN_PITCH] = (float)fmin(1.0, fmax(0.0, (12.0 * log2(speed + 1e-9) + 36.0) / 72.0));
            to[GD_SEEN_SIDE] = (float)fmin(1.0, fmax(0.0, atan2(g->right, g->left) / (GD_PI / 2.0)));
            to[GD_SEEN_WAY] = g->step < 0.0 ? 1.0f : 0.0f;
            to[GD_SEEN_LIFE] = (float)g->age / (float)g->end;
        } else if (f->number[p]) to[GD_SEEN_LIFE] = 1.0f;
        to[GD_SEEN_LOUD] = loud > to[GD_SEEN_LOUD] ? loud : loud + (to[GD_SEEN_LOUD] - loud) * fall;
        if (to[GD_SEEN_LOUD] < 1e-4f) to[GD_SEEN_LOUD] = 0.0f;
        for (int k = 0; k < GD_SEEN_EACH; ++k) io->view[GD_SEEN_FIRST + GD_SEEN_EACH * p + k] = to[k];
    }
    f->in = gd_seen_level(f->in, io->in[0], io->in[1], io->frames, st->sr); io->view[GD_SEEN_IN] = gd_seen_db(f->in);
    f->out = gd_seen_level(f->out, io->out[0], io->out[1], io->frames, st->sr); io->view[GD_SEEN_OUT] = gd_seen_db(f->out);
}
#endif
