/* Simple Dist effect module for the Atelier module kit (agm.h, ABI 1).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 * Stereo distortion: input low-pass, bass/bite band-pass cuts, envelope follower, aliased
 * 8x oversampled clip + FIR, shelf/peak EQ and a one-step tone SVF. Its laws and constants
 * follow EffectRack.cpp and Biquad.h from TROPIC, part of Solstice (MIT, Copyright (c) 2026
 * Ahmed Sabbour), with our fixes. No externals; all state lives in the copy. */
#include <math.h>
#include <string.h>
#include "agm.h"

#define SD_ROWS 7
#define SD_LIMIT 15.999f
#define SD_SCOPE_KEPT 256
#define SD_PI 3.14159265358979323846

enum { SD_DRIVE = 0, SD_BASS = 1, SD_TONE = 2, SD_FUZZ = 3, SD_BITE = 4, SD_MIX = 5, SD_LEVEL = 6 };
enum { SD_LOWPASS = 0, SD_BANDPASS = 1, SD_PEAKING = 2, SD_LOWSHELF = 3 };

typedef struct {
    double b0, b1, b2, a1, a2;
} sd_biquad;

typedef struct {
    double z1, z2;
} sd_bq_hist;

typedef struct {
    sd_bq_hist input, bass, bite, shelf, peak;
    double envelope, low, band, lean;
    double samples[5];
    double clipped[33];
} sd_hist;

typedef struct {
    double sr;
    int started;
    float rows[SD_ROWS];
    float rows_s[SD_ROWS];
    double drive, bass_gain, bite_gain, fuzz;
    double attack, release, level_out;
    double dry_gain, wet_gain;
    double tone, damping;
    sd_biquad input_filter, bass_filter, bite_filter, shelf_filter, peak_filter;
    sd_hist hist[2];
    float scope_x[SD_SCOPE_KEPT];
    int scope_at;
} sd_state;

static const float sd_defaults[SD_ROWS] = { 16.0f, 0.5f, 15000.0f, 0.75f, 0.2f, 1.0f, 0.4f };
static const float sd_min[SD_ROWS] = { 0.0f, 0.0f, 200.0f, 0.0f, 0.0f, 0.0f, 0.0f };
static const float sd_max[SD_ROWS] = { 80.0f, 1.0f, 15000.0f, 1.0f, 1.0f, 1.0f, 1.0f };

static const double sd_fir_taps[10] = {
    0.00029530204, 0.00476288713, 0.01267153750, 0.02705309203, 0.04195462220,
    0.06028972423, 0.07541086229, 0.09311483502, 0.10648504306, 0.11529540947
};

/* Five-point Lagrange weights: 2 + phase/8 - j over i - j, i != j. */
static const double sd_weights[8][5] = {
    { 0.0, 0.0, 1.0, 0.0, 0.0 },
    { 0.009613037109375, -0.0726318359375, 0.98052978515625, 0.0933837890625, -0.010894775390625 },
    { 0.01708984375, -0.123046875, 0.9228515625, 0.205078125, -0.02197265625 },
    { 0.021820068359375, -0.1507568359375, 0.82916259765625, 0.3316650390625, -0.031890869140625 },
    { 0.0234375, -0.15625, 0.703125, 0.46875, -0.0390625 },
    { 0.021820068359375, -0.1409912109375, 0.54986572265625, 0.6109619140625, -0.041656494140625 },
    { 0.01708984375, -0.107421875, 0.3759765625, 0.751953125, -0.03759765625 },
    { 0.009613037109375, -0.0589599609375, 0.18951416015625, 0.8843994140625, -0.024566650390625 }
};

static float sd_clamp(float v, float lo, float hi, float fallback)
{
    if (!(v == v)) return fallback;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static double sd_clean(double v)
{
    double a = fabs(v);
    if (a >= 1.0e-30 && a <= 1.7976931348623157e308) return v;
    return 0.0;
}

static double sd_finite_value(double v)
{
    if (!(fabs(v) <= 1.7976931348623157e308)) return 0.0;
    return v;
}

static float sd_finite_sample(double v)
{
    double lim = 3.4028234e38;
    v = sd_finite_value(v);
    if (v > lim) return 3.4028234e38f;
    if (v < -lim) return -3.4028234e38f;
    return (float)v;
}

static float sd_limit(float v)
{
    if (!(v == v)) return 0.0f;
    if (v > SD_LIMIT) return SD_LIMIT;
    if (v < -SD_LIMIT) return -SD_LIMIT;
    return v;
}

static float sd_unit(float value, float fallback)
{
    if (!(value == value)) return fallback;
    if (fabsf(value) > 3.4028234e38f) return fallback;
    if (value < 0.0f) return 0.0f;
    if (value > 1.0f) return 1.0f;
    return value;
}

static float sd_pan_gain(float angle)
{
    float squared = angle * angle;
    return 1.0f - squared * (0.510187924f - 0.0425156616f * squared);
}

static double sd_mixer_point(int i)
{
    double min_gain = pow(10.0, -0.6);
    double t = (double)i / 127.0;
    return (pow(10.0, -0.6 * (1.0 - t)) - min_gain) / (1.0 - min_gain);
}

static float sd_mixer_gain(float value)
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
    lower = sd_mixer_point(index);
    up = sd_mixer_point(upper);
    return (float)(lower + (up - lower) * (pos - (double)index));
}

static double sd_frequency_angle(double freq, double sr)
{
    return 2.0 * SD_PI * fmin(freq / sr, 0.45);
}

static sd_biquad sd_biquad_make(int response, double w, double q, double gain_db)
{
    sd_biquad f;
    double bounded_q = fmax(0.1, q);
    double cosine = cos(w);
    double sine = sin(w);
    double gain = gain_db == 0.0 ? 1.0 : pow(10.0, gain_db / 40.0);
    double alpha = sine / (2.0 * bounded_q);
    double a0 = 1.0, a1 = -2.0 * cosine, a2 = 1.0 - alpha, b0 = 1.0, b1 = 0.0, b2 = 0.0;
    switch (response) {
    case SD_LOWPASS:
        b0 = (1.0 - cosine) * 0.5;
        b1 = 1.0 - cosine;
        b2 = b0;
        a0 = 1.0 + alpha;
        break;
    case SD_BANDPASS:
        b0 = alpha;
        b1 = 0.0;
        b2 = -alpha;
        a0 = 1.0 + alpha;
        break;
    case SD_PEAKING:
        b0 = 1.0 + alpha * gain;
        b1 = -2.0 * cosine;
        b2 = 1.0 - alpha * gain;
        a0 = 1.0 + alpha / gain;
        a1 = -2.0 * cosine;
        a2 = 1.0 - alpha / gain;
        break;
    case SD_LOWSHELF:
    {
        double root = 2.0 * sqrt(gain) * alpha;
        b0 = gain * ((gain + 1.0) - (gain - 1.0) * cosine + root);
        b1 = 2.0 * gain * ((gain - 1.0) - (gain + 1.0) * cosine);
        b2 = gain * ((gain + 1.0) - (gain - 1.0) * cosine - root);
        a0 = (gain + 1.0) + (gain - 1.0) * cosine + root;
        a1 = -2.0 * ((gain - 1.0) + (gain + 1.0) * cosine);
        a2 = (gain + 1.0) + (gain - 1.0) * cosine - root;
        break;
    }
    default:
        break;
    }
    {
        double scale = 1.0 / a0;
        f.b0 = b0 * scale;
        f.b1 = b1 * scale;
        f.b2 = b2 * scale;
        f.a1 = a1 * scale;
        f.a2 = a2 * scale;
    }
    return f;
}

static double sd_biquad_run(const sd_biquad *f, double input, sd_bq_hist *h)
{
    double output = f->b0 * input + h->z1;
    h->z1 = sd_clean(f->b1 * input - f->a1 * output + h->z2);
    h->z2 = sd_clean(f->b2 * input - f->a2 * output);
    return output;
}

static void sd_recompute(sd_state *st)
{
    const float half_pi = (float)(SD_PI / 2.0);
    float drive_db = sd_clamp(st->rows_s[SD_DRIVE], sd_min[SD_DRIVE], sd_max[SD_DRIVE], sd_defaults[SD_DRIVE]);
    float bass = sd_unit(st->rows_s[SD_BASS], 0.5f);
    float tone_hz = sd_clamp(st->rows_s[SD_TONE], sd_min[SD_TONE], sd_max[SD_TONE], sd_defaults[SD_TONE]);
    float fuzz = sd_unit(st->rows_s[SD_FUZZ], 0.75f);
    float bite = sd_unit(st->rows_s[SD_BITE], 0.2f);
    float mix = sd_unit(st->rows_s[SD_MIX], 1.0f);
    float level_norm = sd_unit(st->rows_s[SD_LEVEL], 0.4f);
    float leak = sd_mixer_gain(level_norm);
    double cutoff = (double)tone_hz;
    float angle = half_pi - (float)(SD_PI * fmin(0.22, cutoff / st->sr));

    st->drive = pow(10.0, (double)drive_db / 20.0);
    st->bass_gain = 1.0 + 4.0 * (double)bass;
    st->bite_gain = pow(10.0, 1.2) * (double)bite;
    st->fuzz = 2.5 * (double)fuzz;
    st->dry_gain = (mix == 1.0f) ? 0.0 : (double)leak * (double)sd_pan_gain(half_pi * mix);
    st->wet_gain = (mix == 0.0f) ? 0.0 : (double)leak * (double)sd_pan_gain(half_pi * (1.0f - mix))
                 * pow(10.0, -0.9);
    st->tone = 2.0 * (double)sd_pan_gain(angle);
    st->damping = fmin(2.0 - st->tone, 2.0 - 1.9 * 0.45);
}

static size_t sd_size(float rate, const agm_files *files)
{
    (void)rate; (void)files;
    return sizeof(sd_state);
}

static int sd_open(void *me, float rate, const agm_files *files)
{
    sd_state *st = (sd_state *)me;
    int i;
    (void)files;
    if (!st) return 0;
    memset(st, 0, sizeof(*st));
    if (!(rate == rate) || rate < 8000.0f || rate > 192000.0f) rate = 48000.0f;
    st->sr = (double)rate;
    st->attack = 1.0 - exp(-1.0 / (0.057 * st->sr));
    st->release = 1.0 - exp(-1.0 / (0.0095 * st->sr));
    /* Fuzz pushes the wave to one side; what stands still (under 12 Hz) is taken out again, or it thumps and eats headroom. */
    st->level_out = 1.0 - exp(-2.0 * SD_PI * 12.0 / st->sr);
    st->input_filter = sd_biquad_make(SD_LOWPASS, sd_frequency_angle(875.51, st->sr), pow(10.0, 0.475), 0.0);
    st->bass_filter = sd_biquad_make(SD_BANDPASS, sd_frequency_angle(93.69, st->sr), 0.478, 0.0);
    st->bite_filter = sd_biquad_make(SD_BANDPASS, sd_frequency_angle(861.24, st->sr), 0.947, 0.0);
    st->shelf_filter = sd_biquad_make(SD_LOWSHELF, sd_frequency_angle(484.56, st->sr), 0.70709346, 19.2);
    st->peak_filter = sd_biquad_make(SD_PEAKING, sd_frequency_angle(1958.6, st->sr), 0.34430507, 15.3);
    for (i = 0; i < SD_ROWS; ++i) {
        st->rows[i] = sd_defaults[i];
        st->rows_s[i] = sd_defaults[i];
    }
    sd_recompute(st);
    return 1;
}

static void sd_say(void *me, const agm_event *e)
{
    sd_state *st = (sd_state *)me;
    if (!st || !e) return;
    switch (e->what) {
    case AGM_KNOB:
        if (e->index >= 0 && e->index < SD_ROWS) {
            st->rows[e->index] = sd_clamp(e->v, sd_min[e->index], sd_max[e->index], sd_defaults[e->index]);
            if (!st->started) st->rows_s[e->index] = st->rows[e->index];
        }
        break;
    case AGM_QUIET:
        for (int i = 0; i < SD_ROWS; ++i) st->rows_s[i] = st->rows[i];
        sd_recompute(st);
        memset(st->hist, 0, sizeof(st->hist));
        break;
    default:
        break;
    }
}

static double sd_clip(double input, sd_hist *h)
{
    double value, x, result = 0.0;
    int i, p;
    for (i = 0; i < 4; ++i) h->samples[i] = h->samples[i + 1];
    h->samples[4] = input;
    for (i = 0; i < 25; ++i) h->clipped[i] = h->clipped[i + 8];
    for (p = 0; p < 8; ++p) {
        value = 0.0;
        for (i = 0; i < 5; ++i) value += sd_weights[p][i] * h->samples[i];
        x = value * (8.0 / 15.0);
        if (x > 1.0) x = 1.0;
        else if (x < -1.0) x = -1.0;
        h->clipped[25 + p] = x * (1.875 + x * x * (-1.25 + 0.375 * x * x));
    }
    for (i = 0; i < 10; ++i)
        result += sd_fir_taps[i] * (h->clipped[i] + h->clipped[19 - i]);
    return result;
}

static float sd_process_sample(sd_state *st, float raw, int ch)
{
    double dry = sd_finite_value((double)raw);
    sd_hist *h = &st->hist[ch];
    double wet = sd_biquad_run(&st->input_filter, dry, &h->input);
    double delta;
    wet -= st->bass_gain * sd_biquad_run(&st->bass_filter, wet, &h->bass);
    wet -= st->bite_gain * sd_biquad_run(&st->bite_filter, wet, &h->bite);
    delta = fabs(wet) - h->envelope;
    h->envelope += delta * (delta > 0.0 ? st->attack : st->release);
    wet = sd_clip(st->drive * (wet + st->fuzz * h->envelope), h);
    wet = sd_biquad_run(&st->shelf_filter, wet, &h->shelf);
    wet = sd_biquad_run(&st->peak_filter, wet, &h->peak);
    h->low += st->tone * h->band;
    h->band += st->tone * (wet - h->low - st->damping * h->band);
    h->lean = sd_clean(h->lean + st->level_out * (h->low - h->lean));
    if (st->wet_gain == 0.0 && st->dry_gain == 1.0) {
        if (raw == raw && fabsf(raw) <= SD_LIMIT) return raw;
        return sd_limit(sd_finite_sample(dry));
    }
    return sd_limit(sd_finite_sample(st->dry_gain * dry + st->wet_gain * (h->low - h->lean)));
}

static void sd_scope(sd_state *st, const float *l, const float *r, int frames, float *view)
{
    float peak = 0.0f;
    int i, start = 0;
    for (i = 0; i + 4 <= frames; i += 4) {
        st->scope_x[st->scope_at] = 0.125f * (l[i] + l[i + 1] + l[i + 2] + l[i + 3] +
                                              r[i] + r[i + 1] + r[i + 2] + r[i + 3]);
        st->scope_at = (st->scope_at + 1) % SD_SCOPE_KEPT;
    }
#define SD_SCOPE_X(n) st->scope_x[(st->scope_at + (n)) % SD_SCOPE_KEPT]
    for (i = 1; i < SD_SCOPE_KEPT - 126 && !start; ++i)
        if (SD_SCOPE_X(i - 1) < 0.0f && SD_SCOPE_X(i) >= 0.0f) start = i;
    for (i = 0; i < 64; ++i) {
        float v = 4.0f * SD_SCOPE_X(start + 2 * i);
        view[i] = 0.5f + 0.5f * v / (1.0f + fabsf(v));
    }
    for (i = 0; i < SD_SCOPE_KEPT; ++i)
        if (fabsf(st->scope_x[i]) > peak) peak = fabsf(st->scope_x[i]);
    view[64] = peak > 0.25f ? 1.0f : 4.0f * peak;
    for (i = 65; i < AGM_VIEW; ++i) view[i] = 0.0f;
#undef SD_SCOPE_X
}

static void sd_render(void *me, const agm_io *io)
{
    sd_state *st = (sd_state *)me;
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
        for (int k = 0; k < SD_ROWS; ++k) st->rows_s[k] = st->rows[k];
        sd_recompute(st);
        st->started = 1;
    }

    while (done < frames) {
        int n = frames - done;
        if (n > AGM_STEP) n = AGM_STEP;
        {
            double w = 1.0 - exp(-(double)n / (0.020 * st->sr));
            for (int k = 0; k < SD_ROWS; ++k)
                st->rows_s[k] = (float)(st->rows_s[k] + w * ((double)st->rows[k] - (double)st->rows_s[k]));
            sd_recompute(st);
        }
        for (int sy = 0; sy < n; ++sy) {
            int i = done + sy;
            out_l[i] = sd_process_sample(st, in_l[i], 0);
            out_r[i] = sd_process_sample(st, in_r[i], 1);
        }
        done += n;
    }

    if (io->light) for (int i = 0; i < AGM_SQUARES; ++i) io->light[i] = 0.0f;
    if (io->view) sd_scope(st, out_l, out_r, frames, io->view);
}

AGM_EXPORT(atelier_eff_simple_dist) = {
    sizeof(agm_module), AGM_ABI, "atelier.eff.simple-dist",
    sd_size, sd_open, 0, sd_say, sd_render, 0, 0, 0
};
