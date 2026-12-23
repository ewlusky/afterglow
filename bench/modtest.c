/* AFTERGLOW – Smart Chords and the arp on the bench: keys and fingers in, every note the player asks of the engine
 * out (the engine's bench-only hook), checked against the chords a key should get and Studio's own arp presets.
 * Not part of the firmware.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *   cc -O2 -std=c99 -DAG_NOTE_HOOK=mt_note -I app -o build/modtest bench/modtest.c app/ag_play.c app/ag_engine.c \
 *      app/ag_bank.c -lm && build/modtest */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "ag_play.h"

static int fails, checks;
static void check(int ok, const char *what) { checks++; if (!ok) { fails++; printf("FAIL %s\n", what); } else printf("ok   %s\n", what); }

/* ---- every note asked of the engine ---------------------------------------------------------------------------- */
typedef struct { int blk, on; uint32_t id; int track, note; float v; } ev_t;
#define EVN 40000
static ev_t EV[EVN];
static int nev, blk;
void mt_note(int on, uint32_t id, int track, int note, float v)
{
  if (nev < EVN) { ev_t *e = &EV[nev++]; e->blk = blk; e->on = on; e->id = id; e->track = track; e->note = note; e->v = v; }
}
static float L[256], R[256];
static void block(void)
{
  agp_block(256);
  ag_block_begin(256); ag_block_voices(0, AG_SPLIT, 0); ag_block_voices(AG_SPLIT, AG_VOICES, 1); ag_block_end(L, R);
  blk++;
}
static void blocks(int n) { for (int i = 0; i < n; i++) block(); }
static int ons(int from, int track, int *note, int *at, uint32_t *id, int max)   /* the notes started since from */
{
  int n = 0;
  for (int i = from; i < nev && n < max; i++)
    if (EV[i].on && (track < 0 || EV[i].track == track)) { if (note) note[n] = EV[i].note; if (at) at[n] = EV[i].blk; if (id) id[n] = EV[i].id; n++; }
  return n;
}
static void sorti(int *v, int n) { for (int i = 1; i < n; i++) { int x = v[i], j = i - 1; while (j >= 0 && v[j] > x) { v[j + 1] = v[j]; j--; } v[j + 1] = x; } }
static int same(const int *a, const int *b, int n) { for (int i = 0; i < n; i++) if (a[i] != b[i]) return 0; return 1; }
static void list(char *o, int on, const int *v, int n) { int at = 0; o[0] = 0; for (int i = 0; i < n && at < on - 6; i++) at += snprintf(o + at, (size_t)(on - at), "%s%d", i ? " " : "", v[i]); }

static void reset(void)
{
  ag_engine_init(44100.0f); agp_init(44100.0f);
  agp_post(PE_PANIC, 0, 0); blocks(2);
  memset((void *)&agp_set, 0, sizeof agp_set);
  ag_prm.tr[0].sound = 0; ag_prm.tr[1].sound = 21; ag_prm.tr[2].sound = 10; ag_prm.tr[3].sound = 28;   /* AFTERGLOW, WARM PAD, SUB PRESS, GLOW 808 */
  ag_prm.tempo = 120.0f;
  agp_set.scale = 1;                                 /* C MINOR */
  for (int t = 0; t < AG_TRACKS; t++) {
    agp_set.ch[t].type = AGC_SCALE; agp_set.ch[t].cplx = AGC_TRIAD;
    agp_set.arp[t].preset = 0; agp_set.arp[t].density = 50; agp_set.arp[t].octaves = 1;
  }
  agp_post(PE_SELECT, 0, 0); blocks(4);
  nev = 0;
}
static int key_of(int note) { return note - 53; }   /* the FM-1's keys: F3 = key 0, octave 0 */

/* one key down and up: the chord it sounds, sorted */
static int chord_of(int note, int vel, int *out)
{
  int from = nev;
  agp_post(PE_KEY, key_of(note), vel); blocks(2);
  int n = ons(from, -1, out, 0, 0, 16);
  agp_post(PE_KEY, key_of(note), 0); blocks(2);
  sorti(out, n);
  return n;
}
static void want_chord(int note, int vel, const int *want, int wn, const char *what)
{
  int got[16], n = chord_of(note, vel, got);
  char m[200], g[80], w[80];
  list(g, sizeof g, got, n); list(w, sizeof w, want, wn);
  snprintf(m, sizeof m, "%s: %s (want %s)", what, g, w);
  check(n == wn && same(got, want, wn), m);
}
static void want_name(int root, int type, int cx, const char *want)
{
  int32_t rpc; uint32_t ivs; char nm[16], m[160];
  agp_set.ch[0].type = type; agp_set.ch[0].cplx = cx;
  agp_set.key = root;                                /* (degree 0 of the key: the shape on the key's root) */
  int n = agp_degree_chord(0, 0, &rpc, &ivs);
  agp_chord_name(rpc, ivs, n, nm);
  snprintf(m, sizeof m, "name: %s %s on %s is %s (want %s)", AGC_TYPE_NAME[type], AGC_CPLX_NAME[cx], AGP_KEY_NAME[root], nm, want);
  check(!strcmp(nm, want), m);
}
/* the arp's notes on track t between two marks: their notes, blocks, ids */
static int arp_ons(int from, int t, int *note, int *at, int *layer, int max)
{
  int n = 0;
  for (int i = from; i < nev && n < max; i++)
    if (EV[i].on && EV[i].track == t && EV[i].id >= 0x400u) {
      if (note) note[n] = EV[i].note;
      if (at) at[n] = EV[i].blk;
      if (layer) layer[n] = (int)(((EV[i].id - 0x400u) >> 4) % 3u);
      n++;
    }
  return n;
}

int main(void)
{
  char m[240];
  /* ===================================================================== Smart Chords */
  reset();
  { int got[16], n = chord_of(60, 100, got); check(n == 1 && got[0] == 60, "chords off: a key plays its one note"); }
  agp_set.ch[0].on = 1;
  { int w[] = { 60, 63, 67 }; want_chord(60, 100, w, 3, "C minor, SMART TRIAD on C"); }
  { int w[] = { 62, 65, 68 }; want_chord(62, 100, w, 3, "on D: D diminished"); }
  { int w[] = { 63, 67, 70 }; want_chord(63, 100, w, 3, "on E-flat: E-flat major"); }
  { int w[] = { 67, 70, 74 }; want_chord(67, 100, w, 3, "on G: G minor (natural minor)"); }
  { int w[] = { 66, 70, 73 }; want_chord(66, 100, w, 3, "on F#, not of the key: a major triad (a dominant's)"); }
  agp_set.ch[0].cplx = AGC_SEVENTH;
  { int w[] = { 60, 63, 67, 70 }; want_chord(60, 100, w, 4, "SEVENTH on C: Cm7"); }
  { int w[] = { 68, 72, 75, 79 }; want_chord(68, 100, w, 4, "SEVENTH on A-flat: Abmaj7"); }
  { int w[] = { 66, 70, 73, 76 }; want_chord(66, 100, w, 4, "SEVENTH on F#: a dominant seventh"); }
  agp_set.ch[0].cplx = AGC_NINTH;
  { int w[] = { 60, 63, 67, 70, 74 }; want_chord(60, 100, w, 5, "NINTH on C: Cm9"); }
  agp_set.ch[0].cplx = AGC_ELEVENTH;
  { int w[] = { 60, 63, 67, 70, 74, 77 }; want_chord(60, 100, w, 6, "ELEVENTH on C: Cm11"); }
  agp_set.ch[0].cplx = AGC_FIFTH;
  { int w[] = { 60, 67 }; want_chord(60, 100, w, 2, "FIFTH on C: two notes, C and G"); }
  { int w[] = { 62, 68 }; want_chord(62, 100, w, 2, "FIFTH on D: the key's own fifth (A-flat)"); }
  agp_set.ch[0].cplx = AGC_DYNAMIC;
  { int g[16]; int a = chord_of(60, 30, g), b = chord_of(60, 80, g), c = chord_of(60, 125, g);
    snprintf(m, sizeof m, "DYNAMIC: soft %d notes, middling %d, hard %d (want 3, 4, 5)", a, b, c); check(a == 3 && b == 4 && c == 5, m); }
  agp_set.ch[0].cplx = AGC_TRIAD;
  agp_set.ch[0].type = AGC_MAJOR; { int w[] = { 62, 66, 69 }; want_chord(62, 100, w, 3, "MAJOR on D: D major"); }
  agp_set.ch[0].type = AGC_SUS4; { int w[] = { 60, 65, 67 }; want_chord(60, 100, w, 3, "SUS4 on C"); }
  agp_set.ch[0].type = AGC_SUS2; { int w[] = { 60, 62, 67 }; want_chord(60, 100, w, 3, "SUS2 on C"); }
  agp_set.ch[0].type = AGC_AUG; { int w[] = { 60, 64, 68 }; want_chord(60, 100, w, 3, "AUG on C"); }
  agp_set.ch[0].cplx = AGC_SEVENTH;
  agp_set.ch[0].type = AGC_DIM; { int w[] = { 60, 63, 66, 69 }; want_chord(60, 100, w, 4, "DIM SEVENTH on C: Cdim7"); }
  agp_set.ch[0].type = AGC_M7B5; { int w[] = { 60, 63, 66, 70 }; want_chord(60, 100, w, 4, "HALF DIM SEVENTH on C: Cm7b5"); }
  agp_set.ch[0].type = AGC_SCALE; agp_set.ch[0].cplx = AGC_TRIAD;
  agp_set.ch[0].bass = 1; { int w[] = { 48, 60, 63, 67 }; want_chord(60, 100, w, 4, "ADD BASS: the root an octave under"); }
  agp_set.ch[0].bass = 0;
  agp_set.scale = 7; { int w[] = { 60, 63, 67 }; want_chord(60, 100, w, 3, "PENTA MIN: C gets C minor (from the minor scale)"); }
  agp_set.scale = 8; { int w[] = { 66, 70, 73 }; want_chord(66, 100, w, 3, "BLUES: its F# is not of C minor: a major triad"); }
  agp_set.scale = 9; { int w[] = { 62, 66, 69 }; want_chord(62, 100, w, 3, "CHROMATIC: every note a major triad"); }
  agp_set.scale = 10; { int w[] = { 62, 66, 69 }; want_chord(62, 100, w, 3, "LYDIAN: D gets D major (II)"); }
  agp_set.scale = 11; { int w[] = { 60, 63, 66 }; want_chord(60, 100, w, 3, "LOCRIAN: C gets C diminished"); }
  agp_set.scale = 12; { int w[] = { 62, 66, 70 }; want_chord(62, 100, w, 3, "WHOLE TONE: D gets D augmented"); }
  agp_set.scale = 13; { int w[] = { 65, 69, 72 }; want_chord(65, 100, w, 3, "PENTA NEUT: F gets F major (from the dorian scale)"); }
  agp_set.scale = 14; { int w[] = { 71, 74, 77 }; want_chord(71, 100, w, 3, "ARABIC A: its eighth note, B, gets B diminished"); }
  agp_set.scale = 16; { int w[] = { 60, 64, 67 }; want_chord(60, 100, w, 3, "JAPANESE: C gets C major (from the lydian scale)"); }
  agp_set.scale = 18; { int w[] = { 61, 65, 68 }; want_chord(61, 100, w, 3, "SPANISH 8: C# gets C# major (from the locrian scale)"); }
  /* a chord of the key is made of the key's notes: every scale that stacks its own, every degree, up to the eleventh */
  { static const uint8_t OWN[] = { 0, 1, 2, 3, 4, 5, 10, 11, 12, 14, 15 }; int chords = 0, foreign = 0, down = 0;
    for (unsigned i = 0; i < sizeof OWN; i++) for (int cx = AGC_FIFTH; cx <= AGC_ELEVENTH; cx++) for (int k = 0; k < 12; k++) {
      agp_set.scale = OWN[i]; agp_set.key = k; agp_set.ch[0].cplx = cx;
      for (int d = 0; d < 7; d++) {
        int32_t r; uint32_t iv; int n = agp_degree_chord(0, d, &r, &iv), last = -1;
        if (!n) continue;
        chords++;
        for (int j = 0; j < n; j++) { int v = (int)(iv >> (5 * j) & 31u); if (!agp_in_scale(60 + r + v)) foreign++; if (v <= last) down++; last = v; }
      }
    }
    snprintf(m, sizeof m, "SMART: %d chords in 11 scales and 12 keys, %d notes out of the key, %d out of order", chords, foreign, down);
    check(chords == (11 * 7 - 1) * 5 * 12 && !foreign && !down, m); }
  /* the menu: every scale once, a step at a time from one end to the other and no further */
  { int seen = 0, s = AGP_SCALE_MENU[0], ok = agp_scale_step(s, -1) == s;
    for (int i = 0; i < AGP_SCALES; i++) { seen |= 1 << s; ok &= s == AGP_SCALE_MENU[i]; s = agp_scale_step(s, 1); }
    check(ok && s == AGP_CHROMATIC && seen == (1 << AGP_SCALES) - 1, "the scales in a menu's order: each once, CHROMATIC last, stopping at the ends"); }
  { int32_t nt; uint32_t iv; agp_set.key = 0; agp_set.scale = 12;
    check(agp_scr_chord(0, 5, 2, &nt, &iv) == 3 && agp_scr_chord(0, 6, 2, &nt, &iv) == 0, "WHOLE TONE has six chords: a seventh column plays nothing"); }
  agp_set.ch[0].cplx = AGC_TRIAD;
  agp_set.scale = 0; agp_set.key = 2;
  { int w[] = { 64, 67, 71 }; want_chord(64, 100, w, 3, "D MAJOR: E gets E minor (ii)"); }
  { int w[] = { 73, 76, 79 }; want_chord(73, 100, w, 3, "D MAJOR: C# gets C# diminished (vii)"); }
  agp_set.key = 0; agp_set.scale = 1;

  /* AUTO INVERT: each chord turned to the nearest of its inversions (after a restart: the first as played) */
  reset(); agp_set.ch[0].on = 1; agp_set.ch[0].invert = 1;
  { int w[] = { 60, 63, 67 }; want_chord(60, 100, w, 3, "AUTO INVERT: the first chord as played (Cm)"); }
  { int w[] = { 60, 65, 68 }; want_chord(65, 100, w, 3, "then F minor turned to C F Ab, nearest Cm"); }
  { int w[] = { 62, 67, 70 }; want_chord(67, 100, w, 3, "then G minor to D G Bb"); }
  { int w[] = { 60, 63, 67 }; want_chord(60, 100, w, 3, "and back to C minor as it was"); }
  { int g[16]; int far = 0;                          /* it never wanders: a walk round the circle of fifths stays near */
    static const int8_t W[12] = { 60, 65, 70, 63, 68, 61, 66, 71, 64, 69, 62, 67 };
    for (int r = 0; r < 3; r++) for (int i = 0; i < 12; i++) { int n = chord_of(W[i], 100, g); float c = 0; for (int j = 0; j < n; j++) c += (float)g[j]; c /= (float)n; if (c - (float)W[i] - 4.0f > 9.5f || (float)W[i] + 4.0f - c > 9.5f) far++; }
    snprintf(m, sizeof m, "AUTO INVERT: 36 chords round the fifths, %d strayed over 9 semitones from where played", far); check(far == 0, m); }
  agp_set.ch[0].invert = 0;

  /* FOUR VOICES: the root in the bass, three voices over it led as a choir's */
  reset(); agp_set.ch[0].on = 1; agp_set.ch[0].invert = 2;
  { int g[16], n = chord_of(60, 100, g); snprintf(m, sizeof m, "FOUR VOICES: C minor is %d notes, %d %d %d %d", n, g[0], n > 1 ? g[1] : -1, n > 2 ? g[2] : -1, n > 3 ? g[3] : -1); check(n == 4 && g[0] == 48, m); }
  for (int cx = AGC_TRIAD; cx <= AGC_ELEVENTH; cx++) {  /* 1500 changes: the key's chords as they come, in every scale of seven */
    static const int8_t NAT[7] = { 0, 2, 3, 5, 7, 8, 10 };
    uint32_t r = 7; int par = 0, four = 0, foreign = 0, far = 0, apart = 0, lo = 127, hi = 0, d0 = 0, p[16] = { 0 }, g[16]; float moved = 0;
    agp_set.ch[0].cplx = cx; chord_of(60, 100, p);
    for (int i = 0; i < 1500; i++) {
      int d; do { r = r * 1664525u + 1013904223u; d = (int)((r >> 16) % 7u); } while (d == d0);
      d0 = d;
      int root = 60 + NAT[d], n = chord_of(root, 100, g); float mid = 0;
      if (n == 4 && (g[0] == root || g[0] == root - 12)) four++;
      for (int j = 0; j < n; j++) {
        int in = 0; for (int q = 0; q < 7; q++) if (g[j] % 12 == NAT[q]) in = 1;
        if (!in) foreign++;
        if (g[j] < lo) lo = g[j];
        if (g[j] > hi) hi = g[j];
        if (j) { mid += (float)g[j] / 3.0f; moved += fabsf((float)(g[j] - p[j])) / 3.0f; }
      }
      if (fabsf(mid - (float)root - 6.0f) > 9.01f) far++;
      if (g[1] - g[0] < 3 || g[1] - g[0] > 12 || g[2] - g[1] > 12 || g[3] - g[2] > 12) apart++;
      for (int a = 0; a < 3; a++) for (int b = a + 1; b < 4; b++) {
        int da = g[a] - p[a], db = g[b] - p[b], i0 = (p[b] - p[a]) % 12, i1 = (g[b] - g[a]) % 12;
        if (((da > 0 && db > 0) || (da < 0 && db < 0)) && (i0 == 0 || i0 == 7) && (i1 == 0 || i1 == 7)) { par++; a = 3; break; }
      }
      memcpy(p, g, sizeof p); nev = 0;
    }
    snprintf(m, sizeof m, "FOUR VOICES, %s: 1500 changes, %d in four voices, %d with parallel fifths or octaves, %.2f semitones a voice, notes %d..%d, %d out of place", AGC_CPLX_NAME[cx], four, par, (double)(moved / 1500.0f), lo, hi, far + apart + foreign);
    check(four == 1500 && par <= (cx == AGC_TRIAD ? 30 : 150) && !foreign && !far && !apart, m);
  }
  agp_set.ch[0].cplx = AGC_TRIAD; agp_set.ch[0].invert = 0;

  /* STRUM: up, 120 ms a note at 100 (5292 frames: 20.7 blocks); down at -50, 60 ms */
  agp_set.ch[0].strum = 100;
  { int from = nev, nt[8], at[8];
    agp_post(PE_KEY, key_of(60), 100); blocks(60);
    int n = ons(from, 0, nt, at, 0, 8);
    snprintf(m, sizeof m, "STRUM 100: %d notes, %d %d %d at blocks +0 +%d +%d (want 60 63 67, about +21 +41)", n, nt[0], n > 1 ? nt[1] : -1, n > 2 ? nt[2] : -1, n > 1 ? at[1] - at[0] : -1, n > 2 ? at[2] - at[0] : -1);
    check(n == 3 && nt[0] == 60 && nt[1] == 63 && nt[2] == 67 && at[1] - at[0] >= 20 && at[1] - at[0] <= 22 && at[2] - at[0] >= 40 && at[2] - at[0] <= 42, m);
    agp_post(PE_KEY, key_of(60), 0); blocks(4); }
  agp_set.ch[0].strum = -50;
  { int from = nev, nt[8], at[8];
    agp_post(PE_KEY, key_of(60), 100); blocks(30);
    int n = ons(from, 0, nt, at, 0, 8);
    snprintf(m, sizeof m, "STRUM -50: down, %d %d %d at +0 +%d +%d (want 67 63 60, about +10 +21)", nt[0], n > 1 ? nt[1] : -1, n > 2 ? nt[2] : -1, n > 1 ? at[1] - at[0] : -1, n > 2 ? at[2] - at[0] : -1);
    check(n == 3 && nt[0] == 67 && nt[1] == 63 && nt[2] == 60 && at[1] - at[0] >= 9 && at[1] - at[0] <= 11 && at[2] - at[0] >= 20 && at[2] - at[0] <= 22, m);
    agp_post(PE_KEY, key_of(60), 0); blocks(4); }
  agp_set.ch[0].strum = 100;
  { int from = nev;
    agp_post(PE_KEY, key_of(60), 100); blocks(25); agp_post(PE_KEY, key_of(60), 0); blocks(60);
    int n = ons(from, 0, 0, 0, 0, 8), offs = 0;
    for (int i = from; i < nev; i++) if (!EV[i].on) offs++;
    snprintf(m, sizeof m, "a strum let go half way: %d of 3 notes started, %d let go, the rest never start", n, offs);
    check(n == 2 && offs == 2, m); }
  agp_set.ch[0].strum = 0;
  blocks(400);

  /* the sounds that cannot: a mono bass plays its one note, a kit its drum */
  agp_set.ch[2].on = 1; agp_post(PE_SELECT, 2, 0); blocks(1);
  { int g[16]; int n = chord_of(60, 100, g); check(n == 1 && g[0] == 60, "a mono sound (SUB PRESS): chords on, one note"); }
  agp_set.ch[3].on = 1; agp_post(PE_SELECT, 3, 0); blocks(1);
  { int from = nev; agp_post(PE_KEY, 0, 100); blocks(2); int nt[8]; int n = ons(from, 3, nt, 0, 0, 8); agp_post(PE_KEY, 0, 0); blocks(2);
    check(n == 1 && nt[0] == 36, "a kit: chords on, the key plays its drum"); }
  agp_post(PE_SELECT, 0, 0); blocks(400);

  /* a finger on the pad: its glide bends every note of its chord */
  agp_set.pad_link = 1;
  agp_midi_pad(0xB1, 74, 64); agp_midi_pad(0x91, 60, 90); blocks(2);
  agp_midi_pad(0xE1, 0, 72); blocks(6);              /* 6 semitones up */
  { int ok = 0, all = 0;
    for (int v = 0; v < AG_VOICES; v++) if (ag_st.v_track[v] == 0) { all++; if (fabsf(ag_st.v_pitch[v] - (float)ag_st.v_note[v] - 6.0f) < 0.1f) ok++; }
    snprintf(m, sizeof m, "a finger's glide bends all %d notes of its chord (%d of them 6 semitones up)", all, ok); check(all == 3 && ok == 3, m); }
  agp_midi_pad(0x81, 60, 40); blocks(600);
  check(ag_st.voices == 0, "and its chord ends with it");

  /* SLIDE: each chord slides in from the one before; its notes start where the old ones sound and arrive on time */
  for (int snd = 0; snd < 2; snd++) for (int held = 0; held < 2; held++) {
    float pk = 0;                                     /* (the steepest step of the same change just played) */
    for (int pass = 0; pass < 2; pass++) {
    reset(); if (snd) { ag_prm.tr[0].sound = 21; }
    agp_set.ch[0].on = 1; agp_set.ch[0].invert = 1; agp_set.ch[0].slide = 100 * pass; blocks(8);
    agp_post(PE_KEY, key_of(60), 100); blocks(192);   /* C minor, for a second */
    float jump = 0, l0 = L[255];
    if (!held) agp_post(PE_KEY, key_of(60), 0);
    agp_post(PE_KEY, key_of(65), 100);                /* F minor: C F Ab. Eb goes to F, G to Ab, C stays */
    static float at[400][3]; int at_n = 0, sound = 0;
    for (int i = 0; i < 200; i++) {
      block(); at_n++; at[i][0] = at[i][1] = at[i][2] = -1;
      if (i < 40) for (int k = 0; k < 256; k++) { float d = fabsf(L[k] - l0); if (d > jump) jump = d; l0 = L[k]; }
      for (int v = 0; v < AG_VOICES; v++) if (ag_st.v_track[v] == 0) { if (i == 3) sound++; int n = ag_st.v_note[v]; if (n == 60) at[i][0] = ag_st.v_pitch[v]; if (n == 65) at[i][1] = ag_st.v_pitch[v]; if (n == 68) at[i][2] = ag_st.v_pitch[v]; }
    }
    if (!pass) { pk = jump; continue; }
    int there = 0, back = 0; float step = 0;
    for (int i = 1; i < at_n; i++) { float d = at[i][1] - at[i - 1][1]; if (d < -0.0001f) back = 1; if (d > step) step = d; if (!there && at[i][1] > 64.99f) there = i; }
    float want = (0.3f * 1.115f + 0.4f * (1.0f - 100.0f / 127.0f)) * 1.2f, took = (float)there * 256.0f / 44100.0f;
    snprintf(m, sizeof m, "SLIDE 100, %s, the old chord %s: F starts at %.2f, Ab at %.2f, C at %.2f; there in %.2f s (want %.2f), %d voices", snd ? "WARM PAD" : "AFTERGLOW", held ? "held" : "let go", (double)at[0][1], (double)at[0][2], (double)at[0][0], (double)took, (double)want, sound);
    check(at[0][1] < 63.2f && at[0][2] < 67.2f && fabsf(at[0][0] - 60.0f) < 0.01f && !back && step < 0.2f && fabsf(took - want) < 0.05f && sound == 3, m);
    snprintf(m, sizeof m, "  no click where it is handed over: the steepest step %.4f (%.4f just played)", (double)jump, (double)pk); check(jump < 1.5f * pk, m);
    agp_post(PE_KEY, key_of(65), 0); if (held) agp_post(PE_KEY, key_of(60), 0); blocks(1200);
    check(ag_st.voices == 0, "  and it all ends");
    }
  }
  { reset(); agp_set.ch[0].on = 1; agp_set.ch[0].slide = 100; blocks(8);   /* a triad to a seventh: two notes part from one */
    agp_post(PE_KEY, key_of(60), 100); blocks(172); agp_post(PE_KEY, key_of(60), 0); agp_set.ch[0].cplx = AGC_SEVENTH; blocks(1);
    agp_post(PE_KEY, key_of(60), 100); block(); float a = 0; int n = 0;
    for (int v = 0; v < AG_VOICES; v++) if (ag_st.v_track[v] == 0) { n++; if (ag_st.v_note[v] == 70) a = ag_st.v_pitch[v]; }
    snprintf(m, sizeof m, "SLIDE, a triad to its seventh: %d voices, Bb parts from G (at %.2f)", n, (double)a); check(n == 4 && a > 66.9f && a < 67.2f, m);
    agp_post(PE_KEY, key_of(60), 0); blocks(100);     /* let go for more than half a second: the next is just played */
    agp_post(PE_KEY, key_of(62), 100); block(); int off = 0;
    for (int v = 0; v < AG_VOICES; v++) if (ag_st.v_track[v] == 0 && (ag_st.v_note[v] == 62 || ag_st.v_note[v] == 65) && fabsf(ag_st.v_pitch[v] - (float)ag_st.v_note[v]) > 0.01f) off++;
    check(off == 0, "SLIDE: a chord more than half a second later is just played");
    agp_post(PE_KEY, key_of(62), 0); blocks(900); }
  { reset(); agp_set.ch[0].on = 1; agp_set.ch[0].slide = 100; blocks(8);   /* two chords at once come from the same one */
    agp_post(PE_KEY, key_of(60), 100); blocks(100); agp_post(PE_KEY, key_of(60), 0);
    agp_post(PE_KEY, key_of(62), 100); blocks(2); agp_post(PE_KEY, key_of(67), 100); block(); int bad = 0, n = 0;
    for (int v = 0; v < AG_VOICES; v++) if (ag_st.v_track[v] == 0) { n++; if (ag_st.v_pitch[v] > 67.6f) bad++; }
    snprintf(m, sizeof m, "SLIDE: two chords together slide from the same one: %d voices, %d elsewhere", n, bad); check(n == 6 && !bad, m);
    agp_post(PE_KEY, key_of(62), 0); agp_post(PE_KEY, key_of(67), 0); blocks(900); }
  for (int way = 0; way < 3; way++) {                /* under a finger that glides: where it had the chord is in the slide, */
    static const char *WAY[3] = { "a key plays the next", "the next finger lands straight", "the next finger lands 6 semitones bent" };
    reset(); agp_set.ch[0].on = 1; agp_set.ch[0].slide = 100; agp_set.pad_link = 1; blocks(8);   /* and what the next says comes in a line */
    agp_midi_pad(0xB1, 74, 64); agp_midi_pad(0x91, 60, 90); blocks(150);   /* C minor under a finger: C Eb G */
    agp_midi_pad(0xB1, 74, 110); blocks(6);          /* it has gone up the pad, */
    agp_midi_pad(0xE1, 0, 72); block();              /* and glides 6 semitones up: a block (6 ms) on its way of 20 */
    float was = 0, sl0 = 0, p1 = 0, sl1 = 0, far = 0, bent = way == 2 ? 6.0f : 0.0f; int n = 0, off = 0;
    for (int v = 0; v < AG_VOICES; v++) if (ag_st.v_track[v] == 0 && ag_st.v_note[v] == 60) { was = ag_st.v_pitch[v]; sl0 = ag_st.v_slide[v]; }
    agp_midi_pad(0x81, 60, 40);
    if (!way) agp_post(PE_KEY, key_of(65), 100);     /* F minor: F Ab C */
    else { agp_midi_pad(0xB2, 74, 64); agp_midi_pad(0xE2, 0, way == 2 ? 72 : 64); agp_midi_pad(0x92, 65, 90); }
    block();
    for (int v = 0; v < AG_VOICES; v++) if (ag_st.v_track[v] == 0) { n++; if (ag_st.v_note[v] == 65) { p1 = ag_st.v_pitch[v]; sl1 = ag_st.v_slide[v]; } }
    blocks(4);
    for (int v = 0; v < AG_VOICES; v++) if (ag_st.v_track[v] == 0 && fabsf(ag_st.v_slide[v]) > 0.001f) off++;
    blocks(300);
    for (int v = 0; v < AG_VOICES; v++) if (ag_st.v_track[v] == 0) { float d = fabsf(ag_st.v_pitch[v] - (float)ag_st.v_note[v] - bent); if (d > far) far = d; }
    snprintf(m, sizeof m, "SLIDE under a finger that was gliding, %s: C at %.2f goes on from %.2f (%d voices), and ends %.3f from its note",
             WAY[way], (double)was, (double)p1, n, (double)far);
    check(was > 61.0f && was < 63.0f && fabsf(p1 - was) < (way == 2 ? 2.2f : 0.3f) && n == 3 && far < 0.01f, m);
    snprintf(m, sizeof m, "  and where the old finger was on the pad goes out in a line (%.2f, a block later %.2f, then gone)", (double)sl0, (double)sl1);
    check(sl0 > 0.5f && sl1 > 0.5f * sl0 && sl1 < 0.9f * sl0 && !off, m);
    if (!way) agp_post(PE_KEY, key_of(65), 0); else agp_midi_pad(0x82, 65, 40);
    blocks(900);
    check(ag_st.voices == 0, "  and it all ends");
  }
  { reset(); agp_set.ch[0].on = 1; agp_set.ch[0].slide = 80; agp_set.ch[0].invert = 2; agp_set.ch[0].strum = 20; agp_set.arp[1].on = 1; uint32_t r = 5; int bad = 0;
    for (int i = 0; i < 3000; i++) {                 /* anything at all: every note ends, every number is one */
      r = r * 1664525u + 1013904223u; nev = 0;
      int k = (int)((r >> 8) % 27u); agp_post(PE_KEY, k, (r >> 20) & 1 ? 1 + (int)((r >> 21) & 126u) : 0); blocks((int)((r >> 14) & 7u));
      if (!(r >> 28)) { agp_set.ch[0].invert = (int)((r >> 5) % 3u); agp_set.ch[0].cplx = (int)((r >> 9) % 6u); agp_set.ch[0].bass = (int)((r >> 3) & 1u); }
      if (!(L[7] < 4.0f && L[7] > -4.0f)) bad++;
    }
    for (int k = 0; k < 27; k++) agp_post(PE_KEY, k, 0);
    blocks(1200);
    snprintf(m, sizeof m, "SLIDE, 3000 keys at random: %d bad samples, %d voices left", bad, (int)ag_st.voices); check(!bad && ag_st.voices == 0, m); }
  reset(); agp_set.ch[0].on = 1; blocks(8);

  /* the screen's chord: its name, its degree, the key's chords as numerals */
  { int g[16]; chord_of(68, 100, g); char nm[16];
    agp_chord_name(agp_st.ch_root, agp_st.ch_ivs, agp_st.ch_m, nm);
    snprintf(m, sizeof m, "the last chord for the screen: %s on degree %d (want Ab on 5)", nm, agp_st.ch_deg); check(!strcmp(nm, "Ab") && agp_st.ch_deg == 5, m); }
  { const char *WANT[7] = { "Cm", "Ddim", "Eb", "Fm", "Gm", "Ab", "Bb" }, *WN[7] = { "i", "iio", "III", "iv", "v", "VI", "VII" };
    int ok = 1; char got[100] = "", nm[16], nu[8];
    for (int d = 0; d < 7; d++) { int32_t r; uint32_t iv; int n = agp_degree_chord(0, d, &r, &iv); agp_chord_name(r, iv, n, nm); agp_numeral(d, iv, n, nu);
      if (strcmp(nm, WANT[d]) || strcmp(nu, WN[d])) ok = 0;
      strcat(got, nm); strcat(got, "/"); strcat(got, nu); strcat(got, " "); }
    snprintf(m, sizeof m, "C minor's seven chords: %s", got); check(ok, m); }
  want_name(0, AGC_SCALE, AGC_SEVENTH, "Cm7");      /* (key C, scale MINOR) */
  agp_set.scale = 0;
  want_name(0, AGC_SCALE, AGC_SEVENTH, "Cmaj7");
  want_name(5, AGC_SCALE, AGC_ELEVENTH, "Fmaj11");  /* (F major's I: F A C E G Bb, the eleventh plain) */
  agp_set.scale = 4;
  want_name(7, AGC_SCALE, AGC_ELEVENTH, "G11");     /* (G mixolydian's I: G B D F A C) */
  agp_set.scale = 0;
  want_name(0, AGC_SCALE, AGC_NINTH, "Cmaj9");
  want_name(0, AGC_MAJOR, AGC_ELEVENTH, "Cmaj9#11");
  want_name(0, AGC_MINOR, AGC_ELEVENTH, "Cm11");
  want_name(0, AGC_DIM, AGC_SEVENTH, "Cdim7");
  want_name(0, AGC_M7B5, AGC_SEVENTH, "Cm7b5");
  want_name(0, AGC_AUG, AGC_SEVENTH, "Caug7");
  want_name(0, AGC_SUS4, AGC_NINTH, "C9sus4");
  want_name(0, AGC_SUS2, AGC_SEVENTH, "C7sus2");
  want_name(0, AGC_MAJOR, AGC_FIFTH, "C5");
  want_name(10, AGC_MAJOR, AGC_TRIAD, "A#");        /* (a key named with a sharp keeps its sharps) */
  agp_set.scale = 1;
  want_name(10, AGC_MINOR, AGC_SEVENTH, "A#m7");
  want_name(7, AGC_SCALE, AGC_TRIAD, "Gm");         /* (G minor: flats, but G is G) */
  agp_set.key = 0; agp_set.ch[0].type = AGC_SCALE; agp_set.ch[0].cplx = AGC_TRIAD;

  /* ===================================================================== the arp */
  reset();
  /* Studio's rhythm rule, from its own presets: the "linear" ones fill every step exactly once */
  { static const int LIN[3] = { 2, 4, 6 };            /* 2 PART 16THS, 2 PART LINEAR, 3 PART LINEAR */
    for (int q = 0; q < 3; q++) {
      agp_set.arp[0].preset = LIN[q];
      uint32_t all = 0, twice = 0; int32_t st, tr, ln; uint32_t b;
      for (int l = 0; l < AGA_LAYERS; l++) { agp_arp_layer(0, l, &st, &b, &tr, &ln); twice |= all & b; all |= b; }
      snprintf(m, sizeof m, "%s: its layers' hits fill all 16 steps once (all %04X, twice %04X)", AGA_PRESET_NAME[LIN[q]], all, twice);
      check(all == 0xFFFFu && twice == 0, m);
    }
    agp_set.arp[0].preset = 9;
    int32_t st, tr, ln; uint32_t b; char s1[40] = "";
    agp_arp_layer(0, 0, &st, &b, &tr, &ln);
    for (int i = 0; i < st; i++) s1[i] = (b >> i & 1u) ? 'x' : '.';
    s1[st] = 0;
    snprintf(m, sizeof m, "WONKY RHYTHM's first layer: E(11,16) %s", s1); check(!strcmp(s1, "x.xx.xx.xx.xx.xx") && ln == 24 && tr == 0, m);
    agp_arp_layer(0, 1, &st, &b, &tr, &ln); check(st == 16 && ln == 72 && tr == -12, "its second: 16 dotted eighths, an octave down");
    agp_arp_layer(0, 2, &st, &b, &tr, &ln); check(st == 24 && ln == 32 && tr == 12, "its third: 24 eighth triplets, an octave up");
    agp_set.arp[0].preset = 0; }

  /* BASIC 16THS at 120 BPM: a sixteenth = 5512.5 frames = 21.53 blocks; UP DOWN over C E G */
  agp_set.arp[0].on = 1; blocks(2);
  { int from = nev, nt[64], at[64];
    agp_post(PE_KEY, key_of(60), 100); agp_post(PE_KEY, key_of(64), 100); agp_post(PE_KEY, key_of(67), 100);
    blocks(22 * 8);
    int n = arp_ons(from, 0, nt, at, 0, 64);
    static const int W[8] = { 60, 64, 67, 64, 60, 64, 67, 64 };
    char g[100]; list(g, sizeof g, nt, n < 8 ? n : 8);
    snprintf(m, sizeof m, "BASIC 16THS, UP DOWN over C E G: %s (want 60 64 67 64 60 64 67 64)", g);
    check(n >= 8 && same(nt, W, 8), m);
    int bad = 0; for (int i = 1; i < 8; i++) if (at[i] - at[i - 1] < 21 || at[i] - at[i - 1] > 22) bad++;
    snprintf(m, sizeof m, "a sixteenth apart: 21 or 22 blocks each (%d off)", bad); check(!bad, m);
    check(agp_st.arp_run == 1u && agp_st.arp_held[0] == 3, "it runs, holding three notes");
    int dir = 0; for (int i = from; i < nev; i++) { if (EV[i].track != 0 && EV[i].on) continue; }
    (void)dir; }
  /* no drift: the 64th sixteenth lands at 63 x 21.533 blocks after the first */
  { int from = nev, at[200];
    blocks(22 * 70);
    int n = arp_ons(from, 0, 0, at, 0, 200);
    double want = 63.0 * 5512.5 / 256.0;
    snprintf(m, sizeof m, "64 sixteenths later: %d blocks (want %.1f, within 1)", n >= 64 ? at[63] - at[0] : -1, want);
    check(n >= 64 && fabs((double)(at[63] - at[0]) - want) <= 1.0, m); }
  /* tied: each note lets go just before the next */
  { int from = nev, onb = -1, overlap = 0, cnt = 0; uint32_t cur = 0;
    blocks(22 * 16);
    for (int i = from; i < nev; i++) {
      if (EV[i].track >= 0 && EV[i].track != 0) continue;
      if (EV[i].on && EV[i].id >= 0x400u) { if (cur) overlap++; cur = EV[i].id; onb = EV[i].blk; cnt++; }
      else if (!EV[i].on && EV[i].id == cur) { if (EV[i].blk - onb < 18) overlap += 100; cur = 0; }
    }
    snprintf(m, sizeof m, "tied: %d notes, each let go before the next starts and not before 18 blocks (%d wrong)", cnt, overlap); check(cnt >= 15 && !overlap, m); }
  /* let go (no latch): it stops */
  agp_post(PE_KEY, key_of(60), 0); agp_post(PE_KEY, key_of(64), 0); agp_post(PE_KEY, key_of(67), 0); blocks(2);
  { int from = nev; blocks(100); check(arp_ons(from, 0, 0, 0, 0, 10) == 0 && agp_st.arp_run == 0, "let go: the arp stops"); }

  /* patterns over C E G B: DOWN, UP UP DOWN, DOWN DOWN UP, two octaves, DOWN UP (each a cycle of its own length) */
  { static const struct { int pat, oct, per; int want[8]; const char *name; } P[] = {
      { AGA_DOWN, 1, 4, { 71, 67, 64, 60 }, "DOWN" },
      { AGA_UPUPDOWN, 1, 8, { 60, 64, 67, 64, 67, 71, 67, 71 }, "UP UP DOWN" },
      { AGA_DOWNDOWNUP, 1, 8, { 71, 67, 64, 67, 64, 60, 64, 60 }, "DOWN DOWN UP" },
      { AGA_UP, 2, 8, { 60, 64, 67, 71, 72, 76, 79, 83 }, "UP over two octaves" },
      { AGA_DOWNUP, 1, 6, { 71, 67, 64, 60, 64, 67 }, "DOWN UP" } };
    for (unsigned q = 0; q < sizeof P / sizeof P[0]; q++) {
      agp_set.arp[0].pattern = P[q].pat; agp_set.arp[0].octaves = P[q].oct;
      int from;
      agp_post(PE_KEY, key_of(60), 100); agp_post(PE_KEY, key_of(64), 100); agp_post(PE_KEY, key_of(67), 100); agp_post(PE_KEY, key_of(71), 100);
      blocks(1); from = nev; blocks(22 * 12);
      int nt[64], n = arp_ons(from, 0, nt, 0, 0, 64), ok = 0;
      agp_post(PE_KEY, key_of(60), 0); agp_post(PE_KEY, key_of(64), 0); agp_post(PE_KEY, key_of(67), 0); agp_post(PE_KEY, key_of(71), 0); blocks(100);
      for (int st = 0; st + 8 <= n && !ok; st++)       /* (8 notes running that follow the cycle, from any place in it) */
        for (int r = 0; r < P[q].per && !ok; r++) { int g = 1; for (int i = 0; i < 8; i++) if (nt[st + i] != P[q].want[(r + i) % P[q].per]) g = 0; ok = g; }
      char g[100]; list(g, sizeof g, nt, n < 9 ? n : 9);
      snprintf(m, sizeof m, "pattern %s: %s", P[q].name, g); check(ok, m);
    }
    agp_set.arp[0].pattern = AGA_PRESET; agp_set.arp[0].octaves = 1; }
  agp_set.arp[0].pattern = AGA_PLAYED;
  { int from;
    agp_post(PE_KEY, key_of(67), 100); blocks(3); agp_post(PE_KEY, key_of(60), 100); blocks(3); agp_post(PE_KEY, key_of(64), 100);
    blocks(1); from = nev; blocks(22 * 7);
    int nt[64], n = arp_ons(from, 0, nt, 0, 0, 64), ok = 0;
    for (int st = 0; st + 6 <= n && !ok; st++) {
      static const int W[3] = { 67, 60, 64 };
      for (int r = 0; r < 3 && !ok; r++) { int g = 1; for (int i = 0; i < 6; i++) if (nt[st + i] != W[(r + i) % 3]) g = 0; ok = g; }
    }
    char g[100]; list(g, sizeof g, nt, n < 7 ? n : 7);
    snprintf(m, sizeof m, "AS PLAYED: G, then C, then E: %s", g); check(ok, m);
    agp_post(PE_KEY, key_of(67), 0); agp_post(PE_KEY, key_of(60), 0); agp_post(PE_KEY, key_of(64), 0); blocks(100); }
  agp_set.arp[0].pattern = AGA_RANDOM;
  { int from;
    agp_post(PE_KEY, key_of(60), 100); agp_post(PE_KEY, key_of(64), 100); agp_post(PE_KEY, key_of(67), 100);
    blocks(1); from = nev; blocks(22 * 64);
    int nt[80], n = arp_ons(from, 0, nt, 0, 0, 80), rep = 0, seen[3] = { 0, 0, 0 };
    for (int i = 1; i < n; i++) if (nt[i] == nt[i - 1]) rep++;
    for (int i = 0; i < n; i++) seen[nt[i] == 60 ? 0 : nt[i] == 64 ? 1 : 2]++;
    snprintf(m, sizeof m, "RANDOM: %d notes, never the same twice running (%d), each heard (%d %d %d)", n, rep, seen[0], seen[1], seen[2]);
    check(n >= 60 && !rep && seen[0] > 10 && seen[1] > 10 && seen[2] > 10, m);
    agp_set.arp[0].pattern = AGA_PERMUTE; from = nev; blocks(22 * 30);
    n = arp_ons(from, 0, nt, 0, 0, 80);
    int bad = 0, off = -1;
    for (int st = 0; st < 3 && off < 0; st++) { int g = 1; for (int c = st; c + 3 <= n; c += 3) { int s2 = 0; for (int i = 0; i < 3; i++) s2 |= nt[c + i] == 60 ? 1 : nt[c + i] == 64 ? 2 : 4; if (s2 != 7) g = 0; } if (g) off = st; }
    if (off < 0) bad = 1;
    snprintf(m, sizeof m, "PERMUTE: every three notes all three, in an order of their own (%d notes)", n); check(n >= 27 && !bad, m);
    agp_post(PE_KEY, key_of(60), 0); agp_post(PE_KEY, key_of(64), 0); agp_post(PE_KEY, key_of(67), 0); blocks(100); }
  agp_set.arp[0].pattern = AGA_PRESET;

  /* LATCH: the notes play on after the keys let go; new keys take their place; LATCH off: they go */
  agp_set.arp[0].latch = 1; blocks(1);
  agp_post(PE_KEY, key_of(60), 100); agp_post(PE_KEY, key_of(63), 100); blocks(30);
  agp_post(PE_KEY, key_of(60), 0); agp_post(PE_KEY, key_of(63), 0); blocks(2);
  { int from = nev; blocks(22 * 6); int n = arp_ons(from, 0, 0, 0, 0, 20);
    snprintf(m, sizeof m, "LATCH: keys up, it plays on (%d notes, %d held)", n, agp_st.arp_held[0]); check(n >= 5 && agp_st.arp_held[0] == 2, m); }
  agp_post(PE_KEY, key_of(67), 100); blocks(2); agp_post(PE_KEY, key_of(67), 0);
  { int from = nev, nt[20]; blocks(22 * 4); int n = arp_ons(from, 0, nt, 0, 0, 20), only = n > 0;
    for (int i = 0; i < n; i++) if (nt[i] != 67) only = 0;
    snprintf(m, sizeof m, "a new key after they let go: it alone plays (%d notes, held %d)", n, agp_st.arp_held[0]); check(only && agp_st.arp_held[0] == 1, m); }
  agp_set.arp[0].latch = 0; blocks(2);
  { int from = nev; blocks(60); check(arp_ons(from, 0, 0, 0, 0, 10) == 0 && agp_st.arp_run == 0, "LATCH off: what was latched goes, the arp stops"); }

  /* DENSITY: 100 brings the silent layers in (an octave down and up); 0 leaves the first layer one hit */
  agp_set.arp[0].density = 100; blocks(1);
  agp_post(PE_KEY, key_of(60), 100);
  { int from = nev, nt[200], ly[200]; blocks(22 * 16 + 4); int n = arp_ons(from, 0, nt, 0, ly, 200), lo = 0, hi = 0, mid = 0;
    for (int i = 0; i < n; i++) { if (nt[i] == 48) lo++; else if (nt[i] == 72) hi++; else if (nt[i] == 60) mid++; }
    snprintf(m, sizeof m, "DENSITY 100: every step of all three layers (%d at C3, %d at C4, %d at C5 in a bar)", lo, mid, hi);
    check(lo >= 15 && mid >= 15 && hi >= 15, m); }
  agp_set.arp[0].density = 0; blocks(22 * 2);
  { int from = nev; blocks(22 * 32); int n = arp_ons(from, 0, 0, 0, 0, 200);
    snprintf(m, sizeof m, "DENSITY 0: one hit a bar (%d in two bars)", n); check(n == 2, m); }
  agp_set.arp[0].density = 50;
  agp_post(PE_KEY, key_of(60), 0); blocks(100);

  /* WONKY RHYTHM: its three layers at their own lengths: sixteenths, dotted eighths (64.6 blocks), triplets (43.1) */
  agp_set.arp[0].preset = 9;
  agp_post(PE_KEY, key_of(60), 100); agp_post(PE_KEY, key_of(64), 100);
  { int from = nev, nt[400], at[400], ly[400]; blocks(22 * 48);
    int n = arp_ons(from, 0, nt, at, ly, 400), cnt[3] = { 0, 0, 0 }, wrong = 0, last[3] = { -1, -1, -1 };
    for (int i = 0; i < n; i++) {
      int l = ly[i]; cnt[l]++;
      int want = l == 0 ? 0 : l == 1 ? -12 : 12;
      if (nt[i] != 60 + want && nt[i] != 64 + want) wrong++;
      if (last[l] >= 0) { double g = (double)(at[i] - last[l]) * 256.0 / 44100.0 * 8.0;   /* in sixteenths */
        double unit = l == 0 ? 1.0 : l == 1 ? 3.0 : 4.0 / 3.0;
        double k = g / unit; if (fabs(k - floor(k + 0.5)) * unit > 0.1) wrong++; }
      last[l] = at[i];
    }
    /* three bars: layer 1 11 of 16 a bar = 33; layer 2 8 of 16 dotted eighths (12 beats) = 8; layer 3 8 of 24 triplets (8 beats) = 12 */
    snprintf(m, sizeof m, "WONKY RHYTHM, 3 bars: %d / %d / %d notes a layer (want about 33 / 8 / 12), %d off their grid or octave", cnt[0], cnt[1], cnt[2], wrong);
    check(cnt[0] >= 32 && cnt[0] <= 34 && cnt[1] >= 7 && cnt[1] <= 9 && cnt[2] >= 11 && cnt[2] <= 13 && !wrong, m); }
  agp_post(PE_KEY, key_of(60), 0); agp_post(PE_KEY, key_of(64), 0); blocks(100);
  agp_set.arp[0].preset = 0;

  /* (0.7) the pad's ARP screen moves a layer on from its preset: hits taken off or added (on top of DENSITY), turned
     later, muted */
  { int32_t st, tr, ln; uint32_t b;
    agp_set.arp[0].lhits[0] = -8; agp_arp_layer(0, 0, &st, &b, &tr, &ln);
    snprintf(m, sizeof m, "BASIC 16THS' first layer, 8 hits taken off: %04X (want 5555, every other step)", b); check(st == 16 && b == 0x5555u, m);
    agp_set.arp[0].lturn[0] = 1; agp_arp_layer(0, 0, &st, &b, &tr, &ln);
    snprintf(m, sizeof m, "and turned a step later: %04X (want AAAA)", b); check(b == 0xAAAAu, m);
    agp_set.arp[0].lturn[0] = 17; agp_arp_layer(0, 0, &st, &b, &tr, &ln);
    snprintf(m, sizeof m, "turned 17 steps of 16: as one (%04X)", b); check(b == 0xAAAAu, m);
    agp_set.arp[0].lturn[0] = 0;
    agp_set.arp[0].lhits[1] = 4; agp_arp_layer(0, 1, &st, &b, &tr, &ln);
    snprintf(m, sizeof m, "its silent second layer, 4 hits added: %04X (want 1111, an octave down)", b); check(b == 0x1111u && tr == -12, m);
    agp_set.arp[0].lhits[0] = 32; agp_arp_layer(0, 0, &st, &b, &tr, &ln);
    snprintf(m, sizeof m, "hits added past every step: %04X (all 16)", b); check(b == 0xFFFFu, m);
    agp_set.arp[0].lhits[0] = -32; agp_arp_layer(0, 0, &st, &b, &tr, &ln);
    snprintf(m, sizeof m, "taken off past none: %04X (none)", b); check(b == 0u, m);
    agp_set.arp[0].density = 0; agp_set.arp[0].lhits[0] = 3; agp_arp_layer(0, 0, &st, &b, &tr, &ln);
    snprintf(m, sizeof m, "DENSITY 0 keeps one hit, 3 added: %04X (want 1111)", b); check(b == 0x1111u, m);
    agp_set.arp[0].density = 50; agp_set.arp[0].lhits[0] = -8; }
  /* muted: the layer plays nothing, the other plays on; back: both */
  { int32_t into; check(agp_arp_now(0, 0, &into) == -1, "the playhead: none while the arp is not playing");
    agp_set.arp[0].lmute = 1;
    agp_post(PE_KEY, key_of(60), 100);
    int from = nev, ly[100]; blocks(22 * 16 + 4); int n = arp_ons(from, 0, 0, 0, ly, 100), c0 = 0, c1 = 0;
    for (int i = 0; i < n; i++) { if (ly[i] == 0) c0++; else if (ly[i] == 1) c1++; }
    snprintf(m, sizeof m, "layer 1 muted: %d notes from it, %d from layer 2 in a bar and a step (want 0, and 4 or 5)", c0, c1); check(c0 == 0 && c1 >= 4 && c1 <= 5, m);
    int s = agp_arp_now(0, 0, &into);
    snprintf(m, sizeof m, "the playhead goes on under a muted layer: step %d, %d ticks in", s, (int)into); check(s >= 0 && s < 16 && into >= 0 && into < 24, m);
    agp_set.arp[0].lmute = 0;
    from = nev; blocks(22 * 16); n = arp_ons(from, 0, 0, 0, ly, 100); c0 = c1 = 0;
    for (int i = 0; i < n; i++) { if (ly[i] == 0) c0++; else if (ly[i] == 1) c1++; }
    snprintf(m, sizeof m, "back: %d and %d in a bar (want 8 and 4)", c0, c1); check(c0 >= 7 && c0 <= 9 && c1 >= 3 && c1 <= 5, m);
    /* the playhead: where it was plus the time gone; 11 blocks are half a sixteenth (12 ticks) */
    int s0 = agp_arp_now(0, 0, &into), i0 = (int)into; blocks(11); int s1 = agp_arp_now(0, 0, &into), i1 = (int)into;
    int moved = (s1 - s0 + 16) % 16 * 24 + i1 - i0;
    snprintf(m, sizeof m, "the playhead after 11 blocks: %d ticks on (want 12, within 1)", moved); check(moved >= 11 && moved <= 13, m);
    agp_post(PE_KEY, key_of(60), 0); blocks(100); }
  for (int l = 0; l < AGA_LAYERS; l++) { agp_set.arp[0].lhits[l] = 0; agp_set.arp[0].lturn[l] = 0; }

  /* a second arp joins the first one's grid */
  agp_set.arp[0].latch = 1; agp_set.arp[1].on = 1; agp_set.arp[1].latch = 1; blocks(1);
  agp_post(PE_KEY, key_of(60), 100); blocks(2); agp_post(PE_KEY, key_of(60), 0); blocks(37);
  agp_post(PE_SELECT, 1, 0); agp_post(PE_KEY, key_of(67), 100); blocks(2); agp_post(PE_KEY, key_of(67), 0);
  { int from = nev, a0[100], a1[100]; blocks(22 * 8);
    int n0 = arp_ons(from, 0, 0, a0, 0, 100), n1 = arp_ons(from, 1, 0, a1, 0, 100), same_b = 0;
    for (int i = 0; i < n1; i++) for (int j = 0; j < n0; j++) if (a1[i] == a0[j]) { same_b++; break; }
    snprintf(m, sizeof m, "a second track's arp joins the first's grid: %d of its %d notes with the first's (%d)", same_b, n1, n0);
    check(n1 >= 6 && same_b == n1, m); }
  agp_post(PE_PANIC, 0, 0); blocks(2);
  { int from = nev; blocks(60); check(arp_ons(from, -1, 0, 0, 0, 10) == 0 && agp_st.arp_run == 0 && ag_st.voices == 0, "panic: every arp stops"); }
  /* (the arp's notes: track 0 was checked above) */
  agp_set.arp[1].on = 0; agp_set.arp[1].latch = 0; agp_post(PE_SELECT, 0, 0); blocks(2);

  /* the sound changed under a latched arp: it plays on, with the new sound */
  agp_post(PE_KEY, key_of(60), 100); blocks(2); agp_post(PE_KEY, key_of(60), 0); blocks(5);
  agp_post(PE_TRACK_OFF, 0, 0); ag_prm.tr[0].sound = 1; blocks(2);
  { int from = nev; blocks(22 * 4); int n = arp_ons(from, 0, 0, 0, 0, 20);
    snprintf(m, sizeof m, "the sound changed under a latched arp: it plays on (%d notes)", n); check(n >= 3, m); }
  agp_set.arp[0].latch = 0; blocks(100); ag_prm.tr[0].sound = 0;

  /* chords into the arp: one key, its chord arpeggiated */
  agp_set.ch[0].on = 1; agp_set.arp[0].pattern = AGA_UP; blocks(1);
  agp_post(PE_KEY, key_of(60), 100);
  { int from = nev, nt[64]; blocks(22 * 7); int n = arp_ons(from, 0, nt, 0, 0, 64), ok = n >= 6;
    static const int W[3] = { 60, 63, 67 };
    for (int i = 0; i < 6 && ok; i++) if (nt[i] != W[i % 3]) ok = 0;
    char g[80]; list(g, sizeof g, nt, n < 6 ? n : 6);
    snprintf(m, sizeof m, "chords into the arp: one key, C minor arpeggiated: %s", g); check(ok, m); }
  /* the arp turned off under the held key: its chord sounds; back on: the arp again */
  agp_set.arp[0].on = 0; blocks(3);
  { int on = 0; for (int v = 0; v < AG_VOICES; v++) if (ag_st.v_track[v] == 0 && ag_st.v_amp[v] > 0.001f) on++;
    int from = nev; blocks(22 * 3); int n = arp_ons(from, 0, 0, 0, 0, 10);
    snprintf(m, sizeof m, "ARP off under a held key: its chord sounds (%d voices), no arp notes (%d)", on, n); check(on >= 3 && n == 0, m); }
  agp_set.arp[0].on = 1;
  { int from = nev; blocks(22 * 3); int n = arp_ons(from, 0, 0, 0, 0, 10); check(n >= 2, "ARP on again: the held chord goes back to it"); }
  /* its notes move with the key's pressure */
  agp_set.key_press = 1; agp_post(PE_KPRESS, key_of(60), 120); blocks(30);
  { float pr = -1; for (int v = 0; v < AG_VOICES; v++) if (ag_st.v_track[v] == 0 && ag_st.v_amp[v] > 0.01f && ag_st.v_press[v] > pr) pr = ag_st.v_press[v];
    snprintf(m, sizeof m, "the arp's notes press with the key (%.2f)", pr); check(pr > 0.8f, m); }
  agp_post(PE_KEY, key_of(60), 0); blocks(100);
  agp_set.ch[0].on = 0; agp_set.arp[0].pattern = AGA_PRESET;

  /* a kit: the arp repeats its drums, no layer an octave away even with all of them in */
  agp_set.arp[3].on = 1; agp_set.arp[3].density = 100; agp_post(PE_SELECT, 3, 0); blocks(1);
  agp_post(PE_KEY, 0, 100);
  { int from = nev, nt[200]; blocks(22 * 8); int n = arp_ons(from, 3, nt, 0, 0, 200), kicks = 0;
    for (int i = 0; i < n; i++) if (nt[i] == 36) kicks++;
    snprintf(m, sizeof m, "a kit: the arp rolls its kick on every layer (%d of %d notes the kick)", kicks, n); check(n >= 16 && kicks == n, m); }
  agp_post(PE_KEY, 0, 0); blocks(100);
  /* a mono bass: the arp plays it */
  agp_set.arp[2].on = 1; agp_post(PE_SELECT, 2, 0); blocks(1);
  agp_post(PE_KEY, key_of(48), 100); agp_post(PE_KEY, key_of(55), 100);
  { int from = nev; blocks(22 * 6); int n = arp_ons(from, 2, 0, 0, 0, 50); snprintf(m, sizeof m, "a mono bass: the arp plays it (%d notes)", n); check(n >= 5, m); }
  agp_post(PE_KEY, key_of(48), 0); agp_post(PE_KEY, key_of(55), 0); blocks(400);
  check(ag_st.voices == 0, "and everything ends");

  /* ===================================================================== (0.6) the pad's CHORDS screen */
  reset();                                           /* C minor; SEQ off on every track */
  { int32_t nt; uint32_t ivs; char nm[16];
    int n = agp_scr_chord(0, 0, 2, &nt, &ivs); agp_chord_name(nt, ivs, n, nm);
    snprintf(m, sizeof m, "screen column I, triad: %s on %d (want Cm on 48: the pad's lowest C)", nm, nt); check(n == 3 && nt == 48 && !strcmp(nm, "Cm"), m);
    n = agp_scr_chord(0, 4, 3, &nt, &ivs); agp_chord_name(nt, ivs, n, nm);
    snprintf(m, sizeof m, "column v, seventh: %s on %d (want Gm7 on 55)", nm, nt); check(n == 4 && nt == 55 && !strcmp(nm, "Gm7"), m);
    n = agp_scr_chord(0, 2, 4, &nt, &ivs); agp_chord_name(nt, ivs, n, nm);
    snprintf(m, sizeof m, "column III, ninth: %s (want Ebmaj9)", nm); check(n == 5 && !strcmp(nm, "Ebmaj9"), m);
    check(agp_scr_chord(3, 0, 2, &nt, &ivs) == 0, "a kit has no chord columns");
    int32_t st[16]; n = agp_strings(0, st, 16); char g[80]; int sv[16]; for (int i = 0; i < n; i++) sv[i] = st[i]; list(g, sizeof g, sv, n);
    snprintf(m, sizeof m, "no chord heard yet: the strip strums the key's first triad from 60 up two octaves: %s", g);
    check(n == 7 && st[0] == 60 && st[1] == 63 && st[6] == 84, m); }
  { int32_t nt; uint32_t ivs; agp_scr_chord(0, 4, 3, &nt, &ivs);
    int from = nev, got[16];
    agp_post(PE_SCR_ON, 0 | 3 << 4, nt | 200 << 7); blocks(2);
    int n = ons(from, 0, got, 0, 0, 16); sorti(got, n);
    int w[] = { 55, 58, 62, 65 }; char g[80]; list(g, sizeof g, got, n);
    snprintf(m, sizeof m, "a finger on column v's seventh, SEQ off: Gm7 sounds (%s)", g); check(n == 4 && same(got, w, 4), m);
    agp_post(PE_SCR_EXPR, 0, 250 | 128 << 8); blocks(30);
    float pr = -1; for (int v = 0; v < AG_VOICES; v++) if (ag_st.v_track[v] == 0 && ag_st.v_amp[v] > 0.01f && ag_st.v_press[v] > pr) pr = ag_st.v_press[v];
    snprintf(m, sizeof m, "its pressure swells the whole chord (%.2f)", pr); check(pr > 0.9f, m);
    int32_t st[16]; n = agp_strings(0, st, 16);
    snprintf(m, sizeof m, "the strip follows the chord heard: %d strings, the first %d (want 8 from D 62)", n, n ? st[0] : -1); check(n == 8 && st[0] == 62 && st[7] == 82, m);
    agp_post(PE_SCR_OFF, 0, 128); blocks(400);
    check(ag_st.voices == 0, "the finger lets go: the chord ends"); }
  agp_set.ch[0].on = 1; agp_set.ch[0].cplx = AGC_NINTH;
  { int from = nev, got[16];
    agp_post(PE_SCR_ON, 1 | 2 << 4, 48 | 200 << 7); blocks(2);
    int n = ons(from, 0, got, 0, 0, 16);
    snprintf(m, sizeof m, "SEQ on at NINTH: the screen's triad zone still plays a triad (%d notes)", n); check(n == 3, m);
    from = nev; agp_post(PE_SCR_ON, 2 | 1 << 4, 67 | 200 << 7); blocks(2);
    n = ons(from, 0, got, 0, 0, 16);
    snprintf(m, sizeof m, "a string of the strip: one note though SEQ is on (%d: %d)", n, n ? got[0] : -1); check(n == 1 && got[0] == 67, m);
    agp_post(PE_SCR_OFF, 1, 128); agp_post(PE_SCR_OFF, 2, 128); blocks(400); }
  agp_set.ch[0].on = 0;
  /* a finger strums eight strings: each rings on, the oldest past six lets go */
  { int from = nev, offs = 0;
    static const int S[8] = { 60, 63, 67, 72, 75, 79, 84, 87 };
    for (int i = 0; i < 8; i++) { agp_post(PE_SCR_ON, 3 | 1 << 4, S[i] | 180 << 7); blocks(1); }
    int n = ons(from, 0, 0, 0, 0, 32);
    for (int i = from; i < nev; i++) if (!EV[i].on) offs++;   /* (a note off: no track) */
    snprintf(m, sizeof m, "a strum across eight strings: %d notes, %d let go while it strums (want 8, 2)", n, offs); check(n == 8 && offs == 2, m);
    agp_post(PE_SCR_ON, 3 | 1 << 4, 87 | 180 << 7); blocks(1);
    int n2 = ons(from, 0, 0, 0, 0, 32), offs2 = 0;
    for (int i = from; i < nev; i++) if (!EV[i].on) offs2++;
    snprintf(m, sizeof m, "the same string again: struck again, nothing else lets go (%d notes, %d offs)", n2, offs2); check(n2 == 9 && offs2 == 3, m);
    agp_post(PE_SCR_OFF, 3, 128); blocks(400);
    check(ag_st.voices == 0, "the strumming finger lets go: its strings end"); }
  /* one report crossed four strings (PE_SCR_GAP 10 ms): they start 10 ms apart, a strum; the let-go that came with them
     comes a gap after the last */
  { int from = nev, b0 = blk, at[8], offb = -1;
    agp_post(PE_SCR_GAP, 7, 10);
    static const int S[4] = { 60, 63, 67, 72 };
    for (int i = 0; i < 4; i++) agp_post(PE_SCR_ON, 7 | 1 << 4, S[i] | 180 << 7);
    agp_post(PE_SCR_OFF, 7, 128);
    blocks(12);
    int n = ons(from, 0, 0, at, 0, 8);
    for (int i = from; i < nev; i++) if (!EV[i].on && offb < 0) offb = EV[i].blk;
    snprintf(m, sizeof m, "four strings crossed in one report, 10 ms apart: blocks %d %d %d %d (want 0 1 3 5), the let-go a gap after the last at %d (6)",
             n > 0 ? at[0] - b0 : -1, n > 1 ? at[1] - b0 : -1, n > 2 ? at[2] - b0 : -1, n > 3 ? at[3] - b0 : -1, offb - b0);
    check(n == 4 && at[0] - b0 == 0 && at[1] - b0 == 1 && at[2] - b0 == 3 && at[3] - b0 == 5 && offb - b0 == 6, m);
    blocks(400); check(ag_st.voices == 0, "and they all end"); }
  /* a new touch under the same finger while its last one's strings still wait: they come first, then the new one */
  { agp_post(PE_SCR_GAP, 8, 30); agp_post(PE_SCR_ON, 8 | 1 << 4, 60 | 180 << 7); agp_post(PE_SCR_ON, 8 | 1 << 4, 63 | 180 << 7);
    agp_post(PE_SCR_ON, 8 | 1 << 4, 67 | 180 << 7); agp_post(PE_SCR_OFF, 8, 128); blocks(1);
    int from = nev;
    agp_post(PE_SCR_ON, 8 | 2 << 4, 48 | 200 << 7); blocks(2);
    int got[16], n = ons(from, 0, got, 0, 0, 16), chord = 0, str = 0;
    for (int i = 0; i < n; i++) { if (got[i] == 48 || got[i] == 51 || got[i] == 55) chord++; if (got[i] == 63 || got[i] == 67) str++; }
    blocks(10);
    int live = 0; for (int v = 0; v < AG_VOICES; v++) if (ag_st.v_track[v] == 0 && ag_st.v_amp[v] > 0.001f) live++;
    snprintf(m, sizeof m, "the same finger again: its waiting strings (%d) and let-go first, then its chord (%d notes, %d voices on)", str, chord, live);
    check(str == 2 && chord == 3, m);
    agp_post(PE_SCR_OFF, 8, 128); blocks(400); check(ag_st.voices == 0, "and everything ends"); }
  /* the arp: a column's chord goes to it, a string does not */
  agp_set.arp[0].on = 1; blocks(1);
  { agp_post(PE_SCR_ON, 4 | 2 << 4, 48 | 200 << 7); blocks(2);
    int held = agp_st.arp_held[0], from = nev;
    agp_post(PE_SCR_ON, 5 | 1 << 4, 72 | 200 << 7); blocks(2);
    int direct = 0; for (int i = from; i < nev; i++) if (EV[i].on && EV[i].id < 0x100u && EV[i].note == 72) direct++;
    snprintf(m, sizeof m, "ARP on: a column's triad held by the arp (%d notes), a string played straight (%d)", held, direct); check(held == 3 && direct == 1, m);
    agp_post(PE_SCR_OFF, 4, 128); agp_post(PE_SCR_OFF, 5, 128); blocks(400);
    check(ag_st.voices == 0 && !agp_st.arp_run, "both let go: the arp stops, nothing rings"); }
  agp_set.arp[0].on = 0;
  /* the pad goes away under a held chord: it lets go */
  agp_post(PE_SCR_ON, 6 | 4 << 4, 48 | 200 << 7); blocks(2); agp_post(PE_LINK_LOST, 0, 0); blocks(400);
  check(ag_st.voices == 0, "the pad goes away under a screen chord: it lets go");

  /* every preset at every pattern and density: no hang, no stuck note */
  { int stuck = 0, played = 0;
    for (int p = 0; p < AGA_PRESETS; p++)
      for (int pat = 0; pat < AGA_PATS; pat += 3)
        for (int d = 0; d <= 100; d += 50) {
          reset(); agp_set.arp[0].on = 1; agp_set.arp[0].preset = p; agp_set.arp[0].pattern = pat; agp_set.arp[0].density = d; agp_set.arp[0].octaves = 1 + (p & 3);
          blocks(1);
          agp_post(PE_KEY, key_of(60), 90); agp_post(PE_KEY, key_of(63), 90); agp_post(PE_KEY, key_of(67), 90);
          blocks(150);
          played += arp_ons(0, 0, 0, 0, 0, 1000);
          agp_post(PE_KEY, key_of(60), 0); agp_post(PE_KEY, key_of(63), 0); agp_post(PE_KEY, key_of(67), 0);
          blocks(1500);
          if (ag_st.voices != 0 || agp_st.arp_run) stuck++;
        }
    snprintf(m, sizeof m, "every preset x pattern x density: %d notes, %d left anything sounding", played, stuck); check(played > 1000 && !stuck, m); }

  printf("%d of %d checks passed\n", checks - fails, checks);
  return fails != 0;
}
