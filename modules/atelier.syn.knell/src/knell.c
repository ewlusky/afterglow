#include "knell.h"

#include <math.h>
#include <string.h>

#define KL_PI 3.14159265358979323846f
#define KL_TWO_PI 6.28318530717958647692f
#define KL_VOICES KNELL_MAX_VOICES
#define KL_MODES KNELL_MODES
#define KL_SQRT2 1.4142135623730951f

typedef struct {
    int active;
    int held;
    int fresh;
    int id;
    int key;
    unsigned age;
    float base_freq;
    float bend_cur;
    float bend_target;
    float press_cur;
    float press_target;
    float slide_cur;
    float slide_target;
    float env;
    float release_coeff;
    float strike;
    float burst;
    float vib_phase;
    float re[KL_MODES];
    float im[KL_MODES];
    float mc[KL_MODES];
    float ms[KL_MODES];
    float mg[KL_MODES];
    uint32_t rng;
} knell_voice;

struct knell_state {
    float rate;
    float rows[KNELL_ROWS];
    float rows_s[KNELL_ROWS];

    float material;
    float damp;
    float tone;
    float bow_amt;
    float noise_amt;
    float attack_coeff;
    float release_time;
    float vib_depth;
    float vib_inc;
    float spread;
    float drive_amt;
    float glide_coeff;
    float target_gain;
    float out_gain;
    float out_smooth;
    float burst_coeff;
    float mode_decay[KL_MODES];
    float mode_gain[KL_MODES];
    float mode_bow[KL_MODES];
    float pan_l[KL_MODES];
    float pan_r[KL_MODES];

    unsigned note_counter;
    float tempo;
    float dc_l_x, dc_l_y, dc_r_x, dc_r_y;
    knell_voice voices[KL_VOICES];
};

static const float knell_bar_ratios[KL_MODES] = {
    1.0f, 2.756f, 5.404f, 8.933f, 13.344f, 18.638f,
    24.81f, 31.87f, 39.8f, 48.6f, 58.3f, 68.9f
};
static const float knell_bell_ratios[KL_MODES] = {
    1.0f, 2.32f, 3.61f, 5.18f, 6.85f, 8.91f,
    11.10f, 13.6f, 16.4f, 19.7f, 23.3f, 27.2f
};
static const float knell_mode_weights[KL_MODES] = {
    1.0f, 0.71f, 0.53f, 0.41f, 0.33f, 0.27f,
    0.22f, 0.18f, 0.15f, 0.12f, 0.10f, 0.08f
};
static const float knell_defaults[KNELL_ROWS] = {
    0.35f, 0.45f, 0.55f, 0.15f, 0.25f, 0.12f,
    0.35f, 0.15f, 0.45f, 0.25f, 0.15f, 0.72f
};

static float kl_clamp(float v, float lo, float hi)
{
    if (!(v == v)) return lo;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static float kl_finite(float v)
{
    if (!(v == v)) return 0.0f;
    if (v > 3.0e38f) return 3.0e38f;
    if (v < -3.0e38f) return -3.0e38f;
    return v;
}

static size_t knell_size(float rate)
{
    (void)rate;
    return sizeof(struct knell_state);
}

static void knell_recompute(struct knell_state *st, int frames)
{
    const float sr = st->rate;
    float material, damp, tone, bow, noise, attack, release, vib, spread, drive, glide, level;
    float w, tilt, wg, tau_base, tau, d, pan, angle;
    int i, m;

    if (frames > 0) {
        w = 1.0f - expf(-(float)frames / (0.020f * sr));
        for (i = 0; i < KNELL_ROWS; ++i)
            st->rows_s[i] += w * (st->rows[i] - st->rows_s[i]);
    }

    material = kl_clamp(st->rows_s[KNELL_ROW_MATERIAL], 0.0f, 1.0f);
    damp = kl_clamp(st->rows_s[KNELL_ROW_DAMP], 0.0f, 1.0f);
    tone = kl_clamp(st->rows_s[KNELL_ROW_TONE], 0.0f, 1.0f);
    bow = kl_clamp(st->rows_s[KNELL_ROW_BOW], 0.0f, 1.0f);
    noise = kl_clamp(st->rows_s[KNELL_ROW_NOISE], 0.0f, 1.0f);
    attack = kl_clamp(st->rows_s[KNELL_ROW_ATTACK], 0.0f, 1.0f);
    release = kl_clamp(st->rows_s[KNELL_ROW_RELEASE], 0.0f, 1.0f);
    vib = kl_clamp(st->rows_s[KNELL_ROW_VIBRATO], 0.0f, 1.0f);
    spread = kl_clamp(st->rows_s[KNELL_ROW_SPREAD], 0.0f, 1.0f);
    drive = kl_clamp(st->rows_s[KNELL_ROW_DRIVE], 0.0f, 1.0f);
    glide = kl_clamp(st->rows_s[KNELL_ROW_GLIDE], 0.0f, 1.0f);
    level = kl_clamp(st->rows_s[KNELL_ROW_LEVEL], 0.0f, 1.0f);

    st->material = material;
    st->damp = damp;
    st->tone = tone;
    st->bow_amt = 0.80f * bow;
    st->noise_amt = 0.80f * noise;
    st->spread = spread;
    st->drive_amt = drive;

    st->attack_coeff = 1.0f - expf(-1.0f / ((0.0005f + 0.080f * attack * attack) * sr));
    st->release_time = 0.03f + 2.5f * release * release;
    st->vib_depth = 0.30f * vib;
    st->vib_inc = KL_TWO_PI * (4.8f + 1.2f * vib) / sr;
    st->glide_coeff = 1.0f - expf(-1.0f / ((0.002f + 0.35f * glide * glide) * sr));
    st->target_gain = 0.10f * (0.25f + 0.75f * level);
    st->out_smooth = 1.0f - expf(-1.0f / (0.010f * sr));
    st->burst_coeff = expf(-1.0f / (0.015f * sr));

    tilt = 0.20f + 0.80f * tone;
    wg = 1.0f;
    tau_base = 0.05f + 6.0f * (1.0f - damp) * (1.0f - damp);
    for (m = 0; m < KL_MODES; ++m) {
        st->mode_gain[m] = knell_mode_weights[m] * wg;
        wg *= tilt;
        tau = tau_base / (1.0f + (0.45f - 0.20f * material) * (float)m);
        if (tau < 0.01f) tau = 0.01f;
        d = expf(-1.0f / (tau * sr));
        if (d > 0.9999995f) d = 0.9999995f;
        if (d < 0.0001f) d = 0.0001f;
        st->mode_decay[m] = d;
        st->mode_bow[m] = sqrtf(1.0f - d);
        pan = spread * ((m & 1) ? 0.5f : -0.5f);
        angle = (pan + 1.0f) * (KL_PI * 0.25f);
        st->pan_l[m] = cosf(angle) * KL_SQRT2;
        st->pan_r[m] = sinf(angle) * KL_SQRT2;
    }
}

static void knell_set_rows(void *mem, const float *values)
{
    struct knell_state *st = (struct knell_state *)mem;
    int i;
    if (!st || !values) return;
    for (i = 0; i < KNELL_ROWS; ++i) {
        st->rows[i] = kl_clamp(values[i], 0.0f, 1.0f);
        st->rows_s[i] = st->rows[i];
    }
    knell_recompute(st, 0);
    st->out_gain = st->target_gain;
}

static void knell_open(void *mem, float rate)
{
    struct knell_state *st = (struct knell_state *)mem;
    int i;
    if (!st) return;
    memset(st, 0, sizeof(*st));
    if (!(rate == rate) || rate < 8000.0f || rate > 192000.0f) rate = 48000.0f;
    st->rate = rate;
    st->tempo = 120.0f;
    st->note_counter = 1u;
    for (i = 0; i < KNELL_ROWS; ++i) {
        st->rows[i] = knell_defaults[i];
        st->rows_s[i] = knell_defaults[i];
    }
    for (i = 0; i < KL_VOICES; ++i) {
        st->voices[i].id = -1;
        st->voices[i].key = 60;
    }
    knell_recompute(st, 0);
    st->out_gain = st->target_gain;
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
        if (st->voices[i].active && st->voices[i].id == id)
            return &st->voices[i];
    return 0;
}

static void knell_note_on(void *mem, int id, int key, float strike)
{
    struct knell_state *st = (struct knell_state *)mem;
    knell_voice *v = 0;
    int i, idx;
    float base;

    if (!st) return;
    if (key < 0) key = 0;
    if (key > 127) key = 127;
    strike = kl_clamp(strike, 0.0f, 1.0f);

    v = kl_find_voice(st, id);
    if (!v) {
        for (i = 0; i < KL_VOICES; ++i) {
            if (!st->voices[i].active) {
                v = &st->voices[i];
                break;
            }
        }
    }
    if (!v) {
        float best = 4.0f;   /* a note still held goes last: one that began just now has no envelope yet */
        int best_i = 0;
        for (i = 0; i < KL_VOICES; ++i) {
            float e = st->voices[i].env + (st->voices[i].held ? 2.0f : 0.0f);
            if (e < best) {
                best = e;
                best_i = i;
            }
        }
        v = &st->voices[best_i];
    }
    idx = (int)(v - st->voices);
    memset(v, 0, sizeof(*v));
    v->active = 1;
    v->held = 1;
    v->fresh = 1;
    v->id = id;
    v->key = key;
    v->age = ++st->note_counter;
    base = 440.0f * exp2f(((float)key - 69.0f) / 12.0f);
    if (!(base == base) || base < 8.0f) base = 8.0f;
    if (base > 0.45f * st->rate) base = 0.45f * st->rate;
    v->base_freq = base;
    v->strike = strike;
    v->burst = strike * 0.7f;
    v->release_coeff = 1.0f - expf(-1.0f / (st->release_time * st->rate));
    v->vib_phase = (float)idx * 1.7f;
    v->rng = 0x9e3779b9u ^ ((unsigned)id * 2654435761u) ^ ((unsigned)key * 40503u) ^
             (st->note_counter * 2246822519u);
    if (!v->rng) v->rng = 1u;
}

static void knell_note_off(void *mem, int id, float lift)
{
    struct knell_state *st = (struct knell_state *)mem;
    knell_voice *v;
    float t;
    if (!st) return;
    v = kl_find_voice(st, id);
    if (!v) return;
    lift = kl_clamp(lift, 0.0f, 1.0f);
    v->held = 0;
    t = st->release_time * (1.25f - 0.75f * lift);
    if (t < 0.005f) t = 0.005f;
    v->release_coeff = 1.0f - expf(-1.0f / (t * st->rate));
}

static void knell_bend(void *mem, int id, float semitones)
{
    struct knell_state *st = (struct knell_state *)mem;
    knell_voice *v;
    if (!st) return;
    v = kl_find_voice(st, id);
    if (v && semitones == semitones)
        v->bend_target = kl_clamp(semitones, -240.0f, 240.0f);
}

static void knell_press(void *mem, int id, float press)
{
    struct knell_state *st = (struct knell_state *)mem;
    knell_voice *v;
    if (!st) return;
    v = kl_find_voice(st, id);
    if (v) v->press_target = kl_clamp(press, 0.0f, 1.0f);
}

static void knell_slide(void *mem, int id, float slide)
{
    struct knell_state *st = (struct knell_state *)mem;
    knell_voice *v;
    if (!st) return;
    v = kl_find_voice(st, id);
    if (v) v->slide_target = kl_clamp(slide, -1.0f, 1.0f);
}

static void knell_quiet(void *mem)
{
    struct knell_state *st = (struct knell_state *)mem;
    int i;
    if (!st) return;
    for (i = 0; i < KL_VOICES; ++i) {
        st->voices[i].active = 0;
        st->voices[i].held = 0;
        st->voices[i].fresh = 0;
        st->voices[i].env = 0.0f;
        st->voices[i].id = -1;
    }
    st->dc_l_x = st->dc_l_y = st->dc_r_x = st->dc_r_y = 0.0f;
}

static void knell_tempo(void *mem, float bpm)
{
    struct knell_state *st = (struct knell_state *)mem;
    if (!st) return;
    if (!(bpm == bpm) || bpm < 30.0f) bpm = 30.0f;
    if (bpm > 400.0f) bpm = 400.0f;
    st->tempo = bpm;
}

static void knell_setup_voice(struct knell_state *st, knell_voice *v, int vi, int n)
{
    float vib, semis, freq, slide_s, ratio;
    float a0, sb, sw, amp, ph;
    int m;

    vib = sinf(v->vib_phase) * st->vib_depth;
    v->vib_phase += st->vib_inc * (float)n;
    if (v->vib_phase >= KL_TWO_PI) v->vib_phase -= KL_TWO_PI;

    semis = kl_clamp(v->bend_cur + vib, -240.0f, 240.0f);
    freq = v->base_freq * exp2f(semis * (1.0f / 12.0f));
    if (!(freq == freq) || freq < 8.0f) freq = 8.0f;
    if (freq > 0.5f * st->rate) freq = 0.5f * st->rate;
    slide_s = v->slide_cur;

    for (m = 0; m < KL_MODES; ++m) {
        float f;
        ratio = knell_bar_ratios[m] * (1.0f - st->material) + knell_bell_ratios[m] * st->material;
        ratio *= (1.0f + 0.03f * slide_s) *
                 (1.0f + 0.10f * slide_s * ((float)m / (float)(KL_MODES - 1)));
        f = freq * ratio;
        if (f > 0.45f * st->rate || f < 1.0f) {
            v->mc[m] = 1.0f;
            v->ms[m] = 0.0f;
            v->mg[m] = 0.0f;
        } else {
            float ang = KL_TWO_PI * f / st->rate;
            v->mc[m] = cosf(ang);
            v->ms[m] = sinf(ang);
            v->mg[m] = st->mode_gain[m];
        }
    }

    if (v->fresh) {
        a0 = (0.30f + 0.70f * v->strike) * 0.55f;
        sb = 0.65f + 0.55f * v->strike;
        sw = 1.0f;
        for (m = 0; m < KL_MODES; ++m) {
            amp = a0 * v->mg[m] * sw;
            ph = 2.39996323f * (float)m + 0.4f * (float)vi;
            v->re[m] = amp * cosf(ph);
            v->im[m] = amp * sinf(ph);
            sw *= sb;
        }
        v->fresh = 0;
    }
}

static void knell_render(void *mem, float *out_l, float *out_r, int frames)
{
    struct knell_state *st = (struct knell_state *)mem;
    int done = 0;

    if (!st || !out_l || !out_r || frames <= 0) return;

    while (done < frames) {
        int n = frames - done;
        int s, vi, m;
        if (n > 32) n = 32;
        knell_recompute(st, n);

        for (vi = 0; vi < KL_VOICES; ++vi) {
            if (st->voices[vi].active)
                knell_setup_voice(st, &st->voices[vi], vi, n);
        }

        for (s = 0; s < n; ++s) {
            float mix_l = 0.0f, mix_r = 0.0f;
            float out_gain;

            st->out_gain += st->out_smooth * (st->target_gain - st->out_gain);
            out_gain = st->out_gain;

            for (vi = 0; vi < KL_VOICES; ++vi) {
                knell_voice *v = &st->voices[vi];
                float u, exc, d_eff, sum_l, sum_r, xl, xr, g;

                if (!v->active) continue;

                if (v->held) {
                    v->env += st->attack_coeff * (1.0f - v->env);
                } else {
                    v->env += v->release_coeff * (0.0f - v->env);
                    if (v->env < 0.0001f) {
                        v->env = 0.0f;
                        v->active = 0;
                        v->held = 0;
                        v->id = -1;
                        continue;
                    }
                }

                v->bend_cur += st->glide_coeff * (v->bend_target - v->bend_cur);
                v->press_cur += st->glide_coeff * (v->press_target - v->press_cur);
                v->slide_cur += st->glide_coeff * (v->slide_target - v->slide_cur);

                v->rng = v->rng * 1664525u + 1013904223u;
                u = ((float)(v->rng >> 8) * (1.0f / 8388608.0f)) - 1.0f;

                exc = v->env * st->bow_amt * (0.45f + 0.55f * v->press_cur) * u +
                      v->burst * st->noise_amt * 1.5f * u;
                v->burst *= st->burst_coeff;

                d_eff = 0.20f + 1.20f * st->drive_amt + 0.50f * v->press_cur;
                sum_l = 0.0f;
                sum_r = 0.0f;
                for (m = 0; m < KL_MODES; ++m) {
                    float re = v->re[m], im = v->im[m];
                    float dec = st->mode_decay[m];
                    float mc = v->mc[m], ms = v->ms[m], mg = v->mg[m];
                    float inject = exc * st->mode_bow[m] * mg;
                    float nr = dec * (re * mc - im * ms) + inject;
                    float ni = dec * (re * ms + im * mc);
                    v->re[m] = nr;
                    v->im[m] = ni;
                    sum_l += nr * st->pan_l[m];
                    sum_r += nr * st->pan_r[m];
                }
                xl = sum_l * (1.0f + 0.35f * d_eff * fabsf(sum_l));
                xr = sum_r * (1.0f + 0.35f * d_eff * fabsf(sum_r));
                g = v->env * out_gain * (0.65f + 0.75f * v->press_cur);
                mix_l += xl * g;
                mix_r += xr * g;
            }

            {
                float xl = kl_finite(mix_l);
                float xr = kl_finite(mix_r);
                float yl = xl - st->dc_l_x + 0.995f * st->dc_l_y;
                float yr = xr - st->dc_r_x + 0.995f * st->dc_r_y;
                st->dc_l_x = xl;
                st->dc_l_y = yl;
                st->dc_r_x = xr;
                st->dc_r_y = yr;
                out_l[done + s] = yl / (1.0f + fabsf(yl));
                out_r[done + s] = yr / (1.0f + fabsf(yr));
            }
        }
        done += n;
    }
}

/* For the face: to[0] is how fresh the last strike is, to[1] to to[12] how much rings from low to high. A real plate
 * answers a low tone with a simple figure and a high one with an intricate one, so each mode of each note lights the
 * two figures nearest to its frequency: 65 Hz is the first, and each is 0.62 of an octave above the one before. */
static void knell_show(void *mem, float *to)
{
    const struct knell_state *st = (const struct knell_state *)mem;
    float hit = 0.0f, sum[KL_MODES] = { 0 };
    int vi, m;
    for (vi = 0; vi < KL_VOICES; ++vi) {
        const knell_voice *v = &st->voices[vi];
        if (!v->active) continue;
        if (v->burst > hit) hit = v->burst;
        for (m = 0; m < KL_MODES; ++m) {
            float ratio = knell_bar_ratios[m] * (1.0f - st->material) + knell_bell_ratios[m] * st->material;
            float at = log2f(v->base_freq * ratio * (1.0f / 65.4f)) * (1.0f / 0.62f) + v->bend_cur * (1.0f / 7.44f);
            float e = v->env * sqrtf(v->re[m] * v->re[m] + v->im[m] * v->im[m]), part;
            int i;
            at = kl_clamp(at, 0.0f, (float)(KL_MODES - 1));
            i = (int)at;
            if (i > KL_MODES - 2) i = KL_MODES - 2;
            part = at - (float)i;
            sum[i] += e * (1.0f - part);
            sum[i + 1] += e * part;
        }
    }
    to[0] = kl_clamp(1.4f * hit, 0.0f, 1.0f);
    for (m = 0; m < KL_MODES; ++m) to[1 + m] = kl_clamp(1.5f * powf(sum[m], 0.55f), 0.0f, 1.0f);
}
