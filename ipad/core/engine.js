// The page's side of AFTERGLOW's engine: a copy on the main thread for names, colours and grid notes, and the one in
// the AudioWorklet that plays. Every setting goes to both. Shared by the iPad apps (ATELIER first).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
const dec = new TextDecoder();

export const S = {                       // g_set / g_get ids (glue.c)
  SOUND: 1, MACRO: 2, LEVEL: 3, PAN: 4, MUTE: 5, SPACE: 10, VOLUME: 11, FEEL: 12, TEMPO: 13, TONE: 14, CLICK: 15,
  KEY: 20, SCALE: 21, GRID_OCT: 22, TR_OCT: 23, PAD_NOTES: 24, SLIDE_REL: 25, BEND: 26, MPE: 27, PAD_LINK: 28,
  CH_ON: 30, CH_TYPE: 31, CH_CPLX: 32, CH_STRUM: 33, CH_BASS: 34, CH_INVERT: 35, CH_SLIDE: 36,
  ARP_ON: 40, ARP_PRESET: 41, ARP_PATTERN: 42, ARP_DENSITY: 43, ARP_OCTAVES: 44, ARP_LATCH: 45,
  FX_KIND: 50, FX_X: 51, FX_Y: 52, FX_Z: 53, FX_LATCH: 54, VOICE_LIMIT: 60,
  // (Drums) a kit track's parts: PARTS_ON a = track; PART_* a = track | pad << 2 (ag_engine.h AGP_*)
  PARTS_ON: 70, PART_SOUND: 71, PART_PAD: 72, PART_PITCH: 73, PART_DECAY: 74, PART_TONE: 75, PART_LEVEL: 76, PART_ROLE: 77,
  // the groove (ag_play.h agp_groove_t): GV_DENS a = the group (KICK, SNARE, HATS, PERC); GV_LANES a bit a pad
  GV_TRACK: 80, GV_STYLE: 81, GV_DENS: 82, GV_SWING: 83, GV_VARY: 84, GV_LANES: 85,
};
// the player's events (ag_play.h PE_*: the engine's own numbers; test/drums.mjs checks the last one against it)
export const PE = { KEY: 1, KPRESS: 2, SELECT: 3, LINK_LOST: 4, SIDE: 5, SUSTAIN: 6, TRACK_OFF: 7, DEMO: 8, FX: 9, REC: 10,
  UNDO: 11, CLEAR: 12, CLEAR_ALL: 13, TRANSPORT: 14, BTN_REC: 15, BTN_PLAY: 16, PANIC: 17, SCR_ON: 18, SCR_EXPR: 19,
  SCR_OFF: 20, SCR_GAP: 21, GROOVE: 22, FILL: 23 };
// a part's role (ag_engine.h AGR_*): what kind of drum it is, for its colour, the groove and the hats' choke
// a track's loop (ag_play.h AGL_*): none; the count-in runs; its first take is laid; it plays; a layer is laid over it
export const LOOP = { EMPTY: 0, ARMED: 1, REC: 2, PLAY: 3, DUB: 4 };
// the player's messages (ag_play.h SAY_*)
export const SAY = { NONE: 0, SIDE: 1, SUSTAIN: 2, ARMED: 3, REC: 4, CLOSES: 5, LOOP: 6, LAYER: 7, LAYER_DONE: 8, UNDONE: 9,
  NOTHING_OFF: 10, CANCELLED: 11, CLEARED: 12, ALL_CLEARED: 13, FULL: 14, LAYERS_FULL: 15, PLAY: 16, STOP: 17, EMPTY: 18,
  NOTHING_LAID: 19, CLEAR_ASK: 20, PHRASE: 21, NO_LOOPS: 22 };
export const ROLE = { NONE: 0, KICK: 1, SNARE: 2, CLAP: 3, HAT: 4, OPEN: 5, CYMBAL: 6, TOM: 7, PERC: 8, FX: 9 };

export class Engine {
  static async load(base = '.') {
    const bytes = await (await fetch(base + '/engine.wasm', { cache: 'no-cache' })).arrayBuffer();
    const e = new Engine();
    e.bytes = bytes;
    e.base = base;
    e.E = (await WebAssembly.instantiate(bytes, {})).instance.exports;
    e.E.g_init(48000);
    e.log = [];                          // every setting so far: the worklet replays them when it starts
    e.node = null; e.ctx = null; e.snapCbs = [];
    e.snapLen = e.E.g_snap_len();
    e.builtin = e.E.g_builtin_count();
    e.slots = Array.from({ length: e.E.g_slots() }, () => null);   // a person's sounds in the engine: { key, bytes, used }
    e.pending = [];                      // slots filled before the sound started: sent when it does
    e.waits = new Map();                 // a slot's load, answered by the worklet
    e.answers = new Map(); e.askN = 0;   // the worklet's answers (the loops' keeping)
    return e;
  }
  str(p) { const b = new Uint8Array(this.E.memory.buffer); let e = p; while (b[e]) e++; return dec.decode(b.subarray(p, e)); }
  set(what, a, v) {
    this.E.g_set(what, a, v);
    const ev = [2, what, a, v];
    const i = this.log.findIndex((x) => x[1] === what && x[2] === a);
    if (i >= 0) this.log[i] = ev; else this.log.push(ev);
    if (this.node) this.node.port.postMessage([ev]);
  }
  get(what, a = 0) { return this.E.g_get(what, a); }
  post(ev, a = 0, b = 0) { this.E.g_post(ev, a, b); if (this.node) this.node.port.postMessage([[3, ev, a, b]]); }
  midi(s, d1, d2, pad) { if (this.node) this.node.port.postMessage([[pad ? 1 : 0, s, d1 | 0, d2 | 0]]); }
  onSnap(cb) { this.snapCbs.push(cb); }
  get running() { return !!(this.ctx && this.ctx.state === 'running'); }

  // Starts the sound. Call it from a tap: iPadOS only lets a page make sound after one. The engine plays in an
  // AudioWorklet; if that fails (an older browser), it plays from the page itself through a ScriptProcessor.
  async start() {
    if (this.ctx) { if (this.ctx.state !== 'running') await this.ctx.resume(); return; }
    try { if (navigator.audioSession) navigator.audioSession.type = 'playback'; } catch (e) { /* older Safari */ }
    const AC = window.AudioContext || window.webkitAudioContext;
    const ctx = new AC({ latencyHint: 'interactive' });
    this.ctx = ctx;
    const resumed = ctx.state === 'running' ? Promise.resolve() : ctx.resume();
    try {
      if (!ctx.audioWorklet) throw new Error('no AudioWorklet');
      await ctx.audioWorklet.addModule(this.base + '/worklet.js');
      const node = new AudioWorkletNode(ctx, 'glow-engine', {
        numberOfInputs: 0, numberOfOutputs: 1, outputChannelCount: [2],
        processorOptions: { wasm: this.bytes, settings: this.log.slice() },
      });
      const first = new Promise((res, rej) => {
        const t = setTimeout(() => rej(new Error('the worklet made no sound')), 3000);
        node.onprocessorerror = () => { clearTimeout(t); rej(new Error('the worklet failed')); };
        node.port.onmessage = (e) => { clearTimeout(t); res(); this.fromWorklet(e.data); node.port.onmessage = (e2) => this.fromWorklet(e2.data); };
      });
      node.connect(ctx.destination);
      this.node = node;
      await resumed;
      await first;
      this.mode = 'worklet';
      this.flush();
    } catch (e) {
      console.warn('ATELIER: AudioWorklet unavailable, playing from the page instead:', e && e.message);
      if (this.node && this.node.disconnect) try { this.node.disconnect(); } catch (x) { /* */ }
      this.startScript(ctx);
      await resumed;
      this.flush();
    }
    // Back from the Home Screen, a lock, a call or another app that took the sound (AUM, a video): iPadOS may have
    // paused or interrupted it. It comes back when the page shows again, or else on the next tap, which is what
    // iPadOS waits for (no reload needed).
    const wake = () => { if (this.ctx.state !== 'running') this.ctx.resume().catch(() => {}); };
    document.addEventListener('visibilitychange', () => { if (document.visibilityState === 'visible') wake(); });
    for (const t of ['pointerup', 'touchend', 'mousedown', 'keydown']) document.addEventListener(t, wake, { capture: true, passive: true });
  }
  snap(s) { for (const cb of this.snapCbs) cb(s); }
  fromWorklet(d) {
    if (d instanceof Float32Array) { this.snap(d); return; }
    if (d && d.capL) { this.capPush(d.capL, d.capR); return; }
    if (d && d.capEnd) { if (this.capDone) this.capDone(); return; }
    if (d && d.kept != null) { const f = this.answers.get(d.kept); if (f) { this.answers.delete(d.kept); f(d.v); } return; }
    if (d && d.slot != null) { const w = this.waits.get(d.slot); if (w) { this.waits.delete(d.slot); w(!!d.ok); } }
  }

  // ---- a person's own sounds (library.js prepare): into a slot of both copies of the engine ----
  // -> the sound's id for S.SOUND (a promise: the playing copy answers once it has the samples, false if there was no
  // room). A sound already in a slot is used again. Slots are reused oldest first, never one a track plays, and the
  // samples kept stay under 256 MB.
  soundIdOf(key) { const k = this.slots.findIndex((x) => x && x.key === key); return k < 0 ? -1 : this.builtin + k; }
  async putSound(d) {
    const have = this.soundIdOf(d.key);
    if (have >= 0) { this.slots[have - this.builtin].used = performance.now(); return have; }
    const playing = this.inUse();
    const free = () => this.slots.findIndex((x) => !x);
    const oldest = () => { let b = -1; this.slots.forEach((x, i) => { if (x && !playing.has(i) && (b < 0 || x.used < this.slots[b].used)) b = i; }); return b; };
    const total = () => this.slots.reduce((n, x) => n + (x ? x.bytes : 0), 0);
    while (total() + d.bytes > 256 * 1048576) { const o = oldest(); if (o < 0) break; this.clearSlot(o); }
    let k = free();
    if (k < 0) { k = oldest(); if (k < 0) throw new Error('every slot is playing'); this.clearSlot(k); }
    this.slots[k] = { key: d.key, bytes: d.bytes, used: performance.now() };
    // the copy for names, colours and the grid: the tables, no samples
    const E = this.E, sc = E.g_scratch(), b = new Uint8Array(E.memory.buffer);
    b.set(d.sound, sc); b.set(d.zones, sc + 184);
    E.g_pcm_slot(k, d.nz, 0, 0);
    const msg = { slot: k, key: d.key, sound: d.sound.buffer, zones: d.zones.buffer, nz: d.nz, pcm: d.pcm };
    const ok = await new Promise((res) => {
      this.waits.set(k, res);
      if (this.node) this.send(msg); else this.pending.push(msg);
      if (!this.node) { this.waits.delete(k); res(true); }   // (sent when the sound starts)
    });
    if (!ok) { this.slots[k] = null; E.g_pcm_clear(k); throw new Error('no room for that sound now: try a smaller one, or reload the page'); }
    return this.builtin + k;
  }
  // the slots a track plays, or a drum part does: never reused while they are
  inUse() {
    return new Set(this.log.filter((ev) => ev[0] === 2 && (ev[1] === S.SOUND || ev[1] === S.PART_SOUND) && ev[3] >= this.builtin)
      .map((ev) => ev[3] - this.builtin));
  }
  clearSlot(k) {
    this.slots[k] = null; this.E.g_pcm_clear(k);
    this.pending = this.pending.filter((m) => m.slot !== k);
    if (this.node) this.node.port.postMessage({ clear: k });
  }
  send(msg) {
    if (this.mode === 'script') { this.fromWorklet({ slot: msg.slot, ok: slotLoad(this.X, this.heap, this.mem, msg) }); return; }
    this.node.port.postMessage(msg, [msg.sound, msg.zones, ...msg.pcm.map((p) => p.data.buffer)]);
  }
  flush() { const p = this.pending; this.pending = []; for (const m of p) this.send(m); }
  startScript(ctx) {
    const X = new WebAssembly.Instance(new WebAssembly.Module(this.bytes), {}).exports;
    X.g_init(ctx.sampleRate);
    this.X = X; this.heap = new Heap(X); this.mem = [];
    for (const ev of this.log) applyEv(X, ev);
    const sp = ctx.createScriptProcessor(512, 0, 2);
    let since = 0;
    sp.onaudioprocess = (e) => {
      const L = e.outputBuffer.getChannelData(0), R = e.outputBuffer.getChannelData(1);
      for (let o = 0; o < L.length; o += 128) {
        const n = Math.min(128, L.length - o);
        X.g_render(n);
        L.set(new Float32Array(X.memory.buffer, X.g_out_l(), n), o);
        R.set(new Float32Array(X.memory.buffer, X.g_out_r(), n), o);
      }
      if (this.cap && this.capScript) this.capPush(L, R);
      since += L.length;
      if (since >= ctx.sampleRate / 30) { since = 0; this.snap(new Float32Array(X.memory.buffer, X.g_snap(), this.snapLen).slice()); }
    };
    sp.connect(ctx.destination);
    this.node = { port: { postMessage: (evs) => {
      if (Array.isArray(evs)) for (const ev of evs) applyEv(X, ev);
      else if (evs && evs.clear != null) { X.g_pcm_clear(evs.clear); for (const [a, n] of this.mem[evs.clear] || []) this.heap.release(a, n); this.mem[evs.clear] = []; }
    } } };
    this.mode = 'script';
  }
  // ---- the loops as bytes (the engine's "AGLK" image, as the FM-1 keeps them through a power-off), from the copy that
  // plays: keepSave() -> the image (a Uint8Array), 0 (no loop), -1 (a take or a layer is being laid, or a count-in runs);
  // keepLoad(bytes) -> 1 (the loops are back, stopped: PLAY plays them) or 0 (refused: no loop at all). -3: no answer.
  keepSave() {
    if (this.mode === 'script') return Promise.resolve(keepSave(this.X));
    return this.node ? this.ask({ keep: 'save' }) : Promise.resolve(0);
  }
  keepLoad(bytes) {
    if (this.mode === 'script') return Promise.resolve(keepLoad(this.X, bytes));
    if (!this.node) return Promise.resolve(0);
    const b = Uint8Array.from(bytes);
    return this.ask({ keep: 'load', bytes: b.buffer }, [b.buffer]);
  }
  ask(msg, transfer = []) {
    const id = ++this.askN;
    return new Promise((res) => {
      const t = setTimeout(() => { this.answers.delete(id); res(-3); }, 3000);
      this.answers.set(id, (v) => { clearTimeout(t); res(v); });
      this.node.port.postMessage({ ...msg, id }, transfer);
    });
  }
  // ---- BOUNCE: what plays, kept as it plays (16-bit stereo, at most maxSecs), then a WAV file -----------------------
  get bouncing() { return !!(this.cap && this.cap.on); }
  get bounceSecs() { return this.cap ? this.cap.frames / this.cap.rate : 0; }
  bounceStart(maxSecs = 600) {
    if (!this.ctx || !this.node) return false;
    this.cap = { on: true, rate: this.ctx.sampleRate, parts: [], frames: 0, max: Math.round(maxSecs * this.ctx.sampleRate), full: false };
    if (this.mode === 'script') this.capScript = true; else this.node.port.postMessage({ cap: 1 });
    return true;
  }
  capPush(L, R) {                                  // floats -> 16-bit, interleaved, with a little noise to dither
    const c = this.cap; if (!c || !c.on) return;
    const n = Math.min(L.length, c.max - c.frames);
    if (n <= 0) { c.full = true; return; }
    const o = new Int16Array(n * 2);
    for (let i = 0; i < n; i++) {
      const a = L[i] * 32767 + Math.random() - Math.random(), b = R[i] * 32767 + Math.random() - Math.random();
      o[2 * i] = a > 32767 ? 32767 : a < -32768 ? -32768 : Math.round(a);
      o[2 * i + 1] = b > 32767 ? 32767 : b < -32768 ? -32768 : Math.round(b);
    }
    c.parts.push(o); c.frames += n;
  }
  // -> a WAV Blob (null: nothing was kept)
  async bounceStop() {
    const c = this.cap; if (!c || !c.on) return null;
    if (this.mode === 'script') this.capScript = false;
    else await new Promise((res) => { const t = setTimeout(res, 1000); this.capDone = () => { clearTimeout(t); res(); }; this.node.port.postMessage({ cap: 0 }); });
    this.capDone = null; c.on = false; this.cap = null;
    return c.frames ? wavBlob(c.parts, c.frames, c.rate) : null;
  }
  latencyMs() {
    if (!this.ctx) return 0;
    return Math.round(((this.ctx.baseLatency || 0) + (this.ctx.outputLatency || 0)) * 1000);
  }

  // ---- names and colours ----
  sounds() {
    const E = this.E, out = [];
    for (let s = 0; s < E.g_sound_count(); s++) {
      out.push({ id: s, name: this.str(E.g_sound_name(s)), cat: this.str(E.g_cat_name(E.g_sound_cat(s))),
        kit: !!E.g_sound_is_kit(s), mono: !!E.g_sound_mono(s),
        col: [E.g_sound_col(s, 0), E.g_sound_col(s, 1)].map(hex),
        macros: [0, 1, 2].map((i) => this.str(E.g_sound_macro(s, i))) });
    }
    return out;
  }
  keyName(k) { return this.str(this.E.g_key_name(k)); }
  scaleNames() { const n = []; for (let i = 0; i < this.E.g_scale_count(); i++) n.push(this.str(this.E.g_scale_name(i))); return n; }
  scaleMenu() { return Array.from({ length: this.E.g_scale_count() }, (_, i) => this.E.g_scale_menu(i)); }   // the order a person reads them in
  names(fn, count) { const n = []; for (let i = 0; i < count; i++) n.push(this.str(fn(i))); return n; }
  chordTypes() { return this.names(this.E.g_chord_type_name, 8); }
  chordCplx() { return this.names(this.E.g_chord_cplx_name, 6); }
  arpPatterns() { return this.names(this.E.g_arp_pat_name, 10); }
  arpPresets() { return this.names(this.E.g_arp_preset_name, 10); }
  fxList() {
    const E = this.E, out = [];
    for (let k = 0; k < 14; k++) out.push({ id: k, name: this.str(E.g_fx_name(k)), family: E.g_fx_family(k),
      macros: [0, 1, 2].map((i) => this.str(E.g_fx_macro(k, i))), col: [E.g_fx_col(k, 0), E.g_fx_col(k, 1)].map(hex) });
    return out;
  }
  kitPads(s) { const E = this.E, out = []; for (let p = 0; p < 16; p++) out.push({ col: hex(E.g_kit_col(s, p)), name: this.str(E.g_kit_pad(s, p)) }); return out; }
  grooveStyles() { const n = this.E.g_get(92, 0); return this.names(this.E.g_groove_style_name, n); }
  gridN() { return this.E.g_grid_n(); }
  view(track) { if (this.E.g_view) this.E.g_view(track); }   // the track the grid shows (this copy never takes PE_SELECT)
  clickNames() { return this.names(this.E.g_click_name, 4); }
  gridNote(track, col, row) { return this.E.g_grid_note(track, col, row); }
  inScale(note) { return !!this.E.g_in_scale(note); }
  isRoot(note) { return !!this.E.g_is_root(note); }
  degree(track, d) {
    const E = this.E, n = E.g_degree_chord(track, d);
    if (!n) return null;
    const root = E.g_degree_root(), ivs = E.g_degree_ivs();
    const notes = []; for (let i = 0; i < n; i++) notes.push((ivs >>> (5 * i)) & 31);
    return { n, root, ivs, notes, name: this.str(E.g_chord_name(root, ivs, n)), numeral: this.str(E.g_numeral(d, ivs, n)).replace(/o$/, '°') };
  }
  chordName(root, ivs, n) { return this.str(this.E.g_chord_name(root, ivs, n)); }
  arpLayer(track, l) {
    const E = this.E, on = E.g_arp_layer(track, l);
    return { on: !!on, steps: E.g_arp_steps(), hits: E.g_arp_hits() >>> 0, len96: E.g_arp_len96() };
  }
}

// (the same as worklet.js's: the page's fallback plays from here, and the tests use them)
export class Heap {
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
// the loops' image out of an engine and into one (worklet.js has the same: keep the two in step)
export function keepSave(E) {
  const n = E.g_keep_save();
  return n > 0 ? new Uint8Array(E.memory.buffer, E.g_keep_buf(), n).slice() : n;
}
export function keepLoad(E, bytes) {
  const b = new Uint8Array(bytes);
  if (!b.length || b.length > E.g_keep_cap()) return 0;
  new Uint8Array(E.memory.buffer, E.g_keep_buf(), b.length).set(b);
  return E.g_keep_load(b.length);
}
export function slotLoad(E, heap, mem, m) {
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

function applyEv(E, ev) {
  const op = ev[0];
  if (op === 0) E.g_midi(ev[1], ev[2], ev[3]);
  else if (op === 1) E.g_midi_pad(ev[1], ev[2], ev[3]);
  else if (op === 2) E.g_set(ev[1], ev[2], ev[3]);
  else if (op === 3) E.g_post(ev[1], ev[2], ev[3]);
}

export function hex(c) { return '#' + ((c >>> 0) & 0xffffff).toString(16).padStart(6, '0'); }

// The snapshot's layout (glue.c g_snap)
// a 16-bit stereo WAV from interleaved parts
export function wavBlob(parts, frames, rate) {
  const h = new DataView(new ArrayBuffer(44)), bytes = frames * 4;
  const tag = (o, t) => { for (let i = 0; i < 4; i++) h.setUint8(o + i, t.charCodeAt(i)); };
  tag(0, 'RIFF'); h.setUint32(4, 36 + bytes, true); tag(8, 'WAVE'); tag(12, 'fmt ');
  h.setUint32(16, 16, true); h.setUint16(20, 1, true); h.setUint16(22, 2, true); h.setUint32(24, rate, true);
  h.setUint32(28, rate * 4, true); h.setUint16(32, 4, true); h.setUint16(34, 16, true); tag(36, 'data'); h.setUint32(40, bytes, true);
  return new Blob([h.buffer, ...parts], { type: 'audio/wav' });
}
export function readSnap(s, voices) {
  const v = [];
  for (let i = 0; i < voices; i++) {
    const o = 16 + i * 8;
    if (s[o] >= 0 && s[o + 1] >= 0) v.push({ track: s[o], note: s[o + 1], pitch: s[o + 2], press: s[o + 3], slide: s[o + 4], amp: s[o + 5] });
  }
  let o = 16 + voices * 8;
  const fx = []; for (let i = 0; i < 7; i++) { fx.push({ lvl: s[o], tail: s[o + 1] }); o += 2; }
  const arpPos = [s[o], s[o + 1], s[o + 2]]; o += 3;
  const tm = [s[o], s[o + 1], s[o + 2], s[o + 3], s[o + 4]]; o += 5;
  const peak = [s[o], s[o + 1], s[o + 2], s[o + 3]];
  const ivs = ((s[o + 4] << 15) | s[10]) >>> 0;
  const gv = { run: !!s[o + 5], step: s[o + 6], bar: s[o + 7], fill: !!s[o + 8], hits: s[o + 11] };
  const clock = { run: !!s[o + 9], beat: s[o + 10], count: s[o + 12], bar: s[o + 13] };
  o += 14;
  const loops = { rec: s[o], target: s[o + 1], mem: s[o + 2], any: !!s[o + 3], tracks: [] };
  const say = { code: s[o + 4], arg: s[o + 5], n: s[o + 6] };
  o += 7;
  for (let t = 0; t < 4; t++, o += 4) loops.tracks.push({ st: s[o], bars: s[o + 1], layers: s[o + 2], pos: s[o + 3] / 256 });
  loops.notes = s[o]; const demo = !!s[o + 1];
  return { outPeak: s[0], nVoices: s[1], sel: s[2], fingers: s[3], sustain: s[4],
    chord: { track: s[5], root: s[6], deg: s[7], m: s[8], bass: s[9], ivs, n: s[11] },
    arp: { run: s[12], held: s[13], n: s[14], pos: arpPos }, notesN: s[15], voices: v, fx, tm, peak, gv, clock, loops, say, demo };
}
