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

  func testAFaceTheModuleDrawsIsRead() throws {
    let m = try XCTUnwrap(try read("atelier.eff.example")), f = try XCTUnwrap(m.face), d = try XCTUnwrap(f.draws)
    XCTAssertEqual(f.height, 430)
    XCTAssertEqual(d.pictures, ["art/reel.svg"])
    XCTAssertEqual(d.words, ["Time", "Again", "Tone", "Mix", "Tape"])
    XCTAssertTrue(f.items.isEmpty, "nothing is listed: the module lists it, every frame")
    XCTAssertEqual(f.least, 0)
    XCTAssertNil(try XCTUnwrap(try read("atelier.syn.example")).face?.draws, "a face of items is not drawn by its module")
    XCTAssertEqual(GlowInstrument.drawing(m.id, d.pictures[0]), "atelier_eff_example_art_reel")
  }

  /// The sums of painting a module's list (GlowDrawn): modules/kit/list.js and list.h have the same, and the three must agree.
  /// A value as the app writes it and as the kit's page does (modules/kit/list.js, `says`): the same table is in
  /// modules/kit/test_page.mjs. A value halfway between two goes to the even one.
  func testAValueIsWrittenAsThePageWritesIt() {
    let table: [(String, Double, String)] = [("ms", 4.25, "4.2 ms"), ("ms", 1500, "1.5 s"), ("hz", 7.5, "7.5 Hz"), ("db", 3, "+3 dB"), ("pan", -0.5, "L 50"), ("gain", 0, "off"), ("semis", -7, "-7"),
      ("db", 0.25, "+0.2 dB"), ("db", -0.75, "-0.8 dB"), ("percent", 12.5, "12 %"), ("", 0.125, "0.12"), ("ms", 0.5, "0.5 ms"), ("ms", 2.5, "2.5 ms"), ("norm", 0.125, "12"), ("norm", 0.005, "0"),
      ("hz", 1125, "1.12 kHz"), ("s", 1.125, "1.12 s"), ("gain", 0.5, "-6 dB"), ("deg", 90, "90°"), ("count", 3, "3"), ("pan", 0, "mid")]
    for (unit, v, want) in table { XCTAssertEqual(GlowInstrument.Row.written(v, unit: unit), want, "\(v) \(unit)") }
    // (the units of a number on a drawn face, agm.h AGM_AS_..., are the names a row of module.json has for them)
    XCTAssertEqual(GlowDrawn.units, ["", "s", "ms", "hz", "db", "semis", "percent", "deg", "count", "norm", "pan", "gain"])
  }

  func testTheSumsOfADrawnFace() {
    let c = GlowDrawn.parts(0xff8f5c80)
    XCTAssertEqual(c.r, 1); XCTAssertEqual(c.g, 143.0 / 255); XCTAssertEqual(c.b, 92.0 / 255); XCTAssertEqual(c.a, 128.0 / 255)
    // three corners, open: two pieces, and the ends count twice
    let open = GlowDrawn.smooth([(0, 0), (60, 60), (120, 0)], closed: false)
    XCTAssertEqual(open.count, 2)
    XCTAssertEqual(open[0].c1.x, 10); XCTAssertEqual(open[0].c1.y, 10)
    XCTAssertEqual(open[0].c2.x, 40); XCTAssertEqual(open[0].c2.y, 60)
    XCTAssertEqual(open[0].to.x, 60)
    XCTAssertEqual(open[1].c1.x, 80); XCTAssertEqual(open[1].c1.y, 60)
    XCTAssertEqual(open[1].c2.x, 110); XCTAssertEqual(open[1].c2.y, 10)
    // closed: a piece more, back to the first, and the corners go round
    let closed = GlowDrawn.smooth([(0, 0), (60, 60), (120, 0)], closed: true)
    XCTAssertEqual(closed.count, 3)
    XCTAssertEqual(closed[0].c1.x, -10); XCTAssertEqual(closed[0].c1.y, 10)
    XCTAssertEqual(closed[2].to.x, 0); XCTAssertEqual(closed[2].to.y, 0)
    XCTAssertTrue(GlowDrawn.smooth([(1, 1)], closed: false).isEmpty)
    // a quarter turn clockwise: what lay to the right now lies below (as modules/kit/test_list.c has it for a handle)
    let q = GlowDrawn.sheet(x: 500, y: 300, turn: 90, lean: 0, w: 1, h: 1)
    XCTAssertEqual(q.a * 10 + q.c * -40 + q.tx, 540, accuracy: 1e-9)
    XCTAssertEqual(q.b * 10 + q.d * -40 + q.ty, 310, accuracy: 1e-9)
    let grown = GlowDrawn.sheet(x: 0, y: 0, turn: 0, lean: 0, w: 2, h: 3)
    XCTAssertEqual(grown.a, 2); XCTAssertEqual(grown.d, 3); XCTAssertEqual(grown.b, 0); XCTAssertEqual(grown.c, 0, accuracy: 1e-12)
    // leant by 45 degrees: what lies higher goes to the right
    let leant = GlowDrawn.sheet(x: 0, y: 0, turn: 0, lean: 45, w: 1, h: 1)
    XCTAssertEqual(leant.a * 0 + leant.c * -10, 10, accuracy: 1e-9)
    XCTAssertEqual(GlowDrawn.fit(wide: 200, box: 100), 0.5)
    XCTAssertEqual(GlowDrawn.fit(wide: 80, box: 100), 1)
    XCTAssertEqual(GlowDrawn.fit(wide: 80, box: 0), 1)
    // the second of four frames side by side fills the box: the whole sheet is four boxes wide and begins one box to the left
    let w = GlowDrawn.whole(part: (0.25, 0, 0.5, 1), box: (100, 50, 80, 60))
    XCTAssertEqual(w.x, 20); XCTAssertEqual(w.y, 50); XCTAssertEqual(w.w, 320); XCTAssertEqual(w.h, 60)
    XCTAssertEqual(GlowDrawn.What(rawValue: 8), .value)
    XCTAssertNil(GlowDrawn.What(rawValue: 9), "a handle is not painted")
    XCTAssertTrue(GlowDrawn.Flags(rawValue: 2 | 64).contains(.right))
    XCTAssertEqual(GlowDrawn.What(rawValue: 11), .oval); XCTAssertEqual(GlowDrawn.What(rawValue: 12), .number)
    XCTAssertTrue(GlowDrawn.Flags(rawValue: 512 | 1024).isSuperset(of: [.pairs, .edge]))
  }

  /// An oval and its parts as cubics: each piece a quarter turn at the most, every end on the oval, and the curve between never
  /// further from it than three parts in ten thousand (what four cubics can do for a circle).
  func testAnOvalIsMadeOfCubicsThatLieOnIt() {
    func off(_ p: GlowDrawn.Point, _ rx: Double, _ ry: Double, _ cx: Double, _ cy: Double) -> Double { abs(hypot((p.x - cx) / rx, (p.y - cy) / ry) - 1) }
    func along(_ a: GlowDrawn.Point, _ q: (c1: GlowDrawn.Point, c2: GlowDrawn.Point, to: GlowDrawn.Point), _ t: Double) -> GlowDrawn.Point {
      let u = 1 - t
      return (u * u * u * a.x + 3 * u * u * t * q.c1.x + 3 * u * t * t * q.c2.x + t * t * t * q.to.x, u * u * u * a.y + 3 * u * u * t * q.c1.y + 3 * u * t * t * q.c2.y + t * t * t * q.to.y)
    }
    for (from, to, pieces) in [(0.0, 360.0, 4), (270, 360, 1), (30, 40, 1), (0, 91, 2), (350, 700, 4), (45, 225, 2)] {
      let a = GlowDrawn.arc(cx: 100, cy: 50, rx: 40, ry: 10, from: from, to: to)
      XCTAssertEqual(a.pieces.count, pieces, "\(from) to \(to)")
      XCTAssertEqual(a.start.x, 100 + 40 * cos(from * .pi / 180), accuracy: 1e-9)
      XCTAssertEqual(a.start.y, 50 + 10 * sin(from * .pi / 180), accuracy: 1e-9)
      var at = a.start
      for q in a.pieces {
        for t in stride(from: 0.0, through: 1.0, by: 0.125) { XCTAssertLessThan(off(along(at, q, t), 40, 10, 100, 50), 3e-4, "\(from) to \(to) at \(t)") }
        at = q.to
      }
      XCTAssertEqual(at.x, 100 + 40 * cos(to * .pi / 180), accuracy: 1e-9)
      XCTAssertEqual(at.y, 50 + 10 * sin(to * .pi / 180), accuracy: 1e-9)
    }
    // clockwise on a screen, where y goes down: a quarter from the right ends at the bottom
    let q = GlowDrawn.arc(cx: 0, cy: 0, rx: 1, ry: 1, from: 0, to: 90)
    XCTAssertEqual(q.pieces[0].to.y, 1, accuracy: 1e-12)
    XCTAssertEqual(q.pieces[0].c1.x, 1, accuracy: 1e-12); XCTAssertEqual(q.pieces[0].c1.y, 0.5522847498, accuracy: 1e-9)
    // an edge round letters: eight places round theirs, a fourteenth of their size away
    let e = GlowDrawn.edge(size: 28)
    XCTAssertEqual(e.count, 8)
    for p in e { XCTAssertEqual(hypot(p.x, p.y), 2, accuracy: 1e-12) }
    XCTAssertEqual(e[0].x, 2, accuracy: 1e-12); XCTAssertEqual(e[2].y, 2, accuracy: 1e-12)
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
