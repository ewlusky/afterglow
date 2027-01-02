/* AFTERGLOW for the FM-1 – the sound engine: the voices (two oscillators, a filter with drive, two envelopes, an LFO
 * and a matrix that the five dimensions of touch and three macros play), the kits, the sends and the room.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * Single-precision maths only (no `double`, no maths library, no 64-bit integers, no integer division in the audio
 * path), delay memory in 16 bits, echo and room at half the sample rate, and a block in three steps so that two cores
 * can share the voices:
 *
 *   ag_block_begin   one core   the parameters, glided; the voices beyond the limit let go
 *   ag_block_voices  any core   each voice, a control step (32 frames) at a time, into its core's bus
 *   ag_block_end     one core   both busses, the chorus, the echo, the room, the FX pad (ag_fx_dsp.h), the output
 *
 * Between the steps nothing runs beside them, so no value here needs a lock. The maths helpers, the drums, the chorus,
 * the echo and the room come from FINGERPAINT's engine (the same author, MIT), where they were measured on the FM-1. */
#include "ag_engine.h"
#include "ag_wt.h"

void *memset(void *, int, size_t);
void *memcpy(void *, const void *, size_t);

ag_params ag_prm;
#ifdef AG_HUB
float ag_mod[AGM_N];                                  /* the hub's live offsets, 0 is rest (ADR-001 D3) */
uint32_t ag_mod_n;
#endif
ag_state_t ag_st;
volatile int32_t ag_voice_limit = AG_VOICES;
const char *const AG_CAT_NAME[CAT_N] = { "KEYS", "PLUCK", "BASS", "LEAD", "PAD", "FX", "DRUMS" };

#ifndef AG_BIG
#define AG_BIG
#endif

/* ================================================================ maths ========================================= */
typedef union { float f; uint32_t u; } fbits;
static float SR = 44100.0f, ISR = 1.0f / 44100.0f;
static float SIN[1026];
static inline float fsin(float ph)                         /* ph in turns, any value */
{
  ph -= (float)(int)ph; if (ph < 0) ph += 1.0f;
  if (ph >= 1.0f) ph = 0.0f;
  float x = ph * 1024.0f; int i = (int)x;
  return SIN[i] + (SIN[i + 1] - SIN[i]) * (x - (float)i);
}
/* 2^x, right to a millionth near 0 (a one-pole's factor lives there: see FINGERPAINT's note on the decay fault) */
static float f_exp2(float x)
{
  if (x < -100.0f) return 0.0f;
  if (x > 100.0f) x = 100.0f;
  int i = (int)(x + 100.5f) - 100;
  float f = x - (float)i;
  float p = 1.0f + f * (0.69314718f + f * (0.24022651f + f * (0.05550411f + f * (0.00961813f + f * (0.00133336f + f * 0.00015404f)))));
  fbits b; b.u = (uint32_t)(i + 127) << 23;
  return p * b.f;
}
static inline float f_mtof(float n) { return 8.1757989f * f_exp2(n * (1.0f / 12.0f)); }
static inline float f_coef(float s, float rate) { return s <= 0 ? 0.0f : f_exp2(-1.442695f / (s * rate)); }  /* 1/e in s */
static inline float f_abs(float v) { return v < 0 ? -v : v; }
static inline float f_clamp(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static inline float f_tanh(float x) { if (x > 3) return 1; if (x < -3) return -1; float x2 = x * x; return x * (27.0f + x2) / (27.0f + 9.0f * x2); }
static float f_sqrt(float x)
{
  if (x <= 0) return 0;
  fbits c; c.f = x;
  c.u = (c.u >> 1) + 0x1FC00000u;
  float y = c.f;
  y = 0.5f * (y + x / y); y = 0.5f * (y + x / y);
  return y;
}
static inline float snap0(float x) { return (x < 1e-9f && x > -1e-9f) ? 0.0f : x; }
#ifdef AG_PARTS
static float f_log2(float x)                               /* x > 0; right to about a ten-thousandth */
{
  fbits b; b.f = x;
  int e = (int)((b.u >> 23) & 255u) - 127;
  b.u = (b.u & 0x7FFFFFu) | 0x3F800000u;                   /* the mantissa, 1..2 */
  float m = b.f;
  return (float)e - 1.7417939f + (2.8212026f + (-1.4699568f + (0.44717955f - 0.056570851f * m) * m) * m) * m;
}
#endif
static inline float noise(uint32_t *s) { uint32_t x = *s; x ^= x << 13; x ^= x >> 17; x ^= x << 5; *s = x; return (float)(int32_t)x * (1.0f / 2147483648.0f); }
static inline float pblep(float t, float dt)
{
  if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
  if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
  return 0.0f;
}
static inline int16_t q16(float x, float scale)
{
  x *= scale;
  if (x > 32766.0f) x = 32766.0f;
  if (x < -32766.0f) x = -32766.0f;
  return (int16_t)((int)(x + 32768.5f) - 32768);
}
/* FEEL: a strike's level, -R (1 - sqrt strike) dB (FINGERPAINT's law: the pad's light touches come at strikes of 10 to
   40, and SOFT keeps them within 7 dB of the hardest at 20) */
static float strike_gain(float v)
{
  static const float R[3] = { 12.0f, 18.0f, 28.0f };
  int f = ag_prm.feel; if (f < 0 || f > 2) f = 0;
  v = f_clamp(v, 0.0f, 1.0f);
  return f_exp2(-R[f] * (1.0f - f_sqrt(v)) * (1.0f / 6.0206f));
}

/* the filter: a state-variable one in its trapezoidal form */
typedef struct { float k, a1, a2, a3; } svfc;
static void svf_set(svfc *c, float fc, float q)
{
  fc = f_clamp(fc, 10.0f, SR * 0.45f);
  float ph = fc * ISR * 0.5f;                              /* tan(pi fc / sr) as sin / cos */
  float g = fsin(ph) / fsin(ph + 0.25f);
  c->k = 1.0f / (q < 0.3f ? 0.3f : q);
  c->a1 = 1.0f / (1.0f + g * (g + c->k)); c->a2 = g * c->a1; c->a3 = g * c->a2;
}
#define SVF_STEP(i1, i2, A1, A2, A3, in, v1, v2) do { float v3_ = (in) - i2; v1 = (A1) * i1 + (A2) * v3_; v2 = i2 + (A2) * i1 + (A3) * v3_; \
  i1 = 2.0f * v1 - i1; i2 = 2.0f * v2 - i2; } while (0)

/* ================================================================ the sounds ===================================== */
#include "ag_sounds.h"
#ifdef AG_SYNTH_SLOTS
/* The ladder (F_LAD12 .. F_LHP24): four one-pole stages in their trapezoidal form, the fourth fed back to the input with
   no delay (the loop solved, as for the state-variable filter). G: each pole's g / (1 + g), g = tan(pi fc / sr); FB:
   3.96 (0.1 + 0.9 r) for a resonance r of 0 .. 1; GN: the gain after it. Heard after the second pole or the fourth, low
   (the pole) or high (the input less the poles, binomially). Measured against recordings of the original filter, it is
   within a fifth of a dB of it over the harmonics of a saw (noisier-handoff research/roli/notes/
   solstice-vs-our-equator-laws.md); a state-variable filter there was nearly 3 dB off. */
#define LAD_STEP(s1, s2, s3, s4, G, FB, GN, ft, in, out) do { float h_ = 1.0f - (G), b1_ = h_ * s1, b2_ = h_ * s2, \
  b3_ = h_ * s3, b4_ = h_ * s4, G2_ = (G) * (G); \
  float S_ = G2_ * (G) * b1_ + G2_ * b2_ + (G) * b3_ + b4_; \
  float u_ = ((in) - (FB) * S_) / (1.0f + (FB) * G2_ * G2_); \
  float y1_ = (G) * u_ + b1_, y2_ = (G) * y1_ + b2_, y3_ = (G) * y2_ + b3_, y4_ = (G) * y3_ + b4_; \
  s1 = 2.0f * y1_ - s1; s2 = 2.0f * y2_ - s2; s3 = 2.0f * y3_ - s3; s4 = 2.0f * y4_ - s4; \
  out = (GN) * ((ft) == F_LAD12 ? y2_ : (ft) == F_LAD24 ? y4_ : (ft) == F_LHP12 ? u_ - 2.0f * y1_ + y2_ \
                : u_ - 4.0f * (y1_ + y3_) + 6.0f * y2_ + y4_); } while (0)
/* its coefficients, in an svfc's places: k = G, a1 = FB, a2 = the gain after */
static void lad_set(svfc *c, int ft, float fc, float r)
{
  fc = f_clamp(fc, 10.0f, SR * 0.45f);
  float ph = fc * ISR * 0.5f, g = fsin(ph) / fsin(ph + 0.25f), am = 0.1f + 0.9f * r;
  c->k = g / (1.0f + g); c->a1 = 3.96f * am;
  c->a2 = ft == F_LHP12 ? 1.0f + 0.2f * (r - 0.1f) : ft == F_LHP24 ? 1.025f - 0.1f * r : 1.1f * (1.0f + 2.0f * am);
  c->a3 = 0;
}
#endif

#ifdef AG_SYNTH_SLOTS
static agb_pfx PFX[AGB_SOUNDS];                           /* a slot's synth voice's own effects (ag_sound.pfx) */
static void pfx_reset(void);
#endif
/* a bank's sounds (ag_bank.h), made into ag_sounds when it is attached: they follow the built-in ones */
static agb_head BK_HEAD;
static agb_zone BK_Z[AGB_ZONES];
#ifdef AG_PCM
static ag_pcm BK_PCM[AGB_SAMPLES];                        /* the iPad's: PCM the page put in memory (ag_bank.h) */
static void pcm_empty(int slot);
#else
static agb_sample BK_SM[AGB_SAMPLES];
static agb_span BK_SP[AGB_SPANS];
static int bk_nsp;
#endif
static ag_sound BANK_SND[AGB_SOUNDS];
static char BK_NAME[AGB_SOUNDS][17], BK_MAC[AGB_SOUNDS][3][13];
static volatile int32_t bank_n;                           /* the bank's sounds that may be played (0: none) */
static volatile uint32_t bk_req, bk_ack;                  /* a detach asked, and done by the audio */

#ifdef AG_PRESS
/* (AG_PRESS, ag_prm.press: the native apps) The built-in sounds once more, those of ag_sounds.h's LEAN with its routes
   after their own. Made by ag_engine_init, before anything sounds, and only read from then on. */
static ag_sound LEANED[AG_NSOUNDS];
static void lean_make(void)
{
  for (int i = 0; i < AG_NSOUNDS; i++) LEANED[i] = SOUNDS[i];
  for (int i = 0; i < (int)(sizeof LEAN / sizeof LEAN[0]); i++)
    for (int r = 0; r < AG_LEANS; r++) LEANED[LEAN[i].sound].rt[AG_ROUTES + r] = LEAN[i].rt[r];
}
#endif
#ifdef AG_PUNCH
/* (AG_PUNCH: the native apps) the punch-ins as a kit: its pads are ag_punch.h's sixteen */
#define KIT_PUNCH 4
static const ag_sound PUNCH_SND = { .name = "PUNCH-INS", .cat = CAT_FX, .kit = KIT_PUNCH, .col = { C_ORANGE, C_CYAN }, .mac = { "DICE", "TOUCH", "TIGHT" }, .gain = 1 };
#endif
static inline const ag_sound *SND(int s)
{
  int n = AG_NSOUNDS + bank_n;
#ifdef AG_PUNCH
  if (s == AG_SOUND_PUNCH) return &PUNCH_SND;
#endif
  if (s < 0) s = 0;
  if (s >= n) s = n - 1;
#ifdef AG_PRESS
  if (s < AG_NSOUNDS && ag_prm.press) return &LEANED[s];
#endif
  return s < AG_NSOUNDS ? &SOUNDS[s] : &BANK_SND[s - AG_NSOUNDS];
}
int ag_builtin_count(void) { return AG_NSOUNDS; }
int ag_sound_count(void) { return AG_NSOUNDS + bank_n; }
int ag_sound_in_bank(int s) { return s >= AG_NSOUNDS && s < AG_NSOUNDS + bank_n; }
const char *ag_sound_name(int s) { return SND(s)->name; }
int ag_sound_cat(int s) { int c = SND(s)->cat; return c < CAT_N ? c : CAT_KEYS; }
int ag_sound_is_kit(int s) { return SND(s)->kit != 0; }
int ag_sound_mono(int s) { return SND(s)->mono != 0; }
uint32_t ag_sound_col(int s, int i) { return SND(s)->col[i & 1]; }
const char *ag_sound_macro(int s, int i) { return SND(s)->mac[i < 0 ? 0 : i > 2 ? 2 : i]; }
int ag_sound_oct(int s) { return SND(s)->oct; }
int ag_bank_sounds(void) { return bank_n; }
const char *ag_bank_name(void) { return bank_n ? BK_HEAD.name : ""; }

/* the drums of a kit: sixteen, a pad each (from C1 = 36, the pad's bottom left corner, as a drum machine lays them) */
typedef struct { const char *name; float f0, sweep, tsw, tdec, tone, nlev, nfreq, ndec; int metal, clap, hp; uint32_t col; float db; } drumdef;
static const drumdef DRUMS[16] = {
  { "KICK",     48,  3.2f, 0.035f, 0.55f, 1.0f, 0.04f, 3000, 0.02f, 0, 0, 0, RGBX(255, 90, 61), 0.0f },
  { "RIM",      430, 0.4f, 0.01f,  0.035f, 0.7f, 0.35f, 2500, 0.03f, 0, 0, 0, RGBX(255, 210, 63), 4.5f },
  { "SNARE",    185, 0.6f, 0.02f,  0.14f, 0.55f, 0.75f, 2400, 0.2f,  0, 0, 0, RGBX(255, 179, 61), 4.7f },
  { "CLAP",     0,   0,    0.01f,  0.01f, 0.0f, 1.0f,  1300, 0.25f, 0, 1, 0, RGBX(255, 123, 213), 5.5f },
  { "SNARE 2",  240, 0.4f, 0.015f, 0.09f, 0.5f, 0.85f, 3800, 0.13f, 0, 0, 1, RGBX(255, 197, 61), 3.3f },
  { "TOM LO",   95,  0.9f, 0.05f,  0.4f,  1.0f, 0.06f, 1500, 0.04f, 0, 0, 0, RGBX(181, 123, 255), -4.0f },
  { "HAT",      0,   0,    0.01f,  0.01f, 0.0f, 0.0f,  8000, 0.055f, 1, 0, 1, RGBX(61, 214, 255), 1.9f },
  { "TOM MID",  140, 0.9f, 0.05f,  0.33f, 1.0f, 0.06f, 1800, 0.04f, 0, 0, 0, RGBX(169, 139, 255), -3.5f },
  { "HAT 2",    0,   0,    0.01f,  0.01f, 0.0f, 0.2f,  9500, 0.025f, 1, 0, 1, RGBX(123, 255, 224), 3.9f },
  { "TOM HI",   200, 0.8f, 0.045f, 0.27f, 1.0f, 0.06f, 2200, 0.04f, 0, 0, 0, RGBX(139, 107, 255), -2.9f },
  { "OPEN HAT", 0,   0,    0.01f,  0.01f, 0.0f, 0.0f,  8000, 0.42f, 1, 0, 1, RGBX(61, 166, 255), -2.2f },
  { "CONGA",    310, 0.25f, 0.02f, 0.2f,  1.0f, 0.1f,  2000, 0.02f, 0, 0, 0, RGBX(91, 227, 122), -2.9f },
  { "COWBELL",  0,   0,    0.01f,  0.01f, 0.0f, 0.0f,  2600, 0.28f, 2, 0, 0, RGBX(255, 224, 61), 0.6f },
  { "CRASH",    0,   0,    0.01f,  0.01f, 0.0f, 0.5f,  6500, 1.3f,  1, 0, 1, RGBX(61, 255, 208), -14.2f },
  { "SHAKER",   0,   0,    0.01f,  0.01f, 0.0f, 1.0f,  7500, 0.07f, 0, 0, 1, RGBX(155, 255, 91), -0.3f },
  { "ZAP",      160, 14.0f, 0.045f, 0.22f, 0.9f, 0.0f, 3000, 0.02f, 0, 0, 0, RGBX(255, 61, 154), -3.3f },
};
typedef struct { float pitch, decay, noise, sweep, crush; } kitdef;
static const kitdef KITS[3] = { { 1.0f, 1.15f, 0.9f, 1.0f, 0 },      /* GLOW 808: deep, long */
                                { 1.35f, 0.6f, 1.25f, 0.7f, 0 },     /* CRISP KIT: tight, bright */
                                { 0.8f, 0.8f, 1.0f, 1.6f, 1.0f } };  /* DUST KIT: low, crushed */
static inline int drum_of(int note) { return (note - 36) & 15; }
static const agb_zone *bk_pad_zone(const ag_sound *s, int pad)   /* a bank kit's pad: the zone for its key (36 + pad) */
{
  for (int i = 0; i < s->nzones; i++) {
    const agb_zone *z = &BK_Z[s->zone0 + i];
    if (36 + pad >= z->lokey && 36 + pad <= z->hikey) return z;
  }
  return 0;
}
uint32_t ag_kit_col(int s, int pad)
{
  const ag_sound *q = SND(s);
#ifdef AG_PUNCH
  if (q->kit == KIT_PUNCH) return ag_punch_col(pad);
#endif
  if (q->wa == W_SMP) { const agb_zone *z = bk_pad_zone(q, pad & 15); return z ? RGBX(z->col[0], z->col[1], z->col[2]) : 0x373744u; }
  return DRUMS[pad & 15].col;
}
const char *ag_kit_pad(int s, int pad)
{
  static char nm[2][9];
  static int w;
  const ag_sound *q = SND(s);
#ifdef AG_PUNCH
  if (q->kit == KIT_PUNCH) return ag_punch_name(pad);
#endif
  if (q->wa == W_SMP) {
    const agb_zone *z = bk_pad_zone(q, pad & 15);
    char *o = nm[w ^= 1];
    int i = 0;
    if (z) for (; i < 8 && z->name[i]; i++) o[i] = z->name[i];
    o[i] = 0;
    return o;
  }
  return DRUMS[pad & 15].name;
}

#ifdef AG_PUNCH
#include "ag_punch.h"                                       /* the punch-ins: sixteen pads on all that plays */
#endif
#ifdef AG_LOOP_SLOTS
#include "ag_ride.h"
#endif

/* ================================================================ the voices ===================================== */
typedef struct {
  uint8_t on, gate, track, kit, mono, choke, st1, st2;
#ifdef AG_TWO
  uint8_t two;                                            /* it plays its track's second sound */
#endif
  int8_t note, drum;
  uint32_t id, age;
  const ag_sound *s;
  float strike, press_t, press, slide, bend, lift, rnd;   /* the touch */
  float bend_t, bend_i, slide_t, slide_i;                 /* where the finger is, and the step a control step takes to it */
  uint8_t bend_n, slide_n, landed;                        /* how many such steps are left; the note has not sounded yet */
  float pitch, target, gtime;                             /* where it plays (a mono sound glides to target) */
  float sl_from, sl_q, sl_i, sl;                          /* a slide in (ag_note_on_from): from how far, what is left of its
                                                             time (1..0), a step's share of it; how far it is now */
  float pha, pha2, phb, phs; uint32_t nz;                 /* the oscillators */
  float dta, dtb, pos0, rb;                               /* the last step's, for gliding between steps */
  float f1, f2, f3, f4;                                   /* the filter (two stages) */
  float ck, ca1, ca2, ca3; int cset;                      /* its last coefficients */
  float e1, e2, a1i, d1c, r1c, sus1, a2i, d2c, r2c, sus2; /* the envelopes (envelope 2 at the control rate) */
#ifdef AG_SYNTH_SLOTS
  float q1, susn;                                         /* (a sound with SUS) how much of the fall is left; where the level stays now */
  float r0; uint8_t fl, rl;                               /* (a fall or release that is over on time: fl, rl as the sound's fall, rel)
                                                             d1c, r1c are then steps of q1, and r0 the level the key was let go at */
  float q2, r20; uint8_t fl2, rl2;                        /* (the same for envelope 2, at the control rate: d2c, r2c steps of q2) */
#endif
  float lph, lsh, t, vph, tph;                            /* the LFO, its sample-and-hold, the time, the vibrato and tremolo */
  float g, gl, gr, sc, sd, sr;                            /* the last step's gains and sends */
  /* a drum */
  float d_t, d_ta, d_na, d_ph, d_hold, d_fz, roll; float d_mph[4]; int d_clap, d_cnt;
  /* a sample (a bank's sound): where its slices are read, the decoder's state, what is decoded */
  uint8_t smp; int8_t sk;
#ifdef AG_PCM
  const ag_pcm *pm; uint32_t ppos, send;                  /* the iPad's: the frame it reads, its end reached */
  float pfr, smpk, sgain, j1, j2, j3, j4;                 /* (j: a stereo sample's right channel through the filter) */
#else
  const agb_sample *sm; const uint8_t *sp, *se;
  uint32_t sleft, sdec, sip, send;
  int32_t lh[4], lw[4];
  float sfr, smpk, sgain, sbuf[64];
#endif
  float amp;                                              /* for the screen */
#ifdef AG_SHAPE
  uint8_t hold;                                           /* it began with AGK_HOLD turned */
  float pair, snd[3];                                     /* how far the pair is in that AGK_DETUNE brings; the last step's sends */
#endif
  uint8_t wait;                                           /* (0.4) control steps of its first block it waits before it sounds */
#ifdef AG_PARTS
  uint8_t part, dj;                                       /* the pad it plays as (0: none, else the pad + 1); its TONE's
                                                             filter now: 0 none, 1 a low-pass, 2 a high-pass */
  float djc, dj1, dj2, dj3, dj4;                          /* that filter's cutoff (a note number, gliding) and its state */
  float pdg, pfl, ppk, psg, plg;                          /* DECAY: the fade's gain; the tail's lift: the level, its peak,
                                                             the lift; LEVEL's gain, as the last step left it */
#endif
#ifdef AG_PRESS
  float lean, rest; uint16_t since; uint8_t gone;         /* how far the finger leans in, what it weighs when it only
                                                             rests, the control steps since it landed (lean_step), and
                                                             1: it has left, the pedal holds the note */
#endif
#ifdef AG_SPARE
  uint8_t leave;                                          /* it gave way to another note and is on its way out (voice_leave) */
#endif
} voice;
static voice V[AG_VOICES];
static uint32_t v_age;

#ifdef AG_PARTS
#ifndef AG_PCM
#error "AG_PARTS is the iPad's (AG_PCM) build's"
#endif
/* ================================================================ parts (ATELIER Drums) ========================== */
/* A kit track's pads as parts (ag_engine.h): what each pad plays and how. Written between blocks (the page's settings),
   read by the voices every control step, so a part's knobs move a drum that is already ringing. */
typedef struct { int32_t sound; int8_t pad, role; float pitch, decay, tone, level; } part_t;
static part_t PT[AG_TRACKS][16];
static int32_t PT_ON[AG_TRACKS];
static void parts_reset(int t)                             /* every pad its own kit's, as it was made */
{
  for (int p = 0; p < 16; p++) {
    part_t *q = &PT[t & 3][p];
    q->sound = -1; q->pad = (int8_t)p; q->role = AGR_NONE; q->pitch = 0; q->decay = 0; q->tone = 0; q->level = 0.8f;
  }
}
void ag_parts_on(int track, int on) { PT_ON[track & 3] = on ? 1 : 0; }
int ag_parts_are_on(int track) { return PT_ON[track & 3]; }
void ag_part_set(int track, int pad, int what, float v)
{
  if (pad < 0 || pad > 15 || v != v) return;
  part_t *q = &PT[track & 3][pad];
  int iv = (int)(v < 0 ? v - 0.5f : v + 0.5f);
  switch (what) {
  case AGP_SOUND: q->sound = iv < 0 ? -1 : iv; break;      /* (-1: the track's own kit) */
  case AGP_PAD: q->pad = (int8_t)(iv & 15); break;
  case AGP_PITCH: q->pitch = f_clamp(v, -24.0f, 24.0f); break;
  case AGP_DECAY: q->decay = f_clamp(v, -1.0f, 1.0f); break;
  case AGP_TONE: q->tone = f_clamp(v, -1.0f, 1.0f); break;
  case AGP_LEVEL: q->level = f_clamp(v, 0.0f, 1.0f); break;
  case AGP_ROLE: q->role = (int8_t)(iv > 0 && iv < AGR_N ? iv : AGR_NONE); break;
  default: break;
  }
}
float ag_part_get(int track, int pad, int what)
{
  if (pad < 0 || pad > 15) return 0;
  const part_t *q = &PT[track & 3][pad];
  switch (what) {
  case AGP_SOUND: return (float)q->sound;
  case AGP_PAD: return (float)q->pad;
  case AGP_PITCH: return q->pitch;
  case AGP_DECAY: return q->decay;
  case AGP_TONE: return q->tone;
  case AGP_LEVEL: return q->level;
  case AGP_ROLE: return (float)q->role;
  default: return 0;
  }
}
int ag_part_role(int track, int pad) { return PT_ON[track & 3] && pad >= 0 && pad < 16 ? PT[track & 3][pad].role : AGR_NONE; }
static inline float part_level(float l) { return l * l * 1.5625f; }   /* (as a track's level: 0.8 is as made) */

/* A part's knobs on one control step of its voice (n frames of y, and of yR for a stereo sample's right channel; a
   synthesised drum's decay is its own, voice_drum's). -> 0 when the voice has faded away.
   DECAY under the middle: a fade after a short hold, from about 20 ms at the bottom to seconds near the middle. Over it,
   the tail lifted, as a transient shaper's sustain: the further the sound has fallen from its peak, the more it is
   raised (at the top a tail 24 dB down comes up 12 dB, never more), so a short sample rings longer without its hit
   getting louder.
   TONE: a low-pass closing under the middle, a high-pass opening over it (a DJ's filter, a little resonant at its ends).
   Each filter comes in from silence at the end where it lets everything through, so crossing the middle makes no step.
   LEVEL: as a track's level. */
static int part_post(voice *v, const part_t *pp, float *y, float *yR, int n, int sample)
{
  int i, alive = 1;
  float g0 = v->psg * v->plg, g1 = 1.0f, d = pp->decay;
  if (sample && d < -0.01f) {
    float tau = 0.02f * f_exp2(8.0f * (1.0f + d));
    if (v->t > 0.01f) v->pdg *= f_exp2(-1.442695f * (float)n * ISR / tau);
    if (v->pdg < 0.001f) alive = 0;
    g1 = v->pdg;
  } else if (sample && d > 0.01f) {
    float m = 0;
    for (i = 0; i < n; i++) { float a = f_abs(y[i]); if (a > m) m = a; }
    if (yR) for (i = 0; i < n; i++) { float a = f_abs(yR[i]); if (a > m) m = a; }
    v->pfl = m > v->pfl ? m : v->pfl * 0.9f;
    if (v->pfl > v->ppk) v->ppk = v->pfl;
    float lo = v->ppk * 0.004f, r = v->ppk > 1e-7f ? v->ppk / (v->pfl > lo ? v->pfl : lo) : 1.0f;
    float lift = f_exp2(0.5f * d * f_log2(r < 1.0f ? 1.0f : r));
    if (lift > 4.0f) lift = 4.0f;
    g1 = v->pdg = v->pdg + (lift - v->pdg) * 0.15f;
  } else if (sample) g1 = v->pdg = v->pdg + (1.0f - v->pdg) * 0.15f;
  v->psg = g1;
  float lg = part_level(pp->level);
  v->plg += (lg - v->plg) * 0.3f;
  g1 *= v->plg;
  if (g0 != 1.0f || g1 != 1.0f) {
    float g = g0, dg = (g1 - g0) * (1.0f / (float)n);
    for (i = 0; i < n; i++) { g += dg; y[i] *= g; }
    if (yR) { g = g0; for (i = 0; i < n; i++) { g += dg; yR[i] *= g; } }
  }
  /* TONE */
  float tone = pp->tone;
  int mode = tone < -0.02f ? 1 : tone > 0.02f ? 2 : 0;
  if (mode != v->dj) { v->dj = (uint8_t)mode; v->dj1 = v->dj2 = v->dj3 = v->dj4 = 0; v->djc = mode == 1 ? 136.0f : 16.0f; }
  if (mode) {
    float want = mode == 1 ? 136.0f + tone * 92.0f : 16.0f + tone * 92.0f;
    v->djc += (want - v->djc) * 0.3f;
    svfc c; svf_set(&c, f_mtof(v->djc), 0.75f + 0.9f * f_abs(tone));
    float i1 = v->dj1, i2 = v->dj2, v1, v2;
    for (i = 0; i < n; i++) { float in = y[i]; SVF_STEP(i1, i2, c.a1, c.a2, c.a3, in, v1, v2); y[i] = mode == 1 ? v2 : in - c.k * v1 - v2; }
    v->dj1 = snap0(i1); v->dj2 = snap0(i2);
    if (yR) {
      i1 = v->dj3; i2 = v->dj4;
      for (i = 0; i < n; i++) { float in = yR[i]; SVF_STEP(i1, i2, c.a1, c.a2, c.a3, in, v1, v2); yR[i] = mode == 1 ? v2 : in - c.k * v1 - v2; }
      v->dj3 = snap0(i1); v->dj4 = snap0(i2);
    }
  }
  return alive;
}
#endif

/* ================================================================ a bank's samples =============================== */
#ifndef AG_PCM
/* QOA's dequantisation (Dominic Szablewski's Quite OK Audio, MIT): round(scale * {0.75, -0.75, 2.5, -2.5, 4.5, -4.5,
   7, -7}), the scales round((s + 1) ^ 2.75); tools/bank/qoa.mjs encodes with the same tables */
static const int16_t QOA_DQ[16][8] = {
  {    1,    -1,    3,    -3,    5,    -5,     7,     -7 }, {    5,    -5,   18,   -18,   32,   -32,    49,    -49 },
  {   16,   -16,   53,   -53,   95,   -95,   147,   -147 }, {   34,   -34,  113,  -113,  203,  -203,   315,   -315 },
  {   63,   -63,  210,  -210,  378,  -378,   588,   -588 }, {  104,  -104,  345,  -345,  621,  -621,   966,   -966 },
  {  158,  -158,  528,  -528,  950,  -950,  1477,  -1477 }, {  228,  -228,  760,  -760, 1368, -1368,  2128,  -2128 },
  {  316,  -316, 1053, -1053, 1895, -1895,  2947,  -2947 }, {  422,  -422, 1405, -1405, 2529, -2529,  3934,  -3934 },
  {  548,  -548, 1828, -1828, 3290, -3290,  5117,  -5117 }, {  696,  -696, 2320, -2320, 4176, -4176,  6496,  -6496 },
  {  868,  -868, 2893, -2893, 5207, -5207,  8099,  -8099 }, { 1064, -1064, 3548, -3548, 6386, -6386,  9933,  -9933 },
  { 1286, -1286, 4288, -4288, 7718, -7718, 12005, -12005 }, { 1536, -1536, 5120, -5120, 9216, -9216, 14336, -14336 },
};
static int bk_seek(uint32_t off, const uint8_t **p, const uint8_t **e)   /* a logical offset: its span and place */
{
  for (int i = 0; i < bk_nsp; i++) {
    if (off < BK_SP[i].n) { *p = BK_SP[i].p + off; *e = BK_SP[i].p + BK_SP[i].n; return i; }
    off -= BK_SP[i].n;
  }
  return -1;
}
#endif
/* the zone a note plays: its key and strike inside the zone's ranges; else the zone whose root is nearest */
static const agb_zone *bk_zone(const ag_sound *s, int note, float strike)
{
  int vel = (int)(strike * 126.0f + 1.5f), best = -1, bd = 1000;
  for (int i = 0; i < s->nzones; i++) {
    const agb_zone *z = &BK_Z[s->zone0 + i];
    if (note >= z->lokey && note <= z->hikey && vel >= z->lovel && vel <= z->hivel) return z;
  }
  if (s->kit) return 0;                                    /* (a kit's pad with no sample: silent) */
  for (int i = 0; i < s->nzones; i++) {
    const agb_zone *z = &BK_Z[s->zone0 + i];
    int d = note - z->root; if (d < 0) d = -d;
    if (vel < z->lovel || vel > z->hivel) d += 200;
    if (d < bd) { bd = d; best = i; }
  }
  return best < 0 ? 0 : &BK_Z[s->zone0 + best];
}
/* a sample is read no faster than this. Both ends of a glide are held to it before the glide is measured: one that is
   measured from further up falls too steeply once it is held, goes under nothing, and the sample is read backwards */
static inline float smp_top(float st) { return st > 8.0f ? 8.0f : st; }
#ifndef AG_PCM
static void smp_start(voice *v, const agb_zone *z)
{
  const agb_sample *sm = &BK_SM[z->sample];
  v->smp = 1; v->sm = sm;
  v->sk = (int8_t)bk_seek(sm->data, &v->sp, &v->se);
  v->sleft = v->sk < 0 ? 0 : sm->slices;
  for (int i = 0; i < 4; i++) { v->lh[i] = sm->h0[i]; v->lw[i] = sm->w0[i]; }
  v->sdec = 1; v->sip = 1; v->sfr = 0; v->send = 0;       /* (sample 0 is the silence before it: the read starts at 1) */
  v->sbuf[0] = 0;
  v->smpk = (float)sm->rate / f_mtof((float)z->root + (float)z->tune * 0.01f);
  v->sgain = f_exp2((float)z->gain * (0.25f / 6.0206f)) * (1.0f / 32768.0f);
}
#define W16(w) ((w) > 32767 ? 32767 : (w) < -32768 ? -32768 : (w))
/* the next slice: twenty samples into the voice's ring (after the end: back to the loop, or silence) */
static void smp_slice(voice *v)
{
  float *b = v->sbuf;
  uint32_t d0 = v->sdec;
  if (!v->sleft && v->sm && v->sm->loop != AGB_NO_LOOP && v->sk >= 0) {
    const agb_sample *sm = v->sm;
    v->sk = (int8_t)bk_seek(sm->data + sm->loop * 8u, &v->sp, &v->se);
    v->sleft = v->sk < 0 ? 0 : sm->slices - sm->loop;
    for (int i = 0; i < 4; i++) { v->lh[i] = sm->hl[i]; v->lw[i] = sm->wl[i]; }
  }
  if (v->sleft && v->sp >= v->se) {                        /* the span is read: the next one */
    if (++v->sk >= bk_nsp) v->sleft = 0;
    else { v->sp = BK_SP[v->sk].p; v->se = v->sp + BK_SP[v->sk].n; }
  }
  if (!v->sleft) {
    if (!v->send) v->send = d0;
    for (int j = 0; j < 20; j++) b[(d0 + (uint32_t)j) & 63u] = 0;
    v->sdec = d0 + 20u;
    return;
  }
  const uint8_t *p = v->sp;
  uint32_t hi = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
  uint32_t lo = (uint32_t)p[4] << 24 | (uint32_t)p[5] << 16 | (uint32_t)p[6] << 8 | p[7];
  const int16_t *dq = QOA_DQ[hi >> 28];
  int32_t h0 = v->lh[0], h1 = v->lh[1], h2 = v->lh[2], h3 = v->lh[3];
  int32_t w0 = v->lw[0], w1 = v->lw[1], w2 = v->lw[2], w3 = v->lw[3];
  float g = v->sgain;
  for (int j = 0; j < 20; j++) {                           /* residual j: bits 59 - 3j .. 57 - 3j of the 64 */
    int sh = 57 - 3 * j, q;
    if (sh >= 32) q = (int)(hi >> (sh - 32)) & 7;
    else if (sh > 29) q = (int)((hi << (32 - sh)) | (lo >> sh)) & 7;
    else q = (int)(lo >> sh) & 7;
    int32_t dqv = dq[q];
    int64_t acc = (int64_t)w0 * h0 + (int64_t)w1 * h1 + (int64_t)w2 * h2 + (int64_t)w3 * h3;
    int32_t r = (int32_t)(acc >> 13) + dqv;
    if (r > 32767) r = 32767;
    if (r < -32768) r = -32768;
    int32_t dl = dqv >> 4;
    w0 += h0 < 0 ? -dl : dl; w1 += h1 < 0 ? -dl : dl; w2 += h2 < 0 ? -dl : dl; w3 += h3 < 0 ? -dl : dl;
    h0 = h1; h1 = h2; h2 = h3; h3 = r;
    b[(d0 + (uint32_t)j) & 63u] = (float)r * g;
  }
  v->lh[0] = h0; v->lh[1] = h1; v->lh[2] = h2; v->lh[3] = h3;
  v->lw[0] = W16(w0); v->lw[1] = W16(w1); v->lw[2] = W16(w2); v->lw[3] = W16(w3);   /* (as the encoder: a sample's state fits 16 bits) */
  v->sp = p + 8; v->sleft--; v->sdec = d0 + 20u;
}
/* the sample, n frames, read at a step gliding from st0 to st1 (source samples a frame), Hermite between them */
static void smp_fill(voice *v, float st0, float st1, float *out, int n)
{
  st0 = smp_top(st0); st1 = smp_top(st1);
  const float *b = v->sbuf;
  uint32_t ip = v->sip;
  float fr = v->sfr, st = st0, dst = (st1 - st0) * (1.0f / (float)n);
  for (int i = 0; i < n; i++) {
    while (v->sdec < ip + 3u) smp_slice(v);
    float xm = b[(ip - 1u) & 63u], x0 = b[ip & 63u], x1 = b[(ip + 1u) & 63u], x2 = b[(ip + 2u) & 63u];
    float c1 = 0.5f * (x1 - xm), c2 = xm - 2.5f * x0 + 2.0f * x1 - 0.5f * x2, c3 = 0.5f * (x2 - xm) + 1.5f * (x0 - x1);
    out[i] = ((c3 * fr + c2) * fr + c1) * fr + x0;
    st += dst;
    if (st > 8.0f) st = 8.0f;
    fr += st;
    int adv = (int)fr; ip += (uint32_t)adv; fr -= (float)adv;
  }
  v->sip = ip; v->sfr = fr;
}
#else /* AG_PCM: the iPad's samples, 16-bit PCM straight from memory, mono or stereo */
static void smp_start(voice *v, const agb_zone *z)
{
  const ag_pcm *m = &BK_PCM[z->sample];
  v->smp = 1; v->pm = m; v->ppos = 0; v->pfr = 0; v->send = m->frames ? 0u : 1u;
  v->smpk = (float)m->rate / f_mtof((float)z->root + (float)z->tune * 0.01f);
  v->sgain = f_exp2((float)z->gain * (0.25f / 6.0206f)) * (1.0f / 32768.0f);
}
/* a frame past the loop's end, back inside the loop; a frame past a one-shot's end reads as silence */
static inline uint32_t pcm_wrap(const ag_pcm *m, uint32_t i) { return m->le && i >= m->le ? m->ls + (i - m->le) % (m->le - m->ls) : i; }
static inline float pcm_at(const ag_pcm *m, uint32_t i, uint32_t c) { return i < m->frames ? (float)m->p[i * m->ch + c] : 0.0f; }
/* the sample, n frames, read at a step gliding from st0 to st1 (source frames a frame), Hermite between frames; a stereo
   sample's right channel into R. -> 2 for a stereo sample, else 1 */
static int smp_fill(voice *v, float st0, float st1, float *L, float *R, int n)
{
  st0 = smp_top(st0); st1 = smp_top(st1);
  const ag_pcm *m = v->pm;
  uint32_t ip = v->ppos;
  float fr = v->pfr, st = st0, dst = (st1 - st0) * (1.0f / (float)n), g = v->sgain;
  int two = m->ch == 2, i = 0;
  for (; i < n; i++) {
    if (!m->le && ip >= m->frames) break;                  /* a one-shot played to its end */
    uint32_t im = ip ? pcm_wrap(m, ip - 1u) : ip, i1 = pcm_wrap(m, ip + 1u), i2 = pcm_wrap(m, ip + 2u);
    float xm = pcm_at(m, im, 0), x0 = pcm_at(m, ip, 0), x1 = pcm_at(m, i1, 0), x2 = pcm_at(m, i2, 0);
    float c1 = 0.5f * (x1 - xm), c2 = xm - 2.5f * x0 + 2.0f * x1 - 0.5f * x2, c3 = 0.5f * (x2 - xm) + 1.5f * (x0 - x1);
    L[i] = (((c3 * fr + c2) * fr + c1) * fr + x0) * g;
    if (two) {
      xm = pcm_at(m, im, 1); x0 = pcm_at(m, ip, 1); x1 = pcm_at(m, i1, 1); x2 = pcm_at(m, i2, 1);
      c1 = 0.5f * (x1 - xm); c2 = xm - 2.5f * x0 + 2.0f * x1 - 0.5f * x2; c3 = 0.5f * (x2 - xm) + 1.5f * (x0 - x1);
      R[i] = (((c3 * fr + c2) * fr + c1) * fr + x0) * g;
    }
    st += dst;
    if (st > 8.0f) st = 8.0f;
    fr += st;
    uint32_t adv = (uint32_t)fr; ip += adv; fr -= (float)adv;
    if (m->le && ip >= m->le) ip = pcm_wrap(m, ip);
  }
  if (i < n) { v->send = 1; for (; i < n; i++) { L[i] = 0; if (two) R[i] = 0; } }
  v->ppos = ip; v->pfr = fr;
  return two ? 2 : 1;
}
#endif

/* a mono sound's held notes: the newest sounds, letting go of it goes back to the one before (legato) */
typedef struct { uint32_t id; int8_t note; float press, slide, bend; } held_t;
#define AG_HELD 8
/* (AG_TWO) a track's second sound has held notes and glided knobs of its own: at the track's number and AG_TRACKS */
#ifdef AG_TWO
#define KNOBS (AG_TRACKS * 2)
#define KN(v) ((v)->track + ((v)->two ? AG_TRACKS : 0))
#define TWO_IS(v, w) ((v)->two == (w))
static int nt_two;                                        /* the notes started now are for the second sound (ag_note_two) */
#else
#define KNOBS AG_TRACKS
#define KN(v) ((v)->track)
#define TWO_IS(v, w) 1
#define nt_two 0
#endif
static held_t HELD[KNOBS][AG_HELD];
static int held_n[KNOBS];

typedef struct {
  float mb[3], lvl, pan, gain;                            /* a track's knobs as the block sees them (glided) */
#ifdef AG_SHAPE
  float sh[AGK_N]; int shaped;                            /* (ag_engine.h AGK_*) shaped 0: every one is in the middle */
#endif
} trk_t;
static trk_t TR[KNOBS];
static float beat_len = 26460.0f;                         /* frames a beat (the tempo) */
static float space_g = 1.0f;                              /* SPACE: the sends' scale */

#ifdef AG_TWO
int ag_two(int track) { return ag_prm.two[track & 3].sound >= 0; }
void ag_note_two(int on) { nt_two = on != 0; }
static const ag_sound *track_sound(int t) { return SND((nt_two ? ag_prm.two : ag_prm.tr)[t & 3].sound); }
#else
static const ag_sound *track_sound(int t) { return SND(ag_prm.tr[t & 3].sound); }
#endif
static int is_bi(int src) { return src == S_SLIDE || (src >= S_M1 && src <= S_KEY) || src == S_RAND || src == S_LFO; }
#ifdef AG_SYNTH_SLOTS
/* (a slot's synth voice) more ways for a route to take its source. In sq's low four bits, 2 to 9: a source that
   waits (nothing for so many tenths of its way, then straight to all of it). In its bits 4 and 5, of a source that
   goes both ways: only how far it is from its middle (1), only its upper half (2), only its lower (3). */
static float bent(float x, int sq)
{
  int side = sq >> 4, k = sq & 15;
  if (side == 1) x = f_abs(x); else if (side == 2) x = x > 0 ? x : 0.0f; else if (side == 3) x = x < 0 ? -x : 0.0f;
  if (k > 1) { float w = 0.1f * (float)k, m = f_abs(x) - w; return m > 0 ? (x < 0 ? -m : m) / (1.0f - w) : 0.0f; }
  return k ? x * f_abs(x) : x;
}
#endif
static float route_sum(const ag_sound *s, int dst, const float *src)   /* one destination, from every route to it */
{
  float d = 0;
  for (int r = 0; r < AG_ROUTES + AG_LEANS; r++) {
    const ag_route *rt = &s->rt[r];
    if (!rt->amt || rt->dst != dst) continue;
    float x = src[rt->src];
#ifdef AG_SYNTH_SLOTS
    if (rt->sq > 1) x = bent(x, rt->sq); else
#endif
    if (rt->sq) x = x * f_abs(x);
    d += (float)rt->amt * 0.01f * x;
  }
  return d;
}
#ifdef AG_SHAPE
/* A touch does less, or up to twice as much: a hard strike differs less from a soft one, or more. */
static float shape_strike(float v, float k) { return k < 0 ? v - (v - 0.72f) * -k : v; }
static void shape_src(const trk_t *t, float *src)
{
  src[S_STRIKE] = shape_strike(src[S_STRIKE], t->sh[AGK_STRIKE]);
  src[S_PRESS] *= 1.0f + t->sh[AGK_PRESS]; src[S_SLIDE] *= 1.0f + t->sh[AGK_SLIDE];
  src[S_GLIDE] *= 1.0f + t->sh[AGK_GLIDE]; src[S_LIFT] *= 1.0f + t->sh[AGK_LIFT];
#ifdef AG_PRESS
  src[S_LEAN] *= 1.0f + t->sh[AGK_PRESS];
#endif
}
static int shape_routes(const ag_sound *s, int from, int to);
static float shape_send(float x, float k, float most) { return k < 0 ? x * (1.0f + k) : x + k * (most > x ? most : x); }
/* (turned past the middle a touch also does what it does to every sound: a soft strike is darker, pressing drives, sliding
   opens and bites, gliding shakes, and a quick lift lets it ring) */
static inline float up(float k) { return k > 0 ? k : 0.0f; }
/* something a sound may have of its own (made, and what moves it): less of all of it, or more */
static inline float shape_of(float moved, float made, float k, float most) { return k < 0 ? moved + (moved + made) * k : moved + k * most; }
#endif
static void note_sources(const voice *v, float *src)       /* what is known when a note starts */
{
  const trk_t *t = &TR[KN(v)];
  for (int i = 0; i < S_N; i++) src[i] = 0;
  src[S_STRIKE] = v->strike; src[S_M1] = t->mb[0]; src[S_M2] = t->mb[1]; src[S_M3] = t->mb[2];
  src[S_KEY] = ((float)v->note - 60.0f) * (1.0f / 24.0f); src[S_RAND] = v->rnd; src[S_LIFT] = v->gate ? 0.0f : v->lift;
}
static void env_times(voice *v)                            /* the envelopes' rates, with ATTACK and DECAY from the matrix */
{
  const ag_sound *s = v->s; float src[S_N]; note_sources(v, src);
#ifdef AG_SHAPE
  const trk_t *t = &TR[KN(v)];
  if (t->shaped) shape_src(t, src);
  v->hold = t->shaped && t->sh[AGK_HOLD] != 0;
  const float slow = up(t->sh[AGK_ATTACK]), ka = f_exp2(4.0f * (route_sum(s, D_ATK, src) + (slow > 0 || s->a <= 0.003f ? 0.0f : t->sh[AGK_ATTACK]))), kd = f_exp2(4.0f * (route_sum(s, D_DEC, src) + t->sh[AGK_DECAY]));
  float a = s->a * ka; if (a < 0.0005f) a = 0.0005f;
  if (slow > 0) a += 2.0f * slow * slow * slow;            /* (up to two seconds, however quick it was made) */
#else
  float ka = f_exp2(4.0f * route_sum(s, D_ATK, src)), kd = f_exp2(4.0f * route_sum(s, D_DEC, src));
  float a = s->a * ka; if (a < 0.0005f) a = 0.0005f;
#endif
  v->a1i = 1.0f / (a * SR);
  v->d1c = f_coef((s->d > 0 ? s->d : 0.5f) * kd * 0.4f, SR);
  v->sus1 = s->s;
  v->r1c = f_coef((s->r < 0.004f ? 0.004f : s->r) * 0.4f, SR);
#ifdef AG_SYNTH_SLOTS
  v->q1 = 1.0f; v->susn = f_clamp(s->s + route_sum(s, D_SUS, src), 0.0f, 1.0f);
#ifdef AG_SHAPE
  if (v->hold) v->susn = f_clamp(s->s + route_sum(s, D_SUS, src) + t->sh[AGK_HOLD], 0.0f, 1.0f);
#endif
  v->fl = s->fall; v->rl = 0;
  if (v->fl) v->d1c = 1.0f / ((s->d > 0.002f ? s->d : 0.002f) * kd * SR);   /* (so much of the fall a sample) */
#endif
  float a2 = s->a2 * ka; if (a2 < 0.0005f) a2 = 0.0005f;
  v->a2i = (float)AG_SUB / (a2 * SR);
  v->d2c = f_coef((s->d2 > 0 ? s->d2 : 0.5f) * kd * 0.4f, SR / (float)AG_SUB);
  v->sus2 = s->s2;
  v->r2c = f_coef((s->r2 < 0.004f ? 0.004f : s->r2) * 0.4f, SR / (float)AG_SUB);
#ifdef AG_SYNTH_SLOTS
  v->q2 = 1.0f; v->fl2 = s->fall2; v->rl2 = 0;
  if (v->fl2) v->d2c = (float)AG_SUB / ((s->d2 > 0.002f ? s->d2 : 0.002f) * kd * SR);   /* (so much of the fall a step) */
#endif
}
static void voice_release(voice *v, float lift)
{
  if (!v->on || !v->gate) return;
  v->gate = 0; v->lift = f_clamp(lift, 0.0f, 1.0f); v->id = 0;
  if (v->kit) return;
  float src[S_N]; note_sources(v, src);
#ifdef AG_SYNTH_SLOTS
  src[S_PRESS] = v->press; src[S_SLIDE] = v->slide;        /* (a synth voice's release may go by where the finger was when it left) */
#endif
#ifdef AG_SHAPE
  const trk_t *t = &TR[KN(v)];
  if (t->shaped) shape_src(t, src);
  float r = v->s->r * f_exp2(4.0f * (route_sum(v->s, D_REL, src) + t->sh[AGK_RELEASE] + (shape_routes(v->s, S_LIFT, D_REL) ? 0.0f : 0.5f * up(t->sh[AGK_LIFT]) * v->lift))); if (r < 0.004f) r = 0.004f;
#else
  float r = v->s->r * f_exp2(4.0f * route_sum(v->s, D_REL, src)); if (r < 0.004f) r = 0.004f;
#endif
  v->r1c = f_coef(r * 0.4f, SR);
#ifdef AG_SYNTH_SLOTS
  if (v->s->rel) { v->rl = v->s->rel; v->r0 = v->e1; v->q1 = 1.0f; v->r1c = 1.0f / (r * SR); }   /* (from where it is to nothing, on time) */
  if (v->s->rel2 && v->st2) {
    float r2 = v->s->r2 < 0.004f ? 0.004f : v->s->r2;
    v->rl2 = v->s->rel2; v->r20 = v->e2; v->q2 = 1.0f; v->r2c = (float)AG_SUB / (r2 * SR);
  }
#endif
  v->st1 = 3; v->st2 = v->st2 ? 3 : 0;
}
static void voice_fade(voice *v, float r)                  /* a voice let go is over sooner */
{
  v->r1c = f_coef(r, SR);
#ifdef AG_SYNTH_SLOTS
  v->rl = 0;
#endif
}
#ifdef AG_SPARE
/* (AG_SPARE, ag_prm.spare: the native apps) A note that takes another's voice cuts it off in one frame, and a smooth
   sound answers that with a click (bench/stealtest.c measures it: on WARM PAD a step eight times what the two notes
   make by themselves). So some voices are kept back: no more than the limit less ag_prm.spare sound on, and when one
   more is struck the one that gives way keeps its voice and lets go in it, in a few thousandths of a second (as a voice
   over the limit does), while the new note starts in a free one. Only when more notes come at once than voices are
   kept back is one started in another's place: in that of the one furthest on its way out.
   Which one gives way is chosen as ever, but for one thing. When every note is held, the oldest of the new note's own
   track goes first; so a chord struck on a track that holds few notes took its own first notes for its last ones,
   and of four only one sounded while another track kept twenty-three (stealtest shows it). A note that has not
   sounded for half a second (the longest strum of a chord) is therefore not asked before other tracks' older ones.
   With ag_prm.spare 0, as a build without AG_SPARE has it, nothing of all this happens. */
#define SPARE_YOUNG 0.5f
static inline float voice_lvl(const voice *v) { return v->kit && !v->smp ? v->d_ta + v->d_na : v->e1; }
static void voice_leave(voice *v)
{
  voice_release(v, 1.0f);                                  /* (its finger's later words find no note: the id is gone) */
  v->leave = 1;
  if (v->kit && !v->smp) { v->choke = 1; v->d_clap = 0; }  /* (a made drum: voice_drum) */
  else { v->st1 = 3; v->r1c = f_coef(0.004f, SR); }
#ifdef AG_SYNTH_SLOTS
  v->rl = 0; v->rl2 = 0;                                   /* (gone at once, whatever its release is) */
#endif
}
static int voice_victim(int lim, int track)               /* who gives way, of those not on their way out: -1 none */
{
  int best = -1; float lo = 1e9f; uint32_t old = 0;
#ifdef AG_PRESS
  /* a struck sound that has died away under its finger and only waits for that one to lean in: nobody hears it go */
  if (ag_prm.press)
    for (int i = 0; i < lim; i++)
      if (V[i].on && !V[i].leave && V[i].gate && !V[i].kit && V[i].st1 == 2 && V[i].e1 < 2e-4f) return i;
#endif
  for (int i = 0; i < lim; i++) if (V[i].on && !V[i].leave && !V[i].gate) { float e = voice_lvl(&V[i]); if (e < lo) { lo = e; best = i; } }
  if (best >= 0) return best;
  for (int i = 0; i < lim; i++) {                          /* the oldest, of this track first (but none of its newest) */
    if (!V[i].on || V[i].leave) continue;
    int own = V[i].track == track && (V[i].kit && !V[i].smp ? V[i].d_t : V[i].t) >= SPARE_YOUNG;
    uint32_t a = v_age - V[i].age + (own ? 0x40000000u : 0u);
    if (a >= old) { old = a; best = i; }
  }
  return best;
}
#endif
static int voice_alloc(int track)
{
  int lim = ag_voice_limit, best = -1; float lo = 1e9f; uint32_t old = 0;
  if (lim < 1) lim = 1;
  if (lim > AG_VOICES) lim = AG_VOICES;
#ifdef AG_SPARE
  int sp = ag_prm.spare > lim - 1 ? lim - 1 : ag_prm.spare;
  if (sp > 0) {
    int fr = -1, live = 0;
    for (int i = 0; i < lim; i++) { if (!V[i].on) { if (fr < 0) fr = i; } else if (!V[i].leave) live++; }
    for (; live >= lim - sp; live--) { int w = voice_victim(lim, track); if (w < 0) break; voice_leave(&V[w]); }
    if (fr >= 0) return fr;
    for (int i = 0; i < lim; i++)                          /* none free: the place of the one furthest on its way out
                                                              (there is one: those that have just been told to go, if
                                                              the setting was made while every voice sounded) */
      if (V[i].leave) { float e = voice_lvl(&V[i]); if (e < lo) { lo = e; best = i; } }
    if (best >= 0) return best;
  }
#endif
  for (int i = 0; i < lim; i++) if (!V[i].on) return i;
  for (int i = 0; i < lim; i++) if (!V[i].gate) { float e = V[i].kit && !V[i].smp ? V[i].d_ta + V[i].d_na : V[i].e1; if (e < lo) { lo = e; best = i; } }
  if (best >= 0) return best;
  for (int i = 0; i < lim; i++) {                          /* the oldest, of this track first */
    uint32_t a = v_age - V[i].age + (V[i].track == track ? 0x40000000u : 0u);
    if (a >= old) { old = a; best = i; }
  }
  return best < 0 ? 0 : best;
}
static void drum_hit(voice *v, int d, float vel)
{
  v->drum = (int8_t)d; v->d_t = 0; v->d_ph = 0; v->d_clap = DRUMS[d].clap ? 3 : 0; v->d_cnt = 0;
  v->d_ta = DRUMS[d].tone * vel; v->d_na = (DRUMS[d].nlev + (DRUMS[d].metal ? 1.0f : 0.0f)) * vel;
  v->roll = 0;
}
static uint8_t nd_wait;                                    /* (0.4) ag_note_delay: the next notes start this many steps late */
void ag_note_delay(int frames)
{
  int w = frames > 0 ? frames >> 5 : 0;                    /* (AG_SUB = 32 frames a step) */
  nd_wait = (uint8_t)(w > AG_BLOCK / AG_SUB - 1 ? AG_BLOCK / AG_SUB - 1 : w);
}
/* A finger's place comes as messages: a Lightpad sends one about every 28 ms, a screen every 8 to 17. Taken as they come
   an octave in a quarter of a second is a run of whole tones, so the voice goes to each place in a straight line over
   FINGER_S (as madronalib does). What is said before the note has sounded is where the finger landed: there at once. */
#define FINGER_S 0.02f
static uint8_t finger_line(int landed, float to, float *now, float *target, float *step)
{
  int n = (int)(FINGER_S * SR / (float)AG_SUB + 0.5f);
  *target = to;
  if (landed || n < 2) { *now = to; return 0; }
  if (n > 255) n = 255;
  *step = (to - *now) / (float)n;
  return (uint8_t)n;
}
static void touch_at(voice *v, float bend, float slide)
{
  v->bend = v->bend_t = bend; v->slide = v->slide_t = slide; v->bend_n = v->slide_n = 0;
}
#ifdef AG_PRESS
/* Leaning in: how much harder the finger presses than when it only rests, 0..1. A finger that rests is not at 0: a tap
   on a Lightpad weighs 0.3 and more, a finger on a phone's glass is read as 0.55 before it does anything, a chord the
   app plays holds 0.35. And a hard strike is a press as well, for a moment. So nothing counts as leaning until LEAN_S
   after the finger landed; what it weighs then is its rest (but LEAN_REST at most: a finger that struck as hard as it
   can and stays there does lean), and the lightest it has been since. Of what is left above the rest the first LEAN_FREE
   is nobody's intent (a finger that settles, a key that is simply held down); the lean goes from there, and all of it is
   there at LEAN_TOP, so that nobody has to press as hard as the pad can tell. It comes in 20 ms and goes in 60. */
#define LEAN_S 0.12f
#define LEAN_REST 0.8f
#define LEAN_FREE 0.12f
#define LEAN_TOP 0.85f
static inline void lean_step(voice *v)
{
  if (v->since < 0xFFFF) v->since++;
  if ((float)v->since * (float)AG_SUB * ISR >= LEAN_S) {
    if (v->rest > LEAN_REST) v->rest = LEAN_REST;
    if (v->press < v->rest) v->rest = v->press;
  }
  float to = v->press > v->rest && !v->gone ? ((v->press - v->rest) / (1.0f - v->rest) - LEAN_FREE) / (LEAN_TOP - LEAN_FREE) : 0.0f, was = v->lean;
  to = f_clamp(to, 0.0f, 1.0f);
  v->lean = snap0(was + (to - was) * (1.0f - f_coef(to > was ? 0.02f : 0.06f, SR / (float)AG_SUB)));
}
/* another finger takes the note over while it sounds (legato, and back to the key held before; a chord that slides): it
   leans if it presses harder than a finger may rest, until it has shown what it weighs itself */
static inline void lean_land(voice *v) { v->since = 0; v->rest = LEAN_REST; v->gone = 0; }
/* a built-in sound by itself, whichever of the two tables it was started from */
static inline const ag_sound *plain_of(const ag_sound *s) { return s >= LEANED && s < LEANED + AG_NSOUNDS ? &SOUNDS[s - LEANED] : s; }
#define SAME_SOUND(a, b) (plain_of(a) == plain_of(b))
#else
#define SAME_SOUND(a, b) ((a) == (b))
#endif
static inline void touch_step(voice *v)                    /* a control step of the touch */
{
  v->press += (v->press_t - v->press) * 0.22f; v->press = snap0(v->press);
#ifdef AG_PRESS
  lean_step(v);
#endif
  if (v->bend_n) v->bend = --v->bend_n ? v->bend + v->bend_i : v->bend_t;
  if (v->slide_n) v->slide = --v->slide_n ? v->slide + v->slide_i : v->slide_t;
  v->landed = 0;
}
static void voice_start(voice *v, const ag_sound *s, int track, int note, float strike, uint32_t id)
{
  float keep = v->on && !v->kit ? v->e1 : 0.0f;            /* a stolen voice starts from where it was: no click */
  float ph[4] = { v->pha, v->pha2, v->phb, v->phs };
  uint32_t nz = v->nz ? v->nz : 0x9E3779B9u ^ (v_age * 2654435761u);
  memset(v, 0, sizeof *v);
  v->wait = nd_wait;
  v->on = 1; v->gate = 1; v->landed = 1; v->track = (uint8_t)track; v->note = (int8_t)note; v->id = id; v->age = ++v_age; v->s = s;
#ifdef AG_TWO
  v->two = (uint8_t)nt_two;
#endif
  v->strike = f_clamp(strike, 0.0f, 1.0f); v->nz = nz; v->rnd = noise(&v->nz);
  v->kit = s->kit != 0; v->mono = s->mono;
  if (s->wa == W_SMP) {                                    /* a bank's sound: the zone for the note, kit or not */
    const agb_zone *z = bk_zone(s, note, v->strike);
    if (!z) { v->on = 0; return; }
    smp_start(v, z);
    v->drum = v->kit ? (int8_t)drum_of(note) : (int8_t)-1;
  } else if (v->kit) { drum_hit(v, drum_of(note), v->strike); return; }
  ph[1] += 0.37f; if (ph[1] >= 2.0f) ph[1] -= (float)((int)ph[1] - 1);   /* (into the turn that the first step takes off: a
                                                              sound with no pair never runs this phase, so it grew with every
                                                              note in this voice, and the next pair began thousands of times
                                                              over full level: bench/phasetest.c) */
  v->pha = ph[0]; v->pha2 = ph[1]; v->phb = ph[2]; v->phs = ph[3];
  v->pitch = v->target = (float)(note + s->oct);
  v->e1 = keep; v->st1 = 1; v->st2 = 1;
#ifdef AG_PRESS
  v->rest = 1.0f;                                          /* (nothing is a lean yet) */
#endif
  v->lph = s->lshape == L_SH ? 0.999f : 0.0f;
  env_times(v);
}

static voice *voice_of(uint32_t id)
{
  if (!id) return 0;
  for (int i = 0; i < AG_VOICES; i++) if (V[i].on && V[i].id == id) return &V[i];
  return 0;
}
static voice *mono_voice(int track, const ag_sound *s)
{
#ifdef AG_SPARE
  voice *out = 0;                                          /* (with voices kept back a note struck again leaves the one
                                                              before on its way out for a moment, and that one may
                                                              stand first: the sound's voice is the one that is not on
                                                              its way out, and such a one only while there is no other.
                                                              Or the next key finds the wrong voice: no legato but a
                                                              second note, and one of the two is never let go) */
  for (int i = 0; i < AG_VOICES; i++)
    if (V[i].on && V[i].mono && V[i].track == track && TWO_IS(&V[i], nt_two) && SAME_SOUND(V[i].s, s)) { if (!V[i].leave) return &V[i]; if (!out) out = &V[i]; }
  return out;
#else
  for (int i = 0; i < AG_VOICES; i++) if (V[i].on && V[i].mono && V[i].track == track && TWO_IS(&V[i], nt_two) && SAME_SOUND(V[i].s, s)) return &V[i];
  return 0;
#endif
}
static void held_drop(int t, uint32_t id)
{
  int n = held_n[t], k = 0;
  for (int i = 0; i < n; i++) if (HELD[t][i].id != id) HELD[t][k++] = HELD[t][i];
  held_n[t] = k;
}
static held_t *held_find(uint32_t id, int *track)
{
  for (int t = 0; t < KNOBS; t++) for (int i = 0; i < held_n[t]; i++) if (HELD[t][i].id == id) { if (track) *track = t; return &HELD[t][i]; }
  return 0;
}
static void glide_time(voice *v)                           /* a mono sound's legato glide, with the matrix's GLIDE */
{
  float src[S_N]; note_sources(v, src);
  v->gtime = v->s->glide * f_exp2(3.0f * route_sum(v->s, D_GLIDE, src));
}

#ifdef AG_NOTE_HOOK
void AG_NOTE_HOOK(int on, uint32_t id, int track, int note, float v);   /* (a bench's ear on every note: never in the firmware) */
#endif
#ifdef AG_HOST_SLOTS
/* ================================================================ instruments of the host's ====================== */
/* (ag_engine.h ag_pcm_slot_host) A slot's instrument is a voice of nobody's here: it has its own. What the engine keeps
   is who holds which note, so that a finger finds it again, and when it may stop asking for sound. */
#define HOST_TAIL 6.0f                                     /* seconds of silence after which it is asked no more */
#define HOST_QUIET 2e-5f                                   /* (-94 dB: silence) */
typedef struct {
  ag_host h; int on;                                       /* there is one */
#ifdef AG_TWO
  int two;                                                 /* of its track's second sound: its knobs, level and pan */
#endif
  int track, live, held;                                   /* where it is heard; frames it is still asked for; its notes */
  float gl, gr, mac[3], tempo, pk;                         /* the last step's gains; what it was told; how loud it is */
  uint32_t left[17];                                       /* when each channel was last let go, by count */
  int at;                                                  /* the frame of the block that the last thing said to it was for */
  int run, key, scale, root, chord;                        /* the song, as it was told */
} hslot;
typedef struct { uint32_t id, age; int slot, ch, note, track, two; float bend, press, slide, strike; } hnote;   /* (id 0: none) */
#define HOSTS (AGB_SOUNDS + AG_FX_PLACES)                  /* the slots, and after them the effects' own places */
static hslot HS[HOSTS];
static struct { int run; float beat; int key, scale, root, chord; } song_now;   /* where the song is as this block begins */
void ag_host_song(int run, float beat, int key, int scale, int root, int chord)
{
  song_now.run = run; song_now.beat = beat; song_now.key = key; song_now.scale = scale; song_now.root = root; song_now.chord = chord;
}
static hnote HN[AG_VOICES];
static uint32_t hs_count;
static int host_at(const ag_sound *s)                      /* the slot whose instrument plays s, or -1 */
{
  if (s < BANK_SND || s >= BANK_SND + AGB_SOUNDS) return -1;
  int k = (int)(s - BANK_SND);
  return HS[k].on ? k : -1;
}
#ifdef AG_SHAPE
static int shape_routes(const ag_sound *s, int from, int to)   /* (from -1: anything but the three macros) */
{
  for (int r = 0; r < AG_ROUTES + AG_LEANS; r++) if (s->rt[r].amt && (from < 0 ? s->rt[r].src < S_M1 || s->rt[r].src > S_M3 : s->rt[r].src == from) && (to < 0 || s->rt[r].dst == to)) return 1;
  return 0;
}
int ag_shape_has(int sound, int knob)
{
  const ag_sound *s = SND(sound);
  /* (the screens' copy of the engine knows of such an instrument only that its slot has no samples: ag_pcm_slot_host without h) */
  const int host = host_at(s), other = host >= 0 || (s >= BANK_SND && s < BANK_SND + AGB_SOUNDS && s->wa == W_SMP && !s->nzones), drum = s->kit && s->wa != W_SMP, hiss = s->wa == W_NONE && s->wb == W_NONE;   /* (only noise) */
  if (knob < 0 || knob >= AGK_N) return 0;
  if (other) return host >= 0 && HS[host].h.fx ? 0 : knob >= AGK_CHORUS && knob <= AGK_ROOM ? 2 : knob >= AGK_STRIKE && knob <= AGK_SLIDE ? 3 : 0;
  if (drum) return knob == AGK_DECAY || knob == AGK_STRIKE ? 3 : knob == AGK_ECHO ? 2 | (s->dly > 0) : knob == AGK_ROOM ? 2 | (s->rev > 0) : 0;
  switch (knob) {
  case AGK_BRIGHT: return 1 | (s->ftype != F_OFF ? 2 : 0);
  case AGK_RES: return 2 | (s->res > 0 || shape_routes(s, -1, D_RES));
  case AGK_DRIVE: return 2 | (s->drive > 0 || shape_routes(s, -1, D_DRIVE));
  case AGK_SUB: return 2 | (s->sub > 0 || shape_routes(s, -1, D_SUB));
  case AGK_AIR: return hiss ? 0 : 2 | (s->noise > 0 || shape_routes(s, -1, D_NOISE));
  case AGK_DETUNE: return s->wa == W_SMP || s->wa == W_NONE ? 0 : 2 | (s->spread > 0 || s->det > 0);
  case AGK_ATTACK: return 2 | (s->a > 0.003f);
  case AGK_DECAY: return s->s < 1.0f ? 3 : 0;
  case AGK_HOLD: return (s->s > 0 || shape_routes(s, -1, D_SUS)) | (s->s < 1.0f ? 2 : 0);
  case AGK_RELEASE: return 3;
  case AGK_VIBRATO: return hiss ? 0 : 2 | (s->lvib > 0 || shape_routes(s, -1, D_VIB));
  case AGK_TREMOLO: return 2 | (s->lamp > 0 || shape_routes(s, -1, D_TREM));
  case AGK_CHORUS: return 2 | (s->cho > 0);
  case AGK_ECHO: return 2 | (s->dly > 0);
  case AGK_ROOM: return 2 | (s->rev > 0);
  case AGK_STRIKE: return 3;
#ifdef AG_PRESS
  case AGK_PRESS: return 2 | (shape_routes(s, S_PRESS, -1) || shape_routes(s, S_LEAN, -1));
#else
  case AGK_PRESS: return 2 | shape_routes(s, S_PRESS, -1);
#endif
  case AGK_SLIDE: return 2 | shape_routes(s, S_SLIDE, -1);
  case AGK_GLIDE: return hiss ? 0 : 2 | shape_routes(s, S_GLIDE, -1);
  default: return 2 | shape_routes(s, S_LIFT, -1);
  }
}
#endif
static hnote *host_note(uint32_t id)
{
  if (id) for (int i = 0; i < AG_VOICES; i++) if (HN[i].id == id) return &HN[i];
  return 0;
}
/* what comes later is never said for an earlier frame: a note let go in the block it waits in still ends after it began */
static int host_when(hslot *q) { int a = nd_wait * AG_SUB; if (a > q->at) q->at = a; return q->at; }
static void host_off(hnote *n, float lift)
{
  hslot *q = &HS[n->slot];
  q->h.say(q->h.ctx, AGH_OFF, q->at, n->ch, n->note, f_clamp(lift, 0.0f, 1.0f));
  q->left[n->ch] = ++hs_count; q->held--;
  n->id = 0;
}
static void host_on(int k, uint32_t id, int track, int note, float strike)
{
  hslot *q = &HS[k];
  hnote *n = 0, *old = 0, *own = 0;
  int ch = 0, used = 0;
  if (!id) return;
  for (int i = 0; i < AG_VOICES; i++) {
    hnote *h = &HN[i];
    if (h->id == id) host_off(h, 0.5f);
    if (!h->id) { if (!n) n = h; continue; }
    if (!old || (int32_t)(h->age - old->age) < 0) old = h;
    if (h->slot == k) { used |= 1 << h->ch; if (!own || (int32_t)(h->age - own->age) < 0) own = h; }
  }
  if (q->held >= 15 && own) { used &= ~(1 << own->ch); host_off(own, 0.5f); if (!n) n = own; }   /* (fifteen channels: the oldest gives way) */
  if (!n) { if (old->slot == k) used &= ~(1 << old->ch); host_off(old, 0.5f); n = old; }
  for (int c = 2; c <= 16; c++) if (!(used >> c & 1) && (!ch || (int32_t)(q->left[c] - q->left[ch]) < 0)) ch = c;
  n->id = id; n->age = ++hs_count; n->slot = k; n->ch = ch; n->note = note; n->track = track; n->two = nt_two;
  n->bend = n->press = n->slide = 0; n->strike = f_clamp(strike, 0.0f, 1.0f);
#ifdef AG_TWO
  if (q->two != nt_two) { q->two = nt_two; q->gl = q->gr = -1.0f; }
#endif
  if (q->track != track) { q->track = track; q->gl = q->gr = -1.0f; }
  q->held++; q->live = (int)(HOST_TAIL * SR);
  int at = host_when(q);                                   /* (what the finger of the note before left on the channel goes first) */
  q->h.say(q->h.ctx, AGH_BEND, at, ch, 0, 0); q->h.say(q->h.ctx, AGH_PRESS, at, ch, 0, 0); q->h.say(q->h.ctx, AGH_SLIDE, at, ch, 0, 0);
#ifdef AG_SHAPE
  if (TR[KN(n)].shaped) { const float k = TR[KN(n)].sh[AGK_STRIKE]; strike = f_clamp(strike, 0.0f, 1.0f); strike = k < 0 ? shape_strike(strike, k) : strike * (1.0f - k * (1.0f - strike)); }
#endif
  q->h.say(q->h.ctx, AGH_ON, at, ch, note, f_clamp(strike, 0.0f, 1.0f));
}
static void host_all_off(int track, int two, int hard)     /* a track's notes, those of its second sound or of its first (track -1: every one) */
{
  for (int i = 0; i < AG_VOICES; i++) if (HN[i].id && (track < 0 || (HN[i].track == track && HN[i].two == two))) host_off(&HN[i], 0.5f);
  if (hard) for (int k = 0; k < HOSTS; k++) if (HS[k].on && HS[k].live > 0) HS[k].h.say(HS[k].h.ctx, AGH_QUIET, HS[k].at, 0, 0, 0);   /* (its own echoes ring out: asked no more, it would keep them for the next note) */
}
static void host_cut(int slot)                             /* the slot's instrument goes: nothing asks for it again */
{
  for (int i = 0; i < AG_VOICES; i++) if (HN[i].id && HN[i].slot == slot) HN[i].id = 0;
  memset(&HS[slot], 0, sizeof HS[slot]);
}
#endif

void ag_note_on(uint32_t id, int track, int note, float strike)
{
  track &= 3;
#ifdef AG_TWO
  if (nt_two && !ag_two(track)) { nt_two = 0; ag_note_on(id, track, note, strike); nt_two = 1; return; }   /* (there is none) */
#endif
  if (note < 0) note = 0;
  if (note > 127) note = 127;
#ifdef AG_NOTE_HOOK
  AG_NOTE_HOOK(1, id, track, note, strike);
#endif
  const ag_sound *s = track_sound(track);
  voice *v;
#ifdef AG_PUNCH
  if (s->kit == KIT_PUNCH) { pn_on(id, track | nt_two << 2, drum_of(note)); return; }
#endif
#ifdef AG_HOST_SLOTS
  { int k = host_at(s); if (k >= 0) { host_on(k, id, track, note, strike); return; } }
#endif
#ifdef AG_PARTS
  if (s->kit && PT_ON[track] && !nt_two) {                            /* a pad as its part: any kit's pad, with its own knobs */
    int p = drum_of(note);
    const part_t *pp = &PT[track][p];
    const ag_sound *ps = pp->sound >= 0 ? SND(pp->sound) : s;
    int src = pp->pad & 15;
    if (!ps->kit) { ps = s; src = p; }                     /* (its kit is no longer there: the track's own pad) */
    if (pp->role == AGR_HAT)                               /* a closed hat chokes the open ones */
      for (int i = 0; i < AG_VOICES; i++)
        if (V[i].on && V[i].track == track && V[i].part && PT[track][V[i].part - 1].role == AGR_OPEN) V[i].choke = 1;
    v = &V[voice_alloc(track)];
    voice_start(v, ps, track, 36 + src, strike, id);
    if (v->on) {
      v->part = (uint8_t)(p + 1); v->note = (int8_t)(36 + p);   /* (the screen lights the pad it was played on) */
      v->pdg = 1; v->psg = 1; v->plg = part_level(pp->level);
    }
    return;
  }
#endif
  if (s->kit) {
    int d = drum_of(note);
    if (s->wa != W_SMP && (d == 6 || d == 8))              /* a closed hat chokes the open one */
      for (int i = 0; i < AG_VOICES; i++) if (V[i].on && V[i].kit && V[i].track == track && TWO_IS(&V[i], nt_two) && V[i].drum == 10) V[i].choke = 1;
    v = &V[voice_alloc(track)];
    voice_start(v, s, track, note, strike, id);
    return;
  }
  if (s->mono) {
    const int hk = track + nt_two * AG_TRACKS;
    held_drop(hk, id);
    if (held_n[hk] >= AG_HELD) { for (int i = 1; i < AG_HELD; i++) HELD[hk][i - 1] = HELD[hk][i]; held_n[hk]--; }
    held_t *h = &HELD[hk][held_n[hk]++];
    h->id = id; h->note = (int8_t)note; h->press = 0; h->slide = 0; h->bend = 0;
    v = mono_voice(track, s);
    if (v && v->gate) {                                    /* legato: the voice glides to the new note */
      v->id = id; v->note = (int8_t)note; v->target = (float)(note + s->oct);
      v->press_t = 0; touch_at(v, 0, 0); v->landed = 1; v->strike = f_clamp(strike, 0.0f, 1.0f);
#ifdef AG_PRESS
      lean_land(v);
#endif
      glide_time(v);
      return;
    }
    if (v) {                                               /* still ringing out: struck again, gliding from where it was */
      float from = v->pitch;
#ifdef AG_SPARE
      if (ag_prm.spare > 0) {                              /* (with voices kept back, in one of its own: struck again in
                                                              its place the note before is cut off as any other, a
                                                              click on a bass. So too when it is on its way out for
                                                              another track's note. What a voice struck again in its
                                                              place keeps of the note before, the new one is handed:
                                                              so the note is the one it would have been, and only the
                                                              one before ends otherwise) */
        float lv = v->e1, ph[4] = { v->pha, v->pha2, v->phb, v->phs }; uint32_t nz = v->nz;
        voice_leave(v); v = &V[voice_alloc(track)];
        v->pha = ph[0]; v->pha2 = ph[1]; v->phb = ph[2]; v->phs = ph[3]; v->nz = nz;   /* (voice_start goes on from them) */
        voice_start(v, s, track, note, strike, id);
        if (v->on && !v->kit) v->e1 = lv;                  /* (as voice_start keeps it: a kit's voice none) */
      } else
#endif
      voice_start(v, s, track, note, strike, id);
      glide_time(v);
      if (v->gtime > 0) v->pitch = from;
      return;
    }
  }
  v = &V[voice_alloc(track)];
  voice_start(v, s, track, note, strike, id);
  if (s->mono) glide_time(v);
}
uint32_t ag_note_age(void) { return v_age; }
void ag_note_on_from(uint32_t id, int track, int note, float strike, int from, float secs, uint32_t before)
{
  track &= 3;
#ifdef AG_TWO
  if (nt_two && !ag_two(track)) { nt_two = 0; ag_note_on_from(id, track, note, strike, from, secs, before); nt_two = 1; return; }
#endif
  const ag_sound *s = track_sound(track);
  if (s->kit || s->mono || secs < 0.01f) { ag_note_on(id, track, note, strike); return; }
#ifdef AG_HOST_SLOTS
  if (host_at(s) >= 0) { ag_note_on(id, track, note, strike); return; }
#endif
  if (note < 0) note = 0;
  if (note > 127) note = 127;
  voice *o = 0, *v;
  for (int i = 0; i < AG_VOICES; i++) {                    /* the youngest that plays it */
    voice *w = &V[i];
    if (!w->on || w->kit || w->track != track || !TWO_IS(w, nt_two) || !SAME_SOUND(w->s, s) || w->note != from || (int32_t)(before - w->age) < 0) continue;
#ifdef AG_SPARE
    if (w->leave) continue;                                /* (one on its way out is no note to go on from) */
#endif
    if (!o || (int32_t)(w->age - o->age) > 0) o = w;
  }
  float off = (float)(from - note) + (o ? o->sl + o->bend : 0.0f);
  if (o && s->wa != W_SMP) {                               /* its voice goes on: its oscillators, filter and level as they are */
#ifdef AG_NOTE_HOOK
    AG_NOTE_HOOK(1, id, track, note, strike);
#endif
    v = o;
    v->id = id; v->age = ++v_age; v->gate = 1; v->note = (int8_t)note; v->strike = f_clamp(strike, 0.0f, 1.0f);
    v->pitch = v->target = (float)(note + s->oct);
    v->press_t = 0; v->lift = 0;
    v->bend = v->bend_t = 0; v->bend_n = 0;                /* (where its finger had bent it is in the slide now) */
    v->slide_n = finger_line(0, 0.0f, &v->slide, &v->slide_t, &v->slide_i);   /* (it sounds: the new finger's place comes
                                                              to it as any place does, in a line) */
    v->st1 = 1; v->st2 = 1;                                /* (struck again, from the level it has) */
#ifdef AG_PRESS
    lean_land(v);
#endif
    env_times(v);
  } else {
    uint32_t oa = o ? o->age : 0;
    ag_note_on(id, track, note, strike);
    v = voice_of(id);
#ifdef AG_SPARE
    if (o && o->leave) o = 0;                              /* (it gave way to this very note: on its way out already,
                                                              and sooner than voice_fade would have it) */
#endif
    if (o && o->on && o->age == oa) { voice_release(o, 0.5f); voice_fade(o, 0.05f); }   /* (else the new note took its voice) */
    if (!v) return;
  }
  v->sl_from = v->sl = off; v->sl_q = 1.0f; v->sl_i = (float)AG_SUB / (secs * SR);
}
#ifdef AG_HOST_SLOTS
#ifdef AG_SHAPE
static float host_touch(const hnote *n, int what, float v)
{
  const trk_t *t = &TR[KN(n)];
  return !t->shaped ? v : what == AGH_PRESS ? f_clamp(v * (1.0f + t->sh[AGK_PRESS]), 0.0f, 1.0f) : what == AGH_SLIDE ? f_clamp(v * (1.0f + t->sh[AGK_SLIDE]), -1.0f, 1.0f) : v;
}
#else
#define host_touch(n, what, v) (v)
#endif
#define HOST_TOUCH(what, field, value) { hnote *n = host_note(id); if (n) { n->field = (value); HS[n->slot].h.say(HS[n->slot].h.ctx, what, HS[n->slot].at, n->ch, n->note, host_touch(n, what, n->field)); return; } }
#else
#define HOST_TOUCH(what, field, value)
#endif
#ifdef AG_PUNCH
#define PUNCH_TOUCH(field, value) { pn_touch *n = pn_find(id); if (n) { n->field = (value); if (n->pad >= PU_FX) pn_fx(n->pad); return; } }
#else
#define PUNCH_TOUCH(field, value)
#endif
void ag_note_bend(uint32_t id, float semis)
{
  PUNCH_TOUCH(bend, semis)
  HOST_TOUCH(AGH_BEND, bend, semis)
  held_t *h = held_find(id, 0); if (h) h->bend = semis;
  voice *v = voice_of(id); if (v) v->bend_n = finger_line(v->landed, semis, &v->bend, &v->bend_t, &v->bend_i);
}
void ag_note_press(uint32_t id, float p)
{
  p = f_clamp(p, 0.0f, 1.0f);
  PUNCH_TOUCH(press, p)
  HOST_TOUCH(AGH_PRESS, press, p)
  held_t *h = held_find(id, 0); if (h) h->press = p;
  voice *v = voice_of(id); if (v) v->press_t = p;
}
void ag_note_slide(uint32_t id, float sl)
{
  sl = f_clamp(sl, -1.0f, 1.0f);
  PUNCH_TOUCH(slide, sl)
  HOST_TOUCH(AGH_SLIDE, slide, sl)
  held_t *h = held_find(id, 0); if (h) h->slide = sl;
  voice *v = voice_of(id); if (v) v->slide_n = finger_line(v->landed, sl, &v->slide, &v->slide_t, &v->slide_i);
}
#ifdef AG_PRESS
/* the finger has left and the pedal holds its note: its last pressure stays, but nobody leans on it any more */
void ag_note_left(uint32_t id) { voice *v = voice_of(id); if (v) v->gone = 1; }
#endif
void ag_note_off(uint32_t id, float lift)
{
  int t = -1;
  if (!id) return;
#ifdef AG_NOTE_HOOK
  AG_NOTE_HOOK(0, id, -1, -1, lift);
#endif
#ifdef AG_PUNCH
  { pn_touch *n = pn_find(id); if (n) pn_drop(n); }        /* (and on: a voice may have the same id) */
#endif
#ifdef AG_HOST_SLOTS
  { hnote *n = host_note(id); if (n) host_off(n, lift); }   /* (and on: a voice of the engine's own may have the same id) */
#endif
  if (held_find(id, &t)) held_drop(t, id);
  voice *v = voice_of(id);
  if (!v) return;
  /* back to the note held before, legato: unless that one has a voice of its own still, begun in the sound the track had then
     (a letter's sound comes under held fingers). Two voices of one name, and its finger would let only one of them go */
#ifdef AG_LOOP_SLOTS
  const int apart = held_n[KN(v)] > 0 && voice_of(HELD[KN(v)][held_n[KN(v)] - 1].id) != 0;
#else
  enum { apart = 0 };                                      /* (no letters) */
#endif
  if (v->mono && held_n[KN(v)] > 0 && !apart) {
    held_t *h = &HELD[KN(v)][held_n[KN(v)] - 1];
    v->id = h->id; v->note = h->note; v->target = (float)(h->note + v->s->oct);
    v->press_t = h->press; touch_at(v, h->bend, h->slide);
#ifdef AG_PRESS
    lean_land(v);
#endif
    glide_time(v);
    return;
  }
  voice_release(v, lift);
}
void ag_all_off(int hard)
{
  for (int t = 0; t < KNOBS; t++) held_n[t] = 0;
#ifdef AG_PUNCH
  pn_all_off(-1);
#endif
#ifdef AG_HOST_SLOTS
  host_all_off(-1, 0, hard);
#endif
  for (int i = 0; i < AG_VOICES; i++) {
    voice *v = &V[i];
    if (!v->on) continue;
    if (hard) { v->on = 0; continue; }
    v->press_t = 0;
    voice_release(v, 0.5f);
  }
}
void ag_track_off(int track)
{
#ifdef AG_TWO
  const int two = track >> 2 & 1;
#else
  enum { two = 0 };
#endif
  held_n[(track & 3) + two * AG_TRACKS] = 0;
#ifdef AG_PUNCH
  pn_all_off((track & 3) | two << 2);
#endif
#ifdef AG_HOST_SLOTS
  host_all_off(track & 3, two, 0);
#endif
  for (int i = 0; i < AG_VOICES; i++) if (V[i].on && V[i].track == (track & 3) && TWO_IS(&V[i], two)) voice_release(&V[i], 0.5f);
}

/* ================================================================ rendering ====================================== */
enum { B_L, B_R, B_CHO, B_DLY, B_REV,
#ifdef AG_HUB
       B_L2, B_R2,                                         /* (only here: they are 4 KB an instrument has no room for) */
#endif
       B_N,
#ifdef AG_HOST_SLOTS
       B_ALL = B_N + 5 * AG_TRACKS                         /* a player an effect works on has these five to itself */
#else
       B_ALL = B_N
#endif
};
#ifdef AG_HOST_SLOTS
static uint32_t ins_on;                                    /* the players an effect of the host's works on, a bit each */
#define INS_ON ins_on
#define TO(track, k) (ins_on >> (track) & 1 ? B_N + 5 * (track) + (k) : (k))
#else
#define INS_ON 0u
#define TO(track, k) (k)
#endif
#ifdef AG_HUB
/* (AG_HUB, T10) the FX pad's whole-pad mask: a bit a track. 1: its dry goes through the shared effects and the FX pad
   (B_L/B_R), as before; 0: its dry goes to the second pair (B_L2/B_R2), summed after the FX pad and before the click.
   0xF (all through) as it comes. */
static int fx_through(int track) { return (ag_prm.fx_mask >> (track & 3)) & 1; }
#define FX_L(track) (TO(track, B_L) != B_L ? TO(track, B_L) : fx_through(track) ? B_L : B_L2)
#define FX_R(track) (TO(track, B_R) != B_R ? TO(track, B_R) : fx_through(track) ? B_R : B_R2)
#else
#define FX_L(track) TO(track, B_L)
#define FX_R(track) TO(track, B_R)
#endif
typedef struct {
  float x[B_ALL][AG_BLOCK]; float pk[AG_TRACKS]; int used[B_ALL];
#ifdef AG_SYNTH_SLOTS
  float tfx[AG_TRACKS][AG_BLOCK];                              /* a preset's own effects: what goes into its track's chain */
  const agb_pfx *tp[AG_TRACKS]; int tused[AG_TRACKS];          /* (whose, the last voice's) */
#endif
} bus_t;
static bus_t BUS[2];
static int blk_frames, blk_sub;
/* The knobs glide a little each block: by three tenths of what is left (the FM-1's blocks of 256 frames and a page's of
   128 were made with that). A host whose blocks are shorter (the native apps', AG_SUB frames each: apple/) says which
   block the three tenths belong to, in frames at 48 kHz (AG_GLIDE_REF), and a block of any length then glides as far
   as that one would in the same time. */
#ifdef AG_GLIDE_REF
static float blk_glide = 0.3f;
#define BLK_GLIDE blk_glide
#else
#define BLK_GLIDE 0.3f
#endif

/* an oscillator, n frames: its step glides from dt0 to dt1 and its place (a wavetable's, a pulse's width) from p0 to
   p1. pm: what modulates its phase (FM), times pmi; a sawtooth or a pulse that is modulated is read plainly */
static void osc_fill(int w, float p0, float p1, float *php, float dt0, float dt1, const float *pm, float pmi, float *out, int n)
{
  float ph = *php, dt = dt0, ddt = (dt1 - dt0) * (1.0f / (float)n);
  int i;
  switch (w) {
  case W_SINE:
    if (pm) for (i = 0; i < n; i++) { dt += ddt; ph += dt; if (ph >= 1) ph -= 1; out[i] = fsin(ph + pm[i] * pmi); }
    else for (i = 0; i < n; i++) { dt += ddt; ph += dt; if (ph >= 1) ph -= 1; out[i] = fsin(ph); }
    break;
  case W_TRI:
    for (i = 0; i < n; i++) {
      dt += ddt; ph += dt; if (ph >= 1) ph -= 1;
      float x = pm ? ph + pm[i] * pmi : ph; x -= (float)(int)x; if (x < 0) x += 1.0f;
      out[i] = 4.0f * (x < 0.5f ? x : 1.0f - x) - 1.0f;
    }
    break;
  case W_SAW:
    if (pm) for (i = 0; i < n; i++) { dt += ddt; ph += dt; if (ph >= 1) ph -= 1; float x = ph + pm[i] * pmi; x -= (float)(int)x; if (x < 0) x += 1.0f; out[i] = 2.0f * x - 1.0f; }
    else for (i = 0; i < n; i++) { dt += ddt; ph += dt; if (ph >= 1) ph -= 1; out[i] = 2.0f * ph - 1.0f - pblep(ph, dt); }
    break;
  case W_PULSE: {
    float wd = 0.5f - 0.46f * f_clamp(p0, 0.0f, 1.0f), dwd = ((0.5f - 0.46f * f_clamp(p1, 0.0f, 1.0f)) - wd) * (1.0f / (float)n);
    for (i = 0; i < n; i++) {
      dt += ddt; ph += dt; if (ph >= 1) ph -= 1; wd += dwd;
      float x = pm ? ph + pm[i] * pmi : ph;
      float dc = 1.0f - 2.0f * wd;                         /* (a narrow pulse sits off the middle: put it back) */
      if (pm) { x -= (float)(int)x; if (x < 0) x += 1.0f; out[i] = (x < wd ? 1.0f : -1.0f) + dc; continue; }
      float o = x < wd ? 1.0f : -1.0f, t2 = x - wd; if (t2 < 0) t2 += 1.0f;
      out[i] = o + pblep(x, dt) - pblep(t2, dt) + dc;
    }
    break;
  }
  default: {                                               /* a wavetable: the version whose harmonics stay under half the rate */
    int tab = w - W_WT; if (tab < 0) tab = 0; if (tab >= FPW_TABLES) tab = FPW_TABLES - 1;
    float top = 0.6f / (dt1 > 1e-6f ? dt1 : 1e-6f);
    int m = 0; while (m < FPW_MIPS - 1 && (float)FPW_HARM[m] > top) m++;
    float w0 = f_clamp(p0, 0.0f, 1.0f) * (float)(FPW_FRAMES - 1), dw = (f_clamp(p1, 0.0f, 1.0f) * (float)(FPW_FRAMES - 1) - w0) * (1.0f / (float)n);
    for (i = 0; i < n; i++) {
      dt += ddt; ph += dt; if (ph >= 1) ph -= 1; w0 += dw;
      int fi = (int)w0; if (fi > FPW_FRAMES - 2) fi = FPW_FRAMES - 2;
      float fw = w0 - (float)fi, x = pm ? ph + pm[i] * pmi : ph;
      x -= (float)(int)x; if (x < 0) x += 1.0f;
      x *= (float)FPW_LEN;
      int xi = (int)x & (FPW_LEN - 1), xj = (xi + 1) & (FPW_LEN - 1); float xf = x - (float)(int)x;
      const int8_t *ta = FPW[tab][fi][m], *tb = FPW[tab][fi + 1][m];
      float ya = (float)ta[xi] + (float)(ta[xj] - ta[xi]) * xf, yb = (float)tb[xi] + (float)(tb[xj] - tb[xi]) * xf;
      out[i] = (ya + (yb - ya) * fw) * (1.0f / 127.0f);
    }
    break;
  }
  }
  *php = ph;
}

#ifdef AG_SYNTH_SLOTS
/* the curve of a fall that is over on time (ag_sound.fall, rel), where q of its time is left: lb is the curve's bend
   in octaves (nothing: a straight line; above: steep first; below: the same turned round), iv = 1 / (2^|lb| - 1) */
static inline float bow(float q, float lb, float iv)
{
  if (lb > 0.0f) return (f_exp2(lb * q) - 1.0f) * iv;
  if (lb < 0.0f) return 1.0f - (f_exp2(-lb * (1.0f - q)) - 1.0f) * iv;
  return q;
}
#endif
/* a synth voice, one control step (n frames from o) into bus b */
static void voice_synth(voice *v, bus_t *b, int o, int n)
{
  const ag_sound *s = v->s;
  const trk_t *t = &TR[KN(v)];
  const float dts = (float)n * ISR;
  float src[S_N], D[D_N], lvl = 1.0f;
  int i;
#ifdef AG_SYNTH_SLOTS
  int holds = 0;                                           /* a touch moves where the level stays (SUS) */
#endif
#ifdef AG_PRESS
  int leans = 0;                                           /* the sound answers to a finger that leans in */
#endif
#ifdef AG_PARTS
  const part_t *pp = v->part ? &PT[v->track][v->part - 1] : 0;
#endif
  if (v->choke && v->st1 && v->st1 != 3) { v->gate = 0; v->st1 = 3; v->r1c = f_coef(0.004f, SR); }   /* (a sampled kit's) */
  /* the touch, the second envelope, the LFO, the vibrato */
  touch_step(v);
  v->t += dts;
  switch (v->st2) {
  case 1: v->e2 += v->a2i; if (v->e2 >= 1.0f) { v->e2 = 1.0f; v->st2 = 2; } break;
#ifdef AG_SYNTH_SLOTS
  case 2:
    if (v->fl2) {                                            /* (over on time: ag_sound.fall2) */
      float lb = (float)(v->fl2 - 64) * (1.0f / 12.0f);
      v->q2 -= v->d2c; if (v->q2 < 0.0f) v->q2 = 0.0f;
      v->e2 = v->sus2 + (1.0f - v->sus2) * bow(v->q2, lb, lb != 0.0f ? 1.0f / (f_exp2(f_abs(lb)) - 1.0f) : 0.0f);
    } else v->e2 = v->sus2 + (v->e2 - v->sus2) * v->d2c;
    break;
  case 3:
    if (v->rl2) {                                            /* (ag_sound.rel2) */
      float lb = (float)(v->rl2 - 64) * (1.0f / 12.0f);
      v->q2 -= v->r2c; if (v->q2 <= 0.0f) { v->q2 = 0.0f; v->e2 = 0; v->st2 = 0; break; }
      v->e2 = v->r20 * bow(v->q2, lb, lb != 0.0f ? 1.0f / (f_exp2(f_abs(lb)) - 1.0f) : 0.0f);
    } else { v->e2 *= v->r2c; if (v->e2 < 1e-4f) { v->e2 = 0; v->st2 = 0; } }
    break;
#else
  case 2: v->e2 = v->sus2 + (v->e2 - v->sus2) * v->d2c; break;
  case 3: v->e2 *= v->r2c; if (v->e2 < 1e-4f) { v->e2 = 0; v->st2 = 0; } break;
#endif
  default: break;
  }
  if (v->sl_q > 0) {                                       /* sliding in from another note, on half a sine */
    v->sl_q -= v->sl_i; if (v->sl_q < 0) v->sl_q = 0;
    v->sl = v->sl_from * (0.5f - 0.5f * fsin(0.5f * v->sl_q + 0.25f));
  }
  for (i = 0; i < S_N; i++) src[i] = 0;
  src[S_STRIKE] = v->strike; src[S_PRESS] = v->press; src[S_SLIDE] = v->slide; src[S_LIFT] = v->gate ? 0.0f : v->lift;
  src[S_M1] = t->mb[0]; src[S_M2] = t->mb[1]; src[S_M3] = t->mb[2];
  src[S_KEY] = ((float)v->note + v->sl - 60.0f) * (1.0f / 24.0f); src[S_RAND] = v->rnd; src[S_ENV2] = v->e2;
  src[S_GLIDE] = f_clamp(f_abs(v->bend) * (1.0f / 12.0f), 0.0f, 1.0f);
#ifdef AG_PRESS
  src[S_LEAN] = v->lean;
#endif
#ifdef AG_SHAPE
  const float *sh = t->shaped ? t->sh : 0;
  if (sh) shape_src(t, src);
#endif
  float lr = s->lrate, lfo = 0;
  if (lr > 0) {                                            /* (its rate can be moved by the matrix: read it first) */
    float lrm = 0, ldm;
    src[S_LFO] = 0;
    lrm = route_sum(s, D_LRATE, src);
    v->lph += lr * f_exp2(3.0f * lrm) * dts;
    if (v->lph >= 1.0f) { v->lph -= (float)(int)v->lph; v->lsh = noise(&v->nz); }
    switch (s->lshape) {
    case L_TRI: lfo = 4.0f * (v->lph < 0.5f ? v->lph : 1.0f - v->lph) - 1.0f; break;
    case L_SQR: lfo = v->lph < 0.5f ? 1.0f : -1.0f; break;
    case L_SH: lfo = v->lsh; break;
    case L_SAW: lfo = 1.0f - 2.0f * v->lph; break;
    default: lfo = fsin(v->lph); break;
    }
    if (s->ldelay > 0 && v->t < 2.0f * s->ldelay) lfo *= v->t < s->ldelay ? 0.0f : (v->t - s->ldelay) / s->ldelay;
    (void)ldm;
  }
  src[S_LFO] = lfo;
  v->vph += 5.5f * dts; if (v->vph >= 1.0f) v->vph -= 1.0f;
  v->tph += 4.7f * dts; if (v->tph >= 1.0f) v->tph -= 1.0f;
  /* the matrix */
  for (i = 0; i < D_N; i++) D[i] = 0;
  for (int r = 0; r < AG_ROUTES + AG_LEANS; r++) {
    const ag_route *rt = &s->rt[r];
    if (!rt->amt) continue;
    float x = src[rt->src], a = (float)rt->amt * 0.01f;
#ifdef AG_SYNTH_SLOTS
    if (rt->sq > 1) x = bent(x, rt->sq); else
#endif
    if (rt->sq) x = x * f_abs(x);
#ifdef AG_PRESS
    leans |= rt->src == S_LEAN;
#endif
#ifdef AG_SYNTH_SLOTS
    if (rt->dst == D_LEVEL && rt->sq >= 16) lvl *= a > 0 ? 1.0f - a + a * x : 1.0f + a * x;   /* (one side of a source: from nothing to all) */
    else
#endif
#ifdef AG_PRESS
    if (rt->dst == D_LEVEL && rt->src == S_LEAN) lvl *= 1.0f + a * x;   /* (more than the sound as it is, never less) */
    else
#endif
    if (rt->dst == D_LEVEL) { float u = is_bi(rt->src) ? 0.5f * (x + 1.0f) : x; lvl *= a > 0 ? 1.0f - a + a * u : 1.0f + a * u; }
    else D[rt->dst] += a * x;
#ifdef AG_SYNTH_SLOTS
    if (rt->dst == D_SUS) holds = 1;
#endif
  }
#ifdef AG_SHAPE
  float lowers = 1.0f;                                     /* (a knob turned down takes away what the sound has of it) */
  if (sh) {
    D[D_CUT] += (s->ftype == F_HP || s->ftype == F_LHP12 || s->ftype == F_LHP24 || s->ftype == F_BP ? 0.25f : 0.6f) * sh[AGK_BRIGHT] + 0.5f * up(sh[AGK_STRIKE]) * (src[S_STRIKE] - 0.75f) + 0.3f * up(sh[AGK_SLIDE]) * v->slide;
    D[D_RES] = shape_of(D[D_RES], s->res, sh[AGK_RES], 0.5f) + 0.25f * up(sh[AGK_SLIDE]) * f_abs(v->slide);
    D[D_DRIVE] = shape_of(D[D_DRIVE], s->drive, sh[AGK_DRIVE], 1.0f) + 0.5f * up(sh[AGK_PRESS]) * v->press;
    D[D_SUB] = shape_of(D[D_SUB], s->sub, sh[AGK_SUB], 0.6f);
    if (s->wa != W_NONE || s->wb != W_NONE) D[D_NOISE] = shape_of(D[D_NOISE], s->noise, sh[AGK_AIR], 0.5f);   /* (a sound that is only noise keeps it) */
    D[D_DET] += sh[AGK_DETUNE] > 0 ? sh[AGK_DETUNE] : sh[AGK_DETUNE] * 0.02f * (s->spread > s->det ? s->spread : s->det);
    D[D_VIB] = shape_of(D[D_VIB], 0, sh[AGK_VIBRATO], 0.6f) + 0.4f * up(sh[AGK_GLIDE]) * f_clamp(f_abs(v->bend) * (1.0f / 12.0f), 0.0f, 1.0f);
    D[D_TREM] = shape_of(D[D_TREM], 0, sh[AGK_TREMOLO], 1.0f);
    D[D_SUS] += sh[AGK_HOLD]; if (v->hold) holds = 1;
    if (sh[AGK_STRIKE] > 0) lowers = f_exp2(-2.0f * sh[AGK_STRIKE] * (1.0f - f_sqrt(f_clamp(v->strike, 0.0f, 1.0f))));   /* (up to 12 dB more between soft and hard) */
  }
#endif
#ifdef AG_SYNTH_SLOTS
  float ld = 1.0f - s->lzero + D[D_LDEPTH]; if (ld < 0) ld = 0;
  float e2s = 1.0f - s->e2zero + D[D_E2]; if (e2s < 0) e2s = 0;
#else
  float ld = 1.0f + D[D_LDEPTH]; if (ld < 0) ld = 0;
  float e2s = 1.0f + D[D_E2]; if (e2s < 0) e2s = 0;
#endif
  float e2 = v->e2 * e2s;
  /* pitch */
  if (v->mono && v->gtime > 0.0005f) {
    float k = 1.0f - f_coef(v->gtime * 0.5f, SR / (float)n);
    v->pitch += (v->target - v->pitch) * k;
    if (f_abs(v->target - v->pitch) < 0.001f) v->pitch = v->target;
  } else v->pitch = v->target;
  float vib = f_clamp(D[D_VIB], 0.0f, 2.0f) * fsin(v->vph);
#ifdef AG_SHAPE
  const float lvib = sh && sh[AGK_VIBRATO] < 0 ? s->lvib * (1.0f + sh[AGK_VIBRATO]) : s->lvib;
#else
  const float lvib = s->lvib;
#endif
  float p = v->pitch + v->sl + v->bend + s->e2pitch * e2 + lvib * ld * lfo + D[D_PITCH] * 12.0f + D[D_FINE] + vib;
#ifdef AG_PARTS
  if (pp) p += pp->pitch;
#endif
  float f = f_mtof(p); if (f > SR * 0.45f) f = SR * 0.45f;
  float dta = f * ISR;
  if (v->dta <= 0) v->dta = dta;
  float rb = f_exp2((s->semi + (s->det + D[D_DET] * 50.0f) * 0.01f) * (1.0f / 12.0f));
  float dtb = dta * rb; if (dtb > 0.45f) dtb = 0.45f;
  if (v->dtb <= 0) v->dtb = dtb;
  /* the source */
  float pos = f_clamp(s->pos + s->e2pos * e2 + s->lpos * ld * lfo + D[D_POS], 0.0f, 1.0f);
  if (!v->cset) v->pos0 = pos;
  float mix = f_clamp(s->mix + D[D_MIX], 0.0f, 1.0f), fm = s->fm + s->e2fm * e2 + D[D_FM] * 4.0f; if (fm < 0) fm = 0;
  float sub = f_clamp(s->sub + D[D_SUB], 0.0f, 1.0f), nl = f_clamp(s->noise + D[D_NOISE], 0.0f, 1.0f);
  float spread = s->spread + D[D_DET] * 50.0f; if (spread < 0) spread = 0;
  float oa[AG_SUB], ob[AG_SUB], x[AG_SUB];
#ifdef AG_PCM
  float oR[AG_SUB], xR[AG_SUB], xpre[AG_SUB], yR[AG_SUB]; int two = 0;   /* a stereo sample's right channel */
#endif
  int hasb = s->wb != W_NONE && (mix > 0.0005f || fm > 0.0005f);
  if (hasb) osc_fill(s->wb, v->pos0, pos, &v->phb, v->dtb, dtb, 0, 0, ob, n);
  if (s->wa == W_SMP) {
#ifdef AG_PCM
    if (v->smp) two = smp_fill(v, v->dta * v->smpk, dta * v->smpk, oa, oR, n) == 2; else for (i = 0; i < n; i++) oa[i] = 0;
#else
    if (v->smp) smp_fill(v, v->dta * v->smpk, dta * v->smpk, oa, n); else for (i = 0; i < n; i++) oa[i] = 0;
#endif
  } else if (s->wa != W_NONE) {
    osc_fill(s->wa, v->pos0, pos, &v->pha, v->dta, dta, hasb && fm > 0.0005f ? ob : 0, fm * 0.25f, oa, n);
#ifdef AG_SHAPE
    if (s->spread <= 0 && sh && sh[AGK_DETUNE] > 0) {      /* (a sound that has no pair gets one, which comes in over the knob's first fifth) */
      float r2 = f_exp2(spread * (1.0f / 1200.0f)), w = v->cset ? v->pair : f_clamp(5.0f * sh[AGK_DETUNE], 0.0f, 1.0f), a2[AG_SUB];
      const float dw = (f_clamp(5.0f * sh[AGK_DETUNE], 0.0f, 1.0f) - w) * (1.0f / (float)n);
      osc_fill(s->wa, v->pos0, pos, &v->pha2, v->dta * r2, dta * r2, hasb && fm > 0.0005f ? ob : 0, fm * 0.25f, a2, n);
      for (i = 0; i < n; i++) { w += dw; oa[i] = (oa[i] + a2[i] * w) * (1.0f - 0.3f * w); }
      v->pair = w;
    }
#endif
    if (s->spread > 0) {                                   /* the unison pair: a second A, spread cents above */
      float r2 = f_exp2(spread * (1.0f / 1200.0f)), a2[AG_SUB];
      osc_fill(s->wa, v->pos0, pos, &v->pha2, v->dta * r2, dta * r2, hasb && fm > 0.0005f ? ob : 0, fm * 0.25f, a2, n);
      for (i = 0; i < n; i++) oa[i] = (oa[i] + a2[i]) * 0.7f;
    }
  } else for (i = 0; i < n; i++) oa[i] = 0;
  {
    float ma = s->wa != W_NONE ? 1.0f - (hasb ? mix : 0.0f) : 0.0f, mb = hasb ? mix : 0.0f;
    for (i = 0; i < n; i++) x[i] = oa[i] * ma + ob[i] * mb;
    if (!hasb) for (i = 0; i < n; i++) x[i] = oa[i] * ma;
#ifdef AG_PCM
    if (two) for (i = 0; i < n; i++) xR[i] = oR[i] * ma + (hasb ? ob[i] * mb : 0.0f);
    if (two) for (i = 0; i < n; i++) xpre[i] = x[i];
#endif
  }
  if (sub > 0.0005f) { float ph = v->phs, d0 = v->dta * 0.5f, dd = (dta - v->dta) * 0.5f / (float)n; for (i = 0; i < n; i++) { d0 += dd; ph += d0; if (ph >= 1) ph -= 1; x[i] += fsin(ph) * sub; } v->phs = ph; }
  if (nl > 0.0005f) { uint32_t nz = v->nz; for (i = 0; i < n; i++) x[i] += noise(&nz) * nl; v->nz = nz; }
#ifdef AG_PCM
  if (two) for (i = 0; i < n; i++) xR[i] += x[i] - xpre[i];  /* (the sub and the noise, in both channels) */
#endif
  v->dta = dta; v->dtb = dtb; v->pos0 = pos;
  /* drive */
  float drive = f_clamp(s->drive + D[D_DRIVE], 0.0f, 1.0f);
  if (drive > 0.002f) {
    float dg = 1.0f + 6.0f * drive, idg = 1.0f / f_sqrt(dg);
    for (i = 0; i < n; i++) x[i] = f_tanh(x[i] * dg) * idg;
#ifdef AG_PCM
    if (two) for (i = 0; i < n; i++) xR[i] = f_tanh(xR[i] * dg) * idg;
#endif
  }
  /* the filter: its coefficients glide across the step */
  float cutn = s->cut + s->ktrk * ((float)v->note - 60.0f) + s->e2cut * e2 + s->lcut * ld * lfo + D[D_CUT] * 60.0f;
  float res = f_clamp(s->res + D[D_RES], 0.0f, 1.0f);
  svfc c; int ft = s->ftype;
#ifdef AG_SHAPE
  if (ft == F_OFF && sh && (sh[AGK_BRIGHT] < 0 || sh[AGK_RES] > 0 || sh[AGK_SLIDE] > 0 || sh[AGK_STRIKE] > 0)) { ft = F_LP; cutn = 132.0f + D[D_CUT] * 60.0f; }   /* (open as it was made) */
#endif
  if (ft != F_OFF) {
#ifdef AG_SYNTH_SLOTS
    if (ft >= F_LAD12) lad_set(&c, ft, f_mtof(f_clamp(cutn, 0.0f, 136.0f)), res); else
#endif
    svf_set(&c, f_mtof(f_clamp(cutn, 0.0f, 136.0f)), 0.5f * f_exp2(res * 4.3f));
#ifdef AG_SHAPE
    if (v->cset && v->ck == 0) {                           /* (it gets a filter while it sounds: from wide open, with the sound in it) */
      svfc w; svf_set(&w, f_mtof(136.0f), 0.5f);
      v->ck = w.k; v->ca1 = w.a1; v->ca2 = w.a2; v->ca3 = w.a3; v->f1 = 0; v->f2 = x[0];
#ifdef AG_PCM
      v->j1 = 0; v->j2 = two ? xR[0] : 0;
#endif
    }
#endif
    if (!v->cset) { v->ck = c.k; v->ca1 = c.a1; v->ca2 = c.a2; v->ca3 = c.a3; }
  }
#ifdef AG_SHAPE
  const int was = v->cset;                                 /* (not its first step) */
#endif
  v->cset = 1;
  /* the level: the envelope a frame at a time, the gain gliding across the step */
  float trem = 1.0f - f_clamp(D[D_TREM], 0.0f, 1.0f) * 0.5f * (1.0f + fsin(v->tph));
#ifdef AG_SHAPE
  if (sh && sh[AGK_TREMOLO] < 0) ld *= 1.0f + sh[AGK_TREMOLO];   /* (its LFO's share of it, which comes last) */
#endif
  float lamp = 1.0f - f_clamp(s->lamp * ld, 0.0f, 1.0f) * 0.5f * (1.0f + lfo);
#ifdef AG_PRESS
  float hit = strike_gain(v->strike);
#ifdef AG_SHAPE
  if (sh) hit = strike_gain(src[S_STRIKE]) * lowers;
#endif
  if (leans) hit += (1.0f - hit) * 0.7f * v->lean * v->lean;   /* (a note struck softly swells nearly as far as a hard one) */
  float g = s->gain * hit * lvl * trem * lamp * t->gain;
#else
  float g = s->gain * strike_gain(v->strike) * lvl * trem * lamp * t->gain;
#endif
  if (g < 0) g = 0;
  float pan = f_clamp(s->pan + t->pan + D[D_PAN], -1.0f, 1.0f);
  float gl = fsin((pan + 1.0f) * 0.125f + 0.25f) * 1.41421f, gr = fsin((pan + 1.0f) * 0.125f) * 1.41421f;
  float sp = 1.0f + D[D_SPACE]; if (sp < 0) sp = 0;
  float sc = s->cho, sd = s->dly * sp * space_g, sr = s->rev * sp * space_g;
#ifdef AG_SHAPE
  if (sh) { sc = shape_send(sc, sh[AGK_CHORUS], 0.6f); sd = shape_send(s->dly * sp, sh[AGK_ECHO], 0.4f) * space_g; sr = shape_send(s->rev * sp, sh[AGK_ROOM], 0.6f) * space_g; }
#endif
  float g0 = v->g, dg = (g - g0) * (1.0f / (float)n);
  float gl0 = v->gl, dgl = (gl - gl0) * (1.0f / (float)n), gr0 = v->gr, dgr = (gr - gr0) * (1.0f / (float)n);
  float e1 = v->e1, sus = v->sus1, a1i = v->a1i, d1c = v->d1c, r1c = v->r1c; int st = v->st1;
#ifdef AG_SYNTH_SLOTS
  /* A touch that moves where the level stays (the pressure that holds a struck sound up, as the synth presets of the
     packs have it). The fall is from the top to wherever that is at the moment, so once the sound has fallen the
     level is the touch's own, up and down with it (a hundredth of a second behind, gliding across the step). */
  float q1 = v->q1, dsus = 0;
  /* a fall or a release that is over on time (ag_sound.fall, rel): q1 goes from 1 to 0 in a straight line, and the
     level by a curve of it */
  const int fl = v->fl, rl = v->rl;
  const float lbd = fl ? (float)(fl - 64) * (1.0f / 12.0f) : 0.0f, ivd = lbd != 0.0f ? 1.0f / (f_exp2(f_abs(lbd)) - 1.0f) : 0.0f;
  const float lbr = rl ? (float)(rl - 64) * (1.0f / 12.0f) : 0.0f, ivr = lbr != 0.0f ? 1.0f / (f_exp2(f_abs(lbr)) - 1.0f) : 0.0f;
  const float r0 = v->r0;
  if (holds) {
    float to = f_clamp(sus + D[D_SUS], 0.0f, 1.0f);
    sus = v->susn; v->susn = snap0(sus + (to - sus) * 0.07f);
    dsus = (v->susn - sus) * (1.0f / (float)n);
  }
#endif
  float i1 = v->f1, i2 = v->f2, i3 = v->f3, i4 = v->f4, v1, v2, k = v->ck, A1 = v->ca1, A2 = v->ca2, A3 = v->ca3;
  float dk = 0, dA1 = 0, dA2 = 0, dA3 = 0;
  if (ft != F_OFF) { float in = 1.0f / (float)n; dk = (c.k - k) * in; dA1 = (c.a1 - A1) * in; dA2 = (c.a2 - A2) * in; dA3 = (c.a3 - A3) * in; }
  float *L = b->x[FX_L(v->track)] + o, *R = b->x[FX_R(v->track)] + o, y[AG_SUB];
#ifdef AG_PCM
  float j1 = v->j1, j2 = v->j2, j3 = v->j3, j4 = v->j4;
#endif
  for (i = 0; i < n; i++) {
    float in = x[i], out;
    k += dk; A1 += dA1; A2 += dA2; A3 += dA3;
    switch (ft) {
    case F_LP: SVF_STEP(i1, i2, A1, A2, A3, in, v1, v2); out = v2; break;
    case F_LP24: SVF_STEP(i1, i2, A1, A2, A3, in, v1, v2); { float w1, w2; SVF_STEP(i3, i4, A1, A2, A3, v2, w1, w2); out = w2; } break;
    case F_BP: SVF_STEP(i1, i2, A1, A2, A3, in, v1, v2); out = v1 * (0.5f + 0.5f * k); break;
    case F_HP: SVF_STEP(i1, i2, A1, A2, A3, in, v1, v2); out = in - k * v1 - v2; break;
#ifdef AG_SYNTH_SLOTS
    case F_LAD12: case F_LAD24: case F_LHP12: case F_LHP24: LAD_STEP(i1, i2, i3, i4, k, A1, A2, ft, in, out); break;
#endif
    default: out = in; break;
    }
#ifdef AG_PCM
    float outR = 0;
    if (two) {                                             /* the right channel, through the same filter */
      float inR = xR[i], u1, u2;
      switch (ft) {
      case F_LP: SVF_STEP(j1, j2, A1, A2, A3, inR, u1, u2); outR = u2; break;
      case F_LP24: SVF_STEP(j1, j2, A1, A2, A3, inR, u1, u2); { float w1, w2; SVF_STEP(j3, j4, A1, A2, A3, u2, w1, w2); outR = w2; } break;
      case F_BP: SVF_STEP(j1, j2, A1, A2, A3, inR, u1, u2); outR = u1 * (0.5f + 0.5f * k); break;
      case F_HP: SVF_STEP(j1, j2, A1, A2, A3, inR, u1, u2); outR = inR - k * u1 - u2; break;
#ifdef AG_SYNTH_SLOTS
      case F_LAD12: case F_LAD24: case F_LHP12: case F_LHP24: LAD_STEP(j1, j2, j3, j4, k, A1, A2, ft, inR, outR); break;
#endif
      default: outR = inR; break;
      }
    }
#endif
    switch (st) {
    case 1: e1 += a1i; if (e1 >= 1.0f) { e1 = 1.0f; st = 2; } break;
#ifdef AG_SYNTH_SLOTS
    case 2:
      if (fl) {
        sus += dsus;
        if (q1 > 0.0f) { q1 -= d1c; if (q1 < 0.0f) q1 = 0.0f; e1 = sus + (1.0f - sus) * bow(q1, lbd, ivd); }
        else e1 = sus;
      }
      else if (holds) { sus += dsus; q1 *= d1c; e1 = sus + (1.0f - sus) * q1; }
      else e1 = sus + (e1 - sus) * d1c;
      break;
    case 3:
      if (rl) { q1 -= r1c; if (q1 < 0.0f) q1 = 0.0f; e1 = r0 * bow(q1, lbr, ivr); }
      else e1 *= r1c;
      break;
#else
    case 2: e1 = sus + (e1 - sus) * d1c; break;
    case 3: e1 *= r1c; break;
#endif
    default: e1 = 0; break;
    }
    g0 += dg;
    y[i] = out * e1 * g0;
#ifdef AG_PCM
    yR[i] = outR * e1 * g0;
#endif
  }
#ifdef AG_PARTS
  if (pp && !part_post(v, pp, y, two ? yR : 0, n, v->smp)) st = 0;
#endif
#ifdef AG_SYNTH_SLOTS
  if (s->pfx) {                                            /* a preset's own effects: the voice goes through its track's chain */
    const agb_pfx *p = &PFX[s->pfx - 1];
    const float e = sp * space_g;                          /* (SPACE scales what they add, as it does the shared sends: none at 0) */
    float *F = b->tfx[v->track] + o, pf = p->fx * e, pd = p->dry;
    if (p->on & 1) pd *= 1.0f - 0.7f * p->ch_amt * p->ch_amt * f_clamp(e, 0.0f, 1.0f);   /* (the dry gives way to the chorus, here, where it is panned) */
    if (!b->tused[v->track]) { int nf = blk_sub * AG_SUB; for (i = 0; i < nf; i++) b->tfx[v->track][i] = 0; }
    for (i = 0; i < n; i++) { F[i] += y[i] * pf; y[i] *= pd; }
    b->tused[v->track] = 1; b->tp[v->track] = p;
  }
#endif
#ifdef AG_PCM
  if (two) {                                               /* a stereo sample: the pan a balance; the sends get both, as one */
    for (i = 0; i < n; i++) { gl0 += dgl; gr0 += dgr; L[i] += y[i] * gl0; R[i] += yR[i] * gr0; y[i] = 0.5f * (y[i] + yR[i]); }
    v->j1 = snap0(j1); v->j2 = snap0(j2); v->j3 = snap0(j3); v->j4 = snap0(j4);
  } else
#endif
  for (i = 0; i < n; i++) { gl0 += dgl; gr0 += dgr; L[i] += y[i] * gl0; R[i] += y[i] * gr0; }
#ifdef AG_SHAPE
  if (sh) {                                                /* (the sends glide with their knobs) */
    const float to[3] = { sc, sd, sr };
    for (int j = 0; j < 3; j++) {
      float q = was ? v->snd[j] : to[j]; const float dq = (to[j] - q) * (1.0f / (float)n);
      v->snd[j] = to[j];
      if (q <= 0.001f && to[j] <= 0.001f) continue;
      const int bus = TO(v->track, B_CHO + j); float *S = b->x[bus] + o;
      for (i = 0; i < n; i++) { q += dq; S[i] += y[i] * q; }
      b->used[bus] = 1;
    }
    sc = sd = sr = 0;
  } else { v->snd[0] = sc; v->snd[1] = sd; v->snd[2] = sr; }
#endif
  if (sc > 0.001f) { int k = TO(v->track, B_CHO); float *C = b->x[k] + o; for (i = 0; i < n; i++) C[i] += y[i] * sc; b->used[k] = 1; }
  if (sd > 0.001f) { int k = TO(v->track, B_DLY); float *E = b->x[k] + o; for (i = 0; i < n; i++) E[i] += y[i] * sd; b->used[k] = 1; }
  if (sr > 0.001f) { int k = TO(v->track, B_REV); float *Q = b->x[k] + o; for (i = 0; i < n; i++) Q[i] += y[i] * sr; b->used[k] = 1; }
  v->f1 = snap0(i1); v->f2 = snap0(i2); v->f3 = snap0(i3); v->f4 = snap0(i4);
  v->ck = k; v->ca1 = A1; v->ca2 = A2; v->ca3 = A3;
  v->g = g; v->gl = gl; v->gr = gr; v->e1 = e1; v->st1 = (uint8_t)st;
#ifdef AG_SYNTH_SLOTS
  v->q1 = snap0(q1);
#ifdef AG_PRESS
  if (leans && v->gone) holds = 0;                         /* (nobody can lean on it any more) */
#endif
  if (st == 2 && sus <= 0.0f && e1 < 2e-4f && !holds) v->st1 = st = 0;   /* (one that a touch may still bring back waits for it) */
#else
  if (st == 2 && sus <= 0.0f && e1 < 2e-4f) v->st1 = st = 0;   /* a struck sound that has died away under a held key */
#endif
  if (st == 3 && e1 < 1e-3f) v->st1 = st = 0;             /* 60 dB down: gone */
#ifdef AG_PCM
  if (v->smp && v->send) v->st1 = st = 0;                  /* a sample played to its end */
#else
  if (v->smp && v->send && v->sip > v->send + 2u) v->st1 = st = 0;   /* a sample played to its end */
#endif
  if (!st) v->on = 0;
  v->amp = e1 * g;
  { float pk = e1 * g; if (pk > b->pk[v->track]) b->pk[v->track] = pk; }
}

static inline float drum_tail(float t, float a) { (void)a; return t < 6.0f ? 1.0f : 0.0f; }
/* a drum voice, one step (FINGERPAINT's drums, with the kit's macros: TUNE, DECAY, GRIT) */
static void voice_drum(voice *v, bus_t *b, int o, int n)
{
  const ag_sound *s = v->s; const trk_t *t = &TR[KN(v)];
  const drumdef *d = &DRUMS[v->drum & 15]; const kitdef *kt = &KITS[(s->kit - 1) % 3];
  float dts = (float)n * ISR;
  touch_step(v);
  float decm = kt->decay * f_exp2(v->slide * 1.6f + t->mb[1] * 1.3f) * (v->choke ? 0.12f : 1.0f);
  float pr = f_exp2((v->bend + t->mb[0] * 7.0f) * (1.0f / 12.0f)) * kt->pitch;
#ifdef AG_SHAPE
  const float *sh = t->shaped ? t->sh : 0;
  if (sh) decm *= f_exp2(2.0f * sh[AGK_DECAY]);
#endif
#ifdef AG_PARTS
  const part_t *pp = v->part ? &PT[v->track][v->part - 1] : 0;
  if (pp) { decm *= f_exp2(pp->decay < 0 ? 3.0f * pp->decay : 2.0f * pp->decay); pr *= f_exp2(pp->pitch * (1.0f / 12.0f)); }
#endif
  float tco = f_coef(d->tdec * decm * 0.45f, SR), nco = f_coef(d->ndec * decm * (v->gate || v->drum != 10 ? 1.0f : 0.25f) * 0.45f, SR);
#ifdef AG_SPARE
  if (v->leave) { float q = f_coef(0.004f, SR); tco *= q; nco *= q; }   /* (on its way out: 4 ms, as the others) */
#endif
  float sw = d->sweep * kt->sweep, swc = f_coef(d->tsw * 0.6f, SR);
  float f0 = d->f0 * pr * f_exp2(v->slide * 0.25f) * ISR;
  svfc c; svf_set(&c, d->nfreq * pr * (0.7f + 0.6f * v->strike) * f_exp2(v->slide), 0.9f);
  float mf[4] = { 0, 0, 0, 0 };
  if (d->metal == 1) { mf[0] = 3160 * pr * ISR; mf[1] = 4273 * pr * ISR; mf[2] = 5391 * pr * ISR; mf[3] = 7101 * pr * ISR; }
  if (d->metal == 2) { mf[0] = 540 * pr * ISR; mf[1] = 800 * pr * ISR; }
  float swv = sw * f_exp2(-v->d_t / (d->tsw * 0.6f) * 1.44f);
  /* PRESS after the hit: held down hard it rolls, sixteenths, then thirty-seconds */
  if (v->gate && v->press > 0.42f) {
    v->roll += (float)n;
    float iv = beat_len * (v->press > 0.8f ? 0.125f : 0.25f);
    if (v->roll >= iv) { float lv = f_clamp(v->press, 0, 1); drum_hit(v, v->drum, lv * lv * 0.8f); swv = sw; }
  }
  float grit = t->mb[2], crush = kt->crush + (grit > 0 ? grit : 0), dg = 1.0f + (grit > 0 ? grit * 3.0f : 0.0f), idg = 1.0f / f_sqrt(dg);
  float ic1 = v->f1, ic2 = v->f2, d_ta = v->d_ta, d_na = v->d_na, d_ph = v->d_ph; uint32_t nz = v->nz;
  int nm = d->metal == 1 ? 4 : 2, clapn = (int)(0.011f * SR);
  float y[AG_SUB], g = s->gain * strike_gain(v->strike > 0.05f ? 0.35f + 0.65f * v->strike : v->strike) * t->gain * f_exp2(d->db * (1.0f / 6.0206f));
#ifdef AG_SHAPE
  if (sh) {
    const float k = shape_strike(v->strike, sh[AGK_STRIKE]);
    g = s->gain * strike_gain(k > 0.05f ? 0.35f + 0.65f * k : k) * t->gain * f_exp2(d->db * (1.0f / 6.0206f) - 2.0f * up(sh[AGK_STRIKE]) * (1.0f - f_sqrt(f_clamp(k, 0.0f, 1.0f))));
  }
#endif
  for (int i = 0; i < n; i++) {
    float out = 0;
    if (d_ta > 0.0002f) { d_ph += f0 * (1.0f + swv); if (d_ph >= 1) d_ph -= 1; out += fsin(d_ph) * d_ta; d_ta *= tco; swv *= swc; }
    if (d_na > 0.0002f) {
      float nzv = 0, v1, v2;
      if (d->metal) { for (int m = 0; m < nm; m++) { v->d_mph[m] += mf[m]; if (v->d_mph[m] >= 1) v->d_mph[m] -= 1; nzv += v->d_mph[m] < 0.5f ? 0.25f : -0.25f; } nzv += noise(&nz) * d->nlev; }
      else nzv = noise(&nz) * 0.7f * kt->noise;
      SVF_STEP(ic1, ic2, c.a1, c.a2, c.a3, nzv, v1, v2);
      out += (d->hp ? nzv - c.k * v1 - v2 : v1 * 1.6f) * d_na; d_na *= nco;
      if (v->d_clap) { v->d_cnt++; if (v->d_cnt > clapn) { v->d_cnt = 0; v->d_clap--; d_na = v->strike * 0.9f; } }
    }
    if (dg > 1.0f) out = f_tanh(out * dg) * idg;
    if (crush > 0.01f) {                                   /* fewer samples and fewer steps: the dust */
      float step = 0.16f / (1.0f + crush * 0.6f), qn = 24.0f / (1.0f + crush);   /* (rounded, so a quiet drum keeps its steps) */
      v->d_hold += step; if (v->d_hold >= 1) { v->d_hold -= 1; v->d_fz = (float)((int)(out * qn + 64.5f) - 64) * (1.0f / qn); }
      out = v->d_fz;
    }
    y[i] = out * g;
  }
#ifdef AG_PARTS
  if (pp) part_post(v, pp, y, 0, n, 0);
#endif
  v->f1 = snap0(ic1); v->f2 = snap0(ic2); v->d_ta = d_ta; v->d_na = d_na; v->d_ph = d_ph; v->nz = nz;
  v->d_t += dts;
  float pan = f_clamp(t->pan + (float)((v->drum & 3) - 1.5f) * 0.12f, -1.0f, 1.0f);
  float gl = fsin((pan + 1.0f) * 0.125f + 0.25f) * 1.41421f, gr = fsin((pan + 1.0f) * 0.125f) * 1.41421f;
  float *L = b->x[FX_L(v->track)] + o, *R = b->x[FX_R(v->track)] + o, sd = s->dly * space_g, sr = s->rev * space_g;
#ifdef AG_SHAPE
  if (sh) { sd = shape_send(s->dly, sh[AGK_ECHO], 0.4f) * space_g; sr = shape_send(s->rev, sh[AGK_ROOM], 0.6f) * space_g; }
#endif
  for (int i = 0; i < n; i++) { L[i] += y[i] * gl; R[i] += y[i] * gr; }
  if (sd > 0.001f) { int k = TO(v->track, B_DLY); float *E = b->x[k] + o; for (int i = 0; i < n; i++) E[i] += y[i] * sd; b->used[k] = 1; }
  if (sr > 0.001f) { int k = TO(v->track, B_REV); float *Q = b->x[k] + o; for (int i = 0; i < n; i++) Q[i] += y[i] * sr; b->used[k] = 1; }
  v->amp = (d_ta > d_na * 0.5f ? d_ta : d_na * 0.5f) * g;
  if (v->amp > b->pk[v->track]) b->pk[v->track] = v->amp;
  if (d_ta < 0.0003f && d_na < 0.0003f && !(v->gate && v->press > 0.3f)) v->on = 0;
  if (drum_tail(v->d_t, 0) <= 0) v->on = 0;
}

#ifdef AG_HOST_SLOTS
/* what an instrument of the host's is told before each block */
static void host_tell(hslot *q)
{
  const trk_t *t = &TR[KN(q)];
  if (q < HS + AGB_SOUNDS) for (int m = 0; m < 3; m++) if (q->mac[m] != t->mb[m]) { q->mac[m] = t->mb[m]; q->h.say(q->h.ctx, AGH_MACRO, 0, 0, m, t->mb[m]); }
  float tempo = f_clamp(ag_prm.tempo, 40.0f, 240.0f);
  if (q->tempo != tempo) { q->tempo = tempo; q->h.say(q->h.ctx, AGH_TEMPO, 0, 0, 0, tempo); }
  if (q->h.song && song_now.scale) {                       /* (0: no player has said anything yet) */
    if (q->key != song_now.key || q->scale != song_now.scale) { q->key = song_now.key; q->scale = song_now.scale; q->h.say(q->h.ctx, AGH_KEY, 0, q->scale, q->key, 0); }
    if (q->root != song_now.root || q->chord != song_now.chord) { q->root = song_now.root; q->chord = song_now.chord; q->h.say(q->h.ctx, AGH_CHORD, 0, q->chord, q->root, 0); }
    if (song_now.run || q->run) { q->run = song_now.run; q->h.say(q->h.ctx, AGH_SONG, 0, 0, q->run, song_now.beat); }
  }
}
/* the instruments of the host's, a whole block each into the bus */
static void host_render(bus_t *b, int nf)
{
  static float l[AG_BLOCK], r[AG_BLOCK];
  for (int k = 0; k < AGB_SOUNDS; k++) {
    hslot *q = &HS[k];
    if (q->h.fx) continue;                                 /* (an effect: ins_run) */
    if (!q->on || q->live <= 0) { q->at = 0; continue; }
    const trk_t *t = &TR[KN(q)];
    float pan = f_clamp(t->pan, -1.0f, 1.0f), pk = 0;
    host_tell(q);
    float g = BANK_SND[k].gain * t->gain;                  /* (as a voice: its middle is unity on both sides) */
    float gl = g * fsin((pan + 1.0f) * 0.125f + 0.25f) * 1.41421f, gr = g * fsin((pan + 1.0f) * 0.125f) * 1.41421f;
    if (q->gl < 0) { q->gl = gl; q->gr = gr; }             /* (it starts, or on another track) */
    q->h.render(q->h.ctx, l, r, nf); q->at = 0;
    float al = q->gl, ar = q->gr, dl = (gl - al) * (1.0f / (float)nf), dr = (gr - ar) * (1.0f / (float)nf), raw = 0;
    float *L = b->x[FX_L(q->track)], *R = b->x[FX_R(q->track)];
#ifdef AG_SHAPE
    if (t->shaped) for (int j = 0; j < 3; j++) {           /* (it has its own room in it: these are the shared ones) */
      const float k = up(t->sh[AGK_CHORUS + j]) * (j == 1 ? 0.4f : 0.6f) * (j ? space_g : 1.0f);
      if (k <= 0.001f) continue;
      const int to = TO(q->track, B_CHO + j);
      float *S = b->x[to], x0 = q->gl, y0 = q->gr;
      for (int i = 0; i < nf; i++) { x0 += dl; y0 += dr; S[i] += 0.5f * (l[i] * x0 + r[i] * y0) * k; }
      b->used[to] = 1;
    }
#endif
    for (int i = 0; i < nf; i++) {
      float x = l[i], y = r[i], m = f_abs(x) > f_abs(y) ? f_abs(x) : f_abs(y);
      if (m > raw) raw = m;
      al += dl; ar += dr; x *= al; y *= ar; L[i] += x; R[i] += y;
      m = f_abs(x) > f_abs(y) ? f_abs(x) : f_abs(y); if (m > pk) pk = m;
    }
    q->gl = gl; q->gr = gr; q->pk = pk;
    if (pk > b->pk[q->track]) b->pk[q->track] = pk;
    if (q->held > 0 || raw > HOST_QUIET) q->live = (int)(HOST_TAIL * SR); else q->live -= nf;
  }
}
/* ---- the effects of the host's (ag_engine.h ag_host.fx): who works on whom this block ---- */
static int ins_n;
static struct { int slot, aim; } INS[AG_FX_PLACES + AG_TRACKS];   /* aim: a track, or -1: everything */
#ifdef AG_FX_TO
static int fx_on_player(int track);                        /* (ag_fx_dsp.h) */
#endif
static float ins_wet[HOSTS];                               /* how far each is in (its track's mute, or its place's switch, takes it out) */
static struct { float r[3], w; int known; } INT[AG_TRACKS];   /* a player's sends as parts of its dry; how far they are taken after the effect */
static void ins_plan(void)
{
  uint32_t was = ins_on, there = 0;
  ins_n = 0; ins_on = 0;
  for (int p = 0; p < AG_FX_PLACES; p++) {
    int k = AGB_SOUNDS + p, aim = p / AG_CHAIN;
    if (!HS[k].on || (ag_prm.fx_off >> p & 1 && ins_wet[k] <= 0)) continue;
    INS[ins_n].slot = k; INS[ins_n++].aim = aim < AG_TRACKS ? aim : -1;
    if (aim < AG_TRACKS) ins_on |= 1u << aim;
  }
  for (int t = 0; t < AG_TRACKS; t++) {
    int k = host_at(track_sound(t)), aim = (int)ag_prm.fx_aim[t] - 1;
    if (k < 0 || !HS[k].h.fx || there >> k & 1) continue;  /* (one on two tracks works for the first) */
    there |= 1u << k; HS[k].track = t; HS[k].live = 1;
    if (aim >= AG_TRACKS || aim < -1) aim = -1;
    INS[ins_n].slot = k; INS[ins_n++].aim = aim;
    if (aim >= 0) ins_on |= 1u << aim;
  }
  for (int k = 0; k < AGB_SOUNDS; k++) if (!(there >> k & 1)) ins_wet[k] = 0;
#ifdef AG_FX_TO
  for (int t = 0; t < AG_TRACKS; t++) if (fx_on_player(t)) ins_on |= 1u << t;
#endif
  for (int t = 0; t < AG_TRACKS; t++) if ((ins_on & ~was) >> t & 1) { INT[t].known = 0; INT[t].w = 0; }
}
static void ins_run(int aim, float *l, float *r, int n)
{
  for (int i = 0; i < ins_n; i++) {
    if (INS[i].aim != aim) continue;
    hslot *q = &HS[INS[i].slot];
    const int place = INS[i].slot - AGB_SOUNDS;
    float *g = &ins_wet[INS[i].slot], to = (place >= 0 ? ag_prm.fx_off >> place & 1 : (uint32_t)ag_prm.tr[q->track].mute) ? 0.0f : 1.0f, dl[AG_BLOCK], dr[AG_BLOCK];
    const int whole = *g == 1.0f && to == 1.0f;
    if (!whole) { memcpy(dl, l, (size_t)n * sizeof *l); memcpy(dr, r, (size_t)n * sizeof *r); }
    q->h.fx(q->h.ctx, l, r, n); q->at = 0;
    if (whole) continue;
    const float d = to > *g ? 1.0f / 256.0f : -1.0f / 256.0f;   /* (in or out in 5 ms) */
    for (int k = 0; k < n; k++) {
      if (*g != to) { *g += d; if (*g < 0) *g = 0; if (*g > 1) *g = 1; }
      l[k] = dl[k] + (l[k] - dl[k]) * *g; r[k] = dr[k] + (r[k] - dr[k]) * *g;
    }
    if (place >= 0 && *g <= 0 && to <= 0) q->h.say(q->h.ctx, AGH_QUIET, 0, 0, 0, 0);   /* (it rests: no old echo when it is back) */
  }
}
#endif
void ag_block_voices(int first, int last, int bus)
{
  bus_t *b = &BUS[bus & 1];
  int nf = blk_sub * AG_SUB;
#ifdef AG_HOST_SLOTS
  const int nb = ins_on ? B_ALL : B_N;
#else
  const int nb = B_N;
#endif
  for (int k = 0; k < nb; k++) { for (int i = 0; i < nf; i++) b->x[k][i] = 0; b->used[k] = 0; }
  for (int t = 0; t < AG_TRACKS; t++) b->pk[t] = 0;
#ifdef AG_SYNTH_SLOTS
  for (int t = 0; t < AG_TRACKS; t++) {
    if (b->tused[t]) for (int i = 0; i < nf; i++) b->tfx[t][i] = 0;
    b->tused[t] = 0; b->tp[t] = 0;
  }
#endif
#ifdef AG_HOST_SLOTS
  if (first <= 0) host_render(b, nf);
#endif
  if (first < 0) first = 0;
  if (last > AG_VOICES) last = AG_VOICES;
  for (int vi = first; vi < last; vi++) {
    voice *v = &V[vi];
    for (int s = 0; s < blk_sub && v->on; s++) {
      if (v->wait) { v->wait--; continue; }                /* (a note that starts later in the block: silent until then) */
      if (v->kit && !v->smp) voice_drum(v, b, s * AG_SUB, AG_SUB); else voice_synth(v, b, s * AG_SUB, AG_SUB);
    }
  }
}

/* ================================================================ the effects ==================================== */
/* the chorus: a short line, two heads that drift */
#define CHN 1024
static float cho_buf[CHN]; static int cho_w, cho_live; static float cho_p1, cho_p2 = 0.3f, cho_d1, cho_d2;
/* the echo, at half the sample rate, 16 bits: two lines that throw the sound across */
#ifndef AG_ECHO_N
#define AG_ECHO_N 16384
#endif
#define DLSC 8192.0f                                       /* 16-bit lines keep 12 dB of room over full level */
static int16_t ec_buf[2][AG_ECHO_N] AG_BIG; static int ec_w, ec_quiet = AG_ECHO_N;
static float ec_time, ec_lp[2], ec_z, ec_prev[2];
/* the room, at half the sample rate: eight lines feeding each other, two all-passes on the way in */
#define RVN 8
#ifndef AG_ROOM_N
#define AG_ROOM_N 8192
#endif
static int16_t rv_buf[AG_ROOM_N] AG_BIG; static int rv_off[RVN], rv_len[RVN], rv_pos[RVN], rv_quiet = AG_ROOM_N;
static float rv_lp[RVN], rv_z, rv_prev[2];
static float ap_buf[2][256]; static int ap_len[2], ap_pos[2];
#ifdef AG_ROOM_DENSE
/* (AG_ROOM_DENSE, ag_prm.dense) The room's lines are fed one signal, so for its first 150 ms it answers a click with
   separate echoes: grain on drums and plucks (measured: noisier-handoff lib/judge/room.py). With the switch on, the two
   all-passes give way to a diffuser as Signalsmith's "Let's write a reverb" describes one, written here from the idea:
   the signal goes out to the eight lines through DFS steps, each a delay of its own for every channel, some channels
   turned over, and all eight mixed so that each hears every other (a Hadamard matrix). The delays' range halves from
   step to step; DF_MS is the first step's. Every step multiplies the echoes by eight: after four the lines are fed
   noise that is as dense as noise can be. It adds and loses no energy, so the room's level and length stay. */
#define DFS 4
#define DF_MS 16.0f
#define DF_N 2048                                          /* a channel's four lines, up to 96 kHz */
static float df_buf[RVN][DF_N]; static int df_off[DFS][RVN], df_len[DFS][RVN], df_pos[DFS][RVN], df_was;
static uint8_t df_turn[DFS];
static inline void df_mix(float *d)                        /* eight channels, each into all: H8 / sqrt(8) */
{
  for (int h = 1; h < RVN; h <<= 1)
    for (int i = 0; i < RVN; i += h << 1)
      for (int j = i; j < i + h; j++) { float a = d[j], b = d[j + h]; d[j] = a + b; d[j + h] = a - b; }
  for (int a = 0; a < RVN; a++) d[a] *= 0.35355339f;
}
#endif
static float dc_x[2], dc_y[2];                            /* the output's DC blocker */
#ifdef AG_HEADROOM
/* (AG_HEADROOM, ag_prm.headroom: the native apps) The soft knee at the output is there for a stray peak, and one note
   stays under it or a little in it. A chord does not: four notes struck together come to two to five times full scale,
   and the knee squares them off, most of all where they start (apple/Core/test/knocktest.c: a tenth to more than a third
   of what was heard was distortion). So the mix is turned down in time, to HR_TOP at most, before it reaches the knee.
   The block is known before it is played, so the gain is there when the peak comes and nothing is later for it.
   Two gains, the lower one counts: a quick one, held HR_HOLD past a peak (longer than half a turn of the lowest bass,
   or the gain would ripple with the wave) and back in HR_BACK, so a struck chord does not push the rest down for long;
   and a slow one that follows it, so a held chord stays where it is instead of pumping. Under HR_TOP nothing is touched.
   And as nothing far over full scale comes to it any more, the knee can start later: up to HR_KNEE a straight line, where
   the old one bends every note from the start. That gives most of the loudness back, and leaves a preset's own sound,
   TROPIC's too, as its engine made it. */
#define HR_TOP 1.0f
#define HR_HOLD 0.02f
#define HR_BACK 0.07f
#define HR_IN 0.08f
#define HR_OUT 0.4f
#define HR_KNEE 0.7f
static inline float hr_knee(float u)
{
  if (u > HR_KNEE) return HR_KNEE + (1.0f - HR_KNEE) * f_tanh((u - HR_KNEE) * (1.0f / (1.0f - HR_KNEE)));
  if (u < -HR_KNEE) return -HR_KNEE - (1.0f - HR_KNEE) * f_tanh((-u - HR_KNEE) * (1.0f / (1.0f - HR_KNEE)));
  return u;
}
/* (ag_prm.mix_db) Four players are heard together, and at the level where one chord alone fills the output the four come to
   three times it: then the gain above never rests, every player is as loud as the others let it be, and a fader moves the
   rest instead of its own (apple/Core/test/mixtest.c). So much the mix is taken down before it gets here. */
static float mix_g = 1.0f, mix_at;                         /* the gain, and the dB it was made from */
static float mix_gain(void)
{
  float db = f_clamp(ag_prm.mix_db, 0.0f, 24.0f);
  if (db != mix_at) { mix_at = db; mix_g = db > 0 ? f_exp2(-db * (1.0f / 6.0206f)) : 1.0f; }
  return mix_g;
}
static float hr_g = 1.0f, hr_q = 1.0f, hr_s = 1.0f; static int hr_hold;
static void headroom_reset(void) { hr_g = hr_q = hr_s = 1.0f; hr_hold = 0; }
static void headroom_sub(float *l, float *r)
{
  const float rate = SR * (1.0f / (float)AG_SUB);
  float pk = 0;
  for (int k = 0; k < AG_SUB; k++) { float a = f_abs(l[k]), b = f_abs(r[k]); if (b > a) a = b; if (a > pk) pk = a; }
  const float want = pk > HR_TOP ? HR_TOP / pk : 1.0f;
  if (hr_g == 1.0f && want == 1.0f && hr_q == 1.0f && hr_s == 1.0f) return;
  if (want < hr_q * 1.1f && want < 1.0f) hr_hold = (int)(HR_HOLD * rate);   /* (the next turn of the same wave holds it too) */
  else if (hr_hold > 0) hr_hold--;
  else hr_q += (1.0f - hr_q) * (1.0f - f_coef(HR_BACK, rate));
  if (want < hr_q) hr_q = want;
  hr_s += (hr_q - hr_s) * (1.0f - f_coef(hr_q < hr_s ? HR_IN : HR_OUT, rate));
  float to = hr_q < hr_s ? hr_q : hr_s;
  if (to > 0.9999f) { to = 1.0f; if (hr_q > 0.9999f) hr_q = 1.0f; if (hr_s > 0.9999f) hr_s = 1.0f; }
  int n = AG_SUB;                                          /* down before the first frame that is too loud (four frames at least); up over the whole block */
  if (to < hr_g) { const float top = HR_TOP / hr_g; n = 0; while (n < AG_SUB && f_abs(l[n]) <= top && f_abs(r[n]) <= top) n++; if (n < 4) n = 4; }
  float g = hr_g; const float dg = (to - g) * (1.0f / (float)n);
  for (int k = 0; k < AG_SUB; k++) { if (k < n) g += dg; else g = to; l[k] *= g; r[k] *= g; }
  hr_g = to;
}
#endif
/* The built-in speaker (measured on Evan's FM-1, 12-10/11, RØDE NT1 at 15 cm): it plays the left channel only, nothing
   under about 280 Hz (-22 dB at 300 Hz, -8 dB at 400 Hz), and rings at 560-700 Hz (+9 dB at 576 Hz). With ag_prm.speaker
   the mix goes out as one channel through the speaker's voice that PIKOVIBE, FMLOOP and FINGERPAINT share (spk_voice.h:
   a 4th-order high-pass at 270 Hz, half the 590 Hz bump taken out, +7 dB, and a limiter that looks 64 samples ahead),
   in place of the soft knee: what the speaker cannot play takes no headroom from what it can. The voice runs before
   MASTER, so its ceiling is set from MASTER (ag_prm.room): it limits only what would clip at the output, and leaves the
   sound alone at every volume short of the top. Headphones in or out, the voice fades in or out over a few ms. */
#include "spk_voice.h"
static spk_voice_t spk_v;
static float spk_mix;                                     /* the voice's share, glided 0..1 */
static int32_t spk_run;                                   /* spk_v runs (else it starts afresh: its state would be stale) */

#include "ag_fx_dsp.h"                                     /* the FX pad: Studio's fourteen Fused effects */

void ag_engine_init(float sr)
{
#ifdef AG_PCM
  bank_n = 0; bk_req = bk_ack = 0;
  for (int i = 0; i < AGB_SOUNDS; i++) pcm_empty(i);       /* (every slot a sound with no zones: silent, named "") */
#else
  bank_n = 0; bk_req = bk_ack = 0; bk_nsp = 0;                /* (no bank: the app attaches its own after this) */
#endif
#ifdef AG_PRESS
  lean_make();
#endif
  SR = sr; ISR = 1.0f / sr;
#ifdef AG_SYNTH_SLOTS
  pfx_reset();
#endif
  spk_run = 0; spk_mix = 0;
  for (int i = 0; i <= 1025; i++) {
    int qd = (i >> 8) & 3, r = i & 255;
    float x = (float)((qd & 1) ? 256 - r : r) * (1.5707963f / 256.0f), x2 = x * x;
    float y = x * (1.0f - x2 * (1.0f / 6.0f - x2 * (1.0f / 120.0f - x2 * (1.0f / 5040.0f - x2 * (1.0f / 362880.0f - x2 * (1.0f / 39916800.0f))))));
    SIN[i] = (qd & 2) ? -y : y;
  }
  static const int RL[RVN] = { 1423, 1637, 1811, 1999, 2203, 2399, 2617, 2803 };   /* at 48 kHz, full rate */
  float want = 0.0f, fit = 1.0f;
  for (int i = 0; i < RVN; i++) want += (float)RL[i] * sr * (0.5f / 48000.0f);
  if (want + (float)RVN > (float)AG_ROOM_N) fit = (float)(AG_ROOM_N - 2 * RVN) / want;
  int off = 0;
  for (int i = 0; i < RVN; i++) {
    int l = (int)((float)RL[i] * sr * (0.5f / 48000.0f) * fit) | 1;
    if (l < 9) l = 9;
    if (off + l > AG_ROOM_N - 9 * (RVN - 1 - i)) l = AG_ROOM_N - 9 * (RVN - 1 - i) - off;
    rv_off[i] = off; rv_len[i] = l; rv_pos[i] = 0; off += l;
  }
#ifdef AG_ROOM_DENSE
  {                                                        /* each channel a part of the step's range for itself, at a
                                                              place in it that a fixed scramble chose */
    uint32_t rnd = 0x2545F491u; int at[RVN] = { 0 };
    float range = DF_MS * 0.001f * sr * 0.5f;
    for (int st = 0; st < DFS; st++, range *= 0.5f) {
      rnd = rnd * 1664525u + 1013904223u; df_turn[st] = (uint8_t)(rnd >> 24);
      for (int a = 0; a < RVN; a++) {
        rnd = rnd * 1664525u + 1013904223u;
        int part = (a * 5 + st * 3) & 7;                   /* (another channel has the shortest in every step) */
        int l = 1 + (int)(range * ((float)part + (float)(rnd >> 8) * (1.0f / 16777216.0f)) * (1.0f / RVN));
        if (at[a] + l > DF_N) l = DF_N - at[a];
        if (l < 1) l = 1;                                  /* (cannot be: DF_N holds 96 kHz) */
        df_off[st][a] = at[a]; df_len[st][a] = l; df_pos[st][a] = 0; at[a] += l;
      }
    }
    df_was = 0;
  }
#endif
  ap_len[0] = (int)(142 * sr * (0.5f / 48000.0f)); ap_len[1] = (int)(379 * sr * (0.5f / 48000.0f));
  for (int i = 0; i < 2; i++) { if (ap_len[i] > 250) ap_len[i] = 250; if (ap_len[i] < 4) ap_len[i] = 4; }
  cho_d1 = 0.012f * sr; cho_d2 = 0.016f * sr; cho_p1 = 0.0f; cho_p2 = 0.3f; cho_w = 0; cho_live = 0;
#ifdef AG_HEADROOM
  headroom_reset();
#endif
  dc_x[0] = dc_x[1] = dc_y[0] = dc_y[1] = 0.0f;              /* (a second start, as the bench makes, begins where the first did) */
  memset(V, 0, sizeof V); memset(held_n, 0, sizeof held_n);
  static const int DEF[AG_TRACKS] = { 0, 21, 10, 28 };   /* AFTERGLOW, WARM PAD, SUB PRESS, GLOW 808 */
  for (int i = 0; i < AG_TRACKS; i++) {
    ag_track_prm *p = &ag_prm.tr[i];
    p->sound = DEF[i]; p->m[0] = p->m[1] = p->m[2] = 0.5f; p->level = 0.8f; p->pan = 0; p->mute = 0;
    TR[i].mb[0] = TR[i].mb[1] = TR[i].mb[2] = 0; TR[i].lvl = 0.8f; TR[i].pan = 0; TR[i].gain = 0.8f;
  }
#ifdef AG_TWO
  nt_two = 0;
  for (int i = 0; i < AG_TRACKS; i++) { ag_prm.two[i] = ag_prm.tr[i]; ag_prm.two[i].sound = -1; TR[AG_TRACKS + i] = TR[i]; }
#endif
  ag_prm.space = 0.5f; ag_prm.volume = 0.8f; ag_prm.feel = 0; ag_prm.tempo = 100.0f; ag_prm.room = 1.0f;
  beat_len = sr * 60.0f / 100.0f;
  ec_time = beat_len * 0.375f; while (ec_time > AG_ECHO_N - 8) ec_time *= 0.5f;
  ag_voice_limit = AG_VOICES;
#ifdef AG_PARTS
  for (int t = 0; t < AG_TRACKS; t++) { parts_reset(t); PT_ON[t] = 0; }
#endif
#ifdef AG_HUB
  memset(ag_mod, 0, sizeof ag_mod); ag_mod_n = 0; ag_prm.fx_mask = 15;
#endif
  fx_init();
#ifdef AG_PUNCH
  pn_reset();
  for (int i = 0; i < 3; i++) ag_prm.punch[i] = 0.5f;
#endif
#ifdef AG_LOOP_SLOTS
  ride_reset();
  memset(&ag_prm.ride, 0, sizeof ag_prm.ride);
  for (int t = 0; t < AG_TRACKS; t++) ag_prm.ride.part[t] = 1.0f;
#endif
}

/* ================================================================ a bank, attached ============================== */
static float bk_f(float x, float lo, float hi, float def) { return x == x && x >= lo && x <= hi ? x : def; }
static void bk_name(char *d, const char *s, int n)        /* upper case, printable, 0-ended */
{
  int i = 0;
  for (; i < n && s[i]; i++) { char c = s[i]; if (c >= 'a' && c <= 'z') c = (char)(c - 32); d[i] = c >= 32 && c < 127 ? c : ' '; }
  d[i] = 0;
}
/* a bank's sound i made into the engine's (its values checked: one out of range gets the usual value) */
static void bk_make(int i, const agb_sound *b)
{
  ag_sound *q = &BANK_SND[i];
  memset(q, 0, sizeof *q);
  bk_name(BK_NAME[i], b->name, 16); q->name = BK_NAME[i];
  for (int m = 0; m < 3; m++) { bk_name(BK_MAC[i][m], b->mac[m], 12); q->mac[m] = BK_MAC[i][m]; }
  q->cat = b->cat < CAT_N ? b->cat : CAT_KEYS; q->kit = b->kit ? 1 : 0; q->mono = b->mono ? 1 : 0;
  q->oct = (int8_t)(b->oct < -24 ? -24 : b->oct > 24 ? 24 : b->oct);
  q->col[0] = b->col[0] & 0xFFFFFFu; q->col[1] = b->col[1] & 0xFFFFFFu;
  q->wa = W_SMP; q->wb = W_NONE;
#ifdef AG_SYNTH_SLOTS
  q->ftype = b->ftype <= F_LHP24 ? b->ftype : F_LP;
#else
  q->ftype = b->ftype <= F_HP ? b->ftype : F_LP;
#endif
  q->lshape = b->lshape <= L_SAW ? b->lshape : L_SINE;
  q->cut = bk_f(b->cut, 0, 136, 132); q->res = bk_f(b->res, 0, 1, 0); q->ktrk = bk_f(b->ktrk, -1, 2, 0);
  q->drive = bk_f(b->drive, 0, 1, 0);
  q->a = bk_f(b->a, 0, 20, 0.002f); q->d = bk_f(b->d, 0, 30, 1); q->s = bk_f(b->s, 0, 1, 1); q->r = bk_f(b->r, 0, 20, 0.3f);
  q->a2 = bk_f(b->a2, 0, 20, 0.002f); q->d2 = bk_f(b->d2, 0, 30, 0.5f); q->s2 = bk_f(b->s2, 0, 1, 0); q->r2 = bk_f(b->r2, 0, 20, 0.3f);
  q->e2cut = bk_f(b->e2cut, -96, 96, 0);
  q->lrate = bk_f(b->lrate, 0, 40, 0); q->lvib = bk_f(b->lvib, -12, 12, 0); q->lcut = bk_f(b->lcut, -60, 60, 0);
  q->gain = bk_f(b->gain, 0, 8, 1); q->cho = bk_f(b->cho, 0, 1, 0); q->dly = bk_f(b->dly, 0, 1, 0); q->rev = bk_f(b->rev, 0, 1, 0);
  for (int r = 0; r < AG_ROUTES; r++) {
    const agb_route *a = &b->rt[r];
    if (a->src <= S_GLIDE && a->dst < D_N) { q->rt[r].src = a->src; q->rt[r].dst = a->dst; q->rt[r].sq = a->sq ? 1 : 0; q->rt[r].amt = a->amt; }
  }
  q->zone0 = b->zone0; q->nzones = b->nzones;
}
#ifdef AG_PCM
/* ---- the iPad's sound slots: the page decodes a person's sounds and puts one in a slot at a time (between two blocks:
   the AudioWorklet's messages never come while a block is made). Slot k is sound ag_builtin_count() + k; its zones and
   samples have places of their own in the tables, PCM_ZPS and PCM_SPS of each. */
#define PCM_ZPS (AGB_ZONES / AGB_SOUNDS)
#define PCM_SPS (AGB_SAMPLES / AGB_SOUNDS)
static void pcm_empty(int slot)
{
  ag_sound *q = &BANK_SND[slot];
  memset(q, 0, sizeof *q);
  BK_NAME[slot][0] = 0; q->name = BK_NAME[slot];
  for (int m = 0; m < 3; m++) { BK_MAC[slot][m][0] = 0; q->mac[m] = BK_MAC[slot][m]; }
  q->wa = W_SMP; q->wb = W_NONE; q->gain = 1; q->s = 1; q->r = 0.3f;
  q->zone0 = (uint16_t)(slot * PCM_ZPS); q->nzones = 0;
}
static void pcm_cut(int slot)                               /* the voices that play the slot's sound: silent now */
{
  const ag_sound *q = &BANK_SND[slot];
  for (int i = 0; i < AG_VOICES; i++) if (V[i].on && V[i].s == q) V[i].on = 0;
#ifdef AG_HOST_SLOTS
  host_cut(slot);
#endif
}
int ag_pcm_slots(void) { return AGB_SOUNDS; }
int ag_pcm_slot_zones(void) { return PCM_ZPS; }
/* the sound b in a slot: its zones (their samples counted from 0, the slot's own) and its samples (sm = 0: the sound's
   names, colours and zones only, no audio: the page's second copy of the engine, which never plays). 1, or 0 when
   something is out of range (the slot is then empty) */
int ag_pcm_slot(int slot, const agb_sound *b, const agb_zone *z, int nz, const ag_pcm *sm, int ns)
{
  if (slot < 0 || slot >= AGB_SOUNDS) return 0;
  pcm_cut(slot); pcm_empty(slot);
  if (!b || !z || nz <= 0 || nz > PCM_ZPS || ns < 0 || ns > PCM_SPS || (sm && !ns)) return 0;
  for (int i = 0; i < nz; i++)
    if (z[i].sample >= (sm ? ns : PCM_SPS) || z[i].lokey > z[i].hikey || z[i].hikey > 127 || z[i].lovel > z[i].hivel) return 0;
  for (int i = 0; sm && i < ns; i++) {
    const ag_pcm *m = &sm[i];
    if ((m->frames && !m->p) || m->rate < 2000u || m->rate > 192000u || (m->ch != 1 && m->ch != 2)) return 0;
    if (m->le && (m->le > m->frames || m->ls >= m->le)) return 0;
  }
  int z0 = slot * PCM_ZPS, s0 = slot * PCM_SPS;
  for (int i = 0; i < PCM_SPS; i++) {
    ag_pcm *d = &BK_PCM[s0 + i];
    if (sm && i < ns) *d = sm[i];
    else { memset(d, 0, sizeof *d); d->rate = 44100; d->ch = 1; }
  }
  for (int i = 0; i < nz; i++) { BK_Z[z0 + i] = z[i]; BK_Z[z0 + i].sample = (uint16_t)(s0 + z[i].sample); }
  bk_make(slot, b);
  BANK_SND[slot].zone0 = (uint16_t)z0; BANK_SND[slot].nzones = (uint16_t)nz;
  if (slot + 1 > bank_n) bank_n = slot + 1;
  return 1;
}
#ifdef AG_SYNTH_SLOTS
/* a synth voice in a slot: the engine's own oscillators with the values of o, everything else as b says (a value out
   of range gets the usual one, a wave that is none of ours leaves the slot empty). No zones, no samples, never a kit. */
static int syn_wave(int w) { return w <= W_PULSE || (w >= W_WT && w < W_WT + FPW_TABLES); }
int ag_pcm_slot_synth(int slot, const agb_sound *b, const agb_synth *o)
{
  if (slot < 0 || slot >= AGB_SOUNDS) return 0;
  pcm_cut(slot); pcm_empty(slot);
  if (!b || !o || !syn_wave(o->wa) || !syn_wave(o->wb)) return 0;
  bk_make(slot, b);
  ag_sound *q = &BANK_SND[slot];
  q->kit = 0; q->zone0 = (uint16_t)(slot * PCM_ZPS); q->nzones = 0;
  q->oct = (int8_t)(b->oct < -48 ? -48 : b->oct > 48 ? 48 : b->oct);   /* (an oscillator may be set further from the key than a sample is) */
  q->wa = o->wa; q->wb = o->wb;
  q->pos = bk_f(o->pos, 0, 1, 0); q->semi = bk_f(o->semi, -60, 60, 0); q->det = bk_f(o->det, -100, 100, 0);
  q->mix = bk_f(o->mix, 0, 1, 0); q->fm = bk_f(o->fm, 0, 40, 0); q->spread = bk_f(o->spread, 0, 100, 0);
  q->sub = bk_f(o->sub, 0, 1, 0); q->noise = bk_f(o->noise, 0, 2, 0);
  q->e2pitch = bk_f(o->e2pitch, -48, 48, 0); q->e2fm = bk_f(o->e2fm, -40, 40, 0); q->e2pos = bk_f(o->e2pos, -1, 1, 0);
  q->ldelay = bk_f(o->ldelay, 0, 20, 0); q->lamp = bk_f(o->lamp, 0, 1, 0); q->lpos = bk_f(o->lpos, -1, 1, 0);
  q->glide = bk_f(o->glide, 0, 10, 0); q->pan = bk_f(o->pan, -1, 1, 0);
  q->lzero = bk_f(o->lzero, 0, 1, 0); q->e2zero = bk_f(o->e2zero, 0, 1, 0);
  q->fall = o->fall; q->rel = o->rel; q->fall2 = o->fall2; q->rel2 = o->rel2;
  {                                                        /* its own effects, each value checked */
    const agb_pfx *f = &o->fx; agb_pfx *e = &PFX[slot];
    e->on = f->on & 15;
    e->dry = bk_f(f->dry, 0, 4, 1); e->fx = bk_f(f->fx, 0, 4, 0); e->rv = bk_f(f->rv, 0, 4, 0);
    e->ch_amt = bk_f(f->ch_amt, 0, 1, 0); e->ch_depth = bk_f(f->ch_depth, 0, 1, 0); e->ch_speed = bk_f(f->ch_speed, 0, 1, 0); e->ch_width = bk_f(f->ch_width, 0, 1, 0);
    for (int c = 0; c < 2; c++) { e->dl_t[c] = bk_f(f->dl_t[c], 0, 16, 0.25f); e->dl_fb[c] = bk_f(f->dl_fb[c], 0, 0.99f, 0); e->dl_lv[c] = bk_f(f->dl_lv[c], 0, 1, 0); }
    e->rv_size = bk_f(f->rv_size, 0, 1, 0.5f); e->rv_damp = bk_f(f->rv_damp, 0, 1, 0.5f); e->rv_pre = bk_f(f->rv_pre, 0, 0.1f, 0); e->rv_wet = bk_f(f->rv_wet, 0, 1, 0);
    q->pfx = (int16_t)(e->on & 7 ? slot + 1 : 0);
  }
  for (int r = 0; r < AG_ROUTES; r++) if (q->rt[r].sq && b->rt[r].sq < 64 && (b->rt[r].sq & 15) < 10) q->rt[r].sq = b->rt[r].sq;   /* (bent: the ways a synth voice has) */
  if (slot + 1 > bank_n) bank_n = slot + 1;
  return 1;
}
#endif
#ifdef AG_HOST_SLOTS
int ag_pcm_slot_host(int slot, const agb_sound *b, const ag_host *h)
{
  if (slot < 0 || slot >= AGB_SOUNDS) return 0;
  pcm_cut(slot); pcm_empty(slot);
  if (!b || (h && (!h->say || !h->render))) return 0;
  bk_make(slot, b);
  ag_sound *q = &BANK_SND[slot];
  q->gain = b->gain > 0 && b->gain <= 16 ? b->gain : 1;    /* (an instrument may be fainter than any set of samples: bk_make stops at 8) */
  q->kit = 0; q->mono = 0; q->oct = 0; q->zone0 = (uint16_t)(slot * PCM_ZPS); q->nzones = 0;
  if (h) { HS[slot].h = *h; HS[slot].gl = HS[slot].gr = -1.0f; HS[slot].on = 1; HS[slot].scale = -1; }
  if (slot + 1 > bank_n) bank_n = slot + 1;
  return 1;
}
#endif
#ifdef AG_HOST_SLOTS
void ag_says(float *to)
{
  for (int t = 0; t < AG_TRACKS; t++) { float *p = to + AG_SAYS * t; p[0] = ag_st.peak[t]; p[1] = p[2] = 0; p[3] = -1; }
  for (int i = 0; i < AG_VOICES; i++) {
    int t = ag_st.v_track[i];
    if (t < 0 || t >= AG_TRACKS) continue;
    float *p = to + AG_SAYS * t, note = (float)ag_st.v_note[i];
    if (ag_st.v_press[i] > p[1]) p[1] = ag_st.v_press[i];
    if (f_abs(ag_st.v_slide[i]) > f_abs(p[2])) p[2] = ag_st.v_slide[i];
    if (note > p[3]) p[3] = note;
  }
}
int ag_fx_place(int place, const ag_host *h)
{
  if (place < 0 || place >= AG_FX_PLACES) return 0;
  hslot *q = &HS[AGB_SOUNDS + place];
  memset(q, 0, sizeof *q); ins_wet[AGB_SOUNDS + place] = 0;
  if (!h || !h->say || !h->fx) return 0;
  q->h = *h; q->on = 1; q->live = 1; q->scale = -1;
  return 1;
}
#endif
void ag_pcm_clear(int slot) { if (slot >= 0 && slot < AGB_SOUNDS) { pcm_cut(slot); pcm_empty(slot); } }
#else
int ag_bank_attach(const agb_span *sp, int nsp)
{
  static agb_sound S[AGB_SOUNDS];
  agb_head h;
  bank_n = 0;
  if (!ag_bank_idle() || nsp <= 0) return 0;
  for (int i = 0; i < AG_VOICES; i++) if (V[i].on && V[i].smp) return 0;   /* (detach first, and wait for idle) */
  if (nsp > AGB_SPANS) nsp = AGB_SPANS;
  if (agb_check(sp, nsp, &h, 0)) return 0;
  uint32_t off = AGB_HEAD;
  if (agb_read(sp, nsp, off, S, (uint32_t)h.n_sounds * AGB_SOUND)) return 0;
  off += (uint32_t)h.n_sounds * AGB_SOUND;
  if (agb_read(sp, nsp, off, BK_Z, (uint32_t)h.n_zones * AGB_ZONE)) return 0;
  off += (uint32_t)h.n_zones * AGB_ZONE;
  if (agb_read(sp, nsp, off, BK_SM, (uint32_t)h.n_samples * AGB_SAMPLE)) return 0;
  uint32_t data0 = AGB_HEAD + h.tables;
  for (int i = 0; i < h.n_samples; i++) {                  /* every record sane, or no bank */
    const agb_sample *m = &BK_SM[i];
    if ((m->data & 7u) || m->data < data0 || !m->slices || m->slices > (h.total - m->data) / 8u) return 0;
    if (m->rate < 2000u || m->rate > 96000u) return 0;
    if (m->loop != AGB_NO_LOOP && m->loop >= m->slices) return 0;
  }
  for (int i = 0; i < h.n_zones; i++) {
    const agb_zone *z = &BK_Z[i];
    if (z->sample >= h.n_samples || z->lokey > z->hikey || z->hikey > 127 || z->lovel > z->hivel) return 0;
  }
  for (int i = 0; i < h.n_sounds; i++)
    if (!S[i].nzones || (uint32_t)S[i].zone0 + S[i].nzones > h.n_zones) return 0;
  for (int i = 0; i < nsp; i++) BK_SP[i] = sp[i];
  bk_nsp = nsp;
  for (int i = 0; i < h.n_sounds; i++) bk_make(i, &S[i]);
  BK_HEAD = h;
  BK_HEAD.name[sizeof BK_HEAD.name - 1] = 0;
  bank_n = h.n_sounds;                                     /* (published last: the sounds may now be played) */
  return bank_n;
}
#endif
void ag_bank_detach(void) { if (bank_n) { bank_n = 0; bk_req = bk_req + 1u; } }   /* (none attached: nothing to let go) */
int ag_smp_voices(void)                                   /* voices playing a bank's samples now */
{
  int n = 0;
  for (int i = 0; i < AG_VOICES; i++) n += V[i].on && V[i].smp;
  return n;
}
int ag_bank_idle(void) { return bk_ack == bk_req; }

void ag_block_begin(int frames)
{
  if (bk_ack != bk_req) {                                  /* the bank goes: every voice that plays it, silent now */
    for (int i = 0; i < AG_VOICES; i++) if (V[i].on && V[i].smp) V[i].on = 0;
    bk_ack = bk_req;
  }
  if (frames > AG_BLOCK) frames = AG_BLOCK;
  blk_sub = (frames + AG_SUB - 1) / AG_SUB; blk_frames = frames;
#ifdef AG_GLIDE_REF
  {                                                        /* 1 - 0.7 ^ (this block's time / the reference block's) */
    float part = (float)frames * 48000.0f / ((float)(AG_GLIDE_REF) * SR);
    blk_glide = part > 0.999f && part < 1.001f ? 0.3f : 1.0f - f_exp2(-0.51457317f * part);
  }
#endif
  float tempo = f_clamp(ag_prm.tempo, 40.0f, 240.0f);
  beat_len = SR * 60.0f / tempo;
  float sp = f_clamp(ag_prm.space, 0.0f, 1.0f);
  space_g = sp < 0.5f ? 2.0f * sp : 1.0f + 2.0f * (sp - 0.5f);
  for (int k = 0; k < KNOBS; k++) {                        /* the knobs glide: no step where a block begins */
#ifdef AG_TWO
    const int t = k & 3;                                   /* (a second sound's are its own; what moves or mutes the track is for both) */
    const ag_track_prm *p = k < AG_TRACKS ? &ag_prm.tr[t] : &ag_prm.two[t];
#else
    const int t = k;
    const ag_track_prm *p = &ag_prm.tr[t];
#endif
    trk_t *q = &TR[k];
#ifdef AG_HUB
    for (int m = 0; m < 3; m++) {
      float want = f_clamp(p->m[m] + ag_mod[AGM_MACRO + (t | (m << 2))], 0.0f, 1.0f);
      want = (want - 0.5f) * 2.0f;
      q->mb[m] += (want - q->mb[m]) * BLK_GLIDE; q->mb[m] = snap0(q->mb[m]);
    }
    float lv = ag_prm.tr[t].mute ? 0.0f : f_clamp(p->level + ag_mod[AGM_LEVEL + t], 0.0f, 1.0f);
#else
    for (int m = 0; m < 3; m++) { float want = (f_clamp(p->m[m], 0.0f, 1.0f) - 0.5f) * 2.0f; q->mb[m] += (want - q->mb[m]) * BLK_GLIDE; q->mb[m] = snap0(q->mb[m]); }
    float lv = ag_prm.tr[t].mute ? 0.0f : f_clamp(p->level, 0.0f, 1.0f);
#endif
#ifdef AG_LOOP_SLOTS
    lv *= ag_prm.ride.part[t];                             /* (how loud its block of the arrangement has it) */
#endif
#ifdef AG_SHAPE
    if (k < AG_TRACKS) {
      int any = 0;
      for (int m = 0; m < AGK_N; m++) {
        const float want = ag_prm.shape[t][m];
        q->sh[m] += (want - q->sh[m]) * BLK_GLIDE;
        if (f_abs(want - q->sh[m]) < 1e-4f) q->sh[m] = want;
        any |= q->sh[m] != 0;
      }
      q->shaped = any;
    }
#endif
    q->lvl += (lv - q->lvl) * BLK_GLIDE; q->lvl = snap0(q->lvl);
    q->gain = q->lvl * q->lvl * 1.5625f;                   /* (0.8, the default, is unity) */
#ifdef AG_HUB
    q->pan += (f_clamp(p->pan + ag_mod[AGM_PAN + t], -1.0f, 1.0f) - q->pan) * BLK_GLIDE;
#else
    q->pan += (f_clamp(p->pan, -1.0f, 1.0f) - q->pan) * BLK_GLIDE;
#endif
  }
#ifdef AG_HOST_SLOTS
  ins_plan();                                              /* the host's effects: on whom */
#endif
  int lim = ag_voice_limit; if (lim < 1) lim = 1; if (lim > AG_VOICES) lim = AG_VOICES;
  for (int i = lim; i < AG_VOICES; i++)                    /* over the limit: let go, quickly */
    if (V[i].on) {
      if (V[i].kit) V[i].choke = 1; else { voice_release(&V[i], 1.0f); V[i].r1c = f_coef(0.004f, SR); }
#ifdef AG_SYNTH_SLOTS
      V[i].rl = 0; V[i].rl2 = 0;                           /* (gone at once, whatever its release is) */
#endif
    }
}

/* the click (0.4, the loops' metronome): a short tone, an octave and a fifth up on a bar's first beat; not through the
   effects, so it is the same dry tick whatever plays */
static int ck_at = -1, ck_acc;
static float ck_ph, ck_inc, ck_env, ck_dec = 0.998f;
void ag_click(int at, int accent) { ck_at = at < 0 ? 0 : at; ck_acc = accent; }
#ifdef AG_CLICK_APART
static float *ck_to;
void ag_click_to(float *to) { ck_to = to; }
#endif
#ifdef AG_SYNTH_SLOTS
/* ================================================================ a preset's own effects, on its track ============= */
/* A synth voice that brings its preset's effects (agb_pfx) has them on its track, after the voices and beside the shared
   ones: a chorus, then a delay, then a reverb, one after the other on all that the voice plays (the original sums its
   ways out, FX, Reverb and Dry, and its effects sit after that: measured on it with made-up presets, 22 Dec). Each
   passes what comes in, which the voice has played already: only what the chain adds is added here. How each is built
   is the synthesizer's as far as it is measured (noisier-handoff research/roli/notes/solstice-vs-our-equator-laws.md):
   the reverb eight damped combs into four all-passes a side (its decay with size, its pre-delay and its wet level
   squared as measured), the delay a line a side with its feedback and level (both straight), the chorus three taps on
   one line a third of a turn apart, 14 ms in, swinging 8 ms either way at full depth, at 0.1 + 0.9 speed Hz; the dry
   giving way to it as 1 - 0.7 amount^2, the wet coming up as amount (1.3 - 0.3 amount). */
#define PD_N (1 << 18)                                     /* the delay's line: 5.4 s at 48 kHz */
#define PR_N 10240                                         /* the reverb's pre-delay: 0.1 s at up to 96 kHz */
#define PC_N 4096                                          /* the chorus's line: 40 ms at up to 96 kHz */
#define PV_C 3600                                          /* a comb, at up to 96 kHz */
#define PV_A 1280                                          /* an all-pass */
static const int PV_CL[8] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 }, PV_AL[4] = { 556, 441, 341, 225 };
typedef struct {
  const agb_pfx *p;                                        /* whose (the last voice that sent to it) */
  int live;                                                /* frames it may still sound with nothing going in */
  float cbuf[PC_N], cph, hp_x, hp_y, lp_y; int cw;         /* the chorus */
  int16_t dbuf[2][PD_N]; float dt[2]; int dw;              /* the delay: its lines, its times as they glide */
  float pre[PR_N]; int pw;                                 /* the reverb: its pre-delay, combs and all-passes */
  float comb[2][8][PV_C], cst[2][8]; int cpos[2][8], clen[2][8];
  float ap[2][4][PV_A]; int apos[2][4], alen[2][4];
} pfx_t;
static pfx_t PFT[AG_TRACKS];
static void pfx_reset(void)                                /* (at a new rate: everything quiet, the lengths for it) */
{
  memset(PFT, 0, sizeof PFT);
  for (int t = 0; t < AG_TRACKS; t++)
    for (int c = 0; c < 2; c++) {
      for (int i = 0; i < 8; i++) { int n = (int)((float)(PV_CL[i] + 23 * c) * SR * (1.0f / 44100.0f)); PFT[t].clen[c][i] = n < 16 ? 16 : n > PV_C ? PV_C : n; }
      for (int i = 0; i < 4; i++) { int n = (int)((float)(PV_AL[i] + 23 * c) * SR * (1.0f / 44100.0f)); PFT[t].alen[c][i] = n < 8 ? 8 : n > PV_A ? PV_A : n; }
    }
}
static void pfx_sub(const bus_t *b0, const bus_t *b1, int o, uint32_t tracks, float *dl, float *dr)
{
  for (int t = 0; t < AG_TRACKS; t++) {
    if (!(tracks >> t & 1)) continue;
    pfx_t *T = &PFT[t];
    const int in = b0->tused[t] || b1->tused[t];
    if (in) {
      const agb_pfx *np = b1->tp[t] ? b1->tp[t] : b0->tp[t];
      if (np != T->p && T->p) {                            /* another sound's effects: the last one's echoes and room end here */
        memset(T->cbuf, 0, sizeof T->cbuf); memset(T->dbuf, 0, sizeof T->dbuf); memset(T->pre, 0, sizeof T->pre);
        memset(T->comb, 0, sizeof T->comb); memset(T->cst, 0, sizeof T->cst); memset(T->ap, 0, sizeof T->ap);
        T->hp_x = T->hp_y = T->lp_y = 0; T->dt[0] = T->dt[1] = 0;
      }
      T->p = np; T->live = (int)(14.0f * SR);
    }
    if (T->live <= 0 || !T->p) continue;
    T->live -= AG_SUB;
    const agb_pfx *p = T->p;
    float xf[AG_SUB], cl[AG_SUB], cr[AG_SUB], bs[AG_SUB];   /* (bs: the dry as the chain passes it on) */
    for (int k = 0; k < AG_SUB; k++) {
      xf[k] = in ? (b0->tused[t] ? b0->tfx[t][o + k] : 0.0f) + (b1->tused[t] ? b1->tfx[t][o + k] : 0.0f) : 0.0f;
    }
    {                                                      /* the chorus, then the delay */
      if (p->on & 1) {
        const float a = p->ch_amt, hz = 0.1f + 0.9f * p->ch_speed, sw = 0.008f * p->ch_depth * SR, mid = (0.014f + 0.0015f * p->ch_depth) * SR;
        const float off = 0.5f * p->ch_width * p->ch_width * p->ch_width, amt = a * (1.3f - 0.3f * a) * (1.0f / 3.0f), dr0 = 1.0f - 0.7f * a * a;
        const float ah = 1.0f - 2.0f * 3.14159265f * 72.0f * ISR, al = 1.0f - f_exp2(-2.0f * 3.14159265f * 2100.0f * ISR * 1.442695f);
        float ph = T->cph, hx = T->hp_x, hy = T->hp_y, ly = T->lp_y; int w = T->cw;
        for (int k = 0; k < AG_SUB; k++) {
          float x = xf[k];
          hy = ah * (hy + x - hx); hx = x; ly += (hy - ly) * al;          /* (what goes in: 72 Hz to 2.1 kHz) */
          T->cbuf[w] = snap0(ly);
          ph += hz * ISR; if (ph >= 1.0f) ph -= 1.0f;
          float sl = 0, sr = 0;
          for (int j = 0; j < 3; j++) {
            float a = ph + (float)j * (1.0f / 3.0f);
            float r1 = (float)(w + PC_N) - (mid + sw * fsin(a)), r2 = (float)(w + PC_N) - (mid + sw * fsin(a + off));
            int i1 = (int)r1, i2 = (int)r2; float f1 = r1 - (float)i1, f2 = r2 - (float)i2;
            float a1 = T->cbuf[i1 & (PC_N - 1)], a2 = T->cbuf[i2 & (PC_N - 1)];
            sl += a1 + (T->cbuf[(i1 + 1) & (PC_N - 1)] - a1) * f1; sr += a2 + (T->cbuf[(i2 + 1) & (PC_N - 1)] - a2) * f2;
          }
          bs[k] = x * dr0; cl[k] = bs[k] + sl * amt; cr[k] = bs[k] + sr * amt;
          w = (w + 1) & (PC_N - 1);
        }
        T->cph = ph; T->hp_x = snap0(hx); T->hp_y = snap0(hy); T->lp_y = snap0(ly); T->cw = w;
      } else for (int k = 0; k < AG_SUB; k++) bs[k] = cl[k] = cr[k] = xf[k];
      if (p->on & 2) {
        float *c2[2] = { cl, cr };
        int w = T->dw;
        for (int c = 0; c < 2; c++) {
          float to = p->dl_t[c] * ((p->on & 8) ? beat_len : SR), d = T->dt[c], fb = p->dl_fb[c], lv = p->dl_lv[c];
          if (to < 1.0f) to = 1.0f;
          if (to > (float)(PD_N - 4)) to = (float)(PD_N - 4);
          if (d < 1.0f) d = to;
          int16_t *B = T->dbuf[c]; float *x = c2[c]; int wc = w;
          for (int k = 0; k < AG_SUB; k++) {
            d += (to - d) * 0.0005f;                       /* (a time that changes glides there) */
            float rp = (float)(wc + PD_N) - d; int i0 = (int)rp; float fr = rp - (float)i0;
            float a = (float)B[i0 & (PD_N - 1)], tap = (a + ((float)B[(i0 + 1) & (PD_N - 1)] - a) * fr) * (1.0f / DLSC);
            B[wc] = q16(x[k] + fb * tap, DLSC);
            x[k] += lv * tap;
            wc = (wc + 1) & (PD_N - 1);
          }
          T->dt[c] = d;
        }
        T->dw = (w + AG_SUB) & (PD_N - 1);
      }
    }
    if (p->on & 4) {                                       /* the reverb, on what the delay gives (both sides, as one) */
      const float fb = 0.7f + 0.28f * p->rv_size, dmp = 0.4f * p->rv_damp, wet = 3.0f * p->rv_wet;
      int pd = (int)(p->rv_pre * SR); if (pd < 0) pd = 0; if (pd > PR_N - 1) pd = PR_N - 1;
      int pw = T->pw;
      for (int k = 0; k < AG_SUB; k++) {
        T->pre[pw] = cl[k] + cr[k];
        int rp = pw - pd; if (rp < 0) rp += PR_N;
        float x = T->pre[rp] * 0.015f;
        if (++pw >= PR_N) pw = 0;
        float out[2];
        for (int c = 0; c < 2; c++) {
          float acc = 0;
          for (int i = 0; i < 8; i++) {
            int q = T->cpos[c][i]; float y = T->comb[c][i][q];
            T->cst[c][i] = snap0(y * (1.0f - dmp) + T->cst[c][i] * dmp);
            T->comb[c][i][q] = x + T->cst[c][i] * fb;
            if (++q >= T->clen[c][i]) q = 0;
            T->cpos[c][i] = q; acc += y;
          }
          for (int i = 0; i < 4; i++) {
            int q = T->apos[c][i]; float bo = T->ap[c][i][q];
            T->ap[c][i][q] = snap0(acc + bo * 0.5f); acc = bo - acc;
            if (++q >= T->alen[c][i]) q = 0;
            T->apos[c][i] = q;
          }
          out[c] = acc;
        }
        cl[k] += out[0] * wet; cr[k] += out[1] * wet;
      }
      T->pw = pw;
    }
    for (int k = 0; k < AG_SUB; k++) { dl[k] += cl[k] - bs[k]; dr[k] += cr[k] - bs[k]; }   /* (only what the chain adds: the voice's dry is heard already) */
  }
}
#endif

#ifdef AG_HOST_SLOTS
/* The players an effect works on: each one's dry (with its preset's own effects) through it, and then to the others. Its
   sends to the chorus, the echo and the room are made again from what the effect gives, as strong as they were beside the
   dry; while it changes nothing they are the voices' own. */
static void ins_tracks(void)
{
  bus_t *b0 = &BUS[0], *b1 = &BUS[1];
  const int nf = blk_sub * AG_SUB;
  for (int t = 0; t < AG_TRACKS; t++) {
    if (!(ins_on >> t & 1)) continue;
    const int at = B_N + 5 * t;
    float *L = b0->x[at + B_L], *R = b0->x[at + B_R], dl[AG_BLOCK], dr[AG_BLOCK], ed = 0, es[3] = { 0, 0, 0 };
    for (int j = 0; j < 5; j++) { float *x = b0->x[at + j]; const float *y = b1->x[at + j]; for (int i = 0; i < nf; i++) x[i] += y[i]; }
#ifdef AG_SYNTH_SLOTS
    for (int o = 0; o < nf; o += AG_SUB) pfx_sub(b0, b1, o, 1u << t, L + o, R + o);
#endif
    for (int i = 0; i < nf; i++) { dl[i] = L[i]; dr[i] = R[i]; ed += 0.5f * (L[i] * L[i] + R[i] * R[i]); }
    ins_run(t, L, R, nf);
#ifdef AG_FX_TO
    if (fx_on_player(t)) {                                 /* the FX pad's effects that are this player's alone */
      fx_who = t + 1;
      for (int o = 0; o < nf; o += AG_SUB) {
        fx_tick();
        fx_sub(L + o, R + o);
        if (fx_room_send(L + o, R + o, b0->x[B_REV] + o, b0->x[B_DLY] + o)) b0->used[B_REV] = b0->used[B_DLY] = 1;
      }
      fx_who = 0;
    }
#endif
    int same = 1;
    for (int i = 0; i < nf; i++) same &= (dl[i] == L[i]) & (dr[i] == R[i]);
    const float w0 = INT[t].w, w1 = same ? 0.0f : 1.0f, dw = (w1 - w0) / (float)nf, loud = ed > 1e-9f * (float)nf;
    for (int j = 0; j < 3; j++) {
      const float *x = b0->x[at + B_CHO + j]; float r0 = INT[t].r[j], r1 = r0;
      if (loud) {                                          /* (what rings on after the player's last note keeps its part) */
        for (int i = 0; i < nf; i++) es[j] += x[i] * x[i];
        float is = f_sqrt(es[j] / ed); if (is > 4.0f) is = 4.0f;
        if (!INT[t].known) r0 = r1 = is; else r1 = r0 + (is - r0) * 0.05f;
      }
      INT[t].r[j] = r1;
      const int own = b0->used[at + B_CHO + j] || b1->used[at + B_CHO + j], made = (w0 > 0 || w1 > 0) && (r0 > 0.001f || r1 > 0.001f);
      if (!own && !made) continue;
      float *to = b0->x[B_CHO + j], w = w0, r = r0; const float dr1 = (r1 - r0) / (float)nf;
      if (w0 == 0 && w1 == 0) for (int i = 0; i < nf; i++) to[i] += x[i];
      else for (int i = 0; i < nf; i++) { w += dw; r += dr1; to[i] += x[i] + (0.5f * (L[i] + R[i]) * r - x[i]) * w; }
      b0->used[B_CHO + j] = 1;
    }
    if (loud) INT[t].known = 1;
    INT[t].w = w1;
#ifdef AG_HUB
    float *l = b0->x[fx_through(t) ? B_L : B_L2], *r = b0->x[fx_through(t) ? B_R : B_R2];
#else
    float *l = b0->x[B_L], *r = b0->x[B_R];
#endif
    for (int i = 0; i < nf; i++) { l[i] += L[i]; r[i] += R[i]; }
  }
}
#endif

static void click_sub(float *dl, float *dr, int o)
{
  if (ck_at < 0 && ck_env < 1e-4f) return;
  for (int k = 0; k < AG_SUB; k++) {
    if (o + k == ck_at) {
      ck_at = -1; ck_ph = 0;
      ck_env = ck_acc ? 0.24f : 0.15f;
      ck_inc = (ck_acc ? 1568.0f : 1046.5f) * ISR;
      ck_dec = 1.0f - 1.0f / (0.010f * SR);                /* (about 10 ms: a tick, not a beep) */
    }
    if (ck_env < 1e-4f) continue;
    float x = fsin(ck_ph) * ck_env;
    ck_ph += ck_inc; if (ck_ph >= 1.0f) ck_ph -= 1.0f;
    ck_env *= ck_dec;
#ifdef AG_CLICK_APART
#ifdef AG_HEADROOM
    const float mg = ag_prm.headroom && !ag_prm.speaker ? mix_gain() : 1.0f;
#else
    const float mg = 1.0f;
#endif
    if (ck_to) { ck_to[o + k] = x * 1.1f * mg * f_clamp(ag_prm.volume, 0.0f, 1.0f); continue; }   /* (as loud as the output makes it) */
#endif
    dl[k] += x; dr[k] += x;
  }
  if (ck_env < 1e-4f) ck_env = 0;
}

void ag_block_end(float *out_l, float *out_r)
{
  const bus_t *b0 = &BUS[0], *b1 = &BUS[1];
  float sp = f_clamp(ag_prm.space, 0.0f, 1.0f), vol = f_clamp(ag_prm.volume, 0.0f, 1.0f);
  float dtg = beat_len * 0.375f; while (dtg > AG_ECHO_N - 8) dtg *= 0.5f; if (dtg < 128) dtg = 128;
  const int half = AG_SUB / 2;
  float opk = 0;
#ifdef AG_HOST_SLOTS
  for (int i = 0; i < ins_n; i++) host_tell(&HS[INS[i].slot]);
#endif
  fx_plan();                                               /* the FX pad: who has each processor; the macros glide */
#ifdef AG_HOST_SLOTS
  if (ins_on) ins_tracks();
#endif
  for (int s = 0; s < blk_sub; s++) {
    float dl[AG_SUB], dr[AG_SUB], sv[AG_SUB], ev[AG_SUB];
    const int o = s * AG_SUB;
    fx_tick();
    for (int k = 0; k < AG_SUB; k++) { dl[k] = b0->x[B_L][o + k] + b1->x[B_L][o + k]; dr[k] = b0->x[B_R][o + k] + b1->x[B_R][o + k]; sv[k] = b0->x[B_REV][o + k] + b1->x[B_REV][o + k]; }

    /* chorus */
    if (b0->used[B_CHO] || b1->used[B_CHO]) cho_live = CHN + AG_SUB;
    if (cho_live > 0) {
      cho_live -= AG_SUB;
      cho_p1 += 0.6f * ISR * AG_SUB; if (cho_p1 >= 1) cho_p1 -= 1; cho_p2 += 0.47f * ISR * AG_SUB; if (cho_p2 >= 1) cho_p2 -= 1;
      float e1 = (0.012f + 0.004f * fsin(cho_p1)) * SR, e2 = (0.016f + 0.005f * fsin(cho_p2)) * SR;
      if (e1 > CHN - 4) e1 = CHN - 4;
      if (e2 > CHN - 4) e2 = CHN - 4;
      float d1 = cho_d1, d2 = cho_d2, dd1 = (e1 - d1) * (1.0f / AG_SUB), dd2 = (e2 - d2) * (1.0f / AG_SUB);
      cho_d1 = e1; cho_d2 = e2;
      int w = cho_w;
      const float *c0 = b0->x[B_CHO] + o, *c1 = b1->x[B_CHO] + o;
      for (int k = 0; k < AG_SUB; k++) {
        cho_buf[w] = c0[k] + c1[k];
        d1 += dd1; d2 += dd2;
        float r1 = (float)(w + CHN) - d1, r2 = (float)(w + CHN) - d2; int i1 = (int)r1, i2 = (int)r2; float f1 = r1 - (float)i1, f2 = r2 - (float)i2;
        float a1 = cho_buf[i1 & (CHN - 1)], a2 = cho_buf[i2 & (CHN - 1)];
        dl[k] += a1 + (cho_buf[(i1 + 1) & (CHN - 1)] - a1) * f1;
        dr[k] += a2 + (cho_buf[(i2 + 1) & (CHN - 1)] - a2) * f2;
        w = (w + 1) & (CHN - 1);
      }
      cho_w = w;
    }

    /* Variverb (the FX pad): the mix into the echo and the room while it is touched */
    for (int k = 0; k < AG_SUB; k++) ev[k] = 0;
    int evl = fx_room_send(dl, dr, sv, ev);

    /* the echo: ping-pong, a dotted eighth, a little darker each time round */
    if (b0->used[B_DLY] || b1->used[B_DLY] || evl) ec_quiet = 0;
    if (ec_quiet < AG_ECHO_N) {
      const float *e0 = b0->x[B_DLY] + o, *e1 = b1->x[B_DLY] + o;
      float fbk = 0.42f, eg = 0.6f, rs = 0.08f;
      float lp0 = ec_lp[0], lp1 = ec_lp[1], z = ec_z, pl = ec_prev[0], pr = ec_prev[1], tme = ec_time;
      int w = ec_w, quiet = ec_quiet;
      for (int j = 0; j < half; j++) {
        int k = 2 * j;
        float x0 = e0[k] + e1[k] + ev[k], x1 = e0[k + 1] + e1[k + 1] + ev[k + 1];
        float xin = 0.25f * z + 0.5f * x0 + 0.25f * x1; z = x1;
        tme += (dtg - tme) * 0.0008f;
        float rp = (float)(w + AG_ECHO_N) - tme; int i0 = (int)rp; float fr = rp - (float)i0;
        if (i0 >= AG_ECHO_N) i0 -= AG_ECHO_N;
        int i1 = i0 + 1; if (i1 >= AG_ECHO_N) i1 = 0;
        float el = ((float)ec_buf[0][i0] + (float)(ec_buf[0][i1] - ec_buf[0][i0]) * fr) * (1.0f / DLSC);
        float er = ((float)ec_buf[1][i0] + (float)(ec_buf[1][i1] - ec_buf[1][i0]) * fr) * (1.0f / DLSC);
        lp0 += (el - lp0) * 0.6975f; lp1 += (er - lp1) * 0.6975f;
        int16_t wl = q16(xin + lp1 * fbk, DLSC), wr = q16(lp0 * fbk, DLSC);
        ec_buf[0][w] = wl; ec_buf[1][w] = wr; if (++w >= AG_ECHO_N) w = 0;
        quiet = (wl | wr) ? 0 : quiet + 1;
        float ml = 0.5f * (pl + el), mr = 0.5f * (pr + er); pl = el; pr = er;
        dl[k] += ml * eg; dr[k] += mr * eg; dl[k + 1] += el * eg; dr[k + 1] += er * eg;
        sv[k] += (ml + mr) * rs; sv[k + 1] += (el + er) * rs;
      }
      ec_w = w; ec_z = z; ec_prev[0] = pl; ec_prev[1] = pr; ec_time = tme; ec_quiet = quiet;
      ec_lp[0] = snap0(lp0); ec_lp[1] = snap0(lp1);
      if (ec_quiet >= AG_ECHO_N) { ec_lp[0] = ec_lp[1] = ec_z = ec_prev[0] = ec_prev[1] = 0; }
    } else ec_time += (dtg - ec_time) * 0.0127f;

    /* the room: SPACE is its size as well as how much goes in (in the middle, as each sound was made) */
    if (b0->used[B_REV] || b1->used[B_REV] || ec_quiet < AG_ECHO_N || evl) rv_quiet = 0;
    if (rv_quiet < AG_ROOM_N / 2) {
      float g = fx_room_g(sp > 0.5f ? 0.86f + 0.24f * (sp - 0.5f) : 0.86f - 0.3f * (0.5f - sp));   /* (Variverb takes it over) */
      float dmp = fx_room_dmp(0.42f), rg = 0.5f, z = rv_z, pl = rv_prev[0], pr = rv_prev[1];
      int any = 0;
#ifdef AG_ROOM_DENSE
      const int dense = ag_prm.dense != 0;
      if (dense != df_was) { df_was = dense; memset(df_buf, 0, sizeof df_buf); memset(ap_buf, 0, sizeof ap_buf); }
#endif
      for (int j = 0; j < half; j++) {
        int k = 2 * j;
        float x0 = sv[k], x1 = sv[k + 1];
        float inx = 0.25f * z + 0.5f * x0 + 0.25f * x1; z = x1;
#ifdef AG_ROOM_DENSE
        float in8[RVN];
        if (dense) {
          for (int a = 0; a < RVN; a++) in8[a] = inx;
          for (int st = 0; st < DFS; st++) {
            for (int a = 0; a < RVN; a++) {
              float *line = df_buf[a] + df_off[st][a]; int p = df_pos[st][a];
              float was = line[p]; line[p] = in8[a]; if (++p >= df_len[st][a]) p = 0;
              df_pos[st][a] = p; in8[a] = df_turn[st] >> a & 1 ? -was : was;
            }
            df_mix(in8);
          }
        } else
#endif
        for (int a = 0; a < 2; a++) {
          float d = ap_buf[a][ap_pos[a]], xx = inx + d * 0.5f;
          ap_buf[a][ap_pos[a]] = snap0(xx); if (++ap_pos[a] >= ap_len[a]) ap_pos[a] = 0;
          inx = d - xx * 0.5f;
        }
        float rd[RVN], sum = 0;
        for (int a = 0; a < RVN; a++) { rd[a] = (float)rv_buf[rv_off[a] + rv_pos[a]] * (1.0f / DLSC); rv_lp[a] += (rd[a] - rv_lp[a]) * dmp; sum += rv_lp[a]; }
        sum *= 2.0f / RVN;
        float wl = 0, wr = 0;
        for (int a = 0; a < RVN; a++) {
#ifdef AG_ROOM_DENSE
          int16_t wv = q16((rv_lp[a] - sum) * g + (dense ? in8[a] : inx), DLSC);
#else
          int16_t wv = q16((rv_lp[a] - sum) * g + inx, DLSC);
#endif
          rv_buf[rv_off[a] + rv_pos[a]] = wv; if (++rv_pos[a] >= rv_len[a]) rv_pos[a] = 0;
          any |= wv;
          if (a & 1) wr += rd[a] * (a & 2 ? 1.0f : -1.0f); else wl += rd[a] * (a & 2 ? 1.0f : -1.0f);
        }
        float ml = 0.5f * (pl + wl), mr = 0.5f * (pr + wr); pl = wl; pr = wr;
        dl[k] += ml * rg; dr[k] += mr * rg; dl[k + 1] += wl * rg; dr[k + 1] += wr * rg;
      }
      rv_z = z; rv_prev[0] = pl; rv_prev[1] = pr;
      for (int a = 0; a < RVN; a++) rv_lp[a] = snap0(rv_lp[a]);
      rv_quiet = any ? 0 : rv_quiet + half;
      if (rv_quiet >= AG_ROOM_N / 2) {
        rv_z = rv_prev[0] = rv_prev[1] = 0; for (int a = 0; a < RVN; a++) rv_lp[a] = 0; memset(ap_buf, 0, sizeof ap_buf);
#ifdef AG_ROOM_DENSE
        memset(df_buf, 0, sizeof df_buf);
#endif
      }
    }

#ifdef AG_SYNTH_SLOTS
    pfx_sub(b0, b1, o, ~INS_ON, dl, dr);                            /* the presets' own effects, each on its track */
#endif
#ifdef AG_HOST_SLOTS
    if (ins_n) ins_run(-1, dl, dr, AG_SUB);                /* the host's effects on everything */
#endif
#ifdef AG_PUNCH
    pn_sub(dl, dr, s);                                     /* the punch-ins, on all that plays (ag_punch.h) */
#endif
#ifdef AG_LOOP_SLOTS
    ride_sub(dl, dr);                                      /* the arrangement's filter, echo and the rest, and the bend (ag_ride.h) */
#endif
    fx_sub(dl, dr);                                        /* the FX pad: its drive, filter, moving delays and delay */
#ifdef AG_HUB
    if (ag_prm.fx_mask != 15) {                            /* (AG_HUB, T10) the masked-out tracks' dry pair, after the FX pad;
                                                              (all through, 0xF: not even a +0, so the sound is today's, bit for bit) */
      const float *l0 = b0->x[B_L2] + o, *l1 = b1->x[B_L2] + o, *r0 = b0->x[B_R2] + o, *r1 = b1->x[B_R2] + o;
      for (int k = 0; k < AG_SUB; k++) { dl[k] += l0[k] + l1[k]; dr[k] += r0[k] + r1[k]; }
    }
#endif
    click_sub(dl, dr, o);                                  /* (0.4) the loops' click */

    /* the output: no DC (a blocker at 3.5 Hz); with headphones a soft knee, never past the ends; on the speaker its voice,
       one channel, never past the ceiling MASTER leaves (ag_prm.room); the two fade into each other when the jack changes */
    float *ol = out_l + o, *orr = out_r + o, og = vol * 1.0f;
    int spk = ag_prm.speaker != 0;
    for (int k = 0; k < AG_SUB; k++) {
      float xl = dl[k], xr = dr[k];
      dc_y[0] = xl - dc_x[0] + 0.9995f * dc_y[0]; dc_x[0] = xl; dl[k] = dc_y[0] = snap0(dc_y[0]);
      dc_y[1] = xr - dc_x[1] + 0.9995f * dc_y[1]; dc_x[1] = xr; dr[k] = dc_y[1] = snap0(dc_y[1]);
    }
#ifdef AG_HEADROOM
    if (ag_prm.headroom && !spk) {
      const float mg = mix_gain();
      if (mg != 1.0f) for (int k = 0; k < AG_SUB; k++) { dl[k] *= mg; dr[k] *= mg; }
      headroom_sub(dl, dr);
    } else headroom_reset();
#endif
    if (spk || spk_mix > 0.0005f) {
      float vx[AG_SUB], room = ag_prm.room < 1.0f ? 1.0f : ag_prm.room > 16.0f ? 16.0f : ag_prm.room, ir = 1.0f / room;
      if (!spk_run) { spk_voice_init(&spk_v); spk_run = 1; }
      spk_v.ceiling = SV_CEIL * room / (og > 0.05f ? og : 0.05f);
      for (int k = 0; k < AG_SUB; k++) vx[k] = 0.5f * (dl[k] + dr[k]);
      spk_voice_block(&spk_v, vx, AG_SUB);
      for (int k = 0; k < AG_SUB; k++) {
        float v = vx[k] * og, yl = v, yr = v;
        spk_mix += ((float)spk - spk_mix) * 0.004f;
        if (spk && spk_mix > 0.9995f) spk_mix = 1.0f;
        if (spk_mix < 1.0f) {                              /* (the knee as well, while they fade) */
          yl = f_tanh(dl[k] * 1.1f) * og; yr = f_tanh(dr[k] * 1.1f) * og;
          yl += (v - yl) * spk_mix; yr += (v - yr) * spk_mix;
        }
        if (yl > room) yl = room;
        if (yl < -room) yl = -room;
        if (yr > room) yr = room;
        if (yr < -room) yr = -room;
        ol[k] = yl; orr[k] = yr;
        float a = yl < 0 ? -yl : yl, c = yr < 0 ? -yr : yr; if (c > a) a = c; a *= ir; if (a > opk) opk = a;
      }
    } else {
      spk_run = 0; spk_mix = 0;
      for (int k = 0; k < AG_SUB; k++) {
#ifdef AG_HEADROOM
        float yl = (ag_prm.headroom ? hr_knee(dl[k] * 1.1f) : f_tanh(dl[k] * 1.1f)) * og, yr = (ag_prm.headroom ? hr_knee(dr[k] * 1.1f) : f_tanh(dr[k] * 1.1f)) * og;
#else
        float yl = f_tanh(dl[k] * 1.1f) * og, yr = f_tanh(dr[k] * 1.1f) * og;
#endif
        if (yl > 1) yl = 1;
        if (yl < -1) yl = -1;
        if (yr > 1) yr = 1;
        if (yr < -1) yr = -1;
        ol[k] = yl; orr[k] = yr;
        float a = yl < 0 ? -yl : yl, c = yr < 0 ? -yr : yr; if (c > a) a = c; if (a > opk) opk = a;
      }
    }
  }

  /* for the screen */
  int nv = 0;
  for (int i = 0; i < AG_VOICES; i++) {
    const voice *v = &V[i];
    if (v->on) nv++;
    ag_st.v_track[i] = v->on ? v->track : -1; ag_st.v_note[i] = v->note;
    ag_st.v_pitch[i] = v->kit ? (float)v->note + v->bend : (float)v->note + (v->pitch - v->target) + v->sl + v->bend;
    ag_st.v_press[i] = v->press; ag_st.v_slide[i] = v->slide; ag_st.v_amp[i] = v->on ? v->amp : 0.0f;
#ifdef AG_SNAP_HANDS
    ag_st.v_hand[i] = (float)((v->age & 4095u) * 2u + (v->gate ? 1u : 0u)) + 0.98f * f_clamp(v->gate ? v->strike : v->lift, 0.0f, 1.0f);
#endif
  }
#ifdef AG_HOST_SLOTS
  for (int i = 0, j = 0; i < AG_VOICES; i++) {             /* (the notes of the host's instruments, in the places left) */
    if (!HN[i].id) continue;
    while (j < AG_VOICES && V[j].on) j++;
    if (j == AG_VOICES) break;
    const hnote *n = &HN[i];
    ag_st.v_track[j] = n->track; ag_st.v_note[j] = n->note; ag_st.v_pitch[j] = (float)n->note + n->bend;
    ag_st.v_press[j] = n->press; ag_st.v_slide[j] = n->slide; ag_st.v_amp[j] = HS[n->slot].pk;
#ifdef AG_SNAP_HANDS
    ag_st.v_hand[j] = (float)((n->age & 4095u) * 2u + 1u) + 0.98f * n->strike;
#endif
    j++; nv++;
  }
#endif
  ag_st.voices = nv;
  for (int t = 0; t < AG_TRACKS; t++) { float p = b0->pk[t] > b1->pk[t] ? b0->pk[t] : b1->pk[t]; ag_st.peak[t] = p; }
  ag_st.out_peak = opk;
  if (ck_at >= blk_sub * AG_SUB) ck_at = -1;               /* (a click asked past the block's end: not this time) */
  nd_wait = 0;                                             /* (a delay is for the notes of one block) */
  fx_state();
#ifdef AG_PUNCH
  pn_state();
#endif
  ag_st.blocks = ag_st.blocks + 1u;
}
