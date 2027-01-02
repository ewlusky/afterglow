/* Filter effect module for the Atelier module kit (agm.h, ABI 1).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 * Stereo multimode filter effect: 15 types (ladder LP/HP 12/24, biquad BP/Notch, SVF 12/24,
 * comb, saturation, wavefolder) with cutoff, resonance, drive, comb, waveshaper and tone stages,
 * a cutoff that moves by itself, in the song's time if asked, or with how hard the sound plays.
 * Each side has a core of its own, and a change of type fades from the old core to the new.
 * Laws follow RackFilter in EffectRack.cpp and the TROPIC stand-in for the ladder in juce_dsp.h
 * (TROPIC's own published-maths code, not JUCE code), part of Solstice (MIT, Copyright (c) 2026
 * Ahmed Sabbour), with our fixes. */
#include <math.h>
#include <stddef.h>
#include <string.h>
#include "agm.h"

#define FL_ROWS 20
#define FL_LIMIT 15.999f
#define FL_SCOPE_KEPT 256
#define FL_PI 3.14159265358979323846
#define FL_BUTTER 0.70710678118654752

enum {
    FL_TYPE = 0, FL_CUTOFF = 1, FL_RES = 2, FL_DRIVE = 3, FL_COMB_DELAY = 4,
    FL_COMB_MIX = 5, FL_COMB_FB = 6, FL_BIAS = 7, FL_LEVEL = 8, FL_TONE_ON = 9,
    FL_TONE_POST = 10, FL_TONE_HP = 11, FL_TONE_LP = 12, FL_MIX = 13,
    FL_WOBBLE = 14, FL_WRATE = 15, FL_WSYNC = 16, FL_FOLLOW = 17, FL_SPREAD = 18, FL_OUT = 19
};

typedef struct { double b0, b1, b2, a1, a2; } fl_bq;
typedef struct { double z1, z2; } fl_hist;

typedef struct {                     /* one filter for one side */
    double sr;
    int type, tone_on, tone_post;
    double cutoff, resonance, drive_norm;
    double shape_drive, shape_level, shape_bias, shape_drive_step;
    double comb_mix, comb_feedback;
    size_t comb_cap, comb_write;
    double comb_delay_target, comb_delay_cur, comb_smooth;
    fl_bq first, second, first_step, second_step, tone_hp, tone_lp;
    fl_hist first_h, second_h, tone_hp_h, tone_lp_h;
    double sv_step, sv_damp, sv_step_step, sv_damp_step, low, band;
    double previous, envelope, dc, shaper[13];
    double env_step, dc_pole;
    double push, push_on, push_step, push_on_step;    /* drive for the types that have none of their own */
    double open, open_step, even, even_step;          /* how far the filter stands open, and what resonance added, taken back */
    float ladder_s[5];
    float ladder_pole, ladder_pole_target, ladder_pole_delta;
    int ladder_pole_left;
    float ladder_reso, ladder_reso_target, ladder_reso_delta;
    int ladder_reso_left;
    float ladder_drive, ladder_drive2, ladder_gain, ladder_gain2;
    float ladder_mix[5], ladder_comp;
    float ladder_step[4];            /* how drive, drive2, gain and gain2 walk to their new places */
    fl_bq tone_hp_step, tone_lp_step;
} fl_state;

typedef struct {
    double sr;
    int started, playing;
    float rows[FL_ROWS];
    double rows_s[FL_ROWS];
    fl_state now[2], old[2];         /* left and right, and what they were before a switch */
    int type, tone_on, tone_post;
    double fade;                     /* 1: only `now` sounds */
    double phase, rate, bpm, beat, pull, cycle_beats;   /* the wobble and the song's place */
    double loud, loud_up, loud_down;                    /* how hard the sound plays */
    double mix, level, mix_step, level_step;
    float ladder_table[128];
    float scope_x[FL_SCOPE_KEPT];
    int scope_at;
} fl_me;

static const float fl_defaults[FL_ROWS] = {
    1.0f, 1800.0f, 35.0f, 3.0f, 10.1f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f,
    0.0f, 10.0f, 11859.3f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f
};
static const float fl_min[FL_ROWS] = {
    0.0f, 20.0f, 0.0f, 0.0f, 0.2f, -1.0f, -1.0f, 0.0f, 0.0f, 0.0f,
    0.0f, 10.0f, 10.0f, 0.0f, 0.0f, 0.05f, 0.0f, -1.0f, 0.0f, -24.0f
};
static const float fl_max[FL_ROWS] = {
    14.0f, 15000.0f, 100.0f, 24.0f, 20.0f, 1.0f, 1.0f, 100.0f, 1.0f, 1.0f,
    1.0f, 11859.3f, 11859.3f, 1.0f, 1.0f, 12.0f, 1.0f, 1.0f, 1.0f, 12.0f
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

/* Four rings for the comb: left, right, and both as they were before a switch */
static double *fl_ring(fl_me *me, int which)
{
    return (double *)((unsigned char *)me + sizeof(fl_me)) + (size_t)which * me->now[0].comb_cap;
}

static double fl_fold(double input)
{
    double phase = fmod(input + 1.0, 4.0);
    if (phase < 0.0) phase += 4.0;
    return 1.0 - fabs(phase - 2.0);
}

static float fl_ladder_saturate(const float *table, float x)
{
    const float pos = (fminf(fmaxf(x, -5.0f), 5.0f) + 5.0f) * (float)((128 - 1) / 10.0);
    size_t i = (size_t)pos;
    float f;
    if (i >= 128 - 1) i = 128 - 2;
    f = pos - (float)i;
    return table[i] + f * (table[i + 1] - table[i]);
}

static float fl_ladder_sample(fl_state *st, const float *table, float input)
{
    float *s = st->ladder_s;
    const float p = st->ladder_pole;
    const float g = 1.0f - p;
    const float direct = g * (float)(1.0 / 1.3);
    const float delayed = g * (float)(0.3 / 1.3);
    const float in = st->ladder_gain * fl_ladder_saturate(table, st->ladder_drive * input);
    const float a = in - 4.0f * st->ladder_reso
        * (st->ladder_gain2 * fl_ladder_saturate(table, st->ladder_drive2 * s[4])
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
    st->ladder_drive += st->ladder_step[0];
    st->ladder_drive2 += st->ladder_step[1];
    st->ladder_gain += st->ladder_step[2];
    st->ladder_gain2 += st->ladder_step[3];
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
                                double drive_norm, int type, int at_once)
{
    const int ramp_frames = AGM_STEP;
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
    {
        const float second = 0.96f + 0.04f * amount;
        const float to[4] = { amount, second, (float)(0.3903 + 0.6103 * pow((double)amount, -2.642)),
                              (float)(0.3903 + 0.6103 * pow((double)second, -2.642)) };
        float *now[4] = { &st->ladder_drive, &st->ladder_drive2, &st->ladder_gain, &st->ladder_gain2 };
        for (int i = 0; i < 4; ++i) {
            if (at_once) *now[i] = to[i];
            st->ladder_step[i] = (to[i] - *now[i]) / AGM_STEP;
        }
    }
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

static double fl_smooth(double x)
{
    if (x <= 0.0) return 0.0;
    if (x >= 1.0) return 1.0;
    return x * x * (3.0 - 2.0 * x);
}

static fl_bq fl_towards(const fl_bq *from, const fl_bq *to)
{
    const double k = 1.0 / AGM_STEP;
    fl_bq s = { (to->b0 - from->b0) * k, (to->b1 - from->b1) * k, (to->b2 - from->b2) * k,
                (to->a1 - from->a1) * k, (to->a2 - from->a2) * k };
    return s;
}

static void fl_go(fl_bq *f, const fl_bq *s)
{
    f->b0 += s->b0; f->b1 += s->b1; f->b2 += s->b2; f->a1 += s->a1; f->a2 += s->a2;
}

/* Aims one core at these rows and this cutoff; it walks there in 32 frames, or stands there at once. */
static void fl_aim(fl_state *st, const double *rows, double cutoff, int type, int tone_on, int tone_post, int at_once)
{
    const double k = 1.0 / AGM_STEP, resonance = rows[FL_RES] / 100.0, drive_db = rows[FL_DRIVE], drive_norm = drive_db / 24.0;
    double angle, norm, q = 1.0, step = st->sv_step, damp = st->sv_damp, open = 0.0, even = 1.0;
    fl_bq first = st->first, second = st->second, tone_hp, tone_lp;
    const double shape = exp2(4.0 * drive_norm), push = pow(10.0, drive_db / 20.0);
    const int own = type == 0 || type == 1 || type == 4 || type == 5 || type == 13 || type == 14;   /* drives by itself */
    const double push_on = own ? 0.0 : fl_smooth(drive_db / 3.0);
    if (cutoff < 20.0) cutoff = 20.0;
    if (cutoff > 15000.0) cutoff = 15000.0;
    angle = fl_angle(cutoff, st->sr);
    norm = log(cutoff / 20.0) / log(750.0);
    st->type = type;
    st->tone_on = tone_on;
    st->tone_post = tone_post;
    st->cutoff = cutoff;
    st->shape_bias = rows[FL_BIAS] / 100.0;
    st->shape_level = (double)fl_mixer_gain((float)rows[FL_LEVEL]);
    st->comb_mix = rows[FL_COMB_MIX];
    st->comb_feedback = 0.97 * rows[FL_COMB_FB];
    st->comb_delay_target = fmin((double)st->comb_cap - 2.0, 1.0 + st->sr * fmin(0.02, fmax(0.0002, rows[FL_COMB_DELAY] / 1000.0)));
    if (type == 2 || type == 3) {
        q = (type == 3 ? 0.25 : 0.5) + 9.5 * resonance;
        first = fl_make(type == 2 ? 2 : 3, angle, q);
    } else if (type >= 10 && type <= 12) {
        const int response = type == 10 ? 0 : type == 12 ? 1 : 2;
        q = 0.5 + 9.5 * resonance;
        first = fl_make(response, angle, q);
        second = fl_make(response, angle, 0.95);
    } else if (type >= 7 && type <= 9) {
        step = fmin(1.26136756, 0.00247096 * exp(6.629075 * norm) * 48000.0 / st->sr);
        damp = fmin(2.0 - step, 2.0 - 1.9 * resonance);
        q = 1.0 / damp;
    }
    fl_ladder_configure(st, cutoff, resonance, drive_norm, type, at_once);
    /* A low pass that stands open passes the sound on untouched, and so does a high pass at the bottom */
    if (type == 0 || type == 1 || type == 7 || type == 10) open = fl_smooth((norm - 0.93) / 0.07) * (1.0 - fl_smooth(drive_db / 3.0));
    if (type == 4 || type == 5 || type == 9 || type == 12) open = (1.0 - fl_smooth(norm / 0.05)) * (1.0 - fl_smooth(drive_db / 3.0));
    /* What resonance adds to the loudness (or takes away) is made even */
    {
        static const float even_law[15][4] = {   /* measured on music: a + b * place + c * place^2 per resonance, and d * resonance^4 */
            { 8.9f, 30.8f, -56.7f, 5.4f },     /* LP12 */
            { 17.2f, -6.8f, -24.9f, 4.4f },     /* LP24 */
            { -35.7f, 73.3f, -78.3f, 9.4f },     /* BP */
            { 0.0f, 0.0f, 0.0f, 0.0f },     /* Notch */
            { -15.7f, 57.3f, -43.1f, 8.7f },     /* HP12 */
            { -15.5f, 52.2f, -37.5f, 7.3f },     /* HP24 */
            { 0.0f, 0.0f, 0.0f, 0.0f },     /* Comb */
            { 4.6f, 18.9f, -34.7f, 5.8f },     /* SV LP12 */
            { -10.1f, 68.7f, -70.3f, 8.1f },     /* SV BP12 */
            { -23.3f, 104.1f, -92.6f, 7.6f },     /* SV HP12 */
            { 32.2f, -18.0f, -17.8f, -7.3f },     /* SV LP24 */
            { -16.7f, 16.2f, -20.6f, 5.5f },     /* SV BP24 */
            { -14.7f, 123.1f, -97.5f, -9.1f },     /* SV HP24 */
            { 0.0f, 0.0f, 0.0f, 0.0f },     /* Saturation */
            { 0.0f, 0.0f, 0.0f, 0.0f },     /* Wavefolder */
        };
        const float *e = even_law[type];
        const double extra = resonance * ((double)e[0] + norm * ((double)e[1] + norm * (double)e[2]))
                           + resonance * resonance * resonance * resonance * (double)e[3];
        even = pow(10.0, fmax(-16.0, fmin(10.0, -extra)) * (1.0 - open) / 20.0);
    }
    tone_hp = fl_make(1, fl_angle(fmin(rows[FL_TONE_HP], 11859.3), st->sr), 1.0 / 1.4);
    tone_lp = fl_make(0, fl_angle(fmin(rows[FL_TONE_LP], 11859.3), st->sr), 1.0 / 1.4);
    if (at_once) {
        st->tone_hp = tone_hp; st->tone_lp = tone_lp;
        st->first = first; st->second = second;
        st->sv_step = step; st->sv_damp = damp;
        st->shape_drive = shape;
        st->push = push; st->push_on = push_on;
        st->open = open; st->even = even;
        fl_ladder_snap(st);
        st->comb_delay_cur = st->comb_delay_target;
    }
    st->tone_hp_step = fl_towards(&st->tone_hp, &tone_hp);
    st->tone_lp_step = fl_towards(&st->tone_lp, &tone_lp);
    st->first_step = fl_towards(&st->first, &first);
    st->second_step = fl_towards(&st->second, &second);
    st->sv_step_step = (step - st->sv_step) * k;
    st->sv_damp_step = (damp - st->sv_damp) * k;
    st->shape_drive_step = (shape - st->shape_drive) * k;
    st->push_step = (push - st->push) * k;
    st->push_on_step = (push_on - st->push_on) * k;
    st->open_step = (open - st->open) * k;
    st->even_step = (even - st->even) * k;
}

static double fl_tone(fl_state *st, double input)
{
    return fl_run(&st->tone_lp, fl_run(&st->tone_hp, input, &st->tone_hp_h), &st->tone_lp_h);
}

static double fl_shape(fl_state *st, double input)
{
    double shaped, output = 0.0, high;
    st->envelope += st->env_step * (fabs(input) - st->envelope);
    {
        double biased = st->shape_drive * input + 1.38 * st->shape_bias * st->envelope;
        shaped = st->type == 13 ? tanh(biased) : fl_fold(biased);
    }
    for (int i = 12; i > 0; --i) {
        st->shaper[i] = st->shaper[i - 1];
        output += fl_shaper_fir[i] * st->shaper[i];
    }
    st->shaper[0] = shaped;
    high = output - st->previous + st->dc_pole * st->dc;
    st->previous = output;
    st->dc = fl_clean(high);
    return st->shape_level * high;
}

static double fl_process_one(fl_state *st, const float *table, double *ring, double input)
{
    switch (st->type) {
    case 0: case 1: case 4: case 5:
        return (double)fl_ladder_sample(st, table, (float)input);
    case 2:
        return fl_run(&st->first, input, &st->first_h);
    case 3:
        return fl_run(&st->first, input, &st->first_h);
    case 7: case 8: case 9: {
        st->low += st->sv_step * st->band;
        {
            double high = input - st->low - st->sv_damp * st->band;
            st->band += st->sv_step * high;
            return st->type == 7 ? st->low : st->type == 8 ? 2.0 * st->band : high;
        }
    }
    case 10: case 11: case 12: {
        double a = fl_run(&st->first, input, &st->first_h);
        double out = fl_run(&st->second, a, &st->second_h);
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
        tap = ring[at0];
        tap += frac * (ring[at1] - tap);
        ring[st->comb_write] = fl_finite_value(input + st->comb_feedback * tap);
        return input + st->comb_mix * tap;
    }
    case 13: case 14:
        return fl_shape(st, input);
    default:
        return input;
    }
}

/* One side, one frame */
static double fl_side(fl_state *st, const float *table, double *ring, double dry)
{
    double x = dry, y;
    fl_go(&st->first, &st->first_step);
    fl_go(&st->second, &st->second_step);
    fl_go(&st->tone_hp, &st->tone_hp_step);
    fl_go(&st->tone_lp, &st->tone_lp_step);
    st->sv_step += st->sv_step_step;
    st->sv_damp += st->sv_damp_step;
    st->shape_drive += st->shape_drive_step;
    st->push += st->push_step;
    st->push_on += st->push_on_step;
    st->open += st->open_step;
    st->even += st->even_step;
    fl_ladder_update(st);
    st->comb_delay_cur += (st->comb_delay_target - st->comb_delay_cur) * st->comb_smooth;
    if (fabs(st->comb_delay_target - st->comb_delay_cur) < 1e-3) st->comb_delay_cur = st->comb_delay_target;
    if (st->tone_on && !st->tone_post) x = fl_tone(st, x);
    if (st->push_on > 0.0) {
        const double a = x * st->push;
        x += st->push_on * (1.6 * a / sqrt(1.0 + a * a * 6.0) / sqrt(sqrt(st->push)) - x);
    }
    y = fl_process_one(st, table, ring, x) * st->even;
    if (++st->comb_write >= st->comb_cap) st->comb_write = 0;
    if (st->tone_on && st->tone_post) y = fl_tone(st, y);
    if (st->open > 0.0) y = st->open >= 1.0 && !st->tone_on ? dry : y + st->open * (x - y);
    return y;
}

/* An empty core, ready to take over */
static void fl_empty(fl_state *st, double *ring)
{
    memset(ring, 0, st->comb_cap * sizeof(double));
    st->comb_write = 0;
    st->first_h = st->second_h = st->tone_hp_h = st->tone_lp_h = (fl_hist){ 0.0, 0.0 };
    st->low = st->band = st->previous = st->envelope = st->dc = 0.0;
    memset(st->shaper, 0, sizeof(st->shaper));
    memset(st->ladder_s, 0, sizeof(st->ladder_s));
}

/* Once per 32 frames: the wobble moves on, and both sides are told their cutoff. */
static void fl_move(fl_me *me, int at_once)
{
    static const double lengths[] = { 32, 24, 16, 12, 8, 6, 4, 3, 2, 1.5, 4.0 / 3.0, 1, 0.75, 2.0 / 3.0, 0.5, 0.375, 1.0 / 3.0, 0.25, 0.125 };
    const double *r = me->rows_s;
    const double seconds = (double)AGM_STEP / me->sr, db = r[FL_OUT];
    const double follow = 4.0 * r[FL_FOLLOW] * me->loud / (me->loud + 0.12);
    const double mix = r[FL_MIX], level = db == 0.0 ? 1.0 : pow(10.0, db / 20.0);
    int type = (int)lrint((double)me->rows[FL_TYPE]), on = me->rows[FL_TONE_ON] >= 0.5f, post = me->rows[FL_TONE_POST] >= 0.5f;
    double hz = r[FL_WRATE];

    me->cycle_beats = 0.0;
    if (me->rows[FL_WSYNC] >= 0.5f) {              /* the musical length nearest to the rate at this tempo */
        const double wanted = log(me->bpm / (60.0 * hz));
        double best = 1e9;
        for (int i = 0; i < (int)(sizeof lengths / sizeof lengths[0]); ++i) {
            const double off = fabs(log(lengths[i]) - wanted);
            if (off < best) { best = off; me->cycle_beats = lengths[i]; }
        }
        hz = me->bpm / (60.0 * me->cycle_beats);
    }
    me->rate = at_once ? hz : me->rate + 0.03 * (hz - me->rate);
    if (!at_once) me->phase += me->rate * seconds;
    if (me->playing) {
        if (me->cycle_beats > 0.0) {
            double gap = me->beat / me->cycle_beats - me->phase;
            gap -= floor(gap + 0.5);
            me->phase += (at_once ? 1.0 : me->pull) * gap;   /* glides to the song's place, never jumps */
        }
        if (!at_once) me->beat += seconds * me->bpm / 60.0;
    }
    me->phase -= floor(me->phase);

    if (at_once) { me->type = type; me->tone_on = on; me->tone_post = post; me->fade = 1.0; me->mix = mix; me->level = level; }
    else if (me->fade >= 1.0 && (type != me->type || on != me->tone_on || (post != me->tone_post && on))) {
        for (int ch = 0; ch < 2; ++ch) {           /* the old filter plays on while the new one fades in */
            me->old[ch] = me->now[ch];
            memcpy(fl_ring(me, 2 + ch), fl_ring(me, ch), me->now[ch].comb_cap * sizeof(double));
            fl_empty(&me->now[ch], fl_ring(me, ch));
        }
        me->type = type; me->tone_on = on; me->tone_post = post;
        me->fade = 0.0;
        at_once = 2;
    }
    for (int ch = 0; ch < 2; ++ch) {
        /* open on the beat, shut between; Spread turns the right side against the left */
        const double turn = cos(2.0 * FL_PI * (me->phase + (ch ? 0.5 * r[FL_SPREAD] : 0.0)));
        const double cutoff = r[FL_CUTOFF] * exp2(3.0 * r[FL_WOBBLE] * turn + follow);
        fl_aim(&me->now[ch], r, cutoff, me->type, me->tone_on, me->tone_post, at_once);
        if (me->fade < 1.0) fl_aim(&me->old[ch], r, cutoff, me->old[ch].type, me->old[ch].tone_on, me->old[ch].tone_post, 0);
    }
    me->mix_step = (mix - me->mix) / AGM_STEP;
    me->level_step = (level - me->level) / AGM_STEP;
}

static void fl_start(fl_me *me)
{
    for (int i = 0; i < FL_ROWS; ++i) me->rows_s[i] = (double)me->rows[i];
    me->loud = 0.0;
    if (!me->playing) me->phase = 0.0;
    for (int ch = 0; ch < 2; ++ch) fl_empty(&me->now[ch], fl_ring(me, ch));
    fl_move(me, 1);
}

#include "face.h"

static size_t fl_cap(double rate)
{
    return (size_t)(4.0 + rate * 0.02);
}

static size_t fl_size(float rate, const agm_files *files)
{
    (void)files;
    return sizeof(fl_me) + fl_cap(fl_rate_or_default(rate)) * 4 * sizeof(double) + sizeof(fl_face);
}

static int fl_open(void *mem, float rate, const agm_files *files)
{
    fl_me *me = (fl_me *)mem;
    double r = fl_rate_or_default(rate);
    (void)files;
    if (!me) return 0;
    memset(me, 0, fl_size(rate, files));
    me->sr = r;
    me->bpm = 120.0;
    me->pull = 1.0 - exp(-(double)AGM_STEP / (0.1 * r));
    me->loud_up = 1.0 - exp(-1.0 / (0.003 * r));
    me->loud_down = 1.0 - exp(-1.0 / (0.120 * r));
    for (int i = 0; i < 128; ++i)
        me->ladder_table[i] = (float)tanh(-5.0 + 10.0 * (double)i / (double)(128 - 1));
    for (int i = 0; i < FL_ROWS; ++i) me->rows[i] = fl_defaults[i];
    for (int ch = 0; ch < 2; ++ch) {
        fl_state *st = &me->now[ch];
        st->sr = r;
        st->comb_cap = fl_cap(r);
        st->comb_smooth = 1.0 - exp(-1.0 / (0.080 * r));
        st->env_step = 1.0 - exp(-45.0 / r);
        st->dc_pole = exp(-20.0 * FL_PI / r);
    }
    fl_start(me);
    return 1;
}

static void fl_say(void *mem, const agm_event *e)
{
    fl_me *me = (fl_me *)mem;
    if (!me || !e) return;
    switch (e->what) {
    case AGM_KNOB:
        if (e->index >= 0 && e->index < FL_ROWS)
            me->rows[e->index] = fl_clamp(e->v, fl_min[e->index], fl_max[e->index], fl_defaults[e->index]);
        break;
    case AGM_TEMPO:
        if (e->v >= 5.0f && e->v <= 2000.0f) me->bpm = (double)e->v;
        break;
    case AGM_BEAT:
        if (e->v == e->v && fabsf(e->v) <= 1.0e12f) { me->beat = (double)e->v; me->playing = 1; }
        break;
    case AGM_STOP:
        me->playing = 0;
        break;
    case AGM_QUIET:
        fl_start(me);
        break;
    default:
        break;
    }
}

static void fl_scope(fl_me *st, const float *l, const float *r, int frames, float *view)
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

static float fl_out(float raw, double y)
{
    if ((float)y == raw && fabsf(raw) <= FL_LIMIT) return raw;
    return fl_limit(fl_finite_sample(y));
}

static void fl_render(void *mem, const agm_io *io)
{
    fl_me *me = (fl_me *)mem;
    const int fading = 640;          /* about 13 ms at 48 kHz, 7 at 96 */
    double *ring[4];
    if (!me || !io) return;
    for (int k = 0; k < 4; ++k) ring[k] = fl_ring(me, k);
    if (!me->started) {
        fl_start(me);
        me->started = 1;
    }
    for (int done = 0; done < io->frames; done += AGM_STEP) {
        const double w = 1.0 - exp(-(double)AGM_STEP / (0.020 * me->sr));
        for (int k = 0; k < FL_ROWS; ++k) {
            const double target = (double)me->rows[k], old = me->rows_s[k];
            const int hz = k == FL_CUTOFF || k == FL_WRATE || k == FL_TONE_HP || k == FL_TONE_LP;   /* these walk in octaves */
            const double value = old == target ? target : hz ? old * pow(target / old, w) : old + w * (target - old);
            me->rows_s[k] = fabs(target - value) <= 1e-6 * fmax(1.0, fabs(target)) ? target : value;
        }
        fl_move(me, 0);
        for (int i = done; i < done + AGM_STEP; ++i) {
            const float raw[2] = { io->in[0][i], io->in[1][i] };
            double loud = 0.0, dry[2];
            for (int ch = 0; ch < 2; ++ch) {
                dry[ch] = fl_finite_value((double)raw[ch]);
                if (fabs(dry[ch]) > loud) loud = fabs(dry[ch]);
            }
            me->loud += (loud - me->loud) * (loud > me->loud ? me->loud_up : me->loud_down);
            me->mix += me->mix_step;
            me->level += me->level_step;
            for (int ch = 0; ch < 2; ++ch) {
                double wet = fl_side(&me->now[ch], me->ladder_table, ring[ch], dry[ch]);
                if (me->fade < 1.0) {
                    const double old = fl_side(&me->old[ch], me->ladder_table, ring[2 + ch], dry[ch]);
                    wet = old + fl_smooth(me->fade) * (wet - old);
                }
                io->out[ch][i] = fl_out(raw[ch], me->level * (dry[ch] + me->mix * (wet - dry[ch])));
            }
            if (me->fade < 1.0) me->fade += 1.0 / fading;
        }
        me->mix = me->rows_s[FL_MIX];
        if (me->rows_s[FL_OUT] == 0.0) me->level = 1.0;
    }
    if (io->light) for (int i = 0; i < AGM_SQUARES; ++i) io->light[i] = 0.0f;
    if (io->view) {
        fl_scope(me, io->out[0], io->out[1], io->frames, io->view);
        fl_look(me, (fl_face *)(void *)fl_ring(me, 4), io);    /* (it lies behind the four rings) */
    }
}

AGM_EXPORT(atelier_eff_filter) = {
    sizeof(agm_module), AGM_ABI, "atelier.eff.filter",
    fl_size, fl_open, 0, fl_say, fl_render, 0, 0, 0
};

#include "drawn.h"
AGM_FACE(atelier_eff_filter) = { sizeof(agm_face), sizeof(fx_seen), fx_draw };
