// glowpack: builds a sound pack of our own, laid out like a NOISE pack but in open formats, from a recipe.
//   node tools/glowpack/glowpack.mjs RECIPE.json OUT_FOLDER [--check]
// A pack is a folder (and the same folder as a zip beside it):
//   glowpack.json            the pack: name, author, each sound's file, category, Lightpad colours and touch mapping
//   <Sound>.sfz              one standard SFZ per sound, with the five touch dimensions written as SFZ opcodes
//   samples/<Sound>/...      the sound's audio files, copied unchanged (FLAC or WAV)
//   colours/<Sound>.colours  NOISE's own Lightpad colour file (2 colours a melodic sound, 16 a 4x4 kit)
// The zip opens in AFTERGLOW and ATELIER as it is (their reader plays any .sfz in a zip); any SFZ player opens the
// .sfz files (sfizz for the touch opcodes: channel pressure, CC74, pitch bend, note-off velocity = extended CC 132).
//
// The touch wiring follows how ROLI's own sound designers wired 269 Equator presets (strike -> level, press ->
// brightness, glide -> pitch, slide -> filter, lift -> release); the depths below are per category, chosen from the
// mean weights of that survey and meant to be tuned by ear. A recipe can override any of them per sound.
//
// Recipe: { name, author?, description?, private?, sounds: [ sound ] } where a sound is one of
//   { name, category, sfz: "path/to/any.sfz" }                     an existing multisample (its regions are kept)
//   { name, category, samples: "folder", match: "regex" }          one file a key; the regex's first group = MIDI root
//   { name, category: "kit", pads: ["file", ...] }                 up to 16 one-shots, pad 1 = bottom left = note 36
// plus optional colours: ["#rrggbb", "#rrggbb"], touch: { ...overrides }, source: "where it came from".
// Nothing is decoded or played: files are copied byte for byte. --check also re-reads the result (see check()).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
import fs from 'fs';
import path from 'path';
import zlib from 'zlib';
import { parseSfz, drumColour } from '../../ipad/core/packs.js';

export const FORMAT = 'glowpack', VERSION = 1;
export const KIT_BASE = 36;                       // pad 1 (bottom left of a 4x4 Lightpad) plays note 36, as in AFTERGLOW

// Per-category touch. cents are filter movements; release in seconds at the slowest lift, liftShort at the fastest.
// strike: how much velocity scales level (SFZ amp_veltrack, 0..1); press: brightness filter (one-pole low pass)
// opened by per-note pressure; slide: the main filter (two-pole low pass) opened by CC74 from its base; glide: the
// per-note pitch bend range in semitones (48 = MPE's default, what a Lightpad sends).
export const TOUCH = {
  keys:  { strike: 0.85, pressBase: 3000, pressCents: 3600, slideBase: 700, slideCents: 6000, reso: 0, glide: 48, release: 0.8, liftShort: 0.2 },
  pluck: { strike: 0.9,  pressBase: 3500, pressCents: 3000, slideBase: 900, slideCents: 5400, reso: 0, glide: 48, release: 1.5, liftShort: 0.3 },
  bass:  { strike: 0.8,  pressBase: 1200, pressCents: 3600, slideBase: 250, slideCents: 6600, reso: 6, glide: 48, release: 0.4, liftShort: 0.1 },
  lead:  { strike: 0.6,  pressBase: 900,  pressCents: 4800, slideBase: 500, slideCents: 6000, reso: 3, glide: 48, release: 0.6, liftShort: 0.15 },
  pad:   { strike: 0.5,  pressBase: 700,  pressCents: 4800, slideBase: 400, slideCents: 6600, reso: 0, glide: 48, release: 3.0, liftShort: 0.6 },
  kit:   { strike: 0.95, pressBase: 4000, pressCents: 2400, slideBase: 1500, slideCents: 4800, reso: 0, glide: 2, release: 0, liftShort: 0 },
};
// Two Lightpad colours a melodic sound (NOISE: the note's colour, then the glow around a touch).
export const COLOURS = { keys: ['#ff9f2e', '#ffd36b'], pluck: ['#2ee6c8', '#9bfff0'], bass: ['#a23dff', '#ff3d9a'],
  lead: ['#ff3d5a', '#ff9f43'], pad: ['#3d7bff', '#b57bff'], kit: ['#ff6b3d', '#ffd23f'] };

const hex = (c) => (typeof c === 'number' ? c : parseInt(String(c).replace('#', ''), 16)) & 0xffffff;
const argb = (c) => `ff${hex(c).toString(16).padStart(6, '0')}`;
const safe = (s) => s.replace(/[\\/:*?"<>|]/g, '_').trim();
const r3 = (x) => Math.round(x * 1000) / 1000;

// the touch opcodes for one sound, written into its <global>
export function touchOpcodes(t, kit) {
  const o = [
    '// strike -> level', `amp_veltrack=${Math.round(t.strike * 100)}`,
    '// press -> brightness (per-note pressure in MPE = channel pressure on the note\'s own channel)',
    'fil_type=lpf_1p', `cutoff=${t.pressBase}`, `cutoff_chanaft=${t.pressCents}`,
    '// slide -> filter (CC74, starts where the finger lands)',
    'fil2_type=lpf_2p', `cutoff2=${t.slideBase}`, `cutoff2_oncc74=${t.slideCents}`, `resonance2=${t.reso}`,
    '// glide -> pitch', `bend_up=${t.glide * 100}`, `bend_down=${-t.glide * 100}`,
  ];
  if (kit) o.push('// lift: one-shots play to their end', 'loop_mode=one_shot');
  else o.push('// lift -> release (note-off velocity, extended CC 132: a quick lift cuts the tail short)',
    `ampeg_release=${r3(t.release)}`, `ampeg_release_oncc132=${r3(t.liftShort - t.release)}`);
  return o;
}

function regionLines(z) {                         // a parsed region back to SFZ (packs.js parseSfz's fields)
  const o = [`sample=${z.sample}`, `lokey=${z.lokey}`, `hikey=${z.hikey}`, `pitch_keycenter=${z.root}`];
  if (z.lovel !== 0 || z.hivel !== 127) o.push(`lovel=${z.lovel}`, `hivel=${z.hivel}`);
  if (z.tune) o.push(`tune=${z.tune}`);
  if (z.volume) o.push(`volume=${z.volume}`);
  if (z.offset) o.push(`offset=${z.offset}`);
  if (z.end != null) o.push(`end=${z.end}`);
  if (z.ls != null) o.push('loop_mode=loop_continuous', `loop_start=${z.ls}`, `loop_end=${z.le - 1}`);
  return `<region> ${o.join(' ')}`;
}

// a sound's regions, each with its source file: [{ src, sample (name inside the pack), lokey, ... }]
function regionsOf(s) {
  if (s.sfz) {
    const text = fs.readFileSync(s.sfz, 'utf8'), dir = path.dirname(s.sfz);
    return parseSfz(text, '').map((r) => ({ ...r, src: path.join(dir, r.sample), sample: path.basename(r.sample) }));
  }
  if (s.samples) {
    const re = new RegExp(s.match);
    const files = fs.readdirSync(s.samples).map((f) => ({ f, m: re.exec(f) })).filter((x) => x.m)
      .map((x) => ({ f: x.f, root: Number(x.m[1]) })).sort((a, b) => a.root - b.root);
    if (!files.length) throw new Error(`${s.name}: no file in ${s.samples} matches ${s.match}`);
    return files.map((x, i) => {                  // each key goes to the nearest sampled root (ties go up)
      const lo = i ? Math.floor((files[i - 1].root + x.root) / 2) + 1 : 0;
      const hi = i < files.length - 1 ? Math.floor((x.root + files[i + 1].root) / 2) : 127;
      return { src: path.join(s.samples, x.f), sample: x.f, lokey: lo, hikey: hi, root: x.root, lovel: 0, hivel: 127 };
    });
  }
  if (s.pads) {
    if (s.pads.length > 16) throw new Error(`${s.name}: a kit has at most 16 pads`);
    return s.pads.map((p, i) => ({ src: p, sample: `${String(i + 1).padStart(2, '0')} ${path.basename(p)}`,
      lokey: KIT_BASE + i, hikey: KIT_BASE + i, root: KIT_BASE + i, lovel: 0, hivel: 127 }));
  }
  throw new Error(`${s.name}: needs sfz, samples or pads`);
}

// NOISE's .colours: a kit's colours are listed from the top left, our pads count from the bottom left
export function coloursXml(cols, kit) {
  let list = cols;
  if (kit) { list = []; for (let row = 3; row >= 0; row--) for (let c = 0; c < 4; c++) list.push(cols[row * 4 + c] ?? 0x202020); }
  return `<?xml version="1.0" encoding="UTF-8"?>\n\n<COLOURS appVersion="glowpack ${VERSION}" count="${list.length}">\n${
    list.map((c) => `  <COLOUR argb="${argb(c)}"/>`).join('\n')}\n</COLOURS>\n`;
}

export function build(recipe, outDir) {
  const name = safe(recipe.name), root = path.join(outDir, name);
  fs.mkdirSync(path.join(root, 'colours'), { recursive: true });
  const pack = { format: FORMAT, version: VERSION, name: recipe.name, author: recipe.author || '', description: recipe.description || '',
    private: recipe.private !== false, mpe: { bendRange: 48, pressure: 'channel', slide: 74, lift: 'note-off velocity' }, sounds: [] };
  for (const s of recipe.sounds) {
    const cat = s.category, kit = cat === 'kit';
    if (!TOUCH[cat]) throw new Error(`${s.name}: category must be one of ${Object.keys(TOUCH).join(', ')}`);
    const t = { ...TOUCH[cat], ...(s.touch || {}) }, sn = safe(s.name), regs = regionsOf(s);
    const sdir = path.join(root, 'samples', sn);
    fs.mkdirSync(sdir, { recursive: true });
    for (const r of regs) {
      if (!fs.existsSync(r.src)) throw new Error(`${s.name}: ${r.src} is missing`);
      const to = path.join(sdir, r.sample);
      if (!fs.existsSync(to)) fs.copyFileSync(r.src, to);
    }
    const pads = kit ? regs.map((r) => hex(drumColour(path.basename(r.src)))) : null;
    const cols = (s.colours || COLOURS[cat]).map(hex);
    const sfz = [`// ${s.name}: ${FORMAT} v${VERSION}, made by tools/glowpack/glowpack.mjs${s.source ? ` from ${s.source}` : ''}`,
      '// MPE: one note a channel. strike -> level, press -> brightness, glide -> pitch, slide -> filter, lift -> release',
      '<control>', `default_path=samples/${sn}/`, 'set_cc74=64', '', '<global>', ...touchOpcodes(t, kit), '',
      ...regs.map((r) => regionLines(r)), ''].join('\n');
    fs.writeFileSync(path.join(root, `${sn}.sfz`), sfz);
    fs.writeFileSync(path.join(root, 'colours', `${sn}.colours`), coloursXml(kit ? pads : cols, kit));
    pack.sounds.push({ name: s.name, category: cat, sfz: `${sn}.sfz`, colours: `colours/${sn}.colours`,
      lightpad: kit ? { pads: pads.map((c) => `#${c.toString(16).padStart(6, '0')}`) } : { note: `#${cols[0].toString(16).padStart(6, '0')}`, glow: `#${cols[1].toString(16).padStart(6, '0')}` },
      touch: { strike: { to: 'level', amount: t.strike }, press: { to: 'brightness', base_hz: t.pressBase, cents: t.pressCents },
        glide: { to: 'pitch', semitones: t.glide }, slide: { to: 'filter', cc: 74, base_hz: t.slideBase, cents: t.slideCents, resonance_db: t.reso },
        lift: kit ? { to: 'none (one-shot)' } : { to: 'release', slow_s: t.release, fast_s: t.liftShort } },
      zones: regs.length, source: s.source || '' });
  }
  fs.writeFileSync(path.join(root, 'glowpack.json'), JSON.stringify(pack, null, 2) + '\n');
  const zipPath = path.join(outDir, `${name}.zip`);
  writeZip(root, name, zipPath);
  return { root, zipPath, pack };
}

// a plain zip (deflate, no zip64): the folder under its own name, as NOISE's zips hold theirs
export function writeZip(dir, top, out) {
  const files = [];
  const walk = (d, rel) => { for (const e of fs.readdirSync(d, { withFileTypes: true }).sort((a, b) => a.name.localeCompare(b.name))) {
    const p = path.join(d, e.name), r = `${rel}/${e.name}`;
    if (e.isDirectory()) walk(p, r); else files.push({ p, r });
  } };
  walk(dir, top);
  const parts = [], central = [];
  let off = 0;
  for (const f of files) {
    const data = fs.readFileSync(f.p), def = zlib.deflateRawSync(data, { level: 6 });
    const useDef = def.length < data.length, body = useDef ? def : data, name = Buffer.from(f.r, 'utf8');
    const crc = zlib.crc32(data) >>> 0;
    const lh = Buffer.alloc(30);
    lh.writeUInt32LE(0x04034b50, 0); lh.writeUInt16LE(20, 4); lh.writeUInt16LE(0x0800, 6); lh.writeUInt16LE(useDef ? 8 : 0, 8);
    lh.writeUInt32LE(crc, 14); lh.writeUInt32LE(body.length, 18); lh.writeUInt32LE(data.length, 22); lh.writeUInt16LE(name.length, 26);
    const ch = Buffer.alloc(46);
    ch.writeUInt32LE(0x02014b50, 0); ch.writeUInt16LE(20, 4); ch.writeUInt16LE(20, 6); ch.writeUInt16LE(0x0800, 8); ch.writeUInt16LE(useDef ? 8 : 0, 10);
    ch.writeUInt32LE(crc, 16); ch.writeUInt32LE(body.length, 20); ch.writeUInt32LE(data.length, 24); ch.writeUInt16LE(name.length, 28); ch.writeUInt32LE(off, 42);
    parts.push(lh, name, body); central.push(ch, name);
    off += 30 + name.length + body.length;
    if (off > 0xffffffff) throw new Error('pack too large for a plain zip');
  }
  const cd = Buffer.concat(central), end = Buffer.alloc(22);
  end.writeUInt32LE(0x06054b50, 0); end.writeUInt16LE(files.length, 8); end.writeUInt16LE(files.length, 10);
  end.writeUInt32LE(cd.length, 12); end.writeUInt32LE(off, 16);
  fs.writeFileSync(out, Buffer.concat([...parts, cd, end]));
}

// --check: every .sfz re-read by the pages' own parser, every sample it names present, every opcode one sfizz knows
// (listed from sfizz's Region.cpp), every region's keys and velocities in range, colours as many as NOISE expects.
const KNOWN = new Set(['sample', 'lokey', 'hikey', 'pitch_keycenter', 'lovel', 'hivel', 'tune', 'volume', 'offset', 'end',
  'loop_mode', 'loop_start', 'loop_end', 'default_path', 'set_cc74', 'amp_veltrack', 'fil_type', 'cutoff', 'cutoff_chanaft',
  'fil2_type', 'cutoff2', 'cutoff2_oncc74', 'resonance2', 'bend_up', 'bend_down', 'ampeg_release', 'ampeg_release_oncc132']);
export function check(root) {
  const errs = [], pack = JSON.parse(fs.readFileSync(path.join(root, 'glowpack.json'), 'utf8'));
  if (pack.format !== FORMAT) errs.push('glowpack.json: not a glowpack');
  for (const s of pack.sounds) {
    const text = fs.readFileSync(path.join(root, s.sfz), 'utf8');
    for (const m of text.replace(/\/\/[^\n]*/g, '').matchAll(/([A-Za-z0-9_]+)=/g)) if (!KNOWN.has(m[1])) errs.push(`${s.sfz}: unknown opcode ${m[1]}`);
    const regs = parseSfz(text, '');
    if (regs.length !== s.zones) errs.push(`${s.sfz}: ${regs.length} regions, glowpack.json says ${s.zones}`);
    for (const r of regs) {
      if (!fs.existsSync(path.join(root, r.sample))) errs.push(`${s.sfz}: ${r.sample} missing`);
      if (!(r.lokey >= 0 && r.lokey <= r.hikey && r.hikey <= 127 && r.root >= 0 && r.root <= 127)) errs.push(`${s.sfz}: keys out of range`);
      if (!(r.lovel >= 0 && r.lovel <= r.hivel && r.hivel <= 127)) errs.push(`${s.sfz}: velocities out of range`);
    }
    const n = [...fs.readFileSync(path.join(root, s.colours), 'utf8').matchAll(/argb="[0-9a-f]{8}"/g)].length;
    if (n !== (s.category === 'kit' ? 16 : 2)) errs.push(`${s.colours}: ${n} colours`);
  }
  return { pack, errs };
}

if (process.argv[1] && path.resolve(process.argv[1]) === path.resolve(new URL(import.meta.url).pathname.replace(/^\/(\w:)/, '$1'))) {
  const [recipePath, outDir] = process.argv.slice(2).filter((a) => !a.startsWith('--'));
  if (!recipePath || !outDir) { console.error('usage: node glowpack.mjs RECIPE.json OUT_FOLDER [--check]'); process.exit(2); }
  const { root, zipPath, pack } = build(JSON.parse(fs.readFileSync(recipePath, 'utf8')), outDir);
  console.log(`${pack.name}: ${pack.sounds.length} sounds -> ${root}\nzip: ${zipPath} (${(fs.statSync(zipPath).size / 1048576).toFixed(1)} MB)`);
  for (const s of pack.sounds) console.log(`  ${s.category.padEnd(5)} ${s.name} (${s.zones} zones)`);
  if (process.argv.includes('--check')) {
    const { errs } = check(root);
    console.log(errs.length ? `CHECK FAIL\n${errs.join('\n')}` : 'CHECK PASS');
    process.exit(errs.length ? 1 : 0);
  }
}
