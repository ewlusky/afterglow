#!/usr/bin/env node
// The few things of App Store Connect that TestFlight needs, over Apple's own API. Node 20 or newer, nothing to install.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
//   node apple/tools/asc.mjs ids                    register both apps' bundle ids (those that are not there yet)
//   node apple/tools/asc.mjs apps                   which app has its entry in App Store Connect (made by hand, on the site:
//                                                   Apple's API cannot), and its newest builds
//   node apple/tools/asc.mjs tester EMAIL           an internal group that gets every build, with this person in it
//                                                   (the person must be a user of the App Store Connect team)
//   node apple/tools/asc.mjs wait BUNDLE NUMBER [NOTES]   wait until Apple has worked through a build; NOTES: "What to Test"
//   node apple/tools/asc.mjs team                   the team's id, alone (for a pipe into a secret: do not print it)
//
// The key comes from the environment and is never printed: ASC_KEY_ID, ASC_ISSUER_ID, and the .p8 itself in ASC_KEY_P8 or
// its path in ASC_KEY_FILE. This repository's logs are public: nothing here prints a name, an address or an id of the
// account's owner.
import { readFileSync } from 'node:fs';
import { createPrivateKey, sign } from 'node:crypto';

const APPS = { 'com.evanlusky.afterglow': 'AFTERGLOW', 'com.evanlusky.atelier': 'ATELIER' };
const GROUP = 'Every build';
const API = 'https://api.appstoreconnect.apple.com';
const env = process.env;

function need(name) {
  if (!env[name]) throw new Error(`${name} is not set`);
  return env[name].trim();
}

let key;
const b64 = (x) => Buffer.from(typeof x === 'string' ? x : JSON.stringify(x)).toString('base64url');
/** A token of ten minutes (Apple takes at most twenty), made afresh for each request: `wait` outlives any of them. */
function token() {
  key ??= createPrivateKey(env.ASC_KEY_P8 || readFileSync(need('ASC_KEY_FILE'), 'utf8'));
  const now = Math.floor(Date.now() / 1000);
  const body = `${b64({ alg: 'ES256', kid: need('ASC_KEY_ID'), typ: 'JWT' })}.${b64({ iss: need('ASC_ISSUER_ID'), iat: now - 30, exp: now + 600, aud: 'appstoreconnect-v1' })}`;
  return `${body}.${sign('sha256', Buffer.from(body), { key, dsaEncoding: 'ieee-p1363' }).toString('base64url')}`;
}

async function call(method, path, body) {
  for (let turn = 1; ; turn++) {
    let r;
    try {
      r = await fetch(API + path, {
        method,
        headers: { authorization: `Bearer ${token()}`, ...(body && { 'content-type': 'application/json' }) },
        body: body && JSON.stringify(body),
      });
    } catch (e) {
      if (turn < 4 && method === 'GET') { await sleep(5 * turn); continue; }
      throw new Error(`${method} ${path.split('?')[0]}: no answer (${e.cause?.code ?? e.message})`);
    }
    if (r.ok) return r.status === 204 ? null : r.json();
    if (turn < 4 && (r.status === 429 || r.status >= 500) && method === 'GET') { await sleep(10 * turn); continue; }
    const said = await r.json().catch(() => ({}));
    const e = new Error(`${method} ${path.split('?')[0]}: ${r.status} ${(said.errors ?? []).map((x) => `${x.code}: ${x.detail ?? x.title}`).join('; ')}`);
    e.status = r.status;
    throw e;
  }
}
const get = (path, query = {}) => call('GET', `${path}?${new URLSearchParams(query)}`);
const sleep = (s) => new Promise((done) => setTimeout(done, s * 1000));
const link = (type, id) => ({ data: { type, id } });

/** Apple's filter on an identifier also finds longer ones: only the very same counts. */
async function bundle(id) {
  const { data } = await get('/v1/bundleIds', { 'filter[identifier]': id, limit: '200' });
  return data.find((x) => x.attributes.identifier === id);
}
async function app(id) {
  const { data } = await get('/v1/apps', { 'filter[bundleId]': id, limit: '200' });
  return data.find((x) => x.attributes.bundleId === id);
}

const commands = {
  async ids() {
    for (const [identifier, name] of Object.entries(APPS)) {
      const had = await bundle(identifier);
      if (!had) await call('POST', '/v1/bundleIds', { data: { type: 'bundleIds', attributes: { identifier, name, platform: 'IOS' } } });
      console.log(`${identifier}: ${had ? 'was registered already' : 'registered'}`);
    }
  },

  async team() {
    for (const id of Object.keys(APPS)) {
      const seed = (await bundle(id))?.attributes.seedId;
      if (seed) return void process.stdout.write(seed);
    }
    throw new Error('no bundle id of ours is registered yet: run "ids" first');
  },

  async apps() {
    let missing = 0;
    for (const id of Object.keys(APPS)) {
      const a = await app(id);
      if (!a) { missing++; console.log(`${id}: no app entry yet`); continue; }
      console.log(`${id}: "${a.attributes.name}"`);
      const { data } = await get('/v1/builds', { 'filter[app]': a.id, sort: '-uploadedDate', limit: '5' });
      for (const b of data) console.log(`  build ${b.attributes.version}: ${b.attributes.processingState}, ${b.attributes.uploadedDate}${b.attributes.expired ? ', expired' : ''}`);
    }
    if (missing) process.exitCode = 3;
  },

  async tester(email) {
    if (!email) throw new Error('tester EMAIL');
    for (const id of Object.keys(APPS)) {
      const a = await app(id);
      if (!a) { console.log(`${id}: no app entry yet`); process.exitCode = 3; continue; }
      const groups = (await get(`/v1/apps/${a.id}/betaGroups`, { limit: '200' })).data;
      let group = groups.find((g) => g.attributes.isInternalGroup && g.attributes.name === GROUP);
      group ??= (await call('POST', '/v1/betaGroups', {
        data: {
          type: 'betaGroups',
          attributes: { name: GROUP, isInternalGroup: true, hasAccessToAllBuilds: true },
          relationships: { app: link('apps', a.id) },
        },
      })).data;
      const same = (t) => t.attributes.email?.toLowerCase() === email.toLowerCase();
      const inGroup = async () => (await get(`/v1/betaGroups/${group.id}/betaTesters`, { limit: '200' })).data.some(same);
      if (!(await inGroup())) {
        const known = (await get('/v1/betaTesters', { 'filter[email]': email, limit: '200' })).data.find(same);
        if (known) await call('POST', `/v1/betaGroups/${group.id}/relationships/betaTesters`, { data: [{ type: 'betaTesters', id: known.id }] });
        else await call('POST', '/v1/betaTesters', { data: { type: 'betaTesters', attributes: { email }, relationships: { betaGroups: { data: [{ type: 'betaGroups', id: group.id }] } } } });
      }
      console.log(`${id}: the group "${GROUP}" gets every build; the tester is ${(await inGroup()) ? 'in it' : 'NOT in it'}`);
    }
  },

  async wait(id, number, notes) {
    if (!id || !number) throw new Error('wait BUNDLE NUMBER [NOTES]');
    const a = await app(id);
    if (!a) throw new Error(`${id}: no app entry`);
    const began = Date.now(), until = began + Number(env.ASC_WAIT_MINUTES ?? 40) * 60e3;
    let last = '';
    for (let turn = 0; ; turn++) {
      const build = (await get('/v1/builds', { 'filter[app]': a.id, 'filter[version]': number, limit: '5' })).data[0];
      // (a build that Apple refuses never shows among the builds: why it was refused stands with its upload)
      const upload = build ? null : (await get(`/v1/apps/${a.id}/buildUploads`, { 'filter[cfBundleVersion]': number, limit: '5' }).catch(() => null))?.data?.[0];
      const state = build?.attributes.processingState ?? upload?.attributes.state?.state ?? 'not seen yet';
      if (state !== last) console.log(`${id} build ${number}: ${last = state}`);
      if (state === 'VALID') {
        if (notes) await commands.notes(build.id, notes);
        return;
      }
      if (state === 'FAILED' || state === 'INVALID') {
        for (const e of upload?.attributes.state?.errors ?? []) console.log(`  ${e.code}: ${e.description}`);
        throw new Error(`Apple did not take build ${number}`);
      }
      if (!build && !upload && Date.now() - began > 15 * 60e3) throw new Error(`build ${number} never came: was it sent?`);
      if (Date.now() > until) throw new Error(`Apple has not finished with build ${number} in time (its state: ${state}); it may still come`);
      await sleep(Math.min(20 + 5 * turn, 60));
    }
  },

  /** "What to Test", as the TestFlight app shows it under a build. (4000 characters at most.) */
  async notes(build, text) {
    const whatsNew = text.slice(0, 4000);
    const { data } = await get(`/v1/builds/${build}/betaBuildLocalizations`, { limit: '50' });
    const had = data.find((x) => x.attributes.locale === 'en-US');
    if (had) await call('PATCH', `/v1/betaBuildLocalizations/${had.id}`, { data: { type: 'betaBuildLocalizations', id: had.id, attributes: { whatsNew } } });
    else await call('POST', '/v1/betaBuildLocalizations', { data: { type: 'betaBuildLocalizations', attributes: { locale: 'en-US', whatsNew }, relationships: { build: link('builds', build) } } });
    console.log('  its notes are set');
  },
};

const [what, ...rest] = process.argv.slice(2);
if (!Object.hasOwn(commands, what ?? '') || what === 'notes') {
  console.error('asc.mjs ids | apps | tester EMAIL | wait BUNDLE NUMBER [NOTES] | team');
  process.exit(2);
}
commands[what](...rest).catch((e) => { console.error(`asc: ${e.message}`); process.exitCode = 1; });
