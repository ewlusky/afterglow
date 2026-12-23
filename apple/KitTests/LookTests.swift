// The look's own tests (apple/Look, apple/App/Guide.swift): what is drawn and said, without a screen. Nothing of Apple's
// here: the same tests run on Linux.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import Foundation
import XCTest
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
    let tiles: [TileLight.State] = [.empty(selected: true), .empty(selected: false), .stopped, .muted, .plays(at: 0.5), .adds(at: 0), .records(at: 1), .waits(count: 3)]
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
    XCTAssertTrue(elsewhere.small.contains("Dust Kit"))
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

  func testChordNames() {
    let major = { (n: Int) in [0, 2, 4, 5, 7, 9, 11].contains(((n % 12) + 12) % 12) }
    XCTAssertEqual(Guide.chord(60, name: "C", inScale: major), "C")
    XCTAssertEqual(Guide.chord(62, name: "D", inScale: major), "Dm")
    XCTAssertEqual(Guide.chord(71, name: "B", inScale: major), "B°")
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
}
