// Checks sound packs on a computer with the iPad apps' own code (zip.js, packs.js): which sounds each zip gives, what
// is left out and why, how much storage the iPad needs for them and how each sound fits a slot of the engine. Reads
// each zip's directory and only the first bytes of each sample; nothing is written, nothing is sent anywhere.
//   node ipad/tools/packcheck.mjs ZIP... [--json report.json] [--quiet] [--decode]
// --decode: every FLAC the packs play also decoded by core/flac.js (ATELIER's fallback decoder) and checked against the
// MD5 its encoder stored (every sample right), with the time it took.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
import fs from 'fs/promises';
import zlib from 'zlib';
import path from 'path';
import { openZip } from '../core/zip.js';
import { scanZip, packFiles, audioInfo, slotPlan, loopIn, CAT } from '../core/packs.js';
import { BUDGET } from '../core/library.js';
import { decodeFlac, isFlac } from '../core/flac.js';
import crypto from 'crypto';
const dec = { files: 0, right: 0, wrong: [], noMd5: 0, samples: 0, ms: 0 };
function checkFlac(name, b) {                     // flac.js against the MD5 in the file's STREAMINFO
  const t0 = process.hrtime.bigint(), a = decodeFlac(b);
  dec.ms += Number(process.hrtime.bigint() - t0) / 1e6; dec.files++;
  const bps = (((b[20] & 1) << 4) | (b[21] >> 4)) + 1, by = Math.ceil(bps / 8), full = Math.pow(2, bps - 1);
  const md5 = Buffer.from(b.subarray(26, 42));
  dec.samples += a.length * a.numberOfChannels;
  if (md5.every((x) => !x)) { dec.noMd5++; return; }
  const out = Buffer.alloc(a.length * a.numberOfChannels * by), ch = [];
  for (let c = 0; c < a.numberOfChannels; c++) ch.push(a.getChannelData(c));
  let o = 0;
  for (let i = 0; i < a.length; i++) for (let c = 0; c < ch.length; c++) { out.writeIntLE(Math.round(ch[c][i] * full), o, by); o += by; }
  if (crypto.createHash('md5').update(out).digest().equals(md5)) dec.right++; else dec.wrong.push(name);
}

const args = process.argv.slice(2), zips = [], opt = {};
for (let i = 0; i < args.length; i++) {
  if (args[i] === '--json') opt.json = args[++i];
  else if (args[i] === '--quiet') opt.quiet = true;
  else if (args[i] === '--decode') opt.decode = true;
  else zips.push(args[i]);
}
if (!zips.length) { console.error('usage: node packcheck.mjs ZIP... [--json report.json] [--quiet]'); process.exit(2); }
const CATN = Object.fromEntries(Object.entries(CAT).map(([k, v]) => [v, k]));
const MB = (n) => (n / 1048576).toFixed(1);

async function fileSource(p) {
  const fh = await fs.open(p, 'r'), st = await fh.stat();
  return { fh, size: st.size, read: async (o, n) => { const b = Buffer.alloc(n); const { bytesRead } = await fh.read(b, 0, n, o); return new Uint8Array(b.buffer, b.byteOffset, bytesRead); } };
}
const inflate = async (x) => new Uint8Array(zlib.inflateRawSync(x));
async function headOf(zip, src, name) {          // an entry's first 64 KB (only as much as is needed is inflated)
  const en = zip.entries.get(name);
  const h = await src.read(en.local, 30), hv = new DataView(h.buffer, h.byteOffset, h.byteLength);
  const start = en.local + 30 + hv.getUint16(26, true) + hv.getUint16(28, true);
  const raw = await src.read(start, Math.min(en.csize, 262144));
  if (en.method === 0) return raw.subarray(0, 65536);
  return new Uint8Array(zlib.inflateRawSync(raw, { finishFlush: zlib.constants.Z_SYNC_FLUSH })).subarray(0, 65536);
}

const report = [];
let allSounds = 0, allSkipped = 0, allStore = 0, problems = 0;
for (const zp of zips) {
  const name = path.basename(zp).replace(/\.zip$/i, '');
  let src;
  try {
    src = await fileSource(zp);
    const zip = await openZip(src, inflate);
    const packs = (await scanZip(zip, name)).filter((p) => p.sounds.length || p.skipped.length);
    const r = { zip: path.basename(zp), bytes: src.size, packs: [] };
    if (!packs.length) r.error = 'no NOISE pack, rendered kits or .sfz inside';
    for (const p of packs) {
      const files = packFiles(p), meta = {}, bad = [];
      let store = 0;
      for (const f of files) {
        store += zip.entries.get(f).usize;
        const a = audioInfo(await headOf(zip, src, f));
        if (opt.decode && /\.flac$/i.test(f)) { const fb = await zip.bytes(f); if (isFlac(fb)) checkFlac(`${p.name}/${f}`, fb); }
        if (a) meta[f] = [a.rate, a.frames, a.ch];
        else bad.push(f);
      }
      const sounds = p.sounds.map((s) => {
        const plan = slotPlan(s.zones, meta, BUDGET), notes = [];
        const layers = new Set(s.zones.map((z) => `${z.lovel}-${z.hivel}`)).size;
        for (const z of s.zones) {
          const m = meta[z.f];
          if (m && z.le != null && !loopIn(z, m[1])) notes.push(`a loop that does not fit ${path.basename(z.f)} (it plays once)`);
        }
        if (plan.mono) notes.push('plays in mono');
        if (plan.firm) notes.push('plays its firm layer only');
        if (plan.cap) notes.push(`long notes end after ${(plan.cap / 44100).toFixed(1)} s`);
        if (!plan.fits) notes.push(`does not fit (${MB(plan.bytes)} MB)`);
        const rates = [...new Set(s.zones.map((z) => (meta[z.f] || [0])[0]))].join('/'), chans = [...new Set(s.zones.map((z) => (meta[z.f] || [0, 0, 0])[2]))].join('/');
        return { name: s.name, kind: s.kind, cat: s.kind === 'kit' ? 'KIT' : CATN[s.cat], zones: s.zones.length, layers,
          loops: s.zones.filter((z) => z.le != null).length, rates, chans, mb: +MB(plan.bytes), notes: [...new Set(notes)] };
      });
      const unplayable = sounds.filter((s) => s.notes.some((n) => /does not fit/.test(n))).length;
      problems += unplayable + bad.length;
      allSounds += sounds.length; allSkipped += p.skipped.length; allStore += store;
      r.packs.push({ name: p.name, kind: p.kind, sounds, skipped: p.skipped, files: files.length, storeMB: +MB(store), unreadable: bad });
    }
    report.push(r);
  } catch (e) {
    report.push({ zip: path.basename(zp), error: e.message || String(e) });
    problems++;
  } finally { if (src) await src.fh.close(); }
}

for (const r of report) {
  if (r.error) { console.log(`${r.zip}: ${r.error}`); continue; }
  for (const p of r.packs) {
    const whys = {}; for (const x of p.skipped) whys[x.why.replace(/\(.*\)/, '(...)')] = (whys[x.why.replace(/\(.*\)/, '(...)')] || 0) + 1;
    const big = p.sounds.reduce((b, s) => (s.mb > b.mb ? s : b), { mb: 0 });
    console.log(`${p.name} (${r.zip}, ${MB(r.bytes)} MB): ${p.sounds.length} sounds, ${p.skipped.length} left out; ${p.files} files, ${p.storeMB} MB on the iPad; largest in memory ${big.name || '-'} ${big.mb} MB`);
    for (const [w, n] of Object.entries(whys)) console.log(`    left out ${n}: ${w}`);
    if (p.unreadable.length) console.log(`    ${p.unreadable.length} files whose header was not read (the iPad still decodes them): ${p.unreadable.slice(0, 3).join(', ')}`);
    if (!opt.quiet) for (const s of p.sounds) console.log(`    ${s.name.padEnd(28)} ${s.cat.padEnd(6)} ${String(s.zones).padStart(4)} zones ${s.layers} layers ${s.loops ? 'looped ' : ''}${s.rates} Hz ${s.chans} ch ${s.mb} MB${s.notes.length ? '  ' + s.notes.join('; ') : ''}`);
  }
}
if (opt.decode) {
  console.log(`\nflac.js: ${dec.files} FLAC files decoded, ${dec.right} match their MD5, ${dec.wrong.length} do not, ${dec.noMd5} carry none; ${(dec.samples / dec.ms / 1000).toFixed(1)} M samples a second`);
  for (const w of dec.wrong.slice(0, 10)) console.log('    wrong: ' + w);
  problems += dec.wrong.length;
}
console.log(`\n${allSounds} sounds, ${allSkipped} left out, ${MB(allStore)} MB of storage on the iPad; ${problems} problems.`);
if (opt.json) await fs.writeFile(opt.json, JSON.stringify(report, null, 1));
process.exit(problems ? 1 : 0);
