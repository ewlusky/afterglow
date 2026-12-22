/* trio_filter.h - TRIO's filters (statements 24 to 26): state-variable stages and a four-stage ladder, each solved
 * without a delay in its loop (the topology-preserving way of V. Zavalishin's "The Art of VA Filter Design": ideas
 * only, our own code). Every number marked LAW was fitted on the lab's group `filter`: a saw at key 24 through each
 * kind and mode at many resonances and nine cutoffs, held against the same saw with the filter off, each mode's gain at
 * the saw's 600 overtones fitted by an analog model to 0.04-0.5 dB rms below 14 kHz.
 * Later groups (`drive`, `ring`, `comb`) gave the bends, the rings past 100 % and the comb. Not yet in: Fat's
 * high-pass, peak and notch modes and its ring past 100 % (theirs does not ring on its own at 110 % with almost
 * nothing going in, ours does), the comb's other modes. */
#ifndef TRIO_FILTER_H
#define TRIO_FILTER_H
#include "trio_int.h"

#ifndef LAW_LAD_CUT
#define LAW_LAD_CUT 20.0
#endif
#ifndef LAW_LAD_CUT_J
#define LAW_LAD_CUT_J 7.5
#endif
#ifndef LAW_RING_KJ             /* the ladders' feedback past 4 at 100 % */
#define LAW_RING_KJ 0.028
#endif
#ifndef LAW_RING_KM
#define LAW_RING_KM 0.02
#endif
#ifndef LAW_RING_KX
#define LAW_RING_KX 0.18
#endif
#ifndef LAW_RING_SX             /* MgX's feedback past 100 % */
#define LAW_RING_SX 2.4
#endif
#ifndef LAW_RING_SS             /* how Svf's damping runs on past 100 % */
#define LAW_RING_SS 0.3225
#endif
#ifndef LAW_RING_BS             /* how their damping grows with the ring */
#define LAW_RING_BS 0.0085
#endif
/* LAW fat scale: what the oscillators' units are in the code reader's (a sine of size 1 here is LAW_FAT_IN there); the
 * reader's model works in its own units, its 0.15 in and 6.5 out leave the gain at 0.975 */
#ifndef LAW_FAT_IN
#define LAW_FAT_IN 0.5
#endif
/* LAW ladder drive (`drivecmp`, group `drive`, a sine at key 48 through L4 and L2 at Drive -40 to +33 dB, Res 0 and
 * 80): Jpt and Mgf flatten at the same ceiling whatever the resonance (Mgf -16.2 dB, Jpt -11.5 dB at the lab's
 * levels), where ours went 3 to 5 dB over: a soft clip after the ladder holds them there, the note within 0.4-0.7 dB
 * rms over every Drive. Their 2nd overtone grows with the note (Mgf 36 dB under it at 0 dB, 24 at +12): Mgf's
 * uneven bend (LAW mgf bias) gives most of it; Jpt's is open */
#ifndef LAW_OUT_VJ              /* Jpt's and Mgf's ceiling, after the ladder */
#define LAW_OUT_VJ 11.0
#endif
#ifndef LAW_OUT_VM
#define LAW_OUT_VM 7.0
#endif
#ifndef LAW_DRIVE_VX            /* MgX's input stage, which bends only at high Drive */
#define LAW_DRIVE_VX 21.6
#endif
#ifndef LAW_RING_VJ             /* where their input stage bends */
#define LAW_RING_VJ 19.3
#endif
#ifndef LAW_RING_VM
#define LAW_RING_VM 8.6
#endif
#ifndef LAW_RING_VX
#define LAW_RING_VX 1.13
#endif

#ifndef LAW_COMB_T              /* the comb's loop, the filter in it included, against the cutoff's period */
#define LAW_COMB_T 0.9927
#endif
#ifndef LAW_COMB_G              /* its feedback against Res: G x Res^P */
#define LAW_COMB_G 1.06
#endif
#ifndef LAW_COMB_P
#define LAW_COMB_P 2.0
#endif
#ifndef LAW_COMB_SAT            /* the bend on what is written into the delay (0: none) */
#define LAW_COMB_SAT 2.3
#endif
#ifndef LAW_COMB_N              /* its knee: 0 tanh, else v / (1 + |v|^N)^(1/N) */
#define LAW_COMB_N 4
#endif
#ifndef LAW_COMB_NEG            /* the -Ve modes' loop against the +Ve ones' */
#define LAW_COMB_NEG 0.5
#endif
#ifndef LAW_COMB_D              /* D's low-pass against the cutoff */
#define LAW_COMB_D 3.805
#endif
#ifndef LAW_COMB_GIN            /* gain in, over Drive */
#define LAW_COMB_GIN 1.015
#endif
#ifndef LAW_COMB_CUT            /* the low cut after its delay, in the loop and on the way out */
#define LAW_COMB_CUT 47.3
#endif
/* LAW mgx bias (`judgev`, 108 MgX takes of `filter`, `drive` and `ring`: wave 0.68 -> 0.94, level 4.5 -> 1.1 dB;
 * `ringcmp`): MgX's clip in the feedback stands off its middle. Left standing, that leaves -k V tanh(b) / (1 + k) at
 * the way out, which a cut after the filter (2.5 Hz, the oscillators' own 64 ms) turns into the swell a fresh voice
 * makes: negative, at once, the same at every cutoff and whatever goes in, about 0.016 k / (1 + k) at the lab's
 * levels, none in the band and high modes. The same step sets its ring going at once (theirs is full at 0-4 ms, ours
 * too now) and gives the ring its 2nd overtone (-42 to -49 dB, theirs -33 to -40) */
#ifndef LAW_MGX_BIAS
#define LAW_MGX_BIAS 0.6
#endif
/* LAW mgf bias (`judgev` on `drive/Mgf`: spectrum 2-13 dB -> 0.6-8; `ringcmp`): Mgf's input stage bends unevenly too,
 * its slope at rest kept; its ring's 2nd overtone grows with Res as theirs (-50, -36, -31 dB at 100, 110, 130 %;
 * theirs -41, -28, -25). Jpt's does not (its spectrum gets worse) */
#ifndef LAW_LAD_BIAS_M
#define LAW_LAD_BIAS_M 0.3
#endif
#ifndef LAW_LAD_BIAS_J
#define LAW_LAD_BIAS_J 0.0
#endif
#ifndef LAW_MGX_DC              /* a cut of MgX's own (Hz): none, the path's cut after it does this (LAW cut after) */
#define LAW_MGX_DC 0
#endif
#define TR_COMB_N 4096          /* the longest comb: 21.5 Hz at 88.2 kHz */

typedef struct {
  int kind, mode, out;          /* FT_..., FM_...; out: what a stage gives (0 low, 1 band, 2 high, 3 peak, 4 notch) */
  double g, k1, k2, kf, gin;    /* tan of the cutoff, the two state-variable stages' damping, the ladder's feedback, gain in */
  double s[4];                  /* the state: two per state-variable stage, one per ladder stage */
  double hg, hs;                /* the ladder kinds' low cut: its tan and its state (hg 0: none) */
  double vs;                    /* where the loop's input stage bends (0: it does not) */
  double beta;                  /* a state-variable stage's damping growing with its ring (0: it does not) */
  double cn, cg, ca;            /* the comb: its delay in samples, its feedback, its loop filter's tan (0: none) */
  double fe, fs, cn0;           /* the cutoff as set (Hz), the rate, the comb's delay as set: what tr_filt_move moves */
  double da, ds;                /* MgX's cut after it: its coefficient (0: none) and state */
  double fk, fa, fc, fm, fst[2][3]; /* Fat: feedback, its split, the cut's coefficient and state, each stage's p, q, last S(q) */
  int cw, chp;                  /* where it writes; its loop filter is a high-pass */
  float cd[TR_COMB_N];          /* its delay line */
} tr_filt;

/* LAW svf resonance (fitted on `filter/Svf L2|B2|H2 res N`, 0.04-0.17 dB rms): Res against the Q of the first stage,
 * read between the points on the logarithm of the damping 1/Q. Past 100 % the damping runs on to nothing (the original
 * then rings on its own; held here at Q 500 until the `ring` group is read) */
static const double TR_SVF_R[] = { 0, .2, .4, .5, .7, .8, .9, 1.0 };
static const double TR_SVF_Q[] = { 0.58, 1.40, 2.25, 2.90, 5.20, 7.60, 13.1, 44.0 };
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

/* Fat's step for a cutoff: 1 - e^(-w) put back through four terms of its logarithm (so about w), at most 1 */
static inline double tr_fat_g(double hz, double fs) {
  double c = 1 - exp(-2 * TR_PI * hz / fs), g = c + c * c / 2 + 0.333 * c * c * c + 0.25 * c * c * c * c;
  return g > 1 ? 1 : g;
}
static inline double tr_fat_S(double v) { if (v > 1.2) v = 1.2; else if (v < -1.2) v = -1.2; return v - v * fabs(v) / 4; }
static inline double tr_fat_M(double v) { double e = v / 8; if (e > 2) e = 2; else if (e < -2) e = -2; return 8 * (e - e * fabs(e) / 4); }
static inline double tr_fat_O(double v) {
  double z = 16 * v; if (z > 20.0 / 3) z = 20.0 / 3; else if (z < -20.0 / 3) z = -20.0 / 3;
  return z / 16 * (1 - 0.0225 * z * z + 0.0016875 * fabs(z) * z * z);
}
/* one Fat stage, one sample: L feeds u to the first state, B also -u to the second, H only -u to the second, N both,
 * P the first; H, N and P put out u + S(q), L and B S(q). The output uses q as it was */
static inline double tr_fat_stage(double *st, double g, double k, double a, double u, int mode) {
  int m = mode == FM_L2 || mode == FM_L4 ? 0 : mode == FM_B2 || mode == FM_B4 ? 1 : mode == FM_H2 || mode == FM_H4 ? 2 : mode == FM_N4 ? 3 : 4;
  double s = tr_fat_S(st[1]), in1 = m == 2 ? 0 : u, in2 = m == 1 || m == 2 || m == 3 ? -u : 0, y;
  st[0] += g * tr_fat_M(in1 - k * (a * s + (1 - a) * st[2]) - st[0]);
  y = tr_fat_O(m >= 2 ? u + s : s);
  st[1] += g * tr_fat_M(in2 + st[0] + k * s - st[1]);
  st[2] = s;
  return y;
}

/* set a filter for a cutoff in hertz, Res (0..1.3), Drive (a gain) and the voice rate */
static inline void tr_filt_set(tr_filt *f, int modeval, double hz, double res, double drive, double fs) {
  int kind = modeval / FM_PER, mode = modeval % FM_PER; double r = res < 0 ? 0 : res, fe;
  f->kind = kind; f->mode = mode; f->hg = 0; f->vs = 0; f->beta = 0;
  f->da = kind == FT_MGX && LAW_MGX_DC > 0 ? 1 - exp(-2 * TR_PI * LAW_MGX_DC / fs) : 0;
  if (kind == FT_FAT) {
    /* LAW fat (statements 1-8 of the code reading trio-lab `questions/cypher2-q1-answer.md`, held against the lab's
     * `filter`, `drive` and `ring` groups by the reader: 0.02-0.3 dB): two alike stages, each two states moved by a step
     * g with a bend M, fed back k through a bend S, its tap bent by O; the 2-pole modes put out stage 1, the 4-pole ones
     * stage 2 fed with stage 1's output. Feedback 1.9 times the root of Res (the program's quick root from 100 %), so
     * the damping 2 - k crosses nothing at 110.95 %: at 110 % a struck tone of Q about 235, at 130 % a ring of its own,
     * held by S and squared off by O, the same at every cutoff. No bias and no input bend: the even overtones come with
     * the oscillators' slow offset (LAW start). The cutoff is not pre-warped and stops at 14.78 kHz (at 88.2 kHz) */
    f->fk = r < 1 ? 1.9 * sqrt(r) : 0;
    if (r >= 1) { double q = r > 1.8 ? 1.8 : r, y = 1.2074 - q / 4; f->fk = 1.9 * q * y * (1.5 - q * y * y / 2); }
    f->fa = f->fk / 4 < 1 ? f->fk / 4 : 1;
    f->fc = 0.0001 * 88200 / fs;                       /* its low cut after the stages: 1.4 Hz */
    f->gin = 0.15 * drive * LAW_FAT_IN;
    f->fe = hz; f->fs = fs; f->g = tr_fat_g(hz, fs);
    return;
  } else if (kind == FT_SVF) {
    double q = r <= 1 ? tr_filt_tab(TR_SVF_Q, r, 1) : 0;
    f->k1 = r <= 1 ? 1 / q : 1 / TR_SVF_Q[7] - LAW_RING_SS * (r - 1);   /* LAW: the slope between 90 and 100 %, carried on */
    /* LAW svf ring (`ringlook`, `ringcmp`: level within 0.8 dB, pitch 2.5 cents): the damping runs below nothing from
     * 107 %, so it rings on its own at 110 and 130 % (not at 100 %), right on the cutoff, low, band and high alike;
     * held where the damping, growing with the square of the ring (as a Van der Pol oscillator's does), comes back to
     * nothing. Theirs grows to 90 % in 27 ms at 110 %, ours in 58 */
    if (r > 1) f->beta = LAW_RING_BS;
    else if (f->k1 < 0.002) f->k1 = 0.002;
    /* LAW svf second stage (the 4-pole modes, fitted on `Svf L4|B4|H4|N4 res N`): Q 0.59 at rest, near 0.95 above 40 % */
    f->k2 = 1 / (0.59 + 0.36 * (1 - exp(-r / 0.25)));
    /* LAW svf cutoff (the same fits): the middle stands 2.2 % of the damping above the cutoff */
    fe = hz * (1 + 0.022 * (f->k1 > 0 ? f->k1 : 0));
    f->out = (mode == FM_L2 || mode == FM_L4) ? 0 : (mode == FM_B2 || mode == FM_B4) ? 1 : (mode == FM_H2 || mode == FM_H4) ? 2 : mode == FM_P4 ? 3 : 4;
    /* LAW svf gain: what goes in, as Drive sets it (no make-up: Drive -30 dB is 30 dB down) */
    f->gin = drive;
  } else if (kind == FT_MGF || kind == FT_MGX || kind == FT_JPT) {
    double rr = r > 1 ? 1 : r;
    /* LAW ladder feedback (fitted on `Jpt|Mgf L2|L4|B2 res N`, 0.1-0.5 dB rms): 4 x Res, as a ladder that rings at 4 */
    double kb = kind == FT_MGX ? (r <= 1 ? tr_filt_tab(TR_MGX_K, r, 0) : 4.0 + LAW_RING_SX * (r - 1)) : 0.04 + 3.96 * r;
    double kc = kb > 3.98 ? 3.98 : kb, w = (r - 0.95) / 0.05, c[3];
    /* LAW ladder gain: Jpt 3.6 dB over Drive and nothing made up; Mgf 0.4 dB under, made up by 1 + 0.87 x the
     * feedback; MgX 0.4 dB over, made up by (1 + feedback)^0.75 */
    f->gin = drive * (kind == FT_JPT ? 1.514 : kind == FT_MGF ? 0.955 * (1 + 0.87 * kc) : 1.047 * pow(1 + kc, 0.75));
    /* LAW ladder ring (`ringlook`, the filter group's takes at Res 100, 110 and 130 %): every ladder rings on its own
     * from 100 %, near the cutoff asked for. The loop's input stage bends as V tanh(u / V), which holds the ring
     * where the bend's gain times the feedback comes back to 4; the feedback passes 4 by a little at 100 % (Jpt, Mgf,
     * MgX: their rings at 100 % are 10.4, 13.2, 4.0 dB under those at 110 %), and the ring's pitch is pulled by a
     * few cents (Mgf: down 41 at 110 %, 80 at 130 %) */
    w = w < 0 ? 0 : w > 1 ? 1 : w;
    f->kf = kb + w * (kind == FT_JPT ? LAW_RING_KJ : kind == FT_MGF ? LAW_RING_KM : LAW_RING_KX);
    f->vs = kind == FT_JPT ? LAW_RING_VJ : kind == FT_MGF ? LAW_RING_VM : LAW_RING_VX;
    /* LAW MgX drive (`drivelook`, group `drive`, a sine at key 48 through L4 at Drive -40 to +33 dB): clean to +18 dB,
     * 0.4 dB down at +24, 3.1 at +33 at Res 0, so its input stage bends late (V 21.6) and the ring's clip is in the
     * feedback, as the manual says, where at Res 0 it does nothing. At Res 80 its 2nd overtone stands 18 dB under the
     * note already at Drive -12 and grows with it: the feedback's clip is biased (LAW mgx bias) */
    if (kind == FT_JPT) { c[0] = -2.1; c[1] = -5.0; c[2] = -9.1; }
    else if (kind == FT_MGF) { c[0] = -2.5; c[1] = -38.1; c[2] = -73.5; }   /* its uneven bend pulls 2.5 and 6.5 more */
    else { c[0] = 2.1; c[1] = 2.5; c[2] = 3.7; }
    /* LAW ladder low cut (phase of the low overtones, `phaselook`, Mgf/MgX/Jpt L4 at Res 0, 50, 90): one pole, the same
     * at every resonance, so in the sound's own path: 20 Hz in Mgf and MgX (+31, +17, +11, +9 degrees at 33, 65, 98,
     * 131 Hz; -1.22 dB at 33 Hz, -1.27 expected), 7.5 Hz in Jpt. Before the ladder or after it is not settled */
    f->hg = tan(TR_PI * (kind == FT_JPT ? LAW_LAD_CUT_J : LAW_LAD_CUT) / fs);
    /* LAW ladder cutoff (the same fits): 3.8 % low at rest, on the mark at 100 % */
    fe = hz * (0.962 + 0.038 * rr * sqrt(rr));
    if (r >= 1) fe *= pow(2, (r < 1.1 ? c[0] + (c[1] - c[0]) * (r - 1) / 0.1 : c[1] + (c[2] - c[1]) * (r - 1.1) / 0.2) / 1200);
  } else if (kind == FT_COMB) {
    /* LAW comb (`combfit`, one take so far, `comb/+VeD res 75`: 480 overtones of a saw at key 24 within about 4 %,
     * phase too): what comes out of a delay that is fed back, after the filter in the loop and a one-pole low cut at
     * 47 Hz that also sits in the loop, so H = C L z / (1 - g C L z). D's loop filter is a one-pole low-pass 3.8 x the
     * cutoff; the loop with it lasts 0.993 of the cutoff's period; the feedback was +0.603 at 75 %, taken here as
     * 0.804 x Res; gain in = Drive. -Ve feeds back turned over. L's and H's filters (here a low-pass at the cutoff and
     * a high-pass at half of it) are guesses (`comb` L and H takes still 5-10 dB off; asked of the code reader).
     * LAW comb feedback (`combg` on `+VeD res 25..95`: 0.066, 0.267, 0.597, 0.942): 1.06 x Res^2, so it passes 1 near
     * 97 % and the comb rings on its own above. LAW comb bend (`judgev`, `comb` res 110 and drive takes): what is
     * written into the delay bends as v / (1 + |v|^4)^(1/4) at 2.3; theirs rings at 110 % as a square at the
     * cutoff's pitch (odd overtones 9.3, 13.5, 16.6 dB under: a square's), and at Drive +18 it holds its level,
     * rising as the oscillators' slow offset dies away. LAW comb -Ve (the judge's lag, half the period at every
     * cutoff): the -Ve modes' loop is half as long, so turned over it still rings at the cutoff, odd overtones only.
     * 88 `comb` takes 8.4 -> 4.3 dB; +Ve, +VeD, -Ve, -VeD within 1.2-1.7 dB (were 5.9-7.0) */
    int m = mode & 3; double t;
    fe = hz < fs / (TR_COMB_N - 4) ? fs / (TR_COMB_N - 4) : hz > 0.45 * fs ? 0.45 * fs : hz;
    f->chp = m == 3; f->ca = 0;
    if (m) { double fd = m == 1 ? LAW_COMB_D * fe : m == 2 ? fe : 0.5 * fe; if (fd > 0.45 * fs) fd = 0.45 * fs; t = tan(TR_PI * fd / fs); f->ca = t / (1 + t); }
    t = (mode >= 4 ? LAW_COMB_NEG : 1.0) * LAW_COMB_T * fs / fe;
    if (m == 1 || m == 2) t -= atan(fe / (m == 1 ? LAW_COMB_D * fe : fe)) / (2 * TR_PI) * fs / fe;   /* the low-pass's own lag */
    f->cn0 = t; f->fe = fe; f->fs = fs;
    f->cn = t < 2 ? 2 : t > TR_COMB_N - 4 ? TR_COMB_N - 4 : t;
    f->cg = (mode >= 4 ? -1 : 1) * LAW_COMB_G * pow(r > 1.3 ? 1.3 : r, LAW_COMB_P);
    t = tan(TR_PI * LAW_COMB_CUT / fs); f->g = t / (1 + t);   /* the comb's low cut */
    f->gin = drive * LAW_COMB_GIN; return;
  } else { f->gin = 1; f->g = 0; return; }
  f->fe = fe; f->fs = fs;
  if (fe < 10) fe = 10;
  if (fe > 0.45 * fs) fe = 0.45 * fs;
  f->g = tan(TR_PI * fe / fs);
}

/* the cutoff moved, sample by sample, to m times where it was set (a comb's delay to 1/m of its own) */
static inline void tr_filt_move(tr_filt *f, double m) {
  if (f->kind == FT_COMB) { double t = f->cn0 / (m > 1e-3 ? m : 1e-3); f->cn = t < 2 ? 2 : t > TR_COMB_N - 4 ? TR_COMB_N - 4 : t; return; }
  { double fe = f->fe * m; if (fe < 10) fe = 10; if (fe > 0.45 * f->fs) fe = 0.45 * f->fs; f->g = f->kind == FT_FAT ? tr_fat_g(fe, f->fs) : tan(TR_PI * fe / f->fs); }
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
  if (f->kind == FT_FAT) {
    double y = tr_fat_stage(f->fst[0], f->g, f->fk, f->fa, x, f->mode);
    if (!(f->mode == FM_L2 || f->mode == FM_B2 || f->mode == FM_H2)) y = tr_fat_stage(f->fst[1], f->g, f->fk, f->fa, y, f->mode);
    y -= f->fm; f->fm += f->fc * y;
    return 6.5 * y / LAW_FAT_IN;
  }
  if (f->kind == FT_SVF) {
    double y;
    y = tr_svf1(s, f->g, f->beta > 0 ? f->k1 + f->beta * s[0] * s[0] : f->k1, x, f->out);
    if (f->mode == FM_L2 || f->mode == FM_B2 || f->mode == FM_H2) return y;
    return tr_svf1(s + 2, f->g, f->k2, y, f->out);
  }
  if (f->kind == FT_COMB) {
    double p = f->cw - f->cn, fr, d; int i0;
    if (p < 0) p += TR_COMB_N;
    i0 = (int)p; fr = p - i0;
    d = f->cd[i0] + fr * (f->cd[(i0 + 1) & (TR_COMB_N - 1)] - f->cd[i0]);
    if (f->ca > 0) { double v = (d - f->s[0]) * f->ca, lp = v + f->s[0]; f->s[0] = lp + v; d = f->chp ? d - lp : lp; }
    { double v = (d - f->s[1]) * f->g, lp = v + f->s[1]; f->s[1] = lp + v; d -= lp; }
    { double w = x + f->cg * d; if (LAW_COMB_SAT > 0) { double v = w / LAW_COMB_SAT; w = LAW_COMB_SAT * (LAW_COMB_N > 0 ? v / pow(1 + pow(fabs(v), LAW_COMB_N), 1.0 / LAW_COMB_N) : tanh(v)); }
      f->cd[f->cw] = (float)w; } f->cw = (f->cw + 1) & (TR_COMB_N - 1);
    return d;
  }
  if (f->kind == FT_MGF || f->kind == FT_MGX || f->kind == FT_JPT) {
    double g = f->g, G = g / (1 + g), b = 1 / (1 + g), G4 = G * G * G * G, S, u, y[5], o = 0; const double *c = TR_TAPS[f->mode];
    S = b * (G * G * G * s[0] + G * G * s[1] + G * s[2] + s[3]);
    if (f->kind == FT_MGX) {          /* its clip is in the feedback: on the fourth stage as the loop would have it */
      double y4 = (G4 * x + S) / (1 + f->kf * G4);
      u = x - f->kf * f->vs * tanh(y4 / f->vs + LAW_MGX_BIAS);
      u = LAW_DRIVE_VX * tanh(u / LAW_DRIVE_VX);
    } else {
      u = x - f->kf * (G4 * x + S) / (1 + f->kf * G4);
      if (f->vs > 0) {
        double b = f->kind == FT_JPT ? LAW_LAD_BIAS_J : LAW_LAD_BIAS_M;
        if (b == 0) u = f->vs * tanh(u / f->vs);
        else { double tb = tanh(b); u = f->vs * (tanh(u / f->vs + b) - tb) / (1 - tb * tb); }
      }
    }
    y[0] = u;
    for (int n = 0; n < 4; n++) { double v = (y[n] - s[n]) * G; y[n + 1] = v + s[n]; s[n] = y[n + 1] + v; }
    for (int n = 0; n < 5; n++) o += c[n] * y[n];
    if (f->kind != FT_MGX) { double vo = f->kind == FT_JPT ? LAW_OUT_VJ : LAW_OUT_VM; o = vo * tanh(o / vo); }
    if (f->da > 0) { f->ds += f->da * (o - f->ds); o -= f->ds; }
    return o;
  }
  return x;
}
#endif
