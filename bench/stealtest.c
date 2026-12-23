/* AFTERGLOW – a note that gives way to another: what is heard of it, with voices kept back (AG_SPARE). Not part of the
 * firmware.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *   cc -O2 -ffp-contract=off -std=c99 -include apple/Core/glow_build.h -I app -o build/stealtest bench/stealtest.c app/ag_bank.c -lm && build/stealtest
 *     (as the native apps build the engine: 24 voices, a person's sounds in slots; -DAG_SPARE alone gives the FM-1's
 *     ten voices and its sounds, which the checks hold for as well. `sh build.sh check` runs both.)
 *   build/stealtest raw     a passage in which notes take each other's voices with none kept back, as 32-bit floats:
 *                           the same from a build without AG_SPARE (-DSTEAL_PLAIN beside the apps' flags)
 *   build/stealtest list    every sound's numbers, with none kept back and with one
 *   build/stealtest hear DIR  the same notes twice as sound files, for an ear to judge what the numbers say:
 *                           DIR/note-gives-way-before.wav (none kept back) and -after.wav (four). First a quick bass
 *                           line on SUB PRESS, each note struck while the one before rings out; then WARM PAD, a chord
 *                           of four held on four voices and four more notes, each taking the place of a held one.
 *                           -both.wav has each passage as it was and then as it is, one after the other.
 *                           With the room as an app has it. The engine's own sounds: nobody's samples.
 *   build/stealtest storm FROM COUNT  the storm of keys (check 12) from other seeds than the check's own twelve: every
 *                           passage that breaks one of its rules, and how many did
 * The measure is the largest step between two frames of the output. A held note that is cut off in one frame makes
 * the output jump by what its wave was worth at that moment, which a smooth sound never does by itself: a click. The
 * step at the moment one note gives way is held against the largest steps the two notes make alone.
 * Who gives way first (a note let go before a held one) and that the one giving way ends in a time of its own while the
 * new one starts at once is how Vital and the Surge team's voice manager do it (noisier-handoff
 * lib/cards/voice-manager.md).
 * The pass marks were set before the engine was first measured with voices kept back (23 Dec 2026): the step no more
 * than one and a half times what the two notes make alone; the note that gave way over within 40 ms, a drum within
 * 60 ms; never more voices sounding on than the limit less those kept back. Measured that day with none kept back:
 * WARM PAD 8.2 times, STRINGS 4.9, FM BASS 2.7 and VOX 2.1 times what the two notes make alone, and SUB PRESS 7.7
 * times when it is struck again while its note before rings out (`list`).
 * The time the note that gives way takes (4 ms to a third, as a voice over the limit) was held against longer ones
 * by a second measure, the energy above 4 kHz around the moment: on WARM PAD, which has next to nothing up there, it
 * is 44 dB under the cut's and 85 dB under the pad's own level, and above 1 kHz under the pad's own harmonics. Longer
 * (Vital takes 50 ms) would be gentler, not cleaner, and holds a kept-back voice longer.
 * bench/stealmut.py is the test of this test: mistakes put into a copy of the engine, each of which must fail here. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#ifdef STEAL_PLAIN
#undef AG_SPARE
#endif
#include "../app/ag_engine.c"

#define FS 48000
#define BLK 256
#define MAXN (FS * 5)
static float OL[MAXN + BLK], OR_[MAXN + BLK];
static int fails;
static void check(int ok, const char *what) { if (!ok) fails++; printf("%s %s\n", ok ? "ok  " : "FAIL", what); }

/* ---- a score: events at frames ------------------------------------------------------------------------------------ */
enum { E_ON, E_OFF, E_PRESS, E_SLIDE, E_BEND };
typedef struct { int at, kind; uint32_t id; int track, note; float v; } ev_t;
static ev_t EV[1024];
static int NEV;
static void ev(double t, int kind, uint32_t id, int track, int note, float v)
{
  if (NEV >= 1024) { fprintf(stderr, "score full\n"); exit(2); }
  ev_t *e = &EV[NEV++]; e->at = (int)(t * FS); e->kind = kind; e->id = id; e->track = track; e->note = note; e->v = v;
}
static int ev_cmp(const void *a, const void *b) { const ev_t *x = a, *y = b; return x->at != y->at ? x->at - y->at : (int)(x - y); }

#ifdef AG_PCM
/* ---- (the apps' build) made-up sounds in slots, as a person's pack gives them: a looped sample with a long release, a
   kit of one-shots that ring for a second, and (AG_SYNTH_SLOTS) a synth voice whose two releases are over on time.
   Sines and a scramble, as every test sound here: nobody's samples. Slot k is sound AG_NSOUNDS + k. */
#define M_PAD  (AG_NSOUNDS + 0)
#define M_KIT  (AG_NSOUNDS + 1)
#define M_SYN  (AG_NSOUNDS + 2)
#define M_ONE  (AG_NSOUNDS + 3)
#define M_LOOP 4800                                        /* 25 periods of 192 frames: the loop closes on itself */
#define M_SHOT 48000
static int16_t MW_PAD[M_LOOP], MW_SHOT[4][M_SHOT];
static void made_slots(void)
{
  static int filled;
  if (!filled) {
    filled = 1;
    for (int i = 0; i < M_LOOP; i++) {
      double x = 6.283185307179586 * (double)i / 192.0;
      MW_PAD[i] = (int16_t)(9000.0 * (sin(x) + 0.5 * sin(2 * x + 1.0) + 0.25 * sin(3 * x + 2.0)));
    }
    uint32_t h = 0x1234567u;
    for (int k = 0; k < 4; k++) for (int i = 0; i < M_SHOT; i++) {
      h = h * 1664525u + 1013904223u;
      double env = exp(-(double)i / 14000.0), x = 6.283185307179586 * (double)i * (110.0 * (k + 1)) / FS;
      MW_SHOT[k][i] = (int16_t)(env * (14000.0 * sin(x) + (k & 1 ? 3000.0 : 600.0) * ((double)(h >> 16) / 32768.0 - 1.0)));
    }
  }
  agb_sound b; agb_zone z[16]; ag_pcm m[4];
  memset(&b, 0, sizeof b); memset(z, 0, sizeof z); memset(m, 0, sizeof m);
  strcpy(b.name, "MADE PAD"); b.cat = CAT_PAD; b.ftype = F_LP; b.cut = 132; b.a = 0.01f; b.d = 1.0f; b.s = 1.0f; b.r = 1.5f;
  b.a2 = 0.01f; b.d2 = 1.0f; b.r2 = 1.0f; b.gain = 1.0f;
  z[0].lokey = 0; z[0].hikey = 127; z[0].root = 59; z[0].lovel = 0; z[0].hivel = 127; z[0].sample = 0;
  m[0].p = MW_PAD; m[0].frames = M_LOOP; m[0].rate = FS; m[0].ls = 0; m[0].le = M_LOOP; m[0].ch = 1;
  if (!ag_pcm_slot(0, &b, z, 1, m, 1)) { fprintf(stderr, "stealtest: the made-up pad is refused\n"); exit(2); }
  strcpy(b.name, "MADE KIT"); b.cat = CAT_DRUMS; b.kit = 1;
  for (int i = 0; i < 16; i++) { z[i] = z[0]; z[i].lokey = z[i].hikey = z[i].root = (uint8_t)(36 + i); z[i].sample = (uint16_t)(i & 3); }
  for (int k = 0; k < 4; k++) { m[k].p = MW_SHOT[k]; m[k].frames = M_SHOT; m[k].rate = FS; m[k].ls = m[k].le = 0; m[k].ch = 1; }
  if (!ag_pcm_slot(1, &b, z, 16, m, 4)) { fprintf(stderr, "stealtest: the made-up kit is refused\n"); exit(2); }
#ifdef AG_SYNTH_SLOTS
  agb_synth o; memset(&o, 0, sizeof o);
  strcpy(b.name, "MADE SYNTH"); b.cat = CAT_PAD; b.kit = 0; b.ftype = F_LP; b.cut = 66; b.res = 0.2f; b.r = 3.0f;
  b.s2 = 1.0f; b.r2 = 3.0f; b.e2cut = 40.0f;               /* (envelope 2 holds the filter open) */
  o.wa = W_TRI; o.wb = W_NONE; o.rel = 64; o.rel2 = 64;     /* (64: both releases a straight line, over on time. A
                                                              smooth wave: on a saw a cut does not show in the steps) */
  if (!ag_pcm_slot_synth(2, &b, &o)) { fprintf(stderr, "stealtest: the made-up synth voice is refused\n"); exit(2); }
  strcpy(b.name, "MADE ONE"); b.mono = 1; b.a = 0.4f; b.r = 0.6f; b.r2 = 0.6f; b.e2cut = 0;   /* one voice, and slow
                                                              to come: none of the engine's own one-voice sounds is,
                                                              so only here does it show where a note struck again
                                                              starts from */
  o.rel = 0; o.rel2 = 0;
  if (!ag_pcm_slot_synth(3, &b, &o)) { fprintf(stderr, "stealtest: the made-up one-voice sound is refused\n"); exit(2); }
#endif
}
#endif
static float room;                                         /* ag_prm.space of a passage: 0 but where it is to be heard */
static void start(int sound, int limit, int spare)
{
  ag_engine_init((float)FS);
#ifdef AG_PCM
  made_slots();
#endif
  memset(BUS, 0, sizeof BUS); memset(cho_buf, 0, sizeof cho_buf); memset(ec_buf, 0, sizeof ec_buf); memset(rv_buf, 0, sizeof rv_buf);
  memset(ap_buf, 0, sizeof ap_buf); memset(rv_lp, 0, sizeof rv_lp); memset(ec_lp, 0, sizeof ec_lp);
  cho_w = 0; cho_live = 0; ec_w = 0; ec_quiet = AG_ECHO_N; rv_quiet = AG_ROOM_N; ec_z = rv_z = 0;
  ec_prev[0] = ec_prev[1] = rv_prev[0] = rv_prev[1] = 0;
  for (int i = 0; i < RVN; i++) rv_pos[i] = 0;
  ap_pos[0] = ap_pos[1] = 0; v_age = 0;
  for (int t = 0; t < AG_TRACKS; t++) ag_prm.tr[t].sound = sound;
  ag_prm.space = room;                                     /* (none where a step is measured) */
  ag_voice_limit = limit;
#ifdef AG_SPARE
  ag_prm.spare = spare;
#else
  (void)spare;
#endif
  for (int i = 0; i < 4; i++) ag_block_begin(BLK);         /* the knobs settle */
}
static int sounding(void) { int k = 0; for (int i = 0; i < AG_VOICES; i++) k += V[i].on != 0; return k; }
static int sounding_on(void)                               /* those that sound on: not the ones on their way out */
{
  int k = 0;
  for (int i = 0; i < AG_VOICES; i++) {
#ifdef AG_SPARE
    k += V[i].on && !V[i].leave;
#else
    k += V[i].on != 0;
#endif
  }
  return k;
}
static int has_note(uint32_t id) { for (int i = 0; i < AG_VOICES; i++) if (V[i].on && V[i].id == id) return 1; return 0; }

/* voices that answer to the same key as another (a key has one voice, or none) */
static int twins(void)
{
  int k = 0;
  for (int i = 0; i < AG_VOICES; i++) for (int j = i + 1; j < AG_VOICES; j++) k += V[i].on && V[j].on && V[i].id && V[i].id == V[j].id;
  return k;
}
/* tracks on which a sound with one voice has more than one that sounds on (one on its way out is not counted) */
static int mono_more(void)
{
  int k = 0;
  for (int t = 0; t < AG_TRACKS; t++) {
    int n = 0;
    for (int i = 0; i < AG_VOICES; i++) {
      if (!V[i].on || !V[i].mono || V[i].track != t) continue;
#ifdef AG_SPARE
      if (V[i].leave) continue;
#endif
      n++;
    }
    k += n > 1;
  }
  return k;
}
static int held_now(void) { int k = 0; for (int i = 0; i < AG_VOICES; i++) k += V[i].on && V[i].gate; return k; }

/* what a passage showed: the most voices at once, the most that sounded on, notes that had no voice when struck, bad
   numbers; when no more than `settle` voices sounded for the last time before the end (frames; -1 never); blocks at
   whose start two voices answered to one key (twins), or a sound with one voice had two that sounded on (mono2);
   unheard_many: the notes without a voice that were not a one-voice sound's (of two keys struck in one block such a
   sound's voice has gone on to the second: the first has none, and nothing is wrong) */
typedef struct { int most, most_on, unheard, nan, settled, twins, mono2, unheard_many; } seen_t;
static seen_t play(double secs, int settle)
{
  seen_t r; memset(&r, 0, sizeof r); r.settled = -1;
  qsort(EV, NEV, sizeof EV[0], ev_cmp);
  int n = (int)(secs * FS); if (n > MAXN) n = MAXN;
  int e = 0;
  float l[BLK], q[BLK];
  for (int o = 0; o < n; o += BLK) {
    int e0 = e;
    while (e < NEV && EV[e].at < o + BLK) {
      ev_t *x = &EV[e++];
      switch (x->kind) {
      case E_ON: ag_note_on(x->id, x->track, x->note, x->v); break;
      case E_OFF: ag_note_off(x->id, x->v); break;
      case E_PRESS: ag_note_press(x->id, x->v); break;
      case E_SLIDE: ag_note_slide(x->id, x->v); break;
      case E_BEND: ag_note_bend(x->id, x->v); break;
      }
    }
    for (int k = e0; k < e; k++) if (EV[k].kind == E_ON && !has_note(EV[k].id)) { r.unheard++; r.unheard_many += !track_sound(EV[k].track)->mono; }
    { int a = sounding(), b = sounding_on(); if (a > r.most) r.most = a; if (b > r.most_on) r.most_on = b; }
    r.twins += twins() != 0; r.mono2 += mono_more() != 0;
    ag_block_begin(BLK);
    ag_block_voices(0, AG_SPLIT, 0);
    ag_block_voices(AG_SPLIT, AG_VOICES, 1);
    ag_block_end(l, q);
    for (int i = 0; i < BLK; i++) {
      if (!(l[i] == l[i]) || !(q[i] == q[i]) || fabsf(l[i]) > 8.0f) r.nan++;
      OL[o + i] = l[i]; OR_[o + i] = q[i];
    }
    if (sounding() > settle) r.settled = -1; else if (r.settled < 0) r.settled = o + BLK;
  }
  return r;
}
static double step_max(int from, int to)
{
  double m = 0;
  for (int i = from + 1; i < to; i++) { double d = fabs((double)OL[i] - OL[i - 1]), g = fabs((double)OR_[i] - OR_[i - 1]); if (d > m) m = d; if (g > m) m = g; }
  return m;
}

#define TB ((FS / BLK) * BLK)                              /* B is struck at a block's first frame */
#define WIN (FS * 40 / 1000)
/* A second measure of the same moment, which looks at no single frame: the energy above 4 kHz in the 2048 frames from
   96 before it (a high-pass of eight poles, run in over the 2048 frames before those). A cut spreads over every
   frequency, and a smooth sound has next to nothing up there. x + y where y is given; both channels are added up by
   the caller */
#define HF_WIN 2048
static double hf_energy(const float *x, const float *y, int at)
{
  double w = 2.0 * 3.14159265358979323846 * 4000.0 / FS, cs = cos(w), sn = sin(w), e = 0, z[4][4];
  memset(z, 0, sizeof z);
  for (int i = at - 96 - HF_WIN; i < at - 96 + HF_WIN; i++) {
    double v = (double)x[i] + (y ? (double)y[i] : 0.0);
    for (int k = 0; k < 4; k++) {                          /* Butterworth, as four sections of two poles */
      double q = 0.5 / cos((2 * k + 1) * 3.14159265358979323846 / 16.0), al = sn / (2.0 * q), a0 = 1.0 + al;
      double b0 = (1.0 + cs) * 0.5 / a0, o = b0 * (v - 2.0 * z[k][0] + z[k][1]) + (2.0 * cs * z[k][2] - (1.0 - al) * z[k][3]) / a0;
      z[k][1] = z[k][0]; z[k][0] = v; z[k][3] = z[k][2]; z[k][2] = o; v = o;
    }
    if (i >= at - 96) e += v * v;
  }
  return e;
}
/* what the last theft() or again() found there: the energy above 4 kHz with the hand-over, in dB over what the two
   notes make when both simply sound (each alone, added up), and in dB under the whole level of those two.
   Marks set 23 Dec 2026 before this was first run here (from the same sums done by an FFT outside the repo: 1.7 dB at
   most but for WARM PAD, 7 dB over next to nothing, 85 dB under its level): no more than 3 dB over, or else 70 dB
   under the level */
static float KAL[MAXN], KAR[MAXN], KBL[MAXN], KBR[MAXN];
static double hf_over, hf_under;
static int hf_clean(void) { return hf_over <= 3.0 || hf_under <= -70.0; }
static void hf_take(int k)                                 /* after A alone (0), B alone (1), both (2) */
{
  if (k == 0) { memcpy(KAL, OL, sizeof KAL); memcpy(KAR, OR_, sizeof KAR); return; }
  if (k == 1) { memcpy(KBL, OL, sizeof KBL); memcpy(KBR, OR_, sizeof KBR); return; }
  double c = hf_energy(OL, 0, TB) + hf_energy(OR_, 0, TB), ref = hf_energy(KAL, KBL, TB) + hf_energy(KAR, KBR, TB), tot = 0;
  for (int i = TB - 96; i < TB - 96 + HF_WIN; i++) { double l = (double)KAL[i] + KBL[i], r = (double)KAR[i] + KBR[i]; tot += l * l + r * r; }
  hf_over = 10.0 * log10((c + 1e-30) / (ref + 1e-30)); hf_under = 10.0 * log10((c + 1e-30) / (tot + 1e-30));
}

/* A held from 0.05 s, B struck at one second, each alone and then together with one voice to sound on.
   Returns the step at that moment over what the two make alone; *over: ms until only one voice sounds again */
static double theft(int sound, int limit, int spare, double *over_ms, int *bad)
{
  NEV = 0; ev(0.05, E_ON, 1, 0, 57, 0.7f);
  start(sound, limit, spare); seen_t a = play(2.0, 9); hf_take(0);
  double a_step = step_max(TB - WIN, TB + WIN);
  NEV = 0; ev((double)TB / FS, E_ON, 2, 0, 64, 0.7f);
  start(sound, limit, spare); seen_t b = play(2.0, 9); hf_take(1);
  double b_step = step_max(TB - 2, TB + WIN);
  NEV = 0; ev(0.05, E_ON, 1, 0, 57, 0.7f); ev((double)TB / FS, E_ON, 2, 0, 64, 0.7f);
  start(sound, limit, spare); seen_t c = play(2.0, 1); hf_take(2);
  double t_step = step_max(TB - 2, TB + WIN);
  *over_ms = c.settled < 0 ? 1e9 : (double)(c.settled - TB) * 1000.0 / FS;
  *bad = a.nan + b.nan + c.nan + c.unheard;
  return a_step + b_step > 1e-9 ? t_step / (a_step + b_step) : 0.0;
}
/* A sound with one voice (a bass, a lead): a note let go, and the next struck `gap` seconds later while it rings out.
   The engine starts that one in the same voice, which cuts the first off as a theft does; with voices kept back it
   gets one of its own. Returns the step at that moment over what the two notes make alone */
static double again(int sound, double gap, int note2, int spare, double *over_ms, int *bad)
{
  double toff = (double)TB / FS - gap;
  NEV = 0; ev(0.05, E_ON, 1, 0, 57, 0.7f); ev(toff, E_OFF, 1, 0, 0, 0.5f);
  start(sound, AG_VOICES, spare); seen_t a = play(2.0, 9); hf_take(0);
  double a_step = step_max(TB - WIN, TB + WIN);
  NEV = 0; ev((double)TB / FS, E_ON, 2, 0, note2, 0.7f);
  start(sound, AG_VOICES, spare); seen_t b = play(2.0, 9); hf_take(1);
  double b_step = step_max(TB - 2, TB + WIN);
  NEV = 0; ev(0.05, E_ON, 1, 0, 57, 0.7f); ev(toff, E_OFF, 1, 0, 0, 0.5f); ev((double)TB / FS, E_ON, 2, 0, note2, 0.7f);
  start(sound, AG_VOICES, spare); seen_t c = play(2.0, 1); hf_take(2);
  double t_step = step_max(TB - 2, TB + WIN);
  *over_ms = c.settled < 0 ? 1e9 : (double)(c.settled - TB) * 1000.0 / FS;
  *bad = a.nan + b.nan + c.nan + c.unheard + (c.most > 2) + (c.most_on > 1);
  return a_step + b_step > 1e-9 ? t_step / (a_step + b_step) : 0.0;
}
#ifdef AG_SPARE
/* The same, held against what the engine plays with none kept back. A voice struck again in its place keeps what the
   note before had come to (its level, where its waves stood); the voice of its own is handed the same, so the note is
   the one it would have been and only the note before ends otherwise. Returns how far the two are apart from 60 ms
   after the strike to half a second (dB under the note; what is left is the old cut still ringing in the output's own
   filters); *sag: the lowest level over 5 ms in the first 60 ms, over what it was with none kept back; *pre: the two
   differ before the strike */
static float KL[MAXN];
static double again_same(int sound, double gap, double *sag, int *pre)
{
  double toff = (double)TB / FS - gap, lo[2] = { 1e9, 1e9 }, sig = 0, dif = 0;
  for (int k = 0; k < 2; k++) {
    NEV = 0; ev(0.05, E_ON, 1, 0, 57, 0.7f); ev(toff, E_OFF, 1, 0, 0, 0.5f); ev((double)TB / FS, E_ON, 2, 0, 64, 0.7f);
    start(sound, AG_VOICES, k ? 2 : 0); play(2.0, 1);
    for (int w = 0; w < 12; w++) {
      double e = 0; for (int i = 0; i < 240; i++) { double x = OL[TB + w * 240 + i]; e += x * x; }
      if (e < lo[k]) lo[k] = e;
    }
    if (!k) memcpy(KL, OL, sizeof KL);
  }
  *pre = 0; for (int i = 0; i < TB - 2; i++) if (KL[i] != OL[i]) { *pre = 1; break; }
  for (int i = TB + FS * 60 / 1000; i < TB + FS / 2; i++) { double x = KL[i], d = x - (double)OL[i]; sig += x * x; dif += d * d; }
  *sag = lo[0] > 1e-12 ? sqrt(lo[1] / lo[0]) : 1.0;
  return sig > 1e-12 ? 10.0 * log10(dif / sig + 1e-20) : 0.0;
}
#endif
/* a passage in which notes take each other's voices: forty notes over the voices there are, four tracks */
static void crowd(int sound)
{
  NEV = 0;
  for (int t = 1; t < AG_TRACKS; t++) ag_prm.tr[t].sound = (sound + 7 * t) % AG_NSOUNDS;
  for (int i = 0; i < AG_VOICES + 16; i++) {
    double t = 0.05 + i * 0.03; uint32_t id = (uint32_t)(10 + i);
    ev(t, E_ON, id, i & 3, 40 + (i * 7) % 40, 0.3f + 0.7f * (float)((i * 5) % 7) / 6.0f);
    ev(t + 0.02, E_PRESS, id, 0, 0, (float)(i % 3) * 0.5f);
    ev(t + 0.02, E_BEND, id, 0, 0, (float)((i % 7) - 3));
    if (i % 3 == 0) ev(t + 0.4, E_OFF, id, 0, 0, 0.5f);
  }
}

#ifdef AG_SPARE
/* ---- to hear it: the same notes with none kept back and with four, as two sound files ----------------------------- */
#define HEAR_N (FS * 19)
static float HL[HEAR_N], HR[HEAR_N], PL[4][FS * 5], PR[4][FS * 5];
static int hear_n;
static void hear_put(int part, double secs)                /* a passage (or, part < 0, silence) onto the file's end */
{
  int n = (int)(secs * FS);
  if (part < 0) { memset(HL + hear_n, 0, sizeof(float) * (size_t)n); memset(HR + hear_n, 0, sizeof(float) * (size_t)n); }
  else { memcpy(HL + hear_n, PL[part], sizeof(float) * (size_t)n); memcpy(HR + hear_n, PR[part], sizeof(float) * (size_t)n); }
  hear_n += n;
}
static int sound_named(const char *name);
/* A storm of keys, made up from a seed: two sounds with one voice, a pad played far over the limit and a kit, keys
   going down and up from a block to a quarter of a second apart, as often on top of the key before as after it, so
   that every moment a note can be in (held, ringing out, on its way out, struck in the block another was) meets every
   other. It is held to what must be so whatever is played: no two voices answer to one key, a sound with one voice
   never has two that sound on, never more sound on than may, nothing but numbers, and when every key is up no note
   is held; with voices kept back also that every key of a sound with many voices has a voice when it is struck (with
   none a chord can take its own notes: that is the fault they are kept back for). -> what the passage showed (*keys:
   how many were struck; *held: notes still held at the end, when every key is up) */
static seen_t storm(uint32_t seed, int spare, int *keys, int *held)
{
  static const double gaps[8] = { 0.0, (double)BLK / FS, 0.008, 0.012, 0.02, 0.03, 0.09, 0.25 };
  static const double holds[6] = { 0.006, 0.012, 0.025, 0.06, 0.2, 0.9 };
  int mono[8], nm = 0, kit = 0, n = 0;
  for (int s = 0; s < AG_NSOUNDS && nm < 8; s++) if (SOUNDS[s].mono) mono[nm++] = s;
  for (int s = 0; s < AG_NSOUNDS; s++) if (SOUNDS[s].kit) { kit = s; break; }
  start(sound_named("WARM PAD"), AG_VOICES, spare); NEV = 0;
  if (nm) { ag_prm.tr[0].sound = mono[seed % (uint32_t)nm]; ag_prm.tr[2].sound = mono[(seed / 2u + 1u) % (uint32_t)nm]; }
  ag_prm.tr[3].sound = kit;
  uint32_t h = seed * 2654435761u, id = 1;
  for (int t = 0; t < AG_TRACKS; t++) {
    double at = 0.05 + 0.01 * t;
    while (at < 3.5 && NEV < 1000) {                       /* (the last key is up by 4.7 s, of 5) */
      h = h * 1664525u + 1013904223u;
      const double hold = t == 1 ? 0.3 + holds[(h >> 9) % 6u] : holds[(h >> 9) % 6u];   /* (the pad's keys stay down: it runs out of voices) */
      ev(at, E_ON, id, t, (t == 3 ? 36 : 40) + (int)((h >> 14) % (t == 3 ? 16u : 30u)), 0.3f + 0.7f * (float)((h >> 20) % 8u) / 7.0f);
      ev(at + hold, E_OFF, id, t, 0, 0.5f);
      id++; n++;
      at += t == 1 ? 0.02 + 0.5 * gaps[(h >> 24) % 8u] : gaps[(h >> 24) % 8u] + (((h >> 28) & 1u) ? 0.0 : hold);
    }
  }
  seen_t r = play(5.0, AG_VOICES);
  *keys = n; *held = held_now();
  return r;
}
static void storm_line(int seed, int spare, const seen_t *r, int held)
{
  printf("       seed %d, %d kept back: bad numbers %d, keys of a many-voiced sound with no voice %d, the most voices %d, the most that sound on %d, "
         "blocks with two voices for a key %d, with two for a one-voice sound %d, notes held at the end %d\n",
         seed, spare, r->nan, r->unheard_many, r->most, r->most_on, r->twins, r->mono2, held);
}
static int sound_named(const char *name)
{
  for (int s = 0; s < AG_NSOUNDS; s++) if (!strcmp(SOUNDS[s].name, name)) return s;
  fprintf(stderr, "stealtest: no sound is called %s\n", name); exit(2);
}
static void wav_put(FILE *f, uint32_t v, int bytes) { for (int i = 0; i < bytes; i++) fputc((int)((v >> (8 * i)) & 255u), f); }
static int wav_write(const char *path, int n)              /* HL, HR as 16 bits, two channels */
{
  FILE *f = fopen(path, "wb"); if (!f) return 0;
  fwrite("RIFF", 1, 4, f); wav_put(f, 36u + (uint32_t)n * 4u, 4); fwrite("WAVEfmt ", 1, 8, f);
  wav_put(f, 16, 4); wav_put(f, 1, 2); wav_put(f, 2, 2); wav_put(f, FS, 4); wav_put(f, FS * 4, 4); wav_put(f, 4, 2); wav_put(f, 16, 2);
  fwrite("data", 1, 4, f); wav_put(f, (uint32_t)n * 4u, 4);
  for (int i = 0; i < n; i++) {
    float a = HL[i] < -1.0f ? -1.0f : HL[i] > 1.0f ? 1.0f : HL[i], b = HR[i] < -1.0f ? -1.0f : HR[i] > 1.0f ? 1.0f : HR[i];
    wav_put(f, (uint32_t)(int32_t)lrintf(a * 32767.0f) & 0xffffu, 2); wav_put(f, (uint32_t)(int32_t)lrintf(b * 32767.0f) & 0xffffu, 2);
  }
  return fclose(f) == 0;
}
static int hear(const char *dir)
{
  static const int bass[12] = { 45, 45, 57, 45, 48, 48, 60, 48, 43, 43, 55, 43 };
  static const int chord[4] = { 57, 60, 64, 67 }, more[4] = { 72, 71, 69, 76 };
  static const char *const name[3] = { "before", "after", "both" };
  int sub = sound_named("SUB PRESS"), pad = sound_named("WARM PAD"), bad = 0, most[2], on[2];
  room = 0.5f;                                             /* each sound's own echo and room, as an app starts */
  for (int after = 0; after <= 1; after++) {
    /* a quick bass line: each note let go 15 ms before the next, which is struck while it rings out */
    start(sub, AG_VOICES, after ? 4 : 0); NEV = 0;
    for (int i = 0; i < 12; i++) { ev(0.1 + 0.14 * i, E_ON, (uint32_t)(10 + i), 0, bass[i], 0.8f); ev(0.1 + 0.14 * i + 0.125, E_OFF, (uint32_t)(10 + i), 0, 0, 0.5f); }
    seen_t a = play(3.0, 0);
    memcpy(PL[after * 2], OL, sizeof(float) * FS * 3); memcpy(PR[after * 2], OR_, sizeof(float) * FS * 3);
    /* four voices to sound on, a chord of four held, and four more notes: each takes the place of a held one */
    start(pad, after ? 8 : 4, after ? 4 : 0); NEV = 0;
    for (int i = 0; i < 4; i++) ev(0.1, E_ON, (uint32_t)(40 + i), 0, chord[i], 0.7f);
    for (int i = 0; i < 4; i++) ev(1.5 + 0.6 * i, E_ON, (uint32_t)(50 + i), 0, more[i], 0.7f);
    for (int i = 0; i < 4; i++) { ev(4.2, E_OFF, (uint32_t)(40 + i), 0, 0, 0.5f); ev(4.2, E_OFF, (uint32_t)(50 + i), 0, 0, 0.5f); }
    seen_t b = play(5.0, 0);
    memcpy(PL[after * 2 + 1], OL, sizeof(float) * FS * 5); memcpy(PR[after * 2 + 1], OR_, sizeof(float) * FS * 5);
    bad += a.nan + b.nan + a.unheard + b.unheard + (b.most_on > 4); most[after] = b.most; on[after] = b.most_on;
  }
  room = 0;
  for (int f = 0; f < 3 && !bad; f++) {                    /* before, after, and both: each passage as it was, then as it is */
    char path[600]; float peak = 0;
    hear_n = 0;
    if (f < 2) { hear_put(f * 2, 3.0); hear_put(f * 2 + 1, 5.0); }
    else { hear_put(0, 3.0); hear_put(-1, 0.5); hear_put(2, 3.0); hear_put(-1, 1.0); hear_put(1, 5.0); hear_put(-1, 0.5); hear_put(3, 5.0); }
    for (int i = 0; i < hear_n; i++) { float x = fabsf(HL[i]), y = fabsf(HR[i]); if (x > peak) peak = x; if (y > peak) peak = y; }
    snprintf(path, sizeof path, "%s/note-gives-way-%s.wav", dir, name[f]);
    if (!wav_write(path, hear_n)) { fprintf(stderr, "stealtest: %s was not written\n", path); return 1; }
    if (f < 2) printf("%s  (%.1f s, peak %.2f; the pad: %d voices at most, %d sounding on)\n", path, (double)hear_n / FS, peak, most[f], on[f]);
    else printf("%s  (%.1f s, peak %.2f; the bass line as it was, then as it is; then the pad as it was, then as it is)\n", path, (double)hear_n / FS, peak);
  }
  if (bad) { fprintf(stderr, "stealtest: a passage did not play as it should, nothing was written\n"); return 1; }
  return 0;
}
#endif

int main(int argc, char **argv)
{
  if (argc > 1 && !strcmp(argv[1], "raw")) {               /* none kept back: what a build without AG_SPARE plays */
    for (int s = 0; s < AG_NSOUNDS; s += 5) {
      start(s, AG_VOICES, 0); crowd(s); play(3.0, 0);
      fwrite(OL, sizeof(float), FS * 3, stdout); fwrite(OR_, sizeof(float), FS * 3, stdout);
    }
    return 0;
  }
#ifndef AG_SPARE
  printf("stealtest: built without AG_SPARE, only `raw` says anything\n"); return 0;
#else
  char m[640];
  if (argc > 2 && !strcmp(argv[1], "hear")) return hear(argv[2]);
  if (argc > 3 && !strcmp(argv[1], "storm")) {             /* other seeds than the check's own: each one that breaks a rule */
    const int from = atoi(argv[2]), count = atoi(argv[3]), sp = AG_VOICES >= 16 ? 4 : 2;
    int broke = 0; long keys = 0;
    for (int i = 0; i < count; i++)
      for (int k = 0; k < 2; k++) {
        int n = 0, held = 0;
        seen_t r = storm((uint32_t)(from + i), k ? sp : 0, &n, &held);
        if (!k) keys += n;
        if (r.nan || (k && r.unheard_many) || r.twins || r.mono2 || held || r.most > AG_VOICES || (k && r.most_on > AG_VOICES - sp)) { broke++; storm_line(from + i, k ? sp : 0, &r, held); }
      }
    printf("stealtest storm: seeds %d to %d (%ld keys), with %d kept back and with none: %d passages broke a rule\n", from, from + count - 1, keys, sp, broke);
    return broke ? 1 : 0;
  }
  if (argc > 1 && !strcmp(argv[1], "list")) {              /* every sound's numbers, to read */
    printf("%-12s  %s\n", "", "the step where a note gives way, over what the two notes make alone");
    printf("%-12s  %-18s %s\n", "sound", "cut off in a frame", "fading in a voice kept back (and over after); then the energy above 4 kHz around the");
    printf("%-12s  %-18s %s\n", "", "", "moment, over what the two notes make when both simply sound (and under their level)");
    for (int s = 0; s < AG_NSOUNDS; s++) {
      if (SOUNDS[s].kit || SOUNDS[s].mono) continue;
      double ms, ms0; int nb; double r0 = theft(s, 1, 0, &ms0, &nb), o0 = hf_over, u0 = hf_under, r = theft(s, 2, 1, &ms, &nb);
      if (ms < 0) printf("%-12s  %-18.2f %.2f (it had ended by itself)", SOUNDS[s].name, r0, r);
      else printf("%-12s  %-18.2f %.2f (%.0f ms)", SOUNDS[s].name, r0, r, ms);
      printf("      above 4 kHz: %+5.1f dB (%4.0f) cut off, %+5.1f dB (%4.0f) fading\n", o0, u0, hf_over, hf_under);
    }
    printf("\n%-12s  %s\n", "", "a sound with one voice, struck again 5 ms after it was let go: the same measure");
    printf("%-12s  %-18s %s\n", "sound", "in the same voice", "in a voice kept back");
    for (int s = 0; s < AG_NSOUNDS; s++) {
      if (!SOUNDS[s].mono) continue;
      double ms; int nb; double r0 = again(s, 0.005, 64, 0, &ms, &nb), o0 = hf_over, u0 = hf_under, r = again(s, 0.005, 64, 2, &ms, &nb);
      printf("%-12s  %-18.2f %.2f (%.0f ms)      above 4 kHz: %+5.1f dB (%4.0f) in the same voice, %+5.1f dB (%4.0f) in one kept back\n", SOUNDS[s].name, r0, r, ms, o0, u0, hf_over, hf_under);
    }
    return 0;
  }
  /* 1: every sound that holds a note, one voice to sound on and one kept back */
  {
    double worst = 0, worst_old = 0, slowest = 0; const char *wn = "", *won = ""; int bad = 0, n = 0, nb;
    double hi = -99, far = -99, far_under = 0, hi_old = -99; const char *hn = "", *fn = "", *hon = ""; int dirty = 0, dirty_old = 0;
    for (int s = 0; s < AG_NSOUNDS; s++) {
      if (SOUNDS[s].kit || SOUNDS[s].mono) continue;
      double ms, r = theft(s, 2, 1, &ms, &nb); bad += nb; n++;
      if (r > worst) { worst = r; wn = SOUNDS[s].name; }
      if (ms > slowest) slowest = ms;
      dirty += !hf_clean();
      if (hf_over <= 3.0) { if (hf_over > hi) { hi = hf_over; hn = SOUNDS[s].name; } }
      else if (hf_over > far) { far = hf_over; far_under = hf_under; fn = SOUNDS[s].name; }
      double ms0, r0 = theft(s, 1, 0, &ms0, &nb);
      if (r0 > worst_old) { worst_old = r0; won = SOUNDS[s].name; }
      dirty_old += !hf_clean();
      if (hf_over > hi_old) { hi_old = hf_over; hon = SOUNDS[s].name; }
    }
    snprintf(m, sizeof m, "%d sounds: where a note gives way the output steps no more than 1.5 times what the two notes make alone (%.2f on %s; cut off in one frame %.1f on %s)", n, worst, wn, worst_old, won);
    check(n > 10 && worst <= 1.5, m);
    snprintf(m, sizeof m, "  the note that gave way is over within 40 ms (%.1f ms at most), every note had a voice, nothing but numbers", slowest);
    check(slowest <= 40.0 && !bad, m);
    if (far > -99) snprintf(m, sizeof m, "  above 4 kHz the moment holds no more than 3 dB over what the two notes make when both simply sound (%+.1f on %s), or it is 70 dB under their level (%s: %+.1f dB, %.0f under); cut off in one frame %d sounds are neither (%+.1f on %s)", hi, hn, fn, far, far_under, dirty_old, hi_old, hon);
    else snprintf(m, sizeof m, "  above 4 kHz the moment holds no more than 3 dB over what the two notes make when both simply sound (%+.1f on %s); cut off in one frame %d sounds hold more (%+.1f on %s)", hi, hn, dirty_old, hi_old, hon);
    check(!dirty && dirty_old > 2, m);
  }
  /* 2: a crowd of notes: never more sound on than the limit less those kept back; each has a voice when it is struck */
  {
    int bad = 0, most = 0, most_on = 0, late = 0;
    for (int s = 0; s < AG_NSOUNDS; s += 3) {
      start(s, AG_VOICES, 2); crowd(s);
      seen_t r = play(3.0, AG_VOICES - 2);
      bad += r.nan + r.unheard; if (r.most > most) most = r.most; if (r.most_on > most_on) most_on = r.most_on;
      if (r.settled < 0 || r.settled > (int)((0.05 + (AG_VOICES + 15) * 0.03 + 0.05) * FS) + BLK) late++;
    }
    snprintf(m, sizeof m, "a crowd of %d notes over %d voices, 2 kept back: at most %d sound on (%d), %d in all (%d)", AG_VOICES + 16, AG_VOICES, AG_VOICES - 2, most_on, AG_VOICES, most);
    check(most_on <= AG_VOICES - 2 && most <= AG_VOICES && most > AG_VOICES - 2, m);
    check(!bad && !late, "  every one of them had a voice when it was struck, the ones giving way were gone 50 ms after the last, nothing but numbers");
  }
  /* 3: a chord on a track that holds no notes, while another holds every voice: it does not take its own notes for
     each other, at once (more notes than voices are kept back) or strummed as slowly as a chord is */
  for (int strum = 0; strum <= 1; strum++) {
    start(21 % AG_NSOUNDS, AG_VOICES, 2); NEV = 0;
    for (int i = 0; i < AG_VOICES - 2; i++) ev(0.05 + 0.01 * i, E_ON, (uint32_t)(10 + i), 0, 36 + i, 0.6f);
    for (int i = 0; i < 5; i++) ev(1.0 + (strum ? 0.12 * i : 0.0), E_ON, (uint32_t)(100 + i), 1, 60 + 3 * i, 0.6f);
    seen_t r = play(2.0, AG_VOICES - 2);
    int all = 0, other = 0;
    for (int i = 0; i < AG_VOICES; i++) if (V[i].on) { if (V[i].id >= 100) all++; else other++; }
    snprintf(m, sizeof m, "a chord of five %s on a track of its own while %d notes are held on another: all five go on sounding (%d, with %d of the others), never more than %d voices (%d)",
             strum ? "strummed 120 ms apart" : "struck at once", AG_VOICES - 2, all, other, AG_VOICES, r.most);
    check(all == 5 && other == AG_VOICES - 7 && !r.unheard && !r.nan && r.most <= AG_VOICES && r.most_on <= AG_VOICES - 2, m);
  }
  /* 3b: one player alone: the new note takes the oldest of his own, as ever */
  {
    start(21 % AG_NSOUNDS, AG_VOICES, 2); NEV = 0;
    for (int i = 0; i < AG_VOICES - 2; i++) ev(0.05 + 0.01 * i, E_ON, (uint32_t)(10 + i), i < 6 ? 1 : 0, 36 + i, 0.6f);
    ev(1.5, E_ON, 100, 1, 90, 0.6f);
    seen_t r = play(2.0, AG_VOICES - 2);
    check(!has_note(10) && has_note(11) && has_note(16) && has_note(100) && !r.unheard, "a new note on a track that holds six older ones: the oldest of its own gives way, no other track's");
  }
  /* 3c: a chord's note that slides in from a note which has just given way starts as a note of its own */
  {
    start(21 % AG_NSOUNDS, AG_VOICES, 2); NEV = 0;
    for (int i = 0; i < AG_VOICES - 2; i++) ev(0.05 + 0.01 * i, E_ON, (uint32_t)(10 + i), 0, 36 + i, 0.6f);
    seen_t r = play(1.0, AG_VOICES);
    ag_note_on(100, 0, 90, 0.6f);                          /* the oldest gives way: the note 36 */
    int gone = -1, now = -1; for (int i = 0; i < AG_VOICES; i++) if (V[i].on && V[i].leave) gone = i;
    int was36 = gone >= 0 && V[gone].note == 36;
    ag_note_on_from(200, 0, 43, 0.6f, 36, 0.3f, ag_note_age());
    for (int i = 0; i < AG_VOICES; i++) if (V[i].on && V[i].id == 200) now = i;
    int own = now >= 0 && now != gone && !V[now].leave;
    NEV = 0; seen_t q = play(0.2, AG_VOICES);
    check(was36 && own && has_note(200) && !r.nan && !q.nan && sounding() == sounding_on() && sounding_on() <= AG_VOICES - 2,
          "a note that slides in from one which has just given way: a note of its own, and the other is over");
  }
  /* 3d: more notes at once than voices are kept back: the one that must start in another's place takes that of the
     note furthest on its way out, the quietest there is to cut */
  {
    start(21 % AG_NSOUNDS, AG_VOICES, 2); NEV = 0;
    for (int i = 0; i < AG_VOICES - 2; i++) ev(0.05 + 0.01 * i, E_ON, (uint32_t)(10 + i), 0, 36 + i, 0.6f);
    ev(0.5, E_OFF, 17, 0, 0, 0.5f); ev(0.9, E_OFF, 13, 0, 0, 0.5f);   /* two let go: the earlier is the quieter by now */
    seen_t r = play(0.99, AG_VOICES);
    int early = -1, late = -1;
    for (int i = 0; i < AG_VOICES; i++) if (V[i].on && !V[i].gate) { if (V[i].note == 36 + 7) early = i; if (V[i].note == 36 + 3) late = i; }
    ag_note_on(100, 1, 80, 0.6f);                          /* the quietest let go gives way, and fades */
    int first = early >= 0 && late >= 0 && V[early].leave && !V[late].leave;
    NEV = 0; seen_t q = play(2.0 * BLK / FS, AG_VOICES);
    ag_note_on(101, 1, 82, 0.6f);                          /* the other one let go gives way: no voice is free now */
    ag_note_on(102, 1, 84, 0.6f);                          /* a held one gives way, and this note starts in the place of... */
    int at = -1, going = 0; for (int i = 0; i < AG_VOICES; i++) { if (V[i].on && V[i].id == 102) at = i; going += V[i].on && V[i].leave; }
    check(first && at == early && going == 2 && has_note(100) && has_note(101) && sounding_on() == AG_VOICES - 2 && !r.nan && !q.nan,
          "three notes with 2 kept back: the third starts in the place of the note furthest on its way out");
  }
  /* 4: the finger of the note that gave way moves on and lets go: nothing of it is heard */
  {
    static float keep[FS * 2];
    start(21 % AG_NSOUNDS, 2, 1); NEV = 0;
    ev(0.05, E_ON, 1, 0, 57, 0.7f); ev(1.0, E_ON, 2, 0, 64, 0.7f);
    play(2.0, 1); memcpy(keep, OL, sizeof keep);
    start(21 % AG_NSOUNDS, 2, 1); NEV = 0;
    ev(0.05, E_ON, 1, 0, 57, 0.7f); ev(1.0, E_ON, 2, 0, 64, 0.7f);
    ev(1.002, E_PRESS, 1, 0, 0, 1.0f); ev(1.004, E_BEND, 1, 0, 0, 7.0f); ev(1.006, E_SLIDE, 1, 0, 0, 1.0f); ev(1.3, E_OFF, 1, 0, 0, 0.5f);
    seen_t r = play(2.0, 1);
    check(!memcmp(keep, OL, sizeof keep) && r.settled > 0 && r.settled < FS + WIN + BLK, "the finger of the note that gave way presses, bends, slides and lets go: the same sound to the last bit");
  }
  /* 5: the drums: a made drum that gives way is over as soon */
  {
    double slowest = 0; int bad = 0, n = 0;
    for (int s = 0; s < AG_NSOUNDS; s++) {
      if (!SOUNDS[s].kit) continue;
      for (int d = 0; d < 16; d++) {
        start(s, 2, 1); NEV = 0;
        ev(0.05, E_ON, 1, 0, 36 + d, 0.9f); ev(0.1, E_OFF, 1, 0, 0, 0.5f);
        ev((double)(FS / 8 / BLK * BLK) / FS, E_ON, 2, 0, 36 + (d + 5) % 16, 0.9f);
        seen_t r = play(0.125 + 0.2, 1);
        double ms = r.settled < 0 ? 1e9 : (double)(r.settled - FS / 8 / BLK * BLK) * 1000.0 / FS;
        if (ms > slowest) slowest = ms;
        bad += r.nan + r.unheard; n++;
      }
    }
    snprintf(m, sizeof m, "%d drums of the kits: one that gives way to the next hit is over within 60 ms (%.1f ms at most)", n, slowest);
    check(n >= 16 && slowest <= 60.0 && !bad, m);
  }
  /* 6: a mono lead plays legato in its one voice as ever */
  {
    int lead = -1; for (int s = 0; s < AG_NSOUNDS; s++) if (SOUNDS[s].mono && SOUNDS[s].cat == CAT_LEAD) { lead = s; break; }
    if (lead >= 0) {
      start(lead, AG_VOICES, 2); NEV = 0;
      ev(0.0, E_ON, 1, 0, 60, 0.6f); ev(0.5, E_ON, 2, 0, 64, 0.6f); ev(1.0, E_ON, 3, 0, 67, 0.6f);
      ev(1.5, E_OFF, 3, 0, 0, 0.5f); ev(2.0, E_OFF, 2, 0, 0, 0.5f); ev(2.5, E_OFF, 1, 0, 0, 0.5f);
      seen_t r = play(4.0, 0);
      check(r.most == 1 && !r.nan && !r.unheard, "a mono lead, three keys held and let go in turn: one voice, as with none kept back");
    } else check(0, "a mono lead to try");
  }
  /* 6b: a sound with one voice, struck again while its last note rings out: no cut either, and one voice sounds on */
  {
    double worst = 0, cut = 0, over = 0; int wi = -1, ci = -1, bad = 0, n = 0;
    double hhi = -99, hunder = 0, hhi_old = -99; int hsi = -1, hoi = -1, hdirty = 0, hdirty_old = 0;
    for (int s = 0; s < AG_NSOUNDS; s++) {
      if (!SOUNDS[s].mono) continue;
      for (int g = 0; g < 3; g++) {
        static const double gap[3] = { 0.005, 0.02, 0.05 };
        double ms, ms0; int nb, nb0;
        double r0 = again(s, gap[g], 64, 0, &ms0, &nb0); int d0 = !hf_clean(); double o0 = hf_over;
        double r = again(s, gap[g], g == 1 ? 57 : 64, 2, &ms, &nb);
        if (r0 > cut) { cut = r0; ci = s; }
        if (r > worst) { worst = r; wi = s; }
        if (ms > over) over = ms;
        bad += nb;
        hdirty += !hf_clean(); hdirty_old += d0;
        if (hf_over > hhi) { hhi = hf_over; hunder = hf_under; hsi = s; }
        if (o0 > hhi_old) { hhi_old = o0; hoi = s; }
      }
      n++;
    }
    snprintf(m, sizeof m, "%d sounds with one voice, struck again while the last note rings out: no more than 1.5 times what the two notes make alone (%.2f on %s; in the same voice %.1f on %s)",
             n, worst, wi >= 0 ? SOUNDS[wi].name : "-", cut, ci >= 0 ? SOUNDS[ci].name : "-");
    check(n > 0 && worst <= 1.5, m);
    snprintf(m, sizeof m, "  the note before is over within 40 ms (%.1f ms at most), one voice sounds on, two in all at most", over);
    check(over <= 40.0 && !bad, m);
    snprintf(m, sizeof m, "  above 4 kHz each of the %d moments holds no more than 3 dB over what the two notes make when both simply sound, or is 70 dB under their level (the most: %+.1f dB on %s, %.0f under); in the same voice %d are neither (%+.1f on %s)",
             3 * n, hhi, hsi >= 0 ? SOUNDS[hsi].name : "-", hunder, hdirty_old, hhi_old, hoi >= 0 ? SOUNDS[hoi].name : "-");
    check(!hdirty && hdirty_old > 2, m);
    /* and the note itself is the one the engine made of it with none kept back: as loud from its first moment, and
       from 60 ms on the same but for a hundredth (marks set 23 Dec 2026, when the nearest was 52 dB under the note
       and no level fell below 0.97 of what it was; handed nothing, REESE fell to 0.47 and the notes were 5 dB apart) */
    double far = -200, low = 9; int fi = -1, li = -1, pre = 0;
    for (int s = 0; s < AG_NSOUNDS; s++) {
      if (!SOUNDS[s].mono) continue;
      for (int g = 0; g < 3; g++) {
        static const double gap[3] = { 0.005, 0.02, 0.05 };
        double sag; int pr; double d = again_same(s, gap[g], &sag, &pr);
        if (d > far) { far = d; fi = s; }
        if (sag < low) { low = sag; li = s; }
        pre += pr;
      }
    }
    snprintf(m, sizeof m, "  the note struck again is the one it was with none kept back: never quieter in its first 60 ms than 0.9 of that (%.2f on %s), from then on %.0f dB under the note apart at most (%s), and nothing before it differs",
             low, li >= 0 ? SOUNDS[li].name : "-", far, fi >= 0 ? SOUNDS[fi].name : "-");
    check(n > 0 && low >= 0.9 && far <= -40.0 && !pre, m);
  }
  /* 6c: a sound with one voice whose note gave way to another track's: its next note is a new one, and counted */
  {
    int lead = -1; for (int s = 0; s < AG_NSOUNDS; s++) if (SOUNDS[s].mono) { lead = s; break; }
    start(21 % AG_NSOUNDS, AG_VOICES, 2); ag_prm.tr[0].sound = lead < 0 ? 0 : lead;
    for (int i = 0; i < 4; i++) ag_block_begin(BLK);
    NEV = 0; ev(0.05, E_ON, 1, 0, 48, 0.7f);
    for (int i = 0; i < AG_VOICES - 3; i++) ev(0.1 + 0.01 * i, E_ON, (uint32_t)(10 + i), 1, 40 + i, 0.6f);
    seen_t r = play(1.0, AG_VOICES);
    int full = sounding_on() == AG_VOICES - 2 && has_note(1);
    ag_note_on(100, 2, 80, 0.6f);                          /* a third track's first note: the oldest gives way, the bass */
    int gave = !has_note(1) && has_note(100);
    ag_note_on(2, 0, 50, 0.7f);                            /* and the bass plays on, its first key still held */
    int own = has_note(2) && sounding_on() == AG_VOICES - 2;
    NEV = 0; seen_t q = play(0.3, AG_VOICES);
    int one = 0; for (int i = 0; i < AG_VOICES; i++) one += V[i].on && V[i].track == 0;
    check(lead >= 0 && full && gave && own && one == 1 && q.most_on == AG_VOICES - 2 && !r.nan && !q.nan && sounding() == AG_VOICES - 2,
          "a bass whose note gave way to another track's: its next note is a new one, and no more sound on than may");
  }
#ifdef AG_PCM
  /* 8: (the apps' build) sounds of a person's pack: a looped sample, a sampled kit's one-shots, a synth voice whose
     releases are over on time. Each gives way as the built-in ones do */
  {
    static const struct { int sound; const char *name; } MS[] = { { M_PAD, "a looped sample" },
#ifdef AG_SYNTH_SLOTS
      { M_SYN, "a synth voice with timed releases" },
#endif
    };
    for (unsigned k = 0; k < sizeof MS / sizeof MS[0]; k++) {
      double ms, ms0; int nb, nb0;
      double r = theft(MS[k].sound, 2, 1, &ms, &nb), r0 = theft(MS[k].sound, 1, 0, &ms0, &nb0);
      snprintf(m, sizeof m, "%s: where a note gives way no more than 1.5 times what the two notes make alone (%.2f; cut off in one frame %.1f), over within 40 ms (%.1f)", MS[k].name, r, r0, ms);
      check(r <= 1.5 && ms <= 40.0 && !nb, m);
    }
#ifdef AG_SYNTH_SLOTS
    {                                                      /* a one-voice synth voice that is slow to come, struck
                                                              again 20 ms after it was let go: it goes on from the
                                                              level the note before had come to, as it did in its own
                                                              place, and is not 0.4 s in coming again. So the second
                                                              note is loud from its first moment, which alone it is
                                                              not: the step is held against what the two notes make
                                                              at the level they have (the first before the strike, the
                                                              second a tenth of a second after it) */
      double ms, sag, at[2], ref[2]; int nb, pre;
      for (int k = 0; k < 2; k++) {
        NEV = 0; ev(0.05, E_ON, 1, 0, 57, 0.7f); ev((double)TB / FS - 0.02, E_OFF, 1, 0, 0, 0.5f); ev((double)TB / FS, E_ON, 2, 0, 64, 0.7f);
        start(M_ONE, AG_VOICES, k ? 2 : 0); play(2.0, 1);
        at[k] = step_max(TB - 2, TB + WIN);
        ref[k] = step_max(TB - 3 * WIN, TB - 2 * WIN) + step_max(TB + FS / 10, TB + FS / 10 + WIN);
      }
      again(M_ONE, 0.02, 64, 2, &ms, &nb);
      double far = again_same(M_ONE, 0.02, &sag, &pre), r = ref[1] > 1e-9 ? at[1] / ref[1] : 9, r0 = ref[0] > 1e-9 ? at[0] / ref[0] : 9;
      snprintf(m, sizeof m, "a one-voice synth voice that is slow to come, struck again while it rings out: no more than 1.5 times what the two notes make at their level (%.2f; in the same voice %.2f), over within 40 ms (%.1f)", r, r0, ms);
      check(r <= 1.5 && ms <= 40.0 && !nb, m);
      snprintf(m, sizeof m, "  and it goes on from the level the note before had come to: %.2f of what it was in its first 60 ms, %.0f dB under the note apart after", sag, far);
      check(sag >= 0.9 && far <= -40.0 && !pre, m);
    }
#endif
    {                                                      /* a sampled sound's chord note that slides in from the
                                                              very note which gives way to it */
      start(M_PAD, AG_VOICES, 2); NEV = 0;
      for (int i = 0; i < AG_VOICES - 2; i++) ev(0.05 + 0.01 * i, E_ON, (uint32_t)(10 + i), 0, 36 + i, 0.6f);
      seen_t r = play(1.0, AG_VOICES);
      ag_note_on_from(200, 0, 43, 0.6f, 36, 0.3f, ag_note_age());
      int gave = 0; for (int i = 0; i < AG_VOICES; i++) gave += V[i].on && V[i].leave && V[i].note == 36;
      NEV = 0; seen_t q = play(0.04, AG_VOICES);
      check(gave == 1 && has_note(200) && sounding() == AG_VOICES - 2 && sounding_on() == AG_VOICES - 2 && !r.nan && !q.nan,
            "a sampled sound's note that slides in from the note which gives way to it: that one is over within 40 ms as any other");
    }
    {                                                      /* a sampled kit's hit: the oldest of its own track first,
                                                              as any sound's (its age is a sample voice's, not a made
                                                              drum's) */
      start(21 % AG_NSOUNDS, AG_VOICES, 2); ag_prm.tr[0].sound = M_KIT;
      for (int i = 0; i < 4; i++) ag_block_begin(BLK);
      NEV = 0;
      for (int i = 0; i < AG_VOICES - 8; i++) ev(0.05 + 0.005 * i, E_ON, (uint32_t)(10 + i), 1, 40 + i, 0.6f);
      for (int i = 0; i < 6; i++) ev(0.2 + 0.01 * i, E_ON, (uint32_t)(50 + i), 0, 36 + i, 0.9f);
      seen_t r = play(0.9, AG_VOICES);
      int full = sounding_on() == AG_VOICES - 2 && has_note(50);
      ag_note_on(100, 0, 44, 0.9f);
      int pads = 0; for (int i = 0; i < AG_VOICES - 8; i++) pads += has_note((uint32_t)(10 + i));
      check(full && !has_note(50) && has_note(51) && has_note(100) && pads == AG_VOICES - 8 && !r.nan,
            "a sampled kit's hit on a track that holds six older ones: the oldest of its own gives way, no other track's");
    }
    double slowest = 0, loud = 0; int bad = 0;
    for (int d = 0; d < 16; d++) {
      start(M_KIT, 2, 1); NEV = 0;
      ev(0.05, E_ON, 1, 0, 36 + d, 0.9f); ev(0.1, E_OFF, 1, 0, 0, 0.5f);
      ev((double)(FS / 8 / BLK * BLK) / FS, E_ON, 2, 0, 36 + (d + 5) % 16, 0.9f);
      seen_t r = play(0.125 + 0.2, 1);
      double ms = r.settled < 0 ? 1e9 : (double)(r.settled - FS / 8 / BLK * BLK) * 1000.0 / FS;
      if (ms > slowest) slowest = ms;
      double pk = 0; for (int i = FS / 16; i < FS / 8 - BLK; i++) if (fabs((double)OL[i]) > pk) pk = fabs((double)OL[i]);
      if (d == 0 || pk < loud) loud = pk;
      bad += r.nan + r.unheard;
    }
    snprintf(m, sizeof m, "16 one-shots of a sampled kit, each still ringing (%.3f at least) when the next hit comes: over within 60 ms (%.1f ms at most)", loud, slowest);
    check(slowest <= 60.0 && slowest > 0.0 && loud > 0.01 && !bad, m);
  }
#endif
  /* 7: the setting made while every voice is held: the next note is in another's place, as ever (there is none
     free), and from that note on no more sound on than may */
  {
    start(21 % AG_NSOUNDS, AG_VOICES, 0); NEV = 0;
    for (int i = 0; i < AG_VOICES; i++) ev(0.05 + 0.005 * i, E_ON, (uint32_t)(10 + i), 0, 36 + i, 0.6f);
    seen_t r = play(0.5, AG_VOICES);
    int full = sounding() == AG_VOICES;
    ag_prm.spare = 2;
    ag_note_on(100, 0, 72, 0.6f);
    int first = has_note(100) && sounding() == AG_VOICES && sounding_on() == AG_VOICES - 2;
    NEV = 0;
    for (int i = 1; i < 4; i++) ev(0.1 * i, E_ON, (uint32_t)(100 + i), 0, 72 + i, 0.6f);
    seen_t q = play(0.5, AG_VOICES - 2);
    snprintf(m, sizeof m, "2 kept back from a moment when all %d are held: the next note has a voice, and from it on no more than %d sound on (%d)", AG_VOICES, AG_VOICES - 2, q.most_on);
    check(full && first && !r.nan && !q.nan && !q.unheard && q.most <= AG_VOICES && q.most_on == AG_VOICES - 2 && sounding() == AG_VOICES - 2, m);
  }
  /* 10: while fewer notes sound than may, the setting does nothing. A passage on four tracks (keys, a pluck, a bass
     and a kit, each with its tails, fingers pressing, bending and sliding) that never comes near the voices kept
     back is the same with them and without, to the last bit: nothing changes for a player until a note has to give
     way. (The busier passage is for the apps' 24 voices, the thinner one for ten.) */
  {
    static float kl[MAXN], kr[MAXN];
    const int big = AG_VOICES >= 16, sp = big ? 4 : 2, pk = big ? 4 : 8, pp = big ? 2 : 8, pd = big ? 4 : 8, kn = big ? 2 : 1;
    int most[2] = { 0, 0 }, bad = 0, notes = 0, kit = 0;
    for (int s = 0; s < AG_NSOUNDS; s++) if (SOUNDS[s].kit) { kit = s; break; }
    for (int k = 0; k < 2; k++) {
      start(sound_named("AFTERGLOW"), AG_VOICES, k ? sp : 0); NEV = 0; notes = 0;
      ag_prm.tr[1].sound = sound_named("SOFT PLUCK"); ag_prm.tr[2].sound = sound_named("FM BASS"); ag_prm.tr[3].sound = kit;
      uint32_t h = 0x2468ACEu, id = 1;
      for (int i = 0; i < 36; i++) {                       /* a step is an eighth of a second */
        double t = 0.05 + 0.125 * i;
        h = h * 1664525u + 1013904223u;
        if (i % pk == 0)                                   /* keys: held, pressed, bent and slid while they are */
          for (int j = 0; j < kn; j++, id++, notes++) {
            ev(t, E_ON, id, 0, 55 + (int)((h >> (8 + 4 * j)) % 12u) + 4 * j, 0.7f); ev(t + 0.1, E_PRESS, id, 0, 0, 0.6f);
            ev(t + 0.15, E_BEND, id, 0, 0, 0.5f); ev(t + 0.2, E_SLIDE, id, 0, 0, 0.7f); ev(t + 0.3, E_OFF, id, 0, 0, 0.5f);
          }
        if (i % pp == 1) { ev(t, E_ON, id, 1, 67 + (int)((h >> 16) % 12u), 0.8f); ev(t + 0.1, E_OFF, id, 1, 0, 0.5f); id++; notes++; }
        if (i % 8 == 2) { ev(t, E_ON, id, 2, 36 + (int)((h >> 20) % 7u), 0.8f); ev(t + 0.5, E_OFF, id, 2, 0, 0.5f); id++; notes++; }
        if (i % pd == 0) { ev(t, E_ON, id, 3, 36 + (int)((h >> 24) % 16u), 0.9f); ev(t + 0.05, E_OFF, id, 3, 0, 0.5f); id++; notes++; }
      }
      seen_t r = play(5.0, 0);
      most[k] = r.most; bad += r.nan + r.unheard;
      if (!k) { memcpy(kl, OL, sizeof kl); memcpy(kr, OR_, sizeof kr); }
    }
    snprintf(m, sizeof m, "a passage of %d notes on four tracks that never needs a voice kept back (%d sound at once at most, %d may with %d kept back): the same with them and without, to the last bit",
             notes, most[1], AG_VOICES - sp, sp);
    check(!memcmp(kl, OL, sizeof kl) && !memcmp(kr, OR_, sizeof kr) && !bad && most[0] == most[1] && most[1] < AG_VOICES - sp && most[1] * 2 >= AG_VOICES - sp, m);
  }
  /* 11: a sound with one voice, in the moment a note of it is on its way out: the key struck next still finds the
     sound's own voice. (The fault this holds, found by reading on 23 Dec 2026 before anything was heard: struck again
     while it rang out, the note before was told to go and for a thirtieth of a second stood before the new one in the
     list of voices. A second key that landed in that time while the first was held was then no legato but a note of
     its own: both sounded, and when the keys were lifted one of the two stayed for good.) Two keys a block, 10, 20
     and 30 ms apart, the second struck while the first is held, and again with the first lifted halfway between:
     one voice sounds on throughout, no two voices answer to one key, and when every key is up no note is held. */
#ifdef AG_SPARE
  {
    int n = 0, bad = 0, two = 0, tw = 0, held = 0;
    for (int s = 0; s < AG_NSOUNDS; s++) {
      if (!SOUNDS[s].mono) continue;
      for (int g = 0; g < 4; g++) for (int lifted = 0; lifted < 2; lifted++) {
        static const double gap[4] = { (double)BLK / FS, 0.010, 0.020, 0.030 };
        const double t2 = 0.35, t3 = t2 + gap[g];
        start(s, AG_VOICES, 2); NEV = 0;
        ev(0.05, E_ON, 1, 0, 48, 0.7f); ev(0.25, E_OFF, 1, 0, 0, 0.5f);   /* a note, let go: it rings out */
        ev(t2, E_ON, 2, 0, 50, 0.7f);                                       /* struck again while it does */
        ev(lifted ? t2 + 0.5 * gap[g] : t3 + 0.1, E_OFF, 2, 0, 0, 0.5f);
        ev(t3, E_ON, 3, 0, 52, 0.7f);                                       /* and a second key, in the same moment */
        ev(t3 + 0.2, E_OFF, 3, 0, 0, 0.5f);
        seen_t r = play(t3 + 0.25, 0);
        bad += r.nan + r.unheard; two += r.most_on > 1 || r.mono2; tw += r.twins != 0; held += held_now() != 0;
        n++;
      }
    }
    snprintf(m, sizeof m, "a one-voice sound struck again while it rings out, and a second key within 30 ms (%d ways): one voice sounds on (%d with two), "
             "no two voices answer to one key (%d), and with every key up no note is held (%d)", n, two, tw, held);
    check(n >= 8 && !bad && !two && !tw && !held, m);
  }
#endif
  /* 12: a storm of keys (storm(), above), with voices kept back and with none. It is this that finds the fault of 11
     by itself: 8 notes held for good in these 12 seeds. `stealtest storm FROM COUNT` tries other seeds. */
  {
    enum { SEEDS = 12 };
    static seen_t got[SEEDS][2]; static int end_held[SEEDS][2];
    int notes = 0, bad = 0, lost[2] = { 0, 0 }, tw[2] = { 0, 0 }, two[2] = { 0, 0 }, over = 0, held[2] = { 0, 0 };
    const int sp = AG_VOICES >= 16 ? 4 : 2;
    for (uint32_t seed = 1; seed <= SEEDS; seed++)
      for (int k = 0; k < 2; k++) {
        int n = 0;
        seen_t r = storm(seed, k ? sp : 0, &n, &end_held[seed - 1][k]);
        got[seed - 1][k] = r; if (!k) notes += n;
        bad += r.nan; lost[k] += r.unheard_many; tw[k] += r.twins; two[k] += r.mono2; held[k] += end_held[seed - 1][k];
        over += r.most > AG_VOICES || (k && r.most_on > AG_VOICES - sp);
      }
    snprintf(m, sizeof m, "a storm of %d keys from %d seeds on four tracks (two one-voice sounds, a pad far over the limit, a kit), with %d kept back and with none: "
             "no two voices answer to one key (%d, %d), a one-voice sound never has two that sound on (%d, %d), with every key up no note is held (%d, %d), "
             "never more sound on than may, and kept back every key of a many-voiced sound has a voice when struck (%d had none; with none kept back %d)",
             notes, (int)SEEDS, sp, tw[1], tw[0], two[1], two[0], held[1], held[0], lost[1], lost[0]);
    const int good = notes > 1000 && !bad && !lost[1] && !tw[0] && !tw[1] && !two[0] && !two[1] && !over && !held[0] && !held[1];
    check(good, m);
    if (!good) for (int i = 0; i < SEEDS; i++) for (int k = 0; k < 2; k++) storm_line(i + 1, k ? sp : 0, &got[i][k], end_held[i][k]);
  }
  printf(fails ? "stealtest: %d FAILED\n" : "stealtest: all passed\n", fails);
  return fails ? 1 : 0;
#endif
}
