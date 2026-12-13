// AFTERGLOW's engine inside the audio thread: one WebAssembly instance that plays, fed by the page's messages.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
// Messages from the page: an array of [op, a, b, c]: op 0 MIDI (keyboard), 1 MIDI (pad or screen: every channel a
// finger), 2 a setting (g_set what, a, value), 3 a player event (g_post), 9 stop. Back to the page, about 30 times a
// second: what plays now (g_snap, as a Float32Array).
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
    this.port.onmessage = (e) => { for (const ev of e.data) this.apply(ev); };
  }
  apply(ev) {
    const E = this.E, op = ev[0];
    if (op === 0) E.g_midi(ev[1], ev[2], ev[3]);
    else if (op === 1) E.g_midi_pad(ev[1], ev[2], ev[3]);
    else if (op === 2) E.g_set(ev[1], ev[2], ev[3]);
    else if (op === 3) E.g_post(ev[1], ev[2], ev[3]);
    else if (op === 9) this.alive = false;
  }
  views(n) {                                           // (the engine never grows its memory: the views stay good)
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
    if (++this.n >= this.every) {
      this.n = 0;
      this.port.postMessage(new Float32Array(E.memory.buffer, E.g_snap(), this.snapLen).slice());
    }
    return this.alive;
  }
}
registerProcessor('glow-engine', GlowEngine);
