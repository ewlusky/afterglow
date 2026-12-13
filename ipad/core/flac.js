// A FLAC decoder in plain JavaScript, for the iPad apps' library: the browser's own decodeAudioData comes first, and
// this one decodes a FLAC file it refuses (NOISE's sample sets are FLAC). Every subframe type (CONSTANT, VERBATIM,
// FIXED, LPC), wasted bits, both Rice codings with escapes, the three stereo decorrelations; up to 24 bits a sample.
//   decodeFlac(Uint8Array) -> { numberOfChannels, length, sampleRate, getChannelData(c) -> Float32Array }  (as an
//   AudioBuffer: library.js cut() takes either)
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

const CRC8 = new Uint8Array(256), CRC16 = new Uint16Array(256);
for (let n = 0; n < 256; n++) {
  let c = n; for (let k = 0; k < 8; k++) c = c & 0x80 ? ((c << 1) ^ 0x07) & 0xff : (c << 1) & 0xff; CRC8[n] = c;
  let d = n << 8; for (let k = 0; k < 8; k++) d = d & 0x8000 ? ((d << 1) ^ 0x8005) & 0xffff : (d << 1) & 0xffff; CRC16[n] = d;
}
export function isFlac(b) { return b.length >= 4 && b[0] === 0x66 && b[1] === 0x4c && b[2] === 0x61 && b[3] === 0x43; }

export function decodeFlac(b, stats = null) {   // stats: counts of what it met (the tests ask)
  if (!isFlac(b)) throw new Error('not a FLAC file');
  let pos = 4, bit = 0;                            // the read position: a byte, and the bits of it already read
  // ---- metadata: STREAMINFO (the others skipped)
  let rate = 0, nch = 0, bps = 0, total = 0;
  for (let last = false; !last;) {
    if (pos + 4 > b.length) throw new Error('a FLAC file cut short');
    last = (b[pos] & 0x80) !== 0;
    const type = b[pos] & 0x7f, len = (b[pos + 1] << 16) | (b[pos + 2] << 8) | b[pos + 3];
    pos += 4;
    if (type === 0) {
      rate = (b[pos + 10] << 12) | (b[pos + 11] << 4) | (b[pos + 12] >> 4);
      nch = ((b[pos + 12] >> 1) & 7) + 1;
      bps = (((b[pos + 12] & 1) << 4) | (b[pos + 13] >> 4)) + 1;
      total = (b[pos + 13] & 15) * 4294967296 + b[pos + 14] * 16777216 + (b[pos + 15] << 16) + (b[pos + 16] << 8) + b[pos + 17];
    }
    pos += len;
  }
  if (!rate || bps > 24) throw new Error(bps > 24 ? 'a FLAC of more than 24 bits' : 'a FLAC without its STREAMINFO');

  // ---- bits
  const bits = (n) => {                            // n (<= 32) bits, unsigned
    let v = 0;
    while (n > 0) {
      const avail = 8 - bit, take = avail < n ? avail : n;
      v = v * (1 << take) + ((b[pos] >> (avail - take)) & ((1 << take) - 1));
      n -= take; bit += take;
      if (bit === 8) { bit = 0; pos++; }
    }
    return v;
  };
  const sbits = (n) => { if (!n) return 0; const v = bits(n), h = Math.pow(2, n - 1); return v >= h ? v - 2 * h : v; };
  const unary = () => {                            // zeros up to a one
    let q = 0;
    for (;;) {
      if (pos >= b.length) throw new Error('a FLAC frame cut short');
      const cur = (b[pos] << bit) & 0xff;
      if (cur === 0) { q += 8 - bit; bit = 0; pos++; continue; }
      const lz = Math.clz32(cur) - 24;
      q += lz; bit += lz + 1;
      if (bit === 8) { bit = 0; pos++; }
      return q;
    }
  };

  // ---- the residual of a subframe, into out[order..bs)
  function residual(out, bs, order) {
    const method = bits(2);
    if (method > 1) throw new Error('a FLAC residual coding this decoder does not know');
    const pb = method === 0 ? 4 : 5, esc = method === 0 ? 15 : 31, po = bits(4);
    let i = order;
    for (let p = 0; p < 1 << po; p++) {
      const n = po === 0 ? bs - order : (bs >> po) - (p === 0 ? order : 0);
      const k = bits(pb);
      if (k === esc) { const nb = bits(5); for (let j = 0; j < n; j++) out[i++] = sbits(nb); continue; }
      const m = Math.pow(2, k);
      for (let j = 0; j < n; j++) {
        const u = unary() * m + (k ? bits(k) : 0);
        out[i++] = u % 2 ? -(u + 1) / 2 : u / 2;
      }
    }
  }
  function subframe(out, bs, size) {
    if (bits(1)) throw new Error('a damaged FLAC subframe');
    const type = bits(6);
    let wasted = 0;
    if (bits(1)) wasted = unary() + 1;
    const sb = size - wasted;
    if (stats) { const k = type === 0 ? 'constant' : type === 1 ? 'verbatim' : type < 32 ? 'fixed' : 'lpc'; stats[k] = (stats[k] || 0) + 1; if (wasted) stats.wasted = (stats.wasted || 0) + 1; }
    if (type === 0) { out.fill(sbits(sb), 0, bs); }
    else if (type === 1) { for (let i = 0; i < bs; i++) out[i] = sbits(sb); }
    else if (type >= 8 && type <= 12) {
      const order = type - 8;
      for (let i = 0; i < order; i++) out[i] = sbits(sb);
      residual(out, bs, order);
      for (let i = order; i < bs; i++) {
        const a = out[i - 1], c = out[i - 2], d = out[i - 3], e = out[i - 4];
        out[i] += order === 0 ? 0 : order === 1 ? a : order === 2 ? 2 * a - c : order === 3 ? 3 * a - 3 * c + d : 4 * a - 6 * c + 4 * d - e;
      }
    } else if (type >= 32) {
      const order = type - 31;
      for (let i = 0; i < order; i++) out[i] = sbits(sb);
      const prec = bits(4) + 1;
      if (prec === 16) throw new Error('a damaged FLAC subframe');
      const shift = Math.pow(2, sbits(5)), q = new Float64Array(order);
      for (let j = 0; j < order; j++) q[j] = sbits(prec);
      residual(out, bs, order);
      for (let i = order; i < bs; i++) {
        let s = 0;
        for (let j = 0; j < order; j++) s += q[j] * out[i - 1 - j];
        out[i] += Math.floor(s / shift);
      }
    } else throw new Error('a FLAC subframe type this decoder does not know');
    if (wasted) { const w = Math.pow(2, wasted); for (let i = 0; i < bs; i++) out[i] *= w; }
  }

  // ---- frames
  const chans = [];
  let at = 0, cap = total;
  for (let c = 0; c < nch; c++) chans.push(new Float32Array(cap || 0));
  const work = [new Float64Array(65536), new Float64Array(65536)], more = [];   // more: blocks, when the length is unknown
  const scale = 1 / Math.pow(2, bps - 1);
  while (pos + 2 <= b.length) {
    if (b[pos] !== 0xff || (b[pos + 1] & 0xfe) !== 0xf8) { pos++; continue; }   // (to the next frame's sync)
    const frameStart = pos;
    try {
      pos += 2; bit = 0;
      const bsCode = b[pos] >> 4, srCode = b[pos] & 15; pos++;
      const chCode = b[pos] >> 4, ssCode = (b[pos] >> 1) & 7; pos++;
      const x = b[pos++];
      if (x >= 0x80) { const n = x >= 0xfe ? 6 : x >= 0xfc ? 5 : x >= 0xf8 ? 4 : x >= 0xf0 ? 3 : x >= 0xe0 ? 2 : x >= 0xc0 ? 1 : -1; if (n < 0) throw 0; pos += n; }
      let bs;
      if (bsCode === 1) bs = 192;
      else if (bsCode >= 2 && bsCode <= 5) bs = 576 << (bsCode - 2);
      else if (bsCode === 6) bs = b[pos++] + 1;
      else if (bsCode === 7) { bs = ((b[pos] << 8) | b[pos + 1]) + 1; pos += 2; }
      else if (bsCode >= 8) bs = 256 << (bsCode - 8);
      else throw 0;
      if (srCode === 12) pos += 1; else if (srCode === 13 || srCode === 14) pos += 2; else if (srCode === 15) throw 0;
      let c8 = 0; for (let i = frameStart; i < pos; i++) c8 = CRC8[c8 ^ b[i]];
      if (c8 !== b[pos]) throw 0;                  // (the header's CRC-8: not a frame)
      pos += 1;
      const fb = ssCode === 0 ? bps : [0, 8, 12, 0, 16, 20, 24, 0][ssCode];
      const fch = chCode < 8 ? chCode + 1 : chCode <= 10 ? 2 : 0;
      if (!fb || !fch || fch > nch || bs > 65536) throw 0;
      while (work.length < fch) work.push(new Float64Array(65536));
      for (let c = 0; c < fch; c++) {
        const side = (chCode === 8 && c === 1) || (chCode === 9 && c === 0) || (chCode === 10 && c === 1);
        subframe(work[c], bs, fb + (side ? 1 : 0));
      }
      if (stats) { const k = ['indep', 'left-side', 'side-right', 'mid-side'][Math.max(0, chCode - 7)]; stats[k] = (stats[k] || 0) + 1; }
      const L = work[0], R = work[1];
      if (chCode === 8) for (let i = 0; i < bs; i++) R[i] = L[i] - R[i];
      else if (chCode === 9) for (let i = 0; i < bs; i++) L[i] += R[i];
      else if (chCode === 10) for (let i = 0; i < bs; i++) { const s = R[i], m = L[i] * 2 + (s & 1); L[i] = (m + s) / 2; R[i] = (m - s) / 2; }
      if (bit) { bit = 0; pos++; }
      let c16 = 0; for (let i = frameStart; i < pos; i++) c16 = ((c16 << 8) & 0xffff) ^ CRC16[(c16 >> 8) ^ b[i]];
      if (pos + 2 > b.length || c16 !== ((b[pos] << 8) | b[pos + 1])) throw 0;   // (the frame's CRC-16)
      pos += 2;
      if (cap && at + bs > cap) bs = cap - at;     // (a last frame past the stated length)
      if (cap) for (let c = 0; c < nch; c++) { const o = chans[c], w = work[Math.min(c, fch - 1)]; for (let i = 0; i < bs; i++) o[at + i] = w[i] * scale; }
      else { const blk = []; for (let c = 0; c < nch; c++) { const w = work[Math.min(c, fch - 1)], o = new Float32Array(bs); for (let i = 0; i < bs; i++) o[i] = w[i] * scale; blk.push(o); } more.push(blk); }
      at += bs;
      if (cap && at >= cap) break;
    } catch (e) {                                  // not a frame after all, or a damaged one: on to the next
      pos = frameStart + 1; bit = 0;
    }
  }
  if (!cap) {                                      // the length was not stated: the blocks joined
    for (let c = 0; c < nch; c++) { const o = new Float32Array(at); let k = 0; for (const blk of more) { o.set(blk[c], k); k += blk[c].length; } chans[c] = o; }
  } else if (at < cap) for (let c = 0; c < nch; c++) chans[c] = chans[c].subarray(0, at);
  return { numberOfChannels: nch, length: at, sampleRate: rate, getChannelData: (c) => chans[c] };
}
