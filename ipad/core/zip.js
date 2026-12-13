// A ZIP reader for the iPad apps' library: the central directory read from the end of the file, then only the entries
// that are needed, each read from its own place (a 350 MB pack is never read whole). Runs in a page (a File, and the
// browser's DecompressionStream) and under Node (a file handle and zlib: ipad/tools/packcheck.mjs), the same code.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
//   const zip = await openZip(src, inflate)    src: { size, read(offset, length) -> Promise<Uint8Array> }
//   zip.names                                  every entry's name (folders left out)
//   await zip.bytes(name), await zip.text(name)
// inflate(Uint8Array) -> Promise<Uint8Array> undoes method 8 (deflate); method 0 (stored) needs nothing.

const utf8 = new TextDecoder('utf-8');

export function fileSource(file) {               // a page's File (or Blob)
  return { size: file.size, read: async (o, n) => new Uint8Array(await file.slice(o, o + n).arrayBuffer()) };
}
export async function browserInflate(bytes) {
  const s = new Blob([bytes]).stream().pipeThrough(new DecompressionStream('deflate-raw'));
  return new Uint8Array(await new Response(s).arrayBuffer());
}

export async function openZip(src, inflate) {
  // the end of central directory record: in the last 22 bytes, or before a comment of up to 65535
  const tailLen = Math.min(src.size, 22 + 65535 + 20);
  const tail = await src.read(src.size - tailLen, tailLen);
  const tv = new DataView(tail.buffer, tail.byteOffset, tail.byteLength);
  let e = -1;
  for (let i = tail.length - 22; i >= 0; i--) if (tv.getUint32(i, true) === 0x06054b50) { e = i; break; }
  if (e < 0) throw new Error('not a zip file');
  let count = tv.getUint16(e + 10, true), cdSize = tv.getUint32(e + 12, true), cdOff = tv.getUint32(e + 16, true);
  if (count === 0xffff || cdSize === 0xffffffff || cdOff === 0xffffffff) {   // ZIP64: its locator sits just before
    if (e < 20 || tv.getUint32(e - 20, true) !== 0x07064b50) throw new Error('a ZIP64 file without its locator');
    const at = Number(tv.getBigUint64(e - 20 + 8, true));
    const z = await src.read(at, 56), zv = new DataView(z.buffer, z.byteOffset, z.byteLength);
    if (zv.getUint32(0, true) !== 0x06064b50) throw new Error('a damaged ZIP64 record');
    count = Number(zv.getBigUint64(32, true)); cdSize = Number(zv.getBigUint64(40, true)); cdOff = Number(zv.getBigUint64(48, true));
  }
  const cd = await src.read(cdOff, cdSize), cv = new DataView(cd.buffer, cd.byteOffset, cd.byteLength);
  const entries = new Map();
  let o = 0;
  for (let k = 0; k < count && o + 46 <= cd.length; k++) {
    if (cv.getUint32(o, true) !== 0x02014b50) throw new Error('a damaged central directory');
    const method = cv.getUint16(o + 10, true);
    let csize = cv.getUint32(o + 20, true), usize = cv.getUint32(o + 24, true), local = cv.getUint32(o + 42, true);
    const nl = cv.getUint16(o + 28, true), xl = cv.getUint16(o + 30, true), cl = cv.getUint16(o + 32, true);
    const name = utf8.decode(cd.subarray(o + 46, o + 46 + nl)).replace(/\\/g, '/');
    let x = o + 46 + nl;
    const xe = x + xl;
    while (x + 4 <= xe) {                         // ZIP64 sizes and offset, where the 32-bit ones are full
      const id = cv.getUint16(x, true), len = cv.getUint16(x + 2, true);
      if (id === 1) {
        let p = x + 4;
        if (usize === 0xffffffff) { usize = Number(cv.getBigUint64(p, true)); p += 8; }
        if (csize === 0xffffffff) { csize = Number(cv.getBigUint64(p, true)); p += 8; }
        if (local === 0xffffffff) { local = Number(cv.getBigUint64(p, true)); }
      }
      x += 4 + len;
    }
    if (!name.endsWith('/')) entries.set(name, { name, method, csize, usize, local });
    o = xe + cl;
  }
  async function bytes(name) {
    const en = entries.get(name);
    if (!en) throw new Error(`${name}: not in the zip`);
    const h = await src.read(en.local, 30), hv = new DataView(h.buffer, h.byteOffset, h.byteLength);
    if (hv.getUint32(0, true) !== 0x04034b50) throw new Error(`${name}: a damaged entry`);
    const start = en.local + 30 + hv.getUint16(26, true) + hv.getUint16(28, true);
    const raw = await src.read(start, en.csize);
    if (en.method === 0) return raw;
    if (en.method === 8) {
      const out = await inflate(raw);
      if (out.length !== en.usize) throw new Error(`${name}: inflated to ${out.length} bytes, not ${en.usize}`);
      return out;
    }
    throw new Error(`${name}: packed with method ${en.method}, which this reader does not know`);
  }
  return { names: [...entries.keys()], entries, bytes, text: async (name) => utf8.decode(await bytes(name)) };
}
