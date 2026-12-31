/* What the face shows: about 11 ms of the sound, from where it rises through the middle, so that a
 * steady note stands still; and how loud it is. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#define SCOPE_KEPT 256          /* each the middle of 4 frames */
typedef struct { float x[SCOPE_KEPT]; int at; } scope;

static void scope_draw(scope *s, const float *l, const float *r, int frames, float *view)
{
    float peak = 0.0f;
    int i, start = 0;
    for (i = 0; i + 4 <= frames; i += 4) {
        s->x[s->at] = 0.125f * (l[i] + l[i + 1] + l[i + 2] + l[i + 3] + r[i] + r[i + 1] + r[i + 2] + r[i + 3]);
        s->at = (s->at + 1) % SCOPE_KEPT;
    }
#define SCOPE_X(n) s->x[(s->at + (n)) % SCOPE_KEPT]
    for (i = 1; i < SCOPE_KEPT - 126 && !start; ++i)
        if (SCOPE_X(i - 1) < 0.0f && SCOPE_X(i) >= 0.0f) start = i;
    for (i = 0; i < 64; ++i) {
        float v = 4.0f * SCOPE_X(start + 2 * i);
        view[i] = 0.5f + 0.5f * v / (1.0f + fabsf(v));
    }
    for (i = 0; i < SCOPE_KEPT; ++i) if (fabsf(s->x[i]) > peak) peak = fabsf(s->x[i]);
    view[64] = peak > 0.25f ? 1.0f : 4.0f * peak;
    for (i = 65; i < AGM_VIEW; ++i) view[i] = 0.0f;
#undef SCOPE_X
}
