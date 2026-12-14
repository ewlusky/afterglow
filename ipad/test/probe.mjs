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
await page.evaluate(() => {
  window.__snap = null; window.__atelier.eng.onSnap((s) => { window.__snap = Array.from(s); if (s[3] >= 1 && window.__t0 && !window.__tv) window.__tv = performance.now() - window.__t0; });
  const o = window.__atelier.surface.o, em = o.emit;
  o.emit = (a, b, c) => { if ((a & 0xf0) === 0x90 && window.__t0 && !window.__ton) window.__ton = performance.now() - window.__t0; em(a, b, c); };
});
const grid = await page.locator('#grid').boundingBox(), G = await page.evaluate(() => window.__atelier.surface.G);
const ton = [], tv = [];
for (let k = 0; k < 8; k++) {
  const x = grid.x + G.x + (k % 5 + 0.5) * G.cell, y = grid.y + G.y + G.side - 2.5 * G.cell;
  await page.evaluate(() => { window.__ton = 0; window.__tv = 0; window.__t0 = performance.now(); });
  await touch('touchStart', [{ x, y, radiusX: 12, radiusY: 12, id: 50 + k }]);
  await page.waitForTimeout(700);
  const r = await page.evaluate(() => [window.__ton || -1, window.__tv || -1]);
  ton.push(r[0]); tv.push(r[1]);
  await touch('touchEnd', []); await page.waitForTimeout(400);
}
console.log(`a finger to its note sent: ${st(ton)}; to the engine playing it: ${st(tv)} [${ton.map((x) => x.toFixed(0)).join(' ')}] [${tv.map((x) => x.toFixed(0)).join(' ')}]`);
await browser.close();
