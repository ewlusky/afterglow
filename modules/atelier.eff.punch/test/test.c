/* The punch-ins' own tests: what kit/check.py cannot know. See run.py. It plays nothing.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "agm.h"
extern const agm_module agm_atelier_eff_punch;
#define M agm_atelier_eff_punch
enum { STAY, DICE, LEAN, TIGHT, CLIMB, MIX, GRIT, FLICK, TIME, AGAIN, CRUSH_, EDGE, ROWS };
static const float DEF[ROWS] = { 0, 0, .5f, 0, 0, 1, 0, .5f, 2, .55f, .6f, .35f };
static const char *PAD[16] = { "Roll", "Triplet", "Gallop", "Build", "Stop", "Reverse", "Scratch", "Half", "Shuffle", "Glitch", "Gate", "Freeze", "Thin", "Close", "Crush", "Echo" };
static int bad, done;
#define OK(c, ...) do { done++; if (!(c)) { bad++; printf("FAIL  "); printf(__VA_ARGS__); printf("\n"); } } while (0)

typedef struct { void *p; float rate, tempo; int runs, block; double beat; long at; float cut; } copy;
static void say(copy *c, int what, int id, int index, float v) { agm_event e = { what, 0, id, index, v }; M.say(c->p, &e); }
static copy make(float rate, float tempo)
{
  copy c = { 0, rate, tempo, 1, 32, 0, 0, 0 }; size_t n = M.size(rate, 0); void *raw;
  if (posix_memalign(&raw, 64, n)) exit(2);
  memset(raw, 0, n); c.p = raw; M.open(raw, rate, 0);
  for (int i = 0; i < ROWS; i++) say(&c, AGM_KNOB, 0, i, DEF[i]);
  say(&c, AGM_TEMPO, 0, 0, tempo);
  return c;
}
static void on(copy *c, int pad, float press) { say(c, AGM_NOTE_ON, 100 + pad, 36 + pad, .7f); say(c, AGM_PRESS, 100 + pad, 0, press); }
static void off(copy *c, int pad, float lift) { say(c, AGM_NOTE_OFF, 100 + pad, 0, lift); }
static void go(copy *c, const float *x, float *y, long n)  /* interleaved stereo, n frames (whole blocks), from where it is */
{
  static float il[256], ir[256], ol[256], or_[256]; float ctl[2], light[25], view[128];
  for (long f = 0; f < n; f += c->block) {
    const int b = c->block;
    for (int i = 0; i < b; i++) { il[i] = x[(c->at + i) * 2]; ir[i] = x[(c->at + i) * 2 + 1]; ol[i] = or_[i] = NAN; }
    if (c->runs) { say(c, AGM_BEAT, 0, 0, (float)c->beat); c->beat += b * (double)c->tempo / 60 / c->rate; }
    const float *in[2] = { il, ir }; float *out[2] = { ol, or_ };
    agm_io io = { sizeof io, b, in, out, ctl, 0, 0, light, view }; M.render(c->p, &io); c->cut = ctl[0];
    for (int i = 0; i < b; i++) { y[(c->at + i) * 2] = ol[i]; y[(c->at + i) * 2 + 1] = or_[i]; }
    c->at += b;
  }
}
static void end(copy *c) { free(c->p); }
static uint32_t seed = 7;
static float rnd(void) { seed = seed * 1664525u + 1013904223u; return (float)(seed >> 8) / 16777216.0f; }
static float *room(long n) { return calloc((size_t)(n + 512) * 2, sizeof(float)); }
static float *music(long n, float rate, float tempo)       /* a kick, a snare of noise and a line of notes: two bars that come round exactly */
{
  float *x = room(n); const long st = (long)(rate * 15 / tempo), two = st * 32; static const int NOTE[8] = { 0, 3, 7, 10, 12, 7, 3, 5 };
  for (long i = 0; i < n; i++) {
    const long f = i % two; const int s = (int)(f / st); const double t = (double)(f - (s / 4) * 4 * st) / rate, u = (double)(f - (s / 2) * 2 * st) / rate, w = (double)(f - (s >= 4 ? ((s - 4) / 8) * 8 + 4 : 0) * st) / rate;
    double v = .5 * sin(6.2832 * (50 * t + .75 * (1 - exp(-40 * t)))) * exp(-9 * t), q = .12 * sin(6.2832 * 220 * pow(2, NOTE[s / 2 % 8] / 12.) * u) * exp(-5 * u) * (1 - exp(-900 * u));
    uint32_t h = (uint32_t)f * 2654435761u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
    double z = s >= 4 ? .3 * ((h >> 8) / 8388608. - 1) * exp(-18 * w) : 0;
    x[i * 2] = (float)(v + q + z); x[i * 2 + 1] = (float)(v + .7 * q - z);
  }
  return x;
}
static int same(const float *a, const float *b, long from, long to) { return !memcmp(a + from * 2, b + from * 2, (size_t)(to - from) * 2 * sizeof(float)); }
static long whole(double f) { return (long)(f / 256) * 256; }

/* 1. nothing held: the same to the last bit; and home again after every pad, held anywhere, at three rates */
static void home(void)
{
  static const float RATE[3] = { 48000, 44100, 96000 };
  for (int r = 0; r < 3; r++) for (int p = 0; p < 16; p++) for (int k = 0; k < (r ? 1 : 3); k++) {
    const float sr = RATE[r], tempo = 70 + 100 * rnd(); const long a = whole(sr * (4 + rnd())), b = a + whole(sr * (.3 + 2 * rnd())), n = b + whole(sr * (p == 15 ? 18 : 1));
    float *x = music(n, sr, tempo), *y = room(n); copy c = make(sr, tempo);
    if (k == 2) { c.runs = 0; }
    go(&c, x, y, a); OK(same(x, y, 0, a), "%s: not the same before a touch", PAD[p]);
    on(&c, p, p == 8 || p == 9 ? 1 : rnd()); go(&c, x, y, b - a); OK(!same(x, y, a, b) || b - a < sr * 60 / tempo, "%s does nothing at %g BPM, %g Hz", PAD[p], tempo, sr);
    off(&c, p, .4f); go(&c, x, y, n - b);
    const long late = whole(sr * (p == 15 ? 16 : .25)); OK(same(x, y, b + late, n), "%s: not home %.2f s after it let go (%g BPM, %g Hz)", PAD[p], late / sr, tempo, sr);
    end(&c); free(x); free(y);
  }
}
/* 2. repeats fall on the grid, whatever the tempo and wherever the finger came */
static void grid(void)
{
  for (int k = 0; k < 24; k++) {
    const float sr = 48000, tempo = 70 + 100 * rnd(), press[4] = { 0, .35f, .65f, 1 }; const int z = k % 4, tri = k / 4 % 2;
    const double beat = sr * 60 / tempo, iv = beat / (tri ? 3 : 2) / (1 << z); const long n = whole(beat * 14), a = whole(beat * (4 + 3 * rnd())), b = a + whole(beat * 4);
    float *x = room(n), *y = room(n); copy c = make(sr, tempo);
    for (int s = 0; s < 56; s++) for (long i = 0, at = lround(s * beat / 4); i < 600 && at + i < n; i++) x[(at + i) * 2] = x[(at + i) * 2 + 1] = (float)(.5 * exp(-i / 90.) * sin(i * .35));
    say(&c, AGM_KNOB, 0, TIGHT, 1); go(&c, x, y, a); on(&c, tri, press[z]); go(&c, x, y, b - a); off(&c, tri, .4f); go(&c, x, y, n - b);
    double worst = 0; int seen = 0; long last = -99999;
    for (long i = a + (long)(beat * 1.2); i < b - 64; i++) if (fabsf(y[i * 2]) > .08f) {
      if (i - last > (long)(iv * .55)) { double g = (double)i / iv, e = fabs(g - floor(g + .5)) * iv / sr * 1000; if (e > worst) worst = e; seen++; }
      last = i;
    }
    OK(worst < 2.5 && (seen > 3 || z == 3), "%s %d at %.1f BPM: %.2f ms off the grid (%d heard)", PAD[tri], z, tempo, worst, seen);
    end(&c); free(x); free(y);
  }
}
/* 3. how a pad lets go: on the beat, on the bar, when it is touched again */
static void stays(void)
{
  const float sr = 48000, tempo = 120; const long beat = 24000, n = beat * 40; float *x = music(n, sr, tempo), *y = room(n);
  const long edge = 256, tail = whole(.12 * sr);
  struct { int stay; double at, up, gone; } T[] = { { 1, 8.3, 9.4, 10 }, { 1, 8.9, 8.95, 10 }, { 1, 8.1, 9.05, 9.05 }, { 1, 8, 8.2, 9 }, { 2, 8.1, 9.5, 12 }, { 2, 10.9, 11.4, 16 }, { 2, 11.9, 11.95, 16 } };
  for (size_t k = 0; k < sizeof T / sizeof *T; k++) for (int p = 5; p < 16; p += 5) {
    copy c = make(sr, tempo); say(&c, AGM_KNOB, 0, STAY, (float)T[k].stay); if (p == 15) say(&c, AGM_KNOB, 0, AGAIN, 0);
    const long a = whole(T[k].at * beat), b = whole(T[k].up * beat), g = (long)(T[k].gone * beat);
    go(&c, x, y, a); on(&c, p, .5f); go(&c, x, y, b - a); off(&c, p, .4f); go(&c, x, y, whole(n) - b);
    if (p < 15) {
      OK(same(x, y, whole(g + tail) + edge, whole(n)), "%s, let go %s: still on after beat %g", PAD[p], T[k].stay == 1 ? "on the beat" : "on the bar", T[k].gone);
      if (g > b + 6000) OK(!same(x, y, whole(g - 14000 > b ? g - 14000 : b), whole(g - 600)), "%s, let go %s: gone before beat %g (touched at %g, left at %g)", PAD[p], T[k].stay == 1 ? "on the beat" : "on the bar", T[k].gone, T[k].at, T[k].up);
    }
    end(&c);
  }
  for (int how = 0; how < 4; how++) {
    copy c = make(sr, tempo); say(&c, AGM_KNOB, 0, STAY, 3);
    const long a = whole(8.3 * beat), b = whole(20.2 * beat);
    go(&c, x, y, a); on(&c, 5, .3f); go(&c, x, y, 5120); off(&c, 5, .4f); go(&c, x, y, b - a - 5120);
    OK(!same(x, y, b - beat, b), "Reverse did not stay on");
    if (how == 0) { on(&c, 5, .3f); go(&c, x, y, 5120); off(&c, 5, .4f); } else if (how == 1) say(&c, AGM_KNOB, 0, STAY, 0); else if (how == 2) { say(&c, AGM_STOP, 0, 0, 0); c.runs = 0; } else say(&c, AGM_QUIET, 0, 0, 0);
    const long at = c.at; go(&c, x, y, whole(n) - at);
    OK(same(x, y, at + tail, whole(n)), "a pad that stayed did not go (%s)", how == 0 ? "touched again" : how == 1 ? "the knob" : how == 2 ? "stop" : "quiet");
    end(&c);
  }
  /* two that stay: the newer plays, then gives back to the older */
  copy c = make(sr, tempo); say(&c, AGM_KNOB, 0, STAY, 3); float *z = room(n); copy d = make(sr, tempo); say(&d, AGM_KNOB, 0, STAY, 3);
  const long a = whole(8 * beat); go(&c, x, y, a); go(&d, x, z, a); on(&c, 0, 0); on(&d, 0, 0); go(&c, x, y, 5120); go(&d, x, z, 5120); off(&c, 0, 0); off(&d, 0, 0);
  go(&c, x, y, 2 * beat / 256 * 256); go(&d, x, z, 2 * beat / 256 * 256); on(&c, 4, 0); go(&c, x, y, 5120); off(&c, 4, 0); go(&c, x, y, 40960); on(&c, 4, 0); go(&c, x, y, 40960); go(&d, x, z, 5120 + 81920);
  OK(!same(y, z, c.at - 81920, c.at - 45056), "Stop over a Roll that stayed does nothing");
  float e = 0; for (long i = (c.at - 12000) * 2; i < c.at * 2; i++) e += y[i] * y[i]; OK(e > 1, "the Roll underneath did not come back"); end(&c); end(&d); free(z); free(x); free(y);
}
/* 4. the echo: its time, its end; a flick throws what was just heard */
static float loud(const float *y, long a, long b) { float m = 0; for (long i = a * 2; i < b * 2; i++) if (fabsf(y[i]) > m) m = fabsf(y[i]); return m; }
static void echoes(void)
{
  static const double T[5] = { .25, .5, .75, 1, 1.5 };
  for (int k = 0; k < 5; k++) {
    const float sr = 48000, tempo = 100; const double beat = sr * .6; const long n = whole(sr * 30), at = whole(beat * 4); float *x = room(n), *y = room(n); copy c = make(sr, tempo);
    for (int i = 0; i < 300; i++) x[(at + 1000 + i) * 2] = x[(at + 1000 + i) * 2 + 1] = (float)(.5 * exp(-i / 60.) * sin(i * .3));
    say(&c, AGM_KNOB, 0, TIME, (float)k); go(&c, x, y, at); on(&c, 15, 1); go(&c, x, y, 4096); off(&c, 15, .4f); go(&c, x, y, whole(sr * 4)); c.runs = 0; say(&c, AGM_STOP, 0, 0, 0); go(&c, x, y, n - c.at);
    long first = 0; for (long i = at + 2000; i < n && !first; i++) if (fabsf(y[i * 2]) > .05f) first = i;
    const double off_by = ((double)(first - at - 1000) - T[k] * beat) / 48; OK(first && fabs(off_by) < 1.5, "echo %d comes %.2f ms off its time", k, off_by);
    OK(loud(y, first + (long)(T[k] * beat) - 100, first + (long)(T[k] * beat) + 400) > .02f, "echo %d does not come again", k);
    OK(loud(y, n - 48000, n) == 0, "echo %d has not ended", k); end(&c); free(x); free(y);
  }
  for (int k = 0; k < 3; k++) {
    const float sr = 48000, tempo = 120; const long beat = 24000, n = whole(sr * 12); float *x = room(n), *y = room(n); copy c = make(sr, tempo);
    for (int s = 0; s < 8; s++) for (int i = 0; i < 2000; i++) x[(s * beat + i) * 2] = x[(s * beat + i) * 2 + 1] = (float)(.5 * exp(-i / 400.) * sin(i * .1));
    if (k == 2) say(&c, AGM_KNOB, 0, FLICK, 0);
    go(&c, x, y, whole(6 * beat)); on(&c, 0, .3f); go(&c, x, y, whole(1.9 * beat)); off(&c, 0, k ? .95f : .4f); go(&c, x, y, n - c.at);
    const float after = loud(y, 8 * beat + 6000, 12 * beat); OK(k == 1 ? after > .02f : after == 0, "a %s lift%s: %.3f heard afterwards", k ? "quick" : "normal", k == 2 ? " with Flick at 0" : "", after); end(&c); free(x); free(y);
  }
}
/* 5. each knob does something, with a pad that it is for */
static void knobs(void)
{
  static const struct { int row, pad; float a, b; } K[] = { { DICE, 9, 0, 3 }, { DICE, 8, 0, 3 }, { LEAN, 0, 0, 1 }, { TIGHT, 0, 0, 1 }, { TIGHT, 10, 0, 1 }, { CLIMB, 1, 0, 12 }, { CLIMB, 3, 0, -12 }, { MIX, 4, 1, .4f }, { MIX, 10, 1, .4f }, { GRIT, 0, 0, .6f }, { TIME, 15, 1, 2 }, { AGAIN, 15, .1f, .9f }, { CRUSH_, 14, .2f, 1 }, { EDGE, 13, 0, 1 }, { EDGE, 12, 0, 1 } };
  const float sr = 48000; const long n = whole(sr * 8), a = whole(sr * 4), b = a + whole(sr * 2); float *x = music(n, sr, 120);
  for (size_t k = 0; k < sizeof K / sizeof *K; k++) {
    float *y[2]; for (int w = 0; w < 2; w++) { y[w] = room(n); copy c = make(sr, 120); say(&c, AGM_KNOB, 0, K[k].row, w ? K[k].b : K[k].a); go(&c, x, y[w], a); on(&c, K[k].pad, .4f); go(&c, x, y[w], b - a); off(&c, K[k].pad, 0); go(&c, x, y[w], n - b); end(&c); }
    double d = 0, s = 0; for (long i = a * 2; i < n * 2; i++) { d += (y[0][i] - y[1][i]) * (y[0][i] - y[1][i]); s += y[0][i] * y[0][i]; }
    OK(d > .003 * s, "knob %d hardly changes %s (%.4f)", K[k].row, PAD[K[k].pad], d / s); free(y[0]); free(y[1]);
  }
  free(x);
}
/* 6. no clicks: a low steady tone, every pad pressed, leaned into and let go at random */
static void clean(void)
{
  const float sr = 48000; const long n = whole(sr * 14); float *x = room(n), *y = room(n);
  for (long i = 0; i < n; i++) x[i * 2] = x[i * 2 + 1] = (float)(.4 * sin(i * 6.283185307 * 110 / sr));
  for (int p = 0; p < 16; p++) if (p != 14) for (int k = 0; k < 2; k++) {
    copy c = make(sr, 90 + 60 * rnd()); say(&c, AGM_KNOB, 0, FLICK, 0); go(&c, x, y, whole(sr * 3)); float a = rnd(); int down = 0;
    while (c.at < n - 48000) { if (rnd() < .3f) { if (down) off(&c, p, .3f); else on(&c, p, a); down = !down; } if (down) { a += .5f * (rnd() - .5f); a = a < 0 ? 0 : a > 1 ? 1 : a; say(&c, AGM_PRESS, 100 + p, 0, a); } go(&c, x, y, 256 * (1 + (long)(rnd() * 12))); }
    double worst = 0; long at = 0; for (long i = 3; i < c.at; i++) { double d = fabs(y[i * 2] - 3. * y[(i - 1) * 2] + 3. * y[(i - 2) * 2] - y[(i - 3) * 2]); if (d > worst) { worst = d; at = i; } }
    OK(worst < .012, "%s clicks: %.4f at %.3f s", PAD[p], worst, at / sr); end(&c);
  }
  free(x); free(y);
}
/* 7. the dice's deal comes round every two bars; another number deals another; blocks of any length give the same */
static void dice(void)
{
  const float sr = 48000, tempo = 120; const long bar = 96000, n = bar * 12; float *x = music(n, sr, tempo), *y = room(n), *z = room(n);
  for (int p = 8; p < 10; p++) {
    copy c = make(sr, tempo); go(&c, x, y, whole(3 * bar)); on(&c, p, .5f); go(&c, x, y, n - c.at); end(&c);
    double d = 0, s = 0; for (long i = bar * 6 * 2; i < bar * 8 * 2; i++) { d += pow(y[i] - y[i + bar * 4], 2); s += y[i] * y[i]; } OK(d < 1e-4 * s, "%s does not come round after two bars (%.5f)", PAD[p], d / s);
  }
  for (int p = 0; p < 16; p++) {
    for (int w = 0; w < 2; w++) { copy c = make(sr, tempo); c.block = w ? 256 : 32; go(&c, x, w ? z : y, 256 * 900); on(&c, p, .4f); go(&c, x, w ? z : y, 256 * 300); off(&c, p, .9f); go(&c, x, w ? z : y, 256 * 300); end(&c); }
    float m = 0; for (long i = 0; i < 256 * 1500 * 2; i++) if (fabsf(y[i] - z[i]) > m) m = fabsf(y[i] - z[i]); OK(m < 1e-4f, "%s in blocks of 256 is not the same (%g)", PAD[p], m);
  }
  free(x); free(y); free(z);
}
/* 8. two wild hands, the song jumping about, the tempo changing: finite, never too loud, and home at the end */
static void hands(void)
{
  for (int k = 0; k < 12; k++) {
    const float sr = k % 3 == 1 ? 96000 : k % 3 ? 44100 : 48000; const long n = whole(sr * 40); float *x = music(n, sr, 100), *y = room(n); copy c = make(sr, 100); int down[16] = { 0 }; float top = 0;
    while (c.at < n - (long)(sr * 20)) {
      const int p = (int)(rnd() * 16); if (down[p]) off(&c, p, rnd()); else on(&c, p, rnd()); down[p] = !down[p];
      for (int i = 0; i < 16; i++) if (down[i]) { say(&c, AGM_PRESS, 100 + i, 0, rnd()); say(&c, AGM_SLIDE, 100 + i, 0, rnd() * 2 - 1); say(&c, AGM_BEND, 100 + i, 0, rnd() * 30 - 15); }
      if (rnd() < .1f) { const int r = (int)(rnd() * ROWS); static const float MX[ROWS] = { 3, 15, 1, 1, 24, 1, 1, 1, 4, 1, 1, 1 }; float v = rnd() * MX[r]; say(&c, AGM_KNOB, 0, r, r == STAY || r == DICE || r == TIME ? floorf(v + .5f) : v); }
      if (rnd() < .03f) c.beat = rnd() * 3000;
      if (rnd() < .03f) { c.tempo = 40 + 260 * rnd(); say(&c, AGM_TEMPO, 0, 0, c.tempo); }
      if (rnd() < .02f) { c.runs = !c.runs; if (!c.runs) say(&c, AGM_STOP, 0, 0, 0); }
      go(&c, x, y, 256 * (1 + (long)(rnd() * 60)));
    }
    for (int i = 0; i < 16; i++) if (down[i]) off(&c, i, .3f);
    say(&c, AGM_KNOB, 0, STAY, 0); say(&c, AGM_KNOB, 0, AGAIN, .3f); go(&c, x, y, whole(n) - c.at);
    int fine = 1; for (long i = 0; i < whole(n) * 2; i++) { if (!isfinite(y[i])) fine = 0; else if (fabsf(y[i]) > top) top = fabsf(y[i]); }
    OK(fine, "a broken number"); OK(top < 3, "too loud: %.2f", top); OK(same(x, y, whole(n) - 48000, whole(n)), "two hands: not home at the end (%d)", k); end(&c); free(x); free(y);
  }
}
int main(int argc, char **argv)
{
  static const struct { const char *name; void (*f)(void); } T[] = { { "home", home }, { "grid", grid }, { "stays", stays }, { "echoes", echoes }, { "knobs", knobs }, { "clean", clean }, { "dice", dice }, { "hands", hands } };
  for (size_t i = 0; i < sizeof T / sizeof *T; i++) if (argc < 2 || !strcmp(argv[1], T[i].name)) { const int b = bad, d = done; T[i].f(); printf("%-7s %d of %d\n", T[i].name, done - d - (bad - b), done - d); }
  return bad != 0;
}
