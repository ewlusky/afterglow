/* Echo Machine effect module for the Atelier module kit (agm.h, ABI 1).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 * A stereo echo with three machines: Clean (a one-pole tone in the loop), Digital (a slower clock
 * and fewer bits each time round) and Tape (emphasis, a soft tape and a little wow). Times glide or
 * fade, everything else walks in 32 frames, and the loop's gain never reaches 1, so all of it fades
 * away. It grew out of a delay whose laws followed EffectRack.cpp in TROPIC, part of Solstice (MIT,
 * Copyright (c) 2026 Ahmed Sabbour); the loop is new. No externals; the ring follows the header. */
#include <math.h>
#include <stddef.h>
#include <string.h>
#include "agm.h"

#define MD_ROWS 19
#define MD_LIMIT 15.999f
#define MD_SCOPE_KEPT 256
#define MD_PI 3.14159265358979323846
#define MD_BUTTER 0.70710678118654752
#define MD_LONGEST 2.4            /* seconds: what a musical length may come to */

enum {
    MD_LEN_L = 0, MD_LEN_R = 1, MD_SYNC = 2, MD_LINK = 3, MD_MODEL = 4, MD_PING = 5,
    MD_LOWPASS = 6, MD_HIGHPASS = 7, MD_INGAIN = 8, MD_SLEW = 9, MD_FEEDBACK = 10,
    MD_CROSS = 11, MD_TONE = 12, MD_WIDTH = 13, MD_MIX = 14, MD_DRIVE = 15,
    MD_WOBBLE = 16, MD_DUCK = 17, MD_LEVEL = 18
};

typedef struct { double b0, b1, b2, a1, a2; } md_bq;
typedef struct { double z1, z2; } md_hist;

typedef struct {
    double sr, bpm;
    int started;
    float rows[MD_ROWS];
    double rows_s[MD_ROWS];
    size_t cap, head, valid;
    double target[2], from[2], to[2], fade[2], fade_step;   /* the place read from: fades (Slew 0) ... */
    double glide;                                           /* ... or glides there, so that the pitch swoops */
    double wow, flutter, sway[2], sway_step[2];             /* the tape's wobble, in frames */
    /* walked evenly through 32 frames */
    struct {
        double dry, wet, feedback, cross, width, in, drive, makeup, duck, level;
        double machine[3];               /* how much each machine counts: a change fades over */
        double dark, low_on, high_on;    /* the tone in the loop, and whether the two passes are in at all */
        double clock, words;             /* Digital: its clock per frame, and its steps */
        md_bq low, high;
    } now, aim, step;
    md_bq emphasis, de_emphasis;
    md_hist low_hist[2], high_hist[2], emphasis_hist[2], de_emphasis_hist[2];
    double toned[2], still[2], still_rate;
    double held[2], held_phase;
    double loud, loud_up, loud_down;
    float scope_x[MD_SCOPE_KEPT];
    int scope_at;
} md_state;

#include "face.h"

static const float md_defaults[MD_ROWS] = {
    500.0f, 500.0f, 0.0f, 1.0f, 0.0f, 0.0f, 15000.0f, 20.0f, 0.0f, 0.0f,
    0.35f, 0.0f, 70.0f, 100.0f, 0.35f, 0.0f, 0.0f, 0.0f, 0.0f
};
static const float md_min[MD_ROWS] = {
    0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 20.0f, 20.0f, 0.0f, 0.0f,
    0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, -24.0f
};
static const float md_max[MD_ROWS] = {
    2000.0f, 2000.0f, 1.0f, 1.0f, 2.0f, 1.0f, 15000.0f, 15000.0f, 20.0f, 100.0f,
    1.0f, 100.0f, 100.0f, 100.0f, 1.0f, 20.0f, 1.0f, 1.0f, 12.0f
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
    return (size_t)ceil(rate * (MD_LONGEST + 0.03)) + 8;
}

static float *md_ring(md_state *st)
{
    return (float *)((unsigned char *)st + sizeof(md_state) + sizeof(md_face));
}

static double md_angle(double hz, double sr)
{
    return 2.0 * MD_PI * fmin(hz / sr, 0.45);
}

static double md_pole(double hz, double sr)
{
    return 1.0 - exp(-md_angle(hz, sr));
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

/* The musical length, 1/32 to four bars with dots and triplets, nearest to this time as a ratio */
static double md_musical(double seconds, double bpm)
{
    static const double third[3] = { 1.0, 0.75, 2.0 / 3.0 };
    double best = seconds, off = 1e9;
    if (seconds < 0.005) return seconds;
    for (int k = -3; k <= 4; ++k) for (int q = 0; q < 3; ++q) {
        const double s = exp2((double)k) * third[q] * 60.0 / bpm, o = fabs(log(s / seconds));
        if (s <= MD_LONGEST && o < off) { off = o; best = s; }
    }
    return best;
}

static double md_at(const md_state *st, const float *ring, size_t back, int ch)
{
    size_t index;
    if (back > st->valid || back < 1) return 0.0;
    index = st->head >= back ? st->head - back : st->head + st->cap - back;
    return (double)ring[index * 2 + (size_t)ch];
}

/* The sound `frames` ago, through four points; on a whole frame it is that frame, exactly */
static double md_read(const md_state *st, const float *ring, int ch, double frames)
{
    size_t back;
    double f, a, b, c, d, m, n;
    frames = fmax(2.0, fmin((double)(st->cap - 4), frames));
    back = (size_t)frames;
    f = frames - (double)back;
    b = md_at(st, ring, back, ch);
    if (f == 0.0) return b;
    a = md_at(st, ring, back - 1, ch); c = md_at(st, ring, back + 1, ch); d = md_at(st, ring, back + 2, ch);
    m = 0.5 * (c - a); n = 0.5 * (d - b);
    return b + f * (m + f * (3.0 * (c - b) - 2.0 * m - n + f * (2.0 * (b - c) + m + n)));
}

/* Where everything should be at the end of this block of 32 */
static void md_recompute(md_state *st)
{
    const double *r = st->rows_s;
    const int sync = st->rows[MD_SYNC] >= 0.5f, link = st->rows[MD_LINK] >= 0.5f;
    const int model = (int)lrintf(st->rows[MD_MODEL]);
    const double tone = r[MD_TONE] / 100.0, slew = r[MD_SLEW] / 100.0, mix = r[MD_MIX], db = r[MD_LEVEL];
    const double k = 1.0 - exp(-(double)AGM_STEP / (0.010 * st->sr));
    const double drive = pow(10.0, r[MD_DRIVE] / 20.0);
    double sway, wow, flutter;
    for (int ch = 0; ch < 2; ++ch) {
        const int side = link ? 0 : ch;           /* linked, the left time drives both sides */
        double seconds = (double)st->rows[side ? MD_LEN_R : MD_LEN_L] / 1000.0;
        if (sync) seconds = md_musical(seconds, st->bpm);
        st->target[ch] = floor(fmax(0.003, seconds) * st->sr + 0.5);
    }
    st->glide = slew <= 0.01 ? 0.0 : 1.0 / (st->sr * 0.02 * pow(60.0, slew));
    /* at half way both are whole, so that Mix never makes a hole */
    st->aim.dry = fmin(1.0, 2.0 * (1.0 - mix));
    st->aim.wet = fmin(1.0, 2.0 * mix);
    st->aim.feedback = 0.95 * r[MD_FEEDBACK];
    st->aim.cross = r[MD_CROSS] / 100.0;
    if (st->rows[MD_PING] >= 0.5f) st->aim.cross = 1.0;
    st->aim.cross = st->now.cross + k * (st->aim.cross - st->now.cross);
    st->aim.width = r[MD_WIDTH] / 100.0;
    st->aim.in = pow(10.0, r[MD_INGAIN] / 20.0);
    st->aim.drive = 0.7 * drive;
    st->aim.makeup = pow(drive, 0.30);
    st->aim.duck = r[MD_DUCK];
    st->aim.level = db == 0.0 ? 1.0 : pow(10.0, db / 20.0);
    for (int i = 0; i < 3; ++i) {
        const double to = i == model ? 1.0 : 0.0, now = st->now.machine[i] + k * (to - st->now.machine[i]);
        st->aim.machine[i] = fabs(to - now) < 1e-4 ? to : now;
    }
    {
        /* Tone: how much of its top an echo keeps each time round. All the way up, Clean and Digital keep it all. */
        const double clean = tone >= 0.999 ? 1.0 : md_pole(600.0 * pow(25.0, tone), st->sr);
        const double tape = md_pole(900.0 * pow(10.0, tone), st->sr);
        st->aim.dark = st->aim.machine[0] * clean + st->aim.machine[1] + st->aim.machine[2] * tape;
    }
    st->aim.clock = fmin(1.0, 2500.0 * pow(20.0, tone) / st->sr);
    if (tone >= 0.999) st->aim.clock = 1.0;
    st->aim.words = exp2(6.0 + 10.0 * tone);
    st->aim.low_on = fmin(1.0, fmax(0.0, (15000.0 - r[MD_LOWPASS]) / 1500.0));
    st->aim.high_on = fmin(1.0, fmax(0.0, (r[MD_HIGHPASS] - 20.0) / 8.0));
    st->aim.low = md_make(0, md_angle(r[MD_LOWPASS], st->sr), MD_BUTTER, 0.0);
    st->aim.high = md_make(1, md_angle(r[MD_HIGHPASS], st->sr), MD_BUTTER, 0.0);
    /* the tape's own wow is a few cents; Wobble takes any machine up to about 40 */
    st->wow += (double)AGM_STEP * 0.63 / st->sr;
    st->flutter += (double)AGM_STEP * 6.1 / st->sr;
    st->wow -= floor(st->wow);
    st->flutter -= floor(st->flutter);
    wow = (0.0003 * st->aim.machine[2] + 0.0055 * r[MD_WOBBLE] * r[MD_WOBBLE]) * st->sr;
    flutter = (0.000012 * st->aim.machine[2] + 0.00012 * r[MD_WOBBLE]) * st->sr;
    for (int ch = 0; ch < 2; ++ch) {
        sway = wow * (1.0 + sin(2.0 * MD_PI * (st->wow + 0.12 * ch))) + flutter * (1.0 + sin(2.0 * MD_PI * (st->flutter + 0.2 * ch)));
        st->sway_step[ch] = (sway - st->sway[ch]) / AGM_STEP;
    }
}

static void md_settle(md_state *st)
{
    const int model = (int)lrintf(st->rows[MD_MODEL]);
    for (int i = 0; i < MD_ROWS; ++i) st->rows_s[i] = (double)st->rows[i];
    for (int i = 0; i < 3; ++i) st->now.machine[i] = i == model ? 1.0 : 0.0;
    st->now.cross = st->rows[MD_PING] >= 0.5f ? 1.0 : st->rows_s[MD_CROSS] / 100.0;
    st->wow = st->flutter = 0.0;
    st->sway[0] = st->sway[1] = 0.0;
    md_recompute(st);
    st->now = st->aim;
    for (int ch = 0; ch < 2; ++ch) {
        st->sway[ch] = st->sway_step[ch] * AGM_STEP;
        st->from[ch] = st->to[ch] = st->target[ch];
        st->fade[ch] = 1.0;
        st->low_hist[ch] = st->high_hist[ch] = st->emphasis_hist[ch] = st->de_emphasis_hist[ch] = (md_hist){ 0.0, 0.0 };
        st->toned[ch] = st->still[ch] = st->held[ch] = 0.0;
    }
    st->held_phase = 0.0;
    st->loud = 0.0;
    st->head = 0;
    st->valid = 0;          /* (the ring needs no clearing: `valid` says how much of it counts) */
}

static size_t md_size(float rate, const agm_files *files)
{
    (void)files;
    return sizeof(md_state) + sizeof(md_face) + md_cap_frames(md_rate_or_default(rate)) * 2 * sizeof(float);
}

static int md_open(void *me, float rate, const agm_files *files)
{
    md_state *st = (md_state *)me;
    const double r = md_rate_or_default(rate);
    (void)files;
    if (!st) return 0;
    memset(st, 0, sizeof(*st) + sizeof(md_face));
    st->sr = r;
    st->cap = md_cap_frames(r);
    st->bpm = 120.0;
    st->fade_step = 1.0 / (0.030 * r);
    st->still_rate = 1.0 - exp(-2.0 * MD_PI * 10.0 / r);
    st->loud_up = 1.0 - exp(-1.0 / (0.010 * r));
    st->loud_down = 1.0 - exp(-1.0 / (0.250 * r));
    st->emphasis = md_make(2, md_angle(1500.0, r), 0.5, 6.0);
    st->de_emphasis = md_make(2, md_angle(1500.0, r), 0.5, -6.0);
    for (int i = 0; i < MD_ROWS; ++i) st->rows[i] = md_defaults[i];
    md_settle(st);
    return 1;
}

static void md_say(void *me, const agm_event *e)
{
    md_state *st = (md_state *)me;
    if (!st || !e) return;
    switch (e->what) {
    case AGM_KNOB:
        if (e->index >= 0 && e->index < MD_ROWS)
            st->rows[e->index] = md_clamp(e->v, md_min[e->index], md_max[e->index], md_defaults[e->index]);
        break;
    case AGM_TEMPO:
        if (e->v >= 5.0f && e->v <= 2000.0f) st->bpm = (double)e->v;
        break;
    case AGM_QUIET:
        md_settle(st);
        break;
    default:
        break;
    }
}

/* One echo out of the ring, at a place that fades or glides */
static double md_tap(md_state *st, const float *ring, int ch)
{
    double y;
    st->sway[ch] += st->sway_step[ch];
    if (st->fade[ch] >= 1.0) {
        st->from[ch] = st->to[ch];
        if (st->glide > 0.0) {
            const double far = st->target[ch] - st->to[ch];
            const double go = fmax(-0.6, fmin(0.6, far * st->glide));
            st->to[ch] = fabs(far) < 0.02 ? st->target[ch] : st->to[ch] + go + (far > 0.0 ? 0.002 : -0.002);
            return md_read(st, ring, ch, st->to[ch] + st->sway[ch]);
        }
        if (st->target[ch] == st->to[ch]) return md_read(st, ring, ch, st->to[ch] + st->sway[ch]);
        st->to[ch] = st->target[ch];
        st->fade[ch] = 0.0;
    }
    st->fade[ch] = fmin(1.0, st->fade[ch] + st->fade_step);
    y = md_read(st, ring, ch, st->from[ch] + st->sway[ch]);
    return y + st->fade[ch] * (md_read(st, ring, ch, st->to[ch] + st->sway[ch]) - y);
}

static float md_out(float raw, double y)
{
    if ((float)y == raw && fabsf(raw) <= MD_LIMIT) return raw;
    return md_limit(md_finite_sample(y));
}

static void md_process_frame(md_state *st, float *ring, float raw_l, float raw_r, float *out_l, float *out_r)
{
    const double in[2] = { md_finite_value((double)raw_l), md_finite_value((double)raw_r) };
    const double playing = fmax(fabs(in[0]), fabs(in[1]));
    double *now = (double *)&st->now, echo[2], next[2], into[2], back = 1.0, mid, side, c;
    const double *step = (const double *)&st->step;
    int tick;
    for (size_t k = 0; k < sizeof st->now / sizeof(double); ++k) now[k] += step[k];
    c = st->now.cross;
    st->loud += (playing > st->loud ? st->loud_up : st->loud_down) * (playing - st->loud);
    if (st->now.duck > 0.0) {                    /* the echoes step back while you play */
        const double far = st->loud / (st->loud + 0.06);
        back = 1.0 / (1.0 + st->now.duck * 7.6 * far * far);
    }
    st->held_phase += st->now.clock;
    tick = st->held_phase >= 1.0;
    if (tick) st->held_phase -= floor(st->held_phase);
    for (int ch = 0; ch < 2; ++ch) {
        double x = md_tap(st, ring, ch);
        if (st->now.machine[2] > 0.0) x += st->now.machine[2] * (md_run(&st->de_emphasis, x, &st->de_emphasis_hist[ch]) - x);
        else st->de_emphasis_hist[ch] = (md_hist){ 0.0, 0.0 };
        if (tick) st->held[ch] = trunc(x * st->now.words) / st->now.words;
        x += st->now.machine[1] * (st->held[ch] - x);
        st->toned[ch] = md_clean(st->toned[ch] + st->now.dark * (x - st->toned[ch]));
        x = st->toned[ch];
        x += st->now.low_on * (md_run(&st->now.low, x, &st->low_hist[ch]) - x);
        x += st->now.high_on * (md_run(&st->now.high, x, &st->high_hist[ch]) - x);
        st->still[ch] = md_clean(st->still[ch] + st->still_rate * (x - st->still[ch]));
        echo[ch] = x - st->still[ch];
    }
    /* Crossover: the playing leans to the left and every echo comes back on the other side; all the way is ping-pong */
    into[0] = in[0] + c * (0.7071 * (in[0] + in[1]) - in[0]);
    into[1] = (1.0 - c) * in[1];
    for (int ch = 0; ch < 2; ++ch) {
        const double g = st->now.drive;
        double x = st->now.in * into[ch] + st->now.feedback * (echo[ch] + c * (echo[1 - ch] - echo[ch]));
        if (st->now.machine[2] > 0.0) x += st->now.machine[2] * (md_run(&st->emphasis, x, &st->emphasis_hist[ch]) - x);
        else st->emphasis_hist[ch] = (md_hist){ 0.0, 0.0 };
        next[ch] = tanh(g * x) / g;              /* never steeper than 1, so the loop always fades */
    }
    ring[st->head * 2] = md_finite_sample(next[0]);
    ring[st->head * 2 + 1] = md_finite_sample(next[1]);
    if (++st->head == st->cap) st->head = 0;
    if (st->valid < st->cap) ++st->valid;
    mid = 0.5 * (echo[0] + echo[1]);
    side = 0.5 * st->now.width * (echo[0] - echo[1]);
    back *= st->now.wet * st->now.makeup;
    *out_l = md_out(raw_l, st->now.level * (st->now.dry * in[0] + back * (mid + side)));
    *out_r = md_out(raw_r, st->now.level * (st->now.dry * in[1] + back * (mid - side)));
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
    if (!st || !io) return;
    ring = md_ring(st);
    if (!st->started) {
        md_settle(st);
        st->started = 1;
    }
    for (int done = 0; done < io->frames; done += AGM_STEP) {
        const double w = 1.0 - exp(-(double)AGM_STEP / (0.020 * st->sr));
        double *now = (double *)&st->now, *step = (double *)&st->step;
        const double *aim = (const double *)&st->aim;
        for (int k = 0; k < MD_ROWS; ++k) {
            const double target = (double)st->rows[k], old = st->rows_s[k];
            const int hz = k == MD_LOWPASS || k == MD_HIGHPASS;     /* these walk in octaves */
            const double value = old == target ? target : hz ? old * pow(target / old, w) : old + w * (target - old);
            st->rows_s[k] = fabs(target - value) <= 1e-6 * fmax(1.0, fabs(target)) ? target : value;
        }
        md_recompute(st);
        for (size_t k = 0; k < sizeof st->now / sizeof(double); ++k) step[k] = (aim[k] - now[k]) / AGM_STEP;
        for (int i = done; i < done + AGM_STEP; ++i)
            md_process_frame(st, ring, io->in[0][i], io->in[1][i], &io->out[0][i], &io->out[1][i]);
        st->now = st->aim;
    }
    if (io->light) for (int i = 0; i < AGM_SQUARES; ++i) io->light[i] = 0.0f;
    if (io->view) {
        md_scope(st, io->out[0], io->out[1], io->frames, io->view);
        md_look(st, (md_face *)((unsigned char *)st + sizeof(md_state)), io);
    }
}

AGM_EXPORT(atelier_eff_model_delay) = {
    sizeof(agm_module), AGM_ABI, "atelier.eff.model-delay",
    md_size, md_open, 0, md_say, md_render, 0, 0, 0
};

#include "drawn.h"
AGM_FACE(atelier_eff_model_delay) = { sizeof(agm_face), sizeof(nr_seen), nr_draw };
