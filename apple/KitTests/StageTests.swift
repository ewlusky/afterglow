// GlowKit's tests – the stage: a keyboard with a Lightpad on either side, each an instrument of its own.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// First the rule of who sits where, alone. Then a stage on an engine, played on the screen's own surfaces, mixed and
// looped. Then the stage before pretend instruments (Pretend.h): two Lightpads and a LUMI, each on a port of its
// own, and the three snapped together on one port. Their bytes are carried here as GlowMIDI's timer carries them, but
// without Core MIDI, on a clock of the test's own, so the same file runs where there is no Core MIDI at all;
// RoliTests puts the same instruments behind Core MIDI's ports. The sound itself is judged in C
// (Core/test/glowtest.c staged: to the last bit); here it is who plays which track, and what each one's lights show.

import XCTest
import GlowCore
import GlowKit

/// A port with a pretend instrument on it (or pretend blocks snapped together).
private final class Wire {
  let it: OpaquePointer
  let cable: OpaquePointer
  let port: Int32
  let id: Int32
  let name: String
  let kind: GlowSourceKind
  /// The places (glow_cable_sided) whose side button was tapped since this was last emptied.
  var sided: Int32 = 0
  private(set) var on = true
  private var buffer = [UInt8](repeating: 0, count: 512)

  init?(engine: GlowEngine, pads: [OpaquePointer], it: OpaquePointer, port: Int32, name: String, kind: GlowSourceKind, ms: UInt32) {
    let named = kind == .lightpad ? GLOW_CABLE_LIGHTPAD : kind == .lumi ? GLOW_CABLE_LUMI : GLOW_CABLE_ROLI
    guard let cable = glow_cable_new(engine.raw, pads.first, port, Int32(named)) else { return nil }
    for pad in pads.dropFirst() { glow_cable_more(cable, pad) }
    self.it = it
    self.cable = cable
    self.port = port
    self.id = 1000 + port
    self.name = name
    self.kind = kind
    glow_cable_attach(cable, ms)
  }

  deinit { glow_cable_free(cable) }

  /// Ten milliseconds of a port's life: what the instrument said goes to the drivers, what they have for it goes back.
  func step(ms: UInt32) {
    guard on else { return }
    let room = Int32(buffer.count)
    pretend_at(it, ms)
    while true {
      let n = pretend_take(it, &buffer, room)
      if n <= 0 { break }
      glow_cable_rx(cable, buffer, n, ms)
    }
    for _ in 0..<8 {
      let n = glow_cable_next(cable, ms, &buffer, room)
      if n <= 0 { break }
      pretend_receive(it, buffer, n, ms)
    }
    let flags = glow_cable_tick(cable, ms, 4)
    if flags & Int32(GLOW_PAD_SIDE) != 0 { sided |= glow_cable_sided(cable) }
  }

  /// Unplugged.
  func pull(ms: UInt32) {
    guard on else { return }
    on = false
    glow_cable_detach(cable, ms)
    _ = glow_cable_tick(cable, ms, 4)
  }

  var sources: [GlowSource] {
    on ? GlowSource.found(on: cable, attached: true, wayBack: true, id: id, name: name, kind: kind, port: port) : []
  }
}

final class StageTests: XCTestCase {
  private var ms: UInt32 = 1000

  /// An engine for a stage: the screens' view and one for each of two Lightpads.
  private func stageEngine() -> GlowEngine? {
    for _ in 0..<40 {
      if let engine = GlowEngine(sampleRate: 48_000, views: 3) { return engine }
      // (the engine of a test before this one may not have been let go of yet)
      RunLoop.main.run(until: Date().addingTimeInterval(0.05))
    }
    return nil
  }

  /// The audio thread's part: so many frames made. How much sound came out of each side (the squares' sum).
  @discardableResult
  private func render(_ engine: GlowEngine, frames: Int) -> (left: Double, right: Double) {
    var l = [Float](repeating: 0, count: 512)
    var r = [Float](repeating: 0, count: 512)
    var left = frames
    var sums = (left: 0.0, right: 0.0)
    engine.pump()
    while left > 0 {
      let n = min(512, left)
      glow_render(engine.raw, &l, &r, Int32(n), 0)
      for i in 0..<n {
        sums.left += Double(l[i] * l[i])
        sums.right += Double(r[i] * r[i])
      }
      left -= n
    }
    return sums
  }

  /// So many frames made, then the stage's newest picture.
  @discardableResult
  private func play(_ engine: GlowEngine, _ stage: GlowStage, frames: Int = 4800) -> GlowStage.Picture {
    render(engine, frames: frames)
    return stage.picture()
  }

  /// The voices that sound, from the engine's own picture (ipad/core/glue.c g_snap: sixteen numbers, then eight a
  /// voice: its track, its note, its pitch ... how loud it is).
  private func voices(_ engine: GlowEngine) -> [(track: Int, pitch: Float)] {
    render(engine, frames: 480)
    guard let snap = engine.snapshot() else { return [] }
    var all: [(track: Int, pitch: Float)] = []
    for v in 0..<Int(engine.get(GS_N_VOICES)) where snap.count > 16 + v * 8 + 5 && snap[16 + v * 8] >= 0 && snap[16 + v * 8 + 5] > 0.01 {
      all.append((Int(snap[16 + v * 8]), snap[16 + v * 8 + 2]))
    }
    return all.sorted { $0.track < $1.track }
  }

  /// The ports' life for so many milliseconds of the test's own clock.
  private func run(_ wires: [Wire], _ time: Int) {
    for _ in 0..<(time / 10) {
      ms &+= 10
      for wire in wires { wire.step(ms: ms) }
    }
  }

  /// The pretend Lightpad holds a track's grid, word for word, and nothing beside it.
  private func holds(_ pad: OpaquePointer, _ engine: GlowEngine, track: Int) -> Bool {
    let g = engine.grid(track: track)
    var want = [UInt32](repeating: 0, count: 25)
    for row in 0..<g.side {
      for column in 0..<g.side { want[(g.side - 1 - row) * g.side + column] = 0x8000_0000 | g.fills[row * g.side + column] }
    }
    for i in 0..<25 where pretend_word(pad, Int32(i)) != want[i] { return false }
    return Int(pretend_config(pad, 20)) == g.side
  }

  private func source(_ id: Int32, _ kind: GlowSourceKind, port: Int32, serial: String = "", shared: Bool = false, name: String = "") -> GlowSource {
    GlowSource(id: id, name: name.isEmpty ? "instrument \(id)" : name, kind: kind, shows: .lit, detail: "", port: port, serial: serial, shared: shared)
  }

  // MARK: who sits where

  func testWhoSitsWhere() {
    let padA = source(1, .lightpad, port: 2, serial: "LPMTESTPAD00000A")
    let padB = source(2, .lightpad, port: 3, serial: "LPMTESTPAD00000B")
    let padC = source(3, .lightpad, port: 4, serial: "LPMTESTPAD00000C")
    let keys = source(4, .lumi, port: 5, serial: "LKBTESTKEYS00001")
    let other = source(5, .keyboard, port: 6, name: "KeyStep 37")
    var found: [String: Int] = [:]

    // a keyboard and two Lightpads, each on a port of its own, come for the first time
    var seats = GlowStage.place([padA, keys, padB], chosen: [:], found: &found)
    XCTAssertEqual(seats[padA.id], .left, "the first Lightpad sits left")
    XCTAssertEqual(seats[keys.id], .keys, "the LUMI at the keys")
    XCTAssertEqual(seats[padB.id], .right, "the second Lightpad sits right")
    XCTAssertEqual(found, [padA.key: 0, padB.key: 2], "where the two Lightpads were put is remembered, by their serials")

    // the left one is unplugged: the right one stays where it is, and the left one comes back to its seat
    seats = GlowStage.place([keys, padB], chosen: [:], found: &found)
    XCTAssertEqual(seats[padB.id], .right, "the Lightpad that stayed is still the right one")
    seats = GlowStage.place([keys, padB, padA], chosen: [:], found: &found)
    XCTAssertEqual(seats[padA.id], .left, "the one that came back, in whatever order, sits left again")
    XCTAssertEqual(seats[padB.id], .right)

    // a third Lightpad and another keyboard: no seat, and nothing is remembered of them
    seats = GlowStage.place([padA, keys, padB, padC, other], chosen: [:], found: &found)
    XCTAssertNil(seats[padC.id], "a third Lightpad has no seat: it plays the selected track")
    XCTAssertNil(seats[other.id], "any other keyboard plays the selected track until a person seats it")
    XCTAssertEqual(found.count, 2)

    // what a person chose holds: the other keyboard at the keys, the LUMI in no seat
    seats = GlowStage.place([padA, keys, other], chosen: [other.key: 1, keys.key: -1], found: &found)
    XCTAssertEqual(seats[other.id], .keys)
    XCTAssertNil(seats[keys.id], "a LUMI a person took out of its seat stays out")
    XCTAssertEqual(other.key, "name:KeyStep 37", "an instrument that tells no serial is remembered by its name")

    // a person puts the right one left: the one that was left by itself makes way
    seats = GlowStage.place([padA, padB], chosen: [padB.key: 0], found: &found)
    XCTAssertEqual(seats[padB.id], .left)
    XCTAssertEqual(seats[padA.id], .right, "the Lightpad that sat left only because it came first moves over")
    XCTAssertEqual(found[padA.key], 2)

    // two Lightpads that were each the left one when they were alone: together one of them moves right
    found = [padA.key: 0, padC.key: 0]
    seats = GlowStage.place([padA, padC], chosen: [:], found: &found)
    XCTAssertEqual(seats[padA.id], .left)
    XCTAssertEqual(seats[padC.id], .right)

    // blocks snapped together share a port: they sit where their keyboard sits, and nothing is remembered of the pads
    found = [:]
    let snapKeys = source(10, .lumi, port: 7, serial: "LKBTESTKEYS00001", shared: true)
    let snapLeft = source(11, .lightpad, port: 7, serial: "LPMTESTPAD00000A", shared: true)
    let snapRight = source(12, .lightpad, port: 7, serial: "LPMTESTPAD00000B", shared: true)
    seats = GlowStage.place([snapKeys, snapLeft, snapRight], chosen: [:], found: &found)
    XCTAssertEqual([seats[snapKeys.id], seats[snapLeft.id], seats[snapRight.id]], [.keys, .keys, .keys],
                   "three blocks on one port are one instrument for now: all at the keys")
    XCTAssertEqual(found, [:])
    // two Lightpads snapped to each other, no keyboard: one seat for both
    let pairA = source(20, .lightpad, port: 8, serial: "LPMTESTPAD00000A", shared: true)
    let pairB = source(21, .lightpad, port: 8, serial: "LPMTESTPAD00000B", shared: true)
    seats = GlowStage.place([pairA, pairB], chosen: [:], found: &found)
    XCTAssertEqual([seats[pairA.id], seats[pairB.id]], [.left, .left])
  }

  // MARK: the stage on an engine

  func testTheStagePlayedOnItsOwnSurfaces() {
    guard let engine = stageEngine() else { return XCTFail("no engine of three views opened") }
    let stage = GlowStage(engine: engine, keep: nil)
    var p = play(engine, stage)

    // a different instrument in each seat, as it comes
    XCTAssertEqual(p.strips.count, 4)
    XCTAssertEqual(p.strips.map { $0.title }, ["LEFT PAD", "KEYS", "RIGHT PAD", "EXTRA"])
    XCTAssertEqual(p.selected, 3, "the extra track is the selected one: what has no seat plays it")
    XCTAssertTrue(p.strips[0].kit, "the left pad comes with the kit")
    XCTAssertEqual(p.strips[0].side, 4)
    XCTAssertEqual(p.strips[0].notes.first, 36, "a kit's pads play from note 36")
    XCTAssertFalse(p.strips[1].kit)
    XCTAssertEqual(p.strips[1].side, 5)
    XCTAssertEqual(p.strips[1].fills.count, 25)
    XCTAssertEqual(p.strips[1].fills.first, 0xFF_FFFF, "the keys' grid starts on the key's root, white")
    XCTAssertFalse(p.strips[2].kit)
    XCTAssertEqual(Set(p.strips.map { $0.sound }).count, 4, "four different sounds on the four tracks")
    XCTAssertEqual(p.strips.map { $0.name.isEmpty }, [false, false, false, false])
    XCTAssertEqual(p.strips.map { $0.level }, GlowStage.start, "the keys start softer than the kit")
    XCTAssertLessThan(GlowStage.start[1], GlowStage.start[0])

    // each seat's surface plays its own track, whichever track is selected
    let drum = p.strips[0].notes[0], key = p.strips[1].notes[7], lead = p.strips[2].notes[12]
    stage.touch(.left, finger: 0, note: drum, on: true)
    stage.touch(.keys, finger: 0, note: key, on: true)
    stage.touch(.right, finger: 0, note: lead, on: true)
    p = play(engine, stage)
    XCTAssertEqual(p.selected, 3)
    XCTAssertEqual(p.strips[0].sounding, [drum], "the left surface's pad sounds on the left pad's track")
    XCTAssertEqual(p.strips[1].sounding, [key], "the keys' on the keys' track")
    XCTAssertEqual(p.strips[2].sounding, [lead], "the right surface's on the right pad's track")
    XCTAssertEqual(p.strips[3].sounding, [], "and nothing on the selected track, which nobody plays")
    XCTAssertTrue(p.strips[0].peak > 0 && p.strips[1].peak > 0 && p.strips[2].peak > 0, "all three are heard (\(p.strips.map { $0.peak }))")
    stage.touch(.left, finger: 0, note: drum, on: false)
    stage.touch(.keys, finger: 0, note: key, on: false)
    stage.touch(.right, finger: 0, note: lead, on: false)
    p = play(engine, stage, frames: 96_000)

    // mixed: a muted track is not heard, the others are
    stage.setMuted(true, track: 1)
    stage.setLevel(0.5, track: 2)
    stage.touch(.keys, finger: 1, note: key, on: true)
    stage.touch(.right, finger: 1, note: lead, on: true)
    p = play(engine, stage)
    XCTAssertTrue(p.strips[1].muted)
    XCTAssertTrue(p.strips[1].peak < 0.0001, "the keys muted: not heard (\(p.strips[1].peak))")
    XCTAssertTrue(p.strips[2].peak > 0)
    XCTAssertEqual(p.strips[2].level, 0.5)
    stage.touch(.keys, finger: 1, note: key, on: false)
    stage.touch(.right, finger: 1, note: lead, on: false)
    stage.setMuted(false, track: 1)
    p = play(engine, stage, frames: 96_000)

    // looped: the left pad's loop is laid while the keys play over it, and only the drums are in it
    stage.setTempo(240)                                  // (a bar a second)
    stage.setClick(3)                                    // (no click: a recording starts at once)
    stage.record(track: 0)
    p = play(engine, stage)
    XCTAssertEqual(p.strips[0].loop.state, .recording, "REC on the left pad: its loop is being laid")
    XCTAssertEqual(p.recording, 0)
    XCTAssertEqual(p.said, "LEFT PAD · RECORDING")
    for beat in 0..<3 {
      stage.touch(.left, finger: 2, note: drum + beat, on: true)
      stage.touch(.keys, finger: 2, note: key, on: true)
      play(engine, stage)
      stage.touch(.left, finger: 2, note: drum + beat, on: false)
      stage.touch(.keys, finger: 2, note: key, on: false)
      play(engine, stage, frames: 7200)
    }
    stage.record(track: 0)
    p = play(engine, stage, frames: 4 * 48_000)
    XCTAssertEqual(p.strips[0].loop.state, .playing, "REC again: it closes on its bar and goes round")
    XCTAssertTrue(p.strips[0].loop.bars >= 1 && p.strips[0].loop.layers == 1, "\(p.strips[0].loop)")
    XCTAssertEqual(p.strips[1].loop.state, .empty, "the keys have no loop: what they played over it is not in it")
    XCTAssertTrue(p.playing)
    var drums = 0, keysHeard = 0
    for _ in 0..<40 {
      p = play(engine, stage, frames: 2400)
      drums += p.strips[0].sounding.count
      keysHeard += p.strips[1].sounding.count
    }
    XCTAssertTrue(drums > 0, "the loop plays the drums with nobody's hands on them")
    XCTAssertEqual(keysHeard, 0, "and no key")
    stage.undo(track: 0)
    p = play(engine, stage)
    XCTAssertEqual(p.strips[0].loop.state, .empty, "its one layer taken off: no loop")
    stage.transport(play: false)
    p = play(engine, stage)
    XCTAssertFalse(p.playing)

    // another sound in a seat
    let kits = (0..<engine.builtinCount).filter { engine.soundIsKit($0) }
    XCTAssertTrue(kits.count >= 2)
    stage.setSound(kits[1], track: 0)
    p = play(engine, stage)
    XCTAssertEqual(p.strips[0].sound, kits[1])
    XCTAssertEqual(p.strips[0].name, engine.soundName(kits[1]))
  }

  func testWhatAStageKeeps() {
    let name = "stage.test.\(UUID().uuidString)"
    guard let keep = UserDefaults(suiteName: name) else { return XCTFail("no place to keep a stage's settings") }
    defer { keep.removePersistentDomain(forName: name) }
    let padA = source(1, .lightpad, port: 2, serial: "LPMTESTPAD00000A")
    let padB = source(2, .lightpad, port: 3, serial: "LPMTESTPAD00000B")
    var first: [Int] = []
    do {
      guard let engine = stageEngine() else { return XCTFail("no engine of three views opened") }
      let stage = GlowStage(engine: engine, keep: keep)
      first = play(engine, stage).strips.map { $0.sound }
      stage.update([padA, padB])
      XCTAssertEqual(stage.seats[padA.id], .left)
      stage.swapPads()
      XCTAssertEqual(stage.seats[padA.id], .right, "the pads changed places")
      XCTAssertEqual(stage.seats[padB.id], .left)
      stage.setLevel(0.25, track: 2)
      stage.setPan(-0.5, track: 0)
      stage.setPan(1, track: 2)
      stage.setLayout(3, seat: .right)
      stage.setMuted(true, track: 3)
      stage.setSound(first[1], track: 2)
      stage.setSound(engine.builtinCount + 1, track: 1, pack: "Made Up.zip/7")
    }
    guard let engine = stageEngine() else { return XCTFail("no engine of three views opened the second time") }
    let stage = GlowStage(engine: engine, keep: keep)
    let p = play(engine, stage)
    stage.update([padB, padA])
    XCTAssertEqual(stage.seats[padA.id], .right, "after a launch the pads are where they were put")
    XCTAssertEqual(stage.seats[padB.id], .left)
    XCTAssertEqual(p.strips[2].level, 0.25)
    XCTAssertEqual(p.strips.map { $0.pan }, [-0.5, 0, 1, 0], "each track is where it was put between the speakers")
    XCTAssertEqual(stage.layouts, [-1, -1, 3], "and the right pad's surface has the layout a person chose for it")
    XCTAssertEqual(p.strips.map { $0.muted }, [false, false, false, true])
    XCTAssertEqual(p.strips[2].sound, first[1], "the right pad has the sound it was given")
    XCTAssertEqual(p.strips[0].sound, first[0])
    XCTAssertEqual(p.strips[1].sound, first[1], "a track that had a pack's sound starts on its built-in one, until the library has the pack's")
    XCTAssertEqual(stage.packSounds, ["", "Made Up.zip/7", "", ""], "and the pack sound's id is there for the app to find it by")
  }

  /// Another song's players in place of these, and back; what a song says that makes no sense; and a new song's.
  func testAnotherSongsPlayers() throws {
    let name = "stage.test.\(UUID().uuidString)"
    let keep = try XCTUnwrap(UserDefaults(suiteName: name))
    defer { keep.removePersistentDomain(forName: name) }
    let engine = try XCTUnwrap(stageEngine()), stage = GlowStage(engine: engine, keep: keep), fresh = stage.fresh
    XCTAssertEqual(stage.kept, fresh, "a stage starts as a new song has it")
    let pad = source(1, .lightpad, port: 2, serial: "LPMTESTPAD00000A")
    stage.update([pad])
    stage.move(pad, to: .right)
    stage.setLayout(3, seat: .right)
    stage.setSound(fresh.sounds[1], track: 2)
    stage.setSound(engine.builtinCount + 1, track: 1, pack: "Made Up.zip/7")
    stage.setLevel(0.25, track: 2)
    stage.setPan(-0.5, track: 0)
    stage.setMuted(true, track: 3)
    let song = stage.kept, saved = try JSONEncoder().encode(song)
    stage.touch(.left, finger: 1, note: 40, on: true)
    XCTAssertFalse(play(engine, stage).strips[0].sounding.isEmpty)

    stage.wear(fresh)
    var p = play(engine, stage)
    XCTAssertEqual(stage.kept, fresh)
    XCTAssertEqual(p.strips.map { $0.sound }, fresh.sounds)
    XCTAssertEqual(p.strips.map { $0.level }, GlowStage.start)
    XCTAssertEqual(p.strips.map { $0.pan }, [0, 0, 0, 0])
    XCTAssertFalse(p.strips.contains { $0.muted })
    XCTAssertEqual(stage.seats[pad.id], .right, "who sits where is not the song's")
    XCTAssertEqual(stage.layouts[2], 3)
    for _ in 0..<40 { p = play(engine, stage) }
    XCTAssertTrue(p.strips[0].sounding.isEmpty, "a note of the old song sounds on")

    stage.wear(try JSONDecoder().decode(GlowStage.Kept.self, from: saved))
    p = play(engine, stage)
    XCTAssertEqual(stage.kept, song, "and the first one is back")
    XCTAssertEqual(p.strips.map { $0.sound }, song.sounds, "the pack's sound is still to come")
    XCTAssertEqual(p.strips.map { $0.muted }, [false, false, false, true])
    XCTAssertEqual(GlowStage(engine: engine, keep: keep).kept, song, "also after a launch")

    var odd = song
    (odd.sounds, odd.packs, odd.levels, odd.pans, odd.muted) = ([-3, 9999], [], [7, .nan, 0.5], [.infinity], [])
    stage.wear(odd)
    XCTAssertEqual(stage.kept.sounds, fresh.sounds)
    XCTAssertEqual(stage.kept.packs, fresh.packs)
    XCTAssertEqual(stage.kept.levels, [1, fresh.levels[1], 0.5, fresh.levels[3]])
    XCTAssertEqual(stage.kept.pans, fresh.pans)
    XCTAssertEqual(stage.kept.muted, fresh.muted)
    stage.wear(try JSONDecoder().decode(GlowStage.Kept.self, from: Data(#"{"sounds":[2,2,2,2]}"#.utf8)))
    XCTAssertEqual(stage.kept.sounds, [2, 2, 2, 2], "a song of another build, that says no more than that")
    XCTAssertEqual(stage.kept.levels, fresh.levels)
  }

  /// A player's second sound: the one that is up is what the screens see and the mixer sets, both are kept, and an empty place
  /// changes nothing.
  func testAPlayersSecondSound() throws {
    let name = "stage.test.\(UUID().uuidString)"
    let keep = try XCTUnwrap(UserDefaults(suiteName: name))
    defer { keep.removePersistentDomain(forName: name) }
    let engine = try XCTUnwrap(stageEngine()), stage = GlowStage(engine: engine, keep: keep), first = stage.fresh.sounds[1]
    let plain = try JSONEncoder().encode(stage.kept)
    XCTAssertFalse(String(decoding: plain, as: UTF8.self).contains("seconds"), "a song without one is written as ever")
    stage.flip(track: 1)
    var p = play(engine, stage)
    XCTAssertTrue(p.strips[1].atSecond && !p.strips[1].hasSecond && !p.strips[1].second)
    XCTAssertEqual(p.strips[1].sound, first, "nothing is there yet: the fingers play the first")
    stage.setLevel(0.6, track: 1)
    stage.setSound(5, track: 1, second: true)
    stage.setLevel(0.25, track: 1)
    stage.setPan(0.5, track: 1)
    engine.set(GS_NOW_MACRO, 1 | 2 << 2, 0.75)
    p = play(engine, stage)
    XCTAssertTrue(p.strips[1].second)
    XCTAssertEqual([p.strips[1].sound, Int(engine.get(GS_SOUND, 1))], [5, first])
    XCTAssertEqual(p.strips[1].name, engine.soundName(5))
    XCTAssertEqual([p.strips[1].level, p.strips[1].pan], [0.25, 0.5])
    XCTAssertEqual(stage.second(1), GlowStage.Second(sound: 5, level: 0.25, pan: 0.5, knobs: [0.5, 0.5, 0.75]))
    XCTAssertEqual(engine.get(GS_MACRO, 1 | 2 << 2), 0.5)
    stage.flip(track: 1)
    p = play(engine, stage)
    XCTAssertEqual(p.strips[1].sound, first)
    XCTAssertEqual([p.strips[1].level, p.strips[1].pan], [0.6, 0])
    // a pack's, which the app has not decoded yet
    stage.setSound(engine.builtinCount + 1, track: 2, pack: "Made Up.zip/7", second: true)
    XCTAssertEqual(stage.pack(2, second: true), "Made Up.zip/7")
    stage.flip(track: 1)
    stage.keepSeconds()
    let song = stage.kept, saved = try JSONEncoder().encode(song)

    stage.wear(song)      // (that keeps every player, also what was never changed)
    let again = GlowStage(engine: engine, keep: keep)
    XCTAssertEqual(again.kept, song, "after a launch")
    XCTAssertFalse(again.isUp(1), "at the first")
    XCTAssertTrue(again.hasSecond(2))
    again.flip(track: 2)
    XCTAssertFalse(again.isUp(2), "a pack's that is on its way is not played yet")

    stage.wear(try JSONDecoder().decode(GlowStage.Kept.self, from: plain))
    p = play(engine, stage)
    XCTAssertEqual(stage.kept, stage.fresh)
    XCTAssertFalse(p.strips.contains { $0.hasSecond || $0.atSecond }, "a song from before: one sound each, in the first place")
    XCTAssertEqual(engine.get(GS_TWO_SOUND, 1), -1)
    stage.wear(try JSONDecoder().decode(GlowStage.Kept.self, from: saved))
    XCTAssertEqual(stage.kept, song)
    XCTAssertFalse(stage.isUp(1))
    XCTAssertEqual(engine.get(GS_TWO_SOUND, 1), 5)
    var odd = song
    odd.seconds = [GlowStage.Second(sound: 9999), GlowStage.Second(sound: 5, level: .nan), GlowStage.Second(sound: 5, knobs: [])]
    stage.wear(odd)
    XCTAssertNil(stage.kept.seconds, "what makes no sense is none")
    stage.wear(song)
    let out = try XCTUnwrap(stage.second(1))
    stage.takeOutSecond(track: 1)
    XCTAssertFalse(stage.hasSecond(1))
    XCTAssertEqual(engine.get(GS_TWO_SOUND, 1), -1)
    stage.putBack(out, track: 1)
    XCTAssertEqual(stage.kept, song, "back as it was, with its level and its knobs")
    XCTAssertEqual(engine.get(GS_TWO_SOUND, 1), 5)
  }

  func testOneRecButtonForWhoeverPlayedLast() {
    guard let engine = stageEngine() else { return XCTFail("no engine of three views opened") }
    let stage = GlowStage(engine: engine, keep: nil)
    var p = play(engine, stage)
    XCTAssertEqual(p.playedLast, -1, "nobody has played yet")
    XCTAssertEqual(p.recordTrack, 3, "so one REC button for the whole stage means the selected track")
    let drum = p.strips[0].notes[0], key = p.strips[1].notes[7]
    stage.setTempo(240)                                  // (a bar a second)
    stage.setClick(3)                                    // (no click: a recording starts at once)

    // a key: the keys played last, and the one button lays the keys' loop
    stage.touch(.keys, finger: 0, note: key, on: true)
    p = play(engine, stage)
    XCTAssertEqual(p.playedLast, 1)
    XCTAssertEqual(p.live.playedLast, 1)
    XCTAssertEqual(p.still.playedLast, -1, "(who played last moves with every note: the picture that stands leaves it out)")
    XCTAssertEqual(p.recordTrack, 1)
    XCTAssertEqual(p.live.recordTrack, 1, "the picture that moves says which track the one button means")
    XCTAssertEqual(p.still.recordTrack, 3, "(the one that stands knows only the selected track)")
    stage.touch(.keys, finger: 0, note: key, on: false)
    play(engine, stage)
    XCTAssertEqual(stage.record(), 1, "REC from the one button is for the keys")
    p = play(engine, stage)                              // a tenth of a bar into the take
    XCTAssertEqual(p.recording, 1)
    XCTAssertEqual(p.strips[1].loop.state, .recording)
    XCTAssertEqual(p.strips[1].loop.bar, 1, "a first take counts its bars from 1")
    XCTAssertEqual(p.bar, 1)
    XCTAssertEqual(p.strips[1].loop.closesAt, 0, "REC has not said yet where it closes")
    XCTAssertNil(p.strips[1].loop.barsLeft)
    XCTAssertNil(p.next)
    stage.touch(.keys, finger: 0, note: key, on: true)
    play(engine, stage)
    stage.touch(.keys, finger: 0, note: key, on: false)
    p = play(engine, stage, frames: 52_800)              // 1.3 bars
    XCTAssertEqual(p.strips[1].loop.bar, 2, "a bar later it is in its second")
    XCTAssertEqual(p.live.bars, [0, 2, 0, 0])
    XCTAssertEqual(p.still.strips[1].loop.bar, 0, "(nor is the bar in the picture that stands)")

    // the left pad is played meanwhile: it played last, but the one button means the take that runs
    stage.touch(.left, finger: 0, note: drum, on: true)
    p = play(engine, stage)                              // 1.4
    stage.touch(.left, finger: 0, note: drum, on: false)
    XCTAssertEqual(p.playedLast, 0)
    XCTAssertEqual(p.recordTrack, 1, "while the keys' loop is being laid REC closes it, whoever played last")
    XCTAssertEqual(p.live.recordTrack, 1)
    p = play(engine, stage, frames: 14_400)              // 1.7
    XCTAssertEqual(p.strips[1].loop.closesNow, 2, "REC now would close the take on the nearest bar line, the end of its second bar")
    XCTAssertEqual(p.strips[1].loop.closesAlone, 8, "left alone, the stage's first loop closes by itself after eight bars")
    XCTAssertEqual(p.strips[1].loop.closesAt, 0, "(nothing is decided yet)")
    XCTAssertEqual(p.firstBars, 0, "(and there is no loop yet)")

    // REC for the left pad (its own side button, say): the keys' take is told to close, and the left pad's begins
    // where it does, with no second press
    stage.record(track: 0)
    p = play(engine, stage, frames: 480)
    XCTAssertEqual(p.next, GlowStage.Next(closing: 1, asked: 0, was: .recording), "REC for the left pad while the keys' take runs: the picture says who closes and who is next")
    XCTAssertEqual(p.recording, 1, "the keys' take runs on to its bar line")
    XCTAssertEqual(p.strips[1].loop.closesAt, 2, "which is the end of its second bar, the nearest")
    XCTAssertEqual(p.strips[1].loop.closesNow, 2)
    XCTAssertEqual(p.strips[1].loop.bar, 2)
    XCTAssertEqual(p.strips[1].loop.barsLeft, 0, "it is in its last bar")
    XCTAssertEqual(p.still.strips[1].loop.barsLeft(in: p.live.bars[1]), 0, "the picture that stands has where it closes, the one that moves the bar")
    XCTAssertEqual(p.still.strips[1].loop.barsLeft(in: 1), 1)
    XCTAssertEqual(p.still.next, p.next, "the picture that stands has the hand-over too")
    XCTAssertEqual(p.said, "KEYS · CLOSES AT 2 BARS")
    XCTAssertEqual(p.next.map(GlowStage.said), "KEYS closes on its bar line: then LEFT PAD is laid")
    XCTAssertEqual(p.strips[0].loop.state, .empty, "the left pad's take has not begun")
    XCTAssertEqual(p.recordTrack, 1, "(the one button still means the take that runs)")
    p = play(engine, stage, frames: 24_000)              // 2.21: past the bar line
    XCTAssertEqual(p.strips[1].loop.state, .playing)
    XCTAssertEqual(p.strips[1].loop.bars, 2)
    XCTAssertEqual(p.recording, 0, "on the keys' bar line the left pad's take began by itself")
    XCTAssertEqual(p.strips[0].loop.state, .recording)
    XCTAssertNil(p.next, "the hand-over is done")
    XCTAssertEqual(p.said, "LEFT PAD · RECORDING")
    XCTAssertEqual(p.firstBars, 2, "the first loop has two bars: every loop goes round in 2, 4, 8 or 16")
    XCTAssertEqual(p.strips[0].loop.closesNow, 2, "so REC now would close the left pad's take at two bars")
    XCTAssertEqual(p.strips[0].loop.closesAlone, 16, "and left alone it closes after eight times the first loop's bars")
    XCTAssertEqual(p.strips[0].loop.closesAt, 0)
    XCTAssertEqual(p.strips[1].loop.closesNow, 0, "(those are a take's numbers: a loop that goes round has none)")
    XCTAssertEqual(p.strips[1].loop.closesAlone, 0)
    XCTAssertEqual(p.strips[1].loop.bar, 1, "the loop that goes round is in its first bar")
    XCTAssertNil(p.strips[1].loop.barsLeft, "(bars left are a first take's)")
    XCTAssertEqual(p.strips[0].loop.bar, 1)
    XCTAssertEqual(p.bar, 1, "while a first take is laid the clock's bar is the take's")
    XCTAssertEqual(p.recordTrack, 0, "the one button means the take that runs now")

    // the keys are played meanwhile: they played last, but the one button closes the left pad's take
    stage.touch(.keys, finger: 0, note: key, on: true)
    play(engine, stage)                                  // 2.31
    stage.touch(.keys, finger: 0, note: key, on: false)
    p = play(engine, stage, frames: 43_200)              // 3.21: 1.21 bars into the left pad's take
    XCTAssertEqual(p.playedLast, 1)
    XCTAssertEqual(p.strips[0].loop.bar, 2)
    XCTAssertEqual(p.strips[1].loop.bar, 2, "a bar later the keys' loop is in its second, of two")
    XCTAssertEqual(stage.record(), 0, "REC from the one button is for the take that runs")
    p = play(engine, stage)                              // 3.31
    XCTAssertEqual(p.strips[0].loop.closesAt, 2)
    XCTAssertEqual(p.strips[0].loop.barsLeft, 0)
    XCTAssertNil(p.next, "REC for the track that is being laid hands nothing over")
    p = play(engine, stage, frames: 38_400)              // 4.11: past its bar line
    XCTAssertEqual(p.recording, -1, "it closed, and nothing else began: nobody asked")
    XCTAssertEqual(p.strips[0].loop.state, .playing)
    XCTAssertEqual(p.strips[0].loop.bars, 2)
    XCTAssertEqual(p.bar, 1, "the clock's bar is the longest loop's")
    XCTAssertEqual(p.recordTrack, 1, "nothing is being laid: the one button means the keys, which played last")
  }

  func testRecForOneTrackWhileAnotherIsBeingLaid() {
    guard let engine = stageEngine() else { return XCTFail("no engine of three views opened") }
    let stage = GlowStage(engine: engine, keep: nil)
    var p = play(engine, stage)
    let lead = p.strips[2].notes[12], key = p.strips[1].notes[7]
    stage.setTempo(240)                                  // (a bar a second)

    // with the click on, the first loop is counted in: REC for another track meanwhile moves the count-in to it
    stage.setClick(0)
    stage.record(track: 1)
    p = play(engine, stage)
    XCTAssertEqual(p.strips[1].loop.state, .armed)
    XCTAssertEqual(p.recording, 1)
    XCTAssertEqual(p.countIn, 4, "four beats of count-in to go")
    p = play(engine, stage, frames: 24_000)
    XCTAssertEqual(p.countIn, 2, "half of it is over")
    stage.record(track: 2)
    p = play(engine, stage)
    XCTAssertEqual(p.recording, 2, "the right pad is counted in instead")
    XCTAssertEqual(p.strips.map { $0.loop.state }, [.empty, .empty, .armed, .empty])
    XCTAssertEqual(p.countIn, 4, "from the top: a whole bar of clicks")
    XCTAssertEqual(p.said, "RIGHT PAD · COUNT-IN")
    XCTAssertNil(p.next, "nothing is handed over: no loop was being laid yet")
    p = play(engine, stage, frames: 48_000)              // the bar of count-in is over: 0.1 bars into the take
    XCTAssertEqual(p.strips[2].loop.state, .recording)
    XCTAssertEqual(p.countIn, 0)
    stage.touch(.right, finger: 0, note: lead, on: true)
    play(engine, stage)
    stage.touch(.right, finger: 0, note: lead, on: false)
    play(engine, stage, frames: 33_600)                  // 0.9
    stage.record(track: 2)
    p = play(engine, stage, frames: 9_600)               // 1.1
    XCTAssertEqual(p.strips[2].loop.state, .playing, "REC for the track that is being laid closes it")
    XCTAssertEqual(p.strips[2].loop.bars, 1)
    XCTAssertEqual(p.recording, -1)
    XCTAssertNil(p.next, "and nothing is handed over: nobody else asked")
    XCTAssertEqual(p.firstBars, 1)

    // a layer over it, and REC for the keys meanwhile: the layer is laid on to the next bar line, and there the
    // keys' take begins
    stage.record(track: 2)
    p = play(engine, stage)                              // 1.2
    XCTAssertEqual(p.strips[2].loop.state, .layering)
    XCTAssertEqual(p.strips[2].loop.closesNow, 0, "(a layer has no bars of its own)")
    stage.touch(.right, finger: 0, note: lead + 2, on: true)
    play(engine, stage)
    stage.touch(.right, finger: 0, note: lead + 2, on: false)
    play(engine, stage)                                  // 1.4
    stage.record(track: 1)
    p = play(engine, stage)                              // 1.5
    XCTAssertEqual(p.next, GlowStage.Next(closing: 2, asked: 1, was: .layering), "the picture says whose layer closes and who is next")
    XCTAssertEqual(p.said, "RIGHT PAD · CLOSES ON THE BAR LINE")
    XCTAssertEqual(p.next.map(GlowStage.said), "RIGHT PAD layer closes on the bar line: then KEYS is laid")
    XCTAssertEqual(p.strips[2].loop.state, .layering, "the layer is still being laid")
    XCTAssertEqual(p.recording, 2)
    XCTAssertEqual(p.strips[1].loop.state, .empty)
    p = play(engine, stage, frames: 33_600)              // 2.2: past the bar line
    XCTAssertEqual(p.strips[2].loop.state, .playing, "on the bar line the layer closed")
    XCTAssertEqual(p.strips[2].loop.layers, 2)
    XCTAssertEqual(p.recording, 1, "and the keys' take began there, by itself")
    XCTAssertEqual(p.strips[1].loop.state, .recording)
    XCTAssertEqual(p.strips[1].loop.bar, 1)
    XCTAssertNil(p.next)
    XCTAssertEqual(p.strips[1].loop.closesNow, 1, "a later take closes on the first loop's bars or 2, 4 or 8 times as many: now the nearest is one bar")
    XCTAssertEqual(p.strips[1].loop.closesAlone, 8)

    // REC for the left pad while the keys' take runs, and REC for it once more: the hand-over is called off. The
    // keys' take still closes on its bar line, as REC said, and nothing begins there.
    stage.touch(.keys, finger: 0, note: key, on: true)
    play(engine, stage)                                  // 2.3
    stage.touch(.keys, finger: 0, note: key, on: false)
    stage.record(track: 0)
    p = play(engine, stage)                              // 2.4
    XCTAssertEqual(p.next, GlowStage.Next(closing: 1, asked: 0, was: .recording))
    XCTAssertEqual(p.strips[1].loop.closesAt, 1)
    XCTAssertEqual(p.said, "KEYS · CLOSES AT 1 BAR")
    stage.record(track: 0)
    p = play(engine, stage)                              // 2.5
    XCTAssertNil(p.next, "REC once more for the track that asked calls the hand-over off")
    XCTAssertEqual(p.said, "LEFT PAD · CALLED OFF")
    XCTAssertEqual(p.recording, 1)
    XCTAssertEqual(p.strips[1].loop.closesAt, 1, "the keys' take still closes on its bar line")
    p = play(engine, stage, frames: 38_400)              // 3.3
    XCTAssertEqual(p.recording, -1, "and nothing begins there")
    XCTAssertEqual(p.strips[1].loop.state, .playing)
    XCTAssertEqual(p.strips[1].loop.bars, 1)
    XCTAssertEqual(p.strips[0].loop.state, .empty)

    // REC for another track when the take is already past the bars it would close on: it closes at once (what
    // was laid past the bar line goes round to the top), and the other's take begins at once
    stage.record(track: 0)
    p = play(engine, stage, frames: 62_400)              // 1.3 bars into the left pad's take
    XCTAssertEqual(p.strips[0].loop.state, .recording)
    XCTAssertEqual(p.strips[0].loop.bar, 2)
    XCTAssertEqual(p.strips[0].loop.closesNow, 1, "in its second bar, the nearest of 1, 2, 4 and 8 is still one bar")
    stage.record(track: 3)
    p = play(engine, stage)
    XCTAssertEqual(p.strips[0].loop.state, .playing)
    XCTAssertEqual(p.strips[0].loop.bars, 1)
    XCTAssertEqual(p.recording, 3, "the take that was past its bars closed at once, and the fourth track's began")
    XCTAssertEqual(p.strips[3].loop.state, .recording)
    XCTAssertNil(p.next)

    // the loops are stopped while a hand-over waits: what is being laid closes as REC would close it, and the
    // other's layer does not begin
    stage.record(track: 2)
    p = play(engine, stage)
    XCTAssertEqual(p.next, GlowStage.Next(closing: 3, asked: 2, was: .recording))
    stage.transport(play: false)
    p = play(engine, stage)
    XCTAssertNil(p.next, "the loops stop: nothing is handed over any more")
    XCTAssertEqual(p.recording, -1)
    XCTAssertEqual(p.strips[3].loop.bars, 1, "the take that was laid is a loop")
    XCTAssertEqual(p.strips[2].loop.layers, 2, "and no layer was begun over the right pad's")
    stage.transport(play: true)
    p = play(engine, stage, frames: 96_000)
    XCTAssertEqual(p.recording, -1, "nor does one begin when the loops play again")
    XCTAssertNil(p.next)

    // a layer that is handed over is called off with UNDO: the hand-over goes with it
    stage.record(track: 2)
    play(engine, stage)
    stage.touch(.right, finger: 0, note: lead + 4, on: true)
    play(engine, stage)
    stage.touch(.right, finger: 0, note: lead + 4, on: false)
    stage.record(track: 0)
    p = play(engine, stage, frames: 480)
    XCTAssertEqual(p.next, GlowStage.Next(closing: 2, asked: 0, was: .layering))
    stage.undo(track: 2)
    p = play(engine, stage, frames: 480)
    XCTAssertNil(p.next)
    XCTAssertEqual(p.recording, -1)
    p = play(engine, stage, frames: 96_000)
    XCTAssertEqual(p.strips[2].loop.layers, 2, "the layer was called off")
    XCTAssertEqual(p.strips[0].loop.layers, 1, "and none begun over the left pad's loop")
    XCTAssertEqual(p.recording, -1)

    // A take that closed by itself a moment before REC came for another track (here: eight bars went by with no
    // picture read): the engine lays the other track's loop, and the picture says nothing of a hand-over.
    stage.clearAll()
    stage.setClick(3)
    p = play(engine, stage)
    XCTAssertEqual(p.firstBars, 0, "(every loop is gone: the next one sets the bars)")
    stage.record(track: 1)
    p = play(engine, stage)
    XCTAssertEqual(p.recording, 1)
    XCTAssertEqual(p.strips[1].loop.closesAlone, 8)
    render(engine, frames: 8 * 48_000 + 9_600)
    stage.record(track: 0)
    p = play(engine, stage)
    XCTAssertEqual(p.strips[1].loop.state, .playing, "left alone, the stage's first loop closed by itself")
    XCTAssertEqual(p.strips[1].loop.bars, 8, "after eight bars")
    XCTAssertEqual(p.recording, 0, "so REC for the left pad laid the left pad's loop")
    XCTAssertNil(p.next, "and nothing waits to be handed over")
    XCTAssertEqual(p.strips[0].loop.closesAlone, 64)

    // REC for the layer's own track while the layer is handed over closes the layer there and then. From that
    // moment it is not being laid, so the picture tells of no hand-over from it.
    stage.undo(track: 0)                                 // (the left pad's take is called off)
    stage.record(track: 1)
    p = play(engine, stage)
    XCTAssertEqual(p.strips[1].loop.state, .layering)
    stage.touch(.keys, finger: 0, note: key, on: true)
    play(engine, stage)
    stage.touch(.keys, finger: 0, note: key, on: false)
    stage.record(track: 2)
    p = play(engine, stage, frames: 480)
    XCTAssertEqual(p.next, GlowStage.Next(closing: 1, asked: 2, was: .layering))
    stage.record(track: 1)
    p = play(engine, stage, frames: 480)
    XCTAssertEqual(p.strips[1].loop.state, .playing)
    XCTAssertEqual(p.strips[1].loop.layers, 2)
    XCTAssertNil(p.next)
  }

  func testTwelveLoopsATrackAndKeepThat() {
    guard let engine = stageEngine() else { return XCTFail("no engine of three views opened") }
    let stage = GlowStage(engine: engine, keep: nil)
    // (every picture taken here is looked at twice: the slot a track is at has the bars the track's loop has, which
    // the picture says in another place)
    @discardableResult
    func look(frames: Int = 4800, line: UInt = #line) -> GlowStage.Picture {
      let p = play(engine, stage, frames: frames)
      for s in p.strips { XCTAssertEqual(s.slots.bars[s.slots.at], s.loop.bars, "\(s.track): its slot and its loop", line: line) }
      return p
    }
    var p = look()
    let drum = p.strips[0].notes[0], key = p.strips[1].notes[7], lead = p.strips[2].notes[12]
    let none = [Int](repeating: 0, count: GlowStage.slots)
    stage.setTempo(240)                                  // (a bar a second)
    stage.setClick(3)                                    // (no click: a recording starts at once)
    XCTAssertEqual(p.strips.map { $0.slots.at }, [0, 0, 0, 0], "every track is at its first slot")
    XCTAssertEqual(p.strips.map { $0.slots.bars }, [none, none, none, none], "and all twelve of each are empty")
    XCTAssertNil(p.strips[1].slots.playing)
    XCTAssertEqual(p.strips[1].slots.free, 0)

    // a loop of one bar on the keys: it is in the slot the keys are at
    stage.record(track: 1)
    play(engine, stage)                                  // 0.1
    stage.touch(.keys, finger: 0, note: key, on: true)
    play(engine, stage)
    stage.touch(.keys, finger: 0, note: key, on: false)
    play(engine, stage, frames: 33_600)                  // 0.9
    stage.record(track: 1)
    p = look(frames: 9_600)               // 1.1
    XCTAssertEqual(p.strips[1].loop.state, .playing)
    XCTAssertEqual(p.strips[1].slots.bars[0], 1)
    XCTAssertEqual(p.strips[1].slots.playing, 0)
    XCTAssertEqual(p.strips[1].slots.free, 1, "what is kept next would go to the next empty slot")
    XCTAssertNil(p.strips[1].slots.queued)
    XCTAssertNil(p.beatsToSwitch)

    // its fourth slot is asked for: it comes in on the next bar line, and the picture counts the beats to it
    stage.queue(track: 1, slot: 3)
    p = look()                              // 1.2
    XCTAssertEqual(p.strips[1].slots.queued, 3)
    XCTAssertEqual(p.strips[1].slots.at, 0, "until the bar line the keys play on")
    XCTAssertEqual(p.strips[1].loop.state, .playing)
    XCTAssertEqual(p.beatsToSwitch ?? -1, 3.2, accuracy: 0.15, "the bar line is 0.8 bars away")
    XCTAssertEqual(p.live.beatsToSwitch, p.beatsToSwitch, "the picture that moves has the beats")
    XCTAssertNil(p.still.beatsToSwitch, "the one that stands says only that a slot is queued")
    XCTAssertEqual(p.still.strips[1].slots.queued, 3)
    p = look(frames: 43_200)              // 2.1: past the bar line
    XCTAssertEqual(p.strips[1].slots.at, 3)
    XCTAssertNil(p.strips[1].slots.queued)
    XCTAssertNil(p.beatsToSwitch)
    XCTAssertEqual(p.strips[1].loop.state, .empty, "an empty slot: the keys are quiet there, ready for REC")
    XCTAssertEqual(p.strips[1].slots.bars[0], 1, "the loop waits in its slot as it is")
    XCTAssertNil(p.strips[1].slots.playing)
    XCTAssertEqual(p.strips[1].slots.free, 3)
    XCTAssertEqual(p.firstBars, 1, "(a loop is still kept: the bars it set stay)")

    // REC lays into the slot the keys are at now
    stage.record(track: 1)
    play(engine, stage)
    stage.touch(.keys, finger: 0, note: key + 2, on: true)
    play(engine, stage)
    stage.touch(.keys, finger: 0, note: key + 2, on: false)
    stage.record(track: 1)
    p = look(frames: 57_600)              // 3.5: it closed a bar after it began
    XCTAssertEqual(p.strips[1].loop.state, .playing)
    XCTAssertEqual(p.strips[1].slots.playing, 3)
    XCTAssertEqual(p.strips[1].slots.bars[3], 1)
    XCTAssertEqual(p.strips[1].slots.bars[0], 1)
    XCTAssertEqual(p.strips[1].slots.free, 4)

    // the first slot again, and asked for once more before the bar line: the switch is called off
    stage.queue(track: 1, slot: 0)
    p = look(frames: 480)
    XCTAssertEqual(p.strips[1].slots.queued, 0)
    stage.queue(track: 1, slot: 0)
    p = look(frames: 480)
    XCTAssertNil(p.strips[1].slots.queued, "the queued slot asked for again: no switch waits")
    stage.queue(track: 1, slot: 0)
    p = look(frames: 480)
    XCTAssertEqual(p.strips[1].slots.queued, 0)
    stage.queue(track: 1, slot: 3)
    p = look(frames: 480)
    XCTAssertNil(p.strips[1].slots.queued, "nor when the slot the track is at is asked for")
    // (asked for twice before the next picture is taken: the stage knows what it has asked for itself)
    stage.queue(track: 1, slot: 0)
    stage.queue(track: 1, slot: 0)
    p = look(frames: 480)
    XCTAssertNil(p.strips[1].slots.queued, "on, and off again, though no picture came between")
    stage.queueSet(0)
    stage.queue(track: 1, slot: 0)
    p = look(frames: 480)
    XCTAssertNil(p.strips[1].slots.queued, "nor after a set was asked for")
    stage.queue(track: 1, slot: 0, again: false)
    stage.queue(track: 1, slot: 0, again: false)
    p = look(frames: 480)
    XCTAssertEqual(p.strips[1].slots.queued, 0, "asked for plainly, however often, it stays asked for")
    stage.queue(track: 1, slot: 0)
    p = look(frames: 480)
    XCTAssertNil(p.strips[1].slots.queued, "(and a tap calls it off)")
    p = look(frames: 48_000)              // 4.56
    XCTAssertEqual(p.strips[1].slots.at, 3, "past the bar line the keys are where they were")
    XCTAssertEqual(p.strips[1].loop.state, .playing)

    // a loop for the right pad too, which then goes to an empty slot of its own
    stage.record(track: 2)
    play(engine, stage)
    stage.touch(.right, finger: 0, note: lead, on: true)
    play(engine, stage)
    stage.touch(.right, finger: 0, note: lead, on: false)
    stage.record(track: 2)
    p = look(frames: 57_600)
    XCTAssertEqual(p.strips[2].slots.bars[0], 1)
    stage.queue(track: 2, slot: 5)
    p = look(frames: 48_000)
    XCTAssertEqual(p.strips.map { $0.slots.at }, [0, 3, 5, 0])
    XCTAssertEqual(p.strips[2].loop.state, .empty)

    // one slot on every track, on one bar line: the tracks that have a loop in it go there, the others play on
    stage.queueSet(0)
    p = look(frames: 480)
    XCTAssertEqual(p.strips.map { $0.slots.queued }, [nil, 0, 0, nil], "the keys and the right pad have a loop in their first slot")
    p = look(frames: 48_000)
    XCTAssertEqual(p.strips.map { $0.slots.at }, [0, 0, 0, 0])
    XCTAssertEqual(p.strips.map { $0.loop.state }, [.empty, .playing, .playing, .empty])
    stage.queueSet(3)
    p = look(frames: 480)
    XCTAssertEqual(p.strips.map { $0.slots.queued }, [nil, 3, nil, nil], "only the keys have a loop in their fourth")
    p = look(frames: 48_000)
    XCTAssertEqual(p.strips.map { $0.slots.at }, [0, 3, 0, 0], "the right pad plays on with what it has")
    XCTAssertEqual(p.strips.map { $0.loop.state }, [.empty, .playing, .playing, .empty])

    // a slot asked for on a track that is being laid waits until that has closed: the bar lines before pass it
    // by, no beats are counted for it, and nothing played there can be kept (REC has it)
    stage.record(track: 2)                               // (a layer over the right pad's loop)
    p = look(frames: 480)
    XCTAssertEqual(p.strips[2].loop.state, .layering)
    stage.queue(track: 2, slot: 5)
    p = look(frames: 480)
    XCTAssertEqual(p.strips[2].slots.queued, 5)
    XCTAssertTrue(p.strips[2].switchWaits)
    XCTAssertNil(p.beatsToSwitch, "nothing comes in on the next bar line")
    XCTAssertNil(stage.keep(track: 2), "a track that is being laid keeps nothing")
    p = look(frames: 480)
    XCTAssertEqual(p.said, "RIGHT PAD · NOTHING PLAYED")
    p = look(frames: 57_600)              // (a bar line and more)
    XCTAssertEqual(p.strips[2].slots.at, 0, "the right pad is still being laid where it was")
    XCTAssertEqual(p.strips[2].slots.queued, 5)
    XCTAssertEqual(p.strips[2].loop.state, .layering)
    stage.queue(track: 1, slot: 0)                       // (the keys meanwhile go on the bar line, as ever)
    p = look(frames: 480)
    XCTAssertFalse(p.strips[1].switchWaits)
    XCTAssertNotNil(p.beatsToSwitch, "the beats are counted for the keys")
    p = look(frames: 48_000)
    XCTAssertEqual(p.strips.map { $0.slots.at }, [0, 0, 0, 0], "the keys went, the right pad stayed")
    XCTAssertEqual(p.strips[2].slots.queued, 5)
    XCTAssertNil(p.beatsToSwitch)
    stage.record(track: 2)                               // the layer closes
    p = look(frames: 480)
    XCTAssertEqual(p.strips[2].loop.state, .playing)
    XCTAssertFalse(p.strips[2].switchWaits)
    XCTAssertNotNil(p.beatsToSwitch, "now the right pad's slot comes in on the bar line")
    p = look(frames: 48_000)
    XCTAssertEqual(p.strips.map { $0.slots.at }, [0, 0, 5, 0])
    XCTAssertEqual(p.strips[2].loop.state, .empty)

    // the loops are stopped: a slot comes in at once
    stage.transport(play: false)
    play(engine, stage)
    stage.queue(track: 1, slot: 3)
    p = look(frames: 480)
    XCTAssertEqual(p.strips[1].slots.at, 3, "with the clock standing the slot is in at once")
    XCTAssertNil(p.strips[1].slots.queued)
    XCTAssertNil(p.beatsToSwitch)

    // CLEAR takes the loop of the slot a track is at, CLEAR ALL every loop of every slot
    stage.clear(track: 1)
    p = look()
    XCTAssertEqual(p.strips[1].slots.bars[3], 0)
    XCTAssertEqual(p.strips[1].slots.bars[0], 1, "the keys' other loop stays in its slot")
    // (every loop is cleared while a switch waits, and the track is sent to its first slot in the same breath, as
    // a screen's "clear everything" does: the switch that waited went with the loops, so this one is a new ask)
    stage.queue(track: 1, slot: 0)
    stage.transport(play: true)
    stage.queue(track: 1, slot: 3)
    p = look(frames: 52_800)
    XCTAssertEqual(p.strips[1].slots.at, 3)
    XCTAssertTrue(p.playing)
    stage.queue(track: 1, slot: 0)
    p = look(frames: 480)
    XCTAssertEqual(p.strips[1].slots.queued, 0)
    stage.clearAll()
    stage.queue(track: 1, slot: 0)
    p = look()
    XCTAssertEqual(p.strips[1].slots.at, 0, "the keys are at their first slot again")
    XCTAssertEqual(p.strips.map { $0.slots.bars }, [none, none, none, none])
    XCTAssertEqual(p.firstBars, 0)
    XCTAssertFalse(p.playing)

    // "Keep that": what was just played on the left pad becomes a loop, though REC was never pressed. The slot the
    // left pad is at is empty, so the loop goes there and plays on at once: the clock, which stood, runs.
    for _ in 0..<3 {                                     // (three hits, a beat apart)
      stage.touch(.left, finger: 0, note: drum, on: true)
      play(engine, stage, frames: 2_400)
      stage.touch(.left, finger: 0, note: drum, on: false)
      play(engine, stage, frames: 9_600)
    }
    XCTAssertEqual(stage.keep(track: 0), 0, "it says which slot the loop goes to")
    p = look()
    XCTAssertEqual(p.said, "LEFT PAD · KEPT IN SLOT 1 · 1 BAR")
    XCTAssertEqual(p.strips[0].loop.state, .playing)
    XCTAssertEqual(p.strips[0].loop.bars, 1)
    XCTAssertEqual(p.strips[0].slots.bars[0], 1)
    XCTAssertEqual(p.strips[0].slots.playing, 0)
    XCTAssertTrue(p.playing, "the clock runs: what was kept plays on in time")
    XCTAssertEqual(p.firstBars, 1)

    // nothing was played since: there is nothing to keep, and the engine says so
    stage.keep(track: 0)
    p = look()
    XCTAssertEqual(p.said, "LEFT PAD · NOTHING PLAYED")
    XCTAssertEqual(p.strips[0].slots.bars, [1] + none.dropFirst(), "no slot was filled")

    // a rest of more than a bar, another hit, and "Keep that" again: the slot the left pad is at is taken, so the
    // loop goes into the next empty one and waits there
    play(engine, stage, frames: 72_000)
    stage.touch(.left, finger: 0, note: drum, on: true)
    play(engine, stage, frames: 2_400)
    stage.touch(.left, finger: 0, note: drum, on: false)
    play(engine, stage, frames: 2_400)
    XCTAssertEqual(stage.keep(track: 0), 1)
    p = look()
    XCTAssertEqual(p.said, "LEFT PAD · KEPT IN SLOT 2 · 1 BAR")
    XCTAssertEqual(p.strips[0].slots.bars[1], 1)
    XCTAssertEqual(p.strips[0].slots.at, 0, "it waits in its slot: the left pad plays on with the first")
    XCTAssertEqual(p.strips[0].slots.free, 2)

    // UNDO takes back what was kept, and the same touches can be kept again
    stage.undo(track: 0)
    p = look()
    XCTAssertEqual(p.strips[0].slots.bars[1], 0)
    XCTAssertEqual(p.strips[0].slots.bars[0], 1, "(the loop before it stays)")
    XCTAssertEqual(stage.keep(track: 0), 1)
    p = look()
    XCTAssertEqual(p.said, "LEFT PAD · KEPT IN SLOT 2 · 1 BAR")
    XCTAssertEqual(p.strips[0].slots.bars[1], 1)

    // a loop that waits goes without the track going to it first, and the switch that was queued to it is called
    // off; for the slot a track is at, it is CLEAR
    for _ in 0..<40 where p.beat != 2 { p = look(frames: 2_400) }   // (well clear of the bar line, within two bars)
    XCTAssertEqual(p.beat, 2, "the clock runs: the left pad's loop plays")
    stage.queue(track: 0, slot: 1)
    p = look(frames: 480)
    XCTAssertEqual(p.strips[0].slots.queued, 1)
    XCTAssertNotNil(p.beatsToSwitch)
    stage.clear(track: 0, slot: 1)
    p = look(frames: 480)
    XCTAssertEqual(p.said, "LEFT PAD · LOOP CLEARED")
    XCTAssertEqual(p.strips[0].slots.bars[1], 0, "the waiting loop is gone")
    XCTAssertNil(p.strips[0].slots.queued, "and nothing waits for the bar line")
    XCTAssertNil(p.beatsToSwitch)
    XCTAssertEqual(p.strips[0].slots.at, 0)
    XCTAssertEqual(p.strips[0].loop.state, .playing, "the loop the left pad plays is as it was")
    // (a waiting loop is cleared and its place asked for in the same breath, to lay a new one there: the switch
    // that waited went with the loop, so the ask is a new one, and the left pad goes to the empty place)
    p = look(frames: 72_000)                             // (a rest of more than a bar, then another phrase)
    stage.touch(.left, finger: 0, note: drum, on: true)
    look(frames: 2_400)
    stage.touch(.left, finger: 0, note: drum, on: false)
    look(frames: 2_400)
    XCTAssertEqual(stage.keep(track: 0), 1)
    p = look()
    XCTAssertEqual(p.strips[0].slots.bars[1], 1)
    for _ in 0..<40 where p.beat != 2 { p = look(frames: 2_400) }
    XCTAssertEqual(p.beat, 2)
    stage.queue(track: 0, slot: 1)
    p = look(frames: 480)
    XCTAssertEqual(p.strips[0].slots.queued, 1)
    stage.clear(track: 0, slot: 1)
    stage.queue(track: 0, slot: 1)
    p = look(frames: 480)
    XCTAssertEqual(p.strips[0].slots.bars[1], 0)
    XCTAssertEqual(p.strips[0].slots.queued, 1, "the empty place is asked for anew")
    stage.queue(track: 0, slot: 1)
    p = look(frames: 480)
    XCTAssertNil(p.strips[0].slots.queued, "(and once more calls it off)")
    stage.clear(track: 0, slot: 4)                       // (nothing is there)
    p = look(frames: 480)
    XCTAssertEqual(p.said, "LEFT PAD · NO LOOP YET")
    XCTAssertEqual(p.strips[0].slots.bars[0], 1)
    stage.clear(track: 0, slot: 0)
    p = look()
    XCTAssertEqual(p.strips[0].slots.bars, none)
    XCTAssertEqual(p.strips[0].loop.state, .empty)
    XCTAssertEqual(p.firstBars, 0, "no loop is left anywhere")

    // where a kept loop goes when the slots fill up: round the twelve from the one the track is at, or nowhere
    var full = GlowStage.Slots()
    full.bars = [Int](repeating: 2, count: GlowStage.slots)
    full.at = 10
    XCTAssertNil(full.free, "every slot full")
    full.bars[3] = 0
    XCTAssertEqual(full.free, 3, "past the twelfth it goes on from the first")
    XCTAssertEqual(full.playing, 10)
    XCTAssertFalse(full.filled(3))
    XCTAssertFalse(full.filled(12), "(there is no thirteenth)")
  }

  /// "Keep that" with nothing running finds the speed it was played at: the engine sets the tempo, and the stage's own settings
  /// follow; the tempo there was can be had back. Undo and Redo go over all of it, whichever track it was on.
  func testAKeptPhraseSetsTheTempoAndUndoGoesOverEverything() {
    guard let engine = stageEngine() else { return XCTFail("no engine of three views opened") }
    let stage = GlowStage(engine: engine, keep: nil)
    var p = play(engine, stage)
    let key = p.strips[1].notes[7]
    stage.setTempo(100)
    p = play(engine, stage)
    XCTAssertFalse(p.canUndo || p.canRedo)
    func eight() {                                       // (eight even beats at 88: 32 727 frames each)
      for i in 0..<8 {
        stage.touch(.keys, finger: 0, note: key + i % 3, on: true)
        play(engine, stage, frames: 16_000)
        stage.touch(.keys, finger: 0, note: key + i % 3, on: false)
        play(engine, stage, frames: 16_727)
      }
    }
    eight()
    stage.keep(track: 1)
    p = play(engine, stage)
    XCTAssertEqual(p.tempo, 88, "the speed it was played at")
    XCTAssertEqual(engine.get(GS_TEMPO), 88, "and the settings have it too")
    XCTAssertEqual(p.tempoBefore, 100)
    XCTAssertEqual(p.strips[1].loop.bars, 2)
    XCTAssertEqual(p.said, "KEYS · KEPT IN SLOT 1 · 2 BARS")
    XCTAssertTrue(p.canUndo)

    stage.stay()
    p = play(engine, stage)
    XCTAssertEqual(p.tempo, 100, "rather as it was")
    XCTAssertEqual(p.tempoBefore, 0)
    XCTAssertEqual(p.strips[1].loop.bars, 4, "and the loop on that tempo's bars")

    stage.undo()
    p = play(engine, stage)
    XCTAssertEqual(p.strips[1].loop.state, .empty)
    XCTAssertTrue(p.canRedo)
    XCTAssertEqual(p.said, "KEYS · UNDONE")
    stage.redo()
    p = play(engine, stage)
    XCTAssertEqual(p.strips[1].loop.bars, 4)
    XCTAssertFalse(p.canRedo)
    XCTAssertEqual(p.said, "KEYS · DONE AGAIN")

    // everything cleared, and back
    stage.clearAll()
    p = play(engine, stage)
    XCTAssertEqual(p.strips[1].loop.state, .empty)
    XCTAssertFalse(p.playing)
    stage.undo()
    p = play(engine, stage)
    XCTAssertEqual(p.strips[1].loop.bars, 4)
    XCTAssertTrue(p.playing, "the loops go round again")

    // a new speed set by hand stays where it was put
    stage.setTempo(140)
    p = play(engine, stage)
    p = play(engine, stage)
    XCTAssertEqual(p.tempo, 140)
  }

  func testATrackBetweenTheSpeakers() {
    guard let engine = stageEngine() else { return XCTFail("no engine of three views opened") }
    let stage = GlowStage(engine: engine, keep: nil)
    var p = play(engine, stage)
    XCTAssertEqual(p.strips.map { $0.pan }, [0, 0, 0, 0], "every track starts in the middle")
    engine.set(GS_SPACE, 0, 0)                           // (no room: it answers on both sides)
    let key = p.strips[1].notes[7]
    func heard(_ pan: Float) -> (left: Double, right: Double) {
      stage.setPan(pan, track: 1)
      play(engine, stage, frames: 24_000)
      stage.touch(.keys, finger: 0, note: key, on: true)
      let sums = render(engine, frames: 24_000)
      stage.touch(.keys, finger: 0, note: key, on: false)
      play(engine, stage, frames: 144_000)
      return sums
    }
    let middle = heard(0), left = heard(-1), right = heard(1)
    XCTAssertTrue(middle.left > 0 && middle.right > 0 && middle.left < 2 * middle.right && middle.right < 2 * middle.left,
                  "in the middle a key is as loud on both sides (\(middle))")
    // (not all of it: the sound's own chorus answers on both sides)
    XCTAssertTrue(left.left > 5 * left.right, "all the way left it is on the left (\(left))")
    XCTAssertTrue(right.right > 5 * right.left, "all the way right on the right (\(right))")
    p = play(engine, stage)
    XCTAssertEqual(p.strips.map { $0.pan }, [0, 1, 0, 0])
    stage.setPan(-7, track: 1)
    stage.setPan(0.5, track: 9)
    XCTAssertEqual(stage.pans, [0, -1, 0, 0], "a pan is kept within the two speakers, and a track that is none is passed over")
  }

  func testEachSeatOnTheScreenAsATouchLayout() {
    guard let engine = stageEngine() else { return XCTFail("no engine of three views opened") }
    let stage = GlowStage(engine: engine, keep: nil)
    var p = play(engine, stage)
    XCTAssertEqual(p.strips.map { $0.layout }, [-1, -1, -1, -1], "no surface has been asked for yet")
    guard let left = stage.surface(of: .left), let keys = stage.surface(of: .keys), let right = stage.surface(of: .right) else {
      return XCTFail("no touch layouts")
    }
    XCTAssertTrue(stage.surface(of: .keys) === keys, "a seat's surface is the same one every time it is asked for")
    p = play(engine, stage)
    let drums = (0..<GlowTouch.count).first { GlowTouch.name($0) == "DRUMS" } ?? -1
    let ribbons = (0..<GlowTouch.count).first { GlowTouch.name($0) == "RIBBONS" } ?? -1
    let keyboard = (0..<GlowTouch.count).first { GlowTouch.name($0) == "KEYS" } ?? -1
    XCTAssertEqual(p.strips[0].layout, drums, "the left pad comes with the kit: its surface is the drums")
    XCTAssertTrue(p.strips[1].layout >= 0 && p.strips[1].layout != drums && p.strips[2].layout >= 0 && p.strips[2].layout != drums,
                  "the other two have the layouts of their sounds (\(p.strips.map { $0.layout }))")
    XCTAssertEqual(p.strips[3].layout, -1, "the fourth track has no surface of its own")

    // a person chooses: keys at the keys, ribbons on the right; a kit keeps its drums whatever is chosen
    stage.setLayout(keyboard, seat: .keys)
    stage.setLayout(ribbons, seat: .right)
    stage.setLayout(keyboard, seat: .left)
    p = play(engine, stage)
    XCTAssertEqual(p.strips.map { $0.layout }, [drums, keyboard, ribbons, -1])
    XCTAssertFalse(left.picture().isEmpty || keys.picture().isEmpty || right.picture().isEmpty, "each has a picture to draw")
    XCTAssertNotEqual(keys.picture(), right.picture(), "and they are not the same picture")

    // a finger on each, all three with the finger's number 0: each sounds on its own seat's track
    left.finger(.down, 0, x: 1.5, y: 10.5, z: 0.9)
    keys.finger(.down, 0, x: 1.5, y: 10.5, z: 0.8)
    right.finger(.down, 0, x: 7.5, y: 6.5, z: 0.8)
    p = play(engine, stage)
    XCTAssertEqual(p.strips.map { $0.sounding.count }, [1, 1, 1, 0], "one note on each seat's track, none on the selected one (\(p.strips.map { $0.sounding }))")
    XCTAssertEqual(p.selected, 3)
    XCTAssertEqual(p.playedLast, 2, "the right pad's surface was touched last")
    var now = voices(engine)
    XCTAssertEqual(now.map { $0.track }, [0, 1, 2])
    let before = now.map { $0.pitch }

    // the finger at the keys glides two pads up: its note bends two semitones, and nobody else's moves
    keys.finger(.move, 0, x: 7.5, y: 10.5, z: 0.5)
    play(engine, stage)
    now = voices(engine)
    XCTAssertEqual(now.map { $0.track }, [0, 1, 2])
    guard now.count == 3, before.count == 3 else { return XCTFail("three voices") }
    XCTAssertEqual(now[1].pitch, before[1] + 2, accuracy: 0.02, "the keys' note glided two semitones")
    XCTAssertEqual(now[0].pitch, before[0], accuracy: 0.001, "the drum did not move")
    XCTAssertEqual(now[2].pitch, before[2], accuracy: 0.001, "nor the right pad's note, though all three fingers have the same number")
    left.finger(.up, 0, x: 1.5, y: 10.5, z: 0)
    keys.finger(.up, 0, x: 7.5, y: 10.5, z: 0)
    right.finger(.up, 0, x: 7.5, y: 6.5, z: 0)
    p = play(engine, stage, frames: 144_000)
    XCTAssertEqual(p.strips.map { $0.sounding }, [[], [], [], []], "all three let go")

    // the sound's own layout again
    stage.setLayout(nil, seat: .right)
    p = play(engine, stage)
    XCTAssertNotEqual(p.strips[2].layout, -1)
    XCTAssertEqual(stage.layouts, [keyboard, keyboard, -1], "(the kit's seat keeps what was chosen for it, for a sound that is no kit)")
  }

  // MARK: the punch-ins

  /// Sixteen pads on all that plays: under the screen's own fingers, which no loop records, and as a player's sound, which
  /// it keeps after a launch and in a song, and whose loop holds them again.
  func testThePunchIns() throws {
    let name = "stage.test.\(UUID().uuidString)"
    let keep = try XCTUnwrap(UserDefaults(suiteName: name))
    defer { keep.removePersistentDomain(forName: name) }
    let engine = try XCTUnwrap(stageEngine()), stage = GlowStage(engine: engine, keep: keep), punches = GlowEngine.punchIns
    XCTAssertEqual(engine.soundName(punches), "PUNCH-INS", "the number is the engine's own (app/ag_engine.h AG_SOUND_PUNCH)")
    XCTAssertTrue(engine.soundIsKit(punches))
    XCTAssertTrue(engine.isOwn(sound: punches) && engine.isOwn(sound: 0))
    XCTAssertFalse(engine.isOwn(sound: engine.builtinCount) || engine.isOwn(sound: -1), "a slot's sound is a person's")
    XCTAssertEqual(engine.ownSounds.count, engine.builtinCount + 1)

    // the screen's own fingers
    var p = play(engine, stage)
    XCTAssertEqual(p.punches, GlowStage.Punches())
    stage.punch(1, lean: 0)
    stage.punch(13, lean: 0.4)
    p = play(engine, stage)
    XCTAssertTrue(p.punches.held(1) && p.punches.held(13))
    XCTAssertEqual(p.punches, GlowStage.Punches(down: 1 << 1 | 1 << 13, now: 1, step: 0), "one of the first twelve plays, an effect goes on top")
    stage.punch(1, lean: 1)
    p = play(engine, stage, frames: 96_000)
    XCTAssertEqual(p.punches.step, 3, "a finger that leans in takes it all the way")
    XCTAssertEqual(p.live.punches, p.punches)
    XCTAssertEqual(p.still.punches, GlowStage.Punches(), "a finger does not make the whole screen again")
    stage.punch(1, lean: nil)
    stage.punch(13, lean: nil)
    stage.punch(16, lean: 1)
    p = play(engine, stage)
    XCTAssertEqual(p.punches, GlowStage.Punches(), "all three let go, and there is no seventeenth")

    // as the right pad's sound: a finger on its surface is a pad, and its loop holds it again
    stage.setSound(punches, track: 2)
    p = play(engine, stage)
    XCTAssertEqual(p.strips[2].sound, punches)
    XCTAssertTrue(p.strips[2].kit)
    XCTAssertEqual(p.strips[2].notes, Array(36..<52))
    stage.setClick(3)
    stage.record(track: 2)
    play(engine, stage)
    stage.touch(.right, finger: 1, note: 36 + 4, on: true)
    p = play(engine, stage, frames: 14_400)
    XCTAssertEqual(p.punches.down, 1 << 4)
    stage.touch(.right, finger: 1, note: 36 + 4, on: false)
    XCTAssertEqual(play(engine, stage).punches.down, 0)
    stage.record(track: 2)
    for _ in 0..<60 where p.strips[2].loop.state != .playing { p = play(engine, stage) }
    XCTAssertEqual(p.strips[2].loop.state, .playing)
    var again = false
    for _ in 0..<80 where !again { again = play(engine, stage).punches.held(4) }
    XCTAssertTrue(again, "the loop goes round and the pad is held again")

    // kept: after a launch, in a song, and gone with a new one
    let song = try JSONDecoder().decode(GlowStage.Kept.self, from: JSONEncoder().encode(stage.kept))
    XCTAssertEqual(song.sounds[2], punches)
    XCTAssertEqual(GlowStage(engine: engine, keep: keep).kept.sounds[2], punches)
    stage.wear(stage.fresh)
    XCTAssertEqual(play(engine, stage).strips[2].sound, stage.fresh.sounds[2])
    stage.wear(song)
    XCTAssertEqual(play(engine, stage).strips[2].sound, punches)
    stage.setSound(engine.builtinCount + 1, track: 2, pack: "Made Up.zip/7")
    XCTAssertEqual(stage.kept.sounds[2], stage.fresh.sounds[2], "while a pack's sound is on its way back, one that can be heard plays")
  }

  // MARK: before pretend instruments

  func testThreeInstrumentsEachOnAPortOfItsOwn() {
    guard let engine = stageEngine() else { return XCTFail("no engine of three views opened") }
    let stage = GlowStage(engine: engine, keep: nil)
    let drivers = [glow_pad_new_at(engine.raw, 1), glow_pad_new_at(engine.raw, 2)].compactMap { $0 }
    XCTAssertEqual(drivers.count, 2, "a Lightpad's driver in each of the engine's two other views")
    guard drivers.count == 2 else { return }
    guard let first = pretend_pad(), let second = pretend_pad_serial("LPMTESTPAD000002"), let lumi = pretend_keys(38) else { return XCTFail("no pretend instruments") }
    var wires: [Wire] = []
    defer {
      wires.removeAll()                                  // (the cables go before the drivers they hold)
      drivers.forEach { glow_pad_free($0) }
      [first, second, lumi].forEach { pretend_free($0) }
    }
    guard let a = Wire(engine: engine, pads: drivers, it: first, port: 2, name: "Lightpad BLOCK PRTD", kind: .lightpad, ms: ms),
          let k = Wire(engine: engine, pads: drivers, it: lumi, port: 3, name: "LUMI Keys BLOCK PRTD", kind: .lumi, ms: ms),
          let b = Wire(engine: engine, pads: drivers, it: second, port: 4, name: "Lightpad BLOCK PRT2", kind: .lightpad, ms: ms) else { return XCTFail("no cable") }
    wires = [a, k, b]
    stage.seat = { [unowned engine] source, track, selected in
      GlowSource.play(source, track: track, selected: selected, engine: engine.raw, cable: wires.first { $0.port == source.port }?.cable)
    }
    func look() -> [GlowSource] {
      let all = wires.flatMap { $0.sources }
      stage.update(all)
      return all
    }
    func one(_ wire: Wire) -> GlowSource? { wire.sources.first }

    // they come, are found and seated; then each is set up and lit
    for _ in 0..<160 {
      run(wires, 100)
      _ = look()
    }
    var all = look()
    XCTAssertEqual(all.count, 3)
    XCTAssertEqual(all.map { $0.shows }, [.lit, .lit, .lit], "all three lit: \(all.map { $0.detail })")
    XCTAssertEqual(all.map { $0.serial }, ["LPMTESTPAD000001", "LKBTESTKEYS00001", "LPMTESTPAD000002"], "each told its serial")
    XCTAssertEqual(all.map { $0.shared }, [false, false, false])
    XCTAssertEqual(Set([all[0].view, all[2].view]), [1, 2], "each Lightpad's driver is in a view of its own")
    XCTAssertEqual(all[1].view, -1)
    XCTAssertEqual(all.map { $0.battery }, [64, 100, 64], "each says how full its battery is (20 and 31 of 31)")
    XCTAssertEqual(all.map { $0.charging }, [false, true, false], "and the keyboard that it is being charged")
    XCTAssertTrue(all[0].detail.hasSuffix("battery 64%"), all[0].detail)
    XCTAssertEqual(all.map { stage.seats[$0.id] }, [.left, .keys, .right])
    run(wires, 2500)

    // each shows its own track: the kit's 4 x 4 left, the right pad's 5 x 5 right, the keys in their own sound's colour
    XCTAssertTrue(holds(first, engine, track: 0), "the left Lightpad holds the left pad's grid, the kit's")
    XCTAssertTrue(holds(second, engine, track: 2), "the right Lightpad holds the right pad's grid")
    XCTAssertFalse(holds(second, engine, track: 0))
    let keysColour = 0xFF00_0000 | engine.soundColour(Int(engine.get(GS_SOUND, 1)), 0)
    XCTAssertEqual(UInt32(bitPattern: pretend_config(lumi, 34)), keysColour, "the keyboard's scale keys are in the colour of the keys' own sound")
    stage.select(track: 2)
    run(wires, 1500)
    XCTAssertTrue(holds(first, engine, track: 0) && holds(second, engine, track: 2), "another track selected on the screen moves neither pad")
    XCTAssertEqual(UInt32(bitPattern: pretend_config(lumi, 34)), keysColour, "nor the keyboard's colour")
    stage.select(track: 3)

    // each plays its own track, whatever is selected (their notes as Core MIDI's thread hands them over)
    engine.midi(.midi, from: a.port, pad: true, 0x91, 36, 110)
    engine.midi(.midi, from: k.port, pad: false, 0x90, 60, 100)
    engine.midi(.midi, from: b.port, pad: true, 0x91, 67, 100)
    var p = play(engine, stage)
    XCTAssertEqual(p.strips.map { $0.sounding }, [[36], [60], [67], []], "the left pad's drum, the keyboard's key and the right pad's note, each on its own track")
    XCTAssertEqual(p.strips.map { $0.instruments.map { $0.id } }, [[a.id], [k.id], [b.id], []])
    engine.midi(.midi, from: a.port, pad: true, 0x81, 36, 0)
    engine.midi(.midi, from: k.port, pad: false, 0x80, 60, 0)
    engine.midi(.midi, from: b.port, pad: true, 0x81, 67, 0)
    play(engine, stage, frames: 96_000)

    // another sound on the right pad's track: its pad's colours follow, the left pad's do not
    let before = engine.grid(track: 2).fills
    stage.setSound(5, track: 2)
    run(wires, 800)
    XCTAssertNotEqual(engine.grid(track: 2).fills, before, "another sound has other colours")
    XCTAssertTrue(holds(second, engine, track: 2), "the right pad wears its track's new sound")
    XCTAssertTrue(holds(first, engine, track: 0), "the left pad still the kit")

    // the right pad's side button is REC for the right pad's loop
    stage.setClick(3)
    b.sided = 0
    pretend_press(second, 1)
    run(wires, 80)
    pretend_press(second, 0)
    run(wires, 600)
    XCTAssertEqual(a.sided, 0, "the left pad's button was not tapped")
    XCTAssertTrue(b.sided != 0, "the right pad's was")
    all = look()
    for place in 0..<Int32(GLOW_CABLE_PADS) where b.sided & (1 << place) != 0 {
      let whose = GlowSource.sided(all, port: b.port, cable: b.cable, place: place)
      XCTAssertEqual(whose?.id, b.id)
      if let whose = whose { stage.sideButton(whose) }
    }
    p = play(engine, stage)
    XCTAssertEqual(p.strips[2].loop.state, .recording, "its loop is being laid")
    XCTAssertEqual(p.strips[0].loop.state, .empty)
    XCTAssertEqual(p.selected, 3, "and the selected track is where it was")
    stage.undo(track: 2)
    play(engine, stage)

    // the pads change places: each wears the other's track, at once, and plays it
    stage.swapPads()
    run(wires, 1500)
    XCTAssertTrue(holds(first, engine, track: 2), "after the swap the first Lightpad holds the right pad's grid")
    XCTAssertTrue(holds(second, engine, track: 0), "and the second the kit's")
    engine.midi(.midi, from: a.port, pad: true, 0x91, 67, 100)
    p = play(engine, stage)
    XCTAssertEqual(p.strips.map { $0.sounding }, [[], [], [67], []], "and what it plays is the right pad's track")
    engine.midi(.midi, from: a.port, pad: true, 0x81, 67, 0)
    play(engine, stage, frames: 48_000)

    // a person takes the keyboard out of its seat: it plays and wears the selected track
    if let keys = one(k) { stage.move(keys, to: nil) }
    run(wires, 1500)
    let selectedColour = 0xFF00_0000 | engine.soundColour(Int(engine.get(GS_SOUND, 3)), 0)
    XCTAssertEqual(UInt32(bitPattern: pretend_config(lumi, 34)), selectedColour, "out of its seat the keyboard wears the selected track's sound")
    engine.midi(.midi, from: k.port, pad: false, 0x90, 62, 100)
    p = play(engine, stage)
    XCTAssertEqual(p.strips.map { $0.sounding }, [[], [], [], [62]])
    XCTAssertEqual(p.strips[3].instruments.map { $0.id }, [k.id], "and is listed with the fourth track")
    engine.midi(.midi, from: k.port, pad: false, 0x80, 62, 0)
    play(engine, stage, frames: 48_000)

    // a Lightpad in no seat: it wears the selected track, and its side button is REC for that track's loop
    if let pad = one(b) {
      stage.move(pad, to: nil)
      run(wires, 1500)
      XCTAssertNil(stage.seats[b.id])
      XCTAssertTrue(holds(second, engine, track: 3), "out of its seat the Lightpad holds the extra track's grid")
      if let now = one(b) { stage.sideButton(now) }
      p = play(engine, stage)
      XCTAssertEqual(p.strips[3].loop.state, .recording, "and its side button lays the extra track's loop")
      stage.undo(track: 3)
      play(engine, stage)
      stage.move(pad, to: .left)
      run(wires, 1500)
    }

    // one Lightpad is unplugged: the other stays where it is
    a.pull(ms: ms)
    run(wires, 300)
    all = look()
    XCTAssertEqual(all.count, 2)
    XCTAssertEqual(stage.seats[b.id], .left, "the Lightpad that stayed is still in the seat it was swapped to")
    XCTAssertTrue(holds(second, engine, track: 0))
    for it in [first, second, lumi] { XCTAssertEqual(String(cString: pretend_bad(it)), "", "nothing an instrument must never get") }
  }

  func testBlocksSnappedTogetherPlayOneTrack() {
    guard let engine = stageEngine() else { return XCTFail("no engine of three views opened") }
    let stage = GlowStage(engine: engine, keep: nil)
    let drivers = [glow_pad_new_at(engine.raw, 1), glow_pad_new_at(engine.raw, 2)].compactMap { $0 }
    guard drivers.count == 2 else { return XCTFail("no drivers") }
    guard let left = pretend_pad(), let right = pretend_pad_serial("LPMTESTPAD000002"), let lumi = pretend_keys(38),
          let trio = pretend_snapped(lumi, left, right) else { return XCTFail("no pretend instruments") }
    var wires: [Wire] = []
    defer {
      wires.removeAll()
      drivers.forEach { glow_pad_free($0) }
      [trio, left, right, lumi].forEach { pretend_free($0) }
    }
    guard let w = Wire(engine: engine, pads: drivers, it: trio, port: 2, name: "LUMI Keys BLOCK PRTD", kind: .lumi, ms: ms) else { return XCTFail("no cable") }
    wires = [w]
    stage.seat = { [unowned engine] source, track, selected in
      GlowSource.play(source, track: track, selected: selected, engine: engine.raw, cable: wires.first { $0.port == source.port }?.cable)
    }
    for _ in 0..<220 {
      run(wires, 100)
      stage.update(w.sources)
    }
    let all = w.sources
    stage.update(all)
    XCTAssertEqual(all.count, 3, "the port stands for three instruments")
    guard all.count == 3 else { return }
    XCTAssertEqual(all.map { $0.kind }, [.lumi, .lightpad, .lightpad])
    XCTAssertEqual(all.map { $0.name }, ["LUMI Keys BLOCK PRTD", "Lightpad on LUMI Keys BLOCK PRTD", "Lightpad on LUMI Keys BLOCK PRTD"])
    XCTAssertEqual(Set(all.map { $0.id }).count, 3, "each with a number of its own")
    XCTAssertEqual(all.map { $0.shared }, [true, true, true])
    XCTAssertEqual(all.map { $0.side }, [0, -1, 1], "which Lightpad is on the keyboard's left and which on its right is read from how they are snapped")
    XCTAssertEqual(all.map { $0.battery }, [100, 64, 80], "each block's own battery, though they share the port")
    XCTAssertEqual(all.map { $0.charging }, [true, false, false])
    XCTAssertTrue(all[1].detail.hasSuffix("snapped to the keyboard's left") && all[2].detail.hasSuffix("snapped to the keyboard's right"), "\(all.map { $0.detail })")
    XCTAssertEqual(all.map { $0.serial }.dropFirst().sorted(), ["LPMTESTPAD000001", "LPMTESTPAD000002"])
    XCTAssertEqual(all.map { $0.shows }, [.lit, .lit, .lit], "all three lit through the one port: \(all.map { $0.detail })")
    XCTAssertEqual(Set([all[1].view, all[2].view]), [1, 2])
    XCTAssertEqual(all.map { stage.seats[$0.id] }, [.keys, .keys, .keys], "they share a port, so for now they share a seat")
    run(wires, 2500)

    // all three wear the keys' track, and what comes in through the port plays it
    XCTAssertTrue(holds(left, engine, track: 1) && holds(right, engine, track: 1), "both Lightpads hold the keys' grid")
    let colour = 0xFF00_0000 | engine.soundColour(Int(engine.get(GS_SOUND, 1)), 0)
    XCTAssertEqual(UInt32(bitPattern: pretend_config(lumi, 34)), colour)
    engine.midi(.midi, from: w.port, pad: false, 0x91, 64, 100)
    var p = play(engine, stage)
    XCTAssertEqual(p.strips.map { $0.sounding }, [[], [64], [], []])
    XCTAssertEqual(p.strips[1].instruments.count, 3)
    engine.midi(.midi, from: w.port, pad: false, 0x81, 64, 0)
    play(engine, stage, frames: 48_000)

    // a person moves one of the Lightpads to the left seat: the whole port goes with it
    stage.move(all[2], to: .left)
    run(wires, 2500)
    XCTAssertEqual(all.map { stage.seats[$0.id] }, [.left, .left, .left])
    XCTAssertTrue(holds(left, engine, track: 0) && holds(right, engine, track: 0), "both Lightpads hold the kit's grid now")
    engine.midi(.midi, from: w.port, pad: false, 0x91, 40, 100)
    p = play(engine, stage)
    XCTAssertEqual(p.strips.map { $0.sounding }, [[40], [], [], []])
    for it in [left, right, lumi] { XCTAssertEqual(String(cString: pretend_bad(it)), "", "nothing an instrument must never get") }
  }

  /// How long a note waits, a cable's apart from Bluetooth's (the counting itself is judged in C: glowtest.c waits).
  func testHowLongANoteWaits() throws {
    XCTAssertEqual(GlowEngine.Link.other.rawValue, Int32(GLOW_LINK_OTHER))
    XCTAssertEqual(GlowEngine.Link.cable.rawValue, Int32(GLOW_LINK_CABLE))
    XCTAssertEqual(GlowEngine.Link.bluetooth.rawValue, Int32(GLOW_LINK_BLUETOOTH))
    XCTAssertEqual(GlowEngine.Waits.limitMs, 5)
    guard let engine = GlowEngine(sampleRate: 48_000) else { return XCTFail("no engine") }
    var l = [Float](repeating: 0, count: 128)
    var r = [Float](repeating: 0, count: 128)
    var now: UInt64 = 5_000_000_000
    func block() {
      engine.pump()
      glow_render(engine.raw, &l, &r, 128, now)
      now += 2_666_666
    }
    glow_source(engine.raw, 5, 1)
    engine.source(5, link: .cable)
    glow_source(engine.raw, 6, 1)
    engine.source(6, link: .bluetooth)
    block()
    XCTAssertEqual(engine.waits(.cable), GlowEngine.Waits(notes: 0, bare: 0, over: 0, medianMs: 0, worstMs: 0))
    XCTAssertEqual(engine.waits(.cable).said(outputMs: 6), "no note yet")
    for (i, ago) in [UInt64(1_000_000), 2_000_000, 7_000_000].enumerated() {
      engine.midi(.midi, from: 5, whenNs: now - ago, pad: true, 0x91 + i, 60 + i, 100)
      engine.midi(.midi, from: 6, whenNs: now - 12_000_000, pad: true, 0x95 + i, 72 + i, 100)
      block()
    }
    engine.midi(.midi, from: 5, whenNs: 0, pad: true, 0x94, 65, 100)
    block()
    let cable = engine.waits(.cable)
    XCTAssertEqual(cable.notes, 3)
    XCTAssertEqual(cable.bare, 1)
    XCTAssertEqual(cable.over, 1)
    XCTAssertEqual(cable.worstMs, 7, accuracy: 0.001)
    XCTAssertEqual(cable.medianMs, 2, accuracy: 0.125)
    let bluetooth = engine.waits(.bluetooth)
    XCTAssertEqual(bluetooth.notes, 3)
    XCTAssertEqual(bluetooth.over, 3)
    XCTAssertEqual(bluetooth.worstMs, 12, accuracy: 0.001)
    XCTAssertEqual(engine.waits(.other).notes, 0)
    XCTAssertEqual(cable.said(outputMs: 6), "median 2.1 ms, worst 7.0 ms, 1 of 3 over 5 ms; with the output's 6.0 ms: median 8.1 ms, worst 13.0 ms (1 more came without a time)")
    XCTAssertEqual(GlowEngine.Waits(notes: 0, bare: 2, over: 0, medianMs: 0, worstMs: 0).said(outputMs: 6), "no note with a time yet (2 without)")
    engine.resetWaits()
    block()
    XCTAssertEqual(engine.waits(.cable).notes, 0)
    XCTAssertEqual(engine.waits(.bluetooth).worstMs, 0)
  }

  func testTheDrumsGeneratorWritesALoop() throws {
    let engine = try XCTUnwrap(stageEngine())
    let stage = GlowStage(engine: engine, keep: nil)
    let kit = try XCTUnwrap(stage.picture().strips.first { $0.kit }?.track, "a kit on the stage")
    _ = render(engine, frames: 4800)
    _ = stage.picture()
    XCTAssertTrue(stage.startGroove(track: kit), "the kit's parts are made ready and the groove starts")
    _ = render(engine, frames: 4800)
    var p = stage.picture()
    XCTAssertTrue(p.grooveOn, "the groove plays")
    let bars = GenLength.bars(firstBars: p.firstBars, phrase: HubDrums.phraseBars)
    XCTAssertEqual(bars, 4, "no loop yet: four bars")
    let slot = try XCTUnwrap(stage.write(track: kit, bars: bars), "the groove's notes written")
    _ = render(engine, frames: 4800)
    p = stage.picture()
    XCTAssertEqual(p.saidCode, 26, "SAY_WRITTEN: \(p.said)")
    XCTAssertEqual(p.saidArgument, kit | (slot << 4) | (bars << 8))
    XCTAssertEqual(p.strips[kit].slots.bars[slot], bars, "the slot holds the written loop")
    XCTAssertTrue(p.canUndo, "a write is one undo step")
    stage.undo()
    _ = render(engine, frames: 4800)
    p = stage.picture()
    XCTAssertEqual(p.strips[kit].slots.bars[slot], 0, "undo takes the written loop back")
    stage.stopGroove()
  }

  func testHardwareDriveThroughGlowSource() throws {
    let engine = try XCTUnwrap(stageEngine())
    let src = GlowSource(id: 777, name: "control", kind: .lightpad, shows: .lit, detail: "", port: 7)
    GlowSource.drive(src, x: HubAGM.macro, y: HubAGM.level, z: HubAGM.pan, engine: engine.raw)
    _ = render(engine, frames: 480)
    glow_midi_from(engine.raw, GlowPort.midi.rawValue, 7, 0, 1, 0x91, 60, 100)
    glow_midi_from(engine.raw, GlowPort.midi.rawValue, 7, 0, 1, 0xE1, 127, 127)
    _ = render(engine, frames: 480)
    let snap = try XCTUnwrap(engine.snapshot())
    let hub = snap.count - HubSnap.hubN
    XCTAssertEqual(hub, 16 + Int(engine.get(GS_N_VOICES)) * 8 + Int(engine.get(GS_N_FX_SLOTS)) * 2 + HubSnap.hubBase, "after the slots, the four of the punch-ins and the letters")
    XCTAssertEqual(snap[hub + HubSnap.hubMacro], 1.0, accuracy: 0.002)
    XCTAssertEqual(snap[1], 0, "the driving source's note does not play")
    glow_source_drive(engine.raw, 7, -1, -1, -1)
    _ = render(engine, frames: 480)
    glow_midi_from(engine.raw, GlowPort.midi.rawValue, 7, 0, 1, 0x81, 60, 0)
  }

  /// The FX mask (GS_FX_MASK, AG_HUB, ADR-001 D8): one bit a track; 0xF as it comes; only four bits kept.
  func testTheFxMaskThroughTheEngineAndStage() throws {
    let engine = try XCTUnwrap(stageEngine())
    let stage = GlowStage(engine: engine, keep: nil)
    XCTAssertEqual(stage.fxMask, 15, "0xF as it comes: every track through the shared effects and the FX pad")
    XCTAssertEqual(engine.fxMask, 15)
    stage.fxMask = 0xE
    XCTAssertEqual(stage.fxMask, 14, "a bit a track: track 0 clear, the other three through")
    XCTAssertEqual(engine.get(GS_FX_MASK), 14, "the engine's screens' copy has it")
    stage.fxMask = 31
    XCTAssertEqual(engine.fxMask, 15, "only the four tracks' bits are kept")
    stage.fxMask = -1
    XCTAssertEqual(stage.fxMask, 0, "a negative mask is none through the effects")
    engine.fxMask = 5
    XCTAssertEqual(stage.fxMask, 5, "the stage reads the engine's mask")
    engine.fxMask = 15
    XCTAssertEqual(stage.fxMask, 15)
  }
}
