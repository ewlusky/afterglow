/* GlowCore – a person's own sounds, read from the zips they come in.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * What the pages do in JavaScript (ipad/core/zip.js, packs.js, flac.js and library.js), in plain C for the native
 * apps, and tested against the pages' own answers (test/packtest.c, test/packgold.mjs): a zip of sounds is a NOISE
 * pack (its manifest, Equator presets that name a sample set's .sfz, Multisynth drum kits with their .resources folder,
 * NOISE's colours), a folder of rendered drum kits (renders.json, one WAV a pad), or any .sfz. Scanning says which
 * sounds a zip holds and which of its files each one plays; preparing one decodes those files (FLAC, WAV and AIFF
 * here; a host may bring a decoder for others) and makes the sound the engine takes (glowcore.h glow_put), the same
 * to the last bit as a page makes it.
 *
 * One kind of sound the pages leave out and this reader plays: a NOISE pack's Equator preset that has no samples at
 * all, only oscillators. glow_preset.h reads it as a synth voice of the engine's own (a translation: the engine's
 * oscillators, filter, two envelopes, one LFO and eight routes are not the original's, and what does not fit is left
 * out), and the sound says so with its voice.
 *
 * Nothing here touches a thread or a file: a zip is memory the host keeps (a file it has mapped), or a function of the
 * host's that reads a file, until glow_zip_close and everything made from it are done with. An engine is touched once: a synth voice has no sample to say how loud
 * it is, so glow_pack_prepare plays it for a moment on an engine nobody hears (glow_open: one must be free, or a
 * usual level is taken). Any thread may call these; two threads may read one zip at once. No sound of anybody's is
 * in this repository: the tests make their own. */
#ifndef GLOW_PACKS_H
#define GLOW_PACKS_H
#include <stdint.h>
#include <stddef.h>
#include "glowcore.h"

#ifdef __cplusplus
extern "C" {
#endif
#if defined(__clang__)
#pragma clang assume_nonnull begin
#endif

/* ---- a zip ---------------------------------------------------------------------------------------------------- */
typedef struct glow_zip glow_zip;
/* data stays the host's and must outlive the zip. 0: not a zip, or a damaged one (*why says which, in a few words) */
glow_zip *GLOW_NULLABLE glow_zip_open(const uint8_t *data, size_t size, const char *GLOW_NULLABLE *GLOW_NULLABLE why);
/* The same of a zip that is not in memory: read gives n of its bytes from `at` on (1, or 0 when it cannot), is asked by
   whatever thread reads the zip, by two at once if they do, and never for what lies past size. Only the directory is
   kept in memory; every entry's bytes are then memory of their own (glow_zip_bytes: *own). It is how a zip of gigabytes
   is read where a program may map only so much (a phone), and a disk that fails gives an answer and not a crash. */
typedef int (*glow_read)(void *GLOW_NULLABLE ctx, uint64_t at, void *into, size_t n);
glow_zip *GLOW_NULLABLE glow_zip_open_read(glow_read read, void *GLOW_NULLABLE ctx, uint64_t size,
                                           const char *GLOW_NULLABLE *GLOW_NULLABLE why);
void glow_zip_close(glow_zip *GLOW_NULLABLE z);
int glow_zip_count(const glow_zip *z);                /* its entries (folders left out), in the directory's order */
const char *glow_zip_name(const glow_zip *z, int i);  /* (with / between folders, whoever made the zip) */
uint64_t glow_zip_size(const glow_zip *z, int i);     /* an entry's bytes, unpacked */
int glow_zip_find(const glow_zip *z, const char *name);   /* an entry by its name, letter case aside: or -1 */
/* An entry's bytes. One that was stored is handed out where it lies in a zip in memory (*own = 0); one that was
   deflated, or is read by the host's function, comes in memory of its own (*own: free() it). 0: *why says what is wrong with it */
const uint8_t *GLOW_NULLABLE glow_zip_bytes(const glow_zip *z, int i, size_t *n, void *GLOW_NULLABLE *GLOW_NONNULL own,
                                            const char *GLOW_NULLABLE *GLOW_NULLABLE why);
size_t glow_zip_head(const glow_zip *z, int i, uint8_t *out, size_t cap);   /* its first bytes (at most cap) */

/* ---- a sound file ---------------------------------------------------------------------------------------------- */
typedef struct glow_ainfo { uint32_t rate, ch, bits; uint64_t frames; } glow_ainfo;
/* what a file holds, from its first bytes (a FLAC's STREAMINFO, a WAV's fmt and data chunks, an AIFF's COMM): 1, or 0
   when it is something else or does not say */
int glow_audio_info(const uint8_t *b, size_t n, glow_ainfo *out);
/* a file decoded: frames x ch values, left then right, -1..1 as a page's decoder gives them (ch: 1 or 2, a file's
   further channels left out) */
typedef struct glow_audio { uint32_t rate, ch; uint64_t frames; float *GLOW_NULLABLE x; } glow_audio;
/* FLAC (to 24 bits), WAV (8 to 32 bits, float) and AIFF: 1, or 0 and *why. glow_audio_free the result */
int glow_audio_decode(const uint8_t *b, size_t n, glow_audio *out, const char *GLOW_NULLABLE *GLOW_NULLABLE why);
void glow_audio_free(glow_audio *a);
/* the loudest 400 ms of 16-bit PCM (its channels as one), LUFS (ITU-R BS.1770's K weighting) */
double glow_loudness(const int16_t *d, uint32_t frames, uint32_t ch, uint32_t rate);

/* ---- what a zip of sounds holds -------------------------------------------------------------------------------- */
enum { GLOW_CAT_KEYS, GLOW_CAT_PLUCK, GLOW_CAT_BASS, GLOW_CAT_LEAD, GLOW_CAT_PAD, GLOW_CAT_FX, GLOW_CAT_DRUMS };   /* the engine's (ag_sounds.h) */
enum { GLOW_PACK_NOISE, GLOW_PACK_KITS, GLOW_PACK_SFZ };
#define GLOW_NONE (-1)                 /* a zone's pad or colour that is not given */
/* A zone's numbers are held as a page holds them (a file's own, not yet made to fit: glow_pack_prepare does that). */
typedef struct glow_pzone {
  int32_t file;                        /* the zip's entry it plays */
  int32_t has_end, has_loop;           /* end is given; ls and le are */
  double lokey, hikey, root, lovel, hivel;
  double tune, vol;                    /* cents; dB */
  double off, end, ls, le;             /* frames of the file: where it starts, its last frame, its loop [ls, le) */
  double cap;                          /* (glow_pack_plan) a long note that does not loop ends after so many frames: 0 no */
  int32_t pad;                         /* a kit's pad, 0..15 from the bottom left */
  int32_t pcol;                        /* its colour, 0xRRGGBB */
  char name[12];                       /* its name, at most 8 letters */
} glow_pzone;
/* a synth voice: what the engine's sound is, but for its name, colours and level (glow_pack_prepare gives those),
   and the zip's entry it was read from (its preset) */
typedef struct glow_pvoice { uint8_t sound[GLOW_SOUND_BYTES], synth[GLOW_SYNTH_BYTES]; int32_t file; } glow_pvoice;
typedef struct glow_psound {
  const char *id, *pack, *name, *tags, *desc;
  int32_t kit, cat;
  uint32_t col[2];
  int32_t has_release; double release; /* a melodic sound's release in seconds, where its .sfz gives one */
  int32_t nz; const glow_pzone *zones; /* (a synth voice: none) */
  const glow_pvoice *GLOW_NULLABLE voice;   /* a synth voice, not samples (a page leaves such a sound out) */
  int32_t preset;                      /* the preset of an engine of its own (Equator 1 or 2, Strobe2, Cypher2), the zip's entry,
                                          for glow_tropic.h, or GLOW_NONE. With zones it is nothing but samples and a slot plays those too */
  const char *GLOW_NULLABLE page;      /* a sound for such an engine alone (no zones): what a page says of it, which leaves it out */
  const char *given;                   /* its name as the pack has it (name: no two of a pack alike) */
  int32_t at;                          /* its place in the pack's own list, the sounds left out counted too */
} glow_psound;
typedef struct glow_pskip { const char *name, *why; int32_t at; } glow_pskip;   /* a sound that is not played here, and why */
typedef struct glow_ppack {
  const char *id, *name;
  int32_t kind;
  int32_t nsounds; const glow_psound *sounds;     /* in the pack's own order */
  int32_t nskipped; const glow_pskip *skipped;
} glow_ppack;
typedef struct glow_scan glow_scan;
/* The packs of a zip (zip_name: the zip's own name without ".zip", for what has no name of its own). The zip is
   only read; a zone names its file by the entry's place in this zip (or in the same file opened again). 0: no memory,
   or a text of it does not unpack or does not read (*why). A zip with nothing to play gives no packs; a pack may hold
   no sound (all of its manifest left out, each with its why). */
glow_scan *GLOW_NULLABLE glow_scan_zip(const glow_zip *z, const char *zip_name, const char *GLOW_NULLABLE *GLOW_NULLABLE why);
int glow_scan_packs(const glow_scan *s);
const glow_ppack *glow_scan_pack(const glow_scan *s, int i);
void glow_scan_free(glow_scan *GLOW_NULLABLE s);
/* A library's zips share what they hold (tools/openpacks/README.md, "A library"): the name (without ".zip") of the zip
   that has the sample set or the wavetable of this id, as this zip says it, or 0. */
const char *GLOW_NULLABLE glow_scan_need(const glow_scan *s, const char *id);
/* 1 when this zip has the sample set (table: the wavetable) of this id */
int glow_scan_has(const glow_scan *s, const char *id, int table);

/* ---- a sound of it, made ready for the engine ------------------------------------------------------------------ */
/* How a sound goes into a slot: a slot holds 512 zones (past that: its firm layer only), and its samples as 16-bit
   PCM stay under budget bytes (past that: mono, then the firm layer, then long notes that do not loop shortened). */
typedef struct glow_plan {
  int32_t nz; glow_pzone *GLOW_NULLABLE zones;       /* the zones it will have (free() them) */
  int32_t mono, firm; double cap;
  double bytes; int32_t fits;
} glow_plan;
int glow_pack_plan(const glow_zip *z, const glow_psound *s, double budget, glow_plan *out);   /* 1, or 0: no memory */
/* a decoder the host brings for files this one does not read (an MP3, an .m4a): 1 and *out filled (x from malloc) */
typedef int (*glow_decoder)(void *GLOW_NULLABLE ctx, const char *name, const uint8_t *b, size_t n, glow_audio *out);
typedef struct glow_made {
  int32_t nz, ns, mono, firm; double cap;
  uint64_t bytes;
  double lufs, gain;                   /* how loud its measure is, and the gain that brings it to the engine's level */
  uint8_t sound[GLOW_SOUND_BYTES];     /* its record (app/ag_bank.h agb_sound) */
  int32_t measured;                    /* a synth voice: 1 when an engine was free to play it for its level */
} glow_made;
/* The sound for glow_put, or 0 and *why. made (if given) says what was done to fit it. A synth voice needs no
   memory, no budget and no decoder (its plan: no zones, no bytes, fits). */
glow_sound *GLOW_NULLABLE glow_pack_prepare(const glow_zip *z, const glow_psound *s, double budget,
                                            glow_decoder GLOW_NULLABLE decode, void *GLOW_NULLABLE ctx,
                                            glow_made *GLOW_NULLABLE made, const char *GLOW_NULLABLE *GLOW_NULLABLE why);

/* ---- effects, chains, touch curves and modulators of a library ----------------------------------------------------- */
/* What a zip lists in glowmodules.txt (tools/openpacks/modules.py): each goes into an Equator2 sound (glow_tropic.h). */
enum { GLOW_MOD_EFFECT = 0, GLOW_MOD_CHAIN = 1, GLOW_MOD_CURVE = 2, GLOW_MOD_MODULATOR = 3 };
typedef struct glow_module {
  const char *id, *name;               /* its own in the zip, and as it is called */
  const char *group;                   /* "Chorus", "Big Reverb" ...: what an effect is; "Effect chains", "Touch curves", "Modulators" */
  int32_t kind;                        /* GLOW_MOD_* */
  const char *text; uint32_t n;        /* its lines, for tropic_with_module */
} glow_module;
int glow_scan_modules(const glow_scan *s);
const glow_module *GLOW_NULLABLE glow_scan_module(const glow_scan *s, int i);

/* ---- a sample set, whole, for an engine that plays one in its own way --------------------------------------------- */
/* An Equator2 preset is more than its samples: its own engine asks for a set by the id the preset names it by, and
   plays every sample at its own rate and in full, taking turns where the set has several for one key. Nothing is cut,
   made mono, layered or levelled here. */
typedef struct glow_szone {
  int32_t sample;                      /* which of the set's samples it plays */
  int32_t lokey, hikey, lovel, hivel;  /* 0..127, both ends in */
  int32_t seq, seq_of;                 /* its turn (1 ..) and how many take turns: 1 of 1 plays every time */
  int32_t loop;                        /* 1: it goes round [ls, le) while it is held; 0: it plays through once */
  uint32_t start, end, ls, le;         /* frames: from start up to end, which is past the last one */
  double root;                         /* the key at which it plays as recorded (its transpose counted in) */
  double tune, vol, pan;               /* cents; dB; -100 (left) .. 100 (right) */
} glow_szone;
typedef struct glow_ssample {
  int32_t file;                        /* the zip's entry */
  uint32_t rate, ch, frames;           /* (ch: 1 or 2) */
  const int16_t *GLOW_NULLABLE pcm[2]; /* each channel apart, once glow_samples_decode has made it: [1] is [0] of one that is mono */
} glow_ssample;
typedef struct glow_samples {
  int32_t nz, ns;
  const glow_szone *zones;
  glow_ssample *samples;
  uint64_t bytes;                      /* what all of its samples decoded take */
} glow_samples;
/* The set whose id is `uuid` (as a preset writes it: 32 hex digits, dashes or none): its zones, and of its samples what
   their headers say. No sample is decoded yet, so this is quick. 0: *why (no set of that id in this zip, or its .sfz
   names no sample that is there). A zone whose sample is missing or does not say what it holds is left out. */
glow_samples *GLOW_NULLABLE glow_samples_open(const glow_scan *s, const char *uuid,
                                              const char *GLOW_NULLABLE *GLOW_NULLABLE why);
/* One of its samples decoded: 1, or 0 and *why. Any thread may ask, several at once for several samples; one that was
   decoded stays as it is. A file that holds fewer frames than it says is silent from there on. The zip must still be
   open; the scan need not. */
int glow_samples_decode(glow_samples *set, int sample, const char *GLOW_NULLABLE *GLOW_NULLABLE why);
/* Its decoded samples let go again (one thread at a time per sample); and the size of the sample's file in the zip. */
void glow_samples_undo(glow_samples *set, int sample);
uint64_t glow_samples_size(const glow_samples *set, int sample);
void glow_samples_free(glow_samples *GLOW_NULLABLE set);

/* ---- a wavetable, for the same engine ----------------------------------------------------------------------------- */
/* Single waves of one cycle each, one after another: an oscillator plays one round and round and moves through them. */
#define GLOW_CYCLE 2048                /* samples of a wave */
typedef struct glow_table {
  int32_t cycles;                      /* how many waves */
  const int16_t *pcm;                  /* cycles * GLOW_CYCLE samples, as they are in the file */
} glow_table;
/* The wavetable whose id is `id` (as a preset writes it: 32 hex digits, dashes or none; a preset may also name a plain
   shape there, "sine": that is the engine's own to make). 0: *why (none of that id in this zip, or a file that does not
   hold whole waves). It is decoded here and stays when the zip and the scan are gone. */
glow_table *GLOW_NULLABLE glow_table_open(const glow_scan *s, const char *id,
                                          const char *GLOW_NULLABLE *GLOW_NULLABLE why);
void glow_table_free(glow_table *GLOW_NULLABLE t);

#if defined(__clang__)
#pragma clang assume_nonnull end
#endif
#ifdef __cplusplus
}
#endif
#endif
