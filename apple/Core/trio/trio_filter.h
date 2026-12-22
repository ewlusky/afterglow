/* trio_filter.h - TRIO's filters (statements 24 to 26): state-variable stages and a four-stage ladder, each solved
 * without a delay in its loop (the topology-preserving way of V. Zavalishin's "The Art of VA Filter Design": ideas
 * only, our own code). Every number marked LAW was fitted on the lab's group `filter`: a saw at key 24 through each
 * kind and mode at many resonances and nine cutoffs, held against the same saw with the filter off, each mode's gain at
 * the saw's 600 overtones fitted by an analog model to 0.04-0.5 dB rms below 14 kHz.
 * Not yet in: the drive's bend and self-oscillation past 100 % (both need the `drive` and `ring` groups), Fat's
 * high-pass, peak and notch modes, the comb (passes the sound), MgX's harder clip in the feedback. Open: MgX lets
 * part of the oscillators' start step through (trio.c, LAW start) where Mgf does not: in the modes that pass DC
 * (L2, L4, P4, N4) a fresh voice swells negative, peak at 16 ms, falling with the step's own 64 ms, the same at every
 * cutoff, about 0.016 k / (1 + k) at the lab's levels (drive -30 dB, out -12 dB); band and high modes show none. */
#ifndef TRIO_FILTER_H
#define TRIO_FILTER_H
#include "trio_int.h"

#ifndef LAW_LAD_CUT
#define LAW_LAD_CUT 20.0
#endif
#ifndef LAW_LAD_CUT_J
#define LAW_LAD_CUT_J 7.5
#endif

typedef struct {
  int kind, mode, out;          /* FT_..., FM_...; out: what a stage gives (0 low, 1 band, 2 high, 3 peak, 4 notch) */
  double g, k1, k2, kf, gin;    /* tan of the cutoff, the two state-variable stages' damping, the ladder's feedback, gain in */
  double s[4];                  /* the state: two per state-variable stage, one per ladder stage */
  double hg, hs;                /* the ladder kinds' low cut: its tan and its state (hg 0: none) */
} tr_filt;

/* LAW svf resonance (fitted on `filter/Svf L2|B2|H2 res N`, 0.04-0.17 dB rms): Res against the Q of the first stage,
 * read between the points on the logarithm of the damping 1/Q. Past 100 % the damping runs on to nothing (the original
 * then rings on its own; held here at Q 500 until the `ring` group is read) */
static const double TR_SVF_R[] = { 0, .2, .4, .5, .7, .8, .9, 1.0 };
static const double TR_SVF_Q[] = { 0.58, 1.40, 2.25, 2.90, 5.20, 7.60, 13.1, 44.0 };
/* LAW fat (fitted on `filter/Fat L2|B2 res N`, 0.06-0.2 dB rms, and `Fat L4|B4 res N`, 0.1-1 dB): a Sallen-Key filter
 * is a state-variable one with its own Q, its middle 5 % of the damping above the cutoff; in the 4-pole modes both
 * stages ring. Its high-pass, peak and notch modes are not like this (H2 falls 6 dB an octave at the bottom, N4
 * peaks at high Res): they play as the low-pass family's stages for now */
static const double TR_FAT_Q[] = { 0.48, 0.90, 1.33, 1.64, 2.66, 3.66, 5.48, 10.4 };
static const double TR_FAT_Q1[] = { 0.694, 1.353, 2.052, 2.43, 3.563, 5.741, 11.548, 45.0 };
static const double TR_FAT_Q2[] = { 0.325, 0.607, 0.885, 1.142, 2.093, 2.445, 2.653, 2.65 };
/* LAW MgX feedback (fitted on `filter/MgX L2|L4 res N`, 0.2-0.5 dB rms): Res against the ladder's feedback */
static const double TR_MGX_K[] = { 0.07, 0.59, 1.37, 1.84, 2.87, 3.37, 3.82, 4.0 };

static double tr_filt_tab(const double *y, double r, int logs) {
  int n = (int)(sizeof TR_SVF_R / sizeof *TR_SVF_R), i = 1;
  if (r <= 0) return y[0];
  if (r >= 1) return y[n - 1];
  while (i < n - 1 && TR_SVF_R[i] < r) i++;
  { double a = (r - TR_SVF_R[i - 1]) / (TR_SVF_R[i] - TR_SVF_R[i - 1]);
    return logs ? exp(log(y[i - 1]) + a * (log(y[i]) - log(y[i - 1]))) : y[i - 1] + a * (y[i] - y[i - 1]); }
}

/* set a filter for a cutoff in hertz, Res (0..1.3), Drive (a gain) and the voice rate */
static inline void tr_filt_set(tr_filt *f, int modeval, double hz, double res, double drive, double fs) {
  int kind = modeval / FM_PER, mode = modeval % FM_PER; double r = res < 0 ? 0 : res, fe;
  f->kind = kind; f->mode = mode; f->hg = 0;
  if (kind == FT_FAT) {
    int four = !(mode == FM_L2 || mode == FM_B2 || mode == FM_H2); double k0 = 1 / tr_filt_tab(TR_FAT_Q, r, 1);
    f->k1 = 1 / tr_filt_tab(four ? TR_FAT_Q1 : TR_FAT_Q, r, 1); f->k2 = 1 / tr_filt_tab(TR_FAT_Q2, r, 1);
    if (r > 1) f->k1 = 0.002;
    fe = hz * (1 + 0.05 * k0);
    f->out = (mode == FM_L2 || mode == FM_L4) ? 0 : (mode == FM_B2 || mode == FM_B4) ? 1 : (mode == FM_H2 || mode == FM_H4) ? 2 : mode == FM_P4 ? 3 : 4;
    f->gin = drive * (mode == FM_B2 ? -0.86 : mode == FM_B4 ? 0.77 : 1);   /* its B2 turned over, as the ladder's */
  } else if (kind == FT_SVF) {
    double q = r <= 1 ? tr_filt_tab(TR_SVF_Q, r, 1) : 0;
    f->k1 = r <= 1 ? 1 / q : 1 / TR_SVF_Q[7] - 0.536 * (r - 1);   /* LAW: the slope between 90 and 100 %, carried on */
    if (f->k1 < 0.002) f->k1 = 0.002;
    /* LAW svf second stage (the 4-pole modes, fitted on `Svf L4|B4|H4|N4 res N`): Q 0.59 at rest, near 0.95 above 40 % */
    f->k2 = 1 / (0.59 + 0.36 * (1 - exp(-r / 0.25)));
    /* LAW svf cutoff (the same fits): the middle stands 2.2 % of the damping above the cutoff */
    fe = hz * (1 + 0.022 * f->k1);
    f->out = (mode == FM_L2 || mode == FM_L4) ? 0 : (mode == FM_B2 || mode == FM_B4) ? 1 : (mode == FM_H2 || mode == FM_H4) ? 2 : mode == FM_P4 ? 3 : 4;
    /* LAW svf gain: what goes in, as Drive sets it (no make-up: Drive -30 dB is 30 dB down) */
    f->gin = drive;
  } else if (kind == FT_MGF || kind == FT_MGX || kind == FT_JPT) {
    double rr = r > 1 ? 1 : r;
    /* LAW ladder feedback (fitted on `Jpt|Mgf L2|L4|B2 res N`, 0.1-0.5 dB rms): 4 x Res, as a ladder that rings at 4 */
    f->kf = kind == FT_MGX ? (r <= 1 ? tr_filt_tab(TR_MGX_K, r, 0) : 4.0 + 1.8 * (r - 1)) : 0.04 + 3.96 * r;
    if (f->kf > 3.98) f->kf = 3.98;
    /* LAW ladder gain: Jpt 3.6 dB over Drive and nothing made up; Mgf 0.4 dB under, made up by 1 + 0.87 x the
     * feedback; MgX 0.4 dB over, made up by (1 + feedback)^0.75 */
    f->gin = drive * (kind == FT_JPT ? 1.514 : kind == FT_MGF ? 0.955 * (1 + 0.87 * f->kf) : 1.047 * pow(1 + f->kf, 0.75));
    /* LAW ladder low cut (phase of the low overtones, `phaselook`, Mgf/MgX/Jpt L4 at Res 0, 50, 90): one pole, the same
     * at every resonance, so in the sound's own path: 20 Hz in Mgf and MgX (+31, +17, +11, +9 degrees at 33, 65, 98,
     * 131 Hz; -1.22 dB at 33 Hz, -1.27 expected), 7.5 Hz in Jpt. Before the ladder or after it is not settled */
    f->hg = tan(TR_PI * (kind == FT_JPT ? LAW_LAD_CUT_J : LAW_LAD_CUT) / fs);
    /* LAW ladder cutoff (the same fits): 3.8 % low at rest, on the mark at 100 % */
    fe = hz * (0.962 + 0.038 * rr * sqrt(rr));
  } else { f->gin = 1; f->g = 0; return; }
  if (fe < 10) fe = 10;
  if (fe > 0.45 * fs) fe = 0.45 * fs;
  f->g = tan(TR_PI * fe / fs);
}

static inline double tr_svf1(double *s, double g, double k, double x, int out) {
  double hp = (x - (k + g) * s[0] - s[1]) / (1 + g * (k + g)), v1 = g * hp, bp = v1 + s[0], v2 = g * bp, lp = v2 + s[1];
  s[0] = bp + v1; s[1] = lp + v2;
  switch (out) { case 0: return lp; case 1: return bp; case 2: return hp; case 3: return lp - hp; default: return lp + hp; }
}

/* LAW ladder modes (fitted, `Jpt KIND res N` for all eight: 0.0-0.5 dB, N4 1.4-2 dB): the stages' outputs mixed, so
 * every mode shares the loop's (1 + s)^4 + k. Their phase, overtone by overtone (`phaselook`), settles two: B2 comes
 * out turned over, and P4 is the ladder's own input, the sound less its feedback (flat at Res 0, a peak as it rises;
 * no phase turn at all, where the all-pass (1 - s)^4 of the same gains turned the wave 22 samples late) */
static const double TR_TAPS[FM_PER][5] = {
  { 0, 0, 1, 0, 0 }, { 0, 0, 0, 0, 1 }, { 0, -1, 1, 0, 0 }, { 0, 0, 2, -4, 2 },
  { 1, -2, 1, 0, 0 }, { 1, -4, 6, -4, 1 }, { 1, 0, 0, 0, 0 }, { 1, -4, 8, -8, 4 },
};

static inline double tr_filt_run(tr_filt *f, double x) {
  double *s = f->s;
  x *= f->gin;
  if (f->hg > 0) { double v = (x - f->hs) * f->hg / (1 + f->hg), lp = v + f->hs; f->hs = lp + v; x -= lp; }
  if (f->kind == FT_SVF || f->kind == FT_FAT) {
    double y = tr_svf1(s, f->g, f->k1, x, f->out);
    if (f->mode == FM_L2 || f->mode == FM_B2 || f->mode == FM_H2) return y;
    return tr_svf1(s + 2, f->g, f->k2, y, f->out);
  }
  if (f->kind == FT_MGF || f->kind == FT_MGX || f->kind == FT_JPT) {
    double g = f->g, G = g / (1 + g), b = 1 / (1 + g), G4 = G * G * G * G, S, u, y[5], o = 0; const double *c = TR_TAPS[f->mode];
    S = b * (G * G * G * s[0] + G * G * s[1] + G * s[2] + s[3]);
    u = x - f->kf * (G4 * x + S) / (1 + f->kf * G4); y[0] = u;
    for (int n = 0; n < 4; n++) { double v = (y[n] - s[n]) * G; y[n + 1] = v + s[n]; s[n] = y[n + 1] + v; }
    for (int n = 0; n < 5; n++) o += c[n] * y[n];
    return o;
  }
  return x;
}
#endif
