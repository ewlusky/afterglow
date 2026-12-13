// The iPad apps' own FLAC decoder (core/flac.js, the fallback for a browser that refuses FLAC) under Node: every
// sample of files ffmpeg made from made-up signals (test/flac/, fixtures.mjs FLAC_CASES), each kind of subframe and
// stereo, and a damaged file. Run: node ipad/test/flac.mjs
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
import fs from 'fs';
import { decodeFlac, isFlac } from '../core/flac.js';
import { FLAC_CASES, flacSignal, flac, sine } from './fixtures.mjs';
const here = new URL('.', import.meta.url).pathname;
let fails = 0; const ok = (c, m) => { console.log((c ? 'ok   ' : 'FAIL ') + m); if (!c) fails++; };
const seen = {};
let samples = 0, ms = 0;
for (const c of FLAC_CASES) {
  const bytes = new Uint8Array(fs.readFileSync(`${here}flac/${c.name}.flac`)), want = flacSignal(c), st = {};
  const t0 = process.hrtime.bigint(); const a = decodeFlac(bytes, st); ms += Number(process.hrtime.bigint() - t0) / 1e6;
  const n = want.length / c.ch, full = Math.pow(2, c.bits - 1);
  let bad = 0;
  for (let i = 0; i < n; i++) for (let k = 0; k < c.ch; k++) if (Math.round(a.getChannelData(k)[i] * full) !== want[i * c.ch + k]) bad++;
  samples += n * c.ch;
  for (const [k, v] of Object.entries(st)) seen[k] = (seen[k] || 0) + v;
  ok(isFlac(bytes) && a.sampleRate === c.rate && a.numberOfChannels === c.ch && a.length === n && bad === 0,
    `${c.name}: ${n} frames, ${c.ch} ch, ${c.bits} bit, ${a.sampleRate} Hz, every sample right (${Object.entries(st).map(([k, v]) => `${k} ${v}`).join(', ')})`);
}
ok(seen.constant && seen.verbatim !== undefined || seen.constant, 'met CONSTANT subframes (silence)');
ok(seen.fixed && seen.lpc && seen.wasted, `met FIXED and LPC subframes and wasted bits (${seen.fixed}, ${seen.lpc}, ${seen.wasted})`);
ok(seen.indep && seen['left-side'] && seen['side-right'] && seen['mid-side'], 'met all four channel modes');
console.log(`      ${(samples / ms / 1000).toFixed(1)} M samples a second (this machine)`);

// VERBATIM subframes: the tests' own writer (fixtures.mjs flac)
const v = sine(440, 44100, 0.2, 0.5, 660), vb = new Uint8Array(flac(v)), st = {}, a = decodeFlac(vb, st);
let bad = 0; for (let i = 0; i < v.frames; i++) for (let k = 0; k < 2; k++) if (Math.round(a.getChannelData(k)[i] * 32768) !== v.data[i * 2 + k]) bad++;
ok(st.verbatim > 0 && a.length === v.frames && bad === 0, `VERBATIM subframes: ${a.length} frames, every sample right`);

// damaged: a byte changed mid-file (that frame is skipped, the rest decoded), a file cut short
const c0 = FLAC_CASES[1], good = new Uint8Array(fs.readFileSync(`${here}flac/${c0.name}.flac`));
const hurt = good.slice(); hurt[Math.floor(hurt.length / 2)] ^= 0x5a;
const h = decodeFlac(hurt), full = flacSignal(c0).length / 2;
ok(h.length < full && h.length > full * 0.6, `a changed byte: its frame left out, the rest decoded (${h.length} of ${full} frames)`);
const cutShort = decodeFlac(good.subarray(0, Math.floor(good.length * 0.7)));
ok(cutShort.length > 0 && cutShort.length < full, `a file cut short: what is there (${cutShort.length} of ${full} frames)`);
let err = ''; try { decodeFlac(new Uint8Array([1, 2, 3, 4, 5])); } catch (e) { err = e.message; }
ok(err === 'not a FLAC file', 'not a FLAC: said so');
console.log(fails ? `${fails} FAILED` : 'all passed');
process.exit(fails ? 1 : 0);
