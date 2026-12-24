/* synth_picture.h - what a sound looks like: a synth of its own plays one note where nobody hears it, and its loudness is
 * read in 24 bands at 48 moments, for the left ear and the right.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * The law is that of GlowCore's pictures (apple/Core/include/glow_picture.h), so that a sound of the synth stands beside
 * the other instruments' in the same handwriting: apple/Look/SoundPicture.swift draws both. For a screen, never for the
 * audio thread: it asks for memory, uses the maths library, and takes a good part of a second. */
#ifndef SYNTH_PICTURE_H
#define SYNTH_PICTURE_H
#include "synthcore.h"
#include "synth_table.h"

#ifdef __cplusplus
extern "C" {
#endif
#if defined(__clang__)
#pragma clang assume_nonnull begin
#endif

#define SYNTH_PICTURE_BANDS 24         /* 55 Hz to 13 kHz */
#define SYNTH_PICTURE_TIMES 48         /* the first 2.6 seconds, closer together at the start: 2.6 * (place ^ 1.8) */
#define SYNTH_PICTURE_SIZE (2 * SYNTH_PICTURE_BANDS * SYNTH_PICTURE_TIMES)

/* the finger that plays it: held for 1.4 s; press, slide and bend are reached half a second after the strike */
typedef struct synth_hand {
  int32_t key;
  float strike, press, slide, lift, wheel;                    /* 0..1; a slide rests at 0.5 */
  float bend;                                                 /* semitones, 48 at most */
} synth_hand;

/* Plays a patch (SYNTH_PARAMS values, SYNTH_ROUTES routes, the oscillators' own waves if they have any) and reads it: loudness
   in dB, [(ear * 24 + band) * 48 + moment], ear 0 the left one. -> 1, or 0 with no memory */
int synth_picture(const float *values, const synth_route *routes, const synth_table *SYNTH_NULLABLE own1, const synth_table *SYNTH_NULLABLE own2,
                  const synth_hand *hand, float *db);
/* The same as ink, 0 to a little over 1. Its strength is taken from `against`: itself, or the picture it will be held
   against (the same sound, touched otherwise), so that what is stronger looks stronger. */
void synth_picture_ink(const float *db, const float *against, float *ink);

/* One turn of an oscillator's wave as it looks: n points of it, its highest at 1 or -1. shape: SYNTH_OSC1_SHAPE_*; width and
   morph in percent, as the parameters are. (A Voice is looked at in the octave below the middle of the keys. A person's own is
   drawn by synth_table_picture; here it is the sine that it is as long as there is none.) */
void synth_picture_wave(int shape, double width, double morph, int n, float *out);
/* Where the copies of a wave are, as many as there are (8 at most): each two numbers, how far to the right (-1..1) and how
   far above the note in cents. many: 1 to 8; spread in cents; apart in percent. */
void synth_picture_copies(int many, double spread, double apart, float *out);

/* What the effects do to a sound, worked out as they work it out themselves. Settings are the parameters', in their units. */

/* A note's sine as the drive leaves it, one turn, its highest at 1 or -1. kind: SYNTH_DRIVE_KIND_*. (The high cut as a note
   at 250 Hz meets it.) */
void synth_picture_drive(int kind, double amount, double high_cut, int n, float *out);
/* How many dB louder or quieter each tone becomes, at n of them from 20 Hz to 20 kHz, each as far from the next. */
void synth_picture_eq(double low, double low_at, double mid, double mid_at, double mid_width, double high, double high_at, int n, float *db);
/* The same for the phaser, in the middle of its way. mix and feedback in percent. */
void synth_picture_phaser(double mix, double at, int notches, double feedback, int n, float *db);
/* How loud a sound comes out of the compressor that goes in at `level`, in dB, once it has settled. */
double synth_picture_comp(double level, double threshold, double ratio);

#if defined(__clang__)
#pragma clang assume_nonnull end
#endif
#ifdef __cplusplus
}
#endif
#endif
