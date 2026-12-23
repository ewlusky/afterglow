// SynthKit's tests - the parameters and a patch, as a person's files keep them.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

import XCTest
import SynthKit

final class PatchTests: XCTestCase {
  private func patch(_ json: String) throws -> SynthPatch { try SynthPatch(data: Data(json.utf8)) }
  private func value(_ p: SynthPatch, _ key: String) -> Float { p.values[SynthParam.named(key)!.index] }

  func testTheTableInSwiftIsTheCoresTable() {
    XCTAssertGreaterThan(SynthParam.all.count, 0)
    for (i, p) in SynthParam.all.enumerated() {
      XCTAssertEqual(p.index, i)
      XCTAssertEqual(SynthParam.numbered(p.id)?.key, p.key)
      XCTAssertEqual("\(p.groupKey).\(p.ownKey)", p.key)
      XCTAssertTrue(p.range.contains(p.start), p.key)
      XCTAssertEqual(p.kind == .choice, !p.choices.isEmpty, p.key)
      XCTAssertFalse(p.text(p.start).isEmpty, p.key)
    }
    XCTAssertNil(SynthParam.numbered(0))
    XCTAssertEqual(SynthParam.named("play.strike_curve")?.choices, ["Soft", "Straight", "Hard", "Fixed"])
  }

  func testAPatchComesBackAsItWas() throws {
    for step in 0...10 {
      let p = SynthPatch(name: "Knobs at \(step)", values: SynthParam.all.map { $0.turn(Float(step) / 10) })
      XCTAssertEqual(try SynthPatch(data: p.data()), p)
    }
    XCTAssertEqual(SynthPatch().data(), SynthPatch().data(), "the same patch is the same file")
  }

  func testAPatchFromAnotherTime() throws {
    // from before most parameters were there, with one that has gone since, a choice nobody knows, and values out of range
    let old = try patch(#"{"format":"synth-patch","version":1,"name":"Old","params":{"amp.attack":0.25,"amp.gone":7,"play.strike_curve":"Steps","play.voices":99,"amp.sustain":"loud","amp.release":null}}"#)
    XCTAssertEqual(old.name, "Old")
    XCTAssertEqual(value(old, "amp.attack"), 0.25)
    XCTAssertEqual(value(old, "play.voices"), 16)
    for key in ["play.strike_curve", "amp.sustain", "amp.release", "amp.decay"] {
      XCTAssertEqual(value(old, key), SynthParam.named(key)!.start, key)
    }
    XCTAssertThrowsError(try patch(#"{"format":"synth-patch","version":2,"name":"","params":{}}"#)) { XCTAssertEqual($0 as? SynthPatch.Unreadable, .newer(2)) }
    for bad in ["", "[]", "{}", #"{"format":"something","version":1,"name":"","params":{}}"#] {
      XCTAssertThrowsError(try patch(bad)) { XCTAssertEqual($0 as? SynthPatch.Unreadable, .notAPatch) }
    }
  }

  func testAChoiceIsKeptByItsName() {
    var p = SynthPatch(name: "Hard")
    p.values[SynthParam.named("play.strike_curve")!.index] = 2
    let text = String(decoding: p.data(), as: UTF8.self)
    XCTAssertTrue(text.contains(#""play.strike_curve" : "Hard""#), text)
    XCTAssertTrue(text.contains(#""amp.attack" : 0.005"#), "a number as a person would write it: \(text)")
  }

  func testAnEngineTakesAPatch() {
    let engine = SynthEngine(sampleRate: 48_000)!
    XCTAssertNil(SynthEngine(sampleRate: 1))
    XCTAssertEqual(engine.values, SynthPatch().values)
    let top = SynthParam.all.map { $0.range.upperBound }
    engine.values = top
    XCTAssertEqual(engine.values, top)
    XCTAssertTrue(engine.change(sampleRate: 44_100))
    XCTAssertEqual(engine.values, top, "a host may set the rate after the patch")
    XCTAssertFalse(engine.change(sampleRate: 3))
    XCTAssertEqual(engine.sampleRate, 44_100)
  }
}
