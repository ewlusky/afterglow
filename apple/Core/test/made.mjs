// GlowCore's tests – a made-up sample, the same to the last bit wherever it is made (here for the page's engine,
// glowtest.c made() for the native one): a triangle wave with a little noise, fading or not. Whole numbers only.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
//   made(frames, ch, period, decay, seed) -> Int16Array (frames x ch: left, right, ...)
//     period  frames of one turn of the wave (the right channel a quarter turn on)
//     decay   0: it holds its level; else it falls by decay / 16 of 32768 a frame, to nothing
export function made(frames, ch, period, decay, seed) {
  const d = new Int16Array(frames * ch);
  for (let i = 0; i < frames; i++) {
    const env = decay ? Math.max(0, 32768 - Math.floor(i * decay / 16)) : 32768;
    for (let c = 0; c < ch; c++) {
      const ph = Math.floor(((i + c * (period >> 2)) % period) * 65536 / period);
      const tri = ph < 32768 ? ph * 2 - 32768 : 98303 - ph * 2;
      let h = Math.imul((i * 2 + c + seed) >>> 0, 2654435761) >>> 0;
      h ^= h >>> 15; h = Math.imul(h, 2246822519) >>> 0; h ^= h >>> 13;
      const v = Math.floor((tri * 3 + ((h & 0x3fff) - 8192)) / 4);
      d[i * ch + c] = Math.floor(v * env / 32768);
    }
  }
  return d;
}
export const hex = (b) => [...b].map((x) => x.toString(16).padStart(2, '0')).join('');
export const unhex = (s) => { const b = new Uint8Array(s.length >> 1); for (let i = 0; i < b.length; i++) b[i] = parseInt(s.substr(2 * i, 2), 16); return b; };
