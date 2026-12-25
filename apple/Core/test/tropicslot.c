/* GlowCore – TROPIC in a slot (glow_tropic.c), on made-up presets and two zips made here: what a preset needs of another
 * zip is found there, and the player's notes, bends, levels and slots reach the engine.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 *   tropicslot apple/Core/tropic/test/made FOLDER (an empty one: the store's, glow_store.c) */
#include "glow_tropic.h"
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define OK(c, ...) do { int ok_ = (c) != 0; printf(ok_ ? "ok   " : "FAIL "); printf(__VA_ARGS__); printf("\n"); fails += !ok_; } while (0)

/* ---- a zip, its files stored ---- */
typedef struct { uint8_t b[1 << 20]; size_t n; uint8_t dir[4096]; size_t nd; int files; } zipper;
static uint32_t crc(const uint8_t *p, size_t n)
{
  uint32_t c = ~0u;
  while (n--) { c ^= *p++; for (int k = 0; k < 8; k++) c = c >> 1 ^ (0xEDB88320u & (0u - (c & 1u))); }
  return ~c;
}
static void le(uint8_t *p, uint32_t v, int n) { while (n--) { *p++ = (uint8_t)v; v >>= 8; } }
static void add(zipper *z, const char *name, const void *data, size_t n)
{
  size_t k = strlen(name); uint32_t c = crc((const uint8_t *)data, n);
  uint8_t *h = z->b + z->n, *d = z->dir + z->nd;
  le(d, 0x02014b50, 4); le(d + 4, 20, 2); le(d + 6, 20, 2); le(d + 16, c, 4); le(d + 20, (uint32_t)n, 4); le(d + 24, (uint32_t)n, 4);
  le(d + 28, (uint32_t)k, 2); le(d + 42, (uint32_t)z->n, 4); memcpy(d + 46, name, k); z->nd += 46 + k;
  le(h, 0x04034b50, 4); le(h + 4, 20, 2); le(h + 14, c, 4); le(h + 18, (uint32_t)n, 4); le(h + 22, (uint32_t)n, 4); le(h + 26, (uint32_t)k, 2);
  memcpy(h + 30, name, k); memcpy(h + 30 + k, data, n); z->n += 30 + k + n; z->files++;
}
static glow_zip *shut(zipper *z)
{
  uint8_t *e = z->b + z->n + z->nd; const char *why = 0;
  memcpy(z->b + z->n, z->dir, z->nd);
  le(e, 0x06054b50, 4); le(e + 8, (uint32_t)z->files, 2); le(e + 10, (uint32_t)z->files, 2); le(e + 12, (uint32_t)z->nd, 4); le(e + 16, (uint32_t)z->n, 4);
  glow_zip *o = glow_zip_open(z->b, z->n + z->nd + 22, &why);
  if (!o) printf("     (%s)\n", why ? why : "?");
  return o;
}
static char *file(const char *dir, const char *name, size_t *n)
{
  char p[1024]; snprintf(p, sizeof p, "%s/%s", dir, name);
  FILE *f = fopen(p, "rb"); if (!f) { printf("no file %s\n", p); exit(2); }
  char *b = (char *)malloc(1 << 18); *n = fread(b, 1, 1 << 18, f); fclose(f); return b;
}

#define NO_STORE 0
/* ---- an engine heard ---- */
static float L[96000], R[96000];
static double loud, hz;
static void hear(glow *g, int frames, float rate)     /* what it plays from here on: its rms, and its pitch in the second half */
{
  double s = 0, first = -1, last = -1; int n = 0;
  for (int at = 0; at < frames; at += 128) glow_render(g, L + at, R + at, 128, 0);
  for (int i = 0; i < frames; i++) s += (double)L[i] * L[i];
  loud = sqrt(s / frames);
  for (int i = frames / 2; i < frames; i++) if (L[i - 1] < 0 && L[i] >= 0) {
    double at = i - 1 + L[i - 1] / (double)(L[i - 1] - L[i]);
    if (first < 0) first = at; else { last = at; n++; }
  }
  hz = n ? n * (double)rate / (last - first) : 0;
}
static void m3(glow *g, int st, int a, int b) { glow_midi(g, GLOW_PORT_SCREEN, 0, 1, st, a, b); }

/* Equator 1's presets: a sine made up here, written as its first versions write (a finger's bend is "Bend 1", a route
   closes itself, key tracking goes a hair above 1, a macro's number has two points), and one of a version nobody plays. */
static void equator1(const glow_scan *mods)
{
  static const char *const VERSION[2] = { "1.9.1", "1.1" };
  static zipper zc;
  char *t = (char *)malloc(1 << 14), why[200];
  add(&zc, "C/Equator/Presets/x.txt", "x", 1);
  for (int k = 0; k < 2; k++) {
    int n = snprintf(t, 1 << 14, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<EQUATOR_PRESET version=\"%s\" uuid=\"0123456789abcdef0123456789abcdef\" tags=\"Lead\" description=\"made up\">\n  <MODMATRIX>\n"
      "    <CONNECTION source=\"Amp Envelope:0\" dest=\"Oscillator Level:0\" weight=\"1\" mapping=\"0\"/>\n"
      "    <CONNECTION source=\"Bend 1:0\" dest=\"Oscillator Coarse:0\" weight=\"1\" mapping=\"0\"/>\n"
      "    <CONNECTION source=\"Keytracking 1:0\" dest=\"Amp Envelope:4\" weight=\"0.25\" mapping=\"0\"/>\n"
      "    <CONNECTION source=\"Nobody 1:0\" dest=\"Filter 1 Cutoff:0\" weight=\"1\" mapping=\"0\"/>\n  </MODMATRIX>\n"
      "  <KEYTRACKING mode=\"1\">\n    <NODE pitch=\"0\" amount=\"1.0125\"/>\n    <NODE pitch=\"9.99e-05\" amount=\"1\"/>\n    <NODE pitch=\"1\" amount=\"1\"/>\n  </KEYTRACKING>\n", VERSION[k]);
    static const char *const P[][2] = { { "OSC 1Enabled", "1" }, { "OSC 1Level", "1" }, { "OSC 1Waveform", "1" }, { "OSC 1Filter 1", "1" }, { "Filter 1Enabled", "1" }, { "Filter 1CutOff", "1" }, { "Input 1 to Output", "1" }, { "OSC 2Enabled", "0" }, { "OSC 3Enabled", "0" },
      { "Sampler 1Enabled", "0" }, { "Sampler 2Enabled", "0" }, { "NoiseEnabled", "0" }, { "Amp EnvelopeAttack", "0" }, { "Amp EnvelopeDecay", "0.3" }, { "Amp EnvelopeSustain", "1" }, { "Amp EnvelopeRelease", "0.1" }, { "Amp EnvelopeLevel", "0.5" } };
    for (size_t i = 0; i < sizeof P / sizeof *P; i++) n += snprintf(t + n, (size_t)((1 << 14) - n), "  <PARAM id=\"%s\" value=\"%s\"/>\n", P[i][0], P[i][1]);
    n += snprintf(t + n, (size_t)((1 << 14) - n), "  <MacroValues>\n    <Macro:0 Value=\"0.0.5\"/>\n  </MacroValues>\n  <MacroDescriptions>\n    <MacroDescripton:0 Value=\"Glow\"/>\n  </MacroDescriptions>\n</EQUATOR_PRESET>\n");
    add(&zc, k ? "C/Equator/Presets/p2.equatorpreset" : "C/Equator/Presets/p1.equatorpreset", t, (size_t)n);
  }
  free(t);
  const char *man = "<SoundPack name=\"C\">\n<Preset name=\"First\" engine=\"Equator\" path=\"Equator/Presets/p1.equatorpreset\"/>\n<Preset name=\"Old\" engine=\"Equator\" path=\"Equator/Presets/p2.equatorpreset\"/>\n</SoundPack>\n";
  add(&zc, "C/C.manifest", man, strlen(man));
  glow_zip *c = shut(&zc);
  glow_scan *sc = c ? glow_scan_zip(c, "Pack C", 0) : 0;
  const glow_ppack *p = sc && glow_scan_packs(sc) ? glow_scan_pack(sc, 0) : 0;
  OK(p && p->nsounds == 2 && p->sounds[0].preset >= 0 && p->sounds[0].voice && p->sounds[1].preset >= 0, "an Equator 1 preset is for TROPIC too, with a voice of the engine's own to fall back on (%s)", p && p->nskipped ? p->skipped[0].why : "none left out");
  if (!p || p->nsounds != 2) return;
  const glow_scan *shelf[1] = { sc };
  glow_tropic_made made;
  const glow_module *room = mods ? glow_scan_module(mods, 0) : 0;
  glow_sound *kept = room ? glow_tropic_prepare_with(c, &p->sounds[0], shelf, 1, &room, 1, 48000, 1e9, NO_STORE, 0, why, sizeof why) : 0;
  OK(room && !kept && strstr(why, "Quiet: "), "it takes no module: %s", why);
  glow_sound *one = glow_tropic_prepare(c, &p->sounds[0], shelf, 1, 48000, 1e9, NO_STORE, &made, why, sizeof why);
  OK(one != 0, "it is made: %.1f LUFS brought up by %.2f %s", made.lufs, made.gain, one ? "" : why);
  glow_sound *old = glow_tropic_prepare(c, &p->sounds[1], shelf, 1, 48000, 1e9, NO_STORE, 0, why, sizeof why);
  OK(!old && *why, "one of a version nobody plays is not: %s", why);
  old = glow_pack_prepare(c, &p->sounds[1], 1e9, 0, 0, 0, 0);
  OK(old != 0, "and has its voice");
  glow_scan_free(sc); glow_zip_close(c);
  glow_config cfg = { 48000, 0, 0 };
  glow *g = glow_open(&cfg);
  if (!g || !one || !old) { OK(0, "all is there to be played"); return; }
  const int B = glow_names_of(g)->g_builtin_count();
  OK(glow_put(g, 0, one) && glow_put(g, 1, old), "both go into slots");
  glow_set(g, GS_SPACE, 0, 0); glow_set(g, GS_SOUND, 0, (float)B); hear(g, 4736, 48000);
  m3(g, 0x91, 69, 100); hear(g, 24064, 48000);
  OK(fabs(hz - 440) < 1 && loud > 0.01, "it plays: %.2f Hz, rms %.3f", hz, loud);
  m3(g, 0xE1, 0, 64 + 16); hear(g, 24064, 48000);
  OK(fabs(hz - 880) < 3, "and follows the finger by its old name: %.2f Hz", hz);
  m3(g, 0x81, 69, 0); hear(g, 96000 / 128 * 128, 48000); hear(g, 48000, 48000);
  OK(loud < 1e-4, "let go it ends (rms %.6f)", loud);
  glow_close(g);
}

/* SOLO's and TRIO's presets (glow_synth.c): one that a manifest lists, one that lies in the zip by itself */
static void synths(void)
{
  static zipper zd;
  static const char SOLO[] = "<SynthPreset version=\"2.0.0.0\" name=\"made up\">\n<VObjectArray>\n<SynthParamTuple name=\"Saw\" val=\"100 %\" />\n<SynthParamTuple name=\"AmpR\" val=\"50 ms\" />\n"
    "<SynthParamTuple name=\"ModSource0\" val=\"PlBend+\" />\n<SynthParamTuple name=\"PitchMod1\" val=\"48 st\" />\n<VString name=\"PerfName1\" string=\"Darken\" />\n<VString name=\"PerfName2\" string=\"\" />\n</VObjectArray>\n</SynthPreset>\n";
  static const char *const T[][2] = { { "VoiceCount", "1" }, { "UnisonCount", "1" }, { "Amp", "-12 dB" }, { "Level", "0 dB" }, { "AmpA", "2.5 ms" }, { "AmpD", "1 s" }, { "AmpS", "100 %" }, { "AmpR", "50 ms" },
    { "GlobalFxPower", "0" }, { "Osc1Scale", "1 hm" }, { "Osc1Wave", "50 %" }, { "Osc1Level", "100 %" }, { "Osc1Key", "100 %" }, { "Osc2Level", "0 %" }, { "Osc3Level", "0 %" }, { "Filt1Pwr", "off" }, { "Filt2Pwr", "off" },
    { "Mix1Wet", "100 %" }, { "Mix2Wet", "100 %" }, { "ModSource0", "PlBend+" }, { "OscPitchMod1", "48 st" } };
  char trio[4096], why[200];
  int n = snprintf(trio, sizeof trio, "<SynthPreset version=\"2.0.0.0\"><SynthStringState name=\"synth_state\"><Cypher2>\n");
  for (size_t i = 0; i < sizeof T / sizeof *T; i++) n += snprintf(trio + n, sizeof trio - (size_t)n, "<SynthParamTuple name=\"%s\" val=\"%s\" />\n", T[i][0], T[i][1]);
  n += snprintf(trio + n, sizeof trio - (size_t)n, "</Cypher2></SynthStringState></SynthPreset>\n");
  const char *man = "<SoundPack name=\"D\">\n<Preset name=\"LD One\" engine=\"Strobe2\" path=\"Strobe2/Presets/one.Strobe2\"/>\n</SoundPack>\n";
  add(&zd, "D/D.manifest", man, strlen(man));
  add(&zd, "D/Strobe2/Presets/one.Strobe2", SOLO, sizeof SOLO - 1);
  add(&zd, "Mine/BA Two.cypher2", trio, (size_t)n);
  add(&zd, "Mine/Torn.cypher2", "<SynthPreset", 12);
  glow_zip *z = shut(&zd);
  glow_scan *sc = z ? glow_scan_zip(z, "Loose", 0) : 0;
  const glow_ppack *p = sc && glow_scan_packs(sc) == 2 ? glow_scan_pack(sc, 0) : 0, *q = p ? glow_scan_pack(sc, 1) : 0;
  OK(q && p->nsounds == 1 && p->sounds[0].cat == GLOW_CAT_LEAD && p->sounds[0].preset >= 0 && p->sounds[0].page && !strcmp(q->name, "Loose") && q->nsounds == 2 && !strcmp(q->sounds[0].name, "BA Two") && q->sounds[0].cat == GLOW_CAT_BASS,
     "Strobe2 and Cypher2 presets are found, listed in a pack or lying loose");
  if (!q || q->nsounds != 2) return;
  glow_scan *same = glow_scan_zip(z, "D", 0);
  OK(same && glow_scan_packs(same) == 2 && !strcmp(glow_scan_pack(same, 1)->id, "D presets") && !strcmp(glow_scan_pack(same, 1)->sounds[0].id, "D presets/BA Two"), "beside a pack of the zip's name the loose ones have a name of their own");
  if (same) glow_scan_free(same);
  const glow_scan *shelf[1] = { sc };
  glow_sound *none = glow_tropic_prepare(z, &q->sounds[1], shelf, 1, 48000, 1e9, NO_STORE, 0, why, sizeof why);
  OK(!none && *why, "one that is torn off is not made: %s", why);
  glow_config cfg = { 48000, 0, 0 };
  glow *g = glow_open(&cfg);
  if (!g) { OK(0, "an engine opens"); return; }
  const int B = glow_names_of(g)->g_builtin_count();
  for (int k = 0; k < 2; k++) {
    const char *who = k ? "TRIO" : "SOLO";
    glow_tropic_made made;
    glow_sound *s = glow_tropic_prepare(z, k ? &q->sounds[0] : &p->sounds[0], shelf, 1, 44100, 1e9, NO_STORE, &made, why, sizeof why);
    OK(s && made.lufs > -60 && glow_put(g, k, s), "%s: made and put in a slot, %.1f LUFS brought up by %.2f %s", who, s ? made.lufs : 0, s ? made.gain : 0, s ? "" : why);
    if (!s) continue;
    if (!k) OK(!strcmp(glow_names_of(g)->g_sound_macro(B, 0), "DARKEN") && !strcmp(glow_names_of(g)->g_sound_macro(B, 1), "MACRO 2"), "its knobs have the preset's names (%s, %s)", glow_names_of(g)->g_sound_macro(B, 0), glow_names_of(g)->g_sound_macro(B, 1));
    glow_set(g, GS_SPACE, 0, 0); glow_set(g, GS_SOUND, 0, (float)(B + k)); hear(g, 4736, 48000);
    m3(g, 0x91, 69, 100); hear(g, 24064, 48000);
    OK(fabs(hz - 440) < 2 && loud > 0.01, "%s plays, at another rate than it was made for: %.2f Hz, rms %.3f", who, hz, loud);
    m3(g, 0xE1, 0, 64 + 16); hear(g, 24064, 48000);
    OK(fabs(hz - 880) < 5, "%s follows the finger: %.2f Hz", who, hz);
    m3(g, 0xE1, 0, 64); m3(g, 0x81, 69, 0); hear(g, 48000, 48000); hear(g, 48000, 48000);
    OK(loud < 1e-4, "%s ends when it is let go (rms %.6f)", who, loud);
  }
  glow_close(g); glow_scan_free(sc); glow_zip_close(z);
}

/* a set whose two samples take turns (seq_length), one of them silent: every other note sounds, from the zip to the slot */
static void turns(const char *dir, const char *id)
{
  static zipper zt; static uint8_t wav[44 + 2 * 44100]; char line[64], why[200]; size_t n;
  char *t = file(dir, "sampler/key 66.equatorpreset", &n); add(&zt, "T/Equator2/Presets/Turns.equatorpreset", t, n); free(t);
  const char *man = "<SoundPack name=\"T\">\n<Preset name=\"Turns\" engine=\"equator2\" path=\"Equator2/Presets/Turns.equatorpreset\"/>\n</SoundPack>\n";
  add(&zt, "T/T.manifest", man, strlen(man));
  memcpy(wav, "RIFF", 4); le(wav + 4, 36 + 88200, 4); memcpy(wav + 8, "WAVEfmt ", 8); le(wav + 16, 16, 4); le(wav + 20, 1, 2); le(wav + 22, 1, 2);
  le(wav + 24, 44100, 4); le(wav + 28, 88200, 4); le(wav + 32, 2, 2); le(wav + 34, 16, 2); memcpy(wav + 36, "data", 4); le(wav + 40, 88200, 4);
  add(&zt, "S/none.wav", wav, sizeof wav);
  for (int i = 0; i < 44100; i++) le(wav + 44 + 2 * i, (uint32_t)(int32_t)(16000 * sin(6.283185307179586 * 440 * i / 44100)) & 0xffff, 2);
  add(&zt, "S/x.wav", wav, sizeof wav);
  const char *sfz = "<group> seq_length=2 pitch_keycenter=69 lokey=0 hikey=127 loop_mode=loop_continuous loop_start=0 loop_end=44099\n"
                    "<region> sample=x.wav seq_position=1\n<region> sample=none.wav seq_position=2\n";
  add(&zt, "S/x.sfz", sfz, strlen(sfz));
  snprintf(line, sizeof line, "%s S/x.sfz\n", id); add(&zt, "glowsets.txt", line, strlen(line));
  glow_zip *z = shut(&zt);
  glow_scan *sc = z ? glow_scan_zip(z, "Pack T", 0) : 0;
  const glow_ppack *p = sc && glow_scan_packs(sc) ? glow_scan_pack(sc, 0) : 0;
  const glow_scan *shelf[1] = { sc };
  why[0] = 0;
  glow_sound *s = p && p->nsounds ? glow_tropic_prepare(z, &p->sounds[0], shelf, 1, 48000, 1e9, NO_STORE, 0, why, sizeof why) : 0;
  glow_config cfg = { 48000, 0, 0 };
  glow *g = glow_open(&cfg);
  OK(g && s && glow_put(g, 0, s), "a sound whose samples take turns is made %s", why);
  if (!g || !s) return;
  double heard[4];
  glow_set(g, GS_SPACE, 0, 0); glow_set(g, GS_SOUND, 0, (float)glow_names_of(g)->g_builtin_count()); hear(g, 4736, 48000);
  for (int k = 0; k < 4; k++) { m3(g, 0x91, 69, 100); hear(g, 24064, 48000); heard[k] = loud; m3(g, 0x81, 69, 0); hear(g, 48000, 48000); }
  OK((heard[0] > 0.01) != (heard[1] > 0.01) && (heard[0] > 0.01) == (heard[2] > 0.01) && (heard[1] > 0.01) == (heard[3] > 0.01),
     "and every other note is the other sample (rms %.4f, %.4f, %.4f, %.4f)", heard[0], heard[1], heard[2], heard[3]);
  glow_close(g); glow_scan_free(sc); glow_zip_close(z);
}

int main(int argc, char **argv)
{
  if (argc < 3) { printf("tropicslot MADE FOLDER (an empty one, for the store)\n"); return 2; }
  setvbuf(stdout, 0, _IONBF, 0);
  static zipper za, zb;
  static const char ID[] = "a11ce00000004000800000000000 0003";
  char id[33], line[256], why[200];
  size_t n, k = 0;
  for (const char *p = ID; *p; p++) if (*p != ' ') id[k++] = *p;
  id[k] = 0;
  turns(argv[1], id);
  char *t = file(argv[1], "wave/sine.equatorpreset", &n); add(&za, "A/Equator2/Presets/Sine.equatorpreset", t, n); free(t);
  t = file(argv[1], "sampler/key 66.equatorpreset", &n); add(&za, "A/Equator2/Presets/Far.equatorpreset", t, n); free(t);
  /* a third that calls its wave by a name, as presets call the synth's own (in a zip it goes by the name in hex) */
  static const char SEVEN[] = "6469676974616c370000000000000000";
  t = file(argv[1], "wave/sine.equatorpreset", &n); t[n < (1 << 18) ? n : n - 1] = 0;
  { char *w = strstr(t, "<SLOT0 id=\"sine\""), *u = (char *)malloc(n + 32); size_t to = w ? (size_t)(w - t) : 0;
    if (!w) { OK(0, "the made-up preset has a wave to call"); return 1; }
    memcpy(u, t, to); int m = snprintf(u + to, 32, "<SLOT0 id=\"digital_7\""); memcpy(u + to + m, w + 16, n - to - 16);
    add(&za, "A/Equator2/Presets/Named.equatorpreset", u, n + (size_t)m - 16); free(u); free(t); }
  const char *man = "<SoundPack name=\"A\">\n<Preset name=\"Sine\" engine=\"equator2\" path=\"Equator2/Presets/Sine.equatorpreset\"/>\n"
                    "<Preset name=\"Far\" engine=\"equator2\" path=\"Equator2/Presets/Far.equatorpreset\"/>\n"
                    "<Preset name=\"Named\" engine=\"equator2\" path=\"Equator2/Presets/Named.equatorpreset\"/>\n</SoundPack>\n";
  add(&za, "A/A.manifest", man, strlen(man));
  snprintf(line, sizeof line, "%s Pack B\n%s Pack B\n", id, SEVEN); add(&za, "glowneeds.txt", line, strlen(line));
  static uint8_t wav[44 + 2 * 44100];
  memcpy(wav, "RIFF", 4); le(wav + 4, 36 + 88200, 4); memcpy(wav + 8, "WAVEfmt ", 8); le(wav + 16, 16, 4); le(wav + 20, 1, 2); le(wav + 22, 1, 2);
  le(wav + 24, 44100, 4); le(wav + 28, 88200, 4); le(wav + 32, 2, 2); le(wav + 34, 16, 2); memcpy(wav + 36, "data", 4); le(wav + 40, 88200, 4);
  for (int i = 0; i < 44100; i++) le(wav + 44 + 2 * i, (uint32_t)(int32_t)(16000 * sin(6.283185307179586 * 440 * i / 44100)) & 0xffff, 2);
  add(&zb, "S/x.wav", wav, sizeof wav);
  le(wav + 4, 36 + 4096, 4); le(wav + 40, 4096, 4);
  for (int i = 0; i < 2048; i++) le(wav + 44 + 2 * i, (uint32_t)(int32_t)(4000 * sin(6.283185307179586 * i / 2048)) & 0xffff, 2);
  add(&zb, "W/seven.wav", wav, 44 + 4096); snprintf(line, sizeof line, "%s W/seven.wav\n", SEVEN); add(&zb, "glowtables.txt", line, strlen(line));
  const char *sfz = "<region> sample=x.wav pitch_keycenter=69 lokey=0 hikey=127 loop_mode=loop_continuous loop_start=0 loop_end=44099\n";
  add(&zb, "S/x.sfz", sfz, strlen(sfz));
  snprintf(line, sizeof line, "%s S/x.sfz\n", id); add(&zb, "glowsets.txt", line, strlen(line));

  glow_zip *a = shut(&za), *b = shut(&zb);
  if (!a || !b) { OK(0, "the two zips open"); return 1; }
  glow_scan *sa = glow_scan_zip(a, "Pack A", 0), *sb = glow_scan_zip(b, "Pack B", 0);
  const glow_ppack *p = sa && glow_scan_packs(sa) ? glow_scan_pack(sa, 0) : 0;
  OK(p && p->nsounds == 3 && p->nskipped == 0 && p->sounds[0].preset >= 0 && p->sounds[1].preset >= 0 && !p->sounds[1].nz && p->sounds[1].page,
     "a zip's three Equator2 presets are sounds for TROPIC");
  if (!p || p->nsounds != 3) return 1;
  OK(glow_scan_need(sa, id) && !strcmp(glow_scan_need(sa, id), "Pack B") && glow_scan_has(sb, id, 0) && !glow_scan_has(sa, id, 0), "the zip says which other one has the samples");
  const glow_scan *shelf[2] = { sa, sb };
  glow_tropic_made made;
  /* a library's effects, curves and modulators, each into the plain sine */
  static zipper zm;
  static const char MODS[] = "module\tm1\teffect\tQuiet\nslot\t1\t16\t1\nset\tUtility Gain\t0.25\n"
    "module\tm2\tchain\tTwo of them\nroute\t0\nslot\t1\t16\t1\nset\tUtility Gain\t0.25\nslot\t2\t16\t0\nset\tUtility Gain\t0.1\r\n"
    "module\tm3\tcurve\tStandard Full\ntouch\tSTRIKE\nnode\t0\t1\t0\nnode\t1\t1\t0\n"
    "module\tm4\tnobody knows\tWhat\nslot\t1\t16\t1\n"
    "module\tm5\tmodulator\tSteps\nset\tLevel\t1\nnode\t0\t0\t0\nnode\t1\t1\t0\nmodule\tm6\teffect\tNone";
  add(&zm, "glowmodules.txt", MODS, strlen(MODS));
  add(&zm, "Sounds/x.txt", "x", 1);
  glow_zip *zmod = shut(&zm);
  glow_scan *sm = zmod ? glow_scan_zip(zmod, "Pack M", 0) : 0;
  const glow_module *md[5] = { 0 };
  for (int i = 0; sm && i < 5; i++) md[i] = glow_scan_module(sm, i);
  OK(sm && glow_scan_modules(sm) == 5 && !strcmp(md[0]->name, "Quiet") && !strcmp(md[0]->group, "Utility Gain") && !strcmp(md[1]->group, "Effect chains") && !strcmp(md[2]->group, "Touch curves")
     && !strcmp(md[3]->id, "m5") && !strcmp(md[3]->group, "Modulators") && !glow_scan_module(sm, 5), "a zip's modules are listed, but for a kind nobody knows");
  if (!md[4]) return 1;
  glow_tropic_made as_is, with;
  glow_sound_free(glow_tropic_prepare(a, &p->sounds[0], shelf, 1, 48000, 1e9, NO_STORE, &as_is, why, sizeof why));
  double down[3];
  for (int i = 0; i < 3; i++) {
    const glow_module *use[2] = { md[i == 1], md[1] };   /* the effect; the chain; the effect and then the chain in its place */
    glow_sound *s = glow_tropic_prepare_with(a, &p->sounds[0], shelf, 1, use, i == 2 ? 2 : 1, 48000, 1e9, NO_STORE, &with, why, sizeof why);
    down[i] = s ? as_is.lufs - with.lufs : -1;
    glow_sound_free(s);
  }
  OK(down[0] > 1 && fabs(down[1] - down[0]) < 0.01 && fabs(down[2] - down[0]) < 0.01, "an effect that makes it quieter does (%.2f dB), and a chain takes the place of what was there (%.2f, %.2f) %s", down[0], down[1], down[2], why);
  glow_sound *curved = glow_tropic_prepare_with(a, &p->sounds[0], shelf, 1, &md[2], 1, 48000, 1e9, NO_STORE, 0, why, sizeof why);
  OK(curved != 0, "a curve goes in %s", why);
  glow_sound_free(curved);
  curved = glow_tropic_prepare_with(a, &p->sounds[0], shelf, 1, &md[3], 1, 48000, 1e9, NO_STORE, 0, why, sizeof why);
  OK(!curved && strstr(why, "Steps: "), "a modulator that nothing listens to does not: %s", why);
  curved = glow_tropic_prepare_with(a, &p->sounds[0], shelf, 1, &md[4], 1, 48000, 1e9, NO_STORE, 0, why, sizeof why);
  OK(!curved && strstr(why, "None: "), "nor an effect that is none: %s", why);
  glow_sound *none = glow_tropic_prepare(a, &p->sounds[1], shelf, 1, 48000, 1e9, NO_STORE, 0, why, sizeof why);
  OK(!none && strstr(why, "Pack B"), "without that zip it is not made: %s", why);
  none = glow_tropic_prepare(a, &p->sounds[1], shelf, 2, 48000, 1000, NO_STORE, 0, why, sizeof why);
  OK(!none && *why, "nor over its budget: %s", why);
  glow_sound *far = glow_tropic_prepare(a, &p->sounds[1], shelf, 2, 48000, 1e9, NO_STORE, &made, why, sizeof why);
  OK(far && made.bytes >= 88200, "with it it is: %llu bytes, %.1f LUFS brought up by %.2f, load %.3f %s", (unsigned long long)made.bytes, made.lufs, made.gain, made.load, why);
  glow_tropic_made was = made;
  /* the same from a store: the set as a file, read where it lies */
  glow_store *st = glow_store_open(argv[2], 1 << 20, 0);
  glow_tropic_made kept;
  glow_sound *from = glow_tropic_prepare(a, &p->sounds[1], shelf, 2, 48000, 1e9, st, &kept, why, sizeof why);
  OK(from && kept.stored == 88200 && kept.bytes == was.bytes - 88200 + 22050 && kept.lufs == was.lufs && kept.gain == was.gain, "from the store it is the same: %.1f LUFS, %d bytes read there, %d held in memory %s",
     kept.lufs, (int)kept.stored, (int)kept.bytes, why);
  glow_sound *again = glow_tropic_prepare(a, &p->sounds[1], shelf, 2, 48000, 1e9, st, &kept, why, sizeof why);
  OK(again && kept.lufs == was.lufs, "and once more, with the file that is there %s", why);
  glow_sound_free(again); glow_sound_free(from);
  { char path[1400]; int n = 0; const char *q = argv[2]; DIR *d = opendir(q); struct dirent *e;
    while (d && (e = readdir(d)) != 0) if (strstr(e->d_name, ".gset")) { snprintf(path, sizeof path, "%s/%s", q, e->d_name); n++; }
    if (d) closedir(d);
    OK(n == 1 && !strncmp(strrchr(path, '/') + 1, "a11ce000", 8), "one file, called by the set's id (%d)", n);
    FILE *f = fopen(path, "r+b"); if (f) { fseek(f, 12, SEEK_SET); fputs("what?", f); fclose(f); }
    from = glow_tropic_prepare(a, &p->sounds[1], shelf, 2, 48000, 1e9, st, &kept, why, sizeof why);
    OK(from && kept.lufs == was.lufs, "a file that is not what it should be is made again %s", why);
    glow_store *tiny = glow_store_open(q, 1000, 0);
    glow_sound *no = glow_tropic_prepare(a, &p->sounds[1], shelf, 2, 48000, 1e9, tiny, 0, why, sizeof why);
    OK(no != 0, "a store that is too small still reads what is there"); glow_sound_free(no);
    glow_sound_free(from); remove(path);
    OK(!glow_tropic_prepare(a, &p->sounds[1], shelf, 2, 48000, 1e9, tiny, 0, why, sizeof why) && strstr(why, "room"), "but takes nothing new: %s", why);
    glow_store_close(tiny);
    snprintf(path, sizeof path, "%s/old-0.gset", q); f = fopen(path, "wb"); if (f) { for (int i = 0; i < 1000; i++) fwrite(wav, 1, 1024, f); fclose(f); }
    glow_sound_free(far); far = glow_tropic_prepare(a, &p->sounds[1], shelf, 2, 48000, 1e9, st, &was, why, sizeof why);
    OK(far && !(f = fopen(path, "rb")), "an older file makes way for a new one %s", why); }
  glow_sound *sine = glow_tropic_prepare(a, &p->sounds[0], shelf, 2, 44100, 1e9, NO_STORE, &made, why, sizeof why);
  glow_sound *named = glow_tropic_prepare(a, &p->sounds[2], shelf, 1, 48000, 1e9, NO_STORE, 0, why, sizeof why);
    OK(!named && strstr(why, "Pack B"), "a wave called by its name is asked of the zip that has it: %s", why);
    named = glow_tropic_prepare(a, &p->sounds[2], shelf, 2, 48000, 1e9, NO_STORE, &made, why, sizeof why);
    OK(named != 0 && made.gain > 8, "and played from there: faint, %.1f LUFS, brought up by %.1f %s", made.lufs, made.gain, named ? "" : why);
  OK(sine != 0, "and the one of a plain wave: %.1f LUFS brought up by %.2f, load %.3f %s", made.lufs, made.gain, made.load, why);
  const glow_ppack *pb = glow_scan_pack(sb, 0);
  glow_sound *smp = glow_pack_prepare(b, &pb->sounds[0], 1e9, 0, 0, 0, 0);
  glow_scan_free(sa); glow_scan_free(sb); glow_zip_close(a); glow_zip_close(b);   /* (they hold all they play) */

  glow_config cfg = { 48000, 0, 0 };
  glow *g = glow_open(&cfg);
  if (!g || !far || !sine || !smp) { OK(0, "all is there to be played"); return 1; }
  const int B = glow_names_of(g)->g_builtin_count();
  OK(glow_put(g, 0, far) && glow_put(g, 1, sine) && glow_put(g, 2, smp) && glow_put(g, 3, named), "all go into slots, beside a sampled sound");
  glow_set(g, GS_SPACE, 0, 0);
  glow_set(g, GS_SOUND, 0, (float)(B + 2)); hear(g, 4800, 48000);
  m3(g, 0x91, 69, 100); hear(g, 24064, 48000); double want = loud; m3(g, 0x81, 69, 0); hear(g, 48000, 48000);
  glow_set(g, GS_SOUND, 0, (float)B); hear(g, 4736, 48000);
  OK(!strcmp(glow_names_of(g)->g_sound_name(B), "FAR") && !glow_names_of(g)->g_sound_is_kit(B), "its name is there for the screens: %s", glow_names_of(g)->g_sound_name(B));
  m3(g, 0x91, 69, 100); hear(g, 24064, 48000);
  OK(fabs(hz - 440) < 1 && loud > 0.01, "a key plays it, at 48 kHz a sample of 44.1: %.2f Hz, rms %.3f", hz, loud);
  double db = 20 * log10(loud / want);
  OK(fabs(db) < 4, "about as loud as the sampled sound (%.1f dB from it)", db);
  m3(g, 0x81, 69, 0); hear(g, 48000, 48000); glow_set(g, GS_SOUND, 0, (float)(B + 3)); hear(g, 4736, 48000);
  m3(g, 0x91, 69, 100); hear(g, 24064, 48000); db = 20 * log10(loud / want);
  OK(fabs(db) < 4, "and so is the faint one (%.1f dB from it)", db);
  for (int i = 0; i < 40; i++) { glow_midi(g, GLOW_PORT_SCREEN, 0, 1, 0x92, 60 + i % 12, 100); hear(g, 128, 48000); m3(g, 0x92, 48 + i % 12, 90); m3(g, 0x82, 48 + i % 12, 0); m3(g, 0x82, 60 + i % 12, 0); hear(g, 128, 48000); }
  m3(g, 0x81, 69, 0); hear(g, 48000, 48000); hear(g, 4736, 48000);
  OK(loud < 1e-4, "notes let go in the block they began in leave nothing hanging (rms %.6f)", loud);
  glow_set(g, GS_SOUND, 0, (float)B); hear(g, 4736, 48000); m3(g, 0x91, 69, 100); hear(g, 24064, 48000);
  static float s[1024]; int seen = 0, have = glow_snapshot(g, s, 1024);
  for (int v = 0; have && v < 24; v++) seen += s[16 + 8 * v] == 0 && s[17 + 8 * v] == 69 && s[21 + 8 * v] > 0;
  OK(seen == 1, "the picture for the screens has the note (%d)", seen);
  m3(g, 0xE1, 0, 64 + 16); hear(g, 24064, 48000);
  OK(fabs(hz - 880) < 3, "a finger an octave on: %.2f Hz", hz);
  m3(g, 0x92, 69, 100); m3(g, 0x81, 69, 64); hear(g, 48000, 48000);
  OK(fabs(hz - 440) < 1, "the next finger's note has its own bend: %.2f Hz", hz);
  const float lvl = 0.8f;                             /* (the engine tells no track's level back) */
  glow_set(g, GS_LEVEL, 0, 0); hear(g, 48000, 48000); hear(g, 4736, 48000);
  OK(loud < 1e-4, "its track's level is over it (rms %.6f)", loud);
  glow_set(g, GS_LEVEL, 0, lvl); hear(g, 48000, 48000);
  OK(loud > 0.01, "and brings it back (level %.2f, rms %.3f)", lvl, loud);
  m3(g, 0x82, 69, 0); hear(g, 96000 / 128 * 128, 48000); hear(g, 48000, 48000);
  OK(loud < 1e-4, "let go it ends (rms %.6f)", loud);
  for (int i = 0; i < 24; i++) m3(g, 0x91 + i % 15, 40 + i, 90);
  hear(g, 4736, 48000); double many = loud;
  for (int i = 0; i < 24; i++) m3(g, 0x81 + i % 15, 40 + i, 0);
  hear(g, 96000 / 128 * 128, 48000); hear(g, 96000 / 128 * 128, 48000); hear(g, 4736, 48000);
  OK(many > 0.01 && loud < 1e-4, "twenty-four keys at once, and none hangs (rms %.3f, then %.6f)", many, loud);
  glow_set(g, GS_SOUND, 0, (float)(B + 1)); hear(g, 4736, 48000);
  m3(g, 0x91, 69, 100); hear(g, 24064, 48000);
  OK(fabs(hz - 440) < 2 && loud > 0.01, "one made for 44.1 kHz plays right at 48: %.2f Hz, rms %.3f", hz, loud);
  glow_config other = { 44100, 0, 0 };
  OK(glow_reopen(g, &other), "the engine opens again at 44.1 kHz");
  glow_set(g, GS_SOUND, 0, (float)(B + 1)); hear(g, 4736, 44100);
  m3(g, 0x91, 69, 100); hear(g, 24064, 44100);
  OK(fabs(hz - 440) < 2 && loud > 0.01, "and its sounds with it: %.2f Hz, rms %.3f", hz, loud);
  glow_clear(g, 1); hear(g, 4736, 44100); hear(g, 48000, 44100);
  OK(loud < 1e-4 && glow_slot(g, 1) == GLOW_SLOT_EMPTY, "a slot emptied under a held note is silent (rms %.6f)", loud);
  glow_close(g); glow_store_close(st);
  synths();
  equator1(sm); glow_scan_free(sm); glow_zip_close(zmod);
  if (fails) printf("tropicslot: %d FAILED\n", fails); else printf("tropicslot: all passed\n");
  return fails != 0;
}
