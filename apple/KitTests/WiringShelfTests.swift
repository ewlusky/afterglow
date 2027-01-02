// ATELIER's tests – what the wiring page has of the app's modules (Atelier/WiringShelf.swift): the list at the left of
// the table, and what a word of the song is called there. The modules are the real ones (modules/*), read as the app
// reads them; the song is made up.
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).

import Foundation
import XCTest
import GlowKit
@testable import Atelier

final class WiringShelfTests: XCTestCase {
  private static let at = URL(fileURLWithPath: #filePath).deletingLastPathComponent().deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("modules")
  private static let modules: [GlowInstrument] = {
    return ((try? FileManager.default.contentsOfDirectory(atPath: at.path)) ?? []).sorted().compactMap { dir in
      guard let m = try? Data(contentsOf: at.appendingPathComponent(dir).appendingPathComponent("module.json")),
            let s = try? Data(contentsOf: at.appendingPathComponent(dir).appendingPathComponent("sounds.json")) else { return nil }
      return GlowInstrument(module: m, sounds: s)
    }
  }()
  private func module(_ id: String) -> GlowInstrument? { WiringShelfTests.modules.first { $0.id == id } }
  private func says(_ word: String) -> Wiring.Def { WiringShelf.says(word, own: { $0 == 28 ? "Warm Pad" : nil }, module: module) }

  func testTheListHasEveryModuleWithWhatPlaysFirstAndTheEffectsAsARowHasThem() throws {
    let all = WiringShelfTests.modules, list = WiringShelf.list(all)
    XCTAssertGreaterThan(all.count, 20, "the modules were not found")
    XCTAssertEqual(list.map { $0.id }.sorted(), all.map { $0.id }.sorted(), "each of them once")
    XCTAssertEqual(WiringShelf.list(all.reversed()), list, "in whatever order they come")
    // what plays stands before every effect, and the effects by where they usually stand in a row
    let firstEffect = try XCTUnwrap(list.firstIndex { $0.isEffect })
    XCTAssertGreaterThan(firstEffect, 0)
    XCTAssertTrue(list[..<firstEffect].allSatisfy { !$0.isEffect } && list[firstEffect...].allSatisfy { $0.isEffect })
    let places = try list[firstEffect...].map { try XCTUnwrap(Wiring.stands.firstIndex(of: XCTUnwrap($0.def.family)), $0.id + " has a family no row knows") }
    XCTAssertEqual(places, places.sorted())
    XCTAssertEqual(Set(places).count, Wiring.stands.count, "there is an effect of every kind")
    // and each kind by its name
    for (a, b) in zip(list, list.dropFirst()) where a.isEffect == b.isEffect && a.def.family == b.def.family {
      XCTAssertLessThanOrEqual(a.name.lowercased(), b.name.lowercased())
    }
    for e in list {
      let m = try XCTUnwrap(module(e.id))
      XCTAssertEqual(e.name, m.name)
      XCTAssertEqual(e.isEffect, m.isEffect)
      // what is dropped is its first sound, by the id the library has for it
      XCTAssertEqual(e.def.type, "/module/" + m.id + "/" + m.sounds[0].name)
      XCTAssertEqual(Wiring.module(of: e.def.type), m.id)
      XCTAssertEqual(e.def.name, m.isEffect ? m.name : m.sounds[0].name)
      XCTAssertEqual(e.def.gives, m.gives.map { $0.name })
      XCTAssertEqual(e.def.family == nil, !m.isEffect, "only an effect has a place in a row")
      // and the song's word for it says the same
      XCTAssertEqual(says(e.def.type), m.isEffect ? Wiring.Def(kind: .sound, type: e.def.type, name: m.sounds[0].name, gives: e.def.gives) : e.def)
      XCTAssertEqual(says("fx/3/" + e.def.type), Wiring.Def(kind: .effect, type: "fx/3/" + e.def.type, name: m.name, gives: e.def.gives, family: m.sounds[0].family))
    }
    XCTAssertTrue(list.contains { !$0.def.gives.isEmpty }, "one of them gives something besides its sound")
    XCTAssertEqual(WiringShelf.list([]), [])
  }

  func testAWordOfTheSongHasAName() throws {
    // one of the engine's own, by its number
    XCTAssertEqual(says("own/28"), Wiring.Def(kind: .sound, type: "own/28", name: "Warm Pad"))
    XCTAssertEqual(says("own/3"), Wiring.Def(kind: .sound, type: "own/3", name: "Sound 4"), "one whose name is not known is still told from the others")
    // a module's other sounds, each by its name
    let prism = try XCTUnwrap(module("atelier.syn.prism"))
    XCTAssertGreaterThan(prism.sounds.count, 1)
    for (n, s) in prism.sounds.enumerated() {
      let word = try XCTUnwrap(WiringShelf.word(prism, sound: n))
      XCTAssertEqual(says(word).name, s.name)
      XCTAssertEqual(WiringShelf.def(prism, sound: n, word: word), says(word))
    }
    XCTAssertNil(WiringShelf.word(prism, sound: prism.sounds.count))
    XCTAssertNil(WiringShelf.word(prism, sound: -1))
    XCTAssertNil(WiringShelf.def(prism, sound: prism.sounds.count, word: "x"))
    // an effect's other settings are all called as the effect is, and stand where its kind stands
    let chorus = try XCTUnwrap(module("atelier.eff.chorus"))
    for n in chorus.sounds.indices {
      let key = "fx/9/" + (WiringShelf.word(chorus, sound: n) ?? "")
      XCTAssertEqual(says(key), Wiring.Def(kind: .effect, type: key, name: chorus.name, gives: chorus.gives.map { $0.name }, family: "motion"))
    }
    // a sound the module no longer has keeps its name; an effect's is the module's
    XCTAssertEqual(says("/module/atelier.syn.prism/Gone Away"), Wiring.Def(kind: .sound, type: "/module/atelier.syn.prism/Gone Away", name: "Gone Away", gives: prism.gives.map { $0.name }))
    XCTAssertEqual(says("fx/2//module/atelier.eff.chorus/Gone Away"), Wiring.Def(kind: .effect, type: "fx/2//module/atelier.eff.chorus/Gone Away", name: chorus.name, gives: chorus.gives.map { $0.name }, family: "motion"))
    // (and what the module gives is still given: a cable from it stays a fiber)
    let larynx = try XCTUnwrap(module("atelier.syn.larynx")), punch = try XCTUnwrap(module("atelier.eff.punch"))
    XCTAssertEqual(larynx.gives.map { $0.name }, ["Loudness", "Mouth"])
    XCTAssertEqual(says("/module/atelier.syn.larynx/Gone Away").gives, ["Loudness", "Mouth"])
    XCTAssertEqual(says("fx/5//module/atelier.eff.punch/Gone Away").gives, punch.gives.map { $0.name })
    XCTAssertFalse(punch.gives.isEmpty)
    // a setting of an effect that says a kind of its own stands where that kind stands
    let made = try XCTUnwrap(GlowInstrument(module: Data(contentsOf: WiringShelfTests.at.appendingPathComponent("atelier.eff.chorus/module.json")),
                                            sounds: Data(#"{"sounds": [{"name": "Plain"}, {"name": "Roomy", "family": "space"}]}"#.utf8)))
    XCTAssertEqual(WiringShelf.says("fx/1//module/atelier.eff.chorus/Roomy", own: { _ in nil }, module: { _ in made }).family, "space")
    XCTAssertEqual(WiringShelf.says("fx/1//module/atelier.eff.chorus/Plain", own: { _ in nil }, module: { _ in made }).family, "motion")
    XCTAssertEqual(WiringShelf.def(made, sound: 1, word: "fx/1/x")?.family, "space")
    // a module that is not on this iPad, and a pack's sound: the last of its id
    XCTAssertEqual(says("/module/someone.syn.other/Far Bell"), Wiring.Def(kind: .sound, type: "/module/someone.syn.other/Far Bell", name: "Far Bell"))
    XCTAssertEqual(says("fx/4//module/someone.eff.other/Far Room"), Wiring.Def(kind: .effect, type: "fx/4//module/someone.eff.other/Far Room", name: "Far Room"))
    XCTAssertEqual(says("My Pack.zip/Glass Harp"), Wiring.Def(kind: .sound, type: "My Pack.zip/Glass Harp", name: "Glass Harp"))
    // and what is nothing at all is still something to draw
    XCTAssertEqual(says(""), Wiring.Def(kind: .sound, type: "", name: "Sound"))
    XCTAssertEqual(says("fx/1/").kind, .effect, "what begins as an effect's key does is never taken for a sound")
  }

  func testASongOfRealModulesOpensWithTheirNamesAndAnEffectFromTheListFindsItsPlace() throws {
    let prism = try XCTUnwrap(module("atelier.syn.prism")), chorus = try XCTUnwrap(module("atelier.eff.chorus")), list = WiringShelf.list(WiringShelfTests.modules)
    let engine = try XCTUnwrap(GlowEngine()), stage = GlowStage(engine: engine, keep: nil)
    var kept = stage.kept
    let glass = try XCTUnwrap(WiringShelf.word(prism, sound: 0))
    kept.packs = ["", glass, "", ""]
    var chains = EffectChains()
    chains.put(try XCTUnwrap(WiringShelf.word(chorus, sound: 0)), at: 4)
    let body = SongBody(stage: kept, dials: Dials(reading: engine), book: ChordBook(), chains: chains, cables: Cables())
    let seats: [Wiring.Def?] = [Wiring.Def(kind: .instrument, type: "pad-left", name: "Left Pad"), Wiring.Def(kind: .instrument, type: "keys", name: "Keys"), nil, nil]
    var p = WiringPlan(song: body, seats: seats, says: says, surface: Tabletop.Size(w: 1100, h: 700))
    XCTAssertEqual(Set(p.shapes.map { $0.name }), ["Left Pad", "Keys", "Out", kept.sounds[0] == 28 ? "Warm Pad" : "Sound \(kept.sounds[0] + 1)", prism.sounds[0].name, chorus.name])
    XCTAssertEqual(p.shapes.first { $0.kind == .effect }?.player, 1)
    // a compressor from the list, set down at the right of the keys' chorus and linked by a fiber to the sound the
    // keys play: it comes to that sound's row where its kind usually stands, which is before a chorus
    let comp = try XCTUnwrap(list.first { $0.id == "atelier.eff.compressor" }), wide = try XCTUnwrap(p.shapes.first { $0.name == chorus.name })
    let sound = try XCTUnwrap(p.shapes.first { $0.name == prism.sounds[0].name })
    let id = try XCTUnwrap(p.drop(comp.def, at: Point(x: wide.frame.maxX + 200, y: wide.frame.mid.y + 120)))
    let from = try XCTUnwrap(p.shapes.first { $0.id == id }).frame.corners[0]
    var time = 1.0
    p.down(1, at: from, time: time)
    for k in 1...20 {
      time += 1.0 / 60
      p.moved(1, at: from + (sound.frame.mid - from) * (Double(k) / 20), time: time)
      p.pass(1.0 / 60)
    }
    XCTAssertEqual(p.line, WiringPlan.Line(text: comp.name + " comes to " + chorus.name + ", first.", mood: .yes))
    guard case .linked? = p.up(1, at: sound.frame.mid, time: time).first else { return XCTFail(p.line.text) }
    var now = body
    XCTAssertEqual(p.write(into: &now), Wiring.Song.Asked())
    XCTAssertEqual(now.chains.inChain(1).compactMap { $0?.sound }, [comp.def.type, WiringShelf.word(chorus, sound: 0) ?? ""])
    // and the song opens again with the same names
    let again = WiringPlan(song: now, seats: seats, says: says, surface: Tabletop.Size(w: 1100, h: 700))
    XCTAssertEqual(again.shapes.filter { $0.kind == .effect }.map { $0.name }.sorted(), [chorus.name, comp.name].sorted())
  }
  private typealias Point = Tabletop.Point
}
