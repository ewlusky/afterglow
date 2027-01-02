// The table: what fingers do, how things move, and the picture of it. The rules are in rules.js, the fibers in rope.js, the shapes in wire.js,
// the light in gl.js, the sound in sound.js. MIT, (c) 2026 Evan (ewlusky)
'use strict';
{
const $ = (q) => document.querySelector(q), cv = $('#glass'), SUN = Rules.SUN, SLOT = Rules.SLOT, still = matchMedia('(prefers-reduced-motion: reduce)');
const lerp = (a, b, t) => a + (b - a) * t, clamp = (x, a, b) => x < a ? a : x > b ? b : x, mix = (a, b, t) => [lerp(a[0], b[0], t), lerp(a[1], b[1], t), lerp(a[2], b[2], t)];
let G; try { G = new Light(cv); } catch (e) { $('#say').textContent = 'This browser can\'t draw the table (it has no WebGL 2).'; throw e; }
const W = new Wire(), DIM = hex('#7C86C8'), WHITE = [1, 1, 1], INK = [.022, .014, .055];

// ---- the eye: a table that lies flat and rolls over its far edge. t is 0 at the foot of the glass and 1 at the horizon ----
const V = { w: 0, h: 0, tray: 0, hor: 120, X: 0, T: 600, z: 1, cx: 0, cy: 0, tab: new Float32Array(257), V0: 0 };
const G0 = (t) => 1 - .3 * t, F0 = (t) => .68 * (1 - Math.max(0, t) ** 10) + .004;
function fit() {
  const r = cv.parentElement.getBoundingClientRect(); V.w = r.width; V.h = r.height; V.hor = round(clamp(V.h * .175, 84, 190)); V.T = V.h - V.hor; let v = 0; V.tab[0] = 0; for (let i = 1; i <= 256; i++) { const t = (i - .5) / 256; v += V.T / 256 / (G0(t) * F0(t)); V.tab[i] = v; } V.V0 = V.tab[round(256 * .4)]; V.max = V.tab[256]; G.size(V.w, V.h, min(2, devicePixelRatio || 1)); V.X = V.tray + (V.w - V.tray) / 2;
}
const tOf = (v) => { if (v <= 0) return v * .68 / V.T; if (v >= V.max) return 1; let a = 0, b = 256; while (b - a > 1) { const m = (a + b) >> 1; V.tab[m] <= v ? a = m : b = m; } return (a + (v - V.tab[a]) / (V.tab[b] - V.tab[a])) / 256; };
const vOf = (t) => { if (t <= 0) return t * V.T / .68; const q = min(t, .999) * 256, i = q | 0; return V.tab[i] + (V.tab[i + 1] - V.tab[i]) * (q - i); };
const see = (x, y, z = 0) => { const vy = (y - V.cy) * V.z + V.V0, t = tOf(vy), g = G0(t); return [V.X + (x - V.cx) * V.z * g, V.h - t * V.T - z * V.z * g * EZ, V.z * g, t]; };
const touch = (sx, sy) => { const t = min(.985, (V.h - sy) / V.T); return [V.cx + (sx - V.X) / G0(t) / V.z, V.cy + (vOf(t) - V.V0) / V.z]; };
const sun = () => ({ x: V.X, y: V.hor - 4, r: clamp(V.hor * .62, 56, 112) });

// ---- what stands on it. S is the truth (rules.js), Q is where each thing is right now ----
let S = Rules.fresh(), flow = Rules.flow(S); const Q = {}, vel = {}, ropes = new Map(), ends = [], undo = [], redo = [], rings = [];
let sel = null, locked = false, playing = false, target = null, held = null, slotAt = null, lastSay = '', quiet = 0;
const unit = (id) => { const c = Rules.chainOf(S, id); return c || S.objs[id]; }, obj = (id) => S.objs[id], cat = (id) => CAT[S.objs[id].t];
const home = (id) => { const c = Rules.chainOf(S, id); if (!c) return [S.objs[id].x, S.objs[id].y]; let i = c.items.indexOf(id); if (slotAt && slotAt.into === c.id && i >= slotAt.i) i += slotAt.n * .5; else if (slotAt && slotAt.into === c.id) i -= slotAt.n * .5; return [c.x + i * SLOT, c.y]; };
function body(id, x, y) { return Q[id] = { x, y, vx: 0, vy: 0, lift: 0, vl: 0, lx: 0, ly: 0, hit: 0, n: 0, lv: 0, glow: 0, open: 0, born: 0, seed: id.length * 1.7 + id.charCodeAt(0) }; }
function set(s, o = {}) {   // a new truth. Everything that differs moves there by itself
  S = s; flow = Rules.flow(S); for (const id in S.objs) if (!Q[id]) { const [x, y] = home(id); body(id, x, y); } for (const id in Q) if (!S.objs[id]) { delete Q[id]; if (sel === id) pick(null); }
  sync(o); Sound.graph(S, flow); parts(); names(); save();
}
const snap = () => JSON.stringify(S);
function act(s, o = {}) { undo.push(o.before || snap()); if (undo.length > 80) undo.shift(); redo.length = 0; set(s, o); bar(); }
function back(a, b) { if (!a.length) return; b.push(snap()); stopAll(); const s = JSON.parse(a.pop()); s.n = max(s.n, S.n); set(s, { calm: 1 }); bar(); say(Rules.tell(S, sel && S.objs[sel] ? sel : SUN)); }

// ---- fibers follow the links ----
const corner = (id, k) => { const q = Q[id], c = cat(id); return [q.x + (k & 1 ? c.hx : -c.hx), q.y + (k & 2 ? c.hy : -c.hy), q.lift + 3]; };
const sunAt = () => touch(V.X, V.hor + V.T * .02);
function endsOf(l) { const c = (e, last) => S.chains[e] ? S.chains[e].items[last ? S.chains[e].items.length - 1 : 0] : e; return [c(l.a, 1), c(l.b, 0)]; }
const busy = new Map(), busyAt = (id, k) => (busy.get(id + k) || 0) * 46;
function corners(a, b, was) {   // the two corners that lie nearest, and not hopping about for a hair's breadth
  let best = null; for (let i = 0; i < (a === SUN ? 1 : 4); i++) for (let j = 0; j < (b === SUN ? 1 : 4); j++) { const p = a === SUN ? sunAt() : corner(a, i), q = b === SUN ? [Q[a].x, Q[a].y + 300] : corner(b, j); let d = hypot(p[0] - q[0], p[1] - q[1]); if (a !== SUN) d += busyAt(a, i); if (b !== SUN) d += busyAt(b, j); if (was && was[0] === i && was[1] === j) d -= 26; if (!best || d < best[2]) best = [i, j, d]; } return best;
}
function sync(o) {
  const seen = new Set(); for (const l of S.links) { seen.add(l.id); const [a, b] = endsOf(l); let r = ropes.get(l.id); if (!r) { const k = corners(a, b), p = a === SUN ? sunAt() : corner(a, k[0]), q = b === SUN ? sunAt() : corner(b, k[1]); r = o.rope && o.link === l.id ? o.rope : new Rope(p[0], p[1], q[0], q[1]); r.hold = 0; r.freeA = r.freeB = false; r.id = l.id; r.k = k; r.fill = o.calm || still.matches ? 1 : 0; r.from = o.from === 'a' ? 'a' : 'b'; r.pulse = 0; r.age = 0; ropes.set(l.id, r); r.beads = []; } r.link = l; r.ea = a; r.eb = b; }
  for (const [id, r] of ropes) if (!seen.has(id)) { ropes.delete(id); if (o.keep !== r) reel(r, o.pulled); }
}
// let go of: whips about while it is reeled in
function reel(r, atA) { if (still.matches) { ends.push({ r, fade: 1 }); return; } if (atA) r.turn(); r.anchor = atA ? r.eb : r.ea; r.k1 = atA ? r.k && r.k[1] : r.k && r.k[0]; r.freeB = true; r.hold = 0; r.reel = 0; r.still = 0; const q = (r.id || '').length % 2 ? 1 : -1, dx = r.b[0] - r.a[0], dy = r.b[1] - r.a[1], d = hypot(dx, dy) || 1; r.kick(-dy / d * 620 * q, dx / d * 620 * q, .35); ends.push({ r }); }

// ---- words ----
let sayT = 0; function say(t, o = {}) { if (!t) return; lastSay = t; const e = $('#say'); e.textContent = t; e.className = o.no ? 'no' : ''; sayT = performance.now(); if (!o.soft) $('#live').textContent = t; }
function pick(id) { sel = id; const on = id && id !== SUN && S.objs[id], k = on && cat(id).kind, c = on && Rules.chainOf(S, id); $('#out').hidden = !(c && c.items.length > 1); $('#away').hidden = !on || k === 'in'; if (id) say(Rules.tell(S, id)); else say(hint(), { soft: 1 }); }
function hint() { const o = Object.values(S.objs), y = o.some((q) => CAT[q.t].kind === 'syn'); if (!y) return 'Drag something that plays onto the table.'; if (!Object.keys(flow.syn).length) return 'Pull a fiber from any corner of an instrument to what it should play.'; if (!playing) return 'Press Play to hear the table.'; return 'Drag an effect beside another and it snaps on. Left comes first.'; }

// ---- where a finger is: a corner, a thing, the sun, a fiber, or the table ----
function place(id) { const q = Q[id], c = cat(id), p = see(q.x, q.y, q.lift), s = p[2], hw = c.hx * s, hh = c.hy * s * EY; return { x: p[0], y: p[1], s, hw, hh, dx: max(hw + 9, 47), up: max(hh + 7, 32), top: (c.kind === 'in' ? (c.model === 'pencil' ? 78 : 14) : 70) * s * EZ, t: p[3] }; }
function zones(id) { const p = place(id), my = p.y - (p.top - 0) * .18; return [0, 1, 2, 3].map((k) => [p.x + (k & 1 ? p.dx : -p.dx), my + (k & 2 ? -p.up : p.up)]); }
const RZ = 24;
function hit(x, y, pen) {
  let best = null, d = 1; for (const id in Q) { if (!S.objs[id]) continue; const p = place(id); if (p.t > .99) continue; zones(id).forEach((c, k) => { const e = hypot(x - c[0], y - c[1]) / RZ; if (e < d) { d = e; best = { at: 'corner', id, k }; } }); const top = p.y - max(p.hh * .6 + p.top, 26), bot = p.y + max(p.hh, 22), my = (top + bot) / 2, e = max(abs(x - p.x) / max(22, p.dx - RZ), abs(y - my) / ((bot - top) / 2)) * .97; if (e < d) { d = e; best = { at: 'thing', id }; } const wide = max(abs(x - p.x) / (p.hw + 2), abs(y - my) / ((bot - top) / 2)); if (wide < 1 && !best) { best = { at: 'thing', id }; d = 1; } }
  if (best) return best; const s = sun(); if (y < V.hor + 14 && hypot(x - s.x, y - s.y) < s.r + 12) return { at: 'sun', id: SUN };
  let f = null, m = pen ? 13 : 21; for (const r of ropes.values()) { const P = r.seen; if (!P) continue; for (let i = 1; i < P.length; i++) { const [ax, ay] = P[i - 1], [bx, by] = P[i], L = (bx - ax) ** 2 + (by - ay) ** 2 || 1, u = clamp(((x - ax) * (bx - ax) + (y - ay) * (by - ay)) / L, 0, 1), e = hypot(ax + (bx - ax) * u - x, ay + (by - ay) * u - y); if (e < m) { m = e; f = { at: 'fiber', r, u: (i - 1 + u) / (P.length - 1) }; } } }
  return f || { at: 'table' };
}
// what a fiber held at x, y would join: the thing it is over, or the nearest one that fits, from a fair way off
function aim(x, y, from) { let best = null; const s = sun(); if (from !== SUN && y < V.hor + 20 && hypot(x - s.x, y - s.y) < s.r + 46) best = [.5, SUN]; for (const id in Q) { if (id === from) continue; const p = place(id); if (p.t > .99) continue; const ex = max(0, abs(x - p.x) - p.hw - 10), ey = max(0, abs(y - (p.y - p.top * .4)) - p.hh - p.top * .5 - 10), d = hypot(ex, ey), ok = Rules.plan(S, from, id).ok; if (d > (ok ? 36 : 2)) continue; const c = hypot(x - p.x, y - p.y + p.top * .4) + (ok ? 0 : 14) + d * 2; if (!best || c < best[0]) best = [c, id]; } return best && best[1]; }

// ---- hands ----
const P = new Map();
const where = (e) => { const r = cv.getBoundingClientRect(); return [e.clientX - r.left, e.clientY - r.top]; };
function speed(p) { const now = p.when || performance.now(), h = p.h.filter((q) => now - q[2] < 110); if (h.length < 2) return [0, 0]; const a = h[0], b = h[h.length - 1], dt = max(.008, (b[2] - a[2]) / 1000); return now - b[2] > 70 ? [0, 0] : [(b[0] - a[0]) / dt, (b[1] - a[1]) / dt]; }
function down(e) {
  if (e.button) return; const [x, y] = where(e), pen = e.pointerType === 'pen', h = hit(x, y, pen), p = { x, y, x0: x, y0: y, t0: performance.now(), h: [[x, y, e.timeStamp]], at: h.at, id: h.id, k: h.k, r: h.r, u: h.u, pen, moved: 0 }; try { cv.setPointerCapture(e.pointerId); } catch (_) { /* a finger already gone */ } P.set(e.pointerId, p); quiet = 0;
  if (h.at === 'corner' || h.at === 'thing') Q[h.id].touch = 1; if (h.at === 'corner') Q[h.id].at = h.k;
  if (h.at === 'thing') { const c = Rules.chainOf(S, h.id); if (c && c.items.length > 1 && !locked) p.timer = setTimeout(() => { if (P.get(e.pointerId) === p && !p.mode) liftOut(p); }, 330); const u = unit(h.id); vel[u.id] = null; }
  if (h.at === 'table') { const other = [...P.values()].filter((q) => q.mode === 'pan' || (q.at === 'table' && !q.mode)); if (other.length === 2) { const [a, b] = other; a.mode = b.mode = 'pinch'; V.glide = null; a.w = touch(a.x, a.y); } else V.glide = null; }
  e.preventDefault();
}
function move(e) {
  const p = P.get(e.pointerId); if (!p) { if (e.pointerType === 'mouse') { const [x, y] = where(e), h = hit(x, y); cv.style.cursor = h.at === 'corner' || h.at === 'sun' ? 'crosshair' : h.at === 'thing' ? (locked ? 'crosshair' : 'grab') : h.at === 'fiber' ? 'pointer' : ''; } return; }
  const [x, y] = where(e), ox = p.x, oy = p.y; p.x = x; p.y = y; p.when = e.timeStamp; p.h.push([x, y, p.when]); if (p.h.length > 12) p.h.shift();
  if (!p.mode) { if (hypot(x - p.x0, y - p.y0) < (p.pen ? 4 : 8)) return; p.moved = 1; clearTimeout(p.timer); begin(p); }
  if (p.mode === 'drag') drag(p); else if (p.mode === 'pull') pull(p); else if (p.mode === 'pluck') pluck(p); else if (p.mode === 'blade') blade(p, ox, oy); else if (p.mode === 'pan') { const a = touch(ox, oy), b = touch(x, y); V.cx += a[0] - b[0]; V.cy += a[1] - b[1]; eye(); } else if (p.mode === 'pinch') pinch(p, ox, oy);
}
function begin(p) {
  if (p.at === 'corner' || p.at === 'sun' || (p.at === 'thing' && locked)) return startPull(p, p.id, p.k); if (p.at === 'thing') return startDrag(p); if (p.at === 'fiber' && !p.pen) { p.mode = 'pluck'; p.i = clamp(round(p.u * (p.r.n - 1)), 1, p.r.n - 2); return; }
  p.mode = p.pen ? 'blade' : 'pan'; if (p.pen) p.cuts = [];
}
function up(e) {
  const p = P.get(e.pointerId); if (!p) return; P.delete(e.pointerId); p.when = e.timeStamp; clearTimeout(p.timer); if (p.id && Q[p.id]) { Q[p.id].touch = 0; Q[p.id].at = undefined; } const off = e.type === 'pointercancel'; Sound.start();
  if (!p.mode) { if (!off) tap(p); return; }
  if (p.mode === 'drag') drop(p, off); else if (p.mode === 'pull') letGo(p, off); else if (p.mode === 'pluck') { const r = p.r; r.grab = null; r.still = 0; } else if (p.mode === 'blade') { if (p.cuts.length && !off) { let s = S; for (const id of p.cuts) s = Rules.cut(s, id).s; const t = p.cuts.length > 1 ? `${p.cuts.length} fibers cut.` : Rules.cut(S, p.cuts[0]).say; act(s); say(t); } } else if (p.mode === 'pan' && !still.matches) { const v = speed(p); if (hypot(...v) > 60) V.glide = [v[0], v[1]]; } else if (p.mode === 'pinch') for (const q of P.values()) if (q.mode === 'pinch') q.mode = 'pan';
}
let tapT = 0;
function tap(p) {
  if (p.at === 'fiber') { const r = Rules.sleep(S, p.r.id); act(r.s); return say(r.say); }
  if (p.at === 'table') { const now = performance.now(); if (now - tapT < 320) { all(); tapT = 0; } else tapT = now; return pick(null); }
  touchThing(p.id);
}
// one thing, then another: joined with one hand. What does not fit is simply picked instead
function touchThing(id) { if (sel && sel !== id && (sel === SUN || S.objs[sel])) { const a = sel, q = Rules.plan(S, a, id); if (q.ok) { joinUp(a, id, null, 'b'); return pick(null, lastSay) || say(lastJoin); } } if (sel === id) return pick(null); pick(id); if (Q[id]) { Q[id].vl = still.matches ? 0 : 150; } }

// moving things
function startDrag(p) { p.mode = 'drag'; p.before = p.before || snap(); const u = unit(p.id), q = Q[p.id], a = touch(p.x0, p.y0); p.off = [a[0] - q.x, a[1] - q.y]; p.u = u.id; p.from = [u.x, u.y]; q.touch = 1; }
function liftOut(p) { const q = Q[p.id]; p.before = snap(); const r = Rules.lift(S, p.id); set(r.s); startDrag(p); q.vl = 260; rings.push({ x: q.x, y: q.y, t: 0, c: cat(p.id).rgb }); say(`${Rules.name(S, p.id)} is out of its chain. Put it where you like.`); p.out = 1; }
function drag(p) {
  const u = unit(p.id); if (!u || !Q[p.id]) return; const w = touch(p.x, p.y), c = S.chains[u.id], i = c ? c.items.indexOf(p.id) : 0, x = w[0] - p.off[0], y = w[1] - p.off[1]; u.x = x - i * SLOT; u.y = y; const q = Q[p.id]; q.x = x; q.y = y; q.drag = 1; for (const o of c ? c.items : []) Q[o].up = 1; q.up = 1; quiet = 0;
  p.tray = p.x < V.tray - 20 && !CAT[S.objs[p.id].t].kind.startsWith('in'); document.body.classList.toggle('back', !!p.tray); slotAt = null; p.sunny = 0;
  if (c && !p.tray) { const s = sun(); if (cat(p.id).kind === 'fx' && p.y < V.hor + 30 && abs(p.x - s.x) < s.r + 20) { p.sunny = 1; const t = Rules.plan(S, p.id, SUN); say(t.say, { soft: 1 }); } else { const n = Rules.near(S, c.id, u.x, u.y, c.items.length); if (n) { slotAt = { ...n, n: c.items.length }; } } }
}
function drop(p, off) {
  const u = unit(p.id), q = Q[p.id]; document.body.classList.remove('back'); if (!u || !q) return; const c = S.chains[u.id], i = c ? c.items.indexOf(p.id) : 0; q.drag = 0; for (const o in Q) Q[o].up = 0; const at = slotAt, sunny = p.sunny; slotAt = null; const st = snap();
  if (off) { set(JSON.parse(p.before), { calm: 1 }); return; }
  if (p.tray) { let s = S; const ids = c ? [...c.items] : [p.id]; for (const o of ids) s = Rules.remove(s, o).s; const t = ids.length > 1 ? `${ids.length} things are back on the list.` : Rules.remove(S, p.id).say; act(s, { before: p.before }); return say(t); }
  if (sunny) { const a = Rules.join(S, p.id, SUN), k = a.s.chains[Rules.chainOf(a.s, p.id).id]; const w = touch(V.X, V.hor + V.T * .2); k.x = w[0] - (k.items.length - 1) * SLOT / 2; k.y = w[1]; act(a.s, { before: p.before, link: a.link, from: 'b' }); ring(p.id); return say(a.say); }
  // thrown: it goes on to where its speed would take it, and may reach a chain that way
  const v = speed(p), W0 = touch(p.x, p.y), W1 = touch(p.x + v[0] * .05, p.y + v[1] * .05), vx = (W1[0] - W0[0]) / .05, vy = (W1[1] - W0[1]) / .05, sp = hypot(vx, vy), go = min(1, 1500 / (sp || 1)) * (sp < 120 ? 0 : 1); let n = at; if (!n && c && go) n = Rules.near(S, c.id, u.x + vx * go * .14, u.y + vy * go * .14, c.items.length);
  if (n && c) { const r = Rules.snapAt(S, c.id, n.into, n.i); act(r.s, { before: p.before }); for (const o of c.items) Q[o].vl = 90; ring(p.id); thud(n.into); return say(r.say); }
  undo.push(p.before); if (undo.length > 80) undo.shift(); redo.length = 0; bar(); if (go && !still.matches) vel[u.id] = [vx * go, vy * go]; else settle(u.id); save(); if (p.out) say(Rules.tell(S, p.id));
}
const ring = (id) => { const q = Q[id]; if (q) rings.push({ x: q.x, y: q.y, t: 0, c: cat(id).rgb }); }, thud = (ch) => { for (const o of S.chains[ch] ? S.chains[ch].items : []) Q[o].vl += 70; };
const stopAll = () => { for (const k in vel) delete vel[k]; slotAt = target = null; for (const [, p] of P) { clearTimeout(p.timer); p.mode = 'done'; } for (const q of Object.values(Q)) q.drag = q.up = 0; };

// pulling fibers
function startPull(p, id, k = 1) {
  p.mode = 'pull'; p.from = id; const a = id === SUN ? sunAt() : corner(id, k), w = touch(p.x, p.y); p.rope = new Rope(a[0], a[1], a[0], a[1]); Object.assign(p.rope, { ea: id, eb: null, k: [k, 0], hold: 1, loose: 1, beads: [], id: 'x' }); p.rope.ends(a[0], a[1], w[0], w[1]); pick(null); held = p; }
function pull(p) {
  const id = aim(p.x, p.y, p.from), was = target && target.id; if (!id) { if (target) say(`Pull it to what ${p.from === SUN ? 'should sit over everything' : Rules.name(S, p.from) + ' should join'}.`, { soft: 1 }); target = null; slotAt = null; return; }
  if (id !== was) { const q = Rules.plan(S, p.from, id); target = { id, ok: q.ok, snap: q.snap }; slotAt = null; say(q.say, { soft: 1, no: !q.ok }); }
}
let lastJoin = '';
function joinUp(a, b, rope, from, before) {
  const r = Rules.join(S, a, b); if (!r.ok) return null; lastJoin = r.say;
  if (r.same) { const k = ropes.get(r.same); if (k) k.pulse = 1; if (rope) ends.push({ r: rope, fade: 1 }); say(r.say); return r; }
  if (r.melt) { if (rope) ends.push({ r: rope, fade: 1 }); Q[r.melt].beam = 1; say(r.say); return r; }
  if (r.snap) { act(r.s, { before }); if (rope) ends.push({ r: rope, fade: 1 }); for (const o of r.moved) Q[o].vl = 120; thud(r.snap); ring(r.moved[0]); say(r.say); return r; }
  // the fiber that was pulled becomes the link's own, the right way round
  const l = r.s.links.find((q) => q.id === r.link), same = l.a === a || (r.s.chains[l.a] && r.s.chains[l.a].items.includes(a)); if (rope && !same) rope.turn(); act(r.s, { before, rope, link: r.link, from: same ? 'b' : 'a' }); const k = ropes.get(r.link); if (k) k.from = same ? 'b' : 'a'; say(r.say); if (!playing) ping(l); return r;
}
function letGo(p, off) {
  const t = target; target = null; slotAt = null; held = null; const r = p.rope; r.hold = 0; if (t && t.ok && !off) { if (joinUp(p.from, t.id, r, 'b', p.before)) return; }
  if (p.gone) { act(p.gone.s, { before: p.before }); say(p.gone.say); } else if (t && !t.ok) say(Rules.plan(S, p.from, t.id).say, { no: 1 }); else say(hint(), { soft: 1 });
  r.ea = p.from; r.eb = null; const v = speed(p), a = touch(p.x, p.y), b = touch(p.x + v[0] * .03, p.y + v[1] * .03); reel(r); r.kick((b[0] - a[0]) / .03 * .6, (b[1] - a[1]) / .03 * .6, .2);
}
// taking hold of a fiber: it gives, it springs back, and pulled far enough its nearer end comes off in the hand
function pluck(p) {
  const r = p.r; if (!ropes.has(r.id)) { p.mode = 'done'; return; } const w = touch(p.x, p.y); r.grab = { i: p.i, x: w[0], y: w[1] }; r.still = 0; quiet = 0; const u = p.i / (r.n - 1), m = [lerp(r.a[0], r.b[0], u), lerp(r.a[1], r.b[1], u)], A = see(...m), B = see(w[0], w[1]); if (hypot(A[0] - B[0], A[1] - B[1]) < 96) return;
  const atA = u < .5 && r.ea !== SUN ? true : r.eb === SUN ? false : u < .5, keep = atA ? r.eb : r.ea; if (keep === SUN) return; p.before = snap(); const c = Rules.cut(S, r.id); p.gone = c; r.grab = null; const s = c.s, old = r; set(s, { keep: r }); if (atA) old.turn(); old.k = [atA ? old.k[1] : old.k[0], 0]; old.ea = keep; old.eb = null; old.hold = 1; old.loose = 1; old.beads = []; p.mode = 'pull'; p.from = keep; p.rope = old; p.id = keep; held = p; Q[keep].touch = 1; say('It came off. Put it on something else, or let it go.', { soft: 1 });
}
function blade(p, ox, oy) { for (const r of ropes.values()) { if (p.cuts.includes(r.id) || !r.seen) continue; for (let i = 1; i < r.seen.length; i++) { const [ax, ay] = r.seen[i - 1], [bx, by] = r.seen[i], d = (p.x - ox) * (by - ay) - (p.y - oy) * (bx - ax); if (!d) continue; const s = ((ax - ox) * (by - ay) - (ay - oy) * (bx - ax)) / d, t = ((ax - ox) * (p.y - oy) - (ay - oy) * (p.x - ox)) / d; if (s >= 0 && s <= 1 && t >= 0 && t <= 1) { p.cuts.push(r.id); r.cutAt = 1; break; } } } }

// the eye moves
function eye() { V.z = clamp(V.z, .42, 2.4); quiet = 0; const s = sunAt(); if (V.sun) { const dx = s[0] - V.sun[0], dy = s[1] - V.sun[1]; for (const r of ropes.values()) { if (r.eb === SUN) r.shift(dx, dy, (u) => u); } if (held && held.from === SUN) held.rope.shift(dx, dy, (u) => 1 - u); } V.sun = s; }
function zoomAt(x, y, k) { const a = touch(x, y); V.z = clamp(V.z * k, .42, 2.4); const b = touch(x, y); V.cx += a[0] - b[0]; V.cy += a[1] - b[1]; eye(); }
function pinch(p, ox, oy) { const o = [...P.values()].find((q) => q !== p && q.mode === 'pinch'); if (!o) return; const d0 = hypot(ox - o.x, oy - o.y), d1 = hypot(p.x - o.x, p.y - o.y); const m0 = touch((ox + o.x) / 2, (oy + o.y) / 2); V.z = clamp(V.z * d1 / max(20, d0), .42, 2.4); const m1 = touch((p.x + o.x) / 2, (p.y + o.y) / 2); V.cx += m0[0] - m1[0]; V.cy += m0[1] - m1[1]; eye(); }
function all(now) { const ids = Object.keys(S.objs); let x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9; for (const id of ids) { const [x, y] = home(id), c = cat(id); x0 = min(x0, x - c.hx); x1 = max(x1, x + c.hx); y0 = min(y0, y - c.hy - 30); y1 = max(y1, y + c.hy + (c.model === 'pencil' ? 60 : 30)); } const top = vOf(.86), z = clamp(min((V.w - V.tray - 40) / ((x1 - x0) * .78), (top - vOf(.085)) / (y1 - y0)), .42, 1.25); V.go = { z, cx: (x0 + x1) / 2, cy: y1 - (top - V.V0) / z }; V.glide = null; if (now || still.matches) { Object.assign(V, V.go); V.go = null; eye(); } }

// ---- what slides, bumps and comes to rest ----
function box(u) { const c = S.chains[u.id], k = c ? c.items : [u.id], h = cat(k[0]); return { x: u.x + (k.length - 1) * SLOT / 2, y: u.y, hx: h.hx + (k.length - 1) * SLOT / 2 + 5, hy: h.hy + 6 }; }
const units = () => [...Object.values(S.chains), ...Object.values(S.objs).filter((o) => !['fx', 'note'].includes(CAT[o.t].kind))];
function settle(id) { let moved = false; for (let k = 0; k < 24; k++) { const u = S.chains[id] || S.objs[id]; if (!u) return; const a = box(u); let w = null; for (const o of units()) { if (o.id === id) continue; const b = box(o), px = a.hx + b.hx - abs(a.x - b.x), py = a.hy + b.hy - abs(a.y - b.y); if (px > .01 && py > .01 && (!w || min(px, py) > w.d)) w = { d: min(px, py), px, py, b }; } if (!w) break; moved = true; if (w.px < w.py) u.x += (a.x < w.b.x ? -1 : 1) * (w.px + 1); else u.y += (a.y < w.b.y ? -1 : 1) * (w.py + 1); } return moved; }
function slide(dt) {
  for (const id in vel) { const v = vel[id], u = S.chains[id] || S.objs[id]; if (!v || !u) { delete vel[id]; continue; } quiet = 0; u.x += v[0] * dt; u.y += v[1] * dt; const f = exp(-dt * 5.2); v[0] *= f; v[1] *= f; const a = box(u);
    for (const o of units()) { if (o.id === id) continue; const b = box(o), px = a.hx + b.hx - abs(a.x - b.x), py = a.hy + b.hy - abs(a.y - b.y); if (px <= 0 || py <= 0) continue; const ax = px < py ? 0 : 1, s = ax ? (a.y < b.y ? -1 : 1) : (a.x < b.x ? -1 : 1), q = v[ax]; if (ax) u.y += s * py; else u.x += s * px; if (q * s < 0) { const w = vel[o.id] = vel[o.id] || [0, 0]; if (!locked) w[ax] += q * .38; v[ax] = -q * .45; const first = S.chains[o.id] ? S.chains[o.id].items[0] : o.id; if (abs(q) > 160) { Q[first].vl += 60; rings.push({ x: (a.x + b.x) / 2, y: (a.y + b.y) / 2, t: .15, c: cat(first).rgb }); } } }
    if (hypot(...v) < 9) { delete vel[id]; settle(id); save(); } }
}
const spring = (x, v, to, resp, damp, dt) => { const w = TAU / resp, a = -w * w * (x - to) - 2 * damp * w * v; v += a * dt; return [x + v * dt, v]; };
function physics(dt) {
  slide(dt); for (const id in Q) { const q = Q[id], [hx, hy] = home(id), ox = q.x, oy = q.y;
    if (still.matches) { if (!q.drag) { q.x = hx; q.y = hy; } q.lift = 0; q.lx = q.ly = 0; }
    else { if (!q.drag) { const far = vel[unit(id).id], r = far ? .05 : .26; if (far) { q.x = hx; q.y = hy; q.vx = q.vy = 0; } else { [q.x, q.vx] = spring(q.x, q.vx, hx, r, .8, dt); [q.y, q.vy] = spring(q.y, q.vy, hy, r, .8, dt); if (abs(q.x - hx) + abs(q.y - hy) < .05 && abs(q.vx) + abs(q.vy) < .6) { q.x = hx; q.y = hy; q.vx = q.vy = 0; } } }
      [q.lift, q.vl] = spring(q.lift, q.vl, q.up ? 16 : 0, .3, .55, dt); if (q.lift < 0) { q.lift = 0; q.vl *= -.35; } if (!q.up && q.lift < .05 && abs(q.vl) < 2) q.lift = q.vl = 0;
      const sx = (q.x - ox) / dt, sy = (q.y - oy) / dt; q.sx = lerp(q.sx || 0, sx, .1); q.sy = lerp(q.sy || 0, sy, .1); [q.lx, q.wx] = spring(q.lx, q.wx || 0, clamp(q.sx * -.00042, -.42, .42), .34, .32, dt); [q.ly, q.wy] = spring(q.ly, q.wy || 0, clamp(q.sy * -.00042, -.42, .42), .34, .32, dt); if (abs(q.lx) + abs(q.ly) + abs(q.wx) + abs(q.wy) < .002) q.lx = q.ly = q.wx = q.wy = 0; }
  }
  const S0 = sunAt(); busy.clear(); for (const r of ropes.values()) { const k = r.k = corners(r.ea, r.eb, r.k); for (const q of [r.ea + k[0], r.eb + k[1]]) busy.set(q, (busy.get(q) || 0) + 1); const a = corner(r.ea, k[0]), b = r.eb === SUN ? S0 : corner(r.eb, k[1]); r.za = a[2] || 3; r.zb = b[2] || 2; const e = r.soft = (r.soft || 1) * exp(-dt * 9); if (r.la !== k[0] || r.lb !== k[1]) { if (r.la !== undefined) { r.from0 = [r.a[0] - a[0], r.a[1] - a[1], r.b[0] - b[0], r.b[1] - b[1]]; r.soft = 1; } r.la = k[0]; r.lb = k[1]; } const o = r.from0 && r.soft > .01 ? r.from0.map((q) => q * r.soft) : [0, 0, 0, 0]; r.ends(a[0] + o[0], a[1] + o[1], b[0] + o[2], b[1] + o[3]); if (still.matches) r.flat(); else r.step(dt); }
  if (held) { const r = held.rope, a = r.ea === SUN ? S0 : corner(r.ea, r.k[0]); let b = touch(held.x, held.y); if (target) { b = target.id === SUN ? S0 : target.ok ? corner(target.id, corners(r.ea, target.id)[1]) : b; } const m = target && target.ok && !still.matches ? .22 : 1; r.za = a[2] || 2; r.zb = 10; r.ends(a[0], a[1], lerp(r.b[0], b[0], m), lerp(r.b[1], b[1], m)); if (still.matches) r.flat(); else r.step(dt); }
  for (let i = ends.length; i--;) { const e = ends[i], r = e.r; if (e.fade !== undefined) { e.fade -= dt * 5; if (e.fade <= 0) ends.splice(i, 1); continue; } const k = r.anchor; if (k === SUN) r.ends(...S0, 0, 0); else if (Q[k]) { const a = corner(k, r.k1 || 0); r.ends(a[0], a[1], 0, 0); } r.step(dt); if (r.rest < 5) { ends.splice(i, 1); if (Q[k]) { const a = corner(k, r.k1 || 0); rings.push({ x: a[0], y: a[1], t: .55, c: cat(k).rgb, r: 30 }); } } }
}

// ---- the music: each instrument's part goes out a little ahead of time, by the fibers as they are then ----
let routes = []; function parts() { routes = []; for (const o of Object.values(S.objs)) { const k = CAT[o.t].kind; if (k === 'syn') for (const r of flow.route[o.id] || []) { const mods = r.via ? S.chains[r.via].items.map((i) => S.objs[i].t) : []; routes.push({ key: r.from + '>' + o.id + (r.via || ''), who: r.from, to: o.id, via: r.via, l: Song.part(r.from, mods, o.t) }); } if (o.t === 'punch') for (const l of S.links) if (l.k === 'steer' && l.b === o.id && !l.off) routes.push({ key: l.id, who: l.a, to: o.id, l: Song.part(l.a, [], 'punch') }); } }
let sent = 0, serial = 100; const sounding = [], wait = [];
function beat() { return playing ? (Sound.now() - Sound.t0) * Song.BPM / 60 : 0; }
function ahead() {
  if (!playing) return; const now = Sound.now(), a = max(0, sent), b = (now + .16 - Sound.t0) * Song.BPM / 60; if (b <= a) return; const out = [], sr = Sound.ctx ? Sound.ctx.sampleRate : 48000, L = Song.LEN;
  for (const r of routes) for (let c = floor(a / L); c <= floor(b / L); c++) for (const q of r.l) { const at = c * L + q[0]; if (at < a || at >= b) continue; const t = Sound.t0 + at * 60 / Song.BPM, id = serial++, f = round(t * sr); out.push([f, r.to, 1, id, q[1], q[3]]); out.push([f + round(q[2] * 60 / Song.BPM * sr), r.to, 2, id, 0, 0]); wait.push({ t, r, n: q[1], v: q[3] }); sounding.push({ id, to: r.to, who: r.who, t, end: t + q[2] * 60 / Song.BPM }); }
  sent = b; Sound.send(out);
}
function seen(r, n, v) { const q = Q[r.to]; if (!q) return; const c = CAT[S.objs[r.who].t].rgb; if (r.via) { for (const l of S.links) if ((l.k === 'notes' && l.a === r.who && l.b === r.via)) sendNote(l.id, c, v); setTimeout(() => { for (const l of S.links) if (l.k === 'feed' && l.a === r.via && l.b === r.to) sendNote(l.id, c, v); }, 90); for (const i of S.chains[r.via] ? S.chains[r.via].items : []) Q[i].hit = 1; } else for (const l of S.links) if (l.a === r.who && l.b === r.to) sendNote(l.id, c, v); q.hit = max(q.hit, .5 + v * .5); q.n = n; }
function sendNote(id, c, v) { const r = ropes.get(id); if (r && r.fill >= 1) { r.beads.push({ u: 0, c, v }); if (r.beads.length > 10) r.beads.shift(); } }
function toggle() { if (!playing) { Sound.start(); playing = true; sent = 0; Sound.play(Sound.now() + .12); } else { playing = false; Sound.play(-1); sounding.length = wait.length = 0; } bar(); pick(sel); }
// a short note when a fiber completes a way, so that the join is heard even while the table is still
function ping(l) { const ys = l.k === 'play' ? [l.b] : l.k === 'notes' ? S.links.filter((q) => q.k === 'feed' && q.a === l.b).map((q) => q.b) : l.k === 'feed' ? [l.b] : l.k === 'sound' ? [l.a] : []; for (const y of ys) { if (!(flow.syn[y] || []).length) continue; const r = routes.find((q) => q.to === y); if (!r) continue; const go = () => { if (playing || !S.objs[y]) return; const t = Sound.now() + .03, sr = Sound.ctx ? Sound.ctx.sampleRate : 48000, out = []; r.l.slice(0, 4).forEach((q, i) => { const id = serial++, f = round((t + i * .13) * sr); out.push([f, y, 1, id, q[1], .7], [f + round(.5 * sr), y, 2, id, 0, 0]); setTimeout(() => seen(r, q[1], .7), i * 130); }); Sound.send(out); }; let k = 0; const w = () => { if (Sound.fail || Sound.have[y] === 2) setTimeout(go, 260); else if (k++ < 30) setTimeout(w, 120); }; w(); } }
// what an instrument joined to an effect or to another instrument moves, many times a second
let moveN = 0; function steer() { if (!playing || ++moveN % 3) return; const b = beat() % Song.LEN; for (const l of S.links) { if (l.k === 'give' && !l.off) { const r = ropes.get(l.id), w = Sound.lv[l.a], z = w ? clamp(w[0] * 2.6, 0, 1) : 0; if (r) r.val = lerp(r.val || 0, z, .5); for (const s of sounding) if (s.to === l.b) { Sound.say(s.to, [4, s.id, 0, z]); Sound.say(s.to, [5, s.id, 0, z * 1.6 - .8]); } continue; } if (l.k !== 'steer' || l.off) continue; const f = Song.hands(S.objs[l.a].t, b).sort((p, q) => q.z - p.z)[0], r = ropes.get(l.id); if (!r) continue; const x = f ? f.x : 0, y = f ? f.y || sin(b * .8) * .6 : 0, z = f ? f.z : 0; r.val = lerp(r.val || 0, z, .25); const q = Q[l.b]; if (!q) continue; q.px = lerp(q.px || 0, x || sin(b * .5) * .8, .12); q.py = lerp(q.py || 0, y, .12);
  const m = MODS[S.objs[l.b].t]; if (m) (m.move || []).forEach(([i, lo, hi, log], k) => { const u = clamp(.5 + (k ? q.py : q.px) * .5, 0, 1); Sound.say(l.b, [6, 0, i, log ? lo * (hi / lo) ** u : lo + (hi - lo) * u]); }); else for (const s of sounding) if (s.who === l.b) { Sound.say(s.to, [3, s.id, 0, q.px * .9 * z]); Sound.say(s.to, [5, s.id, 0, q.py]); Sound.say(s.to, [4, s.id, 0, z]); } } }

// ---- the picture ----
const stars = Array.from({ length: 90 }, (_, i) => [(sin(i * 127.1) * 43758.5 % 1 + 1) % 1, (sin(i * 311.7) * 23421.6 % 1 + 1) % 1, .2 + (i * 7 % 10) / 16]), SKY = [hex('#0A0620'), hex('#2B0E4E'), hex('#7A1F6C')], SUNC = [hex('#FFE27A'), hex('#FF9A54'), hex('#FF4F8E'), hex('#B23CC8')];
let bands = new Float32Array(16), smooth = new Float32Array(16), loud = 0, T = 0;
function sky() {
  const h = V.hor, w = V.w, k = (c, a) => Light.k(c, a), q = (y0, y1, a, b) => G.face([Object.assign([0, y0], { k: k(a, 1) }), Object.assign([w, y0], { k: k(a, 1) }), Object.assign([w, y1], { k: k(b, 1) }), Object.assign([0, y1], { k: k(b, 1) })], a, 1, 1); q(0, h * .55, SKY[0], SKY[1]); q(h * .55, h, SKY[1], SKY[2]);
  for (const s of stars) G.dot(s[0] * w, s[1] * h * .8, 2.4, WHITE, s[2] * (.7 + .3 * sin(T * .6 + s[0] * 40)) * (1 - s[1] * .7), .8);
  // the sun is the sound going out: its stripes are the tones in it, low ones at the bottom
  const o = sun(), R = o.r * (1 + loud * .03), hot = (target && target.id === SUN) || [...P.values()].some((p) => p.sunny) ? 1 : (held || sel) && canSun ? .55 : 0; G.pool(o.x, h - 2, R * 3.1, R * 2, SUNC[2], .32 + loud * .35 + hot * .25); const n = 15; for (let i = 0; i < n; i++) { const a = i / n, b = (i + 1) / n, v = smooth[i], gap = a < .62 ? (.52 - a * .78) * (1 - v * .95) : 0, y0 = h - a * R * 1.42 + R * .42 * 0, y1 = h - (b - gap / n) * R * 1.42, half = (y) => { const d = (y - (h - R * .42)) / R; return d * d < 1 ? sqrt(1 - d * d) * R : 0; }, c = a < .33 ? mix(SUNC[3], SUNC[2], a * 3) : a < .66 ? mix(SUNC[2], SUNC[1], a * 3 - 1) : mix(SUNC[1], SUNC[0], a * 3 - 2), m = 3; for (let j = 0; j < m; j++) { const A = lerp(y0, y1, j / m), B = lerp(y0, y1, (j + 1) / m); G.face([[o.x - half(A), A], [o.x + half(A), A], [o.x + half(B), B], [o.x - half(B), B]], mix(c, WHITE, v * .35 + hot * .12), 1, 1); } }
  if (hot) { const p = []; for (let i = 0; i <= 40; i++) { const a = PI * i / 40 * 1.28 - PI * .14, r = R + 9 + hot * 3; p.push([o.x + cos(a) * r, h - R * .42 - sin(a) * r]); } for (let i = 1; i < p.length; i++) if (p[i][1] < h && p[i - 1][1] < h) G.line(...p[i - 1], ...p[i], SUNC[0], .5 + hot * .7, 1.5, 9); }
  // hills: the same tones as a ridge, left and right
  for (const s of [-1, 1]) { const N = 15, top = [], mid = []; for (let i = 0; i <= N; i++) { const u = i / N, x = o.x + s * (R * 1.25 + u * (w * .62)), e = sin(u * PI * .5), z = (.16 + .42 * abs(sin(i * 2.3 + s)) * e + .22 * abs(sin(i * 5.1)) * e) * h * .62 * (.35 + .65 * e) + smooth[min(15, i)] * h * .26; top.push([x, h - z]); mid.push([x + s * 11, h - z * .42]); } for (let i = 1; i <= N; i++) G.face([top[i - 1], top[i], [top[i][0], h], [top[i - 1][0], h]], [.05, .02, .12], .94, 1); for (let i = 0; i <= N; i++) { const c = mix(hex2.pink, hex2.cyan, i / N), v = .36 + smooth[min(15, i)] * .42; if (i) { G.line(...top[i - 1], ...top[i], c, v + .15, 1.2, 6); G.line(...mid[i - 1], ...mid[i], c, v * .55, 1, 4); G.line(...top[i - 1], ...mid[i], c, v * .45, 1, 3); } G.line(...top[i], ...mid[i], c, v * .6, 1, 3); G.line(...mid[i], top[i][0], h, c, v * .4, 1, 3); } }
}
const hex2 = { pink: hex('#FF4FA3'), cyan: hex('#36D9FF'), vio: hex('#6A4BFF'), blue: hex('#2C5BD8') };
function ground() {
  const h = V.hor, w = V.w, k = Light.k, far = [.17, .045, .25], near = [.028, .016, .07], y1 = h + V.T * .42; G.face([Object.assign([0, h], { k: k(far, 1) }), Object.assign([w, h], { k: k(far, 1) }), Object.assign([w, y1], { k: k([.058, .024, .125], 1) }), Object.assign([0, y1], { k: k([.058, .024, .125], 1) })], far, 1, 1); G.face([Object.assign([0, y1], { k: k([.058, .024, .125], 1) }), Object.assign([w, y1], { k: k([.058, .024, .125], 1) }), Object.assign([w, V.h], { k: k(near, 1) }), Object.assign([0, V.h], { k: k(near, 1) })], near, 1, 1);
  G.pool(V.X, h, 300 + loud * 120, 120, SUNC[2], .25 + loud * .25);
  const step = V.z < .62 ? 200 : 100, [, yb] = touch(0, V.h), col = (t) => mix(hex2.blue, hex2.pink, clamp(t * 1.25 - .15, 0, 1)), hw = V.w / .7 / V.z * .62 + 200, a0 = .5;
  for (let y = floor(yb / step) * step; ; y += step) { const p = see(0, y), t = p[3]; if (t >= .995) break; const big = round(y / step) % 4 === 0; G.line(0, p[1], w, p[1], col(t), (big ? .62 : .34) * a0 * (t > .9 ? 1 - (t - .9) * 5 : 1), big ? 1.3 : 1, 5); }
  for (let x = floor((V.cx - hw) / step) * step; x < V.cx + hw; x += step) { const a = [V.X + (x - V.cx) * V.z, V.h], b = [V.X + (x - V.cx) * V.z * .7, h], big = round(x / step) % 4 === 0; G.line(...a, ...b, hex2.blue, (big ? .6 : .32) * a0, big ? 1.3 : 1, 5, (big ? .85 : .5) * a0); }
  G.line(0, h, w, h, hex2.pink, .95, 1.6, 12);
}
let canSun = 0;
const layers = []; let nl = 0, ys = null;   // which objects stand before a piece of fiber, and which behind
function lay(y, top, ...a) { if (top) return a.length > 9 ? G.piece(...a) : G.line(...a); let i = 0; while (i < nl && ys[i] > y) i++; layers[i].push(a); }
// a fiber: a dark sleeve, and in it one strand of light for each instrument whose playing passes through
function fiber(r, o = {}) {
  const { n } = r, P0 = [], za = r.za || 3, zb = r.zb || 3; for (let i = 0; i < n; i++) { const u = i / (n - 1), q = see(r.x[i], r.y[i], lerp(za, zb, u) + sin(u * PI) * 9); q[3] = r.y[i]; P0.push(q); }
  const P = [], sub = 3; for (let i = 0; i < n - 1; i++) { const a = P0[max(0, i - 1)], b = P0[i], c = P0[i + 1], d = P0[min(n - 1, i + 2)]; for (let j = 0; j < sub; j++) { const t = j / sub, t2 = t * t, t3 = t2 * t, f = (k) => .5 * (2 * b[k] + (c[k] - a[k]) * t + (2 * a[k] - 5 * b[k] + 4 * c[k] - d[k]) * t2 + (3 * b[k] - a[k] - 3 * c[k] + d[k]) * t3); P.push([f(0), f(1), b[2] + (c[2] - b[2]) * t, b[3] + (c[3] - b[3]) * t]); } } P.push(P0[n - 1].slice()); r.seen = P; const top = !r.link; if (r.link && r.eb === SUN && see(r.a[0], r.a[1])[3] > .96) return;
  const l = r.link, M = P.length, A = o.a === undefined ? 1 : o.a; let cols = [], wave = null, lv = 0, lean = l && (l.k === 'steer' || l.k === 'give');
  if (l) { if (l.k === 'sound') { cols = flow.syn[l.a] || []; const q = Sound.lv[l.a]; if (q) { lv = q[0]; wave = q[1]; } } else if (l.k === 'out') { cols = flow.chain[l.a] || []; const c = S.chains[l.a], q = c && Sound.lv[c.items[c.items.length - 1]]; if (q) { lv = q[0]; wave = q[1]; } } else if (l.k === 'feed') cols = flow.chain[l.a] || []; else cols = [l.a]; cols = cols.map((i) => CAT[S.objs[i].t].rgb); } else cols = [r.ea === SUN ? SUNC[1] : S.objs[r.ea] ? (r.tint = cat(r.ea).rgb) : r.tint || DIM];
  const off = l && l.off, idle = !cols.length || off, fill = r.fill === undefined ? 1 : r.fill, back = r.from === 'b', pulse = r.pulse || 0, s = clamp(P[M >> 1][2], .55, 1.5), step = held && held.rope !== r ? .5 : 1, al = A * step; if (!cols.length) cols = [DIM];
  const k = cols.length, thick = (1.7 + pulse * 2.6) * s, live = clamp(lv * 2.4, 0, 1);
  const N = P.map((_, i) => { const a = P[max(0, i - 1)], b = P[min(M - 1, i + 1)], dx = b[0] - a[0], dy = b[1] - a[1], d = hypot(dx, dy) || 1; return [-dy / d, dx / d]; });
  for (let i = 1; i < M; i++) { const a = P[i - 1], b = P[i], m = N[i - 1], w = N[i]; lay(b[3], top, a[0], a[1], m[0], m[1], b[0], b[1], w[0], w[1], k > 1 ? mix(cols[0], cols[k - 1], i / M) : cols[0], (off ? .1 : k > 1 ? .14 : .2) * al + pulse * .25, (5.2 + k * 1.7) * s, 7 * s); }
  for (let c = 0; c < k; c++) { let px = 0, py = 0; for (let i = 0; i < M; i++) { const w = N[i], m = N[max(0, i - 1)], u = i / (M - 1), end = sin(u * PI), ph = u * 13 + c * TAU / k, side = (k > 1 ? sin(ph) * (1.6 + k * .9) * s * min(1, end * 4) : 0) + (wave && wave.length ? wave[(i * 2 + c * 5) % 24] * clamp(20 / (lv * 30 + 1), 2, 15) * end * s * 2.2 : 0), x = P[i][0] + w[0] * side, y = P[i][1] + w[1] * side;
    if (i) { const on = (back ? 1 - u : u) <= fill, head = fill < 1 ? exp(-abs((back ? 1 - u : u) - fill) * 16) : 0, dash = lean ? (.5 + .5 * sin(u * r.long / 9 - (still.matches ? 0 : T * (2 + (r.val || 0) * 9)))) ** 2 : 1, front = k > 1 ? .62 + .38 * cos(ph) : 1; let v = idle ? .36 : !on ? .14 : (.72 + live * .6 + (r.val || 0) * .5) * (lean ? .25 + dash * .9 : 1) * front; if (off) v = i % 4 < 2 ? .3 : .05; v = v * al + pulse * .9 + head * 1.6; lay(P[i][3], top, px, py, m[0], m[1], x, y, w[0], w[1], head > .3 ? mix(cols[c], WHITE, head * .6) : cols[c], v, thick * (k > 1 ? .62 : 1), ((k > 1 ? 3.5 : 6) + live * (k > 1 ? 2 : 5) + pulse * 10 + head * 10) * s); } px = x; py = y; } }
  const at = (u) => { const q = clamp(u, 0, 1) * (M - 1), i = min(M - 2, q | 0), t = q - i; return [lerp(P[i][0], P[i + 1][0], t), lerp(P[i][1], P[i + 1][1], t), P[i][3]]; }; r.long = 0; for (let i = 1; i < M; i++) r.long += hypot(P[i][0] - P[i - 1][0], P[i][1] - P[i - 1][1]);
  for (const b of r.beads || []) { const p = at(b.u), q = at(b.u - 14 / (r.long + 1)); lay(p[2], top, q[0], q[1], p[0], p[1], mix(b.c, WHITE, .45), 1.5 * al, (3 + b.v * 2.4) * s, 12 * s); }
  // those who asked for less movement see by an arrowhead which way it goes
  if (still.matches && l && !off) { const p = at(.56), q = at(.5), d = atan2(p[1] - q[1], p[0] - q[0]); for (const e of [2.5, -2.5]) lay(p[2], top, p[0], p[1], p[0] + cos(d + e) * 9 * s, p[1] + sin(d + e) * 9 * s, cols[0], 1, 1.8, 5); }
  if (r.loose || o.end) { const e = P[M - 1]; G.dot(e[0], e[1], 17, cols[0], 1.1, 4); } if (r.cutAt) { r.cutAt -= .05; }
}
const { atan2 } = Math;
// the way of a sound that no fiber carries: straight over the table to the sun, or to what sits over everything
function beam(x, y, c, lv, hotter, to) { const a = see(x, y), b = to ? see(...to) : [V.X, V.hor], v = .1 + clamp(lv * 2, 0, .75) + hotter, N = 14; for (let i = 0; i < N; i++) { const u = i / N, w = (i + 1) / N, f = still.matches ? .5 : .5 + .5 * sin(u * 16 - T * 5); G.line(lerp(a[0], b[0], u), lerp(a[1], b[1], u), lerp(a[0], b[0], w), lerp(a[1], b[1], w), c, v * (.45 + f * .7), 1.2 + lv * 2, 7); } }
const far = (t) => clamp((.985 - t) / .07, 0, 1);
function foot(id, q, lit, fit, dim) {   // its place on the table: four corners, and a pool of the light that reaches it
  const c = cat(id), cols = c.kind === 'in' ? [c.rgb] : (c.kind === 'syn' ? flow.syn[id] : flow.chain[Rules.chainOf(S, id).id] || []) || [], col = cols.length ? (typeof cols[0] === 'string' ? cols.map((i) => CAT[S.objs[i].t].rgb) : cols) : []; const p = see(q.x, q.y), e = c.hx * p[2], f = c.hy * p[2] * EY; dim *= far(p[3]); if (dim < .01) return;
  col.forEach((k, i) => G.pool(p[0] + (i - (col.length - 1) / 2) * e * .7, p[1], e * 1.35, f * 1.45, k, (.15 + q.lv * .6 + q.hit * .12) * dim));
  const on = sel === id, o = q.open * 9 + (on ? 5 : 0), L = 15, b = (on ? 1.15 : fit ? .95 + .2 * sin(T * 6) * !still.matches : .42) * dim, C = on ? mix(c.rgb, WHITE, .5) : c.rgb;
  for (let k = 0; k < 4; k++) { const sx = k & 1 ? 1 : -1, sy = k & 2 ? 1 : -1, x = q.x + sx * (c.hx + o), y = q.y + sy * (c.hy + o), m = see(x, y), u = see(x - sx * L, y), w = see(x, y - sy * L), hot = q.at === k ? 1 : 0; G.line(u[0], u[1], m[0], m[1], C, b + hot, 1.5 + hot, 6 + hot * 8); G.line(w[0], w[1], m[0], m[1], C, b + hot, 1.5 + hot, 6 + hot * 8); if (hot || fit) G.dot(m[0], m[1], 10 + hot * 12, C, hot ? 1.3 : .6, 2 + hot * 2); }
}
function thing(id, q, dim) {
  const c = cat(id), p = see(q.x, q.y), s = p[2] * (q.born < 1 ? .3 + .7 * q.born : 1); dim *= far(p[3]); if (dim < .01) return; const b = playing ? beat() % Song.LEN : -9, fed = c.kind === 'in' || (c.kind === 'syn' ? (flow.syn[id] || []).length : (flow.chain[Rules.chainOf(S, id).id] || []).length), f = c.kind === 'in' && playing ? Song.hands(S.objs[id].t, b) : [];
  const a = { t: still.matches ? 1.7 : T + q.seed, l: q.lv, on: fed && (playing || q.hit > .02 || q.lv > .01) ? 1 : 0, h: still.matches ? 0 : q.hit, n: q.n, p: q.px, f: [], keys: null, str: null, b: ['organ', 'blocks', 'prism'].includes(c.model) && q.lv > .01 ? spread(id, q) : null };
  if (c.model === 'pad') a.f = f; else if (c.model === 'keys') { a.keys = {}; for (const k of f) a.keys[((k.n - 48) % 24 + 24) % 24] = k.z > .05 ? 1 : 0; } else if (c.model === 'pencil') { a.str = []; a.f = f.map((k, i) => ({ ...k, y: .1 + .5 * sin(T * .7 + i) })); for (const k of f) a.str[clamp(round((k.x * 60 + 50) / 20), 0, 5)] = k.z; }
  const v = (fed ? .74 + q.lv * .34 + q.hit * .18 : .56) * clamp(.5 + s * .62, .6, 1) * (sel === id || (target && target.id === id) ? 1.3 : 1) * dim, glow = 5 + q.lv * 6 + q.hit * 2; W.start(p[0], p[1], s, c.kind === 'in' ? 0 : -.35, q.lx, q.ly, q.lift); MODEL[c.model](W, a);
  const col = c.rgb; for (const r of W.done()) { for (const F of r.fill) G.face(F, INK, .93 * min(1, dim * 2.2)); if (r.face) for (const F of r.fill) G.face(F, col, .32 * r.face * dim, 0); for (const l of r.L) G.line(l[0], l[1], l[2], l[3], col, l[4] * v, clamp(1.35 * r.w * (s ** .5), .9, 3), glow * clamp(s, .7, 1.4)); }
  if (!locked || q.bead > .02) { const g = W.at(...GRIP[c.model]); q.bead = lerp(q.bead === undefined ? 1 : q.bead, locked ? 0 : q.touch || q.drag ? 1.4 : 1, still.matches ? 1 : .3); bead(g[0], g[1], clamp(4.7 * s, 3.4, 9) * q.bead, min(1, dim * 1.6)); }
}
// the amber bead: flat, with a dark edge, and the only thing on the table of this colour that gives no light
// (its look is being drawn anew: what it will be goes in bead() below and nowhere else. Where it sits, when it grows and when it is gone stay)
const AMBER = hex('#F7C14A'), disc = (x, y, r) => Array.from({ length: 14 }, (_, i) => [x + cos(i / 14 * TAU) * r, y + sin(i / 14 * TAU) * r]);
function bead(x, y, r, a) { G.face(disc(x, y, r + 1.9), INK, a); G.face(disc(x, y, r), AMBER, a); }
const spread = (id, q) => { const w = Sound.lv[id] && Sound.lv[id][1], b = q.b = q.b || new Float32Array(24); for (let i = 0; i < 24; i++) b[i] = lerp(b[i], w && w.length ? min(1, abs(w[i % w.length]) * 5) : 0, .18); return b; };
function rail(c) { if (c.items.length < 2) return; const f = (flow.chain[c.id] || []).length, col = f ? CAT[S.objs[flow.chain[c.id][0]].t].rgb : DIM, a = Q[c.items[0]], b = Q[c.items[c.items.length - 1]]; const p = see(a.x - 46, a.y - 52), q = see(b.x + 46, b.y - 52); G.line(p[0], p[1], q[0], q[1], col, f ? .8 : .45, 1.6, 6); for (let i = 1; i < c.items.length; i++) { const l = Q[c.items[i - 1]], r = Q[c.items[i]], m = see((l.x + r.x) / 2, (l.y + r.y) / 2 - 52), w = 6 * m[2], k = f ? 1.1 : .7; G.line(m[0] - w, m[1] - w, m[0] + w * .6, m[1], col, k, 2, 7); G.line(m[0] - w, m[1] + w, m[0] + w * .6, m[1], col, k, 2, 7); } }

let old = 0, acc = 0, steps = 0, cost = 0; const costs = [];
function frame(ms) {
  requestAnimationFrame(frame); const t0 = performance.now(), dt = min(.05, (ms - old) / 1000 || .016); old = ms; T += dt; if (V.go) { const k = 1 - exp(-dt * 9), g = V.go; V.z = lerp(V.z, g.z, k); V.cx = lerp(V.cx, g.cx, k); V.cy = lerp(V.cy, g.cy, k); eye(); if (abs(V.z - g.z) < .001 && abs(V.cx - g.cx) + abs(V.cy - g.cy) < .3) V.go = null; }
  if (V.glide) { const g = V.glide, a = touch(V.X, V.h * .6), b = touch(V.X + g[0] * dt, V.h * .6 + g[1] * dt); V.cx += a[0] - b[0]; V.cy += a[1] - b[1]; g[0] *= exp(-dt * 4.5); g[1] *= exp(-dt * 4.5); if (hypot(...g) < 12) V.glide = null; eye(); }
  const want = document.body.classList.contains('fold') ? 0 : TRAYW(); if (abs(V.tray - want) > .3) { V.tray = still.matches ? want : lerp(V.tray, want, 1 - exp(-dt * 12)); V.X = V.tray + (V.w - V.tray) / 2; eye(); }
  acc += dt; let k = 0; while (acc > 1 / 120 && k++ < 7) { physics(1 / 120); acc -= 1 / 120; steps++; } if (k > 6) acc = 0;
  ahead(); steer(); const now = Sound.now(); while (wait.length && wait[0].t <= now) { const w = wait.shift(); seen(w.r, w.n, w.v); } for (let i = sounding.length; i--;) if (sounding[i].end < now) sounding.splice(i, 1);
  bands = Sound.bands(); for (let i = 0; i < 16; i++) smooth[i] = lerp(smooth[i], bands[i], bands[i] > smooth[i] ? .5 : .12); loud = lerp(loud, clamp(Sound.out * 1.3, 0, 1), .2);
  for (const id in Q) { const q = Q[id], l = Sound.lv[id]; q.lv = lerp(q.lv, l ? clamp(l[0] * 2.2, 0, 1) : Sound.node ? 0 : q.hit * .4, .3); q.hit *= exp(-dt * 6); q.born = min(1, q.born + dt * 4); if (q.beam) q.beam = max(0, q.beam - dt * 1.2); }
  for (const r of ropes.values()) { if (r.fill < 1) { r.fill = min(1, r.fill + dt / clamp((r.long || 200) / 900, .26, .6)); if (r.fill === 1) { r.pulse = 1; const e = r.from === 'b' ? r.ea : r.eb; if (Q[e]) ring(e); } } else if (r.pulse) r.pulse = max(0, r.pulse - dt * 2.1); for (const b of r.beads) b.u += dt / clamp(r.long / 620, .16, .6); r.beads = r.beads.filter((b) => b.u < 1); }
  const from = held ? held.from : sel, can = (id) => from && id !== from && Rules.plan(S, from, id).ok && !(Rules.plan(S, from, id).same); canSun = from && from !== SUN ? can(SUN) : 0;
  G.start(); sky(); ground(); const list = Object.keys(Q).filter((i) => S.objs[i]).sort((a, b) => Q[b].y - Q[a].y), M = Rules.master(S), fitness = {}; for (const id of list) fitness[id] = from ? can(id) : 0;
  for (const id of list) if (CAT[S.objs[id].t].kind === 'syn') { const q = Q[id], l = S.links.find((l) => l.k === 'sound' && l.a === id && !l.off); if (!l && ((flow.syn[id] || []).length || q.beam)) { const w = M && Q[M.items[0]]; beam(q.x, q.y + 30, CAT[S.objs[(flow.syn[id] || [id])[0] || id].t].rgb, q.lv, (q.beam || 0), w ? [w.x - 46, w.y] : null); } }
  for (const c of Object.values(S.chains)) { if (M && c.id === M.id) continue; const l = Q[c.items[c.items.length - 1]], f = flow.chain[c.id] || []; if (f.length && cat(c.items[0]).kind === 'fx') { const w = M && Q[M.items[0]]; beam(l.x, l.y + 30, CAT[S.objs[f[0]].t].rgb, l.lv, 0, w ? [w.x - 46, w.y] : null); } }
  for (let i = rings.length; i--;) { const r = rings[i]; r.t += dt * 1.7; if (r.t >= 1 || still.matches) { rings.splice(i, 1); continue; } const R = (r.r || 80) * (.5 + r.t * 1.1), N = 30; let p = null; for (let j = 0; j <= N; j++) { const a = j / N * TAU, q = see(r.x + cos(a) * R, r.y + sin(a) * R); if (p) G.line(p[0], p[1], q[0], q[1], r.c, (1 - r.t) * .9, 1.6, 8); p = q; } }
  for (const id of list) foot(id, Q[id], 1, fitness[id], from && from !== id && !fitness[id] ? .45 : 1); for (const c of Object.values(S.chains)) rail(c);
  if (slotAt || (target && target.snap)) { const s = slotAt || target.snap, c = S.chains[s.into]; if (c) { const x = c.x + (s.i - .5) * SLOT; for (const d of [-1, 1]) { const a = see(x + d * 3, c.y - 50), b = see(x + d * 3, c.y + 50); G.line(a[0], a[1], b[0], b[1], WHITE, .9, 2, 12); } } }
  nl = list.length; ys = list.map((i) => Q[i].y - cat(i).hy * .8); for (let i = 0; i <= nl; i++) { if (!layers[i]) layers[i] = []; layers[i].length = 0; } for (const r of ropes.values()) fiber(r); list.forEach((id, i) => { for (const a of layers[i]) a.length > 9 ? G.piece(...a) : G.line(...a); thing(id, Q[id], from && from !== id && !fitness[id] ? .42 : 1); }); for (const a of layers[nl]) a.length > 9 ? G.piece(...a) : G.line(...a);
  for (const e of ends) fiber(e.r, { a: e.fade === undefined ? 1 : e.fade }); if (held) fiber(held.rope, { end: 1 }); for (const p of P.values()) if (p.mode === 'blade') for (let i = 1; i < p.h.length; i++) G.line(p.h[i - 1][0], p.h[i - 1][1], p.h[i][0], p.h[i][1], WHITE, i / p.h.length, 2, 10);
  G.end(); tags(); cost = performance.now() - t0; costs.push(cost); if (costs.length > 600) costs.shift(); if (sayT && performance.now() - sayT > 7000 && !P.size) { sayT = 0; say(sel ? Rules.tell(S, sel) : hint(), { soft: 1 }); sayT = 0; }
}

// ---- names, which are also what a keyboard and VoiceOver reach ----
const tag = {}; function names() { for (const id in tag) if (!S.objs[id]) { tag[id].remove(); delete tag[id]; } for (const id in S.objs) { let b = tag[id]; if (!b) { b = tag[id] = document.createElement('button'); b.className = 'tag'; b.id = 'tag-' + id; b.append(document.createElement('span')); b.full = undefined; b.onclick = (e) => { if (!e.detail) touchThing(id); }; b.onkeydown = (e) => { const d = { ArrowLeft: [-20, 0], ArrowRight: [20, 0], ArrowUp: [0, 20], ArrowDown: [0, -20] }[e.key]; if (d) { e.preventDefault(); const u = unit(id), w = snap(); u.x += d[0]; u.y += d[1]; undo.push(w); bar(); save(); } else if ((e.key === 'Delete' || e.key === 'Backspace') && cat(id).kind !== 'in') away(id); }; $('#tags').append(b); } b.setAttribute('aria-label', Rules.tell(S, id)); b.style.setProperty('--c', cat(id).col); } $('#tag-sun').setAttribute('aria-label', Rules.tell(S, SUN)); }
function tags() { for (const id in tag) { const q = Q[id]; if (!q) continue; const p = place(id), b = tag[id], c = cat(id), w = Rules.chainOf(S, id), row = w && w.items.length > 1, on = p.t < .97 && p.x > V.tray - 30 && p.x < V.w + 60 && p.y < V.h + 60; b.style.transform = `translate(${(p.x).toFixed(1)}px,${(p.y + p.hh + (row ? 6 * max(0, p.s - .9) : 0)).toFixed(1)}px)`; b.style.opacity = on ? '' : 0; const room = row ? SLOT * p.s - 2 : p.hw * 2 + 26, full = room > c.name.length * 7.1; if (b.full !== full) { b.full = full; b.firstChild.textContent = full ? c.name : c.short; } b.classList.toggle('on', sel === id); } const s = sun(); $('#tag-sun').style.transform = `translate(${max(V.tray + 36, s.x - s.r - 46)}px,${V.hor - 29}px)`; }
function bar() { $('#undo').disabled = !undo.length; $('#redo').disabled = !redo.length; $('#play').setAttribute('aria-pressed', playing); $('#play span').textContent = playing ? 'Stop' : 'Play'; $('#lock').setAttribute('aria-pressed', locked); document.body.classList.toggle('playing', playing); }
function away(id) { const r = Rules.remove(S, id); act(r.s); say(r.say); pick(null); say(r.say); }

// ---- the list ----
const TRAYW = () => $('#tray').offsetWidth || 0; let ghost = null;
function small(c, t) { const g = c.getContext('2d'), r = 2, w = 60, h = 52; c.width = w * r; c.height = h * r; g.scale(r, r); g.lineCap = 'round'; const k = CAT[t], s = .52; W.start(w / 2, h - 13, s, -.35); MODEL[k.model](W, { t: 1.7, l: .25, on: 1, h: .25, n: 3, p: .3, b: new Float32Array(24).fill(.35) }); g.strokeStyle = k.col; for (const p of W.done()) { g.fillStyle = '#0a0717'; for (const f of p.fill) { g.beginPath(); f.forEach((q, i) => i ? g.lineTo(q[0], q[1]) : g.moveTo(q[0], q[1])); g.fill(); } for (const l of p.L) { g.globalAlpha = min(1, l[4]); g.lineWidth = .9 * p.w; g.beginPath(); g.moveTo(l[0], l[1]); g.lineTo(l[2], l[3]); g.stroke(); } g.globalAlpha = 1; } const b = W.at(...GRIP[k.model]); for (const [d, f] of [[4, '#0a0717'], [2.7, '#F7C14A']]) { g.fillStyle = f; g.beginPath(); g.arc(b[0], b[1], d, 0, 7); g.fill(); } }
function spot(t) { const [x0, y0] = [V.cx, V.cy], c = CAT[t]; for (let r = 0; r < 14; r++) for (let a = 0; a < 12; a++) { const x = x0 + cos(a / 12 * TAU) * r * 62, y = y0 - 40 + sin(a / 12 * TAU) * r * 62; if (!units().some((u) => { const b = box(u); return abs(b.x - x) < b.hx + c.hx + 14 && abs(b.y - y) < b.hy + c.hy + 20; }) && see(x, y)[3] < .8) return [x, y]; } return [x0, y0]; }
function put(t, x, y) { const r = Rules.add(S, t, x, y); act(r.s); return r.id; }
function tray() {
  const box = $('#list'); box.innerHTML = TRAY.map(([n, l]) => `<h2>${n}</h2><div class="g">${l.map((t) => `<button class="m" data-t="${t}" aria-label="${CAT[t].name}, ${CAT[t].is}. Put it on the table."><canvas></canvas><b>${CAT[t].name}</b></button>`).join('')}</div>`).join(''); box.querySelectorAll('.m').forEach((b) => { const t = b.dataset.t; small(b.firstChild, t); let p = null;
    b.onpointerdown = (e) => { if (!e.button) p = { x: e.clientX, y: e.clientY, id: e.pointerId }; };
    b.onpointermove = (e) => { if (!p || p.id !== e.pointerId || p.gone) return; const dx = e.clientX - p.x, dy = e.clientY - p.y; if (e.pointerType === 'mouse' ? hypot(dx, dy) < 7 : !(dx > 9 && dx > abs(dy) * .8)) return; p.gone = 1; b.releasePointerCapture && b.hasPointerCapture(e.pointerId) && b.releasePointerCapture(e.pointerId); const r = cv.getBoundingClientRect(), before = snap(), w = touch(e.clientX - r.left, e.clientY - r.top), n = Rules.add(S, t, w[0], w[1]); set(n.s); const q = { x: e.clientX - r.left, y: e.clientY - r.top, x0: e.clientX - r.left, y0: e.clientY - r.top, h: [], at: 'thing', id: n.id, before, fresh: 1, moved: 1 }; cv.setPointerCapture(e.pointerId); P.set(e.pointerId, q); startDrag(q); drag(q); say(`${CAT[t].name}: ${CAT[t].is}.`, { soft: 1 }); skip = 1; };
    b.onpointerup = b.onpointercancel = () => { p = null; }; let skip = 0; b.onclick = () => { if (skip) { skip = 0; return; } Sound.start(); const [x, y] = spot(t), id = put(t, x, y); ring(id); pick(id); }; });
}

// ---- keeping it ----
const KEY = 'atelier-table-1'; let saveT = 0; function save() { clearTimeout(saveT); saveT = setTimeout(() => { try { localStorage.setItem(KEY, snap()); } catch (e) { /* a private window */ } }, 300); }
function start() { let s = Rules.fresh(); s = Rules.add(s, 'padL', -330, 0).s; s = Rules.add(s, 'keys', -95, 0).s; s = Rules.add(s, 'padR', 138, 0).s; s = Rules.add(s, 'screen', 330, 8).s; return s; }
function example() { let s = start(); const at = {}, A = (t, x, y) => { const r = Rules.add(s, t, x, y); s = r.s; at[t] = r.id; }, J = (a, b) => { s = Rules.join(s, at[a] || a, at[b] || b).s; }; A('tine', -390, -230); A('arp', -130, -185); A('prism', 20, -330); A('chops', 190, -185); A('lab', 250, -430); A('delay', -330, -430); A('big', 0, 190); A('comp', 380, -260); J('padL', 'tine'); J('keys', 'arp'); J('arp', 'prism'); J('padR', 'chops'); J('tine', 'delay'); J('chops', 'lab'); J('screen', 'prism'); J('comp', 'chops'); J('big', 'sun'); return s; }

// ---- begin ----
fit(); V.tray = TRAYW(); V.X = V.tray + (V.w - V.tray) / 2; tray(); let kept = null; try { kept = JSON.parse(localStorage.getItem(KEY)); if (kept && !Object.values(kept.objs).every((o) => CAT[o.t])) kept = null; } catch (e) { kept = null; }
const hot = self.claude && self.claude.hot; if (hot && hot.data && hot.data.s) kept = JSON.parse(hot.data.s); if (hot && hot.snapshot) hot.snapshot(() => ({ s: snap() })); set(kept || start(), { calm: 1 }); all(1); if (!kept) { V.cy -= 0; } bar(); say(hint(), { soft: 1 });
cv.addEventListener('pointerdown', down); cv.addEventListener('pointermove', move); cv.addEventListener('pointerup', up); cv.addEventListener('pointercancel', up); cv.addEventListener('contextmenu', (e) => e.preventDefault()); cv.addEventListener('wheel', (e) => { e.preventDefault(); V.go = V.glide = null; const [x, y] = where(e); if (e.ctrlKey || e.metaKey || !e.deltaX && abs(e.deltaY) >= 50) zoomAt(x, y, exp(-e.deltaY * (e.ctrlKey ? .01 : .0016))); else { const a = touch(V.X, V.h * .6), b = touch(V.X - e.deltaX, V.h * .6 - e.deltaY); V.cx += a[0] - b[0]; V.cy += a[1] - b[1]; eye(); } }, { passive: false });
for (const n of ['gesturestart', 'gesturechange', 'touchmove']) document.addEventListener(n, (e) => { if (!e.target.closest || !e.target.closest('.scroll')) e.preventDefault(); }, { passive: false });
addEventListener('resize', () => { fit(); eye(); });
$('#play').onclick = toggle; $('#undo').onclick = () => back(undo, redo); $('#redo').onclick = () => back(redo, undo); $('#all').onclick = () => all(); $('#lock').onclick = () => { locked = !locked; bar(); say(locked ? 'Everything stays where it is. Drag from a thing and you pull a fiber.' : 'Things can be moved again.'); };
$('#fold').onclick = () => { const f = document.body.classList.toggle('fold'); $('#fold').setAttribute('aria-expanded', !f); }; $('#out').onclick = () => { const id = sel, r = Rules.lift(S, id), c = r.s.chains[r.chain]; act(r.s); c.y -= 130; settle(c.id); ring(id); pick(id); }; $('#away').onclick = () => away(sel);
$('#rules').onclick = () => $('#sheet').showModal(); $('#sheet').onclick = (e) => { if (e.target === $('#sheet') || e.target.closest('.close')) $('#sheet').close(); }; $('#show').onclick = () => { stopAll(); act(example()); all(); $('#sheet').close(); say('A table already joined. Undo brings yours back.'); }; $('#clear').onclick = () => { stopAll(); act(start()); all(); $('#sheet').close(); say('Only your instruments. Undo brings the rest back.'); };
$('#tag-sun').onclick = (e) => { if (!e.detail) touchThing(SUN); };
addEventListener('keydown', (e) => { if (e.target.closest && e.target.closest('dialog')) return; if ((e.metaKey || e.ctrlKey) && e.key.toLowerCase() === 'z') { e.preventDefault(); e.shiftKey ? back(redo, undo) : back(undo, redo); } else if (e.key === ' ' && !(e.target.closest && e.target.closest('button'))) { e.preventDefault(); toggle(); } else if (e.key === 'Escape') pick(null); });
document.addEventListener('visibilitychange', () => { if (document.hidden && playing) toggle(); });
self.TABLE = { vel, get clock() { return steps / 120; }, get S() { return S; }, Q, V, ropes, ends, see, touch, zones, place, hit, sun, costs, act, set, example, start, all, pick, undo, get sel() { return sel; }, get playing() { return playing; }, get target() { return target; }, get said() { return lastSay; }, get flow() { return flow; }, get moving() { return Object.keys(vel).length || ends.length || [...ropes.values()].some((r) => r.still < 30) || Object.values(Q).some((q) => q.vx || q.vy || q.lift); }, G };
requestAnimationFrame(frame);
}
