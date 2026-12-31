/* AFTERGLOW – the punch-ins: sixteen pads that do something to all that is playing, for as long as a finger is there.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * Built with AG_PUNCH (the native apps). Inside the engine's unit: ag_engine.c includes this once, before its voices.
 *
 * The idea and the names are PIKOVIBE's (ewlusky/pikovibe, fm1/app/pv_engine.c), which cuts a drum break that is marked
 * slice by slice. Here there is no break: a ring keeps the last seconds of the mix, whatever it is made of, and the pads
 * play from that. So they work on loops, chords and fingers alike, and need no memory of the notes.
 *
 *     12 FX 1      13 FX 2      14 FX 3    15 FX 4      the Effects page's four, played by pressure
 *      8 SHUFFLE    9 GLITCH    10 GATE    11 FREEZE    what plays, dealt again by the dice; cut in rhythm; held still
 *      4 STOP       5 REVERSE    6 SCRATCH  7 HALF      the tape
 *      0 ROLL       1 TRIPLET    2 GALLOP   3 BUILD     what was just heard, again
 *
 * Four rules hold for all of them:
 *   - In time by itself. Every repeat, turn and deal falls on the loops' own bar (or, while nothing runs, on a grid that
 *     starts with the touch), whenever the finger came. A finger a little before the beat catches that beat.
 *   - A light touch is the effect as it is meant to be; leaning in takes it on in steps (four, with some hold at each
 *     edge). What repeats takes a step on its next line; the tape's brake and hand, GATE and FREEZE at once.
 *   - Letting go is always home: the music went on underneath. Let go up to 45 ms behind a hit and the hit is still heard.
 *   - Chance is a pattern. The dice (db_dice.h) are asked with the place in the bar, so what they deal comes round every
 *     two bars; DICE picks another deal, and the old one is one turn back.
 *
 * One pad of the first eleven (not GATE) plays at a time: the newest finger has it, and gives it back to the one before.
 * GATE and the four effects go on top. Before the FX pad in the chain, so that a filter closes on a roll and a delay
 * catches it.
 *
 * Who calls: the player, before ag_block_begin (ag_punch, ag_punch_clock; the notes of a player whose sound is PUNCH-INS); ag_block_end
 * calls pn_sub for each 32 frames. The mix is not touched, to the last bit, while no pad is down. */
#include "db_dice.h"

#ifndef PN_N
#define PN_N 262144                                        /* the ring: 5.4 s at 48 kHz, 16 bits, two channels (1 MB) */
#endif
#define PN_KN 65536                                        /* what a pad holds on to: 1.4 s, kept apart (twice: one fades as the next begins) */
#define PN_K (PN_N / AG_SUB)                               /* and how loud each 32 frames of it were */
#define PN_SC 8192.0f                                      /* (12 dB of room over full level, as the engine's other 16-bit lines) */
#define PN_BEAT 24576.0f                                   /* the clock's units (ag_loops.h U_BEAT) */
#define PN_BAR (4.0f * PN_BEAT)
#define PN_HEADS 4
#define PN_TOUCHES 16
enum { PU_ROLL, PU_TRIPLET, PU_GALLOP, PU_BUILD, PU_STOP, PU_REVERSE, PU_SCRATCH, PU_HALF, PU_SHUFFLE, PU_GLITCH, PU_GATE,
       PU_FREEZE, PU_FX };                                 /* (PU_FX + 0 .. 3: the FX pad's first four slots) */

typedef struct { const char *name; uint32_t col; } pn_pad;
static const pn_pad PNP[AG_PUNCHES] = {
  { "ROLL", 0xFF9A3C }, { "TRIPLET", 0xFFB23C }, { "GALLOP", 0xFF7A3C }, { "BUILD", 0xFFD23C },
  { "STOP", 0xFF4B6E }, { "REVERSE", 0xFF5FA2 }, { "SCRATCH", 0xE85BD0 }, { "HALF", 0xC46BFF },
  { "SHUFFLE", 0x4AB3FF }, { "GLITCH", 0x3CE0E0 }, { "GATE", 0x5CE89A }, { "FREEZE", 0x9FC8FF },
  { "FX 1", 0xFFE82C }, { "FX 2", 0xFFE82C }, { "FX 3", 0xFFE82C }, { "FX 4", 0xFFE82C },
};
const char *ag_punch_name(int pad)
{
  pad &= 15;
  return pad >= PU_FX ? ag_fx_name(ag_prm.fx[pad - PU_FX].kind) : PNP[pad].name;   /* (the effect that is there now) */
}
uint32_t ag_punch_col(int pad)
{
  pad &= 15;
  return pad >= PU_FX ? ag_fx_col(ag_prm.fx[pad - PU_FX].kind, 0) : PNP[pad].col;
}

/* ---- the fingers -------------------------------------------------------------------------------------------------- */
typedef struct { uint32_t id, age; int pad, track, off; float press, slide, bend; } pn_touch;   /* (id 0: none; off: its
                                                              player is muted) */
static pn_touch PNT[PN_TOUCHES];
static uint32_t pn_age;
static pn_touch *pn_find(uint32_t id)
{
  if (id) for (int i = 0; i < PN_TOUCHES; i++) if (PNT[i].id == id) return &PNT[i];
  return 0;
}
static float pn_knob(int track, int k)                     /* DICE, TOUCH, TIGHT, 0..1: the player's, or the page's own */
{
#ifdef AG_TWO
  float v = track >= AG_TRACKS ? ag_prm.two[track & 3].m[k] : track >= 0 ? ag_prm.tr[track].m[k] : ag_prm.punch[k];   /* (| 4: its second sound's) */
#else
  float v = track >= 0 ? ag_prm.tr[track & 3].m[k] : ag_prm.punch[k];
#endif
  return f_clamp(v, 0.0f, 1.0f);
}
/* how far a finger leans in, 0..1: its pressure, or how far it slid up from where it landed (glass has no pressure worth
   the name), past the little that any finger does. TOUCH in the middle: as it comes; right: sooner; left: later (all of
   it is all of it wherever TOUCH is) */
static float pn_lean(const pn_touch *t)
{
  float s = (t->slide - 0.15f) * (1.0f / 0.85f), a = t->press > s ? t->press : s;
  a = f_clamp(a, 0.0f, 1.0f);
  return a / (a + (1.0f - a) * f_exp2(2.0f - 4.0f * pn_knob(t->track, 1)) + 1e-9f);
}
static int pn_mute(int track) { return track >= 0 && ag_prm.tr[track & 3].mute; }
static uint8_t pn_fx_on[AG_PUNCHES - PU_FX], pn_fx_page[AG_PUNCHES - PU_FX];   /* a slot that is held; one that the FX pad's own finger holds */
static void pn_fx(int pad)                                 /* an effect's slot, from all the fingers on its pad: the hardest */
{
  const int k = pad - PU_FX; float a = pn_fx_page[k] ? 0.0f : -1.0f;
  for (int i = 0; i < PN_TOUCHES; i++) if (PNT[i].id && PNT[i].pad == pad && !PNT[i].off) { float v = pn_lean(&PNT[i]); if (v > a) a = v; }
  if (a >= 0) { pn_fx_on[k] = 1; ag_fx_touch(k, 1, a); }
  else if (pn_fx_on[k]) { pn_fx_on[k] = 0; ag_fx_touch(k, 0, 0.0f); }
}
static void pn_drop(pn_touch *t)
{
  t->id = 0;
  if (t->pad >= PU_FX) pn_fx(t->pad);
}
void ag_punch_fx(int slot, int on)                         /* the FX pad's own finger: both may hold one slot */
{
  if (slot < 0 || slot >= AG_PUNCHES - PU_FX) { ag_fx_touch(slot, on, 0.0f); return; }
  pn_fx_page[slot] = on != 0; pn_fx(PU_FX + slot);
}
static void pn_on(uint32_t id, int track, int pad)
{
  pn_touch *t = pn_find(id);
  if (t) pn_drop(t);
  for (int i = 0; !t && i < PN_TOUCHES; i++) if (!PNT[i].id) t = &PNT[i];
  if (!t) { t = &PNT[0]; for (int i = 1; i < PN_TOUCHES; i++) if ((int32_t)(PNT[i].age - t->age) < 0) t = &PNT[i]; pn_drop(t); }
  memset(t, 0, sizeof *t);
  t->id = id; t->age = ++pn_age; t->pad = pad & 15; t->track = track; t->off = pn_mute(track);
  if (t->pad >= PU_FX) pn_fx(t->pad);
}
#define PN_OWN 0x50554E00u                                 /* (the ids of the page's own touches: no note has them) */
void ag_punch(int pad, int on, float lean) { ag_punch_as(0, pad, on, lean); }
void ag_punch_as(int who, int pad, int on, float lean)     /* (who: each has fingers of its own. 0 the page's, 1 the arrangement's) */
{
  uint32_t id = PN_OWN + (uint32_t)(pad & 15) + 16u * (uint32_t)(who & 1);
  pn_touch *t = pn_find(id);
  if (!on) { if (t) pn_drop(t); return; }
  if (!t) { pn_on(id, -1, pad); t = pn_find(id); }
  if (t) { t->press = f_clamp(lean, 0.0f, 1.0f); if (t->pad >= PU_FX) pn_fx(t->pad); }
}
static void pn_all_off(int track)                          /* (track < 0: every finger) */
{
  if (track < 0) memset(pn_fx_page, 0, sizeof pn_fx_page);
  for (int i = 0; i < PN_TOUCHES; i++) if (PNT[i].id && (track < 0 || PNT[i].track == track)) pn_drop(&PNT[i]);
}

/* ---- the clock ---------------------------------------------------------------------------------------------------- */
static struct { int run, free, bar; float u, was; } PK;    /* the loops' clock runs; a grid of its own does; the bar; units into
                                                              it where the block begins; where in a beat an arp is */
void ag_punch_clock(int run, int bar, float u)
{
  PK.run = run;
  if (run) { PK.free = 0; PK.bar = bar; PK.u = u; } else PK.was = u;
}

/* ---- the ring ------------------------------------------------------------------------------------------------------ */
static int16_t pn_buf[2][PN_N] AG_BIG;
static float pn_pk[PN_K];                                  /* each 32 frames' loudest, attacks counted more */
static uint32_t pn_w;                                      /* the frames kept since the start: the place of the next one */
static uint32_t pn_full;                                   /* how many of them are there (at most PN_N) */
static float pn_x1;
static inline float pn_at(const int16_t *b, uint32_t M, uint32_t i, float f)   /* four points, a cubic (Hermite): the tape at any speed */
{
  float a = (float)b[(i - 1u) & M], y = (float)b[i & M], c = (float)b[(i + 1u) & M], d = (float)b[(i + 2u) & M];
  float c1 = 0.5f * (c - a), c2 = a - 2.5f * y + 2.0f * c - 0.5f * d, c3 = 0.5f * (d - a) + 1.5f * (y - c);
  return ((c3 * f + c2) * f + c1) * f + y;
}
static int16_t pn_kb[2][2][PN_KN] AG_BIG;                  /* a copy of what a pad holds on to, so that the ring can go on: the */
static struct { uint32_t from, to; int n; } KP;            /* newest one's place in time, how far it is copied, and which it is */
static void pn_keep_on(void)                               /* the rest of it, as it comes */
{
  uint32_t end = KP.from + PN_KN; if ((int32_t)(end - pn_w) > 0) end = pn_w;
  while ((int32_t)(end - KP.to) > 0) {                     /* (in whole stretches: PN_KN divides PN_N) */
    uint32_t at = KP.to & (PN_KN - 1), n = end - KP.to; if (n > PN_KN - at) n = PN_KN - at;
    for (int c = 0; c < 2; c++) memcpy(&pn_kb[KP.n][c][at], &pn_buf[c][KP.to & (PN_N - 1)], n * sizeof(int16_t));
    KP.to += n;
  }
}
static void pn_keep(uint32_t from) { KP.n ^= 1; KP.from = KP.to = from; pn_keep_on(); }
static int pn_has(uint32_t back) { return back + 4096u <= pn_full; }   /* the ring goes that far back */
static float pn_loud(uint32_t from, int n)                 /* the loudest between two places */
{
  float m = 0;
  for (int i = 0; i <= n; i += AG_SUB) { float v = pn_pk[((from + (uint32_t)i) / AG_SUB) & (PN_K - 1)]; if (v > m) m = v; }
  return m;
}
/* where the strongest hit between two places begins (a millisecond before it, for the fade in), or 0 and *hit = 0 */
static uint32_t pn_hit(uint32_t from, uint32_t to, int *hit)
{
  float best = 0; uint32_t at = 0;
  *hit = 0;
  if ((int32_t)(to - pn_w) > 0) to = pn_w;
  for (uint32_t k = from / AG_SUB; (int32_t)(to - k * AG_SUB) >= AG_SUB; k++) {
    float v = pn_pk[k & (PN_K - 1)], p = pn_pk[(k - 2u) & (PN_K - 1)], q = pn_pk[(k - 4u) & (PN_K - 1)], r = pn_pk[(k - 1u) & (PN_K - 1)];
    if (q > p) p = q;
    if (r > v * 0.7f) continue;                            /* (it rose before: that place was the one) */
    if (v > 1.7f * p + 0.02f && v - p > best) { best = v - p; at = k * AG_SUB; *hit = 1; }
  }
  return at - (uint32_t)(0.0012f * SR);
}

/* ---- the heads that play from it ---------------------------------------------------------------------------------- */
typedef struct { int on, wait, life; uint32_t i; float f, sp, dsp, g, up, dn, amp, damp; int out, thin, kept; } pn_head;   /* out: frames to its
                                                              end's beginning in this step (-1: it stays); thin: through BUILD's high-pass;
                                                              kept: from a copy (1, 2), not the ring */
static pn_head PH[PN_HEADS];
static uint32_t pn_cuts;                                   /* how often they cut, for the screens */
static float pn_tk, pn_tk_up, pn_tk_dn; static int pn_tk_at, pn_tk_to;   /* how much of the mix the heads have taken over, 0..1 */
static struct { float a[2], b[2], m; int tail; } HP;                 /* BUILD's high-pass: it outlives the pad, for as long as a head goes
                                                              through it */
static int pn_ms(float ms) { int n = (int)(ms * 0.001f * SR); return n < 1 ? 1 : n; }
static void pn_cut(int k, float ms)                        /* every head that plays fades out from frame k on */
{
  const float dn = 1.0f / (float)pn_ms(ms);
  for (int h = 0; h < PN_HEADS; h++) if (PH[h].on) {
    if (PH[h].dn <= 0) { PH[h].out = k; PH[h].dn = dn; }
    else if (PH[h].dn < dn) PH[h].dn = dn;                 /* (one that was going slowly goes as fast as the rest) */
  }
}
static pn_head *pn_play(int k, uint32_t i, float sp, float amp, float in_ms, int life)   /* a head from frame k; life: frames to
                                                              its own fade (0: until it is cut) */
{
  pn_head *h = 0;
  for (int j = 0; !h && j < PN_HEADS; j++) if (!PH[j].on) h = &PH[j];
  if (!h) { h = &PH[0]; for (int j = 1; j < PN_HEADS; j++) if (PH[j].g < h->g) h = &PH[j]; }   /* (the faintest gives way) */
  memset(h, 0, sizeof *h);
  if ((int32_t)(i + 3u - (pn_w - AG_SUB + (uint32_t)k)) > 0) i = pn_w - AG_SUB + (uint32_t)k - 3u;   /* (never past what is there: the cubic
                                                              reads two frames on) */
  h->on = 1; h->wait = k; h->life = life; h->i = i; h->sp = sp; h->amp = amp; h->up = 1.0f / (float)pn_ms(in_ms); h->out = -1;
  return h;
}
static void pn_take(int k, float ms) { if (pn_tk_to != 1) { pn_tk_to = 1; pn_tk_at = k; pn_tk_up = 1.0f / (float)pn_ms(ms); } }
static void pn_give(int k, float ms) { if (pn_tk_to != 0) { pn_tk_to = 0; pn_tk_at = k; pn_tk_dn = 1.0f / (float)pn_ms(ms); } }
/* a cut: what plays goes, this comes, in one crossfade: short where a hit begins, longer inside a sound */
static pn_head *pn_jump(int k, uint32_t i, float sp, float amp, int hit, int life)
{
  float ms = hit ? 1.0f : 5.0f;
  pn_cuts++;
  pn_cut(k, hit ? 2.5f : 5.0f);
  pn_take(k, hit ? 1.0f : 5.0f);
  return pn_play(k, i, sp, amp, ms, life);
}
static void pn_dry(int k) { pn_cut(k, 5.0f); pn_give(k, 5.0f); }

/* ---- what the pad that plays is doing ------------------------------------------------------------------------------ */
static struct {
  uint32_t age; int pad, z, n, fresh;                      /* whose; which; how hard, in steps (0..3); how often it cut; it begins */
  uint32_t src; int have, hit;                             /* the slice: where it begins (have 0: not looked for yet) */
  uint32_t from; float line;                               /* the touch, in frames; the line it caught, in frames from there */
  float m, ph, base_u;                                     /* STOP's speed; units since it began */
  uint32_t base; float back;                               /* SCRATCH: the place it moves about; FREEZE: how far behind */
  int kind, sub_n; float sub_iv, step_u;                   /* GLITCH: what this step does */
  uint32_t step_src; int step_hit;
  int land;                                                /* frames left of a landing */
} PC;
static float gt_env = 1.0f; static uint32_t gt_age; static int gt_z;
static const float PN_STEP[3] = { 0.22f, 0.50f, 0.80f };   /* where leaning in takes the next step */
static int pn_zone(int z, float a)
{
  while (z < 3 && a > PN_STEP[z] + 0.02f) z++;
  while (z > 0 && a < PN_STEP[z - 1] - 0.05f) z--;
  return z;
}
static uint32_t pn_dice(int track, int pad) { return dice_lane((uint32_t)(pn_knob(track, 0) * 15.99f) + 1u, (uint32_t)pad); }
static float pn_tight(int track)                           /* TIGHT: how much of each repeat sounds: all of it .. a fifth */
{
  float m = pn_knob(track, 2);
  return m < 0.5f ? 1.0f - 0.3f * m : 0.85f - 1.3f * (m - 0.5f);
}
/* the first line of a grid of iv units in [u, u1), or -1 */
static float pn_line(float u, float u1, float iv)
{
  int n = (int)(u / iv); float l = (float)n * iv;
  if (l < u) l += iv;
  return l < u1 ? l : -1.0f;
}
/* a line's own hit: one that came a little early (as fingers do) is taken with it, so that no attack is chopped */
static uint32_t pn_near(uint32_t line, int *hit)
{
  uint32_t at = pn_hit(line - (uint32_t)pn_ms(30.0f), line + (uint32_t)pn_ms(6.0f), hit);
  return *hit ? at : line;
}
static uint32_t pn_slice(void)                             /* the slice a roll repeats: the hit at the line it caught */
{
  if (!PC.have) {
    uint32_t line = PC.from + (uint32_t)(int32_t)PC.line;
    uint32_t at = pn_hit(line - (uint32_t)pn_ms(45.0f), line + (uint32_t)pn_ms(45.0f), &PC.hit);
    PC.src = PC.hit ? at : line; PC.have = 1;
    pn_keep(PC.src - 8u);
  }
  return PC.src;
}
static const float PN_IV[PU_BUILD][4] = {                  /* units between repeats, by how hard */
  { PN_BEAT / 2, PN_BEAT / 4, PN_BEAT / 8, PN_BEAT / 16 },      /* ROLL: an eighth, a sixteenth, a 32nd, a 64th */
  { PN_BEAT / 3, PN_BEAT / 6, PN_BEAT / 12, PN_BEAT / 24 },     /* TRIPLET */
  { PN_BEAT / 4, PN_BEAT / 4, PN_BEAT / 8, PN_BEAT / 8 },       /* GALLOP: da, da-da; harder, 3-3-2; harder still, twice as fast */
};
static const uint8_t PN_FIG[4] = { 0xDD, 0x49, 0xDD, 0x49 };
static float pn_amp(float iv)                              /* one hit again and again is louder than a bar that
                                                              breathes, and repeats closer together add up: a little less */
{
  float s = iv * (60.0f / PN_BEAT) / f_clamp(ag_prm.tempo, 40.0f, 240.0f);
  return s >= 0.12f ? 0.86f : 0.62f + 0.24f * (s / 0.12f);
}

static void pn_begin(const pn_touch *t, float u, float fpu)
{
  const float G = PN_BEAT / 4;
  float f = u / G; int k = (int)f;
  if (f - (float)k > 0.65f) k++;                           /* a little early: that beat is meant, not the one before */
  memset(&PC, 0, sizeof PC);
  PC.age = t->age; PC.pad = t->pad; PC.z = pn_zone(0, pn_lean(t)); PC.fresh = 1;
  PC.from = pn_w - AG_SUB; PC.line = ((float)k * G - u) * fpu; PC.base_u = (float)k * G - u;
  PC.m = 1.0f; PC.ph = 0;
}

/* one step of the pad that plays: u .. u1 the clock's units, fpu frames a unit; the step's 32 frames are in the ring already
   and begin at `now` */
static void pn_run(const pn_touch *t, int bar, float u, float u1, float fpu, uint32_t now)
{
  const int tr = t->track;
  const float a = pn_lean(t), beat = PN_BEAT * fpu;
  float b = t->bend; b = b > 0.4f ? b - 0.4f : b < -0.4f ? b + 0.4f : 0.0f;
  const float bend = b != 0.0f ? f_exp2(f_clamp(b, -12.0f, 12.0f) * (1.0f / 12.0f)) : 1.0f;   /* (a glide bends what repeats) */
  int z = PC.z = pn_zone(PC.z, a), fresh = PC.fresh;
  PC.fresh = 0;
  PC.ph += u1 - u;
  switch (PC.pad) {
  case PU_ROLL: case PU_TRIPLET: case PU_GALLOP: case PU_BUILD: {
    float iv, amp = 1.0f, sp = bend, since = PC.ph - PC.base_u;   /* (units since the line it caught) */
    uint32_t fig = 0xFFu;
    if (PC.pad == PU_BUILD) {                              /* quarters, eighths, sixteenths, 32nds, half a bar each */
      float q = since * (1.0f / (8.0f * PN_BEAT)) + 0.25f * (float)z; q = f_clamp(q, 0.0f, 1.0f);
      iv = q >= 0.75f ? PN_BEAT / 8 : q >= 0.5f ? PN_BEAT / 4 : q >= 0.25f || !PC.n ? PN_BEAT / 2 : PN_BEAT;   /* (the first soon) */
      amp = 0.85f + 0.45f * q; sp *= f_exp2(0.3f * q);     /* (louder, for what the high-pass takes) */
      if (!PC.n) HP.m = q; else HP.m += (q - HP.m) * 0.01f;
    } else { iv = PN_IV[PC.pad][z]; if (PC.pad == PU_GALLOP) fig = PN_FIG[z]; }
    float l = pn_line(u, u1, iv);
    if (l >= 0 && since > 0.45f * iv) {
      int c = (int)(l / iv + 0.5f);
      if (fig >> (c & 7) & 1u) {
        int k = (int)((l - u) * fpu), life = (int)((PC.pad == PU_BUILD && !PC.n && z == 0 ? PN_BEAT : iv) * fpu * pn_tight(tr));
        if (PC.pad == PU_GALLOP && !(fig >> ((c + 1) & 7) & 1u)) life *= 2;   /* (the long one of the figure) */
        uint32_t s = pn_slice();
        pn_head *h = pn_jump(k, s, sp, amp * pn_amp(iv), PC.hit, life < PN_KN - 4096 ? life : PN_KN - 4096);
        h->thin = PC.pad == PU_BUILD; h->kept = 1 + KP.n;
        PC.n++;
      }
    }
    for (int h = 0; h < PN_HEADS; h++) if (PH[h].on && PH[h].dn <= 0) PH[h].dsp = (sp - PH[h].sp) * (1.0f / AG_SUB);
    break; }
  case PU_STOP: {                                          /* the tape brakes: over two beats, one, a half, a quarter */
    static const float T[4] = { 2.0f, 1.0f, 0.5f, 0.25f };
    if (fresh) pn_jump(0, now, 1.0f, 1.0f, 0, 0);
    PC.m -= (float)AG_SUB / (T[z] * beat); if (PC.m < 0) PC.m = 0;
    float sp = PC.m * PC.m, amp = sp < 0.125f ? sp * 8.0f : 1.0f;
    for (int h = 0; h < PN_HEADS; h++) if (PH[h].on && PH[h].dn <= 0) { PH[h].dsp = (sp - PH[h].sp) * (1.0f / AG_SUB); PH[h].damp = (amp - PH[h].amp) * (1.0f / AG_SUB); }
    break; }
  case PU_REVERSE: {                                       /* each beat backwards (a half, a quarter, an eighth of one) */
    static const float W[4] = { PN_BEAT, PN_BEAT / 2, PN_BEAT / 4, PN_BEAT / 8 };
    if (fresh) pn_jump(0, now - 1u, -1.0f, 1.0f, 0, 0);
    float l = pn_line(u, u1, W[z]);
    if (l >= 0 && !(fresh && l == u)) { int k = (int)((l - u) * fpu); pn_jump(k, now + (uint32_t)k - 1u, -1.0f, 1.0f, 0, 0); }
    break; }
  case PU_SCRATCH: {                                       /* pushed and pulled over the last hit, in time */
    static const float P[4] = { PN_BEAT, PN_BEAT / 2, PN_BEAT / 3, PN_BEAT / 4 };
    float per = P[z], reach = 0.7f * per * fpu, ph = u1 / per; ph -= (float)(int)ph;
    if (reach > (float)(PN_KN - 4200)) reach = (float)(PN_KN - 4200);
    if (fresh) {
      int hit; uint32_t at = pn_hit(now - (uint32_t)(0.6f * beat), now, &hit);
      PC.base = hit && (int32_t)(at + (uint32_t)(0.35f * beat) - now) < 0 ? at + (uint32_t)(0.35f * beat) : now;
      PC.back = 0.5f * reach * (1.0f - fsin((u / per) - (float)(int)(u / per) + 0.25f));
      pn_keep(PC.base - (uint32_t)(PN_KN - 4096));
      pn_jump(0, PC.base - (uint32_t)PC.back - 1u, 0.0f, 0.0f, 0, 0)->kept = 1 + KP.n;
    }
    float to = 0.5f * reach * (1.0f - fsin(ph + 0.25f));   /* how far back the hand is at the step's end */
    to = PC.back + (to - PC.back) * 0.5f;                  /* (a hand does not turn a corner) */
    float sp = f_clamp((PC.back - to) * (1.0f / AG_SUB), -4.0f, 4.0f), v = sp < 0 ? -sp : sp, amp = v * 2.5f < 1.0f ? v * 2.5f : 1.0f;
    PC.back -= sp * (float)AG_SUB;
    for (int h = 0; h < PN_HEADS; h++) if (PH[h].on && PH[h].dn <= 0) { PH[h].sp = sp; PH[h].dsp = 0; PH[h].damp = (amp - PH[h].amp) * (1.0f / AG_SUB); }
    break; }
  case PU_HALF: {                                          /* half speed; it catches up on the bar (half, a beat, half a beat) */
    static const float W[4] = { PN_BAR, 2 * PN_BEAT, PN_BEAT, PN_BEAT / 2 };
    if (fresh) pn_jump(0, now, 0.5f, 1.0f, 0, 0);
    float l = pn_line(u, u1, W[z]);
    if (l >= 0 && !(fresh && l == u)) { int k = (int)((l - u) * fpu), hit; uint32_t at = pn_near(now + (uint32_t)k, &hit); pn_jump(k, at, 0.5f, 1.0f, hit, 0); }
    break; }
  case PU_SHUFFLE: case PU_GLITCH: {
    /* eighths. On each line the dice say what this one is, by its place in two bars; between the lines a ratchet goes on.
       It begins on the next sixteenth: an eighth that is half over is dealt as it would have been */
    const float S = PN_BEAT / 2, H = PN_BEAT / 4;
    const uint32_t lane = pn_dice(tr, PC.pad);
    float l = pn_line(u, u1, PC.n ? S : H);
    if (l >= 0) {
      int k = (int)((l - u) * fpu), s = (int)(l / S), hit = 0;
      float in = l - (float)s * S;                         /* (H when it begins in the middle of one) */
      uint32_t at = now + (uint32_t)k, len = (uint32_t)(S * fpu), step = at - (uint32_t)(in * fpu);
      uint32_t w = (uint32_t)(((bar & 1) * 8 + s) & 15), r = dice_roll(lane, 1u, w);
      float was = pn_has(9u * len) ? pn_loud(step - 8u * len, (int)len) : 0;   /* what was here a bar ago: a hit is not traded for
                                                              a hole, nor anything for silence */
      for (uint32_t q = 1; q < 4; q++) { float v = 0.3f * pn_loud(step - q * len, (int)len); if (v > was) was = v; }
      static const uint32_t PS[4] = { 36000, 46000, 56000, 65536 }, PG[4] = { 26000, 38000, 50000, 62000 };
      PC.kind = 0; PC.sub_iv = 0; PC.step_u = l - in; PC.n++;
      if (dice_hit(lane, 0u, w, PC.pad == PU_SHUFFLE ? PS[z] : PG[z])) {
        if (PC.pad == PU_SHUFFLE) {
          for (uint32_t j = 0; j < 4 && !PC.kind; j++) {   /* another eighth of the last half bar (leaning in: of the last bar) */
            uint32_t d = 1u + ((r >> (8u * j)) & 255u) % (z < 2 ? 3u : 7u), q = step - d * len;
            if (!pn_has(d * len) || pn_loud(q, (int)len) < 0.35f * was) continue;
            if (in <= 0) q = pn_near(q, &hit);
            pn_jump(k, q + (uint32_t)(in * fpu), 1.0f, 1.0f, hit, 0); PC.kind = 1;
          }
        } else {
          uint32_t p = r & 15u, d = 1u + ((r >> 8) & 255u) % 7u;
          if (p < 7) {                                     /* a ratchet: this eighth's own beginning, again and again */
            static const uint8_t N[4][4] = { { 2, 3, 4, 2 }, { 3, 4, 4, 6 }, { 4, 6, 8, 3 }, { 6, 8, 8, 4 } };
            PC.kind = 2; PC.sub_iv = S / (float)N[z][(r >> 4) & 3u]; PC.step_src = step; PC.step_hit = -1;
          } else if (p < 10) { if (pn_loud(at - len, (int)len) >= 0.35f * was) { pn_jump(k, at - 1u, -1.0f, 1.0f, 0, 0); PC.kind = 3; } }
          else if (p < 12) { uint32_t q = pn_near(at, &hit); pn_jump(k, q, 0.5f, 1.0f, hit, 0); PC.kind = 4; }
          else if (p < 14) { if (pn_loud(at - 2u * len, (int)(2u * len)) >= 0.35f * was) { uint32_t q = pn_near(at - 2u * len, &hit); pn_jump(k, q, 2.0f, 1.0f, hit, 0); PC.kind = 5; } }
          else if (pn_has(d * len) && pn_loud(step - d * len, (int)len) >= 0.35f * was) { uint32_t q = pn_near(step - d * len, &hit); pn_jump(k, q + (uint32_t)(in * fpu), 1.0f, 1.0f, hit, 0); PC.kind = 6; }
        }
      }
      if (!PC.kind || PC.kind == 2) pn_dry(k);             /* what is played now is heard between the dice's own */
    }
    if (PC.kind == 2) {
      float o = u - PC.step_u; if (o < -0.5f * PN_BAR) o += PN_BAR;   /* (it began on the bar's line, and the bar went round) */
      float q = pn_line(o < 0 ? 0 : o, o + (u1 - u), PC.sub_iv);
      if (q > 0.5f * PC.sub_iv && q < S - 0.5f * PC.sub_iv) {
        if (PC.step_hit < 0) PC.step_src = pn_near(PC.step_src, &PC.step_hit);
        int k = (int)((q - o) * fpu); if (k < 0) k = 0; if (k > AG_SUB - 1) k = AG_SUB - 1;
        pn_jump(k, PC.step_src, 1.0f, pn_amp(PC.sub_iv), PC.step_hit, (int)(PC.sub_iv * fpu * pn_tight(tr)));
      }
    }
    break; }
  case PU_FREEZE: {                                        /* the tape slows to a stand, the pitch stays: grains, each laid
                                                              where it fits the one before (Verhelst and Moulines' WSOLA) */
    const int hop = pn_ms(48.0f);
    float r = 0.35f * (1.0f - a * 1.25f); if (r < 0) r = 0;
    const uint32_t before = (uint32_t)(pn_ms(33.0f) + 768 + 64);
    if (fresh) { PC.base = now; PC.sub_n = 0; }
    /* what is kept does not last for ever where it still creeps on: it comes back to the music on a bar's line */
    uint32_t far = PC.base - KP.from;
    if (PC.n && ((far > PN_KN / 2 && pn_line(u, u1, PN_BAR) >= 0) || far > (uint32_t)(PN_KN - 4 * hop))) { PC.base = now; PC.sub_n = 0; PC.have = 0; }
    PC.back += r * (float)AG_SUB; { int w = (int)PC.back; PC.base += (uint32_t)w; PC.back -= (float)w; }
    if (PC.sub_n <= 0) {
      uint32_t at = PC.base;
      const pn_head *o = 0;
      for (int h = 0; h < PN_HEADS; h++) if (PH[h].on && (!o || PH[h].g > o->g)) o = &PH[h];
      if (!PC.have) { PC.have = 1; pn_keep(at - before); }
      if (PC.n && o) {
        const int16_t (*pn_buf_k)[PN_KN] = pn_kb[KP.n];
        const int16_t *ob[2] = { o->kept ? pn_kb[o->kept - 1][0] : pn_buf[0], o->kept ? pn_kb[o->kept - 1][1] : pn_buf[1] };
        const uint32_t OM = o->kept ? PN_KN - 1 : PN_N - 1;
        int span = pn_ms(9.0f), best = 0; float top = -1e30f;
        at -= (uint32_t)(dice_roll(0x46525aU, 0u, (uint32_t)PC.n) % (uint32_t)pn_ms(24.0f));   /* (never the same grain twice: no buzz) */
        for (int pass = 0; pass < 2; pass++) {
          int c0 = pass ? best - 6 : -span, c1 = pass ? best + 6 : span, dc = pass ? 1 : 6;
          for (int c = c0; c <= c1; c += dc) {
            float s = 0, e = 1.0f;
            for (int i = -768; i < 0; i += 6) {            /* (what came before both: after them, it may not be there yet) */
              float x = (float)ob[0][(o->i + (uint32_t)i) & OM] + (float)ob[1][(o->i + (uint32_t)i) & OM];
              float y = (float)pn_buf_k[0][(at + (uint32_t)(c + i)) & (PN_KN - 1)] + (float)pn_buf_k[1][(at + (uint32_t)(c + i)) & (PN_KN - 1)];
              s += x * y; e += y * y;
            }
            s = s > 0 ? s * s / e : -s * s / e;
            if (s > top) { top = s; best = c; }
          }
        }
        at += (uint32_t)best;
        if ((int32_t)(at + (uint32_t)(2 * hop) - now) > hop) at = now - (uint32_t)hop;   /* (never past what is there) */
      }
      pn_cut(0, PC.n ? 48.0f : 5.0f); pn_take(0, 5.0f);
      pn_play(0, at, 1.0f, 1.0f, PC.n ? 48.0f : 5.0f, 0)->kept = 1 + KP.n;
      PC.n++; PC.sub_n += hop;
    }
    PC.sub_n -= AG_SUB;
    break; }
  default: break;
  }
}

/* the finger has left: the music is where it would have been. A hit that came just before is still heard, late by as much */
static void pn_land(uint32_t now)
{
  int hit;
  uint32_t at = pn_hit(now - (uint32_t)pn_ms(45.0f), now, &hit);
  int covered = pn_tk_to == 1;                             /* (the heads had the mix: the hit was not heard) */
  PC.pad = -1;
  if (covered && hit) { pn_jump(0, at, 1.0f, 1.0f, 1, pn_ms(70.0f)); PC.land = pn_ms(70.0f); }
  else { pn_dry(0); PC.land = 0; }
}

static void pn_reset(void)
{
  if (pn_w) { memset(pn_buf, 0, sizeof pn_buf); memset(pn_kb, 0, sizeof pn_kb); }   /* (as they come they are empty: untouched, they cost nothing) */
  memset(pn_pk, 0, sizeof pn_pk); memset(&KP, 0, sizeof KP); memset(pn_fx_on, 0, sizeof pn_fx_on); memset(pn_fx_page, 0, sizeof pn_fx_page);
  memset(PH, 0, sizeof PH); memset(&PC, 0, sizeof PC); memset(PNT, 0, sizeof PNT);
  memset(&PK, 0, sizeof PK); memset(&HP, 0, sizeof HP);
  ag_st.punch_now = -1;
  pn_w = PN_N; pn_full = 0; pn_x1 = 0; pn_tk = 0; pn_tk_to = 0; pn_tk_at = 0; PC.pad = -1; gt_env = 1.0f; gt_age = 0; gt_z = 0;
}

/* 32 frames of the mix, in place. sub: which of the block's */
static void pn_sub(float *l, float *r, int sub)
{
  const uint32_t now = pn_w;
  float pk = 0, x1 = pn_x1;
  for (int k = 0; k < AG_SUB; k++) {                       /* into the ring, always: a pad needs what was before it */
    uint32_t i = (now + (uint32_t)k) & (PN_N - 1);
    pn_buf[0][i] = q16(l[k], PN_SC); pn_buf[1][i] = q16(r[k], PN_SC);
    float m = 0.5f * (l[k] + r[k]), d = m - x1, v = f_abs(l[k]) > f_abs(r[k]) ? f_abs(l[k]) : f_abs(r[k]); x1 = m;
    v += 3.0f * f_abs(d); if (v > pk) pk = v;
  }
  pn_x1 = x1; pn_pk[(now / AG_SUB) & (PN_K - 1)] = pk;
  pn_w = now + AG_SUB; if (pn_full < PN_N) pn_full += AG_SUB;

  const pn_touch *t = 0, *gt = 0;                         /* the newest finger on a pad that plays, and on GATE */
  for (int i = 0; i < PN_TOUCHES; i++) {
    pn_touch *q = &PNT[i];
    if (!q->id) continue;
    if (q->off != pn_mute(q->track)) { q->off = !q->off; if (q->pad >= PU_FX) pn_fx(q->pad); }
    if (q->off || q->pad >= PU_FX) continue;
    if (q->pad == PU_GATE) { if (!gt || (int32_t)(q->age - gt->age) > 0) gt = q; }
    else if (!t || (int32_t)(q->age - t->age) > 0) t = q;
  }
  /* the grid */
  const float upf = f_clamp(ag_prm.tempo, 40.0f, 240.0f) * PN_BEAT / (60.0f * SR), fpu = 1.0f / upf, du = upf * (float)AG_SUB;
  float u; int bar;
  if (PK.run) { u = PK.u + du * (float)sub; bar = PK.bar; if (u >= PN_BAR) { u -= PN_BAR; bar++; } }
  else {
    if (!t && !gt) PK.free = 0;
    else if (!PK.free) { PK.free = 1; PK.u = PK.was; PK.bar = 0; }
    else { PK.u += du; if (PK.u >= PN_BAR) { PK.u -= PN_BAR; PK.bar++; } }
    u = PK.u; bar = PK.bar;
  }
  int busy = t || gt || PC.pad >= 0 || pn_tk > 0 || pn_tk_to || gt_env < 1.0f || HP.tail > 0;
  for (int h = 0; h < PN_HEADS; h++) busy |= PH[h].on;
  if (!busy) return;                                      /* (the mix as it was, to the last bit) */

  pn_keep_on();
  if (t && (PC.pad < 0 || PC.age != t->age)) { pn_begin(t, u, fpu); if (t->pad <= PU_BUILD || t->pad == PU_SHUFFLE || t->pad == PU_GLITCH) pn_dry(0); }
  else if (!t && PC.pad >= 0) pn_land(now);
  if (t) pn_run(t, bar, u, u + du, fpu, now);
  else if (PC.land > 0) { PC.land -= AG_SUB; if (PC.land <= 0) pn_dry(0); }

  float wl[AG_SUB], wr[AG_SUB], tl[AG_SUB], tr[AG_SUB]; int thin = 0;
  for (int k = 0; k < AG_SUB; k++) wl[k] = wr[k] = tl[k] = tr[k] = 0;
  for (int j = 0; j < PN_HEADS; j++) {
    pn_head *h = &PH[j];
    if (!h->on) continue;
    float *ol = h->thin ? tl : wl, *or_ = h->thin ? tr : wr; thin |= h->thin;
    float up = h->sp + (float)AG_SUB * h->dsp; if (up < h->sp) up = h->sp;
    if (h->wait <= 0 && up > 1.0f && (int32_t)(h->i + (uint32_t)(up * (float)AG_SUB) + 4u - pn_w) > 0) { if (h->sp > 1.0f) h->sp = 1.0f; h->dsp = 0; }   /* (it caught up) */
    const int16_t *b0 = h->kept ? pn_kb[h->kept - 1][0] : pn_buf[0], *b1 = h->kept ? pn_kb[h->kept - 1][1] : pn_buf[1];
    const uint32_t M = h->kept ? PN_KN - 1 : PN_N - 1;
    for (int k = 0; k < AG_SUB; k++) {
      if (h->wait > 0) { h->wait--; if (h->out > 0) h->out--; continue; }
      int going = h->dn > 0 && h->out <= 0;
      if (h->out > 0) h->out--;
      if (going) { h->g -= h->dn; if (h->g <= 0) { h->on = 0; break; } }
      else if (h->g < 1.0f) { h->g += h->up; if (h->g > 1.0f) h->g = 1.0f; }
      if (h->life > 0 && --h->life == 0 && h->dn <= 0) { h->dn = 1.0f / (float)pn_ms(4.0f); h->out = 0; }
      float g = h->g * h->g * (3.0f - 2.0f * h->g) * h->amp * (1.0f / PN_SC);
      ol[k] += pn_at(b0, M, h->i, h->f) * g; or_[k] += pn_at(b1, M, h->i, h->f) * g;
      h->sp += h->dsp; h->amp += h->damp; h->f += h->sp;
      int w = (int)(h->f + 1024.0f) - 1024; h->i += (uint32_t)w; h->f -= (float)w;
    }
    h->dsp = h->damp = 0; if (h->on && h->dn > 0) h->out = 0;
  }
  if (thin) HP.tail = pn_ms(60.0f);
  if (HP.tail > 0) {                                       /* the lows drain on the way up */
    svfc c; svf_set(&c, 20.0f * f_exp2(5.6f * HP.m), 0.8f);
    for (int k = 0; k < AG_SUB; k++) {
      float v1, v2;
      SVF_STEP(HP.a[0], HP.b[0], c.a1, c.a2, c.a3, tl[k], v1, v2); wl[k] += tl[k] - c.k * v1 - v2;
      SVF_STEP(HP.a[1], HP.b[1], c.a1, c.a2, c.a3, tr[k], v1, v2); wr[k] += tr[k] - c.k * v1 - v2;
    }
    HP.tail -= AG_SUB; if (HP.tail <= 0) memset(&HP, 0, sizeof HP);
  }
  float tk = pn_tk;
  for (int k = 0; k < AG_SUB; k++) {
    if (pn_tk_at > 0) pn_tk_at--;
    else if (pn_tk_to) { tk += pn_tk_up; if (tk > 1.0f) tk = 1.0f; }
    else { tk -= pn_tk_dn; if (tk < 0) tk = 0; }
    float d = 1.0f - tk * tk * (3.0f - 2.0f * tk);
    l[k] = l[k] * d + wl[k]; r[k] = r[k] * d + wr[k];
  }
  pn_tk = tk;

  /* GATE, on what is heard now: every sixteenth cut in half; 3-3-2; ten of sixteen, as evenly as they go; every 32nd */
  if (gt || gt_env < 1.0f) {
    static const uint32_t PAT[4] = { 0xFFFFu, 0x4949u, 0x5B5Bu, 0xFFFFu };
    float up = 1.0f / (float)pn_ms(1.5f), dn = 1.0f / (float)pn_ms(7.0f), iv = PN_BEAT / 4, part = 0.8f;
    if (gt) {
      if (gt->age != gt_age) { gt_age = gt->age; gt_z = 0; }
      gt_z = pn_zone(gt_z, pn_lean(gt)); part = (gt_z == 1 || gt_z == 2 ? 0.94f : 0.59f) * pn_tight(gt->track);
      if (gt_z == 3) iv = PN_BEAT / 8;
    } else gt_age = 0;
    for (int k = 0; k < AG_SUB; k++) {
      float want = 1.0f;
      if (gt) { float q = (u + upf * (float)k) / iv; int s = (int)q; want = (gt_z == 3 || (PAT[gt_z] >> (s & 15) & 1u)) && q - (float)s < part ? 1.0f : 0.0f; }
      if (gt_env < want) { gt_env += up; if (gt_env > want) gt_env = want; } else if (gt_env > want) { gt_env -= dn; if (gt_env < want) gt_env = want; }
      float g = gt_env * gt_env * (3.0f - 2.0f * gt_env);
      l[k] *= g; r[k] *= g;
    }
  }
}

static void pn_state(void)                                 /* for the screens: the pads that are down, the one that plays, how
                                                              hard in steps, and how often it cut */
{
  uint32_t m = 0;
  for (int i = 0; i < PN_TOUCHES; i++) if (PNT[i].id) m |= 1u << PNT[i].pad;
  ag_st.punch_down = (int32_t)m; ag_st.punch_now = PC.pad; ag_st.punch_step = PC.pad >= 0 ? PC.z : gt_age ? gt_z : 0; ag_st.punch_n = (int32_t)(pn_cuts & 0xFFFFu);
}
