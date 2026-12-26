/* AFTERGLOW for the FM-1 – the loops (0.4): a loop a track, on the tempo's bars (see ag_play.h). Included once, by
 * ag_play.c, after the touches, the phrase and the modules, whose helpers it uses.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * A loop keeps touches, not notes: when a finger or a key came down (its note and its strike), every glide, press and
 * slide it made, and when it let go (and how fast). Played back, each becomes a touch again and goes through Smart
 * Chords and the arp as a finger does: a loop laid without chords takes them on when SEQ is turned on, and an arp
 * plays a loop's held notes as it plays a hand's. Only what moved enough is kept (a finger that only trembles adds
 * nothing).
 *
 * The time: the loops' clock counts units of 1/256 of the arp's tick (96 a beat): 24576 a beat, a bar of four beats
 * 98304, so a loop follows the TEMPO knob. Every loop is whole bars. The first one laid sets the bars (M) the others go
 * round in: each later one is M, 2M, 4M or 8M bars, the multiple nearest to how long it was laid. Each event keeps its
 * place in its loop (its phase). A layer laid over a loop, or a first take that went on past its end, is kept in laps:
 * a lap is one time round, its events in order; a lap being laid is not played (its notes were just heard).
 *
 * The clock runs while the loops play or a recording runs, and the arps step on it then, so arps and loops keep
 * together. A loop's note starts inside the block where it falls (ag_note_delay), not at the block's edge.
 *
 * The order in a block (agp_block): lp_advance (the clock moves on by the block before: a count-in ends, a first take
 * reaches its bar, a layer goes round), then the panel's events (REC, PLAY: they act where the block begins), then
 * lp_block (the clicks and the loops' events that fall in this block, and the arps' ticks). Everything played in a
 * block, by a key or a finger, is laid where the block begins: where the notes are heard.
 *
 * Memory: events of 8 bytes in pieces of 64, shared by the four tracks (LP_CHUNKS of them). A layer that runs out of
 * room closes (its last room is kept for the notes' ends).
 * No `double`, no maths library, no integer division: everything here runs in the audio interrupt. */

const char *const AGL_CLICK_NAME[AGL_CLICKS] = { "RECORDING", "ALWAYS", "COUNT-IN", "OFF" };
#ifdef AG_GROOVE
static int gv_run;                                   /* (ag_groove.h, the iPad's) the groove plays: the clock runs for it */
static void gv_top(void);
static void gv_block(int32_t du, float fpu);
static void gv_halt(void);
#endif

#define U_TICK 256                                   /* units an arp tick */
#define U_BEAT (AR_PPQ * U_TICK)                     /* 24576 */
#define U_BAR (4 * U_BEAT)                           /* 98304 */
#define LP_CH 64                                     /* events a piece */
#ifndef LP_CHUNKS
#define LP_CHUNKS 128                                /* 64 KB: 8192 events (at most 256 pieces) */
#endif
#define LP_LAPS 40                                   /* laps a track: its layers' times round */
#define LP_POLY 16                                   /* a track's loop touches that sound at once */
#define LP_SORT 48                                   /* a track's events in one block, put in time order */
enum { LE_ON = 1, LE_OFF, LE_BEND, LE_PRESS, LE_SLIDE, LE_ONX };   /* (0.6) LE_ONX + cx - 1: a touch that began as the
                                                        CHORDS screen's (tn_on's cx 1..4: one note, a triad, a seventh, a ninth) */

/* an event: w0 = its phase (24 bits) | its kind << 24; w1 = its touch's number in the layer << 16 | a value: ON the note
   and the strike (note | strike * 255 << 7), OFF the lift, BEND semitones * 256 + 32768, PRESS 0..65535, SLIDE
   -1..1 as 0..65535 */
typedef struct { uint32_t w0, w1; } lev;
#define LEV_T(e) ((int32_t)((e)->w0 & 0xFFFFFFu))
#define LEV_K(e) ((int)((e)->w0 >> 24))
#define LEV_S(e) ((int)((e)->w1 >> 16))
#define LEV_V(e) ((int)((e)->w1 & 0xFFFFu))
static lev LEV[LP_CHUNKS][LP_CH];
static uint8_t lfree[LP_CHUNKS];
static int nfree = -1;                               /* (-1: the pieces not handed out yet) */

typedef struct { int32_t ev0, n, cur; uint8_t layer, open; } llap;
typedef struct {
  int st, bars, nl, nlap, nev, nch;
  uint8_t ch[LP_CHUNKS];                             /* its pieces, in order */
  uint8_t ly0[AGL_LAYERS];                           /* each layer's first lap */
  llap lp[LP_LAPS];
  int32_t ph;                                        /* where it is round its loop, in units: this block's start */
  int32_t rel, ph0;                                  /* a first take: units since it began, and the clock where it began */
  int target;                                        /* a first take that closes on a bar: its bars (0: open) */
  uint16_t ser;                                      /* the layer being laid: its next touch's number */
  uint8_t full;                                      /* the layer being laid ran out of room */
} ltrack;
static ltrack LK[AG_TRACKS];

typedef struct { uint8_t on, layer; uint16_t ser; } lnote;   /* a loop's touch that sounds: the player's touch of
                                                                SRC_LOOP on channel = the track, key = its place here */
static lnote LN[AG_TRACKS][LP_POLY];

typedef struct { int32_t ser; int t; float last[3]; } lrec;   /* a live touch being laid: its number (-1: not), its track,
                                                                 its glide, press and slide as last laid */
static lrec LR[AG_TOUCH];

static int tp_run, M, rec_t = -1;                    /* the clock runs; the first loop's bars (0: no loop); the track
                                                        being laid or counted in (-1: none) */
static int32_t tp_cin, tp_pos, tp_du, beat_u;        /* units of count-in to go (0: none); the clock: units from the
                                                        top (< 8M bars); this block's step; units into the beat */
static int tp_beat;                                  /* the beat (0..3) the block begins in */
static float tp_frac;
static uint32_t lp_nn;                               /* notes the loops started */

static struct { uint8_t down, fired, defer, skip; int t; uint32_t t0; } lp_hold;   /* REC: down, held long enough, to
                                                       act when it comes up, its let-go not a tap; the track; when */
static uint32_t lp_ca_t;                             /* FX + PLAY: when, the first time */
static uint8_t lp_ca_arm;
static int32_t L_of(const ltrack *k) { return k->bars * U_BAR; }
#ifdef AG_LOOP_SLOTS
/* (native) the slots: LK[t] is the loop track t plays, from its slot lk_slot[t]; the others wait in LS[t] as they were
   (their pieces of memory stay theirs; LS[t][lk_slot[t]] itself is empty). lk_q[t]: the slot that comes in on the next
   bar line (-1: none). lk_in[t]: a slot that came in inside the block before, where it is when that block ends (-1:
   none; lp_advance puts it there in place of moving it on). rec_nx: the track whose take begins when the one being
   laid closes (-1: none). */
static ltrack LS[AG_TRACKS][AGL_SLOTS];
static int8_t lk_slot[AG_TRACKS], lk_q[AG_TRACKS];
static int32_t lk_in[AG_TRACKS];
static int rec_nx = -1;
static int sl_bars(int t, int s) { return s == lk_slot[t] ? LK[t].bars : LS[t][s].bars; }
static void kr_init(void);
/* what agp_song_* would write is another song now: a loop or a layer closed or went, a track is at another slot */
static uint32_t lp_rev;
#define LP_CHANGED() ((void)lp_rev++)
#else
#define LP_CHANGED() ((void)0)
#endif
static void lp_init(void)                            /* (power-on) no loop, the clock stopped */
{
  memset(&lp_hold, 0, sizeof lp_hold); lp_ca_arm = 0;
  memset(LK, 0, sizeof LK); memset(LN, 0, sizeof LN);
#ifdef AG_LOOP_SLOTS
  memset(LS, 0, sizeof LS); rec_nx = -1;
  for (int t = 0; t < AG_TRACKS; t++) { lk_slot[t] = 0; lk_q[t] = -1; lk_in[t] = -1; }
  kr_init();
#endif
  for (int s = 0; s < AG_TOUCH; s++) { LR[s].ser = -1; LR[s].t = -1; }
  tp_run = 0; M = 0; rec_t = -1; tp_cin = tp_pos = tp_du = beat_u = 0; tp_beat = 0; tp_frac = 0; ar_lead = -1;
  nfree = -1; lp_nn = 0;
}
static int lp_any(void)
{
  for (int t = 0; t < AG_TRACKS; t++) if (LK[t].bars) return 1;
#ifdef AG_LOOP_SLOTS
  for (int t = 0; t < AG_TRACKS; t++) for (int s = 0; s < AGL_SLOTS; s++) if (s != lk_slot[t] && LS[t][s].bars) return 1;
#endif
  return 0;
}
static int is_live(int src) { return src == SRC_KEYS || src == SRC_KEYB || src == SRC_MPE || src == SRC_SCREEN; }

/* ================================================================ memory ======================================== */
static void pool_init(void)
{
  nfree = LP_CHUNKS;
  for (int i = 0; i < LP_CHUNKS; i++) lfree[i] = (uint8_t)(LP_CHUNKS - 1 - i);
}
static lev *lev_at(const ltrack *k, int i) { return &LEV[k->ch[i >> 6]][i & (LP_CH - 1)]; }
static void trk_trim(ltrack *k)                      /* the pieces it no longer needs go back */
{
  int need = (k->nev + LP_CH - 1) >> 6;
  while (k->nch > need) lfree[nfree++] = k->ch[--k->nch];
}
static int room(const ltrack *k) { return k->nch * LP_CH - k->nev + nfree * LP_CH; }
static int lev_put(int t, int kind, int ser, int val, int32_t time)
{
  ltrack *k = &LK[t];
  if (kind != LE_OFF && room(k) <= LP_CH) { k->full = 1; return 0; }   /* (the last room is for the notes' ends) */
  if (k->nev >= k->nch * LP_CH) {
    if (nfree <= 0) { k->full = 1; return 0; }
    k->ch[k->nch++] = lfree[--nfree];
  }
  if (time < 0) time = 0;
  if (time > 0xFFFFFF) time = 0xFFFFFF;
  if (val < 0) val = 0;
  if (val > 0xFFFF) val = 0xFFFF;
  lev *e = lev_at(k, k->nev);
  e->w0 = (uint32_t)time | (uint32_t)kind << 24; e->w1 = (uint32_t)(ser & 0xFFFF) << 16 | (uint32_t)val;
  k->nev++; k->lp[k->nlap - 1].n++;
  return 1;
}

/* ================================================================ laying ========================================= */
static int laying(int t) { return t >= 0 && rec_t == t && (LK[t].st == AGL_REC || LK[t].st == AGL_DUB); }
#ifdef AG_LOOP_SLOTS
/* (native) "Keep that": what each track was played live, not laid by REC, kept in a ring as it came (KR_N events a
   track), so that a phrase just played can become a loop afterwards (kp_keep). Times are units of a clock that always
   runs (kc_now: the loops' clock while it runs, the tempo's beat while it is stopped); an ON keeps where in the bar it
   came (-1: the clock was stopped). kr_from: the first event not kept yet (what was kept is never kept again). */
#define KR_N 1024
typedef struct { uint32_t u, w1; int32_t bp; uint8_t k; } krev;
static krev KRV[AG_TRACKS][KR_N];
static uint32_t kr_w[AG_TRACKS], kr_from[AG_TRACKS];
static uint16_t kr_ser[AG_TRACKS];
static struct { int32_t ser; int t; float last[3]; } KS[AG_TOUCH];
static uint32_t kc_now, kc_du;
static float kc_frac;
static int8_t kp_last[AG_TRACKS];                    /* the slot the last keep went to (-1: none to take back) */
static uint32_t kp_prev[AG_TRACKS];                  /* kr_from before it */
static void kr_put(int t, int kind, int ser, int val)
{
  krev *e = &KRV[t][kr_w[t] & (KR_N - 1)];
  e->u = kc_now; e->k = (uint8_t)kind; e->w1 = (uint32_t)ser << 16 | (uint32_t)(val & 0xFFFF);
  e->bp = tp_run && tp_cin <= 0 ? tp_beat * U_BEAT + beat_u : -1;
  kr_w[t]++;
  if (kr_w[t] - kr_from[t] > KR_N) kr_from[t] = kr_w[t] - KR_N;   /* (the oldest is written over) */
}
static void kr_end(int s, float lift);
static void kr_on(int s, int t, int note, float vel, int src, int cx)
{
  if (KS[s].ser >= 0) kr_end(s, 0.5f);               /* (a touch held when a take begins: it ends here, for the ring) */
  KS[s].ser = -1;
  if (!is_live(src) || laying(t) || t < 0 || t >= AG_TRACKS) return;
  int v8 = (int)(vel * 255.0f + 0.5f);
  v8 = v8 < 1 ? 1 : v8 > 255 ? 255 : v8;
  KS[s].ser = kr_ser[t]++; KS[s].t = t; KS[s].last[0] = KS[s].last[1] = KS[s].last[2] = -1000.0f;
  kr_put(t, cx >= 1 && cx <= 4 ? LE_ONX + cx - 1 : LE_ON, KS[s].ser, (note & 127) | v8 << 7);
}
static void kr_end(int s, float lift)
{
  if (s < 0 || KS[s].ser < 0) return;
  kr_put(KS[s].t, LE_OFF, KS[s].ser, (int)(f_clamp(lift, 0.0f, 1.0f) * 65535.0f));
  KS[s].ser = -1;
}
static void kr_expr(int s, int kd, float v)          /* (as lr_expr: a tremble is not kept) */
{
  static const float DB[3] = { 0.04f, 0.012f, 0.02f };
  if (s < 0 || KS[s].ser < 0) return;
  float d = v - KS[s].last[kd];
  if (d < 0) d = -d;
  int end = kd == 1 ? (v <= 0.0f || v >= 1.0f) : v == 0.0f;
  if (d < DB[kd] && !(end && d > 0.0f)) return;
  kr_put(KS[s].t, LE_BEND + kd, KS[s].ser, kd == 0 ? (int)(v * 256.0f) + 32768 : kd == 1 ? (int)(v * 65535.0f) : (int)(v * 32767.0f) + 32768);
  KS[s].last[kd] = v;
}
#endif
static int32_t lay_time(int t) { const ltrack *k = &LK[t]; return k->st == AGL_REC ? k->rel : k->ph; }
static void lr_on(int s, int t, int note, float vel, int src, int cx)   /* touch s began on track t */
{
#ifdef AG_LOOP_SLOTS
  kr_on(s, t, note, vel, src, cx);
#endif
  LR[s].ser = -1;
  if (!is_live(src) || !laying(t)) return;
  ltrack *k = &LK[t];
  if (k->ser >= 0xFFF0u) return;
  int v8 = (int)(vel * 255.0f + 0.5f);
  if (v8 < 1) v8 = 1;
  if (v8 > 255) v8 = 255;
  if (!lev_put(t, cx >= 1 && cx <= 4 ? LE_ONX + cx - 1 : LE_ON, k->ser, (note & 127) | v8 << 7, lay_time(t))) return;
  lrec *r = &LR[s];
  r->ser = k->ser++; r->t = t; r->last[0] = r->last[1] = r->last[2] = -1000.0f;
}
static void lr_end(int s, float lift)                /* touch s let go, or was cut */
{
#ifdef AG_LOOP_SLOTS
  kr_end(s, lift);
#endif
  lrec *r = &LR[s];
  if (r->ser < 0) return;
  if (laying(r->t)) lev_put(r->t, LE_OFF, r->ser, (int)(f_clamp(lift, 0.0f, 1.0f) * 65535.0f), lay_time(r->t));
  r->ser = -1;
}
static void lr_expr(int s, int kd, float v)          /* touch s moved: kd 0 glide (semitones), 1 press, 2 slide */
{
  static const float DB[3] = { 0.04f, 0.012f, 0.02f };   /* less than this is a tremble: not kept */
#ifdef AG_LOOP_SLOTS
  kr_expr(s, kd, v);
#endif
  lrec *r = &LR[s];
  if (s < 0 || r->ser < 0 || !laying(r->t)) return;
  float d = v - r->last[kd];
  if (d < 0) d = -d;
  int end = kd == 1 ? (v <= 0.0f || v >= 1.0f) : v == 0.0f;   /* (a move to an end is always kept) */
  if (d < DB[kd] && !(end && d > 0.0f)) return;
  int val = kd == 0 ? (int)(v * 256.0f) + 32768 : kd == 1 ? (int)(v * 65535.0f) : (int)(v * 32767.0f) + 32768;
  if (lev_put(r->t, LE_BEND + kd, r->ser, val, lay_time(r->t))) r->last[kd] = v;
}
static void lay_release(int t)                       /* a layer ends: what is still held ends in it too */
{
  for (int s = 0; s < AG_TOUCH; s++) if (LR[s].ser >= 0 && LR[s].t == t) lr_end(s, 0.5f);
}
static void lay_forget(int t)                        /* (a layer called off: its touches are laid no more) */
{
  for (int s = 0; s < AG_TOUCH; s++) if (LR[s].t == t) LR[s].ser = -1;
}
static void lay_begin(int t)
{
  ltrack *k = &LK[t];
#ifdef AG_LOOP_SLOTS
  kp_last[t] = -1;                                   /* (UNDO takes back the layer now, not the keep) */
#endif
  int dub = k->bars > 0;
  for (int s = 0; s < AG_TOUCH; s++) LR[s].ser = -1;
  k->ly0[k->nl++] = (uint8_t)k->nlap;
  llap *a = &k->lp[k->nlap++];
  a->ev0 = k->nev; a->n = 0; a->cur = 0; a->layer = (uint8_t)(k->nl - 1); a->open = 1;
  k->ser = 0; k->full = 0; k->target = 0; k->rel = 0; k->ph0 = M ? tp_pos : 0;
  k->st = dub ? AGL_DUB : AGL_REC;
  rec_t = t;
  for (int s = 0; s < AG_TOUCH; s++) {               /* what is held already belongs to it, from where it begins */
    const mtouch *m = &MT[s];
    if (!CT[s].on || CT[s].track != t || !is_live(CT[s].src) || m->mode == MD_FREE) continue;
    lr_on(s, t, m->root, m->vel, CT[s].src, m->cx);
    if (LR[s].ser < 0) continue;
    if (m->bend != 0) lr_expr(s, 0, m->bend);
    if (m->press > 0) lr_expr(s, 1, m->press);
    if (m->slide != 0) lr_expr(s, 2, m->slide);
  }
  say(dub ? SAY_LAYER : SAY_REC, t | k->nl << 4);
}

/* ================================================================ playing ======================================== */
static int lap_find(const ltrack *k, const llap *a, int32_t from)   /* a lap's first event at from or later */
{
  int lo = 0, hi = a->n;
  while (lo < hi) { int mid = (lo + hi) >> 1; if (LEV_T(lev_at(k, a->ev0 + mid)) < from) lo = mid + 1; else hi = mid; }
  return lo;
}
static void ln_end(int t, int j, float lift)
{
  int s = ct_find(SRC_LOOP, t, j);
  if (s >= 0) ct_off(s, lift);
  LN[t][j].on = 0;
}
static int ln_find(int t, int layer, int ser)
{
  for (int j = 0; j < LP_POLY; j++) if (LN[t][j].on && LN[t][j].layer == layer && LN[t][j].ser == ser) return j;
  return -1;
}
static void lp_notes_off(int t, int layer)           /* a track's loop touches let go (layer < 0: every layer's) */
{
  for (int j = 0; j < LP_POLY; j++) if (LN[t][j].on && (layer < 0 || LN[t][j].layer == layer)) ln_end(t, j, 0.5f);
}
static int32_t lp_clock(void) { return tp_pos; }
static void lp_event(int t, int layer, const lev *e, int32_t u, float fpu)   /* u: units into the block */
{
  int at = (int)((float)u * fpu);
  int kd = LEV_K(e), ser = LEV_S(e), val = LEV_V(e), j = ln_find(t, layer, ser);
  if (kd == LE_ON || kd >= LE_ONX) {
    if (ag_prm.tr[t].mute) return;                   /* (a muted track's loop goes round unheard) */
    if (j >= 0) ln_end(t, j, 0.5f);
    for (j = 0; j < LP_POLY && LN[t][j].on; j++) {}
    if (j >= LP_POLY) { j = 0; ln_end(t, 0, 0.5f); }
    ag_note_delay(at); ar_u = u; ar_at = at;        /* (an arp it starts: from where it falls) */
    ct_on_cx(SRC_LOOP, t, j, val & 127, t, (float)(val >> 7) * (1.0f / 255.0f), kd >= LE_ONX ? kd - LE_ONX + 1 : 0);
    ag_note_delay(0); ar_u = 0; ar_at = 0;
    LN[t][j].on = 1; LN[t][j].layer = (uint8_t)layer; LN[t][j].ser = (uint16_t)ser;
    lp_nn++;
    return;
  }
  if (j < 0) return;
  int s = ct_find(SRC_LOOP, t, j);
  if (s < 0) { LN[t][j].on = 0; return; }
  if (kd == LE_OFF) { ct_off(s, (float)val * (1.0f / 65535.0f)); LN[t][j].on = 0; }
  else if (kd == LE_BEND) tn_bend(s, (float)(val - 32768) * (1.0f / 256.0f));
  else if (kd == LE_PRESS) tn_press(s, (float)val * (1.0f / 65535.0f));
  else if (kd == LE_SLIDE) tn_slide(s, (float)(val - 32768) * (1.0f / 32767.0f));
}
/* the events of track t's laps with a phase in [a, b), in time order (a block's few, sorted); off: units into the block
   where a falls; fpu: frames a unit */
static void lp_range(int t, int32_t a, int32_t b, int32_t off, float fpu)
{
  ltrack *k = &LK[t];
  const lev *ev[LP_SORT]; uint8_t ly[LP_SORT];
  int n = 0;
  for (int i = 0; i < k->nlap; i++) {
    llap *p = &k->lp[i];
    if (p->open) continue;
    while (p->cur < p->n) {
      const lev *e = lev_at(k, p->ev0 + p->cur);
      int32_t tt = LEV_T(e);
      if (tt >= b) break;
      p->cur++;
      if (tt < a) continue;
      if (n >= LP_SORT) { lp_event(t, p->layer, e, off + tt - a, fpu); continue; }   /* (more than a block ever holds:
                                                                                           as they come) */
      int q = n++;
      while (q > 0 && LEV_T(ev[q - 1]) > tt) { ev[q] = ev[q - 1]; ly[q] = ly[q - 1]; q--; }
      ev[q] = e; ly[q] = p->layer;
    }
  }
  for (int i = 0; i < n; i++) lp_event(t, ly[i], ev[i], off + LEV_T(ev[i]) - a, fpu);
}
static void laps_top(ltrack *k) { for (int i = 0; i < k->nlap; i++) if (!k->lp[i].open) k->lp[i].cur = 0; }
static void laps_seek(ltrack *k, int first, int32_t from)   /* laps first.. to their first event at from or later */
{
  for (int i = first; i < k->nlap; i++) if (!k->lp[i].open) k->lp[i].cur = lap_find(k, &k->lp[i], from);
}

/* ================================================================ the clock ====================================== */
static void arp_regrid(void)                         /* the clock starts: the arps' grids start with it */
{
  ar_ph = 0; ar_frac = 0;
  for (int t = 0; t < AG_TRACKS; t++) {
    atrack *a = &AT[t];
    if (!a->run) continue;
    for (int l = 0; l < AGA_LAYERS; l++) {
      int32_t steps, tr, len; uint32_t hits;
      agp_arp_layer(t, l, &steps, &hits, &tr, &len);
      a->pos[l] = 0; a->left[l] = len; a->first |= 1 << l;
    }
    a->first_at = 0;
    walk_reset(a);
  }
}
static void clock_start(void)                        /* every loop from its top */
{
  tp_run = 1; tp_pos = 0; beat_u = 0; tp_beat = 0; tp_cin = 0;
  for (int t = 0; t < AG_TRACKS; t++) { lp_notes_off(t, -1); LK[t].ph = 0; laps_top(&LK[t]); }
  arp_regrid();
#ifdef AG_GROOVE
  gv_top();
#endif
}
/* the bars a first take closes on, from how long it was laid: the bar line nearest (1 .. AGL_MAX_BARS) for the first
   loop of all; else M, 2M, 4M or 8M, the nearest */
static int take_bars(const ltrack *k)
{
  float x = (float)k->rel * (1.0f / (float)U_BAR);
  if (!M) {
    int b = (int)(x + 0.5f);
    return b < 1 ? 1 : b > AGL_MAX_BARS ? AGL_MAX_BARS : b;
  }
  int bars = M; float best = 1e9f;
  for (int m = 1; m <= 8; m <<= 1) { float e = f_absf(x - (float)(M * m)); if (e < best) { best = e; bars = M * m; } }
  return bars;
}
#ifdef AG_LOOP_SLOTS
static void lp_rec(int t);
#endif
/* a first take gets its length: its events, laid from where it began, are put round the loop (a lap each time round) */
static void take_finalize(int t, int bars)
{
  ltrack *k = &LK[t];
  int32_t L = bars * U_BAR, p0 = k->ph0, wraps = 0;
  lay_release(t);                                    /* (what is still held ends here, in the take) */
  while (p0 >= L) p0 -= L;
  int first = k->ly0[k->nl - 1];
  llap *a = &k->lp[first];
  int i1 = k->nev;
  a->n = 0; a->open = 0;
  for (int i = a->ev0; i < i1; i++) {
    lev *e = lev_at(k, i);
    int32_t ph = p0 + LEV_T(e) - wraps;
    if (ph >= L) {
      while (ph >= L) { ph -= L; wraps += L; }
      if (k->nlap >= LP_LAPS) { k->nev = i; break; }   /* (no lap left: the rest goes) */
      a = &k->lp[k->nlap++];
      a->ev0 = i; a->n = 0; a->cur = 0; a->layer = (uint8_t)(k->nl - 1); a->open = 0;
    }
    e->w0 = (e->w0 & 0xFF000000u) | (uint32_t)ph;
    a->n++;
  }
  trk_trim(k);
  int32_t now = p0 + k->rel - wraps;                 /* where the loop is now */
  while (now >= L) now -= L;
  k->bars = bars; k->ph = now; k->st = AGL_PLAY; k->target = 0; rec_t = -1;
  LP_CHANGED();
  if (!M) {                                          /* the first loop: the clock's top is where it began */
    M = bars; tp_pos = k->rel;
    while (tp_pos >= 8 * M * U_BAR) tp_pos -= 8 * M * U_BAR;
  }
  laps_seek(k, first, now + 1);                      /* (what was just laid was just heard: from the next time round) */
  say(SAY_LOOP, t | bars << 4);
#ifdef AG_LOOP_SLOTS
  if (rec_nx >= 0 && tp_run) { int n = rec_nx; rec_nx = -1; lp_rec(n); }   /* (the take handed over begins here) */
#endif
}
#ifdef AG_LOOP_SLOTS
static void dub_close_(int t, int code);
static void dub_close(int t, int code)               /* (native) a layer that closes for any reason hands over too:
                                                        a take asked for begins where it closes */
{
  dub_close_(t, code);
  if (rec_nx >= 0 && rec_t < 0 && tp_run) { int n = rec_nx; rec_nx = -1; lp_rec(n); }
}
static void dub_close_(int t, int code)
#else
static void dub_close(int t, int code)               /* a layer laid over a loop closes (REC, or out of room) */
#endif
{
  ltrack *k = &LK[t];
  lay_release(t);
  llap *a = &k->lp[k->nlap - 1];
  a->open = 0; a->cur = lap_find(k, a, k->ph + 1);
  k->st = AGL_PLAY; rec_t = -1;
  int first = k->ly0[k->nl - 1], n = 0;
  for (int i = first; i < k->nlap; i++) n += k->lp[i].n;
  if (!n) {                                          /* nothing was played: no layer */
    k->nlap = first; k->nev = k->lp[first].ev0; k->nl--; trk_trim(k);
    say(SAY_NOTHING_LAID, t);
    return;
  }
  LP_CHANGED();
  say(code, t | k->nl << 4);
}
static void layer_drop(int t)                        /* the last layer goes (its notes let go) */
{
  ltrack *k = &LK[t];
  int first = k->ly0[k->nl - 1];
  lp_notes_off(t, k->nl - 1);
  k->nev = k->lp[first].ev0; k->nlap = first; k->nl--;
  trk_trim(k);
}
static void lp_none_left(void)                       /* no loop left: the clock stops, the next loop sets the bars */
{
  if (lp_any() || rec_t >= 0) return;
  M = 0;
#ifdef AG_GROOVE
  if (gv_run) return;                                /* (the groove plays on: its clock runs) */
#endif
  tp_run = 0; tp_cin = 0;
}
static void lay_cancel(int t)                        /* the layer being laid, or the count-in, is called off */
{
  ltrack *k = &LK[t];
#ifdef AG_LOOP_SLOTS
  rec_nx = -1;
#endif
  if (k->st == AGL_ARMED) { tp_cin = 0; k->st = k->bars ? AGL_PLAY : AGL_EMPTY; rec_t = -1; lp_none_left(); return; }
  lay_forget(t);
  layer_drop(t);
  k->target = 0; rec_t = -1;
  k->st = k->bars ? AGL_PLAY : AGL_EMPTY;
  if (!k->bars) { k->nl = 0; k->nlap = 0; k->nev = 0; trk_trim(k); }
  lp_none_left();
}
#ifdef AG_LOOP_SLOTS
static void sl_swap(int t, int s);
#endif
static void clock_stop(void)
{
#ifdef AG_LOOP_SLOTS
  rec_nx = -1;                                       /* (a take handed over does not begin: the clock stops) */
#endif
  if (rec_t >= 0) {                                  /* what is being laid closes as REC would close it */
    int r = rec_t;
    ltrack *k = &LK[r];
    if (k->st == AGL_ARMED) lay_cancel(r);
    else if (k->st == AGL_DUB) dub_close(r, SAY_LAYER_DONE);
    else if (k->st == AGL_REC) take_finalize(r, k->target ? k->target : take_bars(k));
  }
  tp_run = 0; tp_cin = 0;
  for (int t = 0; t < AG_TRACKS; t++) lp_notes_off(t, -1);
#ifdef AG_LOOP_SLOTS
  for (int t = 0; t < AG_TRACKS; t++) if (lk_q[t] >= 0) sl_swap(t, lk_q[t]);   /* (what was queued: in now, stopped) */
#endif
#ifdef AG_GROOVE
  gv_halt();
#endif
}

/* ================================================================ the panel ====================================== */
static void lp_rec(int t)                            /* REC: what is being laid closes; else track t's loop is laid */
{
#ifdef AG_LOOP_SLOTS
  if (rec_t >= 0 && (t & 3) != rec_t) {              /* REC for another track: a hand-over */
    int r = rec_t;
    t &= 3;
    if (LK[r].st == AGL_ARMED) { lay_cancel(r); lp_rec(t); return; }   /* (counted in: the other track is, instead) */
    if (rec_nx == t) { rec_nx = -1; say(SAY_CANCELLED, t); return; }   /* (asked again: it is not handed over) */
    rec_nx = t;
    if (LK[r].st == AGL_REC && !LK[r].target) {      /* a first take: it closes on its bar, as REC closes it */
      int bars = take_bars(&LK[r]);
      if (LK[r].rel >= bars * U_BAR) { take_finalize(r, bars); return; }
      LK[r].target = bars;
    }
    say(SAY_CLOSES, r | (LK[r].st == AGL_REC ? LK[r].target : 0) << 4);   /* (a layer: on the next bar line, lp_advance) */
    return;
  }
#endif
  if (rec_t >= 0) {
    int r = rec_t;
    ltrack *k = &LK[r];
    if (k->st == AGL_ARMED) { lay_cancel(r); say(SAY_CANCELLED, r); }
    else if (k->st == AGL_DUB) dub_close(r, SAY_LAYER_DONE);
    else if (k->st == AGL_REC) {
      if (k->target) { say(SAY_CLOSES, r | k->target << 4); return; }
      int bars = take_bars(k);
      if (k->rel >= bars * U_BAR) take_finalize(r, bars);
      else { k->target = bars; say(SAY_CLOSES, r | bars << 4); }
    }
    return;
  }
  ltrack *k = &LK[t & 3];
  t &= 3;
  if (k->nl >= AGL_LAYERS) { say(SAY_LAYERS_FULL, t); return; }
  if (k->nlap >= LP_LAPS - 2 || room(k) < 4 * LP_CH) { say(SAY_FULL, t); return; }
  demo_stop();                                       /* (the phrase gives the track up) */
  if (tp_run) { lay_begin(t); return; }
  if (agp_set.click == AGL_CLICK_OFF) { clock_start(); lay_begin(t); return; }
  k->st = AGL_ARMED; rec_t = t; tp_cin = U_BAR;      /* a bar of clicks first */
  say(SAY_ARMED, t);
}
#ifdef AG_LOOP_SLOTS
static int kp_undo(int t);
#endif
static void lp_undo(int t)
{
  ltrack *k = &LK[t & 3];
  t &= 3;
#ifdef AG_LOOP_SLOTS
  if (kp_undo(t)) return;
#endif
  if (rec_t == t) { lay_cancel(t); say(SAY_CANCELLED, t); return; }
  if (!k->nl) { say(SAY_NOTHING_OFF, t); return; }
  layer_drop(t);
  LP_CHANGED();
  if (!k->nl) { k->bars = 0; k->st = AGL_EMPTY; k->nlap = 0; k->nev = 0; trk_trim(k); lp_none_left(); }
  say(SAY_UNDONE, t | k->nl << 4);
}
static void lp_clear(int t, int quiet)
{
  ltrack *k = &LK[t & 3];
  t &= 3;
  if (rec_t == t) lay_cancel(t);
  if (!k->nl && !quiet) { say(SAY_EMPTY, t); return; }
#ifdef AG_LOOP_SLOTS
  if (kp_last[t] == lk_slot[t]) kp_last[t] = -1;
#endif
  lp_notes_off(t, -1);
  LP_CHANGED();
  k->bars = 0; k->nl = 0; k->nlap = 0; k->nev = 0; k->st = AGL_EMPTY; k->target = 0;
  trk_trim(k);
  lp_none_left();
  if (!quiet) say(SAY_CLEARED, t);
}
#ifdef AG_LOOP_SLOTS
static void sl_clear_all(void)                       /* every slot's loop goes (not the ones that play: lp_clear) */
{
  for (int t = 0; t < AG_TRACKS; t++) {
    for (int s = 0; s < AGL_SLOTS; s++) {
      ltrack *k = &LS[t][s];
      if (s == lk_slot[t] || (!k->nch && !k->bars)) continue;   /* (a take in which nothing was played has bars and
                                                        no memory: it is a loop, and goes too) */
      k->nev = 0; trk_trim(k);
      memset(k, 0, sizeof *k);
    }
    lk_q[t] = -1; lk_in[t] = -1; kp_last[t] = -1;
  }
}
#endif
static void lp_clear_all(void)
{
  if (rec_t >= 0) lay_cancel(rec_t);
#ifdef AG_LOOP_SLOTS
  sl_clear_all();
#endif
  for (int t = 0; t < AG_TRACKS; t++) lp_clear(t, 1);
  M = 0; tp_run = 0; tp_cin = 0;
  say(SAY_ALL_CLEARED, 0);
}
static void lp_transport(int on)
{
  if (on && !tp_run) {
    if (!lp_any()) { say(SAY_EMPTY, sel); return; }
    if (rec_t >= 0 && LK[rec_t].st == AGL_ARMED) lay_cancel(rec_t);
    clock_start(); say(SAY_PLAY, 0);
  } else if (!on && (tp_run || tp_cin)) {
    clock_stop(); say(SAY_STOP, 0);
  }
}
/* the buttons, read in the 1 kHz tick (a REC that starts a take comes when it was pressed, not a frame of the screen
   later). REC tapped: record, close, a layer; held a second: the last layer off, or what is being laid called off. A
   track with a loop, nothing being laid, starts a layer when REC comes up, so a hold never lays one. FX + REC: the
   selected track's loop goes. PLAY: the phrase stops; else the loops stop, or play from the top; with no loop, the
   phrase plays. FX + PLAY, and again within 2.5 s: every loop goes. (As FINGERPAINT's.) */
static void demo_go(void);
static void lp_btn_rec(int down, int fx)
{
  if (down && fx) { lp_hold.skip = 1; lp_hold.down = 0; lp_clear(sel, 0); return; }
  if (!down && lp_hold.skip) { lp_hold.skip = 0; return; }
  if (down) {
    int t = rec_t >= 0 ? rec_t : sel;
    lp_hold.down = 1; lp_hold.fired = 0; lp_hold.t0 = now; lp_hold.t = t;
    lp_hold.defer = rec_t < 0 && LK[t].bars > 0;
    if (!lp_hold.defer) lp_rec(t);
  } else if (lp_hold.down) {
    if (lp_hold.defer && !lp_hold.fired) lp_rec(lp_hold.t);
    lp_hold.down = 0;
  }
}
static void lp_btn_play(int down, int fx)
{
  if (!down) return;
  if (fx) {
    if (lp_ca_arm && now - lp_ca_t <= (uint32_t)(SR * 2.5f)) { lp_ca_arm = 0; lp_clear_all(); }
    else if (!lp_any() && rec_t < 0) say(SAY_NO_LOOPS, 0);
    else { lp_ca_arm = 1; lp_ca_t = now; say(SAY_CLEAR_ASK, 0); }
    return;
  }
  if (demo_on) { demo_stop(); say(SAY_PHRASE, 0); return; }
  if (tp_run || tp_cin) { lp_transport(0); return; }
  if (lp_any()) { lp_transport(1); return; }
  demo_go(); say(SAY_PHRASE, 1);
}
static void lp_hold_tick(void)                       /* REC held a second */
{
  if (lp_hold.down && !lp_hold.fired && now - lp_hold.t0 >= (uint32_t)SR) { lp_hold.fired = 1; lp_undo(lp_hold.t); }
  if (lp_ca_arm && now - lp_ca_t > (uint32_t)(SR * 2.5f)) lp_ca_arm = 0;
}
/* the player's own: a track's touches were cut (its sound changed, or everything stopped): its loop touches are gone */
static void lp_track_cut(int t) { for (int j = 0; j < LP_POLY; j++) LN[t & 3][j].on = 0; }

#ifdef AG_LOOP_SLOTS
/* ================================================================ the slots (native) ============================= */
static void sl_swap(int t, int s)                    /* track t plays slot s, from its first bar: the loop before lets
                                                        go, and waits in its slot as it is */
{
  int c = lk_slot[t];
  lk_q[t] = -1;
  if (s == c || s < 0 || s >= AGL_SLOTS) return;
  lp_notes_off(t, -1);
  LS[t][c] = LK[t];
  LK[t] = LS[t][s];
  memset(&LS[t][s], 0, sizeof LS[t][s]);
  lk_slot[t] = (int8_t)s;
  LP_CHANGED();
  ltrack *k = &LK[t];
  k->ph = 0; k->rel = 0; k->target = 0; laps_top(k);
  k->st = k->bars ? AGL_PLAY : AGL_EMPTY;
}
static void lp_queue(int t, int s)                   /* PE_QUEUE */
{
  t &= 3;
  if (s >= 128 && s - 128 < AGL_SLOTS) s = lk_q[t] == s - 128 ? -1 : s - 128;   /* (+128: asked again calls it off,
                                                        judged here, in the order the asks came) */
  if (s < 0 || s >= AGL_SLOTS || s == lk_slot[t]) { lk_q[t] = -1; return; }
  lk_q[t] = (int8_t)s;
  if (!tp_run && rec_t != t) sl_swap(t, s);          /* (the clock stopped: at once) */
}
static void lp_clear_slot(int t, int s)              /* PE_CLEAR_SLOT: a slot's loop goes, the one that plays or one
                                                        that waits */
{
  t &= 3;
  if (s < 0 || s >= AGL_SLOTS) return;
  if (s == lk_slot[t]) { lp_clear(t, 0); return; }
  ltrack *k = &LS[t][s];
  if (!k->bars) { say(SAY_EMPTY, t); return; }
  LP_CHANGED();
  k->nev = 0; trk_trim(k);
  memset(k, 0, sizeof *k);
  if (lk_q[t] == s) lk_q[t] = -1;
  if (kp_last[t] == s) kp_last[t] = -1;
  lp_none_left();
  say(SAY_CLEARED, t);
}
static void lp_queue_set(int s)                      /* PE_QUEUE_SET */
{
  if (s < 0 || s >= AGL_SLOTS) return;
  for (int t = 0; t < AG_TRACKS; t++) if (sl_bars(t, s)) lp_queue(t, s);
}

/* ---- "Keep that" (PE_KEEP): the phrase just played on a track, not laid by REC, becomes a loop in its next free slot.
   The phrase: the touches since the last rest of a bar or more (none: since what was kept last, or as far as the ring
   goes). It starts on the bar line before its first touch (a touch a sixteenth or less before a line counts from that
   line, at its very top); with the clock stopped its first touch is beat one. It goes round in as many bars as it takes
   (or as it was asked): 1, 2, 4 or 8, or with loops already M, 2M, 4M or 8M; a longer one keeps its last bars. Into
   the slot that plays if that is empty (then it plays on at once, in time; the clock stopped: it starts, as if the
   phrase had been laid), else the next empty one after it (it waits there; none: nothing kept). Never the same touches
   twice; UNDO takes it back (until a layer is laid on that track). */
#define KP_EARLY (U_BEAT / 4)
static void kr_init(void)
{
  memset(KS, 0, sizeof KS);
  for (int s = 0; s < AG_TOUCH; s++) KS[s].ser = -1;
  for (int t = 0; t < AG_TRACKS; t++) { kr_w[t] = kr_from[t] = 0; kr_ser[t] = 0; kp_last[t] = -1; kp_prev[t] = 0; }
  kc_now = kc_du = 0; kc_frac = 0;
}
static int kp_bars(int want)                         /* the bars a kept loop goes round in, for a phrase of want */
{
  int base = M ? M : 1, b = base;
  while (b < want && b < 8 * base) b <<= 1;
  return b;
}
static int kp_keep(int t, int ask)
{
  t &= 3;
  if (rec_t == t) { say(SAY_NOTHING_LAID, t); return -1; }   /* (being laid, or counted in: REC has it) */
  uint32_t w = kr_w[t], i0 = kr_from[t];
  /* the last phrase: from the last ON after a rest of a bar or more (nothing held, a bar long) */
  uint16_t held[LP_POLY]; int nh = 0, has = 0; uint32_t pb = 0, last_up = 0;
  for (uint32_t i = i0; i != w; i++) {
    const krev *e = &KRV[t][i & (KR_N - 1)];
    int ser = (int)(e->w1 >> 16);
    if (e->k == LE_ON || e->k >= LE_ONX) {
      if (!nh && (!has || (int32_t)(e->u - last_up) >= U_BAR)) { pb = i; has = 1; }
      if (nh < LP_POLY) held[nh++] = (uint16_t)ser;
    } else if (e->k == LE_OFF) {
      for (int j = 0; j < nh; j++) if (held[j] == ser) { held[j] = held[--nh]; if (!nh) last_up = e->u; break; }
    }
  }
  if (!has) { say(SAY_NOTHING_LAID, t); return -1; }
  /* where it starts, and how long it is */
  const krev *f = &KRV[t][pb & (KR_N - 1)];
  uint32_t S = f->u;
  if (f->bp >= 0) S = f->bp > U_BAR - KP_EARLY ? f->u + (uint32_t)(U_BAR - f->bp) : f->u - (uint32_t)f->bp;
  uint32_t E = nh ? kc_now : KRV[t][(w - 1) & (KR_N - 1)].u;
  int32_t span = (int32_t)(E - S);
  int need = span <= 0 ? 1 : (int)((span + U_BAR - 1) / U_BAR);
  int bars = kp_bars(ask > 0 ? ask : need);
  if (need > bars) S += (uint32_t)((need - bars) * U_BAR);   /* (longer than it can be: its last bars) */
  int32_t L = bars * U_BAR;
  /* the slot: the one that plays if it is empty, else the next empty one */
  int c = lk_slot[t], slot = -1;
  if (!LK[t].bars) slot = c;
  else for (int d = 1; d < AGL_SLOTS && slot < 0; d++) { int q = (c + d) % AGL_SLOTS; if (!LS[t][q].bars) slot = q; }
  if (slot < 0) { say(SAY_SLOTS_FULL, t); return -1; }
  /* the loop: its touches from the phrase's, in time. A touch begun before S (more than a sixteenth) and still
     sounding there begins at the top, as it was at S: its last bend, press and slide before S with it. */
  ltrack nk; memset(&nk, 0, sizeof nk);
  uint16_t on[64]; int non = 0, n = 0, kept = 0;        /* (on: its touches still down, as the loop is made) */
  struct { uint16_t ser; uint8_t k, has; uint32_t w1, x[3]; } pre[64];   /* (begun before S, not let go yet) */
  int npre = 0, room_ok = 1;
  for (uint32_t i = pb; ; i++) {
    const krev *e = i != w ? &KRV[t][i & (KR_N - 1)] : 0;
    int32_t ph = e ? (int32_t)(e->u - S) : L;
    if (e && ph < 0 && !(e->k == LE_ON || e->k >= LE_ONX)) {   /* (before S: a held touch's moves and ends) */
      int ser = (int)(e->w1 >> 16), q = 0;
      while (q < npre && pre[q].ser != ser) q++;
      if (q < npre) {
        if (e->k == LE_OFF) { pre[q] = pre[--npre]; continue; }
        pre[q].x[e->k - LE_BEND] = e->w1; pre[q].has |= (uint8_t)(1 << (e->k - LE_BEND)); continue;
      }
    }
    if (e && ph < -KP_EARLY && (e->k == LE_ON || e->k >= LE_ONX)) {
      if (npre < 64) { pre[npre].ser = (uint16_t)(e->w1 >> 16); pre[npre].k = e->k; pre[npre].w1 = e->w1;
        pre[npre].has = 0; npre++; }
      continue;
    }
    if (npre && (!e || ph >= 0)) {                   /* (at S: what is held there begins) */
      for (int q = 0; q < npre && room_ok; q++) {
        if (non >= 64) break;
        for (int x = -1; x < 3; x++) {
          if (x >= 0 && !(pre[q].has >> x & 1)) continue;
          if (nk.nev >= nk.nch * LP_CH) { if (nfree <= 1) { room_ok = 0; break; } nk.ch[nk.nch++] = lfree[--nfree]; }
          lev *v = &LEV[nk.ch[nk.nev >> 6]][nk.nev & (LP_CH - 1)];
          v->w0 = x < 0 ? (uint32_t)pre[q].k << 24 : (uint32_t)(LE_BEND + x) << 24;
          v->w1 = x < 0 ? pre[q].w1 : pre[q].x[x];
          nk.nev++; n++;
          if (x < 0) { on[non++] = pre[q].ser; kept++; }
        }
      }
      npre = 0;
    }
    if (!e || !room_ok) break;
    int ser = (int)(e->w1 >> 16), j = -1;
    for (int q = 0; q < non; q++) if (on[q] == ser) j = q;
    if (e->k == LE_ON || e->k >= LE_ONX) {
      if (ph >= L || non >= 64) continue;
      j = non++; on[j] = (uint16_t)ser; kept++;
    } else if (j < 0) continue;
    if (ph < 0) ph = 0;
    if (ph >= L) { if (e->k == LE_OFF) { ph = L - 1; } else continue; }
    if (nk.nev >= nk.nch * LP_CH) {
      if (nfree <= 1) break;                         /* (no room: what fits) */
      nk.ch[nk.nch++] = lfree[--nfree];
    }
    lev *v = &LEV[nk.ch[nk.nev >> 6]][nk.nev & (LP_CH - 1)];
    v->w0 = (uint32_t)ph | (uint32_t)e->k << 24; v->w1 = e->w1;
    nk.nev++; n++;
    if (e->k == LE_OFF) on[j] = on[--non];
  }
  int32_t end = nh ? (int32_t)(kc_now - S) : L - 1;   /* (what is still held lets go where it is now, or at the end) */
  if (end >= L) end = L - 1;
  if (end < 0) end = 0;
  for (int q = 0; q < non; q++) {
    if (nk.nev >= nk.nch * LP_CH) { if (nfree <= 0) break; nk.ch[nk.nch++] = lfree[--nfree]; }
    lev *v = &LEV[nk.ch[nk.nev >> 6]][nk.nev & (LP_CH - 1)];
    int32_t last = nk.nev ? LEV_T(&LEV[nk.ch[(nk.nev - 1) >> 6]][(nk.nev - 1) & (LP_CH - 1)]) : 0;
    v->w0 = (uint32_t)(end > last ? end : last) | (uint32_t)LE_OFF << 24; v->w1 = (uint32_t)on[q] << 16 | 32768u;
    nk.nev++; n++;
  }
  if (!kept) { nk.nev = 0; trk_trim(&nk); say(SAY_NOTHING_LAID, t); return -1; }
  nk.bars = bars; nk.nl = 1; nk.nlap = 1; nk.ly0[0] = 0;
  nk.lp[0].ev0 = 0; nk.lp[0].n = n; nk.lp[0].cur = 0; nk.lp[0].layer = 0; nk.lp[0].open = 0;
  nk.st = AGL_PLAY;
  kp_prev[t] = kr_from[t]; kr_from[t] = w; kp_last[t] = (int8_t)slot;
  if (!M) M = bars;
  LP_CHANGED();
  if (slot != c) { LS[t][slot] = nk; say(SAY_KEPT, t | slot << 4 | bars << 8); return slot; }
  lp_notes_off(t, -1);
  LK[t].nev = 0; trk_trim(&LK[t]);
  LK[t] = nk;
  ltrack *k = &LK[t];
  int32_t now = (int32_t)(kc_now - S);
  if (now < 0) now = 0;
  if (tp_run && tp_cin <= 0) {                       /* plays on, in time, from what comes next */
    while (now >= L) now -= L;
    k->ph = now; laps_seek(k, 0, now + 1);
  } else if (!tp_cin) {                              /* the clock starts, as if the phrase had been laid */
    clock_start();
    int32_t top = 8 * M * U_BAR, bu;
    while (now >= top) now -= top;
    tp_pos = now; bu = now;
    while (bu >= U_BAR) bu -= U_BAR;
    tp_beat = 0; beat_u = bu;
    while (beat_u >= U_BEAT) { beat_u -= U_BEAT; tp_beat++; }
    for (int u = 0; u < AG_TRACKS; u++) {
      ltrack *x = &LK[u];
      if (!x->bars) continue;
      int32_t p = now, Lx = L_of(x);
      while (p >= Lx) p -= Lx;
      x->ph = p; laps_seek(x, 0, u == t ? p + 1 : p);
    }
  }
  say(SAY_KEPT, t | slot << 4 | bars << 8);
  return slot;
}
static int kp_undo(int t)                            /* UNDO after a keep: it goes, its touches can be kept again */
{
  int s = kp_last[t];
  if (s < 0 || rec_t == t) return 0;
  kp_last[t] = -1;
  ltrack *k = s == lk_slot[t] ? &LK[t] : &LS[t][s];
  if (s == lk_slot[t]) lp_notes_off(t, -1);
  LP_CHANGED();
  k->nev = 0; trk_trim(k);
  memset(k, 0, sizeof *k);
  kr_from[t] = kr_w[t] - kp_prev[t] > KR_N ? kr_w[t] - KR_N : kp_prev[t];   /* (what the ring still holds of them) */
  lp_none_left();
  say(SAY_UNDONE, t);
  return 1;
}
#endif

/* ================================================================ every block ==================================== */
/* the clock moves on by the block before: the count-in ends, a first take reaches its bars, a layer goes round */
static void lp_advance(void)
{
  int32_t du = tp_du;
  tp_du = 0;
  if (nfree < 0) pool_init();
#ifdef AG_LOOP_SLOTS
  kc_now += kc_du; kc_du = 0;                        /* (with the loops' clock: the same units, the same moment) */
#endif
  if (tp_cin > 0) {
    tp_cin -= du;
    if (tp_cin <= 0) {                               /* the count-in's bar is over: the clock starts, the take begins */
      int r = rec_t;
      clock_start();
      if (r >= 0 && LK[r].st == AGL_ARMED) lay_begin(r);
    }
    return;
  }
  if (!tp_run || du <= 0) return;
#ifdef AG_LOOP_SLOTS
  int bar_line = tp_beat * U_BEAT + beat_u + du >= U_BAR;   /* (the block before crossed a bar line of the clock) */
#endif
  beat_u += du;
  while (beat_u >= U_BEAT) { beat_u -= U_BEAT; tp_beat = (tp_beat + 1) & 3; }
  tp_pos += du;
  if (M) while (tp_pos >= 8 * M * U_BAR) tp_pos -= 8 * M * U_BAR;
  for (int t = 0; t < AG_TRACKS; t++) {
    ltrack *k = &LK[t];
#ifdef AG_LOOP_SLOTS
    if (lk_in[t] >= 0) { k->ph = lk_in[t]; lk_in[t] = -1; continue; }   /* (a slot that came in: where it is now) */
#endif
    if (k->st == AGL_REC) {
      k->rel += du;
      int cap = M ? 8 * M : AGL_MAX_BARS;
      if (k->full && !k->target) { k->full = 0; k->target = take_bars(k); say(SAY_FULL, t); }
      if (k->target && k->rel >= k->target * U_BAR) take_finalize(t, k->target);
      else if (k->rel >= cap * U_BAR) take_finalize(t, cap);
      continue;
    }
    if (!k->bars) continue;
    int32_t L = L_of(k);
    k->ph += du;
    if (k->ph < L) {
      if (k->st == AGL_DUB && k->full) { k->full = 0; dub_close(t, SAY_FULL); }
      continue;
    }
    while (k->ph >= L) k->ph -= L;
    if (k->st == AGL_DUB) {                          /* the layer being laid goes round: what it laid plays from now */
      llap *a = &k->lp[k->nlap - 1];
      if (k->full) { k->full = 0; dub_close(t, SAY_FULL); continue; }
      if (a->n) {
        if (k->nlap >= LP_LAPS) { dub_close(t, SAY_FULL); continue; }
        a->open = 0; a->cur = lap_find(k, a, k->ph);
        llap *b = &k->lp[k->nlap++];
        b->ev0 = k->nev; b->n = 0; b->cur = 0; b->layer = a->layer; b->open = 1;
      }
    }
  }
#ifdef AG_LOOP_SLOTS
  if (bar_line && rec_nx >= 0 && rec_t >= 0 && LK[rec_t].st == AGL_DUB) {   /* a layer handed over closes on the bar
                                                        line, and the other track's take begins there */
    int n = rec_nx;
    rec_nx = -1; dub_close(rec_t, SAY_LAYER_DONE); lp_rec(n);
  }
#endif
}

/* the clicks and the loops' events that fall in this block; the arps' ticks when the clock leads them */
static void lp_block(int frames)
{
  float tempo = ag_prm.tempo < 40.0f ? 40.0f : ag_prm.tempo > 240.0f ? 240.0f : ag_prm.tempo;
  float upf = tempo * (float)U_BEAT / (60.0f * SR), fpu = 1.0f / upf;
  int ck = agp_set.click;
  if (ar_lead >= 0 && !(tp_run && tp_cin <= 0)) ar_frac = (float)(tp_pos & 255) * (1.0f / 256.0f);   /* (the clock
                                                       stopped: the arps keep its time on their own) */
  ar_lead = -1;
  if (tp_run && tp_cin <= 0) ar_lead = 0;            /* (the arps are on the clock's grid before its events come) */
  if (tp_cin > 0 || tp_run) {
    float x = (float)frames * upf + tp_frac;
    int32_t du = (int32_t)x;
    tp_frac = x - (float)du;
    tp_du = du;
    if (tp_cin > 0) {                                /* the count-in: a click a beat, the first one higher */
      int32_t c = U_BAR - tp_cin, b = 0, off;
      while (c - b >= U_BEAT) b += U_BEAT;           /* (c - b: units into the count-in's beat) */
      off = c == b ? 0 : b + U_BEAT - c;
      if (off < du && ck != AGL_CLICK_OFF) ag_click((int)((float)off * fpu), c + off == 0);
    } else {
      int on = ck == AGL_CLICK_ON || (ck == AGL_CLICK_REC && rec_t >= 0 && (LK[rec_t].st == AGL_REC || LK[rec_t].st == AGL_DUB));
      int32_t off = beat_u == 0 ? 0 : U_BEAT - beat_u;
      if (on && off < du) ag_click((int)((float)off * fpu), (beat_u == 0 ? tp_beat : (tp_beat + 1) & 3) == 0);
      for (int t = 0; t < AG_TRACKS; t++) {
        ltrack *k = &LK[t];
#ifdef AG_LOOP_SLOTS
        if (lk_q[t] >= 0 && rec_t != t) {            /* a slot queued: does the bar line fall in this block? */
          int32_t bu = tp_beat * U_BEAT + beat_u, ub = bu ? U_BAR - bu : 0;
          if (ub < du) {
            if (k->bars && ub > 0) {                 /* the loop before, up to the line */
              int32_t L = L_of(k), a = k->ph, b = a + ub;
              if (b < L) lp_range(t, a, b, 0, fpu);
              else { lp_range(t, a, L, 0, fpu); laps_top(k); lp_range(t, 0, b - L, L - a, fpu); }
            }
            sl_swap(t, lk_q[t]);                     /* the new one from its first bar, from the line on */
            if (k->bars) lp_range(t, 0, du - ub, ub, fpu);
            lk_in[t] = du - ub;
            continue;
          }
        }
#endif
        if (!k->bars || k->st == AGL_REC) continue;
        int32_t L = L_of(k), a = k->ph, b = a + du;
        if (b < L) lp_range(t, a, b, 0, fpu);       /* (a block that ends right on the loop's end goes round too: else
                                                        the laps start again nowhere, and the loop is silent from then on) */
        else { lp_range(t, a, L, 0, fpu); laps_top(k); lp_range(t, 0, b - L, L - a, fpu); }
      }
#ifdef AG_GROOVE
      gv_block(du, fpu);
#endif
#ifdef AG_LOOP_SLOTS
      kc_du = (uint32_t)du;
#endif
      ar_lead = (int)(((tp_pos + du) >> 8) - (tp_pos >> 8));   /* the arps' ticks: the clock's, in this block */
      ar_t0 = (float)(((tp_pos >> 8) + 1) * 256 - tp_pos) * fpu; ar_dt = 256.0f * fpu;
    }
  } else tp_du = 0;
#ifdef AG_LOOP_SLOTS
  if (!(tp_run && tp_cin <= 0)) {                    /* (the clock stopped, or counting in: the tempo's own units) */
    float x = (float)frames * upf + kc_frac;
    kc_du = (uint32_t)x; kc_frac = x - (float)kc_du;
  }
#endif
  /* for the screen */
  int lmax = 0, bar = 0;
  for (int t = 0; t < AG_TRACKS; t++) {
    ltrack *k = &LK[t];
    agp_st.lp_st[t] = k->st; agp_st.lp_bars[t] = k->bars; agp_st.lp_layers[t] = k->nl;
    agp_st.lp_pos[t] = k->bars && tp_run ? (int32_t)((float)k->ph * 256.0f / (float)L_of(k)) : 0;
    if (k->bars > lmax) { lmax = k->bars; bar = (int)((float)k->ph * (1.0f / (float)U_BAR)) + 1; }
  }
  if (rec_t >= 0 && LK[rec_t].st == AGL_REC) bar = (int)((float)LK[rec_t].rel * (1.0f / (float)U_BAR)) + 1;
  agp_st.tp_run = tp_run; agp_st.tp_bar = bar; agp_st.tp_beat = tp_beat + 1;
  agp_st.tp_count = tp_cin > 0 ? (int32_t)((float)tp_cin * (1.0f / (float)U_BEAT) + 0.999f) : 0;
  agp_st.lp_rec = rec_t; agp_st.lp_target = rec_t >= 0 ? LK[rec_t].target : 0;
  agp_st.lp_mem = nfree < 0 ? 0 : (int32_t)((float)(LP_CHUNKS - nfree) * (100.0f / (float)LP_CHUNKS) + 0.5f);
  agp_st.lp_any = lp_any(); agp_st.lp_notes = lp_nn;
#ifdef AG_LOOP_SLOTS
  int qd = 0;
  for (int t = 0; t < AG_TRACKS; t++) {
    agp_st.lp_slot[t] = lk_slot[t]; agp_st.lp_queued[t] = lk_q[t];
    if (lk_q[t] >= 0 && rec_t != t) qd = 1;          /* (a track being laid keeps its slot: no switch on that line) */
    for (int s = 0; s < AGL_SLOTS; s++) agp_st.lp_sbars[t][s] = sl_bars(t, s);
  }
  int32_t bu = tp_beat * U_BEAT + beat_u;
  agp_st.lp_switch = qd && tp_run && tp_cin <= 0 ? (float)(U_BAR - bu) * (1.0f / (float)U_BEAT) : -1.0f;
  agp_st.lp_m = M; agp_st.lp_next = rec_nx;
  agp_st.lp_take = rec_t >= 0 && LK[rec_t].st == AGL_REC ? (LK[rec_t].target ? LK[rec_t].target : take_bars(&LK[rec_t])) : 0;
#endif
}

/* ================================================================ keeping (0.9) ================================== */
/* The loops as bytes (ag_play.h agp_keep_*), to keep them through a power-off (app.c: the FM-1's flash, SAVE held) or a
   page that reloads (the iPad). Only closed loops: nothing while a take or a layer is being laid, or a count-in runs.
   Little-endian 32-bit words (the FM-1, the host and WebAssembly are all little-endian):
     the head  4 words: "AGLK"; the version (1) | the tracks with a loop (bit t) << 8 | M << 16; the events in all; 0
     a track   (each with a loop, in order) 4 words: its bars | its layers << 8 | its laps << 16; its events; 0; 0
               its layers' first laps: AGL_LAYERS bytes (0 past the last layer)
               its laps, 2 words each: its first event | its layer << 24; its events
               its events, 2 words each, as they are in memory (lev)
   A loaded image is checked whole before it counts: every number in range, the laps one after another and each in
   time, every event's phase inside its loop. */
#define KP_MAGIC 0x4B4C4741u                         /* "AGLK" */
#define KP_VER 1u
static int kp_has(int t) { return LK[t].bars > 0 && LK[t].nl > 0; }
static uint32_t kp_mask(void) { uint32_t m = 0; for (int t = 0; t < AG_TRACKS; t++) if (kp_has(t)) m |= 1u << t; return m; }
int agp_keep_size(void)
{
  if (rec_t >= 0 || tp_cin > 0) return -1;
  int n = 0;
  for (int t = 0; t < AG_TRACKS; t++) if (kp_has(t)) n += 16 + AGL_LAYERS + 8 * (LK[t].nlap + LK[t].nev);
  return n ? 16 + n : 0;
}
typedef struct { uint8_t *d; uint32_t off, at; int got, n; } kp_cur;   /* a read: where it is, and the image's piece */
static void kp_put(kp_cur *c, const void *src, uint32_t len)   /* the next piece of the image: what of it the read wants */
{
  const uint8_t *s = (const uint8_t *)src;
  if (c->got < c->n && c->off >= c->at && c->off < c->at + len) {
    uint32_t a = c->off - c->at;
    while (a < len && c->got < c->n) c->d[c->got++] = s[a++];
    c->off = c->at + a;
  }
  c->at += len;
}
int agp_keep_read(uint32_t off, void *dst, int n)
{
  kp_cur c; uint32_t w[4], mask = kp_mask(); uint8_t ly[AGL_LAYERS]; int all = 0;
  if (n <= 0 || agp_keep_size() <= 0) return 0;
  c.d = (uint8_t *)dst; c.off = off; c.at = 0; c.got = 0; c.n = n;
  for (int t = 0; t < AG_TRACKS; t++) if (mask >> t & 1u) all += LK[t].nev;
  w[0] = KP_MAGIC; w[1] = KP_VER | mask << 8 | (uint32_t)M << 16; w[2] = (uint32_t)all; w[3] = 0;
  kp_put(&c, w, 16);
  for (int t = 0; t < AG_TRACKS && c.got < n; t++) {
    if (!(mask >> t & 1u)) continue;
    const ltrack *k = &LK[t];
    w[0] = (uint32_t)k->bars | (uint32_t)k->nl << 8 | (uint32_t)k->nlap << 16; w[1] = (uint32_t)k->nev; w[2] = w[3] = 0;
    kp_put(&c, w, 16);
    for (int i = 0; i < AGL_LAYERS; i++) ly[i] = i < k->nl ? k->ly0[i] : 0;
    kp_put(&c, ly, AGL_LAYERS);
    for (int i = 0; i < k->nlap && c.got < n; i++) {
      w[0] = (uint32_t)k->lp[i].ev0 | (uint32_t)k->lp[i].layer << 24; w[1] = (uint32_t)k->lp[i].n;
      kp_put(&c, w, 8);
    }
    for (int i = 0; i * LP_CH < k->nev && c.got < n; i++) {
      int m = k->nev - i * LP_CH;
      kp_put(&c, LEV[k->ch[i]], (uint32_t)(m > LP_CH ? LP_CH : m) * (uint32_t)sizeof(lev));
    }
  }
  return c.got;
}
int agp_keep_save(uint8_t *out, int cap)
{
  int n = agp_keep_size();
  if (n <= 0) return n;
  if (n > cap) return -2;
  return agp_keep_read(0, out, n) == n ? n : -2;
}
static void kp_clear(void)                           /* no loop at all, nothing being laid, the clock stopped */
{
  if (nfree < 0) pool_init();
  if (rec_t >= 0) lay_cancel(rec_t);
  if (tp_run || tp_cin) clock_stop();                /* (and the groove with it, on the iPad) */
#ifdef AG_LOOP_SLOTS
  sl_clear_all();                                    /* (an image has the loops that play: the other slots go) */
#endif
  for (int t = 0; t < AG_TRACKS; t++) lp_clear(t, 1);
  M = 0; tp_run = 0; tp_cin = 0; tp_pos = 0; beat_u = 0; tp_beat = 0; tp_frac = 0;
}
#ifdef AG_LOOP_SLOTS
static int kp_track(ltrack *k, uint32_t place, int m, agp_keep_get get, void *ctx, uint32_t n, uint32_t *at)   /* (native)
                                                       the same for any slot's loop, which says whose it is (place); m 0:
                                                       it may have any number of bars */
{
#else
static int kp_track(int t, int m, agp_keep_get get, void *ctx, uint32_t n, uint32_t *at)   /* track t's loop from the
                                                       image at *at: 1 = laid in, 0 = refused */
{
  const uint32_t place = 0;
  ltrack *k = &LK[t];
#endif
  uint32_t w[4]; uint8_t ly[AGL_LAYERS];
  if (*at + 16u + AGL_LAYERS > n || get(ctx, *at, w, 16) || get(ctx, *at + 16u, ly, AGL_LAYERS)) return 0;
  *at += 16u + AGL_LAYERS;
  int bars = (int)(w[0] & 255u), nl = (int)(w[0] >> 8 & 255u), nlap = (int)(w[0] >> 16 & 255u), nv = (int)w[1], ok = 0;
  for (int x = 1; x <= 8; x <<= 1) if (bars == m * x) ok = 1;   /* (M, 2M, 4M or 8M bars, as a loop gets them) */
#ifdef AG_LOOP_SLOTS
  if (!m && bars >= 1 && bars <= 8 * AGL_MAX_BARS) ok = 1;
#endif
  if (!ok || w[0] >> 24 || w[1] > (uint32_t)(LP_CHUNKS * LP_CH) || w[2] != place || w[3] || nl < 1 || nl > AGL_LAYERS ||
      nlap < nl || nlap > LP_LAPS || (uint32_t)(nlap + nv) * 8u > n - *at || ((nv + LP_CH - 1) >> 6) > nfree) return 0;
  if (ly[0] != 0) return 0;                          /* each layer's first lap: the first one's 0, then on up */
  for (int i = 1; i < AGL_LAYERS; i++)
    if (i < nl ? ly[i] <= ly[i - 1] || ly[i] >= nlap : ly[i] != 0) return 0;
  int sum = 0, layer = 0;
  for (int i = 0; i < nlap; i++) {                   /* the laps: one after another, each its layer's */
    if (get(ctx, *at, w, 8)) return 0;
    *at += 8u;
    while (layer + 1 < nl && ly[layer + 1] <= i) layer++;
    if ((int)(w[0] & 0xFFFFFFu) != sum || (int)(w[0] >> 24) != layer || w[1] > (uint32_t)(nv - sum)) return 0;
    k->lp[i].ev0 = sum; k->lp[i].n = (int32_t)w[1]; k->lp[i].cur = 0; k->lp[i].layer = (uint8_t)layer; k->lp[i].open = 0;
    sum += (int)w[1];
  }
  if (sum != nv) return 0;
  for (int i = 0; i * LP_CH < nv; i++) {             /* the events, a piece of the memory at a time */
    int c = nv - i * LP_CH;
    if (c > LP_CH) c = LP_CH;
    k->ch[k->nch++] = lfree[--nfree];
    if (get(ctx, *at, LEV[k->ch[i]], (uint32_t)c * (uint32_t)sizeof(lev))) return 0;
    *at += (uint32_t)c * (uint32_t)sizeof(lev);
  }
  k->nev = nv;                                       /* (from here a refusal gives the pieces back: lp_clear) */
  int32_t L = bars * U_BAR;
  for (int i = 0; i < nlap; i++) {                   /* every event inside its loop, a kind there is, in time */
    int32_t last = 0;
    for (int j = 0; j < k->lp[i].n; j++) {
      const lev *e = lev_at(k, k->lp[i].ev0 + j);
      int kd = LEV_K(e);
      if (LEV_T(e) >= L || LEV_T(e) < last || kd < LE_ON || kd > LE_ONX + 3) return 0;
      last = LEV_T(e);
    }
  }
  for (int i = 0; i < AGL_LAYERS; i++) k->ly0[i] = ly[i];
  k->bars = bars; k->nl = nl; k->nlap = nlap; k->st = AGL_PLAY; k->ph = 0; k->rel = 0; k->ph0 = 0; k->target = 0;
  k->ser = 0; k->full = 0;
  return 1;
}
#ifdef AG_LOOP_SLOTS
#define KP_TRACK(t, ...) kp_track(&LK[t], 0, __VA_ARGS__)
#else
#define KP_TRACK kp_track
#endif
int agp_keep_load_from(agp_keep_get get, void *ctx, uint32_t n)
{
  uint32_t w[4], at = 16, mask; int m, ok = 1;
  kp_clear();
  if (n < 16u || get(ctx, 0, w, 16)) return 0;
  mask = w[1] >> 8 & 255u; m = (int)(w[1] >> 16 & 255u);
  if (w[0] != KP_MAGIC || (w[1] & 255u) != KP_VER || w[1] >> 24 || !mask || mask >> AG_TRACKS || m < 1 ||
      m > AGL_MAX_BARS || w[3]) return 0;
  for (int t = 0; t < AG_TRACKS && ok; t++) if (mask >> t & 1u) ok = KP_TRACK(t, m, get, ctx, n, &at);
  uint32_t all = 0;
  for (int t = 0; t < AG_TRACKS; t++) all += (uint32_t)LK[t].nev;
  if (!ok || at != n || all != w[2]) {               /* (a refusal: no loop at all, and the memory free again) */
    for (int t = 0; t < AG_TRACKS; t++) { LK[t].nev = 0; lp_clear(t, 1); }
    M = 0;
    return 0;
  }
  M = m;
  return 1;
}
static int kp_mem(void *ctx, uint32_t off, void *dst, uint32_t n)
{
  const uint8_t *s = (const uint8_t *)ctx + off; uint8_t *d = (uint8_t *)dst;
  while (n--) *d++ = *s++;
  return 0;
}
int agp_keep_load(const uint8_t *in, int n) { return n > 0 && in ? agp_keep_load_from(kp_mem, (void *)in, (uint32_t)n) : (kp_clear(), 0); }

#ifdef AG_LOOP_SLOTS
/* ================================================================ the song (native) ============================== */
/* Every loop of every slot as bytes (ag_play.h agp_song_*), to keep them when an app closes. Beside the image above, which
   has the four loops that play and is the FM-1's and the pages', this one has all of them and where each track is:
     the head  6 words: "AGLK"; the version (2) | the loops in it << 8 | M << 16; the events in all; the slot each
               track is at, a byte a track; the image's bytes; 0
     a loop    (track by track, slot by slot) as a track above, but its third word: its track | its slot << 8
   It can be written at any time: what is being laid is left out until it closes, so the loop under a layer is in it as it
   was before the layer. With no loop at all it is an image all the same, of the head alone: that they are gone is worth
   keeping too. lp_rev counts whatever makes it another image. A loop of any number of bars is taken: one that was closing
   on its third bar when "Keep that" made the first loop is no multiple of it. */
#define KS_VER 2u
#define KS_HEAD 24
#define KS_LOOP (16 + AGL_LAYERS)
uint32_t agp_song_rev(void) { return lp_rev; }
int agp_song_cap(void) { return KS_HEAD + AG_TRACKS * AGL_SLOTS * (KS_LOOP + 8 * LP_LAPS) + LP_CHUNKS * LP_CH * (int)sizeof(lev); }
/* slot s of track t: its loop, and how much of it is closed (0: none is) */
static const ltrack *ks_at(int t, int s, int *nl, int *nlap, int *nev)
{
  const ltrack *k = s == lk_slot[t] ? &LK[t] : &LS[t][s];
  if (!k->bars || !k->nl) return 0;
  *nl = k->nl; *nlap = k->nlap; *nev = k->nev;
  if (k->st == AGL_DUB) { --*nl; *nlap = k->ly0[*nl]; *nev = k->lp[*nlap].ev0; }   /* (the layer being laid is the last) */
  return k;
}
static int ks_sum(int *loops, int *events)           /* the image's bytes */
{
  int n = KS_HEAD, nl, nlap, nev;
  *loops = *events = 0;
  for (int t = 0; t < AG_TRACKS; t++) for (int s = 0; s < AGL_SLOTS; s++) {
    if (!ks_at(t, s, &nl, &nlap, &nev)) continue;
    n += KS_LOOP + 8 * (nlap + nev); ++*loops; *events += nev;
  }
  return n;
}
int agp_song_size(void) { int a, b; return ks_sum(&a, &b); }
int agp_song_read(uint32_t off, void *dst, int n)
{
  kp_cur c; uint32_t w[6]; uint8_t ly[AGL_LAYERS]; int loops, events, nl, nlap, nev;
  if (n <= 0) return 0;
  c.d = (uint8_t *)dst; c.off = off; c.at = 0; c.got = 0; c.n = n;
  int size = ks_sum(&loops, &events);
  w[0] = KP_MAGIC; w[1] = KS_VER | (uint32_t)loops << 8 | (uint32_t)(loops ? M : 0) << 16; w[2] = (uint32_t)events; w[3] = 0;
  for (int t = 0; t < AG_TRACKS; t++) w[3] |= (uint32_t)lk_slot[t] << (8 * t);
  w[4] = (uint32_t)size; w[5] = 0;
  kp_put(&c, w, KS_HEAD);
  for (int t = 0; t < AG_TRACKS; t++) for (int s = 0; s < AGL_SLOTS && c.got < n; s++) {
    const ltrack *k = ks_at(t, s, &nl, &nlap, &nev);
    if (!k) continue;
    uint32_t len = (uint32_t)(KS_LOOP + 8 * (nlap + nev));
    if (c.off >= c.at + len) { c.at += len; continue; }   /* (a read in pieces: the loops before this one) */
    w[0] = (uint32_t)k->bars | (uint32_t)nl << 8 | (uint32_t)nlap << 16; w[1] = (uint32_t)nev; w[2] = (uint32_t)(t | s << 8); w[3] = 0;
    kp_put(&c, w, 16);
    for (int i = 0; i < AGL_LAYERS; i++) ly[i] = i < nl ? k->ly0[i] : 0;
    kp_put(&c, ly, AGL_LAYERS);
    for (int i = 0; i < nlap && c.got < n; i++) {
      w[0] = (uint32_t)k->lp[i].ev0 | (uint32_t)k->lp[i].layer << 24; w[1] = (uint32_t)k->lp[i].n;
      kp_put(&c, w, 8);
    }
    for (int i = 0; i * LP_CH < nev && c.got < n; i++) {
      int m = nev - i * LP_CH;
      kp_put(&c, LEV[k->ch[i]], (uint32_t)(m > LP_CH ? LP_CH : m) * (uint32_t)sizeof(lev));
    }
  }
  return c.got;
}
static void ks_none(void)                            /* no loop in any slot, every track at its first */
{
  kp_clear();
  for (int t = 0; t < AG_TRACKS; t++) lk_slot[t] = 0;
}
int agp_song_load(const uint8_t *in, int size)
{
  uint32_t w[6], at = KS_HEAD, n = (uint32_t)size, all = 0; int ok = 1, last = -1;
  ks_none();
  if (!in || size < 16) return 0;
  void *ctx = (void *)in;
  kp_mem(ctx, 0, w, 16);
  if (w[0] == KP_MAGIC && (w[1] & 255u) == KP_VER) return agp_keep_load(in, size);   /* (the loops that played alone:
                                                        each into its track's first slot) */
  if (size < KS_HEAD) return 0;
  kp_mem(ctx, 0, w, KS_HEAD);
  int loops = (int)(w[1] >> 8 & 255u), m = (int)(w[1] >> 16 & 255u);
  if (w[0] != KP_MAGIC || (w[1] & 255u) != KS_VER || w[1] >> 24 || w[4] != n || w[5] || loops > AG_TRACKS * AGL_SLOTS ||
      (loops ? m < 1 || m > AGL_MAX_BARS : m != 0)) return 0;
  for (int t = 0; t < AG_TRACKS; t++) if ((w[3] >> (8 * t) & 255u) >= AGL_SLOTS) return 0;
  for (int t = 0; t < AG_TRACKS; t++) lk_slot[t] = (int8_t)(w[3] >> (8 * t) & 255u);
  for (int i = 0; i < loops && ok; i++) {
    uint32_t place = 0;
    ok = at + KS_LOOP <= n;
    if (!ok) break;
    kp_mem(ctx, at + 8u, &place, 4);
    int t = (int)(place & 255u), s = (int)(place >> 8);
    ok = t < AG_TRACKS && place >> 8 < AGL_SLOTS && t * AGL_SLOTS + s > last;
    if (!ok) break;
    last = t * AGL_SLOTS + s;
    ltrack *k = s == lk_slot[t] ? &LK[t] : &LS[t][s];
    ok = kp_track(k, place, 0, kp_mem, ctx, n, &at);
    all += (uint32_t)k->nev;
  }
  if (!ok || at != n || all != w[2]) { ks_none(); return 0; }
  M = m;
  return 1;
}
#endif
