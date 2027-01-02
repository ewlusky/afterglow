// The land of a sound (apple/Kit/GlowLand.swift, apple/Look/LandLight.swift) and the keys in rows and colours, without a screen.
// Nothing of Apple's here: the same tests run on Linux.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import Foundation
import XCTest
import GlowCore
import GlowKit
@testable import Afterglow

final class LandTests: XCTestCase {
  /// (two engines at once are none too many for the build's copies)
  private func play(_ engine: GlowEngine, _ seconds: Double, _ each: ([Float]) -> Void) {
    var l = [Float](repeating: 0, count: 800), r = l
    for _ in 0..<Int(seconds * 60) {
      l.withUnsafeMutableBufferPointer { a in r.withUnsafeMutableBufferPointer { b in _ = glow_render(engine.raw, a.baseAddress!, b.baseAddress!, 800, 0) } }
      if let s = engine.snapshot() { each(s) }
    }
  }

  /// What is played is heard by the land, and what the touch adds is that touch's.
  func testTheLandFollowsAHand() throws {
    let engine = try XCTUnwrap(GlowEngine()), land = try XCTUnwrap(GlowLand(sampleRate: 48_000))
    engine.set(GS_SOUND, 0, 21)
    land.play(sound: 21)
    land.set(knobs: [0.5, 0.5, 0.5], ways: [GlowWay](repeating: GlowWay(), count: GlowLand.touches))
    var row = GlowLand.Row(), top = 0.0, hand: [Double] = [], held: [(note: Int, pitch: Double)] = []
    func go(_ s: Double) {
      play(engine, s) { picture in
        land.follow(picture, track: 0)
        top = land.step(1.0 / 60, into: &row)
        hand = GlowLand.hand(of: picture, track: 0).touches
        held = GlowLand.held(in: picture, track: 0)
      }
    }
    go(0.2)
    XCTAssertLessThan(top, 0.01, "silence is flat")
    glow_render_midi(engine.raw, 0, 1, 0x91, 60, 100)
    glow_render_midi(engine.raw, 0, 1, 0xD1, 127, 0)
    go(0.8)
    XCTAssertGreaterThan(top, 0.25)
    XCTAssertEqual(held.map { $0.note }, [60])
    XCTAssertEqual(hand[1], 1, accuracy: 0.05)
    XCTAssertTrue(row.who.contains(2), "pressing is seen")
    XCTAssertFalse(row.who.contains(4), "nobody slides")
    var picture = LandPicture()
    picture.step(row, top: top, dt: 1.0 / 60)
    for _ in 0..<60 { picture.step(row, top: top, dt: 1.0 / 60) }
    XCTAssertFalse(picture.still)
    XCTAssertGreaterThan(picture.flags[1].seen, 0.5, "and named")
    // the fullest land and the longest list still have room
    var list = LightList(room: 100_000)
    let rows = land.portrait(rows: LandPicture.deep, perSecond: LandPicture.perSecond)
    XCTAssertEqual(rows.count, LandPicture.deep)
    picture.lay(rows)
    XCTAssertTrue(picture.still)
    LandLight.draw(picture, LandLayout(width: 1000, height: 300), in: &list)
    XCTAssertGreaterThan(list.shapes.count, 300)
    XCTAssertLessThan(list.shapes.count, LandLight.room - 200)
  }

  /// A touch that was sent to a knob moves it as the hand goes, on the player it was given to, and takes itself back.
  func testATouchMovesAKnob() throws {
    let engine = try XCTUnwrap(GlowEngine()), stage = GlowStage(engine: engine)
    var ways = [GlowWay](repeating: GlowWay(), count: GlowLand.touches)
    ways[1] = GlowWay(to: 13, amount: 0.8)
    stage.ways[1] = ways
    XCTAssertEqual(engine.get(GS_SHAPE, 1 | 16 << 2), -1, "pressing leaves the sound itself alone")
    XCTAssertEqual(engine.get(GS_SHAPE, 1 | 13 << 2), 0)
    engine.select(track: 1)
    glow_render_midi(engine.raw, 0, 1, 0x91, 60, 100)
    glow_render_midi(engine.raw, 0, 1, 0xD1, 127, 0)
    play(engine, 0.1) { _ in }
    _ = stage.picture()
    glow_render_midi(engine.raw, 0, 1, 0xD1, 126, 0)
    play(engine, 0.05) { _ in }
    _ = stage.picture()
    stage.ways[1] = []
    XCTAssertEqual(engine.get(GS_SHAPE, 1 | 16 << 2), 0)
    XCTAssertEqual(engine.get(GS_SHAPE, 1 | 13 << 2), 0)
  }

  /// Rows of keys: the same note in the same column, the first one always at the left of the foot.
  func testKeysInRows() {
    var b = KeyBoard(low: 36, whites: 14)
    b.rows = 2
    XCTAssertEqual(b.high, 83)
    let keys = b.keys(width: 700, height: 205)
    XCTAssertEqual(keys.count, 48)
    XCTAssertEqual(Set(keys.map { $0.note }).count, 48)
    XCTAssertEqual(b.key(atX: 10, y: 200, width: 700, height: 205)?.note, 36)
    XCTAssertEqual(b.key(atX: 10, y: 95, width: 700, height: 205)?.note, 60)
    for k in keys { XCTAssertEqual(b.pitch(atX: k.middle, width: 700, from: k.note), Double(k.note), accuracy: 0.0001) }
    for k in keys where k.note >= 60 { XCTAssertEqual(keys.first { $0.note == k.note - 24 }?.x, k.x) }
  }

  func testColours() {
    for c in KeyColours.allCases {
      let all = (0..<12).map { c.colour(60 + $0, home: 2) }
      switch c {
      case .player: XCTAssertTrue(all.allSatisfy { $0 == nil })
      case .roots: XCTAssertEqual(all.filter { $0 == KeyColours.root }.count, 1)
      case .rainbow: XCTAssertEqual(Set(all).count, 12)
      case .one: XCTAssertEqual(Set(all).count, 1)
      case .octave: XCTAssertNotEqual(KeyColours.octave.colour(48, home: 0), KeyColours.octave.colour(72, home: 0))
      }
    }
    // (the words on the land can be read, and dark ones on each touch's flag)
    XCTAssertGreaterThan(LandColour.cream.contrast(LandColour.page), 4.5)
    for c in LandColour.cool { XCTAssertGreaterThan(c.contrast(LandColour.night), 4.5) }
  }

  /// The busiest the cells and the keys can be fits in the room their views have.
  func testItAllFits() {
    var traces = TouchTraces(), list = LightList(room: 100_000)
    for i in 0..<400 { traces.step([1, 0.5 + 0.5 * sin(Double(i)), 7 * sin(Double(i) * 0.7), cos(Double(i)), 1], held: 1, dt: 1.0 / 50) }
    for (t, c) in TouchCell.row(5, width: 1000, height: 110).enumerated() { c.draw(traces, touch: t, limit: 1, in: &list) }
    XCTAssertLessThanOrEqual(list.shapes.count, TouchCell.room)
    XCTAssertFalse(traces.still)
    for _ in 0..<400 { traces.step([0, 0, 0, 0, 0], held: 0, dt: 1.0 / 50) }
    XCTAssertTrue(traces.still)
    list.clear()
    var b = KeyBoard(low: 24, whites: 14)
    b.rows = 3
    b.colours = .octave
    b.chords = true
    b.tiles = (24...b.high).map { _ in PadTile(kind: .home, strength: 1) }
    let all = Dictionary(uniqueKeysWithValues: (24...b.high).map { ($0, 1.0) })
    let fingers = (0..<10).map { i in PadTouch(x: Double(i) * 90, y: 100, press: 1, age: 1, trail: (0..<24).map { PadTouch.Step(x: Double($0), y: 90, age: 0.1) }) }
    KeyLight.draw(b, width: 900, height: 260, touches: fingers, rings: [], lit: all, held: [24, 30], at: (0, 0), in: &list)
    XCTAssertLessThanOrEqual(list.shapes.count, KeyLight.room)
  }
}
