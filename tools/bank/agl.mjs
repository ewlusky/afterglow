// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
// AFTERGLOW's sound library for a USB stick (0.10): a person's own sounds, each made ready for the FM-1 at every size it
// may need, so that the FM-1 can make a bank of any of them on its own (app/ag_stick.c), with no computer.
//
// The stick holds a folder AFTERGLOW with a library file (.agl) per pack. Each sound in it is there as a one-sound bank
// (the bank format, ag_bank.h / agb.mjs) at each of agbank's steps (its sizes: the zones, the rates, the loops'
// lengths), so the FM-1 only picks a size and copies; nothing is decoded or coded there. A bank is made by putting the
// sounds picked one after another: their tables first (each sound's zones and samples numbered on from the last's),
// then their slices, then the header, as pack() lays a bank out. merge() here and agl_merge (app/ag_stick.c) make the
// same bytes; build.sh check holds them to it.
//
// A library file, little-endian:
//   head      64 bytes: "AGL1", version 1, sounds (u16), steps (u16), the index's end, the file's bytes, the index's
//             CRC-32 (bytes 64 to the index's end), 0, the pack's name (32, 0-ended), the CRC-32 of the first 60 bytes
//   sounds    32 bytes each: name (16), category, kit, steps it has, 0, its two colours (u32 0xRRGGBB), 0
//   variants  steps x 16 bytes a sound (its steps one after another): the one-sound bank's offset in the file (8-aligned;
//             0: none at this step), its bytes, its zones (u16), its samples (u16), its tables' bytes (8-aligned)
//   banks     the one-sound banks, each at its offset
import { crc32, HEAD, SOUND, ZONE, SAMPLE, MAGIC, VERSION, MAX_SOUNDS, MAX_ZONES, MAX_SAMPLES } from './agb.mjs'

export const AGL_MAGIC = 0x314c4741, AGL_VERSION = 1, AGL_HEAD = 64, AGL_SOUND = 32, AGL_VAR = 16, AGL_STEPS = 7
export const AGL_SOUNDS = 64                // a library file's most

const up8 = (n) => Math.ceil(n / 8) * 8
const text = (dv, off, s, n) => { for (let i = 0; i < n; i++) dv.setUint8(off + i, i < s.length ? s.charCodeAt(i) & 0x7f : 0) }
const str = (b, o, n) => { let s = ''; for (let i = 0; i < n && b[o + i]; i++) s += String.fromCharCode(b[o + i]); return s }

// a one-sound bank's numbers, from its header
export function bankHead(b) {
  const dv = new DataView(b.buffer, b.byteOffset, b.byteLength)
  if (b.length < HEAD || dv.getUint32(0, true) !== MAGIC || dv.getUint32(4, true) !== VERSION) throw new Error('not a bank')
  return { total: dv.getUint32(8, true), crc: dv.getUint32(12, true), ns: dv.getUint16(16, true), nz: dv.getUint16(18, true),
    nm: dv.getUint16(20, true), tables: dv.getUint32(24, true) }
}

// sounds: [{ name, cat, kit, col: [c0, c1], variants: [Uint8Array | null] x AGL_STEPS (each a one-sound bank) }]
export function libraryBytes(name, sounds) {
  if (!sounds.length || sounds.length > AGL_SOUNDS) throw new Error(`a library file holds 1 to ${AGL_SOUNDS} sounds (${sounds.length})`)
  const n = sounds.length, idxEnd = AGL_HEAD + n * AGL_SOUND + n * AGL_STEPS * AGL_VAR
  let at = up8(idxEnd)
  const place = []                                  // [sound][step] -> { off, bytes, h } (a step the same as the one before: shared)
  const blobs = []
  for (const s of sounds) {
    const row = []
    let prev = null
    for (let st = 0; st < AGL_STEPS; st++) {
      const v = s.variants[st]
      if (!v) { row.push(null); continue }
      const h = bankHead(v)
      if (h.ns !== 1 || h.total !== v.length) throw new Error(`${s.name}: step ${st + 1} is not a one-sound bank`)
      if (prev && prev.v.length === v.length && prev.v.every((x, i) => x === v[i])) { row.push(prev.p); continue }
      const p = { off: at, bytes: v.length, h }
      blobs.push([at, v]); at = up8(at + v.length)
      row.push(p); prev = { v, p }
    }
    if (!row.some(Boolean)) throw new Error(`${s.name}: no step`)
    place.push(row)
  }
  const out = new Uint8Array(at), dv = new DataView(out.buffer)
  let o = AGL_HEAD
  sounds.forEach((s, i) => {
    text(dv, o, s.name, 15)
    dv.setUint8(o + 16, s.cat); dv.setUint8(o + 17, s.kit ? 1 : 0); dv.setUint8(o + 18, place[i].filter(Boolean).length)
    dv.setUint32(o + 20, (s.col?.[0] ?? 0xffffff) & 0xffffff, true); dv.setUint32(o + 24, (s.col?.[1] ?? 0x808080) & 0xffffff, true)
    o += AGL_SOUND
  })
  for (const row of place) for (const p of row) {
    if (p) {
      dv.setUint32(o, p.off, true); dv.setUint32(o + 4, p.bytes, true); dv.setUint16(o + 8, p.h.nz, true)
      dv.setUint16(o + 10, p.h.nm, true); dv.setUint32(o + 12, p.h.tables, true)
    }
    o += AGL_VAR
  }
  for (const [a, v] of blobs) out.set(v, a)
  dv.setUint32(0, AGL_MAGIC, true); dv.setUint32(4, AGL_VERSION, true); dv.setUint16(8, n, true); dv.setUint16(10, AGL_STEPS, true)
  dv.setUint32(12, idxEnd, true); dv.setUint32(16, out.length, true); dv.setUint32(20, crc32(out, AGL_HEAD, idxEnd), true)
  text(dv, 28, name, 31)
  dv.setUint32(60, crc32(out, 0, 60), true)
  return out
}

// a library file read back (and checked as the FM-1 checks it) -> { name, sounds: [{ name, cat, kit, col, vars }] }
export function readLibrary(b) {
  const dv = new DataView(b.buffer, b.byteOffset, b.byteLength)
  if (b.length < AGL_HEAD || dv.getUint32(0, true) !== AGL_MAGIC) throw new Error('not an AFTERGLOW library file')
  if (dv.getUint32(60, true) !== crc32(b, 0, 60)) throw new Error('its head is damaged')
  if (dv.getUint32(4, true) !== AGL_VERSION) throw new Error(`a library of version ${dv.getUint32(4, true)}`)
  const n = dv.getUint16(8, true), steps = dv.getUint16(10, true), idxEnd = dv.getUint32(12, true)
  if (!n || n > AGL_SOUNDS || steps !== AGL_STEPS || idxEnd !== AGL_HEAD + n * (AGL_SOUND + steps * AGL_VAR) || idxEnd > b.length)
    throw new Error('its index makes no sense')
  if (dv.getUint32(16, true) !== b.length) throw new Error('cut short, or more than it says')
  if (dv.getUint32(20, true) !== crc32(b, AGL_HEAD, idxEnd)) throw new Error('its index is damaged')
  const sounds = []
  for (let i = 0; i < n; i++) {
    const o = AGL_HEAD + i * AGL_SOUND, vars = []
    for (let st = 0; st < steps; st++) {
      const v = AGL_HEAD + n * AGL_SOUND + (i * steps + st) * AGL_VAR, off = dv.getUint32(v, true)
      vars.push(off ? { off, bytes: dv.getUint32(v + 4, true), nz: dv.getUint16(v + 8, true), ns: dv.getUint16(v + 10, true),
        tables: dv.getUint32(v + 12, true) } : null)
    }
    sounds.push({ name: str(b, o, 16), cat: b[o + 16], kit: b[o + 17], col: [dv.getUint32(o + 20, true), dv.getUint32(o + 24, true)], vars })
  }
  return { name: str(b, 28, 32), sounds }
}

// what a variant adds to a bank: its tables (not yet rounded) and its slices
const tabs = (v) => SOUND + ZONE * v.nz + SAMPLE * v.ns
const slices = (v) => v.bytes - HEAD - v.tables
export const mergedBytes = (vs) => HEAD + up8(vs.reduce((a, v) => a + tabs(v), 0)) + vs.reduce((a, v) => a + slices(v), 0)

// the steps for the sounds picked (each { vars }) so that their bank fits cap: every sound at its best, then, while it
// is too big, the one whose next smaller size saves the most goes down to it (the first of equals). -> steps, or null
export function fit(picks, cap) {
  if (!picks.length || picks.length > MAX_SOUNDS) return null
  const step = picks.map((p) => p.vars.findIndex(Boolean))
  if (step.some((s) => s < 0)) return null
  const at = () => picks.map((p, i) => p.vars[step[i]])
  for (;;) {
    const vs = at()
    const nz = vs.reduce((a, v) => a + v.nz, 0), ns = vs.reduce((a, v) => a + v.ns, 0)
    if (mergedBytes(vs) <= cap && nz <= MAX_ZONES && ns <= MAX_SAMPLES) return step
    let best = -1, save = 0
    picks.forEach((p, i) => {
      const nx = p.vars.findIndex((v, s) => v && s > step[i])
      if (nx < 0) return
      const d = tabs(vs[i]) + slices(vs[i]) - tabs(p.vars[nx]) - slices(p.vars[nx])
      if (best < 0 || d > save) { best = i; save = d }
    })
    if (best < 0) return null
    step[best] = picks[best].vars.findIndex((v, s) => v && s > step[best])
  }
}

// a bank's name from the packs its sounds came from: the one pack's, or the first's and how many more
export function mergedName(packs) {
  const u = [...new Set(packs.map((p) => p.toUpperCase()))]
  if (u.length === 1) return u[0].slice(0, 31)
  const more = ` +${u.length - 1}`
  return u[0].slice(0, 31 - more.length).trim() + more
}

// the bank of the sounds picked: [{ lib: file bytes, sound: its number, step }] -> bank bytes (as agl_merge makes them)
export function merge(picks, name) {
  const vs = picks.map((p) => {
    const L = readLibrary(p.lib), v = L.sounds[p.sound].vars[p.step]
    if (!v) throw new Error(`${L.sounds[p.sound].name}: no step ${p.step + 1}`)
    return { ...v, b: p.lib.subarray(v.off, v.off + v.bytes) }
  })
  const n = vs.length, nzT = vs.reduce((a, v) => a + v.nz, 0), nsT = vs.reduce((a, v) => a + v.ns, 0)
  const tables = up8(vs.reduce((a, v) => a + tabs(v), 0)), total = mergedBytes(vs)
  const out = new Uint8Array(total), dv = new DataView(out.buffer)
  const zOff = HEAD + SOUND * n, sOff = zOff + ZONE * nzT
  let zb = 0, sb = 0, sl = HEAD + tables
  vs.forEach((v, i) => {
    const h = bankHead(v.b), bv = new DataView(v.b.buffer, v.b.byteOffset, v.b.byteLength)
    if (h.total !== v.bytes || h.nz !== v.nz || h.nm !== v.ns || h.tables !== v.tables || h.crc !== crc32(v.b, HEAD, h.total))
      throw new Error(`sound ${i + 1}: its bank is damaged`)
    out.set(v.b.subarray(HEAD, HEAD + SOUND), HEAD + SOUND * i)
    dv.setUint16(HEAD + SOUND * i + 22, bv.getUint16(HEAD + 22, true) + zb, true)
    for (let j = 0; j < v.nz; j++) {
      const a = HEAD + SOUND + ZONE * j, o = zOff + ZONE * (zb + j)
      out.set(v.b.subarray(a, a + ZONE), o)
      dv.setUint16(o + 8, bv.getUint16(a + 8, true) + sb, true)
    }
    for (let j = 0; j < v.ns; j++) {
      const a = HEAD + SOUND + ZONE * v.nz + SAMPLE * j, o = sOff + SAMPLE * (sb + j)
      out.set(v.b.subarray(a, a + SAMPLE), o)
      dv.setUint32(o, bv.getUint32(a, true) - (HEAD + v.tables) + sl, true)
    }
    out.set(v.b.subarray(HEAD + v.tables, v.bytes), sl)
    zb += v.nz; sb += v.ns; sl += v.bytes - HEAD - v.tables
  })
  dv.setUint32(0, MAGIC, true); dv.setUint32(4, VERSION, true); dv.setUint32(8, total, true)
  dv.setUint32(12, crc32(out, HEAD, total), true)
  dv.setUint16(16, n, true); dv.setUint16(18, nzT, true); dv.setUint16(20, nsT, true); dv.setUint16(22, 0, true)
  dv.setUint32(24, tables, true)
  text(dv, 28, name, 31)
  dv.setUint32(60, crc32(out, 0, 60), true)
  return out
}
