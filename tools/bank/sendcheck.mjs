#!/usr/bin/env node
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
// sendcheck: send.html's protocol (the page that writes a bank from Chrome) run against agb.mjs and against a stand-in
// FM-1 that answers as app/app.c does (and loses an answer now and then): the frames must be agb.mjs's, byte for
// byte, and the stand-in must end up holding the bank. build.sh check runs it.
//   node tools/bank/sendcheck.mjs BANK.agb
import { readFileSync } from 'node:fs'
import { dirname, join } from 'node:path'
import { fileURLToPath } from 'node:url'
import * as agb from './agb.mjs'

const here = dirname(fileURLToPath(import.meta.url))
const html = readFileSync(join(here, 'send.html'), 'utf8')
const a = html.indexOf('// ---- protocol'), b = html.indexOf('// ---- end protocol ----')
if (a < 0 || b < 0) throw new Error('send.html: the protocol markers are gone')
const P = new Function(`${html.slice(a, b)}\nreturn agProtocol()`)()
const bytes = new Uint8Array(readFileSync(process.argv[2] || 'build/test.agb'))
let fails = 0
const check = (ok, what) => { console.log(`  ${ok ? 'ok' : 'FAIL'} ${what}`); if (!ok) fails++ }
const same = (x, y) => x.length === y.length && x.every((v, i) => v === y[i])

// the file, read as the FM-1 reads it
const mine = P.readBank(bytes), theirs = agb.read(bytes)
check(mine.name === theirs.name && mine.total === theirs.total && mine.sounds === theirs.sounds.length &&
  mine.crc === agb.crc32(bytes, agb.HEAD, theirs.total), `reads the bank as agb.mjs does ("${mine.name}", ${mine.total} B)`)
const bad = bytes.slice(); bad[bad.length - 1] ^= 1
let refused = false
try { P.readBank(bad) } catch (_) { refused = true }
check(refused, 'refuses a bank with a changed byte')

// a stand-in FM-1: app.c's answers, every 7th DATA answer lost
const dev = { writing: 0, total: 0, crc: 0, sounds: 0, name: '', buf: new Uint8Array(agb.CAPACITY ?? 386304), want: 0, wcrc: 0, n: 0 }
const sent = [], answers = []
const reply = (cmd, body) => answers.push(Uint8Array.from([0xf0, ...agb.SX, cmd, ...body, 0xf7]))
const unpack = (q) => { const o = []; for (let i = 0; i < q.length; i += 8) for (let j = 1; j < 8 && i + j < q.length; j++) o.push(q[i + j] | (((q[i] >> (j - 1)) & 1) << 7)); return o }
function device(p) {
  sent.push(p)
  const c = p[4], q = p.slice(5, -1)
  if (c === 1) return reply(0x11, [1, dev.writing, ...agb.u32(386304), ...agb.u32(dev.total), ...agb.u32(dev.crc), dev.sounds, 31,
    ...[...dev.name].map((x) => x.charCodeAt(0))])
  if (c === 2) {
    const t = agb.get32(q, 0)
    if (t > 386304) return reply(0x12, [2])
    if (!dev.busyOnce) { dev.busyOnce = 1; return reply(0x12, [7]) }      // the old bank's voices still playing: once
    Object.assign(dev, { writing: 1, want: t, wcrc: agb.get32(q, 5), total: 0, crc: 0, sounds: 0, name: '' })
    return reply(0x12, [0])
  }
  if (c === 3) {
    const off = agb.get32(q, 0), n = q[5] | (q[6] << 7), d = unpack(q.slice(7))
    if (!dev.writing) return reply(0x13, [...agb.u32(off), 1])
    if (d.length !== n || off + n > dev.want) return reply(0x13, [...agb.u32(off), 4])
    dev.buf.set(d, off)
    if (++dev.n % 7 === 3) return                                       // the answer lost
    return reply(0x13, [...agb.u32(off), 0])
  }
  if (c === 4) {
    dev.writing = 0
    if (agb.crc32(dev.buf, agb.HEAD, dev.want) !== dev.wcrc) return reply(0x14, [5, 0])
    const r = agb.read(dev.buf.subarray(0, dev.want))
    Object.assign(dev, { total: dev.want, crc: dev.wcrc, sounds: r.sounds.length, name: r.name })
    return reply(0x14, [0, dev.sounds])
  }
  if (c === 5) { Object.assign(dev, { total: 0, crc: 0, sounds: 0, name: '' }); return reply(0x15, [0]) }
}
const io = { send: (f) => device(Uint8Array.from(f)), next: async () => answers.shift() || null }
const fm1 = P.client(io)

const h0 = await fm1.hello()
check(h0 && h0.capacity === 386304 && h0.total === 0 && h0.builtin === 31, 'HELLO: room, no bank, 31 built in')
let last = 0
const r = await fm1.write(mine, (n) => { last = n })
check(r.sounds === theirs.sounds.length && last === mine.total, `writes it (${r.sounds} sounds, ${r.resent} frames sent again for lost answers)`)
check(same(dev.buf.subarray(0, mine.total), bytes.subarray(0, mine.total)), 'the stand-in holds the bank byte for byte')
// the frames are agb.mjs's own
const datas = sent.filter((p) => p[4] === 3), offs = [...new Set(datas.map((p) => agb.get32(p, 5)))]
const begins = sent.filter((p) => p[4] === 2)
check(begins.length === 2 && same(begins[1], agb.begin(bytes.subarray(0, mine.total))), 'BEGIN as agb.mjs makes it (again after busy)')
check(offs.length === Math.ceil(mine.total / agb.CHUNK) && datas.every((p) => {
  const off = agb.get32(p, 5)
  return same(p, agb.data(bytes, off, Math.min(agb.CHUNK, mine.total - off)))
}), `${offs.length} DATA frames as agb.mjs makes them`)
check(same(sent.filter((p) => p[4] === 4)[0], agb.end()), 'END as agb.mjs makes it')
const h1 = await fm1.hello()
check(h1 && h1.total === mine.total && h1.crc === mine.crc && h1.name === mine.name, `HELLO after: "${h1 && h1.name}"`)
await fm1.erase()
const h2 = await fm1.hello()
check(h2 && h2.total === 0, 'ERASE: no bank')
console.log(fails ? `sendcheck: ${fails} failed` : 'sendcheck: send.html speaks the bank protocol')
process.exit(fails ? 1 : 0)
