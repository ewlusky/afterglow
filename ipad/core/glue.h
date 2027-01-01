/* AFTERGLOW's engine as a host sees it: every function of glue.c, and the numbers g_set and g_get take.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * Two hosts read this: the pages (ipad/, where glue.c is built for wasm32 and these are the module's exports; engine.js
 * has the same numbers as S) and the native apps (apple/, where glue.c is built as plain C, twice: a copy that plays and
 * a copy for the screens, as a page has them). Each function is listed once, as X(result, name, (parameters)), so that
 * a host can make a table of them without writing them out again. */
#ifndef AG_GLUE_H
#define AG_GLUE_H
#include <stdint.h>

/* (AG_HUB, ADR-001) one written note for a loop slot: on and len in the loops' clock units (U_BEAT; a sixteenth is
   U_BEAT/4), note 0..127, vel the 8-bit strike (0..255), pad the groove pad it came from (0..15). Shared with
   app/ag_play.h under the same guard. */
#ifndef GLOW_NOTE_T
#define GLOW_NOTE_T
#ifndef GLOW_LOOP_MAX_NOTES
#define GLOW_LOOP_MAX_NOTES 256
#endif
typedef struct glow_note { uint32_t on, len; uint8_t note, vel, pad, flags; } glow_note;
#endif

/* ---- g_set(what, a, v) and g_get(what, a) -------------------------------------------------------------------- */
enum {
  GS_SOUND = 1,                /* a track's sound (a = the track) */
  GS_MACRO = 2,                /* a macro, 0..1: a = track | macro << 2 */
  GS_LEVEL = 3, GS_PAN = 4, GS_MUTE = 5,
  GS_SPACE = 10, GS_VOLUME = 11, GS_FEEL = 12, GS_TEMPO = 13,
  GS_TONE = 14,                /* the tilt from dark to bright, 0..1 */
  GS_CLICK = 15,               /* the loops' click (AGL_CLICK_*) */
  GS_ROOM_DENSE = 16,          /* (AG_ROOM_DENSE: the native apps) 1: the room is dense from its first moment */
  GS_PRESS = 17,               /* (AG_PRESS: the native apps) 1: a dozen built-in sounds answer more to pressing */
  GS_HEADROOM = 18,            /* (AG_HEADROOM: the native apps) 1: chords are turned down before the output's knee squares them */
  GS_FX_LINE = 19,             /* (AG_FX_LINE: the native apps) 1: Emulsion and Wobbler come on without a click */
  GS_KEY = 20, GS_SCALE = 21, GS_GRID_OCT = 22,
  GS_TR_OCT = 23,              /* a track's octave */
  GS_PAD_NOTES = 24, GS_SLIDE_REL = 25, GS_BEND = 26, GS_MPE = 27, GS_PAD_LINK = 28,
  /* Smart Chords, track a */
  GS_CH_ON = 30, GS_CH_TYPE = 31, GS_CH_CPLX = 32, GS_CH_STRUM = 33, GS_CH_BASS = 34, GS_CH_INVERT = 35,
  GS_CH_SLIDE = 36,            /* a chord slides in from the one before, 0..100 */
  GS_CH_LEAN = 37,             /* (AG_QUADS: the native apps) 1: pressing into a chord adds its seventh, harder its ninth */
  /* the arp, track a */
  GS_ARP_ON = 40, GS_ARP_PRESET = 41, GS_ARP_PATTERN = 42, GS_ARP_DENSITY = 43, GS_ARP_OCTAVES = 44, GS_ARP_LATCH = 45,
  /* an FX slot: a = the slot */
  GS_FX_KIND = 50, GS_FX_X = 51, GS_FX_Y = 52, GS_FX_Z = 53, GS_FX_LATCH = 54,
  GS_FX_MASK = 55,             /* (AG_HUB) the FX pad's whole-pad mask: a bit a track, 1 through the effects, 0 dry after them */
  GS_FX_AIM = 56,              /* (AG_HOST_SLOTS: the native apps) what the effect module on track a works on: 0 everything,
                                  1 .. 4 that player */
  GS_FX_OFF = 57,              /* (AG_HOST_SLOTS) 1: the effect in place a of the effects' own is passed by (ag_engine.h ag_fx_place) */
  GS_VOICE_LIMIT = 60,
  GS_VOICE_SPARE = 61,         /* (AG_SPARE: the native apps) voices kept back, so that a note which gives way to another
                                  fades out in its own voice instead of being cut off: 0 none, as ever; at most 8 */
  GS_PUNCH = 62,               /* (AG_PUNCH: the native apps) the punch-ins' DICE, TOUCH, TIGHT for the page's own fingers,
                                  0..1: a = 0 .. 2 */
  GS_LOOPS_FULL = 63,          /* (AG_LOOP_SLOTS: the native apps) the loops as the apps have them (ag_play.h lp_full): 1, or 2
                                  while a song is being opened */
  GS_LOOPS_LETTERS = 64,       /* (AG_LOOP_SLOTS: the native apps) 1: the loops by letter, and the arrangement (ag_letters.h) */
  /* the arrangement and the jams (ag_letters.h), with GS_LOOPS_LETTERS */
  GS_JAM = 65,                 /* a = a word's place, v = the word (24 bits); a = -1: all are written, v blocks of them. Not told back */
  GS_JAM_PART = 66,            /* what a track has in a letter (each letter has its own sounds, levels, chords and arps; a plain setting
                                  above changes the letter the track is at): a = GJ_* | the track << 5 | the letter << 7 (g_get: -1000 when it has none of its own yet); a = -1: every letter
                                  forgets its own (the one a track is at has what the track has now) and takes what it finds when a track first goes there; a = -2 - a letter: that one does */
  GS_JAM_AT = 67,              /* a track (a) is at letter v now: for the screens' copies. The copy that plays knows by itself */
  GS_RIDE_X = 68, GS_RIDE_Y = 69,   /* the bend under a finger: from dark, -1, to thin, 1 (over 1: it left); the throw into the echo, 0..1 */
  /* (AG_PARTS, ATELIER Drums) a kit track's parts: GS_PARTS_ON a = the track; the others a = track | pad << 2, in
     the order of ag_engine.h's AGP_* */
  GS_PARTS_ON = 70, GS_PART_SOUND = 71, GS_PART_PAD = 72, GS_PART_PITCH = 73, GS_PART_DECAY = 74, GS_PART_TONE = 75,
  GS_PART_LEVEL = 76, GS_PART_ROLE = 77,
  /* (AG_GROOVE) the groove: its track, its style, a group's fader (a = the group), SWING, VARY, its lanes (a bit a pad) */
  GS_GV_TRACK = 80, GS_GV_STYLE = 81, GS_GV_DENS = 82, GS_GV_SWING = 83, GS_GV_VARY = 84, GS_GV_LANES = 85,
  /* (AG_TWO: the native apps) a track's second sound, beside its first */
  GS_TWO_PAN = 78,             /* GS_TWO_*: as GS_SOUND, GS_MACRO, GS_LEVEL and GS_PAN are for the first */
  GS_TWO = 86,                 /* a = the track, 1: the fingers play its second sound (with none there, its first). What is held and
                                  what the loop plays goes on as it began */
  GS_TWO_SOUND = 87,           /* -1: none, as it comes. PE_TRACK_OFF with track | 4 when it changes */
  GS_TWO_MACRO = 88, GS_TWO_LEVEL = 89,
  GS_NOW_SOUND = 94,           /* g_get only: the sound the fingers play now, the first or the second */
  GS_NOW_MACRO = 95,           /* a macro of that one, as GS_MACRO */
  GS_MIX_DB = 96,              /* (AG_HEADROOM: the native apps) so many dB the whole mix is kept under GS_HEADROOM's limit, 0..24 */
  GS_FX_TO = 97,               /* (AG_FX_TO: the native apps) whom the FX slot a works on: 0 everything, 1 .. 4 that player. One that
                                  is given to another rings out where it was */
  GS_SHAPE = 98,               /* (AG_SHAPE: the native apps) a = track | knob << 2 (ag_engine.h AGK_*), -1 .. 1, 0 as the sound was made */
  /* g_get only: what this build has */
  GS_SHAPE_HAS = 99,           /* a = sound | knob << 8: 1 turned down changes something, 2 turned up does */
  GS_N_VOICES = 90, GS_N_FX_SLOTS = 91, GS_N_GROOVE_STYLES = 92, GS_PE_LAST = 93
};

/* what a track has in each letter: a GS_* setting each (glue.c JAM_GS) */
enum { GJ_SOUND, GJ_MACRO, GJ_LEVEL = 4, GJ_PAN, GJ_OCT, GJ_CH, GJ_ARP = 15,
       GJ_TWO = 21, GJ_TWO_MACRO, GJ_TWO_LEVEL = 25, GJ_TWO_PAN,   /* (AG_TWO) its second sound there: -1 none */
       GJ_N = 27 };

/* ---- g_pad_info(i) ------------------------------------------------------------------------------------------- */
enum {
  GPAD_STATE, GPAD_VERSION, GPAD_HELD, GPAD_DOWN_N, GPAD_UP_N, GPAD_T_DOWN, GPAD_LINKED, GPAD_ANSWERS, GPAD_SIDE_N,
  GPAD_GOT_SLIDE_MODE, GPAD_GOT_MPE, GPAD_GOT_GRID, GPAD_SET_DONE, GPAD_SENT_N, GPAD_HEARD_N, GPAD_PACKETS,
  GPAD_RESENDS, GPAD_FAIL, GPAD_INFO_N
};

/* ---- the copy that plays (and, for the settings, the screens' copy too) -------------------------------------- */
#define GLUE_PLAY(X) \
  X(void, g_init, (float sr)) \
  X(float *, g_render, (int frames))                    /* a block (at most AG_BLOCK frames) -> its left channel */ \
  X(float *, g_out_l, (void)) \
  X(float *, g_out_r, (void)) \
  X(void, g_midi, (int s, int d1, int d2))              /* a keyboard: channel 1 keys, 2-16 fingers */ \
  X(void, g_midi_pad, (int s, int d1, int d2))          /* the pad or the screen: every channel a finger */ \
  X(void, g_post, (int ev, int a, int b))               /* a player's event (ag_play.h PE_*) */ \
  X(void, g_set, (int what, int a, float v)) \
  X(float, g_get, (int what, int a)) \
  X(int, g_snap_len, (void)) \
  X(float *, g_snap, (void))                            /* what plays now, for the screens */ \
  X(uint8_t *, g_keep_buf, (void)) \
  X(int, g_keep_cap, (void)) \
  X(int, g_keep_save, (void)) \
  X(int, g_keep_load, (int n))

/* ---- names, colours, the grid, chords and the arp: they only read (the screens' copy) ------------------------ */
#define GLUE_QUERY(X) \
  X(int, g_sound_count, (void)) \
  X(const char *, g_sound_name, (int s)) \
  X(int, g_sound_cat, (int s)) \
  X(const char *, g_cat_name, (int c)) \
  X(int, g_sound_is_kit, (int s)) \
  X(int, g_sound_mono, (int s)) \
  X(unsigned, g_sound_col, (int s, int i)) \
  X(const char *, g_sound_macro, (int s, int i)) \
  X(unsigned, g_kit_col, (int s, int pad)) \
  X(const char *, g_kit_pad, (int s, int pad)) \
  X(const char *, g_key_name, (int k)) \
  X(const char *, g_scale_name, (int s)) \
  X(int, g_scale_count, (void)) \
  X(int, g_scale_menu, (int i))                         /* the scale in place i of a menu: like with like */ \
  X(const char *, g_chord_type_name, (int i)) \
  X(const char *, g_chord_cplx_name, (int i)) \
  X(const char *, g_arp_pat_name, (int i)) \
  X(const char *, g_arp_preset_name, (int i)) \
  X(const char *, g_click_name, (int i)) \
  X(const char *, g_fx_name, (int k)) \
  X(const char *, g_fx_macro, (int k, int i)) \
  X(unsigned, g_fx_col, (int k, int i)) \
  X(int, g_fx_family, (int k)) \
  X(int, g_grid_n, (void)) \
  X(int, g_grid_note, (int track, int col, int row)) \
  X(int, g_in_scale, (int note)) \
  X(int, g_is_root, (int note)) \
  X(int, g_degree_chord, (int track, int d))            /* -> its notes; then g_degree_root and g_degree_ivs */ \
  X(int, g_degree_root, (void)) \
  X(unsigned, g_degree_ivs, (void)) \
  X(const char *, g_chord_name, (int root_pc, unsigned ivs, int n)) \
  X(const char *, g_numeral, (int d, unsigned ivs, int n)) \
  X(int, g_arp_layer, (int track, int layer))           /* -> it plays; then g_arp_steps, g_arp_hits, g_arp_len96 */ \
  X(int, g_arp_steps, (void)) \
  X(unsigned, g_arp_hits, (void)) \
  X(int, g_arp_len96, (void))

/* ---- (AG_PCM) a person's own sounds in slots; the track the screens' copy shows ------------------------------- */
#define GLUE_PCM_QUERY(X) \
  X(int, g_slots, (void)) \
  X(int, g_slot_zones, (void)) \
  X(int, g_builtin_count, (void))
#define GLUE_PCM(X) \
  X(void, g_pcm_clear, (int slot)) \
  X(void, g_view, (int track))

/* ---- (AG_GROOVE) ---------------------------------------------------------------------------------------------- */
#define GLUE_GROOVE(X) \
  X(const char *, g_groove_style_name, (int i))

/* ---- (AG_HUB, ADR-001) the groove's notes for a write (screens' copy); one written loop staged for the next block
   (play copy); the table and its users guard these with AG_HUB ------------------------------------------------ */
#define GLUE_HUB(X) \
  X(int, g_groove_notes, (int bars, glow_note *out, int cap)) \
  X(int, g_loop_stage, (const glow_note *notes, int n, int track, int slot, int bars, int flags))

/* ---- (AG_LOOP_SLOTS: the native apps) every slot's loop as bytes (ag_play.h agp_song_*), where g_render runs or while
   nothing does ---- */
#define GLUE_SLOTS(X) \
  X(unsigned, g_song_rev, (void)) \
  X(int, g_song_cap, (void)) \
  X(int, g_song_size, (void)) \
  X(int, g_song_read, (unsigned off, uint8_t *out, int n)) \
  X(int, g_song_load, (const uint8_t *in, int n))

/* ---- a ROLI Lightpad, driven from the screens' copy (main thread only) --------------------------------------- */
#define GLUE_PAD(X) \
  X(uint8_t *, g_pad_io, (void)) \
  X(uint32_t *, g_pad_words, (void)) \
  X(void, g_pad_link, (int on, unsigned ms)) \
  X(void, g_pad_rx, (int n, unsigned ms)) \
  X(int, g_pad_tick, (unsigned ms)) \
  X(void, g_pad_screen, (int n, int sweep)) \
  X(void, g_pad_colours, (unsigned root, unsigned scale, unsigned out)) \
  X(int, g_pad_info, (int i))

/* (AG_QUADS: the native apps) the pad as a screen of the host's own (ag_grid.h agrid_mode 1): it draws the 25 words as they
   are, and every touch comes to the host instead of playing. g_pad_touch: the next touch into out (1 down, 2 moved,
   3 up; its finger; x, y; z) -> 1, or 0 none */
#define GLUE_HOSTPAD(X) \
  X(void, g_pad_mode, (int screen)) \
  X(int, g_pad_touch, (int *out))

/* the functions themselves (a host that only wants the lists and the numbers defines GLUE_NO_DECL first) */
#define GLUE_DECL(r, n, p) r n p;
#ifndef GLUE_NO_DECL
GLUE_PLAY(GLUE_DECL)
GLUE_QUERY(GLUE_DECL)
GLUE_PAD(GLUE_DECL)
#ifdef AG_PCM
GLUE_PCM_QUERY(GLUE_DECL)
GLUE_PCM(GLUE_DECL)
#endif
#ifdef AG_GROOVE
GLUE_GROOVE(GLUE_DECL)
#endif
#ifdef AG_LOOP_SLOTS
GLUE_SLOTS(GLUE_DECL)
#endif
#ifdef AG_QUADS
GLUE_HOSTPAD(GLUE_DECL)
#endif
#if defined(__wasm__) && defined(AG_PCM)
/* a page writes a sound's tables into the scratch (wasm32's sizes) and its samples past g_heap_base; a native host
   hands ag_pcm_slot its own tables instead (ag_engine.h) */
unsigned g_heap_base(void);
unsigned char *g_scratch(void);
int g_scratch_len(void);
int g_pcm_slot(int slot, int nz, int ns, int pcm);
#endif
#endif

#endif
