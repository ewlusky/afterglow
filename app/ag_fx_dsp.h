/* AFTERGLOW for the FM-1 – the FX pad's effects: ROLI Studio's fourteen Fused effects, rebuilt.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * Inside the engine's unit: ag_engine.c includes this once, after its own effects, so the maths helpers, the filter,
 * the tempo and the room are shared. Its face is ag_fx.h.
 *
 * Read from the presets Studio ships (Public\Documents\ROLI\Fused\Presets, 12-11, roli/tools/fused_summary.py): each
 * is a chain of ROLI's processors, a touch (Studio's Macro 4 and Envelope 1) that opens it, and two named macros on
 * X and Y. Rebuilt here, a recipe each:
 *
 *   LOW & HIGH   an XY filter: low-pass from 85 Hz to open as X rises to the middle, high-pass from there to 12.8 kHz
 *   LOW-PASS     127 Hz .. 10.6 kHz; HIGH-PASS 127 Hz .. 15 kHz. Resonance on Y; a touch opens them in 0.1 s, a lift
 *                closes them in 11 ms. Z drives the filter's input
 *   WOBBLE       a low-pass around 94 Hz .. 1 kHz, an LFO swinging it two octaves each way, in time (Y: the speed)
 *   CRUSH        fewer bits and a lower rate together (X), then a low-pass or a high-pass (Y), Z lowers the rate more
 *   DRIVE        soft (a cubic) or hard (a clip), 4.5 or 5.5 octaves of gain (X), the level trimmed as it rises, then a
 *                low-pass (Y); Z cuts the lows before the drive (TIGHT). The shapers are anti-aliased (first-order ADAA)
 *   EMULSION     two moving delays (25 ms and 7 ms) over the dry sound, a little drive; INTENSITY speeds and deepens
 *                them, VINTAGE darkens and drives (and lets the tape wander)
 *   WOBBLER      all wet: wow (a 14 ms delay swinging 1 to 6 ms), and now and then the tape dips and catches up (Z)
 *   DUB DELAY    a touch opens the input: a resonant high-pass (X: 127 Hz .. 1.9 kHz), then a delay whose feedback
 *                rises by 0.4 while touched; Y: more resonance and a longer time (1/32 .. dotted 1/8); 8 s of tail
 *   FRAGMENTS    beat repeats and tape stops (some backwards), at random each step, into a 1/16-ish delay (feedback
 *                0.64); X the brightness, Y the speed of the steps, Z how often they break; the input is not gated
 *   STRANGE DREAM  the input's tape stops again and again (Y: how fast), into a slow-gliding delay whose feedback
 *                rises by 0.46 while touched; X the brightness; 4.2 s of tail
 *   VARIVERB     a touch sends the mix into the engine's own room and echo, the room's decay (X) up to ~18 s and its
 *                damping (Y) taken over; let go, it holds 9.75 s, then the room goes back to SPACE
 *
 * Five processors, one of each, in this order: DRIVE, FILTER, MOD (inserts: crossfaded in and out), DELAY (a send:
 * the dry sound always passes, the wet added) after the engine's echo and room, and ROOM (Variverb: before them, into
 * them). An insert whose recipe changes under a touch fades out for 8 ms, changes, fades in. A processor that is
 * neither touched nor ringing is skipped. Delay memory is 16 bits at half the sample rate (the engine's own rule);
 * the moving delays are float at the full rate. */

#define FXM_N 4096                                         /* MOD: a float line a side, full rate (93 ms) */
#ifndef AG_FXD_N
#define AG_FXD_N 16384                                     /* DELAY: a 16-bit line a side, half rate (0.74 s) */
#endif
/* (AG_FX_TO, ag_prm.fx_to: the native apps) A slot's effect works on everything, or on one player. Everything, and each player,
   has five processors of its own, so that the same effect can stand on two players at once; a slot that is given to another
   lets go here, with its tail, and opens there. What is written below as one processor is the one of fx_who. */
#ifdef AG_FX_TO
#define FX_WHO (AG_TRACKS + 1)                             /* 0 everything, 1 .. that player */
static int fx_who;
static int fxm_heard[FX_WHO];                              /* how long a player's line of MOD's has heard it, samples (fxmd_listen) */
#define FX_AT fx_who
#else
#define FX_WHO 1
#define FX_AT 0
#endif
#define FXT_N 8192                                         /* DELAY's tape: what went in lately, 16 bits, half rate (0.37 s) */

typedef struct {
  const char *name, *mac[3];
  uint8_t fam;
  uint32_t col[2];
  float att, rel;                                          /* the touch: an insert's crossfade, a send's input, s */
  float watt, tail;                                        /* a send's wet level (Studio's Envelope 1): attack, release s */
} fx_recipe;
static const fx_recipe FXR[FX_N] = {
  { "LOW & HIGH",    { "CUTOFF", "RESONANCE", "DRIVE" },    FXF_FILTER, { 0xFFE82C, 0xFF873C }, 0.102f, 0.0112f, 0, 0 },
  { "LOW-PASS",      { "CUTOFF", "RESONANCE", "DRIVE" },    FXF_FILTER, { 0xFFE82C, 0xFF873C }, 0.102f, 0.0112f, 0, 0 },
  { "HIGH-PASS",     { "CUTOFF", "RESONANCE", "DRIVE" },    FXF_FILTER, { 0xFFE82C, 0xFF873C }, 0.102f, 0.0112f, 0, 0 },
  { "WOBBLE",        { "CUTOFF", "SPEED", "DEPTH" },        FXF_FILTER, { 0xFFE82C, 0xFF873C }, 0.010f, 0.010f, 0, 0 },
  { "CRUSH LOW",     { "CRUSH", "CUTOFF", "RATE" },         FXF_DRIVE,  { 0x65F9F7, 0x556AD1 }, 0.005f, 0.010f, 0, 0 },
  { "CRUSH HIGH",    { "CRUSH", "CUTOFF", "RATE" },         FXF_DRIVE,  { 0x65F9F7, 0x556AD1 }, 0.005f, 0.010f, 0, 0 },
  { "SOFT DRIVE",    { "DRIVE", "CUTOFF", "TIGHT" },        FXF_DRIVE,  { 0x65F9F7, 0x556AD1 }, 0.005f, 0.010f, 0, 0 },
  { "HARD DRIVE",    { "DRIVE", "CUTOFF", "TIGHT" },        FXF_DRIVE,  { 0x65F9F7, 0x556AD1 }, 0.005f, 0.010f, 0, 0 },
  { "EMULSION",      { "INTENSITY", "VINTAGE", "WIDTH" },   FXF_MOD,    { 0xF461DD, 0xF498AD }, 0.010f, 0.015f, 0, 0 },
  { "WOBBLER",       { "INTENSITY", "VINTAGE", "STOPS" },   FXF_MOD,    { 0xFF4B3C, 0xFF4361 }, 0.030f, 0.100f, 0, 0 },
  { "DUB DELAY",     { "CUTOFF", "RES/TIME", "FEEDBACK" },  FXF_DELAY,  { 0x4AB3FF, 0xD66AFF }, 0.005f, 0.005f, 0.102f, 8.05f },
  { "FRAGMENTS",     { "BRIGHTNESS", "SPEED", "CHAOS" },    FXF_DELAY,  { 0x4AB3FF, 0xD66AFF }, 0.005f, 0.005f, 0.005f, 7.28f },
  { "STRANGE DREAM", { "BRIGHTNESS", "SPEED", "FEEDBACK" }, FXF_DELAY,  { 0x4AB3FF, 0xD66AFF }, 0.005f, 0.005f, 0.005f, 4.19f },
  { "VARIVERB",      { "DECAY", "DAMPING", "ECHO" },        FXF_ROOM,   { 0xF461DD, 0xF498AD }, 0.005f, 0.030f, 0, 9.75f },
};
/* each effect's X, Y and Z as it comes (picked for a slot, they start here): a place where it is plainly heard */
static const uint8_t FX_KDEF[FX_N][3] = {
  { 25, 30, 20 }, { 40, 30, 20 }, { 45, 30, 20 }, { 50, 45, 40 },   /* LOW & HIGH (the low-pass side), LOW-, HIGH-PASS, WOBBLE */
  { 55, 75, 20 }, { 55, 40, 20 }, { 50, 70, 20 }, { 45, 65, 30 },   /* CRUSH LOW, CRUSH HIGH, SOFT, HARD */
  { 50, 40, 50 }, { 50, 30, 30 },                                   /* EMULSION, WOBBLER */
  { 40, 90, 30 }, { 60, 50, 40 }, { 60, 50, 40 }, { 60, 30, 30 },   /* DUB DELAY, FRAGMENTS, STRANGE DREAM, VARIVERB */
};
static const int8_t FX_DEF[AG_FX_SLOTS] = {                /* the slots, left to right: filters to tails */
  FX_LOWHIGH, FX_WOBBLE, FX_CRUSH_LP, FX_WOBBLER, FX_DUB, FX_FRAGMENTS, FX_VARIVERB,
};
static int fx_kind(int k) { return k < 0 || k >= FX_N ? 0 : k; }
const char *ag_fx_name(int kind) { return FXR[fx_kind(kind)].name; }
const char *ag_fx_macro(int kind, int i) { return FXR[fx_kind(kind)].mac[i < 0 ? 0 : i > 2 ? 2 : i]; }
uint32_t ag_fx_col(int kind, int i) { return FXR[fx_kind(kind)].col[i & 1]; }
int ag_fx_family(int kind) { return FXR[fx_kind(kind)].fam; }
void ag_fx_kind_default(int kind, ag_fx_slot *s)
{
  int k = fx_kind(kind);
  s->kind = k;
  s->x = (float)FX_KDEF[k][0] * 0.01f; s->y = (float)FX_KDEF[k][1] * 0.01f; s->z = (float)FX_KDEF[k][2] * 0.01f;
  s->latch = 0;
  s->press = 0.0f;
}
void ag_fx_default(int slot, ag_fx_slot *s)
{
  ag_fx_kind_default(FX_DEF[slot < 0 ? 0 : slot >= AG_FX_SLOTS ? AG_FX_SLOTS - 1 : slot], s);
}

/* ---- the touches (audio interrupt) and who has each processor ---- */
static int32_t fx_touch_on[AG_FX_SLOTS], fx_tap[AG_FX_SLOTS];   /* held; touched since the last block (a tap shorter
                                                              than a block still opens it for one) */
static float fx_press[AG_FX_SLOTS];
static int32_t fx_en[AG_FX_SLOTS];                         /* engaged at the last block: touched or latched */
static uint32_t fx_when[AG_FX_SLOTS], fx_clock;            /* when each was last engaged: the newest has its processor */
void ag_fx_touch(int slot, int on, float press)
{
  if (slot < 0 || slot >= AG_FX_SLOTS) return;
  fx_touch_on[slot] = on != 0;
  if (on) fx_tap[slot] = 1;
  fx_press[slot] = on ? f_clamp(press, 0.0f, 1.0f) : 0.0f;
}

typedef struct {
  int kind, owner, next, last;                             /* the recipe running; the slot that has it (-1: none); one waiting;
                                                              the slot that had it last (its tail is that slot's) */
  float x, y, z;                                           /* the owner's macros, glided (kept for the tail when let go) */
  float gate, g0;                                          /* the touch, opened and closed at the recipe's pace (now, at the
                                                              sub-block's start) */
  float wet, w0;                                           /* a send's wet level (Studio's Envelope 1) */
  float sw, s0;                                            /* an insert's recipe change: down to 0, change, up to 1 */
  int on, live;                                            /* touched or latched now; runs (open, or ringing) */
} fx_proc;
static fx_proc FP_[FX_WHO][FXF_N];
#define FP FP_[FX_AT]
static const int8_t FX_FAM_DEF[FXF_N] = { FX_CRUSH_LP, FX_LOWHIGH, FX_EMULSION, FX_DUB, FX_VARIVERB };

static inline float fx_hz(float c) { return 20.0f * f_exp2(9.9657843f * c); }   /* Studio's 0..1 cutoff: 20 Hz .. 20 kHz */
static inline float fx_pole(float hz, float rate) { return 1.0f - f_exp2(-9.0647202f * hz / rate); }   /* a one-pole's step */

/* ================================================================ DRIVE: crushers and distortions =============== */
static struct { float u1[2], hl[2], ph, tz[2], s1[2], s2[2]; } XD_[FX_WHO];
#define XD XD_[FX_AT]
static inline float fx_quant(float v, float q, float iq)  /* to the nearest step of q (|v| under 2) */
{
  v = f_clamp(v, -2.0f, 2.0f) * iq;
  return (float)((int32_t)(v + 65536.5f) - 65536) * q;
}
/* first-order anti-aliased shapers (Parker, Esqueda, Bilbao 2016): the antiderivative's slope between two inputs */
static inline float fx_clipF(float u) { float a = u < 0 ? -u : u; return a <= 1.0f ? 0.5f * u * u : a - 0.5f; }
static inline float fx_hard(float u, float u1)
{
  float au = u < 0 ? -u : u, a1 = u1 < 0 ? -u1 : u1, d = u - u1;
  if (au <= 1.0f && a1 <= 1.0f) return 0.5f * (u + u1);
  if (u >= 1.0f && u1 >= 1.0f) return 1.0f;
  if (u <= -1.0f && u1 <= -1.0f) return -1.0f;
  if (d < 1e-4f && d > -1e-4f) return f_clamp(0.5f * (u + u1), -1.0f, 1.0f);
  return (fx_clipF(u) - fx_clipF(u1)) / d;
}
static inline float fx_cubF(float u) { float a = u < 0 ? -u : u; if (a <= 1.0f) { float u2 = u * u; return u2 * (0.5f - u2 * (1.0f / 12.0f)); } return (2.0f / 3.0f) * a - 0.25f; }
static inline float fx_soft(float u, float u1)             /* u - u^3/3, flat past 1 (2/3 there) */
{
  float d = u - u1;
  if (u >= 1.0f && u1 >= 1.0f) return 2.0f / 3.0f;
  if (u <= -1.0f && u1 <= -1.0f) return -2.0f / 3.0f;
  if (d < 1e-4f && d > -1e-4f) { float m = f_clamp(0.5f * (u + u1), -1.0f, 1.0f); return m - m * m * m * (1.0f / 3.0f); }
  return (fx_cubF(u) - fx_cubF(u1)) / d;
}
static void fxdr_run(const fx_proc *p, float *l, float *r)
{
  int k = p->kind, lp = k != FX_CRUSH_HP;
  float x = p->x, y = p->y, z = p->z, m = p->g0 * p->s0, dm = (p->gate * p->sw - m) * (1.0f / AG_SUB);
  svfc c;
  if (k == FX_CRUSH_HP) svf_set(&c, fx_hz(0.0995f + 0.64f * y), 0.707f + 1.5f * y);
  else svf_set(&c, fx_hz(0.29f + 0.71f * y), 0.707f + 1.5f * (1.0f - y));
  if (k == FX_CRUSH_LP || k == FX_CRUSH_HP) {
    float q = f_exp2(1.0f - (16.0f - 12.5f * x)), iq = 1.0f / q;
    float dph = 1.0f / (1.0f + 23.0f * x * x + 24.0f * z * z);
    for (int i = 0; i < AG_SUB; i++) {
      float a = l[i], b = r[i], v1, v2, wa, wb;
      XD.ph += dph;
      if (XD.ph >= 1.0f) { XD.ph -= 1.0f; XD.hl[0] = fx_quant(a, q, iq); XD.hl[1] = fx_quant(b, q, iq); }
      SVF_STEP(XD.s1[0], XD.s2[0], c.a1, c.a2, c.a3, XD.hl[0], v1, v2); wa = lp ? v2 : XD.hl[0] - c.k * v1 - v2;
      SVF_STEP(XD.s1[1], XD.s2[1], c.a1, c.a2, c.a3, XD.hl[1], v1, v2); wb = lp ? v2 : XD.hl[1] - c.k * v1 - v2;
      m += dm; l[i] = a + (wa - a) * m; r[i] = b + (wb - b) * m;
    }
  } else {
    int hard = k == FX_HARD;
    float G = f_exp2((hard ? 5.5f : 4.5f) * x);
    float T = hard ? 0.85f / f_sqrt(1.0f + 0.7f * (G - 1.0f)) : 1.0f / f_sqrt(1.0f + 0.45f * (G - 1.0f));   /* the level trimmed */
    if (T < (hard ? 0.38f : 0.55f)) T = hard ? 0.38f : 0.55f;   /* as the drive rises: about as loud, 0..1 LU over, all the way */
    float tc = fx_pole(20.0f * f_exp2(5.0f * z), SR), off = hard ? 0.1f : 0.0f;
    for (int i = 0; i < AG_SUB; i++) {
      float a = l[i], b = r[i], v1, v2, ua, ub, wa, wb;
      XD.tz[0] += (a - XD.tz[0]) * tc; XD.tz[1] += (b - XD.tz[1]) * tc;
      ua = (a - XD.tz[0]) * G + off; ub = (b - XD.tz[1]) * G + off;
      wa = hard ? fx_hard(ua, XD.u1[0]) - off : fx_soft(ua, XD.u1[0]);
      wb = hard ? fx_hard(ub, XD.u1[1]) - off : fx_soft(ub, XD.u1[1]);
      XD.u1[0] = ua; XD.u1[1] = ub;
      wa *= T; wb *= T;
      SVF_STEP(XD.s1[0], XD.s2[0], c.a1, c.a2, c.a3, wa, v1, v2); wa = v2;
      SVF_STEP(XD.s1[1], XD.s2[1], c.a1, c.a2, c.a3, wb, v1, v2); wb = v2;
      m += dm; l[i] = a + (wa - a) * m; r[i] = b + (wb - b) * m;
    }
  }
  XD.s1[0] = snap0(XD.s1[0]); XD.s1[1] = snap0(XD.s1[1]); XD.s2[0] = snap0(XD.s2[0]); XD.s2[1] = snap0(XD.s2[1]);
  XD.tz[0] = snap0(XD.tz[0]); XD.tz[1] = snap0(XD.tz[1]);
}

/* ================================================================ FILTER: low, high, low & high, wobble ========== */
static struct { float a1[2], a2[2], b1[2], b2[2], ph, in[2]; int lo, hi; } XF_[FX_WHO];   /* (LOW & HIGH: which stages run) */
#define XF XF_[FX_AT]
static inline float fx_cub(float u) { return u >= 1.0f ? 2.0f / 3.0f : u <= -1.0f ? -2.0f / 3.0f : u - u * u * u * (1.0f / 3.0f); }
static const float FX_WRATE[8] = { 0.25f, 0.5f, 1.0f, 2.0f, 3.0f, 4.0f, 6.0f, 8.0f };   /* wobbles a beat */
static void fxfl_run(const fx_proc *p, float *l, float *r)
{
  int k = p->kind, two = k == FX_LOWHIGH, hp = k == FX_HIGHPASS;
  float x = p->x, y = p->y, z = p->z, m = p->g0 * p->s0, dm = (p->gate * p->sw - m) * (1.0f / AG_SUB);
  float q = 0.75f + 4.25f * y, c;
  svfc A, B;
  if (k == FX_WOBBLE) {
    XF.ph += FX_WRATE[(int)(f_clamp(y, 0.0f, 1.0f) * 7.99f)] * (float)AG_SUB / beat_len;
    if (XF.ph >= 1.0f) XF.ph -= (float)(int)XF.ph;
    c = 0.224f + 0.34f * x + (0.12f + 0.2f * z) * fsin(XF.ph);
    q = 2.2f;
    svf_set(&A, fx_hz(c), q);
  } else if (two) {                                        /* Studio's XY filter: 0.0856 + 0.9 X, the middle open */
    c = 0.0856f + 0.9f * x;
    float qe = 0.707f + (q - 0.707f) * f_clamp((c < 0.5f ? 0.5f - c : c - 0.5f) * 6.0f, 0.0f, 1.0f);
    if (c < 0.5f) { svf_set(&A, 20000.0f * f_exp2(-19.0f * (0.5f - c)), qe); svf_set(&B, 10.0f, 0.707f); }
    else { svf_set(&A, 20000.0f, 0.707f); svf_set(&B, 20.0f * f_exp2(19.2f * (c - 0.5f)), qe); }
    q = qe;
    /* each stage runs only on its own side (and near the middle, both): the other is open there. A stage that starts
       again starts as if it had run open: the low-pass at the input, the high-pass at rest */
    int lo = c < 0.53f, hi = c > 0.47f;
    if (lo && !XF.lo) { XF.a1[0] = XF.a1[1] = 0.0f; XF.a2[0] = XF.in[0]; XF.a2[1] = XF.in[1]; }
    if (hi && !XF.hi) { XF.b1[0] = XF.b1[1] = XF.b2[0] = XF.b2[1] = 0.0f; }
    XF.lo = lo; XF.hi = hi;
  } else {
    svf_set(&A, fx_hz(hp ? 0.268f + 0.69f * x : 0.268f + 0.64f * x), q);
  }
  float pre = 1.0f / (1.0f + 0.12f * (q - 0.707f)), dz = z * (k == FX_WOBBLE ? 0.0f : 1.0f);
  int sa = !two || XF.lo, sb = two && XF.hi;
  for (int i = 0; i < AG_SUB; i++) {
    float a = l[i], b = r[i], ia = a, ib = b, v1, v2, wa, wb;
    if (dz > 0.0f) { ia += dz * (0.9f * fx_cub(1.5f * a) - a); ib += dz * (0.9f * fx_cub(1.5f * b) - b); }   /* (DRIVE) */
    ia *= pre; ib *= pre;
    wa = ia; wb = ib;
    if (sa) {
      SVF_STEP(XF.a1[0], XF.a2[0], A.a1, A.a2, A.a3, ia, v1, v2); wa = hp ? ia - A.k * v1 - v2 : v2;
      SVF_STEP(XF.a1[1], XF.a2[1], A.a1, A.a2, A.a3, ib, v1, v2); wb = hp ? ib - A.k * v1 - v2 : v2;
    }
    if (sb) {
      float wa2 = wa, wb2 = wb;
      SVF_STEP(XF.b1[0], XF.b2[0], B.a1, B.a2, B.a3, wa2, v1, v2); wa = wa2 - B.k * v1 - v2;
      SVF_STEP(XF.b1[1], XF.b2[1], B.a1, B.a2, B.a3, wb2, v1, v2); wb = wb2 - B.k * v1 - v2;
    }
    XF.in[0] = ia; XF.in[1] = ib;
    m += dm; l[i] = a + (wa - a) * m; r[i] = b + (wb - b) * m;
  }
  for (int j = 0; j < 2; j++) { XF.a1[j] = snap0(XF.a1[j]); XF.a2[j] = snap0(XF.a2[j]); XF.b1[j] = snap0(XF.b1[j]); XF.b2[j] = snap0(XF.b2[j]); }
}

/* ================================================================ MOD: Emulsion's chorus, the Wobbler's wow ====== */
static float fxm_buf_[FX_WHO][2][FXM_N] AG_BIG;
static int fxm_w_[FX_WHO];
#define fxm_buf fxm_buf_[FX_AT]
#define fxm_w fxm_w_[FX_AT]
static struct { float pa, pb, ph, dA[2], dB[2], dV[2], wand, wv, tl[4], ol[2], dip_t, dip_T; uint32_t rnd; } XM_[FX_WHO];
#define XM XM_[FX_AT]
static inline float fxm_read(const float *bf, int w, float d)
{
  float rp = (float)(w + FXM_N) - d; int i0 = (int)rp; float fr = rp - (float)i0;
  float a = bf[i0 & (FXM_N - 1)];
  return a + (bf[(i0 + 1) & (FXM_N - 1)] - a) * fr;
}
static void fxmd_run(const fx_proc *p, float *l, float *r)
{
  float x = p->x, y = p->y, z = p->z, m = p->g0 * p->s0, dm = (p->gate * p->sw - m) * (1.0f / AG_SUB);
  float gd = p->kind == FX_EMULSION ? 1.0f + 1.2f * y : 1.0f + 1.5f * y, ig = 1.0f / gd;
  float tc = fx_pole(fx_hz(p->kind == FX_EMULSION ? 0.9f - 0.15f * y : 1.0f - 0.29f * y), SR);
  float sub = (float)AG_SUB * ISR;
  int w = fxm_w;
  /* the tape wanders a little with VINTAGE (a smoothed random walk, both kinds) */
  XM.wv += (noise(&XM.rnd) - XM.wv) * 0.02f; XM.wand += (XM.wv - XM.wand) * 0.05f;
  float wander = XM.wand * 0.0004f * y * SR;
  if (p->kind == FX_EMULSION) {
    float fA = 0.18f + 1.1f * x + 0.4f * z, fB = 0.27f + 1.6f * x + 0.4f * z;
    float dA = (0.0008f + 0.0032f * x + 0.002f * z) * SR, dB = (0.0005f + 0.0022f * x + 0.0015f * z) * SR;
    XM.pa += fA * sub; if (XM.pa >= 1.0f) XM.pa -= 1.0f;
    XM.pb += fB * sub; if (XM.pb >= 1.0f) XM.pb -= 1.0f;
    float e[4] = { 0.025f * SR + dA * fsin(XM.pa) + wander, 0.025f * SR + dA * fsin(XM.pa + 0.25f) + wander,
                   0.007f * SR + dB * fsin(XM.pb) - wander, 0.007f * SR + dB * fsin(XM.pb + 0.25f) - wander };
    float d[4] = { XM.dA[0], XM.dA[1], XM.dB[0], XM.dB[1] }, dd[4];
    for (int j = 0; j < 4; j++) dd[j] = (e[j] - d[j]) * (1.0f / AG_SUB);
    XM.dA[0] = e[0]; XM.dA[1] = e[1]; XM.dB[0] = e[2]; XM.dB[1] = e[3];
    for (int i = 0; i < AG_SUB; i++) {
      float a = l[i], b = r[i];
      fxm_buf[0][w] = a; fxm_buf[1][w] = b;
      for (int j = 0; j < 4; j++) d[j] += dd[j];
      float t0 = fxm_read(fxm_buf[0], w, d[0]), t1 = fxm_read(fxm_buf[1], w, d[1]);
      float t2 = fxm_read(fxm_buf[0], w, d[2]), t3 = fxm_read(fxm_buf[1], w, d[3]);
      XM.tl[0] += (t0 - XM.tl[0]) * tc; XM.tl[1] += (t1 - XM.tl[1]) * tc; XM.tl[2] += (t2 - XM.tl[2]) * tc; XM.tl[3] += (t3 - XM.tl[3]) * tc;
      float wa = f_tanh((a + 0.45f * (XM.tl[0] + XM.tl[2])) * 0.85f * gd) * ig;
      float wb = f_tanh((b + 0.45f * (XM.tl[1] + XM.tl[3])) * 0.85f * gd) * ig;
      w = (w + 1) & (FXM_N - 1);
      m += dm; l[i] = a + (wa - a) * m; r[i] = b + (wb - b) * m;
    }
  } else {
    /* now and then (Z: STOPS) the tape dips and catches up: its speed 1 - a sin(2 pi t / T), so the lag comes back */
    if (XM.dip_t >= XM.dip_T && noise(&XM.rnd) * 0.5f + 0.5f < (0.08f + 0.5f * z) * (float)AG_SUB / beat_len) { XM.dip_t = 0; XM.dip_T = 0.22f; }
    float lag = 0;
    if (XM.dip_t < XM.dip_T) { float t = XM.dip_t / XM.dip_T; lag = 0.85f * XM.dip_T * (1.0f / 6.2831853f) * (1.0f - fsin(t + 0.25f)) * SR; XM.dip_t += sub; }
    float f = 0.35f + 2.4f * x, dv = (0.0012f + 0.0048f * x) * SR;
    XM.ph += f * sub; if (XM.ph >= 1.0f) XM.ph -= 1.0f;
    float e0 = 0.014f * SR + dv * fsin(XM.ph) + lag + wander, e1 = 0.014f * SR + dv * fsin(XM.ph + 0.08f) + lag + wander;
    float d0 = XM.dV[0], d1 = XM.dV[1], dd0 = (e0 - d0) * (1.0f / AG_SUB), dd1 = (e1 - d1) * (1.0f / AG_SUB);
    XM.dV[0] = e0; XM.dV[1] = e1;
    for (int i = 0; i < AG_SUB; i++) {
      float a = l[i], b = r[i];
      fxm_buf[0][w] = a; fxm_buf[1][w] = b;
      d0 += dd0; d1 += dd1;
      float t0 = fxm_read(fxm_buf[0], w, d0), t1 = fxm_read(fxm_buf[1], w, d1);
      XM.ol[0] += (t0 - XM.ol[0]) * tc; XM.ol[1] += (t1 - XM.ol[1]) * tc;
      float wa = f_tanh(XM.ol[0] * gd) * ig, wb = f_tanh(XM.ol[1] * gd) * ig;
      w = (w + 1) & (FXM_N - 1);
      m += dm; l[i] = a + (wa - a) * m; r[i] = b + (wb - b) * m;
    }
  }
  fxm_w = w;
  for (int j = 0; j < 4; j++) XM.tl[j] = snap0(XM.tl[j]);
  XM.ol[0] = snap0(XM.ol[0]); XM.ol[1] = snap0(XM.ol[1]);
}

#ifdef AG_FX_LINE
/* (AG_FX_LINE, ag_prm.fx_line: the native apps) A delay that starts empty has nothing to say for as long as it is, and then
   the sound arrives in it all at once: a click, 14 ms after WOBBLER comes on and 25 ms after EMULSION. So the line hears
   what the effect would while neither is on. */
static void fxmd_listen(const float *l, const float *r)
{
  int w = fxm_w;
  for (int i = 0; i < AG_SUB; i++) { fxm_buf[0][w] = l[i]; fxm_buf[1][w] = r[i]; w = (w + 1) & (FXM_N - 1); }
  fxm_w = w;
}
#endif

/* ================================================================ DELAY: dub, fragments, strange dream =========== */
static int16_t fxd_buf_[FX_WHO][2][AG_FXD_N] AG_BIG;
static int16_t fxt_buf_[FX_WHO][FXT_N] AG_BIG;
#define fxd_buf fxd_buf_[FX_AT]
#define fxt_buf fxt_buf_[FX_AT]
enum { TP_LIVE, TP_REPEAT, TP_STOP, TP_REVERSE };
static struct {
  int w, clean;                                            /* the lines' write place; nothing in them since they were cleared */
  float tme, z[2], prev[2], hp[2], lp[2], tone[2], s1[2], s2[2];
  /* the tape */
  int tw, mode, nmode, rs, rlen, rpos, left, cyc;
  float fade, lag, speed, dspeed;
  uint32_t rnd;
} XL_[FX_WHO];
#define XL XL_[FX_AT]
static const float FX_DUBT[8] = { 0.125f, 0.16666667f, 0.25f, 0.33333333f, 0.375f, 0.5f, 0.66666667f, 0.75f };   /* beats */
static const float FX_FRAGS[4] = { 1.0f, 0.5f, 0.25f, 0.125f }, FX_FRAGT[4] = { 0.5f, 0.33333333f, 0.25f, 0.16666667f };
static const float FX_DREAMP[5] = { 2.0f, 1.5f, 1.0f, 0.75f, 0.5f };
static float fxt_at(float back)                            /* the tape, back samples behind its write place */
{
  float rp = (float)(XL.tw + FXT_N - 1) - back; int i0 = (int)rp; float fr = rp - (float)i0;
  float a = (float)fxt_buf[i0 & (FXT_N - 1)];
  return (a + ((float)fxt_buf[(i0 + 1) & (FXT_N - 1)] - a) * fr) * (1.0f / DLSC);
}
static void fxt_mode(int mode, int len)                    /* the tape's next mode (it fades out first, then in) */
{
  XL.nmode = mode;
  if (mode == TP_REPEAT) { XL.rlen = len < 64 ? 64 : len > FXT_N - 64 ? FXT_N - 64 : len; }
  else if (mode == TP_STOP) { XL.dspeed = 1.0f / (float)(len < 64 ? 64 : len); }
}
static float fxt_run(float in)                             /* one half-rate sample through the tape */
{
  float o;
  fxt_buf[XL.tw] = q16(in, DLSC); XL.tw = (XL.tw + 1) & (FXT_N - 1);
  if (XL.nmode != XL.mode) {
    XL.fade -= 1.0f / 24.0f;
    if (XL.fade <= 0.0f) {
      XL.fade = 0.0f; XL.mode = XL.nmode;
      if (XL.mode == TP_REPEAT) { XL.rs = (XL.tw - XL.rlen + FXT_N) & (FXT_N - 1); XL.rpos = 0; }
      XL.lag = 0; XL.speed = 1.0f;
    }
  } else if (XL.fade < 1.0f) { XL.fade += 1.0f / 24.0f; if (XL.fade > 1.0f) XL.fade = 1.0f; }
  switch (XL.mode) {
  case TP_REPEAT: {
    float e = (float)(XL.rpos < XL.rlen - XL.rpos ? XL.rpos : XL.rlen - XL.rpos) * (1.0f / 16.0f);
    o = (float)fxt_buf[(XL.rs + XL.rpos) & (FXT_N - 1)] * (1.0f / DLSC) * (e < 1.0f ? e : 1.0f);
    if (++XL.rpos >= XL.rlen) XL.rpos = 0;
    break; }
  case TP_STOP:
    XL.lag += 1.0f - XL.speed; XL.speed -= XL.dspeed; if (XL.speed < 0.0f) XL.speed = 0.0f;
    if (XL.lag > (float)(FXT_N - 8)) { XL.lag = (float)(FXT_N - 8); XL.speed = 0.0f; }
    o = fxt_at(XL.lag) * (XL.speed * 3.0f < 1.0f ? XL.speed * 3.0f : 1.0f);
    break;
  case TP_REVERSE:
    XL.lag += 2.0f;
    if (XL.lag > (float)(FXT_N - 8)) { XL.lag = (float)(FXT_N - 8); if (XL.nmode == TP_REVERSE) XL.nmode = TP_LIVE; }
    o = fxt_at(XL.lag);
    break;
  default:
    o = in;
  }
  return o * XL.fade;
}
static float fx_rand(void) { return noise(&XL.rnd) * 0.5f + 0.5f; }   /* 0..1 */
static void fxdl_run(const fx_proc *p, float *l, float *r)
{
  int k = p->kind, dub = k == FX_DUB, frag = k == FX_FRAGMENTS;
  float x = p->x, y = p->y, z = p->z, hr = 0.5f * SR, bl2 = 0.5f * beat_len;   /* (half rate: a beat in its samples) */
  float g = p->g0, dg = (p->gate - g) * (1.0f / (AG_SUB / 2)), wt = p->w0, dw = (p->wet - wt) * (1.0f / (AG_SUB / 2));
  float T, fb, xfb, slew, hpc, lpc, toc, inl;
  svfc c;
  int yi;
  if (dub) {
    yi = (int)(f_clamp(y, 0.0f, 1.0f) * 7.99f);
    T = FX_DUBT[yi] * bl2;
    fb = 0.132f + 0.40f * p->wet + 0.38f * z; xfb = 0.332f; slew = 0.0016f;
    hpc = fx_pole(188.0f, hr); lpc = fx_pole(fx_hz(0.592f + 0.21f * x), hr); toc = 1.0f; inl = 1.0f;
    svf_set(&c, fx_hz(0.268f + 0.39f * x) * 2.0f, 0.9f + 2.6f * y);   /* (the filter runs at half rate: its frequency twice) */
  } else if (frag) {
    yi = (int)(f_clamp(y, 0.0f, 1.0f) * 3.99f);
    T = FX_FRAGT[yi] * bl2;
    fb = 0.641f; xfb = 0.292f; slew = 0.0008f;
    hpc = fx_pole(113.0f, hr); lpc = fx_pole(2000.0f, hr); toc = fx_pole(fx_hz(0.6f + 0.4f * x), hr); inl = 0.45f;   /* (-6.87 dB) */
    svf_set(&c, fx_hz(0.413f + 0.47f * x) * 2.0f, 1.3f);
  } else {
    yi = (int)(f_clamp(y, 0.0f, 1.0f) * 4.99f);
    T = 0.375f * bl2;
    fb = 0.46f * p->wet + 0.35f * z; xfb = 0.25f; slew = 0.0002f;
    hpc = fx_pole(260.0f, hr); lpc = fx_pole(2100.0f, hr); toc = 1.0f; inl = 1.0f;
    svf_set(&c, f_clamp(fx_hz(0.321f + 0.75f * x), 20.0f, 9500.0f) * 2.0f, 1.2f + 1.8f * (1.0f - y));
  }
  if (fb > 0.95f) fb = 0.95f;
  while (T > (float)(AG_FXD_N - 8)) T *= 0.5f;
  /* the tape's plan for this sub-block: FRAGMENTS rolls dice each step, STRANGE DREAM stops once a cycle */
  if (frag) {
    if (XL.left <= 0) {
      int step = (int)(FX_FRAGS[yi] * bl2);
      float d = fx_rand(), pr = 0.3f + 0.35f * z, ps = 0.2f + 0.15f * z;
      XL.left = step;
      if (d < pr) fxt_mode(TP_REPEAT, step >> (1 + (int)(fx_rand() * 1.99f)));
      else if (d < pr + ps) { if (fx_rand() < 0.4f) fxt_mode(TP_REVERSE, 0); else fxt_mode(TP_STOP, (int)((float)step * 0.8f)); }
      else fxt_mode(TP_LIVE, 0);
    }
    XL.left -= AG_SUB / 2;
  } else if (!dub) {
    int per = (int)(FX_DREAMP[yi] * bl2), half = per >> 1;
    if (XL.cyc >= per) XL.cyc = 0;
    if (XL.cyc == 0) fxt_mode(TP_LIVE, 0);
    else if (XL.cyc >= half && XL.cyc - AG_SUB / 2 < half) {
      if (fx_rand() < 0.2f) fxt_mode(TP_REVERSE, 0); else fxt_mode(TP_STOP, (int)((float)half * (0.9f - 0.5f * y)));
    }
    XL.cyc += AG_SUB / 2;
  }
  int w = XL.w, clean = XL.clean;
  if (XL.tme < 0.0f) XL.tme = T;
  float tme = XL.tme, z0 = XL.z[0], z1 = XL.z[1], pl = XL.prev[0], pr = XL.prev[1];
  for (int j = 0; j < AG_SUB / 2; j++) {
    int kk = 2 * j;
    float il = 0.25f * z0 + 0.5f * l[kk] + 0.25f * l[kk + 1], ir = 0.25f * z1 + 0.5f * r[kk] + 0.25f * r[kk + 1], v1, v2;
    z0 = l[kk + 1]; z1 = r[kk + 1];
    g += dg; wt += dw;
    float gin = frag ? inl : inl * g;
    il *= gin; ir *= gin;
    if (dub) {                                             /* a resonant high-pass, driven a little (inputDrive 0.4) */
      il = f_tanh(il * 1.6f) * 0.625f; ir = f_tanh(ir * 1.6f) * 0.625f;
      SVF_STEP(XL.s1[0], XL.s2[0], c.a1, c.a2, c.a3, il, v1, v2); il = il - c.k * v1 - v2;
      SVF_STEP(XL.s1[1], XL.s2[1], c.a1, c.a2, c.a3, ir, v1, v2); ir = ir - c.k * v1 - v2;
    } else {                                               /* the tape (one channel), then a low-pass */
      float mm = fxt_run(0.5f * (il + ir));
      SVF_STEP(XL.s1[0], XL.s2[0], c.a1, c.a2, c.a3, mm, v1, v2); il = ir = v2;
    }
    tme += (T - tme) * slew;
    float rp = (float)(w + AG_FXD_N) - tme; int i0 = (int)rp; float fr = rp - (float)i0;
    if (i0 >= AG_FXD_N) i0 -= AG_FXD_N;
    int i1 = i0 + 1; if (i1 >= AG_FXD_N) i1 = 0;
    float dlv = ((float)fxd_buf[0][i0] + (float)(fxd_buf[0][i1] - fxd_buf[0][i0]) * fr) * (1.0f / DLSC);
    float drv = ((float)fxd_buf[1][i0] + (float)(fxd_buf[1][i1] - fxd_buf[1][i0]) * fr) * (1.0f / DLSC);
    XL.hp[0] += (dlv - XL.hp[0]) * hpc; XL.hp[1] += (drv - XL.hp[1]) * hpc;     /* the repeats: lows and highs off each time */
    XL.lp[0] += (dlv - XL.hp[0] - XL.lp[0]) * lpc; XL.lp[1] += (drv - XL.hp[1] - XL.lp[1]) * lpc;
    float fl = XL.lp[0], fr2 = XL.lp[1];
    int16_t ql = q16(il + f_tanh(fb * ((1.0f - xfb) * fl + xfb * fr2)), DLSC), qr = q16(ir + f_tanh(fb * ((1.0f - xfb) * fr2 + xfb * fl)), DLSC);
    fxd_buf[0][w] = ql; fxd_buf[1][w] = qr; if (++w >= AG_FXD_N) w = 0;
    if (ql | qr) clean = 0;
    XL.tone[0] += (dlv - XL.tone[0]) * toc; XL.tone[1] += (drv - XL.tone[1]) * toc;
    float el = XL.tone[0] * wt, er = XL.tone[1] * wt;
    l[kk] += 0.5f * (pl + el); r[kk] += 0.5f * (pr + er); l[kk + 1] += el; r[kk + 1] += er;
    pl = el; pr = er;
  }
  XL.w = w; XL.clean = clean; XL.tme = tme; XL.z[0] = z0; XL.z[1] = z1; XL.prev[0] = pl; XL.prev[1] = pr;
  for (int j = 0; j < 2; j++) { XL.hp[j] = snap0(XL.hp[j]); XL.lp[j] = snap0(XL.lp[j]); XL.tone[j] = snap0(XL.tone[j]); XL.s1[j] = snap0(XL.s1[j]); XL.s2[j] = snap0(XL.s2[j]); }
}

/* ================================================================ ROOM: Variverb, the engine's room opened ======= */
static float fxv_hold_[FX_WHO], fxv_hw_[FX_WHO];
#define fxv_hold fxv_hold_[FX_AT]
#define fxv_hw fxv_hw_[FX_AT]
                                                       /* s left of the hold after a lift; how much the room is Variverb's */

/* ================================================================ the plan, a block; the touch, a sub-block ====== */
static void fx_reset(int f)                                /* a processor starting from silence, or an insert's new recipe */
{
  if (f == FXF_DRIVE) memset(&XD, 0, sizeof XD);
  else if (f == FXF_FILTER) { memset(&XF, 0, sizeof XF); XF.ph = 0.25f; XF.lo = XF.hi = 1; }   /* (a wobble starts open) */
  else if (f == FXF_MOD) {
    uint32_t s = XM.rnd;
#ifdef AG_FX_LINE
    if (!ag_prm.fx_line)
#endif
    memset(fxm_buf, 0, sizeof fxm_buf);
    memset(&XM, 0, sizeof XM); XM.rnd = s ? s : 0x2545F491u;
    XM.dA[0] = XM.dA[1] = 0.025f * SR; XM.dB[0] = XM.dB[1] = 0.007f * SR; XM.dV[0] = XM.dV[1] = 0.014f * SR; XM.dip_T = 0.22f; XM.dip_t = 1.0f;
#ifdef AG_FX_LINE
    if (ag_prm.fx_line) for (int c = 0; c < 2; c++) {      /* (and its tone's filters where they would be by now) */
      XM.tl[c] = fxm_read(fxm_buf[c], fxm_w, XM.dA[c]); XM.tl[2 + c] = fxm_read(fxm_buf[c], fxm_w, XM.dB[c]); XM.ol[c] = fxm_read(fxm_buf[c], fxm_w, XM.dV[c]);
    }
#endif
  } else if (f == FXF_DELAY) {
    uint32_t s = XL.rnd;
    int clean = XL.clean;
    if (!clean) { memset(fxd_buf, 0, sizeof fxd_buf); memset(fxt_buf, 0, sizeof fxt_buf); }
    memset(&XL, 0, sizeof XL); XL.rnd = s ? s : 0x9E3779B9u; XL.clean = 1;
    XL.mode = XL.nmode = TP_LIVE; XL.fade = 1.0f; XL.speed = 1.0f; XL.tme = -1.0f;   /* (the time: the recipe's own, at once) */
  }
}

/* Whom a slot's effect works on. */
static inline int fx_to(int slot)
{
#ifdef AG_FX_TO
  const int t = ag_prm.fx_to[slot];
  return t < 0 || t > AG_TRACKS ? 0 : t;
#else
  (void)slot; return 0;
#endif
}
#ifdef AG_FX_TO
/* A player has anything to do with the FX pad: a slot is given to it, or an effect that was still rings there. */
static int fx_on_player(int track)
{
  for (int i = 0; i < AG_FX_SLOTS; i++) if (fx_to(i) == track + 1) return 1;
  for (int f = 0; f < FXF_N; f++) if (FP_[track + 1][f].live) return 1;
  return 0;
}
#endif

static void fx_plan_one(void);
static void fx_plan(void)                                  /* each block: who has each processor; the macros glide */
{
  for (int i = 0; i < AG_FX_SLOTS; i++) {
    int en = fx_touch_on[i] || fx_tap[i] || ag_prm.fx[i].latch;
    if (en && !fx_en[i]) fx_when[i] = ++fx_clock;
    fx_en[i] = en; fx_tap[i] = 0;
  }
#ifdef AG_FX_TO
  for (fx_who = FX_WHO - 1; fx_who > 0; fx_who--) {   /* (and then 0) */
    if (fx_on_player(fx_who - 1)) fx_plan_one(); else fxm_heard[fx_who] = 0;
  }
#endif
  fx_plan_one();
}
static void fx_plan_one(void)
{
  for (int f = 0; f < FXF_N; f++) {
    fx_proc *p = &FP[f];
    int best = -1;
    for (int i = 0; i < AG_FX_SLOTS; i++)
      if (fx_en[i] && fx_to(i) == FX_AT && FXR[fx_kind(ag_prm.fx[i].kind)].fam == f && (best < 0 || fx_when[i] > fx_when[best])) best = i;
    p->on = best >= 0;
#if defined(AG_FX_TO) && defined(AG_FX_LINE)
    if (f == FXF_MOD && FX_AT && ag_prm.fx_line && !p->live && (float)fxm_heard[FX_AT] < 0.03f * SR) p->on = 0;   /* (its line fills first) */
#endif
    if (best < 0) { p->owner = -1; continue; }
    const ag_fx_slot *s = &ag_prm.fx[best];
    int k = fx_kind(s->kind);
    float tx = f_clamp(s->x, 0.0f, 1.0f), ty = f_clamp(s->y, 0.0f, 1.0f), tz = f_clamp(s->z, 0.0f, 1.0f);
    float pr = fx_press[best] > s->press ? fx_press[best] : s->press;   /* (a key's: none; a pad's finger: its own) */
    tz += f_clamp(pr, 0.0f, 1.0f) * (1.0f - tz);
    if (!p->live) {                                        /* from silence: its own recipe and macros at once */
      p->kind = k; p->next = -1; p->sw = p->s0 = 1.0f;
      p->x = tx; p->y = ty; p->z = tz;
      fx_reset(f);
    } else if (k != p->kind) {
      if (f == FXF_DELAY || f == FXF_ROOM) { p->kind = k; p->next = -1; XL.nmode = TP_LIVE; XL.left = 0; XL.cyc = 0; }   /* a send: at once */
      else p->next = k;                                    /* an insert: out, change, in */
    } else p->next = -1;
    if (p->owner != best && (f == FXF_DELAY)) { XL.left = 0; XL.cyc = 0; }   /* a new touch starts the tape's dice afresh */
    p->owner = p->last = best;
    p->x += (tx - p->x) * BLK_GLIDE; p->y += (ty - p->y) * BLK_GLIDE; p->z += (tz - p->z) * BLK_GLIDE;   /* (ag_engine.c) */
  }
}

static void fx_tick(void)                                  /* each sub-block: the touches open and close */
{
  const float dt = (float)AG_SUB * ISR;
  for (int f = 0; f < FXF_N; f++) {
    fx_proc *p = &FP[f];
    const fx_recipe *R = &FXR[p->kind];
    p->g0 = p->gate; p->w0 = p->wet; p->s0 = p->sw;
    float t = p->on ? 1.0f : 0.0f, tm = p->on ? R->att : R->rel;
    float st = dt / (tm > dt ? tm : dt);
    if (p->gate < t) { p->gate += st; if (p->gate > t) p->gate = t; }
    else if (p->gate > t) { p->gate -= st; if (p->gate < t) p->gate = t; }
    if (R->tail > 0.0f && f == FXF_DELAY) {
      if (p->on) { p->wet += dt / (R->watt > dt ? R->watt : dt); if (p->wet > 1.0f) p->wet = 1.0f; }
      else { p->wet -= dt / R->tail; if (p->wet < 0.0f) p->wet = 0.0f; }
    }
#ifdef AG_FX_LINE
    if (ag_prm.fx_line && p->next >= 0) {                  /* (the old recipe is heard until it is out, a sub-block's end:
                                                              the new one comes in the sub-block after) */
      if (p->sw <= 0.0f) { p->kind = p->next; p->next = -1; fx_reset(f); }
      else { p->sw -= dt * 125.0f; if (p->sw < 0.0f) p->sw = 0.0f; }
    } else
#endif
    if (p->next >= 0) {
      p->sw -= dt * 125.0f;                                /* (8 ms) */
      if (p->sw <= 0.0f) { p->sw = 0.0f; p->kind = p->next; p->next = -1; fx_reset(f); }
    } else if (p->sw < 1.0f) { p->sw += dt * 125.0f; if (p->sw > 1.0f) p->sw = 1.0f; }
    if (f == FXF_ROOM) {
      if (p->on) { fxv_hold = R->tail; fxv_hw += dt * 20.0f; if (fxv_hw > 1.0f) fxv_hw = 1.0f; }
      else if (fxv_hold > 0.0f) fxv_hold -= dt;
      else if (fxv_hw > 0.0f) { fxv_hw -= dt * (1.0f / 1.5f); if (fxv_hw < 0.0f) fxv_hw = 0.0f; }
      p->live = p->gate > 0.0f || p->g0 > 0.0f || fxv_hw > 0.0f;
    } else if (f == FXF_DELAY) p->live = p->gate > 0.0f || p->g0 > 0.0f || p->wet > 0.0f || p->w0 > 0.0f;
    else p->live = p->gate > 0.0f || p->g0 > 0.0f;
  }
}

/* Variverb, before the engine's echo and room: what goes into them (sv: the room's input, ev: the echo's). 1: some */
static int fx_room_send(const float *dl, const float *dr, float *sv, float *ev)
{
  const fx_proc *p = &FP[FXF_ROOM];
  if (!(p->gate > 0.0f || p->g0 > 0.0f)) return 0;
  float g = p->g0, dg = (p->gate - g) * (1.0f / AG_SUB), rs = 0.35f + 0.25f * p->x, es = 0.1f + 0.5f * p->z;
  for (int k = 0; k < AG_SUB; k++) {
    g += dg;
    float m = 0.5f * (dl[k] + dr[k]) * g;
    sv[k] += m * rs; ev[k] += m * es;
  }
  return 1;
}
/* (there is one room: where two Variverbs are open, the one that has more of it says how it is) */
static int fx_room_who(void) { int b = 0; for (int i = 1; i < FX_WHO; i++) if (fxv_hw_[i] > fxv_hw_[b]) b = i; return b; }
static float fx_room_g(float g) { const int w = fx_room_who(); const float hw = fxv_hw_[w]; return hw > 0.0f ? g + (0.90f + 0.08f * FP_[w][FXF_ROOM].x - g) * hw : g; }
static float fx_room_dmp(float d) { const int w = fx_room_who(); const float hw = fxv_hw_[w]; return hw > 0.0f ? d + (0.62f - 0.47f * FP_[w][FXF_ROOM].y - d) * hw : d; }

static void fx_sub(float *l, float *r)                     /* the inserts and the delay, a sub-block, in place */
{
  if (FP[FXF_DRIVE].live) fxdr_run(&FP[FXF_DRIVE], l, r);
  if (FP[FXF_FILTER].live) fxfl_run(&FP[FXF_FILTER], l, r);
  if (FP[FXF_MOD].live) fxmd_run(&FP[FXF_MOD], l, r);
#ifdef AG_FX_LINE
  else if (ag_prm.fx_line) fxmd_listen(l, r);
#ifdef AG_FX_TO
  if (fxm_heard[fx_who] < 1 << 20) fxm_heard[fx_who] += AG_SUB;
#endif
#endif
  if (FP[FXF_DELAY].live) fxdl_run(&FP[FXF_DELAY], l, r);
}

static void fx_state(void)                                 /* for the screen: how open each slot's effect is, how much rings */
{
  for (int i = 0; i < AG_FX_SLOTS; i++) {
    float v = 0.0f, t = 0.0f;
    for (int w = 0; w < FX_WHO; w++) for (int f = 0; f < FXF_N; f++) {
      const fx_proc *p = &FP_[w][f];
      if (p->last != i || !p->live) continue;
      const float pv = p->gate * p->sw, pt = f == FXF_DELAY ? p->wet : f == FXF_ROOM ? fxv_hw_[w] : pv;
      if (FX_WHO == 1) { v = pv; t = pt; } else { if (pv > v) v = pv; if (pt > t) t = pt; }   /* (it may still ring where it was) */
    }
    ag_st.fx_lvl[i] = v; ag_st.fx_tail[i] = t;
  }
  int busy = 0;
  for (int w = 0; w < FX_WHO; w++) for (int f = 0; f < FXF_N; f++) if (FP_[w][f].live) busy |= 1 << f;
  ag_st.fx_busy = busy;
}

void ag_fx_off(int hard)
{
  for (int i = 0; i < AG_FX_SLOTS; i++) { fx_touch_on[i] = fx_tap[i] = 0; fx_press[i] = 0; }
  if (!hard) return;
  for (int i = 0; i < AG_FX_SLOTS; i++) fx_en[i] = 0;
  for (int w = 0; w < FX_WHO; w++) {
    for (int f = 0; f < FXF_N; f++) {
      fx_proc *p = &FP_[w][f];
      p->on = p->live = 0; p->owner = p->next = p->last = -1; p->gate = p->g0 = p->wet = p->w0 = 0.0f; p->sw = p->s0 = 1.0f;
    }
    fxv_hold_[w] = fxv_hw_[w] = 0.0f;
    XL_[w].clean = 0;
  }
                                            /* (the delay's lines are cleared when it next starts) */
}

static void fx_init(void)
{
  memset(FP_, 0, sizeof FP_);
  for (int w = 0; w < FX_WHO; w++) for (int f = 0; f < FXF_N; f++) {
    fx_proc *p = &FP_[w][f];
    p->kind = FX_FAM_DEF[f]; p->owner = p->next = p->last = -1; p->sw = p->s0 = 1.0f;
  }
  memset(fx_touch_on, 0, sizeof fx_touch_on); memset(fx_tap, 0, sizeof fx_tap); memset(fx_press, 0, sizeof fx_press); memset(fx_en, 0, sizeof fx_en);
  memset(fx_when, 0, sizeof fx_when); fx_clock = 0;
  memset(fxm_buf_, 0, sizeof fxm_buf_); memset(fxd_buf_, 0, sizeof fxd_buf_); memset(fxt_buf_, 0, sizeof fxt_buf_);
  memset(XD_, 0, sizeof XD_); memset(XF_, 0, sizeof XF_); memset(XM_, 0, sizeof XM_); memset(XL_, 0, sizeof XL_);
  for (int w = 0; w < FX_WHO; w++) { XM_[w].rnd = 0x2545F491u; XL_[w].rnd = 0x9E3779B9u; XL_[w].clean = 1; fxm_w_[w] = 0; fxv_hold_[w] = fxv_hw_[w] = 0.0f; }
  for (int i = 0; i < AG_FX_SLOTS; i++) ag_fx_default(i, &ag_prm.fx[i]);
}
