// The parameters' generator (tools/gen_params.mjs): what it makes is what is committed, and it refuses the changes that
// would break a person's patches or a host's projects. Run by run.sh.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
import { cpSync, mkdtempSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs'
import { spawnSync } from 'node:child_process'
import { tmpdir } from 'node:os'
import { dirname, join } from 'node:path'
import { fileURLToPath } from 'node:url'

const synth = join(dirname(fileURLToPath(import.meta.url)), '..')
const gen = (folder, ...more) => spawnSync(process.execPath, [join(synth, 'tools/gen_params.mjs'), folder, ...more], { encoding: 'utf8' })
let fails = 0
const ok = (good, what) => { console.log(`${good ? 'ok  ' : 'FAIL'} ${what}`); if (!good) fails++ }

const now = gen(synth, '--check')
ok(now.status === 0, 'the generated files are what synth_params.json makes')
if (now.status) console.log(now.stderr)

const spec = JSON.parse(readFileSync(join(synth, 'synth_params.json'), 'utf8'))
const find = (s, key) => s.params.find(p => p.key === key)
/* the parameters changed by `change` in a copy of the folder -> what the generator said */
const attempt = change => {
  const folder = mkdtempSync(join(tmpdir(), 'synth-'))
  try {
    mkdirSync(join(folder, 'include'))
    for (const f of ['synth_params.ids', 'synth_table.inc', 'include/synth_params.h']) cpSync(join(synth, f), join(folder, f))
    const s = structuredClone(spec)
    change(s)
    writeFileSync(join(folder, 'synth_params.json'), JSON.stringify(s))
    const r = gen(folder)
    return { ...r, header: readFileSync(join(folder, 'include/synth_params.h'), 'utf8'), ids: readFileSync(join(folder, 'synth_params.ids'), 'utf8') }
  } finally { rmSync(folder, { recursive: true, force: true }) }
}
const refuses = (what, change, why) => {
  const r = attempt(change)
  const good = r.status === 1 && why.test(r.stderr) && r.header === readFileSync(join(synth, 'include/synth_params.h'), 'utf8')
  ok(good, `refused: ${what}`)
  if (!good) console.log(`     it said (${r.status}): ${r.stderr}${r.stdout}`)
}
refuses('a parameter taken away', s => { s.params = s.params.filter(p => p.key !== 'amp.decay') }, /amp\.decay.*retired/)
refuses('a number given to another parameter', s => { find(s, 'amp.decay').key = 'amp.hold' }, /number 202 was amp\.decay/)
refuses('a number used twice', s => { find(s, 'amp.decay').id = 201 }, /used twice/)
refuses('a range made smaller', s => { find(s, 'amp.attack').max = 5 }, /may only grow/)
refuses('another unit', s => { find(s, 'amp.sustain').unit = 'dB' }, /was in %/)
refuses('another start', s => { find(s, 'amp.sustain').default = 60 }, /started at 70/)
refuses('another choice to start with', s => { find(s, 'play.strike_curve').default = 'Hard' }, /started at Straight/)
refuses('a choice put in the middle', s => { find(s, 'play.strike_curve').values.splice(1, 0, 'Softer') }, /goes to the end/)
refuses('another kind', s => { const p = find(s, 'play.voices'); p.kind = 'float'; p.curve = 'lin' }, /was of the kind int/)
refuses('a start outside the range', s => { find(s, 'amp.attack').default = 11 }, /its range/)
refuses('a number outside its group', s => { s.params.push({ ...find(s, 'amp.decay'), id: 5, key: 'amp.hold' }) }, /the numbers of amp/)
refuses('a word that means nothing', s => { find(s, 'amp.decay').maximum = 3 }, /means nothing/)

const grown = attempt(s => {
  find(s, 'amp.attack').max = 30
  find(s, 'play.strike_curve').values.push('Steps')
  s.params = s.params.filter(p => p.key !== 'amp.decay')
  s.retired.push({ id: 202, key: 'amp.decay' })
  s.params.push({ id: 205, key: 'amp.hold', name: 'Hold', kind: 'float', unit: 's', min: 0, max: 1, default: 0, curve: 'lin' })
})
ok(grown.status === 0 && /SYNTH_AMP_HOLD = 205/.test(grown.header) && !/SYNTH_AMP_DECAY/.test(grown.header) && /^202\tamp\.decay/m.test(grown.ids) && /^201\tamp\.attack\tfloat\t0\.001\t30\ts\t0\.005$/m.test(grown.ids),
  'taken: a wider range, a choice more at the end, a new parameter, and one retired whose number is remembered')
if (grown.status) console.log(grown.stderr)
process.exit(fails ? 1 : 0)
