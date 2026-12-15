// AFTERGLOW for iPad 0.3 – NOISE's way of playing, grown up: the 5 x 5 grid in the sound's two colours (roots white,
// notes out of the key dark but still playable; a kit on a 4 x 4 in its own colours), four tracks side by side, and a
// loop on each that you lay with one tap: a bar of clicks, then play; tap again and it closes on the bar line; tap again
// for a layer over it; hold a second to take the last one off. The loops are AFTERGLOW's own (the FM-1's ag_loops.h):
// they keep the touches, so they play through Smart Chords and the arp and follow the tempo.
// 0.2: a Lightpad lit with this grid (lightpad.js, the FM-1's own driver), NOISE's way; its side button steps the tracks.
// 0.2.1: BOUNCE (bounce.js): what plays, into a WAV file.
// 0.3: the loops kept through a reload (the engine's image of them, as the FM-1 keeps them through a power-off).
// 0.3.1: the sound back on the next tap after iPadOS paused it (engine.js).
// 0.4: an iPhone (afterglow.css): the grid as wide as the screen under the four tracks' squares; MIX swaps it for the mixer.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
import { Engine, S, PE, LOOP, SAY, readSnap, hex } from './engine.js';
import { Surface } from './surface.js';
import { Library } from './library.js';
import { Lightpad, hookMidi, midiLabel, midiTitle } from './lightpad.js';
import { bounceButton } from './bounce.js';

const NT = 4;                                    // tracks (the engine's AG_TRACKS)
const $ = (id) => document.getElementById(id);
const KEYS = 'afterglow.v1';
const eng = await Engine.load('.');
const SOUNDS = eng.sounds();                     // the built-in ones (a person's own come from the library)
const NV = eng.get(90);
const ENG_DEF = [0, 1, 2, 3].map((t) => eng.get(S.SOUND, t));   // AFTERGLOW, WARM PAD, SUB PRESS, GLOW 808
const trDef = (t) => ({ sound: ENG_DEF[t], lib: null, m: [0.5, 0.5, 0.5], level: 0.8, mute: 0, oct: 0, ch: 0, arp: 0 });
const DEF = { sel: 0, key: 0, scale: 1, tempo: 100, vol: 0.8, click: 0, hide: 0, cat: '', pack: '', tracks: [0, 1, 2, 3].map(trDef) };
let st;
try {
  const j = JSON.parse(localStorage.getItem(KEYS) || '{}');
  st = Object.assign(structuredClone(DEF), j);
  st.tracks = [0, 1, 2, 3].map((t) => {
    const x = Object.assign(trDef(t), (Array.isArray(j.tracks) && j.tracks[t]) || {});
    if (!(x.sound >= 0 && x.sound < SOUNDS.length)) x.sound = ENG_DEF[t];
    x.level = Math.max(0, Math.min(1, +x.level || 0)); x.oct = Math.max(-2, Math.min(2, x.oct | 0));
    if (!Array.isArray(x.m) || x.m.length !== 3) x.m = [0.5, 0.5, 0.5]; else x.m = x.m.map((v) => Math.max(0, Math.min(1, +v || 0)));
    return x;
  });
  if (!(st.sel >= 0 && st.sel < NT)) st.sel = 0;
} catch (e) { st = structuredClone(DEF); }
let saveT = 0;
const save = () => { clearTimeout(saveT); saveT = setTimeout(() => { try { localStorage.setItem(KEYS, JSON.stringify(st)); } catch (e) { /* private mode */ } }, 300); };
const CATNAMES = Array.from({ length: 7 }, (_, i) => eng.str(eng.E.g_cat_name(i)));
const catName = (c) => CATNAMES[c] || CATNAMES[0];

// ---- colours: NOISE's -------------------------------------------------------------------------------------------
const rgb = (css) => { const v = parseInt(css.slice(1), 16); return [v >> 16, (v >> 8) & 255, v & 255]; };
const css = (c) => '#' + c.map((x) => Math.round(Math.max(0, Math.min(255, x))).toString(16).padStart(2, '0')).join('');
const mix = (a, b, t) => { const x = rgb(a), y = rgb(b); return css(x.map((v, i) => v + (y[i] - v) * t)); };
const darker = (a, k) => css(rgb(a).map((v) => v * k));
const OUT_OF_KEY = '#373744';                    // NOISE's dark slate: out of the key, still playable

// ---- the tracks' sounds: built-in, or one's own (libCur, once it is in the engine) -------------------------------
const libCur = [null, null, null, null];
const libWait = [null, null, null, null];        // (one's own, while it loads: its library entry)
function info(t) {
  if (libCur[t]) return libCur[t];
  if (libWait[t]) { const s = libWait[t]; return { name: s.name, pack: s.pack, cat: 'LOADING…', kit: s.kind === 'kit', col: s.col.map(hex), loading: true }; }
  return SOUNDS[st.tracks[t].sound] || SOUNDS[0];
}
const soundId = (t) => (libCur[t] ? libCur[t].id : st.tracks[t].sound);
const trackCol = (t) => { const c = info(t).col; return mix(c[0], c[1], 0.5); };

function applyAll() {
  for (let t = 0; t < NT; t++) {
    const tr = st.tracks[t];
    eng.set(S.SOUND, t, tr.sound); for (let i = 0; i < 3; i++) eng.set(S.MACRO, t | (i << 2), tr.m[i]);
    eng.set(S.LEVEL, t, tr.level); eng.set(S.MUTE, t, tr.mute); eng.set(S.TR_OCT, t, tr.oct);
    eng.set(S.CH_ON, t, tr.ch); eng.set(S.ARP_ON, t, tr.arp);
  }
  eng.set(S.KEY, 0, st.key); eng.set(S.SCALE, 0, st.scale); eng.set(S.TEMPO, 0, st.tempo); eng.set(S.VOLUME, 0, st.vol);
  eng.set(S.PAD_NOTES, 0, st.hide); eng.set(S.SLIDE_REL, 0, 1); eng.set(S.PAD_LINK, 0, 1); eng.set(S.CLICK, 0, st.click);
  eng.view(st.sel);
}
applyAll();

// ---- the header: the selected track's sound, the key, the tempo ----------------------------------------------------
const opt = (sel, names, val) => { sel.innerHTML = ''; names.forEach((n, i) => { const o = document.createElement('option'); o.value = i; o.textContent = n; sel.appendChild(o); }); sel.value = val; };
opt($('key'), Array.from({ length: 12 }, (_, i) => eng.keyName(i)), st.key);
opt($('scale'), eng.scaleNames(), st.scale);
$('key').onchange = (e) => { st.key = +e.target.value; eng.set(S.KEY, 0, st.key); save(); gridChanged(); };
$('scale').onchange = (e) => { st.scale = +e.target.value; eng.set(S.SCALE, 0, st.scale); save(); gridChanged(); };
const setTempo = (v) => { st.tempo = Math.max(40, Math.min(240, Math.round(v))); $('tempo').textContent = st.tempo; eng.set(S.TEMPO, 0, st.tempo); save(); };
$('tdown').onclick = () => setTempo(st.tempo - 1); $('tup').onclick = () => setTempo(st.tempo + 1);
hold($('tdown'), () => setTempo(st.tempo - 5)); hold($('tup'), () => setTempo(st.tempo + 5));
$('tempo').textContent = st.tempo;
$('vol').value = st.vol; $('vol').oninput = (e) => { st.vol = +e.target.value; eng.set(S.VOLUME, 0, st.vol); save(); };
function hold(btn, fn) { let t = 0; btn.addEventListener('pointerdown', () => { t = setTimeout(function rep() { fn(); t = setTimeout(rep, 180); }, 450); }); const stop = () => clearTimeout(t); btn.addEventListener('pointerup', stop); btn.addEventListener('pointercancel', stop); btn.addEventListener('pointerleave', stop); }
function showHeader() {
  const t = st.sel, s = info(t);
  $('soundTrack').textContent = t + 1;
  $('soundTrack').style.background = trackCol(t);
  $('soundName').textContent = s.name;
  $('soundCat').textContent = s.loading ? 'LOADING…' : libCur[t] ? `${s.pack} · ${s.cat}` : s.kit ? 'KIT' : s.cat;
  $('soundSwatch').style.background = `linear-gradient(90deg, ${s.col[0]}, ${s.col[1]})`;
}

// ---- choosing sounds -------------------------------------------------------------------------------------------
let lib = null, libSounds = [], libPacks = [];
const loadN = [0, 0, 0, 0];
function setSound(t, id) {                       // a built-in sound on track t
  loadN[t]++; libCur[t] = null; libWait[t] = null; st.tracks[t].lib = null; st.tracks[t].sound = id;
  useSound(t, id);
}
function useSound(t, id, keep) {                // (keep: a saved sound back, with its macros as they were)
  if (t === st.sel) surface.releaseAll();
  if (!keep) st.tracks[t].m = [0.5, 0.5, 0.5];
  eng.set(S.SOUND, t, id); for (let i = 0; i < 3; i++) eng.set(S.MACRO, t | (i << 2), st.tracks[t].m[i]);
  eng.post(PE.TRACK_OFF, t, 0);
  save(); showTrack(t);
  if (t === st.sel) { showHeader(); gridChanged(); }
}
async function setLib(t, key, quiet, keep) {     // one of the person's own on track t: decoded, put in the engine, played
  const my = ++loadN[t];
  const s = libSounds.find((x) => x.id === key);
  if (!s) { if (st.tracks[t].lib === key) { st.tracks[t].lib = null; save(); } return false; }
  st.tracks[t].lib = key; st.pack = s.pack; libCur[t] = null; libWait[t] = s; save();
  showTrack(t); if (t === st.sel) showHeader();
  try {
    let id = eng.soundIdOf(key);
    if (id < 0) id = await eng.putSound(await lib.prepare(key));
    if (my !== loadN[t]) return false;            // (another sound was chosen meanwhile)
    libWait[t] = null;
    libCur[t] = { id, name: s.name, pack: s.pack, cat: s.kind === 'kit' ? 'KIT' : catName(s.cat), kit: s.kind === 'kit', col: s.col.map(hex),
      macros: s.kind === 'kit' ? ['TONE', 'PUNCH', 'LENGTH'] : ['TONE', 'SWELL', 'RELEASE'] };
    useSound(t, id, keep);
    return true;
  } catch (e) {
    if (my !== loadN[t]) return false;
    libWait[t] = null; libCur[t] = null; st.tracks[t].lib = null; save();
    eng.set(S.SOUND, t, st.tracks[t].sound); showTrack(t); if (t === st.sel) { showHeader(); gridChanged(); }
    if (!quiet) note(`${s.name} could not load: ${e.message || e}`);
    return false;
  }
}
const libOrder = () => libSounds.slice().sort((a, b) => a.pack.localeCompare(b.pack) || a.name.localeCompare(b.name));
function step(d) {                               // ◀ ▶: the next sound for the selected track (one's own: the next of them)
  const t = st.sel;
  if (st.tracks[t].lib) { const L = libOrder(), i = L.findIndex((x) => x.id === st.tracks[t].lib); if (L.length) setLib(t, L[(i + d + L.length) % L.length].id); return; }
  setSound(t, (st.tracks[t].sound + d + SOUNDS.length) % SOUNDS.length);
}
$('prev').onclick = () => step(-1);
$('next').onclick = () => step(1);
$('soundBtn').onclick = () => openBrowser();
const MINE = 'MY SOUNDS';
const CATS = [...new Set(SOUNDS.map((s) => s.cat)), MINE];
function openBrowser(cat) {
  const t = st.sel, cats = $('cats'); cats.innerHTML = '';
  $('btitle').textContent = 'TRACK ' + (t + 1);
  $('btitle').style.background = trackCol(t);
  st.cat = cat || (st.tracks[t].lib ? MINE : info(t).cat);
  if (!CATS.includes(st.cat)) st.cat = CATS[0];
  for (const c of CATS) { const b = document.createElement('button'); b.textContent = c; b.className = (c === st.cat ? 'sel' : '') + (c === MINE ? ' mine' : ''); b.onclick = () => openBrowser(c); cats.appendChild(b); }
  const list = $('list'); list.innerHTML = '';
  $('mine').classList.toggle('hidden', st.cat !== MINE);
  if (st.cat === MINE) renderMine(list);
  else for (const s of SOUNDS.filter((x) => x.cat === st.cat)) {
    const b = document.createElement('button'); b.className = 'item' + (!st.tracks[t].lib && s.id === st.tracks[t].sound ? ' sel' : '');
    b.innerHTML = '<div class="sw"></div><div class="t"></div><div class="m"></div>';
    b.querySelector('.sw').style.background = `linear-gradient(90deg,${s.col[0]},${s.col[1]})`;
    b.querySelector('.t').textContent = s.name;
    b.querySelector('.m').textContent = s.kit ? eng.kitPads(s.id).map((p) => p.name).filter(Boolean).slice(0, 5).join(' · ') : s.macros.join(' · ');
    b.onclick = () => { setSound(t, s.id); openBrowser(st.cat); };
    list.appendChild(b);
  }
  $('browser').classList.remove('hidden');
}
$('bclose').onclick = () => $('browser').classList.add('hidden');

// ---- MY SOUNDS: the person's own, shared with ATELIER (the same storage on this site) ------------------------------
function renderMine(list) {
  const t = st.sel, packs = $('packs'); packs.innerHTML = '';
  const n = new Map(); for (const s of libSounds) n.set(s.pack, (n.get(s.pack) || 0) + 1);
  const shown = libPacks.filter((p) => n.has(p.id));
  const sel = st.pack && shown.some((p) => p.id === st.pack) ? st.pack : '';
  const chip = (id, label) => { const b = document.createElement('button'); b.textContent = label; b.className = id === sel ? 'sel' : ''; b.onclick = () => { st.pack = id; save(); openBrowser(MINE); }; packs.appendChild(b); };
  if (shown.length) chip('', 'ALL');
  for (const p of shown.sort((a, b) => a.name.localeCompare(b.name))) chip(p.id, `${p.name} (${n.get(p.id)})`);
  $('removePack').classList.toggle('hidden', !sel);
  $('removePack').textContent = 'REMOVE ' + (libPacks.find((p) => p.id === sel)?.name || '').toUpperCase();
  if (!lib) { list.innerHTML = '<div class="empty">This browser keeps no storage for this page (a private window?), so your own sounds cannot be kept here.</div>'; return; }
  if (!libSounds.length) { list.innerHTML = $('mineHelp').innerHTML; return; }
  for (const s of libOrder().filter((x) => !sel || x.pack === sel)) {
    const b = document.createElement('button'); b.className = 'item' + (st.tracks[t].lib === s.id ? ' sel' : '');
    b.innerHTML = '<div class="sw"></div><div class="t"></div><div class="m"></div><div class="d"></div>';
    b.querySelector('.sw').style.background = `linear-gradient(90deg,${hex(s.col[0])},${hex(s.col[1])})`;
    b.querySelector('.t').textContent = s.name;
    b.querySelector('.m').textContent = `${s.pack} · ${s.kind === 'kit' ? 'KIT' : catName(s.cat)}`;
    b.querySelector('.d').textContent = s.desc || '';
    b.onclick = () => { setLib(t, s.id); openBrowser(MINE); };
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
  note(rep.map((r) => r.error ? `${r.zip}: ${r.error}` : r.packs.map((p) => `${p.name}: ${p.sounds} sound${p.sounds === 1 ? '' : 's'}${p.skipped.length ? ` (${p.skipped.length} left out: ${[...new Set(p.skipped.map((x) => x.why))].join('; ')})` : ''}`).join('\n')).join('\n'));
  const added = rep.flatMap((r) => r.packs).find((p) => p.sounds);
  if (added) st.pack = added.id;
  openBrowser(MINE);
};
(function removeBtn() {
  const b = $('removePack'); let armed = 0;
  b.onclick = async () => {
    if (!armed) { armed = setTimeout(() => { armed = 0; openBrowser(MINE); }, 3000); b.textContent = 'TAP AGAIN TO REMOVE'; return; }
    clearTimeout(armed); armed = 0;
    const id = st.pack, gone = libSounds.filter((x) => x.pack === id);
    for (let t = 0; t < NT; t++) if (st.tracks[t].lib && gone.some((x) => x.id === st.tracks[t].lib)) setSound(t, ENG_DEF[t]);   // (a built-in one first)
    await lib.remove(id);
    libSounds = await lib.sounds(); libPacks = await lib.packs(); st.pack = ''; save();
    for (const s of gone) { const k = eng.soundIdOf(s.id); if (k >= 0) eng.clearSlot(k - eng.builtin); }
    openBrowser(MINE);
  };
})();
function note(text) {                           // a short message over the page (tap it away)
  const n = $('note'); n.textContent = text; n.classList.remove('hidden');
  clearTimeout(note.t); note.t = setTimeout(() => n.classList.add('hidden'), 9000);
}
$('note').onclick = () => $('note').classList.add('hidden');

// ---- the song: four tracks, a loop each, and the mixer --------------------------------------------------------------
const trk = [];                                  // each track's elements
for (let t = 0; t < NT; t++) {
  const d = document.createElement('div'); d.className = 'trk'; d.dataset.t = t;
  d.innerHTML = `<button class="thead" aria-label="Play track ${t + 1}"><span class="trow"><span class="tnum">${t + 1}</span><span class="tdots"><i class="dch" title="CHORDS"></i><i class="darp" title="ARP"></i></span></span><span class="tname"></span></button>
    <div class="clipwrap"><canvas class="clip" aria-label="Track ${t + 1}'s loop: tap to record, tap again to close it; hold a second to take the last layer off"></canvas></div>
    <div class="tinfo"><span class="i1"></span><span class="is"></span><span class="i2"></span></div>
    <div class="macs">${[0, 1, 2].map((i) => `<div class="mac" data-i="${i}"><span class="ml"></span><div class="mb"><div class="mf"></div></div></div>`).join('')}</div>
    <div class="fader" aria-label="Track ${t + 1}'s level"><div class="ffill"></div><div class="vu"></div></div>
    <div class="tbtns"><button class="mute" aria-label="Mute track ${t + 1}">M</button><button class="clr" aria-label="Clear track ${t + 1}'s loop">&#10005;</button></div>`;
  $('tracks').appendChild(d);
  const e = { el: d, head: d.querySelector('.thead'), name: d.querySelector('.tname'), clip: d.querySelector('.clip'), info: [...d.querySelectorAll('.tinfo span')],
    fader: d.querySelector('.fader'), fill: d.querySelector('.ffill'), vu: d.querySelector('.vu'), mute: d.querySelector('.mute'), clr: d.querySelector('.clr'),
    dch: d.querySelector('.dch'), darp: d.querySelector('.darp'), macs: [...d.querySelectorAll('.mac')], vuv: 0, down: 0, armClr: 0 };
  trk.push(e);
  e.head.onclick = () => select(t);
  // the clip: as the FM-1's REC button, for this track (it becomes the one the grid plays)
  e.clip.addEventListener('pointerdown', (ev) => {
    e.clip.setPointerCapture(ev.pointerId);
    if (st.sel !== t) select(t);
    eng.post(PE.BTN_REC, 1, 0); e.down = performance.now();
  });
  const up = () => { if (!e.down) return; e.down = 0; eng.post(PE.BTN_REC, 0, 0); };
  e.clip.addEventListener('pointerup', up); e.clip.addEventListener('pointercancel', up);
  // the level: drag up and down; a double tap: back to 0.8
  let last = 0;
  const lvl = (ev) => { const r = e.fader.getBoundingClientRect(); setLevel(t, (r.bottom - ev.clientY) / r.height); };
  e.fader.addEventListener('pointerdown', (ev) => { e.fader.setPointerCapture(ev.pointerId); const now = performance.now();
    if (now - last < 300) { setLevel(t, 0.8); last = 0; return; } last = now; lvl(ev); });
  e.fader.addEventListener('pointermove', (ev) => { if (e.fader.hasPointerCapture(ev.pointerId)) lvl(ev); });
  // the sound's three macros (AFTERGLOW's SOUND page): drag across; a double tap: back to the middle, as it was made
  e.macs.forEach((mc, i) => {
    const bar = mc.querySelector('.mb'); let lastM = 0;
    const setM = (ev) => { const r = bar.getBoundingClientRect(); setMacro(t, i, (ev.clientX - r.left) / r.width); };
    mc.addEventListener('pointerdown', (ev) => { mc.setPointerCapture(ev.pointerId); const now = performance.now();
      if (now - lastM < 300) { setMacro(t, i, 0.5); lastM = 0; return; } lastM = now; setM(ev); });
    mc.addEventListener('pointermove', (ev) => { if (mc.hasPointerCapture(ev.pointerId)) setM(ev); });
  });
  e.mute.onclick = () => { st.tracks[t].mute ^= 1; eng.set(S.MUTE, t, st.tracks[t].mute); save(); showTrack(t); };
  e.clr.onclick = () => {                          // two taps: the loop goes
    if (!e.armClr) { e.armClr = setTimeout(() => { e.armClr = 0; e.clr.classList.remove('arm'); }, 2500); e.clr.classList.add('arm'); sayText(`TRACK ${t + 1} · TAP ✕ AGAIN TO CLEAR`); return; }
    clearTimeout(e.armClr); e.armClr = 0; e.clr.classList.remove('arm');
    eng.post(PE.CLEAR, t, 0);
  };
}
function setMacro(t, i, v) { st.tracks[t].m[i] = Math.max(0, Math.min(1, v)); eng.set(S.MACRO, t | (i << 2), st.tracks[t].m[i]); save(); showTrack(t); }
function setLevel(t, v) { st.tracks[t].level = Math.max(0, Math.min(1, v)); eng.set(S.LEVEL, t, st.tracks[t].level); save(); showTrack(t); }
function showTrack(t) {
  const e = trk[t], s = info(t), tr = st.tracks[t], c = trackCol(t);
  e.el.style.setProperty('--tc', c);
  e.el.classList.toggle('sel', t === st.sel); e.el.classList.toggle('muted', !!tr.mute);
  e.name.textContent = s.name;
  e.fill.style.height = (tr.level * 100).toFixed(1) + '%';
  e.mute.classList.toggle('on', !!tr.mute);
  e.dch.classList.toggle('on', !!tr.ch); e.darp.classList.toggle('on', !!tr.arp);
  const names = s.macros || ['MACRO 1', 'MACRO 2', 'MACRO 3'];
  e.macs.forEach((mc, i) => { mc.querySelector('.ml').textContent = names[i] || 'MACRO ' + (i + 1); mc.querySelector('.mf').style.width = (tr.m[i] * 100).toFixed(1) + '%'; });
}
function select(t) {                             // the track the grid (and a Lightpad, a keyboard) plays
  if (t === st.sel) return;
  surface.releaseAll();
  st.sel = t; save();
  eng.post(PE.SELECT, t, 0); eng.view(t);
  for (let i = 0; i < NT; i++) showTrack(i);
  showHeader(); switches(); gridChanged();
  $('browser').classList.add('hidden');
}

// the transport: PLAY (stop, or every loop from the top; no loop: the selected sound's phrase), REC for the selected track,
// UNDO, where the loops are, the click, CLEAR ALL
$('playBtn').onclick = () => eng.post(PE.BTN_PLAY, 1, 0);
(function recBtn() {
  const b = $('recBtn'); let down = 0;
  b.addEventListener('pointerdown', (ev) => { b.setPointerCapture(ev.pointerId); down = 1; eng.post(PE.BTN_REC, 1, 0); });
  const up = () => { if (!down) return; down = 0; eng.post(PE.BTN_REC, 0, 0); };
  b.addEventListener('pointerup', up); b.addEventListener('pointercancel', up);
})();
$('undo').onclick = () => eng.post(PE.UNDO, st.sel, 0);
opt($('click'), eng.clickNames(), st.click);
$('click').onchange = (e) => { st.click = +e.target.value; eng.set(S.CLICK, 0, st.click); save(); };
const bounce = bounceButton(eng, $('bounce'), 'AFTERGLOW');   // BOUNCE: what plays, into a WAV file (bounce.js)
(function clearAll() {
  const b = $('clearAll'); let armed = 0;
  b.onclick = () => {
    if (!armed) { armed = setTimeout(() => { armed = 0; b.classList.remove('arm'); b.textContent = 'CLEAR ALL'; }, 2500); b.classList.add('arm'); b.textContent = 'TAP AGAIN'; return; }
    clearTimeout(armed); armed = 0; b.classList.remove('arm'); b.textContent = 'CLEAR ALL';
    eng.post(PE.CLEAR_ALL, 0, 0);
  };
})();

// ---- the grid: NOISE's colours ----------------------------------------------------------------------------------------
let model = null;                                // the grid of the selected track, worked out when something changes
function gridChanged() { model = null; surface.layout(); switches(); }
function gridModel() {
  if (model) return model;
  const t = st.sel, s = info(t), n = eng.gridN(), notes = [], fills = [], labels = [];
  const pads = n === 4 ? eng.kitPads(soundId(t)) : null;   // (a kit: the engine's 4 x 4, as it plays it)
  for (let r = 0; r < n; r++) for (let c = 0; c < n; c++) {
    const note = eng.gridNote(t, c, r), i = r * n + c;
    notes[i] = note;
    if (pads) { fills[i] = pads[r * 4 + c].col; labels[i] = pads[r * 4 + c].name; } else fills[i] = noteFill(note, s.col);
  }
  const cellsOf = new Map();
  notes.forEach((note, i) => { if (!cellsOf.has(note)) cellsOf.set(note, []); cellsOf.get(note).push((i % n) + ',' + Math.floor(i / n)); });
  model = { n, kit: !!pads, notes, fills, labels, cellsOf };
  return model;
}
function noteFill(note, col) {                   // NOISE: the sound's two colours round the octave, the root white
  if (note < 0 || note > 127) return '#000000';
  if (eng.isRoot(note)) return '#ffffff';
  if (!eng.inScale(note)) return OUT_OF_KEY;
  return mix(col[0], col[1], ((((note - st.key) % 12) + 12) % 12) / 12);   // (round the octave from the key, as the FM-1)
}
const surface = new Surface($('grid'), {
  cells: () => {
    const m = gridModel();
    return { n: m.n, note: (c, r) => m.notes[r * m.n + c], fill: (c, r) => m.fills[r * m.n + c], label: m.kit ? (c, r) => m.labels[r * m.n + c] : null };
  },
  emit: (s, d1, d2) => eng.midi(s, d1, d2, true),
});
// the one-tap switches (NOISE's): the octave, only the scale's notes, Smart Chords, the arp, sustain
function switches() {
  const t = st.sel, tr = st.tracks[t], kit = info(t).kit;
  $('octVal').textContent = kit ? '–' : (tr.oct > 0 ? '+' : '') + tr.oct;
  $('octDown').disabled = $('octUp').disabled = kit;
  $('hide').classList.toggle('on', !!st.hide); $('hide').disabled = kit;
  $('chords').classList.toggle('on', !!tr.ch); $('arp').classList.toggle('on', !!tr.arp);
}
const setOct = (d) => { const t = st.sel, tr = st.tracks[t]; tr.oct = Math.max(-2, Math.min(2, tr.oct + d)); eng.set(S.TR_OCT, t, tr.oct); save(); switches(); };
$('octDown').onclick = () => setOct(-1); $('octUp').onclick = () => setOct(1);
$('hide').onclick = () => { st.hide ^= 1; eng.set(S.PAD_NOTES, 0, st.hide); save(); gridChanged(); };
$('chords').onclick = () => { const t = st.sel, tr = st.tracks[t]; tr.ch ^= 1; eng.set(S.CH_ON, t, tr.ch); save(); switches(); showTrack(t); };
$('arp').onclick = () => { const t = st.sel, tr = st.tracks[t]; tr.arp ^= 1; eng.set(S.ARP_ON, t, tr.arp); save(); switches(); showTrack(t); };
(function sustain() {
  const b = $('sustain');
  b.addEventListener('pointerdown', (e) => { b.setPointerCapture(e.pointerId); eng.post(PE.SUSTAIN, 1, 0); b.classList.add('on'); });
  const up = () => { eng.post(PE.SUSTAIN, 0, 0); b.classList.remove('on'); };
  b.addEventListener('pointerup', up); b.addEventListener('pointercancel', up);
})();
// MIX (a phone only: the stylesheet shows the button there): the mixer in place of the grid, and back. Not kept: the
// page opens on the grid.
$('mix').onclick = () => {
  const on = document.body.classList.toggle('mix');
  $('mix').classList.toggle('on', on);
  if (on) surface.releaseAll();                  // (a finger still on the grid would never be seen to lift)
};

// ---- what plays: the loops' squares, the grid's lights, the mixer's meters, the player's messages -------------------
let snapS = null, sayN = -1;
eng.onSnap((raw) => {
  const s = readSnap(raw, NV);
  snapS = s;
  // the grid: the selected track's notes light their pads (a loop's too: follow the light)
  const m = gridModel(), map = new Map();
  for (const v of s.voices) {
    if (v.track !== st.sel) continue;
    let hit = null;
    for (const k of [0, -12, 12, -24, 24]) { if (m.cellsOf.has(v.note + k)) { hit = m.cellsOf.get(v.note + k); break; } }
    if (hit) for (const key of hit) map.set(key, Math.max(map.get(key) || 0, Math.min(1, 0.35 + v.amp * 2.5)));
  }
  surface.setGlow(map, mix(trackCol(st.sel), '#ffffff', 0.6));
  // the transport
  const L = s.loops, run = s.clock.run;
  put($('playBtn'), run ? '■ STOP' : s.demo ? '■ PHRASE' : '▶ PLAY');
  $('playBtn').classList.toggle('on', run || s.demo);
  const rec = L.rec >= 0 ? L.tracks[L.rec].st : 0;
  $('recBtn').classList.toggle('on', rec === LOOP.REC || rec === LOOP.DUB);
  $('recBtn').classList.toggle('armed', rec === LOOP.ARMED);
  put($('pos'), s.clock.count > 0 ? `COUNT-IN ${s.clock.count}` : run ? `BAR ${s.clock.bar} · ${s.clock.beat}` : 'STOPPED');
  $('pos').classList.toggle('count', s.clock.count > 0);
  put($('memTxt'), L.mem >= 50 ? `MEMORY ${L.mem} %` : ''); $('mem').classList.toggle('hidden', L.mem < 50);
  for (let t = 0; t < NT; t++) {
    const x = L.tracks[t], e = trk[t];
    // (the loop's line in two halves: an iPad shows them in a row, a phone's narrow track one over the other)
    const two = x.st === LOOP.ARMED ? ['COUNT-IN'] : x.st === LOOP.REC ? (L.target ? ['CLOSES AT', ' ', bars(L.target)] : ['RECORDING', ' · ', `BAR ${s.clock.bar}`])
      : x.st === LOOP.DUB ? [`LAYER ${x.layers + 1}`, ' · ', bars(x.bars)] : x.bars ? [bars(x.bars), ' · ', `${x.layers} LAYER${x.layers === 1 ? '' : 'S'}`]
      : t === st.sel ? ['TAP TO', ' ', 'RECORD'] : ['NO LOOP'];
    for (let i = 0; i < 3; i++) put(e.info[i], two[i] || '');
    e.vuv = Math.max(s.peak[t], e.vuv * 0.8);
    e.vu.style.height = Math.min(100, Math.sqrt(e.vuv) * 100).toFixed(1) + '%';
  }
  if (s.say.n !== sayN) { if (sayN >= 0) sayText(sayOf(s.say)); sayN = s.say.n; }
  keepWatch(s);
});
const bars = (n) => `${n} BAR${n === 1 ? '' : 'S'}`;
function put(el, txt) { if (el.textContent !== txt) el.textContent = txt; }   // (30 times a second: only what changed)
function sayOf(m) {                              // the player's message, as the FM-1's screen puts it
  const t = m.arg & 3, n = m.arg >> 4, tr = `TRACK ${t + 1} · `;
  switch (m.code) {
    case SAY.SUSTAIN: return 'SUSTAIN ' + (m.arg ? 'ON' : 'OFF');
    case SAY.PHRASE: return m.arg ? 'THE PHRASE PLAYS' : 'THE PHRASE STOPS';
    case SAY.ARMED: return tr + 'COUNT-IN';
    case SAY.REC: return tr + 'RECORDING';
    case SAY.CLOSES: return tr + 'CLOSES AT ' + bars(n);
    case SAY.LOOP: return tr + 'LOOP ' + bars(n);
    case SAY.LAYER: return tr + `LAYER ${n} RECORDING`;
    case SAY.LAYER_DONE: return tr + `${n} LAYER${n === 1 ? '' : 'S'}`;
    case SAY.UNDONE: return tr + (n ? 'LAYER OFF' : 'LOOP OFF');
    case SAY.NOTHING_OFF: return tr + 'NOTHING TO UNDO';
    case SAY.CANCELLED: return tr + 'CALLED OFF';
    case SAY.CLEARED: return tr + 'LOOP CLEARED';
    case SAY.FULL: return tr + 'LOOP MEMORY FULL';
    case SAY.LAYERS_FULL: return tr + '8 LAYERS: FULL';
    case SAY.EMPTY: return tr + 'NO LOOP YET';
    case SAY.NOTHING_LAID: return tr + 'NOTHING PLAYED';
    case SAY.ALL_CLEARED: return 'ALL LOOPS CLEARED';
    case SAY.NO_LOOPS: return 'NO LOOPS';
    case SAY.PLAY: return 'LOOPS PLAY';
    case SAY.STOP: return 'LOOPS STOP';
    default: return '';
  }
}
function sayText(txt) {
  if (!txt) return;
  const el = $('say'); el.textContent = txt; el.classList.add('on');
  clearTimeout(sayText.t); sayText.t = setTimeout(() => el.classList.remove('on'), 3500);
}
// the loops' squares (NOISE's clip pads): none, a hollow square (a plus on the selected track); the count-in, a red dot
// pulsing with the beats to go; the first take, a red ring; a loop, a pie in the track's colour going round (filled
// when stopped); a layer being laid, the pie with a red ring
function drawClips(now) {
  const s = snapS;
  for (let t = 0; t < NT; t++) {
    const cv = trk[t].clip, W = cv.clientWidth, H = cv.clientHeight;
    if (!W || !H) continue;
    const dpr = Math.min(3, devicePixelRatio || 1);
    if (cv.width !== Math.round(W * dpr) || cv.height !== Math.round(H * dpr)) { cv.width = Math.round(W * dpr); cv.height = Math.round(H * dpr); }
    const ctx = cv.getContext('2d'); ctx.setTransform(dpr, 0, 0, dpr, 0, 0); ctx.clearRect(0, 0, W, H);
    const x = s ? s.loops.tracks[t] : { st: 0, bars: 0, layers: 0, pos: 0 }, run = s && s.clock.run;
    const col = trackCol(t), cx = W / 2, cy = H / 2, R = Math.min(W, H) / 2 - 5, pulse = 0.5 + 0.5 * Math.sin(now / 130);
    const rr = Math.min(14, R * 0.25);
    ctx.lineWidth = 2;
    rounded(ctx, 2, 2, W - 4, H - 4, rr);
    if (x.st === LOOP.EMPTY) {
      ctx.strokeStyle = darker(col, 0.7); ctx.stroke();
      if (t === st.sel) { ctx.strokeStyle = col; ctx.lineWidth = 3; const k = R * 0.28; ctx.beginPath(); ctx.moveTo(cx - k, cy); ctx.lineTo(cx + k, cy); ctx.moveTo(cx, cy - k); ctx.lineTo(cx, cy + k); ctx.stroke(); }
    } else if (x.st === LOOP.ARMED) {
      ctx.strokeStyle = '#ff3b4f'; ctx.stroke();
      ctx.globalAlpha = 0.55 + 0.45 * pulse; ctx.fillStyle = '#ff3b4f';
      ctx.beginPath(); ctx.arc(cx, cy, R * (0.42 + 0.08 * pulse), 0, 6.2832); ctx.fill(); ctx.globalAlpha = 1;
      text(ctx, s ? String(s.clock.count || '') : '', cx, cy, R * 0.55, '#ffffff');
    } else if (x.st === LOOP.REC) {
      ctx.fillStyle = 'rgba(255,59,79,.12)'; ctx.fill();
      ctx.strokeStyle = '#ff3b4f'; ctx.lineWidth = 3 + 2 * pulse; ctx.beginPath(); ctx.arc(cx, cy, R * 0.72, 0, 6.2832); ctx.stroke();
      const beat = s ? (s.clock.beat - 1) / 4 : 0;
      ctx.lineWidth = 5; ctx.beginPath(); ctx.arc(cx, cy, R * 0.72, -Math.PI / 2, -Math.PI / 2 + 6.2832 * (beat + 0.25)); ctx.stroke();
      text(ctx, s ? String(s.loops.target || s.clock.bar) : '', cx, cy - R * 0.06, R * 0.5, '#ffffff');
      text(ctx, s && s.loops.target ? 'CLOSES' : 'REC', cx, cy + R * 0.34, R * 0.2, '#ff8a96');
    } else {
      const dub = x.st === LOOP.DUB;
      ctx.fillStyle = run ? 'rgba(255,255,255,.04)' : col; ctx.globalAlpha = run ? 1 : 0.55; ctx.fill(); ctx.globalAlpha = 1;
      ctx.strokeStyle = dub ? '#ff3b4f' : col; ctx.lineWidth = dub ? 3 + 2 * pulse : 2; ctx.stroke();
      if (run) {                                   // the pie: how far round
        const r = R * 0.74;
        ctx.fillStyle = darker(col, 0.35); ctx.beginPath(); ctx.arc(cx, cy, r, 0, 6.2832); ctx.fill();
        ctx.fillStyle = col; ctx.beginPath(); ctx.moveTo(cx, cy); ctx.arc(cx, cy, r, -Math.PI / 2, -Math.PI / 2 + 6.2832 * x.pos); ctx.closePath(); ctx.fill();
      }
      text(ctx, String(x.bars), cx, cy - R * 0.05, R * 0.5, run ? '#ffffff' : '#0d0e13', true);
      // a dot a layer
      const nl = Math.min(8, x.layers + (dub ? 1 : 0)), gap = R * 0.16;
      for (let i = 0; i < nl; i++) {
        ctx.fillStyle = dub && i === nl - 1 ? '#ff3b4f' : run ? '#ffffff' : '#0d0e13';
        ctx.beginPath(); ctx.arc(cx + (i - (nl - 1) / 2) * gap, cy + R * 0.42, R * 0.045, 0, 6.2832); ctx.fill();
      }
    }
    const e = trk[t];                              // REC held (a loop, nothing being laid): a white ring fills to the second it
    if (e.down && x.bars && (!s || s.loops.rec < 0 || s.loops.rec === t)) {   // takes to take the last layer off
      const k = Math.min(1, (now - e.down) / 1000);
      if (k > 0.2 && k < 1) { ctx.strokeStyle = '#ffffff'; ctx.lineWidth = 4; ctx.beginPath(); ctx.arc(cx, cy, R * 0.9, -Math.PI / 2, -Math.PI / 2 + 6.2832 * k); ctx.stroke(); }
    }
  }
}
function rounded(ctx, x, y, w, h, r) {
  ctx.beginPath(); ctx.moveTo(x + r, y); ctx.arcTo(x + w, y, x + w, y + h, r); ctx.arcTo(x + w, y + h, x, y + h, r);
  ctx.arcTo(x, y + h, x, y, r); ctx.arcTo(x, y, x + w, y, r); ctx.closePath();
}
function text(ctx, s, x, y, size, col, bold) {
  ctx.fillStyle = col; ctx.font = `${bold === false ? 600 : 800} ${Math.round(size)}px -apple-system, system-ui, sans-serif`;
  ctx.textAlign = 'center'; ctx.textBaseline = 'middle'; ctx.fillText(s, x, y);
}
(function frame(now) { drawClips(now); requestAnimationFrame(frame); })(performance.now());

// ---- MIDI: a Lightpad or a keyboard (Web MIDI: the MIDIWeb Browser app on an iPad, Chrome on a computer) -------------
// A Lightpad gets more than its notes read: with SysEx allowed, the FM-1's own driver (lightpad.js) sets it up and puts
// AFTERGLOW GRID into its memory, so it lights up with this grid, NOISE's way, and its side button steps the tracks.
const lp = new Lightpad(eng, {
  screen: () => { const m = gridModel(); return { n: m.n, fills: m.fills, kit: m.kit, col: info(st.sel).col[0] }; },
  track: () => st.sel, tracks: NT,
  side: () => select((st.sel + 1) % NT),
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

// ---- the loops, kept through a reload: after each change (a take or a layer closed, UNDO, a clear) the page asks the
// engine for its image of them (the FM-1 keeps the same one through a power-off) and keeps it; at the start it hands
// it back, and they come back stopped (PLAY plays them). Nothing is kept while a take or a layer is laid.
const LOOPS = 'afterglow.loops.v1', ADOPT = 'adopt';
let keptSig = null, keeping = false, keepAt = 0;  // keptSig: what the kept image holds (null: not yet back from it)
const loopSig = (L) => L.tracks.map((x) => x.bars + '/' + x.layers).join(' ') + ' ' + L.mem;
const toB64 = (u8) => { let t = ''; for (let i = 0; i < u8.length; i += 0x8000) t += String.fromCharCode.apply(null, u8.subarray(i, i + 0x8000)); return btoa(t); };
const fromB64 = (t) => Uint8Array.from(atob(t), (c) => c.charCodeAt(0));
function keepWatch(s) {
  const L = s.loops, sig = loopSig(L);
  if (keptSig === ADOPT) { keptSig = sig; return; }   // (what the engine holds right after the start: the kept image)
  if (keptSig === null || sig === keptSig || keeping || L.rec >= 0 || s.clock.count > 0 || performance.now() - keepAt < 300) return;
  keepLoops(sig);
}
async function keepLoops(sig) {
  keeping = true;
  try {
    const img = await eng.keepSave();
    if (img instanceof Uint8Array) localStorage.setItem(LOOPS, toB64(img));
    else if (img === 0) localStorage.removeItem(LOOPS);
    else return;                                  // (being laid, or no answer: the next change tries again)
    keptSig = sig;
  } catch (e) { keptSig = sig; }                  // (no room in the page's storage, or private browsing: not kept)
  finally { keeping = false; keepAt = performance.now(); }
}
async function loopsBack() {
  let img = null;
  try { const t = localStorage.getItem(LOOPS); if (t) img = fromB64(t); } catch (e) { img = null; }
  if (img && img.length && await eng.keepLoad(img) === 1) sayText('LOOPS BACK · PLAY PLAYS THEM');
  keptSig = ADOPT;                                 // (a refused image stays kept until the loops change)
}

// ---- start ----------------------------------------------------------------------------------------------------------
for (let t = 0; t < NT; t++) showTrack(t);
showHeader(); switches();
// (Safari on an iPhone or iPad, not yet on the Home Screen: say how; from there it opens full screen, with no bars.
//  Not in the MIDIWeb Browser, which has Web MIDI and is where a Lightpad is played from.)
if (navigator.maxTouchPoints > 0 && 'standalone' in navigator && !navigator.standalone && !navigator.requestMIDIAccess) $('homeHint').classList.remove('hidden');
$('go').onclick = async () => {
  try { await eng.start(); } catch (e) { $('go').textContent = 'Sound could not start: ' + e.message; return; }
  eng.post(PE.SELECT, st.sel, 0);                // (the playing copy starts with the settings, not with this)
  $('start').classList.add('hidden');
  midi();
  loopsBack();
};
try { lib = await Library.open(); libSounds = await lib.sounds(); libPacks = await lib.packs(); } catch (e) { lib = null; }
for (let t = 0; t < NT; t++) {                   // each track's own sound back (they wait for the start if need be)
  const key = st.tracks[t].lib;
  if (key && lib) setLib(t, key, true, true); else if (key) { st.tracks[t].lib = null; save(); }
}
addEventListener('resize', () => surface.layout());
window.__afterglow = { eng, st, surface, select, setSound, setLib, get lib() { return lib; }, libCur, readSnap: (raw) => readSnap(raw, NV),
  snap: () => snapS, info, lp, bounce, get keptSig() { return keptSig; }, LOOPS };
