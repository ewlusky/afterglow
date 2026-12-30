/* Model Dist effect module for the Atelier module kit (agm.h, ABI 1).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 * Stereo model distortion: 25 shaping models (tables, diode/tube solves, folds, clamps,
 * quantizer), 4x oversampling, 24 dB ladder low/high cut, DC blocker, input/output gain, mix.
 * Its laws follow ModelDistortionState in EffectRack.cpp from TROPIC, part of Solstice (MIT,
 * Copyright (c) 2026 Ahmed Sabbour), with our fixes. Oversampling and ladders are our own
 * published-maths implementations (no JUCE code). */
#include <math.h>
#include <stddef.h>
#include <string.h>
#include "agm.h"

#define MD_ROWS 7
#define MD_LIMIT 15.999f
#define MD_SCOPE_KEPT 256
#define MD_PI 3.14159265358979323846

enum { MD_DRIVE = 0, MD_KIND = 1, MD_LOW = 2, MD_HIGH = 3, MD_IN = 4, MD_OUT = 5, MD_MIX = 6 };

typedef struct {
    double sr;
    int started, dirty, kind, table_kind;
    float rows[MD_ROWS];
    double rows_s[MD_ROWS];
    double drive, low_hz, high_hz, in_gain, out_gain, mix;
    double dc, dc_coeff, reduce_counter, held[2];
    double lpf_s1[2], lpf_s2[2], lpf_s3[2], lpf_s4[2];
    double hpf_s1[2], hpf_s2[2], hpf_s3[2], hpf_s4[2];
    double g_low, g_high;
    double prev_l, prev_r;
    double tube_in[2], tube_out[2], tube_servo[2], tube_sig[2];
    double tube_init_in[2], tube_init_out[2], tube_init_servo[2], tube_init_sig[2];
    int tube_ready;
    double table[2049], tube_table[1999];
    float scope_x[MD_SCOPE_KEPT];
    int scope_at;
} md_state;

static const float md_defaults[MD_ROWS] = { 20.0f, 2.0f, 22000.0f, 20.0f, 0.3f, 0.9f, 1.0f };
static const float md_min[MD_ROWS] = { 0.0f, 0.0f, 20.0f, 20.0f, 0.0f, 0.0f, 0.0f };
static const float md_max[MD_ROWS] = { 100.0f, 24.0f, 22000.0f, 22000.0f, 1.0f, 1.0f, 1.0f };

static float md_clamp(float v, float lo, float hi, float fallback)
{
    if (!(v == v)) return fallback;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static double md_finite_value(double v)
{
    if (!(fabs(v) <= 1.7976931348623157e308)) return 0.0;
    return v;
}

static float md_finite_sample(double v)
{
    double lim = 3.4028234e38;
    v = md_finite_value(v);
    if (v > lim) return 3.4028234e38f;
    if (v < -lim) return -3.4028234e38f;
    return (float)v;
}

static float md_limit(float v)
{
    if (!(v == v)) return 0.0f;
    if (v > MD_LIMIT) return MD_LIMIT;
    if (v < -MD_LIMIT) return -MD_LIMIT;
    return v;
}

static double md_rate_or_default(float rate)
{
    if (!(rate == rate) || rate < 8000.0f || rate > 192000.0f) return 48000.0;
    return (double)rate;
}

static double md_gain_value(double v)
{
    double x = 1.5835 * v;
    return 2.0 * x * x * x;
}

static double md_clip(double value)
{
    double x = 0.5 * (fabs(value + 2.0) - fabs(value - 2.0));
    return (((fabs(x) * 0.0625 - 0.25) * x * x) + 1.0) * x;
}

static double md_diode_current(double input, double thermal, double saturation)
{
    const double resistance = 4077.669921875;
    double current = 1.0e-12;
    for (int it = 0; it < 5; ++it) {
        double next = fmax(0.0, current - (((thermal * log(current + saturation)
            + current * resistance) - thermal * log(saturation)) - input)
            / (thermal / (current + saturation) + resistance));
        if (fabs(next - current) < 0.001 * next) { current = next; break; }
        current = next;
    }
    return current;
}

static double md_diode_shape(double value, int model)
{
    const double resistance = 4077.669921875, scale = 0.7281553149223328;
    if (model == 1) {
        int positive = value >= 0.0;
        double scaled = fabs(value) * scale;
        double current = md_diode_current(scaled, positive ? 0.05 : 0.049,
                                          positive ? 5.09e-9 : 3.07e-9);
        double shaped = (scaled - current * resistance) / scale;
        return positive ? shaped : -shaped;
    }
    if (model == 3) {
        double input = fmin(value, 2.0);
        double scaled = -(input - 0.25 * input * input) * scale;
        return -(scaled - resistance * md_diode_current(scaled - 4.0, 0.049, 3.07e-9)) / scale;
    }
    {
        double scaled = value * scale;
        return (scaled - resistance * md_diode_current(scaled, 0.15, 5.09e-9)) / scale;
    }
}

static void md_warm_tube(md_state *st);

static void md_build_table(md_state *st, int kind)
{
    if (kind >= 1 && kind <= 5) {
        for (int i = 0; i < 2049; ++i) {
            double input = (double)(i - 1024) / 32.0;
            if (kind == 2 || kind == 5) {
                double t = input / 3.3;
                double a = kind == 2 ? 0.7407407760620117 : 0.9098918437957764;
                double b = kind == 2 ? 1.2592593431472778 : 1.0901081562042236;
                double diff = 1.0 / (a * exp(-2.0 * t) + b) - 1.0 / (b * exp(2.0 * t) + a);
                st->table[i] = kind == 2 ? 3.3 * diff : 32.0 * 3.3 * diff;
            } else {
                st->table[i] = md_diode_shape(input, kind);
            }
        }
    } else if (kind == 6) {
        const double resistance = 500000.0, thermal = 0.16051363945, sat = 0.00010000002;
        for (int i = 0; i < 1999; ++i) {
            double voltage = (double)(i - 1000) / 100.0;
            double current = 1.0e-12;
            for (int it = 0; it < 12; ++it) {
                double next = fmax(1.0e-11, current - (
                    ((log(current) * thermal + current * resistance)
                     - log(sat) * thermal) - voltage)
                    / (thermal / current + resistance));
                if (fabs(next - current) < next * 0.0001) { current = next; break; }
                current = next;
            }
            {
                double out = fmin(1.0, fmax(-4.0, voltage - resistance * current));
                double sq = out * out;
                st->tube_table[i] = 0.321 * sq * sq + 2.7351 * out * sq - 1.5452 * sq
                    - 61.7825 * out + 121.3769;
            }
        }
        md_warm_tube(st);
    }
    st->table_kind = kind;
}

static double md_table_sample(const md_state *st, double pos)
{
    int index = (int)pos;
    double fraction;
    if (index < 0) index = 0;
    if (index > 2047) index = 2047;
    fraction = fmin(1.0, fmax(0.0, pos - (double)index));
    return st->table[index] + (st->table[index + 1] - st->table[index]) * fraction;
}

static double md_tube_sample(const md_state *st, double input)
{
    double pos = fmin(1997.0, fmax(0.0, 1000.0 + input * 100.0));
    int index = (int)pos;
    double fraction = pos - (double)index;
    return st->tube_table[index] + (st->tube_table[index + 1] - st->tube_table[index]) * fraction;
}

static void md_tube_process(md_state *st, double left, double right, double drive)
{
    const double resistance = 500000.0, h = 3500.0018;
    double f = st->sr * 4.0;
    double input_pole = 1.0 - exp(-1.0 / (resistance * 1.7e-12 * f * 60.0));
    double servo_pole = exp(-1.0 / ((1.0 / (pow(2.0, 2.3219280243)
        * (1.0 / (1.0 / h + 0.00066666666) * 6.28318548))) * h * f));
    double output_pole = 1.0 - exp(-1.0 / ((1.0 / (pow(2.0, 6.965784073) * 3141592.75))
        * 500000.0 * f));
    double gain = drive * 1.6902757883 + 0.46415886283;
    double old_servo;
    st->tube_in[0] += input_pole * (left * gain - st->tube_in[0]);
    st->tube_in[1] += input_pole * (right * gain - st->tube_in[1]);
    old_servo = st->tube_servo[0];
    st->tube_sig[0] = md_tube_sample(st, st->tube_in[0] - old_servo);
    st->tube_sig[1] = md_tube_sample(st, st->tube_in[1] - old_servo);
    for (int ch = 0; ch < 2; ++ch) {
        st->tube_servo[ch] = servo_pole * st->tube_servo[ch]
            - st->tube_sig[ch] * 1.0e-5 * h * (1.0 - servo_pole);
        st->tube_out[ch] += output_pole * (st->tube_sig[ch] - st->tube_out[ch]);
        st->tube_sig[ch] -= st->tube_out[ch];
    }
}

static void md_warm_tube(md_state *st)
{
    size_t frames = (size_t)nearbyint(st->sr * 4.0);
    double step = frames > 1 ? 1.0 / (double)(frames - 1) : 1.0;
    double warm = 0.0;
    for (int ch = 0; ch < 2; ++ch) {
        st->tube_in[ch] = st->tube_out[ch] = st->tube_servo[ch] = st->tube_sig[ch] = 0.0;
        st->tube_in[ch] += 1.0e-8;
        st->tube_out[ch] += 1.0e-8;
        st->tube_servo[ch] += 1.0e-8;
    }
    for (size_t i = 0; i < frames; ++i) {
        warm += step;
        md_tube_process(st, 0.0, 0.0, warm);
    }
    for (int ch = 0; ch < 2; ++ch) {
        st->tube_in[ch] -= 1.0e-8;
        st->tube_out[ch] -= 1.0e-8;
        st->tube_servo[ch] -= 1.0e-8;
        st->tube_init_in[ch] = st->tube_in[ch];
        st->tube_init_out[ch] = st->tube_out[ch];
        st->tube_init_servo[ch] = st->tube_servo[ch];
        st->tube_init_sig[ch] = st->tube_sig[ch];
    }
    st->tube_ready = 1;
}

static double md_shape(md_state *st, double input, double drive)
{
    double sq = drive * drive;
    switch (st->kind) {
    case 0:
        return md_clip(input * (1.0 + 39.0 * sq));
    case 1: case 2: case 3: case 4: case 5: {
        static const double scale[5] = { 4.0, 4.0, 3.0, 4.0, 4.0 };
        double pos = 1024.0 + 32.0 * input * (1.0 + scale[st->kind - 1] * sq);
        if (pos <= 0.0) return st->table[0];
        if (pos >= 2048.0) return st->table[2048];
        return md_table_sample(st, pos);
    }
    case 6:
        return input;
    case 7: case 8: {
        double scaled = input * (1.0 + 19.0 * drive * sq) * 20.1;
        double low = st->kind == 7 ? -19.0 : -1.0;
        if (scaled > 19.0) return (md_clip(scaled - 19.0) + 19.0) / 20.1;
        if (scaled < low) return (md_clip(scaled - low) + low) / 20.1;
        return scaled / 20.1;
    }
    case 9: case 10: {
        double scaled = input * pow(10.0, (59.0 * drive + 1.0) / 20.0);
        if (st->kind == 9) {
            double comp = scaled * 16.0;
            double result = comp > 2.0 ? 3.0 - 1.0 / (comp - 1.0)
                : comp < -15.0 ? -16.0 - 1.0 / (comp + 14.0) : comp;
            return result / 16.0;
        }
        return scaled >= 0.0 ? 1.0 - 1.0 / (scaled + 1.0)
                             : -1.0 - 1.0 / (scaled - 1.0);
    }
    case 11:
        return fmin(1.0, fmax(-1.0, md_clip(input * pow(1.0 + sq * 0.4 * 5.8129210472, 3.0))));
    case 12: {
        double gain = pow(1.0 + sq * 0.5 * 5.8129210472, 3.0);
        double scaled = input * gain;
        return md_clip((scaled - 3.0 * (scaled - md_clip(scaled))) / md_clip(gain));
    }
    case 13: case 15: case 16: {
        double scale = st->kind == 15 ? 9.0 : 19.0;
        double scaled = input * (1.0 + scale * drive * sq);
        double lower = st->kind == 16 ? 0.0 : -1.0;
        return fmin(1.0, fmax(lower, scaled));
    }
    case 14: {
        double scaled = fmin(1.5, fmax(-1.5, input * pow(10.0, (1.0 + 59.0 * sq) / 60.0)));
        return scaled - 0.14814814925 * scaled * scaled * scaled;
    }
    case 17: case 18: {
        double gain = pow(10.0, (1.0 + 11.0 * drive) / 12.0);
        double width = pow(1.0 - gain / 30.0, 2.0);
        double scaled = input * gain;
        double clipped;
        if (st->kind == 17) return fmin(1.0, fmax(-width, scaled));
        clipped = fmin(1.0, fmax(-1.0, scaled));
        return clipped * width + fabs(clipped) * (1.0 - width);
    }
    case 19: case 20: case 21: case 22: {
        double scale = st->kind == 19 ? 1.5 : st->kind == 20 ? 3.0 : 2.5;
        double scaled = input * (1.0 + scale * sq) + 1.0e-8;
        if (st->kind == 19) return scaled * scaled * sin(1.0 / (0.5 * scaled));
        if (st->kind == 20) return 0.5 * scaled + 0.5 * scaled * sin(1.0 / (0.5 * scaled));
        if (st->kind == 21) return 0.8 * scaled + 0.2 * scaled * sin(20.0 * scaled);
        return 0.8 * scaled + 0.2 * scaled * sin(40.0 * scaled * scaled * scaled);
    }
    case 23: {
        double release = 1.0 - drive;
        double quantize = pow(2.0, 2.0 + 16.0 * pow(release, 2.5));
        return floor(input * quantize) / quantize;
    }
    default:
        return input;
    }
}

static double md_ladder_lp(md_state *st, int ch, double input, int high)
{
    for (int sub = 0; sub < 1; ++sub) {
        double *s1 = high ? &st->hpf_s1[ch] : &st->lpf_s1[ch];
        double *s2 = high ? &st->hpf_s2[ch] : &st->lpf_s2[ch];
        double *s3 = high ? &st->hpf_s3[ch] : &st->lpf_s3[ch];
        double *s4 = high ? &st->hpf_s4[ch] : &st->lpf_s4[ch];
        double g = high ? st->g_high : st->g_low;
        double v = tanh(input * 1.2 - 0.6 * *s4);
        *s1 += g * (v - *s1);
        *s2 += g * (*s1 - *s2);
        *s3 += g * (*s2 - *s3);
        *s4 += g * (*s3 - *s4);
    }
    return high ? input - (high ? st->hpf_s4[ch] : st->lpf_s4[ch])
                : st->lpf_s4[ch];
}

static void md_recompute(md_state *st)
{
    double drive = (double)md_clamp((float)st->rows_s[MD_DRIVE], 0.0f, 100.0f, 20.0f) / 100.0;
    int kind = (int)lrint((double)md_clamp((float)st->rows[MD_KIND], 0.0f, 24.0f, 2.0f));
    double low = (double)md_clamp((float)st->rows_s[MD_LOW], 20.0f, 22000.0f, 22000.0f);
    double high = (double)md_clamp((float)st->rows_s[MD_HIGH], 20.0f, 22000.0f, 20.0f);
    double in_gain = (double)md_clamp((float)st->rows_s[MD_IN], 0.0f, 1.0f, 0.3f);
    double out_gain = (double)md_clamp((float)st->rows_s[MD_OUT], 0.0f, 1.0f, 0.9f);
    double mix = (double)md_clamp((float)st->rows_s[MD_MIX], 0.0f, 1.0f, 1.0f);
    if (kind < 0) kind = 0;
    if (kind > 24) kind = 24;
    st->kind = kind;
    st->drive = drive;
    st->low_hz = low;
    st->high_hz = high;
    st->in_gain = md_gain_value(in_gain);
    st->out_gain = md_gain_value(out_gain);
    st->mix = mix;
    st->g_low = 1.0 - exp(-2.0 * MD_PI * fmin(low / (st->sr * 4.0), 0.45));
    st->g_high = 1.0 - exp(-2.0 * MD_PI * fmin(high / (st->sr * 4.0), 0.45));
    if (kind != st->table_kind && kind != 0 && kind != 7 && kind != 8 && kind <= 6)
        md_build_table(st, kind);
}

static void md_reset_state(md_state *st)
{
    st->dc = 0.0;
    st->reduce_counter = 0.0;
    st->held[0] = st->held[1] = 0.0;
    st->prev_l = st->prev_r = 0.0;
    for (int ch = 0; ch < 2; ++ch) {
        st->lpf_s1[ch] = st->lpf_s2[ch] = st->lpf_s3[ch] = st->lpf_s4[ch] = 0.0;
        st->hpf_s1[ch] = st->hpf_s2[ch] = st->hpf_s3[ch] = st->hpf_s4[ch] = 0.0;
        if (st->tube_ready) {
            st->tube_in[ch] = st->tube_init_in[ch];
            st->tube_out[ch] = st->tube_init_out[ch];
            st->tube_servo[ch] = st->tube_init_servo[ch];
            st->tube_sig[ch] = st->tube_init_sig[ch];
        } else {
            st->tube_in[ch] = st->tube_out[ch] = st->tube_servo[ch] = st->tube_sig[ch] = 0.0;
        }
    }
    st->scope_at = 0;
    memset(st->scope_x, 0, sizeof(st->scope_x));
}

static size_t md_size(float rate, const agm_files *files)
{
    (void)rate;
    (void)files;
    return sizeof(md_state);
}

static int md_open(void *me, float rate, const agm_files *files)
{
    md_state *st = (md_state *)me;
    double r = md_rate_or_default(rate);
    (void)files;
    if (!st) return 0;
    memset(st, 0, sizeof(*st));
    st->sr = r;
    st->dc_coeff = 1.0 - exp(-62.831855773925781 / (r * 4.0));
    st->table_kind = -1;
    for (int i = 0; i < MD_ROWS; ++i) {
        st->rows[i] = md_defaults[i];
        st->rows_s[i] = (double)md_defaults[i];
    }
    md_recompute(st);
    md_reset_state(st);
    return 1;
}

static void md_say(void *me, const agm_event *e)
{
    md_state *st = (md_state *)me;
    if (!st || !e) return;
    switch (e->what) {
    case AGM_KNOB:
        if (e->index >= 0 && e->index < MD_ROWS) {
            st->rows[e->index] = md_clamp(e->v, md_min[e->index], md_max[e->index],
                                          md_defaults[e->index]);
            if (!st->started) st->rows_s[e->index] = (double)st->rows[e->index];
            st->dirty = 1;
        }
        break;
    case AGM_QUIET:
        for (int i = 0; i < MD_ROWS; ++i) st->rows_s[i] = (double)st->rows[i];
        md_recompute(st);
        md_reset_state(st);
        st->dirty = 0;
        break;
    default:
        break;
    }
}

static double md_filter_out(md_state *st, double shaped, int ch)
{
    shaped = md_ladder_lp(st, ch, shaped, 0);
    shaped = md_ladder_lp(st, ch, shaped, 1);
    return st->out_gain * shaped;
}

static void md_scope(md_state *st, const float *l, const float *r, int frames, float *view)
{
    float peak = 0.0f;
    int i, start = 0;
    for (i = 0; i + 4 <= frames; i += 4) {
        st->scope_x[st->scope_at] = 0.125f * (l[i] + l[i + 1] + l[i + 2] + l[i + 3] +
                                              r[i] + r[i + 1] + r[i + 2] + r[i + 3]);
        st->scope_at = (st->scope_at + 1) % MD_SCOPE_KEPT;
    }
#define MD_SCOPE_X(n) st->scope_x[(st->scope_at + (n)) % MD_SCOPE_KEPT]
    for (i = 1; i < MD_SCOPE_KEPT - 126 && !start; ++i)
        if (MD_SCOPE_X(i - 1) < 0.0f && MD_SCOPE_X(i) >= 0.0f) start = i;
    for (i = 0; i < 64; ++i) {
        float v = 4.0f * MD_SCOPE_X(start + 2 * i);
        view[i] = 0.5f + 0.5f * v / (1.0f + fabsf(v));
    }
    for (i = 0; i < MD_SCOPE_KEPT; ++i)
        if (fabsf(st->scope_x[i]) > peak) peak = fabsf(st->scope_x[i]);
    view[64] = peak > 0.25f ? 1.0f : 4.0f * peak;
    for (i = 65; i < AGM_VIEW; ++i) view[i] = 0.0f;
#undef MD_SCOPE_X
}

static void md_render(void *me, const agm_io *io)
{
    md_state *st = (md_state *)me;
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
        for (int k = 0; k < MD_ROWS; ++k) st->rows_s[k] = (double)st->rows[k];
        md_recompute(st);
        md_reset_state(st);
        st->dirty = 0;
        st->started = 1;
    }
    while (done < frames) {
        int n = frames - done;
        if (n > AGM_STEP) n = AGM_STEP;
        if (st->dirty) {
            double w = 1.0 - exp(-(double)n / (0.020 * st->sr));
            int changed = 0;
            for (int k = 0; k < MD_ROWS; ++k) {
                double target = (double)st->rows[k];
                double old = st->rows_s[k];
                double value = (k == MD_KIND) ? target : old + w * (target - old);
                if (k != MD_KIND && fabs(target - value) <= 1e-7 * fmax(1.0, fabs(target))) value = target;
                if (value != old) {
                    st->rows_s[k] = value;
                    changed = 1;
                }
            }
            if (changed) md_recompute(st);
            else st->dirty = 0;
        }
        for (int sy = 0; sy < n; ++sy) {
            int i = done + sy;
            double dry_l = md_finite_value((double)in_l[i]);
            double dry_r = md_finite_value((double)in_r[i]);
            double sum_l = 0.0, sum_r = 0.0;
            for (int sub = 1; sub <= 4; ++sub) {
                double t = (double)sub / 4.0;
                double up_l = st->prev_l + (dry_l - st->prev_l) * t;
                double up_r = st->prev_r + (dry_r - st->prev_r) * t;
                double in_l = st->in_gain * up_l, in_r = st->in_gain * up_r;
                double shaped_l, shaped_r, wet_l, wet_r;
                if (st->kind == 6) {
                    md_tube_process(st, in_l, in_r, st->drive);
                    shaped_l = st->tube_sig[0];
                    shaped_r = st->tube_sig[1];
                } else {
                    shaped_l = md_shape(st, in_l, st->drive);
                    shaped_r = md_shape(st, in_r, st->drive);
                }
                shaped_l -= st->dc;
                st->dc += st->dc_coeff * shaped_l;
                shaped_r -= st->dc;
                st->dc += st->dc_coeff * shaped_r;
                if (st->kind == 24) {
                    st->reduce_counter += 0.01 + 0.99 * pow(1.0 - st->drive, 3.0);
                    if (st->reduce_counter >= 1.0) {
                        st->reduce_counter -= 1.0;
                        st->held[0] = shaped_l;
                        st->held[1] = shaped_r;
                    }
                    shaped_l = st->held[0];
                    shaped_r = st->held[1];
                }
                wet_l = md_filter_out(st, shaped_l, 0);
                wet_r = md_filter_out(st, shaped_r, 1);
                double mix_l = (1.0 - st->mix) * up_l + st->mix * wet_l;
                double mix_r = (1.0 - st->mix) * up_r + st->mix * wet_r;
                sum_l += mix_l;
                sum_r += mix_r;
            }
            st->prev_l = dry_l;
            st->prev_r = dry_r;
            {
                float yl = md_limit(md_finite_sample(sum_l * 0.25));
                float yr = md_limit(md_finite_sample(sum_r * 0.25));
                if (st->mix == 0.0) {
                    yl = md_limit(md_finite_sample(
                        (in_l[i] == in_l[i] && fabsf(in_l[i]) <= MD_LIMIT) ? (double)in_l[i] : dry_l));
                    yr = md_limit(md_finite_sample(
                        (in_r[i] == in_r[i] && fabsf(in_r[i]) <= MD_LIMIT) ? (double)in_r[i] : dry_r));
                }
                out_l[i] = yl;
                out_r[i] = yr;
            }
        }
        done += n;
    }
    if (io->light) for (int i = 0; i < AGM_SQUARES; ++i) io->light[i] = 0.0f;
    if (io->view) md_scope(st, out_l, out_r, frames, io->view);
}

AGM_EXPORT(atelier_eff_model_dist) = {
    sizeof(agm_module), AGM_ABI, "atelier.eff.model-dist",
    md_size, md_open, 0, md_say, md_render, 0, 0, 0
};
