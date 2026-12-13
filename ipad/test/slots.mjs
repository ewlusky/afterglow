// A person's own sounds in the engine's slots (the iPad build, AG_PCM), under Node with made-up samples: the pitch
// follows the key, a loop holds, a one-shot ends, stereo stays stereo, velocity picks the layer, a slot replaced or
// cleared stops its voices, bad tables are refused, and the memory is used again. Run after `sh ipad/build.sh`:
// node ipad/test/slots.mjs
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
import fs from 'fs';
import { Heap, slotLoad } from '../core/engine.js';
import { packSound, packZones, melodicSound, kitSound } from '../core/library.js';
import { sine, click } from './fixtures.mjs';
const here = new URL('.', import.meta.url).pathname;
const bytes = fs.readFileSync(here + '../dist/engine.wasm');
let fails = 0; const ok = (c, m) => { console.log((c ? 'ok   ' : 'FAIL ') + m); if (!c) fails++; };
const SR = 48000;
const E = new WebAssembly.Instance(new WebAssembly.Module(bytes), {}).exports;
E.g_init(SR);
const str = (X, p) => { const b = new Uint8Array(X.memory.buffer); let e = p; while (b[e]) e++; return Buffer.from(b.subarray(p, e)).toString(); };
const heap = new Heap(E), mem = [];
const B = E.g_builtin_count();
ok(E.g_slots() === 24 && E.g_slot_zones() === 512 && B === 31, `24 slots of 512 zones after the ${B} built-in sounds`);

// a melodic test sound, its sends off (so what comes out is the sample itself)
const quiet = (d) => ({ ...d, cho: 0, dly: 0, rev: 0 });
const tone = (name, gain = 1, r = 0.15) => packSound(quiet(melodicSound({ name, cat: 0, col: [0x22aaff, 0xff2288], release: r }, gain)));
const zone = (o) => ({ lokey: 0, hikey: 127, root: 69, lovel: 0, hivel: 127, tune: 0, vol: 0, ...o });
function load(X, hp, mm, slot, sound, zones, pcm, sampleOf = (z) => z.s) {
  const zb = packZones(zones, sampleOf);
  return slotLoad(X, hp, mm, { slot, key: 'k' + slot, sound: sound.buffer.slice(0), zones: zb.buffer, nz: zones.length,
    pcm: pcm.map((p) => ({ data: p.data, frames: p.frames, rate: p.rate, ls: p.ls || 0, le: p.le || 0, ch: p.ch })) });
}
function render(secs) {                              // -> { L, R } of secs
  const n = Math.round(secs * SR / 128) * 128, L = new Float32Array(n), R = new Float32Array(n);
  for (let o = 0; o < n; o += 128) {
    const p = E.g_render(128);
    L.set(new Float32Array(E.memory.buffer, p, 128), o); R.set(new Float32Array(E.memory.buffer, E.g_out_r(), 128), o);
  }
  return { L, R };
}
const rms = (x, a = 0, b = x.length) => { let s = 0; for (let i = a; i < b; i++) s += x[i] * x[i]; return Math.sqrt(s / Math.max(1, b - a)); };
const freq = (x, a, b) => { let n = 0, first = -1, last = -1; for (let i = a + 1; i < b; i++) if (x[i - 1] < 0 && x[i] >= 0) { n++; if (first < 0) first = i; last = i; } return n > 1 ? (n - 1) * SR / (last - first) : 0; };
const voices = () => new Float32Array(E.memory.buffer, E.g_snap(), E.g_snap_len())[1];
const on = (note, vel = 100) => E.g_midi_pad(0x91, note, vel), off = (note) => E.g_midi_pad(0x81, note, 0);
const setSound = (id) => E.g_set(1, 0, id);

// 1. a looped A (440 Hz at 44.1 kHz, the loop its last half second)
const a440 = { ...sine(440, 44100, 1.0, 0.5), ls: 22050, le: 44100 };
ok(load(E, heap, mem, 0, tone('TEST SINE'), [zone({ s: 0 })], [a440]) === 1, 'a looped sine goes into slot 0');
ok(E.g_sound_count() === B + 1 && str(E, E.g_sound_name(B)) === 'TEST SINE', `it is sound ${B}, TEST SINE`);
setSound(B);
on(69); let r = render(0.6);
let f = freq(r.L, Math.round(0.1 * SR), r.L.length);
ok(Math.abs(f - 440) < 3, `A4 plays at ${f.toFixed(1)} Hz (44.1 kHz sample, 48 kHz out)`);
off(69); render(0.6);
on(81); r = render(0.5); f = freq(r.L, Math.round(0.1 * SR), r.L.length);
ok(Math.abs(f - 880) < 6, `an octave up: ${f.toFixed(1)} Hz`);
off(81); render(0.6);
on(69); r = render(3.0);
const tail = rms(r.L, Math.round(2.5 * SR)), head = rms(r.L, Math.round(0.2 * SR), Math.round(0.7 * SR));
ok(tail > 0.5 * head && tail > 0.01, `held 3 s on a 1 s sample, the loop holds (rms ${head.toFixed(3)} -> ${tail.toFixed(3)})`);
off(69); r = render(1.0);
ok(voices() === 0 && rms(r.L, Math.round(0.8 * SR)) < 1e-4, 'let go, it ends after its release');

// 2. a one-shot ends by itself, even held
ok(load(E, heap, mem, 1, tone('ONE SHOT', 1, 2), [zone({ s: 0 })], [sine(440, 44100, 0.3, 0.5)]) === 1, 'a 0.3 s one-shot goes into slot 1');
setSound(B + 1); on(69); render(0.15);
const v1 = voices(); render(0.5);
ok(v1 === 1 && voices() === 0, 'held, it plays to its end and stops (no loop: no endless silence)');
off(69); render(0.2);

// 3. stereo stays stereo
ok(load(E, heap, mem, 2, tone('LEFT ONLY'), [zone({ s: 0 })], [{ ...sine(440, 44100, 1.0, 0.5, 0), ls: 22050, le: 44100 }]) === 1, 'a stereo sample (left a sine, right silent)');
setSound(B + 2); on(69); r = render(0.5);
const rl = rms(r.L, Math.round(0.1 * SR)), rr = rms(r.R, Math.round(0.1 * SR));
ok(rl > 0.02 && rr < 0.02 * rl, `its channels come out apart (left ${rl.toFixed(3)}, right ${rr.toFixed(4)})`);
off(69); render(0.6);

// 4. velocity picks the layer
ok(load(E, heap, mem, 3, tone('LAYERS'), [zone({ s: 0, hivel: 63 }), zone({ s: 1, lovel: 64 })],
  [{ ...sine(440, 44100, 1, 0.5), ls: 0, le: 44100 }, { ...sine(660, 44100, 1, 0.5), ls: 0, le: 44100 }]) === 1, 'two velocity layers (440 Hz soft, 660 Hz hard)');
setSound(B + 3);
on(69, 25); r = render(0.4); const fs1 = freq(r.L, Math.round(0.1 * SR), r.L.length); off(69); render(0.5);
on(69, 125); r = render(0.4); const fs2 = freq(r.L, Math.round(0.1 * SR), r.L.length); off(69); render(0.5);
ok(Math.abs(fs1 - 440) < 4 && Math.abs(fs2 - 660) < 6, `a soft touch plays the soft layer (${fs1.toFixed(0)} Hz), a hard one the hard (${fs2.toFixed(0)} Hz)`);

// 5. a slot replaced while it plays: its voices stop at once; cleared: nothing plays
setSound(B); on(69); render(0.2);
ok(voices() === 1, 'slot 0 plays');
ok(load(E, heap, mem, 0, tone('NEW SINE'), [zone({ s: 0 })], [a440]) === 1 && (render(128 / SR), voices() === 0), 'slot 0 filled again while it played: its voice stopped');
off(69); render(0.2);
on(69); render(0.2); ok(voices() === 1 && str(E, E.g_sound_name(B)) === 'NEW SINE', 'and plays the new sound');
off(69); render(0.5);
E.g_pcm_clear(0); for (const [a, n] of mem[0]) heap.release(a, n); mem[0] = [];
on(69); render(0.2); ok(voices() === 0, 'cleared: a key plays nothing'); off(69);

// 6. bad tables are refused (and leave the slot empty)
const bad = [
  ['a zone naming a sample that is not there', [zone({ s: 1 })], [a440]],
  ['a loop past the end', [zone({ s: 0 })], [{ ...a440, le: 44101 }]],
  ['a loop that starts at its end', [zone({ s: 0 })], [{ ...a440, ls: 44100 }]],
  ['three channels', [zone({ s: 0 })], [{ ...a440, ch: 3 }]],
  ['a rate of 1 kHz', [zone({ s: 0 })], [{ ...a440, rate: 1000 }]],
  ['keys the wrong way round', [zone({ s: 0, lokey: 70, hikey: 60 })], [a440]],
  ['no zones', [], [a440]],
];
for (const [what, zs, pcm] of bad) ok(load(E, heap, mem, 4, tone('BAD'), zs, pcm) === 0, 'refused: ' + what);
ok(E.g_pcm_slot(24, 1, 0, 0) === 0 && E.g_pcm_slot(-1, 1, 0, 0) === 0, 'refused: a slot that does not exist');

// 7. a kit: pads, their names and colours (the page's second copy: tables only, no samples)
const X = new WebAssembly.Instance(new WebAssembly.Module(bytes), {}).exports; X.g_init(SR);
const kz = Array.from({ length: 16 }, (_, p) => ({ lokey: 36 + p, hikey: 36 + p, root: 36 + p, lovel: 0, hivel: 127, s: p, name: 'PAD ' + p, pcol: 0x010203 * (p + 1) }));
const kitBytes = packSound(kitSound({ name: 'TEST KIT', col: [0xff6b3d, 0xffd23f] }, 1));
{
  const sc = X.g_scratch(), b = new Uint8Array(X.memory.buffer);
  b.set(kitBytes, sc); b.set(packZones(kz, (z) => z.s), sc + 184);
  ok(X.g_pcm_slot(5, 16, 0, 0) === 1, 'a kit\'s tables (no samples) go into the page\'s copy');
  const s = B + 5;
  ok(X.g_sound_is_kit(s) === 1 && str(X, X.g_sound_name(s)) === 'TEST KIT' && str(X, X.g_kit_pad(s, 3)) === 'PAD 3' && (X.g_kit_col(s, 3) & 0xffffff) === 0x04080c,
    `the page reads it: a kit, its pads' names (${str(X, X.g_kit_pad(s, 3))}) and colours`);
}
ok(load(E, heap, mem, 5, kitBytes, kz, kz.map((z, p) => click(44100, 0.25, 0.8, 80 + 30 * p))) === 1, 'the kit with its samples in the playing copy');
setSound(B + 5); on(36); r = render(0.1); const k1 = rms(r.L); off(36); render(0.4);
on(37 + 14); r = render(0.1); const k2 = rms(r.L); off(51); render(0.4);
ok(k1 > 0.01 && k2 > 0.01, `its pads play (${k1.toFixed(3)}, ${k2.toFixed(3)})`);

// 8. many voices of stereo samples: fast enough
ok(load(E, heap, mem, 6, tone('WIDE'), [zone({ s: 0 })], [{ ...sine(330, 44100, 2, 0.1, 331), ls: 44100, le: 88200 }]) === 1, 'a stereo pad sound');
setSound(B + 6);
for (let n = 0; n < 24; n++) on(40 + n, 90);
const t0 = process.hrtime.bigint(); render(2); const ms = Number(process.hrtime.bigint() - t0) / 1e6;
ok(voices() === 24 && ms < 600, `24 stereo voices: 2 s of sound in ${ms.toFixed(0)} ms`);
for (let n = 0; n < 24; n++) off(40 + n);
render(1);

// 9. the memory is used again: a 20 MB stereo sound loaded ten times into one slot
const huge = { ...sine(220, 44100, 120, 0.3, 221), ls: 0, le: 0 };
huge.le = huge.frames; huge.ls = huge.frames - 44100;
ok(load(E, heap, mem, 7, tone('HUGE'), [zone({ s: 0 })], [huge]) === 1, `a ${(huge.data.byteLength / 1048576).toFixed(0)} MB sound in slot 7`);
const m1 = E.memory.buffer.byteLength;
for (let i = 0; i < 9; i++) load(E, heap, mem, 7, tone('HUGE'), [zone({ s: 0 })], [huge]);
const m2 = E.memory.buffer.byteLength;
ok(m2 - m1 < 4 * 1048576, `loaded ten times, the memory stays ${(m2 / 1048576).toFixed(0)} MB (was ${(m1 / 1048576).toFixed(0)} MB)`);
setSound(B + 7); on(57); r = render(0.3); ok(rms(r.L, 4800) > 0.01, 'and it plays'); off(57);

console.log(fails ? `${fails} FAILED` : 'all passed');
process.exit(fails ? 1 : 0);
