// A picture of the card as the draft's own files draw it (card.html), from a headless Chrome with WebGL in software:
//   node apple/tools/table/shot.mjs OUT.png [points wide] [points high] [pixels a point]
// With nothing but OUT.png it is 744 by 1133 points at 2 pixels a point, an iPad mini standing: what `screens.yml` with
// the state `tablecard:12:whole` prints of the app's card. compare.py holds the two against each other.
// It wants Playwright, which a cloud session has. No test runs it: a picture is asked for by hand, as a Mac's is.
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).
import { createRequire } from 'node:module';
const { chromium } = createRequire(import.meta.url)('playwright');
const [, , out, w = '744', h = '1133', s = '2'] = process.argv;
if (!out) { console.error('shot.mjs OUT.png [points wide] [points high] [pixels a point]'); process.exit(2); }
const browser = await chromium.launch({ args: ['--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist'] });
try {
  const page = await (await browser.newContext({ viewport: { width: +w, height: +h }, deviceScaleFactor: +s })).newPage();
  const said = [];
  page.on('console', (m) => { if (m.type() === 'error') said.push(m.text()); });
  page.on('pageerror', (e) => said.push('uncaught: ' + e.message));
  await page.goto(new URL('card.html', import.meta.url).href);
  await page.waitForTimeout(400);
  const drawn = await page.evaluate(() => {
    const c = document.getElementById('glass'), g = c.getContext('webgl2'), d = g && g.getExtension('WEBGL_debug_renderer_info');
    return { wide: c.width, high: c.height, by: g ? (d ? g.getParameter(d.UNMASKED_RENDERER_WEBGL) : g.getParameter(g.RENDERER)) : null };
  });
  if (!drawn.by || said.length) throw new Error('shot.mjs: the card was not drawn: ' + (said.join(' | ') || 'this browser has no WebGL 2'));
  await page.screenshot({ path: out });
  console.log(`shot.mjs: ${out}, ${drawn.wide} by ${drawn.high} pixels, drawn by ${drawn.by}`);
} finally {
  await browser.close();
}
