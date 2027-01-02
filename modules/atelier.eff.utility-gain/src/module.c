/* Utility Gain effect module for the Atelier module kit (agm.h, ABI 1).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 * Clean-room utility gain: smooth gain, normalized pan law, mid/side width, polarity and a 2x2
 * output routing matrix. No externals; all state lives in the copy. */
#include <math.h>
#include <string.h>
#include "agm.h"

#define UG_PI 3.14159265358979323846f
#define UG_HALF_PI 1.5707963267948966f
#define UG_PAN_CENTER (UG_PI * 0.25f)
#define UG_ROWS 6
#define UG_LIMIT 15.999f
#define UG_SCOPE_KEPT 256

enum { UG_GAIN = 0, UG_PAN = 1, UG_WIDTH = 2, UG_PHASEL = 3, UG_PHASER = 4, UG_OUTPUT = 5 };

typedef struct {
    float cur, target, step;
    int remaining;
} ug_ramp;

typedef struct {
    float rate;
    int started;
    float rows[UG_ROWS];
    int ramp_frames;
    float pan_scale;
    ug_ramp gain;
    ug_ramp angle;
    ug_ramp side;
    ug_ramp mat[4];
    ug_ramp sign_l;
    ug_ramp sign_r;
    float scope_x[UG_SCOPE_KEPT];
    int scope_at;
    float face_loud[2], face_lit[2], face_lean, face_level[6];      /* what the picture keeps: face.h */
} ug_state;

static const float ug_defaults[UG_ROWS] = { 0.0f, 0.0f, 0.5f, 0.0f, 0.0f, 0.0f };
static const float ug_min[UG_ROWS] = { -100.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f };
static const float ug_max[UG_ROWS] = { 36.0f, 1.0f, 1.0f, 1.0f, 1.0f, 3.0f };

static float ug_clamp(float v, float lo, float hi)
{
    if (!(v == v)) return lo;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static float ug_gain_of(float db)
{
    if (!(db == db) || db <= -100.0f) return 0.0f;
    return powf(10.0f, db / 20.0f);
}

static float ug_pan_gain(float theta)
{
    float t2 = theta * theta;
    return 1.0f - t2 * (0.510187924f - 0.0425156616f * t2);
}

static void ug_snap(ug_ramp *r, float target)
{
    r->cur = r->target = target;
    r->step = 0.0f;
    r->remaining = 0;
}

static void ug_retarget(ug_ramp *r, float target, int frames)
{
    if (r->target == target) return;
    r->target = target;
    if (frames <= 0) {
        r->cur = target;
        r->step = 0.0f;
        r->remaining = 0;
    } else {
        r->step = (target - r->cur) / (float)frames;
        r->remaining = frames;
    }
}

static void ug_advance(ug_ramp *r)
{
    if (r->remaining == 0) return;
    r->cur += r->step;
    if (--r->remaining == 0) r->cur = r->target;
}

static void ug_matrix_target(int output, float m[4])
{
    switch (output & 3) {
    case 0: m[0] = 1.0f; m[1] = 0.0f; m[2] = 0.0f; m[3] = 1.0f; break;
    case 1: m[0] = 1.0f; m[1] = 0.0f; m[2] = 1.0f; m[3] = 0.0f; break;
    case 2: m[0] = 0.0f; m[1] = 1.0f; m[2] = 0.0f; m[3] = 1.0f; break;
    default: m[0] = 0.0f; m[1] = 1.0f; m[2] = 1.0f; m[3] = 0.0f; break;
    }
}

static void ug_apply_row(ug_state *st, int index, float value)
{
    int frames = st->started ? st->ramp_frames : 0;
    float m[4];
    if (index < 0 || index >= UG_ROWS) return;
    st->rows[index] = ug_clamp(value, ug_min[index], ug_max[index]);
    switch (index) {
    case UG_GAIN:
        ug_retarget(&st->gain, ug_gain_of(st->rows[UG_GAIN]), frames);
        break;
    case UG_PAN:
        ug_retarget(&st->angle, (st->rows[UG_PAN] + 1.0f) * UG_PAN_CENTER, frames);
        break;
    case UG_WIDTH:
        ug_retarget(&st->side, 2.0f * st->rows[UG_WIDTH], frames);
        break;
    case UG_PHASEL:
        ug_retarget(&st->sign_l, st->rows[UG_PHASEL] >= 0.5f ? -1.0f : 1.0f, frames);
        break;
    case UG_PHASER:
        ug_retarget(&st->sign_r, st->rows[UG_PHASER] >= 0.5f ? -1.0f : 1.0f, frames);
        break;
    case UG_OUTPUT:
        ug_matrix_target((int)(st->rows[UG_OUTPUT] + 0.5f), m);
        for (int i = 0; i < 4; ++i) ug_retarget(&st->mat[i], m[i], frames);
        break;
    default: break;
    }
}

static size_t ug_size(float rate, const agm_files *files)
{
    (void)rate; (void)files;
    return sizeof(ug_state);
}

static int ug_open(void *me, float rate, const agm_files *files)
{
    ug_state *st = (ug_state *)me;
    int i;
    float m[4];
    (void)files;
    if (!st) return 0;
    memset(st, 0, sizeof(*st));
    if (!(rate == rate) || rate < 8000.0f || rate > 192000.0f) rate = 48000.0f;
    st->rate = rate;
    st->ramp_frames = (int)floor((double)(float)0.01 * (double)(float)rate);
    if (st->ramp_frames < 1) st->ramp_frames = 1;
    st->pan_scale = 1.0f / ug_pan_gain(UG_PAN_CENTER);
    for (i = 0; i < UG_ROWS; ++i) st->rows[i] = ug_defaults[i];
    ug_snap(&st->gain, ug_gain_of(st->rows[UG_GAIN]));
    ug_snap(&st->angle, (st->rows[UG_PAN] + 1.0f) * UG_PAN_CENTER);
    ug_snap(&st->side, 2.0f * st->rows[UG_WIDTH]);
    ug_snap(&st->sign_l, 1.0f);
    ug_snap(&st->sign_r, 1.0f);
    ug_matrix_target(0, m);
    for (i = 0; i < 4; ++i) ug_snap(&st->mat[i], m[i]);
    return 1;
}

static void ug_say(void *me, const agm_event *e)
{
    ug_state *st = (ug_state *)me;
    if (!st || !e) return;
    switch (e->what) {
    case AGM_KNOB:
        if (e->index >= 0 && e->index < UG_ROWS) ug_apply_row(st, e->index, e->v);
        break;
    case AGM_QUIET:
        ug_snap(&st->gain, st->gain.target);
        ug_snap(&st->angle, st->angle.target);
        ug_snap(&st->side, st->side.target);
        ug_snap(&st->sign_l, st->sign_l.target);
        ug_snap(&st->sign_r, st->sign_r.target);
        for (int i = 0; i < 4; ++i) ug_snap(&st->mat[i], st->mat[i].target);
        break;
    default:
        break;
    }
}

static float ug_finite_sample(double v)
{
    if (!(v == v)) return 0.0f;
    if (v > 3.4028234e38) return 3.4028234e38f;
    if (v < -3.4028234e38) return -3.4028234e38f;
    return (float)v;
}

static float ug_limit(float v)
{
    if (!(v == v)) return 0.0f;
    if (v > UG_LIMIT) return UG_LIMIT;
    if (v < -UG_LIMIT) return -UG_LIMIT;
    return v;
}

static float ug_copy_in(float v)
{
    if (!(v == v)) return 0.0f;
    if (v > 3.4028234e38f) return 3.4028234e38f;
    if (v < -3.4028234e38f) return -3.4028234e38f;
    return v;
}

static void ug_scope(ug_state *st, const float *l, const float *r, int frames, float *view)
{
    float peak = 0.0f;
    int i, start = 0;
    for (i = 0; i + 4 <= frames; i += 4) {
        st->scope_x[st->scope_at] = 0.125f * (l[i] + l[i + 1] + l[i + 2] + l[i + 3] +
                                             r[i] + r[i + 1] + r[i + 2] + r[i + 3]);
        st->scope_at = (st->scope_at + 1) % UG_SCOPE_KEPT;
    }
#define UG_SCOPE_X(n) st->scope_x[(st->scope_at + (n)) % UG_SCOPE_KEPT]
    for (i = 1; i < UG_SCOPE_KEPT - 126 && !start; ++i)
        if (UG_SCOPE_X(i - 1) < 0.0f && UG_SCOPE_X(i) >= 0.0f) start = i;
    for (i = 0; i < 64; ++i) {
        float v = 4.0f * UG_SCOPE_X(start + 2 * i);
        view[i] = 0.5f + 0.5f * v / (1.0f + fabsf(v));
    }
    for (i = 0; i < UG_SCOPE_KEPT; ++i)
        if (fabsf(st->scope_x[i]) > peak) peak = fabsf(st->scope_x[i]);
    view[64] = peak > 0.25f ? 1.0f : 4.0f * peak;
    for (i = 65; i < AGM_VIEW; ++i) view[i] = 0.0f;
#undef UG_SCOPE_X
}

#include "face.h"

static void ug_render(void *me, const agm_io *io)
{
    ug_state *st = (ug_state *)me;
    const float *in_l, *in_r;
    float *out_l, *out_r;
    int i, frames;

    if (!st || !io) return;
    frames = io->frames;
    in_l = io->in[0];
    in_r = io->in[1];
    out_l = io->out[0];
    out_r = io->out[1];
    st->started = 1;

    for (i = 0; i < frames; ++i) {
        double raw_l, raw_r, l, r, a, b, u, v, pl, pr, ol, orr;
        ug_advance(&st->gain);
        ug_advance(&st->angle);
        ug_advance(&st->side);
        ug_advance(&st->sign_l);
        ug_advance(&st->sign_r);
        for (int k = 0; k < 4; ++k) ug_advance(&st->mat[k]);

        if (st->gain.cur == 1.0f && st->angle.cur == UG_PAN_CENTER && st->side.cur == 1.0f &&
            st->sign_l.cur == 1.0f && st->sign_r.cur == 1.0f &&
            st->mat[0].cur == 1.0f && st->mat[1].cur == 0.0f &&
            st->mat[2].cur == 0.0f && st->mat[3].cur == 1.0f) {
            out_l[i] = ug_copy_in(in_l[i]);
            out_r[i] = ug_copy_in(in_r[i]);
            continue;
        }

        raw_l = (double)in_l[i];
        raw_r = (double)in_r[i];
        l = (double)st->gain.cur * raw_l;
        r = (double)st->gain.cur * raw_r;
        a = (1.0 + (double)st->side.cur) * 0.5;
        b = (1.0 - (double)st->side.cur) * 0.5;
        u = a * l + b * r;
        v = b * l + a * r;
        pl = u * (double)(ug_pan_gain(st->angle.cur) * st->pan_scale);
        pr = v * (double)(ug_pan_gain(UG_HALF_PI - st->angle.cur) * st->pan_scale);
        ol = (double)st->sign_l.cur * ((double)st->mat[0].cur * pl + (double)st->mat[1].cur * pr);
        orr = (double)st->sign_r.cur * ((double)st->mat[2].cur * pl + (double)st->mat[3].cur * pr);
        out_l[i] = ug_limit(ug_finite_sample(ol));
        out_r[i] = ug_limit(ug_finite_sample(orr));
    }

    if (io->light) for (i = 0; i < AGM_SQUARES; ++i) io->light[i] = 0.0f;
    if (io->view) { ug_scope(st, out_l, out_r, frames, io->view); ug_look(st, io); }
}

AGM_EXPORT(atelier_eff_utility_gain) = {
    sizeof(agm_module), AGM_ABI, "atelier.eff.utility-gain",
    ug_size, ug_open, 0, ug_say, ug_render, 0, 0, 0
};

#include "drawn.h"
AGM_FACE(atelier_eff_utility_gain) = { sizeof(agm_face), sizeof(bl_seen), bl_draw };
