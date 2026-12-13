// ATELIER Drums (0.3) – the Studio Drums side of ATELIER: sixteen pads, each a part of any kit you have (the built-in
// ones and your own), coloured by what kind of drum it is, with its own PITCH, DECAY, TONE and LEVEL; ◀ ▶ swap a pad's
// part for the next of its kind in every kit; and the GROOVE: a drummer on the tempo with a style, four faders for how
// busy each group is (KICK, SNARE, HATS, PERC), SWING, VARY, the pads it plays (its lanes) and FILL. It plays on the
// engine's track 1, beside the Player's track 0, so a groove runs under the keys.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
import { S, PE, ROLE } from './engine.js';

export const DT = 1;                                   // the drums' track in the engine
// what kind of drum: its name, its colour (a family a hue: the snares purple, the hats orange), its group's fader
export const ROLE_NAME = ['OTHER', 'KICK', 'SNARE', 'CLAP', 'HAT', 'OPEN HAT', 'CYMBAL', 'TOM', 'PERC', 'FX'];
export const ROLE_COL = ['#7d8299', '#ff4f8b', '#9d6bff', '#c39bff', '#ff9a3c', '#ffc06e', '#e6c04a', '#4f9dff', '#3fcf8e', '#34d6e0'];
const GROUPS = [{ name: 'KICK', col: ROLE_COL[1] }, { name: 'SNARE', col: ROLE_COL[2] }, { name: 'HATS', col: ROLE_COL[4] }, { name: 'PERC', col: ROLE_COL[8] }];
// a drum's kind from its name (a pad's name and its file's)
export function roleOf(text) {
  const n = ` ${String(text || '').toUpperCase().replace(/[^A-Z0-9]+/g, ' ')} `;
  if (/KICK|\sBD\s|BASS ?DRUM|\s808\s|BOOM|KCK/.test(n)) return ROLE.KICK;
  if (/OPEN|\sOH\s|\sOHH\s|\sHHO\s/.test(n)) return ROLE.OPEN;
  if (/HAT|\sHH\s|\sHHC\s|\sCH\s|HIHAT/.test(n)) return ROLE.HAT;
  if (/CLAP|SNAP|\sCLP\s/.test(n)) return ROLE.CLAP;
  if (/SNARE|\sSD\s|\sSNR\s|\sRIM|STICK/.test(n)) return ROLE.SNARE;
  if (/CRASH|RIDE|CYM|SPLASH|CHINA/.test(n)) return ROLE.CYMBAL;
  if (/TOM|FLOOR/.test(n)) return ROLE.TOM;
  if (/SHAK|TAMB|COWB|CONGA|BONGO|CLAVE|WOOD|BLOCK|PERC|TABLA|TRIANG|CABASA|GUIRO|AGOGO|TIMB|CAJON|BELL|MARACA|DJEMBE|KNOCK/.test(n)) return ROLE.PERC;
  if (/\sFX\s|ZAP|SWEEP|NOISE|\sVOX|VOC|LASER|RISER|IMPACT|GLITCH|SYNTH|STAB|REVERSE|\sREV\s/.test(n)) return ROLE.FX;
  return ROLE.NONE;
}
// the pads a groove plays at first: of the main kinds the one that is most plainly that (a pad called SNARE before a
// RIM), all the toms and percussion, no effects
const MAIN = { [ROLE.KICK]: /KICK/, [ROLE.SNARE]: /SNARE/, [ROLE.CLAP]: /CLAP/, [ROLE.HAT]: /HAT/, [ROLE.OPEN]: /OPEN/, [ROLE.CYMBAL]: /CRASH|CYM/ };
export function laneDefaults(pads) {                   // pads: [{ name, role }] x 16 -> a lane (0/1) each
  const lane = pads.map((p) => (p.name && (p.role === ROLE.TOM || p.role === ROLE.PERC) ? 1 : 0));
  for (const r of Object.keys(MAIN).map(Number)) {
    const c = pads.map((p, i) => (p.name && p.role === r ? i : -1)).filter((i) => i >= 0);
    if (!c.length) continue;
    const best = c.find((i) => MAIN[r].test(pads[i].name.toUpperCase())) ?? c[0];
    lane[best] = 1;
  }
  return lane;
}
const PDEF = () => ({ src: null, pitch: 0, decay: 0, tone: 0, level: 0.8, lane: 1 });   // src: null (the kit's own pad) or { kit, pad }
export const drumsDefault = (kitId) => ({ kit: { id: kitId }, parts: Array.from({ length: 16 }, PDEF), sel: 0, tab: 'pads',
  gv: { style: 0, dens: [0.6, 0.6, 0.5, 0.2], swing: 0, vary: 0.25 }, lanesSet: false });
const refKey = (r) => (r && r.lib ? 'L' + r.lib : 'B' + (r ? r.id : -1));
const baseName = (f) => String(f || '').split('/').pop().replace(/\.\w+$/, '');

// ctx: { eng, st, save, note, $, surface, lib(), libSounds(), libPacks(), builtins (eng.sounds()), running() }
export function createDrums(ctx) {
  const { eng, $ } = ctx;
  let D = ctx.st.drums;
  const BUILT = ctx.builtins.filter((s) => s.kit);

  // ---- the kits there are, and their pads ----------------------------------------------------------------------
  let cache = null;
  function kits() {
    if (cache) return cache;
    const out = BUILT.map((s) => ({ ref: { id: s.id }, name: s.name, pack: 'ATELIER', pads: eng.kitPads(s.id).map((p) => ({ name: p.name, role: roleOf(p.name) })) }));
    for (const s of ctx.libSounds().filter((x) => x.kind === 'kit').sort((a, b) => a.pack.localeCompare(b.pack) || a.name.localeCompare(b.name))) {
      const pads = Array.from({ length: 16 }, () => ({ name: '', role: ROLE.NONE })), files = Array.from({ length: 16 }, () => []);
      for (const z of s.zones) if (z.pad >= 0 && z.pad < 16) {
        files[z.pad].push(z.f);
        if (!pads[z.pad].name) pads[z.pad] = { name: z.name || 'PAD ' + (z.pad + 1), role: roleOf(`${z.name} ${baseName(z.f)}`) };
      }
      pads.forEach((pd, i) => { pd.sig = files[i].sort().join('|'); });   // (a NOISE 2 x 2 kit: one drum on four pads)
      out.push({ ref: { lib: s.id }, name: s.name, pack: s.pack, pads });
    }
    return (cache = out);
  }
  const kitOf = (ref) => kits().find((k) => refKey(k.ref) === refKey(ref)) || null;
  function srcOf(p) { const P = D.parts[p]; return P.src || { kit: D.kit, pad: p }; }
  function info(p) {                                   // what pad p plays now: { name, role, kit, kitName, pad }
    const s = srcOf(p), k = kitOf(s.kit), pd = k ? k.pads[s.pad] : null;
    return { name: pd ? pd.name : '', role: pd ? pd.role : ROLE.NONE, kit: s.kit, kitName: k ? k.name : '…', pad: s.pad, own: !D.parts[p].src };
  }
  function allParts() {                                // every drum of every kit: [{ kit, pad, name, role, kitName, pack, twin }]
    const out = [];
    for (const k of kits()) {
      const seen = new Set(), mine = [];
      k.pads.forEach((pd, i) => { const sg = pd.sig || i; if (pd.name && !seen.has(sg)) { seen.add(sg); mine.push({ kit: k.ref, pad: i, name: pd.name, role: pd.role, kitName: k.name, pack: k.pack }); } });
      for (const x of mine) x.twin = mine.some((y) => y !== x && y.name === x.name);   // (two drums of one name: their pads tell them apart)
      out.push(...mine);
    }
    return out;
  }
  function canonPad(ref, pad) {                        // the first pad of a kit that plays the same drum as this one
    const k = kitOf(ref), sg = k && k.pads[pad] ? k.pads[pad].sig : '';
    return sg ? k.pads.findIndex((x) => x.sig === sg) : pad;
  }

  // ---- into the engine -------------------------------------------------------------------------------------------
  let chain = Promise.resolve();
  function kitId(ref) {                                // a kit's sound id, loaded first if it is one of your own
    if (!ref) return Promise.reject(new Error('no kit'));
    if (ref.id != null) return Promise.resolve(ref.id);
    const have = eng.soundIdOf(ref.lib);
    if (have >= 0) return Promise.resolve(have);
    const p = chain.then(async () => {
      const id = eng.soundIdOf(ref.lib);
      if (id >= 0) return id;
      const lib = ctx.lib();
      if (!lib || !ctx.libSounds().some((x) => x.id === ref.lib)) throw new Error('that kit is no longer in your sounds');
      return eng.putSound(await lib.prepare(ref.lib));
    });
    chain = p.catch(() => {});
    return p;
  }
  const A = (p) => DT | (p << 2);
  async function applyPart(p) {
    const P = D.parts[p], s = srcOf(p), id = await kitId(s.kit), r = info(p).role;
    eng.set(S.PART_SOUND, A(p), id); eng.set(S.PART_PAD, A(p), s.pad);
    eng.set(S.PART_PITCH, A(p), P.pitch); eng.set(S.PART_DECAY, A(p), P.decay); eng.set(S.PART_TONE, A(p), P.tone);
    eng.set(S.PART_LEVEL, A(p), P.level); eng.set(S.PART_ROLE, A(p), r);
  }
  const lanes = () => D.parts.reduce((m, P, p) => m | (P.lane && info(p).name ? 1 << p : 0), 0);
  function applyGroove() {
    const g = D.gv;
    eng.set(S.GV_TRACK, 0, DT); eng.set(S.GV_STYLE, 0, g.style);
    g.dens.forEach((v, i) => eng.set(S.GV_DENS, i, v));
    eng.set(S.GV_SWING, 0, g.swing); eng.set(S.GV_VARY, 0, g.vary); eng.set(S.GV_LANES, 0, lanes());
  }
  let ready = false;
  async function applyAll() {                          // everything, from the kept settings (at the start)
    eng.set(S.PARTS_ON, DT, 1);
    applyGroove();
    try {
      const id = await kitId(D.kit);
      eng.set(S.SOUND, DT, id);
    } catch (e) {
      ctx.note(`The drum kit could not load (${e.message || e}): GLOW 808 instead.`);
      D.kit = { id: BUILT[0].id }; D.parts = Array.from({ length: 16 }, PDEF); ctx.save();
      eng.set(S.SOUND, DT, D.kit.id);
    }
    for (let p = 0; p < 16; p++) {
      try { await applyPart(p); } catch (e) { D.parts[p].src = null; await applyPart(p).catch(() => {}); }
    }
    if (!D.lanesSet) setLaneDefaults();
    applyGroove(); ready = true; render();
  }
  function setLaneDefaults() {
    const l = laneDefaults(D.parts.map((_, p) => info(p)));
    D.parts.forEach((P, p) => { P.lane = l[p]; });
    D.lanesSet = true; ctx.save();
  }

  // ---- the kit ---------------------------------------------------------------------------------------------------
  let kitLoading = 0;
  async function setKit(ref) {
    const my = ++kitLoading, k = kitOf(ref);
    showKit(k ? k.name : '…', 'LOADING…');
    try {
      const id = await kitId(ref);
      if (my !== kitLoading) return;
      D.kit = ref; D.parts = Array.from({ length: 16 }, PDEF);
      ctx.surface.releaseAll();
      eng.set(S.SOUND, DT, id); eng.post(PE.TRACK_OFF, DT, 0);
      for (let p = 0; p < 16; p++) await applyPart(p);
      setLaneDefaults(); applyGroove(); ctx.save(); render();
    } catch (e) {
      if (my !== kitLoading) return;
      ctx.note(`${k ? k.name : 'That kit'} could not load: ${e.message || e}`); render();
    }
  }
  function stepKit(d) {
    const K = kits(), i = K.findIndex((k) => refKey(k.ref) === refKey(D.kit));
    if (K.length) setKit(K[(i + d + K.length) % K.length].ref);
  }
  function showKit(name, sub) {
    $('soundName').textContent = name; $('soundCat').textContent = sub;
    $('soundSwatch').style.background = `linear-gradient(90deg, ${ROLE_COL[ROLE.KICK]}, ${ROLE_COL[ROLE.HAT]})`;
  }

  // ---- a pad's part: swap, pick, its knobs ------------------------------------------------------------------------
  async function setPart(p, src, play = true) {
    const before = D.parts[p].src;
    D.parts[p].src = src && refKey(src.kit) === refKey(D.kit) && src.pad === p ? null : src;
    try { await applyPart(p); } catch (e) { D.parts[p].src = before; ctx.note(`That part could not load: ${e.message || e}`); await applyPart(p).catch(() => {}); }
    eng.set(S.GV_LANES, 0, lanes()); ctx.save(); render();
    if (play) hit(p);
  }
  function swap(p, d) {                                // ◀ ▶: the next part of its kind, through every kit
    const me = info(p), L = allParts().filter((x) => !me.name || x.role === me.role);   // (an empty pad: any part)
    if (!L.length) return;
    const cp = canonPad(me.kit, me.pad), i = L.findIndex((x) => refKey(x.kit) === refKey(me.kit) && x.pad === cp);
    const n = L[(i + d + L.length) % L.length];
    setPart(p, { kit: n.kit, pad: n.pad });
  }
  function hit(p) { if (!ctx.running()) return; eng.post(PE.KEY, p, 100); eng.post(PE.KEY, p, 0); }
  function select(p) { if (D.sel === p) return; D.sel = p; ctx.save(); renderPart(); }

  // ---- the screen ------------------------------------------------------------------------------------------------
  function cells() {
    return { n: 4, note: (c, r) => 36 + c + 4 * r,
      fill: (c, r) => { const i = info(c + 4 * r); return i.name ? ROLE_COL[i.role] : '#1a1b24'; },
      label: (c, r) => info(c + 4 * r).name,
      ring: (c, r) => (c + 4 * r === D.sel ? '#ffffff' : null) };
  }
  function glow(s) {                                   // the pads that sound now
    const m = new Map();
    for (const v of s.voices) if (v.track === DT) { const p = (v.note - 36) & 15; m.set(`${p & 3},${p >> 2}`, Math.max(m.get(`${p & 3},${p >> 2}`) || 0, Math.min(1, 0.4 + v.amp * 2.5))); }
    return m;
  }
  // a vertical bar: unipolar (from the bottom) or bipolar (from the middle); a double tap puts it back
  function vbar(parent, o) {
    const d = document.createElement('div'); d.className = 'macro' + (o.bipolar ? ' bi' : '') + (o.cls ? ' ' + o.cls : '');
    d.innerHTML = '<div class="name"></div><div class="bar"><div class="fill"></div><div class="mid"></div></div><div class="val"></div>';
    d.querySelector('.name').textContent = o.name;
    const bar = d.querySelector('.bar'), fill = d.querySelector('.fill'), val = d.querySelector('.val');
    if (!o.bipolar) d.querySelector('.mid').remove();
    const show = () => {
      const v = o.get(), x = (v - o.min) / (o.max - o.min);
      if (o.bipolar) { const lo = Math.min(x, 0.5), hi = Math.max(x, 0.5); fill.style.bottom = (lo * 100).toFixed(1) + '%'; fill.style.height = ((hi - lo) * 100).toFixed(1) + '%'; }
      else { fill.style.bottom = '0'; fill.style.height = (x * 100).toFixed(1) + '%'; }
      fill.style.background = o.col || '#7199ff'; val.textContent = o.fmt(v);
    };
    let last = 0;
    const setFrom = (e) => {                           // (the middle of a bipolar one, the bottom of the others: easy to find)
      const r = bar.getBoundingClientRect(); let x = Math.max(0, Math.min(1, (r.bottom - e.clientY) / r.height));
      if (o.bipolar && Math.abs(x - 0.5) < 0.025) x = 0.5; else if (!o.bipolar && x < 0.02) x = 0;
      o.set(o.min + x * (o.max - o.min)); show();
    };
    bar.addEventListener('pointerdown', (e) => { bar.setPointerCapture(e.pointerId); const t = performance.now();
      if (t - last < 300) { o.set(o.def); show(); last = 0; return; }
      last = t; setFrom(e); });
    bar.addEventListener('pointermove', (e) => { if (bar.hasPointerCapture(e.pointerId)) setFrom(e); });
    parent.appendChild(d);
    return { show, el: d };
  }
  const knobs = [];
  (function buildPart() {
    const box = $('pKnobs');
    const P = () => D.parts[D.sel];
    const put = (what, k) => (v) => { P()[k] = v; eng.set(what, A(D.sel), v); ctx.save(); };
    knobs.push(vbar(box, { name: 'PITCH', min: -12, max: 12, def: 0, bipolar: true, col: '#7199ff', get: () => P().pitch, set: put(S.PART_PITCH, 'pitch'),
      fmt: (v) => (Math.abs(v) < 0.05 ? '0' : (v > 0 ? '+' : '−') + Math.abs(v).toFixed(Math.abs(v) < 10 ? 1 : 0)) + ' st' }));
    knobs.push(vbar(box, { name: 'DECAY', min: -1, max: 1, def: 0, bipolar: true, col: '#ffc93c', get: () => P().decay, set: put(S.PART_DECAY, 'decay'),
      fmt: (v) => (Math.abs(v) < 0.01 ? 'AS MADE' : v < 0 ? 'SHORT ' + Math.round(-v * 100) : 'LONG ' + Math.round(v * 100)) }));
    knobs.push(vbar(box, { name: 'TONE', min: -1, max: 1, def: 0, bipolar: true, col: '#6fe6ff', get: () => P().tone, set: put(S.PART_TONE, 'tone'),
      fmt: (v) => (Math.abs(v) < 0.02 ? 'OPEN' : (v < 0 ? 'DARK ' : 'THIN ') + Math.round(Math.abs(v) * 100)) }));
    knobs.push(vbar(box, { name: 'LEVEL', min: 0, max: 1, def: 0.8, col: '#e8eaf2', get: () => P().level, set: put(S.PART_LEVEL, 'level'),
      fmt: (v) => (v < 0.01 ? 'OFF' : (v >= 0.8 ? '+' : '') + (20 * Math.log10(v * v * 1.5625)).toFixed(1) + ' dB') }));
    $('pPrev').onclick = () => swap(D.sel, -1);
    $('pNext').onclick = () => swap(D.sel, 1);
    $('pBrowse').onclick = () => openParts();
    $('pLane').onclick = () => { const P0 = P(); P0.lane ^= 1; eng.set(S.GV_LANES, 0, lanes()); ctx.save(); renderPart(); renderLanes(); };
    $('pReset').onclick = () => { const P0 = P(); Object.assign(P0, { pitch: 0, decay: 0, tone: 0, level: 0.8 }); setPart(D.sel, null); };
  })();
  function renderPart() {
    const i = info(D.sel), P = D.parts[D.sel];
    $('pSwatch').style.background = i.name ? ROLE_COL[i.role] : '#1a1b24';
    $('pName').textContent = i.name || 'EMPTY PAD';
    $('pFrom').textContent = `${i.name ? ROLE_NAME[i.role] + ' · ' : ''}${i.own ? i.kitName : 'FROM ' + i.kitName} · PAD ${D.sel + 1}`;
    knobs.forEach((k) => k.show());
    $('pLane').classList.toggle('on', !!P.lane && !!i.name);
    $('pLane').textContent = P.lane && i.name ? 'IN THE GROOVE' : 'NOT IN THE GROOVE';
    $('pReset').classList.toggle('hidden', i.own && !P.pitch && !P.decay && !P.tone && P.level === 0.8);
  }

  // ---- the parts browser: every part of every kit, by kind --------------------------------------------------------
  let filt = null;
  function openParts(f) {
    filt = f !== undefined ? f : info(D.sel).role;
    const chips = $('ptypes'); chips.innerHTML = '';
    const all = allParts();
    const kinds = [null, ...[1, 2, 3, 4, 5, 6, 7, 8, 9, 0].filter((r) => all.some((x) => x.role === r))];
    for (const r of kinds) {
      const b = document.createElement('button'); b.textContent = r === null ? 'ALL' : ROLE_NAME[r];
      if (r !== null) b.style.borderColor = ROLE_COL[r];
      b.className = r === filt ? 'sel' : ''; b.onclick = () => openParts(r); chips.appendChild(b);
    }
    const list = $('plist'); list.innerHTML = '';
    const me = info(D.sel), meK = refKey(me.kit) + '/' + canonPad(me.kit, me.pad);
    for (const x of all.filter((y) => filt === null || y.role === filt)) {
      const b = document.createElement('button'), k = refKey(x.kit) + '/' + x.pad;
      b.className = 'item part' + (k === meK ? ' sel' : ''); b.dataset.k = k;
      b.innerHTML = '<div class="sw"></div><div class="t"></div><div class="m"></div>';
      b.querySelector('.sw').style.background = ROLE_COL[x.role];
      b.querySelector('.t').textContent = x.name;
      b.querySelector('.m').textContent = `${x.kitName}${x.pack !== 'ATELIER' ? ' · ' + x.pack : ''}${x.twin ? ' · PAD ' + (x.pad + 1) : ''}`;
      b.onclick = async () => {
        await setPart(D.sel, { kit: x.kit, pad: x.pad });
        const now = info(D.sel), nk = refKey(now.kit) + '/' + canonPad(now.kit, now.pad);
        for (const c of list.children) c.classList.toggle('sel', c.dataset.k === nk);
      };
      list.appendChild(b);
    }
    $('ptitle').textContent = `PAD ${D.sel + 1}: PICK ITS PART`;
    $('parts').classList.remove('hidden');
  }
  $('pclose').onclick = () => $('parts').classList.add('hidden');

  // ---- the groove page ---------------------------------------------------------------------------------------------
  const gbars = [];
  (function buildGroove() {
    const box = $('gvFaders');
    GROUPS.forEach((g, i) => gbars.push(vbar(box, { name: g.name, min: 0, max: 1, def: [0.6, 0.6, 0.5, 0.2][i], col: g.col,
      get: () => D.gv.dens[i], set: (v) => { D.gv.dens[i] = v; eng.set(S.GV_DENS, i, v); ctx.save(); }, fmt: (v) => (v < 0.005 ? 'OFF' : Math.round(v * 100)) })));
    gbars.push(vbar(box, { name: 'SWING', min: 0, max: 1, def: 0, col: '#e8eaf2', cls: 'thin', get: () => D.gv.swing,
      set: (v) => { D.gv.swing = v; eng.set(S.GV_SWING, 0, v); ctx.save(); }, fmt: (v) => Math.round(50 + 25 * v) + '%' }));
    gbars.push(vbar(box, { name: 'VARY', min: 0, max: 1, def: 0.25, col: '#e8eaf2', cls: 'thin', get: () => D.gv.vary,
      set: (v) => { D.gv.vary = v; eng.set(S.GV_VARY, 0, v); ctx.save(); }, fmt: (v) => Math.round(v * 100) }));
    const sb = $('gvStyles');
    eng.grooveStyles().forEach((n, i) => { const b = document.createElement('button'); b.textContent = n; b.dataset.i = i; b.onclick = () => { D.gv.style = i; eng.set(S.GV_STYLE, 0, i); ctx.save(); renderGroove(); }; sb.appendChild(b); });
    const lg = $('gvLanes');
    for (let r = 3; r >= 0; r--) for (let c = 0; c < 4; c++) {
      const p = c + 4 * r, b = document.createElement('button'); b.dataset.p = p; b.className = 'lane';
      b.onclick = () => { D.parts[p].lane ^= 1; eng.set(S.GV_LANES, 0, lanes()); ctx.save(); renderLanes(); if (p === D.sel) renderPart(); };
      lg.appendChild(b);
    }
    const st = $('gvSteps');
    for (let i = 0; i < 16; i++) { const d = document.createElement('i'); if (!(i & 3)) d.className = 'beat'; st.appendChild(d); }
  })();
  function renderLanes() {
    for (const b of $('gvLanes').children) {
      const p = +b.dataset.p, i = info(p), on = D.parts[p].lane && i.name;
      b.textContent = i.name || '';
      b.style.background = on ? ROLE_COL[i.role] : '#12131a';
      b.style.borderColor = i.name ? ROLE_COL[i.role] : '#22242f';
      b.classList.toggle('off', !on);
    }
  }
  function renderGroove() {
    gbars.forEach((b) => b.show());
    for (const b of $('gvStyles').children) b.classList.toggle('sel', +b.dataset.i === D.gv.style);
    $('gvStyleName').textContent = eng.grooveStyles()[D.gv.style] || '';
    renderLanes();
  }
  // PLAY and FILL, under the pads
  let running = false, filling = false, lockT = 0;     // (lockT: the button's own say until the engine has heard it)
  $('gvPlay').onclick = () => { if (!ctx.running()) return; eng.post(PE.GROOVE, running ? 0 : 1, 0); running = !running; lockT = performance.now() + 250; showPlay(); };
  (function fill() {
    const b = $('gvFill');
    b.addEventListener('pointerdown', (e) => { b.setPointerCapture(e.pointerId); eng.post(PE.FILL, 1, 0); filling = true; b.classList.add('on'); });
    const up = () => { if (!filling) return; eng.post(PE.FILL, 0, 0); filling = false; b.classList.remove('on'); };
    b.addEventListener('pointerup', up); b.addEventListener('pointercancel', up);
  })();
  function showPlay() {
    $('gvPlay').classList.toggle('on', running); $('gvPlay').textContent = running ? '■ GROOVE' : '▶ GROOVE';
    document.querySelector('.tab.groove').classList.toggle('on', running);
  }
  let lastStep = -2;
  function onSnap(s) {
    const r = !!s.gv.run;
    if (r !== running && performance.now() > lockT) { running = r; showPlay(); }
    const step = s.gv.run ? s.gv.step & 15 : -1;
    if (step !== lastStep) {
      lastStep = step;
      const dots = $('gvSteps').children;
      for (let i = 0; i < 16; i++) dots[i].classList.toggle('now', i === step);
      $('gvBar').textContent = s.gv.run ? `BAR ${(s.gv.bar & 3) + 1}` : '';
    }
  }

  // after your sounds changed: a kit that went away gives its pads back (to GLOW 808 if it was the kit itself)
  async function prune() {
    cache = null;
    if (!kitOf(D.kit)) { await setKit({ id: BUILT[0].id }); return; }
    for (let p = 0; p < 16; p++) if (D.parts[p].src && !kitOf(D.parts[p].src.kit)) { D.parts[p].src = null; await applyPart(p).catch(() => {}); }
    eng.set(S.GV_LANES, 0, lanes()); ctx.save(); render();
  }

  function render() { if (ctx.st.inst === 'drums') { const k = kitOf(D.kit); showKit(k ? k.name : '…', 'KIT · DRUMS'); } renderPart(); renderGroove(); ctx.surface.layout(); }
  return {
    cells, glow, onSnap, applyAll, render, select, stepKit, setKit, kits, openParts,
    touched(cell) { if (cell) select(cell.c + 4 * cell.r); },
    libChanged() { cache = null; return ready ? prune() : Promise.resolve(); },
    get ready() { return ready; },
  };
}
