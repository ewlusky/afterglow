// The iPad apps' decoding (library.js decodeAudio: the browser's own decoder at the file's own rate, nothing
// resampled; a FLAC it refuses goes to flac.js) against made-up files: FLACs ffmpeg made (test/flac/), FLACs and WAVs
// written here, every file's length, rate, channels and every sample; and a loop that ends at the file's end kept.
// WebKit (Safari's engine) is the one that matters: BROWSER=webkit. Run from the repo, with the built page served:
//   python3 -m http.server -d ipad/dist 8099 & node ipad/test/decode.mjs
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
import fs from 'fs';
import { launch, context, NAME } from './browser.mjs';
import { FLAC_CASES, flacSignal, flac, wav, sine } from './fixtures.mjs';
const here = new URL('.', import.meta.url).pathname;
const BASE = process.env.BASE || 'http://127.0.0.1:8099/';
let fails = 0; const ok = (c, m) => { console.log((c ? 'ok   ' : 'FAIL ') + m); if (!c) fails++; };

const files = [];                                  // [name, bytes, rate, channels, bits, samples (interleaved integers)]
for (const c of FLAC_CASES) files.push([`${c.name}.flac (ffmpeg)`, fs.readFileSync(`${here}flac/${c.name}.flac`), c.rate, c.ch, c.bits, flacSignal(c)]);
for (const [f, rate, secs, right] of [[130.81, 44100, 1.0, null], [440, 48000, 0.5, 660], [220, 22050, 0.3, null]]) {
  const a = sine(f, rate, secs, 0.5, right), d = Int32Array.from(a.data);
  files.push([`sine ${rate} Hz ${a.ch} ch.flac (written here)`, flac(a), rate, a.ch, 16, d]);
  files.push([`sine ${rate} Hz ${a.ch} ch.wav`, wav(a), rate, a.ch, 16, d]);
}
const b64 = (b) => Buffer.from(b.buffer ? new Uint8Array(b.buffer, b.byteOffset, b.byteLength) : b).toString('base64');

const browser = await launch();
const ctx = await context(browser);
const page = await ctx.newPage();
const errors = [];
page.on('pageerror', (e) => errors.push(String(e)));
await page.goto(BASE + 'afterglow/');
const got = await page.evaluate(async (list) => {
  const lib = await import('./library.js');
  const un = (t) => Uint8Array.from(atob(t), (c) => c.charCodeAt(0));
  const out = [];
  for (const [name, file, want, bits] of list) {
    const w = new Int32Array(un(want).buffer), before = { ...lib.decodes }, r = { name };
    try {
      const ab = await lib.decodeAudio(un(file).buffer), full = Math.pow(2, bits - 1), ch = ab.numberOfChannels;
      r.len = ab.length; r.rate = ab.sampleRate; r.ch = ch;
      r.by = lib.decodes.flac > before.flac ? 'flac.js' : 'the browser';
      let bad = 0, worst = 0;
      const n = Math.min(ab.length, w.length / ch);
      for (let k = 0; k < ch; k++) {
        const x = ab.getChannelData(k);
        for (let i = 0; i < n; i++) { const e = Math.abs(Math.round(x[i] * full) - w[i * ch + k]); if (e > 1) bad++; if (e > worst) worst = e; }
      }
      r.bad = bad; r.worst = worst;
      const L = lib.cut(ab, { off: 0, ls: Math.round(ab.length / 10), le: w.length / ch }, false);   // a loop to the file's end
      r.loop = L.le > L.ls ? [L.ls, L.le] : null;
    } catch (e) { r.err = String(e && e.message || e); }
    out.push(r);
  }
  return out;
}, files.map(([n, b, , , bits, d]) => [n, b64(b), b64(d), bits]));
console.log(`      (${NAME})`);
for (let i = 0; i < files.length; i++) {
  const [name, , rate, ch, , d] = files[i], r = got[i], frames = d.length / ch;
  ok(!r.err && r.len === frames && r.rate === rate && r.ch === ch && r.bad === 0,
    r.err ? `${name}: ${r.err}` : `${name}: ${r.len} of ${frames} frames, ${r.rate} Hz, ${r.ch} ch, by ${r.by}; samples off by more than 1: ${r.bad} (worst ${r.worst})`);
  if (!r.err && name.startsWith('sine 44100')) ok(r.loop && r.loop[1] === frames, `  a loop to its end is kept (${r.loop ? r.loop.join('..') : 'dropped'})`);
}
ok(!errors.length, 'no errors on the page' + (errors.length ? ': ' + errors.join(' | ') : ''));
await browser.close();
console.log(fails ? `\n${fails} FAILED` : '\nevery decoding check passed');
process.exit(fails ? 1 : 0);
