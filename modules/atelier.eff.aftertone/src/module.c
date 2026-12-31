/* Aftertone - strings that nobody plays.
 *
 * Twelve tuned strings stand beside the song and ring along with whatever comes in, softly and for a long time:
 * the free strings of a sitar, a piano with its pedal down. They are strung to the chord that sounds now (the
 * song's key when no chord does), spread over the octaves the player chooses, the deepest on the left; when the
 * chord moves, each string's reading place fades over to its new note in about 20 ms, one move at a time, and
 * the ringing that was in the string rings on inside it.
 *
 * A string is a delay line one period long, played to by the sound that comes in, with two gentle one-pole
 * dampers and a soft edge in its loop. The dampers' phase belongs to the loop's length, so the line is read a
 * little early and every string is exactly in tune at every brightness. What rings on never passes +-1, however
 * hard the song drives it: the bank stays beside the music, never over it.
 *
 * AGM_QUIET ducks the bank in about 2 ms, empties every line and keeps the strings deaf for the next 0.3 s:
 * whatever keeps coming in, and whatever DC the input's own filter still holds after the song stops, nothing
 * rings them back while they stop. Every knob walks once per frame, so a turn is always heard.
 *
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). Made with Atelier's module kit: parts.h began
 * as the kit's atelier.eff.start (MIT) and keeps most of it; the rest is written for Aftertone. */
#include "parts.h"

enum { K_MIX, K_RING, K_BRIGHT, K_HEAR, K_LOW, K_OCT, K_WIDTH, K_BUZZ, K_LEVEL, K_N };   /* the rows of module.json, in order */

#define STRINGS 12        /* the strings of the bank */
#define LONGEST 0.033f    /* seconds: the deepest string, C1 (32.7 Hz) */
#define TRIM    1.9f      /* one string's voice beside what came in */
#define KICK    1.0f      /* how hard the song plucks a string, however long that string rings */
#define SAG     1.5f     /* hertz: what stands still in a string, under this, is let go of. Buzz makes a little of it */
#define LEAN    0.09f     /* Buzz at its top: a full swing shortens or lengthens the string by this much of itself */
#define DAMP    1.6f      /* the dampers sit this far above the Bright knob */

typedef struct {          /* one copy. Nothing that changes lives outside it */
  float rate, pole_hz, levstep, glide, sagv;
  pt_walk mix, hear, ring, pole, width, buzz, level;
  int low, oct, awake, quiet, quiet_len, deaf, plan_wanted;
  int chord_root, chord_bits, key_root, key_bits;
  float hz[STRINGS], keep[STRINGS], place[STRINGS], gain[STRINGS], kick[STRINGS], gaint[STRINGS], kickt[STRINGS];
  float gl[STRINGS], gr[STRINGS], glt[STRINGS], grt[STRINGS];
  float lowst[STRINGS], lowst2[STRINGS], was[STRINGS], was2[STRINGS], sag[STRINGS], sway[STRINGS], lev[STRINGS];
  pt_line line[STRINGS]; pt_spot spot[STRINGS];
  float drive_dc;
  pt_wave wave;
} Me;

/* Where the strings sit: the notes of the harmony (the chord that sounds, else the key's scale), from the Low
 * Note up through the Octaves, twelve of them spread evenly. Where the harmony is thinner than the bank, strings
 * share a pitch a few cents apart, like the paired courses of a mandolin, and ring against each other. */
static void rebuild(Me *m) {
  int root = m->chord_bits ? m->chord_root : m->key_root;
  int bits = m->chord_bits ? m->chord_bits : m->key_bits;
  root = ((root % 12) + 12) % 12;
  if (!bits) bits = 0xAB5;                                        /* nothing has been said: C major */
  int lo = m->low, hi = lo + 12 * m->oct;

  int ks[64], n = 0;                                             /* every note of the harmony in range */
  for (int k = lo; k <= hi && n < 64; k++) {
    int rel = ((k - root) % 12 + 12) % 12;
    if (bits & (1 << rel)) ks[n++] = k;
  }
  if (n < 1) return;

  float hzp = DAMP * m->pole_hz, top = 0.45f * m->rate;           /* where the dampers really are */
  if (hzp > top) hzp = top;
  if (hzp < 1.0f) hzp = 1.0f;
  float a = 1.0f - expf(-6.2831853f * hzp / m->rate);             /* pt_pole's own making of them */
  int used[64] = {0};
  for (int s = 0; s < STRINGS; s++) {
    int idx = (int)((float)s * (float)(n - 1) / 11.0f + 0.5f);
    if (idx < 0) idx = 0;
    if (idx >= n) idx = n - 1;
    int rank = used[idx]++;
    float key = (float)ks[idx] + (float)rank * 0.017f;           /* a doubled course rings a few cents apart */
    float f = 440.0f * powf(2.0f, (key - 69.0f) / 12.0f);
    m->hz[s] = f;
    float w = 6.2831853f * f / m->rate;                          /* the dampers' phase, paid back to the pitch */
    m->keep[s] = a * a / (1.0f + (1.0f - a) * (1.0f - a) - 2.0f * (1.0f - a) * cosf(w));   /* what both dampers leave of the note itself */
    float ph = atan2f((1.0f - a) * sinf(w), 1.0f - (1.0f - a) * cosf(w));
    m->place[s] = (6.2831853f - 2.0f * ph + atanf(SAG / f)) / w;                 /* (place frames + two dampers - what letting go of the sag gains = one period) */
    if (m->place[s] < 2.05f) m->place[s] = 2.05f;
  }
}

/* How the strings ring, and where they sit in the room: once per 32 frames is often enough. Ring is the same
 * seconds for every string; the pans are only targets here and glide every frame below, so a turn of Width never
 * steps. */
static void regain(Me *m) {
  float ring = m->ring.now;
  if (ring < 0.05f) ring = 0.05f;
  float wdt = m->width.now;
  if (wdt < 0.0f) wdt = 0.0f;
  if (wdt > 1.0f) wdt = 1.0f;
  for (int s = 0; s < STRINGS; s++) {
    float f = m->hz[s];
    float g = f > 1.0f ? powf(10.0f, -3.0f / (ring * f)) : 0.0f; /* a 60 dB fall in Ring seconds, on every string */
    if (g > 0.9995f) g = 0.9995f;                               /* and never a hair more: nothing rings on its own */
    m->gaint[s] = g;
    m->kickt[s] = KICK * sqrtf(1.0f - g * g * m->keep[s] * m->keep[s]);                   /* a string that rings longer gathers more: play it softer */
    float pos = wdt * (2.0f * (float)s / (float)(STRINGS - 1) - 1.0f);
    float th = (pos + 1.0f) * 0.78539816f;                      /* equal power; the deepest string on the left */
    m->glt[s] = cosf(th) * TRIM * 0.2887f;
    m->grt[s] = sinf(th) * TRIM * 0.2887f;       /* (twelve strings: 1 / sqrt 12) */
    if (!m->awake) { m->sway[s] = m->place[s]; m->gl[s] = m->glt[s]; m->gr[s] = m->grt[s]; m->gain[s] = m->gaint[s]; m->kick[s] = m->kickt[s]; }
  }
  m->awake = 1;
}

static void say(void *me, const agm_event *e) {
  Me *m = me;
  if (e->what == AGM_KNOB) switch (e->index) {
    case K_MIX:    pt_to(&m->mix, pt_clamp(e->v, 0, 1), m->rate); break;
    case K_RING:   pt_to(&m->ring, pt_clamp(e->v, 1, 20), m->rate); break;
    case K_BRIGHT: m->pole_hz = pt_clamp(e->v, 300.0f, 12000.0f);           /* the strings' pitch sits inside the */
                   pt_to(&m->pole, pt_pole(DAMP * m->pole_hz, m->rate), m->rate);  /* damping, so it retunes too */
                   m->plan_wanted = 1; break;
    case K_HEAR:   pt_to(&m->hear, pt_clamp(e->v, 0, 1), m->rate); break;
    case K_LOW:    { int v = (int)(pt_clamp(e->v, 24, 60) + 0.5f);          /* (the strings themselves fade over to their new notes) */
                     if (v != m->low) m->plan_wanted = 1;
                     m->low = v; } break;
    case K_OCT:    { int v = (int)(e->v + 0.5f);
                     if (v < 1) v = 1;
                     if (v > 4) v = 4;
                     if (v != m->oct) m->plan_wanted = 1;
                     m->oct = v; } break;
    case K_WIDTH:  pt_to(&m->width, pt_clamp(e->v, 0, 1), m->rate); break;
    case K_BUZZ:   pt_to(&m->buzz, pt_clamp(e->v, 0, 1), m->rate); break;
    case K_LEVEL:  pt_to(&m->level, pt_gain(pt_clamp(e->v, -24, 12)), m->rate); break;
  }
  else if (e->what == AGM_KEY)   { m->key_root = e->index;   m->key_bits = e->id & 0xFFF;   m->plan_wanted = 1; }
  else if (e->what == AGM_CHORD) { m->chord_root = e->index; m->chord_bits = e->id & 0xFFF; m->plan_wanted = 1; }
  else if (e->what == AGM_QUIET) { m->quiet_len = (int)(0.002f * m->rate) + 2; if (!m->quiet) m->quiet = m->quiet_len;   /* a 2 ms duck */
                                 m->deaf = (int)(0.3f * m->rate) + 2; m->drive_dc = 0.0f; }                 /* then deaf a while */
}

static void render(void *me, const agm_io *io) {
  Me *m = me;
  for (int at = 0; at < io->frames; at += AGM_STEP) {             /* the slow work once per 32 frames */
    int n = io->frames - at;
    if (n > AGM_STEP) n = AGM_STEP;
    if (m->plan_wanted) { rebuild(m); m->plan_wanted = 0; }
    regain(m);
    for (int i = 0; i < n; i++) {
      float mixv = pt_next(&m->mix), hearv = pt_next(&m->hear), polev = pt_next(&m->pole);
      float buzzv = pt_next(&m->buzz), levelv = pt_next(&m->level), fuller = 1.0f + 0.7f * buzzv;   /* (a buzzing string swings less far: made up for) */
      buzzv *= LEAN;
      pt_next(&m->ring); pt_next(&m->width);    /* read once a step, but they must walk too */
      for (int s = 0; s < STRINGS; s++) {                         /* the pans glide, so a turn of Width or Ring never steps */
        m->gl[s] += (m->glt[s] - m->gl[s]) * m->glide;
        m->gr[s] += (m->grt[s] - m->gr[s]) * m->glide;
        m->gain[s] += (m->gaint[s] - m->gain[s]) * m->glide;
        m->kick[s] += (m->kickt[s] - m->kick[s]) * m->glide;
      }
      float l = io->in[0][at + i], r = io->in[1][at + i];
      float mid = 0.5f * (l + r);
      if (!(mid > -1e30f && mid < 1e30f)) mid = 0.0f;             /* nothing broken ever reaches a string */
      float drive;                                                /* what the strings hear: mono, and free of DC */
      if (m->deaf) { m->deaf--; drive = 0.0f; }                   /* after AGM_QUIET they hear nothing for a while:
                                                                    not the music, and not the DC the input's own
                                                                    filter still holds - that tail rang them back */
      else drive = pt_dc(&m->drive_dc, mid, m->rate);
      float wetl = 0.0f, wetr = 0.0f;
      for (int s = 0; s < STRINGS; s++) {
        /* Buzz: the string leans on a rounded bridge as it swings, so its length moves with its own swing. The wave
         * leans over and grows overtones, the more the harder it rings, and sheds them as it dies away */
        m->sway[s] += (m->place[s] - m->sway[s]) * m->glide;
        float lean = buzzv * m->sway[s] * pt_clamp(2.0f * m->was[s] - m->was2[s], -1.0f, 1.0f);   /* (where it is now, from its last two places: any later and the wave would lean to one side) */
        float rd = pt_place(&m->line[s], &m->spot[s], m->place[s], lean, m->rate);
        m->was2[s] = m->was[s]; m->was[s] = rd;
        float d = pt_low(&m->lowst[s], rd, polev);
        d = pt_low(&m->lowst2[s], d, polev);                      /* the string's material, twice over */
        d -= pt_low(&m->sag[s], d, m->sagv);
        float v = tame(d * m->gain[s]);                           /* what rings on, with its soft edge */
        wetl += v * m->gl[s];
        wetr += v * m->gr[s];
        float a = v < 0.0f ? -v : v;                              /* for the picture: how hard the string rings */
        m->lev[s] = a > m->lev[s] ? a : m->lev[s] * m->levstep;
        pt_write(&m->line[s], m->kick[s] * hearv * drive + v);                 /* the string is played to, and rings on */
      }
      wetl *= fuller;
      wetr *= fuller;
      if (m->quiet) {                                             /* AGM_QUIET: a 2 ms duck, then the lines are emptied */
        float fade = (float)m->quiet / (float)m->quiet_len;
        wetl *= fade;
        wetr *= fade;
        if (--m->quiet == 0) for (int s = 0; s < STRINGS; s++) {
          pt_forget(&m->line[s]); m->lowst[s] = m->lowst2[s] = m->was[s] = m->was2[s] = m->sag[s] = m->lev[s] = 0.0f;   /* nothing anywhere can ring them back */
        }
      }
      float ol = pt_out(levelv * pt_mix(l, wetl, mixv)), orr = pt_out(levelv * pt_mix(r, wetr, mixv));
      io->out[0][at + i] = ol;
      io->out[1][at + i] = orr;
      pt_seen(&m->wave, ol, orr);
    }
  }
  if (io->view) {                                                 /* the strings seen to ring, and the voice */
    for (int s = 0; s < STRINGS; s++) io->view[s] = pt_clamp(sqrtf(m->lev[s] * 1.5f), 0.0f, 1.0f);   /* (as the eye takes it: a soft string shows too) */
    for (int i = 12; i < 16; i++) io->view[i] = 0.0f;
    pt_show(&m->wave, io->view);
    for (int i = 81; i < AGM_VIEW; i++) io->view[i] = 0.0f;
  }
  if (io->light) {                                                /* the pad glows where its strings ring */
    for (int c = 0; c < 5; c++) {
      float b = 0.0f;
      for (int s = 0; s < STRINGS; s++) if (s * 5 / STRINGS == c) { float v = m->lev[s]; if (v > b) b = v; }
      b = pt_clamp(b * 1.7f, 0.0f, 1.0f);
      for (int row = 0; row < 5; row++) io->light[row * 5 + c] = b;
    }
  }
}

static size_t size(float rate, const agm_files *f) {
  (void)f;
  return sizeof(Me) + (size_t)STRINGS * pt_frames(LONGEST, rate) * sizeof(float);
}

static int open(void *me, float rate, const agm_files *f) {
  Me *m = me;
  (void)f;
  m->rate = rate;
  m->pole_hz = 2600.0f;                                           /* the app's AGM_KNOB for every row replaces this */
  m->key_root = 0; m->key_bits = 0xAB5;
  m->low = 48; m->oct = 2; m->plan_wanted = 1;
  m->levstep = powf(2.0f, -1.0f / rate);                          /* a string's glow falls by half in a second */
  m->glide = 1.0f - expf(-1.0f / (0.02f * rate));
  m->sagv = 6.2831853f * SAG / rate;
  size_t n = pt_frames(LONGEST, rate);
  float *mem = (float *)(m + 1);
  for (int s = 0; s < STRINGS; s++) pt_lay(&m->line[s], mem + (size_t)s * n, n);
  return 1;
}

AGM_EXPORT(atelier_eff_aftertone) = { sizeof(agm_module), AGM_ABI, "atelier.eff.aftertone", size, open, 0, say, render, 0, 0, 0 };
