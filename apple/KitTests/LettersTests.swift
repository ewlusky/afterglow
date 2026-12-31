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

  private let keys = GlowStage.Seat.keys.rawValue, right = GlowStage.Seat.right.rawValue

  func testLettersComeInAndGo() throws {
    guard let (engine, stage) = made() else { return XCTFail("no engine of three views opened") }
    play(engine, stage, 0.1)
    lay(engine, stage, .keys, bars: 3)
    lay(engine, stage, .right, bars: 2)
    var p = play(engine, stage, 0.1)
    XCTAssertEqual(p.strips[keys].loop.bars, 3)
    XCTAssertEqual(p.strips[right].loop.bars, 2, "each loop has its own length")
    XCTAssertEqual(p.letters.now, 0)
    XCTAssertEqual(p.letters.beats, 12, "the letter is as long as its longest")
    XCTAssertNil(p.letters.next)
    XCTAssertEqual(p.letters.line, 4)

    // a new letter: a copy, on the next bar line
    stage.newLetter(1)
    p = play(engine, stage, 0.05)
    XCTAssertEqual(p.letters.next, 1)
    XCTAssertEqual(p.letters.asked, .line)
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
    XCTAssertEqual(p.letters.beats, 8)
    stage.bring(letter: 0, atEnd: true)
    p = play(engine, stage, 0.02)
    XCTAssertEqual(p.letters.asked, .end)
    stage.bring(letter: 0, atEnd: true)
    p = play(engine, stage, 0.02)
    XCTAssertNil(p.letters.next)

    // one player to A on the beat, and out, and how loud
    stage.line(1)
    stage.bring(track: keys, letter: 0)
    p = play(engine, stage, 0.3)
    XCTAssertEqual(p.strips[keys].slots.at, 0)
    XCTAssertEqual(p.strips[right].slots.at, 1)
    XCTAssertNil(p.letters.now, "they are at different ones")
    XCTAssertEqual(p.letters.line, 1)
    stage.out(track: keys)
    stage.loud(0.5, track: right)
    p = play(engine, stage, 0.3)
    XCTAssertEqual(p.letters.out, [keys])
    XCTAssertEqual(p.letters.levels[right], 0.5, accuracy: 0.001)
    stage.transport(play: false)
    p = play(engine, stage, 0.05)
    XCTAssertEqual(p.letters.out, [])
    XCTAssertEqual(p.letters.levels, [1, 1, 1, 1])
    stage.bend((x: -0.5, y: 0.2))
    stage.bend(nil)
  }

  func testTheArrangementPlays() throws {
    guard let (engine, stage) = made() else { return XCTFail("no engine of three views opened") }
    play(engine, stage, 0.1)
    lay(engine, stage, .keys, bars: 2)
    lay(engine, stage, .right, bars: 1)
    stage.newLetter(1)
    play(engine, stage, 1.2)
    let song = GlowArrangement(engine: engine)
    func block(_ id: Int, _ letter: Int, _ beats: Int) -> GlowBlock { GlowBlock(id: id, beats: beats, from: [letter, letter, letter, letter], start: [0, 0, 0, 0], level: [100, 100, 100, 100]) }
    var b = [block(5, 0, 4), block(6, 1, 8), block(9, 0, 6)]
    b[1].from[keys] = nil
    b[1].level[right] = 60
    b[2].blend = 6
    b[2].moves = [GlowBlock.move(at: 0, what: 16, to: 1), GlowBlock.move(at: 64, what: 16, to: 0)]
    song.write(b)
    stage.play(block: 0)
    var p = play(engine, stage, 0.1)
    XCTAssertTrue(p.letters.song)
    XCTAssertTrue(p.playing)
    XCTAssertEqual(p.letters.block, 5)
    XCTAssertEqual(p.letters.nextBlock, 6)
    XCTAssertEqual(p.letters.beats, 4)
    p = play(engine, stage, 1)
    XCTAssertEqual(p.letters.block, 6)
    XCTAssertEqual(p.letters.out, [keys])
    XCTAssertEqual(p.letters.levels[right], 0.6, accuracy: 0.001)
    XCTAssertEqual(p.strips[right].slots.at, 1)
    // changed while it plays: heard at once, and known by its number wherever it stands
    b[1].from[keys] = 1
    song.write([b[2], b[1]])
    p = play(engine, stage, 0.1)
    XCTAssertEqual(p.letters.block, 6)
    XCTAssertEqual(p.letters.out, [])
    stage.jump(to: 1)
    p = play(engine, stage, 0.05)
    XCTAssertEqual(p.letters.jump, 6)
    stage.jump(to: 1)
    p = play(engine, stage, 2)
    XCTAssertEqual(p.letters.block, 9)
    // the hands take over, and give it back on the bar
    stage.takeOver()
    p = play(engine, stage, 0.05)
    XCTAssertFalse(p.letters.song)
    XCTAssertTrue(p.playing)
    stage.back(to: 0)
    p = play(engine, stage, 0.02)
    XCTAssertTrue(p.letters.back || p.letters.song)
    p = play(engine, stage, 1)
    XCTAssertTrue(p.letters.song)
    // it stops at its end when it does not go round
    stage.round(false)
    p = play(engine, stage, 5)
    XCTAssertFalse(p.playing)
    XCTAssertFalse(p.letters.song)
  }

  /// A letter's sounds and levels are its own: a player that goes to another one has what it had there.
  func testEveryLetterHasItsOwnSounds() throws {
    guard let (engine, stage) = made() else { return XCTFail("no engine of three views opened") }
    play(engine, stage, 0.1)
    let first = Int(engine.get(GS_SOUND, keys))
    lay(engine, stage, .keys, bars: 1)
    stage.newLetter(1)
    var p = play(engine, stage, 1.3)
    XCTAssertEqual(p.letters.now, 1)
    XCTAssertEqual(p.strips[keys].sound, first, "a copy begins with the same sound")
    stage.setSound(4, track: keys)
    stage.setLevel(0.3, track: keys)
    engine.set(GS_CH_ON, keys, 1)
    p = play(engine, stage, 0.1)
    stage.bring(letter: 0)
    p = play(engine, stage, 1.2)
    XCTAssertEqual(p.letters.now, 0)
    XCTAssertEqual(p.strips[keys].sound, first)
    XCTAssertEqual(p.strips[keys].level, GlowStage.start[keys], accuracy: 0.001)
    XCTAssertEqual(stage.levels[keys], GlowStage.start[keys], accuracy: 0.001)
    XCTAssertEqual(engine.get(GS_CH_ON, keys), 0)
    XCTAssertEqual(stage.jams.sound(keys, in: 1, stage)?.number, 4)
    stage.jams.set(level: 0.4, keys, in: 1, stage)

    // a song keeps them all, and another one brings its own
    let kept = stage.jams.kept(stage)
    XCTAssertEqual(kept[1][keys]?.sound, 4)
    XCTAssertNil(kept[2][keys])
    let back = try JSONDecoder().decode(GlowJams.Kept.self, from: JSONEncoder().encode(kept))
    XCTAssertEqual(back, kept)
    stage.jams.wear(nil, stage)
    p = play(engine, stage, 0.1)
    XCTAssertEqual(stage.jams.kept(stage)[1][keys]?.sound, first, "a song from before: every letter has what the song has")
    stage.jams.wear(kept, stage)
    p = play(engine, stage, 0.1)
    XCTAssertEqual(stage.jams.kept(stage), kept)
    stage.bring(letter: 1)
    p = play(engine, stage, 1.2)
    XCTAssertEqual(p.strips[keys].sound, 4)
    XCTAssertEqual(p.strips[keys].level, 0.4, accuracy: 0.001)
    XCTAssertEqual(engine.get(GS_CH_ON, keys), 1)
    XCTAssertEqual(stage.jams.packs(stage), [])
  }

  /// And its own second sound, which another letter may not have.
  func testEveryLetterHasItsOwnSecondSound() throws {
    guard let (engine, stage) = made() else { return XCTFail("no engine of three views opened") }
    play(engine, stage, 0.1)
    lay(engine, stage, .keys, bars: 1)
    stage.newLetter(1)
    var p = play(engine, stage, 1.3)
    let first = p.strips[keys].sound
    stage.flip(track: keys)
    stage.setSound(4, track: keys, second: true)
    stage.setLevel(0.3, track: keys)
    p = play(engine, stage, 0.1)
    XCTAssertEqual(p.strips[keys].sound, 4)
    stage.bring(letter: 0)
    p = play(engine, stage, 1.2)
    XCTAssertEqual(p.letters.now, 0)
    XCTAssertFalse(p.strips[keys].hasSecond)
    XCTAssertEqual(p.strips[keys].sound, first, "no second one here: the fingers play the first")
    let kept = stage.jams.kept(stage)
    XCTAssertNil(kept[0][keys]?.second)
    XCTAssertEqual(kept[1][keys]?.second, GlowStage.Second(sound: 4, level: 0.3))
    XCTAssertTrue(stage.jams.sounds(stage).contains(4))
    XCTAssertEqual(try JSONDecoder().decode(GlowJams.Kept.self, from: JSONEncoder().encode(kept)), kept)
    stage.jams.wear(nil, stage)
    p = play(engine, stage, 0.1)
    stage.jams.wear(kept, stage)
    p = play(engine, stage, 0.1)
    XCTAssertEqual(stage.jams.kept(stage), kept)
    stage.bring(letter: 1)
    p = play(engine, stage, 1.2)
    XCTAssertEqual(p.strips[keys].sound, 4)
    XCTAssertEqual(p.strips[keys].level, 0.3, accuracy: 0.001)
    // a sound picked in A that comes while the player is at B is A's, and B keeps what it has
    let b = stage.jams.kept(stage)[1][keys]
    stage.jams.give(5, pack: "p:late", keys, in: 0, second: true, fresh: true, stage)
    var now = stage.jams.kept(stage)
    XCTAssertEqual(now[1][keys], b)
    XCTAssertEqual(now[0][keys]?.second?.pack, "p:late")
    XCTAssertEqual(now[0][keys]?.second?.knobs, [0.5, 0.5, 0.5])
    XCTAssertEqual(now[0][keys]?.second?.level, now[0][keys]?.values[GJ_LEVEL - 1], "as loud as the first one there")
    p = play(engine, stage, 0.1)
    XCTAssertEqual(p.strips[keys].sound, 4)
    stage.bring(letter: 0)
    p = play(engine, stage, 1.2)
    XCTAssertEqual(p.strips[keys].sound, 5)
    // and one that has not come yet is in what the song keeps
    now = GlowJams.coming("p:soon", keys, in: 1, second: true, fresh: true, now)
    XCTAssertEqual(now[1][keys]?.second?.pack, "p:soon")
    XCTAssertEqual(now[1][keys]?.second?.level, 0.3)
    XCTAssertEqual(now[0][keys]?.second?.pack, "p:late")
  }

  /// A sound picked after a song's letters came and before the first picture of them is the one that plays and is kept.
  func testASoundPickedAsASongOpensStays() {
    guard let (engine, stage) = made() else { return XCTFail("no engine of three views opened") }
    play(engine, stage, 0.1)
    lay(engine, stage, .keys, bars: 1)
    stage.setSound(3, track: keys)
    stage.setLevel(0.4, track: keys)
    play(engine, stage, 0.1)
    let kept = stage.jams.kept(stage)
    XCTAssertEqual(kept[0][keys]?.sound, 3)
    for two in [false, true] {
      stage.jams.wear(kept, stage)
      stage.setSound(two ? 7 : 6, track: keys, second: two)
      let p = play(engine, stage, 0.1), now = stage.jams.kept(stage)[0][keys]
      XCTAssertEqual(two ? now?.second?.sound : now?.sound, two ? 7 : 6)
      XCTAssertEqual(engine.get(two ? GS_TWO_SOUND : GS_SOUND, keys), two ? 7 : 6)
      XCTAssertEqual(p.strips[keys].level, 0.4, accuracy: 0.001, "the rest is the song's")
    }
    stage.takeOutSecond(track: keys)
    stage.jams.wear(kept, stage)
    XCTAssertEqual(play(engine, stage, 0.1).strips[keys].sound, 3, "nothing was picked: the song's")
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
