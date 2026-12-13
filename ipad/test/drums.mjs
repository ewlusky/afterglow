// ATELIER Drums in the engine (the iPad build: AG_PARTS, AG_GROOVE), under Node with a made-up kit: a pad plays any
// kit's pad, a part's PITCH, LEVEL, DECAY and TONE do what they say, a closed hat chokes the open one, and the groove
// plays the style's steps on time (its faders, SWING, FILL and the crash after it, stopping). Run after
// `sh ipad/build.sh`: node ipad/test/drums.mjs
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
import fs from 'fs';
import { Heap, slotLoad, S, PE, ROLE, readSnap } from '../core/engine.js';
import { packSound, packZones, kitSound } from '../core/library.js';
import { sine, click } from './fixtures.mjs';
const here = new URL('.', import.meta.url).pathname;
const bytes = fs.readFileSync(here + '../dist/engine.wasm');
let fails = 0; const ok = (c, m) => { console.log((c ? 'ok   ' : 'FAIL ') + m); if (!c) fails++; };
const SR = 48000;
const E = new WebAssembly.Instance(new WebAssembly.Module(bytes), {}).exports;
E.g_init(SR);
const heap = new Heap(E), mem = [];
const B = E.g_builtin_count(), NV = E.g_get(90, 0);
ok(E.g_get(93, 0) === PE.FILL, `the page's event numbers are the engine's (the last is ${E.g_get(93, 0)})`);
const set = (what, a, v) => E.g_set(what, a, v), post = (ev, a = 0, b = 0) => E.g_post(ev, a, b);
const snap = () => readSnap(new Float32Array(E.memory.buffer, E.g_snap(), E.g_snap_len()), NV);

// ---- a made-up kit: pad p a falling sine of its own (120 + 60 p Hz); pad 1 a long ringing tone; pad 2 a short tick;
// pad 3 a long noise (an "open hat"); pad 4 noise for the tone test. Its sends off, so what comes out is the samples.
function noise(rate, secs, amp, seed = 1) {
  const n = Math.round(rate * secs), d = new Int16Array(n); let x = seed;
  for (let i = 0; i < n; i++) { x ^= x << 13; x ^= x >>> 17; x ^= x << 5; d[i] = Math.round(amp * 32767 * ((x >>> 0) / 4294967296 * 2 - 1)); }
  return { data: d, rate, ch: 1, frames: n };
}
function ringing(f, rate, secs, tau, amp = 0.6) {
  const n = Math.round(rate * secs), d = new Int16Array(n);
  for (let i = 0; i < n; i++) d[i] = Math.round(32767 * amp * Math.exp(-i / (rate * tau)) * Math.sin(2 * Math.PI * f * i / rate));
  return { data: d, rate, ch: 1, frames: n };
}
const pcmOf = (p) => (p === 1 ? ringing(300, 48000, 2.0, 0.35) : p === 2 ? click(48000, 0.03, 0.6, 2000) : p === 3 ? noise(48000, 1.5, 0.4, 7)
  : p === 4 ? noise(48000, 0.8, 0.4, 3) : click(48000, 0.4, 0.8, 120 + 60 * p));
const kitDef = (name) => ({ ...kitSound({ name, col: [0xff6b3d, 0xffd23f] }, 1), cho: 0, dly: 0, rev: 0 });
function loadKit(slot, name, pcm) {
  const zones = Array.from({ length: 16 }, (_, p) => ({ lokey: 36 + p, hikey: 36 + p, root: 36 + p, lovel: 0, hivel: 127, tune: 0, vol: 0, pad: p, name: 'PAD ' + p, s: p }));
  return slotLoad(E, heap, mem, { slot, key: name, sound: packSound(kitDef(name)).buffer.slice(0), zones: packZones(zones, (z) => z.s).buffer,
    nz: 16, pcm: pcm.map((x) => ({ data: x.data, frames: x.frames, rate: x.rate, ls: 0, le: 0, ch: x.ch })) });
}
ok(loadKit(0, 'TEST KIT', Array.from({ length: 16 }, (_, p) => pcmOf(p))) === 1, 'a made-up kit goes into slot 0');
ok(loadKit(1, 'OTHER KIT', Array.from({ length: 16 }, (_, p) => click(48000, 0.4, 0.8, 1000 + 50 * p))) === 1, 'and another into slot 1');
const KIT = B, OTHER = B + 1, T = 1;

function render(secs) {
  const n = Math.round(secs * SR / 128) * 128, L = new Float32Array(n);
  for (let o = 0; o < n; o += 128) L.set(new Float32Array(E.memory.buffer, E.g_render(128), 128), o);
  return L;
}
const rms = (x, a = 0, b = x.length) => { let s = 0; for (let i = a; i < b; i++) s += x[i] * x[i]; return Math.sqrt(s / Math.max(1, b - a)); };
const peak = (x, a = 0, b = x.length) => { let m = 0; for (let i = a; i < b; i++) m = Math.max(m, Math.abs(x[i])); return m; };
const freq = (x, a, b) => { let n = 0, first = -1, last = -1; for (let i = a + 1; i < b; i++) if (x[i - 1] < 0 && x[i] >= 0) { n++; if (first < 0) first = i; last = i; } return n > 1 ? (n - 1) * SR / (last - first) : 0; };
const at = (s) => Math.round(s * SR);
const hit = (pad, vel = 110) => { E.g_midi_pad(0x92, 36 + pad, vel); E.g_midi_pad(0x82, 36 + pad, 0); };
const quiet = () => { post(PE.PANIC); render(0.3); };
const part = (pad, what, v) => set(what, T | (pad << 2), v);

// ---- the track: its own kit, played from the screen's 4 x 4 --------------------------------------------------------
set(S.SOUND, T, KIT); post(PE.SELECT, T); set(S.VOLUME, 0, 0.5);
render(0.05);
hit(0); let x = render(0.2);
let f = freq(x, at(0.01), at(0.15));
ok(Math.abs(f - 120) < 4, `parts off: pad 0 plays the kit's own pad 0 (${f.toFixed(1)} Hz)`);
quiet();

// ---- parts: pad 0 plays the other kit's pad 5, then its knobs ------------------------------------------------------
set(S.PARTS_ON, T, 1);
hit(0); x = render(0.2); f = freq(x, at(0.01), at(0.15));
ok(Math.abs(f - 120) < 4, `parts on, nothing changed: still pad 0's own (${f.toFixed(1)} Hz)`);
quiet();
part(0, S.PART_SOUND, OTHER); part(0, S.PART_PAD, 5);
hit(0); render(0.005);
const v0 = snap().voices.find((v) => v.track === T);
x = render(0.2); f = freq(x, at(0.01), at(0.15));
ok(Math.abs(f - 1250) < 15, `pad 0 now plays the other kit's pad 5 (${f.toFixed(1)} Hz)`);
ok(v0 && v0.note === 36, `and the screen sees pad 0 light (note ${v0 && v0.note})`);
quiet();
part(0, S.PART_PITCH, 12);
hit(0); x = render(0.2); f = freq(x, at(0.01), at(0.15));
ok(Math.abs(f - 2500) < 30, `PITCH +12: an octave up (${f.toFixed(1)} Hz)`);
quiet(); part(0, S.PART_PITCH, 0);
hit(0); const loud = rms(render(0.2), at(0.005), at(0.1)); quiet();
part(0, S.PART_LEVEL, 0.4);
hit(0); const soft = rms(render(0.2), at(0.005), at(0.1)); quiet();
ok(Math.abs(20 * Math.log10(soft / loud) + 12.04) < 1.0, `LEVEL 0.4: ${(20 * Math.log10(soft / loud)).toFixed(1)} dB (as a track's level: -12)`);
part(0, S.PART_LEVEL, 0.8);

// DECAY on pad 1 (a tone ringing 2 s)
const ringOf = (d) => { part(1, S.PART_DECAY, d); hit(1); const y = render(1.4); const r = { head: peak(y, 0, at(0.03)), mid: rms(y, at(0.5), at(0.9)), late: rms(y, at(0.9), at(1.3)), v: snap().voices.filter((v) => v.track === T).length }; quiet(); return r; };
const d0 = ringOf(0), dn = ringOf(-0.6), dp = ringOf(1);
ok(dn.mid < 0.05 * d0.mid && dn.v === 0, `DECAY -0.6: gone by 0.5 s (${(dn.mid / d0.mid).toFixed(3)} of the tail), its voice free`);
ok(d0.v === 1, 'DECAY 0: the sample rings on to its end');
ok(dp.late > 2.5 * d0.late && Math.abs(dp.head / d0.head - 1) < 0.1,
  `DECAY +1: the tail lifted ${(20 * Math.log10(dp.late / d0.late)).toFixed(1)} dB, the hit as it was (${(dp.head / d0.head).toFixed(2)})`);
part(1, S.PART_DECAY, 0);

// TONE on pad 4 (noise): a low-pass closes, a high-pass opens
const hf = (y) => { let s = 0; for (let i = 1; i < y.length; i++) s += (y[i] - y[i - 1]) ** 2; return Math.sqrt(s / y.length); };
const lf = (y) => {                                  // what is under ~150 Hz: four one-poles (24 dB an octave)
  const m = new Float32Array(y.length), a = [0, 0, 0, 0];
  for (let i = 0; i < y.length; i++) { let u = y[i]; for (let k = 0; k < 4; k++) { a[k] += 0.02 * (u - a[k]); u = a[k]; } m[i] = u; }
  return rms(m);
};
const toneOf = (t) => { part(4, S.PART_TONE, t); hit(4); const y = render(0.4).subarray(at(0.1), at(0.35)); quiet(); return { hf: hf(y), lf: lf(y) }; };
const t0 = toneOf(0), tlo = toneOf(-0.8), thi = toneOf(0.8);
ok(tlo.hf < 0.15 * t0.hf, `TONE -0.8: the highs closed off (${(20 * Math.log10(tlo.hf / t0.hf)).toFixed(1)} dB)`);
ok(thi.lf < 0.3 * t0.lf && thi.hf > 0.5 * t0.hf, `TONE +0.8: the lows gone (${(20 * Math.log10(thi.lf / t0.lf)).toFixed(1)} dB), the highs kept`);
part(4, S.PART_TONE, 0);

// a closed hat chokes the open one (roles), not without them
const chokeOf = (roles) => {
  part(3, S.PART_ROLE, roles ? ROLE.OPEN : 0); part(2, S.PART_ROLE, roles ? ROLE.HAT : 0);
  hit(3); render(0.1); hit(2); const y = render(0.4); quiet(); return rms(y, at(0.15), at(0.35));
};
const open = chokeOf(false), choked = chokeOf(true);
ok(choked < 0.02 * open, `a closed hat chokes the open one (${open.toFixed(4)} -> ${choked.toFixed(5)})`);

// a part whose kit went away: the pad's own
E.g_pcm_clear(1); part(0, S.PART_PITCH, 12);
hit(0); x = render(0.2); f = freq(x, at(0.01), at(0.15));
ok(Math.abs(f - 240) < 8, `its kit cleared, pad 0 plays the track's own pad 0, with its pitch (${f.toFixed(1)} Hz)`);
quiet();
part(0, S.PART_SOUND, -1); part(0, S.PART_PAD, 0); part(0, S.PART_PITCH, 0);

// ---- the groove ----------------------------------------------------------------------------------------------------
// roles: 0 KICK, 1 SNARE, 2 HAT, 3 OPEN, 5 7 9 TOM, 13 CYMBAL; a click each (pad 1's tone and pad 3's noise put back)
ok(loadKit(0, 'TEST KIT', Array.from({ length: 16 }, (_, p) => ringing(120 + 60 * p, 48000, 0.08, 0.008, 0.8))) === 1, 'the kit again, a short click on every pad');
const roles = { 0: ROLE.KICK, 1: ROLE.SNARE, 2: ROLE.HAT, 3: ROLE.OPEN, 5: ROLE.TOM, 7: ROLE.TOM, 9: ROLE.TOM, 13: ROLE.CYMBAL };
for (let p = 0; p < 16; p++) part(p, S.PART_ROLE, roles[p] || 0);
set(S.TEMPO, 0, 120);                                // a sixteenth: 6000 frames
const STEP = 6000;
const W = { KICK: '90000004008001029060000000840020' };   // BREAK's kick (ag_groove.h)
const dens = (k, s, h, p) => { set(S.GV_DENS, 0, k); set(S.GV_DENS, 1, s); set(S.GV_DENS, 2, h); set(S.GV_DENS, 3, p); };
set(S.GV_TRACK, 0, T); set(S.GV_STYLE, 0, 0); set(S.GV_VARY, 0, 0); set(S.GV_SWING, 0, 0);
function onsets(y, thr = 0.03, gap = 2000) {
  const out = []; let quietFor = gap;
  for (let i = 0; i < y.length; i++) { if (Math.abs(y[i]) > thr) { if (quietFor >= gap) out.push(i); quietFor = 0; } else quietFor++; }
  return out;
}
const grooveRun = (secs) => { const h0 = snap().gv.hits; post(PE.GROOVE, 1); const y = render(secs); return { y, hits: snap().gv.hits - h0 }; };
const stop = () => { post(PE.GROOVE, 0); render(0.4); };

set(S.GV_LANES, 0, 0x0001); dens(1, 0, 0, 0);
let g = grooveRun(32 * STEP / SR);
const want = [...W.KICK].map((c, i) => (c > '0' ? i : -1)).filter((i) => i >= 0);
let got = onsets(g.y);
ok(g.hits === want.length, `KICK full, the kick lane alone: ${g.hits} hits in two bars (the style has ${want.length})`);
const late = got.map((o, k) => o - want[k] * STEP);
ok(got.length === want.length && late.every((d) => d >= -40 && d <= 40), `each on its sixteenth (off by ${Math.min(...late)}..${Math.max(...late)} frames)`);
const s0 = snap();
ok(s0.gv.run && s0.clock.run && s0.gv.step >= 0, `it plays, the clock runs (step ${s0.gv.step})`);
stop();
ok(!snap().gv.run && !snap().clock.run && snap().gv.step === -1, 'stopped: the clock stops too (no loop plays)');

dens(0.6, 0, 0, 0);
g = grooveRun(32 * STEP / SR);
ok(g.hits === 7, `KICK at 0.6: only the steps of weight 4 or more (${g.hits} of 10)`);
stop();
dens(0, 0, 0, 0);
g = grooveRun(32 * STEP / SR);
ok(g.hits === 0, `every fader down: silence (${g.hits} hits)`);
stop();

set(S.GV_SWING, 0, 1); dens(1, 0, 0, 0);
g = grooveRun(32 * STEP / SR); got = onsets(g.y);
const sw = got.map((o, k) => o - want[k] * STEP - (want[k] & 1 ? STEP / 2 : 0));
ok(got.length === want.length && sw.every((d) => d >= -40 && d <= 40), `SWING full: every odd sixteenth half a step late (${Math.min(...sw)}..${Math.max(...sw)})`);
stop(); set(S.GV_SWING, 0, 0);

// FILL held through the first bar: snares on eighths, sixteenths, then down the toms; let go, the next bar a crash
set(S.GV_LANES, 0, 0xffff); dens(0, 0.6, 0, 0.5);
post(PE.FILL, 1); g = grooveRun(16 * STEP / SR - 0.02);
const fillHits = g.hits;
post(PE.FILL, 0); render(0.03);
const crash = snap().voices.filter((v) => v.track === T).map((v) => v.note);
ok(fillHits === 12, `FILL for a bar: 4 eighths, 4 sixteenths, 4 toms (${fillHits} notes)`);
ok(crash.includes(36 + 13), `let go: the next bar opens with the crash (pads sounding: ${crash.map((n) => n - 36).join(' ')})`);
stop();

// the arp follows the groove's clock: a held chord's arp on the sixteenth grid while the groove plays
console.log(fails ? `${fails} FAILED` : 'all passed');
process.exit(fails ? 1 : 0);
