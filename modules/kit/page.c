/* page.c - a module inside the kit's page (face.py), for a face that the module draws itself. face.py builds this file and the
 * module's own code to WebAssembly; list.js beside it paints what comes out and passes the fingers in. The module plays a made-up
 * input (or its phrase, round and round) without being heard, so that `view` holds what its render really writes. The fingers, the
 * list and what is wrong with it go through list.h, the same code that the app and the check use.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include <stddef.h>
#include <stdint.h>
#include <math.h>
#include <string.h>
#include "agm.h"
#include "list.h"
#include "page_gen.h"                /* written by face.py: M, F, the rows, the phrase */

#define OUT(name) __attribute__((export_name(#name))) name
enum { MAXS = 8 };

/* ---- what a C library would bring (wasm/math.h, wasm/string.h) ------------------------------------------------------------------ */
void *memcpy(void *d, const void *s, size_t n) { unsigned char *a = d; const unsigned char *b = s; while (n--) *a++ = *b++; return d; }
void *memmove(void *d, const void *s, size_t n) {
  unsigned char *a = d; const unsigned char *b = s;
  if (a < b) while (n--) *a++ = *b++; else while (n--) a[n] = b[n];
  return d;
}
void *memset(void *d, int c, size_t n) { unsigned char *a = d; while (n--) *a++ = (unsigned char)c; return d; }
int memcmp(const void *x, const void *y, size_t n) { const unsigned char *a = x, *b = y; for (; n--; a++, b++) if (*a != *b) return *a - *b; return 0; }
size_t strlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
int strcmp(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return (unsigned char)*a - (unsigned char)*b; }
int strncmp(const char *a, const char *b, size_t n) { for (; n--; a++, b++) if (*a != *b || !*a) return (unsigned char)*a - (unsigned char)*b; return 0; }
char *strchr(const char *s, int c) { for (;; s++) { if (*s == (char)c) return (char *)s; if (!*s) return 0; } }
char *strncpy(char *d, const char *s, size_t n) { size_t i = 0; for (; i < n && s[i]; i++) d[i] = s[i]; for (; i < n; i++) d[i] = 0; return d; }
double modf(double x, double *whole) { *whole = trunc(x); return x - *whole; }
float modff(float x, float *whole) { *whole = truncf(x); return x - *whole; }
double frexp(double x, int *e) { *e = 0; if (!(x == x) || x == 0 || x - x != 0) return x; while (fabs(x) >= 1) { x *= 0.5; ++*e; } while (fabs(x) < 0.5) { x *= 2; --*e; } return x; }
float frexpf(float x, int *e) { return (float)frexp(x, e); }
void sincos(double x, double *s, double *c) { *s = sin(x); *c = cos(x); }
void sincosf(float x, float *s, float *c) { *s = sinf(x); *c = cosf(x); }

/* ---- memory: the copy's own, taken once from the end of what the page has ------------------------------------------------------- */
extern unsigned char __heap_base;
static void *take(size_t bytes) {
  static size_t top;
  if (!top) top = ((size_t)&__heap_base + 63) & ~(size_t)63;
  const size_t at = top, end = at + ((bytes + 63) & ~(size_t)63), have = __builtin_wasm_memory_size(0) * 65536;
  if (end > have && __builtin_wasm_memory_grow(0, (end - have + 65535) / 65536) == (size_t)-1) return 0;
  top = end; memset((void *)at, 0, bytes);
  return (void *)at;
}

/* ---- the module, playing unheard ------------------------------------------------------------------------------------------------ */
static void *me; static float rate, told_beat; static long frame; static int held[N_PHRASE + 1];
static float rows[N_ROWS + 1], view[AGM_VIEW];
static void say(int what, int id, int index, float v) { agm_event e = { what, 0, id, index, v }; M.say(me, &e); }
static void no_emit(void *ctx, int socket, const agm_event *e) { (void)ctx; (void)socket; (void)e; }
static const void *no_file(void *ctx, const char *name, size_t *bytes) { (void)ctx; (void)name; if (bytes) *bytes = 0; return 0; }   /* (the page has no pack) */
static void no_ahead(void *ctx, const void *from, size_t bytes) { (void)ctx; (void)from; (void)bytes; }
static const agm_files FILES = { sizeof(agm_files), 0, no_file, no_ahead };

static void turn(int row, float v) {
  if (row < 0 || row >= N_ROWS || !(v == v)) return;
  v = agm_in(v, ROW_LO[row], ROW_HI[row]); if (ROW_STEPS[row]) v = floorf(v + 0.5f);
  rows[row] = v; say(AGM_KNOB, 0, row, v);
}
int OUT(page_open)(float at_rate) {
  if (M.bytes != (int)sizeof(agm_module) || M.abi != AGM_ABI || F.bytes != (int)sizeof(agm_face) || F.keep < 0 || F.keep > AGM_KEEP || !F.draw) return 0;
  const size_t size = M.size(at_rate, &FILES);
  if (!size || size > (size_t)32 << 20 || !(me = take(size))) return 0;
  rate = at_rate;
  if (M.open(me, rate, &FILES) != 1) return 0;
  for (int i = 0; i < N_ROWS; i++) turn(i, ROW_DEF[i]);
  say(AGM_TEMPO, 0, 0, 120); say(AGM_KEY, 0xAB5, 0, 0); say(AGM_CHORD, 0x91, 0, 0); say(AGM_PLAY, 0, 0, 0);
  return 1;
}
float *OUT(page_rows)(void) { return rows; }           /* every row's value now: to read */
float *OUT(page_view)(void) { return view; }
void OUT(page_turn)(int row, float v) { turn(row, v); }

/* What goes in: four plucked notes and a rest, a little different on each side, 0.35 at the most. */
static void made_up(float *l, float *r, int n) {
  static const float HZ[4] = { 110, 164.81f, 220, 146.83f };
  static float pl, pr, loud, low_l, low_r;
  for (int i = 0; i < n; i++) {
    const long at = frame + i, beat = (long)(0.375f * rate), note = at / beat;
    if (at % beat == 0) loud = note % 5 == 4 ? 0 : 0.35f * (note % 5 == 0 ? 1 : 0.55f + 0.1f * (float)(note % 3));
    const float hz = HZ[note % 4];
    pl += hz / rate; if (pl >= 1) pl -= 1;
    pr += 1.5f * hz / rate; if (pr >= 1) pr -= 1;
    low_l += 0.25f * (loud * (2 * pl - 1) - low_l); low_r += 0.25f * (loud * (2 * pr - 1) - low_r);
    l[i] = low_l; r[i] = low_r; loud *= 1 - 5 / rate;
  }
}
/* The phrase, round and round (in beats, at 120 a minute), with a beat of rest after it. */
static void phrase(int n) {
  double end = 4;
  for (int i = 0; i < N_PHRASE; i++) if (PHRASE[i].at + PHRASE[i].len > end) end = PHRASE[i].at + PHRASE[i].len;
  const double per = rate / 2, round = (end + 1) * per, b0 = fmod((double)frame, round) / per, b1 = b0 + n / per;
  for (int i = 0; i < N_PHRASE; i++) if (held[i] && PHRASE[i].at + PHRASE[i].len >= b0 && PHRASE[i].at + PHRASE[i].len < b1) { say(AGM_NOTE_OFF, i, 0, 0.5f); held[i] = 0; }
  for (int i = 0; i < N_PHRASE; i++) if (!held[i] && PHRASE[i].at >= b0 && PHRASE[i].at < b1) {
    say(AGM_NOTE_ON, i, PHRASE[i].note, PHRASE[i].strike); say(AGM_PRESS, i, 0, PHRASE[i].press); say(AGM_SLIDE, i, 0, PHRASE[i].slide); held[i] = 1; }
}
void OUT(page_run)(int blocks) {
  static float in[MAXS * 2][AGM_BLOCK], out[MAXS * 2][AGM_BLOCK], ctl[MAXS], light[AGM_SQUARES];
  const float *ip[MAXS * 2]; float *op[MAXS * 2];
  for (int i = 0; i < MAXS * 2; i++) { ip[i] = in[i]; op[i] = out[i]; }
  for (; me && blocks > 0; blocks--) {
    if (N_SOUND_IN) made_up(in[0], in[1], AGM_BLOCK);
    if (N_NOTES_IN) phrase(AGM_BLOCK);
    told_beat = (float)((double)frame * 2 / rate); say(AGM_BEAT, 0, 0, told_beat);
    memset(view, 0, sizeof view);
    agm_io io = { sizeof io, AGM_BLOCK, ip, op, ctl, 0, no_emit, light, view };
    M.render(me, &io);
    for (int i = 0; i < AGM_VIEW; i++) view[i] = view[i] == view[i] ? agm_in(view[i], 0, 1) : 0;
    frame += AGM_BLOCK;
  }
}

/* ---- the face ------------------------------------------------------------------------------------------------------------------- */
static agm_draw draws[AGM_DRAWS]; static float xy[2 * AGM_CORNERS];
static _Alignas(16) unsigned char keep[AGM_KEEP];
static agm_stage stage; static agm_list list; static int started;

int OUT(page_draw)(double time, float step, int calm) {       /* one frame. Returns how many entries there are to paint */
  if (!me) return 0;
  if (!started) { agm_stage_start(&stage); started = 1; }
  agm_look now = { sizeof now, calm, (float)time, step, FACE_HEIGHT, N_ROWS, rows, view, 0, 0, 1, 120, told_beat };     /* (the page's song always plays, at 120) */
  list = (agm_list){ sizeof list, AGM_DRAWS, 0, draws, AGM_CORNERS, 0, xy };
  agm_frame(&stage, &F, keep, &now, &list, N_PICTURES, N_WORDS, ROW_LO, ROW_HI);
  for (int i = 0; i < stage.seen.sets; i++) turn(stage.seen.set[i].row, stage.seen.set[i].v);
  return list.count;
}
agm_draw *OUT(page_list)(void) { return draws; }
float *OUT(page_xy)(void) { return xy; }
int OUT(page_said)(int what) {                                /* of the last frame. 0: entries not good, 1: why (AGM_WHY), 2: what did not fit, 3: corners, 4: handles */
  return what == 0 ? stage.seen.dropped : what == 1 ? stage.seen.why : what == 2 ? stage.seen.full : what == 3 ? list.corners : stage.seen.hands;
}
float OUT(page_hand)(int n, int what) {                       /* handle n as it lies on the face. what 0..3: x, y, w, h. 4: its number, 5 and 6: its rows */
  if (n < 0 || n >= stage.seen.hands) return -1;
  const agm_hand *h = &stage.seen.hand[n];
  return what == 0 ? h->x : what == 1 ? h->y : what == 2 ? h->w : what == 3 ? h->h : what == 4 ? (float)h->id : (float)h->row[what == 6];
}
const char *OUT(page_why)(int why) { return why > 0 && why < (int)(sizeof AGM_WHY / sizeof *AGM_WHY) ? AGM_WHY[why] : ""; }

int OUT(page_down)(int who, float x, float y, double time) { return started ? agm_down(&stage, who, x, y, time, rows) : 0; }
void OUT(page_moved)(int who, float x, float y) { if (started) agm_moved(&stage, who, x, y); }
void OUT(page_up)(int who, double time, int lost) {
  if (!started) return;
  const agm_did did = agm_up(&stage, who, time, lost);
  if (did.did == AGM_DID_STEP) turn(did.row[0], agm_stepped(rows[did.row[0]], ROW_LO[did.row[0]], ROW_HI[did.row[0]]));
  if (did.did == AGM_DID_HOME) for (int i = 0; i < did.rows; i++) turn(did.row[i], ROW_DEF[did.row[i]]);
}
