// ATELIER's tests – the judge of the wiring table's shapes in line and of its light. wire.js and gl.js beside this file are
// the draft's own files: the table is designed as a page outside this repository, and these are its wireframes and its
// light as they were on 2 January 2027, byte for byte. They are not edited here: a shape or the light is changed in the
// draft, then its file is brought here anew. What they draw is what the app's Swift (apple/Atelier/WiringWire.swift,
// WiringShapes.swift, WiringLight.swift) must draw, number for number.
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).
//
//   node apple/tools/table/gold.mjs            checks wire.expect and light.expect against what the two files draw now
//   node apple/tools/table/gold.mjs --write    writes them (after a file was brought here anew)
//
// The shapes. Every shape is drawn in four lives (at rest with the clock at nought; not played while time goes on, as
// most things on a table are most of the time; played; played later and softly) and three places (plain; turned and
// leaning, as the table stands its modules; turned the other way). apple/KitTests/WiringWireTests.swift draws the same,
// and has the same lives and places: change them in both. The lives' numbers are chosen: see LIVES.
// In wire.expect a shape's drawing begins with its name, its life, its place, where its grip is (across, down, how near)
// and how many parts it has. Then a line for each part, the farthest first: how near it is, how wide its lines, how lit
// its faces, how many faces and lines it has, and one sum over all their numbers, each times a weight of its place in the
// row, so that two numbers exchanged show as well. (Parts that are exactly as near as each other: see `settled`.)
//
// The light. CALLS below is a row of lines, dots, ribbon pieces, faces and pools. light.expect has each call as it is
// written here, and under it the corners it made ("c": across, down; along, across, how long, half as wide; glow, heat;
// colour and strength as eight hex digits) and its triangles ("t"). apple/KitTests/WiringLightTests.swift reads the calls
// from there and makes them itself. The file begins with the colour behind everything, and with the first half of the
// SHA-256 of the draft's shader: the Metal one (apple/Atelier/WiringLight.metal) is that shader by hand, and nothing here
// can run it, so a change of the draft's is at least told.
import fs from 'node:fs';
import crypto from 'node:crypto';
import { createRequire } from 'node:module';
const here = new URL('.', import.meta.url).pathname;
const { Wire, MODEL, GRIP } = createRequire(import.meta.url)('./wire.js');
const { tableCard } = createRequire(import.meta.url)('./card.js');

const bands = Array.from({ length: 24 }, (_, i) => Math.round((0.5 + 0.5 * Math.sin(i * 1.7 + 0.3)) * 1000) / 1000);
// Breaking each number of the Swift once showed which of them no life reached, and the lives are what they are for that:
// "idle" has a clock that runs, because what a shape does while nobody plays it is nought times something at rest; "late"
// stands just past the shapes' own thresholds (a mouth shows its teeth when it is open more than 7, a bell its clapper
// when it is struck harder than 0.05), its note is larger than what the shapes count round (7 and 4), and its clock is
// in a round with an odd number (0.55 rounds a second), so that a remainder of one is not a remainder of two.
const LIVES = {
  rest: { t: 0, l: 0, on: 0, h: 0, n: 0, p: 0, f: [], keys: null, str: null, b: null },
  // (its level is what is left of a sound that has died away, under the gate at which the table still calls it played)
  idle: { t: 3.21, l: 0.008, on: 0, h: 0, n: 0, p: 0, f: [], keys: null, str: null, b: null },
  live: { t: 1.234, l: 0.6, on: 1, h: 0.7, n: 5, p: 0.4, f: [{ x: 0.3, y: -0.2, z: 0.8 }, { x: -0.6, y: 0.5, z: 0.3 }], keys: { 0: 1, 4: 1, 7: 0, 13: 1 }, str: [0, 0.5, 1, 0, 0.2, 0], b: bands },
  late: { t: 6.4, l: 0.14, on: 1, h: 0.06, n: 67, p: -0.8, f: [{ x: 0, y: 0, z: 1 }], keys: { 23: 1 }, str: [1, 0, 0, 0, 0, 0.3], b: bands.map((v) => 1 - v) },
};
// across, down, how large a unit is, how far it is turned, how it leans (across and away for each unit of height), how high it is lifted
const PLACES = {
  plain: [100, 200, 1, 0, 0, 0, 0],
  turned: [333.5, 120.25, 0.77, -0.35, 0.1, -0.05, 4],
  other: [212, 90.5, 1.31, 0.6, -0.07, 0.04, 0],
};
const CASES = [['rest', 'plain'], ['live', 'plain'], ['rest', 'turned'], ['idle', 'turned'], ['live', 'turned'], ['late', 'turned'], ['live', 'other']];

const six = (v) => String(Math.round(v * 1e6) / 1e6);
// (the weight of the i-th number of a part, from 1: between 1 and 2, and no two alike)
const weight = (i) => 1 + (Math.imul(i, 0x9E3779B1) >>> 0) / 4294967296;

// Rings round one middle are as near as each other, but for the last digit of a sum: which of them is painted first is
// luck, and differs from one machine's sine to another's. Parts that are as near as each other to a billionth stand
// here by their sums instead.
function settled(parts) {
  const out = [];
  for (let from = 0, to; from < parts.length; from = to) {
    for (to = from + 1; to < parts.length && parts[to][0] - parts[to - 1][0] < 1e-9; to++);
    out.push(...parts.slice(from, to).sort((a, b) => a[5] - b[5]));
  }
  return out;
}

function drawn() {
  const lines = [];
  for (const m of Object.keys(MODEL)) for (const [life, place] of CASES) {
    const W = new Wire().start(...PLACES[place]);
    MODEL[m](W, JSON.parse(JSON.stringify(LIVES[life])));
    const grip = W.at(...GRIP[m]);
    const parts = W.done().map((q) => {
      let i = 0, sum = 0;
      const add = (v) => { i++; sum += v * weight(i); };
      for (const F of q.fill) { add(F.length); for (const v of F) { add(v[0]); add(v[1]); } }
      for (const l of q.L) for (const v of l) add(v);
      return [q.near, q.w, +(q.face || 0), q.fill.length, q.L.length, sum];
    });
    lines.push([m, life, place, ...grip.map(six), parts.length].join(' '));
    for (const q of settled(parts)) lines.push(' ' + q.map(six).join(' '));
  }
  return lines;
}

// gl.js is a page's file: it says `class Light` and nothing more. Its WebGL is stood in for by something that takes every
// call, keeps the two shaders and the colour the frame is cleared to, and says yes to every question.
function light() {
  const seen = { shaders: [], clear: null };
  const gl = new Proxy({}, { get: (_, name) => name === 'shaderSource' ? (q, text) => { seen.shaders.push(text); }
    : name === 'clearColor' ? (...c) => { seen.clear = c; } : () => true });
  const Light = new Function(fs.readFileSync(here + 'gl.js', 'utf8') + '\nreturn Light;')();
  const G = new Light({ getContext: () => gl });
  return { Light, G, seen };
}
// what a call is: its name, then its numbers. A colour is three numbers from 0 to 1.
//   line x y x2 y2 colour [strength [width [glow [strength at its far end]]]]
//   dot x y reach colour [strength [width of its sharp middle]]
//   piece x y (across at this end: 2) x2 y2 (across at that end: 2) colour strength width glow
//   face (how many corners) (each: x y) colour [strength [1 covers, 0 adds light]]
//   shade (how many corners) (each: x y colour strength) (1 covers, 0 adds light)
//   pool x y (half as wide) (half as tall) colour strength
//   paint (a shape) (a life) (a place) colour strength glow dim      a thing in line, as the draft's table paints one
//   bead x y (how large) strength
//   card (as wide) (as tall)                                         the whole card of card.js
// Of a painted thing only the number of its corners and triangles is written, and two sums: over its corners' numbers
// and over its triangles, each times the weight of its place as above. Of the card, whose rings come in an order that is
// luck (see `settled`), the corners' sum has a weight for each of a corner's nine words instead, and there is no second.
const CALLS = [
  'line 10 20 110 20 1 0.5 0.25',
  'line 10 20 60 80 0.2 0.9 1 0.5 2 9',
  'line 5 5 5 95 1 1 1 1.8 1 6',
  'line 5 5 95 5 1 0 0.5 3 2.5 4',
  'line 0 50 100 50 0.3 0.8 0.6 1 1.4 7 0.2',
  'line 0 50 100 50 0.3 0.8 0.6 0.002 1.4 7 0.5',
  'line 0 50 100 50 0.3 0.8 0.6 0.002 1.4 7 0.003',
  'line 0 50 100 50 0.3 0.8 0.6 0.003',
  'line 33.25 7.5 33.25 7.50005 0.97 0.66 0.17 1.2',
  'dot 50 60 12 1 1 1',
  'dot 50 60 12 0.5 0.499 1 0.8 3',
  'piece 0 0 0 1 10 0 0.6 0.8 0.2 0.4 1 0.9 2 6',
  'piece 10 0 0.6 0.8 20 5 1 0 0.2 0.4 1 1.5 2 6',
  'piece 10 0 0.6 0.8 20 5 1 0 0.2 0.4 1 0.003 2 6',
  'face 3 0 0 10 0 10 10 0.022 0.014 0.055',
  'face 3 0 0 10 0 10 10 0.022 0.014 0.055 0.93',
  'face 5 0 0 10 0 10 10 0 10 -5 5 0.97 0.66 0.17 0.32 0',
  'face 2 0 0 10 0 1 1 1',
  'shade 4 0 0 0.17 0.045 0.25 1 100 0 0.17 0.045 0.25 1 100 40 0.058 0.024 0.125 1 0 40 0.058 0.024 0.125 0.5 1',
  'pool 100 100 40 12 0.27 0.81 0.95 0.5',
  'paint owl live turned 0.97 0.66 0.17 0.944 8.6 1',
  'paint keys live plain 0.27 0.81 0.95 1.07 10 1',
  'paint arp live other 0.58 0.47 1 0.56 5 0.3',
  'paint press rest turned 0.94 0.31 0.62 0.4 5 0.004',
  'bead 120.5 80.25 6.2 1',
  'bead 12 8 3.4 0.5',
  'card 744 1133',
];
// A thing in line as the draft's table paints one (its table.js, `thing`, which is a page's and cannot be asked here: these
// are its lines), and its bead.
const INK = [0.022, 0.014, 0.055], AMBER = [0xF7 / 255, 0xC1 / 255, 0x4A / 255], clamp = (x, a, b) => x < a ? a : x > b ? b : x;
function painted(G, shape, life, place, col, v, glow, dim) {
  const W = new Wire().start(...PLACES[place]), s = PLACES[place][2];
  MODEL[shape](W, JSON.parse(JSON.stringify(LIVES[life])));
  for (const r of W.done()) {
    for (const F of r.fill) G.face(F, INK, .93 * Math.min(1, dim * 2.2));
    if (r.face) for (const F of r.fill) G.face(F, col, .32 * r.face * dim, 0);
    for (const l of r.L) G.line(l[0], l[1], l[2], l[3], col, l[4] * v, clamp(1.35 * r.w * (s ** .5), .9, 3), glow * clamp(s, .7, 1.4));
  }
}
function bead(G, x, y, r, a) {
  const disc = (q) => Array.from({ length: 14 }, (_, i) => [x + Math.cos(i / 14 * Math.PI * 2) * q, y + Math.sin(i / 14 * Math.PI * 2) * q]);
  G.face(disc(r + 1.9), INK, a); G.face(disc(r), AMBER, a);
}
function lit() {
  const { Light, G, seen } = light(), lines = [];
  const nine = (v) => String(Number(v.toPrecision(9)));
  G.size(390, 300, 2); G.start();
  for (const call of CALLS) {
    const [name, ...n] = call.split(' '), v = n.map(Number), n0 = G.n, m0 = G.m;
    if (name === 'paint' || name === 'bead' || name === 'card') {
      if (name === 'paint') painted(G, n[0], n[1], n[2], n.slice(3, 6).map(Number), ...n.slice(6).map(Number));
      else if (name === 'bead') bead(G, ...v);
      else tableCard(G, Wire, MODEL, GRIP, v[0], v[1]);
      if (G.n > G.cap - 8) throw new Error(call + ': more than a frame has room for');
      let i = 0, sum = 0, j = 0, tri = 0;
      for (let k = n0 * 9; k < G.n * 9; k++) { i++; sum += (k % 9 === 8 ? G.u[k] / 4294967296 : G.f[k]) * weight(name === 'card' ? k % 9 + 1 : i); }
      if (name !== 'card') for (let k = m0; k < G.m; k++) { j++; tri += (G.ix[k] - n0) * weight(j); }
      lines.push(call, ' n ' + [G.n - n0, (G.m - m0) / 3, sum, tri].map(six).join(' '));
      continue;
    }
    if (name === 'line') G.line(v[0], v[1], v[2], v[3], v.slice(4, 7), ...v.slice(7));
    else if (name === 'dot') G.dot(v[0], v[1], v[2], v.slice(3, 6), ...v.slice(6));
    else if (name === 'piece') G.piece(...v.slice(0, 8), v.slice(8, 11), ...v.slice(11));
    else if (name === 'face') G.face(Array.from({ length: v[0] }, (_, i) => [v[1 + 2 * i], v[2 + 2 * i]]), v.slice(1 + 2 * v[0], 4 + 2 * v[0]), ...v.slice(4 + 2 * v[0]));
    else if (name === 'shade') G.face(Array.from({ length: v[0] }, (_, i) => Object.assign([v[1 + 6 * i], v[2 + 6 * i]], { k: Light.k(v.slice(3 + 6 * i, 6 + 6 * i), v[6 + 6 * i]) })), [0, 0, 0], 1, v[1 + 6 * v[0]]);
    else if (name === 'pool') G.pool(v[0], v[1], v[2], v[3], v.slice(4, 7), v[7]);
    else throw new Error('no such call: ' + call);
    lines.push(call);
    for (let i = n0; i < G.n; i++) lines.push(' c ' + Array.from(G.f.subarray(i * 9, i * 9 + 8), nine).join(' ') + ' ' + G.u[i * 9 + 8].toString(16).padStart(8, '0'));
    if (G.m > m0) lines.push(' t ' + Array.from(G.ix.subarray(m0, G.m)).join(' '));
  }
  G.end();
  const shader = crypto.createHash('sha256').update(seen.shaders.join('\n')).digest('hex').slice(0, 32);
  return [`ground ${seen.clear.slice(0, 3).join(' ')}`, `shader ${shader}`, ...lines];
}

// what a file of expectations says now, against what is written: nothing, or what differs
function differs(now, was, name) {
  const bad = [];
  if (was.length !== now.length) bad.push(`${now.length} lines now, ${name} has ${was.length}`);
  for (let k = 0, at = ''; k < Math.min(was.length, now.length) && bad.length < 10; k++) {
    const a = was[k].trim().split(' '), b = now[k].trim().split(' ');
    if (now[k][0] !== ' ') at = now[k];
    const same = a.length === b.length && (was[k][0] === ' ') === (now[k][0] === ' ')
      && a.every((v, i) => v === b[i] || Math.abs(Number(v) - Number(b[i])) <= 1e-5 * Math.max(1, Math.abs(Number(v))));
    if (!same) bad.push(`${at.slice(0, 60)}: the draft draws "${now[k].trim()}", ${name} has "${was[k].trim()}"`);
  }
  return bad;
}
const FILES = [
  ['wire.expect', drawn, `# What the wiring table's draft draws (apple/tools/table/wire.js), for apple/KitTests/WiringWireTests.swift to hold the
# app's shapes against. Written by gold.mjs, which says how a line reads: never by hand.
`],
  ['light.expect', lit, `# What the wiring table's draft makes of a row of lines, faces and glows (apple/tools/table/gl.js), for
# apple/KitTests/WiringLightTests.swift to hold the app's light against. Written by gold.mjs, which says how a line
# reads: never by hand.
`],
];
let bad = [];
for (const [name, make, head] of FILES) {
  const now = make();
  if (process.argv[2] === '--write') {
    fs.writeFileSync(here + name, head + now.join('\n') + '\n');
    console.log(`gold.mjs: wrote ${name}, ${now.length} lines`);
  } else {
    const was = fs.readFileSync(here + name, 'utf8').split('\n').filter((l) => l && l[0] !== '#');
    bad = bad.concat(differs(now, was, name));
  }
}
if (bad.length) { console.error('gold.mjs: the draft no longer draws what is written (on purpose? then --write, and the Swift follows):\n  ' + bad.join('\n  ')); process.exit(1); }
if (process.argv[2] !== '--write') console.log('gold.mjs: the draft still draws what wire.expect and light.expect say');
