/* AFTERGLOW for the FM-1 – Smart Chords and the arp (see ag_play.h): ROLI Studio's two note modules, between a touch
 * and the sound engine. Included once, by ag_play.c, after the touches, the grid and the phrase, whose helpers it uses.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * A touch (ag_play.c: a finger, a key) plays through tn_on .. tn_off. Each touch is one of three: direct (its note, as
 * before), a chord (its notes, strummed or at once; engine ids 0x100 + slot * 8 + n) or the arp's (its notes held for
 * the track's arp, which plays them: engine ids 0x400 + (track * 3 + layer) * 16 + a count). The phrase (PLAY) always
 * plays direct.
 *
 * Smart Chords, as Studio's module does it: every note of the key gets the key's own chord on it, stacked in thirds
 * from the scale (a note outside the key: a dominant; no key, CHROMATIC: a major shape), or every note one shape. A
 * pentatonic key takes its chords from the scale it comes from (PENTA MAJ: MAJOR; PENTA MIN and BLUES: MINOR; PENTA
 * NEUT: DORIAN; JAPANESE: LYDIAN; RYUKYU: MAJOR), and SPANISH 8 from LOCRIAN, seven of its eight. WHOLE TONE and
 * ARABIC A, six and eight notes, stack their own: augmented chords on every step, diminished ones on every step.
 *
 * The arp, as Studio's module does it: three layers, each a Euclidean rhythm (steps, hits, an offset that turns the
 * pattern later, a step's length) playing the held notes in a pattern of its own; the second layer an octave down, the
 * third an octave up; each note held up to its layer's next hit (99 % of the way: tied). The ten presets are Studio's
 * own (its Presets folder, ROLIArpeggiator files). Three of them prove how the offset turns: "2 Part 16ths", "2 Part
 * Linear" and "3 Part Linear" have layers whose hits add up to every step, and they fill the steps exactly once when
 * step i is a hit of E(k, n) turned by o where ((i - o) * k) mod n < k – and with no other rule tried.
 *
 * The time: a clock of 96 ticks a beat at the tempo, and every arp's layers step on it; an arp that starts while
 * another plays joins its grid. Notes start at a block's edge (a block late at the most, never drifting).
 * No `double`, no maths library, no integer division: everything here runs in the audio interrupt but the
 * functions for the screen (agp_arp_layer, agp_arp_pattern, agp_degree_chord, agp_chord_name, agp_numeral), which only
 * read. */

/* ================================================================ names ========================================= */
const char *const AGC_TYPE_NAME[AGC_TYPES] = { "SMART", "MAJOR", "MINOR", "DIM", "HALF DIM", "AUG", "SUS2", "SUS4" };
const char *const AGC_CPLX_NAME[AGC_CPLX] = { "FIFTH", "TRIAD", "SEVENTH", "NINTH", "ELEVENTH", "DYNAMIC" };
const char *const AGA_PAT_NAME[AGA_PATS] = { "PRESET", "UP", "DOWN", "UP DOWN", "DOWN UP", "UP UP DOWN", "DOWN DOWN UP",
                                            "AS PLAYED", "RANDOM", "PERMUTE" };
const char *const AGA_PRESET_NAME[AGA_PRESETS] = { "BASIC 16THS", "BASIC TRIPLETS", "2 PART 16THS", "2 PART DOTTED",
  "2 PART LINEAR", "2 PART DESCENDING", "3 PART LINEAR", "MY TRIPLETS", "TRIPLET MARCH", "WONKY RHYTHM" };

/* ================================================================ Studio's presets ============================== */
/* Per layer: steps, hits, offset, a step in 96ths of a beat (Studio's timePreset: 7 = a dotted eighth, 72; 8 = an
   eighth, 48; 9 = an eighth triplet, 32; 11 = a sixteenth, 24; 12 = a sixteenth triplet, 16), the pattern (Studio's
   patternType + 1). Every layer of every preset: note length 0.99, tied, one octave; the second -12, the third +12. */
typedef struct { uint8_t n, k, off, len, pat; } alayer;
static const alayer APRE[AGA_PRESETS][AGA_LAYERS] = {
  { { 16, 16, 0, 24, AGA_UPDOWN }, { 16, 0, 0, 24, AGA_UPDOWN }, { 16, 0, 0, 24, AGA_UPDOWN } },           /* Basic 16ths */
  { { 24, 24, 0, 32, AGA_UPDOWN }, { 16, 0, 0, 24, AGA_UPDOWN }, { 16, 0, 0, 24, AGA_UPDOWN } },           /* Basic Triplets */
  { { 16, 12, 3, 24, AGA_DOWNUP }, { 16, 4, 0, 24, AGA_UPDOWN }, { 16, 0, 0, 24, AGA_UPDOWN } },           /* 2 Part 16ths */
  { { 16, 16, 0, 72, AGA_UPDOWN }, { 16, 16, 0, 48, AGA_UPDOWN }, { 16, 0, 0, 24, AGA_UPDOWN } },          /* 2 Part Dotted */
  { { 16, 11, 0, 24, AGA_UPDOWN }, { 16, 5, 13, 24, AGA_UPDOWN }, { 16, 0, 8, 24, AGA_UPDOWN } },          /* 2 Part Linear */
  { { 16, 12, 2, 24, AGA_DOWNUP }, { 16, 12, 3, 24, AGA_DOWNUP }, { 16, 0, 2, 24, AGA_DOWNUP } },          /* 2 Part Descending */
  { { 16, 10, 5, 24, AGA_UPDOWN }, { 16, 3, 0, 24, AGA_UPDOWN }, { 16, 3, 8, 24, AGA_UPDOWN } },           /* 3 Part Linear */
  { { 24, 24, 0, 32, AGA_DOWNUP }, { 24, 4, 0, 32, AGA_UPDOWN }, { 24, 6, 1, 16, AGA_PERMUTE } },          /* My Triplets */
  { { 24, 20, 5, 32, AGA_DOWNDOWNUP }, { 24, 4, 0, 16, AGA_UPUPDOWN }, { 24, 0, 8, 32, AGA_DOWNUP } },     /* Triplet March */
  { { 16, 11, 0, 24, AGA_DOWNUP }, { 16, 8, 0, 72, AGA_DOWNUP }, { 24, 8, 2, 32, AGA_DOWN } } };           /* Wonky Rhythm */
static const int8_t ALAYER_TR[AGA_LAYERS] = { 0, -12, 12 };
#define AR_PPQ 96
#define AR_CYCLE 288                                   /* ticks round which every step length fits (3 beats) */

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* E(k, n) turned o steps later: bit i set when ((i - o) * k) mod n < k (an accumulator: no divide) */
static uint32_t eu_bits(int n, int k, int o)
{
  if (n < 1 || k <= 0) return 0;
  if (n > 32) n = 32;
  if (k >= n) return n >= 32 ? 0xFFFFFFFFu : (1u << n) - 1u;
  int j = -o; while (j < 0) j += n; while (j >= n) j -= n;
  int acc = 0; for (int i = 0; i < j; i++) { acc += k; if (acc >= n) acc -= n; }
  uint32_t b = 0;
  for (int i = 0; i < n; i++) { if (acc < k) b |= 1u << i; acc += k; if (acc >= n) acc -= n; }
  return b;
}
/* DENSITY: 50 = the preset's hits; under it fewer (the first layer keeps one), over it more, up to every step */
static int arp_hits(int k, int n, int layer, int d)
{
  int h;
  if (d < 50) { h = (int)((float)k * (float)d * 0.02f + 0.5f); if (layer == 0 && k > 0 && h < 1) h = 1; }
  else h = (int)((float)k + (float)(n - k) * (float)(d - 50) * 0.02f + 0.5f);
  return clampi(h, 0, n);
}
static int arp_preset(int t) { return clampi(agp_set.arp[t & 3].preset, 0, AGA_PRESETS - 1); }
/* (0.7) the ARP screen moves a layer on from the preset: hits added or taken off (after DENSITY), the hits turned later */
int agp_arp_layer(int t, int l, int32_t *steps, uint32_t *hits, int32_t *tr, int32_t *len)
{
  const agp_arp_t *A = &agp_set.arp[t & 3];
  l = clampi(l, 0, AGA_LAYERS - 1);
  const alayer *L = &APRE[arp_preset(t)][l];
  int k = clampi(arp_hits(L->k, L->n, l, clampi(A->density, 0, 100)) + clampi(A->lhits[l], -32, 32), 0, L->n);
  int o = L->off + clampi(A->lturn[l], 0, 31);
  while (o >= L->n) o -= L->n;
  *steps = L->n; *hits = eu_bits(L->n, k, o); *tr = up_kit(t) ? 0 : ALAYER_TR[l]; *len = L->len;
  return *hits != 0;
}

int agp_arp_pattern(int t, int l)
{
  int pat = agp_set.arp[t & 3].pattern;
  return pat <= AGA_PRESET || pat >= AGA_PATS ? APRE[arp_preset(t)][clampi(l, 0, AGA_LAYERS - 1)].pat : pat;
}

/* ================================================================ chords ======================================== */
/* a shape's six notes from its root: root, third, fifth, seventh, ninth, eleventh (SMART's row: a note outside the key) */
static const int8_t SHAPE[AGC_TYPES][6] = {
  { 0, 4, 7, 10, 14, 17 },                           /* a dominant */
  { 0, 4, 7, 11, 14, 18 },                           /* MAJOR: maj7, maj9, #11 */
  { 0, 3, 7, 10, 14, 17 },                           /* MINOR */
  { 0, 3, 6, 9, 14, 17 },                            /* DIM: dim7 */
  { 0, 3, 6, 10, 14, 17 },                           /* HALF DIM: m7b5 */
  { 0, 4, 8, 10, 14, 18 },                           /* AUG */
  { 0, 2, 7, 10, 14, 21 },                           /* SUS2 (its ninth: the second again, an octave up) */
  { 0, 5, 7, 10, 14, 21 } };                         /* SUS4 */
#define CH_MAX 8                                     /* a chord's notes, its bass with them */
static int chord_scale(void)                         /* the scale a key's chords come from, of 6 to 8 notes (AGP_CHROMATIC: none) */
{
  static const uint8_t FROM[AGP_SCALES] = { 0, 1, 2, 3, 4, 5, 0, 1, 1, 9, 10, 11, 12, 2, 14, 15, 10, 0, 11 };
  return FROM[sc_id()];
}
static int scale_deg(int cs, int pc)                 /* pc's degree in the scale cs, or -1 */
{
  for (int i = 0; i < SC_N[cs]; i++) if (SC_IV[cs][i] == pc) return i;
  return -1;
}
/* tone k (0 root, 1 third .. 5 eleventh) of the chord on degree i, from its root. Every other note of the scale; past
   the seventh the notes next to the root and to the third, an octave up, however many notes the scale has */
static int stack_iv(int cs, int i, int k)
{
  static const uint8_t ON[3][6] = { { 0, 2, 4, 5, 7, 9 }, { 0, 2, 4, 6, 8, 10 }, { 0, 2, 4, 6, 9, 11 } };
  int N = SC_N[cs], idx = i + ON[N - 6][k], o = 0;
  while (idx >= N) { idx -= N; o += 12; }
  return SC_IV[cs][idx] + o - SC_IV[cs][i];
}
static int cplx_tones(int cx, int *tone)             /* the tones a complexity takes -> how many */
{
  if (cx == AGC_FIFTH) { tone[0] = 0; tone[1] = 2; return 2; }
  int n = clampi(cx, AGC_TRIAD, AGC_ELEVENTH) + 2;
  for (int k = 0; k < n; k++) tone[k] = k;
  return n;
}
/* the chord a note gets on track t: its intervals from the note (ascending) -> how many; *deg its degree or -1 */
static int chord_ivs(int t, int note, int cx, int *iv, int *deg)
{
  const agp_chords_t *c = &agp_set.ch[t & 3];
  int type = clampi(c->type, 0, AGC_TYPES - 1), tone[6], n = cplx_tones(cx, tone), cs = chord_scale(), i = -1;
  *deg = -1;
  if (type == AGC_SCALE && cs != AGP_CHROMATIC) i = scale_deg(cs, mod12(note - agp_set.key));
  for (int k = 0; k < n; k++)
    iv[k] = i >= 0 ? stack_iv(cs, i, tone[k]) : SHAPE[type == AGC_SCALE && cs == AGP_CHROMATIC ? AGC_MAJOR : type][tone[k]];
  if (i >= 0) *deg = i;
  return n;
}
static uint32_t ivs_pack(const int *iv, int n) { uint32_t p = 0; for (int k = 0; k < n && k < 6; k++) p |= (uint32_t)(iv[k] & 31) << (5 * k); return p; }
static int ivs_get(uint32_t p, int k) { return (int)((p >> (5 * k)) & 31u); }

static void sort_i(int *v, int n) { for (int i = 1; i < n; i++) { int x = v[i], j = i - 1; while (j >= 0 && v[j] > x) { v[j + 1] = v[j]; j--; } v[j + 1] = x; } }
static float f_absf(float x) { return x < 0 ? -x : x; }

/* AUTO INVERT: of the chord's inversions, an octave either way, the one nearest the chord before (every note to its
   nearest, both ways), kept within nine semitones of where the chord stands as played (its middle) */
static int ch_prev[AG_TRACKS][6], ch_prev_n[AG_TRACKS];
static void voice_lead(int t, int *v, int m)
{
  int np = ch_prev_n[t];
  if (np <= 0 || m <= 1) return;
  float c0 = 0; for (int j = 0; j < m; j++) c0 += (float)v[j];
  c0 *= 1.0f / (float)m;
  int best[6], have = 0; float bc = 1e9f;
  for (int inv = 0; inv < m; inv++)
    for (int o = -1; o <= 1; o++) {
      int cand[6]; float cc = 0, cost;
      for (int j = 0; j < m; j++) { int q = j + inv, w = q >= m ? q - m : q; cand[j] = v[w] + (q >= m ? 12 : 0) + 12 * o; cc += (float)cand[j]; }
      cc *= 1.0f / (float)m;
      if (cc - c0 > 9.0f || c0 - cc > 9.0f) continue;
      cost = 0.6f * f_absf(cc - c0);
      for (int j = 0; j < m; j++) { int d = 999; for (int k = 0; k < np; k++) { int e = cand[j] - ch_prev[t][k]; if (e < 0) e = -e; if (e < d) d = e; } cost += (float)d; }
      for (int k = 0; k < np; k++) { int d = 999; for (int j = 0; j < m; j++) { int e = cand[j] - ch_prev[t][k]; if (e < 0) e = -e; if (e < d) d = e; } cost += (float)d; }
      if (cost < bc) { bc = cost; for (int j = 0; j < m; j++) best[j] = cand[j]; have = 1; }
    }
  if (!have) return;
  for (int j = 0; j < m; j++) v[j] = best[j];
  sort_i(v, m);
}
/* FOUR VOICES: the root in the bass and three voices over it, led by what a teacher of harmony marks. The fourth voice of
   a triad doubles the root, or a perfect fifth, or a minor third (a major one only where the rest is worse); a seventh has its four; a ninth leaves its fifth out,
   an eleventh its fifth and one more. The bass stands 3 to 12 semitones under the others, neighbours above it at most 12
   apart. Of all the places the voices can take, the one with the least wrong with it: two voices moving in parallel
   fifths or octaves (8), a voice crossing where its neighbour just was (3), two arriving on a fifth or octave the same way
   (2), a leap over 8 semitones (1). Then the least motion, and a pull to where the chord was played, which it never
   leaves by more than nine semitones. */
static int hollow(int d) { d = mod12(d < 0 ? -d : d); return d == 0 || d == 7; }
static int four_voices(int t, int note, const int *iv, int m, int *v)
{
  int up[3][3], nu = 0, np = ch_prev_n[t], best = 1 << 30, have = 0, bright = -1;
  const int *P = ch_prev[t];
  if (m == 3) {
    int dbl[3], nd = 0;
    dbl[nd++] = 0; if (iv[2] == 7) dbl[nd++] = 7; dbl[nd++] = iv[1];
    bright = iv[1] == 4 ? nd - 1 : -1;
    for (; nu < nd; nu++) { up[nu][0] = iv[1]; up[nu][1] = iv[2]; up[nu][2] = dbl[nu]; }
  } else {
    int a = iv[1], b = iv[2], c = iv[3];                    /* a seventh; a ninth: 3 7 9; an eleventh: 7 11 and the third (the
                                                               ninth, where a major third would rub against the eleventh) */
    if (m == 5) b = iv[4];
    if (m >= 6) { b = iv[5]; if (iv[1] == 4 && iv[5] == 17) a = iv[4]; }
    up[0][0] = a; up[0][1] = b; up[0][2] = c; nu = 1;
  }
  for (int u = 0; u < nu; u++)
    for (int k = 0; k < 54; k++) {
      int c[4], q = k >= 27 ? k - 27 : k, sum = 0, rank = 0, move = 0;
      c[0] = k >= 27 ? note : note - 12;
      for (int j = 0; j < 3; j++) {
        int o = 0; while (q >= (j == 0 ? 9 : j == 1 ? 3 : 1)) { q -= j == 0 ? 9 : j == 1 ? 3 : 1; o++; }
        c[1 + j] = note + mod12(up[u][j]) + 12 * (o - 1); sum += c[1 + j];
      }
      sort_i(c + 1, 3);
      int off = sum - 3 * (note + 6); if (off < 0) off = -off;
      if (off > 27 || c[1] - c[0] < 3 || c[1] - c[0] > 12 || c[2] == c[1] || c[3] == c[2] || c[2] - c[1] > 12 || c[3] - c[2] > 12) continue;
      if (np == 4) {
        int leap = 0, cross = 0, same = 0, par = 0;
        for (int i = 1; i < 4; i++) { int d = c[i] - P[i]; if (d < 0) d = -d; move += d; if (d > 8 && d != 12) leap = 1; }
        for (int i = 0; i < 3; i++) if (c[i] >= P[i + 1] || c[i + 1] <= P[i]) cross = 1;
        for (int i = 0; i < 3; i++) for (int j = i + 1; j < 4; j++) {
          int di = c[i] - P[i], dj = c[j] - P[j];
          if (!hollow(c[j] - c[i]) || !((di > 0 && dj > 0) || (di < 0 && dj < 0))) continue;
          if (hollow(P[j] - P[i])) par = 1; else same = 1;
        }
        rank = 8 * par + 3 * cross + 2 * same + leap + (u == bright ? 4 : 0);
      }
      int cost = rank * 1000 + 10 * move + 2 * off;
      if (cost < best) { best = cost; have = 1; for (int j = 0; j < 4; j++) v[j] = c[j]; }
    }
  return have ? 4 : 0;
}
/* the notes a touch of note on track t sounds as a chord -> how many (ascending, the bass first); the chord for the
   screen into *iv / *m / *deg. force (0.6, the CHORDS screen): 2..4 a triad, a seventh, a ninth whatever COMPLEXITY says */
static int chord_build(int t, int note, float vel, int force, int *out, int *ivo, int *mo, int *deg)
{
  const agp_chords_t *c = &agp_set.ch[t & 3];
  int cx = force >= 2 ? clampi(force - 1, AGC_TRIAD, AGC_NINTH) : clampi(c->cplx, 0, AGC_CPLX - 1), iv[6], v[CH_MAX], n = 0;
  if (cx == AGC_DYNAMIC) cx = vel < 0.4f ? AGC_TRIAD : vel < 0.75f ? AGC_SEVENTH : AGC_NINTH;
  int m = chord_ivs(t, note, cx, iv, deg);
  for (int j = 0; j < m; j++) { v[j] = note + iv[j]; ivo[j] = iv[j]; }
  *mo = m;
  int four = c->invert == 2 && m >= 3 ? four_voices(t, note, iv, m, v) : 0;
  if (four) m = four; else if (c->invert) voice_lead(t, v, m);
  for (int j = 0; j < m; j++) ch_prev[t][j] = v[j];
  ch_prev_n[t] = m;
  if (c->bass) out[n++] = note - 12;
  for (int j = 0; j < m; j++) out[n++] = v[j];
  for (int j = 0; j < n; j++) out[j] = clamp_note(out[j]);
  sort_i(out, n);
  int k = 0;                                         /* (no note twice) */
  for (int j = 0; j < n; j++) if (!k || out[j] != out[k - 1]) out[k++] = out[j];
  return k;
}
static void chord_said(int t, int note, const int *iv, int m, int deg, int bass)   /* the chord heard, for the screen */
{
  agp_st.ch_track = t; agp_st.ch_root = note; agp_st.ch_deg = deg; agp_st.ch_m = m; agp_st.ch_bass = bass;
  agp_st.ch_ivs = ivs_pack(iv, m);
  agp_st.ch_n = agp_st.ch_n + 1u;
}

/* ---- for the screen --------------------------------------------------------------------------------------------- */
int agp_degree_chord(int t, int d, int32_t *root_pc, uint32_t *ivs)
{
  const agp_chords_t *c = &agp_set.ch[t & 3];
  int type = clampi(c->type, 0, AGC_TYPES - 1), cx = clampi(c->cplx, 0, AGC_CPLX - 1), iv[6], deg, cs = chord_scale();
  if (cx == AGC_DYNAMIC) cx = AGC_SEVENTH;
  if (d < 0 || d > 6) return 0;
  int sc = type == AGC_SCALE ? cs : sc_id();   /* a shape: on the key's own notes */
  if (sc == AGP_CHROMATIC) sc = 0;                   /* (CHROMATIC: shown on the major scale's) */
  if (d >= SC_N[sc]) return 0;
  int note = 60 + agp_set.key + SC_IV[sc][d];
  int m = chord_ivs(t, note, cx, iv, &deg);
  *root_pc = mod12(note);
  *ivs = ivs_pack(iv, m);
  return m;
}
int agp_scr_chord(int t, int d, int cx, int32_t *note, uint32_t *ivs)
{
  int iv[6], deg, cs = chord_scale();
  if (up_kit(t) || d < 0 || d > 6) return 0;
  if (cs == AGP_CHROMATIC) cs = 0;                   /* (CHROMATIC: the major scale's degrees) */
  if (d >= SC_N[cs]) return 0;                       /* (WHOLE TONE has six) */
  int root = clamp_note(48 + 12 * agp_set.grid_oct + agp_set.key + SC_IV[cs][d] + 12 * oct_of(t));
  int m = chord_ivs(t, root, clampi(cx - 1, AGC_TRIAD, AGC_NINTH), iv, &deg);
  *note = root; *ivs = ivs_pack(iv, m);
  return m;
}
int agp_strings(int t, int32_t *out, int max)
{
  int32_t root; uint32_t ivs, n0; int m, n = 0, pcs = 0;
  do {                                               /* (the last chord heard, read whole: the audio writes it) */
    n0 = agp_st.ch_n; root = agp_st.ch_root; ivs = agp_st.ch_ivs; m = agp_st.ch_m;
  } while (n0 != agp_st.ch_n);
  if (up_kit(t)) return 0;
  if (root < 0 || m < 2) m = agp_scr_chord(t, 0, 2, &root, &ivs);
  for (int k = 0; k < m && k < 6; k++) pcs |= 1 << mod12(ivs_get(ivs, k));
  int base = 60 + 12 * agp_set.grid_oct + agp_set.key + 12 * oct_of(t);
  for (int p = base; p <= base + 24 && n < max; p++) if (pcs >> mod12(p - root) & 1) out[n++] = clamp_note(p);
  return n;
}
static int key_flats(void)                           /* the key's chords are spelt with flats (C minor: Eb Ab Bb) */
{
  static const int8_t PARENT[AGP_SCALES] = { 0, 3, -2, -4, 5, 3, 0, 3, 3, 0, -5, 1, 0, -2, 3, 8, -5, 0, 1 };   /* the major scale it comes from */
  int k = mod12(agp_set.key), p = mod12(k + PARENT[sc_id()] + 12);
  if (k == 1 || k == 3 || k == 6 || k == 8 || k == 10) return 0;   /* (a key named with a sharp keeps its sharps) */
  return p == 5 || p == 10 || p == 3 || p == 8 || p == 1;
}
static void s_cat(char *o, int *at, int max, const char *s) { while (*s && *at < max - 1) o[(*at)++] = *s++; o[*at] = 0; }
void agp_chord_name(int r, uint32_t ivs, int n, char *out)
{
  static const char *const FL[12] = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
  int at = 0, third = n > 1 ? ivs_get(ivs, 1) : 0, fifth = n > 2 ? ivs_get(ivs, 2) : 0, sev = n > 3 ? ivs_get(ivs, 3) : 0;
  int nin = n > 4 ? ivs_get(ivs, 4) : 0, ele = n > 5 ? ivs_get(ivs, 5) : 0;
  const char *q = "";
  r = mod12(r);
  out[0] = 0;
  s_cat(out, &at, 16, key_flats() ? FL[r] : AGP_KEY_NAME[r]);
  if (n == 2) {                                      /* a fifth: two notes (its own name when it is not a plain fifth) */
    s_cat(out, &at, 16, third == 7 ? "5" : third == 6 ? "(b5)" : "(#5)");
    return;
  }
  if (n < 3) return;
  int maj = third == 4, min = third == 3, sus = third == 2 || third == 5;
  if (n == 3) {
    q = maj ? (fifth == 8 ? "aug" : fifth == 6 ? "(b5)" : "") : min ? (fifth == 6 ? "dim" : fifth == 8 ? "m(#5)" : "m")
      : third == 2 ? "sus2" : "sus4";
    s_cat(out, &at, 16, q);
    return;
  }
  /* a seventh and on: the highest plain tone of 7, 9, 11 (13: a sus chord's sixth tone) names it; an altered ninth
     or eleventh is added after it (C7b9, Fmaj9#11) */
  const char *top = "7", *e9 = "", *e11 = "";
  if (n >= 5) e9 = nin == 13 ? "b9" : nin == 15 ? "#9" : "";
  if (n == 5 && nin == 14) top = "9";
  if (n >= 6) {
    if (ele == 21) top = "13";
    else if (ele == 18) { top = nin == 14 ? "9" : "7"; e11 = "#11"; }
    else top = "11";
  }
  if (min && fifth == 6 && sev == 9) { s_cat(out, &at, 16, "dim"); s_cat(out, &at, 16, top); }
  else if (min && fifth == 6) { s_cat(out, &at, 16, "m"); s_cat(out, &at, 16, top); s_cat(out, &at, 16, "b5"); }
  else if (maj && fifth == 8) { s_cat(out, &at, 16, sev == 11 ? "maj" : "aug"); s_cat(out, &at, 16, top); if (sev == 11) s_cat(out, &at, 16, "#5"); }
  else if (maj && fifth == 6) { s_cat(out, &at, 16, sev == 11 ? "maj" : ""); s_cat(out, &at, 16, top); s_cat(out, &at, 16, "b5"); }
  else if (sus) { s_cat(out, &at, 16, top); s_cat(out, &at, 16, third == 2 ? "sus2" : "sus4"); }
  else if (min && sev == 11) { s_cat(out, &at, 16, "m(maj"); s_cat(out, &at, 16, top); s_cat(out, &at, 16, ")"); }
  else { s_cat(out, &at, 16, min ? "m" : sev == 11 ? "maj" : ""); s_cat(out, &at, 16, top); }
  s_cat(out, &at, 16, e9);
  s_cat(out, &at, 16, e11);
}
void agp_numeral(int d, uint32_t ivs, int n, char *out)
{
  static const char *const UP[7] = { "I", "II", "III", "IV", "V", "VI", "VII" };
  static const char *const LO[7] = { "i", "ii", "iii", "iv", "v", "vi", "vii" };
  int at = 0, third, fifth;
  if (n == 2) { fifth = ivs_get(ivs, 1); third = fifth == 6 ? 3 : 4; }   /* (a fifth alone: by the fifth) */
  else { third = n > 1 ? ivs_get(ivs, 1) : 4; fifth = n > 2 ? ivs_get(ivs, 2) : 7; }
  d = clampi(d, 0, 6);
  out[0] = 0;
  s_cat(out, &at, 8, third == 3 ? LO[d] : UP[d]);
  if (third == 3 && fifth == 6) s_cat(out, &at, 8, "o");
  else if (third == 4 && fifth == 8) s_cat(out, &at, 8, "+");
}

/* ================================================================ touches through the modules ================== */
enum { MD_FREE, MD_DIRECT, MD_CHORD, MD_ARP };
typedef struct {
  uint8_t mode, track, n, src;
  uint8_t cx;                                        /* (0.6) what it was asked to be (tn_on's cx) */
  uint8_t started;                                   /* bit j: note j sounds (a strum starts them one by one) */
  int16_t root;                                      /* the note the touch played */
  int8_t note[CH_MAX];
  int8_t from[CH_MAX]; float slide_in; uint32_t before; /* the note of the chord before that note j slides in from, in so many
                                                        seconds (0: it is just played), and that chord's age (ag_note_on_from) */
  int32_t wait[CH_MAX];                              /* frames until note j starts */
  float vel, bend, press, slide;
#ifdef AG_TWO
  uint8_t two;                                       /* it plays the track's second sound */
#endif
#ifdef AG_QUADS
  uint8_t hole, plain;                               /* (ag_style.h) bit j: note j is none; note j slides in from nowhere */
  float nv[CH_MAX];                                  /* how hard note j starts */
  int8_t pl[CH_MAX], pl_iv[6]; uint8_t pl_n, pl_m, pl_bass;   /* the chord as it was struck: its voices, its tones, a bass */
  uint16_t style; uint8_t lean, lean_to; uint32_t born, lean_at;
  uint8_t alone;                                     /* it was struck as one note, the chords off: the arp's switch makes no chord of it */
#endif
} mtouch;
#ifdef AG_QUADS
#define MT_HOLE(m) (m)->hole
#define MT_VEL(m, j) (m)->nv[j]
#define MT_FROM(m, j) ((m)->slide_in > 0 && !((m)->plain >> (j) & 1u))
static void lr_style(int s, int style);              /* (ag_loops.h) */
static void lr_lean(int s, float press);
static int st_alone;                                 /* the touch about to begin again was one note (arp_switch) */
static int st_in;                                    /* what a loop's touch about to begin was (ag_loops.h, arp_switch) */
static int st_begin(int s, int src, int n, int *notes, int *iv, int *mm);
static void st_tune(int s, const int *iv, int m);
static void st_lean(void);
static void st_reset(void);
#else
#define MT_HOLE(m) 0
#define MT_VEL(m, j) (m)->vel
#define MT_FROM(m, j) ((m)->slide_in > 0)
#endif
static mtouch MT[AG_TOUCH];
#ifdef AG_TWO
#define MT_TWO(m) ((m)->two)
#else
#define MT_TWO(m) 0
#endif
static int tn_two(int s) { return MT[s].mode != MD_FREE && MT_TWO(&MT[s]); }
static uint32_t ch_id(int s, int j) { return 0x100u + ((uint32_t)s << 3) + (uint32_t)j; }
static void ex_apply(uint32_t id, int k, float v)    /* k: 0 bend, 1 press, 2 slide */
{
  if (k == 0) ag_note_bend(id, v); else if (k == 1) ag_note_press(id, v); else ag_note_slide(id, v);
}
static void ex_all(uint32_t id, const mtouch *m)     /* a note just started takes on what its touch does now */
{
  if (m->bend != 0) ag_note_bend(id, m->bend);
  if (m->press > 0) ag_note_press(id, m->press);
  if (m->slide != 0) ag_note_slide(id, m->slide);
}

/* ---- a chord slides in from the one before (SLIDE) --------------------------------------------------------------- */
/* Each note of the new chord comes from one of the old, the pairs of least motion that never cross; where the new chord
   has more notes, some share one and part from it. The old chord is held still, or was let go half a second ago at most.
   Chords less than 60 ms apart are played together: they come from the same one. */
typedef struct { int8_t n, held, note[CH_MAX]; int s; uint32_t at, off; } schord;
static schord SL[AG_TRACKS][2];                      /* a track's last chord, and the one it came from */
static uint32_t sl_before[AG_TRACKS];
static int sl_not;                                   /* 1: a touch goes over to its chord unplayed (arp_switch) */
static void pair_up(const int *a, int n, const int8_t *b, int m, int8_t *from)
{
  int c[CH_MAX][CH_MAX], way[CH_MAX][CH_MAX], more = n > m, k;
  const int NO = 1 << 20;
  for (int j = 0; j < n; j++)
    for (k = 0; k < m; k++) {
      int d = a[j] - b[k], w = k, best = NO; if (d < 0) d = -d;
      if (!j) best = more && k ? NO : 0;
      else if (more) { best = c[j - 1][k]; if (k && c[j - 1][k - 1] < best) { best = c[j - 1][k - 1]; w = k - 1; } }
      else for (int q = 0; q < k; q++) if (c[j - 1][q] < best) { best = c[j - 1][q]; w = q; }
      c[j][k] = best >= NO ? NO : best + d; way[j][k] = w;
    }
  k = m - 1;
  if (!more) for (int q = 0; q < m; q++) if (c[n - 1][q] < c[n - 1][k]) k = q;
  for (int j = n - 1; j >= 0; j--) { from[j] = b[k]; k = way[j][k]; }
}
static float chord_slide(int s, int t, const int *notes, int n, float vel)   /* -> how long touch s's chord slides in, s */
{
  schord *L = &SL[t][0], *P = &SL[t][1];
  mtouch *m = &MT[s];
  float secs = 0;
  if (sl_not) return 0;
  if (!L->n || (float)(now - L->at) > 0.06f * SR) { *P = *L; sl_before[t] = ag_note_age(); }
  L->n = (int8_t)n; L->held = 1; L->s = s; L->at = now;
  for (int j = 0; j < n; j++) L->note[j] = (int8_t)notes[j];
  if (P->n && agp_set.ch[t].slide > 0 && (P->held || (float)(now - P->off) <= 0.5f * SR)) {
    float gap = (float)(now - P->at) / SR, most = (float)clampi(agp_set.ch[t].slide, 0, 100) * (0.00001f * (float)AGC_SLIDE_MS);
    secs = most * (0.3f * (gap > 2.0f ? 2.0f : gap) + 0.4f * (1.0f - vel));
    if (secs > 0.8f * gap) secs = 0.8f * gap;        /* (it is there before the next, at the pace so far) */
    pair_up(notes, n, P->note, P->n, m->from);
    m->before = sl_before[t];
  }
  return secs;
}
static void chord_let_go(int s) { for (int t = 0; t < AG_TRACKS; t++) for (int i = 0; i < 2; i++) if (SL[t][i].held && SL[t][i].s == s) { SL[t][i].held = 0; SL[t][i].off = now; } }
static void chord_note(int s, int j)                 /* note j of touch s's chord starts */
{
  mtouch *m = &MT[s];
  ag_note_two(MT_TWO(m));
  if (MT_FROM(m, j)) ag_note_on_from(ch_id(s, j), m->track, m->note[j], MT_VEL(m, j), m->from[j], m->slide_in, m->before);
  else ag_note_on(ch_id(s, j), m->track, m->note[j], MT_VEL(m, j));
  ag_note_two(0);
  m->started |= (uint8_t)(1u << j);
}

/* ---- the arp ----------------------------------------------------------------------------------------------------- */
#define AH_N 24                                      /* notes an arp holds */
#define AL_N (AH_N * 4)                              /* and with its octaves */
typedef struct { int8_t note; uint8_t s, up; uint32_t ord; float vel;
#ifdef AG_TWO
  uint8_t two;                                       /* its touch played the second sound */
#endif
} aheld;   /* up: its touch let go (latched) */
typedef struct {
  aheld h[AH_N];
  int n, run, first, was_on, was_latch;           /* first: its first step is played at the block's end (every key
                                                     that came with the first one is held by then) */
  int first_at;                                      /* (0.4) frames into the block where that step starts */
  int left[AGA_LAYERS], pos[AGA_LAYERS];             /* ticks to the layer's next step; its step now */
  int wi[AGA_LAYERS], wdir[AGA_LAYERS], wo[AGA_LAYERS], wlast[AGA_LAYERS];   /* the patterns' walkers */
  uint8_t perm[AGA_LAYERS][AL_N]; int pn[AGA_LAYERS], pi[AGA_LAYERS];         /* PERMUTE's order this time round */
  uint32_t cur[AGA_LAYERS]; int cur_src[AGA_LAYERS]; int32_t off_left[AGA_LAYERS];   /* the layer's note, its touch, frames left */
  uint32_t cnt;
#ifdef AG_TWO
  uint8_t cur_two[AGA_LAYERS];                       /* the layer's note is the second sound's */
#endif
} atrack;
static atrack AT[AG_TRACKS];
static uint32_t ah_ord, ar_rng = 0x2545F491u;
static float ar_frac;                                /* the clock's ticks: what is left of one */
static int ar_ph;                                    /* ticks round AR_CYCLE, shared: where a joining layer comes in */
static int ar_lead = -1;                             /* (0.4) the loops' clock runs: its ticks in this block (ag_loops.h);
                                                        -1: the arps keep their own time */
static float ar_t0, ar_dt;                           /* (0.4) the clock's first tick: frames into the block; frames a tick */
static int32_t ar_u;                                 /* (0.4) a loop's touch: units into the block where it falls (a hand's
                                                        come where the block begins: 0) */
static int ar_at, ar_d;                              /* and in frames; the step being played: frames into the block */
static int32_t lp_clock(void);                       /* (ag_loops.h) the clock's units where the block begins */
static uint32_t ar_rand(void) { uint32_t x = ar_rng; x ^= x << 13; x ^= x >> 17; x ^= x << 5; ar_rng = x; return x; }
static int ar_below(int n) { int r = (int)((float)(ar_rand() >> 8) * (1.0f / 16777216.0f) * (float)n); return r >= n ? n - 1 : r; }
static float ar_fpt(void)                            /* frames a tick */
{
  float tempo = ag_prm.tempo < 40.0f ? 40.0f : ag_prm.tempo > 240.0f ? 240.0f : ag_prm.tempo;
  return SR * 60.0f / ((float)AR_PPQ * tempo);
}
#ifdef AG_TWO
static int arp_kit(int t) { return ag_sound_is_kit(tw_sound(t, AT[t].n ? AT[t].h[AT[t].n - 1].two : tw_up(t))); }   /* (what it holds, whichever is up) */
#else
#define arp_kit is_kit
#endif
static int arp_octaves(int t) { return arp_kit(t) ? 1 : clampi(agp_set.arp[t].octaves, 1, 4); }
/* the notes it plays from, in order (by pitch, or as they came), each once, then again an octave up for each octave */
static int arp_list(int t, int played, int8_t *out, uint8_t *src)
{
  atrack *a = &AT[t];
  int idx[AH_N], n = 0, N = 0, oc = arp_octaves(t);
  for (int i = 0; i < a->n; i++) {
    int j = n;
    while (j > 0 && (played ? a->h[idx[j - 1]].ord > a->h[i].ord : a->h[idx[j - 1]].note > a->h[i].note)) { idx[j] = idx[j - 1]; j--; }
    idx[j] = i; n++;
  }
  int k = 0;                                         /* (a note held twice: once) */
  for (int i = 0; i < n; i++) {
    int dup = 0;
    for (int q = 0; q < k && !dup; q++) dup = a->h[idx[q]].note == a->h[idx[i]].note;
    if (!dup) idx[k++] = idx[i];
  }
  for (int o = 0; o < oc; o++)
    for (int i = 0; i < k && N < AL_N; i++) { out[N] = (int8_t)clamp_note(a->h[idx[i]].note + 12 * o); src[N] = (uint8_t)idx[i]; N++; }
  return N;
}
static void walk_reset(atrack *a)
{
  for (int l = 0; l < AGA_LAYERS; l++) { a->wi[l] = 0; a->wdir[l] = 1; a->wo[l] = 0; a->wlast[l] = -1; a->pn[l] = a->pi[l] = 0; }
}
/* the pattern's next place in a list of N (DOWN, DOWN UP and DOWN DOWN UP are UP, UP DOWN and UP UP DOWN mirrored) */
static int walk(atrack *a, int l, int pat, int N)
{
  int i = a->wi[l], r;
  if (N <= 1) { a->wi[l] = 1; a->wo[l] = 1; a->wdir[l] = 1; a->wlast[l] = 0; return 0; }   /* (one note: the walk goes on
                                                                                           from it when more come) */
  switch (pat) {
  case AGA_UPDOWN: case AGA_DOWNUP:                  /* 0 1 2 3 2 1 0 1 ..: the ends once */
    if (i >= N) { i = N - 1; a->wdir[l] = -1; }
    r = i;
    if (a->wdir[l] > 0) { if (i + 1 < N) i++; else { a->wdir[l] = -1; i--; } }
    else { if (i > 0) i--; else { a->wdir[l] = 1; i++; } }
    a->wi[l] = i;
    break;
  case AGA_UPUPDOWN: case AGA_DOWNDOWNUP:            /* two up, one back: 0 1 2 1 2 3 2 3 .., from the bottom again */
    if (i >= N) { i = 0; a->wo[l] = 0; }
    r = i;
    i += a->wo[l] == 2 ? -1 : 1;
    if (++a->wo[l] >= 3) a->wo[l] = 0;
    if (i >= N || i < 0) { i = 0; a->wo[l] = 0; }
    a->wi[l] = i;
    break;
  case AGA_RANDOM: {                                 /* any, but not the same twice running */
    int wl = a->wlast[l] < N ? a->wlast[l] : -1;
    r = ar_below(wl >= 0 ? N - 1 : N);
    if (wl >= 0 && r >= wl) r++;
    break;
  }
  case AGA_PERMUTE: {                                /* each once a time round, in an order of its own each time */
    if (a->pn[l] != N || a->pi[l] >= N) {
      uint8_t *p = a->perm[l];
      for (int q = 0; q < N; q++) p[q] = (uint8_t)q;
      for (int q = N - 1; q > 0; q--) { int w = ar_below(q + 1); uint8_t x = p[q]; p[q] = p[w]; p[w] = x; }
      if (p[0] == a->wlast[l] && N > 1) { uint8_t x = p[0]; p[0] = p[1]; p[1] = x; }
      a->pn[l] = N; a->pi[l] = 0;
    }
    r = a->perm[l][a->pi[l]++];
    break;
  }
  default:                                           /* UP, DOWN, AS PLAYED */
    if (i >= N) i = 0;
    r = i;
    a->wi[l] = i + 1 >= N ? 0 : i + 1;
    break;
  }
  a->wlast[l] = r;
  if (pat == AGA_DOWN || pat == AGA_DOWNUP || pat == AGA_DOWNDOWNUP) r = N - 1 - r;
  return r;
}
static void arp_note_off(atrack *a, int l)
{
  if (a->cur[l]) ag_note_off(a->cur[l], 0.5f);
  a->cur[l] = 0; a->cur_src[l] = -1; a->off_left[l] = 0;
}
static void arp_step(int t, int l)                   /* layer l of track t at a step: a hit plays the pattern's next note */
{
  atrack *a = &AT[t];
  int32_t steps, tr, len; uint32_t hits;
  agp_arp_layer(t, l, &steps, &hits, &tr, &len);
  int p = a->pos[l];
  if (p >= steps) p = a->pos[l] = 0;
  agp_st.arp_pos[t][l] = p;
  if (!(hits >> p & 1u) || (agp_set.arp[t].lmute >> l & 1)) return;   /* (0.7: a layer muted on the ARP screen) */
  int pat = agp_arp_pattern(t, l), N;
  int8_t notes[AL_N]; uint8_t src[AL_N];
  N = arp_list(t, pat == AGA_PLAYED, notes, src);
  if (N <= 0) return;
  int i = walk(a, l, pat, N);
  const aheld *h = &a->h[src[i]];
  arp_note_off(a, l);
  uint32_t id = 0x400u + ((uint32_t)(t * 3 + l) << 4) + (a->cnt++ & 15u);
#ifdef AG_TWO
  tr = ag_sound_is_kit(tw_sound(t, h->two)) ? 0 : ALAYER_TR[l];
  a->cur_two[l] = h->two; ag_note_two(h->two);
#endif
  ag_note_on(id, t, clamp_note(notes[i] + tr), h->vel);
  ag_note_two(0);
  if (!h->up && MT[h->s].mode == MD_ARP) ex_all(id, &MT[h->s]);
  a->cur[l] = id; a->cur_src[l] = h->up ? -1 : h->s;
  int gap = 1;                                       /* tied: held up to the layer's next hit, 99 % of the way */
  { int q = p + 1; if (q >= steps) q = 0; while (gap < steps && !(hits >> q & 1u)) { gap++; if (++q >= steps) q = 0; } }
  a->off_left[l] = (int32_t)((float)(gap * len) * ar_fpt() * 0.99f) + ar_d;
  if (a->off_left[l] < 1) a->off_left[l] = 1;
  agp_st.arp_n = agp_st.arp_n + 1u;
}
/* its first notes now; with another arp playing, or the loops' clock running, on that grid: a touch up to a quarter of
   a step late (at most 8 ticks) plays at once, a later one waits for the next step. Where the clock runs, the touch's
   own place on it decides, so a loop's touch comes in the same way every time round. */
static void arp_start(int t)
{
  atrack *a = &AT[t];
  int others = (agp_st.arp_run & ~(1u << t)) != 0;
  int32_t dx = 0, fr;                                /* ticks from the block's start to the touch; units into its tick */
  if (ar_lead >= 0) {
    int32_t c = lp_clock(), x = c + ar_u;
    dx = (x >> 8) - (c >> 8); fr = x & 255;
  } else {
    if (!others) { ar_ph = 0; ar_frac = 0; }
    fr = (int32_t)(ar_frac * 256.0f);
  }
  walk_reset(a);
  a->run = 1; agp_st.arp_run |= 1u << t;
  a->first_at = ar_at;
  for (int l = 0; l < AGA_LAYERS; l++) {
    int32_t steps, tr, len; uint32_t hits;
    agp_arp_layer(t, l, &steps, &hits, &tr, &len);
    int ph = ar_ph + (int)dx;
    while (ph >= len) ph -= len;
    a->cur[l] = 0; a->cur_src[l] = -1;
    a->left[l] = len - ph + (int)dx;                 /* (the next step on the grid, counted from the block's start) */
    if (ph * 256 + fr < (len < 32 ? len : 32) * 64) { a->pos[l] = 0; a->first |= 1 << l; }
    else a->pos[l] = steps - 1;
  }
}
static void arp_stop(int t)
{
  atrack *a = &AT[t];
  for (int l = 0; l < AGA_LAYERS; l++) arp_note_off(a, l);
  a->run = 0; a->n = 0; a->first = 0;
  agp_st.arp_run &= ~(1u << t); agp_st.arp_held[t] = 0;
}
int agp_arp_now(int t, int l, int32_t *into)          /* (0.7, the screen: it only reads) */
{
  const atrack *a = &AT[t & 3];
  int32_t steps, tr, len; uint32_t hits;
  *into = 0;
  if (!a->run) return -1;
  l = clampi(l, 0, AGA_LAYERS - 1);
  agp_arp_layer(t, l, &steps, &hits, &tr, &len);
  int p = a->pos[l], x = len - a->left[l];
  *into = x < 0 ? 0 : x >= len ? len - 1 : x;
  return p < 0 || p >= steps ? 0 : p;
}
static void arp_add(int t, int s, int note, float vel)
{
  atrack *a = &AT[t];
  int phys = 0;
  for (int i = 0; i < a->n; i++) if (!a->h[i].up) phys = 1;
  if (!phys) a->n = 0;                               /* only latched notes: new ones take their place (the arp plays on) */
  if (a->n >= AH_N) { for (int i = 1; i < AH_N; i++) a->h[i - 1] = a->h[i]; a->n = AH_N - 1; }
  aheld *h = &a->h[a->n++];
  h->note = (int8_t)note; h->s = (uint8_t)s; h->up = 0; h->ord = ++ah_ord; h->vel = vel;
#ifdef AG_TWO
  h->two = MT[s].two;
#endif
  agp_st.arp_held[t] = a->n;
  if (!a->run) arp_start(t);
}
static void arp_drop_up(int t)                       /* LATCH off: what was latched goes */
{
  atrack *a = &AT[t];
  int k = 0;
  for (int i = 0; i < a->n; i++) if (!a->h[i].up) a->h[k++] = a->h[i];
  a->n = k; agp_st.arp_held[t] = k;
  if (!k && a->run) arp_stop(t);
}
static void arp_let_go(int t, int s)                 /* touch s let go: its notes stay latched, or go */
{
  atrack *a = &AT[t];
  int lat = agp_set.arp[t].latch != 0, k = 0;
  for (int i = 0; i < a->n; i++) {
    aheld h = a->h[i];
    if (h.s == s && !h.up) { if (!lat) continue; h.up = 1; }
    a->h[k++] = h;
  }
  a->n = k; agp_st.arp_held[t] = k;
  for (int l = 0; l < AGA_LAYERS; l++) if (a->cur_src[l] == s) a->cur_src[l] = -1;
  if (!k && a->run) arp_stop(t);
}
static void arp_expr(int t, int s, int k, float v)   /* the touch moves: its arp notes sounding now move with it */
{
  atrack *a = &AT[t];
  for (int l = 0; l < AGA_LAYERS; l++) if (a->cur[l] && a->cur_src[l] == s) ex_apply(a->cur[l], k, v);
}

/* ---- a touch ----------------------------------------------------------------------------------------------------- */
static void tn_on(int s, int t, int note, float vel, int src, int cx)
{
  mtouch *m = &MT[s];
  int notes[CH_MAX], n = 1, iv[6], mm = 0, deg = -1;
  int chords = src != SRC_DEMO && !up_kit(t) && (cx >= 2 || (!cx && agp_set.ch[t].on));
  int arp = src != SRC_DEMO && cx != 1 && agp_set.arp[t].on;
#ifdef AG_TWO
  m->two = (uint8_t)tw_up(t);
#endif
  m->track = (uint8_t)t; m->src = (uint8_t)src; m->root = (int16_t)note; m->vel = vel; m->cx = (uint8_t)cx;
  m->bend = m->press = m->slide = 0; m->n = 0; m->started = 0;
  notes[0] = note;
#ifdef AG_QUADS
  if (st_alone) chords = 0;
  m->alone = (uint8_t)!chords;
  m->pl_n = 0; m->style = 0; m->hole = m->plain = 0;
  for (int j = 0; j < CH_MAX; j++) m->nv[j] = vel;
#endif
  if (chords) n = chord_build(t, note, vel, cx, notes, iv, &mm, &deg);
#ifdef AG_QUADS
  if (chords && (arp || (n > 1 && !ag_sound_mono(tw_sound(t, MT_TWO(m)))))) { n = st_begin(s, src, n, notes, iv, &mm); st_tune(s, iv, mm); }
#endif
  if (arp) {
    m->mode = MD_ARP;
    for (int j = 0; j < n; j++) arp_add(t, s, notes[j], vel);
    if (chords) chord_said(t, note, iv, mm, deg, agp_set.ch[t].bass != 0);
    return;
  }
  if (n > 1 && !ag_sound_mono(tw_sound(t, MT_TWO(m)))) { /* a chord: strummed, or all at once */
    int st = clampi(agp_set.ch[t].strum, -100, 100);
    float gap = (float)(st < 0 ? -st : st) * 0.01f * ((float)AGC_STRUM_MS * 0.001f) * SR;
    m->mode = MD_CHORD; m->n = (uint8_t)n; m->slide_in = chord_slide(s, t, notes, n, vel);
    for (int j = 0; j < n; j++) {
      int rank = st >= 0 ? j : n - 1 - j;
      m->note[j] = (int8_t)notes[j];
      m->wait[j] = (int32_t)((float)rank * gap);
      if (m->wait[j] <= 0) chord_note(s, j);
    }
    chord_said(t, note, iv, mm, deg, agp_set.ch[t].bass != 0);
    return;
  }
  m->mode = MD_DIRECT;
  ag_note_two(MT_TWO(m));
  ag_note_on(id_of(s), t, note, vel);
  ag_note_two(0);
}
static void tn_off(int s, float lift)
{
  mtouch *m = &MT[s];
  if (m->mode == MD_DIRECT) ag_note_off(id_of(s), lift);
  else if (m->mode == MD_CHORD) { for (int j = 0; j < m->n; j++) if (m->started >> j & 1u) ag_note_off(ch_id(s, j), lift); }
  else if (m->mode == MD_ARP) arp_let_go(m->track, s);
  chord_let_go(s);
  m->mode = MD_FREE; m->n = 0; m->started = 0;
}
static void tn_expr(int s, int k, float v)           /* k: 0 bend (semitones), 1 press, 2 slide */
{
  mtouch *m = &MT[s];
  lr_expr(s, k, v);                                  /* (0.4: into the loop being laid) */
  if (k == 0) m->bend = v; else if (k == 1) m->press = v; else m->slide = v;
  if (m->mode == MD_DIRECT) ex_apply(id_of(s), k, v);
  else if (m->mode == MD_CHORD) { for (int j = 0; j < m->n; j++) if (m->started >> j & 1u) ex_apply(ch_id(s, j), k, v); }
  else if (m->mode == MD_ARP) arp_expr(m->track, s, k, v);
}
static void tn_bend(int s, float v) { tn_expr(s, 0, v); }
static void tn_press(int s, float v) { tn_expr(s, 1, v); }
static void tn_slide(int s, float v) { tn_expr(s, 2, v); }
#ifdef AG_PRESS
static void tn_left(int s)                           /* its finger has left, the pedal holds what it plays */
{
  mtouch *m = &MT[s];
  if (m->mode == MD_DIRECT) ag_note_left(id_of(s));
  else if (m->mode == MD_CHORD) { for (int j = 0; j < m->n; j++) if (m->started >> j & 1u) ag_note_left(ch_id(s, j)); }
}
#endif

/* ARP turned on or off under held touches: they go over to it, or come back from it, without being played again */
static void arp_switch(int t, int on)
{
  if (!on) arp_stop(t);
  for (int s = 0; s < AG_TOUCH; s++) {
    mtouch *m = &MT[s];
    if (!CT[s].on || CT[s].track != t || m->mode == MD_FREE || m->src == SRC_DEMO) continue;
    if (on == (m->mode == MD_ARP)) continue;
    int root = m->root, src = m->src, cx = m->cx; float vel = m->vel, b = m->bend, p = m->press, sl = m->slide;
    if (m->mode == MD_DIRECT) ag_note_off(id_of(s), 0.5f);
    else if (m->mode == MD_CHORD) { for (int j = 0; j < m->n; j++) if (m->started >> j & 1u) ag_note_off(ch_id(s, j), 0.5f); }
    m->mode = MD_FREE;
#ifdef AG_QUADS
    st_alone = m->alone;                             /* (a chord sent note by note, while the chords rested, stays those notes) */
    st_in = m->style;                                /* (a loop's chord keeps its style: the loop tells it only when it changes) */
#endif
#ifdef AG_TWO
    const int tw_was = tw_in;
    tw_in = m->two;                                  /* (it stays with its sound) */
#endif
    sl_not = 1; tn_on(s, t, root, vel, src, cx); sl_not = 0;
#ifdef AG_TWO
    tw_in = tw_was;
#endif
#ifdef AG_QUADS
    st_in = st_alone = 0;
#endif
    m->bend = b; m->press = p; m->slide = sl;
    if (m->mode == MD_DIRECT) ex_all(id_of(s), m);
    else if (m->mode == MD_CHORD) { for (int j = 0; j < m->n; j++) if (m->started >> j & 1u) ex_all(ch_id(s, j), m); }
  }
}

/* ---- every block ------------------------------------------------------------------------------------------------- */
static void mods_block(int frames)
{
#ifdef AG_QUADS
  st_lean();
#endif
  for (int t = 0; t < AG_TRACKS; t++) {              /* the settings the main loop changed */
    atrack *a = &AT[t];
    int on = agp_set.arp[t].on != 0, lat = agp_set.arp[t].latch != 0;
    if (on != a->was_on) { a->was_on = on; arp_switch(t, on); }
    if (lat != a->was_latch) { a->was_latch = lat; if (!lat) arp_drop_up(t); }
  }
  for (int s = 0; s < AG_TOUCH; s++) {               /* the strums' later notes */
    mtouch *m = &MT[s];
    if (m->mode != MD_CHORD || (m->started | MT_HOLE(m)) == (uint8_t)((1u << m->n) - 1u)) continue;
    for (int j = 0; j < m->n; j++) {
      if ((m->started | MT_HOLE(m)) >> j & 1u) continue;
      m->wait[j] -= frames;
      if (m->wait[j] <= 0) { chord_note(s, j); ex_all(ch_id(s, j), m); }
    }
  }
  for (int t = 0; t < AG_TRACKS; t++) {              /* an arp that started in this block: its first notes */
    atrack *a = &AT[t];
    if (!a->first) continue;
    ar_d = a->first_at < 0 ? 0 : a->first_at >= frames ? frames - 1 : a->first_at;
    ag_note_delay(ar_d);
    for (int l = 0; l < AGA_LAYERS; l++) if (a->run && (a->first >> l & 1)) arp_step(t, l);
    a->first = 0;
  }
  ar_d = 0; ag_note_delay(0);
  float fpt = ar_fpt();
  for (int t = 0; t < AG_TRACKS; t++) {              /* the arps' notes that end in this block, before any starts */
    atrack *a = &AT[t];
    for (int l = 0; l < AGA_LAYERS; l++)
      if (a->cur[l] && a->off_left[l] > 0) { a->off_left[l] -= frames; if (a->off_left[l] <= 0) arp_note_off(a, l); }
  }
  int nt = ar_lead;                                  /* the loops' clock leads while it runs */
  float tt = ar_t0;                                  /* (each step starts where its tick falls in the block) */
  if (nt < 0) { tt = (1.0f - ar_frac) * fpt; ar_dt = fpt; ar_frac += (float)frames / fpt; nt = (int)ar_frac; ar_frac -= (float)nt; }
  while (nt-- > 0) {                                 /* the clock's ticks in this block */
    ar_d = (int)tt; if (ar_d < 0) ar_d = 0; if (ar_d >= frames) ar_d = frames - 1;
    ag_note_delay(ar_d);
    tt += ar_dt;
    if (++ar_ph >= AR_CYCLE) ar_ph = 0;
    for (int t = 0; t < AG_TRACKS; t++) {
      atrack *a = &AT[t];
      if (!a->run) continue;
      for (int l = 0; l < AGA_LAYERS; l++) {
        if (--a->left[l] > 0) continue;
        int32_t steps, tr, len; uint32_t hits;
        agp_arp_layer(t, l, &steps, &hits, &tr, &len);
        a->left[l] += len;
        if (a->left[l] < 1) a->left[l] = len;
        if (++a->pos[l] >= steps) a->pos[l] = 0;
        arp_step(t, l);
        if (!a->run) break;
      }
    }
  }
  ar_d = 0; ag_note_delay(0);
}
static void mods_reset(void)                         /* everything stops (the notes: the caller's ag_all_off) */
{
  for (int s = 0; s < AG_TOUCH; s++) { MT[s].mode = MD_FREE; MT[s].n = 0; MT[s].started = 0; }
  for (int t = 0; t < AG_TRACKS; t++) {
    atrack *a = &AT[t];
    a->n = 0; a->run = 0; a->first = 0;
    for (int l = 0; l < AGA_LAYERS; l++) { a->cur[l] = 0; a->cur_src[l] = -1; a->off_left[l] = 0; }
    agp_st.arp_held[t] = 0;
    SL[t][0].n = SL[t][1].n = 0; SL[t][0].held = SL[t][1].held = 0;
  }
  agp_st.arp_run = 0;
#ifdef AG_QUADS
  st_reset();
#endif
}
static void mods_init(void)                          /* (power-on) no chord before the first: it sounds as played */
{
  mods_reset();
  for (int t = 0; t < AG_TRACKS; t++) { ch_prev_n[t] = 0; AT[t].was_on = AT[t].was_latch = 0; }
  agp_st.ch_root = -1; agp_st.ch_deg = -1;
}
static void mods_track_off(int t)                    /* track t's sound changed: its touches are gone (latched notes stay) */
{
  atrack *a = &AT[t & 3];
  for (int l = 0; l < AGA_LAYERS; l++)
#ifdef AG_TWO
    if (a->cur_two[l] == 1 && t & 4) arp_note_off(a, l);   /* (by its name: begun while there was no second sound, it is the first one's) */
    else if (a->cur_two[l] == (t >> 2 & 1))
#endif
    { a->cur[l] = 0; a->cur_src[l] = -1; a->off_left[l] = 0; }   /* (ag_track_off lets them go) */
  SL[t & 3][0].n = SL[t & 3][1].n = 0; SL[t & 3][0].held = SL[t & 3][1].held = 0;
  for (int s = 0; s < AG_TOUCH; s++) {
    mtouch *m = &MT[s];
    if (m->mode == MD_FREE || m->track != (t & 3)) continue;
#ifdef AG_TWO
    if (m->two != (t >> 2 & 1)) continue;            /* (t | 4: the second sound changed) */
    if (t & 4) {                                     /* (so are its notes: one may have begun in the first sound, the second taken out) */
      if (m->mode == MD_DIRECT) ag_note_off(id_of(s), 0.5f);
      else if (m->mode == MD_CHORD) for (int j = 0; j < m->n; j++) if (m->started >> j & 1u) ag_note_off(ch_id(s, j), 0.5f);
    }
#endif
    if (m->mode == MD_ARP) arp_let_go(t & 3, s);
    m->mode = MD_FREE; m->n = 0; m->started = 0;
  }
}
#ifdef AG_QUADS

/* ================================================================ colours, shapes, strings ======================= */
#include "ag_style.h"
#endif
