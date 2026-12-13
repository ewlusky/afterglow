// The iPad apps' pack reading under Node: zip.js and packs.js over made-up packs laid out as the real ones are
// (fixtures.mjs): which sounds each zip gives, their zones, loops, velocity layers, kit pads and colours, and what is
// left out and why. Run: node ipad/test/packs.mjs
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
import { openZip } from '../core/zip.js';
import { scanZip, packFiles, audioInfo, zoneFrames, loopIn, parseSfz, noteNum, slotPlan, CAT } from '../core/packs.js';
import { cut } from '../core/library.js';
import { makeFixtures, bufferSource, nodeInflate, flac, sine, FIX } from './fixtures.mjs';
import zlib from 'zlib';
let fails = 0; const ok = (c, m) => { console.log((c ? 'ok   ' : 'FAIL ') + m); if (!c) fails++; };
const F = makeFixtures();
const open = (n) => openZip(bufferSource(F[n]), nodeInflate);

// the NOISE-style pack
let zip = await open('Test Pack.zip');
ok(zip.names.length === 18, `the pack's zip lists ${zip.names.length} entries`);
let packs = await scanZip(zip, 'Test Pack');
ok(packs.length === 1 && packs[0].name === 'Test Pack' && packs[0].kind === 'noise', 'one NOISE pack, named by its manifest');
const P = packs[0], by = (n) => P.sounds.find((s) => s.name === n);
ok(P.sounds.map((s) => s.name).join(',') === 'Sine Keys,Test Kit', `its sounds: ${P.sounds.map((s) => s.name).join(', ')}`);
const why = Object.fromEntries(P.skipped.map((x) => [x.name, x.why]));
ok(/synth sound/.test(why['Synth Only']) && /NotHere/.test(why['Missing Set']) && /synth kit/.test(why['Synth Kit 4x4']) && /Strobe2/.test(why['Odd One']),
  'left out, each with its reason: ' + P.skipped.map((x) => `${x.name} (${x.why})`).join('; '));
const keys = by('Sine Keys');
ok(keys.id === 'Test Pack/Sine Keys' && keys.cat === CAT.KEYS && keys.desc.startsWith('Three sines') && keys.release === 0.5,
  'Sine Keys: its id, KEYS from its first tag, its description, its release');
ok(keys.col[0] === 0x22aaff && keys.col[1] === 0xff2288, 'Sine Keys: NOISE\'s two colours');
const z48 = keys.zones.find((z) => z.root === 48), soft = keys.zones.find((z) => z.root === 72 && z.hivel === 63), hard = keys.zones.find((z) => z.lovel === 64);
ok(z48 && z48.lokey === 0 && z48.hikey === 59 && z48.ls === FIX.loopStart && z48.le === FIX.loopEnd + 1, 'the low zone: keys 0-59 on 48, looped (le: one past loop_end)');
ok(soft && soft.lokey === 60 && soft.f.endsWith('s72 soft.wav') && hard && hard.vol === -3 && soft.ls == null, 'the high zone: two velocity layers (c4 = 60, a name with a space, -3 dB, no loop)');
const kit = by('Test Kit');
ok(kit.kind === 'kit' && kit.cat === CAT.DRUMS, 'Test Kit 4x4: a kit, named without its 4x4');
const pads = new Set(kit.zones.map((z) => z.pad));
ok(pads.size === FIX.kitPads && kit.zones.length === 20, `16 pads from the kit's patches (${kit.zones.length} zones: the snares have two layers)`);
const p0 = kit.zones.find((z) => z.pad === 0), p1 = kit.zones.filter((z) => z.pad === 1), p2 = kit.zones.find((z) => z.pad === 2);
ok(p0.lokey === 36 && p0.name === 'KICK' && p1.length === 2 && p1[0].hivel === 64 && p1[1].lovel === 65 && p2.name === 'CL HAT',
  `pad names and layers: ${p0.name}, ${p1.map((z) => z.name + ' ' + z.lovel + '-' + z.hivel).join(' / ')}, ${p2.name}`);
ok(p0.pcol === 0xd0d0d0 && kit.zones.find((z) => z.pad === 12).pcol === 0x101010, 'pad colours as NOISE lists them (from the top left)');
ok(packFiles(P).length === 8, `the entries the pack plays: ${packFiles(P).length} (3 sines, 5 drum files)`);
const s48 = await zip.bytes(z48.f), i48 = audioInfo(s48);
ok(i48 && i48.rate === 44100 && i48.frames === 44100 && i48.ch === 1 && i48.bits === 16, `a FLAC's header read: ${JSON.stringify(i48)}`);
const ihard = audioInfo(await zip.bytes(hard.f));
ok(ihard && ihard.ch === 2 && ihard.frames === 26460, `a WAV's header read: ${JSON.stringify(ihard)}`);
ok(loopIn(z48, 44100)?.le === 44100 && zoneFrames(z48, 44100) === 44100, 'a loop_end that is the file\'s length (one past its last frame): the loop ends at the file\'s end');
ok(loopIn({ ls: 10, le: 50 }, 40) === null && loopIn({ ls: 10, le: 41 }, 40)?.le === 40 && loopIn({ ls: 39, le: 41 }, 40) === null, 'a loop well past the end, or too short, is none');
ok(zoneFrames(hard, 26460) === 26460 && zoneFrames({ off: 100, end: 199 }, 1000) === 100 && zoneFrames({ cap: 300 }, 1000) === 300, 'a zone\'s frames (its own end, a cap)');
const big = flac(sine(100, 96000, 0.01));        // (its header says 5e9 frames: 36 bits)
big[21] = (big[21] & 0xf0) | Math.floor(5e9 / 4294967296); big.writeUInt32BE(5e9 % 4294967296, 22);
ok(audioInfo(big).frames === 5e9 && audioInfo(big).rate === 96000, 'a FLAC past 2^32 frames, at 96 kHz');

// a sound's room in a slot: past the budget it goes mono, then to its firm layer
const lay = (n) => Array.from({ length: n }, (_, i) => ({ f: 'f' + i, lokey: i % 128, hikey: i % 128, root: i % 128, lovel: i < n / 2 ? 0 : 101, hivel: i < n / 2 ? 100 : 127 }));
const metaOf = (zs, frames, ch) => Object.fromEntries(zs.map((z) => [z.f, [44100, frames, ch]]));
let zs = lay(100), plan = slotPlan(zs, metaOf(zs, 44100, 2), 100 * 44100 * 4);
ok(!plan.mono && !plan.firm && plan.fits && plan.bytes === 100 * 44100 * 4, 'a sound that fits: stereo, every layer');
plan = slotPlan(zs, metaOf(zs, 44100, 2), 100 * 44100 * 2);
ok(plan.mono && !plan.firm && plan.fits, 'twice the budget: mono');
plan = slotPlan(zs, metaOf(zs, 44100, 2), 60 * 44100 * 2);
ok(plan.mono && plan.firm && plan.zones.length === 50 && plan.fits, 'more: mono on the firm layer');
plan = slotPlan(zs, metaOf(zs, 44100, 2), 10 * 44100 * 2);
ok(!plan.fits, 'still more: it does not fit (the page says so)');
zs = lay(88).map((z) => ({ ...z, lovel: 0, hivel: 127 }));     // (one layer of long one-shots, as Cinematica's Old Ghosts)
plan = slotPlan(zs, metaOf(zs, 44100 * 20, 2), 128 * 1048576);
ok(plan.mono && !plan.firm && plan.cap >= 44100 * 15 && plan.cap < 44100 * 20 && plan.fits && plan.zones.every((z) => z.cap === plan.cap),
  `long one-shots past the budget even in mono: shortened to ${(plan.cap / 44100).toFixed(1)} s, every key kept`);
zs = lay(1000); plan = slotPlan(zs, metaOf(zs, 100, 1), 1e9);
ok(plan.firm && plan.zones.length === 500 && plan.zones.every((z) => z.lovel === 0 && z.hivel === 127), 'past 512 zones: the firm layer, across all velocities');

// cut(): a decoded file into a zone's sample (a stand-in for the browser's AudioBuffer)
const ab = (chs, rate = 44100) => ({ numberOfChannels: chs.length, length: chs[0].length, sampleRate: rate, getChannelData: (c) => chs[c] });
const ramp = Float32Array.from({ length: 1000 }, (_, i) => 0.5), left = Float32Array.from({ length: 1000 }, () => 0.5), right = Float32Array.from({ length: 1000 }, () => -0.25);
let c = cut(ab([ramp]), { ls: 100, le: 1001 });
ok(c.frames === 1000 && c.ls === 100 && c.le === 1000 && c.ch === 1, 'cut: a loop_end one past the file loops to its end');
c = cut(ab([left, right]), { off: 10, end: 509 });
ok(c.frames === 500 && c.ch === 2 && c.data[0] === 16384 && c.data[1] === -8192 && c.le === 0, 'cut: stereo kept, offset and end as the .sfz says');
c = cut(ab([left, right]), {}, true);
ok(c.ch === 1 && c.data[0] === 4096, 'cut: the two channels as one (mono)');
c = cut(ab([ramp]), { cap: 400 });
ok(c.frames === 400 && c.data[0] === 16384 && Math.abs(c.data[399]) < 200 && c.data[350] === 8192 && c.data[299] === 16384, 'cut: a capped note ends faded');
c = cut(ab([ramp]), { cap: 400, ls: 100, le: 900 });
ok(c.frames === 900 && c.le === 900, 'cut: a looped note is never capped');

// rendered kits
zip = await open('Test Kits.zip');
packs = await scanZip(zip, 'Test Kits');
const K = packs[0];
ok(packs.length === 1 && K.kind === 'kits' && K.name === 'Test Kits', 'rendered kits: one pack, named by the zip (renders.json at its top)');
ok(K.sounds.map((s) => s.name).join(',') === 'Test Rendered,Other Kit' && K.sounds[1].desc === 'from Some Pack', `its kits: ${K.sounds.map((s) => s.name).join(', ')} (NOISE and 4x4 left off; Pack / Kit: the kit, from its pack)`);
ok(K.skipped.length === 1 && K.skipped[0].name === 'Gone Kit', 'a kit whose files are missing is left out');
const tr = K.sounds[0];
ok(tr.zones.length === 16 && tr.zones[0].lokey === 36 && tr.zones[15].lokey === 51 && tr.zones[2].name === 'CL HAT' && tr.zones[0].pcol === 0xff6b3d,
  `16 pads on 36-51, named and coloured by part (${tr.zones.slice(0, 4).map((z) => z.name).join(', ')})`);

// any .sfz
zip = await open('Loose Sfz.zip');
packs = await scanZip(zip, 'Loose Sfz');
ok(packs.length === 1 && packs[0].sounds.length === 1 && packs[0].sounds[0].name === 'Bell' && packs[0].sounds[0].cat === CAT.PLUCK
  && packs[0].sounds[0].zones.length === 1 && packs[0].skipped[0].name === 'Lost', 'a zip with a comment: its .sfz (a missing sample left out; an .sfz with none skipped)');

// nothing
zip = await open('Nothing.zip');
ok((await scanZip(zip, 'Nothing')).length === 0, 'a zip of nothing to play gives no pack');

// the .sfz reader on its own
const r = parseSfz('<global> volume=-6 <group> lovel=10 hivel=20 <region> sample=..\\\\a\\\\b.wav key=c#3 transpose=12 // note\n<region> sample=c.wav lokey=40 hikey=41 pitch_keycenter=40 loop_start=5 loop_end=9 loop_mode=one_shot', 'x/y/');
ok(r.length === 2 && r[0].sample === 'x/a/b.wav' && r[0].lokey === 49 && r[0].root === 37 && r[0].volume === -6 && r[0].lovel === 10 && r[1].ls === null,
  '.sfz: headers carry down, paths with .. and backslashes, note names, transpose, one_shot is no loop');
ok(noteNum('db4') === 61 && noteNum('C-1') === 0 && noteNum('x') === null, 'note names: db4 61, C-1 0');

// a damaged zip
const cutZip = F['Test Pack.zip'].subarray(0, 1000);
let err = ''; try { await openZip(bufferSource(cutZip), nodeInflate); } catch (e) { err = e.message; }
ok(err === 'not a zip file', 'a cut-off zip: "not a zip file"');
void zlib;
console.log(fails ? `${fails} FAILED` : 'all passed');
process.exit(fails ? 1 : 0);
