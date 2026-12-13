/* spk_voice.h - a voice for the M-VAVE FM-1's built-in speaker. One header, no platform calls, no libm: copy it.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * The speaker, measured on a real FM-1 (10/11 Dec 2026: a RODE NT1 15 cm in front of it, the jack empty, against the
 * FM-1's own USB audio; data and fit in the project's fm1-review-12-10/speaker/): it plays the LEFT channel only. It
 * plays nothing useful under about 280 Hz (-22 dB at 300 Hz, -8 at 400), is level from about 450 Hz with a bump of
 * +9 dB at 560-700 Hz, and falls over 8 kHz. Nothing limits it after MASTER.
 *
 * So, with the jack empty, fold the sound to mono and give it this voice (mono in, mono out, about -1..1, in place,
 * at the FM-1's 44,117.647 Hz):
 *   1. a 4th-order Butterworth high-pass at 270 Hz: what the speaker cannot play only used up the headroom;
 *   2. -5 dB at 590 Hz (Q 2): half of the bump (all of it would cost level where the speaker is strongest);
 *   3. +7 dB (SV_MAKEUP), times the caller's trim (trim_t, linear: the part that plays, say), glided over 10 ms;
 *   4. a limiter that looks 64 samples (1.45 ms) ahead: the gain is set for each piece of 32 samples, never above
 *      what that piece and the next one need, and ramps in between, so no sample goes over the ceiling and none is
 *      clipped; it lets go with an 80 ms time constant. The ceiling is SV_CEIL unless the caller sets its own
 *      (ceiling): the voice runs before MASTER, so SV_CEIL times full volume's gain over the volume's gain now limits
 *      only what would clip at the output, and leaves the sound alone at every volume short of the top.
 * Three biquads and a few compares a sample, one division every 32. The sound comes out 64 samples late.
 * (v2, 13 Dec 2026: the block keeps its state in locals; the same samples as v1, bit for bit, in less time.)
 *
 *     spk_voice_t v;  spk_voice_init(&v);            (again whenever it was left unused: its state is stale)
 *     v.trim_t = 1.0f;                               (any time; it glides)
 *     v.ceiling = SV_CEIL * full_gain / gain;        (any time; SV_CEIL until then)
 *     spk_voice_block(&v, mono, n);
 * or, for a block that is all speaker (app_render's lr, folded to mono and back to both channels, times MASTER):
 *     spk_voice_lr(&v, lr, n, gain);
 */
#pragma once
#include <stdint.h>

#define SV_CH 32                          /* samples a piece */
#define SV_LOOK (2 * SV_CH)               /* the look-ahead: the piece going out and the next one */
#define SV_CEIL 0.89f                     /* -1 dB */
#define SV_MAKEUP 2.2387211f              /* +7 dB */
#define SV_REL 0.0090257f                 /* the limiter letting go, a piece: 80 ms */
#define SV_TRIM 0.0022641f                /* the trim's glide, a sample: 10 ms */

/* b0, b1, b2, a1, a2 at 44,117.647 Hz (RBJ): high-pass 270 Hz Q 0.5412 and Q 1.3066 (Butterworth, 4th order),
 * peaking 590 Hz -5 dB Q 2 */
static const float SV_BQ[3][5] = {
    { 0.965344000f, -1.930688000f, 0.965344000f, -1.929974125f, 0.931401874f },
    { 0.985137306f, -1.970274611f, 0.985137306f, -1.969546100f, 0.971003123f },
    { 0.988087601f, -1.938698722f, 0.957475462f, -1.938698722f, 0.945563063f },
};

typedef struct {
    float z[3][2];                        /* the biquads (transposed direct form II) */
    float buf[SV_LOOK];                   /* the look-ahead */
    int w, c;                             /* where the next sample goes; samples into the piece coming in */
    float pk;                             /* that piece's peak so far */
    float need;                           /* the gain the piece now going out needs */
    float g, step, goal;                  /* the gain, its ramp a sample and where the ramp ends */
    float trim, trim_t;                   /* the caller's trim (linear) and where it glides to */
    float ceiling;                        /* no sample goes over it (SV_CEIL, or the caller's) */
    float dn;                             /* +-1e-15 at the Nyquist rate, under everything: no filter state decays
                                           * into denormal numbers in silence (slow on some FPUs) */
} spk_voice_t;

static inline void spk_voice_init(spk_voice_t *v)
{
    int i;
    for (i = 0; i < 3; i++)
        v->z[i][0] = v->z[i][1] = 0.0f;
    for (i = 0; i < SV_LOOK; i++)
        v->buf[i] = 0.0f;
    v->w = v->c = 0;
    v->pk = 0.0f;
    v->need = v->g = v->goal = 1.0f;
    v->step = 0.0f;
    v->trim = v->trim_t = 1.0f;
    v->ceiling = SV_CEIL;
    v->dn = 1e-15f;
}

/* The block, on locals: every value that lives from sample to sample is a local for the length of the block (SV_LOAD),
 * stored back at its end (SV_SAVE). x is a float pointer too, so a compiler must otherwise read the state back from
 * memory after each store to x (one of them might have changed it), and keep the whole voice in memory. One sample is
 * SV_STEP: the same arithmetic in the same order as the first version (PIKOVIBE 4.2, FMLOOP 2.2), so the same samples,
 * bit for bit */
#define SV_LOAD(v)                                                                                                  \
    float z00 = (v)->z[0][0], z01 = (v)->z[0][1], z10 = (v)->z[1][0], z11 = (v)->z[1][1];                           \
    float z20 = (v)->z[2][0], z21 = (v)->z[2][1];                                                                   \
    float pk = (v)->pk, need = (v)->need, g = (v)->g, step = (v)->step, goal = (v)->goal;                           \
    float trim = (v)->trim, trim_t = (v)->trim_t, ceiling = (v)->ceiling, dn = (v)->dn;                             \
    float *buf = (v)->buf;                                                                                          \
    int w = (v)->w, c = (v)->c
#define SV_SAVE(v)                                                                                                  \
    do {                                                                                                            \
        (v)->z[0][0] = z00, (v)->z[0][1] = z01, (v)->z[1][0] = z10, (v)->z[1][1] = z11;                             \
        (v)->z[2][0] = z20, (v)->z[2][1] = z21;                                                                     \
        (v)->pk = pk, (v)->need = need, (v)->g = g, (v)->step = step, (v)->goal = goal;                             \
        (v)->trim = trim, (v)->dn = dn, (v)->w = w, (v)->c = c;                                                     \
    } while (0)
/* one biquad (k: b0 b1 b2 a1 a2), transposed direct form II, its two states in locals */
#define SV_BQ_STEP(k, z0, z1, xin, yout)                                                                            \
    do {                                                                                                            \
        float in_ = (xin);                                                                                          \
        (yout) = (k)[0] * in_ + (z0);                                                                               \
        (z0) = (k)[1] * in_ - (k)[3] * (yout) + (z1);                                                               \
        (z1) = (k)[2] * in_ - (k)[4] * (yout);                                                                      \
    } while (0)
/* one sample: xin in, the sample that went in SV_LOOK samples ago out (xout), limited */
#define SV_STEP(xin, xout)                                                                                          \
    do {                                                                                                            \
        float s_, y_, a_;                                                                                           \
        trim += (trim_t - trim) * SV_TRIM;                                                                          \
        dn = -dn;                                                                                                   \
        SV_BQ_STEP(SV_BQ[0], z00, z01, (xin) + dn, y_);                                                             \
        SV_BQ_STEP(SV_BQ[1], z10, z11, y_, s_);                                                                     \
        SV_BQ_STEP(SV_BQ[2], z20, z21, s_, y_);                                                                     \
        s_ = y_ * (SV_MAKEUP * trim);                                                                               \
        (xout) = buf[w] * g;                                                                                        \
        g += step;                                                                                                  \
        buf[w] = s_;                                                                                                \
        if (++w == SV_LOOK)                                                                                         \
            w = 0;                                                                                                  \
        a_ = s_ < 0.0f ? -s_ : s_;                                                                                  \
        if (a_ > pk)                                                                                                \
            pk = a_;                                                                                                \
        if (++c == SV_CH) {   /* a piece is in: the one before it goes out next, ramped to a gain that suits it  */ \
            float nd_ = pk > ceiling ? ceiling / pk : 1.0f;                                  /* and this one */     \
            float gl_ = goal + SV_REL * (1.0f - goal);                                                              \
            if (gl_ > need)                                                                                         \
                gl_ = need;                                                                                         \
            if (gl_ > nd_)                                                                                          \
                gl_ = nd_;                                                                                          \
            g = goal;         /* (the ramp just ended there; no drift) */                                           \
            step = (gl_ - g) * (1.0f / (float)SV_CH);                                                               \
            goal = gl_;                                                                                             \
            need = nd_;                                                                                             \
            c = 0;                                                                                                  \
            pk = 0.0f;                                                                                              \
        }                                                                                                           \
    } while (0)

static inline void spk_voice_block(spk_voice_t *v, float *x, int n)
{
    int i;
    SV_LOAD(v);
    for (i = 0; i < n; i++)
        SV_STEP(x[i], x[i]);
    SV_SAVE(v);
}

/* The FM-1's own output, all of it the speaker's: lr is an app_render block (L R interleaved, int32, full scale
 * SV_FULL), folded to mono, voiced, times gain (MASTER, linear), and put back in both channels, clipped at full scale.
 * The same samples as folding to a float buffer, spk_voice_block and scaling it, in one pass over memory, with no
 * buffer of its own: for the blocks that are all voice (an app crossfades to and from the voice with the block
 * function and a buffer) */
#define SV_FULL 8388000.0f
static inline void spk_voice_lr(spk_voice_t *v, int32_t *lr, int n, float gain)
{
    int i;
    SV_LOAD(v);
    for (i = 0; i < n; i++) {
        float m = ((float)lr[2 * i] + (float)lr[2 * i + 1]) * (0.5f / SV_FULL), o;
        SV_STEP(m, o);
        o = o * gain * SV_FULL;
        o = o > SV_FULL ? SV_FULL : o < -SV_FULL ? -SV_FULL : o;
        lr[2 * i] = lr[2 * i + 1] = (int32_t)o;
    }
    SV_SAVE(v);
}
