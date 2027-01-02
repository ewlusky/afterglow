// The wireframes: each module and instrument as a few solid parts drawn in line. A part hides what stands behind it, its own far edges
// show faintly, like on an old vector screen. Nothing here knows about the page: it gives back triangles to darken and lines to light.
// MIT, (c) 2026 Evan (ewlusky)
const TAU = Math.PI * 2, { sin, cos, abs, min, max, PI, hypot, round, floor, sqrt, exp } = Math;
const EY = .68, EZ = .733;            // the eye looks down at the table at 43 degrees: what lies flat is .68 as tall, what stands is .73

class Wire {
  // one drawing: where it stands on the glass (x, y), how large a unit is, how far it is turned and how it leans
  start(x, y, s, yaw = 0, lx = 0, ly = 0, lift = 0) { this.x = x; this.y = y; this.s = s; this.c = cos(yaw); this.n = sin(yaw); this.lx = lx; this.ly = ly; this.lift = lift; this.parts = []; return this; }
  at(x, y, z) { const X = x * this.c - y * this.n + z * this.lx, Y = x * this.n + y * this.c + z * this.ly; z += this.lift; return [this.x + X * this.s, this.y - (Y * EY + z * EZ) * this.s, z * EY - Y * EZ]; }
  // a solid from its corners and faces. o: a brightness, w width, k a colour of its own, bare: no hidden side (a sheet)
  solid(v, faces, o = {}) {
    const P = v.map((p) => this.at(p[0], p[1], p[2])), E = new Map(), fill = [], L = [], A = o.a === undefined ? 1 : o.a; let near = 0; for (const p of P) near += p[2]; near /= P.length;
    for (const f of faces) {
      let a = 0; for (let i = 0; i < f.length; i++) { const p = P[f[i]], q = P[f[(i + 1) % f.length]]; a += p[0] * q[1] - q[0] * p[1]; }
      const front = a < -.01; if (front) fill.push(f.map((i) => P[i]));
      for (let i = 0; i < f.length; i++) { const p = f[i], q = f[(i + 1) % f.length], k = p < q ? p * 4096 + q : q * 4096 + p; E.set(k, (E.get(k) || 0) | (front ? 1 : 2)); }
    }
    for (const [k, m] of E) { const p = P[k >> 12], q = P[k & 4095]; L.push([p[0], p[1], q[0], q[1], m & 1 ? A : A * .13]); }
    this.parts.push({ near: o.near === undefined ? near : near + o.near, fill, L, w: o.w || 1, k: o.k, face: o.face }); return this;
  }
  // a line through points, drawn over what stands before it in the list
  line(pts, o = {}) {
    const P = pts.map((p) => this.at(p[0], p[1], p[2])), L = []; let near = 0; for (const p of P) near += p[2]; near /= P.length;
    for (let i = o.shut ? 0 : 1; i < P.length; i++) { const p = P[(i || P.length) - 1], q = P[i]; L.push([p[0], p[1], q[0], q[1], o.a === undefined ? 1 : o.a]); }
    this.parts.push({ near: near + (o.near || 0), fill: o.sheet ? [P] : [], L, w: o.w || 1, k: o.k, face: o.face }); return this;
  }
  box(x, y, z, a, b, c, o) { const X = x + a, Y = y + b, Z = z + c; return this.solid([[x, y, z], [X, y, z], [X, Y, z], [x, Y, z], [x, y, Z], [X, y, Z], [X, Y, Z], [x, Y, Z]], [[3, 2, 1, 0], [4, 5, 6, 7], [0, 1, 5, 4], [1, 2, 6, 5], [2, 3, 7, 6], [3, 0, 4, 7]], o); }
  // turned on a lathe: rings of (radius, height); o.at the middle, o.n how many sides, o.lie along x in place of standing
  lathe(r, o = {}) {
    const n = o.n || 12, [X, Y, Z] = o.at || [0, 0, 0], v = [], f = [], t0 = o.turn || 0;
    for (const [q, h] of r) for (let i = 0; i < n; i++) { const a = t0 + i / n * TAU, c = cos(a) * q, s = sin(a) * q; v.push(o.lie ? [X + h, Y + c, Z + s] : o.face3 ? [X + c, Y - h, Z + s] : [X + c, Y + s, Z + h]); }
    for (let j = 1; j < r.length; j++) for (let i = 0; i < n; i++) { const k = (i + 1) % n, a = (j - 1) * n, b = j * n; f.push([a + i, a + k, b + k, b + i]); }
    f.push([...Array(n).keys()].reverse(), [...Array(n).keys()].map((i) => i + (r.length - 1) * n)); return this.solid(v, f, o);
  }
  // a flat shape stood up (x, z) and made deep along y, or lying (x, y) and made tall
  slab(p, a, b, o = {}) {
    const n = p.length, v = [], lie = o.flat; for (const d of [a, b]) for (const [x, y] of p) v.push(lie ? [x, y, d] : [x, d, y]);
    const f = [[...Array(n).keys()], [...Array(n).keys()].map((i) => i + n).reverse()]; for (let i = 0; i < n; i++) { const k = (i + 1) % n; f.push([k, i, i + n, k + n]); }
    let area = 0; for (let i = 0; i < n; i++) { const [x, y] = p[i], [X, Y] = p[(i + 1) % n]; area += x * Y - X * y; }
    return this.solid(v, (area > 0) !== !!lie ? f : f.map((q) => q.reverse()), o);
  }
  ring(r, z, o = {}) { const n = o.n || 28, [X, Y] = o.at || [0, 0], p = []; for (let i = 0; i < n; i++) { const a = i / n * TAU; p.push(o.up ? [X + cos(a) * r, Y, z + sin(a) * r] : [X + cos(a) * r, Y + sin(a) * r, z]); } return this.line(p, { ...o, shut: 1 }); }
  done() { this.parts.sort((a, b) => a.near - b.near); return this.parts; }
}

// What moves: t seconds, l how loud it is now (0..1), on: something reaches it, h a hit that fades (0..1), x y z where it is steered to, seed.
// Each stands on a foot of 88 by 88 (the instruments on their own size) and is at most about 80 tall.
const ico = (() => { const p = (1 + sqrt(5)) / 2, v = [[-1, p, 0], [1, p, 0], [-1, -p, 0], [1, -p, 0], [0, -1, p], [0, 1, p], [0, -1, -p], [0, 1, -p], [p, 0, -1], [p, 0, 1], [-p, 0, -1], [-p, 0, 1]].map((q) => q.map((x) => x / sqrt(1 + p * p))), f = [[0, 11, 5], [0, 5, 1], [0, 1, 7], [0, 7, 10], [0, 10, 11], [1, 5, 9], [5, 11, 4], [11, 10, 2], [10, 7, 6], [7, 1, 8], [3, 9, 4], [3, 4, 2], [3, 2, 6], [3, 6, 8], [3, 8, 9], [4, 9, 5], [2, 4, 11], [6, 2, 10], [8, 6, 7], [9, 8, 1]]; return { v, f }; })();
const ball = (W, x, y, z, r, o) => W.solid(ico.v.map(([a, b, c]) => [x + a * r, y + b * r, z + c * r]), ico.f, o);
const arc = (x, y, r, a, b, n = 14, z0 = 0) => Array.from({ length: n + 1 }, (_, i) => { const q = a + (b - a) * i / n; return [x + cos(q) * r, y, z0 + sin(q) * r]; });

const MODEL = {
  // ---- the instruments ----
  // a Lightpad: fifteen by fifteen lights on a soft square. A finger raises the surface under it, as high as it presses
  pad(W, a) {
    const q = 50, c = 8, e = [[-q + c, -q], [q - c, -q], [q, -q + c], [q, q - c], [q - c, q], [-q + c, q], [-q, q - c], [-q, -q + c]]; W.slab(e, 0, 9, { flat: 1, w: 1.25 });
    const N = 9, S = 41, H = (x, y) => { let z = 0; for (const f of a.f || []) { const d = ((x - f.x * S) ** 2 + (y - f.y * S) ** 2) / 210; z += f.z * 30 * exp(-d); } return z; };
    for (let j = 0; j < N; j++) for (const s of [0, 1]) { const p = [], n = 18, hot = []; for (let i = 0; i <= n; i++) { const u = (i / n * 2 - 1) * S, v = (1 - j / (N - 1) * 2) * S, x = s ? v : u, y = s ? u : v, z = H(x, y); p.push([x, y, 9.5 + z]); hot.push(z / 30); } W.warm(p, hot, .3, { near: 30 + j * .1 }); }
  },
  // LUMI Keys: two octaves. A key that is played goes down and lights
  keys(W, a) {
    const w = 250, h = 76, k = w / 14, x0 = -w / 2; W.slab([[x0, -h / 2], [x0 + w, -h / 2], [x0 + w, h / 2], [x0, h / 2]], 0, 6, { flat: 1, w: 1.25 });
    const on = a.keys || {}; let i = 0;
    for (let n = 0; n < 24; n++) { const p = n % 12; if ([1, 3, 6, 8, 10].includes(p)) continue; const d = on[n] || 0; W.box(x0 + i * k + 1, -h / 2 + 2, 6, k - 2, h - 16, 6 - d * 4, { a: .5 + d * .9, near: d ? 8 : 0, face: d }); i++; }
    i = 0; for (let n = 0; n < 24; n++) { const p = n % 12; if (![1, 3, 6, 8, 10].includes(p)) { i++; continue; } const d = on[n] || 0; W.box(x0 + i * k - 5, -h / 2 + 24, 10, 10, h - 40, 7 - d * 5, { a: .75 + d * .8, near: 26, face: d }); }
    W.line([[x0 + 6, h / 2 - 6, 8], [x0 + w - 6, h / 2 - 6, 8]], { a: .35, near: 20 });
  },
  // the Apple Pencil, on a sheet of glass with six strings. It leans, it presses, and it hovers when it isn't played
  pencil(W, a) {
    const w = 71, h = 42, b = 7, f = (a.f || [])[0], z = f ? f.z : 0; W.slab([[-w + b, -h], [w - b, -h], [w, -h + b], [w, h - b], [w - b, h], [-w + b, h], [-w, h - b], [-w, -h + b]], 0, 5, { flat: 1, w: 1.25, near: -40 });
    for (let s = 0; s < 6; s++) { const q = (a.str || [])[s] || 0, x = -50 + s * 20, p = []; for (let i = 0; i <= 14; i++) p.push([x + sin(i / 14 * PI) * sin(a.t * 62 + s) * q * 5, -h + 8 + i / 14 * (h * 2 - 16), 5.5]); W.line(p, { a: .42 + q, w: 1 + q, near: -20 }); }
    const tx = f ? f.x * 62 : 8, ty = f ? f.y * 24 : -12, tz = f ? 6 + 5 * (1 - min(1, z * 4)) : 13 + 2 * sin(a.t * 1.6) * (a.on ? 1 : 0), D = [.34 + (f ? f.x * .3 : 0), .3 - (f ? f.y * .25 : 0), 1], L = hypot(...D), d = D.map((v) => v / L), U = [d[2], 0, -d[0]], ul = hypot(...U), u = U.map((v) => v / ul), v = [d[1] * u[2] - d[2] * u[1], d[2] * u[0] - d[0] * u[2], d[0] * u[1] - d[1] * u[0]];
    if (z > .03) for (const k of [1, 1.9]) W.ring((6 + z * 7) * k, 5.6, { at: [tx, ty], n: 18, a: z * 1.5 / k, near: 10 });
    const n = 8, V = [], F = []; for (const [r, t] of [[.7, 0], [4.6, 15], [4.8, 18], [4.8, 82], [3.4, 86]]) for (let i = 0; i < n; i++) { const q = i / n * TAU, c = cos(q) * r, s = sin(q) * r; V.push([0, 1, 2].map((k) => [tx, ty, tz][k] + d[k] * t + u[k] * c + v[k] * s)); }
    for (let j = 1; j < 5; j++) for (let i = 0; i < n; i++) { const k = (i + 1) % n, A = (j - 1) * n, B = j * n; F.push([A + i, A + k, B + k, B + i]); } F.push([...Array(n).keys()].reverse(), [...Array(n).keys()].map((i) => i + 4 * n)); W.solid(V, F, { near: 60, w: 1.2, a: 1.1 });
  },
  // ---- what plays ----
  // crystals standing in a fan, one for each band of the choir
  prism(W, a) { const n = 9; for (let i = 0; i < n; i++) { const q = PI * (.1 + .8 * i / (n - 1)), L = 56 + 14 * sin(i / (n - 1) * PI) + (a.b ? a.b[i * 3 % 16] * 16 : a.l * 9 * sin(a.t * 5 + i)), c = cos(q), s = sin(q), w = 5.5, r = 15, P = (d, e, y) => [c * d - s * e, y, 4 + s * d + c * e]; W.solid([P(r, 0, -5), P(r + L * .72, w, 0), P(r + L * .72, -w, 0), P(r + L, 0, 0), P(r + L * .72, 0, -w), P(r + L * .72, 0, w)], [[0, 4, 1], [0, 2, 4], [3, 1, 4], [3, 4, 2], [0, 1, 5], [0, 5, 2], [3, 5, 1], [3, 2, 5]], { near: i % 2 }); } W.lathe([[24, 0], [24, 5], [15, 11]], { n: 14, near: 14 }); },
  // a squeezebox that breathes
  bellows(W, a) { const o = 1 + .1 * sin(a.t * 2.2) * (a.on ? 1 : .25) + a.l * .12, n = 7, w = 25 * o, v = [], f = []; for (let i = 0; i <= n * 2; i++) { const x = -w + i / (n * 2) * 2 * w, q = i % 2 ? 1 : .8; v.push([x, -25 * q, 30 - 28 * q], [x, 25 * q, 30 - 28 * q], [x, 25 * q, 30 + 28 * q], [x, -25 * q, 30 + 28 * q]); if (i) for (let j = 0; j < 4; j++) { const A = (i - 1) * 4, B = i * 4, k = (j + 1) % 4; f.push([A + j, A + k, B + k, B + j].reverse()); } } W.solid(v, f); W.box(-w - 13, -27, 0, 12, 54, 60, { near: -4 }); W.box(w + 1, -27, 0, 12, 54, 60, { near: 6 }); for (let i = 0; i < 4; i++) W.ring(3, 14 + i * 11, { at: [w + 7, -27.5], up: 1, n: 8, near: 12, a: .8 }); },
  // a bell in its yoke. It swings when it is struck
  knell(W, a) {
    const q = sin(a.t * 7) * (.05 * !!a.on + a.h * .3), r = [[6, 62], [13, 60], [17, 50], [19, 34], [23, 20], [31, 8], [33, 4]]; W.line([[-40, 0, 0], [-34, 0, 70], [34, 0, 70], [40, 0, 0]], { w: 1.3, near: -12 }); W.line([[-34, 0, 74], [34, 0, 74]], { near: -12 });
    const n = 14, v = [], f = []; for (const [R, z] of r) for (let i = 0; i < n; i++) { const t = i / n * TAU, x = cos(t) * R, d = z - 70; v.push([x * cos(q) - d * sin(q), sin(t) * R, 70 + d * cos(q) + x * sin(q)]); } for (let j = 1; j < r.length; j++) for (let i = 0; i < n; i++) { const k = (i + 1) % n; f.push([(j - 1) * n + i, j * n + i, j * n + k, (j - 1) * n + k]); } f.push([...Array(n).keys()], [...Array(n).keys()].map((i) => i + (r.length - 1) * n).reverse()); W.solid(v, f);
    if (a.h > .05) for (const k of [-1, 1]) W.line([0, 1, 2, 3, 4].map((i) => [k * (42 + a.h * 4 - (i - 2) ** 2 * 1.4), -6, 24 + i * 7]), { a: a.h, near: 20 });
  },
  // a thumb piano: seven tongues, and the one that is plucked shakes
  tine(W, a) { W.box(-38, -30, 0, 76, 60, 14); W.ring(9, 14.4, { at: [0, -17], near: 30, n: 16 }); W.box(-34, 8, 14, 68, 5, 6, { near: 20 }); for (let i = 0; i < 7; i++) { const k = abs(i - 3), L = 46 - k * 6, x = -27 + i * 9, q = a.h * (((a.n | 0) % 7) === i ? 1 : .18) * sin(a.t * 70) * 6, y = 24; W.solid([[x - 2.6, y, 17], [x + 2.6, y, 17], [x + 2.6, y - L, 30 + q], [x - 2.6, y - L, 30 + q], [x - 2.6, y, 16], [x + 2.6, y, 16], [x + 2.6, y - L, 28 + q], [x - 2.6, y - L, 28 + q]], [[0, 3, 2, 1], [4, 5, 6, 7], [3, 7, 6, 2], [0, 4, 7, 3], [1, 2, 6, 5]], { near: 34 }); } },
  // a mouth that opens as it sings
  larynx(W, a) {
    const o = 4 + a.l * 20 + (a.on ? 2 * sin(a.t * 3) : 0), n = 28, Z = 38, lip = (up, dn, w, cup) => Array.from({ length: n }, (_, i) => { const t = i / n * TAU, c = cos(t), s = sin(t), q = abs(s) ** .85; return [(c < 0 ? -1 : 1) * abs(c) ** .9 * w, s > 0 ? Z + q * up * (1 - cup * exp(-c * c * 22)) : Z - q * dn]; }), A = lip(24 + o * .5, 27 + o * .7, 43, .3), B = lip(o * .7, o, 32, .12);
    W.slab(A, -4, 9, { w: 1.3 }); const v = [], f = []; for (let i = 0; i < n; i++) { const m = [(A[i][0] + B[i][0]) / 2, (A[i][1] + B[i][1]) / 2]; v.push([A[i][0], -4.5, A[i][1]], [m[0], -15, m[1]], [B[i][0], -8, B[i][1]]); const k = (i + 1) % n * 3, j = i * 3; if (i % 2 === 0) f.push([j, j + 1, j + 4 > n * 3 ? k + 1 : k + 1, k]); } W.line(v.filter((_, i) => i % 3 === 1), { shut: 1, a: .7, near: 14 }); for (let i = 0; i < n; i += 2) W.line([v[i * 3], v[i * 3 + 1], v[i * 3 + 2]], { a: .5, near: 14 }); W.slab(B, -9, -8, { near: 16, w: 1.3 });
    if (o > 7) W.line(Array.from({ length: 11 }, (_, i) => [-22 + i * 4.4, -9.5, Z + o * .7 * (1 - (abs(i - 5) / 7) ** 2) - 4 - (i % 2) * 1.5]), { near: 20, a: .9 });
  },
  // a flock over its ring, each bird a voice
  flock(W, a) { W.lathe([[34, 0], [34, 4], [28, 6]], { n: 18, near: -30 }); for (let i = 0; i < 15; i++) { const q = a.t * (.5 + a.l) + i * 2.4, r = 10 + (i * 7 % 30), x = cos(q + i) * r, y = sin(q * .8 + i) * r * .8, z = 22 + (i * 11 % 50) + 5 * sin(q * 1.3), d = .6 * sin(q * 9 + i) * (a.on ? 1 : .3), t = q + i + 1.57, c = cos(t), s = sin(t), w = 8; W.line([[x - s * w, y + c * w, z + d * 6], [x + c * 2.5, y + s * 2.5, z], [x + s * w, y - c * w, z + d * 6]], { w: 1.25, near: 10 }); W.line([[x + c * 4, y + s * 4, z], [x - c * 4, y - s * 4, z]], { near: 10, a: .7 }); } },
  // a drum, cut into pieces that jump
  chops(W, a) { const g = 3 + a.h * 5; for (let k = 0; k < 4; k++) { const n = 5, v = [], f = [], q = k * PI / 2 + PI / 4, ox = cos(q) * g, oy = sin(q) * g, oz = a.h * (((a.n | 0) % 4) === k ? 15 : 0); for (const z of [0, 42]) { v.push([ox, oy, z + oz]); for (let i = 0; i <= n; i++) { const t = k * PI / 2 + i / n * PI / 2; v.push([ox + cos(t) * 34, oy + sin(t) * 34, z + oz]); } } const m = n + 2; f.push([...Array(m).keys()].reverse(), [...Array(m).keys()].map((i) => i + m)); for (let i = 0; i < m; i++) { const j = (i + 1) % m; f.push([i, j, j + m, i + m]); } W.solid(v, f); W.line(Array.from({ length: 6 }, (_, i) => { const t = k * PI / 2 + i / 5 * PI / 2; return [ox + cos(t) * 34.5, oy + sin(t) * 34.5, oz + (i % 2 ? 8 : 34)]; }), { a: k > 1 ? .8 : .1, near: 8 }); } W.line([[6, -8, 50 + a.h * 4], [44, -18, 70]], { w: 1.6, near: 60 }); ball(W, 6, -8, 50 + a.h * 4, 3.5, { near: 62 }); },
  // ---- what happens to the notes ----
  // three notes that stand together
  chords(W, a) { const p = [[-22, -12, 20], [22, -12, 20], [0, 14, 52]]; for (const [i, j] of [[0, 1], [1, 2], [2, 0]]) W.line([p[i], p[j]], { w: 2.2, near: -6 }); p.forEach((q, i) => ball(W, ...q, 15 + a.h * 3, { near: 4 })); W.line([[-36, -30, 0], [36, -30, 0], [36, 32, 0], [-36, 32, 0]], { shut: 1, a: .25, near: -60 }); },
  // a winding stair: each step is a note
  arp(W, a) { const n = 9; W.lathe([[3, 0], [3, 74]], { n: 6 }); for (let i = 0; i < n; i++) { const q = -2.3 + i * .62, z = 4 + i * 7.5, d = .25, u = a.on && floor(a.t * 6.7) % n === i, P = (r, t) => [cos(t) * r, sin(t) * r]; W.slab([P(4, q - d), P(36, q - d), P(36, q + d), P(4, q + d)], z, z + 4.5, { flat: 1, a: u ? 1.5 : .85, face: u ? 1 : 0, w: u ? 1.5 : 1 }); } },
  // ---- effects: dynamics and tone ----
  // the owl from the Noise Gate's own face: its eyes open when the gate does
  owl(W, a) {
    const e = a.on ? min(1, .12 + a.l * 2.4) : .1; W.lathe([[16, 0], [25, 8], [29, 24], [27, 42], [24, 52], [17, 64], [6, 68]], { n: 14 }); for (const s of [-1, 1]) { W.solid([[s * 8, -8, 62], [s * 22, -8, 58], [s * 22, -2, 76], [s * 14, 4, 61]], s > 0 ? [[0, 1, 2], [1, 3, 2], [0, 2, 3]] : [[1, 0, 2], [3, 1, 2], [2, 0, 3]], { near: 20 }); W.ring(11.5, 47, { at: [s * 11.5, -26], up: 1, n: 18, near: 40, w: 1.3 }); W.line(Array.from({ length: 15 }, (_, i) => { const t = i / 14 * TAU; return [s * 11.5 + cos(t) * 7.5, -26.5, 47 + sin(t) * 7.5 * e]; }), { near: 41, a: 1.3 }); W.line([[s * 27, -8, 42], [s * 31, -12, 24], [s * 20, -18, 8]], { near: 30, a: .8 }); }
    W.line([[-3.5, -27, 43], [0, -30, 36], [3.5, -27, 43]], { shut: 1, near: 42 }); for (let i = 0; i < 3; i++) W.line([[-9 + i * 2, -29, 27 - i * 7], [0, -30, 23 - i * 7], [9 - i * 2, -29, 27 - i * 7]], { a: .6, near: 40 });
  },
  // a screw press on a soft lump
  press(W, a) { const d = a.on ? a.l * 15 : 0, z = 34 - d; for (const s of [-1, 1]) W.box(s * 36 - 4, -5, 0, 8, 10, 68, { near: s }); W.box(-40, -8, 62, 80, 16, 9, { near: 4 }); W.box(-40, -20, 0, 80, 40, 5, { near: -40 }); W.lathe([[15 + d * .9, 5], [22 + d, (z + 5) / 2], [15 + d * .9, z]], { n: 12, a: .9 }); W.box(-28, -18, z, 56, 36, 6, { near: 8 }); const r = []; for (let i = 0; i <= 26; i++) r.push([cos(i * 1.2) * 4.5, sin(i * 1.2) * 4.5 - 2, z + 6 + i / 26 * (58 - z)]); W.line(r, { near: 20, a: .9 }); W.line([[-18, 0, 78], [18, 0, 78]], { w: 2, near: 30 }); W.line([[0, 0, 71], [0, 0, 78]], { near: 30 }); },
  // glass pipes, one for each band
  organ(W, a) { const n = 9; for (let i = 0; i < n; i++) { const k = abs(i - 4), h = 70 - k * 9 + (i % 2) * -5, x = -36 + i * 9, v = a.b ? a.b[floor(i * 1.6)] : 0; W.lathe([[4, 0], [4, h]], { n: 6, at: [x, i % 2 ? 5 : -2, 6], near: i % 2 ? -3 : 3 }); if (v > .03) W.line([[x, i % 2 ? 3 : -6, 7], [x, i % 2 ? 3 : -6, 7 + v * h]], { w: 3, a: 1.1, near: 26 }); } W.box(-44, -12, 0, 88, 24, 7, { near: 8 }); },
  // a funnel: wide on top, little comes through
  funnel(W, a) { W.lathe([[5, 0], [5, 20], [11, 27], [40, 62], [41, 68]], { n: 16 }); W.ring(41, 68, { near: 30 }); W.ring(27, 66 - a.l * 8, { near: 31, a: .6 }); for (let i = 0; i < 3; i++) { const q = (a.t * .9 + i / 3) % 1, r = 36 * (1 - q) + 4; if (a.on) W.ring(r, 70 - q * 42, { near: 32, a: .9 * sin(q * PI), n: 20 }); } },
  // a balance with two moons, which leans to the louder side
  scales(W, a) { const q = a.on ? (a.p || 0) * .6 + sin(a.t * 1.1) * .05 : .12, c = cos(q), s = sin(q); W.lathe([[18, 0], [16, 4], [3, 8], [2.5, 58], [5, 62], [1, 68]], { n: 10 }); W.line([[-36 * c, 0, 60 - 36 * s], [36 * c, 0, 60 + 36 * s]], { w: 2, near: 12 }); for (const k of [-1, 1]) { const x = k * 36 * c, z = 60 + k * 36 * s; W.line([[x, 0, z], [x - 9, 0, z - 22], [x + 9, 0, z - 22]], { shut: 1, a: .7, near: 8 }); W.lathe([[1, 0], [8, 2], [13, 7]], { n: 10, at: [x, 0, z - 30], near: 8 }); ball(W, x, 0, z - 19, 8, { near: 12 }); } },
  // ---- dirt ----
  // a flask on the boil
  flask(W, a) { W.lathe([[34, 0], [35, 5], [9, 46], [9, 64], [12, 67]], { n: 14 }); W.ring(26 - a.l * 3, 18, { near: 40, w: 1.3 }); for (let i = 0; i < 6; i++) { const q = (a.t * (.4 + .15 * i % .3 + a.l) * (a.on ? 1 : .15) + i * .37) % 1, r = 2.5 + i % 3; W.ring(r, 5 + q * (a.on ? 76 : 10), { at: [sin(i * 2.3 + q * 4) * 14 * (1 - q * .8), -12], up: 1, n: 8, near: 42, a: a.on ? 1 - q : .5 }); } },
  // a shard of something broken
burst(W, a) { const g = 1 + a.l * .5 + a.h * .12, Z = 39, n = ico.v.length; W.solid(ico.v.map(([x, y, z]) => [x * 15, y * 15, Z + z * 15]), ico.f, { a: .7 }); ico.v.forEach((v, i) => { const L = (31 + (i * 7 % 4) * 5) * g, nb = ico.f.filter((f) => f.includes(i)).flat().filter((j) => j !== i), ring = [...new Set(nb)].map((j) => ico.v[j].map((c, k) => (v[k] * 2.2 + c) / 3.2 * 16)), u = abs(v[2]) < .9 ? [-v[1], v[0], 0] : [1, 0, 0], w = [v[1] * u[2] - v[2] * u[1], v[2] * u[0] - v[0] * u[2], v[0] * u[1] - v[1] * u[0]]; ring.sort((p, q) => Math.atan2(p[0] * w[0] + p[1] * w[1] + p[2] * w[2], p[0] * u[0] + p[1] * u[1] + p[2] * u[2]) - Math.atan2(q[0] * w[0] + q[1] * w[1] + q[2] * w[2], q[0] * u[0] + q[1] * u[1] + q[2] * u[2])); const m = ring.length; W.solid([...ring.map((p) => [p[0], p[1], p[2] + Z]), [v[0] * L, v[1] * L, v[2] * L + Z]], ring.map((_, k) => [k, (k + 1) % m, m]), { near: v[2] * 20 - v[1] * 20, w: 1.15 }); }); },
  // a hill made of too few blocks
  blocks(W, a) { const q = 17, h = [[1, 2, 1, 1], [2, 4, 3, 1], [1, 3, 2, 2], [1, 1, 2, 1]]; for (let j = 0; j < 4; j++) for (let i = 0; i < 4; i++) { const k = h[j][i] + (a.b ? round(a.b[(j * 4 + i)] * 2) : 0); W.box(-34 + i * q, 17 - j * q, 0, q, q, k * 13, { near: -j * .01 }); } },
  // ---- what wanders ----
  // three ribbons, never quite together
  ribbons(W, a) { for (let k = 0; k < 3; k++) { const v = [], f = [], n = 12; for (let i = 0; i <= n; i++) { const x = -40 + i / n * 80, z = 28 + k * 10 + sin(i * .55 + k * 1.1 + a.t * (1 + k * .13) * (a.on ? 1.6 : .2)) * (9 + a.l * 9); v.push([x, -20 + k * 20, z], [x, -8 + k * 20, z]); if (i) f.push([i * 2 - 2, i * 2, i * 2 + 1, i * 2 - 1]); } W.solid(v, [...f, ...f.map((q) => [...q].reverse())], { a: 1 }); } for (const s of [-1, 1]) W.line([[s * 42, -22, 0], [s * 42, -22, 62]], { a: .3, near: -40 }); },
  // two rings of straight lines, twisted: the waist moves as the comb does
  waist(W, a) { const n = 20, q = 1.9 + .5 * sin(a.t * (a.on ? 1.2 : .2)), p = [], r = []; for (let i = 0; i < n; i++) { const t = i / n * TAU + a.t * .1; for (const s of [-1, 1]) { const A = [cos(t) * 34, sin(t) * 34, 2], B = [cos(t + s * q) * 34, sin(t + s * q) * 34, 70]; W.line([A, B], { a: s > 0 ? .8 : .35, near: -sin(t) * 10 }); } } W.ring(34, 2, { w: 1.4 }); W.ring(34, 70, { w: 1.4, near: 20 }); },
  // rings inside rings, each turning at its own pace
  gyro(W, a) { for (let k = 0; k < 4; k++) { const r = 36 - k * 8.5, q = a.t * (a.on ? .5 + k * .32 + a.l : .06) + k * .9, p = [], e = []; for (let i = 0; i < 26; i++) { const t = i / 26 * TAU, x = cos(t), y = sin(t); for (const [R, o] of [[r, p], [r - 4, e]]) o.push([x * R * cos(q) + y * R * sin(q) * .3, y * R * .8 - x * R * sin(q) * .5, 40 + x * R * sin(q) * .6 + y * R * .55]); } W.line(p, { shut: 1, w: 1.3 }); W.line(e, { shut: 1, a: .45 }); } ball(W, 0, 0, 40, 5); W.lathe([[14, 0], [12, 3]], { n: 12, near: -40 }); },
  // ---- what comes back ----
  // one ball, and the lower and lower leaps it makes: each echo is an arch
  leaps(W, a) { let x = -42; const R = [15, 11, 7.5, 5, 3], q = (a.t * .55) % 1; let g = 0; const tot = 83; R.forEach((r, i) => { const p = Array.from({ length: 13 }, (_, j) => { const u = j / 12; return [x + u * 2 * r, 0, 4 * u * (1 - u) * r * 4.1]; }), W0 = 2 * r; W.line(p, { w: 1.5 - i * .15, a: 1 - i * .13 }); W.line([[x, -7, 0], [x, 7, 0]], { a: .5 }); if (a.on && q * tot >= g && q * tot < g + W0) { const u = (q * tot - g) / W0; ball(W, x + u * W0, 0, 4 * u * (1 - u) * r * 4.1 + 4, 5.5 - i * .6, { near: 20 }); } g += W0; x += W0; }); if (!a.on) ball(W, -27, 0, 65, 5.5); W.line([[-44, -14, 0], [44, -14, 0], [44, 14, 0], [-44, 14, 0]], { shut: 1, a: .3, near: -30 }); },
  // a tape machine with two reels
  tape(W, a) { const w = a.t * (a.on ? 2.2 : 0); W.box(-42, -9, 0, 84, 20, 60); for (const s of [-1, 1]) { W.ring(15.5, 38, { at: [s * 20, -10], up: 1, near: 40, w: 1.3 }); W.ring(4, 38, { at: [s * 20, -10], up: 1, near: 40, n: 8 }); for (let i = 0; i < 3; i++) { const q = -w + i * TAU / 3; W.line([[s * 20 + cos(q) * 4, -10, 38 + sin(q) * 4], [s * 20 + cos(q) * 15, -10, 38 + sin(q) * 15]], { near: 40, a: .85 }); } } W.line([[-32, -10, 27], [-14, -10, 12], [14, -10, 12], [32, -10, 27]], { near: 41 }); W.box(-7, -13, 8, 14, 4, 9, { near: 44 }); },
  // an hourglass: the grains fall, and some fall up
  glass(W, a) { W.lathe([[27, 3], [26, 12], [3.5, 36], [26, 60], [27, 69]], { n: 12 }); W.slab([[-31, -31], [31, -31], [31, 31], [-31, 31]], 0, 3, { flat: 1, near: -30 }); W.slab([[-31, -31], [31, -31], [31, 31], [-31, 31]], 69, 72, { flat: 1, near: 20 }); for (let i = 0; i < 16; i++) { const up = i % 4 === 3, q = (a.t * (a.on ? .5 + i % 5 * .1 : .05) + i * .618) % 1, z = up ? 8 + q * 56 : 64 - q * 56, r = abs(z - 36) / 26 * 14, x = sin(i * 9.1) * r, y = cos(i * 5.3) * r - 6, s = 1.8 + a.l * 2; W.line([[x - s, y, z], [x, y, z + s], [x + s, y, z], [x, y, z - s]], { shut: 1, near: 42, a: 1 }); } },
  // strings over a round belly, which ring along
lyre(W, a) { const L = [], R = [], e = 14; for (let i = 0; i <= e; i++) { const u = i / e, w = 17 + 20 * sin(u * PI * .95) - 10 * u + (u > .8 ? (u - .8) * 60 : 0), z = 12 + u * 66; L.push([-w, z]); R.push([w, z]); } for (const S of [L, R]) { const d = S === L ? 1 : -1, v = [], f = []; S.forEach(([x, z], i) => { const t = 3.4 - i * .1; v.push([x - t, -3, z], [x + t, -3, z], [x + t, 4, z], [x - t, 4, z]); if (i) for (let j = 0; j < 4; j++) { const A = (i - 1) * 4, B = i * 4, k = (j + 1) % 4; f.push([A + j, A + k, B + k, B + j]); } }); W.solid(v, f, { w: .9 }); } W.box(-33, -3, 62, 66, 6, 5, { near: 6 }); W.lathe([[9, 0], [21, 5], [23, 13], [14, 22]], { n: 12, near: 4 }); for (let i = 0; i < 7; i++) { const x = -15 + i * 5, q = (a.on ? a.l : 0) * 4; W.line(Array.from({ length: 13 }, (_, j) => [x * (.6 + j / 12 * .8) + sin(j / 12 * PI) * sin(a.t * (50 + i * 9)) * q, -5, 18 + j / 12 * 45]), { near: 24, a: .85 }); } },
  // ---- rooms ----
  // a small theatre whose back wall moves away
stage(W, a) { const n = 5, g = 12 + a.l * 9, R = []; for (let k = 0; k < n; k++) { const q = .8 ** k, y = -32 + k * g, w = 44 * q, z0 = (1 - q) * 20, h = 66 * q; R.push([[-w, y, z0], [-w, y, z0 + h], [w, y, z0 + h], [w, y, z0]]); } for (let k = n - 1; k >= 0; k--) W.line(R[k], { shut: 1, w: 1.7 - k * .2, a: 1.1 - k * .15, near: 40 - k }); for (let i = 0; i < 4; i++) W.line(R.map((r) => r[i]), { a: .55, near: 30 }); const q = R[0], f = []; for (const s of [-1, 1]) for (let i = 0; i < 4; i++) { const x = s * (44 - i * 4.5); W.line(Array.from({ length: 9 }, (_, j) => { const u = j / 8; return [x + s * sin(u * PI) * i * 1.6 - s * (1 - u) * i * 2.2, -33, u * 66]; }), { near: 50, a: .8 }); } W.line(Array.from({ length: 25 }, (_, i) => [-44 + i / 24 * 88, -33.5, 66 - 8 * abs(sin(i / 24 * PI * 4))]), { near: 51 }); },
  // a dome as wide as the sky
  dome(W, a) { const g = 1 + a.l * .1, r = []; for (let i = 0; i <= 5; i++) { const q = i / 5 * PI / 2; r.push([max(2, cos(q) * 42 * g), sin(q) * 52 * g]); } W.lathe(r, { n: 16 }); W.ring(44, 0, { a: .6 }); if (a.on) for (let k = 0; k < 2; k++) { const q = (a.t * .35 + k / 2) % 1; W.ring(44 + q * 14, 0, { a: (1 - q) * .7, near: -60 }); } },
  // one big button, made to be hit
  button(W, a) { W.slab([[-36, -36], [36, -36], [36, 36], [-36, 36]], 0, 16, { flat: 1 }); W.lathe([[29, 16], [29, 20]], { n: 18, near: 10 }); const d = a.h * 9; W.lathe([[24, 20], [24, 34 - d], [20, 42 - d], [10, 47 - d]], { n: 18, near: 16, a: 1 + a.h * .5 }); for (const [x, y] of [[-30, -30], [30, -30], [30, 30], [-30, 30]]) W.ring(2.5, 16.4, { at: [x, y], n: 6, a: .6, near: 30 }); },
};
// where the amber bead sits that says "you can drag this": on the thing itself, mostly at the front of its foot, where a finger takes it
const GRIP = {
  pad: [0, -50, 4.5], keys: [0, -38, 3], pencil: [0, -42, 2.5], prism: [0, -18, 6], bellows: [0, -24, 12], knell: [0, -32, 7], tine: [0, -30, 7], larynx: [0, -15, 17], flock: [0, -34, 2], chops: [15, -33, 20], chords: [-22, -27, 20], arp: [0, 0, 77],
  owl: [0, -27, 12], press: [0, -20, 2.5], organ: [0, -12, 3.5], funnel: [0, -5, 9], scales: [0, -18, 2], flask: [0, -35, 4], burst: [0, 0, 39], blocks: [0, -34, 7], ribbons: [0, -14, 28], waist: [0, -34, 2], gyro: [0, 0, 40], leaps: [0, 0, 0], tape: [0, -9, 9],
  glass: [0, -31, 1.5], lyre: [0, -10, 9], stage: [0, -32, 0], dome: [0, -42, 2], button: [0, -36, 8],
};
// a line that is brighter where it is raised
Wire.prototype.warm = function (pts, hot, a, o) { const P = pts.map((p) => this.at(...p)), L = []; for (let i = 1; i < P.length; i++) { const h = max(hot[i], hot[i - 1]); L.push([P[i - 1][0], P[i - 1][1], P[i][0], P[i][1], a + h * 1.5]); } this.parts.push({ near: o.near, fill: [], L, w: 1 }); return this; };
if (typeof module !== 'undefined') module.exports = { Wire, MODEL, GRIP };
