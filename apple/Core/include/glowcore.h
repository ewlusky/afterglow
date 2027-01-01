/* GlowCore – AFTERGLOW's engine for a native host: the iPhone and iPad apps (apple/).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * The engine is the one the FM-1 and the iPad pages play (app/ and ipad/core/glue.c), compiled as it is. This layer is
 * what a native host needs around it, in plain C with no Apple header, so that all of it is built and tested on Linux
 * too (test/):
 *   - two copies of the engine, as a page has them: one that plays, on the audio thread, and one the screens read
 *     names, colours, chords and grid notes from. A setting goes to both; nothing of the engine is shared by threads.
 *     An engine may have more screens' copies than one (glow_open_views): each shows a track of its own, as a stage
 *     with a Lightpad either side of a keyboard needs, every one with its own instrument on it;
 *   - queues that carry notes and settings to the audio thread without a lock or an allocation there;
 *   - blocks of any length from an engine that always makes 32 frames at a time, so the sound and the timing are the
 *     same whatever buffer the host asks for;
 *   - a picture of what plays (glue.c's snapshot), handed to the screens without a lock;
 *   - a person's own sounds (samples) put into the engine's slots, and taken out again, while it plays;
 *   - an engine that opens exactly as the program first found it, every time.
 *
 * Who may call what:
 *   the screens' thread  glow_open, glow_open_views, glow_reopen, glow_close, glow_set, glow_get, glow_view,
 *                        glow_view_at, glow_names_of, glow_snapshot, glow_idle, glow_pump, glow_put, glow_clear,
 *                        glow_slot, glow_slot_bytes, glow_sounds_bytes, glow_source, glow_source_track,
 *                        glow_source_channels, glow_source_drive, glow_source_link, glow_waits_reset, glow_song_put,
 *                        glow_song_ask, glow_song_take, glow_song_waits, glow_heard, and glow_midi / glow_post on
 *                        GLOW_PORT_SCREEN
 *   any one thread       glow_sound_new .. glow_sound_free on a sound that no engine has yet (the thread that decodes)
 *   a port's thread      glow_midi and glow_post on that port: one thread at a time on a port (Core MIDI's thread on
 *                        GLOW_PORT_MIDI, say), never the audio thread
 *   the audio thread     glow_render_midi and glow_render
 *   a sound file's       glow_heard_read
 *   any thread           glow_stats_read, glow_waits_read, glow_played, glow_engines, glow_sample_rate, glow_quantum,
 *                        glow_snap_len, glow_song_changes, glow_song_loops */
#ifndef GLOWCORE_H
#define GLOWCORE_H
#include <stdint.h>
#include <stddef.h>

/* glue.h: the numbers glow_set takes (GS_*) and the lists of the engine's functions; not the functions themselves,
   which a native program reaches only through a glow */
#ifndef GLUE_NO_DECL
#define GLUE_NO_DECL
#endif
#include "glue.h"

#ifdef __cplusplus
extern "C" {
#endif

/* (for Swift: no pointer here is ever null but where GLOW_NULLABLE says so) */
#if defined(__clang__)
#pragma clang assume_nonnull begin
#define GLOW_NULLABLE _Nullable
#define GLOW_NONNULL _Nonnull
#else
#define GLOW_NULLABLE
#define GLOW_NONNULL
#endif
#define GLOW_FIELD(r, n, p) r (*n) p;

typedef struct glow glow;

/* ---- opening ------------------------------------------------------------------------------------------------- */
typedef struct glow_config {
  float sample_rate;                   /* Hz: 8000 .. 192000 */
  int32_t quantum;                     /* frames the engine makes at a time: 0 for the usual 32; else a multiple of 32,
                                          at most 256 (a test compares 128 with a page's blocks) */
  int32_t snap_frames;                 /* a new picture for the screens every so many frames: 0 for 384 (125 a second
                                          at 48 kHz) */
} glow_config;

int glow_engines(void);                /* the engines this build holds: so many may be open at once */
/* An engine, silent, with AFTERGLOW's settings as it starts: 0 when every engine is open or the config is not sane.
   Opened again after a close it is the same engine to the last bit (test/: restart). */
glow *GLOW_NULLABLE glow_open(const glow_config *cfg);
/* The same with so many screens' copies, 1 .. GLOW_VIEWS (glow_open: one). Each is a view: it shows a track of its own
   (glow_view_at) and a Lightpad's driver may live in it (glow_roli.h), so that two Lightpads show two tracks' grids at
   once. A view more costs one more copy of the build's (an engine of v views takes 1 + v of its 2 * glow_engines()):
   0 when so many are not free. Settings and sounds go to every view. */
#define GLOW_VIEWS 4
/* Both apps start their engine with GS_PRESS at this (GlowHost.leansIn), and the pictures of the sounds are made so
   (glow_picture.c): the built-in sounds that hardly answered to pressing answer to a finger that leans in. 0 here takes
   it back everywhere. */
#define GLOW_APPS_PRESS 1
/* How many dB an app keeps its whole mix under the output's limit (GS_MIX_DB), so that four players have room beside each other:
   Cacophony's. Atelier's engine starts without (0) until it is judged there. Less than 7, and the limit works on every chord;
   more than 9, and the mix only gets quieter (test/mixtest.c). */
#define GLOW_APPS_MIX_DB 8
glow *GLOW_NULLABLE glow_open_views(const glow_config *cfg, int views);
int glow_views(const glow *g);
/* The same engine at another rate, where it is: everyone who holds g holds it still. It starts again as glow_open
   gives it (its settings, its loops, its sources' tracks and what waited in its queues are gone, a song on its way in
   or out with them), but each slot keeps
   the sound last put there and it has the views it had. Only while nothing renders and no other thread sends: a host that changes an Audio Unit's rate before its
   render resources are allocated. 1; or 0 for a config that is not sane, and g is as it was. */
int glow_reopen(glow *g, const glow_config *cfg);
void glow_close(glow *GLOW_NULLABLE g);   /* the audio thread has stopped calling glow_render before this */
float glow_sample_rate(const glow *g);
int glow_quantum(const glow *g);
float glow_rate(const glow *g);          /* the rate it was opened at (any thread, while it is open) */

/* ---- settings: the screens' thread ----------------------------------------------------------------------------
   glue.h's GS_*. The screens' copy has the value at once; the copy that plays gets it before its next 32 frames, in
   the order the settings and the screen's notes were given. */
void glow_set(glow *g, int what, int a, float v);
float glow_get(const glow *g, int what, int a);
void glow_view(glow *g, int track);      /* the track the screens' grid shows (after a PE_SELECT) */
void glow_view_at(glow *g, int view, int track);   /* the track another view shows (glow_view: view 0) */

/* What the screens may ask: names, colours, the grid's notes, chords, the arp (glue.h's lists). They read the screens'
   copy, on the screens' thread. A name is the engine's own string: copy it before the next glow_set. */
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wnullability-completeness"   /* (the lists' own pointers: a name is never null) */
#endif
typedef struct glow_names {
  GLUE_QUERY(GLOW_FIELD)
  GLUE_GROOVE(GLOW_FIELD)
  GLUE_PCM_QUERY(GLOW_FIELD)
} glow_names;
#if defined(__clang__)
#pragma clang diagnostic pop
#endif
const glow_names *glow_names_of(const glow *g);

/* ---- the module hub (AG_HUB, ADR-001): written loops and the groove's twin -------------------------------------
   glow_note (glue.h): on and len in the loops' clock units (U_BEAT; a sixteenth is U_BEAT/4), note 0..127, vel the
   8-bit strike (0..255), pad the groove pad (0..15). */
#define GLOW_LOOP_HANDOVER 1            /* flags: the groove on that track gives the block to the loop (live slot, clock on) */
/* What the groove on the screens' copy would play over `bars` bars from its top, as that copy's settings make it.
   n notes (at most cap), or -1 bad arguments, -2 cap too small (call again with out = 0 to ask how many). */
int glow_groove_notes(const glow *g, int bars, glow_note *GLOW_NULLABLE out, int cap);
/* The screens' thread: a written loop into slot `slot` of `track` at the next 32 frames, as one PE_STEP undo group.
   1 sent; 0 busy (four in flight) or no room; -1 bad arguments (bars: 1 .. 8, or 2, 4 or 8 times that). What became of it is the player's message (SAY_WRITTEN,
   SAY_SLOTS_FULL, SAY_FULL). */
int glow_loop_put(glow *g, int track, int slot, int bars, const glow_note *GLOW_NULLABLE notes, int n, int flags);

/* ---- notes and the player's events ------------------------------------------------------------------------------
   A port is one source: each has a queue of its own to the audio thread, and one thread at a time may send on it.
   when_ns: 0 plays at once (before the next 32 frames); else the time it should play, in nanoseconds on the clock
   glow_render's now_ns is on (a time already past plays at once, and so does one more than two seconds ahead: no
   event waits longer than that). A port's events play in the order they were sent.
   -> 1 queued; 0 the port's queue is full and the event is dropped (GLOW_PORT_SCREEN never drops: what does not fit
   waits on the screens' thread, and glow_pump or the next call sends it; a PE_MOD for no destination is refused with 0). */
enum { GLOW_PORT_SCREEN, GLOW_PORT_MIDI, GLOW_PORT_PAD, GLOW_PORT_AUX, GLOW_PORTS };
/* a MIDI message. pad 0: a keyboard (channel 1 keys, channels 2-16 fingers, as AFTERGLOW reads it); pad 1: a pad or
   the screen (every channel a finger) */
int glow_midi(glow *g, int port, uint64_t when_ns, int pad, int status, int d1, int d2);
/* The same from an instrument with a number of its own, src 1 .. GLOW_SOURCES - 1 (0: as glow_midi). Several may play at
   once: every MPE instrument counts its fingers from channel 2, and the engine keeps a finger's glide, press and slide
   by its channel, so two sources' fingers are kept on channels of their own here. The notes a source plays must all be
   sent on one port. */
#define GLOW_SOURCES 32
int glow_midi_from(glow *g, int port, int src, uint64_t when_ns, int pad, int status, int d1, int d2);
/* the screens' thread: a source went (here 0: the notes it holds let go, what still comes from it is passed over) or
   came (here 1). A number is there until it is said to have gone. */
void glow_source(glow *g, int src, int here);
/* The screens' thread: a source plays a track of its own, 0 .. 3, whichever track is selected: a keyboard with a Lightpad
   either side, each its own instrument. -1: the selected track again, as every source starts. It holds from the
   source's next note (the notes it holds stay where they are and let go as they should), in the order of the screen's
   settings and notes. Everything else of the engine is as it was: the selected track is still the one the screen's own
   notes and the player's events mean, and a loop takes what is played on its track. */
void glow_source_track(glow *g, int src, int track);
/* the same for some of its channels only, lo .. hi (1 .. 16): blocks that are snapped together come in as one source and
   are told apart by the channels each of them is given */
void glow_source_channels(glow *g, int src, int lo, int hi, int track);
/* The screens' thread (AG_HUB, ADR-001 D7): a source is a control for hardware. Its notes do not play; its bend, CC 74
   and pressure become the offsets of three destinations among AGM_* (app/glow_hub.gen.h: ax, ay, az; -1: that axis is
   not used; all three -1: the source plays its notes again). Ordered like glow_source_track. The offsets are 0 at
   rest (bend centre, CC 74 at 64, pressure 0); when the source lets go of its last finger, or goes (glow_source 0),
   all three rest. Offset 0 leaves the sound as it was. */
void glow_source_drive(glow *g, int src, int ax, int ay, int az);
/* one of the player's events (app/ag_play.h PE_*: a 0..255, b 0..65535) */
int glow_post(glow *g, int port, uint64_t when_ns, int ev, int a, int b);
void glow_pump(glow *g);                 /* the screens' thread: what waited goes to the queue */
int glow_idle(const glow *g);            /* 1: the audio thread has taken everything sent so far */

/* ---- a person's own sounds -------------------------------------------------------------------------------------
   The engine has slots for them (glow_names: g_slots of them, each of at most g_slot_zones zones and as many samples;
   slot k is the engine's sound g_builtin_count() + k). A sound is made first, on any thread (the one that decodes
   it): its record and its zones as the pages write them (app/ag_bank.h agb_sound, 184 bytes; agb_zone, 24 bytes each,
   a zone's sample counted from 0 in the sound), then each sample's 16-bit PCM, mono or stereo (left, right, ...), at
   its own rate. Then the screens' thread puts it in a slot: the screens' copy has its name, colours and zones at once,
   the copy that plays gets it before its next 32 frames, in the order of the settings (so a GS_SOUND after a glow_put
   finds the sound). The voices that played what the slot held stop there. Memory is freed on the screens' thread,
   never on the audio thread, and only when the audio thread has let go of it. */
typedef struct glow_sound glow_sound;
#define GLOW_SOUND_BYTES 184
#define GLOW_ZONE_BYTES 24
/* nz zones (1 or more) and ns samples (every one given below before glow_put): 0 when there is no memory for it */
glow_sound *GLOW_NULLABLE glow_sound_new(const uint8_t *sound, const uint8_t *zones, int nz, int ns);
/* a sound that is a synth voice, not samples (a pack's synthesis preset, read by glow_packs.h): its record as above
   and the oscillators' side (app/ag_bank.h agb_synth, 152 bytes). No zones, no samples, no memory to speak of: it is
   whole at once and goes to glow_put like any other. glow_sound_is_synth tells the two kinds apart. */
#define GLOW_SYNTH_BYTES 152
glow_sound *GLOW_NULLABLE glow_sound_synth(const uint8_t *sound, const uint8_t *synth);
int glow_sound_is_synth(const glow_sound *s);
/* sample i: memory for frames x ch values, the sound's own (freed with it), to fill before glow_put. rate in Hz;
   the loop is frames [ls, le), le = 0: none (a one-shot). 0: out of range, no memory, or the sample is given already */
int16_t *GLOW_NULLABLE glow_sound_sample(glow_sound *s, int i, uint32_t frames, uint32_t ch, uint32_t rate, uint32_t ls, uint32_t le);
/* sample i as memory the host keeps (a file it has mapped, say): it stays until on_free is called. 1, or 0 */
int glow_sound_sample_at(glow_sound *s, int i, const int16_t *p, uint32_t frames, uint32_t ch, uint32_t rate, uint32_t ls, uint32_t le);
/* fn(ctx) is called once, on the thread that frees the sound, after its last use */
void glow_sound_on_free(glow_sound *s, void (*GLOW_NULLABLE fn)(void *GLOW_NULLABLE ctx), void *GLOW_NULLABLE ctx);
/* its record given again, before glow_put (a gain that is known only once its samples are in): 1, or 0 once it is put */
int glow_sound_describe(glow_sound *s, const uint8_t *sound);
size_t glow_sound_bytes(const glow_sound *s);        /* its samples' bytes */
/* what a sound holds, for whoever made it (before glow_put: after it the sound is the engine's): its record, its
   zones (*nz of them), and sample i (0 when there is none) */
const uint8_t *glow_sound_record(const glow_sound *s);
const uint8_t *glow_sound_zones(const glow_sound *s, int *nz);
int glow_sound_samples(const glow_sound *s);
const int16_t *GLOW_NULLABLE glow_sound_pcm(const glow_sound *s, int i, uint32_t *frames, uint32_t *ch, uint32_t *rate, uint32_t *ls, uint32_t *le);
void glow_sound_free(glow_sound *GLOW_NULLABLE s);   /* one that was never given to glow_put */

/* The screens' thread. The sound into a slot: the engine has it from here and frees it, also when it is refused.
   1; 0 when the slot is none, the sound is not whole or not sane (a zone's sample that is not there, a loop past its
   sample's end ...), or too many sounds are on their way to an audio thread that is not running (64). After a 0 the
   slot holds what it held. */
int glow_put(glow *g, int slot, glow_sound *s);
int glow_clear(glow *g, int slot);       /* the slot empty (its voices stop): 1, or 0 as glow_put */
/* The same for an effect (glow_agm_prepare_effect) that no track has to stand for: place 0 .. GLOW_FX_PLACES - 1. Each player has a
   chain of GLOW_CHAIN of them, one after the other, and everything together has the last (GLOW_CHAIN * player + n; player 4:
   everything). It is in from the next block. GS_FX_OFF passes it by without a click: before it is exchanged or cleared, that. */
#define GLOW_CHAIN 4
#define GLOW_FX_PLACES 20
int glow_fx_put(glow *g, int place, glow_sound *s);
int glow_fx_clear(glow *g, int place);
int glow_fx_place(glow *g, int place);   /* GLOW_SLOT_EMPTY and on */
/* ---- cables: what moves a module's knobs besides a hand (glow_agm.h glow_agm_cable) ----------------------------------------------
   Everything a cable can come from is a lane, a number from -1 to 1 that the audio thread writes with every 32 frames:
     GLOW_LANE_OF(seat, n)     control output n of the module in that seat: a slot, or GLOW_SEAT_PLACE + a place for effects
     GLOW_LANE_PLAYER + 4 * player + 0 how loud it is, evened out; 1 its hardest finger; 2 its furthest slide, -1 .. 1; 3 how high it plays
                               (0 at the lowest C of a piano, 1 seven octaves up; it stays where the last note was)
     GLOW_LANE_HAND + 3 * hand + 0 how far across a pad that steers is pushed, -1 .. 1; 1 how far up; 2 how hard, 0 .. 1 (glow_steer.h).
                               The hands: each player's pad, then the pads that sit nowhere
     GLOW_LANE_WAVE + n        waves in time with the song, -1 .. 1: GLOW_WAVES lengths of a sine (1, 2, 4, 8, 16 and 32 beats), then as
                               many of a line that rises and falls back, then of a new place at random each time
   (the waves are made where the cable ends: glow_lane_at says 0 for them) */
#define GLOW_SOCKETS 8
#define GLOW_SEAT_PLACE 24
#define GLOW_SEATS (GLOW_SEAT_PLACE + GLOW_FX_PLACES)
#define GLOW_LANE_OF(seat, n) (GLOW_SOCKETS * (seat) + (n))
#define GLOW_LANE_PLAYER (GLOW_SOCKETS * GLOW_SEATS)
#define GLOW_LANE_HAND (GLOW_LANE_PLAYER + 16)
#define GLOW_HANDS 5
#define GLOW_LANES (GLOW_LANE_HAND + 3 * GLOW_HANDS)
#define GLOW_LANE_WAVE GLOW_LANES
#define GLOW_WAVES 6
#define GLOW_LANE_END (GLOW_LANE_WAVE + 3 * GLOW_WAVES)
enum { GLOW_LANE_PLAYER_AT = GLOW_LANE_PLAYER, GLOW_LANE_HAND_AT = GLOW_LANE_HAND, GLOW_LANE_WAVE_AT = GLOW_LANE_WAVE };   /* (for Swift, which cannot read a macro made of others) */
typedef struct glow_lanes glow_lanes;
glow_lanes *glow_lanes_of(glow *g);      /* the engine's own, as long as it is open, also when it is opened again */
float glow_lane_at(glow *g, int lane);   /* any thread: where it was just now, for a picture of it */

enum { GLOW_SLOT_EMPTY, GLOW_SLOT_COMING, GLOW_SLOT_PLAYS };   /* COMING: the audio thread has not taken it yet */
int glow_slot(glow *g, int slot);
size_t glow_slot_bytes(glow *g, int slot);   /* the samples' bytes of the sound last put there */
/* the samples' bytes of every sound the engine has and has not freed: what its slots hold, and what was taken out of
   one but the audio thread has not let go of yet (it does with its next frames; if it does not run, they stay) */
size_t glow_sounds_bytes(glow *g);

/* ---- the song: every loop of every slot, kept when an app closes ----------------------------------------------------
   As bytes (app/ag_play.h agp_song_*): what each loop holds and the slot each track is at. The sounds, the tempo and the
   key are settings and not in it: a loop keeps the touches, and plays them on whatever sound its track has.
   The audio thread owns the loops, so it is the one that copies them out: a piece with every 32 frames, for as long as
   nothing changes, and from the start again when something does. Nobody waits for anybody. What is being laid (a take, a
   layer) is not in the song until it closes; what closed before it is. */
/* how often the song has changed: another number than when a copy was made, another song than the copy's. It goes up
   with the frames after the change. Any thread. */
uint32_t glow_song_changes(const glow *g);
/* A copy is wanted. 1: it is on its way, also when one was already; 0: no memory, or a song put in has not been taken
   (a copy would be of the one before it). It comes only while something renders. */
int glow_song_ask(glow *g);
/* The copy that was asked for, once: its bytes, malloc'd and the caller's (free), and in *change the number it is of.
   *n 0: it has not come yet, or none was asked for. *n < 0: it is no song that glow_song_put would take, and the bytes
   are not given: whatever was kept before is better. (That cannot be; it is tried on the screens' copy each time.) */
uint8_t *GLOW_NULLABLE glow_song_take(glow *g, int *n, uint32_t *change);
/* A song into the engine in place of its loops, which come back stopped, in the order of the screen's settings and
   notes. An image of the FM-1's or a page's (agp_keep_*) goes too, into the first slots. The bytes are copied. 1;
   or nothing has changed. -1: not a song of ours, or a damaged one. 0: not now (another is on its way in or out, no
   memory). */
int glow_song_put(glow *g, const uint8_t *song, int n);
int glow_song_waits(glow *g);            /* 1: the audio thread has not taken what was put yet */
int glow_song_loops(const uint8_t *song, int n);   /* the loops in one, by its head alone: 0 .. 48, -1 not a song */

/* ---- all that is heard, for a sound file ------------------------------------------------------------------------------
   What glow_render gives the host, but for the loops' click: the player goes on hearing it, the file has none. While it is
   on, the frames wait for one reader, 2.7 seconds of them; what comes when there is no room is left out. */
/* on 1: from the next frames on (what an earlier turn left unread is gone); 0: no more. Screens' thread. 0: no memory. */
int glow_heard(glow *g, int on);
/* the next of them, as many as there are and cap allows. One thread at a time, after glow_heard was asked for them. */
int glow_heard_read(glow *g, float *l, float *r, int cap);

/* ---- the audio thread --------------------------------------------------------------------------------------- */
/* A MIDI message from the host's own event list (an Audio Unit's render events), offset frames into the block that
   the next glow_render makes. Call in the list's order, before that glow_render. */
void glow_render_midi(glow *g, int32_t offset, int pad, int status, int d1, int d2);
/* frames of sound (any number) into l and r, -1..1. now_ns: the time the block's first frame stands for, on the clock
   the events' when_ns are on; 0 when the host has no such clock (then every event plays at once). An event plays at
   the start of the 32 frames its time falls in: at most 31 frames early, and never before an earlier one of its port.
   No lock, no allocation, no system call. */
void glow_render(glow *g, float *l, float *r, int32_t frames, uint64_t now_ns);

/* ---- for the screens ----------------------------------------------------------------------------------------- */
int glow_snap_len(const glow *g);        /* floats in a picture (glue.c g_snap has its layout) */
/* the newest picture of what plays into out (cap floats): 1, or 0 when there is none newer than the last one read */
int glow_snapshot(glow *g, float *out, int cap);

typedef struct glow_stats {
  uint64_t frames;                     /* frames the engine has made */
  uint64_t blocks;                     /* glow_render calls */
  uint64_t events;                     /* events played, of every port and the host's list */
  uint64_t dropped;                    /* events a full queue refused (never the screen's) */
  uint64_t waited;                     /* events of the screen that had to wait for room */
  uint64_t quiet;                      /* frames given to the host since the last one that could be heard (over -80 dB
                                          of full scale): how long the sound has been silent */
  uint32_t longest;                    /* the most frames one glow_render was asked for */
  uint32_t snaps;                      /* pictures published */
} glow_stats;
void glow_stats_read(const glow *g, glow_stats *out);

/* ---- how long a note waits ---------------------------------------------------------------------------------------
   From the time its source put on a note (glow_midi_from's when_ns: Core MIDI's own stamp) to the time the frames it
   first sounds in are due out (glow_render's now_ns, and where in the block the engine takes it). Counted for every
   note-on that comes with a time while glow_render is told the time, under the link its source is said to come over:
   what a cable brings is not hidden behind what Bluetooth brings. A note-on with no time is counted apart. What the
   hardware adds after the frames are due (an audio session's output latency) the engine cannot know: whoever shows
   these numbers adds it. */
enum { GLOW_LINK_OTHER, GLOW_LINK_CABLE, GLOW_LINK_BLUETOOTH, GLOW_LINKS };
#define GLOW_WAIT_LIMIT_US 5000         /* the aim: a note that comes by cable sounds within 5 ms */
/* the screens' thread: the link a source comes over (every source starts as GLOW_LINK_OTHER, and is it again once it
   went and came: glow_source) */
void glow_source_link(glow *g, int src, int link);
typedef struct glow_waits {
  uint32_t notes;                      /* note-ons counted */
  uint32_t bare;                       /* note-ons that came with no time: not counted */
  uint32_t over;                       /* of the counted, those that waited longer than GLOW_WAIT_LIMIT_US */
  uint32_t median_us;                  /* (to 125 microseconds; a wait of 64 ms or more counts as 64 ms here) */
  uint32_t worst_us;
} glow_waits;
void glow_waits_read(const glow *g, int link, glow_waits *out);   /* any thread */
/* the screens' thread: the counting starts anew (another buffer length, another output) */
void glow_waits_reset(glow *g);

/* ---- who played last ------------------------------------------------------------------------------------------
   The track of the note-on that came last from an instrument, a screen or the host's list: the track of its source's
   seat (glow_source_track), or the one selected when it came. A person's note: the engine's own loops, arps and
   phrases come through none of these ways. -> the track 0 .. 3, -1 before the first; notes: how many such note-ons
   there were so far (1 .. 2^30 - 1, then from 1 again), so that two notes on the same track can be told apart. Any
   thread. */
int glow_played(const glow *g, uint32_t *GLOW_NULLABLE notes);

#if defined(__clang__)
#pragma clang assume_nonnull end
#endif
#ifdef __cplusplus
}
#endif
#endif
