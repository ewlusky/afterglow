/* AFTERGLOW's engine in a browser: what a page (or an AudioWorklet) may ask of it, as plain exported functions.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * Built with clang for wasm32, freestanding (no libc, no maths library: the engine needs neither), by ipad/build.sh.
 * The same module runs twice in a page: in the AudioWorklet, where it plays, and on the main thread, where the screens
 * read names, colours, chord names and grid notes from it. The page applies every setting to both.
 *
 * The native apps (apple/) build this file as plain C, also twice in one program (apple/Core has how): there the
 * exports are ordinary functions (glue.h lists them), the C library is the system's, and a person's own sounds reach
 * ag_pcm_slot without the page's scratch. */
#include "ag_play.h"
#include "ag_fx.h"
#include "glue.h"

#ifdef __wasm__
#define EXPORT(n) __attribute__((export_name(n)))

/* the C library the compiler may call for a struct copy or a clear (freestanding: nothing else is needed) */
void *memset(void *d, int c, unsigned long n) { unsigned char *p = (unsigned char *)d; while (n--) *p++ = (unsigned char)c; return d; }
void *memcpy(void *d, const void *s, unsigned long n)
{ unsigned char *p = (unsigned char *)d; const unsigned char *q = (const unsigned char *)s; while (n--) *p++ = *q++; return d; }
void *memmove(void *d, const void *s, unsigned long n)
{
  unsigned char *p = (unsigned char *)d; const unsigned char *q = (const unsigned char *)s;
  if (p < q) while (n--) *p++ = *q++; else { p += n; q += n; while (n--) *--p = *--q; }
  return d;
}
#else
#include <string.h>
#define EXPORT(n)
#endif

static float OL[AG_BLOCK], OR_[AG_BLOCK];
static float tone = 0.5f, tz_l, tz_r;          /* TONE (the PLAYER page's XY, across): a tilt from dark to bright */
static float tone_a, tone_lo, tone_hi;

static void tone_set(float t)
{
  tone = t < 0 ? 0 : t > 1 ? 1 : t;
  float d = (tone - 0.5f) * 2.0f;                /* -1 dark .. +1 bright: lows up and highs down, or the other way */
  tone_lo = 1.0f - 0.45f * d;                    /* the part under ~700 Hz */
  tone_hi = 1.0f + 0.9f * d;                     /* the part over it */
  if (tone_hi < 0.12f) tone_hi = 0.12f;
}

EXPORT("g_init") void g_init(float sr)
{
  ag_engine_init(sr);
  agp_init(sr);
  memset((void *)&agp_set, 0, sizeof agp_set);
  agp_set.key = 0; agp_set.scale = 1;            /* C MINOR, as AFTERGLOW starts */
  agp_set.slide_rel = 1;                         /* the screen measures slide from where the finger landed, as Studio's pad */
  for (int t = 0; t < AG_TRACKS; t++) {          /* chords and arp as AFTERGLOW comes: off, Smart triads turned to the chord
                                                    before, Studio's WONKY RHYTHM */
    agp_set.ch[t].type = AGC_SCALE; agp_set.ch[t].cplx = AGC_TRIAD; agp_set.ch[t].invert = 1;
    agp_set.arp[t].preset = AGA_PRESETS - 1; agp_set.arp[t].pattern = AGA_PRESET; agp_set.arp[t].density = 50;
    agp_set.arp[t].octaves = 1;
  }
  for (int i = 0; i < AG_FX_SLOTS; i++) ag_fx_default(i, &ag_prm.fx[i]);
#ifdef AG_GROOVE
  agp_groove_defaults();                         /* (the memset above cleared it) */
#endif
  /* a one-pole split at ~700 Hz for TONE */
  float w = 6.2831853f * 700.0f / sr; tone_a = w / (1.0f + w);
  tz_l = tz_r = 0; tone_set(0.5f);
  agp_post(PE_SELECT, 0, 0);
}

/* one block of sound: the player's events, the voices (both of the FM-1's cores' shares, one after the other), the
   effects, then TONE; -> the left channel (the right one follows it in g_out_r) */
#ifdef AG_LOOP_SLOTS
static int jam_plays;                                /* this copy makes the sound: it knows by itself which letter a track is at */
#endif
EXPORT("g_render") float *g_render(int frames)
{
  if (frames > AG_BLOCK) frames = AG_BLOCK;
#ifdef AG_LOOP_SLOTS
  jam_plays = 1;
#endif
  agp_block(frames);
  ag_block_begin(frames);
  ag_block_voices(0, AG_SPLIT, 0);
  ag_block_voices(AG_SPLIT, AG_VOICES, 1);
  ag_block_end(OL, OR_);
  if (tone < 0.49f || tone > 0.51f) {
    for (int i = 0; i < frames; i++) {
      tz_l += tone_a * (OL[i] - tz_l); tz_r += tone_a * (OR_[i] - tz_r);
      float l = tz_l * tone_lo + (OL[i] - tz_l) * tone_hi, r = tz_r * tone_lo + (OR_[i] - tz_r) * tone_hi;
      OL[i] = l > 1 ? 1 : l < -1 ? -1 : l; OR_[i] = r > 1 ? 1 : r < -1 ? -1 : r;
    }
  } else for (int i = 0; i < frames; i++) { tz_l += tone_a * (OL[i] - tz_l); tz_r += tone_a * (OR_[i] - tz_r); }
  return OL;
}
EXPORT("g_out_l") float *g_out_l(void) { return OL; }
#ifdef AG_PCM
/* ---- a person's own sounds (ATELIER's library): the page decodes them and puts one in a slot of the engine's ------
   Its tables go through the scratch: the sound (agb_sound, 184 bytes) at 0, its nz zones (agb_zone, 24 bytes each) at
   184, then, in the copy that plays, its ns samples (ag_pcm, 24 bytes each: where the page put each one's PCM in this
   memory, past g_heap_base). The page's other copy (names, colours, the grid) gets the tables without the samples. */
#ifdef __wasm__
extern unsigned char __heap_base;
static unsigned char SCRATCH[32768] __attribute__((aligned(8)));
_Static_assert(sizeof(agb_sound) == 184 && sizeof(agb_zone) == 24 && sizeof(ag_pcm) == 24, "the page writes these sizes");
EXPORT("g_heap_base") unsigned g_heap_base(void) { return (unsigned)(unsigned long)&__heap_base; }
EXPORT("g_scratch") unsigned char *g_scratch(void) { return SCRATCH; }
EXPORT("g_scratch_len") int g_scratch_len(void) { return (int)sizeof SCRATCH; }
#endif
EXPORT("g_slots") int g_slots(void) { return ag_pcm_slots(); }
EXPORT("g_slot_zones") int g_slot_zones(void) { return ag_pcm_slot_zones(); }
EXPORT("g_builtin_count") int g_builtin_count(void) { return ag_builtin_count(); }
#ifdef __wasm__
EXPORT("g_pcm_slot") int g_pcm_slot(int slot, int nz, int ns, int pcm)
{
  if (nz < 0 || ns < 0 || 184 + nz * 24 + ns * 24 > (int)sizeof SCRATCH) return 0;
  const agb_sound *b = (const agb_sound *)SCRATCH;
  const agb_zone *z = (const agb_zone *)(SCRATCH + 184);
  const ag_pcm *m = (const ag_pcm *)(SCRATCH + 184 + nz * 24);
  return ag_pcm_slot(slot, b, z, nz, pcm ? m : 0, pcm ? ns : 0);
}
#endif
EXPORT("g_pcm_clear") void g_pcm_clear(int slot) { ag_pcm_clear(slot); }
#endif
EXPORT("g_out_r") float *g_out_r(void) { return OR_; }

/* MIDI in: a keyboard (channel 1 a keyboard, 2-16 fingers, as AFTERGLOW reads it) or the pad / the screen (every
   channel a finger) */
EXPORT("g_midi") void g_midi(int s, int d1, int d2) { agp_midi(s, d1, d2); }
EXPORT("g_midi_pad") void g_midi_pad(int s, int d1, int d2) { agp_midi_pad(s, d1, d2); }
EXPORT("g_post") void g_post(int ev, int a, int b) { agp_post(ev, a, b); }

/* ---- settings (the page applies each to both copies) ---------------------------------------------------------- */
static void set_one(int what, int a, float v)
{
  int t = a & 3, iv = v > -2.0e9f && v < 2.0e9f ? (int)(v < 0 ? v - 0.5f : v + 0.5f) : 0;
  switch (what) {
  case GS_SOUND: ag_prm.tr[t].sound = iv; break;                       /* a track's sound */
  case GS_MACRO: ag_prm.tr[t].m[(a >> 2) % 3] = v; break;              /* a macro: a = track | macro << 2, 0..1 */
  case GS_LEVEL: ag_prm.tr[t].level = v; break;
  case GS_PAN: ag_prm.tr[t].pan = v; break;
  case GS_MUTE: ag_prm.tr[t].mute = iv; break;
#ifdef AG_TWO
  case GS_TWO: agp_set.two[t] = iv != 0; break;
  case GS_TWO_SOUND: ag_prm.two[t].sound = iv < 0 ? -1 : iv; break;
  case GS_TWO_MACRO: ag_prm.two[t].m[(a >> 2) % 3] = v; break;
  case GS_TWO_LEVEL: ag_prm.two[t].level = v; break;
  case GS_TWO_PAN: ag_prm.two[t].pan = v; break;
#endif
  case GS_SPACE: ag_prm.space = v; break;
  case GS_VOLUME: ag_prm.volume = v; break;
  case GS_FEEL: ag_prm.feel = iv; break;
  case GS_TEMPO: ag_prm.tempo = v < 40 ? 40 : v > 240 ? 240 : v; break;
  case GS_TONE: tone_set(v); break;
#ifdef AG_ROOM_DENSE
  case GS_ROOM_DENSE: ag_prm.dense = iv != 0; break;
#endif
#ifdef AG_PRESS
  case GS_PRESS: ag_prm.press = iv != 0; break;
#endif
#ifdef AG_HEADROOM
  case GS_HEADROOM: ag_prm.headroom = iv != 0; break;
  case GS_MIX_DB: ag_prm.mix_db = v >= 0 && v <= 24 ? v : 0; break;
#endif
#ifdef AG_FX_LINE
  case GS_FX_LINE: ag_prm.fx_line = iv != 0; break;
#endif
#ifdef AG_LOOP_SLOTS
  case GS_LOOPS_FULL: agp_set.lp_full = iv < 0 ? 0 : iv > 2 ? 2 : iv; break;
  case GS_RIDE_X: ag_prm.ride.hand_on = v >= -1.0f && v <= 1.0f; ag_prm.ride.hand = ag_prm.ride.hand_on ? v : 0.0f; if (!ag_prm.ride.hand_on) ag_prm.ride.hand_throw = 0.0f; break;
  case GS_RIDE_Y: ag_prm.ride.hand_throw = v < 0 ? 0 : v > 1 ? 1 : v; break;
#endif
  case GS_CLICK: agp_set.click = iv < 0 || iv >= AGL_CLICKS ? AGL_CLICK_REC : iv; break;   /* the loops' click (AGL_CLICK_*) */
  case GS_KEY: agp_set.key = iv % 12; break;
  case GS_SCALE: agp_set.scale = iv % AGP_SCALES; break;
  case GS_GRID_OCT: agp_set.grid_oct = iv; break;
  case GS_TR_OCT: agp_set.tr_oct[t] = iv; break;
  case GS_PAD_NOTES: agp_set.pad_notes = iv; break;
  case GS_SLIDE_REL: agp_set.slide_rel = iv; break;
  case GS_BEND: agp_set.bend = iv; break;
  case GS_MPE: agp_set.mpe = iv; break;
  case GS_PAD_LINK: agp_set.pad_link = iv; break;
  /* Smart Chords, track t */
  case GS_CH_ON: agp_set.ch[t].on = iv; break;
  case GS_CH_TYPE: agp_set.ch[t].type = iv; break;
  case GS_CH_CPLX: agp_set.ch[t].cplx = iv; break;
  case GS_CH_STRUM: agp_set.ch[t].strum = iv; break;
  case GS_CH_BASS: agp_set.ch[t].bass = iv; break;
  case GS_CH_INVERT: agp_set.ch[t].invert = iv; break;
  case GS_CH_SLIDE: agp_set.ch[t].slide = iv; break;
#ifdef AG_QUADS
  case GS_CH_LEAN: agp_set.ch[t].lean = iv != 0; break;
#endif
  /* the arp, track t */
  case GS_ARP_ON: agp_set.arp[t].on = iv; break;
  case GS_ARP_PRESET: agp_set.arp[t].preset = iv; break;
  case GS_ARP_PATTERN: agp_set.arp[t].pattern = iv; break;
  case GS_ARP_DENSITY: agp_set.arp[t].density = iv; break;
  case GS_ARP_OCTAVES: agp_set.arp[t].octaves = iv; break;
  case GS_ARP_LATCH: agp_set.arp[t].latch = iv; break;
  /* an FX slot: a = slot */
  case GS_FX_KIND: if (a >= 0 && a < AG_FX_SLOTS) { int l = ag_prm.fx[a].latch; ag_fx_kind_default(iv, &ag_prm.fx[a]); ag_prm.fx[a].latch = l;
#ifdef AG_HUB
      ag_prm.fx[a].press = ag_mod[AGM_FX_Z + a] > 0.0f ? ag_mod[AGM_FX_Z + a] : 0.0f;   /* (a finger that leans in stays leaning in) */
#endif
    } break;
  case GS_FX_X: if (a >= 0 && a < AG_FX_SLOTS) ag_prm.fx[a].x = v; break;
  case GS_FX_Y: if (a >= 0 && a < AG_FX_SLOTS) ag_prm.fx[a].y = v; break;
  case GS_FX_Z: if (a >= 0 && a < AG_FX_SLOTS) ag_prm.fx[a].z = v; break;
  case GS_FX_LATCH: if (a >= 0 && a < AG_FX_SLOTS) ag_prm.fx[a].latch = iv; break;
#ifdef AG_HUB
  case GS_FX_MASK: ag_prm.fx_mask = iv & 15; break;              /* (AG_HUB) a bit a track: 1 through the effects, 0 dry after them */
#endif
#ifdef AG_HOST_SLOTS
  case GS_FX_AIM: ag_prm.fx_aim[a & 3] = iv < 0 || iv > AG_TRACKS ? 0 : iv; break;
#ifdef AG_SHAPE
  case GS_SHAPE: if (a >= 0 && a >> 2 < AGK_N) ag_prm.shape[a & 3][a >> 2] = v >= -1.0f ? v <= 1.0f ? v : 1.0f : v < -1.0f ? -1.0f : 0.0f; break;
#endif
#ifdef AG_FX_TO
  case GS_FX_TO: if (a >= 0 && a < AG_FX_SLOTS) ag_prm.fx_to[a] = iv < 0 || iv > AG_TRACKS ? 0 : iv; break;
#endif
  case GS_FX_OFF: if (a >= 0 && a < AG_FX_PLACES) { if (iv) ag_prm.fx_off |= 1u << a; else ag_prm.fx_off &= ~(1u << a); } break;
#endif
  case GS_VOICE_LIMIT: ag_voice_limit = iv; break;
#ifdef AG_SPARE
  case GS_VOICE_SPARE: ag_prm.spare = iv < 0 ? 0 : iv > 8 ? 8 : iv; break;
#endif
#ifdef AG_PUNCH
  case GS_PUNCH: if (a >= 0 && a < 3) ag_prm.punch[a] = v; break;
#endif
#ifdef AG_PARTS
  /* (ATELIER Drums) a kit track's parts: 70 on/off; 71..77 a pad's part, a = track | pad << 2 (ag_engine.h AGP_*) */
  case GS_PARTS_ON: ag_parts_on(t, iv); break;
  case GS_PART_SOUND: case GS_PART_PAD: case GS_PART_PITCH: case GS_PART_DECAY: case GS_PART_TONE: case GS_PART_LEVEL: case GS_PART_ROLE: ag_part_set(t, (a >> 2) & 15, what - GS_PART_SOUND, v); break;
#endif
#ifdef AG_GROOVE
  /* the groove (ag_play.h agp_groove_t): 80 its track, 81 its style, 82 a group's fader (a = the group), 83 SWING,
     84 VARY, 85 its lanes (a bit a pad) */
  case GS_GV_TRACK: agp_set.gv.track = iv & 3; break;
  case GS_GV_STYLE: agp_set.gv.style = iv < 0 || iv >= AGG_STYLES ? 0 : iv; break;
  case GS_GV_DENS: if (a >= 0 && a < AGG_GROUPS) agp_set.gv.dens[a] = v < 0 ? 0 : v > 1 ? 1 : v; break;
  case GS_GV_SWING: agp_set.gv.swing = v < 0 ? 0 : v > 1 ? 1 : v; break;
  case GS_GV_VARY: agp_set.gv.vary = v < 0 ? 0 : v > 1 ? 1 : v; break;
  case GS_GV_LANES: agp_set.gv.lanes = (uint32_t)iv & 0xFFFFu; break;
#endif
  default: break;
  }
}
#ifdef AG_LOOP_SLOTS
float g_get(int what, int a);
int g_sound_is_kit(int s);
/* ---- every letter has its own of these for each track (GS_JAM_PART): the plain settings are the letter's that the track is at ---- */
static const uint8_t JAM_GS[GJ_N] = { GS_SOUND, GS_MACRO, GS_MACRO, GS_MACRO, GS_LEVEL, GS_PAN, GS_TR_OCT, GS_CH_ON, GS_CH_TYPE, GS_CH_CPLX, GS_CH_STRUM, GS_CH_BASS,
                                      GS_CH_INVERT, GS_CH_SLIDE, GS_CH_LEAN, GS_ARP_ON, GS_ARP_PRESET, GS_ARP_PATTERN, GS_ARP_DENSITY, GS_ARP_OCTAVES, GS_ARP_LATCH,
                                      GS_TWO_SOUND, GS_TWO_MACRO, GS_TWO_MACRO, GS_TWO_MACRO, GS_TWO_LEVEL, GS_TWO_PAN };
/* a macro's place in its setting's number: a = track | macro << 2 */
static int jam_arg(int k) { return k > GJ_SOUND && k < GJ_LEVEL ? (k - GJ_MACRO) << 2 : k > GJ_TWO && k < GJ_TWO_LEVEL ? (k - GJ_TWO_MACRO) << 2 : 0; }
static float jam_v[AGL_SLOTS][AG_TRACKS][GJ_N];
static uint32_t jam_has[AGL_SLOTS][AG_TRACKS];       /* a bit for each that is its own already */
static int8_t jam_at[AG_TRACKS];
static float jam_live(int t, int k)
{
  return k == GJ_LEVEL ? ag_prm.tr[t].level : k == GJ_PAN ? ag_prm.tr[t].pan : k == GJ_OCT ? (float)agp_set.tr_oct[t] : g_get(JAM_GS[k], t | jam_arg(k));
}
static void jam_wear(int t, int k, float v) { set_one(JAM_GS[k], t | jam_arg(k), v); }
static void jam_in(int t, int s)                     /* track t is at letter s: what it has there; what it has not yet, it takes from here */
{
  jam_at[t] = (int8_t)s;
  for (int k = 0; k < GJ_N; k++) {
    if (jam_has[s][t] >> k & 1u) jam_wear(t, k, jam_v[s][t][k]);
    else { jam_v[s][t][k] = jam_live(t, k); jam_has[s][t] |= 1u << k; }
  }
}
static int jam_kit(int t, int s)                     /* (t | 4: its second sound there) */
{
  const int k = t & 4 ? GJ_TWO : GJ_SOUND;
  if (!(jam_has[s][t & 3] >> k & 1u)) return -1;
  const int n = (int)jam_v[s][t & 3][k];
  return n >= 0 ? g_sound_is_kit(n) : jam_kit(t & 3, s);   /* (none there: what a loop has of it plays in the first) */
}
#endif
EXPORT("g_set") void g_set(int what, int a, float v)
{
#ifdef AG_LOOP_SLOTS
  const int t = a & 3;
  switch (what) {
  case GS_LOOPS_LETTERS:
    agp_set.lp_letters = v != 0;
    agp_part_in = v != 0 ? jam_in : 0; agp_part_kit = v != 0 ? jam_kit : 0;
    if (v != 0) for (int i = 0; i < AG_TRACKS; i++) jam_in(i, jam_at[i]);
    return;
  case GS_JAM: if (a < 0) agp_jam_take((int)v); else agp_jam_word(a, (int32_t)v); return;
  case GS_JAM_AT: if (!jam_plays && agp_set.lp_letters && v >= 0 && v < AGL_SLOTS && jam_at[t] != (int)v) jam_in(t, (int)v); return;
  case GS_JAM_PART: {
    if (a == -1) { memset(jam_has, 0, sizeof jam_has); for (int i = 0; i < AG_TRACKS; i++) jam_in(i, jam_at[i]); return; }
    if (a < 0) { if (-2 - a < AGL_SLOTS) memset(jam_has[-2 - a], 0, sizeof jam_has[0]); return; }
    const int k = a & 31, tr = a >> 5 & 3, s = a >> 7;
    if (k >= GJ_N || s >= AGL_SLOTS) return;
    jam_v[s][tr][k] = v; jam_has[s][tr] |= 1u << k;
    if (s == jam_at[tr]) jam_wear(tr, k, v);
    return;
  }
  default: break;
  }
#ifdef AG_TWO
  if (what == GS_NOW_MACRO) what = agp_set.two[t] && ag_two(t) ? GS_TWO_MACRO : GS_MACRO;
#endif
  set_one(what, a, v);
  if (agp_set.lp_letters) for (int k = 0; k < GJ_N; k++) if (JAM_GS[k] == what && ((what != GS_MACRO && what != GS_TWO_MACRO) || jam_arg(k) >> 2 == (a >> 2) % 3)) {
    jam_v[jam_at[t]][t][k] = jam_live(t, k); jam_has[jam_at[t]][t] |= 1u << k; return;
  }
#else
  set_one(what, a, v);
#endif
}
EXPORT("g_get") float g_get(int what, int a)
{
  int t = a & 3;
  switch (what) {
  case GS_SOUND: return (float)ag_prm.tr[t].sound;
  case GS_MACRO: return ag_prm.tr[t].m[(a >> 2) % 3];
#ifdef AG_TWO
  case GS_TWO: return (float)agp_set.two[t];
  case GS_TWO_SOUND: return (float)ag_prm.two[t].sound;
  case GS_TWO_MACRO: return ag_prm.two[t].m[(a >> 2) % 3];
  case GS_TWO_LEVEL: return ag_prm.two[t].level;
  case GS_TWO_PAN: return ag_prm.two[t].pan;
  case GS_NOW_SOUND: return g_get(agp_set.two[t] && ag_two(t) ? GS_TWO_SOUND : GS_SOUND, a);
  case GS_NOW_MACRO: return g_get(agp_set.two[t] && ag_two(t) ? GS_TWO_MACRO : GS_MACRO, a);
#endif
  case GS_SPACE: return ag_prm.space;
  case GS_VOLUME: return ag_prm.volume;
  case GS_TEMPO: return ag_prm.tempo;
  case GS_TONE: return tone;
  case GS_CLICK: return (float)agp_set.click;
  case GS_KEY: return (float)agp_set.key;
  case GS_SCALE: return (float)agp_set.scale;
  case GS_CH_ON: return (float)agp_set.ch[t].on;
  case GS_CH_TYPE: return (float)agp_set.ch[t].type;
  case GS_CH_CPLX: return (float)agp_set.ch[t].cplx;
  case GS_CH_STRUM: return (float)agp_set.ch[t].strum;
  case GS_CH_BASS: return (float)agp_set.ch[t].bass;
  case GS_CH_INVERT: return (float)agp_set.ch[t].invert;
  case GS_CH_SLIDE: return (float)agp_set.ch[t].slide;
#ifdef AG_QUADS
  case GS_CH_LEAN: return (float)agp_set.ch[t].lean;
#endif
  case GS_ARP_ON: return (float)agp_set.arp[t].on;
  case GS_ARP_PRESET: return (float)agp_set.arp[t].preset;
  case GS_ARP_PATTERN: return (float)agp_set.arp[t].pattern;
  case GS_ARP_DENSITY: return (float)agp_set.arp[t].density;
  case GS_ARP_OCTAVES: return (float)agp_set.arp[t].octaves;
  case GS_ARP_LATCH: return (float)agp_set.arp[t].latch;
  case GS_FX_KIND: return (float)ag_prm.fx[a % AG_FX_SLOTS].kind;
  case GS_FX_X: return ag_prm.fx[a % AG_FX_SLOTS].x;
  case GS_FX_Y: return ag_prm.fx[a % AG_FX_SLOTS].y;
  case GS_FX_Z: return ag_prm.fx[a % AG_FX_SLOTS].z;
  case GS_FX_LATCH: return (float)ag_prm.fx[a % AG_FX_SLOTS].latch;
#ifdef AG_HUB
  case GS_FX_MASK: return (float)ag_prm.fx_mask;
#endif
#ifdef AG_HOST_SLOTS
  case GS_FX_AIM: return (float)ag_prm.fx_aim[t];
#ifdef AG_SHAPE
  case GS_SHAPE: return a >= 0 && a >> 2 < AGK_N ? ag_prm.shape[a & 3][a >> 2] : 0;
  case GS_SHAPE_HAS: return a >= 0 ? (float)ag_shape_has(a & 255, a >> 8) : 0;
#endif
#ifdef AG_FX_TO
  case GS_FX_TO: return (float)ag_prm.fx_to[a >= 0 ? a % AG_FX_SLOTS : 0];
#endif
  case GS_FX_OFF: return a >= 0 && a < AG_FX_PLACES ? (float)(ag_prm.fx_off >> a & 1) : 0;
#endif
#ifdef AG_PARTS
  case GS_PARTS_ON: return (float)ag_parts_are_on(t);
  case GS_PART_SOUND: case GS_PART_PAD: case GS_PART_PITCH: case GS_PART_DECAY: case GS_PART_TONE: case GS_PART_LEVEL: case GS_PART_ROLE: return ag_part_get(t, (a >> 2) & 15, what - GS_PART_SOUND);
#endif
#ifdef AG_GROOVE
  case GS_GV_TRACK: return (float)agp_set.gv.track;
  case GS_GV_STYLE: return (float)agp_set.gv.style;
  case GS_GV_DENS: return a >= 0 && a < AGG_GROUPS ? agp_set.gv.dens[a] : 0;
  case GS_GV_SWING: return agp_set.gv.swing;
  case GS_GV_VARY: return agp_set.gv.vary;
  case GS_GV_LANES: return (float)agp_set.gv.lanes;
  case GS_N_GROOVE_STYLES: return (float)AGG_STYLES;
#endif
#ifdef AG_SPARE
  case GS_VOICE_SPARE: return (float)ag_prm.spare;
#endif
#ifdef AG_PUNCH
  case GS_PUNCH: return a >= 0 && a < 3 ? ag_prm.punch[a] : 0;
#endif
#ifdef AG_PRESS
  case GS_PRESS: return (float)ag_prm.press;
#endif
#ifdef AG_HEADROOM
  case GS_HEADROOM: return (float)ag_prm.headroom;
  case GS_MIX_DB: return ag_prm.mix_db;
#endif
#ifdef AG_FX_LINE
  case GS_FX_LINE: return (float)ag_prm.fx_line;
#endif
#ifdef AG_LOOP_SLOTS
  case GS_LOOPS_FULL: return (float)agp_set.lp_full;
  case GS_LOOPS_LETTERS: return (float)agp_set.lp_letters;
  case GS_JAM_PART: return a >= 0 && (a & 31) < GJ_N && a >> 7 < AGL_SLOTS && jam_has[a >> 7][a >> 5 & 3] >> (a & 31) & 1u ? jam_v[a >> 7][a >> 5 & 3][a & 31] : -1000.0f;   /* (it has none of its own) */
#endif
  case GS_N_VOICES: return (float)AG_VOICES;
  case GS_N_FX_SLOTS: return (float)AG_FX_SLOTS;
  case GS_PE_LAST: return (float)PE_LAST;
  default: return 0;
  }
}

/* ---- names and colours, for the screens ------------------------------------------------------------------------- */
EXPORT("g_sound_count") int g_sound_count(void) { return ag_sound_count(); }
EXPORT("g_sound_name") const char *g_sound_name(int s) { return ag_sound_name(s); }
EXPORT("g_sound_cat") int g_sound_cat(int s) { return ag_sound_cat(s); }
EXPORT("g_cat_name") const char *g_cat_name(int c) { return c >= 0 && c < CAT_N ? AG_CAT_NAME[c] : ""; }
EXPORT("g_sound_is_kit") int g_sound_is_kit(int s) { return ag_sound_is_kit(s); }
EXPORT("g_sound_mono") int g_sound_mono(int s) { return ag_sound_mono(s); }
EXPORT("g_sound_col") unsigned g_sound_col(int s, int i) { return ag_sound_col(s, i); }
EXPORT("g_sound_macro") const char *g_sound_macro(int s, int i) { return ag_sound_macro(s, i); }
EXPORT("g_kit_col") unsigned g_kit_col(int s, int pad) { return ag_kit_col(s, pad); }
EXPORT("g_kit_pad") const char *g_kit_pad(int s, int pad) { return ag_kit_pad(s, pad); }
EXPORT("g_key_name") const char *g_key_name(int k) { return AGP_KEY_NAME[k % 12]; }
EXPORT("g_scale_name") const char *g_scale_name(int s) { return s >= 0 && s < AGP_SCALES ? AGP_SCALE_NAME[s] : ""; }
EXPORT("g_scale_count") int g_scale_count(void) { return AGP_SCALES; }
EXPORT("g_scale_menu") int g_scale_menu(int i) { return i >= 0 && i < AGP_SCALES ? AGP_SCALE_MENU[i] : -1; }
EXPORT("g_chord_type_name") const char *g_chord_type_name(int i) { return i >= 0 && i < AGC_TYPES ? AGC_TYPE_NAME[i] : ""; }
EXPORT("g_chord_cplx_name") const char *g_chord_cplx_name(int i) { return i >= 0 && i < AGC_CPLX ? AGC_CPLX_NAME[i] : ""; }
EXPORT("g_arp_pat_name") const char *g_arp_pat_name(int i) { return i >= 0 && i < AGA_PATS ? AGA_PAT_NAME[i] : ""; }
EXPORT("g_arp_preset_name") const char *g_arp_preset_name(int i) { return i >= 0 && i < AGA_PRESETS ? AGA_PRESET_NAME[i] : ""; }
EXPORT("g_click_name") const char *g_click_name(int i) { return i >= 0 && i < AGL_CLICKS ? AGL_CLICK_NAME[i] : ""; }
EXPORT("g_fx_name") const char *g_fx_name(int k) { return ag_fx_name(k); }
EXPORT("g_fx_macro") const char *g_fx_macro(int k, int i) { return ag_fx_macro(k, i); }
EXPORT("g_fx_col") unsigned g_fx_col(int k, int i) { return ag_fx_col(k, i); }
EXPORT("g_fx_family") int g_fx_family(int k) { return ag_fx_family(k); }
#ifdef AG_GROOVE
EXPORT("g_groove_style_name") const char *g_groove_style_name(int i) { return i >= 0 && i < AGG_STYLES ? AGG_STYLE_NAME[i] : ""; }
#endif
#ifdef AG_HUB
EXPORT("g_groove_notes") int g_groove_notes(int bars, glow_note *out, int cap) { return agp_groove_notes(bars, out, cap); }
EXPORT("g_loop_stage") int g_loop_stage(const glow_note *notes, int n, int track, int slot, int bars, int flags) { return agp_loop_stage(notes, n, track, slot, bars, flags); }
#endif

/* ---- the grid, chords and the arp, for the screens -------------------------------------------------------------- */
EXPORT("g_grid_n") int g_grid_n(void) { return agp_grid_n(); }
#ifdef AG_PCM
/* (the page's copy, which never plays and so never takes its events) the track the grid shows: a kit's is a 4 x 4 */
EXPORT("g_view") void g_view(int track) { agp_view(track); }
#endif
EXPORT("g_grid_note") int g_grid_note(int track, int col, int row) { return agp_grid_note(track, col, row); }
EXPORT("g_in_scale") int g_in_scale(int note) { return agp_in_scale(note); }
EXPORT("g_is_root") int g_is_root(int note) { return agp_is_root(note); }
static int32_t i32a, i32b; static uint32_t u32a;
static char txt[24];
EXPORT("g_degree_chord") int g_degree_chord(int track, int d) { return agp_degree_chord(track, d, &i32a, &u32a); }
EXPORT("g_degree_root") int g_degree_root(void) { return i32a; }
EXPORT("g_degree_ivs") unsigned g_degree_ivs(void) { return u32a; }
EXPORT("g_chord_name") const char *g_chord_name(int root_pc, unsigned ivs, int n) { agp_chord_name(root_pc, ivs, n, txt); return txt; }
EXPORT("g_numeral") const char *g_numeral(int d, unsigned ivs, int n) { agp_numeral(d, ivs, n, txt); return txt; }
EXPORT("g_arp_layer") int g_arp_layer(int track, int layer)
{
  int32_t steps = 0, tr = 0, len = 0; uint32_t hits = 0;
  int on = agp_arp_layer(track, layer, &steps, &hits, &tr, &len);
  i32a = steps; u32a = hits; i32b = len; (void)tr;
  return on;
}
EXPORT("g_arp_steps") int g_arp_steps(void) { return i32a; }
EXPORT("g_arp_hits") unsigned g_arp_hits(void) { return u32a; }
EXPORT("g_arp_len96") int g_arp_len96(void) { return i32b; }

/* ---- what is playing now, for the screens (the worklet sends it about 30 times a second) ------------------------ */
#define SNAP_V 8                                /* per voice: track, note, pitch, press, slide, amp */
#define SNAP_TAIL 52                            /* (glue's order below; engine.js readSnap reads it) */
#ifdef AG_LOOP_SLOTS
#define SNAP_SLOTS (AG_TRACKS * (2 + AGL_SLOTS) + 9)   /* (native) the loop slots, after the tail */
#define SNAP_LETTERS AGL_SNAP                   /* (native) the letters and the arrangement (ag_letters.h), after the punch-ins */
#else
#define SNAP_SLOTS 0
#define SNAP_LETTERS 0
#endif
#ifdef AG_HUB
#define SNAP_HUB 28                             /* (AG_HUB) the live modulation offsets, the last of the picture */
#else
#define SNAP_HUB 0
#endif
#ifdef AG_PUNCH
#define SNAP_PUNCH 4                            /* (native) the punch-ins, after the slots */
#else
#define SNAP_PUNCH 0
#endif
static float SNAP[16 + AG_VOICES * SNAP_V + AG_FX_SLOTS * 2 + SNAP_TAIL + SNAP_SLOTS + SNAP_PUNCH + SNAP_LETTERS + SNAP_HUB];
EXPORT("g_snap_len") int g_snap_len(void) { return (int)(sizeof SNAP / sizeof SNAP[0]); }
EXPORT("g_snap") float *g_snap(void)
{
  float *p = SNAP;
  p[0] = ag_st.out_peak; p[1] = (float)ag_st.voices; p[2] = (float)agp_st.sel; p[3] = (float)agp_st.fingers;
  p[4] = (float)agp_st.sustain; p[5] = (float)agp_st.ch_track; p[6] = (float)agp_st.ch_root; p[7] = (float)agp_st.ch_deg;
  p[8] = (float)agp_st.ch_m; p[9] = (float)agp_st.ch_bass; p[10] = (float)(agp_st.ch_ivs & 0x7fff);
  p[11] = (float)(agp_st.ch_n & 0xffffff); p[16 + AG_VOICES * SNAP_V + AG_FX_SLOTS * 2 + 12] = (float)(agp_st.ch_ivs >> 15);
  p[12] = (float)agp_st.arp_run; p[13] = (float)agp_st.arp_held[0]; p[14] = (float)agp_st.arp_n; p[15] = (float)agp_st.notes_n;
  p += 16;
  for (int i = 0; i < AG_VOICES; i++, p += SNAP_V) {
    p[0] = (float)ag_st.v_track[i]; p[1] = (float)ag_st.v_note[i]; p[2] = ag_st.v_pitch[i]; p[3] = ag_st.v_press[i];
    p[4] = ag_st.v_slide[i]; p[5] = ag_st.v_amp[i]; p[6] = 0; p[7] = 0;
#ifdef AG_SNAP_ARPS                              /* (a native host shows every track's arp: its three layers' steps, track by track) */
    if (i < AG_TRACKS * AGA_LAYERS) p[6] = (float)agp_st.arp_pos[i / AGA_LAYERS][i % AGA_LAYERS];
#endif
#ifdef AG_SNAP_HANDS                             /* (and what the hand did to each voice: ag_engine.h v_hand) */
    p[7] = ag_st.v_hand[i];
#endif
  }
  for (int i = 0; i < AG_FX_SLOTS; i++) { *p++ = ag_st.fx_lvl[i]; *p++ = ag_st.fx_tail[i]; }
  for (int l = 0; l < AGA_LAYERS; l++) *p++ = (float)agp_st.arp_pos[0][l];
  for (int k = 0; k < TM_COUNT; k++) *p++ = agp_st.tm[k];
  for (int t = 0; t < AG_TRACKS; t++) *p++ = ag_st.peak[t];
  p++;                                           /* (the chord's intervals' high bits, above) */
  /* the clock and the groove: it plays, its step (-1: stopped), the bars it played, FILL held; the clock runs, the
     beat (1..4); the groove's notes so far */
#ifdef AG_GROOVE
  *p++ = (float)agp_st.gv_run; *p++ = (float)agp_st.gv_step; *p++ = (float)agp_st.gv_bar; *p++ = (float)agp_st.gv_fill;
#else
  *p++ = 0; *p++ = -1; *p++ = 0; *p++ = 0;
#endif
  *p++ = (float)agp_st.tp_run; *p++ = (float)agp_st.tp_beat;
#ifdef AG_GROOVE
  *p++ = (float)(agp_st.gv_hits & 0xFFFFFFu);
#else
  *p++ = 0;
#endif
  /* the loops (AFTERGLOW for iPad's song view): beats of count-in to go, the bar; the track being laid (-1: none) and
     the bar its first take closes on (0: open); loop memory used (0..100), any loop at all; the player's last message
     (SAY_*), its argument and its count; then each track's loop: its state (AGL_*), bars, layers and how far round
     (0..255); the notes the loops played; the phrase plays */
  *p++ = (float)agp_st.tp_count; *p++ = (float)agp_st.tp_bar;
  *p++ = (float)agp_st.lp_rec; *p++ = (float)agp_st.lp_target; *p++ = (float)agp_st.lp_mem; *p++ = (float)agp_st.lp_any;
  *p++ = (float)agp_st.say; *p++ = (float)agp_st.say_arg; *p++ = (float)(agp_st.say_n & 0xFFFFFFu);
  for (int t = 0; t < AG_TRACKS; t++) {
    *p++ = (float)agp_st.lp_st[t]; *p++ = (float)agp_st.lp_bars[t]; *p++ = (float)agp_st.lp_layers[t]; *p++ = (float)agp_st.lp_pos[t];
  }
  *p++ = (float)(agp_st.lp_notes & 0xFFFFFFu); *p++ = (float)agp_st.demo;
#ifdef AG_LOOP_SLOTS
  /* (native, past the tail, so that nothing that reads the places before moves) each track's slots: the one that
     plays, the one queued (-1: none), each one's bars (0: empty); then the beats to the bar line where what is queued
     comes in (-1: none), the first loop's bars (M), the bars the take being laid closes on (0: none), the track whose
     take begins when that one closes (-1: none); a change to the loops can be undone, or done again (PE_STEP); the
     tempo the player itself set last and how often it did (a screen takes it over: its own copy of the settings does
     not know), and the tempo PE_STAY would go back to (0: that is not offered) */
  p = SNAP + 16 + AG_VOICES * SNAP_V + AG_FX_SLOTS * 2 + SNAP_TAIL;
  for (int t = 0; t < AG_TRACKS; t++) {
    *p++ = (float)agp_st.lp_slot[t]; *p++ = (float)agp_st.lp_queued[t];
    for (int s = 0; s < AGL_SLOTS; s++) *p++ = (float)agp_st.lp_sbars[t][s];
  }
  *p++ = agp_st.lp_switch; *p++ = (float)agp_st.lp_m; *p++ = (float)agp_st.lp_take; *p++ = (float)agp_st.lp_next;
  *p++ = (float)agp_st.lp_undo; *p++ = (float)agp_st.lp_redo;
  *p++ = agp_st.lp_bpm; *p++ = (float)(agp_st.lp_bpm_n & 0xFFFFFFu); *p++ = agp_st.lp_was;
#endif
#ifdef AG_PUNCH
  /* the punch-ins: the pads that are held (a bit each), the one that plays (-1: none), how far it is leaned into (0..3),
     how often it cut so far */
  *p++ = (float)ag_st.punch_down; *p++ = (float)ag_st.punch_now; *p++ = (float)ag_st.punch_step; *p++ = (float)ag_st.punch_n;
#endif
#ifdef AG_LOOP_SLOTS
  p = agp_letters_snap(p);
#endif
#ifdef AG_HUB
  /* (AG_HUB, ADR-001 D3) the live modulation offsets: 12 macros, 4 levels, 4 pans, 7 FX Z, and how many modulation
     events were applied */
  p = SNAP + 16 + AG_VOICES * SNAP_V + AG_FX_SLOTS * 2 + SNAP_TAIL + SNAP_SLOTS + SNAP_PUNCH + SNAP_LETTERS;
  for (int i = 0; i < 12; i++) *p++ = ag_mod[AGM_MACRO + i];
  for (int i = 0; i < AG_TRACKS; i++) *p++ = ag_mod[AGM_LEVEL + i];
  for (int i = 0; i < AG_TRACKS; i++) *p++ = ag_mod[AGM_PAN + i];
  for (int i = 0; i < AG_FX_SLOTS; i++) *p++ = ag_mod[AGM_FX_Z + i];
  *p++ = (float)(ag_mod_n & 0xFFFFFFu);
#endif
  return SNAP;
}

/* ---- the loops as bytes (ag_play.h agp_keep_*: the "AGLK" image the FM-1 keeps through a power-off): AFTERGLOW for
   iPad keeps them through a reload. In the copy that plays: g_keep_save puts the image in g_keep_buf (its size; 0 no
   loop; -1 a take or a layer is being laid, or a count-in runs; -2 too big, never: the most is 16 + 344 bytes a track
   + 8 an event of the 8192, 69 KB at 8 tracks); g_keep_load takes the n bytes the page put there (1: the loops are
   back, stopped; 0: refused, and no loop at all). */
#ifdef AG_LOOP_SLOTS
#define KEEP_MAX 532480                         /* (native: 65536 events, 514 KB at 4 tracks; more than that are no image, -2: the apps keep songs) */
#else
#define KEEP_MAX 73728
#endif
static uint8_t keep_buf[KEEP_MAX] __attribute__((aligned(8)));
EXPORT("g_keep_buf") uint8_t *g_keep_buf(void) { return keep_buf; }
EXPORT("g_keep_cap") int g_keep_cap(void) { return KEEP_MAX; }
EXPORT("g_keep_save") int g_keep_save(void) { return agp_keep_save(keep_buf, KEEP_MAX); }
EXPORT("g_keep_load") int g_keep_load(int n) { return n > 0 && n <= KEEP_MAX ? agp_keep_load(keep_buf, n) : 0; }
#ifdef AG_LOOP_SLOTS
/* (native) and every slot's, in pieces of any length, to and from the host's own memory */
unsigned g_song_rev(void) { return agp_song_rev(); }
int g_song_cap(void) { return agp_song_cap(); }
int g_song_size(void) { return agp_song_size(); }
int g_song_read(unsigned off, uint8_t *out, int n) { return agp_song_read(off, out, n); }
int g_song_load(const uint8_t *in, int n) { return agp_song_load(in, n); }
#endif

/* ---- a ROLI Lightpad, driven as the FM-1's AFTERGLOW drives it (the page's copy only: it never plays) -------------
 * ag_pad.c keeps the pad's own settings in step with the engine's (MPE, glide range, slide mode, its key, scale, octave
 * and grid, the feel); ag_grid.c puts AFTERGLOW GRID (pad/AfterglowGrid.littlefoot) into the pad's memory, never its
 * firmware nor its default, and paints it. The page carries the SysEx both ways (Web MIDI) and gives the colours: the
 * screen's own, so a person's own sounds show in their pack's colours. Main thread only, like app.c's gw_pad. */
#include "ag_pad.h"
#include "ag_grid.h"
static uint8_t pad_io[256];                    /* a SysEx from the pad (g_pad_rx), or the next one for it (g_pad_tick) */
static uint32_t pad_w[25];                     /* a screen's 25 words (ag_grid.h: pad 0 top left, AGRID_OWN | 0xRRGGBB) */
static int pad_feel = -1;
EXPORT("g_pad_io") uint8_t *g_pad_io(void) { return pad_io; }
EXPORT("g_pad_words") uint32_t *g_pad_words(void) { return pad_w; }
EXPORT("g_pad_link") void g_pad_link(int on, unsigned ms)
{
  apad_hook = agrid_hook;
  apad_link(on, ms);
  apad_named("Lightpad");                      /* (lightpad.js links only a port named Lightpad: no topology asked first) */
  agrid_link(on, ms);
  pad_feel = -1;
}
EXPORT("g_pad_rx") void g_pad_rx(int n, unsigned ms) { if (n > 0 && n <= (int)sizeof pad_io) apad_rx(pad_io, n, ms); }
/* what the pad should have now (as app.c's gw_pad: the selected track's grid, the engine's key, scale and octave, the
   glide range, the slide's mode, MPE, the feel), then the next SysEx for it: its length in pad_io, 0 nothing now */
EXPORT("g_pad_tick") int g_pad_tick(unsigned ms)
{
  static const int8_t BEND[6] = { 48, 2, 12, 24, 48, 96 }, CURVE[3] = { 3, 1, 0 }, FLOOR[3] = { 25, 10, 0 }, GLOWF[3] = { 40, 25, 15 };
  int32_t g, h, k, o;
  int f = ag_prm.feel < 0 || ag_prm.feel > 2 ? 0 : (int)ag_prm.feel, n;
  if (!apad.linked) return 0;
  agp_pad_wants(&g, &h, &k, &o);
  apad_want(APAD_GRID, g);
  apad_want(APAD_HIDE, h);
  apad_want(APAD_KEY, k);
  apad_want(APAD_OCTAVE, o);
  apad_want(APAD_SCALE, apad_scale_id(agp_set.scale));
  apad_want(APAD_BEND, BEND[agp_set.bend >= 0 && agp_set.bend < 6 ? agp_set.bend : 0]);
  apad_want(APAD_SLIDE_MODE, agp_set.slide_abs ? 0 : 2);
  apad_want(APAD_MPE, agp_set.mpe == 2 ? 2 : 1);
  apad_feel(f);
  if (agrid.state != AGRID_ON) pad_feel = -1;
  else if (f != pad_feel) { pad_feel = f; agrid_touch(CURVE[f], FLOOR[f], 64, GLOWF[f]); }   /* PAD FEEL, as gw_grid */
  n = apad_next(ms, pad_io);
  if (!n) n = agrid_next(ms, pad_io, 96);     /* (96: the FM-1's packets, which a Bluetooth link takes as well) */
  return n;
}
EXPORT("g_pad_screen") void g_pad_screen(int n, int sweep) { agrid_screen(pad_w, n, sweep); }
EXPORT("g_pad_colours") void g_pad_colours(unsigned root, unsigned scale, unsigned out) { agrid_colours(root, scale, out); }
EXPORT("g_pad_info") int g_pad_info(int i)     /* what the page shows and decides on (lightpad.js INFO) */
{
  switch (i) {
  case GPAD_STATE: return agrid.state;
  case GPAD_VERSION: return agrid.version;
  case GPAD_HELD: return agrid.held;
  case GPAD_DOWN_N: return (int)agrid.down_n;
  case GPAD_UP_N: return (int)agrid.up_n;
  case GPAD_T_DOWN: return (int)agrid.t_down;
  case GPAD_LINKED: return apad.linked;
  case GPAD_ANSWERS: return apad.answers;
  case GPAD_SIDE_N: return (int)apad.side_n;
  case GPAD_GOT_SLIDE_MODE: return apad.got[APAD_SLIDE_MODE];
  case GPAD_GOT_MPE: return apad.got[APAD_MPE];
  case GPAD_GOT_GRID: return apad.got[APAD_GRID];
  case GPAD_SET_DONE: return apad.set_done;
  case GPAD_SENT_N: return (int)apad.sent_n;
  case GPAD_HEARD_N: return (int)apad.heard_n;
  case GPAD_PACKETS: return (int)agrid.packets;
  case GPAD_RESENDS: return (int)agrid.resends;
  case GPAD_FAIL: return agrid.fail;
  }
  return 0;
}
#ifdef AG_QUADS
void g_pad_mode(int screen) { agrid_mode(screen); }
int g_pad_touch(int *out)
{
  agrid_tch t;
  if (!agrid_touch_get(&t)) return 0;
  out[0] = t.kind; out[1] = t.id; out[2] = t.x; out[3] = t.y; out[4] = t.z;
  return 1;
}
#endif
