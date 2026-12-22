// ATELIER smoke test in headless Chromium (or WebKit: BROWSER=webkit): the page starts, the screen plays, chords, the arp and an FX pad work, and
// pictures of each page at iPad sizes. Run from the repo: python3 -m http.server -d ipad/dist 8099 & node ipad/test/smoke.mjs
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
import { launch, context, toucher, NAME } from './browser.mjs';
const URL = process.env.URL || 'http://127.0.0.1:8099/atelier/';
const OUT = process.env.OUT || '/tmp/atelier-shots';
import fs from 'fs'; fs.mkdirSync(OUT, { recursive: true });
let fails = 0; const ok = (c, m) => { console.log((c ? 'ok   ' : 'FAIL ') + m); if (!c) fails++; };
const browser = await launch();
const ctx = await context(browser);
const page = await ctx.newPage();
if (process.env.FALLBACK) await page.addInitScript(() => { delete window.AudioWorkletNode; });
const errors = [];
page.on('pageerror', (e) => errors.push(String(e)));
page.on('console', (m) => { if (m.type() === 'error') errors.push(m.text()); });
await page.goto(URL);
await page.waitForFunction(() => window.__atelier && window.__atelier.eng);
await page.click('#go');
await page.waitForFunction(() => window.__atelier.eng.running, null, { timeout: 10000 });
await page.evaluate(() => { window.__snap = null; window.__atelier.eng.onSnap((s) => (window.__snap = Array.from(s))); });
await page.waitForFunction(() => window.__snap);
ok(true, 'the sound starts (' + await page.evaluate(() => window.__atelier.eng.mode + ' at ' + window.__atelier.eng.ctx.sampleRate) + ' Hz)');
if (process.env.FALLBACK) ok(await page.evaluate(() => window.__atelier.eng.mode) === 'script', 'without AudioWorklet it plays from the page');
const touch = await toucher(ctx, page);
const grid = await page.locator('#grid').boundingBox();
const G = await page.evaluate(() => window.__atelier.surface.G);
const cellXY = (c, r) => [grid.x + G.x + (c + 0.5) * G.cell, grid.y + G.y + G.side - (r + 0.5) * G.cell];
const NV = await page.evaluate(() => window.__atelier.eng.get(90));   // the engine's voices
const snap = () => page.evaluate(() => window.__snap);
const wait = (ms) => page.waitForTimeout(ms);
// one finger on the centre pad (the first one waits up to 1.5 s to sound: WebKit on the CI Mac stalls the whole page
// for ~0.4-0.8 s around it, probe.mjs; the checks after it keep their short times)
let [x, y] = cellXY(2, 2);
await touch('touchStart', [{ x, y, radiusX: 12, radiusY: 12, id: 1 }]);
await page.waitForFunction(() => window.__snap && window.__snap[1] >= 1 && window.__snap[0] > 0.005, null, { timeout: 1500 }).catch(() => {});
await wait(100);
let s = await snap();
ok(s[1] >= 1 && s[0] > 0.005, `a finger plays (voices ${s[1]}, peak ${s[0].toFixed(3)})`);
await touch('touchMove', [{ x: x + G.cell * 0.9, y: y - G.cell * 0.6, radiusX: 16, radiusY: 16, id: 1 }]); await wait(150);
s = await snap();
const v0 = s.slice(16, 24);
ok(Math.abs(v0[2] - v0[1]) > 0.3, `sliding right bends it (note ${v0[1]}, pitch ${v0[2].toFixed(2)})`);
await touch('touchEnd', []); await wait(600);
// two fingers at once
const [ax, ay] = cellXY(0, 0), [bx, by] = cellXY(4, 1);
await touch('touchStart', [{ x: ax, y: ay, radiusX: 10, radiusY: 10, id: 2 }, { x: bx, y: by, radiusX: 10, radiusY: 10, id: 3 }]); await wait(250);
s = await snap(); ok(s[3] === 2, `two fingers held (fingers ${s[3]})`);
await touch('touchEnd', []); await wait(400);
// chords
await page.click('[data-tab=chords]'); await page.click('#chOn');
await touch('touchStart', [{ x, y, radiusX: 12, radiusY: 12, id: 4 }]); await wait(300);
s = await snap(); ok(s[1] >= 3, `Smart Chords: one finger, ${s[1]} voices`);
await page.screenshot({ path: OUT + '/chords-1366.png' });
await touch('touchEnd', []); await wait(500);
// VOICES FOUR and SLIDE: the next chord has four voices, and they come from where the last one stood
await page.selectOption('#chInv', '2');
await page.locator('#chSlide').evaluate((el) => { el.value = 100; el.dispatchEvent(new Event('input', { bubbles: true })); });
await touch('touchStart', [{ x: ax, y: ay, radiusX: 12, radiusY: 12, id: 5 }]); await wait(900); await touch('touchEnd', []);
await touch('touchStart', [{ x: bx, y: by, radiusX: 12, radiusY: 12, id: 6 }]); await wait(120);
const far = (q) => { let n = 0, off = 0; for (let i = 0; i < NV; i++) { const p = 16 + 8 * i; if (q[p] >= 0 && q[p + 5] > 0.001) { n++; off = Math.max(off, Math.abs(q[p + 2] - q[p + 1])); } } return { n, off }; };
const early = far(await snap()); await wait(1300); const late = far(await snap());
ok(early.off > 0.2 && late.off < 0.05 && late.n === 4, `SLIDE and four voices: ${early.off.toFixed(2)} semitones away on the way in, ${late.off.toFixed(2)} at the end, ${late.n} voices`);
await touch('touchEnd', []); await wait(500);
await page.selectOption('#chInv', '1');
await page.locator('#chSlide').evaluate((el) => { el.value = 0; el.dispatchEvent(new Event('input', { bubbles: true })); });
// a degree column plays its chord
const deg = await page.locator('.deg').nth(3).boundingBox();
await page.mouse.move(deg.x + deg.width / 2, deg.y + deg.height * 0.4); await page.mouse.down(); await wait(300);
s = await snap(); ok(s[1] >= 3 && s[7] === 3, `the iv column plays its chord (voices ${s[1]}, degree ${s[7]})`);
await page.mouse.up(); await page.click('#chOn'); await wait(500);
// arp
await page.click('[data-tab=arp]'); await page.click('#arpOn');
const n0 = (await snap())[14];
await touch('touchStart', [{ x, y, radiusX: 12, radiusY: 12, id: 5 }]); await wait(1500);
s = await snap(); ok(s[14] - n0 >= 4, `the arp plays (${s[14] - n0} notes in 1.5 s)`);
await page.screenshot({ path: OUT + '/arp-1366.png' });
await touch('touchEnd', []); await page.click('#arpOn'); await wait(500);
// FX
await page.click('[data-tab=fx]');
const fa = await page.locator('.fxpad .area').first().boundingBox();
await touch('touchStart', [{ x, y, radiusX: 12, radiusY: 12, id: 6 }]);
await page.mouse.move(fa.x + fa.width * 0.3, fa.y + fa.height * 0.4); await page.mouse.down(); await wait(400);
s = await snap(); const fxo = 16 + 24 * 8; ok(s[fxo] > 0.2, `an FX pad engages its effect (level ${s[fxo].toFixed(2)})`);
await page.screenshot({ path: OUT + '/fx-1366.png' });
await page.mouse.up(); await touch('touchEnd', []); await wait(300);
// player page + browser; the kits are in DRUMS (0.3)
await page.click('[data-tab=player]'); await wait(200);
await page.screenshot({ path: OUT + '/player-1366.png' });
await page.click('#soundBtn'); await wait(200); await page.screenshot({ path: OUT + '/browser-1366.png' });
ok(await page.locator('#cats button', { hasText: /^KITS$/ }).count() === 0, "the Player's browser has no kits (they are in DRUMS)");
await page.click('#bclose');
await page.click('#inst [data-inst=drums]'); await wait(300);
const n = await page.evaluate(() => window.__atelier.surface.G.n); ok(n === 4, 'DRUMS: a kit plays on a 4 x 4');
const G2 = await page.evaluate(() => window.__atelier.surface.G);
const kits = [];
for (const [c, r] of [[0, 0], [1, 0], [0, 1], [3, 3]]) {
  const kx = grid.x + G2.x + (c + 0.5) * G2.cell, ky = grid.y + G2.y + G2.side - (r + 0.5) * G2.cell;
  await touch('touchStart', [{ x: kx, y: ky, radiusX: 12, radiusY: 12, id: 7 }]); await wait(120);
  s = await snap(); kits.push(s[16 + 1]); const vs = []; for (let i = 0; i < 24; i++) if (s[16 + i * 8] >= 0) vs.push(s[16 + i * 8 + 1]);
  kits[kits.length - 1] = Math.max(...vs);
  await touch('touchEnd', []); await wait(150);
}
ok(kits[0] === 36 && kits[1] === 37 && kits[2] === 40 && kits[3] === 51, `kit pads play their drums (notes ${kits.join(' ')})`);
await page.screenshot({ path: OUT + '/kit-1366.png' });
// the sound paused (the iPad locked, a call, another app took the sound): the next tap brings it back, no reload
await page.evaluate(() => window.__atelier.eng.ctx.suspend());
await page.waitForFunction(() => window.__atelier.eng.ctx.state !== 'running');
await page.click('#top .brand'); await page.waitForFunction(() => window.__atelier.eng.ctx.state === 'running', null, { timeout: 3000 }).catch(() => {});
ok(await page.evaluate(() => window.__atelier.eng.ctx.state) === 'running', 'paused sound comes back on the next tap');
// other sizes
await page.click('#inst [data-inst=player]'); await wait(100);
for (const [w, h, name] of [[1133, 744, 'mini-landscape'], [1024, 1366, 'pro-portrait']]) {
  await page.setViewportSize({ width: w, height: h }); await wait(300);
  await page.screenshot({ path: `${OUT}/player-${name}.png` });
}
ok(errors.length === 0, 'no page errors' + (errors.length ? ': ' + errors.join(' | ') : ''));
await browser.close();
console.log(fails ? `${fails} FAILED` : 'all passed');
process.exit(fails ? 1 : 0);
