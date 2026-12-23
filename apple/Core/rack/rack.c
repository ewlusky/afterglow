/* rack.c - RACK: six places in two chains, what the synth's slots do to their controls, and the way through them.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include "rack_int.h"

int rk_read_nodes(const char *xml, size_t len, void *ctx,
                  void (*node)(void *ctx, int place, const char *name, const char *cls),
                  void (*setting)(void *ctx, int place, const char *name, const char *val));

/* LAW pool: how much delay memory one rack owns, in seconds of one channel. The longest any kind asks for is a
 * delay of two bars and a pattern of sixteen quarter notes; this holds six ordinary places and is shared out in the
 * order the places stand, the last ones getting less when a preset is all long delays (what the original does at very
 * slow tempos is not measured). */
#define RK_POOL_SECONDS 60.0
#define RK_RESERVE 4096        /* frames kept back so that rk_take always has something to give */

struct rack {
  double rate, bpm, beat;
  int song_gen;
  rack_ctl ctl;
  rk_place place[RACK_PLACES];
  float *pool; size_t pool_n, pool_used, longest;
  float mix_was[2];
  float power_was[RACK_PLACES + 1];
  long quiet;                  /* frames of silence in and out */
  long host;                   /* frames since the host's buffers were counted from (rack_new, rack_reset, rack_host_call) */
  long call;                   /* frames in the host's present call, 0 when not known */
  int nunknown; char unknown[16][48];
};

static const rk_fx *const kinds[RK_KINDS] = {
  &rk_fx_fxverb, &rk_fx_delay, &rk_fx_amberchorus, &rk_fx_eq6f, &rk_fx_patterndelay, &rk_fx_phaser, &rk_fx_formants, &rk_fx_drive,
  &rk_fx_tincan, &rk_fx_eqfilter, &rk_fx_gain, &rk_fx_eq, &rk_fx_chorus, &rk_fx_compchan, &rk_fx_dirtydac, &rk_fx_bitcrusher,
  &rk_fx_freqshift, &rk_fx_enhancer, &rk_fx_ringmod, &rk_fx_flanger, &rk_fx_compbus, &rk_fx_filtermod, &rk_fx_compvca,
  &rk_fx_phasearray, &rk_fx_dirtydelay, &rk_fx_pitcheq, &rk_fx_noisegate, &rk_fx_ringanalog, &rk_fx_envshaper };   /* by how many presets use each */
const rk_fx *rk_kind(int i) { return i >= 0 && i < RK_KINDS ? kinds[i] : NULL; }
int rack_kinds(void) { return RK_KINDS; }
const char *rack_kind_name(int k) { return k >= 0 && k < RK_KINDS ? kinds[k]->name : ""; }

float *rk_take(rk_place *p, size_t want, size_t least, size_t *got) {
  rack *r = p->rk; size_t left = r->pool_n - RK_RESERVE - r->pool_used, n = want; float *m;
  if (least > RK_RESERVE) least = RK_RESERVE;
  if (n > left) n = left;
  if (n < least) {                                    /* spent: every such line shares the reserve (it will sound wrong, not crash) */
    if (got) *got = least;
    memset(r->pool + r->pool_n - RK_RESERVE, 0, RK_RESERVE * sizeof(float));
    return r->pool + r->pool_n - RK_RESERVE;
  }
  m = r->pool + r->pool_used; r->pool_used += n;
  memset(m, 0, n * sizeof(float));
  r->longest += n;                                    /* lines in a row can hold sound as long as all of them together */
  if (got) *got = n;
  return m;
}

void rack_ctl_init(rack_ctl *c) {
  memset(c, 0, sizeof *c);
  c->power = 1; c->mix[0] = c->mix[1] = 1;
  for (int i = 0; i < RACK_PLACES; i++) c->place[i] = 1;
}

rack *rack_new(double rate) {
  rack *r;
  if (!(rate >= 8000 && rate <= 384000)) return NULL;
  r = (rack *)calloc(1, sizeof *r);
  if (!r) return NULL;
  r->rate = rate; r->bpm = 120;
  r->pool_n = (size_t)(RK_POOL_SECONDS * rate) + RK_RESERVE;
  r->pool = (float *)calloc(r->pool_n, sizeof(float));
  if (!r->pool) { free(r); return NULL; }
  rack_ctl_init(&r->ctl);
  for (int i = 0; i < RACK_PLACES; i++) { r->place[i].rk = r; r->place[i].rate = rate; r->place[i].bpm = 120; }
  r->mix_was[0] = r->mix_was[1] = 1;
  return r;
}
void rack_free(rack *r) { if (r) { free(r->pool); free(r); } }

/* every control where the file put it, and the effect's state silent */
static void place_start(rk_place *p) {
  const rk_fx *f = p->fx;
  memset(p->st, 0, sizeof p->st);
  if (!f) return;
  for (int i = 0; i < f->nctl; i++) p->v[i] = p->nat[i];
  p->wet = p->wet_was = (float)rk_clamp(p->v[0] / 100.0, 0, 1);
  f->start(p); p->fresh = 1;
}
void rack_reset(rack *r) {
  r->pool_used = 0; r->longest = 0; r->quiet = 0; r->beat = 0; r->host = 0; r->call = 0; r->song_gen++;
  for (int i = 0; i < RACK_PLACES; i++) place_start(&r->place[i]);
  r->mix_was[0] = r->ctl.mix[0]; r->mix_was[1] = r->ctl.mix[1];
}

static void unknown(rack *r, const char *what, const char *name) {
  if (r->nunknown < 16) {
    size_t a = strlen(what), b = strlen(name);
    if (a > 20) a = 20;
    if (b > 26) b = 26;
    memcpy(r->unknown[r->nunknown], what, a); r->unknown[r->nunknown][a] = ' ';
    memcpy(r->unknown[r->nunknown] + a + 1, name, b); r->unknown[r->nunknown][a + 1 + b] = 0;
    r->nunknown++;
  }
}
static void on_node(void *ctx, int place, const char *name, const char *cls) {
  rack *r = (rack *)ctx; rk_place *p = &r->place[place];
  p->fx = NULL; p->nmove = 0;
  memset(p->moved, 0, sizeof p->moved);
  for (int k = 0; k < RK_KINDS; k++) if (strcmp(kinds[k]->cls, cls) == 0) { p->fx = kinds[k]; break; }
  if (!p->fx) { if (strcmp(cls, "VDSPNodeBlank") != 0) unknown(r, "kind", cls[0] ? cls : name); return; }
  for (int i = 0; i < p->fx->nctl; i++) { p->nat[i] = p->fx->ctl[i].def; p->at[i] = p->pos[i] = (float)rk_pos_of(&p->fx->ctl[i], p->nat[i]); }
}
static void on_setting(void *ctx, int place, const char *name, const char *val) {
  rack *r = (rack *)ctx; rk_place *p = &r->place[place]; const rk_fx *f = p->fx;
  size_t n = strlen(name), base = n; int slot = -1; float v;
  if (!f) return;
  for (size_t i = n; i > 4; i--) {                    /* "Control_Mod12": the last "_Mod" with only digits after it */
    if (name[i - 1] >= '0' && name[i - 1] <= '9') continue;
    if (i < n && i >= 4 && memcmp(name + i - 4, "_Mod", 4) == 0) { base = i - 4; slot = atoi(name + i); }
    break;
  }
  for (int i = 0; i < f->nctl; i++) {
    const rk_ctl *c = &f->ctl[i];
    if (strlen(c->name) != base || memcmp(c->name, name, base) != 0) continue;
    if (slot < 0) {
      if (rk_text_value(c, val, val + strlen(val), &v)) {
        int word = c->names && c->kind != RK_ENUM && v > fmaxf(c->lo, c->hi), off = (c->taper == RT_DBOO || c->lo <= RK_OFF_DB + 1) && v <= RK_OFF_DB + 1;
        if (!word && !off) v = (float)rk_clamp(v, fminf(c->lo, c->hi), fmaxf(c->lo, c->hi));   /* a setting past the control's own way: its end */
        p->nat[i] = v; p->at[i] = p->pos[i] = (float)rk_pos_of(c, v);
      }
      else unknown(r, c->name, val);
    } else {
      rk_ctl pc = { "", RK_PCT, RT_LIN, -100, 100, 0, NULL };
      if (slot < RACK_SLOTS && p->nmove < RK_MAXMOVE && rk_text_value(&pc, val, val + strlen(val), &v) && v != 0) {
        p->move[p->nmove].ctl = (unsigned char)i; p->move[p->nmove].slot = (unsigned char)slot; p->move[p->nmove].depth = v / 100.f;
        p->nmove++; p->moved[i] = 1;
      }
    }
    return;
  }
  unknown(r, f->name, name);
}
int rack_load(rack *r, const char *xml, size_t len) {
  int rc;
  for (int i = 0; i < RACK_PLACES; i++) { r->place[i].fx = NULL; r->place[i].nmove = 0; }
  r->nunknown = 0;
  rc = xml ? rk_read_nodes(xml, len, r, on_node, on_setting) : -1;
  if (rc != 0) for (int i = 0; i < RACK_PLACES; i++) r->place[i].fx = NULL;
  rack_reset(r);
  return rc;
}
void rack_song(rack *r, double beat) { if (beat >= 0 && beat < 1e9) { r->beat = beat; r->song_gen++; } }
void rack_host_call(rack *r, long frames) { r->host = 0; r->call = frames > 0 ? frames : 0; }
void rack_host_buffers(rack *r) { rack_host_call(r, 0); }
void rack_tempo(rack *r, double bpm) {
  if (!(bpm >= 1 && bpm <= 999) || bpm == r->bpm) return;
  r->bpm = bpm;
  for (int i = 0; i < RACK_PLACES; i++) { r->place[i].bpm = bpm; r->place[i].fresh = 1; }
}
void rack_set(rack *r, const rack_ctl *c) {
  r->ctl = *c;
  if (r->ctl.nslots > RACK_SLOTS) r->ctl.nslots = RACK_SLOTS;
  if (r->ctl.nslots < 0) r->ctl.nslots = 0;
  for (int i = 0; i < 2; i++) r->ctl.mix[i] = (float)rk_clamp(r->ctl.mix[i], 0, 1);
}

/* where the slots have taken each moved control of a place; 1 when the effect must work its numbers out again */
static int place_controls(rack *r, rk_place *p) {
  const rk_fx *f = p->fx; int changed = p->fresh;
  if (p->nmove) {
    float at[RK_MAXCTL];
    for (int i = 0; i < f->nctl; i++) at[i] = p->pos[i];
    for (int m = 0; m < p->nmove; m++) {
      int s = p->move[m].slot;
      if (s < r->ctl.nslots) at[p->move[m].ctl] += p->move[m].depth * r->ctl.slot[s];
    }
    for (int i = 0; i < f->nctl; i++) p->at[i] = at[i];
    for (int i = 0; i < f->nctl; i++) if (p->moved[i] && !(f->ctl[i].names && f->ctl[i].kind != RK_ENUM && p->nat[i] > f->ctl[i].hi)) {   /* a word ("Auto", "Off") stays put */
      float v = (float)rk_nat_of(&f->ctl[i], at[i]);
      if (v != p->v[i]) { p->v[i] = v; if (i) changed = 1; }
    }
  }
  else for (int i = 0; i < f->nctl; i++) p->at[i] = p->pos[i];
  p->wet = (float)rk_clamp(p->v[0] / 100.0, 0, 1);
  p->fresh = 0;
  return changed;
}

/* one chain of three places over n frames: x is worked on where it lies */
static void chain(rack *r, int first, float *xl, float *xr, int n) {
  float yl[RK_BLOCK], yr[RK_BLOCK];
  for (int i = first; i < first + 3; i++) {
    rk_place *p = &r->place[i]; int on = r->ctl.place[i] > 0.5f;
    if (!p->fx || !on) { r->power_was[i] = 0; continue; }
    if (place_controls(r, p)) p->fx->set(p);
    if (p->wet <= 0 && p->wet_was <= 0 && !p->moved[0]) continue;            /* never heard: not worked */
    p->beat = r->beat; p->host = r->host; p->call = r->call; p->jumped = p->song_gen != r->song_gen; p->song_gen = r->song_gen;
    memcpy(yl, xl, (size_t)n * sizeof(float)); memcpy(yr, xr, (size_t)n * sizeof(float));
    p->fx->run(p, yl, yr, n);
    {   /* the mix, measured (WetMix 0, 25, 50, 75 %): most kinds go in a straight line from what came in to what the
           effect made; the Delay and TinCanVerb keep both at full up to the middle and turn one down past it */
      float w = p->wet_was, dw = (p->wet - p->wet_was) / (float)n;
      if (p->fx->both_full)
        for (int k = 0; k < n; k++) {
          float a, b; w += dw; a = w < 0.5f ? 1.0f : 2.0f - 2.0f * w; b = w < 0.5f ? 2.0f * w : 1.0f;
          xl[k] = a * xl[k] + b * yl[k]; xr[k] = a * xr[k] + b * yr[k];
        }
      else for (int k = 0; k < n; k++) { w += dw; xl[k] += w * (yl[k] - xl[k]); xr[k] += w * (yr[k] - xr[k]); }
      p->wet_was = p->wet;
    }
    r->power_was[i] = 1;
  }
}

void rack_render(rack *r, const float *al, const float *ar, const float *bl, const float *br, float *outl, float *outr, int frames) {
  float xl[RK_BLOCK], xr[RK_BLOCK], ul[RK_BLOCK], ur[RK_BLOCK], vl[RK_BLOCK], vr[RK_BLOCK];
  for (int done = 0; done < frames; ) {
    int n = frames - done > RK_BLOCK ? RK_BLOCK : frames - done; float peak = 0;
    const float *pal = al + done, *par = ar + done;
    for (int k = 0; k < n; k++) { float a = fabsf(pal[k]) + fabsf(par[k]); if (a > peak) peak = a; }
    if (bl && br) for (int k = 0; k < n; k++) { float a = fabsf(bl[done + k]) + fabsf(br[done + k]); if (a > peak) peak = a; }
    if (r->ctl.power <= 0.5f) {                        /* the whole rack stands aside */
      for (int k = 0; k < n; k++) {
        float l = pal[k] + (bl ? bl[done + k] : 0), rr = par[k] + (br ? br[done + k] : 0);
        outl[done + k] = l; outr[done + k] = rr;
      }
      r->quiet = peak < 1e-9f ? r->quiet + n : 0; done += n; r->beat += n * r->bpm / (60.0 * r->rate); r->host += n; continue;
    }
    {                                                 /* chain A, and how much of it is heard */
      float m = r->mix_was[0], dm = (r->ctl.mix[0] - m) / (float)n;
      memcpy(xl, pal, (size_t)n * sizeof(float)); memcpy(xr, par, (size_t)n * sizeof(float));
      chain(r, 0, xl, xr, n);
      for (int k = 0; k < n; k++) { m += dm; ul[k] = pal[k] + m * (xl[k] - pal[k]); ur[k] = par[k] + m * (xr[k] - par[k]); }
      r->mix_was[0] = r->ctl.mix[0];
    }
    {                                                 /* chain B: behind A, or beside it */
      float m = r->mix_was[1], dm = (r->ctl.mix[1] - m) / (float)n, opeak = 0;
      if (r->ctl.parallel) {
        for (int k = 0; k < n; k++) { vl[k] = bl ? bl[done + k] : 0; vr[k] = br ? br[done + k] : 0; }
      } else {                                        /* LAW bus B in series: it joins at the head of chain B */
        for (int k = 0; k < n; k++) { vl[k] = ul[k] + (bl ? bl[done + k] : 0); vr[k] = ur[k] + (br ? br[done + k] : 0); }
      }
      memcpy(xl, vl, (size_t)n * sizeof(float)); memcpy(xr, vr, (size_t)n * sizeof(float));
      chain(r, 3, xl, xr, n);
      for (int k = 0; k < n; k++) {
        float l, rr;
        m += dm; l = vl[k] + m * (xl[k] - vl[k]); rr = vr[k] + m * (xr[k] - vr[k]);
        if (r->ctl.parallel) { l += ul[k]; rr += ur[k]; }
        outl[done + k] = l; outr[done + k] = rr;
        { float a = fabsf(l) + fabsf(rr); if (a > opeak) opeak = a; }
      }
      r->mix_was[1] = r->ctl.mix[1];
      r->quiet = (peak < 1e-9f && opeak < 1e-7f) ? r->quiet + n : 0;
    }
    done += n; r->beat += n * r->bpm / (60.0 * r->rate); r->host += n;
  }
}

int rack_quiet(const rack *r) { return r->quiet > (long)r->longest + (long)(0.25 * r->rate); }
const char *rack_place_name(const rack *r, int place) { return place >= 0 && place < RACK_PLACES && r->place[place].fx ? r->place[place].fx->name : ""; }
int rack_place_moves(const rack *r, int place) { return place >= 0 && place < RACK_PLACES ? r->place[place].nmove : 0; }
double rack_place_value(const rack *r, int place, const char *control) {
  const rk_place *p;
  if (place < 0 || place >= RACK_PLACES || !r->place[place].fx) return 0;
  p = &r->place[place];
  for (int i = 0; i < p->fx->nctl; i++) if (strcmp(p->fx->ctl[i].name, control) == 0) return p->v[i];
  return 0;
}
int rack_unknown(const rack *r) { return r->nunknown; }
const char *rack_unknown_name(const rack *r, int i) { return i >= 0 && i < r->nunknown ? r->unknown[i] : ""; }

/* ---------------------------------------------------------------- the small parts that are not inline ---------- */
void rk_bq_set(rk_bq *c, int kind, double hz, double q, double db, double rate) {
  double w0, cs, sn, al, A, b0, b1, b2, a0, a1, a2;
  if (hz > 0.49 * rate) hz = 0.49 * rate;
  if (hz < 1e-3) hz = 1e-3;
  if (q < 1e-3) q = 1e-3;
  w0 = 2 * RK_PI * hz / rate; cs = cos(w0); sn = sin(w0); al = sn / (2 * q); A = pow(10.0, db / 40.0);
  switch (kind) {
    case BQ_LP: b0 = (1 - cs) / 2; b1 = 1 - cs; b2 = b0; a0 = 1 + al; a1 = -2 * cs; a2 = 1 - al; break;
    case BQ_HP: b0 = (1 + cs) / 2; b1 = -(1 + cs); b2 = b0; a0 = 1 + al; a1 = -2 * cs; a2 = 1 - al; break;
    case BQ_BP: b0 = al; b1 = 0; b2 = -al; a0 = 1 + al; a1 = -2 * cs; a2 = 1 - al; break;
    case BQ_NOTCH: b0 = 1; b1 = -2 * cs; b2 = 1; a0 = 1 + al; a1 = -2 * cs; a2 = 1 - al; break;
    case BQ_AP: b0 = 1 - al; b1 = -2 * cs; b2 = 1 + al; a0 = 1 + al; a1 = -2 * cs; a2 = 1 - al; break;
    case BQ_PEAK: b0 = 1 + al * A; b1 = -2 * cs; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * cs; a2 = 1 - al / A; break;
    case BQ_LOSHELF: { double s = 2 * sqrt(A) * al;
      b0 = A * ((A + 1) - (A - 1) * cs + s); b1 = 2 * A * ((A - 1) - (A + 1) * cs); b2 = A * ((A + 1) - (A - 1) * cs - s);
      a0 = (A + 1) + (A - 1) * cs + s; a1 = -2 * ((A - 1) + (A + 1) * cs); a2 = (A + 1) + (A - 1) * cs - s; break; }
    case BQ_HISHELF: { double s = 2 * sqrt(A) * al;
      b0 = A * ((A + 1) + (A - 1) * cs + s); b1 = -2 * A * ((A - 1) + (A + 1) * cs); b2 = A * ((A + 1) + (A - 1) * cs - s);
      a0 = (A + 1) - (A - 1) * cs + s; a1 = 2 * ((A - 1) - (A + 1) * cs); a2 = (A + 1) - (A - 1) * cs - s; break; }
    case BQ_LP1: { double g = tan(w0 / 2); b0 = g / (1 + g); b1 = b0; b2 = 0; a0 = 1; a1 = (g - 1) / (g + 1); a2 = 0; break; }
    case BQ_HP1: { double g = tan(w0 / 2); b0 = 1 / (1 + g); b1 = -b0; b2 = 0; a0 = 1; a1 = (g - 1) / (g + 1); a2 = 0; break; }
    default: b0 = 1; b1 = b2 = 0; a0 = 1; a1 = a2 = 0;
  }
  c->b0 = b0 / a0; c->b1 = b1 / a0; c->b2 = b2 / a0; c->a1 = a1 / a0; c->a2 = a2 / a0;
}
double rk_bq_gain(const rk_bq *c, double hz, double rate) {
  double w = 2 * RK_PI * hz / rate, c1 = cos(w), s1 = sin(w), c2 = cos(2 * w), s2 = sin(2 * w);
  double nr = c->b0 + c->b1 * c1 + c->b2 * c2, ni = -(c->b1 * s1 + c->b2 * s2), dr = 1 + c->a1 * c1 + c->a2 * c2, di = -(c->a1 * s1 + c->a2 * s2);
  return sqrt((nr * nr + ni * ni) / (dr * dr + di * di));
}
