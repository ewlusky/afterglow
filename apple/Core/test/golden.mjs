// GlowCore's tests – the judge: the page's engine (ipad/dist/engine.wasm, as the iPad apps play it) plays the scripts,
// and what it makes is what the native engine must make, to the last bit.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
//   node apple/Core/test/golden.mjs            every script of golden/: checks its golden/<name>.expect
//   node apple/Core/test/golden.mjs --write    writes them (after the engine's sound changed on purpose)
//   node apple/Core/test/golden.mjs <script>   one script: prints its lines
// A line is a checkpoint: its name, a hash of every frame so far (left and right in turn, each float's 32 bits), and
// the RMS and the peak since the checkpoint before, in millionths. scripts.mjs says what a script is.
import fs from 'node:fs';
import { Heap, slotLoad } from '../../../ipad/core/engine.js';
import { made, unhex } from './made.mjs';
const here = new URL('.', import.meta.url).pathname;
const wasm = fs.readFileSync(here + '../../../ipad/dist/engine.wasm');

export function play(text, block = 128) {
  const E = new WebAssembly.Instance(new WebAssembly.Module(wasm), {}).exports;
  let h1 = 2166136261 >>> 0, h2 = 0x12345678 >>> 0, ss = 0, pk = 0, n = 0;
  const f32 = new Float32Array(1), u32 = new Uint32Array(f32.buffer), out = [];
  const heap = new Heap(E), mem = [];                // a person's sounds in the engine's memory, as a page puts them
  for (const line of text.split('\n')) {
    const op = line[0], t = line.slice(1).trim().split(/\s+/);
    if (op === 'i') E.g_init(+t[0]);
    else if (op === 's') { u32[0] = parseInt(t[2], 16); E.g_set(+t[0], +t[1], f32[0]); }
    else if (op === 'e') E.g_post(+t[0], +t[1], +t[2]);
    else if (op === 'm') E.g_midi(+t[0], +t[1], +t[2]);
    else if (op === 'p') E.g_midi_pad(+t[0], +t[1], +t[2]);
    else if (op === 'z') {                           // a made-up sound into a slot (scripts.mjs says how a line reads)
      const slot = +t[0], nz = +t[1];
      if (!nz) { E.g_pcm_clear(slot); for (const [a, k] of mem[slot] || []) heap.release(a, k); mem[slot] = []; continue; }
      const ns = +t[2], pcm = [];
      for (let k = 0; k < ns; k++) {
        const [frames, rate, ls, le, ch, period, decay, seed] = t.slice(5 + 8 * k, 13 + 8 * k).map(Number);
        pcm.push({ data: made(frames, ch, period, decay, seed), frames, rate, ls, le, ch });
      }
      if (!slotLoad(E, heap, mem, { slot, sound: unhex(t[3]).buffer, zones: unhex(t[4]).buffer, nz, pcm })) throw new Error(`slot ${slot}: the engine refused the sound`);
    } else if (op === 'r') {
      for (let left = +t[0]; left > 0; left -= block) {
        const lp = E.g_render(block), rp = E.g_out_r();
        const L = new Float32Array(E.memory.buffer, lp, block), R = new Float32Array(E.memory.buffer, rp, block);
        const LU = new Uint32Array(E.memory.buffer, lp, block), RU = new Uint32Array(E.memory.buffer, rp, block);
        for (let i = 0; i < block; i++) {
          for (const w of [LU[i], RU[i]]) { h1 = Math.imul(h1 ^ w, 16777619) >>> 0; h2 = Math.imul(((h2 << 5) | (h2 >>> 27)) ^ w, 0x85EBCA6B) >>> 0; }
          const a = L[i], b = R[i];
          ss += a * a; ss += b * b; n += 2;
          const aa = Math.abs(a), ab = Math.abs(b); if (aa > pk) pk = aa; if (ab > pk) pk = ab;
        }
      }
    } else if (op === 'c') {
      const rms = Math.floor(Math.sqrt(n ? ss / n : 0) * 1e6), peak = Math.floor(pk * 1e6);
      out.push(`${t[0]} ${h1.toString(16).padStart(8, '0')}${h2.toString(16).padStart(8, '0')} rms=${rms} peak=${peak}`);
      if (rms < +(t[1] || 0)) throw new Error(`${t[0]}: too quiet (${rms} < ${t[1]}): the script proves nothing there`);
      ss = 0; pk = 0; n = 0;
    }
  }
  return out.join('\n') + '\n';
}

const arg = process.argv[2];
if (arg && arg !== '--write') process.stdout.write(play(fs.readFileSync(arg, 'utf8')));
else {
  let bad = 0;
  for (const f of fs.readdirSync(here + 'golden').filter((x) => x.endsWith('.txt')).sort()) {
    const got = play(fs.readFileSync(here + 'golden/' + f, 'utf8')), ex = here + 'golden/' + f.replace(/\.txt$/, '.expect');
    if (arg === '--write') { fs.writeFileSync(ex, got); console.log(`wrote ${f.replace(/\.txt$/, '.expect')} (${got.split('\n').length - 1} checkpoints)`); continue; }
    const want = fs.existsSync(ex) ? fs.readFileSync(ex, 'utf8') : '';
    if (got === want) console.log(`ok   ${f}: the page's engine makes golden/${f.replace(/\.txt$/, '.expect')} (${got.split('\n').length - 1} checkpoints)`);
    else { bad++; console.log(`FAIL ${f}: the page's engine no longer makes its .expect (node apple/Core/test/golden.mjs --write, if the sound changed on purpose)`); }
  }
  process.exit(bad ? 1 : 0);
}
