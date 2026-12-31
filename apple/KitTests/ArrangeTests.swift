// ATELIER's tests – building a song of jams and playing them by hand (Arrange/), without a screen.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import XCTest
import GlowKit
@testable import Atelier

final class ArrangeTests: XCTestCase {
  private func sets(_ bars: [[Int]], at: Int = 0) -> [LoopSet] {
    bars.map { b in LoopSet(bars: b + [Int](repeating: 0, count: Parts.most - b.count), at: at) }
  }
  /// A: 4, 2 and 3 bars; B: 2 and 5.
  private var jams: Jams { Jams(sets([[4, 2], [2, 0], [3, 0], [0, 5]])) }

  func testThePageHasRoomOverRowsThatCanBeRead() {
    XCTAssertEqual(Arranging.room(266), 0, "none in a small module of the bench")
    for h in stride(from: 300.0, through: 1100, by: 7) {
      let over = Arranging.room(h)
      guard over > 0 else { continue }
      let l = LoopsLayout(width: 1000, height: h - over, parts: 4)
      XCTAssertGreaterThanOrEqual(l.row, 56, "\(h)")
      XCTAssertLessThanOrEqual(over + l.rows + LoopsLayout.over + LoopsLayout.foot, h + 0.01, "\(h)")
    }
    XCTAssertGreaterThan(Arranging.room(480), 0, "an iPad mini on its side has it")
    for w in stride(from: 320.0, through: 1400, by: 11) {
      let b = Arranging.Build(width: w)
      XCTAssertGreaterThanOrEqual(b.cell, w < 640 ? 110 : 150, "\(w)")
      XCTAssertLessThanOrEqual(Double(b.columns) * b.cell + b.shelf + b.panel, w + 0.01)
    }
  }

  func testAFootIsALetterOrBeginsOne() {
    var l = GlowLetters()
    let none = sets([[0], [0], [0], [0]])
    XCTAssertEqual(Arranging.foot(l, none, 0), .letter(plays: true, comes: false), "A is there from the start")
    XCTAssertEqual(Arranging.foot(l, none, 1), .begin(copy: false), "with nothing to copy")
    let two = sets([[4, 4], [0, 2], [2, 0], [0, 0]])
    l.beats = 16
    l.next = 1
    l.asked = .line
    XCTAssertEqual(Arranging.foot(l, two, 1), .letter(plays: false, comes: true))
    XCTAssertEqual(Arranging.foot(l, two, 2), .begin(copy: true))
    XCTAssertEqual(Arranging.says(.letter(plays: false, comes: true), asked: .line).hint, "Calls it off")
    XCTAssertTrue(Arranging.tap(l, 1) == (false, true))
    l.asked = .end
    XCTAssertTrue(Arranging.tap(l, 1) == (true, true), "called off just as it was asked for")
    XCTAssertTrue(Arranging.tap(l, 0) == (false, false))
    l.now = nil
    XCTAssertEqual(Arranging.foot(l, two, 0), .letter(plays: false, comes: false), "the players are at different ones")
  }

  func testASongIsBuilt() {
    var s = Arrangement()
    XCTAssertNil(s.add(2, jams), "there is no jam C")
    XCTAssertEqual(jams.who, [0, 1, 2, 3])
    XCTAssertEqual(Jams(sets([[0], [2, 0], [0, 0], [0, 3]])).who, [1, 3])
    let a = s.add(0, jams)!, b = s.add(1, jams)!, c = s.add(0, jams, at: 0)!
    XCTAssertEqual(s.blocks.map { $0.id }, [c, a, b])
    XCTAssertEqual(s.blocks[1].beats, 16, "as long as its longest loop")
    XCTAssertEqual(s.blocks[1].from, [0, 0, 0, nil])
    XCTAssertEqual(s.blocks[2].from, [1, nil, nil, 1])
    XCTAssertEqual(s.beats, 52)
    s.move(b, to: 0)
    XCTAssertEqual(s.blocks.map { $0.id }, [b, c, a])
    s.move(b, to: 2)
    XCTAssertEqual(s.blocks.map { $0.id }, [c, b, a], "before the one that stood there")
    s.move(b, to: 2)
    s.move(b, to: 1)
    XCTAssertEqual(s.blocks.map { $0.id }, [c, b, a], "it is there already")
    s.move(c, to: 3)
    XCTAssertEqual(s.blocks.map { $0.id }, [b, a, c])
    let d = s.copy(b)!
    XCTAssertEqual(s.blocks.map { $0.id }, [b, d, a, c])
    XCTAssertEqual(s.begins(2), 40)
    s.remove(d)
    s.set(a, player: 0, from: 1)
    XCTAssertEqual(s.block(a)?.from, [1, 0, 0, nil])
    XCTAssertTrue(s.block(a)!.mixed)
    XCTAssertEqual(s.block(a)!.lead, 0)
    s.set(a, player: 0, from: 1)
    XCTAssertNil(s.block(a)!.from[0], "tapped again: it is out")
    s.set(a, jam: 1, jams)
    XCTAssertEqual(s.block(a)?.from, [1, nil, nil, 1])
    s.lengthen(a, by: -1)
    XCTAssertEqual(s.block(a)?.beats, 12)
    for _ in 0..<9 { s.lengthen(a, by: -1) }
    XCTAssertEqual(s.block(a)?.beats, 4)
    for _ in 0..<40 { s.lengthen(a, by: 1) }
    XCTAssertEqual(s.block(a)?.beats, 128)
    s.change(a) { $0.beats = 6 }
    s.lengthen(a, by: 1)
    XCTAssertEqual(s.block(a)?.beats, 8, "on whole bars again")
    s.set(b, blend: .echo, beats: 2)
    s.blendAll(as: b)
    XCTAssertTrue(s.blocks.allSatisfy { $0.blend == .echo && $0.blendBeats == 2 })
    for _ in 0..<80 { s.add(0, jams) }
    XCTAssertEqual(s.blocks.count, GlowLetters.blocks)
    XCTAssertNil(s.copy(a))
    XCTAssertEqual(Set(s.blocks.map { $0.id }).count, GlowLetters.blocks)
    XCTAssertTrue(s.blocks.allSatisfy { $0.sane })
  }

  func testItIsKeptAndReadBack() throws {
    var s = Arrangement(), past = ArrangePast()
    past.mark(s)
    let a = s.add(0, jams)!
    past.mark(s)
    s.change(a) {
      $0.effect = .gate
      $0.slope = .rises
      $0.moves = [JamMove(at: 3, what: 16, to: 9)]
      $0.blend = .riser
    }
    s.round = false
    let data = try JSONEncoder().encode(JamBook(arrangement: s, sounds: nil))
    XCTAssertEqual(try JSONDecoder().decode(JamBook.self, from: data).arrangement, s)
    // (a block this build does not know, or that makes no sense, leaves the others)
    var odd = try XCTUnwrap(JSONSerialization.jsonObject(with: JSONEncoder().encode(s)) as? [String: Any])
    let good = try XCTUnwrap((odd["blocks"] as? [[String: Any]])?.first)
    var strange = good, long = good
    strange["blend"] = 77
    long["beats"] = 4000
    odd["blocks"] = [strange, good, good, long]
    XCTAssertEqual(try JSONDecoder().decode(Arrangement.self, from: JSONSerialization.data(withJSONObject: odd)).blocks, s.blocks)
    XCTAssertNil(past.back()?.blocks.first?.effect)
    XCTAssertEqual(past.back(), Arrangement())
    XCTAssertFalse(past.any)
    past.mark(Arrangement(), run: "level")
    past.mark(s, run: "level")
    XCTAssertNotNil(past.back())
    XCTAssertFalse(past.any, "a finger that goes on is one change")
  }

  /// A song's file: with its jams it opens again with the same blocks and sounds; one from before jams opens without, as it was.
  func testASongKeepsItsJams() throws {
    let stage = try JSONDecoder().decode(GlowStage.Kept.self, from: Data(#"{"sounds": [3, 1, 2, 0]}"#.utf8))
    var s = Arrangement()
    let a = s.add(0, jams)!, b = s.add(1, jams)!
    s.set(a, player: 0, from: 1)
    s.set(a, blend: .hand, beats: 8)
    s.change(b) { ($0.effect, $0.moves, $0.level[3]) = (.crush, [JamMove(at: 64, what: 9, to: 40)], 70) }
    let part = GlowJams.Part(sound: 4, pack: "", values: [Float](repeating: 0.5, count: 20))
    var sounds: GlowJams.Kept = [[GlowJams.Part?]](repeating: [nil, nil, nil, nil], count: GlowLetters.most)
    sounds[1][0] = part
    let song = SongBody(stage: stage, dials: .plain, book: ChordBook(), jams: JamBook(arrangement: s, sounds: sounds))
    let file = try JSONEncoder().encode(song)
    let back = try JSONDecoder().decode(SongBody.self, from: file)
    XCTAssertEqual(back, song)
    XCTAssertEqual(back.jams?.arrangement.blocks, s.blocks)
    XCTAssertEqual(back.jams?.sounds?[1][0], part)

    var old = try XCTUnwrap(JSONSerialization.jsonObject(with: file) as? [String: Any])
    old["jams"] = nil
    let before = try JSONDecoder().decode(SongBody.self, from: JSONSerialization.data(withJSONObject: old))
    XCTAssertNil(before.jams)
    XCTAssertEqual(before, SongBody(stage: stage, dials: .plain, book: ChordBook()))
    old["jams"] = "nonsense"
    XCTAssertEqual(try JSONDecoder().decode(SongBody.self, from: JSONSerialization.data(withJSONObject: old)), before, "what makes no sense takes nothing with it")
  }

  /// Jams and cables in one song: saved on the shelf and opened from it, both are there, and either is without the other.
  func testASongKeepsItsJamsAndItsCables() throws {
    let stage = try JSONDecoder().decode(GlowStage.Kept.self, from: Data(#"{"sounds": [3, 1, 2, 0]}"#.utf8))
    var s = Arrangement()
    let a = s.add(0, jams)!
    s.change(a) { ($0.effect, $0.blend) = (.gate, .riser) }
    var chains = EffectChains()
    chains.put("a", at: 5)
    let tag = try XCTUnwrap(chains[5]).tag
    var cables = Cables()
    for f in [Cables.From.wave(.sine, 4), .player(2, .press), .out(.effect(tag), module: "e", port: "lean")] {
      XCTAssertTrue(cables.put(Cables.One(from: f, to: .player(1), module: "m", row: "r", depth: -0.5)))
    }
    let song = SongBody(stage: stage, dials: .plain, book: ChordBook(), jams: JamBook(arrangement: s, sounds: nil), chains: chains, cables: cables)
    let folder = FileManager.default.temporaryDirectory.appendingPathComponent("jams-and-cables-\(UUID().uuidString)")
    defer { try? FileManager.default.removeItem(at: folder) }
    let one = SavedSong(id: UUID(), name: "Both", body: song, loops: Data())
    try SongShelf(folder: folder).write(one)
    let back = try XCTUnwrap(SongShelf(folder: folder).all().first { $0.id == one.id }).body
    XCTAssertEqual(back, song)
    XCTAssertEqual(back.jams?.arrangement, s)
    XCTAssertEqual(back.cables.all, cables.all)

    let file = try XCTUnwrap(JSONSerialization.jsonObject(with: JSONEncoder().encode(song)) as? [String: Any])
    func without(_ key: String) throws -> SongBody { try JSONDecoder().decode(SongBody.self, from: JSONSerialization.data(withJSONObject: file.filter { $0.key != key })) }
    var plain = song
    plain.jams = nil
    XCTAssertEqual(try without("jams"), plain)
    plain = song
    plain.cables = Cables()
    XCTAssertEqual(try without("cables"), plain)
  }

  func testWhatTheEngineIsTold() {
    var b = JamBlock(id: 7, beats: 2, from: [0, nil, 1, 0])
    b.effect = .half
    b.slope = .falls
    b.amount = 40
    b.blend = .hand
    b.blendBeats = 4
    b.moves = [JamMove(at: 5, what: 2, to: 63), JamMove(at: 200, what: 2, to: 0)]
    let e = b.engine
    XCTAssertEqual([e.id, e.beats, e.effect, e.how, e.amount, e.blend, e.blendBeats], [7, 2, 8, 2, 40, 1, 2], "a blend is no longer than its block")
    XCTAssertEqual(e.from, [0, nil, 1, 0])
    XCTAssertEqual(e.moves, [Int32(5 | 2 << 13 | 63 << 18)], "what lies past its end is not told")
    XCTAssertEqual(Set(JamEffect.allCases.map { $0.number }).count, JamEffect.allCases.count)
    XCTAssertTrue(JamEffect.allCases.allSatisfy { (1...20).contains($0.number) && !(13...16).contains($0.number) })
    for l in JamEffect.allCases.map({ $0.line }) + JamBlend.allCases.map({ $0.line }) {
      let art = LineArt(l).steps
      XCTAssertGreaterThan(art.count, 1, l)
      for s in art {
        switch s {
        case .move(let x, let y), .line(let x, let y), .curve(_, _, _, _, let x, let y): XCTAssertTrue((0...54).contains(x) && (0...24).contains(y), l)
        case .close: break
        }
      }
    }
    XCTAssertEqual(LineArt("M1 2 L3 4 C1 1 2 2 5 6 Z").steps, [.move(1, 2), .line(3, 4), .curve(1, 1, 2, 2, 5, 6), .close])
  }

  /// What is played by hand becomes blocks that begin and end on the beat, each loop where it was.
  func testWhatIsPlayedIsKept() {
    var take = JamTake(), l = GlowLetters(), at = [0, 0, 0, 0]
    l.beats = 16
    func to(_ clock: Double) {
      l.clock = clock
      l.at = clock.truncatingRemainder(dividingBy: 16)
      take.follow(l, at: at, jams, song: nil)
    }
    l.clock = 5.3
    l.at = 5.3
    take.begin(l)
    XCTAssertEqual(take.state, .waits)
    to(7.9)
    XCTAssertEqual(take.state, .waits)
    to(8.02)
    XCTAssertEqual(take.state, .on)
    take.pad(6, 0.5)
    to(9)
    take.pad(6, nil)
    take.bend((-1, 0.5))
    // the left pad to B at the twelfth beat; its loop of 2 bars goes on in step
    at[0] = 1
    to(12.03)
    take.bend(nil)
    to(14)
    l.out = [2]
    to(15.98)
    to(18.7)
    let b = take.end(jams)
    XCTAssertEqual(take.state, .off)
    XCTAssertEqual(b.map { $0.beats }, [4, 4, 4])
    XCTAssertEqual(b.map { $0.from }, [[0, 0, 0, nil], [1, 0, 0, nil], [1, 0, nil, nil]])
    XCTAssertEqual(b[0].start, [8, 0, 8, 0], "4, 2 and 3 bars, from the eighth beat on")
    XCTAssertEqual(b[1].start, [4, 4, 0, 0])
    XCTAssertEqual(b[2].start, [0, 0, 0, 0])
    XCTAssertEqual(b[0].moves.map { $0.what }, [6, 6, 16, 17])
    XCTAssertEqual(b[0].moves[1], JamMove(at: 64, what: 6, to: 0))
    XCTAssertEqual(b[1].moves.first, JamMove(at: 0, what: 16, to: 1), "the bend goes on over the line")
    XCTAssertTrue(b.allSatisfy { $0.sane })
    // nothing played: nothing kept
    take.begin(GlowLetters())
    XCTAssertEqual(take.end(jams), [])
  }

  func testABlockOfTheSongIsKeptAsItIs() {
    var take = JamTake(), l = GlowLetters()
    var b = JamBlock(id: 3, beats: 8, from: [0, 0, 0, nil])
    (b.effect, b.blend, b.blendBeats) = (.echo, .roll, 2)
    l.song = true
    l.block = 3
    l.beats = 8
    take.begin(l)
    for i in 0...60 {
      l.clock = Double(i) * 0.25 + 0.01
      l.at = l.clock.truncatingRemainder(dividingBy: 8)
      take.follow(l, at: [0, 0, 0, 0], jams, song: b)
    }
    let k = take.end(jams)
    XCTAssertEqual(k.map { $0.beats }, [8, 8])
    XCTAssertEqual(k[0].blend, .roll)
    XCTAssertEqual(k[0].blendBeats, 2)
    XCTAssertEqual(k[0].effect, .echo)
  }

  func testPartsByHand() {
    var l = GlowLetters()
    let j = jams
    XCTAssertEqual(Perform.clip(l, j, 1, 1, at: 0, queued: nil, runs: true), .none)
    XCTAssertEqual(Perform.clip(l, j, 0, 0, at: 0, queued: nil, runs: true), .plays)
    XCTAssertEqual(Perform.clip(l, j, 0, 0, at: 0, queued: nil, runs: false), .rests)
    XCTAssertEqual(Perform.clip(l, j, 0, 1, at: 0, queued: 1, runs: true), .comes)
    XCTAssertEqual(Perform.clip(l, j, 0, 0, at: 0, queued: 1, runs: true), .goes)
    l.out = [0]
    XCTAssertEqual(Perform.clip(l, j, 0, 0, at: 0, queued: nil, runs: true), .rests)
    l.out = []
    l.next = 1
    XCTAssertEqual(Perform.clip(l, j, 0, 1, at: 0, queued: nil, runs: true), .comes)
    let mixed = Perform.shuffle(j, at: [0, 0, 0, 0], held: [3]) { $0 - 1 }
    XCTAssertEqual(mixed, [1, nil, nil, nil], "who has one jam only, or is held, stays")

    var bend = Perform.Loop()
    bend.down(4, 0, 0)
    for i in 1...10 { bend.moved(4 + Double(i) * 0.1, Double(i) / 10, 0) }
    XCTAssertNil(bend.at(5))
    XCTAssertTrue(bend.up(5.1))
    XCTAssertEqual(bend.beats, 1)
    XCTAssertEqual(bend.at(6.55)?.x ?? 0, 0.5, accuracy: 0.001)
    bend.down(8, 0, 0)
    XCTAssertFalse(bend.up(8.1), "a tap does not repeat")
  }

  func testWords() {
    XCTAssertEqual([1, 2, 4, 8, 6].map(JamBlock.long), ["1 beat", "2 beats", "1 bar", "2 bars", "6 beats"])
    XCTAssertEqual(Arranging.length(256, tempo: 120), "2:08, 64 bars")
    for m in JamMode.allCases { for b in [0, 3] { for j in [jams, Jams([])] { XCTAssertLessThanOrEqual(Arranging.line(m, j, blocks: b).small.count, 62) } } }
    XCTAssertEqual(Arranging.Carried("block:12"), .block(12))
    XCTAssertEqual(Arranging.Carried(Arranging.Carried.jam(3).word), .jam(3))
    XCTAssertNil(Arranging.Carried("https://example.com"))
    XCTAssertEqual(Arranging.loud([0, 1], 0.25, start: 0, beats: 4, loop: 4), 0.5, accuracy: 0.001)
    XCTAssertEqual(Set((0..<GlowLetters.most).map { JamInk.hue($0) }).count, GlowLetters.most)
  }
}
