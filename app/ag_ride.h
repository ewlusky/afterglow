/* AFTERGLOW – what the arrangement does to all that plays (native: AG_LOOP_SLOTS): a filter that takes the lows or the highs away,
 * a throw into an echo, a coarser grain, a rise of noise, and silence. ag_loops.h sets ag_prm.ride, a block of the arrangement at a time
 * or by hand; ag_block_end calls ride_sub after the punch-ins and before the FX pad. Included once, by ag_engine.c.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * With everything at rest, and once the echo has rung out, the mix is not touched, to the last bit. */
typedef struct { float s[4], k; } ride_flt;                 /* a filter for two channels: k below 0 takes the highs, over 0 the lows */
static ride_flt RF[2];                                      /* the arrangement's own, and the bend under a finger */
#define RIDE_N 96000                                        /* the echo: two seconds at 48 kHz, a channel after the other */
static float ride_dl[2][RIDE_N] AG_BIG;
static int ride_p, ride_left;                               /* its place; frames it may still ring */
static float ride_lp[2], ride_sd, ride_fb, ride_eh, ride_gate = 1.0f, ride_ns[2], ride_cr, ride_h[2], ride_hc;
static uint32_t ride_rnd = 1;
static float ride_exp(float lo, float oct, float x) { return lo * f_exp2(oct * x); }
static void ride_filter(ride_flt *f, float *l, float *r, float to)
{
  if (to < 0.001f && to > -0.001f && f->k < 0.001f && f->k > -0.001f) { f->k = 0; f->s[0] = f->s[1] = f->s[2] = f->s[3] = 0; return; }
  const float step = (to - f->k) * (0.25f / (float)AG_SUB);
  float g = 0, d = 0;
  for (int j = 0; j < AG_SUB; j++) {
    const float k = f->k += step, a = k < 0 ? -k : k;
    if (!(j & 7)) {
      float hz = k < 0 ? ride_exp(18000.0f, -7.0f, a) : ride_exp(20.0f, 8.02f, a), w;
      if (hz > 0.42f * SR) hz = 0.42f * SR;
      w = 3.14159265f * hz / SR;                            /* its tangent, well enough to 0.42 of the rate */
      g = w * (1.0f - w * w * (1.0f / 15.0f)) / (1.0f - w * w * 0.4f); if (g < 0 || g > 8.0f) g = 8.0f;
      d = 1.0f / (1.0f + g * (g + 0.62f));
    }
    const float wet = a * 12.0f > 1.0f ? 1.0f : a * 12.0f;
    for (int c = 0; c < 2; c++) {
      float *x = c ? r + j : l + j, *s = f->s + 2 * c;
      const float v1 = d * (s[0] + g * (*x - s[1])), v2 = s[1] + g * v1;
      s[0] = snap0(2.0f * v1 - s[0]); s[1] = snap0(2.0f * v2 - s[1]);
      *x += ((k < 0 ? v2 : *x - 0.62f * v1 - v2) - *x) * wet;
    }
  }
}
static void ride_reset(void)
{
  memset(RF, 0, sizeof RF); memset(ride_dl, 0, sizeof ride_dl);
  ride_p = ride_left = 0; ride_lp[0] = ride_lp[1] = ride_sd = ride_fb = ride_eh = ride_ns[0] = ride_ns[1] = ride_cr = ride_h[0] = ride_h[1] = ride_hc = 0;
  ride_gate = 1.0f; ride_rnd = 1;
}
static void ride_sub(float *l, float *r)
{
  const ag_ride q = ag_prm.ride;
  const float bend = q.hand_on ? q.hand : q.bend, up = q.hand_on ? q.hand_throw : q.throw_, b = bend < 0 ? -bend : bend;
  if (q.crush > 0.001f || ride_cr > 0.001f) {               /* a coarser grain: fewer steps in time and in height */
    ride_cr += (q.crush - ride_cr) * 0.2f;
    const float hold = 1.0f + 22.0f * ride_cr * ride_cr, st = f_exp2(11.0f - 7.0f * ride_cr), in = 1.0f / st, wet = ride_cr * 6.0f > 1.0f ? 1.0f : ride_cr * 6.0f;
    for (int j = 0; j < AG_SUB; j++) {
      if ((ride_hc += 1.0f) >= hold) { ride_hc -= hold; if (ride_hc > hold) ride_hc = 0; ride_h[0] = (float)(int)(l[j] * st + (l[j] < 0 ? -0.5f : 0.5f)) * in; ride_h[1] = (float)(int)(r[j] * st + (r[j] < 0 ? -0.5f : 0.5f)) * in; }
      l[j] += (ride_h[0] - l[j]) * wet; r[j] += (ride_h[1] - r[j]) * wet;
    }
  } else ride_cr = 0;
  ride_filter(&RF[0], l, r, q.sweep);
  if (q.rise > 0) {                                         /* noise that climbs */
    const float g = 6.2831853f * f_clamp(ride_exp(300.0f, 4.5f, q.rise), 300.0f, 0.12f * SR) / SR, a = q.rise * q.rise * 0.16f;
    for (int j = 0; j < AG_SUB; j++) {
      ride_rnd = ride_rnd * 1664525u + 1013904223u;
      const float n = (float)(int32_t)ride_rnd * (1.0f / 2147483648.0f);
      ride_ns[0] += g * ride_ns[1]; ride_ns[1] += g * (n - ride_ns[0] - 0.35f * ride_ns[1]);
      l[j] += ride_ns[1] * a; r[j] += ride_ns[1] * a * 0.8f;
    }
  } else ride_ns[0] = ride_ns[1] = 0;
  if (q.cut || ride_gate < 1.0f) for (int j = 0; j < AG_SUB; j++) { ride_gate = f_clamp(ride_gate + (q.cut ? -1.0f : 1.0f) * (1.0f / 160.0f), 0.0f, 1.0f); l[j] *= ride_gate; r[j] *= ride_gate; }
  ride_filter(&RF[1], l, r, b < 0.06f ? 0.0f : (bend - (bend < 0 ? -0.06f : 0.06f)) * 0.9f);
  /* the echo: a dotted eighth, from side to side. What was thrown in rings on after the throw */
  const float send = q.echo > up * 0.75f ? q.echo : up * 0.75f;
  if (send > 0.001f || ride_sd > 0.0005f) ride_left = (int)(8.0f * SR);
  if (ride_left <= 0) return;
  ride_left -= AG_SUB;
  if (ride_left <= 0) { memset(ride_dl, 0, sizeof ride_dl); ride_lp[0] = ride_lp[1] = ride_sd = ride_eh = 0; return; }
  ride_eh = q.echo > ride_eh * 0.9994f ? q.echo : ride_eh * 0.9994f;
  const float most = ride_eh * 0.8f > up ? ride_eh * 0.8f : up, fb = 0.34f + 0.36f * most;
  int D = (int)(45.0f * SR / f_clamp(ag_prm.tempo, 40.0f, 240.0f)); D = D < AG_SUB ? AG_SUB : D >= RIDE_N ? RIDE_N - 1 : D;
  for (int j = 0; j < AG_SUB; j++) {
    int at = ride_p - D; if (at < 0) at += RIDE_N;
    const float a = ride_dl[0][at], c = ride_dl[1][at];
    ride_lp[0] = snap0(ride_lp[0] + 0.42f * (a - ride_lp[0])); ride_lp[1] = snap0(ride_lp[1] + 0.42f * (c - ride_lp[1]));
    ride_sd += (send - ride_sd) * 0.004f; ride_fb += (fb - ride_fb) * 0.004f;
    ride_dl[0][ride_p] = (l[j] + r[j]) * 0.5f * ride_sd + ride_lp[1] * ride_fb;
    ride_dl[1][ride_p] = ride_lp[0] * ride_fb * 1.02f;
    if (++ride_p >= RIDE_N) ride_p = 0;
    l[j] += a * 0.72f; r[j] += c * 0.72f;
  }
}
