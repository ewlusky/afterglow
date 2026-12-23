#!/usr/bin/env node
// What `asc.mjs ready` asks of App Store Connect before a build of the synth goes out, held against a pretend one.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
//
//   node apple/Synth/tools/asctest.mjs            (nothing leaves the machine: the key is made here, Apple is a table)
//
// The tool itself runs, in a process of its own, with this file loaded first in the place of `fetch`.
import { strict as assert } from 'node:assert';
import { spawnSync } from 'node:child_process';
import { generateKeyPairSync } from 'node:crypto';
import { fileURLToPath } from 'node:url';

const SYNTH = 'com.evanlusky.synth', OTHER = 'com.evanlusky.afterglow', GROUP = 'Every build';

if (process.env.PRETEND) {
  const at = JSON.parse(process.env.PRETEND);
  // what is there: ids, apps { bundle: { groups: [{ id, name, inside, people }] } }
  const says = (status, body) => new Response(body && JSON.stringify(body), { status });
  globalThis.fetch = async (url, { method, headers, body } = {}) => {
    const { pathname: path, searchParams: q, host } = new URL(url);
    assert.equal(host, 'api.appstoreconnect.apple.com');
    assert.match(headers.authorization, /^Bearer [\w-]+\.[\w-]+\.[\w-]+$/);
    const sent = body && JSON.parse(body).data;
    if (method === 'POST') console.log(`@ ${path} ${sent.attributes.identifier ?? sent.attributes.name ?? 'a person'}`);
    const groups = Object.values(at.apps).flatMap((a) => a.groups);
    if (path === '/v1/bundleIds' && method === 'GET') {
      // (Apple's filter finds longer ones too, and plug-ins' among them)
      return says(200, { data: at.ids.filter((x) => x.startsWith(q.get('filter[identifier]'))).map((identifier) => ({ attributes: { identifier } })) });
    }
    if (path === '/v1/bundleIds') { assert.match(sent.attributes.name, /^[A-Za-z0-9 ]+$/); at.ids.push(sent.attributes.identifier); return says(201, { data: sent }); }
    if (path === '/v1/apps') {
      const hits = Object.keys(at.apps).filter((x) => x.startsWith(q.get('filter[bundleId]')));
      return says(200, { data: hits.map((x) => ({ id: x, attributes: { bundleId: x, name: `the entry of ${x}` } })) });
    }
    let m = path.match(/^\/v1\/apps\/(.+)\/betaGroups$/);
    if (m) return says(200, { data: at.apps[m[1]].groups.map((g) => ({ id: g.id, attributes: { name: g.name, isInternalGroup: g.inside } })) });
    m = path.match(/^\/v1\/betaGroups\/(.+)\/betaTesters$/);
    if (m) return says(200, { data: groups.find((g) => g.id === m[1]).people.map((email) => ({ attributes: { email } })) });
    if (path === '/v1/betaGroups') {
      assert.deepEqual([sent.attributes.isInternalGroup, sent.attributes.hasAccessToAllBuilds], [true, true]);
      const made = { id: 'made', name: sent.attributes.name, inside: true, people: [] };
      at.apps[sent.relationships.app.data.id].groups.push(made);
      return says(201, { data: { id: made.id, attributes: sent.attributes } });
    }
    if (path === '/v1/betaTesters') {
      if (at.refuses) return says(409, { errors: [{ code: 'STATE_ERROR', detail: `Tester(s) cannot be assigned: ${sent.attributes.email}` }] });
      groups.find((g) => g.id === sent.relationships.betaGroups.data[0].id).people.push(sent.attributes.email);
      return says(201, { data: sent });
    }
    throw new Error(`the pretend Apple knows no ${method} ${path}`);
  };
} else {
  const { privateKey } = generateKeyPairSync('ec', { namedCurve: 'P-256' });
  const key = privateKey.export({ type: 'pkcs8', format: 'pem' });
  const here = fileURLToPath(import.meta.url), tool = fileURLToPath(new URL('../../tools/asc.mjs', import.meta.url));
  const run = (at, ...words) => {
    const r = spawnSync(process.execPath, ['--import', `file://${here}`, tool, ...words], { encoding: 'utf8',
      env: { PATH: process.env.PATH, PRETEND: JSON.stringify(at), ASC_KEY_P8: key, ASC_KEY_ID: 'K', ASC_ISSUER_ID: 'I' } });
    const said = r.stdout + r.stderr;
    assert(!said.includes('someone@'), `an address was printed:\n${said}`);
    return { code: r.status, said, asked: r.stdout.split('\n').filter((l) => l.startsWith('@ ')).map((l) => l.slice(2)) };
  };
  const others = () => ({ [OTHER]: { groups: [{ id: 'g1', name: GROUP, inside: true, people: ['Someone@example.org'] },
    { id: 'g2', name: GROUP, inside: false, people: ['someone@else.example'] }] } });
  const ids = [OTHER, SYNTH, `${SYNTH}.AU`];
  let r, n = 0;
  const check = (what, ...so) => { for (const x of so) assert(x, `${what}\n${r.said}`); n++; };

  r = run({ ids: [OTHER], apps: others() }, 'ready', SYNTH);
  check('no entry: both ids are registered, it says so and ends with 3, and nothing else is made', r.code === 3,
    r.said.includes(`${SYNTH}: no app entry yet`), r.asked.join('|') === `/v1/bundleIds ${SYNTH}|/v1/bundleIds ${SYNTH}.AU`);
  r = run({ ids, apps: others() }, 'ready', SYNTH);
  check('the ids are there: none is registered twice', r.code === 3, r.asked.length === 0);
  r = run({ ids: [`${SYNTH}.AU`], apps: others() }, 'ready', SYNTH);
  check('a longer id is not taken for the app\'s own', r.asked.join() === `/v1/bundleIds ${SYNTH}`);
  r = run({ ids, apps: { ...others(), [SYNTH]: { groups: [] } } }, 'ready', SYNTH);
  check('an entry: its group is made, and whoever tests the other app from the inside is in it (nobody else)', r.code === 0,
    r.asked.join('|') === `/v1/betaGroups ${GROUP}|/v1/betaTesters a person`, r.said.includes('1 of the 1'));
  r = run({ ids, apps: { ...others(), [SYNTH]: { groups: [{ id: 'g3', name: GROUP, inside: true, people: ['someone@example.org'] }] } } }, 'ready', SYNTH);
  check('all is there: nothing is asked for again', r.code === 0, r.asked.length === 0);
  r = run({ ids, refuses: true, apps: { ...others(), [SYNTH]: { groups: [] } } }, 'ready', SYNTH);
  check('Apple refuses the person: it fails, and names nobody', r.code === 1, r.said.includes('cannot be assigned: (address)'));
  r = run({ ids, apps: { [SYNTH]: { groups: [] } } }, 'ready', SYNTH);
  check('nobody to give it to: it fails before a Mac is asked for', r.code === 1, r.said.includes('nobody'));
  r = run({ ids, apps: others() }, 'ready', 'com.example.other');
  check('an app that is not ours is left alone', r.code === 1, r.asked.length === 0);
  console.log(`asctest: ${n} checks passed`);
}
