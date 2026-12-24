/* band_arp.c - the arpeggiator and step sequencer, to arpeggiator.md and band_arp.h.
 * Plain C11, no allocation, no globals, no printing. All state lives in band_arp; reserve[] holds the extras.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "band_arp.h"
#include <math.h>
#include <string.h>

#define EPS 1e-9
#define LATE_TIE 1e-7 /* seconds: a step or end this close before a span's end waits for the next span */

/* reserve[] slots */
#define R_PST 0      /* seconds until a swung note starts; < 0 = none */
#define R_PKEY 1     /* that note's key */
#define R_PSTRIKE 2  /* that note's strike */
#define R_SLIDE 3    /* seconds left in the lane's glide */
#define R_LINIT 4    /* 1 once the lane has taken its first value */
#define R_START 5    /* 1 when a key went down while the arpeggio was not running */
#define R_HOLD 6     /* hold as the last run saw it (1 = on) */
#define R_RESTART 7  /* 1 when a new key replaced a held list whose keys were all up: the arpeggio starts again */
#define R_TAIL 8     /* 8..15: up to 4 notes still sounding past the next note's start (gate over 1): key (-1 none), seconds left */
#define NTAIL 4
#define GATE_MAX 4.0 /* a note lasts at most 4 steps, so at most 5 sound at once */

typedef struct {
  band_arp *a;
  const band_arp_set *s;
  band_arp_event *out;
  int max, n;
  double now;     /* seconds from the start of this call */
  double step;    /* s->step, kept above zero */
} ctx;

static int seqlen(const band_arp_set *s) {
  int L = s->length;
  if (L < 1) L = 1;
  if (L > BAND_ARP_STEPS) L = BAND_ARP_STEPS;
  return L;
}

static double gate_of(const band_arp_set *s) {
  double g = s->gate;
  if (!(g >= 0.01)) g = 0.01;
  if (g > GATE_MAX) g = GATE_MAX;
  return g;
}

static double clamp01(double x) {
  if (!(x > 0)) return 0;
  if (x > 1) return 1;
  return x;
}

/* LAW arp (a code reading of the player, held against two Rnd takes of each engine): one counter for the page, from
   4277009102 at load; a draw is floor(c / 512) / 2^23 (0..1), then c = c * 196314163 + 907633515 (32 bits) */
#define LAW_ARP_DICE 4277009102u
#define LAW_ARP_LATE (576.0 / 44100)
static double next_draw(band_arp *a) {
  double u = (double)(a->rng >> 9) / 8388608.0;
  a->rng = a->rng * 196314163u + 907633515u;
  return u;
}

static int find_key(const band_arp *a, int key) {
  for (int i = 0; i < a->nheld; i++)
    if (a->keys[i] == key) return i;
  return -1;
}

static void remove_at(band_arp *a, int i) {
  for (int j = i; j + 1 < a->nheld; j++) {
    a->keys[j] = a->keys[j + 1];
    a->strikes[j] = a->strikes[j + 1];
    a->down[j] = a->down[j + 1];
  }
  a->nheld--;
}

static void put(ctx *c, int on, int key, double strike) {
  if (c->n < c->max) {
    band_arp_event *e = &c->out[c->n++];
    e->t = c->now;
    e->on = on;
    e->key = key;
    e->strike = strike;
  }
}

static void end_sounding(ctx *c) {
  put(c, 0, c->a->sounding, 0.0);
  c->a->sounding = -1;
}

static void end_tail(ctx *c, int i) {
  put(c, 0, (int)c->a->reserve[R_TAIL + 2 * i], 0.0);
  c->a->reserve[R_TAIL + 2 * i] = -1;
}

/* a note starts now and lasts len seconds. A note of the same key still sounding ends first. Another key whose
 * time is not up (gate over 1) sounds on to its own end; one whose time is up ends just after the new start (legato) */
static void note_on(ctx *c, int key, double strike, double len) {
  band_arp *a = c->a;
  int old = a->sounding, legato = 0;
  for (int i = 0; i < NTAIL; i++)
    if ((int)a->reserve[R_TAIL + 2 * i] == key) end_tail(c, i);
  if (old >= 0) {
    if (old == key) end_sounding(c);
    else {
      int f = -1;
      for (int i = 0; i < NTAIL && f < 0; i++)
        if (a->reserve[R_TAIL + 2 * i] < 0) f = i;
      if (a->offin > EPS && f >= 0) {
        a->reserve[R_TAIL + 2 * f] = old;
        a->reserve[R_TAIL + 2 * f + 1] = a->offin;
      } else legato = 1;
      a->sounding = -1;
    }
  }
  put(c, 1, key, strike);
  if (legato) put(c, 0, old, 0.0);
  a->sounding = key;
  a->offin = len;
}

/* the swing's delay: swing x step / 2 */
static double swing_d(const ctx *c) { return clamp01(c->s->swing) * c->step * 0.5; }

static void fire_pending(ctx *c) {
  band_arp *a = c->a;
  a->reserve[R_PST] = -1;
  note_on(c, (int)a->reserve[R_PKEY], a->reserve[R_PSTRIKE], gate_of(c->s) * (c->step - swing_d(c)));
}

/* the lane goes to step pos; with slew it glides there over slew / 2 of the step from where it is.
   LAW lane slew (Strobe2 lab take arp\lane slew 50: a 1 st step at 1/16 reaches its value 31 ms in, not 62; the same
   half as Cypher2's step page, band_seq.c) */
static void set_lane(ctx *c, int pos) {
  band_arp *a = c->a;
  double T = c->s->slew * 0.5 * c->step;
  a->lanepos = pos;
  a->lane_to = c->s->lane[pos];
  if (c->s->slew > 0 && T > 0) {
    a->reserve[R_SLIDE] = T;
  } else {
    a->lane_out = a->lane_to;
    a->reserve[R_SLIDE] = 0;
  }
}

static void advance_lane(ctx *c, double dt) {
  band_arp *a = c->a;
  double left = a->reserve[R_SLIDE];
  if (left <= 0 || dt <= 0) return;
  double d = dt < left ? dt : left;
  double v = a->lane_out + (a->lane_to - a->lane_out) * (d / left);
  left -= d;
  if (left <= 1e-12) {
    v = a->lane_to;
    left = 0;
  }
  a->lane_out = (float)v;
  a->reserve[R_SLIDE] = left;
}

static int before(const band_arp *a, const band_arp_set *s, int x, int y) {
  switch (s->priority) {
  case ARP_HIGHEST: return a->keys[x] > a->keys[y];        /* measured: the named key FIRST (Lowest rises) */
  case ARP_LOWEST: return a->keys[x] < a->keys[y];
  case ARP_HARDEST: return a->strikes[x] > a->strikes[y];
  case ARP_SOFTEST: return a->strikes[x] < a->strikes[y];
  default: return 0;
  }
}

/* the arpeggio's list: the held keys in priority order, repeated over the range (keys above 127 left out) */
static int build(const band_arp *a, const band_arp_set *s, int *ex, double *exs) {
  int m = a->nheld;
  int ord[BAND_ARP_KEYS];
  for (int i = 0; i < m; i++) ord[i] = (s->priority == ARP_OLDEST) ? m - 1 - i : i;
  /* stable insertion sort: equal keys keep the order of pressing */
  for (int i = 1; i < m; i++) {
    int x = ord[i], j = i - 1;
    while (j >= 0 && before(a, s, x, ord[j])) {
      ord[j + 1] = ord[j];
      j--;
    }
    ord[j + 1] = x;
  }
  int R = s->range;
  if (R < 1) R = 1;
  if (R > 4) R = 4;
  int n = 0;
  for (int o = 0; o < R; o++)
    for (int j = 0; j < m; j++) {
      int k = a->keys[ord[j]] + 12 * o;
      if (k <= 127) {
        ex[n] = k;
        exs[n] = a->strikes[ord[j]];
        n++;
      }
    }
  return n;
}

int band_arp_first(const band_arp *a, const band_arp_set *s) {
  int ex[BAND_ARP_KEYS * 4]; double exs[BAND_ARP_KEYS * 4];
  return a->nheld > 0 && build(a, s, ex, exs) > 0 ? ex[0] : -1;
}

/* the index in the list of the next note (n >= 1); updates pos and dir */
static int choose(ctx *c, int n) {
  band_arp *a = c->a;
  int idx = 0;
  switch (c->s->mode) {
  case ARP_FWDREV:
    if (a->dir > 0) {
      idx = a->pos + 1;
      if (idx < 0) idx = 0;
      if (idx >= n) {
        a->dir = -1;
        idx = n >= 2 ? n - 2 : 0;
      }
    } else {
      idx = a->pos - 1;
      if (idx < 0) {
        a->dir = 1;
        idx = n >= 2 ? 1 : 0;
      } else if (idx >= n) {
        idx = n >= 2 ? n - 2 : 0;
      }
    }
    break;
  case ARP_RND:                         /* LAW arp: the place is floor((n + 1) u 0.999), past the end = the first: the */
    idx = (int)floor((n + 1) * a->lastu * 0.999);       /* first note comes twice as often */
    if (idx >= n || idx < 0) idx = 0;
    break;
  case ARP_MANUAL: {
    double v = clamp01(c->s->lane[a->lanepos]);
    idx = (int)floor(v * n);
    if (idx >= n) idx = n - 1;
    if (idx < 0) idx = 0;
    break;
  }
  default: /* ARP_FWD */
    idx = a->pos + 1;
    if (idx < 0 || idx >= n) idx = 0;
    break;
  }
  a->pos = idx;
  return idx;
}

/* one tick of the clock: the lane moves (or resets), Seq Resets Arp acts, the note is chosen, Arp Resets Seq acts */
static void tick(ctx *c, int is_start) {
  band_arp *a = c->a;
  const band_arp_set *s = c->s;
  int L = seqlen(s);
  a->until = is_start ? c->step : a->until + c->step;
  if (s->mode == ARP_RND) a->lastu = next_draw(a);       /* LAW arp: Rnd draws on every step, keys or not */
  if (is_start && s->retrig) set_lane(c, 0);
  else set_lane(c, (a->lanepos + 1) % L);
  if (s->seq_resets_arp && a->lanepos == 0 && a->running) {
    a->pos = -1;
    a->dir = 1;
  }
  if (a->running && a->nheld > 0) {
    int ex[BAND_ARP_KEYS * 4];
    double exs[BAND_ARP_KEYS * 4];
    int n = build(a, s, ex, exs);
    if (n > 0) {
      int idx = choose(c, n);
      long k = a->stepno++;
      double d = swing_d(c);
      if (!(k & 1) && d > 0) {                /* the 1st, 3rd ... note: late by d, its step d shorter */
        if (a->reserve[R_PST] >= 0) fire_pending(c);
        a->reserve[R_PST] = d;
        a->reserve[R_PKEY] = ex[idx];
        a->reserve[R_PSTRIKE] = exs[idx];
      } else {                                /* the 2nd, 4th ...: on time, its step d longer */
        note_on(c, ex[idx], exs[idx], gate_of(s) * (c->step + d));
      }
      if (idx == 0 && s->arp_resets_seq) set_lane(c, 0);
    }
  }
}

/* keys all go; sounding notes end now */
static void drop(ctx *c) {
  band_arp *a = c->a;
  a->running = 0;
  a->reserve[R_PST] = -1;
  a->nheld = 0;
  a->reserve[R_START] = 0;
  a->reserve[R_RESTART] = 0;
  if (a->sounding >= 0) end_sounding(c);
  for (int i = 0; i < NTAIL; i++)
    if (a->reserve[R_TAIL + 2 * i] >= 0) end_tail(c, i);
}

/* the last key went up: nothing more starts; the notes sounding play out their gate (LAW arp stop, measured: Strobe2's
 * lab group arpslots, gate 110 to 400 %: the last note ends gate x step after its own start, past the key's release) */
static void stop_arp(band_arp *a) {
  a->running = 0;
  a->reserve[R_PST] = -1;
}

/* hold went from on to off: every key that is physically up leaves the list at once; keys still down stay */
static void hold_off(band_arp *a) {
  for (int j = 0; j < a->nheld;) {
    if (!a->down[j]) remove_at(a, j);
    else j++;
  }
  if (a->nheld == 0) stop_arp(a);
}

static void pass_tails(band_arp *a, double dt) {
  for (int i = 0; i < NTAIL; i++)
    if (a->reserve[R_TAIL + 2 * i] >= 0) {
      a->reserve[R_TAIL + 2 * i + 1] -= dt;
      if (a->reserve[R_TAIL + 2 * i + 1] < 0) a->reserve[R_TAIL + 2 * i + 1] = 0;
    }
}

void band_arp_init(band_arp *a, unsigned seed) {
  memset(a, 0, sizeof *a);
  a->until = -1;                 /* the clock starts at the first run (a step at once), when s->step is known */
  a->dir = 1;
  a->sounding = -1;
  a->reserve[R_PST] = -1;
  a->rng = LAW_ARP_DICE ^ (seed > 1 ? seed - 1 : 0);    /* seed 0 or 1: as the original after a load */
  for (int i = 0; i < NTAIL; i++) a->reserve[R_TAIL + 2 * i] = -1;
}

int band_arp_key(band_arp *a, const band_arp_set *s, int key, double strike, int on) {
  int off = !s->power || !s->input;
  if (key < 0 || key > 127) return off ? 1 : 0;
  if (off) {                              /* input off: the keys go to the voices, but the lane still hears them (measured) */
    if (on) { if (a->ndown == 0 && s->power) a->relane = 1; a->ndown++; }
    else if (a->ndown > 0) a->ndown--;
  } else a->ndown = 0;
  if (!on) {
    int i = find_key(a, key);
    if (i >= 0) {
      if (off || !s->hold) remove_at(a, i);
      else a->down[i] = 0;
    }
    if (a->nheld == 0) stop_arp(a);
    return off ? 1 : 0;
  }
  if (off) return 1;
  int i = find_key(a, key);
  if (i >= 0) remove_at(a, i);            /* pressed again: counts once, newest press and strike */
  int anydown = 0;
  for (int j = 0; j < a->nheld; j++)
    if (a->down[j]) anydown = 1;
  if (!anydown && a->nheld > 0) {         /* every key up: a new press replaces the held list and starts again */
    a->nheld = 0;
    a->reserve[R_RESTART] = 1;
  }
  if (a->nheld < BAND_ARP_KEYS) {
    int j = a->nheld++;
    a->keys[j] = key;
    a->strikes[j] = clamp01(strike);
    a->down[j] = 1;
  }
  if (!a->running || a->reserve[R_RESTART]) a->reserve[R_START] = 1;
  return 0;
}

int band_arp_run(band_arp *a, const band_arp_set *s, double span, band_arp_event *out, int max) {
  ctx c;
  c.a = a;
  c.s = s;
  c.out = out;
  c.max = max > 0 ? max : 0;
  c.n = 0;
  c.now = 0;
  c.step = s->step > 1e-6 ? s->step : 1e-6;
  if (!(span > 0)) span = 0;
  if (a->until < 0) a->until = c.step + LAW_ARP_LATE;   /* LAW arp: the page counts steps from its load, the first one
                                           step after it (Rnd: 5 draws in the 0.7 s before the key, then the key's own, note for
                                           note), but 13 ms late: retrigger off lands 13 ms after a count from load (fitted:
                                           512 + 64 frames at 44.1 kHz, a buffer and a block) */

  if (a->reserve[R_HOLD] && !s->hold) hold_off(a);   /* hold seen going off, at the start of this run */
  a->reserve[R_HOLD] = s->hold ? 1 : 0;

  if (!s->power) {                        /* the page is off: the lane stands still */
    drop(&c);
    return c.n;
  }
  if (!a->reserve[R_LINIT]) {             /* the lane's first value is step 1 */
    a->reserve[R_LINIT] = 1;
    a->lane_out = a->lane_to = s->lane[a->lanepos];
  }
  if (!s->input) drop(&c);                /* input off: no arpeggio, the lane still runs */
  if (a->relane) {                        /* a key went down from none with input off: with retrigger the clock and */
    a->relane = 0;                        /* the lane start again from it, as an arpeggio would (measured on real presets) */
    if (s->retrig && !s->input) { a->until = c.step; set_lane(&c, 0); }
  }

  if (a->reserve[R_START]) {              /* keys went down while nothing ran (or replaced a held list) */
    int re = a->reserve[R_RESTART] != 0;
    a->reserve[R_START] = 0;
    a->reserve[R_RESTART] = 0;
    if (a->nheld > 0 && (!a->running || re)) {
      a->running = 1;
      a->stepno = 0;
      a->pos = -1;
      a->dir = 1;
      a->reserve[R_PST] = -1;
      if (s->retrig) tick(&c, 1);         /* the clock starts again: the first note at t = 0 */
    }                                     /* retrigger off: the first note waits for the clock's next step */
  }

  double rem = span;
  for (;;) {
    double dtick = a->until > 0 ? a->until : 0;
    double dpst = a->reserve[R_PST] >= 0 ? a->reserve[R_PST] : INFINITY;
    double dend = a->sounding >= 0 ? (a->offin > 0 ? a->offin : 0) : INFINITY;
    int te = -1;                          /* the tail that ends first, if it ends before the sounding note */
    for (int i = 0; i < NTAIL; i++)
      if (a->reserve[R_TAIL + 2 * i] >= 0) {
        double x = a->reserve[R_TAIL + 2 * i + 1] > 0 ? a->reserve[R_TAIL + 2 * i + 1] : 0;
        if (x < dend) { dend = x; te = i; }
      }
    double ds = dtick < dpst ? dtick : dpst;
    int starts = ds <= dend + EPS;        /* a start and an end at the same time: the start first */
    double dt = starts ? ds : dend;
    if (!(dt < rem - LATE_TIE)) break;    /* LAW arp: events at the end of the span wait for the next call; a key event
                                           always begins a span, so a step on a key-up finds the key gone (code reader
                                           rack-q15). LATE_TIE takes in what the countdown loses to rounding, which put a
                                           step a hair before the key-up and played a note the original leaves out */
    rem -= dt;
    c.now += dt;
    a->until -= dt;
    if (a->until < 0) a->until = 0;
    if (a->reserve[R_PST] >= 0) {
      a->reserve[R_PST] -= dt;
      if (a->reserve[R_PST] < 0) a->reserve[R_PST] = 0;
    }
    if (a->sounding >= 0) {
      a->offin -= dt;
      if (a->offin < 0) a->offin = 0;
    }
    pass_tails(a, dt);
    advance_lane(&c, dt);
    if (!starts) { if (te >= 0) end_tail(&c, te); else end_sounding(&c); }
    else if (dtick <= dpst) tick(&c, 0);
    else fire_pending(&c);
  }

  /* carry the clock, the glide and any swung note over the rest of the span */
  if (rem > 0) {
    a->until -= rem;
    if (a->until < 0) a->until = 0;
    if (a->reserve[R_PST] >= 0) {
      a->reserve[R_PST] -= rem;
      if (a->reserve[R_PST] < 0) a->reserve[R_PST] = 0;
    }
    if (a->sounding >= 0) {
      a->offin -= rem;
      if (a->offin < 0) a->offin = 0;
    }
    pass_tails(a, rem);
    advance_lane(&c, rem);
  }
  return c.n;
}

double band_arp_lane(const band_arp *a) {
  return (double)a->lane_out;
}
