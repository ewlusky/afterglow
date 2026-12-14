/* AFTERGLOW's engine in a browser: what a page (or an AudioWorklet) may ask of it, as plain exported functions.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * Built with clang for wasm32, freestanding (no libc, no maths library: the engine needs neither), by ipad/build.sh.
 * The same module runs twice in a page: in the AudioWorklet, where it plays, and on the main thread, where the screens
 * read names, colours, chord names and grid notes from it. The page applies every setting to both. */
#include "ag_play.h"
#include "ag_fx.h"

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
EXPORT("g_render") float *g_render(int frames)
{
  if (frames > AG_BLOCK) frames = AG_BLOCK;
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
extern unsigned char __heap_base;
static unsigned char SCRATCH[32768] __attribute__((aligned(8)));
_Static_assert(sizeof(agb_sound) == 184 && sizeof(agb_zone) == 24 && sizeof(ag_pcm) == 24, "the page writes these sizes");
EXPORT("g_heap_base") unsigned g_heap_base(void) { return (unsigned)(unsigned long)&__heap_base; }
EXPORT("g_scratch") unsigned char *g_scratch(void) { return SCRATCH; }
EXPORT("g_scratch_len") int g_scratch_len(void) { return (int)sizeof SCRATCH; }
EXPORT("g_slots") int g_slots(void) { return ag_pcm_slots(); }
EXPORT("g_slot_zones") int g_slot_zones(void) { return ag_pcm_slot_zones(); }
EXPORT("g_builtin_count") int g_builtin_count(void) { return ag_builtin_count(); }
EXPORT("g_pcm_slot") int g_pcm_slot(int slot, int nz, int ns, int pcm)
{
  if (nz < 0 || ns < 0 || 184 + nz * 24 + ns * 24 > (int)sizeof SCRATCH) return 0;
  const agb_sound *b = (const agb_sound *)SCRATCH;
  const agb_zone *z = (const agb_zone *)(SCRATCH + 184);
  const ag_pcm *m = (const ag_pcm *)(SCRATCH + 184 + nz * 24);
  return ag_pcm_slot(slot, b, z, nz, pcm ? m : 0, pcm ? ns : 0);
}
EXPORT("g_pcm_clear") void g_pcm_clear(int slot) { ag_pcm_clear(slot); }
#endif
EXPORT("g_out_r") float *g_out_r(void) { return OR_; }

/* MIDI in: a keyboard (channel 1 a keyboard, 2-16 fingers, as AFTERGLOW reads it) or the pad / the screen (every
   channel a finger) */
EXPORT("g_midi") void g_midi(int s, int d1, int d2) { agp_midi(s, d1, d2); }
EXPORT("g_midi_pad") void g_midi_pad(int s, int d1, int d2) { agp_midi_pad(s, d1, d2); }
EXPORT("g_post") void g_post(int ev, int a, int b) { agp_post(ev, a, b); }

/* ---- settings (the page applies each to both copies) ---------------------------------------------------------- */
EXPORT("g_set") void g_set(int what, int a, float v)
{
  int t = a & 3, iv = (int)(v < 0 ? v - 0.5f : v + 0.5f);
  switch (what) {
  case 1: ag_prm.tr[t].sound = iv; break;                       /* a track's sound */
  case 2: ag_prm.tr[t].m[(a >> 2) % 3] = v; break;              /* a macro: a = track | macro << 2, 0..1 */
  case 3: ag_prm.tr[t].level = v; break;
  case 4: ag_prm.tr[t].pan = v; break;
  case 5: ag_prm.tr[t].mute = iv; break;
  case 10: ag_prm.space = v; break;
  case 11: ag_prm.volume = v; break;
  case 12: ag_prm.feel = iv; break;
  case 13: ag_prm.tempo = v < 40 ? 40 : v > 240 ? 240 : v; break;
  case 14: tone_set(v); break;
  case 15: agp_set.click = iv < 0 || iv >= AGL_CLICKS ? AGL_CLICK_REC : iv; break;   /* the loops' click (AGL_CLICK_*) */
  case 20: agp_set.key = iv % 12; break;
  case 21: agp_set.scale = iv % AGP_SCALES; break;
  case 22: agp_set.grid_oct = iv; break;
  case 23: agp_set.tr_oct[t] = iv; break;
  case 24: agp_set.pad_notes = iv; break;
  case 25: agp_set.slide_rel = iv; break;
  case 26: agp_set.bend = iv; break;
  case 27: agp_set.mpe = iv; break;
  case 28: agp_set.pad_link = iv; break;
  /* Smart Chords, track t */
  case 30: agp_set.ch[t].on = iv; break;
  case 31: agp_set.ch[t].type = iv; break;
  case 32: agp_set.ch[t].cplx = iv; break;
  case 33: agp_set.ch[t].strum = iv; break;
  case 34: agp_set.ch[t].bass = iv; break;
  case 35: agp_set.ch[t].invert = iv; break;
  /* the arp, track t */
  case 40: agp_set.arp[t].on = iv; break;
  case 41: agp_set.arp[t].preset = iv; break;
  case 42: agp_set.arp[t].pattern = iv; break;
  case 43: agp_set.arp[t].density = iv; break;
  case 44: agp_set.arp[t].octaves = iv; break;
  case 45: agp_set.arp[t].latch = iv; break;
  /* an FX slot: a = slot */
  case 50: if (a >= 0 && a < AG_FX_SLOTS) { int l = ag_prm.fx[a].latch; ag_fx_kind_default(iv, &ag_prm.fx[a]); ag_prm.fx[a].latch = l; } break;
  case 51: if (a >= 0 && a < AG_FX_SLOTS) ag_prm.fx[a].x = v; break;
  case 52: if (a >= 0 && a < AG_FX_SLOTS) ag_prm.fx[a].y = v; break;
  case 53: if (a >= 0 && a < AG_FX_SLOTS) ag_prm.fx[a].z = v; break;
  case 54: if (a >= 0 && a < AG_FX_SLOTS) ag_prm.fx[a].latch = iv; break;
  case 60: ag_voice_limit = iv; break;
#ifdef AG_PARTS
  /* (ATELIER Drums) a kit track's parts: 70 on/off; 71..77 a pad's part, a = track | pad << 2 (ag_engine.h AGP_*) */
  case 70: ag_parts_on(t, iv); break;
  case 71: case 72: case 73: case 74: case 75: case 76: case 77: ag_part_set(t, (a >> 2) & 15, what - 71, v); break;
#endif
#ifdef AG_GROOVE
  /* the groove (ag_play.h agp_groove_t): 80 its track, 81 its style, 82 a group's fader (a = the group), 83 SWING,
     84 VARY, 85 its lanes (a bit a pad) */
  case 80: agp_set.gv.track = iv & 3; break;
  case 81: agp_set.gv.style = iv < 0 || iv >= AGG_STYLES ? 0 : iv; break;
  case 82: if (a >= 0 && a < AGG_GROUPS) agp_set.gv.dens[a] = v < 0 ? 0 : v > 1 ? 1 : v; break;
  case 83: agp_set.gv.swing = v < 0 ? 0 : v > 1 ? 1 : v; break;
  case 84: agp_set.gv.vary = v < 0 ? 0 : v > 1 ? 1 : v; break;
  case 85: agp_set.gv.lanes = (uint32_t)iv & 0xFFFFu; break;
#endif
  default: break;
  }
}
EXPORT("g_get") float g_get(int what, int a)
{
  int t = a & 3;
  switch (what) {
  case 1: return (float)ag_prm.tr[t].sound;
  case 2: return ag_prm.tr[t].m[(a >> 2) % 3];
  case 10: return ag_prm.space;
  case 11: return ag_prm.volume;
  case 13: return ag_prm.tempo;
  case 14: return tone;
  case 15: return (float)agp_set.click;
  case 20: return (float)agp_set.key;
  case 21: return (float)agp_set.scale;
  case 30: return (float)agp_set.ch[t].on;
  case 31: return (float)agp_set.ch[t].type;
  case 32: return (float)agp_set.ch[t].cplx;
  case 33: return (float)agp_set.ch[t].strum;
  case 34: return (float)agp_set.ch[t].bass;
  case 35: return (float)agp_set.ch[t].invert;
  case 40: return (float)agp_set.arp[t].on;
  case 41: return (float)agp_set.arp[t].preset;
  case 42: return (float)agp_set.arp[t].pattern;
  case 43: return (float)agp_set.arp[t].density;
  case 44: return (float)agp_set.arp[t].octaves;
  case 45: return (float)agp_set.arp[t].latch;
  case 50: return (float)ag_prm.fx[a % AG_FX_SLOTS].kind;
  case 51: return ag_prm.fx[a % AG_FX_SLOTS].x;
  case 52: return ag_prm.fx[a % AG_FX_SLOTS].y;
  case 53: return ag_prm.fx[a % AG_FX_SLOTS].z;
  case 54: return (float)ag_prm.fx[a % AG_FX_SLOTS].latch;
#ifdef AG_PARTS
  case 70: return (float)ag_parts_are_on(t);
  case 71: case 72: case 73: case 74: case 75: case 76: case 77: return ag_part_get(t, (a >> 2) & 15, what - 71);
#endif
#ifdef AG_GROOVE
  case 80: return (float)agp_set.gv.track;
  case 81: return (float)agp_set.gv.style;
  case 82: return a >= 0 && a < AGG_GROUPS ? agp_set.gv.dens[a] : 0;
  case 83: return agp_set.gv.swing;
  case 84: return agp_set.gv.vary;
  case 85: return (float)agp_set.gv.lanes;
  case 92: return (float)AGG_STYLES;
#endif
  case 90: return (float)AG_VOICES;
  case 91: return (float)AG_FX_SLOTS;
  case 93: return (float)PE_LAST;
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
static float SNAP[16 + AG_VOICES * SNAP_V + AG_FX_SLOTS * 2 + SNAP_TAIL];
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
  return SNAP;
}

/* ---- the loops as bytes (ag_play.h agp_keep_*: the "AGLK" image the FM-1 keeps through a power-off): AFTERGLOW for
   iPad keeps them through a reload. In the copy that plays: g_keep_save puts the image in g_keep_buf (its size; 0 no
   loop; -1 a take or a layer is being laid, or a count-in runs; -2 too big, never: the most is 16 + 344 bytes a track
   + 8 an event of the 8192, 69 KB at 8 tracks); g_keep_load takes the n bytes the page put there (1: the loops are
   back, stopped; 0: refused, and no loop at all). */
#define KEEP_MAX 73728
static uint8_t keep_buf[KEEP_MAX] __attribute__((aligned(8)));
EXPORT("g_keep_buf") uint8_t *g_keep_buf(void) { return keep_buf; }
EXPORT("g_keep_cap") int g_keep_cap(void) { return KEEP_MAX; }
EXPORT("g_keep_save") int g_keep_save(void) { return agp_keep_save(keep_buf, KEEP_MAX); }
EXPORT("g_keep_load") int g_keep_load(int n) { return n > 0 && n <= KEEP_MAX ? agp_keep_load(keep_buf, n) : 0; }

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
  case 0: return agrid.state;
  case 1: return agrid.version;
  case 2: return agrid.held;
  case 3: return (int)agrid.down_n;
  case 4: return (int)agrid.up_n;
  case 5: return (int)agrid.t_down;
  case 6: return apad.linked;
  case 7: return apad.answers;
  case 8: return (int)apad.side_n;
  case 9: return apad.got[APAD_SLIDE_MODE];
  case 10: return apad.got[APAD_MPE];
  case 11: return apad.got[APAD_GRID];
  case 12: return apad.set_done;
  case 13: return (int)apad.sent_n;
  case 14: return (int)apad.heard_n;
  case 15: return (int)agrid.packets;
  case 16: return (int)agrid.resends;
  case 17: return agrid.fail;
  }
  return 0;
}
