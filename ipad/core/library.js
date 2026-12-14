// A person's own sounds on the iPad: added once from zips in the Files app (NOISE packs, rendered drum kits, any .sfz),
// kept in this app's own storage on this device (IndexedDB) and never sent anywhere; decoded when a sound is chosen and
// handed to the engine as 16-bit PCM (engine.js putSound). Shared by the iPad apps (ATELIER first).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
import { openZip, fileSource, browserInflate } from './zip.js';
import { decodeFlac, isFlac } from './flac.js';
import { scanZip, packFiles, audioInfo, slotPlan, loopIn, zoneKey as keyOf, CAT } from './packs.js';

const DB = 'atelier-library';
const SEP = '\n';                                 // a file's key: its pack, SEP, its name in the zip
export const BUDGET = 128 * 1048576;               // a sound's samples at most (16-bit PCM in the engine's memory)

function idb() {
  return new Promise((res, rej) => {
    const r = indexedDB.open(DB, 1);
    r.onupgradeneeded = () => {
      const d = r.result;
      d.createObjectStore('packs', { keyPath: 'id' });
      d.createObjectStore('sounds', { keyPath: 'id' });
      d.createObjectStore('files');
    };
    r.onsuccess = () => res(r.result);
    r.onerror = () => rej(r.error);
  });
}
const done = (t) => new Promise((res, rej) => { t.oncomplete = () => res(); t.onerror = () => rej(t.error); t.onabort = () => rej(t.error || new Error('the storage refused it')); });
const got = (r) => new Promise((res, rej) => { r.onsuccess = () => res(r.result); r.onerror = () => rej(r.error); });

export class Library {
  static async open() { const l = new Library(); l.db = await idb(); return l; }
  async packs() { return got(this.db.transaction('packs').objectStore('packs').getAll()); }
  async sounds() { return got(this.db.transaction('sounds').objectStore('sounds').getAll()); }
  async sound(id) { return got(this.db.transaction('sounds').objectStore('sounds').get(id)); }

  async remove(packId) {
    const t = this.db.transaction(['packs', 'sounds', 'files'], 'readwrite');
    t.objectStore('packs').delete(packId);
    const ss = t.objectStore('sounds');
    for (const k of await got(ss.getAllKeys())) if (k.startsWith(packId + '/')) ss.delete(k);
    t.objectStore('files').delete(IDBKeyRange.bound(packId + SEP, packId + SEP + '￿'));
    await done(t);
  }

  // files: the zips picked in the Files app. progress({ zip, pack, done, total }) as it goes. -> [{ zip, packs: [{ id,
  // name, sounds, skipped }], error }]
  async add(files, progress = () => {}) {
    const report = [];
    for (const file of files) {
      const zipName = file.name.replace(/\.zip$/i, '');
      try {
        if (!/\.zip$/i.test(file.name)) throw new Error('not a .zip');
        const zip = await openZip(fileSource(file), browserInflate);
        const packs = (await scanZip(zip, zipName)).filter((p) => p.sounds.length || p.skipped.length);
        if (!packs.length) throw new Error('no NOISE pack, rendered kits or .sfz inside');
        const r = { zip: file.name, packs: [] };
        for (const p of packs) {
          if (!p.sounds.length) { r.packs.push({ id: p.id, name: p.name, sounds: 0, skipped: p.skipped }); continue; }
          await this.remove(p.id);                // (added again: the new copy replaces the old one)
          const names = packFiles(p), meta = {};   // meta: each file's [rate, frames, channels], for prepare's sums
          let bytes = 0;
          for (let i = 0; i < names.length; i += 12) {   // a dozen at a time: little held in memory at once
            const part = [];
            for (const n of names.slice(i, i + 12)) {
              const b = await zip.bytes(n), a = audioInfo(b.subarray(0, 65536));
              bytes += b.length; part.push([n, b]);
              if (a) meta[n] = [a.rate, a.frames, a.ch];
            }
            const t = this.db.transaction('files', 'readwrite'), fs = t.objectStore('files');
            for (const [n, b] of part) fs.put(b.buffer.slice(b.byteOffset, b.byteOffset + b.byteLength), p.id + SEP + n);
            await done(t);
            progress({ zip: file.name, pack: p.name, done: Math.min(names.length, i + 12), total: names.length });
          }
          const t = this.db.transaction(['packs', 'sounds'], 'readwrite');
          for (const s of p.sounds) t.objectStore('sounds').put(s);
          t.objectStore('packs').put({ id: p.id, name: p.name, kind: p.kind, from: file.name, sounds: p.sounds.length, files: names.length,
            bytes, meta, skipped: p.skipped, added: Date.now() });
          await done(t);
          r.packs.push({ id: p.id, name: p.name, sounds: p.sounds.length, skipped: p.skipped });
        }
        report.push(r);
      } catch (e) {
        report.push({ zip: file.name, packs: [], error: e && e.name === 'QuotaExceededError' ? 'the storage for this app is full' : (e && e.message) || String(e) });
      }
    }
    try { if (navigator.storage && navigator.storage.persist) await navigator.storage.persist(); } catch (e) { /* asked: fine either way */ }
    return report;
  }

  // a sound decoded for the engine: { key, name, kit, col, macros, sound (184 bytes), zones (24 each), nz, pcm: [{ data:
  // Int16Array, frames, rate, ls, le, ch }], bytes }. One file is decoded at a time and cut into its zones' samples
  // straight away. Its size is known before (the files' headers, read when the pack was added): a sound past BUDGET
  // plays in mono, then on its firm layer only.
  async prepare(id) {
    const s = await this.sound(id);
    if (!s) throw new Error('that sound is no longer in the library');
    const pk = await got(this.db.transaction('packs').objectStore('packs').get(s.pack));
    const meta = (pk && pk.meta) || {};
    const plan = slotPlan(s.zones, meta, BUDGET), zones = plan.zones, mono = plan.mono;
    if (!plan.fits) throw new Error(`it needs ${Math.round(plan.bytes / 1048576)} MB, more than an iPad page can hold`);
    const samples = [], at = new Map(), byFile = new Map();
    for (const z of zones) {
      const k = keyOf(z);
      if (at.has(k)) continue;
      at.set(k, samples.length); samples.push(null);
      if (!byFile.has(z.f)) byFile.set(z.f, []);
      byFile.get(z.f).push(z);
    }
    for (const [f, zs] of byFile) {
      const buf = await got(this.db.transaction('files').objectStore('files').get(s.pack + SEP + f));
      if (!buf) throw new Error(`a sample of ${s.name} is missing: add its pack again`);
      const ab = await decodeAudio(buf);
      for (const z of zs) samples[at.get(keyOf(z))] = cut(ab, z, mono);
    }
    const bytes = samples.reduce((n, m) => n + m.data.byteLength, 0);
    const kit = s.kind === 'kit';
    // how loud: a melodic sound's middle zone (a firm touch), a kit's loudest pad, to -11 / -12 LUFS as the FM-1's banks
    let lu = -200;
    if (kit) for (const z of zones) lu = Math.max(lu, momentaryMax(samples[at.get(keyOf(z))]) + (z.vol || 0));
    else {
      const firm = zones.filter((z) => z.lovel <= 100 && z.hivel >= 100), pool = firm.length ? firm : zones;
      const mid = pool.reduce((b, z) => (Math.abs(z.root - 60) < Math.abs(b.root - 60) ? z : b), pool[0]);
      lu = momentaryMax(samples[at.get(keyOf(mid))]) + (mid.vol || 0);
    }
    const gain = Math.min(8, Math.pow(10, ((kit ? -12 : -11) - lu) / 20));
    const def = kit ? kitSound(s, gain) : melodicSound(s, gain);
    return { key: id, name: s.name, pack: s.pack, kit, cat: s.cat, col: s.col, desc: s.desc || '', macros: def.mac, sound: packSound(def),
      zones: packZones(zones, (z) => at.get(keyOf(z))), nz: zones.length, pcm: samples, bytes };
  }
}
// zones as app/ag_bank.h agb_zone (24 bytes each); sampleOf(z): the zone's sample, counted from 0 in the sound
export function packZones(zones, sampleOf) {
  const zb = new Uint8Array(zones.length * 24), dv = new DataView(zb.buffer);
  zones.forEach((z, i) => {
    const o = i * 24, c = z.pcol ?? 0x373744;
    dv.setUint8(o, clamp(z.lokey, 0, 127)); dv.setUint8(o + 1, clamp(z.hikey, 0, 127)); dv.setUint8(o + 2, clamp(Math.round(z.root), 0, 127));
    dv.setUint8(o + 3, clamp(z.lovel ?? 0, 0, 127)); dv.setUint8(o + 4, clamp(z.hivel ?? 127, 0, 127));
    dv.setInt8(o + 6, clamp(Math.round(z.tune || 0), -128, 127)); dv.setInt8(o + 7, clamp(Math.round(4 * (z.vol || 0)), -128, 127));
    dv.setUint16(o + 8, sampleOf(z), true);
    dv.setUint8(o + 10, (c >> 16) & 255); dv.setUint8(o + 11, (c >> 8) & 255); dv.setUint8(o + 12, c & 255);
    ascii(dv, o + 16, z.name || '', 8);
  });
  return zb;
}
const clamp = (v, a, b) => Math.max(a, Math.min(b, v | 0));

// ---------------------------------------------------------------- decoding ---------------------------------------
function nativeRate(b) {                          // a FLAC's or a WAV's own rate (else the browser picks: 44100)
  if (isFlac(b)) return (b[18] << 12) | (b[19] << 4) | (b[20] >> 4);
  const o = wavChunk(b, 'fmt ');
  return o >= 0 ? new DataView(b.buffer, b.byteOffset, b.byteLength).getUint32(o + 12, true) : 0;
}
function nativeFrames(b, size) {                  // the frames a FLAC's or a WAV's header says it holds (0: it does not say,
  if (isFlac(b)) return b.length >= 26 ? (b[21] & 15) * 4294967296 + ((b[22] << 24 | b[23] << 16 | b[24] << 8 | b[25]) >>> 0) : 0;
  const f = wavChunk(b, 'fmt '), d = wavChunk(b, 'data');   // or a WAV's says more than the file holds: written as
  if (f < 0 || d < 0) return 0;                             // a stream)
  const dv = new DataView(b.buffer, b.byteOffset, b.byteLength), align = dv.getUint16(f + 20, true);
  const n = align ? Math.floor(dv.getUint32(d + 4, true) / align) : 0;
  return n > 0 && n <= (size - d - 8) / align ? n : 0;
}
function wavChunk(b, id) {                        // where a RIFF WAVE's chunk starts (in the bytes we have), or -1
  if (!(b.length >= 12 && b[0] === 0x52 && b[1] === 0x49 && b[2] === 0x46 && b[3] === 0x46 && b[8] === 0x57)) return -1;
  const dv = new DataView(b.buffer, b.byteOffset, b.byteLength);
  for (let o = 12; o + 8 <= b.length;) {
    if (String.fromCharCode(b[o], b[o + 1], b[o + 2], b[o + 3]) === id) return o + 24 <= b.length || id === 'data' ? o : -1;
    const len = dv.getUint32(o + 4, true);
    o += 8 + len + (len & 1);
  }
  return -1;
}
// a file decoded: the browser's own decoder first (at the file's own rate: nothing resampled). WebKit (Safari) may
// hand back an empty buffer for a FLAC it cannot read instead of refusing it, so what it gives is checked against
// the frames the file's header says it holds; a FLAC it gets wrong goes to flac.js. -> an AudioBuffer, or flac.js's
// stand-in for one
export const decodes = { browser: 0, flac: 0 };
export async function decodeAudio(buf) {
  const head = new Uint8Array(buf, 0, Math.min(buf.byteLength, 4096));
  const r = nativeRate(head), rate = r >= 8000 && r <= 192000 ? r : 44100, want = nativeFrames(head, buf.byteLength);
  const AC = globalThis.OfflineAudioContext || globalThis.webkitOfflineAudioContext;
  try {
    const ctx = new AC(1, 1, rate);
    const ab = await new Promise((res, rej) => {   // (the callback form too: older Safari)
      const p = ctx.decodeAudioData(buf.slice(0), res, (e) => rej(e || new Error('a sample could not be decoded')));
      if (p && p.then) p.then(res, () => {});
    });
    if (!ab.length || (want && Math.abs(ab.length - want) > 2)) throw new Error(`the browser made ${ab.length} of its ${want || 'some'} frames`);
    decodes.browser++;
    return ab;
  } catch (e) {
    const b = new Uint8Array(buf);
    if (!isFlac(b)) throw e;
    decodes.flac++;
    return decodeFlac(b);
  }
}
// a zone's part of a decoded file, as 16-bit PCM (two channels at most, or the two as one) with its loop; a note that
// does not loop and is longer than its cap (slotPlan) ends there, faded
export function cut(ab, z, mono) {
  const src = Math.min(2, ab.numberOfChannels), ch = mono ? 1 : src, off = Math.max(0, Math.min(ab.length, z.off || 0));
  const L = loopIn(z, ab.length);
  let end = L ? L.le : z.end != null ? Math.min(ab.length, z.end + 1) : ab.length;   // (past a loop's end is never heard)
  if (!L && z.cap && end - off > z.cap) end = off + z.cap;
  const frames = Math.max(0, end - off), d = new Int16Array(frames * ch);
  const fade = !L && z.cap && frames === z.cap ? Math.min(11025, frames >> 2) : 0;
  const g = (i) => (fade && i >= frames - fade ? (frames - i) / fade : 1);
  if (ch === 1 && src === 2) {
    const x = ab.getChannelData(0), y = ab.getChannelData(1);
    for (let i = 0; i < frames; i++) { const v = (x[off + i] + y[off + i]) * 16383.5 * g(i); d[i] = v > 32767 ? 32767 : v < -32768 ? -32768 : Math.round(v); }
  } else for (let c = 0; c < ch; c++) {
    const x = ab.getChannelData(c);
    for (let i = 0; i < frames; i++) { const v = x[off + i] * 32767 * g(i); d[i * ch + c] = v > 32767 ? 32767 : v < -32768 ? -32768 : Math.round(v); }
  }
  return { data: d, frames, rate: ab.sampleRate, ls: L ? L.ls - off : 0, le: L ? L.le - off : 0, ch };
}

// ---------------------------------------------------------------- loudness (ITU-R BS.1770's K weighting) --------
function biquad(x, b0, b1, b2, a1, a2) {
  const y = new Float32Array(x.length);
  let x1 = 0, x2 = 0, y1 = 0, y2 = 0;
  for (let i = 0; i < x.length; i++) { const v = b0 * x[i] + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2; x2 = x1; x1 = x[i]; y2 = y1; y1 = v; y[i] = v; }
  return y;
}
function kweight(x, fs) {
  let K = Math.tan(Math.PI * 1681.974450955533 / fs);
  const Vh = Math.pow(10, 3.999843853973347 / 20), Vb = Math.pow(Vh, 0.4996667741545416), Q1 = 0.7071752369554196, a0 = 1 + K / Q1 + K * K;
  const y = biquad(x, (Vh + Vb * K / Q1 + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q1 + K * K) / a0, 2 * (K * K - 1) / a0, (1 - K / Q1 + K * K) / a0);
  K = Math.tan(Math.PI * 38.13547087602444 / fs);
  const Q2 = 0.5003270373238773, c0 = 1 + K / Q2 + K * K;
  return biquad(y, 1 / c0, -2 / c0, 1 / c0, 2 * (K * K - 1) / c0, (1 - K / Q2 + K * K) / c0);
}
export function momentaryMax(m) {                 // the loudest 400 ms of a sample (its channels as one), LUFS
  const n = Math.min(m.frames, m.rate * 4), x = new Float32Array(n);
  for (let i = 0; i < n; i++) { let v = 0; for (let c = 0; c < m.ch; c++) v += m.data[i * m.ch + c]; x[i] = v / (m.ch * 32768); }
  const y = kweight(x, m.rate), w = Math.round(0.4 * m.rate), hop = Math.round(0.1 * m.rate);
  let best = -200;
  for (let o = 0; o === 0 || o + w <= y.length; o += hop) {
    let e = 0; const k = Math.min(w, y.length - o);
    for (let i = 0; i < k; i++) e += y[o + i] * y[o + i];
    best = Math.max(best, -0.691 + 10 * Math.log10(e / w + 1e-20));
    if (o + w >= y.length) break;
  }
  return best;
}

// ---------------------------------------------------------------- the engine's sound (agb_sound) -----------------
const S = { STRIKE: 0, PRESS: 1, SLIDE: 2, LIFT: 3, M1: 4, M2: 5, M3: 6 };
const D = { CUT: 1, DRIVE: 9, VIB: 12, ATK: 16, REL: 18 };
// the five dimensions as ROLI's own presets mostly wire them (STRIKE level and brightness, PRESS swell and vibrato,
// SLIDE the filter, LIFT the release) and three macros named for what they do; in the middle each leaves the sound as it
// was made (tools/bank/agbank.mjs, opened up for full-rate samples)
export function melodicSound(s, gain) {
  const pad = s.cat === CAT.PAD;
  const r = Math.min(4, Math.max(0.08, s.release ?? (pad ? 1.2 : 0.4)));
  return { name: s.name, cat: s.cat, kit: 0, mono: 0, oct: 0, col: s.col, mac: ['TONE', 'SWELL', 'RELEASE'], ftype: 1, lshape: 0,
    cut: 118, res: 0.1, ktrk: 0.25, drive: 0, a: 0.002, d: 1, s: 1, r, a2: 0.002, d2: 0.5, s2: 0, r2: 0.3, e2cut: 0, lrate: 0, lvib: 0, lcut: 0,
    gain, cho: pad ? 0.3 : 0.15, dly: 0.15, rev: pad ? 0.45 : 0.3,
    rt: [[S.STRIKE, D.CUT, 0, 28], [S.PRESS, D.CUT, 0, 22], [S.PRESS, D.VIB, 1, 18], [S.SLIDE, D.CUT, 0, 25], [S.LIFT, D.REL, 0, -50],
      [S.M1, D.CUT, 0, 35], [S.M2, D.ATK, 0, 100], [S.M3, D.REL, 0, 70]] };
}
export function kitSound(s, gain) {
  return { name: s.name, cat: CAT.DRUMS, kit: 1, mono: 0, oct: 0, col: s.col, mac: ['TONE', 'PUNCH', 'LENGTH'], ftype: 1, lshape: 0,
    cut: 132, res: 0, ktrk: 0, drive: 0, a: 0.0005, d: 1, s: 1, r: 8, a2: 0.001, d2: 0.5, s2: 0, r2: 0.3, e2cut: 0, lrate: 0, lvib: 0, lcut: 0,
    gain, cho: 0, dly: 0.05, rev: 0.12,
    rt: [[S.STRIKE, D.CUT, 0, 20], [S.PRESS, D.DRIVE, 0, 30], [S.SLIDE, D.CUT, 0, 25], [S.M1, D.CUT, 0, 40], [S.M2, D.DRIVE, 0, 50], [S.M3, D.REL, 0, -90]] };
}
function ascii(dv, o, t, n) { const s = String(t).toUpperCase().replace(/[^ -~]/g, ' '); for (let i = 0; i < n; i++) dv.setUint8(o + i, i < s.length ? s.charCodeAt(i) : 0); }
const FLOATS = ['cut', 'res', 'ktrk', 'drive', 'a', 'd', 's', 'r', 'a2', 'd2', 's2', 'r2', 'e2cut', 'lrate', 'lvib', 'lcut', 'gain', 'cho', 'dly', 'rev'];
export function packSound(s) {                           // app/ag_bank.h agb_sound, as tools/bank/agb.mjs writes it
  const b = new Uint8Array(184), dv = new DataView(b.buffer);
  ascii(dv, 0, s.name, 15);
  dv.setUint8(16, s.cat); dv.setUint8(17, s.kit); dv.setUint8(18, s.mono); dv.setInt8(19, s.oct); dv.setUint8(20, s.ftype); dv.setUint8(21, s.lshape);
  dv.setUint32(28, s.col[0] & 0xffffff, true); dv.setUint32(32, s.col[1] & 0xffffff, true);
  for (let m = 0; m < 3; m++) ascii(dv, 36 + 12 * m, s.mac[m], 11);
  FLOATS.forEach((k, i) => dv.setFloat32(72 + 4 * i, s[k], true));
  s.rt.forEach((t, r) => { dv.setUint8(152 + 4 * r, t[0]); dv.setUint8(153 + 4 * r, t[1]); dv.setUint8(154 + 4 * r, t[2] ? 1 : 0); dv.setInt8(155 + 4 * r, t[3]); });
  return b;
}
