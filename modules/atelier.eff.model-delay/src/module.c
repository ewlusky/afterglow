/* Model Delay effect module for the Atelier module kit (agm.h, ABI 1).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 * Stereo model delay: three delay models (word-cut/DC, held digital, tape/reverse with
 * emphasis and saturation), ping-pong, filters, tone, crossover, width and sync. Its laws
 * follow DelayState ModelDelay and helpers from EffectRack.cpp in TROPIC, part of Solstice
 * (MIT, Copyright (c) 2026 Ahmed Sabbour), with our fixes, re-expressed in real row units. */
#include <math.h>
#include <stddef.h>
#include <string.h>
#include "agm.h"

#define MD_ROWS 16
#define MD_LIMIT 15.999f
#define MD_SCOPE_KEPT 256
#define MD_PI 3.14159265358979323846
#define MD_PASS_Q 1.212
#define MD_BUTTER 0.70710678118654752
#define MD_TAPE_KNEE 0.75
#define MD_PING_FB 0.8

enum {
    MD_LEN_L = 0, MD_LEN_R = 1, MD_SYNC = 2, MD_LINK = 3, MD_MODEL = 4, MD_PING = 5,
    MD_LOWPASS = 6, MD_HIGHPASS = 7, MD_INGAIN = 8, MD_SLEW = 9, MD_FEEDBACK = 10,
    MD_CROSS = 11, MD_TONE = 12, MD_WIDTH = 13, MD_MIX = 14, MD_DRIVE = 15
};

typedef struct { double b0, b1, b2, a1, a2; } md_bq;
typedef struct { double z1, z2; } md_hist;

typedef struct {
    double sr;
    int started, dirty;
    float rows[MD_ROWS];
    double rows_s[MD_ROWS];
    size_t cap, head, valid;
    double bpm, tempo;
    double target[2], tap[2], step[2];
    double dry[2], wet[2], feedback[2];
    int pingpong, model_type, hold_frames, hold_phase;
    double cross, width, drive_gain, drive_slope, input_gain;
    double tap_speed, reverse_speed, hold_share, word_steps;
    double previous[2], held[2];
    md_bq high_pass, low_pass, tone, emphasis, de_emphasis;
    md_hist high_hist[2], low_hist[2], tone_hist[2], emphasis_hist[2], de_emphasis_hist[2];
    double dc_coeff, input_dc, output_dc;
    size_t tape_frame;
    float scope_x[MD_SCOPE_KEPT];
    int scope_at;
} md_state;

static const float md_defaults[MD_ROWS] = {
    500.0f, 500.0f, 0.0f, 1.0f, 0.0f, 0.0f, 15000.0f, 20.0f, 0.0f, 50.0f,
    0.1f, 0.0f, 100.0f, 100.0f, 0.5f, 0.0f
};
static const float md_min[MD_ROWS] = {
    0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 20.0f, 20.0f, 0.0f, 0.0f,
    0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f
};
static const float md_max[MD_ROWS] = {
    2000.0f, 2000.0f, 1.0f, 1.0f, 2.0f, 1.0f, 15000.0f, 15000.0f, 20.0f, 100.0f,
    1.0f, 100.0f, 100.0f, 100.0f, 1.0f, 20.0f
};

static float md_clamp(float v, float lo, float hi, float fallback)
{
    if (!(v == v)) return fallback;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static double md_clean(double v)
{
    double a = fabs(v);
    if (a >= 1.0e-30 && a <= 1.7976931348623157e308) return v;
    return 0.0;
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

static size_t md_cap_frames(double rate)
{
    size_t frames = (size_t)ceil(rate * 2.002) + 3;   /* longest Time 2 s (+ model 2's .00125 s) */
    return frames < 3 ? 3 : frames;
}

static float *md_ring(md_state *st)
{
    return (float *)((unsigned char *)st + sizeof(md_state));
}

static double md_angle(double hz, double sr)
{
    return 2.0 * MD_PI * fmin(hz / sr, 0.45);
}

static double md_delay_beats(double raw)
{
    static const double third[3] = { 1.0, 4.0 / 3.0, 1.5 };
    int step = (int)nearbyint(28.0 * raw);
    int stop = 28 - step;
    if (step == 0) return 0.0;
    return 16.0 * exp2(-ceil((double)stop / 3.0)) * third[(3 - stop % 3) % 3];
}

static md_bq md_make(int response, double w, double q, double gain_db)
{
    md_bq f;
    double bounded_q = fmax(0.1, q);
    double cosine = cos(w), sine = sin(w);
    double gain = gain_db == 0.0 ? 1.0 : pow(10.0, gain_db / 40.0);
    double alpha = sine / (2.0 * bounded_q);
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a0 = 1.0, a1 = 0.0, a2 = 0.0, scale;
    if (response == 0) { /* lowpass */
        b0 = (1.0 - cosine) * 0.5; b1 = 1.0 - cosine; b2 = b0;
        a0 = 1.0 + alpha; a1 = -2.0 * cosine; a2 = 1.0 - alpha;
    } else if (response == 1) { /* highpass */
        b0 = (1.0 + cosine) * 0.5; b1 = -(1.0 + cosine); b2 = b0;
        a0 = 1.0 + alpha; a1 = -2.0 * cosine; a2 = 1.0 - alpha;
    } else { /* highshelf */
        double root = 2.0 * sqrt(gain) * alpha;
        b0 = gain * ((gain + 1.0) + (gain - 1.0) * cosine + root);
        b1 = -2.0 * gain * ((gain - 1.0) + (gain + 1.0) * cosine);
        b2 = gain * ((gain + 1.0) + (gain - 1.0) * cosine - root);
        a0 = (gain + 1.0) - (gain - 1.0) * cosine + root;
        a1 = 2.0 * ((gain - 1.0) - (gain + 1.0) * cosine);
        a2 = (gain + 1.0) - (gain - 1.0) * cosine - root;
    }
    scale = 1.0 / a0;
    f.b0 = b0 * scale; f.b1 = b1 * scale; f.b2 = b2 * scale;
    f.a1 = a1 * scale; f.a2 = a2 * scale;
    return f;
}

static double md_run(const md_bq *f, double input, md_hist *h)
{
    double output = f->b0 * input + h->z1;
    h->z1 = md_clean(f->b1 * input - f->a1 * output + h->z2);
    h->z2 = md_clean(f->b2 * input - f->a2 * output);
    return output;
}

static double md_read(const md_state *st, const float *ring, int ch, double frames,
                      size_t current_block, int cubic)
{
    size_t size = st->cap, offset, index, next;
    double fraction, a, b, linear;
    if (frames < 1.0) frames = 1.0;
    if (frames > (double)(size - 2)) frames = (double)(size - 2);
    offset = (size_t)frames;
    fraction = frames - (double)offset;
    index = st->head >= offset ? st->head - offset : st->head + size - offset;
    next = (index == 0 ? size : index) - 1;
    a = (offset <= st->valid && offset > current_block) ? (double)ring[index * 2 + (size_t)ch] : 0.0;
    b = (offset < st->valid && offset >= current_block) ? (double)ring[next * 2 + (size_t)ch] : 0.0;
    linear = a + fraction * (b - a);
    if (!cubic || fraction == 0.0) return linear;
    {
        double before = (offset - 1 <= st->valid && offset - 1 > current_block)
            ? (double)ring[((index + 1) % size) * 2 + (size_t)ch] : 0.0;
        size_t after_index = (next == 0 ? size : next) - 1;
        double after = (offset + 2 <= st->valid && offset + 2 > current_block)
            ? (double)ring[after_index * 2 + (size_t)ch] : 0.0;
        return linear + fraction * (fraction - 1.0) / 6.0
            * ((2.0 - fraction) * (before - 2.0 * a + b) + (1.0 + fraction) * (a - 2.0 * b + after));
    }
}

static void md_write(md_state *st, float *ring, double left, double right)
{
    ring[st->head * 2] = md_finite_sample(left);
    ring[st->head * 2 + 1] = md_finite_sample(right);
    if (++st->head == st->cap) st->head = 0;
    if (st->valid < st->cap) ++st->valid;
}

/* Beat step nearest to the knob's own seconds, no longer than `most`. */
static double md_nearest(double bpm, double wanted, double most)
{
    double best = 0.0, off = 0.0;
    if (wanted <= 0.0) return 0.0;
    for (int i = 1; i <= 28; ++i) {
        double s = md_delay_beats((double)i / 28.0) * 60.0 / bpm;
        double d = fabs(log(s / wanted));
        if (s <= most && (best == 0.0 || d < off)) {
            best = s;
            off = d;
        }
    }
    return best > 0.0 ? best : wanted;
}

static void md_prepare_tempo(md_state *st)
{
    double bpm = (st->bpm > 0.0 && fabs(st->bpm) <= 1.7976931348623157e308)
        ? fmax(30.0, st->bpm) : 120.0;
    double seconds[2];
    int link, sync;
    if (st->tempo == bpm || (st->tempo != 0.0 && st->rows_s[MD_SYNC] < 0.5)) return;
    st->tempo = bpm;
    link = st->rows_s[MD_LINK] >= 0.5;
    sync = st->rows_s[MD_SYNC] >= 0.5;
    for (int ch = 0; ch < 2; ++ch) {
        int side = link ? 1 : ch;
        float len = side == 0 ? (float)st->rows_s[MD_LEN_L] : (float)st->rows_s[MD_LEN_R];
        double raw = (double)md_clamp(len, 0.0f, 2000.0f, 500.0f) / 2000.0;
        double sec = 2.0 * raw;
        if (sync) sec = md_nearest(bpm, sec, 2.0);
        if (st->model_type == 2) sec = fmin(4.0, fmax(0.005, sec + 0.00125));
        else sec = fmax(0.005, sec);
        seconds[ch] = sec;
        st->target[ch] = st->sr * sec;
    }
    st->hold_frames = (int)(64.0 * seconds[1] * st->hold_share + 1e-9);
}

static void md_recompute(md_state *st)
{
    double low_hz = (double)md_clamp((float)st->rows_s[MD_LOWPASS], 20.0f, 15000.0f, 15000.0f);
    double high_hz = (double)md_clamp((float)st->rows_s[MD_HIGHPASS], 20.0f, 15000.0f, 20.0f);
    double in_db = (double)md_clamp((float)st->rows_s[MD_INGAIN], 0.0f, 20.0f, 0.0f);
    double slew = (double)md_clamp((float)st->rows_s[MD_SLEW], 0.0f, 100.0f, 50.0f) / 100.0;
    double fb = (double)md_clamp((float)st->rows_s[MD_FEEDBACK], 0.0f, 1.0f, 0.1f);
    double cross = (double)md_clamp((float)st->rows_s[MD_CROSS], 0.0f, 100.0f, 0.0f) / 100.0;
    double tone = (double)md_clamp((float)st->rows_s[MD_TONE], 0.0f, 100.0f, 100.0f) / 100.0;
    double width = (double)md_clamp((float)st->rows_s[MD_WIDTH], 0.0f, 100.0f, 100.0f) / 100.0;
    double mix = (double)md_clamp((float)st->rows_s[MD_MIX], 0.0f, 1.0f, 0.5f);
    double drive_db = (double)md_clamp((float)st->rows_s[MD_DRIVE], 0.0f, 20.0f, 0.0f);
    int model = (int)lrint((double)md_clamp((float)st->rows[MD_MODEL], 0.0f, 2.0f, 0.0f));
    if (model < 0) model = 0;
    if (model > 2) model = 2;
    st->model_type = model;
    st->pingpong = st->rows_s[MD_PING] >= 0.5;
    st->high_pass = md_make(1, md_angle(high_hz, st->sr), MD_PASS_Q, 0.0);
    st->low_pass = md_make(0, md_angle(low_hz, st->sr), MD_PASS_Q, 0.0);
    st->input_gain = pow(model == 2 ? 10.3 : 10.0, in_db / 20.0);
    st->drive_gain = pow(10.0, drive_db / 20.0);
    st->drive_slope = hypot(0.3, 0.6 * st->drive_gain);
    st->feedback[0] = st->feedback[1] = fmin(fb, 0.6 / st->drive_gain);   /* loop gain <= .6 so every model fades */
    st->cross = 0.5 * cross;
    st->width = width;
    st->wet[0] = st->wet[1] = mix;
    st->dry[0] = st->dry[1] = 1.0 - mix;
    if (model != 2) {
        double slew_frames = model == 0 ? 1229.0 : 81.0 + 16.0 * floor(624.0 * slew);
        st->tap_speed = fmin(1.0, 48000.0 / (st->sr * slew_frames));
        if (model == 1) st->hold_share = 1.0 / (1.0 + 15.0 * tone);
        else st->word_steps = exp2(7.0 + 16.0 * pow(tone, 1.5));
        {
            double angle = model == 1 ? md_angle(10000.0, st->sr) : 0.8 * MD_PI;
            st->tone = md_make(0, angle, MD_BUTTER, 0.0);
        }
    } else {
        double ms1 = floor(3.0 + 997.0 * slew), ms2 = floor(3.0 + 1997.0 * slew);
        st->tap_speed = 1.0 / fmax(32.0, st->sr * ms1 * 0.001);
        st->reverse_speed = 1.0 / fmax(32.0, st->sr * ms2 * 0.001);
        st->tone = md_make(0, md_angle(1000.0 + 6500.0 * tone, st->sr), MD_BUTTER, 0.0);
        st->emphasis = md_make(2, md_angle(500.0, st->sr), 0.5, 6.0);
        st->de_emphasis = md_make(2, md_angle(500.0, st->sr), 0.5, -6.0);
    }
    st->dc_coeff = 1.0 - exp(-2.0 * MD_PI * 10.0 / st->sr);
    st->tempo = 0.0;
    md_prepare_tempo(st);
}

static void md_reset_state(md_state *st)
{
    st->head = 0;
    st->valid = 0;
    st->tape_frame = 0;
    st->held[0] = st->held[1] = 0.0;
    st->previous[0] = st->previous[1] = 0.0;
    st->hold_phase = 0;
    st->input_dc = st->output_dc = 0.0;
    st->high_hist[0] = st->high_hist[1] = (md_hist){ 0.0, 0.0 };
    st->low_hist[0] = st->low_hist[1] = (md_hist){ 0.0, 0.0 };
    st->tone_hist[0] = st->tone_hist[1] = (md_hist){ 0.0, 0.0 };
    st->emphasis_hist[0] = st->emphasis_hist[1] = (md_hist){ 0.0, 0.0 };
    st->de_emphasis_hist[0] = st->de_emphasis_hist[1] = (md_hist){ 0.0, 0.0 };
    st->tap[0] = st->tap[1] = 0.0;   /* source ModelDelay reset: taps glide from zero */
    st->step[0] = st->step[1] = 0.0;
    st->scope_at = 0;
    memset(st->scope_x, 0, sizeof(st->scope_x));
}

static size_t md_size(float rate, const agm_files *files)
{
    double r = md_rate_or_default(rate);
    (void)files;
    return sizeof(md_state) + md_cap_frames(r) * 2 * sizeof(float);
}

static int md_open(void *me, float rate, const agm_files *files)
{
    md_state *st = (md_state *)me;
    double r = md_rate_or_default(rate);
    (void)files;
    if (!st) return 0;
    memset(st, 0, sizeof(*st));
    st->sr = r;
    st->cap = md_cap_frames(r);
    st->bpm = 120.0;
    st->tempo = 0.0;
    for (int i = 0; i < MD_ROWS; ++i) {
        st->rows[i] = md_defaults[i];
        st->rows_s[i] = (double)md_defaults[i];
    }
    st->hold_share = 1.0;
    st->word_steps = exp2(7.0 + 16.0);
    md_recompute(st);
    /* Host memory arrives zeroed; valid 0 guards the ring; taps start at zero as source reset. */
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
    case AGM_TEMPO:
        st->bpm = (e->v == e->v && fabsf(e->v) <= 3.4028234e38f && e->v > 0.0f)
                ? (double)e->v : 120.0;
        if (st->started && st->rows_s[MD_SYNC] >= 0.5) md_prepare_tempo(st);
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

static double md_filter(md_state *st, double signal, int ch)
{
    signal = md_run(&st->high_pass, signal, &st->high_hist[ch]);
    signal = md_run(&st->low_pass, signal, &st->low_hist[ch]);
    return md_run(&st->tone, signal, &st->tone_hist[ch]);
}

static void md_block_shared_dc(md_state *st, double value[2], double *state)
{
    for (int ch = 0; ch < 2; ++ch) {
        value[ch] -= *state;
        *state += st->dc_coeff * value[ch];
    }
}

static void md_cut_words(md_state *st, double value[2])
{
    for (int ch = 0; ch < 2; ++ch) {
        if (value[ch] == 0.0 || fabs(value[ch]) < 0.5 / st->word_steps) value[ch] = 0.0;
        else value[ch] = (floor(value[ch] * st->word_steps) + 0.5) / st->word_steps;
    }
}

static void md_clock_input(md_state *st, double value[2])
{
    double mix;
    if (++st->hold_phase >= st->hold_frames) {
        st->previous[0] = st->held[0];
        st->previous[1] = st->held[1];
        st->held[0] = value[0];
        st->held[1] = value[1];
        st->hold_phase = 0;
    }
    mix = 0.5 * (1.0 - (double)st->hold_phase / (double)st->hold_frames);
    for (int ch = 0; ch < 2; ++ch)
        value[ch] = st->held[ch] + mix * (st->previous[ch] - st->held[ch]);
}

static void md_process_frame(md_state *st, float *ring, float raw_l, float raw_r,
                             size_t frame, float *out_l, float *out_r)
{
    double input[2], delayed[2], next[2], left_tap, mono, right;
    input[0] = md_finite_value((double)raw_l);
    input[1] = md_finite_value((double)raw_r);
    delayed[0] = delayed[1] = 0.0;
    for (int ch = 0; ch < 2; ++ch) {
        double distance = st->target[ch] - st->tap[ch];
        if (st->model_type != 2 || st->tape_frame == 0 || (st->tape_frame + 1) % 32 == 0) {
            double speed = (st->model_type == 2 && distance < 0.0) ? st->reverse_speed : st->tap_speed;
            st->step[ch] = ceil(fabs(distance) * speed * 1000.0) / 1000.0;
        }
        st->tap[ch] += copysign(fmin(st->step[ch], fabs(distance)), distance);
        {
            double raw = md_read(st, ring, ch, st->tap[ch], frame % 512, st->model_type == 2);
            double filtered = md_filter(st, raw, ch);
            delayed[ch] = st->model_type == 2
                ? md_run(&st->de_emphasis, filtered, &st->de_emphasis_hist[ch])
                : (st->drive_gain / st->drive_slope) * tanh(st->drive_slope * filtered);
        }
    }
    if (st->model_type == 2) st->tape_frame = (st->tape_frame + 1) % 512;
    next[0] = input[0];
    next[1] = input[1];
    left_tap = delayed[0];
    if (st->model_type == 0) md_block_shared_dc(st, next, &st->input_dc);
    md_block_shared_dc(st, delayed, &st->output_dc);
    mono = 0.5 * (next[0] + next[1]);
    for (int ch = 0; ch < 2; ++ch) {
        if (st->pingpong) {
            next[ch] = ch == 0 ? st->input_gain * mono + MD_PING_FB * st->feedback[0] * delayed[1]
                               : left_tap;
        } else {
            next[ch] = st->input_gain * next[ch] + st->feedback[ch]
                * ((1.0 - st->cross) * delayed[ch] + st->cross * delayed[1 - ch]);
        }
    }
    if (st->model_type == 0) {
        md_cut_words(st, next);
    } else if (st->model_type == 1) {
        if (st->hold_frames > 0) md_clock_input(st, next);
        right = next[1];
        if (st->pingpong) next[1] = next[0];
        md_block_shared_dc(st, next, &st->input_dc);
        if (st->pingpong) next[1] = right;
    }
    if (st->model_type == 2)
        for (int ch = 0; ch < 2; ++ch)
            next[ch] = md_run(&st->emphasis, next[ch], &st->emphasis_hist[ch]);
    for (int ch = 0; ch < 2; ++ch)
        next[ch] = st->model_type == 2
            ? tanh(next[ch] * st->drive_gain * MD_TAPE_KNEE) / MD_TAPE_KNEE
            : tanh(0.8 * next[ch]) / 0.8;
    md_write(st, ring, next[0], next[1]);
    {
        double mid = 0.5 * (delayed[0] + delayed[1]);
        double side = 0.5 * st->width * (delayed[0] - delayed[1]);
        delayed[0] = mid + side;
        delayed[1] = mid - side;
    }
    {
        float yl = md_limit(md_finite_sample(st->dry[0] * input[0] + st->wet[0] * delayed[0]));
        float yr = md_limit(md_finite_sample(st->dry[1] * input[1] + st->wet[1] * delayed[1]));
        if (st->wet[0] == 0.0) {
            if (raw_l == raw_l && fabsf(raw_l) <= MD_LIMIT) yl = raw_l;
            if (raw_r == raw_r && fabsf(raw_r) <= MD_LIMIT) yr = raw_r;
        }
        *out_l = yl;
        *out_r = yr;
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
    float *ring;
    const float *in_l, *in_r;
    float *out_l, *out_r;
    int done = 0, frames;

    if (!st || !io) return;
    frames = io->frames;
    ring = md_ring(st);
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
            double wl = 1.0 - exp(-(double)n / (0.250 * st->sr));
            int changed = 0;
            for (int k = 0; k < MD_ROWS; ++k) {
                double target = (double)st->rows[k];
                double old = st->rows_s[k];
                double wk = (k == MD_LEN_L || k == MD_LEN_R) ? wl : w;
                double value = old + wk * (target - old);
                if (fabs(target - value) <= 1e-7 * fmax(1.0, fabs(target))) value = target;
                if (value != old) {
                    st->rows_s[k] = value;
                    changed = 1;
                }
            }
            if (changed) md_recompute(st);
            else st->dirty = 0;
        }
        for (int sy = 0; sy < n; ++sy) {
            int i = done + sy;
            md_process_frame(st, ring, in_l[i], in_r[i], (size_t)sy, &out_l[i], &out_r[i]);
        }
        done += n;
    }
    if (io->light) for (int i = 0; i < AGM_SQUARES; ++i) io->light[i] = 0.0f;
    if (io->view) md_scope(st, out_l, out_r, frames, io->view);
}

AGM_EXPORT(atelier_eff_model_delay) = {
    sizeof(agm_module), AGM_ABI, "atelier.eff.model-delay",
    md_size, md_open, 0, md_say, md_render, 0, 0, 0
};
