/* AFTERGLOW – the bench: plays every sound natively and measures it. Not part of the firmware.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 *   sh bench/run.sh                 builds it (the host's flags: -O2 -ffp-contract=off -std=c99) and runs every check
 *   build/bench sounds              each sound's loudness (ITU-R BS.1770: a note's loudest 400 ms, and through a small
 *                                   speaker, 12 dB an octave under 350 Hz), its peak, DC, how long it rings, NaNs
 *   build/bench gains TARGET        the gain each sound needs so its note measures TARGET LUFS (for tools/setgains.py)
 *   build/bench dims                what each of the five dimensions of touch and the three macros changes, per sound
 *   build/bench drums               every drum of every kit, its loudness
 *   build/bench cpu                 the time a voice takes, per sound (this computer's, only to compare)
 *   build/bench stress              voices stolen, mono legato, every sound at once: no NaN, no jump, everything ends
 *   build/bench wav DIR             a WAV per sound (the loudness phrase) to listen to
 *   build/bench bank FILE [WAVDIR]  a sample bank (tools/bank: its test bank) read, decoded, played and checked
 *   build/bench fx [WAVDIR]         the FX pad: every effect over a band, touched and let go: that it is heard, its
 *                                   level, that each macro moves it, that its tail ends; NaNs; (WAVDIR: a WAV each)
 *   build/bench fxcpu               the time each FX processor takes (this computer's, only to compare)
 *   build/bench fxstress            thirty seconds of touches, latches and changes on every slot: no NaN, all ends
 *
 * The engine is included whole, so the bench sees its tables. Notes start at block boundaries, as on the FM-1, where
 * the player runs before each block of 256 frames at 44.1 kHz. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include "../app/ag_engine.c"
#include "meter.h"

#define BLK 256

static float OL[MAXS], OR_[MAXS];
static int OUT_N;

/* ---------------------------------------------------------------- a score: events at frames ---------------------- */
enum { E_ON, E_OFF, E_PRESS, E_SLIDE, E_BEND, E_SPACE, E_MACRO, E_LIMIT, E_FX, E_FXKIND, E_FXMAC, E_FXLATCH, E_FXOFF };
typedef struct { int at, kind; uint32_t id; int track, note; float v; } ev_t;
static ev_t EV[8192];
static int NEV;
static void ev(double t, int kind, uint32_t id, int track, int note, float v)
{
  if (NEV >= 8192) { fprintf(stderr, "score full\n"); exit(1); }
  ev_t *e = &EV[NEV++]; e->at = (int)(t * FS); e->kind = kind; e->id = id; e->track = track; e->note = note; e->v = v;
}
static void ramp(double t0, double t1, int kind, uint32_t id, float a, float b)    /* a value moving, a block at a time */
{
  int n = (int)((t1 - t0) * FS / BLK); if (n < 1) n = 1;
  for (int i = 0; i <= n; i++) ev(t0 + (t1 - t0) * i / n, kind, id, 0, 0, a + (b - a) * (float)i / (float)n);
}
static int ev_cmp(const void *a, const void *b) { const ev_t *x = a, *y = b; return x->at != y->at ? x->at - y->at : (int)(x - y); }

static int NAN_N, VOICES_MAX;
static double LAST_ON;                                    /* seconds: when the last voice stopped */
static void reset_engine(int sound)
{
  ag_engine_init((float)FS);
  memset(BUS, 0, sizeof BUS); memset(cho_buf, 0, sizeof cho_buf); memset(ec_buf, 0, sizeof ec_buf); memset(rv_buf, 0, sizeof rv_buf);
  memset(ap_buf, 0, sizeof ap_buf); memset(rv_lp, 0, sizeof rv_lp); memset(ec_lp, 0, sizeof ec_lp);
  cho_w = 0; cho_live = 0; ec_w = 0; ec_quiet = AG_ECHO_N; rv_quiet = AG_ROOM_N; ec_z = rv_z = 0;
  ec_prev[0] = ec_prev[1] = rv_prev[0] = rv_prev[1] = 0;
  for (int i = 0; i < RVN; i++) rv_pos[i] = 0;
  ap_pos[0] = ap_pos[1] = 0; v_age = 0;
  for (int t = 0; t < AG_TRACKS; t++) ag_prm.tr[t].sound = sound;
  for (int i = 0; i < 4; i++) ag_block_begin(BLK);       /* the knobs settle */
}
/* plays the score for secs on track 0 (every track has the sound); one core or two halves, as the app will */
static void play(double secs)
{
  qsort(EV, NEV, sizeof EV[0], ev_cmp);
  int n = (int)(secs * FS); if (n > MAXS) n = MAXS;
  int e = 0; NAN_N = 0; VOICES_MAX = 0; LAST_ON = 0;
  float l[BLK], r[BLK];
  for (int o = 0; o < n; o += BLK) {
    int fr = n - o < BLK ? n - o : BLK;
    while (e < NEV && EV[e].at < o + BLK) {
      ev_t *x = &EV[e++];
      switch (x->kind) {
      case E_ON: ag_note_on(x->id, x->track, x->note, x->v); break;
      case E_OFF: ag_note_off(x->id, x->v); break;
      case E_PRESS: ag_note_press(x->id, x->v); break;
      case E_SLIDE: ag_note_slide(x->id, x->v); break;
      case E_BEND: ag_note_bend(x->id, x->v); break;
      case E_SPACE: ag_prm.space = x->v; break;
      case E_MACRO: for (int t = 0; t < AG_TRACKS; t++) ag_prm.tr[t].m[x->note] = x->v; break;
      case E_LIMIT: ag_voice_limit = x->note; break;
      case E_FX: ag_fx_touch(x->track, x->v > 0.0f, x->v > 0.0f ? x->v - 1.0f : 0.0f); break;   /* (v: 0 off, 1 + pressure on) */
      case E_FXKIND: ag_prm.fx[x->track].kind = x->note; break;
      case E_FXMAC: if (x->note == 0) ag_prm.fx[x->track].x = x->v; else if (x->note == 1) ag_prm.fx[x->track].y = x->v; else ag_prm.fx[x->track].z = x->v; break;
      case E_FXLATCH: ag_prm.fx[x->track].latch = x->note; break;
      case E_FXOFF: ag_fx_off(x->note); break;
      }
    }
    ag_block_begin(fr);
    ag_block_voices(0, AG_SPLIT, 0);
    ag_block_voices(AG_SPLIT, AG_VOICES, 1);
    ag_block_end(l, r);
    for (int i = 0; i < fr; i++) {
      if (!(l[i] == l[i]) || !(r[i] == r[i])) NAN_N++;
      OL[o + i] = l[i]; OR_[o + i] = r[i];
    }
    if (ag_st.voices > VOICES_MAX) VOICES_MAX = ag_st.voices;
    if (ag_st.voices) LAST_ON = (double)(o + fr) / FS;
  }
  OUT_N = n;
}

typedef struct { double integ, mmax, peak, dc, sp_mmax, sp_integ; } loud_t;
static loud_t measure(void)
{
  loud_t r; memset(&r, 0, sizeof r);
  loudness_run(OL, OR_, OUT_N, 0, &r.integ, &r.mmax);
  loudness_run(OL, OR_, OUT_N, 1, &r.sp_integ, &r.sp_mmax);
  double pk = 0, dc = 0;
  for (int i = 0; i < OUT_N; i++) { double a = fabs(OL[i]), b = fabs(OR_[i]); if (a > pk) pk = a; if (b > pk) pk = b; dc += OL[i] + OR_[i]; }
  r.peak = pk > 0 ? 20.0 * log10(pk) : -200; r.dc = dc / (2.0 * (OUT_N ? OUT_N : 1));
  return r;
}

/* ---------------------------------------------------------------- the spectrum ------------------------------------ */
#define FN 1024
static void fft(double *re, double *im, int n)
{
  for (int i = 1, j = 0; i < n; i++) { int bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) { double t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; } }
  for (int len = 2; len <= n; len <<= 1) {
    double a = -2.0 * M_PI / len, wr = cos(a), wi = sin(a);
    for (int i = 0; i < n; i += len) { double cr = 1, ci = 0;
      for (int j = 0; j < len / 2; j++) { int p = i + j, q = i + j + len / 2; double xr = re[q] * cr - im[q] * ci, xi = re[q] * ci + im[q] * cr;
        re[q] = re[p] - xr; im[q] = im[p] - xi; re[p] += xr; im[p] += xi; double t = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = t; } }
  }
}
#define NBANDS 28                                         /* thirds of an octave from 40 Hz */
typedef struct { double band[NBANDS]; double cent, cent_sd, lev_sd, lufs, pitch_sd; int frames; } spec_t;
static double band_lo(int b) { return 40.0 * pow(2.0, b / 3.0); }
static spec_t spectrum(int from, int to)                   /* frames from..to of the last play */
{
  static double re[FN], im[FN], win[FN]; static int wset;
  spec_t s; memset(&s, 0, sizeof s);
  if (!wset) { for (int i = 0; i < FN; i++) win[i] = 0.5 - 0.5 * cos(2.0 * M_PI * i / FN); wset = 1; }
  double cs[1024], lv[1024], pw[1024]; int nf = 0;
  double bsum[NBANDS]; memset(bsum, 0, sizeof bsum);
  for (int o = from; o + FN <= to && nf < 1024; o += FN / 2) {
    double e = 0, ce = 0;
    for (int i = 0; i < FN; i++) { re[i] = 0.5 * (OL[o + i] + OR_[o + i]) * win[i]; im[i] = 0; }
    fft(re, im, FN);
    double fb[NBANDS]; memset(fb, 0, sizeof fb);
    for (int k = 1; k < FN / 2; k++) {
      double f = (double)k * FS / FN, p = re[k] * re[k] + im[k] * im[k];
      if (f < 40) continue;
      e += p; ce += p * (12.0 * log2(f / 440.0) + 69.0);
      int b = (int)floor(3.0 * log2(f / 40.0)); if (b >= 0 && b < NBANDS) fb[b] += p;
    }
    if (e < 1e-9) continue;                                /* silence (-90 dB) counts for nothing */
    for (int b = 0; b < NBANDS; b++) bsum[b] += fb[b];
    cs[nf] = ce / e; lv[nf] = 10.0 * log10(e); pw[nf] = e; nf++;
  }
  s.frames = nf;
  if (!nf) { for (int b = 0; b < NBANDS; b++) s.band[b] = -120; s.lufs = -200; return s; }
  double tp = 0, mc = 0;
  for (int i = 0; i < nf; i++) { tp += pw[i]; mc += cs[i] * pw[i]; }
  mc /= tp; s.cent = mc;
  /* the motion: how much brightness and level wobble around their own slow course (a vibrato, a tremolo, an LFO) */
  double vc = 0, vl = 0; int nm = 0;
  for (int i = 2; i + 2 < nf; i++) {
    double c5 = (cs[i - 2] + cs[i - 1] + cs[i] + cs[i + 1] + cs[i + 2]) / 5.0, l5 = (lv[i - 2] + lv[i - 1] + lv[i] + lv[i + 1] + lv[i + 2]) / 5.0;
    vc += (cs[i] - c5) * (cs[i] - c5); vl += (lv[i] - l5) * (lv[i] - l5); nm++;
  }
  s.cent_sd = nm ? sqrt(vc / nm) : 0; s.lev_sd = nm ? sqrt(vl / nm) : 0;
  for (int b = 0; b < NBANDS; b++) s.band[b] = 10.0 * log10(bsum[b] / nf + 1e-12);
  double ig, mm; loudness_run(OL + from, OR_ + from, to - from, 0, &ig, &mm); s.lufs = ig;
  return s;
}
/* how far apart two spectra are: the bands' level differences, weighted by how much each band carries (dB) */
static double band_dist(const spec_t *a, const spec_t *b)
{
  double w = 0, d = 0, mx = -120;
  for (int i = 0; i < NBANDS; i++) { if (a->band[i] > mx) mx = a->band[i]; if (b->band[i] > mx) mx = b->band[i]; }
  for (int i = 0; i < NBANDS; i++) {
    double top = a->band[i] > b->band[i] ? a->band[i] : b->band[i];
    if (top < mx - 50) continue;                           /* bands 50 dB under the strongest: not heard */
    double wt = pow(10.0, (top - mx) / 20.0);
    double x = a->band[i] - b->band[i]; if (x > 24) x = 24; if (x < -24) x = -24;
    d += fabs(x) * wt; w += wt;
  }
  return w > 0 ? d / w : 0;
}

/* ---------------------------------------------------------------- phrases ----------------------------------------- */
static const ag_sound *S(int s) { return &SOUNDS[s]; }
/* the loudness phrase: a note held two seconds at a middle strike, pressed a little, then another */
static void phrase_note(int s)
{
  NEV = 0;
  if (S(s)->kit) {                                         /* a kit: a groove, two bars at 110 */
    double b = 60.0 / 110.0 / 2.0;
    for (int i = 0; i < 16; i++) {
      double t = 0.05 + i * b; uint32_t id = 100 + (uint32_t)i;
      if (i % 4 == 0) { ev(t, E_ON, id, 0, 36, 0.62f); ev(t + 0.1, E_OFF, id, 0, 0, 0.5f); }
      if (i % 8 == 4) { ev(t, E_ON, id + 50, 0, 38, 0.6f); ev(t + 0.1, E_OFF, id + 50, 0, 0, 0.5f); }
      ev(t, E_ON, id + 200, 0, 42, i & 1 ? 0.35f : 0.5f); ev(t + 0.05, E_OFF, id + 200, 0, 0, 0.5f);
    }
    return;
  }
  ev(0.02, E_ON, 1, 0, 60, 0.55f); ramp(0.2, 0.8, E_PRESS, 1, 0.0f, 0.3f); ev(2.0, E_OFF, 1, 0, 0, 0.5f);
  ev(2.6, E_ON, 2, 0, 67, 0.55f); ramp(2.8, 3.4, E_PRESS, 2, 0.0f, 0.3f); ev(4.6, E_OFF, 2, 0, 0, 0.5f);
}
static double phrase_len(int s) { return S(s)->kit ? 2.8 : 7.5; }

/* ---------------------------------------------------------------- the checks -------------------------------------- */
static int cmd_sounds(void)
{
  int bad = 0;
  printf("%-3s %-12s %-6s %8s %8s %8s %8s %7s %8s %6s %4s\n", "#", "sound", "cat", "M max", "integ", "spk M", "spk-full", "peak", "DC", "ends", "NaN");
  for (int s = 0; s < AG_NSOUNDS; s++) {
    reset_engine(s); phrase_note(s); play(phrase_len(s) + 4.0);
    loud_t r = measure();
    double last_off = S(s)->kit ? 2.0 : 4.6;
    double ring = LAST_ON - last_off;
    int flag = NAN_N || r.peak > -0.5 || fabs(r.dc) > 1e-3 || LAST_ON >= phrase_len(s) + 3.9;
    bad |= flag;
    printf("%-3d %-12s %-6s %8.1f %8.1f %8.1f %8.1f %7.1f %8.5f %6.2f %4d%s\n", s, S(s)->name, AG_CAT_NAME[S(s)->cat], r.mmax, r.integ,
           r.sp_mmax, r.sp_mmax - r.mmax, r.peak, r.dc, ring, NAN_N, flag ? "  <-- check" : "");
  }
  return bad;
}
static int cmd_gains(double target)
{
  for (int s = 0; s < AG_NSOUNDS; s++) {
    reset_engine(s); phrase_note(s); play(phrase_len(s) + 1.0);
    loud_t r = measure();
    double want = target - (S(s)->kit ? 1.0 : 0.0);        /* a groove reads a little louder than its number */
    double ng = S(s)->gain * pow(10.0, (want - r.mmax) / 20.0);
    printf("%d %.4f %.2f %.4f %s\n", s, S(s)->gain, r.mmax, ng, S(s)->name);
  }
  return 0;
}

/* a note with one control at a value: what it sounds like. Two windows (the attack, 0..0.25 s, and the body, to 1.5 s),
   so that a change of the attack alone (a blip, a pluck's brightness) counts too. LIFT: the note lets go at 0.4 s and
   the time the voice rings on is measured (the room's tail would hide it). A macro that only moves the glide: two notes
   played legato, the second's first 0.3 s */
enum { K_STRIKE, K_PRESS, K_SLIDE, K_LIFT, K_M1, K_M2, K_M3, K_N };
static const char *KNAME[K_N] = { "STRIKE", "PRESS", "SLIDE", "LIFT", "M1", "M2", "M3" };
static int glide_only(int s, int m)                        /* the macro moves the glide and nothing else */
{
  int g = 0, o = 0;
  for (int r = 0; r < AG_ROUTES; r++) { const ag_route *rt = &S(s)->rt[r]; if (!rt->amt || rt->src != S_M1 + m) continue; if (rt->dst == D_GLIDE) g++; else o++; }
  return g && !o;
}
typedef struct { spec_t at, body; double ring; } take_t;
static take_t held(int s, int k, float val, int note)
{
  take_t r; memset(&r, 0, sizeof r);
  reset_engine(s); NEV = 0;
  float strike = k == K_STRIKE ? val : 0.55f;
  if (k >= K_M1) { ag_prm.tr[0].m[k - K_M1] = val; for (int i = 0; i < 8; i++) ag_block_begin(BLK); }
  if (k >= K_M1 && glide_only(s, k - K_M1)) {
    ev(0.0, E_ON, 7, 0, note, strike); ev(0.6, E_ON, 8, 0, note + 7, strike); ev(1.4, E_OFF, 8, 0, 0, 0.5f); ev(1.5, E_OFF, 7, 0, 0, 0.5f);
    play(3.0);
    r.at = spectrum((int)(0.6 * FS), (int)(0.9 * FS)); r.body = spectrum((int)(0.6 * FS), (int)(1.4 * FS));
    return r;
  }
  ev(0.0, E_ON, 7, 0, note, strike);
  if (k == K_PRESS) ramp(0.05, 0.25, E_PRESS, 7, 0.0f, val); else ev(0.05, E_PRESS, 7, 0, 0, 0.15f);
  if (k == K_SLIDE) ramp(0.05, 0.25, E_SLIDE, 7, 0.0f, val);
  ev(k == K_LIFT ? 0.4 : 1.5, E_OFF, 7, 0, 0, k == K_LIFT ? val : 0.5f);
  play(k == K_LIFT ? 9.0 : 2.0);
  r.ring = LAST_ON - 0.4;
  r.at = spectrum(0, (int)(0.25 * FS)); r.body = spectrum((int)(0.25 * FS), (int)(1.5 * FS));
  return r;
}
typedef struct { double dl, bd, dc, dm; } diff_t;
static diff_t differ(const spec_t *a, const spec_t *b)
{
  diff_t d; d.dl = b->lufs - a->lufs; d.bd = band_dist(a, b); d.dc = b->cent - a->cent;
  d.dm = fabs(b->cent_sd - a->cent_sd) + 0.5 * fabs(b->lev_sd - a->lev_sd);
  return d;
}
static diff_t most(diff_t x, diff_t y)
{
  if (fabs(y.dl) > fabs(x.dl)) x.dl = y.dl;
  if (y.bd > x.bd) x.bd = y.bd;
  if (fabs(y.dc) > fabs(x.dc)) x.dc = y.dc;
  if (y.dm > x.dm) x.dm = y.dm;
  return x;
}
static int cmd_dims(void)
{
  int weak = 0, total = 0;
  printf("%-12s", "sound");
  for (int k = 0; k < K_N; k++) printf(" %16s", KNAME[k]);
  printf("\n");
  for (int s = 0; s < AG_NSOUNDS; s++) {
    int note = S(s)->kit ? 38 : 60;
    printf("%-12s", S(s)->name);
    for (int k = 0; k < K_N; k++) {
      float lo = 0.0f, hi = 1.0f;
      if (k == K_STRIKE) { lo = 0.2f; hi = 0.9f; }
      take_t a = held(s, k, lo, note), b = held(s, k, hi, note);
      diff_t d = most(differ(&a.at, &b.at), differ(&a.body, &b.body));
      if (k == K_SLIDE) { take_t c = held(s, k, -1.0f, note); d = most(d, most(differ(&a.at, &c.at), differ(&a.body, &c.body))); }
      double dt = (a.ring > 0.01 && b.ring > 0.01) ? log2(b.ring / a.ring) : 0;
      /* weak: less than 1.5 LU, 1.5 dB of spectrum, a semitone of brightness, 0.25 of motion, or (LIFT) a fifth of
         an octave of ringing */
      int ok = k == K_LIFT ? fabs(dt) >= 0.2 : (fabs(d.dl) >= 1.5 || d.bd >= 1.5 || fabs(d.dc) >= 1.0 || d.dm >= 0.25);
      if (S(s)->kit && k == K_LIFT) ok = 1;                /* a drum has no release */
      total++; if (!ok) weak++;
      char cell[48];
      if (k == K_LIFT) snprintf(cell, sizeof cell, "%4.2f-%4.2fs%s", b.ring, a.ring, ok ? " " : "!");
      else snprintf(cell, sizeof cell, "%+4.1f/%4.1f/%+4.1f/%3.1f%s", d.dl, d.bd, d.dc, d.dm, ok ? " " : "!");
      printf(" %16s", cell);
    }
    printf("\n");
  }
  printf("cells: dLUFS / band distance dB / brightness semitones / motion (LIFT: rings on, lift 1 - lift 0); ! = weak. %d weak of %d\n", weak, total);
  return weak > 0;
}
static int cmd_drums(void)
{
  for (int s = 0; s < AG_NSOUNDS; s++) {
    if (!S(s)->kit) continue;
    printf("%s\n", S(s)->name);
    for (int d = 0; d < 16; d++) {
      reset_engine(s); NEV = 0; ev(0.01, E_ON, 9, 0, 36 + d, 0.6f); ev(0.1, E_OFF, 9, 0, 0, 0.5f); play(2.5);
      loud_t r = measure();
      printf("  %-9s M max %6.1f  spk %6.1f  peak %6.1f  rings %.2f s\n", DRUMS[d].name, r.mmax, r.sp_mmax, r.peak, LAST_ON);
    }
  }
  return 0;
}
static double now_s(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + t.tv_nsec * 1e-9; }
static int cmd_cpu(void)
{
  float l[BLK], r[BLK];
  /* the effects alone, then each sound with every voice playing */
  reset_engine(0); ag_prm.space = 1.0f; NEV = 0;
  ag_note_on(1, 0, 60, 0.8f); for (int i = 0; i < 40; i++) { ag_block_begin(BLK); ag_block_voices(0, AG_SPLIT, 0); ag_block_voices(AG_SPLIT, AG_VOICES, 1); ag_block_end(l, r); }
  ag_all_off(1);
  int nb = 2000; double t0 = now_s();
  for (int i = 0; i < nb; i++) { ag_block_begin(BLK); ag_block_voices(0, AG_SPLIT, 0); ag_block_voices(AG_SPLIT, AG_VOICES, 1); ag_block_end(l, r); }
  double fx = (now_s() - t0) / nb * 1e6;
  printf("effects alone (echo and room running): %.1f us a block\n", fx);
  double worst = 0; int wi = 0;
  for (int s = 0; s < AG_NSOUNDS; s++) {
    reset_engine(s);
    int nv = 0;
    for (int t = 0; t < AG_TRACKS && nv < AG_VOICES; t++) {
      for (int k = 0; k < AG_VOICES && nv < AG_VOICES; k++) {
        if (S(s)->mono && k > 0) break;
        ag_note_on((uint32_t)(1 + nv), t, S(s)->kit ? 36 + (k % 16) : 48 + 3 * k, 0.8f);
        ag_note_press((uint32_t)(1 + nv), 0.5f); nv++;
      }
    }
    for (int i = 0; i < 4; i++) { ag_block_begin(BLK); ag_block_voices(0, AG_SPLIT, 0); ag_block_voices(AG_SPLIT, AG_VOICES, 1); ag_block_end(l, r); }
    int on = ag_st.voices;
    nb = 400; t0 = now_s();
    for (int i = 0; i < nb; i++) {
      ag_block_begin(BLK); ag_block_voices(0, AG_SPLIT, 0); ag_block_voices(AG_SPLIT, AG_VOICES, 1); ag_block_end(l, r);
      if (S(s)->kit && (i & 15) == 0) for (int k = 0; k < on; k++) ag_note_on((uint32_t)(100 + i + k), k & 3, 36 + ((i + k) % 16), 0.7f);
    }
    double us = (now_s() - t0) / nb * 1e6, pv = on ? (us - fx) / on : 0;
    if (pv > worst) { worst = pv; wi = s; }
    printf("%-12s %2d voices %7.1f us a block, %5.1f a voice\n", S(s)->name, on, us, pv);
  }
  printf("dearest voice: %s, %.1f us (a block is %.0f us)\n", S(wi)->name, worst, BLK * 1e6 / FS);
  return 0;
}
static int cmd_stress(void)
{
  int bad = 0;
  /* 1: thirty notes over ten voices, every sound in turn on four tracks: no NaN, nothing louder than the ends, all ends */
  for (int s = 0; s < AG_NSOUNDS; s++) {
    reset_engine(s); NEV = 0;
    for (int t = 1; t < AG_TRACKS; t++) ag_prm.tr[t].sound = (s + 7 * t) % AG_NSOUNDS;
    for (int i = 0; i < 30; i++) {
      double t = 0.05 + i * 0.06; uint32_t id = (uint32_t)(10 + i);
      ev(t, E_ON, id, i & 3, 40 + (i * 7) % 40, 0.3f + 0.7f * (float)((i * 5) % 7) / 6.0f);
      ramp(t + 0.01, t + 0.5, E_PRESS, id, 0.0f, (float)(i % 3) * 0.5f);
      ramp(t + 0.01, t + 0.5, E_SLIDE, id, 0.0f, (float)((i % 5) - 2) * 0.5f);
      ramp(t + 0.01, t + 0.5, E_BEND, id, 0.0f, (float)((i % 7) - 3));
      ev(t + 0.7 + 0.1 * (i % 4), E_OFF, id, 0, 0, (float)(i % 3) * 0.5f);
    }
    play(16.0);
    double jump = 0; for (int i = 1; i < OUT_N; i++) { double d = fabs(OL[i] - OL[i - 1]); if (d > jump) jump = d; }
    int f = NAN_N > 0 || LAST_ON > 15.5;
    bad |= f;
    printf("%-12s + %-12s %-12s %-12s voices %2d, ends %5.2f s, largest step %.3f%s\n", S(s)->name, S((s + 7) % AG_NSOUNDS)->name,
           S((s + 14) % AG_NSOUNDS)->name, S((s + 21) % AG_NSOUNDS)->name, VOICES_MAX, LAST_ON, jump, f ? "  <-- check" : "");
  }
  /* 2: the voice limit falls to 3 while ten sound (the app's answer to a hot chip): they let go and nothing breaks */
  reset_engine(21); NEV = 0;
  for (int i = 0; i < 10; i++) ev(0.01 + 0.01 * i, E_ON, (uint32_t)(50 + i), 0, 48 + 2 * i, 0.7f);
  ev(1.0, E_LIMIT, 0, 0, 3, 0); ev(3.0, E_LIMIT, 0, 0, AG_VOICES, 0);
  for (int i = 0; i < 10; i++) ev(4.0, E_OFF, (uint32_t)(50 + i), 0, 0, 0.5f);
  play(9.0);
  printf("limit 10 -> 3 -> 10 on WARM PAD: NaN %d, ends %.2f s\n", NAN_N, LAST_ON); bad |= NAN_N > 0;
  /* 3: a mono lead, legato: three keys held, let go in turn, it goes back to each */
  int lead = -1; for (int s = 0; s < AG_NSOUNDS; s++) if (S(s)->mono && S(s)->cat == CAT_LEAD) { lead = s; break; }
  if (lead >= 0) {
    reset_engine(lead); NEV = 0;
    ev(0.0, E_ON, 1, 0, 60, 0.6f); ev(0.5, E_ON, 2, 0, 64, 0.6f); ev(1.0, E_ON, 3, 0, 67, 0.6f);
    ev(1.5, E_OFF, 3, 0, 0, 0.5f); ev(2.0, E_OFF, 2, 0, 0, 0.5f); ev(2.5, E_OFF, 1, 0, 0, 0.5f);
    play(5.0);
    printf("%s legato 60-64-67 and back: most voices %d (1 = legato), NaN %d, ends %.2f s\n", S(lead)->name, VOICES_MAX, NAN_N, LAST_ON);
    bad |= VOICES_MAX != 1 || NAN_N;
  }
  printf(bad ? "STRESS: problems\n" : "STRESS: ok\n");
  return bad;
}
/* ---------------------------------------------------------------- a sample bank (tools/bank's test bank) --------- */
/* bench bank FILE [WAVDIR]: the bank read through spans of odd sizes (as the FM-1's windows cut it), attached; every
   sample decoded by the engine and compared with tools/bank's own decoder (WAVDIR: agbank.mjs wav, its loop twice); the
   test tone's pitch at four notes; its loop held without a click; each kit pad ends where its sample does; ten sample
   voices bent and slid at once (no NaN), their time; a detach cuts them; a bank with a bad record is refused */
static uint8_t *BK_BUF;
static uint32_t BK_LEN;
static agb_span BK_TS[AGB_SPANS];
static int BK_TN;
static void bank_spans(uint32_t first)                    /* first bytes, then 3840-byte sectors: as app.c cuts the flash */
{
  uint32_t o = 0; BK_TN = 0;
  while (o < BK_LEN && BK_TN < AGB_SPANS) {
    uint32_t n = BK_TN == 0 ? first : 3840u;
    if (n > BK_LEN - o) n = BK_LEN - o;
    BK_TS[BK_TN].p = BK_BUF + o; BK_TS[BK_TN].n = n; BK_TN++; o += n;
  }
}
static int16_t *wav_read(const char *path, uint32_t *n)  /* a mono 16-bit WAV as agbank.mjs writes it */
{
  FILE *f = fopen(path, "rb"); if (!f) return 0;
  uint8_t h[44]; if (fread(h, 1, 44, f) != 44) { fclose(f); return 0; }
  uint32_t bytes = (uint32_t)h[40] | (uint32_t)h[41] << 8 | (uint32_t)h[42] << 16 | (uint32_t)h[43] << 24;
  int16_t *x = malloc(bytes + 2); *n = (uint32_t)(fread(x, 1, bytes, f) / 2); fclose(f);
  return x;
}
static double pitch_of(int from, int to)                  /* the strongest frequency of the last play, frames from..to (Hz) */
{
  int n = 1; while (n * 2 <= to - from && n < 32768) n *= 2;
  static double re[32768], im[32768];
  for (int i = 0; i < n; i++) { double w = 0.5 - 0.5 * cos(2.0 * M_PI * i / n); re[i] = 0.5 * (OL[from + i] + OR_[from + i]) * w; im[i] = 0; }
  fft(re, im, n);
  int kb = 1; double pb = 0;
  for (int k = 2; k < n / 2 - 1; k++) { double pw = re[k] * re[k] + im[k] * im[k]; if (pw > pb) { pb = pw; kb = k; } }
  double a = log(re[kb - 1] * re[kb - 1] + im[kb - 1] * im[kb - 1] + 1e-30), b = log(pb + 1e-30), c = log(re[kb + 1] * re[kb + 1] + im[kb + 1] * im[kb + 1] + 1e-30);
  double d = 0.5 * (a - c) / (a - 2 * b + c);             /* (a Hann window's peak, between its bins) */
  return (kb + d) * FS / n;
}
static int cmd_bank(const char *path, const char *wavdir)
{
  int bad = 0;
  FILE *f = fopen(path, "rb"); if (!f) { perror(path); return 1; }
  fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
  BK_LEN = ((uint32_t)len + 3839u) / 3840u * 3840u + 6000u;
  BK_BUF = malloc(BK_LEN); memset(BK_BUF, 0xFF, BK_LEN);
  if (fread(BK_BUF, 1, (size_t)len, f) != (size_t)len) { fclose(f); return 1; }
  fclose(f);
  bank_spans(6000);
  agb_head h;
  int rc = agb_check(BK_TS, BK_TN, &h, 1);
  reset_engine(0);
  int ns = ag_bank_attach(BK_TS, BK_TN);
  printf("bank %s: %u bytes in %d spans, check %d, %d sounds attached (%s)\n", path, h.total, BK_TN, rc, ns, ag_bank_name());
  if (rc || ns != h.n_sounds) return 1;
  /* 1: the engine's decoder against the tool's, every sample, its loop twice */
  if (wavdir) {
    for (int i = 0; i < h.n_samples; i++) {
      char wp[512]; snprintf(wp, sizeof wp, "%s/sample-%03d.wav", wavdir, i);
      uint32_t wn = 0; int16_t *w = wav_read(wp, &wn);
      if (!w) { printf("  no %s\n", wp); bad = 1; continue; }
      voice tv; memset(&tv, 0, sizeof tv);
      agb_zone z; memset(&z, 0, sizeof z); z.sample = (uint16_t)i; z.root = 60;
      smp_start(&tv, &z); tv.sgain = 1.0f / 32768.0f;
      const agb_sample *m = &BK_SM[i];
      uint32_t want = m->slices * 20u + (m->loop == AGB_NO_LOOP ? 0u : 2u * (m->slices - m->loop) * 20u), diff = 0;
      if (want != wn) { printf("  sample %d: %u samples, the tool's %u\n", i, want, wn); bad = 1; }
      for (uint32_t k = 0; k < want && k < wn; k += 20) {
        uint32_t d0 = tv.sdec; smp_slice(&tv);
        for (uint32_t j = 0; j < 20 && k + j < wn; j++) { int v = (int)lrintf(tv.sbuf[(d0 + j) & 63u] * 32768.0f); if (v != w[k + j]) diff++; }
      }
      printf("  sample %2d: %6u samples at %5u Hz%s: %u differ from the tool's decoder\n", i, want, m->rate,
             m->loop == AGB_NO_LOOP ? ", one-shot" : ", looped", diff);
      bad |= diff != 0;
      free(w);
    }
  }
  int b0 = AG_NSOUNDS;                                    /* the bank's sounds follow the built-in ones */
  /* 2: the test tone in tune (its sends off, so only it is heard) */
  BANK_SND[0].cho = BANK_SND[0].dly = BANK_SND[0].rev = 0;
  static const int NOTES[4] = { 57, 64, 69, 76 };
  for (int q = 0; q < 4; q++) {
    reset_engine(b0); ns = ag_bank_attach(BK_TS, BK_TN); BANK_SND[0].cho = BANK_SND[0].dly = BANK_SND[0].rev = 0;
    NEV = 0; ev(0.0, E_ON, 1, 0, NOTES[q], 0.7f); ev(1.0, E_OFF, 1, 0, 0, 0.5f); play(1.5);
    double hz = pitch_of((int)(0.3 * FS), (int)(0.95 * FS)), want = 440.0 * pow(2.0, (NOTES[q] - 69) / 12.0);
    double cents = 1200.0 * log2(hz / want);
    int ok = fabs(cents) < 3.0 && !NAN_N;
    printf("  %s note %d: %.2f Hz (%+.2f cents)%s\n", ag_sound_name(b0), NOTES[q], hz, cents, ok ? "" : "  <-- check");
    bad |= !ok;
  }
  /* 3: the loop held two seconds: no block's largest step stands out (a click would) */
  reset_engine(b0); ag_bank_attach(BK_TS, BK_TN); BANK_SND[0].cho = BANK_SND[0].dly = BANK_SND[0].rev = 0;
  NEV = 0; ev(0.0, E_ON, 1, 0, 69, 0.7f); ev(2.5, E_OFF, 1, 0, 0, 0.5f); play(3.0);
  {
    double mx[1024]; int nb = 0;
    for (int o = (int)(0.3 * FS); o + BLK <= (int)(2.4 * FS) && nb < 1024; o += BLK, nb++) {
      double m = 0; for (int i = o; i < o + BLK; i++) { double d = fabs(OL[i] - OL[i - 1]); if (d > m) m = d; }
      mx[nb] = m;
    }
    double srt[1024]; memcpy(srt, mx, sizeof(double) * nb);
    for (int i = 1; i < nb; i++) for (int j = i; j > 0 && srt[j] < srt[j - 1]; j--) { double t = srt[j]; srt[j] = srt[j - 1]; srt[j - 1] = t; }
    double med = srt[nb / 2], top = srt[nb - 1];
    int ok = top < 1.25 * med && !NAN_N;
    printf("  the loop held 2 s: largest step %.4f, a block's median %.4f%s\n", top, med, ok ? "" : "  <-- a click?");
    bad |= !ok;
  }
  /* 4: the kit: each pad sounds and ends where its sample ends (its release is long: the sample's end ends it) */
  const ag_sound *kit = SND(b0 + 1);
  for (int i = 0; i < kit->nzones; i++) {
    const agb_zone *z = &BK_Z[kit->zone0 + i];
    const agb_sample *m = &BK_SM[z->sample];
    reset_engine(b0 + 1); ag_bank_attach(BK_TS, BK_TN);
    NEV = 0; ev(0.0, E_ON, 1, 0, z->lokey, 0.8f); ev(0.05, E_OFF, 1, 0, 0, 0.5f); play(3.0);
    loud_t r = measure();
    double len_s = m->slices * 20.0 / m->rate;
    int ok = LAST_ON > len_s - 0.02 && LAST_ON < len_s + 0.05 && !NAN_N && r.peak > -40;
    printf("  %s pad %-8s (key %d): its sample %.3f s, the voice ends at %.3f s, peak %.1f dB%s\n", ag_sound_name(b0 + 1),
           ag_kit_pad(b0 + 1, z->lokey - 36), z->lokey, len_s, LAST_ON, r.peak, ok ? "" : "  <-- check");
    bad |= !ok;
  }
  /* 5: every voice playing a sample, bent, slid and pressed, up to the top of the keyboard: no NaN, they all end */
  reset_engine(b0); ag_bank_attach(BK_TS, BK_TN); NEV = 0;
  for (int i = 0; i < 12; i++) {
    double t = 0.02 + 0.03 * i; uint32_t id = (uint32_t)(20 + i);
    ev(t, E_ON, id, i & 1 ? 3 : 0, i & 1 ? 36 + (i % 16) : 30 + 8 * i, 0.4f + 0.05f * (float)i);
    ramp(t + 0.01, t + 0.6, E_BEND, id, 0.0f, (float)((i % 5) - 2) * 12.0f);
    ramp(t + 0.01, t + 0.6, E_SLIDE, id, -1.0f, 1.0f); ramp(t + 0.01, t + 0.6, E_PRESS, id, 0.0f, 1.0f);
    ev(t + 0.9, E_OFF, id, 0, 0, 0.5f);
  }
  ag_prm.tr[3].sound = b0 + 1;
  play(6.0);
  printf("  12 notes on 10 voices, bent +-24, slid, pressed, up to key 118: most voices %d, NaN %d, ends %.2f s\n", VOICES_MAX, NAN_N, LAST_ON);
  bad |= NAN_N > 0 || LAST_ON > 5.5;
  /* 6: the time a sample voice takes (this machine), against the built-in WARM PAD's */
  {
    float l[BLK], r[BLK];
    double us[2];
    for (int w = 0; w < 2; w++) {
      reset_engine(w ? 21 : b0); ag_bank_attach(BK_TS, BK_TN);
      for (int i = 0; i < AG_VOICES; i++) { ag_note_on((uint32_t)(1 + i), 0, 48 + 3 * i, 0.8f); ag_note_press((uint32_t)(1 + i), 0.5f); }
      for (int i = 0; i < 4; i++) { ag_block_begin(BLK); ag_block_voices(0, AG_SPLIT, 0); ag_block_voices(AG_SPLIT, AG_VOICES, 1); ag_block_end(l, r); }
      double t0 = now_s(); int nb = 400;
      for (int i = 0; i < nb; i++) { ag_block_begin(BLK); ag_block_voices(0, AG_SPLIT, 0); ag_block_voices(AG_SPLIT, AG_VOICES, 1); ag_block_end(l, r); }
      us[w] = (now_s() - t0) / nb * 1e6;
    }
    printf("  ten voices: %s %.1f us a block, WARM PAD %.1f us (this machine)\n", ag_sound_name(b0), us[0], us[1]);
  }
  /* 7: a detach while they play: the next block cuts them, and the engine is idle again */
  reset_engine(b0); ag_bank_attach(BK_TS, BK_TN);
  {
    float l[BLK], r[BLK];
    for (int i = 0; i < 4; i++) ag_note_on((uint32_t)(1 + i), 0, 60 + i, 0.8f);
    ag_block_begin(BLK); ag_block_voices(0, AG_SPLIT, 0); ag_block_voices(AG_SPLIT, AG_VOICES, 1); ag_block_end(l, r);
    int before = ag_smp_voices(); ag_bank_detach(); int idle0 = ag_bank_idle();
    ag_block_begin(BLK); ag_block_voices(0, AG_SPLIT, 0); ag_block_voices(AG_SPLIT, AG_VOICES, 1); ag_block_end(l, r);
    int ok = before == 4 && !idle0 && ag_bank_idle() && ag_smp_voices() == 0 && ag_bank_sounds() == 0 && ag_sound_count() == AG_NSOUNDS;
    printf("  detach: %d sample voices, idle %d then %d, %d left, %d sounds%s\n", before, idle0, ag_bank_idle(), ag_smp_voices(), ag_sound_count(), ok ? "" : "  <-- check");
    bad |= !ok;
  }
  /* 8: a bank whose sample record is wrong (its loop past its end), its CRCs made right: refused; a byte changed: refused */
  {
    uint8_t *cp = malloc(BK_LEN); memcpy(cp, BK_BUF, BK_LEN);
    uint32_t so = AGB_HEAD + (uint32_t)h.n_sounds * AGB_SOUND + (uint32_t)h.n_zones * AGB_ZONE;   /* the first sample record */
    agb_sample sm; memcpy(&sm, cp + so, sizeof sm); sm.loop = sm.slices + 5u; memcpy(cp + so, &sm, sizeof sm);
    agb_head hh; memcpy(&hh, cp, sizeof hh);
    hh.crc = agb_crc32(0, cp + AGB_HEAD, hh.total - AGB_HEAD); hh.hcrc = agb_crc32(0, (const uint8_t *)&hh, 60); memcpy(cp, &hh, sizeof hh);
    uint8_t *keep = BK_BUF; BK_BUF = cp; bank_spans(6000);
    reset_engine(0);
    int c1 = agb_check(BK_TS, BK_TN, &hh, 1), a1 = ag_bank_attach(BK_TS, BK_TN);
    cp[h.total - 3] ^= 0x10;                              /* (now its CRC is wrong too) */
    int c2 = agb_check(BK_TS, BK_TN, &hh, 1);
    BK_BUF = keep; bank_spans(6000); free(cp);
    int ok = c1 == 0 && a1 == 0 && c2 == 8;
    printf("  a sample's loop past its end: check %d, attach %d sounds; a byte changed: check %d%s\n", c1, a1, c2, ok ? "" : "  <-- check");
    bad |= !ok;
  }
  printf(bad ? "BANK: problems\n" : "BANK: ok\n");
  return bad;
}

static void wav_write(const char *path)
{
  FILE *f = fopen(path, "wb"); if (!f) { perror(path); return; }
  uint32_t n = (uint32_t)OUT_N, bytes = n * 4, v;
  fwrite("RIFF", 1, 4, f); v = 36 + bytes; fwrite(&v, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
  v = 16; fwrite(&v, 4, 1, f); uint16_t h[2] = { 1, 2 }; fwrite(h, 2, 2, f); v = FS; fwrite(&v, 4, 1, f); v = FS * 4; fwrite(&v, 4, 1, f);
  h[0] = 4; h[1] = 16; fwrite(h, 2, 2, f); fwrite("data", 1, 4, f); fwrite(&bytes, 4, 1, f);
  for (uint32_t i = 0; i < n; i++) { int16_t s[2] = { (int16_t)lrintf(OL[i] * 32767.0f), (int16_t)lrintf(OR_[i] * 32767.0f) }; fwrite(s, 2, 2, f); }
  fclose(f);
}
static int cmd_wav(const char *dir)
{
  char p[512];
  for (int s = 0; s < AG_NSOUNDS; s++) {
    reset_engine(s); phrase_note(s); play(phrase_len(s) + 1.0);
    snprintf(p, sizeof p, "%s/%02d_%s.wav", dir, s, S(s)->name);
    for (char *c = p + strlen(dir) + 1; *c; c++) if (*c == ' ') *c = '_';
    wav_write(p);
  }
  return 0;
}

/* ---------------------------------------------------------------- the FX pad ------------------------------------ */
/* A band at 110 for the effects to work on: keys arpeggiated (track 1), a bass (2), a pad (3), a groove (4) */
static void fx_band(double len)
{
  static const int ROOT[4] = { 45, 41, 48, 43 }, KEYS[4][3] = { { 57, 60, 64 }, { 53, 57, 60 }, { 60, 64, 67 }, { 55, 59, 62 } };
  double b = 60.0 / 110.0;
  uint32_t id = 1000;
  NEV = 0;
  for (int bar = 0; bar * 4 * b < len; bar++) {
    int c = bar & 3; double t0 = 0.02 + bar * 4 * b;
    for (int i = 0; i < 3; i++) { ev(t0, E_ON, id, 2, KEYS[c][i], 0.45f); ev(t0 + 4 * b - 0.05, E_OFF, id, 0, 0, 0.5f); id++; }
    for (int e = 0; e < 8; e++) {
      double t = t0 + e * b / 2;
      if (t > len) break;
      ev(t, E_ON, id, 0, KEYS[c][e % 3] + 12 * (e >= 4), 0.5f); ev(t + b / 2 - 0.03, E_OFF, id, 0, 0, 0.5f); id++;
      if (!(e & 1)) { ev(t, E_ON, id, 1, ROOT[c], 0.6f); ev(t + b - 0.05, E_OFF, id, 0, 0, 0.5f); id++; }
      ev(t, E_ON, id, 3, 42, e & 1 ? 0.35f : 0.5f); ev(t + 0.05, E_OFF, id, 0, 0, 0.5f); id++;
      if (e == 0 || e == 4) { ev(t, E_ON, id, 3, 36, 0.65f); ev(t + 0.1, E_OFF, id, 0, 0, 0.5f); id++; }
      if (e == 2 || e == 6) { ev(t, E_ON, id, 3, 38, 0.6f); ev(t + 0.1, E_OFF, id, 0, 0, 0.5f); id++; }
    }
  }
}
static void fx_reset_band(void)
{
  static const int SND[4] = { 0, 10, 21, 28 };
  reset_engine(0);
  for (int t = 0; t < AG_TRACKS; t++) ag_prm.tr[t].sound = SND[t];
  ag_prm.tempo = 110.0f;
  for (int i = 0; i < 4; i++) ag_block_begin(BLK);
}
static float *FXA_L, *FXA_R;                               /* the band without the effect */
static double fx_energy(const float *l, const float *r, double t0, double t1)
{
  int a = (int)(t0 * FS), b = (int)(t1 * FS); if (b > OUT_N) b = OUT_N; if (a < 0) a = 0;
  double e = 0; for (int i = a; i < b; i++) e += (double)l[i] * l[i] + (double)r[i] * r[i];
  return e / (b > a ? b - a : 1);
}
static double fx_diff(const float *al, const float *ar, double t0, double t1)   /* the last play minus another, its energy */
{
  int a = (int)(t0 * FS), b = (int)(t1 * FS); if (b > OUT_N) b = OUT_N; if (a < 0) a = 0;
  double e = 0; for (int i = a; i < b; i++) { double x = OL[i] - al[i], y = OR_[i] - ar[i]; e += x * x + y * y; }
  return e / (b > a ? b - a : 1);
}
static double db(double e) { return e > 1e-30 ? 10.0 * log10(e) : -300.0; }
static double fx_lufs(const float *l, const float *r, double t0, double t1)
{
  double ig, mm; int a = (int)(t0 * FS), b = (int)(t1 * FS); if (b > OUT_N) b = OUT_N;
  loudness_run(l + a, r + a, b - a, 0, &ig, &mm); return ig;
}
#define FX_ON 2.0
#define FX_OFF 5.0
#define FX_LEN 19.5
/* the band with slot 0 holding effect k, macros x y z, touched FX_ON..FX_OFF */
static void fx_take(int k, float x, float y, float z, float press)
{
  fx_reset_band(); fx_band(FX_LEN);
  ag_prm.fx[0].kind = k; ag_prm.fx[0].x = x; ag_prm.fx[0].y = y; ag_prm.fx[0].z = z; ag_prm.fx[0].latch = 0;
  ev(FX_ON, E_FX, 0, 0, 0, 1.0f + press); ev(FX_OFF, E_FX, 0, 0, 0, 0.0f);
  play(FX_LEN);
}
static int cmd_fx(const char *wavdir)
{
  int bad = 0;
  FXA_L = malloc(sizeof(float) * MAXS); FXA_R = malloc(sizeof(float) * MAXS);
  fx_reset_band(); fx_band(FX_LEN); play(FX_LEN);
  memcpy(FXA_L, OL, sizeof(float) * OUT_N); memcpy(FXA_R, OR_, sizeof(float) * OUT_N);
  double ea = fx_energy(FXA_L, FXA_R, FX_ON + 0.3, FX_OFF + 0.6), la = fx_lufs(FXA_L, FXA_R, FX_ON + 0.3, FX_OFF);
  printf("the band alone: %.1f LUFS over the touch, NaN %d\n", la, NAN_N);
  printf("%-13s %7s %6s %6s %6s %6s %7s %7s %5s %4s\n", "effect", "heard", "dLU", "X", "Y", "Z", "ends", "after", "busy", "NaN");
  for (int k = 0; k < FX_N; k++) {
    ag_fx_slot d; ag_fx_default(0, &d);
    float x = 0.5f, y = 0.5f, z = 0.3f;
    for (int i = 0; i < AG_FX_SLOTS; i++) { ag_fx_default(i, &d); if (d.kind == k) { x = d.x; y = d.y; z = d.z; } }
    fx_take(k, x, y, z, 0.0f);
    int nan = NAN_N, busy = ag_st.fx_busy;
    double tail = FXR[k].tail > 0 ? FXR[k].tail : FXR[k].rel;
    if (k == FX_VARIVERB) tail += 1.5;                     /* (the hold, then the room glides back for 1.5 s) */
    double heard = db(fx_diff(FXA_L, FXA_R, FX_ON + 0.3, FX_OFF + 0.6) / ea);
    double dlu = fx_lufs(OL, OR_, FX_ON + 0.3, FX_OFF) - la;
    double during = fx_diff(FXA_L, FXA_R, FX_ON + 0.3, FX_OFF + 0.6);
    double t_end = FX_OFF + tail + 0.6, after = db(fx_diff(FXA_L, FXA_R, t_end, t_end + 1.0) / (during > 1e-30 ? during : 1e-30));
    /* when it let go: the first 50 ms window after which the difference stays 60 dB under its level while touched */
    double ends = -1;
    for (double t = FX_LEN - 0.05; t > FX_OFF; t -= 0.05) if (db(fx_diff(FXA_L, FXA_R, t, t + 0.05) / during) > -60.0) { ends = t + 0.05 - FX_OFF; break; }
    if (wavdir) { char pth[512]; snprintf(pth, sizeof pth, "%s/fx_%02d_%s.wav", wavdir, k, FXR[k].name); for (char *c = pth + strlen(wavdir) + 1; *c; c++) if (*c == ' ' || *c == '&' || *c == '/') *c = '_'; wav_write(pth); }
    /* each macro, low and high, against each other: the waveforms must differ (-26 dB of the band's energy or more) */
    double mac[3];
    for (int m = 0; m < 3; m++) {
      float v[3] = { x, y, z };
      v[m] = 0.1f; fx_take(k, v[0], v[1], v[2], 0.0f);
      float *lo_l = malloc(sizeof(float) * OUT_N), *lo_r = malloc(sizeof(float) * OUT_N);
      memcpy(lo_l, OL, sizeof(float) * OUT_N); memcpy(lo_r, OR_, sizeof(float) * OUT_N);
      v[m] = 0.9f; fx_take(k, v[0], v[1], v[2], 0.0f);
      mac[m] = db(fx_diff(lo_l, lo_r, FX_ON + 0.3, FX_OFF + 0.6) / ea);
      free(lo_l); free(lo_r);
    }
    int flag = nan || busy || heard < -24.0 || dlu > 6.0 || dlu < -18.0 || after > -50.0 || mac[0] < -26.0 || mac[1] < -26.0 || mac[2] < -26.0;
    bad |= flag;
    printf("%-13s %6.1fdB %+6.1f %6.1f %6.1f %6.1f %6.2fs %6.1fdB %5d %4d%s\n", FXR[k].name, heard, dlu, mac[0], mac[1], mac[2], ends, after, busy, nan, flag ? "  <-- check" : "");
  }
  printf("heard: what the effect changes, against the band (dB); dLU: its loudness while touched; X Y Z: each macro low against\n"
         "high (dB of the band); ends: when the difference falls 60 dB under its level while touched, after the lift; after:\n"
         "the difference past its tail; busy: processors running at the end\n");
  /* a tap shorter than a block still opens it; a latch holds it without a touch; ag_fx_off(1) silences everything */
  fx_reset_band(); fx_band(6.0); ag_prm.fx[0].kind = FX_DUB;
  ev(1.0, E_FX, 0, 0, 0, 1.0f); ev(1.0005, E_FX, 0, 0, 0, 0.0f); ev(2.0, E_FX, 0, 0, 0, 1.0f); ev(2.06, E_FX, 0, 0, 0, 0.0f); play(4.0);
  double tap = db(fx_diff(FXA_L, FXA_R, 1.0, 2.0) / ea), tap2 = db(fx_diff(FXA_L, FXA_R, 2.0, 4.0) / ea);
  printf("taps on DUB DELAY: 0.5 ms (inside a block) heard %.1f dB, 60 ms %.1f dB%s\n", tap, tap2, tap < -200.0 || tap2 < -30.0 ? "  <-- check" : "");
  bad |= tap < -200.0 || tap2 < -30.0;
  fx_reset_band(); fx_band(6.0); ag_prm.fx[1].kind = FX_LOWPASS; ag_prm.fx[1].x = 0.2f;
  ev(1.0, E_FXLATCH, 0, 1, 1, 0); ev(3.0, E_FXLATCH, 0, 1, 0, 0); play(4.0);
  double lat = db(fx_diff(FXA_L, FXA_R, 1.3, 3.0) / ea), unl = db(fx_diff(FXA_L, FXA_R, 3.2, 4.0) / ea);
  printf("LOW-PASS latched 1..3 s: heard %.1f dB, after %.1f dB (the output's DC blocker forgets slowly)%s\n", lat, unl, lat < -24.0 || unl > -60.0 ? "  <-- check" : "");
  bad |= lat < -24.0 || unl > -60.0;
  {   /* (0.8) a finger's pressure on the pad's FX screen (ag_prm.fx[s].press, the main loop's) is a touch's own: the same
         sound as a touch pressed as hard, and heard against one not pressed */
    float *pl = malloc(sizeof(float) * MAXS), *pr = malloc(sizeof(float) * MAXS);
    fx_take(FX_HARD, 0.45f, 0.65f, 0.3f, 0.7f);
    memcpy(pl, OL, sizeof(float) * OUT_N); memcpy(pr, OR_, sizeof(float) * OUT_N);
    fx_reset_band(); fx_band(FX_LEN);
    ag_prm.fx[0].kind = FX_HARD; ag_prm.fx[0].x = 0.45f; ag_prm.fx[0].y = 0.65f; ag_prm.fx[0].z = 0.3f; ag_prm.fx[0].latch = 0;
    ag_prm.fx[0].press = 0.7f;
    ev(FX_ON, E_FX, 0, 0, 0, 1.0f); ev(FX_OFF, E_FX, 0, 0, 0, 0.0f);
    play(FX_LEN);
    ag_prm.fx[0].press = 0.0f;
    double same = db(fx_diff(pl, pr, 0.0, FX_LEN) / ea);
    fx_take(FX_HARD, 0.45f, 0.65f, 0.3f, 0.0f);
    double moved = db(fx_diff(pl, pr, FX_ON + 0.3, FX_OFF) / ea);
    printf("HARD DRIVE pressed 70 %% on the pad: against a touch pressed as hard %.1f dB, against one not pressed %.1f dB%s\n",
           same, moved, same > -120.0 || moved < -30.0 ? "  <-- check" : "");
    bad |= same > -120.0 || moved < -30.0;
    free(pl); free(pr);
  }
  fx_reset_band(); fx_band(6.0); ag_prm.fx[4].kind = FX_DUB; ag_prm.fx[6].kind = FX_VARIVERB;
  ev(1.0, E_FX, 0, 4, 0, 1.0f); ev(1.0, E_FX, 0, 6, 0, 1.0f); ev(2.0, E_FXOFF, 0, 0, 1, 0); play(2.1);
  printf("DUB DELAY + VARIVERB, then everything off: processors running after %d%s\n", ag_st.fx_busy, ag_st.fx_busy ? "  <-- check" : ""); bad |= ag_st.fx_busy != 0;
  printf(bad ? "FX: problems\n" : "FX: ok\n");
  return bad;
}
static int cmd_fxcpu(void)
{
  float l[BLK], r[BLK];
  double base = 0;
  for (int run = -1; run <= FX_N; run++) {                 /* -1: none; FX_N: one of each processor at once */
    fx_reset_band(); fx_band(12.0);
    qsort(EV, NEV, sizeof EV[0], ev_cmp);
    if (run >= 0 && run < FX_N) { ag_prm.fx[0].kind = run; ag_fx_touch(0, 1, 0.5f); }
    if (run == FX_N) { static const int K[5] = { FX_HARD, FX_LOWHIGH, FX_EMULSION, FX_FRAGMENTS, FX_VARIVERB }; for (int i = 0; i < 5; i++) { ag_prm.fx[i].kind = K[i]; ag_fx_touch(i, 1, 0.5f); } }
    int e = 0, nb = 1500; double tt = 0;
    for (int b = 0; b < nb; b++) {
      int o = b * BLK;
      while (e < NEV && EV[e].at < o + BLK) { ev_t *x = &EV[e++]; if (x->kind == E_ON) ag_note_on(x->id, x->track, x->note, x->v); else if (x->kind == E_OFF) ag_note_off(x->id, x->v); }
      ag_block_begin(BLK); ag_block_voices(0, AG_SPLIT, 0); ag_block_voices(AG_SPLIT, AG_VOICES, 1);
      double t0 = now_s(); ag_block_end(l, r); tt += now_s() - t0;
    }
    double us = tt / nb * 1e6;
    if (run < 0) { base = us; printf("the effects stage (chorus, echo, room) under the band: %.2f us a block\n", us); }
    else printf("%-13s + %5.2f us a block\n", run < FX_N ? FXR[run].name : "ONE OF EACH", us - base);
  }
  return 0;
}
static int cmd_fxstress(void)
{
  int bad = 0;
  fx_reset_band(); fx_band(30.0);
  uint32_t rs = 12345;
  for (double t = 0.5; t < 28.0; t += 0.07) {
    rs = rs * 1664525u + 1013904223u; int slot = (int)(rs >> 29) % AG_FX_SLOTS;
    rs = rs * 1664525u + 1013904223u; int what = (int)(rs >> 28);
    rs = rs * 1664525u + 1013904223u; float v = (float)(rs >> 8) / 16777216.0f;
    if (what < 6) ev(t, E_FX, 0, slot, 0, 1.0f + v);
    else if (what < 11) ev(t, E_FX, 0, slot, 0, 0.0f);
    else if (what < 13) ev(t, E_FXMAC, 0, slot, (int)(v * 2.99f), (float)((rs >> 3) & 1023) / 1023.0f);
    else if (what < 14) ev(t, E_FXKIND, 0, slot, (int)(v * (FX_N - 0.01f)), 0);
    else ev(t, E_FXLATCH, 0, slot, v < 0.5f, 0);
  }
  for (int i = 0; i < AG_FX_SLOTS; i++) { ev(28.0, E_FX, 0, i, 0, 0.0f); ev(28.0, E_FXLATCH, 0, i, 0, 0); }
  /* (play holds 20 s at most: two halves, the second straight on) */
  play(20.0);
  int nan1 = NAN_N; double pk = 0; for (int i = 0; i < OUT_N; i++) { double a = fabs(OL[i]); if (a > pk) pk = a; }
  for (int i = 0; i < NEV; i++) EV[i].at -= 20 * FS;
  play(18.0);
  int nan2 = NAN_N;
  printf("thirty seconds of touches, latches, macros and changes on seven slots: NaN %d, peak %.3f, processors running at the end %d\n", nan1 + nan2, pk, ag_st.fx_busy);
  bad = nan1 + nan2 > 0 || ag_st.fx_busy != 0;
  printf(bad ? "FXSTRESS: problems\n" : "FXSTRESS: ok\n");
  return bad;
}

int main(int argc, char **argv)
{
  const char *c = argc > 1 ? argv[1] : "sounds";
  if (!strcmp(c, "sounds")) return cmd_sounds();
  if (!strcmp(c, "gains")) return cmd_gains(argc > 2 ? atof(argv[2]) : -16.0);
  if (!strcmp(c, "dims")) return cmd_dims();
  if (!strcmp(c, "drums")) return cmd_drums();
  if (!strcmp(c, "cpu")) return cmd_cpu();
  if (!strcmp(c, "stress")) return cmd_stress();
  if (!strcmp(c, "wav") && argc > 2) return cmd_wav(argv[2]);
  if (!strcmp(c, "bank") && argc > 2) return cmd_bank(argv[2], argc > 3 ? argv[3] : 0);
  if (!strcmp(c, "fx")) return cmd_fx(argc > 2 ? argv[2] : 0);
  if (!strcmp(c, "fxcpu")) return cmd_fxcpu();
  if (!strcmp(c, "fxstress")) return cmd_fxstress();
  fprintf(stderr, "bench sounds | gains TARGET | dims | drums | cpu | stress | wav DIR | bank FILE [WAVDIR] | fx [WAVDIR] | fxcpu | fxstress\n");
  return 2;
}
