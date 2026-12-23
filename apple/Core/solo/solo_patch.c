/* solo_patch.c - a preset's text into numbers. The file is XML of one flat kind: a list of
 *   <SynthParamTuple name="Cutoff" val="-20.3 st" />
 * for every control, "CutoffMod5" for the value Cutoff reaches when slot 5's source is at 1 (not an amount: in every
 * preset looked at, it lies in the control's own range), ModSourceN / ModScaleN / ModMuteN for the sixteen slots,
 * AuxModSourceN for what feeds the five touch curves; then the effects, two drawn curves, four key tables and the
 * arpeggiator with its 32 steps.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "solo_int.h"
#include <stdio.h>

#define P(n, k, d) { #n, k, d },
static const struct { const char *name; int kind; double start; } TAB[P_COUNT] = {
#include "solo_params.h"
};
#undef P
int so_kind(int p) { return TAB[p].kind; }

static const char *const E_FILT[] = { "L2", "L4", "B2", "B4", "H2", "H4", "P2", "NP2", "N2P2 T", "N2L2 T", "N2H1L1 T", "P2N2 T", "H2N2 T", "H1L1N2 T",
  "N2P2N2 T", "N2", "N4", "N2L2", "H2N2", "H1N2L1", "N2N2A T", "N2N2B T", 0 };
static const char *const E_LFO[] = { "Sin", "Cos", "Tri-S", "Tri-C", "Arc-S", "Arc-C", "Saw-Up", "Saw-Dn", "Sqr", "SnH-White", "SnH-Pink", "SnH-Brown",
  "Stab-White", "Stab-Pink", "Stab-Brown", "Ramp-White", "Ramp-Pink", "Ramp-Brown", "White", "Pink", "Brown", 0 };
static const char *const E_SUB[] = { "1/8", "1/6", "1/5", "1/4", "1/3", "1/2", "2/3", "3/4", "1", "1 1/3", "1 1/2", "1 2/3", "2", "2 1/3", "2 1/2", "3", "4", "5", "6", "8", 0 };
static const double SUBR[] = { 1 / 8., 1 / 6., 1 / 5., 1 / 4., 1 / 3., 1 / 2., 2 / 3., 3 / 4., 1, 4 / 3., 3 / 2., 5 / 3., 2, 7 / 3., 5 / 2., 3, 4, 5, 6, 8 };
static const char *const E_GATE[] = { "Poly", "PolyOn", "Mono", "Ramp", "ModEnv", "Lfo", "Song", "PolyKey", "AmpEnv", 0 };
static const char *const E_GLIDE[] = { "LinTime", "LinRate", "Exp1", "Exp2", 0 };
static const char *const E_PRIO[] = { "Newest", "Oldest", "Highest", "Lowest", "Hardest", "Softest", 0 };
static const char *const E_SYNC[] = { "Seconds", "BPM", 0 };
static const char *const E_LSYNC[] = { "Freq", "Beats", 0 };
static const char *const E_DETUNE[] = { "Cents", "Freq", 0 };
/* LAW lfo: the second LFO runs at most 5 times the first ("6" and "8" both measure 5.00 x at 2 Hz; whether it is a
   ratio of 5 or a ceiling of 10 Hz is open) */
double so_sub_ratio(int i) { double r = SUBR[i < 0 ? 0 : i > 19 ? 19 : i]; return r > 5 ? 5 : r; }

static int pick(const char *const *list, const char *v, double *out) {
  for (int i = 0; list[i]; i++) if (!strcmp(list[i], v)) { *out = i; return 1; }
  return 0;
}
static int ends(const char *v, const char *tail) { size_t a = strlen(v), b = strlen(tail); return a >= b && !strcmp(v + a - b, tail); }
/* "1/8t note", "2 note", "4d note": a length in beats (a whole note = 4), told as a negative number */
static double note_len(const char *v) {
  char *e; double a = strtod(v, &e), b = 1;
  if (*e == '/') b = strtod(e + 1, &e);
  if (b <= 0) b = 1;
  a = a / b * 4;
  if (*e == 't') a *= 2.0 / 3; else if (*e == 'd') a *= 1.5;
  return a < 1e6 ? a : 0;                             /* "nan note", "1e999 note": none */
}
/* the text of a value, by the control's kind. 0 when it cannot be read */
static int value(int kind, const char *v, double *out) {
  char *e; double x;
  while (*v == ' ') v++;
  switch (kind) {
  case K_ENUM_FILT: if (pick(E_FILT, v, out)) return 1; break;
  case K_ENUM_LFO: if (pick(E_LFO, v, out)) return 1; break;
  case K_ENUM_SUB: if (pick(E_SUB, v, out)) return 1; break;
  case K_ENUM_GATE: if (pick(E_GATE, v, out)) return 1; break;
  case K_ENUM_GLIDE: if (pick(E_GLIDE, v, out)) return 1; break;
  case K_ENUM_PRIO: if (pick(E_PRIO, v, out)) return 1; break;
  case K_ENUM_SYNC: if (pick(E_SYNC, v, out)) return 1; break;
  case K_ENUM_LSYNC: if (pick(E_LSYNC, v, out)) return 1; break;
  case K_ENUM_DETUNE: if (pick(E_DETUNE, v, out)) return 1; break;
  case K_ONOFF: if (!strcmp(v, "on")) { *out = 1; return 1; } if (!strcmp(v, "off")) { *out = 0; return 1; } break;
  case K_PAN:
    if (!strcmp(v, "C")) { *out = 0; return 1; }
    if (!strcmp(v, "L")) { *out = -1; return 1; }
    if (!strcmp(v, "R")) { *out = 1; return 1; }
    x = strtod(v, &e); if (e == v) return 0;
    if (*e == 'L') x = -fabs(x);
    if (!(fabs(x) < 1e9)) return 0;
    *out = x / 100; return 1;
  case K_DB: if (!strncmp(v, "-oo", 3) || !strncmp(v, "-inf", 4)) { *out = -HUGE_VAL; return 1; } break;
  case K_TIME: case K_RATE:
    if (ends(v, "note")) { x = note_len(v); *out = kind == K_RATE && x <= 0 ? 1 : -x; if (kind == K_TIME && x <= 0) *out = 0; return 1; }
    break;
  case K_ST:
    if (ends(v, "hm")) {                              /* a harmonic: "3 hm" three times the pitch, "1/2 hm" half of it */
      int under = !strncmp(v, "1/", 2); x = strtod(v + (under ? 2 : 0), &e);
      if (x <= 0) return 0;
      *out = 12 * log2(x) * (under ? -1 : 1); return 1;
    }
    break;
  }
  x = strtod(v, &e);
  if (e == v) return 0;
  switch (kind) {
  case K_PCT: x /= 100; break;
  case K_TIME: if (ends(v, "ms")) x /= 1000; if (x < 0) x = 0; break;
  case K_RATE: if (x < 0) x = 0; break;              /* a rate below 0 Hz (a slot's target) is the bottom of the range, never a note value */
  case K_OCT: x = fabs(x); break;
  }
  if (!(fabs(x) < 1e9)) return 0;                     /* "nan", "inf", "1e999": not a setting (read as unknown) */
  *out = x; return 1;
}

/* the scale a control is moved on: a slot adds (target - base) x source there */
#define LAW_LFORATE_LO 0.0625
double so_dom(int kind, double v, double bpm) {
  switch (kind) {
  case K_DB: return v == -HUGE_VAL ? SO_DB_OO : v;      /* LAW slots: dB controls move in dB (group moved: Amp -24 to
                                                                    18, Level 0 to 12, 0 to -12, a straight line in dB); -oo is LAW_DB_FLOOR */
  case K_TIME: if (v < 0) v = -v * 60 / bpm; return log(v < 1e-5 ? 1e-5 : v);      /* LAW? times move as their logarithm */
  case K_RATE: if (v < 0) v = bpm / 60 / -v; return log(v < 1e-4 ? 1e-4 : v);
  case K_DETUNE: return cbrt(v);                         /* LAW? the stack's detune moves on its knob, the cube root of what it does */
  }
  return v;
}
double so_nat(int kind, double d) { return kind == K_TIME || kind == K_RATE ? exp(d) : kind == K_DETUNE ? d * d * d : d; }

/* ---- sources ---- */
static const struct { const char *name; unsigned char id, form; } SRC[] = {
  { "Perf1+", S_PERF1, F_RAW }, { "Perf2+", S_PERF2, F_RAW }, { "Perf3+", S_PERF3, F_RAW }, { "PerfX+", S_PERFX, F_RAW }, { "PerfY+", S_PERFY, F_RAW },
  { "ModEnv+", S_MODENV, F_RAW }, { "ModEnv-", S_MODENV, F_INV }, { "AmpEnv+", S_AMPENV, F_RAW }, { "AmpEnv-", S_AMPENV, F_INV },
  { "Lfo+", S_LFO, F_UNI }, { "Lfo\xc2\xb1", S_LFO, F_BI }, { "LfoSub", S_LFOSUB, F_BI }, { "LfoSubUni", S_LFOSUB, F_UNI }, { "Lfo+Sub", S_LFOBOTH, F_BI },
  { "LfoGate+", S_LFOGATE, F_RAW }, { "Ramp+", S_RAMP, F_RAW }, { "Ramp-", S_RAMP, F_INV }, { "RampTrans", S_RAMPTRANS, F_RAW },
  { "StepSeq+", S_STEPSEQ, F_RAW }, { "StepSeq\xc2\xb1", S_STEPSEQ, F_TWO },   /* LAW StepSeq±: the lane two-sided, 0.5 is 0 (a pan slot on it, steps all 0.5: centred) */
  { "PlStrikeCurve", S_STRIKEC, F_RAW }, { "PlPressCurve", S_PRESSC, F_RAW }, { "PlSlideCurve", S_SLIDEC, F_RAW }, { "PlGlideCurve", S_GLIDEC, F_RAW },
  { "PlLiftCurve", S_LIFTC, F_RAW }, { "OnVel+", S_ONVEL, F_RAW }, { "OffVel+", S_OFFVEL, F_RAW }, { "PlBend+", S_PLBEND, F_RAW },
  { "PlSlide+", S_PLSLIDE, F_RAW }, { "PlSlideAbs+", S_PLSLIDEABS, F_RAW }, { "PlSlideAbsOn+", S_PLSLIDEABSON, F_RAW }, { "Press+", S_PRESS, F_RAW },
  { "MnPress+", S_MNPRESS, F_RAW }, { "MnBend+", S_MNBEND, F_RAW }, { "MnBend\xc2\xb1", S_MNBEND, F_BI }, { "Mod+", S_MODWHEEL, F_RAW },
  { "Expr+", S_EXPR, F_RAW }, { "Breath+", S_BREATH, F_RAW }, { "Pitch\xc2\xb1", S_PITCH, F_BI },
  { "KeyZone1+", S_KEYZONE1, F_RAW }, { "KeyZone1\xc2\xb1", S_KEYZONE1, F_BI }, { "KeyZone2+", S_KEYZONE2, F_RAW }, { "KeyZone2\xc2\xb1", S_KEYZONE2, F_BI },
  { "ScaleNote+", S_SCALENOTE, F_RAW },
#define BOTH(n, id) { n "+", id, F_UNI }, { n "\xc2\xb1", id, F_BI },
  BOTH("Rand1", S_RAND1) BOTH("Rand2", S_RAND2) BOTH("MRand1", S_MRAND1) BOTH("MRand2", S_MRAND2) BOTH("VMRand1", S_VMRAND1) BOTH("VMRand2", S_VMRAND2)
  BOTH("Noise1", S_NOISE1) BOTH("Noise2", S_NOISE2) BOTH("Drift", S_DRIFT) BOTH("Voice1", S_VOICE1) BOTH("Voice2", S_VOICE2)
  BOTH("Unison1", S_UNISON1) BOTH("Unison2", S_UNISON2) BOTH("Alt1", S_ALT1) BOTH("Alt2", S_ALT2) BOTH("Phase1", S_PHASE1) BOTH("Phase2", S_PHASE2)
#undef BOTH
  { "Curve1+", S_CURVE1, F_RAW }, { "Curve2+", S_CURVE2, F_RAW }, { "EuclidX", S_EUCLIDX, F_RAW }, { "EuclidY", S_EUCLIDY, F_RAW },
  { "EuclidRadius", S_EUCLIDR, F_RAW }, { "EuclidAngle", S_EUCLIDA, F_RAW }, { "PlGate+", S_PLGATE, F_RAW }, { "PlOnGate+", S_PLONGATE, F_RAW },
  { "PlTrig+", S_PLTRIG, F_RAW }, { "MnGate+", S_MNGATE, F_RAW }, { "MnTrig+", S_MNTRIG, F_RAW }, { "SongGate+", S_SONGGATE, F_RAW },
};
static int source(const char *v, so_src *out) {
  char *e; double x;
  for (size_t i = 0; i < sizeof SRC / sizeof *SRC; i++) if (!strcmp(SRC[i].name, v)) { out->id = SRC[i].id; out->form = SRC[i].form; out->k = 1; return 1; }
  x = strtod(v, &e);
  if (e != v && !*e && fabs(x) < 1e9) { out->id = S_CONST; out->form = F_RAW; out->k = (float)x; return 1; }
  out->id = S_CONST; out->form = F_RAW; out->k = 0; return 0;
}

void so_patch_init(so_patch *pt) {
  static const unsigned char first[SO_SLOTS] = { S_ONVEL, S_PERF1, S_PERF2 };
  memset(pt, 0, sizeof *pt);
  for (int p = 0; p < P_COUNT; p++) pt->base[p] = TAB[p].start;
  for (int i = 0; i < SO_SLOTS; i++) {
    pt->src[i].id = first[i]; pt->src[i].k = i < 3 ? 1 : 0; pt->scale[i].id = S_CONST; pt->scale[i].k = 1; pt->aux[i].id = S_CONST; pt->aux[i].k = 1;
  }
  pt->aux[0].id = S_ONVEL; pt->aux[1].id = S_PLBEND; pt->aux[2].id = S_PLSLIDE; pt->aux[3].id = S_PRESS; pt->aux[4].id = S_OFFVEL;
  for (int i = 0; i < 256; i++) pt->curve[0][i] = pt->curve[1][i] = i / 255.f;
  for (int z = 0; z < 4; z++) for (int i = 0; i < 128; i++) pt->zone[z][i] = i / 127.f;
  so_patch_tempo(pt, 120);
}
void so_patch_tempo(so_patch *pt, double bpm) {
  for (int p = 0; p < P_COUNT; p++) pt->dom[p] = so_dom(TAB[p].kind, pt->base[p], bpm);
  for (int i = 0; i < pt->nmods; i++) {
    so_mod *m = &pt->mods[i]; double t = m->target;
    /* LAW slot range (group moved, take "Saw 100 by -100": the level falls to nothing as the macro reaches 1, along
       the fader's cube, and does not come back as an upside-down saw): a value past the control's range is reached
       at its end. Known ends: the mixer's faders and the sustains 0 and 100 % (take "AmpS 100 by -60"); Cutoff's bottom, -48 st (take "Cutoff +60 by -72":
       within 1 dB at every step with -48, 4 to 17 dB off with -36 or -60) */
    if (m->p == P_Saw || m->p == P_Pls || m->p == P_SubSin || m->p == P_SubTri || m->p == P_SubSaw || m->p == P_SubPls || m->p == P_Noise
        || m->p == P_AmpS || m->p == P_ModS)
      t = t < 0 ? 0 : t > 1 ? 1 : t;
    if (m->p == P_Cutoff && t < -48) t = -48;
    if (m->p == P_Pitch) t = t < -72 ? -72 : t > 72 ? 72 : t;      /* LAW slot range: pitch reaches +-72 st at most (takes "past the top 120", "past the bottom -120": 9 st a step of 12.5 %) */
    if (m->p == P_LfoRate && t >= 0 && t < LAW_LFORATE_LO) t = LAW_LFORATE_LO;      /* LAW slot range: the LFO's slowest is 1/16 Hz (take "LfoRate 8 Hz by -7 Hz": 8, 2.38, 0.71, 0.21, 0.06 Hz at quarters) */
    m->d = so_dom(TAB[m->p].kind, t, bpm) - pt->dom[m->p];
  }
}

static int param(const char *name, size_t n) {
  for (int p = 0; p < P_COUNT; p++) if (strlen(TAB[p].name) == n && !memcmp(TAB[p].name, name, n)) return p;
  return -1;
}
/* attribute text: the few entities a preset uses */
static void attr(const char *a, const char *end, char *out, size_t cap) {
  size_t n = 0;
  while (a < end && n + 4 < cap) {
    if (*a == '&') {
      const char *s = memchr(a, ';', (size_t)(end - a)); long c = -1;
      if (s) {
        size_t l = (size_t)(s - a);
        if (l == 4 && !memcmp(a, "&amp", 4)) c = '&'; else if (l == 3 && !memcmp(a, "&lt", 3)) c = '<'; else if (l == 3 && !memcmp(a, "&gt", 3)) c = '>';
        else if (l == 5 && !memcmp(a, "&quot", 5)) c = '"'; else if (l == 5 && !memcmp(a, "&apos", 5)) c = '\'';
        else if (a[1] == '#') c = a[2] == 'x' ? strtol(a + 3, 0, 16) : strtol(a + 2, 0, 10);
      }
      if (c >= 0) {
        if (c < 0x80) out[n++] = (char)c; else if (c < 0x800) { out[n++] = (char)(0xc0 | c >> 6); out[n++] = (char)(0x80 | (c & 63)); }
        a = s + 1; continue;
      }
    }
    out[n++] = *a++;
  }
  out[n] = 0;
}
/* the next NAME="..." after p, before lim: its bounds, or 0 */
static const char *find_attr(const char *p, const char *lim, const char *name, const char **end) {
  size_t n = strlen(name);
  for (; p + n + 2 < lim; p++) if (*p == ' ' && !memcmp(p + 1, name, n) && p[n + 1] == '=' && p[n + 2] == '"') {
    const char *a = p + n + 3, *b = memchr(a, '"', (size_t)(lim - a));
    if (!b) return 0;
    *end = b; return a;
  }
  return 0;
}
static const char *find(const char *p, const char *lim, const char *what) {
  size_t n = strlen(what);
  for (; p + n <= lim; p++) if (*p == *what && !memcmp(p, what, n)) return p;
  return 0;
}
static void unknown(so_patch *pt, const char *name) {
  if (pt->nunknown < 16) snprintf(pt->unknown[pt->nunknown], sizeof pt->unknown[0], "%.39s", name);
  pt->nunknown++;
}
static void fx_params(so_fx *f, const char *p, const char *lim) {
  const char *q, *e, *a;
  f->n = 0;
  while ((q = find(p, lim, "<EffectParamTuple")) != 0) {
    const char *close = memchr(q, '>', (size_t)(lim - q)); if (!close) break;
    if (f->n < SO_FXP && (a = find_attr(q, close, "name", &e)) != 0) {
      attr(a, e, f->p[f->n].name, sizeof f->p[0].name);
      if ((a = find_attr(q, close, "val", &e)) != 0) { attr(a, e, f->p[f->n].val, sizeof f->p[0].val); f->n++; }
    }
    p = close;
  }
}

int so_parse(so_patch *pt, const char *xml, size_t len) {
  const char *lim = xml + len, *p = xml, *q, *a, *e, *close;
  char name[64], val[64];
  int seen = 0;
  if (!find(xml, lim, "<SynthPreset")) return -1;
  so_patch_init(pt);
  /* 1: the controls, the slots and what each slot moves */
  const char *fxat = find(xml, lim, "name=\"EffectNodes\""), *synth_end = fxat ? fxat : lim;
  while ((q = find(p, synth_end, "<SynthParamTuple")) != 0) {
    close = memchr(q, '>', (size_t)(lim - q)); if (!close) break;
    p = close;
    if (!(a = find_attr(q, close, "name", &e))) continue;
    attr(a, e, name, sizeof name);
    if (!(a = find_attr(q, close, "val", &e))) continue;
    attr(a, e, val, sizeof val);
    seen++;
    size_t n = strlen(name), d = n; int slot = -1, pi;
    while (d > 0 && name[d - 1] >= '0' && name[d - 1] <= '9') d--;
    if (d < n) slot = atoi(name + d);
    if (slot >= 0 && slot < SO_SLOTS && d == 9 && !memcmp(name, "ModSource", 9)) { if (!source(val, &pt->src[slot])) unknown(pt, val); continue; }
    if (slot >= 0 && slot < SO_SLOTS && d == 8 && !memcmp(name, "ModScale", 8)) { if (!source(val, &pt->scale[slot])) unknown(pt, val); continue; }
    if (slot >= 0 && slot < SO_SLOTS && d == 7 && !memcmp(name, "ModMute", 7)) { pt->mute[slot] = atof(val) != 0; continue; }
    if (slot >= 0 && slot < SO_SLOTS && d == 12 && !memcmp(name, "AuxModSource", 12)) { if (!source(val, &pt->aux[slot])) unknown(pt, val); continue; }
    if ((pi = param(name, n)) >= 0) { if (!value(TAB[pi].kind, val, &pt->base[pi])) unknown(pt, name); continue; }
    if (slot >= 1 && slot <= SO_SLOTS && d > 3 && !memcmp(name + d - 3, "Mod", 3) && (pi = param(name, d - 3)) >= 0) {
      double t;
      if (!value(TAB[pi].kind, val, &t)) { unknown(pt, name); continue; }
      if (pt->nmods < SO_MAXMODS) { so_mod *m = &pt->mods[pt->nmods++]; m->p = (unsigned short)pi; m->slot = (unsigned char)(slot - 1); m->target = t; pt->moved[pi] = 1; }
      continue;
    }
    unknown(pt, name);
  }
  if (!seen) return -1;
  /* 2: the six effects, as text for the effects' own readers */
  p = fxat;
  for (int i = 0; p && i < SO_FX; i++) {
    q = find(p, lim, "<NodeStringState effect_name=\""); if (!q) break;
    close = memchr(q, '>', (size_t)(lim - q)); if (!close) break;
    a = find_attr(q, close, "effect_name", &e); if (a) attr(a, e, pt->fx[i].name, sizeof pt->fx[i].name);
    const char *end = find(close, lim, "</NodeStringState>"); if (!end) end = lim;
    fx_params(&pt->fx[i], close, end); p = end;
  }
  /* 3: drawn curves, key tables */
  static const char *const NODE[3] = { "TargetNodeName=\"C-CurveMap1\"", "TargetNodeName=\"C-CurveMap2\"", "TargetNodeName=\"VMidiInRoot\"" };
  for (int k = 0; k < 3; k++) {
    q = find(xml, lim, NODE[k]); if (!q) continue;
    const char *end = find(q, lim, "</DSPStringState>"); if (!end) end = lim;
    while ((q = find(q, end, "<DSPParamTuple")) != 0) {
      close = memchr(q, '>', (size_t)(end - q)); if (!close) break;
      const char *v, *ve;
      if ((a = find_attr(q, close, "name", &e)) != 0 && (v = find_attr(q, close, "value", &ve)) != 0 && a[0] == 'C' && a[2] == '_') {
        int tab = a[1] - '1', i = atoi(a + 3); float x = (float)atof(v); if (!isfinite(x)) x = 0;
        if (k < 2) { if (tab == 0 && i >= 0 && i < 256) pt->curve[k][i] = x; }
        else if (tab >= 0 && tab < 4 && i >= 0 && i < 128) pt->zone[tab][i] = x;
      }
      q = close;
    }
  }
  /* 4: the arpeggiator and its steps */
  q = find(xml, lim, "name=\"ArpNode\"");
  if (q) {
    const char *end = find(q, lim, "</NodeStringState>"); if (!end) end = lim;
    strcpy(pt->arp.name, "Arp"); fx_params(&pt->arp, q, end);
    while ((q = find(q, end, "<DSPParamTuple")) != 0) {
      close = memchr(q, '>', (size_t)(end - q)); if (!close) break;
      const char *v, *ve;
      if ((a = find_attr(q, close, "name", &e)) != 0 && (v = find_attr(q, close, "value", &ve)) != 0 && e - a > 5 && !memcmp(a, "Step_", 5)) {
        int i = atoi(a + 5); float x = (float)atof(v); if (i >= 0 && i < 32 && isfinite(x)) pt->step[i] = x;
      }
      q = close;
    }
  }
  so_patch_tempo(pt, 120);
  return 0;
}
