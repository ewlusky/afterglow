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

  /// The audio thread's part: so many frames made. Then the stage's newest picture.
  @discardableResult
  private func play(_ engine: GlowEngine, _ stage: GlowStage, frames: Int = 4800) -> GlowStage.Picture {
    var l = [Float](repeating: 0, count: 512)
    var r = [Float](repeating: 0, count: 512)
    var left = frames
    engine.pump()
    while left > 0 {
      let n = min(512, left)
      glow_render(engine.raw, &l, &r, Int32(n), 0)
      left -= n
    }
    return stage.picture()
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
    XCTAssertEqual(p.strips.map { $0.level }, [0.8, 0.8, 0.8, 0.8])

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
    XCTAssertEqual(p.strips.map { $0.muted }, [false, false, false, true])
    XCTAssertEqual(p.strips[2].sound, first[1], "the right pad has the sound it was given")
    XCTAssertEqual(p.strips[0].sound, first[0])
    XCTAssertEqual(p.strips[1].sound, first[1], "a track that had a pack's sound starts on its built-in one, until the library has the pack's")
    XCTAssertEqual(stage.packSounds, ["", "Made Up.zip/7", "", ""], "and the pack sound's id is there for the app to find it by")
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
}
