/* GlowCore's tests – rolitap (tools/rolitap.c) before pretend instruments.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * rolitap puts the drivers before a person's real Lightpad and LUMI keyboard on a Windows PC. What is its own (the
 * gates, its buffers, what it puts back at the end) ran nowhere but there. Here the calls it makes of Windows (win/)
 * are answered by roli_fakes.h's pretend instruments, so that every way of it runs on any machine, and under the
 * sanitizers (run.sh).
 *
 *   tapsim WHO GRID KEYS ARGS ...
 *     WHO          both: a Lightpad and a LUMI keyboard, a port each, as on a PC; keys; pad;
 *                  mute: a LUMI that acknowledges nothing written to its memory;
 *                  real: a LUMI whose modes' switches for its keys' bend and pressure are as a real one's were (most
 *                  off: roli_fakes.h fk_touch_17), so that the driver changes one and the tool must put it back;
 *                  told: the same, telling all thirty-two of its settings in its sync, as the real one also did;
 *                  held: both, the keyboard as `real`, and a finger on each all the while: ROLI's own word of a touch
 *                  stands first in every packet either sends (roli_fakes.h `finger`)
 *     GRID, KEYS   pad/afterglow-grid.bin and pad/afterglow-keys.bin: the programs the pretend ones may be given
 *     ARGS         rolitap's own: self | list | look LOG | play LOG S | lights LOG S
 *
 * Time is pretend: the tool's Sleep moves the clock and lets the instruments answer, so a minute's run takes a moment.
 * Someone plays the keyboard all the while (a note a second, bent, pressed and slid), for `lights` counts it.
 * -> the tool's own verdict; or 3 when it was content and should not have been: a pretend instrument was sent what it
 *    must never get, the keyboard's settings are not as they were found, one was left in API mode or a port left open;
 *    `look` wrote a setting; or, with real, told and held, `play` or `lights` never switched the keys' bend on. */
#define TAP_PRETEND 1
#define main rolitap_main
#include "../tools/rolitap.c"
#undef main
#define is_blocks fake_is_blocks                      /* (glow_roli.c has one of its own) */
#include "roli_fakes.h"

typedef void (*heard_fn)(HMIDIIN, UINT, DWORD_PTR, DWORD_PTR, DWORD_PTR);
typedef struct {
  const char *name; fpad *pad; fkeys *keys;
  heard_fn heard; DWORD_PTR user; MIDIHDR *buf;
  int in_open, out_open, listening;
} port;
static port g_port[2]; static int g_ports;
static fpad g_pad; static fkeys g_keys;
static uint8_t g_grid_bin[AREA], g_keys_bin[AREA];
static DWORD g_now = 1000;
static int g_wrong;

static port *port_of(int h) { return h >= 1 && h <= g_ports ? &g_port[h - 1] : 0; }
static void wrong(const char *what, const char *more) { printf("tapsim: %s%s\n", what, more); g_wrong++; }

/* a pretend person at the keyboard: a note a second on the first member channel, with a bend, pressure and slide; the
   bend and the pressure only where the mode it is in has its switch for them on, as on a real one */
static void someone_plays(port *p, int h)
{
  static DWORD t; static int down;
  if (g_now - t < 500u) return;
  t = g_now; down ^= 1;
  p->heard(h, MIM_DATA, p->user, down ? 0x643C91u : 0x403C81u, 0);
  if (!down) return;
  const int mode = (int)(p->keys->cfg[20] & 3);
  if (p->keys->cfg[102 + 7 * mode]) p->heard(h, MIM_DATA, p->user, 0x5000E1u, 0);
  if (p->keys->cfg[103 + 7 * mode]) p->heard(h, MIM_DATA, p->user, 0x0050D1u, 0);
  p->heard(h, MIM_DATA, p->user, 0x404AB1u, 0);
}

/* ---- Windows, as far as the tool calls it (win/windows.h) ---------------------------------------------------------- */
DWORD timeGetTime(void) { return g_now; }
DWORD GetTickCount(void) { return g_now; }
MMRESULT timeBeginPeriod(UINT ms) { (void)ms; return 0; }
MMRESULT timeEndPeriod(UINT ms) { (void)ms; return 0; }
/* time passes: each instrument hears the clock, and what it said since is handed to whoever listens on its port */
void Sleep(DWORD ms)
{
  g_now += ms;
  for (int i = 0; i < g_ports; i++) {
    port *p = &g_port[i];
    outq_t *q = p->pad ? &p->pad->out : &p->keys->out;
    if (p->pad) fp_at(p->pad, g_now); else fk_at(p->keys, g_now);
    for (int j = 0; j < q->n; j++) {
      MIDIHDR *b = p->buf;
      if (!p->heard || !p->listening || !b) continue; /* (nobody listens: lost, as on a PC) */
      if ((DWORD)q->len[j] > b->dwBufferLength) { wrong("a buffer the tool lent is smaller than a message of ", p->name); continue; }
      memcpy(b->lpData, q->m[j], (size_t)q->len[j]); b->dwBytesRecorded = (DWORD)q->len[j];
      p->heard(i + 1, MIM_LONGDATA, p->user, (DWORD_PTR)b, 0);
    }
    q->n = 0;
    if (p->keys && p->heard && p->listening) someone_plays(p, i + 1);
  }
}
UINT midiInGetNumDevs(void) { return (UINT)g_ports; }
UINT midiOutGetNumDevs(void) { return (UINT)g_ports; }
MMRESULT midiInGetDevCapsA(UINT i, MIDIINCAPSA *c, UINT size)
{
  if (i >= (UINT)g_ports || size < sizeof *c) return 2;
  snprintf(c->szPname, sizeof c->szPname, "%s", g_port[i].name);
  return 0;
}
MMRESULT midiOutGetDevCapsA(UINT i, MIDIOUTCAPSA *c, UINT size)
{
  if (i >= (UINT)g_ports || size < sizeof *c) return 2;
  snprintf(c->szPname, sizeof c->szPname, "%s", g_port[i].name);
  return 0;
}
MMRESULT midiInOpen(HMIDIIN *h, UINT i, DWORD_PTR callback, DWORD_PTR user, DWORD how)
{
  if (i >= (UINT)g_ports || how != CALLBACK_FUNCTION || !callback) return 2;
  if (g_port[i].in_open) return MMSYSERR_ALLOCATED;
  g_port[i].in_open = 1; g_port[i].heard = (heard_fn)callback; g_port[i].user = user;
  *h = (HMIDIIN)(i + 1);
  return 0;
}
MMRESULT midiInPrepareHeader(HMIDIIN h, MIDIHDR *b, UINT size) { (void)h; (void)size; b->dwFlags |= MHDR_PREPARED; return 0; }
MMRESULT midiInUnprepareHeader(HMIDIIN h, MIDIHDR *b, UINT size) { (void)h; (void)size; b->dwFlags &= ~MHDR_PREPARED; return 0; }
MMRESULT midiInAddBuffer(HMIDIIN h, MIDIHDR *b, UINT size)
{
  port *p = port_of(h);
  (void)size;
  if (!p || !p->in_open || !(b->dwFlags & MHDR_PREPARED)) return 2;
  p->buf = b;
  return 0;
}
MMRESULT midiInStart(HMIDIIN h) { port *p = port_of(h); if (!p || !p->in_open) return 2; p->listening = 1; return 0; }
MMRESULT midiInStop(HMIDIIN h) { port *p = port_of(h); if (!p || !p->in_open) return 2; p->listening = 0; return 0; }
MMRESULT midiInReset(HMIDIIN h) { port *p = port_of(h); if (!p || !p->in_open) return 2; p->listening = 0; p->buf = 0; return 0; }
MMRESULT midiInClose(HMIDIIN h) { port *p = port_of(h); if (!p || !p->in_open) return 2; p->in_open = 0; p->heard = 0; return 0; }
MMRESULT midiOutOpen(HMIDIOUT *h, UINT i, DWORD_PTR callback, DWORD_PTR user, DWORD how)
{
  (void)callback; (void)user;
  if (i >= (UINT)g_ports || how != CALLBACK_NULL) return 2;
  if (g_port[i].out_open) return MMSYSERR_ALLOCATED;
  g_port[i].out_open = 1;
  *h = (HMIDIOUT)(i + 1);
  return 0;
}
MMRESULT midiOutPrepareHeader(HMIDIOUT h, MIDIHDR *b, UINT size) { (void)h; (void)size; b->dwFlags |= MHDR_PREPARED; return 0; }
MMRESULT midiOutUnprepareHeader(HMIDIOUT h, MIDIHDR *b, UINT size) { (void)h; (void)size; b->dwFlags &= ~MHDR_PREPARED; return 0; }
MMRESULT midiOutLongMsg(HMIDIOUT h, MIDIHDR *b, UINT size)   /* (Windows sends dwBufferLength bytes) */
{
  port *p = port_of(h);
  (void)size;
  if (!p || !p->out_open || !(b->dwFlags & MHDR_PREPARED)) return 2;
  if (p->pad) fp_receive(p->pad, (const uint8_t *)b->lpData, (int)b->dwBufferLength, g_now);
  else fk_receive(p->keys, (const uint8_t *)b->lpData, (int)b->dwBufferLength, g_now);
  b->dwFlags |= MHDR_DONE;
  return 0;
}
MMRESULT midiOutClose(HMIDIOUT h) { port *p = port_of(h); if (!p || !p->out_open) return 2; p->out_open = 0; return 0; }

static int load(const char *path, uint8_t *to)
{
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  const int n = (int)fread(to, 1, AREA, f);
  fclose(f);
  return n;
}

int main(int argc, char **argv)
{
  static const char *WHO[] = { "both", "keys", "pad", "mute", "real", "told", "held" };
  static int32_t found[256];
  int who = -1;
  for (int i = 0; i < 7 && argc > 1; i++) if (!strcmp(argv[1], WHO[i])) who = i;
  if (argc < 5 || who < 0) { printf("tapsim both|keys|pad|mute|real|told|held GRID KEYS, then rolitap's own arguments\n"); return 2; }
  const int grid_n = load(argv[2], g_grid_bin), keys_n = load(argv[3], g_keys_bin);
  if (!grid_n || !keys_n) { printf("tapsim: no program in %s or in %s\n", argv[2], argv[3]); return 2; }
  if (who == 0 || who == 2 || who == 6) {
    fp_init(&g_pad, g_grid_bin, grid_n);
    if (who == 6) g_pad.finger = 0x14;
    g_port[g_ports].name = "Lightpad Block"; g_port[g_ports++].pad = &g_pad;
  }
  if (who != 2) {
    fk_init(&g_keys, 38);
    g_keys.program = g_keys_bin; g_keys.program_n = keys_n; g_keys.no_ack = who == 3;
    if (who >= 4) fk_touch_17(&g_keys);
    g_keys.long_sync = who == 5;
    if (who == 6) g_keys.finger = 0x13;
    g_port[g_ports].name = "ROLI Piano M"; g_port[g_ports++].keys = &g_keys;
  }
  memcpy(found, g_keys.cfg, sizeof found);

  argv[3] = argv[0];
  const int said = rolitap_main(argc - 3, argv + 3);

  if (g_pad.bad[0]) wrong("the Lightpad was sent: ", g_pad.bad);
  if (g_keys.bad[0]) wrong("the keyboard was sent: ", g_keys.bad);
  for (int id = 0; id < 256; id++)
    if (g_keys.cfg[id] != found[id]) { printf("tapsim: the keyboard's setting %d was found at %ld and left at %ld\n", id, (long)found[id], (long)g_keys.cfg[id]); g_wrong++; }
  const int drives = !strcmp(argv[4], "play") || !strcmp(argv[4], "lights");   /* (argv[4]: rolitap's way, as it was given) */
  if (!strcmp(argv[4], "look") && g_keys.sets_n) wrong("`look` wrote a setting to the keyboard", "");
  if (who >= 4 && drives && !said) {
    int on = 0;
    for (int i = 0; i < g_keys.sets_n; i++) on |= g_keys.sets[i].id == 102 && g_keys.sets[i].v == 1;
    if (!on) wrong("the keys' bend was off in the keyboard's mode and was never switched on", "");
  }
  if (g_keys.api) wrong("the keyboard was left in API mode", "");
  if (g_pad.api) wrong("the Lightpad was left in API mode", "");
  for (int i = 0; i < g_ports; i++) if (g_port[i].in_open || g_port[i].out_open) wrong("a port was left open: ", g_port[i].name);
  return said ? said : g_wrong ? 3 : 0;
}
