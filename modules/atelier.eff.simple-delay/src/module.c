/* Simple Delay effect module for the Atelier module kit (agm.h, ABI 1).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 * Stereo delay with free (0..2 s) or tempo-synced lengths, left/right feedback and wet levels, a
 * link switch, tone and low cut inside the loop, ping-pong, and echoes that step back while you play. Its laws follow EffectRack.cpp (DelayState / ClockedDelay and
 * DelayLine) from TROPIC, part of Solstice (MIT, Copyright (c) 2026 Ahmed Sabbour), with our
 * fixes; link=0 uses independent left/right sides as the module format intends. No externals;
 * all state lives in the copy, with the delay ring stored after the header. */
#include <math.h>
#include <stddef.h>
#include <string.h>
#include "agm.h"

#define DL_ROWS 13
#define DL_LIMIT 15.999f
#define DL_SCOPE_KEPT 256
#define DL_LONGEST 2.4            /* seconds: what a musical length may come to */

enum {
    DL_LEN_L = 0, DL_FB_L = 1, DL_WET_L = 2,
    DL_LEN_R = 3, DL_FB_R = 4, DL_WET_R = 5,
    DL_SYNC = 6, DL_LINK = 7,
    DL_TONE = 8, DL_CUT = 9, DL_CROSS = 10, DL_DUCK = 11, DL_LEVEL = 12
};

#define DL_PLACES 12
#define DL_ROUNDS 20              /* so many echoes of one sound the face follows */
#define DL_KEPT 512               /* steps of 5 ms: longer than the longest echo */
typedef struct { float way[DL_ROUNDS][2][DL_KEPT], peak[2], lit[2][DL_PLACES], ring[2][DL_PLACES], heard; double time; int at; } dl_face;      /* what the picture keeps: face.h */

typedef struct {
    double sr;
    int started;
    float rows[DL_ROWS];
    float rows_s[DL_ROWS];
    double bpm;
    double target[2];
    double from[2], to[2], fade[2], fade_step;   /* the place read from moves by a fade of 30 ms, one move at a time */
    struct { double wet[2], feedback[2], bright, cut, cross, duck, level; } now, aim, step;   /* walked evenly through 32 frames */
    double dark[2], deep[2];                     /* the loop's two filters */
    double loud, duck_up, duck_down;             /* how loud the playing is */
    size_t cap;
    size_t head;
    size_t valid;
    float scope_x[DL_SCOPE_KEPT];
    int scope_at;
    dl_face face;
} dl_state;

static const float dl_defaults[DL_ROWS] = { 500.0f, 0.1f, 0.6f, 500.0f, 0.1f, 0.6f, 0.0f, 1.0f, 15000.0f, 20.0f, 0.0f, 0.0f, 0.0f };
static const float dl_min[DL_ROWS] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 500.0f, 20.0f, 0.0f, 0.0f, -24.0f };
static const float dl_max[DL_ROWS] = { 2000.0f, 1.0f, 1.0f, 2000.0f, 1.0f, 1.0f, 1.0f, 1.0f, 15000.0f, 1000.0f, 1.0f, 1.0f, 12.0f };

static float dl_clamp(float v, float lo, float hi, float fallback)
{
    if (!(v == v)) return fallback;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static float dl_unit(float v, float fallback)
{
    if (!(v == v)) return fallback;
    if (fabsf(v) > 3.4028234e38f) return fallback;
    if (v < 0.0f) return 0.0f;
    if (v > 1.0f) return 1.0f;
    return v;
}

static double dl_finite_value(double v)
{
    if (!(fabs(v) <= 1.7976931348623157e308)) return 0.0;
    return v;
}

static float dl_finite_sample(double v)
{
    double lim = 3.4028234e38;
    v = dl_finite_value(v);
    if (v > lim) return 3.4028234e38f;
    if (v < -lim) return -3.4028234e38f;
    return (float)v;
}

static float dl_limit(float v)
{
    if (!(v == v)) return 0.0f;
    if (v > DL_LIMIT) return DL_LIMIT;
    if (v < -DL_LIMIT) return -DL_LIMIT;
    return v;
}

static double dl_rate_or_default(float rate)
{
    if (!(rate == rate) || rate < 8000.0f || rate > 192000.0f) return 48000.0;
    return (double)rate;
}

/* The musical length, 1/32 to four bars with dots and triplets, nearest to this time as a ratio */
static double dl_musical(double seconds, double bpm)
{
    static const double third[3] = { 1.0, 1.5, 4.0 / 3.0 };
    double best = seconds, off = 1e9;
    if (seconds < 0.005) return seconds;
    for (int k = -3; k <= 4; ++k) for (int q = 0; q < 3; ++q) {
        double s = exp2((double)k) * third[q] * (q ? 0.5 : 1.0) * 60.0 / bpm;
        double o = fabs(log(s / seconds));
        if (s <= DL_LONGEST && o < off) { off = o; best = s; }
    }
    return best;
}

static size_t dl_frames_for_rate(double rate)
{
    return (size_t)ceil(rate * DL_LONGEST) + 8;
}

static float *dl_ring(dl_state *st)
{
    return (float *)((unsigned char *)st + sizeof(dl_state));
}

static void dl_recompute(dl_state *st)
{
    const int sync = st->rows[DL_SYNC] >= 0.5f, link = st->rows[DL_LINK] >= 0.5f;
    const double tone = (double)st->rows_s[DL_TONE], cut = (double)st->rows_s[DL_CUT], db = (double)st->rows_s[DL_LEVEL];
    for (int ch = 0; ch < 2; ++ch) {
        const int side = link ? 0 : ch;           /* linked, the left rows drive both sides */
        double seconds = (double)st->rows[side ? DL_LEN_R : DL_LEN_L] / 1000.0;
        if (sync) seconds = dl_musical(seconds, st->bpm);
        st->target[ch] = 1.0 + st->sr * seconds;
        st->aim.wet[ch] = (double)dl_unit(st->rows_s[side ? DL_WET_R : DL_WET_L], 0.6f);
        st->aim.feedback[ch] = fmin(0.95, (double)dl_unit(st->rows_s[side ? DL_FB_R : DL_FB_L], 0.1f));   /* at 1 the echoes add up and never fade */
    }
    /* exactly off at the ends of their rows */
    st->aim.bright = tone >= 14999.0 ? 1.0 : 1.0 - exp(-6.283185307179586 * tone / st->sr);
    st->aim.cut = cut <= 20.01 ? 0.0 : 1.0 - exp(-6.283185307179586 * cut / st->sr);
    st->aim.cross = (double)st->rows_s[DL_CROSS];
    st->aim.duck = (double)st->rows_s[DL_DUCK];
    st->aim.level = db == 0.0 ? 1.0 : pow(10.0, db / 20.0);
}

static void dl_settle(dl_state *st)
{
    for (int ch = 0; ch < 2; ++ch) { st->from[ch] = st->to[ch] = st->target[ch]; st->fade[ch] = 1.0; }
    st->now = st->aim;
    memset(&st->step, 0, sizeof st->step);
    st->dark[0] = st->dark[1] = st->deep[0] = st->deep[1] = st->loud = 0.0;
}

static size_t dl_size(float rate, const agm_files *files)
{
    double r = dl_rate_or_default(rate);
    size_t frames = dl_frames_for_rate(r);
    (void)files;
    return sizeof(dl_state) + frames * 2 * sizeof(float);
}

static int dl_open(void *me, float rate, const agm_files *files)
{
    dl_state *st = (dl_state *)me;
    double r = dl_rate_or_default(rate);
    size_t frames = dl_frames_for_rate(r);
    int i;
    (void)files;
    if (!st) return 0;
    memset(st, 0, sizeof(*st));
    st->sr = r;
    st->cap = frames;
    st->bpm = 120.0;
    st->fade_step = 1.0 / (0.030 * r);
    st->duck_up = 1.0 - exp(-1.0 / (0.010 * r));
    st->duck_down = 1.0 - exp(-1.0 / (0.250 * r));
    for (i = 0; i < DL_ROWS; ++i) {
        st->rows[i] = dl_defaults[i];
        st->rows_s[i] = dl_defaults[i];
    }
    dl_recompute(st);   /* (the ring needs no clearing: it comes as zeros, and `valid` says how much of it counts) */
    dl_settle(st);
    return 1;
}

static void dl_say(void *me, const agm_event *e)
{
    dl_state *st = (dl_state *)me;
    if (!st || !e) return;
    switch (e->what) {
    case AGM_KNOB:
        if (e->index >= 0 && e->index < DL_ROWS) {
            st->rows[e->index] = dl_clamp(e->v, dl_min[e->index], dl_max[e->index], dl_defaults[e->index]);
            if (!st->started) st->rows_s[e->index] = st->rows[e->index];
        }
        break;
    case AGM_TEMPO:
        st->bpm = (e->v == e->v && fabsf(e->v) <= 3.4028234e38f && e->v > 0.0f)
                ? fmax(5.0, (double)e->v) : 120.0;
        break;
    case AGM_QUIET:
        for (int i = 0; i < DL_ROWS; ++i) st->rows_s[i] = st->rows[i];
        dl_recompute(st);
        dl_settle(st);
        st->head = 0;
        st->valid = 0;
        memset(&st->face, 0, sizeof st->face);
        break;
    default:
        break;
    }
}

static double dl_read(const float *ring, const dl_state *st, int ch, double frames)
{
    size_t size = st->cap;
    size_t offset, index, next;
    double fraction, a, b;
    if (frames < 1.0) frames = 1.0;
    if (frames > (double)(size - 2)) frames = (double)(size - 2);
    offset = (size_t)frames;
    fraction = frames - (double)offset;
    index = st->head >= offset ? st->head - offset : st->head + size - offset;
    next = (index == 0 ? size : index) - 1;
    a = offset <= st->valid ? (double)ring[index * 2 + (size_t)ch] : 0.0;
    b = offset < st->valid ? (double)ring[next * 2 + (size_t)ch] : 0.0;
    return a + fraction * (b - a);
}

static double dl_tap(const float *ring, dl_state *st, int ch)
{
    double d;
    if (st->fade[ch] >= 1.0) {
        st->from[ch] = st->to[ch];
        if (st->target[ch] == st->to[ch]) return dl_read(ring, st, ch, st->to[ch]);
        st->to[ch] = st->target[ch];
        st->fade[ch] = 0.0;
    }
    st->fade[ch] = fmin(1.0, st->fade[ch] + st->fade_step);
    d = dl_read(ring, st, ch, st->from[ch]);
    return d + st->fade[ch] * (dl_read(ring, st, ch, st->to[ch]) - d);
}

static void dl_write(float *ring, dl_state *st, double left, double right)
{
    ring[st->head * 2] = dl_finite_sample(left);
    ring[st->head * 2 + 1] = dl_finite_sample(right);
    if (++st->head == st->cap) st->head = 0;
    if (st->valid < st->cap) ++st->valid;
}

static float dl_out(float raw, double y)
{
    if ((float)y == raw && fabsf(raw) <= DL_LIMIT) return raw;
    return dl_limit(dl_finite_sample(y));
}

static void dl_process_sample(dl_state *st, float *ring, float raw_l, float raw_r,
                              float *out_l, float *out_r)
{
    const double in[2] = { dl_finite_value((double)raw_l), dl_finite_value((double)raw_r) };
    const double playing = fmax(fabs(in[0]), fabs(in[1])), c = st->now.cross;
    double *now = (double *)&st->now, echo[2], back[2], step_back, both;
    const double *step = (const double *)&st->step;
    for (size_t k = 0; k < sizeof st->now / sizeof(double); ++k) now[k] += step[k];
    st->loud += (playing - st->loud) * (playing > st->loud ? st->duck_up : st->duck_down);
    /* while you play the echoes step back, up to 18 dB */
    step_back = 1.0;
    if (st->now.duck > 0.0) {
        double far = st->loud / (st->loud + 0.06);
        step_back = 1.0 / (1.0 + st->now.duck * 7.6 * far * far);
    }
    for (int ch = 0; ch < 2; ++ch) {
        double x = dl_tap(ring, st, ch);
        /* each time round the echo loses a little of its top and its bottom */
        st->dark[ch] += st->now.bright * (x - st->dark[ch]);
        x = st->dark[ch];
        st->deep[ch] += st->now.cut * (x - st->deep[ch]);
        x -= st->deep[ch];
        echo[ch] = x;
        back[ch] = st->now.feedback[ch] * x;
    }
    /* ping-pong: the playing enters on the left, and every echo comes back on the other side */
    both = 0.7071 * (in[0] + in[1]);
    dl_write(ring, st, in[0] + c * (both - in[0]) + back[0] + c * (back[1] - back[0]),
             (1.0 - c) * in[1] + back[1] + c * (back[0] - back[1]));
    *out_l = dl_out(raw_l, st->now.level * (in[0] + st->now.wet[0] * step_back * echo[0]));
    *out_r = dl_out(raw_r, st->now.level * (in[1] + st->now.wet[1] * step_back * echo[1]));
}

static void dl_scope(dl_state *st, const float *l, const float *r, int frames, float *view)
{
    float peak = 0.0f;
    int i, start = 0;
    for (i = 0; i + 4 <= frames; i += 4) {
        st->scope_x[st->scope_at] = 0.125f * (l[i] + l[i + 1] + l[i + 2] + l[i + 3] +
                                              r[i] + r[i + 1] + r[i + 2] + r[i + 3]);
        st->scope_at = (st->scope_at + 1) % DL_SCOPE_KEPT;
    }
#define DL_SCOPE_X(n) st->scope_x[(st->scope_at + (n)) % DL_SCOPE_KEPT]
    for (i = 1; i < DL_SCOPE_KEPT - 126 && !start; ++i)
        if (DL_SCOPE_X(i - 1) < 0.0f && DL_SCOPE_X(i) >= 0.0f) start = i;
    for (i = 0; i < 64; ++i) {
        float v = 4.0f * DL_SCOPE_X(start + 2 * i);
        view[i] = 0.5f + 0.5f * v / (1.0f + fabsf(v));
    }
    for (i = 0; i < DL_SCOPE_KEPT; ++i)
        if (fabsf(st->scope_x[i]) > peak) peak = fabsf(st->scope_x[i]);
    view[64] = peak > 0.25f ? 1.0f : 4.0f * peak;
    for (i = 65; i < AGM_VIEW; ++i) view[i] = 0.0f;
#undef DL_SCOPE_X
}

#include "face.h"

static void dl_render(void *me, const agm_io *io)
{
    dl_state *st = (dl_state *)me;
    float *ring;
    const float *in_l, *in_r;
    float *out_l, *out_r;
    int done = 0, frames;

    if (!st || !io) return;
    frames = io->frames;
    ring = dl_ring(st);
    in_l = io->in[0];
    in_r = io->in[1];
    out_l = io->out[0];
    out_r = io->out[1];
    if (!st->started) {
        for (int k = 0; k < DL_ROWS; ++k) st->rows_s[k] = st->rows[k];
        dl_recompute(st);
        dl_settle(st);
        st->started = 1;
    }

    while (done < frames) {
        const int n = AGM_STEP;
        const float w = 1.0f - expf(-(float)n / (0.020f * (float)st->sr));
        for (int k = 0; k < DL_ROWS; ++k) {
            const float gap = st->rows[k] - st->rows_s[k];
            st->rows_s[k] = fabsf(gap) <= 1e-6f * fmaxf(1.0f, fabsf(st->rows[k])) ? st->rows[k] : st->rows_s[k] + w * gap;
        }
        dl_recompute(st);
        for (size_t k = 0; k < sizeof st->now / sizeof(double); ++k)
            ((double *)&st->step)[k] = (((double *)&st->aim)[k] - ((double *)&st->now)[k]) / n;
        for (int i = done; i < done + n; ++i)
            dl_process_sample(st, ring, in_l[i], in_r[i], &out_l[i], &out_r[i]);
        st->now = st->aim;
        done += n;
    }

    if (io->light) for (int i = 0; i < AGM_SQUARES; ++i) io->light[i] = 0.0f;
    if (io->view) { dl_scope(st, out_l, out_r, frames, io->view); dl_look(st, io); }
}

AGM_EXPORT(atelier_eff_simple_delay) = {
    sizeof(agm_module), AGM_ABI, "atelier.eff.simple-delay",
    dl_size, dl_open, 0, dl_say, dl_render, 0, 0, 0
};
