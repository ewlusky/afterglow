/* AFTERGLOW – the player's checks: MIDI and the panel's keys in, what the engine plays out. Not part of the firmware.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *   cc -O2 -std=c99 -I app -o build/playtest bench/playtest.c app/ag_play.c app/ag_engine.c -lm && build/playtest */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "../app/spk_voice.h"                   /* (SV_CEIL) */
#include "ag_play.h"

static int fails, checks;
static void check(int ok, const char *what) { checks++; if (!ok) { fails++; printf("FAIL %s\n", what); } else printf("ok   %s\n", what); }
static float L[256], R[256];
static void block(void)
{
  agp_block(256);
  ag_block_begin(256); ag_block_voices(0, AG_SPLIT, 0); ag_block_voices(AG_SPLIT, AG_VOICES, 1); ag_block_end(L, R);
}
static int voices_on(int track) { int n = 0; for (int i = 0; i < AG_VOICES; i++) if (ag_st.v_track[i] == track) n++; return n; }
static int has_note(int track, int note) { for (int i = 0; i < AG_VOICES; i++) if (ag_st.v_track[i] == track && ag_st.v_note[i] == note) return 1; return 0; }
static int voice_note(int track) { for (int i = 0; i < AG_VOICES; i++) if (ag_st.v_track[i] == track) return ag_st.v_note[i]; return -1; }
static float voice_field(int track, int which)
{
  for (int i = 0; i < AG_VOICES; i++) if (ag_st.v_track[i] == track) return which == 0 ? ag_st.v_press[i] : which == 1 ? ag_st.v_slide[i] : ag_st.v_pitch[i];
  return -99;
}
static void blocks(int n) { for (int i = 0; i < n; i++) block(); }
static void reset(void)
{
  ag_engine_init(44100.0f); agp_init(44100.0f);
  agp_post(PE_PANIC, 0, 0); blocks(2);
  memset((void *)&agp_set, 0, sizeof agp_set);
  ag_prm.tr[0].sound = 0; ag_prm.tr[1].sound = 21; ag_prm.tr[2].sound = 10; ag_prm.tr[3].sound = 28;
  agp_post(PE_SELECT, 0, 0); blocks(4);
}

int main(void)
{
  char m[160];
  reset();
  /* the FM-1's keys */
  agp_post(PE_KEY, 7, 100); blocks(2);
  check(voices_on(0) == 1 && voice_note(0) == 60, "key 7 (C4) plays C4 on track 1");
  agp_set.key_press = 1; agp_post(PE_KPRESS, 7, 127); blocks(8);
  check(voice_field(0, 0) > 0.8f, "leaning on the key presses the note");
  agp_post(PE_KEY, 7, 0); blocks(2);
  agp_set.octave = 1; agp_post(PE_KEY, 0, 90); blocks(2);
  check(has_note(0, 65), "OCT+ : key 0 plays F4");
  agp_post(PE_KEY, 0, 0); agp_set.octave = 0; blocks(400);
  check(voices_on(0) == 0, "let go: the note ends");

  /* the pad: MPE fingers */
  agp_set.pad_link = 1;
  agp_midi_pad(0xB1, 74, 64); agp_midi_pad(0x91, 62, 80);
  blocks(2);
  check(voices_on(0) == 1 && voice_note(0) == 62, "a finger on channel 2 plays its note");
  agp_midi_pad(0xE1, 0, 72); blocks(4);    /* bend up: (72 << 7) - 8192 = 1024 -> 1024/8192 * 48 = 6 semitones */
  snprintf(m, sizeof m, "its glide bends it (pitch %.2f, want 68)", voice_field(0, 2));
  check(fabsf(voice_field(0, 2) - 68.0f) < 0.05f, m);
  agp_midi_pad(0xB1, 74, 92); blocks(4);   /* slide from 64: +28 / 56 = 0.5 with the pad measuring from the touch */
  agp_set.slide_rel = 1; agp_midi_pad(0xB1, 74, 92); blocks(4);
  snprintf(m, sizeof m, "its slide moves it (slide %.2f, want 0.5)", voice_field(0, 1));
  check(fabsf(voice_field(0, 1) - 0.5f) < 0.02f, m);
  agp_midi_pad(0xD1, 100, 0); blocks(10);
  check(voice_field(0, 0) > 0.7f, "its pressure presses it");
  /* the pad sends a finger's place about every 28 ms: the voice goes there in a line of 20 ms, not in a jump */
  {
    float at[5]; at[0] = voice_field(0, 2);
    agp_midi_pad(0xE1, 0, 80);             /* from 6 semitones up to 12 */
    for (int i = 1; i < 5; i++) { blocks(1); at[i] = voice_field(0, 2); }
    snprintf(m, sizeof m, "a glide between two messages is a line, not a jump (%.2f %.2f %.2f %.2f %.2f)", at[0], at[1], at[2], at[3], at[4]);
    check(at[1] > at[0] + 1.0f && at[1] < at[0] + 2.5f && at[2] > at[1] + 1.0f && at[2] < at[1] + 2.5f && at[3] > at[2] + 1.0f && at[4] == 74.0f, m);
    float sl = voice_field(0, 1);
    agp_midi_pad(0xB1, 74, 64); blocks(1);
    snprintf(m, sizeof m, "and so is a slide (%.2f, then %.2f on its way to 0)", sl, voice_field(0, 1));
    check(voice_field(0, 1) < sl - 0.05f && voice_field(0, 1) > 0.2f, m);
    agp_midi_pad(0xB1, 74, 92); agp_midi_pad(0xE1, 0, 72); blocks(4);
  }
  check(agp_st.fingers == 1, "one finger counted");
  agp_midi_pad(0x81, 62, 0); blocks(2);
  check(agp_st.tm[TM_LIFT] > 0.5f, "a quick lift (still pressing 60 ms before) reads as a fast lift");
  check(agp_st.fingers == 0, "no finger left");
  blocks(600);
  check(voices_on(0) == 0, "the finger's note ends");

  /* a second finger on the same channel number after the first left does not inherit its bend */
  agp_midi_pad(0x91, 64, 80); blocks(2);
  snprintf(m, sizeof m, "a new finger starts unbent (pitch %.2f)", voice_field(0, 2));
  check(fabsf(voice_field(0, 2) - 64.0f) < 0.05f, m);
  agp_midi_pad(0x81, 64, 40); blocks(600);
  agp_midi_pad(0xE3, 0, 72); agp_midi_pad(0x93, 50, 80); blocks(1);
  snprintf(m, sizeof m, "a finger that lands bent sounds bent from the start (pitch %.2f, want 56)", voice_field(0, 2));
  check(fabsf(voice_field(0, 2) - 56.0f) < 0.05f, m);
  agp_midi_pad(0x83, 50, 40); blocks(600);

  /* the bend range: RPN 0 sets it; a CC 6 of its own or one after an NRPN does not */
  {
    static const struct { uint8_t cc[8]; int n; float range; const char *what; } T[] = {
      { { 6, 2 }, 1, 48, "a CC 6 with no RPN chosen leaves the bend range" },
      { { 101, 0, 100, 0, 99, 1, 98, 5 }, 4, 48, "an NRPN chosen after RPN 0 leaves the bend range" },
      { { 6, 3 }, 1, 48, "and so does its CC 6" },
      { { 101, 127, 100, 127, 6, 2 }, 3, 48, "a closed RPN (127 127) leaves the bend range" },
      { { 101, 0, 100, 0, 6, 24 }, 3, 24, "RPN 0 sets the bend range" },
      { { 101, 0, 100, 0, 6, 48 }, 3, 48, "and sets it back" },
    };
    for (int t = 0; t < (int)(sizeof T / sizeof T[0]); t++) {
      for (int i = 0; i < T[t].n; i++) agp_midi_pad(0xB1, T[t].cc[2 * i], T[t].cc[2 * i + 1]);
      agp_midi_pad(0x91, 60, 80); agp_midi_pad(0xE1, 0, 72); blocks(4);   /* an eighth of the range up */
      snprintf(m, sizeof m, "%s (pitch %.2f, want %.2f)", T[t].what, voice_field(0, 2), 60.0f + T[t].range / 8);
      check(fabsf(voice_field(0, 2) - 60.0f - T[t].range / 8) < 0.05f, m);
      agp_midi_pad(0xE1, 0, 64); agp_midi_pad(0x81, 60, 40); blocks(600);
    }
  }

  /* sustain */
  agp_post(PE_SUSTAIN, 1, 0); agp_midi_pad(0x92, 60, 90); blocks(2); agp_midi_pad(0x82, 60, 40); blocks(200);
  check(voices_on(0) == 1, "ARP held: a note lifted rings on");
  agp_post(PE_SUSTAIN, 0, 0); blocks(600);
  check(voices_on(0) == 0, "ARP let go: it ends");

  /* the side button: the next track */
  agp_post(PE_SIDE, 0, 0); blocks(1);
  check(agp_st.sel == 1 && agp_st.say == SAY_SIDE, "side button: track 2");
  agp_midi_pad(0x93, 60, 90); blocks(2);
  check(voices_on(1) == 1, "the pad plays track 2 now");
  agp_midi_pad(0x83, 60, 40);
  agp_post(PE_SELECT, 3, 0); blocks(2);
  /* a kit: the 4 x 4 from its first drum */
  check(agp_grid_n() == 4, "a kit: the pad is a 4 x 4");
  { int32_t g, h, k, o; agp_pad_wants(&g, &h, &k, &o); check(g == 4 && k == 0 && o == 0, "a kit asks the pad for 4 x 4 from C1"); }
  agp_midi_pad(0x94, 36, 100); blocks(2);
  check(voices_on(3) == 1 && voice_note(3) == 36, "the corner pad plays the kick");
  agp_midi_pad(0x84, 36, 0);
  agp_post(PE_KEY, 2, 100); blocks(2);
  check(voice_note(3) == 38 || voices_on(3) == 2, "key 2 plays the snare");
  agp_post(PE_KEY, 2, 0);

  /* the grid */
  agp_post(PE_SELECT, 0, 0); blocks(1);
  agp_set.key = 0; agp_set.scale = 0; agp_set.grid_oct = 0; agp_set.pad_notes = 0;
  check(agp_grid_n() == 5, "a melodic track: 5 x 5");
  check(agp_grid_note(0, 0, 0) == 48 && agp_grid_note(0, 1, 0) == 49 && agp_grid_note(0, 0, 1) == 53, "every note: C3 up, rows a fourth apart");
  agp_set.pad_notes = 1;
  check(agp_grid_note(0, 1, 0) == 50 && agp_grid_note(0, 0, 1) == 57, "scale only: C3 D3 .. the next row from A3");
  agp_set.key = 2; agp_set.scale = 1;
  check(agp_grid_note(0, 0, 0) == 50 && agp_in_scale(53) && !agp_in_scale(54) && agp_is_root(62), "D minor: from D3, F in it, F# not");
  { int32_t g, h, k, o; agp_pad_wants(&g, &h, &k, &o); check(g == 5 && h == 1 && k == 2, "the pad is asked for D, hide mode"); }
  agp_set.key = 0; agp_set.scale = 0; agp_set.pad_notes = 0;
  { float u, v; agp_note_pos(0, 60, 60.0f, &u, &v); snprintf(m, sizeof m, "C4 sits on pad (2, 2) of the 5 x 5 (u %.2f v %.2f)", u, v);
    check(fabsf(u - 2.5f) < 0.01f && fabsf(v - 2.5f) < 0.01f, m); }

  /* track octave */
  agp_set.tr_oct[0] = 1; agp_midi_pad(0x91, 60, 90); blocks(2);
  check(voice_note(0) == 72, "the track's octave +1: the pad's C4 plays C5");
  agp_midi_pad(0x81, 60, 40); agp_set.tr_oct[0] = 0; blocks(400);

  /* a keyboard on channel 1 (AUTO): its wheel bends what it holds */
  agp_set.pad_link = 0; agp_set.mpe = 0;
  agp_midi(0x90, 60, 100); blocks(2);
  check(voices_on(0) == 1, "a keyboard on channel 1 plays");
  agp_midi(0xE0, 0, 127); blocks(4);
  snprintf(m, sizeof m, "its wheel bends 2 semitones (pitch %.2f)", voice_field(0, 2));
  check(fabsf(voice_field(0, 2) - 62.0f) < 0.05f, m);
  agp_midi(0xB0, 64, 127); agp_midi(0x80, 60, 0); blocks(200);
  check(voices_on(0) == 1, "its sustain pedal holds the note");
  agp_midi(0xB0, 64, 0); blocks(600);
  check(voices_on(0) == 0, "pedal up: it ends");

  /* all notes off, panic, and a lost link */
  agp_midi(0x91, 60, 90); agp_midi(0x92, 64, 90); blocks(2);
  agp_midi(0xB0, 123, 0); blocks(600);
  check(voices_on(0) == 0, "ALL NOTES OFF lets everything go");
  agp_set.pad_link = 1; agp_midi_pad(0x91, 60, 90); blocks(2); agp_post(PE_LINK_LOST, 0, 0); blocks(600);
  check(voices_on(0) == 0 && agp_st.fingers == 0, "the pad goes away: its notes end");

  /* a sound changed under a held key: the key's note lets go */
  agp_post(PE_KEY, 7, 100); blocks(2); agp_post(PE_TRACK_OFF, 0, 0); blocks(600);
  check(voices_on(0) == 0, "track off: the held key's note ends");
  agp_post(PE_KEY, 7, 0); blocks(2);
  agp_post(PE_KEY, 7, 100); blocks(2);
  check(voices_on(0) == 1, "and the same key plays again");
  agp_post(PE_KEY, 7, 0); blocks(400);

  /* more fingers than slots: the oldest gives way, nothing hangs */
  for (int i = 0; i < 40; i++) agp_midi_pad(0x90 | (1 + i % 15), 48 + i, 70);
  blocks(2);
  for (int i = 0; i < 40; i++) agp_midi_pad(0x80 | (1 + i % 15), 48 + i, 40);
  blocks(800);
  check(ag_st.voices == 0, "40 fingers on 32 slots and 10 voices: all end");

  /* PLAY: the selected track plays a phrase of its kind (an eighth at 100 BPM = 13230 frames, about 52 blocks) */
  reset();
  agp_post(PE_DEMO, 1, 0); blocks(2);
  check(agp_st.demo == 1 && voices_on(0) == 3, "PLAY on keys: a three-note chord");
  agp_post(PE_DEMO, 0, 0); blocks(800);
  check(agp_st.demo == 0 && voices_on(0) == 0, "PLAY again: the phrase stops and its notes end");
  agp_post(PE_SELECT, 3, 0); agp_post(PE_DEMO, 1, 0); blocks(2);
  check(has_note(3, 36), "a kit's phrase starts with the kick");
  blocks(52 * 4);
  check(has_note(3, 38), "then the snare on the second beat");
  agp_post(PE_PANIC, 0, 0); blocks(800);
  check(agp_st.demo == 0 && ag_st.voices == 0, "panic stops the phrase");
  agp_post(PE_SELECT, 2, 0); agp_post(PE_DEMO, 1, 0); blocks(2);
  snprintf(m, sizeof m, "a bass phrase: one low note (note %d)", voice_note(2));
  check(voices_on(2) == 1 && voice_note(2) <= 48, m);
  agp_post(PE_SELECT, 1, 0); blocks(52 * 8 + 2);
  check(voices_on(1) == 3, "another track picked mid-phrase: the phrase follows it (a pad chord)");
  agp_post(PE_DEMO, 0, 0); blocks(2000);
  check(ag_st.voices == 0, "and stops clean");
  agp_post(PE_SELECT, 0, 0); agp_post(PE_SUSTAIN, 1, 0); agp_post(PE_DEMO, 1, 0); blocks(52 * 3);
  agp_post(PE_DEMO, 0, 0); agp_post(PE_SUSTAIN, 0, 0); blocks(2000);
  check(ag_st.voices == 0, "under SUSTAIN too");

  /* the built-in speaker: one channel, without the lows it cannot play */
  {
    double on = 0, off = 0, lead_on = 0, lead_off = 0, side = 0;
    for (int sp = 0; sp < 2; sp++) {
      reset();
      ag_prm.speaker = sp;
      agp_set.octave = -1; agp_post(PE_SELECT, 2, 0); agp_post(PE_KEY, 0, 100); blocks(20);   /* SUB PRESS at F1 */
      double e = 0, d = 0;
      for (int b = 0; b < 40; b++) { block(); for (int k = 0; k < 256; k++) { e += (double)L[k] * L[k]; d += (double)(L[k] - R[k]) * (L[k] - R[k]); } }
      if (sp) { on = e; side = d; } else off = e;
      agp_post(PE_KEY, 0, 0); agp_set.octave = 0; blocks(200);
      agp_post(PE_SELECT, 0, 0); agp_post(PE_KEY, 19, 100); blocks(20);                       /* AFTERGLOW at C5 */
      e = 0;
      for (int b = 0; b < 40; b++) { block(); for (int k = 0; k < 256; k++) e += (double)L[k] * L[k]; }
      if (sp) lead_on = e; else lead_off = e;
      agp_post(PE_KEY, 19, 0); blocks(600);
    }
    ag_prm.speaker = 0;
    double db = 10.0 * log10((on + 1e-20) / (off + 1e-20)), dl = 10.0 * log10((lead_on + 1e-20) / (lead_off + 1e-20));
    snprintf(m, sizeof m, "speaker: a sub at F1 loses %.1f dB (want over 10), the keys at C5 %.1f dB (want under 3)", -db, -dl);
    check(db < -10.0 && dl > -3.0, m);
    check(side < 1e-12, "speaker: both sides the same");
  }

  /* the speaker's voice (spk_voice.h): never past the ceiling MASTER leaves (ag_prm.room 1, MASTER at its top: SV_CEIL);
     at half MASTER (room 2) the peaks are left alone up to twice that; headphones in or out mid-chord fade from one to
     the other with no step that a click would make */
  {
    float pk[3] = {0, 0, 0}, st_on = 0, st_sw = 0, prev = 0;
    static const int CH[5] = {7, 11, 14, 17, 21};
    for (int pass = 0; pass < 3; pass++) {
      reset();
      ag_prm.speaker = pass > 0; ag_prm.room = pass == 2 ? 2.0f : 1.0f;
      for (int i = 0; i < 5; i++) agp_post(PE_KEY, CH[i], 127);
      blocks(20);
      for (int b = 0; b < 60; b++) {
        block();
        for (int k = 0; k < 256; k++) { float a = fabsf(L[k]) > fabsf(R[k]) ? fabsf(L[k]) : fabsf(R[k]); if (a > pk[pass]) pk[pass] = a; }
      }
      if (pass == 1) {
        prev = L[255];
        for (int b = 0; b < 20; b++) { block(); for (int k = 0; k < 256; k++) { float d = fabsf(L[k] - prev); prev = L[k]; if (d > st_on) st_on = d; } }
        for (int sw = 0; sw < 2; sw++) {
          ag_prm.speaker = sw;                       /* headphones in, then out again */
          for (int b = 0; b < 20; b++) { block(); for (int k = 0; k < 256; k++) { float d = fabsf(L[k] - prev); prev = L[k]; if (d > st_sw) st_sw = d; } }
        }
      }
      for (int i = 0; i < 5; i++) agp_post(PE_KEY, CH[i], 0);
      blocks(600);
    }
    ag_prm.speaker = 0; ag_prm.room = 1.0f;
    printf("  speaker's voice: a chord's peak %.3f in headphones, %.3f on the speaker at MASTER's top, %.3f at half; steps %.4f, %.4f across the jack\n",
           pk[0], pk[1], pk[2], st_on, st_sw);
    snprintf(m, sizeof m, "speaker's voice at MASTER's top: no sample past its ceiling (%.3f, ceiling %.3f)", pk[1], SV_CEIL);
    check(pk[1] <= SV_CEIL + 1e-4f && pk[1] > 0.3f, m);
    snprintf(m, sizeof m, "speaker's voice at half MASTER: never limited harder than at the top, never past twice the ceiling (%.3f)", pk[2]);
    check(pk[2] >= pk[1] - 1e-4f && pk[2] <= 2.0f * SV_CEIL + 1e-4f, m);
    snprintf(m, sizeof m, "headphones in and out mid-chord: a fade, no click (largest step %.4f, %.4f playing)", st_sw, st_on);
    check(st_sw < 2.0f * st_on, m);
  }

  printf("%d of %d checks passed\n", checks - fails, checks);
  return fails != 0;
}
