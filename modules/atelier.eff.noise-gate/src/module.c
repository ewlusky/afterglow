/* Noise Gate effect module for the Atelier module kit (agm.h, ABI 1).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 * Clean-room stereo-linked noise gate with side-chain filters, hold and dry/wet mix.
 * No externals; all state lives in the copy. */
#include <math.h>
#include <string.h>
#include "agm.h"

#define NG_PI 3.14159265358979323846
#define NG_TWO_PI 6.28318530717958647692
#define NG_ROWS 8
#define NG_LIMIT 15.999f
#define NG_SCOPE_KEPT 256

enum { NG_ATTACK = 0, NG_HOLD = 1, NG_RELEASE = 2, NG_THRESHOLD = 3,
       NG_HYSTERESIS = 4, NG_MIX = 5, NG_LOWPASS = 6, NG_HIGHPASS = 7 };

typedef struct {
    double rate;
    int started;
    float rows[NG_ROWS];
    float rows_s[NG_ROWS];
    double attack_coeff;
    double release_coeff;
    long long hold_samples;
    double opening;
    double closing;
    double mix;
    double lowpass_coeff;
    double highpass_coeff;
    double low[2];
    double high[2];
    double peak;
    double gain;
    long long counter;
    float scope_x[NG_SCOPE_KEPT];
    int scope_at;
} ng_state;

static const float ng_defaults[NG_ROWS] = { 0.0102248f, 0.0001f, 0.496215f, -30.0f, -12.0f, 0.5f, 20000.0f, 20.0f };
static const float ng_min[NG_ROWS] = { 0.0001f, 0.0001f, 0.0001f, -60.0f, -12.0f, 0.0f, 20.0f, 20.0f };
static const float ng_max[NG_ROWS] = { 5.0f, 5.0f, 5.0f, 0.0f, 0.0f, 1.0f, 20000.0f, 20000.0f };

static float ng_clamp(float v, float lo, float hi)
{
    if (!(v == v)) return lo;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static double ng_pole_seconds(double seconds, double rate)
{
    double denom = rate * seconds;
    if (denom < 1.0) denom = 1.0;
    return -expm1(-NG_TWO_PI / denom);
}

static double ng_filter_hertz(double hertz, double rate)
{
    return -expm1(-NG_TWO_PI * hertz / rate);
}

static long long ng_round_even(double value)
{
    double lower = floor(value);
    double upper = ceil(value);
    if (value - lower < 0.5) return (long long)lower;
    if (value - lower > 0.5) return (long long)upper;
    return (long long)(fmod(lower, 2.0) == 0.0 ? lower : upper);
}

static double ng_finite_value(float v)
{
    if (!(v == v)) return 0.0;
    if (v > 3.4028234e38f) return 0.0; /* +Inf */
    if (v < -3.4028234e38f) return 0.0; /* -Inf */
    return (double)v;
}

static float ng_finite_sample(double v)
{
    if (!(v == v)) return 0.0f;
    if (v > 3.4028234e38) return 3.4028234e38f;
    if (v < -3.4028234e38) return -3.4028234e38f;
    return (float)v;
}

static float ng_limit(float v)
{
    if (!(v == v)) return 0.0f;
    if (v > NG_LIMIT) return NG_LIMIT;
    if (v < -NG_LIMIT) return -NG_LIMIT;
    return v;
}

static void ng_recompute(ng_state *st)
{
    double sr = st->rate;
    double threshold_db = st->rows_s[NG_THRESHOLD];
    double hysteresis_db = st->rows_s[NG_HYSTERESIS];
    st->attack_coeff = ng_pole_seconds(st->rows_s[NG_ATTACK], sr);
    st->release_coeff = ng_pole_seconds(st->rows_s[NG_RELEASE], sr);
    st->hold_samples = ng_round_even(sr * (double)st->rows_s[NG_HOLD]);
    st->opening = pow(10.0, threshold_db / 20.0);
    st->closing = st->opening * pow(10.0, hysteresis_db / 20.0);
    st->mix = (double)st->rows_s[NG_MIX];
    st->lowpass_coeff = ng_filter_hertz(st->rows_s[NG_LOWPASS], sr);
    st->highpass_coeff = ng_filter_hertz(st->rows_s[NG_HIGHPASS], sr);
}

static void ng_reset_state(ng_state *st)
{
    st->low[0] = st->low[1] = 0.0;
    st->high[0] = st->high[1] = 0.0;
    st->peak = 0.0;
    st->gain = 0.0;
    st->counter = -1;
}

static size_t ng_size(float rate, const agm_files *files)
{
    (void)rate; (void)files;
    return sizeof(ng_state);
}

static int ng_open(void *me, float rate, const agm_files *files)
{
    ng_state *st = (ng_state *)me;
    int i;
    (void)files;
    if (!st) return 0;
    memset(st, 0, sizeof(*st));
    if (!(rate == rate) || rate < 8000.0f || rate > 192000.0f) rate = 48000.0f;
    st->rate = (double)rate;
    for (i = 0; i < NG_ROWS; ++i) {
        st->rows[i] = ng_defaults[i];
        st->rows_s[i] = ng_defaults[i];
    }
    ng_reset_state(st);
    ng_recompute(st);
    return 1;
}

static void ng_say(void *me, const agm_event *e)
{
    ng_state *st = (ng_state *)me;
    if (!st || !e) return;
    switch (e->what) {
    case AGM_KNOB:
        if (e->index >= 0 && e->index < NG_ROWS) {
            st->rows[e->index] = ng_clamp(e->v, ng_min[e->index], ng_max[e->index]);
            if (!st->started) st->rows_s[e->index] = st->rows[e->index];
        }
        break;
    case AGM_QUIET:
        ng_reset_state(st);
        for (int i = 0; i < NG_ROWS; ++i) st->rows_s[i] = st->rows[i];
        ng_recompute(st);
        break;
    default:
        break;
    }
}

static void ng_scope(ng_state *st, const float *l, const float *r, int frames, float *view)
{
    float peak = 0.0f;
    int i, start = 0;
    for (i = 0; i + 4 <= frames; i += 4) {
        st->scope_x[st->scope_at] = 0.125f * (l[i] + l[i + 1] + l[i + 2] + l[i + 3] +
                                             r[i] + r[i + 1] + r[i + 2] + r[i + 3]);
        st->scope_at = (st->scope_at + 1) % NG_SCOPE_KEPT;
    }
#define NG_SCOPE_X(n) st->scope_x[(st->scope_at + (n)) % NG_SCOPE_KEPT]
    for (i = 1; i < NG_SCOPE_KEPT - 126 && !start; ++i)
        if (NG_SCOPE_X(i - 1) < 0.0f && NG_SCOPE_X(i) >= 0.0f) start = i;
    for (i = 0; i < 64; ++i) {
        float v = 4.0f * NG_SCOPE_X(start + 2 * i);
        view[i] = 0.5f + 0.5f * v / (1.0f + fabsf(v));
    }
    for (i = 0; i < NG_SCOPE_KEPT; ++i)
        if (fabsf(st->scope_x[i]) > peak) peak = fabsf(st->scope_x[i]);
    view[64] = peak > 0.25f ? 1.0f : 4.0f * peak;
    for (i = 65; i < AGM_VIEW; ++i) view[i] = 0.0f;
#undef NG_SCOPE_X
}

static void ng_render(void *me, const agm_io *io)
{
    ng_state *st = (ng_state *)me;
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
        for (int k = 0; k < NG_ROWS; ++k) st->rows_s[k] = st->rows[k];
        st->started = 1;
    }

    while (done < frames) {
        int n = frames - done;
        int s;
        if (n > AGM_STEP) n = AGM_STEP;
        {
            double w = 1.0 - exp(-(double)n / (0.020 * st->rate));
            for (int k = 0; k < NG_ROWS; ++k)
                st->rows_s[k] = (float)(st->rows_s[k] + w * ((double)st->rows[k] - (double)st->rows_s[k]));
            ng_recompute(st);
        }
        for (s = 0; s < n; ++s) {
            int i = done + s;
            double in0 = ng_finite_value(in_l[i]);
            double in1 = ng_finite_value(in_r[i]);
            double detector = 0.0, factor;
            long long previous;

            for (int c = 0; c < 2; ++c) {
                double x = c == 0 ? in0 : in1;
                double d, cand;
                st->low[c] += st->lowpass_coeff * (x - st->low[c]);
                d = st->low[c] - st->high[c];
                st->high[c] += st->highpass_coeff * d;
                cand = fabs((1.0 - st->highpass_coeff) * d);
                if (cand > detector) detector = cand;
            }
            {
                double decayed = (1.0 - st->release_coeff) * st->peak;
                st->peak = detector > decayed ? detector : decayed;
            }
            previous = st->counter - 1;
            if (detector > st->opening || (st->peak > st->closing && previous > 0))
                st->counter = st->hold_samples;
            else if (st->counter >= 0)
                st->counter = previous - 1 > -1 ? previous - 1 : -1;
            if (st->counter >= 0)
                st->gain += st->attack_coeff * (1.0 - st->gain);
            else
                st->gain *= 1.0 - st->release_coeff;

            factor = 1.0 + st->mix * (st->gain - 1.0);
            if (st->mix == 0.0 && in_l[i] == in_l[i] && fabsf(in_l[i]) <= NG_LIMIT)
                out_l[i] = in_l[i];
            else
                out_l[i] = ng_limit(ng_finite_sample(in0 * factor));
            if (st->mix == 0.0 && in_r[i] == in_r[i] && fabsf(in_r[i]) <= NG_LIMIT)
                out_r[i] = in_r[i];
            else
                out_r[i] = ng_limit(ng_finite_sample(in1 * factor));
        }
        done += n;
    }

    if (io->light) for (int i = 0; i < AGM_SQUARES; ++i) io->light[i] = 0.0f;
    if (io->view) ng_scope(st, out_l, out_r, frames, io->view);
}

AGM_EXPORT(atelier_eff_noise_gate) = {
    sizeof(agm_module), AGM_ABI, "atelier.eff.noise-gate",
    ng_size, ng_open, 0, ng_say, ng_render, 0, 0, 0
};
