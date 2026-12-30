/* Compressor effect module for the Atelier module kit (agm.h, ABI 1).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 * Clean-room stereo-linked compressor with make-up gain, measured soft clip and dry/wet mix.
 * No externals; all state lives in the copy. */
#include <math.h>
#include <string.h>
#include "agm.h"

#define CP_ROWS 6
#define CP_LIMIT 15.999f
#define CP_SCENE_KEPT 256
#define CP_CEILING 0.9999843

enum { CP_ATTACK = 0, CP_RELEASE = 1, CP_THRESHOLD = 2, CP_RATIO = 3, CP_MAKEUP = 4, CP_MIX = 5 };

typedef struct {
    double rate;
    int started;
    float rows[CP_ROWS];
    float rows_s[CP_ROWS];
    double attack_coeff;
    double release_coeff;
    double threshold;
    double ratio_exp;
    double gain;
    double mix;
    double env;
    float scope_x[CP_SCENE_KEPT];
    int scope_at;
} cp_state;

static const float cp_defaults[CP_ROWS] = { 0.9f, 680.0f, -12.0f, 3.33617f, 0.0f, 1.0f };
static const float cp_min[CP_ROWS] = { 0.1f, 10.0f, -60.0f, 2.0f, -40.0f, 0.0f };
static const float cp_max[CP_ROWS] = { 100.0f, 2000.0f, 0.0f, 51.0f, 24.0f, 1.0f };

static float cp_clamp(float v, float lo, float hi)
{
    if (!(v == v)) return lo;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static double cp_finite_in(float v)
{
    if (!(v == v)) return 0.0;
    if (v > 3.4028234e38f) return 0.0;
    if (v < -3.4028234e38f) return 0.0;
    return (double)v;
}

static float cp_finite_sample(double v)
{
    if (!(v == v)) return 0.0f;
    if (v > 3.4028234e38) return 3.4028234e38f;
    if (v < -3.4028234e38) return -3.4028234e38f;
    return (float)v;
}

static float cp_limit(float v)
{
    if (!(v == v)) return 0.0f;
    if (v > CP_LIMIT) return CP_LIMIT;
    if (v < -CP_LIMIT) return -CP_LIMIT;
    return v;
}

static void cp_reset_env(cp_state *st)
{
    st->env = st->threshold > 0.25 ? st->threshold : 0.25;
}

static void cp_recompute(cp_state *st)
{
    double sr = st->rate;
    double attack_s = (double)st->rows_s[CP_ATTACK] / 1000.0;
    double release_s = (double)st->rows_s[CP_RELEASE] / 1000.0;
    double ratio = (double)st->rows_s[CP_RATIO];
    if (attack_s < 0.00001) attack_s = 0.00001;
    if (release_s < 0.00001) release_s = 0.00001;
    st->attack_coeff = (double)(float)exp2(-1.0 / (sr * attack_s));
    st->release_coeff = (double)(float)exp2(-1.0 / (sr * release_s));
    st->threshold = pow(10.0, (double)st->rows_s[CP_THRESHOLD] / 20.0);
    if (ratio < 2.0) ratio = 2.0;
    if (ratio > 51.0) ratio = 51.0;
    st->ratio_exp = 1.0 - 1.0 / ratio;
    st->gain = pow(10.0, (double)st->rows_s[CP_MAKEUP] / 20.0);
    st->mix = (double)st->rows_s[CP_MIX];
}

static size_t cp_size(float rate, const agm_files *files)
{
    (void)rate; (void)files;
    return sizeof(cp_state);
}

static int cp_open(void *me, float rate, const agm_files *files)
{
    cp_state *st = (cp_state *)me;
    int i;
    (void)files;
    if (!st) return 0;
    memset(st, 0, sizeof(*st));
    if (!(rate == rate) || rate < 8000.0f || rate > 192000.0f) rate = 48000.0f;
    st->rate = (double)rate;
    for (i = 0; i < CP_ROWS; ++i) {
        st->rows[i] = cp_defaults[i];
        st->rows_s[i] = cp_defaults[i];
    }
    cp_recompute(st);
    cp_reset_env(st);
    return 1;
}

static void cp_say(void *me, const agm_event *e)
{
    cp_state *st = (cp_state *)me;
    if (!st || !e) return;
    switch (e->what) {
    case AGM_KNOB:
        if (e->index >= 0 && e->index < CP_ROWS) {
            st->rows[e->index] = cp_clamp(e->v, cp_min[e->index], cp_max[e->index]);
            if (!st->started) st->rows_s[e->index] = st->rows[e->index];
        }
        break;
    case AGM_QUIET:
        for (int i = 0; i < CP_ROWS; ++i) st->rows_s[i] = st->rows[i];
        cp_recompute(st);
        cp_reset_env(st);
        break;
    default:
        break;
    }
}

static void cp_scope(cp_state *st, const float *l, const float *r, int frames, float *view)
{
    float peak = 0.0f;
    int i, start = 0;
    for (i = 0; i + 4 <= frames; i += 4) {
        st->scope_x[st->scope_at] = 0.125f * (l[i] + l[i + 1] + l[i + 2] + l[i + 3] +
                                              r[i] + r[i + 1] + r[i + 2] + r[i + 3]);
        st->scope_at = (st->scope_at + 1) % CP_SCENE_KEPT;
    }
#define CP_SCOPE_X(n) st->scope_x[(st->scope_at + (n)) % CP_SCENE_KEPT]
    for (i = 1; i < CP_SCENE_KEPT - 126 && !start; ++i)
        if (CP_SCOPE_X(i - 1) < 0.0f && CP_SCOPE_X(i) >= 0.0f) start = i;
    for (i = 0; i < 64; ++i) {
        float v = 4.0f * CP_SCOPE_X(start + 2 * i);
        view[i] = 0.5f + 0.5f * v / (1.0f + fabsf(v));
    }
    for (i = 0; i < CP_SCENE_KEPT; ++i)
        if (fabsf(st->scope_x[i]) > peak) peak = fabsf(st->scope_x[i]);
    view[64] = peak > 0.25f ? 1.0f : 4.0f * peak;
    for (i = 65; i < AGM_VIEW; ++i) view[i] = 0.0f;
#undef CP_SCOPE_X
}

static void cp_render(void *me, const agm_io *io)
{
    cp_state *st = (cp_state *)me;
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
        for (int k = 0; k < CP_ROWS; ++k) st->rows_s[k] = st->rows[k];
        cp_recompute(st);
        cp_reset_env(st);
        st->started = 1;
    }

    while (done < frames) {
        int n = frames - done;
        int s;
        if (n > AGM_STEP) n = AGM_STEP;
        {
            double w = 1.0 - exp(-(double)n / (0.020 * st->rate));
            for (int k = 0; k < CP_ROWS; ++k)
                st->rows_s[k] = (float)(st->rows_s[k] + w * ((double)st->rows[k] - (double)st->rows_s[k]));
            cp_recompute(st);
        }
        for (s = 0; s < n; ++s) {
            int i = done + s;
            double l = cp_finite_in(in_l[i]);
            double r = cp_finite_in(in_r[i]);
            double level = fabs(l) > fabs(r) ? fabs(l) : fabs(r);
            if (level < st->threshold) level = st->threshold;
            double coeff = level > st->env ? st->attack_coeff : st->release_coeff;
            double scale, xl, xr, wl, wr, ol, orr;
            st->env += (level - st->env) * (1.0 - coeff);
            if (!(st->env > 0.0)) st->env = 1.0e-12;
            scale = st->gain * pow(st->threshold / st->env, st->ratio_exp);
            xl = l * scale / (2.0 * CP_CEILING);
            if (xl > 1.0) xl = 1.0; else if (xl < -1.0) xl = -1.0;
            xr = r * scale / (2.0 * CP_CEILING);
            if (xr > 1.0) xr = 1.0; else if (xr < -1.0) xr = -1.0;
            wl = 2.0 * CP_CEILING * xl * (1.0 - xl * xl * (1.0 - 0.5 * fabs(xl)));
            wr = 2.0 * CP_CEILING * xr * (1.0 - xr * xr * (1.0 - 0.5 * fabs(xr)));
            if (st->mix == 0.0) {
                out_l[i] = (in_l[i] == in_l[i] && fabsf(in_l[i]) <= CP_LIMIT) ? in_l[i] : cp_limit(cp_finite_sample(l));
                out_r[i] = (in_r[i] == in_r[i] && fabsf(in_r[i]) <= CP_LIMIT) ? in_r[i] : cp_limit(cp_finite_sample(r));
            } else {
                ol = l + st->mix * (wl - l);
                orr = r + st->mix * (wr - r);
                out_l[i] = cp_limit(cp_finite_sample(ol));
                out_r[i] = cp_limit(cp_finite_sample(orr));
            }
        }
        done += n;
    }

    if (io->light) for (int i = 0; i < AGM_SQUARES; ++i) io->light[i] = 0.0f;
    if (io->view) {
        double gr = pow(st->threshold / st->env, st->ratio_exp);
        cp_scope(st, out_l, out_r, frames, io->view);
        if (gr < 0.0) gr = 0.0; else if (gr > 1.0) gr = 1.0;
        io->view[65] = (float)(1.0 - gr); /* 0 = no reduction, 1 = full reduction */
    }
}

AGM_EXPORT(atelier_eff_compressor) = {
    sizeof(agm_module), AGM_ABI, "atelier.eff.compressor",
    cp_size, cp_open, 0, cp_say, cp_render, 0, 0, 0
};
