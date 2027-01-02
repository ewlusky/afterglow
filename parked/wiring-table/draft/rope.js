// A fiber: sixteen points that remember where they were (Verlet), held together a little at a time (Jakobsen). It hangs toward you, stretches
// when its ends are pulled apart and never breaks, and once it is still it costs nothing. Lengths are in the table's own units. MIT, (c) 2026 Evan (ewlusky)
class Rope {
  constructor(ax, ay, bx, by, n = 16) { this.n = n; this.x = new Float32Array(n); this.y = new Float32Array(n); this.px = new Float32Array(n); this.py = new Float32Array(n); this.a = [ax, ay]; this.b = [bx, by]; this.freeB = this.freeA = false; this.grab = null; this.still = 0; this.rest = Math.hypot(bx - ax, by - ay) * 1.05 + 4; for (let i = 0; i < n; i++) { const u = i / (n - 1); this.x[i] = this.px[i] = ax + (bx - ax) * u; this.y[i] = this.py[i] = ay + (by - ay) * u; } }
  ends(ax, ay, bx, by) { if (Math.abs(ax - this.a[0]) + Math.abs(ay - this.a[1]) + Math.abs(bx - this.b[0]) + Math.abs(by - this.b[1]) > .02) { this.still = 0; this.woke = 1; } this.a[0] = ax; this.a[1] = ay; this.b[0] = bx; this.b[1] = by; }
  shift(dx, dy, w) { for (let i = 0; i < this.n; i++) { const k = w(i / (this.n - 1)); this.x[i] += dx * k; this.px[i] += dx * k; this.y[i] += dy * k; this.py[i] += dy * k; } }
  kick(vx, vy, from = 0) { for (let i = 1; i < this.n; i++) { const u = i / (this.n - 1), k = Math.max(0, u - from); this.px[i] -= vx * k / 120; this.py[i] -= vy * k / 120; } this.still = 0; this.woke = 1; }
  pluck(i, d) { const n = this.n; for (let j = 1; j < n - 1; j++) { const k = Math.exp(-((j - i) ** 2) / 5), q = Math.atan2(this.b[1] - this.a[1], this.b[0] - this.a[0]); this.px[j] += Math.sin(q) * d * k; this.py[j] -= Math.cos(q) * d * k; } this.still = 0; this.woke = 1; }
  want(D) { return D * 1.006 + Math.abs(this.b[0] - this.a[0]) * .05 + 4; }   // what runs across hangs, what runs down the table lies nearly straight
  step(dt) {
    if (this.still > 30 && !this.grab) return false; if (this.still === 0 && this.woke) this.age2 = 0; this.woke = 0; const { n, x, y, px, py } = this, free = this.freeA || this.freeB, age = this.age2 = (this.age2 || 0) + dt, damp = free ? .993 : age > 2 ? .5 : age > 1.3 ? .84 : this.move < .6 ? .925 : .965, g = free ? 0 : -430 * dt * dt; let m = 0;
    const D = Math.hypot(this.b[0] - this.a[0], this.b[1] - this.a[1]);
    if (free) { this.reel = (this.reel || 0) + dt; this.rest = Math.max(0, this.rest - (260 + 2300 * this.reel) * dt); } else if (!this.hold) { const want = this.want(D); this.rest += (want - this.rest) * (want > this.rest ? 2.2 : this.rest > want * 1.3 + 30 ? 14 : 3.5) * dt; } else this.rest = Math.max(D * 1.03, this.rest + (D * 1.05 - this.rest) * 6 * dt);
    for (let i = 1; i < n - 1 + (this.freeB ? 1 : 0); i++) { const vx = (x[i] - px[i]) * damp, vy = (y[i] - py[i]) * damp; px[i] = x[i]; py[i] = y[i]; x[i] += vx; y[i] += vy + g; m = Math.max(m, Math.abs(vx) + Math.abs(vy)); }
    const L = this.rest / (n - 1); for (let k = 0; k < 9; k++) { x[0] = this.a[0]; y[0] = this.a[1]; if (!this.freeB) { x[n - 1] = this.b[0]; y[n - 1] = this.b[1]; } if (this.grab) { x[this.grab.i] = this.grab.x; y[this.grab.i] = this.grab.y; this.woke = 1; }
      for (let i = 1; i < n; i++) { const dx = x[i] - x[i - 1], dy = y[i] - y[i - 1], d = Math.hypot(dx, dy) || 1e-6; if (d <= L && !free) continue; const q = (d - L) / d * .5, p = i === 1, r = i === n - 1 && !this.freeB; if (!p) { x[i - 1] += dx * q * (r ? 2 : 1); y[i - 1] += dy * q * (r ? 2 : 1); } if (!r) { x[i] -= dx * q * (p ? 2 : 1); y[i] -= dy * q * (p ? 2 : 1); } } }
    x[0] = this.a[0]; y[0] = this.a[1]; if (!this.freeB) { x[n - 1] = this.b[0]; y[n - 1] = this.b[1]; }
    this.move = m; this.still = m < .03 && Math.abs(this.rest - this.want(D)) < .6 ? this.still + 1 : 0; if (age > 2.4 && m < .4 && !this.hold && !free && !this.grab) this.still = 31; return true;
  }
  turn() { this.x.reverse(); this.y.reverse(); this.px.reverse(); this.py.reverse(); const a = this.a; this.a = this.b; this.b = a; if (this.grab) this.grab.i = this.n - 1 - this.grab.i; }
  // a still curve for those who asked for less movement
  flat() { const { n, a, b } = this, D = Math.hypot(b[0] - a[0], b[1] - a[1]); for (let i = 0; i < n; i++) { const u = i / (n - 1); this.x[i] = this.px[i] = a[0] + (b[0] - a[0]) * u; this.y[i] = this.py[i] = a[1] + (b[1] - a[1]) * u - Math.sin(u * Math.PI) * Math.min(26, D * .1); } this.still = 99; }
}
if (typeof module !== 'undefined') module.exports = { Rope };
