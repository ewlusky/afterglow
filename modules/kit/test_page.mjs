// test_page.mjs - the page of a face that a module draws itself, without a browser: the example as face.py built it (page.c, the
// module as WebAssembly), run, drawn, taken by a made-up finger and painted into a context that only counts. test_kit.py runs it.
//
//     node modules/kit/test_page.mjs face.html
//
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
import fs from 'node:fs'
import path from 'node:path'
import { fileURLToPath } from 'node:url'

const here = path.dirname(fileURLToPath(import.meta.url)), html = fs.readFileSync(process.argv[2], 'utf8')
let fails = 0
const ok = (good, say) => { if (!good) { fails++; console.log('FAIL ' + say) } }

// the painter and what the browser lends, as the page has them (the page's own part waits for a P, and there is none here)
const AGM = new Function(fs.readFileSync(path.join(here, 'list.js'), 'utf8') + '\nreturn AGM')()
const from = html.indexOf('const P = '), P = from < 0 ? null : JSON.parse(html.slice(from + 10, html.indexOf(';\n', from)))
if (!P) { console.log('FAIL the page has no face that its module draws'); process.exit(1) }

const module = await WebAssembly.compile(Buffer.from(P.wasm, 'base64'))
const X = (await WebAssembly.instantiate(module, AGM.lend(module))).exports
ok(X.page_open(48000) === 1, 'the module opens')
const rows = () => Array.from(new Float32Array(X.memory.buffer, X.page_rows(), P.rows.length)), row = key => rows()[P.rows.findIndex(r => r.key === key)]
let clock = 0, ran = 0, frames = 0, most = 0, bad = 0, over = 0, count = 0
// the first frame, before anything has been heard: the face is whole, and every handle is there
const first = X.page_draw(0, 0, 0)
ok(first > 10 && X.page_said(4) === 5 && !X.page_said(0) && !X.page_said(2), `the first frame, with nothing heard yet, is whole: ${first} entries, ${X.page_said(4)} handles, ${X.page_said(0)} not good`)
function frame() {
  clock += 1 / 60
  const due = Math.floor(clock * 48000 / 256) - ran; X.page_run(due); ran += due
  count = X.page_draw(clock, 1 / 60, 0); frames++
  most = Math.max(most, count); bad += X.page_said(0); over += X.page_said(2)
}
for (let n = 0; n < 120; n++) frame()
ok(most > 10 && !bad && !over, `two seconds: ${most} entries at the most, ${bad} not good, ${over} too many`)
const view = new Float32Array(X.memory.buffer, X.page_view(), 256)
ok(view.some(v => v > 0.01), 'its render wrote what is heard for the face')

// what a player reads is what the app writes (apple/Kit/GlowInstrument.swift, `says`): the example's rows as they start
ok(JSON.stringify(P.rows.map((r, i) => AGM.says(r, rows()[i]))) === JSON.stringify(['330 ms', '40', '5 kHz', 'Off', '35']), 'the rows are said as the app says them: ' + P.rows.map((r, i) => AGM.says(r, rows()[i])))
for (const [r, v, want] of [[{ unit: 'enum', min: 0, max: 2, choices: ['A', 'B', 'C'] }, 1.2, 'B'], [{ unit: 'db', min: -60, max: 12 }, 40, '+12 dB'], [{ unit: 'count', min: 1, max: 8 }, 2.5, '3']])
  ok(AGM.says(r, v) === want, `${v} ${r.unit} is said as "${AGM.says(r, v)}", not "${want}"`)
// The same table is in apple/KitTests/InstrumentTests.swift (testAValueIsWrittenAsThePageWritesIt), and the app's own writer made
// it: a value halfway between two (4.25 ms to one place) goes to the even one there, and so it has to here.
for (const [unit, v, want] of [['ms', 4.25, '4.2 ms'], ['ms', 1500, '1.5 s'], ['hz', 7.5, '7.5 Hz'], ['db', 3, '+3 dB'], ['pan', -0.5, 'L 50'], ['gain', 0, 'off'], ['semis', -7, '-7'], ['db', 0.25, '+0.2 dB'],
  ['db', -0.75, '-0.8 dB'], ['percent', 12.5, '12 %'], ['', 0.125, '0.12'], ['ms', 0.5, '0.5 ms'], ['ms', 2.5, '2.5 ms'], ['norm', 0.125, '12'], ['norm', 0.005, '0'], ['hz', 1125, '1.12 kHz'], ['s', 1.125, '1.12 s'],
  ['gain', 0.5, '-6 dB'], ['deg', 90, '90\u00b0'], ['count', 3, '3'], ['pan', 0, 'mid']]) {
  const got = AGM.says({ unit, min: -Infinity, max: Infinity }, v)
  ok(got === want, `${v} ${unit} is said as "${got}", not "${want}" as the app writes it`)
}

// a finger on each handle: dragged to the left and up, it turns a row of that handle; a tap on the reel steps Tape
const hands = X.page_said(4)
ok(hands === 5, `the example offers five handles (${hands})`)
let turned = 0
for (let n = 0; n < hands; n++) {
  const [x, y, w, h, , r1] = [0, 1, 2, 3, 4, 5].map(k => X.page_hand(n, k)), was = rows()[r1], cx = x + w / 2, cy = y + h / 2
  ok(w >= 60 && h >= 60, `handle ${n} is large enough for a finger (${w} by ${h})`)
  ok(X.page_down(10 + n, cx, cy, clock) === 1, `a finger takes handle ${n}`)
  ok(X.page_down(50 + n, cx, cy, clock) === 0, `a second finger does not take handle ${n} as well`)
  for (let k = 1; k <= 20; k++) { X.page_moved(10 + n, cx - 7 * k, cy - 4 * k); frame() }
  X.page_up(10 + n, clock, 0); frame()
  const now = rows()[r1], r = P.rows[r1]
  ok(now >= r.min && now <= r.max, `${r.name} stays inside its row (${now})`)
  if (now !== was) turned++
  X.page_turn(r1, r.def)
}
ok(turned >= 4, `dragging turns what is held (${turned} of ${hands} handles)`)
ok(X.page_down(90, 1, 1, clock) === 0, 'a finger on nothing is not taken')
for (let n = 0; n < 3; n++) frame()
const reel = [0, 1, 2, 3, 4].find(n => P.rows[X.page_hand(n, 5)].key === 'tape'), [rx, ry, rw, rh] = [0, 1, 2, 3].map(k => X.page_hand(reel, k))
X.page_down(91, rx + rw / 2, ry + rh / 2, 100); X.page_up(91, 100.1, 0)
ok(row('tape') === 1, 'a tap on the reel switches Tape on')
X.page_down(91, rx + rw / 2, ry + rh / 2, 101); X.page_up(91, 101.1, 0)
ok(row('tape') === 0, 'and the next one off again')
// two taps on the head: Time goes back to where it starts
const head = [0, 1, 2, 3, 4].find(n => P.rows[X.page_hand(n, 5)].key === 'time'), [hx, hy, hw, hh] = [0, 1, 2, 3].map(k => X.page_hand(head, k))
X.page_turn(P.rows.findIndex(r => r.key === 'time'), 900); frame()
const [h2x, h2y, h2w, h2h] = [0, 1, 2, 3].map(k => X.page_hand(head, k))
ok(Math.abs(h2x - hx) > 20 && h2y === hy && h2w === hw && h2h === hh, 'the head stands where Time is: turned from outside, its handle has moved')
for (const t of [200, 200.25]) { X.page_down(92, h2x + h2w / 2, h2y + h2h / 2, t); X.page_up(92, t + 0.1, 0) }
ok(row('time') === 330, `two taps send Time home (${row('time')})`)

// the painter, into a context that counts: every entry is painted once, and what is opened is closed
for (let n = 0; n < 3; n++) frame()
const did = {}, wrote = [], lines = []
const note = name => (...a) => {
  did[name] = (did[name] || 0) + 1
  if (name === 'fillText') wrote.push(a[0])
  if (name === 'moveTo' || name === 'lineTo') lines.push(name)
  return name === 'measureText' ? { width: 10 * String(a[0]).length } : name === 'createLinearGradient' || name === 'createRadialGradient' ? { addColorStop() {} } : undefined
}
const c = new Proxy({}, { get: (o, k) => k in o ? o[k] : note(k), set: (o, k, v) => { o[k] = v; return true } })
const d = new DataView(X.memory.buffer), kinds = {}, want = { fill: 0, stroke: 0, fillText: 0, radial: 0 }
let pairs = 0, edges = 0, rings = 0
for (let n = 0; n < count; n++) {
  const o = X.page_list() + 64 * n, what = d.getInt32(o, true), flags = d.getUint32(o + 16, true), thick = d.getFloat32(o + 44, true)
  kinds[what] = (kinds[what] || 0) + 1
  if (what === 2 || (what === 11 && thick === 0)) want.fill++                    // a shape, a filled oval
  if (what === 3 || (what === 11 && thick > 0)) want.stroke++                    // a line, a ring
  if (what === 7 || what === 8 || what === 12) want.fillText += flags & 1024 ? 9 : 1   // letters, and eight times more under them for an edge
  if (what === 11 && thick === 0 && flags & 16) want.radial++
  if (what === 3 && flags & 512) pairs += d.getInt32(o + 12, true) / 2
  if (flags & 1024) edges++
  if (what === 11 && thick > 0) rings++
}
AGM.paint(c, X.memory.buffer, X.page_list(), X.page_xy(), count, { pictures: P.pictures.map(() => ({ naturalWidth: 100, naturalHeight: 100 })), words: P.words, rows: P.rows, row: rows(), font: 'sans-serif' })
ok(did.save === did.restore, `the painter closes what it opens (${did.save} and ${did.restore})`)
ok((did.fill || 0) === want.fill && (did.stroke || 0) === want.stroke && (did.drawImage || 0) === (kinds[1] || 0) && (did.fillText || 0) === want.fillText && (did.clip || 0) === (kinds[5] || 0)
  && (did.createRadialGradient || 0) === want.radial && (did.ellipse || 0) === (kinds[11] || 0),
  `the painter paints each entry once: ${JSON.stringify(did)} for ${JSON.stringify(kinds)}, wanted ${JSON.stringify(want)}`)
ok((kinds[2] || 0) > 3 && (kinds[3] || 0) > 1 && kinds[1] === 1 && kinds[4] >= 1 && kinds[5] >= 1 && kinds[7] === 5 && kinds[8] === 5 && kinds[11] >= 3 && kinds[12] === 1 && pairs === 16 && edges === 2 && rings === 2 && want.radial === 1,
  `the example uses every kind of entry: ${JSON.stringify(kinds)}, ${pairs} strokes in pairs, ${edges} edges, ${rings} rings, ${want.radial} runs from the middle`)
ok(wrote.filter(t => /^([+-]\d+|0) dB$/.test(t)).length === 1, `the number of the face's own is written as the app writes dB: ${JSON.stringify(wrote.filter(t => / dB$/.test(t)))}`)
// the strokes of a line in pairs are each their own: a moveTo before every lineTo of them (16 in a row somewhere)
ok(lines.join(' ').includes(Array(16).fill('moveTo lineTo').join(' ')), 'the tape\'s scale is painted as 16 strokes of their own')
// the song is told: the ring round the reel shows the bar, so its part differs between two frames a beat apart
const ring = () => { for (let n = count - 1; n >= 0; n--) { const o = X.page_list() + 64 * n; if (d.getInt32(o, true) === 11 && d.getFloat32(o + 44, true) > 0) return d.getFloat32(o + 52, true) - d.getFloat32(o + 48, true) } return -1 }
const r0 = ring(); for (let n = 0; n < 30; n++) frame()
const r1 = ring(); ok(r0 !== r1 && r1 >= 0 && r1 <= 360, `the face is told where the song is (${r0} and half a second on ${r1} degrees of the bar)`)

console.log(fails ? `test_page: ${fails} wrong` : `OK: the page runs the example, ${most} entries at the most, a finger turns ${turned} of ${hands} handles, and the painter paints every entry`)
process.exit(fails ? 1 : 0)
