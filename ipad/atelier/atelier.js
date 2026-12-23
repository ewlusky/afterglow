// ATELIER 0.3 – a Studio-style instrument for the iPad: a sound with three macros and an XY, then Studio's modules in
// Studio's order (Smart Chords, the three-layer arp, touch FX), played from the screen, a Lightpad or a MIDI keyboard.
// 0.2: a person's own sounds (NOISE packs, rendered drum kits, any .sfz) added from zips and kept on the iPad.
// 0.3: DRUMS beside the PLAYER (drums.js): the kits moved there, sixteen pads of any kit's parts, and the groove.
// 0.3.1: a Lightpad lit with the grid (lightpad.js, the FM-1's own driver); its side button switches PLAYER and DRUMS.
// 0.3.2: BOUNCE (bounce.js): what plays, into a WAV file.
// 0.3.3: what Safari decodes is checked against the file (it can hand back an empty sound for a FLAC): flac.js then.
// 0.3.5: CHORDS has SLIDE (each chord slides in from the one before) and VOICES FOUR.
// 0.3.6: nineteen scales (ag_mods.h), like with like in the menu.
// 0.3.4: the sound back on the next tap after iPadOS paused it (engine.js); the header keeps room for the sound's name.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
import { Engine, S, PE, readSnap, hex } from './engine.js';
import { Surface } from './surface.js';
import { Library, decodes } from './library.js';
import { createDrums, drumsDefault, DT } from './drums.js';
import { Lightpad, hookMidi, midiLabel, midiTitle } from './lightpad.js';
import { bounceButton } from './bounce.js';

const T = 0;                                   // the Player's track in the engine
const $ = (id) => document.getElementById(id);
const KEYS = 'atelier.v1';
const DEF = { sound: 0, m: [0.5, 0.5, 0.5], tone: 0.5, space: 0.5, vol: 0.8, key: 0, scale: 1, tempo: 100, oct: 0, hide: 0,
  ch: { on: 0, type: 0, cplx: 1, strum: 0, bass: 0, invert: 1, slide: 0 }, arp: { on: 0, preset: 9, pattern: 0, density: 50, octaves: 1, latch: 0 },
  fx: [{ kind: 0, latch: 0 }, { kind: 10, latch: 0 }, { kind: 8, latch: 0 }, { kind: 13, latch: 0 }], tab: 'player', cat: 'KEYS',
  lib: null, pack: '', inst: 'player', drums: null };   // lib: a sound of the person's own (its key in the library), or null
let st;
try { st = Object.assign(structuredClone(DEF), JSON.parse(localStorage.getItem(KEYS) || '{}')); } catch (e) { st = structuredClone(DEF); }
st.ch = Object.assign({}, DEF.ch, st.ch);      // (what a build before this one did not keep)
let saveT = 0;
const save = () => { clearTimeout(saveT); saveT = setTimeout(() => { try { localStorage.setItem(KEYS, JSON.stringify(st)); } catch (e) { /* private mode */ } }, 300); };

const eng = await Engine.load('.');
const SOUNDS = eng.sounds();                   // the built-in ones (a person's own come from the library)
const FX = eng.fxList();
const NV = eng.get(90);
if (st.sound >= SOUNDS.length) st.sound = 0;   // (a slot's sound: put back once the library has it again, below)
const MEL = SOUNDS.filter((s) => !s.kit), KITS = SOUNDS.filter((s) => s.kit);   // the Player's sounds; the drums' kits
// the drums' settings, kept; a kit the Player had (0.2 played kits there) becomes the drums' kit
const savedDrums = !!(st.drums && st.drums.kit && Array.isArray(st.drums.parts) && st.drums.parts.length === 16);
{
  const D0 = drumsDefault(KITS[0].id);
  if (savedDrums) {
    const d = st.drums;
    st.drums = Object.assign(D0, d, { gv: Object.assign(D0.gv, d.gv || {}), parts: d.parts.map((p, i) => Object.assign(D0.parts[i], p)) });
    if (!Array.isArray(st.drums.gv.dens) || st.drums.gv.dens.length !== 4) st.drums.gv.dens = drumsDefault(0).gv.dens;
    if (st.drums.kit.lib == null && !(SOUNDS[st.drums.kit.id] && SOUNDS[st.drums.kit.id].kit)) st.drums = drumsDefault(KITS[0].id);
  } else st.drums = D0;
  if (SOUNDS[st.sound] && SOUNDS[st.sound].kit) { if (!savedDrums) st.drums.kit = { id: st.sound }; st.sound = MEL[0].id; }
  if (st.inst !== 'drums') st.inst = 'player';
}
let lib = null, libSounds = [], libPacks = [], cur = null;   // cur: the library sound playing (its names and colours)
const CATNAMES = Array.from({ length: 7 }, (_, i) => eng.str(eng.E.g_cat_name(i)));   // the engine's categories by number
const catName = (c) => CATNAMES[c] || CATNAMES[0];

// ---- apply everything to the engine -------------------------------------------------------------------------------
function applyAll() {
  eng.set(S.SOUND, T, st.sound);
  st.m.forEach((v, i) => eng.set(S.MACRO, T | (i << 2), v));
  eng.set(S.TONE, 0, st.tone); eng.set(S.SPACE, 0, st.space); eng.set(S.VOLUME, 0, st.vol);
  eng.set(S.KEY, 0, st.key); eng.set(S.SCALE, 0, st.scale); eng.set(S.TEMPO, 0, st.tempo);
  eng.set(S.GRID_OCT, 0, st.oct); eng.set(S.PAD_NOTES, 0, st.hide);
  eng.set(S.SLIDE_REL, 0, 1); eng.set(S.PAD_LINK, 0, 1);
  const c = st.ch, a = st.arp;
  eng.set(S.CH_ON, T, c.on); eng.set(S.CH_TYPE, T, c.type); eng.set(S.CH_CPLX, T, c.cplx); eng.set(S.CH_STRUM, T, c.strum);
  eng.set(S.CH_BASS, T, c.bass); eng.set(S.CH_INVERT, T, c.invert); eng.set(S.CH_SLIDE, T, c.slide);
  eng.set(S.ARP_ON, T, a.on); eng.set(S.ARP_PRESET, T, a.preset); eng.set(S.ARP_PATTERN, T, a.pattern);
  eng.set(S.ARP_DENSITY, T, a.density); eng.set(S.ARP_OCTAVES, T, a.octaves); eng.set(S.ARP_LATCH, T, a.latch);
  st.fx.forEach((f, i) => { eng.set(S.FX_KIND, i, f.kind); eng.set(S.FX_LATCH, i, f.latch); });
  for (let i = 4; i < 7; i++) eng.set(S.FX_KIND, i, 0);
}
applyAll();

// ---- the header ----------------------------------------------------------------------------------------------------
const opt = (sel, names, val, order = names.map((_, i) => i)) => { sel.innerHTML = ''; order.forEach((i) => { const o = document.createElement('option'); o.value = i; o.textContent = names[i]; sel.appendChild(o); }); sel.value = val; };
opt($('key'), Array.from({ length: 12 }, (_, i) => eng.keyName(i)), st.key);
opt($('scale'), eng.scaleNames(), st.scale, eng.scaleMenu());
$('key').onchange = (e) => { st.key = +e.target.value; eng.set(S.KEY, 0, st.key); save(); refreshGrid(); renderDegrees(); };
$('scale').onchange = (e) => { st.scale = +e.target.value; eng.set(S.SCALE, 0, st.scale); save(); refreshGrid(); renderDegrees(); };
const setTempo = (t) => { st.tempo = Math.max(40, Math.min(240, Math.round(t))); $('tempo').textContent = st.tempo; eng.set(S.TEMPO, 0, st.tempo); save(); };
$('tdown').onclick = () => setTempo(st.tempo - 1); $('tup').onclick = () => setTempo(st.tempo + 1);
hold($('tdown'), () => setTempo(st.tempo - 5)); hold($('tup'), () => setTempo(st.tempo + 5));
$('tempo').textContent = st.tempo;
$('vol').value = st.vol; $('vol').oninput = (e) => { st.vol = +e.target.value; eng.set(S.VOLUME, 0, st.vol); save(); };
function hold(btn, fn) { let t = 0; btn.addEventListener('pointerdown', () => { t = setTimeout(function rep() { fn(); t = setTimeout(rep, 180); }, 450); }); const stop = () => clearTimeout(t); btn.addEventListener('pointerup', stop); btn.addEventListener('pointercancel', stop); btn.addEventListener('pointerleave', stop); }

// ---- sounds ------------------------------------------------------------------------------------------------------
// what plays: a built-in sound, or one of the person's own (cur, while it is in the engine)
const info = () => (st.lib && cur ? cur : SOUNDS[st.sound] || SOUNDS[0]);
function setSound(id) {                         // a built-in sound
  st.lib = null; cur = null; useSound(id);
}
function useSound(id) {
  st.sound = id; st.m = [0.5, 0.5, 0.5];
  surface.releaseAll();
  eng.set(S.SOUND, T, id); st.m.forEach((v, i) => eng.set(S.MACRO, T | (i << 2), v));
  eng.post(PE.TRACK_OFF, T, 0);
  save(); showSound(); renderMacros(); refreshGrid(); renderDegrees(); renderRings();
}
let loading = 0;
async function setLib(key, quiet) {             // one of the person's own: decoded, put in the engine, then played
  const my = ++loading;
  const s = libSounds.find((x) => x.id === key);
  if (!s) { if (st.lib === key) { st.lib = null; save(); } return; }
  st.lib = key; st.pack = s.pack; save();
  if (st.inst !== 'drums') {
    $('soundName').textContent = s.name; $('soundCat').textContent = 'LOADING…';
    $('soundSwatch').style.background = `linear-gradient(90deg, ${hex(s.col[0])}, ${hex(s.col[1])})`;
  }
  try {
    let id = eng.soundIdOf(key);
    if (id < 0) id = await eng.putSound(await lib.prepare(key));
    if (my !== loading) return;                   // (another sound was chosen meanwhile)
    cur = { name: s.name, pack: s.pack, cat: s.kind === 'kit' ? 'KIT' : catName(s.cat), kit: s.kind === 'kit', col: s.col.map(hex),
      macros: s.kind === 'kit' ? ['TONE', 'PUNCH', 'LENGTH'] : ['TONE', 'SWELL', 'RELEASE'], desc: s.desc || '' };
    useSound(id);
  } catch (e) {
    if (my !== loading) return;
    st.lib = null; cur = null; save(); showSound();
    if (!quiet) note(`${s.name} could not load: ${e.message || e}`);
  }
}
function showSound() {
  if (st.inst === 'drums') return;                // (the header shows the drums' kit)
  const s = info();
  $('soundName').textContent = s.name;
  $('soundCat').textContent = st.lib ? `${s.pack} · ${s.cat}` : s.kit ? 'KIT' : s.cat;
  $('soundSwatch').style.background = `linear-gradient(90deg, ${s.col[0]}, ${s.col[1]})`;
}
// a person's own sounds for what is showing: the kits in DRUMS, everything else in the PLAYER
const mineKind = () => (st.inst === 'drums' ? (s) => s.kind === 'kit' : (s) => s.kind !== 'kit');
const libOrder = () => libSounds.filter(mineKind()).sort((a, b) => a.pack.localeCompare(b.pack) || a.name.localeCompare(b.name));
function step(d) {                              // ◀ ▶: through the built-in sounds, or through one's own; in DRUMS the kits
  if (st.inst === 'drums') { drums.stepKit(d); return; }
  if (st.lib) { const L = libOrder(), i = L.findIndex((x) => x.id === st.lib); if (L.length) setLib(L[(i + d + L.length) % L.length].id); return; }
  const i = MEL.findIndex((s) => s.id === st.sound);
  setSound(MEL[(i + d + MEL.length) % MEL.length].id);
}
$('prev').onclick = () => step(-1);
$('next').onclick = () => step(1);
$('soundBtn').onclick = () => openBrowser();
const MINE = 'MY SOUNDS', MYKITS = 'MY KITS';
const CATS = [...new Set(MEL.map((s) => s.cat)), MINE];
let kcat = '';                                   // the kit browser's page (DRUMS): KITS or MY KITS
function openBrowser(cat) {
  if (st.inst === 'drums') { openKits(cat); return; }
  const cats = $('cats'); cats.innerHTML = '';
  const c0 = info(); st.cat = cat || (st.lib ? MINE : c0.cat);
  if (!CATS.includes(st.cat)) st.cat = CATS[0];
  for (const c of CATS) { const b = document.createElement('button'); b.textContent = c; b.className = (c === st.cat ? 'sel' : '') + (c === MINE ? ' mine' : ''); b.onclick = () => openBrowser(c); cats.appendChild(b); }
  const list = $('list'); list.innerHTML = '';
  $('mine').classList.toggle('hidden', st.cat !== MINE);
  if (st.cat === MINE) renderMine(list);
  else for (const s of MEL.filter((s) => s.cat === st.cat)) {
    const b = document.createElement('button'); b.className = 'item' + (!st.lib && s.id === st.sound ? ' sel' : '');
    b.innerHTML = `<div class="sw" style="background:linear-gradient(90deg,${s.col[0]},${s.col[1]})"></div><div class="t"></div><div class="m"></div>`;
    b.querySelector('.t').textContent = s.name; b.querySelector('.m').textContent = s.macros.join(' · ');
    b.onclick = () => { setSound(s.id); openBrowser(st.cat); };
    list.appendChild(b);
  }
  $('browser').classList.remove('hidden');
}
function openKits(cat) {                         // DRUMS: the built-in kits, and one's own
  const cats = $('cats'); cats.innerHTML = '';
  const k = st.drums.kit;
  kcat = cat || kcat || (k.lib != null ? MYKITS : 'KITS');
  for (const c of ['KITS', MYKITS]) { const b = document.createElement('button'); b.textContent = c; b.className = (c === kcat ? 'sel' : '') + (c === MYKITS ? ' mine' : ''); b.onclick = () => openKits(c); cats.appendChild(b); }
  const list = $('list'); list.innerHTML = '';
  $('mine').classList.toggle('hidden', kcat !== MYKITS);
  if (kcat === MYKITS) renderMine(list);
  else for (const s of KITS) {
    const b = document.createElement('button'); b.className = 'item' + (k.lib == null && k.id === s.id ? ' sel' : '');
    b.innerHTML = `<div class="sw" style="background:linear-gradient(90deg,${s.col[0]},${s.col[1]})"></div><div class="t"></div><div class="m"></div>`;
    b.querySelector('.t').textContent = s.name; b.querySelector('.m').textContent = eng.kitPads(s.id).map((p) => p.name).filter(Boolean).slice(0, 6).join(' · ');
    b.onclick = async () => { await drums.setKit({ id: s.id }); openKits(kcat); };
    list.appendChild(b);
  }
  $('browser').classList.remove('hidden');
}
const reopen = () => (st.inst === 'drums' ? openKits(MYKITS) : openBrowser(MINE));
$('bclose').onclick = () => $('browser').classList.add('hidden');

// ---- MY SOUNDS: the person's own, by pack; added from zips in the Files app, kept on this iPad -------------------
function renderMine(list) {
  const packs = $('packs'); packs.innerHTML = '';
  const kits = st.inst === 'drums', mine = libOrder(), n = new Map();
  for (const s of mine) n.set(s.pack, (n.get(s.pack) || 0) + 1);
  const shown = libPacks.filter((p) => n.has(p.id));
  const sel = st.pack && shown.some((p) => p.id === st.pack) ? st.pack : '';
  const chip = (id, label) => { const b = document.createElement('button'); b.textContent = label; b.className = id === sel ? 'sel' : ''; b.onclick = () => { st.pack = id; save(); reopen(); }; packs.appendChild(b); };
  if (shown.length) chip('', 'ALL');
  for (const p of shown.sort((a, b) => a.name.localeCompare(b.name))) chip(p.id, `${p.name} (${n.get(p.id)})`);
  $('removePack').classList.toggle('hidden', !sel);
  $('removePack').textContent = 'REMOVE ' + (libPacks.find((p) => p.id === sel)?.name || '').toUpperCase();
  if (!lib) { list.innerHTML = '<div class="empty">This browser keeps no storage for this page (a private window?), so your own sounds cannot be kept here.</div>'; return; }
  if (!mine.length) { list.innerHTML = $(kits ? 'kitsHelp' : 'mineHelp').innerHTML; return; }
  const dk = st.drums.kit;
  for (const s of mine.filter((x) => !sel || x.pack === sel)) {
    const on = kits ? dk.lib === s.id : st.lib === s.id;
    const b = document.createElement('button'); b.className = 'item' + (on ? ' sel' : '');
    b.innerHTML = '<div class="sw"></div><div class="t"></div><div class="m"></div><div class="d"></div>';
    b.querySelector('.sw').style.background = `linear-gradient(90deg,${hex(s.col[0])},${hex(s.col[1])})`;
    b.querySelector('.t').textContent = s.name;
    b.querySelector('.m').textContent = `${s.pack} · ${s.kind === 'kit' ? 'KIT' : catName(s.cat)}`;
    b.querySelector('.d').textContent = s.desc || '';
    b.onclick = kits ? async () => { await drums.setKit({ lib: s.id }); openKits(MYKITS); } : () => { setLib(s.id); openBrowser(MINE); };
    list.appendChild(b);
  }
}
$('addSounds').onclick = () => $('addFiles').click();
$('addFiles').onchange = async (e) => {
  const files = [...e.target.files]; e.target.value = '';
  if (!files.length || !lib) return;
  const box = $('importing'), bar = box.querySelector('.fill'), txt = box.querySelector('.txt');
  box.classList.remove('hidden'); txt.textContent = 'Reading…'; bar.style.width = '0%';
  const rep = await lib.add(files, (p) => { txt.textContent = `Adding ${p.pack}: ${p.done} of ${p.total} files`; bar.style.width = (100 * p.done / p.total).toFixed(1) + '%'; });
  box.classList.add('hidden');
  libSounds = await lib.sounds(); libPacks = await lib.packs();
  const lines = rep.map((r) => r.error ? `${r.zip}: ${r.error}` : r.packs.map((p) => `${p.name}: ${p.sounds} sound${p.sounds === 1 ? '' : 's'}${p.skipped.length ? ` (${p.skipped.length} left out: ${[...new Set(p.skipped.map((x) => x.why))].join('; ')})` : ''}`).join('\n'));
  note(lines.join('\n'));
  const added = rep.flatMap((r) => r.packs).find((p) => p.sounds);
  if (added) st.pack = added.id;
  await drums.libChanged();
  reopen();
};
(function removeBtn() {
  const b = $('removePack'); let armed = 0;
  b.onclick = async () => {
    if (!armed) { armed = setTimeout(() => { armed = 0; reopen(); }, 3000); b.textContent = 'TAP AGAIN TO REMOVE'; return; }
    clearTimeout(armed); armed = 0;
    const id = st.pack;
    if (st.lib && libSounds.find((x) => x.id === st.lib)?.pack === id) setSound(MEL[0].id);   // (it plays a built-in one first)
    const gone = libSounds.filter((x) => x.pack === id);
    await lib.remove(id);
    libSounds = await lib.sounds(); libPacks = await lib.packs(); st.pack = ''; save();
    await drums.libChanged();                     // (the drums let go of its kits and parts first)
    for (const s of gone) { const k = eng.soundIdOf(s.id); if (k >= 0) eng.clearSlot(k - eng.builtin); }
    reopen();
  };
})();
function note(text) {                           // a short message over the page (tap it away)
  const n = $('note'); n.textContent = text; n.classList.remove('hidden');
  clearTimeout(note.t); note.t = setTimeout(() => n.classList.add('hidden'), 9000);
}
$('note').onclick = () => $('note').classList.add('hidden');

// ---- tabs (the PLAYER's: SOUND, CHORDS, ARP, FX; the DRUMS': PADS, GROOVE, FX) ----------------------------------
const TABS = { player: ['player', 'chords', 'arp', 'fx'], drums: ['pads', 'groove', 'fx'] };
function selTab(t) {
  const d = st.inst === 'drums', L = TABS[d ? 'drums' : 'player'];
  if (!L.includes(t)) t = L[0];
  if (d) st.drums.tab = t; else st.tab = t;
  save();
  document.querySelectorAll('.tab').forEach((b) => b.classList.toggle('sel', b.dataset.tab === t));
  document.querySelectorAll('.panel').forEach((p) => p.classList.toggle('sel', p.id === 'panel-' + t));
  if (t === 'arp') renderRings();
}
document.querySelectorAll('.tab').forEach((b) => (b.onclick = () => selTab(b.dataset.tab)));
function tabLights() {
  document.querySelector('.tab.chords').classList.toggle('on', !!st.ch.on);
  document.querySelector('.tab.arp').classList.toggle('on', !!st.arp.on);
  document.querySelector('.tab.fx').classList.toggle('on', st.fx.some((f) => f.latch) || fxHeld.size > 0);
}

// ---- PLAYER: three macros and the XY ------------------------------------------------------------------------------
function renderMacros() {
  const s = info(), box = $('macros'); box.innerHTML = '';
  s.macros.forEach((name, i) => {
    const d = document.createElement('div'); d.className = 'macro';
    d.innerHTML = '<div class="name"></div><div class="bar"><div class="fill"></div></div><div class="val"></div>';
    d.querySelector('.name').textContent = name || 'MACRO ' + (i + 1);
    const bar = d.querySelector('.bar'), fill = d.querySelector('.fill'), val = d.querySelector('.val');
    const col = s.col[i === 2 ? 1 : 0];
    const show = () => { fill.style.height = (st.m[i] * 100).toFixed(1) + '%'; fill.style.background = `linear-gradient(${s.col[1]}, ${col})`; val.textContent = Math.round(st.m[i] * 100); };
    show();
    let last = 0;
    const setFrom = (e) => { const r = bar.getBoundingClientRect(); st.m[i] = Math.max(0, Math.min(1, (r.bottom - e.clientY) / r.height)); eng.set(S.MACRO, T | (i << 2), st.m[i]); show(); save(); };
    bar.addEventListener('pointerdown', (e) => { bar.setPointerCapture(e.pointerId); const now = performance.now();
      if (now - last < 300) { st.m[i] = 0.5; eng.set(S.MACRO, T | (i << 2), 0.5); show(); save(); last = 0; return; }   // double tap: as the sound was made
      last = now; setFrom(e); });
    bar.addEventListener('pointermove', (e) => { if (bar.hasPointerCapture(e.pointerId)) setFrom(e); });
    box.appendChild(d);
  });
}
(function xy() {
  const pad = $('xy'), puck = pad.querySelector('.puck');
  const show = () => { puck.style.left = (st.tone * 100) + '%'; puck.style.top = ((1 - st.space) * 100) + '%'; };
  const setFrom = (e) => { const r = pad.getBoundingClientRect();
    st.tone = Math.max(0, Math.min(1, (e.clientX - r.left) / r.width)); st.space = Math.max(0, Math.min(1, (r.bottom - e.clientY) / r.height));
    eng.set(S.TONE, 0, st.tone); eng.set(S.SPACE, 0, st.space); show(); save(); };
  let last = 0;
  pad.addEventListener('pointerdown', (e) => { pad.setPointerCapture(e.pointerId); const now = performance.now();
    if (now - last < 300) { st.tone = 0.5; st.space = 0.5; eng.set(S.TONE, 0, 0.5); eng.set(S.SPACE, 0, 0.5); show(); save(); last = 0; return; }
    last = now; setFrom(e); });
  pad.addEventListener('pointermove', (e) => { if (pad.hasPointerCapture(e.pointerId)) setFrom(e); });
  show();
})();

// ---- CHORDS: Smart Chords, the key's own chord on every degree ---------------------------------------------------
const toggle = (el, on) => el.classList.toggle('on', !!on);
opt($('chType'), eng.chordTypes(), st.ch.type);
opt($('chCplx'), eng.chordCplx(), st.ch.cplx);
$('chOn').onclick = () => { st.ch.on ^= 1; eng.set(S.CH_ON, T, st.ch.on); chordsUI(); save(); };
$('chBass').onclick = () => { st.ch.bass ^= 1; eng.set(S.CH_BASS, T, st.ch.bass); chordsUI(); save(); };
opt($('chInv'), ['AS PLAYED', 'NEAREST', 'FOUR'], st.ch.invert);   // (as played; turned to the nearest inversion; four voices led)
$('chInv').onchange = (e) => { st.ch.invert = +e.target.value; eng.set(S.CH_INVERT, T, st.ch.invert); save(); };
$('chType').onchange = (e) => { st.ch.type = +e.target.value; eng.set(S.CH_TYPE, T, st.ch.type); save(); renderDegrees(); };
$('chCplx').onchange = (e) => { st.ch.cplx = +e.target.value; eng.set(S.CH_CPLX, T, st.ch.cplx); save(); renderDegrees(); };
$('chStrum').value = st.ch.strum;
$('chStrum').oninput = (e) => { st.ch.strum = +e.target.value; eng.set(S.CH_STRUM, T, st.ch.strum); save(); };
$('chSlide').value = st.ch.slide;
$('chSlide').oninput = (e) => { st.ch.slide = +e.target.value; eng.set(S.CH_SLIDE, T, st.ch.slide); save(); };
function chordsUI() { toggle($('chOn'), st.ch.on); toggle($('chBass'), st.ch.bass); tabLights(); }
const degEls = [];
function renderDegrees() {
  const box = $('degrees'); box.innerHTML = ''; degEls.length = 0;
  for (let d = 0; d < 7; d++) {
    const c = eng.degree(T, d);
    const el = document.createElement('div'); el.className = 'deg';
    if (!c) { el.style.opacity = 0.25; box.appendChild(el); degEls.push(el); continue; }
    el.innerHTML = '<div class="bar"></div><div class="num"></div><div class="nm"></div>';
    el.querySelector('.bar').style.height = Math.round(18 + 13 * c.n) + '%';
    el.querySelector('.num').textContent = c.numeral; el.querySelector('.nm').textContent = c.name;
    // touch a degree: its chord plays (Smart Chords turns on if it was off)
    const ids = new Map();
    el.addEventListener('pointerdown', (e) => {
      el.setPointerCapture(e.pointerId);
      if (!st.ch.on) { st.ch.on = 1; eng.set(S.CH_ON, T, 1); chordsUI(); save(); }
      const note = degreeNote(c.root);
      const r = el.getBoundingClientRect(), y = (r.bottom - e.clientY) / r.height;
      ids.set(e.pointerId, surface.noteOn(note, Math.round(40 + 87 * Math.max(0, Math.min(1, y)))));
      el.classList.add('held');
    });
    const up = (e) => { const v = ids.get(e.pointerId); if (v) surface.noteOff(v); ids.delete(e.pointerId); if (!ids.size) el.classList.remove('held'); };
    el.addEventListener('pointerup', up); el.addEventListener('pointercancel', up);
    box.appendChild(el); degEls.push(el);
  }
}
function degreeNote(rootPc) {                  // the degree's root, in the grid's lowest octave
  const base = eng.gridNote(T, 0, 0);
  return base - ((base - st.key) % 12 + 12) % 12 + ((rootPc - st.key + 12) % 12);
}

// ---- ARP: three Euclidean layers --------------------------------------------------------------------------------
opt($('arpPreset'), eng.arpPresets(), st.arp.preset);
opt($('arpPat'), eng.arpPatterns().map((n, i) => (i === 0 ? 'AS THE RHYTHM' : n)), st.arp.pattern);
$('arpOn').onclick = () => { st.arp.on ^= 1; eng.set(S.ARP_ON, T, st.arp.on); arpUI(); save(); };
$('arpLatch').onclick = () => { st.arp.latch ^= 1; eng.set(S.ARP_LATCH, T, st.arp.latch); arpUI(); save(); };
$('arpPreset').onchange = (e) => { st.arp.preset = +e.target.value; eng.set(S.ARP_PRESET, T, st.arp.preset); save(); renderRings(); };
$('arpPat').onchange = (e) => { st.arp.pattern = +e.target.value; eng.set(S.ARP_PATTERN, T, st.arp.pattern); save(); };
$('arpDens').value = st.arp.density;
$('arpDens').oninput = (e) => { st.arp.density = +e.target.value; eng.set(S.ARP_DENSITY, T, st.arp.density); save(); renderRings(); };
(function octs() { const box = $('arpOct'); for (let o = 1; o <= 4; o++) { const b = document.createElement('button'); b.textContent = o; b.dataset.o = o; b.onclick = () => { st.arp.octaves = o; eng.set(S.ARP_OCTAVES, T, o); arpUI(); save(); }; box.appendChild(b); } })();
function arpUI() { toggle($('arpOn'), st.arp.on); toggle($('arpLatch'), st.arp.latch); $('arpOct').querySelectorAll('button').forEach((b) => toggle(b, +b.dataset.o === st.arp.octaves)); tabLights(); }
let layers = [];
function renderRings() { layers = [0, 1, 2].map((l) => eng.arpLayer(T, l)); drawRings(); }
let arpPos = [0, 0, 0], arpRun = false, arpFlash = [0, 0, 0], lastPos = [-1, -1, -1];
function drawRings() {
  const cv = $('rings'); if (!cv.offsetWidth) return;
  const dpr = Math.min(3, devicePixelRatio || 1), W = cv.offsetWidth, H = cv.offsetHeight;
  if (cv.width !== Math.round(W * dpr)) { cv.width = Math.round(W * dpr); cv.height = Math.round(H * dpr); }
  const ctx = cv.getContext('2d'); ctx.setTransform(dpr, 0, 0, dpr, 0, 0); ctx.clearRect(0, 0, W, H);
  const names = ['LAYER 1', 'LAYER 2  −12', 'LAYER 3  +12'];
  const R = Math.min(W / 6.6, H / 2.5);
  layers.forEach((L, l) => {
    const cx = W * (l * 2 + 1) / 6, cy = H / 2 + 6;
    ctx.globalAlpha = L.on ? 1 : 0.3;
    ctx.strokeStyle = '#2f3142'; ctx.lineWidth = 2; ctx.beginPath(); ctx.arc(cx, cy, R, 0, 6.2832); ctx.stroke();
    ctx.fillStyle = '#8a8fa6'; ctx.font = '700 11px -apple-system, system-ui, sans-serif'; ctx.textAlign = 'center';
    ctx.fillText(names[l], cx, cy - R - 10 > 10 ? cy - R - 10 : 12);
    if (L.on) ctx.fillText(`${popcount(L.hits)} / ${L.steps}`, cx, cy + 4);
    for (let i = 0; i < L.steps; i++) {
      const a = -Math.PI / 2 + i * 2 * Math.PI / L.steps, x = cx + R * Math.cos(a), y = cy + R * Math.sin(a);
      const hit = (L.hits >>> i) & 1, cur = arpRun && L.on && arpPos[l] === i;
      ctx.fillStyle = cur ? '#ffffff' : hit ? '#ffc93c' : '#3a3d52';
      ctx.beginPath(); ctx.arc(x, y, cur ? 8 : hit ? 6 : 3.5, 0, 6.2832); ctx.fill();
    }
  });
  ctx.globalAlpha = 1;
}
const popcount = (x) => { let n = 0; while (x) { n += x & 1; x >>>= 1; } return n; };

// ---- FX: four XY pads, Studio's touch-to-engage effects --------------------------------------------------------------
const fxHeld = new Map();
const fxGlow = [];
function renderFx() {
  const box = $('fxpads'); box.innerHTML = '';
  st.fx.forEach((f, slot) => {
    const k = FX[f.kind];
    const d = document.createElement('div'); d.className = 'fxpad';
    d.innerHTML = '<div class="fxhead"><select></select><button class="latch">LATCH</button></div><div class="area"><div class="glow"></div><span class="lbl ly"></span><span class="lbl lx"></span><div class="mk"></div></div>';
    const sel = d.querySelector('select'); opt(sel, FX.map((x) => x.name), f.kind);
    sel.onchange = (e) => { f.kind = +e.target.value; eng.set(S.FX_KIND, slot, f.kind); save(); renderFx(); };
    const lb = d.querySelector('.latch'); toggle(lb, f.latch);
    lb.onclick = () => { f.latch ^= 1; eng.set(S.FX_LATCH, slot, f.latch); toggle(lb, f.latch); tabLights(); save(); };
    const area = d.querySelector('.area'), mk = d.querySelector('.mk');
    fxGlow[slot] = d.querySelector('.glow');
    area.style.background = `linear-gradient(135deg, ${k.col[0]}55, ${k.col[1]}33), #0f1017`;
    area.style.borderColor = k.col[0] + '88';
    d.querySelector('.lx').textContent = k.macros[0] + ' →'; d.querySelector('.ly').textContent = '↑ ' + k.macros[1];
    const at = (e) => { const r = area.getBoundingClientRect(); return [Math.max(0, Math.min(1, (e.clientX - r.left) / r.width)), Math.max(0, Math.min(1, (r.bottom - e.clientY) / r.height))]; };
    const place = (x, y) => { mk.style.display = 'block'; mk.style.left = (x * 100) + '%'; mk.style.top = ((1 - y) * 100) + '%'; };
    area.addEventListener('pointerdown', (e) => {
      area.setPointerCapture(e.pointerId);
      const [x, y] = at(e); eng.set(S.FX_X, slot, x); eng.set(S.FX_Y, slot, y);
      eng.set(S.FX_Z, slot, e.pointerType === 'pen' && e.pressure > 0 ? e.pressure : 0.6);
      eng.post(PE.FX, slot, 1); fxHeld.set(e.pointerId, slot); place(x, y); tabLights();
    });
    area.addEventListener('pointermove', (e) => {
      if (!area.hasPointerCapture(e.pointerId)) return;
      const [x, y] = at(e); eng.set(S.FX_X, slot, x); eng.set(S.FX_Y, slot, y); place(x, y);
      if (e.pointerType === 'pen' && e.pressure > 0) eng.set(S.FX_Z, slot, e.pressure);
    });
    const up = (e) => { if (!fxHeld.has(e.pointerId)) return; fxHeld.delete(e.pointerId); eng.post(PE.FX, slot, 0); if (!f.latch) mk.style.display = 'none'; tabLights(); };
    area.addEventListener('pointerup', up); area.addEventListener('pointercancel', up);
    box.appendChild(d);
  });
}

// ---- the playing surface: Studio's note grid (blue by degree, roots white, notes out of the key dark) -------------
const BLUE = [0x71, 0x99, 0xff], CYAN = [0x6f, 0xe6, 0xff];
let scalePcs = [];
function refreshGrid() {
  scalePcs = []; for (let i = 0; i < 12; i++) if (eng.inScale(60 + st.key + i)) scalePcs.push(i);
  $('octVal').textContent = (st.oct > 0 ? '+' : '') + st.oct; toggle($('hide'), st.hide);
  surface.layout();
}
let drums = null;                                // (DRUMS: made below, once the surface is)
const surface = new Surface($('grid'), {
  cells: () => {
    if (drums && st.inst === 'drums') return drums.cells();
    const s = info(), n = eng.gridN();
    if (s.kit) { const pads = eng.kitPads(st.sound); return { n, note: (c, r) => eng.gridNote(T, c, r), fill: (c, r) => pads[r * 4 + c].col, label: (c, r) => pads[r * 4 + c].name }; }
    return { n, note: (c, r) => eng.gridNote(T, c, r), fill: (c, r) => noteFill(eng.gridNote(T, c, r)) };
  },
  emit: (s, d1, d2) => eng.midi(s, d1, d2, true),
  onTouch: (v) => { if (drums && st.inst === 'drums') drums.touched(v.cell); },   // DRUMS: a pad touched is the one its knobs show
});
function noteFill(note) {
  if (note < 0) return '#101118';
  if (eng.isRoot(note)) return '#f4f6ff';
  if (!eng.inScale(note)) return '#1d1e27';
  const deg = scalePcs.indexOf(((note - st.key) % 12 + 12) % 12), t = scalePcs.length > 2 ? Math.max(0, deg - 1) / (scalePcs.length - 2) : 0;
  const c = BLUE.map((b, i) => Math.round(b + (CYAN[i] - b) * t));
  return `rgb(${c[0]},${c[1]},${c[2]})`;
}
// surface.noteOn / noteOff for the chord strip: a finger of its own on the same MPE channels
surface.noteOn = function (note, vel) {
  const v = { id: 'x' + Math.random(), cell: { c: -1, r: -1 }, note, x0: 0, y0: 0, x: 0, y: 0, r: 0, f: 0, mouse: true, t0: performance.now(), on: true, sounding: false };
  const c = this.allocCh(); if (!c) return null;
  c.busy = v; v.ch = c.ch; this.voices.set(v.id, v);
  this.o.emit(0xE0 | v.ch, 0, 64); this.o.emit(0xB0 | v.ch, 74, 64); this.o.emit(0xD0 | v.ch, 50, 0); this.o.emit(0x90 | v.ch, note, vel);
  v.sounding = true; v.bend = 8192; v.cc = 64; v.pr = 50; return v;
};
surface.noteOff = function (v) { if (v) this.release(v); };
$('octDown').onclick = () => { st.oct = Math.max(-2, st.oct - 1); eng.set(S.GRID_OCT, 0, st.oct); save(); refreshGrid(); };
$('octUp').onclick = () => { st.oct = Math.min(2, st.oct + 1); eng.set(S.GRID_OCT, 0, st.oct); save(); refreshGrid(); };
$('hide').onclick = () => { st.hide ^= 1; eng.set(S.PAD_NOTES, 0, st.hide); save(); refreshGrid(); };
(function sustain() {
  const b = $('sustain');
  b.addEventListener('pointerdown', (e) => { b.setPointerCapture(e.pointerId); eng.post(PE.SUSTAIN, 1, 0); b.classList.add('on'); });
  const up = () => { eng.post(PE.SUSTAIN, 0, 0); b.classList.remove('on'); };
  b.addEventListener('pointerup', up); b.addEventListener('pointercancel', up);
})();

// ---- what plays: lights on the grid, the chord that flashed, the arp's steps -------------------------------------
let lastChordN = -1;
eng.onSnap((raw) => {
  const s = readSnap(raw, NV);
  drums.onSnap(s);
  if (st.inst === 'drums') surface.setGlow(drums.glow(s), '#ffffff');
  else glowPlayer(s);
  fxGlow.forEach((g, i) => { if (!g) return; const f = s.fx[i], a = Math.max(f.lvl, f.tail * 0.6); g.style.background = `rgba(255,255,255,${(0.22 * a).toFixed(3)})`; });
});
function glowPlayer(s) {
  const g = surface.o.cells(), map = new Map();
  const cellsOf = new Map();
  for (let r = 0; r < g.n; r++) for (let c = 0; c < g.n; c++) { const n = g.note(c, r); if (!cellsOf.has(n)) cellsOf.set(n, []); cellsOf.get(n).push(c + ',' + r); }
  for (const v of s.voices) {
    if (v.track !== T) continue;
    let hit = null;
    for (const k of [0, 12, -12, 24, -24]) { if (cellsOf.has(v.note + k)) { hit = cellsOf.get(v.note + k); break; } }
    if (hit) for (const key of hit) map.set(key, Math.max(map.get(key) || 0, Math.min(1, 0.35 + v.amp * 2.5)));
  }
  surface.setGlow(map, st.arp.on ? '#ffc93c' : st.ch.on ? '#ff5fa8' : '#bcd3ff');
  if (s.chord.n !== lastChordN) {
    if (lastChordN >= 0 && s.chord.deg >= 0 && degEls[s.chord.deg]) { const el = degEls[s.chord.deg]; el.classList.add('flash'); setTimeout(() => el.classList.remove('flash'), 220); }
    lastChordN = s.chord.n;
  }
  const run = !!(s.arp.run & 1);
  if (run !== arpRun || s.arp.pos.some((p, i) => p !== arpPos[i])) { arpRun = run; arpPos = s.arp.pos; if (st.tab === 'arp') drawRings(); }
}

// ---- MIDI: a Lightpad or a keyboard (Web MIDI: the MIDIWeb Browser app on an iPad, Chrome on a computer) ----------
// With SysEx allowed a Lightpad is driven as the FM-1's AFTERGLOW drives it (lightpad.js): set up, our grid program put
// into its memory, and this screen's grid painted on it (the PLAYER's notes, or the DRUMS' pads); its side button
// switches between the two.
const lp = new Lightpad(eng, {
  screen: () => {
    const g = surface.o.cells(), n = g.n, fills = [];
    for (let r = 0; r < n; r++) for (let c = 0; c < n; c++) fills.push(g.fill(c, r));
    return { n, fills, kit: st.inst === 'drums' || !!g.label, col: '#7199ff' };
  },
  track: () => (st.inst === 'drums' ? 1 : 0), tracks: 2,
  side: () => setInst(st.inst === 'drums' ? 'player' : 'drums'),
  changed: () => showMidi(),
});
setInterval(() => lp.tick(), 10);
let midiNow = null;
function showMidi(m) {
  if (m) midiNow = m;
  const el = $('midi');
  el.textContent = midiLabel(lp, midiNow); el.title = midiTitle(lp, midiNow);
  el.classList.toggle('on', !!(midiNow && midiNow.n > 0));
}
const midi = () => hookMidi(eng, lp, showMidi);
const bounce = bounceButton(eng, $('bounce'), 'ATELIER');     // BOUNCE: what plays, into a WAV file (bounce.js)

// ---- DRUMS: sixteen pads of any kit's parts, and the groove (drums.js) --------------------------------------------
drums = createDrums({ eng, st, save, note, $, surface, builtins: SOUNDS, lib: () => lib, libSounds: () => libSounds, libPacks: () => libPacks,
  running: () => eng.running });
function setInst(m) {                            // the header's PLAYER | DRUMS: what the screen and the header play
  m = m === 'drums' ? 'drums' : 'player';
  surface.releaseAll();
  st.inst = m; save();
  document.body.classList.toggle('mode-drums', m === 'drums');
  document.querySelectorAll('#inst button').forEach((b) => b.classList.toggle('sel', b.dataset.inst === m));
  eng.post(PE.SELECT, m === 'drums' ? DT : T, 0); eng.view(m === 'drums' ? DT : T);
  $('browser').classList.add('hidden'); $('parts').classList.add('hidden');
  if (m === 'drums') { drums.render(); selTab(st.drums.tab); } else { showSound(); selTab(st.tab); }
  surface.layout();
}
document.querySelectorAll('#inst button').forEach((b) => (b.onclick = () => { if (b.dataset.inst !== st.inst) setInst(b.dataset.inst); }));

// ---- start --------------------------------------------------------------------------------------------------------
const wantLib = st.lib;
if (wantLib) { st.lib = null; st.sound = MEL[0].id; eng.set(S.SOUND, T, st.sound); }   // (until the library has it again)
eng.set(S.SOUND, T, st.sound);
showSound(); renderMacros(); chordsUI(); renderDegrees(); arpUI(); renderRings(); renderFx(); refreshGrid(); tabLights();
setInst(st.inst);
$('go').onclick = async () => {
  try { await eng.start(); } catch (e) { $('go').textContent = 'Sound could not start: ' + e.message; return; }
  eng.post(PE.SELECT, st.inst === 'drums' ? DT : T, 0);   // (the playing copy starts with the settings, not with this)
  $('start').classList.add('hidden');
  midi();
};
try { lib = await Library.open(); libSounds = await lib.sounds(); libPacks = await lib.packs(); } catch (e) { lib = null; }
if (wantLib && lib) {                            // the last sound of one's own, back (it waits for the start if need be)
  const s = libSounds.find((x) => x.id === wantLib);
  if (s && s.kind === 'kit') {                   // (0.2 played kits in the Player: that kit is now the drums')
    if (!savedDrums) { st.drums.kit = { lib: wantLib }; st.drums.lanesSet = false; }
    save();
  } else setLib(wantLib, true);
}
await drums.libChanged();
drums.applyAll();                                // (the kit and its parts: one's own are read from the library first)
addEventListener('resize', () => { surface.layout(); drawRings(); });
window.__atelier = { eng, st, surface, drums, setInst, get lib() { return lib; }, setLib, get cur() { return cur; }, decodes,
  readSnap: (raw) => readSnap(raw, NV), lp, bounce };
