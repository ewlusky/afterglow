/* solo_int.h - what the files of SOLO share. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#ifndef SOLO_INT_H
#define SOLO_INT_H
#include "solo.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* what a control's text means */
enum { K_NUM, K_PCT, K_ST, K_DB, K_TIME, K_RATE, K_FINE, K_DETUNE, K_PAN, K_DEG, K_OCT, K_ONOFF,
       K_ENUM_FILT, K_ENUM_LFO, K_ENUM_SUB, K_ENUM_GATE, K_ENUM_GLIDE, K_ENUM_PRIO, K_ENUM_SYNC, K_ENUM_LSYNC, K_ENUM_DETUNE };
#define P(n, k, d) P_##n,
enum {
#include "solo_params.h"
  P_COUNT };
#undef P
enum { SP_Y0, SP_P01, SP_X1, SP_Y1, SP_P12, SP_X2, SP_Y2, SP_P23, SP_Y3, SP_SLEW, SP_N };     /* the order inside one touch curve */
enum { TC_STRIKE, TC_GLIDE, TC_SLIDE, TC_PRESS, TC_LIFT, TC_N };                              /* touch curves, in the table's order */

/* filter modes, in the order of the maker's list */
enum { FM_L2, FM_L4, FM_B2, FM_B4, FM_H2, FM_H4, FM_P2, FM_NP2, FM_N2P2T, FM_N2L2T, FM_N2H1L1T, FM_P2N2T, FM_H2N2T, FM_H1L1N2T,
       FM_N2P2N2T, FM_N2, FM_N4, FM_N2L2, FM_H2N2, FM_H1N2L1, FM_N2N2AT, FM_N2N2BT, FM_COUNT };
enum { LF_SIN, LF_COS, LF_TRIS, LF_TRIC, LF_ARCS, LF_ARCC, LF_SAWUP, LF_SAWDN, LF_SQR, LF_SNHW, LF_SNHP, LF_SNHB, LF_STABW, LF_STABP, LF_STABB,
       LF_RAMPW, LF_RAMPP, LF_RAMPB, LF_WHITE, LF_PINK, LF_BROWN, LF_COUNT };
enum { G_POLY, G_POLYON, G_MONO, G_RAMP, G_MODENV, G_LFO, G_SONG, G_POLYKEY, G_AMPENV };
enum { GL_LINTIME, GL_LINRATE, GL_EXP1, GL_EXP2 };
enum { PR_NEWEST, PR_OLDEST, PR_HIGHEST, PR_LOWEST, PR_HARDEST, PR_SOFTEST };

/* what can move a control */
enum { S_CONST, S_PERF1, S_PERF2, S_PERF3, S_PERFX, S_PERFY, S_MODENV, S_AMPENV, S_LFO, S_LFOSUB, S_LFOBOTH, S_LFOGATE, S_RAMP, S_RAMPTRANS,
       S_STEPSEQ, S_STRIKEC, S_PRESSC, S_SLIDEC, S_GLIDEC, S_LIFTC, S_ONVEL, S_OFFVEL, S_PLBEND, S_PLSLIDE, S_PLSLIDEABS, S_PLSLIDEABSON, S_PRESS,
       S_MNPRESS, S_MNBEND, S_MODWHEEL, S_EXPR, S_BREATH, S_PITCH, S_KEYZONE1, S_KEYZONE2, S_SCALENOTE, S_RAND1, S_RAND2, S_MRAND1, S_MRAND2,
       S_VMRAND1, S_VMRAND2, S_NOISE1, S_NOISE2, S_DRIFT, S_VOICE1, S_VOICE2, S_UNISON1, S_UNISON2, S_ALT1, S_ALT2, S_PHASE1, S_PHASE2,
       S_CURVE1, S_CURVE2, S_EUCLIDX, S_EUCLIDY, S_EUCLIDR, S_EUCLIDA, S_PLGATE, S_PLONGATE, S_PLTRIG, S_MNGATE, S_MNTRIG, S_SONGGATE, S_COUNT };
enum { F_RAW, F_UNI, F_BI, F_INV, F_TWO };   /* as it is; a two-sided source made one-sided; kept two-sided; turned over (1 - x);
                                               a one-sided source made two-sided (2x - 1) */
typedef struct { unsigned char id, form; float k; } so_src;

#define SO_SLOTS 16
#define SO_MAXMODS 512
#define SO_FX 6
#define SO_FXP 40
typedef struct { unsigned short p; unsigned char slot; double target, d; } so_mod;      /* target as the file says it, d in the moving scale */
typedef struct { char name[24]; char val[28]; } so_fxp;
typedef struct { char name[28]; int n; so_fxp p[SO_FXP]; } so_fx;
typedef struct {
  double base[P_COUNT], dom[P_COUNT];
  so_src src[SO_SLOTS], scale[SO_SLOTS], aux[SO_SLOTS];
  unsigned char mute[SO_SLOTS], moved[P_COUNT];
  so_mod mods[SO_MAXMODS]; int nmods;
  float curve[2][256], zone[4][128], step[32];
  so_fx fx[SO_FX], arp;
  int nunknown; char unknown[16][40];
} so_patch;

int so_parse(so_patch *pt, const char *xml, size_t len);
void so_patch_init(so_patch *pt);
void so_patch_tempo(so_patch *pt, double bpm);       /* dom[] and every mod's d, for this tempo */
int so_kind(int p);
double so_dom(int kind, double v, double bpm);
double so_nat(int kind, double dom);
double so_sub_ratio(int i);
#ifndef LAW_DB_FLOOR
#define LAW_DB_FLOOR -40.0      /* LAW slots: where -oo dB stands when a slot moves a dB control (moved 06, 11: about -40) */
#endif
#define SO_DB_OO (LAW_DB_FLOOR - 1e-6)   /* -oo as a slot sees it; a finite -40 dB stays -40 dB */
static inline double so_dbgain(double db) { return fabs(db - SO_DB_OO) < 1e-9 ? 0 : pow(10, db / 20); }      /* -oo itself: silence */
#endif
