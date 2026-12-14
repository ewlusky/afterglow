// BOUNCE in AFTERGLOW for iPad and ATELIER, in headless Chromium: tap to start, a pad played, tap to stop, tap to save.
// The file is a 16-bit stereo WAV at the page's own rate, as long as it ran, with the pad in it (only dither before).
// Run from the repo, with the built page served:
//   python3 -m http.server -d ipad/dist 8099 & node ipad/test/bounce.mjs        (FALLBACK=1: without AudioWorklet)
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
import { createRequire } from 'module';
import fs from 'fs';
const { chromium } = createRequire(import.meta.url)('playwright');
const BASE = process.env.BASE || 'http://127.0.0.1:8099/';
let fails = 0; const ok = (c, m) => { console.log((c ? 'ok   ' : 'FAIL ') + m); if (!c) fails++; };

const browser = await chromium.launch({ args: ['--autoplay-policy=no-user-gesture-required'] });
for (const app of ['afterglow', 'atelier']) {
  const ctx = await browser.newContext({ viewport: { width: 1366, height: 1024 }, hasTouch: true, acceptDownloads: true });
  if (process.env.FALLBACK) await ctx.addInitScript(() => { delete window.AudioWorkletNode; });
  const page = await ctx.newPage();
  const errors = [];
  page.on('pageerror', (e) => errors.push(String(e)));
  page.on('console', (m) => { if (m.type() === 'error') errors.push(m.text()); });
  const wait = (ms) => page.waitForTimeout(ms);
  await page.goto(BASE + app + '/');
  await page.waitForFunction(() => (window.__afterglow || window.__atelier) && (window.__afterglow || window.__atelier).eng);
  await page.click('#go');
  await page.waitForFunction(() => (window.__afterglow || window.__atelier).eng.running, null, { timeout: 10000 });
  await wait(300);
  const rate = await page.evaluate(() => (window.__afterglow || window.__atelier).eng.ctx.sampleRate);
  const mode = await page.evaluate(() => (window.__afterglow || window.__atelier).eng.mode);

  ok(await page.textContent('#bounce') === 'BOUNCE', `${app}: BOUNCE waits`);
  await page.click('#bounce');
  await wait(600);
  ok(/^■ 0:0\d/.test(await page.textContent('#bounce')), `it runs: ${await page.textContent('#bounce')}`);
  // a pad, held most of a second (the grid's bottom left: the root)
  const grid = await page.locator('#grid').boundingBox(), G = await page.evaluate(() => (window.__afterglow || window.__atelier).surface.G);
  const x = grid.x + G.x + 0.5 * G.cell, y = grid.y + G.y + G.side - 0.5 * G.cell;
  const cdp = await ctx.newCDPSession(page);
  await cdp.send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x, y, radiusX: 12, radiusY: 12, id: 1 }] });
  await wait(800);
  await cdp.send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] });
  await wait(1200);
  await page.click('#bounce');
  await page.waitForFunction(() => /^SAVE/.test(document.getElementById('bounce').textContent), null, { timeout: 5000 });
  const label = await page.textContent('#bounce');
  ok(/^SAVE 0:0[2-4]$/.test(label), `stopped: ${label}`);
  const [dl] = await Promise.all([page.waitForEvent('download'), page.click('#bounce')]);
  const name = dl.suggestedFilename(), path = `/tmp/bounce-${app}.wav`;
  await dl.saveAs(path);
  ok(new RegExp('^' + app.toUpperCase() + ' \\d{4}-\\d\\d-\\d\\d \\d{4}\\.wav$').test(name), `saved as "${name}"`);
  await wait(100);
  ok(await page.textContent('#bounce') === 'BOUNCE', 'and BOUNCE is ready again');

  const b = fs.readFileSync(path), dv = new DataView(b.buffer, b.byteOffset, b.byteLength);
  const tag = (o) => b.toString('latin1', o, o + 4);
  ok(tag(0) === 'RIFF' && tag(8) === 'WAVE' && tag(12) === 'fmt ' && tag(36) === 'data', 'a WAV file');
  ok(dv.getUint16(20, true) === 1 && dv.getUint16(22, true) === 2 && dv.getUint16(34, true) === 16 && dv.getUint32(24, true) === rate,
    `16-bit stereo PCM at the page's rate (${dv.getUint32(24, true)} Hz, ${mode})`);
  const frames = dv.getUint32(40, true) / 4, secs = frames / rate;
  ok(dv.getUint32(4, true) === 36 + frames * 4 && b.length === 44 + frames * 4 && secs > 2.2 && secs < 4.5, `as long as it ran: ${secs.toFixed(2)} s`);
  let peak = 0, early = 0;
  for (let i = 0; i < frames; i++) {
    const l = Math.abs(dv.getInt16(44 + i * 4, true)), r = Math.abs(dv.getInt16(46 + i * 4, true));
    peak = Math.max(peak, l, r); if (i < rate * 0.4) early = Math.max(early, l, r);
  }
  ok(peak > 2000, `the pad is in it (peak ${(peak / 327.67).toFixed(0)} %)`);
  ok(early < 40, `and only dither before it (${early})`);
  ok(!errors.length, 'no errors on the page' + (errors.length ? ': ' + errors.join(' | ') : ''));
  await ctx.close();
}
await browser.close();
console.log(fails ? `\n${fails} FAILED` : '\nevery BOUNCE check passed');
process.exit(fails ? 1 : 0);
