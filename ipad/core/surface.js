// The playing surface on the iPad's screen: a grid of pads that sends MPE, as a ROLI Lightpad does, from a finger or an
// Apple Pencil. Shared by the iPad apps.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// The five dimensions, from what the screen can tell:
//   STRIKE  a Pencil: its force at the start; a finger: how wide it lands (iPadOS reports a touch's size in coarse steps,
//           so the surface learns the smallest and largest it sees), read over the first 20 ms; a mouse: fixed.
//   PRESS   the Pencil's force, or the finger's size against what it landed with.
//   GLIDE   sideways from where it landed: one pad across is one semitone, with a small dead zone (a rolling finger stays
//           in tune). Pitch bend, 48 semitones a full bend (MPE's own default).
//   SLIDE   up and down from where it landed (CC 74, 64 there, a pad away is all the way), as Studio's pad sends it.
//   LIFT    left to the engine, which reads it from how hard the finger still pressed just before it left.
// A light tap always sounds: velocity never falls under VEL_FLOOR.
const VEL_FLOOR = 18, STRIKE_WAIT = 20, GLIDE_DEAD = 0.18, BEND_RANGE = 48;
const clamp = (x, a, b) => (x < a ? a : x > b ? b : x);

export class Surface {
  // opts: { cells(): {n, note(c, r), fill(c, r) -> css colour, label?(c, r), ring?(c, r) -> css colour or null},
  //         emit(status, d1, d2), onTouch?(v) }
  constructor(canvas, opts) {
    this.cv = canvas; this.o = opts;
    this.voices = new Map();           // touch id -> voice
    this.chans = []; for (let c = 1; c < 16; c++) this.chans.push({ ch: c, busy: null, freed: 0 });
    this.R = { lo: Infinity, hi: 0, seen: 0 };
    this.glow = new Map();             // "c,r" -> 0..1: lit by the engine (a chord's notes, the arp)
    this.glowCol = '#ffffff';
    this.dim = 0; this.trails = [];
    this.layout(); this.bind();
    new ResizeObserver(() => this.layout()).observe(canvas);
    const tick = () => { this.flush(); this.draw(); requestAnimationFrame(tick); };
    requestAnimationFrame(tick);
  }
  layout() {
    const cv = this.cv, r = cv.getBoundingClientRect(), dpr = Math.min(3, window.devicePixelRatio || 1);
    cv.width = Math.max(1, Math.round(r.width * dpr)); cv.height = Math.max(1, Math.round(r.height * dpr));
    this.dpr = dpr; this.W = r.width; this.H = r.height;
    const g = this.o.cells(), n = g.n, side = Math.min(r.width, r.height);
    this.G = { n, x: (r.width - side) / 2, y: (r.height - side) / 2, side, cell: side / n };
  }
  cellAt(x, y) {
    const G = this.G, c = Math.floor((x - G.x) / G.cell), rr = Math.floor((G.y + G.side - y) / G.cell);
    if (c < 0 || rr < 0 || c >= G.n || rr >= G.n) return null;
    return { c, r: rr };
  }
  bind() {
    const cv = this.cv;
    const pos = (t) => { const b = cv.getBoundingClientRect(); return [t.clientX - b.left, t.clientY - b.top]; };
    if ('ontouchstart' in window) {
      const each = (e, f) => { e.preventDefault(); for (const t of e.changedTouches) f(t); };
      cv.addEventListener('touchstart', (e) => each(e, (t) => { const [x, y] = pos(t); this.start('t' + t.identifier, x, y, t.radiusX || 0, t.touchType === 'stylus' ? t.force : 0); }), { passive: false });
      cv.addEventListener('touchmove', (e) => each(e, (t) => { const [x, y] = pos(t); this.move('t' + t.identifier, x, y, t.radiusX || 0, t.touchType === 'stylus' ? t.force : 0); }), { passive: false });
      const end = (e) => each(e, (t) => this.end('t' + t.identifier));
      cv.addEventListener('touchend', end, { passive: false });
      cv.addEventListener('touchcancel', end, { passive: false });
    } else {
      cv.addEventListener('pointerdown', (e) => { cv.setPointerCapture(e.pointerId); const [x, y] = pos(e); this.start('p' + e.pointerId, x, y, 0, e.pointerType === 'pen' ? e.pressure : 0, e.pointerType === 'mouse'); });
      cv.addEventListener('pointermove', (e) => { if (!this.voices.has('p' + e.pointerId)) return; const [x, y] = pos(e); this.move('p' + e.pointerId, x, y, 0, e.pointerType === 'pen' ? e.pressure : 0); });
      const up = (e) => this.end('p' + e.pointerId);
      cv.addEventListener('pointerup', up); cv.addEventListener('pointercancel', up);
    }
  }
  size01(r) {                           // a touch's size as 0..1 between the smallest and largest seen so far
    const R = this.R;
    if (!(r > 0)) return 0.5;
    if (R.hi - R.lo < 2) return 0.55;
    return clamp((r - R.lo) / Math.max(2, R.hi - R.lo), 0, 1);
  }
  learn(r) { if (r > 0) { const R = this.R; R.seen++; if (r < R.lo) R.lo = r; if (r > R.hi) R.hi = r; } }
  allocCh() {
    let best = this.chans.find((c) => !c.busy && performance.now() - c.freed > 30) || this.chans.find((c) => !c.busy);
    if (!best) {                        // all fifteen held: the oldest finger gives its channel up
      let old = null; for (const v of this.voices.values()) if (v.sounding && (!old || v.t0 < old.t0)) old = v;
      if (old) this.release(old);
      best = this.chans.find((c) => !c.busy);
    }
    return best;
  }
  start(id, x, y, r, force, mouse) {
    const cell = this.cellAt(x, y);
    if (!cell) return;
    const g = this.o.cells(), note = g.note(cell.c, cell.r);
    if (note < 0 || note > 127) return;
    this.learn(r);
    const v = { id, cell, note, x0: x, y0: y, x, y, r0: r, r, rMax: r, f: force, fMax: force, mouse: !!mouse, t0: performance.now(),
      on: true, sounding: false, ch: 0, bend: 8192, cc: 64, pr: 0, dirty: false, tMove: 0, timer: 0 };
    this.voices.set(id, v);
    if (mouse) this.sound(v); else v.timer = setTimeout(() => this.sound(v), STRIKE_WAIT);
    if (this.o.onTouch) this.o.onTouch(v);
  }
  velocity(v) {
    let s;
    if (v.mouse) s = 0.75;
    else if (v.fMax > 0) s = v.fMax;    // a Pencil: its strongest force in the first 20 ms
    else s = this.size01(Math.max(v.r0, v.rMax));
    return clamp(Math.round(VEL_FLOOR + (127 - VEL_FLOOR) * Math.pow(s, 0.8)), 1, 127);
  }
  pressure(v) {
    if (v.mouse) return 64;
    if (v.f > 0) return clamp(Math.round(v.f * 127), 0, 127);
    if (!(v.r > 0)) return 40;
    return clamp(Math.round(127 * this.size01(v.r)), 0, 127);
  }
  bendOf(v) {
    const d = (v.x - v.x0) / this.G.cell, a = Math.abs(d);
    const semis = a <= GLIDE_DEAD ? 0 : a < 1 ? Math.sign(d) * (a - GLIDE_DEAD) / (1 - GLIDE_DEAD) : d;
    return clamp(Math.round(8192 + semis * 8192 / BEND_RANGE), 0, 16383);
  }
  ccOf(v) { return clamp(Math.round(64 + (v.y0 - v.y) / this.G.cell * 63), 0, 127); }
  sound(v) {
    if (v.sounding || !v.on) return;
    v.timer = 0;
    const c = this.allocCh(); if (!c) return;
    c.busy = v; v.ch = c.ch;
    const em = this.o.emit;
    v.vel = this.velocity(v); v.bend = this.bendOf(v); v.cc = this.ccOf(v); v.pr = this.pressure(v);
    em(0xE0 | v.ch, v.bend & 127, v.bend >> 7);
    em(0xB0 | v.ch, 74, v.cc);
    em(0xD0 | v.ch, v.pr, 0);
    em(0x90 | v.ch, v.note, v.vel);
    v.sounding = true;
  }
  move(id, x, y, r, force) {
    const v = this.voices.get(id);
    if (!v || !v.on) return;
    v.x = x; v.y = y;
    if (r > 0) { v.r = r; if (r > v.rMax) v.rMax = r; this.learn(r); }
    if (force > 0 || v.f > 0) { v.f = force || 0; if (v.f > v.fMax) v.fMax = v.f; }
    if (v.sounding) v.dirty = true;
    this.trails.push({ x, y, a: 1, s: 0.35 + 0.65 * this.pressure(v) / 127, col: v.col });
    if (this.trails.length > 160) this.trails.splice(0, this.trails.length - 160);
  }
  flush() {                             // at most one bend, slide and pressure a finger a frame
    const em = this.o.emit;
    for (const v of this.voices.values()) {
      if (!v.sounding || !v.dirty) continue;
      v.dirty = false;
      const b = this.bendOf(v), c = this.ccOf(v), p = this.pressure(v);
      if (b !== v.bend) { em(0xE0 | v.ch, b & 127, b >> 7); v.bend = b; }
      if (c !== v.cc) { em(0xB0 | v.ch, 74, c); v.cc = c; }
      if (p !== v.pr) { em(0xD0 | v.ch, p, 0); v.pr = p; }
    }
  }
  end(id) {
    const v = this.voices.get(id);
    if (!v) return;
    if (v.timer) { clearTimeout(v.timer); v.timer = 0; this.sound(v); }   // a very quick tap still plays
    this.release(v);
  }
  release(v) {
    if (v.sounding) { this.o.emit(0x80 | v.ch, v.note, 0); }
    const c = this.chans.find((c) => c.busy === v);
    if (c) { c.busy = null; c.freed = performance.now(); }
    v.on = false; v.sounding = false;
    this.voices.delete(v.id);
  }
  releaseAll() { for (const v of [...this.voices.values()]) this.release(v); }
  setGlow(map, col) { this.glow = map; if (col) this.glowCol = col; }
  draw() {
    const cv = this.cv, ctx = cv.getContext('2d'), G = this.G, g = this.o.cells();
    if (g.n !== G.n) this.layout();
    ctx.setTransform(this.dpr, 0, 0, this.dpr, 0, 0);
    ctx.clearRect(0, 0, this.W, this.H);
    const held = new Set(); for (const v of this.voices.values()) held.add(v.cell.c + ',' + v.cell.r);
    this.dim += ((held.size ? 0.42 : 0) - this.dim) * (held.size ? 0.45 : 0.12);
    const gap = Math.max(2, G.cell * 0.06), rad = Math.min(12, G.cell * 0.12);
    for (let r = 0; r < G.n; r++) for (let c = 0; c < G.n; c++) {
      const x = G.x + c * G.cell + gap / 2, y = G.y + (G.n - 1 - r) * G.cell + gap / 2, w = G.cell - gap;
      const k = c + ',' + r, on = held.has(k);
      ctx.globalAlpha = 1;
      ctx.fillStyle = g.fill(c, r);
      roundRect(ctx, x, y, w, w, rad); ctx.fill();
      const gl = this.glow.get(k) || 0;
      if (gl > 0.01 && !on) { ctx.globalAlpha = Math.min(0.85, gl); ctx.fillStyle = this.glowCol; roundRect(ctx, x, y, w, w, rad); ctx.fill(); }
      if (on) { ctx.globalAlpha = 0.4; ctx.fillStyle = '#ffffff'; roundRect(ctx, x, y, w, w, rad); ctx.fill(); }
      else if (this.dim > 0.01) { ctx.globalAlpha = this.dim; ctx.fillStyle = '#000000'; roundRect(ctx, x, y, w, w, rad); ctx.fill(); }
      if (g.label) { const t = g.label(c, r); if (t) { ctx.globalAlpha = 0.75; ctx.fillStyle = light(g.fill(c, r)) ? '#0b0b12' : '#f2f3f8'; ctx.font = `600 ${Math.round(G.cell * 0.13)}px -apple-system, system-ui, sans-serif`; ctx.fillText(t, x + G.cell * 0.08, y + w - G.cell * 0.08); } }
      if (g.ring) { const rc = g.ring(c, r); if (rc) { ctx.globalAlpha = 1; ctx.lineWidth = Math.max(2, G.cell * 0.035); ctx.strokeStyle = rc; roundRect(ctx, x + 1, y + 1, w - 2, w - 2, rad); ctx.stroke(); } }
    }
    for (const t of this.trails) {      // trails: where the fingers went, fading
      ctx.globalAlpha = t.a * 0.5;
      const rr = G.cell * 0.22 * t.s, gr = ctx.createRadialGradient(t.x, t.y, 0, t.x, t.y, rr);
      gr.addColorStop(0, '#ffffff'); gr.addColorStop(1, 'rgba(255,255,255,0)');
      ctx.fillStyle = gr; ctx.beginPath(); ctx.arc(t.x, t.y, rr, 0, 6.2832); ctx.fill();
      t.a *= 0.86;
    }
    this.trails = this.trails.filter((t) => t.a > 0.04);
    for (const v of this.voices.values()) {   // the finger itself: a ring sized by its pressure
      const p = this.pressure(v) / 127;
      ctx.globalAlpha = 0.9; ctx.strokeStyle = '#ffffff'; ctx.lineWidth = 2;
      ctx.beginPath(); ctx.arc(v.x, v.y, G.cell * (0.12 + 0.2 * p), 0, 6.2832); ctx.stroke();
    }
    ctx.globalAlpha = 1;
  }
}
function light(css) {                   // a pad's colour bright enough for dark letters (a #rrggbb; anything else: yes)
  const m = /^#([0-9a-f]{6})$/i.exec(css || '');
  if (!m) return true;
  const v = parseInt(m[1], 16);
  return 0.2126 * (v >> 16) + 0.7152 * ((v >> 8) & 255) + 0.0722 * (v & 255) > 90;
}
function roundRect(ctx, x, y, w, h, r) {
  ctx.beginPath(); ctx.moveTo(x + r, y); ctx.arcTo(x + w, y, x + w, y + h, r); ctx.arcTo(x + w, y + h, x, y + h, r);
  ctx.arcTo(x, y + h, x, y, r); ctx.arcTo(x, y, x + w, y, r); ctx.closePath();
}
