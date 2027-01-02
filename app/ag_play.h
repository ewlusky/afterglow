/* AFTERGLOW for the FM-1 – the player: what a finger on the pad, a key of the FM-1 and a note from a keyboard mean.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * It knows no hardware. The app hands it MIDI as it comes in (agp_midi, agp_midi_pad) and what the panel's keys did
 * (agp_post), and it tells the sound engine what to play (ag_note_*). The pad and the keys play the selected track, as
 * NOISE's instrument; the pad's side button selects the next one.
 *
 * Who writes what: everything here runs in the audio interrupt (agp_block, then agp_midi, both before ag_block_begin),
 * but agp_post, which the app calls (its tick, and its main loop with the tick locked out). The main loop writes agp_set
 * and reads agp_st; every shared value is 32 bits wide and has one writer. */
#ifndef AG_PLAY_H
#define AG_PLAY_H
#include "ag_engine.h"

#define AGP_SCALES 19                                /* (ROLI's nineteen; what is kept of a player's keeps its number: new ones go at the end) */
#define AGP_CHROMATIC 9                              /* every note: no scale at all */
extern const char *const AGP_SCALE_NAME[AGP_SCALES];   /* the order ag_pad.c's apad_scale_id expects */
extern const uint8_t AGP_SCALE_MENU[AGP_SCALES];     /* the order a person reads them in: like with like, CHROMATIC last */
int   agp_scale_step(int scale, int d);              /* the scale d places on in that order (it stops at the ends) */
extern const char *const AGP_KEY_NAME[12];
#define AGP_KEYS 27

/* ---- Smart Chords and the arp: ROLI Studio's two note modules, a set each track (0.3) ----------------------------
 * In Studio's order: a touch becomes a chord (Smart Chords), the chord's notes go to the arp, the arp plays them.
 * Smart Chords: every note of the key gets the key's own chord on it (C minor: C plays C minor, D plays D diminished,
 * E-flat plays E-flat major ...), or every note one shape; COMPLEXITY from a fifth (two notes) to an eleventh, or the
 * strike picks; STRUM spreads the notes up or down; ADD BASS puts the root an octave under; AUTO INVERT turns each chord
 * to sit nearest the one before. The arp: Studio's three layers, each a Euclidean rhythm of its own (steps, hits, an
 * offset, a step length) playing the held notes in a pattern of its own, the second an octave down, the third an
 * octave up; ten presets read from Studio's own files. */
enum { AGC_SCALE, AGC_MAJOR, AGC_MINOR, AGC_DIM, AGC_M7B5, AGC_AUG, AGC_SUS2, AGC_SUS4, AGC_TYPES };
enum { AGC_FIFTH, AGC_TRIAD, AGC_SEVENTH, AGC_NINTH, AGC_ELEVENTH, AGC_DYNAMIC, AGC_CPLX };
enum { AGA_PRESET, AGA_UP, AGA_DOWN, AGA_UPDOWN, AGA_DOWNUP, AGA_UPUPDOWN, AGA_DOWNDOWNUP, AGA_PLAYED, AGA_RANDOM,
       AGA_PERMUTE, AGA_PATS };
#define AGA_PRESETS 10
#define AGA_LAYERS 3
#define AGC_SLIDE_MS 1200
#define AGC_STRUM_MS 120               /* STRUM at 100: this long from a note to the next */
extern const char *const AGC_TYPE_NAME[AGC_TYPES];
extern const char *const AGC_CPLX_NAME[AGC_CPLX];
extern const char *const AGA_PAT_NAME[AGA_PATS];
extern const char *const AGA_PRESET_NAME[AGA_PRESETS];
typedef struct {
  volatile int32_t on;                /* the track's touches become chords */
  volatile int32_t type;              /* AGC_*: SCALE = the key's own chord on each note (Studio's Smart Chords), or one shape */
  volatile int32_t cplx;              /* AGC_FIFTH .. AGC_ELEVENTH, or AGC_DYNAMIC: the strike picks (soft: a triad, hard: a ninth) */
  volatile int32_t strum;             /* -100..100: 0 all at once; right: up, low to high; left: down */
  volatile int32_t bass;              /* 1: the root an octave under the chord too */
  volatile int32_t invert;            /* 1: each chord turned to sit nearest the one before (voice leading); 2: FOUR VOICES,
                                         its root in the bass and three voices led as a choir's are */
  volatile int32_t slide;             /* 0..100: each chord slides in from the one before (0: it is just played); 100: the
                                         slowest, up to AGC_SLIDE_MS. Slower when the change is slow or the touch soft */
#ifdef AG_QUADS
  volatile int32_t lean;              /* (native) pressing into a chord adds its seventh, harder its ninth (ag_style.h) */
#endif
} agp_chords_t;
#ifdef AG_QUADS
/* (native, AG_QUADS) A chord's style (ag_style.h), as PE_STYLE has it and a loop keeps it: its colour | how far it is
   turned over << 4 (0 not at all, 1 a voice up, 2 a voice down, 3 two up, 4 two down, 5 three up, 6 three down) | how wide
   it stands << 7 (0 as it is, 1 a voice an octave down, 2 every other voice an octave up). 0: as it is played. */
enum { AGQ_PLAIN,
       AGQ_SWAP,                      /* major and minor change places (a diminished one: minor) */
       AGQ_AUG,
       AGQ_DOM7,
       AGQ_SUS7,                      /* a seventh with the fourth in the third's place */
       AGQ_SUS4, AGQ_SUS2,
       AGQ_MORE,                      /* the key's own next note on top: a seventh on a triad, a ninth on a seventh */
       AGQ_DIM, AGQ_COLOURS };        /* a colour the chord has already goes one further: no way does nothing */
#define AGQ_COLOUR_OF(st) ((st) & 15)
#define AGQ_TURN_OF(st) ((st) >> 4 & 7)
#define AGQ_WIDE_OF(st) ((st) >> 7 & 3)
#define AGQ_STYLE(colour, turn, wide) ((colour) | (turn) << 4 | (wide) << 7)
#endif
typedef struct {
  volatile int32_t on;
  volatile int32_t preset;            /* 0..AGA_PRESETS-1: the three layers' rhythms, steps and patterns */
  volatile int32_t pattern;           /* AGA_PRESET: each layer its own; else one pattern for all three */
  volatile int32_t density;           /* 0..100: 50 = the preset's hits; less thins them out, more fills the steps */
  volatile int32_t octaves;           /* 1..4: the held notes, then again an octave up, ... */
  volatile int32_t latch;             /* 1: the notes play on after the fingers let go, until new ones come */
  volatile int32_t lhits[AGA_LAYERS]; /* (0.7) the ARP screen: hits added to a layer (below 0: taken off), on top of DENSITY */
  volatile int32_t lturn[AGA_LAYERS]; /* (0.7) a layer's hits turned this many steps later (0..31) */
  volatile int32_t lmute;             /* (0.7) bit l: layer l is silent (it keeps its hits) */
} agp_arp_t;

/* ---- loops (0.4): a loop a track, on the tempo's bars (ag_loops.h) --------------------------------------------
 * REC lays the selected track's loop: the first one after a bar of clicks, closing at the bar line nearest the second
 * REC (one to eight bars: every later loop goes round in that many, or two, four or eight times as many); a track with
 * a loop gets a layer over it (an overdub) until REC again. A loop keeps the touches themselves (when a finger or a key
 * came down, how it glided, pressed and slid, when it let go), so it plays through Smart Chords and the arp as the
 * fingers did, and follows the TEMPO knob. PLAY plays or stops them all, from the top. */
enum { AGL_EMPTY, AGL_ARMED, AGL_REC, AGL_PLAY, AGL_DUB };   /* a track's loop: none; REC came, the count-in runs; its
                                        first take is being laid; it plays; a layer is being laid over it */
enum { AGL_CLICK_REC, AGL_CLICK_ON, AGL_CLICK_COUNT, AGL_CLICK_OFF, AGL_CLICKS };   /* the click: a bar before a recording
                                        and while one runs; whenever the loops play; only the bar before; never (then
                                        a recording starts at once) */
#define AGL_LAYERS 8                  /* layers a track: its first take and seven over it */
#define AGL_MAX_BARS 8                /* the first loop's longest: it closes by itself there */
#ifdef AG_LOOP_SLOTS
/* (native) each track keeps AGL_SLOTS loops and plays one of them at a time (PE_QUEUE: the next one comes in on a bar
   line). REC lays into the slot that plays. REC for another track while one is being laid hands over: the take closes
   as REC would close it (a first take on its bar, a layer on the next bar line) and the other track's begins there. */
#define AGL_SLOTS 12
#include "ag_letters.h"
#endif
extern const char *const AGL_CLICK_NAME[AGL_CLICKS];

#ifdef AG_GROOVE
/* (the iPad's ATELIER Drums: ag_groove.h) a drummer for a kit track, on the loops' clock: a style's two bars of weights,
   four faders for how busy each group is, its lanes (the pads it plays), SWING, VARY, and FILL (PE_FILL) */
enum { AGG_KICK, AGG_SNARE, AGG_HATS, AGG_PERC, AGG_GROUPS };
#define AGG_STYLES 5
extern const char *const AGG_STYLE_NAME[AGG_STYLES];
typedef struct {
  volatile int32_t track;             /* the track it plays (a kit with its parts on: ag_engine.h AG_PARTS) */
  volatile int32_t style;             /* 0..AGG_STYLES-1 */
  volatile float dens[AGG_GROUPS];    /* how busy each group is, 0 (silent) .. 1 */
  volatile float swing;               /* 0 straight .. 1 every second sixteenth half a step late (a dotted feel) */
  volatile float vary;                /* 0 every bar alike .. 1 the bars of its four-bar phrase differ the most */
  volatile uint32_t lanes;            /* bit p: pad p plays in the groove */
} agp_groove_t;
void agp_groove_defaults(void);       /* (agp_set.gv as it comes: BREAK, the faders part way, every lane in) */
#endif

/* ---- what the main loop sets (it alone writes these) --------------------------------------------------------- */
typedef struct {
  volatile int32_t key_press;         /* 1: a key's own pressure counts (the FM-1's keys feel it) */
  volatile int32_t octave;            /* the keys' octave, -2..2 */
  volatile int32_t mpe;               /* 0 AUTO (MIDI channel 1 = a keyboard, 2-16 = the pad), 1 every channel is the pad, 2 none is */
  volatile int32_t bend;              /* what a full pitch bend means: 0 AUTO (48, or what the pad says), 1..5 = 2 12 24 48 96 semitones */
  volatile int32_t slide_abs;         /* slide: 0 from where the finger landed, 1 from the middle of the pad */
  volatile int32_t key, scale, grid_oct;   /* 0..11, 0..AGP_SCALES-1, -2..2 (the pad's lowest row) */
  volatile int32_t pad_link;          /* 1: a ROLI pad is linked and AFTERGLOW set it up: every channel it sends on is a finger */
  volatile int32_t pad_notes;         /* the 5 x 5: 0 every note, the scale lit (NOISE); 1 only the scale's notes */
  volatile int32_t slide_rel;         /* 1: the pad measures slide from where the finger landed (64 there) */
  volatile int32_t tr_oct[AG_TRACKS]; /* each track's octave, -2..2 */
  agp_chords_t ch[AG_TRACKS];         /* (0.3) each track's Smart Chords */
  agp_arp_t arp[AG_TRACKS];           /* (0.3) and its arp */
  volatile int32_t click;             /* (0.4) the loops' click: AGL_CLICK_* */
#ifdef AG_LOOP_SLOTS
  volatile int32_t lp_full;           /* (native) 1: the loops as the apps have them. A new loop's first beat is heard the first
                                         time round, a touch held all the way round sounds all the way round, what is down
                                         in a loop goes on when its sound changes, and the loops go with the key (not a
                                         kit's). 2: the same, but a key that comes now moves nothing: it is that of the
                                         song whose loops were just put in. 0: as the pages' loops do */
#ifdef AG_TWO
  volatile int32_t two[4];            /* (native) 1: the fingers play the track's second sound (ag_engine.h ag_params two) */
#endif
  volatile int32_t lp_letters;        /* (native) 1: the columns of loops are letters, each loop has its own length, and there is
                                         an arrangement (ag_letters.h) */
#endif
#ifdef AG_GROOVE
  agp_groove_t gv;                    /* (the iPad's ATELIER Drums) the groove */
#endif
} agp_set_t;
extern agp_set_t agp_set;

/* ---- the panel, main loop -> player ----------------------------------------------------------------------------- */
enum { PE_KEY = 1,                    /* a = key 0..26 (0 = F3), b = velocity 1..127, 0 = let go */
       PE_KPRESS,                     /* a = key, b = how much harder than it rests, 0..127 */
       PE_SELECT,                     /* a = the track to select, 0..3 */
       PE_LINK_LOST,                  /* the pad or the keyboard went away: let its notes go */
       PE_SIDE,                       /* the pad's side button: the next track (NOISE's next instrument) */
       PE_SUSTAIN,                    /* a = 1: notes ring on after the finger or the key lets go; 0: they all let go now */
       PE_TRACK_OFF,                  /* a = track: its notes let go (its sound changed; a | 4: its second one) */
       PE_DEMO,                       /* a = 1: the selected track plays a phrase of its own, round and round (PLAY: what a
                                         sound is, heard without a pad); 0: it stops */
       PE_FX,                         /* a = an FX slot 0..6 (ag_fx.h), b = 1 touched, 0 let go */
       PE_REC,                        /* (0.4) REC: a = the selected track. A recording or a count-in under way: it closes (or
                                         is called off); else track a's loop is laid, or a layer over it. (native,
                                         AG_LOOP_SLOTS) b = the bars a first take closes on by itself (0: when REC comes
                                         again); b = 128 + bars: the take under way, or counted in, closes on those
                                         instead (128: on none), and nothing else happens */
       PE_UNDO,                       /* a = track: the layer being laid is called off, or the last one taken off */
       PE_CLEAR,                      /* a = track: its loop goes */
       PE_CLEAR_ALL,                  /* every loop goes */
       PE_TRANSPORT,                  /* a = 1: the loops play from the top; 0: they stop */
       PE_BTN_REC,                    /* (0.4) the REC button (read in the tick): a = 1 down, 0 up; b = 1 FX is held. Tapped:
                                         record, close, a layer; held a second: the last layer off; FX + REC: the selected
                                         track's loop goes */
       PE_BTN_PLAY,                   /* the PLAY button: a = 1 down, 0 up; b = FX held. The phrase stops, else the loops stop
                                         or play from the top, and with no loop the phrase plays; FX + PLAY twice within
                                         2.5 s: every loop goes */
       PE_PANIC,                      /* everything stops, now */
       /* (0.6) the pad's CHORDS screen (the app reads the fingers): a finger is a touch of its own, on the selected track,
          laid into a loop like any other */
       PE_SCR_ON,                     /* a = the finger (0..15) | what it plays << 4: 1 one note (a string of the strip), 2 the
                                         note's triad, 3 its seventh, 4 its ninth (whether SEQ is on or not); b = the note |
                                         the strike (0..255) << 7. A finger that plays a string while it holds others: each
                                         rings on, the oldest past six lets go */
       PE_SCR_EXPR,                   /* the finger moves: a = the finger, b = its pressure (0..255) | its slide << 8 (0..255,
                                         128 none; a string takes the pressure alone) */
       PE_SCR_OFF,                    /* the finger lets go: a = the finger, b = how fast (0..255); with strings still to come,
                                         they are plucked first and all let go a gap after the last */
       PE_SCR_GAP,                    /* the strings that follow for finger a (one report's): b ms apart (1..30), each after the
                                         one before (a strum, not a block chord, however often the pad reports) */
       PE_GROOVE,                     /* (the iPad's, AG_GROOVE) a = 1: the groove plays (the clock starts, or it joins the
                                         clock that runs); 0: it stops (and the clock, if no loop plays) */
       PE_FILL,                       /* a = 1: the groove's snares and toms play a fill while it is held; 0: let go (the
                                         next bar opens with a crash) */
#ifdef AG_LOOP_SLOTS
       PE_QUEUE,                      /* (native, AG_LOOP_SLOTS) a = track, b = one of its slots (0 .. AGL_SLOTS - 1): that
                                         slot plays from the next bar line, from its own first bar (an empty one: the track
                                         goes quiet there, ready for a take); the clock stopped: at once. b = the slot
                                         that plays, or none (255): no switch waits. b = 128 + a slot: the same, but
                                         the slot already queued asked again calls the switch off (a tap, judged in the
                                         order the asks come) */
       PE_QUEUE_SET,                  /* a = a slot: the same on every track whose slot a holds a loop, on one bar line
                                         (a track whose slot a is empty plays on) */
       PE_KEEP,                       /* "Keep that": a = track, b = bars (0: as many as the phrase takes): what was just
                                         played on it, not laid by REC, becomes a loop in its next free slot (ag_loops.h
                                         kp_keep); UNDO takes it back */
       PE_CLEAR_SLOT,                 /* a = track, b = one of its slots: that slot's loop goes, whether it plays or waits */
       PE_STEP,                       /* a = 0: the last change to the loops is undone, whatever it was and on whichever
                                         track (a loop or a layer laid or kept goes, one cleared or taken off comes back);
                                         what is being laid is called off first. a = 1: the last one undone is done again */
       PE_STAY,                       /* right after a "Keep that" that set the tempo (lp_was): the tempo there was before
                                         comes back, and the loop is fitted to its bars */
#ifdef AG_PUNCH
       PE_PUNCH,                      /* a = a punch-in (ag_engine.h, 0 .. 15), b = 0: its finger left; else 1 + how far it
                                         leans in, 0 .. 1000 */
#endif
#ifdef AG_QUADS
       PE_STYLE,                      /* (native, AG_QUADS) a = track, b = AGQ_STYLE: every chord held there, and the ones
                                         to come, in that style */
       PE_RING,                       /* a = track, b = 1: its chords ring on until the next one; 0: they let go */
       PE_PLUCK,                      /* a = a finger (0..15) | track << 4, b = a string (0..15) | the strike (0..255) << 7:
                                         that string of the last chord played there, as PE_SCR_ON's strings (PE_SCR_GAP,
                                         PE_SCR_EXPR and PE_SCR_OFF go for it too) */
#endif
       PE_LOOPS,                      /* (native) the letters and the arrangement: a = AGLT_*, b (ag_letters.h) */
       PE_END_, PE_LAST = PE_END_ - 1 };
#else
       PE_LAST = PE_FILL };
#endif
void agp_post(int ev, int a, int b);  /* the app's 1 kHz tick, or the main loop with the tick locked out (a: 0..255,
                                         b: 0..65535) */

#ifdef AG_HUB
/* (AG_HUB, ADR-001) the module hub's native additions. The generated numbers (PE_HUB 224, PE_MOD, PE_MOD_REST,
   PE_WRITE, AGM_*) live in app/glow_hub.gen.h, made by apple/tools/hubgen.py. */
#include "glow_hub.gen.h"
_Static_assert(PE_LAST < PE_HUB, "hub events are past the player's");
#ifndef GLOW_NOTE_T
#define GLOW_NOTE_T
#ifndef GLOW_LOOP_MAX_NOTES
#define GLOW_LOOP_MAX_NOTES 256
#endif
typedef struct glow_note { uint32_t on, len; uint8_t note, vel, pad, flags; } glow_note;
#endif
/* the groove's notes for `bars` bars from its top, as this copy's settings make them (the screens' copy); n notes,
   or -1 bars out of range, -2 cap too small (the count wanted is the return of a call with out = 0) */
int  agp_groove_notes(int bars, glow_note *out, int cap);
/* stage one written loop for the next block (the play copy, audio thread, before agp_block); 1 taken, 0 no room */
int  agp_loop_stage(const glow_note *notes, int n, int track, int slot, int bars, int flags);
#endif

/* ---- for the screen (the player writes) ------------------------------------------------------------------------- */
enum { TM_STRIKE, TM_PRESS, TM_GLIDE, TM_SLIDE, TM_LIFT, TM_COUNT };
enum { SAY_NONE, SAY_SIDE, SAY_SUSTAIN,
       /* (0.4) the loops: the argument is the track, and (SAY_LOOP, SAY_CLOSES, SAY_LAYER) a count times 16 */
       SAY_ARMED, SAY_REC, SAY_CLOSES, SAY_LOOP, SAY_LAYER, SAY_LAYER_DONE, SAY_UNDONE, SAY_NOTHING_OFF, SAY_CANCELLED,
       SAY_CLEARED, SAY_ALL_CLEARED, SAY_FULL, SAY_LAYERS_FULL, SAY_PLAY, SAY_STOP, SAY_EMPTY, SAY_NOTHING_LAID,
       SAY_CLEAR_ASK, SAY_PHRASE, SAY_NO_LOOPS,
#ifdef AG_LOOP_SLOTS
       SAY_KEPT,                      /* (native) "Keep that": the argument is the track | its slot << 4 | its bars << 8 | the
                                         tempo it was played at << 16 (0: the tempo is as it was) */
       SAY_SLOTS_FULL,                /* (native) every slot of the track holds a loop: nothing kept */
       SAY_STEP,                      /* (native) PE_STEP: the track | the slot << 4 | 1 << 8 done again (else undone) |
                                         1 << 9 it came back (else it went) | 1 << 10 a whole loop (else a layer) |
                                         1 << 11 several at once */
#ifdef AG_HUB
       SAY_WRITTEN,                   /* (AG_HUB) a written loop: the argument is the track | its slot << 4 | its bars << 8 */
#endif
#endif
       SAY_COUNT };
typedef struct {
  volatile int32_t sel;               /* the selected track */
  volatile int32_t bend_st;           /* semitones a full bend means now */
  volatile int32_t say, say_arg;      /* SAY_*, and its argument */
  volatile uint32_t say_n;            /* counts the messages: a change is a new one */
  volatile uint32_t midi_n, surf_n;   /* MIDI messages in, and those of them that were fingers */
  volatile uint32_t mpe_seen;         /* bit c: a finger played on MIDI channel c + 1 */
  volatile int32_t fingers;           /* fingers on the pad now */
  volatile int32_t sustain;           /* notes ring on (the sustain pedal) */
  volatile float tm[TM_COUNT];        /* the last touch: strike, press, glide (semitones), slide, lift */
  volatile uint32_t notes_n;          /* notes started (a test can count them) */
  volatile int32_t demo;              /* the phrase plays */
  /* (0.3) the last chord heard: its track, its root note (-1: none yet), the key's degree it stands on (0..6; -1: not a
     note of the key, or a shape), its intervals from the root (5 bits each, the first in the low bits) and how many,
     the bass under it, and a count (a new chord: the picture flashes) */
  volatile int32_t ch_track, ch_root, ch_deg, ch_m, ch_bass;
  volatile uint32_t ch_ivs, ch_n;
  volatile uint32_t arp_run;          /* bit t: track t's arp plays */
  volatile int32_t arp_pos[AG_TRACKS][AGA_LAYERS];   /* each layer's step now */
  volatile int32_t arp_held[AG_TRACKS];              /* the notes it plays from (held or latched) */
  volatile uint32_t arp_n;            /* notes the arps played */
  /* (0.4) the loops: the clock runs; beats of the count-in still to go (0: none); where the loops are: the bar (from 1,
     counted from the top of the longest loop going round, or from the take's start while the first one is laid) and the
     beat (1..4); each track's loop (AGL_*), its bars, its layers and how far round it is (0..255); the track being laid
     (-1: none) and, for its first take, the bar it closes on (0: open); loop memory used (0..100) */
  volatile int32_t tp_run, tp_count, tp_bar, tp_beat;
  volatile int32_t lp_st[AG_TRACKS], lp_bars[AG_TRACKS], lp_layers[AG_TRACKS], lp_pos[AG_TRACKS];
  volatile int32_t lp_rec, lp_target, lp_mem, lp_any;
  volatile uint32_t lp_notes;         /* notes the loops played (a test counts them) */
#ifdef AG_LOOP_SLOTS
  /* (native) each track's slots: the one that plays, the one queued (-1: none) and each one's bars (0: empty); beats
     to the bar line where what is queued comes in (-1: nothing queued, or the clock stopped); the first loop's bars
     (M: every loop goes round in M, 2M, 4M or 8M); the bars a first take being laid closes on (if REC came now, or as
     REC set them; 0: none laid); the track whose take begins when the one being laid closes (-1: none) */
  volatile int32_t lp_slot[AG_TRACKS], lp_queued[AG_TRACKS], lp_sbars[AG_TRACKS][AGL_SLOTS];
  volatile float lp_switch;
  volatile int32_t lp_m, lp_take, lp_next;
  /* (native) there is something to undo, and to do again (PE_STEP); the tempo the player set by itself last ("Keep that",
     or its undoing) and how often it has: the screens take it over; the tempo there was before the last keep, while
     PE_STAY can bring it back (0: it cannot) */
  volatile int32_t lp_undo, lp_redo;
  volatile float lp_bpm, lp_was;
  volatile uint32_t lp_bpm_n;
#endif
#ifdef AG_GROOVE
  volatile int32_t gv_run, gv_step, gv_bar, gv_fill;   /* the groove plays; its step (0..31, two bars of sixteenths),
                                         the bars it has played, a fill is held */
  volatile uint32_t gv_hits;          /* the notes it played */
#endif
} agp_state_t;
extern agp_state_t agp_st;

/* ---- the block (audio interrupt) -------------------------------------------------------------------------------- */
void agp_init(float sr);
void agp_block(int frames);           /* first: the panel's events */
void agp_midi(int status, int d1, int d2);       /* then every MIDI message that came in (status with its channel) */
void agp_midi_pad(int status, int d1, int d2);   /* the same for a message from the linked pad: every channel a finger */
/* what the pad should show now (the main loop reads it for ag_pad.c): its grid (4 or 5 pads a side), hide mode, and
   the key and octave its lowest note comes from (a kit: 0 and 0, so that the 4 x 4 starts at its first drum, C1) */
void agp_pad_wants(int32_t *grid, int32_t *hide, int32_t *key, int32_t *oct);

/* ---- the grid, for the picture and the pad's colours (they only read) ----------------------------------------- */
int   agp_grid_n(void);                                   /* pads a side: 5 or 4 (a kit) */
#ifdef AG_PCM
void  agp_view(int track);                               /* (the iPad page's copy that never plays) the track its
                                                           grid shows: the selected one, as PE_SELECT makes it */
#endif
int   agp_grid_note(int track, int col, int row);         /* the note a pad plays (row 0 = the bottom one) */
void  agp_note_pos(int track, int note, float pitch, float *u, float *v);   /* where a sounding note sits, in pads */
int   agp_in_scale(int note);
int   agp_is_root(int note);
int   agp_key_note(int key);                              /* the note a key of the FM-1 plays now */

/* ---- chords and the arp, for the screen (they only read) ------------------------------------------------------ */
/* a layer of track t's arp as its preset and DENSITY make it: its steps, its hits (bit i: step i), its transposition and
   its step's length in 96ths of a beat; -> 1 when it plays at all */
int   agp_arp_layer(int track, int layer, int32_t *steps, uint32_t *hits, int32_t *transpose, int32_t *len96);
int   agp_arp_pattern(int track, int layer);              /* the pattern a layer walks (PRESET: the preset's own) */
/* (0.7) the ARP screen's playhead: the step layer l of track t is on now and how many of the clock's ticks into it
   (96 a beat); -> -1 when track t's arp is not playing */
int   agp_arp_now(int track, int layer, int32_t *into);
/* the chord that degree d (0..6) of the key gets on track t (Smart Chords; a shape: the shape on that degree's note;
   DYNAMIC shown as a seventh): its root's pitch class and its intervals from the root (5 bits each, the first in the low
   bits); -> how many notes, 0 when the scale has no such degree */
int   agp_degree_chord(int track, int d, int32_t *root_pc, uint32_t *ivs);
/* a chord's name from its root's pitch class and its intervals ("C", "Fm7", "Bbmaj9", "Bdim", "Gsus4", "A5"), spelt
   with flats in a key that has them (C minor: Eb, Ab, Bb): out holds 16 */
void  agp_chord_name(int root_pc, uint32_t ivs, int n, char *out);
/* a degree's numeral as the chord on it is (I, ii, vii o, III+): out holds 8 */
void  agp_numeral(int d, uint32_t ivs, int n, char *out);
/* (0.6) the CHORDS screen: column d (0..6, a degree of the scale the key's chords come from; CHROMATIC: the major scale's) as cx (2
   triad, 3 seventh, 4 ninth) plays it on track t: the note a finger there plays (from the pad's lowest C of the key, in
   the track's octave) and the chord's intervals; -> how many notes, 0 on a kit */
int   agp_scr_chord(int track, int d, int cx, int32_t *note, uint32_t *ivs);
/* its strip's strings: the tones of the last chord heard on any track (none yet: the key's first triad) from the key's
   note an octave over the chords' up two octaves, low to high; -> how many (at most max), 0 on a kit */
int   agp_strings(int track, int32_t *notes, int max);

/* ---- (0.9) the loops kept: as bytes, through a power-off (the FM-1's flash, SAVE held) or a page that reloads (the
   iPad's storage). Only closed loops: nothing while a take or a layer is being laid or a count-in runs. The image is
   versioned ("AGLK" 1, ag_loops.h has its layout); one loaded replaces every loop, and they come back stopped (PLAY
   plays them from the top). The caller holds the audio off (the FM-1: plat_lock; the iPad: inside the worklet) ---- */
int   agp_keep_size(void);                                /* the image's bytes; 0: no loop; -1: one is being laid */
int   agp_keep_read(uint32_t off, void *dst, int n);      /* its bytes from off: how many (fewer at its end, 0 past it) */
int   agp_keep_save(uint8_t *out, int cap);               /* the whole image: its size, 0 no loop, -1 being laid, -2
                                                             cap too small */
int   agp_keep_load(const uint8_t *in, int n);            /* the loops from an image, in place of any: 1 done; 0 not an
                                                             image of ours, or a damaged one (then no loop at all) */
typedef int (*agp_keep_get)(void *ctx, uint32_t off, void *dst, uint32_t n);   /* the image's bytes: 0 = read */
int   agp_keep_load_from(agp_keep_get get, void *ctx, uint32_t n);   /* the same, read through get (the FM-1's flash
                                                             keeps it in pieces) */
#ifdef AG_LOOP_SLOTS
/* (native) the song: every loop of every slot, and the slot each track is at, as bytes (version 2, ag_loops.h has its
   layout). An app keeps it when it closes. Unlike agp_keep_* it can be asked for at any time: what is being laid is left
   out until it closes. All of it runs where agp_block does, or while nothing does. */
uint32_t agp_song_rev(void);                              /* goes up with every change to the song: the same number, the
                                                             same bytes */
int   agp_song_cap(void);                                 /* the most bytes a song can have */
int   agp_song_size(void);                                /* the bytes this one has (never 0: no loop is a song too) */
int   agp_song_read(uint32_t off, void *dst, int n);      /* its bytes from off: how many (fewer at its end, 0 past it) */
int   agp_song_load(const uint8_t *in, int n);            /* the loops from a song, or from an image of agp_keep_* (its
                                                             loops into the first slots), in place of any; stopped. 1
                                                             done; 0 not one of ours, or damaged: then no loop at all */
#endif

#endif
