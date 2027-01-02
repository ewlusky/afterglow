/* Drive Lab effect module for the Atelier module kit (agm.h, ABI 1).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 * Stereo model distortion: 25 shaping models (tables, diode/tube solves, folds, clamps,
 * quantizer), 4x oversampling, 24 dB ladder low/high cut, DC blocker, input/output gain, mix.
 * Laws follow ModelDistortionState and the TROPIC stand-in for the ladder and half-band
 * oversampler in EffectRack.cpp / juce_dsp.h from TROPIC, part of Solstice (MIT, Copyright
 * (c) 2026 Ahmed Sabbour). That stand-in is our own published-maths code, not JUCE code. */
#include <math.h>
#include <stddef.h>
#include <string.h>
#include "agm.h"

#define MD_ROWS 7
#define MD_LIMIT 15.999f
#define MD_SCOPE_KEPT 256
#define MD_HB_MAX 3
#define MD_HB_MEM 6

enum { MD_DRIVE = 0, MD_KIND = 1, MD_LOW = 2, MD_HIGH = 3, MD_IN = 4, MD_OUT = 5, MD_MIX = 6 };

typedef struct {
    float in_low[2], servo[2], out_low[2], output[2];
} md_tube;

typedef struct {
    int even_n, odd_n;
    float even[MD_HB_MAX], odd[MD_HB_MAX];
    float mem[2][4][MD_HB_MEM];
    float held[2];
} md_hb;

typedef struct {
    float s[2][5];
    float pole, pole_target, pole_delta;
    int pole_left;
    float reso, reso_target, reso_delta;
    int reso_left;
    float drive, drive2, gain, gain2;
    float mix[5];
    float comp;
} md_ladder;

/* One kind at work. Two of them sound while one kind fades into the next. */
typedef struct {
    int kind;
    float dc[2], held[2], counter;
    float ear[2];                       /* low cut of what the level follower hears */
    float power, gain;                  /* the shaped sound's power, and what brings it to the dry one's level */
    int young;                          /* base samples left in which the follower is quick */
    float lead;                                /* what the make-up gain is multiplied by, each sample of this step */
} md_voice;

typedef struct {
    double sr;
    int started, dirty, kind;
    md_voice voice[2];
    int now, fade_left, fade_len;       /* voice[now] sounds; while fade_left counts down the other one goes */
    float dry_ear[2], dry_power, ear_k, up_k, down_k, quick_k, gain_k, knob_k;
    float g9, g14, g17, w17, q23;       /* what some kinds make of the drive */
    float lp_on, hp_on, lp_want, hp_want;
    float rows[MD_ROWS];
    double rows_s[MD_ROWS];
    double drive_control, dry_wet, dry_wet_target, mix_step;
    float input_target, output_target, input_gain, output_gain, drive, seen_push, seen_drive;
    float dc_coeff;
    float tube_input_pole, tube_servo_pole, tube_output_pole;
    md_tube tube, init_tube;
    float tables[5][2049], tube_table[1999];
    float ladder_table[128];
    md_hb hb[2];
    md_ladder lp, hp;
    float scope_x[MD_SCOPE_KEPT];
    int scope_at;
} md_state;

static const float md_defaults[MD_ROWS] = { 35.0f, 2.0f, 14000.0f, 20.0f, 10.0f, 0.0f, 1.0f };
static const float md_min[MD_ROWS] = { 0.0f, 0.0f, 500.0f, 20.0f, -12.0f, -24.0f, 0.0f };
static const float md_max[MD_ROWS] = { 100.0f, 24.0f, 22000.0f, 1000.0f, 36.0f, 12.0f, 1.0f };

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

static float md_db(float db)
{
    return powf(10.0f, 0.05f * db);
}

static float md_clip(float value)
{
    float x = 0.5f * (fabsf(value + 2.0f) - fabsf(value - 2.0f));
    return (((fabsf(x) * 0.0625f - 0.25f) * x * x) + 1.0f) * x;
}

static float md_diode_current(float input, float thermal, float saturation)
{
    const float resistance = 4077.669921875f;
    float current = 1.0e-12f;
    for (int it = 0; it < 5; ++it) {
        const float next = fmaxf(0.0f, current - (((thermal * logf(current + saturation)
            + current * resistance) - thermal * logf(saturation)) - input)
            / (thermal / (current + saturation) + resistance));
        if (fabsf(next - current) < 0.001f * next) { current = next; break; }
        current = next;
    }
    return current;
}

static float md_diode_shape(float value, int model)
{
    const float resistance = 4077.669921875f, scale = 0.7281553149223328f;
    if (model == 1) {
        int positive = value >= 0.0f;
        float scaled = fabsf(value) * scale;
        float current = md_diode_current(scaled, positive ? 0.05f : 0.049f,
                                         positive ? 5.09e-9f : 3.07e-9f);
        float shaped = (scaled - current * resistance) / scale;
        return positive ? shaped : -shaped;
    }
    if (model == 3) {
        float input = fminf(value, 2.0f);
        float scaled = -(input - 0.25f * input * input) * scale;
        return -(scaled - resistance * md_diode_current(scaled - 4.0f, 0.049f, 3.07e-9f)) / scale;
    }
    {
        float scaled = value * scale;
        return (scaled - resistance * md_diode_current(scaled, 0.15f, 5.09e-9f)) / scale;
    }
}

static float md_base10_gain(float exponent)
{
    return powf(10.0f, exponent);
}

static void md_build_tube_table(md_state *st)
{
    const float resistance = 500000.0f, thermal = 0.16051363945f, saturation = 0.00010000002f;
    for (int i = 0; i < 1999; ++i) {
        const float voltage = (float)(i - 1000) / 100.0f;
        float current = 1.0e-12f;
        for (int it = 0; it < 12; ++it) {
            const float next = fmaxf(1.0e-11f, current - (
                ((logf(current) * thermal + current * resistance)
                 - logf(saturation) * thermal) - voltage)
                / (thermal / current + resistance));
            if (fabsf(next - current) < next * 0.0001f) { current = next; break; }
            current = next;
        }
        {
            const float out = fminf(1.0f, fmaxf(-4.0f, voltage - resistance * current));
            const float sq = out * out;
            st->tube_table[i] = 0.321f * sq * sq + 2.7351f * out * sq - 1.5452f * sq
                - 61.7825f * out + 121.3769f;
        }
    }
}

static void md_build_tables(md_state *st)
{
    for (int kind = 1; kind <= 5; ++kind) {
        float *table = st->tables[kind - 1];
        for (int i = 0; i < 2049; ++i) {
            const float input = (float)(i - 1024) / 32.0f;
            if (kind == 2 || kind == 5) {
                const float t = input / 3.3f;
                const float a = kind == 2 ? 0.7407407760620117f : 0.9098918437957764f;
                const float b = kind == 2 ? 1.2592593431472778f : 1.0901081562042236f;
                const float diff = 1.0f / (a * expf(-2.0f * t) + b)
                    - 1.0f / (b * expf(2.0f * t) + a);
                table[i] = kind == 2 ? 3.3f * diff : 32.0f * 3.3f * diff;
            } else {
                table[i] = md_diode_shape(input, kind);
            }
        }
    }
    md_build_tube_table(st);
}

static float md_table_sample(const float *table, float position)
{
    int index = (int)position;
    float fraction;
    if (index < 0) index = 0;
    if (index > 2047) index = 2047;
    fraction = position - (float)index;
    if (fraction < 0.0f) fraction = 0.0f;
    if (fraction > 1.0f) fraction = 1.0f;
    return table[index] + (table[index + 1] - table[index]) * fraction;
}

static float md_tube_sample(const md_state *st, float input)
{
    float pos = 1000.0f + input * 100.0f;
    int index;
    float fraction;
    if (pos < 0.0f) pos = 0.0f;
    if (pos > 1997.0f) pos = 1997.0f;
    index = (int)pos;
    fraction = pos - (float)index;
    return st->tube_table[index] + (st->tube_table[index + 1] - st->tube_table[index]) * fraction;
}

static void md_tube_process(md_state *st, float left, float right, float current_drive)
{
    const float h = 3500.0018f;
    const float gain = current_drive * 1.6902757883f + 0.46415886283f;
    float shaped[2];
    st->tube.in_low[0] += st->tube_input_pole * (left * gain - st->tube.in_low[0]);
    st->tube.in_low[1] += st->tube_input_pole * (right * gain - st->tube.in_low[1]);
    {
        shaped[0] = md_tube_sample(st, st->tube.in_low[0] - st->tube.servo[0]);
        shaped[1] = md_tube_sample(st, st->tube.in_low[1] - st->tube.servo[1]);
    }
    for (int ch = 0; ch < 2; ++ch) {
        st->tube.servo[ch] = st->tube_servo_pole * st->tube.servo[ch]
            - shaped[ch] * 1.0e-5f * h * (1.0f - st->tube_servo_pole);
        st->tube.out_low[ch] += st->tube_output_pole * (shaped[ch] - st->tube.out_low[ch]);
        st->tube.output[ch] = shaped[ch] - st->tube.out_low[ch];
    }
}

static void md_warm_tube(md_state *st)
{
    const size_t frames = (size_t)nearbyintf((float)st->sr * 4.0f);
    const float step = frames > 1 ? 1.0f / (float)(frames - 1) : 1.0f;
    float warm = 0.0f;
    memset(&st->tube, 0, sizeof(st->tube));
    for (int ch = 0; ch < 2; ++ch) {
        st->tube.in_low[ch] += 1.0e-8f;
        st->tube.out_low[ch] += 1.0e-8f;
        st->tube.servo[ch] += 1.0e-8f;
    }
    for (size_t i = 0; i < frames; ++i) {
        warm += step;
        md_tube_process(st, 0.0f, 0.0f, warm);
    }
    for (int ch = 0; ch < 2; ++ch) {
        st->tube.in_low[ch] -= 1.0e-8f;
        st->tube.out_low[ch] -= 1.0e-8f;
        st->tube.servo[ch] -= 1.0e-8f;
    }
    st->init_tube = st->tube;
}

static void md_drive_gains(md_state *st, float drive)
{
    st->g9 = md_base10_gain((59.0f * drive + 1.0f) / 20.0f);
    st->g14 = md_base10_gain((1.0f + 59.0f * drive * drive) / 60.0f);
    st->g17 = md_base10_gain((1.0f + 11.0f * drive) / 12.0f);
    st->w17 = (1.0f - st->g17 / 30.0f) * (1.0f - st->g17 / 30.0f);
    st->q23 = powf(2.0f, 2.0f + 16.0f * powf(fmaxf(0.0f, 1.0f - drive), 2.5f));
}

static float md_shape(const md_state *st, int kind, float input, float current_drive)
{
    const float drive_squared = current_drive * current_drive;
    switch (kind) {
    case 0:
        return md_clip(input * (1.0f + 39.0f * drive_squared));
    case 1: case 2: case 3: case 4: case 5: {
        static const float scale[5] = { 4.0f, 4.0f, 3.0f, 4.0f, 4.0f };
        const float *table = st->tables[kind - 1];
        const float pos = 1024.0f + 32.0f * input * (1.0f + scale[kind - 1] * drive_squared);
        if (pos <= 0.0f) return table[0];
        if (pos >= 2048.0f) return table[2048];
        return md_table_sample(table, pos);
    }
    case 6:
        return input;
    case 7: case 8: {
        const float scaled = input * (1.0f + 19.0f * current_drive * current_drive
            * current_drive) * 20.1f;
        const float low = kind == 7 ? -19.0f : -1.0f;
        if (scaled > 19.0f) return (md_clip(scaled - 19.0f) + 19.0f) / 20.1f;
        if (scaled < low) return (md_clip(scaled - low) + low) / 20.1f;
        return scaled / 20.1f;
    }
    case 9: case 10: {
        const float scaled = input * st->g9;
        if (kind == 9) {
            const float comp = scaled * 16.0f;
            const float result = comp > 2.0f ? 3.0f - 1.0f / (comp - 1.0f)
                : comp < -15.0f ? -16.0f - 1.0f / (comp + 14.0f) : comp;
            return result / 16.0f;
        }
        return scaled >= 0.0f ? 1.0f - 1.0f / (scaled + 1.0f)
                              : -1.0f - 1.0f / (scaled - 1.0f);
    }
    case 11:
    {
        const float g = 1.0f + drive_squared * 0.4f * 5.8129210472f;
        return fminf(1.0f, fmaxf(-1.0f, md_clip(input * g * g * g)));
    }
    case 12: {
        const float g = 1.0f + drive_squared * 0.5f * 5.8129210472f, gain = g * g * g;
        const float scaled = input * gain;
        return md_clip((scaled - 3.0f * (scaled - md_clip(scaled))) / md_clip(gain));
    }
    case 13: case 15: case 16: {
        const float scale = kind == 15 ? 9.0f : 19.0f;
        const float scaled = input * (1.0f + scale * current_drive * current_drive * current_drive);
        const float lower = kind == 16 ? 0.0f : -1.0f;
        return fminf(1.0f, fmaxf(lower, scaled));
    }
    case 14: {
        const float scaled = fminf(1.5f, fmaxf(-1.5f, input * st->g14));
        return scaled - 0.14814814925f * scaled * scaled * scaled;
    }
    case 17: case 18: {
        const float gain = st->g17;
        const float width = st->w17;
        const float scaled = input * gain;
        float clipped;
        if (kind == 17) return fminf(1.0f, fmaxf(-width, scaled));
        clipped = fminf(1.0f, fmaxf(-1.0f, scaled));
        return clipped * width + fabsf(clipped) * (1.0f - width);
    }
    case 19: case 20: case 21: case 22: {
        const float scale = kind == 19 ? 1.5f : kind == 20 ? 3.0f : 2.5f;
        const float scaled = input * (1.0f + scale * drive_squared) + 1.0e-8f;
        if (kind == 19) return scaled * scaled * sinf(1.0f / (0.5f * scaled));
        if (kind == 20) return 0.5f * scaled + 0.5f * scaled * sinf(1.0f / (0.5f * scaled));
        if (kind == 21) return 0.8f * scaled + 0.2f * scaled * sinf(20.0f * scaled);
        return 0.8f * scaled + 0.2f * scaled * sinf(40.0f * scaled * scaled * scaled);
    }
    case 23: {
        const float quantize = st->q23;
        return floorf(input * quantize) / quantize;
    }
    default:
        return input;
    }
}

/* Half-band pair from TROPIC's own juce_dsp.h stand-in (elliptic all-pass method). */
static void md_hb_coeffs(md_hb *hb, int coefficients, double transition)
{
    const double pi = 3.141592653589793;
    double k = tan((1.0 - transition * 2.0) * pi / 4.0);
    double e, e4, q, root;
    int order;
    k *= k;
    root = pow(1.0 - k * k, 0.25);
    e = 0.5 * (1.0 - root) / (1.0 + root);
    e4 = e * e * e * e;
    q = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4)));
    order = coefficients * 2 + 1;
    hb->even_n = 0;
    hb->odd_n = 0;
    for (int index = 1; index <= coefficients; ++index) {
        double num = 0.0, den = 0.5, term = 1.0;
        for (int i = 0, sign = 1; fabs(term) > 1e-100; ++i, sign = -sign) {
            term = pow(q, (double)(i * (i + 1))) * (double)sign;
            num += term * sin((double)((i * 2 + 1) * index) * pi / (double)order);
        }
        num *= pow(q, 0.25);
        term = 1.0;
        for (int i = 1, sign = -1; fabs(term) > 1e-100; ++i, sign = -sign) {
            term = pow(q, (double)(i * i)) * (double)sign;
            den += term * cos((double)(i * 2 * index) * pi / (double)order);
        }
        {
            double w = num / den;
            double x;
            float coeff;
            w *= w;
            x = sqrt((1.0 - w * k) * (1.0 - w / k)) / (1.0 + w);
            coeff = (float)((1.0 - x) / (1.0 + x));
            if (index & 1) hb->even[hb->even_n++] = coeff;
            else hb->odd[hb->odd_n++] = coeff;
        }
    }
}

static float md_chain(const float *coeff, int n, float *mem, float x)
{
    for (int i = 0; i < n; ++i) {
        const float y = coeff[i] * (x - mem[2 * i + 1]) + mem[2 * i];
        mem[2 * i] = x;
        mem[2 * i + 1] = y;
        x = y;
    }
    return x;
}

static void md_hb_up_one(md_hb *hb, int ch, float x, float *out_even, float *out_odd)
{
    *out_even = md_chain(hb->even, hb->even_n, hb->mem[ch][0], x);
    *out_odd = md_chain(hb->odd, hb->odd_n, hb->mem[ch][1], x);
}

static void md_upsample(md_state *st, int ch, float x, float *out)
{
    float s0e, s0o;
    md_hb_up_one(&st->hb[0], ch, x, &s0e, &s0o);
    md_hb_up_one(&st->hb[1], ch, s0e, &out[0], &out[1]);
    md_hb_up_one(&st->hb[1], ch, s0o, &out[2], &out[3]);
}

static float md_hb_down_one(md_hb *hb, int ch, float in0, float in1)
{
    const float straight = md_chain(hb->even, hb->even_n, hb->mem[ch][2], in0);
    const float out = 0.5f * (straight + hb->held[ch]);
    hb->held[ch] = md_chain(hb->odd, hb->odd_n, hb->mem[ch][3], in1);
    return out;
}

static float md_downsample(md_state *st, int ch, const float *in)
{
    const float d0 = md_hb_down_one(&st->hb[1], ch, in[0], in[1]);
    const float d1 = md_hb_down_one(&st->hb[1], ch, in[2], in[3]);
    return md_hb_down_one(&st->hb[0], ch, d0, d1);
}

static float md_ladder_saturate(const md_state *st, float x)
{
    const float pos = (fminf(fmaxf(x, -5.0f), 5.0f) + 5.0f) * (float)((128 - 1) / 10.0);
    size_t i = (size_t)pos;
    float f;
    if (i >= 128 - 1) i = 128 - 2;
    f = pos - (float)i;
    return st->ladder_table[i] + f * (st->ladder_table[i + 1] - st->ladder_table[i]);
}

static float md_ladder_sample(md_state *st, md_ladder *l, float input, int ch)
{
    float *s = l->s[ch];
    const float p = l->pole;
    const float g = 1.0f - p;
    const float direct = g * (float)(1.0 / 1.3);
    const float delayed = g * (float)(0.3 / 1.3);
    const float in = l->gain * md_ladder_saturate(st, l->drive * input);
    const float a = in - 4.0f * l->reso * (l->gain2 * md_ladder_saturate(st, l->drive2 * s[4])
                                        - l->comp * in);
    const float b = delayed * s[0] + p * s[1] + direct * a;
    const float c = delayed * s[1] + p * s[2] + direct * b;
    const float d = delayed * s[2] + p * s[3] + direct * c;
    const float e = delayed * s[3] + p * s[4] + direct * d;
    s[0] = a; s[1] = b; s[2] = c; s[3] = d; s[4] = e;
    return a * l->mix[0] + b * l->mix[1] + c * l->mix[2] + d * l->mix[3] + e * l->mix[4];
}

static void md_ladder_update(md_ladder *l)
{
    if (l->pole_left > 0) {
        if (--l->pole_left == 0) l->pole = l->pole_target;
        else l->pole += l->pole_delta;
    }
    if (l->reso_left > 0) {
        if (--l->reso_left == 0) l->reso = l->reso_target;
        else l->reso += l->reso_delta;
    }
}

static void md_ladder_ramp_start(float *now, float target, float *delta, int *left,
                                 int frames)
{
    if (frames <= 0 || *now == target) {
        *now = target;
        *left = 0;
        return;
    }
    *left = frames;
    *delta = (target - *now) / (float)frames;
}

static void md_ladder_snap(md_ladder *l)
{
    l->pole = l->pole_target;
    l->pole_left = 0;
    l->reso = l->reso_target;
    l->reso_left = 0;
}

static void md_ladder_configure(md_ladder *l, int high, double rate, float cutoff_hz,
                                float reso_amount)
{
    float m[5] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    const int ramp_frames = (int)floor(0.05 * rate);
    const float new_pole = (float)exp(-6.283185307179586 * (double)cutoff_hz / rate);
    const float new_reso = 0.1f + 0.9f * reso_amount;
    if (l->pole_target != new_pole) {
        l->pole_target = new_pole;
        md_ladder_ramp_start(&l->pole, new_pole, &l->pole_delta, &l->pole_left, ramp_frames);
    }
    if (l->reso_target != new_reso) {
        l->reso_target = new_reso;
        md_ladder_ramp_start(&l->reso, new_reso, &l->reso_delta, &l->reso_left, ramp_frames);
    }
    l->drive = 1.2f;
    l->drive2 = 0.96f + 0.04f * l->drive;
    l->gain = (float)(0.3903 + 0.6103 * pow((double)l->drive, -2.642));
    l->gain2 = (float)(0.3903 + 0.6103 * pow((double)l->drive2, -2.642));
    if (high) {
        m[0] = 1.0f; m[1] = -4.0f; m[2] = 6.0f; m[3] = -4.0f; m[4] = 1.0f;
        l->comp = 0.0f;
    } else {
        m[4] = 1.0f;
        l->comp = 0.5f;
    }
    for (int i = 0; i < 5; ++i) l->mix[i] = m[i] * 1.2f;
}

/* A first guess of the make-up gain: a quiet and a middling sine through the shaper, set against themselves */
static float md_guess(md_state *st, int kind, float size, float push, float drive)
{
    float in = 1.0e-9f, out = 1.0e-9f, mean = 0.0f, y[96];
    md_tube kept = st->tube;
    md_drive_gains(st, drive);
    if (kind == 6) st->tube = st->init_tube;
    for (int i = 0; i < 96; ++i) {
        const float x = size * sinf(6.2831853f * (float)i / 48.0f);
        if (kind == 6) { md_tube_process(st, push * x, push * x, drive); y[i] = st->tube.output[0]; }
        else y[i] = md_shape(st, kind, push * x, drive);
        if (i >= 48) { in += x * x; mean += y[i] / 48.0f; }
    }
    for (int i = 48; i < 96; ++i) out += (y[i] - mean) * (y[i] - mean);
    st->tube = kept;
    md_drive_gains(st, st->drive);
    return fminf(fmaxf(sqrtf(in / out), 0.0003f), 32.0f);
}

static void md_voice_start(md_state *st, md_voice *v, int kind)
{
    memset(v, 0, sizeof(*v));
    v->kind = kind;
    v->lead = 1.0f;
    v->gain = md_guess(st, kind, 0.2f, st->input_target, (float)st->drive_control);
    if (st->dry_power < 1.0e-6f) st->dry_power = 1.0e-6f;
    v->power = st->dry_power / (v->gain * v->gain);
    v->young = (int)(0.08 * st->sr);
    if (kind == 6) {
        st->tube = st->init_tube;
        md_tube_process(st, 0.0f, 0.0f, (float)st->drive_control);
        v->dc[0] = st->tube.output[0];      /* start from its rest, without a thump */
        v->dc[1] = st->tube.output[1];
    }
}

static void md_voice_run(md_state *st, md_voice *v, float l, float r, float *out)
{
    float s[2];
    if (v->kind == 6) {
        md_tube_process(st, l, r, st->drive);
        s[0] = st->tube.output[0];
        s[1] = st->tube.output[1];
    } else {
        s[0] = md_shape(st, v->kind, l, st->drive);
        s[1] = md_shape(st, v->kind, r, st->drive);
    }
    for (int ch = 0; ch < 2; ++ch) {
        s[ch] -= v->dc[ch];
        v->dc[ch] += st->dc_coeff * s[ch];
    }
    if (v->kind == 24) {
        const float open = 1.0f - st->drive;
        v->counter += 0.01f + 0.99f * open * open * open;
        if (v->counter >= 1.0f) {
            v->counter -= 1.0f;
            v->held[0] = s[0];
            v->held[1] = s[1];
        }
        s[0] = v->held[0];
        s[1] = v->held[1];
    }
    out[0] = s[0] * v->gain;
    out[1] = s[1] * v->gain;
}

/* What the ear makes of a sample: a little less of the bass, both sides together */
static float md_hear(float *ear, float k, float l, float r)
{
    ear[0] += k * (l - ear[0]);
    ear[1] += k * (r - ear[1]);
    l -= 0.8f * ear[0];
    r -= 0.8f * ear[1];
    return 0.5f * (l * l + r * r);
}

/* Input or Drive has moved from what it was: the make-up gain moves with it at once, over this step, by what a sine as loud
 * as the sound says. The ear alone would come late, and the sound would jump out until then. */
static void md_voice_foresee(md_state *st, md_voice *v, float push, float drive, int n)
{
    const float size = fminf(fmaxf(1.6f * sqrtf(st->dry_power), 0.01f), 1.0f);
    const float was = md_guess(st, v->kind, size, push, drive);
    const float is = md_guess(st, v->kind, size, st->input_gain, st->drive);
    v->lead = powf(fminf(fmaxf(is / was, 0.5f), 2.0f), 1.0f / (float)n);
}

/* Once a base sample: the make-up gain follows the powers of the dry and the shaped sound, which move alike */
static void md_voice_follow(md_state *st, md_voice *v, float l, float r)
{
    const float undo = 1.0f / v->gain;
    const float p = md_hear(v->ear, st->ear_k, l * undo, r * undo);
    const float k = v->young > 0 ? st->quick_k : p > v->power ? st->up_k : st->down_k;
    float want;
    if (v->young > 0) --v->young;
    if (!(p < 1.0e12f)) return;
    if (v->lead != 1.0f) {
        v->gain = fminf(fmaxf(v->gain * v->lead, 0.0003f), 32.0f);
        v->power /= v->lead * v->lead;
    }
    v->power += k * (p - v->power);
    if (st->dry_power < 1.0e-6f || v->power < 1.0e-12f) return;
    want = fminf(fmaxf(sqrtf(st->dry_power / v->power), 0.0003f), 32.0f);
    v->gain += st->gain_k * (want - v->gain);
}

static void md_recompute(md_state *st)
{
    float drive_pct = md_clamp((float)st->rows_s[MD_DRIVE], 0.0f, 100.0f, 20.0f);
    float low = (float)st->rows_s[MD_LOW], high = (float)st->rows_s[MD_HIGH];
    st->kind = (int)lrint((double)md_clamp(st->rows[MD_KIND], 0.0f, 24.0f, 2.0f));
    st->drive_control = (double)(drive_pct / 100.0f);
    st->input_target = md_db((float)st->rows_s[MD_IN]);
    st->output_target = md_db((float)st->rows_s[MD_OUT]);
    st->dry_wet_target = st->rows_s[MD_MIX];
    st->lp_want = low >= 21900.0f ? 0.0f : 1.0f;       /* at their ends the two filters are out of the way */
    st->hp_want = high <= 20.1f ? 0.0f : 1.0f;
    md_ladder_configure(&st->lp, 0, st->sr * 4.0, low, 0.0f);
    md_ladder_configure(&st->hp, 1, st->sr * 4.0, high, 0.0f);
}

static void md_reset_state(md_state *st)
{
    st->input_gain = st->input_target;
    st->output_gain = st->output_target;
    st->drive = (float)st->drive_control;
    st->seen_push = st->input_gain;
    st->seen_drive = st->drive;
    st->dry_wet = st->dry_wet_target;
    st->lp_on = st->lp_want;
    st->hp_on = st->hp_want;
    st->dry_ear[0] = st->dry_ear[1] = 0.0f;
    st->dry_power = 0.0f;
    st->now = 0;
    st->fade_left = 0;
    md_voice_start(st, &st->voice[0], st->kind);
    md_ladder_snap(&st->lp);
    md_ladder_snap(&st->hp);
    memset(st->lp.s, 0, sizeof(st->lp.s));
    memset(st->hp.s, 0, sizeof(st->hp.s));
    for (int h = 0; h < 2; ++h) {
        memset(st->hb[h].mem, 0, sizeof(st->hb[h].mem));
        st->hb[h].held[0] = st->hb[h].held[1] = 0.0f;
    }
    st->scope_at = 0;
    memset(st->scope_x, 0, sizeof(st->scope_x));
}

#include "face.h"

static size_t md_size(float rate, const agm_files *files)
{
    (void)rate;
    (void)files;
    return sizeof(md_state) + sizeof(md_face);
}

static int md_open(void *me, float rate, const agm_files *files)
{
    md_state *st = (md_state *)me;
    double r = md_rate_or_default(rate);
    (void)files;
    if (!st) return 0;
    memset(st, 0, sizeof(*st) + sizeof(md_face));
    st->sr = r;
    st->dc_coeff = (float)(1.0 - exp(-62.831855773925781 / (r * 4.0)));
    st->ear_k = (float)(1.0 - exp(-6.2831853 * 250.0 / r));
    st->up_k = (float)(1.0 - exp(-1.0 / (0.15 * r)));
    st->down_k = (float)(1.0 - exp(-1.0 / (0.40 * r)));
    st->quick_k = (float)(1.0 - exp(-1.0 / (0.02 * r)));
    st->gain_k = (float)(1.0 - exp(-1.0 / (0.01 * r)));
    st->knob_k = (float)(1.0 - exp(-1.0 / (0.003 * r)));
    st->fade_len = (int)(0.025 * r);
    st->mix_step = 1.0 - exp(-1.0 / (0.020 * r * 4.0));
    {
        const float resistance = 500000.0f, h = 3500.0018f;
        const float f = (float)st->sr * 4.0f;
        st->tube_input_pole = 1.0f - expf(-1.0f / (resistance * 1.7e-12f * f * 60.0f));
        st->tube_servo_pole = expf(-1.0f / ((1.0f / (powf(2.0f, 2.3219280243f)
            * (1.0f / (1.0f / h + 0.00066666666f) * 6.28318548f))) * h * f));
        st->tube_output_pole = 1.0f - expf(-1.0f / ((1.0f / (powf(2.0f, 6.965784073f)
            * 3141592.75f)) * 500000.0f * f));
    }
    for (int i = 0; i < 128; ++i)
        st->ladder_table[i] = (float)tanh(-5.0 + 10.0 * (double)i / (double)(128 - 1));
    md_hb_coeffs(&st->hb[0], 6, 0.06);
    md_hb_coeffs(&st->hb[1], 3, 0.11);
    md_build_tables(st);
    md_warm_tube(st);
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
                double value = (k == MD_KIND || k == MD_MIX) ? target : old + w * (target - old);
                if (k != MD_KIND && k != MD_MIX
                    && fabs(target - value) <= 1e-7 * fmax(1.0, fabs(target))) value = target;
                if (value != old) {
                    st->rows_s[k] = value;
                    changed = 1;
                }
            }
            if (changed) md_recompute(st);
            else st->dirty = 0;
        }
        {
            md_voice *v = &st->voice[st->now], *old = &st->voice[!st->now];
            const int moved = fabsf(st->input_gain - st->seen_push) > 1.0e-4f * st->seen_push || st->drive != st->seen_drive;
            v->lead = old->lead = 1.0f;
            if (moved && st->fade_left == 0 && v->gain > 0.0f) {
                const int soon = (int)(0.02 * st->sr);
                md_voice_foresee(st, v, st->seen_push, st->seen_drive, n);
                if (v->young < soon) v->young = soon;       /* and the ear is quick while they move, for what the guess missed */
            }
            st->seen_push = st->input_gain;
            st->seen_drive = st->drive;
        }
        for (int sy = 0; sy < n; ++sy) {
            int i = done + sy;
            const float raw_l = in_l[i];
            const float raw_r = in_r[i];
            const float dry_l = (float)md_finite_value((double)raw_l);
            const float dry_r = (float)md_finite_value((double)raw_r);
            float up_l[4], up_r[4];
            float mixed_l[4], mixed_r[4];
            float result_l, result_r;
            float now_l = 0.0f, now_r = 0.0f, old_l = 0.0f, old_r = 0.0f, fade;
            md_voice *v = &st->voice[st->now], *old = &st->voice[!st->now];
            if (st->fade_left == 0 && v->kind != st->kind) {
                st->now = !st->now;
                old = v;
                v = &st->voice[st->now];
                md_voice_start(st, v, st->kind);
                st->fade_left = st->fade_len;
            }
            fade = (float)st->fade_left / (float)st->fade_len;
            fade = fade * fade * (3.0f - 2.0f * fade);
            st->input_gain += st->knob_k * (st->input_target - st->input_gain);
            if (st->drive != (float)st->drive_control) {
                st->drive += st->knob_k * ((float)st->drive_control - st->drive);
                if (fabsf(st->drive - (float)st->drive_control) < 1.0e-5f) st->drive = (float)st->drive_control;
                md_drive_gains(st, st->drive);
            }
            st->lp_on += st->knob_k * (st->lp_want - st->lp_on);
            st->hp_on += st->knob_k * (st->hp_want - st->hp_on);
            st->output_gain += st->knob_k * (st->output_target - st->output_gain);
            if (fabsf(st->output_gain - st->output_target) < 1.0e-5f) st->output_gain = st->output_target;
            md_upsample(st, 0, dry_l, up_l);
            md_upsample(st, 1, dry_r, up_r);
            for (int j = 0; j < 4; ++j) {
                float s[2], f;
                if (st->dry_wet != st->dry_wet_target) {
                    st->dry_wet += st->mix_step * (st->dry_wet_target - st->dry_wet);
                    if (fabs(st->dry_wet_target - st->dry_wet)
                        <= 1e-7 * fmax(1.0, fabs(st->dry_wet_target)))
                        st->dry_wet = st->dry_wet_target;
                }
                md_ladder_update(&st->lp);
                md_ladder_update(&st->hp);
                md_voice_run(st, v, st->input_gain * up_l[j], st->input_gain * up_r[j], s);
                now_l += 0.25f * s[0];
                now_r += 0.25f * s[1];
                if (fade > 0.0f) {
                    float o[2];
                    md_voice_run(st, old, st->input_gain * up_l[j], st->input_gain * up_r[j], o);
                    old_l += 0.25f * o[0];
                    old_r += 0.25f * o[1];
                    s[0] += fade * (o[0] - s[0]);
                    s[1] += fade * (o[1] - s[1]);
                }
                for (int ch = 0; ch < 2; ++ch) {
                    const float up = ch ? up_r[j] : up_l[j];
                    if (st->lp_on > 1.0e-6f || st->lp_want > 0.0f) {
                        f = md_ladder_sample(st, &st->lp, s[ch], ch);
                        s[ch] += st->lp_on * (f - s[ch]);
                    }
                    if (st->hp_on > 1.0e-6f || st->hp_want > 0.0f) {
                        f = md_ladder_sample(st, &st->hp, s[ch], ch);
                        s[ch] += st->hp_on * (f - s[ch]);
                    }
                    s[ch] = md_finite_sample((1.0 - st->dry_wet) * (double)up + st->dry_wet * (double)s[ch]);
                }
                mixed_l[j] = s[0];
                mixed_r[j] = s[1];
            }
            {
                const float p = md_hear(st->dry_ear, st->ear_k, dry_l, dry_r);
                const float k = v->young > 0 ? st->quick_k : p > st->dry_power ? st->up_k : st->down_k;
                if (p < 1.0e12f) st->dry_power += k * (p - st->dry_power);
                md_voice_follow(st, v, now_l, now_r);
                if (fade > 0.0f) md_voice_follow(st, old, old_l, old_r);
            }
            if (st->fade_left > 0) --st->fade_left;
            result_l = md_downsample(st, 0, mixed_l);
            result_r = md_downsample(st, 1, mixed_r);
            {
                float yl = md_limit(result_l);
                float yr = md_limit(result_r);
                if (st->dry_wet < 0.01) {
                    const double band = st->dry_wet / 0.01;
                    yl = md_limit((float)((1.0 - band) * (double)dry_l + band * (double)yl));
                    yr = md_limit((float)((1.0 - band) * (double)dry_r + band * (double)yr));
                }
                if (st->dry_wet == 0.0) {
                    yl = md_limit(md_finite_sample(
                        (raw_l == raw_l && fabsf(raw_l) <= MD_LIMIT) ? (double)raw_l : (double)dry_l));
                    yr = md_limit(md_finite_sample(
                        (raw_r == raw_r && fabsf(raw_r) <= MD_LIMIT) ? (double)raw_r : (double)dry_r));
                }
                if (st->output_gain != 1.0f) {
                    yl = md_limit(yl * st->output_gain);
                    yr = md_limit(yr * st->output_gain);
                }
                out_l[i] = yl;
                out_r[i] = yr;
            }
        }
        done += n;
    }
    if (io->light) for (int i = 0; i < AGM_SQUARES; ++i) io->light[i] = 0.0f;
    if (io->view) {
        md_scope(st, out_l, out_r, frames, io->view);
        md_look(st, (md_face *)(st + 1), io);
    }
}

AGM_EXPORT(atelier_eff_model_dist) = {
    sizeof(agm_module), AGM_ABI, "atelier.eff.model-dist",
    md_size, md_open, 0, md_say, md_render, 0, 0, 0
};

#include "drawn.h"
AGM_FACE(atelier_eff_model_dist) = { sizeof(agm_face), sizeof(dl_seen), dl_draw };
