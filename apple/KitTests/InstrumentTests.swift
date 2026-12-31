// GlowKit's tests – a module's own files (GlowInstrument.swift): every module of modules/ is read, and what is no module is not.
// Needs nothing of Apple's: it runs on Linux too (linux.sh).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import Foundation
import XCTest
import GlowKit

final class InstrumentTests: XCTestCase {
  private var folder: URL {
    URL(fileURLWithPath: #filePath).deletingLastPathComponent().deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("modules")
  }
  private func read(_ id: String) throws -> GlowInstrument? {
    let at = folder.appendingPathComponent(id)
    return GlowInstrument(module: try Data(contentsOf: at.appendingPathComponent("module.json")), sounds: try Data(contentsOf: at.appendingPathComponent("sounds.json")))
  }

  func testTheExampleIsRead() throws {
    let m = try XCTUnwrap(try read("atelier.syn.example"))
    XCTAssertEqual(m.id, "atelier.syn.example")
    XCTAssertEqual(m.sounds.map { $0.name }, ["Glass Organ", "Small Bell", "Slow Breath", "Rubber Bass"])
    let ratio = try XCTUnwrap(m.rows.firstIndex { $0.key == "ratio" }), level = try XCTUnwrap(m.rows.firstIndex { $0.key == "level" })
    XCTAssertEqual(m.sounds[1].knobs[ratio], 3.5)
    XCTAssertEqual(m.sounds[1].knobs[level], m.rows[level].def, "what a sound does not say is as the row has it")
    XCTAssertEqual(m.sounds[1].family, "pluck")
    XCTAssertFalse(m.sounds[0].tags.contains("bell"), "what is said of the whole module is not said of each sound: a search would find them all")
    XCTAssertEqual(m.macros.count, 3)
    XCTAssertTrue(m.macros.allSatisfy { $0 < 0 || !m.rows[$0].steps })
    XCTAssertEqual(m.colours.count, 2)
  }

  func testEveryModuleIsRead() throws {
    let all = try FileManager.default.contentsOfDirectory(atPath: folder.path).filter { FileManager.default.fileExists(atPath: folder.appendingPathComponent($0 + "/module.json").path) }
    XCTAssertFalse(all.isEmpty)
    for id in all {
      let text = try String(contentsOf: folder.appendingPathComponent(id + "/module.json"), encoding: .utf8)
      let m = try read(id)
      if text.range(of: "\"kind\"\\s*:\\s*\"sound\"\\s*,\\s*\"family\"", options: .regularExpression) != nil { XCTAssertNotNil(m, id) }
      for s in m?.sounds ?? [] { XCTAssertEqual(s.knobs.count, m?.rows.count, id) }
    }
  }

  /// Every knob stands on a page once at least, and the example's as it says.
  func testThePagesHaveEveryKnob() throws {
    let m = try XCTUnwrap(try read("atelier.syn.example"))
    XCTAssertEqual(m.pages.map { $0.name }, ["Tone"])
    XCTAssertEqual(m.pages[0].controls.map { $0.rows }, [[0], [1], [2], [3], [4], [5]])
    XCTAssertEqual(m.pages[0].controls[2].part, "Shape")
    XCTAssertEqual(m.look?.back, 0x141021)
    let bare = Data(#"{"id":"a.syn.b","kind":"sound","family":"keys","name":"B","about":"","rows":[{"key":"a","index":0,"name":"A","def":0,"min":0,"max":1,"unit":"bool"},{"key":"b","index":1,"name":"B","def":1,"min":0,"max":2,"unit":"enum","choices":["x","y","z"]},{"key":"c","index":2,"name":"C","def":1,"min":0,"max":2,"unit":"norm"}],"ports":[{"key":"n","name":"N","kind":"notes","dir":"in"},{"key":"o","name":"O","kind":"sound","dir":"out"}],"faces":{"panel":[{"name":"P","sections":[{"items":[{"as":"steps","rows":["c","none"]}]}]}]}}"#.utf8)
    let b = try XCTUnwrap(GlowInstrument(module: bare, sounds: Data(#"{"sounds":[{"name":"One"}]}"#.utf8)))
    XCTAssertNil(b.look)
    XCTAssertEqual(b.pages.map { $0.name }, ["P", "More"], "a knob that was left out has a page of its own")
    XCTAssertEqual(b.pages[0].controls, [GlowInstrument.Control(kind: .steps, rows: [2], part: "")])
    XCTAssertEqual(b.pages[1].controls.map { $0.kind }, [.toggle, .choice])
    XCTAssertEqual(b.rows[1].says(2), "z")
    XCTAssertEqual(b.rows[1].value(at: 0.6), 1, "whole numbers only")
  }

  func testItsOwnFaceIsRead() throws {
    let m = try XCTUnwrap(try read("atelier.syn.example")), f = try XCTUnwrap(m.face)
    XCTAssertEqual(f.height, 420)
    XCTAssertEqual(f.items.map { $0.what }, [.curve, .picture, .knob, .knob, .knob, .knob, .picture, .knob, .value, .text, .picture, .knob, .value, .text])
    XCTAssertEqual(f.items[0].count, 64)
    XCTAssertEqual(f.items[1].by, 64)
    XCTAssertEqual(f.items[1].move, "grow")
    XCTAssertEqual(f.items[2].rows, [0])
    XCTAssertEqual(f.items[2].style, "cap", "the look's, where it says none itself")
    XCTAssertEqual(f.items[7].style, "none")
    XCTAssertEqual(f.items[6].rows, [4], "its own drawing follows the knob")
    XCTAssertNil(f.items[6].by)
    XCTAssertEqual(f.items[6].moved(m.rows[4], 0.25), 0.25)
    XCTAssertEqual(f.items[8].align, "center")
    XCTAssertEqual(f.items[0].draw, "line")
    XCTAssertEqual(f.least, 90)
    XCTAssertEqual(m.letters, "round")
    XCTAssertEqual(GlowInstrument.drawing(m.id, f.art ?? ""), "atelier_syn_example_art_face")
  }

  func testAFacesOwnParts() throws {
    let module = #"{"id":"a.syn.b","kind":"sound","family":"keys","name":"B","about":"","rows":[{"key":"b","index":0,"name":"B","def":1,"min":0,"max":2,"unit":"enum","choices":["x","y","z"]}],"ports":[{"key":"n","name":"N","kind":"notes","dir":"in"},{"key":"o","name":"O","kind":"sound","dir":"out"}],"look":{"letters":"wide","face":{"height":300,"items":[{"as":"pad","note":36,"name":"Kick","x":0,"y":0,"w":90,"h":90},{"as":"picture","file":"art/l.svg","row":"b","at":2,"move":"show","to":2,"x":0,"y":0,"w":9,"h":9,"blend":"add"},{"as":"curve","view":[3,8],"draw":"ring","line":2,"glow":true,"x":0,"y":0,"w":9,"h":9},{"as":"value","row":"none","x":0,"y":0,"w":9,"h":9},{"as":"text","text":"T","letters":"mono","x":0,"y":0,"w":9,"h":9},{"as":"knob","row":"b","flip":true,"x":0,"y":200,"w":90,"h":90},{"as":"picture","file":"art/l.svg","row":"b","move":"fade","to":-1,"x":0,"y":0,"w":9,"h":9}]}}}"#
    let m = try XCTUnwrap(GlowInstrument(module: Data(module.utf8), sounds: Data(#"{"sounds":[{"name":"S"}]}"#.utf8))), f = try XCTUnwrap(m.face)
    XCTAssertEqual(f.items.map { $0.what }, [.pad, .picture, .curve, .text, .knob, .picture], "a value of no knob is left out")
    XCTAssertEqual(f.items[0].note, 36)
    XCTAssertEqual(f.items[0].text, "Kick")
    XCTAssertEqual(f.least, 90, "a pad is touched as a knob is")
    XCTAssertEqual([0, 1, 2].map { f.items[1].moved(m.rows[0], $0) }, [0, 0, 1], "a lamp beside one choice")
    XCTAssertTrue(f.items[1].adds)
    XCTAssertEqual(f.items[2].draw, "ring")
    XCTAssertEqual(f.items[2].line, 2)
    XCTAssertTrue(f.items[2].glow)
    XCTAssertEqual(m.letters, "wide")
    XCTAssertEqual(f.items[3].letters, "mono")
    XCTAssertEqual(f.items[0].letters, "wide")
    XCTAssertEqual([0, 0.25, 0.5, 1].map { f.items[1].seen($0) }, [0, 0.5, 1, 1], "whole halfway, and it stays so")
    XCTAssertEqual([0, 0.25, 0.5, 1].map { f.items[5].seen($0) }, [1, 0.5, 0, 0], "gone halfway, and it stays so")
    XCTAssertTrue(f.items[4].flip)
    XCTAssertFalse(f.items[0].flip)
  }

  func testAKnobsTravelAndWords() throws {
    let m = try XCTUnwrap(try read("atelier.syn.example")), attack = m.rows[2]
    for r in m.rows {
      XCTAssertEqual(r.travel(r.min), 0)
      XCTAssertEqual(r.travel(r.max), 1, accuracy: 1e-9)
      for p in [0.0, 0.2, 0.5, 1] { XCTAssertEqual(r.travel(r.value(at: p)), p, accuracy: 1e-9, r.key) }
      XCTAssertEqual(r.value(at: .nan), r.min)
      XCTAssertEqual(r.held(1e9), r.max)
    }
    XCTAssertEqual(attack.says(0.01), "10 ms")
    XCTAssertEqual(attack.says(1.5), "1.5 s")
    XCTAssertEqual(attack.says(0.004), "4 ms")
    XCTAssertEqual(m.rows[1].says(3.5), "3.5")
    XCTAssertEqual(m.rows[4].says(0.5), "50")
    XCTAssertEqual(m.rows[4].says(1), "100")
  }

  /// An effect needs a sound to work on; notes it may do without.
  func testAnEffectIsRead() throws {
    func made(_ kind: String, _ ports: [String]) -> GlowInstrument? {
      let all = ports.map { p in let w = p.split(separator: " "); return "{\"kind\":\"\(w[0])\",\"dir\":\"\(w[1])\"}" }.joined(separator: ",")
      let text = "{\"id\":\"a.eff.b\",\"kind\":\"\(kind)\",\"family\":\"dirt\",\"name\":\"B\",\"about\":\"\",\"rows\":[],\"ports\":[\(all)]}"
      return GlowInstrument(module: Data(text.utf8), sounds: Data("{\"sounds\":[{\"name\":\"One\"}]}".utf8))
    }
    let e = try XCTUnwrap(made("effect", ["sound in", "sound out"]))
    XCTAssertTrue(e.isEffect)
    XCTAssertTrue(try XCTUnwrap(made("effect", ["notes in", "sound in", "sound out"])).isEffect)
    XCTAssertNil(made("effect", ["notes in", "sound out"]))
    XCTAssertNil(made("sound", ["sound in", "sound out"]))
    XCTAssertFalse(try XCTUnwrap(made("sound", ["notes in", "sound out"])).isEffect)
    XCTAssertEqual(GlowInstrument.category(of: "dirt"), GlowInstrument.category(of: "texture"))
  }

  func testWhatIsNoModuleIsNotRead() {
    XCTAssertNil(GlowInstrument(module: Data("{}".utf8), sounds: Data("{}".utf8)))
    XCTAssertNil(GlowInstrument(module: Data(), sounds: Data()))
  }
}
