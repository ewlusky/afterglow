/* trio.c - TRIO, the engine: voices, what moves them, and the sound. See trio.h and README.md.
 * What every statement number means: noisier-handoff engines/cypher2-spec.md. A constant marked LAW is one of the
 * instrument these presets were made for; it says whether it was measured or is a guess.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "trio_osc.h"
#include "trio_move.h"
#include "trio_filter.h"
#include "trio_shaper.h"
#include "trio_dirt.h"
#include "trio_dice.h"
#include "../band/band_seq.h"
#include "../rack/rack.h"

/* LAW block (code reading, cypher2-q4-answer.md statement 7, found block by block on the White take): the voice looks
 * at what moves once a block of 64 samples at its own rate, and a block is cut short at the start of each buffer the
 * host asks for, at each note event and at each tick of the song's clock, 96 to a beat */
#ifndef LAW_PITCH_LATE
#define LAW_PITCH_LATE 1
#endif
#ifndef TR_BLOCK
#define TR_BLOCK (LAW_LFO_BLOCK / TR_OS)          /* output frames */
#endif
#define TR_MAXV 32
#define TR_TODO 16

/* ================= the way down to the output rate ================= */
/* LAW way down (measured, statement 5): a half-band filter of the elliptic kind made of two chains of all-passes, nine
 * coefficients, a twentieth of the voices' rate from pass to stop; the same as the Strobe2 kind's. The coefficients
 * follow from those two numbers by the formulas of Valenzuela and Constantinides (IEE Proc. G, 1983). */
#define DEC_N 9
#define LAW_DEC_BAND 0.05
static double DEC[DEC_N];
static int tables_done;
static void tables(void) {
  double k, kk, e, e4, q; int order = DEC_N * 2 + 1;
  if (tables_done) return;
  k = tan((1 - LAW_DEC_BAND * 2) * TR_PI / 4); k *= k;
  kk = sqrt(sqrt(1 - k * k)); e = 0.5 * (1 - kk) / (1 + kk); e4 = e * e * e * e; q = e * (1 + e4 * (2 + e4 * (15 + 150 * e4)));
  for (int c = 1; c <= DEC_N; c++) {
    double num = 0, den = 0.5, t, w, x; int i = 0, j = 1;
    do { t = pow(q, i * (i + 1)) * sin((i * 2 + 1) * c * TR_PI / order) * j; num += t; j = -j; i++; } while (fabs(t) > 1e-20);
    i = 1; j = -1;
    do { t = pow(q, i * i) * cos(i * 2 * c * TR_PI / order) * j; den += t; j = -j; i++; } while (fabs(t) > 1e-20);
    w = num * sqrt(sqrt(q)) / den; w *= w;
    x = sqrt((1 - w * k) * (1 - w / k)) / (1 + w);
    DEC[c - 1] = (1 - x) / (1 + x);
  }
  tables_done = 1;
}
/* two voice-rate samples in, one out: the later one goes down the even chain, the earlier one down the odd chain */
typedef struct { double x[DEC_N], y[DEC_N]; } tr_dec;
static inline float dec_run(tr_dec *d, float first, float second) {
  double a = second, b = first;
  for (int i = 0; i < DEC_N; i += 2) { double y = DEC[i] * (a - d->y[i]) + d->x[i]; d->x[i] = a; d->y[i] = y; a = y; }
  for (int i = 1; i < DEC_N; i += 2) { double y = DEC[i] * (b - d->y[i]) + d->x[i]; d->x[i] = b; d->y[i] = y; b = y; }
  return (float)(0.5 * (a + b));
}

/* ================= the numbers of the instrument ================= */
#define LAW_C4 261.6255653      /* LAW pitch (measured, statement 9): key 60 at Tune 440 */
#define LAW_OUT 0.1015f         /* LAW level (measured, statement 8): a saw at Out 100 %, Amp 0 dB, Level 0 dB swings this far */
#define LAW_BEND 48.0           /* LAW bend (measured, statement 41): a bend on channel 1 at full throw, in semitones */
/* LAW bend on channel 1 (lab `glide/master bend`, a jump of 48 st back to the middle followed through its periods): it
 * moves to where it is sent along one pole of 6 ms, once a block (4.19 -> 1.76 dB; 5 and 7 ms are worse), and the
 * filters' Key follows it as it does the key (`tilt/key 100 bend` 14.6 -> 1.3 dB). Whether an oscillator's Key does
 * too is not measured: here the bend moves every oscillator in full, as the lab heard at Key 100 %. The player takes
 * it at the start of its buffer (trio_render) */
#define LAW_MBEND_TAU 0.006
#ifndef LAW_WM
#define LAW_WM 0.5              /* LAW wm (q10 statement 14): oscillator 3's wave is its setting plus this x the depth x
                                   oscillator 2 as it goes to the mixer (without the second cut), held to 0..1 */
#endif
#ifndef LAW_FM_LAG              /* LAW fm (q10 statement 13): frames from the pushing wave's place to the speed it changes */
#define LAW_FM_LAG 4
#endif
/* LAW start (statement 7, measured on 40 takes): every oscillator's wave stands one full size low (a saw runs -2..0 in
 * the units where its size is 1) and is cut by a slow one-pole low cut of its own (0.1637 Hz, time constant 0.972 s, as the shapers' folds
 * settle it: the code reader's fit),
 * which starts from rest only the first time a voice ever sounds after a load; later notes of the same voice find it
 * settled and show no step (lab `onset/saw reset off`). LAW cut after (`shaper`: a sine driven hard into any shaper
 * comes out as a pulse whose width follows the oscillator's offset, -1 e^(-t / 1.01 s) of its size from the note's
 * start, the slow cut alone; `blend`, `drive`): the faster cut (2.5 Hz, 64 ms) comes after each path's shaper and
 * filter, before the amp. So a fresh voice opens with a step of minus its own size that dies away in about 64 ms at the
 * way out, while ring, shaper and filter see the slow offset, which is what makes the ring's fundamental die away (the
 * ring then needs no constant of its own: `blend` ring takes wave 0.999) and a hard-driven Fat filter uneven (`drive/Fat`
 * spectrum 5.0 -> 3.5 dB). The numbers fitted together on `osc/same 1`, `osc/triangle wave 0` and `amp/amp sine 0`:
 * what is left after the first 4 ms is 42, 53 and 48 dB under the original. Both sit before the amp: once a note's
 * release is over the output is exactly zero, with no tail of either. */
#ifndef LAW_CUT_REST
#define LAW_CUT_REST 1
#endif
#ifndef LAW_FREE_TAU
#define LAW_FREE_TAU 2.0
#endif
#ifndef LAW_SHIFT_BLEND
#define LAW_SHIFT_BLEND 1
#endif
#ifndef LAW_OSC_SHIFT           /* each LAW can be set from outside (-DLAW_...=x) so that the lab can fit it */
#define LAW_OSC_SHIFT (-1.0)
#endif
#ifndef LAW_LOWCUT1
#define LAW_LOWCUT1 2.5
#endif
#ifndef LAW_LOWCUT2
#define LAW_LOWCUT2 0.1637
#endif
/* LAW wait (measured on `pitch/keys`, `osc/same 1`, `amp/chord`): with Reset on, the waves stand still at their start
 * for a moment after the amp has begun: 8.9 samples at 44.1 kHz on every key from 36 to 96, 16.7 on the first note
 * after a preset is loaded. (Keys 108 and up show -1.6: open.) */
#define TR_KEYS 32
#define LAW_VELGLIDE_TAU 0.5
#define LAW_GLIDE_LEAST 0.001     /* s: a glide time under this is none */
#ifndef LAW_VOICE_NEXT
#define LAW_VOICE_NEXT 0
#endif
#ifndef LAW_WAIT
#define LAW_WAIT (8.9 / 44100)
#endif
#ifndef LAW_WAIT_FIRST
#define LAW_WAIT_FIRST (16.7 / 44100)
#endif
#ifndef LAW_RING_G
#define LAW_RING_G 1.2732395     /* 4/pi */
#endif
#ifndef LAW_RING_C
#define LAW_RING_C 0.0
#endif
/* LAW noise (measured, `blend/blend 60` to `100`, `pink 100`): Blend's white noise is twice the wave's size (levels to
 * 0.2 dB with straight fades). The pink one falls 4 to 6 dB an octave from 20 Hz to 16 kHz, steeper than this pink's
 * 3 (open); only its loudness is matched */
#ifndef LAW_NOISE
#define LAW_NOISE 2.0
#endif
#ifndef LAW_PINK
#define LAW_PINK 1.226
#endif
/* LAW fader (statement 30, `route/dry 25, 50, 75` and `wet 25, 50, 75`: the cube was 24, 12 and 5 dB low, exactly
 * 40 log10 of the setting): a filter mix's Dry and Wet are straight faders, as the oscillators' levels are */
static inline float fader(double x) { x = tr_clamp(x, 0, 2); return (float)x; }
/* LAW fm depth (cypher2-q10-answer.md statement 11; the lab's `fm`): the push in Hz is 24000 (2^(8 x^2 - 8) - 1/256)
 * times the pushing wave (statement 12), the 2^ an exact one: 1.3 Hz at 5 %, 134 at 40 %, 3166 at 80 %, 23906 at 100 % */
static double fm_hz(double x) { double a = tr_clamp(fabs(x), 0, 1), k = 24000 * (exp2(8 * a * a - 8) - 1.0 / 256); return x < 0 ? -k : k; }
/* LAW filter fm (cypher2-q10-answer.md statement 3; the lab's `ring/KIND moved by osc 3 at 10, 40, 100`): oscillator 3
 * pushes each filter's corner by an amount in Hz, 12000 (2^(8 x - 8) - 1/256) times its wave as it goes to the mixer
 * (after Blend and its noise and the slow cut, the offset of LAW start still on it; before its level and the ring), the
 * 2^ the rough one of the LFOs, the depth x taken once a block. So a corner near nothing is opened by thousands of Hz
 * on every push, and a fresh voice's push starts between -2 and 0 and settles about 0 within a second */
static double ffm_hz(double x) { x = tr_clamp(x, 0, 1); return 12000 * (tr_lfo_pow2r(8 * x - 8) - 1.0 / 256); }

/* ================= a voice ================= */
typedef struct { float press, slide, bend; } tr_chan;
typedef struct {
  int active, held, key, ch, uni, group, i, first;
  unsigned born, rng, korder;      /* korder: when its key went down (held keys, LAW priority) */
  float vel, lift, slide_on, velfrom, veltarget;   /* veltarget: the strike; vel: where its glide stands (LAW strike glide) */
  double keyfrom, keynow, glide_q, glidet, velq;
  /* the sound */
  tr_osc osc[3]; tr_wave wave[3];
  double inc[3], dinc[3], tinc[3], wave3, p0[3];     /* tinc: where the pitch goes in the next block (LAW block) */
  float last[3], gO[3], gH[3], gN[3], ringk[3], lev1[3], lev2[3], pink[3][3];
  double cut[3][2];             /* each oscillator's own slow low cut (LAW start; [k][1]), at rest only before the voice's first note */
  double pcut[2];               /* the 2.5 Hz cut after each path (LAW cut after) */
  double freed;                 /* when the voice last fell free, in seconds since the load (LAW cuts at rest) */
  tr_shp shp[2];                /* each path's shaper (LAW shapers) */
  double wait;                  /* voice-rate samples the waves still stand at their start (LAW wait) */
  float fm12, fm13, fm23, wm32, sync2, sync3;
  float wb[3];                  /* each oscillator as it goes to the mixer, a frame ago, before LAW dirt's noise: what
                                   bends oscillator 3's wave (LAW wm) */
  double fmr[3]; float fmq[3][8]; int fmi;   /* LAW fm cut: each pushing oscillator's second cut, its last 8 outputs */
  int sine[3], pwr[3], pinkon[3], reset[3];
  float amp, damp, gl[2], gr[2], lvl[2], dry[2], wet[2], toB[2];      /* gl, gr: each path's Width share; lvl: Level and Pan, after the amp */
  double dm; int played, dirt_amp;    /* analogue noise: m = (Level / 2)^3; whether this voice ever played since the load,
                                         and whether its amp lets the noise in this block (LAW dirt) */
  long dleft;                         /* steps a quiet voice still lets a small share of the noise in (-1: for good) */
  tr_filt filt[2]; int fon[2], route;  /* the two paths' filters, kept between notes */
  float ffm[2];                        /* how far oscillator 3 moves each filter's cutoff (0: not at all) */
  /* what moves it */
  tr_env env[3]; tr_lfo lfo[2]; tr_ramp ramp[2]; tr_maths maths[4];
  float curve[8]; int curve_set;
  float rand[2], mrand[2], vmrand[2], alt[2], noise[2];
  tr_dice gdrift, grand, gnoise, gm, gvm; double dT, dg, dy;    /* LAW dice: the voice's five generators; Drift's timer, target, value */
  float sv[S_COUNT], slot[TR_SLOTS]; int slots_ok;        /* slots_ok: slot[] holds this note's last look */
  double val[P_COUNT];
} tr_voice;

struct trio {
  double rate, bpm; int os;
  tr_patch patch;
  double dom[P_COUNT], nat0[P_COUNT], lo[P_COUNT], hi[P_COUNT], modd[TR_MAXMODS];
  unsigned char moved[P_COUNT];
  int cp[8][SP_N], cslew[8], cgain[8], cbi[8];      /* where each curve's numbers are among the controls */
  tr_chan ch[16]; float macro[5], wheel, breath, expr;
  tr_voice v[TR_MAXV];
  double now; unsigned clock, rng, altn; int lastkey, nheld, phase, blen; float lastvel; double mbend; int named;   /* mbend: the bend on channel 1 as it has moved; named: fx_voice */   /* phase: frames into a block of blen; nheld: keys down */
  struct { int ch, key; float strike; unsigned order; } hk[TR_KEYS]; int nhk; unsigned keyclock;   /* every key down */
  long song;                                        /* frames since the load: the song's clock ticks on it */
  int fresh;                                        /* no note yet since the preset was loaded (LAW wait) */
  tr_dec dec[4]; double hpa[2];
  float *bus[4]; int cap;
  int ntodo; const char *todo[TR_TODO];
  band_seq_set page, pagev; band_seq seq; float lane[4];   /* the step page (band_seq.h), as its slots move it, and its four lanes at the block's end */
  tr_dirt dirt; int dirt_on; double dl[TR_BLOCK * TR_OS], dr[TR_BLOCK * TR_OS];   /* analogue noise, L and R for the samples under way */
  rack *fx; int fxon;                               /* the six effects (../rack), at the voices' rate, before the way down */
};

static double nat(const trio *t, int p, double dom) { (void)t; return tr_nat(p, dom); }
static void todo(trio *t, const char *what) {
  for (int i = 0; i < t->ntodo && i < TR_TODO; i++) if (!strcmp(t->todo[i], what)) return;
  if (t->ntodo < TR_TODO) t->todo[t->ntodo] = what;
  t->ntodo++;
}
static void retempo(trio *t) {
  tr_patch *pt = &t->patch;
  for (int p = 0; p < P_COUNT; p++) {
    tr_val lo = { tr_lo(p), U_PLAIN }, hi = { tr_hi(p), U_PLAIN };
    t->dom[p] = tr_dom(p, pt->base[p], t->bpm); t->lo[p] = tr_dom(p, lo, t->bpm); t->hi[p] = tr_dom(p, hi, t->bpm);
    /* LAW past the end (statement 4; a depth written "!!1.5" was heard to sound as one at the top, lab `past`): a
       setting past its end stands at the end */
    t->nat0[p] = nat(t, p, tr_clamp(t->dom[p], t->lo[p], t->hi[p]));
    /* LAW dB as written (lab `drive`, "... drive -40": the original passes the sound at -40 dB, where reading it as
       silence put ours 19 to 23 dB off): a setting in dB is its own gain however low, and only -oo is silence; -40 dB is
       the floor of a slot's line (LAW db scale), not of the setting */
    if (tr_kind(p) == K_DB && pt->base[p].unit == U_PLAIN) {
      double x = pt->base[p].v;
      if (x > -HUGE_VAL && x >= tr_lo(p) && x <= tr_hi(p)) t->nat0[p] = pow(10, x / 20);
    }
  }
  memset(t->moved, 0, sizeof t->moved);
  for (int i = 0; i < pt->nmods; i++) {
    const tr_mod *m = &pt->mods[i];
    /* LAW slot past the end (lab `slots`, a +120 st slot on a pitch that ends at 72 st: each eighth of the way moves 9 st):
       what a slot reaches stands within the control's ends, like the setting itself */
    t->modd[i] = tr_clamp(tr_dom(m->p, m->to, t->bpm), t->lo[m->p], t->hi[m->p]) - t->dom[m->p]; t->moved[m->p] = 1;
  }
}
static void what_is_missing(trio *t) {
  const tr_patch *pt = &t->patch; const tr_val *b = pt->base;
  t->ntodo = 0;
  for (int i = 0; i < TR_SLOTS + TR_AUX; i++) {
    int id = i < TR_SLOTS ? pt->src[i].id : pt->aux[i - TR_SLOTS].id;
    if (id >= S_EUCLIDX && id <= S_EUCLIDA) todo(t, "pad sources");
    if (id >= S_DLOWEST && id <= S_ISNEWEST) todo(t, "sources about the other keys");
    if (id >= S_OSC1 && id <= S_BEAT32) todo(t, "oscillators as sources");
    if (id >= S_MNTRIG && id <= S_PHASE2) todo(t, "clock sources");
  }
  {
    static const int G[] = { P_Env1Gate, P_Env2Gate, P_AmpGate, P_RampGate };
    for (size_t i = 0; i < sizeof G / sizeof *G; i++) { int g = (int)b[G[i]].v; if (g == G_POLYOFF || g >= G_SONG) todo(t, "gates other than Poly, PolyOn, Mono, PolyKey"); }
    /* an LFO's gates are all read (statement 8) but PolyOff, which no take has */
    if ((int)b[P_Lfo1Gate].v == G_POLYOFF || (int)b[P_Lfo2Gate].v == G_POLYOFF) todo(t, "LFO gate PolyOff");
  }
  if (b[P_Hold].v != 0) todo(t, "hold");
  if (t->page.found && t->page.power) {
    if (t->page.mode == SEQ_ARPEGGI && band_seq_takes_keys(&t->page) && t->page.hold == 2) todo(t, "the arpeggiator's Hold 2");
    if (t->page.nmods) { static const float none[TR_SLOTS]; if (band_seq_moved(&t->page, none, TR_SLOTS, &t->pagev)) todo(t, "slots on the step page's mode"); }
    if (t->page.unknown) todo(t, "step page values not read");
  }
}

static const char *const CURVE[8] = { "Strike", "Pitch", "Slide", "Press", "Lift", "U1", "U2", "U3" };    /* in the order of slots 17..24 */
static const char *const CURVE_TAIL[SP_N] = { "_p_01", "_x_1", "_y_1", "_p_12", "_x_2", "_y_2", "_p_23", "_y_0", "_y_3" };
static int curve_param(int c, const char *tail) { char nm[40]; strcpy(nm, "Spline"); strcat(nm, CURVE[c]); strcat(nm, tail); return tr_param(nm); }

/* LAW dice at the load (q9 statements 4 and 6): every generator set alike; VMRand's pair and Drift's timer are made
   twice, the second ones heard */
static void voice_dice_load(tr_voice *v) {
  double a, b;
  tr_dice_load(&v->gdrift); tr_dice_load(&v->grand); tr_dice_load(&v->gnoise); tr_dice_load(&v->gm); tr_dice_load(&v->gvm);
  for (int k = 0; k < 2; k++) { tr_dice_m(&v->gvm, &a, &b); v->vmrand[0] = (float)(2 * a); v->vmrand[1] = (float)(2 * b); }
  for (int k = 0; k < 2; k++) v->dT = 10 * (tr_dice_draw(&v->gdrift) / 2 + 0.5);
  v->dg = v->dy = 0;
  /* LAW noise on time (q9 statement 5, and the lab's four Noise takes: 2.1 -> 1.0 to 1.3 dB, the wave 0.84 -> 0.999):
     where a block's Noise draw takes the pitch, the pitch is there at that block's end, a block before what the other
     sources reach (LAW pitch a block late); so a block works with the draw of the block after it, the first made here */
  { double u = tr_dice_draw(&v->gnoise), p = tr_dice_pink(&v->gnoise); v->noise[0] = (float)u; v->noise[1] = (float)(2 * p); }
}
/* LAW dice in a block (q9 statements 5 and 6): every voice, sounding or not, draws its Noise (a draw and a pink value)
   and moves its Drift: the timer runs, and past 10 s plus half a fresh draw it starts again with a new target, half of
   one more draw; the value follows the target by a pole at 0.01 Hz */
static void voice_dice_block(tr_voice *v, double d) {
  double u = tr_dice_draw(&v->gnoise), p = tr_dice_pink(&v->gnoise), k = LAW_DRIFT_POLE * d;
  v->noise[0] = (float)u; v->noise[1] = (float)(2 * p);
  v->dT += d;
  if (v->dT > 10 + tr_dice_draw(&v->gdrift) / 2) { v->dT = 0; v->dg = tr_dice_draw(&v->gdrift) / 2; }
  v->dy += (v->dg - v->dy) * (k < 1 ? k : 1);
  if (v->dy > 1) v->dy = 1;
  if (v->dy < -1) v->dy = -1;
}
trio *trio_new(double rate) {
  trio *t = calloc(1, sizeof *t);
  if (!t) return 0;
  tables();
  t->rate = rate > 8000 ? rate : 44100; t->os = TR_OS; t->bpm = 120; t->rng = 0x1234567; t->lastkey = 60; t->lastvel = 0.5f; t->fresh = 1;
  /* LAW free oscillators (q10 statement 15): when the engine is made each voice draws a place for each oscillator, and
     nothing sets them after that but Reset. The original's draws differ run to run; these are the same every run */
  { unsigned s = 0x9E3779B9u;
    for (int i = 0; i < TR_MAXV; i++) for (int k = 0; k < 3; k++) { s = s * 1664525u + 1013904223u; t->v[i].osc[k].p = (s >> 8) / 16777216.0; } }
  for (int i = 0; i < 2; i++) t->hpa[i] = 1 - exp(-2 * TR_PI * (i ? LAW_LOWCUT2 : LAW_LOWCUT1) / (t->rate * TR_OS));
  for (int c = 0; c < 8; c++) {
    for (int k = 0; k < SP_N; k++) t->cp[c][k] = curve_param(c, CURVE_TAIL[k]);
    t->cslew[c] = curve_param(c, "_slew"); t->cgain[c] = curve_param(c, "_gain"); t->cbi[c] = curve_param(c, "_bi");
  }
  t->cap = 256;
  for (int b = 0; b < 4; b++) if (!(t->bus[b] = calloc((size_t)t->cap * TR_OS, sizeof(float)))) { trio_free(t); return 0; }
  if (!(t->fx = rack_new(t->rate * TR_OS))) { trio_free(t); return 0; }
  rack_tempo(t->fx, t->bpm);
  for (int i = 0; i < TR_MAXV; i++) {
    for (int l = 0; l < 2; l++) tr_lfo_load(&t->v[i].lfo[l]);
    t->v[i].rng = 0x9E3779B9u * (unsigned)(i + 1); voice_dice_load(&t->v[i]); }
  for (int i = 0; i < 16; i++) t->ch[i].slide = 0.5f;
  tr_patch_init(&t->patch); retempo(t);
  for (int i = 0; i < 5; i++) t->macro[i] = 0;
  return t;
}
void trio_free(trio *t) { if (t) { for (int b = 0; b < 4; b++) free(t->bus[b]); rack_free(t->fx); free(t); } }
void trio_reset(trio *t) {
  for (int i = 0; i < TR_MAXV; i++) {
    tr_voice *v = &t->v[i];
    v->active = 0; v->held = 0; memset(v->cut, 0, sizeof v->cut);
    for (int k = 0; k < 3; k++) v->fmr[k] = 0.5;
    memset(v->fmq, 0, sizeof v->fmq); memset(v->wb, 0, sizeof v->wb);
  }
  memset(t->dec, 0, sizeof t->dec); t->nheld = 0; t->nhk = 0; rack_reset(t->fx);
  t->seq.nnotes = 0; t->seq.nkeys = 0; t->seq.ndown = 0; t->seq.pending = 0;
}
static void voice_look(trio *t, tr_voice *v, double dt);
int trio_load(trio *t, const char *xml, size_t len) {
  tr_patch *pt = malloc(sizeof *pt); int r;
  if (!pt) return -1;
  r = tr_parse(pt, xml, len);
  if (!r) {
    static const int M[5] = { P_Perf1, P_Perf2, P_Perf3, P_PerfX, P_PerfY };
    /* the step page counts its steps and its dice from the load (q6 statements 4 and 5) */
    band_seq_read(&t->page, xml, len); band_seq_init(&t->seq, t->rate);
    for (int k = 0; k < 4; k++) t->lane[k] = (float)band_seq_lane(&t->seq, k);
    t->patch = *pt; retempo(t); what_is_missing(t); trio_reset(t); t->fresh = 1;
    t->fxon = rack_load(t->fx, xml, len) == 0; rack_tempo(t->fx, t->bpm);
    for (int i = 0; i < 5; i++) t->macro[i] = (float)tr_clamp(t->nat0[M[i]], 0, 1);
    /* LAW free oscillators (cypher2-q10-answer.md statement 15): a load sets no oscillator's place; with Reset off a note
       starts where its voice's last one ended (a free voice's oscillators stand still) */
    for (int i = 0; i < TR_MAXV; i++) {
      double at[3]; for (int k = 0; k < 3; k++) at[k] = t->v[i].osc[k].p;
      voice_dice_load(&t->v[i]); memset(t->v[i].osc, 0, sizeof t->v[i].osc);
      for (int k = 0; k < 3; k++) t->v[i].osc[k].p = at[k];
    }
    /* LAW dice (statement 10): every LFO's counter is set when the engine loads, and never again; voice 1's LFOs run
       from here on, key or no key (statement 9) */
    for (int i = 0; i < TR_MAXV; i++) for (int l = 0; l < 2; l++) tr_lfo_load(&t->v[i].lfo[l]);
    t->song = 0; t->phase = 0; t->named = 0;
    /* LAW dirt: the noise's counter starts when the sound starts to run, and only voices that have played let it in */
    tr_dirt_load(&t->dirt); tr_dirt_set(&t->dirt, tr_clamp(t->nat0[P_AnalogNoiseBal], 0, 1), tr_clamp(t->nat0[P_AnalogNoiseTone], 0, 1), t->rate * TR_OS);
    t->dirt_on = t->nat0[P_AnalogNoise] > 0 || t->moved[P_AnalogNoise];
    for (int i = 0; i < TR_MAXV; i++) { t->v[i].played = 0; t->v[i].dm = 0; t->v[i].dirt_amp = 0; t->v[i].dleft = -1; }
    /* LAW page slots before any note (the lab's q8 takes: a step-page slot on a source that is the constant 1 moves
       the very first step): voice 1's slots, which the page reads while nothing sounds, stand as the sources give them
       at the load. Worked out on a copy, so that voice 1 itself starts its first note as any voice does. Only the
       constant is measured; a macro or an LFO at the load is read the same way. The effects read them too (fx_voice) */
    if (t->page.nmods || t->fxon) {
      tr_voice *c = malloc(sizeof *c);
      if (c) { *c = t->v[0]; memcpy(c->val, t->nat0, sizeof c->val); c->slots_ok = 0; voice_look(t, c, 0); memcpy(t->v[0].slot, c->slot, sizeof c->slot); free(c); }
    }
  }
  free(pt);
  return r;
}
int trio_unknown(const trio *t) { return t->patch.nunknown; }
const char *trio_unknown_name(const trio *t, int i) { return i >= 0 && i < t->patch.nunknown && i < TR_UNKNOWN ? t->patch.unknown[i] : ""; }
int trio_todo(const trio *t) { return t->ntodo; }
const char *trio_todo_name(const trio *t, int i) { return i >= 0 && i < t->ntodo && i < TR_TODO ? t->todo[i] : ""; }
void trio_tempo(trio *t, double bpm) { if (bpm >= 20 && bpm <= 999) { t->bpm = bpm; retempo(t); rack_tempo(t->fx, bpm); } }
void trio_song(trio *t, double beat) { rack_song(t->fx, beat); }
void trio_macro(trio *t, int i, double v) { if (i >= 0 && i < 5) t->macro[i] = (float)tr_clamp(v, 0, 1); }
double trio_macro_get(const trio *t, int i) { return i >= 0 && i < 5 ? t->macro[i] : 0; }
void trio_press(trio *t, int ch, double v) { t->ch[ch & 15].press = (float)tr_clamp(v, 0, 1); }
void trio_slide(trio *t, int ch, double v) { t->ch[ch & 15].slide = (float)tr_clamp(v, 0, 1); }
void trio_bend(trio *t, int ch, double v) { t->ch[ch & 15].bend = (float)tr_clamp(v, -1, 1); }
void trio_cc(trio *t, int ch, int cc, double v) {
  v = tr_clamp(v, 0, 1);
  if (cc == 1) t->wheel = (float)v; else if (cc == 2) t->breath = (float)v; else if (cc == 11) t->expr = (float)v;
  else if (cc == 74) t->ch[ch & 15].slide = (float)v;
}

/* ================= what moves: one look at every source, then every control ================= */
static inline float formed(const tr_src *s, const float *sv) {
  float x;
  if (s->id == S_CONST) return s->k;
  x = sv[s->id];
  if (tr_src_two_sided(s->id)) return s->form == F_UNI ? 0.5f * (x + 1) : s->form == F_INV ? 0.5f * (1 - x) : x;
  return s->form == F_BI ? 2 * x - 1 : s->form == F_INV ? 1 - x : x;
}
static double seconds(const trio *t, int p, const double *V) { (void)t; return V[p]; }

static void gate_all(trio *t, tr_voice *v, int first_key) {
  const double *N = t->nat0;
  static const int EG[3] = { P_Env1Gate, P_Env2Gate, P_AmpGate }, EL[3] = { P_Env1Loop, P_Env2Loop, P_AmpLoop };
  for (int e = 0; e < 3; e++) { int g = (int)N[EG[e]]; if (g != G_MONO || first_key) tr_env_gate(&v->env[e], 1, N[EL[e]] != 0); }
  /* LAW LFO restarts (statements 8 and 9): Poly, PolyOn and PolyKey on the voice's own key, Mono on the first key
     when none is down, Song and the gates by a source never on a key. One for all: every voice takes voice 1's LFO,
     so with Poly only voice 1's keys restart it */
  for (int l = 0; l < 2; l++) {
    int g = (int)N[l ? P_Lfo2Gate : P_Lfo1Gate];
    if (g >= G_SONG || (g == G_MONO && !first_key)) continue;
    if (N[l ? P_Lfo2Mono : P_Lfo1Mono] == 0) tr_lfo_restart(&v->lfo[l]);
    else if (g == G_MONO || v == &t->v[0]) tr_lfo_restart(&t->v[0].lfo[l]);
  }
  { int g = (int)N[P_RampGate]; if (g != G_MONO || first_key) for (int r = 0; r < 2; r++) { v->ramp[r].on = 1; v->ramp[r].t = 0; v->ramp[r].y = 0; } }
}

/* every control a slot moves, from the slots as they stand (statements 2 and 3) */
static void slots_move(const trio *t, tr_voice *v) {
  const tr_patch *pt = &t->patch; double *V = v->val;
  if (pt->nmods) {
    static double d[P_COUNT];
    for (int i = 0; i < pt->nmods; i++) d[pt->mods[i].p] = 0;
    for (int i = 0; i < pt->nmods; i++) d[pt->mods[i].p] += v->slot[pt->mods[i].slot] * t->modd[i];
    for (int i = 0; i < pt->nmods; i++) { int p = pt->mods[i].p; V[p] = nat(t, p, tr_clamp(t->dom[p] + d[p], t->lo[p], t->hi[p])); }
  }
}
/* the two LFOs of a voice for one block of dt seconds (dt 0: a note's look before it sounds, nothing moves) */
static void lfo_look(trio *t, tr_voice *v, double dt) {
  const double *N = t->nat0, *V = v->val; float *sv = v->sv;
  static const int GS[G_COUNT] = { [G_RAMP] = S_RAMP, [G_LFO1] = S_LFO1, [G_LFO2] = S_LFO2, [G_LFO1SUB] = S_LFO1SUB,
                                   [G_LFO2SUB] = S_LFO2SUB, [G_ENV1] = S_ENV1, [G_ENV2] = S_ENV2 };
  for (int l = 0; l < 2; l++) {
    int P0 = l ? P_Lfo2Mode : P_Lfo1Mode, S0 = l ? S_LFO2 : S_LFO1, all = N[l ? P_Lfo2Mono : P_Lfo1Mono] != 0;
    int g = (int)N[l ? P_Lfo2Gate : P_Lfo1Gate];
    tr_lfo *L = all ? &t->v[0].lfo[l] : &v->lfo[l];
    if (!all || v == &t->v[0]) {
      int live = dt > 0;
      double f = tr_lfo_rate(V[P0 + 1], t->rate * TR_OS);
      /* LAW gate by a source (statement 8): its value rising through 0.5 restarts the LFO */
      if (g >= G_RAMP && g < G_COUNT && live) {
        float x = sv[GS[g]];
        if (L->gate < 0.5f && x >= 0.5f) tr_lfo_restart(L);
        L->gate = x;
      }
      /* LAW sub rate by a slot (a real preset whose touch moves its LFO's sub rate: its pitch moment to moment 16.6 ->
         2.0 cents from the original's): a slot moves the sub's place in its list of ratios, to the nearest (nearest or
         lower: that preset cannot tell) */
      tr_lfo_block(L, live, f * dt, tr_sub_ratio((int)lround(V[l ? P_Lfo2SubRate : P_Lfo1SubRate])), V[l ? P_Lfo2Phase : P_Lfo1Phase],
                   (int)N[P0], (int)N[l ? P_Lfo2SubMode : P_Lfo1SubMode], V[l ? P_Lfo2Swing : P_Lfo1Swing], tr_lfo_k(V[l ? P_Lfo2Pw : P_Lfo1Pw]));
    }
    sv[S0] = L->out[LO_MAIN]; sv[S0 + 1] = L->out[LO_SUB];
    sv[S0 + 2] = L->out[LO_90]; sv[S0 + 3] = L->out[LO_120]; sv[S0 + 4] = L->out[LO_180];
    sv[S0 + 5] = L->out[LO_240]; sv[S0 + 6] = L->out[LO_270]; sv[S0 + 7] = L->out[LO_SUB90];
    sv[S0 + 8] = L->oldv[LO_MAIN] < 0.5 ? 1.f : 0.f;
  }
}
static void voice_look(trio *t, tr_voice *v, double dt) {
  const tr_patch *pt = &t->patch; float *sv = v->sv; double *V = v->val; const double *N = t->nat0;
  int ch = v->ch & 15, U = (int)N[P_UnisonCount];
  /* LAW slots on the sources (the real "BR" brass preset: a lift that lengthens the amp's release was not heard at
     all): the envelopes', LFOs', ramps', glide's and Maths' own settings follow the slots too, as the slots stood at
     the last look (a block before); a new note looks twice before it sounds, so it starts with its slots in place */
  if (v->slots_ok) slots_move(t, v);
  /* glide (SOLO's reading of LinTime: a straight line in pitch, on time) */
  if (v->glide_q < 1) {
    double T = V[P_PitchGlide]; int gm = (int)N[P_GlideMode];
    /* LAW glide modes (SOLO's laws, held against the lab's glide takes here): LinRate's time is an octave's; Exp1 falls
       away as exp(-t / tau), tau half the time; Exp2 as two such in a row, (1 + t / tau) exp(-t / tau), tau a quarter */
    if (gm == GL_LINRATE) T *= fabs(v->key - v->keyfrom) / 12;
    if (gm >= GL_EXP1) {
      double tau = T * (gm == GL_EXP1 ? 0.5 : 0.25), x, r;
      v->glidet += dt; x = tau < 1e-4 ? 1e9 : v->glidet / tau; r = gm == GL_EXP1 ? exp(-x) : (1 + x) * exp(-x);
      if (r < 1e-5) { v->glide_q = 1; v->keynow = v->key; } else v->keynow = v->key + (v->keyfrom - v->key) * r;
    } else {
      v->glide_q = T < 1e-4 ? 1 : v->glide_q + dt / T; if (v->glide_q > 1) v->glide_q = 1;
      v->keynow = v->keyfrom + (v->key - v->keyfrom) * v->glide_q;
    }
  } else v->keynow = v->key;
  /* LAW strike glide (SOLO's law): from the last note's strike, falling away as exp(-t / tau), tau half the time set */
  if (v->velq > 0) {
    double T = V[P_VelGlide] * LAW_VELGLIDE_TAU;
    v->velq = T < 1e-4 ? 0 : v->velq * exp(-dt / T); if (v->velq < 1e-5) v->velq = 0;
    v->vel = v->veltarget + (v->velfrom - v->veltarget) * (float)v->velq;
  }
  /* the touches and the macros */
  sv[S_PERF1] = t->macro[0]; sv[S_PERF2] = t->macro[1]; sv[S_PERF3] = t->macro[2]; sv[S_PERFX] = t->macro[3]; sv[S_PERFY] = t->macro[4];
  sv[S_ONVEL] = v->vel; sv[S_OFFVEL] = v->lift; sv[S_PRESS] = t->ch[ch].press; sv[S_PLBEND] = t->ch[ch].bend;
  sv[S_PLSLIDEABS] = t->ch[ch].slide; sv[S_PLSLIDEABSON] = v->slide_on;
  { float d = (t->ch[ch].slide - v->slide_on) * (127.f / 63.f); sv[S_PLSLIDE] = d < 0 ? (d < -1 ? 1 : -d) : d > 1 ? 1 : d; }    /* SOLO: from where the finger came down, either way */
  for (int k = 0; k < 4; k++) sv[S_STEPSEQ + k] = t->lane[k];
  sv[S_MNPRESS] = t->ch[0].press; sv[S_MNBEND] = t->ch[0].bend; sv[S_MOD] = t->wheel; sv[S_BREATH] = t->breath; sv[S_EXPR] = t->expr;
  sv[S_PLGATE] = (float)v->held; sv[S_PLONGATE] = (float)v->held; sv[S_MNGATE] = t->nheld > 0; sv[S_MNONGATE] = t->nheld > 0; sv[S_PLTRIG] = v->first ? 1.f : 0.f;
  /* the keys */
  { int k = v->key < 0 ? 0 : v->key > 127 ? 127 : v->key, n = ((v->key % 12) + 12) % 12, at = (int)((n + 0.5) * 128 / 12);
    /* LAW zones (statement 45): zone 1 reads table C1 by key (measured); zone 2 by note reads C2 near (n + 1/2) 128 / 12 (first reading) */
    sv[S_KEYZONE1] = N[P_Keyzone1NoteScale] != 0 ? pt->zone[0][at] : pt->zone[0][k];
    sv[S_KEYZONE2] = N[P_Keyzone2NoteScale] != 0 ? pt->zone[1][at] : pt->zone[1][k];
    sv[S_PITCH] = (float)tr_clamp((v->keynow - 60) / 60, -1, 1); sv[S_SCALENOTE] = (float)n / 11; }
  /* the voices */
  sv[S_UNISON1] = U > 1 ? 2.f * v->uni / (U - 1) - 1 : 0;
  { int n = U, j = v->uni; float w = n > 1 ? (float)((j + 1) / 2) / (float)(n / 2 > 0 ? n / 2 : 1) : 0; sv[S_UNISON2] = (j & 1) ? w : -w; }
  { int G = (int)N[P_VoiceCount] / (U > 0 ? U : 1); sv[S_VOICE1] = G > 1 ? 2.f * v->group / (G - 1) - 1 : 0; sv[S_VOICE2] = sv[S_VOICE1]; }
  sv[S_ALT1] = v->alt[0]; sv[S_ALT2] = v->alt[1];
  sv[S_RAND1] = v->rand[0]; sv[S_RAND2] = v->rand[1]; sv[S_MRAND1] = v->mrand[0]; sv[S_MRAND2] = v->mrand[1];
  sv[S_VMRAND1] = v->vmrand[0]; sv[S_VMRAND2] = v->vmrand[1];
  sv[S_NOISE1] = v->noise[0]; sv[S_NOISE2] = v->noise[1]; sv[S_DRIFT] = (float)v->dy;
  /* envelopes: every shape at once, Mode picks the main one */
  {
    static const int EA[3] = { P_Env1A, P_Env2A, P_AmpA }, EM[3] = { P_Env1Mode, P_Env2Mode, P_AmpMode };
    static const int ES[3] = { S_ENV1, S_ENV2, S_AMPENV };
    for (int e = 0; e < 3; e++) {
      int a = EA[e], m = (int)N[EM[e]];
      tr_env_run(&v->env[e], dt, seconds(t, a, V), seconds(t, a + 1, V), V[a + 2], seconds(t, a + 3, V));
      sv[ES[e]] = (float)v->env[e].y[m < 0 || m >= EM_COUNT ? 0 : m];
      for (int k = 0; k < EM_COUNT; k++) sv[ES[e] + 1 + k] = (float)v->env[e].y[k];
    }
  }
  /* ramps */
  {
    int loop = N[P_RampLoop] != 0;
    tr_ramp_run(&v->ramp[0], dt, V[P_RampDelay] * V[P_RampMultiplier], V[P_RampRise] * V[P_RampMultiplier], loop);
    tr_ramp_run(&v->ramp[1], dt, V[P_RampDelay2] * V[P_RampMultiplier2], V[P_RampRise2] * V[P_RampMultiplier2], loop);
    sv[S_RAMP] = v->ramp[0].y; sv[S_RAMPTRANS] = tr_ramp_trans(v->ramp[0].y); sv[S_RAMP2] = v->ramp[1].y; sv[S_RAMP2TRANS] = tr_ramp_trans(v->ramp[1].y);
  }
  lfo_look(t, v, dt);
  /* the eight curves: what feeds each (AuxModSource 8..15), through its line, times its gain, lagging by its slew */
  for (int c = 0; c < 8; c++) {
    double cv[SP_N], x, y, sl = N[t->cslew[c]]; int bi = t->cbi[c] >= 0 && N[t->cbi[c]] != 0;
    const tr_src *in = &pt->aux[8 + c];
    for (int k = 0; k < SP_N; k++) cv[k] = N[t->cp[c][k]];
    x = formed(in, sv);
    /* LAW curve sides (group `maths`, glide takes, a bend swept from one end to the other through a +12 st slot):
     * with "both ways" on, the whole swing of a two-sided source is laid along the curve, 0 to 1 read as -1 to 1 (a
     * curve bent -0.5 gives -0.46 at the middle of the bend); with it off, a two-sided source is read by how far it is
     * from the middle and keeps its side, as Strobe2's glide curve does (an unbent glide curve is the bend itself, so
     * the +48 st slot most presets give it rests at the key). A one-sided source with "both ways" on: the same
     * stretch of 0..1 to -1..1, a guess until group `curve` is read. */
    if (tr_src_two_sided(in->id)) {
      double b = (in->form == F_UNI || in->form == F_INV) ? 2 * x - 1 : x;     /* the source's own -1..1 */
      if (bi) y = 2 * tr_spline(cv, 0.5 * (b + 1)) - 1;
      else y = (b < 0 ? -1 : 1) * tr_spline(cv, fabs(b));
    }
    else y = bi ? 2 * tr_spline(cv, x) - 1 : tr_spline(cv, x);
    y *= N[t->cgain[c]];
    if (!v->curve_set || sl < 0.0005) v->curve[c] = (float)y; else v->curve[c] += (float)((y - v->curve[c]) * (1 - exp(-dt / sl)));
    sv[S_STRIKEC + c] = v->curve[c];
  }
  v->curve_set = 1;
  /* Maths: inputs AuxModSource 0..7, each times its scale */
  for (int m = 0; m < 4; m++) {
    int P0 = P_Maths1Mode + 3 * m, mode = (int)N[P0];
    float a = formed(&pt->aux[2 * m], sv) * (float)V[P0 + 1], b = formed(&pt->aux[2 * m + 1], sv) * (float)V[P0 + 2], mono = a;
    /* Monomin / Monomax: this voice's A now beside every other sounding voice's A at its last look */
    if (mode == MA_MONOMIN || mode == MA_MONOMAX)
      for (int i = 0; i < TR_MAXV; i++) {
        const tr_voice *o = &t->v[i];
        if (o == v || !o->active) continue;
        if (mode == MA_MONOMIN ? o->maths[m].a < mono : o->maths[m].a > mono) mono = o->maths[m].a;
      }
    sv[S_MATHS1 + m] = tr_maths_run(&v->maths[m], mode, a, b, mono);
  }
  /* the slots, then every control a slot moves (statements 2 and 3) */
  for (int i = 0; i < TR_SLOTS; i++) v->slot[i] = pt->mute[i] ? 0 : formed(&pt->src[i], sv) * formed(&pt->scale[i], sv);
  slots_move(t, v); v->slots_ok = 1;
  v->first = 0;
}

/* the numbers the sound runs on, from the controls as they stand now. n: voice-rate samples until the next look */
static void voice_set(trio *t, tr_voice *v, int n, int jump) {
  const double *V = v->val; double osr = t->rate * t->os;
  static const int SCALE[3] = { P_Osc1Scale, P_Osc2Scale, P_Osc3Scale }, KEY[3] = { P_Osc1Key, P_Osc2Key, P_Osc3Key }, BEAT[3] = { P_Osc1Beat, P_Osc2Beat, P_Osc3Beat };
  static const int WAVE[3] = { P_Osc1Wave, P_Osc2Wave, P_Osc3Wave }, BLEND[3] = { P_Osc1Blend, P_Osc2Blend, P_Osc3Blend }, MIX[3] = { P_Osc1Mix, P_Osc2Mix, P_Osc3Mix };
  static const int RINGP[3] = { P_Osc1x2, P_Osc2x3, P_Osc3x1 };
  double pitch = V[P_OscPitch] + V[P_OscFine] + LAW_BEND * t->mbend, tune = V[P_Tune] / 440 * LAW_C4;
  for (int k = 0; k < 3; k++) {
    /* LAW pitch (statements 9 and 10): master pitch, the oscillator's own scale, Key % of the way from key 60, then the beat in hertz */
    double st = pitch + V[SCALE[k]] + V[KEY[k]] * (v->keynow - 60), f = tune * pow(2, st / 12) + V[BEAT[k]], inc, b = tr_clamp(V[BLEND[k]], 0, 1), lv;
    if (V[P_Osc1Low + k] != 0) f = V[BEAT[k]];
    inc = f / osr;
    /* LAW pitch a block late (statement 7): what a block works out, the frequency reaches in a straight line in Hz
       when the next block ends */
    if (jump) { v->inc[k] = v->tinc[k] = inc; v->dinc[k] = 0; }
    else if (LAW_PITCH_LATE) { v->dinc[k] = (v->tinc[k] - v->inc[k]) / n; v->tinc[k] = inc; }
    else v->dinc[k] = (inc - v->inc[k]) / n;
    if (k != 2) tr_wave_set(&v->wave[k], V[WAVE[k]]);
    /* LAW sine above 50 (measured, `osc/sine wave 55` to `98`): the bend is for the triangle-to-saw half only; above
     * 50 % the wave with Sine on is the one without it, overtone for overtone */
    v->sine[k] = V[P_Osc1Sin + k] != 0 && V[WAVE[k]] <= 0.5; v->pwr[k] = V[P_Osc1Pwr + k] != 0; v->pinkon[k] = V[P_Osc1Pink + k] != 0;
    /* LAW blend (statement 17; straight fades are a guess): the middle is the oscillator alone */
    v->gO[k] = (float)(b < 0.5 ? 2 * b : 2 - 2 * b); v->gH[k] = (float)(b < 0.5 ? 1 - 2 * b : 0); v->gN[k] = (float)(b > 0.5 ? 2 * b - 1 : 0);
    v->ringk[k] = (float)V[RINGP[k]];
    /* LAW out (statement 19, measured on `osc/level 10` to `75`): a straight fader, 10 % = -20 dB. The filter mix's
       straight split is a guess */
    lv = v->pwr[k] ? tr_clamp(V[P_Osc1Level + k], 0, 1) : 0;
    v->lev1[k] = (float)(lv * (1 - tr_clamp(V[MIX[k]], 0, 1))); v->lev2[k] = (float)(lv * tr_clamp(V[MIX[k]], 0, 1));
  }
  v->wave3 = V[P_Osc3Wave]; tr_wave_set(&v->wave[2], v->wave3);
  { double hz = 1 / (t->rate * TR_OS);
    v->fm12 = (float)(hz * fm_hz(V[P_Osc1FM2])); v->fm13 = (float)(hz * fm_hz(V[P_Osc1FM3])); v->fm23 = (float)(hz * fm_hz(V[P_Osc2Fm3])); }
  v->wm32 = (float)V[P_Osc3Wm2]; v->sync2 = (float)V[P_Osc2Sync1]; v->sync3 = (float)V[P_Osc3Sync1];
  {
    /* LAW amp, level, pan (statement 31): the amp bends (below, voice_sound); pan as on the Strobe2 kind: one side
       falls in a straight line, the other stays */
    float amp = (float)(tr_clamp(V[P_Amp], 0, 100) * v->sv[S_AMPENV]);
    double pan = tr_clamp(V[P_Pan], -1, 1), lev = tr_clamp(V[P_Level], 0, 100) * LAW_OUT;
    float l = (float)(lev * (pan > 0 ? 1 - pan : 1)), r = (float)(lev * (pan < 0 ? 1 + pan : 1));
    v->lvl[0] = l; v->lvl[1] = r;
    if (jump) { v->amp = amp; v->damp = 0; } else v->damp = (amp - v->amp) / n;
    /* LAW dirt (statement 4): each voice's share of the noise, once a block */
    { double lv = tr_clamp(V[P_AnalogNoise], 0, 1) / 2; v->dm = t->dirt_on ? lv * lv * lv : 0; }
    for (int p = 0; p < 2; p++) {
      /* LAW cutoff (statement 24, measured on `filter/KIND L4 cutoff N`): 261.63 Hz times the filter's Scale, raised by
       * Key % of (key - 60) semitones, the bend on channel 1 counted in the key; with Link on also by VCF 1+2 and the
       * two envelopes times their depths */
      int q = p ? 1 : 0;
      double st = V[q ? P_Filt2Scale : P_Filt1Scale] + V[q ? P_Filt2Key : P_Filt1Key] * (v->keynow + LAW_BEND * t->mbend - 60);
      if (V[q ? P_Filt2Link : P_Filt1Link] != 0) st += V[P_FiltCutoff] + V[P_FiltEnv1] * v->sv[S_ENV1] + V[P_FiltEnv2] * v->sv[S_ENV2];
      v->fon[p] = V[q ? P_Filt2Pwr : P_Filt1Pwr] != 0;
      /* LAW corner (q10 statement 1): in Hz held to 15 kHz, before oscillator 3's push is added */
      if (v->fon[p]) tr_filt_set(&v->filt[p], (int)V[q ? P_Filt2Mode : P_Filt1Mode], tr_clamp(LAW_C4 * pow(2, st / 12), -15000, 15000),
                                 V[q ? P_Filt2Res : P_Filt1Res], V[q ? P_Filt2Drive : P_Filt1Drive], osr, n, jump);
      v->ffm[p] = (float)ffm_hz(V[q ? P_Filt2Fm3 : P_Filt1Fm3]);
      /* LAW width (statement 29, `route/spread -100, -50, 50, 100`, path 1 and path 2 side by side: theirs L and R
       * within 0.4 dB of this): Width spreads the two paths, a straight pan of each about the middle, path 1 to the
       * left as it rises (Width w: path 1 L x (1 + w), R x (1 - w), path 2 the other way), side by side only (the
       * manual's words; in 1>2 and 2>1 a guess) */
      { double w = (V[P_FiltRouting] < 1.5 ? tr_clamp(V[P_FiltSpread], -1, 1) : 0) * (p ? -1 : 1);
        v->gl[p] = (float)(1 + w); v->gr[p] = (float)(1 - w); }
      v->dry[p] = fader(V[p ? P_Mix2Dry : P_Mix1Dry]); v->wet[p] = fader(V[p ? P_Mix2Wet : P_Mix1Wet]);
      v->toB[p] = (float)tr_clamp(V[p ? P_Mix2Route : P_Mix1Route], 0, 1);
      /* LAW shapers (trio_shaper.h): shaper 1 in path 1, shaper 2 in path 2, the K types' tilt and the folds' split
       * following the key's own frequency */
      tr_shp_set(&v->shp[p], V[q ? P_Shpr2Pwr : P_Shpr1Pwr] != 0, V[q ? P_Shpr2Post : P_Shpr1Post] != 0,
                 (int)V[q ? P_Shpr2Type : P_Shpr1Type], V[q ? P_Shpr2Drive : P_Shpr1Drive], V[q ? P_Shpr2Lp : P_Shpr1Lp],
                 tune * pow(2, (v->keynow - 60) / 12), osr, jump ? 0 : n);
    }
    v->route = (int)V[P_FiltRouting];
  }
}

static inline float pink_run(float *s, float w) {      /* white into pink, three poles (P. Kellet's fit) */
  s[0] = 0.99765f * s[0] + w * 0.0990460f; s[1] = 0.96300f * s[1] + w * 0.2965164f; s[2] = 0.57000f * s[2] + w * 1.0526913f;
  return (s[0] + s[1] + s[2] + w * 0.1848f) * 0.25f;
}

/* one path: its shaper before the filter (Post off), the filter (a filter switched off passes the sound), its shaper
 * after the filter (Post on) */
static inline float path_run(tr_voice *v, int p, float x, double w3) {
  double y = x; tr_shp *sh = &v->shp[p];
  if (sh->on && !sh->post) y = tr_shp_run(sh, y);
  if (v->fon[p]) y = tr_filt_run(&v->filt[p], y, v->ffm[p] * w3);
  if (sh->on && sh->post) y = tr_shp_run(sh, y);
  return (float)y;
}

/* n voice-rate samples of one voice, added to the four buses (A left, A right, B left, B right) */
/* LAW amp bend (code reading, cypher2-q5-answer.md statement 5; lab `amp`, a sine at +12 dB: its first overtone
 * 0.361 % low, as theirs): the amp's gain a times the wave, in the original's unit (a full oscillator 0.5, here 1),
 * scaled by 0.05 into the comb's bend P (held to 2.281, v - (0.4 v)^3 twice) and back. Level and Pan come after. */
#define LAW_AMP_IN 0.025f
static inline float amp_bend(float a, float x) { return (float)(tr_comb_P(LAW_AMP_IN * a * x) / LAW_AMP_IN); }
static void voice_sound(trio *t, tr_voice *v, int at, int n) {
  float *AL = t->bus[0] + at, *AR = t->bus[1] + at, *BL = t->bus[2] + at, *BR = t->bus[3] + at;
  const double m = v->dm, dhz = LAW_DIRT_HZ / (t->rate * TR_OS);
  const int nA = v->dirt_amp && !(v->toB[0] >= 1 && v->toB[1] >= 1), nB = v->dirt_amp && !nA;
  for (int s = 0; s < n; s++) {
    int i = v->i++; double i1, i2, i3, sf, mL = m * t->dl[s], mR = m * t->dr[s]; float r[3], h[3], b[3], o[3], x[2], y, pre[2], post[2];
    v->amp += v->damp;
    for (int k = 0; k < 3; k++) v->inc[k] += v->dinc[k];
    i1 = v->inc[0]; i2 = v->inc[1]; i3 = v->inc[2];
    /* LAW dirt pitch (statement 7): all three oscillators move by 3528 m L Hz, whatever the key, and only by L */
    if (m != 0) { double d = dhz * mL; i1 += d; i2 += d; i3 += d; }
    if (v->wait > 0) { double go = v->wait >= 1 ? 0 : 1 - v->wait; i1 *= go; i2 *= go; i3 *= go; v->wait -= 1; }
    /* LAW fm (q10 statements 11 to 13): the push is added to the pitch, in full from a note's first frame (not part of
     * its climb), and the sum held to -0.5..0.5 cycles a frame, through zero and backwards; it hears the pushing wave
     * LAW_FM_LAG frames old, through that oscillator's second cut. FM2 and FM3 add up */
    { int j = (v->fmi - LAW_FM_LAG) & 7; double w2 = v->fmq[1][j], w3 = v->fmq[2][j];
      i1 = tr_clamp(i1 + v->fm12 * w2 + v->fm13 * w3, -0.5, 0.5); i2 = tr_clamp(i2 + v->fm23 * w3, -0.5, 0.5); }
    tr_osc_step(&v->osc[0], &v->wave[0], i, i1, -1, 0, v->last[1]);
    sf = v->osc[0].wrapped ? v->osc[0].wrap_f : -1;
    /* LAW wm (statement 15): oscillator 3's wave is its setting plus the depth times oscillator 2's wave */
    if (v->wm32 != 0) tr_wave_set(&v->wave[2], v->wave3 + LAW_WM * v->wm32 * v->wb[1]);
    tr_osc_step(&v->osc[2], &v->wave[2], i, i3, v->sync3 > 0 ? sf : -1, v->sync3, v->last[0]);
    tr_osc_step(&v->osc[1], &v->wave[1], i, i2, v->sync2 > 0 ? sf : -1, v->sync2, v->last[2]);
    for (int k = 0; k < 3; k++) {
      r[k] = tr_osc_raw(&v->osc[k], i); h[k] = tr_osc_hold(&v->osc[k], i);
      if (v->sine[k]) r[k] = (float)tr_sine_bend(tr_clamp(r[k], -1, 1));
      if (!v->pwr[k]) r[k] = 0;
      float nz = 0;
#if LAW_SHIFT_BLEND
      /* LAW start after Blend (cypher2-q10-answer.md statement 3: what goes to the mixer is "after Blend and its noise,
       * after the slow cut with the one size low still on it"): the offset and the slow cut come after Blend, so an
       * oscillator turned all to noise still opens a fresh voice with a step of minus its size */
      b[k] = v->gO[k] * r[k] + v->gH[k] * h[k];
      if (v->gN[k] != 0) { float w = tr_rnd1(&v->rng); nz = v->gN[k] * (v->pinkon[k] ? (float)LAW_PINK * pink_run(v->pink[k], w) : (float)LAW_NOISE * w); b[k] += nz; }
      if (v->pwr[k]) {
        double y = b[k] + LAW_OSC_SHIFT;
        v->cut[k][1] += t->hpa[1] * (y - v->cut[k][1]); b[k] = (float)(y - v->cut[k][1]);
        r[k] = (float)(r[k] + LAW_OSC_SHIFT - v->cut[k][1]);
      }
      v->last[k] = r[k];
#else
      if (v->pwr[k]) {
        double y = r[k] + LAW_OSC_SHIFT;
        v->cut[k][1] += t->hpa[1] * (y - v->cut[k][1]); r[k] = (float)(y - v->cut[k][1]);
      }
      v->last[k] = r[k];
      b[k] = v->gO[k] * r[k] + v->gH[k] * h[k];
      if (v->gN[k] != 0) { float w = tr_rnd1(&v->rng); nz = v->gN[k] * (v->pinkon[k] ? (float)LAW_PINK * pink_run(v->pink[k], w) : (float)LAW_NOISE * w); b[k] += nz; }
#endif
      /* LAW fm cut (q10 statement 12): what pushes is the oscillator as it goes to the mixer through one more low cut,
       * at its own pitch over 2 pi (so a sine loses 1.2 % and turns 9 degrees forward): the offset of LAW start comes
       * through it at a thousandth and dies away over a second. A fresh voice's cut stands at 0.5 (statement 13) */
      if (k) { double F = fabs(v->inc[k]), w = b[k] - v->fmr[k]; v->fmr[k] += (F < 0.5 ? F : 0.5) * w; v->fmq[k][v->fmi & 7] = (float)w; }
      v->wb[k] = b[k];
    }
    v->fmi++;
    /* LAW dirt out (statement 8): noise on what oscillators 1 and 2 put out, before their levels and the ring (5 m L and
       10 m R in the original's unit); the reader's faint product with the Blend noises (statement 9) is left out */
    if (m != 0) { b[0] += (float)(10 * mL); b[1] += (float)(20 * mR); }
    /* LAW ring (statement 18, measured on `blend/osc 1 times osc 2 at 25..100` by least squares against our own
     * oscillators alone: the overtones to 1-4 %): Ring fades the oscillator out and the product in, and the product is
     * 4/pi times that of the two waves as they stand, the slow offset of LAW start still on them (which is what makes the
     * fundamental die away over a fresh voice's first second); the 2.5 Hz cut comes later (LAW cut after) */
    for (int k = 0; k < 3; k++) {
      double rk = v->ringk[k], nb = b[k == 2 ? 0 : k + 1];
      o[k] = rk == 0 ? b[k] : (float)((1 - rk) * b[k] + rk * LAW_RING_G * (b[k] * nb + LAW_RING_C * (b[k] + nb)));
    }
    x[0] = v->lev1[0] * o[0] + v->lev1[1] * o[1] + v->lev1[2] * o[2];
    x[1] = v->lev2[0] * o[0] + v->lev2[1] * o[1] + v->lev2[2] * o[2];
    {
      /* LAW paths (statements 21 and 29): each path (its shaper and filter, path_run), side by side (1+2), the second
       * turned over (1-2), or one into the other (1>2, 2>1). The tap "pre" is what enters a path, "post" what leaves it (what the taps carry in one-into-the-other is a guess) */
      int R = v->route;
      if (R == 3) {
        post[1] = path_run(v, 1, x[1], b[2]); pre[1] = x[1];
        pre[0] = x[0] + post[1]; post[0] = path_run(v, 0, pre[0], b[2]);
      } else {
        post[0] = path_run(v, 0, x[0], b[2]); pre[0] = x[0];
        pre[1] = R == 2 ? x[1] + post[0] : x[1]; post[1] = path_run(v, 1, pre[1], b[2]);
        if (R == 1) post[1] = -post[1];
      }
    }
    {
      float xa[2] = { 0, 0 }, xb[2] = { 0, 0 };
      for (int p = 0; p < 2; p++) {
        y = v->dry[p] * pre[p] + v->wet[p] * post[p];
        v->pcut[p] += t->hpa[0] * (y - v->pcut[p]); y -= (float)v->pcut[p];   /* LAW cut after */
        xa[0] += y * v->gl[p] * (1 - v->toB[p]); xa[1] += y * v->gr[p] * (1 - v->toB[p]);
        xb[0] += y * v->gl[p] * v->toB[p]; xb[1] += y * v->gr[p] * v->toB[p];
      }
      /* LAW dirt amp (statements 5 and 6), in bus A, or in B when the voice sends everything there (a guess) */
      if (nA) { AL[s] += (float)tr_dirt_amp(v->amp, xa[0], mL) * v->lvl[0]; AR[s] += (float)tr_dirt_amp(v->amp, xa[1], mR) * v->lvl[1]; }
      else { AL[s] += amp_bend(v->amp, xa[0]) * v->lvl[0]; AR[s] += amp_bend(v->amp, xa[1]) * v->lvl[1]; }
      if (nB) { BL[s] += (float)tr_dirt_amp(v->amp, xb[0], mL) * v->lvl[0]; BR[s] += (float)tr_dirt_amp(v->amp, xb[1], mR) * v->lvl[1]; }
      else if (v->toB[0] != 0 || v->toB[1] != 0) { BL[s] += amp_bend(v->amp, xb[0]) * v->lvl[0]; BR[s] += amp_bend(v->amp, xb[1]) * v->lvl[1]; }
    }
  }
}

/* ================= keys ================= */
static int groups(const trio *t, int *uni) {
  int U = (int)t->nat0[P_UnisonCount], V = (int)t->nat0[P_VoiceCount], G;
  if (U < 1) U = 1;
  if (U > 16) U = 16;
  if (V < U) V = U;
  if (V > TR_MAXV) V = TR_MAXV;
  G = V / U; if (G < 1) G = 1;
  *uni = U; return G;
}
static void group_start(trio *t, int g, int key, int ch, float vel, int first_key, int glide) {
  int U, G = groups(t, &U); const double *N = t->nat0;
  (void)G;
  t->altn++;
  for (int u = 0; u < U; u++) {
    tr_voice *v = &t->v[g * U + u]; int was = v->active;
    double from = glide ? (was ? v->keynow : t->lastkey) : key;
    v->velfrom = was ? v->vel : t->lastvel; v->veltarget = vel;
    if (N[P_VelGlide] < LAW_GLIDE_LEAST || v->velfrom == vel) { v->vel = vel; v->velq = 0; } else { v->vel = v->velfrom; v->velq = 1; }
    v->active = 1; v->played = 1; v->dleft = -1; v->held = 1; v->key = key; v->ch = ch; v->uni = u; v->group = g; v->lift = 0; v->born = ++t->clock; v->first = 1;
    v->slide_on = t->ch[ch & 15].slide; v->curve_set = 0;
#if LAW_CUT_REST
    /* LAW cuts at rest (six notes 8 s apart of three Dimension Art leads and clavs, each as loud as the same note alone
     * after a load, to within 1 to 4 dB; with the cuts held while the voice was free ours went up to 25 dB quiet through
     * the rings): with Reset on, what an oscillator's slow cut and its paths' 2.5 Hz cuts held fades while the voice
     * stands free, so a note after a long pause opens with the one size low again, as a fresh voice does. The slow
     * cut's fade over LAW_FREE_TAU is a fit: at its own 0.97 s the lab's `zones` (notes 0.5 s apart) came out 0.6 dB
     * loud, and with no fade below 1 s `onset/saw reset on` lost its gain (1.92 -> 1.14 dB at 2 s; `moved` 1.51 -> 0.93,
     * `slots` 2.06 -> 1.62, the step pages and `source` better too). With Reset off they keep what they held (`saw reset
     * off` and `sine reset off` worse otherwise: the wave goes on where it stood). Not read in the code: cypher2-q11 */
    if (!was) {
      double g = t->now - v->freed, k2 = exp(-g / LAW_FREE_TAU), k1 = exp(-2 * TR_PI * LAW_LOWCUT1 * g); int any = 0;
      for (int k = 0; k < 3; k++) if (N[P_Osc1Reset + k] != 0) { v->cut[k][1] *= k2; any = 1; }
      if (any) { v->pcut[0] *= k1; v->pcut[1] *= k1; }
    }
#endif
    v->keyfrom = from; v->glide_q = from == key ? 1 : 0; v->glidet = 0; v->keynow = v->keyfrom;
    /* LAW dice at a note (q9 statements 2, 3, 7): the voice draws its MRand pair, then Rand: a draw and a pink value;
       each voice counts its own notes, a unison note's voices too */
    { double m1, m2, u, p; tr_dice_m(&v->gm, &m1, &m2); u = tr_dice_draw(&v->grand); p = tr_dice_pink(&v->grand);
      v->mrand[0] = (float)(2 * m1); v->mrand[1] = (float)(2 * m2); v->rand[0] = (float)u; v->rand[1] = (float)(2 * p); }
    v->alt[0] = (t->altn & 1) ? 1.f : -1.f; v->alt[1] = (float)((int)(t->altn % 3) - 1);
    for (int k = 0; k < 4; k++) memset(&v->maths[k], 0, sizeof v->maths[k]);
    if (!was) { for (int e = 0; e < 3; e++) memset(&v->env[e], 0, sizeof v->env[e]); v->amp = 0; }
    gate_all(t, v, first_key);
    /* LAW start (statement 13): with Reset on a note starts at the oscillator's Phase, its lowest point at 0 */
    for (int k = 0; k < 3; k++) if (N[P_Osc1Reset + k] != 0) {
      static const int PH[3] = { P_Osc1Phase, P_Osc2Phase, P_Osc3Phase };
      double p = N[PH[k]]; v->osc[k].p = p - floor(p); v->osc[k].held = 0;
      v->wait = (t->fresh ? LAW_WAIT_FIRST : LAW_WAIT) * t->rate * TR_OS;
    }
    memcpy(v->val, t->nat0, sizeof v->val);
    v->slots_ok = 0; voice_look(t, v, 0); v->first = 1; voice_look(t, v, 0); voice_set(t, v, 1, 1);
  }
}
/* LAW held keys (the lab's glide `priority` takes, Voices 1, four keys down at once): a key that finds every voice
   held by a key sounds only if it wins, by Priority, over the note that would give way; else it waits, still down. A
   sounding key let go hands its voice to the best key still waiting. Ties go to the key that went down first (Softest
   with equal strikes plays as Oldest) */
static int key_beats(int prio, int ka, float sa, unsigned oa, int kb, float sb, unsigned ob) {
  switch (prio) {
  case PR_OLDEST: return oa < ob;
  case PR_HIGHEST: return ka != kb ? ka > kb : oa < ob;
  case PR_LOWEST: return ka != kb ? ka < kb : oa < ob;
  case PR_HARDEST: return sa != sb ? sa > sb : oa < ob;
  case PR_SOFTEST: return sa != sb ? sa < sb : oa < ob;
  default: return oa > ob;
  }
}
static void key_down(trio *t, int ch, int key, float strike, unsigned order) {
  if (t->nhk == TR_KEYS) { memmove(&t->hk[0], &t->hk[1], (TR_KEYS - 1) * sizeof t->hk[0]); t->nhk--; }
  t->hk[t->nhk].ch = ch; t->hk[t->nhk].key = key; t->hk[t->nhk].strike = strike; t->hk[t->nhk].order = order; t->nhk++;
  t->nheld = t->nhk;
}
static void key_up(trio *t, int ch, int key) {
  for (int i = 0; i < t->nhk; i++) if (t->hk[i].ch == ch && t->hk[i].key == key) {
    memmove(&t->hk[i], &t->hk[i + 1], (size_t)(t->nhk - i - 1) * sizeof t->hk[0]); t->nhk--; break;
  }
  t->nheld = t->nhk;
}
static int key_sounding(const trio *t, unsigned order) {
  int U, G = groups(t, &U);
  for (int g = 0; g < G; g++) if (t->v[g * U].active && t->v[g * U].held && t->v[g * U].korder == order) return 1;
  return 0;
}
static void key_start(trio *t, int g, int ch, int key, float strike, unsigned order, int first_key) {
  int U; groups(t, &U);
  t->phase = 0;                                         /* LAW block: a note event cuts the block */
  /* LAW glide (the lab's glide `apart` takes): with Legato off every note glides from the last one, apart or not;
     with Legato on only a note that overlaps one still down. At the knob's foot (0.5 ms, the lab's base) no note
     glides: the key-zone takes jump from key to key with the wave exact. Under 1 ms counts as none, as in SOLO */
  group_start(t, g, key, ch, strike, first_key, t->nat0[P_PitchGlide] >= LAW_GLIDE_LEAST && (t->nat0[P_Legato] == 0 || !first_key));
  for (int u = 0; u < U; u++) t->v[g * U + u].korder = order;
  t->lastkey = key; t->lastvel = strike; t->fresh = 0;
}
static void voice_off(trio *t, int ch, int key, double lift);
static int voice_on(trio *t, int ch, int key, double strike) {
  int U, G = groups(t, &U), g = -1, prio = (int)t->nat0[P_Priority], first_key = t->nheld == 0; unsigned best = 0, order;
  if (strike <= 0) { voice_off(t, ch, key, 0); return -1; }
  order = ++t->keyclock; key_down(t, ch, key, (float)tr_clamp(strike, 0, 1), order);
  /* a silent voice takes the note: with LAW_VOICE_NEXT the one that started longest ago (so notes go round all the
     voices), else the first */
  for (int i = 0; i < G; i++) if (!t->v[i * U].active && (g < 0 || (LAW_VOICE_NEXT && t->v[i * U].born < best))) { g = i; best = t->v[i * U].born; if (!LAW_VOICE_NEXT) break; }
  if (g < 0) for (int i = 0; i < G; i++) if (!t->v[i * U].held && (g < 0 || t->v[i * U].born < best)) { g = i; best = t->v[i * U].born; }
  if (g < 0) {                                          /* all held: the note that loses to every other may give way */
    int w = 0;
    for (int i = 1; i < G; i++) {
      const tr_voice *a = &t->v[w * U], *b = &t->v[i * U];
      if (key_beats(prio, a->key, a->veltarget, a->korder, b->key, b->veltarget, b->korder)) w = i;
    }
    g = w;
    { const tr_voice *l = &t->v[g * U];
      if (!key_beats(prio, key, (float)tr_clamp(strike, 0, 1), order, l->key, l->veltarget, l->korder)) { t->phase = 0; return -1; } }   /* it waits */
    for (int u = 0; u < U; u++) t->v[g * U + u].held = 0;
  }
  key_start(t, g, ch, key, (float)tr_clamp(strike, 0, 1), order, first_key);
  return g * U;
}
static void voice_off(trio *t, int ch, int key, double lift) {
  int U, G = groups(t, &U), prio = (int)t->nat0[P_Priority];
  key_up(t, ch, key);
  for (int g = 0; g < G; g++) {
    tr_voice *v0 = &t->v[g * U]; int w = -1;
    if (!v0->active || !v0->held || v0->key != key || v0->ch != ch) continue;
    t->phase = 0;
    /* the best key still waiting takes this voice */
    for (int i = 0; i < t->nhk; i++) if (!key_sounding(t, t->hk[i].order) &&
        (w < 0 || key_beats(prio, t->hk[i].key, t->hk[i].strike, t->hk[i].order, t->hk[w].key, t->hk[w].strike, t->hk[w].order))) w = i;
    if (w >= 0) {
      for (int u = 0; u < U; u++) t->v[g * U + u].held = 0;
      t->lastkey = key; key_start(t, g, t->hk[w].ch, t->hk[w].key, t->hk[w].strike, t->hk[w].order, 0);
      return;
    }
    for (int u = 0; u < U; u++) {
      tr_voice *v = &t->v[g * U + u];
      v->held = 0; v->lift = (float)tr_clamp(lift, 0, 1);
      for (int e = 0; e < 3; e++) tr_env_gate(&v->env[e], 0, 0);
    }
    return;
  }
}

/* a key goes to the step page as well; with its input on and SeqMode not Off it sounds only through the page (q6
   statement 13). Either way it is a note event, and cuts the block */
void trio_note_on(trio *t, int ch, int key, double strike) {
  if (strike <= 0) { trio_note_off(t, ch, key, 0); return; }
  band_seq_key(&t->seq, &t->page, key, ch, strike, 1);
  if (band_seq_takes_keys(&t->page)) { t->phase = 0; return; }
  voice_on(t, ch, key, strike);
}
void trio_note_off(trio *t, int ch, int key, double lift) {
  band_seq_key(&t->seq, &t->page, key, ch, 0, 0);
  if (band_seq_takes_keys(&t->page)) { t->phase = 0; return; }
  voice_off(t, ch, key, lift);
}

/* ================= the sound out ================= */
/* how long a block that starts now may be (LAW block): 64 voice samples, cut short by the song's next clock tick (96 to
 * a beat, at whole frames rounded down, counted from the load) and by the next cut the caller knows of (the end of a
 * buffer the host asked for, or a note event) */
static int block_len(const trio *t, int cut) {
  double spt = t->rate * 60 / t->bpm / 96; long k = (long)floor((double)t->song / spt) + 1, at = (long)floor(k * spt);
  int n = TR_BLOCK;
  while (at <= t->song) at = (long)floor(++k * spt);
  if (at - t->song < n) n = (int)(at - t->song);
  return n < cut ? n : cut;
}
/* LAW the voice the effects and the step page's own controls read (code reading, rack-q8 statement 6 and cypher2-q8
   statement 5; the lab's four `two fingers` takes and `two fingers high then low press, arp power off`): one voice,
   never a sum. With GlobalArpPower on it is the voice named: voice 1 from the load, then the voice of each arpeggio
   step that plays the first note of its list. It is read whether it sounds or not, with the values it last had (a
   free voice keeps its slots). With GlobalArpPower off it is the newest note still in a voice, ringing ones included,
   else voice 1 */
static const tr_voice *fx_voice(const trio *t) {
  const tr_voice *nv = 0;
  if (t->named >= 0 && t->named < TR_MAXV) return &t->v[t->named];
  for (int i = 0; i < TR_MAXV; i++) if (t->v[i].active && (!nv || t->v[i].born > nv->born)) nv = &t->v[i];
  return nv ? nv : &t->v[0];
}
/* what the synth tells its effects (statement 49): its own effect controls and the slots of the voice fx_voice names */
static void fx_look(trio *t) {
  const tr_voice *fv = fx_voice(t); const double *V = fv->val; rack_ctl c;
  rack_ctl_init(&c);
  c.power = (float)V[P_GlobalFxPower];
  for (int i = 0; i < RACK_PLACES; i++) c.place[i] = (float)V[P_FxPower1 + i];
  c.mix[0] = (float)V[P_FxLevel1]; c.mix[1] = (float)V[P_FxLevel2];
  c.parallel = V[P_AuxMode1] >= 0.5; c.nslots = TR_SLOTS;
  for (int i = 0; i < TR_SLOTS && i < RACK_SLOTS; i++) c.slot[i] = fv->slot[i];
  rack_set(t->fx, &c);
}
/* up to room frames (at most 64) of the four buses, within the block under way or a new one; cut: frames to the next
 * cut; fx: through the effects (A and B come out summed in A). Returns the frames made */
static int run(trio *t, float *const out[4], int room, int cut, int fx) {
  int n, n2;
  if (t->phase == 0) {
    double dt;
    t->blen = block_len(t, cut);
    if (!t->page.power) t->named = -1;                  /* GlobalArpPower off: the newest note (fx_voice) */
    if (t->page.found && t->page.power) {
      /* the step page moves first: its block stops where one of its notes starts; the ends that fall in the block are
         sent at its start, before the starts (q6 statement 7); its lanes are worked out for the block's end */
      band_seq_event ev[BAND_SEQ_NOTES + 4]; int ne; const band_seq_set *pg = &t->page;
      if (t->page.nmods) {
        /* LAW page slots (code reading, q8 statements 5 and 6; the lab's q8 climb: all 53 notes): the page reads one
           voice's slots, fx_voice's, once a block at its very start, so a block old. A page control's _ModN reads
           source N (band_seq_moved) */
        band_seq_moved(&t->page, fx_voice(t)->slot, TR_SLOTS, &t->pagev); pg = &t->pagev;
      }
      t->blen = band_seq_step(&t->seq, pg, t->bpm, t->blen, ev, BAND_SEQ_NOTES + 4, &ne);
      if (t->blen < 1) t->blen = 1;
      for (int k = 0; k < 4; k++) t->lane[k] = (float)band_seq_lane(&t->seq, k);
      for (int i = 0; i < ne; i++) {
        if (!ev[i].on) { voice_off(t, ev[i].ch, ev[i].key, 0.5); continue; }
        { int w = voice_on(t, ev[i].ch, ev[i].key, ev[i].strike); if (ev[i].first && w >= 0) t->named = w; }
      }
      t->phase = 0;
    }
    dt = t->blen / t->rate; t->now += dt;
    t->mbend += (t->ch[0].bend - t->mbend) * (1 - exp(-dt / LAW_MBEND_TAU));
    for (int i = 0; i < TR_MAXV; i++) voice_dice_block(&t->v[i], dt);
    /* voice 1's LFOs run while it is silent too (statement 9) */
    if (!t->v[0].active) { memcpy(t->v[0].val, t->nat0, sizeof t->v[0].val); lfo_look(t, &t->v[0], dt); }
    for (int i = 0; i < TR_MAXV; i++) if (t->v[i].active) {
      tr_voice *v = &t->v[i];
      memcpy(v->val, t->nat0, sizeof v->val);
      voice_look(t, v, dt); voice_set(t, v, t->blen * TR_OS, 0);
      if (!v->held && tr_env_quiet(&v->env[2], (int)t->nat0[P_AmpMode])) {
        v->active = 0; v->damp = 0; v->freed = t->now;
        /* LAW dirt tail (lab `dirt/nothing 10`, `40`, `100`: at Level 10 % the last of the noise is 63.4 ms after the
           key went up, 55.6 ms after it came back in; at 40 and 100 % it runs to the end, 12 s on; the line between
           and when the time is counted from are guesses) */
        v->dleft = v->dm < LAW_DIRT_KEEP ? (long)(LAW_DIRT_TAIL * t->rate * TR_OS) : -1;
      }
    }
    if (fx && t->fxon) fx_look(t);
    if (t->dirt_on) {
      /* LAW dirt (statement 6): the amp lets the noise in only in a block where its gain stands still (moving by no more
         than 0.000001 a step), silence too, and it looks at four voices together; the hum starts its turn again */
      tr_dirt_block(&t->dirt);
      for (int g = 0; g < TR_MAXV; g += 4) {
        int still = 1;
        for (int i = g; i < g + 4; i++) if (t->v[i].active && fabsf(t->v[i].damp) > 1e-6f) still = 0;
        for (int i = g; i < g + 4; i++) t->v[i].dirt_amp = still && t->v[i].played;
      }
    }
  }
  n = t->blen - t->phase;
  if (n > room) n = room;
  n2 = n * TR_OS;
  for (int b = 0; b < 4; b++) memset(t->bus[b], 0, sizeof(float) * (size_t)n2);
  if (t->dirt_on) for (int s = 0; s < n2; s++) tr_dirt_step(&t->dirt, &t->dl[s], &t->dr[s]);
  {
    int any = 0;
    for (int i = 0; i < TR_MAXV; i++) if (t->v[i].active) { voice_sound(t, &t->v[i], 0, n2); any = 1; }
    /* LAW dirt (statement 6): a voice that has played and gone quiet still lets the noise in at its amp, for as long as
       the engine runs */
    if (t->dirt_on) for (int i = 0; i < TR_MAXV; i++) {
      tr_voice *v = &t->v[i]; int b, m2 = n2;
      if (v->active || !v->dirt_amp || v->dm == 0 || v->dleft == 0) continue;
      if (v->dleft > 0) { if (v->dleft < m2) m2 = (int)v->dleft; v->dleft -= m2; }
      b = v->toB[0] >= 1 && v->toB[1] >= 1 ? 2 : 0;
      for (int s = 0; s < m2; s++) {
        t->bus[b][s] += (float)tr_dirt_amp(0, 0, v->dm * t->dl[s]) * v->lvl[0];
        t->bus[b + 1][s] += (float)tr_dirt_amp(0, 0, v->dm * t->dr[s]) * v->lvl[1];
      }
      any = 1;
    }
    /* with every voice quiet the way down rings out below -180 dB and is then set to rest, so that the output is
     * exactly nothing, as the original's is once a release is over */
    if (!any) for (int b = 0; b < 4; b++) {
      double m = 0;
      for (int i = 0; i < DEC_N; i++) m = fmax(m, fmax(fabs(t->dec[b].x[i]), fabs(t->dec[b].y[i])));
      if (m < 1e-9) memset(&t->dec[b], 0, sizeof t->dec[b]);
    }
  }
  if (fx && t->fxon) {                                  /* the effects, at the voices' rate, before the way down */
    rack_render(t->fx, t->bus[0], t->bus[1], t->bus[2], t->bus[3], t->bus[0], t->bus[1], n2);
    memset(t->bus[2], 0, sizeof(float) * (size_t)n2); memset(t->bus[3], 0, sizeof(float) * (size_t)n2);
  }
  for (int b = 0; b < 4; b++) {
    float *o = out[b], *x = t->bus[b];
    for (int s = 0; s < n; s++) o[s] = dec_run(&t->dec[b], x[2 * s], x[2 * s + 1]);
  }
  t->song += n; t->phase += n;
  if (t->phase >= t->blen) t->phase = 0;
  return n;
}
void trio_render_buses(trio *t, float *al, float *ar, float *bl, float *br, int frames) {
  for (int done = 0; done < frames; ) {
    float *o[4] = { al + done, ar + done, bl + done, br + done };
    done += run(t, o, frames - done < 64 ? frames - done : 64, frames - done, 0);
  }
  t->phase = 0;                                         /* the end of what was asked for is a cut */
}
static int render(trio *t, float *left, float *right, int frames, int one) {
  float a[4][64], *o[4] = { a[0], a[1], a[2], a[3] }, mv = (float)tr_clamp(t->nat0[P_MasterVolume], 0, 100); int done = 0;
  while (done < frames) {
    int n = run(t, o, frames - done < 64 ? frames - done : 64, frames - done, 1);
    for (int s = 0; s < n; s++) { left[done + s] = mv * (a[0][s] + a[2][s]); right[done + s] = mv * (a[1][s] + a[3][s]); }
    done += n;
    if (one && t->phase == 0) return done;
  }
  t->phase = 0;
  return done;
}
void trio_render(trio *t, float *left, float *right, int frames) { render(t, left, right, frames, 0); }
int trio_render_block(trio *t, float *left, float *right, int most) { return most > 0 ? render(t, left, right, most, 1) : 0; }
