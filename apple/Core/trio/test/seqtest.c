/* seqtest.c - the step page (apple/Core/band/band_seq.c) against the code reader's own check numbers and the lab's
 * `steps3` takes, on made-up pages written here: no preset of anyone's pack is in here.
 *   seqtest        every check; exit 0 when all pass
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "../../band/band_seq.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails, checks;
static void check(int ok, const char *what, const char *law, double got) {
  checks++;
  if (!ok) fails++;
  printf("%s %-58s %-34s (%.4g)\n", ok ? "ok  " : "FAIL", what, law, got);
}

/* a page: "Name=value;..." over a Step Seq base, and the first steps of memory 1 as (gate, interval, b3), the rest at rest */
static char *page(const char *changes, int nsteps, const int (*st)[3]) {
  static char xml[16384]; size_t n = 0; char mem[700]; size_t m = 0;
  static const char *const BASE[][2] = {
    { "ArpInputEnable", "on" }, { "ArpHold", "0" }, { "ArpPriority", "Lowest" }, { "ArpRate", "1/16 note" }, { "ArpRange", "1" },
    { "ArpSequenceLength", "8" }, { "ArpSequenceSlew", "0 %" }, { "ArpResetSeq", "on" }, { "ArpRetrig", "on" }, { "ArpMode", "Fwd" }, { "SeqMode", "Step Seq" },
    { "SeqMem", "1" }, { "SeqVar", "50 %" }, { "SeqVelocity", "50 %" }, { "SeqDuration", "50 %" }, { "SeqScale", "1" },
    { "SeqStepShift", "0" }, { "SeqTimeShift", "0 %" }, { "ScaleTransposeFrom", "C" }, { "Scale1Key", "C" }, { "Scale1Type", "Chromatic" }, { "Scale2Key", "D" }, { "Scale2Type", "Chromatic" },
  };
  n += (size_t)snprintf(xml + n, sizeof xml - n, "<SynthPreset><SynthParamTuple name=\"GlobalArpPower\" val=\"1.000000\" />\n"
                        "<NodeStringState name=\"ArpNode\" effect_name=\"Arpeggiator\" effect_class=\"VArpeggiator3\">\n");
  for (size_t i = 0; i < sizeof BASE / sizeof *BASE; i++) {
    const char *v = BASE[i][1], *c = changes; char mine[64]; size_t ln = strlen(BASE[i][0]);
    while (c && *c) {
      const char *e = strchr(c, ';'); size_t len = e ? (size_t)(e - c) : strlen(c);
      if (len > ln && !strncmp(c, BASE[i][0], ln) && c[ln] == '=') { snprintf(mine, sizeof mine, "%.*s", (int)(len - ln - 1), c + ln + 1); v = mine; break; }
      c = e ? e + 1 : 0;
    }
    n += (size_t)snprintf(xml + n, sizeof xml - n, "<EffectParamTuple name=\"%s\" val=\"%s\" />\n", BASE[i][0], v);
  }
  for (int i = 0; i < 32; i++) {
    int g = i < nsteps ? st[i][0] : 1, iv = i < nsteps ? st[i][1] : 0, b3 = i < nsteps ? st[i][2] : 0x7F;
    m += (size_t)snprintf(mem + m, sizeof mem - m, "[7F,%02X,%02X,%02X,7F,7F]", g, 0x80 + iv, b3);
  }
  snprintf(xml + n, sizeof xml - n, "<DSPStringState name=\"node_internal_state\" TargetNodeName=\"VArpeggiator3\">"
           "<DSPParamTuple name=\"Main_Mem_0\" value=\"%s\" /></DSPStringState></NodeStringState></SynthPreset>\n", mem);
  return xml;
}
/* plays the page from a key at frame 0 for `steps` steps of 1/16 at 120 BPM, 44.1 kHz, in spans of at most 32 frames,
   and writes each step's note and strike (0 for none) */
static void run(const band_seq_set *s, int key, int steps, int *note, int *strike) {
  band_seq q; band_seq_event ev[8]; long until = (long)ceil(5512.5 * steps); int k;
  band_seq_init(&q, 44100);
  band_seq_key(&q, s, key, 2, 1.0, 1);
  for (int i = 0; i < steps; i++) note[i] = strike[i] = 0;
  while (q.now < until) {
    long at = q.now; int n, got = band_seq_step(&q, s, 120, 32, ev, 8, &n);
    (void)got;
    for (int i = 0; i < n; i++) if (ev[i].on) {
      k = (int)floor(at / 5512.5 + 1e-6);
      if (k < steps) { note[k] = ev[i].key; strike[k] = (int)lround(ev[i].strike * 127); }
    }
  }
}

/* the lab's arpeggio takes: key 60 (strike 100) at once, 64 (60) and 67 (80) a millisecond and a half later, `steps`
   steps of 1/16 at 120 BPM; each step's note */
static void run3(const band_seq_set *s, int steps, int *note) {
  band_seq q; band_seq_event ev[8]; long until = (long)ceil(5512.5 * steps); int added = 0;
  band_seq_init(&q, 44100);
  band_seq_key(&q, s, 60, 1, 100 / 127.0, 1);
  for (int i = 0; i < steps; i++) note[i] = 0;
  while (q.now < until) {
    long at = q.now; int n;
    if (!added && at >= 44) { band_seq_key(&q, s, 64, 2, 60 / 127.0, 1); band_seq_key(&q, s, 67, 3, 80 / 127.0, 1); added = 1; }
    band_seq_step(&q, s, 120, 32, ev, 8, &n);
    for (int i = 0; i < n; i++) if (ev[i].on) { int k = (int)floor(at / 5512.5 + 1e-6); if (k < steps && !note[k]) note[k] = ev[i].key; }
  }
}

int main(void) {
  band_seq_set s;
  /* the reader's own check: key 60, 8 steps, SeqVelocity 50 %, the counter fresh; three rounds at SeqVar 50 and 35 % */
  { static const int ST[8][3] = { { 1, 0, 0x7F }, { 3, 3, 0xA0 }, { 5, 12, 0x40 }, { 6, -7, 0xFF }, { 4, 7, 0x7F }, { 2, 0, 0xC8 }, { 3, 24, 0x21 }, { 6, -24, 0x7F } };
    static const int W50[24][2] = { { 60, 63 }, { 63, 79 }, { 72, 31 }, { 0 }, { 67, 63 }, { 0 }, { 84, 16 }, { 0 },
                                    { 60, 63 }, { 63, 79 }, { 72, 31 }, { 0 }, { 0 }, { 0 }, { 84, 16 }, { 0 },
                                    { 60, 63 }, { 0 }, { 0 }, { 53, 127 }, { 0 }, { 0 }, { 84, 16 }, { 0 } };
    static const int W35[24][2] = { { 60, 63 }, { 63, 79 }, { 72, 31 }, { 0 }, { 67, 63 }, { 0 }, { 84, 16 }, { 0 },
                                    { 60, 63 }, { 0 }, { 0 }, { 53, 127 }, { 0 }, { 0 }, { 0 }, { 36, 63 },
                                    { 60, 63 }, { 0 }, { 0 }, { 53, 127 }, { 67, 63 }, { 0 }, { 84, 16 }, { 0 } };
    int note[24], strike[24], wrong = 0;
    if (band_seq_read(&s, page("SeqVar=50 %", 8, ST), strlen(page("SeqVar=50 %", 8, ST))) || s.unknown) { printf("FAIL the page did not read (%d unknown)\n", s.unknown); return 1; }
    run(&s, 60, 24, note, strike);
    for (int i = 0; i < 24; i++) wrong += note[i] != W50[i][0] || strike[i] != W50[i][1];
    band_seq_read(&s, page("SeqVar=35 %", 8, ST), strlen(page("SeqVar=35 %", 8, ST)));
    run(&s, 60, 24, note, strike);
    for (int i = 0; i < 24; i++) wrong += note[i] != W35[i][0] || strike[i] != W35[i][1];
    check(!wrong, "gates, dice, strikes: the reader's 48 steps", "seq statements 1 to 4", wrong); }
  { static const double U[6] = { 0.995819, 0.925271, 0.596739, 0.574674, 0.274745, 0.697010 };
    band_seq q; double worst = 0;
    band_seq_init(&q, 44100);
    for (int i = 0; i < 6; i++) worst = fmax(worst, fabs(band_seq_draw(&q) - U[i]));
    check(worst < 5e-7, "the page's counter gives the reader's first six draws", "seq statement 4", worst); }
  /* every lane is a half until a step sets it (lab `source/StepSeq plus`: StepSeq+ reads 0.5 with the page stopped) */
  { band_seq q; double worst = 0;
    band_seq_init(&q, 44100);
    for (int k = 0; k < 4; k++) worst = fmax(worst, fabs(band_seq_lane(&q, k) - 0.5));
    check(worst == 0, "every lane is a half before its first step", "LAW lanes at rest", worst); }
  /* the reader's scale table (statement 10): raw notes played in order from a fresh page */
  { static const int RAW[12] = { 60, 61, 62, 63, 63, 64, 66, 66, 59, 58, 67, 68 };
    static const char *const SET[4] = { "Scale1Type=Major", "Scale1Type=Blues6 Min", "Scale1Type=Blues6 Min;Scale1Key=D", "Scale1Type=Major;Scale1Key=A" };
    static const int WANT[4][12] = { { 60, 59, 62, 65, 62, 64, 65, 65, 59, 57, 67, 65 }, { 60, 63, 60, 63, 63, 67, 65, 65, 58, 60, 67, 70 },
                                     { 62, 65, 62, 65, 67, 65, 67, 65, 60, 62, 69, 72 }, { 57, 56, 59, 62, 59, 61, 62, 61, 56, 54, 64, 62 } };
    int wrong = 0;
    for (int r = 0; r < 4; r++) {
      band_seq q; const char *x = page(SET[r], 0, 0);
      band_seq_read(&s, x, strlen(x)); band_seq_init(&q, 44100);
      for (int i = 0; i < 12; i++) wrong += band_seq_scale(&q, &s, 1, RAW[i]) != WANT[r][i];
    }
    check(!wrong, "scales give the reader's table (Major, Blues6 Min in C and D, Major in A)", "seq statement 10", wrong); }
  /* the lab's `steps3` takes: intervals 0..11 from key 60 through scale 1 */
  { static const char *const SET[5] = { "Scale1Type=Major", "Scale1Type=Major;Scale1Key=D", "Scale1Type=Blues6 Min", "Scale1Type=Blues6 Min;Scale1Key=D", "SeqScale=2" };
    static const int C[2][12] = { { 60, 59, 62, 65, 64, 65, 64, 67, 65, 69, 72, 71 }, { 60, 63, 60, 63, 67, 65, 63, 67, 70, 67, 70, 67 } };
    int ST[12][3], note[12], strike[12], wrong = 0;
    for (int i = 0; i < 12; i++) { ST[i][0] = 1; ST[i][1] = i; ST[i][2] = 0x7F; }
    for (int r = 0; r < 5; r++) {
      char ch[128]; const char *x;
      snprintf(ch, sizeof ch, "%s;ArpSequenceLength=12", SET[r]); x = page(ch, 12, (const int (*)[3])ST);
      band_seq_read(&s, x, strlen(x)); run(&s, 60, 12, note, strike);
      for (int i = 0; i < 12; i++) wrong += note[i] != (r == 4 ? 62 + i : C[r / 2][i] + (r % 2) * 2);
    }
    check(!wrong, "steps3: Major and Blues6 Min in C and D, Chromatic in D", "seq statement 10 (lab)", wrong); }
  /* steps3: SeqStepShift 4 at length 8 reads places 5 to 12; three keys held, Lowest and Newest */
  { int ST[32][3], note[8], strike[8], wrong = 0; static const int IV[12] = { 0, 0, 0, 0, 24, -24, 5, -5, 0, 0, 0, 0 };
    for (int i = 0; i < 32; i++) { ST[i][0] = 1; ST[i][1] = i < 12 ? IV[i] : 0; ST[i][2] = 0x7F; }
    { const char *x = page("SeqStepShift=4", 32, (const int (*)[3])ST); band_seq_read(&s, x, strlen(x)); }
    run(&s, 60, 8, note, strike);
    { static const int W[8] = { 84, 36, 65, 55, 60, 60, 60, 60 }; for (int i = 0; i < 8; i++) wrong += note[i] != W[i]; }
    check(!wrong, "SeqStepShift 4 reads places 5 to 12", "seq statement 8", wrong); }
  { band_seq q; band_seq_event ev[8]; int got[2] = { -1, -1 }, n;
    for (int pri = 0; pri < 2; pri++) {
      const char *x = page(pri ? "ArpPriority=Newest" : "ArpPriority=Lowest", 0, 0);
      band_seq_read(&s, x, strlen(x)); band_seq_init(&q, 44100);
      band_seq_key(&q, &s, 55, 1, 0.8, 1); band_seq_key(&q, &s, 64, 2, 0.8, 1); band_seq_key(&q, &s, 60, 3, 0.8, 1);
      band_seq_step(&q, &s, 120, 32, ev, 8, &n);
      for (int i = 0; i < n; i++) if (ev[i].on) got[pri] = ev[i].key;
    }
    check(got[0] == 55 && got[1] == 60, "three keys: Lowest plays from 55, Newest from 60", "seq statement 13", got[0] * 1000 + got[1]); }
  /* the arpeggio (the lab's `arp` takes, in Arpeggi): its place goes on a step at a time over the list as it stands, so
     the first step plays 60 alone and the second the list's second note; FwdRev plays no end twice, Range 2 adds the
     octave, Hardest goes by strike, Rnd draws from the page's counter but not on the key's own first step */
  { static const char *const SET[6] = { "ArpPriority=Lowest", "ArpPriority=Oldest", "ArpMode=FwdRev", "ArpRange=2", "ArpPriority=Hardest", "ArpMode=Rnd" };
    static const int WANT[6][8] = { { 60, 64, 67, 60, 64, 67, 60, 64 }, { 60, 64, 60, 67, 64, 60, 67, 64 }, { 60, 64, 67, 64, 60, 64, 67, 64 },
      { 60, 64, 67, 72, 76, 79, 60, 64 }, { 60, 67, 64, 60, 67, 64, 60, 67 }, { 60, 60, 60, 67, 67, 64, 67, 0 } };
    int wrong = 0, note[8]; char set[96];
    for (int c = 0; c < 6; c++) {
      snprintf(set, sizeof set, "SeqMode=Arpeggi;%s", SET[c]);
      { const char *x = page(set, 0, 0); band_seq_read(&s, x, strlen(x)); }
      run3(&s, 8, note);
      for (int i = 0; i < 8; i++) if (WANT[c][i] && note[i] != WANT[c][i]) wrong++;
    }
    check(!wrong, "the arpeggio: Lowest, Oldest, FwdRev, Range 2, Hardest, Rnd as the lab heard them", "LAW the arpeggio", wrong); }
  /* the same key twice while the first still sounds (SeqDuration 150 %): the first ends as the second starts, and the
     second lasts its whole length */
  { static const int ST[4][3] = { { 1, 0, 0x7F }, { 1, 0, 0x7F }, { 0, 0, 0x7F }, { 0, 0, 0x7F } };
    band_seq q; band_seq_event ev[8]; long on2 = -1, off2 = -1, off1 = -1; int n, ons = 0;
    const char *x = page("SeqDuration=150 %;ArpSequenceLength=4", 4, ST);
    band_seq_read(&s, x, strlen(x)); band_seq_init(&q, 44100); band_seq_key(&q, &s, 60, 2, 1.0, 1);
    while (q.now < 4 * 5513) {
      long at = q.now; band_seq_step(&q, &s, 120, 32, ev, 8, &n);
      for (int i = 0; i < n; i++) {
        if (ev[i].on) { if (++ons == 2) on2 = at; }
        else if (ons == 1 && off1 < 0) off1 = at;
        else if (ons == 2 && off2 < 0) off2 = at;
      }
    }
    check(off1 == on2 && fabs((off2 - on2) / 5512.5 - 1.5) < 0.02, "the same key again: the first ends as it starts, it lasts 1.5 steps", "seq duration", (off2 - on2) / 5512.5); }
  /* the tempo doubles after 16 steps: the count goes on from where it stands, every span moves forward, and the steps
     after come twice as fast */
  { band_seq q; band_seq_event ev[8]; int n, bad = 0, ons = 0; long last_on = -1, gap = 0;
    const char *x = page("", 0, 0);
    band_seq_read(&s, x, strlen(x)); band_seq_init(&q, 44100); band_seq_key(&q, &s, 60, 2, 1.0, 1);
    while (q.now < 4 * 44100) {
      long at = q.now; int got = band_seq_step(&q, &s, at < 2 * 44100 ? 120 : 240, 32, ev, 8, &n);
      if (got < 1 || q.now <= at) bad++;
      for (int i = 0; i < n; i++) if (ev[i].on) { if (last_on >= 0) gap = at - last_on; last_on = at; ons++; }
    }
    check(!bad && labs(gap - 2756) <= 1 && ons == 16 + 32, "a tempo change: the count goes on, spans always move forward", "seq clock", (double)gap); }
  /* slots on the page's own controls (q8 statements 7 and 8): SeqPitch 0 with a 25 % slot gives 12 semitones at 1,
     changing at each half; ArpRate 1/4 with 20 % at 1 gives 1/8; SeqMem 1 with 100 % at a half gives 5; two slots on
     one control are summed before the hold; a slot on SeqMode is not played and is counted */
  { band_seq_set m; float sl[24] = { 0 }; int lost, bad = 0; const char *x = page("ArpRate=1/4 note;SeqMem=1;SeqPitch=0", 0, 0);
    band_seq_read(&s, x, strlen(x));
    s.nmods = 0;
#define MOD(N, K, T) do { snprintf(s.mods[s.nmods].name, sizeof s.mods[0].name, "%s", N); s.mods[s.nmods].slot = K; s.mods[s.nmods].to = T; s.nmods++; } while (0)
    MOD("SeqPitch", 1, 0.25); MOD("ArpRate", 2, 0.2); MOD("SeqMem", 3, 1.0); MOD("SeqStepShift", 4, 0.5); MOD("SeqStepShift", 5, 0.5); MOD("SeqMode", 6, 1.0);
#undef MOD
    for (int k = 0; k <= 4; k++) { sl[1] = (float)(k / 4.0); band_seq_moved(&s, sl, 24, &m); if (m.pitch != 3 * k) bad++; }
    sl[1] = (float)(1 / 24.0 - 0.001); band_seq_moved(&s, sl, 24, &m); if (m.pitch != 0) bad++;      /* a semitone at the half */
    sl[1] = (float)(1 / 24.0 + 0.001); band_seq_moved(&s, sl, 24, &m); if (m.pitch != 1) bad++;
    sl[0] = 1; band_seq_moved(&s, sl, 24, &m); if (m.pitch != 1) bad++;                                  /* _Mod1 reads source 1, not 0 */
    { band_seq_set o = s; o.stepshift = 40; float z[24] = { 0 }; band_seq_moved(&o, z, 24, &m); if (m.stepshift != 40) bad++; }   /* at rest: as written */
    sl[1] = 1; sl[2] = 1; sl[3] = 0.5f; sl[4] = 1; sl[5] = 1; lost = band_seq_moved(&s, sl, 24, &m);
    check(!bad && m.pitch == 12 && fabs(m.rate.notes - 0.125) < 1e-12 && m.mem == 5 && m.stepshift == 32 && lost == 1 && s.pitch == 0 && s.mem == 1,
          "slots on the page: _ModN reads source N, SeqPitch 25 % to +12, ArpRate 1/4 + 20 % = 1/8, SeqMem, two summed, at rest as written, SeqMode counted", "q8 statements 7, 8 + the lab's q8",
          bad * 1000 + m.pitch); }
  /* LAW a key from none starts the count again with ArpRetrig even when the page does not take the keys (Studio's
     recordings of real presets with ArpInputEnable off): not for a second key while one is down, not without ArpRetrig,
     and no key joins the page's list */
  { band_seq q; band_seq_event ev[8]; int n, bad = 0; long at[3];
    for (int r = 0; r < 2; r++) {
      const char *x = page(r ? "ArpInputEnable=off;SeqMode=Arpeggi;ArpRetrig=off" : "ArpInputEnable=off;SeqMode=Arpeggi", 0, 0);
      band_seq_read(&s, x, strlen(x)); band_seq_init(&q, 44100);
      if (band_seq_takes_keys(&s)) bad++;
      while (q.now < 13230) band_seq_step(&q, &s, 120, 32, ev, 8, &n);
      at[0] = q.now; band_seq_key(&q, &s, 60, 2, 1.0, 1);
      while (q.now < 20000) band_seq_step(&q, &s, 120, 32, ev, 8, &n);
      at[1] = q.now; band_seq_key(&q, &s, 64, 3, 1.0, 1);
      if (q.org != (r ? 0 : at[0])) bad++;                                   /* the second key: no new start */
      band_seq_key(&q, &s, 60, 2, 0, 0); band_seq_key(&q, &s, 64, 3, 0, 0);
      while (q.now < 44100) band_seq_step(&q, &s, 120, 32, ev, 8, &n);
      at[2] = q.now; band_seq_key(&q, &s, 67, 2, 1.0, 1);
      if (q.org != (r ? 0 : at[2]) || q.next != (r ? q.next : 0) || q.nkeys) bad++;
      band_seq_key(&q, &s, 67, 2, 0, 0);
      if (q.ndown) bad++;
    }
    check(!bad, "ArpRetrig starts the count at a key from none, the input off", "LAW the restart (real presets)", bad); }
  printf("%d of %d checks pass\n", checks - fails, checks);
  return fails != 0;
}
