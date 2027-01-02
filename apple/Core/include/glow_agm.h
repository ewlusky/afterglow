/* GlowCore – a module (modules/, modules/agm.h) in a slot of the player's.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * A module of kind "sound" is made here into a sound for glow_put: the track's notes, arps and loops play it, each note with
 * its own glide, press and slide, and its track's level, pan and mute and the effects are over it as over every sound.
 * Each sound made is a copy of its own, so one module can sit in several slots.
 *
 * Who may call what: glow_agm_prepare any thread; the sound's life is the screens' thread's, as every sound's; a hand
 * (glow_agm) works from the screens' thread while the copy plays, and nothing in it waits for the audio thread.
 *
 * A copy is told the song's place, its key and the chord that is held (ag_engine.h AGH_SONG and on).
 *
 * Not yet: notes out, save. */
#ifndef GLOW_AGM_H
#define GLOW_AGM_H
#include "glowcore.h"
#include "glow_tropic.h"
#include "../../../modules/agm.h"

#ifdef __cplusplus
extern "C" {
#endif
#if defined(__clang__)
#pragma clang assume_nonnull begin
#endif

#define GLOW_AGM_ROWS 512
/* a knob, as module.json has it. log: its travel is even in ratios. steps: whole numbers only (bool, enum) */
typedef struct glow_agm_row { float def, min, max; int log, steps; } glow_agm_row;
/* what module.json says of a module, as far as playing it goes. sound_in .. control_out: how many sockets of each it has */
typedef struct glow_agm_kind {
  const agm_module *code;
  const glow_agm_row *GLOW_NULLABLE rows; int nrows;
  int sound_in, sound_out, control_out;
} glow_agm_kind;
/* one of its sounds */
typedef struct glow_agm_sound {
  const char *name;                      /* as sounds.json has it: what the module is told and the player reads */
  const float *GLOW_NULLABLE knobs;      /* nrows values (0: every knob as its row has it) */
  int macro[3];                          /* the rows the track's three knobs move, from where they are to either end; -1: none */
  const char *GLOW_NULLABLE macro_name[3];
  int cat; uint32_t col[2];              /* as glow_psound has them */
} glow_agm_sound;

typedef struct glow_agm glow_agm;        /* a hand on one copy */

/* The sound, or 0 and why. k and s are copied; the module's code and files must outlive the sound. hand: a hand on the copy,
   to be let go with glow_agm_drop, before or after the sound is freed. */
glow_sound *GLOW_NULLABLE glow_agm_prepare(const glow_agm_kind *k, const glow_agm_sound *s, const agm_files *GLOW_NULLABLE files, float rate,
                                           glow_agm *GLOW_NULLABLE *GLOW_NULLABLE hand,
                                           glow_tropic_made *GLOW_NULLABLE made, char *GLOW_NULLABLE why, size_t why_size);
/* The same for a module of kind "effect". It goes into a slot with glow_put and onto a track with GS_SOUND like an instrument:
   that track's notes and loops play it. GS_FX_AIM says what it works on, another player or everything (ag_engine.h ag_host.fx). */
glow_sound *GLOW_NULLABLE glow_agm_prepare_effect(const glow_agm_kind *k, const glow_agm_sound *s, const agm_files *GLOW_NULLABLE files, float rate,
                                                  glow_agm *GLOW_NULLABLE *GLOW_NULLABLE hand,
                                                  glow_tropic_made *GLOW_NULLABLE made, char *GLOW_NULLABLE why, size_t why_size);
void glow_agm_drop(glow_agm *GLOW_NULLABLE a);
void glow_agm_knob(glow_agm *a, int row, float v);       /* turned: the copy hears of it before its next 32 frames or so */
float glow_agm_knob_at(const glow_agm *a, int row);      /* where the hand left it (a track's knob does not show here) */
/* ---- cables: a lane (glowcore.h GLOW_LANE_*) moves a knob of this copy for as long as the cable is there, and the knob springs back
   when it is pulled out. Where the knob is turned to is the middle of it, or the bottom: depth 0.5 with a lane from 0 to 1 moves it
   up by half of its travel at most, -0.5 down, and what would be past an end stays at the end. Several into one knob are added. */
#define GLOW_AGM_CABLES 16
/* Where the copy sits (a slot, or GLOW_SEAT_PLACE + a place), before it is put there: its control outputs are that seat's lanes, and its
   cables come from that engine's. A copy that was never told has no cables. */
void glow_agm_sit(glow_agm *a, glow_lanes *b, int seat);
/* cable i of the copy, any time: 1; 0 when there is no such cable, lane or row, or the row goes in steps (they would jump) */
int glow_agm_cable(glow_agm *a, int i, int lane, int row, float depth);
void glow_agm_uncable(glow_agm *a, int i);
/* what the module draws: 25 squares (it lights only the ones of its own notes, 0..1), and AGM_VIEW numbers for its face */
void glow_agm_light(const glow_agm *a, float *GLOW_NONNULL light);
void glow_agm_view(const glow_agm *a, float *GLOW_NONNULL view);
void glow_agm_watch(glow_agm *a, int light, int view);   /* which of the two anyone looks at (at first neither) */
/* the song as the copy's last block had it, while its view is watched: whether it runs, beats a minute, and its place in beats */
typedef struct { int playing; float tempo, beat; } glow_song;
void glow_agm_song(const glow_agm *a, glow_song *to);
/* the modules built into this program (Core/modules, written by apple/tools/modules.py) */
int glow_agm_count(void);
const agm_module *GLOW_NULLABLE glow_agm_at(int i);

/* ---- a face the module draws itself (modules/agm.h, "A face the module draws itself") -------------------------------------
 * All of this is the screens' thread's: the module's `draw` never meets its render. A list that comes out of here is safe to
 * draw: modules/kit/list.h has made it so, the same code that the kit's check and its page use. */
typedef struct glow_face glow_face;
const agm_face *GLOW_NULLABLE glow_agm_face_at(int i);   /* of module i of glow_agm_at. 0: it draws no face of its own */
/* rows: as the module's kind has them. pictures, words: how many look.face.draw lists. height: look.face.height. 0: it cannot be */
glow_face *GLOW_NULLABLE glow_face_open(const agm_face *face, const glow_agm_row *GLOW_NULLABLE rows, int nrows, int pictures, int words, float height);
void glow_face_close(glow_face *GLOW_NULLABLE f);
/* One frame. row: nrows values, each row as it stands now. view: AGM_VIEW numbers (glow_agm_view). song: glow_agm_song's (0: no
   song runs). time: seconds since the face came on screen; step: since the last frame (0 at the first). calm: less motion is
   asked for. Returns how many entries glow_face_list has now; one whose `what` is 0 is not drawn. */
int glow_face_frame(glow_face *f, const float *row, const float *view, const glow_song *GLOW_NULLABLE song, double time, float step, int calm);
const agm_draw *glow_face_list(const glow_face *f);
const float *glow_face_corners(const glow_face *f, int *GLOW_NULLABLE count);    /* corner n: [2 * n], [2 * n + 1] */
/* What the face turned in that frame, which it can only while a finger holds the handle: the row, and *v its new value.
   n counts from 0; -1: no more. The app turns the row as it turns any knob. */
int glow_face_turned(const glow_face *f, int n, float *v);
/* The handles of that frame, for VoiceOver and for pictures of the screen: n from 0. 0: no more. box: x, y, w, h on the face;
   rows: the rows it moves (the second -1 when it moves one); *steps: a tap steps the first */
int glow_face_handle(const glow_face *f, int n, float *box, int *rows, int *steps);   /* box: 4 numbers, rows: 2 */
/* Fingers, each with a number of the app's own. down returns 1 when the finger took a handle (0: the touch is not the face's). */
int glow_face_down(glow_face *f, int who, float x, float y, double time, const float *row);
void glow_face_moved(glow_face *f, int who, float x, float y);
/* It went up, or was taken away (lost). 0: nothing more. 1: a tap on a handle that steps: rows[0] goes one step on.
   2: two taps: rows[0], and rows[1] unless it is -1, go back to where they start. */
int glow_face_up(glow_face *f, int who, double time, int lost, int *rows);   /* rows: 2 */
/* a row of whole numbers one step on, as a tap does it */
float glow_face_stepped(const glow_face *f, int row, float v);
/* what was wrong with the last frame's list, for the tests: entries that were not good, and entries or corners that did not fit */
void glow_face_faults(const glow_face *f, int *dropped, int *full);
int glow_agm_failed(const glow_agm *a);                  /* it made something that is no sound, and is silent from then on */

#if defined(__clang__)
#pragma clang assume_nonnull end
#endif
#ifdef __cplusplus
}
#endif
#endif
