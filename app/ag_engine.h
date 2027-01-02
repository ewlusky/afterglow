/* AFTERGLOW for the FM-1 – the sound engine's face: what the player, the panel and the screen may ask of it.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * The engine knows no hardware: no calls into the platform, no `double`, no maths library. The app calls it three
 * times a block (begin, the voices – on one core or two –, end) and reads ag_st for the screen.
 *
 * A sound is NOISE's idea, rebuilt: two oscillators (a wave, a wavetable or an FM pair) with a sub and noise, a
 * filter with drive, two envelopes, an LFO, and a matrix that wires the five dimensions of touch (strike, press,
 * glide, slide, lift) and three named macros to what they move. A kit is sixteen synthesised drums, a pad each.
 *
 * Who writes what: the main loop writes ag_prm (one writer, every value 32 bits wide); the player (ag_play.c) calls
 * the note functions in the audio interrupt, before ag_block_begin; the engine writes ag_st. */
#ifndef AG_ENGINE_H
#define AG_ENGINE_H
#include <stdint.h>
#include <stddef.h>
#include "ag_bank.h"
#include "ag_fx.h"
#ifdef AG_HUB
#include "glow_hub.gen.h"                 /* AGM_* (ADR-001 D3): the hub's modulation destinations */
#endif

#define AG_TRACKS  4
#ifndef AG_VOICES
#define AG_VOICES  10                 /* voices that may sound at once */
#endif
#ifndef AG_SPLIT
#define AG_SPLIT   4                  /* voices 0..AG_SPLIT-1 are the first core's (it also runs the effects) */
#endif
#define AG_SUB     32                 /* the engine's control step inside a block */
#define AG_BLOCK   256                /* the most frames a block may have (a multiple of AG_SUB) */
#define AG_TOUCH   32                 /* touches held at once (a finger, a key) */

enum { CAT_KEYS, CAT_PLUCK, CAT_BASS, CAT_LEAD, CAT_PAD, CAT_FX, CAT_DRUMS, CAT_N };
extern const char *const AG_CAT_NAME[CAT_N];

/* ---- the sounds -------------------------------------------------------------------------------------------------- */
int ag_sound_count(void);
const char *ag_sound_name(int s);
int ag_sound_cat(int s);
int ag_sound_is_kit(int s);
int ag_sound_mono(int s);                     /* one note at a time, gliding (a bass, a lead) */
uint32_t ag_sound_col(int s, int i);          /* its two colours (0xRRGGBB), as NOISE gave every sound two */
const char *ag_sound_macro(int s, int i);     /* its three macros' names (K1..K3) */
int ag_sound_oct(int s);                      /* where it plays from the note: a bass an octave down (-12) */
uint32_t ag_kit_col(int s, int pad);          /* a kit's pad (0..15, bottom left first): its colour */
const char *ag_kit_pad(int s, int pad);       /* and its name */

/* ---- a sample bank (ag_bank.h): its sounds follow the built-in ones -------------------------------------------- */
int ag_builtin_count(void);                   /* the built-in sounds; a bank's are ag_builtin_count() .. ag_sound_count()-1 */
int ag_bank_attach(const agb_span *sp, int nsp);   /* main loop, after ag_bank_idle: the bank there (its header and tables
                                                 copied, every record checked); its sounds, or 0 (none, or not sane) */
void ag_bank_detach(void);                    /* main loop: no bank from now; its voices are cut at the next block */
int ag_bank_idle(void);                       /* 1: no voice plays the bank (after a detach: the audio has let go) */
int ag_bank_sounds(void);
const char *ag_bank_name(void);
int ag_sound_in_bank(int s);
int ag_smp_voices(void);                      /* voices playing a bank's samples now */
#ifdef AG_PCM
/* the iPad's build: no bank in flash; the page puts a person's sounds in slots instead (ag_engine.c, ag_bank.h ag_pcm) */
int ag_pcm_slots(void);                       /* slots (sound ag_builtin_count() + k is slot k's) */
int ag_pcm_slot_zones(void);                  /* zones (and samples) a slot may have */
int ag_pcm_slot(int slot, const agb_sound *b, const agb_zone *z, int nz, const ag_pcm *sm, int ns);   /* 1: done */
#ifdef AG_SYNTH_SLOTS                           /* (the native apps' build: apple/Core/glow_build.h) */
/* a synth voice in a slot: b as above (its zones are not read), o the oscillators. 1, or 0 (the slot is then empty) */
int ag_pcm_slot_synth(int slot, const agb_sound *b, const agb_synth *o);
#endif
#ifdef AG_HOST_SLOTS                            /* (the native apps' build) */
/* An instrument of the host's own in a slot: the player's notes (a finger's, an arp's, a loop's) go to it, each on a
   channel of its own (2 .. 16) for as long as it is held, and what it plays goes into its track's level, pan and mute
   and through the FX pad like any other sound. One of it plays: on two tracks at once it is heard on the one that played
   it last. say and render are called by whoever makes the block, never two at once.
   say: `at` frames into the block that is rendered next;
     AGH_ON     note, v the strike 0..1            AGH_OFF    note, v the lift 0..1
     AGH_BEND   v semitones from the note          AGH_PRESS  v 0..1          AGH_SLIDE  v -1..1 from where it landed
     AGH_QUIET  every voice silent at once         AGH_MACRO  note the macro 0..2, v -1..1 (0: as it was made)
     AGH_TEMPO  v beats a minute
   and to one that asks for it (song): where the song is, before anything it plays there; `at` is 0
     AGH_SONG   note 1 the loops' clock runs, v its place in beats where the block begins (every block); 0 it stands (once)
     AGH_KEY    note the root's pitch class, ch the scale's notes as bits (bit 0 the root): when it changes
     AGH_CHORD  the same for the chord that is held or played now; ch 0: none
   render: n frames (32 .. AG_BLOCK, by 32) into l and r. */
enum { AGH_ON, AGH_OFF, AGH_BEND, AGH_PRESS, AGH_SLIDE, AGH_QUIET, AGH_MACRO, AGH_TEMPO, AGH_SONG, AGH_KEY, AGH_CHORD };
typedef struct {
  void *ctx;
  void (*say)(void *ctx, int what, int at, int ch, int note, float v);
  void (*render)(void *ctx, float *l, float *r, int n);
  int song;                                     /* 1: it is told the song's place, key and chord */
  void (*fx)(void *ctx, float *l, float *r, int n);   /* 0, or it is an effect (render is then never called) */
} ag_host;
/* An effect of the host's is a sound like the others: it stands on a track, that track's notes play it (a pad that is held),
   its loops play it again, its macros turn it. What it works on is another player or everything (ag_prm.fx_aim): each block,
   whether a note is held or not, fx gets that sound in l and r and leaves there what it makes of it, n frames by 32. On one
   player it stands before the chorus, the echo and the room, so what goes there has been through it too. On everything it
   stands after them and before the punch-ins and the FX pad; a player outside the FX pad's mask is not in it. Several on the
   same player work one after the other, in the order of their tracks. With its own track muted the sound passes it by. */
void ag_host_song(int run, float beat, int key, int scale, int root, int chord);   /* each block, from the player */
/* b as above (its name, kind, colours, macros' names and gain are read). h = 0: the sound's name and colours only, for a
   copy of the engine that never plays. 1, or 0 (the slot is then empty) */
int ag_pcm_slot_host(int slot, const agb_sound *b, const ag_host *h);
/* Places for effects that no track has to stand for: a chain of AG_CHAIN for each player and one for everything (the last).
   Place AG_CHAIN * (player) + n is that chain's n-th, and works before the effects that stand on tracks. An effect here has
   no notes and no macros, and no track's mute stops it; ag_prm.fx_off passes it by, in 5 ms, and it is then not asked for
   anything. h 0: the place is empty. 1, or 0 (it is then empty) */
#define AG_CHAIN 4
#define AG_FX_PLACES (AG_CHAIN * (AG_TRACKS + 1))
int ag_fx_place(int place, const ag_host *h);
/* What the players do in the block just made, for whoever moves knobs by it: AG_SAYS numbers for each, one player after the
   other: how loud it is (its peak), how hard its hardest finger presses, 0 .. 1, where its furthest finger is slid to,
   -1 .. 1, and its highest note, -1 when it plays none. */
#define AG_SAYS 4
void ag_says(float *to);
#endif
void ag_pcm_clear(int slot);
#endif
#ifdef AG_SHAPE
/* (the native apps' build) What a person makes of a sound, whichever it is: twenty knobs a track, -1 .. 1, 0 as the sound was
   made. Each is an offset on something the matrix moves already, a share of what the sound sends to the chorus, the echo and
   the room, or how much one of the five touches does: at -1 nothing, at 1 twice as much and something that it does to every
   sound. All at 0 nothing is changed, to the last bit. They are the track's first sound's, as its macros are, and glide as
   those do; attack, decay and hold are read as a note starts, release as it ends. */
enum { AGK_BRIGHT, AGK_RES, AGK_DRIVE, AGK_SUB, AGK_AIR, AGK_DETUNE,          /* the sound */
       AGK_ATTACK, AGK_DECAY, AGK_HOLD, AGK_RELEASE, AGK_VIBRATO, AGK_TREMOLO,   /* how it goes */
       AGK_CHORUS, AGK_ECHO, AGK_ROOM,                                         /* where it stands */
       AGK_STRIKE, AGK_PRESS, AGK_SLIDE, AGK_GLIDE, AGK_LIFT,                  /* what a hand does */
       AGK_N };
/* what a knob does for a sound: 1 turned down changes something, 2 turned up does (3 both, 0 neither) */
int ag_shape_has(int sound, int knob);
#endif
#ifdef AG_PARTS
/* (the iPad's build, ATELIER Drums) a kit track's sixteen pads as parts: each pad plays any kit's pad (its sound and
   its pad there), with a pitch, a decay, a tone and a level of its own, and a role (what kind of drum it is: the groove
   reads it, and a closed hat chokes the open ones). With the parts off (the default) a kit plays its own pads. */
enum { AGR_NONE, AGR_KICK, AGR_SNARE, AGR_CLAP, AGR_HAT, AGR_OPEN, AGR_CYMBAL, AGR_TOM, AGR_PERC, AGR_FX, AGR_N };
enum { AGP_SOUND, AGP_PAD, AGP_PITCH, AGP_DECAY, AGP_TONE, AGP_LEVEL, AGP_ROLE, AGP_N };
/* AGP_PITCH semitones (-24..24); AGP_DECAY -1..1 (0 as it was made, less shorter, more longer: a drum's own decay, a
   sample's tail lifted); AGP_TONE -1..1 (0 open, less a low-pass closing, more a high-pass opening); AGP_LEVEL 0..1 (0.8
   as made, as a track's level) */
void ag_parts_on(int track, int on);
int ag_parts_are_on(int track);
void ag_part_set(int track, int pad, int what, float v);
float ag_part_get(int track, int pad, int what);
int ag_part_role(int track, int pad);         /* AGR_* (parts off: AGR_NONE) */
#endif

/* ---- what the knobs say (the main loop writes, a block reads once) ------------------------------------------- */
typedef struct {
  int32_t sound;                      /* 0..ag_sound_count()-1 */
  float m[3];                         /* the sound's three macros, 0..1 (0.5 = as the sound was made) */
  float level;                        /* 0..1 */
  float pan;                          /* -1..1 */
  int32_t mute;
} ag_track_prm;
#ifdef AG_LOOP_SLOTS
typedef struct {                      /* (all 0 but part: nothing is changed, to the last bit) */
  float part[AG_TRACKS];              /* how loud each track is, over its own level: 1 as it is */
  float sweep, echo, crush, rise;     /* the arrangement's filter, -1 (the highs go) .. 1 (the lows go); its throw into the echo,
                                         its coarser grain, its rise of noise, 0 .. 1 */
  float bend, throw_;                 /* the bend it repeats, -1 .. 1, and its throw into the echo, 0 .. 1 */
  float hand, hand_throw;             /* and the finger's own, instead while hand_on */
  int32_t cut, hand_on;               /* 1: silence; 1: a finger bends */
} ag_ride;
#endif
typedef struct {
  ag_track_prm tr[AG_TRACKS];
  float space;                        /* 0..1, 0.5 = each sound's own echo and room; past it more and a bigger room */
  float volume;                       /* 0..1 */
  int32_t feel;                       /* 0 SOFT, 1 MEDIUM, 2 FIRM: how a strike becomes a level */
  float tempo;                        /* beats a minute: the echo's time, a kit's rolls */
  int32_t speaker;                    /* 1: the FM-1's own speaker plays (nothing in the jack, no computer recording): one
                                         channel, in the speaker's voice (spk_voice.h, ag_block_end) */
  float room;                         /* how far past 1 the output may go before the app's output clips: 1 at MASTER's
                                         top, more below it (at most 16). The speaker's voice limits to it */
  ag_fx_slot fx[AG_FX_SLOTS];         /* the FX pad's seven slots (ag_fx.h) */
#ifdef AG_HUB
  int32_t fx_mask;                    /* (AG_HUB, GS_FX_MASK) a bit a track: 1 = its dry goes through the shared effects and
                                         the FX pad; 0 = its dry, summed after the FX pad and before the click. 15 as it comes */
#endif
#ifdef AG_ROOM_DENSE
  int32_t dense;                      /* 1: the room is dense from its first moment (a diffuser on its way in) */
#endif
#ifdef AG_SPARE
  int32_t spare;                      /* voices kept back, so that a note which gives way to another fades out in its
                                         own voice instead of being cut off in one frame (0: as ever, none) */
#endif
#ifdef AG_PRESS
  int32_t press;                      /* 1: a dozen built-in sounds answer to pressing more than they were first made to
                                         (ag_sounds.h LEAN). A note keeps what it started with */
#endif
#ifdef AG_HEADROOM
  int32_t headroom;                   /* 1: a mix too loud for the output's soft knee is turned down before it gets there
                                         (ag_engine.c headroom_sub) */
  float mix_db;                       /* with headroom: so many dB the whole mix is kept under it, 0 (as it comes) .. 24, so that
                                         four players have room beside each other and a fader moves its own alone */
#endif
#ifdef AG_HOST_SLOTS
  int32_t fx_aim[AG_TRACKS];          /* what the effect on this track works on (ag_host.fx): 0 everything, 1 .. 4 that player */
  uint32_t fx_off;                    /* the effects in places of their own that are passed by, a bit each (ag_fx_place) */
#endif
#ifdef AG_SHAPE
  float shape[AG_TRACKS][AGK_N];      /* (AGK_*) */
#endif
#ifdef AG_FX_TO
  int32_t fx_to[AG_FX_SLOTS];         /* whom a slot of the FX pad works on: 0 everything, as it comes, 1 .. 4 that player */
#endif
#ifdef AG_FX_LINE
  int32_t fx_line;                    /* 1: EMULSION's and WOBBLER's delays listen while they are off, so that they are full
                                         when one comes on (ag_fx_dsp.h fxmd_listen) */
#endif
#ifdef AG_PUNCH
  float punch[3];                     /* the punch-ins' DICE, TOUCH and TIGHT for the page's own fingers, 0..1 (0.5: as they
                                         come); a player whose sound is PUNCH-INS has its own three knobs for them */
#endif
#ifdef AG_LOOP_SLOTS
#ifdef AG_TWO
  ag_track_prm two[AG_TRACKS];        /* each track's second sound with its own three knobs, level and pan (sound -1: none, as
                                         it comes; mute: not read, the track's own is for both) */
#endif
  ag_ride ride;                       /* what the arrangement and the bend under a finger do to the mix (ag_ride.h) */
#endif
} ag_params;
extern ag_params ag_prm;
#ifdef AG_HUB
extern float ag_mod[AGM_N];                   /* (AG_HUB) live modulation offsets, -1..1: 0 is rest (audio thread only) */
extern uint32_t ag_mod_n;                     /* (AG_HUB) modulation events applied (the picture's counter) */
#endif
extern volatile int32_t ag_voice_limit;      /* voices that may sound at once (the app lowers it when the chip runs hot) */

/* ---- notes (the audio interrupt only, before ag_block_begin) ---------------------------------------------------- */
/* id: who plays the note (a finger, a key: the player's touch slot and a count), unique while it is held */
void ag_note_on(uint32_t id, int track, int note, float strike);   /* strike 0..1; a kit: note 36 + pad */
#ifdef AG_TWO
void ag_note_two(int on);                     /* the notes started from now on play their track's second sound (1; where there is
                                                 one) or its first (0, as it is at rest: who sets it puts it back) */
int ag_two(int track);                        /* the track has a second sound */
#endif
void ag_note_bend(uint32_t id, float semis);  /* glide: semitones from the note */
/* a note that slides in from another one (a chord moving into the next): it starts where the note `from` sounds on the
   track and eases to its own in secs. That note's voice, held or ringing out, goes with it: a synth's plays on as the new
   note, struck again; a sampled one fades under a new voice. Only voices up to the age `before` (ag_note_age, read
   before the new notes) are taken. A mono sound or a kit: an ordinary note. */
void ag_note_on_from(uint32_t id, int track, int note, float strike, int from, float secs, uint32_t before);
uint32_t ag_note_age(void);
void ag_note_press(uint32_t id, float p);     /* 0..1 */
void ag_note_slide(uint32_t id, float s);     /* -1..1 from where the finger landed */
#ifdef AG_PRESS
void ag_note_left(uint32_t id);               /* its finger has left, the pedal holds the note */
#endif
void ag_note_off(uint32_t id, float lift);    /* lift 0..1: how fast the finger left (0.5 if not known) */
void ag_all_off(int hard);                    /* every note lets go (hard: silent at once) */
void ag_note_delay(int frames);               /* (0.4) the notes started from now on, until the block's end, start this many
                                                 frames into the block (to a control step: 32 frames); 0: at its start */
void ag_click(int at, int accent);            /* (0.4) the loops' click, this many frames into the block (accent: a bar's
                                                 first beat) */
#ifdef AG_CLICK_APART
void ag_click_to(float *to);                  /* the click goes here, a block of it, and not into the mix (0: into the mix);
                                                 only where it sounds is written */
#endif
void ag_track_off(int track);                 /* the notes of a track let go (its sound changed under them: they keep it). (AG_TWO)
                                                 Those of its first sound; track | 4: of its second */

#ifdef AG_PUNCH
/* ---- the punch-ins (ag_punch.h): sixteen pads that do something to all that plays while they are held -------------
   Two ways to them: the page's own fingers (ag_punch), and the notes of a player whose sound is PUNCH-INS, a kit whose pads
   they are. That player's loops play them again like any other touch. The audio interrupt, before ag_block_begin. */
#define AG_PUNCHES 16
#define AG_SOUND_PUNCH 1000           /* PUNCH-INS as a track's sound: past every built-in one and every slot, so that no other
                                         sound's number moves (ag_sound_count does not count it) */
void ag_punch_as(int who, int pad, int on, float lean);   /* the same for the arrangement: who 1 (0: as ag_punch) */
void ag_punch(int pad, int on, float lean);   /* a finger of the page's own on a pad, leaning in 0..1; on 0: it left */
void ag_punch_fx(int slot, int on);            /* the FX pad's own finger on a slot (PE_FX): beside the pads on the same one */
void ag_punch_clock(int run, int bar, float u);   /* each block, from the player. run 1: the loops' clock: its bar, and the units
                                         (24576 a beat) into it where the block begins. run 0: it stands; u: how far into a beat
                                         an arp is, if one plays (0: none, the grid begins with the touch) */
const char *ag_punch_name(int pad);
uint32_t ag_punch_col(int pad);
#endif

/* ---- for the screen ------------------------------------------------------------------------------------------- */
typedef struct {
  volatile int32_t v_track[AG_VOICES], v_note[AG_VOICES];     /* -1: silent */
  volatile float v_pitch[AG_VOICES], v_press[AG_VOICES], v_slide[AG_VOICES], v_amp[AG_VOICES];
#ifdef AG_SNAP_HANDS
  /* (the native apps' build) which note it is and what the hand did to it: 2 * (its number among all, 0 .. 4095), 1 more while
     it is held, and behind the point 0.98 times how hard it was struck, or, once it was let go, how */
  volatile float v_hand[AG_VOICES];
#endif
  volatile float peak[AG_TRACKS], out_peak;
  volatile int32_t voices;
  volatile uint32_t blocks;
  volatile float fx_lvl[AG_FX_SLOTS];          /* each FX slot: how open its effect is (0..1), and how much of it still rings */
  volatile float fx_tail[AG_FX_SLOTS];
  volatile int32_t fx_busy;                    /* bit f: processor f (FXF_*) runs */
#ifdef AG_PUNCH
  volatile int32_t punch_down, punch_now;      /* bit p: pad p is held; the one of the first twelve that plays (-1: none) */
  volatile int32_t punch_step, punch_n;        /* how far it is leaned into, 0..3; how often it cut so far (16 bits) */
#endif
} ag_state_t;
extern ag_state_t ag_st;

/* ---- the block -------------------------------------------------------------------------------------------------- */
void ag_engine_init(float sr);
void ag_block_begin(int frames);              /* first core: the parameters, the voices' plans */
void ag_block_voices(int first, int last, int bus);   /* any core: voices first..last-1 into bus 0 or 1 */
void ag_block_end(float *out_l, float *out_r);        /* first core: both busses, the effects, the output (-1..1) */

#endif
