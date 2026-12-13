// ATELIER's DRUMS in headless Chromium, with the built-in kits: the PLAYER | DRUMS switch, a pad touched is the one its
// knobs show, ◀ ▶ swap its part for the next of its kind in another kit, the knobs, the parts browser, the GROOVE page
// (styles, faders, the pads it plays), PLAY and FILL, the groove under the keys, what is kept after a reload, a 0.2
// kit moved from the Player to DRUMS, and pictures at iPad sizes. Run from the repo, with the built page served:
//   python3 -m http.server -d ipad/dist 8099 & node ipad/test/drumspage.mjs        (FALLBACK=1: without AudioWorklet)
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
import { createRequire } from 'module';
import fs from 'fs';
const { chromium } = createRequire(import.meta.url)('playwright');
const URL = process.env.URL || 'http://127.0.0.1:8099/atelier/';
const OUT = process.env.OUT || '/tmp/atelier-shots';
fs.mkdirSync(OUT, { recursive: true });
let fails = 0; const ok = (c, m) => { console.log((c ? 'ok   ' : 'FAIL ') + m); if (!c) fails++; };
const tag = process.env.FALLBACK ? '-fallback' : '';

const browser = await chromium.launch({ args: ['--autoplay-policy=no-user-gesture-required'] });
const ctx = await browser.newContext({ viewport: { width: 1366, height: 1024 }, hasTouch: true, deviceScaleFactor: 1 });
const page = await ctx.newPage();
if (process.env.FALLBACK) await ctx.addInitScript(() => { delete window.AudioWorkletNode; });
const errors = [];
page.on('pageerror', (e) => errors.push(String(e)));
page.on('console', (m) => { if (m.type() === 'error') errors.push(m.text()); });
const wait = (ms) => page.waitForTimeout(ms);
async function start() {
  await page.waitForFunction(() => window.__atelier && window.__atelier.eng);
  await page.click('#go');
  await page.waitForFunction(() => window.__atelier.eng.running, null, { timeout: 10000 });
  await page.evaluate(() => {
    window.__S = null; window.__seen = { notes: new Set(), loud: new Set(), tracks: new Set(), peak: 0 };
    window.__atelier.eng.onSnap((raw) => {
      const s = window.__atelier.readSnap(raw); window.__S = s;
      for (const v of s.voices) { window.__seen.notes.add(v.track * 1000 + v.note); window.__seen.tracks.add(v.track); if (v.amp > 0.02) window.__seen.loud.add(v.track * 1000 + v.note); }
      window.__seen.peak = Math.max(window.__seen.peak, s.outPeak);
    });
  });
  await page.waitForFunction(() => window.__S && window.__atelier.drums.ready, null, { timeout: 15000 });
}
const S = () => page.evaluate(() => window.__S);
const seen = () => page.evaluate(() => { const r = { notes: [...window.__seen.notes], loud: [...window.__seen.loud], tracks: [...window.__seen.tracks], peak: window.__seen.peak };
  window.__seen = { notes: new Set(), loud: new Set(), tracks: new Set(), peak: 0 }; return r; });
const st = (f) => page.evaluate(f);
const cdp = await ctx.newCDPSession(page);
const touch = (type, pts) => cdp.send('Input.dispatchTouchEvent', { type, touchPoints: pts });
async function tap(c, r, ms = 200) {               // a finger on pad (c, r) of the screen
  const grid = await page.locator('#grid').boundingBox(), G = await page.evaluate(() => window.__atelier.surface.G);
  const x = grid.x + G.x + (c + 0.5) * G.cell, y = grid.y + G.y + G.side - (r + 0.5) * G.cell;
  await seen();
  await touch('touchStart', [{ x, y, radiusX: 14, radiusY: 14, id: 1 }]); await wait(ms);
  await touch('touchEnd', []); await wait(150);
  return seen();
}
async function drag(sel, i, frac) {                 // a finger on bar i of a panel, at frac of its height (0 bottom, 1 top)
  const b = await page.locator(sel).nth(i).boundingBox();
  await page.mouse.move(b.x + b.width / 2, b.y + b.height * (1 - frac)); await page.mouse.down(); await page.mouse.up();
}
const text = (sel) => page.textContent(sel);

await page.goto(URL);
await start();
ok(await st(() => window.__atelier.st.inst) === 'player' && await page.isVisible('[data-tab=chords]') && !(await page.isVisible('[data-tab=pads]')),
  'it starts in the PLAYER (SOUND, CHORDS, ARP, FX)');

// DRUMS
await page.click('#inst [data-inst=drums]'); await wait(300);
ok(await text('#soundName') === 'GLOW 808' && await text('#soundCat') === 'KIT · DRUMS', 'DRUMS: the header shows its kit (GLOW 808)');
ok(await page.isVisible('[data-tab=pads]') && await page.isVisible('[data-tab=groove]') && !(await page.isVisible('[data-tab=chords]')) && !(await page.isVisible('#key')),
  'its tabs are PADS, GROOVE, FX; no key or scale');
ok(await st(() => window.__atelier.surface.G.n) === 4, 'the screen is a 4 x 4 of pads');
let p = await tap(0, 0);
ok(p.notes.includes(1036) && p.peak > 0.02, `pad 1 plays the kick on the drums' track (${p.notes.join(',')}, peak ${p.peak.toFixed(3)})`);
p = await tap(2, 0);
ok(p.notes.includes(1038), `pad 3 plays (${p.notes.join(',')})`);
ok(await text('#pName') === 'SNARE' && /PAD 3/.test(await text('#pFrom')), `a pad touched is the one its knobs show (${await text('#pName')}, ${await text('#pFrom')})`);
await page.screenshot({ path: `${OUT}/drums-pads${tag}.png` });

// ◀ ▶: the next part of its kind (the kit's other snares, then the next kit's)
const id0 = await st(() => window.__atelier.eng.get(71, 1 | (2 << 2)));
const went = [];
for (let i = 0; i < 4; i++) { await page.click('#pNext'); await wait(250); went.push(await text('#pName') + ' ' + (await text('#pFrom')).replace(/^.*FROM /, '').replace(/ · PAD.*$/, '')); }
const id1 = await st(() => window.__atelier.eng.get(71, 1 | (2 << 2)));
const from = await text('#pFrom');
ok(id1 !== id0 && /FROM/.test(from) && await st(() => window.__atelier.st.drums.parts[2].src !== null), `▶ goes through the snares of every kit (${went.join(' → ')}; sound ${id0} -> ${id1})`);
ok(await st(() => window.__atelier.eng.get(77, 1 | (2 << 2))) === 2, 'its kind (SNARE) goes to the engine, for the groove');
p = await tap(2, 0);
ok(p.notes.includes(1038) && p.peak > 0.02, `the swapped part plays from pad 3 (${p.notes.join(',')}, peak ${p.peak.toFixed(3)})`);
ok(await page.isVisible('#pReset'), "BACK TO THE KIT'S OWN shows once the pad is not the kit's own");

// the knobs: PITCH to the top, DECAY, TONE, LEVEL; a double tap puts one back
await drag('#pKnobs .bar', 0, 0.999); await wait(50);
ok(await st(() => window.__atelier.st.drums.parts[2].pitch) > 11.5 && Math.abs(await st(() => window.__atelier.eng.get(73, 1 | (2 << 2))) - 12) < 0.6,
  `PITCH to the top: +12 (${await page.textContent('#pKnobs .macro:nth-child(1) .val')})`);
await wait(400);
const b0 = await page.locator('#pKnobs .bar').nth(0).boundingBox();
await page.mouse.click(b0.x + b0.width / 2, b0.y + 20); await page.mouse.click(b0.x + b0.width / 2, b0.y + 20);
ok(await st(() => window.__atelier.st.drums.parts[2].pitch) === 0, 'a double tap puts PITCH back to 0');
await drag('#pKnobs .bar', 1, 0.2); await drag('#pKnobs .bar', 2, 0.85); await drag('#pKnobs .bar', 3, 0.5);
const P2 = await st(() => window.__atelier.st.drums.parts[2]);
ok(P2.decay < -0.5 && P2.tone > 0.6 && Math.abs(P2.level - 0.5) < 0.03, `DECAY short ${P2.decay.toFixed(2)}, TONE thin ${P2.tone.toFixed(2)}, LEVEL ${P2.level.toFixed(2)}`);
ok(Math.abs(await st(() => window.__atelier.eng.get(74, 1 | (2 << 2))) - P2.decay) < 0.001 && Math.abs(await st(() => window.__atelier.eng.get(76, 1 | (2 << 2))) - P2.level) < 0.001, 'the knobs reach the engine');
await page.screenshot({ path: `${OUT}/drums-knobs${tag}.png` });

// the parts browser: every part of every kit, by kind
await page.click('#pBrowse'); await wait(200);
const chips = await page.$$eval('#ptypes button', (e) => e.map((x) => x.textContent));
const items = await page.$$eval('#plist .item', (e) => e.map((x) => x.querySelector('.t').textContent + ' / ' + x.querySelector('.m').textContent));
ok(chips[0] === 'ALL' && chips.includes('SNARE') && chips.includes('KICK') && await page.textContent('#ptypes .sel') === 'SNARE', `PARTS: kinds ${chips.join(', ')} (SNARE picked)`);
ok(items.length >= 3 && items.every((x) => /SNARE|RIM/i.test(x)), `the snares of every kit (${items.join('; ')})`);
await page.screenshot({ path: `${OUT}/drums-parts${tag}.png` });
await page.locator('#ptypes button', { hasText: /^ALL$/ }).click(); await wait(100);
const all = await page.locator('#plist .item').count();
ok(all === 48, `ALL: the 48 parts of the three kits (${all})`);
await page.locator('#plist .item', { has: page.locator('.t', { hasText: /^CLAP$/ }) }).first().click(); await wait(300);
ok(await text('#pName') === 'CLAP' && await page.locator('#plist .item.sel').count() === 1, 'a part picked is pad 3\'s now, marked in the list');
await page.click('#pclose');
await page.click('#pReset'); await wait(300);
const P2b = await st(() => window.__atelier.st.drums.parts[2]);
ok(P2b.src === null && P2b.pitch === 0 && P2b.decay === 0 && P2b.level === 0.8 && await text('#pName') === 'SNARE', "BACK TO THE KIT'S OWN: the kit's snare, as made");

// the GROOVE page
await page.click('[data-tab=groove]'); await wait(200);
ok(await page.locator('#gvStyles button').count() === 5 && await page.locator('#gvFaders .macro').count() === 6 && await page.locator('#gvLanes .lane').count() === 16,
  'GROOVE: five styles, six faders (KICK SNARE HATS PERC SWING VARY), the 16 pads it plays');
const lanes = await st(() => window.__atelier.eng.get(85, 0));
const laneNames = await page.$$eval('#gvLanes .lane:not(.off)', (e) => e.map((x) => x.textContent));
ok(lanes > 0 && !laneNames.includes('ZAP') && laneNames.includes('KICK') && laneNames.includes('SNARE') && !laneNames.includes('RIM'),
  `the pads it plays at first: ${laneNames.join(', ')}`);
await page.locator('#gvStyles button', { hasText: 'FUNK' }).click();
ok(await st(() => window.__atelier.eng.get(81, 0)) === 2 && await text('#gvStyleName') === 'FUNK', 'a style picked (FUNK) reaches the engine');
await page.click('#gvPlay'); await wait(2600);
let s = await S();
p = await seen();
ok(s.gv.run && s.gv.hits > 4 && p.tracks.includes(1), `▶ GROOVE plays (${s.gv.hits} hits so far, step ${s.gv.step}, bar ${s.gv.bar})`);
ok(await page.locator('#gvSteps i.now').count() === 1 && /BAR/.test(await text('#gvBar')) && await page.locator('.tab.groove.on').count() === 1, 'the steps show where it is; the GROOVE tab lights');
await page.screenshot({ path: `${OUT}/drums-groove${tag}.png` });
// a fader down: no kicks
await drag('#gvFaders .bar', 0, 0.01); await wait(50);
ok(await st(() => window.__atelier.eng.get(82, 0)) < 0.01, 'KICK fader to the bottom');
await wait(1500); await seen(); await wait(2500); p = await seen();   // (the kicks before it ring out: a new one is loud)
ok(!p.loud.includes(1036) && p.loud.length > 0, `no kicks with the KICK fader down (the drums heard: ${p.loud.filter((n) => n >= 1000).map((n) => n - 1000).join(',')})`);
await drag('#gvFaders .bar', 0, 0.7);
// FILL held for a bar
const fb = await page.locator('#gvFill').boundingBox();
await page.mouse.move(fb.x + fb.width / 2, fb.y + fb.height / 2); await page.mouse.down(); await wait(300);
s = await S(); ok(s.gv.fill, 'FILL held: the drummer fills');
await wait(2000); await page.mouse.up(); await wait(200);
s = await S(); ok(!s.gv.fill && s.gv.run, 'FILL let go: back to the groove');
// the groove under the keys: to the PLAYER, it keeps playing, the keys play over it
await page.click('#inst [data-inst=player]'); await wait(300);
ok(await st(() => window.__atelier.surface.G.n) === 5 && await text('#soundName') !== 'GLOW 808', 'back to the PLAYER: its keys and its sound');
await seen(); p = await tap(2, 2, 400);
s = await S();
ok(s.gv.run && p.tracks.includes(0) && p.tracks.includes(1), `the groove keeps playing under the keys (tracks ${p.tracks.join(',')})`);
ok(await page.isVisible('#gvPlay') && /■/.test(await text('#gvPlay')), 'the PLAYER shows ■ GROOVE too, to stop it');
await page.screenshot({ path: `${OUT}/drums-under-keys${tag}.png` });
await page.click('#gvPlay'); await wait(500);
s = await S(); ok(!s.gv.run, '■ GROOVE stops it');
// a lane off
await page.click('#inst [data-inst=drums]'); await wait(200);
await page.locator('#gvLanes .lane', { hasText: /^KICK$/ }).click();
ok((await st(() => window.__atelier.eng.get(85, 0)) & 1) === 0 && await st(() => window.__atelier.st.drums.parts[0].lane) === 0, 'a pad taken out of the groove (KICK)');
await page.locator('#gvLanes .lane', { hasText: /^KICK$/ }).click();

// the header's ◀ ▶ in DRUMS: the next kit; the kit browser
await page.click('#next'); await wait(400);
ok(await text('#soundName') === 'CRISP KIT' && await st(() => window.__atelier.st.drums.kit.id) === 29, '▶ in the header: the next kit (CRISP KIT)');
await page.click('#soundBtn'); await wait(200);
ok((await page.$$eval('#cats button', (e) => e.map((x) => x.textContent))).join('|') === 'KITS|MY KITS', 'the kit browser: KITS and MY KITS');
await page.screenshot({ path: `${OUT}/drums-kits${tag}.png` });
await page.locator('#list .item', { has: page.locator('.t', { hasText: /^DUST KIT$/ }) }).click(); await wait(300);
ok(await st(() => window.__atelier.st.drums.kit.id) === 30, 'a kit picked in the browser (DUST KIT)');
await page.click('#bclose');
// swap one part and set a knob, then reload: all of it is kept, DRUMS still showing
await page.click('[data-tab=pads]');
await tap(0, 0);
await page.click('#pNext'); await wait(300);
await drag('#pKnobs .bar', 3, 0.3);
const keep = await st(() => JSON.stringify(window.__atelier.st.drums.parts[0]));
await wait(500);
await page.reload();
await start();
ok(await st(() => window.__atelier.st.inst) === 'drums' && await text('#soundName') === 'DUST KIT', 'reloaded: DRUMS, DUST KIT');
ok(await st(() => JSON.stringify(window.__atelier.st.drums.parts[0])) === keep && /FROM/.test(await text('#pFrom')), `pad 1's part and its LEVEL are kept (${await text('#pFrom')})`);
ok(await st(() => window.__atelier.eng.get(71, 1)) !== 30 && Math.abs(await st(() => window.__atelier.eng.get(76, 1)) - JSON.parse(keep).level) < 0.001, 'and are in the engine again');
p = await tap(0, 0);
ok(p.notes.includes(1036) && p.peak > 0.005, `it plays (${p.notes.join(',')}, peak ${p.peak.toFixed(3)})`);

// pictures at iPad sizes
for (const [w, h, name] of [[1133, 744, 'mini-landscape'], [744, 1133, 'mini-portrait'], [1024, 1366, 'pro-portrait']]) {
  await page.setViewportSize({ width: w, height: h }); await wait(300);
  await page.click('[data-tab=pads]'); await wait(100);
  await page.screenshot({ path: `${OUT}/drums-pads-${name}${tag}.png` });
  await page.click('[data-tab=groove]'); await wait(100);
  await page.screenshot({ path: `${OUT}/drums-groove-${name}${tag}.png` });
}
await page.click('#inst [data-inst=player]'); await wait(200);
await page.screenshot({ path: `${OUT}/player-pro-portrait${tag}.png` });
await page.setViewportSize({ width: 744, height: 1133 }); await wait(300);
await page.screenshot({ path: `${OUT}/player-mini-portrait${tag}.png` });

// a 0.2 setting with a kit in the Player: the kit becomes the drums'
await page.evaluate(() => localStorage.setItem('atelier.v1', JSON.stringify({ sound: 29, tab: 'player', tempo: 100 })));
await page.reload();
await start();
const m = await st(() => ({ inst: window.__atelier.st.inst, sound: window.__atelier.st.sound, kit: window.__atelier.st.drums.kit, isKit: window.__atelier.eng.sounds()[window.__atelier.st.sound].kit }));
ok(m.inst === 'player' && !m.isKit && m.kit.id === 29, `0.2's kit in the Player (CRISP KIT) is now the drums' kit; the Player plays a sound (${JSON.stringify(m)})`);

ok(errors.length === 0, 'no page errors' + (errors.length ? ': ' + errors.join(' | ') : ''));
await browser.close();
console.log(fails ? `${fails} FAILED` : 'all passed');
process.exit(fails ? 1 : 0);
