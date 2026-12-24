// The synth's parameters: synth_params.json (written by hand, the only place a parameter is described) into C.
//   node apple/Core/synth/tools/gen_params.mjs          writes the three files below
//   node apple/Core/synth/tools/gen_params.mjs --check  fails when they are not what the JSON makes (CI)
//   include/synth_params.h  the numbers: SYNTH_MASTER_VOLUME ..., for C and Swift
//   synth_params.inc        the table: every parameter's key, name, range, start and choices
//   synth_params.ids        the memory: every number ever given out. A host's project and a person's patch name a
//                           parameter by its number or its key for years, so this refuses a number used again, a key
//                           moved to another number, a range made smaller, another unit, another start (a patch from
//                           before the parameter was there opens with it), and a choice taken out or put in the middle
//                           of a list. A parameter that has to go is moved to "retired" in the JSON. It remembers the
//                           sources and targets of the modulation too, which a patch names by their keys.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
import { readFileSync, writeFileSync, existsSync } from 'node:fs'
import { fileURLToPath } from 'node:url'
import { dirname, join, resolve } from 'node:path'

const args = process.argv.slice(2)
const check = args.includes('--check')
// (another folder: the generator's own test, test/genparams.mjs)
const here = args.find(a => !a.startsWith('--')) ? resolve(args.find(a => !a.startsWith('--')))
  : join(dirname(fileURLToPath(import.meta.url)), '..')
const problems = []
const bad = text => problems.push(text)

const spec = JSON.parse(readFileSync(join(here, 'synth_params.json'), 'utf8'))
if (spec.format !== 'synth-params') bad(`format is ${spec.format}`)

const FIELDS = { float: ['curve', 'min', 'max', 'unit'], int: ['min', 'max', 'unit'], enum: ['values'] }
const UNITS = ['', 'dB', '%', 's', 'st', 'ct', 'Hz', 'm', 'oct', ':1']
const TARGET_UNITS = ['dB', '%', 'st', 'ct', 'oct']
const fits = v => typeof v === 'number' && Number.isFinite(v)
const groups = new Map(spec.groups.map(g => [g.key, g]))
const ids = new Set(), keys = new Set()

for (const p of [...spec.params, ...spec.retired]) {
  const who = `${p.key} (${p.id})`
  if (!Number.isInteger(p.id) || p.id < 1 || p.id > 0xffffffff) bad(`${who}: an id is a whole number from 1`)
  if (!/^[a-z][a-z0-9]*\.[a-z][a-z0-9_]*$/.test(p.key)) bad(`${who}: a key is group.name, in small letters and with one dot (a host's key path is made of it)`)
  if (ids.has(p.id)) bad(`${who}: the number is used twice`)
  if (keys.has(p.key)) bad(`${who}: the key is used twice`)
  ids.add(p.id); keys.add(p.key)
}
for (const p of spec.params) {
  const who = `${p.key} (${p.id})`, group = groups.get(p.key.slice(0, p.key.lastIndexOf('.')))
  if (!group) bad(`${who}: no group of that name`)
  else if (p.id < group.ids[0] || p.id > group.ids[1]) bad(`${who}: the numbers of ${group.key} are ${group.ids.join(' to ')}`)
  if (!p.name) bad(`${who}: no name`)
  if (!FIELDS[p.kind]) { bad(`${who}: kind ${p.kind}`); continue }
  const known = ['id', 'key', 'name', 'kind', 'default', 'min_text', ...FIELDS[p.kind]]
  for (const f of FIELDS[p.kind]) if (!(f in p)) bad(`${who}: no ${f}`)
  for (const f of Object.keys(p)) if (!known.includes(f)) bad(`${who}: ${f} means nothing for ${p.kind}`)
  if (p.kind === 'enum') {
    if (!Array.isArray(p.values) || p.values.length < 2 || new Set(p.values).size !== p.values.length) bad(`${who}: its choices`)
    else if (!p.values.includes(p.default)) bad(`${who}: it starts at ${p.default}, which is no choice of its own`)
    for (const v of p.values ?? []) if (/[|"\\]/.test(v)) bad(`${who}: the choice ${v}`)
    continue
  }
  if (!fits(p.min) || !fits(p.max) || !fits(p.default) || !(p.min < p.max) || p.default < p.min || p.default > p.max) bad(`${who}: its range`)
  if (p.kind === 'int' && ![p.min, p.max, p.default].every(Number.isInteger)) bad(`${who}: whole numbers only`)
  if (p.kind === 'float' && !['lin', 'exp'].includes(p.curve)) bad(`${who}: curve ${p.curve}`)
  if (p.curve === 'exp' && !(p.min > 0)) bad(`${who}: an exp curve starts over 0`)
  if (!UNITS.includes(p.unit)) bad(`${who}: unit ${p.unit} (synth_params.c writes the values out: teach it first)`)
}
const sources = spec.sources, targets = spec.targets
for (const [list, fields] of [[sources, ['key', 'name']], [targets, ['key', 'name', 'unit', 'most', 'low', 'high']]]) {
  const seen = new Set()
  for (const x of list) {
    if (seen.has(x.key)) bad(`${x.key}: there twice`)
    seen.add(x.key)
    if (!x.name) bad(`${x.key}: no name`)
    for (const f of Object.keys(x)) if (!fields.includes(f)) bad(`${x.key}: ${f} means nothing here`)
  }
}
for (const x of sources) if (!/^[a-z][a-z0-9]*$/.test(x.key)) bad(`${x.key}: a source's key is one word in small letters`)
for (const x of targets) {
  if (!/^[a-z][a-z0-9]*\.[a-z][a-z0-9_]*$/.test(x.key) || !groups.has(x.key.split('.')[0])) bad(`${x.key}: a target's key is group.name, of a group there is`)
  if (!TARGET_UNITS.includes(x.unit)) bad(`${x.key}: unit ${x.unit}`)
  if (!fits(x.most) || !(x.most > 0)) bad(`${x.key}: "most", the deepest a route may be`)
  if (('low' in x) !== ('high' in x) || ('low' in x && !(fits(x.low) && fits(x.high) && x.low < x.high))) bad(`${x.key}: its limits`)
}

// ---- the memory ----
const line = p => [p.id, p.key, p.kind, ...(p.kind === 'enum' ? [p.values.join('|')] : [p.min, p.max, p.unit || '-']), p.default].join('\t')
const targetLine = x => ['to', x.key, x.unit, x.most, x.low ?? '-', x.high ?? '-'].join('\t')
const memory = new Map(), oldSources = [], oldTargets = []
const memoryFile = join(here, 'synth_params.ids')
if (existsSync(memoryFile)) {
  for (const l of readFileSync(memoryFile, 'utf8').split('\n')) {
    if (!l || l.startsWith('#')) continue
    if (l.startsWith('from\t')) { oldSources.push(l.split('\t')[1]); continue }
    if (l.startsWith('to\t')) { const [, key, unit, most, low, high] = l.split('\t'); oldTargets.push({ key, unit, most, low, high }); continue }
    const [id, key, kind, ...rest] = l.split('\t'), start = rest.pop(), [a, b, unit] = rest
    memory.set(Number(id), { id: Number(id), key, kind, a, b, unit, start, line: l })
  }
}
const now = new Map(spec.params.map(p => [p.id, p])), gone = new Map(spec.retired.map(p => [p.id, p]))
for (const old of memory.values()) {
  const who = `${old.key} (${old.id})`, p = now.get(old.id)
  if (!p) {
    if (gone.get(old.id)?.key !== old.key) bad(`${who} was given out once: it stays in "params", or goes to "retired" with its number and key`)
    continue
  }
  if (p.key !== old.key) bad(`number ${old.id} was ${old.key}, not ${p.key}: a new parameter takes a new number`)
  else if (p.kind !== old.kind) bad(`${who} was of the kind ${old.kind}: a new parameter takes a new number`)
  else if (p.kind === 'enum') {
    const was = old.a.split('|')
    if (was.some((v, i) => p.values[i] !== v)) bad(`${who}: its choices were ${was.join(', ')}: a new one goes to the end`)
  } else if (p.min > Number(old.a) || p.max < Number(old.b)) bad(`${who}: its range was ${old.a} to ${old.b}: it may only grow`)
  else if ((p.unit || '-') !== old.unit) bad(`${who} was in ${old.unit}: a number a patch kept would mean something else`)
  if (p.kind === old.kind && String(p.default) !== old.start) bad(`${who} started at ${old.start}: a patch from before it was there opens with that`)
}
for (const p of spec.retired) if (!memory.has(p.id)) bad(`${p.key} (${p.id}) is retired but was never given out`)
for (const key of oldSources) if (!sources.some(x => x.key === key)) bad(`the source ${key} was there once: patches name it`)
for (const old of oldTargets) {
  const x = targets.find(x => x.key === old.key)
  if (!x) bad(`the target ${old.key} was there once: patches name it`)
  else if (x.unit !== old.unit) bad(`the target ${old.key} was moved in ${old.unit}: the depth a patch kept would mean something else`)
  else if (x.most < Number(old.most)) bad(`the target ${old.key} could be moved by ${old.most}: that may only grow`)
  else if (String(x.low ?? '-') !== old.low || String(x.high ?? '-') !== old.high) bad(`the target ${old.key} stopped at ${old.low} and ${old.high}: a patch that ran against its end would go on`)
}

if (problems.length) {
  for (const p of problems) console.error(`synth_params.json: ${p}`)
  process.exit(1)
}

// ---- the files ----
const LICENCE = 'SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).'
const params = [...spec.params].sort((a, b) => a.id - b.id)
const upper = s => s.toUpperCase().replace(/[^A-Z0-9]+/g, '_')
const number = v => { const s = String(v); return (/[.e]/.test(s) ? s : s + '.0') + 'f' }
const text = s => JSON.stringify(s)

let h = `/* synth_params.h - the synth's parameters by number. MADE from synth_params.json by tools/gen_params.mjs: not written by hand.
 * ${LICENCE} */
#ifndef SYNTH_PARAMS_H
#define SYNTH_PARAMS_H
/* a parameter's number is its address in a host's project and never changes (synth_params.ids) */
enum {
${params.map(p => `  SYNTH_${upper(p.key)} = ${p.id}`).join(',\n')}
};
#define SYNTH_PARAMS ${params.length}
`
for (const p of params.filter(p => p.kind === 'enum')) {
  h += `enum { ${p.values.map((v, i) => `SYNTH_${upper(p.key)}_${upper(v)}${i ? '' : ' = 0'}`).join(', ')} };\n`
}
h += `/* where the modulation comes from and what it moves: places in two lists, for programs. They are not for good: a patch
   names a source and a target by their keys. 0 is none. */
enum { SYNTH_FROM_NONE = 0, ${sources.map(x => `SYNTH_FROM_${upper(x.key)}`).join(', ')}, SYNTH_SOURCES };
enum { SYNTH_TO_NONE = 0, ${targets.map(x => `SYNTH_TO_${upper(x.key)}`).join(', ')}, SYNTH_TARGETS };
#endif
`

let inc = `/* synth_params.inc - the table of parameters. MADE from synth_params.json by tools/gen_params.mjs: not written by hand.
 * ${LICENCE} */
/* the place of each in the table, which is in the order of the numbers */
enum {
${params.map(p => `  I_${upper(p.key)}`).join(',\n')}
};
${params.filter(p => p.kind === 'enum').map(p => `static const char *const VALUES_${upper(p.key)}[] = { ${p.values.map(text).join(', ')} };\n`).join('')}static const synth_param TABLE[SYNTH_PARAMS] = {
${params.map(p => {
  const e = p.kind === 'enum', group = groups.get(p.key.slice(0, p.key.lastIndexOf('.')))
  return `  { ${p.id}, ${text(p.key)}, ${text(p.name)}, ${text(group.name)}, ${text(p.unit ?? '')}, SYNTH_KIND_${upper(p.kind)}, ` +
    `${p.curve === 'exp' ? 'SYNTH_CURVE_EXP' : 'SYNTH_CURVE_LIN'}, ${number(e ? 0 : p.min)}, ${number(e ? p.values.length - 1 : p.max)}, ` +
    `${number(e ? p.values.indexOf(p.default) : p.default)}, ${e ? p.values.length : 0}, ${e ? `VALUES_${upper(p.key)}` : '0'}, ${p.min_text ? text(p.min_text) : '0'} }`
}).join(',\n')}
};
static const synth_source SOURCES[SYNTH_SOURCES] = {
  { "", "None" },
${sources.map(x => `  { ${text(x.key)}, ${text(x.name)} }`).join(',\n')}
};
/* (one with no limits has two zeros there) */
static const synth_target TARGETS[SYNTH_TARGETS] = {
  { "", "None", "", "", 0, 0, 0 },
${targets.map(x => `  { ${text(x.key)}, ${text(x.name)}, ${text(groups.get(x.key.split('.')[0]).name)}, ${text(x.unit)}, ${[x.most, x.low ?? 0, x.high ?? 0].map(number).join(', ')} }`).join(',\n')}
};
`

const remembered = new Map([...memory.values()].map(m => [m.id, m.line]))
for (const p of params) remembered.set(p.id, line(p))
const mem = '# Every parameter number ever given out: number, key, kind, range and unit or choices, start. Kept by tools/gen_params.mjs.\n' +
  [...remembered.entries()].sort((a, b) => a[0] - b[0]).map(e => e[1] + '\n').join('') +
  "# Every source and target of the modulation: key; of a target its unit, the deepest a route may be, and where it stops.\n" +
  sources.map(x => `from\t${x.key}\n`).join('') + targets.map(x => targetLine(x) + '\n').join('')

let stale = 0
for (const [name, content] of [['include/synth_params.h', h], ['synth_params.inc', inc], ['synth_params.ids', mem]]) {
  const file = join(here, name)
  if (existsSync(file) && readFileSync(file, 'utf8') === content) continue
  if (check) { console.error(`${name} is not what synth_params.json makes: run node apple/Core/synth/tools/gen_params.mjs`); stale++ }
  else { writeFileSync(file, content); console.log(`wrote ${name}`) }
}
if (stale) process.exit(1)
console.log(`${params.length} parameters, ${spec.retired.length} retired, ${sources.length} sources, ${targets.length} targets: as synth_params.json says`)
