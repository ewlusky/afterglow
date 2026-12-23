/* glow_tune.c - reads Scala .scl and .kbm files and turns them into 128 pitches (tunings.md).
 * Drafted by another AI model against test/tune_check.c, read line by line and held against a second version before it came in.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "include/glow_tune.h"
#include <math.h>
#include <string.h>

/* ------------------------------------------------------------------ lines */

typedef struct { const char *t; int n; int pos; } line_iter;

static void lines_init(line_iter *it, const char *text, int n)
{
  it->t = text;
  it->n = n;
  it->pos = 0;
  if (n >= 3 && (unsigned char)text[0] == 0xEF &&
      (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF)
    it->pos = 3; /* a byte-order mark at the very start is skipped */
}

/* A line ends at \n, \r or \r\n, or where the text ends. The terminator is not part of the line. */
static int next_line(line_iter *it, const char **s, int *len)
{
  if (it->pos >= it->n) return 0;
  int a = it->pos, e = a;
  while (e < it->n && it->t[e] != '\n' && it->t[e] != '\r') e++;
  int nx = e;
  if (e < it->n) {
    if (it->t[e] == '\r') {
      nx = e + 1;
      if (nx < it->n && it->t[nx] == '\n') nx++;
    } else {
      nx = e + 1;
    }
  }
  *s = it->t + a;
  *len = e - a;
  it->pos = nx;
  return 1;
}

static int is_comment(const char *s, int len) { return len > 0 && s[0] == '!'; }

static int is_blank(const char *s, int len)
{
  for (int i = 0; i < len; i++)
    if (s[i] != ' ' && s[i] != '\t') return 0;
  return 1;
}

/* Next line that is neither a comment nor only spaces and tabs. */
static int next_sig(line_iter *it, const char **s, int *len)
{
  while (next_line(it, s, len)) {
    if (is_comment(*s, *len)) continue;
    if (is_blank(*s, *len)) continue;
    return 1;
  }
  return 0;
}

/* The first word: after leading spaces and tabs, up to the next space, tab or line end. */
static void first_word(const char *s, int len, const char **w, int *wl)
{
  int i = 0;
  while (i < len && (s[i] == ' ' || s[i] == '\t')) i++;
  int a = i;
  while (i < len && s[i] != ' ' && s[i] != '\t') i++;
  *w = s + a;
  *wl = i - a;
}

/* ---------------------------------------------------------------- numbers */

/* Optional '-', then 1 to 10 digits, nothing else. */
static int parse_int(const char *w, int wl, long long *out)
{
  if (wl < 1) return 0;
  int i = 0, neg = 0;
  if (w[0] == '-') { neg = 1; i = 1; }
  if (wl - i < 1 || wl - i > 10) return 0;
  long long v = 0;
  for (; i < wl; i++) {
    unsigned char c = (unsigned char)w[i];
    if (c < '0' || c > '9') return 0;
    v = v * 10 + (c - '0');
  }
  *out = neg ? -v : v;
  return 1;
}

/* Optional '-', digits and at most one point, at least one digit, at most 30 bytes; no exponent. */
static int parse_dec(const char *w, int wl, double *out)
{
  if (wl < 1 || wl > 30) return 0;
  int i = 0, neg = 0;
  if (w[0] == '-') { neg = 1; i = 1; }
  double mant = 0.0;
  int frac = 0, dot = 0, digits = 0;
  for (; i < wl; i++) {
    unsigned char c = (unsigned char)w[i];
    if (c == '.') {
      if (dot) return 0;
      dot = 1;
    } else if (c >= '0' && c <= '9') {
      mant = mant * 10.0 + (double)(c - '0');
      digits++;
      if (dot) frac++;
    } else {
      return 0;
    }
  }
  if (digits < 1) return 0;
  double scale = 1.0;
  for (int k = 0; k < frac; k++) scale *= 10.0;
  double v = mant / scale;
  *out = neg ? -v : v;
  return 1;
}

/* a/b or a alone: a and b are 1 to 10 digits, above 0, no sign. Returns cents. */
static int parse_ratio(const char *w, int wl, double *cents)
{
  if (wl < 1) return 0;
  int slash = -1;
  for (int i = 0; i < wl; i++) {
    if (w[i] == '/') {
      if (slash >= 0) return 0;
      slash = i;
    }
  }
  int alen = (slash < 0) ? wl : slash;
  int blen = (slash < 0) ? 1 : wl - slash - 1;
  if (alen < 1 || alen > 10 || blen < 1 || blen > 10) return 0;
  long long a = 0, b = 1;
  for (int i = 0; i < alen; i++) {
    unsigned char c = (unsigned char)w[i];
    if (c < '0' || c > '9') return 0;
    a = a * 10 + (c - '0');
  }
  if (slash >= 0) {
    b = 0;
    for (int i = 0; i < blen; i++) {
      unsigned char c = (unsigned char)w[slash + 1 + i];
      if (c < '0' || c > '9') return 0;
      b = b * 10 + (c - '0');
    }
  }
  if (a <= 0 || b <= 0) return 0;
  *cents = 1200.0 * log2((double)a / (double)b);
  return 1;
}

/* ------------------------------------------------------------------ .scl */

int glow_scl_read(const char *text, int n, glow_scale *s)
{
  line_iter it;
  lines_init(&it, text, n);
  const char *ln;
  int ll;

  /* 2.1 description: first line that is not a comment, even when empty or only spaces */
  const char *desc = 0;
  int dlen = 0;
  while (next_line(&it, &ln, &ll)) {
    if (is_comment(ln, ll)) continue;
    desc = ln;
    dlen = ll;
    break;
  }
  if (!desc) return GLOW_TUNE_SHORT;

  glow_scale tmp;
  memset(&tmp, 0, sizeof tmp);
  int a = 0;
  while (a < dlen && (desc[a] == ' ' || desc[a] == '\t')) a++;
  int b = dlen;
  while (b > a && (desc[b - 1] == ' ' || desc[b - 1] == '\t')) b--;
  int cnt = b - a;
  if (cnt > GLOW_TUNE_NAME - 1) cnt = GLOW_TUNE_NAME - 1;
  if (cnt > 0) memcpy(tmp.name, desc + a, (size_t)cnt);

  /* 2.2 how many notes follow */
  if (!next_sig(&it, &ln, &ll)) return GLOW_TUNE_SHORT;
  const char *w;
  int wl;
  first_word(ln, ll, &w, &wl);
  long long v;
  if (!parse_int(w, wl, &v)) return GLOW_TUNE_NUMBER;
  if (v < 0) return GLOW_TUNE_NUMBER;
  if (v == 0) return GLOW_TUNE_PERIOD;
  if (v > GLOW_TUNE_STEPS) return GLOW_TUNE_BIG;
  int count = (int)v;

  /* 2.3 the notes, one a line */
  double note[GLOW_TUNE_STEPS];
  for (int k = 0; k < count; k++) {
    if (!next_sig(&it, &ln, &ll)) return GLOW_TUNE_SHORT;
    first_word(ln, ll, &w, &wl);
    int dot = 0;
    for (int j = 0; j < wl; j++)
      if (w[j] == '.') { dot = 1; break; }
    double val;
    if (dot) {
      if (!parse_dec(w, wl, &val)) return GLOW_TUNE_NUMBER;
    } else {
      if (!parse_ratio(w, wl, &val)) return GLOW_TUNE_NUMBER;
    }
    note[k] = val;
  }

  /* 2.4 the last note is where the scale repeats */
  if (!(note[count - 1] > 0.0)) return GLOW_TUNE_PERIOD;
  tmp.count = count;
  tmp.cents[0] = 0.0;
  for (int k = 1; k < count; k++) tmp.cents[k] = note[k - 1];
  tmp.period = note[count - 1];

  *s = tmp;
  return GLOW_TUNE_OK;
}

/* ------------------------------------------------------------------ .kbm */

static int kbm_int(line_iter *it, int lo, int hi, int *dst)
{
  const char *ln, *w;
  int ll, wl;
  if (!next_sig(it, &ln, &ll)) return GLOW_TUNE_SHORT;
  first_word(ln, ll, &w, &wl);
  long long v;
  if (!parse_int(w, wl, &v)) return GLOW_TUNE_NUMBER;
  if (v < lo || v > hi) return GLOW_TUNE_NUMBER;
  *dst = (int)v;
  return GLOW_TUNE_OK;
}

int glow_kbm_read(const char *text, int n, glow_map *m)
{
  line_iter it;
  lines_init(&it, text, n);
  const char *ln, *w;
  int ll, wl, c;

  glow_map tmp;
  memset(&tmp, 0, sizeof tmp);
  for (int i = 0; i < GLOW_TUNE_KEYS; i++) tmp.key[i] = GLOW_TUNE_X;

  /* 3.1 size */
  if (!next_sig(&it, &ln, &ll)) return GLOW_TUNE_SHORT;
  first_word(ln, ll, &w, &wl);
  long long v;
  if (!parse_int(w, wl, &v)) return GLOW_TUNE_NUMBER;
  if (v < 0) return GLOW_TUNE_NUMBER;
  if (v > GLOW_TUNE_KEYS) return GLOW_TUNE_BIG;
  int size = (int)v;
  tmp.size = size;

  /* 3.2-3.5 first, last, middle, reference */
  if ((c = kbm_int(&it, 0, 127, &tmp.first)) != GLOW_TUNE_OK) return c;
  if ((c = kbm_int(&it, 0, 127, &tmp.last)) != GLOW_TUNE_OK) return c;
  if ((c = kbm_int(&it, 0, 127, &tmp.middle)) != GLOW_TUNE_OK) return c;
  if ((c = kbm_int(&it, 0, 127, &tmp.reference)) != GLOW_TUNE_OK) return c;

  /* 3.6 frequency in Hz: decimal or integer, above 0 */
  if (!next_sig(&it, &ln, &ll)) return GLOW_TUNE_SHORT;
  first_word(ln, ll, &w, &wl);
  double hz;
  if (!parse_dec(w, wl, &hz) || !(hz > 0.0)) return GLOW_TUNE_NUMBER;
  tmp.hz = hz;

  /* 3.7 formal octave */
  if ((c = kbm_int(&it, 0, 1024, &tmp.octave)) != GLOW_TUNE_OK) return c;

  /* 3.8 entries; when the text ends early, the rest have no note */
  for (int k = 0; k < size; k++) {
    if (!next_sig(&it, &ln, &ll)) break;
    first_word(ln, ll, &w, &wl);
    if (wl == 1 && (w[0] == 'x' || w[0] == 'X')) {
      tmp.key[k] = GLOW_TUNE_X;
    } else {
      long long ev;
      if (!parse_int(w, wl, &ev)) return GLOW_TUNE_NUMBER;
      if (ev < 0 || ev > 1024) return GLOW_TUNE_NUMBER;
      tmp.key[k] = (int16_t)ev;
    }
  }

  *m = tmp;
  return GLOW_TUNE_OK;
}

/* --------------------------------------------------------------- pitches */

/* floor division: q = floor(a / b), r = a - q * b in 0..b-1 (b > 0) */
static void floor_div(int a, int b, int *q, int *r)
{
  int qq = a / b, rr = a % b;
  if (rr < 0) { rr += b; qq -= 1; }
  *q = qq;
  *r = rr;
}

/* cents of degree d, with d = r * count + j: r * period + cents[j] */
static double degree_cents(const glow_scale *s, int d)
{
  int q, r;
  floor_div(d, s->count, &q, &r);
  return (double)q * s->period + s->cents[r];
}

/* scale degree played by a note; 0 when its key has no note. size 0: every key is the next note. */
static int note_degree(int size, int middle, int octave, const glow_map *m, int note, int *d)
{
  if (size <= 0) {
    *d = note - middle;
    return 1;
  }
  int q, i;
  floor_div(note - middle, size, &q, &i);
  int16_t k = m->key[i];
  if (k == GLOW_TUNE_X) return 0;
  *d = q * octave + (int)k;
  return 1;
}

int glow_scale_equal(int count, double period, glow_scale *s)
{
  if (count < 1) return GLOW_TUNE_PERIOD;
  if (count > GLOW_TUNE_STEPS) return GLOW_TUNE_BIG;
  if (!(period > 0.0) || !isfinite(period)) return GLOW_TUNE_PERIOD;

  glow_scale tmp;
  memset(&tmp, 0, sizeof tmp);
  tmp.count = count;
  tmp.period = period;
  for (int i = 0; i < count; i++) tmp.cents[i] = (double)i * period / (double)count;

  *s = tmp;
  return GLOW_TUNE_OK;
}

int glow_tune_make(const glow_scale *s, const glow_map *m, float pitch[128], int16_t step[128])
{
  int size, middle, reference, octave = 0;
  double R;

  if (s->count < 1) return GLOW_TUNE_PERIOD;           /* (nothing was read into it) */
  if (s->count > GLOW_TUNE_STEPS || (m && m->size > GLOW_TUNE_KEYS)) return GLOW_TUNE_BIG;
  if (!m) {
    size = 0;
    middle = 60;
    reference = 60;
    R = 60.0;
  } else {
    size = m->size;
    middle = m->middle;
    reference = m->reference;
    R = 69.0 + 12.0 * log2(m->hz / 440.0);
    octave = (m->octave != 0) ? m->octave : s->count;
    if (size > 0) {
      int any = 0;
      for (int i = 0; i < size; i++)
        if (m->key[i] != GLOW_TUNE_X) { any = 1; break; }
      if (!any) return GLOW_TUNE_REFERENCE;
      int q, idx;
      floor_div(reference - middle, size, &q, &idx);
      if (m->key[idx] == GLOW_TUNE_X) return GLOW_TUNE_REFERENCE;
    }
  }

  int ref_d = 0;
  if (!note_degree(size, middle, octave, m, reference, &ref_d))
    return GLOW_TUNE_REFERENCE;
  double ref_cents = degree_cents(s, ref_d);

  float lp[128];
  int16_t ls[128];
  for (int n = 0; n < 128; n++) {
    int d;
    if (note_degree(size, middle, octave, m, n, &d)) {
      double p = R + (degree_cents(s, d) - ref_cents) / 100.0;
      int q, r;
      floor_div(d, s->count, &q, &r);
      lp[n] = (float)p;
      ls[n] = (int16_t)r;
    } else {
      int lo = n - 1, hi = n + 1, dl, dh;
      while (!note_degree(size, middle, octave, m, lo, &dl)) lo--;
      while (!note_degree(size, middle, octave, m, hi, &dh)) hi++;
      double pl = R + (degree_cents(s, dl) - ref_cents) / 100.0;
      double ph = R + (degree_cents(s, dh) - ref_cents) / 100.0;
      double t = (double)(n - lo) / (double)(hi - lo);
      lp[n] = (float)(pl + (ph - pl) * t);
      ls[n] = GLOW_TUNE_X;
    }
  }

  memcpy(pitch, lp, sizeof lp);
  memcpy(step, ls, sizeof ls);
  return GLOW_TUNE_OK;
}
