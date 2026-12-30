/* GlowCore – a pack's synthesis preset read as a voice of the engine's own.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * A NOISE pack's sounds without samples are presets of ROLI's Equator synthesizer (the hardware and software named
 * here are ROLI's; this project is not theirs): three oscillators with FM between them, noise, two filters, five
 * envelopes, two LFOs, and a list of connections from the five dimensions of touch, five macros, the envelopes, the
 * LFOs and the key to almost any number of the preset. The engine here is smaller (two oscillators with FM, a sub and
 * a unison pair, one filter, two envelopes, one LFO, eight routes, three macros), so a preset is not played as it is:
 * it is read for what it does, and the engine's own sound that does most of that is made.
 *
 * How: the preset is worked out as numbers at a state of touch (eval: every level, pitch, cutoff, FM depth, time),
 * by the laws measured on the original (what a level, a time, a cutoff, a curve, a connection's weight mean; how the
 * connections to one number combine). Then it is asked a question at a time: what is heard at a typical touch (the
 * oscillators' parts, the filter, the level through a whole note), and what changes when one thing moves alone (the
 * strike, the pressure, the slide each way, the lift, a macro, an envelope, an LFO, the key). Each change that matters
 * becomes the engine's own means for it: a depth of envelope 2 or of the LFO, or a route of the matrix. Eight routes
 * are kept (what the playing hand does first), and the three macros that do the most. The level's fall and release
 * are over on time, as the original's are, by the engine's curve that passes nearest (ag_sound.fall, rel).
 *
 * What is lost: a third oscillator that is neither a unison partner nor a sub, oscillators whose levels follow
 * different envelopes (one curve for all), pressure or slide on an attack or a fall, comb and notch filters, the
 * envelopes and LFO that were not chosen, key tracking of levels (taken at middle C), the bit crusher and the equaliser. No sound, no wave and no number of anybody's preset
 * is in this file: only what the numbers mean. */
#include "glow_preset.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#ifdef GLOW_PRESET_TRACE                              /* (the tools' build: what was read of a preset, said as numbers) */
FILE *glow_preset_trace;
#define SAY(...) do { if (glow_preset_trace) fprintf(glow_preset_trace, __VA_ARGS__); } while (0)
#else
#define SAY(...) do { } while (0)
#endif

/* ---- the engine's side (app/ag_sounds.h, app/ag_bank.h) ------------------------------------------------------------ */
enum { W_NONE, W_SINE, W_TRI, W_SAW, W_PULSE, W_VOWELS, W_SYNC, W_CHIP, W_GLASS, W_GROWL, W_BARS };
enum { F_OFF, F_LP, F_LP24, F_BP, F_HP, F_LAD12, F_LAD24, F_LHP12, F_LHP24 };
enum { L_SINE, L_TRI, L_SQR, L_SH, L_SAW };
enum { S_STRIKE, S_PRESS, S_SLIDE, S_LIFT, S_M1, S_M2, S_M3 };
enum { D_NONE, D_CUT, D_RES, D_PITCH, D_FINE, D_MIX, D_FM, D_POS, D_LEVEL, D_DRIVE, D_NOISE, D_SUB, D_VIB, D_TREM, D_LRATE, D_LDEPTH,
       D_ATK, D_DEC, D_REL, D_E2, D_DET, D_PAN, D_SPACE, D_GLIDE, D_SUS };

/* ---- text ---------------------------------------------------------------------------------------------------------- */
typedef struct { const char *p; size_t n; } str;
#define NPOS ((size_t)-1)
static int is_word(int c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
static double clampd(double v, double a, double b) { return !(v == v) ? a : v < a ? a : v > b ? b : v; }
/* a value 0 .. 1 as one of 29 steps, the nearest of 28, a half going to the even one (as the original rounds) */
static int beat_step(double v)
{
  double x = 28 * clampd(v, 0, 1), f = floor(x);
  int k = (int)f;
  if (x - f > 0.5 || (x - f == 0.5 && (k & 1))) k++;
  return k > 28 ? 28 : k;
}
static double clamp01(double v) { return clampd(v, 0, 1); }
static size_t find(str h, const char *nd, size_t from)
{
  size_t nn = strlen(nd);
  while (from <= h.n && h.n - from >= nn) {
    const char *q = (const char *)memchr(h.p + from, nd[0], h.n - from - nn + 1);
    if (!q) return NPOS;
    if (!memcmp(q, nd, nn)) return (size_t)(q - h.p);
    from = (size_t)(q - h.p) + 1;
  }
  return NPOS;
}
/* an attribute's value in the text of an element */
static int attr(str e, const char *name, str *out)
{
  size_t nl = strlen(name);
  for (size_t i = 0; i + nl + 2 <= e.n; i++) {
    if (e.p[i] != name[0] || memcmp(e.p + i, name, nl) || e.p[i + nl] != '=' || e.p[i + nl + 1] != '"') continue;
    if (i && is_word((unsigned char)e.p[i - 1])) continue;
    size_t v = i + nl + 2;
    const char *q = (const char *)memchr(e.p + v, '"', e.n - v);
    if (!q) return 0;
    out->p = e.p + v; out->n = (size_t)(q - (e.p + v));
    return 1;
  }
  return 0;
}
static double number(str s, double def)             /* a plain number, or def (also for none, and for one that is not) */
{
  char b[64], *end;
  while (s.n && (unsigned char)s.p[0] <= ' ') { s.p++; s.n--; }
  while (s.n && (unsigned char)s.p[s.n - 1] <= ' ') s.n--;
  if (!s.n || s.n >= sizeof b) return def;
  for (size_t i = 0; i < s.n; i++) {                  /* (digits, a sign, a point, an exponent: nothing strtod reads otherwise) */
    char c = s.p[i];
    if (!((c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.' || c == 'e' || c == 'E')) return def;
  }
  memcpy(b, s.p, s.n); b[s.n] = 0;
  double v = strtod(b, &end);
  return end == b || *end || !isfinite(v) ? def : v;
}
static double attr_num(str e, const char *name, double def) { str v; return attr(e, name, &v) ? number(v, def) : def; }
/* The next element of this name from *at on: what stands between its '<' and '>' (el) and, if it does not close
   itself, what it holds (body). *at moves past it. 0: no more. */
static int element(str t, const char *name, size_t *at, str *el, str *body)
{
  char open[40], shut[44];
  int ol = snprintf(open, sizeof open, "<%s", name);
  snprintf(shut, sizeof shut, "</%s>", name);
  for (size_t i = *at; (i = find(t, open, i)) != NPOS; i++) {
    size_t a = i + (size_t)ol;
    int c = a < t.n ? (unsigned char)t.p[a] : 0;
    if (is_word(c) || c == ':' || c == '-' || c == '.') continue;   /* (a longer name that starts the same) */
    const char *gt = (const char *)memchr(t.p + a, '>', t.n - a);
    if (!gt) return 0;
    size_t g = (size_t)(gt - t.p);
    el->p = t.p + i; el->n = g - i;
    body->p = t.p + g + 1; body->n = 0;
    *at = g + 1;
    if (g > a && t.p[g - 1] == '/') return 1;
    size_t z = find(t, shut, g + 1);
    body->n = (z == NPOS ? t.n : z) - (g + 1);
    *at = z == NPOS ? t.n : z;
    return 1;
  }
  return 0;
}

/* ---- the preset ------------------------------------------------------------------------------------------------------ */
enum { K_STRIKE, K_PRESS, K_SLIDE, K_LIFT, K_GLIDE, K_MACRO, K_ENV, K_LFO, K_KEY };
enum { T_LEVEL, T_COARSE, T_FINE, T_PW, T_OSCMIX, T_NOISE, T_NOISEMIX, T_RINGMIX, T_CUT, T_RES, T_FM, T_LFO, T_ENV, T_FX };
enum { FX_REV, FX_CHO, FX_DLYL, FX_DLYR, FX_DRIVE, FX_N };
enum { CV_STRIKE, CV_PRESS, CV_SLIDE, CV_LIFT, CV_N };
#define CONNS 384
#define KNOTS 16
typedef struct { uint8_t sk, si, dk, di; double w; } conn;
typedef struct { int n; double x[KNOTS], y[KNOTS], c[KNOTS]; } curve;
typedef struct { int n, mode; double x[KNOTS], y[KNOTS]; } track;
typedef struct {
  double on[3], lvl[3], wave[4], coarse[3], fine[3], pw[3], send[3][5];   /* (wave[3]: the ring's, see eval) */
  double fm_on, fm_cfg, fm_depth[2], ring_on, r_send[5];
  double n_on, n_lvl, n_wave, n_send[5];
  double f_on[3], f_type[3], f_cut[3], f_res[3];      /* filter 1, filter 2, and the noise's own */
  double block, in[2];                 /* 0: filter 1, then filter 2; else side by side. How much of each one's output goes on */
  double l_pol[2], l_shape[2], l_lvl[2], l_freq[2], l_fade[2], l_sync[2];
  double e_type[5], e_a[5], e_d[5], e_s[5], e_r[5], e_lvl[5], e_ds[5], e_rs[5], e_sync[5];
  double oct, mono, relative;
  double macro[5]; char mname[5][12];
  double fx[FX_N];
  int pfx_on; double pfx[17];          /* its own effects as the engine takes them (agb_pfx after its first 4 bytes) */
  curve cv[CV_N][4];
  track kt[4];
  conn c[CONNS]; int nc;
} patch;

static double param(str t, const char *id, double def)
{
  char pat[96];
  int n = snprintf(pat, sizeof pat, "<PARAM id=\"%s\"", id);
  size_t at = find(t, pat, 0);
  if (at == NPOS) return def;
  const char *gt = (const char *)memchr(t.p + at, '>', t.n - at);
  if (!gt) return def;
  str rest = { t.p + at + n, (size_t)(gt - (t.p + at)) - (size_t)n };
  return attr_num(rest, "value", def);
}
static double param2(str t, const char *a, int k, const char *b, double def)   /* "<a><k><b>": "OSC 1Level" */
{
  char id[64];
  snprintf(id, sizeof id, "%s%d%s", a, k, b);
  return param(t, id, def);
}
static int on(double v) { return v > 0.5; }

/* a connection's source ("Press 2:0", "Macro:3", "Amp Envelope:0") and what it moves ("Filter 1 Cutoff:0") */
static int source_of(str s, conn *c)
{
  static const struct { const char *name; int k, numbered; } K[] = { { "Strike", K_STRIKE, 1 }, { "Press", K_PRESS, 1 }, { "Slide", K_SLIDE, 1 },
    { "Lift", K_LIFT, 1 }, { "Glide", K_GLIDE, 1 }, { "Amp Envelope", K_ENV, 0 }, { "Envelope", K_ENV, 1 }, { "LFO", K_LFO, 1 }, { "Keytracking", K_KEY, 1 } };
  size_t colon = s.n;
  while (colon && s.p[colon - 1] != ':') colon--;
  if (!colon) return 0;
  str name = { s.p, colon - 1 };
  int after = (int)number((str){ s.p + colon, s.n - colon }, -1);
  if (name.n == 5 && !memcmp(name.p, "Macro", 5)) { if (after < 0 || after > 4) return 0; c->sk = K_MACRO; c->si = (uint8_t)after; return 1; }
  for (size_t i = 0; i < sizeof K / sizeof K[0]; i++) {
    size_t nl = strlen(K[i].name);
    if (!K[i].numbered) { if (name.n == nl && !memcmp(name.p, K[i].name, nl)) { c->sk = (uint8_t)K[i].k; c->si = 0; return 1; } continue; }
    if (name.n != nl + 2 || memcmp(name.p, K[i].name, nl) || name.p[nl] != ' ') continue;
    int d = name.p[nl + 1] - '1';
    if (K[i].k == K_ENV ? d < 1 || d > 4 : K[i].k == K_LFO ? d < 0 || d > 1 : d < 0 || d > 3) return 0;
    c->sk = (uint8_t)K[i].k; c->si = (uint8_t)d;
    return 1;
  }
  return 0;
}
static int dest_of(str s, conn *c)
{
  static const struct { const char *name; int k, base, max; } D[] = {
    { "Oscillator Level", T_LEVEL, 0, 2 }, { "Oscillator Coarse", T_COARSE, 0, 2 }, { "Oscillator Fine", T_FINE, 0, 2 },
    { "Oscillator Pulse Width", T_PW, 0, 2 }, { "Oscillator 1 Mixer Gain", T_OSCMIX, 0, 4 }, { "Oscillator 2 Mixer Gain", T_OSCMIX, 8, 4 },
    { "Oscillator 3 Mixer Gain", T_OSCMIX, 16, 4 }, { "Noise Level", T_NOISE, 0, 0 }, { "Noise Mixer Gain", T_NOISEMIX, 0, 4 },
    { "Ring Modulator Mixer Gain", T_RINGMIX, 0, 4 },
    { "Filter 1 Cutoff", T_CUT, 0, 0 }, { "Filter 2 Cutoff", T_CUT, 1, 0 }, { "Noise Filter Cutoff", T_CUT, 2, 0 },
    { "Filter 1 Resonance", T_RES, 0, 0 }, { "Filter 2 Resonance", T_RES, 1, 0 }, { "Noise Filter Resonance", T_RES, 2, 0 },
    { "FM Depth A", T_FM, 0, 0 }, { "FM Depth B", T_FM, 1, 0 }, { "LFO 1", T_LFO, 0, 1 }, { "LFO 2", T_LFO, 4, 1 },
    { "Amp Envelope", T_ENV, 0, 4 }, { "Envelope 2", T_ENV, 8, 4 }, { "Envelope 3", T_ENV, 16, 4 }, { "Envelope 4", T_ENV, 24, 4 }, { "Envelope 5", T_ENV, 32, 4 },
    { "Reverb Wet", T_FX, FX_REV, 0 }, { "Chorus Wet", T_FX, FX_CHO, 0 }, { "Delay Level Left", T_FX, FX_DLYL, 0 }, { "Delay Level Right", T_FX, FX_DLYR, 0 },
    { "Distortion Drive", T_FX, FX_DRIVE, 0 } };
  size_t colon = s.n;
  while (colon && s.p[colon - 1] != ':') colon--;
  if (!colon) return 0;
  int idx = (int)number((str){ s.p + colon, s.n - colon }, -1);
  for (size_t i = 0; i < sizeof D / sizeof D[0]; i++) {
    size_t nl = strlen(D[i].name);
    if (colon - 1 != nl || memcmp(s.p, D[i].name, nl)) continue;
    if (idx < 0 || idx > D[i].max) return 0;
    c->dk = (uint8_t)D[i].k; c->di = (uint8_t)(D[i].base + idx);
    return 1;
  }
  return 0;
}
static void knot(curve *cv, double x, double y, double c)   /* kept in the order of x */
{
  int i = cv->n;
  if (i >= KNOTS || !(x == x) || !(y == y)) return;
  while (i > 0 && cv->x[i - 1] > x) { cv->x[i] = cv->x[i - 1]; cv->y[i] = cv->y[i - 1]; cv->c[i] = cv->c[i - 1]; i--; }
  cv->x[i] = x; cv->y[i] = y; cv->c[i] = c; cv->n++;
}
static void parse(patch *P, str t)
{
  static const char *const SEND[5] = { "Filter 1", "Filter 2", "FX", "Reverb", "Dry" };
  static const char *const ENV[5] = { "Amp Envelope", "Envelope 2", "Envelope 3", "Envelope 4", "Envelope 5" };
  static const char *const CV[CV_N] = { "STRIKE", "PRESS", "RISEY", "LIFT" };
  char id[64];
  for (int o = 0; o < 3; o++) {
    P->on[o] = param2(t, "OSC ", o + 1, "Enabled", 0); P->lvl[o] = clampd(param2(t, "OSC ", o + 1, "Level", 1), 0, 1);
    P->wave[o] = param2(t, "OSC ", o + 1, "Waveform", 1); P->coarse[o] = clampd(param2(t, "OSC ", o + 1, "Coarse", 0), -1, 1);
    P->fine[o] = clampd(param2(t, "OSC ", o + 1, "Fine", 0), -1, 1); P->pw[o] = clamp01(param2(t, "OSC ", o + 1, "PulseWidth", 0.5));
    for (int k = 0; k < 5; k++) { snprintf(id, sizeof id, "OSC %d%s", o + 1, SEND[k]); P->send[o][k] = clamp01(param(t, id, 0)); }
  }
  P->fm_on = param(t, "FMEnabled", 0); P->fm_cfg = param(t, "FM Configuration", 0);
  P->fm_depth[0] = clamp01(param(t, "FM Depth A", 0)); P->fm_depth[1] = clamp01(param(t, "FM Depth B", 0));
  P->ring_on = param(t, "RingModEnabled", 0);
  P->wave[3] = (int)floor(P->wave[0] + 0.5) != 1 ? P->wave[0] : P->wave[1];   /* (what is not a sine gives the ring its edge) */
  for (int k = 0; k < 5; k++) { snprintf(id, sizeof id, "RingMod%s", SEND[k]); P->r_send[k] = clamp01(param(t, id, 0)); }
  P->n_on = param(t, "NoiseEnabled", 0); P->n_lvl = clamp01(param(t, "NoiseLevel", 0)); P->n_wave = param(t, "NoiseWaveform", 0);
  for (int k = 0; k < 5; k++) { snprintf(id, sizeof id, "Noise%s", SEND[k]); P->n_send[k] = clamp01(param(t, id, 0)); }
  for (int f = 0; f < 3; f++) {
    static const char *const FILTER[3] = { "Filter 1", "Filter 2", "Noise Filter" };
#define FP(what, def) (snprintf(id, sizeof id, "%s%s", FILTER[f], what), param(t, id, def))
    P->f_on[f] = FP("Enabled", 0); P->f_type[f] = FP("Type", 0); P->f_cut[f] = clamp01(FP("CutOff", 1)); P->f_res[f] = clamp01(FP("Resonance", 0));
#undef FP
  }
  P->block = param(t, "Filter Block Configuration", 0);
  for (int f = 0; f < 2; f++) {                       /* (to the effects, the reverb or past them: on, either way) */
    static const char *const TO[3] = { "FX", "Reverb", "Dry" };
    int said = 0;
    for (int k = 0; k < 3; k++) {
      snprintf(id, sizeof id, "Input %d to %s", f + 1, TO[k]);
      double v = param(t, id, NAN);
      if (v == v) { said = 1; if (clamp01(v) > P->in[f]) P->in[f] = clamp01(v); }
    }
    if (!said) P->in[f] = 1;
  }
  for (int l = 0; l < 2; l++) {
    P->l_pol[l] = param2(t, "LFO ", l + 1, "Polarity", 0); P->l_shape[l] = param2(t, "LFO ", l + 1, "WaveShape", 3);
    P->l_lvl[l] = clamp01(param2(t, "LFO ", l + 1, "Level", 0)); P->l_freq[l] = clamp01(param2(t, "LFO ", l + 1, "Frequency", 0.1));
    P->l_fade[l] = clamp01(param2(t, "LFO ", l + 1, "Fade", 0)); P->l_sync[l] = param2(t, "LFO ", l + 1, "BPM Sync Enabled", 0);
  }
  for (int e = 0; e < 5; e++) {
#define EP(what, def) (snprintf(id, sizeof id, "%s%s", ENV[e], what), param(t, id, def))
    P->e_type[e] = EP("RepeatType", 0); P->e_a[e] = clamp01(EP("Attack", 0)); P->e_d[e] = clamp01(EP("Decay", 0.5));
    P->e_s[e] = clamp01(EP("Sustain", 1)); P->e_r[e] = clamp01(EP("Release", 0.1)); P->e_lvl[e] = clamp01(EP("Level", 1));
    P->e_ds[e] = clampd(EP("Decay Slope", 0), -1, 1); P->e_rs[e] = clampd(EP("Release Slope", 0), -1, 1); P->e_sync[e] = EP("BPM Sync Enabled", 0);
#undef EP
  }
  P->oct = clampd(floor(param(t, "Octave Shift", 0) + 0.5), -4, 4);
  P->mono = param(t, "Voice Mode", 0);
  P->relative = param(t, "Slide Absolute To Relative Mode Enabled", 1);   /* (a preset that does not say: from where the finger came down) */
  P->fx[FX_REV] = on(param(t, "ReverbEnabled", 0)) ? clamp01(param(t, "Reverb Wet", 0)) : 0;
  P->fx[FX_CHO] = on(param(t, "ChorusEnabled", 0)) ? clamp01(param(t, "Chorus Amount", 0)) : 0;
  P->fx[FX_DLYL] = on(param(t, "DelayEnabled", 0)) ? clamp01(param(t, "LevelLeft", 0)) : 0;
  P->fx[FX_DLYR] = on(param(t, "DelayEnabled", 0)) ? clamp01(param(t, "LevelRight", 0)) : 0;
  P->fx[FX_DRIVE] = on(param(t, "DistortionEnabled", 0)) ? clamp01(param(t, "Distortion Drive", 0)) * clamp01(param(t, "Distortion Blend", 1)) : 0;
  {
    /* Its own effects. Three ways out of the voice, FX, Reverb and Dry: each hears every source (oscillators, ring,
       noise) by its level, straight (its own FX, Reverb and Dry sends) and through the filters (Filter 1 and 2 sends,
       then "Input n to ..."), times "Output gain to ..." (1 where a preset does not say). As measured on the original
       (22 Dec, made-up presets): the three ways are summed, and the chorus, the delay and the reverb that are switched
       on follow one another on that sum, whichever way the sound took (a reverb with nothing sent "to Reverb" is
       heard all the same). So the whole voice goes through its chain. */
    double w[5], snd[5][5];
    for (int o = 0; o < 3; o++) { w[o] = on(P->on[o]) ? P->lvl[o] : 0; memcpy(snd[o], P->send[o], sizeof snd[o]); }
    w[3] = on(P->ring_on) ? 1 : 0; memcpy(snd[3], P->r_send, sizeof snd[3]);
    w[4] = on(P->n_on) ? P->n_lvl : 0; memcpy(snd[4], P->n_send, sizeof snd[4]);
    double way[3] = { 0, 0, 0 };
    static const char *const OUT[3] = { "FX", "Reverb", "Dry" }, *const IN[3] = { "FX", "Reverb", "Output" };
    for (int k = 0; k < 3; k++) {
      snprintf(id, sizeof id, "Output gain to %s", OUT[k]); double og = clamp01(param(t, id, 1)), in = 0;
      for (int f = 0; f < 2; f++) { snprintf(id, sizeof id, "Input %d to %s", f + 1, IN[k]); double v = clamp01(param(t, id, 0)); if (v > in) in = v; }
      for (int o = 0; o < 5; o++) way[k] += w[o] * (clamp01(snd[o][0] + snd[o][1]) * in + snd[o][2 + k]) * og;
    }
    int ch = on(param(t, "ChorusEnabled", 0)), dl = on(param(t, "DelayEnabled", 0)), rv = on(param(t, "ReverbEnabled", 0));
    double ref = way[0] + way[1] + way[2];
    P->pfx_on = ref > 1e-6 ? (ch ? 1 : 0) | (dl ? 2 : 0) | (rv ? 4 : 0) : 0;
    if (P->pfx_on) {
      /* a synced delay's time: 29 note lengths in beats, the value's step the nearest of 28 (a half to the even one) */
      static const double BEATS[29] = { 0, 1 / 32.0, 1 / 24.0, 3 / 64.0, 1 / 16.0, 1 / 12.0, 3 / 32.0, 1 / 8.0, 1 / 6.0, 3 / 16.0,
                                        1 / 4.0, 1 / 3.0, 3 / 8.0, 1 / 2.0, 2 / 3.0, 3 / 4.0, 1, 4 / 3.0, 3 / 2.0, 2, 8 / 3.0, 3, 4,
                                        16 / 3.0, 6, 8, 32 / 3.0, 12, 16 };
      int sync = on(param(t, "DelayBPMSyncEnabled", 0)), link = on(param(t, "LRLinkEnabled", 0));
      double *q = P->pfx, tl = clamp01(param(t, "DelayLeft", 0.25)), tr = clamp01(param(t, "DelayRight", 0.25));
      double fl = clampd(param(t, "FeedbackLeft", 0), 0, 0.99), fr = clampd(param(t, "FeedbackRight", 0), 0, 0.99);
      double ll = clamp01(param(t, "LevelLeft", 0)), lr = clamp01(param(t, "LevelRight", 0));
      if (link) { tl = tr; fl = fr; ll = lr; }          /* (linked, both sides take the right's: measured for the time) */
      if (sync) P->pfx_on |= 8;
      q[0] = 1; q[1] = 1; q[2] = 0;
      q[3] = clamp01(param(t, "Chorus Amount", 0)); q[4] = clamp01(param(t, "Chorus Depth", 0.5)); q[5] = clamp01(param(t, "Chorus Speed", 0.5)); q[6] = clamp01(param(t, "Chorus Width", 1));
      q[7] = sync ? BEATS[beat_step(tl)] : 2 * tl; q[8] = sync ? BEATS[beat_step(tr)] : 2 * tr;   /* (free: 2 s at 1) */
      q[9] = fl; q[10] = fr; q[11] = ll; q[12] = lr;
      if (!dl) q[11] = q[12] = 0;
      q[13] = clamp01(param(t, "Reverb Size", 0.5)); q[14] = clamp01(param(t, "Reverb Damping", 0.5));
      double wet = clamp01(param(t, "Reverb Wet", 0));
      q[15] = 0.1 * clamp01(param(t, "Reverb Pre Delay", 0)); q[16] = wet * wet;   /* (the wet heard as its square) */
    }
  }

  str el, body; size_t at;
  for (int m = 0; m < 5; m++) {
    char name[40];
    snprintf(name, sizeof name, "Macro:%d", m); at = 0;
    if (element(t, name, &at, &el, &body)) P->macro[m] = clamp01(attr_num(el, "Value", 0));
    for (int spell = 0; spell < 2; spell++) {         /* (the files spell it "Descripton"; a later version, right) */
      str v;
      snprintf(name, sizeof name, spell ? "MacroDescription:%d" : "MacroDescripton:%d", m); at = 0;
      if (!element(t, name, &at, &el, &body) || !attr(el, "Value", &v)) continue;
      size_t k = 0;
      for (size_t i = 0; i < v.n && k < 11; i++) {
        int ch = (unsigned char)v.p[i];
        if (ch == '&') { while (i < v.n && v.p[i] != ';') i++; ch = ' '; }   /* (an entity: a space will do for a knob's name) */
        if (ch >= 'a' && ch <= 'z') ch -= 32;
        if (ch < ' ' || ch > '~') ch = ' ';
        if (ch == ' ' && (!k || P->mname[m][k - 1] == ' ')) continue;
        P->mname[m][k++] = (char)ch;
      }
      while (k && P->mname[m][k - 1] == ' ') k--;
      P->mname[m][k] = 0;
      break;
    }
  }
  for (int f = 0; f < CV_N; f++) for (int k = 0; k < 4; k++) {
    char name[16];
    snprintf(name, sizeof name, "%s%d", CV[f], k); at = 0;
    if (!element(t, name, &at, &el, &body)) continue;
    size_t pa = 0; str pe, pb;
    while (element(body, "Point", &pa, &pe, &pb)) knot(&P->cv[f][k], attr_num(pe, "X", NAN), attr_num(pe, "Y", NAN), clampd(attr_num(pe, "Coefficient", 0), -1, 1));
  }
  for (int k = 0; k < 4; k++) {
    char name[16];
    if (k) snprintf(name, sizeof name, "KEYTRACKING%d", k + 1); else snprintf(name, sizeof name, "KEYTRACKING");
    at = 0;
    if (!element(t, name, &at, &el, &body)) continue;
    P->kt[k].mode = (int)attr_num(el, "mode", 0);
    curve tmp; memset(&tmp, 0, sizeof tmp);
    size_t pa = 0; str pe, pb;
    while (element(body, "NODE", &pa, &pe, &pb)) knot(&tmp, attr_num(pe, "pitch", NAN), attr_num(pe, "amount", NAN), 0);
    P->kt[k].n = tmp.n;
    memcpy(P->kt[k].x, tmp.x, sizeof tmp.x); memcpy(P->kt[k].y, tmp.y, sizeof tmp.y);
  }
  at = 0;
  while (P->nc < CONNS && element(t, "CONNECTION", &at, &el, &body)) {
    conn c; str s, d;
    memset(&c, 0, sizeof c);
    c.w = attr_num(el, "weight", 0);
    if (c.w == 0 || !attr(el, "source", &s) || !attr(el, "dest", &d) || !source_of(s, &c) || !dest_of(d, &c)) continue;
    if (c.sk == K_GLIDE) continue;                    /* (the bend is the engine's own) */
    int twice = 0;
    for (int i = 0; i < P->nc; i++) twice |= P->c[i].sk == c.sk && P->c[i].si == c.si && P->c[i].dk == c.dk && P->c[i].di == c.di;
    if (!twice) P->c[P->nc++] = c;                    /* (the same connection a second time does nothing) */
  }
}

/* ---- the laws -------------------------------------------------------------------------------------------------------- */
/* a level (an oscillator's, an envelope's) as what is heard of it */
static double heard(double x) { return x <= 0 ? 0 : (pow(4.0, x) - 1.0) / 3.0; }
/* a touch curve: between two points a bend of its own, y = u / (u + k (1 - u)), half way up at b of the way */
static double curve_at(const curve *cv, double x)
{
  if (!cv->n) return x;
  if (x <= cv->x[0]) return cv->y[0];
  for (int i = 0; i + 1 < cv->n; i++) {
    if (x > cv->x[i + 1]) continue;
    double span = cv->x[i + 1] - cv->x[i];
    if (!(span > 1e-9)) return cv->y[i + 1];
    double u = (x - cv->x[i]) / span, c = cv->c[i];
    double b = clampd(0.5 + 0.5 * c * (1 - 0.11 * fabs(c)), 0.02, 0.98), k = 1 / b - 1;
    return cv->y[i] + (cv->y[i + 1] - cv->y[i]) * (u / (u + k * (1 - u)));
  }
  return cv->y[cv->n - 1];
}
static double track_at(const track *t, double note)
{
  double x = note / 127.0;
  if (!t->n) return 0;
  if (x <= t->x[0]) return t->y[0];
  for (int i = 0; i + 1 < t->n; i++) {
    if (x > t->x[i + 1]) continue;
    double span = t->x[i + 1] - t->x[i];
    return span > 1e-9 ? t->y[i] + (t->y[i + 1] - t->y[i]) * (x - t->x[i]) / span : t->y[i + 1];
  }
  return t->y[t->n - 1];
}
static double seconds(double v) { return 5 * v * v; }                     /* an envelope's time */
static double lfo_hz(double f, int sync)                                 /* (in time with 120 BPM when it is synced) */
{
  double hz = !sync ? 40 * f : f <= 0.7 ? pow(2.0, 10 * f - 3.585) : 10.89 * pow(2.0, 7.6 * (f - 0.7));
  return clampd(hz, 0.02, 40);
}
/* An envelope's fall and its release can be bent (their "Slope", -1 to 1). Measured on the original: where a straight
   one has q of its way left (q going from 1 to 0 over the stage's time), a bent one has (e^(kq) - 1) / (e^k - 1) with
   k = -10 times the slope: below nothing steep first and ever slower, yet over at the same moment; above nothing the
   same turned round, slow first and steep at its end. */
static double bent(double q, double s)
{
  double k = -10 * s;
  if (k > 0.01) return expm1(k * q) / expm1(k);
  if (k < -0.01) return 1 - expm1(-k * (1 - q)) / expm1(-k);
  return q;
}
/* the engine's number for that curve (ag_sound.fall2, rel2: 2^((n - 64) / 12) is e^k): as near as it goes */
static uint8_t bend_n(double s)
{
  double n = 64 + 12 * (-10 * s / log(2));
  return (uint8_t)(n < 1 ? 1 : n > 255 ? 255 : floor(n + 0.5));
}
static double slope(double s)                        /* how much sooner than a straight fall a bent one is half way */
{
  double k = -10 * s;
  if (k > 0.01) return 2 * (1 - log(1 + 0.5 * expm1(k)) / k);
  if (k < -0.01) return 2 * log(1 + 0.5 * expm1(-k)) / -k;
  return 1;
}

/* ---- the preset at a state of touch ------------------------------------------------------------------------------------ */
typedef struct {
  double s, p, y, l, m[5], e[5], lf[2], note;
  double lgo;                          /* the lift the key is let go with (l: the lift there is while it is down, none) */
  int pin;                             /* the envelopes whose value is given here (bit k), not taken at their sustain */
  int gone;                            /* the key has been let go */
  int force; double f_llev[2], f_el[5];   /* an LFO's level (bit n) and an envelope's (bit 8 + k), given */
} state;
typedef struct {
  double llev[2], lfreq[2], llev_own[2];      /* (own: the level the preset gives under this touch, when another is given) */
  double el[5], el_own[5], ea[5], ed[5], es[5], er[5];
  double lv[3], amp[4], semi[4], pw[4], route[4][2];  /* (the fourth: what the ring makes of the first two) */
  double namp, nroute[2], fmd[2], cut[3], res[3], fx[FX_N];
} out;

static double src_of(const patch *P, const state *S, const out *O, const conn *c)
{
  switch (c->sk) {
  case K_STRIKE: return curve_at(&P->cv[CV_STRIKE][c->si], S->s);
  case K_PRESS: return curve_at(&P->cv[CV_PRESS][c->si], S->p);
  case K_SLIDE: return curve_at(&P->cv[CV_SLIDE][c->si], S->y);
  case K_LIFT: return curve_at(&P->cv[CV_LIFT][c->si], S->l);
  case K_MACRO: return S->m[c->si];
  case K_ENV: return S->e[c->si] * O->el[c->si];
  case K_LFO: return S->lf[c->si] * O->llev[c->si];
  case K_KEY: return track_at(&P->kt[c->si], S->note);
  default: return 0;
  }
}
/* A number with everything that moves it: each added to it. The key moves it by its curve's kind: added as the
   others are; or scaling what the others add (alone, it adds itself: measured, as all of this); or the most or the
   least that may be added. */
static double moved(const patch *P, const state *S, const out *O, int dk, int di, double base)
{
  double sum = 0, mul = 1, lo = -1e9, hi = 1e9;
  int any = 0, scaled = 0;
  for (int i = 0; i < P->nc; i++) {
    const conn *c = &P->c[i];
    if (c->dk != dk || c->di != di) continue;
    double x = c->w * src_of(P, S, O, c);
    if (c->sk == K_KEY) {
      const track *t = &P->kt[c->si];
      if (!t->n) continue;
      if (t->mode == 1) { mul *= clampd(x, 0, 4); scaled = 1; continue; }
      if (t->mode == 2) { if (x < hi) hi = x; continue; }
      if (t->mode == 3) { if (x > lo) lo = x; continue; }
    }
    sum += x; any = 1;
  }
  if (scaled) sum = (any ? sum : 1) * mul;
  if (hi < 1e8) { if (!any && !scaled) sum = 1; if (sum > hi) sum = hi; }
  if (sum < lo) sum = lo;
  return base + sum;
}
/* A level is moved otherwise: the weights of what moves it add up to how much of it there is (an envelope alone at
   weight 1: all of it; nothing connected: all of it), an LFO multiplies, the key scales or limits. A level that no
   envelope moves is there for as long as the key is down, and gone with it. */
static double level_of(const patch *P, const state *S, const out *O, int dk, int di, double base)
{
  double sum = 0, mul = 1, lo = 0, hi = 1e9;
  int any = 0, env = 0;
  for (int i = 0; i < P->nc; i++) {
    const conn *c = &P->c[i];
    if (c->dk != dk || c->di != di) continue;
    double v = src_of(P, S, O, c);
    env |= c->sk == K_ENV;
    if (c->sk == K_LFO) { mul *= clampd(c->w > 0 ? c->w * v : 1 + c->w * v, 0, 4); continue; }
    if (c->sk == K_KEY) {
      const track *t = &P->kt[c->si];
      if (!t->n) continue;
      if (t->mode == 1) { mul *= clampd(c->w * v, 0, 4); continue; }
      if (t->mode == 2) { if (c->w * v < hi) hi = c->w * v; continue; }
      if (t->mode == 3) { if (c->w * v > lo) lo = c->w * v; continue; }
    }
    sum += c->w * v; any = 1;
  }
  double m = any ? sum : 1;
  if (S->gone && !env) return 0;
  if (m > hi) m = hi;
  if (m < lo) m = lo;
  return clamp01(base * m * mul);                    /* (never more than all of it, whatever adds up) */
}
static void eval(const patch *P, const state *S, out *O)
{
  double llev[2], el[5];
  memset(O, 0, sizeof *O);
  for (int n = 0; n < 2; n++) O->llev[n] = P->l_lvl[n];
  for (int k = 0; k < 5; k++) O->el[k] = P->e_lvl[k];
  for (int n = 0; n < 2; n++) llev[n] = clamp01(moved(P, S, O, T_LFO, n * 4 + 1, P->l_lvl[n]));
  for (int k = 0; k < 5; k++) el[k] = clamp01(moved(P, S, O, T_ENV, k * 8 + 4, P->e_lvl[k]));
  memcpy(O->llev_own, llev, sizeof llev); memcpy(O->el_own, el, sizeof el);
  for (int n = 0; n < 2; n++) if (S->force >> n & 1) llev[n] = S->f_llev[n];
  for (int k = 0; k < 5; k++) if (S->force >> (8 + k) & 1) el[k] = S->f_el[k];
  memcpy(O->llev, llev, sizeof llev); memcpy(O->el, el, sizeof el);
  for (int n = 0; n < 2; n++) O->lfreq[n] = clamp01(moved(P, S, O, T_LFO, n * 4, P->l_freq[n]));
  for (int k = 0; k < 5; k++) {
    O->ea[k] = clamp01(moved(P, S, O, T_ENV, k * 8, P->e_a[k])); O->ed[k] = clamp01(moved(P, S, O, T_ENV, k * 8 + 1, P->e_d[k]));
    O->es[k] = clamp01(moved(P, S, O, T_ENV, k * 8 + 2, P->e_s[k])); O->er[k] = clamp01(moved(P, S, O, T_ENV, k * 8 + 3, P->e_r[k]));
  }
  /* Where a sound goes. Filter 1 and filter 2 stand one after the other (as most presets have them: what is sent to
     filter 1 goes through both, and what is sent to filter 2 alone is not heard) or side by side; a filter that is
     switched off passes what comes in as it came; what leaves a filter is heard as far as its output is sent on. */
  const int serial = P->block < 0.5;
  const double path[5] = { heard(P->in[0]), serial ? 0 : heard(P->in[1]), 1, 1, 1 };
  for (int o = 0; o < 3; o++) {
    double best = 0;
    O->lv[o] = on(P->on[o]) ? level_of(P, S, O, T_LEVEL, o, P->lvl[o]) : 0;
    for (int k = 0; k < 5; k++) {
      double r = clamp01(moved(P, S, O, T_OSCMIX, o * 8 + k, P->send[o][k])) * path[k];
      if (k < 2) O->route[o][k] = r;
      if (r > best) best = r;
    }
    O->amp[o] = heard(O->lv[o]) * best;
    O->semi[o] = 12 * P->oct + floor(48 * P->coarse[o] + 0.5) + 48 * moved(P, S, O, T_COARSE, o, 0)
               + 0.99 * (P->fine[o] * P->fine[o] * P->fine[o] + moved(P, S, O, T_FINE, o, 0));
    O->pw[o] = clamp01(moved(P, S, O, T_PW, o, P->pw[o]));
  }
  /* The ring: oscillator 1 times oscillator 2. Of two sines that is a tone at the sum of their pitches and one at the
     difference, each half as strong; the engine plays one of them as an oscillator of its own: the lower, unless the
     two are so near that it is no tone (then they beat, an octave up). */
  O->pw[3] = 0.5;
  if (on(P->ring_on) && on(P->on[0]) && on(P->on[1])) {
    double best = 0, f1 = pow(2, O->semi[0] / 12), f2 = pow(2, O->semi[1] / 12), d = fabs(f1 - f2);
    for (int k = 0; k < 5; k++) {
      double r = clamp01(moved(P, S, O, T_RINGMIX, k, P->r_send[k])) * path[k];
      if (k < 2) O->route[3][k] = r;
      if (r > best) best = r;
    }
    O->semi[3] = 12 * log2(d >= 0.25 * (f1 < f2 ? f1 : f2) ? d : f1 + f2);
    O->amp[3] = 0.5 * heard(O->lv[0]) * heard(O->lv[1]) * best;
  }
  if (on(P->n_on)) {
    double best = 0;
    for (int k = 0; k < 5; k++) {
      double r = clamp01(moved(P, S, O, T_NOISEMIX, k, P->n_send[k])) * path[k];
      if (k < 2) O->nroute[k] = r;
      if (k < 2) r *= 0.5;                             /* (measured: into a filter the noise goes at half of what it is dry) */
      if (r > best) best = r;
    }
    /* beside a sine of the same level: white noise measures 1.52 times as much, pink 0.27 */
    O->namp = heard(level_of(P, S, O, T_NOISE, 0, P->n_lvl)) * best * (P->n_wave < 0.5 ? 1.52 : 0.27);
  }
  for (int i = 0; i < 2; i++) O->fmd[i] = on(P->fm_on) ? clamp01(moved(P, S, O, T_FM, i, P->fm_depth[i])) : 0;
  for (int f = 0; f < 3; f++) { O->cut[f] = clamp01(moved(P, S, O, T_CUT, f, P->f_cut[f])); O->res[f] = clamp01(moved(P, S, O, T_RES, f, P->f_res[f])); }
  for (int i = 0; i < FX_N; i++) O->fx[i] = clamp01(P->fx[i] > 0 || i == FX_DRIVE ? moved(P, S, O, T_FX, i, P->fx[i]) : P->fx[i]);
}

/* ---- what the engine's sound would be at a state ----------------------------------------------------------------------- */
/* the original's 49 waves as the nearest of the engine's own: the wave, its place in a wavetable (a pulse's narrowing),
   and how many semitones higher it sounds than its number says (a wave that is all upper harmonics) */
typedef struct { uint8_t w; float pos; int8_t up; } wave_t;
static const wave_t WAVES[49] = {
  { W_PULSE, 0, 0 }, { W_SINE, 0, 0 }, { W_PULSE, 0, 0 }, { W_TRI, 0, 0 }, { W_SAW, 0, 0 }, { W_SINE, 0, 0 }, { W_GLASS, 0.857f, 0 },
  { W_SAW, 0, 0 }, { W_SAW, 0, 0 }, { W_GLASS, 0.429f, 0 }, { W_GLASS, 0.714f, 0 }, { W_GLASS, 0.429f, 0 }, { W_VOWELS, 0, 0 },
  { W_SINE, 0, 12 }, { W_PULSE, 1, 12 }, { W_SYNC, 0, 0 }, { W_PULSE, 0.5f, 0 }, { W_VOWELS, 0.143f, 0 }, { W_VOWELS, 0, 0 },
  { W_VOWELS, 0.429f, 0 }, { W_VOWELS, 0.429f, 0 }, { W_SINE, 0, 12 }, { W_PULSE, 0, 0 }, { W_BARS, 0.214f, 0 }, { W_BARS, 0.143f, 0 },
  { W_BARS, 0.143f, 0 }, { W_TRI, 0, 0 }, { W_SINE, 0, 0 }, { W_SINE, 0, 0 }, { W_SINE, 0, 0 }, { W_SINE, 0, 0 }, { W_SINE, 0, 12 },
  { W_SINE, 0, 19 }, { W_SINE, 0, 24 }, { W_SINE, 0, 24 }, { W_SINE, 0, 28 }, { W_SINE, 0, 31 }, { W_SINE, 0, 34 }, { W_SINE, 0, 43 },
  { W_SINE, 0, 48 }, { W_VOWELS, 0.286f, 0 }, { W_VOWELS, 0.071f, 0 }, { W_VOWELS, 0.286f, 0 }, { W_GLASS, 0.357f, 0 }, { W_GLASS, 0.357f, 0 },
  { W_VOWELS, 0, 0 }, { W_SINE, 0, 19 }, { W_GLASS, 0.071f, 0 }, { W_PULSE, 0, 0 } };
static const wave_t *wave_of(double w) { int i = (int)floor(w + 0.5); return &WAVES[i < 0 || i > 48 ? 1 : i]; }
static double place_of(const patch *P, int o, double pw)   /* an oscillator's place: its wave's, or its pulse's width */
{
  if ((int)floor(P->wave[o] + 0.5) == 0) return clamp01((0.5 - (pw < 1 - pw ? pw : 1 - pw)) / 0.46);
  return wave_of(P->wave[o])->pos;
}
/* the original's thirteen filters as the engine's kinds (a notch and a comb take nothing away that it could) */
static const uint8_t KIND[13] = { F_LP, F_LP24, F_BP, F_OFF, F_HP, F_HP, F_OFF, F_LP, F_BP, F_HP, F_LP24, F_BP, F_HP };
static int kind_of(const patch *P, int f)
{
  int ty = (int)floor(P->f_type[f] + 0.5);
  return !on(P->f_on[f]) || ty < 0 || ty > 12 ? F_OFF : KIND[ty];
}
/* What the engine plays for it. The original's first two low-pass and first two high-pass filters are one four-pole
   ladder heard at four places (its resonance its own 0 .. 1); the rest are its state-variable filter. */
static const uint8_t LADDER[13] = { F_LAD12, F_LAD24, 0, 0, F_LHP12, F_LHP24, 0, 0, 0, 0, 0, 0, 0 };
static int plays_as(const patch *P, int f)
{
  int k = kind_of(P, f), ty = (int)floor(P->f_type[f] + 0.5);
  return k != F_OFF && LADDER[ty] ? LADDER[ty] : k;
}
static double note_of(double cut) { return 15.49 + 114.61 * cut; }
/* how many octaves a filter takes away from a sound whose lowest part is at the note `low` */
static double takes(int kind, double note, double low)
{
  if (kind == F_LP || kind == F_LP24) return note < 126 ? (126 - note) / 12 : 0;
  if (kind == F_HP) return note > low ? 0.5 + (note - low) / 12 : 0;
  return kind == F_BP ? 3 : 0;
}
/* How much of the noise its own filter leaves, beside what the sound's filter (open up to the note `top`) lets
   through anyway: white noise has as much in every hertz, pink in every octave. */
static double noise_left(const patch *P, const out *O, double top)
{
  int kind = kind_of(P, 2);
  double fc = 20 * pow(750.0, O->cut[2]), hi = clampd(440 * pow(2, (top - 69) / 12), 40, 16000), a = 20, b = hi;
  if (kind == F_LP || kind == F_LP24) b = fc < hi ? fc : hi;
  else if (kind == F_HP) a = fc > a ? fc : a;
  else if (kind == F_BP) { a = fc / 1.5 > a ? fc / 1.5 : a; b = fc * 1.5 < hi ? fc * 1.5 : hi; }
  else return 1;
  if (b <= a) return 0.03;
  return sqrt(clampd(P->n_wave < 0.5 ? (b - a) / (hi - 20) : log(b / a) / log(hi / 20), 0.001, 1));
}
/* ---- the envelopes in time ---------------------------------------------------------------------------------------------- */
/* An envelope goes straight up to its top, down to where it stays, and from wherever it is down to nothing when the
   key is let go, each in its own time: straight down, or by the curve its slope bends it to (a level that follows it
   is heard through the level's law). */
/* Of its four kinds, one plays its course once whatever the key does (up, down to where the others stay, down to
   nothing), one goes round (up, down to nothing, up again) while the key is down, and one differs from the plain one
   by a blip as the key is let go. */
static int kind_env(const patch *P, int k) { return (int)floor(P->e_type[k] + 0.5); }
static double stay_of(const patch *P, const out *O, int k) { int ty = kind_env(P, k); return ty == 1 ? 0 : ty == 2 ? 0.55 : O->es[k]; }
/* the whole time of its fall and of its release, and the time a straight one would take that is half way when it is */
/* An envelope in time with the tempo runs its attack and its fall on note lengths, in 28 steps (at 120 BPM, as a synced
   LFO here: a beat is half a second). Its release keeps its own time. Measured: at 0.3 both are over at a sixth of a
   beat (more2_envsync: 80 and 88 ms; the table 83). */
static double in_time(double v)
{
  static const double BEATS[29] = { 0, 1 / 32.0, 1 / 24.0, 3 / 64.0, 1 / 16.0, 1 / 12.0, 3 / 32.0, 1 / 8.0, 1 / 6.0, 3 / 16.0, 1 / 4.0, 1 / 3.0, 3 / 8.0,
                                    1 / 2.0, 2 / 3.0, 3 / 4.0, 1, 4 / 3.0, 3 / 2.0, 2, 8 / 3.0, 3, 4, 16 / 3.0, 6, 8, 32 / 3.0, 12, 16 };
  int i = (int)floor(clamp01(v) * 28 + 0.5);
  return 0.5 * BEATS[i];
}
static double rise_all(const patch *P, const out *O, int k) { return on(P->e_sync[k]) ? in_time(O->ea[k]) : seconds(O->ea[k]); }
static double fall_all(const patch *P, const out *O, int k) { return on(P->e_sync[k]) ? in_time(O->ed[k]) : seconds(O->ed[k]); }
static double gone_all(const out *O, int k) { return seconds(O->er[k]); }
static double fall_of(const patch *P, const out *O, int k) { return fall_all(P, O, k) * slope(P->e_ds[k]); }
static double gone_of(const patch *P, const out *O, int k) { return gone_all(O, k) * slope(P->e_rs[k]); }
static double env_at(const patch *P, const out *O, int k, double t)   /* t seconds into a held note */
{
  double a = rise_all(P, O, k), d = fall_all(P, O, k), s = O->es[k];
  int ty = kind_env(P, k);
  if (ty == 2) {
    if (!(a + d > 1e-4)) return 0.55;
    t = fmod(t, a + d);
    return t < a ? t / a : bent(1 - (t - a) / d, P->e_ds[k]);
  }
  if (t < a) return t / a;
  if (t - a < d) return s + (1 - s) * bent(1 - (t - a) / d, P->e_ds[k]);
  if (ty == 1) { double r = gone_all(O, k); t -= a + d; return t < r ? s * bent(1 - t / r, P->e_rs[k]) : 0; }
  return s;
}
/* where it is u seconds after the key was let go at t (t < 0: after it had long been down) */
static double env_gone(const patch *P, const out *O, int k, double t, double u)
{
  double r = gone_all(O, k), from = t < 0 ? stay_of(P, O, k) : env_at(P, O, k, t);
  if (kind_env(P, k) == 1) return t < 0 ? 0 : env_at(P, O, k, t + u);
  return u <= 0 ? from : u < r ? from * bent(1 - u / r, P->e_rs[k]) : 0;
}
/* where it is in the body of a note: a third of a second after its top (what is over by then still counts a little) */
static double body_of(const patch *P, const out *O, int k)
{
  double s = stay_of(P, O, k), lo = s + (1 - s) * 0.25, v = kind_env(P, k) == 2 ? s : env_at(P, O, k, rise_all(P, O, k) + 0.3);
  return v > lo ? v : lo;
}

static const int8_t FM_PAIR[4][2][2] = { { { 0, 1 }, { 1, 2 } }, { { 1, 0 }, { 0, 2 } }, { { 0, 2 }, { 1, 2 } }, { { 0, 1 }, { 0, 2 } } };   /* who moves whom */

typedef struct {
  int A, B, C;                         /* the oscillators that become the engine's A and B, and a third (-1: none) */
  int U;                               /* A's partner in a unison pair, when the third is the engine's B (-1: none) */
  int fm;                              /* the FM depth B moves A by (0, 1), or -1 */
  int filt, lfo, env2;                 /* which filter, LFO and envelope are the engine's (-1: none) */
  int place;                           /* the oscillator whose place is the sound's */
  int lev;                             /* the envelope that most of the sound's level follows (-1: none does) */
  int tap;                             /* the sound dies away under a held key (its release is a short note's); -1: not known yet */
  int fall, gone;                      /* the curve of the level's fall and of its release, as the engine has it (ag_sound.fall, rel:
                                          64 a straight line, 88 as a level is heard, 0 the engine's own); -1: not known yet */
  double cap;                          /* the note a second low-pass in the sound's way never lets the filter open past */
} roles;
typedef struct {
  double cut, res, fm, fmtop, pitch, det, mix, pos, amp, noise, lrate, llev, atk, dec, rel, el2, space, drive, sus;
  double sus2, reach2;                 /* the chosen envelope under this touch: where it stays, and how far it opens the filter */
} vec;

/* ---- the level in time ---------------------------------------------------------------------------------------------- */
/* The engine has one envelope for the level. A preset has up to five, any of them on any oscillator's level or on
   what is sent on from it, added or one upon the other: so the level is followed through a note (what is heard of
   the oscillators that are the engine's, with every envelope where it is at that moment), and the engine's attack,
   fall, stay and release are the ones whose curve passes where that one does: half way up and nearly up, half way
   down and most of the way down. The engine's rise is a straight line; its falls come ever nearer and are never
   there, or (what these voices are given) are over on time, by a curve. */
static double level_at(const patch *P, const roles *R, state *S, const double e[5])
{
  out U;
  for (int k = 0; k < 5; k++) S->e[k] = e[k];
  eval(P, S, &U);
  return (R->A >= 0 ? U.amp[R->A] : 0) + (R->B >= 0 ? U.amp[R->B] : 0) + (R->U >= 0 ? U.amp[R->U] : 0) + (R->A < 0 ? U.namp : 0);
}
/* the level at a moment: t seconds into a held note, or (gone) t seconds after the key was let go at `at` */
typedef struct { const patch *P; const roles *R; const out *O; state S; double at; int gone; } follow;
static double follow_at(follow *f, double t)
{
  double e[5];
  for (int k = 0; k < 5; k++) e[k] = f->gone ? env_gone(f->P, f->O, k, f->at, t) : env_at(f->P, f->O, k, t);
  f->S.gone = f->gone && t > 0;
  return level_at(f->P, f->R, &f->S, e);
}
/* the first moment from index `from` on at which the level passes `at` (down: from above); between two points of
   the curve it is looked for more closely. -1: never */
static double passes(follow *f, const double *t, const double *L, int from, int n, double at, int down)
{
  for (int i = from; i < n; i++) {
    if (down ? L[i] > at : L[i] < at) continue;
    if (i == from) return t[i];
    double a = t[i - 1], b = t[i];
    for (int q = 0; q < 6; q++) { double m = 0.5 * (a + b), v = follow_at(f, m); if (down ? v > at : v < at) a = m; else b = m; }
    return 0.5 * (a + b);
  }
  return -1;
}
#define HOLD_N 40
#define FALL_N 17
typedef struct { double top, sus, atk, dec, rel; int tap, fall, gone; } shape;
/* A fall that is over on time, as the engine has it (ag_sound.fall): q going from 1 to 0 in a straight line, the
   level by (b^q - 1) / (b - 1) with b = 2^lb, and for an lb below nothing the same turned round. How far along its
   time such a fall has come down to `at` of its height: */
static double fall_when(double lb, double at)
{
  if (lb > 0.01) return 1 - log2(1 + at * (pow(2, lb) - 1)) / lb;
  if (lb < -0.01) return log2(1 + (1 - at) * (pow(2, -lb) - 1)) / -lb;
  return 1 - at;
}
/* the curve of a fall that is half way down after th and most of the way (86 hundredths) after tq, as the engine's
   number for it, and the whole of its time; the curve given (n > 0), only the time */
static int fall_fit(double th, double tq, int n, double *whole)
{
  double lb;
  if (n <= 0) {
    double lo = -5.25, hi = 15.9, want = tq / th;
    for (int i = 0; i < 26; i++) { double m = 0.5 * (lo + hi); if (fall_when(m, 0.14) / fall_when(m, 0.5) < want) lo = m; else hi = m; }
    n = 64 + (int)floor(12 * 0.5 * (lo + hi) + 0.5);
    if (n < 1) n = 1;
    if (n > 255) n = 255;
  }
  lb = (n - 64) / 12.0;
  *whole = tq > 0 ? 0.5 * (th / fall_when(lb, 0.5) + tq / fall_when(lb, 0.14)) : th / fall_when(lb, 0.5);
  return n;
}
static void shape_of(const patch *P, const roles *R, const state *S0, const out *O, shape *h)
{
  out G = *O;                                        /* (as O, but let go of with this touch's lift) */
  if (S0->lgo != S0->l) { state X = *S0; out Q; X.l = S0->lgo; eval(P, &X, &Q); memcpy(G.er, Q.er, sizeof G.er); }
  O = &G;
  follow f = { P, R, O, *S0, -1, 0 };
  double e[5], t[HOLD_N], L[HOLD_N], held, top = 0;
  int lev = R->lev >= 0 ? R->lev : 0, n = 0;
  f.S.force &= 3;                                    /* (every envelope with the level it has under this touch, not with all it could have) */
  /* the moments looked at: from a thousandth of a second to twelve, and where each envelope turns */
  for (int i = 0; i < 22; i++) t[n++] = i ? 0.001 * pow(1.6, i - 1) : 0;
  for (int k = 0; k < 5; k++)
    for (int c = 0; c < 3; c++) {                    /* (its top, half way down, and down) */
      double at = rise_all(P, O, k) + (c == 1 ? 0.5 * fall_of(P, O, k) : c ? fall_all(P, O, k) : 0);
      int i = n;
      if (!(at > 0.0005 && at < 12)) continue;
      while (i > 0 && t[i - 1] > at) { t[i] = t[i - 1]; i--; }
      t[i] = at; n++;
    }
  for (int i = 0; i < n; i++) { L[i] = follow_at(&f, t[i]); if (L[i] > top) top = L[i]; }
  for (int k = 0; k < 5; k++) e[k] = stay_of(P, O, k);
  held = level_at(P, R, &f.S, e);
  if (held > top) top = held;
  h->top = top;
  h->sus = top > 1e-9 ? clamp01(held / top) : 0;
  h->tap = R->tap >= 0 ? R->tap : held < 0.05 * top;
  /* The original's falls are over on time: an envelope goes down in a straight line or by the curve its slope
     bends it to, and what is heard of it is bent once more, as a level is. The engine can fall so (a line, or bent
     as much as is wanted, either way), or as its own sounds do (a curve that comes ever nearer and is never there).
     Which, and how bent, is said once for a sound, at its typical touch: by where the level is half way down and
     where most of the way. */
  h->fall = R->fall >= 0 ? R->fall : 0; h->gone = R->gone >= 0 ? R->gone : 0;
  h->atk = 1.19 * rise_all(P, O, lev);
  h->dec = h->fall ? fall_all(P, O, lev) : 1.086 * fall_of(P, O, lev);
  h->rel = R->lev < 0 ? 0 : h->gone ? gone_all(O, lev) : 1.086 * gone_of(P, O, lev);
  if (!(top > 1e-9)) return;
  int ip = 0;
  while (ip < n - 1 && L[ip] < 0.985 * top) ip++;
  {
    double t50 = passes(&f, t, L, 0, ip + 1, 0.5 * top, 0), t90 = passes(&f, t, L, 0, ip + 1, 0.9 * top, 0);
    if (t50 >= 0 && t90 >= 0) h->atk = 0.5 * (2 * t50 + t90 / 0.9);
  }
  if (h->sus < 0.97 && L[ip] >= 0.985 * top) {
    double th = passes(&f, t, L, ip, n, held + 0.5 * (top - held), 1), tq = passes(&f, t, L, ip, n, held + 0.14 * (top - held), 1);
    if ((R->fall < 0 && th > t[ip] && tq > th) || R->fall > 0) {
      if (th < 0) th = 14;
      h->fall = fall_fit(th - t[ip], tq < 0 ? -1 : tq - t[ip], R->fall, &h->dec);
    } else {
      if (th < 0) th = 14;
      if (tq < 0) tq = th > 5 ? 2.8 * th : 14;
      h->dec = 0.5 * ((th - t[ip]) / 0.693 + (tq - t[ip]) / 1.966) / 0.4;
    }
  }
  /* let go: of a sound that stays, from where it stays; of one that dies away, as a short note is (or at its top,
     if nothing is left of it by then). Which of the two a sound is, is said once for it (at its typical touch): a
     touch that holds it up does not make its release another. */
  double L0 = held, u[FALL_N], F[FALL_N];
  f.gone = 1;
  if (h->tap) {
    f.at = 0.15; L0 = follow_at(&f, 0);
    if (L0 < 0.05 * top) { f.at = t[ip]; L0 = L[ip]; }
  }
  if (!(L0 > 1e-9)) return;
  for (int j = 0; j < FALL_N; j++) { u[j] = j ? 0.004 * pow(1.6, j - 1) : 0; F[j] = j ? follow_at(&f, u[j]) : L0; }   /* (to 4.6 s) */
  {
    double uh = passes(&f, u, F, 0, FALL_N, 0.5 * L0, 1), uq = passes(&f, u, F, 0, FALL_N, 0.14 * L0, 1);
    if ((R->gone < 0 && uh > 0 && uq > uh) || R->gone > 0) {
      if (uh < 0) uh = 6;
      h->gone = fall_fit(uh, uq, R->gone, &h->rel);
    } else {
      if (uh < 0) uh = 6;
      if (uq < 0) uq = uh > 2 ? 2.8 * uh : 6;
      h->rel = 0.5 * (uh / 0.693 + uq / 1.966) / 0.4;
    }
  }
}

/* A filter's resonance r as the engine takes it. The ladder takes r itself. The original's state-variable filters have
   Q = q0 2^(2.125 (r - 0.1)) (q0 0.5 low-pass, 0.515 band-pass, 0.524 high-pass, 0.53 its other band-pass), its 24 dB
   ones two in a row at Q = 0.726 2^(0.9 (r - 0.1)) each (noisier-handoff research/roli/notes/solstice-vs-our-equator-
   laws.md, scored against our recordings); the engine's state-variable filter has Q = 0.5 2^(4.3 res). */
static double res_for(const patch *P, int f, double r)
{
  int ty = (int)floor(P->f_type[f] + 0.5);
  if (plays_as(P, f) >= F_LAD12) return clamp01(r);
  double q = ty >= 10 ? 0.726 * pow(2, 0.9 * (r - 0.1)) : (ty == 8 || ty == 11 ? 0.515 : ty == 9 || ty == 12 ? 0.524 : ty == 2 ? 0.53 : 0.5) * pow(2, 2.125 * (r - 0.1));
  return clampd(log2(q / 0.5) / 4.3, 0, 1);
}
static void vec_of(const patch *P, const roles *R, const state *S0, vec *v)
{
  state S = *S0; out O, L;
  memset(v, 0, sizeof *v);
  eval(P, &S, &O);                                   /* (first for the sustains under this touch) */
  /* an envelope that is not given stands where it stays; the level's own half way there from its top */
  for (int k = 0; k < 5; k++) if (!(S.pin >> k & 1)) S.e[k] = k != R->lev ? stay_of(P, &O, k) : 0.5 + 0.5 * stay_of(P, &O, k);
  eval(P, &S, &O);
  v->cut = R->filt >= 0 ? 15.49 + 114.61 * O.cut[R->filt] : 132;
  v->res = R->filt < 0 ? 0 : res_for(P, R->filt, O.res[R->filt]);
  /* FM bends the phase by 50 radians at a depth and a modulator's level of 1; the engine's index is in quarter turns */
  if (R->fm >= 0 && R->B >= 0) v->fm = 50 * O.fmd[R->fm] * heard(O.lv[R->B]) / 1.5708;
  if (R->A >= 0) v->pitch = O.semi[R->A];
  if (R->A >= 0 && R->B >= 0) v->det = (O.semi[R->B] - O.semi[R->A]) * 100;
  if (R->place >= 0) v->pos = place_of(P, R->place, O.pw[R->place]);
  if (R->lfo >= 0) { v->lrate = lfo_hz(O.lfreq[R->lfo], on(P->l_sync[R->lfo])); v->llev = O.llev_own[R->lfo]; }
  if (R->env2 >= 0) {
    v->el2 = O.el_own[R->env2]; v->sus2 = stay_of(P, &O, R->env2);
    if (R->filt >= 0) {                               /* (with the level the preset gives it under this touch) */
      state Q = S; out U;
      Q.force &= ~(1 << (8 + R->env2)); Q.pin |= 1 << R->env2;
      Q.e[R->env2] = 1; eval(P, &Q, &U); v->reach2 = 114.61 * U.cut[R->filt];
      Q.e[R->env2] = 0; eval(P, &Q, &U); v->reach2 -= 114.61 * U.cut[R->filt];
    }
  }
  v->space = 0.9 * O.fx[FX_REV] + 0.35 * (O.fx[FX_DLYL] + O.fx[FX_DLYR]);
  v->drive = clampd(0.8 * O.fx[FX_DRIVE], 0, 1);
  /* the level through a note: how loud at its top, the engine's envelope for it */
  {
    shape h; shape_of(P, R, &S, &O, &h);
    v->amp = h.top; v->sus = h.sus; v->atk = h.atk; v->dec = h.dec; v->rel = h.rel;
  }
  /* (FM is the depth times the mover's level, and an envelope is in that level: what a touch adds to it is told at
     the top of every envelope, since the engine can only add) */
  for (int k = 0; k < 5; k++) S.e[k] = 1;
  eval(P, &S, &L);
  if (R->fm >= 0 && R->B >= 0) v->fmtop = 50 * L.fmd[R->fm] * heard(L.lv[R->B]) / 1.5708;
  /* the parts of the sound, in the body of a note (the envelopes as loud as they are under this touch) */
  S.force &= 3;
  for (int k = 0; k < 5; k++) S.e[k] = body_of(P, &O, k);
  eval(P, &S, &L);
  /* (a unison pair is as loud as the two of it together are, which are not in step: the engine's pair is as loud as
     one oscillator) */
  double a = R->A >= 0 ? L.amp[R->A] : 0, b = R->B >= 0 ? L.amp[R->B] : 0;
  if (R->U >= 0) a = sqrt(a * a + L.amp[R->U] * L.amp[R->U]);
  v->mix = a + b > 1e-9 ? b / (a + b) : 0;
  v->noise = R->A < 0 ? 1 : a + b > 1e-9 ? clampd(1.225 * (P->n_wave < 0.5 ? 1 : 0.5) * L.namp * noise_left(P, &L, v->cut) / (a + b), 0, 2) : 0;
}

/* ---- the routes ---------------------------------------------------------------------------------------------------------- */
typedef struct { int src, dst, sq; double amt, weight, fix; } cand;   /* fix: what the base loses when it is kept */
#define CANDS 160
typedef struct { cand c[CANDS]; int n; } cands;
static void offer(cands *cs, int src, int dst, double amt, double weight, double fix)
{
  if (cs->n >= CANDS || !(amt == amt) || fabs(amt) < 2) return;
  cand *c = &cs->c[cs->n++];
  c->src = src; c->dst = dst; c->sq = 0; c->amt = clampd(amt, -127, 127); c->weight = weight; c->fix = fix;
}
/* the level a source brings: the engine's LEVEL goes from (1 - a) to all of it (a < 0: it ducks to 1 + a), for a
   source that goes both ways around its middle */
static double level_amt(double rest, double far, int bipolar)
{
  if (!(far > 1e-9) && !(rest > 1e-9)) return 0;
  double r = far > 1e-9 ? rest / far : 1e9;          /* the rest's share of the far end */
  if (r <= 1) return 100 * (bipolar ? 2 * (1 - r) : 1 - r);
  return 100 * (bipolar ? (1 - r) / (r - 0.5) : 1 / r - 1);
}
static const double LIFT = 0.5;                      /* how fast a finger typically leaves */
static double octaves(double far, double rest) { return log2((far > 0.004 ? far : 0.004) / (rest > 0.004 ? rest : 0.004)); }
/* what a source changes between two states, as routes offered (src: the engine's; at: where the source stands at
   the base, for a base that must lose what the source already gives there) */
static void changes(cands *cs, const roles *R, int src, const vec *rest, const vec *far, double at, int bipolar, double lref, double eref)
{
  double d;
  /* (a touch that moves where the filter's envelope stays moves the filter of a held note: the engine's envelope
     stays where it is, so the touch opens the filter itself by as much) */
  d = far->cut - rest->cut;
  if (R->filt >= 0 && R->env2 >= 0 && src != S_STRIKE && src != S_LIFT) d += (far->sus2 - rest->sus2) * far->reach2;
  if (R->filt >= 0 && fabs(d) >= 1.5) offer(cs, src, D_CUT, d / 60 * 100, fabs(d) / 6, (far->cut - rest->cut) * at);
  if (R->filt >= 0 && fabs(d = far->res - rest->res) >= 0.04) offer(cs, src, D_RES, d * 100, fabs(d) * 4, d * at);
  if (R->A >= 0 && fabs(d = far->pitch - rest->pitch) >= 0.05) {
    if (fabs(d) > 1.27) offer(cs, src, D_PITCH, d / 12 * 100, 2 + fabs(d) / 6, d * at); else offer(cs, src, D_FINE, d * 100, 0.5 + fabs(d) * 2, d * at);
  }
  if (R->B >= 0 && fabs(d = far->det - rest->det) >= 2) offer(cs, src, D_DET, d / 50 * 100, fabs(d) / 15, d * at);
  if (R->B >= 0 && fabs(d = far->mix - rest->mix) >= 0.03) offer(cs, src, D_MIX, d * 100, fabs(d) * 6, d * at);
  if (R->fm >= 0 && fabs(d = far->fmtop - rest->fmtop) >= 0.05) offer(cs, src, D_FM, d / 4 * 100, fabs(d) * 1.5, d * at);
  if (fabs(d = far->pos - rest->pos) >= 0.03) offer(cs, src, D_POS, d * 100, fabs(d) * 4, d * at);
  if (R->A >= 0 && fabs(d = far->noise - rest->noise) >= 0.03) offer(cs, src, D_NOISE, d * 100, fabs(d) * 4, d * at);
  if (src != S_STRIKE && src != S_LIFT && (rest->amp > 1e-9 || far->amp > 1e-9)) {
    double a = level_amt(rest->amp, far->amp, bipolar), db = 20 * log10((far->amp + 1e-6) / (rest->amp + 1e-6));
    if (fabs(db) >= 1) offer(cs, src, D_LEVEL, a, fabs(db) > 24 ? 6 : fabs(db) / 4, 0);
  }
  /* (where the level stays under a held key: the pressure that holds a struck sound up) */
  if (src != S_LIFT && fabs(d = far->sus - rest->sus) >= 0.08) offer(cs, src, D_SUS, d * 100, fabs(d) * 6, d * at);
  if (R->lfo >= 0) {
    if (fabs(d = log2(far->lrate / rest->lrate)) >= 0.1) offer(cs, src, D_LRATE, d / 3 * 100, fabs(d) * 1.5, d * at);
    if (lref > 1e-6 && fabs(d = (far->llev - rest->llev) / lref) >= 0.05) offer(cs, src, D_LDEPTH, d * 100, fabs(d) * 3, 0);
  }
  if (R->env2 >= 0 && eref > 1e-6 && fabs(d = (far->el2 - rest->el2) / eref) >= 0.05) offer(cs, src, D_E2, d * 100, fabs(d) * 3, 0);
  /* (the engine sets a note's attack and fall as the note starts, when no finger has pressed or slid yet, and its
     release by where the finger was as it left, which in playing is seldom far: such a route comes after the others) */
  int hand = src == S_PRESS || src == S_SLIDE;
  /* (the base's times are those of the typical strike and lift: a kept route's share of them is taken off, in octaves) */
  double tat = src == S_LIFT ? LIFT : at;
  if (!hand && fabs(d = octaves(far->atk, rest->atk)) >= 0.3) offer(cs, src, D_ATK, d / 4 * 100, fabs(d), clampd(d, -5.08, 5.08) * tat);
  if (!hand && fabs(d = octaves(far->dec, rest->dec)) >= 0.3) offer(cs, src, D_DEC, d / 4 * 100, fabs(d) * 0.7, clampd(d, -5.08, 5.08) * tat);
  if (fabs(d = octaves(far->rel, rest->rel)) >= 0.3)
    offer(cs, src, D_REL, d / 4 * 100, hand ? 0.35 * (fabs(d) > 4 ? 4 : fabs(d)) : fabs(d), clampd(d, -5.08, 5.08) * tat);
  if (rest->space > 0.05 && fabs(d = far->space / rest->space - 1) >= 0.1) offer(cs, src, D_SPACE, d * 100, fabs(d) > 1 ? 1.5 : fabs(d) * 1.5, 0);
  if (fabs(d = far->drive - rest->drive) >= 0.05) offer(cs, src, D_DRIVE, d * 100, fabs(d) * 3, d * at);
}

/* A touch whose first part does little (a curve that waits, as most of the originals' pressure curves do): its routes
   take the source squared, or, where nothing has happened by half way, a source that waits (sq tenths of its way,
   then straight to all of it). What a route's destination is at a state, to see how far a part of the touch has
   brought it. */
static double field(const vec *v, int dst)
{
  switch (dst) {
  case D_CUT: return v->cut + v->sus2 * v->reach2;
  case D_RES: return v->res;
  case D_PITCH: case D_FINE: return v->pitch;
  case D_DET: return v->det;
  case D_MIX: return v->mix;
  case D_FM: return v->fmtop;
  case D_POS: return v->pos;
  case D_NOISE: return v->noise;
  case D_LEVEL: return v->amp;
  case D_SUS: return v->sus;
  case D_LDEPTH: return v->llev;
  case D_E2: return v->el2;
  case D_DRIVE: return v->drive;
  case D_SPACE: return v->space;
  default: return 0;
  }
}
#define PARTS 4
static const double PART[PARTS] = { 0.25, 0.5, 0.75, 0.875 };   /* of the way from where the touch rests to its end */
static void gentle(cands *cs, int from, const vec *rest, const vec part[PARTS], const vec *far)
{
  for (int i = from; i < cs->n; i++) {
    cand *c = &cs->c[i];
    double a = field(rest, c->dst), b = field(far, c->dst), g[PARTS];
    if (c->dst == D_ATK || c->dst == D_DEC || c->dst == D_REL || c->dst == D_LRATE || fabs(b - a) < 1e-9) continue;
    for (int q = 0; q < PARTS; q++) g[q] = (field(&part[q], c->dst) - a) / (b - a);
    if (g[1] >= 0.34) continue;
    if (g[1] >= 0.12) { c->sq = 1; continue; }
    int q = g[2] >= 0.08 ? 2 : 3;
    c->sq = (int)clampd(floor(10 * (PART[q] - g[q]) / (1 - (g[q] < 0.9 ? g[q] : 0.9)) + 0.5), 5, 9);
  }
}

/* ---- the record ---------------------------------------------------------------------------------------------------------- */
static void put_f(uint8_t *o, double v) { float f = (float)v; memcpy(o, &f, 4); }
enum { R_MONO = 18, R_OCT = 19, R_FTYPE = 20, R_LSHAPE = 21, R_MAC = 36, R_F = 72, R_RT = 152 };
enum { F_CUT, F_RES, F_KTRK, F_DRIVE, F_A, F_D, F_S, F_R, F_A2, F_D2, F_S2, F_R2, F_E2CUT, F_LRATE, F_LVIB, F_LCUT, F_GAIN, F_CHO, F_DLY, F_REV };
enum { Y_WA = 0, Y_WB = 1, Y_FALL = 2, Y_GONE = 3, Y_F = 4, Y_FALL2 = 76, Y_GONE2 = 77, Y_PFX = 80 };
enum { Y_POS, Y_SEMI, Y_DET, Y_MIX, Y_FM, Y_SPREAD, Y_SUB, Y_NOISE, Y_E2PITCH, Y_E2FM, Y_E2POS, Y_LDELAY, Y_LAMP, Y_LPOS, Y_GLIDE, Y_PAN, Y_LZERO, Y_E2ZERO };

/* ---- a preset becomes a voice ---------------------------------------------------------------------------------------------- */
/* What is known of a preset as it is read. Each part is filled by the step named above it, and means nothing before;
   glow_preset_voice, below, has the steps in their order. */
typedef struct {
  patch P;                             /* parse */
  state T;                             /* typical: a typical touch */
  roles R;                             /* who_is_who and movers: which parts of the preset are the engine's */
  double lref[2], eref[5];             /* reaches: how far each LFO's and envelope's level ever comes */
  /* the_base */
  double lr, er;                       /* the reach of the chosen LFO and envelope (0: none is chosen) */
  state B;                             /* the base: a typical touch, the chosen envelope at nothing, the chosen LFO in its middle */
  vec base;                            /* the sound there; rest_in_the_middle and settle_base move it to where the voice rests */
  double lvib, lcut, lamp, lpos;       /* what the chosen LFO moves (settle_base: as much of it as is written) */
  double e2cut, e2pitch, e2fm, e2pos;  /* what the chosen envelope moves (the same) */
  /* from_strike ... from_macros */
  cands cs;                            /* the routes offered */
  int mac[3];                          /* from_macros: the preset's macros that are the engine's three (-1: none) */
  cand *keep[8]; int nk;               /* keep_eight: the routes kept */
  /* settle_base */
  double lzero, e2zero;                /* how much of the LFO's and the envelope's reach is not there at rest */
  double ka2, kd2;                     /* what envelope 2's rise and fall are multiplied by, for the kept routes to ATK and DEC */
} reading;
static const double STRIKE = 0.75;

/* a typical touch: a firm strike, no pressure, the finger where it came down and lifted neither fast nor slowly,
   the macros as the preset has them */
static state typical(const patch *P)
{
  state T;
  memset(&T, 0, sizeof T);
  T.s = STRIKE; T.y = on(P->relative) ? 0 : 0.5; T.note = 60; T.lgo = LIFT;
  for (int m = 0; m < 5; m++) T.m[m] = P->macro[m];
  for (int l = 0; l < 2; l++) T.lf[l] = on(P->l_pol[l]) ? 0 : 0.5;
  return T;
}

/* FM, if a pair of them has it and its carrier is one of the loud ones: as far as a touch or a macro takes it */
static void fm_pair(const patch *P, const state *S, const out *O, int loud, roles *R)
{
  double best = 0.08;
  int cfg = (int)clampd(floor(P->fm_cfg + 0.5), 0, 3);
  for (int i = 0; i < 2 && on(P->fm_on); i++) {
    int mo = FM_PAIR[cfg][i][0], ca = FM_PAIR[cfg][i][1];
    if (!(O->amp[ca] > 0.002)) continue;
    double reach = 50 * O->fmd[i] * heard(O->lv[mo]);
    for (int q = 0; q < 7; q++) {
      state X = *S; out Q;
      if (q == 0) X.p = 1; else if (q == 1) X.y = 1; else X.m[q - 2] = 1;
      eval(P, &X, &Q);
      double r = 50 * Q.fmd[i] * heard(Q.lv[mo]);
      if (r > reach) reach = r;
    }
    /* (a louder oscillator is given up for it only where there is much of it, and never one twice as loud) */
    if (O->amp[ca] < (reach > 1 ? 0.5 : 0.9) * O->amp[loud]) continue;
    if (reach > best) { best = reach; R->fm = i; R->A = ca; R->B = mo; }
  }
}

/* Three of them, two of which are a unison pair (the same wave a few cents apart): the pair is the engine's A
   with its partner, the other one its B. (Two as A and B with a third an octave under A, the engine's sub,
   stay that.) */
static void pair_of_three(const patch *P, const out *O, roles *R)
{
  if (R->C < 0 || R->A >= 3 || R->B >= 3 || R->C >= 3) return;
  int t[3] = { R->A, R->B, R->C };
  double up[3], d01, d02, d12;
  for (int i = 0; i < 3; i++) up[i] = O->semi[t[i]] + wave_of(P->wave[t[i]])->up;
  d01 = fabs(up[1] - up[0]); d02 = fabs(up[2] - up[0]); d12 = fabs(up[2] - up[1]);
#define SAME(i, j) (wave_of(P->wave[t[i]])->w == wave_of(P->wave[t[j]])->w)
#define PAIR(i, j, d) (SAME(i, j) && (d) > 0.005 && (d) < 0.6)
  if (PAIR(0, 2, d02)) { R->U = t[2]; R->C = -1; }
  else if (PAIR(0, 1, d01) && !(SAME(0, 2) && d02 < 0.6) && fabs(up[2] - up[0] + 12) >= 0.6) { R->U = t[1]; R->B = t[2]; R->C = -1; }
  else if (PAIR(1, 2, d12) && d01 >= 0.6 && d02 >= 0.6) { R->A = t[1]; R->U = t[2]; R->B = t[0]; R->C = -1; }
#undef PAIR
#undef SAME
}

/* the envelope that most of the level follows: the one without which the most of it is gone */
static void level_envelope(const patch *P, const state *S, roles *R)
{
  state Q = *S; double e[5], all, most = 0;
  memcpy(e, S->e, sizeof e);
  all = level_at(P, R, &Q, e);
  for (int k = 0; k < 5; k++) {
    double was = e[k], d;
    e[k] = 0; d = all - level_at(P, R, &Q, e); e[k] = was;
    if (d > 0.05 * all && d > most) { most = d; R->lev = k; }
  }
}

/* The filter. The engine has one: of those in the way of the sound's loudest part, the one that takes the most
   away where the sound rests (one that a touch or an envelope moves counts for more: that is its character). A
   second low-pass in the same way is then the highest the engine's ever opens. Side by side, the way is the one
   more of the sound takes, and if nearly as much goes round a filter that takes nothing, there is none. The
   noise has a filter of its own before these: the engine's, when noise is all there is. */
static void one_filter(const patch *P, const state *T, roles *R)
{
  state Q = *T; out U;
  eval(P, &Q, &U);
  for (int k = 0; k < 5; k++) Q.e[k] = stay_of(P, &U, k);
  Q.pin = 31; eval(P, &Q, &U);
  const int serial = P->block < 0.5;
  double r[2] = { R->A >= 0 ? U.route[R->A][0] : U.nroute[0], R->A >= 0 ? U.route[R->A][1] : U.nroute[1] };
  double low = 60 + (R->A >= 0 ? U.semi[R->A] : 0), score[3] = { 0, 0, 0 }, note[3];
  int in[3], moved[3] = { 0, 0, 0 }, kind[3], main = serial || r[0] >= r[1] ? 0 : 1;
  in[0] = serial ? r[0] > 0.05 : main == 0 && r[0] > 0.05;
  in[1] = serial ? r[0] > 0.05 : main == 1 && r[1] > 0.05;
  in[2] = R->A < 0;
  for (int i = 0; i < P->nc; i++) if (P->c[i].dk == T_CUT && P->c[i].di < 3) moved[P->c[i].di] = 1;
  for (int f = 0; f < 3; f++) {
    kind[f] = kind_of(P, f); note[f] = note_of(U.cut[f]);
    if (!in[f] || kind[f] == F_OFF) continue;
    score[f] = takes(kind[f], note[f], low);
    if (moved[f]) score[f] = (score[f] > 0.5 ? score[f] : 0.5) + 1;
  }
  int best = -1;
  for (int f = 0; f < 3; f++) if (score[f] > 0.25 && (best < 0 || score[f] > score[best])) best = f;
  if (!serial && best >= 0 && best < 2 && r[1 - main] > 0.7 * r[main] && takes(kind_of(P, 1 - main), note[1 - main], low) < 0.25) best = -1;
  R->filt = best; R->cap = 200;
  if (best >= 0 && (kind[best] == F_LP || kind[best] == F_LP24))
    for (int f = 0; f < 3; f++)
      if (f != best && in[f] && !moved[f] && (kind[f] == F_LP || kind[f] == F_LP24) && note[f] < R->cap) R->cap = note[f];
}

/* Who is who: which parts of the preset become the engine's few. 0: none, nothing of it is heard. */
static int who_is_who(const patch *P, const state *T, roles *R)
{
  state S = *T; out O; shape h;
  *R = (roles){ -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 200 };
  eval(P, &S, &O);                                 /* (every envelope where it is in the body of a note) */
  S.pin = 31; for (int k = 0; k < 5; k++) S.e[k] = body_of(P, &O, k);
  eval(P, &S, &O);
  int loud = -1, order[4] = { 0, 1, 2, 3 };
  for (int o = 0; o < 4; o++) if (O.amp[o] > 0.002 && (loud < 0 || O.amp[o] > O.amp[loud])) loud = o;
  if (loud < 0 && !(O.namp > 0.002)) return 0;     /* nothing of it is heard */
  for (int i = 0; i < 4; i++) for (int j = i + 1; j < 4; j++) if (O.amp[order[j]] > O.amp[order[i]]) { int q = order[i]; order[i] = order[j]; order[j] = q; }
  if (loud >= 0) fm_pair(P, &S, &O, loud, R);
  if (R->fm >= 0) { for (int o = 0; o < 4; o++) if (o != R->A && o != R->B && O.amp[o] > 0.002 && (R->C < 0 || O.amp[o] > O.amp[R->C])) R->C = o; }
  else if (loud >= 0) {
    R->A = order[0];
    if (O.amp[order[1]] > 0.03 * O.amp[R->A]) R->B = order[1];
    if (R->B >= 0 && O.amp[order[2]] > 0.03 * O.amp[R->A]) R->C = order[2];
    pair_of_three(P, &O, R);
  }
  level_envelope(P, &S, R);
  one_filter(P, T, R);
  R->place = R->A >= 0 && (wave_of(P->wave[R->A])->w >= W_PULSE) ? R->A : R->B >= 0 && (wave_of(P->wave[R->B])->w >= W_PULSE) ? R->B : -1;
  SAY("in the body: amp %.4f %.4f %.4f ring %.4f noise %.4f, semi %.2f %.2f %.2f, levels %.3f %.3f %.3f\n", O.amp[0], O.amp[1], O.amp[2], O.amp[3], O.namp,
      O.semi[0], O.semi[1], O.semi[2], O.lv[0], O.lv[1], O.lv[2]);
  /* does it die away under a held key, at its typical touch? */
  S = *T; eval(P, &S, &O); shape_of(P, R, &S, &O, &h); R->tap = h.tap; R->fall = h.fall; R->gone = h.gone;
  SAY("typical touch: top %.4f stays %.4f attack %.4f fall %.4f release %.4f\n", h.top, h.sus, h.atk, h.dec, h.rel);
  SAY("roles: A %d B %d C %d pair %d fm %d filter %d level's envelope %d dies away %d falls %d lets go %d\n", R->A, R->B, R->C, R->U, R->fm, R->filt, R->lev, R->tap, R->fall, R->gone);
  return 1;
}

/* how far each LFO's and envelope's level ever comes (a touch or a macro may bring one in from nothing) */
static void reaches(const patch *P, const state *T, double lref[2], double eref[5])
{
  out O;
  eval(P, T, &O);
  memcpy(lref, O.llev, sizeof O.llev); memcpy(eref, O.el, sizeof O.el);
  for (int q = 0; q < 8; q++) {
    state X = *T; out Q;
    if (q == 0) X.s = 1; else if (q == 1) X.p = 1; else if (q == 2) X.y = 1; else X.m[q - 3] = 1;
    eval(P, &X, &Q);
    for (int l = 0; l < 2; l++) if (Q.llev[l] > lref[l]) lref[l] = Q.llev[l];
    for (int k = 0; k < 5; k++) if (Q.el[k] > eref[k]) eref[k] = Q.el[k];
  }
}

/* the LFO and the envelope that move the most besides the level */
static void movers(const patch *P, const state *T, const double lref[2], const double eref[5], roles *R)
{
  vec v0, v1;
  double best = 0.02;
  for (int l = 0; l < 2; l++) {
    roles Q = *R; state S = *T;
    Q.lfo = l; S.force = 1 << l; S.f_llev[l] = lref[l];
    vec_of(P, &Q, &S, &v0);
    S.lf[l] = 1; vec_of(P, &Q, &S, &v1);
    double sc = fabs(v1.cut - v0.cut) / 12 + fabs(v1.pitch - v0.pitch) * 2 + fabs(v1.pos - v0.pos) * 4 + fabs(v1.fm - v0.fm) + fabs(v1.mix - v0.mix) * 4
              + fabs(log2((v1.amp + 1e-4) / (v0.amp + 1e-4)));
    if (sc > best) { best = sc; R->lfo = l; }
  }
  best = 0.05;
  for (int k = 0; k < 5; k++) {
    roles Q = *R; state S = *T;
    Q.env2 = k; S.pin = 1 << k; S.e[k] = 0; S.force = 1 << (8 + k); S.f_el[k] = eref[k];
    vec_of(P, &Q, &S, &v0);
    S.e[k] = 1; vec_of(P, &Q, &S, &v1);
    double sc = fabs(v1.cut - v0.cut) / 12 + fabs(v1.pitch - v0.pitch) * 2 + fabs(v1.pos - v0.pos) * 4 + fabs(v1.fm - v0.fm);
    if (k == R->lev) { out O; eval(P, T, &O); sc *= 1 - 0.8 * stay_of(P, &O, k); }   /* (the level's own: as far as it falls while a note is held) */
    if (sc > best) { best = sc; R->env2 = k; }
  }
  SAY("roles: lfo %d envelope 2 %d\n", R->lfo, R->env2);
}

/* the base, and what the chosen envelope and the chosen LFO move from there */
static void the_base(reading *V)
{
  const patch *P = &V->P; const roles *R = &V->R;
  vec v1, v2;
  V->lr = R->lfo >= 0 ? V->lref[R->lfo] : 0; V->er = R->env2 >= 0 ? V->eref[R->env2] : 0;
  V->B = V->T;
  if (R->lfo >= 0) { V->B.force |= 1 << R->lfo; V->B.f_llev[R->lfo] = V->lref[R->lfo]; }
  if (R->env2 >= 0) { V->B.pin |= 1 << R->env2; V->B.e[R->env2] = 0; V->B.force |= 1 << (8 + R->env2); V->B.f_el[R->env2] = V->eref[R->env2]; }
  vec_of(P, R, &V->B, &V->base);
  if (R->env2 >= 0) {
    state S = V->B; S.e[R->env2] = 1; vec_of(P, R, &S, &v1);
    V->e2cut = v1.cut - V->base.cut; V->e2pitch = v1.pitch - V->base.pitch; V->e2fm = v1.fm - V->base.fm; V->e2pos = v1.pos - V->base.pos;
  }
  if (R->lfo >= 0) {
    int l = R->lfo, shape = (int)floor(P->l_shape[l] + 0.5);
    double flip = shape == 0 || shape == 1 ? -1 : 1;  /* (the engine's square starts high and its sawtooth falls) */
    state S = V->B; S.lf[l] = 1; vec_of(P, R, &S, &v1);
    S.lf[l] = on(P->l_pol[l]) ? -1 : 0; vec_of(P, R, &S, &v2);
    V->lvib = flip * (v1.pitch - V->base.pitch); V->lcut = flip * (v1.cut - V->base.cut); V->lpos = flip * (v1.pos - V->base.pos);
    double hi = v1.amp > v2.amp ? v1.amp : v2.amp, lo = v1.amp > v2.amp ? v2.amp : v1.amp;
    V->lamp = hi > 1e-9 ? clamp01(1 - lo / hi) : 0;
    if (V->lamp < 0.03) V->lamp = 0;
  }
}

/* what the strike brings, both ways from where the base stands */
static void from_strike(reading *V)
{
  const patch *P = &V->P; const roles *R = &V->R;
  cands *cs = &V->cs;
  state S = V->B; vec lo, hi, half;
  S.s = 0; vec_of(P, R, &S, &lo); S.s = 1; vec_of(P, R, &S, &hi); S.s = 0.5; vec_of(P, R, &S, &half);
  changes(cs, R, S_STRIKE, &lo, &hi, STRIKE, 0, V->lr, V->er);
  /* how much louder a hard strike is: the engine's own strike gives 0.667 at half (FEEL as it starts), the rest a route */
  if (hi.amp > 1e-9) {
    double q = (half.amp / hi.amp) / 0.667, a = q <= 1 ? 2 * (1 - q) : (1 - q) / (q - 0.5);
    a = clampd(a, -0.6, 1);
    if (fabs(a) >= 0.08) offer(cs, S_STRIKE, D_LEVEL, a * 100, 1 + fabs(a) * 2, 0);
  }
}

/* the pressure */
static void from_press(reading *V)
{
  const patch *P = &V->P; const roles *R = &V->R;
  cands *cs = &V->cs;
  vec hi, part[PARTS]; state S = V->B;
  int before = cs->n;
  S.p = 1; vec_of(P, R, &S, &hi);
  changes(cs, R, S_PRESS, &V->base, &hi, 0, 0, V->lr, V->er);
  if (cs->n > before) {
    for (int q = 0; q < PARTS; q++) { S.p = PART[q]; vec_of(P, R, &S, &part[q]); }
    gentle(cs, before, &V->base, part, &hi);
  }
}

/* The slide, up and down from where the finger rests. A preset draws its own curve for it: down the other way
   of up (as the engine's own slide is), the same either way, or one way only. Which, is told for each thing it
   moves by what each end does to it. */
static int from_slide(reading *V)            /* 0: no memory */
{
  const patch *P = &V->P; const roles *R = &V->R;
  cands *cs = &V->cs;
  state S; vec part[PARTS];
  const double ends[2] = { 1, on(P->relative) ? -1 : 0 };
  cands *sl = (cands *)calloc(4, sizeof *sl);
  vec end[2];
  if (!sl) return 0;
  for (int d = 0; d < 2; d++) {                   /* each way alone: from nothing to all of it */
    S = V->B; S.y = ends[d]; vec_of(P, R, &S, &end[d]);
    changes(&sl[d], R, S_SLIDE, &V->base, &end[d], 0, 0, V->lr, V->er);
    if (!sl[d].n) continue;
    for (int q = 0; q < PARTS; q++) { S.y = V->B.y + PART[q] * (ends[d] - V->B.y); vec_of(P, R, &S, &part[q]); }
    gentle(&sl[d], 0, &V->base, part, &end[d]);
  }
  changes(&sl[2], R, S_SLIDE, &V->base, &end[0], 0, 1, V->lr, V->er);   /* (both ways around the middle: a level's amount is another then) */
  changes(&sl[3], R, S_SLIDE, &end[1], &V->base, 0, 1, V->lr, V->er);
  for (int dst = 1; dst <= D_SUS; dst++) {
    const cand *way[4] = { 0, 0, 0, 0 };
    for (int d = 0; d < 4; d++) for (int k = sl[d].n - 1; k >= 0; k--) if (sl[d].c[k].dst == dst) way[d] = &sl[d].c[k];
    if (!way[0] && !way[1]) continue;
    double au = way[0] ? way[0]->amt : 0, ad = way[1] ? way[1]->amt : 0;
    int up = fabs(au) >= fabs(ad);
    double big = up ? fabs(au) : fabs(ad), small = up ? fabs(ad) : fabs(au);
    cand c = *way[up ? 0 : 1];
    if (small >= 0.3 * big && au * ad < 0) {
      if (dst != D_LEVEL) c.amt = 0.5 * (au - ad);
      else c.amt = way[2] && way[3] ? 0.5 * (way[2]->amt + way[3]->amt) : way[2] ? way[2]->amt : way[3] ? way[3]->amt : c.amt;
    }
    else if (small >= 0.3 * big) { c.amt = 0.5 * (au + ad); c.sq |= 16; }
    else c.sq |= up ? 32 : 48;
    if (cs->n < CANDS) cs->c[cs->n++] = c;
  }
  free(sl);
  return 1;
}

/* the lift */
static void from_lift(reading *V)
{
  const patch *P = &V->P; const roles *R = &V->R;
  cands *cs = &V->cs;
  state S; vec lo, hi;
  S = V->B; S.lgo = 0; vec_of(P, R, &S, &lo);
  S = V->B; S.l = 1; S.lgo = 1; vec_of(P, R, &S, &hi);
  int before = cs->n;
  changes(cs, R, S_LIFT, &lo, &hi, 0, 0, 0, 0);
  for (int i = before; i < cs->n; i++) if (cs->c[i].dst != D_REL && cs->c[i].dst != D_CUT && cs->c[i].dst != D_PITCH && cs->c[i].dst != D_FINE) cs->c[i].weight = -1;
}

/* each macro: the three that do the most are the engine's */
static int from_macros(reading *V)           /* 0: no memory */
{
  const patch *P = &V->P; const roles *R = &V->R;
  cands *cs = &V->cs;
  int *mac = V->mac;
  mac[0] = mac[1] = mac[2] = -1;
  double tot[5]; cands *ms = (cands *)calloc(5, sizeof *ms);
  if (!ms) return 0;
  for (int m = 0; m < 5; m++) {
    state S = V->B; vec far;
    int up = P->macro[m] < 0.999;
    S.m[m] = up ? 1 : 0; vec_of(P, R, &S, &far);
    if (up) changes(&ms[m], R, S_M1, &V->base, &far, 0, 1, V->lr, V->er);
    else changes(&ms[m], R, S_M1, &far, &V->base, 0, 1, V->lr, V->er);
    tot[m] = 0;
    for (int i = 0; i < ms[m].n; i++) tot[m] += ms[m].c[i].weight;
  }
  for (int k = 0; k < 3; k++) {                     /* the three that do the most, then in their own order */
    int best = -1;
    for (int m = 0; m < 5; m++) if (tot[m] > 0.05 && m != mac[0] && m != mac[1] && (best < 0 || tot[m] > tot[best])) best = m;
    mac[k] = best;
  }
  for (int i = 0; i < 3; i++) for (int j = i + 1; j < 3; j++) if (mac[j] >= 0 && (mac[i] < 0 || mac[j] < mac[i])) { int q = mac[i]; mac[i] = mac[j]; mac[j] = q; }
  for (int k = 0; k < 3; k++) if (mac[k] >= 0)
    for (int i = 0; i < ms[mac[k]].n && cs->n < CANDS; i++) { cs->c[cs->n] = ms[mac[k]].c[i]; cs->c[cs->n++].src = S_M1 + k; }
  free(ms);
  return 1;
}

/* Eight routes. What the playing hand does comes first: the strongest of the pressure, of the slide and of the
   strike; then each macro's strongest; then the second of the pressure and of the slide, if it is no small thing;
   then whatever moves the most (a macro's further routes counting for less, and the lift among them). */
static void keep_eight(reading *V)
{
  cands *cs = &V->cs;
  cand **keep = V->keep; int nk = 0;
  for (int round = 0; round < 4 && nk < 8; round++)
    for (;;) {
      int best = -1; double bw = 0;
      if (nk >= 8) break;
      for (int i = 0; i < cs->n; i++) {
        cand *c = &cs->c[i];
        int taken = 0, own = 0, mac_src = c->src >= S_M1;
        double w = c->weight;
        if (w <= 0) continue;
        for (int k = 0; k < nk; k++) { taken |= keep[k] == c; own += keep[k]->src == c->src; }
        if (taken) continue;
        if (round == 0 && (own || mac_src || c->src == S_LIFT)) continue;
        if (round == 1 && (own || !mac_src)) continue;
        if (round == 2 && (own != 1 || (c->src != S_PRESS && c->src != S_SLIDE) || w < 0.5)) continue;
        if (round == 3 && mac_src) w *= 0.6;
        if (best < 0 || w > bw) { best = i; bw = w; }
      }
      if (best < 0) break;
      keep[nk++] = &cs->c[best];
    }
#ifdef GLOW_PRESET_TRACE
  for (int i = 0; i < cs->n; i++) {
    static const char *const SRC[7] = { "STRIKE", "PRESS", "SLIDE", "LIFT", "M1", "M2", "M3" };
    const cand *c = &cs->c[i];
    int kept = 0;
    for (int k = 0; k < nk; k++) kept |= keep[k] == c;
    SAY("%s %s>%d %.0f sq %d weight %.2f\n", kept ? "kept   " : "offered", SRC[c->src], c->dst, c->amt, c->sq, c->weight);
  }
#endif
  V->nk = nk;
}

/* An LFO that only goes one way (0 to 1) moves what it moves around the middle of its reach, and the engine's goes
   both ways around the sound's own: so the sound rests in that middle. With as much of the LFO as there is at
   rest, not with all a touch can bring in (the_base: for its reach), or a filter would rest far too open. */
static void rest_in_the_middle(reading *V)
{
  const vec was = V->base; vec own = was;
  state S = V->B;
  if (V->R.lfo >= 0) { S.force &= ~(1 << V->R.lfo); vec_of(&V->P, &V->R, &S, &own); }
  V->base.cut += own.cut - was.cut; V->base.pitch += own.pitch - was.pitch; V->base.pos += own.pos - was.pos;
}

/* The base as it is written: nothing opens the filter past where a second low-pass stands, and what the kept routes
   bring, or what waits for a touch, is taken off. */
static void settle_base(reading *V)
{
  const roles *R = &V->R;
  int ldepth = 0, e2depth = 0;
  if (V->base.cut > R->cap) V->base.cut = R->cap;     /* (a second low-pass in the way: no further than that) */
  if (V->base.cut + V->e2cut > R->cap) V->e2cut = R->cap - V->base.cut;
  if (V->base.cut + fabs(V->lcut) > R->cap) V->lcut = (V->lcut < 0 ? -1 : 1) * (R->cap - V->base.cut);
  /* the base gives up what a kept route of the strike already brings at the typical strike */
  V->ka2 = V->kd2 = 1;                               /* (the engine's routes to ATK and DEC are envelope 2's too) */
  for (int k = 0; k < V->nk; k++) {
    cand *c = V->keep[k];
    ldepth |= c->dst == D_LDEPTH; e2depth |= c->dst == D_E2;
    switch (c->dst) {
    case D_CUT: V->base.cut -= c->fix; break;
    case D_RES: V->base.res -= c->fix; break;
    case D_PITCH: case D_FINE: V->base.pitch -= c->fix; break;
    case D_DET: V->base.det -= c->fix; break;
    case D_MIX: V->base.mix -= c->fix; break;
    case D_FM: V->base.fm -= c->fix; break;
    case D_POS: V->base.pos -= c->fix; break;
    case D_NOISE: V->base.noise -= c->fix; break;
    case D_DRIVE: V->base.drive -= c->fix; break;
    case D_SUS: V->base.sus -= c->fix; break;
    case D_ATK: V->base.atk *= pow(2, -c->fix); V->ka2 *= pow(2, -c->fix); break;
    case D_DEC: V->base.dec *= pow(2, -c->fix); V->kd2 *= pow(2, -c->fix); break;
    case D_REL: V->base.rel *= pow(2, -c->fix); break;
    default: break;
    }
  }
  /* an LFO or an envelope whose reach waits for a touch: all of its reach is written, and how much of it is not
     there at rest; if no kept route brings the rest in, only what is there at rest is written */
  if (R->lfo >= 0) {
    double there = V->lref[R->lfo] > 1e-6 ? clamp01(V->base.llev / V->lref[R->lfo]) : 0;
    if (ldepth) V->lzero = 1 - there; else { V->lvib *= there; V->lcut *= there; V->lpos *= there; V->lamp *= there; }
  }
  if (R->env2 >= 0) {
    double there = V->eref[R->env2] > 1e-6 ? clamp01(V->base.el2 / V->eref[R->env2]) : 0;
    if (e2depth) V->e2zero = 1 - there; else { V->e2cut *= there; V->e2pitch *= there; V->e2fm *= there; V->e2pos *= there; }
  }
}

/* a third oscillator: a unison pair, a sub, or left out */
static void third_of(const reading *V, const wave_t *wa, double *spread, double *sub)
{
  const patch *P = &V->P; const roles *R = &V->R;
  out O;
  if (R->A < 0 || (R->C < 0 && R->U < 0)) return;
  state S = V->B;
  eval(P, &S, &O);
  S.pin = 31; S.force &= 3; for (int k = 0; k < 5; k++) S.e[k] = body_of(P, &O, k);
  eval(P, &S, &O);
  int c = R->U >= 0 ? R->U : R->C;
  const wave_t *wc = wave_of(P->wave[c]);
  double d = (O.semi[c] + wc->up) - (O.semi[R->A] + wa->up), all = O.amp[R->A] + (R->B >= 0 ? O.amp[R->B] : 0);
  if (R->U >= 0 || (wc->w == wa->w && fabs(d) < 0.6 && fabs(d) > 0.005)) *spread = clampd(fabs(d) * 100, 3, 100);
  else if (fabs(d + 12) < 0.6 && all > 1e-9) *sub = clamp01(O.amp[c] / all);   /* (whatever its wave: the engine's is a sine; beside all of A and B) */
}

/* the voice as the engine's record: its sound, and the oscillators' side of it */
static void written(const reading *V, uint8_t sound[GLOW_SOUND_BYTES], uint8_t synth[GLOW_SYNTH_BYTES])
{
  const patch *P = &V->P; const roles *R = &V->R;
  memset(sound, 0, GLOW_SOUND_BYTES); memset(synth, 0, GLOW_SYNTH_BYTES);
  const wave_t *wa = R->A >= 0 ? wave_of(P->wave[R->A]) : 0, *wb = R->B >= 0 ? wave_of(P->wave[R->B]) : 0;
  /* (a damaged or a made-up preset may ask for a pitch out of all reach: held to a hundred octaves, or the octaves
     below would be counted down for ever) */
  double pitch = R->A >= 0 ? clampd(V->base.pitch + wa->up, -1200, 1200) : 0, oct = floor(pitch + 0.5);
  while (oct > 48) oct -= 12;
  while (oct < -48) oct += 12;
  double semi = 0, det = 0, spread = 0, sub = 0;
  if (R->B >= 0) {
    double d = V->base.det / 100 + wb->up - wa->up;
    semi = clampd(floor(d + 0.5), -60, 60); det = clampd((d - semi) * 100, -100, 100);
  }
  third_of(V, wa, &spread, &sub);
  int e = R->env2 >= 0 ? R->env2 : 1, l = R->lfo;
  static const uint8_t SHAPE[7] = { L_SQR, L_SAW, L_SAW, L_SINE, L_TRI, L_SH, L_SH };
  int lshape = l >= 0 ? (int)clampd(floor(P->l_shape[l] + 0.5), 0, 6) : 3;
  double ktrk = 0;
  if (R->filt >= 0) {
    state S = V->B; vec v1, v2; S.note = 84; vec_of(P, R, &S, &v1); S.note = 36; vec_of(P, R, &S, &v2);
    ktrk = clampd((v1.cut - v2.cut) / 48, -1, 2);
  }
  sound[R_MONO] = (uint8_t)(P->mono > 0.5); sound[R_OCT] = (uint8_t)(int8_t)oct;
  sound[R_FTYPE] = (uint8_t)(R->filt >= 0 ? plays_as(P, R->filt) : F_OFF);
  sound[R_LSHAPE] = (uint8_t)(l >= 0 ? SHAPE[lshape] : L_SINE);
  for (int k = 0; k < 3; k++) {
    char nm[12];
    if (V->mac[k] >= 0 && P->mname[V->mac[k]][0]) snprintf(nm, sizeof nm, "%s", P->mname[V->mac[k]]);
    else if (V->mac[k] >= 0) snprintf(nm, sizeof nm, "MACRO %d", V->mac[k] + 1);
    else nm[0] = 0;
    memcpy(sound + R_MAC + 12 * k, nm, strlen(nm));
  }
#define RF(i, v) put_f(sound + R_F + 4 * (i), (v))
#define YF(i, v) put_f(synth + Y_F + 4 * (i), (v))
  RF(F_CUT, R->filt >= 0 ? clampd(V->base.cut, 0, 136) : 132); RF(F_RES, clamp01(V->base.res)); RF(F_KTRK, ktrk); RF(F_DRIVE, clamp01(V->base.drive));
  /* the level's envelope, as the level was followed through a note (shape_of) */
  RF(F_A, clampd(V->base.atk, 0.001, 20)); RF(F_D, clampd(V->base.dec, 0.005, 30));
  RF(F_S, clamp01(V->base.sus)); RF(F_R, clampd(V->base.rel, 0.01, 20));
  {
    state S = V->B; out O; eval(P, &S, &O);              /* (envelope 2's own times at the base) */
    { state X = V->B; out Q; X.l = V->B.lgo; eval(P, &X, &Q); memcpy(O.er, Q.er, sizeof O.er); }   /* (let go of with the typical lift) */
    /* (what it moves, it moves by its value: its fall and release are over on time, straight or bent as the preset
       bends them; one that goes round has the engine's own) */
    int timed = kind_env(P, e) != 2;
    RF(F_A2, clampd(rise_all(P, &O, e) * V->ka2, 0.001, 20));
    RF(F_D2, clampd((timed ? fall_all(P, &O, e) : 1.8 * fall_of(P, &O, e)) * V->kd2, 0.005, 30));
    RF(F_S2, stay_of(P, &O, e)); RF(F_R2, clampd(timed ? gone_all(&O, e) : 1.8 * gone_of(P, &O, e), 0.01, 20));
    if (timed) { synth[Y_FALL2] = bend_n(P->e_ds[e]); synth[Y_GONE2] = bend_n(P->e_rs[e]); }
  }
  RF(F_E2CUT, clampd(V->e2cut, -96, 96));
  RF(F_LRATE, l >= 0 ? V->base.lrate : 0); RF(F_LVIB, clampd(V->lvib, -12, 12)); RF(F_LCUT, clampd(V->lcut, -60, 60));
  RF(F_GAIN, 1);
  {
    state S = V->B; out O; eval(P, &S, &O);
    if (!P->pfx_on) { RF(F_CHO, clampd(0.7 * O.fx[FX_CHO], 0, 0.8)); RF(F_DLY, clampd(0.35 * (O.fx[FX_DLYL] + O.fx[FX_DLYR]), 0, 0.8)); RF(F_REV, clampd(0.9 * O.fx[FX_REV], 0, 0.9)); }
  }
  for (int k = 0; k < V->nk; k++) {
    uint8_t *o = sound + R_RT + 4 * k;
    o[0] = (uint8_t)V->keep[k]->src; o[1] = (uint8_t)V->keep[k]->dst; o[2] = (uint8_t)V->keep[k]->sq; o[3] = (uint8_t)(int8_t)floor(V->keep[k]->amt + 0.5);
  }
  synth[Y_WA] = (uint8_t)(wa ? wa->w : W_NONE); synth[Y_WB] = (uint8_t)(wb ? wb->w : W_NONE);
  synth[Y_PFX] = (uint8_t)P->pfx_on;                  /* its own effects (the engine's shared ones are then not sent to) */
  if (P->pfx_on) for (int i = 0; i < 17; i++) put_f(synth + Y_PFX + 4 + 4 * i, P->pfx[i]);
  synth[Y_FALL] = (uint8_t)(R->fall > 0 ? R->fall : 0); synth[Y_GONE] = (uint8_t)(R->gone > 0 ? R->gone : 0);
  YF(Y_POS, clamp01(V->base.pos)); YF(Y_SEMI, semi); YF(Y_DET, det); YF(Y_MIX, clamp01(V->base.mix)); YF(Y_FM, clampd(V->base.fm, 0, 40));
  YF(Y_SPREAD, spread); YF(Y_SUB, sub); YF(Y_NOISE, clampd(V->base.noise, 0, 2));
  YF(Y_E2PITCH, clampd(V->e2pitch, -48, 48)); YF(Y_E2FM, clampd(V->e2fm, -40, 40)); YF(Y_E2POS, clampd(V->e2pos, -1, 1));
  YF(Y_LDELAY, l >= 0 ? clampd(seconds(P->l_fade[l]) / 3, 0, 20) : 0); YF(Y_LAMP, V->lamp); YF(Y_LPOS, clampd(V->lpos, -1, 1));
  YF(Y_GLIDE, P->mono > 0.5 ? 0.06 : 0); YF(Y_PAN, 0); YF(Y_LZERO, V->lzero); YF(Y_E2ZERO, V->e2zero);
#undef RF
#undef YF
}

int glow_preset_voice(const char *text, size_t n, uint8_t sound[GLOW_SOUND_BYTES], uint8_t synth[GLOW_SYNTH_BYTES])
{
  reading *V = text ? (reading *)calloc(1, sizeof *V) : 0;
  if (!V) return 0;
  parse(&V->P, (str){ text, n });
  V->T = typical(&V->P);
  int ok = who_is_who(&V->P, &V->T, &V->R);
  if (ok) {
    reaches(&V->P, &V->T, V->lref, V->eref);
    movers(&V->P, &V->T, V->lref, V->eref, &V->R);
    the_base(V);
    from_strike(V); from_press(V);                    /* (the order matters: of two routes that weigh the same, the first is kept) */
    ok = from_slide(V);
  }
  if (ok) { from_lift(V); ok = from_macros(V); }
  if (ok) { keep_eight(V); rest_in_the_middle(V); settle_base(V); written(V, sound, synth); }
  free(V);
  return ok;
}
