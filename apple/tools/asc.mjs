#!/usr/bin/env node
// The few things of App Store Connect that TestFlight needs, over Apple's own API. Node 20 or newer, nothing to install.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
//   node apple/tools/asc.mjs ids                    register the apps' bundle ids (those that are not there yet)
//   node apple/tools/asc.mjs apps                   which app has its entry in App Store Connect (made by hand, on the site:
//                                                   Apple's API cannot), and its newest builds: whether testers have
//                                                   each, and how often it was installed, opened and crashed
//   node apple/tools/asc.mjs tester EMAIL           an internal group that gets every build, with this person in it
//                                                   (the person must be a user of the App Store Connect team)
//   node apple/tools/asc.mjs ready BUNDLE           can a build of this app be sent? Registers its ids (its plug-in's too),
//                                                   looks for its entry (none: it says so and exits 3), and has the people
//                                                   who test our other apps get every build of this one as well
//   node apple/tools/asc.mjs wait BUNDLE NUMBER [NOTES]   wait until Apple has worked through a build; NOTES: "What to Test"
//   node apple/tools/asc.mjs team                   the team's id, alone (for a pipe into a secret: do not print it)
//   node apple/tools/asc.mjs feedback [FOLDER]      what testers sent from TestFlight, the newest first: screenshots with
//                                                   their words, crashes with their logs; pictures and logs into FOLDER
//
// The key comes from the environment and is never printed: ASC_KEY_ID, ASC_ISSUER_ID, and the .p8 itself in ASC_KEY_P8 or
// its path in ASC_KEY_FILE. This repository's logs are public: nothing here prints a name, an address or an id of the
// account's owner. ("feedback" tells of a tester's device, so it refuses to run where a log is public.)
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { createPrivateKey, sign } from 'node:crypto';

const APPS = { 'com.evanlusky.afterglow': 'AFTERGLOW', 'com.evanlusky.atelier': 'ATELIER', 'com.evanlusky.synth': 'ATELIER Synth' };
/** What travels inside an app has an id of its own, and no entry. (Apple takes letters, digits and spaces in a name.) */
const INSIDE = { 'com.evanlusky.synth.AU': 'ATELIER Synth AU' };
const GROUP = 'Every build';
/** Apple's word for whether the team's own testers can have a build, and ours. */
const TESTERS = { IN_BETA_TESTING: 'testers have it', READY_FOR_BETA_TESTING: 'ready for testers', PROCESSING: 'not yet with testers',
  MISSING_EXPORT_COMPLIANCE: 'HELD: the question on encryption is not answered', IN_EXPORT_COMPLIANCE_REVIEW: 'HELD: Apple looks at its encryption',
  PROCESSING_EXCEPTION: 'HELD: Apple could not work through it', EXPIRED: 'no longer with testers' };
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

/** The people in an app's own group, or none if it has no such group yet. */
async function group(a) {
  const { data } = await get(`/v1/apps/${a.id}/betaGroups`, { limit: '200' });
  return data.find((g) => g.attributes.isInternalGroup && g.attributes.name === GROUP);
}
const people = async (g) => (g ? (await get(`/v1/betaGroups/${g.id}/betaTesters`, { limit: '200' })).data.map((t) => t.attributes.email?.toLowerCase()).filter(Boolean) : []);

/** The app's group gets every build, and this person is in it. Says whether that is so. */
async function enrol(a, email) {
  const g = (await group(a)) ?? (await call('POST', '/v1/betaGroups', {
    data: {
      type: 'betaGroups',
      attributes: { name: GROUP, isInternalGroup: true, hasAccessToAllBuilds: true },
      relationships: { app: link('apps', a.id) },
    },
  })).data;
  const inGroup = async () => (await people(g)).includes(email.toLowerCase());
  // (also for a person who tests the other app already: Apple refuses to assign a known tester to an internal group,
  // "Tester(s) cannot be assigned", but takes the same person made again)
  if (!(await inGroup())) await call('POST', '/v1/betaTesters', { data: { type: 'betaTesters', attributes: { email }, relationships: { betaGroups: { data: [{ type: 'betaGroups', id: g.id }] } } } });
  return inGroup();
}

const commands = {
  async ids(only) {
    for (const [identifier, name] of Object.entries({ ...APPS, ...INSIDE })) {
      if (only && identifier !== only && !identifier.startsWith(`${only}.`)) continue;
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
      const { data, included } = await get('/v1/builds', { 'filter[app]': a.id, sort: '-uploadedDate', limit: '5', include: 'buildBetaDetail' });
      for (const b of data) {
        // (a TestFlight build opens for 90 days; "VALID" only says that Apple read it: whether a tester can have it is
        // the other word, and whether one ever did is in the counts, which Apple brings up to date in its own time)
        const state = included?.find((x) => x.type === 'buildBetaDetails' && x.id === b.relationships?.buildBetaDetail?.data?.id)?.attributes.internalBuildState;
        const used = { installCount: 0, sessionCount: 0, crashCount: 0, feedbackCount: 0 };
        const usage = await get(`/v1/builds/${b.id}/metrics/betaBuildUsages`).catch(() => null);
        for (const point of (usage?.data ?? []).flatMap((x) => x.dataPoints ?? [])) for (const k of Object.keys(used)) used[k] += point.values?.[k] ?? 0;
        console.log(`  build ${b.attributes.version}: ${b.attributes.processingState}, ${b.attributes.uploadedDate}, ${b.attributes.expired ? 'expired' : `opens until ${b.attributes.expirationDate?.slice(0, 10)}`}`
          + `, ${TESTERS[state] ?? state ?? 'no word on testers'}`
          + (usage ? `; installed ${used.installCount}, opened ${used.sessionCount}, crashed ${used.crashCount}, feedback ${used.feedbackCount}` : '; no counts to be had'));
      }
    }
    if (missing) process.exitCode = 3;
  },

  async tester(email) {
    if (!email) throw new Error('tester EMAIL');
    for (const id of Object.keys(APPS)) {
      const a = await app(id);
      if (!a) { console.log(`${id}: no app entry yet`); process.exitCode = 3; continue; }
      console.log(`${id}: the group "${GROUP}" gets every build; the tester is ${(await enrol(a, email)) ? 'in it' : 'NOT in it'}`);
    }
  },

  async ready(id) {
    if (!Object.hasOwn(APPS, id ?? '')) throw new Error('ready BUNDLE, one of ours');
    await commands.ids(id);
    const a = await app(id);
    if (!a) { console.log(`${id}: no app entry yet`); process.exitCode = 3; return; }
    console.log(`${id}: has its app entry`);
    const testers = new Set();
    for (const other of Object.keys(APPS)) {
      const b = other !== id && (await app(other));
      if (b) for (const email of await people(await group(b))) testers.add(email);
    }
    let joined = 0;
    for (const email of testers) if (await enrol(a, email)) joined++;
    console.log(`${id}: the group "${GROUP}" gets every build; ${joined} of the ${testers.size} who test our other apps in it`);
    if (joined < testers.size || !testers.size) throw new Error('nobody, or not everybody, would get the build');
  },

  /**
   * What a tester sent from TestFlight, the newest first. A screenshot with their words: iOS offers "Share Beta Feedback"
   * when a screenshot is taken in an app that came from TestFlight. A crash with its log: TestFlight asks after one.
   * With a folder, the pictures and the logs are saved there (a picture's address at Apple lasts only a while).
   */
  async feedback(folder) {
    if (env.GITHUB_ACTIONS || env.CI) throw new Error('feedback tells of a tester and their device: not where a log is public');
    if (folder) mkdirSync(folder, { recursive: true });
    for (const [id, name] of Object.entries(APPS)) {
      const a = await app(id);
      if (!a) { console.log(`${id}: no app entry yet`); continue; }
      const sent = [];
      for (const [kind, path] of [['screenshot', 'betaFeedbackScreenshotSubmissions'], ['crash', 'betaFeedbackCrashSubmissions']]) {
        const page = await get(`/v1/apps/${a.id}/${path}`, { include: 'build', sort: '-createdDate', limit: '20' });
        const builds = new Map((page.included ?? []).filter((x) => x.type === 'builds').map((x) => [x.id, x.attributes.version]));
        for (const x of page.data) sent.push({ ...x.attributes, kind, id: x.id, build: builds.get(x.relationships?.build?.data?.id) ?? '?' });
      }
      sent.sort((p, q) => (p.createdDate < q.createdDate ? 1 : -1));
      console.log(`${id}: ${sent.length || 'nothing'} sent`);
      for (const f of sent) {
        const open = f.appUptimeInMilliseconds == null ? '' : `, open for ${Math.round(f.appUptimeInMilliseconds / 1000)} s`;
        console.log(`  ${f.createdDate}  ${f.kind}, build ${f.build}, ${f.deviceModel} with ${f.osVersion}${open}`);
        if (f.comment) console.log(`    "${f.comment.trim().replace(/\s+/g, ' ')}"`);
        const stem = folder && join(folder, `${String(f.createdDate).slice(0, 19).replace(/:/g, '-')}-${name.toLowerCase()}-${f.kind}-${f.id.replace(/[^A-Za-z0-9]/g, '').slice(0, 8)}`);
        if (f.kind === 'crash') {
          const text = (await get(`/v1/betaFeedbackCrashSubmissions/${f.id}/crashLog`).catch(() => null))?.data?.attributes?.logText;
          if (!text) { console.log('    (its log is not to be had)'); continue; }
          for (const line of text.split('\n')) if (/^(Exception Type|Exception Codes|Termination Reason|Crashed Thread|Triggered by Thread):/.test(line)) console.log(`    ${line.trim()}`);
          if (stem) { writeFileSync(`${stem}.crash`, text); console.log(`    ${stem}.crash`); }
        } else if (!stem) {
          if (f.screenshots?.length) console.log(`    ${f.screenshots.length} picture(s): name a folder to have them`);
        } else {
          let n = 0;
          for (const shot of f.screenshots ?? []) {
            const r = await fetch(shot.url).catch(() => null);
            if (!r?.ok) { console.log(`    (a picture could not be fetched${r ? `: ${r.status}` : ''})`); continue; }
            const file = `${stem}-${++n}.${/png/.test(r.headers.get('content-type') ?? '') ? 'png' : 'jpg'}`;
            writeFileSync(file, Buffer.from(await r.arrayBuffer()));
            console.log(`    ${file}`);
          }
        }
      }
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
  console.error('asc.mjs ids | apps | tester EMAIL | ready BUNDLE | wait BUNDLE NUMBER [NOTES] | team | feedback [FOLDER]');
  process.exit(2);
}
// (what Apple says in a refusal can name a person)
commands[what](...rest).catch((e) => { console.error(`asc: ${e.message.replace(/[^\s"'<>(),;:]+@[^\s"'<>(),;:]+/g, '(address)')}`); process.exitCode = 1; });
