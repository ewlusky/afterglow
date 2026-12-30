// GlowKit's tests – the loops by letter, and the arrangement: what a screen asks for and what it is told. That every way into
// a letter plays the same notes at the same times is judged in C (Core/test/lettertest.c).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import XCTest
import GlowCore
import GlowKit

final class LettersTests: XCTestCase {
  private func made() -> (GlowEngine, GlowStage)? {
    for _ in 0..<40 {
      if let engine = GlowEngine(sampleRate: 48_000, views: 3) {
        let stage = GlowStage(engine: engine, keep: nil)
        stage.useLetters()
        stage.setTempo(240)                              // (a bar a second)
        stage.setClick(3)                                // (no click: a recording starts at once)
        return (engine, stage)
      }
      // (the engine of a test before this one may not have been let go of yet)
      RunLoop.main.run(until: Date().addingTimeInterval(0.05))
    }
    return nil
  }

  @discardableResult
  private func play(_ engine: GlowEngine, _ stage: GlowStage, _ seconds: Double) -> GlowStage.Picture {
    var l = [Float](repeating: 0, count: 512), r = l
    var left = Int(seconds * 48_000)
    engine.pump()
    while left > 0 {
      let n = min(512, left)
      glow_render(engine.raw, &l, &r, Int32(n), 0)
      left -= n
    }
    return stage.picture()
  }

  private func lay(_ engine: GlowEngine, _ stage: GlowStage, _ seat: GlowStage.Seat, bars: Double) {
    let note = stage.picture().strips[seat.rawValue].notes[7]
    stage.record(track: seat.rawValue)
    play(engine, stage, 0.1)
    stage.touch(seat, finger: 0, note: note, on: true)
    play(engine, stage, 0.3)
    stage.touch(seat, finger: 0, note: note, on: false)
    play(engine, stage, bars - 0.4)
    stage.record(track: seat.rawValue)
    play(engine, stage, 0.05)
  }

  func testLettersAndTheArrangement() throws {
    guard let (engine, stage) = made() else { return XCTFail("no engine of three views opened") }
    play(engine, stage, 0.1)
    lay(engine, stage, .keys, bars: 3)
    lay(engine, stage, .right, bars: 2)
    var p = play(engine, stage, 0.1)
    let keys = GlowStage.Seat.keys.rawValue, right = GlowStage.Seat.right.rawValue
    XCTAssertEqual(p.strips[keys].loop.bars, 3)
    XCTAssertEqual(p.strips[right].loop.bars, 2, "each loop has its own length")
    XCTAssertEqual(p.letters.now, 0)
    XCTAssertEqual(p.letters.bars, 3, "the letter is as long as its longest")
    XCTAssertNil(p.letters.next)

    // a new letter: a copy, on the next bar line
    stage.newLetter()
    p = play(engine, stage, 0.05)
    XCTAssertEqual(p.letters.next, 1)
    XCTAssertEqual(p.letters.asked, .bar)
    XCTAssertGreaterThan(p.letters.beatsToGo ?? 0, 0)
    XCTAssertEqual(p.live.letters, p.letters)
    XCTAssertNil(p.still.letters.beatsToGo)
    XCTAssertEqual(p.still.letters.next, 1)
    p = play(engine, stage, 1)
    XCTAssertEqual(p.letters.now, 1)
    XCTAssertEqual(p.strips[keys].slots.at, 1)
    XCTAssertEqual(p.strips[keys].slots.bars[0...1], [3, 3])
    XCTAssertEqual(p.strips[right].slots.bars[0...1], [2, 2])

    // one loop less in it; A asked for its end, and called off
    stage.clear(track: keys)
    p = play(engine, stage, 0.1)
    XCTAssertEqual(p.letters.bars, 2)
    stage.bring(letter: 0, atEnd: true)
    p = play(engine, stage, 0.02)
    XCTAssertEqual(p.letters.asked, .end)
    stage.bring(letter: 0, atEnd: true)
    p = play(engine, stage, 0.02)
    XCTAssertNil(p.letters.next)

    // the arrangement
    for l in [0, 0, 1] { stage.arrange(l) }
    stage.arrange(1, at: 1)
    stage.rearrange(0, to: 1)
    p = play(engine, stage, 0.05)
    XCTAssertEqual(p.letters.order, [1, 1, 0, 1])
    stage.unarrange(0)
    p = play(engine, stage, 0.05)
    XCTAssertEqual(p.letters.order, [1, 0, 1])
    XCTAssertEqual(p.letters.song, .off)
    stage.playArrangement(true)
    p = play(engine, stage, 0.05)
    XCTAssertEqual(p.letters.song, .on)
    XCTAssertEqual(p.letters.step, 0, "it plays its first letter already")
    XCTAssertEqual(p.letters.next, 0)
    p = play(engine, stage, 2.1)
    XCTAssertEqual(p.letters.step, 1)
    XCTAssertEqual(p.letters.now, 0)
    p = play(engine, stage, 3)
    XCTAssertEqual(p.letters.step, 2, "each letter once round")
    stage.bring(letter: 0)
    p = play(engine, stage, 1)
    XCTAssertEqual(p.letters.now, 0)
    XCTAssertEqual(p.letters.song, .paused)
    stage.playArrangement(true)
    stage.stay(inLetter: true)
    p = play(engine, stage, 0.05)
    XCTAssertEqual(p.letters.song, .on)
    XCTAssertTrue(p.letters.stays)
    stage.stay(inLetter: false)
    stage.transport(play: false)
    stage.playArrangement(from: 1)
    p = play(engine, stage, 0.05)
    XCTAssertEqual(p.letters.step, 1)
    XCTAssertEqual(p.letters.now, 0)

    // it is kept with the loops
    XCTAssertEqual(glow_song_ask(engine.raw), 1)
    play(engine, stage, 0.5)
    var n: Int32 = 0, change: UInt32 = 0
    let bytes = try XCTUnwrap(glow_song_take(engine.raw, &n, &change))
    defer { free(bytes) }
    XCTAssertEqual(glow_song_loops(bytes, n), 3)
    stage.wipeArrangement()
    stage.clear(letter: 0)
    p = play(engine, stage, 0.05)
    XCTAssertEqual(p.letters.order, [])
    XCTAssertEqual(p.strips[keys].slots.bars[0], 0)
    XCTAssertEqual(glow_song_put(engine.raw, bytes, n), 1)
    p = play(engine, stage, 0.05)
    XCTAssertEqual(p.letters.order, [1, 0, 1])
    XCTAssertEqual(p.strips[keys].slots.bars[0], 3)
  }

  func testWithoutLettersNothingIsOneByItself() {
    guard let engine = made()?.0 else { return XCTFail("no engine of three views opened") }
    engine.set(GS_LOOPS_LETTERS, 0, 0)
    let stage = GlowStage(engine: engine, keep: nil)
    play(engine, stage, 0.1)
    lay(engine, stage, .keys, bars: 3)
    lay(engine, stage, .right, bars: 1)
    let p = play(engine, stage, 2.2)
    XCTAssertEqual(p.strips[GlowStage.Seat.right.rawValue].loop.bars, 3, "as in Cacophony: the first loop's bars, or 2, 4, 8 times as many")
  }

  func testNames() {
    XCTAssertEqual((0..<4).map(GlowLetters.name), ["A", "B", "C", "D"])
    XCTAssertEqual(GlowLetters.name(11), "L")
    XCTAssertEqual(GlowLetters.name(12), "")
  }
}
