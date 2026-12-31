/* Bitcrusher effect module for the Atelier module kit (agm.h, ABI 1).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 * Stereo bitcrusher: drive into a soft clip, dither, a bit quantizer, a sample-and-hold on a
 * reduced clock (with jitter, stereo spread and interpolation) and a low-pass tone filter.
 * The soft clip, the tone filter, the reduce law and the mix laws follow EffectRack.cpp from
 * TROPIC, part of Solstice (MIT, Copyright (c) 2026 Ahmed Sabbour); the rest is ours.
 * No externals; all state lives in the copy. */
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "agm.h"

#define BC_ROWS 10
#define BC_LIMIT 15.999f
#define BC_SCOPE_KEPT 256
#define BC_PI 3.14159265358979323846

#define BC_KNEE 5.0        /* music at about -16 dB RMS, clipped flat, is 14 dB louder: the make-down ends at 1/5 */
#define BC_NOMINAL 0.16    /* the RMS the make-down for coarse steps is worked out for */
#define BC_DEAD 0.1        /* of one step: what is nearer to zero stays zero, so silence stays silent */
#define BC_BITS_TOP 14.0   /* bit depth with crush at 0 */
#define BC_BITS_KNEE 7.5   /* at a quarter of the knob: finer steps than these are hardly heard on music */
#define BC_BITS_END 1.5    /* with crush at 1 */
#define BC_TONE_LOW 590.0  /* Hz, the cutoff at the bottom of the tone knob */
#define BC_SPREAD 0.1      /* at full spread each side holds this much longer or shorter */
#define BC_JITTER 0.9      /* at full jitter a hold is up to this much longer or shorter */

enum { BC_DRIVE = 0, BC_CRUSH = 1, BC_REDUCE = 2, BC_TONE = 3, BC_MIX = 4, BC_LEVEL = 5,
       BC_DITHER = 6, BC_SMOOTH = 7, BC_JITTER_ROW = 8, BC_SPREAD_ROW = 9 };

typedef struct {
    float phase;            /* ticks since this hold began */
    float gap;              /* ticks this hold lasts: 1 without jitter */
    float inv_gap;
    float wander;           /* -1..1 */
    uint32_t rng;
} bc_clock;

typedef struct {
    double sr;
    double glide;           /* share of the way a knob goes in 32 frames */
    double tone_span;       /* ln(highest cutoff / lowest) */
    double env_fall;
    int started;
    int quiet_len, quiet_left;
    float duck, duck_step;  /* fades the wet sound out and in round AGM_QUIET */
    float rows[BC_ROWS];
    float rows_s[BC_ROWS];

    /* what the knobs come to */
    double drive_to;
    float dry_to, wet_to;
    double lsb, res;        /* one step of the quantizer, and 1 / it */
    double dither, smooth;
    double coefficient;
    float rate[2];          /* ticks a frame */
    float jit[2];
    int linked;             /* no spread: both sides keep one clock */

    /* running */
    double drive, drive_step;
    float dry_gain, wet_gain, dry_step, wet_step;
    bc_clock clock[2];
    uint32_t noise[2];
    double env;             /* how loud the input is, for the dither */
    double held[2], prev[2];
    double low[2], band[2];
    float scope_x[BC_SCOPE_KEPT];
    int scope_at;
} bc_state;

static const float bc_defaults[BC_ROWS] = { 0.0f, 0.0f, 0.0f, 15000.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f };
static const float bc_min[BC_ROWS] = { 0.0f, 0.0f, 0.0f, 200.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
static const float bc_max[BC_ROWS] = { 53.0f, 1.0f, 1.0f, 15000.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };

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

/* The smoothed knobs, turned into what the sample loop uses. Runs only in blocks where a knob moved. */
static void bc_recompute(bc_state *st)
{
    const float half_pi = (float)(BC_PI / 2.0);
    float drive_db = bc_clamp(st->rows_s[BC_DRIVE], bc_min[BC_DRIVE], bc_max[BC_DRIVE], bc_defaults[BC_DRIVE]);
    float tone = bc_clamp(st->rows_s[BC_TONE], bc_min[BC_TONE], bc_max[BC_TONE], bc_defaults[BC_TONE]);
    float crush = bc_unit(st->rows_s[BC_CRUSH], 0.0f);
    float reduce = bc_unit(st->rows_s[BC_REDUCE], 0.0f);
    float mix = bc_unit(st->rows_s[BC_MIX], 1.0f);
    float leak = bc_mixer_gain(bc_unit(st->rows_s[BC_LEVEL], 1.0f));
    float jitter = bc_unit(st->rows_s[BC_JITTER_ROW], 0.0f);
    float spread = bc_unit(st->rows_s[BC_SPREAD_ROW], 0.0f);
    float rate = bc_reduction_rate(reduce);
    double dither = (double)bc_unit(st->rows_s[BC_DITHER], 0.0f);
    double gain = pow(10.0, (double)drive_db / 20.0);
    /* The clip's loudness on music goes as gain / sqrt(1 + (gain / knee)^2): take that out again. Exactly 1 at 0 dB. */
    double down = sqrt((BC_KNEE * BC_KNEE + gain * gain) / (BC_KNEE * BC_KNEE + 1.0)) / gain;
    /* 14 bits to 1.5: the first quarter runs through the bits too fine to hear, the rest goes evenly.
     * 2^bits steps between -1 and 1, where the clip ends. */
    double bits = crush < 0.25f
                ? BC_BITS_TOP - (BC_BITS_TOP - BC_BITS_KNEE) * 4.0 * (double)crush
                : BC_BITS_KNEE - (BC_BITS_KNEE - BC_BITS_END) * ((double)crush - 0.25) / 0.75;
    double lsb = exp2(1.0 - bits);
    /* Steps that are coarse beside the sound make it louder, dither more so: r is one step over the sound's RMS. */
    double r = lsb * down / BC_NOMINAL;
    double grown = 1.0 + 0.25 * r * r * (r + 2.0 * dither * dither) / (r + 2.0);
    double travel = log((double)tone / 200.0) / log(75.0);
    double hold;
    int ch;

    if (!(rate > 0.0005f)) rate = 0.0005f;
    if (rate > 1.0f) rate = 1.0f;
    hold = 1.0 / (double)rate - 1.0;    /* frames a step is held beyond its own: spread and jitter work on these */
    for (ch = 0; ch < 2; ++ch) {
        double side = ch ? -1.0 : 1.0;
        st->rate[ch] = (float)(1.0 / (1.0 + hold * (1.0 + side * BC_SPREAD * (double)spread)));
        st->jit[ch] = (float)BC_JITTER * jitter * (1.0f - st->rate[ch]);
    }
    st->linked = (spread == 0.0f);

    st->drive_to = gain;
    st->lsb = lsb;
    st->res = 1.0 / lsb;
    st->dither = dither;
    st->smooth = (double)bc_unit(st->rows_s[BC_SMOOTH], 0.0f);
    /* The knob's travel goes evenly, in octaves, from 590 Hz to the highest cutoff the filter has at this rate. */
    st->coefficient = bc_tone_coefficient(BC_TONE_LOW * exp(travel * st->tone_span), st->sr);
    st->dry_to = (mix == 1.0f) ? 0.0f : bc_pan_gain(half_pi * mix) * leak;
    st->wet_to = (mix == 0.0f) ? 0.0f
               : (float)((double)(bc_pan_gain(half_pi * (1.0f - mix)) * leak) * down / sqrt(grown));
}

static void bc_reset_dsp(bc_state *st)
{
    int ch;
    for (ch = 0; ch < 2; ++ch) {
        st->low[ch] = st->band[ch] = 0.0;
        st->held[ch] = st->prev[ch] = 0.0;
        st->clock[ch].phase = 1.0f;     /* the first frame is a tick */
        st->clock[ch].gap = 1.0f;
        st->clock[ch].inv_gap = 1.0f;
        st->clock[ch].wander = 0.0f;
        st->clock[ch].rng = 0x9E3779B9U;
    }
    st->noise[0] = 0x1F123BB5U;
    st->noise[1] = 0x5F356495U;
    st->env = 0.0;
}

/* The gains have arrived; states too small to hear become zero. */
static void bc_land(bc_state *st)
{
    int ch;
    st->drive = st->drive_to;
    st->dry_gain = st->dry_to;
    st->wet_gain = st->wet_to;
    st->drive_step = 0.0;
    st->dry_step = st->wet_step = 0.0f;
    for (ch = 0; ch < 2; ++ch)
        if (fabs(st->low[ch]) < 1.0e-30 && fabs(st->band[ch]) < 1.0e-30) st->low[ch] = st->band[ch] = 0.0;
    if (st->env < 1.0e-30) st->env = 0.0;
}

#include "face.h"

static size_t bc_size(float rate, const agm_files *files)
{
    (void)rate; (void)files;
    return sizeof(bc_state) + sizeof(bc_face);
}

static int bc_open(void *me, float rate, const agm_files *files)
{
    bc_state *st = (bc_state *)me;
    double top;
    int i;
    (void)files;
    if (!st) return 0;
    memset(st, 0, sizeof(*st) + sizeof(bc_face));
    if (!(rate == rate) || rate < 8000.0f || rate > 192000.0f) rate = 48000.0f;
    st->sr = (double)rate;
    st->glide = 1.0 - exp(-(double)AGM_STEP / (0.020 * st->sr));
    top = fmin(15000.0, 1.42 * st->sr / (2.0 * BC_PI));
    st->tone_span = log(top / BC_TONE_LOW);
    st->env_fall = exp(-1.0 / (0.020 * st->sr));
    st->quiet_len = (int)(0.008 * st->sr);
    if (st->quiet_len > 640) st->quiet_len = 640;
    if (st->quiet_len < 32) st->quiet_len = 32;
    st->duck = 1.0f;
    st->duck_step = 1.0f / (float)st->quiet_len;
    for (i = 0; i < BC_ROWS; ++i) {
        st->rows[i] = bc_defaults[i];
        st->rows_s[i] = bc_defaults[i];
    }
    bc_recompute(st);
    bc_reset_dsp(st);
    bc_land(st);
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
        /* The wet sound fades out, everything is cleared, and it fades in again. */
        if (st->started) st->quiet_left = st->quiet_len;
        break;
    default:
        break;
    }
}

/* One step of the knobs' smoothing, and the ramps for the next n frames. */
static void bc_glide(bc_state *st, int n)
{
    double w = (n == AGM_STEP) ? st->glide : 1.0 - exp(-(double)n / (0.020 * st->sr));
    int moved = 0, k;
    for (k = 0; k < BC_ROWS; ++k) {
        float to = st->rows[k], was = st->rows_s[k], now;
        if (was == to) continue;
        now = (float)((double)was + w * ((double)to - (double)was));
        /* Arrive, so that mix 0 is 0 and nothing is worked out again for a knob at rest. */
        if (now == was || fabsf(to - now) <= 1.0e-5f * (bc_max[k] - bc_min[k])) now = to;
        st->rows_s[k] = now;
        moved = 1;
    }
    if (moved) bc_recompute(st);
    st->drive_step = (st->drive_to - st->drive) / (double)n;
    st->dry_step = (st->dry_to - st->dry_gain) / (float)n;
    st->wet_step = (st->wet_to - st->wet_gain) / (float)n;
    if (st->linked) st->clock[1] = st->clock[0];
}

/* A hold has ended: draw the length of the next one. */
static void bc_clock_next(bc_clock *c, float jit)
{
    uint32_t r = c->rng;
    r ^= r << 13; r ^= r >> 17; r ^= r << 5;
    c->rng = r;
    c->phase -= c->gap;
    c->wander += 0.35f * ((float)(r >> 8) * (1.0f / 8388608.0f) - 1.0f - c->wander);
    c->gap = 1.0f + jit * c->wander;
    c->inv_gap = 1.0f / c->gap;
}

/* Takes one sample: drive, soft clip, dither, steps. */
static void bc_tick(bc_state *st, double input, int ch)
{
    const double limit = 35.0 / 16.0;
    double value = input * st->drive;
    double square, reach, level;
    uint32_t r = st->noise[ch];
    if (value > limit) value = limit;
    else if (value < -limit) value = -limit;
    square = value * value / (limit * limit);
    value *= 1.0 + square * (-1.0 + square * (0.6 - square / 7.0));

    r ^= r << 13; r ^= r >> 17; r ^= r << 5;
    st->noise[ch] = r;
    /* Up to one step each way, the difference of two even draws; and no further than the sound reaches, so that it ends with it. */
    reach = 4.0 * st->env * st->drive;
    if (reach > st->lsb) reach = st->lsb;
    value += st->dither * reach * ((double)(r & 0xffffU) - (double)(r >> 16)) * (1.0 / 65536.0);

    st->prev[ch] = st->held[ch];
    /* Even to both sides: each step answers with its own middle. */
    level = floor(fabs(value) * st->res + (1.0 - BC_DEAD));
    if (level < 1.0) {
        st->held[ch] = 0.0;
    } else {
        level = (level - 0.5 + BC_DEAD) * st->lsb;
        st->held[ch] = value < 0.0 ? -level : level;
    }
}

static float bc_sample_out(const bc_state *st, float raw, double dry, double wet)
{
    if (st->wet_gain == 0.0f && st->dry_gain == 1.0f) {
        if (raw == raw && fabsf(raw) <= BC_LIMIT) return raw;
        return bc_limit(bc_finite_sample(dry));
    }
    return bc_limit(bc_finite_sample((double)st->dry_gain * dry + (double)st->wet_gain * wet));
}

static void bc_process_sample(bc_state *st, float in_l, float in_r, float *out_l, float *out_r)
{
    double dry[2], wet[2], peak;
    int ch;

    dry[0] = bc_finite_value((double)in_l);
    dry[1] = bc_finite_value((double)in_r);
    st->drive += st->drive_step;
    st->dry_gain += st->dry_step;
    st->wet_gain += st->wet_step;

    if (st->quiet_left > 0) {
        st->duck -= st->duck_step;
        if (st->duck < 0.0f) st->duck = 0.0f;
        if (--st->quiet_left == 0) {
            st->duck = 0.0f;
            bc_reset_dsp(st);
        }
    } else if (st->duck < 1.0f) {
        st->duck += st->duck_step;
        if (st->duck > 1.0f) st->duck = 1.0f;
    }

    peak = fabs(dry[0]) > fabs(dry[1]) ? fabs(dry[0]) : fabs(dry[1]);
    st->env *= st->env_fall;
    if (peak > st->env) st->env = peak;

    for (ch = 0; ch < 2; ++ch) {
        bc_clock *c = &st->clock[ch];
        double ramp, y;
        c->phase += st->rate[ch];
        if (c->phase >= c->gap) {
            bc_clock_next(c, st->jit[ch]);
            bc_tick(st, dry[ch], ch);
        }
        /* Smooth: a line from the last step to this one, which arrives one frame before the next tick. */
        ramp = ((double)c->phase + (double)st->rate[ch]) * (double)c->inv_gap;
        y = st->held[ch];
        if (ramp < 1.0) y += (st->prev[ch] - y) * (1.0 - ramp) * st->smooth;
        st->low[ch] += st->coefficient * st->band[ch];
        st->band[ch] += st->coefficient * (y - st->low[ch] - 0.67 * st->band[ch]);
        wet[ch] = st->low[ch] * (double)st->duck;
    }
    *out_l = bc_sample_out(st, in_l, dry[0], wet[0]);
    *out_r = bc_sample_out(st, in_r, dry[1], wet[1]);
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
        bc_land(st);
        st->started = 1;
    }

    while (done < frames) {
        int n = frames - done;
        if (n > AGM_STEP) n = AGM_STEP;
        bc_glide(st, n);
        for (int sy = 0; sy < n; ++sy) {
            int i = done + sy;
            bc_process_sample(st, in_l[i], in_r[i], &out_l[i], &out_r[i]);
        }
        bc_land(st);
        done += n;
    }

    if (io->light) for (int i = 0; i < AGM_SQUARES; ++i) io->light[i] = 0.0f;
    if (io->view) {
        bc_scope(st, out_l, out_r, frames, io->view);
        bc_look(st, (bc_face *)(st + 1), io);
    }
}

AGM_EXPORT(atelier_eff_bitcrusher) = {
    sizeof(agm_module), AGM_ABI, "atelier.eff.bitcrusher",
    bc_size, bc_open, 0, bc_say, bc_render, 0, 0, 0
};
