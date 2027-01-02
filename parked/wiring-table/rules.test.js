// The wiring table's rules held to the owner's own sentences (his notes on the wiring, 1 January 2027), and to what the
// engine can carry. The modules are the real ones, read from modules/*/module.json. Run: node parked/wiring-table/rules.test.js
// SPDX-License-Identifier: MIT - Copyright (c) 2027 Evan (ewlusky).
const assert = require("node:assert/strict");
const fs = require("node:fs"), path = require("node:path");
const WT = require("./rules.js");
const R = WT.rules;

// What can stand on the table: the four seats of the stage, and every module. A module gives what its ports send out
// besides its sound (Chops its hits and its kick, Larynx its mouth).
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
  DEFS[type] = { type, kind: m.kind === "effect" ? "fx" : "snd", name: m.name, gives: (m.ports || []).filter(p => p.dir === "out" && p.kind !== "sound").map(p => p.name) };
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

test("\"If you connect an instrument/synth to a midi interface, or vice versa? That interface now plays that synth.\"", () => {
  const t = table();
  assert.equal(R.connect(t.s, t.pad, t.prism).does, "plays");
  assert.equal(R.connect(t.s, t.knell, t.keys).does, "plays");   // vice versa
  assert.deepEqual(song(t).players[0].sounds, ["prism"]);
  assert.deepEqual(song(t).players[1].sounds, ["knell"]);
});

test("\"We don't even need separate ports, it's all by context and anything that doesn't work doesn't connect.\"", () => {
  const t = table();
  const before = JSON.stringify(t.s);
  for (const [a, b] of [[t.pad, t.keys], [t.pad, "out"], [t.prism, t.knell], [t.prism, "out"]]) {
    const v = R.connect(t.s, a, b);
    assert.equal(v.ok, false);
    assert.ok(v.why.length > 10, "it says why in a plain line");
  }
  assert.equal(JSON.stringify(t.s), before, "and nothing changed");
});

test("\"Same for an interface to an effect, except then you also need at least one cable going to another module or else that effect isn't gonna do much.\"", () => {
  const t = table();
  const v = R.connect(t.s, t.pad, t["model-delay"]);
  assert.equal(v.does, "steers");
  assert.equal(v.idle, true, "it says that the effect has nothing to work on");
  assert.equal(R.sounding(t.s).has(t["model-delay"]), false);
  R.connect(t.s, t.keys, t.prism);
  R.connect(t.s, t["model-delay"], t.prism);
  assert.equal(R.sounding(t.s).has(t["model-delay"]), true);
  assert.deepEqual(song(t).moves, [{ from: { player: 0 }, to: { player: 1, effect: 0 } }]);
});

test("\"Once you have one effect connected to an object you can also just drag another effect next to it and it will snap on to the left or right side.\"", () => {
  const t = table();
  R.connect(t.s, t.pad, t.prism);
  R.connect(t.s, t.prism, t.chorus);
  const row = R.rowOf(t.s, t.chorus);
  assert.equal(R.insert(t.s, t.filter, row.id, 1), true);          // set down at its right
  assert.equal(R.insert(t.s, t.eq, row.id, 0), true);              // and one at its left
  assert.deepEqual(song(t).players[0].effects, ["eq", "chorus", "filter"]);
});

test("\"The order of the effects chain is left to right, so even if you attach an effect to a synth first, and then pop another effect on to the first effect's left side, that new effect will be first in the chain.\"", () => {
  const t = table();
  R.connect(t.s, t.pad, t.prism);
  R.connect(t.s, t.prism, t["model-delay"]);
  R.connect(t.s, t.filter, t["model-delay"], { side: "left" });
  assert.deepEqual(song(t).players[0].effects, ["filter", "model-delay"]);
});

test("\"If you try to connect a second effect through a fiber to an object that already has a connection, then that effect will just snap on to the one that's already there.\"", () => {
  const t = table();
  R.connect(t.s, t.pad, t.prism);
  R.connect(t.s, t.prism, t.chorus);
  const v = R.connect(t.s, t["room-reverb"], t.prism, { side: "right" });
  assert.equal(v.does, "joins");
  assert.equal(R.rowOf(t.s, t["room-reverb"]), R.rowOf(t.s, t.chorus));
  assert.deepEqual(song(t).players[0].effects, ["chorus", "room-reverb"]);
  R.connect(t.s, t.filter, t.prism, { side: "left" });
  assert.deepEqual(song(t).players[0].effects, ["filter", "chorus", "room-reverb"]);
});

test("\"We'll also need some way to connect an effect to the global out, so it exists right before audio out.\"", () => {
  const t = table();
  R.connect(t.s, t.pad, t.prism);
  assert.equal(R.connect(t.s, t.eq, "out").does, "joins");
  R.connect(t.s, "out", t.compressor);                              // vice versa, and it is the last before Out
  assert.deepEqual(song(t).everything, ["eq", "compressor"]);
  assert.equal(R.sounding(t.s).has(t.compressor), true);
});

test("an instrument has two sounds and no third (the engine's two places)", () => {
  const t = table();
  assert.equal(R.connect(t.s, t.pad, t.prism).slot, 1);
  assert.equal(R.connect(t.s, t.pad, t.knell).slot, 2);
  assert.equal(R.connect(t.s, t.pad, t.tine).ok, false);
  assert.deepEqual(song(t).players[0].sounds, ["prism", "knell"]);
});

test("an instrument's two sounds share one row of effects, as they do in the engine", () => {
  const t = table();
  R.connect(t.s, t.pad, t.prism);
  R.connect(t.s, t.prism, t.chorus);
  R.connect(t.s, t.pad, t.knell);
  R.connect(t.s, t.filter, t.knell, { side: "right" });
  assert.deepEqual(song(t).players[0].effects, ["chorus", "filter"]);
  assert.equal(t.s.rows.filter(r => r.on !== null).length, 1);
  // (two rows meet when a sound with effects becomes an instrument's second)
  R.connect(t.s, t.tine, t.eq);
  R.connect(t.s, t.keys, t.tine);
  R.connect(t.s, t.larynx, t.compressor);
  R.connect(t.s, t.keys, t.larynx);
  assert.deepEqual(song(t).players[1].effects, ["eq", "compressor"]);
});

test("a row holds four effects and no fifth (the engine's chains)", () => {
  const t = table();
  R.connect(t.s, t.pad, t.prism);
  for (const f of ["chorus", "filter", "eq", "compressor"]) assert.equal(R.connect(t.s, t[f], t.prism).ok, true);
  const v = R.connect(t.s, t["room-reverb"], t.prism);
  assert.equal(v.ok, false);
  assert.match(v.why, /four effects/);
  assert.equal(R.insert(t.s, t["room-reverb"], R.rowOf(t.s, t.chorus).id, 0), false);
});

test("effects that hang on nothing can be put in a row first, and the whole row linked after", () => {
  const t = table();
  R.connect(t.s, t.filter, t.chorus, { side: "left" });
  assert.equal(R.rowOf(t.s, t.filter).on, null);
  assert.equal(R.sounding(t.s).size, 0);
  R.connect(t.s, t.keys, t.prism);
  R.connect(t.s, t.chorus, t.prism);                                 // any of the row: the whole row comes
  assert.deepEqual(song(t).players[1].effects, ["filter", "chorus"]);
});

test("of an effect that hangs and one that does not, the loose one comes, whichever the fiber started from", () => {
  const t = table();
  R.connect(t.s, t.pad, t.prism);
  R.connect(t.s, t.prism, t.chorus);
  R.connect(t.s, t.chorus, t.filter, { side: "left" });              // the fiber starts at the one that hangs, which is left of the other
  assert.deepEqual(song(t).players[0].effects, ["chorus", "filter"]);
});

test("an effect out of a row that hangs goes alone; its row stays", () => {
  const t = table();
  R.connect(t.s, t.pad, t.prism);
  R.connect(t.s, t.prism, t.chorus);
  R.connect(t.s, t.filter, t.prism);
  R.connect(t.s, t.filter, "out");
  assert.deepEqual(song(t).players[0].effects, ["chorus"]);
  assert.deepEqual(song(t).everything, ["filter"]);
  R.takeOut(t.s, t.filter);
  assert.deepEqual(song(t).everything, []);
});

test("a fiber can be pulled out, and a thing put away, without losing the rest", () => {
  const t = table();
  R.connect(t.s, t.pad, t.prism);
  R.connect(t.s, t.prism, t.chorus);
  R.connect(t.s, t.filter, t.chorus, { side: "right" });
  const made = R.fibers(t.s).filter(f => f.made).map(f => f.kind).sort();
  assert.deepEqual(made, ["plays", "through"]);
  R.cut(t.s, R.fibers(t.s).find(f => f.kind === "through").id);
  assert.deepEqual(song(t).players[0].effects, []);
  assert.deepEqual(R.rowOf(t.s, t.chorus).fx, [t.chorus, t.filter], "the row stays together");
  R.remove(t.s, t.prism);
  assert.deepEqual(song(t).players[0].sounds, []);
});

test("a fiber that can mean two things says so: plays or steers, goes through or moves", () => {
  const t = table();
  R.connect(t.s, t.pad, t.prism);
  const f = R.fibers(t.s)[0];
  assert.equal(R.other(t.s, f).does, "steers");
  R.alter(t.s, f);
  assert.deepEqual(song(t).players[0].sounds, []);
  assert.equal(R.fibers(t.s)[0].kind, "steers");
  // (Chops gives its hits; Prism gives nothing)
  assert.equal(R.connect(t.s, t.chops, t.knell).does, "gives");
  assert.equal(R.connect(t.s, t.prism, t.knell).ok, false);
});

test("everything that sounds reaches Out by itself, through the row for everything", () => {
  const t = table();
  R.connect(t.s, t.pad, t.prism);
  R.connect(t.s, t.keys, t.knell);
  R.connect(t.s, t.knell, t.chorus);
  R.connect(t.s, t.eq, "out");
  const trunks = R.fibers(t.s).filter(f => f.kind === "trunk").map(f => [f.a, f.b]);
  assert.deepEqual(trunks, [[t.prism, t.eq], [t.chorus, t.eq]]);
});

test("a song opens on the table and the table gives the same song back", () => {
  const s = R.fromSong(SONG, def);
  assert.deepEqual(R.toSong(s, SEATS), SONG);
  const words = R.inWords(s);
  assert.ok(words.includes("Lightpad 2 plays Knell, and Tine as its second sound."));
  assert.ok(words.includes("Prism goes through Chorus, then Echo Machine."));
  assert.ok(words.includes("Everything goes through EQ, just before Out."));
  assert.ok(words.includes("Lightpad 2 steers Echo Machine."));
});

console.log(passed + " passed" + (process.exitCode ? ", some FAILED" : ""));
