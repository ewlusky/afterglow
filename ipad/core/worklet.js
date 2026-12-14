// AFTERGLOW's engine inside the audio thread: one WebAssembly instance that plays, fed by the page's messages.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
// Messages from the page: an array of [op, a, b, c]: op 0 MIDI (keyboard), 1 MIDI (pad or screen: every channel a
// finger), 2 a setting (g_set what, a, value), 3 a player event (g_post), 9 stop. Or a person's sound for a slot:
// { slot, key, sound, zones, nz, pcm: [{ data: Int16Array, frames, rate, ls, le, ch }] } (library.js prepare), or
// { clear: slot }, or { cap: 1 / 0 } (BOUNCE: what plays, sent back as it plays), or { keep: 'save' | 'load', id,
// bytes } (the loops' image). Back to the page, about 30 times a second: what plays now (g_snap, as a Float32Array);
// after a slot, { slot, key, ok }; while BOUNCE runs, about four times a second { capL, capR } (Float32Arrays), and
// { capEnd: true } after the last of them; after keep, { kept: id, v } (the image, or what g_keep_* answered).
// (engine.js has the same slot code for the page's fallback: keep the two in step.)

// the engine's memory past its own data, handed out for samples (first fit, freed ones joined up); it grows as needed
class Heap {
  constructor(E) { this.E = E; const a = (E.g_heap_base() + 15) & ~15; this.free = [[a, E.memory.buffer.byteLength]]; }
  alloc(n) {
    n = (n + 15) & ~15;
    for (let k = 0; k < 2; k++) {
      for (let i = 0; i < this.free.length; i++) {
        const [a, b] = this.free[i];
        if (b - a >= n) { if (b - a === n) this.free.splice(i, 1); else this.free[i] = [a + n, b]; return a; }
      }
      const mem = this.E.memory, old = mem.buffer.byteLength;
      try { mem.grow(Math.ceil((n + 65536) / 65536)); } catch (e) { return 0; }
      this.release(old, mem.buffer.byteLength - old);
    }
    return 0;
  }
  release(a, n) {
    this.free.push([a, a + ((n + 15) & ~15)]);       // (sizes as alloc rounded them)
    this.free.sort((x, y) => x[0] - y[0]);
    const f = [];
    for (const r of this.free) { const l = f[f.length - 1]; if (l && l[1] >= r[0]) l[1] = Math.max(l[1], r[1]); else f.push(r.slice()); }
    this.free = f;
  }
}
// a sound into a slot: the voices playing the slot stop, its old samples' memory is freed, the new ones copied in
function slotLoad(E, heap, mem, m) {
  E.g_pcm_clear(m.slot);
  for (const [a, n] of mem[m.slot] || []) heap.release(a, n);
  mem[m.slot] = [];
  const recs = [];
  for (const p of m.pcm) {
    const n = p.data.byteLength, a = n ? heap.alloc(n) : 0;
    if (n && !a) { for (const [x, k] of mem[m.slot]) heap.release(x, k); mem[m.slot] = []; return 0; }
    if (n) { new Int16Array(E.memory.buffer, a, p.data.length).set(p.data); mem[m.slot].push([a, n]); }
    recs.push([a, p.frames, p.rate, p.ls, p.le, p.ch]);
  }
  const sc = E.g_scratch(), b = new Uint8Array(E.memory.buffer), dv = new DataView(E.memory.buffer);
  b.set(new Uint8Array(m.sound), sc); b.set(new Uint8Array(m.zones), sc + 184);
  let o = sc + 184 + m.nz * 24;
  for (const r of recs) { for (let k = 0; k < 6; k++) dv.setUint32(o + 4 * k, r[k] >>> 0, true); o += 24; }
  const ok = E.g_pcm_slot(m.slot, m.nz, recs.length, 1);
  if (!ok) { for (const [x, k] of mem[m.slot]) heap.release(x, k); mem[m.slot] = []; }
  return ok;
}

// the loops' image out of the engine and into it (engine.js has the same for the page's fallback)
function keepSave(E) {
  const n = E.g_keep_save();
  return n > 0 ? new Uint8Array(E.memory.buffer, E.g_keep_buf(), n).slice() : n;
}
function keepLoad(E, bytes) {
  const b = new Uint8Array(bytes);
  if (!b.length || b.length > E.g_keep_cap()) return 0;
  new Uint8Array(E.memory.buffer, E.g_keep_buf(), b.length).set(b);
  return E.g_keep_load(b.length);
}

class GlowEngine extends AudioWorkletProcessor {
  constructor(options) {
    super();
    const o = options.processorOptions || {};
    this.E = new WebAssembly.Instance(new WebAssembly.Module(o.wasm), {}).exports;
    this.E.g_init(sampleRate);
    for (const ev of o.settings || []) this.apply(ev);   // what the page had set before the sound started
    this.snapLen = this.E.g_snap_len();
    this.every = Math.max(1, Math.round(sampleRate / 128 / 30));
    this.n = 0;
    this.alive = true;
    this.buf = null;
    this.heap = new Heap(this.E); this.mem = [];
    this.port.onmessage = (e) => {
      const d = e.data;
      if (Array.isArray(d)) { for (const ev of d) this.apply(ev); return; }
      if (d && d.slot != null) this.port.postMessage({ slot: d.slot, key: d.key, ok: slotLoad(this.E, this.heap, this.mem, d) });
      else if (d && d.clear != null) { this.E.g_pcm_clear(d.clear); for (const [a, n] of this.mem[d.clear] || []) this.heap.release(a, n); this.mem[d.clear] = []; }
      else if (d && d.keep) {                     // the loops' image: out (save), or in (load)
        const v = d.keep === 'save' ? keepSave(this.E) : keepLoad(this.E, d.bytes);
        this.port.postMessage({ kept: d.id, v }, v && v.buffer ? [v.buffer] : []);
      }
      else if (d && d.cap != null) { if (d.cap) this.capStart(); else { this.capSend(); this.cap = null; this.port.postMessage({ capEnd: true }); } }
    };
    this.cap = null;
  }
  // BOUNCE: the output, a quarter of a second at a time, to the page (which keeps it)
  capStart() { const n = Math.round(sampleRate / 4); this.cap = { L: new Float32Array(n), R: new Float32Array(n), at: 0 }; }
  capSend() {
    const c = this.cap; if (!c || !c.at) return;
    const L = c.L.slice(0, c.at), R = c.R.slice(0, c.at);
    this.port.postMessage({ capL: L, capR: R }, [L.buffer, R.buffer]);
    c.at = 0;
  }
  capPush(l, r) {
    const c = this.cap;
    let i = 0;
    while (i < l.length) {
      const k = Math.min(l.length - i, c.L.length - c.at);
      c.L.set(l.subarray(i, i + k), c.at); c.R.set(r.subarray(i, i + k), c.at);
      c.at += k; i += k;
      if (c.at >= c.L.length) this.capSend();
    }
  }
  apply(ev) {
    const E = this.E, op = ev[0];
    if (op === 0) E.g_midi(ev[1], ev[2], ev[3]);
    else if (op === 1) E.g_midi_pad(ev[1], ev[2], ev[3]);
    else if (op === 2) E.g_set(ev[1], ev[2], ev[3]);
    else if (op === 3) E.g_post(ev[1], ev[2], ev[3]);
    else if (op === 9) this.alive = false;
  }
  views(n) {                                           // (anew after the memory grew: a sound came in)
    const E = this.E, mem = E.memory.buffer;
    if (this.buf !== mem || this.vn !== n) {
      this.buf = mem; this.vn = n;
      this.l = new Float32Array(mem, E.g_out_l(), n);
      this.r = new Float32Array(mem, E.g_out_r(), n);
    }
  }
  process(inputs, outputs) {
    const out = outputs[0], L = out[0];
    if (!L) return this.alive;
    const n = L.length, E = this.E;
    E.g_render(n);
    this.views(n);
    L.set(this.l);
    if (out[1]) out[1].set(this.r);
    if (this.cap) this.capPush(this.l, this.r);
    if (++this.n >= this.every) {
      this.n = 0;
      this.port.postMessage(new Float32Array(E.memory.buffer, E.g_snap(), this.snapLen).slice());
    }
    return this.alive;
  }
}
registerProcessor('glow-engine', GlowEngine);
