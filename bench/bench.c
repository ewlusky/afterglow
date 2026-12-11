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
enum { E_ON, E_OFF, E_PRESS, E_SLIDE, E_BEND, E_SPACE, E_MACRO, E_LIMIT };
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
  fprintf(stderr, "bench sounds | gains TARGET | dims | drums | cpu | stress | wav DIR\n");
  return 2;
}
