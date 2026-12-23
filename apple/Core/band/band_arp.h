/* band_arp.h - the arpeggiator and step sequencer that Strobe2 and Cypher2 presets ask for (their "Arpeggiator page").
 * One per instrument, not per voice. It turns held keys into a rhythm of notes and runs a lane of step values beside
 * them. Spec: arpeggiator.md beside it; check: ../test/arp_check.c.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#ifndef BAND_ARP_H
#define BAND_ARP_H
#ifdef __cplusplus
extern "C" {
#endif

#define BAND_ARP_KEYS 32        /* keys it holds at once; one more is ignored */
#define BAND_ARP_STEPS 32       /* steps of the sequencer lane */

enum { ARP_FWD, ARP_FWDREV, ARP_RND, ARP_MANUAL };                                   /* ArpMode */
enum { ARP_NEWEST, ARP_OLDEST, ARP_HIGHEST, ARP_LOWEST, ARP_HARDEST, ARP_SOFTEST };  /* ArpPriority */

typedef struct {
  int power;            /* GlobalArpPower: 0 = the whole page is off (keys go straight to the voices, lane stands still) */
  int input;            /* ArpInputEnable: 0 = keys go straight to the voices; the lane still runs while power is on */
  int hold;             /* ArpHold: 1 = key releases are ignored */
  int mode;             /* ARP_FWD ... */
  int priority;         /* ARP_NEWEST ... */
  int range;            /* ArpRange: 1..4 octaves */
  double step;          /* seconds per step (the caller turns ArpRate and the tempo into seconds); > 0 */
  double swing;         /* ArpSwing: 0..1 */
  double gate;          /* ArpGateTime: 0.01..4 of a step (1 = each note lasts until just after the next one starts; over 1 notes overlap) */
  int length;           /* ArpSequenceLength: 1..32 steps of the lane */
  float lane[BAND_ARP_STEPS];   /* Step_0 .. Step_31: 0..1 */
  double slew;          /* ArpSequenceSlew: 0..1 */
  int retrig;           /* ArpRetrig: an arpeggio starting from no keys starts the clock and the lane again (off: waits for the next step);
                           with input off, a key going down from no keys does the same for the lane (measured) */
  int arp_resets_seq;   /* ArpResetSeq: the lane goes back to step 1 on the first note of the arpeggio */
  int seq_resets_arp;   /* ArpSeqResetArp: the arpeggio goes back to its first note when the lane reaches step 1 */
} band_arp_set;

typedef struct {
  double t;             /* seconds from the start of this call's span, 0 <= t < span */
  int on;               /* 1 = a note starts, 0 = it ends */
  int key;              /* MIDI key, 0..127 */
  double strike;        /* 0..1: the strike of the held key the note comes from (0 for an end) */
} band_arp_event;

typedef struct {
  /* what is held, in the order it was pressed */
  int nheld, keys[BAND_ARP_KEYS]; double strikes[BAND_ARP_KEYS];
  int down[BAND_ARP_KEYS];      /* 1 while its key is physically down (matters with hold) */
  /* the clock */
  int running;                  /* 1 while there are notes to play */
  double until;                 /* seconds from now to the next step */
  long stepno;                  /* steps played since the arpeggio started (0 = the first) */
  int pos, dir;                 /* where in the arpeggio, and which way (FwdRev) */
  int lanepos;                  /* the lane's step, 0..length-1 */
  float lane_out, lane_to;      /* the lane's output, and where it is heading (slew) */
  /* the note that sounds */
  int sounding; double offin;   /* key sounding (-1 none), seconds until it ends */
  unsigned rng; double lastu;    /* the page's dice, and its last draw (Rnd) */
  int ndown, relane;            /* keys down while input is off; 1 = the clock and lane start again at the next run */
  double reserve[16];           /* free for the implementation */
} band_arp;

/* start (or start again) with nothing held; seed 0 or 1 draws as the original does after a load, others otherwise */
void band_arp_init(band_arp *a, unsigned seed);
/* a key pressed (on = 1, strike 0..1) or released (on = 0). Takes effect at the start of the next band_arp_run.
 * Returns 1 when the key should go straight to the voices (power or input off), 0 when the arpeggiator took it. */
int band_arp_key(band_arp *a, const band_arp_set *s, int key, double strike, int on);
/* moves time on by span seconds and writes the notes that start or end in it, in time order, at most max of them.
 * Returns how many it wrote. A call of any length gives the same notes as several shorter calls over the same span. */
int band_arp_run(band_arp *a, const band_arp_set *s, double span, band_arp_event *out, int max);
/* the lane's value now, 0..1 (StepSeq+); StepSeq+- is 2 v - 1 */
double band_arp_lane(const band_arp *a);
/* the arpeggio's first note: the held key that comes first in its order, at its lowest octave; -1 with no keys */
int band_arp_first(const band_arp *a, const band_arp_set *s);

#ifdef __cplusplus
}
#endif
#endif
