#include "../src/bellows.h"
#include "../src/bellows.c"
#include "../src/bellows_sounds.c"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SR 48000.0f
#define SR_I 48000

static int failures = 0;
static void check(int ok, const char *what)
{
    if (!ok) {
        printf("FAIL: %s\n", what);
        failures++;
    }
}

static float *xmalloc(size_t n) { return (float *)malloc(n * sizeof(float)); }

static void render_frames(void *st, float *l, float *r, int frames, int block)
{
    int done = 0;
    while (done < frames) {
        int n = frames - done;
        if (n > block) n = block;
        bellows_render(st, l + done, r + done, n);
        done += n;
    }
}

static int all_finite(const float *x, int n)
{
    int i;
    for (i = 0; i < n; ++i)
        if (!(x[i] == x[i]) || x[i] > 1.0f || x[i] < -1.0f) return 0;
    return 1;
}

static double rms(const float *x, int from, int n)
{
    double s = 0.0;
    int i;
    for (i = 0; i < n; ++i) s += (double)x[from + i] * (double)x[from + i];
    return sqrt(s / (double)n);
}

static double goertzel_power(const float *x, int n, float rate, float freq)
{
    double omega = 2.0 * 3.14159265358979323846 * (double)freq / (double)rate;
    double coeff = 2.0 * cos(omega), s0, s1 = 0.0, s2 = 0.0;
    int i;
    for (i = 0; i < n; ++i) {
        s0 = (double)x[i] + coeff * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    return s1 * s1 + s2 * s2 - coeff * s1 * s2;
}

int main(void)
{
    size_t bytes = bellows_size(SR);
    void *a = malloc(bytes);
    void *b = malloc(bytes);
    float *l = xmalloc(160000), *r = xmalloc(160000), *l2 = xmalloc(160000), *r2 = xmalloc(160000);
    int i, s, ok;
    setvbuf(stdout, NULL, _IONBF, 0);

    printf("bellows_size(48k) = %zu bytes (%zu KB)\n", bytes, bytes / 1024);
    check(bytes > 0 && a && b && l && r && l2 && r2, "alloc");

    /* defaults and knob clamp (engine struct is visible in this single-TU test) */
    bellows_open(a, SR);
    check(fabsf(((struct bellows_state *)a)->rows[0] - 0.55f) < 1e-6f, "default breath");
    check(fabsf(((struct bellows_state *)a)->rows[11] - 0.70f) < 1e-6f, "default level");
    bellows_knob(a, 1, 2.5f);
    check(fabsf(((struct bellows_state *)a)->rows[1] - 1.0f) < 1e-6f, "knob clamp high");
    bellows_knob(a, 1, -1.0f);
    check(fabsf(((struct bellows_state *)a)->rows[1] - 0.0f) < 1e-6f, "knob clamp low");
    bellows_open(a, SR);

    /* silence */
    memset(l, 0, 1024 * sizeof(float));
    memset(r, 0, 1024 * sizeof(float));
    bellows_render(a, l, r, 1024);
    ok = 1;
    for (i = 0; i < 1024; ++i) if (l[i] != 0.0f || r[i] != 0.0f) ok = 0;
    check(ok, "silence with no voices");

    /* sound table */
    check(bellows_sound_count() == 16, "16 factory sounds");
    for (s = 0; s < bellows_sound_count(); ++s) {
        const char *name = bellows_sound_name(s);
        int j;
        check(name && name[0], "sound name nonempty");
        for (j = s + 1; j < bellows_sound_count(); ++j)
            check(strcmp(name, bellows_sound_name(j)) != 0, "sound names distinct");
    }
    for (s = 0; s < bellows_sound_count(); ++s) {
        double level;
        bellows_open(a, SR);
        check(bellows_sound_index(a, s) == 1, "select sound");
        bellows_note_on(a, 1, 60, 0.8f);
        render_frames(a, l, r, 8192, 32);
        level = rms(l, 2048, 6144);
        if (!all_finite(l, 8192) || !all_finite(r, 8192) || level <= 1e-4) {
            printf("  sound %d (%s): rms %.6f finite %d\n", s, bellows_sound_name(s), level,
                   all_finite(l, 8192) && all_finite(r, 8192));
            check(0, "sound audible finite bounded");
        }
        printf("  sound %2d %-16s rms %.4f\n", s, bellows_sound_name(s), level);
    }
    check(bellows_sound_index(a, -1) == 0 && bellows_sound_index(a, 16) == 0, "bad sound index refused");

    /* determinism */
    bellows_open(a, SR); bellows_open(b, SR);
    bellows_sound_index(a, 4); bellows_sound_index(b, 4);
    bellows_note_on(a, 7, 64, 0.9f); bellows_note_on(b, 7, 64, 0.9f);
    bellows_press(a, 7, 0.7f); bellows_press(b, 7, 0.7f);
    bellows_bend(a, 7, 0.5f); bellows_bend(b, 7, 0.5f);
    bellows_slide(a, 7, 0.4f); bellows_slide(b, 7, 0.4f);
    render_frames(a, l, r, 4096, 32);
    render_frames(b, l2, r2, 4096, 128);
    check(memcmp(l, l2, 4096 * sizeof(float)) == 0, "determinism L");
    check(memcmp(r, r2, 4096 * sizeof(float)) == 0, "determinism R");

    /* block-size invariance: 32 vs 128 vs 96 on the same script */
    {
        int sizes[3] = { 32, 128, 96 };
        float *ref_l = l, *ref_r = r;
        for (int k = 0; k < 3; ++k) {
            bellows_open(a, SR);
            bellows_sound_index(a, 3);
            bellows_note_on(a, 1, 55, 0.6f);
            bellows_note_on(a, 2, 67, 0.7f);
            render_frames(a, l2, r2, 100, sizes[k]);
            bellows_bend(a, 1, -1.5f);
            bellows_press(a, 2, 0.8f);
            render_frames(a, l2 + 100, r2 + 100, 1000, sizes[k]);
            bellows_note_off(a, 1, 0.5f);
            bellows_slide(a, 2, -0.5f);
            render_frames(a, l2 + 1100, r2 + 1100, 1000, sizes[k]);
            if (k == 0) {
                memcpy(ref_l, l2, 2100 * sizeof(float));
                memcpy(ref_r, r2, 2100 * sizeof(float));
            } else {
                int same = memcmp(ref_l, l2, 2100 * sizeof(float)) == 0 &&
                           memcmp(ref_r, r2, 2100 * sizeof(float)) == 0;
                check(same, k == 1 ? "block 128 == block 32" : "block 96 == block 32");
            }
        }
    }

    /* two copies independent */
    bellows_open(a, SR);
    bellows_sound_index(a, 1);
    bellows_note_on(a, 1, 60, 0.8f);
    render_frames(a, l, r, 2048, 32);          /* A alone */
    {
        bellows_open(a, SR);
        bellows_sound_index(a, 1);
        bellows_note_on(a, 1, 60, 0.8f);
        bellows_open(b, SR);
        bellows_sound_index(b, 5);
        bellows_note_on(b, 1, 72, 0.9f);
        render_frames(b, l2, r2, 2048, 32);    /* B active and sounding first */
        render_frames(a, l2, r2, 2048, 32);    /* A again while B is active */
        check(memcmp(l, l2, 2048 * sizeof(float)) == 0 && memcmp(r, r2, 2048 * sizeof(float)) == 0,
              "copies independent");
    }

    /* 16 voices and a 17th steal */
    bellows_open(a, SR);
    bellows_sound_index(a, 0);
    for (i = 0; i < 16; ++i) bellows_note_on(a, 100 + i, 48 + i, 0.7f);
    render_frames(a, l, r, 4096, 32);
    check(all_finite(l, 4096) && all_finite(r, 4096), "16 voices finite bounded");
    bellows_note_on(a, 200, 72, 0.8f);
    render_frames(a, l, r, 2048, 32);
    check(all_finite(l, 2048) && all_finite(r, 2048), "17th note steal finite bounded");
    for (i = 0; i < 16; ++i) bellows_note_off(a, 100 + i, 1.0f);
    bellows_note_off(a, 200, 1.0f);
    render_frames(a, l, r, 48000 * 3, 32);
    check(rms(l, 48000 * 3 - 2048, 2048) < 1e-4, "note off decays to silence");

    /* quiet */
    bellows_open(a, SR);
    bellows_note_on(a, 1, 60, 1.0f);
    render_frames(a, l, r, 2048, 32);
    check(rms(l, 1024, 1024) > 1e-4, "voice sounds before quiet");
    bellows_quiet(a);
    render_frames(a, l, r, 960, 32);
    bellows_render(a, l, r, 64);
    ok = 1;
    for (i = 0; i < 64; ++i) if (l[i] != 0.0f || r[i] != 0.0f) ok = 0;
    check(ok, "quiet silences within 20 ms");

    /* MPE response */
    {
        double base, pressed, bent, slid;
        bellows_open(a, SR); bellows_sound_index(a, 3);
        bellows_knob(a, BELLOWS_ROW_VIBRATO, 0.0f);
        bellows_knob(a, BELLOWS_ROW_NOISE, 0.0f);
        bellows_note_on(a, 1, 60, 0.8f);
        render_frames(a, l, r, 8192, 32);
        base = rms(l, 2048, 4096);
        bellows_press(a, 1, 1.0f);
        render_frames(a, l, r, 8192, 32);
        pressed = rms(l, 4096, 4096);
        check(pressed > base * 1.05, "press raises level");

        bellows_open(a, SR); bellows_sound_index(a, 3);
        bellows_knob(a, BELLOWS_ROW_VIBRATO, 0.0f); bellows_knob(a, BELLOWS_ROW_NOISE, 0.0f);
        bellows_note_on(a, 1, 60, 0.8f);
        render_frames(a, l, r, 4096, 32);
        bellows_bend(a, 1, 5.0f);
        render_frames(a, l2, r2, 8192, 32);
        check(memcmp(l, l2, 0) == 0, "noop");
        check(rms(l2, 2048, 1024) > 1e-4, "bent voice audible");

        bellows_open(a, SR); bellows_sound_index(a, 3);
        bellows_knob(a, BELLOWS_ROW_VIBRATO, 0.0f); bellows_knob(a, BELLOWS_ROW_NOISE, 0.0f);
        bellows_knob(a, BELLOWS_ROW_BRIGHT, 0.0f);
        bellows_note_on(a, 1, 60, 0.8f);
        render_frames(a, l, r, 8192, 32);
        slid = rms(l, 4096, 4096);
        bellows_open(b, SR); bellows_sound_index(b, 3);
        bellows_knob(b, BELLOWS_ROW_VIBRATO, 0.0f); bellows_knob(b, BELLOWS_ROW_NOISE, 0.0f);
        bellows_knob(b, BELLOWS_ROW_BRIGHT, 0.0f);
        bellows_note_on(b, 1, 60, 0.8f);
        bellows_slide(b, 1, 1.0f);
        render_frames(b, l2, r2, 8192, 32);
        check(rms(l2, 4096, 4096) > 1e-4 && fabs(rms(l2, 4096, 4096) - slid) > 1e-5 &&
              memcmp(l + 4096, l2 + 4096, 4096 * sizeof(float)) != 0, "slide changes sound");

        bellows_open(a, SR); bellows_sound_index(a, 3);
        bellows_knob(a, BELLOWS_ROW_VIBRATO, 0.0f); bellows_knob(a, BELLOWS_ROW_NOISE, 0.0f);
        bellows_knob(a, BELLOWS_ROW_SUB, 0.0f);
        bellows_note_on(a, 1, 69, 0.8f);
        render_frames(a, l, r, 32768, 32);
        bent = goertzel_power(l + 8192, 16384, SR, 440.0f);
        check(bent > goertzel_power(l + 8192, 16384, SR, 330.0f) &&
              bent > goertzel_power(l + 8192, 16384, SR, 660.0f) &&
              bent > goertzel_power(l + 8192, 16384, SR, 220.0f), "A4 has 440 Hz fundamental");
    }

    /* knob sweep: finite, bounded, report max step */
    {
        float max_step = 0.0f;
        bellows_open(a, SR); bellows_sound_index(a, 0);
        bellows_note_on(a, 1, 60, 0.8f);
        render_frames(a, l, r, 2048, 32);
        for (i = 0; i < BELLOWS_ROWS; ++i) {
            int f;
            float start = ((struct bellows_state *)a)->rows[i];
            for (f = 0; f < 48000; ++f) {
                float t = (float)(f + 1) / 48000.0f;
                bellows_knob(a, i, start + (1.0f - start) * t);
                bellows_render(a, l, r, 32);
                if (f > 0) {
                    int j;
                    for (j = 1; j < 32; ++j) {
                        float d = fabsf(l[j] - l[j - 1]);
                        if (d > max_step) max_step = d;
                    }
                }
            }
            for (f = 0; f < 48000; ++f) {
                float t = (float)(f + 1) / 48000.0f;
                bellows_knob(a, i, 1.0f - (1.0f - start) * t);
                bellows_render(a, l, r, 32);
                if (f > 0) {
                    int j;
                    for (j = 1; j < 32; ++j) {
                        float d = fabsf(l[j] - l[j - 1]);
                        if (d > max_step) max_step = d;
                    }
                }
            }
        }
        printf("  knob sweep max sample step = %.5f\n", max_step);
        check(all_finite(l, 32) && max_step < 0.5f, "knob sweep bounded no big click");
    }

    free(a); free(b); free(l); free(r); free(l2); free(r2);
    printf(failures ? "test_bellows: %d FAILURE(S)\n" : "test_bellows: all passed\n", failures);
    return failures ? 1 : 0;
}
