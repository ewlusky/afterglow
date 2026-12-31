#include "prism.h"

#include <math.h>
#include <string.h>

#define PR_PI 3.14159265358979323846f
#define PR_TWO_PI 6.28318530717958647692f
#define PR_VOICES PRISM_MAX_VOICES
#define PR_MODES PRISM_PARTIALS
#define PR_STEP 32
#define PR_FORMANTS 4

typedef struct { float now, step; } pr_ramp;    /* a value that walks evenly through 32 frames */

typedef struct {
    int active, held, fresh, id, key;
    int doomed;                 /* AGM_QUIET came: it goes when the fade is over */
    float base_freq, strike, amp;
    float bend_cur, bend_target, press_cur, press_target, slide_cur, slide_target;
    float env, release_coeff, vib_phase, sweep;
    float re[PR_MODES], im[PR_MODES], mc[PR_MODES], ms[PR_MODES];   /* the partials, each a turning arrow */
    float hl[PR_MODES], hr[PR_MODES], dl[PR_MODES], dr[PR_MODES];   /* how loud each is left and right, and its step */
    float fall[PR_MODES];                                           /* how much of each is left when they die away */
    float dl_ph[PR_MODES], dr_ph[PR_MODES], d_inc[PR_MODES];        /* the slow drift of each, left and right apart */
    float air_lo[PR_FORMANTS], air_bp[PR_FORMANTS], air_f[PR_FORMANTS], air_g[PR_FORMANTS];
    float last_l, last_r;
    pr_ramp gain, air;
    uint32_t rng;
} prism_voice;

struct prism_state {
    float rate;
    float rows[PRISM_ROWS], rows_s[PRISM_ROWS];     /* as told, and as they are */
    int started;
    float number[PR_MODES], odd[PR_MODES], ratio[PR_MODES], pan_l[PR_MODES], pan_r[PR_MODES], fall_by[PR_MODES];
    float attack_coeff, release_time, glide_coeff, ease_coeff, tail_coeff, dc_coeff, drive, push, sustain;
    float hush, hush_step;      /* the fade of AGM_QUIET */
    float tail_l, tail_r;       /* what a voice left behind that had to go at once */
    unsigned note_counter;
    float dc_l_x, dc_l_y, dc_r_x, dc_r_y;
    prism_voice voices[PR_VOICES];
};

/* The mouth's four resonances in Hz for oo, oh, ah, eh and ee. The Formant row walks this way. */
static const float prism_vowels[5][PR_FORMANTS] = {
    { 310, 780, 2250, 3200 }, { 460, 880, 2600, 3300 }, { 740, 1180, 2550, 3500 }, { 530, 1840, 2550, 3600 }, { 290, 2300, 3050, 3900 }
};
static const float prism_wide[PR_FORMANTS] = { 90, 120, 180, 260 };
static const float prism_loud[PR_FORMANTS] = { 1.0f, 0.8f, 0.6f, 0.4f };
static const float prism_defaults[PRISM_ROWS] = { 0.5f, 0.78f, 0.74f, 0.16f, 0.45f, 0.22f, 0.55f, 0.12f, 0.65f, 0.0f, 0.18f, 0.7f, 0.45f, 0.55f, 0.1f };

static float pr_clamp(float v, float lo, float hi)
{
    if (!(v == v)) return lo;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static float pr_finite(float v)
{
    return v > -1.0e9f && v < 1.0e9f ? v : 0.0f;
}

/* One turn of a sine, x from 0 to 1 */
static float pr_sine(float x)
{
    float y;
    x -= 0.5f;
    y = x * (8.0f - 16.0f * fabsf(x));
    return -y * (0.775f + 0.225f * fabsf(y));
}

static void pr_ramp_to(pr_ramp *r, float to, int fresh)
{
    if (fresh) r->now = to;
    r->step = (to - r->now) * (1.0f / PR_STEP);
}

static float pr_random(uint32_t *rng)
{
    *rng = *rng * 1664525u + 1013904223u;
    return (float)(*rng >> 8) * (1.0f / 8388608.0f) - 1.0f;
}

static size_t prism_size(float rate)
{
    (void)rate;
    return sizeof(struct prism_state);
}

static void prism_recompute(struct prism_state *st)
{
    const float sr = st->rate, *r = st->rows_s;
    const float power = 1.0f + 0.36f * r[PRISM_ROW_STRETCH] * r[PRISM_ROW_STRETCH], left = 1.0f - r[PRISM_ROW_DECAY];
    int m;

    st->attack_coeff = 1.0f - expf(-1.0f / ((0.002f + 0.80f * r[PRISM_ROW_ATTACK] * r[PRISM_ROW_ATTACK]) * sr));
    st->release_time = 0.04f + 3.0f * r[PRISM_ROW_RELEASE] * r[PRISM_ROW_RELEASE];
    st->glide_coeff = 1.0f - expf(-(float)PR_STEP / ((0.002f + 0.35f * r[PRISM_ROW_GLIDE] * r[PRISM_ROW_GLIDE]) * sr));
    st->push = 1.0f + 9.0f * r[PRISM_ROW_DRIVE] * r[PRISM_ROW_DRIVE];
    st->drive = r[PRISM_ROW_DRIVE] < 0.25f ? 4.0f * r[PRISM_ROW_DRIVE] : 1.0f;
    st->sustain = r[PRISM_ROW_DECAY] < 0.5f ? 1.0f - 2.0f * r[PRISM_ROW_DECAY] : 0.0f;
    for (m = 0; m < PR_MODES; ++m) {
        const float n = (float)(m + 1);
        const float angle = (r[PRISM_ROW_SPREAD] * (m == 0 ? 0.0f : (m & 1) ? 0.7f : -0.7f) + 1.0f) * (PR_PI * 0.25f);
        st->number[m] = log2f(n);
        st->ratio[m] = exp2f(power * st->number[m]);
        st->odd[m] = (m & 1) ? 1.0f - 0.97f * r[PRISM_ROW_ODD] : 1.0f;
        st->pan_l[m] = cosf(angle) * 1.4142f;
        st->pan_r[m] = sinf(angle) * 1.4142f;
        st->fall_by[m] = expf(-(float)PR_STEP * (1.0f + 0.22f * (float)m) / ((0.25f + 7.0f * left * left * left) * sr));
    }
}

static void pr_snap(struct prism_state *st)
{
    memcpy(st->rows_s, st->rows, sizeof st->rows_s);
    prism_recompute(st);
}

static void prism_set_rows(void *mem, const float *values)
{
    struct prism_state *st = (struct prism_state *)mem;
    int i;
    if (!st || !values) return;
    for (i = 0; i < PRISM_ROWS; ++i) st->rows[i] = pr_clamp(values[i], 0.0f, 1.0f);
    pr_snap(st);
}

static void prism_open(void *mem, float rate)
{
    struct prism_state *st = (struct prism_state *)mem;
    int i;
    if (!st) return;
    memset(st, 0, sizeof(*st));
    if (!(rate == rate) || rate < 8000.0f || rate > 192000.0f) rate = 48000.0f;
    st->rate = rate;
    st->note_counter = 1u;
    st->ease_coeff = 1.0f - expf(-(float)PR_STEP / (0.015f * rate));
    st->tail_coeff = expf(-1.0f / (0.002f * rate));
    st->dc_coeff = expf(-PR_TWO_PI * 12.0f / rate);
    for (i = 0; i < PR_VOICES; ++i) {
        st->voices[i].id = -1;
        st->voices[i].key = 60;
    }
    prism_set_rows(st, prism_defaults);
}

static void prism_knob(void *mem, int index, float value)
{
    struct prism_state *st = (struct prism_state *)mem;
    if (!st || index < 0 || index >= PRISM_ROWS) return;
    st->rows[index] = pr_clamp(value, 0.0f, 1.0f);
}

static prism_voice *pr_find_voice(struct prism_state *st, int id)
{
    int i;
    for (i = 0; i < PR_VOICES; ++i)
        if (st->voices[i].active && st->voices[i].id == id) return &st->voices[i];
    return 0;
}

static void prism_note_on(void *mem, int id, int key, float strike)
{
    struct prism_state *st = (struct prism_state *)mem;
    prism_voice *v = 0;
    int i;

    if (!st) return;
    if (key < 0) key = 0;
    if (key > 127) key = 127;
    strike = pr_clamp(strike, 0.0f, 1.0f);

    v = pr_find_voice(st, id);
    for (i = 0; i < PR_VOICES && !v; ++i)
        if (!st->voices[i].active) v = &st->voices[i];
    if (!v) {
        /* All 24 sound: the quietest goes, a note still held last. */
        float best = 4.0f;
        for (i = 0; i < PR_VOICES; ++i) {
            float e = st->voices[i].env + (st->voices[i].held ? 2.0f : 0.0f);
            if (e < best) {
                best = e;
                v = &st->voices[i];
            }
        }
        if (!v) v = &st->voices[0];
    }
    if (v->active) {
        st->tail_l += v->last_l;
        st->tail_r += v->last_r;
    }
    memset(v, 0, sizeof(*v));
    v->active = 1;
    v->held = 1;
    v->fresh = 1;
    v->id = id;
    v->key = key;
    v->base_freq = pr_clamp(440.0f * exp2f(((float)key - 69.0f) / 12.0f), 8.0f, 0.45f * st->rate);
    v->strike = strike;
    v->amp = exp2f(3.0f * (strike - 0.8f));
    v->release_coeff = 1.0f - expf(-1.0f / (st->release_time * st->rate));
    v->rng = 0x9e3779b9u ^ ((unsigned)id * 2654435761u) ^ ((unsigned)key * 40503u) ^ (++st->note_counter * 2246822519u);
    v->vib_phase = 0.5f + 0.5f * pr_random(&v->rng);
    for (i = 0; i < PR_MODES; ++i) {
        const float turn = PR_TWO_PI * (0.5f + 0.5f * pr_random(&v->rng));
        v->re[i] = cosf(turn);
        v->im[i] = sinf(turn);
        v->fall[i] = 1.0f;
        v->dl_ph[i] = 0.5f + 0.5f * pr_random(&v->rng);
        v->dr_ph[i] = 0.5f + 0.5f * pr_random(&v->rng);
        v->d_inc[i] = (0.22f + 0.16f * pr_random(&v->rng)) * (float)PR_STEP / st->rate;
    }
}

static void prism_note_off(void *mem, int id, float lift)
{
    struct prism_state *st = (struct prism_state *)mem;
    prism_voice *v = st ? pr_find_voice(st, id) : 0;
    float t;
    if (!v) return;
    v->held = 0;
    t = st->release_time * (1.25f - 0.75f * pr_clamp(lift, 0.0f, 1.0f));
    if (t < 0.005f) t = 0.005f;
    v->release_coeff = 1.0f - expf(-1.0f / (t * st->rate));
}

static void prism_bend(void *mem, int id, float semitones)
{
    prism_voice *v = mem ? pr_find_voice((struct prism_state *)mem, id) : 0;
    if (v && semitones == semitones) v->bend_target = pr_clamp(semitones, -240.0f, 240.0f);
}

static void prism_press(void *mem, int id, float press)
{
    prism_voice *v = mem ? pr_find_voice((struct prism_state *)mem, id) : 0;
    if (v) v->press_target = pr_clamp(press, 0.0f, 1.0f);
}

static void prism_slide(void *mem, int id, float slide)
{
    prism_voice *v = mem ? pr_find_voice((struct prism_state *)mem, id) : 0;
    if (v) v->slide_target = pr_clamp(slide, -1.0f, 1.0f);
}

static void prism_quiet(void *mem)
{
    struct prism_state *st = (struct prism_state *)mem;
    int i;
    if (!st) return;
    for (i = 0; i < PR_VOICES; ++i) {
        st->voices[i].id = -1;
        st->voices[i].doomed = 1;
        if (!st->started) st->voices[i].active = 0;
    }
    if (st->started && st->hush_step == 0.0f) {
        st->hush = 1.0f;
        st->hush_step = 1.0f / (0.006f * st->rate);
    }
    pr_snap(st);
}

/* Once per 32 frames: where this voice's partials, level and breath are going. */
static void pr_control(struct prism_state *st, prism_voice *v)
{
    const float *r = st->rows_s, sr = st->rate, shimmer = r[PRISM_ROW_SHIMMER];
    const float top = 0.45f * sr < 16000.0f ? 0.45f * sr : 16000.0f;
    const int fresh = v->fresh;
    float freq, slope, floor_, mouth, form[PR_FORMANTS], part, a, sum = 0.0f, g[PR_MODES], drift;
    int m, k, at;

    v->bend_cur += fresh ? v->bend_target : st->glide_coeff * (v->bend_target - v->bend_cur);
    v->press_cur += st->glide_coeff * (v->press_target - v->press_cur);
    v->slide_cur += fresh ? v->slide_target : st->glide_coeff * (v->slide_target - v->slide_cur);

    a = 0.35f * r[PRISM_ROW_VIBRATO] * pr_sine(v->vib_phase) * v->env;
    v->vib_phase += (4.5f + 1.5f * r[PRISM_ROW_VIBRATO]) * (float)PR_STEP / sr;
    if (v->vib_phase >= 1.0f) v->vib_phase -= 1.0f;
    freq = pr_clamp(v->base_freq * exp2f((v->bend_cur + a) * (1.0f / 12.0f)), 8.0f, 0.45f * sr);

    /* The mouth: slide opens it, press a little too */
    mouth = 4.0f * pr_clamp(r[PRISM_ROW_FORMANT] + 0.38f * v->slide_cur + 0.12f * v->press_cur, 0.0f, 1.0f);
    at = mouth >= 3.0f ? 3 : (int)mouth;
    part = mouth - (float)at;
    for (k = 0; k < PR_FORMANTS; ++k) form[k] = prism_vowels[at][k] + part * (prism_vowels[at + 1][k] - prism_vowels[at][k]);
    floor_ = exp2f(-4.5f * r[PRISM_ROW_FOCUS]);

    /* Soft is few partials, hard is many; they come in after the lowest */
    slope = -2.6f + 2.2f * r[PRISM_ROW_TILT] + 1.7f * (v->strike - 0.8f) + 0.6f * v->press_cur + 0.45f * v->slide_cur - 0.7f * (1.0f - v->env);
    if (slope > 0.3f) slope = 0.3f;

    v->sweep += (0.10f + 0.35f * shimmer) * (float)PR_STEP / sr;
    if (v->sweep >= 1.0f) v->sweep -= 1.0f;
    drift = 0.12f + 0.55f * shimmer;
    for (m = 0; m < PR_MODES; ++m) {
        const float f = freq * st->ratio[m];
        float w = 0.0f, ang, keep;
        if (f < top) {
            float res = 0.0f;
            for (k = 0; k < PR_FORMANTS; ++k) {
                const float d = (f - form[k]) / (prism_wide[k] + 0.10f * form[k] + 0.12f * freq);
                res += prism_loud[k] / (1.0f + d * d);
            }
            w = exp2f(slope * st->number[m]) * st->odd[m] * (floor_ + (1.0f - floor_) * res);
            if (f > 0.8f * top) w *= (top - f) / (0.2f * top);
        }
        g[m] = w;
        sum += w * w;
        ang = PR_TWO_PI * (f < top ? f : 0.0f) / sr;
        v->mc[m] = cosf(ang);
        v->ms[m] = sinf(ang);
        keep = 1.5f - 0.5f * (v->re[m] * v->re[m] + v->im[m] * v->im[m]);   /* rounding must not make a long note louder or softer */
        v->re[m] *= keep;
        v->im[m] *= keep;
    }
    a = 1.0f / sqrtf(sum + 1.0e-7f);
    for (m = 0; m < PR_MODES; ++m) {
        /* each partial drifts for itself; shimmer brings them forward one after another */
        float wave = v->sweep - (float)m * 0.137f, l, r2;
        wave -= floorf(wave);
        wave = 1.0f + 0.9f * shimmer * pr_sine(wave);
        v->dl_ph[m] += v->d_inc[m];
        v->dr_ph[m] += 0.83f * v->d_inc[m];
        if (v->dl_ph[m] >= 1.0f) v->dl_ph[m] -= 1.0f;
        if (v->dr_ph[m] >= 1.0f) v->dr_ph[m] -= 1.0f;
        if (m == 0) wave = 1.0f;
        v->fall[m] *= st->fall_by[m];
        l = a * g[m] * (st->sustain + (1.0f - st->sustain) * v->fall[m]) * wave;
        r2 = l * st->pan_r[m] * (1.0f + drift * pr_sine(v->dr_ph[m]));
        l *= st->pan_l[m] * (1.0f + drift * pr_sine(v->dl_ph[m]));
        if (fresh) {
            v->hl[m] = l;
            v->hr[m] = r2;
        }
        v->dl[m] = (l - v->hl[m]) * (1.0f / PR_STEP);
        v->dr[m] = (r2 - v->hr[m]) * (1.0f / PR_STEP);
    }
    for (k = 0; k < PR_FORMANTS; ++k) {
        v->air_f[k] = 2.0f * sinf(PR_PI * form[k] / sr);
        v->air_g[k] = prism_loud[k] * (k > 0 ? (0.6f + r[PRISM_ROW_TILT]) * exp2f((float)k * (1.3f * (v->strike - 0.8f) + 0.5f * v->press_cur)) : 1.0f);   /* harder breath hisses more */
    }
    a = v->amp * exp2f(0.75f * v->press_cur) * 0.125f * (1.0f + 0.9f * r[PRISM_ROW_DECAY]) * (0.25f + 0.75f * r[PRISM_ROW_LEVEL]) * powf(261.6f / pr_clamp(freq, 60.0f, 3000.0f), 0.25f);
    pr_ramp_to(&v->gain, a, fresh);
    pr_ramp_to(&v->air, 1.9f * exp2f(1.2f * (v->strike - 0.8f)) * r[PRISM_ROW_AIR] * r[PRISM_ROW_AIR] * (st->sustain + (1.0f - st->sustain) * v->fall[0]), fresh);
    v->fresh = 0;
}

static void pr_voice(struct prism_state *st, prism_voice *v, float *mix_l, float *mix_r)
{
    const float push = st->push, drive = st->drive, back = 1.0f / sqrtf(1.0f + 0.45f * (push * push - 1.0f));
    int s, m, k;
    for (s = 0; s < PR_STEP; ++s) {
        float l4[4] = { 0 }, r4[4] = { 0 }, l, r, u, air = 0.0f, g;
        if (v->held) v->env += st->attack_coeff * (1.0f - v->env);
        else {
            v->env -= v->release_coeff * v->env;
            if (v->env < 0.00003f) {
                v->active = 0;
                v->id = -1;
                return;
            }
        }
        v->gain.now += v->gain.step;
        v->air.now += v->air.step;
        for (m = 0; m < PR_MODES; m += 4) for (k = 0; k < 4; ++k) {
            const int i = m + k;
            const float re = v->re[i], im = v->im[i], a = re * v->mc[i] - im * v->ms[i];
            v->im[i] = re * v->ms[i] + im * v->mc[i];
            v->re[i] = a;
            v->hl[i] += v->dl[i];
            v->hr[i] += v->dr[i];
            l4[k] += a * v->hl[i];
            r4[k] += a * v->hr[i];
        }
        l = l4[0] + l4[1] + l4[2] + l4[3];
        r = r4[0] + r4[1] + r4[2] + r4[3];
        /* the breath goes through the same mouth */
        u = pr_random(&v->rng) * v->air.now;
        for (k = 0; k < PR_FORMANTS; ++k) {
            v->air_lo[k] += v->air_f[k] * v->air_bp[k];
            v->air_bp[k] += v->air_f[k] * (u - v->air_lo[k] - 0.28f * v->air_bp[k]);
            air += v->air_bp[k] * v->air_g[k];
        }
        l += air;
        r += air;
        if (drive > 0.001f) {
            /* a warm, slightly lopsided bend of the whole voice */
            const float a = push * l + 0.25f, b = push * r + 0.25f;
            l += drive * (1.35f * back * (a / sqrtf(1.0f + a * a) - 0.24254f) - l);
            r += drive * (1.35f * back * (b / sqrtf(1.0f + b * b) - 0.24254f) - r);
        }
        g = v->env * v->gain.now;
        v->last_l = l * g;
        v->last_r = r * g;
        mix_l[s] += v->last_l;
        mix_r[s] += v->last_r;
    }
}

static void prism_render(void *mem, float *out_l, float *out_r, int frames)
{
    struct prism_state *st = (struct prism_state *)mem;
    int done, s, vi, i;
    if (!st || !out_l || !out_r) return;
    if (!st->started) {
        st->started = 1;
        pr_snap(st);
    }
    for (done = 0; done + PR_STEP <= frames; done += PR_STEP) {
        float mix_l[PR_STEP] = { 0 }, mix_r[PR_STEP] = { 0 };
        int moved = 0;
        for (i = 0; i < PRISM_ROWS; ++i) if (st->rows_s[i] != st->rows[i]) {
            const float gap = st->rows[i] - st->rows_s[i];
            if (fabsf(gap) < 1.0e-5f) st->rows_s[i] = st->rows[i];
            else st->rows_s[i] += st->ease_coeff * gap;
            moved = 1;
        }
        if (moved) prism_recompute(st);
        for (vi = 0; vi < PR_VOICES; ++vi) {
            prism_voice *v = &st->voices[vi];
            if (!v->active) continue;
            pr_control(st, v);
            pr_voice(st, v, mix_l, mix_r);
        }
        for (s = 0; s < PR_STEP; ++s) {
            const float xl = pr_finite(mix_l[s] + st->tail_l), xr = pr_finite(mix_r[s] + st->tail_r);
            float yl = xl - st->dc_l_x + st->dc_coeff * st->dc_l_y, yr = xr - st->dc_r_x + st->dc_coeff * st->dc_r_y;
            st->tail_l *= st->tail_coeff;
            st->tail_r *= st->tail_coeff;
            st->dc_l_x = xl;
            st->dc_l_y = yl;
            st->dc_r_x = xr;
            st->dc_r_y = yr;
            if (st->hush_step > 0.0f) {
                yl *= st->hush;
                yr *= st->hush;
                st->hush -= st->hush_step;
                if (st->hush < 0.0f) st->hush = 0.0f;
            }
            out_l[done + s] = yl / sqrtf(1.0f + yl * yl);
            out_r[done + s] = yr / sqrtf(1.0f + yr * yr);
        }
        if (st->hush_step > 0.0f && st->hush == 0.0f) {
            st->hush_step = 0.0f;
            st->dc_l_x = st->dc_l_y = st->dc_r_x = st->dc_r_y = st->tail_l = st->tail_r = 0.0f;
            for (vi = 0; vi < PR_VOICES; ++vi) if (st->voices[vi].doomed) st->voices[vi].active = 0;
        }
    }
}
