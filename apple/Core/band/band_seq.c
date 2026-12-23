/* band_seq.c - the step page (band_seq.h). Statements are those of the code reader's answer on the page
 * (trio-lab questions/cypher2-q6-answer.md); sequencer.md beside this file says each in our words.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "band_seq.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define LAW_SEQ_DICE 4277009102u        /* statement 4: the counter after a load */
#define LAW_SEQ_REST 0x7F               /* a lane's byte nobody wrote (a memory equal to the empty one is not saved) */

/* ================= reading the page ================= */
static const char *find(const char *s, const char *end, const char *what) {
  size_t n = strlen(what);
  for (; s + n <= end; s++) if (*s == *what && !memcmp(s, what, n)) return s;
  return 0;
}
/* the value of attribute `key` in the tag [tag, close), entities left as they are (the page's values have none) */
static int tag_attr(const char *tag, const char *close, const char *key, char *out, size_t cap) {
  size_t n = strlen(key);
  for (const char *s = tag + 1; s + n + 2 < close; s++)
    if ((s[-1] == ' ' || s[-1] == '\t' || s[-1] == '\n' || s[-1] == '\r') && !memcmp(s, key, n) && s[n] == '=' && s[n + 1] == '"') {
      const char *a = s + n + 2, *b = memchr(a, '"', (size_t)(close - a)); size_t l;
      if (!b) return 0;
      l = (size_t)(b - a); if (l >= cap) l = cap - 1;
      memcpy(out, a, l); out[l] = 0; return 1;
    }
  return 0;
}
static int pick(const char *const *list, int n, const char *v) {
  for (int i = 0; i < n; i++) if (!strcmp(list[i], v)) return i;
  return -1;
}
static int note_name(const char *v) {                   /* "C", "F#", "Bb" -> 0..11, -1 if not */
  static const int N[7] = { 9, 11, 0, 2, 4, 5, 7 };      /* A B C D E F G */
  int k;
  if (*v < 'A' || *v > 'G') return -1;
  k = N[*v - 'A'];
  if (v[1] == '#') k++; else if (v[1] == 'b') k--;
  return (k + 12) % 12;
}
static int rate_of(const char *v, band_rate *r) {       /* "1/16 note", "1/8t note", "1/4d note", "2 note", "3t note", "5 Hz" */
  char *e; double a = strtod(v, &e), b = 1;
  if (e == v) return 0;
  r->notes = 0; r->hz = 0;
  while (*e == ' ') e++;
  if (!strncmp(e, "Hz", 2)) { r->hz = a; return a > 0; }
  if (*e == '/') { b = strtod(e + 1, &e); if (b <= 0) return 0; }
  a /= b;
  if (*e == 't') { a *= 2.0 / 3; e++; } else if (*e == 'd') { a *= 1.5; e++; }
  while (*e == ' ') e++;
  if (strncmp(e, "note", 4)) return 0;
  r->notes = a; return a > 0;
}
static double num(const char *v, int *ok) { char *e; double x = strtod(v, &e); *ok = e != v; return x; }
static int onoff(const char *v, int *ok) { *ok = !strcmp(v, "on") || !strcmp(v, "off") || !strcmp(v, "1") || !strcmp(v, "0"); return !strcmp(v, "on") || !strcmp(v, "1"); }
static int hexbyte(const char *s) {
  int v = 0;
  for (int i = 0; i < 2; i++) {
    char c = s[i]; v <<= 4;
    if (c >= '0' && c <= '9') v |= c - '0'; else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10; else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10; else return -1;
  }
  return v;
}

static void defaults(band_seq_set *s) {
  memset(s, 0, sizeof *s);
  s->power = 1; s->mode = SEQ_OFF; s->retrig = 1; s->range = 1; s->rate.notes = 0.0625; s->length = 16; s->reset_seq = 1;
  s->mem = 1; s->velocity = 0.5; s->duration = 0.5; s->scale = 1;
  for (int i = 0; i < 8; i++) { s->scale_key[i] = i == 1 ? 2 : 0; s->scale_type[i] = SC_CHROMATIC; }
  for (int k = 0; k < 3; k++) { s->lane[k].rate.notes = 0.0625; s->lane[k].length = 16; s->lane[k].mem = 1; }
  for (int m = 0; m < BAND_SEQ_MEMS; m++)
    for (int i = 0; i < BAND_SEQ_STEPS; i++) {
      unsigned char *b = s->main[m][i]; b[0] = 0x7F; b[1] = 0x01; b[2] = 0x80; b[3] = 0x7F; b[4] = 0x7F; b[5] = 0x7F;
      for (int k = 0; k < 3; k++) s->sub[k][m][i] = LAW_SEQ_REST;
    }
}

/* one EffectParamTuple of the page */
static void param(band_seq_set *s, const char *n, const char *v) {
  static const char *const MODE[3] = { "Arpeggi", "Step Seq", "Off" };
  static const char *const PRI[6] = { "Newest", "Oldest", "Highest", "Lowest", "Hardest", "Softest" };
  static const char *const TYPE[SC_COUNT] = { "Chromatic", "Major", "Har Minor", "Mel Minor", "Augmented", "Diminished", "Whole Half",
    "Blues6 Maj", "Blues6 Min", "Blues Pent", "Pent Minor", "Pent Major" };
  static const char *const AMODE[4] = { "Fwd", "FwdRev", "Rnd", "Manual" };
  static const char *const IGNORED[] = { "ArpGateTime", "ArpRun", "ArpSeqResetArp", "ArpSwing", "ArpTempo", "GateSequenceLength",
    "SeqPitchKey", "SeqDurationKey", "ScaleTranspose", "Seq1Trig", "Seq2Trig", "Seq3Trig" };    /* statement 6: nothing reads them */
  int ok = 1, i;
  const char *m = strstr(n, "_Mod");
  if (m && m[4] >= '0' && m[4] <= '9') {                /* a slot on one of the page's controls */
    if (s->nmods < BAND_SEQ_MODS) {
      size_t l = (size_t)(m - n); if (l >= sizeof s->mods[0].name) l = sizeof s->mods[0].name - 1;
      memcpy(s->mods[s->nmods].name, n, l); s->mods[s->nmods].name[l] = 0;
      s->mods[s->nmods].slot = atoi(m + 4); s->mods[s->nmods].to = num(v, &ok) / 100; s->nmods++;
    }
    return;
  }
  for (size_t k = 0; k < sizeof IGNORED / sizeof *IGNORED; k++) if (!strcmp(n, IGNORED[k])) return;
#define IS(name) (!strcmp(n, name))
  if (IS("ArpInputEnable")) s->input = onoff(v, &ok);
  else if (IS("ArpHold")) s->hold = (int)num(v, &ok);
  else if (IS("ArpRange")) s->range = (int)num(v, &ok);
  else if (IS("ArpPriority")) { i = pick(PRI, 6, v); ok = i >= 0; if (ok) s->priority = i; }
  else if (IS("ArpMode")) { i = pick(AMODE, 4, v); ok = i >= 0; if (ok) s->arpmode = i; }
  else if (IS("ArpRate")) ok = rate_of(v, &s->rate);
  else if (IS("ArpSequenceLength")) s->length = (int)num(v, &ok);
  else if (IS("ArpSequenceSlew")) s->slew = num(v, &ok) / 100;
  else if (IS("ArpResetSeq")) s->reset_seq = onoff(v, &ok);
  else if (IS("ArpRetrig")) s->retrig = onoff(v, &ok);
  else if (IS("SeqMode")) { i = pick(MODE, 3, v); ok = i >= 0; if (ok) s->mode = i; }
  else if (IS("SeqStepRecord")) s->record = onoff(v, &ok);
  else if (IS("SeqMem")) s->mem = (int)num(v, &ok);
  else if (IS("SeqVar")) s->var = num(v, &ok) / 100;
  else if (IS("SeqVelocity")) s->velocity = num(v, &ok) / 100;
  else if (IS("SeqDuration")) s->duration = num(v, &ok) / 100;
  else if (IS("SeqTimeShift")) s->timeshift = num(v, &ok) / 100;
  else if (IS("SeqVelocityKey")) s->velkey = onoff(v, &ok);
  else if (IS("SeqPitch")) s->pitch = (int)lround(num(v, &ok));
  else if (IS("SeqStepShift")) s->stepshift = (int)lround(num(v, &ok));
  else if (IS("SeqScale")) s->scale = (int)num(v, &ok);
  else if (IS("SeqVarSel")) s->sel_var = (int)num(v, &ok);
  else if (IS("SeqVelocitySel")) s->sel_vel = (int)num(v, &ok);
  else if (IS("SeqDurationSel")) s->sel_dur = (int)num(v, &ok);
  else if (IS("SeqPitchSel")) s->sel_pitch = (int)num(v, &ok);
  else if (IS("SeqScaleSel")) s->sel_scale = (int)num(v, &ok);
  else if (IS("SeqMemSel")) s->sel_mem = (int)num(v, &ok);
  else if (IS("SeqStepShiftSel")) s->sel_step = (int)num(v, &ok);
  else if (IS("SeqTimeShiftSel")) s->sel_time = (int)num(v, &ok);
  else if (IS("ScaleTransposeFrom")) { i = note_name(v); ok = i >= 0; if (ok) s->transpose_from = i; }
  else if (!strncmp(n, "Scale", 5) && n[5] >= '1' && n[5] <= '8' && (!strcmp(n + 6, "Key") || !strcmp(n + 6, "Type"))) {
    int k = n[5] - '1';
    if (n[6] == 'K') { i = note_name(v); ok = i >= 0; if (ok) s->scale_key[k] = i; }
    else { i = pick(TYPE, SC_COUNT, v); ok = i >= 0; if (ok) s->scale_type[k] = i; }
  }
  else if (!strncmp(n, "Seq", 3) && n[3] >= '1' && n[3] <= '3') {
    int k = n[3] - '1'; const char *r = n + 4;
    if (!strcmp(r, "Rate")) ok = rate_of(v, &s->lane[k].rate);
    else if (!strcmp(r, "Length")) s->lane[k].length = (int)num(v, &ok);
    else if (!strcmp(r, "StepShift")) s->lane[k].stepshift = (int)lround(num(v, &ok));
    else if (!strcmp(r, "MemSelect")) s->lane[k].mem = (int)num(v, &ok);
    else if (!strcmp(r, "TimeShift")) s->lane[k].timeshift = num(v, &ok) / 100;
    else if (!strcmp(r, "Slew")) s->lane[k].slew = num(v, &ok) / 100;
    else ok = 0;
  }
  else ok = 0;
#undef IS
  if (!ok) s->unknown++;
}
/* a memory: "Main_Mem_M" = 32 steps "[b0,b1,b2,b3,b4,b5]"; "Sub_K_Mem_M" = 64 hex digits */
static void memory(band_seq_set *s, const char *n, const char *v) {
  int m, k;
  if (!strncmp(n, "Main_Mem_", 9) && (m = atoi(n + 9)) >= 0 && m < BAND_SEQ_MEMS) {
    for (int i = 0; i < BAND_SEQ_STEPS; i++) {
      unsigned char b[6]; int good = *v == '[';
      for (int j = 0; j < 6 && good; j++) { int x = hexbyte(v + 1 + 3 * j); if (x < 0 || v[3 + 3 * j] != (j < 5 ? ',' : ']')) good = 0; else b[j] = (unsigned char)x; }
      if (!good) { s->unknown++; return; }
      memcpy(s->main[m][i], b, 6); v += 19;
    }
    return;
  }
  if (!strncmp(n, "Sub_", 4) && (k = atoi(n + 4)) >= 0 && k < 3 && !strncmp(n + 5, "_Mem_", 5) && (m = atoi(n + 10)) >= 0 && m < BAND_SEQ_MEMS) {
    for (int i = 0; i < BAND_SEQ_STEPS; i++) { int x = hexbyte(v + 2 * i); if (x < 0) { s->unknown++; return; } s->sub[k][m][i] = (unsigned char)x; }
    return;
  }
  s->unknown++;
}
int band_seq_read(band_seq_set *s, const char *xml, size_t len) {
  const char *end = xml + len, *p, *node, *close; char name[64], val[1024];
  defaults(s);
  for (p = xml; (p = find(p, end, "<SynthParamTuple")); p++) {         /* the page's power is among the synth's own */
    close = memchr(p, '>', (size_t)(end - p));
    if (!close) break;
    if (tag_attr(p, close, "name", name, sizeof name) && !strcmp(name, "GlobalArpPower") && tag_attr(p, close, "val", val, sizeof val)) s->power = atof(val) != 0;
  }
  node = find(xml, end, "name=\"ArpNode\"");
  if (!node) return -1;
  s->found = 1;
  {
    const char *stop = find(node, end, "</NodeStringState>"); if (!stop) stop = end;
    for (p = node; (p = find(p, stop, "<EffectParamTuple")); p++) {
      close = memchr(p, '>', (size_t)(stop - p));
      if (!close) break;
      if (tag_attr(p, close, "name", name, sizeof name) && tag_attr(p, close, "val", val, sizeof val)) param(s, name, val);
    }
    for (p = node; (p = find(p, stop, "<DSPParamTuple")); p++) {
      close = memchr(p, '>', (size_t)(stop - p));
      if (!close) break;
      if (tag_attr(p, close, "name", name, sizeof name) && (tag_attr(p, close, "value", val, sizeof val) || tag_attr(p, close, "val", val, sizeof val))) memory(s, name, val);
    }
  }
  return 0;
}

/* ================= running it ================= */
static double byte1(int b) { return b == 0x7F ? 0.5 : b / 255.0; }      /* a byte as 0..1: 7F is exactly a half */
static double clampd(double x, double a, double b) { return x < a ? a : x > b ? b : x; }
static int wrap32(int p) { p = (p - 1) % BAND_SEQ_STEPS; if (p < 0) p += BAND_SEQ_STEPS; return p + 1; }

double band_seq_draw(band_seq *q) {
  double u = (double)(q->dice >> 9) / 8388608.0;
  q->dice = q->dice * 196314163u + 907633515u;
  return u;
}
void band_seq_init(band_seq *q, double rate) {
  memset(q, 0, sizeof *q);
  q->rate = rate; q->dice = LAW_SEQ_DICE; q->last_note = q->last_raw = -1000;
  /* LAW lanes at rest (lab `source/StepSeq plus`, `StepSeq both`, ArpSequenceLength 0, which stops the page): every
     lane, the main one too, is a half until a step sets it */
  for (int k = 0; k < 4; k++) q->glide[k].from = q->glide[k].to = 0.5;
}
int band_seq_takes_keys(const band_seq_set *s) { return s->found && s->power && s->input && s->mode != SEQ_OFF; }

static double frames_of(const band_rate *r, double bpm, double rate) {
  double f = r->hz > 0 ? rate / r->hz : r->notes * 4 * 60 / (bpm > 0 ? bpm : 120) * rate;
  return f < 1 ? 1 : f;
}
static double glide_at(const band_glide *g, double t) {
  if (g->len <= 0 || t >= g->start + g->len) return g->to;
  if (t <= g->start) return g->from;
  return g->from + (g->to - g->from) * (t - g->start) / g->len;
}
static void glide_to(band_glide *g, double at, double start, double len, double to) {
  g->from = glide_at(g, at); g->to = to; g->start = start; g->len = len;
}
/* ---- slots on the page's own controls (q8 statements 7 and 8) ---- */
/* LAW page slots (code reading, q8 statement 7, unmeasured): a control's place p runs 0..1 over its whole range, each
   slot adds its share times its value, the sum is held to 0..1, and a whole-number control takes floor(v + 0.5) */
enum { MV_REAL, MV_WHOLE, MV_RATE, MV_NONE };
static const struct { const char *name; double lo, hi; int kind; } MOVE[] = {
  { "SeqMem", 1, 8, MV_WHOLE }, { "SeqScale", 1, 8, MV_WHOLE },
  { "Seq1MemSelect", 1, 8, MV_WHOLE }, { "Seq2MemSelect", 1, 8, MV_WHOLE }, { "Seq3MemSelect", 1, 8, MV_WHOLE },
  { "ArpSequenceLength", 0, 32, MV_WHOLE }, { "Seq1Length", 1, 32, MV_WHOLE }, { "Seq2Length", 1, 32, MV_WHOLE }, { "Seq3Length", 1, 32, MV_WHOLE },
  { "SeqStepShift", -32, 32, MV_WHOLE }, { "Seq1StepShift", -32, 32, MV_WHOLE }, { "Seq2StepShift", -32, 32, MV_WHOLE }, { "Seq3StepShift", -32, 32, MV_WHOLE },
  { "SeqPitch", -24, 24, MV_WHOLE },
  { "SeqTimeShift", -1, 1, MV_REAL }, { "Seq1TimeShift", -1, 1, MV_REAL }, { "Seq2TimeShift", -1, 1, MV_REAL }, { "Seq3TimeShift", -1, 1, MV_REAL },
  { "SeqDuration", 0, 2, MV_REAL }, { "SeqVelocity", 0, 1, MV_REAL }, { "SeqVar", 0, 1, MV_REAL },
  { "ArpSequenceSlew", 0, 1, MV_REAL }, { "Seq1Slew", 0, 1, MV_REAL }, { "Seq2Slew", 0, 1, MV_REAL }, { "Seq3Slew", 0, 1, MV_REAL },
  { "SeqVarSel", 0, 3, MV_WHOLE }, { "SeqVelocitySel", 0, 3, MV_WHOLE }, { "SeqDurationSel", 0, 3, MV_WHOLE }, { "SeqPitchSel", 0, 3, MV_WHOLE },
  { "SeqScaleSel", 0, 3, MV_WHOLE }, { "SeqMemSel", 0, 3, MV_WHOLE }, { "SeqStepShiftSel", 0, 3, MV_WHOLE }, { "SeqTimeShiftSel", 0, 3, MV_WHOLE },
  { "ArpRange", 1, 4, MV_WHOLE }, { "ArpHold", 0, 2, MV_WHOLE },
  { "ArpRate", 0, 5, MV_RATE }, { "Seq1Rate", 0, 5, MV_RATE }, { "Seq2Rate", 0, 5, MV_RATE }, { "Seq3Rate", 0, 5, MV_RATE },
  { "ArpGateTime", 0, 0, MV_NONE },                    /* nothing reads it (statement 6 of q6), so a slot on it does nothing */
};
/* LAW page rates (q8 statement 8): the 16 lengths a rate can take, a third of an octave of speed apart, the thirds
   being the dotted and the triplet ones. Strobe2's arpeggiator moves its ArpRate over the same 16 (lab group arpslots) */
const double band_page_rates[16] = { 1, 0.75, 2.0 / 3, 0.5, 0.375, 1.0 / 3, 0.25, 0.1875, 1.0 / 6, 0.125, 0.09375, 1.0 / 12,
  0.0625, 0.046875, 1.0 / 24, 0.03125 };
/* where a moved control is kept in the set */
static int *whole_of(band_seq_set *s, const char *n) {
  if (!strcmp(n, "SeqMem")) return &s->mem;
  if (!strcmp(n, "SeqScale")) return &s->scale;
  if (!strcmp(n, "ArpSequenceLength")) return &s->length;
  if (!strcmp(n, "SeqStepShift")) return &s->stepshift;
  if (!strcmp(n, "SeqPitch")) return &s->pitch;
  if (!strcmp(n, "SeqVarSel")) return &s->sel_var;
  if (!strcmp(n, "SeqVelocitySel")) return &s->sel_vel;
  if (!strcmp(n, "SeqDurationSel")) return &s->sel_dur;
  if (!strcmp(n, "SeqPitchSel")) return &s->sel_pitch;
  if (!strcmp(n, "SeqScaleSel")) return &s->sel_scale;
  if (!strcmp(n, "SeqMemSel")) return &s->sel_mem;
  if (!strcmp(n, "SeqStepShiftSel")) return &s->sel_step;
  if (!strcmp(n, "SeqTimeShiftSel")) return &s->sel_time;
  if (!strcmp(n, "ArpRange")) return &s->range;
  if (!strcmp(n, "ArpHold")) return &s->hold;
  if (!strncmp(n, "Seq", 3) && n[3] >= '1' && n[3] <= '3') {
    int k = n[3] - '1';
    if (!strcmp(n + 4, "MemSelect")) return &s->lane[k].mem;
    if (!strcmp(n + 4, "Length")) return &s->lane[k].length;
    if (!strcmp(n + 4, "StepShift")) return &s->lane[k].stepshift;
  }
  return 0;
}
static double *real_of(band_seq_set *s, const char *n) {
  if (!strcmp(n, "SeqTimeShift")) return &s->timeshift;
  if (!strcmp(n, "SeqDuration")) return &s->duration;
  if (!strcmp(n, "SeqVelocity")) return &s->velocity;
  if (!strcmp(n, "SeqVar")) return &s->var;
  if (!strcmp(n, "ArpSequenceSlew")) return &s->slew;
  if (!strncmp(n, "Seq", 3) && n[3] >= '1' && n[3] <= '3') {
    int k = n[3] - '1';
    if (!strcmp(n + 4, "TimeShift")) return &s->lane[k].timeshift;
    if (!strcmp(n + 4, "Slew")) return &s->lane[k].slew;
  }
  return 0;
}
static band_rate *rate_in(band_seq_set *s, const char *n) {
  if (!strcmp(n, "ArpRate")) return &s->rate;
  if (!strncmp(n, "Seq", 3) && n[3] >= '1' && n[3] <= '3' && !strcmp(n + 4, "Rate")) return &s->lane[n[3] - '1'].rate;
  return 0;
}
int band_seq_moved(const band_seq_set *base, const float *slot, int nslots, band_seq_set *out) {
  int lost = 0;
  *out = *base;
  for (int i = 0; i < base->nmods; i++) {
    const char *n = base->mods[i].name; int m = -1, again = 0; double sum = 0, p;
    for (int j = 0; j < i; j++) if (!strcmp(base->mods[j].name, n)) again = 1;
    if (again) continue;                                /* every slot of one control is summed at its first */
    for (size_t k = 0; k < sizeof MOVE / sizeof *MOVE; k++) if (!strcmp(MOVE[k].name, n)) m = (int)k;
    for (int j = i; j < base->nmods; j++) if (!strcmp(base->mods[j].name, n)) {
      int k = base->mods[j].slot;                       /* a page control's _ModN reads source N, a voice slot's N - 1 */
      if (m < 0) lost++;
      else if (k >= 0 && k < nslots) sum += base->mods[j].to * slot[k];
    }
    if (m < 0 || MOVE[m].kind == MV_NONE || sum == 0) continue;   /* slots at rest: the control as written */
    if (MOVE[m].kind == MV_RATE) {
      band_rate *r = rate_in(out, n);
      if (!r || r->hz > 0 || r->notes <= 0) continue;   /* a rate in hertz: how a slot moves it is not known */
      p = clampd(log2(1 / r->notes) / 5 + sum, 0, 1);
      r->notes = band_page_rates[(int)floor(15 * p + 0.5)];
    } else {
      double lo = MOVE[m].lo, hi = MOVE[m].hi, v;
      int *w = MOVE[m].kind == MV_WHOLE ? whole_of(out, n) : 0; double *x = w ? 0 : real_of(out, n);
      if (!w && !x) continue;
      v = w ? *w : *x;
      p = clampd((v - lo) / (hi - lo) + sum, 0, 1); v = lo + p * (hi - lo);
      if (w) *w = (int)floor(v + 0.5); else *x = v;
    }
  }
  return lost;
}
double band_seq_lane(const band_seq *q, int k) { return k < 0 || k > 3 ? 0 : clampd(glide_at(&q->glide[k], (double)q->now), 0, 1); }
static double sel(const band_seq *q, int lane, double at) { return lane >= 1 && lane <= 3 ? glide_at(&q->glide[lane], at) : 0.5; }

/* the whole count over from now: on the first key from none, with ArpRetrig (statement 5) */
static void restart(band_seq *q) {
  q->org = (double)q->now; q->next = 0; q->pos = 0; q->arp = 0; q->anote = 0; q->again = 1;
  memset(q->alt, 0, sizeof q->alt);
  for (int k = 0; k < 3; k++) { q->lorg[k] = (double)q->now; q->lnext[k] = 0; q->lpos[k] = 0; }
}
/* LAW with ArpRetrig a key from none starts the count again whether the page takes keys or not (Studio's own
   recordings of real presets with ArpInputEnable off: in every part of a take their lanes run from that part's first
   key, never from the load; two such sounds' loudness came 6.5 -> 2.2 and 17 -> 7 dB nearer over the whole take,
   every lab group unchanged) */
void band_seq_key(band_seq *q, const band_seq_set *s, int key, int ch, double strike, int on) {
  int i;
  if (!s->found || !s->power) return;
  if (!s->input) {
    if (on && q->ndown++ == 0 && s->retrig) restart(q);
    if (!on && q->ndown > 0) q->ndown--;
    return;
  }
  if (on) {
    if (q->ndown == 0) {
      if (s->hold == 1) q->nkeys = 0;                    /* statement 13: a key from none empties what Hold kept */
      if (s->retrig) restart(q);
    }
    q->ndown++;
    for (i = 0; i < q->nkeys && q->keys[i] != key; i++) {}
    if (i < q->nkeys) { memmove(q->keys + i, q->keys + i + 1, sizeof(int) * (size_t)(q->nkeys - i - 1)); memmove(q->chs + i, q->chs + i + 1, sizeof(int) * (size_t)(q->nkeys - i - 1));
      memmove(q->down + i, q->down + i + 1, sizeof(int) * (size_t)(q->nkeys - i - 1)); memmove(q->strikes + i, q->strikes + i + 1, sizeof(double) * (size_t)(q->nkeys - i - 1)); q->nkeys--; }
    if (q->nkeys < BAND_SEQ_KEYS) { q->keys[q->nkeys] = key; q->chs[q->nkeys] = ch; q->down[q->nkeys] = 1; q->strikes[q->nkeys] = strike; q->nkeys++; }
  } else {
    for (i = 0; i < q->nkeys && !(q->keys[i] == key && q->down[i]); i++) {}
    if (q->ndown > 0) q->ndown--;
    if (i == q->nkeys) return;
    q->down[i] = 0;
    if (s->hold == 1) return;
    memmove(q->keys + i, q->keys + i + 1, sizeof(int) * (size_t)(q->nkeys - i - 1)); memmove(q->chs + i, q->chs + i + 1, sizeof(int) * (size_t)(q->nkeys - i - 1));
    memmove(q->down + i, q->down + i + 1, sizeof(int) * (size_t)(q->nkeys - i - 1)); memmove(q->strikes + i, q->strikes + i + 1, sizeof(double) * (size_t)(q->nkeys - i - 1));
    q->nkeys--;
  }
}

/* statement 10: a scale's note for a raw note */
static const unsigned short SCALES[SC_COUNT] = {
  0xFFF,                                                 /* Chromatic */
  1 | 1 << 2 | 1 << 4 | 1 << 5 | 1 << 7 | 1 << 9 | 1 << 11,                 /* Major */
  1 | 1 << 2 | 1 << 3 | 1 << 5 | 1 << 7 | 1 << 8 | 1 << 11,                 /* Har Minor */
  1 | 1 << 2 | 1 << 3 | 1 << 5 | 1 << 7 | 1 << 9 | 1 << 11,                 /* Mel Minor */
  1 | 1 << 4 | 1 << 8,                                                       /* Augmented */
  1 | 1 << 3 | 1 << 6 | 1 << 9,                                              /* Diminished */
  1 | 1 << 2 | 1 << 3 | 1 << 5 | 1 << 6 | 1 << 8 | 1 << 9 | 1 << 11,        /* Whole Half */
  1 | 1 << 2 | 1 << 3 | 1 << 4 | 1 << 7 | 1 << 9,                           /* Blues6 Maj */
  1 | 1 << 3 | 1 << 5 | 1 << 7 | 1 << 10,                                    /* Blues6 Min: as the reading has it, not as named */
  1 | 1 << 3 | 1 << 5 | 1 << 6 | 1 << 7 | 1 << 10,                           /* Blues Pent */
  1 | 1 << 2 | 1 << 4 | 1 << 7 | 1 << 9,                                     /* Pent Minor (named the other way round) */
  1 | 1 << 3 | 1 << 5 | 1 << 7 | 1 << 10,                                    /* Pent Major */
};
static int in_scale(int type, int key, int n) { return SCALES[type] >> (((n - key) % 12 + 12) % 12) & 1; }
int band_seq_scale(band_seq *q, const band_seq_set *s, int scale, int raw) {
  int k = clampd(scale, 1, 8) - 1, type = s->scale_type[k], key = s->scale_key[k], move = key - s->transpose_from, moved, n = 0;
  if (move >= 7) move -= 12;
  moved = raw + move;
  if (type <= SC_CHROMATIC || type >= SC_COUNT) n = moved;
  else
    for (int d = 0; d < 12; d++) {
      int c = in_scale(type, key, moved - d) ? moved - d : in_scale(type, key, moved + d) ? moved + d : -1000;
      if (c == -1000) continue;
      /* the note it played last is passed over while the raw note differs from the last one (held against the
         reader's own table: the raw note before its move is what is kept) */
      if (c == q->last_note && moved != q->last_raw) continue;
      n = c; break;
    }
  q->last_note = n; q->last_raw = raw;
  while (n < 0) n += 12;
  while (n > 127) n -= 12;
  return n;
}

/* the key Step Seq plays from, by ArpPriority (statement 13), chosen at each step */
static int chosen(const band_seq *q, const band_seq_set *s) {
  int b = 0;
  for (int i = 1; i < q->nkeys; i++) {
    int better;
    switch (s->priority) {
    case SQ_NEWEST: better = 1; break;
    case SQ_OLDEST: better = 0; break;
    case SQ_HIGHEST: better = q->keys[i] > q->keys[b]; break;
    case SQ_LOWEST: better = q->keys[i] < q->keys[b]; break;
    case SQ_HARDEST: better = q->strikes[i] > q->strikes[b]; break;
    default: better = q->strikes[i] < q->strikes[b];
    }
    if (better) b = i;
  }
  return b;
}

/* LAW the arpeggio (the lab's 27 `arp` takes, Cypher2's page in Arpeggi with its input on; q6 statement 4 for Rnd):
 * the held keys in ArpPriority's order (Lowest rising, Highest falling, Newest in the order they went down, Oldest the
 * other way, Hardest and Softest by strike, equal strikes in the order they went down), then the same again 12 keys up
 * for each octave of ArpRange (keys past 127 left out). Its place moves on one a step and is held to the arpeggio as it
 * stands at that step: a key that comes or goes changes the length, not the place (three keys a millisecond apart:
 * the first step plays the first key alone, the second the arpeggio's second note). Fwd plays it forwards, FwdRev
 * there and back without playing an end twice, Rnd at a place drawn on every step, keys or not, (n + 1) u 0.999 whole,
 * past the end the first, but for the step a key plays at once by ArpRetrig, which draws nothing and plays the first
 * (the lab's two Rnd takes are then right from their first step; with it they run a draw early), Manual at the main lane's step value times n. Each note is its key's strike, on its key's
 * channel, and lasts SeqDuration steps by its own clock (the gate takes; ArpGateTime does nothing). Returns the held
 * key's place it comes from, -1 for none, the note in *key, and in *first whether it is the arpeggio's first place
 * (rack-q8 statement 6: such a step names the voice the effects follow) */
static int arp_note(band_seq *q, const band_seq_set *s, double lane, int *key, int *first) {
  int order[BAND_SEQ_KEYS], n = q->nkeys, range = s->range < 1 ? 1 : s->range > 4 ? 4 : s->range, total, place, period;
  int list[BAND_SEQ_KEYS * 4], from[BAND_SEQ_KEYS * 4];
  double u = s->arpmode == SQ_RND && !q->again ? band_seq_draw(q) : 0;
  if (n <= 0) return -1;
  for (int i = 0; i < n; i++) order[i] = i;
  for (int i = 1; i < n; i++) {                           /* a stable insertion sort by priority */
    int o = order[i], j = i - 1;
    for (; j >= 0; j--) {
      int a = order[j], before;
      switch (s->priority) {
      case SQ_LOWEST: before = q->keys[o] < q->keys[a]; break;
      case SQ_HIGHEST: before = q->keys[o] > q->keys[a]; break;
      case SQ_OLDEST: before = 1; break;
      case SQ_HARDEST: before = q->strikes[o] > q->strikes[a]; break;
      case SQ_SOFTEST: before = q->strikes[o] < q->strikes[a]; break;
      default: before = 0;                                /* Newest: as they went down */
      }
      if (!before) break;
      order[j + 1] = a;
    }
    order[j + 1] = o;
  }
  total = 0;
  for (int r = 0; r < range; r++)
    for (int i = 0; i < n; i++) { int kk = q->keys[order[i]] + 12 * r; if (kk <= 127) { list[total] = kk; from[total] = order[i]; total++; } }
  if (total == 0) return -1;
  switch (s->arpmode) {
  case SQ_RND: place = (int)floor((total + 1) * u * 0.999); if (place >= total) place = 0; break;
  case SQ_MANUAL: place = (int)floor(lane * total); if (place > total - 1) place = total - 1; break;
  case SQ_FWDREV:
    period = total > 1 ? 2 * total - 2 : 1;
    if (q->anote >= period) q->anote = 0;
    place = q->anote < total ? q->anote : period - q->anote; q->anote++;
    break;
  default:
    if (q->anote >= total) q->anote = 0;
    place = q->anote++;
  }
  *key = list[place]; *first = place == 0;
  return from[place];
}

/* one step of the main count, at frame f (its own, unshifted start: f0). Returns 1 with *ev when a note starts */
static int main_step(band_seq *q, const band_seq_set *s, double f, double f0, double len, band_seq_event *ev, double *dur) {
  int L = s->length, step, place, mem, open = 0;
  const unsigned char *b;
  if (L < 1) return 0;
  if (L > BAND_SEQ_STEPS) L = BAND_SEQ_STEPS;
  step = q->pos % L + 1; q->pos = (q->pos + 1) % L;
  place = s->stepshift + (s->sel_step ? (int)lround(32 * (sel(q, s->sel_step, f) - 0.5)) : 0);
  place = wrap32(step + place);
  mem = s->mem + (s->sel_mem ? (int)lround(8 * (sel(q, s->sel_mem, f) - 0.5)) : 0);        /* SeqMemSel: a guess, as SeqScaleSel */
  mem = (int)clampd(mem, 1, BAND_SEQ_MEMS);
  b = s->main[mem - 1][place - 1];
  if (s->mode != SEQ_STEP) {                                /* Arpeggi and Off: the main lane is b0, and the arpeggio is counted */
    int k = -1, key = 0, first = 0;
    glide_to(&q->glide[0], f, f0, s->slew * 0.5 * len, byte1(b[0]));
    if (s->mode == SEQ_ARPEGGI) k = arp_note(q, s, byte1(b[0]), &key, &first);
    q->again = 0;
    if (q->nkeys > 0) {
      int notes = q->nkeys * (s->range < 1 ? 1 : s->range);
      if (++q->arp >= notes) { q->arp = 0; if (s->reset_seq) q->pos = 0; }      /* statement 12 */
    }
    if (k < 0) return 0;
    ev->on = 1; ev->key = key; ev->ch = q->chs[k]; ev->strike = q->strikes[k]; ev->first = first;
    if (ev->strike <= 0) return 0;
    *dur = clampd(s->duration + (s->sel_dur ? sel(q, s->sel_dur, f) - 0.5 : 0), -1, 2) * len;
    return 1;
  }
  if (q->nkeys == 0 || s->record) return 0;                /* nothing asked, P stays, the lane holds */
  glide_to(&q->glide[0], f, f0, s->slew * 0.5 * len, clampd((b[2] - 128) / 48.0 + 0.5, 0, 1));
  {
    double V = s->var + (s->sel_var ? sel(q, s->sel_var, f) - 0.5 : 0);
    V = clampd(V, -1, 1);
    switch (b[1]) {
    case 1: open = 1; break;
    case 2: open = V > 0.5; break;
    case 3: open = band_seq_draw(q) + V > 1; break;
    case 4: { int m = (int)floor(5 * V + 1); if (m < 1) m = 1; open = q->alt[place - 1] % m == 0; q->alt[place - 1]++; break; }
    case 5: open = q->open; break;
    case 6: open = !q->open; break;
    default: open = 0;
    }
    q->open = open;
  }
  if (!open) return 0;
  {
    int k = chosen(q, s), raw, strike, scale;
    double vel = clampd(s->velocity + (s->sel_vel ? sel(q, s->sel_vel, f) - 0.5 : 0), -1, 1);
    strike = (int)floor(127 * (vel + byte1(b[3]) - 0.5));
    if (s->velkey) strike += (int)lround(127 * q->strikes[k]) - 64;
    if (strike > 127) strike = 127;
    raw = q->keys[k] + (b[2] - 128) + s->pitch + (s->sel_pitch ? (int)floor(48 * (sel(q, s->sel_pitch, f) - 0.5) + 0.5) : 0);
    scale = s->scale + (s->sel_scale ? (int)lround(8 * (sel(q, s->sel_scale, f) - 0.5)) : 0);
    ev->key = band_seq_scale(q, s, (int)clampd(scale, 1, 8), raw);
    if (strike <= 0) return 0;                              /* statement 2: a strike of 0 is silence */
    ev->on = 1; ev->ch = q->chs[k]; ev->strike = strike / 127.0;
    *dur = clampd(s->duration + (s->sel_dur ? sel(q, s->sel_dur, f) - 0.5 : 0), -1, 2) * len;
    return 1;
  }
}
/* a lane's step at frame f (its own start f0) */
static void lane_step(band_seq *q, const band_seq_set *s, int k, double f, double f0, double len) {
  int L = s->lane[k].length, step, place, mem;
  if (L < 1) L = 1;
  if (L > BAND_SEQ_STEPS) L = BAND_SEQ_STEPS;
  step = q->lpos[k] % L + 1; q->lpos[k] = (q->lpos[k] + 1) % L;
  place = wrap32(step + s->lane[k].stepshift);
  mem = (int)clampd(s->lane[k].mem, 1, BAND_SEQ_MEMS);
  glide_to(&q->glide[k + 1], f, f0, s->lane[k].slew * 0.5 * len, byte1(s->sub[k][mem - 1][place - 1]));
}
/* when the main count's next step falls: count n is due where (frame - org) / len - shift reaches n; a late shift
   delays the first one, an early one cannot bring it before the count began */
static double due(double org, long n, double len, double shift) {
  double f = ceil(org + (n + shift) * len - 1e-9);
  return f < org ? ceil(org - 1e-9) : f;
}

int band_seq_step(band_seq *q, const band_seq_set *s, double bpm, int most, band_seq_event *out, int max, int *n) {
  long start = q->now, stop = start + (most > 0 ? most : 0);
  int count = 0, nstart = 0; band_seq_event starts[4];
  *n = 0;
  if (!s->found || !s->power) { q->now = stop; return (int)(stop - start); }
  if (q->pending) { starts[nstart++] = q->start; q->pending = 0; }
  {
    /* a new tempo or rate: each count goes on from where it stands at the new pace (its start is drawn again) */
    double len = frames_of(&s->rate, bpm, q->rate);
    if (q->len > 0 && len != q->len) q->org = (double)start - ((double)start - q->org) * len / q->len;
    q->len = len;
    for (int k = 0; k < 3; k++) {
      double ll = frames_of(&s->lane[k].rate, bpm, q->rate);
      if (q->llen[k] > 0 && ll != q->llen[k]) q->lorg[k] = (double)start - ((double)start - q->lorg[k]) * ll / q->llen[k];
      q->llen[k] = ll;
    }
  }
  for (;;) {
    double len = q->len, fm = 1e300, fl[3], f;
    double ts = clampd(s->timeshift + (s->sel_time ? sel(q, s->sel_time, (double)q->now) - 0.5 : 0), -1, 1);
    if (s->length > 0) fm = due(q->org, q->next, len, ts);
    f = fm;
    for (int k = 0; k < 3; k++) {
      fl[k] = due(q->lorg[k], q->lnext[k], q->llen[k], clampd(s->lane[k].timeshift, -1, 1));
      if (fl[k] < f) f = fl[k];
    }
    /* a step that a moved shift puts behind us comes now: nothing is played before the span */
    if (f < (double)start) f = (double)start;
    if (f >= (double)stop) break;
    for (int k = 0; k < 3; k++) if (fl[k] <= f) {
      double ll = q->llen[k];
      lane_step(q, s, k, f, q->lorg[k] + q->lnext[k] * ll, ll); q->lnext[k]++;
    }
    if (fm <= f) {
      band_seq_event ev = { 0 }; double dur = 0;
      int on = main_step(q, s, f, q->org + q->next * len, len, &ev, &dur);
      q->next++;
      if (on) {
        int i;
        if (q->nnotes == BAND_SEQ_NOTES || ((long)f <= start && nstart == 4)) continue;   /* no room: the note is not played */
        /* a note of the same key and channel still sounding ends first, as the arpeggiator's do (arpeggiator.md):
           its end would otherwise cut this one */
        for (int j = 0; j < q->nnotes; j++) if (q->nkey[j] == ev.key && q->nch[j] == ev.ch && q->nend[j] > f) q->nend[j] = f;
        i = q->nnotes++;
        q->nkey[i] = ev.key; q->nch[i] = ev.ch; q->nend[i] = f + dur; q->nfrom[i] = (long)f;
        if ((long)f <= start) starts[nstart++] = ev;
        else { q->start = ev; q->pending = 1; stop = (long)f; break; }
      }
    }
  }
  /* statement 7: the ends that fall in this span are sent at its start, before any start; a note that starts in it
     ends at the next span's start at the soonest */
  for (int i = 0; i < q->nnotes; ) {
    if (q->nend[i] < (double)stop && q->nfrom[i] < start) {
      if (count < max) { out[count].on = 0; out[count].key = q->nkey[i]; out[count].ch = q->nch[i]; out[count].strike = 0; out[count].first = 0; count++; }
      q->nnotes--; q->nkey[i] = q->nkey[q->nnotes]; q->nch[i] = q->nch[q->nnotes]; q->nend[i] = q->nend[q->nnotes]; q->nfrom[i] = q->nfrom[q->nnotes];
    } else i++;
  }
  for (int i = 0; i < nstart && count < max; i++) out[count++] = starts[i];
  *n = count; q->now = stop;
  return (int)(stop - start);
}
