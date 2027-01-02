/* What the Simple Delay tells its face: the numbers `render` writes to `view` while somebody looks. Only for a picture: nothing
   here touches the sound (kit/same.py holds it against the sound before), and it runs only while somebody looks.
   SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky).

   view 0..63, 64   the wave and the level of what comes out, as in every effect
        128, 129    how late an echo comes, left and right: seconds / 2.4. What is heard, so with Sync it is the length in the song's
                    time and with Link the right is the left
        130, 131    how much of an echo comes round again, left and right: 0 to 0.95 (Feedback as it is applied)
        132, 133    how loud the first echo is beside what was played, left and right: Wet, less what the echoes step back while
                    you play (Duck)
        134, 135    the level going in, left and right: (dB + 60) / 60. The highest of the last moments: it rises at once and
                    falls in about a tenth of a second
        136         how far the newest piece of the line is filled, 0 to 1
        137..184    what is in the left line: 48 pieces of a twentieth of a second, from what was just played (137) to 2.4 seconds
                    ago (184), each the highest in it as (dB + 60) / 60
        185..232    the right line, the same way

   The line is the delay itself: what is played goes in at the near end and moves away, a piece every twentieth of a second. Where it
   is as old as 128 or 129 says, it is heard as an echo, and 130 or 131 of it goes in at the near end again (with Ping-pong, on the
   other side). So a face that draws the pieces where they are shows every echo that is still to come, at its true loudness.
   Piece 0 is still filling: it holds what is up to f twentieths of a second old, where f is 136. Piece n after it holds what is
   between n - 1 + f and n + f twentieths old. So move the whole row on by f and it glides.
   The line is not kept while nobody looks: it is empty when the face comes on screen and is right again after 2.4 seconds. */
#ifndef DL_SEEN_H
#define DL_SEEN_H

enum { DL_SEEN_LATE = 128, DL_SEEN_AGAIN = 130, DL_SEEN_ECHO = 132, DL_SEEN_IN = 134, DL_SEEN_FILLED = 136, DL_SEEN_LINE = 137 };   /* DL_SEEN_PIECES: module.c */

static float dl_db(float a) { const float v = (20.0f * log10f(a + 1e-9f) + 60.0f) / 60.0f; return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }

static void dl_look(dl_state *st, const float *ring, const agm_io *io)
{
    dl_seen *f = &st->seen;
    const float fall = expf(-(float)io->frames / (0.12f * (float)st->sr));
    const int piece = (int)(st->sr * DL_LONGEST / DL_SEEN_PIECES) + 1;
    const double far = st->loud / (st->loud + 0.06), back = st->now.duck > 0.0 ? 1.0 / (1.0 + st->now.duck * 7.6 * far * far) : 1.0;
    size_t at = (st->head + st->cap - (size_t)io->frames) % st->cap;      /* the first frame this block wrote */
    if (!f->looked) { memset(f, 0, sizeof *f); f->looked = 1; }
    for (int i = 0; i < io->frames; ++i) {
        for (int ch = 0; ch < 2; ++ch) {
            const float a = fabsf(ring[at * 2 + (size_t)ch]);
            if (a > f->top[ch]) f->top[ch] = a;
        }
        if (++at == st->cap) at = 0;
        if (++f->filled >= piece) {         /* a piece is full: it is kept as it will be shown, and the next one begins */
            for (int ch = 0; ch < 2; ++ch) { f->line[ch][f->at] = dl_db(f->top[ch]); f->top[ch] = 0.0f; }
            f->filled = 0; f->at = (f->at + 1) % DL_SEEN_PIECES;
        }
    }
    for (int ch = 0; ch < 2; ++ch) {
        float in = 0.0f, v, *to = io->view + DL_SEEN_LINE + ch * DL_SEEN_PIECES;
        for (int i = 0; i < io->frames; ++i) { const float a = fabsf(io->in[ch][i]); if (a > in && a < 16.0f) in = a; }
        v = dl_db(in);
        f->in[ch] = v > f->in[ch] ? v : v + (f->in[ch] - v) * fall;
        io->view[DL_SEEN_LATE + ch] = (float)fmin(1.0, fmax(0.0, (st->to[ch] - 1.0) / (st->sr * DL_LONGEST)));
        io->view[DL_SEEN_AGAIN + ch] = (float)st->now.feedback[ch];
        io->view[DL_SEEN_ECHO + ch] = (float)fmin(1.0, fmax(0.0, st->now.wet[ch] * back));
        io->view[DL_SEEN_IN + ch] = f->in[ch];
        to[0] = dl_db(f->top[ch]);
        for (int n = 1; n < DL_SEEN_PIECES; ++n) to[n] = f->line[ch][(f->at + DL_SEEN_PIECES - n) % DL_SEEN_PIECES];
    }
    io->view[DL_SEEN_FILLED] = (float)f->filled / (float)piece;
}
#endif
