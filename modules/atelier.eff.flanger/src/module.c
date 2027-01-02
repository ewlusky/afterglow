/* Flanger effect module for the Atelier module kit (agm.h, ABI 1).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 * Stereo flanger with triangle-wave LFO, cubic interpolation taps, feedback with soft clip
 * and DC block, stereo width crossfeed, phase offset and tap inversion. Its laws and constants
 * follow FlangerState and flangerRingFrames from EffectRack.cpp in TROPIC, part of Solstice (MIT,
 * Copyright (c) 2026 Ahmed Sabbour), with our fixes, re-expressed with real row units. No
 * externals; the rings of the wet and of the dry sound live in the same copy after the header. */
#include <math.h>
#include <stddef.h>
#include <string.h>
#include "agm.h"

#define FL_ROWS 12
#define FL_LIMIT 15.999f
#define FL_SCOPE_KEPT 256
#define FL_PI 3.14159265358979323846

#define FL_TWO_PI_A 6.2831854820251465
#define FL_TWO_PI_B 6.2831850051879883
#define FL_INV_TWO_PI 0.15915493667125702
#define FL_TWO_OVER_PI 0.63661974668502808
#define FL_PI_F 3.1415927410125732
#define FL_WAVE_CURVE 0.40528473258018494
#define FL_ONE_THIRD 0.3333333432674408
#define FL_ONE_SIXTH 0.1666666716337204
#define FL_HP_FREQ 251.32742309570312

enum {
    FL_RATE = 0, FL_DEPTH = 1, FL_POSITION = 2, FL_FEEDBACK = 3,
    FL_WIDTH = 4, FL_PHASE = 5, FL_MODE = 6, FL_MIX = 7,
    FL_SYNC = 8, FL_THROUGH = 9, FL_LOW = 10, FL_LEVEL = 11
};

typedef struct {
    double sr;
    int started;
    int dirty;
    float rows[FL_ROWS];
    double rows_s[FL_ROWS];
    double maximum_delay, base_delay, delay_span;
    double feedback, input_gain, high_pass;
    double sign, cross, mix, phase_offset;
    double phase, phase_inc, delay_slew;
    double delay[2], dc[2], aim[2];         /* aim: the sweep, once smoothed, so that a new speed bends in */
    double sign_to, sign_step, inc_to, tug;
    size_t ring_size, ring_mask, write;
    double through, middle, dry_delay;      /* how far the dry waits for the sweep to pass it */
    double split, low[2];                   /* below Low the sound stays dry */
    double dry_gain, wet_gain, level;       /* as they are now, and their steps for this block of 32 */
    double dry_to, wet_to, level_to, dry_step, wet_step, level_step;
    int playing;
    double bpm, beat, pull, cycle_beats;    /* the song's place, and the sweep's length in beats (0: free) */
    float scope_x[FL_SCOPE_KEPT];
    int scope_at;
} fl_state;

#include "face.h"

static const float fl_defaults[FL_ROWS] = { 0.497253f, 2.5f, 3.0f, 0.65f, 100.0f, 0.0f, 0.0f, 0.5f, 0.0f, 0.0f, 20.0f, 0.0f };
static const float fl_min[FL_ROWS] = { 0.1f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 20.0f, -24.0f };
static const float fl_max[FL_ROWS] = { 5.0f, 10.0f, 10.0f, 1.0f, 100.0f, 359.0f, 1.0f, 1.0f, 1.0f, 1.0f, 800.0f, 12.0f };

static float fl_clamp(float v, float lo, float hi, float fallback)
{
    if (!(v == v)) return fallback;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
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

static size_t fl_next_pow2(size_t n)
{
    size_t p = 1;
    while (p < n) p <<= 1;
    return p;
}

static size_t fl_ring_frames(double rate)
{
    double maximum = fmax(2.0, rate * 0.01);
    double need = 1.0 + floor(maximum + maximum + 4.0);
    size_t n = need < 3.0 ? 3 : (size_t)need;
    return fl_next_pow2(n);
}

static float *fl_ring(fl_state *st)
{
    return (float *)((unsigned char *)st + sizeof(fl_state) + sizeof(fl_face));
}

static double fl_wave(double phase)
{
    double angle = fabs(phase * FL_TWO_PI_A);
    double wrapped = angle - trunc(angle * FL_INV_TWO_PI) * FL_TWO_PI_A;
    int quadrant;
    double triangle;
    if (wrapped < 0.0) wrapped = 0.0;
    if (wrapped > FL_TWO_PI_B) wrapped = FL_TWO_PI_B;
    quadrant = (int)trunc(wrapped * FL_TWO_OVER_PI);
    if (quadrant > 3) quadrant = 3;
    if (quadrant == 0) triangle = wrapped;
    else if (quadrant == 1) triangle = FL_PI_F - wrapped;
    else if (quadrant == 2) triangle = wrapped - FL_PI_F;
    else triangle = FL_TWO_PI_B - wrapped;
    return (1.0 - triangle * triangle * FL_WAVE_CURVE) * ((quadrant == 0 || quadrant == 3) ? 1.0 : -1.0);
}

static double fl_target(const fl_state *st, double phase)
{
    return (0.5 * (fl_wave(phase) + 1.0)) * st->delay_span + st->base_delay;
}

static double fl_read(const float *ring, const fl_state *st, int ch, int index)
{
    size_t at = ((size_t)(long)index) & st->ring_mask;
    return (double)ring[(size_t)ch * st->ring_size + at];
}

static double fl_tap(const float *ring, const fl_state *st, int ch)
{
    double position = (double)st->write - st->delay[ch] - 2.0;
    double floored = floor(position);
    int index = (int)floored;
    double fraction = position - floored;
    double a = fl_read(ring, st, ch, index - 1);
    double b = fl_read(ring, st, ch, index);
    double c = fl_read(ring, st, ch, index + 1);
    double d = fl_read(ring, st, ch, index + 2);
    double A = 0.5 * (b - c) + (d - a) * FL_ONE_SIXTH;
    double B = 0.5 * (c + a) - b;
    double C = (c - a * FL_ONE_THIRD) - b * 0.5 - d * FL_ONE_SIXTH;
    return st->sign * (((A * fraction + B) * fraction + C) * fraction + b);
}

/* The dry sound `back` frames ago; back 0 is the sample itself, bit for bit. */
static double fl_dry(const float *ring, const fl_state *st, int ch, double back)
{
    const float *r = ring + (size_t)(2 + ch) * st->ring_size;
    size_t at = st->write - (size_t)back;
    double f = back - floor(back);
    double b = (double)r[at & st->ring_mask], c = (double)r[(at - 1) & st->ring_mask];
    if (f == 0.0) return b;
    if (back < 1.0) return b + f * (c - b);
    {
        double a = (double)r[(at + 1) & st->ring_mask], e = (double)r[(at - 2) & st->ring_mask];
        double line = b + f * (c - b);
        double A = 0.5 * (b - c) + (e - a) * FL_ONE_SIXTH;
        double B = 0.5 * (c + a) - b;
        double C = (c - a * FL_ONE_THIRD) - b * 0.5 - e * FL_ONE_SIXTH;
        double curve = ((A * f + B) * f + C) * f + b;
        double w = back < 2.0 ? back - 1.0 : 1.0;
        return line + w * (curve - line);
    }
}

static double fl_feedback_sample(fl_state *st, double input, int ch)
{
    double clipped = 0.5 * (fabs(input + 2.0) - fabs(input - 2.0));
    double shaped = ((fabs(clipped) * 0.0625 - 0.25) * (clipped * clipped) + 1.0) * clipped;
    double filtered = shaped - st->dc[ch];
    st->dc[ch] += st->high_pass * filtered;
    return filtered;
}

static void fl_recompute(fl_state *st)
{
    double maximum = fmax(2.0, st->sr * 0.01);
    double rate_hz = (double)fl_clamp((float)st->rows_s[FL_RATE], 0.1f, 5.0f, 0.497253f);
    double depth_ms = (double)fl_clamp((float)st->rows_s[FL_DEPTH], 0.0f, 10.0f, 2.5f);
    double position_ms = (double)fl_clamp((float)st->rows_s[FL_POSITION], 0.0f, 10.0f, 3.0f);
    double fb = (double)fl_clamp((float)st->rows_s[FL_FEEDBACK], 0.0f, 1.0f, 0.65f);
    double width = (double)fl_clamp((float)st->rows_s[FL_WIDTH], 0.0f, 100.0f, 100.0f);
    double phase_deg = (double)fl_clamp((float)st->rows_s[FL_PHASE], 0.0f, 359.0f, 0.0f);
    double mode = (double)fl_clamp((float)st->rows_s[FL_MODE], 0.0f, 1.0f, 0.0f);
    double mix = (double)fl_clamp((float)st->rows_s[FL_MIX], 0.0f, 1.0f, 0.5f);
    st->maximum_delay = maximum;
    st->base_delay = fmin(maximum, fmax(0.0, maximum * position_ms / 10.0));
    st->delay_span = maximum * depth_ms / 10.0;
    st->feedback = fmin(0.985, sqrt(fb));   /* at 1 what is in the loop would never fade */
    st->input_gain = sqrt(fmax(0.0, 1.0 - 0.95 * st->feedback));
    st->high_pass = fmin(1.0, FL_HP_FREQ / st->sr);
    st->sign_to = 1.0 - 2.0 * mode;
    st->cross = 0.5 - 0.5 * width / 100.0;
    st->mix = mix;
    /* Phase turns the right sweep; Width carries it a quarter turn further, so a mono sound opens up too */
    st->phase_offset = phase_deg / 360.0 + 0.25 * width / 100.0;
    st->phase_offset -= floor(st->phase_offset);
    st->through = (double)fl_clamp((float)st->rows_s[FL_THROUGH], 0.0f, 1.0f, 0.0f) * fmin(1.0, 8.0 * mix);
    st->middle = st->base_delay + 0.5 * st->delay_span + 2.0;
    st->split = 1.0 - exp(-2.0 * FL_PI * (double)fl_clamp((float)st->rows_s[FL_LOW], 20.0f, 800.0f, 20.0f) / st->sr);
    {
        double db = (double)fl_clamp((float)st->rows_s[FL_LEVEL], -24.0f, 12.0f, 0.0f);
        double loop = fmin(0.9, st->feedback * st->feedback);
        double wet = st->input_gain * st->input_gain / (1.0 - loop);
        double gain = 1.0 / sqrt((1.0 - mix) * (1.0 - mix) + mix * mix * wet);
        st->level_to = db == 0.0 ? 1.0 : pow(10.0, db / 20.0);
        st->dry_to = mix > 0.0 ? gain * (1.0 - mix) : 1.0;
        st->wet_to = mix > 0.0 ? gain * mix : 0.0;
    }
    st->cycle_beats = 0.0;
    if (st->rows[FL_SYNC] >= 0.5f) {
        /* the musical length nearest to Rate at this tempo */
        static const double lengths[] = { 64, 48, 32, 24, 16, 12, 8, 6, 4, 3, 2, 1.5, 1, 0.75, 0.5, 1.0 / 3.0, 0.25 };
        double wanted = log(st->bpm / (60.0 * rate_hz)), best = 1e9;
        for (int i = 0; i < (int)(sizeof lengths / sizeof lengths[0]); ++i) {
            double off = fabs(log(lengths[i]) - wanted);
            if (off < best) { best = off; st->cycle_beats = lengths[i]; }
        }
        rate_hz = st->bpm / (60.0 * st->cycle_beats);
    }
    st->inc_to = fmin(1.0, fmax(0.0, rate_hz / st->sr));
}

static void fl_reset_line(fl_state *st)
{
    float *ring = fl_ring(st);
    memset(ring, 0, st->ring_size * 4 * sizeof(float));
    st->write = 0;
    st->phase = st->playing && st->cycle_beats > 0.0 ? st->beat / st->cycle_beats - floor(st->beat / st->cycle_beats) : 0.0;
    st->low[0] = st->low[1] = 0.0;
    st->dry_delay = st->through * st->middle;
    st->dry_gain = st->dry_to;
    st->wet_gain = st->wet_to;
    st->level = st->level_to;
    st->dc[0] = 0.0;
    st->dc[1] = 0.0;
    st->sign = st->sign_to;
    st->phase_inc = st->inc_to;
    st->delay_slew = fmin(1.0, 14.0 * st->phase_inc);
    st->tug = st->playing && st->cycle_beats > 0.0 ? 1.0 : 0.0;
    st->delay[0] = st->aim[0] = fl_target(st, st->phase);
    st->delay[1] = st->aim[1] = fl_target(st, st->phase + st->phase_offset);
    st->scope_at = 0;
    memset(st->scope_x, 0, sizeof(st->scope_x));
}

static size_t fl_size(float rate, const agm_files *files)
{
    double r = fl_rate_or_default(rate);
    (void)files;
    return sizeof(fl_state) + sizeof(fl_face) + fl_ring_frames(r) * 4 * sizeof(float);
}

static int fl_open(void *me, float rate, const agm_files *files)
{
    fl_state *st = (fl_state *)me;
    double r = fl_rate_or_default(rate);
    (void)files;
    if (!st) return 0;
    memset(st, 0, sizeof(*st) + sizeof(fl_face));
    st->sr = r;
    st->bpm = 120.0;
    st->pull = 1.0 - exp(-(double)AGM_STEP / (0.1 * r));
    st->ring_size = fl_ring_frames(r);
    st->ring_mask = st->ring_size - 1;
    st->write = 0;
    for (int i = 0; i < FL_ROWS; ++i) {
        st->rows[i] = fl_defaults[i];
        st->rows_s[i] = (double)fl_defaults[i];
    }
    fl_recompute(st);
    /* Host memory arrives zeroed; the ring is zero here and valid until written. */
    fl_reset_line(st);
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
    case AGM_TEMPO:
        if (e->v >= 5.0f && e->v <= 2000.0f && (double)e->v != st->bpm) { st->bpm = (double)e->v; st->dirty = 1; }
        break;
    case AGM_BEAT:
        if (e->v == e->v && fabsf(e->v) <= 1.0e12f) { st->beat = (double)e->v; st->playing = 1; }
        break;
    case AGM_STOP:
        st->playing = 0;
        break;
    case AGM_QUIET:
        for (int i = 0; i < FL_ROWS; ++i) st->rows_s[i] = (double)st->rows[i];
        fl_recompute(st);
        fl_reset_line(st);
        st->dirty = 0;
        break;
    default:
        break;
    }
}

static float fl_out(float raw, double y)
{
    if ((float)y == raw && fabsf(raw) <= FL_LIMIT) return raw;
    return fl_limit(fl_finite_sample(y));
}

/* Once per 32 frames: the sweep glides to the song's place, never jumps. */
static void fl_follow_song(fl_state *st, int frames)
{
    if (st->playing && st->cycle_beats > 0.0) {
        double gap = st->beat / st->cycle_beats - st->phase;
        gap -= floor(gap + 0.5);
        st->tug += 0.02 * (1.0 - st->tug);
        st->phase += st->pull * st->tug * gap;
        st->phase -= floor(st->phase);
        st->beat += (double)frames / st->sr * st->bpm / 60.0;
    } else st->tug = 0.0;
    st->phase_inc += 0.02 * (st->inc_to - st->phase_inc);
    st->delay_slew = fmin(1.0, 14.0 * st->phase_inc);
    st->sign_step = (st->sign_to - st->sign) / frames;
    st->dry_step = (st->dry_to - st->dry_gain) / frames;
    st->wet_step = (st->wet_to - st->wet_gain) / frames;
    st->level_step = (st->level_to - st->level) / frames;
}

static void fl_process_frame(fl_state *st, float *ring, float raw_l, float raw_r,
                             float *out_l, float *out_r)
{
    const size_t mask = st->ring_mask, size = st->ring_size;
    const double in[2] = { fl_finite_value((double)raw_l), fl_finite_value((double)raw_r) };
    double tap[2], dry[2], y[2], back;
    int ch;
    st->write = (st->write + 1) & mask;
    st->phase = fmod(st->phase + st->phase_inc, 1.0);
    st->aim[0] += (fl_target(st, st->phase) - st->aim[0]) * st->delay_slew;
    st->aim[1] += (fl_target(st, fmod(st->phase + st->phase_offset, 1.0)) - st->aim[1]) * st->delay_slew;
    st->delay[0] += (st->aim[0] - st->delay[0]) * 0.002;
    st->delay[1] += (st->aim[1] - st->delay[1]) * 0.002;
    st->sign += st->sign_step;
    back = st->through * st->middle;
    st->dry_delay += (back - st->dry_delay) * 0.0004;
    if (fabs(back - st->dry_delay) < 1e-3) st->dry_delay = back;
    st->dry_gain += st->dry_step;
    st->wet_gain += st->wet_step;
    st->level += st->level_step;
    for (ch = 0; ch < 2; ++ch) {
        ring[(size_t)(2 + ch) * size + st->write] = (float)in[ch];
        tap[ch] = fl_tap(ring, st, ch);
        dry[ch] = fl_dry(ring, st, ch, st->dry_delay);
    }
    for (ch = 0; ch < 2; ++ch) {
        const double wet = tap[ch] + st->cross * (tap[1 - ch] - tap[ch]);
        double high;
        /* what lies below Low passes by; the rest is swept */
        st->low[ch] += st->split * (dry[ch] - st->low[ch]);
        high = dry[ch] - st->low[ch];
        y[ch] = st->level * (dry[ch] + (st->dry_gain - 1.0) * high + st->wet_gain * wet);
        ring[(size_t)ch * size + st->write] = fl_finite_sample(
            fl_feedback_sample(st, high * st->input_gain + st->feedback * tap[ch], ch));
    }
    *out_l = fl_out(raw_l, y[0]);
    *out_r = fl_out(raw_r, y[1]);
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
    float *ring;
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
        fl_reset_line(st);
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
                double value = old + w * (target - old);
                if (fabs(target - value) <= 1e-7 * fmax(1.0, fabs(target))) value = target;
                if (value != old) {
                    st->rows_s[k] = value;
                    changed = 1;
                }
            }
            if (changed) fl_recompute(st);
            else st->dirty = 0;
        }
        fl_follow_song(st, n);
        for (int sy = 0; sy < n; ++sy) {
            int i = done + sy;
            fl_process_frame(st, ring, in_l[i], in_r[i], &out_l[i], &out_r[i]);
        }
        done += n;
    }

    if (io->light) for (int i = 0; i < AGM_SQUARES; ++i) io->light[i] = 0.0f;
    if (io->view) {
        fl_scope(st, out_l, out_r, frames, io->view);
        fl_look(st, (fl_face *)(st + 1), io);
    }
}

AGM_EXPORT(atelier_eff_flanger) = {
    sizeof(agm_module), AGM_ABI, "atelier.eff.flanger",
    fl_size, fl_open, 0, fl_say, fl_render, 0, 0, 0
};

#include "drawn.h"
AGM_FACE(atelier_eff_flanger) = { sizeof(agm_face), sizeof(sp_seen), sp_draw };
