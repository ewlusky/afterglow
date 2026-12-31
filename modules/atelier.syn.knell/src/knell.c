#include "knell.h"

#include <math.h>
#include <string.h>

#define KL_PI 3.14159265358979323846f
#define KL_TWO_PI 6.28318530717958647692f
#define KL_VOICES KNELL_MAX_VOICES
#define KL_MODES KNELL_MODES
#define KL_LAMPS 12
#define KL_STEP 32

typedef struct { float now, step; } kl_ramp;    /* a value that walks evenly through 32 frames */

typedef struct {
    int active, held, fresh, id, key;
    int doomed;                 /* AGM_QUIET came: it goes when the fade is over */
    float base_freq, strike, amp, point;        /* point: where on the body this hit lands */
    float bend_cur, bend_target, press_cur, press_target, slide_cur, slide_target;
    float env, release_coeff;
    float burst, knock_a, knock_z[2];           /* the mallet's own noise */
    float vib_phase, ph, bow_z[2];              /* the bow's stick and slip */
    float re[KL_MODES], im[KL_MODES];           /* the ringing modes, each a turning arrow */
    float mc[KL_MODES], ms[KL_MODES], dec[KL_MODES], inj[KL_MODES];
    float hl[KL_MODES], hr[KL_MODES], dl[KL_MODES], dr[KL_MODES];   /* how loud each is heard left and right, and its step */
    float beat_ph[KL_MODES], beat_inc[KL_MODES];
    float hit[KL_MODES], tone_was;              /* how the strike woke them, and the Tone the loudness was made for */
    float norm, last_l, last_r;
    kl_ramp gain, bow, hiss, bow_a;
    uint32_t rng;
} knell_voice;

struct knell_state {
    float rate;
    float rows[KNELL_ROWS], rows_s[KNELL_ROWS];     /* as told, and as they are */
    int started;

    float ratio[KL_MODES], weight[KL_MODES], pan_l[KL_MODES], pan_r[KL_MODES];
    float attack_coeff, release_time, glide_coeff, ease_coeff, tail_coeff, dc_coeff;
    float tau, lossy, drive;

    float hush, hush_step;      /* the fade of AGM_QUIET */
    float tail_l, tail_r;       /* what a voice left behind that had to go at once */
    unsigned note_counter;
    float dc_l_x, dc_l_y, dc_r_x, dc_r_y;
    knell_voice voices[KL_VOICES];
};

/* The modes of five bodies, as parts of the lowest: a tuned bar of wood, a tongue of steel, a plate of stone or bronze, a glass or
 * a bowl, a bell. The material row walks from one to the next. */
static const float knell_ratios[5][KL_MODES] = {
    { 1, 3.98f, 6.2f, 9.4f, 10.9f, 14.1f, 17.2f, 20.5f, 24.1f, 28.3f, 33.0f, 38.0f, 43.7f, 50.0f, 56.0f, 63.0f },
    { 1, 2.756f, 5.404f, 6.4f, 8.933f, 11.2f, 13.34f, 16.1f, 18.64f, 21.7f, 24.81f, 28.2f, 31.87f, 35.7f, 39.8f, 48.6f },
    { 1, 1.73f, 2.34f, 2.92f, 3.48f, 4.6f, 5.31f, 6.02f, 7.1f, 8.34f, 9.6f, 11.0f, 12.7f, 14.6f, 16.9f, 19.6f },
    { 1, 2.32f, 4.25f, 4.9f, 6.63f, 8.0f, 9.38f, 11.1f, 12.9f, 14.9f, 17.0f, 19.3f, 21.8f, 24.4f, 27.1f, 30.0f },
    { 1, 0.5f, 1.2f, 1.5f, 2.0f, 2.5f, 2.67f, 3.01f, 4.17f, 5.43f, 6.79f, 8.21f, 9.7f, 11.2f, 13.1f, 15.3f }
};
static const float knell_parts[5][KL_MODES] = {
    { 1, 0.8f, 0.25f, 0.55f, 0.25f, 0.3f, 0.3f, 0.2f, 0.2f, 0.2f, 0.15f, 0.15f, 0.15f, 0.1f, 0.1f, 0.1f },
    { 1, 0.7f, 0.6f, 0.3f, 0.6f, 0.3f, 0.5f, 0.3f, 0.45f, 0.3f, 0.4f, 0.3f, 0.35f, 0.3f, 0.3f, 0.3f },
    { 1, 0.55f, 0.6f, 0.5f, 0.6f, 0.55f, 0.6f, 0.5f, 0.6f, 0.55f, 0.6f, 0.6f, 0.6f, 0.6f, 0.6f, 0.6f },
    { 1, 0.6f, 0.6f, 0.2f, 0.6f, 0.2f, 0.55f, 0.2f, 0.5f, 0.3f, 0.45f, 0.3f, 0.4f, 0.3f, 0.4f, 0.3f },
    { 1, 0.35f, 0.7f, 0.4f, 0.9f, 0.3f, 0.45f, 0.55f, 0.6f, 0.6f, 0.55f, 0.5f, 0.5f, 0.45f, 0.45f, 0.4f }
};
static const float knell_defaults[KNELL_ROWS] = { 0.0f, 0.5f, 0.55f, 0.0f, 0.22f, 0.0f, 0.25f, 0.05f, 0.3f, 0.05f, 0.1f, 0.72f, 0.55f, 0.05f };

static float kl_clamp(float v, float lo, float hi)
{
    if (!(v == v)) return lo;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static float kl_finite(float v)
{
    return v > -1.0e9f && v < 1.0e9f ? v : 0.0f;
}

/* One turn of a sine, x from 0 to 1 */
static float kl_sine(float x)
{
    float y;
    x -= 0.5f;
    y = x * (8.0f - 16.0f * fabsf(x));
    return -y * (0.775f + 0.225f * fabsf(y));
}

static void kl_ramp_to(kl_ramp *r, float to, int fresh)
{
    if (fresh) r->now = to;
    r->step = (to - r->now) * (1.0f / KL_STEP);
}

static float kl_random(uint32_t *rng)
{
    *rng = *rng * 1664525u + 1013904223u;
    return (float)(*rng >> 8) * (1.0f / 8388608.0f) - 1.0f;
}

static size_t knell_size(float rate)
{
    (void)rate;
    return sizeof(struct knell_state);
}

static void knell_recompute(struct knell_state *st)
{
    const float sr = st->rate, *r = st->rows_s;
    const float at = 4.0f * r[KNELL_ROW_MATERIAL], damp = 1.0f - r[KNELL_ROW_DAMP];
    const int a = at >= 3.0f ? 3 : (int)at;
    const float part = at - (float)a;
    int m;

    st->attack_coeff = 1.0f - expf(-1.0f / ((0.0003f + 0.35f * r[KNELL_ROW_ATTACK] * r[KNELL_ROW_ATTACK]) * sr));
    st->release_time = 0.03f + 2.5f * r[KNELL_ROW_RELEASE] * r[KNELL_ROW_RELEASE];
    st->glide_coeff = 1.0f - expf(-(float)KL_STEP / ((0.002f + 0.35f * r[KNELL_ROW_GLIDE] * r[KNELL_ROW_GLIDE]) * sr));
    st->tau = 0.03f + 6.0f * damp * damp * damp;
    st->lossy = 0.05f + 0.42f * (1.0f - r[KNELL_ROW_MATERIAL]) * (1.0f - r[KNELL_ROW_MATERIAL]);
    st->drive = r[KNELL_ROW_DRIVE];
    for (m = 0; m < KL_MODES; ++m) {
        const float angle = (r[KNELL_ROW_SPREAD] * (m == 0 ? 0.0f : (m & 1) ? 0.7f : -0.7f) + 1.0f) * (KL_PI * 0.25f);
        st->ratio[m] = knell_ratios[a][m] * powf(knell_ratios[a + 1][m] / knell_ratios[a][m], part);
        st->weight[m] = knell_parts[a][m] + part * (knell_parts[a + 1][m] - knell_parts[a][m]);
        st->pan_l[m] = cosf(angle) * 1.4142f;
        st->pan_r[m] = sinf(angle) * 1.4142f;
    }
}

static void kl_snap(struct knell_state *st)
{
    memcpy(st->rows_s, st->rows, sizeof st->rows_s);
    knell_recompute(st);
}

static void knell_set_rows(void *mem, const float *values)
{
    struct knell_state *st = (struct knell_state *)mem;
    int i;
    if (!st || !values) return;
    for (i = 0; i < KNELL_ROWS; ++i) st->rows[i] = kl_clamp(values[i], 0.0f, 1.0f);
    kl_snap(st);
}

static void knell_open(void *mem, float rate)
{
    struct knell_state *st = (struct knell_state *)mem;
    int i;
    if (!st) return;
    memset(st, 0, sizeof(*st));
    if (!(rate == rate) || rate < 8000.0f || rate > 192000.0f) rate = 48000.0f;
    st->rate = rate;
    st->note_counter = 1u;
    st->ease_coeff = 1.0f - expf(-(float)KL_STEP / (0.015f * rate));
    st->tail_coeff = expf(-1.0f / (0.002f * rate));
    st->dc_coeff = expf(-KL_TWO_PI * 12.0f / rate);
    for (i = 0; i < KL_VOICES; ++i) {
        st->voices[i].id = -1;
        st->voices[i].key = 60;
    }
    knell_set_rows(st, knell_defaults);
}

static void knell_knob(void *mem, int index, float value)
{
    struct knell_state *st = (struct knell_state *)mem;
    if (!st || index < 0 || index >= KNELL_ROWS) return;
    st->rows[index] = kl_clamp(value, 0.0f, 1.0f);
}

static knell_voice *kl_find_voice(struct knell_state *st, int id)
{
    int i;
    for (i = 0; i < KL_VOICES; ++i)
        if (st->voices[i].active && st->voices[i].id == id) return &st->voices[i];
    return 0;
}

static void knell_note_on(void *mem, int id, int key, float strike)
{
    struct knell_state *st = (struct knell_state *)mem;
    knell_voice *v = 0;
    int i;

    if (!st) return;
    if (key < 0) key = 0;
    if (key > 127) key = 127;
    strike = kl_clamp(strike, 0.0f, 1.0f);

    v = kl_find_voice(st, id);
    for (i = 0; i < KL_VOICES && !v; ++i)
        if (!st->voices[i].active) v = &st->voices[i];
    if (!v) {
        /* All 24 sound: the quietest goes, a note still held last. */
        float best = 4.0f;
        for (i = 0; i < KL_VOICES; ++i) {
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
    v->base_freq = kl_clamp(440.0f * exp2f(((float)key - 69.0f) / 12.0f), 8.0f, 0.45f * st->rate);
    v->strike = strike;
    v->amp = exp2f(3.0f * (strike - 0.8f));
    v->burst = 1.0f;
    v->release_coeff = 1.0f - expf(-1.0f / (st->release_time * st->rate));
    v->rng = 0x9e3779b9u ^ ((unsigned)id * 2654435761u) ^ ((unsigned)key * 40503u) ^ (++st->note_counter * 2246822519u);
    v->point = 0.27f + 0.035f * kl_random(&v->rng);
    v->vib_phase = 0.5f + 0.5f * kl_random(&v->rng);
}

static void knell_note_off(void *mem, int id, float lift)
{
    struct knell_state *st = (struct knell_state *)mem;
    knell_voice *v = st ? kl_find_voice(st, id) : 0;
    float t;
    if (!v) return;
    v->held = 0;
    t = st->release_time * (1.25f - 0.75f * kl_clamp(lift, 0.0f, 1.0f));
    if (t < 0.005f) t = 0.005f;
    v->release_coeff = 1.0f - expf(-1.0f / (t * st->rate));
}

static void knell_bend(void *mem, int id, float semitones)
{
    knell_voice *v = mem ? kl_find_voice((struct knell_state *)mem, id) : 0;
    if (v && semitones == semitones) v->bend_target = kl_clamp(semitones, -240.0f, 240.0f);
}

static void knell_press(void *mem, int id, float press)
{
    knell_voice *v = mem ? kl_find_voice((struct knell_state *)mem, id) : 0;
    if (v) v->press_target = kl_clamp(press, 0.0f, 1.0f);
}

static void knell_slide(void *mem, int id, float slide)
{
    knell_voice *v = mem ? kl_find_voice((struct knell_state *)mem, id) : 0;
    if (v) v->slide_target = kl_clamp(slide, -1.0f, 1.0f);
}

static void knell_quiet(void *mem)
{
    struct knell_state *st = (struct knell_state *)mem;
    int i;
    if (!st) return;
    for (i = 0; i < KL_VOICES; ++i) {
        st->voices[i].id = -1;
        st->voices[i].doomed = 1;
        if (!st->started) st->voices[i].active = 0;
    }
    if (st->started && st->hush_step == 0.0f) {
        st->hush = 1.0f;
        st->hush_step = 1.0f / (0.006f * st->rate);
    }
    kl_snap(st);
}

/* Once per 32 frames: where this voice's modes, level and bow are going. The first time, the mallet hits. */
static void kl_control(struct knell_state *st, knell_voice *v)
{
    const float *r = st->rows_s, sr = st->rate, tone = r[KNELL_ROW_TONE], bow = r[KNELL_ROW_BOW], beat = r[KNELL_ROW_BEAT];
    const int fresh = v->fresh;
    float freq, lean, tau, level, a, energy = 0.0f;
    int m;

    v->bend_cur += fresh ? v->bend_target : st->glide_coeff * (v->bend_target - v->bend_cur);
    v->press_cur += st->glide_coeff * (v->press_target - v->press_cur);
    v->slide_cur += fresh ? v->slide_target : st->glide_coeff * (v->slide_target - v->slide_cur);

    a = 0.30f * r[KNELL_ROW_VIBRATO] * kl_sine(v->vib_phase);
    v->vib_phase += (4.8f + 1.2f * r[KNELL_ROW_VIBRATO]) * (float)KL_STEP / sr;
    if (v->vib_phase >= 1.0f) v->vib_phase -= 1.0f;
    freq = kl_clamp(v->base_freq * exp2f((v->bend_cur + a) * (1.0f / 12.0f)), 8.0f, 0.45f * sr);

    tau = st->tau * powf(261.6f / kl_clamp(freq, 50.0f, 4000.0f), 0.35f);
    /* The slope over the modes, in powers of their ratio: slide leans it either way, press lifts it */
    lean = 1.6f * tone - 0.85f + 0.85f * v->slide_cur + 0.45f * v->press_cur;
    if (fresh) {
        /* A harder hit is a shorter one, and wakes higher modes */
        const float reach = 500.0f * exp2f(4.6f * r[KNELL_ROW_MALLET] + 5.0f * (v->strike - 0.8f)) * powf(freq * (1.0f / 261.6f), 0.35f);
        for (m = 0; m < KL_MODES; ++m) {
            const float f = freq * st->ratio[m] / reach;
            const float where = m == 0 ? 1.0f : 0.35f + 0.65f * fabsf(kl_sine(fmodf(0.5f * v->point * (float)(m + 2), 1.0f)));
            a = where / (1.0f + f * f);
            v->re[m] = 0.0f;
            v->im[m] = v->hit[m] = a;
            v->beat_ph[m] = 0.5f + 0.5f * kl_random(&v->rng);
            v->beat_inc[m] = (0.35f + 0.6f * (float)m / KL_MODES + 0.25f * kl_random(&v->rng)) * (float)KL_STEP / sr;
            a *= st->weight[m] * powf(st->ratio[m], 1.6f * tone - 0.85f);
            energy += a * a;
        }
        v->norm = 1.0f / sqrtf(energy + 0.02f);
        v->tone_was = tone;
        v->knock_a = 1.0f - expf(-KL_TWO_PI * kl_clamp(1.5f * reach, 200.0f, 0.3f * sr) / sr);
    }
    if (tone != v->tone_was) {          /* Tone turned while it rings: as loud as if it had been struck so */
        for (m = 0; m < KL_MODES; ++m) {
            a = v->hit[m] * st->weight[m] * powf(st->ratio[m], 1.6f * tone - 0.85f);
            energy += a * a;
        }
        v->norm = 1.0f / sqrtf(energy + 0.02f);
        v->tone_was = tone;
    }
    for (m = 0; m < KL_MODES; ++m) {
        const float ratio = st->ratio[m], f = freq * ratio;
        float g = 0.0f, d;
        if (f < 0.45f * sr) {
            const float ang = KL_TWO_PI * f / sr;
            v->mc[m] = cosf(ang);
            v->ms[m] = sinf(ang);
            d = tau / (1.0f + st->lossy * (powf(ratio, 0.9f) - 1.0f));
            if (m == 1 && ratio < 1.0f) d = tau * 1.4f;
            v->dec[m] = expf(-1.0f / ((d < 0.004f ? 0.004f : d) * sr));
            g = st->weight[m] * powf(ratio, lean) * v->norm;
            if (g > 4.0f) g = 4.0f;
            v->inj[m] = sqrtf(1.0f - v->dec[m]) / (0.4f + 0.6f * ratio);
            v->beat_ph[m] += v->beat_inc[m];
            if (v->beat_ph[m] >= 1.0f) v->beat_ph[m] -= 1.0f;
            g *= 1.0f + 0.75f * beat * (kl_sine(v->beat_ph[m]) - 0.4f);
        } else {
            v->mc[m] = 1.0f;
            v->ms[m] = v->inj[m] = 0.0f;
            v->dec[m] = 0.9f;
        }
        if (fresh) {
            v->hl[m] = g * st->pan_l[m];
            v->hr[m] = g * st->pan_r[m];
        }
        v->dl[m] = (g * st->pan_l[m] - v->hl[m]) * (1.0f / KL_STEP);
        v->dr[m] = (g * st->pan_r[m] - v->hr[m]) * (1.0f / KL_STEP);
    }
    level = v->amp * exp2f(0.8f * v->press_cur) * 0.165f * (0.25f + 0.75f * r[KNELL_ROW_LEVEL]) * powf(261.6f / kl_clamp(freq, 60.0f, 3000.0f), 0.22f)
        * powf(1.0f + 0.12f / tau, 0.45f);
    kl_ramp_to(&v->gain, level, fresh);
    kl_ramp_to(&v->bow, 1.5f * bow * (0.45f + 0.75f * v->press_cur), fresh);
    kl_ramp_to(&v->hiss, 0.55f * bow * (0.4f + r[KNELL_ROW_NOISE]) + 0.30f * v->press_cur, fresh);
    a = kl_clamp(freq * exp2f(3.2f * tone + 1.6f * (v->strike - 0.6f) + 1.3f * v->slide_cur + 1.2f * v->press_cur), 60.0f, 0.4f * sr);
    kl_ramp_to(&v->bow_a, 1.0f - expf(-KL_TWO_PI * a / sr), fresh);
    /* the mallet's noise is over in 6 to 20 ms */
    v->burst *= expf(-(float)KL_STEP / ((0.006f + 0.014f * (1.0f - r[KNELL_ROW_MALLET])) * sr));
    v->fresh = 0;
}

static void kl_voice(struct knell_state *st, knell_voice *v, float *mix_l, float *mix_r)
{
    const float knock = 1.9f * st->rows_s[KNELL_ROW_NOISE], drive = st->drive, inc = kl_clamp(v->base_freq * exp2f(v->bend_cur * (1.0f / 12.0f)) / st->rate, 0.0f, 0.45f);
    float burst = v->burst;
    int s, m;
    for (s = 0; s < KL_STEP; ++s) {
        float u, x, l = 0.0f, r = 0.0f, g, saw;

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
        v->bow.now += v->bow.step;
        v->hiss.now += v->hiss.step;
        v->bow_a.now += v->bow_a.step;

        /* The bow drags the body along and lets go once a period, with a rough edge */
        u = kl_random(&v->rng);
        saw = 0.0f;
        if (v->bow.now > 0.0001f) {
            v->ph += inc * (1.0f + 0.02f * u);
            if (v->ph >= 1.0f) v->ph -= 1.0f;
            saw = 1.0f - 2.0f * v->ph;
            if (v->ph < inc) { const float t = v->ph / inc; saw += t + t - t * t - 1.0f; }
            else if (v->ph > 1.0f - inc) { const float t = (v->ph - 1.0f) / inc; saw += t * t + t + t + 1.0f; }
            saw = (saw + 0.18f * u) * v->bow.now;
            v->bow_z[0] += v->bow_a.now * (saw - v->bow_z[0]);
            v->bow_z[1] += v->bow_a.now * (v->bow_z[0] - v->bow_z[1]);
        } else v->bow_z[0] = v->bow_z[1] = 0.0f;

        x = u * v->hiss.now * v->env;
        for (m = 0; m < KL_MODES; ++m) {
            const float re = v->re[m], im = v->im[m], dec = v->dec[m];
            const float a = dec * (re * v->mc[m] - im * v->ms[m]) + x * v->inj[m];
            v->im[m] = dec * (re * v->ms[m] + im * v->mc[m]);
            v->re[m] = a;
            v->hl[m] += v->dl[m];
            v->hr[m] += v->dr[m];
            l += a * v->hl[m];
            r += a * v->hr[m];
        }
        v->knock_z[0] += v->knock_a * (u * knock * burst - v->knock_z[0]);
        v->knock_z[1] += v->knock_a * (v->knock_z[0] - v->knock_z[1]);
        l += v->knock_z[1] + 0.8f * v->bow_z[1];
        r += v->knock_z[1] + 0.8f * v->bow_z[1];
        if (drive > 0.001f) {
            /* A loose rivet: it buzzes on one side of the swing */
            const float a = 5.0f * l + 0.4f, b = 5.0f * r + 0.4f;
            l += 0.8f * drive * (a / (1.0f + fabsf(a)) - 0.2857f - 0.6f * l);
            r += 0.8f * drive * (b / (1.0f + fabsf(b)) - 0.2857f - 0.6f * r);
        }
        g = v->env * v->gain.now;
        v->last_l = l * g;
        v->last_r = r * g;
        mix_l[s] += v->last_l;
        mix_r[s] += v->last_r;
    }
}

static void knell_render(void *mem, float *out_l, float *out_r, int frames)
{
    struct knell_state *st = (struct knell_state *)mem;
    int done, s, vi, i;
    if (!st || !out_l || !out_r) return;
    if (!st->started) {
        st->started = 1;
        kl_snap(st);
    }
    for (done = 0; done + KL_STEP <= frames; done += KL_STEP) {
        float mix_l[KL_STEP] = { 0 }, mix_r[KL_STEP] = { 0 };
        int moved = 0;
        for (i = 0; i < KNELL_ROWS; ++i) if (st->rows_s[i] != st->rows[i]) {
            const float gap = st->rows[i] - st->rows_s[i];
            if (fabsf(gap) < 1.0e-5f) st->rows_s[i] = st->rows[i];
            else st->rows_s[i] += st->ease_coeff * gap;
            moved = 1;
        }
        if (moved) knell_recompute(st);
        for (vi = 0; vi < KL_VOICES; ++vi) {
            knell_voice *v = &st->voices[vi];
            if (!v->active) continue;
            kl_control(st, v);
            kl_voice(st, v, mix_l, mix_r);
        }
        for (s = 0; s < KL_STEP; ++s) {
            const float xl = kl_finite(mix_l[s] + st->tail_l), xr = kl_finite(mix_r[s] + st->tail_r);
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
            for (vi = 0; vi < KL_VOICES; ++vi) if (st->voices[vi].doomed) st->voices[vi].active = 0;
        }
    }
}

/* For the face: to[0] is how fresh the last strike is, to[1] to to[12] how much rings from low to high. A real plate
 * answers a low tone with a simple figure and a high one with an intricate one, so each mode of each note lights the
 * two figures nearest to its frequency: 65 Hz is the first, and each is 0.62 of an octave above the one before. */
static void knell_show(void *mem, float *to)
{
    const struct knell_state *st = (const struct knell_state *)mem;
    float hit = 0.0f, sum[KL_LAMPS] = { 0 };
    int vi, m;
    for (vi = 0; vi < KL_VOICES; ++vi) {
        const knell_voice *v = &st->voices[vi];
        if (!v->active) continue;
        if (v->burst * v->strike > hit) hit = v->burst * v->strike;
        for (m = 0; m < KL_MODES; ++m) {
            float at = log2f(v->base_freq * st->ratio[m] * (1.0f / 65.4f)) * (1.0f / 0.62f) + v->bend_cur * (1.0f / 7.44f);
            float e = 0.35f * v->env * v->amp * sqrtf(v->re[m] * v->re[m] + v->im[m] * v->im[m]) * (v->hl[m] + v->hr[m]), part;
            int i;
            at = kl_clamp(at, 0.0f, (float)(KL_LAMPS - 1));
            i = (int)at;
            if (i > KL_LAMPS - 2) i = KL_LAMPS - 2;
            part = at - (float)i;
            sum[i] += e * (1.0f - part);
            sum[i + 1] += e * part;
        }
    }
    to[0] = kl_clamp(1.4f * hit, 0.0f, 1.0f);
    for (m = 0; m < KL_LAMPS; ++m) to[1 + m] = kl_clamp(1.5f * powf(sum[m] > 0.0f ? sum[m] : 0.0f, 0.55f), 0.0f, 1.0f);
}
