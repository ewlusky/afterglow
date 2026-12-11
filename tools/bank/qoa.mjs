// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
// AFTERGLOW's sample codec, the PC's half: QOA's slices (Dominic Szablewski's Quite OK Audio, MIT: qoaformat.org).
// A slice is 8 bytes for 20 mono samples: a 4-bit scale and twenty 3-bit residuals, read as one big-endian 64-bit word,
// each sample predicted by a four-tap sign-sign LMS filter. The engine (app/ag_engine.c, smp_slice) decodes exactly what
// decode() here does. Two things differ from QOA's files: there are no frames (the filter's state is kept only for a
// sample's start and its loop's start, in the bank's sample record), so the weights are held to 16 bits at the end of
// every slice, in the encoder and the decoder alike; and the prediction is summed in 64 bits (here: exactly, in doubles).
export const SLICE = 20
export const SF = [1, 7, 21, 45, 84, 138, 211, 304, 421, 562, 731, 928, 1157, 1419, 1715, 2048]
const DQT = [0.75, -0.75, 2.5, -2.5, 4.5, -4.5, 7, -7]
const away = (x) => (x < 0 ? -Math.round(-x) : Math.round(x))        // round half away from zero (QOA's)
export const DQ = SF.map((s) => DQT.map((d) => away(s * d)))
const RECIP = SF.map((s) => Math.floor((65536 + s - 1) / s))
const QUANT = [7, 7, 7, 5, 5, 3, 3, 1, 0, 0, 2, 2, 4, 4, 6, 6, 6]   // a residual's scaled value -8..8 -> its code
export const W0 = [0, 0, -(1 << 13), 1 << 14]                          // QOA's first weights
const S16 = (v) => (v > 32767 ? 32767 : v < -32768 ? -32768 : v)
export const W16 = S16
const predict = (h, w) => Math.floor((w[0] * h[0] + w[1] * h[1] + w[2] * h[2] + w[3] * h[3]) / 8192)

function qdiv(v, sf) {                                                 // v / scale, rounded away from zero (QOA's)
  let n = Math.floor((v * RECIP[sf] + 32768) / 65536)
  n = n + Math.sign(v) - Math.sign(n)
  return n
}

// one slice: the best of the sixteen scales for x[off .. off + 19], the state moved past it; -> [hi, lo] (32 bits each)
function slice(x, off, st, prevSf) {
  let best = Infinity, bq = null, bh = null, bw = null, bsf = 0
  const q = new Array(SLICE)
  for (let k = 0; k < 16; k++) {
    const sf = (k + prevSf) & 15
    const h = st.h.slice(), w = st.w.slice()
    let err = 0, j = 0
    for (; j < SLICE; j++) {
      const s = x[off + j], p = predict(h, w)
      let c = qdiv(s - p, sf)
      if (c > 8) c = 8
      if (c < -8) c = -8
      const code = QUANT[c + 8], d = DQ[sf][code], r = S16(p + d)
      let pen = Math.floor((w[0] * w[0] + w[1] * w[1] + w[2] * w[2] + w[3] * w[3]) / 262144) - 0x8ff
      if (pen < 0) pen = 0
      err += (s - r) * (s - r) + pen * pen
      if (err >= best) break
      const dl = d >> 4
      for (let i = 0; i < 4; i++) w[i] += h[i] < 0 ? -dl : dl
      h[0] = h[1]; h[1] = h[2]; h[2] = h[3]; h[3] = r
      q[j] = code
    }
    if (j === SLICE && err < best) { best = err; bq = q.slice(); bh = h; bw = w; bsf = sf }
  }
  st.h = bh
  st.w = bw.map(S16)
  let hi = bsf << 28, lo = 0                                           // residual j: bits 59 - 3j .. 57 - 3j of the 64
  for (let j = 0; j < SLICE; j++) {
    const sh = 57 - 3 * j, c = bq[j]
    if (sh >= 32) hi |= c << (sh - 32)
    else if (sh > 29) { hi |= c >>> (32 - sh); lo |= (c << sh) | 0 }
    else lo |= c << sh
  }
  return { hi: hi >>> 0, lo: lo >>> 0, sf: bsf }
}

// a sample: pcm (Int16Array, any length: padded with silence to whole slices); loop: the sample where the end goes back
// to (a multiple of 20), or -1. -> { bytes, slices, loop (in slices, or 0xFFFFFFFF), h0, w0, hl, wl }
export function encode(pcm, loop = -1) {
  const n = Math.ceil(pcm.length / SLICE)
  if (loop >= 0 && (loop % SLICE || loop >= n * SLICE)) throw new Error(`a loop must start on a slice inside the sample (${loop})`)
  const x = new Int16Array(n * SLICE)
  x.set(pcm)
  const st = { h: [0, 0, 0, 0], w: W0.slice() }
  const out = new Uint8Array(n * 8)
  const h0 = st.h.slice(), w0 = st.w.slice()
  let hl = [0, 0, 0, 0], wl = [0, 0, 0, 0], sf = 0
  for (let k = 0; k < n; k++) {
    if (loop >= 0 && k === loop / SLICE) { hl = st.h.slice(); wl = st.w.slice() }
    const r = slice(x, k * SLICE, st, sf)
    sf = r.sf
    out[k * 8] = r.hi >>> 24; out[k * 8 + 1] = (r.hi >>> 16) & 255; out[k * 8 + 2] = (r.hi >>> 8) & 255; out[k * 8 + 3] = r.hi & 255
    out[k * 8 + 4] = r.lo >>> 24; out[k * 8 + 5] = (r.lo >>> 16) & 255; out[k * 8 + 6] = (r.lo >>> 8) & 255; out[k * 8 + 7] = r.lo & 255
  }
  return { bytes: out, slices: n, loop: loop >= 0 ? loop / SLICE : 0xffffffff, h0, w0, hl, wl }
}

// the engine's decoder, step for step: slices from bytes (at byte offset off), the state h, w -> Int16Array
export function decode(bytes, off, slices, h, w) {
  const out = new Int16Array(slices * SLICE)
  h = h.slice(); w = w.slice()
  for (let k = 0; k < slices; k++) {
    const p = off + k * 8
    const hi = ((bytes[p] << 24) | (bytes[p + 1] << 16) | (bytes[p + 2] << 8) | bytes[p + 3]) >>> 0
    const lo = ((bytes[p + 4] << 24) | (bytes[p + 5] << 16) | (bytes[p + 6] << 8) | bytes[p + 7]) >>> 0
    const dq = DQ[hi >>> 28]
    for (let j = 0; j < SLICE; j++) {
      const sh = 57 - 3 * j
      const c = sh >= 32 ? (hi >>> (sh - 32)) & 7 : sh > 29 ? ((hi << (32 - sh)) | (lo >>> sh)) & 7 : (lo >>> sh) & 7
      const d = dq[c], r = S16(predict(h, w) + d), dl = d >> 4
      for (let i = 0; i < 4; i++) w[i] += h[i] < 0 ? -dl : dl
      h[0] = h[1]; h[1] = h[2]; h[2] = h[3]; h[3] = r
      out[k * SLICE + j] = r
    }
    for (let i = 0; i < 4; i++) w[i] = S16(w[i])
  }
  return out
}
