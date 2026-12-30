#include "prism.h"

#include <math.h>
#include <string.h>

#define PR_PI 3.14159265358979323846f
#define PR_TWO_PI 6.28318530717958647692f
#define PR_VOICES PRISM_MAX_VOICES
#define PR_PARTIALS PRISM_PARTIALS
#define PR_SQRT2 1.4142135623730951f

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
    float vib_phase;
    float sh_phase;
    float sh_mod;
    float air_z;
    float re[PR_PARTIALS];
    float im[PR_PARTIALS];
    float mc[PR_PARTIALS];
    float ms[PR_PARTIALS];
    float mg[PR_PARTIALS];      /* how loud each partial is now, and its way through a sub-block */
    float step[PR_PARTIALS];
    uint32_t rng;
} prism_voice;

struct prism_state {
    float rate;
    float rows[PRISM_ROWS];
    float rows_s[PRISM_ROWS];

    float stretch;
    float formant;
    float tilt;
    float air_amt;
    float shimmer;
    float attack_coeff;
    float release_time;
    float vib_depth;
    float vib_inc;
    float spread;
    float drive_amt;
    float glide_coeff;
    float air_a;
    float target_gain;
    float out_gain;
    float out_smooth;
    float pan_l[PR_PARTIALS];
    float pan_r[PR_PARTIALS];

    unsigned note_counter;
    float tempo;
    float dc_l_x, dc_l_y, dc_r_x, dc_r_y;
    prism_voice voices[PR_VOICES];
};

static const float prism_defaults[PRISM_ROWS] = {
    0.30f, 0.40f, 0.55f, 0.20f, 0.25f, 0.15f,
    0.40f, 0.20f, 0.45f, 0.15f, 0.15f, 0.70f
};

static float pr_clamp(float v, float lo, float hi)
{
    if (!(v == v)) return lo;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static float pr_finite(float v)
{
    if (!(v == v)) return 0.0f;
    if (v > 3.0e38f) return 3.0e38f;
    if (v < -3.0e38f) return -3.0e38f;
    return v;
}

static size_t prism_size(float rate)
{
    (void)rate;
    return sizeof(struct prism_state);
}

static void prism_recompute(struct prism_state *st, int frames)
{
    const float sr = st->rate;
    float stretch, formant, tilt, air, shimmer, attack, release, vib, spread, drive, glide, level;
    float w, pan, angle;
    int i, m;

    if (frames > 0) {
        w = 1.0f - expf(-(float)frames / (0.020f * sr));
        for (i = 0; i < PRISM_ROWS; ++i)
            st->rows_s[i] += w * (st->rows[i] - st->rows_s[i]);
    }

    stretch = pr_clamp(st->rows_s[PRISM_ROW_STRETCH], 0.0f, 1.0f);
    formant = pr_clamp(st->rows_s[PRISM_ROW_FORMANT], 0.0f, 1.0f);
    tilt = pr_clamp(st->rows_s[PRISM_ROW_TILT], 0.0f, 1.0f);
    air = pr_clamp(st->rows_s[PRISM_ROW_AIR], 0.0f, 1.0f);
    shimmer = pr_clamp(st->rows_s[PRISM_ROW_SHIMMER], 0.0f, 1.0f);
    attack = pr_clamp(st->rows_s[PRISM_ROW_ATTACK], 0.0f, 1.0f);
    release = pr_clamp(st->rows_s[PRISM_ROW_RELEASE], 0.0f, 1.0f);
    vib = pr_clamp(st->rows_s[PRISM_ROW_VIBRATO], 0.0f, 1.0f);
    spread = pr_clamp(st->rows_s[PRISM_ROW_SPREAD], 0.0f, 1.0f);
    drive = pr_clamp(st->rows_s[PRISM_ROW_DRIVE], 0.0f, 1.0f);
    glide = pr_clamp(st->rows_s[PRISM_ROW_GLIDE], 0.0f, 1.0f);
    level = pr_clamp(st->rows_s[PRISM_ROW_LEVEL], 0.0f, 1.0f);

    st->stretch = stretch;
    st->formant = formant;
    st->tilt = tilt;
    st->air_amt = 0.80f * air;
    st->shimmer = shimmer;
    st->spread = spread;
    st->drive_amt = drive;

    st->attack_coeff = 1.0f - expf(-1.0f / ((0.005f + 0.80f * attack * attack) * sr));
    st->release_time = 0.04f + 3.0f * release * release;
    st->vib_depth = 0.35f * vib;
    st->vib_inc = PR_TWO_PI * (4.5f + 1.5f * vib) / sr;
    st->glide_coeff = 1.0f - expf(-1.0f / ((0.002f + 0.35f * glide * glide) * sr));
    st->air_a = 1.0f - expf(-PR_TWO_PI * (600.0f + 2800.0f * air) / sr);
    st->target_gain = 0.16f * (0.25f + 0.75f * level);
    st->out_smooth = 1.0f - expf(-1.0f / (0.010f * sr));

    for (m = 0; m < PR_PARTIALS; ++m) {
        pan = spread * ((m & 1) ? 0.5f : -0.5f);
        angle = (pan + 1.0f) * (PR_PI * 0.25f);
        st->pan_l[m] = cosf(angle) * PR_SQRT2;
        st->pan_r[m] = sinf(angle) * PR_SQRT2;
    }
}

static void prism_set_rows(void *mem, const float *values)
{
    struct prism_state *st = (struct prism_state *)mem;
    int i;
    if (!st || !values) return;
    for (i = 0; i < PRISM_ROWS; ++i) {
        st->rows[i] = pr_clamp(values[i], 0.0f, 1.0f);
        st->rows_s[i] = st->rows[i];
    }
    prism_recompute(st, 0);
    st->out_gain = st->target_gain;
}

static void prism_open(void *mem, float rate)
{
    struct prism_state *st = (struct prism_state *)mem;
    int i;
    if (!st) return;
    memset(st, 0, sizeof(*st));
    if (!(rate == rate) || rate < 8000.0f || rate > 192000.0f) rate = 48000.0f;
    st->rate = rate;
    st->tempo = 120.0f;
    st->note_counter = 1u;
    for (i = 0; i < PRISM_ROWS; ++i) {
        st->rows[i] = prism_defaults[i];
        st->rows_s[i] = prism_defaults[i];
    }
    for (i = 0; i < PR_VOICES; ++i) {
        st->voices[i].id = -1;
        st->voices[i].key = 60;
    }
    prism_recompute(st, 0);
    st->out_gain = st->target_gain;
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
        if (st->voices[i].active && st->voices[i].id == id)
            return &st->voices[i];
    return 0;
}

static void prism_note_on(void *mem, int id, int key, float strike)
{
    struct prism_state *st = (struct prism_state *)mem;
    prism_voice *v = 0;
    int i, idx;
    float base;

    if (!st) return;
    if (key < 0) key = 0;
    if (key > 127) key = 127;
    strike = pr_clamp(strike, 0.0f, 1.0f);

    v = pr_find_voice(st, id);
    if (!v) {
        for (i = 0; i < PR_VOICES; ++i) {
            if (!st->voices[i].active) {
                v = &st->voices[i];
                break;
            }
        }
    }
    if (!v) {
        float best = 4.0f;   /* a note still held goes last: one that began just now has no envelope yet */
        int best_i = 0;
        for (i = 0; i < PR_VOICES; ++i) {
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
    v->release_coeff = 1.0f - expf(-1.0f / (st->release_time * st->rate));
    v->vib_phase = (float)idx * 1.7f;
    v->sh_phase = (float)idx * 0.9f;
    v->sh_mod = 1.0f;
    v->rng = 0x9e3779b9u ^ ((unsigned)id * 2654435761u) ^ ((unsigned)key * 40503u) ^
             (st->note_counter * 2246822519u);
    if (!v->rng) v->rng = 1u;
}

static void prism_note_off(void *mem, int id, float lift)
{
    struct prism_state *st = (struct prism_state *)mem;
    prism_voice *v;
    float t;
    if (!st) return;
    v = pr_find_voice(st, id);
    if (!v) return;
    lift = pr_clamp(lift, 0.0f, 1.0f);
    v->held = 0;
    t = st->release_time * (1.25f - 0.75f * lift);
    if (t < 0.005f) t = 0.005f;
    v->release_coeff = 1.0f - expf(-1.0f / (t * st->rate));
}

static void prism_bend(void *mem, int id, float semitones)
{
    struct prism_state *st = (struct prism_state *)mem;
    prism_voice *v;
    if (!st) return;
    v = pr_find_voice(st, id);
    if (v && semitones == semitones)
        v->bend_target = pr_clamp(semitones, -240.0f, 240.0f);
}

static void prism_press(void *mem, int id, float press)
{
    struct prism_state *st = (struct prism_state *)mem;
    prism_voice *v;
    if (!st) return;
    v = pr_find_voice(st, id);
    if (v) v->press_target = pr_clamp(press, 0.0f, 1.0f);
}

static void prism_slide(void *mem, int id, float slide)
{
    struct prism_state *st = (struct prism_state *)mem;
    prism_voice *v;
    if (!st) return;
    v = pr_find_voice(st, id);
    if (v) v->slide_target = pr_clamp(slide, -1.0f, 1.0f);
}

static void prism_quiet(void *mem)
{
    struct prism_state *st = (struct prism_state *)mem;
    int i;
    if (!st) return;
    for (i = 0; i < PR_VOICES; ++i) {
        st->voices[i].active = 0;
        st->voices[i].held = 0;
        st->voices[i].fresh = 0;
        st->voices[i].env = 0.0f;
        st->voices[i].id = -1;
    }
    st->dc_l_x = st->dc_l_y = st->dc_r_x = st->dc_r_y = 0.0f;
}

static void prism_tempo(void *mem, float bpm)
{
    struct prism_state *st = (struct prism_state *)mem;
    if (!st) return;
    if (!(bpm == bpm) || bpm < 30.0f) bpm = 30.0f;
    if (bpm > 400.0f) bpm = 400.0f;
    st->tempo = bpm;
}

static void prism_setup_voice(struct prism_state *st, prism_voice *v, int vi, int n)
{
    float vib, semis, freq, formant_eff, fc, stretch_eff, roll, pitch_slide;
    float tw[PR_PARTIALS], tf[PR_PARTIALS], wb, wsum, a0;
    int m;

    vib = sinf(v->vib_phase) * st->vib_depth;
    v->vib_phase += st->vib_inc * (float)n;
    if (v->vib_phase >= PR_TWO_PI) v->vib_phase -= PR_TWO_PI;

    v->sh_mod = 1.0f + 0.12f * st->shimmer * sinf(v->sh_phase);
    v->sh_phase += PR_TWO_PI * (0.4f + 0.8f * st->shimmer) * (float)n / st->rate;
    if (v->sh_phase >= PR_TWO_PI) v->sh_phase -= PR_TWO_PI;

    semis = pr_clamp(v->bend_cur + vib, -240.0f, 240.0f);
    freq = v->base_freq * exp2f(semis * (1.0f / 12.0f));
    if (!(freq == freq) || freq < 8.0f) freq = 8.0f;
    if (freq > 0.45f * st->rate) freq = 0.45f * st->rate;

    formant_eff = pr_clamp(st->formant + 0.25f * v->press_cur, 0.0f, 1.25f);
    fc = 250.0f * powf(8.0f, formant_eff);
    stretch_eff = pr_clamp(st->stretch + 0.20f * v->slide_cur, 0.0f, 1.5f);
    roll = 0.97f - 0.52f * st->tilt;
    pitch_slide = 1.0f + 0.01f * v->slide_cur;

    wb = 1.0f;
    wsum = 0.0f;
    for (m = 0; m < PR_PARTIALS; ++m) {
        float ratio = (float)(m + 1) * (1.0f + 0.16f * stretch_eff * (float)m) * pitch_slide;
        float f, w;
        if (st->shimmer > 0.0f)
            ratio *= 1.0f + 0.006f * st->shimmer * ((m & 1) ? 1.0f : -1.0f);
        f = freq * ratio;
        tf[m] = f;
        if (f > 0.45f * st->rate || f < 1.0f) {
            w = 0.0f;
        } else {
            float d1 = (f - fc) / (0.55f * fc);
            float d2 = (f - 2.6f * fc) / (0.65f * fc);
            float e1 = expf(-0.5f * d1 * d1);
            float e2 = expf(-0.5f * d2 * d2);
            w = wb * (0.22f + 0.78f * (e1 + 0.35f * e2));
        }
        tw[m] = w;
        wsum += w;
        wb *= roll;
    }
    if (wsum < 1.0e-6f) wsum = 1.0f;
    a0 = 0.55f + 0.45f * v->strike;

    for (m = 0; m < PR_PARTIALS; ++m) {
        float w = tw[m] / wsum;
        float ang = PR_TWO_PI * pr_clamp(tf[m], 1.0f, 0.45f * st->rate) / st->rate;
        float amp = w * a0 * (1.0f + 0.45f * v->strike * ((float)m / (float)(PR_PARTIALS - 1)));
        v->mc[m] = cosf(ang);
        v->ms[m] = sinf(ang);
        if (v->fresh) {
            float ph = 2.39996323f * (float)m + 0.4f * (float)vi;
            v->re[m] = cosf(ph);
            v->im[m] = sinf(ph);
            v->mg[m] = amp;
        } else {
            /* (rounding must not make a long note louder or softer) */
            float keep = 1.5f - 0.5f * (v->re[m] * v->re[m] + v->im[m] * v->im[m]);
            v->re[m] *= keep;
            v->im[m] *= keep;
        }
        /* a held note follows press, slide and the knobs */
        v->step[m] = (amp - v->mg[m]) / (float)n;
    }
    v->fresh = 0;
}

static void prism_render(void *mem, float *out_l, float *out_r, int frames)
{
    struct prism_state *st = (struct prism_state *)mem;
    int done = 0;

    if (!st || !out_l || !out_r || frames <= 0) return;

    while (done < frames) {
        int n = frames - done;
        int s, vi, m;
        if (n > 32) n = 32;
        prism_recompute(st, n);

        for (vi = 0; vi < PR_VOICES; ++vi) {
            if (st->voices[vi].active)
                prism_setup_voice(st, &st->voices[vi], vi, n);
        }

        for (s = 0; s < n; ++s) {
            float mix_l = 0.0f, mix_r = 0.0f;
            float out_gain;

            st->out_gain += st->out_smooth * (st->target_gain - st->out_gain);
            out_gain = st->out_gain;

            for (vi = 0; vi < PR_VOICES; ++vi) {
                prism_voice *v = &st->voices[vi];
                float u, sum_l, sum_r, d_eff, xl, xr, g, air_sig;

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
                v->air_z += st->air_a * (u - v->air_z);

                sum_l = 0.0f;
                sum_r = 0.0f;
                for (m = 0; m < PR_PARTIALS; ++m) {
                    float re = v->re[m], im = v->im[m];
                    float mc = v->mc[m], ms = v->ms[m];
                    float nr = re * mc - im * ms;
                    float ni = re * ms + im * mc;
                    v->re[m] = nr;
                    v->im[m] = ni;
                    v->mg[m] += v->step[m];
                    sum_l += nr * v->mg[m] * st->pan_l[m];
                    sum_r += nr * v->mg[m] * st->pan_r[m];
                }
                air_sig = st->air_amt * v->air_z;
                sum_l += air_sig;
                sum_r += air_sig;

                d_eff = 0.20f + 1.10f * st->drive_amt + 0.50f * v->press_cur;
                xl = sum_l * (1.0f + 0.30f * d_eff * fabsf(sum_l));
                xr = sum_r * (1.0f + 0.30f * d_eff * fabsf(sum_r));
                g = v->env * out_gain * (0.65f + 0.75f * v->press_cur) * v->sh_mod;
                mix_l += xl * g;
                mix_r += xr * g;
            }

            {
                float xl = pr_finite(mix_l);
                float xr = pr_finite(mix_r);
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
