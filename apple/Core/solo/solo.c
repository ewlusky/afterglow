/* solo.c - SOLO, the engine: voices, what moves them, and the sound. See solo.h and README.md.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "solo_dsp.h"
#include "../rack/rack.h"
#include "../band/band_arp.h"
#include "../band/band_seq.h"

/* ================= the way down to the output rate ================= */
/* LAW way down: a half-band filter made of two chains of all-passes, nine coefficients, a twentieth of the voices'
 * rate from pass to stop. Measured on the instrument's saw: what lies just over half the output rate comes back
 * 1.8, 7.6, 16.5, 26.2 and 36.4 dB down at 21976, 22238, 22500, 22761 and 23023 Hz (this design: within 0.1 dB), and
 * the overtones run late towards the top exactly as this design makes them (within a degree up to 20 kHz).
 * The coefficients follow from those two numbers by the elliptic half-band formulas of Valenzuela and Constantinides
 * (IEE Proc. G, 1983). */
#define DEC_N 9
#define LAW_DEC_BAND 0.05
static double DEC[DEC_N];
static int tables_done;
void so_tables(void) {
  if (tables_done) return;
  double k = tan((1 - LAW_DEC_BAND * 2) * PI / 4); k *= k;
  double kk = sqrt(sqrt(1 - k * k)), e = 0.5 * (1 - kk) / (1 + kk), e4 = e * e * e * e, q = e * (1 + e4 * (2 + e4 * (15 + 150 * e4)));
  int order = DEC_N * 2 + 1;
  for (int c = 1; c <= DEC_N; c++) {
    double num = 0, den = 0.5, t; int i = 0, j = 1;
    do { t = pow(q, i * (i + 1)) * sin((i * 2 + 1) * c * PI / order) * j; num += t; j = -j; i++; } while (fabs(t) > 1e-20);
    i = 1; j = -1;
    do { t = pow(q, i * i) * cos(i * 2 * c * PI / order) * j; den += t; j = -j; i++; } while (fabs(t) > 1e-20);
    double w = num * sqrt(sqrt(q)) / den; w *= w;
    double x = sqrt((1 - w * k) * (1 - w / k)) / (1 + w);
    DEC[c - 1] = (1 - x) / (1 + x);
  }
  tables_done = 1;
}
/* two voice-rate samples in, one out: the later one goes down the even chain, the earlier one down the odd chain */
typedef struct { double x[DEC_N], y[DEC_N]; } so_dec;
static inline float dec_run(so_dec *d, float first, float second) {
  double a = second, b = first;
  for (int i = 0; i < DEC_N; i += 2) { double y = DEC[i] * (a - d->y[i]) + d->x[i]; d->x[i] = a; d->y[i] = y; a = y; }
  for (int i = 1; i < DEC_N; i += 2) { double y = DEC[i] * (b - d->y[i]) + d->x[i]; d->x[i] = b; d->y[i] = y; b = y; }
  return (float)(0.5 * (a + b));
}


/* LAW filter modes (measured, group filter: each of the 22 at Res 0, a low saw's overtones against the same saw with the
 * filter off): every mode is zeros over the same four poles at the cutoff, N(s) / (1 + s)^4, as the maker's manual says
 * of its pole mixing. Beside each line is N; "an octave apart" in the manual is a notch at half or twice the cutoff.
 * Here N is written as the mix of what goes into the first stage and what stands after stages 1..4. */
const so_fmode so_fmodes[FM_COUNT] = {
  [FM_L2] = { { 0, 0, 1, 0, 0 } },                               /* (1+s)^2 */
  [FM_L4] = { { 0, 0, 0, 0, 1 } },                               /* 1 */
  [FM_B2] = { { 0, -1, 1, 0, 0 } },                              /* -s(1+s)^2 */
  [FM_B4] = { { 0, 0, 2, -4, 2 } },                              /* 2s^2 */
  [FM_H2] = { { 1, -2, 1, 0, 0 } },                              /* s^2(1+s)^2 */
  [FM_H4] = { { 1, -4, 6, -4, 1 } },                             /* s^4 */
  [FM_P2] = { { 1, 0, 0, 0, 0 } },                               /* (1+s)^4 */
  [FM_NP2] = { { 1, -2, 3, -2, 1 } },                            /* (1+s+s^2)^2 */
  [FM_N2P2T] = { { 1, -2, 1.25f, 0, 0 } },                       /* (1/4+s^2)(1+s)^2 */
  [FM_N2L2T] = { { 0, 0, 4, -8, 5 } },                           /* 1+4s^2 */
  [FM_N2H1L1T] = { { 0, -2, 6, -6.5f, 2.5f } },                  /* -s(1/2+2s^2) */
  [FM_P2N2T] = { { 0.25f, -0.5f, 1.25f, 0, 0 } },                /* (1+s)^2(1+s^2/4) */
  [FM_H2N2T] = { { 1, -4, 10, -12, 5 } },                        /* s^2(4+s^2) */
  [FM_H1L1N2T] = { { 0, -0.5f, 1.5f, -3.5f, 2.5f } },            /* -s(2+s^2/2) */
  [FM_N2P2N2T] = { { 1, -4, 10.25f, -12.5f, 6.25f } },           /* (1+4s^2)(1+s^2/4) */
  [FM_N2] = { { 1, -2, 2, 0, 0 } },                              /* (1+s^2)(1+s)^2 */
  [FM_N4] = { { 1, -4, 8, -8, 4 } },                             /* (1+s^2)^2 */
  [FM_N2L2] = { { 0, 0, 1, -2, 2 } },                            /* 1+s^2 */
  [FM_H2N2] = { { 1, -4, 7, -6, 2 } },                           /* s^2(1+s^2) */
  [FM_H1N2L1] = { { 0, -2, 6, -8, 4 } },                         /* -2s(1+s^2) */
  [FM_N2N2AT] = { { 0.25f, -1, 2.75f, -3.5f, 2.5f } },           /* (1+s^2)(1+s^2/4) */
  [FM_N2N2BT] = { { 1, -4, 7.25f, -6.5f, 2.5f } },               /* (1/4+s^2)(1+s^2) */
};

/* ================= LFO ================= */
float so_lfo_shape(int mode, double p, float r0, float r1) {
  float x;
  switch (mode) {
  case LF_SIN: return (float)sin(2 * PI * p);
  case LF_COS: return (float)cos(2 * PI * p);
  case LF_TRIS: return (float)(p < 0.25 ? 4 * p : p < 0.75 ? 2 - 4 * p : 4 * p - 4);
  case LF_TRIC: return (float)(p < 0.5 ? 1 - 4 * p : 4 * p - 3);
  case LF_ARCS: x = (float)(p < 0.25 ? 4 * p : p < 0.75 ? 2 - 4 * p : 4 * p - 4); return (float)(2 / PI * asin(x));  /* LAW lfo: an arc is the arcsine of the triangle */
  case LF_ARCC: x = (float)(p < 0.5 ? 1 - 4 * p : 4 * p - 3); return (float)(2 / PI * asin(x));
  case LF_SAWUP: return (float)(2 * p - 1);
  case LF_SAWDN: return (float)(1 - 2 * p);
  case LF_SQR: return p < 0.5 ? 1.f : -1.f;
  case LF_SNHW: case LF_SNHP: case LF_SNHB: return r0;                                  /* LAW lfo: sample and hold plays the point drawn a turn ago */
  case LF_STABW: case LF_STABP: case LF_STABB: return (float)(r1 + (r0 - r1) * p);      /* LAW lfo: a stab jumps to the new point, then runs straight back to the last */
  case LF_RAMPW: case LF_RAMPP: case LF_RAMPB: return (float)(r0 + (r1 - r0) * p);      /* LAW lfo: a ramp runs straight from the last point to the new one */
  default: return r1;
  }
}
/* LAW lfo: the dice. A draw is floor(x / 512) / 2^22 - 1, then x = x * 196314163 + 907633515 (32 bits) */
static float lfo_draw(so_lfo *l) { float r = (float)((double)(l->x >> 9) / 4194304.0 - 1); l->x = l->x * 196314163u + 907633515u; return r; }
static int lfo_kind(int mode) {               /* 0 none, 1 white, 2 pink, 3 brown */
  switch (mode) {
  case LF_SNHW: case LF_STABW: case LF_RAMPW: case LF_WHITE: return 1;
  case LF_SNHP: case LF_STABP: case LF_RAMPP: case LF_PINK: return 2;
  case LF_SNHB: case LF_STABB: case LF_RAMPB: case LF_BROWN: return 3;
  }
  return 0;
}
/* LAW lfo: pink takes two draws a and b; of 16 places it uses the one numbered by how often 2 divides the call count,
   the sum gains a and loses what that place held (kept to -4..4), a goes in, and pink = (sum + b) / 5. Brown is a walk
   kept to -20..20, heard at a tenth. */
static float lfo_gen(so_lfo *l, int kind) {
  if (kind == 1) return lfo_draw(l);
  if (kind == 2) {
    float a = lfo_draw(l), b = lfo_draw(l); unsigned c = l->pcount++; int i = 0;
    while (!(c & 1) && i < 15) { c >>= 1; i++; }
    l->psum += a - l->pk[i]; if (l->psum > 4) l->psum = 4; if (l->psum < -4) l->psum = -4; l->pk[i] = a;
    return 0.2f * (l->psum + b);
  }
  l->walk += lfo_draw(l); if (l->walk > 20) l->walk = 20; if (l->walk < -20) l->walk = -20;
  return l->walk / 10;
}
/* LAW lfo: Width bends time inside the turn, v = (R(k t) - 1) / (2^k - 1), R a rough 2^x, with k from exactly two Newton steps
   towards v(1/2 + Width/2) = 1/2, from k = 1 (or -1 for a minus Width); k nearer 0 than 0.01 is 0.01 */
double so_lfo_k(double pw) {
  double x = 0.5 + pw / 2, k = pw >= 0 ? 1 : -1, L2 = log(2.0);
  if (x < 0.01) x = 0.01; if (x > 0.99) x = 0.99;
  for (int i = 0; i < 2; i++) {
    double ex = exp2(k * x), e1 = exp2(k), g = (ex - 1) / (e1 - 1) - 0.5;
    double d = L2 * (x * ex * (e1 - 1) - (ex - 1) * e1) / ((e1 - 1) * (e1 - 1));
    if (d == 0 || !isfinite(d)) break;
    k -= g / d;
  }
  if (fabs(k) < 0.01) k = 0.01;
  return k;
}
/* the place in the turn, 0..1, from a count over a pair of turns: Swing first, then Width.
   LAW lfo: Swing s makes the first turn of each pair last 1 + s/2 and the second 1 - s/2 (s/2 kept to 0.98) */
double so_lfo_v(double c, double swing, double k) {
  double s = swing / 2, t;
  if (s > 0.98) s = 0.98; if (s < -0.98) s = -0.98;
  c -= 2 * floor(c / 2);
  t = c < 1 + s ? c / (1 + s) : (c - 1 - s) / (1 - s);
  if (t >= 1) t = 0.999999999;
  double x = k * t, n = floor(x), f = x - n;          /* LAW lfo: the bend's 2^(k t) is a rough cubic 2^x (2^k is exact) */
  double v = (ldexp(1 + f * (0.69606566 + f * (0.22449434 + f * 0.079440236)), (int)n) - 1) / (exp2(k) - 1);
  return v < 0 ? 0 : v > 1 ? 1 : v;
}
/* one output's value for this block; o = 0 main, 1 sub; draw = this block draws for it */
static float lfo_value(so_lfo *l, int o, int mode, double v, int draw) {
  int kind = lfo_kind(mode);
  if (!kind) return so_lfo_shape(mode, v, 0, 0);
  if (draw) {
    float r = lfo_gen(l, kind); l->last[o] = r;
    if (mode < LF_WHITE) { memmove(l->line[o], l->line[o] + 1, 4 * sizeof(float)); l->line[o][4] = r; }
  }
  if (mode >= LF_WHITE || mode == LF_SNHB) return l->last[o];      /* LAW lfo: SnH-Brown takes its new value at once */
  float F = l->line[o][0], G = l->line[o][1];                        /* LAW lfo: held noises play a line of five: four turns late */
  if (mode == LF_SNHW || mode == LF_SNHP) return F;
  if (mode == LF_STABW || mode == LF_STABP || mode == LF_STABB) return (float)(G + (F - G) * v);
  return (float)(F + (G - F) * v);
}
#ifndef LAW_LFO_BLOCK
#define LAW_LFO_BLOCK 64      /* voice samples in a block */
#endif
#ifndef LAW_LFO_ROUND
#define LAW_LFO_ROUND 128     /* LAW lfo: over 10 Hz a turn lasts a whole number of 128 output frames (Strobe2: 20, 40, 64 Hz
                                 run at 20.27, 38.28, 68.91 Hz; Cypher2's reading says 64 voice samples) */
#endif
static void lfo_block(so_lfo *l, const so_lfoctx *c, long long at, double hz, int mode, double pw, double swing, double phase, int submode, double ratio) {
  double br = c->vrate / SO_OS / LAW_LFO_ROUND;
  if (hz > 10.00001) hz = br / floor(br / hz + 0.5);           /* LAW lfo: over 10 Hz (10 itself runs true) a turn is a whole number of LAW_LFO_ROUND frames */
  if (l->blen > 0) { double d = hz * l->bpos / c->vrate; l->cnt += d; l->sc += d * ratio; }      /* the last block's move */
  l->cnt -= 2 * floor(l->cnt / 2); l->sc -= 2 * floor(l->sc / 2);
  int re = l->restart;
  if (re) { l->cnt = phase; l->sc = 0; l->restart = 0; }       /* LAW lfo: a restart puts the main at Phase, the sub at 0 */
  if (pw != l->pw) { l->pw = pw; l->k = so_lfo_k(pw); }
  double vm = so_lfo_v(l->cnt, swing, l->k), vs = so_lfo_v(l->sc, swing, l->k);
  /* LAW lfo: draws, main first then sub: plain noises every block, held ones when their turn starts, all at a restart */
  int dm = re ? lfo_kind(mode) != 0 : mode >= LF_WHITE ? 1 : lfo_kind(mode) && l->v[0] >= 0.5 && vm < 0.5;
  float am = lfo_value(l, 0, mode, vm, dm);
  int ds = re ? lfo_kind(submode) != 0 : submode >= LF_WHITE ? 1 : lfo_kind(submode) && l->v[1] >= 0.5 && vs < 0.5;
  float as = lfo_value(l, 1, submode, vs, ds);
  l->v[0] = (float)vm; l->v[1] = (float)vs;
  l->gate = vm < 0.5 ? 1.f : 0.f;
  /* the plan for this block: buffers of 512 frames, the clock's ticks, at most 64 */
  long long len = LAW_LFO_BLOCK, bufv = 512 * 2, nb = (at / bufv + 1) * bufv;
  if (nb - at < len) len = nb - at;
  { double T = c->vrate / 2 * 60 / (c->bpm > 1 ? c->bpm : 120) / 96;          /* a tick, in output frames */
    long long o = at / 2, k = (long long)floor(o / T) + 1, nt;
    while ((nt = 2 * (long long)floor(k * T)) <= at) k++;
    if (nt - at < len) len = nt - at; }
  float now0 = l->out, now1 = l->sub;
  l->from[0] = now0; l->from[1] = now1;
#if LAW_LFO_SOON
  l->to[0] = am; l->to[1] = as;
#else
  l->to[0] = l->next[0]; l->to[1] = l->next[1];
#endif
  l->next[0] = am; l->next[1] = as;
  l->blen = (int)len; l->bpos = 0;
}
void so_lfo_run(so_lfo *l, const so_lfoctx *c, long long at, int n, double hz, int mode, double pw, double swing, double phase, int submode, double ratio) {
  long long end = at + n, cut = c->cut;
  if (at < l->at) at = l->at;                     /* (a voice that stood still does not catch up: it stood still) */
  if (cut >= 0 && cut <= l->cutseen) cut = -1;     /* a cut already made */
  if (cut >= 0 && cut < at) cut = at;              /* an event since the last look: the block is cut here */
  while (at < end) {
    if (at == cut) { l->cutseen = c->cut; cut = -1; if (l->bpos > 0 || l->restart) lfo_block(l, c, at, hz, mode, pw, swing, phase, submode, ratio); }
    if (l->bpos >= l->blen || l->restart) lfo_block(l, c, at, hz, mode, pw, swing, phase, submode, ratio);
    long long step = l->blen - l->bpos; if (step > end - at) step = end - at;
    if (cut > at && cut - at < step) step = cut - at;
    if (step < 1) step = 1;
    l->bpos += (int)step; at += step;
    double q = l->blen > 0 ? (double)l->bpos / l->blen : 1; if (q > 1) q = 1;
    l->out = (float)(l->from[0] + (l->to[0] - l->from[0]) * q); l->sub = (float)(l->from[1] + (l->to[1] - l->from[1]) * q);
  }
  l->at = end;
}

/* ================= the voice ================= */
typedef struct { double pm, ps; } so_unit;
enum { W_MAIN, W_SIN, W_TRI, W_SAW, W_PLS };
typedef struct {
  int active, gate, key, ch, uni, group, fresh, late, latl, moff;   /* late, latl, moff: looks until the mod envelope, the LFO and a key's lifting reach the voice */
  unsigned born, nseed, vseed, rng;
  float vel, veltarget, velfrom, lift, slide_on;
  float slot[SO_SLOTS];       /* what each slot gave at the last look: the effects follow the newest voice's */
  double keynow, keyfrom, keyto, glideq, glidet, velq;
  so_env aenv, menv; so_lfo lfo; so_ramp ramp;
  float hq[2]; int hang;        /* its own far low cut, after the amp; output frames it runs on once its sound is over (LAW_VOICE_HANG) */
  double lastinc;               /* the pitch it last started a note at, turns a step (LAW sub late) */
  double ar, mr;                /* the release times the last look before key-up read (LAW_REL_HOLD) */
  float lc, lca, fca;
  float tc[TC_N], cv[2], rand1, rand2, alt1, alt2, drift, driftto, drift0, vpos, eux, euy; int driftk, first; unsigned driftx;      /* first: voice 1 of the pool (kept in any copy of the voice) */
  int tcset;
  /* the sound */
  so_unit mu[SO_STACK], su[SO_STACK][4];
  float ringm[RING], rings[SO_STACK][RING]; int rn;
  struct { float on, b0, b1, b2, a1, a2, z1, z2; } tone[3];      /* the three tone tilts: main waves, sub waves, noise */
  so_filt filt;
  /* what a look at the controls set, and what is on its way there */
  double inc, dinc;                          /* cycles a voice-rate sample of the pitch itself */
  float g, dg, amp, damp;
  float ratio[SO_STACK], hz[SO_STACK], w[SO_STACK]; int ne, link, synced;
  float sync, saw, pls, pw, sub[4], spw, noise, shape, scap; int oct[4], maxoct, same;
  float k, drive, leak, c[5], level, panl, panr; int filt_on;
  double val[P_COUNT];
} so_voice;

struct solo {
  double rate, bpm, time;
  so_patch patch;
  float macro[5];
  struct { float press, slide, bend, cc1, cc2, cc11; } ch[16];
  struct { unsigned char key, ch; float vel; unsigned order; } held[64];
  int nheld; unsigned order, alt, rng, vmseed;
  int lastkey, tick, loaded;
  float lastvel;                /* the strike of the last note started: where the next one's strike glide starts from */
  float stepval;
  so_lfoctx lfoc;               /* what the LFOs need from around them: rates, tempo, where the last note event cut their block */
  long long frames;             /* frames since load (or reset) */
  so_voice v[SO_MAXV];
  so_dec dl, dr; double hql, hqr, hqa; float hqv;
  int named;                    /* the voice the effects follow, or -1: the newest note (LAW fx voice) */
  rack *fx; int fxon;           /* the six effects, at the voices' rate, before the way down; fxon = the preset has them */
  float busl[SO_CTL * SO_OS], busr[SO_CTL * SO_OS];
  band_arp arp; band_arp_set aset;  /* the arpeggiator and its lane (band/band_arp.c), set from the preset's ArpNode */
  band_arp_set amv;             /* aset as the slots move it (LAW arp slots), taken afresh at the start of every part */
  struct { unsigned char ctl, slot; float depth; } arpmv[16]; int narpmv;   /* the ArpNode's "X_ModN" */
  unsigned char arpch[128];     /* the finger's channel each key came in on, for the notes the arpeggiator makes of it */
  unsigned char arpon[128];     /* the channel each sounding arpeggiator note was started on: its end goes there (a key pressed again
                                   on another finger meanwhile must not move it) */
  band_arp_event aev[64]; int naev, iaev;
};

/* LAW amp (code reader, strobe2-q2 statements 15 and 16): for each side z = 0.2 x (voice) x Amp x (amp envelope) x pan,
 * held to +-2.281, then z - 0.064 z^3 twice, then 1.3333 x Level, then one plain 0.507 on the way to the output. A sub
 * sine at 100 % comes out 0.1262 tall (measured 0.1267) */
#define LAW_AMP_IN 0.2f
#define LAW_AMP_HOLD 2.281f
#define LAW_AMP_BEND 0.064f
#define LAW_OUT (1.3333f * 0.507f)
#define LAW_MAIN 1.0f           /* LAW level (q2 statement 3): a main wave is (2p - 1) x Saw^3, as tall as a sub wave */
#define LAW_LOWCUT 29.6         /* LAW low cut (q2 statement 2): one pole after the sum, 2.47 Hz as the filter's own, 12 times that (29.6 Hz) while PhaseReset is on */
#define LAW_FILT_CUT 2.47       /* LAW filter: three alike one-pole low cuts at 2.47 Hz: before the filter (after the drive), after the mix, after the output curve (read from the code: three alike; the corner fitted to group thump, 2.2 to 2.6 tried) */
#ifndef LAW_FX_VOICE
#define LAW_FX_VOICE 1
#endif
#ifndef LAW_VOICE_HANG
#define LAW_VOICE_HANG 4096     /* LAW voice end (real presets: the release's end, then 92 to 95 ms, then the voice is cut, its far low
                                   cut's tail with it; 3 sounds, R 3 to 21 ms, 4 notes each): output frames a voice runs on, 0 = the old way */
#endif
#define LAW_LOWCUT2 2.5         /* LAW low cut: a second, far lower one, seen only in how early low notes run (2 to 4 degrees at 65 and 33 Hz) */
#define LAW_FILT_K 4.03f        /* LAW filter: the way back at Res 100 % (read: k = 4.03 Res, held to 0..32; measured before: peaks at Res 50 to 95 % fit 4.035 to 0.3 dB) */
#define LAW_RAMP_TIME (8.0 / 9.0) /* LAW ramp: its wait and rise run 8/9 of the time set, in ms and in beats alike (rise 0.3, 0.5, 2 s, wait 0.2 s: 0.889 to 0.894) */
/* LAW drift (lab group drift: Drift± into 12 st of pitch, held 60 s, the same after every load, a key late, short
 * notes, two and four voices, held 200 s): from the load, every 9.52 s it picks a new aim and glides there as a
 * one-pole of 15.5 s, from 0 at the load; notes never break it. Voices 2, 3 and 4 all run voice 1's path 1.00 s later
 * (0.009 st; the rest taken alike). The first 21 aims (200 s) are the original's own, measured (the first six from a
 * fine track, the rest from 4 s steps: 0.024 st over the 200 s); after those it draws its own, -0.5..0.5, as wide as
 * the measured ones. */
#define LAW_DRIFT_SEG 9.52
#define LAW_DRIFT_TAU 15.5
#define LAW_DRIFT_LAG 1.0
static const float DRIFT_AIM[] = { 0.3844f, 0.0028f, 0.1396f, 0.4092f, 0.2158f, 0.4305f, -0.2941f, 0.0166f, 0.0020f, 0.1908f, -0.1703f,
                                   0.2028f, 0.2382f, -0.0309f, -0.2693f, -0.0207f, 0.3320f, -0.3417f, 0.4636f, 0.0591f, 0.4466f };
/* where the drift is at t seconds after its start; it only moves on, so a voice keeps where its segment began */
static float drift_at(so_voice *v, double t) {
  if (t <= 0) return 0;
  int k = (int)(t / LAW_DRIFT_SEG), na = (int)(sizeof DRIFT_AIM / sizeof *DRIFT_AIM);
  if (k < v->driftk) { v->driftk = 0; v->drift0 = 0; v->driftx = 0; }          /* the clock went back: a reset */
  if (v->driftk == 0 && v->driftx == 0) { v->driftx = 0x5bd1e995u; v->driftto = DRIFT_AIM[0]; }
  while (v->driftk < k) {
    v->drift0 = v->driftto + (v->drift0 - v->driftto) * (float)exp(-LAW_DRIFT_SEG / LAW_DRIFT_TAU);
    v->driftk++;
    v->driftto = v->driftk < na ? DRIFT_AIM[v->driftk] : 0.5f * so_rnd1(&v->driftx);
  }
  return v->driftto + (v->drift0 - v->driftto) * (float)exp(-(t - k * LAW_DRIFT_SEG) / LAW_DRIFT_TAU);
}
#define LAW_VELGLIDE_TAU 0.5     /* LAW strike glide: its time constant is half the time set (100 ms: 50 ms, read on three notes) */
/* LAW tone: a tilt of the second order that follows the pitch. At Tone t (0..1) the top gains 8 t dB and the bottom
 * loses 16 t dB: zeros at c / 2^t and poles at c x 2^t times the pitch, both with Q 0.7465, c = 3.981 for the main
 * waves and the noise and half that for the sub waves. Measured on a saw at 25, 50, 75 and 100 %: this form fits every
 * overtone within 0.03 dB. Below zero the control does nothing in the instrument (measured: not 0.01 dB). */
#define LAW_F0_TOP 7000.0
#define LAW_NOISE 1.0f          /* LAW noise (q2 statement 13): flat between -1 and 1, new every step, times Noise^3 */
#define LAW_TONE_DB 8.0
#define LAW_TONE_AT 3.981
#define LAW_TONE_Q 0.7465
#define LAW_CUT_REF 60.0        /* LAW filter: the key whose pitch is Cutoff 0 st (measured: 261.63 Hz, whatever key is played while Key is 0) */
/* LAW stack: the 2nd to 5th saw sit at f (1 + k d) with d = 2^(Detune / 12) - 1 (or f + k x Detune in Hz) and
 * k = 1, -1/2, 1/2, -1/3; a part-voice comes in on a straight line; the whole is made 1 / sqrt(Stack) as loud.
 * Measured at Detune 1, 3, 7 and 12 st and 16 Hz, Stack 1 to 5 in quarters and halves. */
static const double STACK_AT[SO_STACK] = { 0, 1, -0.5, 0.5, -1.0 / 3 };

#define LAW_SINE_C 0.3355
#define LAW_SUB_START 0.25
/* LAW start: held against each other, the main waves run 17 samples (at 44.1 kHz) ahead of where they start here and the
 * sub waves 15 behind, whatever the key (group onset, keys 36 to 108, and osc "saw and sub saw": the original's mix of the
 * two is the sum of each alone to -83 dB, so it is only where each wave stands in its turn) */
/* LAW follower: after the make-up each voice keeps a slow meter p of its filter's level and divides by p when p passes 1.
 * Each step (88.2 kHz) p falls to 0.999 p and, when 1.1 |y| stands above that, goes 0.001 of the way up to it (rises in
 * 5.7 ms, falls in 11.3). It holds a whistle (Res past 100 %) at one level whatever Res, drive or mode, and acts on any
 * note loud enough. Read from the code; held against group ring (110 to 130 %: 8.2 dB off before, 0.5 now) */
#define LAW_FOLLOW_OVER 1.1f
#define LAW_FOLLOW_FALL 0.999f
#define LAW_FOLLOW_RISE 0.001f
#define LAW_MAIN_LEAD 17.0
#define LAW_MOD_LATE 40       /* LAW start: the mod envelope hears a key go down and come up 40 samples late (groups env and
                                * lfo: a pitch moved by it lagged 30 to 36 samples at both ends, held against ours) */
#ifndef LAW_LFO_LATE
#define LAW_LFO_LATE 0
#endif
#define LAW_LFO_LATE_WAS 56       /* LAW start: a voice's own LFO sets out 56 samples after its note (lfo rates 5 to 10 Hz, beats) */
static inline float wave(int kind, double p, float pw, float saw, float pls) {
  switch (kind) {
  case W_MAIN: return saw * (float)(2 * p - 1) + pls * (p < pw ? -1.f : 1.f);      /* LAW pulse: low for the first Pw of a turn (measured) */
  case W_SIN: { double x = p < 0.5 ? 4 * p - 1 : 3 - 4 * p;      /* LAW sine: the triangle below turned over and bent by a cubic, x - 0.3355 x^3 (measured: overtones 3, 5, 7 at -39, -58, -74 dB) */
    return (float)(-x * (1 - LAW_SINE_C * x * x) / (1 - LAW_SINE_C)); }
  case W_TRI: return (float)(p < 0.5 ? 4 * p - 1 : 3 - 4 * p);
  case W_SAW: return (float)(2 * p - 1);
  default: return p < pw ? -1.f : 1.f;
  }
}
/* one oscillator through one sample: its value before the step, with every jump inside the step band-limited.
 * im, is: master's and slave's advance; lv scales what goes to the ring */
static inline float unit_run(so_unit *u, int kind, float *ring, int n, double im, double is, int sync, float pw, float saw, float pls, float lv) {
  double pm = u->pm, ps = u->ps, t = 0;
  float out = wave(kind, ps, pw, saw, pls);
  int edge = kind == W_PLS || (kind == W_MAIN && pls != 0);
  if (ps + is < (edge && ps < pw ? pw : kind == W_TRI && ps < 0.5 ? 0.5 : 1.0) && (!sync || pm + im < 1.0)) { u->ps = ps + is; u->pm = sync ? pm + im : u->ps; return out; }
  for (int guard = 0; guard < 16; guard++) {
    double rem = 1 - t, tm = sync ? (1 - pm) / im : 1e30, ts = (1 - ps) / is, tp = edge && ps < pw && pw < 1 ? (pw - ps) / is : 1e30,
           tt = kind == W_TRI && ps < 0.5 ? (0.5 - ps) / is : 1e30, te = tm;
    if (ts < te) te = ts; if (tp < te) te = tp; if (tt < te) te = tt;
    if (te >= rem) { pm += im * rem; ps += is * rem; break; }
    t += te; pm += im * te;
    double f = 1 - t; if (f < 0) f = 0; if (f >= 1) f = 0.999999;
    if (te == tm) {                                        /* the master comes round: the slave starts again */
      float before = wave(kind, ps + is * te >= 1 ? 0.999999 : ps + is * te, pw, saw, pls), after = wave(kind, 0, pw, saw, pls);
      pm = 0; ps = 0; blep_add(ring, n, f, lv * (after - before));
    } else if (te == ts) {
      float before = wave(kind, 0.9999999, pw, saw, pls), after = wave(kind, 0, pw, saw, pls);
      ps = 0;
      if (kind == W_TRI) blamp_add(ring, n, f, lv * (float)(8 * is)); else if (after != before) blep_add(ring, n, f, lv * (after - before));
    } else if (te == tp) { ps = pw + 1e-9; blep_add(ring, n, f, lv * 2 * (kind == W_MAIN ? pls : 1)); }
    else { ps = 0.5 + 1e-9; blamp_add(ring, n, f, lv * (float)(-8 * is)); }
  }
  u->pm = sync ? pm : ps; u->ps = ps;
  return out;
}

/* ---- what moves: one look at every source, then every control ---- */
static float formed(const so_src *s, const float *sv) {
  float x = sv[s->id];
  switch (s->form) { case F_UNI: x = 0.5f * (x + 1); break; case F_INV: x = 1 - x; break; case F_TWO: x = 2 * x - 1; break; }
  return s->id == S_CONST ? s->k : x;
}
static inline double nat(const so_voice *v, int p) { return so_nat(so_kind(p), v->val[p]); }
static inline double clampd(double x, double a, double b) { return x >= a ? (x <= b ? x : b) : a; }      /* NaN gives a */

static int groups(const solo *s, int *uni);
/* LAW sync: a preset whose own SyncPitch is above 0 is synced all the time, also while a slot holds it at 0 or below,
 * where the slave runs with the master and is restarted by it. The master runs on unbroken, so two unison voices keep
 * where they stand against each other (BA Reese Peace, an LFO moving SyncPitch through 0: they wandered apart when the
 * master was handed the slave's place at 0, and a harmonic came and went; 13 -> 17 of 26 checks). A preset at 0 whose
 * slot moves it up is synced only while it is above 0 (BA Wobble Driver held so: 21 of 26, 18 synced all the time) */
static int sync_on(const so_patch *pt) { return pt->base[P_SyncPitch] > 0; }
static int sub_rate_step(double x, double base);
/* LAW lfo rate: a rate set in beats stays on the note values when a slot moves it (moved lfo 2, 1/4 to 1/16 note at
   25/50/75 %: 2.667, 4.000, 5.333 Hz, not 2.83 and 5.66): the move is made in octaves, then the note value nearest in
   hertz is taken, from 1/64 note to 2 bars, plain, dotted and triplet */
/* LAW pitchlfo (group pitchlfo, 10 takes): the LFO-to-pitch control is written in semitones on a cubed knob: what it does
 * is 12 (v / 12)^3 semitones (+1 st: 0.007, +4: 0.44, +12: 12, -4 like +4 the other way), and a slot moves the written
 * value v in a straight line before the cube (a slot to +4 st at a quarter, half, three quarters: 1, 2, 3 st written) */
#ifndef LAW_CUTLFO_UNI
#define LAW_CUTLFO_UNI 1         /* LAW depths: the filter's own LFO control only opens it: cutoff + v (lfo + 1) / 2 (4 takes, spec 2-10 -> 0.2-1.1 dB) */
#endif
#ifndef LAW_CUTLFO_R
#define LAW_CUTLFO_R 0           /* and it is not cubed (24, 48, 96 all worse) */
#endif
#ifndef LAW_CUTENV_R
#define LAW_CUTENV_R 0           /* the filter's envelope control: straight, as written (4 takes within 0.2 dB) */
#endif
#ifndef LAW_PWLFO_R
#define LAW_PWLFO_R 1            /* LAW depths: the pulse width's LFO and envelope controls are cubed knobs over 0..100 % */
#endif
#ifndef LAW_PWENV_R
#define LAW_PWENV_R 1            /* (8 takes: wave match 0.55-0.88 -> 0.999) */
#endif
static double so_cube(double v, double r) { if (r <= 0) return v; v = clampd(v, -r, r) / r; return r * v * v * v; }   /* a cubed knob of range r; 0: straight */
static double so_lfo_st(double v) { v = clampd(v, -12, 12); return v * v * v / 144; }
#ifndef LAW_REL_HOLD
#define LAW_REL_HOLD 0          /* 1 the amp release, 2 the mod envelope's, 3 both keep their time from key-up. Cypher2 holds it;
                                   Strobe2 does NOT: on three real presets whose AmpR slots are fed by lift or key-up speed, holding
                                   it made the fall 20 dB wrong (3 dB without); the mod envelope's changed nothing measured */
#endif
#ifndef LAW_LFO_SNAP
#define LAW_LFO_SNAP 1          /* 1 nearest in hertz, 2 the next slower (the takes cannot tell them apart), 0 none */
#endif
static double lfo_hz(const so_patch *pt, double lhz, double bpm) {
  double hz = exp(lhz), best = hz, bd = 1e300;
  if (!LAW_LFO_SNAP || pt->base[P_LfoSync] < 0.5 || bpm <= 0) return hz;
  for (int k = 0; k < 8; k++)
    for (int t = 0; t < 3; t++) {
      double beats = (1 << k) / 16.0 * (t == 1 ? 1.5 : t == 2 ? 2.0 / 3 : 1), f = bpm / 60 / beats, d = LAW_LFO_SNAP == 2 ? (f <= hz * (1 + 1e-9) ? hz - f : 1e300) : fabs(f - hz);
      if (d < bd) { bd = d; best = f; }
    }
  return bd < 1e300 ? best : hz;
}
static void voice_look(solo *s, so_voice *v, double dt) {
  so_patch *pt = &s->patch; const double *V = v->val; float sv[S_COUNT];
  int ch = v->ch & 15;
  /* glide of the key and of the strike */
  if (v->glideq < 1) {
    double T = exp(V[P_PitchGlide]); int gm = (int)pt->base[P_GlideMode];
    if (gm == GL_LINRATE) T *= fabs(v->keyto - v->keyfrom) / 12;                                 /* LAW glide: LinRate = the time an octave takes */
    if (gm >= GL_EXP1) {           /* LAW glide (group glide, 270 ms and apart takes): Exp1 falls away as exp(-t / tau), tau = time / 2; */
      double tau = T * (gm == GL_EXP1 ? 0.5 : 0.25), x, r;     /* Exp2 as two such in a row, tau = time / 4: (1 + t / tau) exp(-t / tau) */
      v->glidet += dt; x = tau < 1e-4 ? 1e9 : v->glidet / tau; r = gm == GL_EXP1 ? exp(-x) : (1 + x) * exp(-x);
      if (r < 1e-5) { v->glideq = 1; v->keynow = v->keyto; } else v->keynow = v->keyto + (v->keyfrom - v->keyto) * r;
    } else {
      v->glideq = T < 1e-3 ? 1 : v->glideq + dt / T; if (v->glideq > 1) v->glideq = 1;
      v->keynow = v->keyfrom + (v->keyto - v->keyfrom) * v->glideq;
    }
  }
  if (v->velq > 0) {             /* LAW strike glide (group glide, strike takes): from the last note's strike, falling away as */
    double T = exp(V[P_VelGlide]) * LAW_VELGLIDE_TAU;          /* exp(-t / tau), tau half the time set, in every glide mode */
    v->velq = T < 1e-4 ? 0 : v->velq * exp(-dt / T); if (v->velq < 1e-5) v->velq = 0;
    v->vel = v->veltarget + (v->velfrom - v->veltarget) * (float)v->velq;
  }
  /* envelopes, ramp, LFO */
  /* LAW start: the mod envelope and the voice's LFO stand still until the note reaches them, and a key let go reaches
   * the mod envelope as late (counted in looks, SO_CTL frames each) */
  double mdt = v->late > 0 ? 0 : dt, ldt = v->latl > 0 ? 0 : dt;
  if (dt > 0) { if (v->late > 0) v->late--; if (v->latl > 0) v->latl--; if (v->moff > 0 && --v->moff == 0) env_gate(&v->menv, 0); }
  double mult = clampd(V[P_RampMultiplier], 0, 4) * LAW_RAMP_TIME;
  ramp_run(&v->ramp, dt, exp(V[P_RampDelay]) * mult * (pt->base[P_RampDelay] == 0 ? 0 : 1), exp(V[P_RampRise]) * mult, pt->base[P_RampLoop] != 0);
  /* LAW release: in Strobe2 a release follows its slots, lift and key-up speed included (LAW_REL_HOLD, measured on real
   * presets); Cypher2 keeps the time it began with */
  if (v->gate || !(LAW_REL_HOLD & 1)) v->ar = exp(V[P_AmpR]);
  if (v->gate || !(LAW_REL_HOLD & 2)) v->mr = exp(V[P_ModR]);
  env_run(&v->aenv, dt, exp(V[P_AmpA]), exp(V[P_AmpD]), V[P_AmpS], v->ar, pt->base[P_AmpLinear] != 0, pt->base[P_AmpLoop] != 0);
  env_run(&v->menv, mdt, exp(V[P_ModA]), exp(V[P_ModD]), V[P_ModS], v->mr, pt->base[P_ModLinear] != 0, pt->base[P_ModLoop] != 0);
  so_lfo *L = pt->base[P_LfoMono] != 0 ? &s->v[0].lfo : &v->lfo;      /* LAW lfo: one for all = voice 1's */
  if (L == &v->lfo && ldt > 0) so_lfo_run(L, &s->lfoc, 2 * s->frames, SO_CTL * SO_OS, lfo_hz(pt, V[P_LfoRate], s->bpm), (int)(V[P_LfoMode] + 0.5), V[P_LfoPw], V[P_LfoSwing], V[P_LfoPhase] / 360, (int)pt->base[P_LfoSubMode], so_sub_ratio(sub_rate_step(V[P_LfoSubRate], pt->dom[P_LfoSubRate])));
  /* sources */
  memset(sv, 0, sizeof sv);
  sv[S_CONST] = 1; sv[S_PERF1] = s->macro[0]; sv[S_PERF2] = s->macro[1]; sv[S_PERF3] = s->macro[2]; sv[S_PERFX] = s->macro[3]; sv[S_PERFY] = s->macro[4];
  sv[S_MODENV] = (float)v->menv.y; sv[S_AMPENV] = (float)v->aenv.y;
  /* LAW source: Lfo+Sub is the two LFOs added, not their mean (lab take source "Lfo plusSub", 13.7 -> 1.0 dB; AR Pulse
   * Modulator H's sub then swells on each turn as the original's does) */
  sv[S_LFO] = L->out; sv[S_LFOSUB] = L->sub; sv[S_LFOBOTH] = L->out + L->sub; sv[S_LFOGATE] = L->gate;
  sv[S_RAMP] = v->ramp.y; { float r = 1 - v->ramp.y; sv[S_RAMPTRANS] = r * r * r; }      /* LAW ramp: RampTrans falls as (1 - u)^3 (group ramp, 500 and 2000 ms) */
  sv[S_STEPSEQ] = s->stepval;
  sv[S_ONVEL] = v->vel; sv[S_OFFVEL] = v->lift; sv[S_PLBEND] = s->ch[ch].bend;      /* LAW source: PlBend+ is the bend itself, -1..1, 0 at rest (source "PlBend plus") */
  { float d = (s->ch[ch].slide - 64.f / 127.f) * (127.f / 63.f); sv[S_PLSLIDE] = d < 0 ? (d < -1 ? 1 : -d) : d > 1 ? 1 : d; }      /* LAW slide: how far from the middle, either way, wherever the finger came down (lab group arptouch: a slide held at 0 or 127 from before the key gives nearly the whole slot, 64 none, arpeggio notes alike) */
  sv[S_PLSLIDEABS] = s->ch[ch].slide; sv[S_PLSLIDEABSON] = v->slide_on; sv[S_PRESS] = s->ch[ch].press;
  sv[S_MNPRESS] = s->ch[0].press; sv[S_MNBEND] = s->ch[0].bend; sv[S_MODWHEEL] = s->ch[0].cc1; sv[S_BREATH] = s->ch[0].cc2; sv[S_EXPR] = s->ch[0].cc11;
  sv[S_PITCH] = (float)((v->keynow - 60) / 12);
  { int k = v->key < 0 ? 0 : v->key > 127 ? 127 : v->key; sv[S_KEYZONE1] = pt->zone[0][k]; sv[S_KEYZONE2] = pt->zone[1][k]; sv[S_SCALENOTE] = (float)(k % 12) / 12; }
  sv[S_RAND1] = v->rand1; sv[S_RAND2] = v->rand2; sv[S_NOISE1] = so_rnd1(&v->rng); sv[S_NOISE2] = 0.5f * (so_rnd1(&v->rng) + so_rnd1(&v->rng));
  sv[S_DRIFT] = v->drift = drift_at(v, s->time - (v->first ? 0 : LAW_DRIFT_LAG));
  sv[S_VOICE1] = sv[S_VOICE2] = v->vpos; sv[S_ALT1] = v->alt1; sv[S_ALT2] = v->alt2;
  { int n; groups(s, &n); float u = n > 1 ? -1 + 2.f * v->uni / (n - 1) : 0; sv[S_UNISON1] = u;
    int j = v->uni; float w = n > 1 ? (float)((j + 1) / 2) / (float)(n / 2 > 0 ? n / 2 : 1) : 0; sv[S_UNISON2] = (j & 1) ? w : -w; }      /* LAW unison: the second order, from the middle outward */
  { double b = s->time * s->bpm / 60; sv[S_PHASE1] = (float)(2 * (b - floor(b)) - 1); b /= 4; sv[S_PHASE2] = (float)(2 * (b - floor(b)) - 1); }
  sv[S_PLGATE] = sv[S_PLONGATE] = (float)v->gate; sv[S_MNGATE] = s->nheld > 0; sv[S_SONGGATE] = 1;
  /* the five touch curves: fed by what the preset names, bent, then slewed */
  for (int i = 0; i < TC_N; i++) {
    int at = P_SplineStrike_y_0 + i * SP_N;
    float x = formed(&pt->aux[i], sv), y;
    if (i == TC_GLIDE && pt->aux[i].id == S_PLBEND) {      /* LAW curve (group curve, Pitch takes): the bend's size goes through the */
      float b = x;                                          /* curve and its side is kept: a bend down gives minus the curve */
      y = (b < 0 ? -1.f : 1.f) * (float)so_spline(pt->base + at, fabsf(b));
    } else y = (float)so_spline(pt->base + at, x);
    double sl = pt->base[at + SP_SLEW];
    if (!v->tcset || sl < 0.0005) v->tc[i] = y; else v->tc[i] += (y - v->tc[i]) * (float)(1 - exp(-dt / sl));       /* LAW curve: the slew's shape */
  }
  v->tcset = 1;
  sv[S_STRIKEC] = v->tc[TC_STRIKE]; sv[S_GLIDEC] = v->tc[TC_GLIDE]; sv[S_SLIDEC] = v->tc[TC_SLIDE]; sv[S_PRESSC] = v->tc[TC_PRESS]; sv[S_LIFTC] = v->tc[TC_LIFT];
  /* the two drawn curves and the X-Y point, from the controls as they stood at the last look */
  for (int i = 0; i < 2; i++) {
    double in = clampd(V[i ? P_Curve2In : P_Curve1In], 0, 1);
    float y = pt->curve[i][(int)(in * 255 + 0.5)]; double sl = exp(V[i ? P_Curve2Slew : P_Curve1Slew]);
    v->cv[i] += (y - v->cv[i]) * (float)(sl < 0.0005 ? 1 : 1 - exp(-dt / sl)); sv[S_CURVE1 + i] = v->cv[i];
  }
  { float x = (float)clampd(s->macro[3] + V[P_EuclidAdjustX], -1, 1), y = (float)clampd(s->macro[4] + V[P_EuclidAdjustY], -1, 1);
    float a = (float)clampd(dt * 40 * (1.02 - clampd(V[P_EuclidSlew], 0, 1)), 0, 1);
    v->eux += (x - v->eux) * a; v->euy += (y - v->euy) * a;
    sv[S_EUCLIDX] = v->eux; sv[S_EUCLIDY] = v->euy; sv[S_EUCLIDR] = sqrtf(v->eux * v->eux + v->euy * v->euy); sv[S_EUCLIDA] = (float)(atan2(v->euy, v->eux) / PI); }
  /* slots, then every control */
  float slot[SO_SLOTS]; unsigned char each[SO_SLOTS];
  for (int i = 0; i < SO_SLOTS; i++) {
    int id = pt->src[i].id;
    each[i] = id == S_MRAND1 || id == S_MRAND2 ? 1 : id == S_VMRAND1 || id == S_VMRAND2 ? 2 : 0;
    slot[i] = pt->mute[i] ? 0 : (each[i] ? 1 : formed(&pt->src[i], sv)) * formed(&pt->scale[i], sv);
  }
  memcpy(v->val, pt->dom, sizeof v->val);
  for (int i = 0; i < pt->nmods; i++) {
    const so_mod *m = &pt->mods[i]; float x = slot[m->slot];
    if (each[m->slot]) {                                     /* a random number of its own for every control it moves */
      float r = so_hash1(each[m->slot] == 1 ? v->nseed : v->vseed, (unsigned)m->p * 16 + m->slot);
      x *= pt->src[m->slot].form == F_UNI ? 0.5f * (r + 1) : r;
    }
    v->val[m->p] += m->d * x;
  }
  memcpy(v->slot, slot, sizeof slot);
}

/* LAW fader: a mixer fader is a cube: half way is 18.06 dB down (measured at 100, 50, 25 and 10 %) */
/* LAW steps (q2 statement 20): a stepped control is base plus slots, held to its ends, then cut down to the whole number
 * below; one moved up first has 0.0001 taken off (so a slot never quite reaches the next), any other 0.0001 added */
static int stepped(double x, double base, int top) {
  x += x > base + 1e-9 ? -1e-4 : 1e-4;
  if (!(x > 0)) return 0; if (x > top) return top;
  return (int)floor(x);
}
/* LAW steps: the second LFO's ratio is rounded, not cut down, and also never quite reaches the next (group moved,
 * "LfoSubRate 1/2 by 4", list places 5 to 16: at a quarter 7.75 plays 8, at half 10.5 plays 10, at three quarters 13.25 plays 13) */
static int sub_rate_step(double x, double base) { x += x > base + 1e-9 ? -1e-4 : 1e-4; return (int)floor(x + 0.5); }
static inline float fader(double x) { x = clampd(x, 0, 1); return (float)(x * x * x); }      /* 0 to 100 % (Cypher2's "!!1.5" plays as 100 %) */
/* from the controls to what the sound loop needs; n = voice-rate samples until the next look */
static void voice_set(solo *s, so_voice *v, int n, int jump) {
  const so_patch *pt = &s->patch; const double *V = v->val; double osr = s->rate * SO_OS;
  so_lfo *L = pt->base[P_LfoMono] != 0 ? &s->v[0].lfo : &v->lfo;
  double lfo = L->out, env = v->menv.y, keyrel = v->keynow - 60;
  int hzmode = pt->base[P_DetuneHz] != 0;
  double st = 60 + keyrel * V[P_PitchKey] + V[P_Pitch] + (hzmode ? 0 : V[P_Fine] / 100) + so_lfo_st(V[P_PitchLfo]) * lfo + V[P_PitchEnv] * env;
  { double b = s->ch[0].bend; st += b >= 0 ? b * V[P_BendUp] : -b * V[P_BendDn]; }
  double f0 = V[P_Tune] * pow(2, (st - 69) / 12) + (hzmode ? V[P_Fine] : 0);
  if (f0 < 0.01) f0 = 0.01; if (f0 > LAW_F0_TOP) f0 = LAW_F0_TOP;      /* LAW pitch: a voice never plays above 7 kHz (take "past the top 120": 5920 Hz at 54 st, then 7000.0 Hz at 63 and 72) */
  double inc = f0 / osr;
  /* the stack */
  double stack = clampd(V[P_OscStack], 1, SO_STACK), dv = nat(v, P_OscDetune), det = hzmode ? dv : pow(2, dv / 12) - 1, even = 1 / sqrt(stack);
  v->ne = (int)ceil(stack - 1e-9); if (v->ne < 1) v->ne = 1;
  for (int e = 0; e < v->ne; e++) {
    v->w[e] = (float)(even * (e == 0 ? 1 : clampd(stack - e, 0, 1)));
    v->ratio[e] = hzmode ? 1 : (float)(1 + STACK_AT[e] * det); v->hz[e] = hzmode ? (float)(STACK_AT[e] * det / osr) : 0;
    if (v->ratio[e] < 0.01f) v->ratio[e] = 0.01f;
  }
  v->sync = (float)pow(2, clampd(V[P_SyncPitch], 0, 96) / 12); v->link = pt->base[P_SubLink] != 0; v->synced = sync_on(pt) || v->sync > 1.0001f;
  int op = pt->base[P_OscPwr] != 0, sp = pt->base[P_SubPwr] != 0, np = pt->base[P_NoisePwr] != 0;
  v->saw = op ? LAW_MAIN * fader(V[P_Saw]) : 0; v->pls = op ? LAW_MAIN * fader(V[P_Pls]) : 0;
  { double m = 0.02 * log2(f0 / 440); m = clampd(m, 0.01, 0.1);      /* LAW pw (q2 statement 3): held to m..1 - m, m = 0.02 x the octaves above A4, itself 0.01..0.1 */
    v->pw = (float)clampd(V[P_Pw] + V[P_PwKey] * keyrel / 60 + so_cube(V[P_PwLfo], LAW_PWLFO_R) * lfo + so_cube(V[P_PwEnv], LAW_PWENV_R) * env, m, 1 - m); }
  v->sub[0] = sp ? fader(V[P_SubSin]) : 0; v->sub[1] = sp ? fader(V[P_SubTri]) : 0;
  v->sub[2] = sp ? fader(V[P_SubSaw]) : 0; v->sub[3] = sp ? fader(V[P_SubPls]) : 0;
  for (int k = 0; k < 4; k++) { int q = P_SubSinOct + k; v->oct[k] = stepped(V[q], pt->dom[q], 3); }      /* LAW steps (q2 statement 21): octaves 0..3, cut down */
  v->maxoct = v->oct[0]; for (int k = 1; k < 4; k++) if (v->oct[k] > v->maxoct) v->maxoct = v->oct[k];
  v->same = v->oct[0] == v->oct[1] && v->oct[0] == v->oct[2] && v->oct[0] == v->oct[3] && !(V[P_SyncPitch] > 0);
  v->spw = (float)clampd(V[P_SubPw], 0.01, 0.99); v->shape = (float)clampd(V[P_SubShape], 0, 1);
  { int lo = v->oct[0]; for (int k = 1; k < 4; k++) if (v->oct[k] < lo) lo = v->oct[k];      /* LAW shape (q2 statement 5): the shaper's */
    double q = inc / (1 << lo) * (v->link && v->sync > 1 ? v->sync : 1), cap = 6 - 60 * q;                /* strength is held to 6 - 60 q, q the turns a step */
    v->scap = (float)(cap < 0.25 ? 0.25 : cap); }                                              /* of the fastest sub (5.82 at key 60), never under 0.25 */
  v->noise = np ? fader(V[P_Noise]) : 0;
  /* tone */
  for (int i = 0; i < 3; i++) {
    double t = clampd(V[i == 0 ? P_OscTone : i == 1 ? P_SubTone : P_NoiseTone], -1, 1);
    if (t <= 1e-6) { v->tone[i].on = 0; continue; }
    double c = LAW_TONE_AT * f0 * (i == 1 ? 0.5 : 1), fz = c * pow(2, -t), fp = c * pow(2, t), top = osr * 0.45;
    if (fp > top) fp = top; if (fz > top) fz = top;
    double wz = tan(PI * fz / osr), wp = tan(PI * fp / osr), G = pow(10, t * LAW_TONE_DB / 20);
    double a0 = 1 + wp / LAW_TONE_Q + wp * wp;
    if (v->tone[i].on == 0) v->tone[i].z1 = v->tone[i].z2 = 0;
    v->tone[i].on = 1;
    v->tone[i].b0 = (float)(G * (1 + wz / LAW_TONE_Q + wz * wz) / a0); v->tone[i].b1 = (float)(G * 2 * (wz * wz - 1) / a0); v->tone[i].b2 = (float)(G * (1 - wz / LAW_TONE_Q + wz * wz) / a0);
    v->tone[i].a1 = (float)(2 * (wp * wp - 1) / a0); v->tone[i].a2 = (float)((1 - wp / LAW_TONE_Q + wp * wp) / a0);
  }
  /* the filter */
  v->filt_on = pt->base[P_FiltPwr] != 0;
  v->lca = (float)(1 - exp(-2 * PI * (pt->base[P_PhaseReset] != 0 ? LAW_LOWCUT : LAW_FILT_CUT) / osr)); v->fca = (float)(1 - exp(-2 * PI * LAW_FILT_CUT / osr));
  double cst = V[P_Cutoff] + V[P_CutoffKey] * (v->keynow - LAW_CUT_REF) + so_cube(V[P_CutoffLfo], LAW_CUTLFO_R) * (LAW_CUTLFO_UNI ? (lfo + 1) / 2 : lfo) + so_cube(V[P_CutoffEnv], LAW_CUTENV_R) * env;
  double fc = V[P_Tune] * pow(2, (LAW_CUT_REF - 69 + cst) / 12);
  if (fc < 5) fc = 5;
  /* LAW filter (read): c = cutoff / the voice rate, held to 0.2; a = 1 - exp(-2 pi c); the stage's gain is a times a
     short polynomial in a, and P(a) takes the place of 1 - 0.75 g^2 on the way back */
  double cc = fc / osr; if (cc > 0.2) cc = 0.2;
  double fa = 1 - exp(-2 * PI * cc); float g = (float)(fa * (0.99155 + 0.111105 * fa - 0.131474 * fa * fa + 0.393442 * fa * fa * fa));
  double fp = 1.00175 - 0.0635353 * fa - 0.0408209 * fa * fa - 0.22 * fa * fa * fa;
  int mode = stepped(V[P_FiltMode], pt->dom[P_FiltMode], FM_COUNT - 1);      /* LAW steps (q2 statements 19 and 20) */
  memcpy(v->c, so_fmodes[mode].c, sizeof v->c);
  { double kk = LAW_FILT_K * V[P_Res]; if (kk < 0) kk = 0; if (kk > 32) kk = 32; v->k = (float)(0.4 * kk * fp); }      /* LAW filter (read): k = 4.03 Res, held to 0..32 (Res is not held at 109 %: the rings at 110, 120, 130 % differ in pitch as the model says) */
  v->drive = (float)clampd(so_dbgain(V[P_FiltDrive]), 0, 1000);
  { double lk = clampd(V[P_FiltLeak], 0, 1); v->leak = (float)(lk * lk * lk); }   /* LAW leak: the bare wave, as it goes in, added at the cube of the control (measured: 5, 10, 25, 50 % = -78.1, -60.0, -36.1, -18.1 dB, flat, no turn) */
  /* the amp */
  float amp = (float)(clampd(so_dbgain(V[P_Amp]), 0, 100) * v->aenv.y) * LAW_AMP_IN;
  double pan = clampd(V[P_Pan], -1, 1);
  v->level = (float)(clampd(so_dbgain(V[P_Level]), 0, 100) * LAW_OUT);
  v->panl = (float)(pan < 0 ? 1 + pan : 1); v->panr = (float)(pan > 0 ? 1 - pan : 1);                    /* LAW pan: one side falls in a straight line, the other stays; +50 = right 6.02 dB down (measured) */
  if (jump) { v->inc = inc; v->dinc = 0; v->g = g; v->dg = 0; v->amp = amp; v->damp = 0; }
  else { v->dinc = (inc - v->inc) / n; v->dg = (g - v->g) / n; v->damp = (amp - v->amp) / n; }
}

/* LAW shape: the sub oscillator's waveshaper is the parabola 4u(1 - |u|) with u = d x and d = 1/16 + 1.5 Shape, never
 * folded back (past u = 1 it keeps falling), made as loud as its input up to d = 1/4 and left alone after. Measured:
 * a pulse comes out at (1 - d) of its height up to Shape 12.5 %, then at 4d(1 - d); it is silent at 62.5 %, where a saw
 * comes out as that parabola's "sine" (overtones 1/k^3); a sine's own first overtone is gone at 75 %. Even at Shape 0 it
 * takes 6 % off a full pulse. At Shape 100 % d measures 1.456, not 1.5625. */
static inline float shaper(float x, float a, float cap) {      /* cap: the strength's ceiling, 6 - 60 q (q2 statement 5; 5.82 at key 60, d 1.456) */
  float d = 0.0625f + 1.5f * a; if (4 * d > cap) d = 0.25f * cap;
  float u = d * x, y = 4 * u * (1 - fabsf(u));
  return d < 0.25f ? y / (4 * d) : y;
}
static double turn(double p) { return p - floor(p); }
/* LAW start (q2 statements 10, 11): the sub waves hear a new pitch one 64-step block late, so at a note's start each
 * stands 64 (new advance - last advance) / 2^octave of a turn behind, the last advance being the voice's own in the last
 * step it ran (0 before its first note; with SubLink on a part's last advance is r x the voice's, without the part's
 * fixed Hz detune, as read: so in Hz mode even a repeated pitch steps the subs); and every wave runs 17 samples on (at a voice's first note the two together are
 * the 17 ahead and 15 behind measured on the onset group) */
#define LAW_SUB_BLOCK 64.0
static double sub_step(double sm_new, double sm_last) {
  return LAW_MAIN_LEAD * SO_OS * sm_new - LAW_SUB_BLOCK * (sm_new - sm_last);
}
static void voice_lead(so_voice *v) {      /* once a new note's pitch is known: move each wave to where the original's stands */
  int L = v->maxoct, synced = v->link && v->synced;
  for (int e = 0; e < v->ne; e++) {
    double im = fabs(v->inc * v->ratio[e] + v->hz[e]), il = v->lastinc * v->ratio[e]; if (im > 0.45) im = 0.45; if (il > 0.45) il = 0.45;
    v->mu[e].pm = turn(v->mu[e].pm + LAW_MAIN_LEAD * SO_OS * im); v->mu[e].ps = turn(v->mu[e].ps + LAW_MAIN_LEAD * SO_OS * im * (v->sync > 1 ? v->sync : 1));      /* a synced main wave's slave runs on at its own pitch (group sync: Saw 48, 0.36 dB against 1.13 when it follows the master) */
    if (v->link) for (int k = 0; k < 4; k++) {
      so_unit *u = &v->su[e][k];
      if (synced) {      /* LAW sync (q2 statement 12): one master a part at the slowest sub's octave; each sub at frac(P sync 2^(L - own)) */
        double d = 1 << L; u->pm = turn(u->pm + sub_step(im / d, il / d)); u->ps = turn(u->pm * v->sync * (1 << (L - v->oct[k])));
      } else { double d = 1 << v->oct[k]; u->pm = u->ps = turn(u->pm + sub_step(im / d, il / d)); }
    }
  }
  if (!v->link) for (int k = 0; k < 4; k++) { double d = 1 << v->oct[k]; so_unit *u = &v->su[0][k]; u->pm = u->ps = turn(u->pm + sub_step(v->inc / d, v->lastinc / d)); }
}
static void voice_sound(solo *s, so_voice *v, float *bl, float *br, int n) {
  for (int i = 0; i < n; i++) {
    v->inc += v->dinc; v->g += v->dg; v->amp += v->damp;
    int rn = v->rn++; float m = 0, sb = 0;
    for (int e = 0; e < v->ne; e++) {
      double im = v->inc * v->ratio[e] + v->hz[e]; float w = v->w[e];
      if (im < 0) im = -im;                              /* a stack part detuned below 0 Hz runs the other way */
      if (im > 0.45) im = 0.45;
      double is = im * v->sync; if (is > 0.45) is = 0.45;   /* a synced wave at most 0.45 of a turn a sample */
      if (v->saw != 0 || v->pls != 0) m += w * unit_run(&v->mu[e], W_MAIN, v->ringm, rn + 1, im, is, v->synced, v->pw, v->saw, v->pls, w);
      else { v->mu[e].pm += im; v->mu[e].pm -= floor(v->mu[e].pm); v->mu[e].ps = v->mu[e].pm; }
      if (v->link) { float pb = 0; int sy = v->synced;      /* LAW link (q2 statement 6): each part's subs shaped on their own, then weighted */
        for (int k = 0; k < 4; k++) if (v->sub[k] != 0) {
          double sm = im / (1 << v->oct[k]), sl = sy ? im / (1 << v->maxoct) : sm, ss = sm * v->sync > 0.45 ? 0.45 : sm * v->sync; float lv = v->sub[k];
          pb += lv * unit_run(&v->su[e][k], W_SIN + k, v->rings[e], rn + 1, sy ? sl : sm, sy ? ss : sm, sy, v->spw, 0, 0, lv);
        } else { so_unit *u = &v->su[e][k]; double sm = im / (1 << v->oct[k]);      /* a silent sub still moves on (q2 statement 7) */
          if (sy) { u->pm += im / (1 << v->maxoct); if (u->pm >= 1) { u->pm -= floor(u->pm); u->ps = 0; } else u->ps = turn(u->ps + (sm * v->sync > 0.45 ? 0.45 : sm * v->sync)); }
          else u->pm = u->ps = turn(u->pm + sm); }
        v->rings[e][rn & (RING - 1)] += pb; }
    }
    if (!v->link) { float pb = 0;
      for (int k = 0; k < 4; k++) if (v->sub[k] != 0) {
        double sm = v->inc / (1 << v->oct[k]); float lv = v->sub[k];
        pb += lv * unit_run(&v->su[0][k], W_SIN + k, v->rings[0], rn + 1, sm, sm, 0, v->spw, 0, 0, lv);
      } else { so_unit *u = &v->su[0][k]; u->pm = u->ps = turn(u->pm + v->inc / (1 << v->oct[k])); }
      v->rings[0][rn & (RING - 1)] += pb; }
    int at = rn & (RING - 1), out = (rn - BZ) & (RING - 1);
    v->ringm[at] += m; m = v->ringm[out]; v->ringm[out] = 0;
    if (v->link) for (int e = 0; e < v->ne; e++) { float q = v->rings[e][out]; v->rings[e][out] = 0; sb += v->w[e] * shaper(q, v->shape, v->scap); }
    else { sb = shaper(v->rings[0][out], v->shape, v->scap); v->rings[0][out] = 0; }
    float nz = v->noise != 0 ? v->noise * LAW_NOISE * so_rnd1(&v->rng) : 0;
    { float *in[3] = { &m, &sb, &nz };
      for (int q = 0; q < 3; q++) if (v->tone[q].on != 0) {
        float x0 = *in[q], y0 = v->tone[q].b0 * x0 + v->tone[q].z1;
        v->tone[q].z1 = v->tone[q].b1 * x0 - v->tone[q].a1 * y0 + v->tone[q].z2; v->tone[q].z2 = v->tone[q].b2 * x0 - v->tone[q].a2 * y0; *in[q] = y0;
      } }
    float x = m + sb + nz, y = x;
    v->lc += v->lca * (x - v->lc); x -= v->lc; y = x;       /* LAW low cut: the 30 Hz one lies before the filter and the amp (the filter's thump passes it by; a sine driven flat keeps a level top: only the 2.5 Hz one droops it) */
    if (v->filt_on) {
      float d = v->drive;                                   /* LAW drive: what goes in is raised and what comes out lowered by the same, down to about -12 dB; below that only what goes in falls */
      float xd = x * d; v->filt.dc[0] += v->fca * (xd - v->filt.dc[0]); xd -= v->filt.dc[0];
      y = filt_read(&v->filt, xd * 0.5f, v->g, v->k, v->c, v->fca) * (d * 8 > 2 ? 2 / d : 8);      /* LAW filter (read): in at drive / 2, the mix doubled, made up by 2 / drive up to 8 */
      { float a = LAW_FOLLOW_OVER * fabsf(y), p = v->filt.p * LAW_FOLLOW_FALL; if (a > p) p += LAW_FOLLOW_RISE * (a - p); v->filt.p = p; if (p > 1) y /= p; }
      { float w = y > 16 ? 16 : y < -16 ? -16 : y; y = w - w * fabsf(w) * (1.f / 32); }                  /* LAW filter (read): out = 8 Q(w / 8) */
      v->filt.dc[2] += v->fca * (y - v->filt.dc[2]); y -= v->filt.dc[2]; y += v->leak * x;
    }
    float z[2] = { y * v->amp * v->panl, y * v->amp * v->panr };      /* LAW amp (q2 statement 15): each side on its own, */
    for (int c = 0; c < 2; c++) {
      float a = z[c] > LAW_AMP_HOLD ? LAW_AMP_HOLD : z[c] < -LAW_AMP_HOLD ? -LAW_AMP_HOLD : z[c];      /* held, then bent twice */
      a -= LAW_AMP_BEND * a * a * a; a -= LAW_AMP_BEND * a * a * a; a *= v->level;
      if (LAW_VOICE_HANG) { v->hq[c] += s->hqv * (a - v->hq[c]); a -= v->hq[c]; }     /* LAW low cut: the far one is the voice's own, after its amp */
      z[c] = a;
    }
    bl[i] += z[0]; br[i] += z[1];
  }
  if (!v->fresh) v->lastinc = v->inc;      /* a voice not yet looked at (a note that came in mid-block) has no pitch yet */
}

/* ================= the instrument ================= */
/* a voice that has never sounded: its own random numbers, and oscillators that have been running for ever */
static void voice_blank(solo *s, int i) {
  so_voice *v = &s->v[i];
  memset(v, 0, sizeof *v); v->first = i == 0;
  v->rng = so_hash((unsigned)i, 77) | 1; v->vseed = so_hash((unsigned)i, s->vmseed); lfo_init(&v->lfo);
  for (int e = 0; e < SO_STACK; e++) {      /* LAW start (q2 statement 9): one place a part, its main wave's and its subs', */
    double p = turn((i == 0 ? 0.4224 : 0.8422) + 0.2 * e);      /* 0.4224 of a turn on voice 1, 0.8422 on the others, each part 0.2 on */
    v->mu[e].pm = v->mu[e].ps = p;
    for (int k = 0; k < 4; k++) v->su[e][k].pm = v->su[e][k].ps = p;
  }
}
static void arp_setup(solo *s);
static double arp_step(const so_patch *pt, double bpm);
solo *solo_new(double rate) {
  solo *s = (solo *)calloc(1, sizeof *s);
  if (!s) return 0;
  so_tables();
  s->rate = rate > 8000 ? rate : 44100;
  s->fx = rack_new(s->rate * SO_OS);
  if (!s->fx) { free(s); return 0; }
  s->hqa = LAW_VOICE_HANG ? 0 : 1 - exp(-2 * PI * LAW_LOWCUT2 / s->rate); s->hqv = (float)(1 - exp(-2 * PI * LAW_LOWCUT2 / (s->rate * SO_OS))); s->bpm = 120; s->rng = 0x1234567; s->vmseed = 0x9E3779B9u; s->lastkey = 60; s->lastvel = 0.5f;
  so_patch_init(&s->patch);
  for (int i = 0; i < SO_MAXV; i++) voice_blank(s, i);
  for (int c = 0; c < 16; c++) s->ch[c].slide = 64.f / 127.f;      /* a channel that has sent no slide sits at the pad's middle (CC 74 at 64) */
  band_arp_init(&s->arp, 1); arp_setup(s); s->named = 0;
  return s;
}
void solo_free(solo *s) { if (s) { rack_free(s->fx); free(s); } }
void solo_reset(solo *s) {
  for (int i = 0; i < SO_MAXV; i++) voice_blank(s, i);
  s->nheld = 0; s->tick = 0; s->time = 0; s->frames = 0; s->lfoc.cut = -1;
  memset(&s->dl, 0, sizeof s->dl); memset(&s->dr, 0, sizeof s->dr); s->hql = s->hqr = 0;
  rack_reset(s->fx); s->named = 0;
  band_arp_init(&s->arp, 1); s->naev = s->iaev = 0; s->stepval = 0;     /* the same seed every time: Rnd plays the same after a load */
}
int solo_load(solo *s, const char *xml, size_t len) {
  so_patch *pt = (so_patch *)malloc(sizeof *pt);
  if (!pt) return -1;
  if (so_parse(pt, xml, len)) { free(pt); return -1; }
  s->patch = *pt; free(pt);
  so_patch_tempo(&s->patch, s->bpm);
  s->fxon = rack_load(s->fx, xml, len) == 0; rack_tempo(s->fx, s->bpm);
  for (int i = 0; i < 5; i++) s->macro[i] = (float)clampd(s->patch.base[(int[]){ P_Perf1, P_Perf2, P_Perf3, P_PerfX, P_PerfY }[i]], 0, 1);
  arp_setup(s); solo_reset(s); s->loaded = 1;
  return 0;
}
int solo_unknown(const solo *s) { return s->patch.nunknown; }
const char *solo_unknown_name(const solo *s, int i) { return i >= 0 && i < s->patch.nunknown && i < 16 ? s->patch.unknown[i] : ""; }
void solo_tempo(solo *s, double bpm) { if (bpm >= 20 && bpm <= 999) { s->bpm = bpm; so_patch_tempo(&s->patch, bpm); rack_tempo(s->fx, bpm); s->aset.step = arp_step(&s->patch, bpm); s->amv.step = s->aset.step; } }
void solo_song(solo *s, double beat) { rack_song(s->fx, beat); }
void solo_macro(solo *s, int i, double v) { if (i >= 0 && i < 5) s->macro[i] = (float)clampd(v, 0, 1); }
double solo_macro_get(const solo *s, int i) { return i >= 0 && i < 5 ? s->macro[i] : 0; }
void solo_press(solo *s, int ch, double v) { s->ch[ch & 15].press = (float)clampd(v, 0, 1); }
void solo_slide(solo *s, int ch, double v) { s->ch[ch & 15].slide = (float)clampd(v, 0, 1); }
void solo_bend(solo *s, int ch, double v) { s->ch[ch & 15].bend = (float)clampd(v, -1, 1); }
void solo_cc(solo *s, int ch, int cc, double v) {
  float x = (float)clampd(v, 0, 1);
  if (cc == 1) s->ch[ch & 15].cc1 = x; else if (cc == 2) s->ch[ch & 15].cc2 = x; else if (cc == 11) s->ch[ch & 15].cc11 = x; else if (cc == 74) s->ch[ch & 15].slide = x;
}

static int groups(const solo *s, int *uni) {
  int V = (int)s->patch.base[P_VoiceCount], U = (int)s->patch.base[P_UnisonCount];
  if (V < 1) V = 1; if (V > SO_MAXV) V = SO_MAXV; if (U < 1) U = 1; if (U > V) U = V; if (U > 8) U = 8;
  *uni = U; return V / U;
}
/* a group of unison voices takes a key. again = it was sounding already (one-voice playing: glide, and envelopes only if asked) */
static void group_start(solo *s, int g, int key, int ch, float vel, int again) {
  int U, G = groups(s, &U); const so_patch *pt = &s->patch;
  int retrig = pt->base[P_Retrigger] != 0, legato = pt->base[P_Legato] != 0;
  s->alt++;
  for (int u = 0; u < U; u++) {
    so_voice *v = &s->v[g * U + u];
    int was = v->active, fire = !again || retrig;
    double from = was || !legato ? (was ? v->keynow : s->lastkey) : key;
    if (legato && !again) from = key;                               /* fingered glide: only when two keys overlap */
    if (!was) {
      unsigned a = v->rng, b = v->vseed; so_lfo keepl = v->lfo; so_unit mu[SO_STACK], su[SO_STACK][4];
      so_filt keep = v->filt; float lc = v->lc; double li = v->lastinc;     /* LAW thump: a voice's filter is never cleared between its notes, so only its first note thumps (group thump: "silent twice") */
      memcpy(mu, v->mu, sizeof mu); memcpy(su, v->su, sizeof su);
      int first = v->first; memset(v, 0, sizeof *v); v->first = first; v->rng = a; v->vseed = b; v->lfo = keepl; memcpy(v->mu, mu, sizeof mu); memcpy(v->su, su, sizeof su);
      v->filt = keep; v->lc = lc; v->lastinc = li;
      v->fresh = 1; v->vel = vel; v->velq = 0; v->latl = LAW_LFO_LATE / SO_CTL;
      if (pt->base[P_PhaseReset] != 0) {                 /* LAW start (q2 statement 8): the main waves from the top of their turn; the subs */
        memset(v->mu, 0, sizeof v->mu); memset(v->su, 0, sizeof v->su);
        const double *B = pt->base; int same = B[P_SubSinOct] == B[P_SubTriOct] && B[P_SubSinOct] == B[P_SubSawOct] && B[P_SubSinOct] == B[P_SubPlsOct] && !sync_on(pt);
        for (int e = 0; e < SO_STACK; e++) for (int k = 0; k < 4; k++)      /* a quarter in: sine and triangle always, saw and pulse when all four */
          v->su[e][k].pm = v->su[e][k].ps = k < 2 || same ? LAW_SUB_START : 0;      /* share the sine's place (same octave, no sync) */
        if (B[P_SubLink] != 0 && sync_on(pt)) for (int e = 0; e < SO_STACK; e++) for (int k = 0; k < 4; k++) v->su[e][k].pm = 0;      /* a synced sub's master from 0 (q2 statement 12) */
        v->fresh = 2;                                    /* and once its pitch is known, each wave is moved on (voice_lead) */
      }
    }
    v->active = 1; v->gate = 1; v->hang = 0; v->key = key; v->ch = ch; v->uni = u; v->group = g; v->born = s->order;
    v->keyfrom = from; v->keyto = key; v->glideq = from == key ? 1 : 0; v->glidet = 0; if (v->glideq >= 1) v->keynow = key;
    v->velfrom = was ? v->vel : s->lastvel; v->veltarget = vel;
    if (exp(pt->dom[P_VelGlide]) * LAW_VELGLIDE_TAU < 1e-4 || v->velfrom == vel) { v->vel = vel; v->velq = 0; } else { v->vel = v->velfrom; v->velq = 1; }
    v->slide_on = s->ch[ch & 15].slide; v->vpos = G > 1 ? -1 + 2.f * g / (G - 1) : 0;
    { int gm = (int)pt->base[P_LfoGate], one = pt->base[P_LfoMono] != 0;
      so_lfo *L = one ? &s->v[0].lfo : &v->lfo;
      /* LAW lfo gate: Song: no key restarts it (voice 1's runs from load, the others stand still between notes). Mono:
         only the first key when none is down. Poly, PolyOn: the voice's own key. One for all: only voice 1's keys. */
      if (gm == G_SONG) ;
      else if (!one || v == &s->v[0]) { if (gm == G_MONO ? s->nheld <= 1 : (fire || gm == G_POLYON)) L->restart = 1; } }
    if (fire) {
      v->nseed = so_rnd(&s->rng); v->rand1 = so_rnd1(&s->rng); v->rand2 = 0.5f * (so_rnd1(&s->rng) + so_rnd1(&s->rng));
      v->alt1 = (s->alt & 1) ? -1.f : 1.f; v->alt2 = (float)((int)(s->alt % 3) - 1);
      v->moff = 0; v->late = LAW_MOD_LATE / SO_CTL; env_gate(&v->aenv, 1); env_gate(&v->menv, 1); v->ramp.on = 1; v->ramp.t = 0;
    }
  }
  s->lastkey = key; s->lastvel = vel;
}
static void group_release(solo *s, int g, float lift) {
  int U; groups(s, &U);
  for (int u = 0; u < U; u++) { so_voice *v = &s->v[g * U + u]; if (v->active && v->gate) { v->gate = 0; v->lift = lift; env_gate(&v->aenv, 0); v->moff = LAW_MOD_LATE / SO_CTL; if (!v->moff) env_gate(&v->menv, 0); } }
}
static int held_best(const solo *s) {                  /* which held key a single voice plays */
  int pr = (int)s->patch.base[P_Priority], best = -1;
  for (int i = 0; i < s->nheld; i++) {
    if (best < 0) { best = i; continue; }
    const float a = s->held[i].vel, b = s->held[best].vel; int ka = s->held[i].key, kb = s->held[best].key; unsigned oa = s->held[i].order, ob = s->held[best].order;
    int better = pr == PR_OLDEST ? oa < ob : pr == PR_HIGHEST ? ka > kb : pr == PR_LOWEST ? ka < kb : pr == PR_HARDEST ? a > b : pr == PR_SOFTEST ? a < b : oa > ob;
    if (better) best = i;
  }
  return best;
}
static void play_on(solo *s, int ch, int key, double strike) {
  ch &= 15;
  s->lfoc.cut = 2 * s->frames;                     /* LAW lfo: a note event cuts the LFOs' block */
  int U, G = groups(s, &U); float vel = (float)clampd(strike, 0, 1);
  if (key < 0 || key > 127) return;
  int re = 0;
  for (int i = 0; i < s->nheld; i++)                         /* LAW keys (group glide, retrigger takes): the same key on the same */
    if (s->held[i].key == key && s->held[i].ch == ch) {      /* channel pressed again counts once, so one lift lets it go, and */
      memmove(s->held + i, s->held + i + 1, (size_t)(s->nheld - i - 1) * sizeof s->held[0]); s->nheld--; re = 1; break;
    }                                                        /* it strikes afresh, Retrigger on or off */
  if (s->nheld == 64) { memmove(s->held, s->held + 1, 63 * sizeof s->held[0]); s->nheld--; }
  s->held[s->nheld].key = (unsigned char)key; s->held[s->nheld].ch = (unsigned char)(ch & 15); s->held[s->nheld].vel = vel; s->held[s->nheld].order = ++s->order; s->nheld++;
  s->tick = 0;
  if (G == 1) {
    int b = held_best(s), again = s->v[0].active && s->v[0].gate;
    if (again && re && s->v[0].key == key && s->v[0].ch == ch && s->held[b].key == key && s->held[b].ch == ch) group_start(s, 0, key, ch, vel, 0);
    else if (again && (s->v[0].key != s->held[b].key || s->v[0].ch != s->held[b].ch || b == s->nheld - 1)) group_start(s, 0, s->held[b].key, s->held[b].ch, s->held[b].vel, 1);
    else if (!again) group_start(s, 0, s->held[b].key, s->held[b].ch, s->held[b].vel, 0);
    return;
  }
  int g = -1; unsigned old = ~0u;
  for (int i = 0; i < G; i++) if (!s->v[i * U].active) { g = i; break; }
  if (g < 0) for (int i = 0; i < G; i++) if (!s->v[i * U].gate && s->v[i * U].born < old) { old = s->v[i * U].born; g = i; }
  if (g < 0) for (int i = 0; i < G; i++) if (s->v[i * U].born < old) { old = s->v[i * U].born; g = i; }
  for (int u = 0; u < U; u++) s->v[g * U + u].active = 0;      /* a stolen voice starts as a new one, every voice of its group (its sound is cut: LAW steal) */
  group_start(s, g, key, ch, vel, 0);
}
static void play_off(solo *s, int ch, int key, double lift) {
  s->lfoc.cut = 2 * s->frames;
  ch &= 15;
  int U, G = groups(s, &U), at = -1; float lf = (float)clampd(lift, 0, 1);
  for (int i = s->nheld - 1; i >= 0; i--) if (s->held[i].key == key && s->held[i].ch == (ch & 15)) { at = i; break; }
  if (at < 0) return;
  memmove(s->held + at, s->held + at + 1, (size_t)(s->nheld - at - 1) * sizeof s->held[0]); s->nheld--;
  s->tick = 0;
  if (G == 1) {
    if (!s->nheld) { group_release(s, 0, lf); return; }
    int b = held_best(s);
    if (s->v[0].key != s->held[b].key || s->v[0].ch != s->held[b].ch) group_start(s, 0, s->held[b].key, s->held[b].ch, s->held[b].vel, 1);
    return;
  }
  for (int i = 0; i < G; i++) if (s->v[i * U].active && s->v[i * U].gate && s->v[i * U].key == key && s->v[i * U].ch == (ch & 15)) group_release(s, i, lf);
}

/* what the synth tells its effects: its own effect controls and the slots of its newest voice (none sounding: the
   preset's own settings, every slot at 0) */
/* LAW fx voice (the code reader, rack-q8, and the lab's take fxvoice): the effects follow ONE voice, whether it sounds or
 * not, and a free voice keeps its last values. While GlobalArpPower is on (196 of 200 presets) that is voice 1 of the pool,
 * from the load until an arpeggio note on the first held key names its own; with the power off it is the newest note that
 * still has a voice (ringing ones too), else voice 1. */
static const so_voice *fx_voice(solo *s) {
  const so_voice *nv = 0; const so_patch *pt = &s->patch;
  if (!LAW_FX_VOICE || pt->base[P_GlobalArpPower] < 0.5) s->named = -1;
  if (s->named >= 0) nv = &s->v[s->named];
  else for (int i = 0; i < SO_MAXV; i++) if (s->v[i].active && (!nv || s->v[i].born > nv->born)) nv = &s->v[i];
  if (!nv && LAW_FX_VOICE) nv = &s->v[0];
  return nv && nv->born ? nv : 0;                   /* a voice that never played: the preset's own values */
}
static void fx_look(solo *s) {
  const so_voice *nv = fx_voice(s); rack_ctl c; const double *V; const so_patch *pt = &s->patch;
  V = nv ? nv->val : pt->dom;
  rack_ctl_init(&c);
  c.power = (float)V[P_GlobalFxPower];
  for (int i = 0; i < RACK_PLACES; i++) c.place[i] = (float)V[P_FxPower1 + i];
  c.mix[0] = (float)V[P_FxLevel1]; c.mix[1] = (float)V[P_FxLevel2];
  c.parallel = 0; c.nslots = SO_SLOTS;
  for (int i = 0; i < SO_SLOTS; i++) c.slot[i] = nv ? nv->slot[i] : 0;
  rack_set(s->fx, &c);
}
/* ---- the arpeggiator page: the preset's ArpNode as band_arp_set; keys go to it when it is on, its notes to the voices */
enum { AM_GATE, AM_RANGE, AM_SWING, AM_LENGTH, AM_RATE, ARP_MOVES };
static const struct { const char *name; double lo, hi; } ARP_MOVE[ARP_MOVES] = {
  { "ArpGateTime", 10, 400 }, { "ArpRange", 1, 4 }, { "ArpSwing", -100, 100 }, { "ArpSequenceLength", 1, 32 }, { "ArpRate", 0, 1 } };
static const char *arp_val(const so_patch *pt, const char *name) {
  for (int i = 0; i < pt->arp.n; i++) if (!strcmp(pt->arp.p[i].name, name)) return pt->arp.p[i].val;
  return 0;
}
static double arp_num(const so_patch *pt, const char *name, double dflt) {
  const char *v = arp_val(pt, name); char *e; double x = v ? strtod(v, &e) : 0;
  return !v || e == v || !isfinite(x) ? dflt : x;
}
static int arp_flag(const so_patch *pt, const char *name, int dflt) {
  const char *v = arp_val(pt, name);
  return !v ? dflt : !strcmp(v, "on") ? 1 : !strcmp(v, "off") ? 0 : atof(v) != 0;
}
static int arp_pick(const so_patch *pt, const char *name, const char *const *names, int n, int dflt) {
  const char *v = arp_val(pt, name);
  if (v) for (int i = 0; i < n; i++) if (!strcmp(v, names[i])) return i;
  return dflt;
}
/* ArpRate as seconds a step: "1/16 note" at the tempo (a whole note is four beats; "d" dotted, "t" triplet), or "8 Hz" */
static double arp_step(const so_patch *pt, double bpm) {
  const char *v = arp_val(pt, "ArpRate"); char *e; double a = v ? strtod(v, &e) : 0, sixteenth = 15 / bpm;
  if (!v || e == v || !(a > 0) || !isfinite(a)) return sixteenth;
  if (*e == '/') {
    double b = strtod(e + 1, &e); if (!(b > 0) || !isfinite(b)) return sixteenth;
    double t = a / b * 240 / bpm; return *e == 'd' ? t * 1.5 : *e == 't' ? t * 2 / 3 : t;
  }
  while (*e == ' ') e++;
  return *e == 'H' ? 1 / a : sixteenth;
}
static void arp_setup(solo *s) {
  const so_patch *pt = &s->patch; band_arp_set *a = &s->aset;
  static const char *const modes[] = { "Fwd", "FwdRev", "Rnd", "Manual" }, *const prio[] = { "Newest", "Oldest", "Highest", "Lowest", "Hardest", "Softest" };
  memset(a, 0, sizeof *a);
  a->power = pt->base[P_GlobalArpPower] != 0 && pt->arp.n > 0;
  a->input = arp_flag(pt, "ArpInputEnable", 0); a->hold = arp_flag(pt, "ArpHold", 0);
  a->mode = arp_pick(pt, "ArpMode", modes, 4, ARP_FWD); a->priority = arp_pick(pt, "ArpPriority", prio, 6, ARP_NEWEST);
  a->range = (int)clampd(arp_num(pt, "ArpRange", 1), 1, 4); a->step = arp_step(pt, s->bpm);
  a->swing = clampd(arp_num(pt, "ArpSwing", 0) / 100, 0, 1); a->gate = clampd(arp_num(pt, "ArpGateTime", 50) / 100, 0.01, 4);
  a->length = (int)clampd(arp_num(pt, "ArpSequenceLength", 16), 1, BAND_ARP_STEPS); a->slew = clampd(arp_num(pt, "ArpSequenceSlew", 0) / 100, 0, 1);
  for (int i = 0; i < BAND_ARP_STEPS; i++) a->lane[i] = (float)clampd(pt->step[i], 0, 1);
  a->retrig = arp_flag(pt, "ArpRetrig", 1); a->arp_resets_seq = arp_flag(pt, "ArpResetSeq", 0); a->seq_resets_arp = arp_flag(pt, "ArpSeqResetArp", 0);
  s->narpmv = 0;
  for (int i = 0; i < pt->arp.n && s->narpmv < 16; i++) {       /* "ArpGateTime_Mod3" = "23 %": slot 3 (source 3, LAW arp slots) */
    const char *nm = pt->arp.p[i].name, *u = strstr(nm, "_Mod"); char *e;
    if (!u || !u[4]) continue;
    long k = strtol(u + 4, &e, 10); double d = strtod(pt->arp.p[i].val, 0);
    if (*e || k < 0 || k >= SO_SLOTS || !isfinite(d) || d == 0) continue;
    for (int c = 0; c < ARP_MOVES; c++)
      if (strlen(ARP_MOVE[c].name) == (size_t)(u - nm) && !memcmp(ARP_MOVE[c].name, nm, (size_t)(u - nm))) {
        s->arpmv[s->narpmv].ctl = (unsigned char)c; s->arpmv[s->narpmv].slot = (unsigned char)k; s->arpmv[s->narpmv].depth = (float)(d / 100); s->narpmv++;
      }
  }
  s->amv = *a;
}
/* LAW arp slots (lab group arpslots, 14 takes, as Cypher2's step page, cypher2-spec q8): "X_ModN" reads source N. A
 * control's place runs 0..1 over its whole way (ArpGateTime 10..400 %: a slot taking it to 0 plays it as 10 %; ArpRange
 * 1..4; ArpSwing -100..100 %, so 50 % of a slot at a quarter is 25 % of swing, and below 0 none); each slot adds its
 * share times its source, as the voice the effects follow gives it (that voice at rest, or voice 1 before any note:
 * its slots as the sources stand now, so a macro moved between notes already moves the first step; the effects keep
 * a free voice's last values, LAW fx voice); the sum is held to 0..1; whole-number
 * controls take the nearest (2.5 octaves: 3); slots that add up to nothing leave a control as written. ArpRate moves
 * over the page's 16 lengths, 1 note to 1/32 note (band_page_rates); "8 Hz" moves exactly as 1/16 note does at 120 BPM,
 * so a rate in Hz counts as its length in notes at the tempo. ArpSequenceLength 1..32 is not measured yet. */
static void arp_move(solo *s) {
  s->amv = s->aset;
  if (!s->narpmv) return;
  const so_voice *nv = fx_voice(s); double add[ARP_MOVES] = { 0 }; int any[ARP_MOVES] = { 0 }; so_voice rest;
  if (!nv || !nv->active) { rest = nv ? *nv : s->v[0]; voice_look(s, &rest, 0); nv = &rest; }   /* a voice at rest: its slots as the sources stand */
  for (int i = 0; i < s->narpmv; i++) { add[s->arpmv[i].ctl] += s->arpmv[i].depth * (nv ? nv->slot[s->arpmv[i].slot] : 0); any[s->arpmv[i].ctl] = 1; }
  band_arp_set *a = &s->amv;
  for (int c = 0; c < ARP_MOVES; c++) {
    if (!any[c] || add[c] == 0) continue;
    const double lo = ARP_MOVE[c].lo, hi = ARP_MOVE[c].hi;
    if (c == AM_RATE) {                                                        /* in notes; a rate in Hz as its notes at the tempo */
      double notes = s->aset.step * s->bpm / 240;
      if (!(notes > 0)) continue;
      a->step = band_page_rates[(int)floor(15 * clampd(log2(1 / notes) / 5 + add[c], 0, 1) + 0.5)] * 240 / s->bpm;
      continue;
    }
    double was = c == AM_GATE ? s->aset.gate * 100 : c == AM_RANGE ? s->aset.range : c == AM_SWING ? s->aset.swing * 100 : s->aset.length;
    double x = lo + (hi - lo) * clampd((was - lo) / (hi - lo) + add[c], 0, 1);
    if (c == AM_GATE) a->gate = clampd(x / 100, 0.01, 4);
    else if (c == AM_RANGE) a->range = (int)clampd(floor(x + 0.5), 1, 4);
    else if (c == AM_SWING) a->swing = clampd(x / 100, 0, 1);
    else a->length = (int)clampd(floor(x + 0.5), 1, BAND_ARP_STEPS);
  }
}
void solo_note_on(solo *s, int ch, int key, double strike) {
  if (key < 0 || key > 127) return;
  ch &= 15; s->arpch[key] = (unsigned char)ch;
  if (band_arp_key(&s->arp, &s->amv, key, clampd(strike, 0, 1), 1) == 0) return;      /* the arpeggiator took it */
  play_on(s, ch, key, strike);
}
void solo_note_off(solo *s, int ch, int key, double lift) {
  if (key < 0 || key > 127) return;
  if (band_arp_key(&s->arp, &s->amv, key, 0, 0) == 0) return;
  play_off(s, ch & 15, key, lift);
}
/* the frame of the part an arpeggiator note falls on; a note whose time lands on a whole frame stays on it however the
 * parts were cut (a hair under counts as on it) */
static int arp_frame(const solo *s, int i) { double f = s->aev[i].t * s->rate + 1e-6; return f < 0 ? 0 : (int)f; }
static void render_part(solo *s, float *left, float *right, int frames);
void solo_host_call(solo *s, long frames) { rack_host_call(s->fx, frames > 0 ? frames * SO_OS : 0); }      /* the effects run at twice the rate */
void solo_render(solo *s, float *left, float *right, int frames) {
  for (int done = 0; done < frames;) {                /* in parts of at most 256 frames: the arpeggiator's notes for each first */
    int m = frames - done < 256 ? frames - done : 256, keep = s->naev - s->iaev;
    memmove(s->aev, s->aev + s->iaev, sizeof s->aev[0] * (size_t)keep);     /* notes that fell on the last part's end come first */
    arp_move(s);
    s->naev = keep + (s->amv.power ? band_arp_run(&s->arp, &s->amv, m / s->rate, s->aev + keep, 64 - keep) : 0); s->iaev = 0;
    render_part(s, left + done, right + done, m);
    for (int i = s->iaev; i < s->naev; i++) s->aev[i].t -= m / s->rate;
    s->stepval = (float)band_arp_lane(&s->arp);
    done += m;
  }
}
static void render_part(solo *s, float *left, float *right, int frames) {
  const so_patch *pt = &s->patch; int done = 0;
  float master = (float)pow(10, clampd(pt->base[P_MasterVolume], -200, 24) / 20);
  while (done < frames) {
    while (s->iaev < s->naev && arp_frame(s, s->iaev) <= done) {      /* the arpeggiator's notes due now */
      const band_arp_event *e = &s->aev[s->iaev++];
      if (e->on) {
        int c = s->arpch[e->key & 127]; s->arpon[e->key & 127] = (unsigned char)c; play_on(s, c, e->key, e->strike);
        int f = s->amv.input ? band_arp_first(&s->arp, &s->amv) : -1;   /* LAW fx voice: a step that plays the first held */
        if (f >= 0 && e->key >= f && (e->key - f) % 12 == 0)                 /* key, at any octave, names its voice (one key: every step; Helios) */
          for (int i = 0; i < SO_MAXV; i++) if (s->v[i].active && s->v[i].born == s->order) { s->named = i - s->v[i].uni; break; }
      }
      else play_off(s, s->arpon[e->key & 127], e->key, 0);
    }
    int look = s->tick == 0, n = SO_CTL - s->tick; if (n > frames - done) n = frames - done;
    if (s->iaev < s->naev) { int at = arp_frame(s, s->iaev); if (at > done && at - done < n) n = at - done; }
    double dt = (double)SO_CTL / s->rate;
    s->lfoc.vrate = s->rate * SO_OS; s->lfoc.bpm = s->bpm;
    if (look && !s->v[0].active) {                    /* LAW lfo: voice 1's LFO runs from load, key or no key */
      const double *D = pt->dom;
      so_lfo_run(&s->v[0].lfo, &s->lfoc, 2 * s->frames, SO_CTL * SO_OS, lfo_hz(pt, D[P_LfoRate], s->bpm), (int)(D[P_LfoMode] + 0.5), D[P_LfoPw], D[P_LfoSwing], D[P_LfoPhase] / 360, (int)pt->base[P_LfoSubMode], so_sub_ratio(sub_rate_step(D[P_LfoSubRate], D[P_LfoSubRate])));
    }
    memset(s->busl, 0, sizeof(float) * (size_t)(n * SO_OS)); memset(s->busr, 0, sizeof(float) * (size_t)(n * SO_OS));
    for (int i = 0; i < SO_MAXV; i++) {
      so_voice *v = &s->v[i];
      if (!v->active) continue;
      if (look) {
        if (v->fresh) { memcpy(v->val, pt->dom, sizeof v->val); voice_look(s, v, 0); voice_look(s, v, 0); voice_set(s, v, 1, 1); voice_lead(v); v->fresh = 0; }
        voice_look(s, v, dt); voice_set(s, v, SO_CTL * SO_OS, 0);
      }
      voice_sound(s, v, s->busl, s->busr, n * SO_OS);
      if (!v->gate && v->aenv.stage == 0 && s->tick + n == SO_CTL) {
        if (!LAW_VOICE_HANG || v->hang >= LAW_VOICE_HANG) v->active = 0; else v->hang += SO_CTL;
      }
    }
    if (s->fxon) {                                    /* the effects, at twice the rate, before the way down */
      if (look) fx_look(s);
      rack_render(s->fx, s->busl, s->busr, 0, 0, s->busl, s->busr, n * SO_OS);
    }
    for (int i = 0; i < n; i++) {                     /* down to the output rate, then the low cut */
      double l = dec_run(&s->dl, s->busl[2 * i], s->busl[2 * i + 1]), r = dec_run(&s->dr, s->busr[2 * i], s->busr[2 * i + 1]);
      s->hql += s->hqa * (l - s->hql); s->hqr += s->hqa * (r - s->hqr);
      left[done + i] = (float)(l - s->hql) * master; right[done + i] = (float)(r - s->hqr) * master;
    }
    { float z = 0; for (int i = 0; i < n; i++) z += left[done + i] * 0 + right[done + i] * 0;
      if (z != 0 || !isfinite(s->hql + s->hqr)) {      /* a number gone bad (a damaged preset): silence, and start clean */
        memset(left + done, 0, sizeof(float) * (size_t)(frames - done)); memset(right + done, 0, sizeof(float) * (size_t)(frames - done));
        solo_reset(s); return; } }
    done += n; s->tick += n; if (s->tick >= SO_CTL) s->tick = 0;
    s->time += n / s->rate; s->frames += n;
  }
}
