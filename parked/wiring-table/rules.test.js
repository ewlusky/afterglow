// The wiring table's rules held to the owner's own sentences (his notes on the wiring, 1 January 2027), and to what the
// engine can carry. The modules are the real ones, read from modules/*/module.json. Run: node parked/wiring-table/rules.test.js
// SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky).
const assert = require("node:assert/strict");
const fs = require("node:fs"), path = require("node:path");
const WT = require("./rules.js");
const R = WT.rules;

// What can stand on the table: the four seats of the stage, and every module. A module gives what its ports send out
// besides its sound (Chops its hits and its kick, Larynx its mouth), and its family says where an effect usually stands.
const INSTRUMENTS = [
  { type: "pad-left", kind: "ctl", name: "Lightpad" },
  { type: "keys", kind: "ctl", name: "LUMI Keys" },
  { type: "pad-right", kind: "ctl", name: "Lightpad 2" },
  { type: "screen", kind: "ctl", name: "Screen" }
];
const SEATS = INSTRUMENTS.map(i => i.type), DEFS = {};
for (const i of INSTRUMENTS) DEFS[i.type] = i;
const modules = path.join(__dirname, "..", "..", "modules");
for (const dir of fs.readdirSync(modules)) {
  const file = path.join(modules, dir, "module.json");
  if (!fs.existsSync(file)) continue;
  const m = JSON.parse(fs.readFileSync(file, "utf8")), type = m.id.split(".").slice(2).join(".");
  DEFS[type] = { type, kind: m.kind === "effect" ? "fx" : "snd", name: m.name, family: m.family, gives: (m.ports || []).filter(p => p.dir === "out" && p.kind !== "sound").map(p => p.name) };
}
const def = type => DEFS[type] || assert.fail("no module is called " + type);

// A song as Atelier keeps one, cut down to what the table shows.
const SONG = {
  players: [
    { instrument: "pad-left", sounds: ["chops"], effects: ["compressor", "room-reverb"] },
    { instrument: "keys", sounds: ["prism"], effects: ["chorus", "model-delay"] },
    { instrument: "pad-right", sounds: ["knell", "tine"], effects: [] },
    { instrument: "screen", sounds: ["larynx"], effects: [] }
  ],
  everything: ["eq"],
  moves: [{ from: { player: 2 }, to: { player: 1, effect: 1 } }]
};

let passed = 0;
function test(says, run) {
  try { run(); passed++; }
  catch (e) { console.error("FAILED: " + says + "\n  " + e.message); process.exitCode = 1; }
}
function table() {
  const s = R.create();
  const t = { s, pad: R.add(s, def("pad-left")), keys: R.add(s, def("keys")), pad2: R.add(s, def("pad-right")), screen: R.add(s, def("screen")) };
  for (const m of ["prism", "knell", "tine", "chops", "larynx", "model-delay", "chorus", "filter", "eq", "compressor", "room-reverb"]) t[m] = R.add(s, def(m));
  return t;
}
const song = t => R.toSong(t.s, SEATS);

const players = t => song(t).players;
const fiber = (t, id) => R.fibers(t.s).find(f => f.id === id);
const waits = t => R.fibers(t.s).filter(f => f.kind === "waits");

test("\"If you connect an instrument/synth to a midi interface, or vice versa? That interface now plays that synth.\"", () => {
  const t = table();
  assert.equal(R.connect(t.s, t.pad, t.prism).does, "plays");
  assert.equal(R.connect(t.s, t.knell, t.keys).does, "plays");   // vice versa
  assert.deepEqual(players(t)[0].sounds, ["prism"]);
  assert.deepEqual(players(t)[1].sounds, ["knell"]);
});

test("\"We don't even need separate ports, it's all by context and anything that doesn't work doesn't connect.\"", () => {
  const t = table();
  for (const [a, b] of [[t.pad, "out"], [t.prism, "out"], [t.pad, t.pad], [t.chorus, t.chorus]]) {
    const v = R.connect(t.s, a, b);
    assert.equal(v.ok, false);
    assert.ok(v.why.length > 10, "it says why, in a sentence");
  }
  assert.equal(t.s.links.length, 0, "and nothing was linked");
  // (the same fiber means another thing between other things: that is the context)
  assert.equal(R.verdict(t.s, t.pad, t.prism).does, "plays");
  assert.equal(R.verdict(t.s, t.prism, t.chorus).does, "through");
  assert.equal(R.verdict(t.s, t.chorus, "out").does, "everything");
  assert.equal(R.verdict(t.s, t.chorus, t.filter).does, "joins");
});

test("\"Same for an interface to an effect, except then you also need at least one cable going to another module or else that effect isn't gonna do much.\"", () => {
  const t = table();
  const first = R.connect(t.s, t.pad, t.chorus);
  assert.equal(first.does, "through");
  assert.ok(first.idle && /still needs a sound/.test(first.say));
  assert.ok(!R.sounding(t.s).has(t.chorus), "alone it does nothing");
  const second = R.connect(t.s, t.chorus, t.prism);   // the cable that goes on to another module
  assert.equal(second.does, "plays");
  assert.equal(second.say, "Lightpad plays Prism, through Chorus");
  assert.deepEqual(players(t)[0], { instrument: "pad-left", sounds: ["prism"], effects: ["chorus"] });
  assert.ok(R.sounding(t.s).has(t.chorus));
});

test("instrument, effect and synth make the same song in whatever order they are linked", () => {
  const ways = [
    t => { R.connect(t.s, t.pad, t.chorus); R.connect(t.s, t.chorus, t.prism); },
    t => { R.connect(t.s, t.pad, t.prism); R.connect(t.s, t.prism, t.chorus); },
    t => { R.connect(t.s, t.prism, t.chorus); R.connect(t.s, t.prism, t.pad); },
    t => { R.connect(t.s, t.chorus, t.prism); R.connect(t.s, t.chorus, t.pad); },
    t => { R.connect(t.s, t.pad, t.prism); R.connect(t.s, t.chorus, t.pad); }
  ];
  for (const way of ways) {
    const t = table();
    way(t);
    assert.deepEqual(players(t)[0], { instrument: "pad-left", sounds: ["prism"], effects: ["chorus"] });
    assert.deepEqual(waits(t), [], "and no fiber is left that means nothing");
  }
});

test("a fiber stays between the two things it was pulled between", () => {
  const t = table();
  const one = R.connect(t.s, t.pad, t.chorus).fiber, two = R.connect(t.s, t.chorus, t.prism).fiber;
  assert.deepEqual(fiber(t, one), { id: one, kind: "through", a: t.pad, b: t.chorus });
  // (light runs out of the instrument's row into the sound it plays)
  assert.deepEqual(fiber(t, two), { id: two, kind: "plays", a: t.chorus, b: t.prism, ctl: t.pad, slot: 1 });
  assert.deepEqual(R.flow(t.s, t.pad).map(x => [x.from, x.to]), [[t.pad, t.chorus], [t.chorus, t.prism]]);
});

test("\"Once you have one effect connected to an object you can also just drag another effect next to it and it will snap on to the left or right side.\"", () => {
  const t = table();
  R.connect(t.s, t.pad, t.prism);
  R.connect(t.s, t.prism, t.chorus);
  const row = R.rowOf(t.s, t.chorus).id;
  assert.ok(R.insert(t.s, t.filter, row, 1));   // set down at its right
  assert.ok(R.insert(t.s, t.eq, row, 0));       // and one at its left
  assert.deepEqual(players(t)[0].effects, ["eq", "chorus", "filter"]);
});

test("\"The order of the effects chain is left to right, so even if you attach an effect to a synth first, and then pop another effect on to the first effect's left side, that new effect will be first in the chain.\"", () => {
  const t = table();
  R.connect(t.s, t.prism, t.chorus);
  R.insert(t.s, t.filter, R.rowOf(t.s, t.chorus).id, 0);
  R.connect(t.s, t.pad, t.prism);
  assert.deepEqual(players(t)[0].effects, ["filter", "chorus"]);
});

test("\"If you try to connect a second effect through a fiber to an object that already has a connection, then that effect will just snap on to the one that's already there.\"", () => {
  const t = table();
  R.connect(t.s, t.pad, t.prism);
  R.connect(t.s, t.prism, t.chorus);
  const second = R.connect(t.s, t.filter, t.prism);
  assert.equal(second.fiber, null, "no second fiber: it snaps on");
  // ("on whatever side you think it's best": where its kind usually stands, a filter before a chorus)
  assert.equal(second.say, "Filter comes to Chorus, first");
  assert.deepEqual(players(t)[0].effects, ["filter", "chorus"]);
  // (the object can be the instrument as well; told a side, the effect stands there)
  R.connect(t.s, t.pad, t.eq, { side: "right" });
  assert.deepEqual(players(t)[0].effects, ["filter", "chorus", "eq"]);
  assert.equal(t.s.links.length, 2);
});

test("\"We'll also need some way to connect an effect to the global out, so it exists right before audio out.\"", () => {
  const t = table();
  assert.equal(R.connect(t.s, t.eq, "out").does, "everything");
  R.connect(t.s, "out", t.filter, { side: "left" });
  assert.deepEqual(song(t).everything, ["filter", "eq"]);
  // (an effect that is an instrument's already reaches Out: the fiber whips back, and says how to move it)
  R.connect(t.s, t.pad, t.prism);
  R.connect(t.s, t.prism, t.chorus);
  const v = R.connect(t.s, t.chorus, "out");
  assert.equal(v.ok, false);
  assert.equal(v.mood, "already");
  assert.deepEqual(players(t)[0].effects, ["chorus"]);
});

test("an instrument has two sounds and no third (the engine's two places)", () => {
  const t = table();
  R.connect(t.s, t.pad, t.prism);
  assert.equal(R.connect(t.s, t.pad, t.knell).slot, 2);
  assert.equal(R.connect(t.s, t.pad, t.tine).ok, false);
  // (nor by way of a row that brings a sound along)
  R.connect(t.s, t.larynx, t.chorus);
  assert.match(R.connect(t.s, t.pad, t.chorus).why, /three sounds/);
  assert.deepEqual(players(t)[0].sounds, ["prism", "knell"]);
});

test("an instrument's two sounds share one row of effects, as they do in the engine", () => {
  const t = table();
  R.connect(t.s, t.pad, t.prism);
  R.connect(t.s, t.prism, t.chorus);
  R.connect(t.s, t.pad, t.knell);
  R.connect(t.s, t.knell, t.filter);   // linked to the second sound: it is the same row
  assert.deepEqual(players(t)[0], { instrument: "pad-left", sounds: ["prism", "knell"], effects: ["filter", "chorus"] });
  // a sound that comes with a row of its own: the two rows become one, the instrument's first
  R.connect(t.s, t.keys, t.larynx);
  R.connect(t.s, t.larynx, t.eq);
  R.connect(t.s, t.tine, t.compressor);
  const v = R.connect(t.s, t.keys, t.tine);
  assert.equal(v.does, "plays");
  assert.deepEqual(players(t)[1], { instrument: "keys", sounds: ["larynx", "tine"], effects: ["eq", "compressor"] });
  assert.deepEqual(waits(t), []);
});

test("a row holds four effects and no fifth (the engine's chains)", () => {
  const t = table();
  R.connect(t.s, t.pad, t.prism);
  for (const f of [t.chorus, t.filter, t.eq, t.compressor]) assert.ok(R.connect(t.s, f, t.prism).ok);
  assert.equal(R.connect(t.s, t["room-reverb"], t.prism).ok, false);
  assert.equal(R.insert(t.s, t["room-reverb"], R.rowOf(t.s, t.chorus).id, 0), false);
  assert.equal(players(t)[0].effects.length, 4);
});

test("effects that hang on nothing can be put in a row first, and the whole row linked after", () => {
  const t = table();
  assert.equal(R.connect(t.s, t.chorus, t.filter, { side: "right" }).does, "joins");   // Chorus stands right of Filter
  assert.deepEqual(R.rowOf(t.s, t.chorus).fx, [t.filter, t.chorus]);
  assert.equal(R.connect(t.s, t.prism, t.filter).idle, true);
  R.connect(t.s, t.pad, t.prism);
  assert.deepEqual(players(t)[0].effects, ["filter", "chorus"]);
});

test("of an effect that hangs and one that does not, the loose one comes, whichever the fiber started from", () => {
  const t = table();
  R.connect(t.s, t.pad, t.prism);
  R.connect(t.s, t.prism, t.chorus);
  // pulled from the one that hangs; Chorus stands left of Filter. It is Filter that comes
  assert.equal(R.verdict(t.s, t.chorus, t.filter, { side: "left" }).snap.from, R.rowOf(t.s, t.filter).id);
  R.connect(t.s, t.chorus, t.filter, { side: "left" });
  assert.deepEqual(players(t)[0].effects, ["chorus", "filter"]);
  R.connect(t.s, t.eq, t.chorus, { side: "left" });       // pulled from the loose one, which stands left of Chorus
  assert.deepEqual(players(t)[0].effects, ["eq", "chorus", "filter"]);
  // two that both hang in rows are not moved by a fiber
  R.connect(t.s, t.keys, t.knell);
  R.connect(t.s, t.knell, t.compressor);
  assert.equal(R.connect(t.s, t.compressor, t.chorus).ok, false);
});

test("an effect lifted out of a row goes alone; the row stays, and keeps the fiber that held it", () => {
  const t = table();
  R.connect(t.s, t.pad, t.prism);
  const held = R.connect(t.s, t.prism, t.chorus).fiber;
  R.connect(t.s, t.filter, t.prism);
  R.connect(t.s, t.keys, t.chorus);                       // Keys steer Chorus
  R.takeOut(t.s, t.chorus);                               // the very effect the fiber ends on
  assert.deepEqual(players(t)[0].effects, ["filter"]);
  assert.deepEqual(fiber(t, held), { id: held, kind: "through", a: t.prism, b: t.filter });
  assert.ok(!R.sounding(t.s).has(t.chorus));
  assert.deepEqual(t.s.links.filter(l => l.kind === "steers").map(l => l.b), [t.chorus], "what moves its knobs goes with it");
  // the last one of a row: the fiber that held it is gone
  R.connect(t.s, t.eq, "out");
  R.takeOut(t.s, t.eq);
  assert.deepEqual(song(t).everything, []);
  R.takeOut(t.s, t.filter);
  assert.deepEqual(players(t)[0], { instrument: "pad-left", sounds: ["prism"], effects: [] });
});

test("a fiber can be pulled out, and a thing put away, without losing the rest", () => {
  const t = table();
  R.connect(t.s, t.pad, t.prism);
  const held = R.connect(t.s, t.prism, t.chorus).fiber;
  R.connect(t.s, t.filter, t.chorus, { side: "right" });
  R.cut(t.s, held);
  assert.deepEqual(players(t)[0].effects, []);
  assert.deepEqual(R.rowOf(t.s, t.chorus).fx, [t.chorus, t.filter], "the row stays together");
  R.connect(t.s, t.pad, t.filter);
  R.remove(t.s, t.filter);                                // the effect the fiber ends on is put away
  assert.deepEqual(players(t)[0].effects, ["chorus"]);
  R.remove(t.s, t.prism);
  assert.deepEqual(players(t)[0], { instrument: "pad-left", sounds: [], effects: ["chorus"] });
});

test("a second fiber between two that are together already: the instrument steers it", () => {
  const t = table();
  R.connect(t.s, t.pad, t.prism);
  R.connect(t.s, t.prism, t.chorus);
  assert.equal(R.connect(t.s, t.pad, t.prism).does, "steers");
  assert.equal(R.connect(t.s, t.pad, t.prism).mood, "already");
  assert.equal(R.connect(t.s, t.pad, t.chorus).does, "steers");    // an effect of its own row
  assert.equal(R.connect(t.s, t.keys, t.chorus).does, "steers");   // and of another's: it is not taken away
  assert.deepEqual(players(t)[0], { instrument: "pad-left", sounds: ["prism"], effects: ["chorus"] });
  assert.deepEqual(song(t).moves, [{ from: { player: 0 }, to: { player: 0, sound: "prism" } }, { from: { player: 0 }, to: { player: 0, effect: 0 } }, { from: { player: 1 }, to: { player: 0, effect: 0 } }]);
});

test("a fiber that can mean two things says so: plays or steers, goes through or moves", () => {
  const t = table();
  const f = R.connect(t.s, t.pad, t.prism).fiber;
  assert.equal(R.other(t.s, f).does, "steers");
  const g = R.alter(t.s, f);
  assert.deepEqual(players(t)[0].sounds, []);
  assert.equal(fiber(t, g).kind, "steers");
  assert.equal(R.other(t.s, g).does, "plays");
  R.alter(t.s, g);
  assert.deepEqual(players(t)[0].sounds, ["prism"]);
  // (Chops gives its hits; Prism gives nothing of its own, and still has how loud it plays)
  assert.equal(R.connect(t.s, t.chops, t.knell).say, "Chops moves Knell with what it gives");
  assert.equal(R.connect(t.s, t.prism, t.knell).say, "Prism moves Knell with how loud it plays");
  assert.equal(R.connect(t.s, t.prism, t.knell).mood, "already");
  assert.equal(R.connect(t.s, t.knell, t.prism).from, t.knell, "the one the fiber came from moves the other");
  const through = R.connect(t.s, t.chops, t.filter).fiber;
  assert.equal(R.other(t.s, through).does, "gives");
});

test("two instruments can play one sound, and each keeps its own effects (the engine has a row for each player)", () => {
  const t = table();
  R.connect(t.s, t.pad, t.prism);
  R.connect(t.s, t.prism, t.chorus);
  assert.equal(R.connect(t.s, t.keys, t.prism).say, "LUMI Keys plays Prism too. Chorus stays Lightpad's");
  R.connect(t.s, t.keys, t.filter);
  assert.deepEqual(players(t).slice(0, 2), [{ instrument: "pad-left", sounds: ["prism"], effects: ["chorus"] }, { instrument: "keys", sounds: ["prism"], effects: ["filter"] }]);
  assert.match(R.connect(t.s, t.prism, t.eq).why, /Two instruments play Prism/);
  assert.ok(R.inWords(t.s).includes("With Lightpad, Prism goes through Chorus."));
  // the first one lets go of the sound: the row that hangs on the sound waits, it is not handed to one who has a row
  R.cut(t.s, t.s.links[0].id);
  assert.deepEqual(players(t).slice(0, 2), [{ instrument: "pad-left", sounds: [], effects: [] }, { instrument: "keys", sounds: ["prism"], effects: ["filter"] }]);
  assert.equal(waits(t).length, 1);
});

test("everything that sounds reaches Out by itself, through the row for everything", () => {
  const t = table();
  R.connect(t.s, t.eq, "out");
  assert.equal(R.sounding(t.s).size, 0, "nothing sounds yet");
  R.connect(t.s, t.pad, t.prism);
  assert.deepEqual([...R.sounding(t.s)].sort(), [t.eq, "out", t.pad, t.prism].sort());
});

test("a song opens on the table and the table gives the same song back", () => {
  const s = R.fromSong(SONG, def);
  assert.deepEqual(R.toSong(s, SEATS), SONG);
  assert.deepEqual(R.fibers(s).filter(f => f.kind === "waits"), []);
  const words = R.inWords(s);
  assert.ok(words.includes("Lightpad 2 plays Knell, and Tine as its second sound."));
  assert.ok(words.includes("Prism goes through Chorus, then Echo Machine."));
  assert.ok(words.includes("Everything goes through EQ, just before Out."));
  assert.ok(words.includes("Lightpad 2 steers Echo Machine."));
});

test("an old song in which two players have the same sound, each with a chain, opens as it is", () => {
  // (Chops gives its hits, and they move the second player's EQ)
  const old = {
    players: [
      { instrument: "pad-left", sounds: ["chops"], effects: ["chorus"] },
      { instrument: "keys", sounds: ["chops", "knell"], effects: ["filter", "eq"] },
      { instrument: "pad-right", sounds: [], effects: ["compressor"] }
    ],
    everything: [],
    moves: [{ from: { player: 0, sound: "chops" }, to: { player: 1, effect: 1 } }]
  };
  const s = R.fromSong(old, def);
  assert.deepEqual(R.toSong(s, SEATS), old);
  assert.equal(s.order.filter(i => s.things[i].type === "chops").length, 1, "the sound stands there once");
  assert.ok(R.inWords(s).includes("Lightpad 2 goes through Compressor, and still needs a sound."));
});

test("the players of a song come in the order of their seats, whatever came to the table first", () => {
  const s = R.create();
  const screen = R.add(s, def("screen")), pad = R.add(s, def("pad-left")), prism = R.add(s, def("prism")), knell = R.add(s, def("knell"));
  R.connect(s, screen, knell);
  R.connect(s, pad, prism);
  R.connect(s, screen, prism);   // the screen plays what the pad plays, as its second sound
  assert.deepEqual(R.toSong(s, SEATS), {
    players: [{ instrument: "pad-left", sounds: ["prism"], effects: [] }, { instrument: "screen", sounds: ["knell", "prism"], effects: [] }],
    everything: [], moves: []
  });
  assert.equal(R.connect(s, screen, prism).does, "steers");
  assert.deepEqual(R.toSong(s, SEATS).moves, [{ from: { player: 1 }, to: { player: 0, sound: "prism" } }]);
});

test("an effect moved along its own row lands where it was set down", () => {
  const t = table();
  R.connect(t.s, t.pad, t.prism);
  for (const f of [t.chorus, t.filter, t.eq]) R.connect(t.s, f, t.prism, { side: "right" });
  const row = R.rowOf(t.s, t.chorus).id;
  // (the place is a gap of the row as it stands, the moved effect still in it: 0 is before the first)
  assert.ok(R.insert(t.s, t.chorus, row, 2));   // from the first place into the gap between the other two
  assert.deepEqual(players(t)[0].effects, ["filter", "chorus", "eq"]);
  assert.ok(R.insert(t.s, t.chorus, row, 3));   // behind the last
  assert.deepEqual(players(t)[0].effects, ["filter", "eq", "chorus"]);
  assert.ok(R.insert(t.s, t.chorus, row, 1));   // and back between the two
  assert.deepEqual(players(t)[0].effects, ["filter", "chorus", "eq"]);
  for (const at of [1, 2]) {                    // set down in the gap before itself or behind itself: nothing moves
    assert.ok(R.insert(t.s, t.chorus, row, at));
    assert.deepEqual(players(t)[0].effects, ["filter", "chorus", "eq"]);
  }
  assert.deepEqual(waits(t), []);
});

test("what the table says stays true at its edges: a name is nobody else's, no fiber says a thing twice, a row names what it hangs on", () => {
  const t = table();
  const second = R.add(t.s, def("chorus"));
  assert.equal(t.s.things[second].name, "Chorus 2");
  R.remove(t.s, t.chorus);
  assert.equal(t.s.things[R.add(t.s, def("chorus"))].name, "Chorus", "a name that was put away is free again");
  // the fiber that plays is told to steer, where one steers already: one fiber that steers is left
  const plays = R.connect(t.s, t.pad, t.prism).fiber, steers = R.connect(t.s, t.pad, t.prism).fiber;
  assert.equal(R.alter(t.s, plays), steers);
  assert.equal(t.s.links.filter(l => l.kind === "steers").length, 1);
  // a row that waits on a sound whose player has a row already says what it hangs on
  R.connect(t.s, t.keys, t.knell);
  R.connect(t.s, t.knell, t.filter);
  R.connect(t.s, t.screen, t.knell);
  R.connect(t.s, t.screen, t.eq);
  R.cut(t.s, t.s.links.find(l => l.a === t.keys && l.b === t.knell).id);
  assert.equal(R.verdict(t.s, t.filter, "out").why, "Filter hangs on Knell. Pull that fiber out first.");
});

test("one instrument can be the wheels of another: it steers what the other plays, and pulled back the other way it turns round", () => {
  const t = table();
  const v = R.connect(t.s, t.pad, t.keys);
  assert.equal(v.does, "steers");
  assert.equal(v.say, "Lightpad steers what LUMI Keys plays. LUMI Keys plays nothing yet");
  R.connect(t.s, t.keys, t.prism);
  assert.equal(R.verdict(t.s, t.pad, t.keys).mood, "already");
  assert.deepEqual(players(t).slice(0, 2), [{ instrument: "pad-left", sounds: [], effects: [] }, { instrument: "keys", sounds: ["prism"], effects: [] }], "it plays nothing of the other's");
  assert.deepEqual(song(t).moves, [{ from: { player: 0 }, to: { player: 1 } }]);
  assert.ok(R.inWords(t.s).includes("Lightpad steers what LUMI Keys plays."));
  const back = R.connect(t.s, t.keys, t.pad);   // pulled back the other way
  assert.equal(back.say, "LUMI Keys steers what Lightpad plays. Lightpad plays nothing yet");
  assert.deepEqual(t.s.links.filter(l => l.kind === "steers").map(l => [l.a, l.b]), [[t.keys, t.pad]], "it turned round");
  assert.deepEqual(R.toSong(R.fromSong(song(t), def), SEATS), song(t), "and a song keeps it");
});

test("an effect that comes by a fiber stands where its kind usually stands; told a side, it stands there", () => {
  const t = table();
  R.connect(t.s, t.pad, t.prism);
  assert.equal(R.connect(t.s, t["room-reverb"], t.prism).say, "Prism goes through Room Reverb");
  assert.equal(R.connect(t.s, t.compressor, t.prism).say, "Compressor comes to Room Reverb, first");
  assert.equal(R.connect(t.s, t.chorus, t.pad).say, "Chorus comes to Lightpad's row, before Room Reverb");
  assert.deepEqual(players(t)[0].effects, ["compressor", "chorus", "room-reverb"]);
  assert.equal(R.connect(t.s, t.filter, t.prism, { side: "right" }).say, "Filter comes to Compressor, then Chorus, then Room Reverb, last");
  assert.deepEqual(players(t)[0].effects, ["compressor", "chorus", "room-reverb", "filter"]);
  // two effects that hang on nothing, and the row for everything, the same way
  assert.equal(R.connect(t.s, t["model-delay"], t.eq).say, "Echo Machine comes after EQ, where its kind usually stands");
  R.connect(t.s, t.eq, "out");
  const second = R.add(t.s, def("compressor")), third = R.add(t.s, def("eq"));
  R.connect(t.s, second, "out");
  R.connect(t.s, third, t["model-delay"]);   // behind the one of its own kind, before the echo
  assert.deepEqual(R.outRow(t.s).fx.map(f => t.s.things[f].name), ["Compressor 2", "EQ", "EQ 2", "Echo Machine"]);
});

test("what waited on a table comes onto one that is laid of the song again, and the song stays what it says", () => {
  const id = (s, type, nth) => s.order.filter(i => s.things[i].type === type)[nth || 0];
  const waiting = s => R.fibers(s).filter(f => f.kind === "waits").map(f => [f.a, f.b]);
  // the song's table, and by hand: Weft with a row of two hanging on it, a Bitcrusher alone, Bellows that nobody plays,
  // and a second Chorus
  const old = R.fromSong(SONG, def), had = old.order.length;
  const weft = R.add(old, def("weft")), phaser = R.add(old, def("phaser")), flanger = R.add(old, def("flanger"));
  const crush = R.add(old, def("bitcrusher")), bellows = R.add(old, def("bellows")), chorus2 = R.add(old, def("chorus"));
  R.connect(old, weft, phaser);
  assert.ok(R.insert(old, flanger, R.rowOf(old, phaser).id, 0));
  assert.deepEqual(R.toSong(old, SEATS), SONG, "what waits is in no song");
  // laid again of the same song: all of it is there as it stood, after what the song has
  const s = R.fromSong(SONG, def), here = R.carry(s, old, def);
  assert.deepEqual(R.toSong(s, SEATS), SONG);
  assert.deepEqual(s.order.slice(had).map(i => s.things[i].name), ["Weft", "Phaser", "Flanger", "Bitcrusher", "Bellows", "Chorus 2"]);
  assert.deepEqual(R.rowOf(s, here[phaser]).fx, [here[flanger], here[phaser]], "the row as it stood, left to right");
  assert.deepEqual(R.rowOf(s, here[crush]).fx, [here[crush]]);
  assert.deepEqual(waiting(s), [[here[weft], here[phaser]]], "and the fiber between the two it was pulled between");
  // every thing of the old table is here, the same one by its word: the song's Chorus is the song's, the other is another
  assert.equal(Object.keys(here).length, old.order.length);
  for (const i of old.order) assert.equal(s.things[here[i]].type, old.things[i].type);
  assert.equal(new Set(Object.values(here)).size, old.order.length, "each is one thing here");
  assert.equal(here[id(old, "chorus")], id(s, "chorus"));
  assert.equal(here[chorus2], id(s, "chorus", 1));
  assert.equal(here[bellows], id(s, "bellows"));
  // (whichever of the two came to the old table first)
  const early = R.create(), first = R.add(early, def("chorus")), keys = R.add(early, def("keys")), prism = R.add(early, def("prism")), second = R.add(early, def("chorus"));
  R.connect(early, keys, prism);
  R.connect(early, second, keys);
  const one = R.fromSong(R.toSong(early, SEATS), def), both = R.carry(one, early, def);
  assert.equal(one.things[both[second]].name, "Chorus");
  assert.equal(one.things[both[first]].name, "Chorus 2");
  assert.deepEqual(R.toSong(one, SEATS).players[0].effects, ["chorus"]);
  // (there the row hung on the keys, here it hangs on their sound: a fiber that said something of the song is the
  // song's to lay, and does not come a second time)
  assert.equal(one.links.length, 2);
  // carried once more it is all there already: nothing comes twice
  const size = s.order.length, links = s.links.length;
  R.carry(s, old, def);
  assert.equal(s.order.length, size);
  assert.equal(s.links.length, links);
  // a song that something else changed: the keys play Weft now and have no row, and nothing goes through a row for everything
  const other = JSON.parse(JSON.stringify(SONG));
  other.players[1] = { instrument: "keys", sounds: ["weft"], effects: [] };
  other.everything = [];
  other.moves = [];
  const n = R.fromSong(other, def), now = R.carry(n, old, def);
  assert.deepEqual(R.toSong(n, SEATS), other, "nothing that waited makes the song another");
  assert.equal(n.order.filter(i => n.things[i].type === "weft").length, 1, "Weft is the song's now, and stands there once");
  assert.equal(now[weft], id(n, "weft"));
  // (the fiber from Weft to its row would make that row the keys': it is left out, and the row waits by itself)
  assert.deepEqual(R.rowOf(n, now[phaser]).fx, [now[flanger], now[phaser]]);
  assert.deepEqual(waiting(n), []);
  // what the old song had and the new one has not did not wait: it is gone
  for (const gone of ["prism", "model-delay", "eq"]) assert.equal(id(n, gone), undefined, gone);
  assert.equal(now[id(old, "chorus")], undefined);
  assert.equal(n.things[now[chorus2]].name, "Chorus", "a name that went with the song is free again");
  assert.equal(n.order.filter(i => n.things[i].type === "chorus").length, 1);
  // a player with a row of its own plays Weft: the fiber to the row that waits is there, and waits
  const third = JSON.parse(JSON.stringify(SONG));
  third.players[3] = { instrument: "screen", sounds: ["weft"], effects: ["filter"] };
  const m = R.fromSong(third, def), then = R.carry(m, old, def);
  assert.deepEqual(R.toSong(m, SEATS), third);
  assert.deepEqual(waiting(m), [[then[weft], then[phaser]]]);
  // effects of the song that stood in one row there stand where the song has them now: only what came is set in rows
  const split = JSON.parse(JSON.stringify(SONG));
  split.players[1].effects = ["model-delay"];
  split.players[3].effects = ["chorus"];
  split.moves = [];
  const apart = R.fromSong(split, def);
  R.carry(apart, old, def);
  assert.deepEqual(R.toSong(apart, SEATS), split);
  // a word that is nothing now (its module is gone) comes as the thing it was
  const bare = R.fromSong(SONG, def), kept = R.carry(bare, old, type => type === "phaser" ? { kind: "snd", type, name: "Nothing" } : def(type));
  assert.equal(bare.things[kept[phaser]].kind, "fx");
  assert.equal(bare.things[kept[phaser]].name, "Phaser");
  assert.deepEqual(R.rowOf(bare, kept[phaser]).fx, [kept[flanger], kept[phaser]]);
});

test("what the song never had waits on a table laid again, though a hand has linked it since", () => {
  const id = (s, type) => s.order.find(i => s.things[i].type === type);
  const waiting = s => R.fibers(s).filter(f => f.kind === "waits").map(f => [f.a, f.b]);
  const heard = s => R.sounding(s);
  // Weft and a row of two came from the list and waited, Weft with a fiber to the row. Then a hand linked the screen
  // to Weft: it plays Weft too, through that row. No song ever had that
  const old = R.fromSong(SONG, def);
  const weft = R.add(old, def("weft")), phaser = R.add(old, def("phaser")), flanger = R.add(old, def("flanger"));
  R.connect(old, weft, phaser);
  assert.ok(R.insert(old, flanger, R.rowOf(old, phaser).id, 0));
  assert.ok(R.connect(old, id(old, "screen"), weft).ok);
  const hand = R.toSong(old, SEATS);
  assert.deepEqual(hand.players[3], { instrument: "screen", sounds: ["larynx", "weft"], effects: ["flanger", "phaser"] });
  // meanwhile something else changed the song: the right pad plays Knell alone. Laid again with nothing said of them,
  // the three are what the other table said the song has, which this song has not: they are gone
  const other = JSON.parse(JSON.stringify(SONG));
  other.players[2].sounds = ["knell"];
  const gone = R.fromSong(other, def);
  R.carry(gone, old, def);
  assert.deepEqual(R.toSong(gone, SEATS), other);
  for (const type of ["weft", "phaser", "flanger"]) assert.equal(id(gone, type), undefined, type);
  // said to have waited (the song never had them), they wait again: the row as it stood, and the fiber between Weft
  // and the row, which said something only while the screen played Weft
  const n = R.fromSong(other, def), here = R.carry(n, old, def, [weft, phaser, flanger]);
  assert.deepEqual(R.toSong(n, SEATS), other, "the song is what it says");
  for (const i of [weft, phaser, flanger]) assert.ok(here[i], old.things[i].name + " is not there");
  assert.deepEqual(R.rowOf(n, here[phaser]).fx, [here[flanger], here[phaser]]);
  assert.deepEqual(waiting(n), [[here[weft], here[phaser]]]);
  for (const i of [weft, phaser, flanger]) assert.ok(!heard(n).has(here[i]), old.things[i].name + " waits");
  assert.equal(n.links.length, R.fromSong(other, def).links.length + 1, "the fiber from the screen to Weft is the hand's, and is not there");
  assert.equal(Object.keys(here).length, old.order.length - 1, "all but Tine, which went with the song");
  assert.equal(here[id(old, "tine")], undefined);
  // (nor is the hand's fiber there where it would say nothing: the screen has two sounds in this song)
  const full = JSON.parse(JSON.stringify(other));
  full.players[3].sounds = ["larynx", "chops"];
  const f = R.fromSong(full, def), there = R.carry(f, old, def, [weft, phaser, flanger]);
  assert.deepEqual(R.toSong(f, SEATS), full);
  assert.deepEqual(waiting(f), [[there[weft], there[phaser]]]);
  // one of them that the song has now is the song's, once; the others wait, and no fiber makes them the song's
  const played = JSON.parse(JSON.stringify(other));
  played.players[3].sounds = ["larynx", "weft"];
  const m = R.fromSong(played, def), now = R.carry(m, old, def, [weft, phaser, flanger]);
  assert.deepEqual(R.toSong(m, SEATS), played);
  assert.equal(m.order.filter(i => m.things[i].type === "weft").length, 1);
  assert.equal(now[weft], id(m, "weft"));
  assert.ok(heard(m).has(now[weft]));
  assert.deepEqual(R.rowOf(m, now[phaser]).fx, [now[flanger], now[phaser]]);
  assert.deepEqual(waiting(m), []);
  // only a sound or an effect can have waited: an instrument that is said to have, and is not the song's, does not come
  const few = JSON.parse(JSON.stringify(other));
  few.players.pop();
  const k = R.fromSong(few, def);
  R.carry(k, old, def, [id(old, "screen"), "out", "nothing"]);
  assert.deepEqual(R.toSong(k, SEATS.slice(0, 3)), few);
  assert.equal(id(k, "screen"), undefined);
  assert.equal(k.order.filter(i => k.things[i].kind === "out").length, 1);
});

console.log(passed + " passed" + (process.exitCode ? ", some FAILED" : ""));
