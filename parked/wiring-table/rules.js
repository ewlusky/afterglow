// The wiring table's rules, with nothing of a screen in them: what stands on the table, what a link between two things
// means, and what a song keeps of it. rules.test.js holds them to the owner's own sentences and to what the engine carries.
// Whoever draws the table asks `verdict` what a fiber would mean and `connect` to make it; `fibers` and `sounding` say what
// there is to draw.
//
// The table is another face of what an Atelier song already keeps: four players with up to two sounds each, a row of up to
// four effects for each player, one row for everything, and what moves which knob. Nothing here needs a new kind of song.
// Run: node parked/wiring-table/rules.test.js
// SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky).
(function (root) {
  const WT = root.WT = root.WT || {};

  const MAX_ROW = 4;      // EffectChains.long
  const MAX_SOUNDS = 2;   // a player's two places

  function create() {
    const s = { things: {}, order: [], plays: [], moves: [], rows: [], n: 1 };
    s.things.out = { id: "out", kind: "out", type: "out", name: "Out" };
    s.order.push("out");
    return s;
  }

  /// A thing onto the table. An effect is always in a row, also when it stands alone.
  function add(s, def, id) {
    id = id || def.kind + s.n++;
    const same = s.order.filter(i => s.things[i].type === def.type).length;
    s.things[id] = { id, kind: def.kind, type: def.type, name: same ? def.name + " " + (same + 1) : def.name };
    if (def.gives && def.gives.length) s.things[id].gives = def.gives.slice();
    s.order.push(id);
    if (def.kind === "fx") s.rows.push({ id: "row" + s.n++, fx: [id], on: null });
    return id;
  }

  function soundsOf(s, ctl) { return s.plays.filter(p => p.ctl === ctl).map(p => p.snd); }
  function playersOf(s, snd) { return s.plays.filter(p => p.snd === snd).map(p => p.ctl); }

  /// The sounds and instruments that hang together through "plays": they share one row of effects, as a player's two
  /// sounds do in the engine.
  function voice(s, snd) {
    const snds = new Set([snd]), ctls = new Set();
    for (let grew = true; grew;) {
      grew = false;
      for (const p of s.plays) {
        if (snds.has(p.snd) && !ctls.has(p.ctl)) { ctls.add(p.ctl); grew = true; }
        if (ctls.has(p.ctl) && !snds.has(p.snd)) { snds.add(p.snd); grew = true; }
      }
    }
    return { snds: [...snds], ctls: [...ctls] };
  }
  function rowOn(s, snd) { const v = voice(s, snd); return s.rows.find(r => v.snds.includes(r.on)) || null; }
  function rowOf(s, fx) { return s.rows.find(r => r.fx.includes(fx)) || null; }
  function outRow(s) { return s.rows.find(r => r.on === "out") || null; }

  const no = (why, mood) => ({ ok: false, why, mood: mood || "no" });
  const yes = (does, say, more) => Object.assign({ ok: true, does, say }, more || {});

  /// What a fiber from `a` to `b` would mean. Nothing is changed. `hint.side`: "left" or "right", where an effect that
  /// joins a row should stand (left is earlier).
  function verdict(s, a, b, hint) {
    hint = hint || {};
    const A = s.things[a], B = s.things[b];
    if (!A || !B || a === b) return no("A fiber needs two things.");
    const rank = { ctl: 0, snd: 1, fx: 2, out: 3 };
    let x = A, y = B;
    if (rank[x.kind] > rank[y.kind]) { x = B; y = A; }

    switch (x.kind + "+" + y.kind) {
      case "ctl+ctl":
        return no("Two instruments can't play each other. Link each to a sound.");

      case "ctl+snd": {
        if (s.plays.some(p => p.ctl === x.id && p.snd === y.id)) return no(x.name + " already plays " + y.name + ".", "already");
        if (s.moves.some(m => m.from === x.id && m.to === y.id)) return no(x.name + " already steers " + y.name + ". Tap the fiber to change that.", "already");
        const has = soundsOf(s, x.id);
        if (has.length >= MAX_SOUNDS) return no(x.name + " already has two sounds. Pull one out first.");
        const mine = has.length ? rowOn(s, has[0]) : null, its = rowOn(s, y.id);
        if (mine && its && mine !== its && mine.fx.length + its.fx.length > MAX_ROW) return no("Together they would have more than four effects. Take one out first.");
        return yes("plays", x.name + " plays " + y.name + (has.length ? ", as its second sound" : ""), { ctl: x.id, snd: y.id, slot: has.length + 1 });
      }

      case "ctl+fx": {
        if (s.moves.some(m => m.from === x.id && m.to === y.id)) return no(x.name + " already steers " + y.name + ".", "already");
        const idle = !sounding(s).has(y.id);
        return yes("steers", x.name + " steers " + y.name + (idle ? ". " + y.name + " still needs a sound to work on" : ""), { from: x.id, to: y.id, idle });
      }

      case "ctl+out":
        return no(x.name + " needs a sound to play. Link it to one.");

      case "snd+snd": {
        // (the one the fiber came from gives, if it can; else the other)
        const from = A.gives ? A : B.gives ? B : null, to = from === A ? B : A;
        if (!from) return no(A.name + " gives nothing that could move " + B.name + ".");
        if (s.moves.some(m => m.from === from.id && m.to === to.id)) return no(from.name + " already moves " + to.name + ".", "already");
        return yes("gives", from.name + " moves " + to.name + " with what it gives", { from: from.id, to: to.id });
      }

      case "snd+fx": {
        const to = rowOn(s, x.id);
        return joining(s, y, to, x.id, hint, x.name + " goes through " + y.name);
      }

      case "snd+out":
        return playersOf(s, x.id).length
          ? no(x.name + " already reaches Out.", "already")
          : no(x.name + " needs someone to play it. Link an instrument to it.");

      case "fx+fx": {
        // (the one that hangs on nothing comes to the other; of two alike, the one the fiber came from. `hint.side` is
        // where `a` is, seen from `b`.)
        const ra = rowOf(s, a), rb = rowOf(s, b);
        if (ra === rb) return no("They already stand in one row.", "already");
        const swap = ra.on !== null && rb.on === null, go = swap ? B : A, stay = swap ? A : B;
        const side = (hint.side === "left") !== swap ? "left" : "right";
        return joining(s, go, swap ? ra : rb, null, { beside: stay.id, side }, go.name + " stands " + side + " of " + stay.name + ", so it comes " + (side === "left" ? "before" : "after") + " it");
      }

      case "fx+out": {
        return joining(s, x, outRow(s), "out", hint, x.name + " works on everything, just before Out");
      }
    }
    return no("That does nothing.");
  }

  /// An effect (with its row, while that hangs on nothing) goes into the row `to`, or starts one on `on`.
  function joining(s, fx, to, on, hint, say) {
    const from = rowOf(s, fx.id);
    if (to && from === to) return no(fx.name + " is already there.", "already");
    const whole = from.on === null, coming = whole ? from.fx.slice() : [fx.id];
    if (to && to.fx.length + coming.length > MAX_ROW) return no("A row holds four effects. Take one out first.");
    let at = 0;
    if (to) {
      if (hint.beside) at = to.fx.indexOf(hint.beside) + (hint.side === "left" ? 0 : 1);
      else at = hint.side === "left" ? 0 : to.fx.length;
    }
    return yes("joins", say, { fx: coming, from: from.id, to: to ? to.id : null, on, at });
  }

  /// Make the link. What comes back is the verdict, with `fiber` for what was made where a fiber was.
  function connect(s, a, b, hint) {
    const v = verdict(s, a, b, hint);
    if (!v.ok) return v;
    if (v.does === "plays") {
      const has = soundsOf(s, v.ctl), mine = has.length ? rowOn(s, has[0]) : null, its = rowOn(s, v.snd);
      v.fiber = "play" + s.n++;
      s.plays.push({ id: v.fiber, ctl: v.ctl, snd: v.snd });
      // (two rows on what is one voice now: they become one, the older first)
      if (mine && its && mine !== its) {
        mine.fx = mine.fx.concat(its.fx);
        s.rows.splice(s.rows.indexOf(its), 1);
      }
    } else if (v.does === "steers" || v.does === "gives") {
      v.fiber = "move" + s.n++;
      s.moves.push({ id: v.fiber, from: v.from, to: v.to, how: v.does });
    } else if (v.does === "joins") {
      place(s, v.fx, v.from, v.to, v.on, v.at);
    }
    return v;
  }

  function place(s, fx, fromId, toId, on, at) {
    const from = s.rows.find(r => r.id === fromId);
    let to = toId ? s.rows.find(r => r.id === toId) : null;
    from.fx = from.fx.filter(f => !fx.includes(f));
    if (!to) {
      to = { id: "row" + s.n++, fx: [], on };
      s.rows.push(to);
    }
    to.fx.splice(Math.max(0, Math.min(at, to.fx.length)), 0, ...fx);
    if (!from.fx.length) s.rows.splice(s.rows.indexOf(from), 1);
    return to;
  }

  /// A finger set an effect down in a row (or moved it along its own): false when the row is full.
  function insert(s, fx, rowId, at) {
    const to = s.rows.find(r => r.id === rowId), from = rowOf(s, fx);
    if (!to || !from) return false;
    if (from === to) {
      const was = to.fx.indexOf(fx);
      to.fx.splice(was, 1);
      to.fx.splice(Math.max(0, Math.min(at > was ? at - 1 : at, to.fx.length)), 0, fx);
      return true;
    }
    if (to.fx.length >= MAX_ROW) return false;
    place(s, [fx], from.id, to.id, to.on, at);
    return true;
  }

  /// An effect is lifted out of its row and stands alone.
  function takeOut(s, fx) {
    const from = rowOf(s, fx);
    if (!from) return null;
    if (from.fx.length < 2) {
      from.on = null;
      return from;
    }
    from.fx = from.fx.filter(f => f !== fx);
    const alone = { id: "row" + s.n++, fx: [fx], on: null };
    s.rows.push(alone);
    return alone;
  }

  /// Every fiber there is to draw. `made`: a hand made it and can pull it out; the others follow from what is linked.
  function fibers(s) {
    const all = [];
    for (const p of s.plays) all.push({ id: p.id, kind: "plays", a: p.ctl, b: p.snd, made: true, slot: soundsOf(s, p.ctl).indexOf(p.snd) + 1 });
    for (const m of s.moves) all.push({ id: m.id, kind: m.how, a: m.from, b: m.to, made: true });
    const out = outRow(s), end = out ? out.fx[0] : "out", seen = new Set();
    for (const r of s.rows) {
      if (r.on === null || r.on === "out") continue;
      all.push({ id: "row:" + r.id, kind: "through", a: r.on, b: r.fx[0], made: true, row: r.id });
      for (const other of voice(s, r.on).snds) if (other !== r.on) all.push({ id: "also:" + other + ":" + r.id, kind: "through", a: other, b: r.fx[0], made: false });
    }
    for (const id of s.order) {
      if (s.things[id].kind !== "snd" || seen.has(id)) continue;
      const v = voice(s, id);
      v.snds.forEach(x => seen.add(x));
      if (!v.ctls.length) continue;
      const r = rowOn(s, id);
      if (r) all.push({ id: "trunk:" + r.id, kind: "trunk", a: r.fx[r.fx.length - 1], b: end, made: false });
      else for (const x of v.snds) all.push({ id: "trunk:" + x, kind: "trunk", a: x, b: end, made: false });
    }
    return all;
  }

  /// What is heard or works on something heard: an instrument with a sound, that sound, its effects, and then Out's.
  function sounding(s) {
    const lit = new Set(), seen = new Set();
    for (const id of s.order) {
      if (s.things[id].kind !== "snd" || seen.has(id)) continue;
      const v = voice(s, id);
      v.snds.forEach(x => seen.add(x));
      if (!v.ctls.length) continue;
      v.snds.forEach(x => lit.add(x));
      v.ctls.forEach(x => lit.add(x));
      const r = rowOn(s, id);
      if (r) r.fx.forEach(x => lit.add(x));
    }
    if (lit.size) {
      lit.add("out");
      const r = outRow(s);
      if (r) r.fx.forEach(x => lit.add(x));
    }
    return lit;
  }

  /// A fiber is pulled out. (A row's fiber: the row stays together and hangs on nothing.)
  function cut(s, fiber) {
    const p = s.plays.findIndex(x => x.id === fiber), m = s.moves.findIndex(x => x.id === fiber);
    if (p >= 0) {
      const was = s.plays[p];
      s.plays.splice(p, 1);
      // (a row that hung on the other sound of that player stays with the sound it was linked to)
      return was;
    }
    if (m >= 0) return s.moves.splice(m, 1)[0];
    if (fiber.startsWith("row:")) {
      const r = s.rows.find(x => x.id === fiber.slice(4));
      if (r) r.on = null;
      return r || null;
    }
    return null;
  }

  /// The other thing a fiber between these two can mean, if there is one: plays or steers, goes through or moves.
  function other(s, f) {
    const A = s.things[f.a], B = s.things[f.b];
    if (f.kind === "plays") return { does: "steers", say: A.name + " steers " + B.name };
    if (f.kind === "steers" && B.kind === "snd" && soundsOf(s, f.a).length < MAX_SOUNDS) return { does: "plays", say: A.name + " plays " + B.name };
    if (f.kind === "through" && f.made && A.gives) return { does: "gives", say: A.name + " moves " + B.name + " with what it gives" };
    return null;
  }
  function alter(s, f) {
    const o = other(s, f);
    if (!o) return null;
    cut(s, f.id);
    if (o.does === "plays") {
      const id = "play" + s.n++;
      s.plays.push({ id, ctl: f.a, snd: f.b });
      return id;
    }
    const id = "move" + s.n++;
    s.moves.push({ id, from: f.a, to: f.b, how: o.does });
    return id;
  }

  /// A thing is put away, with all that was linked to it. Its row's other effects stay.
  function remove(s, id) {
    if (id === "out" || !s.things[id]) return;
    s.plays = s.plays.filter(p => p.ctl !== id && p.snd !== id);
    s.moves = s.moves.filter(m => m.from !== id && m.to !== id);
    for (const r of s.rows) {
      r.fx = r.fx.filter(f => f !== id);
      if (r.on === id) r.on = null;
    }
    s.rows = s.rows.filter(r => r.fx.length);
    delete s.things[id];
    s.order = s.order.filter(i => i !== id);
  }

  /// What Atelier's song would keep: the players by their instruments' order, and each row left to right.
  function toSong(s, seats) {
    const type = id => s.things[id].type, players = [];
    const ctls = s.order.filter(i => s.things[i].kind === "ctl").sort((a, b) => seats.indexOf(type(a)) - seats.indexOf(type(b)));
    for (const c of ctls) {
      const snds = soundsOf(s, c), r = snds.length ? rowOn(s, snds[0]) : null;
      players.push({ instrument: type(c), sounds: snds.map(type), effects: r ? r.fx.map(type) : [] });
    }
    const o = outRow(s), where = id => {
      const t = s.things[id];
      if (t.kind === "ctl") return { player: ctls.indexOf(id) };
      const row = t.kind === "fx" ? rowOf(s, id) : null;
      if (row && row.on === "out") return { everything: row.fx.indexOf(id) };
      const snd = t.kind === "snd" ? id : row && row.on, player = snd ? ctls.findIndex(c => voice(s, snd).ctls.includes(c)) : -1;
      return t.kind === "snd" ? { player, sound: type(id) } : { player, effect: row.fx.indexOf(id) };
    };
    return { players, everything: o ? o.fx.map(type) : [], moves: s.moves.map(m => ({ from: where(m.from), to: where(m.to) })) };
  }

  /// The table of a song: each player's instrument, its sounds, its row, and the row for everything.
  function fromSong(song, defOf) {
    const s = create(), at = [];
    song.players.forEach((p, i) => {
      const c = add(s, defOf(p.instrument));
      const snds = p.sounds.map(t => add(s, defOf(t)));
      snds.forEach(x => connect(s, c, x));
      const fx = p.effects.map(t => add(s, defOf(t)));
      fx.forEach(f => snds.length && connect(s, f, snds[0]));
      at.push({ ctl: c, snds, fx });
    });
    const ev = (song.everything || []).map(t => add(s, defOf(t)));
    ev.forEach(f => connect(s, f, "out"));
    const thing = w => w.everything !== undefined ? ev[w.everything] : w.effect !== undefined ? at[w.player].fx[w.effect] : w.sound !== undefined ? at[w.player].snds.find(x => s.things[x].type === w.sound) : at[w.player].ctl;
    for (const m of song.moves || []) {
      const a = thing(m.from), b = thing(m.to);
      if (a && b) connect(s, a, b);
    }
    return s;
  }

  /// The table in plain sentences: what VoiceOver would read, and what a list would show.
  function inWords(s) {
    const name = id => s.things[id].name, lines = [], lit = sounding(s);
    const list = a => a.length < 2 ? a.join("") : a.slice(0, -1).join(", ") + " and " + a[a.length - 1];
    for (const id of s.order) {
      const t = s.things[id];
      if (t.kind !== "ctl") continue;
      const snds = soundsOf(s, id).map(name);
      lines.push(snds.length === 0 ? t.name + " plays nothing yet." : snds.length === 1 ? t.name + " plays " + snds[0] + "." : t.name + " plays " + snds[0] + ", and " + snds[1] + " as its second sound.");
    }
    for (const r of s.rows) {
      if (r.on === null || r.on === "out") continue;
      lines.push(list(voice(s, r.on).snds.map(name)) + (voice(s, r.on).snds.length > 1 ? " go" : " goes") + " through " + r.fx.map(name).join(", then ") + ".");
    }
    const o = outRow(s);
    if (o) lines.push("Everything goes through " + o.fx.map(name).join(", then ") + ", just before Out.");
    for (const m of s.moves) lines.push(name(m.from) + (m.how === "steers" ? " steers " : " moves ") + name(m.to) + (m.how === "gives" ? " with what it gives." : "."));
    const idle = s.order.filter(i => i !== "out" && s.things[i].kind !== "ctl" && !lit.has(i)).map(name);
    if (idle.length) lines.push(list(idle) + (idle.length > 1 ? " stand" : " stands") + " on the table and " + (idle.length > 1 ? "do" : "does") + " nothing yet.");
    return lines;
  }

  WT.rules = { MAX_ROW, MAX_SOUNDS, create, add, remove, verdict, connect, cut, insert, takeOut, fibers, sounding, voice, rowOn, rowOf, outRow, soundsOf, playersOf, other, alter, toSong, fromSong, inWords };
  if (typeof module !== "undefined") module.exports = WT;
})(typeof window !== "undefined" ? window : globalThis);
