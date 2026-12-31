/* Phaser effect module for the Atelier module kit (agm.h, ABI 1).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 * Stereo phaser: triangle LFO sweeping a cascade of 4/6/8/12 first-order allpass stages,
 * feedback polarity and resonance, cubic soft clip, DC blocker, free or tempo-synced LFO.
 * Its laws and constants follow PhaserState from EffectRack.cpp in TROPIC, part of Solstice
 * (MIT, Copyright (c) 2026 Ahmed Sabbour), with our fixes, re-expressed with real row units.
 * No externals; all state lives in the copy. */
#include <math.h>
#include <string.h>
#include "agm.h"

#define PH_ROWS 9
#define PH_MAX_STAGES 12
#define PH_LIMIT 15.999f
#define PH_SCOPE_KEPT 256
#define PH_TWO_PI 6.28318530717958647692

enum {
    PH_PITCH = 0, PH_RESONANCE = 1, PH_DEPTH = 2, PH_RATE = 3, PH_PHASE = 4,
    PH_MIX = 5, PH_SYNC = 6, PH_FEEDBACK = 7, PH_STAGES = 8
};

typedef struct {
    double input, delta;
} ph_hist;

typedef struct {
    double sr;
    int started;
    int dirty;
    float rows[PH_ROWS];
    double rows_s[PH_ROWS];
    double bpm;
    double pitch_hz, resonance, sweep_semis, rate_hz, phase_offset, mix;
    int sync, stage_count;
    int stage_from;              /* a change of Stages fades over 20 ms: from this many */
    double stage_fade;           /* 0 .. 1: how far it has gone over to stage_count */
    double feedback_sign;
    double phase, phase_advance_hz;
    int chunk_frame, ramp_frames;
    double coefficient[2], coefficient_target[2], coefficient_step[2];
    int remaining[2];
    double low[2], feedback_state[2];
    unsigned long long random;
    ph_hist hist[2][PH_MAX_STAGES];
    float scope_x[PH_SCOPE_KEPT];
    int scope_at;
} ph_state;

static const float ph_defaults[PH_ROWS] = {
    1000.0f, 30.0f, 12.0f, 0.416806f, 0.0f, 0.5f, 1.0f, 0.0f, 2.0f
};
static const float ph_min[PH_ROWS] = {
    20.0f, 0.0f, -60.0f, 0.03f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f
};
static const float ph_max[PH_ROWS] = {
    20000.0f, 100.0f, 60.0f, 64.0f, 359.0f, 1.0f, 1.0f, 1.0f, 3.0f
};
static const int ph_stage_counts[4] = { 4, 6, 8, 12 };
static const double ph_divisions[3] = { 1.0, 4.0 / 3.0, 1.5 };

static float ph_clamp(float v, float lo, float hi, float fallback)
{
    if (!(v == v)) return fallback;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static double ph_finite_value(double v)
{
    if (!(fabs(v) <= 1.7976931348623157e308)) return 0.0;
    return v;
}

static float ph_finite_sample(double v)
{
    double lim = 3.4028234e38;
    v = ph_finite_value(v);
    if (v > lim) return 3.4028234e38f;
    if (v < -lim) return -3.4028234e38f;
    return (float)v;
}

static float ph_limit(float v)
{
    if (!(v == v)) return 0.0f;
    if (v > PH_LIMIT) return PH_LIMIT;
    if (v < -PH_LIMIT) return -PH_LIMIT;
    return v;
}

/* Fast 2^x from the source, used for the octave sweep multiplier. */
static float ph_fast_pow2(float exponent)
{
    float fraction = exponent - truncf(exponent) + (exponent < 0.0f ? 1.0f : 0.0f);
    float value = 27.728023529052734f / (4.842525482177734f - fraction)
                + (exponent + 121.27405548095703f)
                - fraction * 1.4901291131973267f;
    unsigned int bits = (unsigned int)(value * 8388608.0f);
    float result;
    memcpy(&result, &bits, sizeof(result));
    return result;
}

static void ph_update_coefficients(ph_state *st)
{
    for (int ch = 0; ch < 2; ++ch) {
        double phase_position = st->phase + (ch == 1 ? st->phase_offset : 0.0);
        double wrapped = phase_position - floor(phase_position);
        double triangle = wrapped < 0.5 ? 4.0 * wrapped - 1.0 : 3.0 - 4.0 * wrapped;
        double octave = triangle * (st->sweep_semis / 12.0);
        double approximation = (double)ph_fast_pow2((float)octave);
        double target;
        if (!(approximation == approximation) || approximation < 0.0) approximation = 0.0;
        target = 1.0 - exp(-PH_TWO_PI * st->pitch_hz * approximation / st->sr);
        if (!(target == target)) target = 0.0;
        if (target < 0.0) target = 0.0;
        if (target > 1.0) target = 1.0;
        st->coefficient_target[ch] = target;
        st->coefficient_step[ch] =
            (target - st->coefficient[ch]) / (double)st->ramp_frames;
        st->remaining[ch] = st->ramp_frames;
    }
}

static void ph_recompute(ph_state *st)
{
    double pitch_hz = (double)ph_clamp((float)st->rows_s[PH_PITCH], 20.0f, 20000.0f, 1000.0f);
    double resonance = (double)ph_clamp((float)st->rows_s[PH_RESONANCE], 0.0f, 100.0f, 30.0f) / 100.0;
    double sweep_semis = (double)ph_clamp((float)st->rows_s[PH_DEPTH], -60.0f, 60.0f, 12.0f);
    double rate_hz = (double)ph_clamp((float)st->rows_s[PH_RATE], 0.03f, 64.0f, 0.416806f);
    double phase_deg = (double)ph_clamp((float)st->rows_s[PH_PHASE], 0.0f, 359.0f, 0.0f);
    double mix = (double)ph_clamp((float)st->rows_s[PH_MIX], 0.0f, 1.0f, 0.5f);
    double sync_n = (double)ph_clamp((float)st->rows_s[PH_SYNC], 0.0f, 1.0f, 1.0f);
    double fb_n = (double)ph_clamp((float)st->rows_s[PH_FEEDBACK], 0.0f, 1.0f, 0.0f);
    int stages = (int)lrint((double)ph_clamp((float)st->rows[PH_STAGES], 0.0f, 3.0f, 2.0f));

    if (stages < 0) stages = 0;
    if (stages > 3) stages = 3;
    st->pitch_hz = pitch_hz;
    st->resonance = fmin(0.98, resonance);   /* at 1 what is in the loop would never fade */
    st->sweep_semis = sweep_semis;
    st->rate_hz = rate_hz;
    st->phase_offset = phase_deg / 360.0;
    st->mix = mix;
    st->sync = sync_n >= 0.5;
    st->feedback_sign = 1.0 - 2.0 * fb_n;
    if (ph_stage_counts[stages] != st->stage_count && st->stage_fade >= 1.0) {   /* one change at a time */
        st->stage_from = st->stage_count;
        st->stage_count = ph_stage_counts[stages];
        st->stage_fade = 0.0;
    }

    if (st->sync) {
        double norm = log(rate_hz / 0.03) / log(64.0 / 0.03);
        int index;
        if (norm < 0.0) norm = 0.0;
        if (norm > 1.0) norm = 1.0;
        index = (int)nearbyint(28.0 * norm);
        if (index == 0) {
            st->phase_advance_hz = 0.03;
        } else {
            int selection = 28 - (index < 1 ? 1 : (index > 28 ? 28 : index));
            double fraction = exp2(floor(selection / 3.0) - 7.0) * ph_divisions[selection % 3];
            double bpm = (st->bpm > 0.0 && fabs(st->bpm) <= 1.7976931348623157e308) ? st->bpm : 120.0;
            double seconds = (60.0 / bpm) * 4.0 * fraction;
            if (seconds <= 0.0 || !(seconds == seconds)) st->phase_advance_hz = 64.0;
            else st->phase_advance_hz = fmin(64.0, fmax(0.03, 1.0 / seconds));
        }
    } else {
        st->phase_advance_hz = rate_hz;
    }
}

static void ph_init_state(ph_state *st)
{
    st->stage_count = ph_stage_counts[(int)lrint((double)ph_clamp(st->rows[PH_STAGES], 0.0f, 3.0f, 2.0f))];
    st->stage_from = st->stage_count;
    st->stage_fade = 1.0;
    st->phase = 0.0;
    st->chunk_frame = 0;
    st->low[0] = st->low[1] = 0.0;
    st->feedback_state[0] = st->feedback_state[1] = 0.0;
    st->random = 1ULL;
    memset(st->hist, 0, sizeof(st->hist));
    for (int ch = 0; ch < 2; ++ch) {
        double phase_position = (ch == 1 ? st->phase_offset : 0.0);
        double wrapped = phase_position - floor(phase_position);
        double triangle = wrapped < 0.5 ? 4.0 * wrapped - 1.0 : 3.0 - 4.0 * wrapped;
        double octave = triangle * (st->sweep_semis / 12.0);
        double approximation = (double)ph_fast_pow2((float)octave);
        double target;
        if (!(approximation == approximation) || approximation < 0.0) approximation = 0.0;
        target = 1.0 - exp(-PH_TWO_PI * st->pitch_hz * approximation / st->sr);
        if (!(target == target)) target = 0.0;
        if (target < 0.0) target = 0.0;
        if (target > 1.0) target = 1.0;
        st->coefficient[ch] = target;
        st->coefficient_target[ch] = target;
        st->coefficient_step[ch] = 0.0;
        st->remaining[ch] = 0;
    }
    st->scope_at = 0;
    memset(st->scope_x, 0, sizeof(st->scope_x));
}

static size_t ph_size(float rate, const agm_files *files)
{
    (void)rate;
    (void)files;
    return sizeof(ph_state);
}

static int ph_open(void *me, float rate, const agm_files *files)
{
    ph_state *st = (ph_state *)me;
    double ramp;
    (void)files;
    if (!st) return 0;
    memset(st, 0, sizeof(*st));
    if (!(rate == rate) || rate < 8000.0f || rate > 192000.0f) rate = 48000.0f;
    st->sr = (double)rate;
    st->bpm = 120.0;
    ramp = floor((64.0 / (double)(float)st->sr) * (double)(float)st->sr);
    st->ramp_frames = ramp < 1.0 ? 1 : (int)ramp;
    for (int i = 0; i < PH_ROWS; ++i) {
        st->rows[i] = ph_defaults[i];
        st->rows_s[i] = (double)ph_defaults[i];
    }
    ph_recompute(st);
    ph_init_state(st);
    return 1;
}

static void ph_say(void *me, const agm_event *e)
{
    ph_state *st = (ph_state *)me;
    if (!st || !e) return;
    switch (e->what) {
    case AGM_KNOB:
        if (e->index >= 0 && e->index < PH_ROWS) {
            st->rows[e->index] = ph_clamp(e->v, ph_min[e->index], ph_max[e->index],
                                          ph_defaults[e->index]);
            if (!st->started) st->rows_s[e->index] = (double)st->rows[e->index];
            st->dirty = 1;
        }
        break;
    case AGM_TEMPO:
        st->bpm = (e->v == e->v && fabsf(e->v) <= 3.4028234e38f && e->v > 0.0f)
                ? (double)e->v : 120.0;
        if (st->started) {
            ph_recompute(st);
            ph_update_coefficients(st);
        }
        break;
    case AGM_QUIET:
        for (int i = 0; i < PH_ROWS; ++i) st->rows_s[i] = (double)st->rows[i];
        ph_recompute(st);
        ph_init_state(st);
        st->dirty = 0;
        break;
    default:
        break;
    }
}

static double ph_process(ph_state *st, double input, int channel, double noise)
{
    double signal = st->feedback_sign * input
                  + st->feedback_sign * st->resonance * st->feedback_state[channel];
    double square = signal * signal;
    if (signal < -3.0) signal = -1.0;
    else if (signal > 3.0) signal = 1.0;
    else signal = ((square + 27.0) * signal) / (9.0 * square + 27.0);
    int most = st->stage_fade < 1.0 && st->stage_from > st->stage_count ? st->stage_from : st->stage_count;
    double from = 0.0, to = 0.0;
    for (int stage = 0; stage < most; ++stage) {
        ph_hist *h = &st->hist[channel][stage];
        h->delta = (((noise - signal) - h->input) - h->delta)
                 * st->coefficient[channel] + h->delta;
        h->input = signal;
        signal += h->delta;
        if (stage + 1 == st->stage_from) from = signal;
        if (stage + 1 == st->stage_count) to = signal;
    }
    signal = st->stage_fade < 1.0 ? from + st->stage_fade * (to - from) : to;
    st->feedback_state[channel] = signal - st->low[channel];
    st->low[channel] += (0.1 * st->coefficient[channel]) * st->feedback_state[channel];
    return signal;
}

static float ph_dry_or_limit(float raw, double filtered)
{
    if (raw == raw && fabsf(raw) <= PH_LIMIT) return raw;
    return ph_limit(ph_finite_sample(filtered));
}

static void ph_process_frame(ph_state *st, float raw_l, float raw_r,
                             float *out_l, float *out_r)
{
    double dry_l, dry_r, noise, wet_l, wet_r;
    for (int ch = 0; ch < 2; ++ch) {
        if (st->remaining[ch] > 0) {
            --st->remaining[ch];
            if (st->remaining[ch] > 0) st->coefficient[ch] += st->coefficient_step[ch];
            else st->coefficient[ch] = st->coefficient_target[ch];
        }
    }
    st->random = (st->random * 0x5DEECE66DULL + 11ULL) & 0x0000FFFFFFFFFFFFULL;
    {
        double uniform = fmin((double)(st->random >> 16) * 2.3283064365386963e-10,
                              0.99999988079071045);
        noise = (2.0 * uniform - 1.0) * 1.0e-10;
    }
    dry_l = ph_finite_value((double)raw_l);
    dry_r = ph_finite_value((double)raw_r);
    wet_l = (double)ph_finite_sample(ph_process(st, dry_l, 0, noise));
    wet_r = (double)ph_finite_sample(ph_process(st, dry_r, 1, noise));   /* fix: source passes dryLeft to both */
    if (st->stage_fade < 1.0) {
        st->stage_fade = fmin(1.0, st->stage_fade + 1.0 / (0.020 * st->sr));
        if (st->stage_fade >= 1.0) st->dirty = 1;   /* Stages may have moved on meanwhile */
    }
    if (st->mix == 0.0) {
        *out_l = ph_dry_or_limit(raw_l, dry_l);
        *out_r = ph_dry_or_limit(raw_r, dry_r);
    } else {
        double yl = (1.0 - st->mix) * dry_l + st->mix * wet_l;
        double yr = (1.0 - st->mix) * dry_r + st->mix * wet_r;
        *out_l = ph_limit(ph_finite_sample(yl));
        *out_r = ph_limit(ph_finite_sample(yr));
    }
    if (++st->chunk_frame == 64) {
        st->chunk_frame = 0;
        st->phase += st->phase_advance_hz * 64.0 / st->sr;
        st->phase -= floor(st->phase);
        ph_update_coefficients(st);
    }
}

static void ph_scope(ph_state *st, const float *l, const float *r, int frames, float *view)
{
    float peak = 0.0f;
    int i, start = 0;
    for (i = 0; i + 4 <= frames; i += 4) {
        st->scope_x[st->scope_at] = 0.125f * (l[i] + l[i + 1] + l[i + 2] + l[i + 3] +
                                              r[i] + r[i + 1] + r[i + 2] + r[i + 3]);
        st->scope_at = (st->scope_at + 1) % PH_SCOPE_KEPT;
    }
#define PH_SCOPE_X(n) st->scope_x[(st->scope_at + (n)) % PH_SCOPE_KEPT]
    for (i = 1; i < PH_SCOPE_KEPT - 126 && !start; ++i)
        if (PH_SCOPE_X(i - 1) < 0.0f && PH_SCOPE_X(i) >= 0.0f) start = i;
    for (i = 0; i < 64; ++i) {
        float v = 4.0f * PH_SCOPE_X(start + 2 * i);
        view[i] = 0.5f + 0.5f * v / (1.0f + fabsf(v));
    }
    for (i = 0; i < PH_SCOPE_KEPT; ++i)
        if (fabsf(st->scope_x[i]) > peak) peak = fabsf(st->scope_x[i]);
    view[64] = peak > 0.25f ? 1.0f : 4.0f * peak;
    for (i = 65; i < AGM_VIEW; ++i) view[i] = 0.0f;
#undef PH_SCOPE_X
}

static void ph_render(void *me, const agm_io *io)
{
    ph_state *st = (ph_state *)me;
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
        for (int k = 0; k < PH_ROWS; ++k) st->rows_s[k] = (double)st->rows[k];
        ph_recompute(st);
        ph_init_state(st);
        st->dirty = 0;
        st->started = 1;
    }

    while (done < frames) {
        int n = frames - done;
        if (n > AGM_STEP) n = AGM_STEP;
        if (st->dirty) {
            double w = 1.0 - exp(-(double)n / (0.020 * st->sr));
            int changed = 0;
            for (int k = 0; k < PH_ROWS; ++k) {
                double target = (double)st->rows[k];
                double old = st->rows_s[k];
                double value;
                if (k == PH_STAGES) value = target;
                else {
                    value = old + w * (target - old);
                    if (fabs(target - value) <= 1e-7 * fmax(1.0, fabs(target))) value = target;
                }
                if (value != old) {
                    st->rows_s[k] = value;
                    changed = 1;
                }
            }
            if (changed || (st->stage_fade >= 1.0 && st->stage_count != ph_stage_counts[(int)lrint(st->rows_s[PH_STAGES])])) {
                ph_recompute(st);
                ph_update_coefficients(st);
            } else {
                st->dirty = 0;
            }
        }
        for (int sy = 0; sy < n; ++sy) {
            int i = done + sy;
            ph_process_frame(st, in_l[i], in_r[i], &out_l[i], &out_r[i]);
        }
        done += n;
    }

    if (io->light) for (int i = 0; i < AGM_SQUARES; ++i) io->light[i] = 0.0f;
    if (io->view) ph_scope(st, out_l, out_r, frames, io->view);
}

AGM_EXPORT(atelier_eff_phaser) = {
    sizeof(agm_module), AGM_ABI, "atelier.eff.phaser",
    ph_size, ph_open, 0, ph_say, ph_render, 0, 0, 0
};
