/* Simple Delay effect module for the Atelier module kit (agm.h, ABI 1).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 * Stereo delay with free (0..2 s) or tempo-synced beat lengths, left/right feedback and wet
 * levels, and a link switch. Its laws follow EffectRack.cpp (DelayState / ClockedDelay and
 * DelayLine) from TROPIC, part of Solstice (MIT, Copyright (c) 2026 Ahmed Sabbour), with our
 * fixes; link=0 uses independent left/right sides as the module format intends. No externals;
 * all state lives in the copy, with the delay ring stored after the header. */
#include <math.h>
#include <stddef.h>
#include <string.h>
#include "agm.h"

#define DL_ROWS 8
#define DL_LIMIT 15.999f
#define DL_SCOPE_KEPT 256
#define DL_MIN_TEMPO 30.0

enum {
    DL_LEN_L = 0, DL_FB_L = 1, DL_WET_L = 2,
    DL_LEN_R = 3, DL_FB_R = 4, DL_WET_R = 5,
    DL_SYNC = 6, DL_LINK = 7
};

typedef struct {
    double sr;
    int started;
    float rows[DL_ROWS];
    float rows_s[DL_ROWS];
    double bpm;
    double target[2];
    double from[2], to[2], fade[2], fade_step;   /* the place read from moves by a fade of 20 ms, one move at a time */
    double wet[2];
    double feedback[2];
    size_t cap;
    size_t head;
    size_t valid;
    float scope_x[DL_SCOPE_KEPT];
    int scope_at;
} dl_state;

static const float dl_defaults[DL_ROWS] = { 500.0f, 0.1f, 0.6f, 500.0f, 0.1f, 0.6f, 0.0f, 1.0f };
static const float dl_min[DL_ROWS] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
static const float dl_max[DL_ROWS] = { 2000.0f, 1.0f, 1.0f, 2000.0f, 1.0f, 1.0f, 1.0f, 1.0f };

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

static double dl_delay_beats(double raw)
{
    static const double third[3] = { 1.0, 4.0 / 3.0, 1.5 };
    int step = (int)nearbyint(28.0 * raw);
    int stop = 28 - step;
    if (step == 0) return 0.0;
    return 16.0 * exp2(-ceil((double)stop / 3.0)) * third[(3 - stop % 3) % 3];
}

static size_t dl_frames_for_rate(double rate)
{
    double max_seconds = 2.0;
    double sync_seconds = dl_delay_beats(1.0) * 60.0 / DL_MIN_TEMPO;
    size_t frames;
    if (sync_seconds > max_seconds) max_seconds = sync_seconds;
    frames = (size_t)ceil(rate * max_seconds) + 3;
    if (frames < 3) frames = 3;
    if (frames > 12288003u) frames = 12288003u;
    return frames;
}

static float *dl_ring(dl_state *st)
{
    return (float *)((unsigned char *)st + sizeof(dl_state));
}

static void dl_recompute(dl_state *st)
{
    int sync = dl_unit(st->rows_s[DL_SYNC], 0.0f) >= 0.5f;
    int link = dl_unit(st->rows_s[DL_LINK], 1.0f) >= 0.5f;
    for (int ch = 0; ch < 2; ++ch) {
        int side = link ? 1 : ch;
        float len_ms = (side == 0) ? st->rows_s[DL_LEN_L] : st->rows_s[DL_LEN_R];
        float fb = (side == 0) ? st->rows_s[DL_FB_L] : st->rows_s[DL_FB_R];
        float wet = (side == 0) ? st->rows_s[DL_WET_L] : st->rows_s[DL_WET_R];
        double raw = (double)dl_clamp(len_ms, 0.0f, 2000.0f, 500.0f) / 2000.0;
        double seconds = sync ? dl_delay_beats(raw) * 60.0 / st->bpm : 2.0 * raw;
        st->target[ch] = 1.0 + st->sr * seconds;
        st->wet[ch] = (double)dl_unit(wet, 0.6f);
        st->feedback[ch] = fmin(0.95, (double)dl_unit(fb, 0.1f));   /* at 1 the echoes add up and never fade */
    }
}

static void dl_settle(dl_state *st)
{
    for (int ch = 0; ch < 2; ++ch) { st->from[ch] = st->to[ch] = st->target[ch]; st->fade[ch] = 1.0; }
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
    st->fade_step = 1.0 / (0.020 * r);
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
                ? fmax(DL_MIN_TEMPO, (double)e->v) : 120.0;
        break;
    case AGM_QUIET:
        for (int i = 0; i < DL_ROWS; ++i) st->rows_s[i] = st->rows[i];
        dl_recompute(st);
        dl_settle(st);
        st->head = 0;
        st->valid = 0;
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

static float dl_sample_out(double wet, double dry_in, double delayed, float raw)
{
    if (wet == 0.0) {
        if (raw == raw && fabsf(raw) <= DL_LIMIT) return raw;
        return dl_limit(dl_finite_sample(dry_in));
    }
    return dl_limit(dl_finite_sample(dry_in + wet * delayed));
}

static void dl_process_sample(dl_state *st, float *ring, float raw_l, float raw_r,
                              float *out_l, float *out_r)
{
    double in_l = dl_finite_value((double)raw_l);
    double in_r = dl_finite_value((double)raw_r);
    double d_l = dl_tap(ring, st, 0);
    double d_r = dl_tap(ring, st, 1);
    dl_write(ring, st, in_l + st->feedback[0] * d_l, in_r + st->feedback[1] * d_r);
    *out_l = dl_sample_out(st->wet[0], in_l, d_l, raw_l);
    *out_r = dl_sample_out(st->wet[1], in_r, d_r, raw_r);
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
        int n = frames - done;
        if (n > AGM_STEP) n = AGM_STEP;
        {
            double w = 1.0 - exp(-(double)n / (0.020 * st->sr));
            for (int k = 0; k < DL_ROWS; ++k)
                st->rows_s[k] = k == DL_LEN_L || k == DL_LEN_R || k == DL_SYNC || k == DL_LINK ? st->rows[k]   /* (the fade is theirs) */
                    : (float)(st->rows_s[k] + w * ((double)st->rows[k] - (double)st->rows_s[k]));
            dl_recompute(st);
        }
        for (int sy = 0; sy < n; ++sy) {
            int i = done + sy;
            dl_process_sample(st, ring, in_l[i], in_r[i], &out_l[i], &out_r[i]);
        }
        done += n;
    }

    if (io->light) for (int i = 0; i < AGM_SQUARES; ++i) io->light[i] = 0.0f;
    if (io->view) dl_scope(st, out_l, out_r, frames, io->view);
}

AGM_EXPORT(atelier_eff_simple_delay) = {
    sizeof(agm_module), AGM_ABI, "atelier.eff.simple-delay",
    dl_size, dl_open, 0, dl_say, dl_render, 0, 0, 0
};
