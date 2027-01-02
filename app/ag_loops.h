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
 * round in: each later one is M, 2M, 4M or 8M bars, the multiple nearest to how long it was laid (or, native, as many as
 * it was asked to be before it was laid, PE_REC's b: fewer than M too, see lp_fits). Each event keeps its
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
#define LP_CHUNKS 128                                /* 64 KB: 8192 events */
#endif
#if LP_CHUNKS > 2048
#define LP_PIECES 2048                               /* the pieces one loop can have: 32 bars of five fingers that never rest */
#else
#define LP_PIECES LP_CHUNKS
#endif
#ifndef LP_LAPS
#define LP_LAPS 40                                   /* laps a track: its layers' times round */
#endif
#define LP_POLY 16                                   /* a track's loop touches that sound at once */
#define LP_SORT 48                                   /* a track's events in one block, put in time order */
/* (AG_TWO) a touch in its track's second sound (ag_engine.h ag_params.two): its ON's kind and this. The touch says it, not the
   layer, so one can flip in the middle of a take. A loop without such a touch is written as it always was; a build that has no
   second sound refuses one that has it, as any kind it does not know. */
#ifdef AG_TWO
#define LE_TWO 16
#define LE_ONE(k) ((k) & ~LE_TWO)                    /* a kind, whichever sound it is for */
#define LE_IN_TWO(k) (((k) & LE_TWO) != 0)
#define LE_ODD(k) (LE_IN_TWO(k) ? !LE_IS_ON(k) : (k) < LE_ON || (k) > LE_LAST)   /* no kind this build knows */
#else
#define LE_ONE(k) (k)
#define LE_IN_TWO(k) 0
#define LE_ODD(k) ((k) < LE_ON || (k) > LE_LAST)
#endif
enum { LE_ON = 1, LE_OFF, LE_BEND, LE_PRESS, LE_SLIDE, LE_ONX };   /* (0.6) LE_ONX + cx - 1: a touch that began as the
                                                        CHORDS screen's (tn_on's cx 1..4: one note, a triad, a seventh, a ninth) */

/* an event: w0 = its phase (24 bits) | its kind << 24; w1 = its touch's number in the layer << 16 | a value: ON the note
   and the strike (note | strike * 255 << 7), OFF the lift, BEND semitones * 256 + 32768, PRESS 0..65535, SLIDE
   -1..1 as 0..65535 */
typedef struct { uint32_t w0, w1; } lev;
#ifdef AG_QUADS
/* (native) a chord's style (ag_play.h AGQ_STYLE), whenever it changes. A chord that began in one is an ON with its value's
   top bit set, and the style right after it, at the same time: it is played as one (lp_event). Builds without styles, the
   FM-1's and the pages', refuse a loop that has one in it. */
#define LE_STYLE (LE_ONX + 4)                        /* (10. 11 and 12 are kept for the tilt and the roll of a Pencil, two more moves
                                                        of a touch. A build that does not know a kind refuses the file, and the
                                                        app puts it aside whole: GlowLoops.swift) */
#define LE_STYLED 0x8000
#define LE_LAST LE_STYLE
#define LE_DIMS 4                                    /* what of a touch moves: glide, press, slide, and its style */
#define LE_DIM(k) ((k) == LE_STYLE ? 3 : (k) - LE_BEND)
#define LE_OF(d) ((d) == 3 ? LE_STYLE : LE_BEND + (d))
#define LE_IS_ON(k) (LE_ONE(k) == LE_ON || (LE_ONE(k) >= LE_ONX && LE_ONE(k) < LE_STYLE))
#define LE_IS_MOVE(k) (((k) >= LE_BEND && (k) <= LE_SLIDE) || (k) == LE_STYLE)
#define LE_ORDER(i) ((i) == 0 ? 3 : (i) - 1)         /* (the style first: it is the note's) */
#define LE_AS(w1, has) (((w1) & ~(uint32_t)LE_STYLED) | ((has) >> 3 & 1 ? (uint32_t)LE_STYLED : 0u))
#else
#define LE_LAST (LE_ONX + 3)
#define LE_DIMS 3
#define LE_DIM(k) ((k) - LE_BEND)
#define LE_OF(d) (LE_BEND + (d))
#define LE_IS_ON(k) ((k) == LE_ON || (k) >= LE_ONX)
#define LE_IS_MOVE(k) ((k) >= LE_BEND && (k) <= LE_SLIDE)
#define LE_ORDER(i) (i)
#define LE_AS(w1, has) (w1)
#endif
#define LE_CX(k) (LE_ONE(k) >= LE_ONX ? LE_ONE(k) - LE_ONX + 1 : 0)   /* (an ON's) */
#ifdef AG_TWO                                         /* what a touch begins as: s, the player's; cx, the CHORDS screen's */
#define LE_KIND(s, cx) (((cx) >= 1 && (cx) <= 4 ? LE_ONX + (cx) - 1 : LE_ON) | (tn_two(s) ? LE_TWO : 0))
#else
#define LE_KIND(s, cx) ((cx) >= 1 && (cx) <= 4 ? LE_ONX + (cx) - 1 : LE_ON)
#endif
#define LEV_T(e) ((int32_t)((e)->w0 & 0xFFFFFFu))
#define LEV_K(e) ((int)((e)->w0 >> 24))
#define LEV_S(e) ((int)((e)->w1 >> 16))
#define LEV_V(e) ((int)((e)->w1 & 0xFFFFu))
static lev LEV[LP_CHUNKS][LP_CH];
#if LP_CHUNKS > 256
typedef uint16_t lpiece;                             /* a piece's number */
#else
typedef uint8_t lpiece;
#endif
static lpiece lfree[LP_CHUNKS];
static int nfree = -1;                               /* (-1: the pieces not handed out yet) */

typedef struct { int32_t ev0, n, cur; uint8_t layer, open; } llap;
typedef struct {
  int st, bars, nl, nlap, nev, nch;
  lpiece ch[LP_PIECES];                              /* its pieces, in order */
  uint8_t ly0[AGL_LAYERS];                           /* each layer's first lap */
  llap lp[LP_LAPS];
  int32_t ph;                                        /* where it is round its loop, in units: this block's start */
  int32_t rel, ph0;                                  /* a first take: units since it began, and the clock where it began */
  int target;                                        /* a first take that closes on a bar: its bars (0: open) */
  uint16_t ser;                                      /* the layer being laid: its next touch's number */
  uint8_t full;                                      /* the layer being laid ran out of room */
#ifdef AG_LOOP_SLOTS
  uint8_t asked;                                     /* (native) target was asked for before the take: REC can still close it sooner */
#endif
#ifdef AG_LOOP_SLOTS
  int16_t tr0[AGL_LAYERS];                           /* (native) each layer: lp_tr as it was laid */
#ifdef AG_TWO
  int16_t tr2[AGL_LAYERS];                           /* the same for its touches in the second sound: one of the two may be a kit */
#endif
#endif
} ltrack;
static ltrack LK[AG_TRACKS];
#ifdef AG_LOOP_SLOTS
#ifdef AG_TWO
#define TR_OF(k, l, two) ((two) ? (k)->tr2[l] : (k)->tr0[l])
#define TR_SET(k, l, v) ((k)->tr0[l] = (k)->tr2[l] = (int16_t)(v))
#define TR_COPY(a, l, b, m) ((a)->tr0[l] = (b)->tr0[m], (a)->tr2[l] = (b)->tr2[m])
#else
#define TR_OF(k, l, two) ((k)->tr0[l])
#define TR_SET(k, l, v) ((k)->tr0[l] = (int16_t)(v))
#define TR_COPY(a, l, b, m) ((a)->tr0[l] = (b)->tr0[m])
#endif
static int tw_kit(int t, int two) { (void)two; return ag_sound_is_kit(tw_sound(t & 3, two)); }   /* the sound a loop's touch plays is a kit */
#endif

typedef struct {
  uint8_t on, layer; uint16_t ser;                   /* a loop's touch that sounds: the player's touch of SRC_LOOP on
                                                        channel = the track, key = its place here */
#ifdef AG_LOOP_SLOTS
  uint8_t k, has; uint16_t v, x[LE_DIMS];            /* (native) what it began as, and where its glide, press, slide and style are
                                                        (has: bit each). on 2: it is down, but unheard (a muted track's; or
                                                        its sound was just changed: ln_wake) */
#endif
} lnote;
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
static void hi_init(void);
static void hi_none(void);
/* what agp_song_* would write is another song now: a loop or a layer closed or went, a track is at another slot */
static uint32_t lp_rev;
#define LP_CHANGED() ((void)lp_rev++)
static uint32_t tp_starts;                           /* how often the clock started: loops cleared since are in step with it */
static int lp_ghost;                                 /* lp_event: what begins is marked down, not heard (lp_chase) */
static uint8_t lp_muted[AG_TRACKS];                  /* the track was muted in the block before */
static uint8_t lp_recut[AG_TRACKS];                  /* its sound was changed: what is down in its loop begins again in the new one */
static int lp_halt;                                  /* the clock is stopping: a take that closes now is not heard */
static int lp_early;                                 /* the take that begins now begins on a bar line that was announced (a
                                                        count-in, a hand-over): a touch just before it is on it */
static void lay_early(int t);
static void lay_due(int t, int32_t upto);
static int ld_n;                                     /* ends still to be laid (lay_early) */
static uint32_t lr_u0[AG_TOUCH];                     /* a touch being laid: when that began, */
static int32_t lr_ph[AG_TOUCH], lr_ahead[AG_TOUCH];  /* where in the loop (or the take), and how long it was down before (the
                                                        beginning of a take it came a little early for) */
static int ld_add(int ser, int val, int32_t at);
static void lay_round(int t, int32_t on);
/* The loops go with the key (agp_set.lp_full): lp_tr is how many semitones it has moved, and a layer that was laid at
   tr0 is played that much away from it. Only its notes are: a glide is so many semitones from its note, and a press, a slide and
   a lift are what they are, so all of a touch survives. What was laid is never changed: back in its key a loop is what it was. The
   key goes the short way, and is counted from the one the first loop was made in (lp_home, at lp_off), so that the
   parts of a song keep their places over and under each other, however often it moves. A kit's loops stay (lp_rekey). */
static int lp_tr, lp_off, lp_home;
static int tr_near(int d) { d %= 12; if (d < 0) d += 12; return d > 6 ? d - 12 : d; }
static int tr_note(int note, int by)                 /* (past the ends of the keyboard: an octave back) */
{
  note += by;
  while (note < 0) note += 12;
  while (note > 127) note -= 12;
  return note;
}
/* The letters (ag_letters.h): with them tp_pos is where the letter is, from its top, and a loop is always tp_pos round its own
   length: so it needs no other loop's bars (M is 1 then: there is a loop), and a letter plays the same whenever it comes. */
#define LETTERS (agp_set.lp_letters != 0)
agp_letters_t agp_lt;
static int lt_now, lt_q = -1, lt_late;               /* the letter; the one asked for by hand (-1: none); it waits for the end */
static int32_t lt_off[AG_TRACKS];                    /* where a track's loop is, past where tp_pos has it, in units */
static uint8_t lt_quiet[AG_TRACKS], lt_hush[AG_TRACKS];   /* the track is sent out (its loop goes round unheard); it is to be, on the line */
static int lt_unit = 4, lt_fresh;                    /* what is asked for by hand waits for a line of so many beats (0: none); it was
                                                        asked for just now */
static int32_t lt_c, lt_tp = -1, lt_back[AG_TRACKS]; /* units since the letter or the block came in; where tp_pos is when this block of
                                                        sound ends, and a layer's loop that was cut short in it (-1: as they were going) */
static int lt_top;                                   /* a block of the arrangement began: the bar begins there */
static uint32_t lt_beats;                            /* the beats since the clock started */
static int lt_still;                                 /* a letter that comes by itself is no change to keep */
/* the arrangement: its blocks as they were last told, and the one that plays (it goes on when it is taken out) */
typedef struct { int32_t id, beats, mv, mvn; int8_t src[AG_TRACKS]; uint8_t off[AG_TRACKS], lvl[AG_TRACKS]; uint8_t fx, amt, how, aim, blend, blen; } lblock;
static lblock LB[AGL_BLOCKS], lt_b;
static int32_t lt_w[AGL_WORDS];                      /* as the screens write it */
static uint32_t lt_mv[AGL_MOVES], lt_bm[AGL_MOVES];  /* the moves of all of them; of the one that plays */
static int lt_n, lt_i = -1, lt_jump = -1, lt_home_to = -1, lt_round = 1, lt_song, lt_over;   /* how many; the place that plays; the one asked for
                                                        next; the one the song goes on from at the next bar; it goes round; the arrangement plays;
                                                        it came to its end */
static int32_t lt_len(void);
static void lt_ask(int what, int b);
static void lt_block(int32_t du, float fpu);
static void lt_change(int s, int by_hand);
static void lt_init(void);
static void lt_hands(void);
static void lt_rest(void);
static void lt_loud(void);
static void lp_home_here(void) { lp_home = agp_set.key; lp_off = lp_tr; }   /* (no loop yet: the song is in this key) */
static void laps_fold(ltrack *k, int first);
static int laps_full(ltrack *k, int first);          /* no lap left, even with the laps from first on folded */
#else
#define LP_CHANGED() ((void)0)
#endif
static void lp_init(void)                            /* (power-on) no loop, the clock stopped */
{
  memset(&lp_hold, 0, sizeof lp_hold); lp_ca_arm = 0;
  memset(LK, 0, sizeof LK); memset(LN, 0, sizeof LN);
#ifdef AG_LOOP_SLOTS
  memset(lp_muted, 0, sizeof lp_muted); memset(lp_recut, 0, sizeof lp_recut); lp_early = lp_ghost = lp_halt = 0;
  memset(lr_ahead, 0, sizeof lr_ahead);
  memset(LS, 0, sizeof LS); rec_nx = -1;
  for (int t = 0; t < AG_TRACKS; t++) { lk_slot[t] = 0; lk_q[t] = -1; lk_in[t] = -1; }
  kr_init(); hi_init(); lp_tr = lp_off = 0; lp_home = agp_set.key; lt_init();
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
  for (int i = 0; i < LP_CHUNKS; i++) lfree[i] = (lpiece)(LP_CHUNKS - 1 - i);
}
static lev *lev_at(const ltrack *k, int i) { return &LEV[k->ch[i >> 6]][i & (LP_CH - 1)]; }
static void trk_trim(ltrack *k)                      /* the pieces it no longer needs go back */
{
  int need = (k->nev + LP_CH - 1) >> 6;
  while (k->nch > need) lfree[nfree++] = k->ch[--k->nch];
}
#ifdef AG_LOOP_SLOTS
static int hi_ch;                                    /* pieces that what was undone or cleared still has: it can come back,
                                                        until its room is wanted */
static int hi_forget(void);
static lpiece piece(void)                            /* a piece (pieces() of them there are) */
{
  while (nfree <= 0 && hi_forget()) {}
  return lfree[--nfree];
}
static int pieces(void) { return nfree + hi_ch; }
#else
#define piece() lfree[--nfree]
#define pieces() nfree
#endif
#if LP_PIECES < LP_CHUNKS
#define LP_MOST(k, n) ((k)->nch + (n) > LP_PIECES)   /* n pieces more are more than one loop can have */
#define LP_NONE(k) (pieces() <= 0 || LP_MOST(k, 1))
#else
#define LP_NONE(k) (pieces() <= 0)
#endif
static int room(const ltrack *k)
{
#if LP_PIECES < LP_CHUNKS
  if (LP_MOST(k, pieces())) return LP_PIECES * LP_CH - k->nev;
#endif
  return k->nch * LP_CH - k->nev + pieces() * LP_CH;
}
static int lev_put(int t, int kind, int ser, int val, int32_t time)
{
  ltrack *k = &LK[t];
  if (kind != LE_OFF && room(k) <= LP_CH) { k->full = 1; return 0; }   /* (the last room is for the notes' ends) */
  if (k->nev >= k->nch * LP_CH) {
    if (LP_NONE(k)) { k->full = 1; return 0; }
    k->ch[k->nch++] = piece();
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
/* (native) "Keep that": what each track was played live, not laid by REC, kept in a ring as it came, so that a phrase just
   played can become a loop afterwards (kp_keep). Times are units of a clock that always runs (kc_now: the loops' clock
   while it runs, the tempo's beat while it is stopped), and frames; an ON keeps where in the bar it came (-1: the clock
   was stopped). Events are numbered as they come (id): kr_from is the first one not kept yet (what was kept is never kept
   again).
   Fingers that play with expression make some hundred events a second. When the ring is full, the moves of its older part
   are thinned out, every second one (kr_thin): a phrase loses its notes only when there is nothing but notes. */
#ifndef KR_N
#define KR_N 16384                                   /* events a track (a power of two) */
#endif
typedef struct { uint32_t u, f, id, w1; int32_t bp; int16_t tr; uint8_t k; } krev;   /* (tr: lp_tr then) */
static krev KRV[AG_TRACKS][KR_N];
#define KR(t, i) (&KRV[t][(i) & (KR_N - 1)])
#define KR_S(e) ((int)((e)->w1 >> 16))
static uint32_t kr_w[AG_TRACKS], kr_t[AG_TRACKS];    /* the ring's next place, and its oldest event's */
static uint32_t kr_id[AG_TRACKS], kr_from[AG_TRACKS];
static uint16_t kr_ser[AG_TRACKS];
static struct { int32_t ser; int t; float last[3]; uint32_t u0; } KS[AG_TOUCH];   /* (u0: when it began) */
static uint32_t kc_now, kc_du;
static float kc_frac;
static int8_t kp_last[AG_TRACKS];                    /* the slot the last keep went to (-1: none to take back) */
static uint32_t kp_prev[AG_TRACKS];                  /* kr_from before it */
static uint32_t kr_find(int t, uint32_t id)          /* where event id is, or the first one after it that is left */
{
  uint32_t lo = kr_t[t], hi = kr_w[t];
  while (lo != hi) { uint32_t mid = lo + (hi - lo) / 2; if ((int32_t)(KR(t, mid)->id - id) < 0) lo = mid + 1; else hi = mid; }
  return lo;
}
static void kr_thin(int t)                           /* the ring is full: room is made */
{
  static struct { uint8_t skip, has; krev e; } M3[64][3];   /* of a touch's glide, press, slide: the next one goes; the last
                                                        one that went (it is where the touch was when it let go) */
  memset(M3, 0, sizeof M3);
  const uint32_t old = kr_w[t] - KR_N / 4;           /* (the newest quarter stays as it is) */
  uint32_t o = kr_t[t];
  for (uint32_t i = kr_t[t]; i != kr_w[t]; i++) {
    const krev e = *KR(t, i);
    const int q = KR_S(&e) & 63, move = e.k >= LE_BEND && e.k <= LE_SLIDE;
#ifdef AG_QUADS
    if (e.k == LE_STYLE) { *KR(t, o++) = e; continue; }   /* (a chord's colour is neither a move nor a note's end) */
#endif
    if (move && (int32_t)(i - old) < 0) {
      const int d = e.k - LE_BEND;
      M3[q][d].skip ^= 1;
      if (!M3[q][d].skip) { M3[q][d].e = e; M3[q][d].has = 1; continue; }
      M3[q][d].has = 0;
    } else if (move) M3[q][e.k - LE_BEND].has = 0;
    else for (int d = 0; d < 3; d++) {
      if (e.k == LE_OFF && M3[q][d].has && KR_S(&M3[q][d].e) == KR_S(&e)) {
        krev *x = KR(t, o++);
        *x = M3[q][d].e; x->u = e.u; x->f = e.f; x->id = e.id;
      }
      M3[q][d].has = M3[q][d].skip = 0;
    }
    *KR(t, o++) = e;
  }
  kr_w[t] = o;
  if (o - kr_t[t] > KR_N - KR_N / 8) kr_t[t] = o - (KR_N - KR_N / 8);   /* (hardly any moves: the oldest notes go) */
}
static void kr_put(int t, int kind, int ser, int val)
{
  if (kr_w[t] - kr_t[t] >= KR_N) kr_thin(t);
  krev *e = KR(t, kr_w[t]);
  e->u = kc_now; e->f = now; e->tr = (int16_t)lp_tr; e->id = kr_id[t]++; e->k = (uint8_t)kind; e->w1 = (uint32_t)ser << 16 | (uint32_t)(val & 0xFFFF);
  e->bp = tp_run && tp_cin <= 0 ? tp_beat * U_BEAT + beat_u : -1;
  kr_w[t]++;
}
static void kr_end(int s, float lift);
static void kr_on(int s, int t, int note, float vel, int src, int cx)
{
  if (KS[s].ser >= 0) kr_end(s, 0.5f);               /* (a touch held when a take begins: it ends here, for the ring) */
  KS[s].ser = -1;
  if (!is_live(src) || laying(t) || t < 0 || t >= AG_TRACKS) return;
  int v8 = (int)(vel * 255.0f + 0.5f);
  v8 = v8 < 1 ? 1 : v8 > 255 ? 255 : v8;
  KS[s].ser = kr_ser[t]++; KS[s].t = t; KS[s].u0 = kc_now; KS[s].last[0] = KS[s].last[1] = KS[s].last[2] = -1000.0f;
#ifdef AG_QUADS
  const int st = MT[s].style;
  kr_put(t, LE_KIND(s, cx), KS[s].ser, (note & 127) | v8 << 7 | (st ? LE_STYLED : 0));
  if (st) kr_put(t, LE_STYLE, KS[s].ser, st);
#else
  kr_put(t, LE_KIND(s, cx), KS[s].ser, (note & 127) | v8 << 7);
#endif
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
#ifdef AG_LOOP_SLOTS
#define KP_EARLY (U_BEAT / 4)                        /* a touch this little before a line was meant for it */
/* One that is moved to its line is still down there as long as it was held, up to a sixteenth (a quick tap would be over
   before the line, or as it comes); one held longer lets go when it did. */
static int32_t early_len(int32_t held) { return held < 1 ? 1 : held < KP_EARLY || !agp_set.lp_full ? held : KP_EARLY; }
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
#ifdef AG_LOOP_SLOTS
  note = tr_note(note, TR_OF(k, k->nl - 1, tn_two(s)) - lp_tr);   /* (the key moved since the layer began) */
#endif
#ifdef AG_QUADS
  const int st = MT[s].style;
  if (!lev_put(t, LE_KIND(s, cx), k->ser, (note & 127) | v8 << 7 | (st ? LE_STYLED : 0), lay_time(t))) return;
  if (st) lev_put(t, LE_STYLE, k->ser, st, lay_time(t));
#else
  if (!lev_put(t, LE_KIND(s, cx), k->ser, (note & 127) | v8 << 7, lay_time(t))) return;
#endif
  lrec *r = &LR[s];
  r->ser = k->ser++; r->t = t; r->last[0] = r->last[1] = r->last[2] = -1000.0f;
#ifdef AG_LOOP_SLOTS
  lr_u0[s] = kc_now; lr_ph[s] = lay_time(t); lr_ahead[s] = 0;
#endif
}
static void lr_end(int s, float lift)                /* touch s let go, or was cut */
{
#ifdef AG_LOOP_SLOTS
  kr_end(s, lift);
#endif
  lrec *r = &LR[s];
  if (r->ser < 0) return;
#ifdef AG_LOOP_SLOTS
  if (laying(r->t)) {
    const int32_t down = (int32_t)(kc_now - lr_u0[s]), least = early_len(down + lr_ahead[s]);
    const int val = (int)(f_clamp(lift, 0.0f, 1.0f) * 65535.0f);
    if (!(lr_ahead[s] && down < least && ld_add(r->ser, val, lay_time(r->t) + least - down)) &&
        lev_put(r->t, LE_OFF, r->ser, val, lay_time(r->t)) && LK[r->t].st == AGL_DUB && down >= L_of(&LK[r->t]) && agp_set.lp_full) lay_round(r->t, lr_ph[s]);
  }
#else
  if (laying(r->t)) lev_put(r->t, LE_OFF, r->ser, (int)(f_clamp(lift, 0.0f, 1.0f) * 65535.0f), lay_time(r->t));
#endif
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
#ifdef AG_QUADS
static void lr_style(int s, int style)               /* touch s's chord has another style */
{
  const lrec *r = &LR[s];
  if (KS[s].ser >= 0) kr_put(KS[s].t, LE_STYLE, KS[s].ser, style);
  if (r->ser >= 0 && laying(r->t)) lev_put(r->t, LE_STYLE, r->ser, style, lay_time(r->t));
}
static void lr_lean(int s, float press)              /* a press that added a note, or took one away, is kept however small a move it was */
{
  KS[s].last[1] = LR[s].last[1] = -1000.0f;
  lr_expr(s, 1, press);
}
#endif
static void lay_release(int t)                       /* a layer ends: what is still held ends in it too */
{
#ifdef AG_LOOP_SLOTS
  lay_due(t, 0x7FFFFFFF);
#endif
  for (int s = 0; s < AG_TOUCH; s++) if (LR[s].ser >= 0 && LR[s].t == t) lr_end(s, 0.5f);
#ifdef AG_LOOP_SLOTS
  lay_due(t, 0x7FFFFFFF);
#endif
}
static void lay_forget(int t)                        /* (a layer called off: its touches are laid no more) */
{
#ifdef AG_LOOP_SLOTS
  ld_n = 0;
#endif
  for (int s = 0; s < AG_TOUCH; s++) if (LR[s].t == t) LR[s].ser = -1;
}
#ifdef AG_LOOP_SLOTS
static int rec_want;                                 /* (PE_REC's b) the bars the next first take closes on; 0: nobody said */
/* The clock's place goes round after 8 M bars, and every loop has to go a whole number of times into that, or the loops would
   part where it does. A loop that was asked to be so long that it does not (16 bars beside a first one of 1) makes the round
   Mx times as long. M itself stays what the first loop made it, so that what is laid after it without a length is not
   changed by it, nor by its going. */
static int Mx = 1;
static int lp_first(int bars)                        /* M, when a loop of so many bars is the first; 0: it cannot be */
{
  while (bars > AGL_MAX_BARS && !(bars & 1)) bars >>= 1;
  return bars <= AGL_MAX_BARS ? bars : 0;
}
static int lp_wide(int m, int bars)                  /* the Mx it wants beside a first loop of m; 0: it cannot be had */
{
  int x = 1;
  while (8 * m * x % bars && x <= 16) x <<= 1;
  return x <= 16 ? x : 0;
}
static int lp_fits(int bars)
{
  if (bars < 1) return 0;
  if (LETTERS) return bars <= AGL_LETTER_BARS ? 1 : 0;
  return M ? lp_wide(M, bars) : lp_first(bars) ? 1 : 0;
}
/* A loop of so many bars is there now, at ph in it (-1: it does not play): the round is long enough for it, and the clock is at
   the place in the longer round where it was in the old one and where the loop is. */
static void lp_widen(int bars, int32_t ph)
{
  const int x = LETTERS || !M ? 1 : lp_fits(bars);
  if (x <= Mx) return;
  const int32_t was = 8 * M * Mx * U_BAR, now = 8 * M * x * U_BAR, L = bars * U_BAR;
  Mx = x;
  for (int32_t p = tp_pos; ph >= 0 && p < now; p += was) if (p % L == ph) { tp_pos = p; break; }
}
static void lp_widens(void)                          /* (loops that came all at once, from a file) */
{
  Mx = 1;
  for (int t = 0; t < AG_TRACKS; t++) for (int i = 0; i < AGL_SLOTS; i++) { const int b = i == lk_slot[t] ? LK[t].bars : LS[t][i].bars; if (b) lp_widen(b, -1); }
}
#define LP_ROUND (8 * M * Mx * U_BAR)
#else
#define LP_ROUND (8 * M * U_BAR)
#endif
static void lay_begin(int t)
{
  ltrack *k = &LK[t];
#ifdef AG_LOOP_SLOTS
  kp_last[t] = -1;                                   /* (UNDO takes back the layer now, not the keep) */
#endif
  int dub = k->bars > 0;
#ifdef AG_LOOP_SLOTS
  lt_hands(); lt_quiet[t] = lt_hush[t] = 0;          /* (what is laid is laid by hand, and heard) */
  if (!lp_any()) lp_home_here();
  TR_SET(k, k->nl, lp_tr);
#endif
  for (int s = 0; s < AG_TOUCH; s++) LR[s].ser = -1;
  k->ly0[k->nl++] = (uint8_t)k->nlap;
  llap *a = &k->lp[k->nlap++];
  a->ev0 = k->nev; a->n = 0; a->cur = 0; a->layer = (uint8_t)(k->nl - 1); a->open = 1;
  k->ser = 0; k->full = 0; k->target = 0; k->rel = 0; k->ph0 = M ? tp_pos : 0;
#ifdef AG_LOOP_SLOTS
  if (LETTERS && !lt_len()) {                        /* (nothing goes round for it to fit: its top is the bar line nearest) */
    k->ph0 = tp_beat * U_BEAT + beat_u;
    if (k->ph0 > U_BAR / 2) k->ph0 -= U_BAR;
  }
#endif
  k->st = dub ? AGL_DUB : AGL_REC;
  rec_t = t;
#ifdef AG_LOOP_SLOTS
  k->asked = 0;
  if (!dub && rec_want && lp_fits(rec_want)) { k->target = rec_want; k->asked = 1; }
  rec_want = 0;
#endif
#ifdef AG_LOOP_SLOTS
  lay_early(t);
#endif
  for (int s = 0; s < AG_TOUCH; s++) {               /* what is held already belongs to it, from where it begins */
    const mtouch *m = &MT[s];
    if (!CT[s].on || CT[s].track != t || !is_live(CT[s].src) || m->mode == MD_FREE) continue;
#ifdef AG_LOOP_SLOTS
    const int32_t ahead = agp_set.lp_full && lp_early && KS[s].ser >= 0 ? (int32_t)(kc_now - KS[s].u0) : 0;
#endif
    lr_on(s, t, m->root, m->vel, CT[s].src, m->cx);
    if (LR[s].ser < 0) continue;
#ifdef AG_LOOP_SLOTS
    if (ahead <= KP_EARLY) lr_ahead[s] = ahead;
#endif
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
#ifdef AG_LOOP_SLOTS
static int lp_pitch(int t, int layer, int kd, int val) { (void)kd; return tr_note(val & 127, lp_tr - TR_OF(&LK[t], layer, LE_IN_TWO(kd))); }
#else
#define lp_pitch(t, layer, kd, val) ((val) & 127)
#endif
static void lp_begin(int t, int layer, int ser, int kd, int val, int style, int32_t u, int at)   /* a loop's touch begins */
{
  int j = ln_find(t, layer, ser);
#ifdef AG_LOOP_SLOTS
  if (ag_prm.tr[t].mute || lp_ghost) {             /* (a muted track's loop goes round unheard, and takes no voices; but
                                                      what is down in it is known, for when it is let back in) */
    if (j >= 0) ln_end(t, j, 0.5f);
    for (j = 0; j < LP_POLY && LN[t][j].on; j++) {}
    if (j >= LP_POLY) { j = 0; ln_end(t, 0, 0.5f); }
    LN[t][j].on = 2; LN[t][j].layer = (uint8_t)layer; LN[t][j].ser = (uint16_t)ser;
    LN[t][j].k = (uint8_t)kd; LN[t][j].v = (uint16_t)val; LN[t][j].has = 0;
#ifdef AG_QUADS
    if (style) { LN[t][j].x[3] = (uint16_t)style; LN[t][j].has = 8; }
#endif
    return;
  }
#else
  if (ag_prm.tr[t].mute) return;                   /* (a muted track's loop goes round unheard) */
#endif
  if (j >= 0) ln_end(t, j, 0.5f);
  for (j = 0; j < LP_POLY && LN[t][j].on; j++) {}
  if (j >= LP_POLY) { j = 0; ln_end(t, 0, 0.5f); }
  ag_note_delay(at); ar_u = u; ar_at = at;        /* (an arp it starts: from where it falls) */
#ifdef AG_QUADS
  st_in = style;
#endif
#ifdef AG_TWO
  tw_in = LE_IN_TWO(kd);
#endif
  ct_on_cx(SRC_LOOP, t, j, lp_pitch(t, layer, kd, val), t, (float)(val >> 7) * (1.0f / 255.0f), LE_CX(kd));
#ifdef AG_TWO
  tw_in = -1;
#endif
#ifdef AG_QUADS
  st_in = 0;
#endif
  ag_note_delay(0); ar_u = 0; ar_at = 0;
  LN[t][j].on = 1; LN[t][j].layer = (uint8_t)layer; LN[t][j].ser = (uint16_t)ser;
#ifdef AG_LOOP_SLOTS
  LN[t][j].k = (uint8_t)kd; LN[t][j].v = (uint16_t)val; LN[t][j].has = 0;
#ifdef AG_QUADS
  if (style) { LN[t][j].x[3] = (uint16_t)style; LN[t][j].has = 8; }
#endif
#endif
  lp_nn++;
}
#ifdef AG_QUADS
static struct { int t, layer, ser, kd, val, at; int32_t u; } lp_w = { -1, 0, 0, 0, 0, 0, 0 };   /* a chord that began in a
                                                        style, until that comes (the very next event of its touch; t -1: none) */
static void lp_waits(int style)
{
  const int t = lp_w.t;
  lp_w.t = -1;
  if (t >= 0) lp_begin(t, lp_w.layer, lp_w.ser, lp_w.kd, lp_w.val, style, lp_w.u, lp_w.at);
}
#endif
static void lp_event(int t, int layer, const lev *e, int32_t u, float fpu)   /* u: units into the block */
{
  int at = (int)((float)u * fpu);
  int kd = LEV_K(e), ser = LEV_S(e), val = LEV_V(e), j;
#ifdef AG_QUADS
  if (lp_w.t >= 0) {
    const int its = lp_w.t == t && lp_w.layer == layer && lp_w.ser == ser && kd == LE_STYLE;
    lp_waits(its ? val : 0);
    if (its) return;
  }
  if (LE_IS_ON(kd) && val & LE_STYLED) {
    lp_w.t = t; lp_w.layer = layer; lp_w.ser = ser; lp_w.kd = kd; lp_w.val = val & ~LE_STYLED; lp_w.at = at; lp_w.u = u;
    return;
  }
#endif
  if (LE_IS_ON(kd)) { lp_begin(t, layer, ser, kd, val, 0, u, at); return; }
  j = ln_find(t, layer, ser);
  if (j < 0) return;
#ifdef AG_LOOP_SLOTS
  if (kd != LE_OFF) { LN[t][j].x[LE_DIM(kd)] = (uint16_t)val; LN[t][j].has |= (uint8_t)(1 << LE_DIM(kd)); }
  if (LN[t][j].on == 2) { if (kd == LE_OFF) LN[t][j].on = 0; return; }
#endif
  int s = ct_find(SRC_LOOP, t, j);
  if (s < 0) { LN[t][j].on = 0; return; }
  if (kd == LE_OFF) { ct_off(s, (float)val * (1.0f / 65535.0f)); LN[t][j].on = 0; }
  else if (kd == LE_BEND) tn_bend(s, (float)(val - 32768) * (1.0f / 256.0f));
  else if (kd == LE_PRESS) tn_press(s, (float)val * (1.0f / 65535.0f));
  else if (kd == LE_SLIDE) tn_slide(s, (float)(val - 32768) * (1.0f / 32767.0f));
#ifdef AG_QUADS
  else if (kd == LE_STYLE) st_to(s, val);
#endif
}
/* the events of track t's laps with a phase in [a, b), in time order (a block's few, sorted); off: units into the block
   where a falls; fpu: frames a unit */
static void lp_range(int t, int32_t a, int32_t b, int32_t off, float fpu)
{
  ltrack *k = &LK[t];
#ifdef AG_LOOP_SLOTS
  if (b - a > 1) {                                   /* (more than there is room to put in order: one half after the other) */
    int m = 0;
    for (int i = 0; i < k->nlap && m <= LP_SORT; i++) {
      const llap *p = &k->lp[i];
      if (!p->open) for (int c = p->cur; c < p->n && m <= LP_SORT && LEV_T(lev_at(k, p->ev0 + c)) < b; c++) m++;
    }
    if (m > LP_SORT) {
      const int32_t half = (b - a) / 2;
      lp_range(t, a, a + half, off, fpu); lp_range(t, a + half, b, off + half, fpu);
      return;
    }
  }
#endif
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
#ifdef AG_QUADS
      if (n >= LP_SORT) {                            /* (what there is first: a chord's style is no use before its chord) */
        for (int j = 0; j < n; j++) lp_event(t, ly[j], ev[j], off + LEV_T(ev[j]) - a, fpu);
        n = 0;
      }
#endif
      if (n >= LP_SORT) { lp_event(t, p->layer, e, off + tt - a, fpu); continue; }   /* (more than a block ever holds:
                                                                                           as they come) */
      int q = n++;
      while (q > 0 && LEV_T(ev[q - 1]) > tt) { ev[q] = ev[q - 1]; ly[q] = ly[q - 1]; q--; }
      ev[q] = e; ly[q] = p->layer;
    }
  }
  for (int i = 0; i < n; i++) lp_event(t, ly[i], ev[i], off + LEV_T(ev[i]) - a, fpu);
#ifdef AG_QUADS
  lp_waits(0);
#endif
}
static void laps_top(ltrack *k) { for (int i = 0; i < k->nlap; i++) if (!k->lp[i].open) k->lp[i].cur = 0; }
static void laps_seek(ltrack *k, int first, int32_t from)   /* laps first.. to their first event at from or later */
{
  for (int i = first; i < k->nlap; i++) if (!k->lp[i].open) k->lp[i].cur = lap_find(k, &k->lp[i], from);
}

#ifdef AG_LOOP_SLOTS
/* What is down in a track's loop but unheard sounds from here, bent and pressed as it is by now: a loop let back in is
   heard at once, not from its next note on (a sequencer's "chase"). Drums are not struck again in the middle, nor is a note
   that is over in less than half a beat. */
static int32_t ln_left(int t, const lnote *n)        /* the units until it lets go */
{
  const ltrack *k = &LK[t];
  const int32_t L = L_of(k);
  for (int i = k->ly0[n->layer]; i < k->nlap && k->lp[i].layer == n->layer; i++) {
    if (k->lp[i].open) continue;
    for (int j = 0; j < k->lp[i].n; j++) {
      const lev *e = lev_at(k, k->lp[i].ev0 + j);
      if (LEV_S(e) == n->ser && LEV_K(e) == LE_OFF) { int32_t d = LEV_T(e) - k->ph; return d < 0 ? d + L : d; }
    }
  }
  return 0;
}
static void ln_wake(int t, int32_t least)            /* least: a note with less than this left is let be */
{
  for (int j = 0; j < LP_POLY; j++) {
    lnote *n = &LN[t][j];
    if (n->on != 2) continue;
    if (tw_kit(t, LE_IN_TWO(n->k)) || ln_left(t, n) < least) { n->on = 0; continue; }
#ifdef AG_QUADS
    st_in = n->has & 8 ? n->x[3] : 0;
#endif
#ifdef AG_TWO
    tw_in = LE_IN_TWO(n->k);
#endif
    int s = ct_on_cx(SRC_LOOP, t, j, lp_pitch(t, n->layer, n->k, n->v), t, (float)(n->v >> 7) * (1.0f / 255.0f), LE_CX(n->k));
#ifdef AG_TWO
    tw_in = -1;
#endif
    n->on = 1; lp_nn++;
#ifdef AG_QUADS
    st_in = 0;
#endif
    if (n->has & 1) tn_bend(s, (float)(n->x[0] - 32768) * (1.0f / 256.0f));
    if (n->has & 2) tn_press(s, (float)n->x[1] * (1.0f / 65535.0f));
    if (n->has & 4) tn_slide(s, (float)(n->x[2] - 32768) * (1.0f / 32767.0f));
  }
}
/* A loop that comes in somewhere in its round (an undo gave it back): its laps from there on, and what is down there. */
static void lp_chase(int t, int32_t least)
{
  ltrack *k = &LK[t];
  lp_notes_off(t, -1); laps_top(k);
  lp_ghost = 1;
  for (int32_t a = 0; a < k->ph; a += U_BEAT / 16) lp_range(t, a, a + U_BEAT / 16 < k->ph ? a + U_BEAT / 16 : k->ph, 0, 0.0f);
  lp_ghost = 0;
  laps_seek(k, 0, k->ph);
  if (!ag_prm.tr[t].mute) ln_wake(t, least);
}
/* A loop closes, or is kept, a little after the line it goes round on: REC is seen a block late, and a person taps it as
   often after the line as before. What the loop has between its line and here has not been heard this time round. Late by
   no more than a flam (40 ms) it is played now; later than that a stroke would be a stumble, and only what is held for a
   beat and more begins. */
static int32_t lp_flam(void) { return (int32_t)(f_clamp(ag_prm.tempo, 40.0f, 240.0f) * (0.040f / 60.0f * (float)U_BEAT)); }

/* A layer may be laid for as many rounds as a person likes, and each is a lap: before there are none left, every two
   neighbours of a layer become one (their events in one order of time: all of a layer's laps play together, so it sounds
   the same). Each is in order already, so one is put aside and the two are merged. */
static lev LM[LP_PIECES * LP_CH / 2 + 1];
static void laps_fold(ltrack *k, int first)
{
  int w = first;
  for (int i = first; i < k->nlap; w++) {
    llap a = k->lp[i];
    int two = i + 1 < k->nlap && k->lp[i + 1].layer == a.layer && !a.open && !k->lp[i + 1].open;
    if (w == first || k->lp[w - 1].layer != a.layer) k->ly0[a.layer] = (uint8_t)w;
    if (two) {
      const int na = a.n, nb = k->lp[i + 1].n, at = a.ev0;
      if (na <= nb) {                                /* the first one aside, merged from the front */
        for (int x = 0; x < na; x++) LM[x] = *lev_at(k, at + x);
        for (int x = 0, y = 0, o = at; x < na; o++) {
          const lev *b = y < nb ? lev_at(k, at + na + y) : 0;
          if (b && LEV_T(b) < LEV_T(&LM[x])) { *lev_at(k, o) = *b; y++; } else *lev_at(k, o) = LM[x++];
        }
      } else {                                       /* the second one, from the back */
        for (int y = 0; y < nb; y++) LM[y] = *lev_at(k, at + na + y);
        for (int x = na, y = nb, o = at + na + nb - 1; y > 0; o--) {
          const lev *b = x > 0 ? lev_at(k, at + x - 1) : 0;
          if (b && LEV_T(b) > LEV_T(&LM[y - 1])) { *lev_at(k, o) = *b; x--; } else *lev_at(k, o) = LM[--y];
        }
      }
      a.n = na + nb;
    }
    k->lp[w] = a;
    k->lp[w].cur = lap_find(k, &a, k->ph);
    i += two ? 2 : 1;
  }
  k->nlap = w;
}
static int laps_full(ltrack *k, int first)
{
  if (k->nlap >= LP_LAPS) laps_fold(k, first);
  return k->nlap >= LP_LAPS;
}

/* A take that begins on a bar line which was counted in, or handed over: a touch that came a sixteenth or less before
   the line and is up again was meant for it, as "Keep that" has it too (one still down is laid by lay_begin). Its
   beginning and its moves are laid at the line, its end as long after as it was held (lay_due, when that comes). */
static struct { int ser, val; int32_t at; } LD[8];
static void lay_due(int t, int32_t upto)
{
  int32_t end = lay_time(t);
  int m = 0;
  for (int i = 0; i < ld_n; i++) {                   /* (in the order they end: kept so by lay_early) */
    if (LD[i].at > upto) { LD[m++] = LD[i]; continue; }
    lev_put(t, LE_OFF, LD[i].ser, LD[i].val, LD[i].at < end ? LD[i].at : end);
  }
  ld_n = m;
}
static int ld_add(int ser, int val, int32_t at)      /* 0: no room */
{
  if (ld_n >= 8) return 0;
  int q = ld_n++;
  while (q > 0 && LD[q - 1].at > at) { LD[q] = LD[q - 1]; q--; }
  LD[q].ser = ser; LD[q].val = val; LD[q].at = at;
  return 1;
}
/* The end just laid is that of a touch held for a whole round or more, from phase on: it is put just before its beginning,
   so that it sounds all the way round (where it was laid, it would end it a moment after it began). */
static void lay_round(int t, int32_t on)
{
  ltrack *k = &LK[t];
  llap *a = &k->lp[k->nlap - 1];
  const int32_t to = (on > 0 ? on : L_of(k)) - 1;
  const lev off = *lev_at(k, k->nev - 1);
  int i = k->nev - 1, low = a->ev0;
  if (to > LEV_T(&off)) {                            /* (that is in the round before) */
    if (k->nlap < 2 || a[-1].layer != a->layer || a[-1].open) return;
    for (; i > a->ev0; i--) *lev_at(k, i) = *lev_at(k, i - 1);
    a->ev0++; a->n--; a--;
    a->n++; low = a->ev0;
  }
  for (; i > low && LEV_T(lev_at(k, i - 1)) > to; i--) *lev_at(k, i) = *lev_at(k, i - 1);
  lev_at(k, i)->w0 = (uint32_t)to | (uint32_t)LE_OFF << 24; lev_at(k, i)->w1 = off.w1;
  if (!a->open && i - a->ev0 < a->cur) a->cur++;
}
static uint32_t kr_moved(int t, const krev *e)       /* the note and the strike of a touch that was played, in the key there is now */
{
  const uint32_t v = e->w1 & 0xFFFFu;
  return tw_kit(t, LE_IN_TWO(e->k)) ? v : (v & ~127u) | (uint32_t)tr_note((int)(v & 127u), lp_tr - e->tr);
}
static void lay_early(int t)
{
  ld_n = 0;
  if (!lp_early) return;
  ltrack *k = &LK[t];
  const int32_t base = lay_time(t);
  uint32_t i = kr_w[t];
  while (i != kr_t[t] && (int32_t)(kc_now - KR(t, i - 1)->u) <= KP_EARLY) i--;
  for (; i != kr_w[t] && ld_n < 8; i++) {
    const krev *e = KR(t, i);
    if (!LE_IS_ON(e->k)) continue;
    const int ser = KR_S(e);
    uint32_t x[LE_DIMS]; int has = 0;
    for (uint32_t j = i + 1; j != kr_w[t]; j++) {
      const krev *o = KR(t, j);
      if (KR_S(o) != ser) continue;
      if (o->k != LE_OFF) { if (LE_IS_MOVE(o->k)) { x[LE_DIM(o->k)] = o->w1 & 0xFFFFu; has |= 1 << LE_DIM(o->k); } continue; }
      if (!lev_put(t, e->k, k->ser, (int)(LE_AS(kr_moved(t, e), has) & 0xFFFFu), base)) return;
      for (int i = 0; i < LE_DIMS; i++) { const int d = LE_ORDER(i); if (has >> d & 1) lev_put(t, LE_OF(d), k->ser, (int)x[d], base); }
      ld_add(k->ser++, (int)(o->w1 & 0xFFFFu), base + early_len((int32_t)(o->u - e->u)));
      break;
    }
  }
}
#endif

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
#ifdef AG_LOOP_SLOTS
  tp_starts++; lt_beats = 0; lt_c = 0;
  for (int t = 0; t < AG_TRACKS; t++) lt_off[t] = 0;
#endif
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
#ifdef AG_LOOP_SLOTS
  if (LETTERS) { int b = (int)(x + 0.5f); return b < 1 ? 1 : b > AGL_LETTER_BARS ? AGL_LETTER_BARS : b; }
#endif
  if (!M) {
    int b = (int)(x + 0.5f);
    return b < 1 ? 1 : b > AGL_MAX_BARS ? AGL_MAX_BARS : b;
  }
  int bars = M; float best = 1e9f;
  for (int m = 1; m <= 8; m <<= 1) { float e = f_absf(x - (float)(M * m)); if (e < best) { best = e; bars = M * m; } }
  return bars;
}
#ifdef AG_LOOP_SLOTS
/* the bars a take closes on when REC, or the clock's stop, comes before the line it was asked to close on: the nearest it can
   have, and that line at most */
static int take_short(const ltrack *k)
{
  const float x = (float)k->rel * (1.0f / (float)U_BAR);
  int bars = k->target; float best = f_absf(x - (float)bars);
  for (int b = bars - 1; b >= 1; b--) { const float e = f_absf(x - (float)b); if (e < best && lp_fits(b) == 1) { best = e; bars = b; } }
  return bars;
}
static void lp_rec(int t);
static void hi_open(void);
static struct hist *hi_came(int t, int sl, int whole, int m);
static void hi_went(int t, int sl, int whole);
#endif
#ifdef AG_LOOP_SLOTS
/* A touch held as long as the loop is or longer sounds all the way round: its end is put just before its beginning. (Where
   it was laid, a moment past the line, it would end it a moment after it began, every time round.) */
static void take_whole(ltrack *k, int ev0, int32_t L)
{
  for (int i = ev0; i < k->nev; i++) {
    const lev off = *lev_at(k, i);
    if (LEV_K(&off) != LE_OFF || LEV_T(&off) < L) continue;
    int j = ev0;
    while (j < i && !(LEV_S(lev_at(k, j)) == LEV_S(&off) && LE_IS_ON(LEV_K(lev_at(k, j))))) j++;
    const int32_t to = LEV_T(lev_at(k, j)) + L - 1;
    if (j >= i || LEV_T(&off) <= to) continue;
    for (j = i; j > ev0 && LEV_T(lev_at(k, j - 1)) > to; j--) *lev_at(k, j) = *lev_at(k, j - 1);
    lev_at(k, j)->w0 = (uint32_t)to | (uint32_t)LE_OFF << 24; lev_at(k, j)->w1 = off.w1;
  }
}
static void take_miss(int t, int lap, int n, int32_t late)   /* the first n events of a take that has just closed */
{
  ltrack *k = &LK[t];
  const llap a = k->lp[lap];
  lp_ghost = late > lp_flam();
  for (int i = 0; i < n; i++) lp_event(t, a.layer, lev_at(k, a.ev0 + i), 0, 0.0f);
#ifdef AG_QUADS
  lp_waits(0);
#endif
  if (lp_ghost) { lp_ghost = 0; if (!ag_prm.tr[t].mute) ln_wake(t, U_BEAT); }
}
#endif
/* a first take gets its length: its events, laid from where it began, are put round the loop (a lap each time round) */
static void take_finalize(int t, int bars)
{
  ltrack *k = &LK[t];
  int32_t L = bars * U_BAR, p0 = k->ph0, wraps = 0;
  lay_release(t);                                    /* (what is still held ends here, in the take) */
  while (p0 >= L) p0 -= L;
#ifdef AG_LOOP_SLOTS
  while (p0 < 0) p0 += L;
  const int32_t others = LETTERS ? lt_len() : 0;     /* (its own bars are not there yet) */
#endif
  int first = k->ly0[k->nl - 1];
  llap *a = &k->lp[first];
#ifdef AG_LOOP_SLOTS
  const int32_t late = k->rel - L;                   /* how far past its line it closes */
  int miss = 0;                                      /* its events up to there: not heard yet, this time round */
  if (agp_set.lp_full) take_whole(k, a->ev0, L);
  while (miss < k->nev - a->ev0 && LEV_T(lev_at(k, a->ev0 + miss)) <= late) miss++;
#endif
  int i1 = k->nev;
  a->n = 0; a->open = 0;
  for (int i = a->ev0; i < i1; i++) {
    lev *e = lev_at(k, i);
    int32_t ph = p0 + LEV_T(e) - wraps;
#ifdef AG_PUNCH
    /* a punch-in held up to the end: the take closes some frames past its last line, and there its finger is let go. Taken
       round, that would let the pad go right after the loop's first line, as it begins */
    if (ph >= L && ph < L + U_BEAT / 8 && LEV_K(e) == LE_OFF && (ag_prm.tr[t].sound == AG_SOUND_PUNCH || tw_sound(t, 1) == AG_SOUND_PUNCH)) ph = L - 1;
#endif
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
#ifdef AG_LOOP_SLOTS
  const int m1 = LETTERS ? 1 : M ? M : lp_first(bars) ? lp_first(bars) : bars;
  k->asked = 0;
  hi_open(); hi_came(t, lk_slot[t], k->nl == 1, m1);
  lp_widen(bars, now);
  if (LETTERS) {                                     /* (the letter goes on where it is; a take that made it longer: where that is) */
    M = 1;
    if (L > others) { tp_pos = now; lt_off[t] = 0; }
  }
#endif
  if (!M) {                                          /* the first loop: the clock's top is where it began */
#ifdef AG_LOOP_SLOTS
    M = m1; Mx = 1; tp_pos = k->rel;
#else
    M = bars; tp_pos = k->rel;
#endif
    while (tp_pos >= 8 * M * U_BAR) tp_pos -= 8 * M * U_BAR;
  }
  laps_seek(k, first, now + 1);                      /* (what was just laid was just heard: from the next time round) */
#ifdef AG_LOOP_SLOTS
  if (late >= 0 && tp_run && !lp_halt && agp_set.lp_full) take_miss(t, first, miss, late);
#endif
  say(SAY_LOOP, t | bars << 4);
#ifdef AG_LOOP_SLOTS
  if (rec_nx >= 0 && tp_run) { int n = rec_nx; rec_nx = -1; lp_early = 1; lp_rec(n); lp_early = 0; }   /* (the take
                                                        handed over begins here) */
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
#ifdef AG_LOOP_SLOTS
  hi_open(); hi_came(t, lk_slot[t], 0, M);
#endif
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
#ifdef AG_LOOP_SLOTS
    lp_halt = 1;
#endif
    int r = rec_t;
    ltrack *k = &LK[r];
    if (k->st == AGL_ARMED) lay_cancel(r);
    else if (k->st == AGL_DUB) dub_close(r, SAY_LAYER_DONE);
#ifdef AG_LOOP_SLOTS
    else if (k->st == AGL_REC && k->asked) take_finalize(r, take_short(k));
#endif
    else if (k->st == AGL_REC) take_finalize(r, k->target ? k->target : take_bars(k));
  }
  tp_run = 0; tp_cin = 0;
#ifdef AG_LOOP_SLOTS
  lp_halt = 0;
#endif
  for (int t = 0; t < AG_TRACKS; t++) lp_notes_off(t, -1);
#ifdef AG_LOOP_SLOTS
  for (int t = 0; t < AG_TRACKS; t++) if (lk_q[t] >= 0) sl_swap(t, lk_q[t]);   /* (what was queued: in now, stopped) */
  if (lt_q >= 0) lt_change(lt_q, 1);
  lt_rest();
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
#ifdef AG_LOOP_SLOTS
      const int soon = k->asked ? take_short(k) : 0; /* (the line it was asked to close on is still to come: it closes now) */
      if (soon) k->asked = 0;
      if (k->target && !soon) { say(SAY_CLOSES, r | k->target << 4); return; }
      int bars = soon ? soon : take_bars(k);
#else
      if (k->target) { say(SAY_CLOSES, r | k->target << 4); return; }
      int bars = take_bars(k);
#endif
      if (k->rel >= bars * U_BAR) take_finalize(r, bars);
      else { k->target = bars; say(SAY_CLOSES, r | bars << 4); }
    }
    return;
  }
  ltrack *k = &LK[t & 3];
  t &= 3;
  if (k->nl >= AGL_LAYERS) { say(SAY_LAYERS_FULL, t); return; }
#ifdef AG_LOOP_SLOTS
  if (k->nlap >= LP_LAPS - 2) { laps_fold(k, 0); LP_CHANGED(); }
#endif
  if (k->nlap >= LP_LAPS - 2 || room(k) < 4 * LP_CH) { say(SAY_FULL, t); return; }
  demo_stop();                                       /* (the phrase gives the track up) */
  if (tp_run) { lay_begin(t); return; }
  if (agp_set.click == AGL_CLICK_OFF) { clock_start(); lay_begin(t); return; }
  k->st = AGL_ARMED; rec_t = t; tp_cin = U_BAR;      /* a bar of clicks first */
  say(SAY_ARMED, t);
}
#ifdef AG_LOOP_SLOTS
/* PE_REC with a length: b = the bars the take closes on by itself (0: when REC comes again). 128 + bars, while one is laid or
   counted in: that one's length is another now (128: open again), nothing else. */
static void lp_rec_for(int t, int b)
{
  const int bars = b & 127;
  if (b < 128) {
    if (rec_t < 0 || rec_t != (t & 3)) rec_want = bars;   /* (REC that closes a take begins none) */
    lp_rec(t);
    return;
  }
  if (rec_t < 0) return;
  ltrack *k = &LK[rec_t];
  if (k->st == AGL_ARMED) { rec_want = bars; return; }
  if (k->st != AGL_REC || (k->target && !k->asked) || (bars && (!lp_fits(bars) || k->rel >= bars * U_BAR))) return;   /* (REC
                                                        closes it already; or it is longer than that by now) */
  k->target = bars; k->asked = bars > 0;
}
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
#ifdef AG_LOOP_SLOTS
  hi_open(); hi_went(t, lk_slot[t], k->nl == 1);
  lp_none_left();
#else
  layer_drop(t);
#endif
  LP_CHANGED();
  if (!k->nl) { k->bars = 0; k->st = AGL_EMPTY; k->nlap = 0; k->nev = 0; trk_trim(k); lp_none_left(); }
  say(SAY_UNDONE, t | k->nl << 4);
}
static void lp_clear(int t, int quiet)               /* quiet 1: no word said, and nothing to undo; 2: no word said */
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
#ifdef AG_LOOP_SLOTS
  if (quiet != 1 && k->nl) { if (!quiet) hi_open(); hi_went(t, lk_slot[t], 1); }
#endif
  k->bars = 0; k->nl = 0; k->nlap = 0; k->nev = 0; k->st = AGL_EMPTY; k->target = 0;
  trk_trim(k);
  lp_none_left();
  if (!quiet) say(SAY_CLEARED, t);
}
#ifdef AG_LOOP_SLOTS
static void sl_clear_all(int undo)                   /* every slot's loop goes (not the ones that play: lp_clear) */
{
  for (int t = 0; t < AG_TRACKS; t++) {
    for (int s = 0; s < AGL_SLOTS; s++) {
      ltrack *k = &LS[t][s];
      if (s == lk_slot[t] || (!k->nch && !k->bars)) continue;   /* (a take in which nothing was played has bars and
                                                        no memory: it is a loop, and goes too) */
      if (undo && k->nl) { hi_went(t, s, 1); continue; }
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
  if (lp_any()) hi_open();
  const int ran = tp_run;
  sl_clear_all(1);
  for (int t = 0; t < AG_TRACKS; t++) { tp_run = ran; lp_clear(t, 2); }   /* (each of them ran, if they did) */
#else
  for (int t = 0; t < AG_TRACKS; t++) lp_clear(t, 1);
#endif
  M = 0; tp_run = 0; tp_cin = 0;
  say(SAY_ALL_CLEARED, 0);
}
static void lp_transport(int on)
{
  if (on && !tp_run) {
    if (!lp_any()) { say(SAY_EMPTY, sel); return; }
    if (rec_t >= 0 && LK[rec_t].st == AGL_ARMED) lay_cancel(rec_t);
#ifdef AG_LOOP_SLOTS
#endif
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
#ifdef AG_LOOP_SLOTS
static void lp_renew(int t)                         /* a track's sound changes: what is down in its loop begins again in the
                                                        new one, in this block (lp_block). Not a kit's strokes, before or
                                                        after. Asked before its touches are cut. t | 4: its second sound */
{
  const int two = t >> 2 & 1;
  t &= 3;
  for (int j = 0; j < LP_POLY; j++) {
    if (LN[t][j].on != 1 || LE_IN_TWO(LN[t][j].k) != two) continue;
    const int s = ct_find(SRC_LOOP, t, j);
    if (s < 0 || CT[s].kit || tw_kit(t, two) || !agp_set.lp_full) continue;
    LN[t][j].on = 2; lp_recut[t] = 1;
  }
}
#endif
/* the player's own: a track's touches were cut (its sound changed, or everything stopped): its loop touches are gone */
static void lp_track_cut(int t)
{
  for (int j = 0; j < LP_POLY; j++) {
#ifdef AG_LOOP_SLOTS
    if (LN[t & 3][j].on == 2 || LE_IN_TWO(LN[t & 3][j].k) != (t >> 2 & 1)) continue;   /* (down but unheard, or in its other sound: nothing was cut) */
#endif
    LN[t & 3][j].on = 0;
  }
}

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
  if (!lt_still) LP_CHANGED();
  ltrack *k = &LK[t];
  k->ph = 0; k->rel = 0; k->target = 0; laps_top(k);
  k->st = k->bars ? AGL_PLAY : AGL_EMPTY;
  if (LETTERS && agp_part_in) agp_part_in(t, s);     /* (its sound there, before anything of it is heard) */
}
static void lp_queue(int t, int s)                   /* PE_QUEUE */
{
  t &= 3;
  if (s >= 128 && s - 128 < AGL_SLOTS) s = lk_q[t] == s - 128 ? -1 : s - 128;   /* (+128: asked again calls it off,
                                                        judged here, in the order the asks came) */
  if (s < 0 || s >= AGL_SLOTS || s == lk_slot[t]) { lk_q[t] = -1; return; }
  lk_q[t] = (int8_t)s;
  if (LETTERS) { lt_hands(); lt_hush[t] = 0; lt_fresh = 1; }
  if (!tp_run && rec_t != t) {                       /* (the clock stopped: at once) */
    sl_swap(t, s);
    for (int u = 0; u < AG_TRACKS; u++) if (lk_slot[u] != s) return;
    lt_now = s;                                      /* (all of them are there: that is the letter now) */
  }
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
  hi_open(); hi_went(t, s, 1);
  if (kp_last[t] == s) kp_last[t] = -1;
  lp_none_left();
  say(SAY_CLEARED, t);
}
static void lp_queue_set(int s)                      /* PE_QUEUE_SET */
{
  if (LETTERS) { lt_ask(AGLT_LETTER, s); return; }
  if (s < 0 || s >= AGL_SLOTS) return;
  for (int t = 0; t < AG_TRACKS; t++) if (sl_bars(t, s)) lp_queue(t, s);
}

/* ---- Undo and Redo (PE_STEP): every change to the loops, on any track and in any slot, in the order they were made: a loop
   or a layer came (laid, or kept), or it went (cleared, or taken off). What is not in the loops just now waits in its
   entry, with its memory; when that is wanted for something new, the oldest are forgotten. Several of one group (all
   cleared) go and come back together. A new change forgets what was undone. */
#define HI_N 64                                      /* (more than every slot of every track: CLEAR ALL is a group) */
typedef struct hist {
  uint8_t came, whole, t, s;                         /* it came (else it went); a whole loop (else a layer); where */
  uint8_t run, keep, live;                           /* the clock ran when it left; it came by "Keep that"; its track was
                                                        at its slot when it left */
  uint32_t grp;
  int m;                                             /* the first loop's bars with it there */
  int32_t off; uint32_t starts;                      /* where it was round its loop against the clock, and which run of it */
  uint32_t kr0, kr1;                                 /* (a keep) kr_from before it and after */
  float bpm0, bpm1, fit;                             /* (a keep that set the tempo; else 0) before, after, and what was played */
  int32_t end, last;                                 /* its end and its last touch, in units: kp_need */
  int home, hoff;                                    /* lp_home and lp_off as it left */
  ltrack k;                                          /* what is not in the loops */
} hist;
static hist HI[HI_N];
static uint8_t ho[HI_N];                             /* their order: [0, hi_at) can be undone, [hi_at, hi_n) done again */
static int hi_n, hi_at;
static uint32_t hi_grp;
static void hi_init(void) { hi_n = hi_at = hi_ch = 0; hi_grp = 0; for (int i = 0; i < HI_N; i++) { ho[i] = (uint8_t)i; HI[i].k.nch = 0; } }
static void hi_free(hist *e) { hi_ch -= e->k.nch; e->k.nev = 0; trk_trim(&e->k); }
static void hi_cut(int n) { while (hi_n > n) hi_free(&HI[ho[--hi_n]]); if (hi_at > hi_n) hi_at = hi_n; }
static void hi_none(void) { hi_cut(0); }
static int hi_forget(void)                           /* the oldest group goes (none to undo: the last to do again) */
{
  if (!hi_n) return 0;
  if (!hi_at) { uint32_t g = HI[ho[hi_n - 1]].grp; while (hi_n && HI[ho[hi_n - 1]].grp == g) hi_cut(hi_n - 1); return 1; }
  uint32_t g = HI[ho[0]].grp;
  while (hi_at && HI[ho[0]].grp == g) {
    uint8_t x = ho[0];
    hi_free(&HI[x]);
    for (int i = 1; i < hi_n; i++) ho[i - 1] = ho[i];
    ho[--hi_n] = x; hi_at--;
  }
  return 1;
}
static void hi_open(void) { hi_cut(hi_at); hi_grp++; }   /* a new change (or a group of them) */
static hist *hi_push(int t, int sl, int whole, int came)
{
  if (hi_n >= HI_N) hi_forget();
  hist *e = &HI[ho[hi_n++]];
  hi_at = hi_n;
  memset(e, 0, sizeof *e);
  e->grp = hi_grp; e->t = (uint8_t)t; e->s = (uint8_t)sl; e->whole = whole != 0; e->came = came != 0;
  return e;
}
static int hi_room(const hist *e, int want)          /* so many pieces free, for e: the oldest changes are forgotten for
                                                        them, then what could be done again; never e's own group */
{
  if (nfree + hi_ch < want) return 0;
  while (nfree < want) {
    if (hi_at && HI[ho[0]].grp != e->grp) { hi_forget(); continue; }
    if (hi_n <= hi_at || HI[ho[hi_n - 1]].grp == e->grp) return 0;
    const uint32_t g = HI[ho[hi_n - 1]].grp;
    while (hi_n > hi_at && HI[ho[hi_n - 1]].grp == g) hi_cut(hi_n - 1);
  }
  return 1;
}
static hist *hi_came(int t, int sl, int whole, int m) { hist *e = hi_push(t, sl, whole, 1); e->m = m; return e; }
static ltrack *sl_at(int t, int s) { return s == lk_slot[t] ? &LK[t] : &LS[t][s]; }
static int hi_out(hist *e)                           /* what e tells of leaves the loops, into e; 0: there was no room to
                                                        put a layer aside, so it is gone */
{
  const int t = e->t, live = e->s == lk_slot[t];
  ltrack *k = sl_at(t, e->s);
  int kept = 1;
  e->home = lp_home; e->hoff = lp_off;
  e->live = live != 0; e->run = tp_run != 0; e->starts = tp_starts; e->off = live && tp_run ? k->ph - tp_pos : 0;
  if (!live) e->starts--;                            /* (a loop that waited has no place of its own) */
  if (live) lp_notes_off(t, e->whole ? -1 : k->nl - 1);
  if (e->whole) {
    e->k = *k; memset(k, 0, sizeof *k);
    if (lk_q[t] == e->s) lk_q[t] = -1;
  } else {
    const int first = k->ly0[k->nl - 1], from = k->lp[first].ev0, n = k->nev - from;
    ltrack *x = &e->k;
    memset(x, 0, sizeof *x);
    kept = hi_room(e, (n + LP_CH - 1) / LP_CH);
    if (kept) {
      for (int i = 0; i < n; i++) {
        if (!(i & (LP_CH - 1))) x->ch[x->nch++] = lfree[--nfree];
        *lev_at(x, i) = *lev_at(k, from + i);
      }
      x->nev = n; x->nl = 1; x->bars = k->bars; TR_COPY(x, 0, k, k->nl - 1); x->nlap = k->nlap - first;
      for (int i = 0; i < x->nlap; i++) { x->lp[i] = k->lp[first + i]; x->lp[i].ev0 -= from; x->lp[i].layer = 0; }
    }
    k->nev = from; k->nlap = first; k->nl--;
    trk_trim(k);
  }
  hi_ch += e->k.nch;
  return kept;
}
static int hi_in(hist *e)                            /* and comes back; 0: it cannot */
{
  const int t = e->t, none = !lp_any();
  if (e->whole && e->live && !LK[t].bars && lk_slot[t] != e->s) sl_swap(t, e->s);   /* (its track was sent elsewhere since,
                                                        where there is nothing: it comes back to where it played) */
  const int live = e->s == lk_slot[t];
  ltrack *k = sl_at(t, e->s), *x = &e->k;
  if (e->whole ? k->bars || !x->bars : !k->bars || k->nl >= AGL_LAYERS || !x->nlap || k->nch + x->nch > LP_PIECES) return 0;
  if (!e->whole && k->nlap + x->nlap > LP_LAPS) { laps_fold(k, 0); laps_fold(x, 0); if (k->nlap + x->nlap > LP_LAPS) return 0; }
  hi_ch -= x->nch;
  if (e->whole) { *k = *x; k->st = AGL_PLAY; k->ph = 0; k->rel = 0; k->target = 0; k->full = 0; }
  else {
    const int at = k->nev;
    k->ly0[k->nl] = (uint8_t)k->nlap; TR_COPY(k, k->nl, x, 0);
    for (int i = 0; i < x->nlap; i++) { llap *a = &k->lp[k->nlap++]; *a = x->lp[i]; a->ev0 += at; a->layer = (uint8_t)k->nl; }
    k->nl++;
    if (!(at & (LP_CH - 1))) for (int i = 0; i < x->nch; i++) k->ch[k->nch++] = x->ch[i];   /* (its pieces as they are) */
    else {                                           /* (a piece read is a piece free: at most one more is wanted) */
      if (x->nev > LP_CH - (at & (LP_CH - 1)) && !hi_room(e, 1)) {
        k->nl--; k->nlap = k->ly0[k->nl]; hi_ch += x->nch;
        return 0;
      }
      for (int i = 0; i < x->nev; i++) {
        if (at + i >= k->nch * LP_CH) k->ch[k->nch++] = lfree[--nfree];
        *lev_at(k, at + i) = *lev_at(x, i);
        if (((i + 1) & (LP_CH - 1)) == 0 || i + 1 == x->nev) lfree[nfree++] = x->ch[i / LP_CH];
      }
    }
    k->nev = at + x->nev;
  }
  memset(x, 0, sizeof *x);
  if (!M) { M = e->m; Mx = 1; }
  lp_widen(k->bars, -1);
  if (none && e->run && !tp_run) { demo_stop(); clock_start(); }   /* (the last one's going had stopped the clock) */
  if (!live) return 1;
  if (!tp_run) { k->ph = 0; laps_top(k); return 1; }
  const int32_t Lk = L_of(k);
  if (e->whole) { k->ph = (tp_pos + (e->starts == tp_starts ? e->off : 0)) % Lk; if (k->ph < 0) k->ph += Lk; }
  lp_chase(t, U_BEAT / 2);
  return 1;
}
static void hi_went(int t, int sl, int whole)
{
  int m = M;
  hist *e = hi_push(t, sl, whole, 0);
  e->m = m;
  if (!hi_out(e)) hi_none();
}
static void tempo_set(float bpm)                     /* the player itself sets the tempo, and tells the screens */
{
  ag_prm.tempo = bpm;
  agp_st.lp_bpm = bpm; agp_st.lp_bpm_n = agp_st.lp_bpm_n + 1u;
}
static void hi_step(int again);
static void lp_step(int again)                       /* PE_STEP: the last change undone, or (again) the last one undone done */
{
  if (rec_t >= 0) {
    int r = rec_t;
    if (!again) { lay_cancel(r); say(SAY_CANCELLED, r); }   /* (what is being laid is called off first) */
    return;
  }
  if (again ? hi_at >= hi_n : hi_at <= 0) { say(SAY_NOTHING_OFF, sel); return; }
  hi_step(again);
}
static void lp_rekey(void);
static void lp_moved(int by);
/* e's loop comes back where there is none: the key is counted from where it was with it there, so that it is in the octave it
   would be in had it stayed, however the key went meanwhile. Only octaves move here (the key is what it is): what was played
   and not kept yet stays where it was played. */
static void hi_home(const hist *e)
{
  if (agp_set.lp_full != 1 || e->home < 0) return;
  const int by = e->hoff + tr_near(agp_set.key - e->home) - lp_tr;
  if (by % 12) return;                               /* (it was made while the loops did not go with the key) */
  lp_home = e->home; lp_off = e->hoff;
  if (!by) return;
  lp_moved(by);
  for (int t = 0; t < AG_TRACKS; t++) for (uint32_t i = kr_t[t]; i != kr_w[t]; i++) KR(t, i)->tr = (int16_t)(KR(t, i)->tr + by);
}
static void hi_step(int again)                       /* (there is one) */
{
  lp_rekey();                                        /* (a key that came in this same block has not moved the loops yet) */
  const uint32_t g = HI[ho[again ? hi_at : hi_at - 1]].grp;
  int n = 0, ok = 1, in = 0, whole = 0, t = 0, s = 0;
  while (ok && (again ? hi_at < hi_n : hi_at > 0)) {
    hist *e = &HI[ho[again ? hi_at : hi_at - 1]];
    if (e->grp != g) break;
    t = e->t; s = e->s; whole = e->whole; in = again ? e->came : !e->came;
    if (in && !lp_any()) hi_home(e);
    ok = in ? hi_in(e) : hi_out(e);
    if (e->keep) { kr_from[t] = again ? e->kr1 : e->kr0; }
    kp_last[t] = -1;
    if (e->keep && again) { kp_last[t] = (int8_t)s; kp_prev[t] = e->kr0; }
    if (rec_t < 0 && e->bpm1 > 0.0f && ag_prm.tempo == (again ? e->bpm0 : e->bpm1)) tempo_set(again ? e->bpm1 : e->bpm0);
    hi_at += again ? 1 : -1; n++;
  }
  if (!ok) hi_none();
  lp_none_left();
  LP_CHANGED();
  say(SAY_STEP, t | s << 4 | (again != 0) << 8 | in << 9 | whole << 10 | (n > 1) << 11);
}
/* the keep that the last change was, if it set the tempo and nothing changed since: the tempo it was before can be had
   back with the loop fitted to it (lp_stay) */
static int kp_need(int32_t end, int32_t last);
static hist *hi_offer(void)
{
  if (rec_t >= 0 || !hi_at) return 0;
  hist *e = &HI[ho[hi_at - 1]];
  if (!e->keep || e->bpm1 <= 0.0f || ag_prm.tempo != e->bpm1) return 0;
  const float r = e->bpm0 / e->fit;                  /* (longer than a first loop can be at that tempo: not offered) */
  return kp_need((int32_t)((float)e->end * r), (int32_t)((float)e->last * r)) <= (LETTERS ? AGL_LETTER_BARS : AGL_MAX_BARS) ? e : 0;
}

/* ---- "Keep that" (PE_KEEP): the phrase just played on a track, not laid by REC, becomes a loop in its next free slot.
   The phrase: the touches since the last rest of a bar or more (none: since what was kept last, or as far as the ring
   goes). It starts on the bar line before its first touch (a touch a sixteenth or less before a line counts from that
   line, at its very top); with the clock stopped its first touch is beat one. It goes round in as many bars as it takes
   (or as it was asked): 1, 2, 4 or 8, or with loops already M, 2M, 4M or 8M; a longer one keeps its last bars. Into
   the slot that plays if that is empty (then it plays on at once, in time; the clock stopped: it starts, as if the
   phrase had been laid), else the next empty one after it (it waits there; none: nothing kept). Never the same touches
   twice; UNDO takes it back (until a layer is laid on that track).
   With no loop at all and the clock stopped nobody hears a click, and a person plays at a speed of their own: it is found in
   when the touches came (kp_speed), the tempo becomes that, and the loop goes round as it was played (as Ableton's Capture has
   it). PE_STAY: rather the tempo there was, and the loop fitted to its bars. */
static void kr_init(void)
{
  memset(KS, 0, sizeof KS);
  for (int s = 0; s < AG_TOUCH; s++) KS[s].ser = -1;
  for (int t = 0; t < AG_TRACKS; t++) { kr_w[t] = kr_t[t] = kr_id[t] = kr_from[t] = 0; kr_ser[t] = 0; kp_last[t] = -1; kp_prev[t] = 0; }
  kc_now = kc_du = 0; kc_frac = 0;
}
static int kp_letter;                                /* (letters) the bars of the letter it goes into; 0: nothing in it */
static int kp_bars(int want)                         /* the bars a kept loop goes round in, for a phrase of want */
{
  if (LETTERS) {                                     /* (what fits the letter: a part of it, or so many times it) */
    for (int c = want < 1 ? 1 : want; c <= AGL_LETTER_BARS; c++)
      if (kp_letter ? c % kp_letter == 0 || kp_letter % c == 0 : !(c & (c - 1))) return c;
    return AGL_LETTER_BARS;
  }
  int base = M ? M : 1, b = base;
  while (b < want && b < 8 * base) b <<= 1;
  return b;
}
/* the bars a phrase takes: end: where its last touch let go, last: where that began. A last touch held a little over the
   bar line takes no bar more: hands do not let go on the line, and the loop would have a bar of nothing. */
static int kp_need(int32_t end, int32_t last)
{
  int n = end <= 0 ? 1 : (int)((end + U_BAR - 1) / U_BAR);
  const int32_t line = (n - 1) * U_BAR;
  if (n > 1 && end - line <= U_BEAT && line - last >= end - line) n--;   /* (most of it is before the line) */
  return n;
}
/* The speed a phrase was played at, from when its touches began (event pb on), in beats a minute; 0: they do not tell. Every
   tempo from a half slower to twice as fast as the one set is held against them on a grid of beats, halves, thirds and
   quarters of one: how far off it they are (as a part of what chance would give), a little against finer grids and against
   tempos far from the one set or that few people play at (which settles whether it is 80 or 160), and for touches on the strong beats of a bar. The
   best one is then drawn through all of them. */
#define KS_ON 32
static float kp_speed(int t, uint32_t pb, float bpm)
{
  float x[KS_ON];                                    /* (seconds; touches within 70 ms are one: a chord) */
  int n = 0; float last = 0, xl = 0, wide = 0;       /* the last one of all; the longest wait between two */
  const uint32_t w = kr_w[t], f0 = KR(t, pb)->f;
  for (uint32_t i = pb; i != w; i++) {
    const krev *e = KR(t, i);
    if (!LE_IS_ON(e->k)) continue;
    float at = (float)(e->f - f0) / SR;
    if (at - xl <= 0.07f) continue;
    if (at - xl > wide) wide = at - xl;
    xl = at;
  }
  for (uint32_t i = pb; i != w && n < KS_ON; i++) {
    const krev *e = KR(t, i);
    if (!LE_IS_ON(e->k)) continue;
    float at = (float)(e->f - f0) / SR;
    if (n && at - last <= 0.07f) continue;
    if (n >= 5 && at > 14.0f) break;
    x[n++] = last = at;
  }
  if (n < 3) return 0.0f;
  static const float FINE[5] = { 0, 0.0f, 0.05f, 0.24f, 0.17f };
  float best = 1e9f, bt = 0, br = 1; int bd = 1;
  const float lo = f_clamp(bpm * 0.6f, 40.0f, 60.0f), hi = f_clamp(bpm * 1.6f, 180.0f, 240.0f);
  for (float T = lo; T <= hi; T *= 1.003f) {
    const float b = T * (1.0f / 60.0f), odd = T > 140.0f ? T / 140.0f - 1.0f : T < 70.0f ? 70.0f / T - 1.0f : 0.0f;   /* (few play there) */
    const float far = (T > bpm ? T / bpm - 1.0f : bpm / T - 1.0f) + odd;
    float strong = 0;
    for (int i = 0; i < n; i++) {
      float y = x[i] * b, p = y - 4.0f * (float)(int)(y * 0.25f + 0.02f);   /* (its place in the bar) */
      strong += f_absf(p) < 0.12f ? 1.0f : f_absf(p - 2.0f) < 0.12f ? 0.6f : f_absf(p - 1.0f) < 0.12f || f_absf(p - 3.0f) < 0.12f ? 0.35f : 0.0f;
    }
    /* (and against a loop with a hole at its end, wider than any wait in the phrase. One that ends on the bar line it goes
       round on has none) */
    float hole = 0, lb = xl * b * 0.25f;             /* (the last touch, in bars) */
    if (lb < 7.95f) {
      int bars = 1;
      while ((float)bars < lb - 0.03f) bars <<= 1;
      if (lb < (float)bars - 0.03f) { hole = (float)bars - lb - wide * b * 0.25f - 0.03f; hole = hole > 0 ? hole / (float)bars : 0; }
    }
    const float over = 0.3f * far - 0.25f * strong / (float)n + 1.2f * hole;
    for (int d = 1; d <= 4; d++) {
      if (over + FINE[d] >= best) continue;
      float sum = 0, sq = 0;
      for (int i = 0; i < n; i++) { float y = x[i] * b * (float)d, r = y - (float)(int)(y + 0.5f); sum += r; sq += r * r; }
      sum /= (float)n;
      const float var = sq / (float)n - sum * sum, rms = (var > 0 ? __builtin_sqrtf(var) : 0) * (1.0f / 0.2887f);
      const float c = rms + over + FINE[d];
      if (c < best) { best = c; bt = T; bd = d; br = rms; }
    }
  }
  if (br > (n > 3 ? 0.55f : 0.2f)) return 0.0f;
  /* the line through all of the phrase's touches: which step of the grid each is on, counted on from the one before */
  float st = bt * (float)bd / 60.0f, sx = 0, sy = 0, sxx = 0, sxy = 0, m = 0, k = 0, was = 0;
  int first = 1;
  for (uint32_t i = pb; i != w; i++) {
    const krev *e = KR(t, i);
    if (!LE_IS_ON(e->k)) continue;
    float at = (float)(e->f - f0) / SR;
    if (!first && at - was <= 0.07f) continue;
    if (!first) k += (float)(int)((at - was) * st + 0.5f);
    first = 0; was = at;
    m += 1; sx += k; sy += at; sxx += k * k; sxy += k * at;
  }
  const float den = m * sxx - sx * sx, slope = den > 0 ? (m * sxy - sx * sy) / den : 0;   /* (seconds a step) */
  if (slope <= 0) return bt;
  const float T = 60.0f / (slope * (float)bd);
  return T > bt * 0.94f && T < bt * 1.06f ? T : bt;
}
static void lap_turn(ltrack *k, int32_t by)          /* a loop of one lap begins so much later in its round: what goes past its
                                                        end is the next time round, a lap of its own */
{
  const int32_t L = L_of(k);
  const int n = k->nev;
  if (by <= 0) return;
  for (int i = 0; i < n; i++) {
    lev *e = lev_at(k, i);
    int32_t ph = LEV_T(e) + by;
    if (ph >= L) {
      ph -= L;
      if (k->nlap == 1) { k->lp[1] = k->lp[0]; k->lp[1].ev0 = i; k->lp[1].n = n - i; k->lp[0].n = i; k->nlap = 2; }
    }
    e->w0 = (e->w0 & 0xFF000000u) | (uint32_t)ph;
  }
}
static void kp_in(int t, int32_t at)                 /* a kept loop goes on from at, counted from its top (k->ph: the same,
                                                        round the loop): all of it was just heard, unless it has gone round since */
{
  ltrack *k = &LK[t];
  const int32_t L = L_of(k);
  if (at < L) laps_seek(k, 0, k->ph + 1);
  else if (at - L > lp_flam() || !agp_set.lp_full) lp_chase(t, U_BEAT / 2);
  else { lp_notes_off(t, -1); laps_top(k); lp_range(t, 0, k->ph + 1, 0, 0.0f); }   /* (just now: from its top) */
}
static void kp_plays(int t, int32_t at)              /* the clock starts with track t's loop at units from its top */
{
  clock_start();
  const int32_t own = at;
  int32_t top = LETTERS && lt_len() ? lt_len() : LP_ROUND, bu;
  while (at >= top) at -= top;
  tp_pos = at; bu = at;
  while (bu >= U_BAR) bu -= U_BAR;
  tp_beat = 0; beat_u = bu;
  while (beat_u >= U_BEAT) { beat_u -= U_BEAT; tp_beat++; }
  for (int u = 0; u < AG_TRACKS; u++) {
    ltrack *x = &LK[u];
    if (!x->bars) continue;
    int32_t p = at, Lx = L_of(x);
    while (p >= Lx) p -= Lx;
    x->ph = p;
    if (u == t) kp_in(t, own); else lp_chase(u, U_BEAT / 2);
  }
}
static int kp_keep(int t, int ask)
{
  t &= 3;
  if (rec_t == t) { say(SAY_NOTHING_LAID, t); return -1; }   /* (being laid, or counted in: REC has it) */
  const uint32_t w = kr_w[t], i0 = kr_find(t, kr_from[t]);
  /* the last phrase: from the last ON after a rest of a bar or more (nothing held, a bar long) */
  uint16_t held[AG_TOUCH]; int nh = 0, has = 0; uint32_t pb = 0, last_up = 0, on_last = 0;
  for (uint32_t i = i0; i != w; i++) {
    const krev *e = KR(t, i);
    int ser = KR_S(e);
    if (LE_IS_ON(e->k)) {
      if (!nh && (!has || (int32_t)(e->u - last_up) >= U_BAR)) { pb = i; has = 1; }
      if (nh < AG_TOUCH) held[nh++] = (uint16_t)ser;
      on_last = i;
    } else if (e->k == LE_OFF) {
      for (int j = 0; j < nh; j++) if (held[j] == ser) { held[j] = held[--nh]; if (!nh) last_up = e->u; break; }
    }
  }
  if (!has) { say(SAY_NOTHING_LAID, t); return -1; }
  /* the slot: the one that plays if it is empty, else the next empty one */
  int c = lk_slot[t], slot = -1;
  if (!LK[t].bars) slot = c;
  else for (int d = 1; d < AGL_SLOTS && slot < 0; d++) { int q = (c + d) % AGL_SLOTS; if (!LS[t][q].bars) slot = q; }
  if (slot < 0) { say(SAY_SLOTS_FULL, t); return -1; }
  kp_letter = 0;
  if (LETTERS) for (int u = 0; u < AG_TRACKS; u++) if (sl_bars(u, slot) > kp_letter) kp_letter = sl_bars(u, slot);
  /* its time: the clock's units; or, with no loop and no clock, the frames it came at, at the speed it was played */
  const krev *f = KR(t, pb);
  const int own = !M && !tp_run && tp_cin <= 0;
  const float bpm0 = ag_prm.tempo < 40.0f ? 40.0f : ag_prm.tempo > 240.0f ? 240.0f : ag_prm.tempo;
  const float fit = own ? kp_speed(t, pb, bpm0) : 0.0f;
  const float upf = (fit > 0.0f ? fit : bpm0) * (float)U_BEAT / (60.0f * SR);
#define KP_T(e) (own ? (int32_t)((float)((e)->f - f->f) * upf + 0.5f) : (int32_t)((e)->u - f->u))   /* (units since its first touch) */
  const int32_t kp_now = own ? (int32_t)((float)(now - f->f) * upf + 0.5f) : (int32_t)(kc_now - f->u);
  /* where it starts, and how long it is */
  int32_t S = 0;
  if (f->bp >= 0 && !own) S = f->bp > U_BAR - KP_EARLY ? U_BAR - f->bp : -f->bp;
  const int32_t E = (nh ? kp_now : KP_T(KR(t, w - 1))) - S, on1 = KP_T(KR(t, on_last)) - S;
  int need = kp_need(E, on1);
  /* a phrase that ends on the line where it would go round, on what it began with: that is its beginning again, so it goes
     round there (else most of the loop would be silence) */
  uint32_t stop = w;
  for (int x = kp_bars(1); x < need; x <<= 1) {
    const int32_t line = x * U_BAR;
    if (f_absf((float)(on1 - line)) > KP_EARLY || kp_bars(x) != x || kp_bars(need) == x || ask > 0) continue;
    uint32_t top[4] = { 0, 0, 0, 0 }; int same = 1; uint32_t at = w;
    for (uint32_t i = pb; i != w; i++) {
      const krev *e = KR(t, i);
      if (!LE_IS_ON(e->k)) continue;
      const int32_t ph = KP_T(e) - S; const int note = (int)(e->w1 & 127u);
      if (ph <= KP_EARLY) top[note >> 5] |= 1u << (note & 31);
      else if (ph >= line - KP_EARLY) { if (at == w) at = i; if (!(top[note >> 5] >> (note & 31) & 1u)) same = 0; }
    }
    if (same && at != w) { need = x; stop = at; }
    break;
  }
  int bars = ask > 0 && lp_fits(ask) && !LETTERS ? ask : kp_bars(ask > 0 ? ask : need);
  if (need > bars) S += (need - bars) * U_BAR;       /* (longer than it can be: its last bars) */
  int32_t L = bars * U_BAR;
  /* the room it needs: its notes all, and as many of its moves as there is room for (every one, or every second ...) */
  int nmove = 0, nnote = 0, every = 1;
  for (uint32_t i = pb; i != w; i++) {
    const krev *e = KR(t, i);
    if (KP_T(e) - S < -KP_EARLY) continue;
    if (e->k >= LE_BEND && e->k <= LE_SLIDE) nmove++; else nnote++;
  }
  const int32_t can = ((pieces() < LP_PIECES ? pieces() : LP_PIECES) - 4) * LP_CH - 4 * AG_TOUCH;   /* (and REC can still begin) */
  if (nnote > can) { say(SAY_FULL, t); return -1; }
  while (nmove / every > can - nnote) every <<= 1;
  /* the loop: its touches from the phrase's, in time. A touch begun before S (more than a sixteenth) and still
     sounding there begins at the top, as it was at S: its last bend, press and slide before S with it. */
  static ltrack nk; memset(&nk, 0, sizeof nk);
  uint16_t on[64]; int32_t from[64]; int non = 0, n = 0, kept = 0, turn = 0;   /* (on: its touches still down, as the loop is made; from:
                                                        when each began) */
  struct { uint16_t ser; uint8_t k, has; uint32_t w1, x[LE_DIMS]; } pre[64];   /* (begun before S, not let go yet) */
  int npre = 0;
#define KP_ROOM() do { if (nk.nev >= nk.nch * LP_CH) nk.ch[nk.nch++] = piece(); } while (0)
  for (uint32_t i = pb; ; i++) {
    const krev *e = i != w ? KR(t, i) : 0;
    int32_t ph = e ? KP_T(e) - S : L;
    if (e && ph < 0 && !LE_IS_ON(e->k)) {   /* (before S: a held touch's moves and ends) */
      int ser = KR_S(e), q = 0;
      while (q < npre && pre[q].ser != ser) q++;
      if (q < npre) {
        if (e->k == LE_OFF) { pre[q] = pre[--npre]; continue; }
        pre[q].x[LE_DIM(e->k)] = e->w1; pre[q].has |= (uint8_t)(1 << LE_DIM(e->k)); continue;
      }
    }
    if (e && ph < -KP_EARLY && LE_IS_ON(e->k)) {
      if (npre < 64) { pre[npre].ser = (uint16_t)KR_S(e); pre[npre].k = e->k; pre[npre].w1 = (e->w1 & 0xFFFF0000u) | kr_moved(t, e);
        pre[npre].has = 0; npre++; }
      continue;
    }
    if (npre && (!e || ph >= 0)) {                   /* (at S: what is held there begins) */
      for (int q = 0; q < npre; q++) {
        if (non >= 64) break;
        for (int i = -1; i < LE_DIMS; i++) {
          const int x = i < 0 ? -1 : LE_ORDER(i);
          if (x >= 0 && !(pre[q].has >> x & 1)) continue;
          KP_ROOM();
          lev *v = lev_at(&nk, nk.nev);
          v->w0 = x < 0 ? (uint32_t)pre[q].k << 24 : (uint32_t)LE_OF(x) << 24;
          v->w1 = x < 0 ? LE_AS(pre[q].w1, pre[q].has) : pre[q].x[x];
          nk.nev++; n++;
          if (x < 0) { from[non] = 0; on[non++] = pre[q].ser; kept++; }
        }
      }
      npre = 0;
    }
    if (!e) break;
    int ser = KR_S(e), j = -1;
    for (int q = 0; q < non; q++) if (on[q] == ser) j = q;
    if (LE_IS_ON(e->k)) {
      if (ph >= L || non >= 64 || (int32_t)(i - stop) >= 0) continue;
      j = non++; on[j] = (uint16_t)ser; from[j] = ph; kept++;
    } else if (j < 0) continue;
    if (e->k == LE_OFF && from[j] < 0) { const int32_t least = early_len(ph - from[j]); if (ph < least) ph = least; }
    if (ph < 0) ph = 0;
    if (ph >= L) { if (e->k == LE_OFF) { ph = L - 1; } else continue; }
    if (every > 1 && e->k >= LE_BEND && e->k <= LE_SLIDE && ++turn % every) continue;
    KP_ROOM();
    int at = nk.nev;                                 /* (an early tap's end may come after what was played next) */
    for (; at > 0 && LEV_T(lev_at(&nk, at - 1)) > ph; at--) *lev_at(&nk, at) = *lev_at(&nk, at - 1);
    lev *v = lev_at(&nk, at);
    v->w0 = (uint32_t)ph | (uint32_t)e->k << 24;
    v->w1 = LE_IS_ON(e->k) ? (e->w1 & 0xFFFF0000u) | kr_moved(t, e) : e->w1;
    nk.nev++; n++;
    if (e->k == LE_OFF) { on[j] = on[--non]; from[j] = from[non]; }
  }
  int32_t end = nh ? kp_now - S : L - 1;             /* (what is still held lets go where it is now, or at the end) */
  if (end >= L) end = L - 1;
  if (end < 0) end = 0;
  for (int q = 0; q < non; q++) {
    KP_ROOM();
    int32_t last = nk.nev ? LEV_T(lev_at(&nk, nk.nev - 1)) : 0;
    lev *v = lev_at(&nk, nk.nev);
    v->w0 = (uint32_t)(end > last ? end : last) | (uint32_t)LE_OFF << 24; v->w1 = (uint32_t)on[q] << 16 | 32768u;
    nk.nev++; n++;
  }
#undef KP_ROOM
#undef KP_T
  if (!kept) { nk.nev = 0; trk_trim(&nk); say(SAY_NOTHING_LAID, t); return -1; }
  if (!lp_any()) lp_home_here();
  nk.bars = bars; nk.nl = 1; nk.nlap = 1; nk.ly0[0] = 0; TR_SET(&nk, 0, lp_tr);
  nk.lp[0].ev0 = 0; nk.lp[0].n = n; nk.lp[0].cur = 0; nk.lp[0].layer = 0; nk.lp[0].open = 0;
  nk.st = AGL_PLAY;
  kp_prev[t] = kr_from[t]; kr_from[t] = kr_id[t]; kp_last[t] = (int8_t)slot;
  const int32_t others = LETTERS ? lt_len() : 0;
  if (!M) { M = LETTERS ? 1 : lp_first(bars) ? lp_first(bars) : bars; Mx = 1; }
  LP_CHANGED();
  hi_open();
  hist *h = hi_came(t, slot, 1, M);
  h->keep = 1; h->kr0 = kp_prev[t]; h->kr1 = kr_from[t]; h->end = E; h->last = on1;
  if (fit > 0.0f) {
    const float to = (float)(int)(f_clamp(fit, 40.0f, 240.0f) + 0.5f);   /* (whole beats a minute, as the screens have it) */
    if (to != ag_prm.tempo) { h->bpm0 = bpm0; h->bpm1 = to; h->fit = fit; tempo_set(to); }
  }
  const int said = t | slot << 4 | bars << 8 | (h->bpm1 > 0.0f ? (int)h->bpm1 : 0) << 16;
  if (slot != c) { lp_widen(bars, -1); LS[t][slot] = nk; say(SAY_KEPT, said); return slot; }
  lp_notes_off(t, -1);
  LK[t].nev = 0; trk_trim(&LK[t]);
  LK[t] = nk;
  ltrack *k = &LK[t];
  int32_t at = kp_now - S;
  if (at < 0) at = 0;
  if (tp_run && tp_cin <= 0) {                       /* plays on, in time, from what comes next */
    k->ph = at % L;
    if (LETTERS) {                                   /* (its top is where the letter was then) */
      if (others) {
        int32_t p0 = (tp_pos - at) % others;
        if (p0 < 0) p0 += others;
        lap_turn(k, p0 % L);
        k->ph = (at + p0) % L;
      }
      if (L > others) { tp_pos = k->ph; lt_off[t] = 0; }
    }
    lp_widen(bars, k->ph);
    kp_in(t, at);
  } else if (!tp_cin) { lp_widen(bars, -1); kp_plays(t, at); }   /* the clock starts, as if the phrase had been laid */
  say(SAY_KEPT, said);
  return slot;
}
static void lp_stay(void)                            /* PE_STAY */
{
  hist *h = hi_offer();
  if (!h) return;
  const int t = h->t;
  ltrack *k = sl_at(t, h->s);
  const float r = h->bpm0 / h->fit;                  /* (the same moments, in units of the tempo there was) */
  M = 0; kp_letter = 0;                              /* (it is the only loop, and is measured as the first one again) */
  const int bars = kp_bars(kp_need((int32_t)((float)h->end * r), (int32_t)((float)h->last * r)));
  const int32_t L = bars * U_BAR;
  lp_notes_off(t, -1);
  for (int i = 0; i < k->nev; i++) {
    lev *e = lev_at(k, i);
    int32_t ph = (int32_t)((float)LEV_T(e) * r);
    e->w0 = (e->w0 & 0xFF000000u) | (uint32_t)(ph < L ? ph : L - 1);
  }
  k->bars = bars; M = h->m = LETTERS ? 1 : bars; Mx = 1;
  tempo_set(h->bpm0);
  h->bpm0 = h->bpm1 = 0.0f;
  LP_CHANGED();
  if (tp_run) clock_start();                         /* (from its top) */
  say(SAY_KEPT, t | h->s << 4 | bars << 8);
}
#ifdef AG_HUB
/* (AG_HUB, ADR-001) a written loop from a note list: one closed loop in slot s of track t, as one PE_STEP undo group.
   notes: on and len in units from the loop's top (len inside the loop), note 0..127, vel the 8-bit strike (0..255).
   1 written; 0 refused (SAY_SLOTS_FULL / SAY_FULL). Nothing of memory or history is touched before every note and the
   memory need are checked. */
static lev LWT[2 * GLOW_LOOP_MAX_NOTES];
static int lp_write_notes(int t, int s, int flags, int bars, const glow_note *notes, int n)
{
  if (t < 0 || t >= AG_TRACKS || s < 0 || s >= AGL_SLOTS || bars < 1 || n < 1 || n > GLOW_LOOP_MAX_NOTES) return 0;
  int okb = 0;
  for (int x = 1; x <= 8; x <<= 1) if (bars == M * x) okb = 1;
  if (LETTERS) okb = bars <= AGL_LETTER_BARS;
  int first = 0;                                              /* (the first loop: M is never more than AGL_MAX_BARS, a file with more is no song) */
  for (int x = 8; !M && x >= 1; x >>= 1) if (bars % x == 0 && bars / x <= AGL_MAX_BARS) first = bars / x;
  if (!okb && !first) return 0;
  const int32_t L = bars * U_BAR;
  if (rec_t == t || sl_bars(t, s) != 0) { say(SAY_SLOTS_FULL, t | s << 4); return 0; }
  int ne = 0;
  for (int i = 0; i < n; i++) {
    const glow_note *q = &notes[i];
    uint32_t on = q->on, len = q->len;
    if (q->note > 127 || q->vel == 0 || on >= (uint32_t)L) return 0;
    if (on > (uint32_t)L - 2u) on = (uint32_t)L - 2u;
    if (len == 0) len = 1;
    if (len > (uint32_t)L - 1u - on) len = (uint32_t)L - 1u - on;   /* (a note held past the loop's end ends on its last unit: at L it would never let go) */
    const uint32_t ser = (uint32_t)(i + 1);
    lev a, b;
    a.w0 = on | (uint32_t)LE_ON << 24;
    a.w1 = ser << 16 | ((uint32_t)q->note & 127u) | ((uint32_t)q->vel << 7);
    b.w0 = (on + len) | (uint32_t)LE_OFF << 24;
    b.w1 = ser << 16 | 32768u;
    LWT[ne++] = a; LWT[ne++] = b;
  }
  for (int i = 1; i < ne; i++) {                              /* in time order; at one time an OFF before an ON */
    lev v = LWT[i]; int j = i - 1;
    while (j >= 0 && (LEV_T(&LWT[j]) > LEV_T(&v) ||
                      (LEV_T(&LWT[j]) == LEV_T(&v) && LEV_K(&LWT[j]) == LE_ON && LEV_K(&v) == LE_OFF))) { LWT[j + 1] = LWT[j]; j--; }
    LWT[j + 1] = v;
  }
  const int need = (ne + LP_CH - 1) >> 6;
  if (need > LP_CHUNKS) { say(SAY_FULL, t); return 0; }
  if (nfree < 0) pool_init();
  if (nfree + hi_ch < need) { say(SAY_FULL, t); return 0; }   /* (no history consumed on a refusal) */
  while (nfree < need && hi_forget()) {}
  if (nfree < need) { say(SAY_FULL, t); return 0; }
  static ltrack nk; memset(&nk, 0, sizeof nk);
  for (int i = 0; i < need; i++) nk.ch[nk.nch++] = lfree[--nfree];
  lp_rekey();                                         /* (a key that came in this same block has not moved the loops yet) */
  if (!lp_any()) lp_home_here();
  nk.bars = bars; nk.nl = 1; nk.nlap = 1; nk.ly0[0] = 0; TR_SET(&nk, 0, lp_tr);   /* (as written, in the key there is now) */
  nk.lp[0].ev0 = 0; nk.lp[0].n = ne; nk.lp[0].cur = 0; nk.lp[0].layer = 0; nk.lp[0].open = 0;
  nk.st = AGL_PLAY; nk.nev = ne;
  for (int i = 0; i < ne; i++) *lev_at(&nk, i) = LWT[i];
  if (s == lk_slot[t]) {                                      /* the live slot (it is empty: checked above) */
    lp_notes_off(t, -1);
    if (LK[t].nev) { LK[t].nev = 0; trk_trim(&LK[t]); }
    LK[t] = nk;
    ltrack *k = &LK[t];
    if (tp_run && tp_cin <= 0) { k->ph = tp_pos % L; laps_seek(k, 0, k->ph); }
    else { k->ph = 0; laps_top(k); }
    if ((flags & 1) && gv_run && (agp_set.gv.track & 3) == t) gv_halt();                     /* GLOW_LOOP_HANDOVER: the groove gives this block to the loop */
  } else {
    LS[t][s] = nk;                                            /* a waiting slot */
  }
  if (kp_last[t] == s) kp_last[t] = -1;                       /* (no longer "Keep that"'s to take back) */
  if (!M) { M = LETTERS ? 1 : first; Mx = 1; }
  LP_CHANGED();
  hi_open();
  hi_came(t, s, 1, M);
  say(SAY_WRITTEN, t | s << 4 | bars << 8);
  return 1;
}
#endif
static int kp_undo(int t)                            /* UNDO after a keep: it goes, its touches can be kept again */
{
  int s = kp_last[t];
  if (s < 0 || rec_t == t) return 0;
  hist *h = hi_at ? &HI[ho[hi_at - 1]] : 0;
  if (h && h->keep && h->t == t && h->s == s) { hi_step(0); agp_st.say = SAY_UNDONE; agp_st.say_arg = t; return 1; }
  kp_last[t] = -1;
  if (!sl_at(t, s)->bars) return 0;
  LP_CHANGED();
  hi_open(); hi_went(t, s, 1);
  kr_from[t] = kp_prev[t];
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
#ifdef AG_LOOP_SLOTS
      lp_early = 1;
#endif
      if (r >= 0 && LK[r].st == AGL_ARMED) lay_begin(r);
#ifdef AG_LOOP_SLOTS
      lp_early = 0;
#endif
    }
    return;
  }
  if (!tp_run || du <= 0) return;
#ifdef AG_LOOP_SLOTS
  int bar_line = tp_beat * U_BEAT + beat_u + du >= U_BAR;   /* (the block before crossed a bar line of the clock) */
#endif
#ifdef AG_LOOP_SLOTS
  if (lt_over) { clock_stop(); return; }             /* (the arrangement came to its end) */
#endif
  beat_u += du;
#ifdef AG_LOOP_SLOTS
  while (beat_u >= U_BEAT) { beat_u -= U_BEAT; tp_beat = (tp_beat + 1) & 3; lt_beats++; }
  lt_c += du;
  if (lt_top) { lt_top = 0; tp_beat = 0; }
#else
  while (beat_u >= U_BEAT) { beat_u -= U_BEAT; tp_beat = (tp_beat + 1) & 3; }
#endif
  tp_pos += du;
#ifdef AG_LOOP_SLOTS
  if (LETTERS) {
    int32_t round = lt_len();
    if (!round) round = AGL_LETTER_BARS * U_BAR;     /* (silence: only so that it does not count for ever) */
    if (lt_tp >= 0) tp_pos = lt_tp;
    lt_tp = -1;
    while (tp_pos >= round) tp_pos -= round;
  } else
#endif
  if (M) while (tp_pos >= LP_ROUND) tp_pos -= LP_ROUND;
  for (int t = 0; t < AG_TRACKS; t++) {
    ltrack *k = &LK[t];
#ifdef AG_LOOP_SLOTS
    if (lk_in[t] >= 0) { k->ph = lk_in[t]; lk_in[t] = -1; continue; }   /* (a slot that came in: where it is now) */
#endif
    if (k->st == AGL_REC) {
      k->rel += du;
#ifdef AG_LOOP_SLOTS
      if (ld_n) lay_due(t, k->rel);
#endif
      int cap = M ? 8 * M : AGL_MAX_BARS;
#ifdef AG_LOOP_SLOTS
      if (LETTERS) cap = AGL_LETTER_BARS;
      if (k->target > cap) cap = k->target;          /* (asked for: longer than one left alone gets) */
#endif
#ifdef AG_LOOP_SLOTS
      if (k->full && k->asked) { k->full = 0; k->asked = 0; say(SAY_FULL, t); }   /* (it is as long as it was asked to be) */
#endif
      if (k->full && !k->target) { k->full = 0; k->target = take_bars(k); say(SAY_FULL, t); }
      if (k->target && k->rel >= k->target * U_BAR) take_finalize(t, k->target);
      else if (k->rel >= cap * U_BAR) take_finalize(t, cap);
      continue;
    }
    if (!k->bars) continue;
    int32_t L = L_of(k);
    k->ph += du;
#ifdef AG_LOOP_SLOTS
    if (lt_back[t] >= 0) { k->ph = L + lt_back[t]; lt_back[t] = -1; }   /* (the letter began again: the layer goes round here) */
    if (ld_n && k->st == AGL_DUB) lay_due(t, k->ph);
#endif
    if (k->ph < L) {
      if (k->st == AGL_DUB && k->full) { k->full = 0; dub_close(t, SAY_FULL); }
      continue;
    }
    while (k->ph >= L) k->ph -= L;
    if (k->st == AGL_DUB) {                          /* the layer being laid goes round: what it laid plays from now */
      llap *a = &k->lp[k->nlap - 1];
      if (k->full) { k->full = 0; dub_close(t, SAY_FULL); continue; }
      if (a->n) {
#ifdef AG_LOOP_SLOTS
        a->open = 0; a->cur = lap_find(k, a, k->ph);
        const uint8_t ly = a->layer;
        if (laps_full(k, k->ly0[ly])) { dub_close(t, SAY_FULL); continue; }
        llap *b = &k->lp[k->nlap++];
        b->ev0 = k->nev; b->n = 0; b->cur = 0; b->layer = ly; b->open = 1;
#else
        if (k->nlap >= LP_LAPS) { dub_close(t, SAY_FULL); continue; }
        a->open = 0; a->cur = lap_find(k, a, k->ph);
        llap *b = &k->lp[k->nlap++];
        b->ev0 = k->nev; b->n = 0; b->cur = 0; b->layer = a->layer; b->open = 1;
#endif
      }
    }
  }
#ifdef AG_LOOP_SLOTS
  if (bar_line && rec_nx >= 0 && rec_t >= 0 && LK[rec_t].st == AGL_DUB) {   /* a layer handed over closes on the bar
                                                        line, and the other track's take begins there */
    int n = rec_nx;
    rec_nx = -1; dub_close(rec_t, SAY_LAYER_DONE); lp_early = 1; lp_rec(n); lp_early = 0;
  }
#endif
}

#ifdef AG_LOOP_SLOTS
static void lp_moved(int by)                         /* every loop is played so many semitones further away; what sounds is not touched */
{
  lp_tr += by;
  for (int t = 0; t < AG_TRACKS; t++) {
    const int kit = is_kit(t), kit2 = tw_kit(t, 1);
    for (int s = 0; s < AGL_SLOTS; s++) {
      ltrack *k = sl_at(t, s);
      const int own = s != lk_slot[t] && LETTERS && agp_part_kit ? agp_part_kit(t, s) : -1;   /* (each letter has sounds of its own) */
      if (own < 0 ? kit : own) for (int i = 0; i < k->nl; i++) k->tr0[i] = (int16_t)(k->tr0[i] + by);   /* (drums stay as they are) */
#ifdef AG_TWO
      const int own2 = s != lk_slot[t] && LETTERS && agp_part_kit ? agp_part_kit(t | 4, s) : -1;
      if (own2 < 0 ? kit2 : own2) for (int i = 0; i < k->nl; i++) k->tr2[i] = (int16_t)(k->tr2[i] + by);
#endif
    }
    if (kit) for (int i = 0; i < hi_n; i++) if (HI[ho[i]].t == t) for (int l = 0; l < AGL_LAYERS; l++) HI[ho[i]].k.tr0[l] = (int16_t)(HI[ho[i]].k.tr0[l] + by);
#ifdef AG_TWO
    if (kit2) for (int i = 0; i < hi_n; i++) if (HI[ho[i]].t == t) for (int l = 0; l < AGL_LAYERS; l++) HI[ho[i]].k.tr2[l] = (int16_t)(HI[ho[i]].k.tr2[l] + by);
#endif
  }
}
static void lp_rekey(void)                           /* the key moved: the loops with it, at once */
{
  if (!agp_set.lp_full) { lp_home_here(); return; }
  if (agp_set.lp_full == 2) return;                  /* (a song is being opened: the key that comes is its own) */
  if (lp_home < 0) lp_home_here();
  const int to = lp_off + tr_near(agp_set.key - lp_home), by = to - lp_tr;
  if (!by) return;
  lp_moved(by);
  for (int t = 0; t < AG_TRACKS; t++) {
    const int kit = is_kit(t), kit2 = tw_kit(t, 1);
    for (int j = 0; j < LP_POLY; j++) {              /* (what sounds in them goes on in the new key; what is nearly over ends) */
      if (LN[t][j].on != 1 || (LE_IN_TWO(LN[t][j].k) ? kit2 : kit) || ln_left(t, &LN[t][j]) < U_BEAT / 2) continue;
      const int s = ct_find(SRC_LOOP, t, j);
      if (s < 0) continue;
      ct_off(s, 0.5f); LN[t][j].on = 2; lp_recut[t] = 1;
    }
  }
  if (lp_any()) LP_CHANGED();                        /* (drums alone too: the key they are kept in is another) */
  else if (rec_t < 0) lp_home_here();
}
#endif
#ifdef AG_LOOP_SLOTS
/* ================================================================ the letters (ag_letters.h) ======================= */
void (*agp_part_in)(int track, int letter);          /* (the host's: a track is at another letter now, before anything of it is heard) */
int (*agp_part_kit)(int track, int letter);          /* its sound there is a kit (| 4: its second); -1: it has none of its own there */
#define LT_MOD(a, L) (((a) % (L) + (L)) % (L))
static int32_t lt_len(void)                          /* how long what goes round is, in units: the block, or the letter's longest loop; 0: nothing does */
{
  int b = 0;
  if (lt_song) return lt_b.beats * U_BEAT;
  for (int t = 0; t < AG_TRACKS; t++) if (!lt_quiet[t] && LK[t].bars > b) b = LK[t].bars;
  return b * U_BAR;
}
static int lt_has(int s) { for (int t = 0; t < AG_TRACKS; t++) if (sl_bars(t, s)) return 1; return 0; }
static void lt_agree(void) { for (int t = 1; t < AG_TRACKS; t++) if (lk_slot[t] != lk_slot[0]) return; lt_now = lk_slot[0]; }   /* (all at one letter: that is the one) */
static int lt_mixed(void) { for (int t = 0; t < AG_TRACKS; t++) if (lt_quiet[t] || lk_slot[t] != lt_now) return 1; return 0; }
static void lt_loud(void) { for (int t = 0; t < AG_TRACKS; t++) ag_prm.ride.part[t] = 1.0f; }
/* ---- what the arrangement holds down: a block's effect, its blend, and the moves that were kept with it ---- */
#ifndef AG_PUNCH                                      /* (a build without the punch-ins: their moves do nothing) */
#define AG_PUNCHES 16
#define ag_punch_as(who, pad, on, lean) ((void)(lean))
#endif
static int8_t lt_down[AG_PUNCHES];                   /* the punch-ins it holds */
static float lt_moved[AG_PUNCHES + 2];               /* the kept moves: how far each pad is leaned into (below 0: it is up), and the bend's two */
static int lt_mi;                                    /* the next of them */
static void lt_still_moves(void) { lt_mi = 0; for (int i = 0; i < AG_PUNCHES; i++) lt_moved[i] = -1.0f; lt_moved[AG_PUNCHES] = lt_moved[AG_PUNCHES + 1] = 0.0f; }
static void lt_ride(void)
{
  float w[AG_PUNCHES], sweep = 0, echo = 0, crush = 0, rise = 0;
  int cut = 0;
  for (int i = 0; i < AG_PUNCHES; i++) w[i] = -1.0f;
  if (lt_song) {
    const int32_t R = lt_len();
    int32_t n = lt_b.blen * U_BEAT;
    const float x = (float)tp_pos / (float)R;
    while (lt_mi < lt_b.mvn && (int32_t)(lt_bm[lt_mi] & 0x1FFFu) * (U_BEAT / 64) <= tp_pos) {
      const uint32_t m = lt_bm[lt_mi++]; const int p = (int)(m >> 13 & 31u), v = (int)(m >> 18);
      if (p < AG_PUNCHES) lt_moved[p] = v ? (float)(v - 1) * (1.0f / 62.0f) : -1.0f;
      else if (p < AG_PUNCHES + 2) lt_moved[p] = !v ? 0.0f : p == AG_PUNCHES ? (float)(v - 32) * (1.0f / 31.0f) : (float)v * (1.0f / 63.0f);
    }
    for (int i = 0; i < AG_PUNCHES; i++) w[i] = lt_moved[i];
    const float a = (float)lt_b.amt * 0.01f * (lt_b.how == AGL_RISES ? x : lt_b.how == AGL_FALLS ? 1.0f - x : 1.0f);
    if (lt_b.fx == AGL_FX_DARK) sweep = -a; else if (lt_b.fx == AGL_FX_THIN) sweep = a;
    else if (lt_b.fx == AGL_FX_ECHO) echo = a; else if (lt_b.fx == AGL_FX_CRUSH) crush = a;
    else if (lt_b.fx && lt_b.fx <= AG_PUNCHES && a > w[lt_b.fx - 1]) w[lt_b.fx - 1] = a;
    if (n > R) n = R;
    if (lt_b.blend > AGL_BLEND_HAND && tp_pos >= R - n) {   /* the block's last beats, on the way into the next */
      const float y = (float)(tp_pos - (R - n)) / (float)n;
      switch (lt_b.blend) {
      case AGL_BLEND_SWEEP: sweep = y * 0.86f; break;
      case AGL_BLEND_SINK: sweep = -y * 0.82f; break;
      case AGL_BLEND_ECHO: echo = 1.0f; break;
      case AGL_BLEND_RISER: rise = y; sweep = y * 0.45f; break;
      case AGL_BLEND_ROLL: w[3] = 0.15f + 0.8f * y; break;
      case AGL_BLEND_STOP: w[4] = lt_b.blen >= 2 ? 0.0f : 0.35f; break;
      case AGL_BLEND_BREATH: cut = 1; break;
      default: break;
      }
    }
    ag_prm.ride.bend = lt_moved[AG_PUNCHES]; ag_prm.ride.throw_ = lt_moved[AG_PUNCHES + 1];
  } else ag_prm.ride.bend = ag_prm.ride.throw_ = 0.0f;
  ag_prm.ride.sweep = sweep; ag_prm.ride.echo = echo; ag_prm.ride.crush = crush; ag_prm.ride.rise = rise; ag_prm.ride.cut = cut;
  for (int i = 0; i < AG_PUNCHES; i++) {
    if (w[i] >= 0) { lt_down[i] = 1; ag_punch_as(1, i, 1, w[i]); }
    else if (lt_down[i]) { lt_down[i] = 0; ag_punch_as(1, i, 0, 0); }
  }
}
static void lt_hands(void)                           /* from the arrangement to the hands, and nothing jumps */
{
  if (!lt_song) return;
  lt_song = 0; lt_jump = -1;
  const int32_t R = lt_len(), was = tp_pos;
  if (R) while (tp_pos >= R) tp_pos -= R;
  for (int t = 0; t < AG_TRACKS; t++) if (LK[t].bars) lt_off[t] = LT_MOD(was + lt_off[t] - tp_pos, L_of(&LK[t]));
  lt_still_moves(); lt_ride();
}
static void lt_rest(void)                            /* the clock stopped: everybody is back, at the letters they were at */
{
  lt_agree(); lt_song = 0; lt_over = lt_top = lt_fresh = 0; lt_tp = lt_jump = lt_home_to = lt_q = -1;
  for (int t = 0; t < AG_TRACKS; t++) { lt_quiet[t] = lt_hush[t] = 0; lt_off[t] = 0; lt_back[t] = -1; }
  lt_loud(); lt_still_moves(); lt_ride();
}
static void lt_init(void)
{
  lt_now = lt_n = lt_late = lt_still = 0; lt_q = lt_i = -1; lt_round = 1; lt_unit = 4; lt_c = 0; lt_beats = 0;
  memset(&lt_b, 0, sizeof lt_b); lt_b.beats = 4;
  lt_rest();
}
/* ---- a track goes to letter s, at a place in its loop (out: it goes round there unheard) ---- */
static void lt_put(int t, int s, int out, int32_t at)
{
  if (s != lk_slot[t]) sl_swap(t, s); else lp_notes_off(t, -1);
  lk_q[t] = -1; lt_hush[t] = 0; lt_quiet[t] = (uint8_t)out;
  ltrack *k = &LK[t];
  if (!k->bars) return;
  k->ph = LT_MOD(at, L_of(k)); laps_top(k);
  if (k->ph && !out) lp_chase(t, U_BEAT / 2);
}
static void lp_go(int t, int32_t a, int32_t n, int32_t off, float fpu)   /* track t's loop for n units from phase a on */
{
  ltrack *k = &LK[t];
  if (!k->bars || lt_quiet[t] || k->st == AGL_REC) return;
  const int32_t L = L_of(k);
  if (a + n < L) { lp_range(t, a, a + n, off, fpu); return; }
  lp_range(t, a, L, off, fpu); laps_top(k); lp_range(t, 0, a + n - L, off + L - a, fpu);
}
/* the same inside this block of sound, on the line that falls in it: what it had goes on up to there. One that is there already,
   at that very place, plays on as if nothing had been asked. */
static void lt_track(int t, int s, int out, int32_t at, int32_t line, int32_t du, float fpu)
{
  ltrack *k = &LK[t];
  if (s == lk_slot[t] && out == lt_quiet[t] && (!k->bars || LT_MOD(at - k->ph - line, L_of(k)) == 0)) {
    lk_q[t] = -1; lt_hush[t] = 0;
    lp_go(t, k->ph, du, 0, fpu);
    return;
  }
  lp_go(t, k->ph, line, 0, fpu);
  lt_put(t, s, out, at);
  k = &LK[t];
  if (!k->bars) return;
  lp_go(t, k->ph, du - line, line, fpu);
  lk_in[t] = (k->ph + du - line) % L_of(k);
}
/* every track to letter s, at its top, with the clock stopped */
static void lt_change(int s, int by_hand)
{
  lt_q = -1; lt_still = !by_hand; lt_now = s; lt_c = 0;
  for (int t = 0; t < AG_TRACKS; t++) { lt_off[t] = 0; lt_put(t, s, 0, 0); }
  lt_still = 0; lt_loud();
}
/* ---- the arrangement ---- */
static int lt_src(const lblock *b, int t) { return b->src[t] >= 0 && b->src[t] < AGL_SLOTS ? b->src[t] : lk_slot[t]; }
static void lt_wear(int i)                           /* the block at i is the one that plays */
{
  lt_i = i; lt_b = LB[i];
  for (int j = 0; j < lt_b.mvn; j++) lt_bm[j] = lt_mv[lt_b.mv + j];
  lt_still_moves();
  for (int t = 0; t < AG_TRACKS; t++) { lt_off[t] = lt_b.off[t] * U_BEAT; ag_prm.ride.part[t] = (float)lt_b.lvl[t] * 0.01f; }
}
static void lt_enter(int i, int32_t line, int32_t du, float fpu)   /* it comes in on the line */
{
  lt_wear(i); lt_still = 1;
  for (int t = 0; t < AG_TRACKS; t++) lt_track(t, lt_src(&lt_b, t), lt_b.src[t] < 0, lt_off[t], line, du, fpu);
  lt_still = 0;
  lt_tp = du - line; lt_c = -line; lt_top = 1;
}
static void lt_begin(int i, int32_t at)              /* the clock starts with it, at a place in it */
{
  if (rec_t >= 0 || i < 0 || i >= lt_n) return;
  lt_rest(); clock_start();
  lt_song = 1; lt_wear(i);
  const int32_t R = lt_len();
  if (at < 0 || at >= R) at = 0;
  lt_still = 1;
  for (int t = 0; t < AG_TRACKS; t++) lt_put(t, lt_src(&lt_b, t), lt_b.src[t] < 0, at + lt_off[t]);
  lt_still = 0;
  tp_pos = at; lt_c = at; at %= U_BAR; tp_beat = (int)(at / U_BEAT); beat_u = at % U_BEAT;
  say(SAY_PLAY, 0);
}
static int lt_after(void) { return lt_jump >= 0 && lt_jump < lt_n ? lt_jump : lt_i + 1 < lt_n ? lt_i + 1 : lt_round && lt_n ? 0 : -1; }
static uint32_t lt_word(int i) { return (uint32_t)lt_w[i]; }
int agp_jam_word(int i, int32_t v) { if (i < 0 || i >= AGL_WORDS) return 0; lt_w[i] = v & 0xFFFFFF; return 1; }
int agp_jam_take(int n)                              /* the arrangement as it was just written: n blocks */
{
  int ok = n >= 0 && n <= AGL_BLOCKS;
  static lblock X[AGL_BLOCKS];
  for (int i = 0; i < n && ok; i++) {
    lblock *b = &X[i]; const int w = i * AGL_BLOCK_WORDS;
    b->id = (int32_t)lt_word(w);
    b->beats = (int32_t)(lt_word(w + 1) >> 16);
    for (int t = 0; t < AG_TRACKS; t++) {
      const int s = (int)(lt_word(w + 1) >> (4 * t) & 15u);
      b->src[t] = (int8_t)(s < AGL_SLOTS ? s : -1);
      b->off[t] = (uint8_t)(lt_word(w + 2 + t / 2) >> (8 * (t & 1)) & 255u);
      b->lvl[t] = (uint8_t)(lt_word(w + 4 + t / 2) >> (8 * (t & 1)) & 255u);
    }
    b->fx = (uint8_t)(lt_word(w + 6) & 31u); b->how = (uint8_t)(lt_word(w + 6) >> 5 & 3u); b->aim = (uint8_t)(lt_word(w + 6) >> 7 & 7u); b->amt = (uint8_t)(lt_word(w + 6) >> 10 & 127u);
    b->blend = (uint8_t)(lt_word(w + 7) & 15u); b->blen = (uint8_t)(lt_word(w + 7) >> 4 & 31u);
    b->mv = (int32_t)(lt_word(w + 8) & 2047u); b->mvn = (int32_t)(lt_word(w + 8) >> 11);
    ok = b->id > 0 && b->beats >= 1 && b->beats <= AGL_BLOCK_BEATS && b->fx < AGL_FX_N && (b->fx <= 12 || b->fx >= AGL_FX_DARK) && b->amt <= 100 && b->blend < AGL_BLENDS && (b->blen >= 1 || !b->blend) && b->mv + b->mvn <= AGL_MOVES;
    for (int t = 0; t < AG_TRACKS; t++) if (b->lvl[t] > 130) ok = 0;
  }
  if (!ok) return 0;
  for (int i = 0; i < n; i++) LB[i] = X[i];
  for (int i = 0; i < AGL_MOVES; i++) lt_mv[i] = lt_word(AGL_BLOCKS * AGL_BLOCK_WORDS + i);
  const int jump = lt_jump >= 0 ? lt_jump : -1;
  lt_n = n;
  if (jump >= n) lt_jump = -1;
  if (!lt_song) return 1;
  int i = 0;
  while (i < n && LB[i].id != lt_b.id) i++;
  if (i == n) { lt_i = (lt_i < n ? lt_i : n) - 1; return 1; }   /* (it was taken out: it plays to its end, and on from there) */
  /* the one that plays was changed: heard at once */
  const lblock was = lt_b;
  const int32_t R = LB[i].beats * U_BEAT;
  const int mi = lt_mi;
  float mv[AG_PUNCHES + 2];
  for (int j = 0; j < AG_PUNCHES + 2; j++) mv[j] = lt_moved[j];
  lt_wear(i);
  if (lt_b.mvn == was.mvn) { lt_mi = mi; for (int j = 0; j < AG_PUNCHES + 2; j++) lt_moved[j] = mv[j]; }
  if (tp_pos >= R) { const int32_t in = tp_pos % U_BAR; tp_pos = R >= U_BAR ? R - U_BAR + in : in % R; }   /* (shorter now: it is in its last bar) */
  lt_still = 1;
  for (int t = 0; t < AG_TRACKS; t++) if (lt_b.src[t] != was.src[t] || lt_b.off[t] != was.off[t]) lt_put(t, lt_src(&lt_b, t), lt_b.src[t] < 0, tp_pos + lt_off[t]);
  lt_still = 0;
  return 1;
}
/* ---- in the block of sound ---- */
/* Before anything of it is played: the place fits the length, and every loop is where it should be. Both are so already unless
   something changed since the one before: a loop came or went, or a take made the letter longer. */
static void lt_settle(void)
{
  if (M > 1) M = 1;
  const int32_t R = lt_len();
  if (!R) return;
  while (tp_pos >= R) tp_pos -= R;
  for (int t = 0; t < AG_TRACKS; t++) {
    ltrack *k = &LK[t];
    if (!k->bars) continue;
    const int32_t to = (tp_pos + lt_off[t]) % L_of(k), was = k->ph;
    if (was == to) continue;
    k->ph = to;
    if (k->st == AGL_DUB && k->ph < was) {           /* (a layer's lap is in the order of time: a new one begins) */
      llap *a = &k->lp[k->nlap - 1];
      if (a->n) {
        const uint8_t ly = a->layer;
        a->open = 0;
        if (laps_full(k, k->ly0[ly])) { dub_close(t, SAY_FULL); continue; }
        llap *b = &k->lp[k->nlap++];
        b->ev0 = k->nev; b->n = 0; b->cur = 0; b->layer = ly; b->open = 1;
      }
    }
    if (!lt_quiet[t]) lp_chase(t, U_BEAT / 2);
  }
}
static int32_t lt_line(int32_t *late)                /* the units to the line that what was asked for by hand waits for; late: it is
                                                        that much past one, too little to wait for the next */
{
  const int32_t u = lt_unit * U_BEAT, bu = tp_beat * U_BEAT + beat_u;
  *late = 0;
  if (!u) return 0;
  const int32_t p = lt_unit <= 4 ? bu % u : LT_MOD(lt_c, u);
  if (!p) return 0;
  if (lt_fresh && p <= U_BEAT / 4) { *late = p; return 0; }
  return u - p;
}
static void lt_song_block(int32_t du, float fpu)
{
  const int32_t R = lt_len(), end = R - tp_pos;
  const int nx = lt_after();
  if (end <= du) {
    if (nx >= 0) { lt_jump = -1; lt_enter(nx, end, du, fpu); return; }
    for (int t = 0; t < AG_TRACKS; t++) { lp_go(t, LK[t].ph, end, 0, fpu); lp_notes_off(t, -1); }
    lt_over = 1;
    return;
  }
  for (int t = 0; t < AG_TRACKS; t++) {
    if (lt_b.blend == AGL_BLEND_HAND && nx >= 0) {   /* they change over one after another, the last player first */
      const int32_t n = lt_b.blen * U_BEAT < R ? lt_b.blen * U_BEAT : R, line = R - n + (AG_TRACKS - 1 - t) * (n / AG_TRACKS) - tp_pos;
      if (line >= 0 && line < du) {
        const lblock *b = &LB[nx];
        const int32_t off = b->off[t] * U_BEAT - (R - tp_pos - line);
        lt_still = 1; lt_track(t, lt_src(b, t), b->src[t] < 0, off, line, du, fpu); lt_still = 0;
        lt_off[t] = LK[t].bars ? LT_MOD(off - tp_pos - line, L_of(&LK[t])) : 0;
        ag_prm.ride.part[t] = (float)b->lvl[t] * 0.01f;
        continue;
      }
    }
    lp_go(t, LK[t].ph, du, 0, fpu);
  }
}
static void lt_block(int32_t du, float fpu)
{
  lt_agree(); lt_settle(); lt_ride();
  if (lt_song) { lt_song_block(du, fpu); return; }
  const int32_t R = lt_len(), bu = tp_beat * U_BEAT + beat_u, bar = bu ? U_BAR - bu : 0, end = R ? R - tp_pos : bar;
  int32_t late, line = lt_line(&late);
  lt_fresh = 0;
  if (lt_home_to >= 0 && rec_t < 0 && bar <= du) {   /* back to the song */
    const int i = lt_home_to < lt_n ? lt_home_to : 0;
    lt_home_to = -1;
    if (lt_n) { lt_song = 1; lt_q = -1; lt_enter(i, bar, du, fpu); return; }
  }
  if (lt_q >= 0 && rec_t < 0) {                      /* a letter (while a take or a layer is laid it waits) */
    if (lt_late) { line = end; late = 0; }
    if (line <= du) {
      const int s = lt_q;
      lt_q = -1; lt_now = s; lt_loud();
      for (int t = 0; t < AG_TRACKS; t++) { lt_off[t] = 0; lt_track(t, s, 0, late, line, du, fpu); }
      lt_tp = late + du - line; lt_c = late - line;
      return;
    }
  }
  int alone = 1;                                     /* nobody else is heard: then what comes begins at its top */
  for (int t = 0; t < AG_TRACKS; t++) if (LK[t].bars && !lt_quiet[t] && !(lk_q[t] >= 0 || lt_hush[t])) alone = 0;
  for (int t = 0; t < AG_TRACKS; t++) {
    ltrack *k = &LK[t];
    if ((lk_q[t] >= 0 || lt_hush[t]) && rec_t != t && line <= du) {   /* one player to another letter, in step with the others; or out */
      const int s = lk_q[t] >= 0 ? lk_q[t] : lk_slot[t], out = lt_hush[t];
      int32_t off = lt_off[t];
      if (!out) {
        off = 0; ag_prm.ride.part[t] = 1.0f;
        for (int u = AG_TRACKS - 1; u >= 0; u--) if (u != t && LK[u].bars && !lt_quiet[u]) off = lt_off[u];
        if (alone) off = late - line - tp_pos;
      }
      lt_track(t, s, out, tp_pos + line + off, line, du, fpu);
      lt_off[t] = LK[t].bars ? LT_MOD(off, L_of(&LK[t])) : 0;
      continue;
    }
    if (!k->bars || k->st == AGL_REC) continue;
    const int32_t L = L_of(k);
    if (R && end <= du && R % L) {                   /* the letter begins again in the middle of this loop */
      lp_go(t, k->ph, end, 0, fpu);
      lp_notes_off(t, -1); laps_top(k);
      if (k->st == AGL_DUB) { lp_go(t, 0, du - end, end, fpu); lt_back[t] = du - end; continue; }
      if (lt_off[t] % L) { k->ph = lt_off[t] % L; if (!lt_quiet[t]) lp_chase(t, U_BEAT / 2); }
      lp_go(t, lt_off[t] % L, du - end, end, fpu);
      lk_in[t] = (lt_off[t] + du - end) % L;
      continue;
    }
    lp_go(t, k->ph, du, 0, fpu);
  }
}
static ltrack *lt_closed(int t, int *nl, int *nlap, int *nev)   /* what track t plays now, without a layer being laid; 0: nothing */
{
  ltrack *k = &LK[t];
  if (!k->bars || !k->nl || lt_quiet[t]) return 0;
  *nl = k->nl; *nlap = k->nlap; *nev = k->nev;
  if (k->st == AGL_DUB) { --*nl; *nlap = k->ly0[*nl]; *nev = k->lp[*nlap].ev0; }
  return k;
}
static void lt_new(int s, int empty)                 /* AGLT_NEW */
{
  int nl, nlap, nev, want = 0, group = 0;
  if (s < 0 || s >= AGL_SLOTS) { s = -1; for (int d = 1; d < AGL_SLOTS && s < 0; d++) if (!lt_has((lt_now + d) % AGL_SLOTS)) s = (lt_now + d) % AGL_SLOTS; }
  if (s < 0 || lt_has(s) || s == lt_now) { say(SAY_SLOTS_FULL, 0); return; }
  if (!empty) {
    for (int t = 0; t < AG_TRACKS; t++) if (lt_closed(t, &nl, &nlap, &nev)) want += (nev + LP_CH - 1) >> 6;
    if (nfree < 0) pool_init();
    if (want > pieces() - 8) { say(SAY_FULL, 0); return; }   /* (and REC can still begin) */
    for (int t = 0; t < AG_TRACKS; t++) {
      const ltrack *k = lt_closed(t, &nl, &nlap, &nev);
      ltrack *x = &LS[t][s];
      if (!k || s == lk_slot[t]) continue;
      *x = *k; x->nch = 0; x->nl = nl; x->nlap = nlap; x->nev = nev; x->st = AGL_PLAY; x->ph = x->rel = 0; x->target = 0; x->full = 0;
      for (int i = 0; i < nev; i += LP_CH) {
        const lpiece q = piece();
        for (int j = 0; j < LP_CH; j++) LEV[q][j] = LEV[k->ch[i >> 6]][j];
        x->ch[x->nch++] = q;
      }
      if (!group) { hi_open(); group = 1; }
      hi_came(t, s, 1, M);
      if (kp_last[t] == s) kp_last[t] = -1;
    }
    if (!group) { say(SAY_EMPTY, 0); return; }
    LP_CHANGED();
  }
  lt_ask(AGLT_LETTER, s);
}
static void lt_ask(int what, int b)
{
  const int i = b & 255, x = b >> 8 & 255;
  if (what == AGLT_LETTER) {
    if (i >= AGL_SLOTS) return;
    if (lt_q == i && lt_late == (x & 1)) { lt_q = -1; return; }
    if (tp_run && tp_cin <= 0 && !lt_song && i == lt_now && !lt_mixed()) { lt_q = -1; return; }   /* (it plays: it stays) */
    if (!tp_run || tp_cin > 0) { if (rec_t < 0) { lt_rest(); lt_change(i, 1); } return; }
    lt_hands(); lt_home_to = -1;
    lt_q = i; lt_late = x & 1; lt_fresh = 1;
    for (int t = 0; t < AG_TRACKS; t++) if (t != rec_t) { lk_q[t] = -1; lt_hush[t] = 0; }
  } else if (what == AGLT_PART) {
    const int t = b & 3, s = b >> 4 & 15;
    lt_hands(); lt_home_to = lt_q = -1;
    if (s < AGL_SLOTS) {
      if (tp_run && s == lk_slot[t] && !lt_quiet[t]) { lk_q[t] = -1; lt_hush[t] = 0; return; }   /* (it plays that: it stays) */
      lt_hush[t] = 0; lk_q[t] = (int8_t)s;
      if (b & 256) for (int u = 0; u < AG_TRACKS; u++) if (u != t && !tp_run) lt_quiet[u] = 1;
    } else { lk_q[t] = -1; lt_hush[t] = !lt_quiet[t]; }
    lt_fresh = 1;
    if (!tp_run && rec_t != t) { const int out = lt_hush[t]; lt_put(t, out ? lk_slot[t] : lk_q[t] >= 0 ? lk_q[t] : lk_slot[t], out, 0); ag_prm.ride.part[t] = 1.0f; }
  } else if (what == AGLT_UNIT) lt_unit = b == 0 || b == 1 || b == 16 ? b : 4;
  else if (what == AGLT_LEVEL) { lt_hands(); ag_prm.ride.part[b & 3] = (float)(b >> 2 > 130 ? 130 : b >> 2) * 0.01f; }
  else if (what == AGLT_HANDS) lt_hands();
  else if (what == AGLT_ROUND) lt_round = b != 0;
  else if (what == AGLT_PLAY) { const int j = b & 63; if (j < lt_n) lt_begin(j, b >> 6 ? LB[j].beats * U_BEAT - (b >> 6) * U_BEAT : 0); }
  else if (what == AGLT_JUMP) { if (i >= lt_n) return; if (lt_song) lt_jump = lt_jump == i ? -1 : i; else lt_begin(i, 0); }
  else if (what == AGLT_BACK) { if (!lt_song && tp_run && lt_n && rec_t < 0) lt_home_to = lt_home_to >= 0 ? -1 : i < lt_n ? i : 0; }
  else if (what == AGLT_NEW) lt_new(i, x & 1);
  else if (what == AGLT_CLEAR) {
    if (i >= AGL_SLOTS || !lt_has(i)) return;
    if (rec_t >= 0 && lk_slot[rec_t] == i) lay_cancel(rec_t);
    if (lt_q == i) lt_q = -1;
    hi_open();
    for (int t = 0; t < AG_TRACKS; t++) if (sl_bars(t, i)) { hi_went(t, i, 1); if (kp_last[t] == i) kp_last[t] = -1; }
    LP_CHANGED(); lp_none_left();
  }
}
#define lp_ask lt_ask                                /* PE_LOOPS */
static void lt_tell(void)
{
  const float inv = 1.0f / (float)U_BEAT;
  const int32_t R = lt_len(), bu = tp_beat * U_BEAT + beat_u, end = R ? R - tp_pos : U_BAR - bu;
  const int on = tp_run && tp_cin <= 0;
  int quiet = 0, hush = 0, any = 0, nx = -1;
  for (int t = 0; t < AG_TRACKS; t++) { quiet |= lt_quiet[t] << t; hush |= lt_hush[t] << t; any |= lk_q[t] >= 0 || lt_hush[t]; }
  int32_t late, line = lt_line(&late);
  if (!line && lt_unit) line = lt_unit * U_BEAT;
  agp_lt.now = lt_song || lt_mixed() ? -1 : lt_now; agp_lt.next = lt_q; agp_lt.asked = lt_q < 0 ? 0 : 1 + lt_late;
  agp_lt.len = (float)R * inv; agp_lt.at = R && on ? (float)tp_pos * inv : 0.0f;
  if (lt_song) nx = lt_after();
  agp_lt.go = !on || rec_t >= 0 ? -1.0f : lt_song ? (float)end * inv : lt_home_to >= 0 ? (float)(U_BAR - bu) * inv : lt_q >= 0 ? (float)(lt_late ? end : line) * inv : any ? (float)line * inv : -1.0f;
  agp_lt.quiet = quiet; agp_lt.hush = hush; agp_lt.song = lt_song; agp_lt.id = lt_song ? lt_b.id : 0; agp_lt.next_id = nx >= 0 ? LB[nx].id : 0;
  agp_lt.jump = lt_jump >= 0 && lt_jump < lt_n ? LB[lt_jump].id : 0; agp_lt.back = lt_home_to >= 0; agp_lt.unit = lt_unit;
  agp_lt.clock = on ? (float)(lt_beats & 0xFFFFFu) + (float)beat_u * inv : 0.0f;
  for (int t = 0; t < AG_TRACKS; t++) { agp_lt.level[t] = ag_prm.ride.part[t]; agp_lt.off[t] = LK[t].bars ? (float)LT_MOD(lt_off[t], L_of(&LK[t])) * inv : 0.0f; }
}
float *agp_letters_snap(float *p)
{
  *p++ = (float)agp_lt.now; *p++ = (float)agp_lt.next; *p++ = (float)agp_lt.asked; *p++ = agp_lt.len;
  *p++ = agp_lt.at; *p++ = agp_lt.go; *p++ = (float)agp_lt.quiet; *p++ = (float)agp_lt.hush;
  *p++ = (float)agp_lt.song; *p++ = (float)agp_lt.id; *p++ = (float)agp_lt.next_id; *p++ = (float)agp_lt.jump;
  *p++ = (float)agp_lt.back; *p++ = (float)agp_lt.unit; *p++ = agp_lt.clock; *p++ = 0;
  for (int t = 0; t < AG_TRACKS; t++) *p++ = agp_lt.level[t];
  for (int t = 0; t < AG_TRACKS; t++) *p++ = agp_lt.off[t];
  return p;
}
#endif
/* the clicks and the loops' events that fall in this block; the arps' ticks when the clock leads them */
static void lp_block(int frames)
{
#ifdef AG_LOOP_SLOTS
  lp_rekey();
#endif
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
        if (lp_muted[t] && !ag_prm.tr[t].mute) ln_wake(t, U_BEAT / 2);   /* (let back in: what is down in its loop is heard now) */
        if (lp_recut[t]) { lp_recut[t] = 0; if (!ag_prm.tr[t].mute) ln_wake(t, U_BEAT / 2); }
        lp_muted[t] = ag_prm.tr[t].mute != 0;
        if (LETTERS) continue;                       /* (lt_block has them) */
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
#ifdef AG_LOOP_SLOTS
      if (LETTERS) lt_block(du, fpu);
#endif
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
  agp_st.lp_mem = nfree < 0 ? 0 : (int32_t)((float)(LP_CHUNKS - pieces()) * (100.0f / (float)LP_CHUNKS) + 0.5f);
  agp_st.lp_any = lp_any(); agp_st.lp_notes = lp_nn;
#ifdef AG_LOOP_SLOTS
  int qd = 0;
  for (int t = 0; t < AG_TRACKS; t++) {
    agp_st.lp_slot[t] = lk_slot[t]; agp_st.lp_queued[t] = lk_q[t];
    if (lk_q[t] >= 0 && rec_t != t) qd = 1;          /* (a track being laid keeps its slot: no switch on that line) */
    for (int s = 0; s < AGL_SLOTS; s++) agp_st.lp_sbars[t][s] = sl_bars(t, s);
  }
  if (LETTERS && lt_q >= 0) for (int t = 0; t < AG_TRACKS; t++) if (lk_slot[t] != lt_q && sl_bars(t, lt_q)) agp_st.lp_queued[t] = lt_q;
  lt_tell();
  int32_t bu = tp_beat * U_BEAT + beat_u;
  agp_st.lp_switch = qd && tp_run && tp_cin <= 0 ? (float)(U_BAR - bu) * (1.0f / (float)U_BEAT) : -1.0f;
  if (LETTERS && lt_q >= 0) agp_st.lp_switch = agp_lt.go;
  agp_st.lp_m = M; agp_st.lp_next = rec_nx;
  agp_st.lp_undo = rec_t >= 0 || hi_at > 0; agp_st.lp_redo = rec_t < 0 && hi_at < hi_n;
  const hist *offer = hi_offer();
  agp_st.lp_was = offer ? offer->bpm0 : 0.0f;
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
  hi_none();
  sl_clear_all(0);                                   /* (an image has the loops that play: the other slots go) */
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
  if (m && bars >= 1 && lp_wide(m, bars)) ok = 1;   /* (or as it was asked to be: lp_fits) */
  if (!m && bars >= 1 && bars <= 8 * AGL_MAX_BARS) ok = 1;
#endif
  if (!ok || w[0] >> 24 || w[1] > (uint32_t)(LP_PIECES * LP_CH) || w[2] != place || w[3] || nl < 1 || nl > AGL_LAYERS ||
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
      if (LEV_T(e) >= L || LEV_T(e) < last || LE_ODD(kd)) return 0;
      last = LEV_T(e);
    }
  }
  for (int i = 0; i < AGL_LAYERS; i++) k->ly0[i] = ly[i];
  k->bars = bars; k->nl = nl; k->nlap = nlap; k->st = AGL_PLAY; k->ph = 0; k->rel = 0; k->ph0 = 0; k->target = 0;
  k->ser = 0; k->full = 0;
#ifdef AG_LOOP_SLOTS
  for (int i = 0; i < AGL_LAYERS; i++) TR_SET(k, i, lp_tr);   /* (as it was kept, in the key it was kept in) */
#endif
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
#ifdef AG_LOOP_SLOTS
  lp_widens();
#endif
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
               track is at, a byte a track; the image's bytes; the key it is in + 1 (0: it does not say)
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
static const lev *ks_keyed(const ltrack *k, int p, int n)   /* piece p of a loop, in the key it plays in now */
{
  static lev x[LP_CH];
  int lap = 0, same = 1;
  for (int l = 0; l < k->nl; l++) if (TR_OF(k, l, 0) != lp_tr || TR_OF(k, l, 1) != lp_tr) same = 0;
  if (same) return LEV[k->ch[p]];
  for (int i = 0; i < n; i++) {
    const int at = p * LP_CH + i;
    x[i] = LEV[k->ch[p]][i];
    while (lap + 1 < k->nlap && k->lp[lap + 1].ev0 <= at) lap++;
    const int kd = LEV_K(&x[i]);
    if (LE_IS_ON(kd)) x[i].w1 = (x[i].w1 & ~127u) | (uint32_t)tr_note((int)(x[i].w1 & 127u), lp_tr - TR_OF(k, k->lp[lap].layer, LE_IN_TWO(kd)));
  }
  return x;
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
  w[4] = (uint32_t)size; w[5] = agp_set.lp_full && loops ? (uint32_t)agp_set.key % 12u + 1u : 0u;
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
      const uint32_t len = (uint32_t)(m > LP_CH ? LP_CH : m) * (uint32_t)sizeof(lev);
      if (c.off >= c.at + len) { c.at += len; continue; }
      kp_put(&c, ks_keyed(k, i, (int)(len / sizeof(lev))), len);
    }
  }
  return c.got;
}
static void ks_none(void)                            /* no loop in any slot, every track at its first */
{
  kp_clear();
  lp_tr = lp_off = 0; lp_home = -1;                  /* (in the key there is when lp_rekey asks next) */
  lt_init();
  for (int t = 0; t < AG_TRACKS; t++) { lk_slot[t] = 0; kr_from[t] = kr_id[t]; }   /* (what was played was the other song's) */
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
  if (w[0] != KP_MAGIC || (w[1] & 255u) != KS_VER || w[1] >> 24 || w[4] != n ||  w[5] > 12u || loops > AG_TRACKS * AGL_SLOTS ||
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
  M = m; lp_widens();
  {                                                  /* (the letter is the one that most tracks are at, those with a loop first) */
    int most = 0;
    for (int s = 0; s < AGL_SLOTS; s++) {
      int v = 0;
      for (int t = 0; t < AG_TRACKS; t++) if (lk_slot[t] == s) v += LK[t].bars ? 5 : 1;
      if (v > most) { most = v; lt_now = s; }
    }
  }
  if (w[5]) lp_home = (int)w[5] - 1;                 /* (the key it was kept in: another one now, and it is played in that) */
  if (LETTERS && agp_part_in) for (int t = 0; t < AG_TRACKS; t++) agp_part_in(t, lk_slot[t]);
  return 1;
}
#endif
