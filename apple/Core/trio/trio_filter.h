/* trio_filter.h - TRIO's filters (statements 24 to 26): state-variable stages and a four-stage ladder, each solved
 * without a delay in its loop (the topology-preserving way of V. Zavalishin's "The Art of VA Filter Design": ideas
 * only, our own code). Every number marked LAW was fitted on the lab's group `filter`: a saw at key 24 through each
 * kind and mode at many resonances and nine cutoffs, held against the same saw with the filter off, each mode's gain at
 * the saw's 600 overtones fitted by an analog model to 0.04-0.5 dB rms below 14 kHz.
 * Later groups (`drive`, `ring`, `comb`) gave the bends, the rings past 100 % and the comb; the Fat filter is the code
 * reader's (trio-lab `questions/cypher2-q1-answer.md`), the comb too (`questions/cypher2-q3-answer.md`). */
#ifndef TRIO_FILTER_H
#define TRIO_FILTER_H
#include "trio_int.h"

#ifndef LAW_MG                   /* 1: Mgf and MgX are the code reading's ladder (cypher2-q10), 0: our TPT ladder */
#define LAW_MG 1
#endif
#ifndef LAW_TAP_S                /* LAW ladder modes' levels: see TR_TAPN */
#define LAW_TAP_S -0.29
#endif
#ifndef LAW_TAP_R
#define LAW_TAP_R -0.12
#endif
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
#ifndef LAW_JQ                   /* 1: Jpt is its own ladder as read in cypher2-q13 (LAW jpt ladder), 0: our TPT ladder */
#define LAW_JQ 1
#endif
#ifndef LAW_LAD_BIAS_J
#define LAW_LAD_BIAS_J 0.0
#endif
#ifndef LAW_MGX_DC              /* a cut of MgX's own (Hz): none, the path's cut after it does this (LAW cut after) */
#define LAW_MGX_DC 0
#endif
#define TR_COMB_N 16384         /* the longest comb: 5.4 Hz at 88.2 kHz, as the original's line */

typedef struct {
  int kind, mode, out;          /* FT_..., FM_...; out: what a stage gives (0 low, 1 band, 2 high, 3 peak, 4 notch) */
  double g, k1, k2, kf, gin;    /* tan of the cutoff, the two state-variable stages' damping, the ladder's feedback, gain in */
  double tc[5];                 /* a ladder mode's mix of its stages, with the mode's level */
  double s[4];                  /* the state: two per state-variable stage, one per ladder stage */
  double hg, hs;                /* the ladder kinds' low cut: its tan and its state (hg 0: none) */
  double vs;                    /* where the loop's input stage bends (0: it does not) */
  double beta;                  /* a state-variable stage's damping growing with its ring (0: it does not) */
  double cn, cg, ce;            /* the comb: its delay in samples, its feedback, L's gain */
  double cm, cl[2], co[2];      /* the comb's low cut, its damping (D, H), its outside filter (L, H) */
  double fe, fs, cn0;           /* the cutoff as set (Hz), the rate, the comb's delay as set: what tr_filt_move moves */
  double da, ds;                /* MgX's cut after it: its coefficient (0: none) and state */
  double fk, fa, fc, fm, fst[2][3]; /* Fat: feedback, its split, the cut's coefficient and state, each stage's p, q, last S(q) */
  int cw, cmd, cneg;            /* where the comb writes; its mode (0 plain, 1 D, 2 L, 3 H); turned over (-Ve) */
  double hz, dhz, fx, gok;      /* the corner (Hz) as it glides across a block, its step a frame, the kind's own factor
                                   on it, whether g stands for it (LAW corner) */
  double fg, dfg;               /* Fat: its step as it glides, the step's step */
  double mk, ga, dga, mlc, mm, mfr, mc, mgg, mcomp, mp[5], my[5]; /* Mgf, MgX (LAW mg): feedback; Drive (1 + k) as it
                                   glides and its step; the 20 Hz cut's coefficient and state; the last corner worked
                                   out, its c, g and feedback factor; the stages' bent outputs a frame ago; the stages */
  double nl, nr;                /* the voice's analogue noise this frame, m L and m R (LAW jpt ladder, statement 8) */
  double jk, djk, jd, djd, jm[5], djm[5], jc[3], je; /* Jpt (LAW jpt ladder): its feedback and Drive as they glide and
                                   their steps, the mode's mix and its step, its three low cuts' states, its limiter */
  float cd[TR_COMB_N];          /* its delay line */
} tr_filt;

/* LAW svf resonance (fitted on `filter/Svf L2|B2|H2 res N`, 0.04-0.17 dB rms): Res against the Q of the first stage,
 * read between the points on the logarithm of the damping 1/Q. Past 100 % the damping runs on to nothing (the original
 * then rings on its own; held here at Q 500 until the `ring` group is read) */
static const double TR_SVF_R[] = { 0, .2, .4, .5, .7, .8, .9, 1.0 };
static const double TR_SVF_Q[] = { 0.58, 1.40, 2.25, 2.90, 5.20, 7.60, 13.1, 44.0 };
/* LAW MgX feedback (fitted on `filter/MgX L2|L4 res N`, 0.2-0.5 dB rms): Res against the ladder's feedback */
static const double TR_MGX_K[] = { 0, 0.59, 1.37, 1.84, 2.87, 3.37, 3.82, 4.0 };
/* LAW ladder modes (the lab's `filter` takes, Mgf, MgX and Jpt in all eight modes at Res 0 to 90, each overtone against
 * the saw with the filter off; with the cutoff, feedback and gains below: within 0.2 dB to 8 kHz, MgX at Res 50 within
 * 0.4). The stages' outputs are mixed, so every mode shares the loop's (1 + s)^4 + k. Their phase, overtone by overtone
 * (`phaselook`), settles two: B2 comes out turned over, and P4 is the ladder's own input, the sound less its feedback
 * (flat at Res 0, a peak as it rises; no phase turn at all, where the all-pass (1 - s)^4 of the same gains turned the
 * wave 22 samples late). A mode whose mix is s^n over the loop, n in TR_TAPN, stands LAW_TAP_S dB under the low passes
 * for each power of s (H4 1.2 dB, B4 and H2 0.6, B2 0.3), and every mode but the low passes LAW_TAP_R dB more at
 * 100 %. The notch, (s^2 + 1)^2 = s^4 + 2 s^2 + 1, takes its high pass part at the level of s^4, its low pass part as
 * L4 and the middle at the root of the two, so that it still cancels whole (a little above the cutoff, as theirs) */
static const double TR_TAPS[FM_PER][5] = {
  { 0, 0, 1, 0, 0 }, { 0, 0, 0, 0, 1 }, { 0, -1, 1, 0, 0 }, { 0, 0, 2, -4, 2 },
  { 1, -2, 1, 0, 0 }, { 1, -4, 6, -4, 1 }, { 1, 0, 0, 0, 0 }, { 1, -4, 8, -8, 4 },
};
static const int TR_TAPN[FM_PER] = { 0, 0, 1, 2, 2, 4, 0, 4 };
static double tr_lad_level(int mode, double r) {
  return mode == FM_L2 || mode == FM_L4 ? 1 : pow(10, (LAW_TAP_S * TR_TAPN[mode] + LAW_TAP_R * r) / 20);
}
/* LAW MgX level by Res (the same takes, its low passes): dB against (1 + feedback)^0.75, at the points of TR_SVF_R */
static const double TR_MGX_G[] = { -0.35, 0.3, 0.3, 0.35, 0.15, 0.05, -0.1, -0.1 };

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
/* the comb's bend: held to 2.281, v - (0.4 v)^3, twice; flat at 1.296 (LAW comb) */
static inline double tr_comb_P1(double v) { v = v > 2.281 ? 2.281 : v < -2.281 ? -2.281 : v; return v - 0.064 * v * v * v; }
static inline double tr_comb_P(double v) { return tr_comb_P1(tr_comb_P1(v)); }
static inline double tr_comb_C(double k, double N) { double c = k / N; return c < 0.7 ? c : 0.7; }

/* LAW corner (cypher2-q10-answer.md statements 1, 2, 4): the corner in Hz, worked out once a block, glides to its new
 * value in a straight line over the block (n frames; a jump at a note's start), and so does the Mgf and MgX ladder's
 * drive and Fat's step; Res moves once a block. Oscillator 3's push is added to it in Hz each frame (tr_filt_run), and
 * only then is the sum held: the ladders to 0..0.2 of the rate, Svf takes its size first (a push below nothing folds
 * back up), Fat adds the push to its step, the comb to its feedback. There is no lowest corner */
static inline void tr_filt_set(tr_filt *f, int modeval, double hz, double res, double drive, double fs, int n, int jump) {
  int kind = modeval / FM_PER, mode = modeval % FM_PER, same = !jump && n > 0 && f->kind == kind && f->fs == fs;
  double r = res < 0 ? 0 : res, fe;
  if (LAW_JQ && kind == FT_JPT) {
    /* LAW jpt ladder (cypher2-q13 statements 2, 3, 7): feedback 4.03 x Res held to 0..32, in one line below and above
     * 100 %, Drive a plain gain; both, and the corner, glide in a straight line over each block, and the mode's mix a
     * tenth of the way to the mode's in each block, in a line too. All of it, with every state, starts from nothing when
     * the filter's kind is set (a load) or changed; a new note sets nothing back */
    double k = 4.03 * r;
    if (k > 32) k = 32;
    if (f->kind != FT_JPT) {
      memset(f->my, 0, sizeof f->my); memset(f->mp, 0, sizeof f->mp); memset(f->jm, 0, sizeof f->jm); memset(f->jc, 0, sizeof f->jc);
      f->hz = f->jk = f->jd = f->je = 0; f->mfr = -1;
    }
    f->kind = kind; f->mode = mode; f->fe = hz; f->fs = fs;
    if (jump || n < 1) n = 64;          /* a note starting within a block glides as over a whole one (of 64 frames) */
    f->dhz = (hz - f->hz) / n; f->djk = (k - f->jk) / n; f->djd = (drive - f->jd) / n;
    for (int i = 0; i < 5; i++) f->djm[i] = 0.1 * (TR_TAPS[mode][i] - f->jm[i]) / n;
    return;
  }
  if (same) f->dhz = (hz - f->hz) / n; else { f->hz = hz; f->dhz = 0; }
  f->gok = 0; f->fx = 1;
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
    f->fe = hz; f->fs = fs;
    { double g = tr_fat_g(hz, fs); if (same) f->dfg = (g - f->fg) / n; else { f->fg = g; f->dfg = 0; } }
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
    fe = hz * (1 + 0.022 * (f->k1 > 0 ? f->k1 : 0)); f->fx = 1 + 0.022 * (f->k1 > 0 ? f->k1 : 0);
    f->out = (mode == FM_L2 || mode == FM_L4) ? 0 : (mode == FM_B2 || mode == FM_B4) ? 1 : (mode == FM_H2 || mode == FM_H4) ? 2 : mode == FM_P4 ? 3 : 4;
    /* LAW svf gain: what goes in, as Drive sets it (no make-up: Drive -30 dB is 30 dB down) */
    f->gin = drive;
  } else if (LAW_MG && (kind == FT_MGF || kind == FT_MGX)) {
    /* LAW mg (cypher2-q10-answer.md statements 5 to 9; the lab's `filter`, `drive` and `ring`): feedback 4.02 x Res
     * (MgX 0.65 of it), held to 0..32 and running on past 100 %, made up by (1 + k) at the input, with Drive as a plain
     * gain; MgX takes a quarter of that. The modes are the plain mixes of the stages' bent outputs */
    double k = 4.02 * r * (kind == FT_MGX ? 0.65 : 1), ga;
    if (k > 32) k = 32;
    ga = drive * (1 + k) * (kind == FT_MGX ? 0.25 : 1);
    if (same) f->dga = (ga - f->ga) / n; else { f->ga = ga; f->dga = 0; }
    f->mk = k; f->mlc = 1 - exp(-2 * TR_PI * 20 / fs); f->mfr = -1;
    for (int i = 0; i < 5; i++) f->tc[i] = TR_TAPS[mode][i];
    f->fe = hz; f->fs = fs; return;
  } else if (kind == FT_MGF || kind == FT_MGX || kind == FT_JPT) {
    double rr = r > 1 ? 1 : r;
    /* LAW ladder feedback (`Jpt|Mgf L2|L4|B2 res N`): 4 x Res, as a ladder that rings at 4, and nothing at Res 0 (the
     * pass band's last octave below the cutoff sits 0.4 dB under a feedback of 0.04) */
    double kb = kind == FT_MGX ? (r <= 1 ? tr_filt_tab(TR_MGX_K, r, 0) : 4.0 + LAW_RING_SX * (r - 1)) : 4 * r;
    double kc = kb > 3.98 ? 3.98 : kb, w = (r - 0.95) / 0.05, c[3];
    /* LAW ladder gain (the same takes, the low passes' pass band, within 0.1 dB at Res 0 to 90): Jpt 3.5 dB over Drive
     * and nothing made up; Mgf 0.9 dB under, the feedback's loss made up in full; MgX 0.4 dB over, made up by
     * (1 + feedback)^0.75 and TR_MGX_G. Then each mode's level (TR_TAPN) */
    f->gin = drive * (kind == FT_JPT ? 1.492 : kind == FT_MGF ? 0.90 * (1 + kc) : 1.047 * pow(1 + kc, 0.75));
    { double gx = kind == FT_MGX ? pow(10, tr_filt_tab(TR_MGX_G, r, 0) / 20) : 1, h = tr_lad_level(FM_N4, rr);
      for (int n = 0; n < 5; n++)
        f->tc[n] = gx * (mode != FM_N4 ? TR_TAPS[mode][n] * tr_lad_level(mode, rr)
                                       : TR_TAPS[FM_H4][n] * h + TR_TAPS[FM_B4][n] * sqrt(h) + TR_TAPS[FM_L4][n]); }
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
    /* LAW ladder cutoff (the same takes, with the modes' levels; Jpt and Mgf L4 at nine cutoffs): on the mark at every
     * resonance (a fit without the levels had put it 3.8 % low at rest) */
    fe = hz;
    if (r >= 1) f->fx = pow(2, (r < 1.1 ? c[0] + (c[1] - c[0]) * (r - 1) / 0.1 : c[1] + (c[2] - c[1]) * (r - 1.1) / 0.2) / 1200);
    fe *= f->fx;
  } else if (kind == FT_COMB) {
    /* LAW comb (statements 1-5 of the code reading trio-lab `questions/cypher2-q3-answer.md`, held against the lab's 88
     * `comb` takes: overtones to 12 kHz within 0.02 dB, Drive takes 0.06 dB, the ring at 110 % within 0.01 dB and
     * 0.01 cent). In the original's unit (LAW_FAT_IN), one step a sample: the line is read N steps back with a cubic;
     * a low cut, y -= m, m += C(0.25) y; in D and H two like low-passes, s += C(32) (in - s); the mode's output from y;
     * into the line goes P(g y + P(D x)). C(k) = min(k / N, 0.7), so every filter follows the pitch. g = 1.025 Res^2,
     * Res held to 120 %, turned over in the -Ve modes. N = rate / f', f' = f, 1.05 f in D and H (the damping's lag),
     * twice that in the -Ve modes (a turned-over loop sounds an octave down). L and H filter outside the loop: L takes
     * e y + 2 e^2 w (e = 0.5 / (1 + g at +), y turned over in -VeL, w what went into the line 3 steps back) through two
     * like low-passes at C(16), on the plain loop; H takes y through two like low cuts at C(4), on D's loop. Not read
     * yet: how g and N glide within a note (statement 7), and inputs shared by all voices that were zero here */
    int m = mode & 3; double r2 = r > 1.2 ? 1.2 : r, fp = (hz < 1 ? 1 : hz) * (mode >= 4 ? 2 : 1) * (m == 1 || m == 3 ? 1.05 : 1), t;
    f->cmd = m; f->cneg = mode >= 4;
    t = fs / fp; f->cn0 = t; f->fe = fp; f->fs = fs;
    f->cn = t < 2 ? 2 : t > TR_COMB_N - 4 ? TR_COMB_N - 4 : t;
    f->cg = (f->cneg ? -1 : 1) * 1.025 * r2 * r2; f->ce = 0.5 / (1 + 1.025 * r2 * r2);
    f->gin = drive * LAW_FAT_IN; return;
  } else { f->gin = 1; f->g = 0; return; }
  f->fe = fe; f->fs = fs;
}

static inline double tr_svf1(double *s, double g, double k, double x, int out) {
  double hp = (x - (k + g) * s[0] - s[1]) / (1 + g * (k + g)), v1 = g * hp, bp = v1 + s[0], v2 = g * bp, lp = v2 + s[1];
  s[0] = bp + v1; s[1] = lp + v2;
  switch (out) { case 0: return lp; case 1: return bp; case 2: return hp; case 3: return lp - hp; default: return lp + hp; }
}


/* LAW mg bend (statement 8): each stage's output held to -8..8 and bent, oddly by v + (|v|/1024 - 1/64) v^3 and evenly by
 * a share of its square, a share of its own for each of the five (the input's, then the four stages'): the even
 * overtones as the original makes them */
static const double TR_MG_B[5] = { -0.05, -0.23, -0.33, -0.19, -0.38 };
static inline double tr_mg_bend(double v, double b) {
  double s; v = v > 8 ? 8 : v < -8 ? -8 : v;
  s = v + (fabs(v) / 1024 - 1.0 / 64) * v * v * v;
  return s + b * s * s / 8;
}
/* LAW mg, one frame (statements 5 to 7): the corner and push as a share fr of the rate, c = 1 - e^(-2 pi fr), the stages'
 * step g a quartic in c; the input halved, through a 20 Hz cut, less k times what comes round times a factor that falls
 * as the corner rises (to 0.86 at 16.7 kHz); then four stages, each moved by g times 0.74 of what enters it now and 0.26
 * of what entered it a frame ago, less its own output a frame ago. What comes round is the fourth stage's output a frame
 * ago, in MgX through a curve of its own. Out twice the mode's mix, Mgf 0.9 of it and MgX 4 times it, no clip after */
static inline double tr_mg_run(tr_filt *f, double x, double fm) {
  double fr = (f->hz + fm) / f->fs, u, b, p[5], o = 0;
  fr = fr < 0 ? 0 : fr > 0.2 ? 0.2 : fr;
  if (fr != f->mfr) {
    double c = 1 - exp2(-9.0647202 * fr);
    f->mfr = fr; f->mc = c;
    f->mgg = c * (0.99154902 + c * (0.111105 + c * (-0.131474 + 0.393442 * c)));
    f->mcomp = 1.00175 - c * (0.063535303 + c * (0.0408209 + 0.22 * c));
  }
  f->ga += f->dga;
  u = 0.5 * x * f->ga - f->mm; f->mm += f->mlc * u;
  if (f->kind == FT_MGF) b = f->mp[4];
  else { double t = 10 * (f->mp[4] + 0.1); t += t >= 0 ? 1 : -1; b = 0.1 * (0.65 * (t - 1 / (t * t * t)) - 0.1); }
  u -= b * f->mk * f->mcomp;
  p[0] = tr_mg_bend(u, TR_MG_B[0]);
  for (int i = 1; i < 5; i++) {
    f->my[i] += f->mgg * (0.74 * p[i - 1] + 0.26 * f->mp[i - 1] - f->mp[i]);
    p[i] = tr_mg_bend(f->my[i], TR_MG_B[i]);
  }
  for (int i = 0; i < 5; i++) { o += f->tc[i] * p[i]; f->mp[i] = p[i]; }
  return 2 * (f->kind == FT_MGF ? 0.9 : 4) * o;
}

/* LAW jpt ladder (cypher2-q13-answer.md statements 1 to 8, held by the reader against the lab's `jptlow`, `jptlow2`,
 * `filter`, `ring` and `drive` takes: spectrum within 0.02-0.11 dB, the ring's pitch within 0.04 cents from 32 Hz to
 * 4.2 kHz). In the original's unit, where a full oscillator peaks at 0.5 (half of ours), one frame:
 * - the corner and push as cycles a frame f, with 0.125 m R of the noise, held to 0..0.2; c = 1 - 2^(-9.0647202 f) by
 *   a rough power: the whole part rounded down, the rest by a cubic that is right at both ends and a little steep
 *   near the top (it puts the ring's pitch where the original's is; Mgf and MgX keep the exact power);
 * - what comes round, k h y4 of the frame before (h falling with c, as Mgf's), held to 2.281 and bent t - (0.4 t)^3
 *   twice, which holds a ring's size, so there is no law of its own past 100 %;
 * - in, a quarter of Drive times the sound and m R, through a 2.5 Hz cut, less what comes round; no make-up, no bend;
 * - four stages, each moved by g times its step bent: 0.74 of what enters it now and 0.26 of what entered it a frame
 *   ago, less itself, with the noise m L, m R, m L, m R; held to 12, bent oddly and by a share of its square (the
 *   even overtones), the stage itself not bent;
 * - out, twice the mode's plain mix, a 2.5 Hz cut, a limiter that closes and opens over about 1000 frames, a soft
 *   bend o - o |o| / 8, a third cut, and 3 times that */
static const double TR_JQ_B[5] = { 0, 0.041666668, 0.039166667, 0.041666668, 0.040833335 };
static inline double tr_jq_run(tr_filt *f, double x, double fm) {
  double fr = (f->hz + fm) / f->fs + 0.125 * f->nr, p[5], o = 0, t, u, a = 0.000178 * 88200 / f->fs;
  const double n4[5] = { 0, f->nl, f->nr, f->nl, f->nr };
  fr = fr < 0 ? 0 : fr > 0.2 ? 0.2 : fr;
  if (fr != f->mfr) {
    double z = -9.0647202 * fr, w = floor(z), r = z - w, c = 1 - ldexp(1 + r * (0.69606566 + r * (0.22449434 + 0.079440236 * r)), (int)w);
    f->mfr = fr; f->mc = c;
    f->mgg = c * (0.99154902 + c * (0.111105 + c * (-0.131474 + 0.393442 * c)));
    f->mcomp = 1.00175 - c * (0.063535303 + c * (0.0408209 + 0.22 * c));
  }
  f->jk += f->djk; f->jd += f->djd;
  t = tr_comb_P(f->jk * f->mcomp * f->mp[4]);
  u = 0.25 * f->jd * (0.5 * x + f->nr);
  u -= f->jc[0]; f->jc[0] += a * u;
  p[0] = u - t;
  for (int i = 1; i < 5; i++) {
    double v = 0.74 * p[i - 1] + 0.26 * f->mp[i - 1] - f->my[i] + n4[i];
    v = v > 12 ? 12 : v < -12 ? -12 : v;
    v += (0.00028935185 * fabs(v) - 0.0069444445) * v * v * v;
    f->my[i] += f->mgg * (v - TR_JQ_B[i] * v * v);
    p[i] = f->my[i];
  }
  for (int i = 0; i < 5; i++) { f->jm[i] += f->djm[i]; o += f->jm[i] * p[i]; f->mp[i] = p[i]; }
  o *= 2;
  o -= f->jc[1]; f->jc[1] += a * o;
  { double e = f->je * (1 - 0.001 * 88200 / f->fs), m = 1.1 * fabs(o);
    e += 0.001 * 88200 / f->fs * ((m > e ? m : e) - e); f->je = e;
    if (e > 1) o /= e; }
  o -= o * fabs(o) / 8;
  o -= f->jc[2]; f->jc[2] += a * o;
  return 3 * o / 0.5;
}

/* one frame of a filter; fm: oscillator 3's push in Hz (statement 3) */
static inline double tr_filt_run(tr_filt *f, double x, double fm) {
  double *s = f->s;
  f->hz += f->dhz;
  if (LAW_MG && (f->kind == FT_MGF || f->kind == FT_MGX)) return tr_mg_run(f, x, fm);
  if (LAW_JQ && f->kind == FT_JPT) return tr_jq_run(f, x, fm);
  if (f->kind == FT_SVF || f->kind == FT_MGF || f->kind == FT_MGX || f->kind == FT_JPT) {
    if (!f->gok || f->dhz != 0 || fm != 0) {
      double e = f->hz + fm;
      e = f->kind == FT_SVF ? fabs(e) : e < 0 ? 0 : e;
      if (e > 0.2 * f->fs) e = 0.2 * f->fs;
      f->g = tan(TR_PI * e * f->fx / f->fs); f->gok = fm == 0;
    }
  } else if (f->kind == FT_FAT) { f->fg += f->dfg; f->g = f->fg + fm / f->fs; }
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
    double N = f->cn, t, y, o, a; int i = (int)N; const float *L = f->cd; const int K = TR_COMB_N - 1, w = f->cw;
    t = N - i;                  /* the cubic through the samples i - 1 .. i + 2 steps back */
    y = -t * (t - 1) * (t - 2) / 6 * L[(w - i + 1) & K] + (t + 1) * (t - 1) * (t - 2) / 2 * L[(w - i) & K]
        - (t + 1) * t * (t - 2) / 2 * L[(w - i - 1) & K] + (t + 1) * t * (t - 1) / 6 * L[(w - i - 2) & K];
    y -= f->cm; f->cm += tr_comb_C(0.25, N) * y;
    if (f->cmd & 1) { a = tr_comb_C(32, N); f->cl[0] += a * (y - f->cl[0]); f->cl[1] += a * (f->cl[0] - f->cl[1]); y = f->cl[1]; }
    if (f->cmd == 2) {
      double u = (f->cneg ? -f->ce : f->ce) * y + 2 * f->ce * f->ce * L[(w - 3) & K];
      a = tr_comb_C(16, N); f->co[0] += a * (u - f->co[0]); f->co[1] += a * (f->co[0] - f->co[1]); o = f->co[1];
    } else if (f->cmd == 3) {
      a = tr_comb_C(4, N); f->co[0] += a * (y - f->co[0]); o = y - f->co[0]; f->co[1] += a * (o - f->co[1]); o -= f->co[1];
    } else o = y;
    f->cd[w] = (float)tr_comb_P((f->cg + 3 * fm / f->fs) * y + tr_comb_P(x)); f->cw = (w + 1) & K;
    return o / LAW_FAT_IN;
  }
  if (f->kind == FT_MGF || f->kind == FT_MGX || f->kind == FT_JPT) {
    double g = f->g, G = g / (1 + g), b = 1 / (1 + g), G4 = G * G * G * G, S, u, y[5], o = 0; const double *c = f->tc;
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
