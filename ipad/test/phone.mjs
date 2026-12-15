// AFTERGLOW at an iPhone's sizes, in headless Chromium (or WebKit: BROWSER=webkit), upright and on its side, with an
// iPhone's own edges (the island, the home bar) given to the page. At each size: the start card's button on the screen;
// nothing off the screen, no part over another, no text cut (with the longest thing each line says), pads big enough
// for a finger; MIX swaps the grid for the mixer and back, and the phone is turned without a reload. Then, on the
// biggest iPhone both ways up: a pad plays, a loop laid with the track's square (its line in two halves, one over the
// other), a finger left on the grid let go by MIX, a level, a macro, M, the tempo and the key in MIX, CLEAR ALL, the
// sounds two to a row. And the Home Screen hint: in Safari only.
// Run from the repo, with the built page served:
//   python3 -m http.server -d ipad/dist 8099 & node ipad/test/phone.mjs
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
import fs from 'fs';
import { launch, context, toucher } from './browser.mjs';
const URL = process.env.URL || 'http://127.0.0.1:8099/afterglow/';
const OUT = process.env.OUT || '/tmp/afterglow-shots';
fs.mkdirSync(OUT, { recursive: true });
let fails = 0; const ok = (c, m) => { console.log((c ? 'ok   ' : 'FAIL ') + m); if (!c) fails++; };
const LOOP = { EMPTY: 0, ARMED: 1, REC: 2, PLAY: 3, DUB: 4 };
const PHONES = [   // name, width, height, the screen's own edges (top, right, bottom, left), does it play here too
  ['6.9" upright, from the Home Screen', 440, 956, [62, 0, 34, 0], true],
  ['6.9" on its side', 956, 440, [0, 62, 21, 62], true],
  ['6.9" upright in Safari, its bars showing', 440, 763, [0, 0, 0, 0]],
  ['6.1" upright', 390, 844, [47, 0, 34, 0]],
  ['6.1" on its side', 844, 390, [0, 47, 21, 47]],
  ['4.7" upright', 375, 667, [20, 0, 0, 0]],
  ['4.7" on its side', 667, 375, [0, 0, 0, 0]],
];

const browser = await launch();
// a page as an iPhone gives it: `how` = Safari (the default), 'home' (from the Home Screen) or 'midi' (the MIDIWeb Browser)
async function open(w, h, how = 'safari') {
  const ctx = await context(browser, { viewport: { width: w, height: h } });
  await ctx.addInitScript((how) => {
    Object.defineProperty(Navigator.prototype, 'standalone', { get: () => how === 'home', configurable: true });
    Object.defineProperty(Navigator.prototype, 'maxTouchPoints', { get: () => 5, configurable: true });
    if (how === 'midi') Navigator.prototype.requestMIDIAccess = async () => ({ inputs: new Map(), outputs: new Map(), addEventListener() {}, removeEventListener() {} });
    else delete Navigator.prototype.requestMIDIAccess;
    document.addEventListener('DOMContentLoaded', () => { const st = document.createElement('style'); st.id = 'edges'; document.head.appendChild(st); });
  }, how);
  const page = await ctx.newPage();
  await page.goto(URL);
  await page.waitForFunction(() => window.__afterglow && window.__afterglow.eng);
  return { ctx, page };
}

// ---- the Home Screen hint: in Safari on an iPhone, and nowhere else ---------------------------------------------------
for (const [how, want, why] of [['safari', true, 'in Safari it says how to put it on the Home Screen'], ['home', false, 'opened from the Home Screen it does not'],
  ['midi', false, 'nor in the MIDIWeb Browser']]) {
  const { ctx, page } = await open(440, 956, how);
  ok(await page.isVisible('#homeHint') === want, why);
  await ctx.close();
}

// ---- the page at each size ------------------------------------------------------------------------------------------------
const { ctx, page } = await open(440, 956, 'home');
const errors = [];
page.on('pageerror', (e) => errors.push(String(e)));
page.on('console', (m) => { if (m.type() === 'error') errors.push(m.text()); });
const wait = (ms) => page.waitForTimeout(ms);
const touch = await toucher(ctx, page);
async function turn(w, h, e) {                   // the phone turned, or another phone: the size and the screen's own edges
  await page.evaluate((e) => { document.getElementById('edges').textContent = `:root{--sat:${e[0]}px;--sar:${e[1]}px;--sab:${e[2]}px;--sal:${e[3]}px}`; }, e);
  await page.setViewportSize({ width: w, height: h }); await wait(250);
}
const snap = () => page.evaluate(() => JSON.parse(JSON.stringify(window.__afterglow.snap())));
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
const trk = (t) => page.locator('.trk').nth(t);
async function tap(sel, fx = 0.5, fy = 0.5, ms = 60) {   // a tap at a place in a part (0..1 across, 0..1 down)
  const b = await (typeof sel === 'string' ? page.locator(sel) : sel).boundingBox();
  await page.mouse.move(b.x + b.width * fx, b.y + b.height * fy); await page.mouse.down(); await wait(ms); await page.mouse.up();
}
const clip = (t, ms = 80) => tap(trk(t).locator('.clip'), 0.5, 0.5, ms);

// what is wrong with the picture, if anything: parts off the screen, parts over one another, text cut by its own box
const wrong = () => page.evaluate(() => {
  const W = innerWidth, H = innerHeight, seen = (e) => e.offsetParent !== null && e.getBoundingClientRect().width > 0;
  const name = (e) => e.id || String(e.className).split(' ')[0] || e.tagName;
  const off = [], over = [], cut = [];
  for (const e of document.querySelectorAll('#top *, #main *')) {
    const r = e.getBoundingClientRect(); if (!r.width || !r.height) continue;
    if (r.right > W + 1 || r.bottom > H + 1 || r.left < -1 || r.top < -1) off.push(`${name(e)} at ${Math.round(r.left)},${Math.round(r.top)} ${Math.round(r.width)}x${Math.round(r.height)}`);
  }
  const els = [...document.querySelectorAll('#top > *, .trk, .trk > *, .transport > *, .say, .gridwrap, .playbar > *')].filter(seen);
  for (let i = 0; i < els.length; i++) for (let j = i + 1; j < els.length; j++) {
    const a = els[i], c = els[j]; if (a.contains(c) || c.contains(a)) continue;
    const p = a.getBoundingClientRect(), q = c.getBoundingClientRect();
    if (Math.min(p.right, q.right) - Math.max(p.left, q.left) > 1.5 && Math.min(p.bottom, q.bottom) - Math.max(p.top, q.top) > 1.5) over.push(`${name(a)} over ${name(c)}`);
  }
  const chk = (e, what) => { if (seen(e) && (e.scrollWidth > e.clientWidth + 1 || e.scrollHeight > e.clientHeight + 1)) cut.push(`${what} "${e.textContent.trim().slice(0, 18)}" (${e.scrollWidth} in ${e.clientWidth})`); };
  for (const e of document.querySelectorAll('.tname, #soundName, .ml, #main button, #top button, #top select, .transport select')) chk(e, name(e));
  // (the longest things a loop's line, the place in the song and the memory line say)
  const sp = [...document.querySelectorAll('.trk')[1].querySelectorAll('.tinfo span')], was = sp.map((x) => x.textContent);
  for (const set of [['RECORDING', ' · ', 'BAR 12'], ['16 BARS', ' · ', '8 LAYERS'], ['CLOSES AT', ' ', '16 BARS'], ['LAYER 8', ' · ', '16 BARS'], ['TAP TO', ' ', 'RECORD']]) {
    sp.forEach((x, i) => { x.textContent = set[i]; }); for (const x of [...sp, sp[0].parentElement]) chk(x, 'a loop\'s line');
  }
  sp.forEach((x, i) => { x.textContent = was[i]; });
  const pos = document.getElementById('pos'), mem = document.getElementById('mem'), txt = document.getElementById('memTxt'), o = [pos.textContent, txt.textContent, mem.className];
  for (const t of ['COUNT-IN 4', 'BAR 12 · 3']) { pos.textContent = t; chk(pos, 'the place in the song'); }
  txt.textContent = 'MEMORY 50 %'; mem.className = 'mem'; chk(mem, 'the memory line');
  pos.textContent = o[0]; txt.textContent = o[1]; mem.className = o[2];
  return [...off.map((x) => 'off the screen: ' + x), ...over, ...cut.map((x) => 'cut: ' + x)].slice(0, 10);
});
const sizes = () => page.evaluate(() => {
  const box = (q) => { const e = document.querySelector(q); if (!e || e.offsetParent === null) return null; const r = e.getBoundingClientRect(); return { x: r.left, y: r.top, w: r.width, h: r.height }; };
  const G = window.__afterglow.surface.G;
  return { cell: G.cell, side: G.side, grid: box('#grid'), fader: box('.fader'), macs: box('.macs'), key: box('#key'), tempo: box('#tup'), click: box('#click'), bounce: box('#bounce'),
    clearAll: box('#clearAll'), play: box('#playBtn'), rec: box('#recBtn'), undo: box('#undo'), mix: box('#mix'), clip: box('.clip'), go: box('#go') };
});

// the start card, at each size
for (const [name, w, h, e] of PHONES) {
  await turn(w, h, e);
  const z = await sizes(), scrolls = await page.evaluate(() => { const s = document.getElementById('start'); return s.scrollHeight > s.clientHeight + 1; });
  ok(z.go && z.go.y >= e[0] && z.go.y + z.go.h <= h - e[2] && !scrolls, `${name} (${w} x ${h}): the start card fits, its button on the screen`);
}
await turn(...PHONES[0].slice(1, 4));
await page.click('#go');
await page.waitForFunction(() => window.__afterglow.eng.running && window.__afterglow.snap(), null, { timeout: 10000 });
ok(true, 'the sound starts (' + await page.evaluate(() => window.__afterglow.eng.mode + ' at ' + window.__afterglow.eng.ctx.sampleRate) + ' Hz)');

for (const [name, w, h, e, plays] of PHONES) {
  await turn(w, h, e);
  const up = h > w, tag = `${w}x${h}`;
  let bad = await wrong(), z = await sizes();
  ok(bad.length === 0, `${name} (${w} x ${h}): nothing off the screen, over another part or cut` + (bad.length ? ': ' + bad.join(' | ') : ''));
  ok(z.cell >= 44 && (up ? (h < 800 || z.side >= w - 20) : z.side >= 0.78 * h),
    `   the grid ${Math.round(z.side)} px, a pad ${Math.round(z.cell)} px` + (up ? (h >= 800 ? ': as wide as the screen' : '') : ': as tall as the screen allows'));
  ok(z.play && z.rec && z.undo && z.mix && z.clip && !z.fader && !z.macs && !z.clearAll && z.clip.h >= 44 && Math.min(z.play.h, z.rec.h, z.undo.h, z.mix.h) >= 36,
    `   PLAY, REC, UNDO, MIX and each track's square (${Math.round(z.clip.w)} x ${Math.round(z.clip.h)}); the mixer is not in the way`);
  await page.screenshot({ path: `${OUT}/phone-${tag}.png` });
  const cell = z.cell;
  await page.click('#mix'); await wait(250);
  bad = await wrong(); z = await sizes();
  ok(bad.length === 0, '   MIX: nothing off the screen, over another part or cut' + (bad.length ? ': ' + bad.join(' | ') : ''));
  ok(!z.grid && z.fader && z.fader.h >= 100 && z.macs && z.key && z.tempo && z.click && z.bounce && z.clearAll && z.play && z.mix,
    `   MIX: the mixer in place of the grid (a level ${z.fader ? Math.round(z.fader.w) + ' x ' + Math.round(z.fader.h) : 'missing'}), the key, the tempo, the click, BOUNCE, CLEAR ALL`);
  await page.screenshot({ path: `${OUT}/phone-mix-${tag}.png` });
  await page.click('#mix'); await wait(250);
  z = await sizes();
  ok(z.grid && !z.fader && Math.abs(z.cell - cell) < 0.5, '   MIX again: the grid is back as it was');

  if (!plays) continue;
  // ---- playing it, at this size --------------------------------------------------------------------------------------------
  let s = await finger(0, 0, 150);
  ok(s.voices.some((v) => v.track === 0), '   a pad plays');
  await wait(300);
  await page.evaluate(() => { window.__afterglow.eng.set(13, 0, 150); });   // (150 BPM: a bar is 1.6 s)
  await clip(0);
  s = await until((x) => x.loops.tracks[0].st === LOOP.ARMED, 1000);
  ok(s.loops.tracks[0].st === LOOP.ARMED, '   track 1\'s square: a bar of count-in');
  s = await until((x) => x.loops.tracks[0].st === LOOP.REC, 3000, 20);
  const line = () => page.evaluate(() => { const sp = [...document.querySelectorAll('.trk')[0].querySelectorAll('.tinfo span')], r = sp.map((x) => x.getBoundingClientRect());
    return { a: sp[0].textContent, b: sp[2].textContent, all: sp[0].parentElement.textContent, under: r[2].top >= r[0].bottom - 1, beside: Math.abs(r[2].top - r[0].top) < 2 && r[2].left >= r[0].right }; });
  let l = await line();
  ok(s.loops.tracks[0].st === LOOP.REC && l.a === 'RECORDING' && /^BAR \d+$/.test(l.b) && l.under, `   it records; its line in two: ${l.a} over ${l.b}`);
  await finger(0, 1, 180); await wait(120); await finger(2, 1, 180);
  await clip(0);
  s = await until((x) => x.loops.tracks[0].st === LOOP.PLAY, 3000);
  l = await line();
  ok(s.loops.tracks[0].st === LOOP.PLAY && l.a === '1 BAR' && l.b === '1 LAYER' && l.under && l.all === '1 BAR · 1 LAYER', `   its square again: a loop (${l.a} over ${l.b})`);
  await page.screenshot({ path: `${OUT}/phone-loop-${tag}.png` });
  // a finger left on the grid when MIX takes the grid away
  const [fx, fy] = await cellXY(1, 1);
  await touch('touchStart', [{ x: fx, y: fy, radiusX: 12, radiusY: 12, id: tid++ }]);
  s = await until((x) => x.fingers >= 1, 1500, 20);
  const held = s.fingers;
  await page.click('#mix');
  s = await until((x) => x.fingers === 0, 1000, 20);
  await touch('touchEnd', []);
  ok(held >= 1 && s.fingers === 0 && await page.evaluate(() => document.body.classList.contains('mix')), '   MIX with a finger still on the grid: its note is let go');
  l = await line();
  ok(up ? l.under : l.beside, up ? '   in MIX the loop\'s line stays in two' : '   in MIX on its side the loop\'s line is one row (the track is wide there)');
  // the mixer
  await tap(trk(0).locator('.fader'), 0.5, 0.25); await wait(100);
  let S = await st();
  ok(Math.abs(S.tracks[0].level - 0.75) < 0.06, `   track 1's level, touched a quarter of the way down: ${S.tracks[0].level.toFixed(2)}`);
  await tap(trk(0).locator('.mac .mb').first(), 0.8, 0.5); await wait(100);
  S = await st();
  ok(Math.abs(S.tracks[0].m[0] - 0.8) < 0.06, `   its first macro, touched four fifths across: ${S.tracks[0].m[0].toFixed(2)}`);
  await trk(0).locator('.mute').click(); await wait(100);
  ok((await st()).tracks[0].mute === 1, '   M mutes it');
  await trk(0).locator('.mute').click(); await wait(100);
  const t0 = (await st()).tempo;
  await page.click('#tup'); await wait(100); await page.selectOption('#key', '2'); await wait(100);
  S = await st();
  ok(S.tracks[0].mute === 0 && S.tempo === t0 + 1 && await page.textContent('#tempo') === String(t0 + 1) && S.key === 2, `   the tempo's + (${S.tempo}) and the key (D)`);
  await page.selectOption('#key', '0');
  await page.click('#clearAll'); await wait(100); await page.click('#clearAll');
  s = await until((x) => !x.loops.any, 1000);
  ok(!s.loops.any && !s.clock.run, '   CLEAR ALL twice: no loops');
  await page.click('#mix'); await wait(250);
  s = await finger(2, 2, 150);
  ok(s.voices.some((v) => v.track === 0) && !(await page.evaluate(() => document.body.classList.contains('mix'))), '   back on the grid, a pad plays');
  await wait(300);
  // the sounds
  await page.click('#soundBtn'); await wait(200);
  const items = await page.evaluate(() => [...document.querySelectorAll('#list .item')].slice(0, 3).map((e) => { const r = e.getBoundingClientRect(); return { x: r.left, y: r.top, r: r.right, name: e.querySelector('.t').textContent }; }));
  const done = await page.locator('#bclose').boundingBox();
  ok(await page.isVisible('#browser') && items.length === 3 && Math.abs(items[0].y - items[1].y) < 1 && items[2].y > items[0].y + 20 && items[1].r <= w - e[1]
    && done.y >= e[0] && done.x + done.width <= w - e[1], '   the sounds: two to a row, Done on the screen');
  await page.screenshot({ path: `${OUT}/phone-sounds-${tag}.png` });
  await page.locator('#list .item').nth(1).click(); await wait(150);
  await page.click('#bclose'); await wait(100);
  ok(await page.textContent('#soundName') === items[1].name && await trk(0).locator('.tname').textContent() === items[1].name, `   track 1 plays ${items[1].name} now`);
  await page.click('#prev'); await wait(150);
  ok(await page.textContent('#soundName') === items[0].name, `   and the arrow steps back to ${items[0].name}`);
}
ok(errors.length === 0, 'no errors on the page' + (errors.length ? ': ' + errors.join(' | ') : ''));
await browser.close();
console.log(fails ? `\n${fails} FAILED` : '\nall passed');
process.exit(fails ? 1 : 0);
