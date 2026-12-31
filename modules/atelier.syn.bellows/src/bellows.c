#include "bellows.h"

#include <math.h>
#include <string.h>

#define BL_PI 3.14159265358979323846f
#define BL_TWO_PI 6.28318530717958647692f
#define BL_MAX_VOICES BELLOWS_MAX_VOICES
#define BL_MAX_DELAY BELLOWS_MAX_DELAY

typedef struct {
    int active;
    int held;
    int id;
    int key;
    unsigned age;
    float line[BL_MAX_DELAY];
    int pos;
    float env;
    float release_coeff;
    float bend_cur;
    float bend_target;
    float press_cur;
    float press_target;
    float slide_cur;
    float slide_target;
    float chiff;
    float growl_phase;
    float vib_phase;
    float sub_phase;
    float lp_z;
    float base_freq;
    float comp;        /* the loop filter's delay at this pitch, in samples, and its way through a sub-block */
    float comp_step;
    float touch;       /* how loud the strike makes it */
    unsigned rng;
} bellows_voice;

struct bellows_state {
    float rate;
    float rows[BELLOWS_ROWS];

    float breath_gain;
    float bright_hz;
    float loop_a;
    float reed_drive;
    float growl_depth;
    float noise_amt;
    float attack_coeff;
    float release_time;
    float vib_depth;
    float vib_inc;
    float growl_inc;
    float sub_gain;
    float glide_coeff;
    float target_gain;
    float out_gain;
    float chiff_coeff;
    float out_smooth;
    float pan_l[BL_MAX_VOICES];
    float pan_r[BL_MAX_VOICES];

    unsigned note_counter;
    float tempo;
    float dc_l_x, dc_l_y, dc_r_x, dc_r_y;
    bellows_voice voices[BL_MAX_VOICES];
};

static const float bellows_defaults[BELLOWS_ROWS] = {
    0.55f, 0.45f, 0.50f, 0.15f, 0.20f, 0.18f,
    0.35f, 0.20f, 0.40f, 0.08f, 0.15f, 0.70f
};

static float bl_clamp(float v, float lo, float hi)
{
    if (!(v == v)) return lo; /* NaN */
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static float bl_finite(float v)
{
    if (!(v == v)) return 0.0f;
    if (v > 3.0e38f) return 3.0e38f;
    if (v < -3.0e38f) return -3.0e38f;
    return v;
}

static size_t bellows_size(float rate)
{
    (void)rate;
    return sizeof(struct bellows_state);
}

static void bellows_recompute(struct bellows_state *st)
{
    const float sr = st->rate;
    float b, bright, reed, growl, noise, attack, release, vib, spread, sub, glide, level;
    float t, angle, pan;
    int i;

    b = bl_clamp(st->rows[BELLOWS_ROW_BREATH], 0.0f, 1.0f);
    bright = bl_clamp(st->rows[BELLOWS_ROW_BRIGHT], 0.0f, 1.0f);
    reed = bl_clamp(st->rows[BELLOWS_ROW_REED], 0.0f, 1.0f);
    growl = bl_clamp(st->rows[BELLOWS_ROW_GROWL], 0.0f, 1.0f);
    noise = bl_clamp(st->rows[BELLOWS_ROW_NOISE], 0.0f, 1.0f);
    attack = bl_clamp(st->rows[BELLOWS_ROW_ATTACK], 0.0f, 1.0f);
    release = bl_clamp(st->rows[BELLOWS_ROW_RELEASE], 0.0f, 1.0f);
    vib = bl_clamp(st->rows[BELLOWS_ROW_VIBRATO], 0.0f, 1.0f);
    spread = bl_clamp(st->rows[BELLOWS_ROW_SPREAD], 0.0f, 1.0f);
    sub = bl_clamp(st->rows[BELLOWS_ROW_SUB], 0.0f, 1.0f);
    glide = bl_clamp(st->rows[BELLOWS_ROW_GLIDE], 0.0f, 1.0f);
    level = bl_clamp(st->rows[BELLOWS_ROW_LEVEL], 0.0f, 1.0f);

    st->breath_gain = 0.35f + 0.75f * b;
    st->bright_hz = 450.0f * powf(80.0f, bright);
    if (st->bright_hz > 0.42f * sr) st->bright_hz = 0.42f * sr;
    if (st->bright_hz < 120.0f) st->bright_hz = 120.0f;
    st->loop_a = 1.0f - expf(-BL_TWO_PI * st->bright_hz / sr);
    st->loop_a = bl_clamp(st->loop_a, 0.0005f, 0.96f);

    st->reed_drive = 0.6f + 4.4f * reed;
    st->growl_depth = 0.55f * growl;
    st->noise_amt = 0.35f * noise;

    t = 0.004f + 0.60f * attack * attack * attack;
    st->attack_coeff = 1.0f - expf(-1.0f / (t * sr));
    st->release_time = 0.025f + 2.5f * release * release;
    st->vib_depth = 0.45f * vib;
    st->vib_inc = BL_TWO_PI * (4.6f + 1.8f * vib) / sr;
    st->growl_inc = BL_TWO_PI * (28.0f + 22.0f * growl) / sr;
    st->sub_gain = 0.35f * sub;

    t = 0.002f + 0.35f * glide * glide;
    st->glide_coeff = 1.0f - expf(-1.0f / (t * sr));
    st->target_gain = 0.12f * (0.25f + 0.75f * level);
    st->chiff_coeff = expf(-1.0f / (0.018f * sr));
    st->out_smooth = 1.0f - expf(-1.0f / (0.010f * sr));

    for (i = 0; i < BL_MAX_VOICES; ++i) {
        pan = spread * ((i & 1) ? 0.65f : -0.65f);
        angle = (pan + 1.0f) * (BL_PI * 0.25f);
        st->pan_l[i] = cosf(angle);
        st->pan_r[i] = sinf(angle);
    }
}

static void bellows_set_rows(void *mem, const float *values)
{
    struct bellows_state *st = (struct bellows_state *)mem;
    int i;
    if (!st || !values) return;
    for (i = 0; i < BELLOWS_ROWS; ++i)
        st->rows[i] = bl_clamp(values[i], 0.0f, 1.0f);
    bellows_recompute(st);
    st->out_gain = st->target_gain;
}

static void bellows_open(void *mem, float rate)
{
    struct bellows_state *st = (struct bellows_state *)mem;
    int i;
    if (!st) return;
    memset(st, 0, sizeof(*st));
    if (!(rate == rate) || rate < 8000.0f || rate > 192000.0f) rate = 48000.0f;
    st->rate = rate;
    st->tempo = 120.0f;
    st->note_counter = 1u;
    for (i = 0; i < BELLOWS_ROWS; ++i) st->rows[i] = bellows_defaults[i];
    for (i = 0; i < BL_MAX_VOICES; ++i) {
        st->voices[i].id = -1;
        st->voices[i].key = 60;
    }
    bellows_recompute(st);
    st->out_gain = st->target_gain;
}

static void bellows_knob(void *mem, int index, float value)
{
    struct bellows_state *st = (struct bellows_state *)mem;
    if (!st || index < 0 || index >= BELLOWS_ROWS) return;
    st->rows[index] = bl_clamp(value, 0.0f, 1.0f);
}

static bellows_voice *bl_find_voice(struct bellows_state *st, int id)
{
    int i;
    for (i = 0; i < BL_MAX_VOICES; ++i) {
        if (st->voices[i].active && st->voices[i].id == id)
            return &st->voices[i];
    }
    return 0;
}

static void bellows_note_on(void *mem, int id, int key, float strike)
{
    struct bellows_state *st = (struct bellows_state *)mem;
    bellows_voice *v = 0;
    int i, idx;
    float base;

    if (!st) return;
    if (key < 0) key = 0;
    if (key > 127) key = 127;
    strike = bl_clamp(strike, 0.0f, 1.0f);

    v = bl_find_voice(st, id);
    if (!v) {
        for (i = 0; i < BL_MAX_VOICES; ++i) {
            if (!st->voices[i].active) {
                v = &st->voices[i];
                break;
            }
        }
    }
    if (!v) {
        /* All 24 sounding: steal the quietest envelope. */
        float best = 4.0f;   /* a note still held goes last: one that began just now has no envelope yet */
        int best_i = 0;
        for (i = 0; i < BL_MAX_VOICES; ++i) {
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
    v->id = id;
    v->key = key;
    v->age = ++st->note_counter;
    base = 440.0f * exp2f(((float)key - 69.0f) / 12.0f);
    if (!(base == base) || base < 8.0f) base = 8.0f;
    if (base > 0.45f * st->rate) base = 0.45f * st->rate;
    v->base_freq = base;
    v->chiff = strike * 0.9f;
    v->touch = 0.6f + 0.5f * strike;
    v->release_coeff = 1.0f - expf(-1.0f / (st->release_time * st->rate));
    v->growl_phase = (float)idx * 1.7f;
    v->vib_phase = (float)idx * 2.3f;
    v->sub_phase = 0.0f;
    v->rng = 0x9e3779b9u ^ ((unsigned)id * 2654435761u) ^ ((unsigned)key * 40503u) ^
             (st->note_counter * 2246822519u);
    if (!v->rng) v->rng = 1u;
}

static void bellows_note_off(void *mem, int id, float lift)
{
    struct bellows_state *st = (struct bellows_state *)mem;
    bellows_voice *v;
    float t;
    if (!st) return;
    v = bl_find_voice(st, id);
    if (!v) return;
    lift = bl_clamp(lift, 0.0f, 1.0f);
    v->held = 0;
    t = st->release_time * (1.25f - 0.75f * lift);
    if (t < 0.005f) t = 0.005f;
    v->release_coeff = 1.0f - expf(-1.0f / (t * st->rate));
}

static void bellows_bend(void *mem, int id, float semitones)
{
    struct bellows_state *st = (struct bellows_state *)mem;
    bellows_voice *v;
    if (!st) return;
    v = bl_find_voice(st, id);
    if (v && semitones == semitones) v->bend_target = bl_clamp(semitones, -240.0f, 240.0f);
}

static void bellows_press(void *mem, int id, float press)
{
    struct bellows_state *st = (struct bellows_state *)mem;
    bellows_voice *v;
    if (!st) return;
    v = bl_find_voice(st, id);
    if (v) v->press_target = bl_clamp(press, 0.0f, 1.0f);
}

static void bellows_slide(void *mem, int id, float slide)
{
    struct bellows_state *st = (struct bellows_state *)mem;
    bellows_voice *v;
    if (!st) return;
    v = bl_find_voice(st, id);
    if (v) v->slide_target = bl_clamp(slide, -1.0f, 1.0f);
}

static void bellows_quiet(void *mem)
{
    struct bellows_state *st = (struct bellows_state *)mem;
    int i;
    if (!st) return;
    for (i = 0; i < BL_MAX_VOICES; ++i) {
        st->voices[i].active = 0;
        st->voices[i].held = 0;
        st->voices[i].env = 0.0f;
        st->voices[i].id = -1;
    }
    st->dc_l_x = st->dc_l_y = st->dc_r_x = st->dc_r_y = 0.0f;
}

static void bellows_tempo(void *mem, float bpm)
{
    struct bellows_state *st = (struct bellows_state *)mem;
    if (!st) return;
    if (!(bpm == bpm) || bpm < 30.0f) bpm = 30.0f;
    if (bpm > 400.0f) bpm = 400.0f;
    st->tempo = bpm;
}

/* What the one-pole loop filter delays a tone of `freq`, in samples: its phase there over its frequency. (1-a)/a is only true
 * far below the cutoff; high dark notes would be up to a semitone sharp with it. */
static void bl_tune(const struct bellows_state *st, bellows_voice *v, int n)
{
    float semis = bl_clamp(v->bend_cur + sinf(v->vib_phase) * st->vib_depth, -240.0f, 240.0f);
    float w = BL_TWO_PI * bl_clamp(v->base_freq * exp2f(semis * (1.0f / 12.0f)), 8.0f, 0.45f * st->rate) / st->rate;
    float a = bl_clamp(st->loop_a * (1.0f + 0.5f * v->slide_cur), 0.0004f, 0.96f);
    float to = atan2f((1.0f - a) * sinf(w), 1.0f - (1.0f - a) * cosf(w)) / w;
    if (v->comp <= 0.0f) v->comp = to;      /* a new note */
    v->comp_step = (to - v->comp) / (float)n;
}

static void bellows_render(void *mem, float *out_l, float *out_r, int frames)
{
    struct bellows_state *st = (struct bellows_state *)mem;
    int done = 0;

    if (!st || !out_l || !out_r || frames <= 0) return;

    while (done < frames) {
        int n = frames - done;
        int s, vi;
        if (n > 32) n = 32;
        bellows_recompute(st);
        for (vi = 0; vi < BL_MAX_VOICES; ++vi)
            if (st->voices[vi].active) bl_tune(st, &st->voices[vi], n);

        for (s = 0; s < n; ++s) {
            float mix_l = 0.0f, mix_r = 0.0f;
            float out_gain;

            st->out_gain += st->out_smooth * (st->target_gain - st->out_gain);
            out_gain = st->out_gain;

            for (vi = 0; vi < BL_MAX_VOICES; ++vi) {
                bellows_voice *v = &st->voices[vi];
                float vib, semis, freq, delay, rp, frac, delayed, a, filtered;
                float growl, pressure, drive, valve, u, noise, reflect, w, sub, voice_out;
                int i0, i1;

                if (!v->active) continue;

                if (v->held) {
                    v->env += st->attack_coeff * (1.0f - v->env);
                } else {
                    v->env += v->release_coeff * (0.0f - v->env);
                    if (v->env < 0.00003f) {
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

                vib = sinf(v->vib_phase) * st->vib_depth;
                v->vib_phase += st->vib_inc;
                if (v->vib_phase >= BL_TWO_PI) v->vib_phase -= BL_TWO_PI;

                semis = bl_clamp(v->bend_cur + vib, -240.0f, 240.0f);
                freq = v->base_freq * exp2f(semis * (1.0f / 12.0f));
                if (!(freq == freq) || freq < 8.0f) freq = 8.0f;

                a = st->loop_a * (1.0f + 0.5f * v->slide_cur);
                if (a > 0.96f) a = 0.96f;
                if (a < 0.0004f) a = 0.0004f;

                /* A closed-open tube with an inverting reflection has its fundamental at
                 * sr / (2 * round-trip half length). The loop filter's own delay (bl_tune) counts. */
                v->comp += v->comp_step;
                delay = st->rate / (2.0f * freq) - v->comp;
                if (delay < 2.0f) delay = 2.0f;
                if (delay > (float)(BL_MAX_DELAY - 4)) delay = (float)(BL_MAX_DELAY - 4);
                freq = st->rate / (2.0f * (delay + v->comp));

                rp = (float)v->pos - delay;
                while (rp < 0.0f) rp += (float)BL_MAX_DELAY;
                while (rp >= (float)BL_MAX_DELAY) rp -= (float)BL_MAX_DELAY;
                i0 = (int)rp;
                if (i0 >= BL_MAX_DELAY) i0 = BL_MAX_DELAY - 1;
                frac = rp - (float)i0;
                i1 = i0 + 1;
                if (i1 >= BL_MAX_DELAY) i1 = 0;
                delayed = v->line[i0] + frac * (v->line[i1] - v->line[i0]);

                v->lp_z += a * (delayed - v->lp_z);
                filtered = v->lp_z;

                growl = 1.0f - st->growl_depth * (0.5f + 0.5f * sinf(v->growl_phase));
                v->growl_phase += st->growl_inc;
                if (v->growl_phase >= BL_TWO_PI) v->growl_phase -= BL_TWO_PI;

                pressure = v->env * st->breath_gain * (0.55f + 0.25f * v->press_cur) * growl + v->chiff;
                if (pressure < 0.0f) pressure = 0.0f;

                /* Reed valve: flow depends on the pressure drop across the reed (breath minus bore
                 * pressure), which is what makes the tube self-oscillate instead of only filtering. */
                drive = (pressure - 0.55f * filtered) * st->reed_drive * (1.0f + 0.35f * v->slide_cur);
                if (drive < 0.0f) drive = 0.0f;
                valve = drive / (1.0f + drive);

                v->rng = v->rng * 1664525u + 1013904223u;
                u = ((float)(v->rng >> 8) * (1.0f / 8388608.0f)) - 1.0f;
                noise = u * st->noise_amt * (0.35f + 0.65f * pressure);
                noise += u * 0.35f * v->chiff;

                reflect = 0.990f + 0.005f * st->breath_gain;
                if (reflect > 0.997f) reflect = 0.997f;
                w = valve + noise - reflect * filtered;
                w = w / (1.0f + 0.2f * fabsf(w));

                v->line[v->pos] = w;
                if (++v->pos >= BL_MAX_DELAY) v->pos = 0;

                sub = sinf(v->sub_phase) * st->sub_gain;
                v->sub_phase += BL_PI * freq / st->rate;
                if (v->sub_phase >= BL_TWO_PI) v->sub_phase -= BL_TWO_PI;

                voice_out = (delayed * 0.9f + valve * 0.10f + sub) * v->env * v->touch * out_gain *
                            (0.65f + 0.85f * v->press_cur);
                v->chiff *= st->chiff_coeff;

                mix_l += voice_out * st->pan_l[vi];
                mix_r += voice_out * st->pan_r[vi];
            }

            {
                float xl = bl_finite(mix_l);
                float xr = bl_finite(mix_r);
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
