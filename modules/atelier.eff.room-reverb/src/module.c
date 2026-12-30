/* Room Reverb effect module for the Atelier module kit (agm.h, ABI 1).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 * Clean-room stereo room reverb: pre-delay, 8 damped combs per side, 4 allpasses per side,
 * mid/side step and dry + 3*mix*wet. No externals; all state lives in the copy. */
#include <math.h>
#include <string.h>
#include "agm.h"

#define RV_ROWS 4
#define RV_LIMIT 15.999f
#define RV_SCOPE_KEPT 256
#define RV_MAX_PRE 19202
#define RV_MAX_COMB 7200
#define RV_MAX_ALLPASS 2600

enum { RV_DELAY = 0, RV_SIZE = 1, RV_DAMPING = 2, RV_MIX = 3 };

typedef struct {
    float line[RV_MAX_COMB];
    int len, head;
    float last;
} rv_comb;

typedef struct {
    float line[RV_MAX_ALLPASS];
    int len, head;
} rv_allpass;

typedef struct {
    double rate;
    int started;
    float rows[RV_ROWS];
    float rows_s[RV_ROWS];
    int pre_size;
    int pre_from, pre_to;      /* frames: fades from one read place to the other */
    double pre_fade;           /* 0 to 1 */
    int pre_head_l, pre_head_r;
    float pre_l[RV_MAX_PRE];
    float pre_r[RV_MAX_PRE];
    rv_comb comb_l[8], comb_r[8];
    rv_allpass ap_l[4], ap_r[4];
    double feedback;
    double damping_gain;
    double mix;
    float scope_x[RV_SCOPE_KEPT];
    int scope_at;
} rv_state;

static const float rv_defaults[RV_ROWS] = { 15.0f, 0.1f, 0.7f, 0.25f };
static const float rv_min[RV_ROWS] = { 0.0f, 0.0f, 0.0f, 0.0f };
static const float rv_max[RV_ROWS] = { 100.0f, 1.0f, 1.0f, 1.0f };
static const int rv_comb_bases[8] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
static const int rv_allpass_bases[4] = { 556, 441, 341, 225 };

static float rv_clamp(float v, float lo, float hi)
{
    if (!(v == v)) return lo;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static double rv_clampd(double v, double lo, double hi)
{
    if (!(v == v)) return lo;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static double rv_finite_value(float v)
{
    if (!(v == v)) return 0.0;
    if (v > 3.4028234e38f) return 0.0;
    if (v < -3.4028234e38f) return 0.0;
    return (double)v;
}

static float rv_finite_sample(double v)
{
    if (!(v == v)) return 0.0f;
    if (v > 3.4028234e38) return 3.4028234e38f;
    if (v < -3.4028234e38) return -3.4028234e38f;
    return (float)v;
}

static float rv_limit(float v)
{
    if (!(v == v)) return 0.0f;
    if (v > RV_LIMIT) return RV_LIMIT;
    if (v < -RV_LIMIT) return -RV_LIMIT;
    return v;
}

static void rv_recompute(rv_state *st)
{
    double size = rv_clampd((double)st->rows_s[RV_SIZE], 0.0, 1.0);
    double damping = rv_clampd((double)st->rows_s[RV_DAMPING], 0.0, 1.0);
    double mix = rv_clampd((double)st->rows_s[RV_MIX], 0.0, 1.0);
    st->feedback = 0.7 + 0.28 * size;
    st->damping_gain = 0.4 * damping;
    st->mix = mix;
}

/* where the pre-delay reads for the knob as it stands */
static int rv_pre_frames(const rv_state *st)
{
    int frames = 1 + (int)floor(rv_clampd((double)st->rows[RV_DELAY] / 1000.0, 0.0, 0.1) * st->rate);
    return frames > st->pre_size ? st->pre_size : frames;
}

static void rv_pre_snap(rv_state *st)
{
    st->pre_from = st->pre_to = rv_pre_frames(st);
    st->pre_fade = 1.0;
}

static size_t rv_size(float rate, const agm_files *files)
{
    (void)rate; (void)files;
    return sizeof(rv_state);
}

static int rv_open(void *me, float rate, const agm_files *files)
{
    rv_state *st = (rv_state *)me;
    int i;
    (void)files;
    if (!st) return 0;
    memset(st, 0, sizeof(*st));
    if (!(rate == rate) || rate < 8000.0f || rate > 192000.0f) rate = 48000.0f;
    st->rate = (double)rate;
    st->pre_size = 1 + (int)floor(0.1 * st->rate);
    if (st->pre_size < 2) st->pre_size = 2;
    if (st->pre_size > RV_MAX_PRE - 1) st->pre_size = RV_MAX_PRE - 1;
    for (i = 0; i < 8; ++i) {
        int len_l = (int)floor(st->rate * (double)rv_comb_bases[i] / 44100.0);
        int len_r = (int)floor(st->rate * (double)(rv_comb_bases[i] + 23) / 44100.0);
        if (len_l < 1) len_l = 1;
        if (len_r < 1) len_r = 1;
        if (len_l > RV_MAX_COMB) len_l = RV_MAX_COMB;
        if (len_r > RV_MAX_COMB) len_r = RV_MAX_COMB;
        st->comb_l[i].len = len_l;
        st->comb_r[i].len = len_r;
    }
    for (i = 0; i < 4; ++i) {
        int len_l = (int)floor(st->rate * (double)rv_allpass_bases[i] / 44100.0);
        int len_r = (int)floor(st->rate * (double)(rv_allpass_bases[i] + 23) / 44100.0);
        if (len_l < 1) len_l = 1;
        if (len_r < 1) len_r = 1;
        if (len_l > RV_MAX_ALLPASS) len_l = RV_MAX_ALLPASS;
        if (len_r > RV_MAX_ALLPASS) len_r = RV_MAX_ALLPASS;
        st->ap_l[i].len = len_l;
        st->ap_r[i].len = len_r;
    }
    for (i = 0; i < RV_ROWS; ++i) {
        st->rows[i] = rv_defaults[i];
        st->rows_s[i] = rv_defaults[i];
    }
    rv_recompute(st);
    rv_pre_snap(st);
    return 1;
}

static void rv_say(void *me, const agm_event *e)
{
    rv_state *st = (rv_state *)me;
    if (!st || !e) return;
    switch (e->what) {
    case AGM_KNOB:
        if (e->index >= 0 && e->index < RV_ROWS) {
            st->rows[e->index] = rv_clamp(e->v, rv_min[e->index], rv_max[e->index]);
            if (!st->started) st->rows_s[e->index] = st->rows[e->index];
        }
        break;
    case AGM_QUIET:
        for (int i = 0; i < RV_ROWS; ++i) st->rows_s[i] = st->rows[i];
        rv_recompute(st);
        rv_pre_snap(st);
        memset(st->pre_l, 0, sizeof(st->pre_l));
        memset(st->pre_r, 0, sizeof(st->pre_r));
        st->pre_head_l = st->pre_head_r = 0;
        for (int i = 0; i < 8; ++i) {
            memset(st->comb_l[i].line, 0, (size_t)st->comb_l[i].len * sizeof(float));
            memset(st->comb_r[i].line, 0, (size_t)st->comb_r[i].len * sizeof(float));
            st->comb_l[i].head = 0;
            st->comb_r[i].head = 0;
            st->comb_l[i].last = 0.0f;
            st->comb_r[i].last = 0.0f;
        }
        for (int i = 0; i < 4; ++i) {
            memset(st->ap_l[i].line, 0, (size_t)st->ap_l[i].len * sizeof(float));
            memset(st->ap_r[i].line, 0, (size_t)st->ap_r[i].len * sizeof(float));
            st->ap_l[i].head = 0;
            st->ap_r[i].head = 0;
        }
        break;
    default:
        break;
    }
}

static double rv_pre_run(rv_state *st, double in, int ch)
{
    int size = st->pre_size;
    float *buf = ch ? st->pre_r : st->pre_l;
    int *head = ch ? &st->pre_head_r : &st->pre_head_l;
    double out = (double)buf[(*head + size - st->pre_to) % size];
    if (st->pre_fade < 1.0) {
        double from = (double)buf[(*head + size - st->pre_from) % size];
        out = from + st->pre_fade * (out - from);
    }
    buf[*head] = rv_finite_sample(in);
    *head = (*head + 1) % size;
    return out;
}

static double rv_comb_run(rv_comb *c, double in, double feedback, double damping)
{
    double out = (double)c->line[c->head];
    double last = damping * (double)c->last + (1.0 - damping) * out;
    c->last = rv_finite_sample(last);
    c->line[c->head] = rv_finite_sample(in + feedback * last);
    if (++c->head >= c->len) c->head = 0;
    return out;
}

static double rv_ap_run(rv_allpass *a, double in)
{
    double out = (double)a->line[a->head];
    a->line[a->head] = rv_finite_sample(in + 0.5 * out);
    if (++a->head >= a->len) a->head = 0;
    return rv_finite_sample(out - in);
}

static void rv_process_sample(rv_state *st, float raw_l, float raw_r, float *out_l, float *out_r)
{
    double dry_l = rv_finite_value(raw_l);
    double dry_r = rv_finite_value(raw_r);
    double dl = rv_pre_run(st, dry_l, 0);
    double dr = rv_pre_run(st, dry_r, 1);
    if (st->pre_fade < 1.0) st->pre_fade += 1.0 / (0.020 * st->rate);
    double comb_in = (dl + dr) * 0.015;
    double wet_l = 0.0, wet_r = 0.0;
    double mid, side, out_lv, out_rv;
    for (int i = 0; i < 8; ++i) {
        wet_l += rv_comb_run(&st->comb_l[i], comb_in, st->feedback, st->damping_gain);
        wet_r += rv_comb_run(&st->comb_r[i], comb_in, st->feedback, st->damping_gain);
    }
    for (int i = 0; i < 4; ++i) {
        wet_l = rv_ap_run(&st->ap_l[i], wet_l);
        wet_r = rv_ap_run(&st->ap_r[i], wet_r);
    }
    mid = 0.5 * (wet_l + wet_r);
    side = 0.5 * (wet_l - wet_r);
    wet_l = mid + side;
    wet_r = mid - side;
    if (st->mix == 0.0) {
        out_lv = dry_l;
        out_rv = dry_r;
        *out_l = (raw_l == raw_l && fabsf(raw_l) <= RV_LIMIT) ? raw_l : rv_limit(rv_finite_sample(out_lv));
        *out_r = (raw_r == raw_r && fabsf(raw_r) <= RV_LIMIT) ? raw_r : rv_limit(rv_finite_sample(out_rv));
    } else {
        out_lv = dry_l + 3.0 * st->mix * wet_l;
        out_rv = dry_r + 3.0 * st->mix * wet_r;
        *out_l = rv_limit(rv_finite_sample(out_lv));
        *out_r = rv_limit(rv_finite_sample(out_rv));
    }
}

static void rv_scope(rv_state *st, const float *l, const float *r, int frames, float *view)
{
    float peak = 0.0f;
    int i, start = 0;
    for (i = 0; i + 4 <= frames; i += 4) {
        st->scope_x[st->scope_at] = 0.125f * (l[i] + l[i + 1] + l[i + 2] + l[i + 3] +
                                              r[i] + r[i + 1] + r[i + 2] + r[i + 3]);
        st->scope_at = (st->scope_at + 1) % RV_SCOPE_KEPT;
    }
#define RV_SCOPE_X(n) st->scope_x[(st->scope_at + (n)) % RV_SCOPE_KEPT]
    for (i = 1; i < RV_SCOPE_KEPT - 126 && !start; ++i)
        if (RV_SCOPE_X(i - 1) < 0.0f && RV_SCOPE_X(i) >= 0.0f) start = i;
    for (i = 0; i < 64; ++i) {
        float v = 4.0f * RV_SCOPE_X(start + 2 * i);
        view[i] = 0.5f + 0.5f * v / (1.0f + fabsf(v));
    }
    for (i = 0; i < RV_SCOPE_KEPT; ++i)
        if (fabsf(st->scope_x[i]) > peak) peak = fabsf(st->scope_x[i]);
    view[64] = peak > 0.25f ? 1.0f : 4.0f * peak;
    for (i = 65; i < AGM_VIEW; ++i) view[i] = 0.0f;
#undef RV_SCOPE_X
}

static void rv_render(void *me, const agm_io *io)
{
    rv_state *st = (rv_state *)me;
    const float *in_l, *in_r;
    float *out_l, *out_r;
    int done = 0, frames;

    if (!st || !io) return;
    frames = io->frames;
    in_l = io->in[0];
    in_r = io->in[1];
    out_l = io->out[0];
    out_r = io->out[1];
    if (!st->started) {
        for (int k = 0; k < RV_ROWS; ++k) st->rows_s[k] = st->rows[k];
        rv_recompute(st);
        rv_pre_snap(st);
        st->started = 1;
    }

    while (done < frames) {
        int n = frames - done;
        if (n > AGM_STEP) n = AGM_STEP;
        {
            double w = 1.0 - exp(-(double)n / (0.020 * st->rate));
            for (int k = 0; k < RV_ROWS; ++k)
                st->rows_s[k] = (float)(st->rows_s[k] + w * ((double)st->rows[k] - (double)st->rows_s[k]));
            rv_recompute(st);
        }
        if (st->pre_fade >= 1.0) {   /* the last move is done: the next may begin */
            int to = rv_pre_frames(st);
            st->pre_from = st->pre_to;
            if (to != st->pre_to) { st->pre_to = to; st->pre_fade = 0.0; }
        }
        for (int sy = 0; sy < n; ++sy) {
            int i = done + sy;
            rv_process_sample(st, in_l[i], in_r[i], &out_l[i], &out_r[i]);
        }
        done += n;
    }

    if (io->light) for (int i = 0; i < AGM_SQUARES; ++i) io->light[i] = 0.0f;
    if (io->view) rv_scope(st, out_l, out_r, frames, io->view);
}

AGM_EXPORT(atelier_eff_room_reverb) = {
    sizeof(agm_module), AGM_ABI, "atelier.eff.room-reverb",
    rv_size, rv_open, 0, rv_say, rv_render, 0, 0, 0
};
