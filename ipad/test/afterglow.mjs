// AFTERGLOW for iPad in headless Chromium (or WebKit: BROWSER=webkit): the page starts; NOISE's grid (roots white, out
// of the key dark, a kit on a 4 x 4); a loop laid with the track's square (count-in, closed on the bar line, played
// back with no finger, the grid lit by it), a layer and UNDO, REC held a second, mute, a second track's loop, stop and
// play, clear and clear all, the click OFF; the switches (CHORDS, OCT); the sounds browser, a macro, a level;
// everything kept after a reload, the loops too (back stopped; CLEAR ALL forgets them; a damaged image refused); made-
// up packs in MY SOUNDS on two tracks (back after a reload, gone with their pack); pictures at iPad sizes.
// Run from the repo, with the built page served:
//   python3 -m http.server -d ipad/dist 8099 & node ipad/test/afterglow.mjs        (FALLBACK=1: without AudioWorklet)
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
import fs from 'fs';
import os from 'os';
import path from 'path';
import { makeFixtures } from './fixtures.mjs';
import { launch, context, toucher, NAME } from './browser.mjs';
const URL = process.env.URL || 'http://127.0.0.1:8099/afterglow/';
const OUT = process.env.OUT || '/tmp/afterglow-shots';
fs.mkdirSync(OUT, { recursive: true });
const tag = process.env.FALLBACK ? '-fallback' : '';
let fails = 0; const ok = (c, m) => { console.log((c ? 'ok   ' : 'FAIL ') + m); if (!c) fails++; };
const LOOP = { EMPTY: 0, ARMED: 1, REC: 2, PLAY: 3, DUB: 4 };

const browser = await launch();
const ctx = await context(browser);
if (process.env.FALLBACK) await ctx.addInitScript(() => { delete window.AudioWorkletNode; });
const page = await ctx.newPage();
const errors = [];
page.on('pageerror', (e) => errors.push(String(e)));
page.on('console', (m) => { if (m.type() === 'error') errors.push(m.text()); });
const wait = (ms) => page.waitForTimeout(ms);
const touch = await toucher(ctx, page);
async function start() {
  await page.waitForFunction(() => window.__afterglow && window.__afterglow.eng);
  await page.click('#go');
  await page.waitForFunction(() => window.__afterglow.eng.running && window.__afterglow.snap(), null, { timeout: 10000 });
}
const snap = () => page.evaluate(() => { const s = window.__afterglow.snap(); return JSON.parse(JSON.stringify(s)); });
const st = () => page.evaluate(() => JSON.parse(JSON.stringify(window.__afterglow.st)));
async function until(fn, ms, step = 50) { const t0 = Date.now(); for (;;) { const s = await snap(); if (fn(s)) return s; if (Date.now() - t0 > ms) return s; await wait(step); } }
async function cellXY(c, r) {
  const grid = await page.locator('#grid').boundingBox(), G = await page.evaluate(() => window.__afterglow.surface.G);
  return [grid.x + G.x + (c + 0.5) * G.cell, grid.y + G.y + G.side - (r + 0.5) * G.cell];
}
let tid = 10;
async function finger(c, r, ms = 200) {          // a finger on pad (c, r), held ms from when the engine has it
  const [x, y] = await cellXY(c, r), id = tid++;
  await touch('touchStart', [{ x, y, radiusX: 12, radiusY: 12, id }]);
  await until((s) => s.fingers >= 1, 1500, 20);  // (WebKit on the CI Mac can stall the whole page for ~0.4-0.8 s: probe.mjs)
  await wait(ms);
  const s = await snap();
  await touch('touchEnd', []);
  return s;
}
async function clip(t, ms = 80) {               // a track's square, as a finger (pointer) taps or holds it
  const b = await page.locator('.trk').nth(t).locator('.clip').boundingBox();
  await page.mouse.move(b.x + b.width / 2, b.y + b.height / 2); await page.mouse.down(); await wait(ms); await page.mouse.up();
}
const trk = (t) => page.locator('.trk').nth(t);

await page.goto(URL);
await start();
ok(true, 'the sound starts (' + await page.evaluate(() => window.__afterglow.eng.mode + ' at ' + window.__afterglow.eng.ctx.sampleRate) + ' Hz)');
if (process.env.FALLBACK) ok(await page.evaluate(() => window.__afterglow.eng.mode) === 'script', 'without AudioWorklet it plays from the page');
const names = await page.locator('.trk .tname').allTextContents();
ok(names.join() === 'AFTERGLOW,WARM PAD,SUB PRESS,GLOW 808', `four tracks: ${names.join(', ')}`);

// ---- the grid: NOISE's colours; a kit's 4 x 4 ----------------------------------------------------------------------
let g = await page.evaluate(() => { const c = window.__afterglow.surface.o.cells(); return { n: c.n, f00: c.fill(0, 0), f10: c.fill(1, 0), f20: c.fill(2, 0), n00: c.note(0, 0), n01: c.note(0, 1) }; });
ok(g.n === 5 && g.n00 === 48 && g.n01 === 53, `a 5 x 5 in fourths from the key's C (${g.n00}, a row up ${g.n01})`);
ok(g.f00 === '#ffffff' && g.f10 === '#373744' && g.f20 !== g.f10, `the root white, C# dark slate (out of C minor), D in the sound's colours (${g.f20})`);
await trk(3).locator('.thead').click(); await wait(150);
g = await page.evaluate(() => { const c = window.__afterglow.surface.o.cells(); return { n: c.n, l: c.label ? c.label(0, 0) : '', G: window.__afterglow.surface.G.n }; });
ok(g.n === 4 && g.G === 4 && !!g.l, `track 4 (a kit): a 4 x 4 with its drums' names (${g.l})`);
ok(await page.textContent('#soundName') === 'GLOW 808' && await page.textContent('#soundTrack') === '4', 'the header shows track 4 and its kit');
let s = await finger(0, 0, 150);
ok(s.voices.some((v) => v.track === 3), 'a pad plays track 4');
await wait(300);
await trk(0).locator('.thead').click(); await wait(150);
ok((await snap()).sel === 0 && await page.evaluate(() => window.__afterglow.surface.G.n) === 5, 'track 1 again: the 5 x 5');

// ---- a loop on track 1: the count-in, a take, closed on the bar line, played back ----------------------------------
await page.evaluate(() => { window.__afterglow.eng.set(13, 0, 150); });   // (150 BPM: a bar is 1.6 s)
await clip(0);
s = await until((x) => x.loops.tracks[0].st === LOOP.ARMED, 1000);
ok(s.loops.tracks[0].st === LOOP.ARMED && s.clock.count >= 3, `its square: a bar of count-in (${s.clock.count} beats to go)`);
ok(/^COUNT-IN/.test(await page.textContent('#pos')) && /TRACK 1 · COUNT-IN/.test(await page.textContent('#say')), `the transport and the message say so (${await page.textContent('#pos')})`);
await page.screenshot({ path: `${OUT}/countin-1366${tag}.png` });
s = await until((x) => x.loops.tracks[0].st === LOOP.REC, 3000, 20);
ok(s.loops.tracks[0].st === LOOP.REC && s.clock.run, 'after the bar it records');
const notes0 = s.notesN;
await finger(0, 1, 180); await wait(120); await finger(2, 1, 180); await wait(120); await finger(4, 2, 180);
s = await snap();
ok(s.notesN - notes0 === 3, `three notes into the take (${s.notesN - notes0})`);
await clip(0);
s = await until((x) => x.loops.tracks[0].st === LOOP.PLAY, 3000);
ok(s.loops.tracks[0].st === LOOP.PLAY && s.loops.tracks[0].bars === 1 && s.loops.tracks[0].layers === 1, `its square again: a loop of ${s.loops.tracks[0].bars} bar`);
ok(/1 BAR · 1 LAYER/.test(await trk(0).locator('.tinfo').textContent()), `its line: ${await trk(0).locator('.tinfo').textContent()}`);
let n0 = s.loops.notes, lit = 0;
for (let i = 0; i < 30; i++) { await wait(115); lit = Math.max(lit, await page.evaluate(() => window.__afterglow.surface.glow.size)); }
s = await snap();
ok(s.loops.notes - n0 >= 5, `with no finger it plays round and round (${s.loops.notes - n0} notes in 3.5 s)`);
ok(lit > 0, `the grid lights where the loop plays (${lit} pads at once)`);
await page.screenshot({ path: `${OUT}/loop-1366${tag}.png` });

// a layer, UNDO; REC held a second
await clip(0); s = await until((x) => x.loops.tracks[0].st === LOOP.DUB, 1000);
ok(s.loops.tracks[0].st === LOOP.DUB, 'tapped again: a layer over it');
await finger(3, 3, 200);
await clip(0); s = await until((x) => x.loops.tracks[0].st === LOOP.PLAY, 1000);
ok(s.loops.tracks[0].layers === 2, `and again: ${s.loops.tracks[0].layers} layers`);
await page.click('#undo'); s = await until((x) => x.loops.tracks[0].layers === 1, 1000);
ok(s.loops.tracks[0].layers === 1 && /LAYER OFF/.test(await page.textContent('#say')), 'UNDO: the layer is off');
await clip(0); await until((x) => x.loops.tracks[0].st === LOOP.DUB, 1000); await finger(1, 3, 150); await clip(0);
s = await until((x) => x.loops.tracks[0].layers === 2 && x.loops.tracks[0].st === LOOP.PLAY, 1000);
await clip(0, 1250); s = await until((x) => x.loops.tracks[0].layers === 1, 800);
ok(s.loops.tracks[0].layers === 1 && s.loops.tracks[0].st === LOOP.PLAY, 'its square held a second: the last layer off, none started');

// mute
await trk(0).locator('.mute').click(); await wait(1500); s = await snap();
ok(s.peak[0] < 0.003 && (await st()).tracks[0].mute === 1, `M: track 1 goes on unheard (peak ${s.peak[0].toFixed(4)})`);
await trk(0).locator('.mute').click(); await wait(1700); s = await snap();
ok((await st()).tracks[0].mute === 0, 'M again: heard');

// a second track's loop: it becomes the one the grid plays, and starts at once (the clock runs)
await clip(1); s = await until((x) => x.loops.tracks[1].st === LOOP.REC, 1000);
ok(s.loops.tracks[1].st === LOOP.REC && s.sel === 1 && await page.textContent('#soundName') === 'WARM PAD', 'track 2\'s square: selected, recording at once');
await finger(1, 1, 400); await wait(500); await finger(3, 1, 400);
await clip(1); s = await until((x) => x.loops.tracks[1].st === LOOP.PLAY, 4000);
ok(s.loops.tracks[1].st === LOOP.PLAY && [1, 2, 4, 8].includes(s.loops.tracks[1].bars), `track 2 has a loop of ${s.loops.tracks[1].bars} bar(s), on track 1's bars`);

// stop and play
await page.click('#playBtn'); s = await until((x) => !x.clock.run, 1000);
ok(!s.clock.run && /PLAY/.test(await page.textContent('#playBtn')) && /STOPPED/.test(await page.textContent('#pos')), 'PLAY button: the loops stop');
await page.click('#playBtn'); s = await until((x) => x.clock.run, 1000);
ok(s.clock.run && /STOP/.test(await page.textContent('#playBtn')), 'and play again from the top');

// clear one (two taps), clear all (two taps)
await trk(1).locator('.clr').click(); await wait(100);
ok((await snap()).loops.tracks[1].st === LOOP.PLAY, '✕ once: nothing yet');
await trk(1).locator('.clr').click(); s = await until((x) => x.loops.tracks[1].st === LOOP.EMPTY, 1000);
ok(s.loops.tracks[1].st === LOOP.EMPTY && s.loops.tracks[0].st === LOOP.PLAY, '✕ twice: track 2\'s loop is gone, track 1\'s plays on');
await page.click('#clearAll'); await wait(100); await page.click('#clearAll');
s = await until((x) => !x.loops.any, 1000);
ok(s.loops.tracks.every((x) => x.st === LOOP.EMPTY) && !s.clock.run, 'CLEAR ALL twice: no loops, the clock stops');

// the click OFF: no count-in
await page.selectOption('#click', '3');
await clip(1); s = await until((x) => x.loops.tracks[1].st === LOOP.REC, 600);
ok(s.loops.tracks[1].st === LOOP.REC, 'CLICK OFF: the square records at once');
await page.click('#undo'); s = await until((x) => x.loops.tracks[1].st === LOOP.EMPTY, 1000);
ok(s.loops.tracks[1].st === LOOP.EMPTY && /CALLED OFF/.test(await page.textContent('#say')), 'UNDO calls it off');

// ---- the switches ------------------------------------------------------------------------------------------------------
await trk(0).locator('.thead').click(); await wait(100);
await page.click('#chords'); s = await finger(2, 2, 300);
ok(s.voices.filter((v) => v.track === 0).length >= 3 && await trk(0).locator('.dch.on').count() === 1, 'CHORDS: one finger, a chord (its dot on track 1)');
await page.click('#chords'); await wait(700);
await page.click('#octUp'); s = await finger(0, 0, 250);
ok((await st()).tracks[0].oct === 1 && s.voices.some((v) => v.track === 0 && v.note === 60), 'OCT +: the bottom pad plays C4');
await page.click('#octDown'); await wait(400);

// ---- sounds, a macro, a level -------------------------------------------------------------------------------------------
await page.click('#soundBtn'); await wait(150);
ok(await page.isVisible('#browser') && /TRACK 1/.test(await page.textContent('#btitle')), 'the browser opens for track 1');
const cats = await page.locator('#cats button').allTextContents();
ok(cats.includes('DRUMS') && cats.includes('MY SOUNDS'), `its pages: ${cats.join(', ')}`);
await page.locator('#cats button', { hasText: /^BASS$/ }).click(); await wait(100);
const bass = await page.locator('#list .item .t').first().textContent();
await page.locator('#list .item').first().click(); await wait(150);
await page.click('#bclose');
ok(await page.textContent('#soundName') === bass && await trk(0).locator('.tname').textContent() === bass, `track 1 plays ${bass} now`);
const mac = await trk(0).locator('.mac .ml').first().textContent();
const mb = await trk(0).locator('.mac .mb').first().boundingBox();
await page.mouse.move(mb.x + mb.width * 0.8, mb.y + mb.height / 2); await page.mouse.down(); await page.mouse.up(); await wait(100);
const m0 = await page.evaluate(() => window.__afterglow.eng.get(2, 0));
ok(Math.abs(m0 - 0.8) < 0.05, `its first macro (${mac}) set to ${m0.toFixed(2)}`);
const fb = await trk(0).locator('.fader').boundingBox();
await page.mouse.move(fb.x + fb.width / 2, fb.y + fb.height * 0.7); await page.mouse.down(); await page.mouse.up(); await wait(400);
const lv = (await st()).tracks[0].level;
ok(Math.abs(lv - 0.3) < 0.05, `its level set to ${lv.toFixed(2)}`);
await page.click('#next'); await wait(150);
const nxt = await page.textContent('#soundName');
ok(nxt !== bass, `▶: the next sound (${nxt})`);
await page.click('#prev'); await wait(150);
await page.mouse.move(mb.x + mb.width * 0.8, mb.y + mb.height / 2); await page.mouse.down(); await page.mouse.up(); await wait(400);

// ---- a reload: everything kept, the loops too (back stopped: PLAY plays them) -------------------------------------
await clip(0); await until((x) => x.loops.tracks[0].st === LOOP.REC, 1000);   // (the click is OFF: at once)
await finger(1, 2, 200); await wait(250); await finger(3, 3, 200); await wait(250);
await clip(0); await until((x) => x.loops.tracks[0].st === LOOP.PLAY, 4000);
await clip(0); await until((x) => x.loops.tracks[0].st === LOOP.DUB, 1000); await finger(2, 1, 150); await clip(0);
s = await until((x) => x.loops.tracks[0].layers === 2 && x.loops.tracks[0].st === LOOP.PLAY, 4000);
const was = `${s.loops.tracks[0].bars}/${s.loops.tracks[0].layers}`;
await page.waitForFunction((w) => (window.__afterglow.keptSig || '').startsWith(w + ' '), was, { timeout: 4000 }).catch(() => {});
const keptLen = await page.evaluate(() => (localStorage.getItem(window.__afterglow.LOOPS) || '').length);
ok(keptLen > 0 && (await page.evaluate(() => window.__afterglow.keptSig || '')).startsWith(was + ' '), `a loop and a layer, kept as they close (${keptLen} characters in the page's storage)`);
await page.reload(); await start();
let S2 = await st();
ok(S2.tracks[0].sound === S2.tracks[0].sound && await page.textContent('#soundName') === bass, `after a reload track 1 plays ${bass}`);
ok(Math.abs(await page.evaluate(() => window.__afterglow.eng.get(2, 0)) - 0.8) < 0.05 && Math.abs(S2.tracks[0].level - 0.3) < 0.05 && S2.click === 3, 'its macro, its level and the click as they were');
s = await until((x) => x.loops.any, 3000);
ok(`${s.loops.tracks[0].bars}/${s.loops.tracks[0].layers}` === was && !s.clock.run && /LOOPS BACK/.test(await page.textContent('#say')),
  `and its loop is back (${s.loops.tracks[0].bars} bar, ${s.loops.tracks[0].layers} layers), stopped: "${await page.textContent('#say')}"`);
const back0 = s.loops.notes; await page.click("#playBtn"); s = await until((x) => x.loops.notes > back0 + 1, 5000);
ok(s.clock.run && s.loops.notes > back0 + 1, `PLAY plays it (${s.loops.notes - back0} notes so far)`);
await page.click('#clearAll'); await wait(100); await page.click('#clearAll'); await until((x) => !x.loops.any, 1000);
await page.waitForFunction((k) => !localStorage.getItem(k), await page.evaluate(() => window.__afterglow.LOOPS), { timeout: 3000 }).catch(() => {});
await page.reload(); await start(); await wait(700);
ok(!(await snap()).loops.any && !await page.evaluate(() => localStorage.getItem(window.__afterglow.LOOPS)), 'CLEAR ALL forgets the kept loops too');
await page.evaluate(() => localStorage.setItem(window.__afterglow.LOOPS, btoa('AGLK' + 'x'.repeat(44))));   // a damaged image
await page.reload(); await start(); await wait(700);
ok(!(await snap()).loops.any && await page.evaluate(() => !!localStorage.getItem(window.__afterglow.LOOPS)) && !errors.length,
  'a damaged one is refused (no loops, nothing breaks) and left until the loops change');
await page.evaluate(() => localStorage.removeItem(window.__afterglow.LOOPS));

// ---- MY SOUNDS: made-up packs on two tracks ------------------------------------------------------------------------
const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'afterglow-packs-'));
const zips = Object.entries(makeFixtures()).map(([n, b]) => { const p = path.join(dir, n); fs.writeFileSync(p, b); return p; });
await page.click('#soundBtn'); await page.locator('#cats button', { hasText: 'MY SOUNDS' }).click(); await wait(100);
await page.setInputFiles('#addFiles', zips);
await page.waitForSelector('#importing.hidden', { state: 'attached', timeout: 30000 });
await page.waitForFunction(() => !document.querySelector('#note').classList.contains('hidden'));
ok(/Test Pack: 2 sounds/.test(await page.textContent('#note')), 'the packs are added (Test Pack: 2 sounds)');
await page.locator('#packs button', { hasText: 'Test Pack' }).click(); await wait(100);
const items = await page.locator('#list .item .t').allTextContents();
ok(items.join('|') === 'Sine Keys|Test Kit', `Test Pack in MY SOUNDS: ${items.join(', ')}`);
await page.locator('#list .item', { hasText: 'Sine Keys' }).click();
await page.waitForFunction(() => window.__afterglow.libCur[0] && window.__afterglow.libCur[0].name === 'Sine Keys', null, { timeout: 15000 });
await page.click('#bclose');
s = await finger(2, 1, 300);
ok(s.voices.some((v) => v.track === 0) && await page.textContent('#soundName') === 'Sine Keys', 'track 1 plays Sine Keys');
await trk(3).locator('.thead').click(); await wait(100);
await page.click('#soundBtn'); await page.locator('#cats button', { hasText: 'MY SOUNDS' }).click();
await page.locator('#list .item', { hasText: 'Test Kit' }).click();
await page.waitForFunction(() => window.__afterglow.libCur[3] && window.__afterglow.libCur[3].name === 'Test Kit', null, { timeout: 15000 });
await page.click('#bclose'); await wait(150);
ok(await page.evaluate(() => window.__afterglow.surface.G.n) === 4, 'track 4 plays Test Kit on a 4 x 4');
s = await finger(0, 0, 200);
ok(s.voices.some((v) => v.track === 3), 'and its pad sounds');
await page.reload(); await start();
await page.waitForFunction(() => window.__afterglow.libCur[0] && window.__afterglow.libCur[3], null, { timeout: 15000 });
ok(await trk(0).locator('.tname').textContent() === 'Sine Keys' && await trk(3).locator('.tname').textContent() === 'Test Kit', 'after a reload both are back');
await page.click('#soundBtn'); await page.locator('#cats button', { hasText: 'MY SOUNDS' }).click();
await page.locator('#packs button', { hasText: 'Test Pack' }).click();
await page.click('#removePack'); await page.click('#removePack'); await wait(500);
await page.click('#bclose');
S2 = await st();
ok(!S2.tracks[0].lib && !S2.tracks[3].lib && await trk(0).locator('.tname').textContent() === 'AFTERGLOW' && await trk(3).locator('.tname').textContent() === 'GLOW 808',
  'Test Pack removed: tracks 1 and 4 go back to their own sounds');

// ---- pictures at the iPads' sizes, a loop playing ------------------------------------------------------------------------
for (const [w, h] of [[1133, 744], [744, 1133], [1024, 1366]]) {
  await page.setViewportSize({ width: w, height: h }); await wait(300);
  await clip(0); await finger(1, 2, 200); await wait(300); await finger(3, 3, 200); await clip(0);
  await until((x) => x.loops.tracks[0].st === LOOP.PLAY, 3000); await wait(600);
  await page.screenshot({ path: `${OUT}/loop-${w}x${h}${tag}.png` });
  await page.click('#clearAll'); await page.click('#clearAll'); await wait(200);
}
ok(errors.length === 0, 'no errors on the page' + (errors.length ? ': ' + errors.join(' | ') : ''));
await browser.close();
console.log(fails ? `\n${fails} FAILED` : '\nall passed');
process.exit(fails ? 1 : 0);
