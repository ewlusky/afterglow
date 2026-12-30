/* Bitcrusher effect module for the Atelier module kit (agm.h, ABI 1).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 * Clean-room stereo bitcrusher: reduced clock, drive ramp, soft clip, bit quantizer,
 * sample-and-hold and a one-step band-pass tone filter. No externals; all state lives in the copy. */
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "agm.h"

#define BC_ROWS 6
#define BC_LIMIT 15.999f
#define BC_SCOPE_KEPT 256
#define BC_PI 3.14159265358979323846
#define BC_INITIAL_DRIVE 21.1348904

enum { BC_DRIVE = 0, BC_CRUSH = 1, BC_REDUCE = 2, BC_TONE = 3, BC_MIX = 4, BC_LEVEL = 5 };

typedef struct {
    double sr;
    int started;
    float rows[BC_ROWS];
    float rows_s[BC_ROWS];
    float phase;
    float phase_step;
    float dry_gain, wet_gain;
    double drive;
    double drive_step;
    double drive_target;
    double resolution;
    double coefficient;
    int drive_ticks;
    int remaining;
    double low[2];
    double band[2];
    float scope_x[BC_SCOPE_KEPT];
    int scope_at;
} bc_state;

static const float bc_defaults[BC_ROWS] = { 0.0f, 0.0f, 0.0f, 15000.0f, 1.0f, 1.0f };
static const float bc_min[BC_ROWS] = { 0.0f, 0.0f, 0.0f, 200.0f, 0.0f, 0.0f };
static const float bc_max[BC_ROWS] = { 53.0f, 1.0f, 1.0f, 15000.0f, 1.0f, 1.0f };

static float bc_clamp(float v, float lo, float hi, float fallback)
{
    if (!(v == v)) return fallback;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static double bc_finite_value(double v)
{
    if (!isfinite(v)) return 0.0;
    return v;
}

static float bc_finite_sample(double v)
{
    double lim = 3.4028234e38;
    if (!isfinite(v)) return 0.0f;
    if (v > lim) return 3.4028234e38f;
    if (v < -lim) return -3.4028234e38f;
    return (float)v;
}

static float bc_limit(float v)
{
    if (!(v == v)) return 0.0f;
    if (v > BC_LIMIT) return BC_LIMIT;
    if (v < -BC_LIMIT) return -BC_LIMIT;
    return v;
}

static float bc_fast_pow2(float exponent)
{
    float fraction = exponent - truncf(exponent) + (exponent < 0.0f ? 1.0f : 0.0f);
    float value = 27.728023529052734f / (4.842525482177734f - fraction)
                + (exponent + 121.27405548095703f)
                - fraction * 1.4901291131973267f;
    uint32_t bits = (uint32_t)(value * 8388608.0f);
    float result;
    memcpy(&result, &bits, sizeof result);
    return result;
}

static float bc_reduction_rate(float reduce)
{
    uint32_t bits;
    uint32_t fraction;
    float mantissa;
    float logarithm;
    if (reduce <= 0.0f) return 1.0f;
    memcpy(&bits, &reduce, sizeof bits);
    fraction = (bits & 0x7fffffU) | 0x3f000000U;
    memcpy(&mantissa, &fraction, sizeof mantissa);
    logarithm = (float)bits / 8388608.0f - 124.22551727294922f
              - 1.4980303049087524f * mantissa
              - 1.7258800268173218f / (0.35208871960639954f + mantissa);
    return 1.0f - 0.999f * bc_fast_pow2(0.1f * logarithm);
}

static float bc_pan_gain(float angle)
{
    float squared = angle * angle;
    return 1.0f - squared * (0.510187924f - 0.0425156616f * squared);
}

static double bc_mixer_point(int i)
{
    double min_gain = pow(10.0, -0.6);
    double t = (double)i / 127.0;
    return (pow(10.0, -0.6 * (1.0 - t)) - min_gain) / (1.0 - min_gain);
}

static float bc_mixer_gain(float value)
{
    double pos;
    int index, upper;
    double lower, up;
    if (!isfinite(value)) return 0.0f;
    if (value < 0.0f) value = 0.0f;
    if (value > 1.0f) value = 1.0f;
    pos = (double)value * 127.0;
    index = (int)pos;
    if (index > 127) index = 127;
    upper = index + 1;
    if (upper > 127) upper = 127;
    lower = bc_mixer_point(index);
    up = bc_mixer_point(upper);
    return (float)(lower + (up - lower) * (pos - (double)index));
}

static float bc_unit(float value, float fallback)
{
    if (!isfinite(value)) return fallback;
    if (value < 0.0f) return 0.0f;
    if (value > 1.0f) return 1.0f;
    return value;
}

static double bc_tone_coefficient(double cutoff, double sr)
{
    double w = fmin(1.42, 2.0 * BC_PI * cutoff / sr);
    return fmin(1.261367, w * (0.94374872 + w * (0.06500696 + w * (-0.0909565
        + w * (0.04596245 + w * (-0.02832556 + w * 0.00691689))))));
}

static void bc_set_gains(bc_state *st)
{
    const float half_pi = (float)(BC_PI / 2.0);
    float mix = bc_unit(st->rows_s[BC_MIX], 1.0f);
    float level = bc_unit(st->rows_s[BC_LEVEL], 1.0f);
    float leak = bc_mixer_gain(level);
    st->dry_gain = (mix == 1.0f) ? 0.0f : bc_pan_gain(half_pi * mix) * leak;
    st->wet_gain = (mix == 0.0f) ? 0.0f : bc_pan_gain(half_pi * (1.0f - mix)) * leak;
}

static void bc_recompute(bc_state *st)
{
    float drive_db = bc_clamp(st->rows_s[BC_DRIVE], bc_min[BC_DRIVE], bc_max[BC_DRIVE], bc_defaults[BC_DRIVE]);
    float crush = bc_unit(st->rows_s[BC_CRUSH], 0.0f);
    float reduce = bc_unit(st->rows_s[BC_REDUCE], 0.0f);
    float tone = st->rows_s[BC_TONE];
    double target = pow(10.0, 2.65 * ((double)drive_db / 53.0));

    if (!isfinite(tone)) tone = (float)bc_defaults[BC_TONE];
    if (tone < bc_min[BC_TONE]) tone = bc_min[BC_TONE];
    if (tone > bc_max[BC_TONE]) tone = bc_max[BC_TONE];

    if (target != st->drive_target) {
        /* a live knob move jumps to the new target, like the source set(); only
         * open/AGM_QUIET start the 5 ms drive ramp. */
        st->drive_target = target;
        st->drive = target;
        st->drive_step = 0.0;
        st->remaining = 0;
    }
    st->resolution = exp2(16.0 - 15.9 * (double)crush);
    st->phase_step = bc_reduction_rate(reduce);
    st->coefficient = bc_tone_coefficient((double)tone, st->sr);
    bc_set_gains(st);
}

static void bc_reset_dsp(bc_state *st)
{
    st->low[0] = st->low[1] = 0.0;
    st->band[0] = st->band[1] = 0.0;
    st->phase = 0.0f;
    st->drive = BC_INITIAL_DRIVE;
    st->remaining = st->drive_ticks;
    st->drive_step = (st->drive_target - BC_INITIAL_DRIVE) / (double)st->drive_ticks;
}

static size_t bc_size(float rate, const agm_files *files)
{
    (void)rate; (void)files;
    return sizeof(bc_state);
}

static int bc_open(void *me, float rate, const agm_files *files)
{
    bc_state *st = (bc_state *)me;
    int i;
    (void)files;
    if (!st) return 0;
    memset(st, 0, sizeof(*st));
    if (!(rate == rate) || rate < 8000.0f || rate > 192000.0f) rate = 48000.0f;
    st->sr = (double)rate;
    st->drive_ticks = (int)(0.005 * st->sr);
    if (st->drive_ticks < 1) st->drive_ticks = 1;
    for (i = 0; i < BC_ROWS; ++i) {
        st->rows[i] = bc_defaults[i];
        st->rows_s[i] = bc_defaults[i];
    }
    bc_recompute(st);
    bc_reset_dsp(st);
    return 1;
}

static void bc_say(void *me, const agm_event *e)
{
    bc_state *st = (bc_state *)me;
    if (!st || !e) return;
    switch (e->what) {
    case AGM_KNOB:
        if (e->index >= 0 && e->index < BC_ROWS) {
            st->rows[e->index] = bc_clamp(e->v, bc_min[e->index], bc_max[e->index], bc_defaults[e->index]);
            if (!st->started) st->rows_s[e->index] = st->rows[e->index];
        }
        break;
    case AGM_QUIET:
        for (int i = 0; i < BC_ROWS; ++i) st->rows_s[i] = st->rows[i];
        bc_recompute(st);
        bc_reset_dsp(st);
        break;
    default:
        break;
    }
}

static void bc_tick(bc_state *st, double input, int ch)
{
    const double limit = 35.0 / 16.0;
    double value = input * st->drive;
    double square, clipped, crushed;
    if (value > limit) value = limit;
    else if (value < -limit) value = -limit;
    square = value * value / (limit * limit);
    clipped = value * (1.0 + square * (-1.0 + square * (0.6 - square / 7.0)));
    crushed = floor(clipped * st->resolution + 0.1) / st->resolution;
    st->low[ch] += st->coefficient * st->band[ch];
    st->band[ch] += st->coefficient * (crushed - st->low[ch] - 0.67 * st->band[ch]);
}

static float bc_sample_out(const bc_state *st, float raw, double wet)
{
    double dry_f = bc_finite_value((double)raw);
    if (st->wet_gain == 0.0f && st->dry_gain == 1.0f) {
        if (raw == raw && fabsf(raw) <= BC_LIMIT) return raw;
        return bc_limit(bc_finite_sample(dry_f));
    }
    return bc_limit(bc_finite_sample((double)st->dry_gain * dry_f + (double)st->wet_gain * wet));
}

static void bc_process_sample(bc_state *st, float in_l, float in_r, float *out_l, float *out_r)
{
    st->phase += st->phase_step;
    if (st->phase >= 1.0f) {
        st->phase -= 1.0f;
        if (st->remaining > 0) {
            st->remaining -= 1;
            st->drive = (st->remaining == 0) ? st->drive_target : st->drive + st->drive_step;
        }
        bc_tick(st, bc_finite_value((double)in_l), 0);
        bc_tick(st, bc_finite_value((double)in_r), 1);
    }
    *out_l = bc_sample_out(st, in_l, st->low[0]);
    *out_r = bc_sample_out(st, in_r, st->low[1]);
}

static void bc_scope(bc_state *st, const float *l, const float *r, int frames, float *view)
{
    float peak = 0.0f;
    int i, start = 0;
    for (i = 0; i + 4 <= frames; i += 4) {
        st->scope_x[st->scope_at] = 0.125f * (l[i] + l[i + 1] + l[i + 2] + l[i + 3] +
                                              r[i] + r[i + 1] + r[i + 2] + r[i + 3]);
        st->scope_at = (st->scope_at + 1) % BC_SCOPE_KEPT;
    }
#define BC_SCOPE_X(n) st->scope_x[(st->scope_at + (n)) % BC_SCOPE_KEPT]
    for (i = 1; i < BC_SCOPE_KEPT - 126 && !start; ++i)
        if (BC_SCOPE_X(i - 1) < 0.0f && BC_SCOPE_X(i) >= 0.0f) start = i;
    for (i = 0; i < 64; ++i) {
        float v = 4.0f * BC_SCOPE_X(start + 2 * i);
        view[i] = 0.5f + 0.5f * v / (1.0f + fabsf(v));
    }
    for (i = 0; i < BC_SCOPE_KEPT; ++i)
        if (fabsf(st->scope_x[i]) > peak) peak = fabsf(st->scope_x[i]);
    view[64] = peak > 0.25f ? 1.0f : 4.0f * peak;
    for (i = 65; i < AGM_VIEW; ++i) view[i] = 0.0f;
#undef BC_SCOPE_X
}

static void bc_render(void *me, const agm_io *io)
{
    bc_state *st = (bc_state *)me;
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
        for (int k = 0; k < BC_ROWS; ++k) st->rows_s[k] = st->rows[k];
        bc_recompute(st);
        st->started = 1;
    }

    while (done < frames) {
        int n = frames - done;
        if (n > AGM_STEP) n = AGM_STEP;
        {
            double w = 1.0 - exp(-(double)n / (0.020 * st->sr));
            for (int k = 0; k < BC_ROWS; ++k)
                st->rows_s[k] = (float)(st->rows_s[k] + w * ((double)st->rows[k] - (double)st->rows_s[k]));
            bc_recompute(st);
        }
        for (int sy = 0; sy < n; ++sy) {
            int i = done + sy;
            bc_process_sample(st, in_l[i], in_r[i], &out_l[i], &out_r[i]);
        }
        done += n;
    }

    if (io->light) for (int i = 0; i < AGM_SQUARES; ++i) io->light[i] = 0.0f;
    if (io->view) bc_scope(st, out_l, out_r, frames, io->view);
}

AGM_EXPORT(atelier_eff_bitcrusher) = {
    sizeof(agm_module), AGM_ABI, "atelier.eff.bitcrusher",
    bc_size, bc_open, 0, bc_say, bc_render, 0, 0, 0
};
