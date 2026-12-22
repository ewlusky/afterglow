/* trio_int.h - what the files of TRIO share: the controls, the words a preset uses, and a preset as numbers.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#ifndef TRIO_INT_H
#define TRIO_INT_H
#include "trio.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* what a control's text means, and what the reader keeps of it:
 * K_NUM the number; K_PCT a fraction (37.5 % = 0.375); K_ST semitones (a ratio in "hm" becomes 12 log2 of it);
 * K_DB decibels (-oo dB = -HUGE_VAL); K_TIME seconds, or beats when written as a note length; K_RATE hertz, or the
 * length of one turn in beats; K_HZ hertz; K_DEG turns (90 deg = 0.25); K_PAN -1 left .. 1 right; K_ONOFF 0 or 1;
 * K_E_* the place of a word in its list. */
enum { K_NUM, K_PCT, K_ST, K_DB, K_TIME, K_RATE, K_HZ, K_DEG, K_PAN, K_ONOFF,
       K_E_GATE, K_E_ENV, K_E_SYNC, K_E_LSYNC, K_E_FTYPE, K_E_FMODE, K_E_GLIDE, K_E_LFO, K_E_SUB, K_E_MATHS, K_E_PRIO, K_E_SHAPER, K_E_ROUTE };
/* how a value was written: plainly; as a ratio ("3 hm"); as a note length ("1/8t note"); or as a place on the control's
 * whole way that lies past its end ("!!1.37": 0 is the bottom, 1 the top) */
enum { U_PLAIN, U_HM, U_NOTE, U_PAST };
typedef struct { double v; unsigned char unit; } tr_val;

#define P(id, name, kind, lo, hi) P_##id,
enum {
#include "trio_params.h"
  P_COUNT };
#undef P

/* the words, in the order of the maker's lists */
enum { G_POLY, G_POLYON, G_MONO, G_POLYKEY, G_POLYOFF, G_SONG, G_RAMP, G_LFO1, G_LFO2, G_LFO1SUB, G_LFO2SUB, G_ENV1, G_ENV2, G_COUNT };
enum { EM_NATURAL, EM_EXP, EM_CUBIC, EM_LINEAR, EM_COUNT };
enum { FT_SVF, FT_MGF, FT_MGX, FT_FAT, FT_JPT, FT_COMB, FT_COUNT };
enum { FM_L2, FM_L4, FM_B2, FM_B4, FM_H2, FM_H4, FM_P4, FM_N4, FM_PER };        /* the comb's eight: +Ve, +VeD, +VeL, +VeH, -Ve, -VeD, -VeL, -VeH */
enum { GL_LINTIME, GL_LINRATE, GL_EXP1, GL_EXP2 };
enum { PR_NEWEST, PR_OLDEST, PR_HIGHEST, PR_LOWEST, PR_HARDEST, PR_SOFTEST };
enum { LF_SIN, LF_COS, LF_TRIS, LF_TRIC, LF_ARCS, LF_ARCC, LF_SAWUP, LF_SAWDN, LF_SQR, LF_SNHW, LF_SNHP, LF_SNHB, LF_STABW, LF_STABP, LF_STABB,
       LF_RAMPW, LF_RAMPP, LF_RAMPB, LF_WHITE, LF_PINK, LF_BROWN, LF_COUNT };
enum { MA_MULTIPLY, MA_SUM, MA_AMINUSB, MA_BMINUSA, MA_MAX, MA_MIN, MA_AGTB, MA_BGTA, MA_ACUBEDB, MA_QUANTIZE, MA_SAMPLE, MA_MONOMIN, MA_MONOMAX, MA_COUNT };
enum { SH_DIODE, SH_OTA, SH_OPAMP, SH_HALFRECT, SH_DIODK, SH_RECTK, SH_FOLDTK, SH_FOLDSK, SH_SOFTK, SH_COUNT };
enum { RT_PLUS, RT_MINUS, RT_1TO2, RT_2TO1 };

/* what can move a control. Each has a way it runs by itself (0..1, or -1..1 for those marked two-sided in trio_patch.c);
 * the form says how a slot wants it. */
enum { S_CONST, S_PERF1, S_PERF2, S_PERF3, S_PERFX, S_PERFY,
       S_ENV1, S_ENV1NAT, S_ENV1EXP, S_ENV1CUB, S_ENV1LIN, S_ENV2, S_ENV2NAT, S_ENV2EXP, S_ENV2CUB, S_ENV2LIN,
       S_AMPENV, S_AMPENVNAT, S_AMPENVEXP, S_AMPENVCUB, S_AMPENVLIN,
       S_LFO1, S_LFO1SUB, S_LFO1_90, S_LFO1_120, S_LFO1_180, S_LFO1_240, S_LFO1_270, S_LFO1SUB90, S_LFO1GATE,
       S_LFO2, S_LFO2SUB, S_LFO2_90, S_LFO2_120, S_LFO2_180, S_LFO2_240, S_LFO2_270, S_LFO2SUB90, S_LFO2GATE,
       S_RAMP, S_RAMPTRANS, S_RAMP2, S_RAMP2TRANS,
       S_STRIKEC, S_GLIDEC, S_SLIDEC, S_PRESSC, S_LIFTC, S_U1C, S_U2C, S_U3C,
       S_ONVEL, S_OFFVEL, S_PRESS, S_PLBEND, S_PLSLIDE, S_PLSLIDEABS, S_PLSLIDEABSON, S_MNPRESS, S_MOD, S_MNBEND, S_BREATH, S_EXPR,
       S_KEYZONE1, S_KEYZONE2, S_PITCH, S_SCALENOTE, S_DLOWEST, S_DHIGHEST, S_DOLDEST, S_DNEWEST, S_VELOLDEST, S_VELNEWEST,
       S_ISLOWEST, S_ISHIGHEST, S_ISOLDEST, S_ISNEWEST,
       S_UNISON1, S_UNISON2, S_VOICE1, S_VOICE2, S_ALT1, S_ALT2,
       S_RAND1, S_RAND2, S_MRAND1, S_MRAND2, S_VMRAND1, S_VMRAND2, S_NOISE1, S_NOISE2, S_DRIFT,
       S_MATHS1, S_MATHS2, S_MATHS3, S_MATHS4, S_STEPSEQ, S_STEPSEQ1, S_STEPSEQ2, S_STEPSEQ3,
       S_EUCLIDX, S_EUCLIDY, S_EUCLIDR, S_EUCLIDA, S_OSC1, S_OSC2, S_OSC3, S_BEAT12, S_BEAT13, S_BEAT21, S_BEAT23, S_BEAT31, S_BEAT32,
       S_PLTRIG, S_PLGATE, S_PLONGATE, S_MNGATE, S_MNONGATE, S_MNTRIG, S_SONGGATE, S_CLOCK96, S_PHASE1, S_PHASE2, S_COUNT };
enum { F_RAW, F_UNI, F_BI, F_INV };          /* as it runs by itself; 0..1; -1..1; turned over (1 - the 0..1 form) */
typedef struct { unsigned char id, form; float k; } tr_src;     /* k: the number, when the source is one */

#define TR_SLOTS 24
#define TR_AUX 16
#define TR_MAXMODS 1024         /* depths in one preset (the most seen is 155) */
#define TR_UNKNOWN 16
typedef struct { unsigned short p; unsigned char slot; tr_val to; } tr_mod;     /* control p stands at `to` when the slot gives 1 */
typedef struct {
  tr_val base[P_COUNT];
  unsigned char got[P_COUNT];
  tr_src src[TR_SLOTS], scale[TR_SLOTS], aux[TR_AUX];
  unsigned char mute[TR_SLOTS];
  tr_mod mods[TR_MAXMODS]; int nmods;
  float zone[4][128];                           /* the keyboard's four tables, C1..C4 */
  int npairs, nunknown; char unknown[TR_UNKNOWN][48];
} tr_patch;

void tr_patch_init(tr_patch *pt);
int tr_parse(tr_patch *pt, const char *xml, size_t len);        /* 0, or -1 when the text holds no such preset */
int tr_kind(int p);
int tr_param(const char *name);                   /* a control's place by its name in the file, or -1 */
const char *tr_name(int p);
double tr_lo(int p), tr_hi(int p);
/* the scale a slot moves a control on, and back (LAW moving scale: see trio_patch.c) */
double tr_dom(int p, tr_val v, double bpm);
double tr_nat(int p, double dom);
int tr_src_two_sided(int id);
double tr_sub_ratio(int i);
#endif
