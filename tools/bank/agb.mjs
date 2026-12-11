// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
// AFTERGLOW's sample banks, the PC's half: the file (app/ag_bank.h says the format: keep the two in step) and the SysEx
// that writes one into the FM-1 (app/app.c, gw_bank_sysex).
import { encode, decode } from './qoa.mjs'

export const MAGIC = 0x31424741, VERSION = 1, HEAD = 64, SOUND = 184, ZONE = 24, SAMPLE = 48
export const MAX_SOUNDS = 16, MAX_ZONES = 512, MAX_SAMPLES = 512, NO_LOOP = 0xffffffff
// the engine's enums (app/ag_sounds.h, app/ag_engine.h)
export const CAT = { KEYS: 0, PLUCK: 1, BASS: 2, LEAD: 3, PAD: 4, FX: 5, DRUMS: 6 }
export const F = { OFF: 0, LP: 1, LP24: 2, BP: 3, HP: 4 }
export const L = { SINE: 0, TRI: 1, SQR: 2, SH: 3, SAW: 4 }
export const S = { STRIKE: 0, PRESS: 1, SLIDE: 2, LIFT: 3, M1: 4, M2: 5, M3: 6, KEY: 7, RAND: 8, ENV2: 9, LFO: 10, GLIDE: 11 }
export const D = { NONE: 0, CUT: 1, RES: 2, PITCH: 3, FINE: 4, MIX: 5, FM: 6, POS: 7, LEVEL: 8, DRIVE: 9, NOISE: 10, SUB: 11,
  VIB: 12, TREM: 13, LRATE: 14, LDEPTH: 15, ATK: 16, DEC: 17, REL: 18, E2: 19, DET: 20, PAN: 21, SPACE: 22, GLIDE: 23 }

const CRC = (() => {
  const t = new Uint32Array(256)
  for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; t[n] = c >>> 0 }
  return t
})()
export function crc32(b, from = 0, to = b.length, crc = 0) {      // zlib's
  crc = ~crc >>> 0
  for (let i = from; i < to; i++) crc = CRC[(crc ^ b[i]) & 255] ^ (crc >>> 8)
  return ~crc >>> 0
}

function text(dv, off, s, n) {                                   // ASCII, 0-filled (0-ended when shorter than n)
  const t = String(s || '')
  for (let i = 0; i < n; i++) dv.setUint8(off + i, i < t.length ? t.charCodeAt(i) & 0x7f : 0)
}
const SOUND_FLOATS = ['cut', 'res', 'ktrk', 'drive', 'a', 'd', 's', 'r', 'a2', 'd2', 's2', 'r2', 'e2cut', 'lrate', 'lvib', 'lcut',
  'gain', 'cho', 'dly', 'rev']
export const SOUND_DEFAULTS = { cat: CAT.KEYS, kit: 0, mono: 0, oct: 0, ftype: F.OFF, lshape: L.SINE, col: [0xffffff, 0x808080],
  mac: ['', '', ''], cut: 132, res: 0, ktrk: 0, drive: 0, a: 0.002, d: 1, s: 1, r: 0.3, a2: 0.002, d2: 0.5, s2: 0, r2: 0.3,
  e2cut: 0, lrate: 0, lvib: 0, lcut: 0, gain: 1, cho: 0, dly: 0, rev: 0, rt: [] }

// bank: { name, sounds: [{ ...a sound (SOUND_DEFAULTS' fields), zones: [{ lokey, hikey, root, lovel, hivel, tune (cents),
// gain (quarter dB), sample, col: [r, g, b], name }] }], samples: [{ pcm: Int16Array, rate, loop (sample, or -1) }] }
// -> { bytes, enc (each sample's encoding) }
export function pack(bank) {
  const sounds = bank.sounds.map((s) => ({ ...SOUND_DEFAULTS, ...s }))
  if (!sounds.length || sounds.length > MAX_SOUNDS) throw new Error(`a bank has 1 to ${MAX_SOUNDS} sounds (${sounds.length})`)
  const zones = []
  for (const s of sounds) {
    s.zone0 = zones.length
    if (!s.zones || !s.zones.length) throw new Error(`${s.name}: no zones`)
    for (const z of s.zones) zones.push(z)
  }
  if (zones.length > MAX_ZONES) throw new Error(`too many zones (${zones.length} of ${MAX_ZONES})`)
  if (bank.samples.length > MAX_SAMPLES) throw new Error(`too many samples (${bank.samples.length} of ${MAX_SAMPLES})`)
  const enc = bank.samples.map((m) => encode(m.pcm, m.loop))
  const tables = Math.ceil((sounds.length * SOUND + zones.length * ZONE + bank.samples.length * SAMPLE) / 8) * 8
  let total = HEAD + tables
  const at = enc.map((e) => { const a = total; total += e.bytes.length; return a })
  const bytes = new Uint8Array(total)
  const dv = new DataView(bytes.buffer)
  let o = HEAD
  for (const s of sounds) {
    text(dv, o, s.name, 16)
    dv.setUint8(o + 16, s.cat); dv.setUint8(o + 17, s.kit ? 1 : 0); dv.setUint8(o + 18, s.mono ? 1 : 0); dv.setInt8(o + 19, s.oct)
    dv.setUint8(o + 20, s.ftype); dv.setUint8(o + 21, s.lshape)
    dv.setUint16(o + 22, s.zone0, true); dv.setUint16(o + 24, s.zones.length, true); dv.setUint16(o + 26, 0, true)
    dv.setUint32(o + 28, s.col[0] & 0xffffff, true); dv.setUint32(o + 32, s.col[1] & 0xffffff, true)
    for (let m = 0; m < 3; m++) text(dv, o + 36 + 12 * m, s.mac[m], 11)
    SOUND_FLOATS.forEach((k, i) => dv.setFloat32(o + 72 + 4 * i, s[k], true))
    for (let r = 0; r < 8; r++) {
      const t = s.rt[r] || [0, 0, 0, 0]
      dv.setUint8(o + 152 + 4 * r, t[0]); dv.setUint8(o + 153 + 4 * r, t[1]); dv.setUint8(o + 154 + 4 * r, t[2] ? 1 : 0)
      dv.setInt8(o + 155 + 4 * r, t[3])
    }
    o += SOUND
  }
  for (const z of zones) {
    const g = Math.max(-128, Math.min(127, Math.round(z.gain || 0))), tn = Math.max(-128, Math.min(127, Math.round(z.tune || 0)))
    dv.setUint8(o, z.lokey); dv.setUint8(o + 1, z.hikey); dv.setUint8(o + 2, z.root); dv.setUint8(o + 3, z.lovel ?? 1)
    dv.setUint8(o + 4, z.hivel ?? 127); dv.setUint8(o + 5, 0); dv.setInt8(o + 6, tn); dv.setInt8(o + 7, g)
    dv.setUint16(o + 8, z.sample, true)
    const c = z.col || [0, 0, 0]
    dv.setUint8(o + 10, c[0]); dv.setUint8(o + 11, c[1]); dv.setUint8(o + 12, c[2])
    text(dv, o + 16, z.name, 8)
    o += ZONE
  }
  enc.forEach((e, i) => {
    dv.setUint32(o, at[i], true); dv.setUint32(o + 4, e.slices, true); dv.setUint32(o + 8, bank.samples[i].rate, true)
    dv.setUint32(o + 12, e.loop, true)
    for (let k = 0; k < 4; k++) {
      dv.setInt16(o + 16 + 2 * k, e.h0[k], true); dv.setInt16(o + 24 + 2 * k, e.w0[k], true)
      dv.setInt16(o + 32 + 2 * k, e.hl[k], true); dv.setInt16(o + 40 + 2 * k, e.wl[k], true)
    }
    bytes.set(e.bytes, at[i])
    o += SAMPLE
  })
  dv.setUint32(0, MAGIC, true); dv.setUint32(4, VERSION, true); dv.setUint32(8, total, true)
  dv.setUint32(12, crc32(bytes, HEAD, total), true)
  dv.setUint16(16, sounds.length, true); dv.setUint16(18, zones.length, true); dv.setUint16(20, bank.samples.length, true)
  dv.setUint16(22, 0, true); dv.setUint32(24, tables, true)
  text(dv, 28, bank.name, 31)
  dv.setUint32(60, crc32(bytes, 0, 60), true)
  return { bytes, enc }
}

const str = (b, o, n) => { let s = ''; for (let i = 0; i < n && b[o + i]; i++) s += String.fromCharCode(b[o + i]); return s }
// a bank file read back (and checked as the FM-1 checks it) -> { name, total, crc, sounds, zones, samples } or throws
export function read(bytes) {
  const dv = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength)
  if (bytes.length < HEAD || dv.getUint32(0, true) !== MAGIC) throw new Error('not an AFTERGLOW bank')
  if (dv.getUint32(60, true) !== crc32(bytes, 0, 60)) throw new Error('its header is damaged')
  if (dv.getUint32(4, true) !== VERSION) throw new Error(`a bank of version ${dv.getUint32(4, true)}`)
  const total = dv.getUint32(8, true)
  if (total > bytes.length) throw new Error('cut short')
  if (dv.getUint32(12, true) !== crc32(bytes, HEAD, total)) throw new Error('a byte changed (its CRC)')
  const ns = dv.getUint16(16, true), nz = dv.getUint16(18, true), nm = dv.getUint16(20, true)
  const sounds = [], zones = [], samples = []
  let o = HEAD
  for (let i = 0; i < ns; i++, o += SOUND) {
    const s = { name: str(bytes, o, 16), cat: bytes[o + 16], kit: bytes[o + 17], mono: bytes[o + 18], oct: dv.getInt8(o + 19),
      ftype: bytes[o + 20], lshape: bytes[o + 21], zone0: dv.getUint16(o + 22, true), nzones: dv.getUint16(o + 24, true),
      col: [dv.getUint32(o + 28, true), dv.getUint32(o + 32, true)], mac: [0, 1, 2].map((m) => str(bytes, o + 36 + 12 * m, 12)), rt: [] }
    SOUND_FLOATS.forEach((k, j) => { s[k] = dv.getFloat32(o + 72 + 4 * j, true) })
    for (let r = 0; r < 8; r++) s.rt.push([bytes[o + 152 + 4 * r], bytes[o + 153 + 4 * r], bytes[o + 154 + 4 * r], dv.getInt8(o + 155 + 4 * r)])
    sounds.push(s)
  }
  for (let i = 0; i < nz; i++, o += ZONE) zones.push({ lokey: bytes[o], hikey: bytes[o + 1], root: bytes[o + 2], lovel: bytes[o + 3],
    hivel: bytes[o + 4], tune: dv.getInt8(o + 6), gain: dv.getInt8(o + 7), sample: dv.getUint16(o + 8, true),
    col: [bytes[o + 10], bytes[o + 11], bytes[o + 12]], name: str(bytes, o + 16, 8) })
  for (let i = 0; i < nm; i++, o += SAMPLE) {
    const g = (k) => [0, 1, 2, 3].map((j) => dv.getInt16(o + k + 2 * j, true))
    samples.push({ data: dv.getUint32(o, true), slices: dv.getUint32(o + 4, true), rate: dv.getUint32(o + 8, true),
      loop: dv.getUint32(o + 12, true), h0: g(16), w0: g(24), hl: g(32), wl: g(40) })
  }
  return { name: str(bytes, 28, 32), total, crc: dv.getUint32(12, true), sounds, zones, samples }
}
// a sample of a bank as the FM-1 plays it (to listen to on the PC): its start, then its loop `loops` times
export function render(bytes, sm, loops = 2) {
  const first = decode(bytes, sm.data, sm.slices, sm.h0, sm.w0)
  if (sm.loop === NO_LOOP || !loops) return first
  const lp = decode(bytes, sm.data + sm.loop * 8, sm.slices - sm.loop, sm.hl, sm.wl)
  const out = new Int16Array(first.length + loops * lp.length)
  out.set(first)
  for (let k = 0; k < loops; k++) out.set(lp, first.length + k * lp.length)
  return out
}

// ---------------------------------------------------------------- the SysEx that writes a bank -------------------
// F0 7D 41 47 cmd .. F7 ("AG"); numbers in 7-bit groups, low first (u32: 5 bytes, u14: 2); data 7 bytes to 8 (a byte of
// the seven's top bits first). The FM-1 answers each frame (cmd + 0x10); the PC waits for each answer (stop and wait).
export const SX = [0x7d, 0x41, 0x47]
export const CMD = { HELLO: 1, BEGIN: 2, DATA: 3, END: 4, ERASE: 5 }
export const CHUNK = 512
export const u32 = (v) => [v & 127, (v >>> 7) & 127, (v >>> 14) & 127, (v >>> 21) & 127, (v >>> 28) & 15]
export const u14 = (v) => [v & 127, (v >>> 7) & 127]
export const get32 = (a, i) => (a[i] | (a[i + 1] << 7) | (a[i + 2] << 14) | (a[i + 3] << 21) | (a[i + 4] << 28)) >>> 0
export function pack7(b) {
  const out = []
  for (let i = 0; i < b.length; i += 7) {
    const n = Math.min(7, b.length - i)
    let hi = 0
    for (let j = 0; j < n; j++) hi |= (b[i + j] >> 7) << j
    out.push(hi)
    for (let j = 0; j < n; j++) out.push(b[i + j] & 127)
  }
  return out
}
export const frame = (cmd, body = []) => [0xf0, ...SX, cmd, ...body, 0xf7]
export const hello = () => frame(CMD.HELLO)
export const begin = (bytes) => frame(CMD.BEGIN, [...u32(bytes.length), ...u32(crc32(bytes, HEAD, bytes.length))])
export const data = (bytes, off, n) => frame(CMD.DATA, [...u32(off), ...u14(n), ...pack7(bytes.subarray(off, off + n))])
export const end = () => frame(CMD.END)
export const erase = () => frame(CMD.ERASE)
// an answer frame (F0 .. F7) -> { cmd, ... } or null
export function answer(p) {
  if (p.length < 6 || p[0] !== 0xf0 || p[1] !== SX[0] || p[2] !== SX[1] || p[3] !== SX[2]) return null
  const c = p[4], b = p.slice(5, -1)
  if (c === 0x11) return { cmd: c, version: b[0], writing: b[1], capacity: get32(b, 2), total: get32(b, 7), crc: get32(b, 12),
    sounds: b[17], builtin: b[18], name: String.fromCharCode(...b.slice(19)) }
  if (c === 0x13) return { cmd: c, off: get32(b, 0), status: b[5] }
  if (c === 0x14) return { cmd: c, status: b[0], sounds: b[1] }
  return { cmd: c, status: b[0] }
}
export const STATUS = ['ok', 'not writing (no BEGIN)', 'too big, or out of range', 'the flash refused it', 'a bad frame',
  'the CRC does not match', 'the FM-1 refused the bank', 'busy: send it again']
