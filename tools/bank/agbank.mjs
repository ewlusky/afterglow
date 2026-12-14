#!/usr/bin/env node
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
// agbank: AFTERGLOW's sample banks made on a computer, from a person's own NOISE packs (or any .sfz), for their own FM-1.
// A bank holds what fits in the FM-1's free flash (about 377 KB): a few instruments, each a handful of zones of a short
// attack and a loop, and drum kits of one-shots, coded with QOA's 3.2 bits a sample. Nothing a bank holds belongs in a
// repository or a build: banks stay on the computer that made them and the FM-1 they were written to.
//
//   node agbank.mjs list PACKS                 the sounds of every NOISE pack under PACKS (a pack's folder, or a folder of
//                                              them): which have their samples, melodic or kit
//   node agbank.mjs build CONFIG.json OUT.agb  a bank of the sounds CONFIG names (below), fitted to the FM-1's flash
//   node agbank.mjs info BANK.agb              what a bank holds (checked as the FM-1 checks it)
//   node agbank.mjs wav BANK.agb DIR           every sample of it as the FM-1 plays it (its loop twice), to listen to
//   node agbank.mjs test OUT.agb               the made-up bank the tests use (sines and noise, nothing of anyone's)
//   node agbank.mjs hosttest BANK.agb          the host simulator's script that writes that bank over USB and plays it
//                                              (app/tests/5_bank.txt is its output: build.sh check keeps them in step)
//   node agbank.mjs stick PACKS OUT [PACK..]   (0.10) the library for a USB stick: OUT/AFTERGLOW/<pack>.agl, every sound
//                                              of every pack (or of the packs named) that has its samples, each at
//                                              every size the FM-1 may need; the FM-1 makes its bank of any of them
//   node agbank.mjs stickinfo LIB.agl          what a library file holds
//   node agbank.mjs sticktest OUT              the made-up library of the tests: OUT/AFTERGLOW/TEST PACK ONE.agl, TWO
//   node agbank.mjs merge OUT.agb CAP LIB.agl N [LIB.agl N ..]   the bank the FM-1 makes of those sounds (sound N of
//                                              each file, counted from 0), fitted to CAP bytes as it fits them
// The bank is written to the FM-1 over USB by send.html (open it in Chrome or Edge); agb.mjs makes the same frames.
//
// CONFIG.json: { "name": "MY NOISE", "packs": "C:\\...\\noise-packs", "capacity": 386304,
//                "sounds": [ "Pack Name/Preset Name", { "sound": "Pack/Preset", "name": "SHORT NAME", "cat": "pad",
//                            "rate": 22050, "zones": 6, "attack": 0.5, "loop": 0.25, "mono": 1, "oct": -12 }, ... ] }
// A sound may also be { "sfz": "path\\to\\file.sfz" }. Needs ffmpeg on the PATH (it decodes the samples).
import { spawnSync } from 'node:child_process'
import { existsSync, mkdirSync, readFileSync, readdirSync, writeFileSync } from 'node:fs'
import { basename, dirname, join, resolve } from 'node:path'
import { fileURLToPath } from 'node:url'
import { pack, read, render, CAT, F, S, D, HEAD, NO_LOOP, CHUNK, hello, begin, data, end, erase, u32 } from './agb.mjs'
import { SLICE } from './qoa.mjs'
import { libraryBytes, readLibrary, fit, merge, mergedName, mergedBytes, AGL_STEPS } from './agl.mjs'

export const CAPACITY = 386304            // the FM-1's bank space (app/app.c: the data area to 0xDC000, then XDATA0 and XDATA1)
const BUILTIN = 31                         // the engine's own sounds (AG_NSOUNDS): a bank's come after them

// ---------------------------------------------------------------- audio in and out --------------------------------
const DECODED = new Map()                   // each file once a rate (a bank is made again at each step while it is too big)
function decodeAudio(path, rate) {          // any file ffmpeg reads -> mono Int16Array at rate
  const key = `${rate}:${path}`
  if (!DECODED.has(key)) DECODED.set(key, decodeOnce(path, rate))
  return DECODED.get(key)
}
function decodeOnce(path, rate) {
  const r = spawnSync('ffmpeg', ['-v', 'error', '-nostdin', '-i', path, '-ac', '1', '-ar', String(rate), '-f', 's16le', '-acodec',
    'pcm_s16le', 'pipe:1'], { maxBuffer: 1 << 30 })
  if (r.error) throw new Error(`ffmpeg: ${r.error.message} (is it installed?)`)
  if (r.status !== 0) throw new Error(`ffmpeg could not read ${path}: ${String(r.stderr).trim()}`)
  const b = r.stdout
  return new Int16Array(b.buffer.slice(b.byteOffset, b.byteOffset + (b.length & ~1)))
}
export function wavBytes(pcm, rate) {
  const b = Buffer.alloc(44 + pcm.length * 2)
  b.write('RIFF', 0); b.writeUInt32LE(36 + pcm.length * 2, 4); b.write('WAVEfmt ', 8); b.writeUInt32LE(16, 16)
  b.writeUInt16LE(1, 20); b.writeUInt16LE(1, 22); b.writeUInt32LE(rate, 24); b.writeUInt32LE(rate * 2, 28)
  b.writeUInt16LE(2, 32); b.writeUInt16LE(16, 34); b.write('data', 36); b.writeUInt32LE(pcm.length * 2, 40)
  for (let i = 0; i < pcm.length; i++) b.writeInt16LE(pcm[i], 44 + 2 * i)
  return b
}

// ---------------------------------------------------------------- loudness (ITU-R BS.1770's K weighting) ---------
function biquad(x, b0, b1, b2, a1, a2) {
  const y = new Float64Array(x.length)
  let x1 = 0, x2 = 0, y1 = 0, y2 = 0
  for (let i = 0; i < x.length; i++) { const v = b0 * x[i] + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2; x2 = x1; x1 = x[i]; y2 = y1; y1 = v; y[i] = v }
  return y
}
function kweight(x, fs) {                   // the shelf and the high-pass, for any rate (the formulas pyloudnorm uses)
  let K = Math.tan(Math.PI * 1681.974450955533 / fs), Vh = Math.pow(10, 3.999843853973347 / 20), Vb = Math.pow(Vh, 0.4996667741545416)
  const Q1 = 0.7071752369554196, a0 = 1 + K / Q1 + K * K
  let y = biquad(x, (Vh + Vb * K / Q1 + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q1 + K * K) / a0, 2 * (K * K - 1) / a0,
    (1 - K / Q1 + K * K) / a0)
  K = Math.tan(Math.PI * 38.13547087602444 / fs)
  const Q2 = 0.5003270373238773, c0 = 1 + K / Q2 + K * K
  return biquad(y, 1 / c0, -2 / c0, 1 / c0, 2 * (K * K - 1) / c0, (1 - K / Q2 + K * K) / c0)
}
export function momentaryMax(pcm, fs) {     // the loudest 400 ms (LUFS of one channel at full scale 1.0)
  const x = Float64Array.from(pcm, (v) => v / 32768), y = kweight(x, fs)
  const w = Math.round(0.4 * fs), hop = Math.round(0.1 * fs)
  let best = -200
  for (let o = 0; o + w <= y.length || o === 0; o += hop) {
    let e = 0; const n = Math.min(w, y.length - o)
    for (let i = 0; i < n; i++) e += y[o + i] * y[o + i]
    const l = -0.691 + 10 * Math.log10(e / w + 1e-20)
    if (l > best) best = l
    if (o + w > y.length) break
  }
  return best
}

// ---------------------------------------------------------------- what a sample does over time ---------------------
const db = (v) => 20 * Math.log10(v + 1e-12)
function envelope(x, rate, hop) {           // RMS over 2 hops, a value a hop
  const h = Math.max(1, Math.round(hop * rate)), n = Math.floor(x.length / h), e = new Float64Array(n)
  for (let k = 0; k < n; k++) { let s = 0; const a = Math.max(0, (k - 1) * h), b = Math.min(x.length, (k + 1) * h); for (let i = a; i < b; i++) s += x[i] * x[i]; e[k] = Math.sqrt(s / Math.max(1, b - a)) }
  return { e, h }
}
// -> { start (sample: the silence before it trimmed), stop (sample: 50 dB down for good), attack (s after start), slope (dB/s) }
export function analyse(x, rate) {
  let pk = 0
  for (let i = 0; i < x.length; i++) { const a = Math.abs(x[i]); if (a > pk) pk = a }
  if (pk < 1) return { start: 0, stop: x.length, attack: 0, slope: 0, peak: 0 }
  let start = 0
  while (start < x.length && Math.abs(x[start]) < pk * 0.00316) start++     // -50 dB
  start = Math.max(0, start - Math.round(0.002 * rate))
  const { e, h } = envelope(x, rate, 0.01)
  let emax = 0, kmax = 0
  for (let k = 0; k < e.length; k++) if (e[k] > emax) { emax = e[k]; kmax = k }
  let kstop = e.length - 1
  while (kstop > kmax && e[kstop] < emax * 0.00316) kstop--
  const stop = Math.min(x.length, (kstop + 2) * h)
  const katk = Math.max(kmax + 5, Math.round((start / h) + 5))                // the peak, then 50 ms
  // the decay: a line through the level (dB) from the attack's end over at most 2 s, while it is within 40 dB of the top
  let n = 0, st = 0, sl = 0, stt = 0, slt = 0
  for (let k = katk; k < e.length && k < katk + 200; k++) {
    if (e[k] < emax * 0.01) break
    const t = k * 0.01, l = db(e[k])
    n++; st += t; sl += l; stt += t * t; slt += t * l
  }
  const slope = n > 10 ? (n * slt - st * sl) / (n * stt - st * st) : 0
  return { start, stop, attack: Math.max(0, katk * h - start) / rate, slope, peak: pk }
}

// a zone's sample made ready: trimmed, its decay taken out (flatten dB/s: the engine's envelope puts it back), looped (or
// faded out), at most keep seconds before the loop. -> { pcm, loop (sample, or -1), gainDb (what was added to fill 16 bits) }
export function prepare(x, rate, o) {
  const a = analyse(x, rate)
  let y = Float64Array.from(x.subarray(a.start, a.stop))
  if (o.flatten && o.flatten < 0) for (let i = 0; i < y.length; i++) y[i] *= Math.pow(10, -o.flatten * (i / rate) / 20)
  const R = (s) => Math.round(s * rate / SLICE) * SLICE                   // seconds -> samples, a whole slice
  let loop = -1
  if (!o.oneshot) {
    const want = Math.max(R(o.loop || 0.25), 4 * SLICE), X = Math.min(R(0.06), want / 2)
    // the loop starts after the attack, but a slow swell (a choir's 7 s) is not kept whole: at most 0.4 s more
    const keep = o.keep ?? 0.5
    let S0 = Math.max(X, R(Math.min(Math.max(keep, a.attack + 0.05), keep + 0.4)))
    if (S0 + want > y.length) S0 = Math.max(X, Math.floor((y.length - want) / SLICE) * SLICE)
    if (S0 >= X && S0 + want <= y.length) {
      // the start and length whose crossfade windows sound most alike (a start a slice either way, the length too)
      let best = -2, bS = S0, bL = want
      for (let dS = -8; dS <= 8; dS++) for (let dL = -10; dL <= 10; dL++) {
        const s0 = S0 + dS * SLICE, ln = want + dL * SLICE
        if (s0 < X || ln < 4 * SLICE || s0 + ln > y.length) continue
        let xy = 0, xx = 0, yy = 0
        for (let i = 0; i < X; i++) { const p = y[s0 - X + i], q = y[s0 + ln - X + i]; xy += p * q; xx += p * p; yy += q * q }
        const c = xy / Math.sqrt(xx * yy + 1e-9)
        if (c > best) { best = c; bS = s0; bL = ln }
      }
      const E = bS + bL, lin = best > 0.7
      for (let i = 0; i < X; i++) {               // the loop's last X samples become the ones before its start
        const t = (i + 0.5) / X, gi = lin ? t : Math.sin(t * Math.PI / 2), go = lin ? 1 - t : Math.cos(t * Math.PI / 2)
        y[E - X + i] = y[E - X + i] * go + y[bS - X + i] * gi
      }
      y = y.subarray(0, E)
      loop = bS
    }
  }
  if (loop < 0) {                                   // a one-shot: at most its length, the end faded (a cut one: its last 30 %)
    const max = R(o.maxlen || 2.0), cut = y.length > max
    if (cut) y = y.subarray(0, max)
    const f = Math.min(y.length, cut ? Math.round(y.length * 0.3) : R(0.02))
    for (let i = 0; i < f; i++) y[y.length - 1 - i] *= i / f
  }
  let pk = 0
  for (let i = 0; i < y.length; i++) pk = Math.max(pk, Math.abs(y[i]))
  const g = pk > 0 ? 29000 / pk : 1
  const pcm = Int16Array.from(y, (v) => Math.max(-32768, Math.min(32767, Math.round(v * g))))
  return { pcm, loop, gainDb: db(g), slope: a.slope, attack: a.attack }
}

// ---------------------------------------------------------------- NOISE packs and .sfz ----------------------------
const xmlattr = (s, name) => { const m = new RegExp(`\\b${name}="([^"]*)"`).exec(s); return m ? unxml(m[1]) : null }
const unxml = (s) => s.replace(/&quot;/g, '"').replace(/&apos;/g, "'").replace(/&lt;/g, '<').replace(/&gt;/g, '>').replace(/&amp;/g, '&')
const NOTE = { c: 0, d: 2, e: 4, f: 5, g: 7, a: 9, b: 11 }
function noteNum(v) {                       // 60, c4, c#4, db4 (sfz: c4 = 60)
  if (v == null) return null
  if (/^-?\d+$/.test(v)) return Number(v)
  const m = /^([a-gA-G])([#b]?)(-?\d+)$/.exec(v.trim())
  if (!m) return null
  return NOTE[m[1].toLowerCase()] + (m[2] === '#' ? 1 : m[2] === 'b' ? -1 : 0) + 12 * (Number(m[3]) + 1)
}
export function parseSfz(text, dir) {       // -> regions [{ sample (path), lokey, hikey, root, lovel, hivel, volume, tune, ... }]
  const out = []
  let global = {}, group = {}, region = null, defPath = '', section = ''
  const t = text.replace(/\/\/[^\n]*/g, ' ').replace(/\/\*[\s\S]*?\*\//g, ' ')
  const tok = /<(\w+)>|([A-Za-z0-9_]+)=/g
  let m, last = null
  const put = (k, v) => {
    const tgt = section === 'region' ? region : section === 'group' ? group : section === 'global' ? global : section === 'control' ? null : null
    if (section === 'control') { if (k === 'default_path') defPath = v.trim() }
    else if (tgt) tgt[k] = v.trim()
  }
  const flush = () => { if (region && region.sample) out.push({ ...global, ...group, ...region }); region = null }
  let pos = 0, pend = null
  while ((m = tok.exec(t))) {
    if (pend) { put(pend, t.slice(pos, m.index)); pend = null }
    if (m[1]) {
      const h = m[1].toLowerCase()
      if (h === 'region') { flush(); region = {}; section = 'region' }
      else { flush(); section = h; if (h === 'group') group = {}; if (h === 'global') global = {} }
    } else { pend = m[2].toLowerCase(); pos = m.index + m[0].length }
    last = m
  }
  if (pend) put(pend, t.slice(pos))
  flush()
  void last
  return out.map((r) => {
    const key = noteNum(r.key), lokey = noteNum(r.lokey) ?? key ?? 0, hikey = noteNum(r.hikey) ?? key ?? 127
    const root = noteNum(r.pitch_keycenter) ?? key ?? lokey
    return { sample: resolve(dir, (defPath + r.sample).replace(/\\/g, '/')), lokey, hikey, root: root - Number(r.transpose || 0),
      lovel: Number(r.lovel ?? 1), hivel: Number(r.hivel ?? 127), volume: Number(r.volume || 0), tune: Number(r.tune || 0),
      offset: Number(r.offset || 0), end: r.end != null ? Number(r.end) : null, release: r.ampeg_release != null ? Number(r.ampeg_release) : null }
  })
}
function argb(s) { const v = parseInt(s, 16); return isNaN(v) ? null : v & 0xffffff }
function readColours(path) {
  if (!path || !existsSync(path)) return []
  return [...readFileSync(path, 'utf8').matchAll(/argb="([0-9a-fA-F]{8})"/g)].map((m) => argb(m[1]))
}
function packsUnder(dir) {                  // every folder (to two levels down) that holds a .manifest
  const out = []
  const look = (d, depth) => {
    let ents = []
    try { ents = readdirSync(d, { withFileTypes: true }) } catch { return }
    if (ents.some((e) => e.isFile() && e.name.toLowerCase().endsWith('.manifest'))) out.push(d)
    if (depth > 0) for (const e of ents) if (e.isDirectory()) look(join(d, e.name), depth - 1)
  }
  look(dir, 2)
  return out
}
// a pack's sounds: { pack, name, kind ('melodic' | 'kit' | 'synth' | 'missing'), sfz, kitdir, colours, tags }
export function packSounds(dir) {
  const man = readdirSync(dir).find((f) => f.toLowerCase().endsWith('.manifest'))
  const text = readFileSync(join(dir, man), 'utf8')
  const pack = xmlattr(/<SoundPack[^>]*>/.exec(text)?.[0] || '', 'name') || basename(dir)
  const out = []
  for (const m of text.matchAll(/<Preset\b[^>]*\/?>/g)) {
    const e = m[0], name = xmlattr(e, 'name'), engine = xmlattr(e, 'engine') || '', path = xmlattr(e, 'path') || ''
    const colours = readColours(xmlattr(e, 'colours') ? join(dir, xmlattr(e, 'colours')) : null)
    const p = join(dir, path), s = { pack, packdir: dir, name, engine, colours, kind: 'synth', tags: '' }
    if (/^equator/i.test(engine) && existsSync(p)) {
      const pre = readFileSync(p, 'utf8')
      s.tags = xmlattr(/<EQUATOR_PRESET[^>]*>/.exec(pre)?.[0] || '', 'tags') || ''
      const on = (k) => { const q = new RegExp(`id="Sampler ${k}Enabled" value="([^"]*)"`).exec(pre); return q ? Number(q[1]) > 0.5 : false }
      for (const k of [0, 1]) {
        if (!on(k + 1)) continue
        const mod = new RegExp(`<Module_${k}>[\\s\\S]*?<Instrument[^>]*Name="([^"]*)"`).exec(pre)
        if (!mod) continue
        const set = unxml(mod[1]), sfz = join(dir, 'Equator', 'Samples', set, set + '.sfz')
        if (existsSync(sfz)) { s.kind = 'melodic'; s.sfz = sfz; s.set = set; break }
        s.kind = 'missing'; s.set = set
      }
    } else if (/^multisynth/i.test(engine) && existsSync(p)) {
      s.kind = 'missing'
      const res = p + '.resources'
      if (existsSync(res)) { s.kind = 'kit'; s.kitdir = res; s.multisynth = p }
    }
    out.push(s)
  }
  return out
}
// a kit's pads (a .Multisynth and its .resources folder): [{ pad (0..15, bottom left first), file, name }]; a 2 x 2
// kit's four patches each on four squares, NOISE's colours (listed from the top left) on the squares
export function kitPads(s) {
  const xml = readFileSync(s.multisynth, 'utf8')
  const files = readdirSync(s.kitdir).filter((f) => /^\d{3} .*\.(wav|flac|aif|aiff)$/i.test(f)).map((f) => {
    const m = /^(\d{3}) (.*?)(?:-(\d+)-(\d+))?\.\w+$/.exec(f)
    return { nnn: Number(m[1]), stem: m[2], lo: m[3] ? Number(m[3]) : 1, hi: m[4] ? Number(m[4]) : 127, file: join(s.kitdir, f) }
  })
  const patches = []
  for (const b of xml.split('<SynthStringState').slice(1)) {
    const idx = /name="SampIndex"\s+val="([^"]*)"/.exec(b), ctx = /name="SampContext"\s+val="([^"]*)"/.exec(b)
    patches.push({ idx: idx ? parseInt(idx[1], 10) : -1, kit: ctx ? /kit/i.test(ctx[1]) : false })
    if (patches.length >= 16) break
  }
  const size = patches.length > 4 ? 4 : patches.length > 0 ? 2 : /2x2/i.test(s.name) ? 2 : 4
  const squares = (j) => size === 4 ? [j] : [0, 1, 4, 5].map((q) => q + (j % 2) * 2 + Math.floor(j / 2) * 8)
  const ncol = s.colours.length, CS = ncol >= 16 ? 4 : ncol >= 4 ? 2 : 0
  const colourOf = (sq) => {
    if (!CS) return null
    const j = CS === 4 ? sq : Math.floor(sq / 8) * 2 + Math.floor((sq % 4) / 2)
    return s.colours[(CS - 1 - Math.floor(j / CS)) * CS + (j % CS)]
  }
  const out = []
  for (let j = 0; j < size * size && j < Math.max(patches.length, size * size); j++) {
    const p = patches[j]
    let group = null
    if (p && p.kit && p.idx >= 0) { const f = files.find((x) => x.nnn === p.idx); if (f) group = f.stem }
    else if (!patches.length) { const stems = [...new Set(files.map((x) => x.stem))]; group = stems[j] ?? null }
    if (!group) continue
    const layers = files.filter((x) => x.stem === group).sort((a, b) => b.hi - a.hi)
    const pick = layers.find((x) => x.lo <= 100 && x.hi >= 100) || layers[0]    // one layer: the one a firm hit plays
    for (const sq of squares(j)) out.push({ pad: sq, file: pick.file, name: group, colour: colourOf(sq) })
  }
  return out
}

// ---------------------------------------------------------------- a sound's wiring ---------------------------------
const CATS = { keys: CAT.KEYS, pluck: CAT.PLUCK, bass: CAT.BASS, lead: CAT.LEAD, pad: CAT.PAD, fx: CAT.FX, drums: CAT.DRUMS }
const FIRST_TAG = { bass: CAT.BASS, pad: CAT.PAD, strings: CAT.PAD, string: CAT.PAD, orchestral: CAT.PAD, vocal: CAT.PAD,
  lead: CAT.LEAD, brass: CAT.LEAD, woodwind: CAT.LEAD, pluck: CAT.PLUCK, mallet: CAT.PLUCK, bells: CAT.PLUCK,
  percussion: CAT.PLUCK, piano: CAT.KEYS, 'synth keys': CAT.KEYS, organ: CAT.KEYS, effect: CAT.FX }
function guessCat(name, tags) {                // a NOISE preset's first tag says what it is (Bass, Pad, Pluck, ...)
  const first = String(tags || '').split(',')[0].trim().toLowerCase()
  if (first in FIRST_TAG) return FIRST_TAG[first]
  const t = `${name} ${tags}`.toLowerCase()
  if (/\bbass|\bsub\b|808/.test(t)) return CAT.BASS
  if (/\bpad|choir|string|ambient|atmos|drone|swell|texture/.test(t)) return CAT.PAD
  if (/\blead|solo|sync|saw lead/.test(t)) return CAT.LEAD
  if (/pluck|guitar|harp|kalimba|marimba|mallet|koto|pizz|bell/.test(t)) return CAT.PLUCK
  if (/\bfx\b|riser|noise|impact|sweep/.test(t)) return CAT.FX
  return CAT.KEYS
}
// the five dimensions as ROLI's own presets mostly wire them (STRIKE level and filter, PRESS swell and vibrato, SLIDE the
// filter, LIFT the release) and three macros named for what they do; in the middle each leaves the sound as it was made
function melodicSound(name, cat, colours, env) {
  return {
    name, cat, kit: 0, mono: env.mono ? 1 : 0, oct: env.oct || 0, col: [colours[0] ?? 0xff8a3d, colours[1] ?? colours[0] ?? 0xff3d9a],
    mac: ['TONE', 'SWELL', 'RELEASE'], ftype: F.LP, cut: 116, res: 0.12, ktrk: 0.25, drive: 0,
    a: 0.002, d: env.d, s: env.s, r: env.r, a2: 0.002, d2: 0.5, s2: 0, r2: 0.3, e2cut: 0, lrate: 0, lvib: 0, lcut: 0,
    gain: env.gain, cho: cat === CAT.PAD ? 0.3 : 0.15, dly: 0.15, rev: cat === CAT.PAD ? 0.45 : 0.3,
    rt: [[S.STRIKE, D.CUT, 0, 28], [S.PRESS, D.CUT, 0, 22], [S.PRESS, D.VIB, 1, 18], [S.SLIDE, D.CUT, 0, 25], [S.LIFT, D.REL, 0, -50],
      [S.M1, D.CUT, 0, 35], [S.M2, D.ATK, 0, 100], [S.M3, D.REL, 0, 70]],
  }
}
function kitSound(name, colours, gain) {
  return { name, cat: CAT.DRUMS, kit: 1, mono: 0, oct: 0, col: [colours[0] ?? 0xff6b3d, colours[1] ?? 0xffd23f],
    mac: ['TONE', 'PUNCH', 'LENGTH'], ftype: F.LP, cut: 128, res: 0, ktrk: 0, drive: 0,
    a: 0.0005, d: 1, s: 1, r: 8, a2: 0.001, d2: 0.5, s2: 0, r2: 0.3, e2cut: 0, lrate: 0, lvib: 0, lcut: 0,
    gain, cho: 0, dly: 0.05, rev: 0.12,
    rt: [[S.STRIKE, D.CUT, 0, 20], [S.PRESS, D.DRIVE, 0, 30], [S.SLIDE, D.CUT, 0, 25], [S.M1, D.CUT, 0, 40], [S.M2, D.DRIVE, 0, 50],
      [S.M3, D.REL, 0, -90]] }
}
const shortName = (s, n = 15) => s.toUpperCase().replace(/[^ -~]/g, ' ').replace(/\s+(4X4|2X2)$/, '').replace(/\s+/g, ' ').trim().slice(0, n).trim()
// a pad's name in 8 letters: the words the kit's own name has left out ("Test Kick" in "Test Kit" -> KICK), without
// numbers and the words sample files carry ("001 Rza Roli Nor-Vin-Kit Kick Sl-01" -> KICK), shortened, whole words
const PAD_DROP = new Set(['ROLI', 'NOR', 'VIN', 'KIT', 'SL', 'STEM', 'NORMAL', 'VINTAGE', 'NOISE', 'BLOCKS', 'SAMPLE', 'DRUM',
  'DRUMS', 'ONESHOT', 'ONE', 'SHOT', 'HIT', 'WAV'])
const PAD_SHORT = { HHC: 'HAT', HHO: 'OPEN HAT', HIHAT: 'HAT', CLOSED: 'CL', OPEN: 'OPEN', GUITAR: 'GTR', PIANO: 'PNO',
  ACOUSTIC: 'AC', CYMBAL: 'CYM', PERCUSSION: 'PERC', TAMBOURINE: 'TAMB', COWBELL: 'COWBL', SHAKER: 'SHAKE', LOUDER: 'LOUD' }
export const padName = (s, kit = '') => {
  const kw = new Set(kit.toUpperCase().split(/[^A-Z0-9]+/).filter(Boolean))
  const w = s.toUpperCase().replace(/[^A-Z0-9 ]/g, ' ').split(/\s+/).filter((x) => x && !/^\d+$/.test(x))
  const keep = (list) => list.filter((x) => !PAD_DROP.has(x)).map((x) => PAD_SHORT[x] ?? x.replace(/(\D)\d+$/, '$1'))
  let own = keep(w.filter((x) => !kw.has(x)))
  if (!own.length) own = keep(w)
  if (!own.length) own = w
  let out = ''
  for (const x of own) { const t = out ? `${out} ${x}` : x; if (t.length > 8) break; out = t }
  return out || (own[0] || '').slice(0, 8)
}

// ---------------------------------------------------------------- a bank planned and fitted ----------------------
// the zones a melodic sound keeps: one velocity layer (the one a firm touch plays), then at most n, the ones nearest to n
// notes spread over what is played (lo..hi: the FM-1's keys and a pad's reach, an octave either way, moved by the sound's
// octave), so a zone is never stretched far where the hands are
export function thinZones(regions, n, lo = 0, hi = 127) {
  const firm = regions.filter((r) => r.lovel <= 100 && r.hivel >= 100)
  let rs = (firm.length ? firm : regions).slice().sort((a, b) => a.root - b.root)
  const seen = new Set()
  rs = rs.filter((r) => { const k = r.root; if (seen.has(k)) return false; seen.add(k); return true })
  if (rs.length > n) {
    const keep = new Set()
    for (let i = 0; i < n; i++) {
      const t = n > 1 ? lo + (hi - lo) * i / (n - 1) : (lo + hi) / 2
      let best = null
      for (const r of rs) if (!keep.has(r) && (!best || Math.abs(r.root - t) < Math.abs(best.root - t))) best = r
      if (best) keep.add(best)
    }
    rs = [...keep].sort((a, b) => a.root - b.root)
  }
  // each kept zone covers the keys half way to its neighbours
  return rs.map((r, i) => ({ ...r, lokey: i ? Math.floor((rs[i - 1].root + r.root) / 2) + 1 : 0,
    hikey: i < rs.length - 1 ? Math.floor((r.root + rs[i + 1].root) / 2) : 127, lovel: 1, hivel: 127 }))
}
// the steps a bank takes, one after another, while it is too big for the flash
const STEPS = [
  { attack: 0.6, loop: 0.3, zones: 8, rate: 22050, low: 22050, kitlen: 1.2, kitrate: 22050 },
  { attack: 0.45, loop: 0.25, zones: 8, rate: 22050, low: 16000, kitlen: 1.0, kitrate: 22050 },
  { attack: 0.35, loop: 0.25, zones: 6, rate: 22050, low: 16000, kitlen: 0.9, kitrate: 22050 },
  { attack: 0.3, loop: 0.22, zones: 6, rate: 16000, low: 16000, kitlen: 0.8, kitrate: 22050 },
  { attack: 0.25, loop: 0.2, zones: 5, rate: 16000, low: 11025, kitlen: 0.7, kitrate: 16000 },
  { attack: 0.2, loop: 0.18, zones: 4, rate: 16000, low: 11025, kitlen: 0.6, kitrate: 16000 },
  { attack: 0.15, loop: 0.15, zones: 3, rate: 11025, low: 11025, kitlen: 0.5, kitrate: 16000 },
]
const bytesFor = (secs, rate) => Math.ceil(secs * rate / SLICE) * 8
// a pad's loop three times a struck sound's and a lead's twice (a short loop on an ensemble flutters); the notes played
const loopFor = (s, st) => s.loop ?? st.loop * (s.cat === CAT.PAD ? 3 : s.cat === CAT.LEAD ? 2 : 1)
const PLAY_LO = 41, PLAY_HI = 84
function estimate(sounds, st) {             // the bytes a plan takes, before anything is decoded (an upper bound)
  let n = HEAD + 1024
  for (const s of sounds) {
    if (s.kind === 'kit') n += s.pads.length * (bytesFor(Math.min(s.kitlen ?? st.kitlen, 2), s.rate ?? st.kitrate) + 72)
    else {
      const z = Math.min(s.zones ?? st.zones, s.regions.length), low = s.cat === CAT.BASS || s.cat === CAT.PAD
      n += z * (bytesFor((s.attack ?? st.attack) + 0.2 + loopFor(s, st) + 0.1, s.rate ?? (low ? st.low : st.rate)) + 72) + 184
    }
  }
  return n
}
function resolveSound(entry, packsDir, cache) {
  const e = typeof entry === 'string' ? { sound: entry } : entry
  if (e.sfz) {
    const f = resolve(e.sfz)
    return { ...e, kind: 'melodic', name: e.name || basename(f, '.sfz'), sfz: f, colours: readColours(f.replace(/\.sfz$/i, '.colours')), tags: '' }
  }
  const [packName, ...rest] = e.sound.split('/'), preset = rest.join('/')
  if (!cache.list) cache.list = packsUnder(packsDir).flatMap(packSounds)
  const s = cache.list.find((x) => (x.pack.toLowerCase() === packName.toLowerCase() || basename(x.packdir).toLowerCase() === packName.toLowerCase()) &&
    x.name.toLowerCase() === preset.toLowerCase())
  if (!s) throw new Error(`no sound "${e.sound}" in the packs under ${packsDir}`)
  if (s.kind !== 'melodic' && s.kind !== 'kit') throw new Error(`"${e.sound}" has no samples here (${s.kind})`)
  return { ...s, ...e }
}
export function build(config, log = console.log) {
  const cap = config.capacity || CAPACITY, cache = {}
  const sounds = config.sounds.map((e) => {
    const s = resolveSound(e, config.packs || '.', cache)
    if (s.kind === 'kit') s.pads = kitPads(s)
    else s.regions = parseSfz(readFileSync(s.sfz, 'utf8'), dirname(s.sfz))
    s.cat = typeof e.cat === 'string' ? CATS[e.cat.toLowerCase()] ?? CAT.KEYS : s.kind === 'kit' ? CAT.DRUMS : guessCat(s.name, s.tags)
    return s
  })
  // the estimate is an upper bound (a kit's pads are mostly shorter than their longest): from two steps before the first
  // it allows, made for real until one fits
  let st = STEPS.findIndex((p) => estimate(sounds, p) <= cap)
  st = st < 0 ? STEPS.length - 1 : Math.max(0, st - 2)
  for (; st < STEPS.length; st++) {
    const r = make(sounds, STEPS[st], config.name || 'MY BANK', log)
    if (r.bytes.length <= cap) { log(`fitted at step ${st + 1} of ${STEPS.length}: ${r.bytes.length} of ${cap} bytes`); return r }
    log(`step ${st + 1}: ${r.bytes.length} bytes, more than ${cap}: smaller`)
  }
  throw new Error('these sounds do not fit even at the smallest step: fewer sounds')
}
function make(sounds, st, name, log) {
  const bank = { name: shortName(name, 31), sounds: [], samples: [] }
  for (const s of sounds) {
    if (s.kind === 'kit') {
      const rate = s.rate ?? st.kitrate, byFile = new Map(), zones = []
      let mm = -200
      for (const p of s.pads) {
        let si = byFile.get(p.file)
        if (si === undefined) {
          const x = decodeAudio(p.file, rate), w = prepare(x, rate, { oneshot: true, maxlen: s.kitlen ?? st.kitlen })
          si = bank.samples.length
          bank.samples.push({ pcm: w.pcm, rate, loop: -1, gainDb: w.gainDb })
          byFile.set(p.file, si)
          mm = Math.max(mm, momentaryMax(w.pcm, rate) - w.gainDb)
        }
        const c = p.colour ?? 0x373744
        zones.push({ lokey: 36 + p.pad, hikey: 36 + p.pad, root: 36 + p.pad, tune: 0, gain: -4 * bank.samples[si].gainDb, sample: si,
          col: [c >> 16, (c >> 8) & 255, c & 255], name: padName(p.name, s.name) })
      }
      zones.sort((a, b) => a.lokey - b.lokey)
      // the loudest pad's 400 ms at -12 LUFS through the engine (a middle strike's -3 dB, both channels +3 dB)
      const gain = Math.min(8, Math.pow(10, (-12 - mm) / 20))
      bank.sounds.push({ ...kitSound(shortName(s.name), s.colours, gain), zones })
      log(`  ${shortName(s.name)}: kit, ${zones.length} pads, ${byFile.size} samples at ${rate} Hz`)
    } else {
      const low = s.cat === CAT.BASS || s.cat === CAT.PAD, rate = s.rate ?? (low ? st.low : st.rate)
      const regs = thinZones(s.regions, s.zones ?? st.zones, PLAY_LO + (s.oct || 0), PLAY_HI + (s.oct || 0))
      // first the decay: a struck sound (falling 1.5 dB a second or more) is flattened and its envelope decays instead
      const raw = regs.map((r) => {
        let x = decodeAudio(r.sample, rate)
        if (r.offset || r.end != null) x = x.subarray(Math.round(r.offset * rate / 44100), r.end != null ? Math.round(r.end * rate / 44100) : x.length)
        return { r, x, a: analyse(x, rate) }
      })
      const slopes = raw.map((q) => q.a.slope).sort((a, b) => a - b), slope = slopes[Math.floor(slopes.length / 2)] || 0
      const struck = slope < -1.5
      const env = { d: struck ? Math.min(30, Math.max(0.3, -21.7 / slope)) : 1, s: struck ? 0 : 1,
        r: Math.min(4, Math.max(0.08, raw.find((q) => q.r.release != null)?.r.release ?? (s.cat === CAT.PAD ? 1.2 : 0.4))),
        mono: s.mono, oct: s.oct }
      const zones = []
      let mm = -200, mid = Math.floor(raw.length / 2)
      raw.forEach((q, i) => {
        const w = prepare(q.x, rate, { keep: s.attack ?? st.attack, loop: loopFor(s, st), flatten: struck ? slope : 0 })
        const si = bank.samples.length
        bank.samples.push({ pcm: w.pcm, rate, loop: w.loop })
        zones.push({ lokey: q.r.lokey, hikey: q.r.hikey, root: Math.max(0, Math.min(127, Math.round(q.r.root))), lovel: 1, hivel: 127,
          tune: q.r.tune, gain: 4 * (q.r.volume - w.gainDb), sample: si, col: [0, 0, 0], name: '' })
        if (i === mid) mm = momentaryMax(w.pcm, rate) - w.gainDb + q.r.volume
      })
      env.gain = Math.min(8, Math.pow(10, (-11 - 3 + 3 - mm) / 20))
      const nm = shortName(s.name)
      bank.sounds.push({ ...melodicSound(nm, s.cat, s.colours, env), zones })
      log(`  ${nm}: ${Object.keys(CATS)[s.cat]}, ${zones.length} of ${s.regions.length} zones at ${rate} Hz, ${struck ? `struck (${slope.toFixed(1)} dB/s, decay ${env.d.toFixed(1)} s)` : 'held'}`)
    }
  }
  const r = pack(bank)
  return { bytes: r.bytes, bank }
}

// ---------------------------------------------------------------- the library for a USB stick (0.10) ------------
// each sound of a pack, alone, at every step (a one-sound bank a step): the FM-1 picks the steps that fit (agl.mjs fit)
function readySound(s) {                    // as build() makes a sound ready
  if (s.kind === 'kit') s.pads = kitPads(s)
  else s.regions = parseSfz(readFileSync(s.sfz, 'utf8'), dirname(s.sfz))
  s.cat = s.kind === 'kit' ? CAT.DRUMS : guessCat(s.name, s.tags)
  return s
}
const safeFile = (s) => s.replace(/[\\/:*?"<>|]/g, ' ').replace(/\s+/g, ' ').trim() || 'PACK'
export function packLibrary(dir, log = console.log) {
  const all = packSounds(dir), sounds = []
  let pack = all[0]?.pack || basename(dir)
  for (const s0 of all) {
    if (s0.kind !== 'melodic' && s0.kind !== 'kit') continue
    try {
      const s = readySound({ ...s0 })
      if (s.kind === 'kit' && !s.pads.length) throw new Error('no pads')
      if (s.kind !== 'kit' && !s.regions.length) throw new Error('no regions')
      const variants = []
      for (let st = 0; st < STEPS.length && st < AGL_STEPS; st++) variants.push(make([s], STEPS[st], shortName(s.name), () => {}).bytes)
      const one = read(variants[0]).sounds[0]
      sounds.push({ name: shortName(s.name), cat: one.cat, kit: one.kit, col: one.col, variants })
      log(`  ${shortName(s.name)}: ${variants.map((v) => v.length).join(' ')} bytes`)
    } catch (e) {
      log(`  ${s0.name}: left out (${e.message})`)
    }
    DECODED.clear()                         // (a pack's samples are not kept: the next sound's are others)
  }
  return sounds.length ? { name: shortName(pack, 31), file: safeFile(pack) + '.agl', bytes: libraryBytes(shortName(pack, 31), sounds) } : null
}
export function stickLibrary(packsDir, out, only = [], log = console.log) {
  const dir = join(out, 'AFTERGLOW')
  mkdirSync(dir, { recursive: true })
  const want = only.map((x) => x.toLowerCase())
  let n = 0
  for (const d of packsUnder(packsDir)) {
    if (want.length && !want.includes(basename(d).toLowerCase())) continue
    log(`${basename(d)}:`)
    const L = packLibrary(d, log)
    if (!L) { log('  (no sound with its samples)'); continue }
    writeFileSync(join(dir, L.file), L.bytes)
    log(`  -> ${join(dir, L.file)}: ${L.bytes.length} bytes`)
    n++
  }
  return n
}

// the made-up library of the tests: two packs of computed sounds, each at a few steps (nothing recorded)
export function testLibrary() {
  const tone = (period, rate, n, loopAt, amp = 26000) => {
    const x = new Int16Array(n)
    for (let i = 0; i < n; i++) {
      const p = 2 * Math.PI * i / period, env = i < loopAt ? 1 - 0.3 * i / loopAt : 0.7
      x[i] = Math.round(amp * env * (0.8 * Math.sin(p) + 0.2 * Math.sin(2 * p)) * Math.min(1, i / 40))
    }
    return x
  }
  const ring = (rate, secs, hz, k) => { const n = Math.round(secs * rate), x = new Int16Array(n); for (let i = 0; i < n; i++) x[i] = Math.round(Math.sin(2 * Math.PI * hz * i / rate) * Math.exp(-k * i / rate) * 28000); return x }
  let seed = 777
  const rnd = () => { seed = (seed * 1103515245 + 12345) >>> 0; return ((seed >>> 8) / 8388608) - 1 }
  const hit = (rate, secs, f) => { const n = Math.round(secs * rate), x = new Int16Array(n); for (let i = 0; i < n; i++) x[i] = Math.round(Math.max(-1, Math.min(1, f(i / rate))) * 30000); return x }
  const env = { d: 1, s: 1, r: 0.3, gain: 0.5 }
  // a tone of two zones: at 22050 Hz (periods of 100 and 50 samples), or at 11025 (50 and 25): loops of whole periods
  const toneBank = (rate) => {
    const k = rate / 22050, A = Math.round(3300 * k / SLICE) * SLICE, LP = 4400 * k    // (a loop starts on a slice)
    return pack({ name: 'V', sounds: [{ ...melodicSound('TEST TONE', CAT.KEYS, [0x3d8bff, 0xff8a3d], env),
      zones: [{ lokey: 0, hikey: 62, root: 57, tune: 4, gain: 0, sample: 0 }, { lokey: 63, hikey: 127, root: 69, tune: 4, gain: 0, sample: 1 }] }],
    samples: [{ pcm: tone(100 * k, rate, A + LP, A), rate, loop: A }, { pcm: tone(50 * k, rate, A + LP, A), rate, loop: A }] }).bytes
  }
  // a long held pad of one zone (0.8 s, then a loop of about 1.2 s: whole periods and whole slices), at 22050, 16000 and
  // 11025 Hz (periods of 80, 58 and 40 samples)
  const gcd = (a, b) => (b ? gcd(b, a % b) : a)
  const padBank = (rate, period) => {
    const at = Math.round(0.8 * rate / SLICE) * SLICE, L = period * SLICE / gcd(period, SLICE), len = Math.round(1.2 * rate / L) * L
    return pack({ name: 'V', sounds: [{ ...melodicSound('TEST PAD', CAT.PAD, [0x9d6bff, 0x6bffd0], { ...env, r: 1.2 }), zones: [{ lokey: 0, hikey: 127, root: 60, tune: 0, gain: 0, sample: 0 }] }],
      samples: [{ pcm: tone(period, rate, at + len, at, 20000), rate, loop: at }] }).bytes
  }
  const kitBank = () => {
    const R = 11025
    let ph = 0
    const sm = [hit(R, 0.3, (t) => { ph += 2 * Math.PI * (50 + 120 * Math.exp(-t * 30)) / R; return Math.sin(ph) * Math.exp(-t * 9) }),
      hit(R, 0.2, (t) => (0.6 * rnd() + 0.4 * Math.sin(2 * Math.PI * 190 * t)) * Math.exp(-t * 18)),
      hit(R, 0.06, (t) => 0.5 * rnd() * Math.exp(-t * 60)), hit(R, 0.8, (t) => Math.sin(2 * Math.PI * 441 * t) * Math.exp(-t * 4))]
    const pads = [[36, 'KICK', [255, 107, 61]], [38, 'SNARE', [255, 210, 63]], [42, 'HAT', [123, 255, 224]], [49, 'LONG', [181, 123, 255]]]
    return pack({ name: 'V', sounds: [{ ...kitSound('TEST KIT', [0xff6b3d, 0xffd23f], 0.6),
      zones: pads.map(([k, n, c], i) => ({ lokey: k, hikey: k, root: k, tune: 0, gain: 0, sample: i, col: c, name: n })) }],
    samples: sm.map((pcm) => ({ pcm, rate: R, loop: -1 })) }).bytes
  }
  const bellBank = (rate) => pack({ name: 'V', sounds: [{ ...melodicSound('TEST BELL', CAT.PLUCK, [0xffd23f, 0xff3d9a], { ...env, d: 1.5, s: 0 }),
    zones: [{ lokey: 0, hikey: 127, root: 69, tune: 0, gain: 0, sample: 0 }] }], samples: [{ pcm: ring(rate, 1.0, 440, 3), rate, loop: -1 }] }).bytes
  const one = (name, cat, kit, col, byStep) => ({ name, cat, kit, col, variants: Array.from({ length: AGL_STEPS }, (_, i) => byStep[i] || null) })
  const L1 = libraryBytes('TEST PACK ONE', [
    one('TEST TONE', CAT.KEYS, 0, [0x3d8bff, 0xff8a3d], { 0: toneBank(22050), 3: toneBank(11025) }),
    one('TEST KIT', CAT.DRUMS, 1, [0xff6b3d, 0xffd23f], { 0: kitBank() }),
    one('TEST PAD', CAT.PAD, 0, [0x9d6bff, 0x6bffd0], { 0: padBank(22050, 80), 2: padBank(16000, 58), 5: padBank(11025, 40) })])
  const L2 = libraryBytes('TEST PACK TWO', [one('TEST BELL', CAT.PLUCK, 0, [0xffd23f, 0xff3d9a], { 0: bellBank(22050), 1: bellBank(22050), 4: bellBank(11025) })])
  return [{ file: 'TEST PACK ONE.agl', bytes: L1 }, { file: 'TEST PACK TWO.agl', bytes: L2 }]
}
function stickInfo(bytes) {
  const L = readLibrary(bytes), CN = Object.keys(CATS)
  const lines = [`${L.name}: ${bytes.length} bytes, ${L.sounds.length} sounds`]
  for (const s of L.sounds) lines.push(`  ${s.name.padEnd(15)} ${CN[s.cat] || '?'}${s.kit ? ' kit' : ''}: ${s.vars.map((v) => v ? v.bytes : '-').join(' ')}`)
  return lines.join('\n')
}

// ---------------------------------------------------------------- the made-up bank of the tests --------------------
// TEST TONE: two zones (A3 and A4) of a tone whose period is a whole number of samples, so a loop of whole periods is
// seamless; TEST KIT: four one-shots (a kick, a snare, a hat, a long ring). Everything computed, nothing recorded.
export function testBank() {
  let seed = 12345
  const rnd = () => { seed = (seed * 1103515245 + 12345) >>> 0; return ((seed >>> 8) / 8388608) - 1 }
  const tone = (period, rate, n, loopAt) => {
    const x = new Int16Array(n)
    for (let i = 0; i < n; i++) {
      const p = 2 * Math.PI * i / period, env = i < loopAt ? 1 - 0.3 * i / loopAt : 0.7
      x[i] = Math.round(26000 * env * (0.8 * Math.sin(p) + 0.2 * Math.sin(2 * p)) * Math.min(1, i / 40))
    }
    return x
  }
  const R1 = 22050, A = 3300, LP = 4400              // 0.15 s, then a loop of 0.2 s (44 periods of 100 samples, 88 of 50)
  const samples = [{ pcm: tone(100, R1, A + LP, A), rate: R1, loop: A }, { pcm: tone(50, R1, A + LP, A), rate: R1, loop: A }]
  const R2 = 11025, one = (secs, f) => { const n = Math.round(secs * R2), x = new Int16Array(n); for (let i = 0; i < n; i++) x[i] = Math.round(Math.max(-1, Math.min(1, f(i / R2, i))) * 30000); return x }
  let ph = 0
  samples.push({ rate: R2, loop: -1, pcm: one(0.3, (t) => { ph += 2 * Math.PI * (50 + 120 * Math.exp(-t * 30)) / R2; return Math.sin(ph) * Math.exp(-t * 9) }) })
  samples.push({ rate: R2, loop: -1, pcm: one(0.2, (t) => (0.6 * rnd() + 0.4 * Math.sin(2 * Math.PI * 190 * t)) * Math.exp(-t * 18)) })
  let hp = 0
  samples.push({ rate: R2, loop: -1, pcm: one(0.06, (t) => { const v = rnd(), y = v - hp; hp = v; return 0.5 * y * Math.exp(-t * 60) }) })
  samples.push({ rate: R2, loop: -1, pcm: one(0.8, (t) => Math.sin(2 * Math.PI * 441 * t) * Math.exp(-t * 4)) })
  const env = { d: 1, s: 1, r: 0.3, gain: 0.5 }
  const toneS = { ...melodicSound('TEST TONE', CAT.KEYS, [0x3d8bff, 0xff8a3d], env),
    zones: [{ lokey: 0, hikey: 62, root: 57, tune: 4, gain: 0, sample: 0 }, { lokey: 63, hikey: 127, root: 69, tune: 4, gain: 0, sample: 1 }] }
  const pads = [[36, 'KICK', [255, 107, 61]], [38, 'SNARE', [255, 210, 63]], [42, 'HAT', [123, 255, 224]], [49, 'LONG', [181, 123, 255]]]
  const kitS = { ...kitSound('TEST KIT', [0xff6b3d, 0xffd23f], 0.6),
    zones: pads.map(([k, n, c], i) => ({ lokey: k, hikey: k, root: k, tune: 0, gain: 0, sample: 2 + i, col: c, name: n })) }
  return pack({ name: 'TEST BANK', sounds: [toneS, kitS], samples }).bytes
}

// ---------------------------------------------------------------- the host simulator's test ----------------------
const hx = (a) => a.map((b) => b.toString(16).toUpperCase().padStart(2, '0')).join(' ')
export function hostTest(bytes, file = 'build/test.agb') {
  const b = read(bytes), L = []
  const say = (...s) => L.push(...s)
  const ans = (cmd, ...body) => hx([0xf0, 0x7d, 0x41, 0x47, cmd, ...body, 0xf7])
  const ask = (f, a) => say('sysex_out', `sysex ${hx(f)}`, `expect_sysex ${a}`)
  const none = ans(0x11, 1, 0, ...u32(CAPACITY), ...u32(0), ...u32(0), 0, BUILTIN)
  say('# AFTERGLOW FM-1 in the host simulator: a sample bank written over USB as the computer writes one, played, kept',
    '# after a restart; a write cut short leaves none; one with a byte changed is refused; ERASE. Made by',
    `# "node tools/bank/agbank.mjs hosttest" from its made-up test bank (${b.total} bytes: ${b.sounds.map((s) => s.name).join(', ')}),`,
    `# which build.sh writes to ${file} first; build.sh check keeps this file and the tool in step.`,
    'wait 700', 'master 4096', 'expect bank_sounds 0',
    '# HELLO: no bank yet, room for 386304 bytes, 31 sounds of its own')
  ask(hello(), none)
  say('# a bank too big for the flash is refused before anything is erased')
  ask([0xf0, 0x7d, 0x41, 0x47, 2, ...u32(CAPACITY + 8), ...u32(0), 0xf7], ans(0x12, 2))
  say('# BEGIN, the data a frame at a time (each answered with its offset), END: the FM-1 checks it whole and plays it')
  ask(begin(bytes), ans(0x12, 0))
  say('expect bank_writing 1')
  for (let off = 0; off < bytes.length; off += CHUNK) ask(data(bytes, off, Math.min(CHUNK, bytes.length - off)), ans(0x13, ...u32(off), 0))
  ask(end(), ans(0x14, 0, b.sounds.length))
  say(`expect bank_sounds ${b.sounds.length}`, `expect bank_total ${b.total}`, 'expect bank_writing 0')
  ask(hello(), ans(0x11, 1, 0, ...u32(CAPACITY), ...u32(b.total), ...u32(b.crc), b.sounds.length, BUILTIN, ...[...b.name].map((c) => c.charCodeAt(0))))
  say('# track 1 plays the bank\'s first sound (PRESET past the 31 built-in ones): a sample voice; C4 is its low zone, A4',
    '# its high one',
    'wav bank.wav', 'peakreset', `turn PRESET ${BUILTIN}`, `expect sound0 ${BUILTIN}`, 'shot bank.png',
    'key 7 down 100', 'wait 400', 'expect live 1', 'expect smp_live 1', 'expect vnote 60', 'expect peak_db_max >-30', 'key 7 up', 'wait 1500',
    'expect live 0', 'key 11 down 100', 'wait 300', 'expect smp_live 1', 'key 11 up', 'wait 1500',
    '# track 4 plays the bank\'s kit: its pads from C1, the keys from the kick; the LONG pad rings to its sample\'s end',
    'tap EDIT', `turn PRESET ${BUILTIN + 1 - 28}`, `expect sound3 ${BUILTIN + 1}`, 'key 0 down 110', 'wait 30', 'expect smp_live 1',
    'expect vnote 36', 'key 0 up', 'wait 600', 'expect live 0', 'key 13 down 110', 'wait 30', 'key 13 up', 'wait 600', 'expect smp_live 1',
    'wait 700', 'expect live 0', 'wavstop',
    '# SAVE keeps the tracks on the bank\'s sounds; a restart finds the bank again (checked whole) and them on it',
    'tap SAVE', 'wait 300', 'reboot', 'wait 700', `expect bank_sounds ${b.sounds.length}`, `expect sound0 ${BUILTIN}`, `expect sound3 ${BUILTIN + 1}`,
    '# BEGIN while the bank plays: busy until its voices are let go, then the bank is gone; END with nothing written:',
    '# damaged, not kept, the tracks on sounds that are there; a restart finds no bank (the header went first)')
  ask(begin(bytes), ans(0x12, 7))
  say('wait 20')
  ask(begin(bytes), ans(0x12, 0))
  say('expect bank_sounds 0')
  ask(end(), ans(0x14, 5, 0))
  say(`expect sound0 ${BUILTIN - 1}`, 'reboot', 'wait 700', 'expect bank_sounds 0', `expect sound0 ${BUILTIN - 1}`,
    '# the bank put straight into the flash: a restart plays it again (the saved tracks back on its sounds)',
    `data ${file} 0x97000`, 'reboot', 'wait 700', `expect bank_sounds ${b.sounds.length}`, `expect sound0 ${BUILTIN}`)
  let k = b.total - 1                         // a byte of the last sample (one that is not 0) changed in the flash
  while (k > HEAD && bytes[k] === 0) k--
  say('# a byte of it changed: the next start refuses it, and the tracks play sounds that are there',
    `data_write 0x${(0x97000 + k).toString(16)} 00`, 'reboot', 'wait 700', 'expect bank_sounds 0', `expect sound0 ${BUILTIN - 1}`,
    '# ERASE: no bank (and none after a restart)')
  ask(erase(), ans(0x15, 0))
  say('reboot', 'wait 700', 'expect bank_sounds 0')
  ask(hello(), none)
  say('# DATA without BEGIN is refused')
  ask(data(bytes, 0, 8), ans(0x13, ...u32(0), 1))
  return L.join('\n') + '\n'
}

// ---------------------------------------------------------------- the command line ------------------------------
function info(bytes) {
  const b = read(bytes), CN = Object.keys(CATS)
  const lines = [`${b.name}: ${b.total} bytes (crc ${b.crc.toString(16)}), ${b.sounds.length} sounds, ${b.zones.length} zones, ${b.samples.length} samples`]
  for (const s of b.sounds) {
    const zs = b.zones.slice(s.zone0, s.zone0 + s.nzones)
    let secs = 0, by = 0
    for (const z of new Set(zs.map((z) => z.sample))) { const m = b.samples[z]; secs += m.slices * 20 / m.rate; by += m.slices * 8 }
    lines.push(`  ${s.name.padEnd(15)} ${CN[s.cat] || '?'}${s.kit ? ' kit' : ''}, ${s.nzones} zones, ${secs.toFixed(2)} s of sample, ${by} bytes, gain ${s.gain.toFixed(2)}, decay ${s.s ? 'held' : s.d.toFixed(1) + ' s'}, release ${s.r.toFixed(2)} s`)
    for (const z of zs) {
      const m = b.samples[z.sample]
      lines.push(`      keys ${z.lokey}-${z.hikey} root ${z.root}${z.tune ? (z.tune > 0 ? '+' : '') + z.tune + 'c' : ''} ${(z.gain / 4).toFixed(1)} dB ${z.name ? z.name.padEnd(8) + ' ' : ''}sample ${z.sample}: ${(m.slices * 20 / m.rate).toFixed(2)} s at ${m.rate}${m.loop === NO_LOOP ? ', one-shot' : `, loop from ${(m.loop * 20 / m.rate).toFixed(2)} s`}`)
    }
  }
  return lines.join('\n')
}
async function main(argv) {
  const [cmd, a, b] = argv
  if (cmd === 'test' && a) { const x = testBank(); writeFileSync(a, x); console.log(`${a}: ${x.length} bytes`); return }
  if (cmd === 'hosttest' && a) { process.stdout.write(hostTest(new Uint8Array(readFileSync(a)))); return }
  if (cmd === 'info' && a) { console.log(info(new Uint8Array(readFileSync(a)))); return }
  if (cmd === 'wav' && a && b) {
    const bytes = new Uint8Array(readFileSync(a)), k = read(bytes)
    mkdirSync(b, { recursive: true })
    k.samples.forEach((m, i) => writeFileSync(join(b, `sample-${String(i).padStart(3, '0')}.wav`), wavBytes(render(bytes, m, 2), m.rate)))
    console.log(`${k.samples.length} samples in ${b}`); return
  }
  if (cmd === 'list' && a) {
    for (const d of packsUnder(a)) for (const s of packSounds(d)) console.log(`${s.pack}/${s.name}\t${s.kind}${s.set ? `\t${s.set}` : ''}${s.tags ? `\t[${s.tags}]` : ''}`)
    return
  }
  if (cmd === 'stick' && a && b) {
    const n = stickLibrary(a, b, argv.slice(3))
    console.log(`${n} library files in ${join(b, 'AFTERGLOW')}`); return
  }
  if (cmd === 'stickinfo' && a) { console.log(stickInfo(new Uint8Array(readFileSync(a)))); return }
  if (cmd === 'sticktest' && a) {
    const dir = join(a, 'AFTERGLOW')
    mkdirSync(dir, { recursive: true })
    for (const L of testLibrary()) { writeFileSync(join(dir, L.file), L.bytes); console.log(`${join(dir, L.file)}: ${L.bytes.length} bytes`) }
    return
  }
  if (cmd === 'merge' && a && b && argv.length >= 5) {
    const libs = [], picks = []
    for (let i = 3; i + 1 < argv.length; i += 2) {
      const lib = new Uint8Array(readFileSync(argv[i])), L = readLibrary(lib), k = Number(argv[i + 1])
      if (!L.sounds[k]) throw new Error(`${argv[i]} has no sound ${k}`)
      libs.push(L.name); picks.push({ lib, sound: k, vars: L.sounds[k].vars })
    }
    const steps = fit(picks, Number(b))
    if (!steps) throw new Error(`these sounds do not fit ${b} bytes even at their smallest`)
    const bank = merge(picks.map((p, i) => ({ ...p, step: steps[i] })), mergedName(libs))
    writeFileSync(a, bank)
    console.log(`${a}: ${bank.length} bytes, steps ${steps.map((x) => x + 1).join(' ')}`)
    return
  }
  if (cmd === 'build' && a && b) {
    const cfg = JSON.parse(readFileSync(a, 'utf8'))
    const r = build(cfg)
    writeFileSync(b, r.bytes)
    console.log(info(r.bytes))
    return
  }
  console.error('agbank list PACKS | build CONFIG.json OUT.agb | info BANK.agb | wav BANK.agb DIR | test OUT.agb | hosttest BANK.agb |\n' +
    '       stick PACKS OUT [PACK ..] | stickinfo LIB.agl | sticktest OUT | merge OUT.agb CAP LIB.agl N [LIB.agl N ..]')
  process.exitCode = 2
}
if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  main(process.argv.slice(2)).catch((e) => { console.error(`agbank: ${e.message}`); process.exitCode = 1 })
}
