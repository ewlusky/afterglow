/* Filter effect module for the Atelier module kit (agm.h, ABI 1).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 * Stereo multimode filter effect: 15 types (ladder LP/HP 12/24, biquad BP/Notch, SVF 12/24,
 * comb, saturation, wavefolder) with cutoff, resonance, drive, comb, waveshaper and tone stages.
 * Laws follow RackFilter in EffectRack.cpp and the TROPIC stand-in for the ladder in juce_dsp.h
 * (TROPIC's own published-maths code, not JUCE code), part of Solstice (MIT, Copyright (c) 2026
 * Ahmed Sabbour), with our fixes. */
#include <math.h>
#include <stddef.h>
#include <string.h>
#include "agm.h"

#define FL_ROWS 14
#define FL_LIMIT 15.999f
#define FL_SCOPE_KEPT 256
#define FL_PI 3.14159265358979323846
#define FL_BUTTER 0.70710678118654752

enum {
    FL_TYPE = 0, FL_CUTOFF = 1, FL_RES = 2, FL_DRIVE = 3, FL_COMB_DELAY = 4,
    FL_COMB_MIX = 5, FL_COMB_FB = 6, FL_BIAS = 7, FL_LEVEL = 8, FL_TONE_ON = 9,
    FL_TONE_POST = 10, FL_TONE_HP = 11, FL_TONE_LP = 12, FL_MIX = 13
};

typedef struct { double b0, b1, b2, a1, a2; } fl_bq;
typedef struct { double z1, z2; } fl_hist;

typedef struct {
    double sr;
    int started, dirty;
    float rows[FL_ROWS];
    double rows_s[FL_ROWS];
    int type, tone_on, tone_post;
    double cutoff, resonance, drive_norm, drive_shape, shape_drive, shape_level, shape_bias, mix;
    double comb_mix, comb_feedback;
    size_t comb_cap, comb_write;
    double comb_delay_target, comb_delay_cur, comb_smooth;
    fl_bq first, second, tone_hp, tone_lp;
    fl_hist first_h[2], second_h[2], tone_hp_h[2], tone_lp_h[2];
    double sv_step, sv_damp, low[2], band[2];
    double previous[2], envelope[2], dc[2], shaper[2][13];
    double env_step, dc_pole;
    float ladder_s[2][5];
    float ladder_pole, ladder_pole_target, ladder_pole_delta;
    int ladder_pole_left;
    float ladder_reso, ladder_reso_target, ladder_reso_delta;
    int ladder_reso_left;
    float ladder_drive, ladder_drive2, ladder_gain, ladder_gain2;
    float ladder_mix[5], ladder_comp;
    float ladder_table[128];
    float scope_x[FL_SCOPE_KEPT];
    int scope_at;
} fl_state;

static const float fl_defaults[FL_ROWS] = {
    7.0f, 15000.0f, 0.0f, 0.0f, 10.1f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f,
    0.0f, 10.0f, 11859.3f, 1.0f
};
static const float fl_min[FL_ROWS] = {
    0.0f, 20.0f, 0.0f, 0.0f, 0.2f, -1.0f, -1.0f, 0.0f, 0.0f, 0.0f,
    0.0f, 10.0f, 10.0f, 0.0f
};
static const float fl_max[FL_ROWS] = {
    14.0f, 15000.0f, 100.0f, 24.0f, 20.0f, 1.0f, 1.0f, 100.0f, 1.0f, 1.0f,
    1.0f, 11859.3f, 11859.3f, 1.0f
};
static const double fl_shaper_fir[13] = {
    0.0, -0.000068, 0.001568, -0.013262, -0.038858, 0.169857, 0.515468,
    0.385156, 0.019040, -0.042570, 0.002738, 0.000791, -0.000157
};

static float fl_clamp(float v, float lo, float hi, float fallback)
{
    if (!(v == v)) return fallback;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static double fl_clean(double v)
{
    double a = fabs(v);
    if (a >= 1.0e-30 && a <= 1.7976931348623157e308) return v;
    return 0.0;
}

static double fl_finite_value(double v)
{
    if (!(fabs(v) <= 1.7976931348623157e308)) return 0.0;
    return v;
}

static float fl_finite_sample(double v)
{
    double lim = 3.4028234e38;
    v = fl_finite_value(v);
    if (v > lim) return 3.4028234e38f;
    if (v < -lim) return -3.4028234e38f;
    return (float)v;
}

static float fl_limit(float v)
{
    if (!(v == v)) return 0.0f;
    if (v > FL_LIMIT) return FL_LIMIT;
    if (v < -FL_LIMIT) return -FL_LIMIT;
    return v;
}

static double fl_rate_or_default(float rate)
{
    if (!(rate == rate) || rate < 8000.0f || rate > 192000.0f) return 48000.0;
    return (double)rate;
}

static double fl_mixer_point(int i)
{
    double min_gain = pow(10.0, -0.6);
    double t = (double)i / 127.0;
    return (pow(10.0, -0.6 * (1.0 - t)) - min_gain) / (1.0 - min_gain);
}

static float fl_mixer_gain(float value)
{
    double pos;
    int index, upper;
    double lower, up;
    if (!(fabsf(value) <= 3.4028234e38f)) return 0.0f;
    if (value < 0.0f) value = 0.0f;
    if (value > 1.0f) value = 1.0f;
    pos = (double)value * 127.0;
    index = (int)pos;
    if (index > 127) index = 127;
    upper = index + 1;
    if (upper > 127) upper = 127;
    lower = fl_mixer_point(index);
    up = fl_mixer_point(upper);
    return (float)(lower + (up - lower) * (pos - (double)index));
}

static double fl_angle(double hz, double sr)
{
    return 2.0 * FL_PI * fmin(hz / sr, 0.45);
}

static fl_bq fl_make(int response, double w, double q)
{
    fl_bq f;
    double bounded_q = fmax(0.1, q);
    double cosine = cos(w), sine = sin(w);
    double alpha = sine / (2.0 * bounded_q);
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a0 = 1.0, a1 = 0.0, a2 = 0.0, scale;
    if (response == 0) { /* lowpass */
        b0 = (1.0 - cosine) * 0.5; b1 = 1.0 - cosine; b2 = b0;
        a0 = 1.0 + alpha; a1 = -2.0 * cosine; a2 = 1.0 - alpha;
    } else if (response == 1) { /* highpass */
        b0 = (1.0 + cosine) * 0.5; b1 = -(1.0 + cosine); b2 = b0;
        a0 = 1.0 + alpha; a1 = -2.0 * cosine; a2 = 1.0 - alpha;
    } else if (response == 2) { /* bandpass */
        b0 = alpha; b1 = 0.0; b2 = -alpha;
        a0 = 1.0 + alpha; a1 = -2.0 * cosine; a2 = 1.0 - alpha;
    } else { /* notch */
        b0 = 1.0; b1 = -2.0 * cosine; b2 = 1.0;
        a0 = 1.0 + alpha; a1 = -2.0 * cosine; a2 = 1.0 - alpha;
    }
    scale = 1.0 / a0;
    f.b0 = b0 * scale; f.b1 = b1 * scale; f.b2 = b2 * scale;
    f.a1 = a1 * scale; f.a2 = a2 * scale;
    return f;
}

static double fl_run(const fl_bq *f, double input, fl_hist *h)
{
    double output = f->b0 * input + h->z1;
    h->z1 = fl_clean(f->b1 * input - f->a1 * output + h->z2);
    h->z2 = fl_clean(f->b2 * input - f->a2 * output);
    return output;
}

static double *fl_ring(fl_state *st)
{
    return (double *)((unsigned char *)st + sizeof(fl_state));
}

static double fl_fold(double input)
{
    double phase = fmod(input + 1.0, 4.0);
    if (phase < 0.0) phase += 4.0;
    return 1.0 - fabs(phase - 2.0);
}

static float fl_ladder_saturate(const fl_state *st, float x)
{
    const float pos = (fminf(fmaxf(x, -5.0f), 5.0f) + 5.0f) * (float)((128 - 1) / 10.0);
    size_t i = (size_t)pos;
    float f;
    if (i >= 128 - 1) i = 128 - 2;
    f = pos - (float)i;
    return st->ladder_table[i] + f * (st->ladder_table[i + 1] - st->ladder_table[i]);
}

static float fl_ladder_sample(fl_state *st, float input, int ch)
{
    float *s = st->ladder_s[ch];
    const float p = st->ladder_pole;
    const float g = 1.0f - p;
    const float direct = g * (float)(1.0 / 1.3);
    const float delayed = g * (float)(0.3 / 1.3);
    const float in = st->ladder_gain * fl_ladder_saturate(st, st->ladder_drive * input);
    const float a = in - 4.0f * st->ladder_reso
        * (st->ladder_gain2 * fl_ladder_saturate(st, st->ladder_drive2 * s[4])
           - st->ladder_comp * in);
    const float b = delayed * s[0] + p * s[1] + direct * a;
    const float c = delayed * s[1] + p * s[2] + direct * b;
    const float d = delayed * s[2] + p * s[3] + direct * c;
    const float e = delayed * s[3] + p * s[4] + direct * d;
    s[0] = a; s[1] = b; s[2] = c; s[3] = d; s[4] = e;
    return a * st->ladder_mix[0] + b * st->ladder_mix[1] + c * st->ladder_mix[2]
         + d * st->ladder_mix[3] + e * st->ladder_mix[4];
}

static void fl_ladder_update(fl_state *st)
{
    if (st->ladder_pole_left > 0) {
        if (--st->ladder_pole_left == 0) st->ladder_pole = st->ladder_pole_target;
        else st->ladder_pole += st->ladder_pole_delta;
    }
    if (st->ladder_reso_left > 0) {
        if (--st->ladder_reso_left == 0) st->ladder_reso = st->ladder_reso_target;
        else st->ladder_reso += st->ladder_reso_delta;
    }
}

static void fl_ladder_ramp_start(float *now, float target, float *delta, int *left,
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

static void fl_ladder_snap(fl_state *st)
{
    st->ladder_pole = st->ladder_pole_target;
    st->ladder_pole_left = 0;
    st->ladder_reso = st->ladder_reso_target;
    st->ladder_reso_left = 0;
}

static void fl_ladder_configure(fl_state *st, double cutoff, double resonance,
                                double drive_norm, int type)
{
    const int ramp_frames = (int)floor(0.05 * st->sr);
    const float new_pole = (float)exp(-6.283185307179586 * (double)(float)cutoff / st->sr);
    const float new_reso = 0.1f + 0.9f * (float)resonance;
    float m[5] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    const float amount = (float)(1.2 + 8.8 * drive_norm);
    if (st->ladder_pole_target != new_pole) {
        st->ladder_pole_target = new_pole;
        fl_ladder_ramp_start(&st->ladder_pole, new_pole, &st->ladder_pole_delta,
                             &st->ladder_pole_left, ramp_frames);
    }
    if (st->ladder_reso_target != new_reso) {
        st->ladder_reso_target = new_reso;
        fl_ladder_ramp_start(&st->ladder_reso, new_reso, &st->ladder_reso_delta,
                             &st->ladder_reso_left, ramp_frames);
    }
    st->ladder_drive = amount;
    st->ladder_drive2 = 0.96f + 0.04f * amount;
    st->ladder_gain = (float)(0.3903 + 0.6103 * pow((double)amount, -2.642));
    st->ladder_gain2 = (float)(0.3903 + 0.6103 * pow((double)st->ladder_drive2, -2.642));
    if (type == 0) {
        m[2] = 1.0f;
        st->ladder_comp = 0.5f;
    } else if (type == 1) {
        m[4] = 1.0f;
        st->ladder_comp = 0.5f;
    } else if (type == 4) {
        m[0] = 1.0f; m[1] = -2.0f; m[2] = 1.0f;
        st->ladder_comp = 0.0f;
    } else if (type == 5) {
        m[0] = 1.0f; m[1] = -4.0f; m[2] = 6.0f; m[3] = -4.0f; m[4] = 1.0f;
        st->ladder_comp = 0.0f;
    } else {
        m[4] = 1.0f;
        st->ladder_comp = 0.5f;
    }
    for (int i = 0; i < 5; ++i) st->ladder_mix[i] = m[i] * 1.2f;
}

static void fl_recompute(fl_state *st)
{
    static const double freqs_norm = 0.0;
    double cutoff = (double)fl_clamp((float)st->rows_s[FL_CUTOFF], 20.0f, 15000.0f, 15000.0f);
    double resonance = (double)fl_clamp((float)st->rows_s[FL_RES], 0.0f, 100.0f, 0.0f) / 100.0;
    double drive_db = (double)fl_clamp((float)st->rows_s[FL_DRIVE], 0.0f, 24.0f, 0.0f);
    double comb_ms = (double)fl_clamp((float)st->rows_s[FL_COMB_DELAY], 0.2f, 20.0f, 10.1f);
    double comb_mix = (double)fl_clamp((float)st->rows_s[FL_COMB_MIX], -1.0f, 1.0f, 0.0f);
    double comb_fb = (double)fl_clamp((float)st->rows_s[FL_COMB_FB], -1.0f, 1.0f, 0.0f);
    double bias = (double)fl_clamp((float)st->rows_s[FL_BIAS], 0.0f, 100.0f, 0.0f) / 100.0;
    double level = (double)fl_clamp((float)st->rows_s[FL_LEVEL], 0.0f, 1.0f, 1.0f);
    double tone_hp = (double)fl_clamp((float)st->rows_s[FL_TONE_HP], 10.0f, 11859.3f, 10.0f);
    double tone_lp = (double)fl_clamp((float)st->rows_s[FL_TONE_LP], 10.0f, 11859.3f, 11859.3f);
    double mix = (double)fl_clamp((float)st->rows_s[FL_MIX], 0.0f, 1.0f, 1.0f);
    int type = (int)lrint((double)fl_clamp((float)st->rows[FL_TYPE], 0.0f, 14.0f, 7.0f));
    double angle = fl_angle(cutoff, st->sr);
    double norm = log(fmax(20.0, cutoff) / 20.0) / log(750.0);
    double drive_norm = drive_db / 24.0;
    if (type < 0) type = 0;
    if (type > 14) type = 14;
    st->type = type;
    st->tone_on = st->rows_s[FL_TONE_ON] >= 0.5;
    st->tone_post = st->rows_s[FL_TONE_POST] >= 0.5;
    st->cutoff = cutoff;
    st->resonance = resonance;
    st->drive_norm = drive_norm;
    st->drive_shape = exp2(4.0 * drive_norm);
    st->shape_bias = bias;
    st->shape_level = (double)fl_mixer_gain((float)level);
    st->comb_mix = comb_mix;
    st->comb_feedback = 0.99 * comb_fb;
    st->comb_cap = (size_t)(1.0 + st->sr * 0.02);
    if (st->comb_cap < 1) st->comb_cap = 1;
    st->comb_delay_target = 1.0 + st->sr * fmin(0.02, fmax(0.0002, comb_ms / 1000.0));
    if (type == 2 || type == 3) {
        int response = type == 2 ? 2 : 3;
        double q = (type == 3 ? 0.25 : 0.5) + 9.5 * resonance;
        st->first = fl_make(response, angle, q);
    } else if (type >= 10 && type <= 12) {
        int response = type == 10 ? 0 : type == 12 ? 1 : 2;
        double q = 0.5 + 9.5 * resonance;
        st->first = fl_make(response, angle, q);
        st->second = fl_make(response, angle, 0.95);
    }
    if (type >= 7 && type <= 9) {
        st->sv_step = fmin(1.26136756,
            0.00247096 * exp(6.629075 * norm) * 48000.0 / st->sr);
        st->sv_damp = fmin(2.0 - st->sv_step, 2.0 - 1.9 * resonance);
    }
    fl_ladder_configure(st, cutoff, resonance, drive_norm, type);
    st->tone_hp = fl_make(1, fl_angle(tone_hp, st->sr), 1.0 / 1.4);
    st->tone_lp = fl_make(0, fl_angle(tone_lp, st->sr), 1.0 / 1.4);
    st->shape_drive = exp2(4.0 * drive_norm);
    st->env_step = 1.0 - exp(-45.0 / st->sr);
    st->dc_pole = exp(-20.0 * FL_PI / st->sr);
    st->mix = mix;
    (void)freqs_norm;
}

static double fl_tone(fl_state *st, double input, int ch)
{
    return fl_run(&st->tone_lp, fl_run(&st->tone_hp, input, &st->tone_hp_h[ch]), &st->tone_lp_h[ch]);
}

static double fl_shape(fl_state *st, double input, int ch)
{
    double shaped, output = 0.0, high;
    st->envelope[ch] += st->env_step * (fabs(input) - st->envelope[ch]);
    {
        double biased = st->shape_drive * input + 1.38 * st->shape_bias * st->envelope[ch];
        shaped = st->type == 13 ? tanh(biased) : fl_fold(biased);
    }
    for (int i = 12; i > 0; --i) {
        st->shaper[ch][i] = st->shaper[ch][i - 1];
        output += fl_shaper_fir[i] * st->shaper[ch][i];
    }
    st->shaper[ch][0] = shaped;
    high = output - st->previous[ch] + st->dc_pole * st->dc[ch];
    st->previous[ch] = output;
    st->dc[ch] = fl_clean(high);
    return st->shape_level * high;
}

static double fl_process_one(fl_state *st, double *ring, double input, int ch)
{
    switch (st->type) {
    case 0: case 1: case 4: case 5:
        return (double)fl_ladder_sample(st, (float)input, ch);
    case 2:
        return fl_run(&st->first, input, &st->first_h[ch]);
    case 3:
        return fl_run(&st->first, input, &st->first_h[ch]);
    case 7: case 8: case 9: {
        st->low[ch] += st->sv_step * st->band[ch];
        {
            double high = input - st->low[ch] - st->sv_damp * st->band[ch];
            st->band[ch] += st->sv_step * high;
            return st->type == 7 ? st->low[ch] : st->type == 8 ? 2.0 * st->band[ch] : high;
        }
    }
    case 10: case 11: case 12: {
        double a = fl_run(&st->first, input, &st->first_h[ch]);
        double out = fl_run(&st->second, a, &st->second_h[ch]);
        return st->type == 11 ? out * 0.684 : out;
    }
    case 6: { /* comb, linear fractional read so the delay can glide (source allpass clicks) */
        size_t cap = st->comb_cap;
        double frames, frac, tap;
        size_t len, at0, at1;
        frames = st->comb_delay_cur;
        if (frames < 1.0) frames = 1.0;
        if (frames > (double)cap) frames = (double)cap;
        len = (size_t)frames;
        if (len < 1) len = 1;
        if (len > cap) len = cap;
        frac = frames - floor(frames);
        at0 = (st->comb_write + cap - len) % cap;
        at1 = at0 == 0 ? cap - 1 : at0 - 1;
        tap = ring[at0 * 2 + (size_t)ch];
        tap += frac * (ring[at1 * 2 + (size_t)ch] - tap);
        ring[st->comb_write * 2 + (size_t)ch] = fl_finite_value(input + st->comb_feedback * tap);
        return input + st->comb_mix * tap;
    }
    case 13: case 14:
        return fl_shape(st, input, ch);
    default:
        return input;
    }
}

static void fl_reset_state(fl_state *st)
{
    double *ring = fl_ring(st);
    size_t values = st->comb_cap * 2;
    memset(ring, 0, values * sizeof(double));
    st->comb_write = 0;
    st->comb_delay_cur = st->comb_delay_target;
    st->first_h[0] = st->first_h[1] = (fl_hist){ 0.0, 0.0 };
    st->second_h[0] = st->second_h[1] = (fl_hist){ 0.0, 0.0 };
    st->tone_hp_h[0] = st->tone_hp_h[1] = (fl_hist){ 0.0, 0.0 };
    st->tone_lp_h[0] = st->tone_lp_h[1] = (fl_hist){ 0.0, 0.0 };
    st->low[0] = st->low[1] = 0.0;
    st->band[0] = st->band[1] = 0.0;
    st->previous[0] = st->previous[1] = 0.0;
    st->envelope[0] = st->envelope[1] = 0.0;
    st->dc[0] = st->dc[1] = 0.0;
    st->shaper[0][0] = st->shaper[1][0] = 0.0;
    memset(st->shaper, 0, sizeof(st->shaper));
    memset(st->ladder_s, 0, sizeof(st->ladder_s));
    fl_ladder_snap(st);
    st->scope_at = 0;
    memset(st->scope_x, 0, sizeof(st->scope_x));
}

static size_t fl_size(float rate, const agm_files *files)
{
    double r = fl_rate_or_default(rate);
    size_t cap = (size_t)(1.0 + r * 0.02);
    if (cap < 1) cap = 1;
    (void)files;
    return sizeof(fl_state) + cap * 2 * sizeof(double);
}

static int fl_open(void *me, float rate, const agm_files *files)
{
    fl_state *st = (fl_state *)me;
    double r = fl_rate_or_default(rate);
    (void)files;
    if (!st) return 0;
    memset(st, 0, sizeof(*st));
    st->sr = r;
    for (int i = 0; i < 128; ++i)
        st->ladder_table[i] = (float)tanh(-5.0 + 10.0 * (double)i / (double)(128 - 1));
    for (int i = 0; i < FL_ROWS; ++i) {
        st->rows[i] = fl_defaults[i];
        st->rows_s[i] = (double)fl_defaults[i];
    }
    st->comb_smooth = 1.0 - exp(-1.0 / (0.080 * r));
    fl_recompute(st);
    fl_reset_state(st);
    return 1;
}

static void fl_say(void *me, const agm_event *e)
{
    fl_state *st = (fl_state *)me;
    if (!st || !e) return;
    switch (e->what) {
    case AGM_KNOB:
        if (e->index >= 0 && e->index < FL_ROWS) {
            st->rows[e->index] = fl_clamp(e->v, fl_min[e->index], fl_max[e->index],
                                          fl_defaults[e->index]);
            if (!st->started) st->rows_s[e->index] = (double)st->rows[e->index];
            st->dirty = 1;
        }
        break;
    case AGM_QUIET:
        for (int i = 0; i < FL_ROWS; ++i) st->rows_s[i] = (double)st->rows[i];
        fl_recompute(st);
        fl_reset_state(st);
        st->dirty = 0;
        break;
    default:
        break;
    }
}

static void fl_scope(fl_state *st, const float *l, const float *r, int frames, float *view)
{
    float peak = 0.0f;
    int i, start = 0;
    for (i = 0; i + 4 <= frames; i += 4) {
        st->scope_x[st->scope_at] = 0.125f * (l[i] + l[i + 1] + l[i + 2] + l[i + 3] +
                                              r[i] + r[i + 1] + r[i + 2] + r[i + 3]);
        st->scope_at = (st->scope_at + 1) % FL_SCOPE_KEPT;
    }
#define FL_SCOPE_X(n) st->scope_x[(st->scope_at + (n)) % FL_SCOPE_KEPT]
    for (i = 1; i < FL_SCOPE_KEPT - 126 && !start; ++i)
        if (FL_SCOPE_X(i - 1) < 0.0f && FL_SCOPE_X(i) >= 0.0f) start = i;
    for (i = 0; i < 64; ++i) {
        float v = 4.0f * FL_SCOPE_X(start + 2 * i);
        view[i] = 0.5f + 0.5f * v / (1.0f + fabsf(v));
    }
    for (i = 0; i < FL_SCOPE_KEPT; ++i)
        if (fabsf(st->scope_x[i]) > peak) peak = fabsf(st->scope_x[i]);
    view[64] = peak > 0.25f ? 1.0f : 4.0f * peak;
    for (i = 65; i < AGM_VIEW; ++i) view[i] = 0.0f;
#undef FL_SCOPE_X
}

static void fl_render(void *me, const agm_io *io)
{
    fl_state *st = (fl_state *)me;
    double *ring;
    const float *in_l, *in_r;
    float *out_l, *out_r;
    int done = 0, frames;

    if (!st || !io) return;
    frames = io->frames;
    ring = fl_ring(st);
    in_l = io->in[0];
    in_r = io->in[1];
    out_l = io->out[0];
    out_r = io->out[1];
    if (!st->started) {
        for (int k = 0; k < FL_ROWS; ++k) st->rows_s[k] = (double)st->rows[k];
        fl_recompute(st);
        fl_reset_state(st);
        st->dirty = 0;
        st->started = 1;
    }
    while (done < frames) {
        int n = frames - done;
        if (n > AGM_STEP) n = AGM_STEP;
        if (st->dirty) {
            double w = 1.0 - exp(-(double)n / (0.020 * st->sr));
            int changed = 0;
            for (int k = 0; k < FL_ROWS; ++k) {
                double target = (double)st->rows[k];
                double old = st->rows_s[k];
                double value = (k == FL_TYPE) ? target : old + w * (target - old);
                if (k != FL_TYPE && fabs(target - value) <= 1e-7 * fmax(1.0, fabs(target))) value = target;
                if (value != old) {
                    st->rows_s[k] = value;
                    changed = 1;
                }
            }
            if (changed) fl_recompute(st);
            else st->dirty = 0;
        }
        for (int sy = 0; sy < n; ++sy) {
            int i = done + sy;
            double dry_l = fl_finite_value((double)in_l[i]);
            double dry_r = fl_finite_value((double)in_r[i]);
            double wet_l, wet_r;
            if (st->type == 0 || st->type == 1 || st->type == 4 || st->type == 5)
                fl_ladder_update(st);
            if (st->type == 6) {
                st->comb_delay_cur += (st->comb_delay_target - st->comb_delay_cur) * st->comb_smooth;
                if (fabs(st->comb_delay_target - st->comb_delay_cur) < 1e-3)
                    st->comb_delay_cur = st->comb_delay_target;
            }
            wet_l = st->tone_on && !st->tone_post ? fl_tone(st, dry_l, 0) : dry_l;
            wet_r = st->tone_on && !st->tone_post ? fl_tone(st, dry_r, 1) : dry_r;
            wet_l = fl_process_one(st, ring, wet_l, 0);
            wet_r = fl_process_one(st, ring, wet_r, 1);
            if (st->comb_cap) {
                if (++st->comb_write == st->comb_cap) st->comb_write = 0;
            }
            if (st->tone_on && st->tone_post) {
                wet_l = fl_tone(st, wet_l, 0);
                wet_r = fl_tone(st, wet_r, 1);
            }
            {
                float yl = fl_limit(fl_finite_sample(dry_l + st->mix * (wet_l - dry_l)));
                float yr = fl_limit(fl_finite_sample(dry_r + st->mix * (wet_r - dry_r)));
                if (st->mix == 0.0) {
                    yl = (in_l[i] == in_l[i] && fabsf(in_l[i]) <= FL_LIMIT) ? in_l[i] : yl;
                    yr = (in_r[i] == in_r[i] && fabsf(in_r[i]) <= FL_LIMIT) ? in_r[i] : yr;
                }
                out_l[i] = yl;
                out_r[i] = yr;
            }
        }
        done += n;
    }
    if (io->light) for (int i = 0; i < AGM_SQUARES; ++i) io->light[i] = 0.0f;
    if (io->view) fl_scope(st, out_l, out_r, frames, io->view);
}

AGM_EXPORT(atelier_eff_filter) = {
    sizeof(agm_module), AGM_ABI, "atelier.eff.filter",
    fl_size, fl_open, 0, fl_say, fl_render, 0, 0, 0
};
