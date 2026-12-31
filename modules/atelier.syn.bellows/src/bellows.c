#include "bellows.h"

#include <math.h>
#include <string.h>

#define BL_PI 3.14159265358979323846f
#define BL_TWO_PI 6.28318530717958647692f
#define BL_MAX_VOICES BELLOWS_MAX_VOICES
#define BL_MAX_DELAY BELLOWS_MAX_DELAY
#define BL_STEP 32

typedef struct { float now, step; } bl_ramp;   /* a value that walks evenly through 32 frames */

typedef struct {
    int active, held, id, key;
    int doomed;                 /* AGM_QUIET came: it goes when the fade is over */
    int young;                  /* frames left in which the level follower is quick */
    float line[BL_MAX_DELAY];   /* the bore */
    int pos;
    float base_freq, force, amp;        /* what the strike set */
    float env, release_coeff;
    float bend_cur, bend_target, press_cur, press_target, slide_cur, slide_target;
    float chiff;                /* the tongue: a burst of air and light at the start */
    float ph, ph2, sub_ph;      /* two reeds a little apart, and the octave below (0 to 1) */
    float vib_ph, growl_ph, vib_in;
    float lp[2], side[2];       /* the reeds' tone filter, middle and side */
    float bore_z, comp;         /* the bore's own filter, and what it delays, in samples */
    float drift, drift_to;      /* slow wander of pitch and force, -1 to 1 */
    float power, last_l, last_r;
    bl_ramp inc, tone, drive, mod, len, gain, edge, air;
    float edge_z, air_z;        /* what lies under the edge, and the softened air */
    unsigned rng, slow_rng;
} bellows_voice;

struct bellows_state {
    float rate;
    float rows[BELLOWS_ROWS], ease[BELLOWS_ROWS];   /* as told, and as they are */
    int started;

    float attack_coeff, release_time, glide_coeff, chiff_coeff, ease_coeff, follow, quick, tail_coeff, air_lp;
    float odd, reflect, loop_a, bias, noise, sub, ens, detune;
    float pan_l[BL_MAX_VOICES], pan_r[BL_MAX_VOICES];

    float bell_g[3], bell_h[3], bell_mix[3], dry;   /* the bell: three resonances that stay where they are */
    float bell_z[2][3][2];
    float hush, hush_step;      /* the fade of AGM_QUIET */
    float tail_l, tail_r;       /* what a voice left behind that had to go at once */

    unsigned note_counter;
    float dc_l_x, dc_l_y, dc_r_x, dc_r_y, dc_coeff;
    bellows_voice voices[BL_MAX_VOICES];
};

static const float bellows_defaults[BELLOWS_ROWS] = { 0.55f, 0.5f, 0.45f, 0.05f, 0.12f, 0.12f, 0.3f, 0.18f, 0.3f, 0.0f, 0.12f, 0.7f, 0.05f, 1150.0f, 0.35f, 0.0f };
static const float bellows_min[BELLOWS_ROWS] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 250.0f, 0, 0 };
static const float bellows_max[BELLOWS_ROWS] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 3500.0f, 1, 1 };

static float bl_clamp(float v, float lo, float hi)
{
    if (!(v == v)) return lo; /* NaN */
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static float bl_finite(float v)
{
    return v > -1.0e9f && v < 1.0e9f ? v : 0.0f;
}

/* One turn of a sine, x from 0 to 1 */
static float bl_sine(float x)
{
    float y;
    x -= 0.5f;
    y = x * (8.0f - 16.0f * fabsf(x));
    return -y * (0.775f + 0.225f * fabsf(y));
}

static void bl_ramp_to(bl_ramp *r, float to, int fresh)
{
    if (fresh) r->now = to;
    r->step = (to - r->now) * (1.0f / BL_STEP);
}

static size_t bellows_size(float rate)
{
    (void)rate;
    return sizeof(struct bellows_state);
}

static void bellows_recompute(struct bellows_state *st)
{
    static const float ratio[3] = { 1.0f, 2.17f, 3.61f }, part[3] = { 1.0f, 0.7f, 0.45f };
    const float sr = st->rate, *r = st->ease;
    const float reed = r[BELLOWS_ROW_REED], bore = r[BELLOWS_ROW_BORE], body = r[BELLOWS_ROW_BODY];
    float t;
    int i;

    t = 0.004f + 0.60f * r[BELLOWS_ROW_ATTACK] * r[BELLOWS_ROW_ATTACK] * r[BELLOWS_ROW_ATTACK];
    st->attack_coeff = 1.0f - expf(-1.0f / (t * sr));
    st->release_time = 0.025f + 2.5f * r[BELLOWS_ROW_RELEASE] * r[BELLOWS_ROW_RELEASE];
    t = 0.002f + 0.35f * r[BELLOWS_ROW_GLIDE] * r[BELLOWS_ROW_GLIDE];
    st->glide_coeff = 1.0f - expf(-(float)BL_STEP / (t * sr));

    st->odd = 0.96f * (1.0f - bore) * (1.0f - bore * bore);     /* a cylinder keeps the odd harmonics, a cone has them all */
    st->reflect = 0.30f + 0.38f * (1.0f - bore) + 0.22f * r[BELLOWS_ROW_NOISE];
    if (st->reflect > 0.86f) st->reflect = 0.86f;
    st->loop_a = bl_clamp(1.0f - expf(-BL_TWO_PI * bl_clamp(900.0f * exp2f(4.6f * r[BELLOWS_ROW_BRIGHT]), 120.0f, 0.42f * sr) / sr), 0.0005f, 0.96f);
    st->bias = 0.10f + 0.55f * reed * bore;
    st->noise = 2.2f * r[BELLOWS_ROW_NOISE] * r[BELLOWS_ROW_NOISE];
    st->air_lp = 1.0f - expf(-BL_TWO_PI * bl_clamp(600.0f * exp2f(3.2f * r[BELLOWS_ROW_BRIGHT]), 60.0f, 0.4f * sr) / sr);
    st->sub = 0.62f * r[BELLOWS_ROW_SUB];
    st->ens = r[BELLOWS_ROW_ENSEMBLE];
    st->detune = exp2f((2.0f + 14.0f * st->ens) / 1200.0f);

    for (i = 0; i < 3; ++i) {
        const float g = tanf(BL_PI * bl_clamp(r[BELLOWS_ROW_BELL] * ratio[i], 60.0f, 0.42f * sr) / sr);
        st->bell_g[i] = g;
        st->bell_h[i] = 1.0f / (1.0f + g * (g + 0.36f));
        st->bell_mix[i] = 0.36f * 3.4f * body * part[i];
    }
    st->dry = 1.0f - 0.62f * body;

    for (i = 0; i < BL_MAX_VOICES; ++i) {
        const float angle = (r[BELLOWS_ROW_SPREAD] * ((i & 1) ? 0.65f : -0.65f) + 1.0f) * (BL_PI * 0.25f);
        st->pan_l[i] = cosf(angle);
        st->pan_r[i] = sinf(angle);
    }
}

static void bl_snap(struct bellows_state *st)
{
    memcpy(st->ease, st->rows, sizeof st->ease);
    bellows_recompute(st);
}

static void bellows_set_rows(void *mem, const float *values)
{
    struct bellows_state *st = (struct bellows_state *)mem;
    int i;
    if (!st || !values) return;
    for (i = 0; i < BELLOWS_ROWS; ++i) st->rows[i] = bl_clamp(values[i], bellows_min[i], bellows_max[i]);
    bl_snap(st);
}

static void bellows_open(void *mem, float rate)
{
    struct bellows_state *st = (struct bellows_state *)mem;
    int i;
    if (!st) return;
    memset(st, 0, sizeof(*st));
    if (!(rate == rate) || rate < 8000.0f || rate > 192000.0f) rate = 48000.0f;
    st->rate = rate;
    st->note_counter = 1u;
    st->chiff_coeff = expf(-(float)BL_STEP / (0.045f * rate));
    st->ease_coeff = 1.0f - expf(-(float)BL_STEP / (0.015f * rate));
    st->follow = 1.0f - expf(-1.0f / (0.120f * rate));
    st->quick = 1.0f - expf(-1.0f / (0.012f * rate));
    st->tail_coeff = expf(-1.0f / (0.002f * rate));
    st->dc_coeff = expf(-BL_TWO_PI * 12.0f / rate);
    for (i = 0; i < BL_MAX_VOICES; ++i) {
        st->voices[i].id = -1;
        st->voices[i].key = 60;
    }
    bellows_set_rows(st, bellows_defaults);
}

static void bellows_knob(void *mem, int index, float value)
{
    struct bellows_state *st = (struct bellows_state *)mem;
    if (!st || index < 0 || index >= BELLOWS_ROWS) return;
    st->rows[index] = bl_clamp(value, bellows_min[index], bellows_max[index]);
}

static bellows_voice *bl_find_voice(struct bellows_state *st, int id)
{
    int i;
    for (i = 0; i < BL_MAX_VOICES; ++i)
        if (st->voices[i].active && st->voices[i].id == id) return &st->voices[i];
    return 0;
}

static float bl_random(unsigned *rng)
{
    *rng = *rng * 1664525u + 1013904223u;
    return (float)(*rng >> 8) * (1.0f / 8388608.0f) - 1.0f;
}

static void bl_leave(struct bellows_state *st, bellows_voice *v)
{
    if (!v->active) return;
    st->tail_l += v->last_l;
    st->tail_r += v->last_r;
}

static void bellows_note_on(void *mem, int id, int key, float strike)
{
    struct bellows_state *st = (struct bellows_state *)mem;
    bellows_voice *v = 0;
    int i;

    if (!st) return;
    if (key < 0) key = 0;
    if (key > 127) key = 127;
    strike = bl_clamp(strike, 0.0f, 1.0f);

    v = bl_find_voice(st, id);
    for (i = 0; i < BL_MAX_VOICES && !v; ++i)
        if (!st->voices[i].active) v = &st->voices[i];
    if (!v) {
        /* All 24 sound: the quietest goes, a note still held last. */
        float best = 4.0f;
        for (i = 0; i < BL_MAX_VOICES; ++i) {
            float e = st->voices[i].env + (st->voices[i].held ? 2.0f : 0.0f);
            if (e < best) {
                best = e;
                v = &st->voices[i];
            }
        }
        if (!v) v = &st->voices[0];
    }
    bl_leave(st, v);
    memset(v, 0, sizeof(*v));
    v->active = 1;
    v->held = 1;
    v->id = id;
    v->key = key;
    v->base_freq = bl_clamp(440.0f * exp2f(((float)key - 69.0f) / 12.0f), 8.0f, 0.45f * st->rate);
    v->force = strike;
    v->amp = exp2f(3.0f * (strike - 0.8f));
    v->chiff = 0.25f + 0.75f * strike;
    v->power = 0.12f;
    v->young = (int)(0.07f * st->rate);
    v->release_coeff = 1.0f - expf(-1.0f / (st->release_time * st->rate));
    v->rng = 0x9e3779b9u ^ ((unsigned)id * 2654435761u) ^ ((unsigned)key * 40503u) ^ (++st->note_counter * 2246822519u);
    v->slow_rng = v->rng ^ 0x5bd1e995u;
    v->vib_ph = 0.5f + 0.5f * bl_random(&v->slow_rng);
    v->growl_ph = 0.5f + 0.5f * bl_random(&v->slow_rng);
    v->ph2 = 0.5f + 0.5f * bl_random(&v->slow_rng);
}

static void bellows_note_off(void *mem, int id, float lift)
{
    struct bellows_state *st = (struct bellows_state *)mem;
    bellows_voice *v = st ? bl_find_voice(st, id) : 0;
    float t;
    if (!v) return;
    v->held = 0;
    t = st->release_time * (1.25f - 0.75f * bl_clamp(lift, 0.0f, 1.0f));
    if (t < 0.005f) t = 0.005f;
    v->release_coeff = 1.0f - expf(-1.0f / (t * st->rate));
}

static void bellows_bend(void *mem, int id, float semitones)
{
    bellows_voice *v = mem ? bl_find_voice((struct bellows_state *)mem, id) : 0;
    if (v && semitones == semitones) v->bend_target = bl_clamp(semitones, -240.0f, 240.0f);
}

static void bellows_press(void *mem, int id, float press)
{
    bellows_voice *v = mem ? bl_find_voice((struct bellows_state *)mem, id) : 0;
    if (v) v->press_target = bl_clamp(press, 0.0f, 1.0f);
}

static void bellows_slide(void *mem, int id, float slide)
{
    bellows_voice *v = mem ? bl_find_voice((struct bellows_state *)mem, id) : 0;
    if (v) v->slide_target = bl_clamp(slide, -1.0f, 1.0f);
}

static void bellows_quiet(void *mem)
{
    struct bellows_state *st = (struct bellows_state *)mem;
    int i;
    if (!st) return;
    for (i = 0; i < BL_MAX_VOICES; ++i) {
        st->voices[i].id = -1;
        st->voices[i].doomed = 1;
        if (!st->started) st->voices[i].active = 0;
    }
    if (st->started && st->hush_step == 0.0f) {
        st->hush = 1.0f;
        st->hush_step = 1.0f / (0.006f * st->rate);
    }
    memcpy(st->ease, st->rows, sizeof st->ease);
    bellows_recompute(st);
}

/* Once per 32 frames: where this voice's pitch, tone and level are going */
static void bl_control(struct bellows_state *st, bellows_voice *v)
{
    const float *r = st->ease, sr = st->rate;
    const int fresh = v->tone.now <= 0.0f;
    const float vib = r[BELLOWS_ROW_VIBRATO], growl = r[BELLOWS_ROW_GROWL], breath = r[BELLOWS_ROW_BREATH], reed = r[BELLOWS_ROW_REED];
    float wave, freq, oct, tone, push, a, w, rough;

    v->bend_cur += fresh ? v->bend_target : st->glide_coeff * (v->bend_target - v->bend_cur);
    v->press_cur += st->glide_coeff * (v->press_target - v->press_cur);
    v->slide_cur += fresh ? v->slide_target : st->glide_coeff * (v->slide_target - v->slide_cur);

    v->drift_to += 0.02f * (3.0f * bl_random(&v->slow_rng) - v->drift_to);
    v->drift += 0.01f * (v->drift_to - v->drift) * (48000.0f / sr);
    v->vib_in += (1.0f - v->vib_in) * (float)BL_STEP / (0.45f * sr);        /* the vibrato comes in as the note settles */
    wave = bl_sine(v->vib_ph) * v->vib_in * vib;
    v->vib_ph += (4.6f + 1.4f * vib + 0.5f * v->drift) * (float)BL_STEP / sr;
    if (v->vib_ph >= 1.0f) v->vib_ph -= 1.0f;

    freq = bl_clamp(v->base_freq * exp2f((v->bend_cur + 0.38f * wave + 0.06f * v->drift - 0.12f * v->chiff * reed) * (1.0f / 12.0f)), 8.0f, 0.45f * sr);
    bl_ramp_to(&v->inc, freq / sr, fresh);

    rough = growl * (0.35f + 0.65f * v->press_cur) + 0.35f * growl * growl;
    rough = bl_clamp(rough, 0.0f, 1.0f) * bl_sine(v->growl_ph);
    v->growl_ph += (31.0f + 26.0f * growl + 6.0f * v->drift) * (float)BL_STEP / sr;
    if (v->growl_ph >= 1.0f) v->growl_ph -= 1.0f;

    /* The tone in octaves: the knob, the strike, the press (it overblows), the slide (it opens the mouth), the breath's rise */
    push = 0.45f * breath + 0.55f * v->force;
    oct = 5.3f * r[BELLOWS_ROW_BRIGHT] + 5.2f * (push - 0.7f) + 1.3f * v->press_cur + 1.5f * v->slide_cur
        + 0.35f * wave + 0.5f * rough + 0.25f * v->drift + 0.9f * v->chiff * v->force - 1.3f * (1.0f - v->env) * (v->held ? 1.0f : 0.6f);
    tone = bl_clamp(210.0f * exp2f(oct) * sqrtf(freq * (1.0f / 261.6f)), 40.0f, 0.40f * sr);
    bl_ramp_to(&v->tone, 1.0f - expf(-BL_TWO_PI * tone / sr), fresh);
    /* Above two octaves the partials gain on the ground tone as well */
    a = oct - 1.6f;
    bl_ramp_to(&v->edge, a > 0.0f ? (a > 5.0f ? 5.0f : a) * (0.25f + 0.22f * a) : 0.0f, fresh);
    a = tone / (tone + freq);           /* a reed that hardly opens lets little air through */
    bl_ramp_to(&v->air, st->noise * 2.4f * a * a * (0.1f + 1.3f * push * push + 0.5f * v->press_cur), fresh);
    bl_ramp_to(&v->drive, (0.35f + 5.5f * reed * reed) * (0.4f + 0.75f * push + 0.8f * v->press_cur), fresh);
    bl_ramp_to(&v->mod, 1.0f + 0.62f * rough + 0.22f * wave + 0.05f * v->drift, fresh);
    bl_ramp_to(&v->gain, v->amp * exp2f(0.75f * v->press_cur + 0.5f * (breath - 0.55f)) * 0.066f * powf(261.6f / bl_clamp(freq, 60.0f, 2000.0f), 0.42f) * (0.25f + 0.75f * r[BELLOWS_ROW_LEVEL]), fresh);

    /* The bore turns the wave over, so half a period runs through it. Its filter's own delay counts. */
    w = BL_TWO_PI * freq / sr;
    a = st->loop_a;
    v->comp = atan2f((1.0f - a) * sinf(w), 1.0f - (1.0f - a) * cosf(w)) / w;
    bl_ramp_to(&v->len, bl_clamp(0.5f * sr / freq - v->comp, 1.0f, (float)(BL_MAX_DELAY - 4)), fresh);
    v->chiff *= st->chiff_coeff;
}

/* A saw from 1 to -1 with its corner rounded over two samples */
static float bl_saw(float ph, float inc)
{
    float y = 1.0f - 2.0f * ph;
    if (ph < inc) { const float t = ph / inc; y += t + t - t * t - 1.0f; }
    else if (ph > 1.0f - inc) { const float t = (ph - 1.0f) / inc; y += t * t + t + t + 1.0f; }
    return y;
}

/* The reed's wave. Taking away the same saw half a period on leaves the odd harmonics. */
static float bl_reed(float ph, float inc, float odd)
{
    float y = bl_saw(ph, inc);
    if (odd > 0.001f) {
        const float half = ph < 0.5f ? ph + 0.5f : ph - 0.5f;
        y -= odd * bl_saw(half, inc);
    }
    return y;
}

static void bl_voice(struct bellows_state *st, bellows_voice *v, int vi, float *mix_l, float *mix_r)
{
    const float pan_l = st->pan_l[vi], pan_r = st->pan_r[vi], ens = st->ens, reflect = st->reflect, bias = st->bias;
    int s;
    for (s = 0; s < BL_STEP; ++s) {
        float x, side = 0.0f, a, u, d, y, rp, frac, back, g;
        int i0;

        if (v->held) v->env += st->attack_coeff * (1.0f - v->env);
        else {
            v->env -= v->release_coeff * v->env;
            if (v->env < 0.00003f) {
                v->active = 0;
                v->id = -1;
                return;
            }
        }
        v->inc.now += v->inc.step;
        v->tone.now += v->tone.step;
        v->drive.now += v->drive.step;
        v->mod.now += v->mod.step;
        v->len.now += v->len.step;
        v->gain.now += v->gain.step;
        v->edge.now += v->edge.step;
        v->air.now += v->air.step;
        a = v->tone.now;

        v->ph += v->inc.now;
        if (v->ph >= 1.0f) v->ph -= 1.0f;
        x = bl_reed(v->ph, v->inc.now, st->odd);
        if (ens > 0.001f) {
            const float inc = v->inc.now * st->detune, z = bl_reed(v->ph2, inc, st->odd);
            v->ph2 += inc;
            if (v->ph2 >= 1.0f) v->ph2 -= 1.0f;
            v->side[0] += a * (ens * 0.6f * (x - z) - v->side[0]);
            v->side[1] += a * (v->side[0] - v->side[1]);
            side = v->side[1];
            x += ens * 0.8f * z;
        }
        v->lp[0] += a * (x - v->lp[0]);
        v->lp[1] += a * (v->lp[0] - v->lp[1]);

        /* The reed shuts: one side of the wave is squeezed sooner than the other */
        d = v->lp[1] * v->drive.now + bias;
        x = d / (1.0f + fabsf(d)) - bias / (1.0f + bias);

        v->edge_z += 9.0f * v->inc.now / (1.0f + 9.0f * v->inc.now) * (x - v->edge_z);
        x += v->edge.now * (x - v->edge_z);

        /* Air: it blows while the reed is open, and hardest at the tongue */
        u = bl_random(&v->rng);
        v->air_z += st->air_lp * (u - v->air_z);
        x += v->air_z * (v->air.now * (0.45f + 0.55f * v->ph) + 0.5f * v->chiff * (0.25f + st->noise));

        rp = (float)v->pos - v->len.now;
        if (rp < 0.0f) rp += (float)BL_MAX_DELAY;
        i0 = (int)rp;
        frac = rp - (float)i0;
        i0 &= BL_MAX_DELAY - 1;
        back = v->line[i0] + frac * (v->line[(i0 + 1) & (BL_MAX_DELAY - 1)] - v->line[i0]);
        v->bore_z += st->loop_a * (back - v->bore_z);
        y = x - reflect * v->bore_z;
        v->line[v->pos] = y;
        v->pos = (v->pos + 1) & (BL_MAX_DELAY - 1);

        /* Whatever the knobs make of it, a voice has one loudness; strike, press and breath set it below */
        v->power += (v->young > 0 ? st->quick : st->follow) * (y * y + 0.5f * side * side - v->power);
        if (v->young > 0) --v->young;
        g = v->gain.now * v->mod.now * v->env;
        y *= g / sqrtf(v->power + 1.0e-4f);
        side *= g / sqrtf(v->power + 1.0e-4f);
        if (st->sub > 0.0f) {
            v->sub_ph += 0.5f * v->inc.now;
            if (v->sub_ph >= 1.0f) v->sub_ph -= 1.0f;
            y += st->sub * g * bl_sine(v->sub_ph);
        }
        v->last_l = y * pan_l * 1.4142f + side;
        v->last_r = y * pan_r * 1.4142f - side;
        mix_l[s] += v->last_l;
        mix_r[s] += v->last_r;
    }
}

static float bl_bell(struct bellows_state *st, int ch, float x)
{
    float y = st->dry * x;
    int i;
    for (i = 0; i < 3; ++i) {
        float *z = st->bell_z[ch][i];
        const float g = st->bell_g[i], hp = (x - (g + 0.36f) * z[0] - z[1]) * st->bell_h[i], bp = g * hp + z[0], lp = g * bp + z[1];
        z[0] = g * hp + bp;
        z[1] = g * bp + lp;
        y += st->bell_mix[i] * bp;
    }
    return y;
}

static void bellows_render(void *mem, float *out_l, float *out_r, int frames)
{
    struct bellows_state *st = (struct bellows_state *)mem;
    int done, s, vi, i;
    if (!st || !out_l || !out_r) return;
    if (!st->started) {
        st->started = 1;
        bl_snap(st);
    }
    for (done = 0; done + BL_STEP <= frames; done += BL_STEP) {
        float mix_l[BL_STEP] = { 0 }, mix_r[BL_STEP] = { 0 };
        int moved = 0;
        for (i = 0; i < BELLOWS_ROWS; ++i) if (st->ease[i] != st->rows[i]) {
            const float gap = st->rows[i] - st->ease[i];
            if (fabsf(gap) < 1.0e-5f * bellows_max[i]) st->ease[i] = st->rows[i];
            else st->ease[i] += st->ease_coeff * gap;
            moved = 1;
        }
        /* the wave's own loudness changes with these: the follower is quick while they move */
        if (st->ease[BELLOWS_ROW_BORE] != st->rows[BELLOWS_ROW_BORE] || st->ease[BELLOWS_ROW_BRIGHT] != st->rows[BELLOWS_ROW_BRIGHT]
            || st->ease[BELLOWS_ROW_REED] != st->rows[BELLOWS_ROW_REED])
            for (i = 0; i < BL_MAX_VOICES; ++i) if (st->voices[i].young < (int)(0.02f * st->rate)) st->voices[i].young = (int)(0.02f * st->rate);
        if (moved) bellows_recompute(st);
        for (vi = 0; vi < BL_MAX_VOICES; ++vi) {
            bellows_voice *v = &st->voices[vi];
            if (!v->active) continue;
            bl_control(st, v);
            bl_voice(st, v, vi, mix_l, mix_r);
        }
        for (s = 0; s < BL_STEP; ++s) {
            const float xl = bl_finite(mix_l[s] + st->tail_l), xr = bl_finite(mix_r[s] + st->tail_r);
            float yl = xl - st->dc_l_x + st->dc_coeff * st->dc_l_y, yr = xr - st->dc_r_x + st->dc_coeff * st->dc_r_y;
            st->tail_l *= st->tail_coeff;
            st->tail_r *= st->tail_coeff;
            st->dc_l_x = xl;
            st->dc_l_y = yl;
            st->dc_r_x = xr;
            st->dc_r_y = yr;
            yl = bl_bell(st, 0, yl);
            yr = bl_bell(st, 1, yr);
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
            memset(st->bell_z, 0, sizeof st->bell_z);
            for (vi = 0; vi < BL_MAX_VOICES; ++vi) if (st->voices[vi].doomed) st->voices[vi].active = 0;
        }
    }
}
