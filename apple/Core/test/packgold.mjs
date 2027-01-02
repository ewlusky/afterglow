// GlowCore's tests – the judge of the native pack reader (glow_zip.c, glow_audio.c, glow_packs.c): the pages' own
// code (ipad/core zip.js, packs.js, flac.js and library.js) reads made-up zips and sound files, and what it answers is
// written down for test/packtest.c to compare with what the C makes of the same bytes. Every sound here is made up:
// the page tests' packs (ipad/test/fixtures.mjs), and odd ones of this file's own that poke at the corners (ZIP64,
// every kind of deflate block, an .sfz full of traps, kits named awkwardly, a sound too large for its slot).
//   node apple/Core/test/packgold.mjs DIR     writes the zips, the sound files and DIR/expect.txt
// Nothing is kept in the repository: run.sh makes them anew each time, with whatever Node is at hand.
//   node apple/Core/test/packgold.mjs DIR real FOLDER [SHARES [EVERY]]
//                                             a person's own packs: every zip in FOLDER read by the pages' code and
//                                             DIR/expect.txt written for `packtest DIR real FOLDER`. Nothing is written
//                                             to FOLDER, and DIR is theirs to keep off any repository (test/real.sh).
//                                             Each sound is made ready at the page's budget, and at SHARES of its own
//                                             size besides (say 0.45,0.12) to see it give way; with EVERY, only one
//                                             sound in so many (a large library: "" 10).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// expect.txt, a line each: "> ..." is what packtest is to do (> zip NAME, > prepare PACK SOUND BUDGET, > audio NAME),
// the lines under it what must come of it. A line that starts with ~ holds a number that may differ in its last bits
// (a logarithm in it: the C library's is not the browser's); every other line is the same to the letter.
import fs from 'fs';
import path from 'path';
import zlib from 'zlib';
import { fileURLToPath } from 'url';
import { openZip } from '../../../ipad/core/zip.js';
import { scanZip, packFiles, audioInfo, slotPlan, zoneKey } from '../../../ipad/core/packs.js';
import { cut, momentaryMax, melodicSound, kitSound, packSound, packZones, BUDGET } from '../../../ipad/core/library.js';
import { decodeFlac, isFlac } from '../../../ipad/core/flac.js';
import { makeFixtures, bufferSource, nodeInflate, wav, flac, FLAC_CASES } from '../../../ipad/test/fixtures.mjs';
import { made, hex } from './made.mjs';

const dir = process.argv[2], real = process.argv[3] === 'real' ? process.argv[4] : null;
if (!dir || (process.argv[3] && !real)) { console.error('packgold.mjs DIR [real FOLDER [SHARES [EVERY]]]'); process.exit(2); }
fs.mkdirSync(dir, { recursive: true });
const here = path.dirname(fileURLToPath(import.meta.url));
const lines = [];
// what was found, counted (said at the end for a person's own packs)
const tally = { packs: 0, sounds: 0, kits: 0, zones: 0, skipped: {}, asked: 0, made: 0, large: 0, unread: 0, mono: 0, firm: 0, short: 0, bytes: 0, most: 0, seen: 0 };
const count = (o, k) => { o[k] = (o[k] || 0) + 1; };

// ---------------------------------------------------------------- how things are written down -------------------
const q = (s) => '"' + String(s).replace(/[\\"]/g, '\\$&').replace(/[\x00-\x1f\x7f]/g, (c) => '\\x' + c.charCodeAt(0).toString(16).padStart(2, '0')) + '"';
function num(v) {                                 // a whole number as it is; any other by its 64 bits
  if (Number.isNaN(v)) return 'nan';
  if (Number.isInteger(v) && Math.abs(v) < 2 ** 53) return String(v);
  const b = Buffer.alloc(8); b.writeDoubleBE(v); return 'x' + b.toString('hex');
}
const opt = (v) => (v == null ? '-' : num(v));
const hex6 = (c) => (c >>> 0).toString(16).padStart(6, '0');
function hash(b) {                                // (two 32-bit sums: quick in both languages)
  let h1 = 0x811c9dc5 | 0, h2 = 0x01234567;
  for (let i = 0; i < b.length; i++) { h1 = Math.imul(h1 ^ b[i], 0x01000193); h2 = Math.imul(h2 + b[i], 0x5bd1e995); h2 ^= h2 >>> 15; }
  return (h1 >>> 0).toString(16).padStart(8, '0') + (h2 >>> 0).toString(16).padStart(8, '0');
}
const bytesOf = (a) => new Uint8Array(a.buffer, a.byteOffset, a.byteLength);

// ---------------------------------------------------------------- made-up sound files ---------------------------
const tone = (frames, ch, rate, period, decay = 0, seed = 1) => ({ data: made(frames, ch, period, decay, seed), rate, ch, frames });
// a WAV of any width: kind 'i8' (unsigned), 'i16', 'i24', 'i32', 'f32', 'f64'; ext: WAVE_FORMAT_EXTENSIBLE; before: a
// chunk ahead of the sound (an odd length: padded); says: the frames its header claims
function wavOf(a, kind, { ext = false, before = null, says = null } = {}) {
  const width = { i8: 1, i16: 2, i24: 3, i32: 4, f32: 4, f64: 8 }[kind], float = kind[0] === 'f', n = a.data.length;
  const body = Buffer.alloc(n * width);
  for (let i = 0; i < n; i++) {
    const v = a.data[i], o = i * width;
    if (kind === 'i8') body[o] = (v >> 8) + 128;
    else if (kind === 'i16') body.writeInt16LE(v, o);
    else if (kind === 'i24') body.writeIntLE(v * 256 + (i % 251), o, 3);
    else if (kind === 'i32') body.writeInt32LE(v * 65536 + (i % 65521), o);
    else if (kind === 'f32') body.writeFloatLE(v / 32768 * 1.25, o);          // (a float file may pass full scale)
    else body.writeDoubleLE(v / 32768 + 1e-9 * i, o);
  }
  const fmt = Buffer.alloc(ext ? 48 : 24);
  fmt.write('fmt ', 0); fmt.writeUInt32LE(ext ? 40 : 16, 4); fmt.writeUInt16LE(ext ? 0xfffe : float ? 3 : 1, 8); fmt.writeUInt16LE(a.ch, 10);
  fmt.writeUInt32LE(a.rate, 12); fmt.writeUInt32LE(a.rate * a.ch * width, 16); fmt.writeUInt16LE(a.ch * width, 20); fmt.writeUInt16LE(width * 8, 22);
  if (ext) { fmt.writeUInt16LE(22, 24); fmt.writeUInt16LE(width * 8, 26); fmt.writeUInt32LE(3, 28); fmt.writeUInt16LE(float ? 3 : 1, 32); }
  const parts = [fmt];
  if (before) { const c = Buffer.alloc(8 + before.length + (before.length & 1)); c.write('LIST', 0); c.writeUInt32LE(before.length, 4); c.write(before, 8); parts.push(c); }
  const dh = Buffer.alloc(8); dh.write('data', 0); dh.writeUInt32LE(says != null ? says * a.ch * width : body.length, 4);
  parts.push(dh, body);
  const all = Buffer.concat(parts), head = Buffer.alloc(12);
  head.write('RIFF', 0); head.writeUInt32LE(4 + all.length, 4); head.write('WAVE', 8);
  return Buffer.concat([head, all]);
}
// an AIFF (or AIFC: comp 'NONE', 'sowt', 'fl32'), big-endian; offset: bytes its sound starts after
function aiffOf(a, bits, comp = null, offset = 0) {
  const width = comp === 'fl32' ? 4 : bits / 8, n = a.data.length, body = Buffer.alloc(offset + n * width);
  for (let i = 0; i < n; i++) {
    const v = a.data[i], o = offset + i * width;
    if (comp === 'fl32') body.writeFloatBE(v / 32768, o);
    else if (comp === 'sowt') body.writeInt16LE(v, o);
    else if (bits === 8) body.writeInt8(v >> 8, o);
    else if (bits === 16) body.writeInt16BE(v, o);
    else body.writeIntBE(v * 256 + (i % 199), o, 3);
  }
  const comm = Buffer.alloc(comp ? 8 + 24 : 8 + 18);
  comm.write('COMM', 0); comm.writeUInt32BE(comm.length - 8, 4); comm.writeUInt16BE(a.ch, 8); comm.writeUInt32BE(a.frames, 10); comm.writeUInt16BE(bits, 14);
  let e = 16383 + 31, m = a.rate;                 // the rate as an 80-bit float
  while (m < 0x80000000) { m *= 2; e--; }
  comm.writeUInt16BE(e, 16); comm.writeUInt32BE(m, 18); comm.writeUInt32BE(0, 22);
  if (comp) { comm.write(comp, 26); comm.writeUInt8(0, 30); comm.writeUInt8(0, 31); }
  const ssnd = Buffer.alloc(16); ssnd.write('SSND', 0); ssnd.writeUInt32BE(8 + body.length, 4); ssnd.writeUInt32BE(offset, 8);
  const all = Buffer.concat([comm, ssnd, body]), head = Buffer.alloc(12);
  head.write('FORM', 0); head.writeUInt32BE(4 + all.length, 4); head.write(comp ? 'AIFC' : 'AIFF', 8);
  return Buffer.concat([head, all]);
}
// What a browser's decoder gives for those (whole numbers over their full scale, floats as they are, two channels at
// the most): this file's own reading of them, written apart from the C.
function decodeWav(b) {
  const dv = new DataView(b.buffer, b.byteOffset, b.byteLength), tag = (o) => String.fromCharCode(b[o], b[o + 1], b[o + 2], b[o + 3]);
  let f = null;
  for (let o = 12; o + 8 <= b.length;) {
    const id = tag(o), len = dv.getUint32(o + 4, true);
    if (id === 'fmt ') { f = { kind: dv.getUint16(o + 8, true), ch: dv.getUint16(o + 10, true), rate: dv.getUint32(o + 12, true), align: dv.getUint16(o + 20, true) }; if (f.kind === 0xfffe) f.kind = dv.getUint16(o + 32, true); }
    if (id === 'data') {
      const bytes = Math.min(len, b.length - o - 8), width = f.align / f.ch, frames = Math.floor(bytes / f.align), keep = Math.min(2, f.ch);
      const chans = Array.from({ length: keep }, () => new Float32Array(frames));
      for (let i = 0; i < frames; i++) for (let c = 0; c < keep; c++) {
        const p = o + 8 + (i * f.ch + c) * width;
        chans[c][i] = f.kind === 3 ? (width === 4 ? dv.getFloat32(p, true) : dv.getFloat64(p, true))
          : width === 1 ? (b[p] - 128) / 128 : width === 2 ? dv.getInt16(p, true) / 32768
            : width === 3 ? ((b[p] | b[p + 1] << 8 | b[p + 2] << 16) << 8 >> 8) / 8388608 : dv.getInt32(p, true) / 2147483648;
      }
      return { numberOfChannels: keep, length: frames, sampleRate: f.rate, getChannelData: (c) => chans[c] };
    }
    o += 8 + len + (len & 1);
  }
  throw new Error('a WAV without its sound');
}
function decodeAiff(b) {
  const dv = new DataView(b.buffer, b.byteOffset, b.byteLength), tag = (o) => String.fromCharCode(b[o], b[o + 1], b[o + 2], b[o + 3]);
  let f = null;
  for (let o = 12; o + 8 <= b.length;) {
    const id = tag(o), len = dv.getUint32(o + 4);
    if (id === 'COMM') f = { ch: dv.getUint16(o + 8), frames: dv.getUint32(o + 10), bits: dv.getUint16(o + 14), rate: audioInfo(b).rate, comp: tag(8) === 'AIFC' ? tag(o + 26) : 'NONE' };
    if (id === 'SSND') {
      const width = f.comp === 'fl32' ? 4 : (f.bits + 7) >> 3, d0 = o + 16 + dv.getUint32(o + 8), keep = Math.min(2, f.ch);
      const frames = Math.min(f.frames, Math.floor((b.length - d0) / (width * f.ch)));
      const chans = Array.from({ length: keep }, () => new Float32Array(frames));
      for (let i = 0; i < frames; i++) for (let c = 0; c < keep; c++) {
        const p = d0 + (i * f.ch + c) * width;
        chans[c][i] = f.comp === 'fl32' ? dv.getFloat32(p) : f.comp === 'sowt' ? dv.getInt16(p, true) / 32768
          : width === 1 ? dv.getInt8(p) / 128 : width === 2 ? dv.getInt16(p) / 32768 : ((b[p] << 16 | b[p + 1] << 8 | b[p + 2]) << 8 >> 8) / 8388608;
      }
      return { numberOfChannels: keep, length: frames, sampleRate: f.rate, getChannelData: (c) => chans[c] };
    }
    o += 8 + len + (len & 1);
  }
  throw new Error('an AIFF without its sound');
}
function decode(buf) {
  const b = new Uint8Array(buf.buffer, buf.byteOffset, buf.byteLength), tag = String.fromCharCode(b[0], b[1], b[2], b[3]);
  if (isFlac(b)) return decodeFlac(b);
  if (tag === 'RIFF') return decodeWav(b);
  if (tag === 'FORM') return decodeAiff(b);
  throw new Error('not a sound file');
}

// ---------------------------------------------------------------- zips, made a field at a time ------------------
const CRC = new Int32Array(256).map((_, n) => { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; return c; });
const crc32 = (b) => { let c = -1; for (const x of b) c = CRC[(c ^ x) & 255] ^ (c >>> 8); return (c ^ -1) >>> 0; };
// entries: [name, data, how]. how: 'store', 'deflate' (zlib's choice of blocks), 'fixed' (fixed Huffman blocks), 'plain'
// (stored blocks inside deflate), { raw, usize } (bytes said to be deflate, as they are), each with 64: true for an
// entry whose sizes and place are written the ZIP64 way. zip64: the whole directory's count and place too.
function zipOf(entries, { zip64 = false, comment = '', stored = false } = {}) {
  const locals = [], central = [];
  let off = 0;
  for (const [name, data0, how0 = 'deflate'] of entries) {
    const how = stored ? { how: 'store' } : typeof how0 === 'string' ? { how: how0 } : how0;
    const data = Buffer.isBuffer(data0) ? data0 : Buffer.from(data0), nm = Buffer.from(name);
    const packed = how.raw ? how.raw : how.how === 'store' ? data : zlib.deflateRawSync(data, how.how === 'fixed' ? { strategy: zlib.constants.Z_FIXED } : how.how === 'plain' ? { level: 0 } : {});
    const method = how.how === 'store' ? 0 : 8, usize = how.usize ?? data.length, crc = crc32(data);
    const big = !!how[64], x64 = big ? Buffer.alloc(20) : Buffer.alloc(0), c64 = big ? Buffer.alloc(how.placeOnly ? 12 : 28) : Buffer.alloc(0);
    if (big) {
      x64.writeUInt16LE(1, 0); x64.writeUInt16LE(16, 2); x64.writeBigUInt64LE(BigInt(usize), 4); x64.writeBigUInt64LE(BigInt(packed.length), 12);
      c64.writeUInt16LE(1, 0); c64.writeUInt16LE(c64.length - 4, 2);
      if (how.placeOnly) c64.writeBigUInt64LE(BigInt(off), 4);
      else { c64.writeBigUInt64LE(BigInt(usize), 4); c64.writeBigUInt64LE(BigInt(packed.length), 12); c64.writeBigUInt64LE(BigInt(off), 20); }
    }
    const sizes64 = big && !how.placeOnly;
    const lh = Buffer.alloc(30);
    lh.writeUInt32LE(0x04034b50, 0); lh.writeUInt16LE(big ? 45 : 20, 4); lh.writeUInt16LE(0x800, 6); lh.writeUInt16LE(method, 8); lh.writeUInt16LE(0x21, 12);
    lh.writeUInt32LE(crc, 14); lh.writeUInt32LE(sizes64 ? 0xffffffff : packed.length, 18); lh.writeUInt32LE(sizes64 ? 0xffffffff : usize, 22);
    lh.writeUInt16LE(nm.length, 26); lh.writeUInt16LE(sizes64 ? x64.length : 0, 28);
    locals.push(lh, nm, sizes64 ? x64 : Buffer.alloc(0), packed);
    const ch = Buffer.alloc(46);
    ch.writeUInt32LE(0x02014b50, 0); ch.writeUInt16LE(big ? 45 : 20, 4); ch.writeUInt16LE(big ? 45 : 20, 6); ch.writeUInt16LE(0x800, 8); ch.writeUInt16LE(method, 10);
    ch.writeUInt16LE(0x21, 14); ch.writeUInt32LE(crc, 16); ch.writeUInt32LE(sizes64 ? 0xffffffff : packed.length, 20); ch.writeUInt32LE(sizes64 ? 0xffffffff : usize, 24);
    ch.writeUInt16LE(nm.length, 28); ch.writeUInt16LE(c64.length, 30); ch.writeUInt32LE(big ? 0xffffffff : off, 42);
    central.push(ch, nm, c64);
    off += 30 + nm.length + (sizes64 ? x64.length : 0) + packed.length;
  }
  const cd = Buffer.concat(central), cm = Buffer.from(comment), end = Buffer.alloc(22), tail = [];
  if (zip64) {
    const r = Buffer.alloc(56), l = Buffer.alloc(20);
    r.writeUInt32LE(0x06064b50, 0); r.writeBigUInt64LE(44n, 4); r.writeUInt16LE(45, 12); r.writeUInt16LE(45, 14);
    r.writeBigUInt64LE(BigInt(entries.length), 24); r.writeBigUInt64LE(BigInt(entries.length), 32); r.writeBigUInt64LE(BigInt(cd.length), 40); r.writeBigUInt64LE(BigInt(off), 48);
    l.writeUInt32LE(0x07064b50, 0); l.writeBigUInt64LE(BigInt(off + cd.length), 8); l.writeUInt32LE(1, 16);
    tail.push(r, l);
  }
  end.writeUInt32LE(0x06054b50, 0);
  end.writeUInt16LE(zip64 ? 0xffff : entries.length, 8); end.writeUInt16LE(zip64 ? 0xffff : entries.length, 10);
  end.writeUInt32LE(zip64 ? 0xffffffff : cd.length, 12); end.writeUInt32LE(zip64 ? 0xffffffff : off, 16); end.writeUInt16LE(cm.length, 20);
  return Buffer.concat([...locals, cd, ...tail, end, cm]);
}

// ---------------------------------------------------------------- the odd packs ---------------------------------
function oddZip(stored = false) {
  const P = 'Odd Pack/', E = [];
  const preset = (tags, desc, on1, on2, set0, set1, extra = '') => `<?xml version="1.0" encoding="UTF-8"?>
<EQUATOR_PRESET name="x" tags="${tags}" description="${desc}">
  <PARAM id="Sampler 1Enabled" value="${on1}"/>
  <PARAM id="Sampler 2Enabled" value="${on2}"/>
  <Module_0><Something Name="not this"/><Instrument Type="Sampler" ${extra}Name="${set0}"/></Module_0>
  <Module_1><Instrument Name="${set1}" Type="Sampler"/></Module_1>
</EQUATOR_PRESET>
`;
  const eq = (name, more = '') => `  <Preset name="${name}" engine="Equator" path="Equator/Presets/${name}.equatorpreset"${more}/>`;
  E.push([P + 'Odd.manifest', `\ufeff<?xml version="1.0" encoding="UTF-8"?>
<SoundPack version="1" name="Odd &amp; Ends">
${eq('Deep One')}
${eq('Sub Zero')}
${eq('Choir Thing')}
${eq('Sync Solo', ' colours="Colours/One.colours"')}
${eq('Koto')}
${eq('Riser FX', ' colours="Colours/Gone.colours"')}
${eq('Caf\u00e9 &quot;Keys&quot;')}
${eq('Stra\u00dfe Organ')}
${eq('koto')}
${eq('KOTO')}
${eq('Second Sampler')}
${eq('No Samples In Set')}
${eq('Not There')}
  <Presets name="not a preset"/>
  <Preset engine="Equator" path="Equator/Presets/Nameless.equatorpreset"/>
  <Preset name="No Engine" path="x"/>
  <Preset name="Two By Two 2x2" engine="MULTISYNTH" path="Multisynth\\Two By Two.multisynth" colours="Colours/Four.colours"/>
  <Preset name="Loose Kit 2x2" engine="Multisynth" path="Multisynth/Loose Kit.multisynth"/>
  <Preset name="Stem Kit" engine="Multisynth" path="Multisynth/Stem Kit.multisynth"/>
  <Preset name="Deaf Kit" engine="Multisynth" path="Multisynth/Deaf Kit.multisynth"/>
</SoundPack>
`]);
  const pre = (n, ...a) => E.push([`${P}Equator/Presets/${n}.equatorpreset`, preset(...a)]);
  pre('Deep One', 'Bass, Dark', 'A low thing.', 1, 0, 'SetA', '');
  pre('Sub Zero', '', '', 0.7, 0, 'SetA', '');
  pre('Choir Thing', 'Odd', '  padded  ', 1, 0, 'SetB', '');
  pre('Sync Solo', '', '', 1, 0, 'SetA', '');
  pre('Koto', '', '', 1, 0, 'SetA', '');
  pre('Riser FX', ' effect , x', '', 1, 0, 'SetA', '');
  pre('Caf\u00e9 "Keys"', 'Synth Keys', 'A &lt;quoted&gt; one', 1, 0, 'SetA', '', 'Name="SetB" x="1" ');
  pre('Stra\u00dfe Organ', 'ORGAN', '', 1, 0, 'SetB', '');
  pre('koto', 'Mallet', '', 1, 0, 'SetB', '');
  pre('KOTO', 'pluck', '', 1, 0, 'SetB', '');
  pre('Second Sampler', 'Lead', '', 1, 1, 'NotHere', 'SetA');
  pre('No Samples In Set', 'Pad', '', 1, 0, 'Hollow', '');
  pre('Not There', 'Pad', '', 0.5, 2, 'x', 'Missing &amp; Gone');
  pre('Nameless', '', '', 1, 0, 'SetA', '');
  const a1 = tone(9000, 2, 44100, 100, 30, 3), a2 = tone(12000, 1, 22050, 61, 0, 4), b1 = tone(8000, 1, 48000, 200, 40, 5);
  E.push([P + 'Equator/Samples/SetA/SetA.sfz', '<group> lovel=0 hivel=90\n<region> sample=a1.wav key=40 hikey=64\n<group> lovel=91\n<region> sample=a2.flac lokey=30 hikey=64 pitch_keycenter=52 loop_start=1000 loop_end=11999\n<region> sample=a1.wav lokey=65 hikey=100 pitch_keycenter=70 volume=2.5 tune=-12.5\n']);
  E.push([P + 'Equator/Samples/SetA/a1.wav', wavOf(a1, 'i16')], [P + 'Equator/Samples/SetA/a2.flac', flac(a2), 'store']);
  E.push([P + 'Equator/Samples/SetB/SETB.SFZ', '<region> sample=b1.aif\n']);
  E.push([P + 'Equator/Samples/SetB/b1.aif', aiffOf(b1, 16)]);
  E.push([P + 'Equator/Samples/Hollow/Hollow.sfz', '<region> sample=nowhere.wav\n<region> key=3\n']);
  const argb = (cs) => cs.map((c) => `<Colour argb="ff${c.toString(16).padStart(6, '0')}"/>`).join('') + '<Colour argb="12345"/><Colour xargb="80ABCDEF"/>';
  E.push([P + 'Colours/One.colours', `<Colours>${argb([0x0a0b0c]).slice(0, 27)}</Colours>`]);
  E.push([P + 'Colours/Four.colours', `<Colours>${argb([0x111111, 0x222222, 0x333333, 0x444444]).replace('<Colour xargb="80ABCDEF"/>', '')}</Colours>`]);
  const state = (idx, ctx) => `<SynthStringState index="0"><Param name="Other" val="1"/><Param name="SampIndex"\n   val="${idx}"/><Param name="SampContext" val="${ctx}"/></SynthStringState>`;
  const hit = (seed, rate = 44100) => wavOf(tone(3000 + 500 * seed, 1, rate, 40 + 9 * seed, 180, seed), 'i16');
  const R2 = P + 'Multisynth/Two By Two.multisynth.resources/';
  E.push([P + 'Multisynth/Two By Two.multisynth', `<MULTISYNTH>${state(' 3', 'Kit')}${state(1, 'User')}${state('1x', 'drumKIT')}${state('none', 'Kit')}</MULTISYNTH>`]);
  E.push([R2 + '001 HHC-61-127.wav', hit(1)], [R2 + '001 HHC-1-60.wav', hit(2)], [R2 + '003 ROLI Kick 01.wav', hit(3)], [R2 + '002 unused.wav', hit(4)]);
  const RL = P + 'Multisynth/Loose Kit.multisynth.resources/';
  E.push([P + 'Multisynth/Loose Kit.multisynth', '<MULTISYNTH/>']);
  E.push([RL + '000 Open HiHat 2.wav', hit(5)], [RL + '001 Tambourine Louder.wav', hit(6, 22050)], [RL + '002 Snare.v2.wav', hit(7)], [RL + 'deep/003 Loose Kit Clap-1-2-3.flac', flac(tone(4000, 1, 44100, 33, 120, 8))],
    [RL + '004 -1-64.wav', hit(9)], [RL + '05 short.wav', hit(10)], [RL + '006 NoExt.', hit(11)], [RL + '007 Open HiHat 2-90-127.WAV', hit(12)], [RL + '008 text.txt', 'no'], [RL + '009 808.wav', hit(13)]);
  const RS = P + 'Multisynth/Stem Kit.multisynth.resources/';
  E.push([P + 'Multisynth/Stem Kit.multisynth', '<MULTISYNTH/>']);
  for (let i = 0; i < 18; i++) E.push([`${RS}${String(i).padStart(3, '0')} ${['Kick', 'Sd', 'Rimshot', 'Clap', 'Closed', 'Hho', 'Tom 1', 'Conga', 'Cowbell', 'Shaker', 'Zap', 'Crash', 'Vox', 'Guitar', 'Piano', 'Stem Kit', '99', 'Extra'][i]}.wav`, hit(20 + i)]);
  E.push([P + 'Multisynth/Deaf Kit.multisynth', `<MULTISYNTH>${state(5, 'Kit')}</MULTISYNTH>`], [P + 'Multisynth/Deaf Kit.multisynth.resources/000 Kick.wav', hit(40)]);

  // rendered kits, in a folder of their own
  const K = 'Odd Kits/', renders = '{\n "NOISE  Spaced   Kit  4x4": {"folder": "Spaced", "pads": [' +
    '{"pad": 1, "part": "Kick 2", "file": "k.wav"}, {"pad": 17, "file": "k.wav"}, {"pad": 0, "file": "k.wav"}, {"pad": "3", "file": "sub/Snare Hit.wav"},' +
    '{"pad": true, "part": "", "file": "k.wav"}, {"pad": 16, "part": "Caf\\u00e9 \\ud83c\\udfb5 Bell\\n", "file": "K.WAV"}, {"pad": 5, "file": "gone.wav"}, {"pad": 4}, 7,' +
    '{"pad": 2.0e0, "file": "..\\\\Spaced\\\\sub\\\\Snare Hit.wav"}]},\n' +
    ' "10": {"pads": [{"pad": 2, "file": "ten.wav"}]},\n "Pack One / The / Kit": {"folder": "", "pads": [{"pad": 9, "part": "Open Hat", "file": "a.wav"}, {"pad": 10, "part": "Hat", "file": "a.wav"}]},\n' +
    ' "2": {"pads": [{"pad": 1, "file": "two.wav"}], "folder": "Two"},\n "Empty": {"pads": []}, "Nothing": 5, "Twice": {"pads": []},\n' +
    ' "Twice": {"folder": "Two", "pads": [{"pad": 8, "part": "Tom", "file": "two.wav"}]}\n}\n';
  E.push([K + 'RENDERS.JSON', renders], [K + 'Spaced/k.wav', hit(50)], [K + 'Spaced/sub/Snare Hit.wav', hit(51)], [K + '10/ten.wav', hit(52)],
    [K + 'Pack One / The / Kit/a.wav', hit(53)], [K + 'Two/two.wav', hit(54)]);

  // an .sfz full of traps
  E.push(['Edge/Edge.sfz', `// a comment with <region> sample=ghost.wav in it
/* a longer one
   <region> sample=ghost2.wav */ <control> default_path=Samples/ note_offset=0
<global> ampeg_release=1.5 volume=-6 tune=7 <master> lovel=10
<group> hikey=b3 loop_mode=loop_continuous
<region> sample=a one.wav lokey=c#2 pitch_keycenter=db3 loop_start=100 loop_end=1999 transpose=12
<region> SAMPLE=A ONE.WAV Key=60 loopmode=no_loop loopstart=10 loopend=500 offset=200 end=4999
<group> key=g4 transpose=-12 ampeg_release=
<region> sample=..\\Samples\\b.flac loop_mode=ONE_SHOT loop_start=5 loop_end=900 volume=1e1 tune= 0x10 lovel=1.5 hivel=abc
<region> sample=b.flac offset=1000 loop_start=2000 loop_end=7999
<region> sample=./b.flac offset=1000 loop_start=2000 loop_end=7999 key=62 volume=
<region> lokey=10
<region> sample=missing.wav
<curve> curve_index=1 v000=0 sample=curve.wav
<region> sample=c.aif end=-1 pitch_keycenter=x9 key=-3 lovel= hivel=+50.
<region> sample=c.aif end=2999 offset=10 loop_start=20 loop_end=3001 pitch_keycenter=127 transpose=.5e1
<region> sample=c.aif loop_start=20 loop_end=4000 key=A#-1 tune=-999 volume=99
<master> <region> sample=name=with=equals.wav key=1
<region> sample=d.wav key=0x3c lovel=101 offset=Infinity
<region> sample=d.wav key=12 hikey=c-1 end=1e2
<region>sample=d.wav<region> sample=d.wav end=99 key= 13 
`]);
  E.push(['Edge/Samples/a one.wav', wavOf(tone(6000, 2, 44100, 90, 0, 60), 'i24')], ['Edge/Samples/b.flac', flac(tone(9000, 2, 32000, 75, 0, 61)), 'fixed'],
    ['Edge/Samples/c.aif', aiffOf(tone(4000, 1, 48000, 50, 0, 62), 24)], ['Edge/Samples/d.wav', wavOf(tone(500, 1, 8000, 20, 0, 63), 'i8')]);

  // a sound of more zones than a slot holds, in three layers; and one whose only sample cannot be read
  let many = '';
  for (let i = 0; i < 600; i++) many += `<region> sample=m${i % 3}.wav key=${i % 128} lovel=${[0, 51, 101][i % 3]} hivel=${[50, 100, 127][i % 3]} offset=${i * 10} end=${20000 + i * 7}\n`;
  E.push(['Many/Many.sfz', many]);
  for (let k = 0; k < 3; k++) E.push([`Many/m${k}.wav`, wavOf(tone(30000, k === 1 ? 2 : 1, 44100, 80 + 30 * k, 0, 70 + k), 'i16'), k ? 'deflate' : 'plain']);
  E.push(['Deaf/Deaf.sfz', '<region> sample=noise.ogg\n'], ['Deaf/noise.ogg', Buffer.from('OggS, but not really')]);
  return zipOf(E, { comment: 'odd packs', stored });
}
// ---------------------------------------------------------------- a pack with synth sounds ----------------------
// Presets without samples, in the shape NOISE's packs have them (the names of the numbers are the format's; every
// value here is made up, and no preset of anybody's was looked at to choose one). A page leaves each out as "a synth
// sound (no samples)"; the native reader plays them as voices of the engine (glow_preset.c), which packtest checks on
// its own, and prints them as the page's lines so that everything a page answers is still compared.
function synthPreset(params, conns = [], { macros = [0, 0, 0, 0, 0], names = ['', '', '', '', ''], tags = '', desc = '', more = '' } = {}) {
  const base = {};
  for (const o of [1, 2, 3]) Object.assign(base, { [`OSC ${o}Enabled`]: 0, [`OSC ${o}Level`]: 1, [`OSC ${o}Waveform`]: 1, [`OSC ${o}Coarse`]: 0, [`OSC ${o}Fine`]: 0,
    [`OSC ${o}PulseWidth`]: 0.25, [`OSC ${o}Filter 1`]: 1, [`OSC ${o}Filter 2`]: 0, [`OSC ${o}FX`]: 0, [`OSC ${o}Reverb`]: 0, [`OSC ${o}Dry`]: 0 });
  Object.assign(base, { FMEnabled: 0, 'FM Configuration': 0, 'FM Depth A': 0, 'FM Depth B': 0, RingModEnabled: 0, NoiseEnabled: 0, NoiseLevel: 0.9,
    NoiseWaveform: 1, 'NoiseFilter 1': 1, 'Octave Shift': 0, 'Voice Mode': 0, PresetLevel: 0.66, 'Sampler 1Enabled': 0, 'Sampler 2Enabled': 0 });
  for (const f of [1, 2]) Object.assign(base, { [`Filter ${f}Enabled`]: f === 1 ? 1 : 0, [`Filter ${f}Type`]: 0, [`Filter ${f}CutOff`]: 1, [`Filter ${f}Resonance`]: 0.1 });
  for (const l of [1, 2]) Object.assign(base, { [`LFO ${l}Polarity`]: 1, [`LFO ${l}WaveShape`]: 3, [`LFO ${l}Level`]: 1, [`LFO ${l}Frequency`]: 0.1, [`LFO ${l}Fade`]: 0, [`LFO ${l}BPM Sync Enabled`]: 0 });
  for (const e of ['Amp Envelope', 'Envelope 2', 'Envelope 3', 'Envelope 4', 'Envelope 5']) Object.assign(base, { [e + 'RepeatType']: 0, [e + 'Attack']: 0.02, [e + 'Decay']: 0.3,
    [e + 'Sustain']: 0.8, [e + 'Release']: 0.2, [e + 'Level']: 1, [e + 'Decay Slope']: 0, [e + 'Release Slope']: 0, [e + 'BPM Sync Enabled']: 0 });
  Object.assign(base, { ReverbEnabled: 0, 'Reverb Wet': 0.3, ChorusEnabled: 0, 'Chorus Amount': 0.5, DelayEnabled: 0, LevelLeft: 0.3, LevelRight: 0.3,
    DistortionEnabled: 0, 'Distortion Drive': 0.5, 'Distortion Blend': 1 }, params);
  return `<?xml version="1.0" encoding="UTF-8"?>\n<EQUATOR_PRESET version="1.1" uuid="made-up" tags="${tags}" description="${desc}">\n` +
    Object.entries(base).map(([k, v]) => `  <PARAM id="${k}" value="${v}"/>\n`).join('') +
    '  <MODMATRIX>\n' + conns.map(([a, b, w]) => `    <CONNECTION source="${a}" dest="${b}" weight="${w}" mapping="0"/>\n`).join('') + '  </MODMATRIX>\n' +
    '  <MacroValues>' + macros.map((v, i) => `<Macro:${i} Value="${v}"/>`).join('') + '</MacroValues>\n' +
    '  <MacroDescriptions>' + names.map((v, i) => `<MacroDescripton:${i} Value="${v}"/>`).join('') + '</MacroDescriptions>\n' + more + '</EQUATOR_PRESET>\n';
}
function synthZip(stored = false) {
  const P = 'Synth Pack/', E = [], order = [];
  const AMP = [0, 1, 2].map((o) => ['Amp Envelope:0', `Oscillator Level:${o}`, 1]);
  const add = (name, text, file = name) => { order.push([name, file]); if (text != null) E.push([`${P}Equator/Presets/${file}.equatorpreset`, text]); };
  // a sine, wide open
  add('Glass Sine', synthPreset({ 'OSC 1Enabled': 1 }, AMP, { tags: 'Keys', desc: 'One oscillator.' }));
  // a saw an octave down through a low-pass that envelope 2 opens, pressure opens further and a macro opens; a hard
  // strike is louder; the lift lengthens the release
  add('Deep Saw', synthPreset({ 'OSC 1Enabled': 1, 'OSC 1Waveform': 4, 'Amp EnvelopeLevel': 0.5, 'Filter 1CutOff': 0.45, 'Filter 1Resonance': 0.3, 'Filter 1Type': 1,
    'Octave Shift': -1, 'Envelope 2Decay': 0.4, 'Envelope 2Sustain': 0.2 },
    [...AMP, ['Envelope 2:0', 'Filter 1 Cutoff:0', 0.3], ['Press 1:0', 'Filter 1 Cutoff:0', 0.25], ['Strike 1:0', 'Amp Envelope:4', 0.5], ['Macro:0', 'Filter 1 Cutoff:0', 0.2],
      ['Lift 1:0', 'Amp Envelope:3', 0.4]], { macros: [0.2, 0, 0, 0, 0], names: ['Bright', '', '', '', ''], tags: 'Bass, Dark' }));
  // a sampled sound among them (and one whose sampler is on although its oscillators are too: its samples are it)
  add('Keys', synthPreset({ 'Sampler 1Enabled': 1, 'OSC 1Enabled': 1 }, AMP, { tags: 'Keys', more: '  <Module_0><Instrument Type="Sampler" Name="Tone"/></Module_0>\n' }));
  // FM: oscillator 2, an octave up and itself unheard, moves oscillator 1, more with pressure; a vibrato the slide brings in
  add('Bell FM', synthPreset({ 'OSC 1Enabled': 1, 'OSC 2Enabled': 1, 'OSC 2Coarse': 0.25, 'OSC 2Filter 1': 0, FMEnabled: 1, 'FM Configuration': 1, 'FM Depth A': 0.05,
    'LFO 1Level': 0, 'LFO 1Frequency': 0.15 },
    [...AMP, ['Press 1:0', 'FM Depth A:0', 0.1], ['LFO 1:0', 'Oscillator Fine:0', 0.3], ['Slide 1:0', 'LFO 1:1', 1]], { tags: 'Pluck' }));
  // two detuned saws and a sine an octave under, chorus and reverb; its name is the sampled sound's but for a letter's case
  add('keys', synthPreset({ 'OSC 1Enabled': 1, 'OSC 2Enabled': 1, 'OSC 3Enabled': 1, 'OSC 1Waveform': 4, 'OSC 2Waveform': 4, 'OSC 2Fine': 0.5, 'OSC 3Coarse': -0.25,
    'OSC 3Level': 0.6, 'Amp EnvelopeAttack': 0.4, 'Amp EnvelopeRelease': 0.5, ReverbEnabled: 1, ChorusEnabled: 1, 'Filter 1CutOff': 0.7 }, AMP, { tags: 'Pad' }), 'keys pad');
  // noise alone
  add('Hiss', synthPreset({ NoiseEnabled: 1, NoiseWaveform: 0 }, [['Amp Envelope:0', 'Noise Level:0', 1]], { tags: 'effect' }));
  // nothing of it is heard: left out here as on a page
  add('Nothing', synthPreset({}, AMP));
  // a slow one: four seconds to come up
  add('Slow Swell', synthPreset({ 'OSC 1Enabled': 1, 'OSC 1Waveform': 3, 'Amp EnvelopeAttack': 0.9, 'Amp EnvelopeSustain': 1 }, AMP, { tags: 'Pad' }));
  // the first one's name again, and a preset that is no preset at all
  add('Glass Sine', synthPreset({ 'OSC 1Enabled': 1, 'OSC 1Waveform': 3 }, AMP, { tags: 'Lead' }), 'Glass Sine again');
  add('Torn', '<EQUATOR_PRESET tags="x"><PARAM id="OSC 1Enabled" value="1"/><PARAM id="OSC 1Level" value="oops"/><MODMATRIX><CONNECTION source="Amp Envelope:0" dest="Oscillator Level:0" weight="1"');
  E.push([P + 'Synth.manifest', `<?xml version="1.0" encoding="UTF-8"?>\n<SoundPack version="1" name="Synth Pack">\n` +
    order.map(([n, f]) => `  <Preset name="${n}" engine="Equator" path="Equator/Presets/${f}.equatorpreset"/>\n`).join('') + '</SoundPack>\n']);
  // the sampled sound's sample: middle C, two seconds, a plain sine at four tenths of full
  const fr = 44100, t = { data: new Int16Array(fr), rate: 22050, ch: 1, frames: fr };
  for (let i = 0; i < fr; i++) t.data[i] = Math.round(0.4 * 32767 * Math.sin(2 * Math.PI * 261.6256 * i / 22050));
  E.push([P + 'Equator/Samples/Tone/Tone.sfz', '<region> sample=tone.wav pitch_keycenter=60\n'], [P + 'Equator/Samples/Tone/tone.wav', wavOf(t, 'i16')]);
  return zipOf(E, { stored });
}

function hardZip() {                              // a zip written the hard ways
  const long = Buffer.alloc(300000);              // (far matches, long runs, bytes that do not pack)
  for (let i = 0; i < long.length; i++) long[i] = i < 100000 ? (Math.imul(i, 2654435761) >>> 24) : i < 200000 ? long[i - 32768 + (i % 7)] : (i >> 12) & 255;
  const r = (seed) => wavOf(tone(2500, 1, 44100, 30 + seed, 150, seed), 'i16');
  return zipOf([
    ['folder/', Buffer.alloc(0), 'store'],
    ['renders.json', '{"Hard Kit": {"pads": [{"pad": 1, "file": "kick.wav"}, {"pad": 2, "file": "SNARE.wav"}, {"pad": 3, "file": "hat.wav"}, {"pad": 4, "file": "tom.wav"}, {"pad": 5, "file": "broken.wav"}]}}', { how: 'fixed', 64: true }],
    ['Hard Kit\\kick.wav', r(1), { how: 'store', 64: true }],
    ['Hard Kit/snare.wav', r(2), { how: 'plain', 64: true, placeOnly: true }],
    ['Hard Kit/Snare.wav', r(3), 'fixed'],
    ['Hard Kit/hat.wav', r(4)],
    ['long.bin', long],
    ['long fixed.bin', long.subarray(0, 120000), 'fixed'],
    ['empty.txt', Buffer.alloc(0)],
    ['Hard Kit/hat.wav', r(5), { how: 'deflate', 64: true }],
    ['Hard Kit/tom.wav', r(6), { raw: zlib.deflateRawSync(r(6)).subarray(0, 600), usize: r(6).length }],
    ['Hard Kit/broken.wav', r(7), { raw: Buffer.from([0x06, 0x12, 0x34, 0x56, 0x78]), usize: 100 }],
    ['too long.bin', Buffer.alloc(50, 7), { raw: zlib.deflateRawSync(Buffer.alloc(80, 7)), usize: 50 }],
    ['too short.bin', Buffer.alloc(50, 7), { raw: zlib.deflateRawSync(Buffer.alloc(30, 7)), usize: 50 }],
  ], { zip64: true });
}

// ---------------------------------------------------------------- synth sounds wired in other ways --------------
// More made-up presets, one for each way of wiring that the reader of synth sounds has to know (packtest's `ways`):
// two filters one after the other or side by side, a filter that is switched off, an oscillator that is not heard
// itself, the ring, the noise's own filter, a pressure that starts late or holds an envelope up, a wobble that waits
// for a knob, a slide that counts from where the finger came down or from the key's lower edge, levels on other
// envelopes than the first, envelopes of other kinds, and more wired than the engine has routes for.
function waysZip() {
  const P = 'Synth Ways/', E = [], order = [];
  const AMP = [0, 1, 2].map((o) => ['Amp Envelope:0', `Oscillator Level:${o}`, 1]);
  const SAW = { 'OSC 1Enabled': 1, 'OSC 1Waveform': 4 };
  const add = (name, text) => { order.push(name); E.push([`${P}Equator/Presets/${name}.equatorpreset`, text]); };
  const curve = (tag, pts) => `  <${tag}>` + pts.map(([x, y]) => `<Point X="${x}" Y="${y}" Coefficient="0"/>`).join('') + `</${tag}>\n`;
  // one after the other: filter 1 is opened by envelope 2, filter 2 behind it never lets more through than it does
  add('Two Gates', synthPreset({ ...SAW, 'Filter Block Configuration': 0, 'Filter 1CutOff': 0.35, 'Filter 2Enabled': 1, 'Filter 2CutOff': 0.6, 'Envelope 2Sustain': 0 },
    [...AMP, ['Envelope 2:0', 'Filter 1 Cutoff:0', 0.5]], { tags: 'Bass' }));
  // one after the other: what is sent to filter 2 alone is not heard (here an oscillator an octave up)
  add('Side Door', synthPreset({ ...SAW, 'OSC 2Enabled': 1, 'OSC 2Coarse': 0.25, 'OSC 2Filter 1': 0, 'OSC 2Filter 2': 1, 'Filter 2Enabled': 1 }, AMP, { tags: 'Lead' }));
  // side by side: as much goes round the low-pass as through it, so there is no filter to speak of
  add('Side By Side', synthPreset({ ...SAW, 'Filter Block Configuration': 1, 'Filter 1CutOff': 0.4, 'OSC 1Filter 2': 0.9 }, AMP, { tags: 'Lead' }));
  // side by side: the second way is the louder one, and its filter is the sound's
  add('Other Way', synthPreset({ ...SAW, 'Filter Block Configuration': 1, 'Filter 1CutOff': 0.4, 'OSC 1Filter 1': 0.2, 'OSC 1Filter 2': 1, 'Filter 2Enabled': 1, 'Filter 2Type': 4,
    'Filter 2CutOff': 0.7, 'Input 1 to FX': 1, 'Input 2 to FX': 1 }, AMP, { tags: 'Lead' }));
  // a filter that is switched off passes the sound on
  add('Off Switch', synthPreset({ ...SAW, 'Filter 1Enabled': 0, 'Filter 1CutOff': 0.2 }, AMP, { tags: 'Lead' }));
  // the ring: two sines that are not heard themselves, a twelfth apart, make a tone an octave over the lower; a third sine sounds under it
  add('Ring Bell', synthPreset({ 'OSC 1Enabled': 1, 'OSC 2Enabled': 1, 'OSC 3Enabled': 1, 'OSC 1Filter 1': 0, 'OSC 2Filter 1': 0, 'OSC 2Coarse': 19 / 48, 'OSC 3Coarse': -0.25,
    RingModEnabled: 1, 'RingModFilter 1': 1 }, AMP, { tags: 'Bell' }));
  // noise alone through its own low-pass: that is the sound's filter
  add('Soft Hiss', synthPreset({ NoiseEnabled: 1, NoiseWaveform: 0, 'Noise FilterEnabled': 1, 'Noise FilterType': 0, 'Noise FilterCutOff': 0.65, 'Noise FilterResonance': 0, 'Filter 1Enabled': 0 },
    [['Amp Envelope:0', 'Noise Level:0', 1]], { tags: 'effect' }));
  // a saw with noise beside it, twice: the noise as it is, and behind a low-pass of its own that leaves little of it
  const BREATH = { ...SAW, NoiseEnabled: 1, NoiseWaveform: 0, NoiseLevel: 0.5 };
  add('Breath', synthPreset(BREATH, [...AMP, ['Amp Envelope:0', 'Noise Level:0', 1]], { tags: 'Lead' }));
  add('Dull Breath', synthPreset({ ...BREATH, 'Noise FilterEnabled': 1, 'Noise FilterType': 0, 'Noise FilterCutOff': 0.4 }, [...AMP, ['Amp Envelope:0', 'Noise Level:0', 1]], { tags: 'Lead' }));
  // pressure that does nothing over its first six tenths
  add('Late Press', synthPreset({ ...SAW, 'Filter 1CutOff': 0.4 }, [...AMP, ['Press 1:0', 'Filter 1 Cutoff:0', 0.4]],
    { tags: 'Lead', more: curve('PRESS0', [[0, 0], [0.6, 0], [1, 1]]) }));
  // pressure that holds envelope 2 up, and envelope 2 opens the filter
  add('Held Open', synthPreset({ ...SAW, 'Filter 1CutOff': 0.3, 'Envelope 2Sustain': 0 }, [...AMP, ['Envelope 2:0', 'Filter 1 Cutoff:0', 0.5], ['Press 1:0', 'Envelope 2:2', 1]], { tags: 'Lead' }));
  // a wobble of the filter that only goes upwards, and of which there is none until a knob brings it
  add('Wobble', synthPreset({ ...SAW, 'Filter 1CutOff': 0.4, 'LFO 1Polarity': 0, 'LFO 1Level': 0 }, [...AMP, ['LFO 1:0', 'Filter 1 Cutoff:0', 0.4], ['Macro:0', 'LFO 1:1', 1]],
    { tags: 'Lead', names: ['Wobble', '', '', '', ''] }));
  // the slide opens the filter: counted from where the finger came down (a preset that does not say), and from the key's lower edge
  add('Slide Rel', synthPreset({ ...SAW, 'Filter 1CutOff': 0.4 }, [...AMP, ['Slide 1:0', 'Filter 1 Cutoff:0', 0.3]], { tags: 'Lead' }));
  add('Slide Abs', synthPreset({ ...SAW, 'Filter 1CutOff': 0.4, 'Slide Absolute To Relative Mode Enabled': 0 }, [...AMP, ['Slide 1:0', 'Filter 1 Cutoff:0', 0.3]], { tags: 'Lead' }));
  // the level on an envelope that is not the first, a pluck (the first, which stays, is wired to nothing)
  add('Other Envelope', synthPreset({ ...SAW, 'Envelope 2Sustain': 0 }, [['Envelope 2:0', 'Oscillator Level:0', 1]], { tags: 'Pluck' }));
  // a pluck that pressure holds up: the pressure is on where the level's envelope stays
  add('Hold Me', synthPreset({ ...SAW, 'Amp EnvelopeSustain': 0 }, [...AMP, ['Press 1:0', 'Amp Envelope:2', 1]], { tags: 'Pluck' }));
  // two layers: a sine that stays and, an octave up, one that is a pluck of envelope 3's
  add('Two Layers', synthPreset({ 'OSC 1Enabled': 1, 'OSC 2Enabled': 1, 'OSC 2Coarse': 0.25, 'Amp EnvelopeSustain': 1, 'Envelope 3Decay': 0.2, 'Envelope 3Sustain': 0 },
    [['Amp Envelope:0', 'Oscillator Level:0', 1], ['Envelope 3:0', 'Oscillator Level:1', 1]], { tags: 'Keys' }));
  // a level that no envelope moves: there while the key is down, and gone with it
  add('Gate', synthPreset({ ...SAW }, [], { tags: 'Lead' }));
  // an envelope that plays its course once whatever the key does, and one that goes round while the key is down
  add('Once', synthPreset({ ...SAW, 'Amp EnvelopeRepeatType': 1 }, AMP, { tags: 'Pluck' }));
  add('Round', synthPreset({ ...SAW, 'Amp EnvelopeRepeatType': 2 }, AMP, { tags: 'Lead' }));
  // two envelopes on one level add up, and the level is never more than all of it
  add('Full', synthPreset({ ...SAW, 'Envelope 2Sustain': 0 }, [...AMP, ['Envelope 2:0', 'Oscillator Level:0', 1]], { tags: 'Lead' }));
  // the same pluck under a pressure that does nothing over its first seven tenths: half a press does not hold it
  add('Late Hold', synthPreset({ ...SAW, 'Amp EnvelopeSustain': 0 }, [...AMP, ['Press 1:0', 'Amp Envelope:2', 1]],
    { tags: 'Pluck', more: curve('PRESS0', [[0, 0], [0.7, 0], [1, 1]]) }));
  // a pluck, and an envelope that goes round on its level and on the filter, of which there is none until a knob brings it
  add('Knob Loop', synthPreset({ ...SAW, 'Amp EnvelopeSustain': 0, 'Filter 1CutOff': 0.4, 'Envelope 4RepeatType': 2, 'Envelope 4Level': 0 },
    [...AMP, ['Envelope 4:0', 'Oscillator Level:0', 1], ['Envelope 4:0', 'Filter 1 Cutoff:0', 0.3], ['Macro:0', 'Envelope 4:4', 0.8]], { tags: 'Pluck', names: ['Loop', '', '', '', ''] }));
  // more wired than the engine has routes for: the pressure and the slide two things each, three knobs two or three each, the strike, the lift
  add('Busy Hands', synthPreset({ ...SAW, 'Filter 1CutOff': 0.4, 'Amp EnvelopeSustain': 0.3 },
    [...AMP, ['Press 1:0', 'Filter 1 Cutoff:0', 0.3], ['Press 1:0', 'Amp Envelope:2', 0.6], ['Slide 1:0', 'Filter 1 Resonance:0', 0.5], ['Slide 1:0', 'Oscillator Fine:0', 0.5],
      ['Macro:0', 'Filter 1 Cutoff:0', 0.5], ['Macro:0', 'Filter 1 Resonance:0', 0.8], ['Macro:1', 'Oscillator Coarse:0', 0.5], ['Macro:1', 'Amp Envelope:1', 0.5],
      ['Macro:2', 'Amp Envelope:0', 0.5], ['Macro:2', 'Amp Envelope:3', 0.5], ['Strike 1:0', 'Amp Envelope:4', 0.5], ['Lift 1:0', 'Amp Envelope:3', 0.4]],
    { tags: 'Lead', names: ['Open', 'Up', 'Slow', '', ''] }));
  // the key on the filter by a curve that scales: it scales what the knob adds (here to half), and alone it adds itself
  const HALF = '  <KEYTRACKING mode="1"><NODE pitch="0" amount="0.5"/><NODE pitch="1" amount="0.5"/></KEYTRACKING>\n';
  add('Key Scale', synthPreset({ ...SAW, 'Filter 1CutOff': 0.2 }, [...AMP, ['Macro:0', 'Filter 1 Cutoff:0', 0.6], ['Keytracking 1:0', 'Filter 1 Cutoff:0', 1]],
    { tags: 'Lead', macros: [0.5, 0, 0, 0, 0], names: ['Open', '', '', '', ''], more: HALF }));
  add('Key Alone', synthPreset({ ...SAW, 'Filter 1CutOff': 0.2 }, [...AMP, ['Keytracking 1:0', 'Filter 1 Cutoff:0', 1]], { tags: 'Lead', more: HALF }));
  // a slide that makes the sound louder, by curves of three kinds: the same either way, upwards only, downwards only
  const LOUDER = [{ ...SAW, 'Amp EnvelopeSustain': 1, 'Amp EnvelopeLevel': 0.4 }, [...AMP, ['Slide 1:0', 'Amp Envelope:4', 0.6]]];
  add('Either Way', synthPreset(...LOUDER, { tags: 'Lead', more: curve('RISEY0', [[-1, 1], [0, 0], [1, 1]]) }));
  add('One Way', synthPreset(...LOUDER, { tags: 'Lead', more: curve('RISEY0', [[-1, 0], [0, 0], [1, 1]]) }));
  add('Down Way', synthPreset(...LOUDER, { tags: 'Lead', more: curve('RISEY0', [[-1, 1], [0, 0], [1, 0]]) }));
  // two saws a few cents apart and a triangle two octaves under them, all as loud: the pair is one voice and its partner, the triangle the other
  add('Thick Low', synthPreset({ ...SAW, 'OSC 2Enabled': 1, 'OSC 2Waveform': 4, 'OSC 2Fine': 0.4, 'OSC 3Enabled': 1, 'OSC 3Waveform': 3, 'OSC 3Coarse': -0.5 }, AMP, { tags: 'Bass' }));
  // a sine, and quieter each but a pair, two saws an octave over it
  add('High Pair', synthPreset({ 'OSC 1Enabled': 1, 'OSC 2Enabled': 1, 'OSC 2Waveform': 4, 'OSC 2Level': 0.7, 'OSC 2Coarse': 0.25, 'OSC 3Enabled': 1, 'OSC 3Waveform': 4,
    'OSC 3Level': 0.7, 'OSC 3Coarse': 0.25, 'OSC 3Fine': 0.5 }, AMP, { tags: 'Lead' }));
  // a little FM on a quieter oscillator beside a louder one that has none: the louder one is not given up for it
  add('Faint Bell', synthPreset({ 'OSC 1Enabled': 1, 'OSC 1Level': 0.8, 'OSC 2Enabled': 1, 'OSC 2Coarse': 0.25, 'OSC 2Filter 1': 0, 'OSC 3Enabled': 1, 'OSC 3Waveform': 4,
    FMEnabled: 1, 'FM Configuration': 1, 'FM Depth A': 0.01 }, AMP, { tags: 'Keys' }));
  // a sine set nearly three octaves over the key: it plays there
  add('High Up', synthPreset({ 'OSC 1Enabled': 1, 'OSC 1Coarse': 34 / 48 }, AMP, { tags: 'Lead' }));
  // pressure makes the release long (and the attack, which no finger has pressed on when a note starts)
  add('Press On', synthPreset({ ...SAW, 'Amp EnvelopeSustain': 1, 'Amp EnvelopeRelease': 0.1 },
    [...AMP, ['Press 1:0', 'Amp Envelope:3', 0.5], ['Press 1:0', 'Amp Envelope:0', 0.5]], { tags: 'Lead' }));
  // envelopes that are bent: the level's steep first, as steep as there is, and the filter's half as much
  add('Bent Down', synthPreset({ ...SAW, 'Filter 1CutOff': 0.3, 'Amp EnvelopeSustain': 0, 'Amp EnvelopeDecay Slope': -1, 'Envelope 2Sustain': 0, 'Envelope 2Decay Slope': -0.5 },
    [...AMP, ['Envelope 2:0', 'Filter 1 Cutoff:0', 0.5]], { tags: 'Pluck' }));
  // a release that is nothing until the finger's lift makes it one
  add('Lift Off', synthPreset({ ...SAW, 'Amp EnvelopeSustain': 1, 'Amp EnvelopeRelease': 0 }, [...AMP, ['Lift 1:0', 'Amp Envelope:3', 0.6]], { tags: 'Lead' }));
  // envelope 2 takes the pitch down an octave in a straight line over a second
  add('Pitch Drop', synthPreset({ ...SAW, 'Amp EnvelopeSustain': 1, 'Envelope 2Decay': Math.sqrt(1 / 5), 'Envelope 2Sustain': 0 },
    [...AMP, ['Envelope 2:0', 'Oscillator Coarse:0', 0.25]], { tags: 'Lead' }));
  // the original's first filters are one four-pole ladder: heard after its fourth pole (low), after its second (high);
  // and the same saw with no filter, to hear what each takes away
  const STILL = { ...SAW, 'Amp EnvelopeSustain': 1 };
  add('Ladder Low', synthPreset({ ...STILL, 'Filter 1Type': 1, 'Filter 1CutOff': 0.5, 'Filter 1Resonance': 0.6 }, AMP, { tags: 'Bass' }));
  add('Ladder High', synthPreset({ ...STILL, 'Filter 1Type': 4, 'Filter 1CutOff': 0.42, 'Filter 1Resonance': 0.3 }, AMP, { tags: 'Lead' }));
  add('No Ladder', synthPreset({ ...STILL, 'Filter 1Enabled': 0 }, AMP, { tags: 'Lead' }));
  // an envelope in time with the tempo: its attack and fall on note lengths (0.3: a sixth of a beat; 0.5: two thirds),
  // and the same envelope with those times given in seconds (at 120 BPM: 1/12 s and 1/3 s)
  const TIMED = { ...SAW, 'Filter 1Enabled': 0, 'Amp EnvelopeSustain': 0.3, 'Amp EnvelopeRelease': 0.3 };
  add('In Time', synthPreset({ ...TIMED, 'Amp EnvelopeBPM Sync Enabled': 1, 'Amp EnvelopeAttack': 0.3, 'Amp EnvelopeDecay': 0.5 }, AMP, { tags: 'Lead' }));
  add('Free Time', synthPreset({ ...TIMED, 'Amp EnvelopeAttack': Math.sqrt(1 / 60), 'Amp EnvelopeDecay': Math.sqrt(1 / 15) }, AMP, { tags: 'Lead' }));
  // its own effects: a short blip through filter 1 (switched off) into the delay (0.5 s, feedback 0.5) or the reverb, and
  // a held sine into the chorus; a blip that goes out by the Reverb way alone, its delay heard all the same (the effects
  // follow the sum of the ways); the delay in time with the tempo
  const BLIP = { ...SAW, 'Filter 1Enabled': 0, 'Amp EnvelopeSustain': 0, 'Amp EnvelopeDecay': 0.05, 'Amp EnvelopeRelease': 0, 'OSC 1Filter 1': 1, 'OSC 1Dry': 0,
    'Input 1 to FX': 1, 'Output gain to FX': 1, 'Output gain to Dry': 1, 'Input 1 to Output': 1 };
  add('Own Echo', synthPreset({ ...BLIP, DelayEnabled: 1, DelayBPMSyncEnabled: 0, DelayLeft: 0.25, DelayRight: 0.25, FeedbackLeft: 0.5, FeedbackRight: 0.5, LevelLeft: 1, LevelRight: 1 }, AMP, { tags: 'Lead' }));
  add('Own Room', synthPreset({ ...BLIP, 'Input 1 to Reverb': 1, 'Output gain to Reverb': 1, ReverbEnabled: 1, 'Reverb Size': 0.8, 'Reverb Damping': 0.3, 'Reverb Wet': 1, 'Reverb Pre Delay': 0.5 }, AMP, { tags: 'Lead' }));
  add('Own Chorus', synthPreset({ 'OSC 1Enabled': 1, 'Amp EnvelopeSustain': 1, 'Filter 1Enabled': 0, ChorusEnabled: 1, 'Chorus Amount': 1, 'Chorus Depth': 1, 'Chorus Speed': 0.5, 'Chorus Width': 1,
    'Input 1 to FX': 1, 'Output gain to FX': 1 }, AMP, { tags: 'Pad' }));
  add('Echo Unsent', synthPreset({ ...BLIP, 'Input 1 to FX': 0, 'Input 1 to Reverb': 1, DelayEnabled: 1, LevelLeft: 1, LevelRight: 1 }, AMP, { tags: 'Lead' }));
  // the state-variable filters: their resonance by their own law (Q = 0.5 2^(2.125 (r - 0.1)); 24 dB: two of
  // 0.726 2^(0.9 (r - 0.1)))
  add('SV Low', synthPreset({ ...STILL, 'Filter 1Type': 7, 'Filter 1CutOff': 0.5, 'Filter 1Resonance': 0.5 }, AMP, { tags: 'Lead' }));
  add('SV Low 24', synthPreset({ ...STILL, 'Filter 1Type': 10, 'Filter 1CutOff': 0.5, 'Filter 1Resonance': 0.5 }, AMP, { tags: 'Lead' }));
  add('Echo In Time', synthPreset({ ...BLIP, DelayEnabled: 1, DelayBPMSyncEnabled: 1, DelayLeft: 0.5, DelayRight: 0.7, FeedbackLeft: 0.3, FeedbackRight: 0.3, LevelLeft: 1, LevelRight: 1 }, AMP, { tags: 'Lead' }));
  // the two sides linked (both the right's); synced steps that fall half way (to the even one: 3/2 and 6 beats); a room
  // at half wet (heard as a quarter)
  add('Echo Linked', synthPreset({ ...BLIP, DelayEnabled: 1, LRLinkEnabled: 1, DelayLeft: 0.3, DelayRight: 0.5, FeedbackLeft: 0, FeedbackRight: 0.25, LevelLeft: 1, LevelRight: 0.5 }, AMP, { tags: 'Lead' }));
  add('Echo Steps', synthPreset({ ...BLIP, DelayEnabled: 1, DelayBPMSyncEnabled: 1, DelayLeft: 0.625, DelayRight: 0.875, LevelLeft: 1, LevelRight: 1 }, AMP, { tags: 'Lead' }));
  add('Half Room', synthPreset({ ...BLIP, 'Input 1 to Reverb': 1, 'Output gain to Reverb': 1, ReverbEnabled: 1, 'Reverb Size': 0.8, 'Reverb Damping': 0.3, 'Reverb Wet': 0.5, 'Reverb Pre Delay': 0.5 }, AMP, { tags: 'Lead' }));
  // a chorus that does not move (depth 0): the dry gives way to 0.3, the wet one copy 14 ms in
  add('Still Chorus', synthPreset({ 'OSC 1Enabled': 1, 'Amp EnvelopeSustain': 1, 'Filter 1Enabled': 0, ChorusEnabled: 1, 'Chorus Amount': 1, 'Chorus Depth': 0, 'Chorus Speed': 0, 'Chorus Width': 0,
    'Input 1 to FX': 1, 'Output gain to FX': 1 }, AMP, { tags: 'Pad' }));
  E.push([P + 'Ways.manifest', `<?xml version="1.0" encoding="UTF-8"?>\n<SoundPack version="1" name="Synth Ways">\n` +
    order.map((n) => `  <Preset name="${n}" engine="Equator" path="Equator/Presets/${n}.equatorpreset"/>\n`).join('') + '</SoundPack>\n']);
  return zipOf(E);
}

// ---------------------------------------------------------------- packs that list their sets by id --------------
// What tools/openpacks makes, small: two packs in one zip that share their sample sets, found by the ids their presets
// ask for (glowsets.txt) and not by name. Its presets are one of each kind there is: sounds that are nothing but
// samples (one source, two of which the louder is played, tuned by whole octaves), sounds for the Equator2 engine,
// one whose set is nowhere, one with every source off; and an Equator preset whose set has another name than it says.
// Its texts lie open in it (stored), for packtest's damage. packtest's `sets` takes the sets out whole, `tables` the
// wavetables.
function openPacksZip() {
  const E = [], A = 'First Pack/', B = 'Second Pack/', IN2 = 'Equator2/Samples/', IN1 = 'Equator/Samples/';
  const ONE = '0123456789abcdef0123456789abcdef', TWO = 'fedcba98765432100123456789abcdef', OLD = '00000000000000000000000000000abc';
  const dashed = (id) => id.replace(/^(.{8})(.{4})(.{4})(.{4})/, '$1-$2-$3-$4-').toUpperCase();
  const v2 = (sources, tags = 'Keys') => `<?xml version="1.0" encoding="UTF-8"?>\n<EQUATOR_PRESET version="2.1.0" tags="${tags}" description="Made up.">\n  <PARAMS>\n` +
    sources.map((o, i) => (o ? Object.entries({ Enabled: 1, Type: 1, Level: 0.5, Coarse: 0, ...o }).filter(([k]) => /^[A-Z]/.test(k)).map(([k, v]) => `    <PARAM id="Source ${i + 1} ${k}" value="${v}"/>\n`).join('') : '')).join('') +
    '  </PARAMS>\n  <SAMPLER>\n' + sources.map((o, i) => (o && o.uuid ? `    <MODULE${i}>\n      <INSTRUMENT ${o.name == null ? '' : `name="${o.name}" `}uuid="${o.uuid}"/>\n    </MODULE${i}>\n` : `    <MODULE${i}/>\n`)).join('') + '  </SAMPLER>\n</EQUATOR_PRESET>\n';
  const first = {
    Plain: v2([{ uuid: dashed(ONE), name: 'another name', Coarse: 0.25 }]),
    'Two Of A Kind': v2([{ uuid: ONE, name: 'Set One', Level: 0.4 }, null, { uuid: TWO, name: 'Set Two', Level: 0.6, Coarse: -0.2406 }], 'Pad'),
    'Just An Octave': v2([null, { uuid: TWO, name: 'Set Two', Coarse: 0.2601, Fine: -0.7 }], 'Bass'),
    'Far Up': v2([{ uuid: ONE, name: 'Set One', Coarse: 1, Fine: 0.31 }]),
    'Far Down': v2([{ uuid: ONE, name: 'Set One', Coarse: -1 }]),
    Grain: v2([{ uuid: ONE, name: 'Set One', Type: 3 }]),
    'Wave And Sample': v2([{ uuid: ONE, name: 'Set One' }, { Type: 0 }]),
    Gone: v2([{ uuid: ONE, name: 'Set One' }, { uuid: '99999999999999999999999999999999', name: 'Nobody&apos;s Set' }]),
    Unsaid: v2([{ uuid: '123', name: null }]),
    Off: v2([{ uuid: ONE, name: 'Set One', Enabled: 0 }]),
  };
  const v1 = (set, uuid, coarse) => `<?xml version="1.0" encoding="UTF-8"?>\n<EQUATOR_PRESET name="x" tags="Mallet" description="">\n  <PARAM id="Sampler 1Enabled" value="1"/>\n  <PARAM id="Sampler 1Coarse" value="${coarse}"/>\n` +
    `  <Module_0><Instrument UUID="${uuid}" Name="${set}" Type="Sampler"/></Module_0>\n</EQUATOR_PRESET>\n`;
  const second = { 'By Its Id': v1('A Name It Lost', dashed(OLD), 0.25), 'By Its Name': v1('Old Set', 'none', 0), 'From Next Door': v2([{ uuid: ONE, name: 'Set One' }]) };
  const manifest = (name, list) => `<?xml version="1.0" encoding="UTF-8"?>\n<SoundPack version="1" name="${name}">\n` + list.map((l) => l + '\n').join('') + '</SoundPack>\n';
  const line = (n, two) => `  <Preset name="${n}" engine="Equator${two ? '2' : ''}" path="Equator${two ? '2' : ''}/Presets/${n}.equatorpreset"/>`;
  E.push(['glowsets.txt', `${ONE} ${A}${IN2}Set One/Set One.sfz\n${TWO} ${B}${IN2}Set Two/Set Two.sfz\r\n${ONE} ${B}${IN2}Set Two/Set Two.sfz\n${TWO.toUpperCase()} x.sfz\n` +
    `77777777777777777777777777777777 not/here.sfz\n${OLD} ${B}${IN1}Old Set/Old Set.sfz\nnot a line of it\n${ONE}\n`]);
  E.push([A + 'First Pack.manifest', manifest('First Pack', Object.keys(first).map((n) => line(n, true)))]);
  for (const [n, t] of Object.entries(first)) E.push([`${A}Equator2/Presets/${n}.equatorpreset`, t]);
  E.push([B + 'Second Pack.manifest', manifest('Second Pack', Object.keys(second).map((n) => line(n, n === 'From Next Door')))]);
  for (const [n, t] of Object.entries(second)) E.push([`${B}Equator${n === 'From Next Door' ? '2' : ''}/Presets/${n}.equatorpreset`, t]);
  // set one: three samples that take turns on one key, a loop, two layers, a place in the stereo, a rate each; the
  // same sound twice, as FLAC and as a WAV (`sets` holds what it decodes against the WAV's own bytes)
  const hall = tone(9000, 2, 48000, 100, 0, 21), dry = [1, 2, 3].map((k) => tone(3000 + 100 * k, 1, 44100, 50 + k, 30, 30 + k)), soft = tone(5000, 1, 96000, 77, 0, 25);
  E.push([`${A}${IN2}Set One/Set One.sfz`, '<group> lokey=0 hikey=47 pitch_keycenter=36 seq_length=3 loop_mode=one_shot ampeg_release=0.5\n' +
    [1, 2, 3].map((k) => `<region> sample=turn${k}.flac seq_position=${k}\n`).join('') +
    '<group> lokey=48 hikey=127 loop_mode=loop_continuous ampeg_release=2\n<region> sample=hall.flac pitch_keycenter=72 transpose=12 lovel=64 hivel=127 loop_start=1000 loop_end=8999 tune=-7 volume=-3.5 pan=-20\n' +
    '<region> sample=soft.flac pitch_keycenter=c4 lovel=0 hivel=63 offset=100 end=3999 loop_start=200 loop_end=3000\n<region> sample=lost.flac key=60\n<region> sample=hall.wav key=127 lovel=1 hivel=1\n']);
  dry.forEach((t, k) => E.push([`${A}${IN2}Set One/turn${k + 1}.flac`, flac(t)], [`${A}${IN2}Set One/turn${k + 1}.wav`, wavOf(t, 'i16')]));
  E.push([`${A}${IN2}Set One/hall.flac`, flac(hall)], [`${A}${IN2}Set One/hall.wav`, wavOf(hall, 'i16')], [`${A}${IN2}Set One/soft.flac`, flac(soft)], [`${A}${IN2}Set One/soft.wav`, wavOf(soft, 'i16')]);
  E.push([`${B}${IN2}Set Two/Set Two.sfz`, '<region> sample=low.flac pitch_keycenter=48 loop_start=0 loop_end=3999\n'], [`${B}${IN2}Set Two/low.flac`, flac(tone(4000, 1, 44100, 80, 0, 26))]);
  // two wavetables, one of them as FLAC and as a WAV, and what is none: a stereo file, one that is no whole number of
  // waves, a line whose file is not there (packtest's `tables`)
  const WT = `${A}Equator2/Wavetables/`, id = (c) => c.repeat(32), five = tone(5 * 2048, 1, 44100, 128, 0, 41);
  E.push(['glowtables.txt', `${id('a')} ${WT}Five.flac\n${id('b')} ${WT}one wave.WAV\r\n${id('c')} ${WT}Two Sides.flac\n${id('d')} ${WT}Not Whole.wav\n${id('e')} ${WT}lost.flac\n${id('a')} ${WT}One Wave.wav\n${id('f')} ${A}First Pack.manifest\n`]);
  E.push([`${WT}Five.flac`, flac(five)], [`${WT}Five.wav`, wavOf(five, 'i16')], [`${WT}One Wave.wav`, wavOf(tone(2048, 1, 44100, 2048, 0, 42), 'i16')],
    [`${WT}Two Sides.flac`, flac(tone(4096, 2, 44100, 128, 0, 43))], [`${WT}Not Whole.wav`, wavOf(tone(4097, 1, 44100, 128, 0, 44), 'i16')]);
  E.push([`${B}${IN1}Old Set/Old Set.sfz`, '<region> sample=old.wav pitch_keycenter=60\n'], [`${B}${IN1}Old Set/old.wav`, wavOf(tone(6000, 1, 44100, 90, 30, 27), 'i16')]);
  return zipOf(E, { stored: true });
}

// ---------------------------------------------------------------- what the pages' code answers ------------------
async function zipLines(name, src, shares = [0.9, 0.7, 0.45, 0.3, 0.12], every = 1) {
  lines.push(`> zip ${q(name)}`);
  let zip;
  try { zip = await openZip(src, nodeInflate); } catch (e) { lines.push(`no ${q(e.message)}`); return; }
  lines.push(`entries ${zip.names.length}`);
  for (const n of zip.names) {
    let b = null;
    try { b = await zip.bytes(n); } catch (e) { /* an entry that does not unpack */ }
    lines.push(`entry ${q(n)} ${b ? b.length + ' ' + hash(b) : 'bad'}`);
  }
  let packs;
  try { packs = await scanZip(zip, name.replace(/\.zip$/i, '')); } catch (e) { if (process.env.WHY) console.log(name, e); lines.push('scan fails'); return; }
  lines.push(`packs ${packs.length}`);
  for (const p of packs) {
    lines.push(`pack ${q(p.id)} ${q(p.name)} ${p.kind} ${p.sounds.length} ${p.skipped.length}`);
    tally.packs++;
    for (const k of p.skipped) count(tally.skipped, k.why.startsWith('its samples (') ? 'its samples are not in this pack' : k.why);
    for (const s of p.sounds) {
      tally.sounds++; tally.kits += s.kind === 'kit'; tally.zones += s.zones.length;
      lines.push(`sound ${q(s.id)} ${q(s.pack)} ${q(s.name)} ${s.kind === 'kit' ? 1 : 0} ${s.cat} ${hex6(s.col[0])} ${hex6(s.col[1])} ${q(s.tags)} ${q(s.desc)} ${opt(s.release)} ${s.zones.length}`);
      for (const z of s.zones) lines.push(`zone ${q(z.f)} ${num(z.lokey)} ${num(z.hikey)} ${num(z.root)} ${num(z.lovel)} ${num(z.hivel)} ${num(z.tune)} ${num(z.vol)} ${num(z.off || 0)} ` +
        `${opt(z.end)} ${opt(z.ls)} ${opt(z.le)} ${z.pad == null ? '-' : z.pad} ${z.pcol == null ? '-' : hex6(z.pcol)} ${q(z.name || '')}`);
    }
    for (const k of p.skipped) lines.push(`skip ${q(k.name)} ${q(k.why)}`);
  }
  // each sound made ready, as library.js prepare makes it: at the page's budget, and at smaller ones that make it give
  // way (to mono, to its firm layer, to shortened notes, and at last not at all)
  for (let pi = 0; pi < packs.length; pi++) {
    const p = packs[pi], meta = {};
    for (const n of packFiles(p)) { let a = null; try { a = audioInfo((await zip.bytes(n)).subarray(0, 65536)); } catch (e) { /* (it fails again below) */ } if (a) meta[n] = [a.rate, a.frames, a.ch]; }
    for (let si = 0; si < p.sounds.length; si++) {
      const s = p.sounds[si], full = slotPlan(s.zones, meta, BUDGET).bytes;
      if (tally.seen++ % every) continue;
      const budgets = [BUDGET, ...shares.map((k) => Math.round(full * k))];
      for (const budget of budgets) await prepareLines(zip, pi, si, s, meta, budget);
    }
  }
}
async function prepareLines(zip, pi, si, s, meta, budget) {
  lines.push(`> prepare ${pi} ${si} ${budget}`);
  const plan = slotPlan(s.zones, meta, budget), zones = plan.zones, mono = plan.mono;
  lines.push(`plan ${zones.length} ${+mono} ${+plan.firm} ${num(plan.cap)} ${num(plan.bytes)} ${+plan.fits}`);
  const whole = budget === BUDGET;                // (the counts are of the page's own budget)
  if (whole) tally.asked++;
  if (!plan.fits) { lines.push('fails'); if (whole) tally.large++; return; }
  const samples = [], at = new Map(), byFile = new Map();
  for (const z of zones) {
    const k = zoneKey(z);
    if (at.has(k)) continue;
    at.set(k, samples.length); samples.push(null);
    if (!byFile.has(z.f)) byFile.set(z.f, []);
    byFile.get(z.f).push(z);
  }
  try {
    for (const [f, zs] of byFile) {
      const ab = decode(await zip.bytes(f));
      for (const z of zs) samples[at.get(zoneKey(z))] = cut(ab, z, mono);
    }
  } catch (e) { lines.push('fails'); if (whole) tally.unread++; return; }
  const bytes = samples.reduce((n, m) => n + m.data.byteLength, 0), kit = s.kind === 'kit';
  if (whole) { tally.made++; tally.mono += !!mono; tally.firm += !!plan.firm; tally.short += !!plan.cap; tally.bytes += bytes; tally.most = Math.max(tally.most, bytes); }
  let lu = -200;
  if (kit) for (const z of zones) lu = Math.max(lu, momentaryMax(samples[at.get(zoneKey(z))]) + (z.vol || 0));
  else {
    const firm = zones.filter((z) => z.lovel <= 100 && z.hivel >= 100), pool = firm.length ? firm : zones;
    const mid = pool.reduce((b, z) => (Math.abs(z.root - 60) < Math.abs(b.root - 60) ? z : b), pool[0]);
    lu = momentaryMax(samples[at.get(zoneKey(mid))]) + (mid.vol || 0);
  }
  const gain = Math.min(8, Math.pow(10, ((kit ? -12 : -11) - lu) / 20));
  const rec = packSound(kit ? kitSound(s, gain) : melodicSound(s, gain));
  rec.fill(0, 136, 140);                          // (the gain: said apart, below)
  lines.push(`made ${zones.length} ${samples.length} ${bytes}`, `~ lufs ${lu}`, `~ gain ${gain}`, `record ${hex(rec)}`, `zones ${hex(packZones(zones, (z) => at.get(zoneKey(z))))}`);
  samples.forEach((m, i) => lines.push(`pcm ${i} ${m.frames} ${m.rate} ${m.ls} ${m.le} ${m.ch} ${hash(bytesOf(m.data))}`));
}
function audioLines(name, buf) {
  fs.writeFileSync(path.join(dir, name), buf);
  lines.push(`> audio ${q(name)}`);
  const a = audioInfo(new Uint8Array(buf.buffer, buf.byteOffset, Math.min(buf.length, 65536)));
  lines.push(a ? `info ${a.rate} ${a.frames} ${a.ch} ${a.bits}` : 'info none');
  let ab;
  try { ab = decode(buf); } catch (e) { lines.push('fails'); return; }
  const x = new Float32Array(ab.length * ab.numberOfChannels);
  for (let c = 0; c < ab.numberOfChannels; c++) { const d = ab.getChannelData(c); for (let i = 0; i < ab.length; i++) x[i * ab.numberOfChannels + c] = d[i]; }
  lines.push(`audio ${ab.sampleRate} ${ab.numberOfChannels} ${ab.length} ${hash(bytesOf(x))}`);
}

// a CAF of 16-bit whole numbers, Apple's own kind of file: neither the pages' code nor GlowCore decodes it, so the sound
// is not made here, and in the apps it is the one that goes through iOS's decoders (KitTests/LibraryTests.swift)
function cafOf(a) {
  const n = a.frames * a.ch, b = Buffer.alloc(8 + 12 + 32 + 12 + 4 + n * 2);
  let o = 0;
  b.write('caff', o); o += 4; b.writeUInt16BE(1, o); o += 2; b.writeUInt16BE(0, o); o += 2;
  b.write('desc', o); o += 4; b.writeBigInt64BE(32n, o); o += 8;
  b.writeDoubleBE(a.rate, o); o += 8; b.write('lpcm', o); o += 4; b.writeUInt32BE(0, o); o += 4;   // (flags 0: big-endian whole numbers)
  b.writeUInt32BE(a.ch * 2, o); o += 4; b.writeUInt32BE(1, o); o += 4; b.writeUInt32BE(a.ch, o); o += 4; b.writeUInt32BE(16, o); o += 4;
  b.write('data', o); o += 4; b.writeBigInt64BE(BigInt(4 + n * 2), o); o += 8; b.writeUInt32BE(0, o); o += 4;
  for (let i = 0; i < n; i++, o += 2) b.writeInt16BE(a.data[i], o);
  return b;
}

if (real) {
  // A person's own packs. Only expect.txt is written, a zip at a time (the answers of one are gone from memory before
  // the next is read), and what is said aloud is counts: no name of a sound, nothing of what is in one.
  const out = path.join(dir, 'expect.txt'), shares = (process.argv[5] || '').split(',').filter(Boolean).map(Number), every = Math.max(1, Number(process.argv[6]) || 1);
  const names = fs.readdirSync(real).filter((n) => /\.zip$/i.test(n)).sort();
  fs.writeFileSync(out, '');
  let total = 0, n = 0;
  for (const name of names) {
    const t0 = Date.now(), before = { ...tally };
    const fd = fs.openSync(path.join(real, name), 'r');   // (a zip may be larger than Node reads in one piece)
    await zipLines(name, { size: fs.fstatSync(fd).size, read: async (o, k) => { const b = new Uint8Array(k); return b.subarray(0, fs.readSync(fd, b, 0, k, o)); } }, shares, every);
    fs.closeSync(fd);
    fs.appendFileSync(out, lines.join('\n') + '\n');
    total += lines.length; lines.length = 0;
    console.log(`packgold: ${++n} of ${names.length}: ${tally.packs - before.packs} pack(s), ${tally.sounds - before.sounds} sounds, ${tally.made - before.made} made ready, ${((Date.now() - t0) / 1000).toFixed(1)} s`);
  }
  const mb = (b) => (b / 1048576).toFixed(1) + ' MB';
  console.log(`packgold: ${names.length} zips of a person's own read by the pages' code: ${total} lines for packtest in ${dir}`);
  console.log(`  packs ${tally.packs}; sounds ${tally.sounds} (${tally.kits} kits, ${tally.zones} zones); left out ${Object.values(tally.skipped).reduce((a, b) => a + b, 0)}`);
  for (const [why, k] of Object.entries(tally.skipped).sort((a, b) => b[1] - a[1])) console.log(`    ${k} x ${why}`);
  console.log(`  at the page's budget (${mb(BUDGET)} a sound): ${tally.made} of ${tally.asked} made ready; ${tally.large} too large even shortened, ${tally.unread} with a sample that does not read`);
  console.log(`  of those made: ${tally.mono} as mono, ${tally.firm} their firm layer only, ${tally.short} with long notes shortened; ${mb(tally.bytes)} in all, the largest ${mb(tally.most)}`);
} else {
  const zips = { ...makeFixtures(), 'Odd.zip': oddZip(), 'Hard.zip': hardZip(), 'Synth Pack.zip': synthZip(), 'Synth Ways.zip': waysZip(), 'Open Packs.zip': openPacksZip() };
  zips['Host.zip'] = zipOf([['Host Keys/Host Keys.sfz', '<region> sample=tone.caf pitch_keycenter=60\n'], ['Host Keys/tone.caf', cafOf(tone(4000, 1, 44100, 100, 0, 77))]]);
  // two zips of a library that shares its sounds (tools/openpacks/library.py): the first one's sampled preset for the
  // Equator2 engine plays what the second has. (The native reader has them for TROPIC; a page leaves them out)
  const madeUp = (f) => fs.readFileSync(path.join(here, '../tropic/test/made', f)), far = 'a11ce000000040008000000000000003';
  zips['Tropic.zip'] = zipOf([['T/T.manifest', '<SoundPack name="Tropic">\n<Preset name="Wave" engine="Equator2" path="Equator2/Presets/Wave.equatorpreset"/>\n<Preset name="Far" engine="Equator2" path="Equator2/Presets/Far.equatorpreset"/>\n</SoundPack>\n'],
    ['T/Equator2/Presets/Wave.equatorpreset', madeUp('wave/sine.equatorpreset')], ['T/Equator2/Presets/Far.equatorpreset', madeUp('sampler/key 66.equatorpreset')],
    ['glowneeds.txt', `${far} Tropic Samples\n`],
    ['glowmodules.txt', 'module\tq\teffect\tQuiet\nslot\t1\t16\t1\nset\tUtility Gain\t0.25\nmodule\tc\tchain\tQuiet Chain\nroute\t0\nslot\t1\t16\t1\nset\tUtility Gain\t0.25\n'
      + 'module\tm\tmodulator\tSteps\nset\tLevel\t1\nnode\t0\t0\t0\nnode\t1\t1\t0\n']]);
  zips['Tropic Samples.zip'] = zipOf([['glowsets.txt', `${far} Sounds/A/A.sfz\n`], ['Sounds/A/A.wav', wavOf(tone(44100, 1, 44100, 100, 0, 5), 'i16')],
    ['Sounds/A/A.sfz', '<region> sample=A.wav lokey=0 hikey=127 pitch_keycenter=69 loop_mode=loop_continuous loop_start=0 loop_end=44099\n']]);
  // packs of one's own (tools/openpacks/README.md): what each is stands first in it, and the recordings are in one that it names.
  // (The native reader lists them by that; to a page they are zips like any other)
  const own = (o) => ['glowpack.json', JSON.stringify({ glowpack: 1, version: 1, line: '', colours: ['#112233', '#AABBCC'], needs: [], sounds: [], ...o })];
  const entry = (id, name, category) => ({ id: `mine/${id}`, name, category, engine: 'Equator2', tags: ['warm'], memory_mb: 1, load: 0.1 });
  zips['Own Pack.zip'] = zipOf([own({ id: 'mine', name: 'My Own', kind: 'sounds', cover: 'cover.jpg', needs: ['shared'], sounds: [entry('Far', 'Far Away', 'Keys'), entry('Wave', 'Wave', 'Bass'), entry('Gone', 'Gone', 'Pads')] }),
    ['cover.jpg', 'a picture'], ['mine/mine.manifest', '<SoundPack name="mine">\n<Preset name="Wave" engine="Equator2" path="Presets/001.equatorpreset"/>\n<Preset name="Far" engine="Equator2" path="Presets/002.equatorpreset"/>\n</SoundPack>'],
    ['mine/Presets/001.equatorpreset', madeUp('wave/sine.equatorpreset')], ['mine/Presets/002.equatorpreset', madeUp('sampler/key 66.equatorpreset')], ['glowneeds.txt', `${far} shared\n`]]);
  zips['Own Covers.zip'] = zipOf([own({ id: 'covers', name: 'Covers', kind: 'covers', version: 7, covers: { mine: { cover: 'mine.jpg', colours: ['#0A0B0C', '#F0E0D0'] }, later: { cover: 'later.jpg' } } }), ['mine.jpg', 'a newer picture']]);
  zips['Own Samples.zip'] = zipOf([own({ id: 'shared', name: 'Shared', kind: 'samples' }), ['glowsets.txt', `${far} Sounds/A/A.sfz\n`], ['Sounds/A/A.wav', wavOf(tone(44100, 1, 44100, 100, 0, 5), 'i16')],
    ['Sounds/A/A.sfz', '<region> sample=A.wav lokey=0 hikey=127 pitch_keycenter=69 loop_mode=loop_continuous loop_start=0 loop_end=44099\n']]);
  const whole = zips['Test Pack.zip'];
  zips['Not A Zip.zip'] = Buffer.from('this is not a zip file at all, only some text that is long enough');
  zips['Cut Short.zip'] = whole.subarray(0, whole.length >> 1);
  zips['Bad Directory.zip'] = (() => { const b = Buffer.from(whole), cd = b.readUInt32LE(b.length - 22 + 16); b[cd + 200] ^= 0xff; b[cd] = 0; return b; })();
  zips['No Locator.zip'] = (() => { const b = Buffer.from(whole); b.writeUInt16LE(0xffff, b.length - 22 + 10); b.writeUInt16LE(0xffff, b.length - 22 + 8); return b; })();
  zips['Broken Text.zip'] = zipOf([['A/A.manifest', '<SoundPack name="A"/>', { raw: Buffer.from([0xff, 0xff, 0xff]), usize: 20 }]]);
  zips['Bad Json.zip'] = zipOf([['renders.json', '{"Kit": {"pads": [1, 2,]}}']]);
  zips['Empty.zip'] = zipOf([]);
  for (const [n, b] of Object.entries(zips)) { fs.writeFileSync(path.join(dir, n), b); await zipLines(n, bufferSource(b)); }

  fs.writeFileSync(path.join(dir, 'Odd Stored.zip'), oddZip(true));   // (for packtest's damage: its texts lie open in it)
  fs.writeFileSync(path.join(dir, 'Synth Stored.zip'), synthZip(true));
  for (const c of FLAC_CASES) audioLines(`${c.name}.flac`, fs.readFileSync(path.join(here, '../../../ipad/test/flac', `${c.name}.flac`)));
  {
    const good = fs.readFileSync(path.join(here, '../../../ipad/test/flac/stereo16-mid-side.flac'));
    const hurt = Buffer.from(good); hurt[hurt.length >> 1] ^= 0x5a;         // (a frame whose check fails is left out)
    audioLines('hurt.flac', hurt);
    audioLines('cut.flac', good.subarray(0, Math.floor(good.length * 0.6)));
    const t = tone(5000, 2, 48000, 64, 0, 9);
    audioLines('verbatim.flac', flac(t));
    for (const k of ['i8', 'i16', 'i24', 'i32', 'f32', 'f64']) audioLines(`${k}.wav`, wavOf(t, k));
    audioLines('ext24.wav', wavOf(t, 'i24', { ext: true }));
    audioLines('extf32.wav', wavOf(tone(700, 1, 96000, 31, 0, 2), 'f32', { ext: true }));
    audioLines('listed.wav', wavOf(tone(900, 1, 11025, 25, 0, 3), 'i16', { before: 'INFOabc' }));
    audioLines('streamed.wav', wavOf(tone(800, 2, 44100, 40, 0, 4), 'i16', { says: 0x3fffffff }));
    audioLines('three.wav', wavOf(tone(600, 3, 44100, 30, 0, 5), 'i16'));
    audioLines('cut.wav', wavOf(t, 'i16').subarray(0, 44 + 4001));
    audioLines('m16.aiff', aiffOf(tone(3000, 1, 44100, 70, 0, 6), 16));
    audioLines('s24.aiff', aiffOf(tone(3000, 2, 48000, 70, 0, 7), 24, null, 6));
    audioLines('m8.aiff', aiffOf(tone(1000, 1, 22050, 44, 0, 8), 8));
    audioLines('sowt.aifc', aiffOf(tone(2000, 2, 44100, 90, 0, 9), 16, 'sowt'));
    audioLines('fl32.aifc', aiffOf(tone(2000, 1, 32000, 90, 0, 10), 32, 'fl32'));
    audioLines('none.aifc', aiffOf(tone(2000, 1, 44100, 90, 0, 11), 16, 'NONE'));
    audioLines('not.ogg', Buffer.from('OggS and then nothing that is sound'));
  }
  fs.writeFileSync(path.join(dir, 'expect.txt'), lines.join('\n') + '\n');
  console.log(`packgold: ${Object.keys(zips).length} zips and their sounds read by the pages' code: ${lines.length} lines for packtest in ${dir}`);
}
