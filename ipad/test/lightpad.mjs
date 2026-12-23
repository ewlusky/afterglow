// The Lightpad on the iPad, under Node, against a pretend pad (fakepad.mjs): the FM-1's own driver in the iPad engine
// sets the pad up (MPE, glide, slide, key, scale, octave, grid), reads it back, puts AFTERGLOW GRID into its memory and
// says hello; lightpad.js carries the SysEx and paints the page's grid on it (pad 0 top left, row 0 of the grid at the
// bottom), sweeping a new track in from its side; the side button steps the tracks (reported by our program, or a grid
// changed by ROLI's own); key, scale and SCALE ONLY follow; a kit is a 4 x 4 in its drums' colours; a page that was
// hidden links again; a pad that answers nothing, or takes no program, still plays; nothing is ever saved on the pad.
// Run after `sh ipad/build.sh`: node ipad/test/lightpad.mjs
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
import fs from 'fs';
import { S } from '../core/engine.js';
import { Lightpad, PAD, INFO, SWEEP, findLightpad } from '../core/lightpad.js';
import { FakePad, FC } from './fakepad.mjs';
const here = new URL('.', import.meta.url).pathname;
const bytes = fs.readFileSync(here + '../dist/engine.wasm');
const program = new Uint8Array(fs.readFileSync(here + '../../pad/afterglow-grid.bin'));
let fails = 0; const ok = (c, m) => { console.log((c ? 'ok   ' : 'FAIL ') + m); if (!c) fails++; };
const OWN = 0x80000000;

function rig(padOpts = {}) {                     // the page's engine copy, a pretend pad and the driver between them
  const E = new WebAssembly.Instance(new WebAssembly.Module(bytes), {}).exports; E.g_init(48000);
  const r = { E, sel: 0, sides: 0, now: 1000, sets: [], changes: 0 };
  r.eng = { E, set(w, a, v) { E.g_set(w, a, v); r.sets.push([w, a, v]); } };
  r.pad = new FakePad(program, padOpts);
  r.screen = () => {                             // as the page paints it (NOISE: the root white, out of the key dark)
    const n = E.g_grid_n(), t = r.sel, s = E.g_get(S.SOUND, t), kit = !!E.g_sound_is_kit(s), key = E.g_get(S.KEY, 0), fills = [];
    for (let y = 0; y < n; y++) for (let x = 0; x < n; x++) {
      if (kit) { fills.push(E.g_kit_col(s, y * 4 + x)); continue; }
      const note = E.g_grid_note(t, x, y), a = E.g_sound_col(s, 0), b = E.g_sound_col(s, 1), k = (((note - key) % 12) + 12) % 12 / 12;
      const mix = [0, 8, 16].reduce((o, sh) => o | Math.round(((a >> sh) & 255) * (1 - k) + ((b >> sh) & 255) * k) << sh, 0);
      fills.push(E.g_is_root(note) ? 0xFFFFFF : !E.g_in_scale(note) ? 0x373744 : mix);
    }
    return { n, fills, kit, col: E.g_sound_col(s, 0) };
  };
  r.lp = new Lightpad(r.eng, {
    screen: r.screen, track: () => r.sel, tracks: 4,
    side: () => { r.sides++; r.sel = (r.sel + 1) % 4; E.g_view(r.sel); },
    changed: () => { r.changes++; },
  });
  r.out = { name: 'Lightpad BLOCK', send: (b) => r.pad.receive(b, r.now) };
  r.run = (ms, tick = true) => {                 // time passes, 10 ms a step: the pad's answers come in, the driver ticks
    for (let t = 0; t < ms; t += 10) {
      r.now += 10; r.pad.at(r.now);
      for (const m of r.pad.take()) r.lp.handle(m, r.now);
      if (tick) r.lp.tick(r.now);
    }
  };
  r.until = (fn, ms) => { for (let t = 0; t < ms && !fn(); t += 10) r.run(10); return fn(); };
  r.expect = () => {                             // the words the pad should hold for the page's grid now
    const s = r.screen(), w = new Array(25).fill(0);
    for (let y = 0; y < s.n; y++) for (let x = 0; x < s.n; x++) w[(s.n - 1 - y) * s.n + x] = (OWN | s.fills[y * s.n + x]) >>> 0;
    return w;
  };
  r.same = () => r.pad.words().every((w, i) => w === r.expect()[i]);
  r.sweeps = () => r.pad.eventsOf('SCRN').map((e) => e[1]);
  r.press = (ms = 80) => { r.pad.press(true); r.run(ms); r.pad.press(false); r.run(60); };
  return r;
}

// ---- finding it among the ports --------------------------------------------------------------------------------------
{
  const port = (name, state = 'connected') => ({ name, state });
  const acc = (ins, outs) => ({ inputs: new Map(ins.map((p, i) => [i, p])), outputs: new Map(outs.map((p, i) => [i, p])) });
  const f = findLightpad(acc([port('KeyStep'), port('Lightpad BLOCK 6VGS')], [port('KeyStep'), port('Lightpad BLOCK 6VGS')]));
  ok(f && f.input.name === 'Lightpad BLOCK 6VGS' && f.output.name === 'Lightpad BLOCK 6VGS', 'the Lightpad is found among the MIDI ports by its name');
  ok(!findLightpad(acc([port('Seaboard BLOCK')], [port('Seaboard BLOCK')])), 'a Seaboard Block is not taken for one (our program is for the Lightpad)');
  ok(!findLightpad(acc([port('Lightpad Block', 'disconnected')], [port('Lightpad Block')])), 'nor a pad that has gone');
}

// ---- linking: the settings, the program, hello ---------------------------------------------------------------------
const r = rig();
r.lp.attach({ name: 'Lightpad BLOCK' }, r.out, r.now);
ok(r.lp.state === PAD.WAIT && r.lp.label === 'LIGHTPAD …', 'linked: it waits for the pad (LIGHTPAD …)');
r.run(300);
ok(r.pad.sets.length === 0, 'nothing is sent in the first moments (the link settles)');
r.until(() => r.lp.state === PAD.ON, 8000);
const C = (id) => r.pad.config.get(id);
ok(C(2) === 1 && C(0) === 2 && C(1) === 16, `the pad is set to MPE on channels 2-16 (it had them all on one: ${C(2)}, ${C(0)}-${C(1)})`);
ok(C(3) === 48 && C(6) === 74 && C(7) === 2, `glide range 48, slide on CC 74 from where the finger lands (${C(3)}, ${C(6)}, ${C(7)})`);
ok(C(20) === 5 && C(5) === 0 && C(4) === 0 && C(22) === 1 && C(23) === 0, `its grid: 5 x 5 in C minor from the engine (grid ${C(20)}, key ${C(5)}, octave ${C(4)}, scale ${C(22)}, hide ${C(23)})`);
ok(r.pad.asks >= 3, `and read back (${r.pad.asks} questions)`);
ok(r.sets.some((s) => s[0] === S.PAD_LINK && s[2] === 1) && r.sets.some((s) => s[0] === S.SLIDE_REL && s[2] === 1),
  'the playing engine is told: every channel the pad sends on is a finger; slide from where it landed');
ok(r.lp.state === PAD.ON && r.lp.label === 'LIGHTPAD ✓', `AFTERGLOW GRID is in the pad and answers (${(r.now - 1000) / 1000} s, LIGHTPAD ✓)`);
ok(r.pad.running && r.pad.program.every((x, i) => r.pad.mem[i] === x), `every byte of the program is in its memory (${program.length} bytes, ${r.pad.packets} packets)`);
ok(r.lp.info(INFO.RESENDS) === 0 && r.pad.bad.length === 0, `no packet resent, nothing the pad could not read (${r.pad.bad.join(', ') || 'none'})`);
r.run(200);
ok(r.pad.eventsOf('BTNM').length === 1, 'the side button is handed to AFTERGLOW (BTNM)');
ok(r.pad.eventsOf('SENS').length >= 1 && r.pad.eventsOf('GLOW').length >= 1, 'with its feel: the touch curve and the glow (SENS, GLOW)');
ok(r.same(), 'the pad holds the page\'s grid: roots white, the scale in the sound\'s colours, out of the key dark');
const w0 = r.pad.words();
ok(w0[20] === ((OWN | 0xFFFFFF) >>> 0) && (w0[0] >>> 0) === r.expect()[0], `pad 20 (bottom left) is C, white; pad 0 (top left) is ${(w0[0] & 0xFFFFFF).toString(16)}`);
ok(r.sweeps()[0] === SWEEP.DOWN, 'the first screen sweeps down');
const col = r.pad.eventsOf('COLR');
ok(col.length === 3 && col[0][2] === 0xFFFFFF && col[2][2] === 0x373744, 'and the grid\'s own colours go with it (root, scale, out of the key)');

// ---- the side button ---------------------------------------------------------------------------------------------
const screens0 = r.pad.screens();
r.press();
ok(r.sides === 1 && r.sel === 1, 'a tap on the side button: the next track');
r.run(200);
ok(r.same() && r.pad.screens() > screens0, `its grid on the pad (screen ${r.pad.screens()})`);
ok(r.sweeps().at(-1) === SWEEP.RIGHT, 'swept in from the right');
r.press(); r.press(); r.run(300);
ok(r.sel === 3 && C(20) === 4, `track 4, a kit: the pad's grid goes 4 x 4 (${C(20)})`);
const w3 = r.pad.words();
ok(r.same() && w3.slice(16).every((w) => w === 0) && w3.slice(0, 16).every((w) => w & OWN), 'in its drums\' colours, pad by pad');
ok(C(5) === 0 && C(4) === 0, 'from C1 whatever the key');
r.press(); r.run(300);
ok(r.sel === 0 && C(20) === 5 && r.sweeps().at(-1) === SWEEP.RIGHT, 'and round to track 1 again (5 x 5, from the right)');

// ---- key, scale, SCALE ONLY, the octave ----------------------------------------------------------------------------
r.eng.set(S.KEY, 0, 2); r.run(400);
ok(C(5) === 2 && r.same(), `KEY D: the pad's key follows (${C(5)}) and its colours (the root moved)`);
r.eng.set(S.SCALE, 0, 2); r.run(400);
ok(C(22) === 7 && r.same(), `DORIAN: its scale follows (ROLI's number for it: ${C(22)})`);
r.eng.set(S.PAD_NOTES, 0, 1); r.run(400);
ok(C(23) === 1 && r.same(), 'SCALE ONLY: the pad lays out only the scale\'s notes, as the screen does');
r.eng.set(S.PAD_NOTES, 0, 0); r.eng.set(S.GRID_OCT, 0, 1); r.run(400);
ok(C(23) === 0 && C(4) === 1 && r.same(), `an octave up: the pad's octave follows (${C(4)})`);
const before = r.pad.screens(); r.run(1000);
ok(r.pad.screens() === before, 'nothing changes: nothing is sent again');

// ---- SysEx in pieces, notes for the page ---------------------------------------------------------------------------
{
  const s = rig(); s.lp.attach({ name: 'L' }, s.out, s.now);
  s.pad.send((w) => w.put(0x18, 7).put(4, 4).put(20, 8).put(5, 32).put(1, 32).put(5, 32));
  const m = s.pad.take()[0], h = s.E.g_pad_info(INFO.HEARD);
  ok(s.lp.handle(m.slice(0, 7), s.now) && s.lp.handle(m.slice(7), s.now) && s.E.g_pad_info(INFO.HEARD) === h + 1, 'a SysEx that comes in two pieces is joined');
  ok(!s.lp.handle(Uint8Array.from([0x91, 60, 100]), s.now), 'a note is left to the page to play');
}

// ---- the page hidden, then back --------------------------------------------------------------------------------------
r.run(6000, false);
ok(!r.pad.api, 'the page hidden 6 s: the pad lets our program go by itself (it runs its own)');
const pk = r.pad.packets;
r.run(20);
ok(r.lp.state === PAD.WAIT, 'back: it links again at once');
r.until(() => r.lp.state === PAD.ON, 8000); r.run(300);
ok(r.lp.state === PAD.ON && r.pad.packets > pk && r.same() && r.sweeps().at(-1) === SWEEP.DOWN, 'the program put in again, the grid painted again');

// ---- let go --------------------------------------------------------------------------------------------------------
r.lp.detach(r.now);
ok(r.lp.state === PAD.OFF && r.lp.label === '' && r.sets.at(-1)[0] === S.SLIDE_REL && r.sets.at(-1)[2] === 0 && r.sets.some((s) => s[0] === S.PAD_LINK && s[2] === 0),
  'unplugged: the playing engine no longer takes its channels for fingers');
ok(!r.pad.bad.length, `never a program saved as the pad's default, never a write outside its program area (${r.pad.bad.join(', ') || 'none'})`);

// ---- a finger on the pad: ROLI's own word of it stands before all else in every packet -------------------------------
for (const finger of [0x11, 0x14]) {
  const f = rig({ finger }); f.lp.attach({ name: 'L' }, f.out, f.now);
  const on = f.until(() => f.lp.state === PAD.ON, 8000); f.run(300);
  ok(on && f.lp.info(INFO.RESENDS) === 0 && f.pad.bad.length === 0 && f.same(),
    `a finger on the pad all the while (ROLI's word of it, 0x${finger.toString(16)}, first in every packet): its settings are read, the program is in it and answers, no packet goes twice (${f.lp.info(INFO.RESENDS)})`);
  f.press(); f.run(300);
  ok(f.sides === 1 && f.sel === 1 && f.same(), 'and the side button is heard behind it: the next track, its grid on the pad');
}

// ---- a pad that answers nothing; a pad that takes no program -------------------------------------------------------
{
  const q = rig({ silent: true }); q.lp.attach({ name: 'L' }, q.out, q.now); q.run(8000);
  ok(q.lp.state === PAD.WAIT && q.lp.label === 'LIGHTPAD' && !q.sets.some((s) => s[0] === S.PAD_LINK && s[2] === 1),
    'a pad that answers nothing: no program sent, the label says LIGHTPAD (it plays as it is)');
  const p = rig({ noAck: true }); p.lp.attach({ name: 'L' }, p.out, p.now);
  p.until(() => p.lp.state === PAD.FAIL, 15000);
  ok(p.lp.state === PAD.FAIL && p.lp.label === 'LIGHTPAD' && !p.pad.api, 'a pad that takes no program: given up, let go to its own program');
  p.pad.press(true); p.run(600); p.pad.press(false); p.run(400);
  ok(p.sides === 1 && p.sel === 1, 'its side button (it steps its own grid) still steps the tracks');
  p.run(600);
  ok(p.pad.config.get(20) === 5, 'and its grid is put back to the track\'s');
}

console.log(fails ? `\n${fails} FAILED` : '\nevery Lightpad check passed');
process.exit(fails ? 1 : 0);
