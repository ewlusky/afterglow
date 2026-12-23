/* band_seq.h - the step page of Cypher2-kind presets: Step Seq (a note from each step of a 32-step memory, through
 * gates, dice, scales and shifts), its main lane and three mod lanes as modulation sources, and the page's clock. The
 * arpeggiator that shares the page is band_arp.h. One per instrument, not per voice. Spec: sequencer.md beside it (the
 * code reader's answer cypher2-q6, held against the lab's `steps`, `steps2` and `steps3` takes). It works in frames of
 * the output rate, and moves in spans that the caller makes its blocks: a span stops where a note must start.
 * Plain C11, no allocation, no globals.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#ifndef BAND_SEQ_H
#define BAND_SEQ_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

#define BAND_SEQ_STEPS 32
#define BAND_SEQ_MEMS 8
#define BAND_SEQ_KEYS 32        /* keys the page holds at once; one more is ignored */
#define BAND_SEQ_NOTES 32       /* its notes sounding at once */
#define BAND_SEQ_MODS 48        /* slots on the page's own controls */

enum { SEQ_ARPEGGI, SEQ_STEP, SEQ_OFF };                                              /* SeqMode */
enum { SQ_NEWEST, SQ_OLDEST, SQ_HIGHEST, SQ_LOWEST, SQ_HARDEST, SQ_SOFTEST };         /* ArpPriority */
enum { SQ_FWD, SQ_FWDREV, SQ_RND, SQ_MANUAL };                                        /* ArpMode */
enum { SC_CHROMATIC, SC_MAJOR, SC_HARMIN, SC_MELMIN, SC_AUG, SC_DIM, SC_WHOLEHALF, SC_BLUES6MAJ, SC_BLUES6MIN,
       SC_BLUESPENT, SC_PENTMINOR, SC_PENTMAJOR, SC_COUNT };                           /* ScaleNType */

/* a rate as written: so many whole notes (a beat is a quarter), or hertz when hz > 0 */
typedef struct { double notes, hz; } band_rate;

typedef struct {
  int found;                    /* 1 when the preset has the page */
  int power, input, mode, retrig, hold, priority, range, record, arpmode;
  band_rate rate;               /* ArpRate: one step */
  int length;                   /* ArpSequenceLength, 0..32 (0 stops the page) */
  double slew;                  /* ArpSequenceSlew, 0..1: the main lane's glide */
  int reset_seq;                /* ArpResetSeq: the end of the arpeggio sets the main lane back to step 1 */
  int mem;                      /* SeqMem, 1..8 */
  double var, velocity, duration, timeshift;      /* SeqVar 0..1, SeqVelocity 0..1, SeqDuration 0..2 steps, SeqTimeShift -1..1 */
  int velkey, pitch, stepshift, scale;            /* SeqVelocityKey, SeqPitch, SeqStepShift, SeqScale 1..8 */
  int sel_var, sel_vel, sel_dur, sel_pitch, sel_scale, sel_mem, sel_step, sel_time;    /* the Sel controls: 0 none, 1..3 a lane */
  int scale_key[8], scale_type[8], transpose_from;  /* keys as 0 (C) .. 11 (B) */
  struct { band_rate rate; int length, stepshift, mem; double timeshift, slew; } lane[3];
  unsigned char main[BAND_SEQ_MEMS][BAND_SEQ_STEPS][6];   /* Main_Mem_M: each step's six bytes */
  unsigned char sub[3][BAND_SEQ_MEMS][BAND_SEQ_STEPS];    /* Sub_K_Mem_M: a byte a step */
  int nmods; struct { char name[24]; int slot; double to; } mods[BAND_SEQ_MODS];      /* "SeqMem_Mod5" and the like */
  int unknown;                  /* names or values it could not read */
} band_seq_set;

typedef struct {
  int on;                       /* 1 = a note starts (at the span's start), 0 = one ends (sent at the span's start) */
  int key, ch;                  /* ch: the channel of the finger whose key it comes from; the note follows its touch */
  double strike;                /* 0..1 */
  int first;                    /* an arpeggio's note from the first place of its list: the effects follow its voice */
} band_seq_event;

typedef struct { double from, to, start, len; } band_glide;

typedef struct {
  double rate;                  /* output frames a second */
  long now;                     /* frames since the load */
  unsigned dice;                /* the page's one counter (statement 4) */
  /* the main count and the three lanes' counts: where each began, the next step's number since then, its place */
  double org, lorg[3]; long next, lnext[3]; int pos, lpos[3];
  double len, llen[3];           /* the step lengths the counts were last drawn at (a new tempo keeps where they stand) */
  band_glide glide[4];          /* the main lane and lanes 1..3 */
  /* the keys the page holds, in the order they came */
  int nkeys, keys[BAND_SEQ_KEYS], chs[BAND_SEQ_KEYS], down[BAND_SEQ_KEYS]; double strikes[BAND_SEQ_KEYS];
  int ndown;                    /* fingers down */
  int open, alt[BAND_SEQ_STEPS], last_note, last_raw, arp, anote, again;   /* anote: the arpeggio's place, kept apart from arp (the lane's end count); again: the count was just set back by a key */
  /* its notes that sound, and a start waiting for the next span */
  int nnotes, nkey[BAND_SEQ_NOTES], nch[BAND_SEQ_NOTES]; double nend[BAND_SEQ_NOTES]; long nfrom[BAND_SEQ_NOTES];
  int pending; band_seq_event start;
} band_seq;

/* the page as a preset writes it (the "ArpNode" and its memories, and GlobalArpPower), into s. 0 = a page was found */
int band_seq_read(band_seq_set *s, const char *xml, size_t len);
/* after a load: the clock, the counts and the dice start here, nothing held */
void band_seq_init(band_seq *q, double rate);
/* 1 when keys sound only through the page (its power and input on, SeqMode not Off) */
int band_seq_takes_keys(const band_seq_set *s);
/* a key down (strike 0..1) or up, now (between spans). ch: the MIDI channel of the finger */
void band_seq_key(band_seq *q, const band_seq_set *s, int key, int ch, double strike, int on);
/* moves the page on by at most `most` frames at bpm, and stops early where a note must start, so that the caller can
 * begin its next block there. Writes what happens at the span's start: the ends that fall within it first, then the
 * notes that start; at most max, *n gets how many. Returns the frames it moved (1 or more when most is). */
int band_seq_step(band_seq *q, const band_seq_set *s, double bpm, int most, band_seq_event *out, int max, int *n);
/* the page's controls as its slots move them (code reader's q8 statements 5 to 8), into out: base as written, slot[i]
 * what source i gives (source times scaler) for the voice the page follows. A page control's X_ModN reads source N,
 * not N - 1 as a voice's XModN does (the lab's q8 takes). Each moved control's place on its whole range, plus each of
 * its slots' share times the slot, held to 0..1; a whole-number control rounded to the nearest; a rate in thirds of an
 * octave of speed from 1 note to 1/32 note; slots that add up to nothing leave the control as written. Returns how many
 * of the slots name a control it does not move (a switch of SeqMode, say) */
int band_seq_moved(const band_seq_set *base, const float *slot, int nslots, band_seq_set *out);
/* the 16 lengths a slot moves a page's rate over, in notes (1 = a whole note), slowest first: 1, 3/4, 2/3, 1/2 ... 1/32;
   a rate's place is log2(1 / notes) / 5, and a moved place takes the length nearest 15 x place */
extern const double band_page_rates[16];
/* a lane's value at the end of the last span, 0..1: 0 the main lane (StepSeq), 1..3 the mod lanes (StepSeq1..3) */
double band_seq_lane(const band_seq *q, int k);
/* the scale's note for a raw note (statement 10), as the page plays it next; for tests */
int band_seq_scale(band_seq *q, const band_seq_set *s, int scale, int raw);
/* the page's next draw, 0..1 (statement 4); for tests */
double band_seq_draw(band_seq *q);

#ifdef __cplusplus
}
#endif
#endif
