// What a zip of sounds holds, read the way the iPad apps play it: a NOISE pack (its manifest, Equator presets that name
// a sample set's .sfz, Multisynth drum kits with their .resources folder, NOISE's colours), a folder of rendered drum
// kits (renders.json, one WAV a pad), or any .sfz. No audio is decoded here: the result says which entries each sound
// plays and how (keys, velocities, loops, pads), and the page keeps those entries for later. The same code runs under
// Node on the computer that holds the packs (ipad/tools/packcheck.mjs), so every real pack can be checked there.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
// The NOISE layout facts follow tools/bank/agbank.mjs (the FM-1's bank tool), which was checked on real packs.

export const CAT = { KEYS: 0, PLUCK: 1, BASS: 2, LEAD: 3, PAD: 4, FX: 5, DRUMS: 6 };   // the engine's (ag_sounds.h)

const unxml = (s) => s.replace(/&quot;/g, '"').replace(/&apos;/g, "'").replace(/&lt;/g, '<').replace(/&gt;/g, '>').replace(/&amp;/g, '&');
const xmlattr = (s, name) => { const m = new RegExp(`\\b${name}="([^"]*)"`).exec(s); return m ? unxml(m[1]) : null; };
const dirOf = (p) => (p.includes('/') ? p.slice(0, p.lastIndexOf('/') + 1) : '');
const baseOf = (p) => p.slice(p.lastIndexOf('/') + 1);
const AUDIO = /\.(wav|flac|aif|aiff|ogg|mp3|m4a|caf)$/i;

function normPath(p) {                            // a/b/../c -> a/c
  const out = [];
  for (const s of p.replace(/\\/g, '/').split('/')) { if (s === '..') out.pop(); else if (s && s !== '.') out.push(s); }
  return out.join('/');
}
function finder(names) {                          // an entry by its name, letter case aside (a pack made on Windows)
  const exact = new Set(names), lower = new Map(names.map((n) => [n.toLowerCase(), n]));
  return (p) => (exact.has(p) ? p : lower.get(p.toLowerCase()) || null);
}

// ---------------------------------------------------------------- .sfz -----------------------------------------
const NOTE = { c: 0, d: 2, e: 4, f: 5, g: 7, a: 9, b: 11 };
export function noteNum(v) {                      // 60, c4, c#4, db4 (sfz: c4 = 60)
  if (v == null) return null;
  if (/^-?\d+$/.test(String(v).trim())) return Number(v);
  const m = /^([a-gA-G])([#b]?)(-?\d+)$/.exec(String(v).trim());
  if (!m) return null;
  return NOTE[m[1].toLowerCase()] + (m[2] === '#' ? 1 : m[2] === 'b' ? -1 : 0) + 12 * (Number(m[3]) + 1);
}
// -> regions [{ sample (the entry's path), lokey, hikey, root, lovel, hivel, volume (dB), tune (cents), offset, end,
//    ls, le (the loop, frames: le past its last frame; null = none), release, seq (its place in a round of samples that
//    take turns: 1 for a zone that plays every time) }]
export function parseSfz(text, dir) {
  const out = [];
  let global = {}, master = {}, group = {}, region = null, defPath = '', section = '';
  const t = text.replace(/\/\/[^\n]*/g, ' ').replace(/\/\*[\s\S]*?\*\//g, ' ');
  const tok = /<(\w+)>|([A-Za-z0-9_]+)=/g;
  const put = (k, v) => {
    if (section === 'control') { if (k === 'default_path') defPath = v.trim(); return; }
    const tgt = section === 'region' ? region : section === 'group' ? group : section === 'master' ? master : section === 'global' ? global : null;
    if (tgt) tgt[k] = v.trim();
  };
  const flush = () => { if (region && region.sample) out.push({ ...global, ...master, ...group, ...region }); region = null; };
  let m, pos = 0, pend = null;
  while ((m = tok.exec(t))) {
    if (pend) { put(pend, t.slice(pos, m.index)); pend = null; }
    if (m[1]) {
      const h = m[1].toLowerCase();
      flush();
      if (h === 'region') { region = {}; section = 'region'; } else { section = h; if (h === 'group') group = {}; if (h === 'master') { master = {}; group = {}; } if (h === 'global') global = {}; }
    } else { pend = m[2].toLowerCase(); pos = m.index + m[0].length; }
  }
  if (pend) put(pend, t.slice(pos));
  flush();
  return out.map((r) => {
    const key = noteNum(r.key), lokey = noteNum(r.lokey) ?? key ?? 0, hikey = noteNum(r.hikey) ?? key ?? 127;
    const root = (noteNum(r.pitch_keycenter) ?? key ?? lokey) - Number(r.transpose || 0);
    const mode = (r.loop_mode || r.loopmode || '').toLowerCase();
    const ls = r.loop_start ?? r.loopstart, le = r.loop_end ?? r.loopend;
    const looped = ls != null && le != null && mode !== 'no_loop' && mode !== 'one_shot' && Number(le) > Number(ls);
    return { sample: normPath(dir + defPath + r.sample), lokey, hikey, root, lovel: Number(r.lovel ?? 0), hivel: Number(r.hivel ?? 127),
      volume: Number(r.volume || 0), tune: Number(r.tune || 0), offset: Number(r.offset || 0), end: r.end != null ? Number(r.end) : null,
      ls: looped ? Number(ls) : null, le: looped ? Number(le) + 1 : null, release: r.ampeg_release != null ? Number(r.ampeg_release) : null,
      seq: Number(r.seq_position || 1) };
  });
}

// the zones a slot plays: their samples are here, and of samples that take turns the first (all would sound at once)
const playedZones = (regions, has) => regions.filter((r) => !(r.seq > 1) && has(r.sample));

// ---------------------------------------------------------------- what a sound is called and how it is played --
const FIRST_TAG = { bass: CAT.BASS, pad: CAT.PAD, strings: CAT.PAD, string: CAT.PAD, orchestral: CAT.PAD, vocal: CAT.PAD,
  lead: CAT.LEAD, brass: CAT.LEAD, woodwind: CAT.LEAD, pluck: CAT.PLUCK, mallet: CAT.PLUCK, bells: CAT.PLUCK,
  percussion: CAT.PLUCK, piano: CAT.KEYS, 'synth keys': CAT.KEYS, organ: CAT.KEYS, effect: CAT.FX };
export function guessCat(name, tags) {          // a NOISE preset's first tag says what it is (Bass, Pad, Pluck, ...)
  const first = String(tags || '').split(',')[0].trim().toLowerCase();
  if (first in FIRST_TAG) return FIRST_TAG[first];
  const t = `${name} ${tags || ''}`.toLowerCase();
  if (/\bbass|\bsub\b|808/.test(t)) return CAT.BASS;
  if (/\bpad|choir|string|ambient|atmos|drone|swell|texture/.test(t)) return CAT.PAD;
  if (/\blead|solo|sync|saw lead/.test(t)) return CAT.LEAD;
  if (/pluck|guitar|harp|kalimba|marimba|mallet|koto|pizz|bell/.test(t)) return CAT.PLUCK;
  if (/\bfx\b|riser|noise|impact|sweep/.test(t)) return CAT.FX;
  return CAT.KEYS;
}
// a pad's name in 8 letters: the words the kit's own name leaves out, without numbers and sample-file words
const PAD_DROP = new Set(['ROLI', 'NOR', 'VIN', 'KIT', 'SL', 'STEM', 'NORMAL', 'VINTAGE', 'NOISE', 'BLOCKS', 'SAMPLE', 'DRUM',
  'DRUMS', 'ONESHOT', 'ONE', 'SHOT', 'HIT', 'WAV', 'PAD']);
const PAD_SHORT = { HHC: 'HAT', HHO: 'OPEN HAT', HIHAT: 'HAT', CLOSED: 'CL', OPEN: 'OPEN', GUITAR: 'GTR', PIANO: 'PNO',
  ACOUSTIC: 'AC', CYMBAL: 'CYM', PERCUSSION: 'PERC', TAMBOURINE: 'TAMB', COWBELL: 'COWBL', SHAKER: 'SHAKE', LOUDER: 'LOUD' };
export function padName(s, kit = '') {
  const kw = new Set(kit.toUpperCase().split(/[^A-Z0-9]+/).filter(Boolean));
  const w = s.toUpperCase().replace(/[^A-Z0-9 ]/g, ' ').split(/\s+/).filter((x) => x && !/^\d+$/.test(x));
  const keep = (list) => list.filter((x) => !PAD_DROP.has(x)).map((x) => PAD_SHORT[x] ?? x.replace(/(\D)\d+$/, '$1'));
  let own = keep(w.filter((x) => !kw.has(x)));
  if (!own.length) own = keep(w);
  if (!own.length) own = w;
  let out = '';
  for (const x of own) { const t = out ? `${out} ${x}` : x; if (t.length > 8) break; out = t; }
  return out || (own[0] || '').slice(0, 8);
}
// a drum's colour from its name, for kits that come without NOISE's (warm for the low hits, cool for metal)
const DRUM_COL = [[/kick|bd\b|bass drum|808|boom/i, 0xff6b3d], [/snare|sd\b|rim|stick/i, 0xffd23f], [/clap|snap/i, 0xff9f43],
  [/open/i, 0x5ce1ff], [/hat|hh/i, 0x7bffe0], [/crash|ride|cym|bell|splash|china/i, 0x6c8cff], [/tom|conga|bongo|tabla|taiko|kettle/i, 0xb57bff],
  [/perc|shak|tamb|cowb|clave|wood|block/i, 0x9bff5b], [/fx|zap|sweep|noise|glide|synth|vox|voc/i, 0xff3d9a]];
export function drumColour(name) { for (const [re, c] of DRUM_COL) if (re.test(name)) return c; return 0xc9ccd9; }
const tidy = (s) => s.replace(/\s+(4x4|2x2)$/i, '').replace(/\s+/g, ' ').trim();

function argb(s) { const v = parseInt(s, 16); return Number.isNaN(v) ? null : v & 0xffffff; }
const colours = (text) => [...String(text || '').matchAll(/argb="([0-9a-fA-F]{8})"/g)].map((m) => argb(m[1]));

// ---------------------------------------------------------------- sample sets by their id -----------------------
// A zip made by tools/openpacks lists its sample sets in glowsets.txt, a line a set: the id its presets ask for (32 hex
// digits) and where its .sfz lies. Names differ between a preset and a set, ids do not, and a set of one pack is found
// there by the presets of another.
async function setsById(zip, has) {
  const f = has('glowsets.txt'), out = new Map();
  if (f) for (const l of (await zip.text(f)).split('\n')) { const m = /^([0-9a-f]{32}) (.*?)\r?$/.exec(l), s = m && has(m[2]); if (s && !out.has(m[1])) out.set(m[1], s); }
  return out;
}
const idOf = (tag) => (/\buuid="([^"]*)"/i.exec(tag)?.[1] || '').replace(/-/g, '').toLowerCase();
// a preset's number, or `none` where it does not give it
const knob = (pre, id, none) => { const m = new RegExp(`\\bid="${id}" value="([^"]*)"`).exec(pre), v = m ? Number(m[1]) : NaN; return Number.isNaN(v) ? none : v; };
// semitones a sampler is tuned by: a knob of four octaves either way that stops at whole ones (an octave is saved as
// 11.6 to 12.4 of them, wherever the hand let go)
const coarse = (pre, id) => { const v = Math.round(48 * knob(pre, id, 0)); return v || 0; };
// cents its fine knob adds: slow about the middle, 99 at either end
const fine = (pre, id) => { const v = knob(pre, id, 0); return 99 * v * v * v || 0; };
// A set tuned by a preset's knobs. A sampler plays the sample of the key that sounds, not of the key that is held
// (measured on Equator2: a preset two octaves down plays the samples from two octaves down), so a zone's keys move as
// its root does. The first and last zones keep the ends of the keyboard; a zone that no key reaches goes.
function tuned(regions, { semis, cents }) {
  const out = [];
  for (const r of regions) {
    let { lokey, hikey, root } = r;
    if (semis) {
      lokey = lokey <= 0 ? 0 : lokey - semis; hikey = hikey >= 127 ? 127 : hikey - semis;
      if (lokey > 127 || hikey < 0) continue;
      if (lokey < 0) lokey = 0;
      if (hikey > 127) hikey = 127;
      root -= semis;
    }
    out.push({ ...r, lokey, hikey, root, tune: cents ? r.tune + cents : r.tune });
  }
  return out;
}
// What an Equator2 preset plays here: { sfz, semis, cents } or { why }. Its own engine is not in the pages, so only a
// sound that is nothing but samples is played, by the loudest of its (up to six) sources.
function equator2(pre, sets) {
  const block = /<SAMPLER>[\s\S]*?<\/SAMPLER>/.exec(pre)?.[0] || '';
  let best = null, lost = null, other = false;
  for (let k = 1; k <= 6; k++) {
    if (!(knob(pre, `Source ${k} Enabled`, 0) > 0)) continue;
    if (Math.trunc(knob(pre, `Source ${k} Type`, 0)) !== 1) { other = true; continue; }
    const tag = new RegExp(`<MODULE${k - 1}>\\s*<INSTRUMENT[^>]*>`).exec(block)?.[0] || '', sfz = sets.get(idOf(tag)) || null, level = knob(pre, `Source ${k} Level`, 0);
    if (!sfz) { lost = lost ?? (xmlattr(tag, 'name') || '?'); continue; }
    if (!best || level > best.level) best = { sfz, level, semis: coarse(pre, `Source ${k} Coarse`), cents: fine(pre, `Source ${k} Fine`) };
  }
  if (other) return { why: 'a sound for the Equator2 engine' };
  if (lost != null) return { why: `its samples (${lost}) are not in this pack` };
  return best || { why: 'none of its sources is on' };
}

// ---------------------------------------------------------------- NOISE packs -----------------------------------
// a .Multisynth kit's pads: [{ pad (0..15, bottom left first), files: [{ f, lovel, hivel }], name, colour }]
function kitPads(xml, resFiles, kitName, cols) {
  const files = resFiles.map((f) => {
    const m = /^(\d{3}) (.*?)(?:-(\d+)-(\d+))?\.\w+$/.exec(baseOf(f));
    return m ? { nnn: Number(m[1]), stem: m[2], lo: m[3] ? Number(m[3]) : 1, hi: m[4] ? Number(m[4]) : 127, f } : null;
  }).filter(Boolean);
  const patches = [];
  for (const b of xml.split('<SynthStringState').slice(1)) {
    const idx = /name="SampIndex"\s+val="([^"]*)"/.exec(b), ctx = /name="SampContext"\s+val="([^"]*)"/.exec(b);
    patches.push({ idx: idx ? parseInt(idx[1], 10) : -1, kit: ctx ? /kit/i.test(ctx[1]) : false });
    if (patches.length >= 16) break;
  }
  const size = patches.length > 4 ? 4 : patches.length > 0 ? 2 : /2x2/i.test(kitName) ? 2 : 4;
  const squares = (j) => (size === 4 ? [j] : [0, 1, 4, 5].map((q) => q + (j % 2) * 2 + Math.floor(j / 2) * 8));
  const CS = cols.length >= 16 ? 4 : cols.length >= 4 ? 2 : 0;
  const colourOf = (sq) => {                      // NOISE lists a kit's colours from the top left
    if (!CS) return null;
    const j = CS === 4 ? sq : Math.floor(sq / 8) * 2 + Math.floor((sq % 4) / 2);
    return cols[(CS - 1 - Math.floor(j / CS)) * CS + (j % CS)];
  };
  const out = [];
  for (let j = 0; j < size * size; j++) {
    const p = patches[j];
    let group = null;
    if (p && p.kit && p.idx >= 0) { const f = files.find((x) => x.nnn === p.idx); if (f) group = f.stem; }
    else if (!patches.length) { const stems = [...new Set(files.map((x) => x.stem))]; group = stems[j] ?? null; }
    if (!group) continue;
    const layers = files.filter((x) => x.stem === group).sort((a, b) => a.lo - b.lo);
    for (const sq of squares(j)) out.push({ pad: sq, name: group, colour: colourOf(sq), files: layers.map((x) => ({ f: x.f, lovel: x.lo, hivel: x.hi })) });
  }
  return out;
}
async function noisePack(zip, manName, has, sets) {
  const text = await zip.text(manName), base = dirOf(manName);
  const head = /<SoundPack[^>]*>/.exec(text)?.[0] || '';
  const pack = xmlattr(head, 'name') || baseOf(manName).replace(/\.manifest$/i, '');
  const sounds = [], skipped = [];
  for (const m of text.matchAll(/<Preset\b[^>]*\/?>/g)) {
    const e = m[0], name = xmlattr(e, 'name') || '?', engine = xmlattr(e, 'engine') || '', path = xmlattr(e, 'path') || '';
    const colPath = xmlattr(e, 'colours') ? has(normPath(base + xmlattr(e, 'colours'))) : null;
    const cols = colPath ? colours(await zip.text(colPath)) : [];
    const p = has(normPath(base + path));
    if (/^equator/i.test(engine) && p) {
      const pre = await zip.text(p);
      const head2 = /<EQUATOR_PRESET[^>]*>/.exec(pre)?.[0] || '';
      const tags = xmlattr(head2, 'tags') || '', desc = (xmlattr(head2, 'description') || '').trim();
      const on = (k) => { const q = new RegExp(`id="Sampler ${k}Enabled" value="([^"]*)"`).exec(pre); return q ? Number(q[1]) > 0.5 : false; };
      let sfz = null, set = null, tuning = { semis: 0, cents: 0 };
      if (/\sversion="2/.test(head2)) {
        const e2 = equator2(pre, sets);
        if (e2.why) { skipped.push({ name, why: e2.why }); continue; }
        sfz = e2.sfz; tuning = e2;
      } else for (const k of [0, 1]) {
        if (!on(k + 1)) continue;
        const mod = new RegExp(`<Module_${k}>[\\s\\S]*?(<Instrument[^>]*Name="([^"]*)"[^>]*)`).exec(pre);
        if (!mod) continue;
        set = unxml(mod[2]);
        sfz = sets.get(idOf(mod[1])) || has(normPath(`${base}Equator/Samples/${set}/${set}.sfz`));
        if (sfz) { tuning = { semis: coarse(pre, `Sampler ${k + 1}Coarse`), cents: fine(pre, `Sampler ${k + 1}Fine`) }; break; }
      }
      if (!sfz) { skipped.push({ name, why: set ? `its samples (${set}) are not in this pack` : 'a synth sound (no samples)' }); continue; }
      const regions = tuned(playedZones(parseSfz(await zip.text(sfz), dirOf(sfz)), has), tuning);
      if (!regions.length) { skipped.push({ name, why: 'its .sfz names no sample that is here' }); continue; }
      const cat = guessCat(name, tags);
      sounds.push({ pack, name, kind: 'melodic', cat, tags, desc, col: [cols[0] ?? 0xff8a3d, cols[1] ?? cols[0] ?? 0xff3d9a],
        zones: regions.map((r) => ({ f: has(r.sample), lokey: r.lokey, hikey: r.hikey, root: r.root, lovel: r.lovel, hivel: r.hivel,
          tune: r.tune, vol: r.volume, off: r.offset, end: r.end, ls: r.ls, le: r.le })),
        release: regions.find((r) => r.release != null)?.release ?? null });
    } else if (/^multisynth/i.test(engine) && p) {
      const resDir = p + '.resources/', res = zip.names.filter((n) => n.startsWith(resDir) && AUDIO.test(n));
      if (!res.length) { skipped.push({ name, why: 'a synth kit (no samples): the rendered kits have it' }); continue; }
      const pads = kitPads(await zip.text(p), res, name, cols);
      if (!pads.length) { skipped.push({ name, why: 'no pad found its samples' }); continue; }
      const kn = tidy(name);
      sounds.push({ pack, name: kn, kind: 'kit', cat: CAT.DRUMS, tags: '', desc: '', col: [cols[0] ?? 0xff6b3d, cols[1] ?? cols[0] ?? 0xffd23f],
        zones: pads.flatMap((q) => q.files.map((x) => ({ f: x.f, lokey: 36 + q.pad, hikey: 36 + q.pad, root: 36 + q.pad, lovel: x.lovel,
          hivel: x.hivel, tune: 0, vol: 0, pad: q.pad, name: padName(q.name, kn), pcol: q.colour ?? drumColour(q.name) }))) });
    } else skipped.push({ name, why: `${engine || 'this'} sounds are not played here` });
  }
  return { id: pack, name: pack, kind: 'noise', sounds, skipped };
}

// ---------------------------------------------------------------- rendered kits (renders.json) ------------------
async function renderedKits(zip, jsonName, has, zipName) {
  const base = dirOf(jsonName), j = JSON.parse(await zip.text(jsonName));
  const pack = base ? baseOf(base.slice(0, -1)) : zipName;
  const sounds = [], skipped = [];
  for (const [kit, k] of Object.entries(j)) {
    let kn = tidy(kit.replace(/^NOISE\s+/, '')), desc = '';
    const from = /^(.*?)\s+\/\s+(.+)$/.exec(kn);   // (Pack / Kit: the kit's name, its pack said below it)
    if (from) { kn = from[2]; desc = `from ${from[1]}`; }
    const zones = [];
    for (const p of k.pads || []) {
      const f = has(normPath(`${base}${k.folder || kit}/${p.file}`));
      if (!f || !(p.pad >= 1 && p.pad <= 16)) continue;
      const pad = p.pad - 1, part = p.part || baseOf(p.file).replace(/\.\w+$/, '');
      zones.push({ f, lokey: 36 + pad, hikey: 36 + pad, root: 36 + pad, lovel: 0, hivel: 127, tune: 0, vol: 0, pad, name: padName(part, kn), pcol: drumColour(part) });
    }
    if (!zones.length) { skipped.push({ name: kn, why: 'none of its pads is here' }); continue; }
    const c0 = zones[0].pcol, c1 = (zones.find((z) => z.pcol !== c0) || zones[0]).pcol;
    sounds.push({ pack, name: kn, kind: 'kit', cat: CAT.DRUMS, tags: '', desc, col: [c0, c1], zones });
  }
  return { id: pack, name: pack, kind: 'kits', sounds, skipped };
}

// ---------------------------------------------------------------- any .sfz --------------------------------------
async function sfzSounds(zip, list, has, zipName) {
  const sounds = [], skipped = [];
  for (const s of list) {
    const name = baseOf(s).replace(/\.sfz$/i, '');
    const regions = playedZones(parseSfz(await zip.text(s), dirOf(s)), has);
    if (!regions.length) { skipped.push({ name, why: 'its samples are not in the zip' }); continue; }
    sounds.push({ pack: zipName, name, kind: 'melodic', cat: guessCat(name, ''), tags: '', desc: '', col: [0x7199ff, 0x6fe6ff],
      zones: regions.map((r) => ({ f: has(r.sample), lokey: r.lokey, hikey: r.hikey, root: r.root, lovel: r.lovel, hivel: r.hivel,
        tune: r.tune, vol: r.volume, off: r.offset, end: r.end, ls: r.ls, le: r.le })),
      release: regions.find((r) => r.release != null)?.release ?? null });
  }
  return { id: zipName, name: zipName, kind: 'sfz', sounds, skipped };
}

// a zip's packs: [{ id, name, kind, sounds: [{ id, pack, name, kind, cat, tags, desc, col, zones, release }], skipped }]
export async function scanZip(zip, zipName = 'Sounds') {
  const has = finder(zip.names), out = [];
  const mans = zip.names.filter((n) => /\.manifest$/i.test(n));
  const inNoise = (n) => mans.some((m) => n.startsWith(dirOf(m)));
  const sets = await setsById(zip, has);
  for (const m of mans) out.push(await noisePack(zip, m, has, sets));
  for (const r of zip.names.filter((n) => /(^|\/)renders\.json$/i.test(n))) out.push(await renderedKits(zip, r, has, zipName));
  const loose = zip.names.filter((n) => /\.sfz$/i.test(n) && !inNoise(n));
  if (loose.length) out.push(await sfzSounds(zip, loose, has, zipName));
  for (const p of out) {                          // (two sounds of one name in a pack: the second is NAME 2)
    const seen = new Set();
    for (const s of p.sounds) {
      let n = s.name, k = 2;
      while (seen.has(n.toLowerCase())) n = `${s.name} ${k++}`;
      seen.add(n.toLowerCase()); s.name = n; s.id = `${p.id}/${n}`;
    }
  }
  return out;
}

// what an audio file holds, from its first bytes (a FLAC's STREAMINFO, a WAV's fmt and data chunks, an AIFF's COMM):
// { rate, frames, ch, bits }, or null when it is something else (the browser still decodes it, unmeasured)
export function audioInfo(b) {
  const dv = new DataView(b.buffer, b.byteOffset, b.byteLength), tag = (o) => String.fromCharCode(b[o], b[o + 1], b[o + 2], b[o + 3]);
  if (b.length >= 26 && tag(0) === 'fLaC') {
    const rate = (b[18] << 12) | (b[19] << 4) | (b[20] >> 4), ch = ((b[20] >> 1) & 7) + 1, bits = (((b[20] & 1) << 4) | (b[21] >> 4)) + 1;
    const frames = (b[21] & 15) * 4294967296 + dv.getUint32(22);
    return rate ? { rate, frames, ch, bits } : null;
  }
  if (b.length >= 12 && tag(0) === 'RIFF' && tag(8) === 'WAVE') {
    let fmt = null;
    for (let o = 12; o + 8 <= b.length;) {
      const id = tag(o), len = dv.getUint32(o + 4, true);
      if (id === 'fmt ' && o + 24 <= b.length) fmt = { ch: dv.getUint16(o + 10, true), rate: dv.getUint32(o + 12, true), align: dv.getUint16(o + 20, true), bits: dv.getUint16(o + 22, true) };
      if (id === 'data') return fmt && fmt.align ? { rate: fmt.rate, frames: Math.floor(len / fmt.align), ch: fmt.ch, bits: fmt.bits } : null;
      o += 8 + len + (len & 1);
    }
    return null;
  }
  if (b.length >= 12 && tag(0) === 'FORM' && (tag(8) === 'AIFF' || tag(8) === 'AIFC')) {
    for (let o = 12; o + 8 <= b.length;) {
      const id = tag(o), len = dv.getUint32(o + 4);
      if (id === 'COMM' && o + 26 <= b.length) {   // (the rate: an 80-bit float)
        const e = dv.getUint16(o + 16) & 0x7fff, m = dv.getUint32(o + 18);
        return { ch: dv.getUint16(o + 8), frames: dv.getUint32(o + 10), bits: dv.getUint16(o + 14), rate: Math.round(m * Math.pow(2, e - 16383 - 31)) };
      }
      o += 8 + len + (len & 1);
    }
  }
  return null;
}
// a zone's loop in a file that holds `frames`: { ls, le } (frames from the file's start, le past the loop's last), or
// null when it has none or it does not fit. Many sample sets give loop_end as the file's length, one past its last
// frame: that loop ends at the file's end.
export function loopIn(z, frames) {
  if (z.ls == null || z.le == null) return null;
  const off = Math.max(0, Math.min(frames, z.off || 0)), end = z.end != null ? Math.min(frames, z.end + 1) : frames;
  let le = z.le;
  if (le > end && le <= end + 2) le = end;
  return z.ls < off || le <= z.ls + 1 || le > end ? null : { ls: z.ls, le };
}
// a zone's frames of a file that holds `frames` (its offset, end, loop and cap as cut() in library.js takes them)
export function zoneFrames(z, frames) {
  const off = Math.max(0, Math.min(frames, z.off || 0)), L = loopIn(z, frames);
  const end = L ? L.le : z.end != null ? Math.min(frames, z.end + 1) : frames;
  const n = Math.max(0, end - off);
  return z.cap && !L ? Math.min(n, z.cap) : n;
}
// the entries a pack's sounds play
export const packFiles = (p) => [...new Set(p.sounds.flatMap((s) => s.zones.map((z) => z.f)))];

// how a sound goes into a slot of the engine (library.js prepare; tools/packcheck.mjs reports the same): a slot holds
// 512 zones (past that: its firm layer only); its samples as 16-bit PCM stay under budget bytes (past that: mono, then
// the firm layer). meta: each file's [rate, frames, channels] (a file not in it counts as 10 s of stereo).
// -> { zones, mono, bytes, firm, fits }
export const zoneKey = (z) => `${z.f}|${z.off || 0}|${z.end ?? ''}|${z.ls ?? ''}|${z.le ?? ''}`;
const firmLayer = (zs) => { const f = zs.filter((z) => z.lovel <= 100 && z.hivel >= 100); return (f.length ? f : zs).map((z) => ({ ...z, lovel: 0, hivel: 127 })); };
export function pcmBytes(zones, meta, mono) {
  const seen = new Set(); let n = 0;
  for (const z of zones) {
    const k = zoneKey(z); if (seen.has(k)) continue; seen.add(k);
    const m = meta[z.f] || [44100, 441000, 2];
    n += zoneFrames(z, m[1]) * (mono ? 1 : Math.min(2, m[2])) * 2;
  }
  return n;
}
// past the budget: mono, then the firm layer, then long notes that do not loop shortened (to cap frames, faded)
export function slotPlan(zones, meta, budget) {
  let zs = zones, firm = false, mono = false, cap = 0;
  if (zs.length > 512) { zs = firmLayer(zs).slice(0, 512); firm = true; }
  const layered = (x) => x.some((z) => z.lovel > 0 || z.hivel < 127);
  if (pcmBytes(zs, meta, false) > budget) { mono = true; if (pcmBytes(zs, meta, true) > budget && !firm && layered(zs)) { zs = firmLayer(zs); firm = true; } }
  if (pcmBytes(zs, meta, mono) > budget) {
    const capped = (c) => pcmBytes(zs.map((z) => ({ ...z, cap: c })), meta, mono);
    let lo = 22050, hi = 0;                       // (half a second at the least)
    for (const z of zs) hi = Math.max(hi, zoneFrames(z, (meta[z.f] || [0, 441000])[1]));
    if (capped(lo) <= budget) {
      while (hi - lo > 4410) { const mid = (lo + hi) >> 1; if (capped(mid) <= budget) lo = mid; else hi = mid; }
      cap = lo; zs = zs.map((z) => ({ ...z, cap }));
    }
  }
  const bytes = pcmBytes(zs, meta, mono);
  return { zones: zs, mono, firm, cap, bytes, fits: bytes <= budget };
}
