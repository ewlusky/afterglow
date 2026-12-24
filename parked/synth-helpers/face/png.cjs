const { chromium } = require('playwright'); const fs = require('fs');
(async () => {
  const b = await chromium.launch(); const p = await b.newPage({ deviceScaleFactor: 1 });
  const F = ['Medium', 'SemiBold', 'Bold'].map((w, i) => `@font-face{font-family:"Instrument Sans";font-weight:${[500, 600, 700][i]};src:url(data:font/ttf;base64,${fs.readFileSync('/tmp/wt/apple/Look/Fonts/InstrumentSans-' + w + '.ttf').toString('base64')})}`).join('');
  const only = process.argv[2] ? new RegExp(process.argv[2]) : /./;
  for (const f of fs.readdirSync('svg').filter(f => f.endsWith('.svg') && only.test(f))) {
    const s = fs.readFileSync('svg/' + f, 'utf8'), [, w, h] = s.match(/width="([\d.]+)" height="([\d.]+)"/);
    await p.setViewportSize({ width: Math.ceil(+w), height: Math.ceil(+h) });
    await p.setContent(`<style>${F}body{margin:0;background:#121016}</style>${s}`); await p.evaluate(() => document.fonts.ready);
    await p.screenshot({ path: 'svg/' + f.replace('.svg', '.png') });
  }
  await b.close();
})();
