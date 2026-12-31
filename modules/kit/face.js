// A module's own face, live in the page that face.py writes. M: the face, the rows, the colours, the pictures.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
(() => {
  const NS = 'http://www.w3.org/2000/svg', C = M.colors, H = M.face.height, still = location.search.includes('still')
  const at = {}; for (const k in M.rows) at[k] = M.rows[k].def
  const el = (tag, a = {}, kids = []) => { const e = document.createElementNS(NS, tag); for (const k in a) if (a[k] != null) e.setAttribute(k, a[k]); e.append(...kids); return e }
  const steps = r => ['bool', 'enum', 'count'].includes(r.unit)
  const travel = k => { const r = M.rows[k], v = at[k]; return r.curve === 'log' ? Math.log(v / r.min) / Math.log(r.max / r.min) : (v - r.min) / (r.max - r.min) }
  const turn = (k, p) => { const r = M.rows[k]; p = Math.min(1, Math.max(0, p)); const v = r.curve === 'log' ? r.min * (r.max / r.min) ** p : r.min + (r.max - r.min) * p; at[k] = steps(r) ? Math.round(v) : v; draw() }
  const says = k => { const r = M.rows[k], v = at[k]; return r.unit === 'enum' ? r.choices[Math.round(v)] : r.unit === 'bool' ? (v > 0.5 ? 'On' : 'Off') : r.unit === 'norm' ? String(Math.round(v * 100)) : steps(r) ? String(v) : v.toPrecision(3) }
  const font = n => M.fonts[n || M.letters]
  const words = (x, y, t, size, anchor = 'middle', color = C.ink, letters) => { const e = el('text', { x, y, 'font-size': size, 'text-anchor': anchor, fill: color, 'dominant-baseline': 'central', 'font-weight': 600 }); e.style.fontFamily = font(letters); e.textContent = t; e.style.pointerEvents = 'none'; return e }
  let clock = 1.3, held = null
  const view = n => {       // (made up: 0 to 63 mostly are a wave, single numbers a level)
    const c = M.face.items.find(i => i.as === 'curve' && n >= i.view[0] && n < i.view[0] + i.view[1])
    if (c) { const p = (n - c.view[0]) / (c.view[1] - 1); return 0.5 + 0.36 * Math.sin(p * 12.6 + clock * 2) * Math.cos(p * 5 + clock * 0.7) + 0.08 * Math.sin(p * 40 + clock) }
    return Math.max(0, Math.sin(clock * 2.2 + n * 0.8)) ** 2
  }
  const light = (n, i) => { if (i.blend === 'add') n.style.mixBlendMode = 'plus-lighter'; return n }

  function picture(i) {
    const p = i.row ? (i.at != null ? +(Math.abs(at[i.row] - i.at) < 0.5) : travel(i.row)) : i.by != null ? view(i.by) : 0
    const cx = i.x + i.w / 2, cy = i.y + i.h / 2, g = i.move === 'grow' ? 1 + (i.to - 1) * p : 1
    const t = i.move === 'turn' ? `rotate(${i.to * p} ${cx} ${cy})` : i.move === 'grow' ? `translate(${cx} ${cy}) scale(${g}) translate(${-cx} ${-cy})` : i.move === 'right' ? `translate(${i.to * p} 0)` : i.move === 'up' ? `translate(0 ${-i.to * p})` : null
    const n = el('image', { href: M.files[i.file], x: i.x, y: i.y, width: i.w, height: i.h, preserveAspectRatio: 'none', transform: t, opacity: i.move === 'fade' ? 1 + (i.to - 1) * p : i.move === 'show' ? i.to * p : 1 })
    n.style.pointerEvents = 'none'; return light(n, i)
  }
  function curve(i) {
    const [a, n] = i.view, y = Array.from({ length: n }, (_, j) => Math.min(1, Math.max(0, view(a + j)))), col = i.color || C.glow, thick = i.line || 4, how = i.draw || 'line'
    const P = (x, v) => `${(i.x + x).toFixed(1)} ${(i.y + v).toFixed(1)}`, sx = j => i.w * j / (n - 1); let d, full = true
    if (how === 'bars') { const o = i.w / n; d = y.map((v, j) => `M${P((j + .15) * o, i.h)} v${-Math.max(1, i.h * v)} h${.7 * o} v${Math.max(1, i.h * v)}z`).join('') }
    else if (how === 'dots') d = y.map((v, j) => `M${P(sx(j) - thick, i.h * (1 - v))} a${thick} ${thick} 0 1 0 ${2 * thick} 0 a${thick} ${thick} 0 1 0 ${-2 * thick} 0`).join('')
    else if (how === 'ring') { const r = Math.min(i.w, i.h) / 2; d = 'M' + y.map((v, j) => { const q = r * (.5 + .5 * v), t = 2 * Math.PI * j / n - Math.PI / 2; return P(i.w / 2 + q * Math.cos(t), i.h / 2 + q * Math.sin(t)) }).join('L') + 'z'; full = false }
    else if (how === 'mirror') d = 'M' + [...y.map((v, j) => P(sx(j), i.h / 2 * (1 - v))), ...y.map((v, j) => P(sx(j), i.h / 2 * (1 + v))).reverse()].join('L') + 'z'
    else { d = 'M' + y.map((v, j) => P(sx(j), i.h * (1 - v))).join('L'); if (how === 'fill') d += `L${P(i.w, i.h)}L${P(0, i.h)}z`; else full = false }
    const g = el('g'), one = (w, o) => el('path', { d, fill: 'none', stroke: col, 'stroke-width': w, 'stroke-opacity': o, 'stroke-linejoin': 'round', 'stroke-linecap': 'round' })
    if (i.glow) g.append(one(thick * 6, .1), one(thick * 3, .22))
    g.append(full ? el('path', { d, fill: col }) : one(thick, 1)); g.style.pointerEvents = 'none'; return light(g, i)
  }
  function text(i, t) {
    const a = i.align || 'left', x = a === 'center' ? i.x + i.w / 2 : a === 'right' ? i.x + i.w : i.x
    return words(x, i.y + i.h / 2, t, i.size, { left: 'start', center: 'middle', right: 'end' }[a], i.color, i.letters)
  }
  const plate = (i, t, on, h = i.h) => el('g', {}, [el('rect', { x: i.x, y: i.y, width: i.w, height: h, rx: 12, fill: on ? C.accent : C.panel, stroke: C.accent, 'stroke-width': 2 }), words(i.x + i.w / 2, i.y + h / 2, t, 18, 'middle', on ? C.back : C.ink)])
  function control(i) {
    const s = i.style || M.knob, g = el('g'), k = i.row
    if (i.as === 'knob' && s !== 'none') {
      const R = Math.min(i.w, i.h - 26) / 2 - 8, cx = i.x + i.w / 2, cy = i.y + (i.h - 26) / 2, p = travel(k)
      const pt = (r, a) => [cx + r * Math.cos(a * Math.PI / 180), cy + r * Math.sin(a * Math.PI / 180)], arc = (to, c) => el('path', { d: `M${pt(R, 135)} A${R} ${R} 0 ${+(to > 315)} 1 ${pt(R, to)}`, fill: 'none', stroke: c, 'stroke-width': 8, 'stroke-linecap': 'round' })
      if (s === 'bar') g.append(el('rect', { x: i.x + 6, y: cy - 8, width: i.w - 12, height: 16, rx: 8, fill: C.panel }), el('rect', { x: i.x + 6, y: cy - 8, width: (i.w - 12) * p, height: 16, rx: 8, fill: C.accent }))
      else {
        g.append(arc(405, C.panel)); if (p > .001) g.append(arc(135 + 270 * p, C.accent))
        if (s !== 'arc') g.append(el('circle', { cx, cy, r: Math.max(2, R - 12), fill: C.panel, stroke: C.ink, 'stroke-opacity': .25 }))
        const q = pt(Math.max(0, R - (s === 'dot' ? 24 : 16)), 135 + 270 * p); g.append(el('circle', { cx: q[0], cy: q[1], r: 5, fill: C.glow }))
      }
      g.append(words(cx, i.y + i.h - 13, held === i ? says(k) : M.rows[k].name, 18))
    } else if (i.as === 'knob' && held === i && !M.face.items.some(o => o.as === 'value' && o.row === k)) g.append(words(i.x + i.w / 2, i.y + i.h - 13, says(k), 18))
    else if (i.as === 'switch' && s !== 'none') g.append(plate(i, M.rows[k].name, at[k] > .5, i.h - 24))
    else if (i.as === 'choice' && s !== 'none') g.append(plate(i, says(k), false, i.h - 24), words(i.x + i.w / 2, i.y + i.h - 12, M.rows[k].name, 16))
    else if (i.as === 'pad' && s !== 'none') g.append(plate(i, i.name, held === i))
    else if (i.as === 'field') i.style === 'none' ? 0 : g.append(el('rect', { x: i.x, y: i.y, width: i.w, height: i.h, rx: 14, fill: C.panel, stroke: C.accent, 'stroke-width': 2, 'fill-opacity': .85 }), words(i.x + i.w / 2, i.y + i.h - 16, `${M.rows[i.x_row].name} / ${M.rows[i.y_row].name}`, 18), el('circle', { cx: i.x + travel(i.x_row) * i.w, cy: i.y + (1 - travel(i.y_row)) * i.h, r: 17, fill: C.glow }))
    else if (i.rows) i.rows.forEach((r, n) => { const w = i.w / i.rows.length, p = travel(r); g.append(el('rect', { x: i.x + n * w + 3, y: i.y, width: w - 6, height: i.h, rx: 5, fill: C.panel }), el('rect', { x: i.x + n * w + 3, y: i.y + i.h * (1 - p), width: w - 6, height: i.h * p, rx: 5, fill: C.accent })) })
    return g
  }

  const svg = el('svg', { viewBox: `0 0 1000 ${H}` }), stage = el('g'), glass = el('g'); svg.style.touchAction = 'none'; svg.style.userSelect = 'none'
  svg.append(el('rect', { width: 1000, height: H, fill: C.back })); if (M.face.art) svg.append(el('image', { href: M.files[M.face.art], width: 1000, height: H, preserveAspectRatio: 'none' })); svg.append(stage, glass)
  const PASSIVE = ['text', 'value', 'picture', 'curve']
  const draw = () => stage.replaceChildren(...M.face.items.map(i => i.as === 'text' ? text(i, i.text) : i.as === 'value' ? text(i, says(i.row)) : i.as === 'picture' ? picture(i) : i.as === 'curve' ? curve(i) : control(i)))
  for (const i of M.face.items) if (!PASSIVE.includes(i.as)) {
    const r = el('rect', { x: i.x, y: i.y, width: i.w, height: i.h, fill: 'transparent' }); let from, x0, y0
    const place = e => { const b = svg.getBoundingClientRect(), k = 1000 / b.width; return [(e.clientX - b.left) * k, (e.clientY - b.top) * k] }
    const move = e => { const [x, y] = place(e); if (i.as === 'knob') turn(i.row, from + ((i.flip ? x0 - x : x - x0) - (y - y0)) / 220); else if (i.as === 'field') { turn(i.x_row, (x - i.x) / i.w); turn(i.y_row, 1 - (y - i.y) / i.h) } else if (i.rows) turn(i.rows[Math.min(i.rows.length - 1, Math.max(0, Math.floor((x - i.x) / i.w * i.rows.length)))], 1 - (y - i.y) / i.h) }
    r.addEventListener('pointerdown', e => { r.setPointerCapture(e.pointerId); held = i; [x0, y0] = place(e); if (i.as === 'switch') at[i.row] = +(at[i.row] < .5); else if (i.as === 'choice') at[i.row] = (at[i.row] + 1) % (M.rows[i.row].max + 1); else if (i.as === 'knob') from = travel(i.row); else if (i.as !== 'pad') move(e); draw() })
    r.addEventListener('pointermove', e => { if (held === i && i.as !== 'pad' && i.as !== 'switch' && i.as !== 'choice') move(e) })
    for (const n of ['pointerup', 'pointercancel']) r.addEventListener(n, () => { held = null; draw() })
    r.addEventListener('dblclick', () => { if (i.as === 'knob') { at[i.row] = M.rows[i.row].def; draw() } })
    glass.append(r)
  }
  document.getElementById('face').append(svg); draw()
  if (!still) { let last = 0; const go = t => { if (t - last > 33) { clock += Math.min(.1, (t - last) / 1000); last = t; draw() } requestAnimationFrame(go) }; requestAnimationFrame(go) }
})()
