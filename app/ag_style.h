/* AFTERGLOW – a chord coloured and shaped while it sounds, its strings, and chords that ring on (native, AG_QUADS: the
 * chord pad, apple/Core/glow_quads.c). Included once, by ag_mods.h, after the chords and the arp.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * A chord keeps the voicing it was struck in (pl), and everything here is worked out from that: a colour moves the voices
 * it changes by a step or two, and adds the ones it brings where they rub against nothing; a shape then turns the
 * voices over (an octave for one of them a step) and opens them. So letting go of a colour brings back exactly the chord
 * that was there, and the chords after it are led as if it had never been. Notes in common ring on; the ones that leave
 * are let go; the ones that come start softly, but for the first 30 ms of a chord: a hand on the pad and a hand on the
 * keys never land together, and a colour that comes a moment late was meant for the strike.
 *
 * Everything runs in the audio interrupt: no maths library, no integer division. */
#define ST_ONSET 0.03f                               /* s: a colour this soon after the strike is part of it */
#define ST_SOFT 0.6f                                 /* how hard a note that comes later starts, of the chord's strike */
#define ST_ROLL 0.02f                                /* s from a voice to the next when a shape moves several */
#define ST_LOW 40                                    /* no voice but the bass goes under this one (E2) */
static uint16_t st_live[AG_TRACKS];                  /* what the hands' chords are now (AGQ_STYLE) */
static uint8_t st_hold[AG_TRACKS];                   /* the track's chords ring on until the next one */
static int st_in;                                    /* what a loop's touch about to begin was (ag_loops.h) */
typedef struct { int8_t root, n, tone[6]; } st_tuned; /* what a track's strings are tuned to: a chord the hands played */
static st_tuned st_str[AG_TRACKS];

static int st_turn(int style) { static const int8_t T[8] = { 0, 1, -1, 2, -2, 3, -3, 0 }; return T[AGQ_TURN_OF(style)]; }

/* a colour on a chord's six tones (from the root: root, third, fifth, seventh, ninth, eleventh). *lv: how far it is
   stacked (1 a triad .. 4 an eleventh), which a colour that has a seventh in it raises */
static void st_colour(int col, int *T, int *lv)
{
  static const int8_t OF[AGQ_COLOURS][6] = {
    { 0 }, { 0 }, { 0, 4, 8, 10, 14, 18 }, { 0, 4, 7, 10, 14, 21 }, { 0, 5, 7, 10, 14, 21 }, { 0, 5, 7, 10, 14, 21 },
    { 0, 2, 7, 10, 14, 21 }, { 0 }, { 0, 3, 6, 9, 14, 17 } };
  int was[6], lv0 = *lv, same = 1;
  for (int k = 0; k < 6; k++) was[k] = T[k];
  if (col == AGQ_MORE) { if (*lv < 4) ++*lv; return; }
  if (col == AGQ_SWAP) {
    if (T[1] == 3 && T[2] == 6) T[2] = 7;            /* (a diminished one: minor) */
    else if (T[1] == 3) { T[1] = 4; T[2] = 7; if (T[4] == 13) T[4] = 14; T[5] = 18; }
    else { T[1] = 3; T[2] = 7; if (T[3] == 11) T[3] = 10; T[5] = 17; }
  } else for (int k = 0; k < 6; k++) T[k] = OF[col][k];
  if ((col == AGQ_DOM7 || col == AGQ_SUS7) && *lv < 2) *lv = 2;
  for (int k = 0; k < *lv + 2; k++) if (T[k] != was[k]) same = 0;
  if (same && *lv == lv0 && *lv < 4) ++*lv;          /* (it was that already: it goes one further, so that no way does nothing) */
}
static int st_add(const int *v, int n, int pc)       /* where a voice of that pitch class goes: near the top, next to nothing */
{
  int top = v[0], best = -1, bd = 999;
  for (int j = 1; j < n; j++) if (v[j] > top) top = v[j];
  for (int p = top - 9; p <= top + 13; p++) {
    int d = p - (top + 2), rub = 0;
    if (mod12(p - pc) != 0) continue;
    for (int j = 0; j < n; j++) { int e = p - v[j]; if (e >= -1 && e <= 1) rub = 1; }
    if (d < 0) d = -d;
    if (!rub && d < bd) { bd = d; best = p; }
  }
  return best;
}
static int st_sorted(int *v, int n)                  /* in order, no note twice -> how many */
{
  int k = 0;
  sort_i(v, n);
  for (int j = 0; j < n; j++) if (!k || v[j] != v[k - 1]) v[k++] = v[j];
  return k;
}
/* the notes of touch m's chord in that style, its extensions leaned in by so many -> how many (ascending, the bass with
   them); its tones for the screen into iv / *mo */
static int st_notes(const mtouch *m, int style, int lean, int *out, int *iv, int *mo)
{
  const int t = m->track, root = m->root, col = AGQ_COLOUR_OF(style), turn = st_turn(style), wide = AGQ_WIDE_OF(style);
  int T0[6], T[6], v[CH_MAX + 6], n = m->pl_n, deg, lv = m->pl_m == 2 ? 0 : m->pl_m - 2;
  for (int j = 0; j < n; j++) v[j] = m->pl[j];
  if (!col && !lean) {                               /* as it was struck */
    *mo = m->pl_m;
    for (int k = 0; k < m->pl_m; k++) iv[k] = m->pl_iv[k];
  } else {
    const int had = m->pl_m == 2 ? 5 : (1 << m->pl_m) - 1;   /* (bit k: it was struck with tone k; a fifth has no third) */
    chord_ivs(t, root, AGC_ELEVENTH, T0, &deg);
    if (m->pl_m == 2) T0[2] = m->pl_iv[1]; else for (int k = 0; k < m->pl_m; k++) T0[k] = m->pl_iv[k];
    for (int k = 0; k < 6; k++) T[k] = T0[k];
    if (lean && lv < 3) { lv += lean; if (lv > 3) lv = 3; }
    if (col) { if (lv < 1) lv = 1; st_colour(col, T, &lv); }
    *mo = lv + 2;
    for (int k = 0; k < *mo; k++) iv[k] = T[k];
    for (int j = 0; j < n; j++)                      /* each voice goes the short way to what its tone is now */
      for (int k = 0; k < 6; k++)
        if (had >> k & 1 && mod12(v[j] - root - T0[k]) == 0) {
          int d = mod12(T[k] - T0[k]);
          v[j] += d > 6 ? d - 12 : d;
          break;
        }
    n = st_sorted(v, n);
    for (int k = 1; k < *mo && n < 7; k++) {
      int there = 0;
      if (had >> k & 1) continue;
      for (int j = 0; j < n; j++) if (mod12(v[j] - root - T[k]) == 0) there = 1;
      if (there) continue;
      int p = st_add(v, n, root + T[k]);
      if (p >= 0) v[n++] = p;
    }
    n = st_sorted(v, n);
  }
  for (int i = 0; i < turn; i++) { v[0] += 12; n = st_sorted(v, n); }
  for (int i = 0; i > turn; i--) { v[n - 1] -= 12; n = st_sorted(v, n); }
  if (wide == 1 && n > 1) v[n - 2] -= 12;            /* the second voice from the top an octave down (a "drop 2") */
  if (wide >= 2) for (int j = 1; j < n; j += 2) v[j] += 12;   /* every other voice an octave up */
  for (int j = 0; j < n; j++) { while (v[j] < ST_LOW && v[j] < m->pl[0]) v[j] += 12; while (v[j] > 108) v[j] -= 12; }
  n = st_sorted(v, n);
  if (m->pl_bass) v[n++] = root - 12;
  for (int j = 0; j < n; j++) v[j] = clamp_note(v[j]);
  n = st_sorted(v, n);
  if (n > CH_MAX) n = CH_MAX;
  for (int j = 0; j < n; j++) out[j] = v[j];
  return n;
}
static int st_ok(int style) { return AGQ_COLOUR_OF(style) < AGQ_COLOURS && AGQ_WIDE_OF(style) <= 2 && AGQ_TURN_OF(style) <= 6; }
/* a chord begins: what it was struck as is kept, and its notes become its style's -> how many */
static int st_begin(int s, int src, int n, int *notes, int *iv, int *mm)
{
  mtouch *m = &MT[s];
  const int t = m->track;
  m->pl_n = (uint8_t)ch_prev_n[t]; m->pl_m = (uint8_t)*mm; m->pl_bass = agp_set.ch[t].bass != 0;
  for (int j = 0; j < m->pl_n; j++) m->pl[j] = (int8_t)ch_prev[t][j];
  for (int k = 0; k < *mm; k++) m->pl_iv[k] = (int8_t)iv[k];
  m->style = (uint16_t)(src != SRC_LOOP ? st_live[t] : st_ok(st_in) ? st_in : 0);
  m->lean = m->lean_to = 0; m->born = now;
  return m->style ? st_notes(m, m->style, 0, notes, iv, mm) : n;
}
static void st_tune(int s, const int *iv, int m)     /* the strings are the chord's, if a hand played it */
{
  const mtouch *q = &MT[s];
  st_tuned *u = &st_str[q->track];
  if (q->src == SRC_LOOP || m < 2) return;
  u->root = (int8_t)q->root; u->n = (int8_t)m;
  for (int k = 0; k < m; k++) u->tone[k] = (int8_t)iv[k];
}
static void st_arp(int s, const int *notes, int n)   /* the arp's notes of touch s become these: it plays on */
{
  const mtouch *m = &MT[s];
  atrack *a = &AT[m->track];
  int k = 0;
  for (int i = 0; i < a->n; i++) if (a->h[i].s != s || a->h[i].up) a->h[k++] = a->h[i];
  for (int j = 0; j < n && k < AH_N; j++) {
    aheld *h = &a->h[k++];
    h->note = (int8_t)notes[j]; h->s = (uint8_t)s; h->up = 0; h->ord = ++ah_ord; h->vel = m->vel;
  }
  a->n = k; agp_st.arp_held[m->track] = k;
}
/* touch s's chord becomes what its style and its leaning say; roll: its new voices one after the other */
static void st_apply(int s, int roll)
{
  mtouch *m = &MT[s];
  int nn[CH_MAX], iv[6], mo, n = st_notes(m, m->style, m->lean, nn, iv, &mo), keep = 0, come = 0;
  if (m->mode == MD_ARP) st_arp(s, nn, n);
  else {
    const int soon = (float)(now - m->born) < ST_ONSET * SR;
    for (int j = 0; j < m->n; j++) {                 /* what leaves */
      int at = -1;
      if (m->hole >> j & 1u) continue;
      for (int i = 0; i < n; i++) if (nn[i] == m->note[j]) at = i;
      if (at >= 0) { keep |= 1 << at; continue; }
      if (m->started >> j & 1u) ag_note_off(ch_id(s, j), 0.5f);
      m->started &= (uint8_t)~(1u << j); m->hole |= (uint8_t)(1u << j);
    }
    for (int i = 0; i < n; i++) {                    /* what comes */
      int j = 0;
      if (keep >> i & 1) continue;
      while (j < CH_MAX && j < m->n && !(m->hole >> j & 1u)) j++;
      if (j >= CH_MAX) break;
      if (j >= m->n) m->n = (uint8_t)(j + 1);
      m->hole &= (uint8_t)~(1u << j); m->plain |= (uint8_t)(1u << j);
      m->note[j] = (int8_t)nn[i]; m->nv[j] = soon ? m->vel : ST_SOFT * m->vel;
      m->wait[j] = roll && !soon ? (int32_t)((float)come * ST_ROLL * SR) : 0;
      come++;
      if (m->wait[j] <= 0) { chord_note(s, j); ex_all(ch_id(s, j), m); }
    }
    schord *L = &SL[m->track][0];                    /* (the next chord slides in from the notes there are now) */
    if (L->n && L->held && L->s == s) { L->n = (int8_t)n; for (int i = 0; i < n; i++) L->note[i] = (int8_t)nn[i]; }
  }
  chord_said(m->track, m->root, iv, mo, agp_st.ch_track == m->track && agp_st.ch_root == m->root ? agp_st.ch_deg : -1, m->pl_bass);
  st_tune(s, iv, mo);
}
static int st_is(const mtouch *m) { return m->pl_n > 0 && (m->mode == MD_CHORD || m->mode == MD_ARP); }
static void st_to(int s, int style)                  /* touch s's chord goes over to that style */
{
  mtouch *m = &MT[s];
  if (s < 0 || !st_is(m) || m->style == style || !st_ok(style)) return;
  const int roll = AGQ_COLOUR_OF(style) == AGQ_COLOUR_OF(m->style);
  m->style = (uint16_t)style;
  lr_style(s, style);                                /* (into the loop being laid) */
  st_apply(s, roll);
}
static void st_set(int t, int style)                 /* PE_STYLE: every chord the hands hold on track t, and the ones to come */
{
  t &= AG_TRACKS - 1;
  if (!st_ok(style)) return;
  st_live[t] = (uint16_t)style;
  for (int s = 0; s < AG_TOUCH; s++) if (CT[s].on && CT[s].src != SRC_LOOP && CT[s].src != SRC_DEMO && MT[s].track == t) st_to(s, style);
}
/* LEAN: pressing into a chord adds its seventh, pressing harder its ninth; easing off takes them away again. Not in the
   first 150 ms (a strike presses for a moment), and only when the finger stays there 25 ms. */
static void st_lean(void)
{
  for (int s = 0; s < AG_TOUCH; s++) {
    mtouch *m = &MT[s];
    int to = 0;
    if (!CT[s].on || !st_is(m)) continue;
    if (agp_set.ch[m->track].lean) {
      if ((float)(now - m->born) < 0.15f * SR) continue;
      to = m->press > 0.78f || (m->lean >= 2 && m->press > 0.70f) ? 2 : m->press > 0.58f || (m->lean >= 1 && m->press > 0.50f) ? 1 : 0;
    }
    if (to != m->lean_to) { m->lean_to = (uint8_t)to; m->lean_at = now; }
    if (to == m->lean || (float)(now - m->lean_at) < 0.025f * SR) continue;
    m->lean = (uint8_t)to;
    lr_lean(s, m->press);
    st_apply(s, 1);
  }
}
/* RING ON: a chord let go stays until another is struck on its track (two keys held together are one hand's) */
static int st_rings(int s) { return st_hold[CT[s].track & 3] && CT[s].src != SRC_LOOP && CT[s].src != SRC_DEMO && st_is(&MT[s]); }
static void st_quiet(int t)                          /* what rings on, on track t, lets go */
{
  for (int s = 0; s < AG_TOUCH; s++) if (CT[s].on && CT[s].sus && CT[s].track == t && !sustain && st_is(&MT[s])) ct_off(s, CT[s].lift);
}
static void st_struck(int t, int src, int cx)        /* a touch is about to begin on track t */
{
  if (!st_hold[t] || src == SRC_LOOP || src == SRC_DEMO || cx == 1) return;
  for (int s = 0; s < AG_TOUCH; s++) if (CT[s].on && !CT[s].sus && CT[s].track == t && CT[s].src != SRC_LOOP && CT[s].src != SRC_DEMO && st_is(&MT[s])) return;
  st_quiet(t);
}
static void st_holds(int t, int on)                  /* PE_RING */
{
  t &= AG_TRACKS - 1;
  st_hold[t] = on != 0;
  if (!on) st_quiet(t);
}
/* string i (0 the lowest) of the last chord a hand played on track t: its tones from an octave over its root; the key's
   own chord while there was none. -1: a kit */
static int st_string(int t, int i)
{
  const st_tuned *u = &st_str[t];
  int pcs = 0, root = u->root, p;
  if (is_kit(t)) return -1;
  if (u->n >= 2) for (int k = 0; k < u->n; k++) pcs |= 1 << mod12(u->tone[k]);
  else {
    int32_t r; uint32_t ivs; int m = agp_scr_chord(t, 0, 2, &r, &ivs);
    root = r;
    for (int k = 0; k < m; k++) pcs |= 1 << mod12(ivs_get(ivs, k));
  }
  if (!pcs) return -1;
  p = root + 12;
  while (p > 76) p -= 12;
  while (p < 60) p += 12;
  for (; p < 127; p++) if (pcs >> mod12(p - root) & 1 && i-- <= 0) break;
  return clamp_note(p);
}
static void st_reset(void)                           /* everything stops: what is set stays */
{
  for (int s = 0; s < AG_TOUCH; s++) { MT[s].pl_n = 0; MT[s].style = 0; }
}
