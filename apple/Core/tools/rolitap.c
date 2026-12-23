/* GlowCore's tools – real instruments from a Windows PC: a look that changes nothing, and a run of the drivers.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * The drivers in glow_roli.c are tested against pretend instruments. This puts the same code (glow_sx, glow_keys,
 * glow_pad, an engine of GlowCore's behind them, the loop of apple/Kit/GlowMIDI.swift) before real ones, wherever a
 * Lightpad and a LUMI keyboard (ROLI Piano M) are plugged into a PC, before there is an app to do it. No sound is made:
 * no note is sent to anything, no audio device is opened (`lights` plays the engine to see what sounds, and throws it away).
 *
 *   rolitap list         the MIDI ports Windows has, and what each would be taken for
 *   rolitap look LOG     listen for two seconds, then ask every Lightpad and LUMI what it is and a LUMI what it has.
 *                        Only questions are sent (requestTopology, requestFactorySync, requestConfig): nothing is set,
 *                        no program is loaded. Another program that has the instruments open hears the answers too.
 *   rolitap play LOG [S] the drivers as the app runs them, for about four times S seconds (S 12 when not given): the
 *                        Lightpad gets AFTERGLOW GRID (into its memory only: let go, it runs its own program again)
 *                        and shows the screen's grid, the LUMI's lights follow the key, the scale and the sound's
 *                        colour; the track changes twice, then the key and the scale. Then every setting written to
 *                        the LUMI is put back as it was found and read back, and both are let go. Close ROLI's own
 *                        programs first: two hosts on one instrument undo each other.
 *   rolitap lights LOG [S]  a LUMI with a light for every key (glow_keys_lights): seven parts of S seconds each (15 when
 *                        not given), each telling what to do and what to look for; the first is the keyboard as it is, to
 *                        hold what it sends against. AFTERGLOW KEYS goes into its memory only and is let go at the end;
 *                        MPE and the bend range are put back as `play` does. What is played is counted (notes, bends,
 *                        pressure, slide) and lights the keys. Still no sound.
 *   rolitap self         the gates below on themselves
 *
 * Every SysEx in and out goes to LOG as hex. LOG holds the instruments' serial numbers: it stays on the PC. What is
 * printed has none.
 *
 * The gates: whatever a driver hands over is read again here before it goes out, and what is not on the list is not
 * sent. A LUMI gets questions and, in `play`, the eleven settings glow_keys keeps; in `lights` also API mode on and off,
 * pings, a program's data and its events (memory, gone when it is let go). A Lightpad gets what the engine's
 * driver sends an FM-1's (API mode on and off, a ping, a question, a setting, its program's data and events). Never,
 * to either: a firmware packet, a factory reset, a block reset, a name, a program saved as the default.
 *
 * Build (cross, from Linux): sh apple/Core/tools/rolitap.sh OUT   (needs x86_64-w64-mingw32-gcc)
 * Tested without Windows or instruments: test/tapsim.c answers the Windows calls made here with pretend instruments
 * (test/run.sh runs every way of the tool so, plain and under the sanitizers). */
#if !defined(_WIN32) && !defined(TAP_PRETEND)
#error "rolitap is for Windows (WinMM); test/tapsim.c runs it anywhere, before pretend instruments"
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#ifdef _WIN32
#include <malloc.h>
#endif
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include "rolitap.h"
#include "../glow_roli.c"               /* the drivers themselves, with what they keep to themselves (enc_ask, enc_set) */
#include "ag_play.h"                    /* (only its number for "select a track") */

/* Windows' C library has no aligned_alloc. Nothing asked for with it is freed here (glow_close and glow_sx_free are
   never called: the program ends instead), so that free never meets what _aligned_malloc gave. */
#ifdef _WIN32
void *aligned_alloc(size_t alignment, size_t size) { return _aligned_malloc(size, alignment); }
#endif

/* the engine: one, its two copies with tables of this tool's own (rolitap_copy.c says why) */
extern const glow_engine glow0_table, glow1_table;
const glow_engine *const glow_copies[] = { &glow0_table, &glow1_table };
const int glow_copies_n = 2;

enum { PAD = 1, KEYS = 2 };
static int kind_of(const char *name)                  /* as apple/Kit/GlowMIDI.swift takes a port's name */
{
  char s[64]; int i = 0;
  for (; name[i] && i < 63; i++) s[i] = (char)tolower((unsigned char)name[i]);
  s[i] = 0;
  if (strstr(s, "lightpad")) return PAD;
  if (strstr(s, "lumi") || strstr(s, "piano m")) return KEYS;
  return 0;
}

/* ---- the gates --------------------------------------------------------------------------------------------------- */
static uint32_t bits(const uint8_t *d, int n, int *at, int count)   /* count bits from bit *at, low first, 7 a byte */
{
  uint32_t v = 0;
  for (int i = 0; i < count; i++, (*at)++) {
    const int byte = *at / 7, bit = *at % 7;
    if (i < 32 && byte < n && (d[byte] >> bit & 1)) v |= 1u << i;
  }
  return v;
}
static uint8_t gate_sum(const uint8_t *p, int n)     /* (its own: the gates do not lean on the driver's) */
{
  unsigned c = (unsigned)n;
  for (int i = 0; i < n; i++) c = (c * 3u + p[i]) & 0xFFu;
  return (uint8_t)(c & 0x7Fu);
}
static int framed(const uint8_t *m, int n, const uint8_t **d, int *dn)   /* a host's BLOCKS message, whole */
{
  if (n < 10 || n > 256 || m[0] != 0xF0 || m[1] || m[2] != 0x21 || m[3] != 0x10 || m[4] != 0x77 || (m[5] & 0xC0) || m[n - 1] != 0xF7) return 0;
  *d = m + 6; *dn = n - 8;
  for (int i = 0; i < *dn; i++) if ((*d)[i] & 0x80) return 0;
  return gate_sum(*d, *dn) == m[n - 2];
}
static int nothing_more(const uint8_t *d, int dn, int at) { while (at < dn * 7) if (bits(d, dn, &at, 1)) return 0; return 1; }
/* A LUMI. 1: requestTopology, 2: requestFactorySync, 3: requestConfig; and where sets may go (`play`), 4: setConfig of
   one of the settings glow_keys keeps (a mode's switch for its keys' bend or their pressure: on or off, nothing else).
   0: anything else, which is not sent. */
static int allowed_keys(const uint8_t *m, int n, int sets)
{
  static const uint8_t KEPT[] = { 2, 3, 20, 22, 27, 34, 35, 100, 107, 114, 121 };
  static const uint8_t SWITCH[] = { 102, 103, 109, 110, 116, 117, 123, 124 };
  const uint8_t *d; int dn, at = 0, what = 0;
  if (n > 24 || !framed(m, n, &d, &dn)) return 0;
  const uint32_t type = bits(d, dn, &at, 7);
  if (type == 0x01) { if (bits(d, dn, &at, 9) != 1u || dn != 3) return 0; what = 1; }
  else if (type == 0x10) {
    const uint32_t cmd = bits(d, dn, &at, 4);
    if (cmd == 2u && dn == 2) what = 2;
    else if (cmd == 1u && dn == 8) { if (bits(d, dn, &at, 32)) return 0; bits(d, dn, &at, 8); what = 3; }
    else if (cmd == 0u && dn == 8 && sets) {
      const uint32_t item = bits(d, dn, &at, 8);
      const uint32_t value = bits(d, dn, &at, 32);
      for (unsigned i = 0; i < sizeof KEPT; i++) if (item == KEPT[i]) what = 4;
      for (unsigned i = 0; i < sizeof SWITCH; i++) if (item == SWITCH[i] && value <= 1u) what = 4;
      if (!what) return 0;
    } else return 0;
  } else return 0;
  return nothing_more(d, dn, at) ? what : 0;
}
/* A Lightpad, in `play`. 5: what the engine's driver (app/ag_pad.c, app/ag_grid.c) sends one: API mode on, what are
   you, API mode off, a ping; a setting asked for or set; its program's memory; one of its program's events. */
static int allowed_pad(const uint8_t *m, int n)
{
  const uint8_t *d; int dn, at = 0;
  if (!framed(m, n, &d, &dn)) return 0;
  const uint32_t type = bits(d, dn, &at, 7);
  if (type == 0x02) return dn >= 4 ? 5 : 0;           /* (data to the end of the message: RAM, gone when it is let go) */
  if (type == 0x03) { at += 96; return dn == 15 && nothing_more(d, dn, at) ? 5 : 0; }
  if (type == 0x01) { const uint32_t cmd = bits(d, dn, &at, 9); return cmd <= 3u && dn == 3 && nothing_more(d, dn, at) ? 5 : 0; }
  if (type == 0x10) { const uint32_t cmd = bits(d, dn, &at, 4); at += 40; return cmd <= 1u && dn == 8 && nothing_more(d, dn, at) ? 5 : 0; }
  return 0;
}
/* A LUMI in `lights`: what `play` sends one, and what a program in its memory takes; of the settings, still only ours. */
static int allowed_lights(const uint8_t *m, int n)
{
  const uint8_t *d; int dn, at = 0;
  const int what = allowed_keys(m, n, 1);
  if (what || !framed(m, n, &d, &dn)) return what;
  return bits(d, dn, &at, 7) == 0x10 ? 0 : allowed_pad(m, n) ? 6 : 0;
}
enum { GATE_ASK, GATE_KEYS, GATE_PAD, GATE_LIGHTS };

/* ---- an instrument ----------------------------------------------------------------------------------------------- */
#define BUFS 4
#define BUF 1024
typedef struct {
  char name[64]; int kind;
  HMIDIIN in; HMIDIOUT out; int in_ok, out_ok;
  MIDIHDR hdr[BUFS]; char buf[BUFS][BUF];
  uint8_t part[GLOW_SX_MAX]; int part_n, open;        /* (the port's own thread) */
  volatile LONG shorts, bad, closing;
  volatile LONG on, off, bend, press, slide, chans, low, high;   /* what was played (chans: a bit a channel; low, high: bends) */
  glow_sx *sx; glow_keys *k;
  int state, heard_before, heard, sent, refused, first_type[128], from[64];
  DWORD t_state[8], t_lit;
  int asked, read_at_ask; DWORD t_asked; int answered;
} inst;
static inst g_inst[4]; static int g_n;
static FILE *g_log; static DWORD g_t0;
static glow *volatile g_plays;                        /* `lights`: the engine that gets what is played */

static void byte_in(inst *x, uint8_t b)
{
  if (b >= 0xF8) return;                              /* (the clock and its like may come in the middle of anything) */
  if (b == 0xF0) { x->part[0] = b; x->part_n = 1; x->open = 1; return; }
  if (!x->open) return;
  if (b == 0xF7) {
    uint32_t w[GLOW_SX_MAX / 6 * 2 + 4];
    x->part[x->part_n++] = b; x->open = 0;
    const int n = glow_sx_words(x->part, x->part_n, 0, w, (int)(sizeof w / sizeof w[0]));
    if (!n) InterlockedIncrement(&x->bad);
    for (int i = 0; i + 1 < n; i += 2) glow_sx_ump(x->sx, w[i], w[i + 1]);
    return;
  }
  if (b & 0x80 || x->part_n >= GLOW_SX_MAX - 1) { x->open = 0; InterlockedIncrement(&x->bad); return; }
  x->part[x->part_n++] = b;
}
static void played(inst *x, DWORD v)                  /* (the port's own thread) */
{
  const int st = (int)(v & 0xFF), d1 = (int)(v >> 8 & 0x7F), d2 = (int)(v >> 16 & 0x7F), type = st & 0xF0;
  if (st < 0x80 || st >= 0xF0) return;
  if (type == 0x90 && d2) { InterlockedIncrement(&x->on); InterlockedOr(&x->chans, 1L << (st & 15)); }
  else if (type == 0x80 || type == 0x90) InterlockedIncrement(&x->off);
  else if (type == 0xD0 || type == 0xA0) InterlockedIncrement(&x->press);
  else if (type == 0xB0 && d1 == 74) InterlockedIncrement(&x->slide);
  else if (type == 0xE0) {
    const LONG b = (d2 << 7 | d1) - 8192;
    InterlockedIncrement(&x->bend); if (b < x->low) x->low = b; if (b > x->high) x->high = b;
  }
  glow *g = g_plays;
  if (g) glow_midi_from(g, GLOW_PORT_MIDI, (int)(x - g_inst) + 1, 0, 0, st, d1, d2);
}
static void CALLBACK on_in(HMIDIIN h, UINT msg, DWORD_PTR user, DWORD_PTR p1, DWORD_PTR p2)
{
  inst *x = (inst *)user;
  (void)p2;
  if (msg == MIM_DATA) { InterlockedIncrement(&x->shorts); played(x, (DWORD)p1); return; }
  if (msg != MIM_LONGDATA && msg != MIM_LONGERROR) return;
  MIDIHDR *hd = (MIDIHDR *)p1;
  for (DWORD i = 0; i < hd->dwBytesRecorded; i++) byte_in(x, (uint8_t)hd->lpData[i]);
  if (!x->closing) midiInAddBuffer(h, hd, sizeof *hd);
}
static void hex(const char *way, const inst *x, const uint8_t *m, int n)
{
  if (!g_log) return;
  fprintf(g_log, "%6lu %s %-16s", (unsigned long)(timeGetTime() - g_t0), way, x->name);
  for (int i = 0; i < n; i++) fprintf(g_log, " %02X", m[i]);
  fputc('\n', g_log);
}
static void note(const char *f, ...)                  /* a line of the tool's own in the log */
{
  va_list a;
  if (!g_log) return;
  fprintf(g_log, "%6lu -- ", (unsigned long)(timeGetTime() - g_t0));
  va_start(a, f); vfprintf(g_log, f, a); va_end(a);
  fputc('\n', g_log);
}
static int send(inst *x, const uint8_t *m, int n, int gate)
{
  static const char *WAY[] = { "NOT SENT", "OUT what are you", "OUT what have you", "OUT one setting?", "OUT set", "OUT pad", "OUT lights" };
  const int what = gate == GATE_PAD ? allowed_pad(m, n) : gate == GATE_LIGHTS ? allowed_lights(m, n) : allowed_keys(m, n, gate == GATE_KEYS);
  if (!what) { x->refused++; hex(WAY[0], x, m, n > 0 && n <= GLOW_SX_MAX ? n : 0); return 0; }
  MIDIHDR h; memset(&h, 0, sizeof h);
  uint8_t copy[GLOW_SX_MAX]; memcpy(copy, m, (size_t)n);
  h.lpData = (LPSTR)copy; h.dwBufferLength = (DWORD)n; h.dwBytesRecorded = (DWORD)n;
  if (midiOutPrepareHeader(x->out, &h, sizeof h)) return 0;
  const MMRESULT r = midiOutLongMsg(x->out, &h, sizeof h);
  for (int i = 0; !r && i < 500 && !(h.dwFlags & MHDR_DONE); i++) Sleep(1);
  midiOutUnprepareHeader(x->out, &h, sizeof h);
  if (r) return 0;
  x->sent++; hex(WAY[what], x, m, n);
  return 1;
}
static const char *state_name(int s)
{
  static const char *N[] = { "off", "asking", "reading", "on", "other", "silent" };
  return s >= 0 && s < 6 ? N[s] : "?";
}
static const char *pad_name(int s)
{
  static const char *N[] = { "off", "wait", "api", "load", "hello", "on", "fail" };
  return s >= 0 && s < 7 ? N[s] : "?";
}
static const char *shows_name(int s)
{
  static const char *N[] = { "nothing", "being set up", "lit", "plays with its own lights" };
  return s >= 0 && s < 4 ? N[s] : "?";
}

static int list(void)
{
  const UINT ni = midiInGetNumDevs(), no = midiOutGetNumDevs();
  static const char *K[] = { "-", "a Lightpad", "a LUMI keyboard" };
  for (UINT i = 0; i < ni; i++) { MIDIINCAPSA c; if (!midiInGetDevCapsA(i, &c, sizeof c)) printf("in  %2u \"%s\" %s\n", i, c.szPname, K[kind_of(c.szPname)]); }
  for (UINT i = 0; i < no; i++) { MIDIOUTCAPSA c; if (!midiOutGetDevCapsA(i, &c, sizeof c)) printf("out %2u \"%s\" %s\n", i, c.szPname, K[kind_of(c.szPname)]); }
  return 0;
}

/* every Lightpad and LUMI among the ports, both ways open, a keyboard's driver for each -> how many did not open */
static int open_ports(glow *g)
{
  int problems = 0;
  const UINT ni = midiInGetNumDevs(), no = midiOutGetNumDevs();
  for (UINT i = 0; i < ni && g_n < 4; i++) {
    MIDIINCAPSA c;
    if (midiInGetDevCapsA(i, &c, sizeof c) || !kind_of(c.szPname)) continue;
    inst *x = &g_inst[g_n++];
    memset(x, 0, sizeof *x);
    snprintf(x->name, sizeof x->name, "%s", c.szPname); x->kind = kind_of(c.szPname);
    x->sx = glow_sx_new(); x->k = glow_keys_new(g);
    if (!x->sx || !x->k) { printf("no memory\n"); return 99; }
    MMRESULT r = midiInOpen(&x->in, i, (DWORD_PTR)on_in, (DWORD_PTR)x, CALLBACK_FUNCTION);
    if (r) { printf("\"%s\": its way in does not open (%u)%s\n", x->name, r, r == MMSYSERR_ALLOCATED ? ": another program holds it" : ""); problems++; continue; }
    x->in_ok = 1;
    for (int b = 0; b < BUFS; b++) {
      x->hdr[b].lpData = x->buf[b]; x->hdr[b].dwBufferLength = BUF;
      midiInPrepareHeader(x->in, &x->hdr[b], sizeof x->hdr[b]); midiInAddBuffer(x->in, &x->hdr[b], sizeof x->hdr[b]);
    }
    midiInStart(x->in);
    for (UINT o = 0; o < no; o++) {
      MIDIOUTCAPSA oc;
      if (midiOutGetDevCapsA(o, &oc, sizeof oc) || strcmp(oc.szPname, x->name)) continue;
      r = midiOutOpen(&x->out, o, 0, 0, CALLBACK_NULL);
      if (r) { printf("\"%s\": its way out does not open (%u)%s\n", x->name, r, r == MMSYSERR_ALLOCATED ? ": another program holds it" : ""); problems++; }
      else x->out_ok = 1;
      break;
    }
    if (x->in_ok && !x->out_ok && !problems) { printf("\"%s\": no way out of that name\n", x->name); problems++; }
  }
  if (!g_n) printf("no Lightpad and no LUMI keyboard among the MIDI ports\n");
  return problems;
}
static void close_ports(void)
{
  for (int i = 0; i < g_n; i++) {
    inst *x = &g_inst[i];
    if (x->in_ok) {
      x->closing = 1;
      midiInStop(x->in); midiInReset(x->in);
      for (int b = 0; b < BUFS; b++) midiInUnprepareHeader(x->in, &x->hdr[b], sizeof x->hdr[b]);
      midiInClose(x->in);
    }
    if (x->out_ok) midiOutClose(x->out);              /* (never midiOutReset: that would send every note off) */
  }
}
/* the next whole SysEx an instrument sent, logged and counted -> its length, 0: none */
static int take(inst *x, uint8_t *m, int cap, int before)
{
  const int len = glow_sx_take(x->sx, m, cap);
  if (len <= 0) return 0;
  hex("IN ", x, m, len);
  if (before) x->heard_before++; else x->heard++;
  if (len >= 13) { int at = 32; x->first_type[bits(m + 6, len - 8, &at, 7) & 127]++; x->from[m[5] & 0x3F]++; }
  return len;
}
static void say_heard(const inst *x, const char *before)
{
  printf("  %s: %d SysEx; after: %d; notes and the like: %ld; badly framed: %ld; lost: %u\n", before,
         x->heard_before, x->heard, (long)x->shorts, (long)x->bad, (unsigned)glow_sx_lost(x->sx));
  printf("  first message of a SysEx, by ROLI's number:");
  for (int t = 0; t < 128; t++) if (x->first_type[t]) printf(" 0x%02X x%d", t, x->first_type[t]);
  printf("\n  from block number:");
  for (int t = 0; t < 64; t++) if (x->from[t]) printf(" %d x%d", t, x->from[t]);
  printf("\n");
}
static void say_serial(const glow_keys *k)
{
  const char *s = glow_keys_serial(k);
  int readable = 0; for (int c = 0; s[c]; c++) if (s[c] != '?') readable++;
  printf("  serial: \"%.3s\" and %d more (%d readable), number among the blocks %d, battery %d, charging %d, firmware \"%s\"\n",
         s, (int)strlen(s) > 3 ? (int)strlen(s) - 3 : 0, readable, glow_keys_info(k, GLOW_KEYS_INDEX), glow_keys_info(k, GLOW_KEYS_BATTERY),
         glow_keys_info(k, GLOW_KEYS_CHARGING), glow_keys_version(k));
}
static const int ITEM[] = { GLOW_LUMI_MIDI_MODE, GLOW_LUMI_BEND, GLOW_LUMI_MODE, GLOW_LUMI_SCALE, GLOW_LUMI_KEY, GLOW_LUMI_COLOUR, GLOW_LUMI_ROOT_COLOUR,
                            GLOW_LUMI_SCHEME, GLOW_LUMI_SCHEME + 7, GLOW_LUMI_SCHEME + 14, GLOW_LUMI_SCHEME + 21,
                            GLOW_LUMI_BENDS, GLOW_LUMI_BENDS + 7, GLOW_LUMI_BENDS + 14, GLOW_LUMI_BENDS + 21,
                            GLOW_LUMI_PRESS, GLOW_LUMI_PRESS + 7, GLOW_LUMI_PRESS + 14, GLOW_LUMI_PRESS + 21 };
static const char *NAME[] = { "MIDI mode", "bend", "mode", "scale", "key", "colour", "root colour", "scheme 1", "scheme 2", "scheme 3", "scheme 4",
                              "key bend 1", "key bend 2", "key bend 3", "key bend 4", "pressure 1", "pressure 2", "pressure 3", "pressure 4" };
#define ITEMS 19
static void say_value(const char *name, int j, int32_t v)
{
  if (v == GLOW_KEYS_UNKNOWN) printf("    %-12s not told\n", name);
  else if (j == 5 || j == 6) printf("    %-12s 0x%08X\n", name, (unsigned)v);
  else printf("    %-12s %d\n", name, (int)v);
}
static void say_found(const glow_keys *k)
{
  for (int j = 0; j < ITEMS; j++) say_value(NAME[j], j, glow_keys_found(k, ITEM[j]));
  say_value("brightness", 0, glow_keys_has(k, GLOW_LUMI_BRIGHTNESS));
}

/* ---- look: questions only ------------------------------------------------------------------------------------------ */
static int look(const char *log)
{
  const glow_config cfg = { 48000.0f, 0, 0 };
  glow *g = glow_open(&cfg);
  if (!g) { printf("no engine\n"); return 2; }
  g_log = fopen(log, "w");
  if (!g_log) { printf("cannot write %s\n", log); return 2; }
  timeBeginPeriod(1);
  g_t0 = timeGetTime();
  int problems = open_ports(g), attached = 0;
  for (;;) {
    const DWORD ms = timeGetTime() - g_t0;
    if (!attached && ms >= 2000u) {
      attached = 1;
      for (int i = 0; i < g_n; i++) if (g_inst[i].in_ok && g_inst[i].out_ok) { glow_keys_attach(g_inst[i].k, ms); g_inst[i].state = GLOW_KEYS_ASKING; g_inst[i].t_state[GLOW_KEYS_ASKING] = ms; }
    }
    int busy = !attached;
    for (int i = 0; i < g_n; i++) {
      inst *x = &g_inst[i];
      uint8_t m[GLOW_SX_MAX]; int len;
      if (!x->in_ok) continue;
      while ((len = take(x, m, (int)sizeof m, !attached)) > 0) if (attached && x->out_ok) glow_keys_rx(x->k, m, len, ms);
      if (!attached || !x->out_ok) continue;
      for (int s = 0; s < 8; s++) {                   /* (glow_keys_tick is never called: the driver wants nothing set) */
        uint8_t out[32];
        const int on = glow_keys_next(x->k, ms, out, (int)sizeof out);
        if (on <= 0) break;
        send(x, out, on, GATE_ASK);
      }
      const int st = glow_keys_state(x->k);
      if (st != x->state) { x->state = st; if (st >= 0 && st < 8) x->t_state[st] = ms; }
      if (st == GLOW_KEYS_ASKING || st == GLOW_KEYS_READING) busy = 1;
    }
    if (!busy || ms > 30000u) break;
    Sleep(10);
  }
  for (int i = 0; i < g_n; i++) {
    inst *x = &g_inst[i];
    const glow_keys *k = x->k;
    printf("\"%s\": taken for %s\n", x->name, x->kind == PAD ? "a Lightpad" : "a LUMI keyboard");
    if (!x->in_ok) continue;
    say_heard(x, "before anything was asked (2 s)");
    if (!x->out_ok) continue;
    printf("  our reader: %s", state_name(x->state));
    for (int s = GLOW_KEYS_READING; s <= GLOW_KEYS_SILENT; s++) if (x->t_state[s]) printf(", %s %lu ms after asking began", state_name(s), (unsigned long)(x->t_state[s] - x->t_state[GLOW_KEYS_ASKING]));
    printf("; sent %d, not sent %d\n", x->sent, x->refused);
    say_serial(k);
    if (x->state != GLOW_KEYS_ON) continue;
    printf("  settings it told that we keep: %d; written to it: %d\n", glow_keys_info(k, GLOW_KEYS_READ), glow_keys_info(k, GLOW_KEYS_WRITTEN));
    say_found(k);
    if (x->refused || glow_keys_info(k, GLOW_KEYS_WRITTEN)) problems++;
  }
  close_ports();
  timeEndPeriod(1);
  fclose(g_log);
  return problems ? 1 : 0;
}

/* ---- play: the drivers as the app runs them ---------------------------------------------------------------------- */
typedef struct { int item, j; int32_t want, got; int told; } back_t;
static back_t g_back[ITEMS]; static int g_back_n;
/* a setting a device told (ROLI's updateConfig or setConfig) -> 1. What may stand before it in the packet is read past
   by its size in ROLI's protocol: a packet acknowledged, ROLI's own word of a finger or of a button, a program's event */
static int told_setting(const uint8_t *m, int n, int *item, int32_t *v)
{
  if (n < 13 || !(m[5] & 0x40)) return 0;
  const uint8_t *d = m + 6; const int dn = n - 8; int at = 32;
  while (dn * 7 - at >= 7) {
    const uint32_t t = bits(d, dn, &at, 7);
    if (t == 0x02) { at += 10; continue; }
    if (t >= 0x10u && t <= 0x15u) { at += t >= 0x13u ? 66 : 42; continue; }
    if (t == 0x20u || t == 0x21u) { at += 17; continue; }
    if (t == 0x28u) { at += 96; continue; }
    if (t != 0x18) return 0;
    const uint32_t cmd = bits(d, dn, &at, 4);
    if (cmd == 0u || cmd == 4u) { *item = (int)bits(d, dn, &at, 8); *v = (int32_t)bits(d, dn, &at, 32); return 1; }
    if (cmd != 7u && cmd != 9u) return 0;
  }
  return 0;
}
/* for so long: everything the instruments send goes to the log; what `watch` tells of its settings is kept */
static void pump(int ms, inst *watch)
{
  const DWORD t0 = timeGetTime();
  do {
    for (int i = 0; i < g_n; i++) {
      inst *x = &g_inst[i];
      uint8_t m[GLOW_SX_MAX]; int len, item; int32_t v;
      if (!x->in_ok) continue;
      while ((len = take(x, m, (int)sizeof m, 0)) > 0)
        if (x == watch && told_setting(m, len, &item, &v))
          for (int b = 0; b < g_back_n; b++) if (g_back[b].item == item) { g_back[b].got = v; g_back[b].told = 1; }
    }
    Sleep(5);
  } while (timeGetTime() - t0 < (DWORD)ms);
}
/* A LUMI keeps what it is given: every setting the driver changed goes back as it was found, and is read back.
   -> how many did not come back as they were */
static int put_back(inst *x)
{
  glow_keys *k = x->k;
  const int index = glow_keys_info(k, GLOW_KEYS_INDEX);
  uint8_t out[32];
  g_back_n = 0;
  for (int j = 0; j < ITEMS; j++) {
    const int32_t was = glow_keys_found(k, ITEM[j]), is = glow_keys_has(k, ITEM[j]);
    if (was == GLOW_KEYS_UNKNOWN || is == was) continue;
    g_back[g_back_n].item = ITEM[j]; g_back[g_back_n].j = j; g_back[g_back_n].want = was; g_back[g_back_n].got = 0; g_back[g_back_n].told = 0;
    g_back_n++;
  }
  const int written = glow_keys_info(k, GLOW_KEYS_WRITTEN);
  glow_keys_detach(k, timeGetTime() - g_t0);          /* (the driver is through: nothing more comes from it) */
  note("putting back %d settings", g_back_n);
  if (index < 0) { printf("  it never said which block it is: nothing to put back\n"); return 0; }
  for (int b = 0; b < g_back_n; b++) { send(x, out, enc_set(index, g_back[b].item, g_back[b].want, out), GATE_KEYS); pump(60, x); }
  pump(300, x);
  for (int b = 0; b < g_back_n; b++) { g_back[b].told = 0; send(x, out, enc_ask(index, g_back[b].item, out), GATE_KEYS); pump(60, x); }
  pump(700, x);
  int wrong = 0;
  printf("  the driver wrote %d settings in all; %d differed from what was found at the end and were put back:\n", written, g_back_n);
  for (int b = 0; b < g_back_n; b++) {
    const int ok = g_back[b].told && g_back[b].got == g_back[b].want;
    if (!ok) wrong++;
    if (g_back[b].j == 5 || g_back[b].j == 6) printf("    %-12s 0x%08X %s\n", NAME[g_back[b].j], (unsigned)g_back[b].want, ok ? "read back" : g_back[b].told ? "READ BACK AS SOMETHING ELSE" : "NOT READ BACK");
    else printf("    %-12s %d %s\n", NAME[g_back[b].j], (int)g_back[b].want, ok ? "read back" : g_back[b].told ? "READ BACK AS SOMETHING ELSE" : "NOT READ BACK");
  }
  return wrong;
}

static int play(const char *log, int hold)
{
  enum { LISTEN, LINK, HOLD0, HOLD1, HOLD2, HOLD3, OVER };
  static const char *STAGE[] = { "", "linked", "track 1", "track 2", "track 3", "track 1 again, key D, MAJOR", "" };
  const glow_config cfg = { 48000.0f, 0, 0 };
  glow *g = glow_open(&cfg);
  if (!g) { printf("no engine\n"); return 2; }
  const glow_names *q = glow_names_of(g);
  g_log = fopen(log, "w");
  if (!g_log) { printf("cannot write %s\n", log); return 2; }
  timeBeginPeriod(1);
  g_t0 = timeGetTime();
  int problems = open_ports(g);
  inst *px = 0;
  for (int i = 0; i < g_n; i++) if (g_inst[i].kind == PAD && g_inst[i].in_ok && g_inst[i].out_ok && !px) px = &g_inst[i];
  glow_pad *pad = px ? glow_pad_new(g) : 0;
  int stage = LISTEN, view = 0, sides = 0, pad_state = GLOW_PAD_OFF;
  DWORD t_stage = 0, t_link = 0, t_pad[8] = { 0 };
  glow_view(g, 0);
  for (;;) {
    const DWORD ms = timeGetTime() - g_t0;
    if (stage == LISTEN && ms >= 1000u) {
      stage = LINK; t_stage = ms; t_link = ms;
      if (pad) glow_pad_attach(pad, ms);
      for (int i = 0; i < g_n; i++) {
        inst *x = &g_inst[i];
        if (x->kind == KEYS && x->in_ok && x->out_ok) { glow_keys_attach(x->k, ms); x->state = GLOW_KEYS_ASKING; x->t_state[GLOW_KEYS_ASKING] = ms; }
      }
    }
    for (int i = 0; i < g_n; i++) {                   /* what they sent (GlowMIDI.swift's tick, in its order) */
      inst *x = &g_inst[i];
      uint8_t m[GLOW_SX_MAX]; int len;
      if (!x->in_ok) continue;
      while ((len = take(x, m, (int)sizeof m, stage == LISTEN)) > 0) {
        if (stage == LISTEN) continue;
        if (x == px) glow_pad_rx(pad, m, len, ms);
        else if (x->kind == KEYS && x->out_ok) glow_keys_rx(x->k, m, len, ms);
      }
    }
    if (stage != LISTEN) {
      if (pad) {
        for (int s = 0; s < 8; s++) {
          uint8_t out[GLOW_SX_MAX];
          const int on = glow_pad_next(pad, ms, out, (int)sizeof out);
          if (on <= 0) break;
          send(px, out, on, GATE_PAD);
        }
        const int flags = glow_pad_tick(pad, ms, 4);
        if (flags & GLOW_PAD_SIDE) { sides++; view = (view + 1) % 4; glow_view(g, view); note("the side button: track %d", view + 1); }
        const int st = glow_pad_state(pad);
        if (st != pad_state) { pad_state = st; if (st >= 0 && st < 8 && !t_pad[st]) t_pad[st] = ms; note("the pad: %s", pad_name(st)); }
      }
      for (int i = 0; i < g_n; i++) {
        inst *x = &g_inst[i];
        if (x->kind != KEYS || !x->in_ok || !x->out_ok) continue;
        for (int s = 0; s < 8; s++) {
          uint8_t out[32];
          const int on = glow_keys_next(x->k, ms, out, (int)sizeof out);
          if (on <= 0) break;
          send(x, out, on, GATE_KEYS);
        }
        glow_keys_tick(x->k, ms);
        const int st = glow_keys_state(x->k);
        if (st != x->state) {
          x->state = st; if (st >= 0 && st < 8) x->t_state[st] = ms;
          note("the keys: %s", state_name(st));
          if (st == GLOW_KEYS_ON)                     /* (so that a run that ends badly still says what to put back) */
            for (int j = 0; j < ITEMS; j++) note("found: setting %d = %ld", ITEM[j], (long)glow_keys_found(x->k, ITEM[j]));
        }
        if (!x->t_lit && glow_keys_shows(x->k) == GLOW_SHOWS_LIT) x->t_lit = ms;
      }
    }
    int next = 0;
    if (stage == LINK) {
      next = 1;
      if (pad && pad_state != GLOW_PAD_ON && pad_state != GLOW_PAD_FAIL) next = 0;
      for (int i = 0; i < g_n; i++) {
        inst *x = &g_inst[i];
        if (x->kind != KEYS || !x->in_ok || !x->out_ok) continue;
        const int st = glow_keys_state(x->k);
        if (st == GLOW_KEYS_ASKING || st == GLOW_KEYS_READING || (st == GLOW_KEYS_ON && glow_keys_shows(x->k) != GLOW_SHOWS_LIT)) next = 0;
      }
      if (ms - t_stage > 40000u) next = 1;
    } else if (stage >= HOLD0 && stage <= HOLD3) next = ms - t_stage >= (DWORD)hold * 1000u;
    if (next) {                                       /* what stands at the end of each part */
      const int s = (int)glow_get(g, GS_SOUND, view);
      printf("%s (%.1f s): sound %d \"%s\"%s, key %d, scale %d \"%s\"\n", STAGE[stage], (double)(ms - t_link) / 1000.0, s, q->g_sound_name(s),
             q->g_sound_is_kit(s) ? " (a kit)" : "", (int)glow_get(g, GS_KEY, 0), (int)glow_get(g, GS_SCALE, 0), q->g_scale_name((int)glow_get(g, GS_SCALE, 0)));
      if (pad) printf("  the pad: %s, %s; SysEx sent %d, not sent %d\n", pad_name(pad_state), shows_name(glow_pad_shows(pad)), px->sent, px->refused);
      for (int i = 0; i < g_n; i++) {
        inst *x = &g_inst[i];
        if (x->kind != KEYS || !x->in_ok || !x->out_ok) continue;
        printf("  the keys: %s, %s, in step %d; has scale %d, key %d, colour 0x%08X, root 0x%08X, mode %d; written so far %d, not sent %d\n",
               state_name(glow_keys_state(x->k)), shows_name(glow_keys_shows(x->k)), glow_keys_info(x->k, GLOW_KEYS_IN_STEP),
               (int)glow_keys_has(x->k, GLOW_LUMI_SCALE), (int)glow_keys_has(x->k, GLOW_LUMI_KEY), (unsigned)glow_keys_has(x->k, GLOW_LUMI_COLOUR),
               (unsigned)glow_keys_has(x->k, GLOW_LUMI_ROOT_COLOUR), (int)glow_keys_has(x->k, GLOW_LUMI_MODE), glow_keys_info(x->k, GLOW_KEYS_WRITTEN), x->refused);
      }
      stage++; t_stage = ms;
      if (stage == HOLD1) { view = 1; glow_view(g, 1); }
      else if (stage == HOLD2) { view = 2; glow_view(g, 2); }
      else if (stage == HOLD3) { view = 0; glow_view(g, 0); glow_set(g, GS_KEY, 0, 2.0f); glow_set(g, GS_SCALE, 0, 0.0f); }
      else if (stage == OVER) break;
      note("%s", STAGE[stage]);
    }
    if (ms > 200000u) break;
    Sleep(10);
  }

  /* the end: what each was, the LUMI as it was found, both let go */
  if (pad) {
    printf("\"%s\": the Lightpad\n", px->name);
    say_heard(px, "before it was linked (1 s)");
    printf("  its states, in ms after the link:");
    for (int s = GLOW_PAD_WAIT; s <= GLOW_PAD_FAIL; s++) if (t_pad[s]) printf(" %s %lu", pad_name(s), (unsigned long)(t_pad[s] - t_link));
    printf("\n  the driver's own count:");
    static const char *I[] = { "state", "version", "held", "down", "up", "t_down", "linked", "answers", "side", "slide mode", "MPE", "grid", "set done", "sent",
                               "heard", "packets", "resends", "fail" };
    for (int i = 0; i < GPAD_INFO_N && i < 18; i++) printf(" %s %d%s", I[i], glow_pad_info(pad, i), i + 1 < GPAD_INFO_N ? "," : "");
    printf("\n  side button taps: %d; SysEx sent %d, not sent %d\n", sides, px->sent, px->refused);
    if (pad_state != GLOW_PAD_ON || px->refused) problems++;
    glow_pad_detach(pad, timeGetTime() - g_t0);       /* (no more pings: in a few seconds it runs its own program again) */
    note("the pad is let go");
  }
  for (int i = 0; i < g_n; i++) {
    inst *x = &g_inst[i];
    if (x->kind != KEYS || !x->in_ok) continue;
    printf("\"%s\": the LUMI keyboard\n", x->name);
    say_heard(x, "before it was linked (1 s)");
    if (!x->out_ok) continue;
    printf("  the driver: %s", state_name(x->state));
    for (int s = GLOW_KEYS_READING; s <= GLOW_KEYS_SILENT; s++) if (x->t_state[s]) printf(", %s %lu ms after the link", state_name(s), (unsigned long)(x->t_state[s] - t_link));
    if (x->t_lit) printf(", lit %lu ms after the link", (unsigned long)(x->t_lit - t_link));
    printf("; SysEx sent %d, not sent %d\n", x->sent, x->refused);
    say_serial(x->k);
    printf("  as it was found (settings it told that we keep: %d):\n", glow_keys_info(x->k, GLOW_KEYS_READ));
    say_found(x->k);
    if (x->state != GLOW_KEYS_ON || !x->t_lit || x->refused) problems++;
    problems += put_back(x);
  }
  pump(6000, 0);                                      /* and what they say once they are let go */
  for (int i = 0; i < g_n; i++) if (g_inst[i].in_ok) printf("\"%s\": %d SysEx in all, notes and the like %ld, lost %u\n", g_inst[i].name,
                                                           g_inst[i].heard + g_inst[i].heard_before, (long)g_inst[i].shorts, (unsigned)glow_sx_lost(g_inst[i].sx));
  close_ports();
  glow_pad_free(pad);
  timeEndPeriod(1);
  fclose(g_log);
  return problems ? 1 : 0;
}

/* ---- lights: a light for every key, for a person to try ------------------------------------------------------------- */
static const char *lights_name(int s)
{
  static const char *N[] = { "not on", "asking for API mode", "sending the program", "waiting for its answer", "ON", "being let go", "FAILED" };
  return s >= 0 && s < 7 ? N[s] : "?";
}
static long say_played(inst *x)                       /* and count anew -> how many bends there were */
{
  const LONG c = InterlockedExchange(&x->chans, 0);
  const long bends = (long)InterlockedExchange(&x->bend, 0);
  int n = 0; for (int i = 0; i < 16; i++) n += (int)(c >> i & 1);
  printf("    it sent: notes on %ld, off %ld, on %d channels; bends %ld (%ld to %ld); pressure %ld; slide %ld\n",
         (long)InterlockedExchange(&x->on, 0), (long)InterlockedExchange(&x->off, 0), n, bends,
         (long)InterlockedExchange(&x->low, 0), (long)InterlockedExchange(&x->high, 0), (long)InterlockedExchange(&x->press, 0),
         (long)InterlockedExchange(&x->slide, 0));
  return bends;
}
/* the switches of the mode it is in, for its keys' bend and their pressure: as they were found, and as the driver has them */
static void say_touch(const glow_keys *k)
{
  const int mode = (int)glow_keys_has(k, GLOW_LUMI_MODE);
  if (mode < 0 || mode > 3) { printf("    it did not tell which mode it is in: its keys' bend and pressure are left as they are\n"); return; }
  for (int j = 0; j < 2; j++) {
    const int item = (j ? GLOW_LUMI_PRESS : GLOW_LUMI_BENDS) + 7 * mode;
    const int32_t was = glow_keys_found(k, item), is = glow_keys_has(k, item);
    printf("    its keys' %s in this mode (mode %d): %s\n", j ? "pressure" : "bend", mode + 1,
           was == GLOW_KEYS_UNKNOWN ? "not told, left alone" : is == was ? (is ? "on, as it was found" : "off, as it was found")
           : is ? "was OFF, switched on (put back at the end)" : "was on, switched OFF (put back at the end)");
  }
}
static int lights(const char *log, int hold)
{
  enum { LISTEN, LINK, OWN, LOAD, REST, PLAY, OCTAVE, FINGERS, TRACK2, DRUMS, OVER };
  static const char *DO[] = { 0, 0,
    "1 of 7. The keyboard as it is, for comparison: play some notes; hold one and push its key sideways, left and right; press harder into a held key.",
    0,
    "2 of 7. Our lights. Hands off: the notes of the scale coloured, C white, the others dark. No flicker?",
    "3 of 7. Play single notes, then hold a chord and let go: each key lights as you press it, brighter when hit harder, then fades.",
    "4 of 7. The octave buttons, up and down, and play after each: the pressed key is still the one that lights?",
    "5 of 7. As in part 1: hold a note and push its key sideways, left and right; press harder into a held key.",
    "6 of 7. Another sound: the resting colour changes. Play a little.",
    "7 of 7. Drums: every key in its drum's colour. Play a little.", 0 };
  static float l[480], r[480];
  const glow_config cfg = { 48000.0f, 0, 0 };
  glow *g = glow_open(&cfg);
  if (!g) { printf("no engine\n"); return 2; }
  g_log = fopen(log, "w");
  if (!g_log) { printf("cannot write %s\n", log); return 2; }
  setvbuf(stdout, 0, _IONBF, 0);
  timeBeginPeriod(1);
  g_t0 = timeGetTime();
  int problems = open_ports(g), stage = LISTEN, was = -1;
  inst *x = 0;
  for (int i = 0; i < g_n && !x; i++) if (g_inst[i].kind == KEYS && g_inst[i].in_ok && g_inst[i].out_ok) x = &g_inst[i];
  if (!x) { printf("no LUMI keyboard to try it on\n"); close_ports(); timeEndPeriod(1); fclose(g_log); return 2; }
  printf("No sound will come from any of this. Seven parts, %d seconds each.\n", hold);
  DWORD t_stage = 0, t_link = 0, played_ms = 0;
  long bends_as_it_was = -1, bends_as_we_set_it = -1;
  glow_view(g, 0);
  g_plays = g;
  while (stage != OVER) {
    const DWORD ms = timeGetTime() - g_t0;
    uint8_t m[GLOW_SX_MAX]; int len;
    for (; played_ms < ms; played_ms += 10) glow_render(g, l, r, 480, 0);   /* what sounds, for the lights; heard by nobody */
    for (int i = 0; i < g_n; i++)
      while (g_inst[i].in_ok && (len = take(&g_inst[i], m, (int)sizeof m, stage == LISTEN)) > 0)
        if (&g_inst[i] == x && stage != LISTEN) glow_keys_rx(x->k, m, len, ms);
    if (stage != LISTEN) {
      for (int s = 0; s < 8; s++) {
        uint8_t out[GLOW_SX_MAX];
        const int on = glow_keys_next(x->k, ms, out, (int)sizeof out);
        if (on <= 0) break;
        send(x, out, on, GATE_LIGHTS);
      }
      if (stage >= LOAD) glow_keys_tick(x->k, ms);    /* (before that it gets questions only: it is as a person left it) */
      const int li = glow_keys_info(x->k, GLOW_KEYS_LIGHTS);
      if (li != was) { was = li; note("lights: %s", lights_name(li)); }
      x->state = glow_keys_state(x->k);
    }
    int next = 0;
    if (stage == LISTEN) next = ms >= 1000u;
    else if (stage == LINK) next = x->state == GLOW_KEYS_ON || ms - t_stage > 10000u;
    else if (stage == LOAD) next = was == GLOW_LIGHTS_ON || was == GLOW_LIGHTS_FAIL || ms - t_stage > 30000u;
    else next = ms - t_stage >= (DWORD)hold * 1000u;
    if (!next) { Sleep(5); continue; }
    if (stage == LINK) {
      printf("linked: %s, firmware \"%s\"\n", state_name(x->state), glow_keys_version(x->k));
      if (x->state != GLOW_KEYS_ON) { problems++; break; }
      for (int j = 0; j < ITEMS; j++) note("found: setting %d = %ld", ITEM[j], (long)glow_keys_found(x->k, ITEM[j]));
    } else if (stage == LOAD) {
      printf("our program: %s after %.1f s, version %d, %d packets, %d sent again\n", lights_name(was), (double)(ms - t_link) / 1000.0,
             glow_keys_info(x->k, GLOW_KEYS_LIGHTS_VERSION), glow_keys_info(x->k, GLOW_KEYS_PACKETS), glow_keys_info(x->k, GLOW_KEYS_RESENDS));
      if (was != GLOW_LIGHTS_ON) { problems++; break; }
      say_touch(x->k);
    } else if (stage != LISTEN) {
      const long bends = say_played(x);
      if (stage == OWN) bends_as_it_was = bends;
      if (stage == FINGERS) bends_as_we_set_it = bends;
      if (stage > LOAD) printf("    lights: %s; packets %d, sent again %d, not sent %d\n", lights_name(was), glow_keys_info(x->k, GLOW_KEYS_PACKETS),
                               glow_keys_info(x->k, GLOW_KEYS_RESENDS), x->refused);
      if (stage > LOAD && was != GLOW_LIGHTS_ON) problems++;
    }
    stage++; t_stage = ms;
    if (stage == LINK) glow_keys_attach(x->k, ms);
    if (stage == LOAD) { t_link = ms; glow_keys_lights(x->k, 1); }
    if (stage == TRACK2 || stage == DRUMS) { const int t = stage == DRUMS ? 3 : 1; glow_view(g, t); glow_post(g, GLOW_PORT_SCREEN, 0, PE_SELECT, t, 0); }
    if (DO[stage]) { printf("\n%s\n", DO[stage]); note("part %.6s", DO[stage]); }
  }
  g_plays = 0;
  if (x->refused) problems++;
  const int index = glow_keys_info(x->k, GLOW_KEYS_INDEX);
  uint8_t out[32];
  if (index >= 0) send(x, out, enc_command(index, 2, out), GATE_LIGHTS);   /* API mode off: ROLI's own program again */
  pump(1000, 0);
  if (bends_as_we_set_it >= 0)
    printf("\nIts keys' bend: %ld bends in part 1 (the keyboard as it was), %ld in part 5 (as AFTERGLOW sets it).\n", bends_as_it_was, bends_as_we_set_it);
  printf("\nLet go: the keyboard should show its own lights again, and play as before.\n");
  problems += put_back(x);
  pump(6000, 0);
  close_ports();
  timeEndPeriod(1);
  fclose(g_log);
  printf(problems ? "%d things were not as they should be: LOG has them\n" : "all as it should be, as far as this tool can see\n", problems);
  return problems ? 1 : 0;
}

static int self(void)                                 /* the gates on themselves: what may pass does, the rest does not */
{
  uint8_t m[GLOW_SX_MAX]; int bad = 0, n;       /* (the longest it frames here: a whole memory cleared, 91 bytes) */
  n = enc_topology(m); if (allowed_keys(m, n, 0) != 1 || allowed_pad(m, n) != 5) bad++;
  n = enc_sync(5, m); if (allowed_keys(m, n, 0) != 2 || allowed_keys(m, n, 1) != 2) bad++;
  n = enc_ask(3, GLOW_LUMI_MODE, m); if (allowed_keys(m, n, 0) != 3) bad++;
  n = enc_set(5, GLOW_LUMI_MODE, 1, m); if (allowed_keys(m, n, 0) || allowed_keys(m, n, 1) != 4) bad++;   /* a set: only in play */
  n = enc_set(5, GLOW_LUMI_BRIGHTNESS, 1, m); if (allowed_keys(m, n, 1)) bad++;                        /* and only what is kept */
  n = enc_set(5, 5, 1, m); if (allowed_keys(m, n, 1)) bad++;
  for (int mode = 0; mode < 4; mode++)                /* a mode's two switches: on or off, in play only; never what lies beside them */
    for (int j = 0; j < 7; j++) {
      const int item = GLOW_LUMI_SCHEME + 7 * mode + j, sw = j == 2 || j == 3;
      n = enc_set(5, item, 1, m); if ((allowed_keys(m, n, 1) != 0) != (sw || j == 0) || allowed_keys(m, n, 0)) bad++;
      n = enc_set(5, item, 2, m); if ((allowed_keys(m, n, 1) != 0) != (j == 0)) bad++;
      n = enc_set(5, item, -1, m); if ((allowed_keys(m, n, 1) != 0) != (j == 0)) bad++;
      n = enc_set(5, item, 0, m); if ((allowed_keys(m, n, 1) != 0) != (sw || j == 0)) bad++;
    }
  n = enc_set(5, 95, 1, m); if (allowed_keys(m, n, 1)) bad++;      /* (the setting below mode 1's: never) */
  n = enc_set(5, 96, 1, m); if (allowed_keys(m, n, 1)) bad++;
  for (int cmd = 0; cmd < 8; cmd++) {                 /* device commands: 0..3 to a Lightpad, only 1 to a LUMI, never 4 or 5 */
    bw_t w = { { 0 }, 0, 0 };
    bw_put(&w, 0x01, 7); bw_put(&w, (uint32_t)cmd, 9); n = bw_frame(0, &w, m);
    if ((allowed_pad(m, n) != 0) != (cmd <= 3) || (allowed_keys(m, n, 1) != 0) != (cmd == 1)) bad++;
  }
  static const uint8_t NEVER[] = { 0x04, 0x11, 0x12, 0x20, 0x05, 0x06, 0x30 };   /* firmware, factory reset, block reset, a name, ... */
  for (unsigned i = 0; i < sizeof NEVER; i++) {
    bw_t w = { { 0 }, 0, 0 };
    bw_put(&w, NEVER[i], 7); bw_put(&w, 1, 9); n = bw_frame(0, &w, m);
    if (allowed_pad(m, n) || allowed_keys(m, n, 1)) bad++;
  }
  n = enc_topology(m); m[n - 2] ^= 1; if (allowed_pad(m, n) || allowed_keys(m, n, 1)) bad++;   /* a wrong checksum */
  n = enc_topology(m); m[5] |= 0x40; if (allowed_pad(m, n) || allowed_keys(m, n, 1)) bad++;    /* a device's message */
  n = enc_command(5, 0, m); if (allowed_lights(m, n) != 6 || allowed_keys(m, n, 1)) bad++;    /* a program: only in lights */
  n = enc_clear(5, 1, KL_AREA, m); if (allowed_lights(m, n) != 6 || allowed_keys(m, n, 1)) bad++;
  n = enc_set(5, GLOW_LUMI_MODE, 1, m); if (allowed_lights(m, n) != 4) bad++;
  n = enc_set(5, GLOW_LUMI_BRIGHTNESS, 1, m); if (allowed_lights(m, n)) bad++;                /* and its settings no more than before */
  for (unsigned i = 0; i < sizeof NEVER; i++) {
    bw_t w = { { 0 }, 0, 0 };
    bw_put(&w, NEVER[i], 7); bw_put(&w, 1, 9); n = bw_frame(5, &w, m);
    if (allowed_lights(m, n)) bad++;
  }
  for (int cmd = 4; cmd < 8; cmd++) { bw_t w = { { 0 }, 0, 0 }; bw_put(&w, 0x01, 7); bw_put(&w, (uint32_t)cmd, 9); n = bw_frame(5, &w, m); if (allowed_lights(m, n)) bad++; }
  printf(bad ? "self: %d wrong\n" : "self: the gates hold\n", bad);
  return bad ? 1 : 0;
}

int main(int argc, char **argv)
{
  if (argc == 2 && !strcmp(argv[1], "list")) return list();
  if (argc == 2 && !strcmp(argv[1], "self")) return self();
  if (argc == 3 && !strcmp(argv[1], "look")) return look(argv[2]);
  if ((argc == 3 || argc == 4) && !strcmp(argv[1], "play")) {
    const int hold = argc == 4 ? atoi(argv[3]) : 12;
    return play(argv[2], hold < 2 ? 2 : hold > 30 ? 30 : hold);
  }
  if ((argc == 3 || argc == 4) && !strcmp(argv[1], "lights")) {
    const int hold = argc == 4 ? atoi(argv[3]) : 15;
    return lights(argv[2], hold < 2 ? 2 : hold > 60 ? 60 : hold);
  }
  printf("rolitap list | rolitap look LOG | rolitap play LOG [SECONDS] | rolitap lights LOG [SECONDS] | rolitap self\n");
  return 2;
}
