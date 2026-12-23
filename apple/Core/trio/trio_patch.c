/* trio_patch.c - a preset's text into numbers. A ".Cypher2" file is XML of one flat kind: a list of
 *   <SynthParamTuple name="Filt1Res" val="37.5 %" />
 * for each of the 297 controls (trio_params.h), "Filt1ResMod5" for the value Filt1Res reaches when slot 5 gives 1
 * (not an amount), ModSourceN / ModScaleN / ModMuteN for the 24 slots (N = slot - 1), AuxModSourceN for what feeds the
 * Maths units and the eight curves; then six effect places, the keyboard's four tables and the sequencer page.
 * The effects are read by the rack from the same text, the sequencer page by the shared layer.
 * What every text and word means: noisier-handoff engines/cypher2-spec.md ("Texts a value can be", "Slots and sources").
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "trio_int.h"

#define INF HUGE_VAL
#define P(id, name, kind, lo, hi) { name, kind, lo, hi },
static const struct { const char *name; int kind; double lo, hi; } TAB[P_COUNT] = {
#include "trio_params.h"
};
#undef P
#undef INF
int tr_kind(int p) { return TAB[p].kind; }
const char *tr_name(int p) { return TAB[p].name; }
double tr_lo(int p) { return TAB[p].lo; }
double tr_hi(int p) { return TAB[p].hi; }

/* ---- the words ---- */
static const char *const E_GATE[] = { "Poly", "PolyOn", "Mono", "PolyKey", "PolyOff", "Song", "Ramp", "Lfo1", "Lfo2", "Lfo1Sub", "Lfo2Sub", "Env1", "Env2", 0 };
static const char *const E_ENV[] = { "Natural", "Exp", "Cubic", "Linear", 0 };
static const char *const E_SYNC[] = { "Seconds", "BPM", 0 };
static const char *const E_LSYNC[] = { "Freq", "Beats", 0 };
static const char *const E_FTYPE[] = { "Svf", "Mgf", "MgX", "Fat", "Jpt", "Comb", 0 };
static const char *const E_FMODE[] = { "L2", "L4", "B2", "B4", "H2", "H4", "P4", "N4", 0 };
static const char *const E_COMB[] = { "+Ve", "+VeD", "+VeL", "+VeH", "-Ve", "-VeD", "-VeL", "-VeH", 0 };
static const char *const E_GLIDE[] = { "LinTime", "LinRate", "Exp1", "Exp2", 0 };
static const char *const E_PRIO[] = { "Newest", "Oldest", "Highest", "Lowest", "Hardest", "Softest", 0 };
static const char *const E_LFO[] = { "Sin", "Cos", "Tri-S", "Tri-C", "Arc-S", "Arc-C", "Saw-Up", "Saw-Dn", "Sqr", "SnH-White", "SnH-Pink", "SnH-Brown",
  "Stab-White", "Stab-Pink", "Stab-Brown", "Ramp-White", "Ramp-Pink", "Ramp-Brown", "White", "Pink", "Brown", 0 };
static const char *const E_SUB[] = { "1/8", "1/6", "1/5", "1/4", "1/3", "1/2", "2/3", "3/4", "1", "1 1/3", "1 1/2", "1 2/3", "2", "2 1/3", "2 1/2", "3", "4", "5", "6", "8", 0 };
static const double SUBR[] = { 1 / 8., 1 / 6., 1 / 5., 1 / 4., 1 / 3., 1 / 2., 2 / 3., 3 / 4., 1, 4 / 3., 3 / 2., 5 / 3., 2, 7 / 3., 5 / 2., 3, 4, 5, 6, 8 };
/* "A Cubed Times B" is the manual's name: no preset looked at uses that one, so its spelling in a file is a guess */
static const char *const E_MATHS[] = { "Multiply", "Sum", "A Minus B", "B Minus A", "Maximum", "Minimum", "A Greater Than B", "B Greater Than A",
  "A Cubed Times B", "Quantize A by 2p6B", "Sample A on B", "Monomin(A) x B", "Monomax(A) x B", 0 };
static const char *const E_SHAPER[] = { "Diode", "Ota", "OpAmp", "HalfRect", "DiodK", "RectK", "FoldTK", "FoldSK", "SoftK", 0 };
static const char *const E_ROUTE[] = { "1+2", "1-2", "1>2", "2>1", 0 };
double tr_sub_ratio(int i) { return SUBR[i < 0 ? 0 : i > 19 ? 19 : i]; }

static int pick(const char *const *list, const char *v, double *out) {
  for (int i = 0; list[i]; i++) if (!strcmp(list[i], v)) { *out = i; return 1; }
  return 0;
}
static int ends(const char *v, const char *tail) { size_t a = strlen(v), b = strlen(tail); return a >= b && !strcmp(v + a - b, tail); }
/* "1/8t note", "2 note", "4d note", "0 note", "oo note": a length in beats (a whole note is 4) */
static double note_len(const char *v) {
  char *e; double a, b = 1;
  if (!strncmp(v, "oo", 2)) return HUGE_VAL;
  a = strtod(v, &e);
  if (*e == '/') b = strtod(e + 1, &e);
  if (b <= 0) b = 1;
  a = a / b * 4;
  if (*e == 't') a *= 2.0 / 3; else if (*e == 'd') a *= 1.5;
  return a;
}
/* the text of a value, by the control's kind. 0 when it cannot be read */
static int value(int kind, const char *v, tr_val *out) {
  char *e; double x;
  while (*v == ' ') v++;
  out->unit = U_PLAIN;
  if (v[0] == '!' && v[1] == '!') {                     /* a place past the control's end, 0 its bottom and 1 its top */
    x = strtod(v + 2, &e); if (e == v + 2) return 0;
    out->v = x; out->unit = U_PAST; return 1;
  }
  switch (kind) {
  case K_E_GATE: return pick(E_GATE, v, &out->v);
  case K_E_ENV: return pick(E_ENV, v, &out->v);
  case K_E_SYNC: return pick(E_SYNC, v, &out->v);
  case K_E_LSYNC: return pick(E_LSYNC, v, &out->v);
  case K_E_FTYPE: return pick(E_FTYPE, v, &out->v);
  case K_E_GLIDE: return pick(E_GLIDE, v, &out->v);
  case K_E_PRIO: return pick(E_PRIO, v, &out->v);
  case K_E_LFO: return pick(E_LFO, v, &out->v);
  case K_E_SUB: return pick(E_SUB, v, &out->v);
  case K_E_MATHS: return pick(E_MATHS, v, &out->v);
  case K_E_SHAPER: return pick(E_SHAPER, v, &out->v);
  case K_E_ROUTE: return pick(E_ROUTE, v, &out->v);
  case K_E_FMODE: {                                     /* "L4:Svf", "+VeD:Comb": the kind's place times eight plus the mode's */
    const char *c = strchr(v, ':'); char m[8]; double t, k;
    if (!c || c - v >= (int)sizeof m) return 0;
    memcpy(m, v, (size_t)(c - v)); m[c - v] = 0;
    if (!pick(E_FTYPE, c + 1, &t) || !pick((int)t == FT_COMB ? E_COMB : E_FMODE, m, &k)) return 0;
    out->v = t * FM_PER + k; return 1;
  }
  case K_ONOFF:
    if (!strcmp(v, "on")) { out->v = 1; return 1; }
    if (!strcmp(v, "off")) { out->v = 0; return 1; }
    x = strtod(v, &e); if (e == v) return 0;
    out->v = x != 0; return 1;
  case K_PAN:
    if (!strcmp(v, "C")) { out->v = 0; return 1; }
    if (!strcmp(v, "L")) { out->v = -1; return 1; }
    if (!strcmp(v, "R")) { out->v = 1; return 1; }
    x = strtod(v, &e); if (e == v) return 0;
    if (*e == 'L') x = -fabs(x);
    out->v = x / 100; return 1;
  case K_DB:
    if (!strncmp(v, "-oo", 3) || !strncmp(v, "-inf", 4)) { out->v = -HUGE_VAL; return 1; }
    break;
  case K_TIME: case K_RATE:
    if (ends(v, "note")) { out->v = note_len(v); out->unit = U_NOTE; return 1; }
    break;
  case K_ST:
    if (ends(v, "hm")) {                                /* a harmonic: "3 hm" three times the pitch, "1/2 hm" half of it */
      int under = !strncmp(v, "1/", 2); x = strtod(v + (under ? 2 : 0), &e);
      if (e == v + (under ? 2 : 0) || x <= 0) return 0;
      out->v = 12 * log2(x) * (under ? -1 : 1); out->unit = U_HM; return 1;
    }
    break;
  }
  x = strtod(v, &e);
  if (e == v) return 0;
  while (*e == ' ') e++;
  switch (kind) {
  case K_PCT: x /= 100; break;
  case K_DEG: x /= 360; break;
  case K_TIME: if (!strncmp(e, "ms", 2)) x /= 1000; break;
  case K_RATE: case K_HZ: if (!strncmp(e, "kHz", 3)) x *= 1000; break;
  }
  out->v = x; return 1;
}

/* ---- the moving scale ----
 * LAW moving scale: a slot moves a control along a straight line from its setting to its depth, for most controls in
 * the unit of the text. LAW db scale (measured, `moved/07` to `12`, as Strobe2's thread found): a control in dB moves
 * in dB (Amp 0 to -12 dB within 0.1 dB a step), and -oo counts as -40 dB, where it is silent (Amp from -oo to +6 dB:
 * silent at 0, then within about 1 dB of the line from -40 but the lowest step, 3.6 dB under it). Guessed: a time, a
 * rate and a frequency move as their logarithm. LAW beat scale (measured, `moved/27`, a slot taking Osc1Beat from 0 to
 * 10 Hz by a macro in eighths: 0.14, 0.38, 0.74, 1.35, 2.25, 3.80, 6.08 Hz, each within 0.01 Hz of the curve with the
 * player's whole-% macro, where a straight line is 1.2 to 3.7 Hz over): a beat detune, hertz either side of zero, moves
 * on w = ln(1 + 4 |h|) with h's sign, so near zero almost straight and far out as its logarithm. Across zero the same
 * curve the other way is a guess (a real lead whose slot takes its beat a little under zero by a key zone stands 0.5 Hz
 * under its setting in the original, as the curve says; straight it stood 5 Hz under). A place past the end ("!!") is
 * counted on the same scale. */
#define LAW_DB_FLOOR -40.0
#define LAW_BEAT_K 4.0
static double scale_of(int p, double x) {
  switch (TAB[p].kind) {
  case K_DB: return x < LAW_DB_FLOOR ? LAW_DB_FLOOR : x;
  case K_TIME: return log(x < 1e-5 ? 1e-5 : x);
  case K_RATE: return TAB[p].lo < 0 ? (x < 0 ? -log1p(-LAW_BEAT_K * x) : log1p(LAW_BEAT_K * x)) : log(x < 1e-4 ? 1e-4 : x);
  case K_HZ: return log(x < 1 ? 1 : x);
  }
  return x;
}
double tr_dom(int p, tr_val v, double bpm) {
  double x = v.v;
  if (v.unit == U_PAST) { double a = scale_of(p, TAB[p].lo), b = scale_of(p, TAB[p].hi); return a + x * (b - a); }
  if (v.unit == U_NOTE) {
    if (TAB[p].kind == K_TIME) x = x * 60 / bpm;
    else x = x == HUGE_VAL || x <= 0 ? 0 : bpm / 60 / x;
  }
  return scale_of(p, x);
}
double tr_nat(int p, double d) {
  switch (TAB[p].kind) {
  case K_TIME: case K_HZ: return exp(d);
  case K_RATE: return TAB[p].lo < 0 ? (d < 0 ? -expm1(-d) : expm1(d)) / LAW_BEAT_K : exp(d);
  case K_DB: return d <= LAW_DB_FLOOR ? 0 : pow(10, d / 20);     /* a K_DB control comes back as its gain */
  }
  return d;
}

/* ---- sources ---- */
static const struct { const char *stem; unsigned char id, two; } SRC[] = {
  { "Perf1", S_PERF1, 0 }, { "Perf2", S_PERF2, 0 }, { "Perf3", S_PERF3, 0 }, { "PerfX", S_PERFX, 0 }, { "PerfY", S_PERFY, 0 },
  { "Env1", S_ENV1, 0 }, { "Env1Nat", S_ENV1NAT, 0 }, { "Env1Exp", S_ENV1EXP, 0 }, { "Env1Cub", S_ENV1CUB, 0 }, { "Env1Lin", S_ENV1LIN, 0 },
  { "Env2", S_ENV2, 0 }, { "Env2Nat", S_ENV2NAT, 0 }, { "Env2Exp", S_ENV2EXP, 0 }, { "Env2Cub", S_ENV2CUB, 0 }, { "Env2Lin", S_ENV2LIN, 0 },
  { "AmpEnv", S_AMPENV, 0 }, { "AmpEnvNat", S_AMPENVNAT, 0 }, { "AmpEnvExp", S_AMPENVEXP, 0 }, { "AmpEnvCub", S_AMPENVCUB, 0 }, { "AmpEnvLin", S_AMPENVLIN, 0 },
  { "Lfo1", S_LFO1, 1 }, { "Lfo1Sub", S_LFO1SUB, 1 }, { "Lfo1_Sub", S_LFO1SUB, 1 }, { "Lfo1_90", S_LFO1_90, 1 }, { "Lfo1_120", S_LFO1_120, 1 },
  { "Lfo1_180", S_LFO1_180, 1 }, { "Lfo1_240", S_LFO1_240, 1 }, { "Lfo1_270", S_LFO1_270, 1 }, { "Lfo1_Sub90", S_LFO1SUB90, 1 }, { "Lfo1Gate", S_LFO1GATE, 0 },
  { "Lfo2", S_LFO2, 1 }, { "Lfo2Sub", S_LFO2SUB, 1 }, { "Lfo2_Sub", S_LFO2SUB, 1 }, { "Lfo2_90", S_LFO2_90, 1 }, { "Lfo2_120", S_LFO2_120, 1 },
  { "Lfo2_180", S_LFO2_180, 1 }, { "Lfo2_240", S_LFO2_240, 1 }, { "Lfo2_270", S_LFO2_270, 1 }, { "Lfo2_Sub90", S_LFO2SUB90, 1 }, { "Lfo2Gate", S_LFO2GATE, 0 },
  { "Ramp", S_RAMP, 0 }, { "RampTrans", S_RAMPTRANS, 0 }, { "Ramp2", S_RAMP2, 0 }, { "Ramp2Trans", S_RAMP2TRANS, 0 },
  { "PlStrikeCurve", S_STRIKEC, 0 }, { "PlGlideCurve", S_GLIDEC, 0 }, { "PlSlideCurve", S_SLIDEC, 0 }, { "PlPressCurve", S_PRESSC, 0 },
  { "PlLiftCurve", S_LIFTC, 0 }, { "PlU1Curve", S_U1C, 0 }, { "PlU2Curve", S_U2C, 0 }, { "PlU3Curve", S_U3C, 0 },
  { "OnVel", S_ONVEL, 0 }, { "OffVel", S_OFFVEL, 0 }, { "Press", S_PRESS, 0 }, { "PlBend", S_PLBEND, 1 }, { "PlSlide", S_PLSLIDE, 1 },
  { "PlSlideAbs", S_PLSLIDEABS, 0 }, { "PlSlideAbsOn", S_PLSLIDEABSON, 0 }, { "MnPress", S_MNPRESS, 0 }, { "Mod", S_MOD, 0 }, { "MnBend", S_MNBEND, 1 },
  { "Breath", S_BREATH, 0 }, { "Expr", S_EXPR, 0 },
  { "KeyZone1", S_KEYZONE1, 0 }, { "KeyZone2", S_KEYZONE2, 0 }, { "Pitch", S_PITCH, 1 }, { "ScaleNote", S_SCALENOTE, 0 },
  { "DLowest", S_DLOWEST, 0 }, { "DHighest", S_DHIGHEST, 0 }, { "DOldest", S_DOLDEST, 0 }, { "DNewest", S_DNEWEST, 0 },
  { "VelOldest", S_VELOLDEST, 0 }, { "VelNewest", S_VELNEWEST, 0 }, { "IsLowest", S_ISLOWEST, 0 }, { "IsHighest", S_ISHIGHEST, 0 },
  { "IsOldest", S_ISOLDEST, 0 }, { "IsNewest", S_ISNEWEST, 0 },
  { "Unison1", S_UNISON1, 1 }, { "Unison2", S_UNISON2, 1 }, { "Voice1", S_VOICE1, 1 }, { "Voice2", S_VOICE2, 1 }, { "Alt1", S_ALT1, 1 }, { "Alt2", S_ALT2, 1 },
  { "Rand1", S_RAND1, 1 }, { "Rand2", S_RAND2, 1 }, { "MRand1", S_MRAND1, 1 }, { "MRand2", S_MRAND2, 1 }, { "VMRand1", S_VMRAND1, 1 }, { "VMRand2", S_VMRAND2, 1 },
  { "Noise1", S_NOISE1, 1 }, { "Noise2", S_NOISE2, 1 }, { "Drift", S_DRIFT, 1 },
  { "Maths1", S_MATHS1, 1 }, { "Maths2", S_MATHS2, 1 }, { "Maths3", S_MATHS3, 1 }, { "Maths4", S_MATHS4, 1 },
  { "StepSeq", S_STEPSEQ, 0 }, { "StepSeq1", S_STEPSEQ1, 0 }, { "StepSeq2", S_STEPSEQ2, 0 }, { "StepSeq3", S_STEPSEQ3, 0 },
  { "EuclidX", S_EUCLIDX, 1 }, { "EuclidY", S_EUCLIDY, 1 }, { "EuclidRadius", S_EUCLIDR, 0 }, { "EuclidAngle", S_EUCLIDA, 0 },
  { "Osc1", S_OSC1, 1 }, { "Osc2", S_OSC2, 1 }, { "Osc3", S_OSC3, 1 }, { "Beat12", S_BEAT12, 1 }, { "Beat13", S_BEAT13, 1 }, { "Beat21", S_BEAT21, 1 },
  { "Beat23", S_BEAT23, 1 }, { "Beat31", S_BEAT31, 1 }, { "Beat32", S_BEAT32, 1 },
  { "PlTrig", S_PLTRIG, 0 }, { "PlGate", S_PLGATE, 0 }, { "PlOnGate", S_PLONGATE, 0 }, { "MnGate", S_MNGATE, 0 }, { "MnOnGate", S_MNONGATE, 0 },
  { "MnTrig", S_MNTRIG, 0 }, { "SongGate", S_SONGGATE, 0 }, { "Clock96ppq", S_CLOCK96, 0 }, { "Phase1", S_PHASE1, 0 }, { "Phase2", S_PHASE2, 0 },
};
static unsigned char TWO[S_COUNT];
int tr_src_two_sided(int id) {
  if (!TWO[S_COUNT - 1]) { for (size_t i = 0; i < sizeof SRC / sizeof *SRC; i++) TWO[SRC[i].id] = (unsigned char)(1 + SRC[i].two); TWO[S_CONST] = 1; TWO[S_COUNT - 1] |= 4; }
  return (TWO[id] & 3) == 2;
}
/* a source's name: a number, or a stem with "+" (0..1), "±" (-1..1), "-" (turned over) or nothing behind it */
static int source(const char *v, tr_src *out) {
  char *e; char stem[32]; size_t n = strlen(v); int form = F_RAW;
  out->id = S_CONST; out->form = F_RAW; out->k = 0;
  if (!*v) return 1;
  out->k = (float)strtod(v, &e);
  if (e != v && !*e) return 1;
  out->k = 0;
  if (n >= 2 && (unsigned char)v[n - 2] == 0xC2 && (unsigned char)v[n - 1] == 0xB1) { form = F_BI; n -= 2; }
  else if ((unsigned char)v[n - 1] == 0xB1) { form = F_BI; n -= 1; }
  else if (v[n - 1] == '+') { form = F_UNI; n -= 1; }
  else if (v[n - 1] == '-') { form = F_INV; n -= 1; }
  if (n >= sizeof stem) return 0;
  memcpy(stem, v, n); stem[n] = 0;
  for (size_t i = 0; i < sizeof SRC / sizeof *SRC; i++) if (!strcmp(SRC[i].stem, stem)) {
    out->id = SRC[i].id;
    /* LAW bend plus (lab `source/PlBend plus`, `MnBend plus`, as Strobe2's thread found): a bend's "+" form is the bend
       itself, -1..1 and 0 at rest, not moved onto 0..1. LAW slide sides: so is a finger's slide's (`source/PlSlide
       plus`); its "-" and plus-minus forms follow the bend's, a guess no preset meets (870 presets write only "PlSlide+") */
    if (form == F_UNI && (out->id == S_PLBEND || out->id == S_MNBEND || out->id == S_PLSLIDE)) form = F_RAW;
    out->form = (unsigned char)form; return 1;
  }
  return 0;
}

/* ---- the text ---- */
static int param(const char *name, size_t n) {
  for (int p = 0; p < P_COUNT; p++) if (strlen(TAB[p].name) == n && !memcmp(TAB[p].name, name, n)) return p;
  return -1;
}
int tr_param(const char *name) { return param(name, strlen(name)); }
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
        else if (l > 2 && a[1] == '#') c = a[2] == 'x' ? strtol(a + 3, 0, 16) : strtol(a + 2, 0, 10);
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
static const char *find(const char *s, const char *end, const char *what) {
  size_t n = strlen(what);
  for (; s + n <= end; s++) if (*s == *what && !memcmp(s, what, n)) return s;
  return 0;
}
/* the value of attribute `key` inside one tag [tag, close) */
static int tag_attr(const char *tag, const char *close, const char *key, char *out, size_t cap) {
  size_t n = strlen(key);
  for (const char *s = tag; s + n + 2 < close; s++)
    if ((s[-1] == ' ' || s[-1] == '\t' || s[-1] == '\n' || s[-1] == '\r') && !memcmp(s, key, n) && s[n] == '=' && s[n + 1] == '"') {
      const char *a = s + n + 2, *b = memchr(a, '"', (size_t)(close - a));
      if (!b) return 0;
      attr(a, b, out, cap); return 1;
    }
  return 0;
}
static void unknown(tr_patch *pt, const char *name) {
  if (pt->nunknown < TR_UNKNOWN) {
    size_t n = strlen(name), cap = sizeof pt->unknown[0] - 1;
    if (n > cap) n = cap;
    memcpy(pt->unknown[pt->nunknown], name, n); pt->unknown[pt->nunknown][n] = 0;
  }
  pt->nunknown++;
}
static int tail_number(const char *name, const char *stem, int top) {        /* "ModSource7" with stem "ModSource" -> 7, else -1 */
  size_t n = strlen(stem); char *e; long k;
  if (strncmp(name, stem, n) || name[n] < '0' || name[n] > '9') return -1;
  k = strtol(name + n, &e, 10);
  return *e || k < 0 || k >= top ? -1 : (int)k;
}

/* a preset of our own that every file overwrites: one saw, no filter, no slot at work */
void tr_patch_init(tr_patch *pt) {
  memset(pt, 0, sizeof *pt);
  for (int p = 0; p < P_COUNT; p++) pt->base[p].v = TAB[p].lo > 0 || TAB[p].hi < 0 ? TAB[p].lo : 0;
#define SET(id, x) pt->base[P_##id].v = x
  SET(VoiceCount, 8); SET(UnisonCount, 1); SET(Tune, 440);
  SET(Osc1Key, 1); SET(Osc2Key, 1); SET(Osc3Key, 1); SET(Osc1Wave, 0.5); SET(Osc2Wave, 0.5); SET(Osc3Wave, 0.5);
  SET(Osc1Blend, 0.5); SET(Osc2Blend, 0.5); SET(Osc3Blend, 0.5); SET(Osc1Mix, 0.5); SET(Osc2Mix, 0.5); SET(Osc3Mix, 0.5);
  SET(Osc1Level, 1); SET(Osc1Pwr, 1); SET(Osc2Pwr, 1); SET(Osc3Pwr, 1); SET(Osc1Reset, 1); SET(Osc2Reset, 1); SET(Osc3Reset, 1);
  SET(Mix1Wet, 1); SET(Mix2Wet, 1); SET(AmpS, 1); SET(AmpD, 1); SET(AmpR, 0.05); SET(BendUp, 2); SET(BendDn, -2);
  SET(Filt1Key, 1); SET(Filt2Key, 1); SET(Shpr1Lp, 20000); SET(Shpr2Lp, 20000); SET(Lfo1Rate, 1); SET(Lfo2Rate, 1);
  SET(Lfo1SubRate, 8); SET(Lfo2SubRate, 8); SET(RampMultiplier, 1); SET(RampMultiplier2, 1);
  SET(FxLevel1, 1); SET(FxLevel2, 1); SET(GlobalFxPower, 1);
  for (int i = 1; i <= 4; i++) { pt->base[P_Maths1Scale1 + (i - 1) * 3].v = 1; pt->base[P_Maths1Scale2 + (i - 1) * 3].v = 1; }
#undef SET
  {                                                     /* a curve that is the straight line from 0 to 1, for all eight */
    static const char *const C[8] = { "Pitch", "Slide", "Press", "Strike", "Lift", "U1", "U2", "U3" };
    for (int c = 0; c < 8; c++) {
      char nm[32]; int p;
      static const struct { const char *tail; double v; } K[] = { { "_x_1", 1 / 3. }, { "_y_1", 1 / 3. }, { "_x_2", 2 / 3. }, { "_y_2", 2 / 3. }, { "_y_3", 1 }, { "_gain", 1 } };
      for (size_t k = 0; k < sizeof K / sizeof *K; k++) {
        strcpy(nm, "Spline"); strcat(nm, C[c]); strcat(nm, K[k].tail);
        if ((p = param(nm, strlen(nm))) >= 0) pt->base[p].v = K[k].v;
      }
    }
  }
  for (int i = 0; i < TR_SLOTS; i++) pt->scale[i].k = 1;
  {                                                     /* what stands in a preset nobody touched: the touch curves on 17..21, fed by the touches */
    static const unsigned char S[5] = { S_STRIKEC, S_GLIDEC, S_SLIDEC, S_PRESSC, S_LIFTC }, A[8] = { S_ONVEL, S_PLBEND, S_PLSLIDE, S_PRESS, S_OFFVEL, S_PERF1, S_PERF2, S_PERF3 };
    for (int i = 0; i < 5; i++) pt->src[16 + i].id = S[i];
    for (int i = 0; i < 8; i++) { pt->aux[8 + i].id = A[i]; pt->aux[8 + i].form = F_UNI; }
  }
  for (int z = 0; z < 4; z++) for (int k = 0; k < 128; k++) pt->zone[z][k] = z < 2 ? (float)k / 127 : 0;
}

int tr_parse(tr_patch *pt, const char *xml, size_t len) {
  const char *end = xml + len, *s = xml; char name[64], val[96]; int known = 0;
  tr_patch_init(pt);
  while ((s = find(s, end, "<SynthParamTuple"))) {
    const char *close = memchr(s, '>', (size_t)(end - s)); int p, k; size_t n;
    if (!close) break;
    if (!tag_attr(s + 16, close, "name", name, sizeof name) || !tag_attr(s + 16, close, "val", val, sizeof val)) { s = close; continue; }
    s = close; pt->npairs++; n = strlen(name);
    if ((p = param(name, n)) >= 0) {
      if (value(TAB[p].kind, val, &pt->base[p])) { pt->got[p] = 1; known++; } else unknown(pt, name);
      continue;
    }
    if ((k = tail_number(name, "ModSource", TR_SLOTS)) >= 0) { if (!source(val, &pt->src[k])) unknown(pt, val); continue; }
    if ((k = tail_number(name, "ModScale", TR_SLOTS)) >= 0) { if (!source(val, &pt->scale[k])) unknown(pt, val); continue; }
    if ((k = tail_number(name, "ModMute", TR_SLOTS)) >= 0) { pt->mute[k] = strtod(val, 0) != 0 || !strcmp(val, "on"); continue; }
    if ((k = tail_number(name, "AuxModSource", TR_AUX)) >= 0) { if (!source(val, &pt->aux[k])) unknown(pt, val); continue; }
    {                                                   /* "Filt1ResMod5": the last "Mod" with only digits behind it */
      size_t d = n; long slot;
      while (d > 0 && name[d - 1] >= '0' && name[d - 1] <= '9') d--;
      if (d < n && d >= 4 && !memcmp(name + d - 3, "Mod", 3) && (p = param(name, d - 3)) >= 0 && (slot = strtol(name + d, 0, 10)) >= 1 && slot <= TR_SLOTS) {
        tr_val to;
        if (!value(TAB[p].kind, val, &to)) unknown(pt, name);
        else if (pt->nmods < TR_MAXMODS) { tr_mod *m = &pt->mods[pt->nmods++]; m->p = (unsigned short)p; m->slot = (unsigned char)(slot - 1); m->to = to; }
        continue;
      }
    }
    unknown(pt, name);
  }
  if (!known) return -1;
  for (s = xml; (s = find(s, end, "<DSPParamTuple")); ) {       /* the keyboard's tables: C1_0 .. C4_127 */
    const char *close = memchr(s, '>', (size_t)(end - s)); char *e; long z, k;
    if (!close) break;
    if (tag_attr(s + 14, close, "name", name, sizeof name) && name[0] == 'C' && name[1] >= '1' && name[1] <= '4' && name[2] == '_'
        && tag_attr(s + 14, close, "value", val, sizeof val)) {
      z = name[1] - '1'; k = strtol(name + 3, &e, 10);
      if (!*e && k >= 0 && k < 128) pt->zone[z][k] = (float)strtod(val, 0);
    }
    s = close;
  }
  return 0;
}
