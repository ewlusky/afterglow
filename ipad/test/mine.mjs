// ATELIER's MY SOUNDS in headless Chromium (or WebKit: BROWSER=webkit), with made-up packs (fixtures.mjs): zips added as from the Files app, the
// report, packs and sounds in the browser, a NOISE-style keys sound; in DRUMS (MY KITS) a rendered kit and a NOISE-style
// kit played on the screen, a part of one put on the other, both back after a reload, packs removed (the drums let go
// of their kits and parts). Run from the repo, with the built page served:
//   python3 -m http.server -d ipad/dist 8099 & node ipad/test/mine.mjs        (FALLBACK=1: without AudioWorklet;
//   NOFLAC=1: a browser that refuses FLAC; NOFLAC=empty: one that hands back an empty sound for it, as WebKit can)
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
import fs from 'fs';
import os from 'os';
import path from 'path';
import { makeFixtures } from './fixtures.mjs';
import { launch, context, toucher, NAME } from './browser.mjs';
const URL = process.env.URL || 'http://127.0.0.1:8099/atelier/';
const OUT = process.env.OUT || '/tmp/atelier-shots';
fs.mkdirSync(OUT, { recursive: true });
const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'atelier-packs-'));
const zips = Object.entries(makeFixtures()).map(([n, b]) => { const p = path.join(dir, n); fs.writeFileSync(p, b); return p; });
let fails = 0; const ok = (c, m) => { console.log((c ? 'ok   ' : 'FAIL ') + m); if (!c) fails++; };
const tag = (process.env.FALLBACK ? '-fallback' : '') + (process.env.NOFLAC ? '-noflac' : '');

const browser = await launch();
const ctx = await context(browser);
const page = await ctx.newPage();
if (process.env.FALLBACK) await ctx.addInitScript(() => { delete window.AudioWorkletNode; });
if (process.env.NOFLAC) await ctx.addInitScript((empty) => {   // a browser that refuses FLAC, or (NOFLAC=empty) hands back
  const orig = OfflineAudioContext.prototype.decodeAudioData;        // next to nothing for it as WebKit does for some:
  OfflineAudioContext.prototype.decodeAudioData = function (buf, res, rej) {   // flac.js decodes
    const b = new Uint8Array(buf, 0, 4);
    if (b[0] === 0x66 && b[1] === 0x4c && b[2] === 0x61 && b[3] === 0x43) {
      if (empty) { const ab = this.createBuffer(1, 1, this.sampleRate); if (res) res(ab); return Promise.resolve(ab); }
      const e = new DOMException('Unable to decode audio data', 'EncodingError'); if (rej) rej(e); return Promise.reject(e);
    }
    return orig.call(this, buf, res, rej);
  };
}, process.env.NOFLAC === 'empty');
const errors = [];
page.on('pageerror', (e) => errors.push(String(e)));
page.on('console', (m) => { if (m.type() === 'error') errors.push(m.text()); });
const wait = (ms) => page.waitForTimeout(ms);
async function start() {
  await page.waitForFunction(() => window.__atelier && window.__atelier.eng);
  await page.click('#go');
  await page.waitForFunction(() => window.__atelier.eng.running, null, { timeout: 10000 });
  await page.evaluate(() => { window.__snap = null; window.__atelier.eng.onSnap((s) => (window.__snap = Array.from(s))); });
  await page.waitForFunction(() => window.__snap);
}
const touch = await toucher(ctx, page);
async function play(c, r, ms = 250) {               // a finger on cell (c, r) of the grid: -> { voices, peak, notes }
  const grid = await page.locator('#grid').boundingBox(), G = await page.evaluate(() => window.__atelier.surface.G);
  const x = grid.x + G.x + (c + 0.5) * G.cell, y = grid.y + G.y + G.side - (r + 0.5) * G.cell;
  await touch('touchStart', [{ x, y, radiusX: 12, radiusY: 12, id: 1 }]);
  let peak = 0, voices = 0; const notes = new Set();
  for (let t = 0; t < ms; t += 25) {
    await wait(25);
    const s = await page.evaluate(() => window.__snap);
    peak = Math.max(peak, s[0]); voices = Math.max(voices, s[1]);
    for (let i = 0; i < 24; i++) if (s[16 + i * 8] >= 0) notes.add(s[16 + i * 8 + 1]);
  }
  await touch('touchEnd', []); await wait(300);
  return { voices, peak, notes: [...notes] };
}
async function hold(c, r, ms) {                      // a finger held on cell (c, r): -> { notes, voices } at the end
  const grid = await page.locator('#grid').boundingBox(), G = await page.evaluate(() => window.__atelier.surface.G);
  const x = grid.x + G.x + (c + 0.5) * G.cell, y = grid.y + G.y + G.side - (r + 0.5) * G.cell;
  await touch('touchStart', [{ x, y, radiusX: 12, radiusY: 12, id: 2 }]); await wait(ms);
  const s = await page.evaluate(() => window.__snap), notes = [];
  for (let i = 0; i < 24; i++) if (s[16 + i * 8] >= 0) notes.push(s[16 + i * 8 + 1]);
  await touch('touchEnd', []); await wait(400);
  return { notes, voices: s[1], peak: s[0] };
}
const items = () => page.$$eval('#list .item .t', (e) => e.map((x) => x.textContent));
const chips = () => page.$$eval('#packs button', (e) => e.map((x) => x.textContent));
async function pick(name) {                           // a sound of one's own, from the browser: until it is in the engine
  await page.locator('#list .item', { has: page.locator('.t', { hasText: new RegExp(`^${name}$`) }) }).click();
  await page.waitForFunction((n) => window.__atelier.cur && window.__atelier.cur.name === n, name, { timeout: 15000 });
}

await page.goto(URL);
await start();
await page.click('#soundBtn');
await page.locator('.cats button', { hasText: 'MY SOUNDS' }).click();
ok(await page.isVisible('#addSounds') && /Your own sounds/.test(await page.textContent('#list')), 'MY SOUNDS, empty: ADD SOUNDS and what to add');
await page.screenshot({ path: `${OUT}/mine-empty${tag}.png` });

// four zips at once, as picked in the Files app
await page.setInputFiles('#addFiles', zips);
await page.waitForFunction(() => document.getElementById('importing').classList.contains('hidden') && !document.getElementById('note').classList.contains('hidden'), null, { timeout: 30000 });
const report = await page.textContent('#note');
ok(/Test Pack: 2 sounds \(4 left out/.test(report) && /Test Kits: 2 sounds \(1 left out/.test(report) && /Loose Sfz: 1 sound \(1 left out/.test(report)
  && /Nothing\.zip: no NOISE pack/.test(report), 'the report: each pack\'s sounds, what was left out and why, a zip with nothing in it');
console.log('      ' + report.replace(/\n/g, '\n      '));
ok((await chips()).join('|') === 'ALL|Loose Sfz (1)|Test Pack (1)', `the Player's pack chips (its sounds; the kits are in DRUMS): ${(await chips()).join(', ')}`);
await page.screenshot({ path: `${OUT}/mine-added${tag}.png` });
await page.click('#note');

// the NOISE-style keys sound
await page.locator('#packs button', { hasText: 'Test Pack' }).click();
ok((await items()).join('|') === 'Sine Keys', `Test Pack's sounds in the Player: ${(await items()).join(', ')}`);
await pick('Sine Keys');
ok(await page.textContent('#soundCat') === 'Test Pack · KEYS' && await page.textContent('#soundName') === 'Sine Keys', 'Sine Keys is the sound (its pack and kind shown)');
const id = await page.evaluate(() => window.__atelier.eng.soundIdOf('Test Pack/Sine Keys'));
ok(id >= 31, `it plays from slot ${id - 31}`);
const dec = await page.evaluate(() => ({ ...window.__atelier.decodes }));
ok(dec.flac + dec.browser === 3 && (process.env.NOFLAC ? dec.flac === 1 : NAME === 'webkit' || dec.flac === 0),
  `its three files decoded (${dec.browser} by the browser, ${dec.flac} FLAC by ATELIER's own decoder)`);
await page.click('#bclose');
let p = await play(2, 2, 400);
ok(p.voices >= 1 && p.peak > 0.02 && p.peak < 1, `a finger plays it (peak ${p.peak.toFixed(3)}, made as loud as the built-in sounds)`);
await page.screenshot({ path: `${OUT}/mine-keys${tag}.png` });
await page.click('#octDown');
const h = await hold(0, 0, 1800);
ok(h.voices >= 1 && h.notes.length && h.notes[0] < 60 && h.peak > 0.01, `held 1.8 s on its 1 s low sample (note ${h.notes[0]}): its loop holds (peak ${h.peak.toFixed(3)})`);
await page.click('#octUp');

// DRUMS: one's own kits are in MY KITS
const KEY_R = 'Test Kits/Test Rendered', KEY_K = 'Test Pack/Test Kit';
async function pickKit(name, key) {                   // a kit of one's own, from the kit browser: until the drums play it
  await page.locator('#list .item', { has: page.locator('.t', { hasText: new RegExp(`^${name}$`) }) }).click();
  await page.waitForFunction((k) => window.__atelier.st.drums.kit.lib === k && window.__atelier.eng.soundIdOf(k) >= 0
    && document.getElementById('soundName').textContent === k.split('/')[1], key, { timeout: 15000 });
}
await page.click('#inst [data-inst=drums]');
await page.click('#soundBtn');
await page.locator('#cats button', { hasText: 'MY KITS' }).click();
ok((await chips()).join('|') === 'ALL|Test Kits (2)|Test Pack (1)', `MY KITS: the packs with kits (${(await chips()).join(', ')})`);
await page.locator('#packs button', { hasText: 'Test Kits' }).click();
ok((await items()).join('|') === 'Other Kit|Test Rendered', `Test Kits' kits: ${(await items()).join(', ')}`);
await pickKit('Test Rendered', KEY_R);
await page.click('#bclose');
ok(await page.evaluate(() => window.__atelier.surface.G.n) === 4, 'a rendered kit plays on the 4 x 4');
p = await play(3, 3);
ok(p.notes.includes(51) && p.peak > 0.02, `its top right pad (${p.notes.join(',')}, peak ${p.peak.toFixed(3)})`);
// the NOISE-style kit: its pads
await page.click('#soundBtn');
await page.locator('#packs button', { hasText: 'Test Pack' }).click();
await pickKit('Test Kit', KEY_K);
await page.click('#bclose');
p = await play(0, 0); const q = await play(1, 0);
ok(p.notes.includes(36) && q.notes.includes(37) && p.peak > 0.02, `Test Kit's pads: kick ${p.notes.join(',')} (peak ${p.peak.toFixed(3)}), snare ${q.notes.join(',')}`);
ok(await page.textContent('#pName') === 'SNARE' && /^SNARE · Test Kit · PAD 2$/.test(await page.textContent('#pFrom')), `its pad's kind from its name (${await page.textContent('#pName')}: ${await page.textContent('#pFrom')})`);
await page.screenshot({ path: `${OUT}/mine-kit${tag}.png` });
// the rendered kit's kick on Test Kit's pad 1, from the parts browser
await play(0, 0);
await page.click('#pBrowse');
const kicks = await page.$$eval('#plist .item', (e) => e.map((x) => x.querySelector('.t').textContent + ' / ' + x.querySelector('.m').textContent));
ok(kicks.filter((x) => /Test Kit · Test Pack/.test(x)).length === 1 && kicks.some((x) => /Test Rendered · Test Kits · PAD 15/.test(x)),
  `PARTS: the kicks, one of a drum on four pads, two of one name told apart (${kicks.join('; ')})`);
await page.locator('#plist .item', { has: page.locator('.m', { hasText: /^Test Rendered · Test Kits · PAD 1$/ }) }).click();
await page.waitForFunction((k) => { const s = window.__atelier.st.drums.parts[0].src; return s && s.kit.lib === k; }, KEY_R, { timeout: 15000 });
await page.screenshot({ path: `${OUT}/mine-parts${tag}.png` });
await page.click('#pclose');
p = await play(0, 0);
ok(p.notes.includes(36) && p.peak > 0.02 && /FROM Test Rendered/.test(await page.textContent('#pFrom')), `pad 1 plays the rendered kit's kick (${await page.textContent('#pFrom')}, peak ${p.peak.toFixed(3)})`);
// a reload: both are back, from the storage
await page.reload();
await start();
await page.waitForFunction((a) => window.__atelier.drums.ready && window.__atelier.st.drums.kit.lib === a[0] && window.__atelier.eng.soundIdOf(a[0]) >= 0
  && window.__atelier.eng.soundIdOf(a[1]) >= 0, [KEY_K, KEY_R], { timeout: 15000 });
ok(await page.evaluate(() => window.__atelier.st.inst) === 'drums' && await page.textContent('#soundName') === 'Test Kit', 'reloaded: DRUMS with Test Kit, kept on this device');
p = await play(0, 0); const f0 = await page.textContent('#pFrom'), q2 = await play(1, 0);
ok(p.notes.includes(36) && p.peak > 0.02 && q2.peak > 0.02 && /FROM Test Rendered/.test(f0),
  `pad 1 (the rendered kit's kick, peak ${p.peak.toFixed(3)}) and pad 2 (Test Kit's snare, peak ${q2.peak.toFixed(3)}) play`);

// remove a pack (two taps): the part from it goes back to the kit's own
await page.click('#soundBtn');
await page.locator('#packs button', { hasText: 'Test Kits' }).click();
await page.click('#removePack');
ok(/TAP AGAIN/.test(await page.textContent('#removePack')), 'REMOVE asks for a second tap');
await page.click('#removePack');
await page.waitForFunction(() => ![...document.querySelectorAll('#packs button')].some((b) => /Test Kits/.test(b.textContent)));
ok((await chips()).join('|') === 'ALL|Test Pack (1)', 'Test Kits removed');
ok(await page.evaluate(() => window.__atelier.st.drums.parts[0].src === null && window.__atelier.st.drums.kit.lib === 'Test Pack/Test Kit'), "pad 1 had its kick: Test Kit's own is back on it");
ok(await page.evaluate(async () => (await window.__atelier.lib.sounds()).every((s) => s.pack !== 'Test Kits')), 'its sounds and files are gone from the storage');
// and the pack of the kit itself: GLOW 808 plays
await page.locator('#packs button', { hasText: 'Test Pack' }).click();
await page.click('#removePack'); await page.click('#removePack');
await page.waitForFunction(() => window.__atelier.st.drums.kit.lib == null);
ok(await page.evaluate(() => window.__atelier.st.drums.kit.id === 28 && window.__atelier.st.lib === null) && await page.textContent('#soundName') === 'GLOW 808',
  "Test Pack removed: its kit was the drums': GLOW 808 instead (and the Player's Sine Keys: a built-in sound)");
await page.screenshot({ path: `${OUT}/mine-browser${tag}.png` });
await page.setViewportSize({ width: 1133, height: 744 }); await wait(300);
await page.screenshot({ path: `${OUT}/mine-browser-mini${tag}.png` });
ok(errors.length === 0, 'no page errors' + (errors.length ? ': ' + errors.join(' | ') : ''));
await browser.close();
fs.rmSync(dir, { recursive: true, force: true });
console.log(fails ? `${fails} FAILED` : 'all passed');
process.exit(fails ? 1 : 0);
