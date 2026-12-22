/* band_arp.c - the arpeggiator and step sequencer, to arpeggiator.md and band_arp.h.
 * Plain C11, no allocation, no globals, no printing. All state lives in band_arp; reserve[] holds the extras.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "band_arp.h"
#include <math.h>
#include <string.h>

#define EPS 1e-9

/* reserve[] slots */
#define R_PST 0      /* seconds until a swung note starts; < 0 = none */
#define R_PKEY 1     /* that note's key */
#define R_PSTRIKE 2  /* that note's strike */
#define R_SLIDE 3    /* seconds left in the lane's glide */
#define R_LINIT 4    /* 1 once the lane has taken its first value */
#define R_START 5    /* 1 when a key went down while the arpeggio was not running */
#define R_HOLD 6     /* hold as the last run saw it (1 = on) */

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
  if (g > 1) g = 1;
  return g;
}

static double clamp01(double x) {
  if (!(x > 0)) return 0;
  if (x > 1) return 1;
  return x;
}

static unsigned next_rand(band_arp *a) {
  unsigned x = a->rng;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  a->rng = x;
  return x;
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

/* a note starts now. Same key as the one sounding: its end comes first. Another key: the new start comes
 * first and the old end after it (legato) */
static void note_on(ctx *c, int key, double strike) {
  band_arp *a = c->a;
  int legato = a->sounding >= 0 && a->sounding != key;
  if (a->sounding >= 0 && !legato) end_sounding(c);
  put(c, 1, key, strike);
  if (legato) end_sounding(c);
  a->sounding = key;
  a->offin = gate_of(c->s) * c->step;
}

static void fire_pending(ctx *c) {
  band_arp *a = c->a;
  a->reserve[R_PST] = -1;
  note_on(c, (int)a->reserve[R_PKEY], a->reserve[R_PSTRIKE]);
}

/* the lane goes to step pos; with slew it glides there over slew x step seconds from where it is */
static void set_lane(ctx *c, int pos) {
  band_arp *a = c->a;
  double T = c->s->slew * c->step;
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
  case ARP_HIGHEST: return a->keys[x] < a->keys[y];
  case ARP_LOWEST: return a->keys[x] > a->keys[y];
  case ARP_HARDEST: return a->strikes[x] < a->strikes[y];
  case ARP_SOFTEST: return a->strikes[x] > a->strikes[y];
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
  case ARP_RND:
    idx = (int)(next_rand(a) % (unsigned)n);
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
      if ((k & 1) && s->swing > 0) {          /* off-beat note: late by swing x step / 2 */
        if (a->reserve[R_PST] >= 0) fire_pending(c);
        a->reserve[R_PST] = clamp01(s->swing) * c->step * 0.5;
        a->reserve[R_PKEY] = ex[idx];
        a->reserve[R_PSTRIKE] = exs[idx];
      } else {
        note_on(c, ex[idx], exs[idx]);
      }
      if (idx == 0 && s->arp_resets_seq) set_lane(c, 0);
    }
  }
}

/* keys all go; a sounding note ends now */
static void drop(ctx *c) {
  band_arp *a = c->a;
  a->running = 0;
  a->reserve[R_PST] = -1;
  a->nheld = 0;
  a->reserve[R_START] = 0;
  if (a->sounding >= 0) end_sounding(c);
}

/* the last key went up: nothing more starts; a sounding note ends at t = 0 of the next run */
static void stop_arp(band_arp *a) {
  a->running = 0;
  a->reserve[R_PST] = -1;
  if (a->sounding >= 0) a->offin = 0;
}

/* hold went from on to off: every key that is physically up leaves the list at once; keys still down stay */
static void hold_off(band_arp *a) {
  for (int j = 0; j < a->nheld;) {
    if (!a->down[j]) remove_at(a, j);
    else j++;
  }
  if (a->nheld == 0) stop_arp(a);
}

void band_arp_init(band_arp *a, unsigned seed) {
  memset(a, 0, sizeof *a);
  a->until = -1;                 /* the clock starts at the first run, when s->step is known */
  a->dir = 1;
  a->sounding = -1;
  a->reserve[R_PST] = -1;
  a->rng = seed ? seed : 0x9E3779B9u;
}

int band_arp_key(band_arp *a, const band_arp_set *s, int key, double strike, int on) {
  int off = !s->power || !s->input;
  if (key < 0 || key > 127) return off ? 1 : 0;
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
  if (!anydown) a->nheld = 0;             /* every key up: a new press replaces the held list */
  if (a->nheld < BAND_ARP_KEYS) {
    int j = a->nheld++;
    a->keys[j] = key;
    a->strikes[j] = clamp01(strike);
    a->down[j] = 1;
  }
  if (!a->running) a->reserve[R_START] = 1;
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
  if (a->until < 0) a->until = c.step;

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
  if (!a->running && a->sounding >= 0) end_sounding(&c);   /* stopped: its end at t = 0 */

  if (a->reserve[R_START]) {              /* keys went down while nothing ran: the arpeggio starts at t = 0 */
    a->reserve[R_START] = 0;
    if (a->nheld > 0 && !a->running) {
      a->running = 1;
      a->stepno = 0;
      a->pos = -1;
      a->dir = 1;
      tick(&c, 1);
    }
  }

  double rem = span;
  for (;;) {
    double dtick = a->until > 0 ? a->until : 0;
    double dpst = a->reserve[R_PST] >= 0 ? a->reserve[R_PST] : INFINITY;
    double dend = a->sounding >= 0 ? (a->offin > 0 ? a->offin : 0) : INFINITY;
    double ds = dtick < dpst ? dtick : dpst;
    int starts = ds <= dend + EPS;        /* a start and an end at the same time: the start first */
    double dt = starts ? ds : dend;
    if (!(dt < rem)) break;               /* events at the end of the span wait for the next call */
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
    advance_lane(&c, dt);
    if (!starts) end_sounding(&c);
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
    advance_lane(&c, rem);
  }
  return c.n;
}

double band_arp_lane(const band_arp *a) {
  return (double)a->lane_out;
}
