/* What the face shows of the sound, beside the wave of scope.h: which of the 48 crystals ring, how the mouth
 * stands, the breath and the light behind it. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#define FACE_CRYSTALS 65        /* 48 numbers: a sixth of an octave each, from 55 Hz to 14 kHz */
#define FACE_MOUTH 113          /* 13 numbers: the shapes from oo to ee. The one it has is 1, the next one as far as it has gone there */
#define FACE_BREATH 126
#define FACE_LIGHT 127
#define FACE_SHAPES 13
typedef struct { float ring[48], mouth, breath, light; int known; } face;

static float face_walk(float now, float to, float up, float down) { return now + (to > now ? up : down) * (to - now); }

static void face_draw(face *f, const struct prism_state *st, int frames, float *view)
{
    const float *r = st->rows_s, time = (float)frames / st->rate, up = 1.0f - expf(-time / 0.012f), down = 1.0f - expf(-time / 0.110f);
    const float power = 1.0f + 0.36f * r[PRISM_ROW_STRETCH] * r[PRISM_ROW_STRETCH];
    float sum[48] = { 0 }, weight = 0.0f, mouth = 0.0f, breath = 0.0f, light = 0.0f, part;
    int i, m, at;
    for (i = 0; i < PR_VOICES; ++i) {
        const prism_voice *v = &st->voices[i];
        const float g = v->env * v->gain.now;
        float low;
        if (!v->active || g < 1.0e-5f) continue;
        low = 6.0f * (log2f(v->base_freq * (1.0f / 55.0f)) + v->bend_cur * (1.0f / 12.0f)) - 0.25f;   /* a key lies nearer to one crystal than to the next */
        for (m = 0; m < PR_MODES; ++m) {
            const float a = g * (v->hl[m] + v->hr[m]), p = pr_clamp(low + 6.0f * power * st->number[m], 0.0f, 46.999f);
            at = (int)p;
            part = pr_clamp(2.0f * (p - (float)at) - 0.5f, 0.0f, 1.0f);
            sum[at] += a * a * (1.0f - part);
            sum[at + 1] += a * a * part;
        }
        weight += g;
        mouth += g * pr_clamp(r[PRISM_ROW_FORMANT] + 0.38f * v->slide_cur + 0.12f * v->press_cur, 0.0f, 1.0f);
        breath += g * v->air.now;
        light += g * g;
    }
    mouth = 12.0f * (weight > 0.0f ? mouth / weight : r[PRISM_ROW_FORMANT]);
    if (!f->known) { f->mouth = mouth; f->known = 1; }
    f->mouth += (1.0f - expf(-time / 0.035f)) * (mouth - f->mouth);
    for (i = 0; i < 48; ++i) {
        /* the high ones are weak and still heard, so they get more light */
        const float a = sqrtf(sum[i]) * (4.5f + 0.42f * (float)i);
        f->ring[i] = face_walk(f->ring[i], a / sqrtf(1.0f + a * a), up, down);
        view[FACE_CRYSTALS + i] = f->ring[i];
    }
    at = (int)f->mouth;
    if (at > FACE_SHAPES - 2) at = FACE_SHAPES - 2;
    if (at < 0) at = 0;
    view[FACE_MOUTH + at] = 1.0f;
    view[FACE_MOUTH + at + 1] = pr_clamp(f->mouth - (float)at, 0.0f, 1.0f);
    breath *= 8.0f;
    light = 11.0f * sqrtf(light);
    f->breath = face_walk(f->breath, breath / (1.0f + breath), up, down);
    f->light = face_walk(f->light, light / sqrtf(1.0f + light * light), up, down);
    view[FACE_BREATH] = f->breath;
    view[FACE_LIGHT] = f->light;
}
