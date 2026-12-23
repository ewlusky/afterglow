// A pretend Lightpad for the tests: what a Lightpad Block running ROLI's firmware does with a host's SysEx, as far as
// AFTERGLOW's driver (app/ag_pad.c, app/ag_grid.c) needs it. The messages follow ROLI's roli_blocks_basics (ISC,
// (c) 2020 ROLI Ltd): settings kept and read back, API mode (let go after 5 s without a ping), packets written into its
// program + heap area and acknowledged, our program answering PING once every byte of it is in place, its side button.
// With opts.finger a finger is on it all the while: ROLI's own word of a touch (its protocol's 0x10 to 0x15) comes
// before everything else in every packet, as a block in API mode tells of every touch beside what its program does.
// It also notes anything a test must never see: a program saved as the pad's default (command 5), a write outside the
// area. Plain ES module with no imports: the page test puts it into the page as it is.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
export const FC = (s) => ((s.charCodeAt(0) << 24) | (s.charCodeAt(1) << 16) | (s.charCodeAt(2) << 8) | s.charCodeAt(3)) >>> 0;
const AREA = 7200, HEAP_PAD = 124;

function checksum(p) { let c = p.length & 0xff; for (const x of p) c = (c + c * 2 + x) & 0xff; return c & 0x7f; }
class Bits {                                     // 7 bits a byte, low bits first
  constructor(b) { this.b = b || []; this.i = 0; this.bit = 0; this.w = 0; }
  get(n) {
    let v = 0, s = 0;
    while (n > 0 && this.i < this.b.length) {
      let take = 7 - this.bit; if (take > n) take = n;
      v |= ((this.b[this.i] >> this.bit) & ((1 << take) - 1)) << s;
      s += take; n -= take; this.bit += take;
      if (this.bit >= 7) { this.bit = 0; this.i++; }
    }
    return v >>> 0;
  }
  left() { return (this.b.length - this.i) * 7 - this.bit; }
  put(v, n) {
    v = v >>> 0;
    while (n > 0) {
      if (this.w === 0) this.b.push(0);
      let take = 7 - this.w; if (take > n) take = n;
      this.b[this.b.length - 1] |= (v & ((1 << take) - 1)) << this.w;
      v = v >>> take; n -= take; this.w = (this.w + take) % 7;
    }
    return this;
  }
}

export class FakePad {
  // program: AFTERGLOW GRID's bytes (pad/afterglow-grid.bin), to know when it is in place. opts.version: what its PONG says
  constructor(program, opts = {}) {
    this.program = program; this.version = opts.version || 5;
    this.mem = new Uint8Array(AREA);
    // its settings as ROLI Dashboard left them (lightpad-block-facts: MPE on one channel, the 4 x 4 grid)
    this.config = new Map([[2, 1], [0, 1], [1, 1], [3, 48], [6, 74], [7, 2], [20, 4], [22, 0], [23, 0], [5, 0], [4, 0]]);
    this.api = false; this.running = false; this.lastPacket = 0; this.apiAt = 0; this.now = 0;
    this.events = []; this.sets = []; this.asks = 0; this.packets = 0; this.pings = 0; this.bad = [];
    this.out = [];                               // what it sends back, for the test to deliver
    this.silent = !!opts.silent;                 // (a pad that answers nothing at all)
    this.noAck = !!opts.noAck;                   // (a pad that takes no program: its packets never acknowledged)
    this.finger = opts.finger || 0;              // (a finger on it: ROLI's own word of it, 0x10 .. 0x15, first in every packet)
  }
  // a SysEx from the host
  receive(bytes, now = this.now) {
    this.now = now;
    const d = Array.from(bytes), n = d.length;
    if (n < 9 || d[0] !== 0xF0 || d[1] || d[2] !== 0x21 || d[3] !== 0x10 || d[4] !== 0x77 || d[n - 1] !== 0xF7) { this.bad.push('not BLOCKS'); return; }
    const body = d.slice(6, n - 2);
    if (checksum(body) !== d[n - 2]) { this.bad.push('checksum'); return; }
    if (d.some((x, i) => i > 0 && i < n - 1 && x > 127)) { this.bad.push('a byte over 127'); return; }
    if (this.silent) return;
    const r = new Bits(body), type = r.get(7);
    if (type === 0x01) {                         // a device command
      const cmd = r.get(9);
      if (cmd === 0) { this.api = true; this.apiAt = now; }
      else if (cmd === 2) { this.letGo(); }
      else if (cmd === 3) { if (this.api) this.apiAt = now; this.pings++; this.send((w) => w.put(0x02, 7).put(this.lastPacket, 10)); }
      else this.bad.push('command ' + cmd);       // (5: the program saved as its default: never)
    } else if (type === 0x10) {                  // a setting
      const cmd = r.get(4);
      if (cmd === 0) { const id = r.get(8), v = r.get(32) | 0; this.config.set(id, v); this.sets.push([id, v]); }
      else if (cmd === 1) {
        r.get(32); const id = r.get(8), v = this.config.has(id) ? this.config.get(id) : 0; this.asks++;
        this.send((w) => w.put(0x18, 7).put(4, 4).put(id, 8).put(v, 32).put(-10, 32).put(127, 32));
      } else this.bad.push('config ' + cmd);
    } else if (type === 0x02) {                  // packets of the shared memory: written, then acknowledged
      if (!this.api) { this.bad.push('a write outside API mode'); return; }
      const pk = r.get(16) & 1023; let at = 0, last = 0;
      const set = (v) => { if (at < 0 || at >= AREA) { this.bad.push('a write at ' + at); return; } this.mem[at++] = v; last = v; };
      for (;;) {
        const op = r.get(3);
        if (op === 0 || op === 1) break;
        if (op === 2) at += r.get(4);
        else if (op === 3) at += r.get(8);
        else if (op === 4) { for (;;) { set(r.get(8)); if (!r.get(1)) break; } }
        else if (op === 5) { const c = r.get(4), v = r.get(8); for (let i = 0; i < c; i++) set(v); }
        else if (op === 6) { const c = r.get(4); for (let i = 0; i < c; i++) set(last); }
        else if (op === 7) { const c = r.get(8), v = r.get(8); for (let i = 0; i < c; i++) set(v); }
      }
      if (this.noAck) return;
      this.packets++; this.lastPacket = pk;
      this.running = this.program.every((x, i) => this.mem[i] === x);
      this.send((w) => w.put(0x02, 7).put(pk, 10));
    } else if (type === 0x03) {                  // a message to the program
      const a = r.get(32), b = r.get(32), c = r.get(32);
      this.events.push([a, b, c]);
      if (this.api && this.running && a === FC('PING')) this.send((w) => w.put(0x28, 7).put(FC('PONG'), 32).put(b, 32).put(this.version, 32));
    } else this.bad.push('type ' + type);
  }
  // time passes: API mode ends 5 s after the last ping, and the pad runs its own program again
  at(now) { this.now = now; if (this.api && now - this.apiAt > 5000) this.letGo(); }
  letGo() { this.api = false; this.running = false; }
  // its side button: in API mode it is reported; else ROLI's program steps its grid 1, 2, 4, 5 with it
  press(down) {
    if (this.api) { this.send((w) => w.put(down ? 0x20 : 0x21, 7).put(0, 5).put(0, 12)); return; }
    if (down) { const g = this.config.get(20) || 5, G = [1, 2, 4, 5]; this.config.set(20, G[(G.indexOf(g) + 1) % 4]); }
  }
  send(fill) {
    const w = new Bits().put(this.now >>> 0, 32);
    if (this.finger) {                           // ROLI's protocol: 5 its time, 5 the finger, 12 12 8 where; from 0x13 on 8 8 8 how fast
      w.put(this.finger, 7).put(3, 5).put(1, 5).put(1234, 12).put(3210, 12).put(200, 8);
      if (this.finger >= 0x13) w.put(0x55, 8).put(0x2A, 8).put(0x7F, 8);
    }
    fill(w); w.put(0, 7);
    this.out.push(Uint8Array.from([0xF0, 0x00, 0x21, 0x10, 0x77, 0x41, ...w.b, checksum(w.b), 0xF7]));
  }
  take() { const o = this.out; this.out = []; return o; }
  // what our program would paint: the 25 words AFTERGLOW put into its heap, and how many screens it has been given
  words() { const b = this.program.length + HEAP_PAD, m = this.mem; return Array.from({ length: 25 }, (_, i) => (m[b + i * 4] | m[b + i * 4 + 1] << 8 | m[b + i * 4 + 2] << 16 | m[b + i * 4 + 3] << 24) >>> 0); }
  screens() { return this.mem[this.program.length + HEAP_PAD + 100]; }
  eventsOf(name) { const k = FC(name); return this.events.filter((e) => e[0] === k); }
}
