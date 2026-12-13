// The engine's WebAssembly build under Node: it loads with no imports, plays a finger, and Smart Chords and the arp
// answer. Run after `sh ipad/build.sh`: node ipad/test/engine.mjs
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
import fs from 'fs';
const here = new URL('.', import.meta.url).pathname;
const bytes = fs.readFileSync(here + '../dist/engine.wasm');
const mod = new WebAssembly.Module(bytes);
let fails = 0; const ok = (c, m) => { console.log((c ? 'ok   ' : 'FAIL ') + m); if (!c) fails++; };
ok(WebAssembly.Module.imports(mod).length === 0, 'the engine needs nothing from the page (no imports)');
const E = new WebAssembly.Instance(mod, {}).exports;
const str = (p) => { const b = new Uint8Array(E.memory.buffer); let e = p; while (b[e]) e++; return Buffer.from(b.subarray(p, e)).toString(); };
E.g_init(48000);
ok(E.g_sound_count() >= 31 && str(E.g_sound_name(0)) === 'AFTERGLOW', `${E.g_sound_count()} sounds, the first AFTERGLOW`);
const render = (blocks) => { let pk = 0, ss = 0, n = 0; for (let b = 0; b < blocks; b++) { const p = E.g_render(128); for (const x of new Float32Array(E.memory.buffer, p, 128)) { pk = Math.max(pk, Math.abs(x)); ss += x * x; n++; } } return { pk, rms: Math.sqrt(ss / n) }; };
const snap = () => new Float32Array(E.memory.buffer, E.g_snap(), E.g_snap_len());
E.g_midi_pad(0xB1, 74, 64); E.g_midi_pad(0x91, 60, 100);
let r = render(100); ok(r.pk > 0.05 && r.pk <= 1, `a finger on channel 2 sounds (peak ${r.pk.toFixed(3)})`);
E.g_midi_pad(0x81, 60, 0); render(800);
ok(snap()[1] === 0, 'let go, it ends');
E.g_set(30, 0, 1);                                   // Smart Chords on
const d = []; for (let i = 0; i < 7; i++) { const n = E.g_degree_chord(0, i); d.push(str(E.g_chord_name(E.g_degree_root(), E.g_degree_ivs(), n))); }
ok(d.join(' ') === 'Cm Ddim Eb Fm Gm Ab Bb', 'C minor\'s chords: ' + d.join(' '));
E.g_midi_pad(0x91, 60, 100); render(40);
ok(snap()[1] >= 3, `one finger, a chord (${snap()[1]} voices)`);
E.g_midi_pad(0x81, 60, 0); render(800);
E.g_set(30, 0, 0); E.g_set(40, 0, 1);                // the arp on (WONKY RHYTHM)
const n0 = snap()[14]; E.g_midi_pad(0x91, 60, 100);
const t0 = process.hrtime.bigint(); render(375 * 2); const ms = Number(process.hrtime.bigint() - t0) / 1e6;
ok(snap()[14] - n0 >= 6, `the arp plays (${snap()[14] - n0} notes in 2 s)`);
ok(ms < 400, `2 s of sound in ${ms.toFixed(0)} ms`);
console.log(fails ? `${fails} FAILED` : 'all passed');
process.exit(fails ? 1 : 0);
