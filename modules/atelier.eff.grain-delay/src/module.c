/* Grain Delay effect module for the Atelier module kit (agm.h, ABI 1).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 * Stereo granular delay: timed grain clouds read from a delay line with fractional taps,
 * pan width, detune, pitch, density, tilt, spread, feedback, dry/wet and optional tempo sync;
 * grains that play forwards or jump to the notes of a chord, two filters, and a freeze.
 * Its laws and constants follow GrainDelayState, grainTiming and DelayLine from EffectRack.cpp
 * in TROPIC, part of Solstice (MIT, Copyright (c) 2026 Ahmed Sabbour), with our fixes,
 * re-expressed with real row units. No externals; the stereo ring lives in the copy. */
#include <math.h>
#include <stddef.h>
#include <string.h>
#include "agm.h"

#define GD_ROWS 18
#define GD_GRAINS 100
#define GD_BLOCK 512
#define GD_LIMIT 15.999f
#define GD_SCOPE_KEPT 256
#define GD_PI 3.14159265358979323846

enum {
    GD_TIME = 0, GD_RATE = 1, GD_DENSITY = 2, GD_TILT = 3, GD_SPREAD = 4,
    GD_DETUNE = 5, GD_PITCH = 6, GD_WIDTH = 7, GD_DRY = 8, GD_WET = 9,
    GD_FEEDBACK = 10, GD_SYNC = 11,
    GD_FORWARD = 12, GD_CHORD = 13, GD_FREEZE = 14, GD_LOW = 15, GD_BRIGHT = 16, GD_LEVEL = 17
};

typedef struct {
    double position, step, left, right;
    double from;                         /* the delay it was started with: Time turned later moves only the grains to come */
    int age, peak, end;
    unsigned number;                     /* its own, counted from 1: only the picture reads it (seen.h) */
} gd_grain;

#define GD_SEEN_PLACES 15
typedef struct { int looked, next; unsigned number[GD_SEEN_PLACES], held[GD_SEEN_PLACES]; float shown[GD_SEEN_PLACES][7]; } gd_seen;   /* what the picture of the grains keeps: seen.h */

typedef struct {
    double sr;
    int started, dirty;
    float rows[GD_ROWS];
    double rows_s[GD_ROWS];
    size_t cap, write, valid;
    double time_norm, rate_norm, density_norm, tilt_norm, spread_norm;
    double detune, pitch, width, dry, wet, feedback, dc_pole, sync;
    double was[3], to[3], step[3];                      /* what dry, wet and level walk each frame */
    double bpm, tempo, period, countdown, delay, target, gain, start, range, spread;
    double slide_step;
    int slide_left, peak, end, block_offset;
    double prev_in[2], prev_out[2];
    double forward, frozen, frozen_to, frozen_step;
    size_t hold;                         /* how long a frozen piece is */
    double low_k, high_k, low[2], high[2], level;
    unsigned long long rng;
    gd_grain grains[GD_GRAINS];
    int active;
    float scope_x[GD_SCOPE_KEPT];
    int scope_at;
    unsigned born;                       /* grains so far */
    gd_seen seen;
} gd_state;

typedef struct { float lit[64]; } gd_face;       /* what face.h keeps, between the state and the ring */

static const float gd_defaults[GD_ROWS] = {
    0.32f, 10.0f, 60.0f, 50.0f, 50.0f, 1.0f, 12.0f, 40.0f, 1.0f, 0.4f, 0.15f, 0.0f,
    0.0f, 0.0f, 0.0f, 20.0f, 15000.0f, 0.0f
};
static const float gd_min[GD_ROWS] = {
    0.1f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, -12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
    0.0f, 0.0f, 0.0f, 20.0f, 500.0f, -24.0f
};
static const float gd_max[GD_ROWS] = {
    2.0f, 50.0f, 100.0f, 100.0f, 100.0f, 2.0f, 12.0f, 100.0f, 1.0f, 1.0f, 1.0f, 1.0f,
    1.0f, 4.0f, 1.0f, 2000.0f, 15000.0f, 12.0f
};

static float gd_clamp(float v, float lo, float hi, float fallback)
{
    if (!(v == v)) return fallback;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static double gd_finite_value(double v)
{
    if (!(fabs(v) <= 1.7976931348623157e308)) return 0.0;
    return v;
}

static float gd_finite_sample(double v)
{
    double lim = 3.4028234e38;
    v = gd_finite_value(v);
    if (v > lim) return 3.4028234e38f;
    if (v < -lim) return -3.4028234e38f;
    return (float)v;
}

static float gd_limit(float v)
{
    if (!(v == v)) return 0.0f;
    if (v > GD_LIMIT) return GD_LIMIT;
    if (v < -GD_LIMIT) return -GD_LIMIT;
    return v;
}

static double gd_mixer_point(int i)
{
    double min_gain = pow(10.0, -0.6);
    double t = (double)i / 127.0;
    return (pow(10.0, -0.6 * (1.0 - t)) - min_gain) / (1.0 - min_gain);
}

static float gd_mixer_gain(float value)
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
    lower = gd_mixer_point(index);
    up = gd_mixer_point(upper);
    return (float)(lower + (up - lower) * (pos - (double)index));
}

static double gd_rate_or_default(float rate)
{
    if (!(rate == rate) || rate < 8000.0f || rate > 192000.0f) return 48000.0;
    return (double)rate;
}

static size_t gd_cap_frames(double rate)
{
    double seconds = 2.0, span = 2.002;   /* the longest Time, and the longest grain */
    double frames = ceil(rate * seconds + 6.0 * (rate * span + 2.0)) + GD_BLOCK + 3.0;
    size_t limit = ((size_t)32 << 20) - 1024 - sizeof(gd_state);
    size_t max_frames = limit / (2 * sizeof(float));
    size_t cap = frames > 3.0 ? (size_t)frames : 3;
    if (cap > max_frames) cap = max_frames;
    if (cap < 3) cap = 3;
    return cap;
}

static float *gd_ring(gd_state *st)
{
    return (float *)((unsigned char *)st + sizeof(gd_state) + sizeof(gd_face));
}

static double gd_read(const gd_state *st, const float *ring, int ch, double frames)
{
    size_t size = st->cap;
    size_t offset, index, next;
    double fraction, a, b;
    if (frames < 1.0) frames = 1.0;
    if (frames > (double)(size - 2)) frames = (double)(size - 2);
    offset = (size_t)frames;
    fraction = frames - (double)offset;
    index = st->write >= offset ? st->write - offset : st->write + size - offset;
    next = (index == 0 ? size : index) - 1;
    a = offset <= st->valid ? (double)ring[index * 2 + (size_t)ch] : 0.0;
    b = offset < st->valid ? (double)ring[next * 2 + (size_t)ch] : 0.0;
    return a + fraction * (b - a);
}

#include "face.h"
#include "seen.h"

static void gd_write(gd_state *st, float *ring, double left, double right)
{
    ring[st->write * 2] = gd_finite_sample(left);
    ring[st->write * 2 + 1] = gd_finite_sample(right);
    if (++st->write == st->cap) st->write = 0;
    if (st->valid < st->cap) ++st->valid;
}

static double gd_random(gd_state *st)
{
    float raw;
    st->rng = (st->rng * 0x5DEECE66DULL + 11ULL) & 0x0000FFFFFFFFFFFFULL;
    raw = (float)(st->rng >> 16) * 2.3283064365386963e-10f;
    return (double)fmin(1.0f - 1.1920928955078125e-7f, raw);
}

static double gd_division(double bpm, int index)
{
    static const double factors[3] = { 1.0, 4.0 / 3.0, 1.5 };
    return (240.0 / bpm) * ldexp(factors[index % 3], index / 3 - 7);
}

/* The step of the beat nearest to what the knob says, in seconds, no longer than `most`. */
static double gd_nearest(double bpm, double wanted, double most)
{
    double best = 0.0, off = 0.0;
    for (int i = 0; i < 28; ++i) {
        double s = gd_division(bpm, i), d = fabs(log(s / wanted));
        if (s <= most && (best == 0.0 || d < off)) {
            best = s;
            off = d;
        }
    }
    return best > 0.0 ? best : wanted;
}

static void gd_prepare_timing(gd_state *st)
{
    double bpm = (st->bpm > 0.0 && fabs(st->bpm) <= 1.7976931348623157e308)
        ? fmax(30.0, st->bpm) : 120.0;
    double seconds, hz, intervals, duration, next, attack, frames;
    if (st->tempo == bpm || (st->tempo != 0.0 && st->sync < 0.5)) return;
    st->tempo = bpm;
    seconds = 0.1 + 1.9 * st->time_norm;
    hz = 50.0 * st->rate_norm;
    if (st->sync >= 0.5) {
        seconds = fmax(0.1, gd_nearest(bpm, seconds, 2.0));
        if (hz > 0.0) hz = fmin(50.0, 1.0 / gd_nearest(bpm, 1.0 / hz, 1e9));
    }
    intervals = 0.1 + 3.9 * st->density_norm;
    duration = intervals / fmax(1.0, hz);
    next = seconds * st->sr;
    if (st->target < 0.0) {
        st->delay = next;
    } else if (next != st->target) {
        st->slide_left = (int)fmax(1.0, 0.1 * st->sr);
        st->slide_step = (next - st->delay) / (double)st->slide_left;
    }
    st->target = next;
    st->period = hz > 0.0 ? fmax(1.0, floor(st->sr / hz) - 1.0) : 0.0;
    st->countdown = fmin(st->countdown, st->period);
    st->gain = hz > 0.0 ? (double)fmin(1.0f, (float)((2.0 / hz) * (1.0 / duration))) : 0.0;
    frames = floor(st->target);
    duration = fmin(frames / st->sr, duration);
    attack = fmax(0.001, duration * st->tilt_norm);
    st->peak = 1 + (int)(attack * st->sr);
    st->end = st->peak + 1 + (int)(fmax(0.001, duration - attack) * st->sr);
    st->start = fmin(frames - 0.001 * frames, st->sr * duration);
    st->range = frames - st->start;
    st->spread = frames > 0.0
        ? (0.5 * seconds / (frames / st->sr)) * st->spread_norm : 0.0;
}

static void gd_recompute(gd_state *st)
{
    double time_s = (double)gd_clamp((float)st->rows_s[GD_TIME], 0.1f, 2.0f, 0.32f);
    double rate_hz = (double)gd_clamp((float)st->rows_s[GD_RATE], 0.0f, 50.0f, 10.0f);
    double density = (double)gd_clamp((float)st->rows_s[GD_DENSITY], 0.0f, 100.0f, 60.0f) / 100.0;
    double tilt = (double)gd_clamp((float)st->rows_s[GD_TILT], 0.0f, 100.0f, 50.0f) / 100.0;
    double spread = (double)gd_clamp((float)st->rows_s[GD_SPREAD], 0.0f, 100.0f, 50.0f) / 100.0;
    double detune = (double)gd_clamp((float)st->rows_s[GD_DETUNE], 1.0f, 2.0f, 1.0f);
    double semis = (double)gd_clamp((float)st->rows_s[GD_PITCH], -12.0f, 12.0f, 12.0f);
    double width = (double)gd_clamp((float)st->rows_s[GD_WIDTH], 0.0f, 100.0f, 40.0f) / 100.0;
    double dry_norm = (double)gd_clamp((float)st->rows_s[GD_DRY], 0.0f, 1.0f, 1.0f);
    double wet_norm = (double)gd_clamp((float)st->rows_s[GD_WET], 0.0f, 1.0f, 0.4f);
    double feedback = (double)gd_clamp((float)st->rows_s[GD_FEEDBACK], 0.0f, 1.0f, 0.15f);
    double sync = (double)gd_clamp((float)st->rows_s[GD_SYNC], 0.0f, 1.0f, 0.0f);
    double x, p;
    double pitch_norm = (semis + 12.0) / 24.0;

    st->time_norm = (time_s - 0.1) / 1.9;
    if (st->time_norm < 0.0) st->time_norm = 0.0;
    if (st->time_norm > 1.0) st->time_norm = 1.0;
    st->rate_norm = rate_hz / 50.0;
    if (st->rate_norm < 0.0) st->rate_norm = 0.0;
    if (st->rate_norm > 1.0) st->rate_norm = 1.0;
    st->density_norm = density;
    st->tilt_norm = tilt;
    st->spread_norm = spread;
    st->detune = detune;
    st->width = width;
    st->dry = (double)gd_mixer_gain((float)dry_norm);
    st->wet = (double)gd_mixer_gain((float)wet_norm);
    st->feedback = fmin(0.8, feedback);   /* keep the grain loop fading at the top */
    st->sync = sync;
    st->forward = st->rows_s[GD_FORWARD];
    st->low_k = st->rows_s[GD_LOW] <= 20.01 ? 0.0 : 1.0 - exp(-2.0 * GD_PI * st->rows_s[GD_LOW] / st->sr);
    st->high_k = st->rows_s[GD_BRIGHT] >= 14999.0 ? 1.0 : 1.0 - exp(-2.0 * GD_PI * st->rows_s[GD_BRIGHT] / st->sr);
    st->level = st->rows_s[GD_LEVEL] == 0.0 ? 1.0 : pow(10.0, st->rows_s[GD_LEVEL] / 20.0);
    x = (semis / 12.0) * log(2.0);
    p = (128.0 + x) / (128.0 - x);
    for (int i = 0; i < 6; ++i) p *= p;
    st->pitch = p * 440.0;
    (void)pitch_norm;
    st->tempo = 0.0;
    gd_prepare_timing(st);
}

static void gd_reset_state(gd_state *st)
{
    st->write = 0;
    st->valid = 0;
    st->slide_left = 0;
    st->delay = st->target >= 0.0 ? st->target : 0.0;
    st->active = 0;
    st->was[0] = st->dry; st->was[1] = st->wet; st->was[2] = st->level;
    st->countdown = 0.0;
    st->block_offset = 0;
    st->prev_in[0] = st->prev_in[1] = 0.0;
    st->prev_out[0] = st->prev_out[1] = 0.0;
    st->rng = 1ULL;
    st->low[0] = st->low[1] = st->high[0] = st->high[1] = 0.0;
    st->frozen = st->rows[GD_FREEZE] >= 0.5f ? 1.0 : 0.0;
    st->hold = (size_t)fmax(0.5 * st->sr, st->target);
    st->scope_at = 0;
    memset(st->scope_x, 0, sizeof(st->scope_x));
}

static size_t gd_size(float rate, const agm_files *files)
{
    double r = gd_rate_or_default(rate);
    (void)files;
    return sizeof(gd_state) + sizeof(gd_face) + gd_cap_frames(r) * 2 * sizeof(float);
}

static int gd_open(void *me, float rate, const agm_files *files)
{
    gd_state *st = (gd_state *)me;
    double r = gd_rate_or_default(rate);
    (void)files;
    if (!st) return 0;
    memset(st, 0, sizeof(*st) + sizeof(gd_face));
    st->sr = r;
    st->cap = gd_cap_frames(r);
    st->write = 0;
    st->valid = 0;
    st->dc_pole = exp(-100.0 * GD_PI / r);
    st->bpm = 120.0;
    st->tempo = 0.0;
    st->target = -1.0;
    st->delay = 0.0;
    st->rng = 1ULL;
    for (int i = 0; i < GD_ROWS; ++i) {
        st->rows[i] = gd_defaults[i];
        st->rows_s[i] = (double)gd_defaults[i];
    }
    gd_recompute(st);
    /* Host memory arrives zeroed; valid starts 0 so unwritten history reads 0. */
    return 1;
}

static void gd_say(void *me, const agm_event *e)
{
    gd_state *st = (gd_state *)me;
    if (!st || !e) return;
    switch (e->what) {
    case AGM_KNOB:
        if (e->index >= 0 && e->index < GD_ROWS) {
            st->rows[e->index] = gd_clamp(e->v, gd_min[e->index], gd_max[e->index],
                                          gd_defaults[e->index]);
            if (!st->started) st->rows_s[e->index] = (double)st->rows[e->index];
            st->dirty = 1;
        }
        break;
    case AGM_TEMPO:
        st->bpm = (e->v == e->v && fabsf(e->v) <= 3.4028234e38f && e->v > 0.0f)
                ? (double)e->v : 120.0;
        if (st->started && st->sync >= 0.5) gd_prepare_timing(st);
        break;
    case AGM_QUIET:
        for (int i = 0; i < GD_ROWS; ++i) st->rows_s[i] = (double)st->rows[i];
        gd_recompute(st);
        gd_reset_state(st);
        st->dirty = 0;
        break;
    default:
        break;
    }
}

static void gd_launch(gd_state *st)
{
    double jitter = 0.001 * gd_random(st);
    double low = 1.0 / st->detune;
    double half_pi = GD_PI / 2.0;
    double scale = 1.0 / ((GD_PI * GD_PI / 4.0) * (1.0 - GD_PI * GD_PI / 48.0));
    for (int side = 0; side < 2; ++side) {
        double position = st->start + st->range *
            fmin(1.0, jitter + 0.999 * st->spread * gd_random(st));
        double speed;
        if (position > st->delay) position = st->delay;   /* keep a new grain in written history while time slides */
        if (position < 0.0) position = 0.0;
        speed = st->pitch * (low + (st->detune - low) * gd_random(st)) / 440.0;
        double pan = st->width * gd_random(st);
        double angle = half_pi * (side == 0 ? pan : 1.0 - pan);
        if (st->active < GD_GRAINS) {
            gd_grain *g = &st->grains[st->active++];
            const int chord = (int)lrintf(st->rows[GD_CHORD]);
            double a1 = angle * angle, a2 = (half_pi - angle) * (half_pi - angle);
            g->position = position;
            g->from = st->delay;
            if (chord > 0) {                       /* each grain takes a note of the chord */
                static const signed char notes[5][6] = {
                    { 0, 0, 0, 0, 0, 0 }, { 0, 0, 12, 12, -12, 12 }, { 0, 7, 12, 0, 7, -5 },
                    { 0, 4, 7, 12, 0, 7 }, { 0, 3, 7, 12, 0, 7 } };
                speed *= exp2((double)notes[chord > 4 ? 4 : chord][(int)(6.0 * gd_random(st)) % 6] / 12.0);
            }
            g->step = speed;
            if (st->forward > 0.0 && gd_random(st) < st->forward) {
                /* forwards, and far enough back not to run past what is there */
                const double back = (speed - 1.0) * (double)st->end + 4.0;
                if (st->delay - position < back) g->position = st->delay - back;
                g->step = -speed;
            }
            g->left = st->gain * (1.0 - a1 * (scale - (scale / 12.0) * a1));
            g->right = st->gain * (1.0 - a2 * (scale - (scale / 12.0) * a2));
            g->age = 0;
            g->peak = st->peak;
            g->end = st->end;
            g->number = ++st->born;
        }
    }
}

static void gd_process_frame(gd_state *st, float *ring, float raw_l, float raw_r,
                             float *out_l, float *out_r)
{
    double output_l = 0.0, output_r = 0.0, wet[2];
    double in_l, in_r, next_l = 0.0, next_r = 0.0;
    float yl, yr;

    if (st->period > 0.0 && st->countdown == 0.0) {
        gd_launch(st);
        st->countdown = st->period;
    }
    if (st->countdown > 0.0) --st->countdown;
    for (int i = 0; i < st->active;) {
        gd_grain *g = &st->grains[i];
        double window = g->age < g->peak
            ? (double)g->age / (double)g->peak
            : (double)(g->end - g->age) / (double)(g->end - g->peak);
        const double tap = (double)st->block_offset + 1.0 + g->from - g->position;
        if (tap >= 1.0) {
            output_l += (2.0 * window * g->left) * gd_read(st, ring, 0, tap);
            output_r += (2.0 * window * g->right) * gd_read(st, ring, 1, tap);
        }
        g->position -= g->step;
        if (++g->age == g->end) {
            *g = st->grains[--st->active];
        } else {
            ++i;
        }
    }
    if (st->slide_left > 0)
        st->delay = --st->slide_left > 0 ? st->delay + st->slide_step : st->target;
    if (++st->block_offset == GD_BLOCK) {
        st->block_offset = 0;
        for (int i = 0; i < st->active; ++i) st->grains[i].position -= GD_BLOCK;
    }
    in_l = (double)gd_finite_sample((double)raw_l);
    in_r = (double)gd_finite_sample((double)raw_r);
    for (int ch = 0; ch < 2; ++ch) {
        double input = ch == 0 ? in_l : in_r;
        double output = ch == 0 ? output_l : output_r;
        double sum = (double)gd_finite_sample(input + st->feedback * output);
        double filtered = (double)gd_finite_sample(
            sum - st->prev_in[ch] + st->dc_pole * st->prev_out[ch]);
        double x, square, next;
        st->prev_in[ch] = sum;
        st->prev_out[ch] = filtered;
        x = fmin(1.0, fmax(-1.0, filtered * (8.0 / 15.0)));
        square = x * x;
        next = x * (1.875 + square * (-1.25 + 0.375 * square));
        if (ch == 0) next_l = (double)gd_finite_sample(next);
        else next_r = (double)gd_finite_sample(next);
    }
    /* frozen, the line hears nothing new: it writes its own last piece again */
    st->frozen += st->frozen_step;
    if (st->frozen > 0.0) {
        next_l += st->frozen * (gd_read(st, ring, 0, (double)st->hold) - next_l);
        next_r += st->frozen * (gd_read(st, ring, 1, (double)st->hold) - next_r);
    }
    gd_write(st, ring, next_l, next_r);
    wet[0] = output_l; wet[1] = output_r;
    for (int ch = 0; ch < 2; ++ch) {
        st->high[ch] += st->high_k * (wet[ch] - st->high[ch]);
        wet[ch] = st->high[ch];
        st->low[ch] += st->low_k * (wet[ch] - st->low[ch]);
        wet[ch] -= st->low[ch];
        if (fabs(st->high[ch]) < 1e-30) st->high[ch] = 0.0;
        if (fabs(st->low[ch]) < 1e-30) st->low[ch] = 0.0;
    }
    yl = gd_limit(gd_finite_sample(st->level * (st->dry * in_l + st->wet * wet[0])));
    yr = gd_limit(gd_finite_sample(st->level * (st->dry * in_r + st->wet * wet[1])));
    if (st->dry == 1.0 && st->wet == 0.0 && st->level == 1.0) {
        yl = (raw_l == raw_l && fabsf(raw_l) <= GD_LIMIT) ? raw_l : yl;
        yr = (raw_r == raw_r && fabsf(raw_r) <= GD_LIMIT) ? raw_r : yr;
    }
    *out_l = yl;
    *out_r = yr;
}

static void gd_scope(gd_state *st, const float *l, const float *r, int frames, float *view)
{
    float peak = 0.0f;
    int i, start = 0;
    for (i = 0; i + 4 <= frames; i += 4) {
        st->scope_x[st->scope_at] = 0.125f * (l[i] + l[i + 1] + l[i + 2] + l[i + 3] +
                                              r[i] + r[i + 1] + r[i + 2] + r[i + 3]);
        st->scope_at = (st->scope_at + 1) % GD_SCOPE_KEPT;
    }
#define GD_SCOPE_X(n) st->scope_x[(st->scope_at + (n)) % GD_SCOPE_KEPT]
    for (i = 1; i < GD_SCOPE_KEPT - 126 && !start; ++i)
        if (GD_SCOPE_X(i - 1) < 0.0f && GD_SCOPE_X(i) >= 0.0f) start = i;
    for (i = 0; i < 64; ++i) {
        float v = 4.0f * GD_SCOPE_X(start + 2 * i);
        view[i] = 0.5f + 0.5f * v / (1.0f + fabsf(v));
    }
    for (i = 0; i < GD_SCOPE_KEPT; ++i)
        if (fabsf(st->scope_x[i]) > peak) peak = fabsf(st->scope_x[i]);
    view[64] = peak > 0.25f ? 1.0f : 4.0f * peak;
    for (i = 65; i < AGM_VIEW; ++i) view[i] = 0.0f;
#undef GD_SCOPE_X
}

static void gd_render(void *me, const agm_io *io)
{
    gd_state *st = (gd_state *)me;
    float *ring;
    const float *in_l, *in_r;
    float *out_l, *out_r;
    int done = 0, frames;

    if (!st || !io) return;
    frames = io->frames;
    ring = gd_ring(st);
    in_l = io->in[0];
    in_r = io->in[1];
    out_l = io->out[0];
    out_r = io->out[1];
    if (!st->started) {
        for (int k = 0; k < GD_ROWS; ++k) st->rows_s[k] = (double)st->rows[k];
        st->target = -1.0;
        st->delay = 0.0;
        gd_recompute(st);
        gd_reset_state(st);
        st->dirty = 0;
        st->started = 1;
    }
    while (done < frames) {
        int n = frames - done;
        if (n > AGM_STEP) n = AGM_STEP;
        if (st->dirty) {
            double w = 1.0 - exp(-(double)n / (0.020 * st->sr));
            int changed = 0;
            for (int k = 0; k < GD_ROWS; ++k) {
                double target = (double)st->rows[k];
                double old = st->rows_s[k];
                double value = old + w * (target - old);
                if (fabs(target - value) <= 1e-7 * fmax(1.0, fabs(target))) value = target;
                if (value != old) {
                    st->rows_s[k] = value;
                    changed = 1;
                }
            }
            if (changed) gd_recompute(st);
            else st->dirty = 0;
        }
        {
            const double to = st->rows[GD_FREEZE] >= 0.5f ? 1.0 : 0.0, by = (double)n / (0.030 * st->sr);
            const double next = fmin(st->frozen + by, fmax(st->frozen - by, to));
            if (st->frozen == 0.0 && to > 0.0) st->hold = (size_t)fmax(0.5 * st->sr, st->target);
            st->frozen_step = (next - st->frozen) / n;
            st->frozen_to = next;
        }
        {   /* they walk evenly to where the knobs have them */
            const double dry = st->dry, wet = st->wet, level = st->level;
            st->step[0] = (dry - st->was[0]) / n; st->step[1] = (wet - st->was[1]) / n; st->step[2] = (level - st->was[2]) / n;
            st->to[0] = dry; st->to[1] = wet; st->to[2] = level;
            st->dry = st->was[0]; st->wet = st->was[1]; st->level = st->was[2];
        }
        for (int sy = 0; sy < n; ++sy) {
            st->dry += st->step[0]; st->wet += st->step[1]; st->level += st->step[2];
            int i = done + sy;
            gd_process_frame(st, ring, in_l[i], in_r[i], &out_l[i], &out_r[i]);
        }
        st->frozen = st->frozen_to;
        st->dry = st->was[0] = st->to[0]; st->wet = st->was[1] = st->to[1]; st->level = st->was[2] = st->to[2];
        done += n;
    }
    if (io->light) for (int i = 0; i < AGM_SQUARES; ++i) io->light[i] = 0.0f;
    if (io->view) {
        gd_scope(st, out_l, out_r, frames, io->view);
        gd_look(st, (gd_face *)((unsigned char *)st + sizeof(gd_state)), ring, io);
        gd_seen_look(st, ring, io);
    } else st->seen.looked = 0;
}

AGM_EXPORT(atelier_eff_grain_delay) = {
    sizeof(agm_module), AGM_ABI, "atelier.eff.grain-delay",
    gd_size, gd_open, 0, gd_say, gd_render, 0, 0, 0
};
