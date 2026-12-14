// How a browser times the iPad pages, as numbers (no checks): its timers and frames, the snapshots coming back from
// the engine, and a finger: from landing to the page sending its note (the surface waits STRIKE_WAIT to see how wide
// it lands) and to the engine playing it. Run from the repo, with the built page served:
//   python3 -m http.server -d ipad/dist 8099 & BROWSER=webkit node ipad/test/probe.mjs        (CI prints it on a Mac)
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
import { launch, context, toucher, NAME } from './browser.mjs';
const BASE = process.env.BASE || 'http://127.0.0.1:8099/';
const st = (a) => { const s = a.filter((x) => x >= 0).sort((x, y) => x - y); return s.length ? `median ${s[s.length >> 1].toFixed(1)}, max ${s[s.length - 1].toFixed(1)} ms (${s.length})` : 'none'; };

const browser = await launch();
const ctx = await context(browser);
const page = await ctx.newPage();
page.on('pageerror', (e) => console.log('page error: ' + e));
await page.goto(BASE + 'atelier/');
await page.waitForFunction(() => window.__atelier && window.__atelier.eng);
await page.click('#go');
await page.waitForFunction(() => window.__atelier.eng.running, null, { timeout: 10000 });
const env = await page.evaluate(async () => {
  const tm = [];
  for (let i = 0; i < 12; i++) tm.push(await new Promise((r) => { const t = performance.now(); setTimeout(() => r(performance.now() - t), 20); }));
  const fr = await new Promise((r) => { const a = []; let last = 0; const f = (t) => { if (last) a.push(t - last); last = t; if (a.length < 40) requestAnimationFrame(f); else r(a); }; requestAnimationFrame(f); setTimeout(() => r(a), 3000); });
  const sn = await new Promise((r) => { const a = []; let last = 0; window.__atelier.eng.onSnap(() => { const t = performance.now(); if (last && a.length < 90) a.push(t - last); last = t; if (a.length === 90) r(a); }); setTimeout(() => r(a), 5000); });
  const c = window.__atelier.eng.ctx;
  return { ua: navigator.userAgent, vis: document.visibilityState, focus: document.hasFocus(), touch: 'ontouchstart' in window,
    tm, fr, sn, base: c.baseLatency, out: c.outputLatency, rate: c.sampleRate, mode: window.__atelier.eng.mode };
});
console.log(`${NAME}: ${env.ua}`);
console.log(`page ${env.vis}, focus ${env.focus}, touch events ${env.touch}; sound ${env.mode} at ${env.rate} Hz, base latency ${env.base}, output ${env.out}`);
console.log(`setTimeout(20): ${st(env.tm)}`);
console.log(`frames: ${st(env.fr)}`);
console.log(`snapshots from the engine: ${st(env.sn)}`);

const touch = await toucher(ctx, page);
// while fingers play: the page's own stalls (a 5 ms interval's gaps), the engine's (gaps between its snapshots), and
// per finger: its note sent, and the engine holding it (the snapshot's fingers)
await page.evaluate(() => {
  const W = window; W.__mon = { main: [], snap: [], t0: performance.now() };
  let lastI = performance.now(), lastS = 0;
  setInterval(() => { const t = performance.now(); if (t - lastI > 50) W.__mon.main.push([Math.round(lastI - W.__mon.t0), Math.round(t - lastI)]); lastI = t; }, 5);
  window.__snap = null;
  window.__atelier.eng.onSnap((s) => {
    const t = performance.now();
    if (lastS && t - lastS > 80) W.__mon.snap.push([Math.round(lastS - W.__mon.t0), Math.round(t - lastS)]);
    lastS = t; window.__snap = Array.from(s);
    if (s[3] >= 1 && W.__t0 && !W.__tv) W.__tv = t - W.__t0;
  });
  const S = window.__atelier.surface, d = S.draw.bind(S), b = S.start.bind(S);   // what takes long: a frame's drawing,
  W.__mon.long = [];                                                          // a finger's landing
  S.draw = () => { const t = performance.now(); d(); const dt = performance.now() - t; if (dt > 30) W.__mon.long.push(`drawing ${Math.round(dt)} ms at ${Math.round(t - W.__mon.t0)} (trails ${S.trails.length}, fingers ${S.voices.size})`); };
  S.start = (...a) => { const t = performance.now(); b(...a); const dt = performance.now() - t; if (dt > 30) W.__mon.long.push(`a landing ${Math.round(dt)} ms at ${Math.round(t - W.__mon.t0)}`); };
  const o = window.__atelier.surface.o, em = o.emit;
  o.emit = (a, b, c) => { if ((a & 0xf0) === 0x90 && W.__t0 && !W.__ton) W.__ton = performance.now() - W.__t0; em(a, b, c); };
});
const grid = await page.locator('#grid').boundingBox(), G = await page.evaluate(() => window.__atelier.surface.G);
const ton = [], tv = [], at = [];
for (let k = 0; k < 16; k++) {
  const x = grid.x + G.x + (k % 5 + 0.5) * G.cell, y = grid.y + G.y + G.side - 2.5 * G.cell;
  at.push(await page.evaluate(() => { window.__ton = 0; window.__tv = 0; window.__t0 = performance.now(); return Math.round(window.__t0 - window.__mon.t0); }));
  await touch('touchStart', [{ x, y, radiusX: 12, radiusY: 12, id: 50 + k }]);
  await page.waitForTimeout(800);
  const r = await page.evaluate(() => [window.__ton || -1, window.__tv || -1]);
  ton.push(r[0]); tv.push(r[1]);
  await touch('touchEnd', []); await page.waitForTimeout(300);
}
console.log(`a finger to its note sent: ${st(ton)}; to the engine holding it: ${st(tv)}`);
console.log(`  fingers at [${at.join(' ')}] ms: sent [${ton.map((x) => x.toFixed(0)).join(' ')}], held [${tv.map((x) => x.toFixed(0)).join(' ')}]`);
const mon = await page.evaluate(() => window.__mon);
console.log(`  the page stalled (> 50 ms) ${mon.main.length} times: ${mon.main.map(([a, d]) => `${d} ms at ${a}`).join(', ') || 'never'}`);
console.log(`  the engine's snapshots stalled (> 80 ms) ${mon.snap.length} times: ${mon.snap.map(([a, d]) => `${d} ms at ${a}`).join(', ') || 'never'}`);
console.log(`  long work: ${mon.long.join('; ') || 'none'}`);
const rt = await page.evaluate(async () => {   // a message to the engine and its answer (keepSave: nothing to keep here)
  const e = window.__atelier.eng, a = [];
  for (let i = 0; i < 40; i++) { const t = performance.now(); await e.keepSave(); a.push(performance.now() - t); await new Promise((r) => setTimeout(r, 25)); }
  return a;
});
console.log(`a message to the engine and back: ${st(rt)} [${rt.map((x) => x.toFixed(0)).join(' ')}]`);
await browser.close();
