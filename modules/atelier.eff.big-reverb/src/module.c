/* Big Reverb effect module for the Atelier module kit (agm.h, ABI 1).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 * Stereo big reverb: 16 early reflections on a pre-delay/size line, four animated allpass
 * diffusers, a late feedback loop with low/high shelf damping and stereo width. Its laws and
 * constants follow BigReverbState, ReverbDelayLine and ReverbDiffuser from EffectRack.cpp in
 * TROPIC, part of Solstice (MIT, Copyright (c) 2026 Ahmed Sabbour), with our fixes, re-expressed
 * with real row units. No externals; early lines and diffuser histories live in the copy. */
#include <math.h>
#include <stddef.h>
#include <string.h>
#include "agm.h"

#define BR_ROWS 10
#define BR_LIMIT 15.999f
#define BR_SCOPE_KEPT 256
#define BR_TWO_PI 6.28318530717958647692
#define BR_BUTTERWORTH 0.70710678118654752

enum {
    BR_SIZE = 0, BR_DECAY = 1, BR_DENSITY = 2, BR_DAMPGAIN = 3, BR_DAMPFREQ = 4,
    BR_PREDELAY = 5, BR_EARLY = 6, BR_LATE = 7, BR_WIDTH = 8, BR_MIX = 9
};

typedef struct {
    double b0, b1, b2, a1, a2;
} br_biquad;

typedef struct {
    double z1, z2;
} br_hist;

typedef struct {
    double left, right, left_target, right_target;
    double gain;
} br_reflection;

typedef struct {
    double sr;
    int started;
    int dirty;
    float rows[BR_ROWS];
    double rows_s[BR_ROWS];
    double dry_wet, width, early_gain, decay, base_late_gain, late_gain;
    double damping_angle, room, pre_delay, damping_gain, diffusion;
    float return_l, return_r, late_return;
    unsigned int head;
    br_biquad low_shelf, high_shelf;
    br_hist low_hist[2], high_hist[2];
    br_reflection reflections[16];
    size_t early_cap, early_off[2], early_index[2];
    size_t diff_cap[4], diff_off[4];
    double diff_len[4], diff_phase[4], diff_initial[4], diff_step[4];
    double diff_target[4][2], diff_delay[4][2], diff_out[4];
    size_t ring_floats;
    double refl_coeff;
    float scope_x[BR_SCOPE_KEPT];
    int scope_at;
} br_state;

static const float br_defaults[BR_ROWS] = {
    50.0f, 70.0f, 14.0f, -6.4f, 12363.8f, 13.15711f, 75.0f, 75.0f, 60.0f, 0.4f
};
static const float br_min[BR_ROWS] = {
    0.0f, 0.0f, 0.0f, -24.0f, 500.0f, 0.1f, 0.0f, 0.0f, 0.0f, 0.0f
};
static const float br_max[BR_ROWS] = {
    100.0f, 100.0f, 100.0f, -2.0f, 20000.0f, 120.0f, 100.0f, 100.0f, 100.0f, 1.0f
};

static float br_clamp(float v, float lo, float hi, float fallback)
{
    if (!(v == v)) return fallback;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static double br_clean(double v)
{
    double a = fabs(v);
    if (a >= 1.0e-30 && a <= 1.7976931348623157e308) return v;
    return 0.0;
}

static double br_finite_value(double v)
{
    if (!(fabs(v) <= 1.7976931348623157e308)) return 0.0;
    return v;
}

static float br_finite_sample(double v)
{
    double lim = 3.4028234e38;
    v = br_finite_value(v);
    if (v > lim) return 3.4028234e38f;
    if (v < -lim) return -3.4028234e38f;
    return (float)v;
}

static float br_limit(float v)
{
    if (!(v == v)) return 0.0f;
    if (v > BR_LIMIT) return BR_LIMIT;
    if (v < -BR_LIMIT) return -BR_LIMIT;
    return v;
}

static double br_rate_or_default(float rate)
{
    if (!(rate == rate) || rate < 8000.0f || rate > 192000.0f) return 48000.0;
    return (double)rate;
}

static double br_frequency_angle(double freq, double sr)
{
    return BR_TWO_PI * fmin(freq / sr, 0.45);
}

static br_biquad br_make_shelf(int high, double w, double q, double gain_db)
{
    br_biquad f;
    double bounded_q = fmax(0.1, q);
    double cosine = cos(w);
    double sine = sin(w);
    double gain = gain_db == 0.0 ? 1.0 : pow(10.0, gain_db / 40.0);
    double alpha = sine / (2.0 * bounded_q);
    double root = 2.0 * sqrt(gain) * alpha;
    double b0, b1, b2, a0, a1, a2, scale;
    if (high) {
        b0 = gain * ((gain + 1.0) + (gain - 1.0) * cosine + root);
        b1 = -2.0 * gain * ((gain - 1.0) + (gain + 1.0) * cosine);
        b2 = gain * ((gain + 1.0) + (gain - 1.0) * cosine - root);
        a0 = (gain + 1.0) - (gain - 1.0) * cosine + root;
        a1 = 2.0 * ((gain - 1.0) - (gain + 1.0) * cosine);
        a2 = (gain + 1.0) - (gain - 1.0) * cosine - root;
    } else {
        b0 = gain * ((gain + 1.0) - (gain - 1.0) * cosine + root);
        b1 = 2.0 * gain * ((gain - 1.0) - (gain + 1.0) * cosine);
        b2 = gain * ((gain + 1.0) - (gain - 1.0) * cosine - root);
        a0 = (gain + 1.0) + (gain - 1.0) * cosine + root;
        a1 = -2.0 * ((gain - 1.0) + (gain + 1.0) * cosine);
        a2 = (gain + 1.0) + (gain - 1.0) * cosine - root;
    }
    scale = 1.0 / a0;
    f.b0 = b0 * scale;
    f.b1 = b1 * scale;
    f.b2 = b2 * scale;
    f.a1 = a1 * scale;
    f.a2 = a2 * scale;
    return f;
}

static double br_biquad_run(const br_biquad *f, double input, br_hist *h)
{
    double output = f->b0 * input + h->z1;
    h->z1 = br_clean(f->b1 * input - f->a1 * output + h->z2);
    h->z2 = br_clean(f->b2 * input - f->a2 * output);
    return output;
}

static size_t br_next_cap(size_t need)
{
    size_t cap = 4;
    while (cap < need) cap <<= 1;
    return cap;
}

static size_t br_early_frames(double rate)
{
    double frames = (0.12 + 486.4 / 882.0) * rate;
    size_t n = (size_t)frames + 1;
    return n < 1 ? 1 : n;
}

static size_t br_diff_frames(double rate, int i)
{
    static const double lengths[4] = { 5.5, 8.0, 6.0, 7.5 };
    double max_frames = 300.0 * lengths[i] * (rate / 44100.0);
    size_t need = (size_t)(1.6 * max_frames) + 2;
    return br_next_cap(need);
}

static size_t br_layout(double rate, size_t *early_out, size_t *diff_out)
{
    size_t early = br_early_frames(rate);
    size_t total = 2 * early;
    for (int i = 0; i < 4; ++i) {
        size_t cap = br_diff_frames(rate, i);
        if (diff_out) diff_out[i] = cap;
        total += cap * 3;
    }
    if (early_out) *early_out = early;
    return total;
}

static float *br_ring(br_state *st)
{
    return (float *)((unsigned char *)st + sizeof(br_state));
}

static double br_early_process(br_state *st, float *ring, int line, double input)
{
    size_t cap = st->early_cap;
    size_t idx = st->early_index[line];
    float *data = ring + st->early_off[line];
    double output = (double)data[idx];
    data[idx] = br_finite_sample(input);
    if (++idx >= cap) idx = 0;
    st->early_index[line] = idx;
    return output;
}

static double br_early_tap(const br_state *st, const float *ring, int line, double offset)
{
    size_t cap = st->early_cap;
    const float *data = ring + st->early_off[line];
    double distance = offset < (double)(cap - 1) ? offset : (double)(cap - 1);
    size_t d0, d1, r0, r1;
    double frac, a, b;
    if (distance < 0.0) distance = 0.0;
    d0 = (size_t)distance;
    frac = distance - (double)d0;
    d1 = d0 + 1;
    if (d1 > cap - 1) d1 = cap - 1;
    r0 = st->early_index[line] + cap - d0 - 1;
    r1 = st->early_index[line] + cap - d1 - 1;
    a = (double)data[r0 % cap];
    b = (double)data[r1 % cap];
    return a + frac * (b - a);
}

static void br_stage_update_targets(br_state *st, int i)
{
    double angle = st->diff_phase[i] * BR_TWO_PI;
    double length = st->diff_len[i];
    st->diff_target[i][0] = length * (1.0 + 0.01 * sin(angle));
    st->diff_target[i][1] = length * 1.3 * (1.0 + 0.01 * cos(angle));
}

static void br_stage_set_length(br_state *st, int i, double frames)
{
    st->diff_len[i] = fmax(2.0, frames);
    br_stage_update_targets(st, i);
}

static void br_stage_advance(br_state *st, int i)
{
    st->diff_phase[i] += st->diff_step[i];
    if (st->diff_phase[i] >= 1.0) st->diff_phase[i] -= 1.0;
}

static double br_stage_read(const br_state *st, const float *ring, int i, int line, double delay)
{
    size_t cap = st->diff_cap[i];
    size_t mask = cap - 1;
    const float *hist = ring + st->diff_off[i];
    double position = (double)st->head - delay;
    size_t index;
    double fraction, first;
    if (position < 0.0) position += 65536.0;
    index = (size_t)position;
    fraction = position - (double)index;
    first = (double)hist[(index & mask) * 3 + (size_t)line];
    return first + fraction * ((double)hist[((index + 1) & mask) * 3 + (size_t)line] - first);
}

static double br_stage_process(br_state *st, float *ring, int i, double input, double gain)
{
    size_t cap = st->diff_cap[i];
    size_t mask = cap - 1;
    float *write = ring + st->diff_off[i] + (st->head & mask) * 3;
    double chain = input;
    for (int line = 0; line < 2; ++line) {
        st->diff_delay[i][line] += (st->diff_target[i][line] - st->diff_delay[i][line]) / 64.0;
        double output = br_stage_read(st, ring, i, line, st->diff_delay[i][line]) - gain * chain;
        write[line] = br_finite_sample(chain + gain * output);
        chain = output;
    }
    write[2] = br_finite_sample(chain);
    br_stage_advance(st, i);
    if ((st->head % 512u) == 511u) br_stage_update_targets(st, i);
    {
        double target = st->diff_len[i] * 1.6;
        st->diff_out[i] += (target - st->diff_out[i]) / 64.0;
        if (fabs(target - st->diff_out[i]) < 1e-3) st->diff_out[i] = target;
    }
    return br_stage_read(st, ring, i, 2, st->diff_out[i]);
}

static double br_room_length(const br_state *st)
{
    return (30.0 + 270.0 * st->room) * (st->sr / 44100.0);
}

static void br_set_reflections(br_state *st)
{
    static const double distances[16] = {
        200.0, 316.0, 350.0, 386.0, 400.0, 430.0, 436.0, 448.0,
        455.0, 456.0, 464.0, 468.0, 469.0, 476.0, 483.0, 486.4
    };
    static const int offsets[16] = {
        16, -16, 16, -16, 16, 16, -16, 16, 16, -16, 16, -16, 16, -16, -16, -16
    };
    double start = 0.0001 + 0.1199 * st->pre_delay * st->pre_delay;
    double travel = (0.05 + 0.95 * st->room) / 882.0;
    for (int i = 0; i < 16; ++i) {
        double time = start + distances[i] * travel;
        st->reflections[i].left_target = (double)(size_t)(time * st->sr);
        st->reflections[i].right_target =
            (double)(size_t)((time + (double)offsets[i] * travel) * st->sr);
        st->reflections[i].gain = (1.0 + st->decay - time) / 48.0;
    }
}

static void br_recompute(br_state *st)
{
    static const double lengths[4] = { 5.5, 8.0, 6.0, 7.5 };
    double room = (double)br_clamp((float)st->rows_s[BR_SIZE], 0.0f, 100.0f, 50.0f) / 100.0;
    double decay = (double)br_clamp((float)st->rows_s[BR_DECAY], 0.0f, 100.0f, 70.0f) / 100.0;
    double density = (double)br_clamp((float)st->rows_s[BR_DENSITY], 0.0f, 100.0f, 14.0f) / 100.0;
    double damp_db = (double)br_clamp((float)st->rows_s[BR_DAMPGAIN], -24.0f, -2.0f, -6.4f);
    double damp_hz = (double)br_clamp((float)st->rows_s[BR_DAMPFREQ], 500.0f, 20000.0f, 12363.8f);
    double pre_ms = (double)br_clamp((float)st->rows_s[BR_PREDELAY], 0.1f, 120.0f, 13.15711f);
    double early_pct = (double)br_clamp((float)st->rows_s[BR_EARLY], 0.0f, 100.0f, 75.0f);
    double late_pct = (double)br_clamp((float)st->rows_s[BR_LATE], 0.0f, 100.0f, 75.0f);
    double width_pct = (double)br_clamp((float)st->rows_s[BR_WIDTH], 0.0f, 100.0f, 60.0f);
    double mix = (double)br_clamp((float)st->rows_s[BR_MIX], 0.0f, 1.0f, 0.4f);
    double pre_sq = (pre_ms / 1000.0 - 0.0001) / 0.1199;
    double scale;
    if (pre_sq < 0.0) pre_sq = 0.0;
    if (pre_sq > 1.0) pre_sq = 1.0;

    st->room = room;
    st->decay = fmin(0.98, decay);   /* at 1 what is in the loop would never fade */
    st->pre_delay = sqrt(pre_sq);
    st->damping_gain = damp_db;
    st->diffusion = 0.3 + 0.4 * density;
    st->damping_angle = br_frequency_angle(damp_hz, st->sr);
    st->high_shelf = br_make_shelf(1, st->damping_angle, BR_BUTTERWORTH, damp_db);
    st->early_gain = 1.5 * early_pct / 100.0;
    st->base_late_gain = late_pct / 100.0;
    scale = 0.5 * (1.0 + st->diffusion * st->diffusion);
    st->late_gain = st->base_late_gain * scale * scale;
    st->width = width_pct / 100.0;
    st->dry_wet = mix;
    br_set_reflections(st);
    for (int i = 0; i < 4; ++i)
        br_stage_set_length(st, i, br_room_length(st) * lengths[i]);
}

static void br_prepare_stages(br_state *st)
{
    static const double lengths[4] = { 5.5, 8.0, 6.0, 7.5 };
    static const double rates_hz[4] = { 0.9, 0.90059114, 0.92497855, 1.00598563 };
    for (int i = 0; i < 4; ++i) {
        st->diff_len[i] = fmax(2.0, br_room_length(st) * lengths[i]);
        st->diff_step[i] = rates_hz[i] / st->sr;
        st->diff_phase[i] = 0.0;
        for (int k = 0; k < 512; ++k) br_stage_advance(st, i);
        st->diff_initial[i] = st->diff_phase[i];
        br_stage_update_targets(st, i);
        st->diff_delay[i][0] = st->diff_target[i][0];
        st->diff_delay[i][1] = st->diff_target[i][1];
        st->diff_out[i] = st->diff_len[i] * 1.6;
    }
}

static double br_feedback(br_state *st, double input, int path)
{
    double low = br_biquad_run(&st->low_shelf, input, &st->low_hist[path]);
    double high = br_biquad_run(&st->high_shelf, low, &st->high_hist[path]);
    return (double)br_finite_sample(st->decay * st->decay * high);
}

static void br_reset_state(br_state *st)
{
    float *ring = br_ring(st);
    memset(ring, 0, st->ring_floats * sizeof(float));
    st->return_l = 0.0f;
    st->return_r = 0.0f;
    st->late_return = 0.0f;
    st->head = 0;
    st->early_index[0] = st->early_index[1] = 0;
    st->low_hist[0] = st->low_hist[1] = (br_hist){ 0.0, 0.0 };
    st->high_hist[0] = st->high_hist[1] = (br_hist){ 0.0, 0.0 };
    for (int i = 0; i < 4; ++i) {
        st->diff_phase[i] = st->diff_initial[i];
        br_stage_update_targets(st, i);
        st->diff_delay[i][0] = st->diff_target[i][0];
        st->diff_delay[i][1] = st->diff_target[i][1];
        st->diff_out[i] = st->diff_len[i] * 1.6;
    }
    for (int i = 0; i < 16; ++i) {
        st->reflections[i].left = st->reflections[i].left_target;
        st->reflections[i].right = st->reflections[i].right_target;
    }
    st->scope_at = 0;
    memset(st->scope_x, 0, sizeof(st->scope_x));
}

static size_t br_size(float rate, const agm_files *files)
{
    double r = br_rate_or_default(rate);
    size_t floats = br_layout(r, 0, 0);
    (void)files;
    return sizeof(br_state) + floats * sizeof(float);
}

static int br_open(void *me, float rate, const agm_files *files)
{
    br_state *st = (br_state *)me;
    double r = br_rate_or_default(rate);
    size_t total;
    (void)files;
    if (!st) return 0;
    memset(st, 0, sizeof(*st));
    st->sr = r;
    st->early_cap = br_early_frames(r);
    st->early_off[0] = 0;
    st->early_off[1] = st->early_cap;
    total = st->early_cap * 2;
    for (int i = 0; i < 4; ++i) {
        st->diff_cap[i] = br_diff_frames(r, i);
        st->diff_off[i] = total;
        total += st->diff_cap[i] * 3;
    }
    st->ring_floats = total;
    st->refl_coeff = 1.0 - exp(-1.0 / (0.080 * r));
    st->low_shelf = br_make_shelf(0, br_frequency_angle(30.0, r), BR_BUTTERWORTH, -2.0);
    for (int i = 0; i < BR_ROWS; ++i) {
        st->rows[i] = br_defaults[i];
        st->rows_s[i] = (double)br_defaults[i];
    }
    br_recompute(st);
    br_prepare_stages(st);
    for (int i = 0; i < 4; ++i) {
        st->diff_delay[i][0] = st->diff_target[i][0];
        st->diff_delay[i][1] = st->diff_target[i][1];
    }
    for (int i = 0; i < 16; ++i) {
        st->reflections[i].left = st->reflections[i].left_target;
        st->reflections[i].right = st->reflections[i].right_target;
    }
    /* Host memory arrives zeroed; early lines and diffuser histories start at zero. */
    return 1;
}

static void br_say(void *me, const agm_event *e)
{
    br_state *st = (br_state *)me;
    if (!st || !e) return;
    switch (e->what) {
    case AGM_KNOB:
        if (e->index >= 0 && e->index < BR_ROWS) {
            st->rows[e->index] = br_clamp(e->v, br_min[e->index], br_max[e->index],
                                          br_defaults[e->index]);
            if (!st->started) st->rows_s[e->index] = (double)st->rows[e->index];
            st->dirty = 1;
        }
        break;
    case AGM_QUIET:
        for (int i = 0; i < BR_ROWS; ++i) st->rows_s[i] = (double)st->rows[i];
        br_recompute(st);
        br_reset_state(st);
        st->dirty = 0;
        break;
    default:
        break;
    }
}

static float br_dry_or_limit(float raw, double filtered)
{
    if (raw == raw && fabsf(raw) <= BR_LIMIT) return raw;
    return br_limit(br_finite_sample(filtered));
}

static void br_process_frame(br_state *st, float *ring, float raw_l, float raw_r,
                             float *out_l, float *out_r)
{
    double dry_l = br_finite_value((double)raw_l);
    double dry_r = br_finite_value((double)raw_r);
    double reflected_l = 0.0, reflected_r = 0.0;
    double mid, a, b, c, d, center, side;
    float yl, yr;

    (void)br_early_process(st, ring, 0,
                           (double)br_finite_sample(dry_l + (double)st->return_l));
    (void)br_early_process(st, ring, 1,
                           (double)br_finite_sample(dry_r + (double)st->return_r));
    for (int i = 0; i < 16; ++i) {
        br_reflection *r = &st->reflections[i];
        r->left += (r->left_target - r->left) * st->refl_coeff;
        if (fabs(r->left_target - r->left) < 1e-3) r->left = r->left_target;
        r->right += (r->right_target - r->right) * st->refl_coeff;
        if (fabs(r->right_target - r->right) < 1e-3) r->right = r->right_target;
        reflected_l += r->gain * br_early_tap(st, ring, 0, r->left);
        reflected_r += r->gain * br_early_tap(st, ring, 1, r->right);
    }
    st->return_l = br_finite_sample(st->decay * (0.6 * reflected_l + 0.15 * reflected_r));
    st->return_r = br_finite_sample(st->decay * (0.6 * reflected_r + 0.15 * reflected_l));

    mid = 0.5 * (dry_l + dry_r);
    a = br_stage_process(st, ring, 0, mid + (double)st->late_return, st->diffusion);
    b = br_stage_process(st, ring, 1, a, st->diffusion);
    c = br_stage_process(st, ring, 2, mid + br_feedback(st, b, 0), st->diffusion);
    d = br_stage_process(st, ring, 3, c, st->diffusion);
    st->late_return = br_finite_sample(br_feedback(st, d, 1));
    st->head = (st->head + 1u) & 0xFFFFu;

    center = 0.5 * st->early_gain * (reflected_l + reflected_r)
           + st->late_gain * (mid + a + c + 0.5 * (b + d));
    side = st->width * (0.6 * st->early_gain * (reflected_l - reflected_r)
           + st->late_gain * (dry_l - dry_r + b - d));
    yl = br_limit(br_finite_sample((1.0 - st->dry_wet) * dry_l
                                   + st->dry_wet * (center + side)));
    yr = br_limit(br_finite_sample((1.0 - st->dry_wet) * dry_r
                                   + st->dry_wet * (center - side)));
    if (st->dry_wet == 0.0) {
        yl = br_dry_or_limit(raw_l, dry_l);
        yr = br_dry_or_limit(raw_r, dry_r);
    }
    *out_l = yl;
    *out_r = yr;
}

static void br_scope(br_state *st, const float *l, const float *r, int frames, float *view)
{
    float peak = 0.0f;
    int i, start = 0;
    for (i = 0; i + 4 <= frames; i += 4) {
        st->scope_x[st->scope_at] = 0.125f * (l[i] + l[i + 1] + l[i + 2] + l[i + 3] +
                                              r[i] + r[i + 1] + r[i + 2] + r[i + 3]);
        st->scope_at = (st->scope_at + 1) % BR_SCOPE_KEPT;
    }
#define BR_SCOPE_X(n) st->scope_x[(st->scope_at + (n)) % BR_SCOPE_KEPT]
    for (i = 1; i < BR_SCOPE_KEPT - 126 && !start; ++i)
        if (BR_SCOPE_X(i - 1) < 0.0f && BR_SCOPE_X(i) >= 0.0f) start = i;
    for (i = 0; i < 64; ++i) {
        float v = 4.0f * BR_SCOPE_X(start + 2 * i);
        view[i] = 0.5f + 0.5f * v / (1.0f + fabsf(v));
    }
    for (i = 0; i < BR_SCOPE_KEPT; ++i)
        if (fabsf(st->scope_x[i]) > peak) peak = fabsf(st->scope_x[i]);
    view[64] = peak > 0.25f ? 1.0f : 4.0f * peak;
    for (i = 65; i < AGM_VIEW; ++i) view[i] = 0.0f;
#undef BR_SCOPE_X
}

static void br_render(void *me, const agm_io *io)
{
    br_state *st = (br_state *)me;
    float *ring;
    const float *in_l, *in_r;
    float *out_l, *out_r;
    int done = 0, frames;

    if (!st || !io) return;
    frames = io->frames;
    ring = br_ring(st);
    in_l = io->in[0];
    in_r = io->in[1];
    out_l = io->out[0];
    out_r = io->out[1];
    if (!st->started) {
        for (int k = 0; k < BR_ROWS; ++k) st->rows_s[k] = (double)st->rows[k];
        br_recompute(st);
        br_reset_state(st);
        st->dirty = 0;
        st->started = 1;
    }

    while (done < frames) {
        int n = frames - done;
        if (n > AGM_STEP) n = AGM_STEP;
        if (st->dirty) {
            double w = 1.0 - exp(-(double)n / (0.020 * st->sr));
            int changed = 0;
            for (int k = 0; k < BR_ROWS; ++k) {
                double target = (double)st->rows[k];
                double old = st->rows_s[k];
                double value = old + w * (target - old);
                if (fabs(target - value) <= 1e-7 * fmax(1.0, fabs(target))) value = target;
                if (value != old) {
                    st->rows_s[k] = value;
                    changed = 1;
                }
            }
            if (changed) br_recompute(st);
            else st->dirty = 0;
        }
        for (int sy = 0; sy < n; ++sy) {
            int i = done + sy;
            br_process_frame(st, ring, in_l[i], in_r[i], &out_l[i], &out_r[i]);
        }
        done += n;
    }

    if (io->light) for (int i = 0; i < AGM_SQUARES; ++i) io->light[i] = 0.0f;
    if (io->view) br_scope(st, out_l, out_r, frames, io->view);
}

AGM_EXPORT(atelier_eff_big_reverb) = {
    sizeof(agm_module), AGM_ABI, "atelier.eff.big-reverb",
    br_size, br_open, 0, br_say, br_render, 0, 0, 0
};
