/* AFTERGLOW – the groove (the iPad's ATELIER Drums, built with AG_GROOVE): a drummer for a kit track, on the loops'
 * clock. Included once, by ag_play.c, after ag_loops.h (whose clock drives it: clock_start, lp_block, clock_stop).
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * What it plays: a style's two bars of sixteenths, for each kind of drum (its role, ag_engine.h AGR_*) a weight a
 * step, 0 (never) to 9 (the bar's backbone). Four faders say how busy each group is: KICK; SNARE (snares and claps);
 * HATS (closed and open hats, cymbals); PERC (toms, percussion, effects). A step plays when its weight reaches the bar
 * its fader sets (the busier, the lower), so pushing a fader up adds the next most important hits first and the
 * pattern grows the way a drummer's does, never as random notes. An open hat takes its step from the closed one.
 * The pads it plays are its lanes (a bit a pad); several pads of one kind take turns.
 * VARY moves the steps near the bar a little, differently in each bar of a four-bar phrase that then repeats (0: every
 * bar alike), so it breathes without wandering. SWING delays every second sixteenth, up to half a step (a dotted
 * feel). FILL, held, turns the snares and toms into a fill (eighths, then sixteenths, down the toms at the bar's end)
 * while the kick and the hats play on; the bar after it opens with a crash and the kick. A crash also marks every
 * eighth bar when the hats are busy.
 * No `double`, no maths library, no integer division. */

#ifndef AG_PARTS
#error "the groove plays a kit's parts (AG_PARTS)"
#endif
const char *const AGG_STYLE_NAME[AGG_STYLES] = { "BREAK", "STEADY", "FUNK", "HALF", "TRESILLO" };

#define GV_ROLES 8                                   /* KICK SNARE CLAP HAT OPEN CYMBAL TOM PERC (AGR_KICK.. in order) */
#define U_STEP (U_BEAT / 4)                          /* a sixteenth: 6144 units */
/* the styles' weights (made with tools/groove_styles.py: a step list each, so the digits are checked) */
static const char GVW[AGG_STYLES][GV_ROLES][33] = {
  /* BREAK: boom-bap, a breakbeat (the kick on one and the and of three, the snare on two and four, eighth hats) */ {
    "90000004008001029060000000840020",   /* KICK */
    "00009002030090230000902002009034",   /* SNARE */
    "00003000000030000000300000003000",   /* CLAP */
    "72627263726272637262726372627264",   /* HAT */
    "00000000000000000000000000000050",   /* OPEN */
    "30000000000000000000000000000000",   /* CYMBAL */
    "00000000000000000000000000000203",   /* TOM */
    "00030020000300000003000020000030",   /* PERC */
  },
  /* STEADY: four on the floor (house, disco, techno: claps on two and four, open hats on the off-beats) */ {
    "90009001900090209000900090209031",
    "00004000000040000000400000004234",
    "00008000000080000000800000008002",
    "42524252425242524252425242524252",
    "00700070007000700070007000700070",
    "30000000000000000000000000000000",
    "00000000000000000000000000020202",
    "30050040302501403005004030052041",
  },
  /* FUNK: a syncopated kick, ghost notes round the backbeat, sixteenth hats */ {
    "90040060007003009050000500700040",
    "02009003020390320020903003029304",
    "00000000000000000000000000003000",
    "74647464746474647464746474647464",
    "00000000000000500000000000500000",
    "30000000000000000000000000000000",
    "00000000000000000000000000000022",
    "40000030003002004000200030000030",
  },
  /* HALF: half time (the snare on three, hats that roll when they are busy) */ {
    "90000005007000309005003000070300",
    "00000000900000000000000090000023",
    "00000000600000000000000060000000",
    "75757575757575757575757575757575",
    "00000000000000000000003000000000",
    "30000000000000000000000000000000",
    "00000000000000000000000000002200",
    "00000200000003000000020002000000",
  },
  /* TRESILLO: the 3 + 3 + 2 pulse over a steady kick, a clave on the percussion */ {
    "90009000900090009000900090009020",
    "00080080000800800008008000080082",
    "00000030000000300000003000000030",
    "63636363636363636363636363636363",
    "00000000000000000000000000000000",
    "30000000000000000000000000000000",
    "00000000000000000000000000000200",
    "60200060002060000000600060200020",
  },
};
static const uint32_t GV_RATCHET[AGG_STYLES] = { 0, 0, 0, 0xC8088080u, 0 };   /* steps whose hat doubles when the hats are busy */
static const float GV_SCALE[GV_ROLES] = { 1.0f, 1.0f, 0.9f, 0.72f, 0.8f, 0.85f, 0.9f, 0.8f };   /* each role's level */
static const uint8_t GV_GROUP[GV_ROLES] = { AGG_KICK, AGG_SNARE, AGG_SNARE, AGG_HATS, AGG_HATS, AGG_HATS, AGG_PERC, AGG_PERC };

static int gv_st, gv_bar, gv_fill, gv_crash;         /* the step (0..31); bars since it started; FILL held; a crash due */
static int32_t gv_su;                                /* units into the step */
static uint8_t gv_fired;                             /* the step's hit played (bit 0), its double (bit 1) */
static int8_t gv_dpad = -1; static float gv_dvel;    /* the step's double: its pad and strike */
static uint32_t gv_n;                                /* notes it played: their ids */
static uint8_t gv_turn[AGR_N];                       /* each role's turn among its pads */
typedef struct { uint32_t id; int8_t left; } gvoff;  /* a note it played and the steps until it lets go */
#define GV_OFFS 32
static gvoff GVO[GV_OFFS];

static float gv_hash(uint32_t x)                     /* 0..1, the same for the same x */
{
  x *= 2654435761u; x ^= x >> 15; x *= 2246822519u; x ^= x >> 13; x *= 3266489917u; x ^= x >> 16;
  return (float)(x >> 8) * (1.0f / 16777216.0f);
}
static int gv_pads(int t, int role, int8_t *out)     /* the pads of one role in its lanes, lowest first */
{
  int n = 0; uint32_t lanes = agp_set.gv.lanes;
  for (int p = 0; p < 16; p++) if ((lanes >> p) & 1u && ag_part_role(t, p) == role) out[n++] = (int8_t)p;
  return n;
}
static void gv_note_off_all(void)
{
  for (int i = 0; i < GV_OFFS; i++) if (GVO[i].id) { ag_note_off(GVO[i].id, 0.5f); GVO[i].id = 0; }
}
static void gv_step_offs(void)                       /* a step has gone by: the notes whose time is up let go */
{
  for (int i = 0; i < GV_OFFS; i++) if (GVO[i].id && --GVO[i].left <= 0) { ag_note_off(GVO[i].id, 0.5f); GVO[i].id = 0; }
}
#ifdef AG_HUB
/* (AG_HUB, ADR-001) the twin: with gv_cap on, gv_play records the note it would play in glow_note form (the unit
   from the loop's top, in gv_cap_unit) and plays nothing; the screens' copy runs it, never the audio thread. */
static int gv_cap;
static glow_note *gv_cap_out;
static int gv_cap_n, gv_cap_max;
static uint32_t gv_cap_unit, gv_cap_late;            /* (late: how far into its step) */
#endif
static void gv_play(int t, int pad, float vel, int steps, int at)
{
#ifdef AG_HUB
  if (gv_cap) {
    if (gv_cap_n < gv_cap_max) {
      float v = vel < 0.05f ? 0.05f : vel > 1.0f ? 1.0f : vel;
      int v8 = (int)(v * 255.0f + 0.5f);
      glow_note *e = &gv_cap_out[gv_cap_n];
      e->on = gv_cap_unit; e->len = (uint32_t)steps * (uint32_t)U_STEP - gv_cap_late;   /* (it lets go on a step's line, as live) */
      e->note = (uint8_t)(36 + pad); e->vel = (uint8_t)(v8 > 255 ? 255 : v8); e->pad = (uint8_t)pad; e->flags = 0;
    }
    gv_cap_n++; gv_n++;
    return;
  }
#endif
  int k = -1;
  for (int i = 0; i < GV_OFFS && k < 0; i++) if (!GVO[i].id) k = i;
  if (k < 0) { k = 0; ag_note_off(GVO[0].id, 0.5f); }
  uint32_t id = (1u << 16) + (gv_n++ & 65535u);   /* (its own ids, past the touches', chords' and arps') */
  ag_note_delay(at);
  ag_note_on(id, t, 36 + pad, vel < 0.05f ? 0.05f : vel > 1.0f ? 1.0f : vel);
  ag_note_delay(0);
  GVO[k].id = id; GVO[k].left = (int8_t)steps;
  agp_st.gv_hits = agp_st.gv_hits + 1u;
}
static int gv_pick(int t, int role, int8_t *pad)     /* the role's next pad in turn; 0: none in the lanes */
{
  int8_t ps[16]; int n = gv_pads(t, role, ps);
  if (!n) return 0;
  int k = gv_turn[role]; if (k >= n) k = 0;
  *pad = ps[k]; gv_turn[role] = (uint8_t)(k + 1);
  return 1;
}
/* the step's notes, `at` frames into the block */
static void gv_hit(int at)
{
  const agp_groove_t *g = &agp_set.gv;
  int t = g->track & 3, sty = g->style < 0 || g->style >= AGG_STYLES ? 0 : g->style;
  int s16 = gv_st & 15, pbar = gv_bar & 3;
  gv_dpad = -1;
  if (ag_prm.tr[t].mute || !ag_sound_is_kit(ag_prm.tr[t].sound) || !ag_parts_are_on(t)) return;
  float vary = f_clamp(g->vary, 0.0f, 1.0f);
  int open_now = 0, crashed = 0;
  if (gv_crash && s16 == 0) {                        /* the bar after a fill: a crash (or an open hat) and the kick */
    int8_t p;
    gv_crash = 0;
    if (gv_pick(t, AGR_CYMBAL, &p) || gv_pick(t, AGR_OPEN, &p)) gv_play(t, p, 0.9f, 2, at);
    if (g->dens[AGG_KICK] > 0.001f && gv_pick(t, AGR_KICK, &p)) gv_play(t, p, 0.95f, 1, at);
    crashed = open_now = 1;
  }
  /* the open hat first (it takes its step from the closed one), then the rest */
  static const uint8_t ORDER[GV_ROLES] = { 4, 0, 1, 2, 3, 5, 6, 7 };
  for (int k = 0; k < GV_ROLES; k++) {
    int ri = ORDER[k], role = AGR_KICK + ri, grp = GV_GROUP[ri];
    float d = f_clamp(g->dens[grp], 0.0f, 1.0f);
    if (d <= 0.001f) continue;
    if (gv_fill && (role == AGR_SNARE || role == AGR_CLAP || role == AGR_TOM)) continue;   /* (the fill's, below) */
    if (crashed && (role == AGR_KICK || role == AGR_CYMBAL || role == AGR_OPEN)) continue;
    if (role == AGR_HAT && open_now) continue;
    int w = GVW[sty][ri][gv_st] - '0';
    if (role == AGR_CYMBAL && (gv_bar & 7)) w = 0;  /* (a crash every eighth bar at most) */
    if (w <= 0) continue;
    float j = vary * 2.5f * (2.0f * gv_hash((uint32_t)(sty * 7919 + ri * 104729 + gv_st * 31 + pbar * 1299709)) - 1.0f);
    if ((float)w + j < 10.0f * (1.0f - d)) continue;
    int8_t p;
    if (!gv_pick(t, role, &p)) {
      if (role != AGR_PERC) continue;
      if (!gv_pick(t, AGR_FX, &p) && !gv_pick(t, AGR_NONE, &p)) continue;   /* (percussion: the effects and the rest too) */
    }
    float vel = (0.3f + 0.7f * (float)w * (1.0f / 9.0f)) * GV_SCALE[ri];
    vel *= 1.0f + 0.12f * (gv_hash((uint32_t)(gv_n * 2246822519u + 77u)) - 0.5f);   /* (a hand's unevenness) */
    gv_play(t, p, vel, role == AGR_OPEN || role == AGR_CYMBAL ? 2 : 1, at);
    if (role == AGR_OPEN) open_now = 1;
    if (role == AGR_HAT && d >= 0.75f && (GV_RATCHET[sty] >> gv_st) & 1u) { gv_dpad = p; gv_dvel = vel * 0.7f; }
  }
  if (gv_fill) {                                     /* the fill: eighths, sixteenths, then down the toms */
    float d = f_clamp(g->dens[AGG_SNARE], 0.0f, 1.0f), dp = f_clamp(g->dens[AGG_PERC], 0.0f, 1.0f);
    int8_t toms[16]; int nt = (dp > 0.001f || d > 0.001f) ? gv_pads(t, AGR_TOM, toms) : 0;
    int8_t p;
    if (s16 >= 12 && nt) {
      int pos = s16 - 12, i = nt - 1 - ((pos * nt) >> 2);
      gv_play(t, toms[i < 0 ? 0 : i], 0.78f + 0.06f * (float)pos, 1, at);
    } else if (d > 0.001f && (s16 >= 8 || !(s16 & 1)) && gv_pick(t, AGR_SNARE, &p)) {
      float v = s16 < 8 ? 0.42f + 0.03f * (float)s16 : 0.6f + 0.06f * (float)(s16 - 8);
      gv_play(t, p, v, 1, at);
    }
  }
}
/* the clock starts: the groove from its top */
static void gv_top(void)
{
  gv_st = 0; gv_su = 0; gv_bar = 0; gv_fired = 0; gv_dpad = -1; gv_crash = 0;
  for (int r = 0; r < AGR_N; r++) gv_turn[r] = 0;
}
/* the clock runs already (the loops play): the groove joins it where it is (pos: the clock, units from its top) */
static void gv_join(int32_t pos)
{
  int32_t step = (int32_t)((float)pos * (1.0f / (float)U_STEP));
  if (step < 0) step = 0;
  gv_su = pos - step * U_STEP;
  while (gv_su >= U_STEP) { gv_su -= U_STEP; step++; }
  while (gv_su < 0) { gv_su += U_STEP; step--; }
  gv_st = step & 31; gv_bar = step >> 4;
  gv_fired = gv_su > 0 ? 3 : 0; gv_dpad = -1; gv_crash = 0;   /* (a step already begun: its hit is past) */
}
static void gv_halt(void) { gv_note_off_all(); gv_run = 0; gv_dpad = -1; agp_st.gv_run = 0; agp_st.gv_step = -1; }
/* the block's du units of the clock (fpu frames a unit): the hits that fall in them */
static void gv_block(int32_t du, float fpu)
{
  if (!gv_run) return;
  float sw = f_clamp(agp_set.gv.swing, 0.0f, 1.0f);
  int32_t done = 0;
  while (done < du) {
    int32_t h0 = (gv_st & 1) ? (int32_t)(sw * 0.5f * (float)U_STEP) : 0;   /* the step's hit: an odd one swung */
    int32_t h1 = h0 + ((U_STEP - h0) >> 1);                            /* its double, halfway to the next step */
    int32_t end = gv_su + (du - done);
#ifdef AG_HUB
    const uint32_t cap_base = ((uint32_t)gv_bar * 16u + (uint32_t)(gv_st & 15)) * (uint32_t)U_STEP;
    gv_cap_unit = cap_base + (uint32_t)h0; gv_cap_late = (uint32_t)h0;
#endif
    if (!(gv_fired & 1) && h0 >= gv_su && h0 < end) { gv_hit((int)((float)(done + h0 - gv_su) * fpu)); gv_fired |= 1; }
    if (!(gv_fired & 2) && gv_dpad >= 0 && h1 >= gv_su && h1 < end) {
#ifdef AG_HUB
      gv_cap_unit = cap_base + (uint32_t)h1; gv_cap_late = (uint32_t)h1;
#endif
      gv_play(agp_set.gv.track & 3, gv_dpad, gv_dvel, 1, (int)((float)(done + h1 - gv_su) * fpu));
      gv_fired |= 2;
    }
    int32_t left = U_STEP - gv_su;
    if (left > du - done) { gv_su += du - done; break; }
    done += left; gv_su = 0; gv_fired = 0; gv_dpad = -1;
    gv_st = (gv_st + 1) & 31;
    if (!(gv_st & 15)) gv_bar++;
    gv_step_offs();
  }
  agp_st.gv_run = 1; agp_st.gv_step = gv_st; agp_st.gv_bar = gv_bar; agp_st.gv_fill = gv_fill;
}
/* PE_GROOVE: play (the clock starts, or the groove joins it), or stop (the clock too when no loop plays) */
static void gv_transport(int on)
{
  if (on) {
    if (gv_run) return;
    gv_run = 1;
    if (!tp_run && tp_cin <= 0) clock_start();
    else if (tp_run) gv_join(tp_pos);
    else gv_top();                                   /* (a count-in runs: the groove starts with the clock) */
    agp_st.gv_run = 1;
    return;
  }
  if (!gv_run) return;
  gv_halt();
  if (!lp_any() && rec_t < 0) { tp_run = 0; tp_cin = 0; }
}
static void gv_fill_set(int on)
{
  if (on) { gv_fill = 1; gv_crash = 0; }
  else if (gv_fill) { gv_fill = 0; if (gv_run) gv_crash = 1; }
  agp_st.gv_fill = gv_fill;
}
void agp_groove_defaults(void)
{
  agp_groove_t *g = (agp_groove_t *)&agp_set.gv;
  g->track = 1; g->style = 0; g->dens[AGG_KICK] = 0.6f; g->dens[AGG_SNARE] = 0.6f; g->dens[AGG_HATS] = 0.5f;
  g->dens[AGG_PERC] = 0.2f; g->swing = 0; g->vary = 0.25f; g->lanes = 0xFFFFu;
}
static void gv_init(void)
{
  agp_groove_defaults();
  gv_run = 0; gv_fill = 0; gv_crash = 0; gv_n = 0; gv_top();
  for (int i = 0; i < GV_OFFS; i++) GVO[i].id = 0;
  agp_st.gv_run = 0; agp_st.gv_step = -1; agp_st.gv_bar = 0; agp_st.gv_fill = 0; agp_st.gv_hits = 0;
}
