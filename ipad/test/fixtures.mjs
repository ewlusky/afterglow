// Made-up sound packs for the iPad apps' tests, laid out as the real ones are (a NOISE pack: manifest, Equator presets,
// sample sets with .sfz, a Multisynth kit with its .resources and NOISE's colours; rendered kits with renders.json; a
// plain .sfz), every sound a sine or a click made here. No ROLI audio is ever in this repo.
//   node ipad/test/fixtures.mjs DIR     writes DIR/Test Pack.zip, Test Kits.zip, Loose Sfz.zip, Nothing.zip
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
import fs from 'fs';
import zlib from 'zlib';

// ---------------------------------------------------------------- audio ----------------------------------------
// 16-bit frames (interleaved when stereo) of a sine: f Hz at rate, secs long, at amp (0..1); right: the right channel's
// own (null = the same as the left, 0 = silent)
export function sine(f, rate, secs, amp = 0.5, right = null) {
  const n = Math.round(rate * secs), ch = right === null ? 1 : 2, d = new Int16Array(n * ch);
  for (let i = 0; i < n; i++) {
    d[i * ch] = Math.round(32767 * amp * Math.sin(2 * Math.PI * f * i / rate));
    if (ch === 2) d[i * ch + 1] = right ? Math.round(32767 * amp * Math.sin(2 * Math.PI * right * i / rate)) : 0;
  }
  return { data: d, rate, ch, frames: n };
}
export function click(rate, secs, amp = 0.8, f = 180) {   // a drum-like hit: a falling sine, quickly gone
  const n = Math.round(rate * secs), d = new Int16Array(n);
  for (let i = 0; i < n; i++) d[i] = Math.round(32767 * amp * Math.exp(-i / (rate * 0.05)) * Math.sin(2 * Math.PI * f * i / rate));
  return { data: d, rate, ch: 1, frames: n };
}
export function wav(a) {
  const bytes = a.data.length * 2, b = Buffer.alloc(44 + bytes);
  b.write('RIFF', 0); b.writeUInt32LE(36 + bytes, 4); b.write('WAVE', 8);
  b.write('fmt ', 12); b.writeUInt32LE(16, 16); b.writeUInt16LE(1, 20); b.writeUInt16LE(a.ch, 22); b.writeUInt32LE(a.rate, 24);
  b.writeUInt32LE(a.rate * a.ch * 2, 28); b.writeUInt16LE(a.ch * 2, 32); b.writeUInt16LE(16, 34);
  b.write('data', 36); b.writeUInt32LE(bytes, 40);
  for (let i = 0; i < a.data.length; i++) b.writeInt16LE(a.data[i], 44 + 2 * i);
  return b;
}
// FLAC with VERBATIM subframes (no compression, but a real FLAC stream: STREAMINFO, frames with their CRCs)
function crc8(b) { let c = 0; for (const x of b) { c ^= x; for (let k = 0; k < 8; k++) c = c & 0x80 ? ((c << 1) ^ 0x07) & 255 : (c << 1) & 255; } return c; }
function crc16(b) { let c = 0; for (const x of b) { c ^= x << 8; for (let k = 0; k < 8; k++) c = c & 0x8000 ? ((c << 1) ^ 0x8005) & 0xffff : (c << 1) & 0xffff; } return c; }
function utf8num(n) {                             // FLAC's frame number: UTF-8 style
  if (n < 0x80) return [n];
  if (n < 0x800) return [0xc0 | (n >> 6), 0x80 | (n & 63)];
  if (n < 0x10000) return [0xe0 | (n >> 12), 0x80 | ((n >> 6) & 63), 0x80 | (n & 63)];
  return [0xf0 | (n >> 18), 0x80 | ((n >> 12) & 63), 0x80 | ((n >> 6) & 63), 0x80 | (n & 63)];
}
export function flac(a) {
  const BS = 4096, parts = [];
  const si = Buffer.alloc(4 + 4 + 34);
  si.write('fLaC', 0);
  si[4] = 0x80; si.writeUIntBE(34, 5, 3);         // the last metadata block, STREAMINFO, 34 bytes
  si.writeUInt16BE(BS, 8); si.writeUInt16BE(BS, 10);   // block sizes (min, max); frame sizes 0: unknown
  // 20 bits rate, 3 bits channels-1, 5 bits bits-1 (16), 36 bits frames; MD5 0: not given
  si[18] = (a.rate >> 12) & 255; si[19] = (a.rate >> 4) & 255;
  si[20] = ((a.rate & 15) << 4) | ((a.ch - 1) << 1) | ((15 >> 4) & 1);
  si[21] = ((15 & 15) << 4) | Math.floor(a.frames / 4294967296) & 15;
  si.writeUInt32BE(a.frames >>> 0, 22);
  parts.push(si);
  for (let f = 0, at = 0; at < a.frames; f++, at += BS) {
    const n = Math.min(BS, a.frames - at), last = n !== BS;
    const h = [0xff, 0xf8, ((last ? 7 : 12) << 4) | 0, ((a.ch === 2 ? 1 : 0) << 4) | (4 << 1), ...utf8num(f)];
    if (last) h.push((n - 1) >> 8, (n - 1) & 255);
    h.push(crc8(h));
    const body = Buffer.alloc(a.ch * (1 + 2 * n));
    let o = 0;
    for (let c = 0; c < a.ch; c++) {
      body[o++] = 0x02;                           // VERBATIM, no wasted bits
      for (let i = 0; i < n; i++) { body.writeInt16BE(a.data[(at + i) * a.ch + c], o); o += 2; }
    }
    const frame = Buffer.concat([Buffer.from(h), body]);
    const crc = Buffer.alloc(2); crc.writeUInt16BE(crc16(frame));
    parts.push(frame, crc);
  }
  return Buffer.concat(parts);
}

// ---------------------------------------------------------------- FLAC test files (test/flac/, made by ffmpeg) --
// Each case's signal is made here, the same every time; `node ipad/test/fixtures.mjs --flac DIR` encodes them with
// ffmpeg (lossless, so flac.mjs can compare the decoder's every sample). Made-up sound only.
export const FLAC_CASES = [
  { name: 'mono16-silence-start', rate: 44100, ch: 1, bits: 16, secs: 0.4, args: ['-compression_level', '8', '-frame_size', '1024'] },
  { name: 'stereo16-mid-side', rate: 44100, ch: 2, bits: 16, secs: 0.3, args: ['-compression_level', '8', '-ch_mode', 'mid_side'] },
  { name: 'stereo16-left-side', rate: 44100, ch: 2, bits: 16, secs: 0.3, args: ['-compression_level', '5', '-ch_mode', 'left_side'] },
  { name: 'stereo16-right-side', rate: 44100, ch: 2, bits: 16, secs: 0.3, args: ['-compression_level', '5', '-ch_mode', 'right_side'] },
  { name: 'stereo16-independent-fixed', rate: 44100, ch: 2, bits: 16, secs: 0.3, args: ['-ch_mode', 'indep', '-lpc_type', 'fixed'] },
  { name: 'stereo24-lpc32', rate: 48000, ch: 2, bits: 24, secs: 0.3, args: ['-compression_level', '12', '-lpc_type', 'cholesky', '-exact_rice_parameters', '1'] },
  { name: 'mono16-wasted-bits', rate: 22050, ch: 1, bits: 16, secs: 0.3, args: ['-compression_level', '5', '-frame_size', '4608'], wasted: 3 },
];
export function flacSignal(c) {                   // -> Int32Array, interleaved
  const n = Math.round(c.rate * c.secs), d = new Int32Array(n * c.ch), full = Math.pow(2, c.bits - 1) - 1;
  let seed = 12345 + c.name.length;
  const rnd = () => { seed = (seed * 1103515245 + 12345) >>> 0; return seed / 4294967296 - 0.5; };
  for (let i = 0; i < n; i++) {
    const t = i / c.rate, quiet = c.name.includes('silence') && t < 0.12;
    const l = quiet ? 0 : 0.45 * Math.sin(2 * Math.PI * 220 * t) + 0.2 * Math.sin(2 * Math.PI * 1375 * t) * Math.exp(-3 * t) + 0.08 * rnd();
    const r = 0.7 * l + 0.2 * Math.sin(2 * Math.PI * 333 * t) + 0.05 * rnd();
    for (let k = 0; k < c.ch; k++) {
      let v = Math.round((k ? r : l) * full);
      if (c.wasted) v = Math.round(v / (1 << c.wasted)) * (1 << c.wasted);
      d[i * c.ch + k] = Math.max(-full - 1, Math.min(full, v));
    }
  }
  return d;
}
function wavN(d, rate, ch, bits) {                // 16- or 24-bit PCM WAV of interleaved integers
  const by = bits / 8, bytes = d.length * by, b = Buffer.alloc(44 + bytes);
  b.write('RIFF', 0); b.writeUInt32LE(36 + bytes, 4); b.write('WAVE', 8);
  b.write('fmt ', 12); b.writeUInt32LE(16, 16); b.writeUInt16LE(1, 20); b.writeUInt16LE(ch, 22); b.writeUInt32LE(rate, 24);
  b.writeUInt32LE(rate * ch * by, 28); b.writeUInt16LE(ch * by, 32); b.writeUInt16LE(bits, 34);
  b.write('data', 36); b.writeUInt32LE(bytes, 40);
  for (let i = 0; i < d.length; i++) b.writeIntLE(d[i], 44 + by * i, by);
  return b;
}

// ---------------------------------------------------------------- zip ------------------------------------------
const CRC = new Int32Array(256).map((_, n) => { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; return c; });
const crc32 = (b) => { let c = -1; for (const x of b) c = CRC[(c ^ x) & 255] ^ (c >>> 8); return (c ^ -1) >>> 0; };
// entries: [[name, Buffer | string, store?]] -> a zip (deflated unless store)
export function zipFile(entries, comment = '') {
  const locals = [], central = [];
  let off = 0;
  for (const [name, data0, store] of entries) {
    const data = Buffer.isBuffer(data0) ? data0 : Buffer.from(data0), nm = Buffer.from(name);
    const packed = store ? data : zlib.deflateRawSync(data), method = store ? 0 : 8, crc = crc32(data);
    const lh = Buffer.alloc(30);                  // (dated 1 Jan 1980)
    lh.writeUInt32LE(0x04034b50, 0); lh.writeUInt16LE(20, 4); lh.writeUInt16LE(0x800, 6); lh.writeUInt16LE(method, 8);
    lh.writeUInt16LE(0x21, 12); lh.writeUInt32LE(crc, 14); lh.writeUInt32LE(packed.length, 18); lh.writeUInt32LE(data.length, 22); lh.writeUInt16LE(nm.length, 26);
    locals.push(lh, nm, packed);
    const ch = Buffer.alloc(46);
    ch.writeUInt32LE(0x02014b50, 0); ch.writeUInt16LE(20, 4); ch.writeUInt16LE(20, 6); ch.writeUInt16LE(0x800, 8); ch.writeUInt16LE(method, 10);
    ch.writeUInt16LE(0x21, 14); ch.writeUInt32LE(crc, 16); ch.writeUInt32LE(packed.length, 20); ch.writeUInt32LE(data.length, 24); ch.writeUInt16LE(nm.length, 28);
    ch.writeUInt32LE(off, 42);
    central.push(ch, nm);
    off += 30 + nm.length + packed.length;
  }
  const cd = Buffer.concat(central), cm = Buffer.from(comment), end = Buffer.alloc(22);
  end.writeUInt32LE(0x06054b50, 0); end.writeUInt16LE(entries.length, 8); end.writeUInt16LE(entries.length, 10);
  end.writeUInt32LE(cd.length, 12); end.writeUInt32LE(off, 16); end.writeUInt16LE(cm.length, 20);
  return Buffer.concat([...locals, cd, end, cm]);
}
// a zip as zip.js reads it, under Node
export const bufferSource = (b) => ({ size: b.length, read: async (o, n) => new Uint8Array(b.buffer, b.byteOffset + o, Math.min(n, b.length - o)) });
export const nodeInflate = async (x) => new Uint8Array(zlib.inflateRawSync(x));

// ---------------------------------------------------------------- the packs ------------------------------------
const mtof = (m) => 440 * Math.pow(2, (m - 69) / 12);
export const FIX = {                              // what the tests expect of them
  loopStart: 4410, loopEnd: 44100,                // s48's loop in the .sfz: loop_end its length, as many sets write it
  kitPads: 16,
};
export function makeFixtures() {
  const R = 44100;
  const P = 'Test Pack/';
  const manifest = `<?xml version="1.0" encoding="UTF-8"?>
<SoundPack name="Test Pack" version="1">
  <Preset name="Sine Keys" engine="Equator" path="Equator/Presets/Sine Keys.equatorpreset" colours="Colours/Sine Keys.colours" learn="Learn/Sine Keys.mid"/>
  <Preset name="Synth Only" engine="Equator" path="Equator/Presets/Synth Only.equatorpreset"/>
  <Preset name="Missing Set" engine="Equator" path="Equator/Presets/Missing Set.equatorpreset"/>
  <Preset name="Test Kit 4x4" engine="Multisynth" path="Multisynth/Test Kit 4x4.multisynth" colours="Colours/Test Kit.colours"/>
  <Preset name="Synth Kit 4x4" engine="Multisynth" path="Multisynth/Synth Kit 4x4.multisynth"/>
  <Preset name="Odd One" engine="Strobe2" path="Strobe2/Odd One.strobe"/>
</SoundPack>
`;
  const preset = (tags, desc, s1, set) => `<?xml version="1.0" encoding="UTF-8"?>
<EQUATOR_PRESET name="x" tags="${tags}" description="${desc}">
  <PARAM id="Sampler 1Enabled" value="${s1}"/>
  <PARAM id="Sampler 2Enabled" value="0"/>
  <PARAM id="Amp EnvelopeAttack" value="0.01"/>
  <Module_0><Something/><Instrument Type="Sampler" Name="${set}"/></Module_0>
</EQUATOR_PRESET>
`;
  const sfz = `// a made-up sample set: three sines
<control> default_path=
<group> ampeg_release=0.5
<region> sample=s48.flac lokey=0 hikey=59 pitch_keycenter=48 loop_mode=loop_continuous loop_start=${FIX.loopStart} loop_end=${FIX.loopEnd}
<region> sample=s72 soft.wav lokey=c4 hikey=127 pitch_keycenter=72 lovel=0 hivel=63
<region> sample=s72 hard.wav lokey=60 hikey=127 pitch_keycenter=72 lovel=64 hivel=127 volume=-3
`;
  const argb = (cs) => cs.map((c) => `<Colour argb="FF${c.toString(16).padStart(6, '0').toUpperCase()}"/>`).join('\n');
  const kitCols = Array.from({ length: 16 }, (_, i) => (0x101010 * (i + 1)) & 0xffffff);
  const stringStates = Array.from({ length: 16 }, (_, i) => `<SynthStringState index="${i}"><Param name="SampIndex" val="${i % 4}"/><Param name="SampContext" val="Kit"/></SynthStringState>`).join('\n');
  const kitXml = `<?xml version="1.0"?>\n<MULTISYNTH>\n${stringStates}\n</MULTISYNTH>\n`;
  const pack = zipFile([
    [P + 'Test Pack.manifest', manifest],
    [P + 'Equator/Presets/Sine Keys.equatorpreset', preset('Synth Keys, Soft', 'Three sines, made up for a test.', 1, 'SineSet')],
    [P + 'Equator/Presets/Synth Only.equatorpreset', preset('Lead', '', 0, '')],
    [P + 'Equator/Presets/Missing Set.equatorpreset', preset('Pad', '', 1, 'NotHere')],
    [P + 'Equator/Samples/SineSet/SineSet.sfz', sfz],
    [P + 'Equator/Samples/SineSet/s48.flac', flac(sine(mtof(48), R, 1.0, 0.5)), true],
    [P + 'Equator/Samples/SineSet/s72 soft.wav', wav(sine(mtof(72), R, 0.6, 0.25, mtof(72)))],
    [P + 'Equator/Samples/SineSet/s72 hard.wav', wav(sine(mtof(72), R, 0.6, 0.6, 0))],
    [P + 'Colours/Sine Keys.colours', `<Colours>\n${argb([0x22aaff, 0xff2288])}\n</Colours>\n`],
    [P + 'Colours/Test Kit.colours', `<Colours>\n${argb(kitCols)}\n</Colours>\n`],
    [P + 'Multisynth/Test Kit 4x4.multisynth', kitXml],
    [P + 'Multisynth/Test Kit 4x4.multisynth.resources/000 Kick.wav', wav(click(R, 0.4, 0.9, 60))],
    [P + 'Multisynth/Test Kit 4x4.multisynth.resources/001 Snare-1-64.wav', wav(click(R, 0.3, 0.4, 220))],
    [P + 'Multisynth/Test Kit 4x4.multisynth.resources/001 Snare-65-127.wav', wav(click(R, 0.3, 0.8, 220))],
    [P + 'Multisynth/Test Kit 4x4.multisynth.resources/002 Closed Hat.wav', wav(click(R, 0.1, 0.5, 3000))],
    [P + 'Multisynth/Test Kit 4x4.multisynth.resources/003 Clap.wav', wav(click(R, 0.2, 0.6, 900))],
    [P + 'Multisynth/Synth Kit 4x4.multisynth', kitXml],
    [P + 'Strobe2/Odd One.strobe', '<x/>'],
  ]);
  const renders = {}, rfiles = [];
  for (const [kit, folder, f0] of [['NOISE Test Rendered 4x4', 'Test Rendered', 50], ['Some Pack / Other Kit', 'Other Kit', 70]]) {
    const parts = ['Kick', 'Snare', 'Closed Hat', 'Open Hat', 'Clap', 'Tom Low', 'Tom High', 'Crash', 'Ride', 'Shaker', 'Cowbell', 'Rim', 'Perc', 'FX', 'Kick 2', 'Snare 2'];
    renders[kit] = { folder, gain_db: 0, pads: parts.map((part, i) => ({ pad: i + 1, part, file: `${String(i + 1).padStart(2, '0')} ${part}.wav`, secs: 0.3, peak_db: -1 })) };
    parts.forEach((part, i) => rfiles.push([`${folder}/${String(i + 1).padStart(2, '0')} ${part}.wav`, wav(click(R, 0.3, 0.8, f0 + 40 * i))]));
  }
  renders['Gone Kit'] = { folder: 'Gone Kit', pads: [{ pad: 1, part: 'Kick', file: '01 Kick.wav' }] };
  const kits = zipFile([['renders.json', JSON.stringify(renders, null, 1)], ...rfiles]);
  const loose = zipFile([
    ['Bell/Bell.sfz', '<region> sample=bell.wav key=67\n<region> sample=gone.wav key=80\n'],
    ['Bell/bell.wav', wav(sine(mtof(67), 48000, 0.8, 0.5))],
    ['Lost.sfz', '<region> sample=nowhere.wav\n'],
  ], 'a comment at the end');
  const nothing = zipFile([['readme.txt', 'nothing to play here']]);
  return { 'Test Pack.zip': pack, 'Test Kits.zip': kits, 'Loose Sfz.zip': loose, 'Nothing.zip': nothing };
}

if (process.argv[1] && import.meta.url.endsWith(process.argv[1].split('/').pop()) && process.argv[2] === '--flac') {
  const dir = process.argv[3], { execFileSync } = await import('child_process');
  fs.mkdirSync(dir, { recursive: true });
  for (const c of FLAC_CASES) {
    const tmp = `${dir}/${c.name}.wav`;
    fs.writeFileSync(tmp, wavN(flacSignal(c), c.rate, c.ch, c.bits));
    execFileSync('ffmpeg', ['-y', '-v', 'error', '-i', tmp, '-c:a', 'flac', ...c.args, `${dir}/${c.name}.flac`]);
    fs.unlinkSync(tmp);
  }
  console.log('wrote', FLAC_CASES.length, 'FLAC files to', dir);
} else if (process.argv[1] && import.meta.url.endsWith(process.argv[1].split('/').pop()) && process.argv[2]) {
  fs.mkdirSync(process.argv[2], { recursive: true });
  for (const [n, b] of Object.entries(makeFixtures())) fs.writeFileSync(`${process.argv[2]}/${n}`, b);
  console.log('wrote', Object.keys(makeFixtures()).join(', '), 'to', process.argv[2]);
}
