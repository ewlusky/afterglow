/* rack_render - plays a sound file through the effects of a preset, for the judge and for tests.
 *
 *   rack_render PRESET IN.f32 OUT.f32 [rate] [name=value ...] [ctl=FILE] [b=B.f32] [tail=SECONDS]
 *
 * PRESET   a preset of the ".Strobe2" / ".Cypher2" kind as it is (only its effects part is read)
 * IN.f32   stereo, 32-bit float, interleaved, at `rate` (44100 if not given): what goes into chain A
 * OUT.f32  the same shape: what comes out
 * names    bpm, beat (where the song stands at the first frame), power, parallel, mixA, mixB, place1..place6, slot0..slot23 (what the synth would say), given once
 *          on the line or over time in a ctl file of lines "SECONDS NAME VALUE"
 * b=       a second file for the bus that joins past chain A
 * host=    the seconds at which the host started a new call (rack_host_call), one or more, split by commas: where the
 *          lab's host started one (its silent lead-in, the take; before each part of a macro take, the second of
 *          silence it leaves out). Each call lasts to the next (the first from the file's start, the last to its end).
 *          Values in a ctl file timed there land on that very frame
 * It prints what it read to stderr: the six places, how many moves, and any name it did not know.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "../rack.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *slurp(const char *path, size_t *n) {
  FILE *f = fopen(path, "rb"); char *b; long len;
  if (!f) return NULL;
  fseek(f, 0, SEEK_END); len = ftell(f); fseek(f, 0, SEEK_SET);
  b = (char *)malloc((size_t)len + 1);
  if (b && fread(b, 1, (size_t)len, f) != (size_t)len) { free(b); b = NULL; }
  fclose(f);
  if (b) { b[len] = 0; *n = (size_t)len; }
  return b;
}
typedef struct { double t; char name[16]; double v; } ev;
static int set_one(rack *r, rack_ctl *c, const char *name, double v) {
  if (!strcmp(name, "bpm")) { rack_tempo(r, v); return 1; }
  if (!strcmp(name, "beat")) { rack_song(r, v); return 1; }
  if (!strcmp(name, "power")) { c->power = (float)v; return 1; }
  if (!strcmp(name, "parallel")) { c->parallel = v != 0; return 1; }
  if (!strcmp(name, "mixA")) { c->mix[0] = (float)v; return 1; }
  if (!strcmp(name, "mixB")) { c->mix[1] = (float)v; return 1; }
  if (!strncmp(name, "place", 5)) { int i = atoi(name + 5); if (i >= 1 && i <= RACK_PLACES) { c->place[i - 1] = (float)v; return 1; } }
  if (!strncmp(name, "slot", 4)) { int i = atoi(name + 4); if (i >= 0 && i < RACK_SLOTS) { c->slot[i] = (float)v; if (c->nslots <= i) c->nslots = i + 1; return 1; } }
  return 0;
}

int main(int argc, char **argv) {
  double rate = 44100, tail = 0, host[256]; int nhost = 0, hn = 0; size_t plen = 0, ilen = 0, blen = 0; char *preset, *in, *bin = NULL; rack *r; rack_ctl c; FILE *out;
  ev *evs = NULL; int nev = 0, at = 0; long frames, total;
  if (argc < 4) { fprintf(stderr, "rack_render PRESET IN.f32 OUT.f32 [rate] [name=value ...] [ctl=FILE] [b=B.f32] [tail=SECONDS]\n"); return 2; }
  if (argc > 4 && !strchr(argv[4], '=')) rate = atof(argv[4]);
  preset = slurp(argv[1], &plen); in = slurp(argv[2], &ilen);
  if (!preset || !in) { fprintf(stderr, "rack_render: cannot read %s\n", !preset ? argv[1] : argv[2]); return 1; }
  r = rack_new(rate);
  if (!r) { fprintf(stderr, "rack_render: no memory\n"); return 1; }
  rack_ctl_init(&c);
  if (rack_load(r, preset, plen) != 0) fprintf(stderr, "rack_render: no effects part in %s (the sound passes through)\n", argv[1]);
  for (int i = 4; i < argc; i++) {
    char *eq = strchr(argv[i], '=');
    if (!eq) continue;
    *eq = 0;
    if (!strcmp(argv[i], "ctl")) {
      FILE *f = fopen(eq + 1, "r"); char line[128];
      if (!f) { fprintf(stderr, "rack_render: cannot read %s\n", eq + 1); return 1; }
      while (fgets(line, sizeof line, f)) {
        ev e;
        if (sscanf(line, "%lf %15s %lf", &e.t, e.name, &e.v) == 3) { evs = (ev *)realloc(evs, (size_t)(nev + 1) * sizeof(ev)); evs[nev++] = e; }
      }
      fclose(f);
    } else if (!strcmp(argv[i], "b")) { bin = slurp(eq + 1, &blen); if (!bin) { fprintf(stderr, "rack_render: cannot read %s\n", eq + 1); return 1; } }
    else if (!strcmp(argv[i], "tail")) tail = atof(eq + 1);
    else if (!strcmp(argv[i], "host")) { for (char *s = eq + 1; *s && nhost < 256; ) { host[nhost++] = strtod(s, &s); while (*s == ',' || *s == ' ') s++; } }
    else if (!set_one(r, &c, argv[i], atof(eq + 1))) { fprintf(stderr, "rack_render: what is %s?\n", argv[i]); return 2; }
  }
  for (int i = 0; i < RACK_PLACES; i++) fprintf(stderr, "place %d: %s%s", i + 1, rack_place_name(r, i)[0] ? rack_place_name(r, i) : "-", i == RACK_PLACES - 1 ? "\n" : ", ");
  for (int i = 0; i < RACK_PLACES; i++) if (rack_place_moves(r, i)) fprintf(stderr, "place %d: %d moves\n", i + 1, rack_place_moves(r, i));
  for (int i = 0; i < rack_unknown(r); i++) fprintf(stderr, "not known: %s\n", rack_unknown_name(r, i));
  out = fopen(argv[3], "wb");
  if (!out) { fprintf(stderr, "rack_render: cannot write %s\n", argv[3]); return 1; }
  frames = (long)(ilen / (2 * sizeof(float))); total = frames + (long)(tail * rate);
  {
    enum { N = 64 };                                   /* the synth's own block: slots are told this often */
    float al[N], ar[N], bl[N], br[N], ol[N], orr[N], io[2 * N]; const float *src = (const float *)(const void *)in, *bsrc = (const float *)(const void *)bin;
    long bframes = (long)(blen / (2 * sizeof(float)));
    for (long done = 0, n; done < total; done += n) {
      long hf;
      while (hn < nhost && (long)(host[hn] * rate + 0.5) < done) hn++;
      hf = hn < nhost ? (long)(host[hn] * rate + 0.5) : -1;
      n = total - done > N ? N : total - done;
      if (hf > done && hf < done + n) n = hf - done;     /* a block ends where the host's buffers start again */
      if (done == hf || (done == 0 && nhost > 0)) {     /* a call begins: how long it lasts, to the next or the end */
        long nx = total;
        for (int q = 0; q < nhost; q++) { long h = (long)(host[q] * rate + 0.5); if (h > done && h < nx) nx = h; }
        rack_host_call(r, nx - done);
      }
      while (at < nev && (long)(evs[at].t * rate + 0.5) <= done) { set_one(r, &c, evs[at].name, evs[at].v); at++; }
      rack_set(r, &c);
      for (int i = 0; i < n; i++) {
        long k = done + i;
        al[i] = k < frames ? src[2 * k] : 0; ar[i] = k < frames ? src[2 * k + 1] : 0;
        bl[i] = bsrc && k < bframes ? bsrc[2 * k] : 0; br[i] = bsrc && k < bframes ? bsrc[2 * k + 1] : 0;
      }
      rack_render(r, al, ar, bsrc ? bl : NULL, bsrc ? br : NULL, ol, orr, (int)n);
      for (int i = 0; i < n; i++) { io[2 * i] = ol[i]; io[2 * i + 1] = orr[i]; }
      fwrite(io, sizeof(float), (size_t)(2 * n), out);
    }
  }
  fclose(out); rack_free(r); free(preset); free(in); free(bin); free(evs);
  return 0;
}
