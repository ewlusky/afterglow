/* Chorus effect module for the Atelier module kit (agm.h, ABI 1).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 * Clean-room stereo chorus with swept delay, rotated right channel, side-chain filters and
 * measured dry/wet table. No externals; all state lives in the copy. */
#include <math.h>
#include <string.h>
#include "agm.h"

#define CH_PI 3.14159265358979323846
#define CH_TWO_PI 6.28318530717958647692
#define CH_ROWS 4
#define CH_LIMIT 15.999f
#define CH_MAX_DELAY 4096
#define CH_SCOPE_KEPT 256

enum { CH_DEPTH = 0, CH_SPEED = 1, CH_WIDTH = 2, CH_MIX = 3 };

typedef struct {
    double b0, b1, b2, a1, a2;
} ch_biquad;

typedef struct {
    double rate;
    int started;
    float rows[CH_ROWS];
    float rows_s[CH_ROWS];
    double delay_rate;
    double center_frames;
    double excursion;
    double advance;
    double right_sin, right_cos;
    double gain_dry, gain_wet;
    double delay_smooth;
    int delay_len;
    int write;
    double phase;
    double center, sine, cosine;
    float delay[CH_MAX_DELAY][2];
    ch_biquad hp, lp;
    double hp_z1[2], hp_z2[2], lp_z1[2], lp_z2[2];
    double prev_input[2];
    float scope_x[CH_SCOPE_KEPT];
    int scope_at;
} ch_state;

static const float ch_defaults[CH_ROWS] = { 2.2f, 0.37f, 15.0f, 0.25f };
static const float ch_min[CH_ROWS] = { 1.0f, 0.1f, 0.0f, 0.0f };
static const float ch_max[CH_ROWS] = { 5.0f, 1.0f, 60.0f, 1.0f };

static float ch_clamp(float v, float lo, float hi)
{
    if (!(v == v)) return lo;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static double ch_clean(double v)
{
    double a;
    if (!(v == v)) return 0.0;
    a = fabs(v);
    if (a < 1.0e-30 || a > 1.7976931348623157e308) return 0.0;
    return v;
}

static double ch_finite_value(float v)
{
    if (!(v == v)) return 0.0;
    if (v > 3.4028234e38f) return 0.0;
    if (v < -3.4028234e38f) return 0.0;
    return (double)v;
}

static float ch_finite_sample(double v)
{
    if (!(v == v)) return 0.0f;
    if (v > 3.4028234e38) return 3.4028234e38f;
    if (v < -3.4028234e38) return -3.4028234e38f;
    return (float)v;
}

static float ch_limit(float v)
{
    if (!(v == v)) return 0.0f;
    if (v > CH_LIMIT) return CH_LIMIT;
    if (v < -CH_LIMIT) return -CH_LIMIT;
    return v;
}

static double ch_angle(double freq, double sr)
{
    double r = freq / sr;
    if (r > 0.45) r = 0.45;
    return CH_TWO_PI * r;
}

static ch_biquad ch_biquad_highpass(double w, double q)
{
    ch_biquad f;
    double c = cos(w), s = sin(w), alpha = s / (2.0 * q), a0;
    f.b0 = (1.0 + c) * 0.5;
    f.b1 = -(1.0 + c);
    f.b2 = f.b0;
    a0 = 1.0 + alpha;
    f.a1 = -2.0 * c;
    f.a2 = 1.0 - alpha;
    f.b0 /= a0; f.b1 /= a0; f.b2 /= a0; f.a1 /= a0; f.a2 /= a0;
    return f;
}

static ch_biquad ch_biquad_lowpass(double w, double q)
{
    ch_biquad f;
    double c = cos(w), s = sin(w), alpha = s / (2.0 * q), a0;
    f.b0 = (1.0 - c) * 0.5;
    f.b1 = 1.0 - c;
    f.b2 = f.b0;
    a0 = 1.0 + alpha;
    f.a1 = -2.0 * c;
    f.a2 = 1.0 - alpha;
    f.b0 /= a0; f.b1 /= a0; f.b2 /= a0; f.a1 /= a0; f.a2 /= a0;
    return f;
}

static double ch_biquad_run(const ch_biquad *f, double in, double *z1, double *z2)
{
    double out = f->b0 * in + *z1;
    *z1 = ch_clean(f->b1 * in - f->a1 * out + *z2);
    *z2 = ch_clean(f->b2 * in - f->a2 * out);
    return out;
}

/* Measured dry/wet table from the audited chorus semantics. */
static void ch_mix_gains(double mix, double *dry, double *wet)
{
    static const double stops[7] = { 0.0, 0.125, 0.25, 0.5, 0.75, 0.875, 1.0 };
    static const double dry_t[7] = { 1.0, 0.939963, 0.855100, 0.621729, 0.325794, 0.164320, 0.0 };
    static const double wet_t[7] = { 0.0, 0.158058, 0.316152, 0.610870, 0.847538, 0.935520, 1.0 };
    int i, high;
    if (mix <= 0.0) { *dry = 1.0; *wet = 0.0; return; }
    if (mix >= 1.0) { *dry = 0.0; *wet = 1.0; return; }
    high = 1;
    while (high < 6 && stops[high] < mix) ++high;
    i = high - 1;
    {
        double t = (mix - stops[i]) / (stops[high] - stops[i]);
        *dry = dry_t[i] + t * (dry_t[high] - dry_t[i]);
        *wet = wet_t[i] + t * (wet_t[high] - wet_t[i]);
    }
}

static void ch_recompute(ch_state *st)
{
    double depth_ms = (double)st->rows_s[CH_DEPTH];
    double speed_hz = (double)st->rows_s[CH_SPEED];
    double width_deg = (double)st->rows_s[CH_WIDTH];
    double mix = (double)st->rows_s[CH_MIX];
    double offset = width_deg * (CH_PI / 180.0);
    st->excursion = st->delay_rate * (depth_ms / 1000.0);
    st->advance = CH_TWO_PI * speed_hz / st->rate;
    st->right_sin = sin(offset);
    st->right_cos = cos(offset);
    ch_mix_gains(mix, &st->gain_dry, &st->gain_wet);
}

static size_t ch_size(float rate, const agm_files *files)
{
    (void)rate; (void)files;
    return sizeof(ch_state);
}

static int ch_open(void *me, float rate, const agm_files *files)
{
    ch_state *st = (ch_state *)me;
    int i;
    (void)files;
    if (!st) return 0;
    memset(st, 0, sizeof(*st));
    if (!(rate == rate) || rate < 8000.0f || rate > 192000.0f) rate = 48000.0f;
    st->rate = (double)rate;
    st->delay_rate = st->rate / 1.02;
    st->center_frames = 0.015 * st->delay_rate;
    st->delay_len = (int)ceil(st->center_frames + 0.005 * st->rate) + 2;
    if (st->delay_len > CH_MAX_DELAY) st->delay_len = CH_MAX_DELAY;
    st->delay_smooth = -expm1(-1.0 / (0.1 * st->rate));
    st->center = st->center_frames;
    st->hp = ch_biquad_highpass(ch_angle(72.0, st->rate), 0.684);
    st->lp = ch_biquad_lowpass(ch_angle(2092.0, st->rate), 1.33);
    for (i = 0; i < CH_ROWS; ++i) {
        st->rows[i] = ch_defaults[i];
        st->rows_s[i] = ch_defaults[i];
    }
    ch_recompute(st);
    return 1;
}

static void ch_say(void *me, const agm_event *e)
{
    ch_state *st = (ch_state *)me;
    if (!st || !e) return;
    switch (e->what) {
    case AGM_KNOB:
        if (e->index >= 0 && e->index < CH_ROWS) {
            st->rows[e->index] = ch_clamp(e->v, ch_min[e->index], ch_max[e->index]);
            if (!st->started) st->rows_s[e->index] = st->rows[e->index];
        }
        break;
    case AGM_QUIET:
        for (int i = 0; i < CH_ROWS; ++i) st->rows_s[i] = st->rows[i];
        ch_recompute(st);
        memset(st->delay, 0, sizeof(st->delay));
        st->write = 0;
        st->phase = 0.0;
        st->center = st->center_frames;
        st->sine = 0.0;
        st->cosine = 0.0;
        st->prev_input[0] = st->prev_input[1] = 0.0;
        memset(st->hp_z1, 0, sizeof(st->hp_z1)); memset(st->hp_z2, 0, sizeof(st->hp_z2));
        memset(st->lp_z1, 0, sizeof(st->lp_z1)); memset(st->lp_z2, 0, sizeof(st->lp_z2));
        break;
    default:
        break;
    }
}

static void ch_scope(ch_state *st, const float *l, const float *r, int frames, float *view)
{
    float peak = 0.0f;
    int i, start = 0;
    for (i = 0; i + 4 <= frames; i += 4) {
        st->scope_x[st->scope_at] = 0.125f * (l[i] + l[i + 1] + l[i + 2] + l[i + 3] +
                                              r[i] + r[i + 1] + r[i + 2] + r[i + 3]);
        st->scope_at = (st->scope_at + 1) % CH_SCOPE_KEPT;
    }
#define CH_SCOPE_X(n) st->scope_x[(st->scope_at + (n)) % CH_SCOPE_KEPT]
    for (i = 1; i < CH_SCOPE_KEPT - 126 && !start; ++i)
        if (CH_SCOPE_X(i - 1) < 0.0f && CH_SCOPE_X(i) >= 0.0f) start = i;
    for (i = 0; i < 64; ++i) {
        float v = 4.0f * CH_SCOPE_X(start + 2 * i);
        view[i] = 0.5f + 0.5f * v / (1.0f + fabsf(v));
    }
    for (i = 0; i < CH_SCOPE_KEPT; ++i)
        if (fabsf(st->scope_x[i]) > peak) peak = fabsf(st->scope_x[i]);
    view[64] = peak > 0.25f ? 1.0f : 4.0f * peak;
    for (i = 65; i < AGM_VIEW; ++i) view[i] = 0.0f;
#undef CH_SCOPE_X
}

static double ch_process_sample(ch_state *st, float raw, int ch, double s, double c)
{
    double dry = ch_finite_value(raw);
    double direct = dry - 0.025 * (dry - st->prev_input[ch]);
    double filtered, tap = 0.0, wet;
    static const double sin120 = 0.8660254037844386;
    double mods[3];
    int m;

    st->prev_input[ch] = dry;
    filtered = ch_biquad_run(&st->lp,
                             ch_biquad_run(&st->hp, dry, &st->hp_z1[ch], &st->hp_z2[ch]),
                             &st->lp_z1[ch], &st->lp_z2[ch]);
    st->delay[st->write][ch] = ch_finite_sample(filtered);
    if (st->gain_wet == 0.0) {
        if (raw == raw && fabsf(raw) <= CH_LIMIT) return (double)raw;
        return (double)ch_limit(ch_finite_sample(dry));
    }
    mods[0] = s;
    mods[1] = -0.5 * s + sin120 * c;
    mods[2] = -0.5 * s - sin120 * c;
    for (m = 0; m < 3; ++m) {
        double frames = st->center + st->excursion * mods[m];
        int off, a, b;
        double frac;
        if (frames < 0.0) frames = 0.0;
        if (frames > (double)(st->delay_len - 2)) frames = (double)(st->delay_len - 2);
        off = (int)frames;
        a = st->write >= off ? st->write - off : st->write + st->delay_len - off;
        if (a >= st->delay_len) a -= st->delay_len;
        b = a == 0 ? st->delay_len - 1 : a - 1;
        frac = frames - (double)off;
        tap += (1.0 - frac) * (double)st->delay[a][ch] + frac * (double)st->delay[b][ch];
    }
    wet = 0.300365 * direct + 0.9524 * tap;
    return (double)ch_finite_sample(st->gain_dry * dry + st->gain_wet * wet);
}

static void ch_render(void *me, const agm_io *io)
{
    ch_state *st = (ch_state *)me;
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
        for (int k = 0; k < CH_ROWS; ++k) st->rows_s[k] = st->rows[k];
        ch_recompute(st);
        st->started = 1;
    }

    while (done < frames) {
        int n = frames - done;
        int sy;
        if (n > AGM_STEP) n = AGM_STEP;
        {
            double w = 1.0 - exp(-(double)n / (0.020 * st->rate));
            for (int k = 0; k < CH_ROWS; ++k)
                st->rows_s[k] = (float)(st->rows_s[k] + w * ((double)st->rows[k] - (double)st->rows_s[k]));
            ch_recompute(st);
        }
        for (sy = 0; sy < n; ++sy) {
            int i = done + sy;
            double s, c, sr, cr;
            st->center += st->delay_smooth * (st->center_frames - st->center);
            st->sine += st->delay_smooth * (sin(st->phase) - st->sine);
            st->cosine += st->delay_smooth * (cos(st->phase) - st->cosine);
            s = st->sine;
            c = st->cosine;
            sr = s * st->right_cos + c * st->right_sin;
            cr = c * st->right_cos - s * st->right_sin;
            {
                double ol = ch_process_sample(st, in_l[i], 0, s, c);
                double orr = ch_process_sample(st, in_r[i], 1, sr, cr);
                if (st->gain_wet == 0.0) {
                    out_l[i] = ch_limit((float)ol);
                    out_r[i] = ch_limit((float)orr);
                } else {
                    out_l[i] = ch_limit(ch_finite_sample(ol));
                    out_r[i] = ch_limit(ch_finite_sample(orr));
                }
            }
            if (++st->write >= st->delay_len) st->write = 0;
            st->phase += st->advance;
            if (st->phase >= CH_TWO_PI) st->phase -= CH_TWO_PI;
        }
        done += n;
    }

    if (io->light) for (int i = 0; i < AGM_SQUARES; ++i) io->light[i] = 0.0f;
    if (io->view) ch_scope(st, out_l, out_r, frames, io->view);
}

AGM_EXPORT(atelier_eff_chorus) = {
    sizeof(agm_module), AGM_ABI, "atelier.eff.chorus",
    ch_size, ch_open, 0, ch_say, ch_render, 0, 0, 0
};
