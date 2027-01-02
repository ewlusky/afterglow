/* Phaser effect module for the Atelier module kit (agm.h, ABI 1).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 * Stereo phaser: triangle LFO sweeping a cascade of 4/6/8/12 first-order allpass stages,
 * feedback polarity and resonance, cubic soft clip, DC blocker, free or tempo-synced LFO
 * that follows the song, a slow random drift, and a band below which the sound stays dry.
 * Its laws and constants follow PhaserState from EffectRack.cpp in TROPIC, part of Solstice
 * (MIT, Copyright (c) 2026 Ahmed Sabbour), with our fixes, re-expressed with real row units.
 * No externals; all state lives in the copy. */
#include <math.h>
#include <string.h>
#include "agm.h"

#define PH_ROWS 12
#define PH_MAX_STAGES 12
#define PH_LIMIT 15.999f
#define PH_SCOPE_KEPT 256
#define PH_TWO_PI 6.28318530717958647692

enum {
    PH_PITCH = 0, PH_RESONANCE = 1, PH_DEPTH = 2, PH_RATE = 3, PH_PHASE = 4,
    PH_MIX = 5, PH_SYNC = 6, PH_FEEDBACK = 7, PH_STAGES = 8,
    PH_LOW = 9, PH_DRIFT = 10, PH_LEVEL = 11
};

typedef struct {
    double input, delta;
} ph_hist;

/* A value that walks to its aim in a straight line over one step of 32 frames. */
typedef struct {
    double now, to, step;
} ph_glide;

typedef struct {
    double sr;
    int started;
    int dirty;
    float rows[PH_ROWS];
    double rows_s[PH_ROWS];
    double bpm;
    double pitch_hz, sweep_octaves, rate_hz, phase_offset, drift_octaves;
    int sync, stage_count;
    int stage_from;              /* a change of Stages fades over 20 ms: from this many */
    double stage_fade;           /* 0 .. 1: how far it has gone over to stage_count */
    double invert, invert_to, invert_step;   /* 0 .. 1: Invert, 20 ms from end to end */
    double feedback_sign;
    double phase, phase_advance_hz;
    double cycle_beats;          /* the synced sweep's length in beats, 0: it runs free */
    double beat, pull;           /* the song's place, and how fast the sweep closes in on it */
    int playing;
    ph_glide coefficient[2], resonance, dry_gain, wet_gain, level, split;
    double low[2], feedback_state[2];
    double split_low[2][2];
    double drift_from[2], drift_to[2], drift_at[2], drift_rate[2];
    unsigned long long random, drift_random;
    int quiet_left, quiet_frames;   /* AGM_QUIET: frames left of the fade, and its length */
    double wake, wake_step;         /* 0 .. 1: the effect coming back after it */
    ph_hist hist[2][PH_MAX_STAGES];
    float scope_x[PH_SCOPE_KEPT];
    int scope_at;
} ph_state;

#include "face.h"

static const float ph_defaults[PH_ROWS] = {
    1000.0f, 30.0f, 12.0f, 0.416806f, 0.0f, 0.5f, 1.0f, 0.0f, 2.0f, 20.0f, 0.0f, 0.0f
};
static const float ph_min[PH_ROWS] = {
    20.0f, 0.0f, -60.0f, 0.03f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 20.0f, 0.0f, -24.0f
};
static const float ph_max[PH_ROWS] = {
    20000.0f, 100.0f, 60.0f, 64.0f, 359.0f, 1.0f, 1.0f, 1.0f, 3.0f, 800.0f, 1.0f, 12.0f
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

static void ph_glide_aim(ph_glide *g, int frames)
{
    g->step = (g->to - g->now) / (double)frames;
}

static void ph_glide_land(ph_glide *g)
{
    g->now = g->to;
    g->step = 0.0;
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

static double ph_triangle(double at)
{
    at -= floor(at);
    return at < 0.5 ? 4.0 * at - 1.0 : 3.0 - 4.0 * at;
}

/* The stages' coefficient that many octaves away from Pitch. */
static double ph_coefficient(const ph_state *st, double octave)
{
    double approximation = (double)ph_fast_pow2((float)octave);
    double target;
    if (!(approximation == approximation) || approximation < 0.0) approximation = 0.0;
    target = 1.0 - exp(-PH_TWO_PI * st->pitch_hz * approximation / st->sr);
    if (!(target == target)) target = 0.0;
    if (target < 0.0) target = 0.0;
    if (target > 1.0) target = 1.0;
    return target;
}

static double ph_drift_draw(ph_state *st)   /* 0 .. 1, the same row of numbers every time */
{
    st->drift_random = (st->drift_random * 0x5DEECE66DULL + 11ULL) & 0x0000FFFFFFFFFFFFULL;
    return (double)(st->drift_random >> 16) * 2.3283064365386963e-10;
}

static double ph_drift_value(const ph_state *st, int ch)   /* -1 .. 1, eased from point to point */
{
    double u = st->drift_at[ch];
    return st->drift_from[ch] + (st->drift_to[ch] - st->drift_from[ch]) * u * u * (3.0 - 2.0 * u);
}

static double ph_octave(const ph_state *st, int ch)
{
    return ph_triangle(st->phase + (ch == 1 ? st->phase_offset : 0.0)) * st->sweep_octaves
         + st->drift_octaves * ph_drift_value(st, ch);
}

/* Once per step of 32: moves the sweep and the drift on and aims the stages. */
static void ph_sweep(ph_state *st, int frames)
{
    double seconds = (double)frames / st->sr;
    st->phase += st->phase_advance_hz * seconds;
    if (st->playing && st->cycle_beats > 0.0) {
        double gap;
        st->beat += seconds * st->bpm / 60.0;
        gap = st->beat / st->cycle_beats - st->phase;
        gap -= floor(gap + 0.5);
        st->phase += st->pull * gap;   /* glides to the song's place, never jumps */
    }
    st->phase -= floor(st->phase);
    for (int ch = 0; ch < 2; ++ch) {
        st->drift_at[ch] += st->drift_rate[ch] * seconds;
        if (st->drift_at[ch] >= 1.0) {
            st->drift_at[ch] = 0.0;
            st->drift_from[ch] = st->drift_to[ch];
            st->drift_to[ch] = 2.0 * ph_drift_draw(st) - 1.0;
            st->drift_rate[ch] = 1.0 / (0.6 + 1.8 * ph_drift_draw(st));
        }
        st->coefficient[ch].to = ph_coefficient(st, ph_octave(st, ch));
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
    double low_hz = (double)ph_clamp((float)st->rows_s[PH_LOW], 20.0f, 800.0f, 20.0f);
    double drift = (double)ph_clamp((float)st->rows_s[PH_DRIFT], 0.0f, 1.0f, 0.0f);
    double level_db = (double)ph_clamp((float)st->rows_s[PH_LEVEL], -24.0f, 12.0f, 0.0f);
    int stages = (int)lrint((double)ph_clamp((float)st->rows[PH_STAGES], 0.0f, 3.0f, 2.0f));
    double power, gain;

    if (stages < 0) stages = 0;
    if (stages > 3) stages = 3;
    resonance = fmin(0.98, resonance);   /* at 1 what is in the loop would never fade */
    st->pitch_hz = pitch_hz;
    st->resonance.to = resonance;
    st->sweep_octaves = sweep_semis / 12.0;
    st->rate_hz = rate_hz;
    st->phase_offset = phase_deg / 360.0;
    st->drift_octaves = drift;           /* up to an octave either way */
    st->sync = st->rows[PH_SYNC] >= 0.5f;
    st->invert_to = st->rows[PH_FEEDBACK] >= 0.5f ? 1.0 : 0.0;
    st->split.to = 1.0 - exp(-PH_TWO_PI * low_hz / st->sr);
    st->level.to = level_db == 0.0 ? 1.0 : pow(10.0, level_db / 20.0);

    /* Dry and wet add up like two different sounds, about 3 dB short at the middle of Mix.
     * The band above Low gets that back; what is below it is not touched. */
    power = (1.0 - mix) * (1.0 - mix) + mix * mix / (1.0 - fmin(resonance * resonance, 0.75));
    gain = 1.0 / sqrt(power);
    st->dry_gain.to = mix > 0.0 ? gain * (1.0 - mix) - 1.0 : 0.0;
    st->wet_gain.to = mix > 0.0 ? gain * mix : 0.0;

    if (ph_stage_counts[stages] != st->stage_count && st->stage_fade >= 1.0) {   /* one change at a time */
        st->stage_from = st->stage_count;
        st->stage_count = ph_stage_counts[stages];
        st->stage_fade = 0.0;
    }

    st->cycle_beats = 0.0;
    if (st->sync) {
        double norm = log(rate_hz / 0.03) / log(64.0 / 0.03);
        double bpm = (st->bpm > 0.0 && fabs(st->bpm) <= 1.7976931348623157e308) ? st->bpm : 120.0;
        double beats, hz;
        int index;
        if (norm < 0.0) norm = 0.0;
        if (norm > 1.0) norm = 1.0;
        index = (int)nearbyint(28.0 * norm);
        if (index < 1) {
            beats = 32.0;                /* the slowest place: eight bars */
        } else {
            int selection = 28 - (index > 28 ? 28 : index);
            beats = 4.0 * exp2(floor(selection / 3.0) - 7.0) * ph_divisions[selection % 3];
        }
        hz = bpm / (60.0 * beats);
        if (hz >= 0.005 && hz <= 64.0) {
            st->cycle_beats = beats;
            st->phase_advance_hz = hz;
        } else {
            st->phase_advance_hz = hz < 0.005 ? 0.005 : 64.0;
        }
    } else {
        st->phase_advance_hz = rate_hz;
    }
}

/* Clears what sounds and what moves. Knobs and their glides are left as they are. */
static void ph_init_state(ph_state *st)
{
    st->stage_count = ph_stage_counts[(int)lrint((double)ph_clamp(st->rows[PH_STAGES], 0.0f, 3.0f, 2.0f))];
    st->stage_from = st->stage_count;
    st->stage_fade = 1.0;
    st->phase = 0.0;
    if (st->playing && st->cycle_beats > 0.0) {
        st->phase = st->beat / st->cycle_beats;
        st->phase -= floor(st->phase);
    }
    st->low[0] = st->low[1] = 0.0;
    st->feedback_state[0] = st->feedback_state[1] = 0.0;
    st->random = 1ULL;
    st->drift_random = 0x2F6E2B1ULL;
    memset(st->hist, 0, sizeof(st->hist));
    memset(st->split_low, 0, sizeof(st->split_low));
    for (int ch = 0; ch < 2; ++ch) {
        st->drift_from[ch] = ch == 1 ? -0.6 : 0.6;
        st->drift_to[ch] = 2.0 * ph_drift_draw(st) - 1.0;
        st->drift_rate[ch] = 1.0 / (0.6 + 1.8 * ph_drift_draw(st));
        st->drift_at[ch] = 0.0;
        st->coefficient[ch].to = ph_coefficient(st, ph_octave(st, ch));
        ph_glide_land(&st->coefficient[ch]);
    }
    st->scope_at = 0;
    memset(st->scope_x, 0, sizeof(st->scope_x));
}

/* Open and the first render: every knob is where it was set, nothing glides. */
static void ph_snap(ph_state *st)
{
    for (int k = 0; k < PH_ROWS; ++k) st->rows_s[k] = (double)st->rows[k];
    ph_recompute(st);
    ph_glide_land(&st->resonance);
    ph_glide_land(&st->dry_gain);
    ph_glide_land(&st->wet_gain);
    ph_glide_land(&st->level);
    ph_glide_land(&st->split);
    st->invert = st->invert_to;
    st->feedback_sign = 1.0 - 2.0 * st->invert;
    ph_init_state(st);
}

static size_t ph_size(float rate, const agm_files *files)
{
    (void)rate;
    (void)files;
    return sizeof(ph_state) + sizeof(ph_face);
}

static int ph_open(void *me, float rate, const agm_files *files)
{
    ph_state *st = (ph_state *)me;
    (void)files;
    if (!st) return 0;
    memset(st, 0, sizeof(*st) + sizeof(ph_face));
    if (!(rate == rate) || rate < 8000.0f || rate > 192000.0f) rate = 48000.0f;
    st->sr = (double)rate;
    st->bpm = 120.0;
    st->invert_step = 1.0 / (0.020 * st->sr);
    st->wake_step = st->invert_step;
    st->wake = 1.0;
    st->quiet_frames = (int)(0.008 * st->sr);
    if (st->quiet_frames > 900) st->quiet_frames = 900;
    if (st->quiet_frames < 1) st->quiet_frames = 1;
    st->pull = 1.0 - exp(-(double)AGM_STEP / (0.1 * st->sr));
    for (int i = 0; i < PH_ROWS; ++i) st->rows[i] = ph_defaults[i];
    ph_snap(st);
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
        if (st->started) ph_recompute(st);
        break;
    case AGM_BEAT:
        if (e->v == e->v && fabsf(e->v) <= 1.0e12f) {
            st->beat = (double)e->v;
            st->playing = 1;
        }
        break;
    case AGM_STOP:
        st->playing = 0;
        break;
    case AGM_QUIET:
        /* The effect fades out in 8 ms, is cleared, and comes back in over 20 ms. */
        if (st->started && st->quiet_left == 0) st->quiet_left = st->quiet_frames;
        break;
    default:
        break;
    }
}

static double ph_process(ph_state *st, double input, int channel, double noise)
{
    double coefficient = st->coefficient[channel].now;
    double signal = st->feedback_sign * input
                  + st->feedback_sign * st->resonance.now * st->feedback_state[channel];
    double square = signal * signal;
    if (signal < -3.0) signal = -1.0;
    else if (signal > 3.0) signal = 1.0;
    else signal = ((square + 27.0) * signal) / (9.0 * square + 27.0);
    int most = st->stage_fade < 1.0 && st->stage_from > st->stage_count ? st->stage_from : st->stage_count;
    double from = 0.0, to = 0.0;
    for (int stage = 0; stage < most; ++stage) {
        ph_hist *h = &st->hist[channel][stage];
        h->delta = (((noise - signal) - h->input) - h->delta) * coefficient + h->delta;
        h->input = signal;
        signal += h->delta;
        if (stage + 1 == st->stage_from) from = signal;
        if (stage + 1 == st->stage_count) to = signal;
    }
    signal = st->stage_fade < 1.0 ? from + st->stage_fade * (to - from) : to;
    st->feedback_state[channel] = signal - st->low[channel];
    st->low[channel] += (0.1 * coefficient) * st->feedback_state[channel];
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
    const float raw[2] = { raw_l, raw_r };
    float *out[2] = { out_l, out_r };
    double noise, amount = st->wake;

    st->coefficient[0].now += st->coefficient[0].step;
    st->coefficient[1].now += st->coefficient[1].step;
    st->resonance.now += st->resonance.step;
    st->dry_gain.now += st->dry_gain.step;
    st->wet_gain.now += st->wet_gain.step;
    st->level.now += st->level.step;
    st->split.now += st->split.step;
    if (st->invert != st->invert_to) {
        double u;
        if (st->invert < st->invert_to) st->invert = fmin(st->invert_to, st->invert + st->invert_step);
        else st->invert = fmax(st->invert_to, st->invert - st->invert_step);
        u = st->invert;
        st->feedback_sign = 1.0 - 2.0 * u * u * (3.0 - 2.0 * u);   /* eased, and +1 or -1 at the ends */
    }
    st->random = (st->random * 0x5DEECE66DULL + 11ULL) & 0x0000FFFFFFFFFFFFULL;
    {
        double uniform = fmin((double)(st->random >> 16) * 2.3283064365386963e-10,
                              0.99999988079071045);
        noise = (2.0 * uniform - 1.0) * 1.0e-10;
    }
    if (st->quiet_left > 0) amount *= (double)st->quiet_left / (double)st->quiet_frames;
    else if (st->wake < 1.0) st->wake = fmin(1.0, st->wake + st->wake_step);

    for (int ch = 0; ch < 2; ++ch) {
        double dry = ph_finite_value((double)raw[ch]);
        double band = dry > (double)PH_LIMIT ? (double)PH_LIMIT
                    : (dry < -(double)PH_LIMIT ? -(double)PH_LIMIT : dry);
        double wet;
        /* Two equal one-pole high-passes: the phaser hears only what is above Low. */
        st->split_low[ch][0] += st->split.now * ((band + noise) - st->split_low[ch][0]);
        band -= st->split_low[ch][0];
        st->split_low[ch][1] += st->split.now * (band - st->split_low[ch][1]);
        band -= st->split_low[ch][1];
        wet = (double)ph_finite_sample(ph_process(st, band, ch, noise));   /* fix: source passes dryLeft to both */
        if (st->dry_gain.now == 0.0 && st->wet_gain.now == 0.0) {
            if (st->level.now == 1.0) *out[ch] = ph_dry_or_limit(raw[ch], dry);
            else *out[ch] = ph_limit(ph_finite_sample(st->level.now * dry));
        } else {
            double y = dry + amount * (st->dry_gain.now * band + st->wet_gain.now * wet);
            *out[ch] = ph_limit(ph_finite_sample(st->level.now * y));
        }
    }

    if (st->stage_fade < 1.0) {
        st->stage_fade = fmin(1.0, st->stage_fade + 1.0 / (0.020 * st->sr));
        if (st->stage_fade >= 1.0) st->dirty = 1;   /* Stages may have moved on meanwhile */
    }
    if (st->quiet_left > 0 && --st->quiet_left == 0) {
        ph_init_state(st);
        st->wake = 0.0;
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
        ph_snap(st);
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
                if (k == PH_STAGES || k == PH_SYNC || k == PH_FEEDBACK) value = target;   /* these have fades of their own */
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
            } else {
                st->dirty = 0;
            }
        }
        ph_sweep(st, n);
        ph_glide_aim(&st->coefficient[0], n);
        ph_glide_aim(&st->coefficient[1], n);
        ph_glide_aim(&st->resonance, n);
        ph_glide_aim(&st->dry_gain, n);
        ph_glide_aim(&st->wet_gain, n);
        ph_glide_aim(&st->level, n);
        ph_glide_aim(&st->split, n);
        for (int sy = 0; sy < n; ++sy) {
            int i = done + sy;
            ph_process_frame(st, in_l[i], in_r[i], &out_l[i], &out_r[i]);
        }
        ph_glide_land(&st->coefficient[0]);
        ph_glide_land(&st->coefficient[1]);
        ph_glide_land(&st->resonance);
        ph_glide_land(&st->dry_gain);
        ph_glide_land(&st->wet_gain);
        ph_glide_land(&st->level);
        ph_glide_land(&st->split);
        done += n;
    }

    if (io->light) for (int i = 0; i < AGM_SQUARES; ++i) io->light[i] = 0.0f;
    if (io->view) {
        ph_scope(st, out_l, out_r, frames, io->view);
        ph_look(st, (ph_face *)(st + 1), io);
    }
}

AGM_EXPORT(atelier_eff_phaser) = {
    sizeof(agm_module), AGM_ABI, "atelier.eff.phaser",
    ph_size, ph_open, 0, ph_say, ph_render, 0, 0, 0
};

#include "drawn.h"
AGM_FACE(atelier_eff_phaser) = { sizeof(agm_face), sizeof(mo_seen), mo_draw };
