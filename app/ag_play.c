/* AFTERGLOW for the FM-1 – the player (see ag_play.h).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * An MPE pad gives a finger a MIDI channel: its glide is the channel's pitch bend, its pressure the channel pressure,
 * its slide controller 74, and how fast it left the note-off's velocity (or, when the pad does not say, how hard it
 * still pressed a moment before). The FM-1's keys play with their velocity and their pressure. A keyboard on MIDI
 * channel 1 plays with its wheels and its pedal. The rules for the pad's MIDI are FINGERPAINT's (the same author),
 * measured on Evan's Lightpad. Every touch goes through ag_mods.h, Studio's two note modules: Smart Chords (a note
 * becomes the key's chord on it) and the three-layer arp (the notes held, played on three Euclidean rhythms). No
 * hardware, no `double`, no maths library, no integer division. */
#include <stddef.h>
#include "ag_play.h"
void *memset(void *, int, size_t);                   /* (no C library is needed: a page builds it freestanding) */

agp_set_t agp_set;
agp_state_t agp_st;
const char *const AGP_KEY_NAME[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
const char *const AGP_SCALE_NAME[AGP_SCALES] = { "MAJOR", "MINOR", "DORIAN", "PHRYGIAN", "MIXOLYD", "HARM MIN", "PENTA MAJ", "PENTA MIN", "BLUES", "CHROMATIC",
  "LYDIAN", "LOCRIAN", "WHOLE TONE", "PENTA NEUT", "ARABIC A", "ARABIC B", "JAPANESE", "RYUKYU", "SPANISH 8" };
const uint8_t AGP_SCALE_MENU[AGP_SCALES] = { 0, 1, 2, 3, 10, 4, 11, 5, 6, 7, 13, 8, 12, 14, 15, 18, 16, 17, 9 };
static const uint8_t SC_N[AGP_SCALES] = { 7, 7, 7, 7, 7, 7, 5, 5, 6, 12, 7, 7, 6, 5, 8, 7, 5, 5, 8 };
static const uint8_t SC_IV[AGP_SCALES][12] = { { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 9, 10 }, { 0, 1, 3, 5, 7, 8, 10 },
  { 0, 2, 4, 5, 7, 9, 10 }, { 0, 2, 3, 5, 7, 8, 11 }, { 0, 2, 4, 7, 9 }, { 0, 3, 5, 7, 10 }, { 0, 3, 5, 6, 7, 10 }, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 },
  { 0, 2, 4, 6, 7, 9, 11 }, { 0, 1, 3, 5, 6, 8, 10 }, { 0, 2, 4, 6, 8, 10 }, { 0, 2, 5, 7, 10 }, { 0, 2, 3, 5, 6, 8, 9, 11 }, { 0, 2, 4, 5, 6, 8, 10 },
  { 0, 4, 6, 7, 11 }, { 0, 4, 5, 7, 11 }, { 0, 1, 3, 4, 5, 6, 8, 10 } };
int agp_scale_step(int scale, int d)
{
  int i = 0;
  while (i < AGP_SCALES - 1 && AGP_SCALE_MENU[i] != scale) i++;
  i += d;
  return AGP_SCALE_MENU[i < 0 ? 0 : i >= AGP_SCALES ? AGP_SCALES - 1 : i];
}

static float SR = 44100.0f;
static uint32_t now;                                 /* frames since the start; it goes round, only differences count */
static int sel;
static float bend_learned = 48.0f;

static float f_clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static void say(int code, int arg) { agp_st.say_arg = arg; agp_st.say = code; agp_st.say_n = agp_st.say_n + 1u; }
#ifdef AG_HUB
/* (AG_HUB, ADR-001 D3) live modulation: PE_MOD sets one destination's offset, -1..1 around its stored setting (0 is
   rest); FX Z is the existing press on top of z (ag_fx.h). PE_MOD_REST a rests one destination, 255 all. */
static void mod_set(int dest, int b)
{
  if (dest < 0 || dest >= AGM_N) return;
  if (b < 0) b = 0; else if (b > 65535) b = 65535;
  float off = (float)(b - 32768) * (1.0f / 32767.0f);
  if (off < -1.0f) off = -1.0f; else if (off > 1.0f) off = 1.0f;
  ag_mod[dest] = off;
  if (dest >= AGM_FX_Z && dest < AGM_FX_Z + AG_FX_SLOTS) ag_prm.fx[dest - AGM_FX_Z].press = off > 0.0f ? off : 0.0f;
  ag_mod_n++;
}
static void mod_rest(int a)
{
  if (a == 255) { for (int i = 0; i < AGM_N; i++) mod_set(i, 32768); }
  else mod_set(a, 32768);
}
#endif

/* ================================================================ the panel's events (main loop -> here) ========= */
#define PQN 128
static volatile uint32_t pq[PQN];
static volatile uint32_t pqw, pqr;
void agp_post(int ev, int a, int b)
{
  uint32_t w = pqw, used = w - pqr;
  if (used >= PQN || (ev == PE_KPRESS && used >= PQN / 2)) return;   /* (nearly full: a lean may be lost, a key never) */
  pq[w % PQN] = (uint32_t)(ev & 255) | (uint32_t)(a & 255) << 8 | (uint32_t)(b & 0xFFFF) << 16;
  pqw = w + 1u;
}

/* ================================================================ tracks ========================================== */
static int is_kit(int t) { return ag_sound_is_kit(ag_prm.tr[t & 3].sound); }
/* (AG_TWO) a track's two sounds: the fingers play the one that is up (agp_set.two), and a touch stays with the one it began in,
   its chord's later notes and its arp's too. is_kit asks of the first sound, as the loops do; up_kit of the one that is up */
#ifdef AG_TWO
static int tw_in = -1;                               /* a touch that begins now: in this one (-1: as it is up; a loop's: the first) */
static int tw_up(int t) { return tw_in >= 0 ? tw_in : agp_set.two[t & 3] != 0 && ag_two(t); }
static int tw_sound(int t, int two) { return two && ag_two(t) ? ag_prm.two[t & 3].sound : ag_prm.tr[t & 3].sound; }
#else
#define tw_up(t) 0
#define tw_sound(t, two) ag_prm.tr[t].sound
#define ag_note_two(on) ((void)0)
#endif
static int up_kit(int t) { return ag_sound_is_kit(tw_sound(t & 3, tw_up(t))); }
static void select_track(int t) { sel = t < 0 ? 0 : t >= AG_TRACKS ? AG_TRACKS - 1 : t; agp_st.sel = sel; }
static int oct_of(int t) { int o = agp_set.tr_oct[t & 3]; return o < -2 ? -2 : o > 2 ? 2 : o; }
static int clamp_note(int n) { return n < 0 ? 0 : n > 127 ? 127 : n; }

/* ================================================================ touches ========================================= */
/* A touch is one finger on the pad, one key of the FM-1 or one key of a keyboard. Each gets a slot; its note in the
   engine is the slot's id (slot + 1), so the engine can tell its notes apart. */
enum { SRC_KEYS = 1, SRC_KEYB, SRC_MPE, SRC_DEMO, SRC_LOOP,      /* (a loop's touch: channel = its track) */
       SRC_SCREEN };                                 /* (0.6) the pad's CHORDS screen: channel = the finger, key = the
                                                        string's note (a column's chord: SCR_CHORD) */
#define SCR_CHORD 0xFF
typedef struct { uint8_t on, src, ch, key, track, kit, sus; uint32_t age; float lift; } ctouch;
static ctouch CT[AG_TOUCH];
static uint32_t ct_age;
static int sustain;                                  /* the pedal down: what lets go rings on */
static uint32_t id_of(int s) { return (uint32_t)s + 1u; }
/* a touch's notes go through Smart Chords and the arp (ag_mods.h, below): as one note, a chord, or the arp's. cx (0.6,
   the CHORDS screen) says what it is whatever SEQ says: 0 as SEQ has it; 1 one note, no arp; 2..4 the note's triad,
   seventh or ninth */
static void tn_on(int s, int t, int note, float vel, int src, int cx);
static void tn_off(int s, float lift);
static void tn_bend(int s, float v);
static void tn_press(int s, float v);
static void tn_slide(int s, float v);
#ifdef AG_PRESS
static void tn_left(int s);
#endif
/* (0.4) the loops (ag_loops.h): a live touch laid into the loop being laid, as it begins, moves and ends */
static void lr_on(int s, int t, int note, float vel, int src, int cx);
static void lr_end(int s, float lift);
static void lr_expr(int s, int kd, float v);
#ifdef AG_QUADS
static int st_rings(int s);                          /* (ag_style.h) a chord let go stays until the next */
static void st_struck(int t, int src, int cx);
static int st_string(int t, int i);
#define RINGS(s) (sustain || st_rings(s))
#else
#define RINGS(s) sustain
#endif
static void lp_track_cut(int t);
#ifdef AG_LOOP_SLOTS
static void lp_renew(int t);
#endif
static void scr_reset(void);                         /* (0.6) the CHORDS screen's strings waiting: none */

static int ct_find(int src, int ch, int key)
{
  for (int i = 0; i < AG_TOUCH; i++) if (CT[i].on && CT[i].src == src && CT[i].ch == ch && CT[i].key == key) return i;
  return -1;
}
static void ct_off(int s, float lift)
{
  if (s < 0 || !CT[s].on) return;
  lr_end(s, lift);
  CT[s].on = 0; CT[s].sus = 0;
  tn_off(s, lift);
}
static void ct_let_go(int s, float lift)             /* a finger or a key lets go: under SUSTAIN the note rings on */
{
  if (s < 0 || !CT[s].on) return;
  if (RINGS(s)) {
    CT[s].sus = 1; CT[s].lift = lift;
#ifdef AG_PRESS
    tn_left(s);
#endif
    return;
  }
  ct_off(s, lift);
}
static void sustain_set(int on)
{
  sustain = on; agp_st.sustain = on;
  if (!on) for (int i = 0; i < AG_TOUCH; i++) if (CT[i].on && CT[i].sus && !RINGS(i)) ct_off(i, CT[i].lift);
}
static int ct_on_cx(int src, int ch, int key, int note, int track, float vel, int cx)   /* key: who it is; note: what it plays */
{
#ifdef AG_TWO
  const int tw_was = tw_in;
  if (src == SRC_LOOP && tw_in < 0) tw_in = 0;
#endif
#ifdef AG_QUADS
  st_struck(track & 3, src, cx);
#endif
  int s = ct_find(src, ch, key);
  if (s < 0) {
    for (int i = 0; i < AG_TOUCH && s < 0; i++) if (!CT[i].on) s = i;
    if (s < 0) { uint32_t old = 0; s = 0; for (int i = 0; i < AG_TOUCH; i++) if (ct_age - CT[i].age > old) { old = ct_age - CT[i].age; s = i; } }
  }
  if (CT[s].on) { lr_end(s, 0.5f); tn_off(s, 0.5f); }   /* (the same finger again, or the oldest touch given up) */
  ctouch *t = &CT[s];
  t->on = 1; t->sus = 0; t->src = (uint8_t)src; t->ch = (uint8_t)ch; t->key = (uint8_t)key; t->track = (uint8_t)track;
  t->kit = (uint8_t)up_kit(track); t->age = ++ct_age;
  tn_on(s, track, clamp_note(note), f_clamp(vel, 0.01f, 1.0f), src, cx);
#ifdef AG_TWO
  tw_in = tw_was;
#endif
  lr_on(s, track, clamp_note(note), f_clamp(vel, 0.01f, 1.0f), src, cx);
  agp_st.notes_n = agp_st.notes_n + 1u;
  return s;
}
static int ct_on(int src, int ch, int key, int note, int track, float vel) { return ct_on_cx(src, ch, key, note, track, vel, 0); }

/* ---- the FM-1's keys: chromatic from F3, a kit from its first drum ------------------------------------------------ */
int agp_key_note(int k)
{
  int n = up_kit(sel) ? 36 + k : 53 + k + 12 * agp_set.octave + 12 * oct_of(sel);
  return clamp_note(n);
}
static void key_event(int k, int vel)
{
  if (k < 0 || k >= AGP_KEYS) return;
  if (!vel) { ct_let_go(ct_find(SRC_KEYS, 0, k), 0.5f); return; }
  float v = (float)vel * (1.0f / 127.0f);
  ct_on(SRC_KEYS, 0, k, agp_key_note(k), sel, v);
  agp_st.tm[TM_STRIKE] = v;
}
static void key_press(int k, int p)                  /* a held key leans in: it swells, brightens, a drum rolls */
{
  int s = ct_find(SRC_KEYS, 0, k);
  if (s < 0 || !agp_set.key_press) return;
  float x = (float)p * (1.0f / 127.0f);
  tn_press(s, x);
  agp_st.tm[TM_PRESS] = x;
}

/* ---- a keyboard on MIDI (channel 1 in AUTO, or every channel with MPE off): its wheels move every note it holds ---- */
static float kb_bend, kb_press, kb_slide;
static void keyb_note(int ch, int note, int down, float vel)
{
  if (!down) { ct_let_go(ct_find(SRC_KEYB, ch, note), 0.5f); return; }
  int s = ct_on(SRC_KEYB, ch, note, up_kit(sel) ? note : note + 12 * oct_of(sel), sel, vel);
  if (kb_bend != 0) tn_bend(s, kb_bend);
  if (kb_press > 0) tn_press(s, kb_press);
  if (kb_slide != 0) tn_slide(s, kb_slide);
  agp_st.tm[TM_STRIKE] = vel;
}
static void keyb_expr(int k, float v)                /* 0 bend (semitones), 1 press, 2 slide */
{
  if (k == 0) kb_bend = v; else if (k == 1) kb_press = v; else kb_slide = v;
  for (int s = 0; s < AG_TOUCH; s++) {
    if (!CT[s].on || CT[s].sus || CT[s].src != SRC_KEYB) continue;
    if (k == 0) tn_bend(s, v); else if (k == 1) tn_press(s, v); else tn_slide(s, v);
  }
}

/* ---- the pad (MPE: a channel a finger) ----------------------------------------------------------------------------- */
typedef struct { float bend, press; int cc74, origin; uint8_t fb, fp, fs, rpn_m, rpn_l, rpn_on; int nheld; float ph[8]; uint32_t pt[8]; int pn; } mchan;
static mchan MC[16];
static int fingers;
static float bend_range(void)
{
  static const float ST[5] = { 2.0f, 12.0f, 24.0f, 48.0f, 96.0f };
  int b = agp_set.bend;
  return b >= 1 && b <= 5 ? ST[b - 1] : bend_learned;
}
static int surf_pad(int note);
/* slide: from where the finger landed (the pad set up to measure from the touch: 64 where it landed, about a pad away
   is all the way, 56 steps; a pad that sends where the finger is on its whole surface: about 25 steps a pad, 36 is all
   the way), or from the middle of the pad */
static float slide_of(const mchan *m)
{
  float s = agp_set.slide_abs ? (float)(m->cc74 - 64) * (1.0f / 63.0f) : m->origin < 0 ? 0.0f
          : (float)(m->cc74 - m->origin) * (agp_set.slide_rel ? 1.0f / 56.0f : 1.0f / 36.0f);
  return s > 1 ? 1 : s < -1 ? -1 : s;
}
static void surf_note(int ch, int note, int down, float vel)
{
  mchan *m = &MC[ch];
  float *tm = (float *)agp_st.tm;
  if (down) {
    agp_st.mpe_seen |= 1u << ch;
    if (ct_find(SRC_MPE, ch, note) < 0) { m->nheld++; fingers++; }
    m->origin = m->fs ? m->cc74 : -1;
    tm[TM_STRIKE] = vel; tm[TM_PRESS] = m->fp ? m->press : 0; tm[TM_GLIDE] = m->fb ? m->bend : 0; tm[TM_SLIDE] = slide_of(m);
    int play = up_kit(sel) ? 36 + surf_pad(note) : note + 12 * oct_of(sel);   /* a kit: the pad's corner is its first drum */
    int s = ct_on(SRC_MPE, ch, note, play, sel, vel);
    if (m->fb) tn_bend(s, m->bend);
    if (m->fp) tn_press(s, m->press);
    if (m->fs) tn_slide(s, slide_of(m));
    return;
  }
  /* LIFT: how fast the finger left. A pad that does not say (a note off without its speed) is read from the pressure:
     how hard the finger still pressed a moment (60 ms) before it left. A finger that leaves slowly has let go by then. */
  float lift = vel > 0.001f ? vel : 0.5f;
  if (vel <= 0.001f && m->pn > 0) {
    uint32_t back = (uint32_t)(int32_t)(SR * 0.06f);
    float ref = -1;
    for (int k = 0; k < 8 && k < m->pn; k++) { int i = (m->pn - 1 - k) & 7; ref = m->ph[i]; if (now - m->pt[i] >= back) break; }
    if (ref >= 0) lift = f_clamp(0.2f + 1.5f * ref, 0.0f, 1.0f);
  }
  int s = ct_find(SRC_MPE, ch, note);
  tm[TM_LIFT] = lift; tm[TM_PRESS] = 0;
  ct_let_go(s, lift);
  if (s >= 0) { if (m->nheld > 0) m->nheld--; if (fingers > 0) fingers--; }
  if (!m->nheld) { m->fb = m->fp = m->fs = 0; m->bend = 0; m->press = 0; m->pn = 0; }   /* what the channel said belongs to that finger only */
}
static void surf_expr(int ch, int k, float v)        /* k: 0 glide (semitones), 1 press 0..1, 2 slide -1..1 */
{
  if (MC[ch].nheld > 0) agp_st.tm[k == 0 ? TM_GLIDE : k == 1 ? TM_PRESS : TM_SLIDE] = v;
  for (int s = 0; s < AG_TOUCH; s++) {
    if (!CT[s].on || CT[s].sus || CT[s].src != SRC_MPE || CT[s].ch != ch) continue;
    if (k == 0) tn_bend(s, v); else if (k == 1) tn_press(s, v); else tn_slide(s, v);
  }
}
/* nothing may hang when a controller says "all notes off" or the pad goes away */
static void surface_reset(void)
{
  for (int c = 0; c < 16; c++) { MC[c].nheld = 0; MC[c].pn = 0; MC[c].fb = MC[c].fp = MC[c].fs = 0; }
  fingers = 0;
}
static void demo_stop(void);
static void mods_reset(void);
static void mods_track_off(int t);
static int tn_two(int s);                             /* (AG_TWO) touch s plays its track's second sound */
static void release_all(int hard)
{
  demo_stop();
  ag_all_off(hard);
  mods_reset();
  for (int i = 0; i < AG_TOUCH; i++) { if (CT[i].on) lr_end(i, 0.5f); CT[i].on = CT[i].sus = 0; }
  for (int t = 0; t < AG_TRACKS; t++) lp_track_cut(t);
#ifdef AG_TWO
  for (int t = 0; t < AG_TRACKS; t++) lp_track_cut(t | 4);
#endif
  sustain_set(0);
  surface_reset();
  scr_reset();
  kb_bend = kb_press = kb_slide = 0;
}
static void link_lost(void)                          /* (the pad's and the keyboard's touches: not the keys', a loop's) */
{
  for (int i = 0; i < AG_TOUCH; i++) if (CT[i].on && (CT[i].src == SRC_MPE || CT[i].src == SRC_KEYB || CT[i].src == SRC_SCREEN)) ct_off(i, 0.5f);
  scr_reset();
  surface_reset();
  kb_bend = kb_press = kb_slide = 0;
}
static void track_off(int t)                          /* its sound changed: what it holds lets go, and the slots are free */
{
#ifdef AG_TWO
  if (t & 4) {                                       /* (t | 4: its second sound changed; the first one's notes play on, a loop's too) */
    lp_renew(t);
    for (int i = 0; i < AG_TOUCH; i++) if (CT[i].on && CT[i].track == (t & 3) && tn_two(i)) { lr_end(i, 0.5f); CT[i].on = CT[i].sus = 0; }
    lp_track_cut(t);
    mods_track_off(t);
    ag_track_off(t);
    return;
  }
#endif
#ifdef AG_LOOP_SLOTS
  lp_renew(t);
#endif
  for (int i = 0; i < AG_TOUCH; i++) if (CT[i].on && CT[i].track == (t & 3) && !tn_two(i)) { lr_end(i, 0.5f); CT[i].on = CT[i].sus = 0; }
  lp_track_cut(t);
  mods_track_off(t);
  ag_track_off(t);
}

/* ---- MIDI ---------------------------------------------------------------------------------------------------------- */
static int from_pad;                                 /* (agp_midi_pad: this message came from the linked pad) */
static int is_surface(int ch) { int m = agp_set.mpe; return from_pad || m == 1 ? 1 : m == 2 ? 0 : ch >= 1; }
/* Everything the linked pad sends is a finger, whatever its channel: a Lightpad left in single-channel mode by another
   app sends every finger on channel 1, and that must still glide, press and slide. AFTERGLOW asks it for MPE anyway. */
void agp_midi_pad(int status, int d1, int d2) { from_pad = 1; agp_midi(status, d1, d2); from_pad = 0; }
void agp_midi(int status, int d1, int d2)
{
  int st = status & 0xF0, ch = status & 15;
  if (st < 0x80 || st == 0xF0) return;
  d1 &= 127; d2 &= 127;
  mchan *m = &MC[ch];
  agp_st.midi_n = agp_st.midi_n + 1u;
  if (is_surface(ch)) agp_st.surf_n = agp_st.surf_n + 1u;
  if (st == 0x90 || st == 0x80) {
    int down = st == 0x90 && d2 > 0;
    float vel = (float)d2 * (1.0f / 127.0f);
    if (is_surface(ch)) surf_note(ch, d1, down, down ? vel : st == 0x80 ? vel : 0.0f);
    else keyb_note(ch, d1, down, vel);
    agp_st.fingers = fingers;
    return;
  }
  if (st == 0xB0) {
    /* 123 ALL NOTES OFF lets the held notes go; 120 ALL SOUND OFF silences them at once */
    if (d1 == 120 || d1 == 123) { release_all(d1 == 120); agp_st.fingers = 0; return; }
    if (d1 == 101) { m->rpn_m = (uint8_t)d2; m->rpn_on = 1; return; }
    if (d1 == 100) { m->rpn_l = (uint8_t)d2; m->rpn_on = 1; return; }
    if (d1 == 98 || d1 == 99) { m->rpn_on = 0; return; }      /* an NRPN: the CC 6 after it is not the bend range */
    if (d1 == 6 && m->rpn_on && m->rpn_m == 0 && m->rpn_l == 0) {     /* the pad says how far its glide reaches (on its fingers' channels) */
      if (ch >= 1 && d2 >= 1 && d2 <= 96) bend_learned = (float)d2;
      return;
    }
    if (d1 == 64) { int on = d2 >= 64; if (on != sustain) { sustain_set(on); say(SAY_SUSTAIN, on); } return; }   /* a sustain pedal */
    if (d1 == 102) return;                               /* (the Lightpad's side button: the app reads it from the pad itself) */
  }
  if (!is_surface(ch)) {                             /* a keyboard's wheels: for every note it holds */
    if (st == 0xE0) keyb_expr(0, (float)((d1 | (d2 << 7)) - 8192) * (2.0f / 8192.0f));
    else if (st == 0xB0 && d1 == 1) keyb_expr(2, (float)d2 * (1.0f / 127.0f));
    else if (st == 0xD0) keyb_expr(1, (float)d1 * (1.0f / 127.0f));
    return;
  }
  if (st == 0xE0) { m->bend = (float)((d1 | (d2 << 7)) - 8192) * (1.0f / 8192.0f) * bend_range(); m->fb = 1; surf_expr(ch, 0, m->bend); }
  else if (st == 0xD0) { m->press = (float)d1 * (1.0f / 127.0f); m->fp = 1; m->ph[m->pn & 7] = m->press; m->pt[m->pn & 7] = now; m->pn++; surf_expr(ch, 1, m->press); }
  else if (st == 0xA0) { int s = ct_find(SRC_MPE, ch, d1); if (s >= 0) tn_press(s, (float)d2 * (1.0f / 127.0f)); }
  else if (st == 0xB0 && d1 == 74) {
    m->cc74 = d2; m->fs = 1;
    if (m->nheld > 0 && m->origin < 0) m->origin = d2;
    surf_expr(ch, 2, slide_of(m));
  }
}

/* ---- (0.6) the pad's CHORDS screen: a finger on a column plays its chord, on the strip a string at a time --------- */
/* A string waits for its turn: the strings one report of the pad crossed are spread over the time the finger took
   (PE_SCR_GAP), each starting where it falls in its block. A finger's let-go waits for its strings still to come. */
#define SCR_STRINGS 6                                /* strings a finger keeps sounding: past it, its oldest lets go */
#define SCR_WAIT 24                                  /* strings (and let-gos) waiting */
typedef struct { int32_t at; uint8_t id, note, off, t; float v; } swait;   /* at: frames from this block's start; off: a
                                                        let-go (v its speed), else a string on track t (v its strike) */
static swait SW[SCR_WAIT];
static int sw_n;
static int32_t sw_gap[16], sw_last[16];              /* a finger's strings: frames apart; its last one's start (frames
                                                        from this block's start; long past: well under 0) */
static void scr_string(int id, int t, int note, float vel)
{
  int n = 0, old = -1; uint32_t oa = 0;
  for (int s = 0; s < AG_TOUCH; s++) {
    const ctouch *c = &CT[s];
    if (!c->on || c->sus || c->src != SRC_SCREEN || c->ch != id || c->key == SCR_CHORD || c->key == note) continue;
    n++;
    if (old < 0 || ct_age - c->age > oa) { oa = ct_age - c->age; old = s; }
  }
  if (n >= SCR_STRINGS) ct_let_go(old, 0.5f);
  ct_on_cx(SRC_SCREEN, id, note, note, t, vel, 1);
  agp_st.tm[TM_STRIKE] = vel;
}
static void scr_let_go(int id, float lift)
{
  for (int s = 0; s < AG_TOUCH; s++) if (CT[s].on && !CT[s].sus && CT[s].src == SRC_SCREEN && CT[s].ch == id) ct_let_go(s, lift);
  agp_st.tm[TM_LIFT] = lift; agp_st.tm[TM_PRESS] = 0;
}
static void sw_add(int id, int t, int note, int off, float v)
{
  int32_t at = sw_last[id] + sw_gap[id];
  if (at < 0) at = 0;
  if (sw_n >= SCR_WAIT) {                            /* (full: the first waiting goes now) */
    swait w0 = SW[0];
    for (int i = 1; i < sw_n; i++) SW[i - 1] = SW[i];
    sw_n--;
    if (w0.off) scr_let_go(w0.id, w0.v); else scr_string(w0.id, w0.t, w0.note, w0.v);
  }
  swait *w = &SW[sw_n++];
  w->at = at; w->id = (uint8_t)id; w->note = (uint8_t)note; w->off = (uint8_t)off; w->t = (uint8_t)t; w->v = v;
  if (!off) sw_last[id] = at;
}
static void sw_flush(int id)                         /* finger id's strings and let-go waiting: now, in turn */
{
  int k = 0;
  for (int i = 0; i < sw_n; i++) {
    swait w = SW[i];
    if (w.id != id) { SW[k++] = w; continue; }
    if (w.off) scr_let_go(w.id, w.v); else scr_string(w.id, w.t, w.note, w.v);
  }
  sw_n = k;
  sw_last[id] = -0x40000000;
}
static void scr_new(int id)
{
  for (int i = 0; i < sw_n; i++) if (SW[i].id == id && SW[i].off) { sw_flush(id); break; }   /* (a new touch: the last
                                                        one under this finger is over, its strings and let-go first) */
}
static void scr_on(int id, int cx, int note, float vel)
{
  scr_new(id);
  if (cx == 1) { sw_add(id, sel, note, 0, vel); return; }
  ct_on_cx(SRC_SCREEN, id, SCR_CHORD, note, sel, vel, cx);
  agp_st.tm[TM_STRIKE] = vel;
}
static void scr_expr(int id, float press, float slide)
{
  for (int s = 0; s < AG_TOUCH; s++) {
    if (!CT[s].on || CT[s].sus || CT[s].src != SRC_SCREEN || CT[s].ch != id) continue;
    tn_press(s, press);
    if (CT[s].key == SCR_CHORD) tn_slide(s, slide);
  }
  agp_st.tm[TM_PRESS] = press;
}
static void scr_off(int id, float lift)
{
  int waiting = 0;
  for (int i = 0; i < sw_n; i++) if (SW[i].id == id && !SW[i].off) waiting = 1;
  if (waiting) sw_add(id, sel, 0, 1, lift);               /* (after its strings still to come) */
  else scr_let_go(id, lift);
  sw_gap[id] = 0;
}
static void scr_block(int frames)                    /* the strings and let-gos due in this block, where they fall */
{
  int k = 0;
  for (int i = 0; i < sw_n; i++) {
    swait w = SW[i];
    if (w.at < frames) {
      ag_note_delay(w.at);
      if (w.off) scr_let_go(w.id, w.v); else scr_string(w.id, w.t, w.note, w.v);
      ag_note_delay(0);
    } else { w.at -= frames; SW[k++] = w; }
  }
  sw_n = k;
  for (int i = 0; i < 16; i++) if (sw_last[i] > -0x40000000) sw_last[i] -= frames;
}
static void scr_reset(void) { sw_n = 0; for (int i = 0; i < 16; i++) { sw_last[i] = -0x40000000; sw_gap[i] = 0; } }

/* ================================================================ the pad's grid =================================== */
/* As the pad lays it out: a melodic track on the 5 x 5, from the key's C3 up, five pads a row; every pad the next
   semitone (rows a fourth apart, NOISE's way), or with "scale only" the next note of the scale. A kit on the 4 x 4:
   sixteen drums from C1 (36), the first in the bottom left corner. */
enum { LY_KEY, LY_ALL, LY_4 };
static int layout(void) { return up_kit(sel) ? LY_4 : agp_set.pad_notes ? LY_KEY : LY_ALL; }
void agp_pad_wants(int32_t *grid, int32_t *hide, int32_t *key, int32_t *oct)
{
  int ly = layout();
  *grid = ly == LY_4 ? 4 : 5; *hide = ly == LY_KEY;
  *key = ly == LY_4 ? 0 : agp_set.key; *oct = ly == LY_4 ? 0 : agp_set.grid_oct;
}
int agp_grid_n(void) { return layout() == LY_4 ? 4 : 5; }
#ifdef AG_PCM
void agp_view(int track) { select_track(track); }
#endif
static int sc_id(void) { int sc = agp_set.scale; return sc < 0 || sc >= AGP_SCALES ? AGP_CHROMATIC : sc; }
static int lay_scale(void) { return layout() == LY_KEY ? sc_id() : AGP_CHROMATIC; }   /* the scale the pads are laid out in */
static int key_base(void) { return layout() == LY_4 ? 36 : 48 + 12 * agp_set.grid_oct + agp_set.key; }
static float deg_to_pitch(float d)                   /* a place on the grid, in pads from the bottom left one -> a pitch */
{
  int sc = lay_scale(), N = SC_N[sc], D = (int)d;
  if ((float)D > d) D--;
  float fr = d - (float)D;
  int o = (int)((float)(D + 120 * N) / (float)N + 0.0001f) - 120, i = D - o * N;   /* (no integer divide) */
  if (i < 0) { i += N; o--; }
  if (i >= N) { i -= N; o++; }
  int a = SC_IV[sc][i], b = i + 1 < N ? SC_IV[sc][i + 1] : 12;
  return (float)(key_base() + 12 * o + a) + fr * (float)(b - a);
}
static float pitch_to_deg(float p)
{
  int sc = lay_scale(), N = SC_N[sc];
  float r = p - (float)key_base();
  int o = (int)(r * (1.0f / 12.0f)); if ((float)o * 12.0f > r) o--;
  r -= 12.0f * (float)o;
  int i = N - 1; while (i > 0 && (float)SC_IV[sc][i] > r) i--;
  int a = SC_IV[sc][i], b = i + 1 < N ? SC_IV[sc][i + 1] : 12;
  return (float)(o * N + i) + (r - (float)a) / (float)(b - a);
}
static int mod12(int r)                              /* r within an octave, for r > -240 (through a float: no integer divide) */
{
  int o = (int)((float)(r + 240) * (1.0f / 12.0f) + 0.01f) - 20;
  return r - 12 * o;
}
int agp_in_scale(int note)
{
  int sc = sc_id(), r = mod12(note - agp_set.key);
  for (int i = 0; i < SC_N[sc]; i++) if (SC_IV[sc][i] == r) return 1;
  return 0;
}
int agp_is_root(int note) { return mod12(note - agp_set.key) == 0; }
int agp_grid_note(int track, int col, int row)
{
  int g = agp_grid_n();
  int n = up_kit(track) ? 36 + col + row * g : (int)(deg_to_pitch((float)(col + row * g)) + 0.5f);
  return clamp_note(n);
}
void agp_note_pos(int track, int note, float pitch, float *u, float *v)   /* where a sounding note sits on the grid, and where its glide took it */
{
  int g = agp_grid_n();
  if (up_kit(track)) {
    int rel = (note - 36) & 15;
    if (rel >= g * g) rel &= g * g - 1;
    int ry = rel >> 2, rx = rel & 3;
    *u = (float)rx + 0.5f + pitch - (float)note; *v = (float)ry + 0.5f;
    return;
  }
  float oct = 12.0f * (float)oct_of(track);
  float dn = pitch_to_deg((float)note - oct), dp = pitch_to_deg(pitch - oct);
  int N = SC_N[lay_scale()], D = (int)(dn + 0.5f); if ((float)D > dn + 0.5f) D--;
  float x = dp - (float)D;
  while (D < 0) D += N;
  while (D >= g * g) D -= N;
  if (D < 0) D = 0;
  int row = (int)((float)D * 0.2f + 0.0001f);
  *u = (float)(D - row * 5) + 0.5f + x; *v = (float)row + 0.5f;
}
static int surf_pad(int note)                        /* which of the pad's squares plays this note (0 = the bottom left one) */
{
  float d = pitch_to_deg((float)note);
  int i = (int)(d + (d < 0 ? -0.5f : 0.5f)), g = agp_grid_n();
  if (i < 0 || i >= g * g) i = (note - 36) & 15;
  return i;
}

/* ================================================================ the phrase (PLAY) ================================ */
/* What a sound is, heard without a pad: the selected track plays a phrase of its kind, two bars of eighths at the
   tempo, in the key and the scale, round and round until PLAY again. Chords from the scale's degrees I vi IV V; a
   pad swells under its press; a kit plays a beat. */
typedef struct { int8_t deg, len; uint8_t vel; } dnote;
static int demo_on, demo_step, demo_left[8], demo_t, demo_track;
static float demo_press[8];
static int deg_note(int d, int base)                  /* a degree of the scale (0 = the root) from base */
{
  int sc = sc_id(), N = SC_N[sc];
  int o = (int)((float)(d + 40 * N) / (float)N + 0.0001f) - 40, i = d - o * N;
  if (i < 0) { i += N; o--; }
  if (i >= N) { i -= N; o++; }
  return base + 12 * o + SC_IV[sc][i];
}
static void demo_play(int k, int note, int len, float vel, int track)
{
  if (k < 0 || k >= 8) return;
  if (demo_left[k] > 0) ct_let_go(ct_find(SRC_DEMO, 0, k), 0.5f);
  ct_on(SRC_DEMO, 0, k, note, track, vel);
  demo_left[k] = len; demo_press[k] = 0;
}
static void demo_go(void) { demo_on = 1; demo_step = 0; demo_t = 0; agp_st.demo = 1; }
static void demo_stop(void)
{
  for (int k = 0; k < 8; k++) if (demo_left[k] > 0) { ct_off(ct_find(SRC_DEMO, 0, k), 0.5f); demo_left[k] = 0; }
  demo_on = 0; agp_st.demo = 0;
}
static void demo_tick(void)                          /* an eighth: the notes that end, then the step's notes */
{
  static const int8_t ROOT[4] = { 0, 5, 3, 4 };      /* I vi IV V */
  static const int8_t LEAD[16] = { 7, 6, 4, 2, 4, 5, 4, 2, 0, 1, 2, 4, 2, 1, 0, -1 };
  int t = sel, cat = ag_sound_cat(ag_prm.tr[t].sound), st = demo_step & 15, ch = st >> 2, r = ROOT[ch];
  int base = 60 + agp_set.key + 12 * oct_of(t);
  for (int k = 0; k < 8; k++) if (demo_left[k] > 0 && --demo_left[k] == 0) ct_let_go(ct_find(SRC_DEMO, 0, k), 0.5f);
  demo_track = t;
  if (is_kit(t)) {
    if (st == 0 || st == 8 || st == 10) demo_play(0, 36, 1, st == 10 ? 0.55f : 0.8f, t);
    if (st == 4 || st == 12) demo_play(1, 38, 1, 0.75f, t);
    if (st == 12) demo_play(2, 39, 1, 0.5f, t);
    if (st == 14) demo_play(3, 46, 2, 0.5f, t);
    else if (!(st & 1)) demo_play(4, 42, 1, st & 2 ? 0.35f : 0.5f, t);
    if (st == 15) demo_play(5, 40, 1, 0.45f, t);
  } else if (cat == CAT_BASS) {
    if ((st & 3) == 0) demo_play(0, deg_note(r, base - 12), 2, 0.75f, t);
    if ((st & 3) == 2) demo_play(1, deg_note(r + 7, base - 12), 1, 0.55f, t);
    if ((st & 3) == 3) demo_play(2, deg_note(r + 4, base - 12), 1, 0.6f, t);
  } else if (cat == CAT_LEAD) {
    demo_play(st & 1, deg_note(LEAD[st], base), 2, st & 1 ? 0.5f : 0.65f, t);   /* (each overlaps the next: legato) */
  } else if (cat == CAT_PAD || cat == CAT_FX) {
    int bar = st >> 3, rr = bar ? 3 : 0;
    if ((st & 7) == 0) {
      if (cat == CAT_FX) demo_play(0, deg_note(rr, base), 6, 0.6f, t);
      else for (int k = 0; k < 3; k++) demo_play(k, deg_note(rr + 2 * k, base), 8, 0.45f, t);
    }
    for (int k = 0; k < 3; k++)                      /* a swell: the press rises through the chord */
      if (demo_left[k] > 0) {
        int s = ct_find(SRC_DEMO, 0, k);
        demo_press[k] = (float)((st & 7) + 1) * 0.1f;
        if (s >= 0) tn_press(s, demo_press[k]);
      }
  } else if (cat == CAT_PLUCK) {
    static const int8_t ARP[4] = { 0, 2, 4, 7 };
    demo_play(st & 3, deg_note(r + ARP[st & 3], base), 2, (st & 3) == 0 ? 0.7f : 0.5f, t);
  } else {                                           /* keys: the chord, then its top note again */
    if ((st & 3) == 0) for (int k = 0; k < 3; k++) demo_play(k, deg_note(r + 2 * k, base), 3, 0.6f, t);
    if ((st & 3) == 3) demo_play(3, deg_note(r + 7, base), 1, 0.4f, t);
  }
  demo_step++;
}
static void demo_block(int frames)
{
  if (!demo_on) return;
  float tempo = ag_prm.tempo < 40.0f ? 40.0f : ag_prm.tempo > 240.0f ? 240.0f : ag_prm.tempo;
  int step = (int)(SR * 30.0f / tempo);              /* an eighth, in frames */
  demo_t -= frames;
  if (demo_t <= 0) { demo_t += step; if (demo_t <= 0) demo_t = step; demo_tick(); }
}

/* ================================================================ Smart Chords and the arp ========================= */
#include "ag_mods.h"

/* ================================================================ the loops (0.4) =================================== */
#include "ag_loops.h"
#ifdef AG_GROOVE
/* ================================================================ the groove (the iPad's) ========================== */
#include "ag_groove.h"
#endif

/* ================================================================ the module hub (AG_HUB) ========================== */
#ifdef AG_HUB
typedef struct { const glow_note *notes; int n, track, slot, bars, flags; } gw_t;
static gw_t gw[4];
static uint32_t gw_head, gw_tail;
/* a written loop, and its place among the player's events (PE_WRITE): an edit asked for before it is made before it */
int agp_loop_stage(const glow_note *notes, int n, int track, int slot, int bars, int flags)
{
  if (gw_tail - gw_head >= 4) return 0;
  gw_t *w = &gw[gw_tail & 3];
  w->notes = notes; w->n = n; w->track = track; w->slot = slot; w->bars = bars; w->flags = flags;
  gw_tail++;
  agp_post(PE_WRITE, 0, 0);
  return 1;
}
int agp_groove_notes(int bars, glow_note *out, int cap)
{
  if (bars < 1 || bars > 8 * AGL_MAX_BARS) return -1;
  if (cap < 0) return -1;
  int s_run = gv_run, s_fill = gv_fill, s_st = gv_st, s_bar = gv_bar, s_crash = gv_crash, s_fired = gv_fired, s_dpad = gv_dpad;
  int32_t s_su = gv_su; float s_dvel = gv_dvel; uint32_t s_n = gv_n;
  uint8_t s_turn[AGR_N];
  for (int r = 0; r < AGR_N; r++) s_turn[r] = gv_turn[r];
  gvoff s_go[GV_OFFS];
  for (int i = 0; i < GV_OFFS; i++) { s_go[i] = GVO[i]; GVO[i].id = 0; }
  int32_t s_pr = agp_st.gv_run, s_ps = agp_st.gv_step, s_pb = agp_st.gv_bar, s_pf = agp_st.gv_fill;
  uint32_t s_hits = agp_st.gv_hits;
  gv_cap = 1; gv_cap_out = out; gv_cap_max = out ? cap : 0; gv_cap_n = 0;
  gv_top(); gv_n = 0; gv_run = 1; gv_fill = 0; gv_crash = 0;
  gv_block(bars * U_BAR, 0.0f);
  int n = gv_cap_n;
  gv_cap = 0;
  gv_run = s_run; gv_fill = s_fill; gv_st = s_st; gv_bar = s_bar; gv_crash = s_crash; gv_fired = s_fired; gv_dpad = s_dpad;
  gv_su = s_su; gv_dvel = s_dvel; gv_n = s_n;
  for (int r = 0; r < AGR_N; r++) gv_turn[r] = s_turn[r];
  for (int i = 0; i < GV_OFFS; i++) GVO[i] = s_go[i];
  agp_st.gv_run = s_pr; agp_st.gv_step = s_ps; agp_st.gv_bar = s_pb; agp_st.gv_fill = s_pf; agp_st.gv_hits = s_hits;
  gv_cap_out = 0;
  if (!out) return n;                                 /* (how many there are: out = 0, cap = 0) */
  if (n > cap) return -2;
  return n;
}
#endif

/* ================================================================ the block ========================================= */
void agp_init(float sr)
{
  SR = sr > 8000.0f ? sr : 44100.0f;
  select_track(0);
  mods_init();
  lp_init();
  scr_reset();
#ifdef AG_GROOVE
  gv_init();
#endif
#ifdef AG_HUB
  gw_head = gw_tail = 0;
#endif
  agp_st.bend_st = (int32_t)bend_learned;
}
#ifdef AG_HOST_SLOTS
static void song_said(void)                          /* where the song is, for the instruments of the host's */
{
  int scale = 0, root = 0, chord = 0, held = 0;
  for (int i = 0; i < 12; i++) if (agp_in_scale(agp_set.key + i)) scale |= 1 << i;
  for (int s = 0; s < AG_TOUCH; s++) held |= st_is(&MT[s]);
  if (agp_st.ch_root >= 0) {                         /* (an arp that is latched plays its chord with no finger there) */
    if (!held) held = (agp_st.arp_run >> agp_st.ch_track & 1u) && agp_set.ch[agp_st.ch_track & 3].on;
    if (held) { root = mod12(agp_st.ch_root); chord = 1; for (int i = 0; i < agp_st.ch_m && i < 6; i++) chord |= 1 << mod12((int)(agp_st.ch_ivs >> 5 * i & 31u)); }
  }
  const int run = tp_run && tp_cin <= 0;
  ag_host_song(run, run ? (float)tp_pos * (1.0f / (float)U_BEAT) : 0.0f, mod12(agp_set.key), scale, root, chord);
}
#endif
void agp_block(int frames)
{
  now += (uint32_t)frames;
  agp_st.bend_st = (int32_t)bend_range();
  lp_advance();                                      /* the loops' clock: by the block before */
  uint32_t w = pqw;
  for (uint32_t k = pqr; k != w; k++) {
    uint32_t e = pq[k % PQN];
    int ev = (int)(e & 255u), a = (int)((e >> 8) & 255u), b = (int)((e >> 16) & 0xFFFFu);
    if (ev == PE_KEY) key_event(a, b);
    else if (ev == PE_KPRESS) key_press(a, b);
    else if (ev == PE_SELECT) select_track(a);
    else if (ev == PE_LINK_LOST) { link_lost(); agp_st.fingers = 0; }
    else if (ev == PE_SIDE) { select_track((sel + 1) & (AG_TRACKS - 1)); say(SAY_SIDE, sel); }
    else if (ev == PE_SUSTAIN) { if ((a != 0) != sustain) { sustain_set(a != 0); say(SAY_SUSTAIN, a != 0); } }
    else if (ev == PE_TRACK_OFF) track_off(a);
    else if (ev == PE_PANIC) {
      if (tp_run || tp_cin) clock_stop();
      demo_stop(); release_all(1); ag_fx_off(1); agp_st.fingers = 0;
#ifdef AG_GROOVE
      gv_halt(); gv_fill_set(0); gv_crash = 0;
#endif
#ifdef AG_HUB
      mod_rest(255);
#endif
    }
#ifdef AG_GROOVE
    else if (ev == PE_GROOVE) gv_transport(a != 0);
    else if (ev == PE_FILL) gv_fill_set(a != 0);
#endif
#ifdef AG_HUB
    else if (ev == PE_MOD) mod_set(a, b);
    else if (ev == PE_MOD_REST) mod_rest(a);
    else if (ev == PE_WRITE) {
      if (gw_head != gw_tail) { const gw_t *l = &gw[gw_head++ & 3u]; lp_write_notes(l->track, l->slot, l->flags, l->bars, l->notes, l->n); }
    }
#endif
#ifdef AG_LOOP_SLOTS
    else if (ev == PE_REC) lp_rec_for(a, b);
#else
    else if (ev == PE_REC) lp_rec(a);
#endif
    else if (ev == PE_UNDO) lp_undo(a);
    else if (ev == PE_CLEAR) lp_clear(a, 0);
    else if (ev == PE_CLEAR_ALL) lp_clear_all();
    else if (ev == PE_TRANSPORT) lp_transport(a != 0);
#ifdef AG_LOOP_SLOTS
    else if (ev == PE_QUEUE) lp_queue(a, b);
    else if (ev == PE_QUEUE_SET) lp_queue_set(a);
    else if (ev == PE_KEEP) kp_keep(a, b);
    else if (ev == PE_CLEAR_SLOT) lp_clear_slot(a, b);
    else if (ev == PE_STEP) lp_step(a != 0);
    else if (ev == PE_STAY) lp_stay();
    else if (ev == PE_LOOPS) lp_ask(a, b);
#endif
#ifdef AG_PUNCH
    else if (ev == PE_PUNCH) ag_punch(a, b > 0, (float)(b - 1) * 0.001f);
#endif
#ifdef AG_QUADS
    else if (ev == PE_STYLE) st_set(a, b);
    else if (ev == PE_RING) st_holds(a, b != 0);
    else if (ev == PE_PLUCK) {
      const int n = st_string(a >> 4 & 3, b & 127);
      if (n >= 0) { scr_new(a & 15); sw_add(a & 15, a >> 4 & 3, n, 0, (float)((b >> 7) & 255) * (1.0f / 255.0f)); }
    }
#endif
    else if (ev == PE_BTN_REC) lp_btn_rec(a != 0, b != 0);
    else if (ev == PE_BTN_PLAY) lp_btn_play(a != 0, b != 0);
#ifdef AG_PUNCH
    else if (ev == PE_FX) ag_punch_fx(a, b != 0);
#else
    else if (ev == PE_FX) ag_fx_touch(a, b != 0, 0.0f);
#endif
    else if (ev == PE_SCR_ON) scr_on(a & 15, (a >> 4) & 7, b & 127, (float)((b >> 7) & 255) * (1.0f / 255.0f));
    else if (ev == PE_SCR_EXPR) scr_expr(a & 15, (float)(b & 255) * (1.0f / 255.0f), (float)(((b >> 8) & 255) - 128) * (1.0f / 127.0f));
    else if (ev == PE_SCR_OFF) scr_off(a & 15, (float)(b & 255) * (1.0f / 255.0f));
    else if (ev == PE_SCR_GAP) sw_gap[a & 15] = (int32_t)((float)(b < 1 ? 1 : b > 30 ? 30 : b) * SR * 0.001f);
    else if (ev == PE_DEMO) {
      if (a && !demo_on) demo_go();
      else if (!a && demo_on) demo_stop();
    }
  }
  pqr = w;
  scr_block(frames);                                 /* (0.6) the CHORDS screen's strings, where they fall */
  lp_hold_tick();
  lp_block(frames);                                  /* the loops: the clicks and their events in this block */
  demo_block(frames);
#ifdef AG_PUNCH
  /* the punch-ins' grid: the loops' bar, or a beat an arp keeps by itself */
  if (tp_cin > 0) ag_punch_clock(1, 0, (float)(U_BAR - tp_cin));
  else if (tp_run) ag_punch_clock(1, (int)(tp_pos / U_BAR), (float)(tp_beat * U_BEAT + beat_u));
  else ag_punch_clock(0, 0, agp_st.arp_run ? ((float)(ar_ph % AR_PPQ) + ar_frac) * (float)U_TICK : 0.0f);
#endif
#ifdef AG_HOST_SLOTS
  song_said();
#endif
  mods_block(frames);
}
