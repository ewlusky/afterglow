/* arp_check - holds band/band_arp.c to band/arpeggiator.md with made-up key patterns. Prints one line a case and
 * "N of M cases pass"; exit code 0 only when all pass. A drafting model does not change this file; its owner changes it
 * only to follow a measurement of the original (22 Dec: priority, swing, gate over 1, hold, retrigger off).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "../band/band_arp.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#define TOL 1e-6
typedef struct { double t; int key; double strike; int on; } act;      /* a key action at time t */
static band_arp_event got[8192]; static int ng;
static int cases, passed;
/* plays the actions over total seconds in calls of at most block seconds (cut at every action), keeps every event */
static void play(const band_arp_set *s, const act *A, int na, double total, double block, unsigned seed) {
  band_arp a; band_arp_init(&a, seed); double now = 0; int k = 0; ng = 0;
  while (now < total - 1e-12) {
    while (k < na && A[k].t <= now + 1e-12) { band_arp_key(&a, s, A[k].key, A[k].strike, A[k].on); k++; }
    double end = now + block; if (k < na && A[k].t < end - 1e-12) end = A[k].t; if (end > total) end = total;
    band_arp_event ev[256]; int n = band_arp_run(&a, s, end - now, ev, 256);
    for (int i = 0; i < n && ng < 8192; i++) { got[ng] = ev[i]; got[ng].t += now; ng++; }
    now = end;
  }
}
static band_arp_set base(void) {
  band_arp_set s; memset(&s, 0, sizeof s);
  s.power = 1; s.input = 1; s.mode = ARP_FWD; s.priority = ARP_LOWEST; s.range = 1; s.step = 0.125; s.gate = 0.5;
  s.length = 16; s.retrig = 1; return s;
}
static const act chord[] = { { 0, 64, 0.9, 1 }, { 0, 60, 0.5, 1 }, { 0, 67, 0.7, 1 } };
/* the note starts, in order: compare keys and times (and strikes when strike != NULL) */
static int starts(const char *name, const int *keys, const double *times, int n, const double *strikes) {
  int j = 0, ok = 1; char why[200] = "";
  for (int i = 0; i < ng && ok; i++) if (got[i].on) {
    if (j >= n) break;
    if (got[i].key != keys[j] || fabs(got[i].t - times[j]) > TOL || (strikes && fabs(got[i].strike - strikes[j]) > TOL)) {
      snprintf(why, sizeof why, "note %d: key %d at %.6f s (strike %.3f), wanted key %d at %.6f s", j + 1, got[i].key, got[i].t, got[i].strike, keys[j], times[j]); ok = 0; }
    j++;
  }
  if (ok && j < n) { snprintf(why, sizeof why, "only %d notes started, wanted %d", j, n); ok = 0; }
  cases++; passed += ok; printf("%s  %s%s%s\n", ok ? "pass" : "FAIL", name, ok ? "" : ": ", why); return ok;
}
static int check(const char *name, int ok, const char *why) { cases++; passed += ok; printf("%s  %s%s%s\n", ok ? "pass" : "FAIL", name, ok ? "" : ": ", ok ? "" : why); return ok; }
static void grid(double *t, int n, double step) { for (int i = 0; i < n; i++) t[i] = i * step; }
#define LATE (576.0 / 44100)   /* the page counts its steps from 576 frames after its load (measured: retrigger off) */

int main(void) {
  band_arp_set s; double t[64]; char why[300];
  { s = base(); play(&s, chord, 3, 1.0, 1.0, 1); int k[] = { 60, 64, 67, 60, 64, 67, 60, 64 }; double st[] = { .5, .9, .7, .5, .9, .7, .5, .9 }; grid(t, 8, .125); starts("Lowest rises, every step, strikes kept", k, t, 8, st); }
  { s = base(); s.priority = ARP_HIGHEST; play(&s, chord, 3, 1.0, 1.0, 1); int k[] = { 67, 64, 60, 67, 64, 60 }; grid(t, 6, .125); starts("Highest falls", k, t, 6, NULL); }
  { s = base(); s.priority = ARP_NEWEST; play(&s, chord, 3, 1.0, 1.0, 1); int k[] = { 64, 60, 67, 64, 60, 67 }; grid(t, 6, .125); starts("Newest: the order of pressing", k, t, 6, NULL); }
  { s = base(); s.priority = ARP_OLDEST; play(&s, chord, 3, 1.0, 1.0, 1); int k[] = { 67, 60, 64, 67, 60, 64 }; grid(t, 6, .125); starts("Oldest: the order of pressing, reversed", k, t, 6, NULL); }
  { s = base(); s.priority = ARP_HARDEST; play(&s, chord, 3, 1.0, 1.0, 1); int k[] = { 64, 67, 60, 64, 67, 60 }; grid(t, 6, .125); starts("Hardest first", k, t, 6, NULL); }
  { s = base(); s.priority = ARP_SOFTEST; play(&s, chord, 3, 1.0, 1.0, 1); int k[] = { 60, 67, 64, 60, 67, 64 }; grid(t, 6, .125); starts("Softest first", k, t, 6, NULL); }
  { s = base(); s.range = 2; play(&s, chord, 3, 1.0, 1.0, 1); int k[] = { 60, 64, 67, 72, 76, 79, 60, 64 }; grid(t, 8, .125); starts("Range 2, Lowest", k, t, 8, NULL); }
  { s = base(); s.range = 2; s.priority = ARP_HIGHEST; play(&s, chord, 3, 1.0, 1.0, 1); int k[] = { 67, 64, 60, 79, 76, 72, 67 }; grid(t, 7, .125); starts("Range 2, Highest", k, t, 7, NULL); }
  { s = base(); s.range = 4; act hi[] = { { 0, 100, .8, 1 }, { 0, 110, .8, 1 } }; play(&s, hi, 2, 1.0, 1.0, 1); int k[] = { 100, 110, 112, 122, 124, 100 }; grid(t, 6, .125); starts("Range 4 leaves out keys above 127", k, t, 6, NULL); }
  { s = base(); s.mode = ARP_FWDREV; play(&s, chord, 3, 1.0, 1.0, 1); int k[] = { 60, 64, 67, 64, 60, 64, 67, 64 }; grid(t, 8, .125); starts("FwdRev does not play the ends twice", k, t, 8, NULL); }
  { s = base(); s.mode = ARP_FWDREV; play(&s, chord, 2, 1.0, 1.0, 1); int k[] = { 60, 64, 60, 64, 60 }; grid(t, 5, .125); starts("FwdRev with two keys alternates", k, t, 5, NULL); }
  { s = base(); s.mode = ARP_MANUAL; s.length = 4; s.lane[0] = .1f; s.lane[1] = .9f; s.lane[2] = .5f; s.lane[3] = .34f;
    play(&s, chord, 3, 1.0, 1.0, 1); int k[] = { 60, 67, 64, 64, 60, 67, 64, 64 }; grid(t, 8, .125); starts("Manual: the lane's value picks the note", k, t, 8, NULL); }
  { s = base(); s.swing = 1; s.gate = .25; play(&s, chord, 3, 1.0, 1.0, 1); int k[] = { 60, 64, 67, 60, 64 }; double tt[] = { .0625, .125, .3125, .375, .5625 };
    int ok = starts("Swing 1 moves the 1st, 3rd ... note half a step late", k, tt, 5, NULL);
    double off[2] = { -1, -1 }; for (int i = 0; i < ng; i++) if (!got[i].on) { if (got[i].key == 60 && off[0] < 0) off[0] = got[i].t; if (got[i].key == 64 && off[1] < 0) off[1] = got[i].t; }
    snprintf(why, sizeof why, "the first notes end at %.6f and %.6f s, wanted 0.078125 and 0.171875", off[0], off[1]);
    if (ok) check("a swung note lasts gate x its own swung step", fabs(off[0] - .078125) < TOL && fabs(off[1] - .171875) < TOL, why); }
  { s = base(); s.gate = 1.5; play(&s, chord, 3, .5, .5, 1); int ok = 0, early = 0;
    for (int i = 0; i < ng; i++) { if (!got[i].on && got[i].key == 60 && fabs(got[i].t - .1875) < TOL) ok = 1; if (!got[i].on && got[i].t < .1875 - TOL) early = 1; }
    check("gate 1.5: a note sounds on half a step past the next start", ok && !early, "wanted the end of 60 at 0.1875 s and no end before it"); }
  { s = base(); s.retrig = 0; act A[] = { { .3, 60, .5, 1 } }; play(&s, A, 1, .7, .7, 1); double tt[] = { .375 + LATE, .5 + LATE, .625 + LATE }; int k[] = { 60, 60, 60 };
    starts("retrigger off: the first note waits for the clock's next step", k, tt, 3, NULL); }
  { s = base(); s.gate = .3; play(&s, chord, 3, .5, .5, 1); int ok = 1; for (int i = 0; i < ng; i++) if (!got[i].on) { double on = -1; for (int j = i - 1; j >= 0; j--) if (got[j].on && got[j].key == got[i].key) { on = got[j].t; break; } if (fabs(got[i].t - on - .0375) > TOL) ok = 0; }
    check("gate 0.3: each note lasts 0.3 of a step", ok, "a note's length is not 0.0375 s"); }
  { s = base(); s.gate = 1; play(&s, chord, 3, .4, .4, 1); int ok = 0;
    for (int i = 0; i + 1 < ng; i++) if (got[i].on && got[i].key == 64 && fabs(got[i].t - .125) < TOL) ok = !got[i + 1].on && got[i + 1].key == 60 && fabs(got[i + 1].t - .125) < TOL;
    check("gate 1: the old note ends just after the next starts", ok, "wanted at 0.125 s: start of 64, then end of 60"); }
  { s = base(); s.gate = 1; act one[] = { { 0, 62, .8, 1 } }; play(&s, one, 1, .3, .3, 1); int ok = 0;
    for (int i = 0; i + 1 < ng; i++) if (!got[i].on && fabs(got[i].t - .125) < TOL) ok = got[i + 1].on && fabs(got[i + 1].t - .125) < TOL;
    check("gate 1, the same key again: its end comes first", ok, "wanted at 0.125 s: end of 62, then start of 62"); }
  { s = base(); act A[] = { { 0, 64, .9, 1 }, { 0, 60, .5, 1 }, { 0, 67, .7, 1 }, { .3, 67, 0, 0 }, { .55, 60, 0, 0 }, { .55, 64, 0, 0 } };
    play(&s, A, 6, 1.0, 1.0, 1); int k[] = { 60, 64, 67, 60, 64 }; grid(t, 5, .125); int ok = starts("a released key leaves the arpeggio from the next step", k, t, 5, NULL);
    int last = 0, lateon = 0; for (int i = 0; i < ng; i++) { if (got[i].on && got[i].t > .55) lateon = 1; if (!got[i].on && got[i].key == 64 && fabs(got[i].t - (.5 + .5 * .125)) < TOL) last = 1; }
    if (ok) check("the last release stops the arpeggio; the sounding note plays out its gate", last && !lateon, "wanted the end of 64 at 0.5625 s (its gate) and no start after it"); }
  { s = base(); s.hold = 1; act A[] = { { 0, 60, .5, 1 }, { 0, 64, .5, 1 }, { .2, 60, 0, 0 }, { .2, 64, 0, 0 }, { 1.05, 72, .6, 1 } }; /* 72 starts the arpeggio again at 1.05 s */
    play(&s, A, 5, 1.5, 1.5, 1); int k[] = { 60, 64, 60, 64, 60, 64, 60, 64, 60, 72, 72, 72 }; grid(t, 9, .125); t[9] = 1.05; t[10] = 1.175; t[11] = 1.3; starts("hold: releases ignored, a new key after all are up replaces them", k, t, 12, NULL); }
  { /* hold switched off: the keys that are up leave; none left = the arpeggio stops at once */
    s = base(); s.hold = 1; band_arp a; band_arp_init(&a, 1); band_arp_event ev[64]; int n = 0, ons = 0, endat = 0, late = 0;
    band_arp_key(&a, &s, 60, .5, 1); band_arp_key(&a, &s, 64, .5, 1); n = band_arp_run(&a, &s, .2, ev, 64);
    band_arp_key(&a, &s, 60, 0, 0); band_arp_key(&a, &s, 64, 0, 0); n += band_arp_run(&a, &s, .2, ev + n, 64 - n);
    band_arp_set s2 = s; s2.hold = 0; int m = band_arp_run(&a, &s2, .5, ev + n, 64 - n);
    for (int i = 0; i < n; i++) ons += ev[i].on;
    for (int i = n; i < n + m; i++) { if (ev[i].on) late++; else if (ev[i].key == 64) endat = 1; }
    snprintf(why, sizeof why, "%d notes before, %d after hold went off, sounding 64 ended: %d", ons, late, endat);
    check("hold off with every key up: the arpeggio stops, the sounding note plays out its gate", ons == 4 && late == 0 && endat == 1 && m == 1, why);
    s = base(); s.hold = 1; band_arp_init(&a, 1); band_arp_key(&a, &s, 60, .5, 1); band_arp_key(&a, &s, 64, .5, 1); n = band_arp_run(&a, &s, .2, ev, 64);
    band_arp_key(&a, &s, 64, 0, 0); n = band_arp_run(&a, &s, .2, ev, 64); s2 = s; s2.hold = 0; m = band_arp_run(&a, &s2, .5, ev, 64);
    int k60 = 0, other = 0; for (int i = 0; i < m; i++) if (ev[i].on) { if (ev[i].key == 60) k60++; else other++; }
    snprintf(why, sizeof why, "after hold went off: %d notes of 60, %d of other keys (wanted 4 and 0)", k60, other);
    check("hold off with a key still down: only that key plays on", k60 == 4 && other == 0, why); }
  { s = base(); s.input = 0; band_arp a; band_arp_init(&a, 1); int r = band_arp_key(&a, &s, 60, .5, 1); band_arp_event ev[16]; int n = band_arp_run(&a, &s, .5, ev, 16);
    check("input off: keys go straight through, no notes", r == 1 && n == 0, "band_arp_key must return 1 and run must give nothing");
    s = base(); s.power = 0; band_arp_init(&a, 1); r = band_arp_key(&a, &s, 60, .5, 1); n = band_arp_run(&a, &s, .5, ev, 16);
    check("power off: the same", r == 1 && n == 0, "band_arp_key must return 1 and run must give nothing");
    s = base(); band_arp_init(&a, 1); r = band_arp_key(&a, &s, 60, .5, 1); check("input on: the arpeggiator takes the key", r == 0, "band_arp_key must return 0"); }
  { s = base(); act A[] = { { 0, 60, .5, 1 }, { 0, 60, .8, 1 }, { 0, 64, .5, 1 } }; play(&s, A, 3, .5, .5, 1); int k[] = { 60, 64, 60, 64 }; double st[] = { .8, .5, .8, .5 }; grid(t, 4, .125); starts("a key pressed twice counts once, with its newest strike", k, t, 4, st); }
  { s = base(); s.mode = ARP_RND; int cnt[3] = { 0 }, bad = 0; play(&s, chord, 3, 300 * .125, 1.0, 7); int seq1[300], n1 = 0;
    for (int i = 0; i < ng; i++) if (got[i].on) { int q = got[i].key == 60 ? 0 : got[i].key == 64 ? 1 : got[i].key == 67 ? 2 : -1; if (q < 0) bad = 1; else cnt[q]++; if (n1 < 300) seq1[n1++] = got[i].key; }
    snprintf(why, sizeof why, "counts %d %d %d of 300, other keys %d", cnt[0], cnt[1], cnt[2], bad); check("Rnd: only held keys, each often", !bad && n1 == 300 && cnt[0] > 60 && cnt[1] > 60 && cnt[2] > 60, why);
    play(&s, chord, 3, 300 * .125, .05, 7); int same = 1, n2 = 0; for (int i = 0; i < ng; i++) if (got[i].on) { if (n2 < 300 && got[i].key != seq1[n2]) same = 0; n2++; }
    check("Rnd: the same seed gives the same notes", same && n2 == 300, "a second run with seed 7 differs");
    play(&s, chord, 3, 300 * .125, 1.0, 8); int differ = 0; n2 = 0; for (int i = 0; i < ng; i++) if (got[i].on) { if (n2 < 300 && got[i].key != seq1[n2]) differ = 1; n2++; }
    check("Rnd: another seed gives other notes", differ, "seeds 7 and 8 give the same 300 notes");
    int fwd = 1; for (int i = 0; i < 300; i++) if (seq1[i] != (i % 3 == 0 ? 60 : i % 3 == 1 ? 64 : 67)) fwd = 0; check("Rnd is not Fwd", !fwd, "seed 7 played 60 64 67 in turn"); }
  { s = base(); s.length = 3; s.lane[0] = .2f; s.lane[1] = .5f; s.lane[2] = .8f; band_arp a; band_arp_init(&a, 1); band_arp_event ev[16]; double v[5];
    band_arp_run(&a, &s, .06, ev, 16); v[0] = band_arp_lane(&a); band_arp_run(&a, &s, .13, ev, 16); v[1] = band_arp_lane(&a);
    band_arp_run(&a, &s, .11, ev, 16); v[2] = band_arp_lane(&a); band_arp_run(&a, &s, .13, ev, 16); v[3] = band_arp_lane(&a);
    snprintf(why, sizeof why, "lane %.3f %.3f %.3f %.3f at 0.06 0.19 0.30 0.43 s, wanted 0.2 0.5 0.8 0.2", v[0], v[1], v[2], v[3]);
    check("the lane runs with no keys and starts again after its length", fabs(v[0] - .2) < 1e-6 && fabs(v[1] - .5) < 1e-6 && fabs(v[2] - .8) < 1e-6 && fabs(v[3] - .2) < 1e-6, why);
    s.slew = .5; band_arp_init(&a, 1); band_arp_run(&a, &s, .140625 + LATE, ev, 16); v[0] = band_arp_lane(&a); band_arp_run(&a, &s, .015625, ev, 16); v[1] = band_arp_lane(&a);
    band_arp_run(&a, &s, .03, ev, 16); v[2] = band_arp_lane(&a);
    snprintf(why, sizeof why, "lane %.4f, %.4f, %.4f at 0.140625, 0.15625, 0.18625 s, wanted 0.35, 0.5, 0.5", v[0], v[1], v[2]);
    check("slew 0.5 glides in a straight line over a quarter of the step", fabs(v[0] - .35) < 1e-4 && fabs(v[1] - .5) < 1e-4 && fabs(v[2] - .5) < 1e-6, why); }
  { s = base(); s.length = 2; s.seq_resets_arp = 1; play(&s, chord, 3, 1.0, 1.0, 1); int k[] = { 60, 64, 60, 64, 60, 64 }; grid(t, 6, .125); starts("Seq Resets Arp: back to the first note at the lane's step 1", k, t, 6, NULL); }
  { s = base(); s.length = 4; s.lane[0] = 0; s.lane[1] = .25f; s.lane[2] = .5f; s.lane[3] = .75f; s.arp_resets_seq = 1; band_arp a; band_arp_init(&a, 1); band_arp_event ev[16]; double v[4];
    band_arp_key(&a, &s, 60, .5, 1); band_arp_key(&a, &s, 64, .5, 1); for (int i = 0; i < 4; i++) { band_arp_run(&a, &s, i ? .125 : .0625, ev, 16); v[i] = band_arp_lane(&a); }
    snprintf(why, sizeof why, "lane %.3f %.3f %.3f %.3f in steps 1 to 4, wanted 0 0.25 0 0.25", v[0], v[1], v[2], v[3]);
    check("Arp Resets Seq: the lane back to step 1 at each first note", fabs(v[0]) < 1e-6 && fabs(v[1] - .25) < 1e-6 && fabs(v[2]) < 1e-6 && fabs(v[3] - .25) < 1e-6, why); }
  { s = base(); s.retrig = 1; s.length = 4; s.lane[0] = .1f; s.lane[1] = .2f; s.lane[2] = .3f; s.lane[3] = .4f; band_arp a; band_arp_init(&a, 1); band_arp_event ev[16];
    band_arp_run(&a, &s, .3, ev, 16); band_arp_key(&a, &s, 60, .5, 1); band_arp_run(&a, &s, .01, ev, 16); double v = band_arp_lane(&a);
    snprintf(why, sizeof why, "lane %.3f just after the arpeggio started, wanted 0.1", v); check("Retrigger: the lane back to step 1 when an arpeggio starts", fabs(v - .1) < 1e-6, why); }
  /* the same notes whatever the length of the calls */
  { s = base(); s.swing = .6; s.gate = .8; s.mode = ARP_FWDREV; s.range = 2;
    act A[] = { { 0, 64, .9, 1 }, { 0, 60, .5, 1 }, { .3, 67, .7, 1 }, { .71, 60, 0, 0 }, { 1.3, 64, 0, 0 }, { 1.3, 67, 0, 0 }, { 1.6, 50, .4, 1 } };
    static band_arp_event ref[8192]; play(&s, A, 7, 2.5, 2.5, 3); int nref = ng; memcpy(ref, got, sizeof(band_arp_event) * (size_t)ng); int ok = nref > 10;
    double blocks[] = { 64 / 44100.0, 37 / 44100.0, 1 / 44100.0, .1 };
    for (int b = 0; b < 4 && ok; b++) { play(&s, A, 7, 2.5, blocks[b], 3); if (ng != nref) ok = 0; for (int i = 0; i < ng && ok; i++) if (got[i].on != ref[i].on || got[i].key != ref[i].key || fabs(got[i].t - ref[i].t) > TOL) ok = 0; }
    snprintf(why, sizeof why, "calls of other lengths gave other notes (%d events in one call)", nref); check("calls of any length give the same notes", ok, why); }
  /* a step that falls on the key-up is not played (code reader rack-q15, AR Tricky Tripster 5D): the key event begins its
     block, so the step finds no key. Steps of 1/4, 1/6 and 1/12 s counted down in 64-frame blocks of 88.2 kHz used to
     round a hair short and land just before the key-up */
  { double st[] = { .25, 1 / 6.0, 1 / 12.0 }; int extra = 0, fewer = 0;
    for (int i = 0; i < 3; i++) for (int m = 4; m <= 24; m += 4) {
      s = base(); s.step = st[i]; act A[] = { { .2, 60, .5, 1 }, { .2 + m * st[i], 60, 0, 0 } };
      play(&s, A, 2, .7 + m * st[i], 64 / 88200.0, 1); int on = 0;
      for (int j = 0; j < ng; j++) if (got[j].on) { on++; if (got[j].t > A[1].t - 1e-6) extra++; }
      if (on != m) fewer++; }
    snprintf(why, sizeof why, "%d notes on or after a key-up, %d of 18 holds with another count than their steps", extra, fewer);
    check("a step on the key-up is not played", extra == 0 && fewer == 0, why); }
  printf("%d of %d cases pass\n", passed, cases);
  return passed == cases ? 0 : 1;
}
