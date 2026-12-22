/* AFTERGLOW for the FM-1 – the app: the panel, the screen and the pad's link, around the player and the sound engine.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * Part of fm1-base's one compilation unit (device/unity.c, host/plat_host.c), after the platform: its drawing (gfx.c),
 * the screen reader (announce.c), the keys' touch (lib/touch.c) and the Bluetooth device helper (lib/btdev.c) are in
 * scope. The sound engine (ag_engine.c), the player (ag_play.c), the pad's setup (ag_pad.c) and its program (ag_grid.c)
 * are units of their own.
 *
 * Who does what: the audio interrupt reads MIDI and runs the player and the engine (app_render); the 1 kHz tick reads
 * the keys and posts what they did to the player (app_tick, agp_post); the main loop reads the rest of the panel, owns
 * the settings, sets the pad up and paints it, and draws.
 *
 * What it is: NOISE's idea on the FM-1. Four tracks, each a sound with two colours of its own; the pad and the keys
 * play the selected one; the pad shows it in its colours (a melodic sound: a gradient through the octave, the root
 * white; a kit: a colour a drum); the side button steps the tracks. Three macros a sound, named for what they do.
 * FX (0.3): Studio's fourteen touch effects in seven slots; FX opens their page, the top row's keys punch them in.
 * SEQ and ARP (0.3): Studio's Smart Chords and its three-layer arp, a set each track; a tap turns them on or off, held
 * they open their page. */
#include <stddef.h>
#include "ag_engine.h"
#include "ag_play.h"
#include "ag_pad.h"
#include "ag_grid.h"
#include "ag_stick.h"
#if FM1B_USB_DRIVE
#include "fatfs/ff.h"
#endif

/* ---------------------------------------------------------------- settings --- */
#define GW_MAGIC 0x31574741u             /* "AGW1": the settings record; another magic loads the defaults */
typedef struct {
    uint8_t sound, m[3], level, pan, mute;   /* a sound; its three macros, LEVEL and PAN 0..100 (50: as made, C) */
    int8_t oct;                          /* the track's octave, -2..2 */
} gw_track_t;
typedef struct {                         /* a track's Smart Chords and arp (ag_play.h agp_chords_t, agp_arp_t) */
    uint8_t ch_on, ch_type, ch_cplx, ch_bass, ch_inv;
    int8_t ch_strum;                     /* -100..100 */
    uint8_t arp_on, arp_preset, arp_pat, arp_dens, arp_oct, arp_latch;
} gw_mods_t;
typedef struct {                         /* (0.7) a track's arp layers as the pad's ARP screen moved them on (agp_arp_t) */
    int8_t hits[AGA_LAYERS];             /* hits added to a layer, on top of DENSITY (below 0: taken off), -32..32 */
    uint8_t turn[AGA_LAYERS];            /* its hits turned this many steps later, 0..31 */
    uint8_t mute, rsv;                   /* bit l: layer l is silent */
} gw_lanes_t;
typedef struct {
    uint32_t magic;
    gw_track_t tr[AG_TRACKS];
    uint8_t space, tempo, key, scale, pad_notes, feel, kpage, key_press;
    uint8_t mpe, bend, slide_abs, ble_off, auto_link, usb_host;
    uint8_t click;                       /* (0.4) the loops' click: AGL_CLICK_* (0, RECORDING: where 0.3 kept a zero) */
    uint8_t rsv1;
    int8_t octave, grid_oct, curve, sens;
    char pad_name[21];                   /* the pad last linked by Bluetooth: looked for at power-on */
    uint8_t rsv2[3];
    uint8_t fx[AG_FX_SLOTS][4];          /* (0.3) the FX slots: an effect (ag_fx.h FX_*), its X, Y and Z 0..100. A latch is
                                            not kept: an effect never comes on by itself at power-on */
    gw_mods_t md[AG_TRACKS];             /* (0.3) each track's Smart Chords and arp */
    gw_lanes_t ln[AG_TRACKS];            /* (0.7) each track's arp layers as the ARP screen moved them on */
} gw_set_t;
#define GW_SET_02 ((int)offsetof(gw_set_t, fx))   /* the record as 0.1 and 0.2 saved it: kept, the FX slots as they come */
#define GW_SET_03 ((int)offsetof(gw_set_t, md))   /* as the FX page's first build saved it: chords and arps as they come */
#define GW_SET_06 ((int)offsetof(gw_set_t, ln))   /* as 0.3 to 0.6 saved it: the arps' layers as their presets make them */
typedef char gw_set_06_is_156[GW_SET_06 == 156 ? 1 : -1];   /* (0.3 to 0.6 saved 156 bytes: they still load) */
static gw_set_t gw_set;
static uint8_t gw_dirty;                 /* changed since the last save: SAVE is lit */
static volatile uint8_t gw_tick_on;      /* the tick reads (app_ui_init: once the keys' readings are set up) */

enum { GW_PG_MAIN, GW_PG_LINK, GW_PG_SETUP, GW_PG_N, GW_PG_CHECK = GW_PG_N, GW_PG_STICK };   /* (PAD CHECK: HOME held;
                                                       * STICK: SETUP's USB STICK row) */
enum { GW_KP_SOUND, GW_KP_MIX, GW_KP_KEY, GW_KP_FX, GW_KP_CHORDS, GW_KP_ARP, GW_KP_N };
static const char *const GW_KP_NAME[GW_KP_N] = {"SOUND", "MIX", "KEY", "FX", "CHORDS", "ARP"};
#define GW_KP_MOD(p) ((p) >= GW_KP_FX)          /* a module's page (FX, CHORDS, ARP): its own button opens it, SELECT is its */
#define GW_HOLD_MS 400u                  /* SEQ, ARP held this long: their page */
#define GW_FX_K0 (NKEYS - AG_FX_SLOTS)   /* the top row's seven keys (C#5..G5, no pressure): the FX page's slots */
#define GW_TEMPO_LO 60
#define GW_TEMPO_HI 180
#define GW_ROWS 7                        /* rows of a list page */
#define GW_ROW_H 22
#define GW_SIDE_TAP 500u                 /* ms: the side button let go sooner is a tap (the next track) */

static struct {
    char msg[2][24];                     /* a short message over the header */
    uint32_t msg_until;
    uint32_t keys, btn;                  /* held at the last input (the keys: at the last tick, app_tick's) */
    uint8_t prs[NKEYS];                  /* each key's pressure as last sent */
    uint8_t page, row, top;              /* the page; SETUP's row, and the first row shown */
    uint8_t all;                         /* draw everything again */
    uint8_t started, usb_on;
    uint8_t fx_used;                     /* FX went with another control while it was down */
    uint8_t arp_long, seq_long;          /* ARP, SEQ held long enough: their page opened (the let-go is not a tap) */
    uint8_t home_long;                   /* HOME held long enough: PAD CHECK opened */
    uint8_t fx_cur, fx_lat, kp_back;     /* the FX page: the slot its knobs edit, the slots latched (a bit each); the
                                            knobs' page before a module's page opened */
    uint32_t fx_n;                       /* the tick's slot touches, as last seen */
    uint32_t say_n;                      /* the player's message last shown */
    uint32_t knob_t[4];                  /* when each knob was last turned: its value is lit for a moment */
    uint32_t hunt_until;                 /* the remembered pad is looked for until then (0: not) */
    uint32_t pad_t, sta_t, calm_t;       /* the picture's and the status lines' last draw; the last look at the load */
    uint32_t surf_n, surf_t;             /* MIDI messages from a pad, and when their count last moved */
    uint32_t side_n;                     /* the pad's side button presses passed on to the player */
    uint32_t home_t, arp_t, seq_t;       /* when HOME, ARP, SEQ went down (0: not held) */
    uint32_t save_t;                     /* (0.9) when SAVE went down (0: not held); held long enough: the loops kept */
    uint8_t save_long;
    uint32_t ch_n, ch_t;                 /* the player's chords, as last seen, and when the last one came (it flashes) */
    uint32_t h_head, h_pad, h_knob, h_sta, h_stb, h_tile[AG_TRACKS], h_row[GW_ROWS];   /* what each strip shows */
    uint32_t leds;                       /* the buttons' bright lights last set (a test reads them) */
} gw_ui;

/* the tick's (app_tick): the top-row keys that went down as FX slots (their let-go is the slot's too, whatever the page
   is by then), the slot touches counted and the last slot touched (the main loop makes it the FX page's) */
static volatile uint32_t gw_fxk, gw_fx_tn;
static volatile uint8_t gw_fx_tl;

static void gw_post(int ev, int a, int b)    /* the main loop's word to the player: the tick (app_tick) posts too, */
{                                            /* and the queue has one writer at a time */
    uint32_t f = plat_lock();
    agp_post(ev, a, b);
    plat_unlock(f);
}

/* ------------------------------------------------------------------- text --- */
#define GW_TXT 96u                       /* a line of text: the longest is what a screen reader hears of the page */
typedef struct {
    char t[GW_TXT];
    uint32_t n;
} gw_txt;
static void gw_t0(gw_txt *x)
{
    x->n = 0;
    x->t[0] = 0;
}
static void gw_ts(gw_txt *x, const char *s)
{
    while (s && *s && x->n < GW_TXT - 1u)
        x->t[x->n++] = *s++;
    x->t[x->n] = 0;
}
static void gw_ti(gw_txt *x, int32_t v)      /* signed, no padding */
{
    char t[12];
    int n = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    do
        t[n++] = (char)('0' + u % 10u);
    while ((u /= 10u) && n < 11);
    if (v < 0 && x->n < GW_TXT - 1u)
        x->t[x->n++] = '-';
    while (n && x->n < GW_TXT - 1u)
        x->t[x->n++] = t[--n];
    x->t[x->n] = 0;
}
static void gw_tsigned(gw_txt *x, int32_t v)  /* +2, -1, 0 */
{
    if (v > 0)
        gw_ts(x, "+");
    gw_ti(x, v);
}
static int gw_same(const char *a, const char *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}
static uint32_t gw_slen(const char *s)   /* (0.10) strlen and strcmp: the FM-1's build has no C library's */
{
    uint32_t n = 0;
    while (s[n])
        n++;
    return n;
}
static int gw_scmp(const char *a, const char *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return (int)(uint8_t)*a - (int)(uint8_t)*b;
}
static uint32_t gw_h(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }
static uint32_t gw_hs(uint32_t h, const char *s)
{
    while (*s)
        h = gw_h(h, (uint8_t)*s++);
    return gw_h(h, 0xFFu);
}
static void gw_track_text(gw_txt *t, int tr)         /* "TRACK 2" */
{
    gw_ts(t, "TRACK ");
    gw_ti(t, tr + 1);
}

/* ------------------------------------------------------------------ sound --- */
static float gw_l[APP_BLOCK], gw_r[APP_BLOCK];
static float gw_gain;                    /* glides to MASTER: no step at a block's edge */
static uint8_t gw_two;                   /* the second core runs */
static volatile uint32_t gw_over_n;      /* blocks that took too long */
static volatile uint8_t gw_speaker;      /* nothing in the headphone jack: the built-in speaker plays, and it plays the left
                                            channel only (measured on Evan's FM-1 12-10: PAN R50 silent), so the render goes
                                            out as one channel, both sides the same (the USB recording too) */

static void gw_job(uint32_t arg)         /* the second core's share: six voices, into a bus of their own */
{
    (void)arg;
    ag_block_voices(AG_SPLIT, AG_VOICES, 1);
}

/* The pad's link, as the main loop sees it (gw_pad): where the pad is, and whether it is a ROLI pad that AFTERGLOW set
 * up (then every channel of it is a finger: agp_midi_pad). The render reads them. */
static volatile uint32_t gw_pad_to;      /* TO_BLE_DEV (Bluetooth), TO_USB (the port a host), 0: no pad linked */
static volatile int32_t gw_pad_set;
/* What the pad says in SysEx (its settings, its side button, its program's events) is put together here, a USB-MIDI
 * packet at a time, and handed to the main loop whole (ag_pad.c runs there): a ring the render writes, the main loop reads */
#define GW_SX_N 16u                      /* (0.5: a screen of ours sends every touch; room for a burst of them) */
#define GW_SX_LEN 96u                    /* (a settings reply is about 30 bytes; anything longer is not one of ours) */
static uint8_t gw_sx[GW_SX_N][GW_SX_LEN], gw_sx_len[GW_SX_N], gw_sx_cur[GW_SX_LEN], gw_sx_bad;
static uint32_t gw_sx_n;
static volatile uint32_t gw_sx_w, gw_sx_r;
static void gw_sx_in(uint32_t pkt, uint32_t cin)
{
    uint32_t k, nb = cin == 4u || cin == 7u ? 3u : cin == 6u ? 2u : 1u;
    for (k = 0; k < nb; k++) {
        uint8_t b = (uint8_t)(pkt >> (8u + 8u * k));
        if (b == 0xF0u) {
            gw_sx_n = 0;
            gw_sx_bad = 0;
        } else if (!gw_sx_n && b != 0xF7u) {
            return;                                  /* (not inside one: a lone system common) */
        }
        if (gw_sx_n < GW_SX_LEN)
            gw_sx_cur[gw_sx_n++] = b;
        else
            gw_sx_bad = 1;
        if (b == 0xF7u) {
            if (!gw_sx_bad && gw_sx_n > 2u && gw_sx_w - gw_sx_r < GW_SX_N) {
                uint32_t i, w = gw_sx_w % GW_SX_N;
                for (i = 0; i < gw_sx_n; i++)
                    gw_sx[w][i] = gw_sx_cur[i];
                gw_sx_len[w] = (uint8_t)gw_sx_n;
                gw_sx_w = gw_sx_w + 1u;
            }
            gw_sx_n = 0;
            return;
        }
    }
}

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t pkt, i;
    int port, on2, mono = ag_prm.speaker != 0;   /* (the speaker alone: not with headphones, nor while a computer records) */
    float gain = (float)master_q12 * (8300000.0f / 4096.0f), gm;
    if (n > APP_BLOCK)
        n = APP_BLOCK;
    agp_block((int)n);                               /* the panel's events */
    while (plat_midi_in(&pkt, &port)) {              /* then the pad: every finger's notes and moves */
        uint32_t st = (pkt >> 8) & 0xFFu, cin = pkt & 15u, to = gw_pad_to;
        int pad = to && (plat_midi_in_from() & to);
        if (cin >= 4u && cin <= 7u) {                /* SysEx: the pad's answers */
            if (pad)
                gw_sx_in(pkt, cin);
        } else if (st >= 0x80u && st < 0xF0u) {
            if (pad && gw_pad_set)
                agp_midi_pad((int)st, (int)((pkt >> 16) & 0x7Fu), (int)((pkt >> 24) & 0x7Fu));
            else
                agp_midi((int)st, (int)((pkt >> 16) & 0x7Fu), (int)((pkt >> 24) & 0x7Fu));
        }
    }
    gm = gain > gw_gain ? gain : gw_gain;             /* MASTER as it is or where it glides to, the louder: the speaker's voice
                                                        runs before it, so it limits only what would clip at the output */
    ag_prm.room = gm * 16.0f > 8300000.0f ? 8300000.0f / gm : 16.0f;
    ag_block_begin((int)n);
    on2 = gw_two && plat_cpu2_on() && plat_cpu2_run(gw_job, 0);
    ag_block_voices(0, AG_SPLIT, 0);
    if (!on2 || plat_cpu2_wait() != 0)
        gw_job(0);                                   /* one core: its share here */
    ag_block_end(gw_l, gw_r);
    for (i = 0; i < n; i++) {
        float l, r;
        gw_gain += (gain - gw_gain) * 0.004f;
        l = gw_l[i] * gw_gain;
        r = gw_r[i] * gw_gain;
        if (mono)                                    /* (the speaker: what is panned right and the echo's right repeats too) */
            l = r = 0.5f * (l + r);
        lr[2 * i] = (int32_t)(l > 8388000.0f ? 8388000.0f : l < -8388000.0f ? -8388000.0f : l);
        lr[2 * i + 1] = (int32_t)(r > 8388000.0f ? 8388000.0f : r < -8388000.0f ? -8388000.0f : r);
    }
}

void app_overload(void)                  /* audio interrupt: a block took over 90 % of its time */
{
    gw_over_n = gw_over_n + 1u;
    if (ag_voice_limit > 3)
        ag_voice_limit = ag_voice_limit - 1;
}

/* the development readout (F0 7D 4C 47 F7): the load now and its peak since the last readout, the voices sounding,
 * the limit, the blocks that ran over and the xruns since the start. Main loop */
static uint32_t gw_cpu_peak;
void app_log(void (*line)(const char *t))
{
    gw_txt t;
    gw_t0(&t);
    gw_ts(&t, "ag cpu ");
    gw_ti(&t, (int32_t)plat_cpu_pct());
    gw_ts(&t, " peak ");
    gw_ti(&t, (int32_t)gw_cpu_peak);
    gw_ts(&t, " voices ");
    gw_ti(&t, ag_st.voices);
    line(t.t);
    gw_t0(&t);
    gw_ts(&t, "ag limit ");
    gw_ti(&t, ag_voice_limit);
    gw_ts(&t, " over ");
    gw_ti(&t, (int32_t)gw_over_n);
    gw_ts(&t, " xruns ");
    gw_ti(&t, (int32_t)plat_xruns());
    gw_ts(&t, " two ");
    gw_ti(&t, gw_two);
    line(t.t);
    gw_cpu_peak = plat_cpu_pct();
}

void app_panic(void) { gw_post(PE_PANIC, 0, 0); }

/* --------------------------------------------------------------- settings --- */
static void gw_fx_put(int i, const ag_fx_slot *f)    /* a slot's effect and macros into the settings */
{
    gw_set.fx[i][0] = (uint8_t)f->kind;
    gw_set.fx[i][1] = (uint8_t)(f->x * 100.0f + 0.5f);
    gw_set.fx[i][2] = (uint8_t)(f->y * 100.0f + 0.5f);
    gw_set.fx[i][3] = (uint8_t)(f->z * 100.0f + 0.5f);
}
static void gw_fx_default(int i)         /* a slot as AFTERGLOW comes: filters to the left, tails to the right */
{
    ag_fx_slot f;
    ag_fx_default(i, &f);
    gw_fx_put(i, &f);
}

static void gw_md_default(int i)          /* a track's chords and arp as AFTERGLOW comes: both off, Smart triads turned to
                                            the chord before, Studio's WONKY RHYTHM */
{
    gw_mods_t *m = &gw_set.md[i & 3];
    memset(m, 0, sizeof *m);
    m->ch_type = AGC_SCALE;
    m->ch_cplx = AGC_TRIAD;
    m->ch_inv = 1;
    m->arp_preset = AGA_PRESETS - 1;
    m->arp_pat = AGA_PRESET;
    m->arp_dens = 50;
    m->arp_oct = 1;
}

static void gw_defaults(void)
{
    static const uint8_t SND[AG_TRACKS] = {0, 10, 21, 28};   /* AFTERGLOW, SUB PRESS, WARM PAD, GLOW 808 */
    static const uint8_t PAN[AG_TRACKS] = {46, 50, 54, 50};
    uint32_t i;
    memset(&gw_set, 0, sizeof gw_set);
    gw_set.magic = GW_MAGIC;
    for (i = 0; i < AG_TRACKS; i++) {
        gw_track_t *p = &gw_set.tr[i];
        p->sound = SND[i];
        p->m[0] = p->m[1] = p->m[2] = 50;
        p->level = 80;
        p->pan = PAN[i];
    }
    gw_set.space = 50;
    gw_set.tempo = 100;
    gw_set.scale = 1;                                        /* C MINOR, every note on the pad, the scale lit (NOISE) */
    gw_set.key_press = 1;
    gw_set.auto_link = 1;
    for (i = 0; i < AG_FX_SLOTS; i++)
        gw_fx_default((int)i);
    for (i = 0; i < AG_TRACKS; i++)
        gw_md_default((int)i);
}

static uint8_t gw_lim(uint32_t v, uint32_t max) { return (uint8_t)(v > max ? max : v); }
static int8_t gw_lim8(int32_t v, int32_t lo, int32_t hi) { return (int8_t)(v < lo ? lo : v > hi ? hi : v); }

static void gw_load(void)                /* the saved settings, or the defaults when there are none or they are wrong */
{
    uint32_t i;
    int n = plat_store_load(OBJ_SETTINGS, &gw_set, sizeof gw_set);
    if ((n != (int)sizeof gw_set && n != GW_SET_06 && n != GW_SET_03 && n != GW_SET_02) || gw_set.magic != GW_MAGIC) {
        gw_defaults();
        return;
    }
    for (i = 0; i < AG_TRACKS; i++) {
        gw_mods_t *m = &gw_set.md[i];
        gw_lanes_t *ln = &gw_set.ln[i];
        int l;
        if (n <= GW_SET_03)                          /* (saved before chords and arps were in it) */
            gw_md_default((int)i);
        if (n < (int)sizeof gw_set)                  /* (saved before the ARP screen: every layer as its preset has it) */
            memset(ln, 0, sizeof *ln);
        for (l = 0; l < AGA_LAYERS; l++) {
            ln->hits[l] = gw_lim8(ln->hits[l], -32, 32);
            ln->turn[l] = gw_lim(ln->turn[l], 31);
        }
        ln->mute &= (1u << AGA_LAYERS) - 1u;
        m->ch_on = gw_lim(m->ch_on, 1);
        m->ch_type = gw_lim(m->ch_type, AGC_TYPES - 1);
        m->ch_cplx = gw_lim(m->ch_cplx, AGC_CPLX - 1);
        m->ch_bass = gw_lim(m->ch_bass, 1);
        m->ch_inv = gw_lim(m->ch_inv, 2);
        m->ch_strum = gw_lim8(m->ch_strum, -100, 100);
        m->arp_on = gw_lim(m->arp_on, 1);
        m->arp_preset = gw_lim(m->arp_preset, AGA_PRESETS - 1);
        m->arp_pat = gw_lim(m->arp_pat, AGA_PATS - 1);
        m->arp_dens = gw_lim(m->arp_dens, 100);
        m->arp_oct = (uint8_t)clamp((int32_t)m->arp_oct, 1, 4);
        m->arp_latch = gw_lim(m->arp_latch, 1);
    }
    for (i = 0; i < AG_FX_SLOTS; i++) {
        if (n == GW_SET_02)                          /* (saved by 0.1 or 0.2: no slots in it) */
            gw_fx_default((int)i);
        gw_set.fx[i][0] = gw_lim(gw_set.fx[i][0], FX_N - 1);
        gw_set.fx[i][1] = gw_lim(gw_set.fx[i][1], 100);
        gw_set.fx[i][2] = gw_lim(gw_set.fx[i][2], 100);
        gw_set.fx[i][3] = gw_lim(gw_set.fx[i][3], 100);
    }
    for (i = 0; i < AG_TRACKS; i++) {
        gw_track_t *p = &gw_set.tr[i];
        p->sound = gw_lim(p->sound, (uint32_t)ag_sound_count() - 1u);
        p->m[0] = gw_lim(p->m[0], 100);
        p->m[1] = gw_lim(p->m[1], 100);
        p->m[2] = gw_lim(p->m[2], 100);
        p->level = gw_lim(p->level, 100);
        p->pan = gw_lim(p->pan, 100);
        p->mute = gw_lim(p->mute, 1);
        p->oct = gw_lim8(p->oct, -2, 2);
    }
    gw_set.space = gw_lim(gw_set.space, 100);
    gw_set.tempo = (uint8_t)clamp((int32_t)gw_set.tempo, GW_TEMPO_LO, GW_TEMPO_HI);
    gw_set.key = gw_lim(gw_set.key, 11);
    gw_set.scale = gw_lim(gw_set.scale, AGP_SCALES - 1);
    gw_set.pad_notes = gw_lim(gw_set.pad_notes, 1);
    gw_set.feel = gw_lim(gw_set.feel, 2);
    gw_set.kpage = gw_lim(gw_set.kpage, GW_KP_N - 1);
    gw_set.key_press = gw_lim(gw_set.key_press, 1);
    gw_set.mpe = gw_lim(gw_set.mpe, 2);
    gw_set.bend = gw_lim(gw_set.bend, 5);
    gw_set.slide_abs = gw_lim(gw_set.slide_abs, 1);
    gw_set.ble_off = gw_lim(gw_set.ble_off, 1);
    gw_set.auto_link = gw_lim(gw_set.auto_link, 1);
    gw_set.usb_host = gw_lim(gw_set.usb_host, 1);
    gw_set.click = gw_lim(gw_set.click, AGL_CLICKS - 1);
    gw_set.octave = gw_lim8(gw_set.octave, -2, 2);
    gw_set.grid_oct = gw_lim8(gw_set.grid_oct, -2, 2);
    gw_set.curve = gw_lim8(gw_set.curve, -5, 5);
    gw_set.sens = gw_lim8(gw_set.sens, -5, 5);
    gw_set.pad_name[20] = 0;
}

/* the settings to the player and the engine */
static void gw_apply(void)
{
    uint32_t i;
    agp_set.key_press = gw_set.key_press;
    agp_set.octave = gw_set.octave;
    agp_set.mpe = gw_set.mpe;
    agp_set.bend = gw_set.bend;
    agp_set.slide_abs = gw_set.slide_abs;
    agp_set.key = gw_set.key;
    agp_set.scale = gw_set.scale;
    agp_set.grid_oct = gw_set.grid_oct;
    agp_set.pad_notes = gw_set.pad_notes;
    agp_set.click = gw_set.click;
    for (i = 0; i < AG_TRACKS; i++) {
        const gw_track_t *s = &gw_set.tr[i];
        ag_track_prm *p = &ag_prm.tr[i];
        p->sound = s->sound;
        p->m[0] = (float)s->m[0] * 0.01f;
        p->m[1] = (float)s->m[1] * 0.01f;
        p->m[2] = (float)s->m[2] * 0.01f;
        p->level = (float)s->level * 0.01f;
        p->pan = ((float)s->pan - 50.0f) * 0.02f;
        p->mute = s->mute;
        agp_set.tr_oct[i] = s->oct;
    }
    for (i = 0; i < AG_TRACKS; i++) {                /* chords and arps (the player reads them each block) */
        const gw_mods_t *m = &gw_set.md[i];
        agp_chords_t *c = &agp_set.ch[i];
        agp_arp_t *a = &agp_set.arp[i];
        c->type = m->ch_type;
        c->cplx = m->ch_cplx;
        c->strum = m->ch_strum;
        c->bass = m->ch_bass;
        c->invert = m->ch_inv;
        c->on = m->ch_on;
        a->preset = m->arp_preset;
        a->pattern = m->arp_pat;
        a->density = m->arp_dens;
        a->octaves = m->arp_oct;
        a->latch = m->arp_latch;
        for (int l = 0; l < AGA_LAYERS; l++) {      /* (0.7) the ARP screen's moves */
            a->lhits[l] = gw_set.ln[i].hits[l];
            a->lturn[l] = gw_set.ln[i].turn[l];
        }
        a->lmute = gw_set.ln[i].mute;
        a->on = m->arp_on;
    }
    for (i = 0; i < AG_FX_SLOTS; i++) {              /* the FX slots (the engine reads them each block) */
        ag_fx_slot *f = &ag_prm.fx[i];
        f->kind = gw_set.fx[i][0];
        f->x = (float)gw_set.fx[i][1] * 0.01f;
        f->y = (float)gw_set.fx[i][2] * 0.01f;
        f->z = (float)gw_set.fx[i][3] * 0.01f;
        f->latch = (int32_t)((gw_ui.fx_lat >> i) & 1u);
    }
    ag_prm.space = (float)gw_set.space * 0.01f;
    ag_prm.volume = 0.8f;                            /* (MASTER is the volume) */
    ag_prm.feel = gw_set.feel;
    ag_prm.tempo = (float)gw_set.tempo;
}

static int gw_store(void)                /* 0 = saved (a save stops the sound for a moment: only when asked) */
{
    int rc = plat_store_save(OBJ_SETTINGS, &gw_set, sizeof gw_set);
    if (rc == 0)
        gw_dirty = 0;
    return rc;
}

int gw_ble_off(void) { return gw_set.ble_off; }

/* ------------------------------------------------------------ the sample bank --- */
/* A bank (ag_bank.h: a person's own sounds, made into instruments by tools/bank on their computer) lives in the flash
 * the app may write: the data area up to the store's objects (0x97000..0xDBFFF, one run), then the sectors of the two
 * extra windows, of each only its first 0xF00 bytes (the update loader's record rule, plat.h): 386304 bytes in all.
 * The computer writes it over USB SysEx (F0 7D 41 47 cmd .. F7, tools/bank/agb.mjs), every frame answered (cmd + 0x10):
 *   HELLO          -> the protocol's version, writing or not, the room, the bank there (size, CRC, sounds), the
 *                     built-in sounds, the bank's name
 *   BEGIN size crc -> status: the bank there goes (its voices let go first: 7 = busy, ask again) and its first sector
 *                     is erased, so a write cut short leaves no bank
 *   DATA off n ..  -> off, status: n bytes (512 at most) at off; each sector erased as the data first reaches it; the
 *                     header (the first 64 bytes) kept in RAM
 *   END            -> status, sounds: the CRC checked over the flash, the header written last, the bank checked whole
 *                     and played
 *   ERASE          -> status: no bank
 * Numbers in 7-bit groups, low first (5 for 32 bits, 2 for 14); data 7 bytes to 8 (a byte of the seven's top bits
 * first). Statuses: 0 ok, 1 not writing, 2 too big or out of range, 3 the flash refused, 4 a bad frame, 5 the CRC does
 * not match, 6 the bank refused, 7 busy. Main loop (app_sysex), as the platform's flash calls must be. */
#define GW_BK_LO 0x97000u
#define GW_BK_HI 0xDC000u                /* (the store's objects from here: APP_STORE_MAP) */
#define GW_BK_USE 0xF00u                 /* of a sector of an extra window */
#define GW_BK_BASE 0x90000u              /* (the sectors' bits count from here) */
static agb_span gw_bk_sp[AGB_SPANS];
static uint32_t gw_bk_ph[AGB_SPANS];     /* each span's flash offset */
static int gw_bk_nsp;
static uint32_t gw_bk_cap;
static agb_head gw_bk_h;                 /* the bank attached: its header */
static struct {
    uint8_t writing;
    uint32_t total, crc, said;           /* the bank coming: its size and CRC; its bytes when the progress was last said */
    uint8_t head[AGB_HEAD];
    uint32_t erased[4];                  /* the sectors erased since BEGIN, a bit each */
    uint8_t buf[AGB_CHUNK];
} gw_bk;

static void gw_bank_spans(void)
{
    const uint8_t *p = plat_data(GW_BK_LO);
    uint32_t a;
    int n = 0;
    if (p && plat_data(GW_BK_HI - 1u) == p + (GW_BK_HI - 1u - GW_BK_LO)) {   /* one run (the flash as it is mapped) */
        gw_bk_sp[n].p = p;
        gw_bk_sp[n].n = GW_BK_HI - GW_BK_LO;
        gw_bk_ph[n++] = GW_BK_LO;
    }
    for (a = PLAT_XDATA0_LO; a + 0x1000u <= PLAT_XDATA0_HI && n < AGB_SPANS; a += 0x1000u)
        if ((p = plat_data(a)) != 0) {
            gw_bk_sp[n].p = p;
            gw_bk_sp[n].n = GW_BK_USE;
            gw_bk_ph[n++] = a;
        }
    for (a = PLAT_XDATA1_LO; a + 0x1000u <= PLAT_XDATA1_HI && n < AGB_SPANS; a += 0x1000u)
        if ((p = plat_data(a)) != 0) {
            gw_bk_sp[n].p = p;
            gw_bk_sp[n].n = GW_BK_USE;
            gw_bk_ph[n++] = a;
        }
    gw_bk_nsp = n;
    gw_bk_cap = agb_capacity(gw_bk_sp, n);
}

static int gw_bank_attach(void)          /* the bank in the flash, checked whole: its sounds (0: none) */
{
    if (!gw_bk_nsp || agb_check(gw_bk_sp, gw_bk_nsp, &gw_bk_h, 1))
        return 0;
    return ag_bank_attach(gw_bk_sp, gw_bk_nsp);
}

static void gw_bank_tracks(void)         /* every track on a sound that is there (after a bank went, or came smaller) */
{
    uint32_t i, max = (uint32_t)ag_sound_count() - 1u;
    for (i = 0; i < AG_TRACKS; i++)
        if (gw_set.tr[i].sound > max)
            gw_set.tr[i].sound = (uint8_t)max;
    gw_apply();
}

static int gw_bk_at(uint32_t off, uint32_t *ph, uint32_t *room)   /* a bank's byte: its flash offset, the span's rest */
{
    int i;
    for (i = 0; i < gw_bk_nsp; i++) {
        if (off < gw_bk_sp[i].n) {
            *ph = gw_bk_ph[i] + off;
            *room = gw_bk_sp[i].n - off;
            return 0;
        }
        off -= gw_bk_sp[i].n;
    }
    return -1;
}

static int gw_bk_erase(uint32_t ph)      /* the sector holding ph, erased once since BEGIN: 0 = done */
{
    uint32_t b = (ph - GW_BK_BASE) >> 12;
    if (b >= 128u)
        return -1;
    if (!(gw_bk.erased[b >> 5] & (1u << (b & 31u)))) {
        if (plat_data_erase(ph & ~0xFFFu))
            return -1;
        gw_bk.erased[b >> 5] |= 1u << (b & 31u);
    }
    return 0;
}

static int gw_bk_put(uint32_t off, const uint8_t *src, uint32_t n)   /* a bank's bytes into the flash: a status */
{
    while (n) {
        uint32_t ph, room, k;
        if (off < AGB_HEAD) {                        /* the header: kept for END */
            k = AGB_HEAD - off < n ? AGB_HEAD - off : n;
            memcpy(gw_bk.head + off, src, k);
        } else {
            if (gw_bk_at(off, &ph, &room))
                return 2;
            k = n < room ? n : room;
            if (k > 0x1000u - (ph & 0xFFFu))
                k = 0x1000u - (ph & 0xFFFu);         /* (to the sector's end: the next one may want its erase first) */
            if (gw_bk_erase(ph) || plat_data_write(ph, src, k) || memcmp(plat_data(ph), src, k))
                return 3;
        }
        off += k;
        src += k;
        n -= k;
    }
    return 0;
}

static uint32_t gw_g32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 7 | (uint32_t)p[2] << 14 | (uint32_t)p[3] << 21 | (uint32_t)p[4] << 28;
}
static uint32_t gw_p32(uint8_t *o, uint32_t v)
{
    o[0] = (uint8_t)(v & 127u);
    o[1] = (uint8_t)((v >> 7) & 127u);
    o[2] = (uint8_t)((v >> 14) & 127u);
    o[3] = (uint8_t)((v >> 21) & 127u);
    o[4] = (uint8_t)((v >> 28) & 15u);
    return 5;
}
static void gw_bk_answer(uint8_t cmd, const uint8_t *b, uint32_t n)
{
    uint8_t f[64];
    uint32_t i;
    f[0] = 0xF0;
    f[1] = 0x7D;
    f[2] = 0x41;
    f[3] = 0x47;
    f[4] = cmd;
    for (i = 0; i < n && i < 56u; i++)
        f[5 + i] = b[i] & 0x7Fu;
    f[5 + i] = 0xF7;
    (void)plat_sysex_send(f, 6u + i);
}
static void gw_bk_status(uint8_t cmd, uint8_t st)
{
    gw_bk_answer(cmd, &st, 1);
}
static void gw_bk_said(const char *a, int32_t pct)   /* the bank's news on the screen (and to a screen reader) */
{
    gw_txt t;
    gw_t0(&t);
    if (pct >= 0) {
        gw_ts(&t, "WRITING ");
        gw_ti(&t, pct);
        gw_ts(&t, " %");
    } else {
        gw_ts(&t, a);
    }
    app_say("SAMPLE BANK", t.t);
}

/* ------------------------------------------------------------ the loops kept (0.9) --- */
/* SAVE held: the settings, and the loops (ag_play.h agp_keep_*: each track's layers, laps and touches), kept through a
 * power-off. Their place: the second extra window (PLAT_XDATA1, 0xE5000..0xFBFFF) from its top sector down, the first
 * 0xF00 bytes of each (the update loader's rule, as the bank's): 23 sectors, 88 KB, more than the loops' memory ever
 * holds (65 KB). No install erases that window and no other firmware of Evan's keeps anything there, so the loops stay
 * through another firmware and back. The sample bank fills the same window from the bottom up when it is big, and the
 * bank comes first: a bank written over the kept loops' sectors forgets them (and says so), and the loops take the
 * sectors a bank leaves; when those are too few, SAVE held says so and keeps the settings alone.
 * One copy: a header (the image's bytes, a CRC-32 of them, the sectors, its own CRC) at the top sector's start, written
 * last, after the bytes were read back and checked. The header's sector is erased first, so a power cut while they are
 * written leaves no loops kept (the flash has no room for two copies beside a bank). The loops stop while they are
 * written (an erase silences the sound for 8-17 ms) and play on from the top after; nothing starts a layer meanwhile
 * (the tick stands down). At power-on they come back stopped: PLAY plays them. SAVE held with no loop forgets the
 * loops kept before. Over USB (F0 7D 41 47, for tests and a computer's tools): KEEP 06 keeps the loops without the
 * settings, answered 16 status (0 kept, 1 they changed, 2 the flash refused, 3 no room, 4 none to keep: the kept ones
 * forgotten, 5 busy); FORGET 07, answered 17 status. */
#define GW_KP_TOP (PLAT_XDATA1_HI - 0x1000u)             /* 0xFB000: the copy's first sector, its header at its start */
#define GW_KP_SECS ((PLAT_XDATA1_HI - PLAT_XDATA1_LO) >> 12)   /* 23 */
#define GW_KP_USE 0xF00u                                 /* of a sector (as the bank's) */
#define GW_KP_HEAD 32u
#define GW_KP_MAGIC 0x504B4741u                          /* "AGKP" */
#define GW_KP_HOLD 600u                                  /* ms SAVE is held for the loops */
enum { GW_KP_KEPT, GW_KP_CHANGED, GW_KP_FLASH, GW_KP_NOROOM, GW_KP_NONE, GW_KP_BUSY };
typedef struct {
    uint32_t magic, len, crc, secs, rsv[3];
    uint32_t hcrc;                                       /* of the 28 bytes before it */
} gw_kp_head;
static struct {
    uint8_t step;                        /* 1: asked, the loops asked to stop; kept at the frame that finds them stopped */
    uint8_t was, sx, back;               /* they played; asked over USB (no settings, an answer); came back at power-on */
    uint32_t t;                          /* when asked */
    uint32_t hush;                       /* the player's LOOPS STOP / PLAY not shown until then (the keep's own words) */
    int32_t last;                        /* the last keep's result (GW_KP_*; -1 none yet) */
} gw_kp = {0, 0, 0, 0, 0, 0, -1};

static uint32_t gw_kp_sec(uint32_t i) { return GW_KP_TOP - (i << 12); }   /* the copy's sector i (0: the top one) */
static uint32_t gw_kp_secs_for(uint32_t len) { return (GW_KP_HEAD + len + GW_KP_USE - 1u) / GW_KP_USE; }
static uint32_t gw_kp_crc(uint32_t len)  /* the CRC-32 of the image's len bytes, as the flash holds them */
{
    uint32_t crc = 0, o = GW_KP_HEAD, end = GW_KP_HEAD + len;
    while (o < end) {
        uint32_t i = o / GW_KP_USE, j = o - i * GW_KP_USE, k = GW_KP_USE - j;
        const uint8_t *p = plat_data(gw_kp_sec(i) + j);
        if (!p)
            return ~crc;
        if (k > end - o)
            k = end - o;
        crc = agb_crc32(crc, p, k);
        o += k;
    }
    return crc;
}
static const gw_kp_head *gw_kp_now(void) /* the copy kept: its header when it is whole (its CRC too), else 0 */
{
    const gw_kp_head *h = (const gw_kp_head *)(const void *)plat_data(GW_KP_TOP);
    if (!h || h->magic != GW_KP_MAGIC || h->hcrc != agb_crc32(0, (const uint8_t *)h, 28u) || !h->len ||
        h->len > GW_KP_SECS * GW_KP_USE - GW_KP_HEAD || h->secs != gw_kp_secs_for(h->len) || gw_kp_crc(h->len) != h->crc)
        return 0;
    return h;
}
static int gw_kp_get(void *ctx, uint32_t off, void *dst, uint32_t n)   /* the image's bytes from the flash */
{
    uint8_t *d = (uint8_t *)dst;
    uint32_t o = GW_KP_HEAD + off;
    (void)ctx;
    while (n) {
        uint32_t i = o / GW_KP_USE, j = o - i * GW_KP_USE, k = GW_KP_USE - j;
        const uint8_t *p = i < GW_KP_SECS ? plat_data(gw_kp_sec(i) + j) : 0;
        if (!p)
            return -1;
        if (k > n)
            k = n;
        memcpy(d, p, k);
        d += k;
        o += k;
        n -= k;
    }
    return 0;
}
static uint32_t gw_kp_room(void)         /* the sectors the loops may have: from the top down to the sample bank's last */
{
    uint32_t ph, room;
    if (gw_bk.writing)
        return 0;                        /* (a bank being written may want them all) */
    if (ag_bank_sounds() <= 0 || gw_bk_at(gw_bk_h.total - 1u, &ph, &room) || ph < PLAT_XDATA1_LO)
        return GW_KP_SECS;
    return (GW_KP_TOP - (ph & ~0xFFFu)) >> 12;
}
static int gw_kp_forget(void)            /* no loops kept: 0 = none now */
{
    const uint32_t *w = (const uint32_t *)(const void *)plat_data(GW_KP_TOP);
    uint32_t i;
    if (!w)
        return -1;
    for (i = 0; i < GW_KP_HEAD / 4u; i++)
        if (w[i] != 0xFFFFFFFFu)
            return plat_data_erase(GW_KP_TOP);   /* (the header's sector: the rest is nothing without it) */
    return 0;
}
static int gw_keep_write(void)           /* the loops into the flash (the main loop, the loops stopped): GW_KP_* */
{
    static uint8_t buf[256];             /* (a page of the flash at a time) */
    gw_kp_head nh;
    uint32_t lk, need, secs, i, crc = 0;
    int size, n;
    lk = plat_lock();                    /* (the audio interrupt owns the loops: it waits while they are read) */
    size = agp_keep_size();
    plat_unlock(lk);
    if (size < 0)
        return GW_KP_CHANGED;
    if (size == 0)
        return gw_kp_forget() ? GW_KP_FLASH : GW_KP_NONE;
    need = GW_KP_HEAD + (uint32_t)size;
    secs = gw_kp_secs_for((uint32_t)size);
    if (secs > gw_kp_room())
        return GW_KP_NOROOM;
    if (plat_data_erase(GW_KP_TOP))      /* the header's sector first: from here no loops are kept until the end */
        return GW_KP_FLASH;
    for (i = 0; i < secs; i++) {
        uint32_t lo = i * GW_KP_USE, hi = lo + GW_KP_USE, at;   /* the sector's bytes of the copy */
        if (i && plat_data_erase(gw_kp_sec(i)))
            return GW_KP_FLASH;
        if (lo < GW_KP_HEAD)
            lo = GW_KP_HEAD;             /* (the header's room stays erased until the end) */
        if (hi > need)
            hi = need;
        for (at = lo; at < hi; at += (uint32_t)n) {
            n = (int)(hi - at > sizeof buf ? sizeof buf : hi - at);
            lk = plat_lock();
            if (agp_keep_read(at - GW_KP_HEAD, buf, n) != n)
                n = -1;
            plat_unlock(lk);
            if (n < 0)
                return GW_KP_CHANGED;
            if (plat_data_write(gw_kp_sec(i) + (at - i * GW_KP_USE), buf, (uint32_t)n))
                return GW_KP_FLASH;
            crc = agb_crc32(crc, buf, (uint32_t)n);
        }
    }
    lk = plat_lock();
    n = agp_keep_size();
    plat_unlock(lk);
    if (n != size)
        return GW_KP_CHANGED;
    if (gw_kp_crc((uint32_t)size) != crc)
        return GW_KP_FLASH;              /* (read back: what the flash holds) */
    memset(&nh, 0, sizeof nh);
    nh.magic = GW_KP_MAGIC;
    nh.len = (uint32_t)size;
    nh.crc = crc;
    nh.secs = secs;
    nh.hcrc = agb_crc32(0, (const uint8_t *)&nh, 28u);
    if (plat_data_write(GW_KP_TOP, &nh, sizeof nh) || gw_kp_now() == 0)
        return GW_KP_FLASH;
    return GW_KP_KEPT;
}
static int gw_kp_busy(void) { return agp_st.tp_run || agp_st.tp_count > 0 || agp_st.lp_rec >= 0; }
static void gw_keep_ask(uint32_t now, int sx)   /* SAVE held (or KEEP over USB): the loops stop, then they are kept */
{
    if (gw_kp.step) {
        if (sx)
            gw_bk_status(0x16, GW_KP_BUSY);
        return;
    }
    gw_kp.step = 1;
    gw_kp.sx = (uint8_t)sx;
    gw_kp.t = now;
    gw_kp.was = (uint8_t)(agp_st.tp_run != 0);
    gw_kp.hush = now + 400u;
    if (gw_kp_busy())
        gw_post(PE_TRANSPORT, 0, 0);     /* (what is being laid closes as REC closes it: kept too) */
    app_say("KEEPING", "THE LOOPS");
}
static void gw_keep_tick(uint32_t now)   /* (the main loop) the loops stopped: kept now */
{
    int rc, st = 0;
    if (!gw_kp.step || (gw_kp_busy() && now - gw_kp.t < 500u))
        return;
    gw_kp.step = 0;
    if (gw_kp_busy()) {                  /* (PLAY again before they stopped) */
        rc = GW_KP_CHANGED;
    } else {
        gw_tick_on = 0;                  /* (REC and PLAY wait while the flash is written: nothing lays a layer) */
        if (!gw_kp.sx)
            st = gw_store();
        rc = gw_keep_write();
        gw_tick_on = 1;
        if (gw_kp.was) {
            gw_kp.hush = plat_ms() + 400u;
            gw_post(PE_TRANSPORT, 1, 0);
        }
    }
    gw_kp.last = rc;
    if (gw_kp.sx)
        gw_bk_status(0x16, (uint8_t)rc);
    if (rc == GW_KP_KEPT)
        app_say("LOOPS KEPT", gw_kp.sx ? "" : st ? "SETTINGS NOT SAVED" : "+ SETTINGS");
    else if (rc == GW_KP_NONE)
        app_say(gw_kp.sx ? "NO LOOPS KEPT" : st ? "SAVE FAILED" : "SETTINGS SAVED", "NO LOOPS TO KEEP");
    else
        app_say("LOOPS NOT KEPT", rc == GW_KP_NOROOM ? "NO ROOM: SAMPLE BANK" : rc == GW_KP_CHANGED ? "TRY AGAIN" : "THE FLASH REFUSED");
}
static void gw_keep_load(void)           /* power-on: the loops kept, stopped */
{
    const gw_kp_head *h = gw_kp_now();
    uint32_t lk;
    if (!h)
        return;
    lk = plat_lock();
    gw_kp.back = (uint8_t)agp_keep_load_from(gw_kp_get, 0, h->len);
    plat_unlock(lk);
}

/* ------------------------------------------------------------ a bank from a USB stick (0.10) --- */
/* SETUP's USB STICK row (KNOB 1) opens the STICK page: the USB port is the stick's (a pad on it gives way, and comes
 * back after; the stick needs power: a powered hub, or an OTG Y-cable with a charger), its folder AFTERGLOW is read
 * (a library file a pack, made on a computer by tools/bank: "agbank.mjs stick"), and every pack and its sounds are
 * listed. SELECT moves, KNOB 1 puts the sound in (right) or takes it out (left), on a pack's row all of its sounds; up to
 * 16. SAVE makes the bank of them (ag_stick.h: each sound at the biggest size that lets them all fit; beside the loops
 * kept when that can be done, else over them), a piece each frame, the old bank gone first, the header last, as the
 * computer's writes do. HOME (or GLO) leaves: the port goes back to the pad, or the computer. No stick within a minute:
 * the page closes by itself. Main loop only, as the platform's file and flash calls must be. */
#define GW_ST_FILES 24
#define GW_ST_ROWS 200
#define GW_ST_NAME 64                    /* a file's name, at most */
enum { GW_ST_OFF, GW_ST_PORT, GW_ST_LOOK, GW_ST_READ, GW_ST_LIST, GW_ST_MAKE, GW_ST_CLOSE };
static struct {
    uint8_t st, pad_usb, nf, np, sub, root, beside, gone;   /* state; the pad's USB to give back; files; picks; the
                                           step within a state; the files at the stick's root; the fit beside the loops
                                           kept; the kept loops go */
    uint16_t nr, row, top;               /* sounds listed; the page's row (packs' and sounds'); the first shown */
    uint32_t t, fit, said;               /* the state's start; the bank's bytes as fitted (0: too big); progress said */
    int rc, open_f;                      /* plat_sd_start's answer; the file open (-1: none) */
    char why[32];                        /* the page's news */
    struct { char file[GW_ST_NAME], name[32]; uint16_t first, n; } f[GW_ST_FILES];
    struct { char name[16]; uint8_t file, idx, cat, in; } r[GW_ST_ROWS];
    agl_pick pk[AGB_SOUNDS];
    agl_merge m;
#if FM1B_USB_DRIVE
    FIL fil;
#endif
} gw_st;
static void gw_page(int page);
static void gw_usb_host(int on);

static int gw_stick_on(void) { return gw_st.st != GW_ST_OFF; }
static void gw_st_why(const char *a)
{
    uint32_t i;
    for (i = 0; i + 1u < sizeof gw_st.why && a && a[i]; i++)
        gw_st.why[i] = (char)(a[i] >= 'a' && a[i] <= 'z' ? a[i] - 32 : a[i]);
    gw_st.why[i] = 0;
}
static void gw_st_go(int st, uint32_t now)
{
    gw_st.st = (uint8_t)st;
    gw_st.t = now;
    gw_st.sub = 0;
    gw_ui.all = 1;
}
static int gw_st_rows(void) { return gw_st.nf + gw_st.nr; }
static int gw_st_at(int row, int *k)     /* a row of the page: its file, and its sound there (-1: the pack's own row) */
{
    int f;
    for (f = 0; f < gw_st.nf; f++) {
        if (row == 0) {
            *k = -1;
            return f;
        }
        row--;
        if (row < gw_st.f[f].n) {
            *k = row;
            return f;
        }
        row -= gw_st.f[f].n;
    }
    *k = -1;
    return -1;
}

#if FM1B_USB_DRIVE
static void gw_st_shut(void)             /* the file open: closed */
{
    if (gw_st.open_f >= 0)
        f_close(&gw_st.fil);
    gw_st.open_f = -1;
}
static int gw_st_path(int f, char *p)    /* "AFTERGLOW/name": 0, or -1 (too long) */
{
    const char *d = gw_st.root ? "" : "AFTERGLOW/";
    uint32_t i = 0, j;
    for (j = 0; d[j]; j++)
        p[i++] = d[j];
    for (j = 0; gw_st.f[f].file[j]; j++)
        p[i++] = gw_st.f[f].file[j];
    p[i] = 0;
    return 0;
}
static int gw_st_rd(void *ctx, int f, uint32_t off, void *dst, uint32_t n)   /* the stick's bytes (agl_rd) */
{
    UINT got = 0;
    (void)ctx;
    if (f < 0 || f >= gw_st.nf || !plat_drive_usb())
        return -1;
    if (f != gw_st.open_f) {
        char p[GW_ST_NAME + 12];
        gw_st_shut();
        gw_st_path(f, p);
        if (f_open(&gw_st.fil, p, FA_READ) != FR_OK)
            return -1;
        gw_st.open_f = f;
    }
    if (f_tell(&gw_st.fil) != off && f_lseek(&gw_st.fil, off) != FR_OK)
        return -1;
    if (f_read(&gw_st.fil, dst, n, &got) != FR_OK || got != n)
        return -1;
    return 0;
}
#endif
static int gw_st_wr(void *ctx, uint32_t off, const void *src, uint32_t n)   /* the bank's bytes into the flash (agl_wr) */
{
    (void)ctx;
    return off < AGB_HEAD ? -1 : gw_bk_put(off, (const uint8_t *)src, n);
}

static uint32_t gw_st_room_below(uint32_t ph)   /* the bank's bytes before the sector at ph (all of them: ph not in it) */
{
    uint32_t off = 0;
    int i;
    for (i = 0; i < gw_bk_nsp; i++) {
        if (gw_bk_ph[i] <= ph && ph < gw_bk_ph[i] + 0x1000u)
            return off;
        off += gw_bk_sp[i].n;
    }
    return off;
}
static void gw_st_refit(void)            /* the picks fitted: beside the loops kept when that can be, else over them */
{
    const gw_kp_head *kh = gw_kp_now();
    uint32_t below = kh ? gw_st_room_below(gw_kp_sec(kh->secs - 1u)) : gw_bk_cap;
    gw_st.beside = gw_st.gone = 0;
    gw_st.fit = 0;
    if (!gw_st.np)
        return;
    if (kh && (gw_st.fit = agl_fit(gw_st.pk, gw_st.np, below)) != 0) {
        gw_st.beside = 1;
        return;
    }
    gw_st.fit = agl_fit(gw_st.pk, gw_st.np, gw_bk_cap);
    gw_st.gone = kh && gw_st.fit;
}
static int gw_st_picked(int f, int k)    /* its place among the picks (-1: not picked) */
{
    int i;
    for (i = 0; i < gw_st.np; i++)
        if (gw_st.pk[i].file == f && gw_st.pk[i].idx == k)
            return i;
    return -1;
}
static int gw_st_pick(int row, int on)   /* a sound's row in (1) or out (0): 1 = it changed */
{
    int i, k, f = gw_st_at(row, &k), at;
    if (f < 0 || k < 0)
        return 0;
    at = gw_st_picked(f, k);
    if (!on) {
        if (at < 0)
            return 0;
        for (i = at; i + 1 < gw_st.np; i++)  /* (the order they were picked in stays: it is the bank's) */
            gw_st.pk[i] = gw_st.pk[i + 1];
        gw_st.np--;
        gw_st.r[gw_st.f[f].first + k].in = 0;
        return 1;
    }
    if (at >= 0 || gw_st.np >= AGB_SOUNDS)
        return 0;
#if FM1B_USB_DRIVE
    {
        agl_head h;
        agl_pick *p = &gw_st.pk[gw_st.np];
        memset(p, 0, sizeof *p);
        if (gw_st_rd(0, f, 0, &h, sizeof h) || gw_st_rd(0, f, agl_vars_at(&h, k), p->v, sizeof p->v)) {
            gw_st_why("THE STICK DID NOT ANSWER");
            return 0;
        }
        gw_st_shut();
        p->file = (uint8_t)f;
        p->idx = (uint8_t)k;
    }
#else
    return 0;
#endif
    gw_st.np++;
    gw_st.r[gw_st.f[f].first + k].in = 1;
    return 1;
}
static void gw_st_knob(int32_t e)        /* KNOB 1 on the page: the row's sound in or out, or the pack's sounds */
{
    int k, f = gw_st_at(gw_st.row, &k), ch = 0, i;
    if (gw_st.st != GW_ST_LIST || f < 0)
        return;
    if (k >= 0) {
        ch = gw_st_pick(gw_st.row, e > 0);
        if (!ch && e > 0 && gw_st.np >= AGB_SOUNDS)
            app_say("16 SOUNDS", "A BANK'S MOST");
    } else {
        for (i = 0; i < gw_st.f[f].n; i++)
            ch |= gw_st_pick(gw_st.row + 1 + i, e > 0);
    }
    if (ch) {
        gw_st_refit();
        gw_st.why[0] = 0;
    }
}
static void gw_st_select(int32_t e)
{
    int n = gw_st_rows();
    if (!n)
        return;
    gw_st.row = (uint16_t)clamp((int32_t)gw_st.row + e, 0, n - 1);
    if (gw_st.row < gw_st.top)
        gw_st.top = gw_st.row;
    if (gw_st.row >= gw_st.top + GW_ROWS)
        gw_st.top = (uint16_t)(gw_st.row - GW_ROWS + 1);
}

static void gw_stick_open(uint32_t now)  /* SETUP's USB STICK row: the page, and the port the stick's */
{
    memset(&gw_st, 0, sizeof gw_st);
    gw_st.open_f = -1;
    gw_page(GW_PG_STICK);
    gw_st.pad_usb = gw_ui.usb_on;
    if (gw_ui.usb_on)
        gw_usb_host(0);                  /* (the pad's session ends; the drive is asked for once the port is free) */
    gw_st_go(GW_ST_PORT, now);
}
static void gw_stick_close(uint32_t now) /* leaving the page: the port back as it was */
{
    if (!gw_stick_on() || gw_st.st == GW_ST_CLOSE)
        return;
#if FM1B_USB_DRIVE
    gw_st_shut();
    plat_drive_select(PLAT_DRIVE_MCARD);
#endif
    gw_st_go(GW_ST_CLOSE, now);
}

static void gw_st_read_dir(void)         /* the stick's library files, sorted by name */
{
#if FM1B_USB_DRIVE
    static FILINFO fi;
    DIR d;
    int pass, i, j;
    gw_st.nf = 0;
    for (pass = 0; pass < 2 && !gw_st.nf; pass++) {   /* the folder AFTERGLOW, else the stick's top */
        if (f_opendir(&d, pass ? "" : "AFTERGLOW") != FR_OK)
            continue;
        gw_st.root = (uint8_t)pass;
        while (gw_st.nf < GW_ST_FILES && f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
            uint32_t n = gw_slen(fi.fname);
            const char *x = fi.fname + (n > 4u ? n - 4u : 0u);
            if ((fi.fattrib & AM_DIR) || n < 5u || n >= GW_ST_NAME || x[0] != '.' || (x[1] | 0x20) != 'a' ||
                (x[2] | 0x20) != 'g' || (x[3] | 0x20) != 'l')
                continue;
            memcpy(gw_st.f[gw_st.nf].file, fi.fname, n + 1u);
            gw_st.nf++;
        }
        f_closedir(&d);
    }
    for (i = 1; i < gw_st.nf; i++)       /* (by name: as a computer lists them) */
        for (j = i; j > 0 && gw_scmp(gw_st.f[j - 1].file, gw_st.f[j].file) > 0; j--) {
            char t[GW_ST_NAME];
            memcpy(t, gw_st.f[j].file, GW_ST_NAME);
            memcpy(gw_st.f[j].file, gw_st.f[j - 1].file, GW_ST_NAME);
            memcpy(gw_st.f[j - 1].file, t, GW_ST_NAME);
        }
#endif
}
static int gw_st_read_file(int f)        /* a library file's head and index: its sounds listed (0), or not one (-1) */
{
#if FM1B_USB_DRIVE
    agl_head h;
    uint8_t *b = gw_bk.buf;
    uint32_t at, crc = 0, k;
    int s = 0;
    gw_st.f[f].first = gw_st.nr;
    gw_st.f[f].n = 0;
    if (gw_st_rd(0, f, 0, &h, sizeof h) || agl_head_ok(&h, (uint32_t)f_size(&gw_st.fil)))
        return -1;
    for (at = AGL_HEAD; at < h.index_end; at += k) {   /* the index, its CRC checked; the sounds' names from it */
        k = h.index_end - at < AGB_CHUNK ? h.index_end - at : AGB_CHUNK;
        if (gw_st_rd(0, f, at, b, k))
            return -1;
        crc = agb_crc32(crc, b, k);
        while (s < h.n_sounds && AGL_HEAD + (uint32_t)(s + 1) * AGL_SOUND <= at + k) {
            const agl_sound *e = (const agl_sound *)(b + (AGL_HEAD + (uint32_t)s * AGL_SOUND - at));
            if (AGL_HEAD + (uint32_t)s * AGL_SOUND >= at && gw_st.nr < GW_ST_ROWS) {
                memcpy(gw_st.r[gw_st.nr].name, e->name, 15);
                gw_st.r[gw_st.nr].name[15] = 0;
                gw_st.r[gw_st.nr].file = (uint8_t)f;
                gw_st.r[gw_st.nr].idx = (uint8_t)s;
                gw_st.r[gw_st.nr].cat = e->kit ? 6u : e->cat;
                gw_st.r[gw_st.nr].in = 0;
                gw_st.nr++;
                gw_st.f[f].n++;
            }
            s++;
        }
    }
    if (crc != h.icrc) {                 /* (a damaged index: none of its sounds) */
        gw_st.nr = gw_st.f[f].first;
        gw_st.f[f].n = 0;
        return -1;
    }
    memcpy(gw_st.f[f].name, h.name, 31);
    gw_st.f[f].name[31] = 0;
    return 0;
#else
    (void)f;
    return -1;
#endif
}

static void gw_st_name(char *o)          /* the bank's name: its sounds' pack, or the first's and how many more */
{
    int i, j, u = 0;
    for (i = 0; i < gw_st.np; i++) {     /* (packs counted by name, as the computer counts them) */
        for (j = 0; j < i && !gw_same(gw_st.f[gw_st.pk[j].file].name, gw_st.f[gw_st.pk[i].file].name); j++)
            ;
        if (j == i)
            u++;
    }
    {
        const char *a = gw_st.f[gw_st.pk[0].file].name;
        gw_txt t;
        uint32_t keep = 31u, n;
        gw_t0(&t);
        if (u > 1) {
            gw_ts(&t, " +");
            gw_ti(&t, u - 1);
            keep = 31u - t.n;
        }
        for (n = 0; n < keep && a[n]; n++)
            o[n] = a[n];
        while (n && o[n - 1] == ' ')
            n--;
        o[n] = 0;
        if (u > 1)
            memcpy(o + n, t.t, t.n + 1u);
    }
}

static void gw_st_failed(const char *why, uint32_t now)   /* a bank cut short: none (its header went first) */
{
#if FM1B_USB_DRIVE
    gw_st_shut();
#endif
    gw_bk.writing = 0;
    gw_bank_tracks();
    gw_st_why(why);
    app_say("NO BANK NOW", why);
    gw_st_go(plat_drive_usb() ? GW_ST_LIST : GW_ST_LOOK, now);
}
static void gw_stick_save(uint32_t now)  /* SAVE on the page: the bank made of the sounds picked */
{
    if (gw_st.st != GW_ST_LIST)
        return;
    if (!gw_st.np) {
        app_say("NO SOUNDS PICKED", "KNOB 1: IN");
        return;
    }
    gw_st_refit();
    if (!gw_st.fit) {
        app_say("TOO MANY SOUNDS", "TAKE ONE OUT");
        return;
    }
    gw_st.why[0] = 0;
    gw_st_go(GW_ST_MAKE, now);
}
static void gw_st_make(uint32_t now)     /* the bank, a piece a frame */
{
    uint32_t ph, room;
    if (gw_st.sub == 0) {                /* the bank there let go (its voices at the next block) */
        ag_bank_detach();
        if (!ag_bank_idle())
            return;
        gw_bk.writing = 2;
        memset(gw_bk.erased, 0, sizeof gw_bk.erased);
        memset(gw_bk.head, 0xFF, sizeof gw_bk.head);
        if (gw_bk_at(0, &ph, &room) || gw_bk_erase(ph)) {   /* the header's sector first: no bank from now on */
            gw_st_failed("THE FLASH REFUSED", now);
            return;
        }
        {                                /* a bank that reaches the loops kept: they go (as the computer's) */
            const gw_kp_head *kh = gw_kp_now();
            if (kh && !gw_bk_at(gw_st.fit - 1u, &ph, &room) && ph >= PLAT_XDATA1_LO &&
                (ph & ~0xFFFu) >= gw_kp_sec(kh->secs - 1u) && gw_kp_forget() == 0)
                app_say("KEPT LOOPS GONE", "THE BANK NEEDS THE ROOM");
        }
        agl_merge_begin(&gw_st.m, gw_st.pk, gw_st.np);
        gw_st.said = 0;
        gw_st.sub = 1;
        return;
    }
#if FM1B_USB_DRIVE
    {
        int rc = agl_merge_step(&gw_st.m, gw_st_rd, gw_st_wr, 0, gw_bk.buf, AGB_CHUNK, 8192u);   /* (two sectors
                                          * erased at most: the main loop held ~0.2 s a frame, the sound plays on) */
        uint32_t pct = agl_merge_all(&gw_st.m) ? agl_merge_done(&gw_st.m) * 100u / agl_merge_all(&gw_st.m) : 100u;
        if (rc == 1) {
            if (pct >= gw_st.said + 10u) {
                gw_st.said = pct;
                gw_bk_said(0, (int32_t)pct);
            }
            return;
        }
        gw_st_shut();
        if (rc < 0) {
            gw_st_failed(rc == -1 ? "THE STICK STOPPED" : rc == -2 ? "THE FLASH REFUSED" : "A FILE IS DAMAGED", now);
            return;
        }
    }
    {                                    /* the header last, its CRC of the flash as written, then the bank played */
        agb_head h;
        char name[32];
        int ns;
        gw_st_name(name);
        agl_merge_head(&gw_st.m, name, agb_crc_range(gw_bk_sp, gw_bk_nsp, AGB_HEAD, gw_st.m.total - AGB_HEAD), &h);
        memcpy(gw_bk.head, &h, AGB_HEAD);
        if (gw_bk_at(0, &ph, &room) || plat_data_write(ph, gw_bk.head, AGB_HEAD) || memcmp(plat_data(ph), gw_bk.head, AGB_HEAD)) {
            gw_st_failed("THE FLASH REFUSED", now);
            return;
        }
        gw_bk.writing = 0;
        ns = gw_bank_attach();
        gw_bank_tracks();
        if (!ns) {
            gw_st_failed("THE BANK WAS REFUSED", now);
            return;
        }
        {
            gw_txt t;
            gw_t0(&t);
            gw_ts(&t, "READY: ");
            gw_ti(&t, ns);
            gw_ts(&t, ns == 1 ? " SOUND" : " SOUNDS");
            gw_bk_said(t.t, -1);
            gw_st_why(t.t);
        }
        gw_st_go(GW_ST_LIST, now);
    }
#endif
}

static void gw_stick_tick(uint32_t now)  /* the page's work, each frame */
{
    uint32_t in = now - gw_st.t;
    if (!gw_stick_on())
        return;
#if FM1B_USB_DRIVE
    if (gw_st.st == GW_ST_CLOSE) {       /* the port free again: the pad's, if it was */
        if (plat_usb_host_state() == USBH_OFF || in > 3000u) {
            if (gw_st.pad_usb)
                gw_usb_host(1);
            gw_st.st = GW_ST_OFF;
        }
        return;
    }
    if (gw_st.st == GW_ST_PORT) {        /* the pad's session over: the drive asked for */
        if (plat_usb_host_state() != USBH_OFF && in < 3000u)
            return;
        plat_drive_select(PLAT_DRIVE_USB);
        gw_st_why("");
        gw_st_go(GW_ST_LOOK, now);
        return;
    }
    if (gw_st.st > GW_ST_LOOK && !plat_drive_usb()) {   /* the stick pulled out */
        if (gw_st.st == GW_ST_MAKE && gw_st.sub) {
            gw_st_failed("THE STICK WENT", now);
            return;
        }
        if (gw_st.st == GW_ST_MAKE) {    /* (let go, nothing erased yet: the bank there plays on) */
            gw_bank_attach();
            gw_bank_tracks();
        }
        gw_st_shut();
        gw_st.nf = 0;
        gw_st.nr = 0;
        gw_st.np = 0;
        gw_st.row = gw_st.top = 0;
        gw_st_why("THE STICK WENT");
        gw_st_go(GW_ST_LOOK, now);
        return;
    }
    switch (gw_st.st) {
    case GW_ST_LOOK:
        if (!plat_drive_usb()) {
            if (in > 60000u) {           /* none in a minute: the page closes, the port back */
                app_say("NO STICK FOUND", "PAGE CLOSED");
                gw_page(GW_PG_SETUP);
            }
            return;
        }
        if (gw_st.sub && now - gw_st.said < 3000u)
            return;                      /* (a stick that would not start: asked again every 3 s, the page still open) */
        gw_st.rc = plat_sd_start();      /* (up to a second) */
        if (gw_st.rc != 0) {
            gw_st_why(gw_st.rc == SD_E_NOFS ? "FORMAT IT FAT32 OR EXFAT" : plat_sd_what(gw_st.rc));
            gw_st.sub = 1;
            gw_st.said = now;
            return;
        }
        gw_st_why("READING");
        gw_st_go(GW_ST_READ, now);
        break;
    case GW_ST_READ:                     /* the folder in one frame, then a file a frame */
        if (gw_st.sub == 0) {
            gw_st_read_dir();
            gw_st.nr = 0;
            gw_st.sub = 1;
            return;
        }
        if (gw_st.sub - 1 < gw_st.nf) {
            int f = gw_st.sub - 1;
            gw_st.sub++;
            if (gw_st_read_file(f)) {    /* (not a library file we read: left out) */
                int j;
                for (j = f; j + 1 < gw_st.nf; j++)
                    gw_st.f[j] = gw_st.f[j + 1];
                for (j = 0; j < gw_st.nr; j++)
                    if (gw_st.r[j].file > f)
                        gw_st.r[j].file--;
                gw_st.nf--;
                gw_st.sub--;
            }
            gw_st_shut();
            return;
        }
        gw_st_why(gw_st.nf ? "" : "NO AFTERGLOW SOUNDS ON IT");
        gw_st.row = gw_st.top = 0;
        gw_st_go(GW_ST_LIST, now);
        break;
    case GW_ST_MAKE:
        gw_st_make(now);
        break;
    default:
        break;
    }
#else
    (void)in;
#endif
}

int app_sysex(const uint8_t *p, uint32_t n)
{
    uint8_t a[56];
    uint32_t k = 0;
    if (n < 4u || p[0] != 0x7Du || p[1] != 0x41u || p[2] != 0x47u)
        return 0;
    switch (p[3]) {
    case 0x01: {                                     /* HELLO */
        int on = ag_bank_sounds() > 0;
        const char *nm = ag_bank_name();
        a[k++] = 1;
        a[k++] = gw_bk.writing;
        k += gw_p32(a + k, gw_bk_cap);
        k += gw_p32(a + k, on ? gw_bk_h.total : 0u);
        k += gw_p32(a + k, on ? gw_bk_h.crc : 0u);
        a[k++] = (uint8_t)ag_bank_sounds();
        a[k++] = (uint8_t)ag_builtin_count();
        while (k < sizeof a && *nm)
            a[k++] = (uint8_t)*nm++;
        gw_bk_answer(0x11, a, k);
        break;
    }
    case 0x02: {                                     /* BEGIN size crc */
        uint32_t total, ph, room;
        if (n != 14u) {
            gw_bk_status(0x12, 4);
            break;
        }
        total = gw_g32(p + 4);
        if (total < AGB_HEAD || total > gw_bk_cap || (total & 7u)) {
            gw_bk_status(0x12, 2);
            break;
        }
        ag_bank_detach();
        if (!ag_bank_idle()) {                       /* (its voices are let go at the next block: ask again) */
            gw_bk_status(0x12, 7);
            break;
        }
        gw_bk.writing = 0;
        memset(gw_bk.erased, 0, sizeof gw_bk.erased);
        memset(gw_bk.head, 0xFF, sizeof gw_bk.head);
        if (gw_bk_at(0, &ph, &room) || gw_bk_erase(ph)) {   /* the header's sector first: no bank from now on */
            gw_bk_status(0x12, 3);
            break;
        }
        gw_bk.total = total;
        gw_bk.crc = gw_g32(p + 9);
        gw_bk.said = 0;
        gw_bk.writing = 1;
        {                                            /* (0.9) a bank that reaches the loops kept: they go */
            const gw_kp_head *kh = gw_kp_now();
            if (kh && !gw_bk_at(total - 1u, &ph, &room) && ph >= PLAT_XDATA1_LO &&
                (ph & ~0xFFFu) >= gw_kp_sec(kh->secs - 1u) && gw_kp_forget() == 0)
                app_say("KEPT LOOPS GONE", "THE BANK NEEDS THE ROOM");
            else
                gw_bk_said(0, 0);
        }
        gw_bk_status(0x12, 0);
        break;
    }
    case 0x03: {                                     /* DATA off n bytes */
        uint32_t off, cnt, o = 0, i = 11, st;
        if (n < 11u) {
            gw_bk_status(0x13, 4);
            break;
        }
        off = gw_g32(p + 4);
        cnt = (uint32_t)p[9] | (uint32_t)p[10] << 7;
        k = gw_p32(a, off);
        while (i < n) {                              /* 8 bytes to 7 */
            uint32_t hi = p[i++], j;
            for (j = 0; j < 7u && i < n && o < AGB_CHUNK; j++)
                gw_bk.buf[o++] = (uint8_t)(p[i++] | ((hi >> j) & 1u) << 7);
            if (j < 7u && i < n)
                break;
        }
        if (!gw_bk.writing)
            st = 1;
        else if (!cnt || cnt > AGB_CHUNK || o != cnt || i != n)
            st = 4;
        else if (off > gw_bk.total || cnt > gw_bk.total - off)
            st = 2;
        else
            st = (uint32_t)gw_bk_put(off, gw_bk.buf, cnt);
        if (st == 0 && off + cnt >= gw_bk.said + 65536u) {   /* how far, now and then */
            gw_bk.said = off + cnt;
            gw_bk_said(0, (int32_t)(gw_bk.said * 100u / gw_bk.total));   /* (386304 * 100 fits 32 bits) */
        }
        a[k++] = (uint8_t)st;
        gw_bk_answer(0x13, a, k);
        break;
    }
    case 0x04: {                                     /* END */
        agb_head h;
        uint32_t ph, room;
        int ns = 0;
        uint8_t st = 0;
        memcpy(&h, gw_bk.head, sizeof h);
        if (!gw_bk.writing) {
            st = 1;
        } else {
            gw_bk.writing = 0;
            if (agb_crc_range(gw_bk_sp, gw_bk_nsp, AGB_HEAD, gw_bk.total - AGB_HEAD) != gw_bk.crc)
                st = 5;
            else if (h.magic != AGB_MAGIC || h.total != gw_bk.total || h.crc != gw_bk.crc)
                st = 6;
            else if (gw_bk_at(0, &ph, &room) || plat_data_write(ph, gw_bk.head, AGB_HEAD) ||
                     memcmp(plat_data(ph), gw_bk.head, AGB_HEAD))
                st = 3;
            else if ((ns = gw_bank_attach()) == 0)
                st = 6;
            gw_bank_tracks();
            if (st == 0) {
                gw_txt t;
                gw_t0(&t);
                gw_ts(&t, "READY: ");
                gw_ti(&t, ns);
                gw_ts(&t, ns == 1 ? " SOUND" : " SOUNDS");
                gw_bk_said(t.t, -1);
            } else {
                gw_bk_said(st == 5 ? "DAMAGED: NOT KEPT" : "REFUSED", -1);
            }
        }
        a[0] = st;
        a[1] = (uint8_t)ns;
        gw_bk_answer(0x14, a, 2);
        break;
    }
    case 0x05: {                                     /* ERASE */
        uint32_t ph, room;
        ag_bank_detach();
        if (!ag_bank_idle()) {
            gw_bk_status(0x15, 7);
            break;
        }
        gw_bk.writing = 0;
        if (gw_bk_at(0, &ph, &room) || plat_data_erase(ph & ~0xFFFu)) {
            gw_bk_status(0x15, 3);
            break;
        }
        gw_bank_tracks();
        gw_bk_said("ERASED", -1);
        gw_bk_status(0x15, 0);
        break;
    }
    case 0x06:                                       /* (0.9) KEEP: the loops without the settings (answered once kept) */
        gw_keep_ask(plat_ms(), 1);
        break;
    case 0x07:                                       /* FORGET: no loops kept */
        gw_bk_status(0x17, (uint8_t)(gw_kp.step ? GW_KP_BUSY : gw_kp_forget() ? GW_KP_FLASH : 0));
        break;
    default:
        break;
    }
    return 1;
}

void app_init(void)
{
    ag_engine_init(44100.0f);
    gw_bank_spans();                                 /* the sample bank first: the tracks' sounds may be its own */
    (void)gw_bank_attach();
    gw_load();
    gw_apply();
    agp_init(44100.0f);
    gw_keep_load();                                  /* (0.9) the loops kept with SAVE held, stopped */
    if (plat_cpu2_set(1) == 0)
        gw_two = 1;                                  /* else one core does it all */
}

/* --------------------------------------------------------------- messages --- */
void app_say(const char *a, const char *b)
{
    uint32_t i;
    for (i = 0; i < 23u && a && a[i]; i++)
        gw_ui.msg[0][i] = a[i];
    gw_ui.msg[0][i] = 0;
    for (i = 0; i < 23u && b && b[i]; i++)
        gw_ui.msg[1][i] = b[i];
    gw_ui.msg[1][i] = 0;
    gw_ui.msg_until = plat_ms() + 1400u;
    if (ann_on()) {                                  /* and to a screen reader */
        gw_txt t;
        gw_t0(&t);
        gw_ts(&t, gw_ui.msg[0]);
        if (gw_ui.msg[1][0]) {
            gw_ts(&t, " ");
            gw_ts(&t, gw_ui.msg[1]);
        }
        ann_say(t.t, 0, ANN_NOW);
    }
}

static void gw_say_track(int tr)         /* "TRACK 2  SUB PRESS" */
{
    gw_txt t;
    gw_t0(&t);
    gw_track_text(&t, tr);
    app_say(t.t, ag_sound_name(gw_set.tr[tr & 3].sound));
}

static void gw_fx_text(gw_txt *t, int s)  /* "FX 3" */
{
    gw_ts(t, "FX ");
    gw_ti(t, s + 1);
}
static void gw_say_fx(int s)             /* "FX 3  CRUSH LOW" */
{
    gw_txt t;
    gw_t0(&t);
    gw_fx_text(&t, s);
    app_say(t.t, ag_fx_name(gw_set.fx[s % AG_FX_SLOTS][0]));
}

static void gw_bars_text(gw_txt *t, int n, const char *one, const char *more)   /* "1 BAR", "4 BARS" */
{
    gw_ti(t, n);
    gw_ts(t, n == 1 ? one : more);
}
/* what the player has to say: the side button stepped the tracks, SUSTAIN, the phrase, the loops */
static void gw_player_says(void)
{
    uint32_t n = agp_st.say_n;
    int code, arg, tr, cnt;
    gw_txt a, b;
    if (n == gw_ui.say_n)
        return;
    gw_ui.say_n = n;
    code = agp_st.say;
    arg = agp_st.say_arg;
    tr = arg & 3;
    cnt = arg >> 4;
    gw_t0(&a);
    gw_t0(&b);
    gw_track_text(&a, tr);
    switch (code) {
    case SAY_SIDE:
        gw_say_track(arg);
        return;
    case SAY_SUSTAIN:
        app_say("SUSTAIN", arg ? "ON" : "OFF");
        return;
    case SAY_PHRASE:
        app_say("PHRASE", arg ? "PLAYS" : "STOPS");
        return;
    case SAY_ARMED:
        gw_ts(&b, "COUNT-IN");
        break;
    case SAY_REC:
        gw_ts(&b, "RECORDING");
        break;
    case SAY_CLOSES:                                 /* REC came before the bar line: the take goes on to it */
        gw_ts(&b, "CLOSES AT ");
        gw_bars_text(&b, cnt, " BAR", " BARS");
        break;
    case SAY_LOOP:
        gw_ts(&b, "LOOP ");
        gw_bars_text(&b, cnt, " BAR", " BARS");
        break;
    case SAY_LAYER:
        gw_ts(&b, "LAYER ");
        gw_ti(&b, cnt);
        gw_ts(&b, " REC");
        break;
    case SAY_LAYER_DONE:
        gw_bars_text(&b, cnt, " LAYER", " LAYERS");
        break;
    case SAY_UNDONE:
        gw_ts(&b, cnt ? "LAYER OFF" : "LOOP OFF");
        break;
    case SAY_NOTHING_OFF:
        gw_ts(&b, "NOTHING TO UNDO");
        break;
    case SAY_CANCELLED:
        gw_ts(&b, "CALLED OFF");
        break;
    case SAY_CLEARED:
        gw_ts(&b, "LOOP CLEARED");
        break;
    case SAY_FULL:
        gw_ts(&b, "MEMORY FULL");
        break;
    case SAY_LAYERS_FULL:
        gw_ts(&b, "8 LAYERS FULL");
        break;
    case SAY_EMPTY:
        gw_ts(&b, "NO LOOP");
        break;
    case SAY_NOTHING_LAID:
        gw_ts(&b, "NOTHING PLAYED");
        break;
    case SAY_ALL_CLEARED:
        app_say("ALL LOOPS", "CLEARED");
        return;
    case SAY_CLEAR_ASK:
        app_say("CLEAR ALL?", "FX+PLAY AGAIN");
        return;
    case SAY_NO_LOOPS:
        app_say("NO LOOPS", "");
        return;
    case SAY_PLAY:
    case SAY_STOP:
        if ((int32_t)(gw_kp.hush - plat_ms()) > 0)  /* (0.9) the keep stops them and plays them on: its own words */
            return;
        app_say("LOOPS", code == SAY_PLAY ? "PLAY" : "STOP");
        return;
    default:
        return;
    }
    app_say(a.t, b.t);
}

/* a screen reader that has just started listening (or asks) hears where things stand */
static void gw_speak(uint32_t now)
{
    if (ann_on() && ann_where()) {
        gw_txt t;
        int sel = agp_st.sel & 3;
        gw_t0(&t);
        gw_ts(&t, APP_NAME ". ");
        gw_ts(&t, gw_ui.page == GW_PG_LINK ? "PAD LINK. " : gw_ui.page == GW_PG_SETUP ? "SETUP. " : gw_ui.page == GW_PG_CHECK ? "PAD CHECK. " : "");
        gw_track_text(&t, sel);
        gw_ts(&t, " ");
        gw_ts(&t, ag_sound_name(gw_set.tr[sel].sound));
        if (gw_set.md[sel].ch_on && gw_set.kpage != GW_KP_CHORDS)   /* (its own page says it below) */
            gw_ts(&t, ", CHORDS");
        if (gw_set.md[sel].arp_on && gw_set.kpage != GW_KP_ARP)
            gw_ts(&t, ", ARP");
        gw_ts(&t, ". KNOBS ");
        gw_ts(&t, GW_KP_NAME[gw_set.kpage]);
        if (gw_set.kpage == GW_KP_CHORDS) {          /* on or off, the type and the complexity */
            const gw_mods_t *m = &gw_set.md[sel];
            gw_ts(&t, m->ch_on ? ". CHORDS ON. " : ". CHORDS OFF. ");
            gw_ts(&t, AGC_TYPE_NAME[m->ch_type % AGC_TYPES]);
            gw_ts(&t, " ");
            gw_ts(&t, AGC_CPLX_NAME[m->ch_cplx % AGC_CPLX]);
        }
        if (gw_set.kpage == GW_KP_ARP) {             /* on or off, the preset, latched */
            const gw_mods_t *m = &gw_set.md[sel];
            gw_ts(&t, m->arp_on ? ". ARP ON. " : ". ARP OFF. ");
            gw_ts(&t, AGA_PRESET_NAME[m->arp_preset % AGA_PRESETS]);
            if (m->arp_latch)
                gw_ts(&t, ". LATCH");
        }
        if (gw_set.kpage == GW_KP_FX) {              /* the slot its knobs edit, and whether it is latched */
            int s = gw_ui.fx_cur % AG_FX_SLOTS;
            gw_ts(&t, ". ");
            gw_fx_text(&t, s);
            gw_ts(&t, " ");
            gw_ts(&t, ag_fx_name(gw_set.fx[s][0]));
            if (gw_ui.fx_lat >> s & 1u)
                gw_ts(&t, " LATCHED");
        }
        if (agp_st.demo)
            gw_ts(&t, ". PHRASE PLAYS");
        if (agp_st.tp_count > 0) {                   /* (0.4) the loops */
            gw_ts(&t, ". COUNT-IN");
        } else if (agp_st.lp_rec >= 0) {
            gw_ts(&t, ". RECORDING ");
            gw_track_text(&t, agp_st.lp_rec & 3);
        } else if (agp_st.tp_run) {
            gw_ts(&t, ". LOOPS PLAY");
        } else if (agp_st.lp_any) {
            gw_ts(&t, ". LOOPS STOPPED");
        }
        if (ag_voice_limit < AG_VOICES) {            /* voices shed to keep the sound whole (the status line's MAX) */
            gw_ts(&t, ". MAX ");
            gw_ti(&t, ag_voice_limit);
        }
        if (gw_ui.page == GW_PG_SETUP) {             /* the load, as SETUP's status line shows it */
            gw_ts(&t, ". CPU ");
            gw_ti(&t, (int32_t)plat_cpu_pct());
        }
        ann_say(t.t, 0, ANN_NOW);
    }
    ann_tick(now);
}

/* ------------------------------------------------------------ the pad link --- */
static void gw_usb_host(int on)          /* the USB port: a computer's (0) or a pad's, behind a powered hub (1) */
{
    plat_usb_host(on);
    gw_ui.usb_on = (uint8_t)(on != 0);
}

static void gw_hunt(uint32_t now)        /* look for the pad linked last, for a minute */
{
    gw_ui.hunt_until = 0;
    if (FM1B_BLE_CENTRAL && gw_set.auto_link && !gw_set.ble_off && gw_set.pad_name[0])
        gw_ui.hunt_until = (now + 60000u) | 1u;
}

static void gw_link_save(void)           /* SAVE on the link page: link the pad picked, or let the linked one go */
{
    int ev;
    if (!FM1B_BLE_CENTRAL || gw_set.ble_off) {
        app_say("BLUETOOTH", "IS OFF");
        return;
    }
    ev = btdev_save();
    if (ev == BTDEV_LET_GO) {
        gw_ui.hunt_until = 0;
        gw_post(PE_LINK_LOST, 0, 0);    /* (a finger still down on the pad let go of: its note-off will not come) */
    }
    if (ev == BTDEV_CONNECTING)
        app_say("LINKING", btdev_name());
    else
        app_say("PAD", btdev_word(ev));
}

static void gw_link(uint32_t now)
{
    int ev, m;
    uint32_t n = agp_st.surf_n;
    if (n != gw_ui.surf_n) {             /* a pad plays (by any way in) */
        gw_ui.surf_n = n;
        gw_ui.surf_t = now | 1u;
    }
    if (FM1B_BLE_CENTRAL) {
        int hunting = gw_ui.hunt_until != 0u;
        if (hunting && ((int32_t)(now - gw_ui.hunt_until) >= 0 || btdev_ready() || gw_set.ble_off || !gw_set.auto_link)) {
            hunting = 0;
            gw_ui.hunt_until = 0;
        }
        btdev_page((gw_ui.page == GW_PG_LINK || hunting) && !gw_set.ble_off);
        if (hunting && !btdev_busy()) {  /* the remembered pad is there: link it */
            int i, cnt = btdev_count();
            char name[21];
            for (i = 0; i < cnt; i++)
                if (btdev_found(i, name, 0) && gw_same(name, gw_set.pad_name)) {
                    btdev_choose(i);
                    if (btdev_save() == BTDEV_CONNECTING)
                        app_say("LINKING", name);
                    break;
                }
        }
        while ((ev = btdev_event()) != BTDEV_NONE) {
            if (ev == BTDEV_CONNECTED) {
                const char *nm = btdev_name();
                gw_ui.hunt_until = 0;
                app_say("PAD", "LINKED");
                if (nm[0] && !gw_same(nm, gw_set.pad_name)) {    /* remembered: looked for at the next power-on */
                    uint32_t i;
                    for (i = 0; i < 20u && nm[i]; i++)
                        gw_set.pad_name[i] = nm[i];
                    gw_set.pad_name[i] = 0;
                    gw_store();
                }
            } else if (ev == BTDEV_NO_ANSWER) {
                if (!hunting)
                    app_say("PAD", "NO ANSWER");
            } else if (ev == BTDEV_LOST) {
                app_say("PAD", "LOST");
                gw_post(PE_LINK_LOST, 0, 0);
                gw_ui.surf_t = 0;
                gw_hunt(now);
            } else if (ev == BTDEV_COMPUTER_GONE) {  /* a computer or a tablet that played over Bluetooth went away
                                                       * mid-note: what its notes hold is let go (as for the pad) */
                gw_post(PE_LINK_LOST, 0, 0);
            }
        }
    }
    m = plat_usb_host_msg();
    if (gw_stick_on())                   /* (0.10) the port is the stick's: its page says what it does */
        m = USBH_MSG_NONE;
    if (m == USBH_MSG_MIDI) {
        const char *nm = plat_usb_host_name();
        app_say("USB PAD", nm && nm[0] ? nm : "LINKED");
    } else if (m == USBH_MSG_NOMIDI) {
        app_say("USB", "NOT A MIDI DEVICE");
    } else if (m == USBH_MSG_LOW) {
        app_say("USB", "LOW SPEED DEVICE");
    } else if (m == USBH_MSG_LOST) {
        app_say("USB PAD", "LOST");
    }
    if (plat_usb_lost()) {               /* a USB session ended: what its notes hold is let go */
        gw_post(PE_LINK_LOST, 0, 0);
        gw_ui.surf_t = 0;
    }
}

/* The pad set up, every time it links (ag_pad.c): AFTERGLOW's settings out as ROLI's SysEx, its answers in, the
 * player told when the pad is set up (every channel a finger) and when its side button went */
static void gw_sysex_send(const uint8_t *m, int n, uint32_t to)     /* F0 .. F7 as USB-MIDI packets */
{
    int i = 0;
    while (i < n) {
        int left = n - i, k = left > 3 ? 3 : left;
        uint32_t cin = left > 3 ? 4u : left == 3 ? 7u : left == 2 ? 6u : 5u;
        uint32_t pkt = cin | (uint32_t)m[i] << 8 | (k > 1 ? (uint32_t)m[i + 1] << 16 : 0u) | (k > 2 ? (uint32_t)m[i + 2] << 24 : 0u);
        plat_midi_send(pkt, to);
        i += k;
    }
}

/* AFTERGLOW GRID, our program in the pad's memory (ag_grid.c), painted the way NOISE painted the pad: a melodic sound
 * in its two colours, a gradient through the octave from the key, the root white, the notes outside the scale a dim
 * slate; a kit a colour a drum. A sweep across when the track changes. The side button: a tap is the next track. */
static uint32_t gw_mix(uint32_t a, uint32_t b, int t256)
{
    uint32_t o = 0;
    int s;
    for (s = 0; s < 24; s += 8)
        o |= ((((a >> s) & 255u) * (uint32_t)(256 - t256) + ((b >> s) & 255u) * (uint32_t)t256) >> 8) << s;
    return o;
}
static int gw_pcl(int note) { return ((note - (int)gw_set.key) % 12 + 12) % 12; }   /* its place in the octave from the key */
static uint32_t gw_note_col(int track, int note)     /* a pad's colour as NOISE gave it (0xRRGGBB) */
{
    int s = gw_set.tr[track & 3].sound;
    if (agp_is_root(note))
        return 0xFFFFFFu;
    if (!agp_in_scale(note))
        return 0x373744u;
    return gw_mix(ag_sound_col(s, 0), ag_sound_col(s, 1), gw_pcl(note) * 256 / 12);
}
static int gw_grid_pad(int sq, int g) { return (g - 1 - sq / g) * g + sq % g; }   /* a square (bottom left 0) -> the pad's own number */
static uint32_t gw_grid_key = 0xFFFFFFFFu, gw_grid_down, gw_grid_up;
static int gw_grid_feel = -1, gw_grid_sel = -1;
static int gw_screens(uint32_t now);     /* (0.5) the side button, and the pad's screens of our own: 1 = one is up */
static void gw_screens_off(void);        /* the program went: back to PLAY */
static void gw_grid(uint32_t now)
{
    static const int8_t CURVE[3] = {3, 1, 0}, FLOOR[3] = {25, 10, 0}, GLOWF[3] = {40, 25, 15};
    uint32_t w[25], key = 2166136261u;
    int i, g, sel, snd, sweep, f;
    if (agrid.state != AGRID_ON) {
        gw_grid_key = 0xFFFFFFFFu;
        gw_grid_feel = -1;
        gw_grid_sel = -1;
        gw_grid_down = agrid.down_n;
        gw_grid_up = agrid.up_n;
        gw_screens_off();
        return;
    }
    f = gw_set.feel > 2u ? 2 : (int)gw_set.feel;         /* PAD FEEL: SOFT bends light touches up most, glows under the lightest */
    if (f != gw_grid_feel) {
        gw_grid_feel = f;
        agrid_touch(CURVE[f], FLOOR[f], 64, GLOWF[f]);
    }
    if (gw_screens(now))                                 /* the side button; a screen of ours is up */
        return;
    sel = (int)agp_st.sel & (AG_TRACKS - 1);
    snd = gw_set.tr[sel].sound;
    g = agp_grid_n();
    key = gw_h(key, (uint32_t)sel);
    key = gw_h(key, (uint32_t)snd);
    key = gw_h(key, (uint32_t)g);
    key = gw_h(key, gw_set.key);
    key = gw_h(key, gw_set.scale);
    key = gw_h(key, gw_set.pad_notes);
    key = gw_h(key, (uint32_t)(gw_set.grid_oct + 8));
    if (key == gw_grid_key)
        return;
    sweep = gw_grid_sel < 0 ? AGRID_DOWN : sel != gw_grid_sel ? (sel == ((gw_grid_sel + 1) & (AG_TRACKS - 1)) ? AGRID_RIGHT : AGRID_LEFT)
          : AGRID_NONE;
    gw_grid_key = key;
    gw_grid_sel = sel;
    for (i = 0; i < 25; i++)
        w[i] = 0;
    if (ag_sound_is_kit(snd)) {
        for (i = 0; i < g * g; i++)
            w[gw_grid_pad(i, g)] = AGRID_OWN | ag_kit_col(snd, i);
    } else {
        for (i = 0; i < g * g; i++)
            w[gw_grid_pad(i, g)] = AGRID_OWN | gw_note_col(sel, agp_grid_note(sel, i % g, i / g));
        agrid_colours(0xFFFFFFu, ag_sound_col(snd, 0), 0x373744u);
    }
    agrid_screen(w, g * g, sweep);
}

static void gw_pad(uint32_t now)
{
    static const int8_t BEND[6] = {48, 2, 12, 24, 48, 96};
    uint32_t to = 0;
    int32_t g, h, k, o;
    int set;
    if (FM1B_BLE_CENTRAL && btdev_ready())
        to = TO_BLE_DEV;
    else if (plat_usb_host_state() == USBH_CONNECTED && !gw_stick_on())   /* (0.10: not the stick) */
        to = TO_USB;
    if (to != gw_pad_to) {               /* linked, gone, or moved from one way in to the other */
        if (gw_pad_to) {
            apad_link(0, now);
            agrid_link(0, now);
        }
        gw_screens_off();                /* (PLAY; a loop's REC held on a screen of ours: let go) */
        gw_pad_set = 0;
        gw_pad_to = to;
        apad_hook = agrid_hook;
        if (to) {
            apad_link(1, now);
            apad_named(to == TO_USB ? plat_usb_host_name() : FM1B_BLE_CENTRAL ? btdev_name() : "");   /* (0.10) a Lightpad */
            agrid_link(1, now);
        }
    }
    while (gw_sx_r != gw_sx_w) {         /* what the pad said */
        uint32_t r = gw_sx_r % GW_SX_N;
        apad_rx(gw_sx[r], gw_sx_len[r], now);
        gw_sx_r = gw_sx_r + 1u;
    }
    if (!to) {
        agp_set.pad_link = 0;
        agp_set.slide_rel = 0;
        return;
    }
    agp_pad_wants(&g, &h, &k, &o);       /* what the pad shows: the track's grid, AFTERGLOW's key, scale, octave */
    apad_want(APAD_GRID, g);
    apad_want(APAD_HIDE, h);
    apad_want(APAD_KEY, k);
    apad_want(APAD_OCTAVE, o);
    apad_want(APAD_SCALE, apad_scale_id(gw_set.scale));
    apad_want(APAD_BEND, BEND[gw_set.bend < 6u ? gw_set.bend : 0]);
    apad_want(APAD_SLIDE_MODE, gw_set.slide_abs ? 0 : 2);   /* FROM THE MIDDLE: where the finger is; else from the touch */
    apad_want(APAD_MPE, gw_set.mpe == 2u ? 2 : 1);          /* (MPE OFF: the pad in single-channel mode, as asked) */
    apad_feel(gw_set.feel);
    {
        uint32_t room = plat_midi_out_room(to);
        if (room >= 8u) {                /* (a setting is six packets: one at a time, when they all fit) */
            uint8_t m[256];
            int n = apad_next(now, m);
            if (!n && room >= 34u) {     /* AFTERGLOW GRID's packets: up to 96 bytes (32 packets), what the queue has room for */
                int cap = (int)(room - 2u) * 3;
                n = agrid_next(now, m, cap > 96 ? 96 : cap);
            }
            if (n > 0)
                gw_sysex_send(m, n, to);
        }
    }
    set = apad.answers == APAD_ASK_YES || apad.answers == APAD_ASK_API;
    gw_pad_set = set && gw_set.mpe != 2u;            /* (MPE OFF: the pad is read as a keyboard, as asked) */
    agp_set.pad_link = set;
    agp_set.slide_rel = set && apad.got[APAD_SLIDE_MODE] == 2;
    gw_grid(now);
    if (agrid.state == AGRID_ON)         /* (AFTERGLOW GRID: the side button goes through gw_grid) */
        gw_ui.side_n = apad.side_n;
    else if (apad.side_n != gw_ui.side_n) {   /* the side button (ROLI's own program): the next track */
        gw_ui.side_n = apad.side_n;
        gw_post(PE_SIDE, 0, 0);
    }
}

#define GW_SURF_MS 60000u                /* a pad that came in by MIDI (through a computer) is named this long after it played */
static int gw_surf(uint32_t now) { return gw_ui.surf_t && now - gw_ui.surf_t < GW_SURF_MS; }

static void gw_link_text(gw_txt *o, uint32_t now)    /* the pad's link in a line */
{
    gw_t0(o);
    if (plat_usb_host_state() == USBH_CONNECTED) {
        const char *nm = plat_usb_host_name();
        gw_ts(o, "PAD: USB ");
        gw_ts(o, nm);
    } else if (FM1B_BLE_CENTRAL && btdev_ready()) {
        gw_ts(o, "PAD: BT ");
        gw_ts(o, btdev_name());
    } else if (FM1B_BLE_CENTRAL && btdev_busy()) {
        gw_ts(o, "LINKING ");
        gw_ts(o, btdev_name());
    } else if (gw_surf(now)) {
        gw_ts(o, "PAD: MIDI IN");
    } else if (gw_ui.hunt_until) {
        gw_ts(o, "LOOKING FOR ");
        gw_ts(o, gw_set.pad_name);
    } else if (gw_ui.usb_on) {
        gw_ts(o, "USB: LOOKING FOR A PAD");
    } else {
        gw_ts(o, gw_ui.page == GW_PG_MAIN ? "NO PAD: KEYS PLAY, GLO LINKS" : "NO PAD LINKED");
    }
}

/* ------------------------------------------------------------------ setup --- */
/* (with a ROLI pad linked, MPE, BEND RANGE, SLIDE, KEY, SCALE, GRID OCTAVE, PAD FEEL and PAD NOTES go to the pad too) */
enum { GW_S_KPRESS, GW_S_MPE, GW_S_BEND, GW_S_SLIDE, GW_S_KEY, GW_S_SCALE, GW_S_GOCT, GW_S_FEEL, GW_S_PNOTES, GW_S_VEL,
       GW_S_SENS, GW_S_CLICK, GW_S_BLE, GW_S_AUTO, GW_S_USB, GW_S_BANK, GW_S_STICK, GW_S_ABOUT, GW_S_N };
static const char *const GW_S_NAME[GW_S_N] = {"KEY PRESSURE", "MPE", "BEND RANGE", "SLIDE", "KEY", "SCALE", "GRID OCTAVE",
                                              "PAD FEEL", "PAD NOTES", "KEY VELOCITY", "KEY PRESSURE FEEL", "CLICK",
                                              "BLUETOOTH", "AUTO LINK", "USB PORT", "SAMPLE BANK", "USB STICK", "VERSION"};
static const char *const GW_FEEL[3] = {"SOFT", "MEDIUM", "FIRM"};

static int32_t gw_step(uint8_t *p, int32_t d, int32_t max)   /* a setting moved by d within 0..max */
{
    int32_t v = clamp((int32_t)*p + d, 0, max);
    if (v != (int32_t)*p) {
        *p = (uint8_t)v;
        gw_dirty = 1;
    }
    return v;
}
static int32_t gw_scale(int32_t d)                 /* the scale moved by d in the order they are read in */
{
    return gw_step(&gw_set.scale, agp_scale_step(gw_set.scale, (int)d) - (int32_t)gw_set.scale, AGP_SCALES - 1);
}
static int32_t gw_step8(int8_t *p, int32_t d, int32_t lo, int32_t hi)
{
    int32_t v = clamp((int32_t)*p + d, lo, hi);
    if (v != (int32_t)*p) {
        *p = (int8_t)v;
        gw_dirty = 1;
    }
    return v;
}

/* setup row it: moved by d (0: only read), and its value as text */
static void gw_item(int it, int32_t d, gw_txt *o)
{
    static const char *const MPE[3] = {"AUTO", "EVERY CHANNEL", "OFF"};
    static const char *const BEND[6] = {"AUTO", "2", "12", "24", "48", "96"};
    static const char *const ONOFF[2] = {"OFF", "ON"};
    int32_t v;
    gw_t0(o);
    switch (it) {
    case GW_S_KPRESS:
        gw_ts(o, ONOFF[gw_step(&gw_set.key_press, d, 1)]);
        break;
    case GW_S_MPE:
        gw_ts(o, MPE[gw_step(&gw_set.mpe, d, 2)]);
        break;
    case GW_S_BEND:
        v = gw_step(&gw_set.bend, d, 5);
        gw_ts(o, BEND[v]);
        if (!v) {                                    /* what the pad said, or 48 */
            gw_ts(o, " (");
            gw_ti(o, agp_st.bend_st);
            gw_ts(o, ")");
        }
        break;
    case GW_S_SLIDE:
        gw_ts(o, gw_step(&gw_set.slide_abs, d, 1) ? "FROM THE MIDDLE" : "FROM THE TOUCH");
        break;
    case GW_S_KEY:
        gw_ts(o, AGP_KEY_NAME[gw_step(&gw_set.key, d, 11)]);
        break;
    case GW_S_SCALE:
        gw_ts(o, AGP_SCALE_NAME[gw_scale(d)]);
        break;
    case GW_S_GOCT:
        gw_tsigned(o, gw_step8(&gw_set.grid_oct, d, -2, 2));
        break;
    case GW_S_FEEL:                                  /* how hard the pad has to be played: our curves and its own */
        gw_ts(o, GW_FEEL[gw_step(&gw_set.feel, d, 2)]);
        break;
    case GW_S_PNOTES:
        gw_ts(o, gw_step(&gw_set.pad_notes, d, 1) ? "SCALE ONLY" : "ALL, SCALE LIT");
        break;
    case GW_S_VEL:
        v = gw_step8(&gw_set.curve, d, -5, 5);
        touch_curve(v);
        gw_tsigned(o, v);
        break;
    case GW_S_SENS:
        v = gw_step8(&gw_set.sens, d, -5, 5);
        touch_sens(v);
        gw_tsigned(o, v);
        break;
    case GW_S_CLICK:                                 /* (0.4) the loops' click: a bar of it before a first loop, and on the
                                                       beats while one is laid (RECORDING), always, the count-in only, never */
        gw_ts(o, AGL_CLICK_NAME[gw_step(&gw_set.click, d, AGL_CLICKS - 1)]);
        break;
    case GW_S_BLE:
        v = !gw_set.ble_off;
        if ((d > 0 && !v) || (d < 0 && v)) {
            v = !v;
            gw_set.ble_off = (uint8_t)!v;
            gw_dirty = 1;
            plat_ble_enable(v);
        }
        gw_ts(o, ONOFF[v]);
        break;
    case GW_S_AUTO:
        gw_ts(o, ONOFF[gw_step(&gw_set.auto_link, d, 1)]);
        break;
    case GW_S_USB:
        v = gw_set.usb_host;
        if (gw_step(&gw_set.usb_host, d, 1) != v)
            gw_usb_host(gw_set.usb_host);
        gw_ts(o, gw_set.usb_host ? "A PAD (POWERED HUB)" : "COMPUTER");
        break;
    case GW_S_BANK:                                  /* written from a computer (tools/bank): only shown here */
        if (gw_bk.writing) {
            gw_ts(o, "WRITING");
        } else if (ag_bank_sounds() > 0) {
            char nm[15];
            const char *b = ag_bank_name();
            uint32_t i;
            for (i = 0; i < 14u && b[i]; i++)        /* (a long name cut to fit the row) */
                nm[i] = b[i];
            nm[i] = 0;
            gw_ts(o, nm);
            gw_ts(o, ", ");
            gw_ti(o, ag_bank_sounds());
        } else {
            gw_ts(o, "NONE");
        }
        break;
    case GW_S_STICK:                                 /* (0.10) the bank made of a USB stick's sounds: KNOB 1 opens its page */
        if (d) {
            gw_stick_open(plat_ms());
            d = 0;
        }
        gw_ts(o, "KNOB 1: ITS SOUNDS");
        break;
    default:
        gw_ts(o, "FM-1 " APP_VERSION);
        break;
    }
    if (d)
        gw_apply();
}

/* ------------------------------------------------------------------ knobs --- */
/* Six pages of four (ALGO, or HOME on the main page; FX, SEQ held and ARP held open and close the last three): SOUND =
 * the selected track's three macros, named by its sound, and SPACE; MIX = the track's LEVEL, PAN and OCTAVE, and the
 * TEMPO (the echo, a kit's rolls, PLAY's phrase, the arps); KEY = KEY, SCALE, PAD NOTES and PAD FEEL; FX = the FX slot
 * last touched: its effect's X, Y and Z (named by the effect) and its LATCH (right: on without a touch, left: off);
 * CHORDS = the track's SIZE (Studio's complexity), STRUM, ADD BASS and INVERT (SELECT: the TYPE); ARP = its PATTERN, DENSITY,
 * OCTAVES and LATCH (SELECT: the PRESET). No two knobs do the same.
 * Knob i of a page for track t: moved by d (0: only read), its name, its value as text */
static int gw_knob_wide(int page, int i)          /* 0..100 */
{
    return page == GW_KP_SOUND || (page == GW_KP_MIX && i < 2) || (page == GW_KP_FX && i < 3) || (page == GW_KP_ARP && i == 1);
}
static int32_t gw_onoff(uint8_t *p, int32_t d)    /* a switch on a knob: right on, left off */
{
    int32_t v = *p ? 1 : 0;
    if ((d > 0 && !v) || (d < 0 && v)) {
        v = !v;
        *p = (uint8_t)v;
        gw_dirty = 1;
    }
    return v;
}
static int32_t gw_knob(int page, int i, int t, int32_t d, const char **name, gw_txt *o)
{
    gw_track_t *p = &gw_set.tr[t & 3];
    int32_t v;
    gw_t0(o);
    if (page == GW_KP_SOUND) {
        if (i < 3) {
            *name = ag_sound_macro(p->sound, i);
            v = gw_step(&p->m[i], d, 100);
        } else {
            *name = "SPACE";
            v = gw_step(&gw_set.space, d, 100);
        }
        gw_ti(o, v);
    } else if (page == GW_KP_MIX) {
        if (i == 0) {
            *name = "LEVEL";
            v = gw_step(&p->level, d, 100);
            gw_ti(o, v);
        } else if (i == 1) {                         /* PAN: L50 .. C .. R50 */
            *name = "PAN";
            v = gw_step(&p->pan, d, 100);
            if (v == 50)
                gw_ts(o, "C");
            else {
                gw_ts(o, v < 50 ? "L" : "R");
                gw_ti(o, v < 50 ? 50 - v : v - 50);
            }
        } else if (i == 2) {
            *name = "OCTAVE";
            v = gw_step8(&p->oct, d, -2, 2);
            gw_tsigned(o, v);
        } else {
            *name = "TEMPO";
            v = clamp((int32_t)gw_set.tempo + d, GW_TEMPO_LO, GW_TEMPO_HI);
            if (v != (int32_t)gw_set.tempo) {
                gw_set.tempo = (uint8_t)v;
                gw_dirty = 1;
            }
            gw_ti(o, v);
        }
    } else if (page == GW_KP_CHORDS) {
        gw_mods_t *m = &gw_set.md[t & 3];
        if (i == 0) {
            *name = "SIZE";                          /* (Studio's COMPLEXITY: the long name runs into STRUM) */
            v = gw_step(&m->ch_cplx, d, AGC_CPLX - 1);
            gw_ts(o, AGC_CPLX_NAME[v]);
        } else if (i == 1) {                         /* STRUM: DOWN 100 .. OFF .. UP 100 */
            *name = "STRUM";
            v = clamp((int32_t)m->ch_strum + d, -100, 100);
            if (v != (int32_t)m->ch_strum) {
                m->ch_strum = (int8_t)v;
                gw_dirty = 1;
            }
            if (!v)
                gw_ts(o, "OFF");
            else {
                gw_ts(o, v > 0 ? "UP " : "DOWN ");
                gw_ti(o, v > 0 ? v : -v);
            }
        } else if (i == 2) {
            *name = "ADD BASS";
            v = gw_onoff(&m->ch_bass, d);
            gw_ts(o, v ? "ON" : "OFF");
        } else {
            *name = "INVERT";                        /* (AUTO INVERT) */
            v = gw_step(&m->ch_inv, d, 2);
            gw_ts(o, v == 2 ? "4 VOICES" : v ? "ON" : "OFF");
        }
    } else if (page == GW_KP_ARP) {
        gw_mods_t *m = &gw_set.md[t & 3];
        if (i == 0) {
            *name = "PATTERN";
            v = gw_step(&m->arp_pat, d, AGA_PATS - 1);
            gw_ts(o, AGA_PAT_NAME[v]);
        } else if (i == 1) {
            *name = "DENSITY";
            v = gw_step(&m->arp_dens, d, 100);
            gw_ti(o, v);
        } else if (i == 2) {
            *name = "OCTAVES";
            v = clamp((int32_t)m->arp_oct + d, 1, 4);
            if (v != (int32_t)m->arp_oct) {
                m->arp_oct = (uint8_t)v;
                gw_dirty = 1;
            }
            gw_ti(o, v);
        } else {
            *name = "LATCH";
            v = gw_onoff(&m->arp_latch, d);
            gw_ts(o, v ? "ON" : "OFF");
        }
    } else if (page == GW_KP_FX) {
        int s = gw_ui.fx_cur % AG_FX_SLOTS;
        if (i < 3) {
            *name = ag_fx_macro(gw_set.fx[s][0], i);
            v = gw_step(&gw_set.fx[s][1 + i], d, 100);
            gw_ti(o, v);
        } else {                                     /* LATCH: kept on until turned back (not saved) */
            *name = "LATCH";
            v = (int32_t)(gw_ui.fx_lat >> s & 1u);
            if ((d > 0 && !v) || (d < 0 && v)) {
                v = !v;
                gw_ui.fx_lat ^= (uint8_t)(1u << s);
            }
            gw_ts(o, v ? "ON" : "OFF");
        }
    } else {
        if (i == 0) {
            *name = "KEY";
            v = gw_step(&gw_set.key, d, 11);
            gw_ts(o, AGP_KEY_NAME[v]);
        } else if (i == 1) {
            *name = "SCALE";
            v = gw_scale(d);
            gw_ts(o, AGP_SCALE_NAME[v]);
        } else if (i == 2) {
            *name = "PAD NOTES";
            v = gw_step(&gw_set.pad_notes, d, 1);
            gw_ts(o, v ? "SCALE" : "ALL");
        } else {
            *name = "PAD FEEL";
            v = gw_step(&gw_set.feel, d, 2);
            gw_ts(o, GW_FEEL[v]);
        }
    }
    if (d)
        gw_apply();
    return v;
}

static void gw_say_kpage(void)           /* a page's name, and what is special about it */
{
    int k = gw_set.kpage;
    if (k == GW_KP_FX)
        app_say("FX PAGE", "TOP ROW: 7 EFFECTS");
    else if (k == GW_KP_CHORDS)
        app_say("CHORDS PAGE", "SELECT: TYPE");
    else if (k == GW_KP_ARP)
        app_say("ARP PAGE", "SELECT: PRESET");
    else
        app_say("KNOBS", GW_KP_NAME[k]);
}

static void gw_kpage(int32_t d)          /* the knobs' page: SOUND, MIX, KEY, FX, CHORDS, ARP and round */
{
    uint8_t was = gw_set.kpage;
    gw_set.kpage = (uint8_t)(((int32_t)gw_set.kpage + (d < 0 ? GW_KP_N - 1 : 1)) % GW_KP_N);
    gw_ui.pad_t = 0;                                 /* (the picture: the page's own, at the next frame) */
    if (GW_KP_MOD(gw_set.kpage) && !GW_KP_MOD(was))
        gw_ui.kp_back = was;
    gw_say_kpage();
}

/* FX tapped, SEQ or ARP held: that module's page (from any page), or, on it, back to the knobs' page before it. On the
   FX page the top row's seven keys are its slots (app_tick): held, an effect is on; the knobs edit the slot touched
   last; SELECT picks its effect. On CHORDS, SELECT picks the chords' type; on ARP, the arp's preset */
static void gw_mod_page(int kp)
{
    gw_ui.pad_t = 0;                                 /* (the picture: the page's own, at the next frame) */
    if (gw_ui.page != GW_PG_MAIN) {
        gw_ui.page = GW_PG_MAIN;
        gw_ui.all = 1;
    } else if (gw_set.kpage == kp) {
        gw_set.kpage = GW_KP_MOD(gw_ui.kp_back) ? GW_KP_SOUND : gw_ui.kp_back;
        gw_say_kpage();
        return;
    }
    if (!GW_KP_MOD(gw_set.kpage))
        gw_ui.kp_back = gw_set.kpage;
    gw_set.kpage = (uint8_t)kp;
    gw_say_kpage();
}
static void gw_fx_page(void) { gw_mod_page(GW_KP_FX); }

/* SEQ tapped: the selected track's chords on or off; ARP tapped: its arp. A kit plays no chords (its arp rolls its
   drums) */
static void gw_mod_toggle(int arp)
{
    int sel = agp_st.sel & 3;
    gw_mods_t *m = &gw_set.md[sel];
    uint8_t *on = arp ? &m->arp_on : &m->ch_on;
    *on = (uint8_t)!*on;
    gw_dirty = 1;
    gw_apply();
    if (arp)
        app_say(*on ? "ARP ON" : "ARP OFF", *on ? AGA_PRESET_NAME[m->arp_preset % AGA_PRESETS] : "");
    else
        app_say(*on ? "CHORDS ON" : "CHORDS OFF",
                !*on ? "" : ag_sound_is_kit(gw_set.tr[sel].sound) ? "NOT ON A KIT" : AGC_TYPE_NAME[m->ch_type % AGC_TYPES]);
}

/* SELECT on CHORDS: the type (SMART, MAJOR ..); on ARP: the preset (Studio's ten) */
static void gw_mod_pick(int arp, int32_t e)
{
    gw_mods_t *m = &gw_set.md[agp_st.sel & 3];
    if (arp) {
        uint8_t was = m->arp_preset;
        gw_step(&m->arp_preset, e, AGA_PRESETS - 1);
        if (m->arp_preset != was)                    /* (0.7) a new preset: its layers as it has them */
            memset(&gw_set.ln[agp_st.sel & 3], 0, sizeof gw_set.ln[0]);
        app_say("PRESET", AGA_PRESET_NAME[m->arp_preset % AGA_PRESETS]);
    } else {
        gw_step(&m->ch_type, e, AGC_TYPES - 1);
        app_say("TYPE", AGC_TYPE_NAME[m->ch_type % AGC_TYPES]);
    }
    gw_apply();
}

static void gw_fx_kind(int32_t e)         /* SELECT on the FX page: the slot's effect, its macros as that one comes */
{
    int s = gw_ui.fx_cur % AG_FX_SLOTS;
    int32_t v = clamp((int32_t)gw_set.fx[s][0] + e, 0, FX_N - 1);
    if (v != (int32_t)gw_set.fx[s][0]) {
        ag_fx_slot f;
        ag_fx_kind_default((int)v, &f);
        gw_fx_put(s, &f);
        gw_dirty = 1;
        gw_apply();
    }
    gw_say_fx(s);
}

/* ------------------------------------------------------------------ input --- */
static void gw_turn(int enc, int32_t e, uint32_t now)
{
    int sel = agp_st.sel & 3;
    gw_txt t;
    if (gw_ui.page == GW_PG_STICK) {                 /* (0.10) SELECT: the row; KNOB 1: its sound in or out */
        if (enc == EN_SELECT)
            gw_st_select(e);
        else if (enc == EN_K1)
            gw_st_knob(e);
        return;
    }
    if (gw_ui.page == GW_PG_SETUP) {
        if (enc == EN_SELECT) {
            gw_ui.row = (uint8_t)clamp((int32_t)gw_ui.row + e, 0, GW_S_N - 1);
            if (gw_ui.row < gw_ui.top)
                gw_ui.top = gw_ui.row;
            if (gw_ui.row >= gw_ui.top + GW_ROWS)
                gw_ui.top = (uint8_t)(gw_ui.row - GW_ROWS + 1);
            gw_item(gw_ui.row, 0, &t);
        } else if (enc == EN_K1) {                   /* KNOB 1 alone changes the row: no two knobs do the same */
            gw_item(gw_ui.row, e, &t);
        } else {
            return;
        }
        if (ann_on())
            ann_say(GW_S_NAME[gw_ui.row], t.t, ANN_NOW);
        return;
    }
    if (gw_ui.page == GW_PG_LINK) {
        if (enc == EN_SELECT) {
            char name[21];
            btdev_choose(btdev_pick() + e);
            if (ann_on() && btdev_found(btdev_pick(), name, 0))
                ann_say("PAD", name, ANN_NOW);
        } else if (enc == EN_K1) {                   /* KNOB 1 to the right: the USB port hosts a pad */
            gw_item(GW_S_USB, e > 0 ? 1 : -1, &t);
            app_say("USB PORT", gw_set.usb_host ? "A PAD" : "COMPUTER");
        }
        return;
    }
    if (enc == EN_SELECT && gw_set.kpage == GW_KP_FX) {
        gw_fx_kind(e);
    } else if (enc == EN_SELECT && (gw_set.kpage == GW_KP_CHORDS || gw_set.kpage == GW_KP_ARP)) {
        gw_mod_pick(gw_set.kpage == GW_KP_ARP, e);
    } else if (enc == EN_SELECT) {
        int to = clamp(sel + e, 0, AG_TRACKS - 1);
        gw_post(PE_SELECT, to, 0);
        gw_say_track(to);
    } else if (enc == EN_ALGO) {
        gw_kpage(e);
    } else if (enc == EN_PRESET) {               /* the selected track's sound: its notes let go, its macros as made */
        gw_track_t *p = &gw_set.tr[sel];
        int32_t v = clamp((int32_t)p->sound + e, 0, ag_sound_count() - 1);
        if (v != (int32_t)p->sound) {
            gw_post(PE_TRACK_OFF, sel, 0);
            p->sound = (uint8_t)v;
            p->m[0] = p->m[1] = p->m[2] = 50;
            gw_dirty = 1;
            gw_apply();
        }
        gw_say_track(sel);
    } else if (enc >= EN_K1 && enc <= EN_K4) {
        const char *name;
        int i = enc - EN_K1, page = gw_set.kpage;
        int32_t d = gw_knob_wide(page, i) ? e * (e > 2 || e < -2 ? 4 : 2) : page == GW_KP_MIX && i == 3 ? e * (e > 2 || e < -2 ? 4 : 1)
                  : page == GW_KP_CHORDS && i == 1 ? e * 5 : e;
        gw_knob(page, i, sel, d, &name, &t);
        gw_ui.knob_t[i] = now | 1u;
        if (ann_on()) {
            gw_txt s;
            gw_t0(&s);
            gw_ts(&s, name);
            gw_ts(&s, " ");
            gw_ts(&s, t.t);
            ann_later(s.t, 0, 300u, now);
        }
    }
}

static void gw_page(int page)
{
    if (gw_ui.page == GW_PG_STICK && page != GW_PG_STICK) {   /* (0.10) the stick's page left: the port back */
        if (gw_st.st == GW_ST_MAKE) {
            app_say("WAIT", "THE BANK IS BEING MADE");
            return;
        }
        gw_stick_close(plat_ms());
    }
    gw_ui.page = (uint8_t)page;
    gw_ui.all = 1;
    app_say(page == GW_PG_LINK ? "PAD LINK" : page == GW_PG_SETUP ? "SETUP" : page == GW_PG_CHECK ? "PAD CHECK" : page == GW_PG_STICK ? "USB STICK" : APP_NAME,
            page == GW_PG_LINK ? "SAVE LINKS" : page == GW_PG_SETUP ? "SELECT + KNOB 1" : page == GW_PG_CHECK ? "PLAY THE PAD" : page == GW_PG_STICK ? "LOOKING" : "");
}

/* OCT- / OCT+: the keys an octave down or up, and the pad's grid with them (its lights move). FX held: the key a
   semitone down or up (the pad relights). Both at once: back to the middle */
static void gw_octave(int32_t d, uint32_t btn)
{
    gw_txt t;
    gw_t0(&t);
    if (btn >> B_FX & 1u) {
        gw_set.key = (uint8_t)((gw_set.key + 12u + (uint32_t)(d > 0 ? 1 : 11)) % 12u);
        gw_dirty = 1;
        gw_ui.fx_used = 1;
        gw_apply();
        app_say("KEY", AGP_KEY_NAME[gw_set.key]);
        return;
    }
    if (btn >> (d > 0 ? B_OCTDN : B_OCTUP) & 1u) {   /* the other one is held too */
        gw_step8(&gw_set.octave, -gw_set.octave, -2, 2);
        gw_step8(&gw_set.grid_oct, -gw_set.grid_oct, -2, 2);
    } else {
        gw_step8(&gw_set.octave, d, -2, 2);
        gw_step8(&gw_set.grid_oct, d, -2, 2);
    }
    gw_apply();
    gw_tsigned(&t, gw_set.octave);
    app_say("OCTAVE", t.t);
}

static void gw_mute(int tr)              /* FX + a track's button: it goes quiet, or comes back */
{
    gw_txt t;
    gw_track_t *p = &gw_set.tr[tr & 3];
    p->mute = (uint8_t)!p->mute;
    gw_dirty = 1;
    gw_ui.fx_used = 1;
    gw_apply();
    gw_t0(&t);
    gw_track_text(&t, tr);
    app_say(t.t, p->mute ? "MUTED" : "PLAYS");
}

/* the lights: the selected track's button (blinking while it is muted; a muted track's button dark), ARP while its arp
 * is on, SEQ while its chords are, PLAY green while the loops or the phrase play, REC while a loop or a layer is laid
 * (blinking through the count-in), SAVE while something is not saved, GLO off the
 * main page, FX on the FX page (blinking elsewhere while an effect is latched); the keys: the held ones lit, the
 * scale's roots at the middle level and its other notes glowing (a kit: its sixteen drums), and with chords or an arp
 * on, the notes they sound lit like a held key's; on the FX page the top row: a slot lit while its effect is on, at the
 * middle level while its tail rings, glowing otherwise */
static void gw_leds(uint32_t btn, uint32_t keys, uint32_t now)
{
    static const uint8_t TB[AG_TRACKS] = {B_SEL, B_ENV, B_LFO, B_EDIT};
    uint32_t b = 0, dim, dk = 0, mk = 0, ck = 0, i, blink = (now >> 8) & 1u, all = (1u << NB) - 1u;
    int sel = agp_st.sel & 3, fxp = gw_set.kpage == GW_KP_FX && gw_ui.page == GW_PG_MAIN;
    uint32_t dark = 0, top = ((1u << AG_FX_SLOTS) - 1u) << GW_FX_K0;
    for (i = 0; i < AG_TRACKS; i++) {
        if (gw_set.tr[i].mute)
            dark |= 1u << TB[i];
        if ((int)i == sel && (!gw_set.tr[i].mute || blink))
            b |= 1u << TB[i];
    }
    if (gw_set.md[sel].arp_on)
        b |= 1u << B_ARP;
    if (gw_set.md[sel].ch_on)
        b |= 1u << B_SEQ;
    if (gw_dirty)
        b |= 1u << B_SAVE;
    if (agp_st.lp_rec >= 0) {            /* REC: laying; the count-in blinks it on the beats */
        int st = agp_st.lp_st[agp_st.lp_rec & 3];
        if (st == AGL_REC || st == AGL_DUB || (st == AGL_ARMED && (agp_st.tp_count & 1)))
            b |= 1u << B_REC;
    }
    if (gw_ui.page != GW_PG_MAIN)
        b |= 1u << B_GLO;
    if ((btn >> B_FX & 1u) || fxp || (gw_ui.fx_lat && blink))
        b |= 1u << B_FX;
    dim = all & ~b & ~dark;
    if (agp_st.demo || agp_st.tp_run)    /* PLAY: its green LED */
        b |= LED_PLAY_GREEN;
    if (dim >> B_PLAY & 1u)
        dim = (dim & ~(1u << B_PLAY)) | (agp_st.demo || agp_st.tp_run ? 0u : LED_PLAY_GREEN);
    if (ag_sound_is_kit(gw_set.tr[sel].sound)) {
        dk = 0xFFFFu;                    /* (keys 0..15: the kit's drums) */
    } else {
        for (i = 0; i < NKEYS; i++) {
            int n = agp_key_note((int)i);
            if (agp_is_root(n))
                mk |= 1u << i;
            else if (agp_in_scale(n))
                dk |= 1u << i;
        }
    }
    if (gw_set.md[sel].arp_on || gw_set.md[sel].ch_on) {   /* the notes chords and arps sound, lit where a key plays them */
        int k0 = agp_key_note(0);                    /* (the keys: a semitone each from key 0) */
        for (i = 0; i < AG_VOICES; i++) {
            int k = ag_st.v_note[i] - k0;
            if (ag_st.v_track[i] == sel && ag_st.v_amp[i] >= 0.02f && k >= 0 && k < NKEYS)
                ck |= 1u << k;
        }
    }
    if (fxp) {                           /* the top row: the seven slots */
        dk &= ~top;
        mk &= ~top;
        for (i = 0; i < AG_FX_SLOTS; i++) {
            uint32_t bit = 1u << (GW_FX_K0 + i);
            if (ag_st.fx_lvl[i] > 0.05f || (gw_ui.fx_lat >> i & 1u))
                keys |= bit;
            else if (ag_st.fx_tail[i] > 0.02f)
                mk |= bit;
            else
                dk |= bit;
        }
    }
    keys |= fxp ? ck & ~top : ck;
    gw_ui.leds = b;
    plat_lights(b, keys, dim, dk, 2);
    plat_lights_mid(0, mk & ~keys);
}

/* The keys are read in the 1 kHz tick, not in the main loop: on the FM-1 a frame of the screen takes up to ~77 ms and
 * the main loop stalls 26 ms a second without USB, so a note read there would come late by that much, each time by
 * another amount */
/* (0.4) REC and PLAY are read here too, with FX as their modifier: a REC that starts a loop comes when it was
 * pressed, not a frame of the screen later. The tick keeps its own word of FX going with them, so FX's let-go (the main
 * loop's) does not open the FX page after FX + REC or FX + PLAY */
#define GW_TICK_BTNS (1u << B_REC | 1u << B_PLAY | 1u << B_FX)
static uint32_t gw_tbtn;                 /* REC, PLAY and FX held at the last tick */
static volatile uint8_t gw_tfx_used;     /* FX went with REC or PLAY since it last went down */

void app_tick(void)
{
    uint32_t keys, k, fxp, btn;
    if (!gw_tick_on)
        return;
    btn = plat_buttons() & GW_TICK_BTNS;
    if (btn != gw_tbtn) {
        uint32_t ch = btn ^ gw_tbtn, fx = btn >> B_FX & 1u;
        if ((ch >> B_FX & 1u) && fx)
            gw_tfx_used = 0;
        if (ch >> B_REC & 1u) {
            agp_post(PE_BTN_REC, (int)(btn >> B_REC & 1u), (int)fx);
            if (fx && (btn >> B_REC & 1u))
                gw_tfx_used = 1;
        }
        if (ch >> B_PLAY & 1u) {
            agp_post(PE_BTN_PLAY, (int)(btn >> B_PLAY & 1u), (int)fx);
            if (fx && (btn >> B_PLAY & 1u))
                gw_tfx_used = 1;
        }
        gw_tbtn = btn;
    }
    touch_poll();                        /* the sensed keys' presses, velocities and pressure */
    keys = touch_keys();
    fxp = gw_set.kpage == GW_KP_FX && gw_ui.page == GW_PG_MAIN;   /* the FX page: the top row is its slots */
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        if ((keys & bit) && !(gw_ui.keys & bit)) {
            uint32_t v = touch_vel(k);
            if (fxp && k >= (uint32_t)GW_FX_K0) {    /* a slot: its effect on while the key is held */
                gw_fxk |= bit;
                agp_post(PE_FX, (int)k - GW_FX_K0, 1);
                gw_fx_tl = (uint8_t)(k - (uint32_t)GW_FX_K0);
                gw_fx_tn = gw_fx_tn + 1u;
                continue;
            }
            gw_ui.prs[k] = 0;
            agp_post(PE_KEY, (int)k, (int)(v < 1u ? 1u : v > 127u ? 127u : v));
        } else if (!(keys & bit) && (gw_ui.keys & bit)) {
            if (gw_fxk & bit) {                      /* (it went down as a slot: it lets go as one) */
                gw_fxk &= ~bit;
                agp_post(PE_FX, (int)k - GW_FX_K0, 0);
                continue;
            }
            agp_post(PE_KEY, (int)k, 0);
        } else if ((keys & bit) && gw_set.key_press && !(gw_fxk & bit)) {
            uint32_t p = touch_pressure(k), was = gw_ui.prs[k];
            if (p != was && (p == 0u || p >= 127u || p > was + 1u || p + 1u < was)) {   /* (a step of one: the sensor's own) */
                gw_ui.prs[k] = (uint8_t)p;
                agp_post(PE_KPRESS, (int)k, (int)p);
            }
        }
    }
    gw_ui.keys = keys;
}

static void gw_input(uint32_t now)
{
    static const uint8_t TB[AG_TRACKS] = {B_SEL, B_ENV, B_LFO, B_EDIT};
    uint32_t keys = gw_ui.keys, btn = plat_buttons(), k, i;  /* (the keys as the tick last read them) */
    int32_t e;
    for (k = 0; k < NB; k++) {
        uint32_t bit = 1u << k;
        int down = (btn & bit) != 0u;
        if (down == ((gw_ui.btn & bit) != 0u))
            continue;
        if (k == B_ARP || k == B_SEQ) {              /* tapped: the track's arp (ARP) or chords (SEQ) on or off. Held:
                                                       * their page (or back from it) */
            uint32_t *t0 = k == B_ARP ? &gw_ui.arp_t : &gw_ui.seq_t;
            uint8_t *lng = k == B_ARP ? &gw_ui.arp_long : &gw_ui.seq_long;
            if (down)
                *t0 = now | 1u;
            else if (*t0 && !*lng)
                gw_mod_toggle(k == B_ARP);
            if (!down)
                *t0 = *lng = 0;
        } else if (k == B_HOME) {                    /* tapped: the knobs' next page, or back. Held: PAD CHECK */
            if (down) {
                gw_ui.home_t = now | 1u;
            } else if (!gw_ui.home_long && gw_ui.home_t) {
                if (gw_ui.page != GW_PG_MAIN)
                    gw_page(gw_ui.page == GW_PG_STICK ? GW_PG_SETUP : GW_PG_MAIN);
                else
                    gw_kpage(1);
            }
            if (!down)
                gw_ui.home_t = gw_ui.home_long = 0;
        } else if (k == B_FX) {                      /* tapped: the FX page, or back. A modifier: FX + a track = mute,
                                                       * FX + OCT = the key */
            if (down)
                gw_ui.fx_used = 0;
            else if (!gw_ui.fx_used && !gw_tfx_used)
                gw_fx_page();
        } else if (k == B_SAVE && gw_ui.page == GW_PG_STICK) {   /* (0.10) the stick's page: the bank of its sounds */
            if (!down)
                gw_stick_save(now);
        } else if (k == B_SAVE && (!down || gw_ui.page != GW_PG_LINK)) {   /* (0.9) tapped: the settings, when it
                                                       * comes up; held: the loops too (below) */
            if (down) {
                gw_ui.save_t = now | 1u;
                gw_ui.save_long = 0;
            } else {
                if (gw_ui.save_t && !gw_ui.save_long) {
                    if (gw_store() == 0)
                        app_say("SAVED", "");
                    else
                        app_say("SAVE", "FAILED");
                }
                gw_ui.save_t = 0;
                gw_ui.save_long = 0;
            }
        } else if (!down || k == B_REC || k == B_PLAY) {   /* (REC and PLAY: the tick's) */
            continue;
        } else if (k == B_SEL || k == B_ENV || k == B_LFO || k == B_EDIT) {
            int tr = 0;
            for (i = 0; i < AG_TRACKS; i++)
                if (TB[i] == k)
                    tr = (int)i;
            if (btn >> B_FX & 1u)
                gw_mute(tr);
            else {
                gw_post(PE_SELECT, tr, 0);
                gw_say_track(tr);
            }
        } else if (k == B_SAVE) {                    /* on the link page: link the pad picked */
            gw_link_save();
        } else if (k == B_GLO) {
            gw_page((gw_ui.page + 1) % GW_PG_N);
        } else if (k == B_OCTDN) {
            gw_octave(-1, btn);
        } else if (k == B_OCTUP) {
            gw_octave(1, btn);
        }
    }
    if (gw_ui.arp_t && !gw_ui.arp_long && (int32_t)(now - gw_ui.arp_t) >= (int32_t)GW_HOLD_MS) {   /* ARP held: the ARP page */
        gw_ui.arp_long = 1;
        gw_mod_page(GW_KP_ARP);
    }
    if (gw_ui.seq_t && !gw_ui.seq_long && (int32_t)(now - gw_ui.seq_t) >= (int32_t)GW_HOLD_MS) {   /* SEQ held: the CHORDS page */
        gw_ui.seq_long = 1;
        gw_mod_page(GW_KP_CHORDS);
    }
    if (agp_st.ch_n != gw_ui.ch_n) {                 /* a chord was played: the CHORDS page flashes its name */
        gw_ui.ch_n = agp_st.ch_n;
        gw_ui.ch_t = now | 1u;
    }
    if (gw_ui.save_t && !gw_ui.save_long && (int32_t)(now - gw_ui.save_t) >= (int32_t)GW_KP_HOLD) {   /* (0.9) SAVE held:
                                                       * the loops kept too */
        gw_ui.save_long = 1;
        gw_keep_ask(now, 0);
    }
    if (gw_ui.home_t && !gw_ui.home_long && (int32_t)(now - gw_ui.home_t) >= 600) {   /* HOME held: what the pad sends, as it sends it */
        gw_ui.home_long = 1;
        gw_page(GW_PG_CHECK);
    }
    if (gw_fx_tn != gw_ui.fx_n) {                    /* a slot touched (the tick): the FX page's knobs edit it now */
        gw_ui.fx_n = gw_fx_tn;
        gw_ui.fx_cur = (uint8_t)(gw_fx_tl % AG_FX_SLOTS);
        gw_say_fx(gw_ui.fx_cur);
    }
    for (k = 0; k < NE; k++)
        if ((e = plat_enc((int)k)) != 0)
            gw_turn((int)k, e, now);
    gw_ui.btn = btn;
    gw_leds(btn, keys, now);
}

void app_input_only(void) { gw_input(plat_ms()); }

/* ------------------------------------------------------------------- draw --- */
/* The screen, in strips no bigger than the canvas (app.h APP_CANVAS_PX): the header (28 rows), the pad's picture
 * (120 x 120, in two halves) with the four tracks beside it, the four knobs, two status lines. A strip is drawn again
 * only when what it shows has changed. */
#define GW_PX 4                          /* the pad's picture: its left, its top, its side */
#define GW_PY 32
#define GW_PAD 120
#define GW_PG 24                         /* the glow left behind: spots a side, 5 pixels each */
static uint8_t gw_pi[GW_PG * GW_PG], gw_pp[GW_PG * GW_PG];   /* how bright each spot still is, and whose glow it is */

static uint16_t gw_rgb(uint32_t c, uint32_t lvl)     /* 0xRRGGBB at a brightness of 0..16 */
{
    uint32_t r = ((c >> 16) & 255u) * lvl >> 4, g = ((c >> 8) & 255u) * lvl >> 4, b = (c & 255u) * lvl >> 4;
    return RGB(r, g, b);
}
static uint32_t gw_tcol(int tr) { return ag_sound_col(gw_set.tr[tr & 3].sound, 0); }   /* a track's own colour */

static void gw_disc(int32_t cx, int32_t cy, int32_t rad, uint16_t c)
{
    int32_t dy, w = rad;
    for (dy = 0; dy <= rad; dy++) {      /* a row and its mirror; the half width shrinks as the rows go out */
        while (w > 0 && w * w + dy * dy > rad * rad + rad)
            w--;
        cv_rect(cx - w, cy - dy, 2 * w + 1, 1, c);
        if (dy)
            cv_rect(cx - w, cy + dy, 2 * w + 1, 1, c);
    }
}

/* the glow fades, and every sounding note leaves some where it is (as the pad's own trails); -> something still moves */
static int gw_glow_step(void)
{
    int alive = 0, i, g = agp_grid_n();
    for (i = 0; i < GW_PG * GW_PG; i++) {
        uint32_t v = gw_pi[i];
        if (v) {
            gw_pi[i] = (uint8_t)(v - 1u - (v >> 3));
            alive = 1;
        }
    }
    for (i = 0; i < AG_VOICES; i++) {
        int tr = ag_st.v_track[i];
        float u, w, pr = ag_st.v_press[i];
        int32_t x, y, lvl;
        if (tr < 0 || tr >= AG_TRACKS || ag_st.v_amp[i] < 0.004f)
            continue;
        alive = 1;
        agp_note_pos(tr, ag_st.v_note[i], ag_st.v_pitch[i], &u, &w);
        x = (int32_t)(u * (float)GW_PG / (float)g);
        y = (int32_t)(w * (float)GW_PG / (float)g);
        if (x < 0 || x >= GW_PG || y < 0 || y >= GW_PG)
            continue;
        lvl = 24 + (int32_t)((pr < 0.0f ? 0.0f : pr > 1.0f ? 1.0f : pr) * 39.0f);
        if ((uint32_t)lvl >= gw_pi[y * GW_PG + x]) {
            gw_pi[y * GW_PG + x] = (uint8_t)lvl;
            gw_pp[y * GW_PG + x] = (uint8_t)tr;
        }
    }
    if (agp_st.fingers)
        alive = 1;
    return alive;
}

/* ------------------------------------------------------- the pad's screens --- */
/* (0.5, AFTERGLOW GRID version 2) The side button held half a second lights five screen pads along the pad's top row:
 * PLAY, CHORDS, ARP, FX and TRACKS (the one that is up pulses; one not made yet is dim). Letting go of one opens it;
 * letting go of the side button with a finger on one opens that one; with none, the screen stays. Tapped, the side
 * button is still the next track. PLAY is the grid that plays. TRACKS: a column a track (1 to 4 from the left) and the
 * loops' own column on the right. A track's column: at the top its loop, in its colour, dimmer each quarter as it goes
 * round (an outline: none yet; red blinking: the count-in; red pulsing: its first take is laid; orange pulsing: a new
 * layer): a touch is REC on that track (held a second: its last layer off); under it its LEVEL, a bar of three pads
 * that a finger moves (the bottom: silent); at the bottom its mute (its colour, soft: it plays; dark red: muted). The right
 * column: PLAY / STOP at the top (green while the loops or the phrase play, a green outline while there are loops to
 * play), the beat in the middle (white on the one), CLEAR ALL at the bottom (a tap, then another within 2.5 s). The
 * FM-1's picture of the pad shows the screen as the pad has it.
 * (0.6, AFTERGLOW GRID version 3) CHORDS: seven columns, one a degree of the key in a colour of its own (I red, ii
 * orange, iii yellow, IV green, V blue, vi purple, vii pink), each three zones: a finger on the bottom one plays the
 * degree's triad, the middle its seventh, the top its ninth (the key's own chords as SEQ makes them, whether SEQ is on or
 * not: its TYPE, STRUM, ADD BASS and AUTO INVERT, its arp when ARP is on); pressing harder swells it, moving up or down
 * turns it (slide). Under them a strip of strings: the tones of the last chord heard (any track; none yet: the key's
 * first) over two octaves from an octave above the chords' C, low on the left; a finger plucks the string it lands on
 * and every string it crosses, each ringing until the finger lets go (six at most: then its oldest lets go). The FM-1
 * says each chord's numeral and name. On a kit the columns are grey and play nothing.
 * (0.7, AFTERGLOW GRID version 4) ARP: the track's three arp layers as three lanes, top to bottom (the second an octave
 * down, the third an octave up), each its steps as dots, eight a row (16 steps: two rows, 24: three), its hits in the
 * sound's colours (the first lane its first colour, the second its second, the third the first, lighter), the rest dim,
 * the step playing white (the pad runs the playhead from the last words sent: they are sent again every few seconds
 * while the arp plays). A finger on a lane holds it (whiter): moved sideways it turns the hits a step for every two LEDs
 * (the dots follow the finger); up or down, a hit more or fewer for every LED (on top of DENSITY); a tap mutes the layer
 * or brings it back (grey: muted); held still a second, the layer is as its preset has it again. The FM-1 says the
 * layer's hits, its turn and whether it is muted; SAVE keeps them; another PRESET starts its layers afresh.
 * (0.8, any AFTERGLOW GRID with screens: drawn as a 5 x 5 of ours) FX: four XY zones, a quarter of the pad each (two by
 * two pads; the middle row and column dark, a touch there the nearest zone's edge), the FX page's slots 1, 3, 5 and 7:
 * LOW & HIGH, CRUSH LOW, DUB DELAY and VARIVERB as they come (four processors: all four can be on at once; SELECT on the
 * FX page gives a slot another effect). A zone is its effect's colour: dim at rest, bright while open, fading with its
 * tail; the pad where its X and Y are lit whiter. A finger in a zone opens its effect where it is: X left to right, Y
 * bottom to top (the slot's first two knobs: they show where the finger left them), pressing harder its depth on top of
 * Z; let go, its own tail rings. Two taps latch it where the finger leaves it (pulsing), two more let it go. */
enum { GW_SCR_PLAY, GW_SCR_CHORDS, GW_SCR_ARP, GW_SCR_FX, GW_SCR_TRACKS, GW_SCRS };
static const char *const GW_SCR_NAME[GW_SCRS] = {"PLAY", "CHORDS", "ARP", "FX", "TRACKS"};
static const uint32_t GW_SCR_COL[GW_SCRS] = {0u, 0xFFB000u, 0x00C8FFu, 0xFF3CC8u, 0xFFFFFFu};   /* (PLAY: the track's) */
#define GW_SCR_MADE ((1u << GW_SCRS) - 1u)   /* made so far: all five (0.8) */
#define GW_PS_REC 1                      /* what a finger holds on TRACKS: a track's loop (its REC down), + the track */
#define GW_PS_LEVEL 5                    /* a track's LEVEL, + the track */
#define GW_PS_LANE 9                     /* (ARP) a lane, + the layer */
#define GW_PS_LANE_TURN 267              /* a step turned for every two LEDs moved sideways (of 2000 across) */
#define GW_PS_LANE_HIT 133               /* a hit more or fewer for every LED moved up or down */
#define GW_PS_LANE_LOCK 100              /* how far a finger moves before its way (sideways, up or down) is fixed */
#define GW_PS_LANE_LEAD 320              /* the words' time on the way to the pad, in 1/16 ms (20 ms) */
#define GW_PS_FX 12                      /* (FX) a zone: + the zone, 0..3 (top left, top right, bottom left, bottom right) */
#define GW_PS_FX_SLOT(q) ((q) * 2)       /* its slot: the FX page's 1, 3, 5 and 7 (a filter, a crusher, a delay, the room) */
#define GW_PS_FX_TAP 250u                /* a tap: down and up within (ms) */
#define GW_PS_FX_TWO 350u                /* two taps: the second down within this of the first one's let-go (ms) */
#define GW_PS_COL 16                     /* (CHORDS) a column's zone: + degree * 3 + zone (0 triad, 1 seventh, 2 ninth) */
#define GW_PS_STRUM 40                   /* the strip */
#define GW_PS_STR_MAX 16                 /* strings at most */
static const uint32_t GW_DEG_COL[7] = {0xFF3030u, 0xFF8C00u, 0xFFD800u, 0x30E040u, 0x00B0FFu, 0x8040FFu, 0xFF40C0u};
#define GW_PS_RED 0xFF2030u
#define GW_PS_GREEN 0x20FF40u
static struct {
    int8_t scr, menu, pick, mode;        /* the screen up (GW_SCR_*); the five screen pads are up; the one a finger is on
                                            (-1: none); what the pad was last told: 1 a screen of ours, 2 the chord
                                            columns, 0 play, -1 not known */
    uint8_t pick_id, held[16];           /* the finger on a screen pad (+1; 0: none); what each finger holds (GW_PS_*) */
    uint8_t lay;                         /* the words painted are: 1 a 5 x 5, 2 chord columns (MODE 2), 3 arp lanes (MODE 3) */
    int16_t fx[16], fy[16];              /* (CHORDS) a finger's last x (the strip) and where it landed (a column); (ARP)
                                            where its lane moved last */
    uint8_t ax[16];                      /* (ARP) a finger's way: 0 not yet, 1 sideways (turn), 2 up or down (hits), 3 done
                                            (the layer set back) */
    uint32_t menu_n, key, mode_t, clear_t;   /* the side button's press that opened the five; the screen as painted (a
                                                hash); when MODE went; CLEAR ALL asked at (0: not) */
    uint32_t w[25];                      /* the words painted, pad 0 top left (the FM-1's picture draws them) */
} gw_ps = {GW_SCR_PLAY, 0, -1, -1};

static struct {                         /* (FX) the zones' fingers and taps */
    uint8_t n[4];                        /* fingers on each zone */
    uint8_t two[16];                     /* a finger's landing was the second of two taps (it latched or let go) */
    uint32_t tap[4];                     /* when a zone's last tap let go (0: none, or it was the second of two) */
    uint32_t down[16];                   /* when each finger landed */
} gw_fxz;
static void gw_ps_fx_up(int id, int q, uint32_t now);
static int gw_ps_up(void) { return agrid.state == AGRID_ON && (gw_ps.menu || gw_ps.scr != GW_SCR_PLAY); }
static uint32_t gw_ps_word(int look, uint32_t c) { return AGRID_OWN | AGRID_LOOK(look) | (c & 0xFFFFFFu); }
static void gw_ps_mode(int m, uint32_t now)  /* the pad told what it is: again every 2 s while a screen is up */
{
    if (gw_ps.mode != m || (m && now - gw_ps.mode_t >= 2000u)) {
        agrid_mode(m);
        gw_ps.mode = (int8_t)m;
        gw_ps.mode_t = now;
    }
}
static void gw_ps_release(void)          /* what the fingers hold, let go (a loop's REC up, a chord or strings) */
{
    int i;
    for (i = 0; i < 16; i++) {
        if (gw_ps.held[i] >= GW_PS_REC && gw_ps.held[i] < GW_PS_REC + AG_TRACKS)
            gw_post(PE_BTN_REC, 0, 0);
        else if (gw_ps.held[i] >= GW_PS_FX && gw_ps.held[i] < GW_PS_FX + 4)
            gw_ps_fx_up(i, gw_ps.held[i] - GW_PS_FX, 0u);
        else if (gw_ps.held[i] >= GW_PS_COL)
            gw_post(PE_SCR_OFF, i, 128);
        gw_ps.held[i] = 0;
    }
}
static void gw_screens_off(void)
{
    gw_ps_release();
    gw_ps.scr = GW_SCR_PLAY;
    gw_ps.menu = 0;
    gw_ps.pick = -1;
    gw_ps.pick_id = 0;
    gw_ps.mode = -1;
    gw_ps.clear_t = 0;
}
static void gw_ps_open(int s)            /* a screen pad let go of */
{
    gw_ps.menu = 0;
    gw_ps.pick = -1;
    gw_ps.pick_id = 0;
    if (!(GW_SCR_MADE >> s & 1u)) {
        app_say(GW_SCR_NAME[s], "COMES NEXT");
        return;
    }
    if ((s == GW_SCR_CHORDS && agrid.version < AGRID_COLUMNS) || (s == GW_SCR_ARP && agrid.version < AGRID_LANES)) {
        app_say(GW_SCR_NAME[s], "RELINK THE PAD");   /* (an older program on the pad: never ours) */
        return;
    }
    if (s != gw_ps.scr)
        gw_ps_release();
    gw_ps.scr = (int8_t)s;
    gw_ps.key = 0xFFFFFFFFu;
    gw_grid_key = 0xFFFFFFFFu;           /* (PLAY: painted again, with its sweep) */
    gw_grid_sel = -1;
    app_say("PAD SCREEN", GW_SCR_NAME[s]);
}
static void gw_ps_level(int t, int y)    /* a finger on a track's LEVEL bar: y 500 (and above) full, 1500 (and below) silent */
{
    const char *name;
    gw_txt o;
    int32_t v = clamp((1500 - y) / 10, 0, 100);
    gw_knob(GW_KP_MIX, 0, t, v - (int32_t)gw_set.tr[t & 3].level, &name, &o);
}
/* CHORDS: what a finger plays. The strip's string under x, of n (the pad draws them evenly) */
static int gw_ps_string(int x, int n) { return clamp(x * n / 2001, 0, n - 1); }
static uint32_t gw_ps_tl[16];            /* each finger's last report (ms): the strip's plucks are spread over the time between */
static int gw_ps_strike(int z) { return clamp(z * 255 / 1000, 1, 255); }
static void gw_ps_chords_down(const agrid_tch *t, uint32_t now)
{
    int id = t->id & 15, sel = agp_st.sel & 3, lx = clamp(t->x * 15 / 2000, 0, 14), n;
    int d = lx < 6 ? lx / 2 : lx < 9 ? 3 : (lx - 1) / 2, z = t->y < 533 ? 2 : t->y < 1067 ? 1 : 0;
    int32_t note, st[GW_PS_STR_MAX];
    uint32_t ivs;
    char nm[16], nu[8];
    if (ag_sound_is_kit(gw_set.tr[sel].sound)) {
        app_say("CHORDS", "NOT ON A KIT");
        return;
    }
    gw_ps.fx[id] = (int16_t)t->x;
    gw_ps.fy[id] = (int16_t)t->y;
    gw_ps_tl[id] = now;
    if (t->y >= 1600) {                  /* the strip: the string it lands on */
        n = agp_strings(sel, st, GW_PS_STR_MAX);
        if (n > 0) {
            gw_ps.held[id] = GW_PS_STRUM;
            gw_post(PE_SCR_ON, id | 1 << 4, (int)st[gw_ps_string(t->x, n)] | gw_ps_strike(t->z) << 7);
        }
        return;
    }
    n = agp_scr_chord(sel, d, z + 2, &note, &ivs);
    if (n <= 0)
        return;
    gw_ps.held[id] = (uint8_t)(GW_PS_COL + d * 3 + z);
    gw_post(PE_SCR_ON, id | (z + 2) << 4, (int)note | gw_ps_strike(t->z) << 7);
    agp_numeral(d, ivs, n, nu);
    agp_chord_name((int)note, ivs, n, nm);
    app_say(nu, nm);
}
static void gw_ps_chords_move(const agrid_tch *t, int h, uint32_t now)
{
    int id = t->id & 15, press = clamp(t->z * 255 / 1000, 0, 255);
    if (h == GW_PS_STRUM) {              /* the strip: every string it crossed, in turn */
        int32_t st[GW_PS_STR_MAX];
        int n = agp_strings(agp_st.sel & 3, st, GW_PS_STR_MAX), a, b, k, vel = 77 + press * 178 / 255;
        if (n > 0) {
            a = gw_ps_string(gw_ps.fx[id], n);
            b = gw_ps_string(t->x, n);
            k = a > b ? a - b : b - a;
            if (k)                       /* (the player spreads them over the time the finger took: a strum) */
                gw_post(PE_SCR_GAP, id, clamp((int)(now - gw_ps_tl[id]) / k, 2, 15));
            while (a != b) {
                a += b > a ? 1 : -1;
                gw_post(PE_SCR_ON, id | 1 << 4, (int)st[a] | vel << 7);
            }
        }
        gw_ps.fx[id] = (int16_t)t->x;
        gw_ps_tl[id] = now;
        gw_post(PE_SCR_EXPR, id, press | 128 << 8);
        return;
    }
    gw_post(PE_SCR_EXPR, id, press | clamp(128 + (gw_ps.fy[id] - t->y) * 127 / 400, 0, 255) << 8);   /* up: slide */
}
/* ARP: a lane's layer of the selected track, as it plays: its steps, hits and how many */
static int gw_ps_lane(int l, int32_t *steps, uint32_t *hits)
{
    int32_t tr, len;
    uint32_t b;
    int k = 0;
    agp_arp_layer(agp_st.sel & 3, l, steps, hits, &tr, &len);
    for (b = *hits; b; b &= b - 1u)
        k++;
    return k;
}
static void gw_ps_lane_say(int l)        /* the FM-1 says a lane's layer: "ARP LAYER 2", "5 OF 16, TURNED 3" or "MUTED" */
{
    int sel = agp_st.sel & 3;
    int32_t steps;
    uint32_t hits;
    int k = gw_ps_lane(l, &steps, &hits);
    gw_txt a, b;
    gw_t0(&a);
    gw_ts(&a, "ARP LAYER ");
    gw_ti(&a, l + 1);
    gw_t0(&b);
    if (gw_set.ln[sel].mute >> l & 1u)
        gw_ts(&b, "MUTED");
    else {
        gw_ti(&b, k);
        gw_ts(&b, " OF ");
        gw_ti(&b, steps);
        if (gw_set.ln[sel].turn[l]) {
            gw_ts(&b, ", TURNED ");
            gw_ti(&b, gw_set.ln[sel].turn[l]);
        }
    }
    app_say(a.t, b.t);
}
static void gw_ps_lanes_down(const agrid_tch *t, uint32_t now)
{
    int id = t->id & 15, l = clamp(t->y * 3 / 2000, 0, AGA_LAYERS - 1);
    gw_ps.held[id] = (uint8_t)(GW_PS_LANE + l);
    gw_ps.fx[id] = (int16_t)t->x;
    gw_ps.fy[id] = (int16_t)t->y;
    gw_ps.ax[id] = 0;
    gw_ps_tl[id] = now;
    gw_ps_lane_say(l);
}
static void gw_ps_lanes_move(const agrid_tch *t, int l)
{
    int id = t->id & 15, sel = agp_st.sel & 3, dx = t->x - gw_ps.fx[id], dy = gw_ps.fy[id] - t->y, moved = 0;
    gw_lanes_t *ln = &gw_set.ln[sel];
    int32_t steps;
    uint32_t hits;
    if (gw_ps.ax[id] == 0) {             /* its way is fixed once it has gone far enough */
        if ((dx < 0 ? -dx : dx) < GW_PS_LANE_LOCK && (dy < 0 ? -dy : dy) < GW_PS_LANE_LOCK)
            return;
        gw_ps.ax[id] = (uint8_t)((dx < 0 ? -dx : dx) >= (dy < 0 ? -dy : dy) ? 1 : 2);
    }
    if (gw_ps.ax[id] == 1) {             /* sideways: the hits turn with the finger, a step for every two LEDs */
        gw_ps_lane(l, &steps, &hits);
        while (dx >= GW_PS_LANE_TURN || dx <= -GW_PS_LANE_TURN) {
            int d = dx > 0 ? 1 : -1;
            ln->turn[l] = (uint8_t)(((int)ln->turn[l] + d + (int)steps) % (int)(steps > 0 ? steps : 1));
            gw_ps.fx[id] = (int16_t)(gw_ps.fx[id] + d * GW_PS_LANE_TURN);
            dx -= d * GW_PS_LANE_TURN;
            moved = 1;
        }
    } else if (gw_ps.ax[id] == 2) {      /* up: a hit more; down: one fewer (as far as none, or every step) */
        while (dy >= GW_PS_LANE_HIT || dy <= -GW_PS_LANE_HIT) {
            int d = dy > 0 ? 1 : -1, k0 = gw_ps_lane(l, &steps, &hits);
            ln->hits[l] = gw_lim8(ln->hits[l] + d, -32, 32);
            gw_apply();
            if (gw_ps_lane(l, &steps, &hits) == k0)   /* (at the end already: not counted on) */
                ln->hits[l] = (int8_t)(ln->hits[l] - d);
            else
                moved = 1;
            gw_ps.fy[id] = (int16_t)(gw_ps.fy[id] - d * GW_PS_LANE_HIT);
            dy -= d * GW_PS_LANE_HIT;
        }
        gw_apply();                      /* (one not counted on: the player as the settings are) */
    }
    if (moved) {
        gw_dirty = 1;
        gw_apply();
        gw_ps_lane_say(l);
    }
}
static void gw_ps_lanes_up(int id, int l)
{
    int sel = agp_st.sel & 3;
    if (gw_ps.ax[id] == 0) {             /* a tap: the layer muted, or back */
        gw_set.ln[sel].mute ^= (uint8_t)(1u << l);
        gw_dirty = 1;
        gw_apply();
        gw_ps_lane_say(l);
    }
}
static void gw_ps_lanes_hold(uint32_t now)   /* a finger held still on a lane a second: the layer as its preset has it */
{
    int id, sel = agp_st.sel & 3;
    for (id = 0; id < 16; id++) {
        int l = gw_ps.held[id] - GW_PS_LANE;
        if (l < 0 || l >= AGA_LAYERS || gw_ps.ax[id] != 0 || now - gw_ps_tl[id] < 1000u)
            continue;
        gw_ps.ax[id] = 3;
        gw_set.ln[sel].hits[l] = 0;
        gw_set.ln[sel].turn[l] = 0;
        gw_set.ln[sel].mute &= (uint8_t)~(1u << l);
        gw_dirty = 1;
        gw_apply();
        {
            gw_txt a;
            gw_t0(&a);
            gw_ts(&a, "ARP LAYER ");
            gw_ti(&a, l + 1);
            app_say(a.t, "AS THE PRESET");
        }
    }
}
/* FX: a finger's zone (the middle row and column go to the nearest), and where it is in it as the slot's X (left to
   right) and Y (bottom to top), 0..100: a zone's LEDs are x 0..800 or 1200..2000, y the same; past them, its edge */
static int gw_ps_fx_zone(int x, int y) { return (x >= 1000) + 2 * (y >= 1000); }
static void gw_ps_fx_at(int q, const agrid_tch *t)
{
    int s = GW_PS_FX_SLOT(q);
    int vx = clamp((t->x - ((q & 1) ? 1200 : 0)) / 8, 0, 100), vy = clamp(100 - (t->y - ((q & 2) ? 1200 : 0)) / 8, 0, 100);
    gw_set.fx[s][1] = (uint8_t)vx;       /* (the slot's own X and Y, as K1 and K2 turn them; SAVE keeps them) */
    gw_set.fx[s][2] = (uint8_t)vy;
    ag_prm.fx[s].x = (float)vx * 0.01f;
    ag_prm.fx[s].y = (float)vy * 0.01f;
}
static void gw_ps_fx_say(int s, const char *how)   /* "LOW & HIGH", then "CUTOFF 50 RESONANCE 30" (if it fits the
                                                     FM-1's top line; else "X 50 Y 30"), or how */
{
    gw_txt a, b;
    int k = gw_set.fx[s][0];
    gw_t0(&a);
    gw_ts(&a, ag_fx_name(k));
    gw_t0(&b);
    if (how)
        gw_ts(&b, how);
    else {
        gw_ts(&b, ag_fx_macro(k, 0));
        gw_ts(&b, " ");
        gw_ti(&b, gw_set.fx[s][1]);
        gw_ts(&b, " ");
        gw_ts(&b, ag_fx_macro(k, 1));
        gw_ts(&b, " ");
        gw_ti(&b, gw_set.fx[s][2]);
        if (b.n > 23u || 13 + text_w(&FONT_B, a.t) + text_w(&FONT_B, b.t) > 234) {   /* (too long: X and Y) */
            gw_t0(&b);
            gw_ts(&b, "X ");
            gw_ti(&b, gw_set.fx[s][1]);
            gw_ts(&b, " Y ");
            gw_ti(&b, gw_set.fx[s][2]);
        }
    }
    app_say(a.t, b.t);
}
static void gw_ps_fx_down(const agrid_tch *t, uint32_t now)
{
    int id = t->id & 15, q = gw_ps_fx_zone(t->x, t->y), s = GW_PS_FX_SLOT(q);
    gw_ps.held[id] = (uint8_t)(GW_PS_FX + q);
    gw_fxz.down[id] = now;
    gw_fxz.two[id] = 0;
    if (gw_fxz.n[q] < 16)
        gw_fxz.n[q]++;
    gw_ps_fx_at(q, t);
    ag_prm.fx[s].press = 0.0f;
    gw_ui.fx_cur = (uint8_t)s;           /* (the FX page's knobs edit it now) */
    if (gw_fxz.tap[q] && now - gw_fxz.tap[q] <= GW_PS_FX_TWO) {   /* the second of two taps: latched, or let go */
        gw_fxz.tap[q] = 0;
        gw_fxz.two[id] = 1;
        gw_ui.fx_lat ^= (uint8_t)(1u << s);
        gw_apply();
        gw_ps_fx_say(s, gw_ui.fx_lat >> s & 1u ? "LATCHED" : "LET GO");
    } else
        gw_ps_fx_say(s, 0);
    gw_post(PE_FX, s, 1);
}
static void gw_ps_fx_move(const agrid_tch *t, int q)
{
    gw_ps_fx_at(q, t);                   /* (a finger keeps its zone wherever it goes: past it, the zone's edge) */
    ag_prm.fx[GW_PS_FX_SLOT(q)].press = (float)clamp(t->z, 0, 1000) * 0.001f;
}
static void gw_ps_fx_up(int id, int q, uint32_t now)   /* (now 0: the screen went, not a let-go) */
{
    int s = GW_PS_FX_SLOT(q);
    if (gw_fxz.n[q])
        gw_fxz.n[q]--;
    if (!gw_fxz.n[q] || !now) {          /* the last finger on it: its effect lets go, its tail rings (latched: on) */
        gw_fxz.n[q] = 0;
        gw_post(PE_FX, s, 0);
        ag_prm.fx[s].press = 0.0f;
    }
    if (now) {
        gw_fxz.tap[q] = !gw_fxz.two[id] && now - gw_fxz.down[id] <= GW_PS_FX_TAP ? (now | 1u) : 0u;
        if (!gw_fxz.two[id])
            gw_ps_fx_say(s, 0);          /* (where the finger left it) */
    }
    gw_fxz.two[id] = 0;
}
static void gw_ps_touch(const agrid_tch *t, uint32_t now)
{
    int id = t->id & 15, col = clamp(t->x / 400, 0, 4), row = clamp(t->y / 400, 0, 4), h = gw_ps.held[id];
    if (h >= GW_PS_COL && t->kind == 1) {   /* (its let-go was lost: it ends here) */
        gw_post(PE_SCR_OFF, id, 128);
        gw_ps.held[id] = 0;
        h = 0;
    }
    if (h >= GW_PS_FX && h < GW_PS_FX + 4 && t->kind == 1) {
        gw_ps_fx_up(id, h - GW_PS_FX, now);
        gw_ps.held[id] = 0;
        h = 0;
    }
    if (t->kind == 3) {                  /* let go */
        gw_ps.held[id] = 0;
        if (h >= GW_PS_LANE && h < GW_PS_LANE + AGA_LAYERS)
            gw_ps_lanes_up(id, h - GW_PS_LANE);
        else if (h >= GW_PS_FX && h < GW_PS_FX + 4)
            gw_ps_fx_up(id, h - GW_PS_FX, now);
        else if (h >= GW_PS_COL)
            gw_post(PE_SCR_OFF, id, gw_ps_strike(t->z));
        else if (h >= GW_PS_REC && h < GW_PS_REC + AG_TRACKS)
            gw_post(PE_BTN_REC, 0, 0);
        else if (h >= GW_PS_LEVEL && h < GW_PS_LEVEL + AG_TRACKS) {
            gw_txt a, b;
            gw_t0(&a);
            gw_track_text(&a, h - GW_PS_LEVEL);
            gw_t0(&b);
            gw_ts(&b, "LEVEL ");
            gw_ti(&b, gw_set.tr[h - GW_PS_LEVEL].level);
            app_say(a.t, b.t);
        }
        if (gw_ps.pick_id == id + 1) {
            if (gw_ps.menu && gw_ps.pick >= 0)
                gw_ps_open(gw_ps.pick);
            gw_ps.pick = -1;
            gw_ps.pick_id = 0;
        }
        return;
    }
    if (gw_ps.menu) {                    /* the five: a finger on the top row picks one (it may slide along it) */
        if (gw_ps.pick_id == id + 1)
            gw_ps.pick = (int8_t)(row == 0 ? col : -1);
        else if (row == 0 && (!gw_ps.pick_id || gw_ps.pick < 0)) {
            gw_ps.pick_id = (uint8_t)(id + 1);
            gw_ps.pick = (int8_t)col;
        }
        return;
    }
    if (t->kind == 2) {                  /* moved: a LEVEL follows the finger, a chord swells, the strip plucks, a lane
                                            turns or gains hits */
        if (h >= GW_PS_LEVEL && h < GW_PS_LEVEL + AG_TRACKS)
            gw_ps_level(h - GW_PS_LEVEL, t->y);
        else if (h >= GW_PS_LANE && h < GW_PS_LANE + AGA_LAYERS)
            gw_ps_lanes_move(t, h - GW_PS_LANE);
        else if (h >= GW_PS_FX && h < GW_PS_FX + 4)
            gw_ps_fx_move(t, h - GW_PS_FX);
        else if (h >= GW_PS_COL)
            gw_ps_chords_move(t, h, now);
        return;
    }
    if (gw_ps.scr == GW_SCR_CHORDS) {
        gw_ps_chords_down(t, now);
        return;
    }
    if (gw_ps.scr == GW_SCR_ARP) {
        gw_ps_lanes_down(t, now);
        return;
    }
    if (gw_ps.scr == GW_SCR_FX) {
        gw_ps_fx_down(t, now);
        return;
    }
    if (gw_ps.scr != GW_SCR_TRACKS) {    /* a touch for our screen with PLAY up: the pad missed MODE 0, it is told again */
        gw_ps.mode = -1;
        return;
    }
    if (col < AG_TRACKS) {
        if (row == 0) {                  /* the track's loop: REC on it */
            gw_post(PE_SELECT, col, 0);
            gw_post(PE_BTN_REC, 1, 0);
            gw_ps.held[id] = (uint8_t)(GW_PS_REC + col);
        } else if (row < 4) {
            gw_ps.held[id] = (uint8_t)(GW_PS_LEVEL + col);
            gw_ps_level(col, t->y);
        } else
            gw_mute(col);
    } else if (row == 0) {               /* PLAY / STOP, as the PLAY button */
        gw_post(PE_BTN_PLAY, 1, 0);
        gw_post(PE_BTN_PLAY, 0, 0);
    } else if (row == 4) {               /* CLEAR ALL: tapped twice */
        if (gw_ps.clear_t && now - gw_ps.clear_t <= 2500u) {
            gw_ps.clear_t = 0;
            gw_post(PE_CLEAR_ALL, 0, 0);
        } else if (agp_st.lp_any || agp_st.lp_rec >= 0) {
            gw_ps.clear_t = now | 1u;
            app_say("CLEAR ALL?", "TAP IT AGAIN");
        } else
            app_say("NO LOOPS", "");
    }
}
static void gw_ps_menu_words(uint32_t *w)
{
    int s;
    for (s = 0; s < GW_SCRS; s++) {
        uint32_t c = s == GW_SCR_PLAY ? gw_tcol(agp_st.sel & 3) : GW_SCR_COL[s];
        int look = gw_ps.pick >= 0 ? (s == gw_ps.pick ? AGRID_SOLID : AGRID_DARK)   /* a finger on one: that one alone */
                 : s == gw_ps.scr ? AGRID_PULSE : (GW_SCR_MADE >> s & 1u) ? AGRID_SOLID : AGRID_DARK;
        w[s] = gw_ps_word(look, c);
    }
}
static void gw_ps_tracks_words(uint32_t *w, uint32_t now)
{
    int t, r, run = agp_st.tp_run != 0;
    for (t = 0; t < AG_TRACKS; t++) {
        const gw_track_t *p = &gw_set.tr[t];
        uint32_t c = gw_tcol(t);
        int st = agp_st.lp_st[t];
        if (st == AGL_ARMED)
            w[t] = gw_ps_word(AGRID_BLINK, GW_PS_RED);
        else if (st == AGL_REC)
            w[t] = gw_ps_word(AGRID_PULSE, GW_PS_RED);
        else if (st == AGL_DUB)
            w[t] = gw_ps_word(AGRID_PULSE, 0xFF8C00u);
        else if (st == AGL_PLAY)         /* going round: dimmer each quarter; stopped: dark */
            w[t] = run ? gw_ps_word(AGRID_SOLID, gw_mix(0u, c, 256 - 56 * ((agp_st.lp_pos[t] >> 6) & 3))) : gw_ps_word(AGRID_DARK, c);
        else
            w[t] = gw_ps_word(AGRID_OUTLINE, c);
        for (r = 1; r < 4; r++) {        /* LEVEL: three pads, the bottom one first */
            int f = clamp((int)p->level * 3 - (3 - r) * 100, 0, 100);
            w[r * 5 + t] = f >= 100 ? gw_ps_word(AGRID_SOLID, c) : f > 0 ? gw_ps_word(AGRID_SOLID, gw_mix(0u, c, 40 + f * 2))
                         : gw_ps_word(AGRID_DARK, c);
        }
        w[20 + t] = p->mute ? gw_ps_word(AGRID_SOLID, 0x500000u) : gw_ps_word(AGRID_GRADIENT, c);   /* (a button, not the bar) */
    }
    w[4] = run || agp_st.demo ? gw_ps_word(AGRID_SOLID, GW_PS_GREEN)
         : agp_st.lp_any ? gw_ps_word(AGRID_OUTLINE, GW_PS_GREEN) : gw_ps_word(AGRID_DARK, GW_PS_GREEN);
    w[9] = 0;
    w[14] = run || agp_st.tp_count > 0 ? gw_ps_word(AGRID_SOLID, agp_st.tp_beat == 1 ? 0xFFFFFFu : 0x505050u) : 0u;
    w[19] = 0;
    if (gw_ps.clear_t && now - gw_ps.clear_t > 2500u)
        gw_ps.clear_t = 0;
    w[24] = gw_ps.clear_t ? gw_ps_word(AGRID_BLINK, GW_PS_RED)
          : agp_st.lp_any ? gw_ps_word(AGRID_DARK, GW_PS_RED) : 0u;
}
static void gw_ps_fx_words(uint32_t *w)  /* FX: four zones of two by two pads, the middle row and column dark */
{
    int q, i, j;
    for (q = 0; q < 4; q++) {
        int s = GW_PS_FX_SLOT(q), lat = (int)(gw_ui.fx_lat >> s & 1u);
        int px = gw_set.fx[s][1] >= 50, py = gw_set.fx[s][2] < 50;   /* the pad where X and Y are: right; lower */
        int b = ag_st.fx_lvl[s] > 0.05f ? 256 : 64 + 32 * (int)(ag_st.fx_tail[s] * 6.0f + 0.5f);   /* (a tail: 6 steps) */
        uint32_t c = gw_mix(0u, ag_fx_col(gw_set.fx[s][0], 0), clamp(b, 0, 256));
        for (j = 0; j < 2; j++)
            for (i = 0; i < 2; i++)
                w[((q >> 1) * 3 + j) * 5 + (q & 1) * 3 + i] =
                    gw_ps_word(lat ? AGRID_PULSE : AGRID_SOLID, i == px && j == py ? gw_mix(c, 0xFFFFFFu, 112) : c);
    }
}
static void gw_ps_chords_words(uint32_t *w)  /* MODE 2: seven columns (+ zones held), the strip's colour and strings */
{
    int sel = agp_st.sel & 3, i;
    uint32_t held[7] = {0, 0, 0, 0, 0, 0, 0};
    int32_t st[GW_PS_STR_MAX];
    if (ag_sound_is_kit(gw_set.tr[sel].sound)) {   /* (a kit: grey, nothing to play) */
        for (i = 0; i < 8; i++)
            w[i] = AGRID_OWN | 0x282828u;
        return;
    }
    for (i = 0; i < 16; i++) {
        int h = gw_ps.held[i] - GW_PS_COL;
        if (h >= 0 && h < 21)
            held[h / 3] |= 1u << (h % 3);
    }
    for (i = 0; i < 7; i++)
        w[i] = AGRID_OWN | AGRID_LOOK(held[i]) | GW_DEG_COL[i];
    w[7] = AGRID_OWN | gw_tcol(sel);
    w[8] = (uint32_t)agp_strings(sel, st, GW_PS_STR_MAX);
}
/* MODE 3: the three lanes (steps, colour, hits), and while the arp plays a step's length and where it is, in 1/16 ms */
static uint32_t gw_ps_lane_col(int l)
{
    int sel = agp_st.sel & 3, snd = gw_set.tr[sel].sound;
    uint32_t c = l == 1 ? ag_sound_col(snd, 1) : l == 2 ? gw_mix(ag_sound_col(snd, 0), 0xFFFFFFu, 112) : ag_sound_col(snd, 0);
    int i;
    if (gw_set.ln[sel].mute >> l & 1u)
        return 0x404040u;
    for (i = 0; i < 16; i++)             /* a finger on it: whiter */
        if (gw_ps.held[i] == GW_PS_LANE + l)
            return gw_mix(c, 0xFFFFFFu, 96);
    return c;
}
static int gw_ps_lanes_words(uint32_t *w)    /* -> 1 while the arp plays (the words go again every few seconds) */
{
    int sel = agp_st.sel & 3, l, run = 0;
    float tick = 10000.0f / (ag_prm.tempo < 40.0f ? 40.0f : ag_prm.tempo);   /* a tick (96 a beat) in 1/16 ms */
    for (l = 0; l < AGA_LAYERS; l++) {
        int32_t steps, tr, len, into, step;
        uint32_t hits;
        agp_arp_layer(sel, l, &steps, &hits, &tr, &len);
        steps = clamp(steps, 1, 24);
        w[l * 4] = 0x80000000u | (uint32_t)steps << 24 | gw_ps_lane_col(l);
        w[l * 4 + 1] = hits;
        step = agp_arp_now(sel, l, &into);
        if (step >= 0) {
            int32_t period = (int32_t)((float)len * tick + 0.5f), pos;
            if (period < 1)
                period = 1;
            pos = (int32_t)((float)(step * len + into) * tick + 0.5f) + GW_PS_LANE_LEAD;
            w[l * 4 + 2] = (uint32_t)period;
            w[l * 4 + 3] = (uint32_t)(pos % (period * steps));
            run = 1;
        }
    }
    return run;
}
static int gw_screens(uint32_t now)
{
    agrid_tch t;
    uint32_t w[25], key = 2166136261u;
    int i, lay, screens = agrid.version >= AGRID_SCREENS;
    if (agrid.held && screens && gw_ps.menu_n != agrid.down_n && now - agrid.t_down >= GW_SIDE_TAP) {
        gw_ps.menu_n = agrid.down_n;     /* held: the five screen pads */
        gw_ps.menu = 1;
        gw_ps.pick = -1;
        gw_ps.pick_id = 0;
        app_say("PAD SCREENS", "LET GO ON ONE");
    }
    if (agrid.up_n != gw_grid_up) {      /* the side button let go */
        gw_grid_up = agrid.up_n;
        if (gw_ps.menu_n == agrid.down_n && gw_ps.menu_n) {
            if (gw_ps.menu) {            /* (still up: a finger on one opens it, else the screen stays) */
                if (gw_ps.pick >= 0)
                    gw_ps_open(gw_ps.pick);
                gw_ps.menu = 0;
                gw_ps.pick = -1;
            }
        } else if (now - agrid.t_down < GW_SIDE_TAP)
            gw_post(PE_SIDE, 0, 0);      /* tapped: the next track (the player says which) */
        else if (!screens)
            app_say("SIDE HELD", "PAD SCREENS: RELINK");
    }
    gw_grid_down = agrid.down_n;
    while (agrid_touch_get(&t))
        gw_ps_touch(&t, now);
    if (!gw_ps.menu && gw_ps.scr == GW_SCR_PLAY) {
        if (gw_ps.mode != 0)             /* (back from a screen of ours: PLAY painted again, its looks too) */
            gw_grid_key = 0xFFFFFFFFu;
        gw_ps_mode(0, now);
        return 0;
    }
    for (i = 0; i < 25; i++)
        w[i] = 0;
    lay = gw_ps.menu ? 1 : gw_ps.scr == GW_SCR_CHORDS ? 2 : gw_ps.scr == GW_SCR_ARP ? 3 : 1;
    if (gw_ps.menu)
        gw_ps_menu_words(w);
    else if (lay == 2)
        gw_ps_chords_words(w);
    else if (lay == 3) {
        gw_ps_lanes_hold(now);
        if (gw_ps_lanes_words(w))        /* (the pad's playheads set right again every 4 s) */
            key = gw_h(key, now >> 12);
    } else if (gw_ps.scr == GW_SCR_FX)
        gw_ps_fx_words(w);
    else
        gw_ps_tracks_words(w, now);
    key = gw_h(key, (uint32_t)lay);
    for (i = 0; i < 25; i++)
        if (lay != 3 || i >= 12 || (i & 3) != 3)  /* (a lane's place in its round changes all the time: not by itself) */
            key = gw_h(key, w[i]);
    if (key != gw_ps.key) {
        gw_ps.key = key;
        gw_ps.lay = (uint8_t)lay;
        for (i = 0; i < 25; i++)
            gw_ps.w[i] = w[i];
        agrid_screen(w, 25, AGRID_NONE);
    }
    gw_ps_mode(lay, now);
    return 1;
}

static void gw_ps_cols_scene(void)       /* (CHORDS) the columns and the strip, 8 pixels an LED of the pad's 15 */
{
    static const uint8_t X0[8] = {0, 2, 4, 6, 9, 11, 13, 15};
    int c, z, i, n = (int)gw_ps.w[8];
    for (c = 0; c < 7; c++) {
        uint32_t wd = gw_ps.w[c], col = wd & 0xFFFFFFu;
        int32_t x = X0[c] * 8, w = (X0[c + 1] - X0[c]) * 8;
        if (!(wd & AGRID_OWN))
            continue;
        for (z = 0; z < 3; z++) {
            uint32_t cz = gw_mix(col, 0xFFFFFFu, z * 48);
            if (wd >> (24 + z) & 1u)
                cz = gw_mix(cz, 0xFFFFFFu, 192);
            cv_rect(x + 1, (8 - z * 4) * 8 + 1, w - 2, 22, gw_rgb(cz, 16u));
        }
    }
    if (gw_ps.w[7] & AGRID_OWN) {
        uint32_t sc = gw_ps.w[7] & 0xFFFFFFu;
        cv_rect(0, 97, GW_PAD, 22, gw_rgb(sc, 3u));
        for (i = 0; i < n && i < GW_PS_STR_MAX; i++)
            cv_rect(((2 * i + 1) * 15 / (2 * n)) * 8 + 2, 97, 4, 22, gw_rgb(sc, 16u));
    }
}
static void gw_ps_lanes_scene(void)      /* (ARP) the lanes as the pad has them, the playheads where the arp is */
{
    int l, i;
    for (l = 0; l < AGA_LAYERS; l++) {
        uint32_t wd = gw_ps.w[l * 4], hits = gw_ps.w[l * 4 + 1], c = wd & 0xFFFFFFu;
        int n = (int)(wd >> 24 & 31u), y0, cur;
        int32_t into;
        if (!(wd & 0x80000000u) || !n)
            continue;
        cur = agp_arp_now(agp_st.sel & 3, l, &into);
        y0 = l * 5 + 2 - (n - 1) / 8;
        for (i = 0; i < n; i++) {
            int hit = (int)(hits >> i & 1u);
            uint32_t col = i == cur ? (hit ? 0xFFFFFFu : 0x505050u) : hit ? c : gw_mix(c, 0u, 208);
            cv_rect((i & 7) * 16 + 1, (y0 + (i >> 3) * 2) * 8 + 1, 6, 6, gw_rgb(col, 16u));
        }
    }
}
/* the FM-1's picture of a screen of ours: the 25 pads as the pad has them (an outline as one; a dark one dim; the soft
 * gradient with a darker middle; one that pulses or blinks with a white corner); CHORDS' columns and strip; ARP's lanes */
static void gw_ps_scene(void)
{
    int i;
    if (gw_ps.lay == 2) {
        gw_ps_cols_scene();
        return;
    }
    if (gw_ps.lay == 3) {
        gw_ps_lanes_scene();
        return;
    }
    for (i = 0; i < 25; i++) {
        uint32_t wd = gw_ps.w[i], c = wd & 0xFFFFFFu, look = wd >> 24 & 7u;
        int32_t x = (i % 5) * 24, y = (i / 5) * 24;
        if (!(wd & AGRID_OWN)) {
            cv_rect(x + 10, y + 10, 4, 4, RGB(26, 26, 32));
            continue;
        }
        if (look == AGRID_OUTLINE) {
            cv_rect(x + 1, y + 1, 22, 22, gw_rgb(c, 16u));
            cv_rect(x + 4, y + 4, 16, 16, C_BLACK);
        } else if (look == AGRID_GRADIENT) {   /* (the pad's soft gradient: a button) */
            cv_rect(x + 1, y + 1, 22, 22, gw_rgb(c, 16u));
            cv_rect(x + 7, y + 7, 10, 10, gw_rgb(c, 7u));
        } else
            cv_rect(x + 1, y + 1, 22, 22, gw_rgb(c, look == AGRID_DARK ? 3u : 16u));
        if (look == AGRID_PULSE || look == AGRID_BLINK)
            cv_rect(x + 17, y + 2, 5, 5, C_WHITE);
    }
}
static void gw_draw_ps(int all)
{
    uint32_t h = gw_h(gw_ps.key, 0xF2u), b;    /* (not the pad's picture's) */
    int l;
    int32_t into;
    if (gw_ps.lay == 3)                  /* (ARP: the playheads move) */
        for (l = 0; l < AGA_LAYERS; l++)
            h = gw_h(h, (uint32_t)(agp_arp_now(agp_st.sel & 3, l, &into) + 1));
    if (!all && h == gw_ui.h_pad)
        return;
    gw_ui.h_pad = h;
    for (b = 0; b < 2u; b++) {           /* two halves, each within the canvas */
        cv_begin(GW_PAD, GW_PAD / 2, C_BLACK);
        cv_oy = -(int32_t)(b * (GW_PAD / 2));
        gw_ps_scene();
        cv_oy = 0;
        cv_blit(GW_PX, GW_PY + b * (GW_PAD / 2));
    }
}

/* the pad as it is played: the selected track's grid in NOISE's colours (a kit: its drums), the glow, a dot for every
 * sounding note – as big as it is pressed, moved by its glide, in its track's colour, a spark for its slide */
static void gw_pad_scene(void)
{
    int g = agp_grid_n(), cs = GW_PAD / g, sel = agp_st.sel & 3, snd = gw_set.tr[sel].sound, c, r, i;
    int kit = ag_sound_is_kit(snd);
    for (r = 0; r < g; r++)
        for (c = 0; c < g; c++) {
            int idx = c + r * g, x = c * cs, y = GW_PAD - (r + 1) * cs;
            uint16_t col;
            if (kit) {
                col = gw_rgb(ag_kit_col(snd, idx), 5u);
            } else {
                int n = agp_grid_note(sel, c, r);
                col = agp_is_root(n) ? gw_rgb(0xFFFFFFu, 7u) : agp_in_scale(n) ? gw_rgb(gw_note_col(sel, n), 5u) : RGB(26, 26, 32);
            }
            cv_rect(x + 1, y + 1, cs - 2, cs - 2, col);
        }
    for (r = 0; r < GW_PG; r++)
        for (c = 0; c < GW_PG; c++) {
            uint32_t v = gw_pi[r * GW_PG + c];
            if (v)
                cv_rect(c * 5, GW_PAD - 5 - r * 5, 5, 5, gw_rgb(gw_tcol(gw_pp[r * GW_PG + c]), 2u + (v >> 3)));
        }
    for (i = 0; i < AG_VOICES; i++) {
        int tr = ag_st.v_track[i];
        float u, w, pr = ag_st.v_press[i], sl = ag_st.v_slide[i], amp = ag_st.v_amp[i];
        int32_t x, y, rad;
        if (tr < 0 || tr >= AG_TRACKS || amp < 0.004f)
            continue;
        agp_note_pos(tr, ag_st.v_note[i], ag_st.v_pitch[i], &u, &w);
        pr = pr < 0.0f ? 0.0f : pr > 1.0f ? 1.0f : pr;
        sl = sl < -1.0f ? -1.0f : sl > 1.0f ? 1.0f : sl;
        x = clamp((int32_t)(u * (float)cs), 2, GW_PAD - 3);         /* (a long glide: it stays at the picture's edge) */
        y = clamp(GW_PAD - (int32_t)(w * (float)cs), 2, GW_PAD - 3);
        rad = clamp(3 + (int32_t)(pr * (float)(cs / 2 - 4)), 3, 28);
        gw_disc(x, y, rad, gw_rgb(gw_tcol(tr), amp > 0.3f ? 16u : 12u));
        cv_rect(x - 1, y - (int32_t)(sl * (float)rad) - 1, 3, 3, C_WHITE);   /* its slide: a spark up or down the dot */
    }
}

static void gw_draw_pad(int all)
{
    int alive = gw_glow_step(), sel = agp_st.sel & 3;
    uint32_t h = 2166136261u, b;
    if (gw_ps_up()) {                    /* (0.5) a screen of ours on the pad: the picture is it */
        gw_draw_ps(all);
        return;
    }
    h = gw_h(h, (uint32_t)agp_grid_n());
    h = gw_h(h, (uint32_t)sel);
    h = gw_h(h, gw_set.key);
    h = gw_h(h, gw_set.scale);
    h = gw_h(h, gw_set.pad_notes);
    h = gw_h(h, (uint32_t)(gw_set.grid_oct + 8));
    h = gw_h(h, gw_set.tr[sel].sound);
    if (!all && !alive && h == gw_ui.h_pad)
        return;
    gw_ui.h_pad = alive ? 0u : h;        /* (once more when it has all faded) */
    for (b = 0; b < 2u; b++) {           /* two halves, each within the canvas */
        cv_begin(GW_PAD, GW_PAD / 2, C_BLACK);
        cv_oy = -(int32_t)(b * (GW_PAD / 2));
        gw_pad_scene();
        cv_oy = 0;
        cv_blit(GW_PX, GW_PY + b * (GW_PAD / 2));
    }
}

/* The FX page, where the pad's picture is: the seven slots as chips along the top (each in its effect's colours, lit
 * while it is on, latched or ringing; the one the knobs edit outlined), the slot's number and effect, then its X and Y
 * as a dot on a square (X across, Y up: more of what the names say to the right and up; the dot grows while the
 * effect is on, a halo while its tail rings) and Z as a bar beside it. */
#define GW_FX_SQ 96                      /* the square: its side across, its top; the Z bar's left */
#define GW_FX_SQY 32
#define GW_FX_ZX 104
static uint32_t gw_fx_lv(float v) { return v <= 0.0f ? 0u : v >= 1.0f ? 8u : (uint32_t)(v * 8.0f + 0.5f); }
static void gw_fx_scene(void)
{
    int s = gw_ui.fx_cur % AG_FX_SLOTS, i, kind = gw_set.fx[s][0];
    uint32_t c1 = ag_fx_col(kind, 0), c2 = ag_fx_col(kind, 1), on = gw_fx_lv(ag_st.fx_lvl[s]), tail = gw_fx_lv(ag_st.fx_tail[s]);
    int32_t sh = GW_PAD - GW_FX_SQY, x, y, z, rad;
    gw_txt t;
    cv_rect(0, GW_FX_SQY, GW_FX_SQ, sh, RGB(20, 20, 26));    /* the square, a cross through its middle */
    cv_rect(GW_FX_SQ / 2, GW_FX_SQY, 1, sh, C_LINE);
    cv_rect(0, GW_FX_SQY + sh / 2, GW_FX_SQ, 1, C_LINE);
    x = (int32_t)gw_set.fx[s][1] * (GW_FX_SQ - 1) / 100;
    y = GW_FX_SQY + (100 - (int32_t)gw_set.fx[s][2]) * (sh - 1) / 100;
    rad = 4 + (int32_t)on;
    if (tail > on)                                /* its tail rings: a halo */
        gw_disc(x, y, rad + 2 + (int32_t)tail, gw_rgb(c2, 2u + tail / 2u));
    gw_disc(x, y, rad, gw_rgb(c1, on ? 16u : 9u));
    cv_rect(x - 1, y - 1, 3, 3, C_WHITE);
    cv_rect(0, 0, GW_PAD, GW_FX_SQY, C_BLACK);    /* (what of the dot went over the square's edges: cut off) */
    cv_rect(GW_FX_SQ, GW_FX_SQY, GW_PAD - GW_FX_SQ, sh, C_BLACK);
    for (i = 0; i < AG_FX_SLOTS; i++) {          /* the chips; a latched one with a white corner */
        int k = gw_set.fx[i][0], cur = i == s;
        uint32_t lit = gw_fx_lv(ag_st.fx_lvl[i]), rings = gw_fx_lv(ag_st.fx_tail[i]), lat = gw_ui.fx_lat >> i & 1u, lvl;
        int32_t cx = i * 17, in = cur ? 2 : 0;
        lvl = lat || lit > 4u ? 16u : rings > 1u ? 9u : 4u;
        if (cur)
            cv_rect(cx, 0, 16, 16, C_WHITE);
        cv_rect(cx + in, in, 16 - 2 * in, 16 - 2 * in, gw_rgb(ag_fx_col(k, 0), lvl));
        cv_rect(cx + 3, 11, 10, 2, gw_rgb(ag_fx_col(k, 1), lvl));
        if (lat)
            cv_rect(cx + 10, 2, 4, 4, C_WHITE);
    }
    gw_t0(&t);
    gw_ti(&t, s + 1);
    gw_ts(&t, "  ");
    gw_ts(&t, ag_fx_name(kind));
    cv_text(0, 19, &FONT_XS, t.t, gw_rgb(c1, 16u));
    z = (int32_t)gw_set.fx[s][3] * sh / 100;      /* Z: a bar from the bottom */
    cv_rect(GW_FX_ZX, GW_FX_SQY, GW_PAD - GW_FX_ZX, sh, RGB(20, 20, 26));
    cv_rect(GW_FX_ZX, GW_PAD - z, GW_PAD - GW_FX_ZX, z, gw_rgb(c2, on ? 14u : 8u));
}

static void gw_draw_fx(int all)
{
    int s = gw_ui.fx_cur % AG_FX_SLOTS, i;
    uint32_t h = 2166136261u, b;
    h = gw_h(h, (uint32_t)s);
    h = gw_h(h, gw_ui.fx_lat);
    for (i = 0; i < AG_FX_SLOTS; i++) {
        h = gw_h(h, gw_set.fx[i][0]);
        h = gw_h(h, gw_fx_lv(ag_st.fx_lvl[i]));
        h = gw_h(h, gw_fx_lv(ag_st.fx_tail[i]));
    }
    h = gw_h(h, gw_set.fx[s][1]);
    h = gw_h(h, gw_set.fx[s][2]);
    h = gw_h(h, gw_set.fx[s][3]);
    h = gw_h(h, 0xF1u);                           /* (not the pad's picture's) */
    if (!all && h == gw_ui.h_pad)
        return;
    gw_ui.h_pad = h;
    for (b = 0; b < 2u; b++) {                    /* two halves, each within the canvas */
        cv_begin(GW_PAD, GW_PAD / 2, C_BLACK);
        cv_oy = -(int32_t)(b * (GW_PAD / 2));
        gw_fx_scene();
        cv_oy = 0;
        cv_blit(GW_PX, GW_PY + b * (GW_PAD / 2));
    }
}

/* The CHORDS page, where the pad's picture is: the chords on or off and their type; the last chord's name (white as it
 * comes); the key's seven chords as columns, a block a note, in the pad's colours for their roots (the one played last
 * lit), the bass under them, their numerals; STRUM as a bar from the middle (right: up, left: down). */
static void gw_chords_scene(uint32_t now)
{
    int sel = agp_st.sel & 3, d, k;
    const gw_mods_t *m = &gw_set.md[sel];
    int kit = ag_sound_is_kit(gw_set.tr[sel].sound), mine = agp_st.ch_track == sel && agp_st.ch_root >= 0;
    int flash = gw_ui.ch_t && (int32_t)(now - gw_ui.ch_t) < 300, st = m->ch_strum;
    uint32_t tc = gw_tcol(sel);
    const char *ty = AGC_TYPE_NAME[m->ch_type % AGC_TYPES];
    char nm[16];
    cv_text(0, 0, &FONT_XS, m->ch_on ? "CHORDS ON" : "CHORDS OFF", m->ch_on ? gw_rgb(tc, 16u) : C_GRAY);
    cv_text(GW_PAD - text_w(&FONT_XS, ty), 0, &FONT_XS, ty, C_HI);
    if (kit) {
        cv_text(0, 18, &FONT_XS, "A KIT PLAYS NO CHORDS", C_DIM);
    } else if (mine) {
        agp_chord_name(agp_st.ch_root, agp_st.ch_ivs, agp_st.ch_m, nm);
        cv_text((GW_PAD - text_w(&FONT_B, nm)) / 2, 16, &FONT_B, nm, flash ? C_WHITE : gw_rgb(tc, 14u));
    } else {
        cv_text((GW_PAD - text_w(&FONT_XS, "PLAY A KEY")) / 2, 18, &FONT_XS, "PLAY A KEY", C_DIM);
    }
    for (d = 0; d < 7 && !kit; d++) {               /* the key's seven chords */
        int32_t rpc, x = 1 + d * 17;
        uint32_t ivs, c;
        char nu[8];
        int n = agp_degree_chord(sel, d, &rpc, &ivs), lit = mine && agp_st.ch_deg == d;
        if (!n)
            continue;
        c = gw_note_col(sel, 60 + (int)rpc);
        for (k = 0; k < n; k++)
            cv_rect(x, 97 - (k + 1) * 8, 15, 7, gw_rgb(c, lit ? 16u : m->ch_on ? 7u : 3u));
        if (m->ch_bass)
            cv_rect(x, 98, 15, 2, gw_rgb(c, lit ? 16u : 5u));
        agp_numeral(d, ivs, n, nu);
        cv_text(x + (15 - (int32_t)text_w(&FONT_XS, nu)) / 2, 102, &FONT_XS, nu, lit ? C_WHITE : C_GRAY);
    }
    cv_rect(0, 117, GW_PAD, 1, C_LINE);              /* STRUM: from the middle */
    cv_rect(GW_PAD / 2, 114, 1, 6, C_GRAY);
    k = (st < 0 ? -st : st) * (GW_PAD / 2 - 2) / 100;
    if (k)
        cv_rect(st > 0 ? GW_PAD / 2 + 1 : GW_PAD / 2 - k, 116, k, 3, gw_rgb(tc, m->ch_on ? 14u : 6u));
}

static void gw_draw_chords(uint32_t now, int all)
{
    int sel = agp_st.sel & 3, mine = agp_st.ch_track == sel;
    const gw_mods_t *m = &gw_set.md[sel];
    uint32_t h = 2166136261u, b;
    h = gw_h(h, (uint32_t)sel);
    h = gw_h(h, gw_set.tr[sel].sound);
    h = gw_h(h, (uint32_t)m->ch_on << 24 | (uint32_t)m->ch_type << 16 | (uint32_t)m->ch_cplx << 8 | m->ch_bass);
    h = gw_h(h, (uint32_t)(m->ch_strum + 128));
    h = gw_h(h, gw_set.key);
    h = gw_h(h, gw_set.scale);
    h = gw_h(h, mine ? agp_st.ch_n : 0u);
    h = gw_h(h, (uint32_t)(gw_ui.ch_t && (int32_t)(now - gw_ui.ch_t) < 300));
    h = gw_h(h, 0xC4u);                           /* (not the other pictures') */
    if (!all && h == gw_ui.h_pad)
        return;
    gw_ui.h_pad = h;
    for (b = 0; b < 2u; b++) {                    /* two halves, each within the canvas */
        cv_begin(GW_PAD, GW_PAD / 2, C_BLACK);
        cv_oy = -(int32_t)(b * (GW_PAD / 2));
        gw_chords_scene(now);
        cv_oy = 0;
        cv_blit(GW_PX, GW_PY + b * (GW_PAD / 2));
    }
}

/* The ARP page, where the pad's picture is: the arp on or off, what it holds, its preset; its three layers as rows of
 * steps, the hits lit in the track's colour and the step playing now white; under each its step's length, its
 * pattern and its octave. */
static const char *gw_step_name(int32_t len96)
{
    return len96 == 16 ? "1/16T" : len96 == 24 ? "1/16" : len96 == 32 ? "1/8T" : len96 == 48 ? "1/8" : len96 == 72 ? "1/8." : "?";
}
static void gw_arp_scene(void)
{
    int sel = agp_st.sel & 3, l, i, run = (int)(agp_st.arp_run >> sel & 1u);
    const gw_mods_t *m = &gw_set.md[sel];
    uint32_t tc = gw_tcol(sel);
    gw_txt t;
    cv_text(0, 0, &FONT_XS, m->arp_on ? "ARP ON" : "ARP OFF", m->arp_on ? gw_rgb(tc, 16u) : C_GRAY);
    gw_t0(&t);
    if (run) {
        gw_ti(&t, agp_st.arp_held[sel]);
        gw_ts(&t, m->arp_latch ? " LATCHED" : " HELD");
    } else if (m->arp_latch) {
        gw_ts(&t, "LATCH");
    }
    cv_text(GW_PAD - text_w(&FONT_XS, t.t), 0, &FONT_XS, t.t, C_AMB);
    cv_text(0, 13, &FONT_XS, AGA_PRESET_NAME[m->arp_preset % AGA_PRESETS], C_HI);
    for (l = 0; l < AGA_LAYERS; l++) {
        int32_t steps, tr, len, y = 32 + l * 30, pitch, x;
        uint32_t hits;
        int on = agp_arp_layer(sel, l, &steps, &hits, &tr, &len), pos = agp_st.arp_pos[sel][l];
        int mute = (int)(gw_set.ln[sel].mute >> l & 1u);   /* (0.7: muted on the pad's ARP screen) */
        char lab[2] = {(char)('1' + l), 0};
        cv_text(0, y - 1, &FONT_XS, lab, on ? C_GRAY : C_DIM);
        pitch = (GW_PAD - 10) / (steps > 0 ? steps : 16);
        for (i = 0; i < steps; i++) {
            int hit = (int)(hits >> i & 1u), cur = run && pos == i;
            x = 10 + i * pitch;
            if (hit)
                cv_rect(x, y, pitch - 1, 10, cur ? C_WHITE : mute ? RGB(60, 60, 66) : gw_rgb(tc, m->arp_on ? 11u : 5u));
            else
                cv_rect(x, y + 4, pitch - 1, 2, cur ? C_WHITE : RGB(44, 44, 52));
        }
        gw_t0(&t);
        if (on && mute) {
            gw_ts(&t, "MUTED");
        } else if (on) {
            gw_ts(&t, gw_step_name(len));
            gw_ts(&t, "  ");
            gw_ts(&t, AGA_PAT_NAME[agp_arp_pattern(sel, l)]);
            if (tr) {
                gw_ts(&t, "  ");
                gw_tsigned(&t, tr);
            }
        } else {
            gw_ts(&t, "SILENT");
        }
        cv_text(10, y + 12, &FONT_XS, t.t, on ? C_GRAY : C_DIM);
    }
}

static void gw_draw_arp(int all)
{
    int sel = agp_st.sel & 3, l;
    const gw_mods_t *m = &gw_set.md[sel];
    uint32_t h = 2166136261u, b;
    h = gw_h(h, (uint32_t)sel);
    h = gw_h(h, gw_set.tr[sel].sound);
    h = gw_h(h, (uint32_t)m->arp_on << 24 | (uint32_t)m->arp_preset << 16 | (uint32_t)m->arp_pat << 8 | m->arp_dens);
    h = gw_h(h, (uint32_t)m->arp_oct << 8 | m->arp_latch);
    for (l = 0; l < AGA_LAYERS; l++)             /* (0.7: the ARP screen's moves) */
        h = gw_h(h, (uint32_t)(gw_set.ln[sel].hits[l] + 64) << 16 | (uint32_t)gw_set.ln[sel].turn[l] << 8 | gw_set.ln[sel].mute);
    h = gw_h(h, agp_st.arp_run >> sel & 1u);
    h = gw_h(h, (uint32_t)agp_st.arp_held[sel]);
    for (l = 0; l < AGA_LAYERS; l++)
        h = gw_h(h, (uint32_t)agp_st.arp_pos[sel][l]);
    h = gw_h(h, 0xA9u);                           /* (not the other pictures') */
    if (!all && h == gw_ui.h_pad)
        return;
    gw_ui.h_pad = h;
    for (b = 0; b < 2u; b++) {                    /* two halves, each within the canvas */
        cv_begin(GW_PAD, GW_PAD / 2, C_BLACK);
        cv_oy = -(int32_t)(b * (GW_PAD / 2));
        gw_arp_scene();
        cv_oy = 0;
        cv_blit(GW_PX, GW_PY + b * (GW_PAD / 2));
    }
}

/* how far round from twelve o'clock, clockwise, 0..1, of a point dx, dy from a centre (y down): the diamond angle, near
   enough for a little clock */
static float gw_round(int32_t dx, int32_t dy)
{
    float x = (float)dx, y = (float)-dy, a;
    if (x >= 0.0f && y > 0.0f)
        a = x / (x + y);
    else if (x > 0.0f && y <= 0.0f)
        a = 1.0f - y / (x - y);
    else if (x <= 0.0f && y < 0.0f)
        a = 2.0f - x / (-x - y);
    else
        a = 3.0f + y / (y - x);
    return a * 0.25f;
}
/* (0.4) a track's loop as a little clock at cx, cy: lit as far round as the loop has gone (sixteenths), in the track's
   colour (red while a layer is laid); a first take: a red dot; the count-in: a red ring on every other beat */
static void gw_loop_clock(int32_t cx, int32_t cy, int st, int pos16, uint32_t col)
{
    int32_t dx, dy, r = 5;
    if (st == AGL_REC) {
        gw_disc(cx, cy, r, RGB(255, 61, 80));
        return;
    }
    for (dy = -r; dy <= r; dy++)
        for (dx = -r; dx <= r; dx++) {
            int32_t d2 = dx * dx + dy * dy;
            int lit;
            if (d2 > r * r + r)
                continue;
            if (st == AGL_ARMED) {
                if (d2 >= (r - 1) * (r - 1))
                    cv_rect(cx + dx, cy + dy, 1, 1, RGB(255, 61, 80));
                continue;
            }
            lit = (dx == 0 && dy == 0) || gw_round(dx, dy) * 16.0f < (float)(pos16 + 1);
            cv_rect(cx + dx, cy + dy, 1, 1, lit ? (st == AGL_DUB ? RGB(255, 61, 80) : gw_rgb(col, 15u)) : gw_rgb(col, 4u));
        }
}

/* a track: its number and sound, its kind (or MUTED), its two colours as a bar, how loud it is; (0.4) its loop: how
   long, its layers, a little clock of how far round it is; REC, a layer laid, the count-in */
static void gw_draw_tile(int i, int all)
{
    const gw_track_t *p = &gw_set.tr[i];
    int sel = (agp_st.sel & 3) == i, mute = p->mute, x;
    int lst = agp_st.lp_st[i], lbars = agp_st.lp_bars[i], lly = agp_st.lp_layers[i], lpos = agp_st.lp_pos[i] >> 4;
    int loop = lbars > 0 || lst != AGL_EMPTY;
    uint32_t c1 = ag_sound_col(p->sound, 0), c2 = ag_sound_col(p->sound, 1), h = 2166136261u;
    float peak = ag_st.peak[i];
    int32_t pk = clamp((int32_t)((peak < 0.0f ? 0.0f : peak > 1.0f ? 1.0f : peak) * 26.0f), 0, 26);
    gw_txt t;
    if (!agp_st.tp_run)
        lpos = -1;                       /* (stopped: the clock dark) */
    h = gw_h(h, (uint32_t)sel);
    h = gw_h(h, (uint32_t)mute);
    h = gw_h(h, (uint32_t)pk);
    h = gw_h(h, p->sound);
    h = gw_h(h, (uint32_t)(p->oct + 8));
    h = gw_h(h, (uint32_t)lst);
    h = gw_h(h, (uint32_t)lbars);
    h = gw_h(h, (uint32_t)lly);
    h = gw_h(h, (uint32_t)(lpos + 1));
    if (lst == AGL_REC || lst == AGL_ARMED)
        h = gw_h(h, (uint32_t)(agp_st.tp_bar * 16 + agp_st.tp_count));
    if (!all && h == gw_ui.h_tile[i])
        return;
    gw_ui.h_tile[i] = h;
    cv_begin(108, 30, sel ? RGB(34, 34, 40) : C_BLACK);
    cv_rect(0, 1, 4, 27, mute ? C_DIM : gw_rgb(c1, sel ? 16u : 7u));
    gw_t0(&t);
    gw_ti(&t, i + 1);
    gw_ts(&t, " ");
    gw_ts(&t, ag_sound_name(p->sound));
    cv_text(9, 1, &FONT_XS, t.t, sel ? C_WHITE : C_GRAY);
    gw_t0(&t);
    if (lst == AGL_ARMED) {
        gw_ts(&t, "COUNT-IN");
    } else if (lst == AGL_REC) {
        gw_ts(&t, "REC BAR ");
        gw_ti(&t, agp_st.tp_bar);
    } else if (lst == AGL_DUB) {
        gw_ts(&t, "REC LAYER ");
        gw_ti(&t, lly);
    } else if (lbars) {
        if (mute)
            gw_ts(&t, "MUTED ");
        gw_bars_text(&t, lbars, " BAR", " BARS");
        if (lly > 1) {
            gw_ts(&t, " x");
            gw_ti(&t, lly);
        }
    } else {
        gw_ts(&t, mute ? "MUTED" : AG_CAT_NAME[ag_sound_cat(p->sound)]);
        if (p->oct) {
            gw_ts(&t, "  OCT ");
            gw_tsigned(&t, p->oct);
        }
    }
    cv_text(9, 13, &FONT_XS, t.t, lst == AGL_REC || lst == AGL_DUB || lst == AGL_ARMED ? RGB(255, 90, 100)
                                  : mute ? C_DIM : sel ? C_HI : C_AMB);
    if (loop)
        gw_loop_clock(96, 18, lst, lpos, c1);
    if (!mute)
        for (x = 0; x < 92; x += 4)      /* its two colours, the way the pad blends them through the octave */
            cv_rect(9 + x, 26, 4, 2, gw_rgb(gw_mix(c1, c2, x * 256 / 92), sel ? 14u : 6u));
    if (pk)
        cv_rect(104, 28 - pk, 3, pk, gw_rgb(c1, 14u));
    cv_blit(128, GW_PY + 30u * (uint32_t)i);
}

/* the four knobs: what each one turns on this page (a sound's macros by their names), and its value (lit while turned) */
static void gw_draw_knobs(uint32_t now, int all)
{
    int sel = agp_st.sel & 3, i, page = gw_set.kpage;
    uint32_t h = 2166136261u, lit[4];
    const char *name[4];
    gw_txt val[4];
    for (i = 0; i < 4; i++) {
        gw_knob(page, i, sel, 0, &name[i], &val[i]);
        lit[i] = gw_ui.knob_t[i] && now - gw_ui.knob_t[i] < 700u;
        h = gw_hs(gw_hs(h, name[i]), val[i].t);
        h = gw_h(h, lit[i]);
    }
    h = gw_h(h, gw_set.tr[sel].sound);
    h = gw_h(h, (uint32_t)page);
    h = gw_h(h, page == GW_KP_FX ? gw_set.fx[gw_ui.fx_cur % AG_FX_SLOTS][0] : 0u);
    if (!all && h == gw_ui.h_knob)
        return;
    gw_ui.h_knob = h;
    cv_begin(240, 32, C_BLACK);
    cv_rect(0, 0, 240, 1, C_LINE);
    for (i = 0; i < 4; i++) {
        const felucca_font_t *f = text_w(&FONT_B, val[i].t) > 56 ? &FONT_XS : &FONT_B;   /* (SCALE's longer names) */
        uint16_t nc = (page == GW_KP_SOUND && i < 3) || page == GW_KP_CHORDS || page == GW_KP_ARP ? gw_rgb(gw_tcol(sel), 13u)
                    : page == GW_KP_FX && i < 3 ? gw_rgb(ag_fx_col(gw_set.fx[gw_ui.fx_cur % AG_FX_SLOTS][0], 0), 13u) : C_GRAY;
        cv_text(6 + i * 60, 3, &FONT_XS, name[i], nc);
        int32_t over = i ? text_w(f, val[i].t) - 56 : 0;   /* (WHOLE TONE, PENTA NEUT: a little to the left, not into the next) */
        cv_text(6 + i * 60 - (over > 0 ? over : 0), f == &FONT_B ? 15 : 18, f, val[i].t, lit[i] ? C_WHITE : C_HI);
    }
    cv_blit(0, 156);
}

/* the two lines at the foot: the knobs' page and the track (a list page: what its controls do), what rings on; then
 * the pad's link and the load */
static void gw_draw_status(uint32_t now, int all)
{
    int sel = agp_st.sel & 3;
    uint32_t h = 2166136261u, cpu = plat_cpu_pct();
    gw_txt a, b, c;
    gw_t0(&a);
    if (gw_ui.page == GW_PG_STICK) {             /* (0.10) */
        gw_ts(&a, gw_st.st == GW_ST_MAKE ? "MAKING THE BANK" : gw_st.st == GW_ST_LIST ? "SELECT, KNOB 1: IN OR OUT" : "HOME: BACK");
    } else if (gw_ui.page == GW_PG_SETUP) {
        gw_ts(&a, "SELECT: ROW, KNOB 1: VALUE");
    } else if (gw_ui.page == GW_PG_LINK) {
        gw_ts(&a, "GLO: SETUP");
    } else if (gw_ui.page == GW_PG_CHECK) {
        gw_ts(&a, "PLAY THE PAD: ITS VALUES COME IN");
    } else if (gw_set.kpage == GW_KP_FX) {
        gw_ts(&a, "TOP ROW: FX, SELECT: EFFECT");
    } else if (gw_set.kpage == GW_KP_CHORDS) {
        gw_ts(&a, "SEQ: ON/OFF, SELECT: TYPE");
    } else if (gw_set.kpage == GW_KP_ARP) {
        gw_ts(&a, "ARP: ON/OFF, SELECT: PRESET");
    } else {
        gw_ts(&a, "KNOBS: ");
        gw_ts(&a, GW_KP_NAME[gw_set.kpage]);
        if (gw_set.kpage != GW_KP_KEY) {
            gw_ts(&a, ", ");
            gw_track_text(&a, sel);
        }
    }
    gw_t0(&b);
    if (gw_ui.page == GW_PG_STICK) {
        if (gw_st.st == GW_ST_MAKE && agl_merge_all(&gw_st.m)) {
            gw_ti(&b, (int32_t)(agl_merge_done(&gw_st.m) * 100u / agl_merge_all(&gw_st.m)));
            gw_ts(&b, " %");
        } else if (gw_st.st == GW_ST_LIST && gw_st.np) {
            gw_ts(&b, "SAVE: MAKE IT");
        }
    } else if (gw_ui.page == GW_PG_SETUP) {
        gw_ts(&b, gw_dirty ? "SAVE KEEPS IT" : "HOME: BACK");
    } else {
        if (agp_st.tp_count > 0) {               /* (0.4) the loops: the count-in's beats, or the bar and the beat */
            gw_ts(&b, "COUNT-IN ");
            gw_ti(&b, agp_st.tp_count);
            gw_ts(&b, " ");
        } else if (agp_st.tp_run) {
            gw_ts(&b, agp_st.lp_rec >= 0 ? "REC " : "PLAY ");
            gw_ti(&b, agp_st.tp_bar);
            gw_ts(&b, ".");
            gw_ti(&b, agp_st.tp_beat);
            gw_ts(&b, " ");
        }
        if (agp_st.demo)
            gw_ts(&b, "PHRASE ");
        if (agp_st.sustain)
            gw_ts(&b, "SUSTAIN ");
        if (gw_set.octave) {
            gw_ts(&b, "OCT ");
            gw_tsigned(&b, gw_set.octave);
        }
    }
    h = gw_hs(gw_hs(h, a.t), b.t);
    if (all || h != gw_ui.h_sta) {
        gw_ui.h_sta = h;
        cv_begin(240, 24, C_BLACK);
        cv_rect(0, 0, 240, 1, C_LINE);
        cv_text(6, 6, &FONT_XS, a.t, C_GRAY);
        cv_text(234 - text_w(&FONT_XS, b.t), 6, &FONT_XS, b.t, C_AMB);
        cv_blit(0, 190);
    }
    /* the second line: five times a second (the load's figure would flicker) */
    if (!all && now - gw_ui.sta_t < 200u)
        return;
    gw_ui.sta_t = now;
    gw_link_text(&a, now);
    if (gw_ui.page == GW_PG_STICK) {     /* (0.10) the picks: how they fit, or the page's news */
        gw_t0(&a);
        if (gw_st.why[0]) {
            gw_ts(&a, gw_st.why);
        } else if (gw_st.np && gw_st.st == GW_ST_LIST) {
            gw_ti(&a, gw_st.np);
            gw_ts(&a, gw_st.np == 1 ? " SOUND" : " SOUNDS");
            if (!gw_st.fit) {
                gw_ts(&a, ": TOO MANY, TAKE ONE OUT");
            } else if (gw_st.gone) {
                gw_ts(&a, ": THE KEPT LOOPS WOULD GO");
            } else {
                gw_ts(&a, ", ");
                gw_ti(&a, (int32_t)(gw_st.fit * 100u / (gw_bk_cap ? gw_bk_cap : 1u)));
                gw_ts(&a, " % OF THE ROOM");
            }
        } else if (gw_st.st == GW_ST_LIST) {
            gw_ts(&a, "KNOB 1 PUTS A SOUND IN");
        }
    }
    gw_t0(&c);
    if (ag_voice_limit < AG_VOICES) {    /* voices were shed to keep the sound whole */
        gw_ts(&c, "MAX ");
        gw_ti(&c, ag_voice_limit);
        gw_ts(&c, "  ");
    }
    if (gw_ui.page == GW_PG_SETUP) {     /* the load: on SETUP, not over the playing */
        gw_ts(&c, "CPU ");
        gw_ti(&c, (int32_t)cpu);
    }
    h = gw_hs(gw_hs(2166136261u, a.t), c.t);
    if (all || h != gw_ui.h_stb) {
        int linked = plat_usb_host_state() == USBH_CONNECTED || (FM1B_BLE_CENTRAL && btdev_ready()) || gw_surf(now);
        gw_ui.h_stb = h;
        cv_begin(240, 24, C_BLACK);
        cv_text(6, 4, &FONT_XS, a.t, linked ? C_HI : C_GRAY);
        cv_text(234 - text_w(&FONT_XS, c.t), 4, &FONT_XS, c.t, cpu > 85u ? RGB(255, 80, 70) : C_DIM);
        cv_blit(0, 214);
    }
}

static void gw_draw_head(uint32_t now, int all)
{
    int msg = gw_ui.msg_until && (int32_t)(now - gw_ui.msg_until) < 0;
    uint32_t h = 2166136261u;
    gw_txt k;
    if (!msg)
        gw_ui.msg_until = 0;
    gw_t0(&k);                           /* the key and the scale, as the pad shows them */
    gw_ts(&k, AGP_KEY_NAME[gw_set.key % 12u]);
    gw_ts(&k, " ");
    gw_ts(&k, AGP_SCALE_NAME[gw_set.scale < AGP_SCALES ? gw_set.scale : 0]);
    h = gw_h(h, (uint32_t)msg);
    if (msg)
        h = gw_hs(gw_hs(h, gw_ui.msg[0]), gw_ui.msg[1]);
    h = gw_hs(h, k.t);
    h = gw_h(h, gw_ui.page);
    if (!all && h == gw_ui.h_head)
        return;
    gw_ui.h_head = h;
    cv_begin(240, 28, C_BLACK);
    if (msg) {
        int32_t x = cv_text(6, 5, &FONT_B, gw_ui.msg[0], C_WHITE);
        cv_text(x + 7, 5, &FONT_B, gw_ui.msg[1], C_HI);
    } else {
        cv_text(6, 5, &FONT_B, gw_ui.page == GW_PG_LINK ? "PAD LINK" : gw_ui.page == GW_PG_SETUP ? "SETUP" : gw_ui.page == GW_PG_CHECK ? "PAD CHECK" : gw_ui.page == GW_PG_STICK ? "USB STICK" : APP_NAME,
                C_WHITE);
        cv_text(234 - text_w(&FONT_B, k.t), 5, &FONT_B, k.t, C_HI);
    }
    cv_rect(0, 27, 240, 1, C_LINE);
    cv_blit(0, 0);
}

/* a row of a list page: what it is on the left, its value on the right; the picked row lit */
static void gw_row(int i, const char *left, const char *right, int sel, int all)
{
    uint32_t h = gw_hs(gw_hs(2166136261u, left), right);
    h = gw_h(h, (uint32_t)sel);
    if (!all && h == gw_ui.h_row[i])
        return;
    gw_ui.h_row[i] = h;
    cv_begin(240, GW_ROW_H, sel ? RGB(34, 34, 40) : C_BLACK);
    if (sel)
        cv_rect(0, 0, 3, GW_ROW_H, C_HI);
    cv_text(8, 5, &FONT_XS, left, sel ? C_WHITE : C_GRAY);
    cv_text(234 - text_w(&FONT_XS, right), 5, &FONT_XS, right, sel ? C_HI : C_AMB);
    cv_blit(0, GW_PY + (uint32_t)(i * GW_ROW_H));
}

static void gw_draw_setup(int all)
{
    int i;
    for (i = 0; i < GW_ROWS; i++) {
        int it = gw_ui.top + i;
        gw_txt t;
        if (it >= GW_S_N) {
            gw_row(i, "", "", 0, all);
            continue;
        }
        gw_item(it, 0, &t);
        gw_row(i, GW_S_NAME[it], t.t, it == gw_ui.row, all);
    }
}

/* the pad's link: Bluetooth's devices as they are found (SELECT picks one, SAVE links it; SAVE again lets it go), and
 * the USB port (a knob: a computer's, or a pad's behind a powered hub) */
static void gw_draw_link(int all)
{
    char title[32], name[21];
    int i, r = 1, pk;
    gw_txt t;
    if (!FM1B_BLE_CENTRAL || gw_set.ble_off) {
        gw_row(0, "BLUETOOTH IS OFF", "SETUP TURNS IT ON", 0, all);
    } else {
        btdev_title(title);
        gw_row(0, title, "", 0, all);
        if (btdev_busy()) {
            gw_row(r++, btdev_name(), btdev_ready() ? "LINKED" : "LINKING", 1, all);
            gw_row(r++, "SAVE LETS IT GO", "", 0, all);
        } else {
            int cnt = btdev_count(), pick = btdev_pick(), top = pick > 3 ? pick - 3 : 0;
            for (i = top; i < cnt && r <= 4; i++)
                if (btdev_found(i, name, 0))
                    gw_row(r++, name, i == pick ? "SAVE LINKS IT" : "", i == pick, all);
            if (!cnt) {
                if (plat_usb_host_state() == USBH_CONNECTED)
                    gw_row(r++, "THE PAD IS ON THE USB PORT", "", 0, all);
                else
                    gw_row(r++, "TURN THE PAD ON", "AND ITS BLUETOOTH", 0, all);
            }
        }
        pk = plat_ble_passkey();
        if (pk >= 0 && r <= 4) {                     /* a pad that wants a code typed on it */
            gw_t0(&t);
            gw_ti(&t, pk);
            gw_row(r++, "THE PAD ASKS FOR", t.t, 0, all);
        }
    }
    for (; r <= 4; r++)
        gw_row(r, "", "", 0, all);
    gw_t0(&t);
    if (plat_usb_host_state() == USBH_CONNECTED) {
        const char *nm = plat_usb_host_name();
        gw_ts(&t, nm && nm[0] ? nm : "A PAD");
    } else {
        gw_ts(&t, gw_set.usb_host ? "LOOKING FOR A PAD" : "COMPUTER");
    }
    gw_row(5, "USB PORT (KNOB 1)", t.t, 0, all);
    gw_row(6, "SELECT PICKS, SAVE LINKS", "HOME: BACK", 0, all);
}

/* PAD CHECK (HOME held): what the pad is and what AFTERGLOW made of it, and the last touch's five values as they came
 * in. What to look at together in a playtest: if a value does not move, the pad does not send it */
static void gw_tenths(gw_txt *o, int32_t v)       /* +1.5, -0.3 */
{
    gw_ts(o, v < 0 ? "-" : "+");
    if (v < 0)
        v = -v;
    gw_ti(o, v / 10);
    gw_ts(o, ".");
    gw_ti(o, v % 10);
}
static void gw_check_text(int row, gw_txt *l, gw_txt *r)
{
    static const char *const ANS[4] = {"ASKING", "YES", "YES (API MODE)", "NO ANSWER"};
    static const char *const GRID[7] = {"OFF", "WAITING", "API MODE", "LOADING", "HELLO", "ON", "FAILED"};
    const volatile float *tm = agp_st.tm;
    int32_t v;
    gw_t0(l);
    gw_t0(r);
    switch (row) {
    case 0:
        gw_ts(l, "PAD");
        if (gw_pad_to == TO_BLE_DEV) {
            gw_ts(r, "BT ");
            gw_ts(r, btdev_name());
        } else if (gw_pad_to == TO_USB) {
            const char *nm = plat_usb_host_name();
            gw_ts(r, "USB ");
            gw_ts(r, nm && nm[0] ? nm : "PAD");
        } else {
            gw_ts(r, gw_surf(plat_ms()) ? "MIDI IN (NOT SET UP)" : "NONE LINKED");
        }
        break;
    case 1:
        gw_ts(l, "SET UP, GRID");
        if (gw_pad_to && apad.kind == APAD_KIND_OTHER) {   /* (0.10) a LUMI keyboard, say: its notes play, nothing sent */
            gw_ts(r, "NOT A LIGHTPAD: LEFT AS IT IS");
            break;
        }
        gw_ts(r, gw_pad_to ? ANS[clamp(apad.answers, 0, 3)] : "-");
        if (gw_pad_to) {
            gw_ts(r, ", ");
            gw_ts(r, GRID[clamp(agrid.state, 0, 6)]);
        }
        break;
    case 2:
        gw_ts(l, "MODE");
        v = apad.got[APAD_MPE];
        gw_ts(r, v == 1 ? "MPE" : v == 2 ? "ONE CHANNEL" : "?");
        if (apad.got[APAD_BEND] != APAD_UNKNOWN) {
            gw_ts(r, ", BEND ");
            gw_ti(r, apad.got[APAD_BEND]);
        }
        break;
    case 3:
        gw_ts(l, "GRID, SLIDE");
        v = apad.got[APAD_GRID];
        if (v >= 1 && v <= 5) {
            gw_ti(r, v);
            gw_ts(r, "X");
            gw_ti(r, v);
        } else {
            gw_ts(r, "?");
        }
        v = apad.got[APAD_SLIDE_MODE];
        gw_ts(r, v == 2 || v == 1 ? ", FROM THE TOUCH" : v == 0 ? ", WHERE IT IS" : "");
        break;
    case 4:
        gw_ts(l, "STRIKE, PRESS");
        gw_ti(r, (int32_t)(tm[TM_STRIKE] * 127.0f + 0.5f));
        gw_ts(r, "   ");
        gw_ti(r, (int32_t)(tm[TM_PRESS] * 127.0f + 0.5f));
        break;
    case 5:
        gw_ts(l, "GLIDE, SLIDE, LIFT");
        gw_tenths(r, (int32_t)(tm[TM_GLIDE] * 10.0f + (tm[TM_GLIDE] < 0 ? -0.5f : 0.5f)));
        gw_ts(r, "   ");
        gw_tsigned(r, (int32_t)(tm[TM_SLIDE] * 100.0f));
        gw_ts(r, "   ");
        gw_ti(r, (int32_t)(tm[TM_LIFT] * 127.0f + 0.5f));
        break;
    default:
        gw_ts(l, "FINGERS ");
        gw_ti(l, agp_st.fingers);
        gw_ts(l, ", SIDE BUTTON ");
        gw_ti(l, (int32_t)(apad.side_n + agrid.up_n));
        gw_ts(r, "HOME: BACK");
        break;
    }
}
static void gw_draw_check(int all)
{
    int i;
    for (i = 0; i < GW_ROWS; i++) {
        gw_txt l, r;
        gw_check_text(i, &l, &r);
        gw_row(i, l.t, r.t, 0, all);
    }
}

/* (0.10) the USB stick's page: its packs, each followed by its sounds (IN: picked for the bank); before the stick is
 * read, what it needs */
static void gw_draw_stick(int all)
{
    static const char *const CAT[7] = {"KEYS", "PLUCK", "BASS", "LEAD", "PAD", "FX", "KIT"};
    int i;
    if (gw_st.st != GW_ST_LIST && gw_st.st != GW_ST_MAKE) {
        gw_row(0, gw_st.st == GW_ST_READ ? "READING THE STICK" : gw_st.st == GW_ST_CLOSE ? "THE PORT GOES BACK" : "PLUG IN A USB STICK",
               "", 1, all);
        gw_row(1, gw_st.why[0] || gw_st.st != GW_ST_LOOK ? gw_st.why : "NOTHING FOUND YET", "", 0, all);
        gw_row(2, "IT NEEDS POWER: A POWERED HUB,", "", 0, all);
        gw_row(3, "OR AN OTG Y-CABLE AND A CHARGER", "", 0, all);
        gw_row(4, "ITS SOUNDS: THE FOLDER AFTERGLOW,", "", 0, all);
        gw_row(5, "MADE ON THE PC: AGBANK STICK", "", 0, all);
        gw_row(6, "HOME: BACK", "", 0, all);
        return;
    }
    for (i = 0; i < GW_ROWS; i++) {
        int row = gw_st.top + i, k, f = gw_st_at(row, &k);
        gw_txt l, r;
        gw_t0(&l);
        gw_t0(&r);
        if (f < 0) {
            gw_row(i, "", "", 0, all);
            continue;
        }
        if (k < 0) {                     /* a pack: how many of its sounds are in */
            int j, in = 0;
            for (j = 0; j < gw_st.f[f].n; j++)
                in += gw_st.r[gw_st.f[f].first + j].in;
            gw_ts(&l, gw_st.f[f].name);
            gw_ti(&r, in ? in : gw_st.f[f].n);
            gw_ts(&r, in ? " IN" : gw_st.f[f].n == 1 ? " SOUND" : " SOUNDS");
        } else {
            const uint8_t c = gw_st.r[gw_st.f[f].first + k].cat;
            gw_ts(&l, "   ");
            gw_ts(&l, gw_st.r[gw_st.f[f].first + k].name);
            if (gw_st.r[gw_st.f[f].first + k].in)
                gw_ts(&r, "IN, ");
            gw_ts(&r, CAT[c < 7u ? c : 0u]);
        }
        gw_row(i, l.t, r.t, row == gw_st.row, all);
    }
}

static void gw_draw(uint32_t now)
{
    int all = gw_ui.all, i;
    gw_ui.all = 0;
    if (all)
        lcd_fill(0, 28, 240, 212, C_BLACK);
    gw_draw_head(now, all);
    if (gw_ui.page == GW_PG_MAIN) {
        if (all || now - gw_ui.pad_t >= 50u) {       /* the picture and the tracks: twenty times a second */
            gw_ui.pad_t = now;
            if (gw_set.kpage == GW_KP_FX)
                gw_draw_fx(all);
            else if (gw_set.kpage == GW_KP_CHORDS)
                gw_draw_chords(now, all);
            else if (gw_set.kpage == GW_KP_ARP)
                gw_draw_arp(all);
            else
                gw_draw_pad(all);
            for (i = 0; i < AG_TRACKS; i++)
                gw_draw_tile(i, all);
        }
        gw_draw_knobs(now, all);
    } else if (gw_ui.page == GW_PG_LINK) {
        gw_draw_link(all);
    } else if (gw_ui.page == GW_PG_CHECK) {
        gw_draw_check(all);
    } else if (gw_ui.page == GW_PG_STICK) {
        gw_draw_stick(all);
    } else {
        gw_draw_setup(all);
    }
    gw_draw_status(now, all);
}

void app_ui_init(void)
{
    gw_tick_on = 0;                      /* (the tick stands down while the keys' readings are set up) */
    touch_on(1);                         /* velocity and pressure: the keys' readings on */
    touch_curve(gw_set.curve);
    touch_sens(gw_set.sens);
    gw_tick_on = 1;
    lcd_fill(0, 0, 240, 240, C_BLACK);
    gw_ui.all = 1;
    if (!gw_ui.started) {                /* once: the pad's link as it was left */
        gw_ui.started = 1;
        if (gw_set.usb_host)
            gw_usb_host(1);
        gw_hunt(plat_ms());
        if (gw_kp.back)                              /* (0.9) the loops kept came back */
            app_say("LOOPS BACK", "PLAY PLAYS THEM");
    }
}

void app_frame(void)
{
    uint32_t now = plat_ms();
    gw_speaker = (uint8_t)(plat_headphones() == 0);
    ag_prm.speaker = gw_speaker && !plat_usb_audio_rec();   /* (the speaker's voice: not in a computer's recording) */
    gw_input(now);
    gw_stick_tick(now);                  /* (0.10) the USB stick's page: the port, the library, a bank being made */
    gw_keep_tick(now);                   /* (0.9) SAVE held: the loops kept, once they stopped */
    gw_link(now);
    gw_pad(now);
    gw_player_says();
    gw_speak(now);
    if (plat_cpu_pct() > gw_cpu_peak)
        gw_cpu_peak = plat_cpu_pct();
    if (now - gw_ui.calm_t >= 3000u) {   /* voices shed under load come back when there is room */
        gw_ui.calm_t = now;
        if (ag_voice_limit < AG_VOICES && plat_cpu_pct() < 65u)
            ag_voice_limit = ag_voice_limit + 1;
    }
    gw_draw(now);
}

/* ------------------------------------------------------- the host's checks --- */
#ifdef PLAT_HOST
void app_host_reboot(void)               /* the script's "reboot": what the panel and the screen kept in RAM is forgotten */
{
    memset(&gw_ui, 0, sizeof gw_ui);
    gw_fxk = 0;
    gw_tbtn = 0;                         /* (REC and PLAY as the tick last saw them) */
    gw_tfx_used = 0;
    gw_ui.fx_n = gw_fx_tn;               /* (the last slot touch is not news after a power-on) */
    memset(&gw_bk, 0, sizeof gw_bk);     /* (a bank's write under way: gone with the power) */
    memset(&gw_kp, 0, sizeof gw_kp);     /* (0.9) a keep asked for: gone too (the copy kept stays in the flash) */
    memset(&gw_st, 0, sizeof gw_st);     /* (0.10) the stick's page: closed */
    gw_st.open_f = -1;
    gw_kp.last = -1;
    gw_ui.say_n = agp_st.say_n;          /* (the player's last word is not news after a power-on) */
    memset(gw_pi, 0, sizeof gw_pi);
    gw_dirty = 0;
    gw_gain = 0.0f;
    gw_grid_key = 0xFFFFFFFFu;
    gw_grid_sel = gw_grid_feel = -1;
    memset(&gw_ps, 0, sizeof gw_ps);     /* (0.5) the pad's screens: PLAY, the pad's mode not known */
    gw_ps.pick = gw_ps.mode = -1;
}

int app_expect(const char *what, int *got)
{
    int i = what[0] && what[1] ? what[strlen(what) - 1] - '0' : 0;   /* a name that ends in a track's number, from 0 */
    int v, live = 0, first = -1;                     /* the notes sounding now, and the first of them */
    if (i < 0 || i >= AG_TRACKS)
        i = 0;
    for (v = 0; v < AG_VOICES; v++)
        if (ag_st.v_track[v] >= 0) {
            if (first < 0)
                first = v;
            live++;
        }
    if (!strcmp(what, "live"))
        *got = live;
    else if (!strcmp(what, "vnote"))
        *got = first < 0 ? -1 : ag_st.v_note[first];
    else if (!strcmp(what, "vtrack"))
        *got = first < 0 ? -1 : ag_st.v_track[first];
    else if (!strcmp(what, "vpress"))                /* in hundredths */
        *got = first < 0 ? -1 : (int)(ag_st.v_press[first] * 100.0f + 0.5f);
    else if (!strcmp(what, "vslide"))
        *got = first < 0 ? -1 : (int)(ag_st.v_slide[first] * 100.0f);
    else if (!strcmp(what, "vpitch"))                /* in tenths of a semitone */
        *got = first < 0 ? -1 : (int)(ag_st.v_pitch[first] * 10.0f + 0.5f);
    else if (!strcmp(what, "sel"))
        *got = agp_st.sel;
    else if (!strcmp(what, "page"))
        *got = gw_ui.page;
    else if (!strcmp(what, "kpage"))
        *got = gw_set.kpage;
    else if (!strcmp(what, "row"))
        *got = gw_ui.row;
    else if (!strncmp(what, "sound", 5))
        *got = gw_set.tr[i].sound;
    else if (!strncmp(what, "level", 5))
        *got = gw_set.tr[i].level;
    else if (!strncmp(what, "pan", 3))
        *got = gw_set.tr[i].pan;
    else if (!strncmp(what, "toct", 4))              /* the track's octave */
        *got = gw_set.tr[i].oct;
    else if (!strncmp(what, "mute", 4))
        *got = gw_set.tr[i].mute;
    else if (!strncmp(what, "maca", 4))              /* the track's macros, 1 2 3 */
        *got = gw_set.tr[i].m[0];
    else if (!strncmp(what, "macb", 4))
        *got = gw_set.tr[i].m[1];
    else if (!strncmp(what, "macc", 4))
        *got = gw_set.tr[i].m[2];
    else if (!strcmp(what, "space"))
        *got = gw_set.space;
    else if (!strcmp(what, "tempo"))
        *got = gw_set.tempo;
    else if (!strcmp(what, "key"))
        *got = gw_set.key;
    else if (!strcmp(what, "scale"))
        *got = gw_set.scale;
    else if (!strcmp(what, "feel"))
        *got = gw_set.feel;
    else if (!strcmp(what, "pad_notes"))
        *got = gw_set.pad_notes;
    else if (!strcmp(what, "grid_oct"))
        *got = gw_set.grid_oct;
    else if (!strcmp(what, "octave"))
        *got = gw_set.octave;
    else if (!strcmp(what, "mpe"))
        *got = gw_set.mpe;
    else if (!strcmp(what, "ble_off"))
        *got = gw_set.ble_off;
    else if (!strcmp(what, "usb_host"))
        *got = gw_set.usb_host;
    else if (!strcmp(what, "hunting"))
        *got = gw_ui.hunt_until != 0u;
    else if (!strcmp(what, "padname"))
        *got = gw_set.pad_name[0] != 0;
    else if (!strcmp(what, "dirty"))
        *got = gw_dirty;
    else if (!strcmp(what, "voices"))
        *got = ag_st.voices;
    else if (!strcmp(what, "limit"))
        *got = ag_voice_limit;
    else if (!strcmp(what, "two"))
        *got = gw_two;
    else if (!strcmp(what, "speaker"))               /* nothing in the jack: one channel out */
        *got = gw_speaker;
    else if (!strcmp(what, "spkvoice"))              /* the engine voices the mix for the built-in speaker */
        *got = ag_prm.speaker;
    else if (!strcmp(what, "demo"))                  /* PLAY's phrase plays */
        *got = agp_st.demo;
    else if (!strcmp(what, "sustain"))
        *got = agp_st.sustain;
    else if (!strcmp(what, "fingers"))
        *got = agp_st.fingers;
    else if (!strcmp(what, "notes_n"))
        *got = (int)agp_st.notes_n;
    else if (!strcmp(what, "midi_n"))
        *got = (int)agp_st.midi_n;
    else if (!strcmp(what, "surf_n"))
        *got = (int)agp_st.surf_n;
    else if (!strcmp(what, "bend"))
        *got = agp_st.bend_st;
    else if (!strcmp(what, "grid_n"))                /* pads a side the selected track is laid out on */
        *got = agp_grid_n();
    else if (!strcmp(what, "pad_to"))               /* the pad's way in: 8 Bluetooth, 1 USB, 0 none */
        *got = (int)gw_pad_to;
    else if (!strcmp(what, "pad_set"))              /* set up by AFTERGLOW: its channels all fingers */
        *got = (int)gw_pad_set;
    else if (!strcmp(what, "pad_answers"))
        *got = apad.answers;
    else if (!strcmp(what, "pad_sent"))             /* SysEx messages sent to the pad */
        *got = (int)apad.sent_n;
    else if (!strcmp(what, "stick_state"))          /* (0.10) the USB stick's page: GW_ST_* (0 off .. 4 list, 5 making) */
        *got = gw_st.st;
    else if (!strcmp(what, "stick_files"))          /* library files read */
        *got = gw_st.nf;
    else if (!strcmp(what, "stick_sounds"))         /* their sounds listed */
        *got = gw_st.nr;
    else if (!strcmp(what, "stick_picks"))
        *got = gw_st.np;
    else if (!strcmp(what, "stick_fit"))            /* the bank's bytes as fitted (0: too big) */
        *got = (int)gw_st.fit;
    else if (!strcmp(what, "stick_beside"))         /* fitted beside the loops kept */
        *got = gw_st.beside;
    else if (!strcmp(what, "stick_rc"))             /* plat_sd_start's last answer (0: the stick's files read) */
        *got = gw_st.rc;
    else if (!strcmp(what, "stick_row"))
        *got = gw_st.row;
    else if (!strncmp(what, "stick_step", 10)) {    /* a pick's step (stick_stepN: pick N, from 0; -1: no such pick) */
        int k = atoi(what + 10);
        *got = k >= 0 && k < gw_st.np ? gw_st.pk[k].step : -1;
    }
    else if (!strcmp(what, "pad_kind"))             /* (0.10) 0 asking, 1 a Lightpad, 2 another device (left alone) */
        *got = apad.kind;
    else if (!strcmp(what, "pad_heard"))
        *got = (int)apad.heard_n;
    else if (!strcmp(what, "pad_side"))
        *got = (int)apad.side_n;
    else if (!strcmp(what, "pad_done"))             /* every setting sent once since the link */
        *got = apad.set_done;
    else if (!strcmp(what, "pad_mpe"))
        *got = apad.got[APAD_MPE];
    else if (!strcmp(what, "pad_link"))
        *got = agp_set.pad_link;
    else if (!strcmp(what, "grid_state"))           /* AFTERGLOW GRID on the pad: AGRID_* (5 = on) */
        *got = agrid.state;
    else if (!strcmp(what, "grid_version"))         /* its version, as it answered */
        *got = agrid.version;
    else if (!strcmp(what, "grid_events"))          /* program events sent to it */
        *got = (int)agrid.events;
    else if (!strcmp(what, "pad_scr"))              /* (0.5) the pad's screen: 0 PLAY, 1 CHORDS .. 4 TRACKS */
        *got = gw_ps.scr;
    else if (!strcmp(what, "pad_menu"))             /* the five screen pads are up */
        *got = gw_ps.menu;
    else if (!strcmp(what, "pad_pick"))             /* the one a finger is on (-1: none) */
        *got = gw_ps.pick;
    else if (!strcmp(what, "pad_mode"))             /* what the pad was told: 1 a screen of ours, 2 chord columns, 0 play,
                                                       -1 not known */
        *got = gw_ps.mode;
    else if (!strcmp(what, "pad_strings"))          /* (0.6) CHORDS: the strip's strings */
        *got = gw_ps.lay == 2 ? (int)gw_ps.w[8] : -1;
    else if (!strncmp(what, "lanesteps", 9))         /* (0.7) ARP: lane N's steps, hits, colour, step length as painted */
        *got = gw_ps.lay == 3 ? (int)(gw_ps.w[clamp(atoi(what + 9), 0, 2) * 4] >> 24 & 31u) : -1;
    else if (!strncmp(what, "lanek", 5)) {           /* (laneperiodN 0: no playhead) */
        uint32_t b = gw_ps.lay == 3 ? gw_ps.w[clamp(atoi(what + 5), 0, 2) * 4 + 1] : 0u;
        for (*got = 0; b; b &= b - 1u)
            ++*got;
    } else if (!strncmp(what, "lanergb", 7))
        *got = gw_ps.lay == 3 ? (int)(gw_ps.w[clamp(atoi(what + 7), 0, 2) * 4] & 0xFFFFFFu) : -1;
    else if (!strncmp(what, "laneperiod", 10))
        *got = gw_ps.lay == 3 ? (int)gw_ps.w[clamp(atoi(what + 10), 0, 2) * 4 + 2] : -1;
    else if (!strncmp(what, "lanebits", 8))          /* its hits, as a number (bit i: step i) */
        *got = gw_ps.lay == 3 ? (int)gw_ps.w[clamp(atoi(what + 8), 0, 2) * 4 + 1] : -1;
    else if (!strncmp(what, "laneturn", 8))          /* the selected track's layer N: turned, hits added, muted (a bit each) */
        *got = gw_set.ln[agp_st.sel & 3].turn[clamp(atoi(what + 8), 0, 2)];
    else if (!strncmp(what, "lanehits", 8))
        *got = gw_set.ln[agp_st.sel & 3].hits[clamp(atoi(what + 8), 0, 2)];
    else if (!strcmp(what, "lanemute"))
        *got = gw_set.ln[agp_st.sel & 3].mute;
    else if (!strcmp(what, "chm"))                  /* the last chord's notes (bass apart) */
        *got = agp_st.ch_m;
    else if (!strncmp(what, "padlook", 7))          /* padlookN, padrgbN: pad N's look and colour on a screen of ours */
        *got = gw_ps.w[clamp(atoi(what + 7), 0, 24)] & AGRID_OWN ? (int)(gw_ps.w[clamp(atoi(what + 7), 0, 24)] >> 24 & 7u) : -1;
    else if (!strncmp(what, "padrgb", 6))           /* (-1: not ours: dark) */
        *got = gw_ps.w[clamp(atoi(what + 6), 0, 24)] & AGRID_OWN ? (int)(gw_ps.w[clamp(atoi(what + 6), 0, 24)] & 0xFFFFFFu) : -1;
    else if (!strcmp(what, "bank_sounds"))           /* the sample bank's sounds playable now */
        *got = ag_bank_sounds();
    else if (!strcmp(what, "bank_total"))            /* its bytes */
        *got = ag_bank_sounds() ? (int)gw_bk_h.total : 0;
    else if (!strcmp(what, "bank_writing"))
        *got = gw_bk.writing;
    else if (!strcmp(what, "smp_live"))              /* voices playing its samples */
        *got = ag_smp_voices();
    else if (!strncmp(what, "fx", 2) && what[2]) {   /* the FX slots, 0..6: fxkind fxx fxy fxz fxlat fxon fxtail */
        int s = what[strlen(what) - 1] - '0';
        if (s < 0 || s >= AG_FX_SLOTS)
            s = 0;
        if (!strcmp(what, "fxcur"))                  /* the slot the FX page's knobs edit */
            *got = gw_ui.fx_cur;
        else if (!strcmp(what, "fxbusy"))            /* the effects' processors running (a bit each) */
            *got = ag_st.fx_busy;
        else if (!strncmp(what, "fxkind", 6))
            *got = gw_set.fx[s][0];
        else if (!strncmp(what, "fxx", 3))
            *got = gw_set.fx[s][1];
        else if (!strncmp(what, "fxy", 3))
            *got = gw_set.fx[s][2];
        else if (!strncmp(what, "fxz", 3))
            *got = gw_set.fx[s][3];
        else if (!strncmp(what, "fxlat", 5))
            *got = (int)(gw_ui.fx_lat >> s & 1u);
        else if (!strncmp(what, "fxpress", 7))      /* (0.8) a pad finger's pressure on it, in hundredths */
            *got = (int)(ag_prm.fx[s].press * 100.0f + 0.5f);
        else if (!strncmp(what, "fxon", 4))          /* its effect open, in hundredths */
            *got = (int)(ag_st.fx_lvl[s] * 100.0f + 0.5f);
        else if (!strncmp(what, "fxtail", 6))
            *got = (int)(ag_st.fx_tail[s] * 100.0f + 0.5f);
        else
            return 0;
    }
    else if (!strcmp(what, "kept")) {                /* (0.9) the bytes of the loops kept (-1: none) */
        const gw_kp_head *h = gw_kp_now();
        *got = h ? (int)h->len : -1;
    } else if (!strcmp(what, "keepsame")) {          /* the loops now are byte for byte the copy kept (1) */
        static uint8_t a[GW_KP_SECS * GW_KP_USE], b[GW_KP_SECS * GW_KP_USE];
        const gw_kp_head *h = gw_kp_now();
        uint32_t lk = plat_lock();
        int n = agp_keep_save(a, (int)sizeof a);
        plat_unlock(lk);
        *got = h && n > 0 && (uint32_t)n == h->len && !gw_kp_get(0, 0, b, h->len) && !memcmp(a, b, h->len);
    } else if (!strcmp(what, "keeprc"))              /* the last keep's result (GW_KP_*; -1: none since the start) */
        *got = gw_kp.last;
    else if (!strcmp(what, "keepsecs")) {            /* the sectors the copy kept takes (0: none) */
        const gw_kp_head *h = gw_kp_now();
        *got = h ? (int)h->secs : 0;
    } else if (!strcmp(what, "keeproom"))            /* the sectors the loops may have (the sample bank's leave) */
        *got = (int)gw_kp_room();
    else if (!strcmp(what, "back"))                  /* the loops kept came back at power-on */
        *got = gw_kp.back;
    else if (!strcmp(what, "chn"))                   /* chords played */
        *got = (int)agp_st.ch_n;
    else if (!strcmp(what, "chroot"))                /* the last chord's root note (-1: none) */
        *got = agp_st.ch_root;
    else if (!strcmp(what, "chdeg"))                 /* the key's degree it stood on (-1: none) */
        *got = agp_st.ch_deg;
    else if (!strcmp(what, "arpn"))                  /* notes the arps played */
        *got = (int)agp_st.arp_n;
    else if (!strcmp(what, "arprun"))                /* the arps playing (a bit a track) */
        *got = (int)agp_st.arp_run;
    else if (!strncmp(what, "arpheld", 7))           /* the notes track N's arp holds */
        *got = agp_st.arp_held[i];
    else if (!strncmp(what, "chon", 4))              /* a track's chords and arp settings: chonN chtypeN chcplxN */
        *got = gw_set.md[i].ch_on;                   /* chstrumN chbassN chinvN arponN arppreN arppatN arpdensN */
    else if (!strncmp(what, "chtype", 6))            /* arpoctN arplatN */
        *got = gw_set.md[i].ch_type;
    else if (!strncmp(what, "chcplx", 6))
        *got = gw_set.md[i].ch_cplx;
    else if (!strncmp(what, "chstrum", 7))
        *got = gw_set.md[i].ch_strum;
    else if (!strncmp(what, "chbass", 6))
        *got = gw_set.md[i].ch_bass;
    else if (!strncmp(what, "chinv", 5))
        *got = gw_set.md[i].ch_inv;
    else if (!strncmp(what, "arpon", 5))
        *got = gw_set.md[i].arp_on;
    else if (!strncmp(what, "arppre", 6))
        *got = gw_set.md[i].arp_preset;
    else if (!strncmp(what, "arppat", 6))
        *got = gw_set.md[i].arp_pat;
    else if (!strncmp(what, "arpdens", 7))
        *got = gw_set.md[i].arp_dens;
    else if (!strncmp(what, "arpoct", 6))
        *got = gw_set.md[i].arp_oct;
    else if (!strncmp(what, "arplat", 6))
        *got = gw_set.md[i].arp_latch;
    else if (!strcmp(what, "click"))                 /* (0.4) the loops: CLICK (AGL_CLICK_*) */
        *got = gw_set.click;
    else if (!strcmp(what, "tprun"))                 /* the loops' clock runs */
        *got = agp_st.tp_run;
    else if (!strcmp(what, "tpcount"))               /* the count-in's beats to go */
        *got = agp_st.tp_count;
    else if (!strcmp(what, "tpbar"))
        *got = agp_st.tp_bar;
    else if (!strcmp(what, "lprec"))                 /* the track being laid (-1: none) */
        *got = agp_st.lp_rec;
    else if (!strcmp(what, "lptarget"))              /* the bar its first take closes on (0: open) */
        *got = agp_st.lp_target;
    else if (!strcmp(what, "lpmem"))                 /* loop memory used, % */
        *got = agp_st.lp_mem;
    else if (!strcmp(what, "lpany"))
        *got = agp_st.lp_any;
    else if (!strcmp(what, "lpnotes"))               /* notes the loops started */
        *got = (int)agp_st.lp_notes;
    else if (!strcmp(what, "recled"))                /* REC's light (the count-in blinks it) */
        *got = (int)(gw_ui.leds >> B_REC & 1u);
    else if (!strcmp(what, "playgreen"))             /* PLAY's green light, bright */
        *got = (gw_ui.leds & LED_PLAY_GREEN) != 0u;
    else if (!strncmp(what, "lpst", 4))              /* track N's loop: AGL_* */
        *got = agp_st.lp_st[i];
    else if (!strncmp(what, "lpbars", 6))
        *got = agp_st.lp_bars[i];
    else if (!strncmp(what, "lplayers", 8))
        *got = agp_st.lp_layers[i];
    else if (!strcmp(what, "cuts"))                  /* canvases asked taller than the canvas is (gfx.c): none */
        *got = (int)cv_cuts;
    else
        return 0;
    return 1;
}

/* (0.5) the pad's program, from a script: the simulator's pad can't run it, so these say what it would.
 *   grid on [V]                  AFTERGLOW GRID loaded, answering as version V (4), every packet ACKed
 *   grid side down|up            its side button
 *   grid touch KIND ID X Y Z     a touch on a screen of ours: kind 1 down, 2 moved, 3 up; x, y 0..2000 from the top
 *                                left; z 0..1000 */
int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d)
{
    uint32_t now = plat_ms();
    (void)c;
    (void)d;
    if (strcmp(cmd, "grid"))
        return 0;
    if (!strcmp(a, "on"))
        agrid_host_on(b[0] ? atoi(b) : AGRID_LANES, now);
    else if (!strcmp(a, "side"))
        agrid_hook(strcmp(b, "up") ? 0x20 : 0x21, 0, 0, 0, now);
    else if (!strcmp(a, "touch")) {
        int k = 0, id = 0, x = 0, y = 0, z = 0;
        if (sscanf(plat_host_line, "%*s %*s %d %d %d %d %d", &k, &id, &x, &y, &z) != 5)
            return 0;
        agrid_hook(0x28, 0x544F5500u | (uint32_t)(k & 255), (uint32_t)(id & 255) | (uint32_t)x << 8 | (uint32_t)y << 20, (uint32_t)z, now);
    } else
        return 0;
    return 1;
}
#endif
