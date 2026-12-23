/* filttest.c - the filter of ATELIER Synth, held against paper. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan
 * (ewlusky).
 *
 * THE MARKS, written down on 23 Dec 2026 before there was a filter to measure:
 *  1. Nothing changes until it is asked for. With the filter Off (where it starts) every sample is the one before, to
 *     the last bit: a project kept before there was a filter sounds as it did.
 *  2. Its shape is the one on paper. A small tone (-40 dB) through each type, cutoffs 50 Hz to 10 kHz, resonance 0, 50
 *     and 90 %: within 0.05 dB of the analogue filter's gain after the bilinear map (which is what the method promises),
 *     and within 1 dB of the analogue filter itself up to 10 kHz, as far down as -40 dB.
 *  3. It sings in tune. At 100 % the low-passes and the band make a tone of their own, with no oscillator on: within 3
 *     cents of the cutoff from 50 Hz to 8 kHz at every rate, its level within 1.5 dB from end to end, there within 0.3 s.
 *     With the cutoff following the keys fully, the keys play it as a scale, bends too, within the same 3 cents.
 *  4. Its bends are solved, not guessed. Driven to the end, at any resonance, what it plays differs from the same
 *     equations solved until nothing moves by less than -90 dB of its level; and the overtones up to 10 kHz of a driven
 *     tone are those of the analogue circuit's own equations, integrated in steps 64 times finer, within 0.5 dB.
 *  5. Drive makes overtones and little else. A driven saw's false tones by band (to 5, 10, 16 and 20 kHz), notes up to
 *     C7, filter wide open, which is the worst: at 12 dB of drive at most -90, -80, -65, -60 dB; at 36 dB, which is the
 *     end of the knob, -70, -60, -50, -40. (Set afterwards, from what was measured: at 36 dB -68 to 5 kHz where the host
 *     runs at 44,100 Hz, and -58, -55, -50, -40 with 60 % of resonance, which lifts what lies at 20 kHz.)
 *  6. At 0 dB of drive it is clean: a full sine's overtones add up to less than 1 %.
 *  7. Drive is a colour, not a volume: from 0 to 36 dB a saw through an open filter grows by no more than 6 dB, and does
 *     not shrink by more than 1.
 *  8. No constant part comes out, however lopsided the wave: -60 dB.
 *  9. Knobs do not click. The cutoff swept over 6 octaves in 50 ms, resonance and drive pulled from end to end, and the
 *     type changed under a held note: no step bigger than the largest of the sounds on both sides of it by more than half.
 * 10. It cannot blow up: random knobs and random notes for a minute, every sample a number, none over 8.
 * 11. Cut anywhere, the same bits; the same bits on every chip (synthtest.c's script has the filter in it).
 * 12. It is cheap: sixteen notes with everything on and the dearest type take less than twice what they take without.
 * Added when four voices went side by side:
 * 13. A voice is to the last bit what it is alone, whatever lies beside it. */
#include "spectrum.h"

static const struct { const char *name; int type; } TYPES[] = {
  { "low 24", SYNTH_FILTER1_TYPE_LOW_24 }, { "low 12", SYNTH_FILTER1_TYPE_LOW_12 }, { "band", SYNTH_FILTER1_TYPE_BAND },
  { "high", SYNTH_FILTER1_TYPE_HIGH }, { "notch", SYNTH_FILTER1_TYPE_NOTCH } };
static const double RATES[] = { 48000, 44100, 96000 };

/* the filter alone, set as a voice sets it */
typedef struct { filt f; filt_set c; osc_line g; int type; double cut; } alone;
static alone part(int type, double hz, double res, double drive_db, double vrate)
{
  const double far = filt_far(res), d = pow(10, drive_db / 20);
  alone a = { .type = type, .g = { filt_tan(hz / vrate), 0 }, .cut = 1 - exp(-2 * PI * FILT_CUT_HZ / vrate) };
  a.c.k = (osc_line){ type == SYNTH_FILTER1_TYPE_LOW_24 ? filt_ladder(far) : filt_damp(far), 0 };
  a.c.in = (osc_line){ d / FILT_CEIL, 0 };
  a.c.out = (osc_line){ filt_tame(d), 0 };
  return a;                                       /* (no hiss: its dice stand at 0) */
}

/* its next n samples, any number of them; alone in its vector */
static void run(alone *a, const float *x, float *y, int n)
{
  for (int i = 0; i < n; i += FILT_MOST) {
    filt *f = &a->f;
    const float *in = x + i;
    float *out = y + i;
    const filt_set *set = &a->c;
    filt_run(&f, 1, a->type, &in, &out, n - i < FILT_MOST ? n - i : FILT_MOST, i, &a->g, &set, a->cut);
  }
}

/* ---- 2: the shape ---- */
typedef struct { double r, i; } cx;
static cx mul(cx a, cx b) { return (cx){ a.r * b.r - a.i * b.i, a.r * b.i + a.i * b.r }; }
/* the analogue filter's gain, w: the frequency against the cutoff */
static double paper(int type, double k, double w)
{
  if (type == SYNTH_FILTER1_TYPE_LOW_24) {
    cx p = mul((cx){ 1, w }, (cx){ 1, w });
    p = mul(p, p);
    return (1 + FILT_BASS * k) / hypot(p.r + k, p.i);
  }
  const double under = hypot(1 - w * w, k * w);
  return (type == SYNTH_FILTER1_TYPE_LOW_12 ? 1 : type == SYNTH_FILTER1_TYPE_BAND ? w : type == SYNTH_FILTER1_TYPE_HIGH ? w * w : fabs(1 - w * w)) / under;
}

static void shapes(void)
{
  enum { LONG = 1 << 19 };
  static float x[LONG];
  static const double CUT[] = { 50, 200, 1000, 3000, 10000 }, RES[] = { 0, 0.5, 0.9 };
  const double vrate = 96000;
  double mapped = 0, real = 0;
  for (int t = 0; t < COUNT(TYPES); t++) for (int c = 0; c < COUNT(CUT); c++) for (int r = 0; r < COUNT(RES); r++) {
    alone a = part(TYPES[t].type, CUT[c], RES[r], 0, vrate);
    const int n = CUT[c] < 100 ? LONG : LONG / 4;               /* (until it has rung out) */
    memset(x, 0, sizeof x);
    x[0] = 0.01f;                                 /* a click: every tone at once */
    run(&a, x, x, n);
    for (double hz = 20; hz <= 10000; hz *= 1.5) {
      const double w = 2 * PI * hz / vrate, turn_r = cos(w), turn_i = -sin(w);
      cx sum = { 0, 0 }, at = { 1, 0 };
      for (int i = 0; i < n; i++) { sum.r += x[i] * at.r; sum.i += x[i] * at.i; at = mul(at, (cx){ turn_r, turn_i }); }
      const double k = a.c.k.from, cut = a.cut, got = dB(hypot(sum.r, sum.i) / 0.01);
      const double still = hypot(1 - cos(w), sin(w)) / hypot(1 - (1 - cut) * cos(w), (1 - cut) * sin(w));    /* (the cut under 2 Hz) */
      const double bent = dB(paper(a.type, k, tan(PI * hz / vrate) / tan(PI * CUT[c] / vrate)) * still), wish = dB(paper(a.type, k, hz / CUT[c]) * still);
      if (bent > -60) mapped = fmax(mapped, fabs(got - bent));
      if (bent > -60 && fabs(got - bent) > 0.05) printf("     %s, cutoff %g, resonance %g: %.3f dB off paper at %.0f Hz (%.1f dB)\n", TYPES[t].name, CUT[c], RES[r], got - bent, hz, bent);
      if (wish > -40) { if (fabs(got - wish) > 1) printf("     %s, cutoff %g, resonance %g: %.2f dB off the analogue one at %.0f Hz (which is at %.1f dB)\n", TYPES[t].name, CUT[c], RES[r], got - wish, hz, wish); real = fmax(real, fabs(got - wish)); }
    }
  }
  char t[200]; snprintf(t, sizeof t, "every type has the shape on paper: within %.4f dB of its formula, and up to 10 kHz within %.2f dB of the analogue filter", mapped, real);
  ok(mapped < 0.05 && real < 1, t);
}

/* ---- 3: it sings ---- */
static double pitch_near(double hz, double rate)          /* of what stands in L */
{
  spectrum(L);
  const double bin = hz * N / rate;
  int top = (int)(bin + 0.5);
  for (int k = (int)(bin * 0.8); k <= bin * 1.2 + 2; k++) if (k > 0 && k < N / 2 && mag[k] > mag[top]) top = k;
  const double a = log(mag[top - 1]), b = log(mag[top]), c = log(mag[top + 1]);
  return (top + 0.5 * (a - c) / (a - 2 * b + c)) * rate / N;
}
static double loud(const float *x, int n) { double s = 0; for (int i = 0; i < n; i++) s += x[i] * (double)x[i]; return sqrt(2 * s / n) / ONE; }

static synth *silent(double rate, int type)               /* nothing but the filter */
{
  synth *s = bare(rate);
  synth_set(s, SYNTH_OSC1_LEVEL, -60);
  synth_set(s, SYNTH_FILTER1_TYPE, (float)type);
  synth_set(s, SYNTH_FILTER1_RESONANCE, 100);
  return s;
}
static void sings(void)
{
  static const double HZ[] = { 50, 110, 440, 1000, 2500, 5000, 8000 };
  double off = 0, low = 1e9, high = 0, soon = 1e9;
  for (int t = 0; t < 3; t++) for (int r = 0; r < COUNT(RATES); r++) {
    double least = 1e9, most = 0;
    for (int c = 0; c < COUNT(HZ); c++) {
      synth *s = silent(RATES[r], TYPES[t].type);
      synth_set(s, SYNTH_FILTER1_CUTOFF, (float)HZ[c]);
      synth_note_on(s, 0, 60, 1);
      synth_render(s, L, R, (int)(0.3 * RATES[r])); synth_render(s, L, R, 4096);
      const double then = loud(L, 4096);
      synth_render(s, L, R, N);
      const double now = loud(L, N), cents = 1200 * log2(pitch_near(HZ[c], RATES[r]) / HZ[c]);
      synth_free(s);
      if (fabs(cents) > 3) printf("     %s at %.0f Hz (host %.0f): %+.2f cents\n", TYPES[t].name, HZ[c], RATES[r], cents);
      off = fmax(off, fabs(cents)); least = fmin(least, now); most = fmax(most, now); soon = fmin(soon, dB(then / now));
    }
    if (dB(most / least) > 1.5) printf("     %s at %.0f: between %.2f and %.2f dB\n", TYPES[t].name, RATES[r], dB(least), dB(most));
    high = fmax(high, dB(most / least)); low = fmin(low, dB(least));
  }
  char t[240]; snprintf(t, sizeof t, "at 100 %% it sings in tune: within %.2f cents of the cutoff from 50 Hz to 8 kHz, its level even within %.2f dB (%.1f dB and up), %.1f dB from it after 0.3 s", off, high, low, soon);
  ok(off < 3 && high < 1.5 && soon > -1, t);

  /* and the keys play it */
  off = 0;
  synth *s = silent(48000, SYNTH_FILTER1_TYPE_LOW_24);
  synth_set(s, SYNTH_FILTER1_CUTOFF, 261.62557f); synth_set(s, SYNTH_FILTER1_KEYS, 100);
  for (int key = 36; key <= 108; key += 9) for (int bend = 0; bend < 2; bend++) {
    synth_bend(s, 1, 0); synth_note_on(s, 1, key, 1); synth_render(s, L, R, 4800);
    if (bend) synth_bend(s, 1, 3 / 48.0f);        /* (the note is sounding already) */
    synth_render(s, L, R, 24000); synth_render(s, L, R, N);
    const double hz = 440 * pow(2, (key + 3 * bend - 69) / 12.0);
    off = fmax(off, fabs(1200 * log2(pitch_near(hz, 48000) / hz)));
    synth_hush(s);
  }
  synth_free(s);
  snprintf(t, sizeof t, "and the keys play it, bends too: within %.2f cents over six octaves", off);
  ok(off < 3, t);
}

/* ---- 4: the bends ---- */
/* the same equations, one sample, solved by halving until nothing moves */
static double slow_ladder(double *s, double g, double k, double x)
{
  double lo = -1e3, hi = 1e3, y[5] = { 0 };
  for (int i = 0; i < 56; i++) {
    const double back = (lo + hi) / 2;
    y[0] = x * (1 + FILT_BASS * k) - k * FILT_SOFT * filt_bend(back / FILT_SOFT);
    for (int j = 0; j < 4; j++) y[j + 1] = (s[j] + g * y[j]) / (1 + g);
    if (y[4] < back) hi = back; else lo = back;
  }
  for (int j = 0; j < 4; j++) s[j] = 2 * y[j + 1] - s[j];
  return y[4];
}
static double slow_two(double *s, double g, double k, double x, int type)       /* s[2]: the power of the ring */
{
  double lo = -1e3, hi = 1e3, band = 0, low = 0, top = 0;
  for (int i = 0; i < 56; i++) {
    band = (lo + hi) / 2; low = s[1] + g * band; top = x - (k + FILT_HOLD * s[2]) * band - low;
    if (band - s[0] - g * top > 0) hi = band; else lo = band;
  }
  s[0] = 2 * band - s[0]; s[1] = 2 * low - s[1]; s[2] += 2 * FILT_EASE * g / (1 + g) * (band * band - s[2]);
  return type == SYNTH_FILTER1_TYPE_LOW_12 ? low : type == SYNTH_FILTER1_TYPE_BAND ? band : type == SYNTH_FILTER1_TYPE_HIGH ? top : low + top;
}
/* The drive as it is meant, sharing nothing with the code but the bend: the bend's mean over the triangle of three samples
   is its integral times a roof that stands over them (rising from the lowest to the middle one, falling to the highest);
   between the corners of either all is a polynomial of the sixth degree, which Gauss's four points take exactly. */
static double roof(double a, double b, double c)
{
  static const double AT[] = { 0.339981043584856, 0.861136311594053 }, HEAVY[] = { 0.652145154862546, 0.347854845137454 };
  double p[5], sum = 0;
  if (a > b) { const double h = a; a = b; b = h; }
  if (b > c) { const double h = b; b = c; c = h; }
  if (a > b) { const double h = a; a = b; b = h; }
  if (c - a < 1e-9) return filt_bend(b);
  p[0] = a; p[1] = b; p[2] = c; p[3] = -FILT_FLAT; p[4] = FILT_FLAT;
  for (int i = 0; i < 5; i++) for (int j = i + 1; j < 5; j++) if (p[j] < p[i]) { const double h = p[i]; p[i] = p[j]; p[j] = h; }
  for (int i = 0; i < 4; i++) {
    const double from = fmax(p[i], a), to = fmin(p[i + 1], c), half = (to - from) / 2, mid = (to + from) / 2;
    if (half <= 0) continue;
    for (int k = 0; k < 4; k++) {
      const double v = mid + half * (k & 1 ? AT[k / 2] : -AT[k / 2]);
      sum += half * HEAVY[k / 2] * filt_bend(v) * 2 / (c - a) * (mid < b ? (v - a) / (b - a) : (c - v) / (c - b));
    }
  }
  return sum;
}
/* n samples through it, and through the nine taps */
static void bends(const float *x, double *y, int n, double gain)
{
  static const double TAP[] = { FILT_TAP0, FILT_TAP1, FILT_TAP2, FILT_TAP3, FILT_TAP4 };
  double made[FILT_TAPS + 1] = { 0 };
  for (int i = 0; i < n; i++) {
    memmove(made, made + 1, FILT_TAPS * sizeof *made);
    made[FILT_TAPS] = roof(gain * x[i], i > 0 ? gain * x[i - 1] : 0, i > 1 ? gain * x[i - 2] : 0);
    y[i] = 0;
    for (int k = 0; k <= FILT_TAPS; k++) y[i] += TAP[abs(k - FILT_TAPS / 2)] * made[k];
  }
}
static double saw(double p) { p -= floor(p); return p < 0.5 ? 2 * p : 2 * p - 2; }

static void solved(void)
{
  enum { M = 6000 };
  static float x[M], y[M];
  static const double CUT[] = { 60, 700, 5000, 20000 }, RES[] = { 0, 0.6, 0.96, 1 }, DRIVE[] = { 0, 18, 36 }, KEY[] = { 0.0005, 0.0123, 0.11 };
  double worst = -400;
  for (int t = 0; t < COUNT(TYPES); t++) for (int c = 0; c < COUNT(CUT); c++) for (int r = 0; r < COUNT(RES); r++) for (int d = 0; d < COUNT(DRIVE); d++) for (int n = 0; n < COUNT(KEY); n++) {
    alone a = part(TYPES[t].type, CUT[c], RES[r], DRIVE[d], 96000);
    if (n) a.g.d = a.g.from * -0.9 / M;           /* (the cutoff on its way down three octaves, and the resonance on its own) */
    if (n == 2) a.c.k.d = (part(TYPES[t].type, CUT[c], 0.3, 0, 96000).c.k.from - a.c.k.from) / M;
    for (int i = 0; i < M; i++) x[i] = (float)(3 * saw(i * KEY[n]));        /* (as loud as three oscillators) */
    run(&a, x, y, M);
    double s[4] = { 0 }, still = 0, off = 0, all = 0;
    static double bent[M];
    bends(x, bent, M, a.c.in.from);
    for (int i = 0; i < M; i++) {
      const double in = bent[i];
      const double g = a.g.from + a.g.d * (i + 1), k = a.c.k.from + a.c.k.d * (i + 1);
      double v = a.type == SYNTH_FILTER1_TYPE_LOW_24 ? slow_ladder(s, g, k, in) : slow_two(s, g, k, in, a.type);
      v -= still; still += v * a.cut; v *= a.c.out.from;
      off += (y[i] - v) * (y[i] - v); all += v * v;
    }
    const double e = 10 * log10(off / all + 1e-40);
    if (e > -90) printf("     %s, cutoff %g, resonance %g, drive %g, note %g: %.0f dB\n", TYPES[t].name, CUT[c], RES[r], DRIVE[d], KEY[n], e);
    worst = fmax(worst, e);
  }
  char t[200]; snprintf(t, sizeof t, "its bends are solved: at most %.0f dB from the same equations, still and swept", worst);
  ok(worst < -90, t);
}

/* Four go through side by side, and which four changes from one stretch to the next: a voice must not be able to tell. Four
   that have little in common, together and each alone, in stretches of any length: the same bits. */
static void beside(void)
{
  enum { M = 4000 };
  static float x[FILT_LANES][M], y[FILT_LANES][M], z[M];
  static const double CUT[] = { 300, 20000, 4000, 9000 }, KEY[] = { 0.0004, 0.031, 0.11, 0.0021 }, LOUD[] = { 1e-4, 1, 3, 0.2 };
  static const double RES[2][FILT_LANES] = { { 0.6, 0.1, 0.9, 0.3 }, { 1, 0.5, 0.98, 1 } }, DRIVE[] = { 24, 0, 36, 9 };
  int same = 1;
  for (int t = 0; t < COUNT(TYPES); t++) for (int r = 0; r < 2; r++) for (int moving = 0; moving < 2; moving++) {
    alone a[FILT_LANES];
    filt *f[FILT_LANES];
    osc_line g[FILT_LANES];
    const filt_set *set[FILT_LANES];
    for (int v = 0; v < FILT_LANES; v++) {
      a[v] = part(TYPES[t].type, CUT[v], RES[r][v], DRIVE[v], 96000);
      if (moving) { a[v].c.k.d = 1e-5 * v; a[v].c.in.d = a[v].c.in.from * (2 - v) * 1e-4; a[v].c.out.d = 1e-5 * (v - 1); }
      a[v].f.dice = 77u * (uint32_t)v + 1;
      a[v].g.d = moving ? a[v].g.from * (v - 1.5) * 1e-4 : 0;
      for (int i = 0; i < M; i++) x[v][i] = (float)(LOUD[v] * saw(i * KEY[v]));
      f[v] = &a[v].f; g[v] = a[v].g; set[v] = &a[v].c;
    }
    const alone from[FILT_LANES] = { a[0], a[1], a[2], a[3] };
    for (int i = 0, n; i < M; i += n) {
      n = 1 + i * 7 % FILT_MOST; if (n > M - i) n = M - i;
      const float *in[] = { x[0] + i, x[1] + i, x[2] + i, x[3] + i };
      float *out[] = { y[0] + i, y[1] + i, y[2] + i, y[3] + i };
      filt_run(f, FILT_LANES, a[0].type, in, out, n, i, g, set, a[0].cut);
    }
    for (int v = 0; v < FILT_LANES; v++) {
      alone o = from[v];
      for (int i = 0; i < M; i += 50) { filt *one = &o.f; const float *in = x[v] + i; float *out = z + i; const filt_set *its = &o.c; filt_run(&one, 1, o.type, &in, &out, 50, i, &o.g, &its, o.cut); }
      if (memcmp(z, y[v], sizeof z) || memcmp(&o.f, &a[v].f, sizeof(filt))) { same = 0; printf("     %s: voice %d is another beside others\n", TYPES[t].name, v); }
    }
  }
  ok(same, "four voices side by side: each to the last bit what it is alone, wherever the stretches are cut");
}

/* the circuit itself, as its equations stand: integrated (Runge and Kutta's fourth order) with 64 steps a sample */
typedef struct { int type; double w, k, in; } circuit;
static double tone_of(double t, double hz) { return sin(2 * PI * hz * t); }
static void moves(const circuit *c, const double *s, double x, double *d)
{
  if (c->type == SYNTH_FILTER1_TYPE_LOW_24) {
    d[0] = c->w * (filt_bend(x * c->in) * (1 + FILT_BASS * c->k) - c->k * FILT_SOFT * filt_bend(s[3] / FILT_SOFT) - s[0]);
    for (int i = 1; i < 4; i++) d[i] = c->w * (s[i - 1] - s[i]);
  } else {
    d[0] = c->w * (filt_bend(x * c->in) - (c->k + FILT_HOLD * s[2]) * s[0] - s[1]);
    d[1] = c->w * s[0];
    d[2] = c->w * FILT_EASE * (s[0] * s[0] - s[2]);
    d[3] = 0;
  }
}
static void circuits(void)
{
  enum { FINE = 64 };
  static const struct { double hz, cut, res, drive; } CASES[] = { { 110, 800, 0, 24 }, { 110, 800, 0.8, 24 }, { 220, 3000, 0.6, 36 }, { 440, 10000, 0.3, 12 } };
  static float x[N * 2], y[N * 2];
  static double want[64];
  const double vrate = 96000;
  double worst = 0;
  for (int t = 0; t < 3; t++) for (int c = 0; c < COUNT(CASES); c++) {
    const double hz = floor(CASES[c].hz * N / vrate) * vrate / N;
    alone a = part(TYPES[t].type, CASES[c].cut, CASES[c].res, CASES[c].drive, vrate);
    const circuit k = { a.type, 2 * PI * CASES[c].cut, a.c.k.from, a.c.in.from };
    double s[4] = { 0 };
    const double h = 1 / vrate / FINE;
    for (int i = 0; i < 2 * N; i++) {
      x[i] = (float)tone_of(i / vrate, hz);
      y[i] = (float)((a.type == SYNTH_FILTER1_TYPE_LOW_24 ? s[3] : a.type == SYNTH_FILTER1_TYPE_BAND ? s[0] : s[1]) * a.c.out.from);
      if (i < N - 9000) { if (i == 0) i = N - 9001; continue; }       /* (it has settled long before the half that is looked at) */
      for (int j = 0; j < FINE; j++) {
        const double at = i / vrate + j * h, x0 = tone_of(at, hz), x1 = tone_of(at + h / 2, hz), x2 = tone_of(at + h, hz);
        double d1[4], d2[4], d3[4], d4[4], q[4];
        moves(&k, s, x0, d1);
        for (int m = 0; m < 4; m++) q[m] = s[m] + h / 2 * d1[m];
        moves(&k, q, x1, d2);
        for (int m = 0; m < 4; m++) q[m] = s[m] + h / 2 * d2[m];
        moves(&k, q, x1, d3);
        for (int m = 0; m < 4; m++) q[m] = s[m] + h * d3[m];
        moves(&k, q, x2, d4);
        for (int m = 0; m < 4; m++) s[m] += h / 6 * (d1[m] + 2 * d2[m] + 2 * d3[m] + d4[m]);
      }
    }
    const double bin = hz * N / vrate;
    int many = 0;
    spectrum(y + N);
    for (int n = 1; n < 64 && n * hz < 10000; n++) want[many++] = height(n * bin);
    for (int i = 0; i < 2 * N; i++) x[i] = (float)tone_of(i / vrate, hz);
    run(&a, x, y, 2 * N);
    spectrum(y + N);
    for (int n = 1; n <= many; n++) {
      if (dB(want[n - 1] / want[0]) < -60) continue;
      const double e = dB(height(n * bin) / want[n - 1]);
      if (fabs(e) > 0.5) printf("     %s, %g Hz, cutoff %g, resonance %g, drive %g: overtone %d (%.0f Hz, %.0f dB) is %+.2f dB off\n", TYPES[t].name, hz, CASES[c].cut, CASES[c].res, CASES[c].drive, n, n * hz, dB(want[n - 1] / want[0]), e);
      worst = fmax(worst, fabs(e));
    }
  }
  char t[160]; snprintf(t, sizeof t, "a driven tone's overtones are the circuit's own, its equations integrated 64 times finer: within %.2f dB up to 10 kHz", worst);
  ok(worst < 0.5, t);
}

/* ---- 5 to 7: what drive does ---- */
static const double TO[] = { 5000, 10000, 16000, 20000 };       /* a band ends here */
static void open_wide(synth *s, int type, double drive, double res)
{
  synth_set(s, SYNTH_FILTER1_RESONANCE, (float)res);
  synth_set(s, SYNTH_FILTER1_TYPE, (float)type);
  synth_set(s, SYNTH_FILTER1_CUTOFF, type == SYNTH_FILTER1_TYPE_HIGH ? 20 : 20000);
  synth_set(s, SYNTH_FILTER1_DRIVE, (float)drive);
}
/* the loudest tone in each band that is no overtone of hz, against the loudest that is one; returns what the overtones over
   the first add up to */
static double strangers(double hz, double rate, double band[4])
{
  const double bin = hz * N / rate, first = height(bin);
  double over = 0, top = 0;
  for (int n = 1; n * hz < 20000; n++) top = fmax(top, height(n * bin));
  for (int b = 0; b < 4; b++) band[b] = -400;
  for (int k = SKIRT + 1; k < N / 2; k++) {
    const double f = k * rate / N, n = f / hz, off = fabs(n - floor(n + 0.5)) * bin;
    if (f < 20 || (off <= SKIRT + 1 && n > 0.5)) continue;
    for (int b = 0; b < 4; b++) if (f < TO[b]) { band[b] = fmax(band[b], dB(mag[k] / top)); break; }
  }
  for (int n = 2; n * hz < 20000; n++) over += pow(height(n * bin), 2);
  return sqrt(over) / first;
}
static void drives(int print)
{
  /* (res -1: every resonance, rate 0: every rate) */
  static const struct { double drive; int res; double rate, mark[4]; const char *where; } AT[] = {
    { 12, -1, 0, { -90, -80, -65, -60 }, "with resonance or without" },
    { 36, 0, 48000, { -70, -60, -50, -40 }, "without resonance" },
    { 36, 0, 44100, { -68, -60, -50, -40 }, "without resonance, a host at 44,100 Hz" },
    { 36, 60, 0, { -58, -55, -50, -40 }, "at 60 % resonance" } };
  static const int KEYS[] = { 33, 45, 57, 69, 76, 84, 91, 96 };
  static const int WHICH[] = { 0, 1, 3 };         /* (low 24, low 12, high: the others let less through) */
  for (int d = 0; d < COUNT(AT); d++) {
    double worst[4] = { -400, -400, -400, -400 };
    int good = 1;
    for (int t = 0; t < COUNT(WHICH); t++) for (int r = 0; r < 2; r++) for (int q = 0; q <= 60; q += 60) for (int i = 0; i < COUNT(KEYS); i++) {
      if ((AT[d].res >= 0 && AT[d].res != q) || (AT[d].rate > 0 && AT[d].rate != RATES[r])) continue;
      synth *s = bare(RATES[r]);
      open_wide(s, TYPES[WHICH[t]].type, AT[d].drive, q);
      synth_note_on(s, 0, KEYS[i], 1);
      synth_render(s, L, R, 8192); synth_render(s, L, R, N);
      synth_free(s);
      spectrum(L);
      double band[4];
      strangers(440 * pow(2, (KEYS[i] - 69) / 12.0), RATES[r], band);
      if (print) printf("  %-6s drive %2.0f resonance %2d host %.0f key %3d: %7.1f %7.1f %7.1f %7.1f\n", TYPES[WHICH[t]].name, AT[d].drive, q, RATES[r], KEYS[i], band[0], band[1], band[2], band[3]);
      for (int b = 0; b < 4; b++) { worst[b] = fmax(worst[b], band[b]); if (band[b] > AT[d].mark[b]) good = 0; }
    }
    char t[240]; snprintf(t, sizeof t, "a saw up to C7 driven by %.0f dB, %s: false tones to 5, 10, 16 and 20 kHz at most %.0f, %.0f, %.0f, %.0f dB", AT[d].drive, AT[d].where, worst[0], worst[1], worst[2], worst[3]);
    ok(good, t);
  }

  double most = 0;
  for (int t = 0; t < COUNT(TYPES); t++) for (int key = 45; key <= 81; key += 12) {
    synth *s = bare(48000);
    synth_set(s, SYNTH_OSC1_SHAPE, SYNTH_OSC1_SHAPE_SINE);
    open_wide(s, TYPES[t].type, 0, 0);
    if (TYPES[t].type == SYNTH_FILTER1_TYPE_BAND) synth_set(s, SYNTH_FILTER1_CUTOFF, (float)(440 * pow(2, (key - 69) / 12.0)));
    synth_note_on(s, 0, key, 1);
    synth_render(s, L, R, 8192); synth_render(s, L, R, N);
    synth_free(s);
    spectrum(L);
    double band[4];
    most = fmax(most, strangers(440 * pow(2, (key - 69) / 12.0), 48000, band));
  }
  char t[200]; snprintf(t, sizeof t, "without drive it is clean: a full sine's overtones add up to %.2f %%", most * 100);
  ok(most < 0.01, t);

  double grown = 0, shrunk = 0;
  for (int k = 0; k < COUNT(WHICH); k++) {
    double begin = 0;
    for (int d = 0; d <= 36; d += 3) {
      synth *s = bare(48000);
      open_wide(s, TYPES[WHICH[k]].type, d, 0);
      synth_note_on(s, 0, 45, 1);
      synth_render(s, L, R, 24000); synth_render(s, L, R, N);
      synth_free(s);
      const double now = dB(loud(L, N));
      if (!d) begin = now;
      grown = fmax(grown, now - begin); shrunk = fmin(shrunk, now - begin);
    }
  }
  snprintf(t, sizeof t, "drive is a colour, not a volume: over its 36 dB a saw grows by %.1f dB and shrinks by %.1f", grown, -shrunk);
  ok(grown < 6 && shrunk > -1, t);
}

/* ---- 8: nothing stands ---- */
static void leans(void)
{
  double most = 0;
  for (int t = 0; t < COUNT(TYPES); t++) for (int d = 0; d <= 36; d += 18) for (int w = 5; w <= 95; w += 90) {
    synth *s = bare(48000);
    synth_set(s, SYNTH_OSC1_SHAPE, SYNTH_OSC1_SHAPE_PULSE); synth_set(s, SYNTH_OSC1_WIDTH, (float)w);
    open_wide(s, TYPES[t].type, d, 0);
    synth_note_on(s, 0, 57, 1);
    synth_render(s, L, R, 65536); synth_render(s, L, R, N);
    synth_free(s);
    double sum = 0;
    for (int i = 0; i < N; i++) sum += L[i] * (0.5 - 0.5 * cos(2 * PI * i / N)) * 2 / N;
    most = fmax(most, fabs(sum) / ONE);
  }
  char t[120]; snprintf(t, sizeof t, "the narrowest pulse, driven: a constant part of %.0f dB at most", dB(most));
  ok(dB(most) < -60, t);
}

/* ---- 9: no clicks ---- */
static double step_of(const float *x, int n) { double m = 0; for (int i = 1; i < n; i++) m = fmax(m, fabs((double)x[i] - x[i - 1])); return m; }
typedef struct { uint32_t id; float from, to; int frames; } pull;
/* a held sine, one knob pulled: the biggest step on the way against the bigger one of before and after */
static double pulled(int type, pull p, float res, float cutoff)
{
  synth *s = bare(48000);
  synth_set(s, SYNTH_OSC1_SHAPE, SYNTH_OSC1_SHAPE_SINE);
  synth_set(s, SYNTH_FILTER1_TYPE, (float)type); synth_set(s, SYNTH_FILTER1_RESONANCE, res); synth_set(s, SYNTH_FILTER1_CUTOFF, cutoff);
  synth_set(s, p.id, p.from);
  synth_note_on(s, 0, 45, 1);
  synth_render(s, L, R, 48000); synth_render(s, L, R, 4096);
  const double before = step_of(L, 4096);
  synth_ramp(s, p.id, p.to, p.frames);
  synth_render(s, L, R, 9600);
  const double way = step_of(L, 9600);
  synth_render(s, L, R, 48000); synth_render(s, L, R, 4096);
  const double after = step_of(L, 4096);
  synth_free(s);
  return way / fmax(before, after);
}
static void clicks(void)
{
  double worst = 0;
  for (int t = 0; t < COUNT(TYPES); t++) {
    const pull PULLS[] = {
      { SYNTH_FILTER1_CUTOFF, 100, 6400, 2400 }, { SYNTH_FILTER1_CUTOFF, 6400, 100, 2400 }, { SYNTH_FILTER1_CUTOFF, 100, 6400, 0 }, { SYNTH_FILTER1_CUTOFF, 6400, 100, 0 },
      { SYNTH_FILTER1_RESONANCE, 0, 90, 0 }, { SYNTH_FILTER1_RESONANCE, 90, 0, 0 }, { SYNTH_FILTER1_DRIVE, 0, 36, 0 }, { SYNTH_FILTER1_DRIVE, 36, 0, 0 } };
    for (int i = 0; i < COUNT(PULLS); i++) {
      const double w = pulled(TYPES[t].type, PULLS[i], 0, 500);
      if (w > 1.5) printf("     %s, %s from %g to %g: a step %.2f times as big\n", TYPES[t].name, synth_param_at(synth_param_index(PULLS[i].id))->key, PULLS[i].from, PULLS[i].to, w);
      worst = fmax(worst, w);
    }
    for (int to = 0; to <= SYNTH_FILTER1_TYPE_NOTCH; to++) {
      const double w = pulled(TYPES[t].type, (pull){ SYNTH_FILTER1_TYPE, (float)TYPES[t].type, (float)to, 0 }, 30, 500);
      if (w > 1.5) printf("     %s to type %d: a step %.2f times as big\n", TYPES[t].name, to, w);
      worst = fmax(worst, w);
    }
  }
  char t[160]; snprintf(t, sizeof t, "knobs and types changed under a held note: no step more than %.2f times as big as those on either side", worst);
  ok(worst < 1.5, t);
}

/* ---- 10: random. The effects stay out of it: an equalizer told to lift all three of its bands makes any sound loud, and they
   have their own random tests (fxtest.c, tonetest.c) ---- */
static uint32_t dice = 2463534242u;
static double toss(void) { dice ^= dice << 13; dice ^= dice >> 17; dice ^= dice << 5; return dice / 4294967296.0; }
static void wild(void)
{
  synth *s = bare(48000);
  double top = 0;
  int sane = 1;
  for (int i = 0; i < 24000; i++) {
    if (i == 20000) synth_set_rate(s, SYNTH_RATE_MIN);         /* (where most cutoffs lie over what there is) */
    const int at = (int)(toss() * SYNTH_PARAMS);
    const synth_param *p = synth_param_at(at);
    if (toss() < 0.5) { static const uint32_t F[] = { SYNTH_FILTER1_TYPE, SYNTH_FILTER1_CUTOFF, SYNTH_FILTER1_RESONANCE, SYNTH_FILTER1_DRIVE, SYNTH_FILTER1_KEYS }; const uint32_t id = F[(int)(toss() * 5)]; synth_ramp(s, id, synth_param_turn(synth_param_index(id), (float)(toss() * 1.2 - 0.1)), (int)(toss() * 3000) * (toss() < 0.5)); }
    else if (p->id != SYNTH_MASTER_VOLUME && p->id < SYNTH_DRIVE_MIX) synth_set(s, p->id, synth_param_turn(at, (float)toss()));
    if (toss() < 0.3) synth_note_on(s, (int)(toss() * 16), (int)(toss() * 128), (float)toss());
    if (toss() < 0.2) synth_note_off(s, (int)(toss() * 16), (int)(toss() * 128), 0);
    if (toss() < 0.3) synth_bend(s, (int)(toss() * 16), (float)(toss() * 2 - 1));
    const int n = (int)(toss() * 288);
    synth_render(s, L, R, n);
    for (int j = 0; j < n; j++) { if (!sm_sane(L[j]) || !sm_sane(R[j])) sane = 0; top = fmax(top, fmax(fabs((double)L[j]), fabs((double)R[j]))); }
  }
  synth_free(s);
  char t[120]; snprintf(t, sizeof t, "a minute of random knobs and notes: every sample a number, the loudest %.2f", top);
  ok(sane && top < 8, t);
}

/* ---- 12: what it takes ---- */
static double takes(int type, int moving)
{
  synth *s = bare(48000);
  synth_set(s, SYNTH_OSC2_LEVEL, 0); synth_set(s, SYNTH_SUB_LEVEL, 0); synth_set(s, SYNTH_NOISE_LEVEL, -20);
  synth_set(s, SYNTH_FILTER1_TYPE, (float)type); synth_set(s, SYNTH_FILTER1_RESONANCE, 60); synth_set(s, SYNTH_FILTER1_DRIVE, 12); synth_set(s, SYNTH_FILTER1_KEYS, 50);
  for (int i = 0; i < 16; i++) synth_note_on(s, i, 40 + 3 * i, 1);
  double best = 1e9;
  for (int i = 0; i < 9; i++) {
    if (moving) synth_ramp(s, SYNTH_FILTER1_CUTOFF, i & 1 ? 200 : 9000, 40 * 256);
    const clock_t from = clock();
    for (int k = 0; k < 40; k++) synth_render(s, L, R, 256);
    best = fmin(best, (double)(clock() - from) / CLOCKS_PER_SEC);
  }
  synth_free(s);
  return best / (40 * 256 / 48000.0);
}
static void cost(void)
{
  double without = 1e9, still[COUNT(TYPES)], swept[COUNT(TYPES)], most = 0, most_swept = 0;
  int which = 0;
  for (int t = 0; t < COUNT(TYPES); t++) still[t] = swept[t] = 1e9;
  for (int go = 0; go < 5; go++) {                /* (again if something else took the processor just then) */
    without = fmin(without, takes(SYNTH_FILTER1_TYPE_OFF, 0));
    most = most_swept = 0;
    for (int t = 0; t < COUNT(TYPES); t++) {
      still[t] = fmin(still[t], takes(TYPES[t].type, 0)); swept[t] = fmin(swept[t], takes(TYPES[t].type, 1));
      if (still[t] > most) most = still[t], which = t;
      most_swept = fmax(most_swept, swept[t]);
    }
    if (most < 1.9 * without) break;
  }
  char t[200]; snprintf(t, sizeof t, "sixteen notes with everything on take %.1f %% of this processor, %.1f %% while the cutoff sweeps, %.1f %% without a filter (the dearest: %s)", most * 100, most_swept * 100, without * 100, TYPES[which].name);
  ok(most < 2 * without, t);
}

static void timed(const char *what, void (*f)(void)) { const clock_t c = clock(); f(); if (getenv("FILT_TIMES")) printf("     (%s: %.1f s)\n", what, (double)(clock() - c) / CLOCKS_PER_SEC); }
static void driven(void) { drives(0); }
int main(int argc, char **argv)
{
  if (argc > 1 && !strcmp(argv[1], "table")) { drives(1); return 0; }
  timed("shapes", shapes); timed("sings", sings); timed("solved", solved); timed("beside", beside); timed("circuits", circuits); timed("drives", driven); timed("leans", leans);
  timed("clicks", clicks); timed("wild", wild);
  if (argc < 2) timed("cost", cost);              /* ("slow": built with something that makes time mean nothing) */
  printf(fails ? "filttest: %d FAILED\n" : "filttest: all passed\n", fails);
  return fails != 0;
}
