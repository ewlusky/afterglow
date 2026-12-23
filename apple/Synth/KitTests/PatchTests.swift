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

  func testTheSourcesAndTargetsAreTheCores() {
    XCTAssertEqual(SynthSource.all.map(\.key), ["amp", "env2", "lfo1", "lfo2", "strike", "lift", "press", "slide", "bend", "key", "dice",
                                                "wheel", "macro1", "macro2", "macro3", "macro4"])
    XCTAssertEqual(Set(SynthTarget.all.map(\.key)).count, SynthTarget.all.count)
    XCTAssertEqual(SynthTarget.named("filter1.cutoff")?.fullName, "Filter 1: Cutoff")
    XCTAssertEqual(SynthTarget.named("filter1.cutoff")?.text(2.5), "+2.50 oct")
    for t in SynthTarget.all {
      XCTAssertEqual(t.turn(1), t.most, t.key)
      XCTAssertEqual(t.turn(-1), -t.most, t.key)
      XCTAssertEqual(t.turn(t.knob(t.most / 3)), t.most / 3, accuracy: t.most * 1e-5, t.key)
    }
    XCTAssertNil(SynthSource.named("none"))
    XCTAssertNil(SynthTarget.named(""))
  }

  func testAPatchComesBackAsItWas() throws {
    for step in 0...10 {
      let p = SynthPatch(name: "Knobs at \(step)", values: SynthParam.all.map { $0.turn(Float(step) / 10) })
      XCTAssertEqual(try SynthPatch(data: p.data()), p)
    }
    XCTAssertEqual(SynthPatch().data(), SynthPatch().data(), "the same patch is the same file")
  }

  func testRoutesComeBackInTheirPlaces() throws {
    var p = SynthPatch(name: "All over")
    for (i, from) in SynthSource.all.enumerated() {
      let to = SynthTarget.all[i % SynthTarget.all.count]
      p.routes[i * 2 + 1] = SynthRoute(from, bothWays: i % 2 == 0, by: i % 3 == 0 ? nil : SynthSource.all[(i + 5) % SynthSource.all.count],
                                       byBothWays: i % 3 == 1, to: to, depth: to.turn(Float(i) / 8 - 1))
    }
    let back = try SynthPatch(data: p.data())
    XCTAssertEqual(back, p)
    XCTAssertNil(back.routes[0])
    let text = String(decoding: p.data(), as: UTF8.self)
    XCTAssertTrue(text.contains(#""from_sides" : 2"#), "a route's sides are always written: \(text)")
    XCTAssertFalse(String(decoding: SynthPatch().data(), as: UTF8.self).contains("routes"), "no routes, no word of them")

    let engine = SynthEngine(sampleRate: 48_000)!
    XCTAssertEqual(engine.routes, SynthRoute.none)
    engine.play(p)
    XCTAssertEqual(engine.routes, p.routes)
    XCTAssertEqual(engine.values, p.values)
    engine.set(nil, at: 1)
    XCTAssertNil(engine.routes[1])
    XCTAssertEqual(engine.routes[3], p.routes[3])
    var deep = try XCTUnwrap(p.routes[3])
    deep.depth = 1e6
    engine.set(deep, at: 1)
    XCTAssertEqual(engine.routes[1]?.depth, deep.to.most, "no deeper than its target allows")
    engine.play(SynthPatch())
    XCTAssertEqual(engine.routes, SynthRoute.none, "the next patch has none of them")
  }

  func testRoutesFromAnotherTime() throws {
    func routes(_ list: String) throws -> [String] {
      try patch(#"{"format":"synth-patch","version":1,"name":"","params":{"amp.attack":0.25},"routes":"# + list + "}").routes.enumerated().compactMap { place, r in
        r.map { "\(place + 1) \($0.from.key)\($0.bothWays ? " both" : "") by \($0.by?.key ?? "-")\($0.byBothWays ? " both" : "") to \($0.to.key) \($0.depth)" }
      }
    }
    // one that names what nobody knows is not there at all; the others are
    XCTAssertEqual(try routes(#"""
      [{"place":3,"from":"press","from_sides":1,"to":"filter1.cutoff","depth":2.5},
       {"place":4,"from":"breath","from_sides":1,"to":"filter1.cutoff","depth":1},
       {"place":5,"from":"press","from_sides":1,"to":"filter7.cutoff","depth":1},
       {"place":6,"from":"lfo1","from_sides":2,"by":"breath","by_sides":1,"to":"voice.pitch","depth":1},
       {"place":7,"from":"lfo1","from_sides":2,"by":"wheel","by_sides":2,"to":"voice.pitch","depth":0.25}]
      """#), ["3 press by - to filter1.cutoff 2.5", "7 lfo1 both by wheel both to voice.pitch 0.25"])
    // written by hand: no place, a place twice, one that is not there, no sides, too deep
    XCTAssertEqual(try routes(#"""
      [{"place":2,"from":"key","to":"voice.pan","depth":10}, {"place":2,"from":"dice","to":"voice.pan","depth":20},
       {"from":"strike","to":"voice.pan","depth":30}, {"place":99,"from":"lift","by":null,"to":"filter1.drive","depth":99}]
      """#), ["1 dice by - to voice.pan 20.0", "2 key by - to voice.pan 10.0", "3 strike by - to voice.pan 30.0", "4 lift by - to filter1.drive 36.0"])
    // places as far out as a number goes
    for far in ["-9223372036854775808", "9223372036854775807", "0", "-1", "33", "1e300", "2.5"] {
      XCTAssertEqual(try routes(#"[{"place":\#(far),"from":"press","to":"voice.pan","depth":1}]"#), ["1 press by - to voice.pan 1.0"], far)
    }
    // spoiled: the rest of the patch is read all the same
    for bad in ["null", "7", #""all""#, "{}", "[]", "[7, null, []]", #"[{"from":7,"to":"voice.pan","depth":1}]"#,
                #"[{"from":"press","by":7,"to":"voice.pan","depth":1}]"#, #"[{"from":"press","to":"voice.pan"}]"#, #"[{"from":"press","to":"voice.pan","depth":"far"}]"#] {
      XCTAssertEqual(try routes(bad), [], bad)
      XCTAssertEqual(value(try patch(#"{"format":"synth-patch","version":1,"name":"","params":{"amp.attack":0.25},"routes":"# + bad + "}"), "amp.attack"), 0.25, bad)
    }
    // more than there is room for: the first
    let many = "[" + (0..<40).map { #"{"from":"press","to":"voice.pan","depth":\#($0)}"# }.joined(separator: ",") + "]"
    let kept = try routes(many)
    XCTAssertEqual(kept.count, SynthRoute.places)
    XCTAssertEqual(kept.last, "32 press by - to voice.pan 31.0")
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
