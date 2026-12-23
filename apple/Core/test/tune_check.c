/* tune_check.c - the check of touch/glow_tune.c against touch/tunings.md, 12 cases. Built and run by run.sh. The pitches
 * are held against another program's (tune_gold.h, Surge Synth Team's tuning-library), the rest against the spec.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "glow_tune.h"
#include "tune_gold.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails, said; static const char *in_case;
static void bad(const char *f, ...) { va_list a; va_start(a, f); fails++; if (said++ < 4) { printf("  %s: ", in_case); vprintf(f, a); printf("\n"); } va_end(a); }
#define FENCE 1024
static struct { unsigned char a[FENCE]; glow_scale s; unsigned char b[FENCE]; glow_map m; unsigned char c[FENCE]; float p[128]; unsigned char d[FENCE]; int16_t st[128]; unsigned char e[FENCE]; } R;
static void fresh(void) { memset(&R, 0xA5, sizeof R); }
static int all_a5(const void *p, size_t n) { for (size_t i = 0; i < n; i++) if (((const unsigned char *)p)[i] != 0xA5) return 0; return 1; }
static void fences(void) { if (!all_a5(R.a, FENCE) || !all_a5(R.b, FENCE) || !all_a5(R.c, FENCE) || !all_a5(R.d, FENCE) || !all_a5(R.e, FENCE)) { bad("memory outside the structs was written"); fresh(); } }
/* the text goes in with digits right behind it, so that reading past its end shows */
static char room[1 << 16];
static char *behind(const char *t, int n) { memset(room, '7', sizeof room); room[0] = '\n'; memcpy(room + 1, t, (size_t)n); return room + 1; }
static int scl_n(const char *t, int n) { return glow_scl_read(behind(t, n), n, &R.s); }
static int scl(const char *t) { return scl_n(t, (int)strlen(t)); }
static int kbm(const char *t) { return glow_kbm_read(behind(t, (int)strlen(t)), (int)strlen(t), &R.m); }
static void quote(const char *t) { if (said <= 4) { printf("      the text: \""); for (int i = 0; t[i] && i < 150; i++) if (t[i] == '\n') printf("\\n"); else if (t[i] == '\r') printf("\\r"); else if (t[i] == '\t') printf("\\t"); else putchar(t[i]); printf("\"\n"); } }
static void want_scl(const char *t, int code) { fresh(); const int r = scl(t); if (r != code) { bad("glow_scl_read gives %d, not %d", r, code); quote(t); } if (code && !all_a5(&R.s, sizeof R.s)) { bad("the scale was written though the text is faulty"); quote(t); } fences(); }
static void want_kbm(const char *t, int code) { fresh(); const int r = kbm(t); if (r != code) { bad("glow_kbm_read gives %d, not %d", r, code); quote(t); } if (code && !all_a5(&R.m, sizeof R.m)) { bad("the mapping was written though the text is faulty"); quote(t); } fences(); }
static void near_(const char *what, double a, double b, double e) { if (!(fabs(a - b) <= e)) bad("%s is %.6f, not %.6f", what, a, b); }

static void c_gold(void)
{
  for (int i = 0; i < (int)(sizeof GOLD / sizeof GOLD[0]); i++) {
    const gold_row *g = &GOLD[i]; fresh();
    int r = scl(g->scl); if (r) { bad("%s: glow_scl_read gives %d", g->name, r); continue; }
    if (g->kbm && (r = kbm(g->kbm))) { bad("%s: glow_kbm_read gives %d", g->name, r); continue; }
    if ((r = glow_tune_make(&R.s, g->kbm ? &R.m : 0, R.p, R.st))) { bad("%s: glow_tune_make gives %d", g->name, r); continue; }
    for (int n = 0; n < 128; n++) if (!(fabs(R.p[n] - g->pitch[n]) < 2e-4)) { bad("%s: MIDI note %d has pitch %.5f, not %.5f", g->name, n, R.p[n], g->pitch[n]); break; }
    for (int n = 0; n < 128; n++) if (R.st[n] != g->step[n]) { bad("%s: MIDI note %d is step %d, not %d", g->name, n, R.st[n], g->step[n]); break; }
    fences();
  }
}
static double one(const char *line)            /* a scale of one note: its cents */
{ char t[600]; snprintf(t, sizeof t, "x\n2\n%s\n9999.0\n", line); fresh(); const int r = scl(t); fences(); if (r) { bad("the line \"%s\" gives %d", line, r); return NAN; } return R.s.cents[1]; }
static void c_words(void)
{
  static const struct { const char *t; double c; } Q[] = { { "81/64", 407.820003 }, { "408.0", 408 }, { "408.", 408 }, { "5", 2786.313714 }, { "-5.0", -5 }, { "10/20", -1200 }, { "100.0 cents", 100 }, { "100.0 C#", 100 }, { "   5/4   E\\", 386.313714 },
    { "\t3/2\tfifth", 701.955001 }, { "5/4 a third, 386.3 cents", 386.313714 }, { "2 1/2", 1200 }, { ".5", 0.5 }, { "-.25", -0.25 }, { "701.955", 701.955 }, { "2147483647/2147483646", 8.06e-7 }, { "0.0", 0 }, { "1/1", 0 }, { "0000000003/2", 701.955001 }, { "123456.7890123", 123456.789012 } };
  for (int i = 0; i < (int)(sizeof Q / sizeof Q[0]); i++) { const double c = one(Q[i].t); if (!(fabs(c - Q[i].c) < 1e-5)) bad("the line \"%s\" is %.6f cents, not %.6f", Q[i].t, c, Q[i].c); }
}
static void c_lines(void)
{
  static const char *const T[] = { "! a.scl\n!\nName\n! 5\n 3\n!\n 100.0\n! 150.0\n 3/2\n 2/1\n", "! a.scl\r\n!\r\nName\r\n! 5\r\n 3\r\n!\r\n 100.0\r\n! 150.0\r\n 3/2\r\n 2/1\r\n", "! a.scl\r!\rName\r! 5\r 3\r!\r 100.0\r! 150.0\r 3/2\r 2/1",
    "\xEF\xBB\xBF! a.scl\nName\n3 notes 5\n\n100.0\n  \t\n3/2 9.\n\n\n2/1\nand words\n4/1\n", "\xEF\xBB\xBFName\n3\t\n100.0\n3/2\n2/1", "  Name \t\n3\n100.0\t!x\n3/2\n2/1\n!" };
  for (int i = 0; i < 6; i++) { want_scl(T[i], 0); if (R.s.count != 3 || strcmp(R.s.name, "Name")) { bad("count %d and name \"%.20s\", not 3 and \"Name\"", R.s.count, R.s.name); quote(T[i]); } near_("cents[0]", R.s.cents[0], 0, 0); near_("cents[1]", R.s.cents[1], 100, 1e-9); near_("cents[2]", R.s.cents[2], 701.955, 1e-4); near_("period", R.s.period, 1200, 1e-9); }
  fresh(); int r = scl_n("Name\n1\n1200.0\n", 12); if (r) bad("a text of 12 bytes that ends in \"1200.\" gives %d", r); near_("the period of a text cut after \"1200.\"", R.s.period, 1200, 1e-9);
  fresh(); r = scl_n("Name\n1\n3/2\n", 8); if (r) bad("a text cut after \"3\" gives %d", r); near_("the period of a text cut after \"3\"", R.s.period, 1901.955001, 1e-5);
}
static void c_name(void)
{
  want_scl("\n1\n2/1\n", 0); if (R.s.name[0]) bad("an empty description became \"%.20s\"", R.s.name);
  want_scl("!x\n \t \n1\n2/1\n", 0); if (R.s.name[0]) bad("a description of spaces became \"%.20s\"", R.s.name);
  want_scl("12\n1\n2/1\n", 0); if (strcmp(R.s.name, "12") || R.s.count != 1) bad("the description \"12\" became \"%.20s\", count %d", R.s.name, R.s.count);
  char t[300], w[64]; for (int i = 0; i < 63; i++) w[i] = (char)('a' + i % 26); w[63] = 0;
  snprintf(t, sizeof t, "  %sTOO LONG\n1\n2/1\n", w); want_scl(t, 0); if (strncmp(R.s.name, w, 64)) bad("a long description became \"%.63s\"", R.s.name);
  snprintf(t, sizeof t, "%s\n1\n2/1\n", w); want_scl(t, 0); if (strncmp(R.s.name, w, 64)) bad("a description of 63 bytes became \"%.63s\"", R.s.name);
}
static void c_scl_faults(void)
{
  static const struct { const char *t; int code; } Q[] = { { "", -1 }, { "! only\n! comments\n", -1 }, { "Name", -1 }, { "Name\n3\n", -1 }, { "Name\n3\n100.0\n200.0", -1 }, { "Name\n\n \n", -1 }, { "Name\ntwo\n2/1\n1/1\n", -2 }, { "Name\n-1\n2/1\n", -2 }, { "Name\n1.0\n2/1\n", -2 }, { "Name\n0\n", -4 }, { "Name\n257\n", -3 }, { "Name\n9999999999\n", -3 }, { "Name\n99999999999\n", -2 },
    { "N\n1\n-3/2\n", -2 }, { "N\n1\n3/-2\n", -2 }, { "N\n1\n0/2\n", -2 }, { "N\n1\n3/0\n", -2 }, { "N\n1\n3/\n", -2 }, { "N\n1\n/2\n", -2 }, { "N\n1\n3/2/1\n", -2 }, { "N\n1\n0\n", -2 }, { "N\n1\nx\n", -2 }, { "N\n1\n1.2.3\n", -2 }, { "N\n1\n.\n", -2 }, { "N\n1\n-.\n", -2 }, { "N\n1\n1.0e3\n", -2 }, { "N\n1\n+5.0\n", -2 }, { "N\n1\n701,955\n", -2 }, { "N\n1\n1200.0cents\n", -2 }, { "N\n1\n3/2.\n", -2 },
    { "N\n1\n--5.0\n", -2 }, { "N\n1\n12345678901/3\n", -2 }, { "N\n1\n1234567890123456789012345678.90\n", -2 }, { "N\n1\n0.0\n", -4 }, { "N\n1\n1/1\n", -4 }, { "N\n2\n2/1\n1/2\n", -4 }, { "N\n1\n-5.0\n", -4 }, { "N\n3\n2/1\nx\n", -2 }, { "N\n2\n2/1\n", -1 }, { "N\n1\n !x\n2/1\n", -2 } };
  for (int i = 0; i < (int)(sizeof Q / sizeof Q[0]); i++) want_scl(Q[i].t, Q[i].code);
  static char big[40000]; int n = sprintf(big, "Most\n256\n"); for (int i = 1; i <= 256; i++) n += sprintf(big + n, "%d.0\n", i * 5); want_scl(big, 0); if (R.s.count != 256 || R.s.cents[255] != 1275 || R.s.period != 1280) bad("a scale of 256 notes is read wrong");
}
static void c_kbm_read(void)
{
  want_kbm("! map\n! size\n 5 keys\n\n3\n100\n60 (middle C)\n69\n440.5 Hz, 1.0\n7\n!\n0\nx\nX nothing\n 2 two 3\n4\n9\n", 0);
  if (R.m.size != 5 || R.m.first != 3 || R.m.last != 100 || R.m.middle != 60 || R.m.reference != 69 || R.m.octave != 7) bad("read size %d first %d last %d middle %d reference %d octave %d, not 5 3 100 60 69 7", R.m.size, R.m.first, R.m.last, R.m.middle, R.m.reference, R.m.octave);
  near_("hz", R.m.hz, 440.5, 1e-12); if (R.m.key[0] != 0 || R.m.key[1] != -1 || R.m.key[2] != -1 || R.m.key[3] != 2 || R.m.key[4] != 4) bad("keys %d %d %d %d %d, not 0 -1 -1 2 4", R.m.key[0], R.m.key[1], R.m.key[2], R.m.key[3], R.m.key[4]);
  for (int i = 5; i < GLOW_TUNE_KEYS; i++) if (R.m.key[i] != GLOW_TUNE_X) { bad("key[%d] is not used, yet it is %d, not -1", i, R.m.key[i]); break; }
  want_kbm("6\r\n0\r\n127\r\n60\r\n60\r\n260\r\n6\r\n0\r\n1\r\n", 0); if (R.m.key[1] != 1 || R.m.key[2] != -1 || R.m.key[5] != -1) bad("entries left out at the end should be keys without a note"); near_("a frequency without a point", R.m.hz, 260, 1e-12);
  want_kbm("0\n0\n127\n60\n69\n440.0\n0", 0); if (R.m.size || R.m.octave) bad("a mapping without entries: size %d, octave %d", R.m.size, R.m.octave);
}
static void c_kbm_faults(void)
{
  static const struct { const char *t; int code; } Q[] = { { "", -1 }, { "12\n", -1 }, { "0\n0\n127\n60\n69\n440.0\n", -1 }, { "257\n", -3 }, { "-1\n", -2 }, { "x\n", -2 }, { "0\n-1\n", -2 }, { "0\n0\n128\n", -2 }, { "0\n0\n127\n128\n", -2 }, { "0\n0\n127\n60\n200\n", -2 }, { "0\n0\n127\n60\n69\n0\n0\n", -2 }, { "0\n0\n127\n60\n69\n-440.0\n0\n", -2 }, { "0\n0\n127\n60\n69\nA\n0\n", -2 },
    { "0\n0\n127\n60\n69\n440.0\n1025\n", -2 }, { "0\n0\n127\n60\n69\n440.0\n-12\n", -2 }, { "2\n0\n127\n60\n69\n440.0\n12\n0\n-1\n", -2 }, { "2\n0\n127\n60\n69\n440.0\n12\n0\n1025\n", -2 }, { "2\n0\n127\n60\n69\n440.0\n12\n0\ny\n", -2 }, { "2\n0\n127\n60\n69\n440.0\n12\n0\nxx\n", -2 }, { "2\n0\n127\n60\n69\n440.0\n12\n0\n1.0\n", -2 } };
  for (int i = 0; i < (int)(sizeof Q / sizeof Q[0]); i++) want_kbm(Q[i].t, Q[i].code);
}
static int make(const char *s, const char *m) { fresh(); if (scl(s) || (m && kbm(m))) { bad("the texts of this case are not read"); return 99; } const int r = glow_tune_make(&R.s, m ? &R.m : 0, R.p, R.st); fences(); return r; }
#define MAJOR7 "M\n7\n200.0\n400.0\n500.0\n700.0\n900.0\n1100.0\n2/1\n"
static void c_make(void)
{
  int r = make(MAJOR7, "3\n0\n127\n60\n60\n261.6255653006\n0\n0\n2\n9\n");           /* octave 0: seven steps a repeat; step 9 is step 2 an octave up */
  if (r) bad("glow_tune_make gives %d", r); static const struct { int n; double p; int s; } Q[] = { { 60, 60, 0 }, { 61, 64, 2 }, { 62, 76, 2 }, { 63, 72, 0 }, { 57, 48, 0 }, { 59, 64, 2 }, { 58, 52, 2 } };
  for (int i = 0; i < 7; i++) if (fabs(R.p[Q[i].n] - Q[i].p) > 2e-4 || R.st[Q[i].n] != Q[i].s) bad("octave 0: note %d has pitch %.4f step %d, not %.4f step %d", Q[i].n, R.p[Q[i].n], R.st[Q[i].n], Q[i].p, Q[i].s);
  r = make(MAJOR7, "12\n40\n80\n60\n60\n261.6255653006\n7\n0\nx\n1\nx\n2\n3\nx\n4\nx\n5\nx\n6\n"); if (r) bad("glow_tune_make gives %d", r);
  for (int n = 0; n < 128; n++) if (fabs(R.p[n] - n) > 2e-4) { bad("the white keys of a major scale: note %d (first and last do not count) has pitch %.4f", n, R.p[n]); break; }
  r = make(MAJOR7, "6\n0\n127\n60\n60\n261.6255653006\n7\n0\nx\nx\nx\n4\nx\n"); if (r) bad("glow_tune_make gives %d", r);     /* 60 is 60, 64 is 67, 66 is 72 */
  near_("a key without a note, a quarter of the way", R.p[61], 61.75, 2e-4); near_("three quarters", R.p[63], 65.25, 2e-4); near_("between two repeats", R.p[65], 69.5, 2e-4); if (R.st[61] != -1 || R.st[65] != -1) bad("a key without a note has step %d, not -1", R.st[61]);
  r = make(MAJOR7, "7\n0\n127\n63\n63\n311.1269837\n7\n0\n"); if (r) bad("glow_tune_make gives %d", r);                              /* only 63, 70, 77 ... 0 and 126, 133: past both ends */
  near_("note 0", R.p[0], 63 - 9 * 12, 2e-4); near_("note 127, its neighbour above is note 133", R.p[127], 63 + 9 * 12 + 12 / 7.0, 3e-4); near_("note 1", R.p[1], 63 - 108 + 12 / 7.0, 2e-4);
  r = make(MAJOR7, "7\n0\n127\n64\n64\n329.6275569\n7\n0\n"); near_("note 0, its neighbour below is note -6", R.p[0], 64 - 120 + 6 * 12 / 7.0, 3e-4);
}
static void c_reference(void)
{
  int r = make(MAJOR7, "12\n0\n127\n60\n61\n277.18\n7\n0\nx\n1\nx\n2\n3\nx\n4\nx\n5\nx\n6\n"); if (r != GLOW_TUNE_REFERENCE) bad("the reference on a key without a note gives %d, not -5", r); if (!all_a5(R.p, sizeof R.p) || !all_a5(R.st, sizeof R.st)) bad("pitches were written though it cannot be tuned");
  r = make(MAJOR7, "4\n0\n127\n60\n61\n277.18\n7\nx\nx\n"); if (r != GLOW_TUNE_REFERENCE) bad("a mapping without any note gives %d, not -5", r);
}
static void c_plain(void)
{
  int r = make(MAJOR7, 0); if (r) bad("glow_tune_make gives %d", r); near_("no mapping: note 60", R.p[60], 60, 0); near_("note 61", R.p[61], 62, 1e-5); near_("note 59", R.p[59], 59, 1e-5); near_("note 53", R.p[53], 48, 1e-5); near_("note 52", R.p[52], 47, 1e-5); if (R.st[59] != 6 || R.st[53] != 0 || R.st[60] != 0 || R.st[127] != 4) bad("steps %d %d %d %d, not 6 0 0 4", R.st[59], R.st[53], R.st[60], R.st[127]);
}
static void c_equal(void)
{
  fresh(); int r = glow_scale_equal(19, 1200, &R.s); fences(); if (r) bad("it gives %d", r); if (R.s.count != 19 || R.s.name[0] || R.s.period != 1200) bad("19 equal steps: count %d, period %.3f", R.s.count, R.s.period); near_("cents[0]", R.s.cents[0], 0, 0); near_("cents[1]", R.s.cents[1], 63.157895, 1e-6); near_("cents[18]", R.s.cents[18], 1136.842105, 1e-6);
  r = glow_tune_make(&R.s, 0, R.p, R.st); near_("note 79", R.p[79], 72, 1e-5); glow_scale_equal(13, 1901.955001, &R.s); near_("13 steps to a twelfth: cents[1]", R.s.cents[1], 146.304231, 1e-5); near_("its period", R.s.period, 1901.955001, 1e-9);
  static const struct { int n; double p; int code; } Q[] = { { 0, 1200, -4 }, { -3, 1200, -4 }, { 12, 0, -4 }, { 12, -1, -4 }, { 12, NAN, -4 }, { 12, INFINITY, -4 }, { 257, 1200, -3 }, { 256, 1200, 0 }, { 1, 78, 0 } };
  for (int i = 0; i < 9; i++) { fresh(); r = glow_scale_equal(Q[i].n, Q[i].p, &R.s); fences(); if (r != Q[i].code) bad("%d steps to %.1f cents gives %d, not %d", Q[i].n, Q[i].p, r, Q[i].code); if (r && !all_a5(&R.s, sizeof R.s)) bad("the scale was written though it cannot be made"); }
}
static unsigned rng = 1; static double rnd(void) { rng = rng * 1664525u + 1013904223u; return (rng >> 8) / 16777216.0; }
static void c_storm(void)
{
  static const char *const W[] = { "0", "1", "2", "3", "5", "12", "60", "69", "127", "128", "440.0", "x", "X", "2/1", "3/2", "-", ".", "/", "!", "\n", "\n", "\n", "\n", "\r\n", "\r", " ", "\t", "-1", "701.955", "1e9", "9999999999", "\xEF\xBB\xBF", "\xFF", "abc", "100.0", "0.0", "1/0", "\0", "Name\n3\n", "12\n0\n127\n60\n69\n440.0\n12\n" };
  static char t[4096]; rng = 7; int good = 0;
  for (int k = 0; k < 60000; k++) {
    int n = 0; const int words = (int)(rnd() * 24); if (rnd() < 0.5) n = sprintf(t, rnd() < 0.5 ? "N\n%d\n" : "%d\n0\n127\n60\n64\n330.0\n5\n", (int)(rnd() * 4));
    for (int i = 0; i < words; i++) { const char *w = W[(int)(rnd() * 40)]; const int l = *w ? (int)strlen(w) : 1; memcpy(t + n, w, (size_t)l); n += l; if (rnd() < 0.4) t[n++] = '\n'; }
    fresh(); char *p = behind(t, n); const int a = glow_scl_read(p, n, &R.s), b = glow_kbm_read(p, n, &R.m); fences();
    if (a > 0 || a < -5 || b > 0 || b < -5) { bad("random text %d: answers %d and %d", k, a, b); return; }
    if (a ? !all_a5(&R.s, sizeof R.s) : R.s.count < 1 || R.s.count > 256 || !(R.s.period > 0) || R.s.cents[0] != 0) { bad("random text %d: the scale is not right for the answer %d", k, a); return; }
    if (b ? !all_a5(&R.m, sizeof R.m) : R.m.size < 0 || R.m.size > 256 || !(R.m.hz > 0)) { bad("random text %d: the mapping is not right for the answer %d", k, b); return; }
    if (b == 0) { glow_scale s; glow_scale_equal(1 + k % 40, 1200, &s); const int c = glow_tune_make(&s, &R.m, R.p, R.st); fences(); if (c == 0) { good++; for (int i = 0; i < 128; i++) if (!isfinite(R.p[i]) || R.st[i] < -1 || R.st[i] >= s.count) { bad("random text %d: note %d has pitch %f step %d", k, i, R.p[i], R.st[i]); return; } } else if (c != GLOW_TUNE_REFERENCE) { bad("random text %d: glow_tune_make gives %d", k, c); return; } }
  }
  if (good < 500) bad("only %d of the random mappings could be played", good);
}

typedef struct { const char *name; void (*run)(void); } one_case;
static const one_case CASES[] = { { "4 the pitches, as tuning-library has them (37 tunings)", c_gold }, { "1.4-2.3 what a line of a scale says", c_words }, { "1.1-1.3 lines and comments", c_lines }, { "2.1 the description", c_name }, { "2 faulty scales", c_scl_faults },
  { "3 a mapping", c_kbm_read }, { "3 faulty mappings", c_kbm_faults }, { "4.1-4.5 repeats, keys without a note", c_make }, { "4.6 no reference", c_reference }, { "4.7 no mapping", c_plain }, { "5 equal steps", c_equal }, { "60,000 random texts", c_storm } };
int main(void)
{
  const int due = (int)(sizeof CASES / sizeof CASES[0]); int passed = 0;
  for (int i = 0; i < due; i++) { in_case = CASES[i].name; fails = 0; said = 0; CASES[i].run(); if (!fails) passed++; else printf("FAIL %s (%d wrong)\n", CASES[i].name, fails); fflush(stdout); }
  printf("%d of %d cases pass\n", passed, due);
  return passed == due ? 0 : 1;
}
