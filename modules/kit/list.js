// list.js - paints what a module's `draw` listed (agm.h, "A face the module draws itself") on a canvas, and is the page round it:
// face.py puts it, the module as WebAssembly (page.c) and the pictures into one file. AGM.paint alone is the painter, for a page
// of your own. The app paints the same list with the same rules (CONTRACT.md, "A face the module draws").
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
const AGM = (() => {
  const PICTURE = 1, SHAPE = 2, LINE = 3, MOVE = 4, WINDOW = 5, BACK = 6, WORDS = 7, VALUE = 8, OVAL = 11, NUMBER = 12
  const ADD = 1, SMOOTH = 2, CLOSED = 4, ROUND = 8, RUN = 16, CENTER = 32, RIGHT = 64, OTHER = 128, PAIRS = 512, EDGE = 1024
  const AS = ['', 's', 'ms', 'hz', 'db', 'semis', 'percent', 'deg', 'count', 'norm', 'pan', 'gain']      // AGM_AS_...: the units of a number
  const colour = c => `rgba(${c >>> 24},${c >>> 16 & 255},${c >>> 8 & 255},${(c & 255) / 255})`

  // A value as a player reads it: as the app writes it (apple/Kit/GlowInstrument.swift, `says`).
  function says(r, v) {
    const short = (v, places) => {
      let s = v.toFixed(places)
      // (halfway between two, as 0.25 is for one place: the app writes the even one, toFixed the larger. Only eighths can be)
      const k = 10 ** places, t = v * 2 ** (places + 1)
      if (Number.isInteger(t) && Math.abs(t) % 2 === 1) { const n = Math.floor(v * k); s = ((n % 2 ? n + 1 : n) / k).toFixed(places) }
      return s.includes('.') ? s.replace(/0+$/, '').replace(/\.$/, '') : s
    }
    const signed = (v, places) => short(v, places) === '-0' ? '0' : (v > 0 && short(v, places) !== '0' ? '+' : '') + short(v, places)
    const time = s => s < 1 ? short(s * 1000, s < 0.01 ? 1 : 0) + ' ms' : short(s, 2) + ' s'
    v = v >= r.min ? Math.min(v, r.max) : r.min
    if (['bool', 'enum', 'count'].includes(r.unit)) v = Math.floor(v + 0.5)
    switch (r.unit) {
      case 'norm': return short(v * 100, 0)
      case 'pan': return Math.abs(v) < 0.005 ? 'mid' : (v < 0 ? 'L ' : 'R ') + short(Math.abs(v) * 100, 0)
      case 'gain': return v <= 0.0001 ? 'off' : signed(20 * Math.log10(v), 1) + ' dB'
      case 's': return time(v)
      case 'ms': return time(v / 1000)
      case 'hz': return v < 1000 ? short(v, v < 10 ? 2 : 0) + ' Hz' : short(v / 1000, 2) + ' kHz'
      case 'db': return signed(v, 1) + ' dB'
      case 'semis': return signed(v, 2)
      case 'deg': return short(v, 0) + '\u00b0'
      case 'percent': return short(v, 0) + ' %'
      case 'bool': return v > 0.5 ? 'On' : 'Off'
      case 'enum': return (r.choices && r.choices[v]) ?? short(v, 0)
      case 'count': return short(v, 0)
      default: return short(v, 2)
    }
  }

  // The line through corners i .. i + n - 1. Smooth: the curve that goes through every corner, each piece a cubic whose two inner
  // points are a + (b - before) / 6 and b - (after - a) / 6; at the ends of an open line the end counts twice.
  function path(c, xy, i, n, smooth, closed, pairs) {
    const X = k => xy[2 * (i + k)], Y = k => xy[2 * (i + k) + 1], at = k => closed ? (k + n) % n : Math.min(n - 1, Math.max(0, k))
    c.beginPath()
    if (pairs) { for (let k = 0; k + 1 < n; k += 2) { c.moveTo(X(k), Y(k)); c.lineTo(X(k + 1), Y(k + 1)) } return }       // (strokes of their own)
    c.moveTo(X(0), Y(0))
    for (let k = 0; k < (closed ? n : n - 1); k++) {
      const a = at(k), b = at(k + 1)
      if (!smooth) { if (k < n - 1) c.lineTo(X(b), Y(b)); continue }
      const p = at(k - 1), q = at(k + 2)
      c.bezierCurveTo(X(a) + (X(b) - X(p)) / 6, Y(a) + (Y(b) - Y(p)) / 6, X(b) - (X(q) - X(a)) / 6, Y(b) - (Y(q) - Y(a)) / 6, X(b), Y(b))
    }
    if (closed) c.closePath()
  }

  // c: a canvas's 2d context, already sized so that the face is 1000 wide. mem: the memory the list lies in. list, xy: where the
  // entries and the corners begin. count: how many entries. look: { pictures: [Image], words: [String], rows: [row of module.json],
  // row: each row's value now, font: CSS font family }.
  function paint(c, mem, list, xy, count, look) {
    const d = new DataView(mem), f = new Float32Array(mem, xy), seen = [1]; let open = 0
    c.save()
    for (let n = 0; n < count; n++) {
      const o = list + 64 * n, what = d.getInt32(o, true)
      if (!what) continue
      const id = d.getInt32(o + 4, true), i = d.getInt32(o + 8, true), j = d.getInt32(o + 12, true), flags = d.getUint32(o + 16, true)
      const color = d.getUint32(o + 20, true), x = d.getFloat32(o + 28, true), y = d.getFloat32(o + 32, true), w = d.getFloat32(o + 36, true), h = d.getFloat32(o + 40, true)
      const a = d.getFloat32(o + 44, true), p = k => d.getFloat32(o + 48 + 4 * k, true), now = seen[seen.length - 1]
      c.globalAlpha = now; c.globalCompositeOperation = flags & ADD && (what <= LINE || what === OVAL) ? 'lighter' : 'source-over'
      if (what === PICTURE) {
        const im = look.pictures[id]; if (!im || !im.naturalWidth) continue
        const W = im.naturalWidth, H = im.naturalHeight
        c.globalAlpha = now * a; c.drawImage(im, p(0) * W, p(1) * H, (p(2) - p(0)) * W, (p(3) - p(1)) * H, x, y, w, h)
      } else if (what === SHAPE) {
        path(c, f, i, j, flags & SMOOTH, true)
        if (flags & RUN) { const g = c.createLinearGradient(p(0), p(1), p(2), p(3)); g.addColorStop(0, colour(color)); g.addColorStop(1, colour(d.getUint32(o + 24, true))); c.fillStyle = g } else c.fillStyle = colour(color)
        c.fill()
      } else if (what === LINE) {
        path(c, f, i, j, flags & SMOOTH, flags & CLOSED, flags & PAIRS)
        c.strokeStyle = colour(color); c.lineWidth = a; c.lineCap = flags & ROUND ? 'round' : 'butt'; c.lineJoin = flags & ROUND ? 'round' : 'miter'
        c.setLineDash(p(0) > 0 ? [p(0), p(1)] : []); c.stroke()
      } else if (what === MOVE) {
        c.save(); open++; c.translate(x, y); c.rotate(a * Math.PI / 180); c.transform(1, 0, Math.tan(-p(0) * Math.PI / 180), 1, 0, 0); c.scale(w, h); seen.push(now * p(1))
      } else if (what === WINDOW) {
        c.save(); open++; path(c, f, i, j, flags & SMOOTH, true); c.clip(); seen.push(now)
      } else if (what === BACK) {
        if (open) { c.restore(); open--; seen.pop() }
      } else if (what === OVAL) {
        // (list.h has made the part from p0, 0 or more and under 360, to p1, more by up to a whole turn: clockwise, 0 at the right)
        const rx = w / 2, ry = h / 2, cx = x + rx, cy = y + ry, whole = p(1) - p(0) >= 359.99, from = p(0) * Math.PI / 180, to = whole ? from + 2 * Math.PI : p(1) * Math.PI / 180
        c.beginPath()
        if (a > 0) {
          c.ellipse(cx, cy, rx, ry, 0, from, to); if (whole) c.closePath()
          c.strokeStyle = colour(color); c.lineWidth = a; c.lineCap = flags & ROUND ? 'round' : 'butt'; c.lineJoin = flags & ROUND ? 'round' : 'miter'; c.setLineDash([]); c.stroke()
        } else {
          if (!whole) c.moveTo(cx, cy)                                                   // (a wedge, from the middle)
          c.ellipse(cx, cy, rx, ry, 0, from, to); c.closePath()
          if (flags & RUN) {                                                             // (from the middle to the rim: the oval is a circle that was stretched)
            const g = c.createRadialGradient(0, 0, 0, 0, 0, 1); g.addColorStop(0, colour(color)); g.addColorStop(1, colour(d.getUint32(o + 24, true)))
            c.save(); c.translate(cx, cy); c.scale(rx, ry); c.fillStyle = g; c.fill(); c.restore()
          } else { c.fillStyle = colour(color); c.fill() }
        }
      } else if (what === WORDS || what === VALUE || what === NUMBER) {
        const t = what === WORDS ? look.words[id] : what === NUMBER ? says({ unit: AS[id], min: -Infinity, max: Infinity }, p(0)) : says(look.rows[id], flags & OTHER ? p(0) : look.row[id])
        c.font = `600 ${a}px ${look.font}`; c.textBaseline = 'middle'; c.fillStyle = colour(color)
        const wide = c.measureText(t).width, k = wide > w && w > 0 ? w / wide : 1, at = flags & CENTER ? x + w / 2 : flags & RIGHT ? x + w : x     // (too long for its box: smaller)
        c.textAlign = flags & CENTER ? 'center' : flags & RIGHT ? 'right' : 'left'
        c.save(); c.translate(at, y + h / 2); c.scale(k, k)
        if (flags & EDGE) {                                                              // (the letters eight times round themselves, a fourteenth of their size away)
          c.fillStyle = colour(d.getUint32(o + 24, true))
          for (let q = 0; q < 8; q++) c.fillText(t, Math.cos(q * Math.PI / 4) * a / 14, Math.sin(q * Math.PI / 4) * a / 14)
          c.fillStyle = colour(color)
        }
        c.fillText(t, 0, 0); c.restore()
      }
    }
    while (open--) c.restore()
    c.restore()
  }

  // What the browser lends a module that was built without a C library (wasm/math.h). Near enough for a picture.
  function lend(module) {
    const even = x => { const r = Math.round(x); return Math.abs(x % 1) === 0.5 && r % 2 ? r - 1 : r }, away = x => x < 0 ? -Math.floor(0.5 - x) : Math.floor(x + 0.5)
    const erf = x => { const t = 1 / (1 + 0.3275911 * Math.abs(x)), y = 1 - ((((1.061405429 * t - 1.453152027) * t + 1.421413741) * t - 0.284496736) * t + 0.254829592) * t * Math.exp(-x * x); return x < 0 ? -y : y }
    const has = { exp2: x => 2 ** x, fabs: Math.abs, round: away, rint: even, nearbyint: even, lrint: even, lround: away, llrint: x => BigInt(even(x)), llround: x => BigInt(away(x)), erf, erfc: x => 1 - erf(x),
      fmod: (a, b) => a % b, remainder: (a, b) => a - b * even(a / b), copysign: (a, b) => b < 0 || Object.is(b, -0) ? -Math.abs(a) : Math.abs(a), fmin: (a, b) => a !== a ? b : b !== b ? a : Math.min(a, b),
      fmax: (a, b) => a !== a ? b : b !== b ? a : Math.max(a, b), fdim: (a, b) => a > b ? a - b : 0, fma: (a, b, c) => a * b + c, ldexp: (x, n) => x * 2 ** n, scalbn: (x, n) => x * 2 ** n, __exp10: x => 10 ** x }
    const env = {}
    for (const i of WebAssembly.Module.imports(module)) {
      const fn = has[i.name] || Math[i.name] || has[i.name.replace(/f$/, '')] || Math[i.name.replace(/f$/, '')]
      if (i.kind !== 'function' || typeof fn !== 'function') throw new Error(`the page cannot lend the module ${i.name}`)
      env[i.name] = fn
    }
    return { env }
  }
  return { paint, says, lend }
})()

// ---- the page (P: what face.py wrote: the module as wasm, the rows, the pictures, the words, the colours) ---------------------------
if (typeof P !== 'undefined') (async () => {
  // ?still: a second or so of sound, then it stands. ?first: the first frame, before anything has been heard. ?calm: with less motion
  const q = new URLSearchParams(location.search), first = q.has('first'), still = first || q.has('still'), calm = q.has('calm') || matchMedia('(prefers-reduced-motion: reduce)').matches
  const say = document.getElementById('said'), fail = t => { say.textContent = t; say.style.color = '#ff7a7a'; window.agmPage = { failed: t } }
  let wasm
  try {
    const module = await WebAssembly.compile(Uint8Array.from(atob(P.wasm), c => c.charCodeAt(0)))
    wasm = (await WebAssembly.instantiate(module, AGM.lend(module))).exports
  } catch (e) { return fail(String(e.message || e)) }
  const RATE = 48000, BLOCK = 256, X = wasm
  if (!X.page_open(RATE)) return fail('the module did not open')
  const pictures = await Promise.all(P.pictures.map(src => new Promise(done => { const im = new Image(); im.onload = () => done(im); im.onerror = () => done(im); im.src = src })))
  const art = P.art && await new Promise(done => { const im = new Image(); im.onload = () => done(im); im.onerror = () => done(null); im.src = P.art })
  const canvas = document.getElementById('face'), c = canvas.getContext('2d'), H = P.height
  const rows = () => new Float32Array(X.memory.buffer, X.page_rows(), P.rows.length)
  const text = at => { const m = new Uint8Array(X.memory.buffer); let s = ''; while (m[at]) s += String.fromCharCode(m[at++]); return s }
  let clock = 0, ran = 0, last = 0, took = 0, frames = 0

  function frame(step) {
    clock += step
    const due = Math.min(24, Math.floor(clock * RATE / BLOCK) - ran); if (due > 0) { X.page_run(due); ran = Math.floor(clock * RATE / BLOCK) }
    const t0 = performance.now(), count = X.page_draw(clock, frames ? step : 0, calm ? 1 : 0)
    const k = canvas.width / 1000
    c.setTransform(k, 0, 0, k, 0, 0); c.globalAlpha = 1; c.globalCompositeOperation = 'source-over'; c.fillStyle = P.colors.back; c.fillRect(0, 0, 1000, H)
    if (art) c.drawImage(art, 0, 0, 1000, H)
    AGM.paint(c, X.memory.buffer, X.page_list(), X.page_xy(), count, { pictures, words: P.words, rows: P.rows, row: rows(), font: P.font })
    took += (performance.now() - t0 - took) * (frames ? 0.05 : 1); frames++
    const bad = X.page_said(0), full = X.page_said(2)
    window.agmPage = { entries: count, corners: X.page_said(3), handles: X.page_said(4), dropped: bad, full, why: bad ? text(X.page_why(X.page_said(1))) : '', row: Array.from(rows()), clock, frames, ms: took,
      hand: n => [0, 1, 2, 3, 4, 5, 6].map(w => X.page_hand(n, w)) }
    if (frames % 15 === 1 || still) {
      say.textContent = `${count} entries, ${X.page_said(3)} corners, ${X.page_said(4)} handles; ${took.toFixed(1)} ms a frame on this computer` + (calm ? '; less motion' : '')
        + (bad ? `. ${bad} entries were not good: ${text(X.page_why(X.page_said(1)))}` : '') + (full ? `. ${full} entries or corners did not fit` : '')
      say.style.color = bad || full ? '#ff7a7a' : ''
      for (const [i, el] of sliders.entries()) if (document.activeElement !== el.input) { el.input.value = travel(i, rows()[i]); el.out.textContent = AGM.says(P.rows[i], rows()[i]) }
    }
  }
  const size = () => { const r = devicePixelRatio || 1, w = canvas.clientWidth; canvas.width = Math.round(w * r); canvas.height = Math.round(w * H / 1000 * r) }
  const place = e => { const b = canvas.getBoundingClientRect(), k = 1000 / b.width; return [(e.clientX - b.left) * k, (e.clientY - b.top) * k] }
  canvas.addEventListener('pointerdown', e => { const [x, y] = place(e); if (X.page_down(e.pointerId, x, y, performance.now() / 1000)) { canvas.setPointerCapture(e.pointerId); e.preventDefault() } })
  canvas.addEventListener('pointermove', e => { const [x, y] = place(e); X.page_moved(e.pointerId, x, y) })
  canvas.addEventListener('pointerup', e => { X.page_up(e.pointerId, performance.now() / 1000, 0); if (still) frame(0) })
  canvas.addEventListener('pointercancel', e => X.page_up(e.pointerId, performance.now() / 1000, 1))

  // every row as a plain slider under the face: the face has to follow a row that is turned elsewhere
  const travel = (i, v) => { const r = P.rows[i]; return r.curve === 'log' ? Math.log(v / r.min) / Math.log(r.max / r.min) : (v - r.min) / (r.max - r.min) }
  const value = (i, p) => { const r = P.rows[i]; return r.curve === 'log' ? r.min * (r.max / r.min) ** p : r.min + (r.max - r.min) * p }
  const sliders = P.rows.map((r, i) => {
    const row = document.createElement('label'), input = document.createElement('input'), out = document.createElement('span'), name = document.createElement('span')
    name.textContent = r.name; input.type = 'range'; input.min = 0; input.max = 1; input.step = ['bool', 'enum', 'count'].includes(r.unit) ? 1 / (r.max - r.min) : 0.001
    input.addEventListener('input', () => { X.page_turn(i, value(i, +input.value)); out.textContent = AGM.says(r, rows()[i]); if (still) frame(0) })
    row.append(name, input, out); document.getElementById('rows').append(row); return { input, out }
  })

  size(); addEventListener('resize', () => { size(); if (still) frame(0) })
  if (first) frame(0)
  else if (still) { const to = +q.get('still') || 1.3; while (clock < to) frame(1 / 60) }  // (as far as a second or so of sound, then it stands)
  else { const go = t => { const step = last ? Math.min(0.1, (t - last) / 1000) : 1 / 60; last = t; frame(step); requestAnimationFrame(go) }; requestAnimationFrame(go) }
})()
