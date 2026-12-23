/* AFTERGLOW for the FM-1 – the built-in sounds (included by ag_engine.c only).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * Each sound is wired the way ROLI's own Equator presets mostly are (269 of them read): STRIKE sets the level and opens
 * the filter, PRESS swells (level, filter, vibrato), GLIDE bends the pitch (always, outside this table), SLIDE moves
 * the timbre (filter, wavetable, the second oscillator), LIFT shortens or lengthens the release. Three macros a sound,
 * named for what they do, sit on K1..K3; in the middle every macro leaves the sound as it was made.
 *
 * The colours are a sound's two, as NOISE gave each of its sounds: the pad shades from the first to the second across
 * the octave, the root white. Levels are matched by the bench (bench/bench.c): every sound's gain is set so a held
 * chord at a middle strike measures the same loudness. */

/* the waves an oscillator plays */
enum { W_NONE, W_SINE, W_TRI, W_SAW, W_PULSE, W_WT };           /* W_WT + n: wavetable n (ag_wt.h) */
#define W_SMP 250                                               /* a bank's samples (ag_bank.h): oscillator A only */
#define W_VOWELS (W_WT + FPW_VOWELS)
#define W_SYNC   (W_WT + FPW_SYNC)
#define W_CHIP   (W_WT + FPW_CHIP)
#define W_GLASS  (W_WT + FPW_GLASS)
#define W_GROWL  (W_WT + FPW_GROWL)
#define W_BARS   (W_WT + FPW_BARS)
enum { F_OFF, F_LP, F_LP24, F_BP, F_HP,                         /* the filter */
       /* (native, AG_SYNTH_SLOTS: a four-pole ladder whose four poles all feed back, heard after its second pole or its
          fourth, low or high: a synth preset's filter as the packs' synthesizer has it. Resonance is that filter's
          own 0 .. 1.) */
       F_LAD12, F_LAD24, F_LHP12, F_LHP24 };
enum { L_SINE, L_TRI, L_SQR, L_SH, L_SAW };                     /* the LFO's shape */

/* the matrix: what moves (a source) and what it moves (a destination), by how much (percent of the destination's span) */
enum { S_STRIKE, S_PRESS, S_SLIDE, S_LIFT, S_M1, S_M2, S_M3, S_KEY, S_RAND, S_ENV2, S_LFO, S_GLIDE,
#ifdef AG_PRESS
       S_LEAN,                                                  /* pressing harder than a resting finger does (LEAN, below) */
#endif
       S_N };
enum { D_NONE,
       D_CUT,      /* 60 semitones of cutoff */
       D_RES,      /* the whole resonance */
       D_PITCH,    /* 12 semitones */
       D_FINE,     /* 1 semitone */
       D_MIX,      /* oscillator B's share, all of it */
       D_FM,       /* B modulating A: an index of 4 */
       D_POS,      /* the wavetable's place (or a pulse's width), all of it */
       D_LEVEL,    /* the level: from (1 - amount) at no source to all of it at full (amount < 0: it ducks) */
       D_DRIVE, D_NOISE, D_SUB,       /* all of each */
       D_VIB,      /* a vibrato of 1 semitone (5.5 Hz, of its own) */
       D_TREM,     /* a tremolo, all the way down */
       D_LRATE,    /* the LFO's rate, 3 octaves */
       D_LDEPTH,   /* everything the LFO moves, twice as much at 100 */
       D_ATK, D_DEC, D_REL,           /* times: 4 octaves (16 x) longer at 100 */
       D_E2,       /* everything envelope 2 moves, twice as much at 100 */
       D_DET,      /* 50 cents more between the oscillators (and the unison pair) */
       D_PAN,      /* all the way */
       D_SPACE,    /* the sound's echo and room sends, twice as much at 100 */
       D_GLIDE,    /* a mono sound's legato glide time, 3 octaves */
#ifdef AG_SYNTH_SLOTS
       D_SUS,      /* (a slot's synth voice) where the level's envelope stays under a held key: all of it at 100 */
#endif
       D_N };

typedef struct { uint8_t src, dst, sq; int8_t amt; } ag_route;     /* sq: the source squared (a gentler start); in a slot's
                                                                      synth voice more ways (ag_engine.c, bent) */
#define AG_ROUTES 8
#ifdef AG_PRESS
#ifndef AG_SYNTH_SLOTS
#error "AG_PRESS is the native build's (AG_SYNTH_SLOTS): it holds notes up by D_SUS"
#endif
#define AG_LEANS 4                                                /* more routes a sound: LEAN, at the end */
#else
#define AG_LEANS 0
#endif
typedef struct {
  const char *name;
  uint8_t cat, kit, mono; int8_t oct;
  uint32_t col[2];
  const char *mac[3];
  uint8_t wa, wb;                 /* oscillator A, oscillator B */
  float pos;                      /* a wavetable's place 0..1, or a pulse's narrowing (0 square, 1 a sliver) */
  float semi, det;                /* B's distance from A: semitones, and cents */
  float mix;                      /* B's share of what is heard (0: B only modulates A, if fm) */
  float fm;                       /* B modulating A's phase: the index */
  float spread;                   /* a second A, this many cents apart (0: none) */
  float sub, noise;               /* a sine an octave under A; white noise */
  uint8_t ftype;
  float cut, res, ktrk, drive;    /* cutoff as a note number (60 = 262 Hz, 132 = open); 0..1; follows the note; 0..1 */
  float a, d, s, r;               /* the level's envelope: seconds, the sustain 0..1 */
  float a2, d2, s2, r2;           /* envelope 2 */
  float e2cut, e2pitch, e2fm, e2pos;   /* what envelope 2 moves: semitones of cutoff, semitones of pitch, FM index, place */
  uint8_t lshape;
  float lrate, ldelay;            /* Hz; seconds before it comes in (over as long again) */
  float lvib, lcut, lamp, lpos;   /* what the LFO moves: semitones, semitones of cutoff, level 0..1, place */
  float glide;                    /* a mono sound's legato glide (s) */
  float pan, gain, cho, dly, rev; /* where it sits, its level, its sends */
  ag_route rt[AG_ROUTES + AG_LEANS];
  uint16_t zone0, nzones;         /* a bank's sound (wa = W_SMP): its zones */
#ifdef AG_SYNTH_SLOTS
  float lzero, e2zero;            /* (a slot's synth voice) how much of what the LFO and envelope 2 move is not there
                                     until the matrix brings it (LDEPTH, E2): 0 all of it is, 1 none */
  uint8_t fall, rel;              /* (a slot's synth voice) a fall of the level's envelope, and its release, that is
                                     over on time: d or r is then the whole of its time, and its curve is
                                     (b^q - 1) / (b - 1) with q going from 1 to 0 and b = 2^((n - 64) / 12): n = 64 a
                                     straight line, 88 as a level is heard (b = 4), more: steeper first; less than
                                     64: the same turned round (slow first, steep at its end). 0: the engine's own,
                                     which comes ever nearer and is never there */
  uint8_t fall2, rel2;            /* (a slot's synth voice) the same for envelope 2 */
  int16_t pfx;                    /* (a slot's synth voice) its own effects: slot + 1 (ag_engine.c PFX), 0 none */
#endif
} ag_sound;

#define RGBX(r, g, b) (((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b))
/* the palette the sounds' colours come from: bright, and every one of them reads on the pad's LEDs */
#define C_AMBER   RGBX(255, 138, 61)
#define C_MAGENTA RGBX(255, 61, 154)
#define C_CYAN    RGBX(61, 214, 255)
#define C_BLUE    RGBX(77, 107, 255)
#define C_LAV     RGBX(181, 123, 255)
#define C_PINK    RGBX(255, 123, 213)
#define C_YELLOW  RGBX(255, 210, 63)
#define C_MINT    RGBX(123, 255, 224)
#define C_GREEN   RGBX(91, 227, 122)
#define C_VIOLET  RGBX(139, 61, 255)
#define C_ORANGE  RGBX(255, 107, 61)
#define C_GOLD    RGBX(255, 197, 61)
#define C_PEACH   RGBX(255, 179, 107)
#define C_RED     RGBX(255, 61, 107)
#define C_SKY     RGBX(61, 123, 255)
#define C_LILAC   RGBX(169, 139, 255)

#define AG_NSOUNDS 31
static const ag_sound SOUNDS[AG_NSOUNDS] = {
  /* ---------------------------------------------------------------------------------------------------- KEYS ---- */
  { .name = "AFTERGLOW", .cat = CAT_KEYS, .col = { C_AMBER, C_MAGENTA }, .mac = { "BELL", "BRIGHT", "MOTION" },
    .wa = W_SINE, .wb = W_SINE, .semi = 12, .fm = 0.55f, .sub = 0.12f,
    .ftype = F_LP, .cut = 112, .ktrk = 0.5f,
    .a = 0.003f, .d = 2.6f, .s = 0.32f, .r = 1.3f, .a2 = 0.001f, .d2 = 0.7f, .s2 = 0.0f, .r2 = 0.4f, .e2fm = 1.4f,
    .lshape = L_SINE, .lrate = 0.3f, .lcut = 12, .lamp = 0.16f,
    .gain = 0.402f, .cho = 0.4f, .dly = 0.3f, .rev = 0.6f,
    .rt = { { S_STRIKE, D_CUT, 0, 25 }, { S_STRIKE, D_FM, 1, 22 }, { S_PRESS, D_VIB, 1, 25 }, { S_SLIDE, D_FM, 0, 30 },
            { S_LIFT, D_REL, 0, -60 }, { S_M1, D_E2, 0, 70 }, { S_M2, D_CUT, 0, 40 }, { S_M3, D_LDEPTH, 0, 100 } } },
  { .name = "GLASS EP", .cat = CAT_KEYS, .col = { C_CYAN, C_BLUE }, .mac = { "TINE", "DRIVE", "TREMOLO" },
    .wa = W_SINE, .wb = W_SINE, .fm = 0.3f, .drive = 0.1f,
    .ftype = F_LP, .cut = 118, .ktrk = 0.4f,
    .a = 0.002f, .d = 1.8f, .s = 0.25f, .r = 0.5f, .a2 = 0.001f, .d2 = 0.25f, .s2 = 0.0f, .r2 = 0.2f, .e2fm = 1.6f,
    .gain = 0.812f, .cho = 0.35f, .dly = 0.15f, .rev = 0.35f,
    .rt = { { S_STRIKE, D_FM, 1, 40 }, { S_STRIKE, D_CUT, 0, 15 }, { S_PRESS, D_VIB, 1, 15 }, { S_SLIDE, D_FM, 0, 30 },
            { S_LIFT, D_REL, 0, -50 }, { S_M1, D_E2, 0, 70 }, { S_M2, D_DRIVE, 0, 60 }, { S_M3, D_TREM, 0, 70 } } },
  { .name = "VELVET", .cat = CAT_KEYS, .col = { C_LAV, C_PINK }, .mac = { "TONE", "BODY", "AIR" },
    .wa = W_SAW, .wb = W_PULSE, .semi = 12, .mix = 0.25f, .sub = 0.2f,
    .ftype = F_LP24, .cut = 76, .res = 0.2f, .ktrk = 0.6f,
    .a = 0.005f, .d = 1.2f, .s = 0.6f, .r = 0.4f, .a2 = 0.002f, .d2 = 0.4f, .s2 = 0.2f, .r2 = 0.4f, .e2cut = 30,
    .gain = 0.982f, .cho = 0.5f, .dly = 0.1f, .rev = 0.3f,
    .rt = { { S_STRIKE, D_CUT, 0, 30 }, { S_PRESS, D_CUT, 0, 30 }, { S_PRESS, D_LEVEL, 0, 20 }, { S_SLIDE, D_MIX, 0, 40 },
            { S_LIFT, D_REL, 0, -40 }, { S_M1, D_CUT, 0, 40 }, { S_M2, D_SUB, 0, 40 }, { S_M3, D_NOISE, 0, 40 } } },
  { .name = "MUSIC BOX", .cat = CAT_KEYS, .oct = 12, .col = { C_MINT, C_CYAN }, .mac = { "SHINE", "DECAY", "WAVER" },
    .wa = W_SINE, .wb = W_SINE, .semi = 19.02f, .fm = 0.25f,
    .ftype = F_OFF,
    .a = 0.001f, .d = 1.6f, .s = 0.0f, .r = 0.8f, .a2 = 0.001f, .d2 = 0.12f, .s2 = 0.0f, .r2 = 0.1f, .e2fm = 1.0f,
    .gain = 0.538f, .cho = 0.2f, .dly = 0.3f, .rev = 0.6f,
    .rt = { { S_STRIKE, D_FM, 1, 30 }, { S_PRESS, D_TREM, 0, 60 }, { S_SLIDE, D_FM, 0, 40 }, { S_LIFT, D_REL, 0, -40 },
            { S_M1, D_FM, 0, 30 }, { S_M2, D_DEC, 0, 60 }, { S_M3, D_VIB, 0, 15 } } },
  { .name = "CLAV", .cat = CAT_KEYS, .col = { C_GREEN, C_YELLOW }, .mac = { "FUNK", "WIDTH", "BITE" },
    .wa = W_PULSE, .wb = W_PULSE, .pos = 0.75f, .semi = 12, .mix = 0.2f,
    .ftype = F_BP, .cut = 88, .res = 0.45f, .ktrk = 0.7f,
    .a = 0.001f, .d = 0.5f, .s = 0.3f, .r = 0.1f, .a2 = 0.001f, .d2 = 0.15f, .s2 = 0.0f, .r2 = 0.1f, .e2cut = 24,
    .gain = 1.721f, .cho = 0.2f, .dly = 0.15f, .rev = 0.2f,
    .rt = { { S_STRIKE, D_CUT, 0, 30 }, { S_PRESS, D_CUT, 0, 25 }, { S_SLIDE, D_POS, 0, 40 }, { S_LIFT, D_REL, 0, -40 },
            { S_M1, D_RES, 0, 40 }, { S_M2, D_POS, 0, 40 }, { S_M3, D_DRIVE, 0, 60 } } },
  /* --------------------------------------------------------------------------------------------------- PLUCK ---- */
  { .name = "CLUB PLUCK", .cat = CAT_PLUCK, .col = { C_MAGENTA, C_LILAC }, .mac = { "CUTOFF", "DECAY", "DETUNE" },
    .wa = W_SAW, .wb = W_SAW, .det = 12, .mix = 0.5f, .spread = 8,
    .ftype = F_LP, .cut = 70, .res = 0.35f, .ktrk = 0.5f,
    .a = 0.001f, .d = 0.4f, .s = 0.0f, .r = 0.25f, .a2 = 0.001f, .d2 = 0.18f, .s2 = 0.0f, .r2 = 0.2f, .e2cut = 48,
    .gain = 2.006f, .cho = 0.2f, .dly = 0.4f, .rev = 0.35f,
    .rt = { { S_STRIKE, D_CUT, 0, 20 }, { S_STRIKE, D_E2, 0, 40 }, { S_PRESS, D_CUT, 0, 30 }, { S_SLIDE, D_RES, 0, 40 },
            { S_LIFT, D_REL, 0, -50 }, { S_M1, D_CUT, 0, 40 }, { S_M2, D_DEC, 0, 60 }, { S_M3, D_DET, 0, 40 } } },
  { .name = "KALIMBA", .cat = CAT_PLUCK, .col = { C_YELLOW, C_AMBER }, .mac = { "CLICK", "DECAY", "WOBBLE" },
    .wa = W_SINE, .wb = W_SINE, .semi = 29.2f, .fm = 0.4f,
    .ftype = F_OFF,
    .a = 0.001f, .d = 1.0f, .s = 0.0f, .r = 0.6f, .a2 = 0.001f, .d2 = 0.08f, .s2 = 0.0f, .r2 = 0.05f, .e2fm = 2.0f,
    .gain = 0.465f, .cho = 0.1f, .dly = 0.25f, .rev = 0.45f,
    .rt = { { S_STRIKE, D_FM, 1, 40 }, { S_PRESS, D_VIB, 1, 20 }, { S_SLIDE, D_FM, 0, 40 }, { S_LIFT, D_REL, 0, -40 },
            { S_M1, D_E2, 0, 80 }, { S_M2, D_DEC, 0, 60 }, { S_M3, D_VIB, 0, 20 } } },
  { .name = "SOFT PLUCK", .cat = CAT_PLUCK, .col = { C_PEACH, C_YELLOW }, .mac = { "TONE", "PICK", "DECAY" },
    .wa = W_TRI, .wb = W_SAW, .mix = 0.3f, .noise = 0.04f,
    .ftype = F_LP, .cut = 72, .res = 0.1f, .ktrk = 0.6f,
    .a = 0.001f, .d = 1.4f, .s = 0.0f, .r = 0.4f, .a2 = 0.001f, .d2 = 0.3f, .s2 = 0.0f, .r2 = 0.3f, .e2cut = 36,
    .gain = 0.988f, .cho = 0.3f, .dly = 0.2f, .rev = 0.35f,
    .rt = { { S_STRIKE, D_CUT, 0, 25 }, { S_PRESS, D_VIB, 1, 20 }, { S_SLIDE, D_CUT, 0, 30 }, { S_LIFT, D_REL, 0, -40 },
            { S_M1, D_CUT, 0, 40 }, { S_M2, D_E2, 0, 80 }, { S_M3, D_DEC, 0, 60 } } },
  { .name = "JAWARI", .cat = CAT_PLUCK, .col = { C_ORANGE, C_GOLD }, .mac = { "BUZZ", "BRIGHT", "DECAY" },
    .wa = W_SAW, .wb = W_PULSE, .pos = 0.85f, .mix = 0.4f, .drive = 0.4f,
    .ftype = F_BP, .cut = 92, .res = 0.65f, .ktrk = 0.8f,
    .a = 0.001f, .d = 2.0f, .s = 0.1f, .r = 0.5f, .a2 = 0.001f, .d2 = 0.6f, .s2 = 0.0f, .r2 = 0.4f, .e2cut = 20,
    .gain = 3.025f, .cho = 0.1f, .dly = 0.2f, .rev = 0.4f,
    .rt = { { S_STRIKE, D_CUT, 0, 20 }, { S_PRESS, D_RES, 0, 20 }, { S_SLIDE, D_CUT, 0, 30 }, { S_LIFT, D_REL, 0, -40 },
            { S_M1, D_DRIVE, 0, 50 }, { S_M2, D_CUT, 0, 40 }, { S_M3, D_DEC, 0, 60 } } },
  { .name = "CHIP PLUCK", .cat = CAT_PLUCK, .col = { C_GREEN, C_CYAN }, .mac = { "DUTY", "BLIP", "DECAY" },
    .wa = W_PULSE, .wb = W_NONE,
    .ftype = F_OFF,
    .a = 0.001f, .d = 0.3f, .s = 0.2f, .r = 0.1f, .a2 = 0.001f, .d2 = 0.03f, .s2 = 0.0f, .r2 = 0.03f, .e2pitch = 12,
    .gain = 0.722f, .cho = 0.0f, .dly = 0.3f, .rev = 0.15f,
    .rt = { { S_SLIDE, D_POS, 0, 40 }, { S_PRESS, D_VIB, 1, 40 }, { S_LIFT, D_REL, 0, -30 },
            { S_M1, D_POS, 0, 45 }, { S_M2, D_E2, 0, 100 }, { S_M3, D_DEC, 0, 60 } } },
  /* ---------------------------------------------------------------------------------------------------- BASS ---- */
  { .name = "SUB PRESS", .cat = CAT_BASS, .mono = 1, .oct = -12, .col = { C_SKY, C_LAV }, .mac = { "GROWL", "OCTAVE", "GLIDE" },
    .wa = W_SINE, .wb = W_TRI, .semi = 12, .mix = 0.25f, .drive = 0.1f,
    .ftype = F_LP, .cut = 84, .ktrk = 0.3f,
    .a = 0.003f, .d = 0.3f, .s = 0.85f, .r = 0.12f, .glide = 0.04f,
    .gain = 1.058f, .rev = 0.05f,
    .rt = { { S_PRESS, D_DRIVE, 0, 60 }, { S_PRESS, D_MIX, 0, 30 }, { S_SLIDE, D_CUT, 0, 30 }, { S_STRIKE, D_LEVEL, 0, 40 },
            { S_LIFT, D_REL, 0, -40 }, { S_M1, D_DRIVE, 0, 50 }, { S_M2, D_MIX, 0, 50 }, { S_M3, D_GLIDE, 0, 100 } } },
  { .name = "REESE", .cat = CAT_BASS, .mono = 1, .oct = -12, .col = { C_VIOLET, C_CYAN }, .mac = { "CUTOFF", "DIRT", "DETUNE" },
    .wa = W_SAW, .wb = W_SAW, .det = 18, .mix = 0.5f, .drive = 0.25f,
    .ftype = F_LP24, .cut = 74, .res = 0.2f, .ktrk = 0.3f,
    .a = 0.003f, .d = 0.4f, .s = 0.9f, .r = 0.15f, .glide = 0.05f,
    .lshape = L_SINE, .lrate = 0.2f, .lcut = 4,
    .gain = 0.930f, .cho = 0.1f, .rev = 0.05f,
    .rt = { { S_PRESS, D_CUT, 0, 40 }, { S_SLIDE, D_DET, 0, 40 }, { S_STRIKE, D_CUT, 0, 15 }, { S_LIFT, D_REL, 0, -40 },
            { S_M1, D_CUT, 0, 40 }, { S_M2, D_DRIVE, 0, 50 }, { S_M3, D_DET, 0, 40 } } },
  { .name = "WOBBLE", .cat = CAT_BASS, .mono = 1, .oct = -12, .col = { C_GREEN, C_VIOLET }, .mac = { "RATE", "DEPTH", "GRIT" },
    .wa = W_SAW, .wb = W_PULSE, .semi = -12, .mix = 0.4f, .drive = 0.3f,
    .ftype = F_LP, .cut = 70, .res = 0.5f, .ktrk = 0.3f,
    .a = 0.003f, .d = 0.3f, .s = 0.9f, .r = 0.12f, .glide = 0.04f,
    .lshape = L_SINE, .lrate = 2.0f, .lcut = 30,
    .gain = 0.770f, .rev = 0.05f,
    .rt = { { S_PRESS, D_LRATE, 0, 60 }, { S_SLIDE, D_LDEPTH, 0, 80 }, { S_LIFT, D_REL, 0, -40 },
            { S_M1, D_LRATE, 0, 60 }, { S_M2, D_LDEPTH, 0, 80 }, { S_M3, D_DRIVE, 0, 50 } } },
  { .name = "FM BASS", .cat = CAT_BASS, .oct = -12, .col = { C_RED, C_AMBER }, .mac = { "GROWL", "PUNCH", "DECAY" },
    .wa = W_SINE, .wb = W_SINE, .fm = 1.2f,
    .ftype = F_LP, .cut = 100, .ktrk = 0.4f,
    .a = 0.002f, .d = 0.5f, .s = 0.5f, .r = 0.1f, .a2 = 0.001f, .d2 = 0.2f, .s2 = 0.0f, .r2 = 0.1f, .e2fm = 2.0f,
    .gain = 0.706f, .rev = 0.05f,
    .rt = { { S_STRIKE, D_FM, 1, 40 }, { S_PRESS, D_FM, 0, 40 }, { S_SLIDE, D_CUT, 0, 30 }, { S_LIFT, D_REL, 0, -40 },
            { S_M1, D_FM, 0, 40 }, { S_M2, D_E2, 0, 80 }, { S_M3, D_DEC, 0, 60 } } },
  { .name = "PICK BASS", .cat = CAT_BASS, .oct = -12, .col = { C_YELLOW, C_GREEN }, .mac = { "TONE", "PICK", "MUTE" },
    .wa = W_PULSE, .wb = W_SAW, .pos = 0.33f, .mix = 0.4f, .noise = 0.02f,
    .ftype = F_LP, .cut = 76, .res = 0.15f, .ktrk = 0.5f,
    .a = 0.001f, .d = 0.8f, .s = 0.4f, .r = 0.1f, .a2 = 0.001f, .d2 = 0.25f, .s2 = 0.0f, .r2 = 0.1f, .e2cut = 30,
    .gain = 1.276f, .rev = 0.05f,
    .rt = { { S_STRIKE, D_CUT, 0, 25 }, { S_PRESS, D_CUT, 0, 30 }, { S_SLIDE, D_POS, 0, 30 }, { S_LIFT, D_REL, 0, -40 },
            { S_M1, D_CUT, 0, 40 }, { S_M2, D_E2, 0, 80 }, { S_M3, D_DEC, 0, -60 } } },
  /* ---------------------------------------------------------------------------------------------------- LEAD ---- */
  { .name = "SAW LEAD", .cat = CAT_LEAD, .mono = 1, .col = { C_MAGENTA, C_YELLOW }, .mac = { "BRIGHT", "GLIDE", "VIBRATO" },
    .wa = W_SAW, .wb = W_SAW, .det = 9, .mix = 0.5f,
    .ftype = F_LP, .cut = 92, .res = 0.25f, .ktrk = 0.5f,
    .a = 0.004f, .d = 0.5f, .s = 0.85f, .r = 0.25f, .a2 = 0.002f, .d2 = 0.4f, .s2 = 0.3f, .r2 = 0.3f, .e2cut = 18,
    .lshape = L_SINE, .lrate = 5.5f, .ldelay = 0.5f, .lvib = 0.15f, .glide = 0.06f,
    .gain = 0.780f, .cho = 0.3f, .dly = 0.35f, .rev = 0.3f,
    .rt = { { S_PRESS, D_VIB, 1, 25 }, { S_PRESS, D_CUT, 0, 30 }, { S_SLIDE, D_CUT, 0, 30 }, { S_STRIKE, D_CUT, 0, 15 },
            { S_LIFT, D_REL, 0, -40 }, { S_M1, D_CUT, 0, 40 }, { S_M2, D_GLIDE, 0, 100 }, { S_M3, D_LDEPTH, 0, 100 } } },
  { .name = "CHIP LEAD", .cat = CAT_LEAD, .mono = 1, .col = { C_CYAN, C_GREEN }, .mac = { "DUTY", "GLIDE", "VIBRATO" },
    .wa = W_PULSE, .wb = W_NONE,
    .ftype = F_OFF,
    .a = 0.001f, .d = 0.2f, .s = 0.8f, .r = 0.08f,
    .lshape = L_TRI, .lrate = 6.0f, .ldelay = 0.35f, .lvib = 0.25f, .glide = 0.05f,
    .gain = 0.393f, .dly = 0.35f, .rev = 0.15f,
    .rt = { { S_SLIDE, D_POS, 0, 40 }, { S_PRESS, D_VIB, 1, 30 }, { S_LIFT, D_REL, 0, -30 },
            { S_M1, D_POS, 0, 45 }, { S_M2, D_GLIDE, 0, 100 }, { S_M3, D_LDEPTH, 0, 100 } } },
  { .name = "WHISTLE", .cat = CAT_LEAD, .col = { C_MINT, C_LAV }, .mac = { "BREATH", "VIBRATO", "TONE" },
    .wa = W_SINE, .wb = W_TRI, .semi = 12, .mix = 0.08f, .noise = 0.06f,
    .ftype = F_BP, .cut = 100, .res = 0.3f, .ktrk = 1.0f,
    .a = 0.04f, .d = 0.3f, .s = 1.0f, .r = 0.2f,
    .gain = 5.994f, .cho = 0.2f, .dly = 0.3f, .rev = 0.5f,
    .rt = { { S_PRESS, D_LEVEL, 0, 60 }, { S_PRESS, D_NOISE, 0, 10 }, { S_PRESS, D_VIB, 1, 20 }, { S_SLIDE, D_MIX, 0, 30 },
            { S_LIFT, D_REL, 0, -40 }, { S_M1, D_NOISE, 0, 15 }, { S_M2, D_VIB, 0, 15 }, { S_M3, D_CUT, 0, 30 } } },
  { .name = "SYNC LEAD", .cat = CAT_LEAD, .col = { C_ORANGE, C_MAGENTA }, .mac = { "SWEEP", "DETUNE", "BITE" },
    .wa = W_SYNC, .wb = W_SYNC, .pos = 0.15f, .det = 7, .mix = 0.35f,
    .ftype = F_LP, .cut = 118, .ktrk = 0.3f,
    .a = 0.003f, .d = 0.5f, .s = 0.85f, .r = 0.2f, .a2 = 0.002f, .d2 = 0.3f, .s2 = 0.0f, .r2 = 0.2f, .e2pos = 0.3f,
    .gain = 1.661f, .cho = 0.2f, .dly = 0.3f, .rev = 0.25f,
    .rt = { { S_SLIDE, D_POS, 0, 60 }, { S_PRESS, D_POS, 0, 30 }, { S_PRESS, D_VIB, 1, 15 }, { S_LIFT, D_REL, 0, -40 },
            { S_M1, D_POS, 0, 50 }, { S_M2, D_DET, 0, 40 }, { S_M3, D_DRIVE, 0, 50 } } },
  { .name = "BRASS SWELL", .cat = CAT_LEAD, .col = { C_GOLD, C_ORANGE }, .mac = { "BLARE", "SOFT", "VIBRATO" },
    .wa = W_SAW, .wb = W_SAW, .det = -6, .mix = 0.5f,
    .ftype = F_LP, .cut = 68, .res = 0.1f, .ktrk = 0.5f,
    .a = 0.03f, .d = 0.5f, .s = 0.8f, .r = 0.2f, .a2 = 0.08f, .d2 = 0.6f, .s2 = 0.4f, .r2 = 0.3f, .e2cut = 36,
    .lshape = L_SINE, .lrate = 5.0f, .ldelay = 0.4f, .lvib = 0.12f, .lcut = 4, .lamp = 0.12f,
    .gain = 1.026f, .cho = 0.3f, .dly = 0.15f, .rev = 0.35f,
    .rt = { { S_PRESS, D_CUT, 0, 40 }, { S_PRESS, D_LEVEL, 0, 30 }, { S_SLIDE, D_CUT, 0, 20 }, { S_LIFT, D_REL, 0, -40 },
            { S_M1, D_E2, 0, 80 }, { S_M2, D_ATK, 0, 60 }, { S_M3, D_LDEPTH, 0, 100 } } },
  { .name = "VOX", .cat = CAT_LEAD, .col = { C_PINK, C_MINT }, .mac = { "VOWEL", "BREATH", "MOTION" },
    .wa = W_VOWELS, .wb = W_VOWELS, .pos = 0.25f, .det = 9, .mix = 0.5f,
    .ftype = F_LP, .cut = 116, .ktrk = 0.2f,
    .a = 0.08f, .d = 0.5f, .s = 0.9f, .r = 0.4f,
    .lshape = L_SINE, .lrate = 0.25f, .lpos = 0.1f,
    .gain = 1.376f, .cho = 0.5f, .dly = 0.2f, .rev = 0.45f,
    .rt = { { S_SLIDE, D_POS, 0, 70 }, { S_PRESS, D_VIB, 1, 20 }, { S_PRESS, D_LEVEL, 0, 30 }, { S_LIFT, D_REL, 0, -40 },
            { S_M1, D_POS, 0, 60 }, { S_M2, D_NOISE, 0, 25 }, { S_M3, D_LDEPTH, 0, 100 } } },
  /* ----------------------------------------------------------------------------------------------------- PAD ---- */
  { .name = "WARM PAD", .cat = CAT_PAD, .col = { C_AMBER, C_LAV }, .mac = { "BRIGHT", "MOTION", "ATTACK" },
    .wa = W_SAW, .wb = W_SAW, .det = 11, .mix = 0.5f, .spread = 14,
    .ftype = F_LP24, .cut = 76, .res = 0.15f, .ktrk = 0.4f,
    .a = 0.6f, .d = 1.0f, .s = 0.85f, .r = 1.5f,
    .lshape = L_TRI, .lrate = 0.18f, .lcut = 6,
    .gain = 0.557f, .cho = 0.7f, .dly = 0.15f, .rev = 0.6f,
    .rt = { { S_PRESS, D_CUT, 0, 40 }, { S_PRESS, D_LEVEL, 0, 20 }, { S_SLIDE, D_CUT, 0, 30 }, { S_STRIKE, D_ATK, 0, -50 },
            { S_LIFT, D_REL, 0, -40 }, { S_M1, D_CUT, 0, 40 }, { S_M2, D_LDEPTH, 0, 100 }, { S_M3, D_ATK, 0, 80 } } },
  { .name = "GLASS PAD", .cat = CAT_PAD, .col = { C_CYAN, C_PINK }, .mac = { "SHIMMER", "MOTION", "ATTACK" },
    .wa = W_GLASS, .wb = W_GLASS, .pos = 0.2f, .det = 6, .mix = 0.4f,
    .ftype = F_LP, .cut = 120, .ktrk = 0.2f,
    .a = 0.4f, .d = 2.0f, .s = 0.7f, .r = 2.0f,
    .lshape = L_SINE, .lrate = 0.12f, .lpos = 0.15f,
    .gain = 1.380f, .cho = 0.6f, .dly = 0.3f, .rev = 0.7f,
    .rt = { { S_SLIDE, D_POS, 0, 50 }, { S_PRESS, D_POS, 0, 25 }, { S_PRESS, D_VIB, 1, 10 }, { S_LIFT, D_REL, 0, -40 },
            { S_M1, D_POS, 0, 50 }, { S_M2, D_LDEPTH, 0, 100 }, { S_M3, D_ATK, 0, 80 } } },
  { .name = "STRINGS", .cat = CAT_PAD, .col = { C_YELLOW, C_MAGENTA }, .mac = { "BOW", "BRIGHT", "VIBRATO" },
    .wa = W_SAW, .wb = W_SAW, .det = -8, .mix = 0.5f, .spread = 10,
    .ftype = F_LP, .cut = 84, .res = 0.05f, .ktrk = 0.5f,
    .a = 0.25f, .d = 0.5f, .s = 0.9f, .r = 0.8f,
    .lshape = L_SINE, .lrate = 5.2f, .ldelay = 0.6f, .lvib = 0.08f,
    .gain = 0.874f, .cho = 0.6f, .dly = 0.1f, .rev = 0.55f,
    .rt = { { S_PRESS, D_CUT, 0, 30 }, { S_PRESS, D_VIB, 1, 15 }, { S_PRESS, D_LEVEL, 0, 40 }, { S_SLIDE, D_CUT, 0, 20 },
            { S_LIFT, D_REL, 0, -40 }, { S_M1, D_ATK, 0, 60 }, { S_M2, D_CUT, 0, 40 }, { S_M3, D_LDEPTH, 0, 100 } } },
  { .name = "CHOIR", .cat = CAT_PAD, .col = { C_LAV, C_MINT }, .mac = { "VOWEL", "AIR", "MOTION" },
    .wa = W_VOWELS, .wb = W_VOWELS, .pos = 0.55f, .det = 12, .mix = 0.5f, .spread = 12,
    .ftype = F_LP, .cut = 110, .ktrk = 0.2f,
    .a = 0.5f, .d = 1.0f, .s = 0.9f, .r = 1.5f,
    .lshape = L_SINE, .lrate = 0.2f, .lpos = 0.08f,
    .gain = 1.414f, .cho = 0.6f, .dly = 0.15f, .rev = 0.65f,
    .rt = { { S_SLIDE, D_POS, 0, 50 }, { S_PRESS, D_LEVEL, 0, 30 }, { S_PRESS, D_VIB, 1, 10 }, { S_LIFT, D_REL, 0, -40 },
            { S_M1, D_POS, 0, 50 }, { S_M2, D_NOISE, 0, 25 }, { S_M3, D_LDEPTH, 0, 100 } } },
  { .name = "NIGHT DRONE", .cat = CAT_PAD, .col = { C_SKY, C_VIOLET }, .mac = { "COLOUR", "FIFTH", "MOTION" },
    .wa = W_SAW, .wb = W_PULSE, .semi = 7, .mix = 0.35f, .sub = 0.3f, .noise = 0.03f,
    .ftype = F_BP, .cut = 80, .res = 0.55f, .ktrk = 0.5f,
    .a = 1.2f, .d = 1.0f, .s = 1.0f, .r = 3.0f,
    .lshape = L_SINE, .lrate = 0.07f, .lcut = 12,
    .gain = 0.891f, .cho = 0.4f, .dly = 0.3f, .rev = 0.7f,
    .rt = { { S_SLIDE, D_CUT, 0, 40 }, { S_PRESS, D_RES, 0, 30 }, { S_PRESS, D_LEVEL, 0, 30 }, { S_LIFT, D_REL, 0, -40 },
            { S_M1, D_CUT, 0, 40 }, { S_M2, D_MIX, 0, 50 }, { S_M3, D_LDEPTH, 0, 100 } } },
  /* ------------------------------------------------------------------------------------------------------ FX ---- */
  { .name = "LASER", .cat = CAT_FX, .col = { C_GREEN, C_MAGENTA }, .mac = { "DIVE", "LENGTH", "RES" },
    .wa = W_SAW, .wb = W_PULSE, .semi = 12, .mix = 0.3f,
    .ftype = F_LP, .cut = 110, .res = 0.4f, .ktrk = 0.5f,
    .a = 0.001f, .d = 0.4f, .s = 0.0f, .r = 0.2f, .a2 = 0.001f, .d2 = 0.25f, .s2 = 0.0f, .r2 = 0.2f, .e2pitch = 24,
    .gain = 1.476f, .dly = 0.4f, .rev = 0.3f,
    .rt = { { S_STRIKE, D_E2, 0, 60 }, { S_SLIDE, D_RES, 0, 40 }, { S_PRESS, D_PITCH, 0, 25 }, { S_LIFT, D_REL, 0, -30 },
            { S_M1, D_E2, 0, 80 }, { S_M2, D_DEC, 0, 60 }, { S_M3, D_RES, 0, 40 } } },
  { .name = "WIND", .cat = CAT_FX, .col = { C_MINT, C_SKY }, .mac = { "HOWL", "GUST", "AIR" },
    .wa = W_NONE, .wb = W_NONE, .noise = 1.0f,
    .ftype = F_BP, .cut = 90, .res = 0.6f, .ktrk = 1.0f,
    .a = 0.3f, .d = 0.5f, .s = 1.0f, .r = 1.0f,
    .lshape = L_SINE, .lrate = 0.3f, .lcut = 6,
    .gain = 1.019f, .cho = 0.3f, .dly = 0.2f, .rev = 0.6f,
    .rt = { { S_PRESS, D_LEVEL, 0, 60 }, { S_PRESS, D_CUT, 0, 20 }, { S_SLIDE, D_RES, 0, 40 }, { S_LIFT, D_REL, 0, -30 },
            { S_M1, D_RES, 0, 40 }, { S_M2, D_LDEPTH, 0, 100 }, { S_M3, D_SPACE, 0, 60 } } },
  /* --------------------------------------------------------------------------------------------------- DRUMS ---- */
  { .name = "GLOW 808", .cat = CAT_DRUMS, .kit = 1, .col = { C_ORANGE, C_LAV }, .mac = { "TUNE", "DECAY", "GRIT" },
    .gain = 1.232f, .dly = 0.05f, .rev = 0.12f },
  { .name = "CRISP KIT", .cat = CAT_DRUMS, .kit = 2, .col = { C_CYAN, C_YELLOW }, .mac = { "TUNE", "DECAY", "GRIT" },
    .gain = 1.473f, .rev = 0.18f },
  { .name = "DUST KIT", .cat = CAT_DRUMS, .kit = 3, .col = { C_PEACH, C_GREEN }, .mac = { "TUNE", "DECAY", "GRIT" },
    .gain = 1.540f, .dly = 0.15f, .rev = 0.15f },
};

#ifdef AG_PRESS
/* What leaning in does to a sound, with ag_prm.press on (the native apps; ag_engine.c lean_make): these routes besides
   its own. */
typedef struct { uint8_t sound; const char *name; ag_route rt[AG_LEANS]; } ag_lean;
static const ag_lean LEAN[] = {
  { 0, "AFTERGLOW", { { S_LEAN, D_SUS, 1, 40 }, { S_LEAN, D_LEVEL, 0, 25 }, { S_LEAN, D_FM, 0, 18 }, { S_LEAN, D_SPACE, 1, 40 } } },
  { 1, "GLASS EP", { { S_LEAN, D_SUS, 1, 52 }, { S_LEAN, D_FM, 0, 26 }, { S_LEAN, D_DRIVE, 1, 20 } } },
  { 3, "MUSIC BOX", { { S_LEAN, D_SUS, 1, 64 }, { S_LEAN, D_FM, 0, 12 }, { S_LEAN, D_TREM, 1, -30 } } },
  { 4, "CLAV", { { S_LEAN, D_SUS, 1, 55 }, { S_LEAN, D_LEVEL, 1, 28 }, { S_LEAN, D_FINE, 1, 8 } } },
  { 5, "CLUB PLUCK", { { S_LEAN, D_SUS, 1, 48 }, { S_LEAN, D_CUT, 0, 10 } } },
  { 6, "KALIMBA", { { S_LEAN, D_SUS, 1, 54 }, { S_LEAN, D_FM, 0, 10 } } },
  { 7, "SOFT PLUCK", { { S_LEAN, D_SUS, 1, 52 }, { S_LEAN, D_CUT, 0, 28 } } },
  { 8, "JAWARI", { { S_LEAN, D_SUS, 1, 42 }, { S_LEAN, D_DRIVE, 1, 30 }, { S_LEAN, D_CUT, 0, 12 }, { S_LEAN, D_LEVEL, 0, 25 } } },
  { 9, "CHIP PLUCK", { { S_LEAN, D_SUS, 1, 44 }, { S_LEAN, D_POS, 0, 40 } } },
  { 10, "SUB PRESS", { { S_LEAN, D_LEVEL, 1, 80 } } },
  { 16, "CHIP LEAD", { { S_LEAN, D_LEVEL, 1, 60 }, { S_LEAN, D_POS, 0, 45 } } },
  { 26, "LASER", { { S_LEAN, D_SUS, 1, 52 }, { S_LEAN, D_RES, 0, 25 } } },
};
#endif
