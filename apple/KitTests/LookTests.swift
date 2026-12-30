// The look's own tests (apple/Look, apple/App/Guide.swift and Extras.swift): what is drawn, said and kept, without a screen.
// Nothing of Apple's here: the same tests run on Linux.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import Foundation
import XCTest
import GlowCore
import GlowKit
@testable import Afterglow

final class LookTests: XCTestCase {
  // MARK: colours

  /// What is read on a colour can be read: 4.5 to 1, as the rules for text ask (WCAG 2), on every instrument's own.
  func testWordsCanBeReadOnEveryColour() {
    for t in 0..<4 {
      let ink = Ink.track(t)
      for (ground, name) in [(Ink.ground, "ground"), (Ink.board, "board"), (ink.panel, "panel"), (ink.button, "button")] {
        XCTAssertGreaterThan(Ink.cream.contrast(ground), 4.5, "cream on \(name) \(t)")
      }
      for (ground, name) in [(Ink.ground, "ground"), (ink.panel, "panel")] {
        XCTAssertGreaterThan(ink.say.contrast(ground), 4.5, "say on \(name) \(t)")
        XCTAssertGreaterThan(Ink.quiet.contrast(ground), 4.5, "quiet on \(name) \(t)")
      }
    }
  }

  // MARK: a loop by ear

  /// Four bars laid, one note on the first beat of each: the ring shows it there, and nowhere else.
  func testATakeBecomesARing() {
    var ear = LoopEar()
    for k in 0..<32 { ear.lay(bars: Double(k) / 8 + 0.01, peak: k % 8 == 0 ? 0.5 : 0, notes: k % 8 == 0 ? [60: 0.8] : [:]) }
    ear.close(bars: 4)
    XCTAssertEqual(ear.levels.count, LoopEar.steps)
    for i in 0..<LoopEar.steps {
      XCTAssertEqual(ear.levels[i] > 0.1, i % 8 == 0, "step \(i)")
      XCTAssertEqual(ear.ring[i].notes[60] ?? 0, i % 8 == 0 ? 0.8 : 0, "step \(i)")
    }
  }

  /// One bar on the same ring: four beats, a quarter of it apart.
  func testAShortTakeFillsTheRing() {
    var ear = LoopEar()
    for k in 0..<8 { ear.lay(bars: Double(k) / 8 + 0.01, peak: k == 4 ? 0.5 : 0) }
    ear.close(bars: 1)
    XCTAssertEqual((0..<LoopEar.steps).filter { ear.levels[$0] > 0.1 }, [16, 17, 18, 19])
  }

  /// What is played round the loop later replaces what was there, within two turns; what goes silent fades from it.
  func testTheRingFollowsWhatIsHeard() {
    var ear = LoopEar()
    func turn(_ loud: Set<Int>) {
      for f in 0..<256 { ear.hear(place: Double(f) / 256, peak: loud.contains(f / 8) ? 0.4 : 0, notes: loud.contains(f / 8) ? [48: 1] : [:]) }
    }
    turn([0, 16])
    turn([0, 16])
    XCTAssertGreaterThan(ear.levels[16], 0.3)
    for _ in 0..<12 { turn([8]) }
    XCTAssertGreaterThan(ear.levels[8], 0.3)
    XCTAssertLessThan(ear.levels[16], 0.03)
    XCTAssertNil(ear.ring[16].notes[48])
  }

  /// Drawing never leaves the room it was given, in any state.
  func testRingsAndTilesStayInTheirRoom() {
    var ear = LoopEar()
    for k in 0..<32 { ear.lay(bars: Double(k) / 8, peak: 0.6, notes: [40 + k: 1]) }
    ear.close(bars: 4)
    let rings: [RingLight.State] = [.empty(asks: 0), .empty(asks: 1), .stopped, .plays(at: 0.3), .adds(at: 0.99), .records(at: nil, pulse: 0.5), .records(at: 0.6, pulse: 0), .waits(pulse: 1)]
    for s in rings {
      var list = LightList(room: 400)
      RingLight.draw(s, levels: ear.levels, in: &list, x: 50, y: 50, radius: 34, ink: .sky)
      XCTAssertGreaterThanOrEqual(list.shapes.count, LoopEar.steps, "\(s)")
      inside(list, width: 100, height: 100, "\(s)", soft: 16)
    }
    let tiles: [TileLight.State] = [.empty(selected: true), .empty(selected: false), .stopped, .muted, .plays(at: 0.5), .adds(at: 0), .records(at: 1), .waits(count: 3),
                                    .rests, .comes(0, lays: false), .comes(1, lays: false), .comes(0.5, lays: true)]
    for s in tiles {
      var list = LightList(room: 400)
      TileLight.draw(s, ear.ring, in: &list, x: 10, y: 10, width: 80, height: 60, ink: .orchid)
      inside(list, width: 100, height: 80, "\(s)")
    }
  }

  private func inside(_ list: LightList, width: Float, height: Float, _ what: String, soft: Float = 0) {
    for s in list.shapes {
      XCTAssertTrue(s.centre.x.isFinite && s.centre.y.isFinite && s.extent.x.isFinite && s.colour.w >= 0 && s.colour.w <= 1.001, what)
      XCTAssertTrue(s.centre.x - s.extent.x >= -soft && s.centre.x + s.extent.x <= width + soft, "\(what): \(s.centre.x) by \(s.extent.x)")
      XCTAssertTrue(s.centre.y - s.extent.y >= -soft && s.centre.y + s.extent.y <= height + soft, "\(what): \(s.centre.y) by \(s.extent.y)")
    }
  }

  // MARK: sound pictures

  /// A sound made up here: one band that starts loud and dies away.
  private func made(band: Int, dies: Double) -> SoundPicture {
    var ink = [Float](repeating: 0, count: SoundPicture.count)
    for e in 0..<2 { for t in 0..<SoundPicture.times {
      let s = SoundPicture.seconds * pow(Double(t) / Double(SoundPicture.times - 1), SoundPicture.curve)
      ink[(e * SoundPicture.bands + band) * SoundPicture.times + t] = Float(max(0, 1 - s / dies))
    } }
    return SoundPicture(ink)!
  }

  func testASoundIsSaidInTwoWords() {
    XCTAssertEqual(made(band: 2, dies: 0.4).character, "deep, short")
    XCTAssertEqual(made(band: 20, dies: 60).character, "bright, ringing")
    XCTAssertNil(SoundPicture([0]))
  }

  /// Low tones are in the middle, high ones at the rim; what is loud at the start is at the top.
  func testWhereADotLies() {
    let low = made(band: 1, dies: 0.5).dots(rings: 13).filter { $0.on }, high = made(band: 22, dies: 0.5).dots(rings: 13).filter { $0.on }
    XCTAssertFalse(low.isEmpty || high.isEmpty)
    XCTAssertLessThan(low.map { hypot($0.x, $0.y) }.max()!, 0.45)
    XCTAssertGreaterThan(high.map { hypot($0.x, $0.y) }.min()!, 0.75)
    XCTAssertLessThan(high.map { $0.y }.min()!, -0.75)
    for d in low + high { XCTAssertLessThanOrEqual(hypot(d.x, d.y) + d.r, 1.02) }
    XCTAssertEqual(SoundPicture.place(seconds: SoundPicture.seconds), 1, accuracy: 1e-9)
  }

  /// White in a comparison is only what the touch adds.
  func testComparingASoundWithItselfAddsNothing() {
    let dots = made(band: 8, dies: 2).dots(rings: 13), more = made(band: 18, dies: 2).dots(rings: 13)
    func whites(_ with: [SoundPicture.Dot]) -> Int {
      var list = LightList(room: 4000)
      PictureLight.compare(dots, with: with, in: &list, x: 100, y: 100, radius: 90, ink: .sun)
      return list.shapes.filter { $0.colour.x > 0.99 && $0.colour.y > 0.99 && $0.colour.z > 0.99 }.count
    }
    XCTAssertEqual(whites(dots), 0)
    XCTAssertGreaterThan(whites(more), 10)
  }

  // MARK: the line that says what to do

  private func moment(_ change: (inout Guide.Moment) -> Void) -> Line {
    var m = Guide.Moment()
    m.names = ["Dust Kit", "Afterglow", "Strings", "Reese"]
    change(&m)
    return Guide.line(m)
  }

  func testTheLineWhileALoopIsLaid() {
    let counts = moment { m in
      m.transport.recording = 0
      m.transport.loops[0].state = .armed
      m.transport.count = 3
    }
    XCTAssertEqual(counts.big, "Recording in 3")
    let last = moment { m in
      m.transport.recording = 0
      m.transport.loops[0].state = .rec
      m.transport.target = 4
      m.transport.bar = 4
    }
    XCTAssertEqual(last.big, "Recording, last bar")
    XCTAssertEqual(last.tone, .records)
    let elsewhere = moment { m in
      m.selected = 1
      m.transport.recording = 0
      m.transport.loops[0].state = .dub
      m.transport.loops[0].layers = 1
    }
    XCTAssertEqual(elsewhere.big, "Adding layer 2")
    XCTAssertEqual(elsewhere.small, "Tap Record: Dust Kit loops, then Afterglow records.")
    let next = moment { m in
      (m.selected, m.next) = (1, 1)
      m.transport.recording = 0
      m.transport.loops[0].state = .rec
      (m.transport.target, m.transport.bar) = (4, 3)
    }
    XCTAssertEqual(next.big, "Recording, 2 bars left")
    XCTAssertEqual(next.small, "Then Afterglow records by itself.")
  }

  /// What is happening comes before what was said, that before how a sound is played.
  func testWhatComesFirst() {
    let laid = moment { m in
      m.said = (code: 6, arg: 0)
      m.transport.loops[0].state = .play
    }
    XCTAssertEqual(laid.big, "That’s a loop")
    XCTAssertTrue(moment { $0.said = (code: 999, arg: 0) }.small.contains("home note"))
    XCTAssertTrue(moment { $0.isKit = true }.small.contains("Harder is louder"))
    XCTAssertTrue(moment { $0.home = "F♯" }.small.contains("F♯"))
    for code in 0..<40 { XCTAssertFalse(moment { $0.said = (code: code, arg: 0x21) }.small.isEmpty, "message \(code)") }
  }

  /// A change to the loops says how it is taken back, and the button for that stands beside the words for as long.
  func testTheWayBack() {
    func way(_ code: Int, _ arg: Int, before: Int = 0, undo: Bool = true, redo: Bool = false, _ more: (inout Guide.Moment) -> Void = { _ in }) -> LineOffer? {
      var m = Guide.Moment()
      m.names = ["Dust Kit", "Afterglow", "Strings", "Reese"]
      (m.transport.tempoBefore, m.transport.canUndo, m.transport.canRedo) = (before, undo, redo)
      m.said = (code, arg)
      more(&m)
      return Guide.offer(m)
    }
    // two bars kept in the first place of the first one, at 88 where 100 was
    let kept = 0 | 2 << 8 | 88 << 16
    XCTAssertEqual(way(23, kept, before: 100), .stay(100))
    XCTAssertEqual(LineOffer.stay(100).words, "Stay at 100")
    let line = moment { $0.said = (code: 23, arg: kept) }
    XCTAssertEqual(line.big, "Kept: 2 bars at 88")
    XCTAssertEqual(line.small, "That is the speed you played.")
    XCTAssertEqual(way(23, 0 | 2 << 8), .undo, "kept at the speed there was")
    XCTAssertEqual(moment { $0.said = (code: 23, arg: 0 | 2 << 8) }.big, "Kept: 2 bars")
    XCTAssertEqual(way(12, 1), .undo)
    XCTAssertEqual(way(13, 0), .undo)
    XCTAssertEqual(way(8, 0x21), .undo)
    XCTAssertNil(way(12, 1, undo: false), "nothing can be taken back: no button says so")
    XCTAssertNil(way(17, 0), "that the loops stopped is no change to them")
    XCTAssertNil(way(12, 1) { $0.transport.recording = 0 }, "the line tells of the recording")
    XCTAssertNil(way(12, 1) { $0.note = "Your pack is there." })
    // Undo and Redo themselves: the second one's loop came back, went, came back again; its layer; all of them
    XCTAssertEqual(moment { $0.said = (code: 25, arg: 1 | 1 << 9 | 1 << 10) }.big, "Afterglow’s loop is back.")
    XCTAssertEqual(way(25, 1 | 1 << 9 | 1 << 10, redo: true), .redo)
    XCTAssertEqual(moment { $0.said = (code: 25, arg: 1 | 1 << 10) }.big, "Afterglow’s loop is off.")
    XCTAssertEqual(way(25, 1 | 1 << 8 | 1 << 9 | 1 << 10), .undo, "done again: Undo takes that back")
    XCTAssertEqual(moment { $0.said = (code: 25, arg: 1) }.big, "Afterglow’s last layer is off.")
    XCTAssertEqual(moment { $0.said = (code: 25, arg: 1 | 1 << 9) }.big, "Afterglow’s layer is back.")
    XCTAssertEqual(moment { $0.said = (code: 25, arg: 1 | 1 << 9 | 1 << 10 | 1 << 11) }.big, "Your loops are back.")
    XCTAssertEqual(moment { $0.said = (code: 25, arg: 1 | 3 << 4 | 1 << 9 | 1 << 10) }.small, "It waits in Loops as loop 4.")
    XCTAssertNil(LoopTalk.offer(12, 1, before: 0, undo: true, redo: false, near: true), "the iPad has Undo at its foot")
    XCTAssertEqual(LoopTalk.offer(25, 1, before: 0, undo: true, redo: true, near: true), .redo)
  }

  /// Who has played a while and has no loop hears of the button nobody knows from elsewhere.
  func testKeepThatIsToldOnce() {
    XCTAssertTrue(moment { $0.played = true }.small.contains("Tap Keep that"))
    XCTAssertTrue(moment { ($0.played, $0.isKit) = (true, true) }.small.contains("Tap Keep that"))
    XCTAssertFalse(moment { ($0.played, $0.transport.loops[2].state) = (true, .play) }.small.contains("Keep that"))
    XCTAssertTrue(moment { ($0.played, $0.transport.sustain) = (true, true) }.small.contains("Hold again"), "notes that stay are told first")
  }

  /// A pad's chord by its name: the key's own, and one that is the same on every note.
  func testChordNames() throws {
    let engine = try XCTUnwrap(GlowEngine())
    engine.set(GS_SCALE, 0, 0)                       // (C major)
    func sign(_ note: Int) -> String? { ChordWay.third(note, track: 0, PlayerDials(reading: engine, track: 0), engine).map { ChordWay.sign($0) } }
    XCTAssertEqual([60, 62, 67, 71].map { sign($0) }, ["", "m", "", "°"])
    engine.set(GS_CH_TYPE, 0, 7)
    XCTAssertEqual(sign(60), "sus4")
    engine.set(GS_CH_TYPE, 0, 0)
    engine.set(GS_CH_CPLX, 0, 0)
    XCTAssertEqual(sign(60), "5")
  }

  /// Each page says what a finger does there, in two lines that have room; a loop being laid is told everywhere.
  func testEveryPageHasItsLine() {
    for page in [DeskPage.pads, .chords, .arp, .effects, .beat] {
      for (chords, arp, connected, left) in [(false, false, false, false), (true, true, false, true), (true, true, true, false)] {
        let l = moment {
          $0.page = page
          $0.key = "B♭ minor pentatonic"
          ($0.chords, $0.arp, $0.connected, $0.left) = (chords, arp, connected, left)
        }
        let rows = [l.big].compactMap { $0 } + l.small.split(separator: "\n").map(String.init)
        XCTAssertLessThanOrEqual(rows.count, 2, "\(page)")
        for r in rows { XCTAssertTrue(!r.isEmpty && r.count < 66, r) }
        XCTAssertFalse(rows.isEmpty)
      }
      let taking = moment {
        $0.page = page
        $0.transport.recording = 0
        $0.transport.loops[0].state = .rec
      }
      XCTAssertEqual(taking.tone, .records)
    }
    XCTAssertTrue(moment { ($0.page, $0.twin) = (.effects, "Wobble") }.small.contains("Wobble"))
    XCTAssertTrue(moment { $0.mixer = true }.small.contains("becomes a loop"))
    XCTAssertTrue(moment { ($0.mixer, $0.transport.loops[1].state) = (true, .play) }.small.contains("add a layer"))
    XCTAssertEqual(moment { ($0.page, $0.said) = (.effects, (21, 1)) }.tone, .teaches, "the phrase a finger started is no news")
  }

  // MARK: fingers on glass

  /// A finger that only rests never weighs more than a resting finger may, however large it is, and every finger can
  /// press harder than it rests.
  func testALargeFingerIsNotAPressingOne() {
    var s = FingerSize()
    s.learn(20.8)
    XCTAssertEqual(s.press(20.8, landed: 20.8), 0.55, "one size seen: nothing to tell it from")
    s.learn(41.7)
    XCTAssertEqual(s.place(41.7), 1)
    XCTAssertEqual(s.press(41.7, landed: 41.7), FingerSize.rest, accuracy: 1e-9, "the largest finger, resting")
    XCTAssertEqual(s.press(20.8, landed: 20.8), 0, "the smallest")
    XCTAssertEqual(s.press(31.25, landed: 31.25), 0.5, accuracy: 1e-9, "one between: its place")
    XCTAssertEqual(s.press(41.7, landed: 20.8), 1, "a small finger that grows as large as the largest presses fully")
    s.learn(52.1)                                    // (the thumb flattens: a size never seen before)
    XCTAssertEqual(s.press(52.1, landed: 41.7), 1, accuracy: 1e-9, "a large finger can lean in too")
    var before = -1.0                                // (and nothing jumps on the way there and back)
    for k in 0...100 {
      let p = s.press(20.8 + Double(k) / 100 * 31.3, landed: 47)
      XCTAssertGreaterThanOrEqual(p, before)
      if k > 0 { XCTAssertLessThan(p - before, 0.03) }
      before = p
    }
  }

  // MARK: the loops in rows

  func testTheRowsOfLoops() {
    var s = Snap()
    XCTAssertEqual(Parts.rows(s), 1, "a new song has a place for each instrument")
    XCTAssertEqual(Parts.place(s, 2, 0), .at)
    // two loops of the first instrument, one of the second
    s.slotBars[0][0] = 2
    s.slotBars[0][1] = 4
    s.slotBars[1][0] = 2
    s.running = true
    XCTAssertEqual(Parts.rows(s), 3)
    XCTAssertEqual(Parts.place(s, 0, 1), .waits)
    XCTAssertEqual(Parts.place(s, 0, 2), .free(first: true), "its next one goes under its last")
    XCTAssertEqual(Parts.place(s, 1, 1), .free(first: true))
    XCTAssertEqual(Parts.place(s, 1, 2), .free(first: false))
    XCTAssertEqual(Parts.place(s, 2, 1), .free(first: false), "it has none yet: the first row asks for it")
    XCTAssertTrue(Parts.plays(s, 0))
    XCTAssertFalse(Parts.plays(s, 1))
    XCTAssertFalse(Parts.plays(s, 2), "nothing is in it")
    // on the way
    s.queued[0] = 1
    s.toSwitch = 1.2
    XCTAssertEqual(Parts.place(s, 0, 1), .comes(lays: false))
    XCTAssertEqual(Parts.place(s, 0, 0), .at, "until the line it plays")
    XCTAssertEqual(Parts.beats(s), 2)
    XCTAssertEqual(try XCTUnwrap(Parts.near(s)), 0.7, accuracy: 0.001)
    s.queued[1] = 2
    XCTAssertEqual(Parts.place(s, 1, 2), .comes(lays: true))
    XCTAssertEqual(Parts.rows(s), 4)
    // there
    (s.slot[0], s.queued, s.toSwitch) = (1, [-1, -1, -1, -1], -1)
    XCTAssertEqual(Parts.place(s, 0, 0), .waits)
    XCTAssertFalse(Parts.plays(s, 0))
    XCTAssertTrue(Parts.plays(s, 1))
    // the last row there is
    for r in 0..<Parts.most { s.slotBars[3][r] = 1 }
    XCTAssertEqual(Parts.rows(s), Parts.most)
  }

  /// An instrument that is being recorded keeps its loop until that is done: no countdown to a bar line it will not take.
  func testNothingComesInWhileItsInstrumentIsRecorded() {
    var s = Snap()
    s.slotBars[1] = [2, 2] + [Int](repeating: 0, count: 10)
    s.queued[1] = 1
    s.toSwitch = 2.4
    XCTAssertEqual(Parts.beats(s), 3)
    s.recording = 1
    XCTAssertEqual(Parts.beats(s), 0)
    XCTAssertNil(Parts.near(s))
    XCTAssertEqual(Parts.place(s, 1, 1), .comes(lays: false), "it is still asked for")
    // another one does go on that line
    s.slotBars[0][3] = 1
    s.queued[0] = 3
    XCTAssertEqual(Parts.turning(s.sets), [0])
    XCTAssertEqual(Parts.beats(s), 3)
  }

  /// A loop's notes wait with it, and an empty place that was asked for is recorded once its instrument is there.
  func testTheShelfKeepsWhatWasHeard() {
    var shelf = LoopShelf(tracks: 2), faces = [FaceLife(), FaceLife()], s = [LoopSet(), LoopSet()]
    s[0].bars[0] = 2
    XCTAssertNil(shelf.follow(s, faces: &faces))
    var now = FaceLife.Now()
    now.running = true
    now.loop = FaceLife.Loop(state: .play, bars: 2, place: 0)
    for i in 0..<64 {
      now.loop.place = Double(i % 32) / 32
      now.peak = i % 32 < 16 ? 0.5 : 0
      now.amps = i % 32 < 16 ? [60: 0.5] : [:]
      _ = faces[0].step(now, dt: 1.0 / 30, clock: Double(i) / 30, asked: 99)
    }
    let first = faces[0].ear.ring
    XCTAssertTrue(first.contains { $0.notes[60] != nil })
    // a new one at the third place: asked for, on its way, there
    shelf.lay(0, 2)
    XCTAssertNil(shelf.follow(s, faces: &faces), "the engine has not heard of it yet")
    XCTAssertEqual(shelf.lays, 0)
    s[0].queued = 2
    XCTAssertNil(shelf.follow(s, faces: &faces))
    (s[0].at, s[0].queued) = (2, nil)
    XCTAssertEqual(shelf.follow(s, faces: &faces), 0, "Record is pressed for it now")
    XCTAssertNil(shelf.follow(s, faces: &faces), "once")
    XCTAssertNil(shelf.lays)
    XCTAssertEqual(shelf.drawn[0][0], first, "the one it left waits as it was heard")
    XCTAssertFalse(faces[0].ear.ring.contains { !$0.notes.isEmpty }, "and the new place is empty")
    // back again
    (s[0].at, s[0].bars[2]) = (0, 1)
    XCTAssertNil(shelf.follow(s, faces: &faces))
    XCTAssertEqual(faces[0].ear.ring, first)
    XCTAssertNotNil(shelf.drawn[0][2])
    // cleared: what was heard of it goes as well
    s[0].bars[2] = 0
    XCTAssertNil(shelf.follow(s, faces: &faces))
    XCTAssertNil(shelf.drawn[0][2])
    // called off elsewhere; and dropped by a hand
    shelf.lay(1, 4)
    s[1].queued = 4
    XCTAssertNil(shelf.follow(s, faces: &faces))
    s[1].queued = nil
    XCTAssertNil(shelf.follow(s, faces: &faces))
    XCTAssertNil(shelf.lays)
    shelf.lay(1, 4)
    shelf.drop(0)
    XCTAssertEqual(shelf.lays, 1)
    shelf.drop()
    XCTAssertNil(shelf.lays)
  }

  /// Every iPhone, and an iPad's column: the rows and the faders have their room, and a finger finds each place.
  func testTheRowsFitThePage() {
    for (w, h) in [(343.0, 405.0), (358.0, 480.0), (370.0, 500.0), (408.0, 576.0), (420.0, 700.0), (360.0, 330.0)] {
      for rows in 1...Parts.most {
        let l = PartsLayout(width: w, height: h, rows: rows, clears: rows > 1), at = "\(Int(w))x\(Int(h)), \(rows) rows"
        XCTAssertGreaterThanOrEqual(l.tile, 44, at)
        XCTAssertGreaterThanOrEqual(l.high, 44, at)
        XCTAssertGreaterThanOrEqual(l.fader, 90, at)
        XCTAssertGreaterThanOrEqual(l.shown, l.high, at)
        XCTAssertLessThanOrEqual(4 * l.tile + 4 * PartsLayout.gap + PartsLayout.last, w + 0.01, at)
        XCTAssertLessThanOrEqual(PartsLayout.line + PartsLayout.gap + l.shown + 24 + l.fader + PartsLayout.gap + PartsLayout.mute, h + 0.01, at)
        if l.shown < l.whole - 0.01 {
          let cut = l.shown.truncatingRemainder(dividingBy: l.high + PartsLayout.gap)
          XCTAssertTrue(cut > 10 && cut < l.high - 5 || l.shown == l.high, "a row is cut in its middle, \(at): \(cut)")
        }
      }
    }
  }

  func testTheLineOverTheRows() {
    let one = moment { ($0.mixer, $0.rows, $0.comes) = (true, 3, Guide.Comes(track: 1, row: 1, beats: 3)) }
    XCTAssertEqual(one.big, "Loop 2 in 3 beats")
    XCTAssertTrue(one.small.contains("Afterglow"))
    XCTAssertEqual(moment { $0.comes = Guide.Comes(track: nil, row: 2, beats: 1) }.big, "Row 3 in 1 beat")
    XCTAssertEqual(moment { $0.comes = Guide.Comes(track: nil, row: nil, beats: 2) }.big, "New loops in 2 beats")
    let lays = moment { $0.comes = Guide.Comes(track: 2, row: 1, beats: 4, lays: true) }
    XCTAssertEqual(lays.big, "Recording in 4")
    XCTAssertTrue(moment { ($0.mixer, $0.rows, $0.transport.loops[0].state) = (true, 3, .play) }.small.contains("bring it in"))
    // kept: where the instrument is, or beside what it plays
    XCTAssertTrue(moment { $0.said = (23, 0 | 0 << 4 | 2 << 8) }.small.contains("goes round"))
    let waits = moment { $0.said = (23, 1 | 3 << 4 | 1 << 8) }
    XCTAssertEqual(waits.big, "Kept: 1 bar")
    XCTAssertTrue(waits.small.contains("loop 4"))
    for l in [one, lays, waits] { XCTAssertLessThan(l.small.count, 48, l.small) }
  }

  /// An instrument goes to another of its loops and back: each is drawn as it was heard, and none is taken for a new one.
  func testEachLoopKeepsItsPicture() {
    var f = FaceLife(), n = FaceLife.Now()
    n.running = true
    n.loop = FaceLife.Loop(state: .rec, bars: 0, place: 0, laid: 0, target: 1)
    for k in 0..<8 {
      n.loop.laid = Double(k) / 8
      n.amps = k == 2 ? [60: 0.5] : [:]
      n.peak = k == 2 ? 0.5 : 0
      _ = f.step(n, dt: 0.02, clock: 0, asked: 99)
    }
    n.amps = [:]
    n.peak = 0
    n.loop = FaceLife.Loop(state: .play, bars: 1, place: 0)
    XCTAssertTrue(f.step(n, dt: 0.02, clock: 0, asked: 99).closed)
    let heard = f.ear.ring
    XCTAssertTrue(heard.contains { !$0.notes.isEmpty })
    // to an empty place, and back
    let first = f.change(to: nil)
    XCTAssertEqual(first, heard)
    n.loop = FaceLife.Loop()
    XCTAssertFalse(f.step(n, dt: 0.02, clock: 0, asked: 99).closed)
    XCTAssertTrue(f.ear.ring.allSatisfy { $0.notes.isEmpty })
    _ = f.change(to: first)
    n.loop = FaceLife.Loop(state: .play, bars: 1, place: 0)
    XCTAssertFalse(f.step(n, dt: 0.02, clock: 0, asked: 99).closed, "it was there before")
    XCTAssertEqual(f.ear.ring.map { $0.notes.keys.sorted() }, heard.map { $0.notes.keys.sorted() })
    // kept, where there was none: that is a new one
    var g = FaceLife()
    _ = g.step(FaceLife.Now(), dt: 0.02, clock: 0, asked: 99)
    XCTAssertTrue(g.step(n, dt: 0.02, clock: 0, asked: 99).closed)
  }

  // MARK: what the song does not keep

  private func render(_ engine: GlowEngine, _ frames: Int = 4800) {
    var l = [Float](repeating: 0, count: frames), r = l
    glow_render(engine.raw, &l, &r, Int32(frames), 0)
  }

  /// A new launch: chords, arp and effects are as they were left, and what the song keeps is the song's.
  func testChordsArpAndEffectsAreKept() throws {
    let name = "look-tests-\(getpid())", store = try XCTUnwrap(UserDefaults(suiteName: name))
    defer { store.removePersistentDomain(forName: name) }
    let first = try XCTUnwrap(GlowEngine()), new = Extras.begin(first, store)
    XCTAssertEqual(new.cards.map { $0.kind }, Effects.first)
    XCTAssertEqual(Set(new.cards.map { Effects.family($0.kind, first) }).count, 4, "all four can be heard at once")

    var was = new
    for t in 0..<4 {
      (was.tracks[t].shape, was.tracks[t].strum, was.tracks[t].bass, was.tracks[t].rhythm, was.tracks[t].busy) = (t + 1, 30, true, t + 2, 80)
      (was.tracks[t].chords, was.tracks[t].arp, was.tracks[t].knobs) = (true, true, [0.25, 0.25, 0.25])
    }
    was.cards[1] = EffectDial(kind: 5, x: 0.25, y: 0.75, z: 0.125, stays: true)
    was.keep(in: store)
    let second = try XCTUnwrap(GlowEngine())
    second.set(GS_CH_ON, 2, 1)                       // (what the song put there)
    second.set(GS_MACRO, 1 | 2 << 2, 0.75)
    let back = Extras.begin(second, store)
    render(second)
    XCTAssertEqual(back, Extras(reading: second))
    XCTAssertEqual(back.cards, was.cards)
    for t in 0..<4 {
      var want = was.tracks[t]
      (want.chords, want.arp, want.knobs) = (t == 2, false, [0.5, 0.5, t == 1 ? 0.75 : 0.5])
      XCTAssertEqual(back.tracks[t], want, "\(t)")
    }
    store.set(Data("{\"tracks\":[]}".utf8), forKey: "afterglow.extras.v1")
    XCTAssertNil(Extras.kept(in: store), "what makes no sense is left")
  }

  /// The drummer finds its drums in every kit there is, plays them, does as it is told, and its settings are the song's.
  func testTheBeatPlaysAKit() throws {
    let engine = try XCTUnwrap(GlowEngine())
    XCTAssertEqual(Beat(reading: engine), Beat(), "the engine begins as a new song does")
    let kits = (0..<engine.soundCount).filter { engine.soundIsKit($0) }
    XCTAssertFalse(kits.isEmpty)
    for k in kits {
      let kit = Beat.Kit((0..<16).map { engine.kitPadName(k, pad: $0) })
      for g in Beat.Group.allCases { XCTAssertNotNil(kit.pad(g), "\(engine.soundName(k)) has no \(g.name)") }
    }
    XCTAssertEqual(["Kick 1", "OPEN HAT", "HH closed", "Rim", "808", "Cowbell", "Low Tom", "?"].map(Beat.Role.of), [.kick, .open, .hat, .snare, .kick, .percussion, .tom, .none])
    let some = Beat.Kit(["RIM", "SNARE", "KICK", ""])
    XCTAssertEqual(some.pads(.snare), [1], "a snare before a rim")
    XCTAssertNil(some.pad(.hats))
    XCTAssertEqual(Beat.Kit(["A", "B", ""]).pads(.percussion), [0, 1])

    func heard(_ b: Beat) throws -> Set<Int> {
      let engine = try XCTUnwrap(GlowEngine()), kit = Beat.Kit((0..<16).map { engine.kitPadName(kits[0], pad: $0) })
      engine.set(GS_SOUND, 2, Float(kits[0]))
      b.put(on: engine)
      Beat.seat(kit, track: 2, on: engine)
      XCTAssertEqual(Int(engine.get(GS_GV_LANES)), kit.lanes)
      XCTAssertTrue(engine.post(.screen, PE.groove, 1, 0))
      var groups: Set<Int> = []
      for _ in 0..<200 {
        render(engine, 960)
        let s = try XCTUnwrap(engine.snapshot().flatMap { Snap($0, voices: Int(engine.get(GS_N_VOICES)), fxSlots: Int(engine.get(GS_N_FX_SLOTS))) })
        XCTAssertTrue(s.groove && s.running)
        for v in s.voices {
          XCTAssertEqual(v.track, 2)
          for g in Beat.Group.allCases where kit.pads(g).contains(v.note - 36) { groups.insert(g.rawValue) }
        }
      }
      XCTAssertTrue(engine.post(.screen, PE.groove, 0, 0))
      render(engine)
      let s = try XCTUnwrap(engine.snapshot().flatMap { Snap($0, voices: Int(engine.get(GS_N_VOICES)), fxSlots: Int(engine.get(GS_N_FX_SLOTS))) })
      XCTAssertFalse(s.groove || s.running)
      return groups
    }
    var b = Beat()
    b.busy = [1, 1, 1, 1]
    XCTAssertEqual(try heard(b), [0, 1, 2, 3])
    b.busy = [0, 0.8, 0, 0]
    XCTAssertEqual(try heard(b), [1])

    (b.style, b.swing, b.vary) = (3, 0.4, 0.7)
    var song = Extras.new
    song.beat = b
    XCTAssertEqual(Extras.wear(song, engine).beat, b)
    XCTAssertEqual(try JSONDecoder().decode(Extras.self, from: JSONEncoder().encode(song)), song)
    song.beat = nil
    XCTAssertEqual(Extras.wear(song, engine).beat, Beat(), "a song from before there was a beat has a new one's")
    song.beat = b
    song.beat?.busy = [1]
    XCTAssertFalse(song.sane)
  }

  /// A new song after another one is as the first song was.
  func testANewSongStartsAsTheFirstDid() throws {
    let name = "look-tests-new-\(getpid())", store = try XCTUnwrap(UserDefaults(suiteName: name))
    defer { store.removePersistentDomain(forName: name) }
    let first = Extras.begin(try XCTUnwrap(GlowEngine()), store)
    let engine = try XCTUnwrap(GlowEngine())
    var other = Extras.new
    for t in 0..<4 { (other.tracks[t].shape, other.tracks[t].rhythm, other.tracks[t].stays, other.tracks[t].busy) = (3, 2, true, 90) }
    other.cards = [5, 1, 9, 12].map { EffectDial(kind: $0, x: 0.1, y: 0.9, z: 0.2, stays: true) }
    XCTAssertNotEqual(Extras.wear(other, engine).tracks, first.tracks)
    XCTAssertEqual(Extras.wear(.new, engine), first)
  }

  /// The songs a person has: each comes back as it was put away, and one that cannot be read harms no other.
  func testSongsAreKeptWhole() throws {
    let folder = FileManager.default.temporaryDirectory.appendingPathComponent("shelf-\(UUID().uuidString)")
    defer { try? FileManager.default.removeItem(at: folder) }
    let shelf = SongShelf(folder: folder)
    XCTAssertEqual(shelf.all(), [])
    var song = Song(defaults: [3, 1, 4, 2])
    (song.key, song.tempo, song.tracks[2].mine, song.tracks[1].macros) = (7, 133, "a pack/a sound", [0.1, 0.2, 0.3])
    var book = ChordBook()
    book.give(.sus4, to: 5, track: 1)
    var extras = Extras.new
    extras.cards[1].stays = true
    let loops = Data([0x41, 0x47, 0x4C, 0x4B, 2, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0])
    var one = SavedSong(id: UUID(), name: "Rain", song: song, extras: extras, book: book, loops: loops)
    one.changed = Date(timeIntervalSinceReferenceDate: 1000)
    var two = SavedSong(id: UUID(), name: "Sun", song: Song(defaults: [0, 1, 2, 3]), extras: .new, book: ChordBook(), loops: Data())
    two.changed = Date(timeIntervalSinceReferenceDate: 2000)
    try shelf.write(one)
    try shelf.write(two)
    XCTAssertEqual(shelf.all(), [two, one], "the last one played first, and nothing of either is lost")
    XCTAssertEqual(one.count, 3)
    XCTAssertEqual(two.count, 0)
    func edit(_ s: SavedSong, _ change: (inout [String: Any]) -> Void) throws {
      let file = folder.appendingPathComponent(s.id.uuidString + ".json")
      var j = try XCTUnwrap(JSONSerialization.jsonObject(with: Data(contentsOf: file)) as? [String: Any])
      change(&j)
      try JSONSerialization.data(withJSONObject: j).write(to: file)
    }
    try edit(one) { $0["extras"] = ["tracks": [Int]()] }
    XCTAssertEqual(shelf.read(one.id)?.extras, .new, "dials that make no sense do not cost the song")
    XCTAssertEqual(shelf.read(one.id)?.loops, loops)
    try edit(two) { $0["format"] = SavedSong.format + 1 }
    XCTAssertNil(shelf.read(two.id), "a newer app's song is left alone")
    try edit(one) { $0["loops"] = nil }
    XCTAssertEqual(shelf.all(), [], "one whose loops are gone is not opened as if it had none")
    try shelf.remove(one.id)
    XCTAssertThrowsError(try shelf.remove(one.id))
  }

  func testAnOpeningCutShortIsFinished() {
    let a = UUID(), b = UUID(), old = Data([1]), new = Data([2]), played = Data([3])
    XCTAssertEqual(SongShelf.rest(open: a, coming: b, kept: old, before: old), .all, "nothing had come yet")
    XCTAssertEqual(SongShelf.rest(open: b, coming: b, kept: old, before: old), .loops, "its settings had, and stay as they are now")
    XCTAssertEqual(SongShelf.rest(open: b, coming: b, kept: new, before: old), .nothing)
    XCTAssertEqual(SongShelf.rest(open: b, coming: b, kept: played, before: old), .nothing, "what was played since is not lost")
    XCTAssertEqual(SongShelf.rest(open: b, coming: b, kept: new, before: nil), .nothing)
  }

  func testARecordingCutShortIsMended() throws {
    let files = FileManager.default, folder = files.temporaryDirectory.appendingPathComponent("cut-\(UUID().uuidString)")
    defer { try? files.removeItem(at: folder) }
    let from = folder.appendingPathComponent("from"), to = folder.appendingPathComponent("to")
    XCTAssertEqual(CutTake.rescue(from: from, to: to), 0)
    try files.createDirectory(at: from, withIntermediateDirectories: true)
    func four(_ n: Int) -> [UInt8] { (0..<4).map { UInt8(truncatingIfNeeded: n >> (8 * $0)) } }
    func words(_ s: String) -> [UInt8] { [UInt8](s.utf8) }
    // (a head whose lengths were never filled in, a piece of padding, two frames and half a one)
    var head: [UInt8] = []
    for piece in [words("RIFF"), four(0), words("WAVEfmt "), four(16), [UInt8](repeating: 7, count: 16), words("FLLR"), four(10), [UInt8](repeating: 0, count: 10), words("data")] { head += piece }
    let sound: [UInt8] = (1...15).map { UInt8($0) }
    try Data(head + four(0) + sound).write(to: from.appendingPathComponent("Rain.wav"))
    try Data(head + four(0)).write(to: from.appendingPathComponent("Silence.wav"))
    try Data([1, 2, 3]).write(to: from.appendingPathComponent("Nothing.wav"))
    XCTAssertEqual(CutTake.rescue(from: from, to: to), 1)
    XCTAssertEqual(try files.contentsOfDirectory(atPath: from.path), [])
    XCTAssertEqual(try files.contentsOfDirectory(atPath: to.path), ["Rain.wav"])
    var whole: [UInt8] = head + four(12)
    whole += sound.prefix(12)
    whole.replaceSubrange(4..<8, with: four(whole.count - 8))
    XCTAssertEqual([UInt8](try Data(contentsOf: to.appendingPathComponent("Rain.wav"))), whole)
  }

  func testSongsAndRecordingsHaveNames() throws {
    XCTAssertEqual(SongShelf.newName(beside: []), "Song 1")
    XCTAssertEqual(SongShelf.newName(beside: ["Song 1", "Song 3"]), "Song 2")
    XCTAssertEqual(SongShelf.copyName(of: "Rain", beside: ["Rain"]), "Rain copy")
    XCTAssertEqual(SongShelf.copyName(of: "Rain", beside: ["Rain", "Rain copy"]), "Rain copy 2")
    XCTAssertEqual(SongShelf.tidy("  Late\nnight "), "Late night")
    XCTAssertNil(SongShelf.tidy(" \n "))
    let zone = try XCTUnwrap(TimeZone(identifier: "UTC")), then = Date(timeIntervalSince1970: 0)
    XCTAssertEqual(SongShelf.soundFile("A/B: c", then, zone: zone), "A B  c 1970-01-01 00.00.00.wav")
    XCTAssertEqual(SongShelf.soundFile("..", then, zone: zone), "Song 1970-01-01 00.00.00.wav")
  }

  /// The rings know where the arp is only while it plays.
  func testTheRingsFollowTheArp() throws {
    let engine = try XCTUnwrap(GlowEngine())
    engine.select(track: 1)
    engine.set(GS_ARP_ON, 1, 1)
    render(engine)
    _ = engine.snapshot()
    XCTAssertEqual(engine.arpSteps(track: 1), [])
    engine.midi(.screen, pad: true, 0x91, 60, 100)
    var seen: Set<Int> = []
    for _ in 0..<24 {
      render(engine)
      _ = engine.snapshot()
      let at = engine.arpSteps(track: 1)
      XCTAssertEqual(at.count, 3)
      if let k = at.first { seen.insert(k) }
      XCTAssertEqual(engine.arpSteps(track: 2), [])
    }
    XCTAssertGreaterThan(seen.count, 3)
  }

  // MARK: pads

  /// The home note is the closest to home, the fifth next; a lit pad's dots never leave its square by more than a glow.
  func testHowNearHome() {
    for minor in [true, false] {
      let all = (0..<12).map { Home.strength($0, minor: minor) }
      XCTAssertEqual(all.max(), all[0])
      XCTAssertGreaterThan(all[7], all[1])
      XCTAssertEqual(Home.strength(-12, minor: minor), all[0])
    }
    XCTAssertEqual(PadTile.weight(ofDrum: "KICK"), 1)
    XCTAssertLessThan(PadTile.weight(ofDrum: "CLOSED HAT"), PadTile.weight(ofDrum: "SNARE"))
  }

  /// Ten fingers at once fit the room the pads' surface gives its shapes, and a gesture's little picture its own.
  func testTheHeaviestPicturesFit() {
    var list = LightList(room: 100_000)
    var scene = PadScene()
    scene.side = 5
    scene.size = 390
    scene.tiles = Array(repeating: PadTile(kind: .scale, strength: 0.5), count: 25)
    let fingers = (0..<10).map { i in
      PadTouch(x: 39 + Double(i % 5) * 78, y: 39 + Double(i / 5) * 78, press: 1, age: 0.3,
               trail: (0..<24).map { PadTouch.Step(x: Double($0), y: Double($0), age: Double($0) / 50) })
    }
    PadLight.draw(scene, touches: fingers, rings: [], at: (x: 0, y: 0), in: &list)
    XCTAssertLessThan(list.shapes.count, PadLight.room)
    for g in [PadLight.Gesture.strike, .press, .glide, .slide, .lift] {
      var small = LightList(room: 1000)
      PadLight.draw(g, size: 54, at: (0, 0), ink: .sun, in: &small)
      XCTAssertGreaterThan(small.shapes.count, 3, "\(g)")
      XCTAssertLessThan(small.shapes.count, 300, "\(g)")
    }
  }

  /// A pad that plays is lit as a whole, more the harder it is pressed, a loop's less than a finger's, and goes out by
  /// itself; what lies on it can still be told from it.
  func testAPadIsLitWhileItPlays() {
    XCTAssertGreaterThan(PadLamp.finger(press: 0.9, age: 1), PadLamp.finger(press: 0.1, age: 1) + 0.2)
    XCTAssertGreaterThan(PadLamp.finger(press: 0.1, age: 0), PadLamp.finger(press: 0.1, age: 1) + 0.15, "it flashes as it lands")
    XCTAssertEqual(PadLamp.finger(press: 0.1, age: 0, calm: true), PadLamp.finger(press: 0.1, age: 1), "and does not with Reduce Motion")
    XCTAssertLessThan(PadLamp.other(sounds: 1), PadLamp.finger(press: 0.1, age: 1) + 0.0001)
    var v = PadLamp.finger(press: 1, age: 0), t = 0.0
    XCTAssertLessThanOrEqual(v, PadLamp.most)
    while v > 0 && t < 2 { (v, t) = (PadLamp.next(v, to: 0, dt: 1.0 / 120), t + 1.0 / 120) }
    XCTAssertGreaterThan(t, 0.1)
    XCTAssertLessThan(t, 0.4)

    var scene = PadScene(), dark = LightList(room: 5000), lit = LightList(room: 5000)
    scene.tiles = Array(repeating: PadTile(kind: .scale, strength: 0.4), count: 25)
    PadLight.draw(scene, touches: [], rings: [], at: (0, 0), in: &dark)
    scene.lit = (0..<25).map { $0 == 12 ? PadLamp.most : 0 }
    PadLight.draw(scene, touches: [], rings: [], at: (0, 0), in: &lit)
    XCTAssertEqual(dark.shapes.count, lit.shapes.count, "it costs no shape")
    XCTAssertEqual(zip(dark.shapes, lit.shapes).filter { $0.colour != $1.colour }.count, 1)
    for ink in Ink.of { XCTAssertGreaterThan(ink.deep.mix(ink.main, PadLamp.most).contrast(ink.hot), 1.7) }
  }

  /// What a knob takes away is shown as well as what it adds.
  func testAPictureShowsWhatIsTakenAway() {
    let soft = made(band: 8, dies: 2).dots(rings: 13), other = made(band: 18, dies: 2).dots(rings: 13)
    var list = LightList(room: 2 * 1400)
    PictureLight.changed(soft, to: other, in: &list, x: 100, y: 100, radius: 90, ink: .sky, strength: 1, hollow: true)
    XCTAssertGreaterThan(list.shapes.filter { $0.kind == LightShape.ring }.count, 10)
    XCTAssertLessThan(list.shapes.count, list.room)
    let half = soft[40].toward(other[40], 0.5)
    XCTAssertEqual(half.r, (soft[40].r + other[40].r) / 2, accuracy: 1e-9)
  }

  // MARK: a face, and the iPad's drawing

  /// A note starts the picture and ends it; a take that closes says so once; nothing moves when nothing sounds.
  func testAFaceLivesAndRests() {
    var f = FaceLife(), n = FaceLife.Now()
    XCTAssertTrue(f.step(n, dt: 0.02, clock: 0, asked: 99).still)
    n.amps = [60: 0.5]
    n.peak = 0.5
    XCTAssertFalse(f.step(n, dt: 0.02, clock: 0, asked: 99).still)
    XCTAssertNotNil(f.at)
    n.amps = [:]
    n.peak = 0
    for _ in 0..<200 { _ = f.step(n, dt: 0.02, clock: 0, asked: 99) }
    XCTAssertNil(f.at)
    n.loop = FaceLife.Loop(state: .rec, laid: 0.5, target: 2)
    n.peak = 0.6
    XCTAssertFalse(f.step(n, dt: 0.02, clock: 0, asked: 99).closed)
    XCTAssertEqual(f.place, 0.25, accuracy: 0.001)
    n.loop = FaceLife.Loop(state: .play, bars: 2, place: 0.26)
    n.running = true
    XCTAssertTrue(f.step(n, dt: 0.02, clock: 0, asked: 99).closed)
    XCTAssertFalse(f.step(n, dt: 0.02, clock: 0, asked: 99).closed)
    XCTAssertGreaterThan(f.ear.levels[8], 0.5)               // (heard where it was laid: a quarter of the way round)
  }

  /// A later loop goes with the bars that run already: begun in the middle of one, it closes in the middle of itself, and
  /// what was heard first stands there.
  func testATakeBegunInTheMiddleOfABar() {
    var f = FaceLife(), n = FaceLife.Now()
    n.peak = 0.6
    n.loop = FaceLife.Loop(state: .rec, laid: 0, target: 2)
    _ = f.step(n, dt: 0.02, clock: 0, asked: 99)
    n.peak = 0
    n.loop.laid = 1.999
    _ = f.step(n, dt: 0.02, clock: 0, asked: 99)
    n.loop = FaceLife.Loop(state: .play, bars: 2, place: 0.25)
    XCTAssertTrue(f.step(n, dt: 0.02, clock: 0, asked: 99).closed)
    XCTAssertEqual(f.ear.levels.firstIndex { $0 > 0.5 }, 8)
    XCTAssertLessThan(f.ear.levels[0], 0.02)
  }

  /// The take's own time, from its bar alone.
  func testHowFarATakeIs() {
    var c = TakeClock()
    XCTAssertEqual(c.laid(records: false, bar: 3, clock: 10, tempo: 120), 0)
    XCTAssertEqual(c.laid(records: true, bar: 1, clock: 11, tempo: 120), 0)
    XCTAssertEqual(c.laid(records: true, bar: 1, clock: 12, tempo: 120), 0.5, accuracy: 1e-9)
    XCTAssertEqual(c.laid(records: true, bar: 1, clock: 14, tempo: 120), 1, accuracy: 1e-9)    // (it waits for the engine's word)
    XCTAssertEqual(c.laid(records: true, bar: 2, clock: 14.1, tempo: 120), 1, accuracy: 1e-9)
    XCTAssertEqual(c.laid(records: true, bar: 2, clock: 15.1, tempo: 120), 1.5, accuracy: 1e-9)
    XCTAssertEqual(c.laid(records: false, bar: 2, clock: 16, tempo: 120), 0)
    XCTAssertEqual(c.laid(records: true, bar: 1, clock: 30, tempo: 120), 0)                    // (the next take)
  }

  /// A finger on a keyboard finds the key it is over, and sounds the key it slides to.
  func testKeys() {
    let b = KeyBoard(low: 48, whites: 14)
    XCTAssertEqual(b.high, 71)
    XCTAssertEqual(b.keys(width: 700, height: 200).count, 24)
    XCTAssertEqual(b.key(atX: 25, y: 190, width: 700, height: 200)?.note, 48)
    XCTAssertEqual(b.key(atX: 50, y: 30, width: 700, height: 200)?.note, 49)
    XCTAssertEqual(b.key(atX: 699, y: 30, width: 700, height: 200)?.note, 71)
    XCTAssertNil(b.key(atX: 720, y: 30, width: 700, height: 200))
    for k in b.keys(width: 700, height: 200) { XCTAssertEqual(b.pitch(atX: k.middle, width: 700), Double(k.note), accuracy: 0.0001) }
    XCTAssertLessThan(b.pitch(atX: 0, width: 700), 48)
    XCTAssertGreaterThan(b.pitch(atX: 700, width: 700), 71)
  }

  /// The pads of a layout: rows from the bottom, notes of the scale only where the layout says so.
  func testLayouts() {
    let minor = [0, 2, 3, 5, 7, 8, 10], look = { (n: Int, _: Int) in PadTile(kind: n % 12 == 0 ? .home : .scale, strength: 0.5) }
    let keys = TouchLayout([TouchLayout.Zone(kind: .grid, x: 0, y: 0, w: 15, h: 12, columns: 5, rows: 4, rowStep: 5),
                            TouchLayout.Zone(kind: .strip, x: 0, y: 12, w: 15, h: 3)], home: 48, scale: minor, tile: look)
    XCTAssertEqual(keys.pads.count, 20)
    XCTAssertEqual(keys.controls.count, 1)
    XCTAssertEqual(keys.pad(0.5, 11.5).map { keys.pads[$0].note }, 48)
    XCTAssertEqual(keys.pad(1, 7).map { keys.pads[$0].note }, 53)
    XCTAssertNil(keys.pad(7, 13))
    let harp = TouchLayout([TouchLayout.Zone(kind: .grid, x: 0, y: 0, w: 15, h: 12, columns: 8, rows: 2, degrees: true)], home: 48, scale: minor, tile: look)
    XCTAssertEqual(harp.pads.prefix(8).map { $0.note }, [48, 50, 51, 53, 55, 56, 58, 60])
    XCTAssertEqual(harp.pads[8].note, 60)
    let high = TouchLayout([TouchLayout.Zone(kind: .grid, x: 0, y: 0, w: 15, h: 12, columns: 5, rows: 4, rowStep: 5)], home: 120, scale: minor, tile: look)
    XCTAssertEqual(high.pads.last?.note, -1)
  }

  /// A drag on the stage is a mix, and every place of it is on the stage.
  func testTheStageIsAMixer() {
    for plan in [StagePlan(width: 1093, height: 330), StagePlan(width: 1326, height: 420), StagePlan(width: 704, height: 300)] {
      for t in 0..<StagePlan.players {
        for level in [0.0, 0.5, 1.0] {
          for pan in [-1.0, 0, 1] {
            let p = plan.place(t, level: level, pan: pan)
            XCTAssertGreaterThan(p.x - p.radius, 0, "\(t)")
            XCTAssertLessThan(p.x + p.radius, plan.width)
            XCTAssertGreaterThan(p.y - p.radius, 0)
            XCTAssertLessThan(p.floor, plan.height)
          }
        }
        let all = (0..<4).map { plan.place($0, level: 1, pan: 0) }
        XCTAssertEqual(plan.player(all[t].x, all[t].y, places: all), t)
      }
      let m = plan.moved(0, dx: 30, dy: 30, level: 0.5, pan: 0)
      XCTAssertGreaterThan(m.level, 0.5)
      XCTAssertGreaterThan(m.pan, 0)
      XCTAssertEqual(plan.moved(0, dx: 2, dy: 0, level: 0.5, pan: 0).pan, 0)
    }
    XCTAssertEqual(StagePlan.said(level: 0.8, pan: 0), "80 %, in the middle")
    XCTAssertEqual(StagePlan.said(level: 0.5, pan: -0.2), "50 %, a little left")
  }

  /// The fullest pictures of the iPad fit in the room their views have.
  func testTheIPadsPicturesFit() {
    let ink = Ink.sky, wide = 860.0, high = 300.0
    var b = KeyBoard(low: 36, whites: 21, ink: ink), list = LightList(room: 100_000)
    b.tiles = (36...b.high).map { _ in PadTile(kind: .scale, strength: 0.5) }
    let fingers = (0..<10).map { i in PadTouch(x: Double(i) * wide / 10, y: high * 0.6, press: 1, age: 1, trail: (0..<24).map { PadTouch.Step(x: Double(i) * wide / 10 + Double($0), y: high * 0.5, age: 0.1) }) }
    KeyLight.draw(b, width: wide, height: high, touches: fingers, rings: [], lit: Dictionary(uniqueKeysWithValues: (36...b.high).map { ($0, 1.0) }), held: [], at: (0, 0), in: &list)
    XCTAssertLessThanOrEqual(list.shapes.count, KeyLight.room)
    list.clear()
    let l = TouchLayout([TouchLayout.Zone(kind: .grid, x: 0, y: 0, w: 15, h: 12, columns: 5, rows: 5, rowStep: 5), TouchLayout.Zone(kind: .square, x: 0, y: 6, w: 15, h: 6, control2: 1),
                         TouchLayout.Zone(kind: .strip, x: 0, y: 12, w: 15, h: 3, control: 2)], home: 48, scale: [], tile: { _, _ in PadTile(kind: .home, strength: 1) })
    let all = (0..<10).map { PadTouch(x: Double($0) * 40, y: Double($0) * 40, press: 1, age: 1, trail: (0..<24).map { PadTouch.Step(x: Double($0) * 16, y: 200, age: 0.1) }) }
    LayoutLight.draw(l, values: [1, 1, 1, 1], touches: all, rings: [], size: 400, ink: ink, at: (0, 0), in: &list)
    XCTAssertLessThanOrEqual(list.shapes.count, LayoutLight.room)
    list.clear()
    let plan = StagePlan(width: 1326, height: 460), places = (0..<4).map { plan.place($0, level: 1, pan: 0) }
    StageLight.floor(plan, places.enumerated().map { StageLight.Light(place: $1, ink: Ink.track($0), on: 1) }, in: &list)
    let flat = SoundPicture([Float](repeating: 1, count: SoundPicture.count))!
    for t in 0..<4 {
      var f = FaceLife(), n = FaceLife.Now()
      n.loop = FaceLife.Loop(state: .play, bars: 4, place: 0.2)
      n.running = true
      n.amps = [60: 1]
      _ = f.step(n, dt: 0.02, clock: 0, asked: 99)
      f.draw(flat.dots(rings: 13), in: &list, x: places[t].x, y: places[t].y, radius: places[t].radius, ink: Ink.track(t), muted: false, calm: false, grain: 2)
    }
    XCTAssertLessThanOrEqual(list.shapes.count, StageLight.room)
  }

  /// "Show me" leans in, slides, glides a note and lets go; a kit's bar lifts between its hits.
  func testShowMe() {
    XCTAssertEqual(ShowMe.note(0)?.finger, ShowMe.Finger(press: 0.05))
    XCTAssertGreaterThan(ShowMe.note(1.8)?.finger?.press ?? 0, 0.9)
    XCTAssertEqual(ShowMe.note(5.3)?.finger?.right ?? 0, 1, accuracy: 0.001)
    XCTAssertEqual(ShowMe.note(5.3, right: false)?.finger?.right ?? 0, -1, accuracy: 0.001)
    XCTAssertNotNil(ShowMe.note(6))
    XCTAssertNil(ShowMe.note(6)?.finger)
    XCTAssertNil(ShowMe.note(6.7))
    XCTAssertEqual(ShowMe.kit(0.05)?.down, true)
    XCTAssertEqual(ShowMe.kit(0.3)?.down, false)
    XCTAssertEqual(ShowMe.kit(0.36)?.pad, 6)
    XCTAssertNil(ShowMe.kit(3.2))
  }
}
