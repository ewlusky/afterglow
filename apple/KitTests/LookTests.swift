// The look's own tests (apple/Look, apple/App/Guide.swift and Extras.swift): what is drawn, said and kept, without a screen,
// and one song opened in place of another.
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

  // MARK: how long a loop gets

  /// The lengths that go round together with the loops there are (app/ag_loops.h lp_fits has the same rule).
  func testALoopsLength() throws {
    for n in LoopLength.all { XCTAssertTrue(LoopLength.fits(n, first: 0), "\(n) bars for the first one") }
    for m in 1...8 { for n in LoopLength.all { XCTAssertTrue(LoopLength.fits(n, first: m), "\(n) bars beside \(m)") } }
    XCTAssertFalse(LoopLength.fits(3, first: 4), "3 bars never come round with 4")
    XCTAssertTrue(LoopLength.open(0, first: 5, laid: 7))
    XCTAssertFalse(LoopLength.open(2, first: 0, laid: 3), "its second bar has gone by")
    XCTAssertTrue(LoopLength.open(4, first: 0, laid: 4))

    var s = Snap()
    XCTAssertEqual(LoopLength.meter(s.loops[0], s, lays: false, asked: 4), LoopLength.Meter(bars: 4))
    s.running = true
    s.beat = 3
    s.bar = 2
    s.target = 4
    s.loops[0].state = .rec
    XCTAssertEqual(LoopLength.meter(s.loops[0], s, lays: true, asked: 4), LoopLength.Meter(bars: 4, at: 1, part: 0.75, records: true))
    s.target = 0
    XCTAssertEqual(LoopLength.meter(s.loops[0], s, lays: true, asked: 0).bars, 2, "as many as were played so far")
    s.loops[0] = Snap.Loop(state: .play, bars: 8, layers: 1, pos: 0.5)
    XCTAssertEqual(LoopLength.meter(s.loops[0], s, lays: false, asked: 4), LoopLength.Meter(bars: 8, at: 4, part: 0))

    var song = Song(defaults: [0, 1, 2, 3])
    song.length = 8
    XCTAssertEqual(try JSONDecoder().decode(Song.self, from: JSONEncoder().encode(song)).length, 8)
    song.length = 5
    song.tidy(sounds: 9, scales: 9, defaults: [0, 1, 2, 3])
    XCTAssertEqual(song.length, 0)
  }

  // MARK: a loop by ear

  /// Four bars laid, one note on the first beat of each: the ring shows it there, and nowhere else.
  /// An effect's picture is drawn from its id: always the same, not empty, and mostly unlike the others'.
  func testAnEffectHasAPictureOfItsOwn() {
    let all = ["Straight", "Tape Room", "Short and Dry", "Rocket", "Falling Down", "Underneath"].map { SoundPicture.effect("/module/a.eff.b/" + $0) }
    XCTAssertEqual(all[0], SoundPicture.effect("/module/a.eff.b/Straight"))
    for p in all {
      XCTAssertTrue(p.ink.allSatisfy { $0 >= 0 && $0 <= 1 })
      XCTAssertGreaterThan(p.ink.reduce(0, +) / Float(p.ink.count), 0.1)
    }
    XCTAssertTrue(all.dropFirst().contains { $0 != all[0] })
  }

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
    was.cards[2].to = 3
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
    XCTAssertEqual(second.get(GS_FX_TO, 2), 4, "the third effect is the fourth player's alone")
    XCTAssertEqual(second.get(GS_FX_TO, 1), 0)
    // two of one family take turns, unless each has a player of its own
    var two = [EffectDial(kind: 1, stays: true), EffectDial(kind: 2, to: 1)]
    let shares = { Effects.shares($0, $1, second) }
    XCTAssertTrue(shares(1, 2))
    two.leave(1, on: true, shares: shares)
    XCTAssertTrue(two[0].stays && two[1].stays)
    two[0].to = 1
    two.leave(1, on: true, shares: shares)
    XCTAssertFalse(two[0].stays)
    // a song from before there was this: on everything
    let old = Data("{\"kind\":3,\"x\":0.5,\"y\":0.5,\"z\":0.5,\"stays\":false}".utf8)
    XCTAssertNil(try JSONDecoder().decode(EffectDial.self, from: old).to)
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

  /// Every knob of every synth that is built in: on a page once, turned all the way, put back, and the same after the song was
  /// closed and opened.
  /// What sounds are found by is made once for a library, however often is looked; a large one is looked through in no time.
  func testALargeLibraryIsFoundIn() {
    let index = SoundIndex<Int>()
    var made = 0
    func read(_ age: Int) {
      index.read(at: age) {
        made += 1
        return (0..<10_000).map { .init(id: "mine/\($0)", name: "Sound \($0)", about: $0 % 7 == 0 ? "Été bass" : "Deep pads", sound: $0) }
      }
    }
    for _ in 0..<50 { read(1) }
    XCTAssertEqual(made, 1)
    XCTAssertEqual(index.find("sound 777").first?.sound, 777)
    XCTAssertEqual(index.find("ete bass 7").prefix(2).map { $0.sound }, [7, 70])
    XCTAssertEqual(index.of(["mine/5", "mine/none", "mine/3"]).map { $0.sound }, [5, 3])
    let from = Date()
    for _ in 0..<5 { _ = index.find("nothing of that name") }
    let each = Date().timeIntervalSince(from) / 5
    print("a search among 10,000 sounds: \(Int(each * 1000)) ms")
    XCTAssertLessThan(each, 0.5)                          // (not made for speed here: a tenth of that on a phone)
    read(2)
    XCTAssertEqual(made, 2)
  }

  /// The packs as their page shows them: on, off, lent to the song, and what a player waits for.
  func testThePacksOnTheirPage() throws {
    func pack(_ json: String) throws -> GlowPackFile { try GlowPackFile(Data(json.utf8)) }
    let low = try pack(##"{"glowpack":1,"id":"low-end","name":"Low End","line":"Basses","version":2,"colours":["#112233","#445566"],"cover":"cover.jpg","needs":["shared","gone"],"sounds":[{"id":"low-end/Sub","name":"Sub One","category":"Bass","engine":"Equator2","tags":["warm"]},{"id":"low-end/Odd","name":"Odd","category":"Kazoo"}]}"##)
    let air = try pack(##"{"glowpack":1,"id":"air","name":"Air"}"##), shared = try pack(##"{"glowpack":1,"id":"shared","name":"Shared sets","kind":"samples"}"##)
    var rack = PackRack()
    rack.here = [PackRack.Here(pack: low, file: "Low End.zip", bytes: 9, isOpen: false, why: nil, picture: nil, colours: low.colours), PackRack.Here(pack: air, file: "Air.zip", bytes: 5, isOpen: true, why: nil, picture: nil, colours: air.colours),
                 PackRack.Here(pack: shared, file: "s.zip", bytes: 7, isOpen: true, why: nil, picture: nil, colours: shared.colours)]
    rack.plain = [PackRack.Plain(file: "Old Pack.zip", bytes: 3, sounds: [])]
    rack.on = ["air"]
    rack.players = [nil, "/pack/low-end/Sub", "Old Pack.zip/Old/Bell", "/pack/low-end/Sub\u{1F}more"]
    var cards = rack.cards
    XCTAssertEqual(cards.map { $0.name }, ["Air", "Low End", "Old Pack"], "recordings are no pack to choose")
    XCTAssertEqual(cards.map { $0.state }, [.on, .lent, .on])
    XCTAssertEqual(cards.map { $0.players }, [[], [1, 3], [2]])
    XCTAssertEqual(cards.map { $0.plain }, [false, false, true])
    XCTAssertEqual(cards[1].needs, [PackNeed(id: "shared", name: "Shared sets", bytes: 7, here: true), PackNeed(id: "gone", name: "gone", bytes: 0, here: false)])
    XCTAssertEqual(cards[1].sounds.map { $0.id }, ["/pack/low-end/Sub", "/pack/low-end/Odd"], "what is in it is known while it is off")
    XCTAssertEqual(cards[1].sounds.map { $0.shelf }, [.bass, .textures])

    rack.players = []
    XCTAssertEqual(rack.cards[1].state, .off)
    rack.moving = ["low-end"]
    XCTAssertEqual(rack.cards[1].state, .loading)
    rack.moving = []
    rack.here[0] = PackRack.Here(pack: low, file: "Low End.zip", bytes: 9, isOpen: false, why: "Part of it is missing.", picture: nil, colours: low.colours)
    rack.on = ["low-end"]
    cards = rack.cards
    XCTAssertEqual(cards[1].state, .cannot("Part of it is missing."))
    XCTAssertEqual(cards[0].state, .off)

    XCTAssertEqual(rack.line(of: "/pack/low-end/Sub\u{1F}more")?.name, "Sub One")
    XCTAssertNil(rack.line(of: "Old Pack.zip/Old/Bell"))
    XCTAssertEqual(rack.name(of: "/pack/low-end/Sub"), "Low End")
    XCTAssertEqual(rack.name(of: "/pack/lost/Sub"), "lost")
    XCTAssertEqual(rack.name(of: "Old Pack.zip/Old/Bell"), "Old Pack.zip")

    rack.here[0] = PackRack.Here(pack: low, file: "Low End.zip", bytes: 9, isOpen: false, why: nil, picture: "Covers.zip 2 80", colours: [1, 2])
    XCTAssertEqual(rack.cards.map { $0.picture }, [nil, "Covers.zip 2 80", nil], "as the library says, not as the pack does")
    XCTAssertEqual(rack.cards[1].colours, [1, 2])
    XCTAssertEqual(PackRack.says(adding: "Low End.zip", 2, of: 28), "Adding 3 of 28: Low End")
    XCTAssertEqual(PackRack.says(adding: "Air.zip", 0, of: 1), "Adding Air")
  }

  func testEverySoundHasAShelf() {
    XCTAssertEqual((0..<7).map { Shelf(category: $0) }, [.keys, .plucks, .bass, .leads, .pads, .textures, .drums])
    XCTAssertEqual(Shelf.own("STRINGS", category: 4), .strings)
    XCTAssertEqual(Shelf.own("REESE", category: 2), .bass)
    XCTAssertEqual(Shelf.synth("atelier.syn.larynx", category: 3), .voices)
    XCTAssertEqual(Shelf.synth("atelier.syn.prism", category: 4), .pads)
    XCTAssertEqual(Shelf(said: " lead"), .leads)
    XCTAssertNil(Shelf(said: "Kazoo"))
  }

  /// The knobs every sound has: what does nothing on a sound is not there, one that only adds begins at nothing, and what stands as
  /// the sound was made is not kept.
  func testTheKnobsOfEverySound() {
    let ways: (Int) -> Int = { $0 == 0 ? 3 : $0 == 1 ? 2 : $0 == 2 ? 1 : $0 == 3 ? 0 : 3 }
    let made = ShapeKnobs.pages(turned: [:], has: ways)
    XCTAssertEqual(made.map { $0.name }, ["Sound", "Shape", "Space", "Hand"])
    XCTAssertEqual(made.flatMap { $0.knobs }.count, ShapeKnobs.count - 1)
    XCTAssertEqual(made[0].knobs.prefix(3).map { $0.at }, [0.5, 0, 1])
    XCTAssertFalse(made.flatMap { $0.knobs }.contains { $0.moved || $0.says != "As made" })
    for n in 0..<ShapeKnobs.count { XCTAssertEqual(ShapeKnobs.key(n).flatMap { ShapeKnobs.number($0) }, n) }
    var turned = ShapeKnobs.turn("shape.bright", to: 0, ways: 3, turned: [:])
    turned = ShapeKnobs.turn("shape.res", to: 0.25, ways: 2, turned: turned)
    turned = ShapeKnobs.turn("shape.drive", to: 0.25, ways: 1, turned: turned)
    XCTAssertEqual(turned, ["shape.bright": -1, "shape.res": 0.25, "shape.drive": -0.75])
    XCTAssertEqual(ShapeKnobs.pages(turned: turned, has: ways)[0].knobs.prefix(3).map { $0.at }, [0, 0.25, 0.25])
    XCTAssertEqual(ShapeKnobs.pages(turned: turned, has: ways)[0].knobs.prefix(3).map { $0.says }, ["−100", "+25", "−75"])
    for (k, w) in [("shape.bright", 3), ("shape.res", 2), ("shape.drive", 1)] { turned = ShapeKnobs.turn(k, to: w == 3 ? 0.5 : w == 2 ? 0 : 1, ways: w, turned: turned) }
    XCTAssertEqual(turned, [:])
    XCTAssertEqual(ShapeKnobs.pages(turned: [:], has: { _ in 0 }), [])
  }

  func testASynthsKnobsAreKeptWithTheSong() throws {
    let modules = URL(fileURLWithPath: #filePath).deletingLastPathComponent().deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("modules")
    var synths = 0
    for id in try FileManager.default.contentsOfDirectory(atPath: modules.path).sorted() {
      let at = modules.appendingPathComponent(id)
      guard let m = try? Data(contentsOf: at.appendingPathComponent("module.json")), let s = try? Data(contentsOf: at.appendingPathComponent("sounds.json")),
            let i = GlowInstrument(module: m, sounds: s), !i.isEffect else { continue }
      synths += 1
      for n in i.sounds.indices {
        let made = SoundKnobs.pages(i, sound: n, turned: [:]).flatMap { $0.knobs }
        XCTAssertEqual(Set(made.map { $0.key }), Set(i.rows.map { $0.key }), "\(i.name): every knob is somewhere")
        XCTAssertFalse(made.contains { $0.moved }, "\(i.name), \(i.sounds[n].name): as it was made")
        var song = Song(defaults: [0, 1, 2, 3])
        for k in made { song.turned["x", default: [:]] = SoundKnobs.turn(k.key, to: k.made < 0.5 ? 1 : 0, i, sound: n, turned: song.turned["x"] ?? [:]) }
        let again = try JSONDecoder().decode(Song.self, from: JSONEncoder().encode(song))
        XCTAssertEqual(again, song)
        let now = SoundKnobs.pages(i, sound: n, turned: again.turned["x"] ?? [:]).flatMap { $0.knobs }
        for (a, b) in zip(made, now) {
          XCTAssertEqual(b.at, a.made < 0.5 ? 1 : 0, accuracy: 1e-9, "\(i.name), \(a.name)")
          XCTAssertTrue(b.moved)
          XCTAssertFalse(b.says.isEmpty)
        }
        var back = again.turned["x"] ?? [:]
        for k in made { back = SoundKnobs.turn(k.key, to: k.made, i, sound: n, turned: back) }
        XCTAssertEqual(back, [:], "\(i.name), \(i.sounds[n].name): a knob that is back where it was is not kept")
      }
    }
    XCTAssertGreaterThan(synths, 4)
    // (a song from before there was this)
    var old = try XCTUnwrap(JSONSerialization.jsonObject(with: JSONEncoder().encode(Song(defaults: [0, 1, 2, 3]))) as? [String: Any])
    old["turned"] = nil
    XCTAssertEqual(try JSONDecoder().decode(Song.self, from: JSONSerialization.data(withJSONObject: old)).turned, [:])
  }

  /// What each player's sound goes through: every effect of it is there, with knobs it has, and an old song has none.
  func testTheStrips() throws {
    let modules = URL(fileURLWithPath: #filePath).deletingLastPathComponent().deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("modules")
    guard FileManager.default.fileExists(atPath: modules.path) else { throw XCTSkip("no modules beside the tests here") }
    for kind in PlayerStrip.Kind.allCases {
      let strip = PlayerStrip(kind)
      XCTAssertEqual(strip.effects.count, PlayerStrip.long)
      for (sound, knobs) in PlayerStrip.made(kind) {
        let parts = sound.split(separator: "/").map(String.init), at = modules.appendingPathComponent(parts[1])
        let i = try XCTUnwrap(GlowInstrument(module: try Data(contentsOf: at.appendingPathComponent("module.json")), sounds: try Data(contentsOf: at.appendingPathComponent("sounds.json"))), sound)
        XCTAssertTrue(i.isEffect)
        XCTAssertTrue(i.sounds.contains { $0.name == parts[2] }, sound)
        for (k, v) in knobs {
          let row = try XCTUnwrap(i.rows.first { $0.key == k }, "\(sound): \(k)")
          XCTAssertEqual(row.held(v), v, "\(sound): \(k)")
        }
      }
    }
    var song = Song(defaults: [0, 1, 2, 3])
    XCTAssertEqual(song.strips?.map { $0.kind }, [.middle, .wide, .low, .drums])
    let bass = PlayerStrip.key(2, 0, "/module/atelier.eff.eq/Flat")
    XCTAssertEqual(song.turned[bass]?["band2.gain"], -5)
    song.setStrip(2, .wide)
    XCTAssertEqual(song.turned[bass]?["band2.gain"], 2)
    song.strips?[2].pass(1, true)
    XCTAssertEqual(song.strips?[2].own, true)
    song.strips?[2].put(nil, at: 3)
    let again = try JSONDecoder().decode(Song.self, from: JSONEncoder().encode(song))
    XCTAssertEqual(again, song)
    XCTAssertNil(again.strips?[2].effects[3])
    song.turned["BASS"] = ["shape.bright": 0.5]
    song.setStrips(nil)
    XCTAssertEqual(song.turned, ["BASS": ["shape.bright": 0.5]], "nothing of them stays behind")

    var old = try XCTUnwrap(JSONSerialization.jsonObject(with: JSONEncoder().encode(Song(defaults: [0, 1, 2, 3]))) as? [String: Any])
    for k in ["strips", "strike", "turned"] { old[k] = nil }
    let was = try JSONDecoder().decode(Song.self, from: JSONSerialization.data(withJSONObject: old))
    XCTAssertNil(was.strips, "a song from before sounds as it did")
    XCTAssertEqual(was.strike, 0)
    XCTAssertEqual(was.turned, [:])
  }

  /// A song gives its sounds a stronger strike than they were made with: that is where the knob stands at first, and not kept.
  func testTheSongsStrike() {
    let made = ["shape.strike": Song.newStrike]
    func strike(_ turned: [String: Double]) -> SoundKnob? { ShapeKnobs.pages(turned: turned, made: made, has: { _ in 3 }).flatMap { $0.knobs }.first { $0.key == "shape.strike" } }
    XCTAssertEqual(strike([:])?.moved, false)
    XCTAssertEqual(strike([:])?.at ?? 0, (1 + Song.newStrike) / 2, accuracy: 1e-9)
    let less = ShapeKnobs.turn("shape.strike", to: 0.5, ways: 3, turned: [:], made: made)
    XCTAssertEqual(less, ["shape.strike": 0], "as it was made is a choice now")
    XCTAssertEqual(ShapeKnobs.turn("shape.strike", to: (1 + Song.newStrike) / 2, ways: 3, turned: less, made: made), [:])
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
    var one = SavedSong(id: UUID(), name: "Rain", body: SongBody(song: song, extras: extras, book: book), loops: loops)
    one.changed = Date(timeIntervalSinceReferenceDate: 1000)
    var two = SavedSong(id: UUID(), name: "Sun", body: SongBody(song: Song(defaults: [0, 1, 2, 3]), extras: .new, book: ChordBook()), loops: Data())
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
    XCTAssertEqual(shelf.read(one.id)?.body.extras, .new, "dials that make no sense do not cost the song")
    XCTAssertEqual(shelf.read(one.id)?.loops, loops)
    try edit(two) { $0["format"] = SavedSong.format + 1 }
    XCTAssertNil(shelf.read(two.id), "a newer app's song is left alone")
    try edit(one) { $0["loops"] = nil }
    XCTAssertEqual(shelf.all(), [], "one whose loops are gone is not opened as if it had none")
    try shelf.remove(one.id)
    XCTAssertThrowsError(try shelf.remove(one.id))
  }

  /// A song kept by the first build that had songs (120.1), letter for letter: every later one opens it with all it has.
  func testASongOfTheFirstBuildOpensWhole() throws {
    let folder = FileManager.default.temporaryDirectory.appendingPathComponent("first-\(UUID().uuidString)")
    defer { try? FileManager.default.removeItem(at: folder) }
    try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
    let id = "6F1D3C52-0B1E-4B0E-9C55-3A0D5B7E2A11"
    let track = #"{"sound":3,"mine":"a pack/a sound","macros":[0.25,0.5,0.75],"level":0.5,"mute":true,"octave":-1,"chords":true,"arp":false}"#
    let plain = #"{"sound":1,"macros":[0.5,0.5,0.5],"level":0.75,"mute":false,"octave":0,"chords":false,"arp":false}"#
    let dials = #"{"knobs":[0.25,0.5,0.75],"chords":true,"type":2,"shape":3,"strum":30,"bass":true,"voicing":2,"slide":40,"arp":false,"rhythm":4,"order":1,"busy":70,"octaves":2,"stays":true}"#
    let card = #"{"kind":10,"x":0.25,"y":0.75,"z":0.5,"stays":true}"#
    let json = """
      {"format":1,"id":"\(id)","name":"Rain","changed":800000000.5,"loops":"QUdMSwIDAAAAAAAAAAAAAA==",
       "song":{"selected":2,"key":7,"scale":3,"tempo":133,"volume":0.5,"click":1,"hide":true,"mix":1,"tracks":[\(plain),\(track),\(plain),\(plain)]},
       "extras":{"tracks":[\(dials),\(dials),\(dials),\(dials)],"cards":[\(card),\(card),\(card),\(card)]},
       "book":{"tracks":[{},{"5":"sus4"},{},{}],"inKey":true},"a word of a later build":{"on":true}}
      """
    try Data(json.utf8).write(to: folder.appendingPathComponent(id + ".json"))
    let s = try XCTUnwrap(SongShelf(folder: folder).all().first, "it is not opened at all")
    XCTAssertEqual(s.name, "Rain")
    XCTAssertEqual(s.changed, Date(timeIntervalSinceReferenceDate: 800_000_000.5))
    XCTAssertEqual(s.count, 3)
    let song = s.body.song, t = song.tracks[1], d = s.body.extras.tracks[3]
    XCTAssertEqual([song.selected, song.key, song.scale, song.tempo, song.click], [2, 7, 3, 133, 1])
    XCTAssertTrue(song.hide && t.mute && t.chords)
    XCTAssertEqual(t.mine, "a pack/a sound")
    XCTAssertEqual([t.sound, t.octave], [3, -1])
    XCTAssertEqual(t.macros, [0.25, 0.5, 0.75])
    XCTAssertEqual([d.type, d.shape, d.strum, d.voicing, d.slide, d.rhythm, d.order, d.busy, d.octaves], [2, 3, 30, 2, 40, 4, 1, 70, 2])
    XCTAssertTrue(d.bass && d.stays)
    XCTAssertEqual(s.body.extras.cards[2], EffectDial(kind: 10, x: 0.25, y: 0.75, z: 0.5, stays: true))
    XCTAssertEqual(s.body.book.shape(5, track: 1), .sus4)
    XCTAssertTrue(s.body.book.inKey)
  }

  // MARK: one song in place of another, ended after every step

  /// All that is left when an app is ended: its words, its settings, the loops' file and the shelf.
  private struct Left {
    var words: [String: String] = [:]
    var body: SongBody
    var loops: Data
    var songs: [String: Data] = [:]
    /// What had just been done.
    var after = "the start"
  }

  /// An app as its songs see it. Everything it puts where it outlives the app is a step, and what was left after each is
  /// noted down.
  private final class PretendApp: SongHome, SongNotes {
    static let folders = FileManager.default.temporaryDirectory.appendingPathComponent("songs-\(getpid())")
    let folder = PretendApp.folders.appendingPathComponent(UUID().uuidString)
    var left: Left
    private(set) var steps: [Left] = []
    /// The loops that are in the engine: in the file a moment later (`later`).
    var engine: Data
    var recordsLoop = false
    var said: [String] = []
    /// Another song's loops take their time to go in.
    var slow = false
    private(set) var waiting: (() -> Void)?
    lazy var keeper = SongKeeper(shelf: SongShelf(folder: folder), store: self)

    init(_ left: Left) throws {
      (self.left, engine) = (left, left.loops)
      try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
      for (name, data) in left.songs { try data.write(to: folder.appendingPathComponent(name)) }
    }

    func step(_ what: String) {
      left.after = what
      left.songs = [:]
      for f in (try? FileManager.default.contentsOfDirectory(at: folder, includingPropertiesForKeys: nil)) ?? [] { left.songs[f.lastPathComponent] = try? Data(contentsOf: f) }
      steps.append(left)
    }

    func string(forKey name: String) -> String? { left.words[name] }
    func set(_ value: Any?, forKey name: String) {
      step("before \(name)")                             // (a song may have come onto the shelf since the last one)
      left.words[name] = value as? String
      step(name)
    }
    func removeObject(forKey name: String) {
      left.words[name] = nil
      step("no \(name)")
    }

    var songNow: SongBody? { left.body }
    func songNew() -> SongBody? { SongBody(song: Song(defaults: [0, 1, 2, 3]), extras: .new, book: ChordBook()) }
    func songLeaves() {}
    func later() {
      guard left.loops != engine else { return }
      left.loops = engine
      step("the loops")
    }
    func keepLoops(_ done: @escaping (Data?) -> Void) {
      later()
      done(left.loops)
    }
    var loopsKept: Data? { left.loops == engine ? engine : nil }
    func wear(loops: Data, old: Data?, _ next: @escaping () -> SongBody, _ done: @escaping (Bool) -> Void) {
      let go: () -> Void = { [unowned self] in
        guard self.engine == self.left.loops, old == nil || old == self.left.loops else { return done(false) }
        let next = next()
        self.engine = loops
        self.left.body.song = next.song
        self.step("its song")
        self.left.body.extras = next.extras
        self.step("its extras")
        self.left.body.book = next.book
        self.step("its book")
        done(true)
      }
      if slow { waiting = go } else { go() }
    }
    func say(_ words: String) { said.append(words) }

    /// Every song there is, whole: the open one, and those on the shelf.
    var all: [String: SavedSong] {
      var all = Dictionary(keeper.others.map { ($0.name, $0) }, uniquingKeysWith: { a, _ in a })
      all[keeper.name] = SavedSong(id: keeper.id, name: keeper.name, body: left.body, loops: engine)
      return all
    }
  }

  override class func tearDown() {
    try? FileManager.default.removeItem(at: PretendApp.folders)
    super.tearDown()
  }

  private func made(_ name: String, _ n: Int) -> SavedSong {
    var song = Song(defaults: [n, n, n, n]), extras = Extras.new, book = ChordBook()
    song.tempo = 60 + n
    extras.cards[0].x = Double(n) / 16
    book.give(.sus4, to: n, track: 0)
    return SavedSong(id: UUID(), name: name, body: SongBody(song: song, extras: extras, book: book), loops: Data([0x41, 0x47, 0x4C, 0x4B, 2, UInt8(n), 0, 0]))
  }

  /// An app with the first of these open and the others on the shelf.
  private func app(_ songs: [SavedSong]) throws -> PretendApp {
    var left = Left(body: songs[0].body, loops: songs[0].loops)
    left.words = ["afterglow.song.id": songs[0].id.uuidString, "afterglow.song.name": songs[0].name]
    for s in songs.dropFirst() { left.songs[s.id.uuidString + ".json"] = try JSONEncoder().encode(s) }
    let app = try PretendApp(left)
    app.keeper.follow(app)
    return app
  }

  private func turn(_ seconds: Double) { RunLoop.main.run(until: Date().addingTimeInterval(seconds)) }

  private func same(_ a: SavedSong?, _ b: SavedSong, _ at: String) {
    XCTAssertEqual(a?.body, b.body, "\(b.name) has another's settings, \(at)")
    XCTAssertEqual(a?.loops, b.loops, "\(b.name) has another's loops, \(at)")
  }

  /// Each of what was left opened again: every song is there, once and whole, and nothing is still to be done. `extra`: a
  /// song that may be there or not.
  private func openAgain(_ steps: [Left], _ songs: [SavedSong], extra: String? = nil) throws {
    let again = try steps.map { try PretendApp($0) }
    again.forEach { $0.keeper.follow($0) }
    turn(0.1)
    again.forEach { $0.later() }
    turn(0.7)
    for (app, left) in zip(again, steps) {
      let at = "ended after \(left.after)", all = app.all
      XCTAssertFalse(app.keeper.busy, at)
      XCTAssertNil(app.string(forKey: "afterglow.song.coming"), at)
      XCTAssertEqual(app.said, [], at)
      XCTAssertEqual(app.keeper.others.count + 1, all.count, "two songs of one name, \(at)")
      XCTAssertEqual(Set(all.keys).subtracting([extra].compactMap { $0 }), Set(songs.map { $0.name }), at)
      for s in songs { same(all[s.name], s, at) }
    }
  }

  func testNoWayOfEndingLosesASong() throws {
    let rain = made("Rain", 1), sun = made("Sun", 2), snow = made("Snow", 3)
    let app = try self.app([rain, sun, snow])
    app.keeper.open(sun)
    app.later()
    turn(0.7)
    XCTAssertEqual(app.keeper.name, "Sun")
    XCTAssertGreaterThan(app.steps.count, 10)
    XCTAssertTrue(app.steps.contains { $0.words["afterglow.song.coming"] != nil && $0.loops == rain.loops && $0.body == sun.body }, "ended with the settings of one and the loops of the other")
    try openAgain(app.steps, [rain, sun, snow])

    // a new one: it is there or not, and the others always are
    let fresh = try self.app([rain, sun])
    fresh.keeper.new()
    fresh.later()
    turn(0.7)
    XCTAssertEqual(fresh.keeper.name, "Song 1")
    XCTAssertEqual(fresh.engine, GlowLoops.empty)
    try openAgain(fresh.steps, [rain, sun], extra: "Song 1")
  }

  /// What is played after an opening that was cut short, before the app is ended once more, is that song's.
  func testWhatIsPlayedSinceStays() throws {
    let rain = made("Rain", 1), sun = made("Sun", 2)
    let app = try self.app([rain, sun])
    app.keeper.open(sun)
    app.engine = Data([0x41, 0x47, 0x4C, 0x4B, 2, 9, 0, 0])
    app.later()
    XCTAssertNotNil(app.string(forKey: "afterglow.song.coming"), "nobody looked yet")
    let left = try XCTUnwrap(app.steps.last)
    var played = sun
    played.loops = app.engine
    try openAgain([left], [rain, played])
  }

  /// A third song opened while the second one's note still stands: the note is the third one's, and stays until that is there.
  func testTwoOpenedOneRightAfterTheOther() throws {
    let rain = made("Rain", 1), sun = made("Sun", 2), snow = made("Snow", 3)
    let app = try self.app([rain, sun, snow])
    app.keeper.open(sun)
    app.slow = true
    app.keeper.open(snow)
    XCTAssertTrue(app.keeper.busy)
    turn(0.7)
    XCTAssertEqual(app.string(forKey: "afterglow.song.coming"), snow.id.uuidString, "Sun has come, and took Snow's note with it")
    app.waiting?()
    XCTAssertEqual(app.keeper.name, "Snow")
    try openAgain(app.steps, [rain, sun, snow])
  }

  /// While Sun's loops are on their way in, Rain is still what is played: what is turned in it is Rain's, and a loop that is
  /// closed in it keeps it open, also when the app is ended just then.
  func testWhatIsPlayedWhileASongOpensIsTheOldOnes() throws {
    let rain = made("Rain", 1), sun = made("Sun", 2)
    var played = rain
    let app = try self.app([rain, sun])
    app.slow = true
    app.keeper.open(sun)
    app.left.body.song.tempo = 99
    played.body.song.tempo = 99
    app.waiting?()
    XCTAssertEqual(app.keeper.name, "Sun")
    app.later()
    turn(0.7)
    same(app.all["Rain"], played, "after Sun was opened")
    same(app.all["Sun"], sun, "after it was opened")

    let cut = try self.app([rain, sun])
    cut.slow = true
    cut.keeper.open(sun)
    cut.engine = Data([0x41, 0x47, 0x4C, 0x4B, 2, 9, 0, 0])
    cut.later()
    played = rain
    played.loops = cut.engine
    try openAgain([try XCTUnwrap(cut.steps.last)], [played, sun])
  }

  /// Until the loops' file has Sun's loops, only Rain on the shelf says whose the loops there are.
  func testTheSongBeforeIsNotDeletedTooSoon() throws {
    let rain = made("Rain", 1), sun = made("Sun", 2)
    let app = try self.app([rain, sun])
    app.keeper.open(sun)
    app.keeper.remove(try XCTUnwrap(app.keeper.others.first))
    XCTAssertEqual(app.keeper.others.map { $0.name }, ["Rain"])
    XCTAssertEqual(app.said, ["Your loops are still being saved. Try again in a moment."])
    app.later()
    turn(0.7)
    app.keeper.remove(try XCTUnwrap(app.keeper.others.first))
    XCTAssertEqual(app.keeper.others.count, 0)
  }

  func testASongThatCannotBePutAwayStaysOpen() throws {
    let rain = made("Rain", 1), sun = made("Sun", 2)
    let app = try self.app([rain, sun])
    app.recordsLoop = true
    app.keeper.open(sun)
    XCTAssertEqual(app.said, ["Close the loop you are recording first."])
    app.recordsLoop = false
    // (loops that came meanwhile: they are nobody's yet, and nothing takes their place)
    app.slow = true
    app.keeper.open(sun)
    app.engine = Data([0x41, 0x47, 0x4C, 0x4B, 2, 9, 0, 0])
    app.waiting?()
    XCTAssertEqual(app.keeper.name, "Rain")
    XCTAssertFalse(app.keeper.busy)
    XCTAssertNil(app.string(forKey: "afterglow.song.coming"))
    XCTAssertEqual(app.said.last, "“Sun” could not be opened. Your song is as it was.")
    // (a file lies where the folder should be)
    app.slow = false
    try FileManager.default.removeItem(at: app.folder)
    try Data().write(to: app.folder)
    app.keeper.open(sun)
    XCTAssertEqual(app.keeper.name, "Rain")
    XCTAssertFalse(app.keeper.busy)
    XCTAssertEqual(app.left.body, rain.body)
    XCTAssertTrue(app.said.last?.hasPrefix("This song could not be put away") ?? false, "\(app.said)")
  }

  func testNamingCopyingAndDeleting() throws {
    let rain = made("Rain", 1), sun = made("Sun", 2)
    let app = try self.app([rain, sun])
    app.keeper.copy()
    XCTAssertEqual(app.keeper.name, "Rain", "the copy goes onto the shelf, this one stays open")
    XCTAssertEqual(Set(app.keeper.others.map { $0.name }), ["Sun", "Rain copy"])
    same(app.all["Rain copy"], SavedSong(id: UUID(), name: "Rain copy", body: rain.body, loops: rain.loops), "copied")
    app.keeper.rename("  Storm ")
    XCTAssertEqual(app.string(forKey: "afterglow.song.name"), "Storm")
    app.keeper.remove(sun)
    XCTAssertEqual(app.keeper.others.map { $0.name }, ["Rain copy"])
    // (a launch of a build that had one song: that one is the first)
    let old = try PretendApp(Left(body: rain.body, loops: rain.loops))
    old.keeper.follow(old)
    XCTAssertEqual(old.keeper.name, "Song 1")
    same(old.all["Song 1"], SavedSong(id: UUID(), name: "Song 1", body: rain.body, loops: rain.loops), "at the first launch")
    XCTAssertEqual(old.said, [])
  }

  func testAnOpeningCutShortIsFinished() {
    let a = UUID(), b = UUID(), old = Data([1]), new = Data([2]), played = Data([3])
    XCTAssertEqual(SongShelf.rest(open: a, coming: b, kept: old, before: old), .all, "nothing had come yet")
    XCTAssertEqual(SongShelf.rest(open: a, coming: b, kept: played, before: old), .nothing, "a loop was closed in the one before: it stays")
    XCTAssertEqual(SongShelf.rest(open: a, coming: b, kept: old, before: nil), .all)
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

  /// A sound's landscape: louder is higher, low tones lie in front, white is what is added, and it stays inside its view.
  func testASoundIsALandscape() throws {
    let nb = SoundPicture.bands, nt = SoundPicture.times
    func made(_ loud: (Int, Int) -> Double) throws -> SoundPicture {
      try XCTUnwrap(SoundPicture((0..<2 * nb * nt).map { Float(loud(($0 / nt) % nb, $0 % nt)) }))
    }
    let low = TerrainLight.heights(try made { b, _ in b < 3 ? 0.9 : 0 }), all = TerrainLight.heights(try made { _, _ in 1.12 }), none = TerrainLight.heights(try made { _, _ in 0 })
    XCTAssertGreaterThan(low[10], 0.6)
    XCTAssertEqual(low[(TerrainLight.layers - 1) * TerrainLight.columns + 10], 0)
    func drawn(_ a: TerrainLight.Heights, _ b: TerrainLight.Heights) -> [LightShape] {
      var s = TerrainLight.Scene(), list = LightList(room: 9000)
      (s.before, s.after, s.at) = (a, b, 0.5)
      TerrainLight.draw(s, in: &list)
      return list.shapes
    }
    let most = drawn(none, all)
    XCTAssertLessThanOrEqual(most.count, TerrainLight.room)
    for q in most where q.kind != LightShape.glow {
      XCTAssertGreaterThan(q.centre.y - q.extent.y, 0)
      XCTAssertLessThan(q.centre.y + q.extent.y, 262)
      XCTAssertGreaterThan(q.centre.x - q.extent.x, 0)
      XCTAssertLessThan(q.centre.x + q.extent.x, 340)
    }
    func white(_ all: [LightShape]) -> Int { all.filter { $0.kind == LightShape.string && $0.colour == TerrainLight.white(.sun).simd }.count }
    XCTAssertGreaterThan(white(drawn(low, all)), 100)
    XCTAssertEqual(white(drawn(all, low)), 0)
    XCTAssertEqual(white(drawn(low, low)), 0)
  }

  /// Every knob of every effect moves its drawing, which fits, stays on its field and stands still while the effect is off.
  func testAnEffectIsDrawn() {
    func drawn(_ s: EffectScene.Now) -> LightList {
      var list = LightList(room: 5000)
      EffectScene.draw(s, width: 340, height: 300, margin: 26, in: &list)
      return list
    }
    func same(_ a: LightList, _ b: LightList) -> Bool {
      a.shapes.count == b.shapes.count && zip(a.shapes, b.shapes).allSatisfy { $0.centre == $1.centre && $0.extent == $1.extent && $0.colour == $1.colour }
    }
    for kind in 0..<Effects.count {
      let s = EffectScene.Now(kind: kind, x: 0.4, y: 0.45, z: 0.4, on: 1, time: 1.3, gone: 1.3 * EffectScene.pace(kind, 0.45), ink: Ink.effect(kind))
      for knob in [\EffectScene.Now.x, \.y, \.z] {
        var other = s
        other[keyPath: knob] = 0.8
        other.gone = 1.3 * EffectScene.pace(kind, other.y)
        XCTAssertFalse(same(drawn(s), drawn(other)), "effect \(kind)")
      }
      var spoken = s
      spoken.called = 0.2
      XCTAssertFalse(same(drawn(s), drawn(spoken)), "effect \(kind) hears a note")
      for x in [0.0, 0.3, 1] { for y in [0.0, 1] { for z in [0.0, 1] { for t in [0.0, 2.2, 97] {
        let all = drawn(EffectScene.Now(kind: kind, x: x, y: y, z: z, on: 1, time: t, gone: t * EffectScene.pace(kind, y), called: 0.25, ink: s.ink)).shapes
        XCTAssertLessThan(all.count, EffectScene.room, "effect \(kind)")
        XCTAssertGreaterThan(all.count, 40, "effect \(kind)")
        for q in all where q.kind != LightShape.glow {
          XCTAssertTrue(q.centre.x.isFinite && q.centre.y.isFinite && q.extent.x.isFinite, "effect \(kind)")
          XCTAssertTrue(q.centre.x > 0 && q.centre.x < 340 && q.centre.y > 0 && q.centre.y < 300, "effect \(kind) at \(x) \(y) \(z): \(q.centre)")
        }
      } } } }
    }
  }

  /// Another speed goes on from where the wobble is: the bird stays where it sits. And nothing in the drawing leaps from one
  /// frame to the next, while the fence goes up and down.
  func testTheWobbleBirdIsSteady() {
    func bird(_ s: EffectScene.Now) -> SIMD2<Float> {
      var list = LightList(room: 5000)
      EffectScene.draw(s, width: 340, height: 300, margin: 26, in: &list)
      return list.shapes.last { $0.kind == LightShape.ring }?.centre ?? .zero
    }
    var s = EffectScene.Now(kind: 3, x: 0.5, y: 0.2, z: 0.5, on: 1, time: 60, gone: 40.3, ink: Ink.effect(3))
    let sits = bird(s)
    s.y = 0.9
    XCTAssertEqual(bird(s), sits)
    var last = sits
    for _ in 0..<600 {
      s.gone += EffectScene.pace(3, 0.9) / 60
      let now = bird(s), way = now - last
      XCTAssertLessThan((way * way).sum().squareRoot(), 26)
      last = now
    }
  }

  /// The cat walks about the room, always on its floor, and never leaps; it starts in the middle.
  func testTheCatRoams() {
    for deep in [0.22, 0.45, 0.68] {
      var last = NeonCat.place(0, deep: deep, halfWidth: 144, halfHeight: 124), least = 1.0, most = -1.0, walked = false
      XCTAssertEqual(last.x, 0)
      for i in 1..<(60 * 300) {
        let c = NeonCat.place(Double(i) / 60, deep: deep, halfWidth: 144, halfHeight: 124)
        XCTAssertLessThan(abs(c.x - last.x) * 144 + abs(c.y - last.y) * 124, 2)
        XCTAssertTrue(c.y > deep && c.y < 0.9 && abs(c.x) * 144 + c.size < c.y * 144, "\(c)")
        (least, most, walked, last) = (min(least, c.x), max(most, c.x), walked || c.walks, c)
      }
      XCTAssertTrue(walked)
      XCTAssertGreaterThan(most - least, 0.5)
    }
    // (and in a wide room, where the way is long: it never changes its height at once)
    var last = NeonCat.place(0, deep: 0.3, halfWidth: 320, halfHeight: 150), low = 1.0
    for i in 1..<(120 * 900) {
      let c = NeonCat.place(Double(i) / 120, deep: 0.3, halfWidth: 320, halfHeight: 150)
      XCTAssertLessThan(abs(c.tall - last.tall), 0.03, "after \(Double(i) / 120) seconds")
      (last, low) = (c, min(low, c.tall))
    }
    XCTAssertLessThan(low, 0.82)
  }

  /// More feedback brings more frogs, more time sets them further apart, and each sings after the one before it.
  func testTheFrogsAnswer() {
    func bright(_ open: Double) -> Int { NeonFrog.sitting(open: open, shut: false, breath: 0, far: false).strokes.count }
    XCTAssertNotEqual(bright(0), bright(1))
    func shapes(_ z: Double, _ called: Double) -> Int {
      var list = LightList(room: 9000)
      EffectScene.draw(EffectScene.Now(kind: 10, x: 0.5, y: 0.2, z: z, on: 1, time: 1, called: called, ink: Ink.effect(10)), width: 340, height: 340, margin: 26, in: &list)
      return list.shapes.count
    }
    XCTAssertGreaterThan(shapes(0.5, 60), shapes(0, 60) + 200)
    XCTAssertGreaterThan(shapes(1, 60), shapes(0.5, 60) + 200)
    XCTAssertNotEqual(shapes(0.5, 0.1), shapes(0.5, 60))
    for side in [NeonFrog.sitting(open: 0, shut: false, breath: 0, far: true), .init(), NeonFrog.pad] {
      for b in side.bodies { XCTAssertEqual(b.allSatisfy { abs($0.x) < 200 && $0.y < 60 && $0.y > -210 }, true) }
    }
  }

  /// A line that goes behind something is seen up to its edge.
  func testNeonHidesWhatIsBehind() {
    let square = NeonLine.lines("0 0 10 0 10 10 0 10 0 0")[0], line = NeonLine.lines("-5 5 15 5")[0]
    let seen = NeonLine.seen([line[0], SIMD2(5, 5), line[1]], behind: [square])
    XCTAssertEqual(seen.count, 2)
    XCTAssertEqual(seen[0].last?.x ?? 9, 0, accuracy: 0.2)
    XCTAssertEqual(seen[1].first?.x ?? 0, 10, accuracy: 0.2)
    XCTAssertEqual(NeonLine.colour(0), RGB(0xFF3D9A))
    XCTAssertEqual(NeonLine.colour(1), RGB(0x2BE8FF))
  }

  /// Home is told by its edge as well as by its light, and a kit's parts by how light they are as well as by hue: a name
  /// can be read on each.
  func testRootsAndDrumsAreTold() {
    func drawn(_ t: PadTile) -> LightList {
      var list = LightList(room: 10)
      PadLight.cap(t, x: 0, y: 0, width: 70, height: 70, corner: 12, ink: .sky, in: &list)
      return list
    }
    XCTAssertEqual(drawn(PadTile(kind: .home, strength: 1)).shapes.count, drawn(PadTile(kind: .scale, strength: 1)).shapes.count + 1)
    for (name, part) in [("KICK", DrumPart.kick), ("SNARE", .snare), ("CLAP", .snare), ("OPEN HAT", .hat), ("CLOSED HAT", .hat), ("LOW TOM", .tom), ("CRASH", .cymbal), ("COWBELL", .percussion),
                         ("CONGA", .percussion), ("", .percussion)] { XCTAssertEqual(DrumPart.of(name), part, name) }
    let light = Ink.parts.map { $0.rest.luminance }
    XCTAssertEqual(light, light.sorted())
    XCTAssertEqual(Ink.parts.count, DrumPart.allCases.count)
    for (name, heavy) in [("KICK", 1.0), ("LOW TOM", 0.72), ("SNARE", 0.72), ("CONGA", 0.5), ("OPEN HAT", 0.45), ("CRASH", 0.8)] {
      XCTAssertGreaterThan(PadTile(kind: .drum(heavy), label: name).face(.sun).fill.contrast(Ink.cream), 3.2, name)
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
  /// A phrase to learn is on the pads of its scale, is the same one each time, and waits for what it asks for.
  func testLearn() throws {
    // (the pads of C minor: rows a fourth apart)
    let notes = (0..<25).map { 48 + $0 % 5 + 5 * ($0 / 5) }, minor = Set([0, 2, 3, 5, 7, 8, 10])
    func lesson(_ name: String, _ category: Int) -> Lesson? {
      Lesson.of(name, category: category, side: 5, notes: notes, kit: false, home: { $0 % 12 == 0 }, scale: { minor.contains($0 % 12) })
    }
    var all: [Lesson] = []
    for c in 0..<6 {
      for name in ["Afterglow", "Warm Pad", "Sub Press", "Glass EP", "Night"] {
        let l = try XCTUnwrap(lesson(name, c))
        XCTAssertEqual(l, lesson(name, c))
        all.append(l)
        for s in l.steps {
          XCTAssertTrue(minor.contains(notes[s.ends] % 12), "\(name): a note outside the scale")
          XCTAssertEqual(s.pad / 5, s.ends / 5, "it glides sideways")
          XCTAssertEqual(s.touch == .glide, s.pad != s.ends)
        }
        XCTAssertTrue(l.steps.contains { $0.touch != .tap })
        // (heard: every step in its turn, always on the pads, and then it is over)
        var seen: [Int] = []
        for k in 0..<Int(l.beats * 50) {
          let f = try XCTUnwrap(l.finger(Double(k) / 50))
          if seen.last != f.step { seen.append(f.step) }
          XCTAssertTrue(f.at.x > 0 && f.at.x < 1 && f.at.y > 0 && f.at.y < 1)
        }
        XCTAssertEqual(seen, Array(l.steps.indices))
        XCTAssertNil(l.finger(l.beats + 0.01))
      }
    }
    XCTAssertGreaterThan(Set(all.map { $0.steps.map { $0.ends } }).count, 9, "sounds have phrases of their own")
    let l = Lesson(side: 5, steps: [.init(pad: 0, ends: 0, beats: 1), .init(pad: 7, ends: 7, beats: 1, touch: .press), .init(pad: 10, ends: 12, beats: 1, touch: .glide), .init(pad: 12, ends: 12, beats: 2, touch: .slide)])
    XCTAssertTrue(l.played(0, .init()))
    XCTAssertFalse(l.played(1, .init(press: 0.3, held: 0.5)))
    XCTAssertTrue(l.played(1, .init(press: 0.8, held: 0.5)))
    XCTAssertFalse(l.played(2, .init(right: 1, held: 0.5)))
    XCTAssertTrue(l.played(2, .init(right: 1.9, held: 0.5)))
    XCTAssertFalse(l.played(3, .init(press: 1, held: 0.5)))
    XCTAssertTrue(l.played(3, .init(up: 0.6, held: 0.5)))
    XCTAssertTrue(l.played(3, .init(held: 3)), "it does not insist")
    XCTAssertFalse(l.played(4, .init(held: 3)))
    let kit = try XCTUnwrap(Lesson.of("Glow 808", category: 6, side: 4, notes: Array(36..<52), kit: true, home: { _ in false }, scale: { _ in false }))
    XCTAssertEqual(kit.beats, 4, accuracy: 0.001)
    XCTAssertNil(Lesson.of("None", category: 0, side: 5, notes: Array(repeating: -1, count: 25), kit: false, home: { _ in true }, scale: { _ in true }))
    // (its light fits its room, wherever it is, and stays near the pads)
    for l in all + [kit] {
      for step in 0...l.steps.count {
        var list = LightList(room: 5000)
        LessonLight.draw(Learning(lesson: l, listens: false, step: step), size: 400, at: (13, 13), time: 1, calm: false, in: &list)
        XCTAssertLessThan(list.shapes.count, LessonLight.room)
        for s in list.shapes where s.kind != LightShape.glow { XCTAssertTrue(s.centre.x > -8 && s.centre.x < 434 && s.centre.y > -8 && s.centre.y < 434) }
      }
    }
  }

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
  /// How much a touch does: each of the five is drawn another way, inside its place, in two colours as far as it is on.
  func testHowMuchATouchDoes() {
    func drawn(_ g: PadLight.Gesture, _ v: Double, made: Double = 0.5) -> LightList {
      var list = LightList(room: AmountLight.room)
      AmountLight.draw(g, at: v, made: made, ink: .sun, on: false, width: 336, height: 42, in: &list)
      return list
    }
    let rest = Ink.ground.mix(Ink.sun.main, 0.3).simd
    for g in PadLight.Gesture.allCases {
      let none = drawn(g, 0), all = drawn(g, 1)
      XCTAssertLessThan(all.shapes.count, AmountLight.room, "\(g)")
      XCTAssertEqual(none.shapes.count, all.shapes.count, "\(g)")
      XCTAssertGreaterThan(none.shapes.filter { $0.colour == rest }.count, 10, "\(g)")
      XCTAssertEqual(all.shapes.filter { $0.colour == rest }.count, 0, "\(g)")
      for s in all.shapes {
        XCTAssertTrue(s.centre.x - s.extent.x > -6 && s.centre.x + s.extent.x < 342 && s.centre.y - s.extent.y > 0 && s.centre.y + s.extent.y < 42, "\(g): \(s)")
      }
      XCTAssertEqual(drawn(g, 0.5).shapes.count, all.shapes.count - 1, "\(g): where it was made has no mark of its own")
    }
    for i in Ink.of { XCTAssertGreaterThan(AmountLight.colour(0, i).contrast(Ink.ground), 2.5) }
  }

}
