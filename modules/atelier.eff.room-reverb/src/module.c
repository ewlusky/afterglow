/* Room Reverb effect module for the Atelier module kit (agm.h, ABI 1).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 * Clean-room stereo room reverb: pre-delay, a low-cut mono send into 8 damped
 * combs per side whose read places drift slowly through a Hermite hand into
 * spare ring room (deeper into history only, so a drifting comb keeps its
 * length), 4 allpasses per side, mid/side step, ducking, freeze and a level
 * trim. The wet is held to one energy across size and damping, so mix means
 * the same everywhere. No externals; all state lives in the copy. */
#include <math.h>
#include <string.h>
#include "agm.h"

#define RV_ROWS 9
#define RV_LIMIT 15.999f
#define RV_SCOPE_KEPT 256
#define RV_MAX_PRE 19202
#define RV_MAX_COMB 7200
#define RV_DRIFT_ROOM 144         /* frames of ring past the loop the drift may reach */
#define RV_MAX_ALLPASS 2600
#define RV_TWO_PI 6.283185307179586
#define RV_WET_A 3.646             /* 3 * sqrt(1.4767): keeps v1's wet level */
#define RV_FREEZE_FB 0.985         /* frozen loop gain; the tail dies in ~17 s */
#define RV_DAMP_TOP 14000.0
#define RV_DAMP_BOTTOM 900.0
#define RV_DAMP_SLOPE -2.7444178    /* ln(RV_DAMP_BOTTOM / RV_DAMP_TOP) */

enum { RV_DELAY = 0, RV_SIZE = 1, RV_DAMPING = 2, RV_MIX = 3, RV_LOW = 4,
       RV_MOTION = 5, RV_DUCK = 6, RV_FREEZE = 7, RV_LEVEL = 8 };

typedef struct {
    float line[RV_MAX_COMB];
    int len, cap;              /* loop length; ring capacity len + RV_DRIFT_ROOM */
    int head;
    float last;
} rv_comb;

typedef struct {
    float line[RV_MAX_ALLPASS];
    int len, head;
} rv_allpass;

#define RV_FACE_KEPT 64
typedef struct { float way[RV_FACE_KEPT], peak, lit[6], in; double time; int at; } rv_face;      /* what the picture keeps: face.h */

typedef struct {
    double rate;
    int started;
    float rows[RV_ROWS];
    float rows_s[RV_ROWS];
    int pre_size;
    int pre_from, pre_to;      /* frames: fades from one read place to the other */
    double pre_fade;           /* 0 to 1 */
    int pre_head_l, pre_head_r;
    float pre_l[RV_MAX_PRE];
    float pre_r[RV_MAX_PRE];
    rv_comb comb_l[8], comb_r[8];
    rv_allpass ap_l[4], ap_r[4];
    double hp_lp;                   /* low-cut state on the mono send */
    double env, env_att, env_rel;   /* duck envelope on what comes in */
    double lfo_phase[8];            /* drift of the comb read places, radians */
    double lfo_a[8], lfo_b[8];      /* offsets in samples, chunk start and end */
    double c_fb, c_a, c_fb_loop, c_wet, c_dry, c_level, c_low_k, c_motion;
    double from[3], to[3];           /* wet, dry and level at the ends of this step */
    double c_duck_amt, c_freeze, c_send_prev, c_duck_prev;
    float scope_x[RV_SCOPE_KEPT];
    int scope_at;
    int looked;                     /* somebody looks at the face: face.h */
    rv_face face;
} rv_state;

static const float rv_defaults[RV_ROWS] = { 15.0f, 0.1f, 0.7f, 0.25f, 20.0f, 0.2f, 0.0f, 0.0f, 0.0f };
static const float rv_min[RV_ROWS] = { 0.0f, 0.0f, 0.0f, 0.0f, 20.0f, 0.0f, 0.0f, 0.0f, -24.0f };
static const float rv_max[RV_ROWS] = { 100.0f, 1.0f, 1.0f, 1.0f, 600.0f, 1.0f, 1.0f, 1.0f, 12.0f };
static const int rv_comb_bases[8] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
static const int rv_allpass_bases[4] = { 556, 441, 341, 225 };
/* the drift: each comb at its own slow rate and reach */
static const double rv_lfo_rate[8] = { 0.06, 0.11, 0.08, 0.14, 0.05, 0.12, 0.09, 0.16 };
static const double rv_lfo_depth[8] = { 1.0, 0.6, 0.85, 0.5, 0.95, 0.55, 0.8, 0.65 };

static float rv_clamp(float v, float lo, float hi)
{
    if (!(v == v)) return lo;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static double rv_clampd(double v, double lo, double hi)
{
    if (!(v == v)) return lo;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static double rv_finite_value(float v)
{
    if (!(v == v)) return 0.0;
    if (v > 3.4028234e38f) return 0.0;
    if (v < -3.4028234e38f) return 0.0;
    return (double)v;
}

static float rv_finite_sample(double v)
{
    if (!(v == v)) return 0.0f;
    if (v > 3.4028234e38) return 3.4028234e38f;
    if (v < -3.4028234e38) return -3.4028234e38f;
    return (float)v;
}

static float rv_limit(float v)
{
    if (!(v == v)) return 0.0f;
    if (v > RV_LIMIT) return RV_LIMIT;
    if (v < -RV_LIMIT) return -RV_LIMIT;
    return v;
}

/* one-pole coefficient with its half-power at fc */
static double rv_damp_a(double fc, double rate)
{
    double w, c, disc;
    if (!(fc > 0.0) || !(rate > 0.0)) return 0.0;
    w = RV_TWO_PI * fc / rate;
    if (w >= 3.14159265) return 0.0;
    c = 4.0 - 2.0 * cos(w);
    disc = c * c - 4.0;
    if (disc <= 0.0) return 0.0;
    c = 0.5 * (c - sqrt(disc));
    if (c < 0.0) return 0.0;
    return c > 0.995 ? 0.995 : c;
}

/* mean energy gain of one comb round, loop gain g and filter a: 1/(1-g^2) when a = 0 */
static double rv_loop_energy(double g, double a)
{
    double m = g * g, p = (1.0 - a) * (1.0 - a), s = (1.0 + a) * (1.0 + a);
    double al = p * (1.0 - m), be = s - m * p, e;
    if (!(al > 1e-12) || !(be > 1e-12)) return 1.0;
    e = 1.0 + m * p / sqrt(al * be);
    return (e == e && e > 0.0 && e < 1e9) ? e : 1.0;
}

static void rv_recompute(rv_state *st)
{
    double size = rv_clampd((double)st->rows_s[RV_SIZE], 0.0, 1.0);
    double damp = rv_clampd((double)st->rows_s[RV_DAMPING], 0.0, 1.0);
    double mix = rv_clampd((double)st->rows_s[RV_MIX], 0.0, 1.0);
    double low = rv_clampd((double)st->rows_s[RV_LOW], 20.0, 600.0);
    double motion = rv_clampd((double)st->rows_s[RV_MOTION], 0.0, 1.0);
    double duck = rv_clampd((double)st->rows_s[RV_DUCK], 0.0, 1.0);
    double freeze = rv_clampd((double)st->rows_s[RV_FREEZE], 0.0, 1.0);
    double level = rv_clampd((double)st->rows_s[RV_LEVEL], -24.0, 12.0);
    double fc, a;

    st->c_fb = 0.7 + 0.28 * size;
    fc = RV_DAMP_TOP * exp(RV_DAMP_SLOPE * damp);
    if (fc > 0.45 * st->rate) fc = 0.45 * st->rate;
    a = rv_damp_a(fc, st->rate);
    st->c_a = a * (1.0 - freeze);          /* frozen: the loop filter opens */
    st->c_fb_loop = st->c_fb * (1.0 - freeze) + RV_FREEZE_FB * freeze;

    /* wet energy held flat over size and damping, so mix means the same */
    st->c_wet = RV_WET_A * mix / sqrt(rv_loop_energy(st->c_fb, a));
    st->c_dry = mix <= 0.5 ? 1.0 : 2.0 * (1.0 - mix);
    st->c_low_k = 1.0 - exp(-RV_TWO_PI * low / st->rate);
    st->c_level = (level == 0.0) ? 1.0 : pow(10.0, level / 20.0);
    {   /* up to 0.7 ms of drift, kept inside the ring's spare room */
        double m = 0.0007 * st->rate * motion;
        st->c_motion = m > (double)(RV_DRIFT_ROOM - 2) ? (double)(RV_DRIFT_ROOM - 2) : m;
    }
    st->c_duck_amt = duck;
    st->c_freeze = freeze;
}

/* where the pre-delay reads for the knob as it stands */
static int rv_pre_frames(const rv_state *st)
{
    int frames = 1 + (int)floor(rv_clampd((double)st->rows[RV_DELAY] / 1000.0, 0.0, 0.1) * st->rate);
    return frames > st->pre_size ? st->pre_size : frames;
}

static void rv_pre_snap(rv_state *st)
{
    st->pre_from = st->pre_to = rv_pre_frames(st);
    st->pre_fade = 1.0;
}

static size_t rv_size(float rate, const agm_files *files)
{
    (void)rate; (void)files;
    return sizeof(rv_state);
}

static int rv_open(void *me, float rate, const agm_files *files)
{
    rv_state *st = (rv_state *)me;
    int i;
    (void)files;
    if (!st) return 0;
    memset(st, 0, sizeof(*st));
    if (!(rate == rate) || rate < 8000.0f || rate > 192000.0f) rate = 48000.0f;
    st->rate = (double)rate;
    st->pre_size = 1 + (int)floor(0.1 * st->rate);
    if (st->pre_size < 2) st->pre_size = 2;
    if (st->pre_size > RV_MAX_PRE - 1) st->pre_size = RV_MAX_PRE - 1;
    for (i = 0; i < 8; ++i) {
        int len_l = (int)floor(st->rate * (double)rv_comb_bases[i] / 44100.0);
        int len_r = (int)floor(st->rate * (double)(rv_comb_bases[i] + 23) / 44100.0);
        if (len_l < 4) len_l = 4;
        if (len_r < 4) len_r = 4;
        if (len_l > RV_MAX_COMB - RV_DRIFT_ROOM) len_l = RV_MAX_COMB - RV_DRIFT_ROOM;
        if (len_r > RV_MAX_COMB - RV_DRIFT_ROOM) len_r = RV_MAX_COMB - RV_DRIFT_ROOM;
        st->comb_l[i].len = len_l;
        st->comb_r[i].len = len_r;
        st->comb_l[i].cap = len_l + RV_DRIFT_ROOM;
        st->comb_r[i].cap = len_r + RV_DRIFT_ROOM;
    }
    for (i = 0; i < 4; ++i) {
        int len_l = (int)floor(st->rate * (double)rv_allpass_bases[i] / 44100.0);
        int len_r = (int)floor(st->rate * (double)(rv_allpass_bases[i] + 23) / 44100.0);
        if (len_l < 1) len_l = 1;
        if (len_r < 1) len_r = 1;
        if (len_l > RV_MAX_ALLPASS) len_l = RV_MAX_ALLPASS;
        if (len_r > RV_MAX_ALLPASS) len_r = RV_MAX_ALLPASS;
        st->ap_l[i].len = len_l;
        st->ap_r[i].len = len_r;
    }
    for (i = 0; i < RV_ROWS; ++i) {
        st->rows[i] = rv_defaults[i];
        st->rows_s[i] = rv_defaults[i];
    }
    st->env_att = 1.0 - exp(-1.0 / (0.010 * st->rate));
    st->env_rel = 1.0 - exp(-1.0 / (0.300 * st->rate));
    for (i = 0; i < 8; ++i) st->lfo_phase[i] = 2.399963229728653 * (double)i;
    st->c_send_prev = 1.0;
    st->c_duck_prev = 1.0;
    rv_recompute(st);
    rv_pre_snap(st);
    return 1;
}

static void rv_say(void *me, const agm_event *e)
{
    rv_state *st = (rv_state *)me;
    if (!st || !e) return;
    switch (e->what) {
    case AGM_KNOB:
        if (e->index >= 0 && e->index < RV_ROWS) {
            st->rows[e->index] = rv_clamp(e->v, rv_min[e->index], rv_max[e->index]);
            if (!st->started) st->rows_s[e->index] = st->rows[e->index];
        }
        break;
    case AGM_QUIET:
        for (int i = 0; i < RV_ROWS; ++i) st->rows_s[i] = st->rows[i];
        rv_recompute(st);
        rv_pre_snap(st);
        memset(st->pre_l, 0, sizeof(st->pre_l));
        memset(st->pre_r, 0, sizeof(st->pre_r));
        st->pre_head_l = st->pre_head_r = 0;
        for (int i = 0; i < 8; ++i) {
            memset(st->comb_l[i].line, 0, (size_t)st->comb_l[i].cap * sizeof(float));
            memset(st->comb_r[i].line, 0, (size_t)st->comb_r[i].cap * sizeof(float));
            st->comb_l[i].head = 0;
            st->comb_r[i].head = 0;
            st->comb_l[i].last = 0.0f;
            st->comb_r[i].last = 0.0f;
            st->lfo_a[i] = 0.0;
            st->lfo_b[i] = 0.0;
        }
        for (int i = 0; i < 4; ++i) {
            memset(st->ap_l[i].line, 0, (size_t)st->ap_l[i].len * sizeof(float));
            memset(st->ap_r[i].line, 0, (size_t)st->ap_r[i].len * sizeof(float));
            st->ap_l[i].head = 0;
            st->ap_r[i].head = 0;
        }
        st->hp_lp = 0.0;
        st->env = 0.0;
        st->c_send_prev = 1.0 - st->c_freeze;
        st->c_duck_prev = 1.0;
        break;
    default:
        break;
    }
}

static double rv_pre_run(rv_state *st, double in, int ch)
{
    int size = st->pre_size;
    float *buf = ch ? st->pre_r : st->pre_l;
    int *head = ch ? &st->pre_head_r : &st->pre_head_l;
    double out = (double)buf[(*head + size - st->pre_to) % size];
    if (st->pre_fade < 1.0) {
        double from = (double)buf[(*head + size - st->pre_from) % size];
        out = from + st->pre_fade * (out - from);
    }
    buf[*head] = rv_finite_sample(in);
    *head = (*head + 1) % size;
    return out;
}

/* reads len + o frames back through a cubic hand; o = 0 is the plain comb.
 * The ring is longer than the loop, so the drift only reaches deeper into
 * history: the hand never nears the write point, and the loop never shortens. */
static double rv_comb_run(rv_comb *c, double in, double feedback, double a, double o)
{
    float *ln = c->line;
    int cap = c->cap;
    int head = c->head;
    double pos = (double)(head - c->len) - o;   /* read cell: delay = len + o */
    int base = (int)floor(pos);
    double t = pos - (double)base;
    int i0, i1, i2;
    double x0, x1, x2, x3, out, last;

    base %= cap;
    if (base < 0) base += cap;
    i0 = base - 1; if (i0 < 0) i0 += cap;
    i1 = base + 1; if (i1 >= cap) i1 -= cap;
    i2 = base + 2; if (i2 >= cap) i2 -= cap;
    x0 = ln[i0]; x1 = ln[base]; x2 = ln[i1]; x3 = ln[i2];
    out = ((0.5 * (x3 - x0) - 1.5 * (x2 - x1)) * t
           + x0 - 2.5 * x1 + 2.0 * x2 - 0.5 * x3) * t * t
          + 0.5 * (x2 - x0) * t + x1;
    last = a * (double)c->last + (1.0 - a) * out;
    c->last = rv_finite_sample(last);
    ln[head] = rv_finite_sample(in + feedback * last);
    if (++c->head >= cap) c->head = 0;
    return out;
}

static double rv_ap_run(rv_allpass *a, double in)
{
    double out = (double)a->line[a->head];
    a->line[a->head] = rv_finite_sample(in + 0.5 * out);
    if (++a->head >= a->len) a->head = 0;
    return rv_finite_sample(out - in);
}

#include "face.h"

static void rv_process_sample(rv_state *st, float raw_l, float raw_r,
                              const double *ofs, double frac,
                              double send_fm, double send_to,
                              double duck_fm, double duck_to,
                              float *out_l, float *out_r)
{
    double dry_l = rv_finite_value(raw_l);
    double dry_r = rv_finite_value(raw_r);
    st->c_wet = st->from[0] + (st->to[0] - st->from[0]) * frac;
    st->c_dry = st->from[1] + (st->to[1] - st->from[1]) * frac;
    st->c_level = st->from[2] + (st->to[2] - st->from[2]) * frac;
    double dl = rv_pre_run(st, dry_l, 0);
    double dr = rv_pre_run(st, dry_r, 1);
    if (st->pre_fade < 1.0) st->pre_fade += 1.0 / (0.020 * st->rate);

    {
        double ax = 0.5 * (fabs(dry_l) + fabs(dry_r));   /* the duck hears the input */
        double k = ax > st->env ? st->env_att : st->env_rel;
        st->env += k * (ax - st->env);
    }

    {
        double send = dl + dr;
        st->hp_lp += st->c_low_k * (send - st->hp_lp);  /* low cut on the send */
        send = (send - st->hp_lp) * 0.015 * (send_fm + (send_to - send_fm) * frac);
        double wet_l = 0.0, wet_r = 0.0;
        for (int i = 0; i < 8; ++i) {
            wet_l += rv_comb_run(&st->comb_l[i], send, st->c_fb_loop, st->c_a, ofs[i]);
            wet_r += rv_comb_run(&st->comb_r[i], send, st->c_fb_loop, st->c_a, ofs[i]);
        }
        for (int i = 0; i < 4; ++i) {
            wet_l = rv_ap_run(&st->ap_l[i], wet_l);
            wet_r = rv_ap_run(&st->ap_r[i], wet_r);
        }
        {
            double mid = 0.5 * (wet_l + wet_r);
            double side = 0.5 * (wet_l - wet_r);
            wet_l = mid + side;
            wet_r = mid - side;
        }
        if (st->c_wet == 0.0 && st->c_level == 1.0) {
            *out_l = (raw_l == raw_l && fabsf(raw_l) <= RV_LIMIT) ? raw_l : rv_limit(rv_finite_sample(dry_l));
            *out_r = (raw_r == raw_r && fabsf(raw_r) <= RV_LIMIT) ? raw_r : rv_limit(rv_finite_sample(dry_r));
            return;
        }
        {
            double duck = duck_fm + (duck_to - duck_fm) * frac;
            if (st->looked) rv_hear(&st->face, st->c_level * st->c_wet * duck * wet_l, st->c_level * st->c_wet * duck * wet_r);
            double gl = st->c_level * (st->c_dry * dry_l + st->c_wet * duck * wet_l);
            double gr = st->c_level * (st->c_dry * dry_r + st->c_wet * duck * wet_r);
            *out_l = rv_limit(rv_finite_sample(gl));
            *out_r = rv_limit(rv_finite_sample(gr));
        }
    }
}

static void rv_scope(rv_state *st, const float *l, const float *r, int frames, float *view)
{
    float peak = 0.0f;
    int i, start = 0;
    for (i = 0; i + 4 <= frames; i += 4) {
        st->scope_x[st->scope_at] = 0.125f * (l[i] + l[i + 1] + l[i + 2] + l[i + 3] +
                                              r[i] + r[i + 1] + r[i + 2] + r[i + 3]);
        st->scope_at = (st->scope_at + 1) % RV_SCOPE_KEPT;
    }
#define RV_SCOPE_X(n) st->scope_x[(st->scope_at + (n)) % RV_SCOPE_KEPT]
    for (i = 1; i < RV_SCOPE_KEPT - 126 && !start; ++i)
        if (RV_SCOPE_X(i - 1) < 0.0f && RV_SCOPE_X(i) >= 0.0f) start = i;
    for (i = 0; i < 64; ++i) {
        float v = 4.0f * RV_SCOPE_X(start + 2 * i);
        view[i] = 0.5f + 0.5f * v / (1.0f + fabsf(v));
    }
    for (i = 0; i < RV_SCOPE_KEPT; ++i)
        if (fabsf(st->scope_x[i]) > peak) peak = fabsf(st->scope_x[i]);
    view[64] = peak > 0.25f ? 1.0f : 4.0f * peak;
    for (i = 65; i < AGM_VIEW; ++i) view[i] = 0.0f;
#undef RV_SCOPE_X
}

static void rv_render(void *me, const agm_io *io)
{
    rv_state *st = (rv_state *)me;
    const float *in_l, *in_r;
    float *out_l, *out_r;
    int done = 0, frames;
    double send_fm, send_to, duck_fm, duck_to;

    if (!st || !io) return;
    frames = io->frames;
    st->looked = io->view != 0;
    in_l = io->in[0];
    in_r = io->in[1];
    out_l = io->out[0];
    out_r = io->out[1];
    if (!st->started) {
        for (int k = 0; k < RV_ROWS; ++k) st->rows_s[k] = st->rows[k];
        rv_recompute(st);
        rv_pre_snap(st);
        st->started = 1;
    }

    while (done < frames) {
        int n = frames - done;
        if (n > AGM_STEP) n = AGM_STEP;
        {
            double w = 1.0 - exp(-(double)n / (0.020 * st->rate));
            for (int k = 0; k < RV_ROWS; ++k)
                st->rows_s[k] = (float)(st->rows_s[k] + w * ((double)st->rows[k] - (double)st->rows_s[k]));
            st->from[0] = st->c_wet; st->from[1] = st->c_dry; st->from[2] = st->c_level;
            rv_recompute(st);
            st->to[0] = st->c_wet; st->to[1] = st->c_dry; st->to[2] = st->c_level;
        }
        if (st->pre_fade >= 1.0) {   /* the last move is done: the next may begin */
            int to = rv_pre_frames(st);
            st->pre_from = st->pre_to;
            if (to != st->pre_to) { st->pre_to = to; st->pre_fade = 0.0; }
        }
        send_fm = st->c_send_prev;
        send_to = 1.0 - st->c_freeze;
        st->c_send_prev = send_to;
        duck_fm = st->c_duck_prev;
        duck_to = 1.0;
        if (st->c_duck_amt > 0.0) {
            double en = st->env * 4.0;          /* full dip once peaks pass 0.25 */
            if (en > 1.0) en = 1.0;
            if (en > 0.0) duck_to = pow(10.0, -0.75 * st->c_duck_amt * en);   /* 15 dB at the top */
        }
        st->c_duck_prev = duck_to;
        for (int i = 0; i < 8; ++i) {
            double ph = st->lfo_phase[i] + rv_lfo_rate[i] * RV_TWO_PI * (double)n / st->rate;
            ph -= RV_TWO_PI * floor(ph / RV_TWO_PI);
            st->lfo_phase[i] = ph;
            st->lfo_a[i] = st->lfo_b[i];
            st->lfo_b[i] = rv_lfo_depth[i] * st->c_motion * sin(ph);
        }
        for (int sy = 0; sy < n; ++sy) {
            int i = done + sy;
            double frac = (double)(sy + 1) / (double)n;
            double ofs[8];
            for (int j = 0; j < 8; ++j)
                ofs[j] = st->lfo_a[j] + (st->lfo_b[j] - st->lfo_a[j]) * frac;
            rv_process_sample(st, in_l[i], in_r[i], ofs, frac,
                              send_fm, send_to, duck_fm, duck_to,
                              &out_l[i], &out_r[i]);
        }
        done += n;
    }

    if (io->light) for (int i = 0; i < AGM_SQUARES; ++i) io->light[i] = 0.0f;
    if (io->view) { rv_scope(st, out_l, out_r, frames, io->view); rv_look(st, io); }
}

AGM_EXPORT(atelier_eff_room_reverb) = {
    sizeof(agm_module), AGM_ABI, "atelier.eff.room-reverb",
    rv_size, rv_open, 0, rv_say, rv_render, 0, 0, 0
};

#include "drawn.h"
AGM_FACE(atelier_eff_room_reverb) = { sizeof(agm_face), sizeof(pr_seen), pr_draw };
