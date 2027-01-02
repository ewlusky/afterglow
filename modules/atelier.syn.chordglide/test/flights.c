/* Who flies where, and how smoothly. From the repository's folder:
 *   cc -std=c11 -I modules -o flights modules/atelier.syn.chordglide/test/flights.c -lm && ./flights */
#include "../src/module.c"
#include <stdio.h>
#include <stdlib.h>
static Me *m; static float L[256], R[256]; static int bad;
static float top_jump, last_pos[VOICES], last_vel[VOICES], top_kink; static uint32_t last_age[VOICES];
static void ev(int what, int id, int index, float v) { agm_event e = { what, 0, id, index, v }; say(m, &e); }
static void k(int row, float v) { ev(AGM_KNOB, 0, row, v); }
static void fresh(void) {
  static const float def[K_N] = { 400, 0.5f, 0.45f, 0.4f, 0, 0, 0, 0.2f, 0.15f, 0.1f, 0.2f, 0.4f, 0, 0, 2, 0.7f, 0, 0.06f, 0.8f, 0.6f, 0.8f };
  free(m); m = calloc(1, sizeof *m); open(m, 48000, 0); for (int i = 0; i < K_N; i++) k(i, def[i]);
  top_jump = top_kink = 0; memset(last_age, 0, sizeof last_age);
}
static void run(float sec) {
  for (int n = (int)(sec * 1500 + 0.5f); n > 0; n--) {
    float *out[2] = { L, R }, c[2], view[AGM_VIEW] = { 0 }; agm_io io = { sizeof io, 32, 0, out, c, 0, 0, 0, view }; render(m, &io);
    for (int i = 0; i < AGM_VIEW; i++) if (!(view[i] >= 0 && view[i] <= 1)) { printf("FAIL view[%d] is %g\n", i, view[i]); bad++; return; }
    for (int i = 0; i < VOICES; i++) { Voice *v = &m->v[i]; if (!v->on) { last_age[i] = 0; continue; }
      const float p = v->pos + v->bend_w, s = (p - last_pos[i]) * 1500;
      if (last_age[i] == v->age) { if (fabsf(p - last_pos[i]) > top_jump) top_jump = fabsf(p - last_pos[i]); if (fabsf(s - last_vel[i]) > top_kink) top_kink = fabsf(s - last_vel[i]); last_vel[i] = s; } else last_vel[i] = 0;
      last_pos[i] = p; last_age[i] = v->age; }
  }
}
static void chord(int id, int n, const int *key, int what) { for (int i = 0; i < n; i++) ev(what, id + i, key[i], 0.8f); }
/* the voices held now: age (the order they were born in) and key, such as "1>65 2>69" */
static void expect(const char *name, const char *want) {
  char s[512]; int at = 0; s[0] = 0;
  for (uint32_t a = 1; a <= m->age; a++) for (int i = 0; i < VOICES; i++) if (m->v[i].on && m->v[i].finger >= 0 && m->v[i].age == a) at += snprintf(s + at, sizeof s - at, "%s%u>%.2f", at ? " " : "", a, m->v[i].pos + m->v[i].bend_w);
  const int ok = !strcmp(s, want) && top_jump < 0.5f; bad += !ok;
  printf("%s %-58s %s%s%s  (largest step %.2f semitones, kink %.0f)\n", ok ? "ok  " : "FAIL", name, s, ok ? "" : "  wanted ", ok ? "" : want, top_jump, top_kink);
}
int main(void) {
  static const int C[] = { 60, 64, 67 }, F[] = { 60, 65, 69 }, G7[] = { 59, 62, 65, 67 }, Am[] = { 57, 60, 64 }, one[] = { 72 };
  fresh(); chord(1, 3, C, AGM_NOTE_ON); run(0.5f); expect("a first chord is where it is", "1>60.00 2>64.00 3>67.00");
  chord(1, 3, C, AGM_NOTE_OFF); chord(11, 3, F, AGM_NOTE_ON); run(0.6f); expect("let go, then struck, at the same moment", "1>60.00 2>65.00 3>69.00");
  chord(11, 3, F, AGM_NOTE_OFF); run(0.3f); chord(21, 3, Am, AGM_NOTE_ON); run(0.6f); expect("0.3 s of nothing between", "1>57.00 2>60.00 3>64.00");
  chord(21, 3, Am, AGM_NOTE_OFF); run(1); chord(31, 3, C, AGM_NOTE_ON); run(0.6f); expect("longer than Memory: a new chord", "4>60.00 5>64.00 6>67.00");
  fresh(); chord(1, 3, C, AGM_NOTE_ON); run(0.5f); chord(11, 3, F, AGM_NOTE_ON); chord(1, 3, C, AGM_NOTE_OFF); run(0.6f); expect("struck, then let go, at the same moment", "1>60.00 2>65.00 3>69.00");
  fresh(); chord(1, 3, C, AGM_NOTE_ON); run(0.5f); chord(11, 3, F, AGM_NOTE_ON); run(0.02f); chord(1, 3, C, AGM_NOTE_OFF); run(0.6f); expect("the old chord is let go 20 ms late", "1>60.00 2>65.00 3>69.00");
  fresh(); chord(1, 3, C, AGM_NOTE_ON); run(0.5f); chord(1, 3, C, AGM_NOTE_OFF); for (int i = 2; i >= 0; i--) { ev(AGM_NOTE_ON, 11 + i, F[i], 0.8f); run(0.012f); } run(0.6f); expect("a chord whose notes come 12 ms apart, from the top", "1>60.00 2>65.00 3>69.00");
  fresh(); chord(1, 3, C, AGM_NOTE_ON); run(0.5f); chord(1, 3, C, AGM_NOTE_OFF); chord(11, 4, G7, AGM_NOTE_ON); run(0.6f); expect("three become four: one is born", "1>59.00 2>65.00 3>67.00 4>62.00");
  chord(11, 4, G7, AGM_NOTE_OFF); chord(21, 3, C, AGM_NOTE_ON); run(0.6f); expect("four become three: one is left over", "1>60.00 2>64.00 3>67.00");
  fresh(); chord(1, 3, C, AGM_NOTE_ON); run(0.5f); ev(AGM_NOTE_OFF, 2, 0, 0.5f); run(0.05f); ev(AGM_NOTE_ON, 9, 65, 0.8f); run(0.6f); expect("one finger of a held chord moves", "1>60.00 2>65.00 3>67.00");
  fresh(); chord(1, 3, C, AGM_NOTE_ON); run(0.5f); chord(11, 1, one, AGM_NOTE_ON); run(0.6f); expect("one more finger: the others stay", "1>60.00 2>64.00 3>67.00 4>72.00");
  fresh(); chord(1, 3, C, AGM_NOTE_ON); run(0.5f); chord(11, 3, F, AGM_NOTE_ON); run(0.2f); chord(1, 3, C, AGM_NOTE_OFF); run(0.6f); expect("two chords over each other by 0.2 s", "1>60.00 2>65.00 3>69.00");
  chord(21, 4, G7, AGM_NOTE_ON); run(0.2f); chord(11, 3, F, AGM_NOTE_OFF); run(0.6f); expect("  and on to four notes", "1>59.00 2>65.00 3>67.00 4>62.00");
  chord(31, 3, C, AGM_NOTE_ON); run(0.2f); chord(21, 4, G7, AGM_NOTE_OFF); run(0.6f); expect("  and back to three", "1>60.00 2>64.00 3>67.00");
  chord(41, 3, F, AGM_NOTE_ON); run(0.5f); chord(41, 3, F, AGM_NOTE_OFF); run(0.6f); expect("  another one, let go first: back to the one still held", "1>60.00 2>64.00 3>67.00");
  fresh(); chord(1, 3, C, AGM_NOTE_ON); run(0.5f); for (int i = 0; i < 3; i++) { ev(AGM_NOTE_ON, 11 + i, F[i], 0.8f); run(0.01f); } run(0.2f); chord(1, 3, C, AGM_NOTE_OFF); run(0.6f); expect("over each other, its notes 10 ms apart", "1>60.00 2>65.00 3>69.00");
  fresh(); ev(AGM_NOTE_ON, 50, 36, 0.8f); run(0.3f); chord(1, 3, C, AGM_NOTE_ON); run(0.5f); chord(11, 3, F, AGM_NOTE_ON); run(0.2f); chord(1, 3, C, AGM_NOTE_OFF); run(0.6f); expect("a bass note held below stays", "1>36.00 2>60.00 3>65.00 4>69.00");
  fresh(); chord(1, 3, C, AGM_NOTE_ON); run(0.5f); ev(AGM_NOTE_ON, 11, 71, 0.8f); ev(AGM_NOTE_ON, 12, 74, 0.8f); run(0.6f); expect("two more fingers: the others stay", "1>60.00 2>64.00 3>67.00 4>71.00 5>74.00");
  fresh(); k(K_WHOLE, 1); chord(1, 3, C, AGM_NOTE_ON); run(0.5f); chord(11, 1, one, AGM_NOTE_ON); run(0.6f); expect("Whole Chord, one more finger: all go there", "1>72.00 2>72.00 3>72.00");
  ev(AGM_NOTE_OFF, 11, 0, 0.5f); run(0.6f); expect("  and back to the fingers still down", "1>60.00 2>64.00 3>67.00");
  chord(21, 3, F, AGM_NOTE_ON); run(0.2f); chord(1, 3, C, AGM_NOTE_OFF); run(0.6f); expect("Whole Chord, played over each other by 0.2 s", "1>60.00 2>65.00 3>69.00");
  fresh(); k(K_WAYS, CROSS); chord(1, 3, C, AGM_NOTE_ON); run(0.5f); chord(1, 3, C, AGM_NOTE_OFF); chord(11, 3, F, AGM_NOTE_ON); run(0.6f); expect("Cross: the first was born highest, and is now lowest", "1>60.00 2>65.00 3>69.00");
  fresh(); chord(1, 3, C, AGM_NOTE_ON); run(0.5f); ev(AGM_BEND, 3, 0, 2); run(0.2f); chord(1, 3, C, AGM_NOTE_OFF); chord(11, 3, F, AGM_NOTE_ON); ev(AGM_BEND, 12, 0, -0.5f); run(0.6f); expect("from a bent note to one that is tuned", "1>60.00 2>64.50 3>69.00");
  fresh(); k(K_TRAIL, 100); chord(1, 3, C, AGM_NOTE_ON); run(0.5f); chord(1, 3, C, AGM_NOTE_OFF); chord(11, 3, F, AGM_NOTE_ON); run(0.35f); expect("Trail: the lowest has set off, the highest waits", "1>60.00 2>64.28 3>67.00"); run(1); expect("  and all arrive", "1>60.00 2>65.00 3>69.00");
  fresh(); k(K_TIME, 2000); chord(1, 1, C, AGM_NOTE_ON); run(0.3f); for (int i = 0; i < 12; i++) { ev(AGM_NOTE_OFF, 1 + i, 0, 0.5f); ev(AGM_NOTE_ON, 2 + i, i % 2 ? 48 : 84, 0.8f); run(i < 11 ? 0.25f : 2.5f); } expect("another chord in mid-flight, twelve times", "1>48.00");
  fresh(); k(K_TIME, 10); k(K_MEMORY, 0); chord(1, 3, C, AGM_NOTE_ON); run(0.3f); chord(1, 3, C, AGM_NOTE_OFF); chord(11, 3, F, AGM_NOTE_ON); run(0.1f); top_jump = 0; expect("Time at its shortest", "1>60.00 2>65.00 3>69.00");
  fresh(); k(K_MEMORY, 0); chord(1, 2, C, AGM_NOTE_ON); run(0.3f); chord(1, 2, C, AGM_NOTE_OFF); ev(AGM_NOTE_ON, 11, 62, 0.8f); run(0.02f); ev(AGM_NOTE_ON, 12, 65, 0.8f); run(0.6f); expect("Memory at 0, the second note 20 ms later", "1>62.00 2>65.00");
  fresh(); k(K_WHOLE, 1); ev(AGM_NOTE_ON, 1, 60, 0.8f); run(0.3f); ev(AGM_NOTE_ON, 2, 72, 0.8f); run(0.01f); ev(AGM_NOTE_OFF, 2, 0, 0.5f); run(0.001f); ev(AGM_NOTE_ON, 3, 74, 0.8f); run(0.6f); expect("Whole Chord, a tap and at once another: the held note yields", "1>74.00");
  ev(AGM_NOTE_OFF, 3, 0, 0.5f); run(0.6f); expect("  and gets its voice back", "1>60.00");
  fresh(); chord(1, 1, C, AGM_NOTE_ON); ev(AGM_BEND, 1, 0, NAN); run(0.1f); chord(1, 1, C, AGM_NOTE_OFF); chord(11, 1, one, AGM_NOTE_ON); run(0.6f); expect("a bend that is no number", "1>72.00");
  uint32_t r = 7; fresh();                       /* any hands: no voice is lost, doubled or stuck, and the same again every time */
  for (int w = 0; w < 6; w++) { fresh(); k(K_WAYS, (float)(w % 3)); k(K_WHOLE, (float)(w / 3)); int id[16] = { 0 }, next = 1;
    for (int n = 0; n < 20000; n++) { const int f = (int)(dice(&r) % 16); if (id[f]) { ev(AGM_NOTE_OFF, id[f], 0, 0.5f); id[f] = 0; } else { ev(AGM_NOTE_ON, id[f] = next++, 30 + (int)(dice(&r) % 60), 0.7f); } if (dice(&r) % 3 == 0) run(0.02f);
      if (n % 50 == 0) { run(0.05f); int held = 0, with = 0, all = 0; for (int i = 0; i < 16; i++) { held += m->f[i].held; with += m->f[i].held && voices_of(m, i) > 0; all += m->f[i].held ? voices_of(m, i) : 0; }
        if (held && !with) { printf("FAIL ways %d: %d fingers, %d have a voice, %d voices\n", w, held, with, all); bad++; break; } } }
    for (int f = 0; f < 16; f++) if (id[f]) ev(AGM_NOTE_OFF, id[f], 0, 0.5f);
    run(8); for (int i = 0; i < VOICES + LEAVING; i++) if (m->v[i].on) { printf("FAIL a voice never ends\n"); bad++; break; } }
  printf(bad ? "%d FAILED\n" : "all as it should be\n", bad); return bad != 0;
}
