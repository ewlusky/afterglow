// The wiring table's rules, with nothing of a screen in them: what stands on the table, what a fiber between two things
// means, and what a song keeps of it. rules.test.js holds them to the owner's own sentences and to what the engine carries.
// Whoever draws the table asks `verdict` what a fiber would mean and `connect` to make it; `fibers`, `sounding` and `flow`
// say what there is to draw.
//
// A fiber stays between the two things it was pulled between, and there are no ports: what it means is read from what the
// two things are and what they already hang on. So the table keeps only things, rows of effects and fibers, and `read`
// says who plays what through which row. That is what an Atelier song keeps already: four players with up to two sounds
// each, a row of up to four effects for each player, one row for everything, and what moves which knob.
// Run: node parked/wiring-table/rules.test.js
// SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky).
(function (root) {
  const WT = root.WT = root.WT || {};

  const MAX_ROW = 4;      // EffectChains.long
  const MAX_SOUNDS = 2;   // a player's two places
  const RANK = { ctl: 0, snd: 1, fx: 2, out: 3 };

  /// An empty table: only Out stands on it. `things` by their ids, `order` as they came, `rows` of effects from left to
  /// right, `links` as they were made: { id, a, b, kind }, "joins" (a fiber that holds two things together), "steers" (an
  /// instrument moves knobs of b) or "gives" (a moves knobs of b with what it gives).
  function create() {
    const s = { things: {}, order: [], rows: [], links: [], n: 1 };
    s.things.out = { id: "out", kind: "out", type: "out", name: "Out" };
    s.order.push("out");
    return s;
  }

  /// A thing onto the table. An effect is always in a row, also when it stands alone.
  function add(s, def, id) {
    id = id || def.kind + s.n++;
    // (the second of a type is "Chorus 2"; a name that was put away is free again)
    const taken = s.order.map(i => s.things[i].name);
    let name = def.name;
    for (let k = 2; taken.includes(name); k++) name = def.name + " " + k;
    s.things[id] = { id, kind: def.kind, type: def.type, name };
    if (def.gives && def.gives.length) s.things[id].gives = def.gives.slice();
    if (def.family) s.things[id].family = def.family;
    s.order.push(id);
    if (def.kind === "fx") s.rows.push({ id: "row" + s.n++, fx: [id] });
    return id;
  }

  const rowOf = (s, fx) => s.rows.find(r => r.fx.includes(fx)) || null;
  const row = (s, id) => s.rows.find(r => r.id === id) || null;
  /// The two ends of a fiber: the instrument before the sound before the effect before Out.
  function ends(s, l) {
    const A = s.things[l.a], B = s.things[l.b];
    return RANK[A.kind] <= RANK[B.kind] ? [A, B] : [B, A];
  }
  const holds = s => s.links.filter(l => l.kind === "joins");
  /// A row that no fiber holds: it can be taken anywhere.
  const loose = (s, r) => !holds(s).some(l => r.fx.includes(l.a) || r.fx.includes(l.b));

  /// What the table means. `plays`: { ctl, snd, link } in the order of an instrument's two places; `rowFor`: an
  /// instrument's row; `owner`: whose a row is (an instrument, "out", or nobody's yet: not there); `why`: what each fiber
  /// that holds does ("plays", "through", "everything"; one that waits is not there).
  ///
  /// The oldest fiber speaks first, and it goes round until nothing new is learned: an instrument plays the sounds it is
  /// linked to, and those linked to its row; a row is the instrument's that is linked to it, or the first one's that plays
  /// a sound it hangs on. No instrument has a third sound or a second row: what would be one waits.
  function read(s) {
    const plays = [], rowFor = {}, owner = {}, why = {}, all = holds(s);
    const count = c => plays.filter(p => p.ctl === c).length, has = (c, x) => plays.some(p => p.ctl === c && p.snd === x);
    for (const l of all) {
      const [x, y] = ends(s, l);
      if (y.kind !== "out" || x.kind !== "fx") continue;
      const r = rowOf(s, x.id);
      if (owner[r.id] === undefined) { owner[r.id] = "out"; why[l.id] = "everything"; }
    }
    for (let grew = true; grew;) {
      grew = false;
      for (const l of all) {
        if (why[l.id]) continue;
        const [x, y] = ends(s, l), pair = x.kind + "+" + y.kind;
        if (pair === "ctl+snd") {
          if (!has(x.id, y.id) && count(x.id) < MAX_SOUNDS) { plays.push({ ctl: x.id, snd: y.id, link: l.id }); why[l.id] = "plays"; grew = true; }
        } else if (pair === "ctl+fx") {
          const r = rowOf(s, y.id);
          if (owner[r.id] === undefined && !rowFor[x.id]) { owner[r.id] = x.id; rowFor[x.id] = r.id; why[l.id] = "through"; grew = true; }
        } else if (pair === "snd+fx") {
          const r = rowOf(s, y.id), o = owner[r.id];
          if (o === undefined) {
            const p = plays.find(q => q.snd === x.id && !rowFor[q.ctl]);
            if (p) { owner[r.id] = p.ctl; rowFor[p.ctl] = r.id; why[l.id] = "through"; grew = true; }
          } else if (o !== "out" && !has(o, x.id) && count(o) < MAX_SOUNDS) { plays.push({ ctl: o, snd: x.id, link: l.id }); why[l.id] = "plays"; grew = true; }
        }
      }
    }
    return { plays, rowFor, owner, why };
  }

  const soundsOf = (s, ctl, d) => (d || read(s)).plays.filter(p => p.ctl === ctl).map(p => p.snd);
  const playersOf = (s, snd, d) => (d || read(s)).plays.filter(p => p.snd === snd).map(p => p.ctl);
  function rowOn(s, ctl, d) { const id = (d || read(s)).rowFor[ctl]; return id ? row(s, id) : null; }
  function outRow(s) {
    const l = holds(s).find(x => x.a === "out" || x.b === "out");
    return l ? rowOf(s, l.a === "out" ? l.b : l.a) : null;
  }
  /// The fibers between a sound and the effects of a row.
  const between = (s, snd, r) => holds(s).filter(l => (l.a === snd && r.fx.includes(l.b)) || (l.b === snd && r.fx.includes(l.a)));
  /// The sounds nobody plays that hang on a row.
  function waitingOn(s, d, r) {
    const got = [];
    for (const l of holds(s)) {
      const [x, y] = ends(s, l);
      if (x.kind === "snd" && y.kind === "fx" && r.fx.includes(y.id) && !got.includes(x.id) && !d.plays.some(p => p.snd === x.id)) got.push(x.id);
    }
    return got;
  }
  /// What a row that is nobody's hangs on: the first sound nobody plays; or, when whoever plays its sound has a row
  /// already, what its oldest fiber comes from.
  function holder(s, d, r) {
    const l = holds(s).find(z => r.fx.includes(z.a) || r.fx.includes(z.b));
    return waitingOn(s, d, r)[0] || (r.fx.includes(l.a) ? l.b : l.a);
  }
  /// The row that hangs on a sound and is nobody's yet.
  function waitingRow(s, d, snd) {
    for (const l of holds(s)) {
      const [x, y] = ends(s, l);
      if (x.id === snd && y.kind === "fx" && d.owner[rowOf(s, y.id).id] === undefined) return rowOf(s, y.id);
    }
    return null;
  }

  const no = (why, mood) => ({ ok: false, why, mood: mood || "no" });
  const yes = (does, say, more) => Object.assign({ ok: true, does, say, link: null, snap: null, drop: [] }, more || {});
  const FULL = "A row holds four effects. Take one out first.";

  /// Where an effect's kind usually stands in a row (a module's family): what works on the playing first, what makes
  /// room last. A family that is not here stands last.
  const STANDS = ["dynamics", "tone", "dirt", "motion", "echo", "space"];
  const stands = t => { const i = STANDS.indexOf(t.family); return i < 0 ? STANDS.length : i; };

  /// What one thing does to another's knobs, in words. An instrument steers: a sound or an effect, or what another
  /// instrument plays. A module moves with what it gives (Chops its hits); a sound that gives nothing of its own still
  /// has how loud it plays.
  const steersSay = (from, to) => from.name + " steers " + (to.kind === "ctl" ? "what " + to.name + " plays" : to.name);
  const movesSay = (from, to) => from.name + " moves " + to.name + (from.gives ? " with what it gives" : " with how loud it plays");
  const controlSay = (how, from, to) => how === "steers" ? steersSay(from, to) : movesSay(from, to);
  /// One thing moves the knobs of another: an instrument steers, a module gives.
  function control(s, how, from, to) {
    if (s.links.some(l => l.kind === how && l.a === from.id && l.b === to.id)) return no(from.name + " already " + (how === "steers" ? "steers " : "moves ") + (to.kind === "ctl" ? "what " + to.name + " plays" : to.name) + ".", "already");
    return yes(how, controlSay(how, from, to), { from: from.id, to: to.id, link: { a: from.id, b: to.id, kind: how } });
  }
  /// Who of two would move the other: the one the fiber came from, if it can; else the other; null: neither can. A
  /// sound always can (how loud it plays), an effect only with what its module gives.
  const canGive = t => !!t.gives || t.kind === "snd";
  const giver = (A, B) => canGive(A) ? [A, B] : canGive(B) ? [B, A] : null;
  const give = (s, A, B) => { const g = giver(A, B); return g ? control(s, "gives", g[0], g[1]) : null; };

  /// What a fiber from `a` to `b` would mean. Nothing is changed. `hint.side`: "left" or "right", where an effect that
  /// comes to a row should stand (left is earlier); between two effects it is where `a` is, seen from `b`.
  ///
  /// The answer: { ok: false, why, mood } ("already": it is so already), or { ok: true, does, say, link, snap, drop }.
  /// `does`: "plays", "through", "everything", "joins" (an effect comes to a row), "steers", "gives". `link`: the fiber
  /// that stays, or null when the effect only snaps on to a row that is there. `snap`: { from, to, at }, a row that goes
  /// into another. `drop`: fibers that the new one stands for.
  function verdict(s, a, b, hint) {
    hint = hint || {};
    const A = s.things[a], B = s.things[b];
    if (!A || !B || a === b) return no("A fiber needs two things.");
    let x = A, y = B;
    if (RANK[x.kind] > RANK[y.kind]) { x = B; y = A; }
    const d = read(s), name = id => s.things[id].name, names = r => r.fx.map(name).join(", then ");
    const three = (who, with_, by) => no(who.name + " would have three sounds: " + name(with_) + " comes along with " + by + ". Pull one out first.");
    // Where a row that comes by a fiber stands in the row it comes to: at the side it is told (`hint.side`), else where
    // its kind usually stands ("on whatever side you think it's best"), behind those of its own kind.
    const where = (r, into) => {
      let at = hint.side === "left" ? 0 : into.fx.length;
      if (!hint.side) {
        const k = stands(s.things[r.fx[0]]), i = into.fx.findIndex(f => stands(s.things[f]) > k);
        if (i >= 0) at = i;
      }
      return { at, place: at === 0 ? "first" : at === into.fx.length ? "last" : "before " + name(into.fx[at]) };
    };

    switch (x.kind + "+" + y.kind) {
      case "ctl+ctl": {
        // (one instrument as the wheels of another: the one the fiber came from steers what the other plays; pulled
        // back the other way, it turns round)
        if (s.links.some(l => l.kind === "steers" && l.a === a && l.b === b)) return no(A.name + " already steers what " + B.name + " plays.", "already");
        const back = s.links.filter(l => l.kind === "steers" && l.a === b && l.b === a).map(l => l.id), idle = !soundsOf(s, b, d).length;
        return yes("steers", steersSay(A, B) + (idle ? ". " + B.name + " plays nothing yet" : ""), { from: a, to: b, link: { a, b, kind: "steers" }, drop: back, idle });
      }

      case "ctl+snd": {
        const mine = soundsOf(s, x.id, d);
        // (a second fiber between two that are together already: the instrument steers the sound's knobs)
        if (mine.includes(y.id)) return control(s, "steers", x, y);
        if (mine.length >= MAX_SOUNDS) return no(x.name + " already has two sounds. Pull one out first.");
        const others = playersOf(s, y.id, d), wait = waitingRow(s, d, y.id), own = rowOn(s, x.id, d);
        const along = wait && !others.length ? waitingOn(s, d, wait).filter(z => z !== y.id) : [];
        if (mine.length + 1 + along.length > MAX_SOUNDS) return three(x, along[0], y.name);
        const more = { ctl: x.id, snd: y.id, slot: mine.length + 1, link: { a, b } };
        if (wait && own) {
          // (the sound brings a row, and the instrument has one: they become one, the instrument's first)
          if (own.fx.length + wait.fx.length > MAX_ROW) return no("Together they would have more than four effects. Take one out first.");
          more.snap = { from: wait.id, to: own.id, at: own.fx.length };
          more.drop = between(s, y.id, wait).map(l => l.id);
        }
        const theirs = others.map(o => rowOn(s, o, d)).find(r => r && between(s, y.id, r).length);
        return yes("plays", x.name + " plays " + y.name + (mine.length ? ", as its second sound" : "") + (others.length ? " too" : "")
          + (wait && !own ? ", through " + names(wait) : "") + (theirs ? ". " + names(theirs) + (theirs.fx.length > 1 ? " stay " : " stays ") + name(d.owner[theirs.id]) + "'s" : ""), more);
      }

      case "ctl+fx": {
        const r = rowOf(s, y.id), o = d.owner[r.id];
        // (a row that is somebody's, the instrument's own too: a fiber to one of its effects steers that effect)
        if (o !== undefined) return control(s, "steers", x, y);
        const mine = soundsOf(s, x.id, d), along = waitingOn(s, d, r).filter(z => !mine.includes(z)), own = rowOn(s, x.id, d);
        if (mine.length + along.length > MAX_SOUNDS) return three(x, along[along.length - 1], y.name);
        const idle = mine.length + along.length === 0;
        if (own) {
          if (own.fx.length + r.fx.length > MAX_ROW) return no(FULL);
          const w = where(r, own);
          return yes("through", names(r) + (r.fx.length > 1 ? " come to " : " comes to ") + x.name + "'s row, " + w.place, { ctl: x.id, snap: { from: r.id, to: own.id, at: w.at }, idle });
        }
        return yes("through", x.name + " goes through " + names(r) + (idle ? ". It still needs a sound" : ""), { ctl: x.id, link: { a, b }, idle });
      }

      case "ctl+out":
        return no(x.name + " needs a sound to play. Link it to one.");

      case "snd+snd":
        return give(s, A, B) || no(A.name + " gives nothing that could move " + B.name + ".");

      case "snd+fx": {
        const r = rowOf(s, y.id), o = d.owner[r.id], players = playersOf(s, x.id, d);
        if (o === "out") return no(y.name + " works on everything already, " + x.name + " too.", "already");
        if (o !== undefined) {
          // the row is an instrument's: that instrument plays the sound, through it
          const who = s.things[o], mine = soundsOf(s, o, d);
          if (mine.includes(x.id)) return give(s, A, B) || no(x.name + " already goes through " + y.name + ".", "already");
          if (mine.length >= MAX_SOUNDS) return no(who.name + " already has two sounds. Pull one out first.");
          const wait = players.length ? null : waitingRow(s, d, x.id), along = wait ? waitingOn(s, d, wait).filter(z => z !== x.id) : [];
          if (mine.length + 1 + along.length > MAX_SOUNDS) return three(who, along[0], x.name);
          const more = { ctl: o, snd: x.id, slot: mine.length + 1, link: { a, b } };
          if (wait) {
            if (r.fx.length + wait.fx.length > MAX_ROW) return no("Together they would have more than four effects. Take one out first.");
            more.snap = { from: wait.id, to: r.id, at: r.fx.length };
            more.drop = between(s, x.id, wait).map(l => l.id);
          }
          return yes("plays", who.name + " plays " + x.name + (mine.length ? ", as its second sound" : "") + ", through " + names(r), more);
        }
        // the row is nobody's yet
        if (players.length > 1) return no("Two instruments play " + x.name + ". Link " + y.name + " to the one it is for.");
        if (players.length === 1) {
          const who = s.things[players[0]], mine = soundsOf(s, who.id, d), own = rowOn(s, who.id, d), along = waitingOn(s, d, r).filter(z => !mine.includes(z));
          if (mine.length + along.length > MAX_SOUNDS) return three(who, along[along.length - 1], y.name);
          if (own) {
            // ("that effect will just snap on to the one that's already there")
            if (own.fx.length + r.fx.length > MAX_ROW) return no(FULL);
            const w = where(r, own);
            return yes("through", names(r) + (r.fx.length > 1 ? " come to " : " comes to ") + names(own) + ", " + w.place, { ctl: who.id, snap: { from: r.id, to: own.id, at: w.at } });
          }
          return yes("through", x.name + " goes through " + names(r), { ctl: who.id, link: { a, b } });
        }
        const had = waitingRow(s, d, x.id);
        if (had === r) return give(s, A, B) || no(x.name + " already goes through " + y.name + ".", "already");
        if (had) {
          if (!loose(s, r)) return no("Both have effects already. Lift one out to move it.");
          if (had.fx.length + r.fx.length > MAX_ROW) return no(FULL);
          const w = where(r, had);
          return yes("through", names(r) + (r.fx.length > 1 ? " come to " : " comes to ") + names(had) + ", " + w.place, { snap: { from: r.id, to: had.id, at: w.at }, idle: true });
        }
        if (waitingOn(s, d, r).length >= MAX_SOUNDS) return no("Two sounds hang on that row already.");
        return yes("through", x.name + " goes through " + names(r) + ". Nobody plays it yet", { link: { a, b }, idle: true });
      }

      case "snd+out":
        return playersOf(s, x.id, d).length
          ? no(x.name + " already reaches Out.", "already")
          : no(x.name + " needs someone to play it. Link an instrument to it.");

      case "fx+fx": {
        // (the one that no fiber holds comes to the other; of two that none holds, the one the fiber came from)
        const ra = rowOf(s, a), rb = rowOf(s, b);
        if (ra === rb) return give(s, A, B) || no("They already stand in one row.", "already");
        const la = loose(s, ra), lb = loose(s, rb);
        if (!la && !lb) return give(s, A, B) || no("Both stand in rows that are linked already. Lift one out to move it.");
        const swap = !la && lb, go = swap ? B : A, stay = swap ? A : B, from = swap ? rb : ra, to = swap ? ra : rb;
        if (from.fx.length + to.fx.length > MAX_ROW) return no(FULL);
        const idle = d.owner[to.id] === undefined;
        if (!hint.side) {
          // (nobody said on which side it stood: it goes where its kind usually stands)
          const at = where(from, to).at, side = at <= to.fx.indexOf(stay.id) ? "left" : "right";
          return yes("joins", go.name + " comes " + (side === "left" ? "before " : "after ") + stay.name + ", where its kind usually stands", { snap: { from: from.id, to: to.id, at }, side, idle });
        }
        const side = (hint.side === "left") !== swap ? "left" : "right";
        return yes("joins", go.name + " stands " + side + " of " + stay.name + ", so it comes " + (side === "left" ? "before" : "after") + " it",
          { snap: { from: from.id, to: to.id, at: to.fx.indexOf(stay.id) + (side === "left" ? 0 : 1) }, side, idle });
      }

      case "fx+out": {
        const r = rowOf(s, x.id), o = d.owner[r.id], out = outRow(s);
        if (o === "out") return no(x.name + " already works on everything.", "already");
        if (o !== undefined) return no(x.name + " already reaches Out, with what " + name(o) + " plays. Lift it out of its row to put it on everything.", "already");
        if (!loose(s, r)) return no(names(r) + (r.fx.length > 1 ? " hang" : " hangs") + " on " + name(holder(s, d, r)) + ". Pull that fiber out first.");
        const say = names(r) + (r.fx.length > 1 ? " work" : " works") + " on everything, just before Out";
        if (!out) return yes("everything", say, { link: { a, b } });
        if (out.fx.length + r.fx.length > MAX_ROW) return no(FULL);
        return yes("everything", say, { snap: { from: r.id, to: out.id, at: where(r, out).at } });
      }
    }
    return no("That does nothing.");
  }

  /// Make the link. What comes back is the verdict, with `fiber`: the id of the fiber that stays (null: none does).
  function connect(s, a, b, hint) {
    const v = verdict(s, a, b, hint);
    if (!v.ok) return v;
    if (v.snap) {
      const from = row(s, v.snap.from), to = row(s, v.snap.to);
      to.fx.splice(Math.max(0, Math.min(v.snap.at, to.fx.length)), 0, ...from.fx);
      s.rows.splice(s.rows.indexOf(from), 1);
    }
    s.links = s.links.filter(l => !v.drop.includes(l.id));
    v.fiber = null;
    if (v.link) {
      v.fiber = "link" + s.n++;
      s.links.push({ id: v.fiber, a: v.link.a, b: v.link.b, kind: v.link.kind || "joins" });
    }
    return v;
  }

  /// An effect leaves its row and stands alone. The fibers that held the row stay with the row (with its neighbour);
  /// those that move the effect's knobs go with the effect. A row of one: the fibers that held it are gone.
  function takeOut(s, fx) {
    const from = rowOf(s, fx);
    if (!from) return null;
    if (from.fx.length < 2) {
      s.links = s.links.filter(l => !(l.kind === "joins" && (l.a === fx || l.b === fx)));
      return from;
    }
    const i = from.fx.indexOf(fx);
    from.fx.splice(i, 1);
    const next = from.fx[Math.min(i, from.fx.length - 1)];
    for (const l of s.links) if (l.kind === "joins") { if (l.a === fx) l.a = next; if (l.b === fx) l.b = next; }
    const alone = { id: "row" + s.n++, fx: [fx] };
    s.rows.push(alone);
    return alone;
  }

  /// A finger set an effect down in a row (or moved it along its own): false when the row is full.
  function insert(s, fx, rowId, at) {
    const to = row(s, rowId), from = rowOf(s, fx);
    if (!to || !from) return false;
    if (from === to) {
      const was = to.fx.indexOf(fx);
      to.fx.splice(was, 1);
      to.fx.splice(Math.max(0, Math.min(at > was ? at - 1 : at, to.fx.length)), 0, fx);
      return true;
    }
    if (to.fx.length >= MAX_ROW) return false;
    const alone = takeOut(s, fx);
    s.rows.splice(s.rows.indexOf(alone), 1);
    to.fx.splice(Math.max(0, Math.min(at, to.fx.length)), 0, fx);
    return true;
  }

  /// A fiber is pulled out. Nothing else goes: a row stays together, and what hung on the fiber waits.
  function cut(s, id) {
    const i = s.links.findIndex(l => l.id === id);
    return i < 0 ? null : s.links.splice(i, 1)[0];
  }

  /// A thing is put away, with its fibers. The row of an effect stays, and keeps the fibers that held it.
  function remove(s, id) {
    if (id === "out" || !s.things[id]) return;
    if (s.things[id].kind === "fx") {
      const alone = takeOut(s, id);
      s.rows.splice(s.rows.indexOf(alone), 1);
    }
    s.links = s.links.filter(l => l.a !== id && l.b !== id);
    delete s.things[id];
    s.order = s.order.filter(i => i !== id);
  }

  /// Every fiber there is to draw: { id, kind, a, b }, and light runs from a to b. `kind`: "plays" (with `ctl` and `slot`),
  /// "through", "everything", "waits" (it holds, and nobody plays there yet), "steers", "gives".
  function fibers(s) {
    const d = read(s);
    return s.links.map(l => {
      if (l.kind !== "joins") return { id: l.id, kind: l.kind, a: l.a, b: l.b };
      const [x, y] = ends(s, l), f = { id: l.id, kind: d.why[l.id] || "waits", a: x.id, b: y.id };
      if (f.kind === "plays") {
        const p = d.plays.find(q => q.link === l.id);
        // (out of the instrument's row, into the sound)
        if (x.kind === "snd") { f.a = y.id; f.b = x.id; }
        f.ctl = p.ctl;
        f.slot = soundsOf(s, p.ctl, d).indexOf(p.snd) + 1;
      }
      return f;
    });
  }

  /// What is heard or works on something heard: an instrument with a sound, its sounds, its row, and then Out with its row.
  function sounding(s) {
    const d = read(s), lit = new Set();
    for (const p of d.plays) {
      lit.add(p.ctl);
      lit.add(p.snd);
      if (d.rowFor[p.ctl]) row(s, d.rowFor[p.ctl]).fx.forEach(f => lit.add(f));
    }
    if (lit.size) {
      lit.add("out");
      const o = outRow(s);
      if (o) o.fx.forEach(f => lit.add(f));
    }
    return lit;
  }

  /// The way of a note from an instrument, fiber by fiber: [{ link, from, to }], nearest first. (What it plays reaches
  /// Out by itself, with no fiber.)
  function flow(s, ctl) {
    const d = read(s), steps = [], seen = new Set([ctl]);
    const node = id => s.things[id].kind === "fx" ? rowOf(s, id).id : id;
    const mine = l => d.why[l.id] === "plays" ? d.plays.some(p => p.link === l.id && p.ctl === ctl) : d.why[l.id] === "through" && d.owner[rowOf(s, ends(s, l)[1].id).id] === ctl;
    for (let edge = [ctl]; edge.length;) {
      const next = [];
      for (const l of holds(s)) {
        if (!mine(l)) continue;
        for (const [from, to] of [[l.a, l.b], [l.b, l.a]]) {
          if (!edge.includes(node(from)) || seen.has(node(to))) continue;
          seen.add(node(to));
          next.push(node(to));
          steps.push({ link: l.id, from, to });
        }
      }
      edge = next;
    }
    return steps;
  }

  /// The other thing a fiber between these two can mean, if there is one: plays or steers, goes through or moves.
  function other(s, id) {
    const l = s.links.find(z => z.id === id);
    if (!l) return null;
    const [x, y] = ends(s, l);
    if (l.kind === "joins") {
      if (x.kind === "ctl") return { does: "steers", from: x.id, to: y.id, say: steersSay(x, y) };
      if (x.kind === "snd" && y.kind === "fx") {
        const [from, to] = giver(s.things[l.a], s.things[l.b]);
        return { does: "gives", from: from.id, to: to.id, say: movesSay(from, to) };
      }
      return null;
    }
    if (l.kind !== "steers") return null;
    // (what a plain fiber between them would mean: one that steers changes nothing of that)
    const v = verdict(s, l.a, l.b);
    return v.ok && (v.does === "plays" || v.does === "through") ? { does: v.does, say: v.say } : null;
  }
  /// The fiber means the other thing from now on. What comes back is the id of the fiber there is then (null: the effect
  /// snapped on to a row, and none is needed).
  function alter(s, id) {
    const o = other(s, id);
    if (!o) return null;
    const l = cut(s, id);
    if (o.does === "steers" || o.does === "gives") {
      // (one that says so is there already: that one is it)
      const same = s.links.find(z => z.kind === o.does && z.a === o.from && z.b === o.to);
      if (same) return same.id;
      const made = "link" + s.n++;
      s.links.push({ id: made, a: o.from, b: o.to, kind: o.does });
      return made;
    }
    return connect(s, l.a, l.b).fiber;
  }

  /// What Atelier's song says of the table: the players by their instruments' order, and each row left to right. What
  /// waits on the table (a sound nobody plays, a row that is nobody's) is not in it: the app's song keeps the table
  /// itself beside what it says, and `carry` brings what waited onto a table laid again.
  function toSong(s, seats) {
    const d = read(s), type = id => s.things[id].type, players = [];
    const ctls = s.order.filter(i => s.things[i].kind === "ctl").sort((a, b) => seats.indexOf(type(a)) - seats.indexOf(type(b)));
    for (const c of ctls) {
      const r = rowOn(s, c, d);
      players.push({ instrument: type(c), sounds: soundsOf(s, c, d).map(type), effects: r ? r.fx.map(type) : [] });
    }
    const o = outRow(s), where = id => {
      const t = s.things[id];
      if (t.kind === "ctl") return { player: ctls.indexOf(id) };
      if (t.kind === "snd") {
        const by = playersOf(s, id, d);
        return by.length ? { player: ctls.indexOf(by[0]), sound: t.type } : null;
      }
      const r = rowOf(s, id), whose = d.owner[r.id];
      if (whose === "out") return { everything: r.fx.indexOf(id) };
      return whose === undefined ? null : { player: ctls.indexOf(whose), effect: r.fx.indexOf(id) };
    };
    const moves = [];
    for (const l of s.links) {
      if (l.kind === "joins") continue;
      const from = where(l.a), to = where(l.b);
      if (from && to) moves.push({ from, to });
    }
    return { players, everything: o ? o.fx.map(type) : [], moves };
  }

  /// The table of a song: each player's instrument, its sounds, its row, and the row for everything. Two players with one
  /// sound play the same copy of it, so it stands there once; a player's row hangs on its first sound, or on the
  /// instrument when that sound is another player's too.
  function fromSong(song, defOf) {
    const s = create(), at = [], sound = {}, shared = {};
    const link = (a, b, kind) => s.links.push({ id: "link" + s.n++, a, b, kind: kind || "joins" });
    const rowUp = types => {
      const fx = types.map(t => add(s, defOf(t)));
      for (const f of fx.slice(1)) {
        const from = rowOf(s, f);
        rowOf(s, fx[0]).fx.push(f);
        s.rows.splice(s.rows.indexOf(from), 1);
      }
      return fx;
    };
    for (const p of song.players) for (const t of p.sounds) shared[t] = (shared[t] || 0) + 1;
    for (const p of song.players) {
      const c = add(s, defOf(p.instrument));
      const snds = p.sounds.map(t => sound[t] || (sound[t] = add(s, defOf(t))));
      snds.forEach(x => link(c, x));
      const fx = rowUp(p.effects);
      if (fx.length) link(snds.length && shared[p.sounds[0]] === 1 ? snds[0] : c, fx[0]);
      at.push({ ctl: c, snds, fx });
    }
    const ev = rowUp(song.everything || []);
    if (ev.length) link(ev[ev.length - 1], "out");
    const thing = w => w.everything !== undefined ? ev[w.everything] : w.effect !== undefined ? at[w.player].fx[w.effect] : w.sound !== undefined ? at[w.player].snds.find(x => s.things[x].type === w.sound) : at[w.player].ctl;
    for (const m of song.moves || []) {
      const a = thing(m.from), b = thing(m.to);
      if (a && b) link(a, b, s.things[a].kind === "ctl" ? "steers" : "gives");
    }
    return s;
  }

  /// What waited on another table comes onto this one, which was laid of a song: the sounds nobody played there and the
  /// effects of rows that were nobody's, in their rows as they stood, and the fibers that held and said nothing of the
  /// song, each between the two things it was pulled between. Nothing this table says of its song changes by it: a thing
  /// whose word is here already is the one here, and a fiber that would make somebody play or have something more is left
  /// out. What the other table's song had and this one has not did not wait, and stays away. `also`: sounds and effects
  /// of the other table that count as having waited whatever it says of them now (a hand linked them, and no song ever
  /// had that): they come too, and a fiber between two of them comes with them. `defOf`: what a type is (one that is
  /// another kind of thing now comes as the thing it was). What comes back: the id here of each thing of the other table
  /// that is here.
  function carry(s, old, defOf, also) {
    // (what the song says, with the players as they came: only whether a fiber changes it is asked)
    const says = JSON.stringify(toSong(s, [])), was = read(old), said = new Set(also || []);
    const waited = id => {
      const t = old.things[id];
      if (t.kind !== "snd" && t.kind !== "fx") return false;
      if (said.has(id)) return true;
      return t.kind === "snd" ? !was.plays.some(p => p.snd === id) : was.owner[rowOf(old, id).id] === undefined;
    };
    const here = {}, taken = new Set(), came = new Set();
    const same = id => s.order.find(i => !taken.has(i) && s.things[i].type === old.things[id].type);
    // (what the other song had first: of two things of one word the song's is the song's)
    for (const waits of [false, true]) {
      for (const id of old.order) {
        if (waited(id) !== waits) continue;
        let mine = same(id);
        if (!mine && waits) {
          const t = old.things[id], d = defOf(t.type);
          mine = add(s, d && d.kind === t.kind ? d : { kind: t.kind, type: t.type, name: t.name, gives: t.gives, family: t.family });
          came.add(mine);
        }
        if (mine) {
          here[id] = mine;
          taken.add(mine);
        }
      }
    }
    for (const r of old.rows) {
      const mine = r.fx.map(f => here[f]).filter(f => came.has(f));
      for (let k = 1; k < mine.length; k++) insert(s, mine[k], rowOf(s, mine[0]).id, k);
    }
    for (const l of old.links) {
      const a = here[l.a], b = here[l.b];
      // (a fiber that said something of the other song is this song's to lay, unless neither of its ends is the song's)
      if (l.kind !== "joins" || !a || !b || (was.why[l.id] && !(came.has(a) && came.has(b)))) continue;
      if (s.links.some(z => z.kind === "joins" && ((z.a === a && z.b === b) || (z.a === b && z.b === a)))) continue;
      s.links.push({ id: "link" + s.n++, a, b, kind: "joins" });
      if (JSON.stringify(toSong(s, [])) !== says) s.links.pop();
    }
    return here;
  }

  /// The table in plain sentences: what VoiceOver would read, and what a list would show.
  function inWords(s) {
    const d = read(s), name = id => s.things[id].name, lines = [], lit = sounding(s);
    const list = a => a.length < 2 ? a.join("") : a.slice(0, -1).join(", ") + " and " + a[a.length - 1];
    const then = r => r.fx.map(name).join(", then ");
    const ctls = s.order.filter(i => s.things[i].kind === "ctl");
    for (const c of ctls) {
      const snds = soundsOf(s, c, d).map(name);
      lines.push(snds.length === 0 ? name(c) + " plays nothing yet." : snds.length === 1 ? name(c) + " plays " + snds[0] + "." : name(c) + " plays " + snds[0] + ", and " + snds[1] + " as its second sound.");
    }
    for (const c of ctls) {
      const r = rowOn(s, c, d), snds = soundsOf(s, c, d);
      if (!r) continue;
      if (!snds.length) lines.push(name(c) + " goes through " + then(r) + ", and still needs a sound.");
      else lines.push((snds.some(x => playersOf(s, x, d).length > 1) ? "With " + name(c) + ", " : "") + list(snds.map(name)) + (snds.length > 1 ? " go" : " goes") + " through " + then(r) + ".");
    }
    const o = outRow(s);
    if (o) lines.push("Everything goes through " + then(o) + ", just before Out.");
    for (const l of s.links) if (l.kind !== "joins") lines.push(controlSay(l.kind, s.things[l.a], s.things[l.b]) + ".");
    const idle = s.order.filter(i => i !== "out" && s.things[i].kind !== "ctl" && !lit.has(i)).map(name);
    if (idle.length) lines.push(list(idle) + (idle.length > 1 ? " stand" : " stands") + " on the table and " + (idle.length > 1 ? "do" : "does") + " nothing yet.");
    return lines;
  }

  WT.rules = { MAX_ROW, MAX_SOUNDS, create, add, remove, read, verdict, connect, cut, insert, takeOut, fibers, sounding, flow, rowOn, rowOf, outRow, soundsOf, playersOf, other, alter, toSong, fromSong, carry, inWords };
  if (typeof module !== "undefined") module.exports = WT;
})(typeof window !== "undefined" ? window : globalThis);
