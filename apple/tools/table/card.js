// The card: every shape of the wiring table in the table's light, and a row of what that light is made of. card.html
// draws it with the draft's own files; the app draws it with its Swift and its Metal (ATELIER_SHOT=tablecard). When the
// app's light is the draft's, a picture of one is a picture of the other. apple/Atelier/WiringCard.swift is this file in
// Swift, and gold.mjs holds one against the other: change them together.
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).
function tableCard(G, Wire, MODEL, w, h, paint) {
  const hex = (v) => [(v >> 16 & 255) / 255, (v >> 8 & 255) / 255, (v & 255) / 255];
  const COLS = [0xF7A92B, 0x45CEF2, 0x9478FF, 0xF0509F].map(hex), INK = [.022, .014, .055];
  const clamp = (x, a, b) => x < a ? a : x > b ? b : x, k = Math.min(w / 744, h / 1133), lv = .6, hit = .7, W = new Wire();
  const bands = Array.from({ length: 24 }, (_, i) => Math.round((.5 + .5 * Math.sin(i * 1.7 + .3)) * 1000) / 1000);
  const life = () => ({ t: 1.234, l: lv, on: 1, h: hit, n: 5, p: .4, f: [{ x: .3, y: -.2, z: .8 }, { x: -.6, y: .5, z: .3 }], keys: { 0: 1, 4: 1, 7: 0, 13: 1 }, str: [0, .5, 1, 0, .2, 0], b: bands });
  // How the table paints a thing's parts, the farthest first: its faces dark, and lit where the shape says so; then its
  // lines. This is the loop of `thing` in the draft's table.js, which a page cannot load without the whole table. gold.mjs
  // draws the card once more with that loop itself (`paint`) and holds this one against it, corner for corner.
  const own = (W, G, col, v, s, glow) => {
    for (const r of W.done()) {
      for (const F of r.fill) G.face(F, INK, .93);
      if (r.face) for (const F of r.fill) G.face(F, col, .32 * r.face, 0);
      for (const l of r.L) G.line(l[0], l[1], l[2], l[3], col, l[4] * v, clamp(1.35 * r.w * (s ** .5), .9, 3), glow * clamp(s, .7, 1.4));
    }
  };
  // a thing as the table stands one: a pool of its light under it, and its shape in line
  function stand(name, x, y, s, yaw, hx, hy, col) {
    G.pool(x, y, hx * s * 1.35, hy * s * .68 * 1.45, col, .15 + lv * .6 + hit * .12);
    W.start(x, y, s, yaw, 0, 0, 0); MODEL[name](W, life());
    (paint || own)(W, G, col, (.74 + lv * .34 + hit * .18) * clamp(.5 + s * .62, .6, 1), s, 5 + lv * 6 + hit * 2);
  }
  stand('pad', w * .14, h * .2, k, 0, 54, 54, COLS[0]);
  stand('keys', w * .5, h * .2, k, 0, 130, 44, COLS[1]);
  stand('pencil', w * .86, h * .2, k, 0, 76, 46, COLS[2]);
  Object.keys(MODEL).slice(3).forEach((name, i) => stand(name, (i % 6 + .5) * w / 6, h * .37 + Math.floor(i / 6) * h * .118, k * .95, -.35, 46, 46, COLS[i % 4]));
  // what the light is made of: lines from faint to far too bright, one that fades, a ribbon, dots, a face that hides, one
  // that only adds light, and one that shades
  const y = h * .945;
  [.25, .5, 1, 1.6, 2.6].forEach((a, i) => G.line(w * (.04 + i * .07), y - 14 * k, w * (.09 + i * .07), y + 14 * k, COLS[1], a, 1.4 + i * .4, 7));
  G.line(w * .4, y - 12 * k, w * .56, y - 12 * k, COLS[0], 1.4, 2, 8, .05);
  const P = Array.from({ length: 25 }, (_, i) => [w * .4 + i * w * .16 / 24, y + 10 * k + Math.sin(i * .5) * 7 * k]);
  const N = P.map((_, i) => { const a = P[Math.max(0, i - 1)], b = P[Math.min(24, i + 1)], dx = b[0] - a[0], dy = b[1] - a[1], L = Math.hypot(dx, dy); return [-dy / L, dx / L]; });
  for (let i = 0; i < 24; i++) G.piece(P[i][0], P[i][1], N[i][0], N[i][1], P[i + 1][0], P[i + 1][1], N[i + 1][0], N[i + 1][1], COLS[3], .6 + i * .05, 2.4, 6);
  G.dot(w * .62, y, 14 * k, COLS[2], .8); G.dot(w * .67, y, 14 * k, COLS[2], 1, 4 * k); G.dot(w * .72, y, 14 * k, COLS[0], 1.9, 3 * k);
  const box = (x0, x1) => [[x0, y - 16 * k], [x1, y - 16 * k], [x1, y + 16 * k], [x0, y + 16 * k]];
  G.line(w * .76, y, w * .97, y, COLS[1], 1, 2, 7);
  G.face(box(w * .79, w * .83), INK, .93);
  G.face(box(w * .85, w * .89), COLS[3], .32, 0);
  G.face(box(w * .91, w * .95).map((p, i) => Object.assign(p, { k: G.constructor.k(i < 2 ? [.17, .045, .25] : [.058, .024, .125], 1) })), INK, 1, 1);
}
if (typeof module !== 'undefined') module.exports = { tableCard };
