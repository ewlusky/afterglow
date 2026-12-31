/* What the face shows of the sound, beside the wave of scope.h: how far the folds stand open, the light in them,
 * which reeds swing, and the air. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#define FACE_SHUT 65            /* how far the folds are pushed together: 0 open, 1 shut */
#define FACE_LIGHT 66           /* the light inside them */
#define FACE_REEDS 67           /* 15 numbers: the white keys from C3 to C5 */
#define FACE_AIR 82
typedef struct { float stroke, light, air, reed[15]; int known; } face;

static float face_walk(float now, float to, float up, float down) { return now + (to > now ? up : down) * (to - now); }

static int face_reed(int key)   /* the drawn reed nearest to a key; keys above and below come back by octaves */
{
    static const int keys[15] = { 48, 50, 52, 53, 55, 57, 59, 60, 62, 64, 65, 67, 69, 71, 72 };
    int i, best = 0;
    while (key > 73) key -= 12;
    while (key < 47) key += 12;
    for (i = 1; i < 15; ++i) {
        const int a = keys[i] - key, b = keys[best] - key;
        if (a * a < b * b) best = i;
    }
    return best;
}

static void face_draw(face *f, const struct bellows_state *st, int frames, float *view)
{
    const float *r = st->ease, time = (float)frames / st->rate, up = 1.0f - expf(-time / 0.012f), down = 1.0f - expf(-time / 0.09f);
    float reed[15] = { 0 }, light = 0.0f, air = 0.0f;
    int i, k;
    if (!f->known) { f->known = 1; f->stroke = 0.12f; }
    for (i = 0; i < BL_MAX_VOICES; ++i) {
        const bellows_voice *v = &st->voices[i];
        const float g = 10.0f * v->gain.now * v->env * v->mod.now;       /* the growl and the vibrato are in it */
        if (!v->active) continue;
        k = face_reed(v->key);
        if (g > reed[k]) reed[k] = g;
        light += g * g;
        air += g * v->air.now;
    }
    light = sqrtf(light);
    /* The folds go out and in as long as something sounds, faster with more breath, and stay where they are in silence */
    f->stroke += time * (light / (1.0f + light)) * (0.16f + 0.5f * r[BELLOWS_ROW_BREATH]);
    f->stroke -= floorf(f->stroke);
    f->light = face_walk(f->light, light / sqrtf(1.0f + light * light), up, down);
    f->air = face_walk(f->air, air / (0.12f + air), up, down);
    view[FACE_SHUT] = bl_clamp(0.5f - 0.5f * bl_sine(f->stroke), 0.0f, 1.0f);
    view[FACE_LIGHT] = f->light;
    for (i = 0; i < 15; ++i) {
        f->reed[i] = face_walk(f->reed[i], reed[i] / sqrtf(1.0f + reed[i] * reed[i]), up, down);
        view[FACE_REEDS + i] = f->reed[i];
    }
    view[FACE_AIR] = f->air;
}
