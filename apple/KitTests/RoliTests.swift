// GlowKit's tests – a Lightpad and a LUMI keyboard through Core MIDI, each a pretend one.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// The drivers themselves are tested in C against the same two pretend instruments (Core/test/rolitest.c). Here the
// two stand behind Core MIDI sources and destinations of this program's own, named as the real ones are, and the
// app's own GlowMIDI has to find them, tell them apart, find the way back to each, and carry every SysEx both ways
// through Core MIDI until the pad shows the grid and the keyboard's lights are AFTERGLOW's.
// Where Core MIDI gives a test no client or no ports of its own, the test is skipped and says why.

import XCTest
import CoreMIDI
import GlowAU
import GlowCore
import GlowKit

/// A pretend instrument (Pretend.h) behind a Core MIDI source and destination.
final class PretendPort {
  let it: OpaquePointer
  private(set) var source: MIDIEndpointRef = 0
  private(set) var destination: MIDIEndpointRef = 0
  /// What a host sent it, put together on Core MIDI's thread (glow_sx), for the main thread.
  private let wire: OpaquePointer
  private let context: UnsafeMutablePointer<glow_au_source>
  private var buffer = [UInt8](repeating: 0, count: 512)
  private(set) var heard = 0
  private(set) var answered = 0
  private(set) var failed: OSStatus = noErr

  init(client: MIDIClientRef, name: String, it: OpaquePointer) throws {
    self.it = it
    guard let wire = glow_sx_new() else { throw XCTSkip("no memory for a pretend instrument") }
    self.wire = wire
    context = UnsafeMutablePointer<glow_au_source>.allocate(capacity: 1)
    context.initialize(to: glow_au_source(g: nil, port: 0, from: 0, pad: 0, sx: wire))
    let c = context
    var d: MIDIEndpointRef = 0
    var status = MIDIDestinationCreateWithProtocol(client, name as CFString, ._1_0, &d) { list, _ in
      _ = glow_au_source_in(c, list)
    }
    guard status == noErr else { throw XCTSkip("Core MIDI gives this test no destination of its own (\(status))") }
    destination = d
    var s: MIDIEndpointRef = 0
    status = MIDISourceCreateWithProtocol(client, name as CFString, ._1_0, &s)
    guard status == noErr else { throw XCTSkip("Core MIDI gives this test no source of its own (\(status))") }
    source = s
  }

  /// What the host sent goes to the instrument; what it answers goes out of its source.
  func step(ms: UInt32) {
    let room = Int32(buffer.count)
    pretend_at(it, ms)
    while true {
      let n = glow_sx_take(wire, &buffer, room)
      if n <= 0 { break }
      heard += 1
      pretend_receive(it, buffer, n, ms)
    }
    while true {
      let n = pretend_take(it, &buffer, room)
      if n <= 0 { break }
      let status = glow_au_received(source, buffer, n)
      if status == noErr { answered += 1 } else { failed = status }
    }
  }

  /// Its ports go (the instrument unplugged). What Core MIDI's thread was given stays for the life of the test.
  func close() {
    if source != 0 { MIDIEndpointDispose(source) }
    if destination != 0 { MIDIEndpointDispose(destination) }
    source = 0
    destination = 0
  }
}

final class RoliTests: XCTestCase {
  private static func nowMs() -> UInt32 {
    UInt32(truncatingIfNeeded: clock_gettime_nsec_np(CLOCK_MONOTONIC) / 1_000_000)
  }

  /// The longest the main thread was away from the instruments, in ms: after 3 s the app's drivers take the pads for
  /// new ones and set them up again.
  private var longest: UInt32 = 0
  private var stepped = RoliTests.nowMs()

  /// The main thread's own work goes on (GlowMIDI's timer, Core MIDI's notices) while the pretend instruments are
  /// stepped, until `done` or `seconds` have passed.
  @discardableResult
  private func spin(_ seconds: TimeInterval, _ ports: [PretendPort], until done: () -> Bool = { false }) -> Bool {
    let end = Date().addingTimeInterval(seconds)
    while Date() < end {
      if done() { return true }
      _ = RunLoop.main.run(mode: .default, before: Date().addingTimeInterval(0.004))
      let ms = RoliTests.nowMs()
      for p in ports { p.step(ms: ms) }
      longest = max(longest, ms &- stepped)
      stepped = ms
    }
    return done()
  }

  func testALightpadAndALumiThroughCoreMIDI() throws {
    var client: MIDIClientRef = 0
    let made = MIDIClientCreateWithBlock("pretend instruments" as CFString, &client, nil)
    guard made == noErr else { throw XCTSkip("Core MIDI gives this test no client (\(made))") }
    defer { MIDIClientDispose(client) }
    let pad = try PretendPort(client: client, name: "Lightpad BLOCK PRTD", it: pretend_pad())
    let keys = try PretendPort(client: client, name: "LUMI Keys BLOCK PRTD", it: pretend_keys(38))
    defer { pad.close(); keys.close(); pretend_free(pad.it); pretend_free(keys.it) }
    guard let engine = GlowEngine(sampleRate: 48_000) else { return XCTFail("the engine did not open") }
    guard let midi = GlowMIDI(engine: engine) else { throw XCTSkip("Core MIDI gives the app's own class no client") }
    var track = 0
    var sides = 0
    midi.onSide = {
      sides += 1
      track = (track + 1) % 4
      engine.select(track: track)
    }
    let ports = [pad, keys]
    func source(_ kind: GlowMIDI.Kind) -> GlowMIDI.Source? { midi.sources.first { $0.kind == kind && $0.name.hasSuffix("PRTD") } }

    // found, and told apart by their names
    spin(1, ports) { source(.lightpad) != nil && source(.lumi) != nil }
    guard let foundPad = source(.lightpad), let foundKeys = source(.lumi) else {
      throw XCTSkip("the pretend instruments' ports are not among Core MIDI's sources here (\(midi.sources.map { $0.name }))")
    }
    XCTAssertTrue(foundPad.isPad, "a Lightpad: every channel a finger")
    XCTAssertFalse(foundKeys.isPad, "a LUMI: a keyboard")

    // set up and lit, every byte through Core MIDI both ways
    let lit = spin(40, ports) { source(.lightpad)?.shows == .lit && source(.lumi)?.shows == .lit }
    let said = "pad: \(source(.lightpad)?.detail ?? "gone") (heard \(pad.heard), answered \(pad.answered), \(pad.failed)); "
      + "keys: \(source(.lumi)?.detail ?? "gone") (heard \(keys.heard), answered \(keys.answered), \(keys.failed))"
    XCTAssertTrue(lit, "both instruments lit within 40 s. " + said)
    guard lit else { return }
    spin(0.5, ports)
    XCTAssertEqual(pretend_running(pad.it), 1, "AFTERGLOW GRID is in the pad's memory and runs")
    XCTAssertEqual(pretend_config(pad.it, 2), 1, "the pad plays MPE")
    XCTAssertEqual(pretend_config(pad.it, 20), 5, "its grid is the track's 5 x 5")
    XCTAssertEqual(pretend_config(pad.it, 22), 1, "in the engine's scale (minor)")
    XCTAssertEqual(pretend_config(keys.it, 22), 1, "the keyboard's scale is the engine's (it had Japanese)")
    XCTAssertEqual(pretend_sets(keys.it), 3, "only what differed was written to the keyboard: its scale and two colours")
    XCTAssertEqual(UInt32(bitPattern: pretend_config(keys.it, 35)), 0xFFFF_FFFF, "its root keys white")

    // the pad holds the screen's grid, word for word
    func padHoldsTheGrid() -> Bool {
      let g = engine.grid()
      for row in 0..<g.side {
        for column in 0..<g.side {
          let want: UInt32 = 0x8000_0000 | g.fills[row * g.side + column]
          let has: UInt32 = pretend_word(pad.it, Int32((g.side - 1 - row) * g.side + column))
          if has != want { return false }
        }
      }
      return true
    }
    XCTAssertTrue(spin(2, ports) { padHoldsTheGrid() }, "the pad shows the screen's grid")
    XCTAssertEqual(pretend_word(pad.it, 20), 0x80FF_FFFF, "its bottom left pad is the root, white")

    // the side button comes back through Core MIDI: the next track, on the pad and in the keys' colour
    pretend_press(pad.it, 1)
    spin(0.1, ports)
    pretend_press(pad.it, 0)
    XCTAssertTrue(spin(5, ports) { sides == 1 }, "the pad's side button reached the app (\(sides))")
    let names = glow_names_of(engine.raw).pointee
    let second = Int32(engine.get(GS_SOUND, 1))
    let colour: UInt32 = 0xFF00_0000 | (UInt32(names.g_sound_col(second, 0)) & 0xFF_FFFF)
    XCTAssertTrue(spin(5, ports) { padHoldsTheGrid() && UInt32(bitPattern: pretend_config(keys.it, 34)) == colour },
                  "track 2 on the pad, and the keyboard's scale keys in its sound's colour")

    // the key follows on both, each by its own setting
    engine.set(GS_KEY, 0, 4)
    XCTAssertTrue(spin(5, ports) { pretend_config(pad.it, 5) == 4 && pretend_config(keys.it, 27) == 4 && padHoldsTheGrid() },
                  "KEY E: the pad's key (its setting 5) and the keyboard's (27) follow")
    XCTAssertEqual(pretend_config(keys.it, 5), 0, "the keyboard's transpose (its setting 5) is untouched")

    XCTAssertEqual(String(cString: pretend_bad(pad.it)), "", "the pad got nothing it must never get")
    XCTAssertEqual(String(cString: pretend_bad(keys.it)), "", "the keyboard got nothing it must never get")

    // unplugged: gone from the list
    pad.close()
    keys.close()
    XCTAssertTrue(spin(5, []) { source(.lightpad) == nil && source(.lumi) == nil }, "their ports gone, they leave the list")
  }

  /// A block a person renamed: its port says no more than "block", its serial says Lightpad.
  func testALightpadWithANameOfItsOwn() throws {
    var client: MIDIClientRef = 0
    let made = MIDIClientCreateWithBlock("pretend instrument" as CFString, &client, nil)
    guard made == noErr else { throw XCTSkip("Core MIDI gives this test no client (\(made))") }
    defer { MIDIClientDispose(client) }
    let pad = try PretendPort(client: client, name: "Night Block PRTD", it: pretend_pad())
    defer { pad.close(); pretend_free(pad.it) }
    guard let engine = GlowEngine(sampleRate: 48_000) else { return XCTFail("the engine did not open") }
    guard let midi = GlowMIDI(engine: engine) else { throw XCTSkip("Core MIDI gives the app's own class no client") }
    func source() -> GlowMIDI.Source? { midi.sources.first { $0.name.hasSuffix("PRTD") } }
    spin(1, [pad]) { source() != nil }
    guard source() != nil else { throw XCTSkip("the pretend instrument's port is not among Core MIDI's sources here") }
    let lit = spin(40, [pad]) { source()?.kind == .lightpad && source()?.shows == .lit }
    XCTAssertTrue(lit, "known by its serial and lit within 40 s: \(source()?.detail ?? "gone") (heard \(pad.heard), answered \(pad.answered))")
    XCTAssertEqual(String(cString: pretend_bad(pad.it)), "", "it got nothing it must never get")
  }

  /// A stage through Core MIDI: two Lightpads and a LUMI, each behind a port of its own. The app's own GlowMIDI has
  /// to give each Lightpad a driver of its own, and GlowStage a seat; then each Lightpad shows the grid of its own
  /// track, what comes in through a port plays that port's track, and a side button is REC for its own pad's loop.
  /// (StageTests has the same and more without Core MIDI; the sound itself is judged in C.)
  func testAStageThroughCoreMIDI() throws {
    var client: MIDIClientRef = 0
    let made = MIDIClientCreateWithBlock("pretend stage" as CFString, &client, nil)
    guard made == noErr else { throw XCTSkip("Core MIDI gives this test no client (\(made))") }
    defer { MIDIClientDispose(client) }
    let first = try PretendPort(client: client, name: "Lightpad BLOCK PRTD", it: pretend_pad())
    let keys = try PretendPort(client: client, name: "LUMI Keys BLOCK PRTD", it: pretend_keys(38))
    let second = try PretendPort(client: client, name: "Lightpad BLOCK PRT2", it: pretend_pad_serial("LPMTESTPAD000002"))
    let ports = [first, keys, second]
    defer { ports.forEach { $0.close(); pretend_free($0.it) } }
    // (an engine of three views takes four of the build's six copies: one of a test before this may not be let go of yet)
    var opened: GlowEngine?
    for _ in 0..<100 where opened == nil {
      opened = GlowEngine(sampleRate: 48_000, views: 3)
      if opened == nil { _ = RunLoop.main.run(mode: .default, before: Date().addingTimeInterval(0.05)) }
    }
    guard let engine = opened else { return XCTFail("no engine of three views opened") }
    guard let midi = GlowMIDI(engine: engine) else { throw XCTSkip("Core MIDI gives the app's own class no client") }
    let stage = GlowStage(engine: engine, keep: nil)
    stage.seat = { [unowned midi] source, track, selected in midi.play(source, track: track, selected: selected) }
    midi.onChange = { [unowned midi] in stage.update(midi.sources) }
    var tapped: [Int32] = []
    midi.onSideOf = { source in
      tapped.append(source.id)
      stage.sideButton(source)
    }
    var unknown = 0
    midi.onSide = { unknown += 1 }
    stage.update(midi.sources)
    func mine() -> [GlowMIDI.Source] { midi.sources.filter { $0.name.hasSuffix("PRTD") || $0.name.hasSuffix("PRT2") } }

    spin(1, ports) { mine().count == 3 }
    guard mine().count == 3 else {
      throw XCTSkip("the pretend instruments' ports are not among Core MIDI's sources here (\(midi.sources.map { $0.name }))")
    }
    let lit = spin(60, ports) { mine().allSatisfy { $0.shows == .lit } }
    XCTAssertTrue(lit, "all three lit within 60 s: \(mine().map { $0.name + ": " + $0.detail })")
    guard lit else { return }
    guard let a = mine().first(where: { $0.serial == "LPMTESTPAD000001" }), let b = mine().first(where: { $0.serial == "LPMTESTPAD000002" }),
          let k = mine().first(where: { $0.kind == .lumi }) else {
      return XCTFail("each told its serial: \(mine().map { $0.serial })")
    }
    XCTAssertEqual(Set([a.view, b.view]), [1, 2], "each Lightpad has a driver in a view of its own")
    XCTAssertEqual(Set([a.port, b.port, k.port]).count, 3, "each has a port's number of its own")
    XCTAssertEqual(stage.seats[k.id], .keys, "the LUMI sits at the keys")
    guard let seatA = stage.seats[a.id], let seatB = stage.seats[b.id] else { return XCTFail("both Lightpads have a seat") }
    XCTAssertEqual(Set([seatA, seatB]), [.left, .right], "one Lightpad left, the other right")

    // each Lightpad holds its own track's grid, word for word, whatever is selected
    func holds(_ pad: OpaquePointer, track: Int) -> Bool {
      let g = engine.grid(track: track)
      for row in 0..<g.side {
        for column in 0..<g.side {
          let want: UInt32 = 0x8000_0000 | g.fills[row * g.side + column]
          if pretend_word(pad, Int32((g.side - 1 - row) * g.side + column)) != want { return false }
        }
      }
      return Int(pretend_config(pad, 20)) == g.side
    }
    XCTAssertTrue(spin(5, ports) { holds(first.it, track: seatA.rawValue) && holds(second.it, track: seatB.rawValue) },
                  "each Lightpad shows the grid of its own track")
    XCTAssertNotEqual(pretend_config(first.it, 20), pretend_config(second.it, 20), "one of them the kit's 4 x 4, the other a 5 x 5")
    let colour: UInt32 = 0xFF00_0000 | engine.soundColour(Int(engine.get(GS_SOUND, 1)), 0)
    XCTAssertTrue(spin(5, ports) { UInt32(bitPattern: pretend_config(keys.it, 34)) == colour }, "the keyboard's scale keys in the colour of the keys' sound")

    // (no Audio Unit here: the test makes the frames itself, then reads the stage's picture)
    func played(_ frames: Int = 4800) -> GlowStage.Picture {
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

    // what comes in through a port plays that port's track (the notes as Core MIDI's thread hands them to the engine).
    // Each Lightpad plays the first pad of the grid it shows: the left seat's sound is the kit, and a kit has no
    // note but its sixteen drums (a 60 there is silence, which a Mac's first run of this test showed).
    let grids = stage.picture().strips.map { $0.notes }
    guard let noteA = grids[seatA.rawValue].first, let noteB = grids[seatB.rawValue].first else { return XCTFail("each seat's grid has its notes") }
    engine.midi(.aux, from: a.port, pad: true, 0x91, noteA, 110)
    engine.midi(.aux, from: k.port, pad: false, 0x90, 64, 100)
    engine.midi(.aux, from: b.port, pad: true, 0x91, noteB, 110)
    var p = played()
    XCTAssertEqual(p.strips[seatA.rawValue].sounding, [noteA], "the first Lightpad's note on its seat's track")
    XCTAssertEqual(p.strips[1].sounding, [64], "the keyboard's on the keys' track")
    XCTAssertEqual(p.strips[seatB.rawValue].sounding, [noteB], "the second Lightpad's on its seat's track")
    XCTAssertEqual(p.strips[3].sounding, [], "nothing on the extra track")
    engine.midi(.aux, from: a.port, pad: true, 0x81, noteA, 0)
    engine.midi(.aux, from: k.port, pad: false, 0x80, 64, 0)
    engine.midi(.aux, from: b.port, pad: true, 0x81, noteB, 0)
    p = played(48_000)

    // the second Lightpad's side button comes back through Core MIDI as that pad's: REC for its own loop
    stage.setClick(3)
    pretend_press(second.it, 1)
    spin(0.1, ports)
    pretend_press(second.it, 0)
    XCTAssertTrue(spin(5, ports) { !tapped.isEmpty }, "the side button reached the app")
    XCTAssertEqual(tapped, [b.id], "as the second Lightpad's, not the first's")
    XCTAssertEqual(unknown, 0)
    p = played()
    XCTAssertEqual(p.strips[seatB.rawValue].loop.state, .recording, "its own track's loop is being laid")
    XCTAssertEqual(p.strips[seatA.rawValue].loop.state, .empty)
    stage.undo(track: seatB.rawValue)
    _ = played()

    // the pads change places: each shows the other's track. (On a Mac that is busy what is rendered above can keep the
    // main thread for so long that the pads are being set up again now, and every message takes longer.)
    XCTAssertTrue(spin(60, ports) { mine().allSatisfy { $0.shows == .lit } }, "all three lit before the swap: \(mine().map { $0.name + ": " + $0.detail })")
    longest = 0
    stage.swapPads()
    let from = RoliTests.nowMs()
    XCTAssertTrue(spin(20, ports) { holds(first.it, track: seatB.rawValue) && holds(second.it, track: seatA.rawValue) },
                  "after the swap each Lightpad shows the other's track: \(mine().map { $0.name + ": " + $0.detail }), seats \(stage.seats), the main thread away for \(longest) ms at the most")
    print("the swap took \(RoliTests.nowMs() &- from) ms, the main thread was away for \(longest) ms at the most")
    for port in ports { XCTAssertEqual(String(cString: pretend_bad(port.it)), "", "nothing an instrument must never get") }
  }

  /// The names the instruments come with, and what each is taken for.
  func testInstrumentsAreKnownByTheirNames() {
    XCTAssertEqual(GlowMIDI.kind(of: "Lightpad BLOCK 6VGS"), .lightpad)
    XCTAssertEqual(GlowMIDI.kind(of: "Lightpad Block"), .lightpad)   // (as a real Lightpad M names itself by cable)
    XCTAssertEqual(GlowMIDI.kind(of: "Lightpad M 1A2B"), .lightpad)
    XCTAssertEqual(GlowMIDI.kind(of: "LUMI Keys BLOCK"), .lumi)
    XCTAssertEqual(GlowMIDI.kind(of: "ROLI Piano M"), .lumi)
    XCTAssertEqual(GlowMIDI.kind(of: "Seaboard BLOCK"), .surface)
    XCTAssertEqual(GlowMIDI.kind(of: "Night Block"), .surface)       // (a name of a person's own: asked what it is)
    XCTAssertEqual(GlowMIDI.kind(of: "KeyStep 37"), .keyboard)
  }
}
