// GlowCore's tests – writes the scripts that the page's engine (golden.mjs) and the native one (glowtest) both play.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
//   node apple/Core/test/scripts.mjs        (after sh ipad/build.sh: it asks the engine which sounds are kits)
//
// A script is lines, in the order things happen:
//   i <rate>                 the engine starts
//   s <what> <a> <bits>      a setting (glue.h GS_*; the value as a float's 32 bits in hex, so that nobody rounds it)
//   e <event> <a> <b>        one of the player's events (ag_play.h PE_*)
//   p <status> <d1> <d2>     a MIDI message from a pad or the screen (every channel a finger)
//   m <status> <d1> <d2>     a MIDI message from a keyboard
//   z <slot> <zones> <samples> <sound> <zones' bytes> then, for each sample: <frames> <rate> <loop start> <loop end>
//     <channels> <period> <decay> <seed>
//                            a made-up sound into a slot of a person's own sounds: its record and its zones in hex
//                            (app/ag_bank.h agb_sound and agb_zone, as the pages write them), each sample made by
//                            made.mjs's rule. `z <slot> 0`: the slot empty
//   r <frames>               so many frames of sound (always a multiple of 128)
//   c <name> <floor>         a checkpoint: the sound so far must hash the same everywhere, and the part since the last
//                            checkpoint must be at least this loud (its RMS in millionths: no silent pass)
// Nothing here is recorded sound: every note comes from the engine's own synthesis.
import fs from 'node:fs';
import { packSound, packZones, melodicSound, kitSound } from '../../../ipad/core/library.js';
import { hex } from './made.mjs';
const here = new URL('.', import.meta.url).pathname;
const E = (await WebAssembly.instantiate(fs.readFileSync(here + '../../../ipad/dist/engine.wasm'), {})).instance.exports;
E.g_init(48000);
const NS = E.g_sound_count();
const kits = []; for (let s = 0; s < NS; s++) if (E.g_sound_is_kit(s)) kits.push(s);
const NFX = E.g_get(91, 0), STYLES = E.g_get(92, 0), SCALES = E.g_scale_count();

const S = { SOUND: 1, MACRO: 2, LEVEL: 3, PAN: 4, MUTE: 5, SPACE: 10, VOLUME: 11, FEEL: 12, TEMPO: 13, TONE: 14, CLICK: 15,
  KEY: 20, SCALE: 21, GRID_OCT: 22, TR_OCT: 23, PAD_NOTES: 24, SLIDE_REL: 25, BEND: 26, MPE: 27,
  CH_ON: 30, CH_TYPE: 31, CH_CPLX: 32, CH_STRUM: 33, CH_BASS: 34, CH_INVERT: 35, CH_SLIDE: 36,
  ARP_ON: 40, ARP_PRESET: 41, ARP_PATTERN: 42, ARP_DENSITY: 43, ARP_OCTAVES: 44, ARP_LATCH: 45,
  FX_KIND: 50, FX_X: 51, FX_Y: 52, FX_Z: 53, FX_LATCH: 54, VOICE_LIMIT: 60,
  PARTS_ON: 70, PART_SOUND: 71, PART_PAD: 72, PART_PITCH: 73, PART_DECAY: 74, PART_TONE: 75, PART_LEVEL: 76,
  GV_TRACK: 80, GV_STYLE: 81, GV_DENS: 82, GV_SWING: 83, GV_VARY: 84, GV_LANES: 85 };
const PE = { SELECT: 3, SUSTAIN: 6, DEMO: 8, FX: 9, REC: 10, UNDO: 11, CLEAR: 12, CLEAR_ALL: 13, TRANSPORT: 14, PANIC: 17,
  GROOVE: 22, FILL: 23 };

const f32 = new Float32Array(1), u32 = new Uint32Array(f32.buffer);
const bits = (v) => { f32[0] = v; return u32[0].toString(16).padStart(8, '0'); };

function script(name, seed, body) {
  const L = [`# ${name}: made by apple/Core/test/scripts.mjs (do not edit)`, 'i 48000'];
  let x = seed >>> 0;
  const rnd = () => { x = (Math.imul(x, 1664525) + 1013904223) >>> 0; return (x >>> 8) / 16777216; };
  const api = {
    rnd, int: (a, b) => a + Math.floor(rnd() * (b - a + 1)),
    set: (what, a, v) => L.push(`s ${what} ${a} ${bits(v)}`),
    post: (ev, a = 0, b = 0) => L.push(`e ${ev} ${a} ${b}`),
    pad: (s, d1, d2) => L.push(`p ${s} ${d1} ${d2}`),
    kbd: (s, d1, d2) => L.push(`m ${s} ${d1} ${d2}`),
    render: (blocks) => L.push(`r ${Math.max(1, Math.round(blocks)) * 128}`),
    secs: (t) => L.push(`r ${Math.max(1, Math.round(t * 48000 / 128)) * 128}`),
    check: (label, floor = 0) => L.push(`c ${label} ${floor}`),
    // a made-up sound into a slot: def (library.js melodicSound / kitSound), zones [{ lokey, hikey, root, lovel, hivel,
    // tune, vol, s (its sample), name, pcol }], samples [[frames, rate, ls, le, ch, period, decay, seed]]
    slot: (k, def, zones, samples) => L.push(`z ${k} ${zones.length} ${samples.length} ${hex(packSound(def))} ${hex(packZones(zones, (z) => z.s))} ${samples.map((m) => m.join(' ')).join(' ')}`),
    empty: (k) => L.push(`z ${k} 0`),
  };
  // a finger on the grid: where it lands (slide), how hard it rests, the note; it moves; it lets go
  api.finger = (ch, note, vel, hold, move = true) => {
    api.pad(0xB0 | ch, 74, api.int(20, 110)); api.pad(0xD0 | ch, api.int(0, 90), 0); api.pad(0x90 | ch, note, vel);
    api.render(hold / 2);
    if (move) { api.pad(0xD0 | ch, api.int(30, 127), 0); api.pad(0xB0 | ch, 74, api.int(0, 127)); api.pad(0xE0 | ch, api.int(0, 127), api.int(52, 76)); }
    api.render(hold / 2);
    api.pad(0x80 | ch, note, api.int(0, 127));
  };
  api.quiet = (t = 1.5) => { api.post(PE.PANIC); api.secs(t); };
  body(api);
  fs.writeFileSync(`${here}golden/${name}.txt`, L.join('\n') + '\n');
  console.log(`${name}: ${L.length} lines, ${(L.filter((l) => l[0] === 'r').reduce((n, l) => n + +l.slice(2), 0) / 48000).toFixed(1)} s`);
}
fs.mkdirSync(here + 'golden', { recursive: true });

// 1. every sound: fingers with strike, pressure, slide and glide; its macros, level and pan moved while it rings
script('sounds', 0x51a7e, (t) => {
  t.set(S.VOLUME, 0, 0.7);
  for (let s = 0; s < NS; s++) {
    const tr = s & 3, kit = kits.includes(s);
    t.post(PE.SELECT, tr); t.set(S.SOUND, tr, s); t.render(2);
    for (let k = 0; k < 3; k++) {
      const note = kit ? 36 + t.int(0, 15) : 43 + t.int(0, 29);
      t.finger(1 + k, note, t.int(40, 127), t.int(6, 24));
      t.set(S.MACRO, tr | (k << 2), t.rnd());
      if (k === 1) { t.set(S.LEVEL, tr, 0.4 + 0.6 * t.rnd()); t.set(S.PAN, tr, t.rnd() * 2 - 1); }
      t.render(t.int(4, 12));
    }
    t.render(60);
    t.check(`sound${s}`, 300);
    for (let m = 0; m < 3; m++) t.set(S.MACRO, tr | (m << 2), 0.5);
    t.set(S.LEVEL, tr, 0.8); t.set(S.PAN, tr, 0);
  }
  t.set(S.TONE, 0, 0.85); t.set(S.SPACE, 0, 0.9); t.set(S.FEEL, 0, 2);
  t.post(PE.SELECT, 0); t.set(S.SOUND, 0, 0);
  for (let k = 0; k < 6; k++) t.finger(1 + k, 50 + 3 * k, 100, 30);
  t.set(S.TONE, 0, 0.1); t.set(S.VOLUME, 0, 0.3); t.render(120);
  t.check('tone-space-feel', 300);
  t.quiet(); t.check('quiet');
});

// 2. the player: keys and scales, octaves, Smart Chords, the arp, sustain, a keyboard beside the pad
script('player', 0xb0a7, (t) => {
  t.set(S.VOLUME, 0, 0.6); t.set(S.TEMPO, 0, 132);
  for (let k = 0; k < 6; k++) {
    t.set(S.KEY, 0, t.int(0, 11)); t.set(S.SCALE, 0, t.int(0, SCALES - 1)); t.set(S.GRID_OCT, 0, t.int(-1, 1));
    const tr = k & 3;
    t.post(PE.SELECT, tr); t.set(S.TR_OCT, tr, t.int(-1, 1));
    t.set(S.CH_ON, tr, 1); t.set(S.CH_TYPE, tr, t.int(0, 7)); t.set(S.CH_CPLX, tr, t.int(0, 5));
    t.set(S.CH_STRUM, tr, t.int(0, 3)); t.set(S.CH_BASS, tr, t.int(0, 1)); t.set(S.CH_INVERT, tr, t.int(0, 1));
    for (let n = 0; n < 4; n++) t.finger(1 + n, 48 + t.int(0, 24), t.int(60, 120), 40, n & 1);
    t.render(40); t.check(`chords${k}`, 300);
    t.set(S.CH_ON, tr, 0);
    t.set(S.ARP_ON, tr, 1); t.set(S.ARP_PRESET, tr, t.int(0, 9)); t.set(S.ARP_PATTERN, tr, t.int(0, 9));
    t.set(S.ARP_DENSITY, tr, t.int(10, 100)); t.set(S.ARP_OCTAVES, tr, t.int(1, 3)); t.set(S.ARP_LATCH, tr, k & 1);
    t.pad(0x91, 55, 100); t.pad(0x92, 58, 90); t.pad(0x93, 62, 110);
    t.secs(2.5);
    t.pad(0x81, 55, 0); t.pad(0x82, 58, 0); t.pad(0x83, 62, 0);
    t.secs(1.0); t.check(`arp${k}`, 300);
    t.set(S.ARP_LATCH, tr, 0); t.set(S.ARP_ON, tr, 0); t.render(8);
  }
  t.post(PE.SELECT, 0);
  t.post(PE.SUSTAIN, 1);
  for (let n = 0; n < 5; n++) { t.kbd(0x90, 60 + 2 * n, 80 + 5 * n); t.render(12); t.kbd(0x80, 60 + 2 * n, 0); t.render(6); }
  t.kbd(0xB0, 1, 90); t.kbd(0xE0, 0, 80); t.render(60); t.check('keyboard-sustain', 300);
  t.post(PE.SUSTAIN, 0); t.secs(1.5);
  t.post(PE.DEMO, 1); t.secs(3); t.post(PE.DEMO, 0); t.check('phrase', 300);
  t.quiet(); t.check('quiet');
});

// 3. the loops: a count-in, a take, it plays, a layer, undo, a second track, stop and play, the tempo, clear
script('loops', 0x100b5, (t) => {
  t.set(S.VOLUME, 0, 0.6); t.set(S.TEMPO, 0, 120); t.set(S.CLICK, 0, 1);
  t.post(PE.SELECT, 0); t.secs(0.05);
  t.post(PE.REC, 0); t.secs(2.0);                     // the count-in: a bar
  for (let n = 0; n < 6; n++) { t.finger(1 + (n % 4), 48 + t.int(0, 14), 100, 20); t.render(t.int(20, 60)); }
  t.secs(0.4); t.post(PE.REC, 0); t.secs(4.2); t.check('take', 300);
  t.post(PE.REC, 0); t.secs(0.2);                     // a layer over it
  for (let n = 0; n < 4; n++) { t.finger(5, 60 + t.int(0, 12), 90, 16); t.render(t.int(30, 80)); }
  t.post(PE.REC, 0); t.secs(4.0); t.check('layer', 300);
  t.post(PE.UNDO, 0); t.secs(2.5); t.check('undo', 300);
  t.post(PE.SELECT, 3); t.secs(0.05);
  t.post(PE.REC, 3); t.secs(2.2);
  for (let n = 0; n < 8; n++) { t.pad(0x91, 36 + t.int(0, 7), 110); t.render(8); t.pad(0x81, 36, 0); t.render(t.int(20, 50)); }
  t.post(PE.REC, 3); t.secs(4.5); t.check('second-track', 300);
  t.post(PE.TRANSPORT, 0); t.secs(1.0); t.check('stopped');
  t.set(S.TEMPO, 0, 96); t.post(PE.TRANSPORT, 1); t.secs(5.0); t.check('slower', 300);
  t.set(S.MUTE, 0, 1); t.secs(2.0); t.set(S.MUTE, 0, 0); t.secs(1.0); t.check('mute', 200);
  t.post(PE.CLEAR, 0); t.secs(2.5); t.check('cleared-one', 100);
  t.post(PE.CLEAR_ALL); t.secs(1.5);
  t.quiet(); t.check('quiet');
});

// 4. the effects: every kind in a slot, its three macros moved, latched and touched
script('fx', 0xf0f0, (t) => {
  t.set(S.VOLUME, 0, 0.6); t.set(S.TEMPO, 0, 110);
  t.post(PE.SELECT, 0);
  for (let k = 0; k < 14; k++) {
    const slot = k % NFX;
    t.set(S.FX_KIND, slot, k); t.set(S.FX_X, slot, t.rnd()); t.set(S.FX_Y, slot, t.rnd()); t.set(S.FX_Z, slot, t.rnd());
    if (k & 1) t.set(S.FX_LATCH, slot, 1); else t.post(PE.FX, slot, 1);
    for (let n = 0; n < 3; n++) { t.finger(1 + n, 50 + t.int(0, 20), 105, 24); t.set(S.FX_X, slot, t.rnd()); t.set(S.FX_Y, slot, t.rnd()); t.render(10); }
    t.set(S.FX_Z, slot, t.rnd()); t.render(40);
    if (k & 1) t.set(S.FX_LATCH, slot, 0); else t.post(PE.FX, slot, 0);
    t.secs(1.2); t.check(`fx${k}`, 300);
  }
  t.quiet(2.5); t.check('quiet');
});

// 6. a person's own sounds in the engine's slots: made-up samples, mono and stereo, looped and struck, at rates of
// their own; a kit; a slot filled again and emptied while its notes ring
script('slots', 0x51075, (t) => {
  const B = E.g_builtin_count();
  const zone = (o) => ({ lokey: 0, hikey: 127, root: 60, lovel: 0, hivel: 127, tune: 0, vol: 0, ...o });
  const keys = melodicSound({ name: 'Made Keys', cat: 0, col: [0x22aaff, 0xff2288], release: 0.3 }, 0.45);
  const pad = melodicSound({ name: 'Made Pad', cat: 4, col: [0x9bff5b, 0x5ce1ff], release: 1.5 }, 0.3);
  const kit = kitSound({ name: 'Made Kit', col: [0xff6b3d, 0xffd23f] }, 0.6);
  t.set(S.VOLUME, 0, 0.7);
  // slot 0: three samples over the keys (a loop at 48 kHz, a stereo one-shot at 44.1 kHz, a soft layer at 22.05 kHz)
  t.slot(0, keys, [zone({ hikey: 59, root: 48, s: 0 }), zone({ lokey: 60, root: 72, lovel: 64, s: 1 }), zone({ lokey: 60, root: 66, hivel: 63, tune: 12, vol: -3, s: 2 })],
    [[24000, 48000, 9600, 19200, 1, 96, 0, 11], [30000, 44100, 0, 0, 2, 50, 9, 22], [9000, 22050, 0, 0, 1, 40, 30, 33]]);
  t.post(PE.SELECT, 0); t.set(S.SOUND, 0, B + 0); t.render(2);
  for (let k = 0; k < 6; k++) { t.finger(1 + k, 40 + 6 * k, 30 + 18 * k, t.int(12, 40)); t.render(t.int(4, 12)); }
  t.render(40); t.check('keys', 300);
  // slot 5: a stereo loop for a pad, held under moving fingers; its macros moved
  t.slot(5, pad, [zone({ root: 57, s: 0 })], [[48000, 48000, 12000, 36000, 2, 120, 0, 44]]);
  t.post(PE.SELECT, 1); t.set(S.SOUND, 1, B + 5); t.render(2);
  t.pad(0x91, 52, 90); t.pad(0x92, 59, 70); t.pad(0x93, 64, 110); t.secs(1.2);
  t.pad(0xD1, 100, 0); t.pad(0xB2, 74, 110); t.pad(0xE3, 0, 80); t.set(S.MACRO, 1 | (0 << 2), 0.9); t.set(S.MACRO, 1 | (1 << 2), 0.2); t.secs(1.3);
  t.check('pad-held', 300);
  // slot 1: a kit, a made-up hit a pad; struck soft and hard
  t.slot(1, kit, Array.from({ length: 16 }, (_, p) => zone({ lokey: 36 + p, hikey: 36 + p, root: 36 + p, s: p, pad: p, name: `HIT ${p + 1}`, pcol: 0x102030 * (p + 1) })),
    Array.from({ length: 16 }, (_, p) => [3000 + 700 * p, p & 1 ? 44100 : 32000, 0, 0, p % 5 === 4 ? 2 : 1, 30 + 11 * p, 20 + 3 * p, 100 + p]));
  t.post(PE.SELECT, 3); t.set(S.SOUND, 3, B + 1); t.render(2);
  for (let p = 0; p < 16; p++) { t.pad(0x94 + (p & 3), 36 + p, 50 + 5 * p); t.render(10); t.pad(0x84 + (p & 3), 36 + p, 0); t.render(3); }
  t.render(30); t.check('kit-over-pad', 300);
  // the pad's slot filled again while its three notes ring: they stop there, and the new sound plays the next
  t.slot(5, keys, [zone({ root: 64, s: 0 })], [[20000, 48000, 0, 0, 1, 64, 12, 55]]);
  t.render(1);
  t.pad(0x81, 52, 0); t.pad(0x82, 59, 0); t.pad(0x83, 64, 0);
  t.post(PE.SELECT, 1); t.render(1);                  // (a track is selected with the next frames: then its notes)
  for (let k = 0; k < 4; k++) { t.finger(1 + k, 57 + 5 * k, 100, 16); t.render(6); }
  t.check('filled-again', 300);
  // the first slot emptied under a held note: silence there; the kit still plays
  t.post(PE.SELECT, 0); t.render(1); t.pad(0x95, 45, 100); t.render(30);
  t.empty(0); t.render(8);
  t.pad(0x85, 45, 0); t.post(PE.SELECT, 3); t.render(1);
  for (let p = 0; p < 8; p++) { t.pad(0x91, 36 + 2 * p, 110); t.render(9); t.pad(0x81, 36 + 2 * p, 0); t.render(3); }
  t.check('emptied', 200);
  t.empty(1); t.empty(5);
  t.quiet(); t.check('quiet');
  // chords of a sampled sound that slide into the next: each note fades under a new voice of its own
  t.slot(0, keys, [zone({ hikey: 59, root: 48, s: 0 }), zone({ lokey: 60, root: 72, s: 1 })],
    [[48000, 48000, 12000, 36000, 1, 96, 0, 11], [48000, 48000, 12000, 36000, 2, 50, 0, 22]]);
  t.post(PE.SELECT, 0); t.set(S.SOUND, 0, B + 0); t.set(S.CH_ON, 0, 1); t.set(S.CH_INVERT, 0, 2); t.set(S.CH_SLIDE, 0, 80); t.render(2);
  for (const n of [48, 53, 55, 51, 48]) { t.pad(0x91, n, t.int(50, 110)); t.render(t.int(100, 300)); t.pad(0x81, n, 0); t.render(8); }
  t.check('chords-slide', 300);
  t.set(S.CH_ON, 0, 0); t.empty(0); t.quiet(); t.check('quiet-again');
});

// 5. drums: a kit's pads as parts of any kit with their own knobs, and the groove with its faders, swing and a fill
script('drums', 0xd7a5, (t) => {
  const T = 3, kit = kits[0], kit2 = kits[kits.length - 1];
  t.set(S.VOLUME, 0, 0.5); t.set(S.TEMPO, 0, 124);
  t.set(S.SOUND, T, kit); t.post(PE.SELECT, T); t.render(4);
  for (let p = 0; p < 16; p++) { t.pad(0x91 + (p & 3), 36 + p, 70 + 3 * p); t.render(14); t.pad(0x81 + (p & 3), 36 + p, 0); t.render(4); }
  t.check('kit', 300);
  t.set(S.PARTS_ON, T, 1);
  for (let p = 0; p < 16; p++) {
    const a = T | (p << 2);
    if (p & 1) { t.set(S.PART_SOUND, a, kit2); t.set(S.PART_PAD, a, t.int(0, 15)); }
    t.set(S.PART_PITCH, a, t.int(-12, 12)); t.set(S.PART_DECAY, a, t.rnd() * 2 - 1); t.set(S.PART_TONE, a, t.rnd() * 2 - 1);
    t.set(S.PART_LEVEL, a, 0.5 + 0.5 * t.rnd());
  }
  for (let p = 0; p < 16; p++) { t.pad(0x91 + (p & 3), 36 + p, 100); t.render(12); t.pad(0x81 + (p & 3), 36 + p, 0); t.render(6); }
  t.check('parts', 300);
  t.set(S.GV_TRACK, 0, T); t.set(S.GV_LANES, 0, 0xffff);
  for (let g = 0; g < Math.min(STYLES, 6); g++) {
    t.set(S.GV_STYLE, 0, g);
    for (let d = 0; d < 4; d++) t.set(S.GV_DENS, d, 0.3 + 0.7 * t.rnd());
    t.set(S.GV_SWING, 0, t.rnd()); t.set(S.GV_VARY, 0, t.rnd());
    t.post(PE.GROOVE, 1); t.secs(3.0);
    t.post(PE.FILL, 1); t.secs(1.0); t.post(PE.FILL, 0); t.secs(1.2);
    t.post(PE.GROOVE, 0); t.secs(0.6); t.check(`groove${g}`, 300);
  }
  t.set(S.PARTS_ON, T, 0);
  t.quiet(); t.check('quiet');
});

// 6. chords that slide into the next (SLIDE), in every way a chord is turned; strummed, held over and two at once
script('slides', 0x51de, (t) => {
  t.set(S.VOLUME, 0, 0.6); t.set(S.KEY, 0, 0); t.set(S.SCALE, 0, 1);
  const chord = (n, v, r) => { t.pad(0x91, n, v); t.render(r); t.pad(0x81, n, 0); t.render(t.int(0, 30)); };
  for (let k = 0; k < 6; k++) {
    t.post(PE.SELECT, 0); t.set(S.SOUND, 0, [0, 21, 1, 22, 20, 8][k]);
    t.set(S.CH_ON, 0, 1); t.set(S.CH_CPLX, 0, 1 + (k % 4)); t.set(S.CH_INVERT, 0, k % 3); t.set(S.CH_BASS, 0, k & 1);
    t.set(S.CH_STRUM, 0, k === 3 ? 40 : 0); t.set(S.CH_SLIDE, 0, 40 + 12 * k); t.render(2);
    for (let n = 0; n < 6; n++) chord(48 + t.int(0, 14), t.int(30, 120), t.int(40, 200));
    t.pad(0x91, 48, 100); t.render(150); t.pad(0x92, 53, 60); t.render(100); t.pad(0xE2, 0, 72); t.render(60);   // held over, and bent
    t.pad(0x81, 48, 0); t.pad(0x93, 55, 90); t.pad(0x94, 51, 90); t.render(200);
    t.pad(0x82, 53, 0); t.pad(0x83, 55, 0); t.pad(0x84, 51, 0); t.render(200);
    t.check(`slide${k}`, 300);
  }
  t.set(S.CH_ON, 0, 0); t.quiet(); t.check('quiet');
});
