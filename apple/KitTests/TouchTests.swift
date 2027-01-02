// GlowKit's tests – the touch layouts through Swift (Kit/GlowTouch.swift). What they play is judged on Linux
// (Core/test/layout_check.c, tune_check.c, playtest.c); here the same code as Xcode builds it answers through GlowKit.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import XCTest
import GlowCore
import GlowKit

final class TouchTests: XCTestCase {
  private func render(_ engine: GlowEngine, _ frames: Int = 4800) -> [Float] {
    var l = [Float](repeating: 0, count: frames), r = l
    glow_render(engine.raw, &l, &r, Int32(frames), 0)
    return engine.snapshot() ?? []
  }

  /// The pitch of the loudest voice in a snapshot (ipad/core/glue.c g_snap: 16 numbers, then eight a voice).
  private func pitch(_ snap: [Float]) -> Float {
    var best: Float = 0, pitch: Float = -1
    for v in 0 ..< 16 where snap.count > 16 + v * 8 + 5 && snap[16 + v * 8] >= 0 && snap[16 + v * 8 + 5] > best {
      best = snap[16 + v * 8 + 5]
      pitch = snap[16 + v * 8 + 2]
    }
    return pitch
  }

  func testASoundBringsItsLayoutAndAFingerPlaysIt() throws {
    let engine = try XCTUnwrap(GlowEngine())
    let touch = try XCTUnwrap(GlowTouch(engine: engine))
    XCTAssertEqual((0 ..< GlowTouch.count).map(GlowTouch.name),
                   ["KEYS", "HARP", "BASS NECK", "RIBBONS", "CHORD COLUMNS", "SQUARE", "DRUMS"])
    let kit = try XCTUnwrap((0 ..< engine.builtinCount).first { engine.soundIsKit($0) })
    engine.set(GS_SOUND, 1, Float(kit))
    XCTAssertEqual(touch.follow(track: 1), 6, "a kit has its drums")
    XCTAssertEqual(touch.follow(track: 1, layout: 0), 6, "whatever is chosen")
    XCTAssertEqual(touch.follow(track: 0, layout: 0), 0)

    let tiles = touch.picture()
    XCTAssertEqual(tiles.count, 23, "twenty pads, the pedal, the strip's two parts")
    let home = try XCTUnwrap(tiles.first)
    XCTAssertEqual([home.x, home.y, home.width, home.height], [0, 9, 3, 3], "the first is the bottom left pad")
    XCTAssertEqual(home.colour, 0xFF_FFFF, "the home note, white")

    touch.finger(.down, 0, x: 1.5, y: 10.5, z: 0.8)
    var snap = render(engine)
    XCTAssertEqual(snap[3], 1, "one finger down")
    XCTAssertEqual(pitch(snap), 48, accuracy: 0.001)
    touch.finger(.move, 0, x: 7.5, y: 10.5, z: 0.5)
    snap = render(engine)
    XCTAssertEqual(pitch(snap), 50, accuracy: 0.01, "a glide over two pads is two semitones")
    touch.letGo()
    XCTAssertEqual(render(engine)[3], 0, "and it lets go")
  }

  func testATuning() throws {
    let engine = try XCTUnwrap(GlowEngine())
    let touch = try XCTUnwrap(GlowTouch(engine: engine))
    try touch.tune(steps: 19)
    touch.follow(track: 0, layout: 0)
    touch.finger(.down, 0, x: 4.5, y: 10.5, z: 0.8)
    XCTAssertEqual(pitch(render(engine)), 48 + 12.0 / 19.0, accuracy: 0.004, "the second of nineteen steps")
    let scl = Data("! a file\nPentatonic\n5\n9/8\n5/4\n3/2\n5/3\n2/1\n".utf8)
    XCTAssertEqual(try touch.tune(scl: scl), "Pentatonic")
    XCTAssertThrowsError(try touch.tune(scl: Data("Short\n5\n9/8\n".utf8))) { XCTAssertEqual($0 as? GlowTouch.TuningError, .short) }
    XCTAssertThrowsError(try touch.tune(steps: 53)) { XCTAssertEqual($0 as? GlowTouch.TuningError, .big) }
    touch.pianoTuning()
  }

  func testTheScalesMenuHasEveryScaleOnce() throws {
    let engine = try XCTUnwrap(GlowEngine())
    let menu = engine.scaleMenu
    XCTAssertEqual(menu.count, 19)
    XCTAssertEqual(menu.sorted(), Array(0 ..< 19))
    XCTAssertEqual(menu.last, 9, "CHROMATIC, whose number songs already keep")
  }

  /// A sound's picture through the framework (what it shows is judged in C: Core/test/pictest.c).
  func testASoundHasItsPicture() throws {
    let engine = try XCTUnwrap(GlowEngine()), knobs: [Float] = [0.5, 0.5, 0.5]
    let plain = glow_hand(strike: 90, press: 50, slide: 64, glide: 0, lift: 64), hard = glow_hand(strike: 127, press: 50, slide: 64, glide: 0, lift: 64)
    let a = try XCTUnwrap(engine.picture(of: 0, knobs: knobs, hand: plain)), b = try XCTUnwrap(engine.picture(of: 0, knobs: knobs, hand: hard))
    XCTAssertEqual(a.count, GlowEngine.pictureLength)
    XCTAssertGreaterThan(b.max() ?? 0, a.max() ?? 0, "struck harder it is louder")
    let ink = GlowEngine.ink(a, against: a)
    XCTAssertEqual(ink.max() ?? 0, 1, accuracy: 0.05)
    let room = try XCTUnwrap(engine.picture(of: 0, knobs: knobs, hand: plain, through: glow_touch_fx(kind: 13, x: 0.8, y: 0.8, z: 0.8)))
    XCTAssertNotEqual(room, a, "an effect changes it")
    // (Brightness down, as a person turned it)
    XCTAssertNotEqual(try XCTUnwrap(engine.picture(of: 0, knobs: knobs, shape: [-1], hand: plain)), a)
    XCTAssertEqual(try XCTUnwrap(engine.picture(of: 0, knobs: knobs, hand: plain)), a, "nothing of it is left")
    XCTAssertNil(engine.picture(of: 0, knobs: [], hand: plain))
  }
}
