/* rack_text.c - RACK reads the effects part of a preset's text: six nodes, each a kind of effect with its controls'
 * settings ("5.95 kHz", "1/8d note", "-oo dB", "on") and, beside a control, which slots move it and how far
 * ("Decay_Mod21" = "-51 %": slot 22 takes Decay 51 hundredths of its whole way down when the slot is at 1).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "rack_int.h"

/* ---- numbers and units ---- */
static int is_digit(char c) { return c >= '0' && c <= '9'; }
static const char *skip_sp(const char *s, const char *e) { while (s < e && (*s == ' ' || *s == '\t' || *s == '!')) s++; return s; }

/* a number as the makers write it ("-0.5", "+12.0000", "1e-05"); NULL when none stands at s */
static const char *num(const char *s, const char *e, double *out) {
  const char *p = s; double sign = 1, v = 0; int any = 0;
  if (p < e && (*p == '+' || *p == '-')) { if (*p == '-') sign = -1; p++; }
  while (p < e && is_digit(*p)) { v = v * 10 + (*p - '0'); p++; any = 1; }
  if (p < e && *p == '.') {
    double f = 0.1; p++;
    while (p < e && is_digit(*p)) { v += (*p - '0') * f; f *= 0.1; p++; any = 1; }
  }
  if (!any) return NULL;
  if (p + 1 < e && (*p == 'e' || *p == 'E') && (is_digit(p[1]) || ((p[1] == '-' || p[1] == '+') && p + 2 < e && is_digit(p[2])))) {
    int es = 1, ex = 0; p++;
    if (*p == '-') { es = -1; p++; } else if (*p == '+') p++;
    while (p < e && is_digit(*p)) { if (ex < 400) ex = ex * 10 + (*p - '0'); p++; }
    v = v == 0 ? 0 : v * pow(10.0, es * ex);
  }
  if (!(v < 1e30)) return NULL;                       /* "1e999", a thousand digits: not a number we play */
  *out = sign * v; return p;
}
static int word_is(const char *s, const char *e, const char *w) {
  size_t n = strlen(w); return (size_t)(e - s) == n && memcmp(s, w, n) == 0;
}
static int starts(const char *s, const char *e, const char *w) {
  size_t n = strlen(w); return (size_t)(e - s) >= n && memcmp(s, w, n) == 0;
}
static const char *trim_end(const char *s, const char *e) { while (e > s && (e[-1] == ' ' || e[-1] == '\t')) e--; return e; }

int rk_text_value(const rk_ctl *c, const char *s, const char *e, float *out) {
  double v = 0; const char *p;
  s = skip_sp(s, e); e = trim_end(s, e);
  if (c->names && c->kind != RK_ENUM) {               /* a word where a number is expected ("Auto", "Nuke"): past the top */
    int i = 0; const char *w = c->names;
    while (*w) { if (word_is(s, e, w)) { *out = c->hi + 1 + (float)i; return 1; } w += strlen(w) + 1; i++; }
  }
  switch (c->kind) {
    case RK_ONOFF:
      if (word_is(s, e, "on") || word_is(s, e, "On") || word_is(s, e, "1")) { *out = 1; return 1; }
      if (word_is(s, e, "off") || word_is(s, e, "Off") || word_is(s, e, "0")) { *out = 0; return 1; }
      if ((p = num(s, e, &v)) != NULL) { *out = v != 0; return 1; }
      return 0;
    case RK_ENUM: {
      int i = 0; const char *w = c->names;
      while (w && *w) { if (word_is(s, e, w)) { *out = (float)i; return 1; } w += strlen(w) + 1; i++; }
      return 0;
    }
    case RK_PAN:
      if (word_is(s, e, "C")) { *out = 0; return 1; }
      if ((p = num(s, e, &v)) == NULL) return 0;
      p = skip_sp(p, e);
      if (p < e && *p == 'L') v = -fabs(v);
      if (p < e && *p == 'R') v = fabs(v);
      *out = (float)v; return 1;
    case RK_DB:
      if (starts(s, e, "-oo") || starts(s, e, "-inf")) { *out = RK_OFF_DB; return 1; }
      if ((p = num(s, e, &v)) == NULL) return 0;
      p = skip_sp(p, e);
      if (starts(p, e, "mdB")) v *= 0.001;
      *out = (float)v; return 1;
    case RK_HZ:
      if ((p = num(s, e, &v)) == NULL) return 0;
      p = skip_sp(p, e);
      if (starts(p, e, "kHz")) v *= 1000; else if (starts(p, e, "mHz")) v *= 0.001;
      *out = (float)v; return 1;
    case RK_MS:
      if ((p = num(s, e, &v)) == NULL) return 0;
      p = skip_sp(p, e);
      if (starts(p, e, "ms")) { }
      else if (starts(p, e, "us") || starts(p, e, "\xC2\xB5s")) v *= 0.001;
      else if (starts(p, e, "s")) v *= 1000;
      *out = (float)v; return 1;
    case RK_NOTE: {                                    /* "1/8d note", "1/16T", "2 note", "4d note" */
      double d = 1;
      if ((p = num(s, e, &v)) == NULL) return 0;
      if (p < e && *p == '/') { const char *q = num(p + 1, e, &d); if (!q || d <= 0) return 0; p = q; }
      v /= d;
      if (p < e && (*p == 'd' || *p == 'D')) v *= 1.5;
      else if (p < e && (*p == 't' || *p == 'T')) v *= 2.0 / 3.0;
      *out = (float)v; return 1;
    }
    default:                                           /* RK_NUM, RK_PCT, RK_ST, RK_DEG: the number; the unit says nothing more */
      if ((p = num(s, e, &v)) == NULL) return 0;
      *out = (float)v; return 1;
  }
}

/* ---- a control's way ---- */
/* The note lengths a synced time can take, shortest first: 1/64 up to 16 whole notes, each also dotted and as a
 * triplet (in whole notes). LAW notes: which lengths the original's list holds and in what order is read from the
 * "moved" takes; this is every length the 584 presets counted use, by length. A fixed table: nothing is shared
 * between racks that load at once. */
#define RK_NOTES 33
static const double NOTE_TAB[RK_NOTES] = {
  1 / 96., 1 / 64., 1 / 48., 3 / 128., 1 / 32., 1 / 24., 3 / 64., 1 / 16., 1 / 12., 3 / 32., 1 / 8., 1 / 6., 3 / 16., 1 / 4.,
  1 / 3., 3 / 8., 1 / 2., 2 / 3., 3 / 4., 1, 4 / 3., 3 / 2., 2, 8 / 3., 3, 4, 16 / 3., 6, 8, 32 / 3., 12, 16, 24 };
static double note_at(int i) { return NOTE_TAB[i < 0 ? 0 : i >= RK_NOTES ? RK_NOTES - 1 : i]; }      /* i = 0..32 by length */
static int note_near(double v) {
  int best = 0; double bd = 1e9;
  for (int i = 0; i < RK_NOTES; i++) { double d = fabs(log(note_at(i) / (v > 1e-9 ? v : 1e-9))); if (d < bd) { bd = d; best = i; } }
  return best;
}

/* the two ways of a level (rack-q8): where its bottom and top stand inside, and back to dB */
#define AMP_C 0.016367754
static double way_x(int taper, double db) {
  if (db <= RK_OFF_DB + 1) return taper == RT_AMP ? log2(AMP_C) : 0;
  return taper == RT_AMP ? log2(pow(10.0, db / 20.0) + AMP_C) : pow(10.0, db / 60.0);
}
static double way_db(int taper, double x) {
  double g = taper == RT_AMP ? exp2(x) - AMP_C : x * x * x;
  return g <= 1e-12 ? RK_OFF_DB : 20 * log10(g);
}
double rk_pos_of(const rk_ctl *c, double v) {
  double lo = c->lo, hi = c->hi, p;
  switch (c->taper) {
    case RT_LOG: v = rk_clamp(v, fmin(lo, hi), fmax(lo, hi)); p = log(v / lo) / log(hi / lo); break;
    case RT_ATAN: p = (atan(v / 8) - atan(lo / 8)) / (atan(hi / 8) - atan(lo / 8)); break;
    case RT_DBOO: if (v <= RK_OFF_DB + 1) return 0; p = (v - lo) / (hi - lo); if (p < 1e-4) p = 1e-4; break;
    case RT_AMP: case RT_CUBE: { double b = way_x(c->taper, lo); p = (way_x(c->taper, v) - b) / (way_x(c->taper, hi) - b); break; }
    case RT_NOTES: { int a = note_near(lo), b = note_near(hi); p = b > a ? (double)(note_near(v) - a) / (b - a) : 0; break; }
    default: p = hi != lo ? (v - lo) / (hi - lo) : 0;
  }
  return rk_clamp(p, 0, 1);
}
double rk_nat_of(const rk_ctl *c, double p) {
  double lo = c->lo, hi = c->hi;
  p = rk_clamp(p, 0, 1);
  switch (c->taper) {
    case RT_LOG: return lo * pow(hi / lo, p);
    case RT_ATAN: return 8 * tan(atan(lo / 8) + p * (atan(hi / 8) - atan(lo / 8)));
    case RT_DBOO: return p <= 0 ? RK_OFF_DB : lo + p * (hi - lo);
    case RT_AMP: case RT_CUBE: { double b = way_x(c->taper, lo); return way_db(c->taper, b + p * (way_x(c->taper, hi) - b)); }
    case RT_STEP: return floor(lo + p * (hi - lo) + 0.5);
    case RT_NOTES: { int a = note_near(lo), b = note_near(hi); return note_at(a + (int)floor(p * (b - a) + 0.5)); }
    default: return lo + p * (hi - lo);
  }
}

/* ---- the file ---- */
static const char *find(const char *s, const char *e, const char *w) {
  size_t n = strlen(w);
  if ((size_t)(e - s) < n) return NULL;
  for (const char *p = s; p + n <= e; p++) if (*p == *w && memcmp(p, w, n) == 0) return p;
  return NULL;
}
/* the value of attribute `name` inside the tag that starts at s and ends at close ('>'); *ve = its end */
static const char *attr(const char *s, const char *close, const char *name, const char **ve) {
  size_t n = strlen(name);
  for (const char *p = s; p + n + 2 < close; p++) {
    if ((p[-1] == ' ' || p[-1] == '\t' || p[-1] == '\n' || p[-1] == '\r') && memcmp(p, name, n) == 0 && p[n] == '=' && (p[n + 1] == '"' || p[n + 1] == '\'')) {
      char q = p[n + 1]; const char *v = p + n + 2, *x = v;
      while (x < close && *x != q) x++;
      if (x >= close) return NULL;
      *ve = x; return v;
    }
  }
  return NULL;
}
/* text between quotes into a small buffer, the five entities of XML made characters again */
static void unquote(const char *s, const char *e, char *out, size_t cap) {
  size_t n = 0;
  while (s < e && n + 1 < cap) {
    if (*s == '&') {
      static const char *const ent[] = { "&amp;", "&lt;", "&gt;", "&quot;", "&apos;" }; static const char ch[] = "&<>\"'"; int hit = 0;
      for (int i = 0; i < 5; i++) { size_t l = strlen(ent[i]); if ((size_t)(e - s) >= l && memcmp(s, ent[i], l) == 0) { out[n++] = ch[i]; s += l; hit = 1; break; } }
      if (hit) continue;
    }
    out[n++] = *s++;
  }
  out[n] = 0;
}

/* called by rack.c for each node, then for each of its settings */
int rk_read_nodes(const char *xml, size_t len, void *ctx,
                  void (*node)(void *ctx, int place, const char *name, const char *cls),
                  void (*setting)(void *ctx, int place, const char *name, const char *val)) {
  const char *lim = xml + len, *p = find(xml, lim, "name=\"EffectNodes\""), *end;
  int place = 0;
  if (!p) return -1;
  end = find(p, lim, "name=\"ArpNode\"");               /* the arpeggiator's node follows the six; it is not ours */
  if (!end) end = lim;
  while (place < RACK_PLACES && (p = find(p, end, "<NodeStringState")) != NULL) {
    const char *close = p, *stop, *a, *ae; char nm[48], cl[48];
    while (close < end && *close != '>') close++;
    if (close >= end) break;
    stop = find(close, end, "</NodeStringState>"); if (!stop) stop = end;
    nm[0] = cl[0] = 0;
    if ((a = attr(p + 1, close, "effect_name", &ae)) != NULL) unquote(a, ae, nm, sizeof nm);
    if ((a = attr(p + 1, close, "effect_class", &ae)) != NULL) unquote(a, ae, cl, sizeof cl);
    node(ctx, place, nm, cl);
    for (const char *t = close; (t = find(t, stop, "<EffectParamTuple")) != NULL; ) {
      const char *tc = t, *n0, *n1, *v0, *v1; char name[64], val[64];
      while (tc < stop && *tc != '>') tc++;
      if (tc >= stop) break;
      n0 = attr(t + 1, tc, "name", &n1); v0 = attr(t + 1, tc, "val", &v1);
      if (n0 && v0) { unquote(n0, n1, name, sizeof name); unquote(v0, v1, val, sizeof val); setting(ctx, place, name, val); }
      t = tc;
    }
    p = stop; place++;
  }
  return place > 0 ? 0 : -1;
}
