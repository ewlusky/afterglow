/* docs/cards/judge/primitives.c: measures the AFTERGLOW engine's own maths primitives (the real ag_engine.c, #included, so a
   change there is measured here). Built and run by docs/cards/judge/run.sh with -ffp-contract=off like the native builds.
   Prints one line per measurement: NAME value target verdict. A verdict is PASS/FAIL against the target written here;
   targets marked (proposed) were set on 17 Dec 2026 from first principles, not from the measured value. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "ag_engine.c"

static int fails = 0;
static void report(const char *name, double v, const char *op, double target, const char *note)
{
  int ok = (op[0] == '<') ? (v <= target) : (v >= target);
  if (!ok) fails++;
  printf("%-34s %12.4f  %s %-9g %s  %s\n", name, v, op, target, ok ? "PASS" : "FAIL", note);
}

/* 1. one-pole time constants: f_coef(s, rate) must reach 1/e after s seconds (a good f_exp2 can still give a wrong time: see docs/cards/dsp-core.md) */
static void judge_coef(void)
{
  static const float rates[3] = { 44100.0f, 48000.0f, 96000.0f };
  double worst = 0;
  for (int r = 0; r < 3; r++) {
    double upto5 = 0;
    for (double s = 0.0005; s <= 20.0; s *= 1.002) {        /* every length, not a few: the error jumps from one to the next */
      double a = f_coef((float)s, rates[r]);
      double tau = -1.0 / (log(a) * rates[r]);              /* seconds to 1/e implied by the coefficient */
      double err = fabs(tau / s - 1.0) * 100.0;
      if (err > worst) worst = err;
      if (s <= 5.0 && err > upto5) upto5 = err;
    }
    char n[64]; snprintf(n, sizeof n, "coef: up to 5 s at %.0f Hz %%", rates[r]);
    printf("%-34s %12.4f  (reference, no target)\n", n, upto5);
  }
  report("coef: worst time-constant error %", worst, "<=", 1.0, "0.5 ms..20 s at 44.1/48/96 kHz (target from plan)");
}

/* 2. f_exp2 relative error over the musical range */
static void judge_exp2(void)
{
  double worst = 0;
  for (double x = -30; x <= 30; x += 0.001) {
    double e = fabs(f_exp2((float)x) / exp2(x) - 1.0);
    if (e > worst) worst = e;
  }
  report("exp2: worst relative error (ppm)", worst * 1e6, "<=", 2.0, "x in -30..30 (comment claims ~1e-6) (proposed)");
}

/* 3. the SVF's prewarp: g = tan(pi fc / sr) from the sine table, as cutoff error in cents */
static void judge_svf_tune(void)
{
  double worst = 0;
  for (double fc = 20; fc < 20000; fc *= 1.01) {
    svfc c; svf_set(&c, (float)fc, 0.707f);
    double g = c.a2 / c.a1;                               /* a2 = g a1 */
    double f_impl = atan(g) * SR / M_PI;
    double cents = fabs(1200.0 * log2(f_impl / fc));
    if (fc < SR * 0.45 && cents > worst) worst = cents;
  }
  report("svf: worst cutoff error (cents)", worst, "<=", 1.0, "20 Hz..0.45 sr at 48 kHz (proposed)");
}

/* 4. the saturator f_tanh against tanh */
static void judge_tanh(void)
{
  double worst = 0;
  for (double x = -6; x <= 6; x += 0.0005) { double e = fabs(f_tanh((float)x) - tanh(x)); if (e > worst) worst = e; }
  report("tanh: worst absolute error", worst, "<=", 0.025, "x in -6..6; Pade 3/2 with clamp at |x|>3 (proposed)");
}

/* 5. aliasing of a PolyBLEP saw built from the engine's pblep(), against a naive saw: the worst non-harmonic
   component relative to the fundamental, over one second at 48 kHz, Hann window, plain DFT at the bins that matter */
#define N 48000
static float buf[N];
static double wbuf[N];
static double alias_db(double f0, int blep)
{
  double ph = 0, dt = f0 / 48000.0;
  for (int i = 0; i < N; i++) {
    double y = 2.0 * ph - 1.0;
    if (blep) y -= pblep((float)ph, (float)dt);
    buf[i] = (float)y;
    ph += dt; if (ph >= 1.0) ph -= 1.0;
  }
  /* 4-term Blackman-Harris, sidelobes -92 dB. (Until 22 Dec 2026 a Hann window, whose own leakage half a bin off a
     harmonic is -40.4 dB: at 1046.5 Hz even a perfect saw read -40.4, so nothing could have measured better.) */
  for (int i = 0; i < N; i++) {
    double p = 2.0 * M_PI * i / (N - 1);
    wbuf[i] = buf[i] * (0.35875 - 0.48829 * cos(p) + 0.14128 * cos(2 * p) - 0.01168 * cos(3 * p));
  }
  /* bins are 1 Hz apart; measure every bin from 20 Hz to 20 kHz that is not within 6 Hz of a harmonic */
  double fund = 0, worst = 0;
  for (int k = 20; k <= 20000; k++) {
    double h = k / f0, near = fabs(h - floor(h + 0.5)) * f0;
    int harmonic = near <= 6.0;
    if (harmonic && fabs(k - f0) > 6.0) continue;
    double re = 0, im = 0, w = 2.0 * M_PI * k / N, c = 1, s = 0, dc = cos(w), ds = sin(w);
    for (int i = 0; i < N; i++) {                           /* windowed input times a rotating phasor */
      re += wbuf[i] * c; im -= wbuf[i] * s;
      double t = c * dc - s * ds; s = s * dc + c * ds; c = t;
    }
    double m = sqrt(re * re + im * im);
    if (harmonic) { if (m > fund) fund = m; } else if (m > worst) worst = m;
  }
  return 20.0 * log10(worst / fund);
}
static void judge_blep(void)
{
  static const double f[3] = { 1046.5, 2637.0, 4978.0 };  /* C6, E7, ~D#8: notes a lead really plays */
  for (int i = 0; i < 3; i++) {
    char n[64];
    double naive = alias_db(f[i], 0), bl = alias_db(f[i], 1);
    snprintf(n, sizeof n, "saw %.0f Hz: naive alias dB", f[i]);
    printf("%-34s %12.4f  (reference, no target)\n", n, naive);
    snprintf(n, sizeof n, "saw %.0f Hz: polyblep alias dB", f[i]);
    report(n, bl, "<=", f[i] < 2000 ? -40.0 : -24.0, "worst alias vs fundamental (proposed)");
  }
}

int main(void)
{
  ag_engine_init(48000.0f);
  judge_coef(); judge_exp2(); judge_svf_tune(); judge_tanh(); judge_blep();
  printf("%s: %d failing\n", fails ? "FAIL" : "PASS", fails);
  return fails ? 1 : 0;
}
