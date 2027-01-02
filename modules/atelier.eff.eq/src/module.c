/* EQ effect module for the Atelier module kit (agm.h, ABI 1).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 * Five-band stereo peaking equalizer. Its laws and constants follow EqualizerState and Biquad.h
 * from EffectRack.cpp / Biquad.h in TROPIC, part of Solstice (MIT, Copyright (c) 2026 Ahmed
 * Sabbour), with our fixes, re-expressed with real row units (Hz, dB, Q). No externals; all
 * state lives in the copy. */
#include <math.h>
#include <string.h>
#include "agm.h"

#define EQ_BANDS 5
#define EQ_ROWS 15
#define EQ_CURVE 64
#define EQ_LIMIT 15.999f
#define EQ_PI 3.14159265358979323846

typedef struct {
    double b0, b1, b2, a1, a2;
} eq_biquad;

typedef struct {
    double z1, z2;
} eq_hist;

#define EQ_PIPES 32
typedef struct { float k[EQ_PIPES], low[EQ_PIPES], band[EQ_PIPES], low2[EQ_PIPES], band2[EQ_PIPES], lit[EQ_PIPES]; int made; } eq_face;      /* what the picture keeps: face.h */

typedef struct {
    double sr;
    int started;
    int dirty;
    float rows[EQ_ROWS];
    double rows_s[EQ_ROWS];
    eq_biquad active[EQ_BANDS], goal[EQ_BANDS];
    eq_hist hist[2][EQ_BANDS];
    float curve[EQ_CURVE];
    double curve_cw[EQ_CURVE], curve_sw[EQ_CURVE];
    eq_face face;
} eq_state;

/* Real-unit defaults and ranges: band frequency Hz (20 * 750^(n/6)), gain dB, Q. */
static const float eq_defaults[EQ_ROWS] = {
    60.284668f, 0.0f, 2.08f,
    181.712059f, 0.0f, 2.08f,
    547.722558f, 0.0f, 2.08f,
    1650.963624f, 0.0f, 2.08f,
    4976.389692f, 0.0f, 2.08f
};
static const float eq_min[EQ_ROWS] = {
    20.0f, -24.0f, 0.1f, 20.0f, -24.0f, 0.1f, 20.0f, -24.0f, 0.1f,
    20.0f, -24.0f, 0.1f, 20.0f, -24.0f, 0.1f
};
static const float eq_max[EQ_ROWS] = {
    15000.0f, 24.0f, 10.0f, 15000.0f, 24.0f, 10.0f, 15000.0f, 24.0f, 10.0f,
    15000.0f, 24.0f, 10.0f, 15000.0f, 24.0f, 10.0f
};

static float eq_clamp(float v, float lo, float hi, float fallback)
{
    if (!(v == v)) return fallback;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static double eq_clean(double v)
{
    double a = fabs(v);
    if (a >= 1.0e-30 && a <= 1.7976931348623157e308) return v;
    return 0.0;
}

static double eq_finite_value(double v)
{
    if (!(fabs(v) <= 1.7976931348623157e308)) return 0.0;
    return v;
}

static float eq_finite_sample(double v)
{
    double lim = 3.4028234e38;
    v = eq_finite_value(v);
    if (v > lim) return 3.4028234e38f;
    if (v < -lim) return -3.4028234e38f;
    return (float)v;
}

static float eq_limit(float v)
{
    if (!(v == v)) return 0.0f;
    if (v > EQ_LIMIT) return EQ_LIMIT;
    if (v < -EQ_LIMIT) return -EQ_LIMIT;
    return v;
}

static double eq_frequency_angle(double hz, double sr)
{
    double f = fmin(fmax(hz, 20.0), 15000.0);
    return 2.0 * EQ_PI * fmin(f / sr, 0.45);
}

static eq_biquad eq_peaking(double w, double q, double gain_db)
{
    eq_biquad f;
    double bounded_q = fmax(0.1, q);
    double cosine = cos(w);
    double sine = sin(w);
    double gain = gain_db == 0.0 ? 1.0 : pow(10.0, gain_db / 40.0);
    double alpha = sine / (2.0 * bounded_q);
    double b0 = 1.0 + alpha * gain;
    double b1 = -2.0 * cosine;
    double b2 = 1.0 - alpha * gain;
    double a0 = 1.0 + alpha / gain;
    double a1 = -2.0 * cosine;
    double a2 = 1.0 - alpha / gain;
    double scale = 1.0 / a0;
    f.b0 = b0 * scale;
    f.b1 = b1 * scale;
    f.b2 = b2 * scale;
    f.a1 = a1 * scale;
    f.a2 = a2 * scale;
    return f;
}

static double eq_biquad_run(const eq_biquad *f, double input, eq_hist *h)
{
    double output = f->b0 * input + h->z1;
    h->z1 = eq_clean(f->b1 * input - f->a1 * output + h->z2);
    h->z2 = eq_clean(f->b2 * input - f->a2 * output);
    return output;
}

static void eq_make_curve(eq_state *st)
{
    int i, b;
    for (i = 0; i < EQ_CURVE; ++i) {
        double cw = st->curve_cw[i], sw = st->curve_sw[i];
        double c2 = cw * cw - sw * sw;
        double s2 = 2.0 * sw * cw;
        double nre = 1.0, nim = 0.0, dre = 1.0, dim = 0.0;
        double mag, db;
        for (b = 0; b < EQ_BANDS; ++b) {
            const eq_biquad *f = &st->goal[b];
            double nr = f->b0 + f->b1 * cw + f->b2 * c2;
            double ni = -(f->b1 * sw + f->b2 * s2);
            double dr = 1.0 + f->a1 * cw + f->a2 * c2;
            double di = -(f->a1 * sw + f->a2 * s2);
            double tr = nre * nr - nim * ni;
            double ti = nre * ni + nim * nr;
            nre = tr; nim = ti;
            tr = dre * dr - dim * di;
            ti = dre * di + dim * dr;
            dre = tr; dim = ti;
        }
        mag = hypot(dre, dim) > 0.0 ? hypot(nre, nim) / hypot(dre, dim) : 1.0;
        db = 20.0 * log10(fmax(mag, 1e-12));
        if (db < -24.0) db = -24.0;
        if (db > 24.0) db = 24.0;
        st->curve[i] = (float)(0.5 + db / 48.0);
    }
}

static void eq_recompute(eq_state *st)
{
    int b;
    for (b = 0; b < EQ_BANDS; ++b) {
        int base = 3 * b;
        double hz = (double)eq_clamp((float)st->rows_s[base], 20.0f, 15000.0f,
                                    eq_defaults[base]);
        double q = (double)eq_clamp((float)st->rows_s[base + 2], 0.1f, 10.0f, 2.08f);
        double db = (double)eq_clamp((float)st->rows_s[base + 1], -24.0f, 24.0f, 0.0f);
        st->goal[b] = eq_peaking(eq_frequency_angle(hz, st->sr), q, db);
    }
    eq_make_curve(st);
}

static void eq_settle_bands(eq_state *st)
{
    memcpy(st->active, st->goal, sizeof(st->active));
}

static int eq_bands_differ(const eq_biquad *a, const eq_biquad *b)
{
    for (int i = 0; i < EQ_BANDS; ++i)
        if (a[i].b0 != b[i].b0 || a[i].b1 != b[i].b1 || a[i].b2 != b[i].b2 ||
            a[i].a1 != b[i].a1 || a[i].a2 != b[i].a2) return 1;
    return 0;
}

static size_t eq_size(float rate, const agm_files *files)
{
    (void)rate;
    (void)files;
    return sizeof(eq_state);
}

static int eq_open(void *me, float rate, const agm_files *files)
{
    eq_state *st = (eq_state *)me;
    int i;
    (void)files;
    if (!st) return 0;
    memset(st, 0, sizeof(*st));
    if (!(rate == rate) || rate < 8000.0f || rate > 192000.0f) rate = 48000.0f;
    st->sr = (double)rate;
    for (i = 0; i < EQ_CURVE; ++i) {
        double f = 20.0 * pow(15000.0 / 20.0, (double)i / (double)(EQ_CURVE - 1));
        double w = 2.0 * EQ_PI * fmin(f / st->sr, 0.45);
        st->curve_cw[i] = cos(w);
        st->curve_sw[i] = sin(w);
    }
    for (i = 0; i < EQ_ROWS; ++i) {
        st->rows[i] = eq_defaults[i];
        st->rows_s[i] = (double)eq_defaults[i];
    }
    eq_recompute(st);
    eq_settle_bands(st);
    return 1;
}

static void eq_say(void *me, const agm_event *e)
{
    eq_state *st = (eq_state *)me;
    if (!st || !e) return;
    switch (e->what) {
    case AGM_KNOB:
        if (e->index >= 0 && e->index < EQ_ROWS) {
            st->rows[e->index] = eq_clamp(e->v, eq_min[e->index], eq_max[e->index],
                                          eq_defaults[e->index]);
            if (!st->started) st->rows_s[e->index] = (double)st->rows[e->index];
            st->dirty = 1;
        }
        break;
    case AGM_QUIET:
        for (int i = 0; i < EQ_ROWS; ++i) st->rows_s[i] = (double)st->rows[i];
        eq_recompute(st);
        eq_settle_bands(st);
        memset(st->hist, 0, sizeof(st->hist));
        st->dirty = 0;
        break;
    default:
        break;
    }
}

static float eq_process_sample(eq_state *st, const eq_biquad *coeff, float raw, int ch)
{
    double out = eq_finite_value((double)raw);
    float y;
    for (int b = 0; b < EQ_BANDS; ++b)
        out = eq_biquad_run(&coeff[b], out, &st->hist[ch][b]);
    y = eq_limit(eq_finite_sample(out));
    if (raw == 0.0f && y == 0.0f) return raw;   /* keep the sign of zero on the flat path */
    return y;
}

#include "face.h"

static void eq_render(void *me, const agm_io *io)
{
    eq_state *st = (eq_state *)me;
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
        for (int k = 0; k < EQ_ROWS; ++k) st->rows_s[k] = (double)st->rows[k];
        eq_recompute(st);
        eq_settle_bands(st);
        st->dirty = 0;
        st->started = 1;
    }

    while (done < frames) {
        int n = frames - done;
        if (n > AGM_STEP) n = AGM_STEP;
        if (st->dirty) {
            double w = 1.0 - exp(-(double)n / (0.020 * st->sr));
            int changed = 0;
            for (int k = 0; k < EQ_ROWS; ++k) {
                double target = (double)st->rows[k];
                double old = st->rows_s[k];
                double value = old + w * (target - old);
                if (fabs(target - value) <= 1e-7 * fmax(1.0, fabs(target))) value = target;
                if (value != old) {
                    st->rows_s[k] = value;
                    changed = 1;
                }
            }
            if (changed) eq_recompute(st);
            else st->dirty = 0;
        }
        if (eq_bands_differ(st->active, st->goal)) {
            eq_biquad use[EQ_BANDS];
            for (int sy = 0; sy < n; ++sy) {
                double t = (double)(sy + 1) / (double)n;
                int i = done + sy;
                for (int b = 0; b < EQ_BANDS; ++b) {
                    const eq_biquad *a = &st->active[b], *g = &st->goal[b];
                    use[b].b0 = a->b0 + t * (g->b0 - a->b0);
                    use[b].b1 = a->b1 + t * (g->b1 - a->b1);
                    use[b].b2 = a->b2 + t * (g->b2 - a->b2);
                    use[b].a1 = a->a1 + t * (g->a1 - a->a1);
                    use[b].a2 = a->a2 + t * (g->a2 - a->a2);
                }
                out_l[i] = eq_process_sample(st, use, in_l[i], 0);
                out_r[i] = eq_process_sample(st, use, in_r[i], 1);
            }
            eq_settle_bands(st);
        } else {
            for (int sy = 0; sy < n; ++sy) {
                int i = done + sy;
                out_l[i] = eq_process_sample(st, st->active, in_l[i], 0);
                out_r[i] = eq_process_sample(st, st->active, in_r[i], 1);
            }
        }
        done += n;
    }

    if (io->light) for (int i = 0; i < AGM_SQUARES; ++i) io->light[i] = 0.0f;
    if (io->view) {
        for (int i = 0; i < EQ_CURVE; ++i) io->view[i] = st->curve[i];
        for (int i = EQ_CURVE; i < AGM_VIEW; ++i) io->view[i] = 0.0f;
        eq_look(st, io);
    }
}

AGM_EXPORT(atelier_eff_eq) = {
    sizeof(agm_module), AGM_ABI, "atelier.eff.eq",
    eq_size, eq_open, 0, eq_say, eq_render, 0, 0, 0
};

#include "drawn.h"
AGM_FACE(atelier_eff_eq) = { sizeof(agm_face), sizeof(go_seen), go_draw };
