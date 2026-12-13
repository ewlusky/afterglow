// A ROLI Lightpad on the iPad, driven the way the FM-1's AFTERGLOW drives it. The engine's copy on the page (it never
// plays) runs the FM-1's own driver: ag_pad.c keeps the pad's settings in step with the engine's (MPE, glide range,
// slide mode, its key, scale, octave and grid, the feel) and ag_grid.c puts AFTERGLOW GRID into the pad's memory (RAM
// only: never its firmware, never its default program; the pad runs its own again when it is let go). This carries the
// SysEx both ways through Web MIDI, paints the page's own grid on the pad, NOISE's way, and hands the side button to
// the page. Shared by the iPad apps.
// Needs Web MIDI with SysEx: the MIDIWeb Browser app on an iPad (Safari has no Web MIDI), Chrome on a computer.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
import { S } from './engine.js';

export const PAD = { OFF: 0, WAIT: 1, API: 2, LOAD: 3, HELLO: 4, ON: 5, FAIL: 6 };   // ag_grid.h AGRID_*
export const SWEEP = { UP: 0, DOWN: 1, LEFT: 2, RIGHT: 3, NONE: -1 };               // ag_grid.h AGRID_UP ..
export const INFO = { STATE: 0, VERSION: 1, HELD: 2, DOWN_N: 3, UP_N: 4, T_DOWN: 5, LINKED: 6, ANSWERS: 7, SIDE_N: 8,
  SLIDE_MODE: 9, MPE: 10, GRID: 11, SET_DONE: 12, SENT: 13, HEARD: 14, PACKETS: 15, RESENDS: 16, FAIL: 17 };   // glue.c g_pad_info
const ASK_YES = 1, ASK_API = 2, ASK_NO = 3;     // ag_pad.h APAD_ASK_*: the pad answers what it is asked (or never)
const OWN = 0x80000000;                          // ag_grid.h AGRID_OWN: the word's RRGGBB is the pad's own colour
const OUT_OF_KEY = 0x373744, ROOT = 0xFFFFFF;
const AWAY_MS = 3000;                            // no tick for this long (the page was hidden): the pad has let our
                                                 // program go by itself (API mode lasts 5 s without a ping): link again
export const isLightpad = (port) => /lightpad/i.test((port && port.name) || '');
const rgb = (c) => {                             // 0xRRGGBB, '#rrggbb' or 'rgb(r, g, b)'
  if (typeof c === 'number') return c & 0xFFFFFF;
  const m = /^rgb\((\d+)\D+(\d+)\D+(\d+)/.exec(String(c));
  return m ? (+m[1] << 16 | +m[2] << 8 | +m[3]) & 0xFFFFFF : parseInt(String(c).replace('#', '').slice(0, 6), 16) || 0;
};
const ms = (t) => Math.floor(t) >>> 0;

export class Lightpad {
  // eng: the page's Engine. opts:
  //   screen(): the grid as the page shows it: { n, fills: n*n colours (row 0 at the bottom, as eng.gridNote), kit,
  //             col: the sound's first colour } — painted on the pad whenever it changes
  //   track(): the track it shows (a change sweeps the new screen in from the side it came from); tracks: how many
  //   side(): the side button was tapped (the page's next track)
  //   changed(): the pad's state changed (to show it)
  constructor(eng, opts = {}) {
    this.eng = eng; this.E = eng.E; this.opts = opts;
    this.inp = null; this.out = null; this.part = null;
    this.state = PAD.OFF; this.key = null; this.shown = -1; this.last = 0; this.painted = -1e9;
    this.up = 0; this.side = 0; this.set = false; this.rel = false; this.err = null;
  }
  get linked() { return !!this.out; }
  get lit() { return this.state === PAD.ON; }
  info(i) { return this.E.g_pad_info(i); }
  // what the header says: the pad lit with the page's grid, loading, or playing its own program (notes only)
  get label() {
    if (!this.out) return '';
    if (this.state === PAD.ON) return 'LIGHTPAD ✓';
    return this.state === PAD.FAIL || this.err || this.info(INFO.ANSWERS) === ASK_NO ? 'LIGHTPAD' : 'LIGHTPAD …';
  }

  attach(input, output, now = performance.now()) {
    if (this.out === output && this.inp === input) return;
    if (this.out) this.detach(now);
    this.inp = input; this.out = output; this.err = null; this.part = null;
    this.link(now);
  }
  detach(now = performance.now()) {
    if (!this.out) return;
    this.E.g_pad_link(0, ms(now));
    this.inp = null; this.out = null; this.part = null;
    this.engine(false, false);
    this.status(PAD.OFF);
  }
  link(now) {
    this.E.g_pad_link(1, ms(now));
    this.key = null; this.shown = -1; this.last = now;
    this.up = this.info(INFO.UP_N); this.side = this.info(INFO.SIDE_N);
    this.status(this.info(INFO.STATE));
  }

  // a MIDI message from the pad's input: true when it was ours (SysEx), else the page plays it
  handle(data, now = performance.now()) {
    if (!this.out || !data || !data.length) return false;
    let d = data;
    if (d[0] !== 0xF0) {
      if (!this.part || (d[0] >= 0x80 && d[0] !== 0xF7)) { this.part = null; return false; }   // a note: the page's
      const j = new Uint8Array(this.part.length + d.length); j.set(this.part); j.set(d, this.part.length); d = j;   // (a SysEx in pieces)
    }
    this.part = null;
    if (d[d.length - 1] !== 0xF7) { if (d.length < 256) this.part = Uint8Array.from(d); return true; }
    if (d.length <= 256) {
      new Uint8Array(this.E.memory.buffer, this.E.g_pad_io(), d.length).set(d);
      this.E.g_pad_rx(d.length, ms(now));
    }
    return true;
  }

  // call every 10 ms or so: what goes to the pad, the screen, the side button, the engine's pad settings
  tick(now = performance.now()) {
    if (!this.out) return;
    if (now - this.last > AWAY_MS) { this.E.g_pad_link(0, ms(now)); this.link(now); }   // (back from hidden)
    this.last = now;
    const E = this.E;
    for (let k = 0; k < 8; k++) {
      const n = E.g_pad_tick(ms(now));
      if (!n) break;
      try { this.out.send(new Uint8Array(E.memory.buffer, E.g_pad_io(), n).slice()); }
      catch (e) { this.err = e; break; }          // (no SysEx allowed after all: the pad plays its own program)
    }
    const st = this.info(INFO.STATE);
    if (st !== PAD.ON) this.key = null;
    else if (now - this.painted >= 40) { this.painted = now; this.paint(); }   // (the page's grid, 25 times a second)
    // the side button: AFTERGLOW GRID reports it pressed and let go; ROLI's own program changes its grid with it
    const up = this.info(INFO.UP_N), side = this.info(INFO.SIDE_N);
    if (up !== this.up) { this.up = up; if (st === PAD.ON && this.opts.side) this.opts.side(); }
    if (side !== this.side) { this.side = side; if (st !== PAD.ON && this.opts.side) this.opts.side(); }
    const ans = this.info(INFO.ANSWERS), set = ans === ASK_YES || ans === ASK_API;
    this.engine(set, set && this.info(INFO.SLIDE_MODE) === 2);
    this.status(st);
  }

  // the playing copy: every channel the pad sends on is a finger; slide measured from where the finger landed
  engine(set, rel) {
    if (set !== this.set) { this.set = set; this.eng.set(S.PAD_LINK, 0, set ? 1 : 0); }
    if (rel !== this.rel) { this.rel = rel; this.eng.set(S.SLIDE_REL, 0, rel ? 1 : 0); }
  }
  status(st) {
    if (st === this.state) return;
    this.state = st;
    if (this.opts.changed) this.opts.changed(this);
  }

  // the page's grid on the pad (app.c's gw_grid): a melodic sound in its two colours, a kit a colour a drum; the screen
  // sweeps in from the side the track came from
  paint(force) {
    const s = this.opts.screen ? this.opts.screen() : null;
    if (!s) return;
    const t = this.opts.track ? this.opts.track() : 0, n = s.n;
    const key = n + '|' + (s.kit ? 1 : 0) + '|' + s.fills.join(',');
    if (!force && key === this.key && t === this.shown) return;
    const NT = this.opts.tracks || 4;
    const sweep = this.shown < 0 ? SWEEP.DOWN : t !== this.shown ? (t === (this.shown + 1) % NT ? SWEEP.RIGHT : SWEEP.LEFT) : SWEEP.NONE;
    const w = new Uint32Array(this.E.memory.buffer, this.E.g_pad_words(), 25);
    w.fill(0);
    for (let r = 0; r < n; r++) for (let c = 0; c < n; c++) w[(n - 1 - r) * n + c] = (OWN | rgb(s.fills[r * n + c])) >>> 0;
    if (!s.kit) this.E.g_pad_colours(ROOT, rgb(s.col ? s.col : 0xFFBA41), OUT_OF_KEY);
    this.E.g_pad_screen(n * n, sweep);
    this.key = key; this.shown = t;
  }
}

// The Lightpad among the MIDI ports (its input and output share a name), or none
export function findLightpad(access) {
  let inp = null, out = null;
  for (const p of access.inputs.values()) if (isLightpad(p) && p.state !== 'disconnected') { inp = p; break; }
  if (!inp) return null;
  for (const p of access.outputs.values()) if (isLightpad(p) && p.state !== 'disconnected' && (p.name === inp.name || !out)) out = p;
  return out ? { input: inp, output: out } : null;
}

// Web MIDI for a page: every input plays the engine (a Lightpad's or a block's as the pad: every channel a finger), and
// with SysEx allowed a Lightpad is driven by lp. show({ n, pad }) after every change ({ none }: no Web MIDI here; { off }:
// refused). The header's word for it: midiLabel.
export async function hookMidi(eng, lp, show) {
  if (!navigator.requestMIDIAccess) { show({ none: true }); return null; }
  let acc;
  try {
    try { acc = await navigator.requestMIDIAccess({ sysex: true }); }                  // (SysEx: the Lightpad's lights)
    catch (e) { acc = await navigator.requestMIDIAccess({ sysex: false }); }
  } catch (e) { show({ off: true }); return null; }
  const hook = () => {
    const pad = acc.sysexEnabled ? findLightpad(acc) : null;
    if (pad) lp.attach(pad.input, pad.output); else lp.detach();
    let n = 0, any = false;
    for (const inp of acc.inputs.values()) {
      if (inp.state === 'disconnected') continue;
      const isPad = /lightpad|block/i.test(inp.name || ''), ours = !!pad && inp === pad.input;
      inp.onmidimessage = (e) => {
        const d = e.data;
        if (ours && lp.handle(d)) return;
        if (d.length >= 2 && d[0] < 0xF0) eng.midi(d[0], d[1], d.length > 2 ? d[2] : 0, isPad);
      };
      n++; any = any || isPad;
    }
    show({ n, pad: any });
  };
  acc.onstatechange = hook; hook();
  return acc;
}
export function midiLabel(lp, m) {
  if (!m || m.none) return 'NO MIDI';
  if (m.off) return 'MIDI OFF';
  if (lp.linked) return lp.label;
  return m.n ? (m.pad ? 'LIGHTPAD' : 'MIDI ' + m.n) : 'MIDI';
}
export function midiTitle(lp, m) {
  if (m && m.none) return 'Safari has no Web MIDI: open this page in the MIDIWeb Browser app for a Lightpad or a keyboard';
  if (lp.lit) return 'The Lightpad shows this grid; its side button steps through what you play';
  if (lp.linked) return lp.state === PAD.FAIL ? 'The Lightpad plays, but took no program of ours (its own lights)' : 'Putting our grid into the Lightpad (it plays meanwhile)';
  return 'MIDI';
}
