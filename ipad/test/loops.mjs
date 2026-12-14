// AFTERGLOW for iPad's song view in the engine (the iPad build), under Node: what the page reads of the loops (the
// snapshot's loop part, the click mode, the grid of the track it shows) and the loops themselves as the page drives
// them: a count-in, a first take closed at the bar line nearest, playback with no fingers, a layer over it, UNDO (and
// REC held a second), mute, a second track's loop on the first one's bars, stop and play, the loops kept through a
// reload (the engine's image into a new engine: back stopped, the same notes, a damaged one refused), clear and clear all.
// Run after `sh ipad/build.sh`: node ipad/test/loops.mjs
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
import fs from 'fs';
import { S, PE, LOOP, SAY, readSnap, keepSave, keepLoad } from '../core/engine.js';
const here = new URL('.', import.meta.url).pathname;
const bytes = fs.readFileSync(here + '../dist/engine.wasm');
let fails = 0; const ok = (c, m) => { console.log((c ? 'ok   ' : 'FAIL ') + m); if (!c) fails++; };
const SR = 48000;
const make = () => { const E = new WebAssembly.Instance(new WebAssembly.Module(bytes), {}).exports; E.g_init(SR); return E; };
const E = make();
const NV = E.g_get(90, 0), NFX = E.g_get(91, 0);
const set = (what, a, v) => E.g_set(what, a, v), post = (ev, a = 0, b = 0) => E.g_post(ev, a, b);
const snap = () => readSnap(new Float32Array(E.memory.buffer, E.g_snap(), E.g_snap_len()), NV);
const dec = new TextDecoder();
const str = (X, p) => { const b = new Uint8Array(X.memory.buffer); let e = p; while (b[e]) e++; return dec.decode(b.subarray(p, e)); };

// ---- what the page reads -----------------------------------------------------------------------------------------
ok(E.g_snap_len() === 16 + NV * 8 + NFX * 2 + 52, `the snapshot is ${E.g_snap_len()} long (the loops' part at its end)`);
const names = [0, 1, 2, 3].map((t) => str(E, E.g_sound_name(E.g_get(S.SOUND, t))));
ok(names.join() === 'AFTERGLOW,WARM PAD,SUB PRESS,GLOW 808', `the four tracks start as ${names.join(', ')}`);
ok([0, 1, 2, 3].map((i) => str(E, E.g_click_name(i))).join() === 'RECORDING,ALWAYS,COUNT-IN,OFF', 'the click modes are named');
ok(E.g_get(S.CLICK, 0) === 0, 'the click starts as RECORDING');
set(S.CLICK, 0, 3); ok(E.g_get(S.CLICK, 0) === 3, 'CLICK takes OFF'); set(S.CLICK, 0, 9); ok(E.g_get(S.CLICK, 0) === 0, 'and a bad one goes back to RECORDING');
{ // the page's own copy never plays: g_view tells it the track its grid shows
  const X = make();
  X.g_view(3); const k = X.g_grid_n(), kn = [0, 1, 2, 3].map((c) => X.g_grid_note(3, c, 0));
  X.g_view(0); const m = X.g_grid_n(), mn = X.g_grid_note(0, 0, 0);
  ok(k === 4 && kn.join() === '36,37,38,39', `a kit track's grid is 4 x 4 from C1 (${k}: ${kn.join(' ')})`);
  ok(m === 5 && mn === 48, `a melodic track's is 5 x 5 from the key (${m}: ${mn})`);
}

// ---- the loops ---------------------------------------------------------------------------------------------------
function render(secs) {
  const n = Math.round(secs * SR / 128) * 128, L = new Float32Array(n);
  for (let o = 0; o < n; o += 128) L.set(new Float32Array(E.memory.buffer, E.g_render(128), 128), o);
  return L;
}
const rms = (x, a = 0, b = x.length) => { let s = 0; for (let i = a; i < b; i++) s += x[i] * x[i]; return Math.sqrt(s / Math.max(1, b - a)); };
let ch = 2;
function tap(note, secs = 0.15, vel = 100) {   // a finger on the screen's grid (every channel a finger), held secs
  const c = ch; ch = ch === 9 ? 2 : ch + 1;
  E.g_midi_pad(0xB0 | c, 74, 64); E.g_midi_pad(0xD0 | c, 60, 0); E.g_midi_pad(0x90 | c, note, vel);
  const out = render(secs); E.g_midi_pad(0x80 | c, note, 0); return out;
}
const said = (code, s) => s.say.code === code;
set(S.TEMPO, 0, 120);                           // a bar is two seconds
set(S.VOLUME, 0, 0.6);
post(PE.SELECT, 0);
render(0.05);
post(PE.REC, 0); render(0.02);
let s = snap();
ok(s.loops.tracks[0].st === LOOP.ARMED && s.loops.rec === 0 && s.clock.count === 4 && said(SAY.ARMED, s),
  `REC: track 1 is armed, a bar of count-in (${s.clock.count} beats to go)`);
render(1.2); s = snap();
ok(s.loops.tracks[0].st === LOOP.ARMED && s.clock.count === 2, `the count-in counts down (${s.clock.count} to go)`);
render(0.85); s = snap();
ok(s.loops.tracks[0].st === LOOP.REC && s.clock.run && s.clock.count === 0, 'after the bar the take is laid and the clock runs');
const n0 = s.notesN;
tap(60, 0.3); render(0.2); tap(63, 0.3); render(0.2); tap(67, 0.3);     // three notes in the first bar
render(0.4); s = snap();                         // 1.9 s into the take: REC now closes it at the bar line nearest (1)
const played = s.notesN - n0;
ok(played === 3, `three notes played into the take (${played})`);
post(PE.REC, 0); render(0.02); s = snap();
ok(s.loops.tracks[0].st === LOOP.REC && s.loops.target === 1 && said(SAY.CLOSES, s) && (s.say.arg >> 4) === 1,
  'REC before the bar line: the take closes on it (1 bar)');
render(0.4); s = snap();
ok(s.loops.tracks[0].st === LOOP.PLAY && s.loops.tracks[0].bars === 1 && s.loops.tracks[0].layers === 1 && said(SAY.LOOP, s),
  `at the bar line it plays: ${s.loops.tracks[0].bars} bar, ${s.loops.tracks[0].layers} layer`);
const l0 = s.loops.notes;
const out = render(4.0); s = snap();
ok(s.loops.notes - l0 === 6, `two times round with no finger: the loop played its notes again (${s.loops.notes - l0} of 6)`);
ok(rms(out) > 0.005, `and they sound (rms ${rms(out).toFixed(4)})`);
ok(s.loops.tracks[0].pos > 0 && s.loops.tracks[0].pos < 1, `its place goes round (${s.loops.tracks[0].pos.toFixed(2)})`);
ok(s.clock.bar === 1 && s.clock.beat >= 1 && s.clock.beat <= 4, `the clock shows bar ${s.clock.bar}, beat ${s.clock.beat}`);

// a layer over it, then UNDO
post(PE.REC, 0); render(0.02); s = snap();
ok(s.loops.tracks[0].st === LOOP.DUB && said(SAY.LAYER, s), 'REC on a track with a loop: a layer over it');
tap(72, 0.3); render(0.3);
post(PE.REC, 0); render(0.02); s = snap();
ok(s.loops.tracks[0].st === LOOP.PLAY && s.loops.tracks[0].layers === 2 && said(SAY.LAYER_DONE, s), `REC again: ${s.loops.tracks[0].layers} layers`);
const l1 = s.loops.notes; render(2.0); s = snap();
ok(s.loops.notes - l1 === 4, `once round now plays four notes (${s.loops.notes - l1})`);
post(PE.UNDO, 0); render(0.02); s = snap();
ok(s.loops.tracks[0].layers === 1 && said(SAY.UNDONE, s), 'UNDO takes the layer off');
const l2 = s.loops.notes; render(2.0); s = snap();
ok(s.loops.notes - l2 === 3, `and once round plays three again (${s.loops.notes - l2})`);

// REC held a second (the clip pad, as the FM-1's REC button): the last layer off, no new one
post(PE.REC, 0); render(0.02); tap(74, 0.2); post(PE.REC, 0); render(0.05);
ok(snap().loops.tracks[0].layers === 2, 'another layer (2)');
post(PE.BTN_REC, 1, 0); render(1.1); s = snap();
ok(s.loops.tracks[0].layers === 1 && s.loops.tracks[0].st === LOOP.PLAY, 'REC held a second: the layer goes');
post(PE.BTN_REC, 0, 0); render(0.05); s = snap();
ok(s.loops.tracks[0].st === LOOP.PLAY && s.loops.tracks[0].layers === 1, 'and letting go of it starts no layer');
post(PE.BTN_REC, 1, 0); render(0.1); post(PE.BTN_REC, 0, 0); render(0.02); s = snap();
ok(s.loops.tracks[0].st === LOOP.DUB, 'a short tap of it starts one');
post(PE.BTN_REC, 1, 0); render(0.05); post(PE.BTN_REC, 0, 0); render(0.02); s = snap();
ok(s.loops.tracks[0].st === LOOP.PLAY && s.loops.tracks[0].layers === 1, 'another closes it (nothing played: no layer kept)');

// mute
set(S.MUTE, 0, 1); render(0.6); const muted = render(2.0);
ok(rms(muted) < 0.002, `MUTE: the loop goes on, unheard (rms ${rms(muted).toFixed(4)})`);
set(S.MUTE, 0, 0); const back = render(2.0);
ok(rms(back) > 0.005, `and is heard again (rms ${rms(back).toFixed(4)})`);

// a second track's loop: no count-in while the clock runs, on the first one's bars
post(PE.SELECT, 2); post(PE.REC, 2); render(0.02); s = snap();
ok(s.loops.tracks[2].st === LOOP.REC && s.sel === 2, 'track 3: REC while the loops play starts at once');
tap(40, 0.5); render(1.0); tap(43, 0.5); render(1.4);    // 3.4 s: nearest of 1, 2, 4, 8 bars is 2
post(PE.REC, 2); render(0.02); s = snap();
const tgt = s.loops.target;
render(1.0); s = snap();
ok(tgt === 2 && s.loops.tracks[2].st === LOOP.PLAY && s.loops.tracks[2].bars === 2, `it closes on 2 bars (${s.loops.tracks[2].bars})`);

// stop and play
post(PE.TRANSPORT, 0); render(0.05); s = snap();
ok(!s.clock.run && said(SAY.STOP, s) && s.loops.tracks[0].pos === 0, 'STOP: the clock stops');
const l3 = s.loops.notes; render(2.0);
ok(snap().loops.notes === l3, 'and the loops are quiet');
post(PE.TRANSPORT, 1); render(0.05); s = snap();
ok(s.clock.run && said(SAY.PLAY, s), 'PLAY: from the top');
render(2.0); ok(snap().loops.notes > l3, 'and they play again');

// kept through a reload: the image (engine.js keepSave / keepLoad, as the worklet does it) into a new engine
{
  const renderOn = (X, secs) => { for (let o = 0; o < Math.round(secs * SR / 128); o++) X.g_render(128); };
  const snapOf = (X) => readSnap(new Float32Array(X.memory.buffer, X.g_snap(), X.g_snap_len()), NV);
  const img = keepSave(E);
  ok(img instanceof Uint8Array && img.length > 16 && dec.decode(img.subarray(0, 4)) === 'AGLK' && img.length <= E.g_keep_cap(),
    `the loops as bytes: ${img.length} of them ("AGLK")`);
  const fresh = () => { const X = make(); X.g_set(S.TEMPO, 0, 120); X.g_set(S.VOLUME, 0, 0.6); renderOn(X, 0.05); return X; };
  const X = fresh();
  ok(keepLoad(X, img) === 1, 'a new engine (the page reloaded) takes them');
  renderOn(X, 0.02); let x = snapOf(X);
  ok(!x.clock.run && x.loops.any && x.loops.tracks[0].bars === 1 && x.loops.tracks[0].layers === 1 && x.loops.tracks[2].bars === 2
    && x.loops.tracks[1].bars === 0 && x.loops.tracks[3].bars === 0, 'they are back as they were, stopped');
  post(PE.TRANSPORT, 0); render(0.05); post(PE.TRANSPORT, 1); const n0 = snap().loops.notes; render(4.0); const n1 = snap().loops.notes - n0;
  const m0 = x.loops.notes; X.g_post(PE.TRANSPORT, 1, 0); renderOn(X, 4.0); x = snapOf(X); const m1 = x.loops.notes - m0;
  ok(x.clock.run && m1 === n1 && n1 > 0, `PLAY plays them: the same notes from the top as before (${m1} of ${n1})`);
  const again = keepSave(X);
  ok(again instanceof Uint8Array && again.length === img.length && again.every((b, i) => b === img[i]), 'kept again, the image is the same, byte for byte');
  const Y = fresh(), bad = img.slice(); bad[img.length - 5] ^= 0x7f;      // an event out of its loop
  ok(keepLoad(Y, bad) === 0 && !(renderOn(Y, 0.02), snapOf(Y)).loops.any, 'a damaged image is refused (no loop at all)');
  ok(keepLoad(Y, img.subarray(0, img.length - 8)) === 0 && keepLoad(Y, new Uint8Array(0)) === 0, 'and so is one cut short, or none');
  ok(keepLoad(Y, img) === 1, 'the good one still goes in after');
  post(PE.SELECT, 1); post(PE.REC, 1); render(0.02);
  ok(keepSave(E) === -1, 'while a take is laid there is nothing to keep yet (-1)');
  post(PE.UNDO, 1); render(0.02);
  ok(keepSave(E) instanceof Uint8Array, 'once it is called off, there is');
}

// clear one, clear all
post(PE.CLEAR, 2); render(0.02); s = snap();
ok(s.loops.tracks[2].st === LOOP.EMPTY && s.loops.tracks[2].bars === 0 && said(SAY.CLEARED, s) && s.clock.run, 'CLEAR: track 3 has no loop, the others play on');
post(PE.CLEAR_ALL); render(0.02); s = snap();
ok(s.loops.tracks.every((t) => t.st === LOOP.EMPTY) && !s.loops.any && !s.clock.run && said(SAY.ALL_CLEARED, s), 'CLEAR ALL: no loops, the clock stops');
post(PE.TRANSPORT, 1); render(0.02); s = snap();
ok(!s.clock.run && said(SAY.EMPTY, s), 'PLAY with no loop: nothing to play');
ok(keepSave(E) === 0, 'and nothing to keep (0): the page forgets the kept ones');

// the click OFF: REC starts at once
set(S.CLICK, 0, 3); post(PE.SELECT, 1); post(PE.REC, 1); render(0.02); s = snap();
ok(s.loops.tracks[1].st === LOOP.REC && s.clock.run, 'with the click OFF, REC starts the take at once');
post(PE.UNDO, 1); render(0.02); s = snap();
ok(s.loops.tracks[1].st === LOOP.EMPTY && said(SAY.CANCELLED, s), 'UNDO while it is laid calls it off');

console.log(fails ? `\n${fails} FAILED` : '\nall passed');
process.exit(fails ? 1 : 0);
