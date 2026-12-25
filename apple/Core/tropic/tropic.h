/* tropic.h: the Equator2 engine (TROPIC) as plain C, for the native apps' core.

   One instrument per handle. A preset goes in as the text of its .equatorpreset file, exactly as it is; the engine
   plays it at the rate it was opened with. Nothing is read from disk here: the host finds each sample set and each
   wavetable by the id the preset names (its uuid) and hands it over decoded, through tropic_assets. The wavetables
   the engine knows by itself are the five plain ones (sine, sawtooth, square, triangle, pulse). A preset that asks
   for a set or a table the host does not hand over is refused at open, with the reason.

   Threads: tropic_open and tropic_close on any thread, never while that handle is rendering. Everything else on one
   thread, the audio thread: the event calls put an event in a fixed queue for the next tropic_render, which plays it
   at its frame. tropic_render takes no lock, makes no allocation, writes no log and lets no exception out; neither do
   the event calls. Nothing is shared between handles.

   The engine is built on Solstice (github.com/sabbour/solstice, MIT, Copyright (c) 2026 Ahmed Sabbour) with our
   fixes from recordings of made-up presets; tropic.cpp is ours (MIT). */
#ifndef TROPIC_H
#define TROPIC_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct tropic tropic;

/* One decoded audio file of a set: channel_count (1 or 2) pointers to frames samples each, at rate: floats in
   channels, or 16-bit samples in channels16 (read as value / 32768, and kept so: half the memory; channels is then
   NULL). The engine copies what it needs at open; the host may free its own copy as soon as tropic_open returns, but
   for 16-bit samples that `stay`: those are read where they lie, until tropic_close. */
typedef struct tropic_audio {
    const float *const *channels;
    int channel_count;
    long frames;
    double rate;
    const short *const *channels16;
    int stay;
} tropic_audio;

/* One key zone of a set, as the set's key map gives it. end may lie past the audio's last frame (the engine takes
   the smaller); end 0 means to the last frame. volume_db in decibels, pan -100..100, tune in cents, transpose in
   semitones. seq_length: how many zones take turns, note after note (a round robin), 0 for none; seq_position: this
   one's place among them, from 1. */
typedef struct tropic_region {
    int audio;                      /* index into tropic_set.audio */
    int root, low_key, high_key, low_velocity, high_velocity;
    long start, end;
    int loop;
    long loop_start, loop_end;
    float tune, transpose, volume_db, pan;
    int seq_length, seq_position;
} tropic_region;

typedef struct tropic_set {
    const tropic_audio *audio;
    int audio_count;
    const tropic_region *regions;
    int region_count;
} tropic_set;

/* One wavetable: cycles single waves of 2048 16-bit samples each, one after another (read as value / 32768). The
   engine copies it at open. */
typedef struct tropic_table {
    const short *samples;
    long cycles;
} tropic_table;

/* find_set fills *out for the set with this id (lower case, with or without hyphens, as the preset writes it) and
   returns 1, or returns 0 when the host has no such set; find_table the same for a wavetable that is none of the
   five plain ones (NULL when the host has none). Both are called only during tropic_open. */
typedef struct tropic_assets {
    int (*find_set)(void *context, const char *id, tropic_set *out);
    void *context;
    int (*find_table)(void *context, const char *id, tropic_table *out);
} tropic_assets;

/* Opens a preset. text need not end in a zero. rate is the output rate (44100, 48000 ...). assets may be NULL when
   the preset plays no samples. Returns NULL when the preset cannot be played, with the reason in why (when why is
   not NULL; always ends in a zero). A modulation route the engine does not have is left out and the rest plays:
   tropic_left_out says how many were. */
tropic *tropic_open(const char *text, size_t length, double rate, const tropic_assets *assets, char *why, size_t why_size);
void tropic_close(tropic *t);

/* A preset's text with one module of a library put in it (tools/openpacks/modules.py says how a module is written; module
   is its lines, from its "module" line to the next one's). An effect goes behind the preset's last one; a chain takes the
   place of all its effects, and of what moved them; a curve is that touch's own from now on; a modulator takes the place of
   the first one the preset uses. The result is the text of a preset for tropic_open, to be given back to tropic_text_free;
   NULL when it does not go, with the reason in why. An Equator (1) preset has three effects of its own and takes no module. */
char *tropic_with_module(const char *text, size_t length, const char *module, size_t module_length, size_t *out_length,
                         char *why, size_t why_size);
void tropic_text_free(char *text);

/* The same preset from the start, at another rate: nothing plays, nothing is queued, the macros and the tempo stay.
   As tropic_open, never while the handle is rendering. 1, or 0: it is as it was. */
int tropic_restart(tropic *t, double rate);
int tropic_left_out(const tropic *t);
size_t tropic_bytes(const tropic *t);               /* what its samples and wavetables take in memory */

/* Events, played at frame (0 = the first frame of the next tropic_render; a frame past that call's end is kept for
   a later one). Values are MIDI's, as the engine reads them: key and velocity 0..127, lift 0..127, press 0..127,
   bend 0..16383 (8192 is none; the range is the preset's), cc number and value 0..127 (74 is slide). Each returns 1,
   or 0 when the queue (1,024 events) is full and the event was dropped. */
int tropic_note_on(tropic *t, long frame, int channel, int key, int velocity);
int tropic_note_off(tropic *t, long frame, int channel, int key, int lift);
int tropic_press(tropic *t, long frame, int channel, int value);
int tropic_bend(tropic *t, long frame, int channel, int value);
int tropic_cc(tropic *t, long frame, int channel, int number, int value);
int tropic_all_notes_off(tropic *t, long frame);
int tropic_all_sound_off(tropic *t, long frame);    /* and no release: every channel (the effects ring out) */

/* Macros 1..5 at 0..1 (they start where the preset stores them) and the tempo in beats a minute (120 at open). They
   hold from the next tropic_render on. */
void tropic_macro(tropic *t, int number, float value);
void tropic_tempo(tropic *t, double bpm);
float tropic_macro_stored(const tropic *t, int number);

/* Renders frames of stereo into left and right (each frames floats). After an error inside the engine it writes
   silence from then on and tropic_failed says so. */
void tropic_render(tropic *t, float *left, float *right, long frames);
int tropic_failed(const tropic *t);

#ifdef __cplusplus
}
#endif
#endif
