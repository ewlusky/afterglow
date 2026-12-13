// AFTERGLOW for iPad with a Lightpad, in headless Chromium: Web MIDI is made up (a "Lightpad BLOCK" port pair with the
// pretend pad of fakepad.mjs behind it), so the page's whole path runs: SysEx asked for, the pad found, set up, AFTERGLOW
// GRID put into it, the header saying LIGHTPAD ✓, the pad holding the grid the screen shows (and the next one when the
// track or the key changes), its side button stepping the tracks, its notes playing the selected track. Then a browser
// that allows no SysEx: the pad only plays (LIGHTPAD), nothing is sent to it. Then ATELIER with the same pad: its
// PLAYER's grid on it, and its side button switching to DRUMS (a 4 x 4 in the parts' colours) and back.
// Run from the repo, with the built page served:
//   python3 -m http.server -d ipad/dist 8099 & node ipad/test/lightpadpage.mjs
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
import { createRequire } from 'module';
import fs from 'fs';
const { chromium } = createRequire(import.meta.url)('playwright');
const here = new URL('.', import.meta.url).pathname;
const BASE = process.env.BASE || 'http://127.0.0.1:8099/';
const OUT = process.env.OUT || '/tmp/afterglow-shots';
fs.mkdirSync(OUT, { recursive: true });
let fails = 0; const ok = (c, m) => { console.log((c ? 'ok   ' : 'FAIL ') + m); if (!c) fails++; };
const program = Array.from(fs.readFileSync(here + '../../pad/afterglow-grid.bin'));
const fake = fs.readFileSync(here + 'fakepad.mjs', 'utf8').replace(/^export /gm, '');

// the made-up Web MIDI: one Lightpad (its answers come back a few ms later, as over a cable), SysEx allowed or not
const midiScript = (cfg) => `(() => {
  ${fake}
  const cfg = ${JSON.stringify(cfg)};
  const pad = new FakePad(Uint8Array.from(cfg.program));
  window.__pad = pad; window.__sent = 0;
  const input = { id: 'in1', name: 'Lightpad BLOCK 6VGS', state: 'connected', type: 'input', onmidimessage: null };
  const output = { id: 'out1', name: 'Lightpad BLOCK 6VGS', state: 'connected', type: 'output',
    send(d) { if (!access.sysexEnabled && d[0] === 0xF0) throw new DOMException('no SysEx', 'InvalidAccessError'); window.__sent++; pad.receive(d, performance.now()); } };
  const access = { sysexEnabled: false, inputs: new Map([['in1', input]]), outputs: new Map([['out1', output]]), onstatechange: null };
  setInterval(() => {
    pad.at(performance.now());
    for (const m of pad.take()) if (input.onmidimessage) input.onmidimessage({ data: m });
  }, 4);
  window.__padNote = (s, d1, d2) => input.onmidimessage && input.onmidimessage({ data: Uint8Array.from([s, d1, d2]) });
  navigator.requestMIDIAccess = async (o) => {
    if (o && o.sysex && !cfg.sysex) throw new DOMException('SysEx not allowed', 'NotAllowedError');
    access.sysexEnabled = !!(o && o.sysex);
    return access;
  };
})();`;

const browser = await chromium.launch({ args: ['--autoplay-policy=no-user-gesture-required'] });
async function open(sysex, app = 'afterglow') {
  const ctx = await browser.newContext({ viewport: { width: 1366, height: 1024 }, hasTouch: true, deviceScaleFactor: 1 });
  await ctx.addInitScript(midiScript({ program, sysex }));
  const page = await ctx.newPage();
  const errors = [];
  page.on('pageerror', (e) => errors.push(String(e)));
  page.on('console', (m) => { if (m.type() === 'error') errors.push(m.text()); });
  await page.goto(BASE + app + '/');
  await page.waitForFunction(() => { const A = window.__afterglow || window.__atelier; return A && A.eng; });
  await page.click('#go');
  await page.waitForFunction(() => { const A = window.__afterglow || window.__atelier; return A.eng.running; }, null, { timeout: 10000 });
  await page.waitForTimeout(300);
  return { ctx, page, errors };
}
const wait = (page, ms) => page.waitForTimeout(ms);
// the words the page's grid should put on the pad (pad 0 top left, the grid's row 0 at the bottom)
const matches = (page) => page.evaluate(() => {
  const A = window.__afterglow || window.__atelier, m = A.lp.opts.screen(), n = m.n, want = new Array(25).fill(0);
  const rgb = (c) => { const x = /^rgb\((\d+)\D+(\d+)\D+(\d+)/.exec(c); return x ? (+x[1] << 16 | +x[2] << 8 | +x[3]) : parseInt(c.slice(1), 16); };
  for (let r = 0; r < n; r++) for (let c = 0; c < n; c++) want[(n - 1 - r) * n + c] = (0x80000000 | rgb(m.fills[r * n + c])) >>> 0;
  const got = window.__pad.words();
  return want.every((w, i) => w === got[i]);
});

// ---- SysEx allowed (the MIDIWeb Browser app) ------------------------------------------------------------------------
{
  const { ctx, page, errors } = await open(true);
  ok(await page.textContent('#midi') === 'LIGHTPAD …', 'the Lightpad is found: LIGHTPAD … while it is set up');
  await page.waitForFunction(() => window.__afterglow.lp.lit, null, { timeout: 15000 });
  const t = await page.evaluate(() => ({ hdr: document.getElementById('midi').textContent, cfg: [...window.__pad.config.entries()], running: window.__pad.running }));
  const cfg = new Map(t.cfg);
  ok(t.hdr === 'LIGHTPAD ✓' && t.running, 'AFTERGLOW GRID runs in the pad: LIGHTPAD ✓');
  ok(cfg.get(2) === 1 && cfg.get(0) === 2 && cfg.get(1) === 16 && cfg.get(20) === 5, 'the pad is in MPE on channels 2-16, on the 5 x 5');
  await wait(page, 300);
  ok(await matches(page), 'the pad holds the grid the screen shows');
  await page.screenshot({ path: OUT + '/lightpad-on.png' });
  // the side button: the next track, on the screen and on the pad
  await page.evaluate(() => window.__pad.press(true)); await wait(page, 80);
  await page.evaluate(() => window.__pad.press(false)); await wait(page, 300);
  const s1 = await page.evaluate(() => ({ sel: window.__afterglow.st.sel, selCls: document.querySelectorAll('.trk')[1].className }));
  ok(s1.sel === 1 && /\bsel\b/.test(s1.selCls), `the side button: track 2 selected on the screen (${s1.selCls})`);
  ok(await matches(page), 'and its grid on the pad');
  for (let i = 0; i < 2; i++) { await page.evaluate(() => window.__pad.press(true)); await wait(page, 60); await page.evaluate(() => window.__pad.press(false)); await wait(page, 200); }
  await wait(page, 300);
  const s3 = await page.evaluate(() => ({ sel: window.__afterglow.st.sel, grid: window.__pad.config.get(20) }));
  ok(s3.sel === 3 && s3.grid === 4 && await matches(page), `track 4 (a kit): the pad goes 4 x 4 in its drums' colours (${s3.grid})`);
  // its notes play the selected track (as the pad sends them: MPE, a finger on channel 2)
  await page.evaluate(() => { window.__padNote(0xE1, 0, 64); window.__padNote(0x91, 36, 100); });
  await wait(page, 200);
  const v = await page.evaluate(() => window.__afterglow.snap().voices.map((x) => x.track));
  ok(v.includes(3), `a finger on the pad plays track 4 (${v.join(',')})`);
  await page.evaluate(() => window.__padNote(0x81, 36, 0));
  // back to track 1 and a new key: the pad's colours follow
  await page.evaluate(() => window.__pad.press(true)); await wait(page, 60); await page.evaluate(() => window.__pad.press(false)); await wait(page, 200);
  await page.selectOption('#key', '7'); await wait(page, 500);
  const k = await page.evaluate(() => ({ sel: window.__afterglow.st.sel, key: window.__pad.config.get(5) }));
  ok(k.sel === 0 && k.key === 7 && await matches(page), `KEY G: the pad's key (${k.key}) and colours follow`);
  ok(!(await page.evaluate(() => window.__pad.bad.length)), 'nothing the pad could not read, nothing saved on it');
  ok(!errors.length, 'no errors on the page' + (errors.length ? ': ' + errors.join(' | ') : ''));
  await ctx.close();
}

// ---- no SysEx (a browser that refuses it): the pad plays as it is --------------------------------------------------
{
  const { ctx, page, errors } = await open(false);
  await wait(page, 1500);
  const t = await page.evaluate(() => ({ hdr: document.getElementById('midi').textContent, sent: window.__sent, linked: window.__afterglow.lp.linked }));
  ok(t.hdr === 'LIGHTPAD' && !t.linked && t.sent === 0, 'no SysEx: LIGHTPAD (notes only), nothing sent to the pad');
  await page.evaluate(() => { window.__padNote(0x91, 60, 100); });
  await wait(page, 200);
  const v = await page.evaluate(() => window.__afterglow.snap().voices.length);
  ok(v > 0, 'and its notes still play');
  ok(!errors.length, 'no errors on the page' + (errors.length ? ': ' + errors.join(' | ') : ''));
  await ctx.close();
}

// ---- ATELIER: the same pad, its PLAYER's grid; the side button switches to DRUMS -----------------------------------
{
  const { ctx, page, errors } = await open(true, 'atelier');
  await page.waitForFunction(() => window.__atelier.lp.lit, null, { timeout: 15000 });
  await wait(page, 300);
  const t = await page.evaluate(() => ({ hdr: document.getElementById('midi').textContent, grid: window.__pad.config.get(20), inst: window.__atelier.st.inst }));
  ok(t.hdr === 'LIGHTPAD ✓' && t.inst === 'player' && t.grid === 5 && await matches(page), 'ATELIER: the pad lit with the PLAYER\'s grid (Studio\'s blues, the roots white)');
  await page.screenshot({ path: OUT + '/atelier-lightpad-on.png' });
  await page.evaluate(() => window.__pad.press(true)); await wait(page, 80);
  await page.evaluate(() => window.__pad.press(false)); await wait(page, 400);
  const d = await page.evaluate(() => ({ inst: window.__atelier.st.inst, grid: window.__pad.config.get(20) }));
  ok(d.inst === 'drums' && d.grid === 4 && await matches(page), `its side button: DRUMS, the pad a 4 x 4 in the parts' colours (${d.inst}, ${d.grid})`);
  await page.evaluate(() => window.__pad.press(true)); await wait(page, 80);
  await page.evaluate(() => window.__pad.press(false)); await wait(page, 400);
  const p = await page.evaluate(() => ({ inst: window.__atelier.st.inst, grid: window.__pad.config.get(20) }));
  ok(p.inst === 'player' && p.grid === 5 && await matches(page), 'and back to the PLAYER');
  ok(!(await page.evaluate(() => window.__pad.bad.length)), 'nothing the pad could not read, nothing saved on it');
  ok(!errors.length, 'no errors on the page' + (errors.length ? ': ' + errors.join(' | ') : ''));
  await ctx.close();
}

await browser.close();
console.log(fails ? `\n${fails} FAILED` : '\nevery Lightpad page check passed');
process.exit(fails ? 1 : 0);
