/* AFTERGLOW for the FM-1 – a sample bank: the format the PC tool writes and the engine plays.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * A bank is a person's own sounds (their NOISE packs, say), turned into a few small instruments by tools/bank on their
 * computer and written into the FM-1's flash over USB. Nothing of it is in this repository or in a build.
 *
 * The bank is one run of bytes (its "logical" space) that the app lays over the flash windows it may write: the data
 * area first, then sectors of the two extra windows, of which only the first 0xF00 bytes are used (the update loader's
 * record lives in a sector's last bytes there). The engine sees it as a list of spans {pointer, length}.
 *
 * Little-endian. Everything from the header on is in 8-byte units, so no slice ever straddles two spans:
 *   header      64 bytes (written last: a cut write leaves no bank)
 *   sounds      n_sounds x 184 bytes
 *   zones       n_zones x 24 bytes
 *   samples     n_samples x 48 bytes
 *   (to 8)
 *   slices      each sample's, one after another: 8 bytes = 20 samples (QOA's slice: a 4-bit scale and twenty 3-bit
 *               residuals, read as a big-endian 64-bit word), mono, at the sample's own rate
 * A sample's LMS state (QOA's four history values and four weights) is kept for its start and for its loop's start, so
 * a loop returns exactly to what the encoder had there. */
#ifndef AG_BANK_H
#define AG_BANK_H
#include <stdint.h>

#define AGB_MAGIC   0x31424741u        /* "AGB1" */
#define AGB_VERSION 1u
#define AGB_HEAD    64u
#define AGB_SOUND   184u
#define AGB_ZONE    24u
#define AGB_SAMPLE  48u
#ifndef AGB_SOUNDS                    /* (the iPad's build has more: its sounds come from the page, not the flash) */
#define AGB_SOUNDS  16                 /* at most, in a bank */
#endif
#ifndef AGB_ZONES
#define AGB_ZONES   512
#endif
#ifndef AGB_SAMPLES
#define AGB_SAMPLES 512
#endif
#define AGB_NO_LOOP 0xFFFFFFFFu
#define AGB_CHUNK   512u               /* bytes of a bank in one SysEx frame from the computer (at most) */

typedef struct {                       /* 64 bytes */
  uint32_t magic, version;
  uint32_t total;                      /* the bank's bytes, header too */
  uint32_t crc;                        /* CRC-32 (zlib's) of bytes [AGB_HEAD, total) */
  uint16_t n_sounds, n_zones, n_samples, flags;
  uint32_t tables;                     /* bytes of the tables after the header (sounds, zones, samples, to 8) */
  char name[32];                       /* the bank's name, 0-ended */
  uint32_t hcrc;                       /* CRC-32 of the header's first 60 bytes */
} agb_head;

typedef struct { uint8_t src, dst, sq; int8_t amt; } agb_route;   /* as ag_route (ag_sounds.h) */
typedef struct {                       /* 184 bytes: a sound, as ag_sound has it */
  char name[16];
  uint8_t cat, kit, mono; int8_t oct;
  uint8_t ftype, lshape; uint16_t zone0;   /* its zones: zone0 .. zone0 + nzones - 1 */
  uint16_t nzones; uint16_t pad0;
  uint32_t col[2];                     /* its two colours, 0xRRGGBB */
  char mac[3][12];                     /* the macros' names (K1..K3) */
  float cut, res, ktrk, drive;
  float a, d, s, r;
  float a2, d2, s2, r2, e2cut;
  float lrate, lvib, lcut;
  float gain, cho, dly, rev;
  agb_route rt[8];
} agb_sound;

typedef struct {                       /* 24 bytes */
  uint8_t lokey, hikey, root, lovel, hivel, flags;
  int8_t tune;                         /* cents */
  int8_t gain;                         /* quarter dB */
  uint16_t sample; uint8_t col[3];     /* a kit's pad: its colour (RGB) */
  uint8_t pad1[3];
  char name[8];                        /* a kit's pad: its name (not 0-ended when all 8 are used) */
} agb_zone;

typedef struct {                       /* 48 bytes */
  uint32_t data;                       /* the first slice, a logical offset */
  uint32_t slices;
  uint32_t rate;                       /* Hz */
  uint32_t loop;                       /* the slice the end returns to, or AGB_NO_LOOP */
  int16_t h0[4], w0[4];                /* the LMS state at the start */
  int16_t hl[4], wl[4];                /* and at the loop's slice */
} agb_sample;

#ifdef AG_PCM
/* the iPad's samples (ipad/, built with AG_PCM): no flash and no QOA there, but 16-bit PCM the page decoded from a
   person's own files and put in the engine's memory, mono or stereo (left, right, left, ...), at its own rate. A sound's
   zones name them as a bank's zones name its samples. 24 bytes (wasm32), the page writes them (ipad/core/worklet.js). */
typedef struct {
  const int16_t *p;                    /* frames x ch values */
  uint32_t frames, rate;
  uint32_t ls, le;                     /* the loop: frames [ls, le); le = 0: none (a one-shot, played to its end) */
  uint32_t ch;                         /* 1 or 2 */
} ag_pcm;
/* a slot's sound that is a synth voice instead of samples (ag_pcm_slot_synth: a pack's synthesis preset, read on the
   person's own device): the oscillators' side of ag_sound, which a bank's sound has no place for, and the preset's own
   effects. 152 bytes. */
#define AGB_SYNTH 152u
typedef struct {                       /* a preset's own effects, on its track (72 bytes) */
  uint8_t on, pad4[3];                 /* 1 chorus, 2 delay, 4 reverb; 8: the delay's times are beats */
  float dry, fx, rv;                   /* how much of the voice goes to the output, into the chorus and delay, into the reverb */
  float ch_amt, ch_depth, ch_speed, ch_width;   /* the chorus, each 0 .. 1 as the preset says it */
  float dl_t[2], dl_fb[2], dl_lv[2];   /* the delay, left and right: its time (seconds, or beats), feedback, level */
  float rv_size, rv_damp, rv_pre, rv_wet;       /* the reverb: size and damping 0 .. 1, pre-delay in seconds, its level */
} agb_pfx;
typedef struct {
  uint8_t wa, wb;                      /* the waves (ag_sounds.h W_NONE .. W_PULSE, W_WT + n) */
  uint8_t fall, rel;                   /* the level's fall and release that are over on time (ag_sound.fall, rel) */
  float pos, semi, det, mix, fm, spread, sub, noise;
  float e2pitch, e2fm, e2pos;          /* what envelope 2 moves besides the cutoff */
  float ldelay, lamp, lpos;            /* the LFO: its wait, and what it moves besides pitch and cutoff */
  float glide, pan;
  float lzero, e2zero;                 /* how much of the LFO's and envelope 2's reach waits for the matrix (0..1) */
  uint8_t fall2, rel2, pad3[2];        /* envelope 2's fall and release that are over on time (ag_sound.fall2, rel2) */
  agb_pfx fx;                          /* its own effects (fx.on 0: the engine's shared ones, as its sends say) */
} agb_synth;
#endif

/* the logical space as the engine reads it */
typedef struct { const uint8_t *p; uint32_t n; } agb_span;
#define AGB_SPANS 40

uint32_t agb_crc32(uint32_t crc, const uint8_t *p, uint32_t n);   /* zlib's: crc32(0, ..) to start */
uint32_t agb_capacity(const agb_span *sp, int nsp);                /* the bytes a bank may have there */
uint32_t agb_crc_range(const agb_span *sp, int nsp, uint32_t off, uint32_t n);   /* the CRC of logical bytes */
int agb_read(const agb_span *sp, int nsp, uint32_t off, void *dst, uint32_t n);   /* logical bytes: 0, -1 past the end */
int agb_check(const agb_span *sp, int nsp, agb_head *h, int full); /* 0: a bank (full: its CRC too); else why not */

#endif
