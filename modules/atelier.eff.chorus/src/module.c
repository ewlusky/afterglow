/* Chorus effect module for the Atelier module kit (agm.h, ABI 1).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 * Clean-room stereo chorus: three swept voices, three more at will, a rotated right channel, a
 * measured dry/wet table, a solid low end, slow drift per voice, and a vibrato that leaves one voice. No externals; all state lives in the copy. */
#include <math.h>
#include <string.h>
#include "agm.h"

#define CH_PI 3.14159265358979323846
#define CH_TWO_PI 6.28318530717958647692
#define CH_ROWS 10
#define CH_LIMIT 15.999f
#define CH_MAX_DELAY 8192      /* a power of two */
#define CH_VOICES 6
#define CH_SCOPE_KEPT 256

enum { CH_DEPTH = 0, CH_SPEED = 1, CH_WIDTH = 2, CH_MIX = 3,
       CH_LOW = 4, CH_BRIGHT = 5, CH_VOICE = 6, CH_DRIFT = 7, CH_VIBRATO = 8, CH_LEVEL = 9 };

typedef struct {
    double b0, b1, b2, a1, a2;
} ch_biquad;

typedef struct {
    double rate;
    int started;
    float rows[CH_ROWS];
    float rows_s[CH_ROWS];
    double delay_rate, advance, advance_more, phase, phase_more;
    double turn;                                /* how far the right side runs ahead */
    int write;
    /* walked evenly through 32 frames: dry, wet, the three extra voices, vibrato, level, the split, and the voices' low-pass */
    struct { double dry, wet, more, vibrato, level, split; ch_biquad lp; double place[CH_VOICES][2]; } now, aim, step;
    double low[2];
    unsigned int seed;
    double wander[CH_VOICES], wander_to[CH_VOICES], wander_slow[CH_VOICES];
    int wander_left[CH_VOICES];
    float delay[CH_MAX_DELAY][2];
    ch_biquad hp;
    double hp_z1[2], hp_z2[2], lp_z1[2], lp_z2[2];
    float scope_x[CH_SCOPE_KEPT];
    int scope_at;
} ch_state;

#include "face.h"

static const float ch_defaults[CH_ROWS] = { 2.2f, 0.37f, 15.0f, 0.25f, 90.0f, 2100.0f, 0.0f, 0.0f, 0.0f, 0.0f };
static const float ch_min[CH_ROWS] = { 1.0f, 0.1f, 0.0f, 0.0f, 20.0f, 1000.0f, 0.0f, 0.0f, 0.0f, -24.0f };
static const float ch_max[CH_ROWS] = { 5.0f, 1.0f, 60.0f, 1.0f, 500.0f, 16000.0f, 1.0f, 1.0f, 1.0f, 12.0f };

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

/* Slow, smooth chance: each voice picks a new place every one to three seconds and leans over to it. */
static void ch_wander(ch_state *st, double seconds)
{
    for (int v = 0; v < CH_VOICES; ++v) {
        if (--st->wander_left[v] <= 0) {
            st->seed = st->seed * 1664525u + 1013904223u;
            st->wander_to[v] = (double)(st->seed >> 8) / 8388608.0 - 1.0;
            st->wander_left[v] = (int)((1.0 + 2.0 * (double)((st->seed >> 3) & 1023u) / 1023.0) / seconds);
        }
        st->wander_slow[v] += fmin(1.0, seconds / 0.7) * (st->wander_to[v] - st->wander_slow[v]);
        st->wander[v] += fmin(1.0, seconds / 0.7) * (st->wander_slow[v] - st->wander[v]);
    }
}

/* Where everything should be at the end of this block of 32 */
static void ch_recompute(ch_state *st)
{
    static const double centre[CH_VOICES] = { 15.0, 15.0, 15.0, 9.5, 19.0, 12.0 };       /* ms */
    static const double at[CH_VOICES] = { 0.0, 1.0 / 3.0, -1.0 / 3.0, 0.1, 0.45, 0.8 };
    const double depth = (double)st->rows_s[CH_DEPTH], drift = (double)st->rows_s[CH_DRIFT];
    const double mix = (double)st->rows_s[CH_MIX], db = (double)st->rows_s[CH_LEVEL];
    st->advance = (double)st->rows_s[CH_SPEED] / st->rate;
    st->advance_more = 0.618 * st->advance;
    st->turn = (double)st->rows_s[CH_WIDTH] / 360.0;
    ch_mix_gains(mix, &st->aim.dry, &st->aim.wet);
    st->aim.more = (double)st->rows_s[CH_VOICE];
    st->aim.vibrato = (double)st->rows_s[CH_VIBRATO] * fmin(1.0, 8.0 * mix);
    st->aim.level = db == 0.0 ? 1.0 : pow(10.0, db / 20.0);
    st->aim.split = 1.0 - exp(-ch_angle((double)st->rows_s[CH_LOW], st->rate));
    st->aim.lp = ch_biquad_lowpass(ch_angle((double)st->rows_s[CH_BRIGHT], st->rate), 0.75 + 0.58 * fmin(1.0, 2100.0 / (double)st->rows_s[CH_BRIGHT]));
    for (int v = 0; v < CH_VOICES; ++v) for (int ch = 0; ch < 2; ++ch) {
        const double phase = (v < 3 ? st->phase : st->phase_more) + at[v] + (ch ? st->turn : 0.0);
        const double away = drift * (ch ? st->wander[(v + 1) % CH_VOICES] : st->wander[v]);
        st->aim.place[v][ch] = st->delay_rate / 1000.0 * (centre[v] + (v < 3 ? depth : 0.6 * depth) * sin(CH_TWO_PI * phase) + 3.0 * away);
    }
}

static void ch_settle(ch_state *st)
{
    for (int i = 0; i < CH_ROWS; ++i) st->rows_s[i] = st->rows[i];
    st->phase = st->phase_more = 0.0;
    st->seed = 20261231u;
    memset(st->wander, 0, sizeof st->wander); memset(st->wander_to, 0, sizeof st->wander_to);
    memset(st->wander_slow, 0, sizeof st->wander_slow); memset(st->wander_left, 0, sizeof st->wander_left);
    ch_recompute(st);
    st->now = st->aim;
}

static size_t ch_size(float rate, const agm_files *files)
{
    (void)rate; (void)files;
    return sizeof(ch_state) + sizeof(ch_face);
}

static int ch_open(void *me, float rate, const agm_files *files)
{
    ch_state *st = (ch_state *)me;
    int i;
    (void)files;
    if (!st) return 0;
    memset(st, 0, sizeof(*st) + sizeof(ch_face));
    if (!(rate == rate) || rate < 8000.0f || rate > 192000.0f) rate = 48000.0f;
    st->rate = (double)rate;
    st->delay_rate = st->rate / 1.02;
    st->hp = ch_biquad_highpass(ch_angle(72.0, st->rate), 0.684);
    for (i = 0; i < CH_ROWS; ++i) st->rows[i] = ch_defaults[i];
    ch_settle(st);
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
        ch_settle(st);
        memset(st->delay, 0, sizeof(st->delay));
        st->low[0] = st->low[1] = 0.0;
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

/* The voice `frames` ago, through four points */
static double ch_read(const ch_state *st, int ch, double frames)
{
    const int back = (int)frames, at = st->write - back;
    const double f = frames - (double)back;
    const double a = (double)st->delay[(at + 1) & (CH_MAX_DELAY - 1)][ch], b = (double)st->delay[at & (CH_MAX_DELAY - 1)][ch];
    const double c = (double)st->delay[(at - 1) & (CH_MAX_DELAY - 1)][ch], d = (double)st->delay[(at - 2) & (CH_MAX_DELAY - 1)][ch];
    const double m = 0.5 * (c - a), n = 0.5 * (d - b);
    return b + f * (m + f * (3.0 * (c - b) - 2.0 * m - n + f * (2.0 * (b - c) + m + n)));
}

static float ch_process_sample(ch_state *st, float raw, int ch)
{
    const double dry = ch_finite_value(raw);
    double high, tap = 0.0, wet, y;
    st->low[ch] = ch_clean(st->low[ch] + st->now.split * (dry - st->low[ch]));
    high = dry - st->low[ch];                    /* the low end passes by; the two add up to the input */
    wet = ch_biquad_run(&st->now.lp, ch_biquad_run(&st->hp, high, &st->hp_z1[ch], &st->hp_z2[ch]),
                        &st->lp_z1[ch], &st->lp_z2[ch]);
    st->delay[st->write][ch] = ch_finite_sample(wet);
    if (st->now.wet > 0.0) {
        const double one = ch_read(st, ch, st->now.place[0][ch]);
        const double more = st->now.more, only = st->now.vibrato;
        tap = one + ch_read(st, ch, st->now.place[1][ch]) + ch_read(st, ch, st->now.place[2][ch]);
        if (more > 0.0) {
            const double extra = ch_read(st, ch, st->now.place[3][ch]) - ch_read(st, ch, st->now.place[4][ch])
                               + ch_read(st, ch, st->now.place[5][ch]);
            tap = (1.0 - 0.2 * more) * tap + 0.7 * more * extra;
        }
        y = st->now.dry * high + st->now.wet * (0.300365 * high + 0.9524 * tap);
        y += only * (1.1 * one - y);             /* vibrato: the dry leaves, one voice stays */
        y += st->low[ch];
    } else y = dry;
    y *= st->now.level;
    if ((float)y == raw && fabsf(raw) <= CH_LIMIT) return raw;
    return ch_limit(ch_finite_sample(y));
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
        ch_settle(st);
        st->started = 1;
    }

    while (done < frames) {
        const int n = AGM_STEP;
        const float w = 1.0f - expf(-(float)n / (0.020f * (float)st->rate));
        double *now = (double *)&st->now, *step = (double *)&st->step;
        const double *aim = (const double *)&st->aim;
        for (int k = 0; k < CH_ROWS; ++k) {
            const float gap = st->rows[k] - st->rows_s[k];
            st->rows_s[k] = fabsf(gap) <= 1e-6f * fmaxf(1.0f, fabsf(st->rows[k])) ? st->rows[k] : st->rows_s[k] + w * gap;
        }
        st->phase += st->advance * n;
        st->phase_more += st->advance_more * n;
        st->phase -= floor(st->phase);
        st->phase_more -= floor(st->phase_more);
        ch_wander(st, n / st->rate);
        ch_recompute(st);
        for (size_t k = 0; k < sizeof st->now / sizeof(double); ++k) step[k] = (aim[k] - now[k]) / n;
        for (int i = done; i < done + n; ++i) {
            for (size_t k = 0; k < sizeof st->now / sizeof(double); ++k) now[k] += step[k];
            out_l[i] = ch_process_sample(st, in_l[i], 0);
            out_r[i] = ch_process_sample(st, in_r[i], 1);
            st->write = (st->write + 1) & (CH_MAX_DELAY - 1);
        }
        st->now = st->aim;
        done += n;
    }

    if (io->light) for (int i = 0; i < AGM_SQUARES; ++i) io->light[i] = 0.0f;
    if (io->view) {
        ch_scope(st, out_l, out_r, frames, io->view);
        ch_look(st, (ch_face *)(st + 1), io);
    }
}

AGM_EXPORT(atelier_eff_chorus) = {
    sizeof(agm_module), AGM_ABI, "atelier.eff.chorus",
    ch_size, ch_open, 0, ch_say, ch_render, 0, 0, 0
};

#include "drawn.h"
AGM_FACE(atelier_eff_chorus) = { sizeof(agm_face), sizeof(nl_seen), nl_draw };
