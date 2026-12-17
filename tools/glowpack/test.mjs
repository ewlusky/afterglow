// glowpack's test, on made-up sounds only: sine-wave WAVs written here, a recipe of all three kinds of sound (an .sfz,
// one file a key, a 4x4 kit), built, checked, and the zip read back by the iPad apps' own reader (zip.js + packs.js).
//   node tools/glowpack/test.mjs        (exits non-zero on any failure; writes only to a temporary folder)
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
import fs from 'fs';
import os from 'os';
import path from 'path';
import zlib from 'zlib';
import { build, check, KIT_BASE } from './glowpack.mjs';
import { openZip } from '../../ipad/core/zip.js';
import { scanZip, CAT } from '../../ipad/core/packs.js';

function wav(file, hz, secs = 0.2, sr = 44100) {   // 16-bit mono sine
  const n = Math.round(secs * sr), b = Buffer.alloc(44 + n * 2);
  b.write('RIFF', 0); b.writeUInt32LE(36 + n * 2, 4); b.write('WAVEfmt ', 8); b.writeUInt32LE(16, 16); b.writeUInt16LE(1, 20);
  b.writeUInt16LE(1, 22); b.writeUInt32LE(sr, 24); b.writeUInt32LE(sr * 2, 28); b.writeUInt16LE(2, 32); b.writeUInt16LE(16, 34);
  b.write('data', 36); b.writeUInt32LE(n * 2, 40);
  for (let i = 0; i < n; i++) b.writeInt16LE(Math.round(8000 * Math.sin((2 * Math.PI * hz * i) / sr)), 44 + i * 2);
  fs.writeFileSync(file, b);
}
const hz = (k) => 440 * 2 ** ((k - 69) / 12);
let fails = 0;
const ok = (cond, what) => { console.log(`${cond ? 'PASS' : 'FAIL'} ${what}`); if (!cond) fails++; };

const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'glowpack-'));
try {
  const src = path.join(tmp, 'src'), out = path.join(tmp, 'out');
  fs.mkdirSync(path.join(src, 'multi'), { recursive: true }); fs.mkdirSync(path.join(src, 'keys')); fs.mkdirSync(path.join(src, 'kit')); fs.mkdirSync(out);
  for (const k of [48, 60, 72]) wav(path.join(src, 'multi', `Tone ${k}.wav`), hz(k));
  fs.writeFileSync(path.join(src, 'multi', 'Tone.sfz'), [48, 60, 72].map((k, i) =>
    `<region> sample=Tone ${k}.wav lokey=${[0, 55, 67][i]} hikey=${[54, 66, 127][i]} pitch_keycenter=${k}`).join('\n'));
  for (const k of [36, 43, 50]) wav(path.join(src, 'keys', `Sub ${k}.wav`), hz(k));
  const pads = ['kick', 'snare', 'hat closed', 'hat open'].map((n, i) => { const f = path.join(src, 'kit', `${n}.wav`); wav(f, 100 + 200 * i, 0.05); return f; });
  const recipe = { name: 'Made Up', author: 'test', sounds: [
    { name: 'Tone Pad', category: 'pad', sfz: path.join(src, 'multi', 'Tone.sfz') },
    { name: 'Sub Bass', category: 'bass', samples: path.join(src, 'keys'), match: '^Sub (\\d+)\\.wav$' },
    { name: 'Test Kit', category: 'kit', pads } ] };
  const { root, zipPath, pack } = build(recipe, out);
  const { errs } = check(root);
  ok(errs.length === 0, `check() finds nothing wrong${errs.length ? ': ' + errs.join('; ') : ''}`);
  ok(pack.sounds.length === 3, 'three sounds in glowpack.json');

  const bass = fs.readFileSync(path.join(root, 'Sub Bass.sfz'), 'utf8');
  ok(/lokey=0 hikey=39 pitch_keycenter=36/.test(bass) && /lokey=40 hikey=46 pitch_keycenter=43/.test(bass) && /lokey=47 hikey=127 pitch_keycenter=50/.test(bass),
    'one file a key: each key goes to the nearest root, the ends reach 0 and 127');
  ok(/bend_up=4800/.test(bass) && /cutoff_chanaft=3600/.test(bass) && /cutoff2_oncc74=6600/.test(bass) && /ampeg_release_oncc132=-0.3/.test(bass),
    'touch: glide 48 semitones, press and slide filters, lift shortens the release');
  const kit = fs.readFileSync(path.join(root, 'Test Kit.sfz'), 'utf8');
  ok(/loop_mode=one_shot/.test(kit) && kit.includes(`lokey=${KIT_BASE} hikey=${KIT_BASE}`) && kit.includes(`lokey=${KIT_BASE + 3} hikey=${KIT_BASE + 3}`), 'kit: one-shots from note 36 up');
  const cols = [...fs.readFileSync(path.join(root, 'colours', 'Test Kit.colours'), 'utf8').matchAll(/argb="ff([0-9a-f]{6})"/g)].map((m) => m[1]);
  ok(cols.length === 16 && cols[12] === 'ff6b3d' && cols[13] === 'ffd23f', 'kit colours listed from the top left (pad 1, the kick, is bottom left)');

  const buf = fs.readFileSync(zipPath);
  const zip = await openZip({ size: buf.length, read: async (o, n) => new Uint8Array(buf.subarray(o, o + n)) }, async (b) => new Uint8Array(zlib.inflateRawSync(b)));
  const packs = await scanZip(zip, 'Made Up');
  const sounds = packs.flatMap((p) => p.sounds);
  ok(sounds.length === 3 && packs.every((p) => !p.skipped.length), 'the iPad reader plays all three sounds from the zip');
  const sub = sounds.find((s) => s.name === 'Sub Bass');
  ok(sub && sub.cat === CAT.BASS && sub.zones.length === 3 && sub.release === 0.4, 'the reader sees the bass as BASS, 3 zones, its release');
} finally { fs.rmSync(tmp, { recursive: true, force: true }); }
console.log(fails ? `${fails} FAILED` : 'all passed');
process.exit(fails ? 1 : 0);
