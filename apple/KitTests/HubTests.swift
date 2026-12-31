// GlowKit's tests – the module hub's value layer: types, instances, a song's book, the generated numbers.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing here touches the engine, loops or a file of a device: HubBook, HubType, HubInstance and the generated
// constants are pure values (GlowHub.swift, GlowHub.gen.swift, app/glow_hub.gen.h).

import XCTest
import Foundation
import GlowKit

final class HubTests: XCTestCase {
  private func fixture(_ name: String) -> URL {
    URL(fileURLWithPath: #filePath).deletingLastPathComponent().appendingPathComponent("fixtures/v0/\(name)")
  }

  private let known: [String: HubType] = [
    "atelier.gen.groove": HubType(id: "atelier.gen.groove", kind: .generator, rows: [
      HubRow(key: "style", index: 0, def: 0, min: 0, max: 4),
      HubRow(key: "swing", index: 1, def: 0, min: 0, max: 1),
      HubRow(key: "vary", index: 2, def: 0.25, min: 0, max: 1)
    ], caps: HubCaps(targets: 0x1F, mpe: 0, needs: HubNeed.transport | HubNeed.key, rows: 3, loadQ8: 128)),
    "atelier.ctl.xy": HubType(id: "atelier.ctl.xy", kind: .control, rows: [
      HubRow(key: "depth", index: 0, def: 1, min: 0, max: 1)
    ], caps: HubCaps(targets: 0x0F, mpe: HubTouch.strike | HubTouch.press)),
    "atelier.eff.punch": HubType(id: "atelier.eff.punch", kind: .effect, rows: [
      HubRow(key: "amount", index: 0, def: 0, min: 0, max: 1)
    ], caps: HubCaps(targets: 0x1F, mpe: HubTouch.press))
  ]

  // MARK: the generated numbers agree with the engine

  func testGeneratedNumbers() {
    XCTAssertEqual(HubPE.select, 3)
    XCTAssertEqual(HubPE.linkLost, 4)
    XCTAssertEqual(HubPE.sustain, 6)
    XCTAssertEqual(HubPE.trackOff, 7)
    XCTAssertEqual(HubPE.fx, 9)
    XCTAssertEqual(HubPE.rec, 10)
    XCTAssertEqual(HubPE.queue, 24)
    XCTAssertEqual(HubPE.keep, 26)
    XCTAssertEqual(HubPE.step, 28)
    XCTAssertEqual(HubPE.stay, 29)
    XCTAssertEqual(HubPE.punch, 30)
    XCTAssertEqual(HubPE.style, 31)
    XCTAssertEqual(HubPE.pluck, 33)
    XCTAssertEqual(HubPE.loops, 34)
    XCTAssertEqual(HubPE.last, 34)
    XCTAssertEqual(HubPE.hub, 224)
    XCTAssertEqual(HubPE.mod, 224)
    XCTAssertEqual(HubPE.modRest, 225)
    XCTAssertEqual(HubPE.write, 226)
    XCTAssertGreaterThan(HubPE.hub, HubPE.last)
    XCTAssertEqual(HubAGM.macro, 0)
    XCTAssertEqual(HubAGM.level, 16)
    XCTAssertEqual(HubAGM.pan, 20)
    XCTAssertEqual(HubAGM.fxX, 32)
    XCTAssertEqual(HubAGM.fxY, 40)
    XCTAssertEqual(HubAGM.fxZ, 48)
    XCTAssertEqual(HubAGM.gvDens, 64)
    XCTAssertEqual(HubAGM.n, 96)
    XCTAssertEqual(HubSnap.voicesStart, 16)
    XCTAssertEqual(HubSnap.voiceStride, 8)
    XCTAssertEqual(HubSnap.fxStride, 2)
    XCTAssertEqual(HubSnap.tail, 52)
    XCTAssertEqual(HubSnap.peaks, 8)
    XCTAssertEqual(HubSnap.loops, 29)
    XCTAssertEqual(HubSnap.demo, 46)
    XCTAssertEqual(HubSnap.slotsTail, 9)
    XCTAssertEqual(HubSnap.hubBase, 145)
    XCTAssertEqual(HubSnap.hubMacro, 0)
    XCTAssertEqual(HubSnap.hubLevel, 12)
    XCTAssertEqual(HubSnap.hubPan, 16)
    XCTAssertEqual(HubSnap.hubFXZ, 20)
    XCTAssertEqual(HubSnap.hubCounter, 27)
    XCTAssertEqual(HubSnap.hubN, 28)
  }

  // MARK: the book decodes, round-trips and resolves

  func testEmptyBookIsToday() throws {
    let empty = try JSONDecoder().decode(HubBook.self, from: Data("{}".utf8))
    XCTAssertTrue(empty.isEmpty)
    XCTAssertEqual(empty, HubBook())
    let r = empty.resolved(known)
    XCTAssertTrue(r.active.isEmpty)
    XCTAssertTrue(r.missing.isEmpty)
    XCTAssertTrue(r.rejected.isEmpty)
    let again = try JSONDecoder().decode(HubBook.self, from: try JSONEncoder().encode(empty))
    XCTAssertEqual(again, empty)
  }

  func testUnknownTypeAndKeyRoundTrip() throws {
    let inst = HubInstance(id: "x.1", type: "future.type", home: 2, target: .seat(2), on: true,
                           params: ["future.knob": 0.75, "style": 2])
    let book = HubBook(instances: [inst])
    let r = book.resolved(known)
    XCTAssertTrue(r.active.isEmpty)
    XCTAssertEqual(r.missing, [inst])
    let data = try JSONEncoder().encode(book)
    let back = try JSONDecoder().decode(HubBook.self, from: data)
    XCTAssertEqual(back, book)
    XCTAssertEqual(back.instances.first?.params["future.knob"], 0.75)
    XCTAssertEqual(back.instances.first?.type, "future.type")
  }

  func testOneCorruptInstanceDoesNotTakeOthers() throws {
    let data = try Data(contentsOf: fixture("hub-damaged.json"))
    let book = try JSONDecoder().decode(HubBook.self, from: data)
    XCTAssertEqual(book.instances.map { $0.id }, ["gen.drums.1", "ctl.xy.1"])
    let r = book.resolved(known)
    XCTAssertEqual(r.active.count, 2)
  }

  func testWhatMakesNoSenseIsLeftOutAlone() throws {
    let json = #"""
    {"instances": [{"id": "a", "type": "t", "target": "seat:4"}, {"id": "b", "type": "t", "on": "yes"},
                   {"id": "c", "type": "t", "params": {"good": 1, "bad": "x"}}],
     "bindings": {"one": "plays:1", "two": "plays:8"}, "stash": {"s": {"k": 2}, "u": 3}}
    """#
    let book = try JSONDecoder().decode(HubBook.self, from: Data(json.utf8))
    XCTAssertEqual(book.instances.map { $0.id }, ["c"], "a bad target or switch does not become everyone and on")
    XCTAssertEqual(book.instances[0].params, ["good": 1])
    XCTAssertEqual(book.bindings, ["one": .plays(seat: 1)])
    XCTAssertEqual(book.stash, ["s": ["k": 2]])
    let far = HubBook(instances: [HubInstance(id: "f", type: "atelier.ctl.xy", target: .seat(4))])
    XCTAssertEqual(far.resolved(known).rejected, ["f"])
  }

  func testFixtureFilesDecode() throws {
    let empty = try JSONDecoder().decode(HubBook.self, from: try Data(contentsOf: fixture("hub-empty.json")))
    XCTAssertEqual(empty, HubBook())
    let two = try JSONDecoder().decode(HubBook.self, from: try Data(contentsOf: fixture("hub-two.json")))
    XCTAssertEqual(two.instances.count, 2)
    XCTAssertEqual(two.bindings["LPMMADEUP0000001"], .drives(instance: "ctl.xy.1"))
    XCTAssertEqual(two.bindings["LKBMADEUP0000001"], .plays(seat: 1))
    XCTAssertEqual(two.stash["0.generator.atelier.gen.groove"]?["style"], 2)
    let again = try JSONDecoder().decode(HubBook.self, from: try JSONEncoder().encode(two))
    XCTAssertEqual(again, two)
  }

  func testParamsFillDefaultsAndClamp() throws {
    let inst = HubInstance(id: "g.1", type: "atelier.gen.groove", home: 0, target: .seat(0), on: true,
                           params: ["swing": 2.0, "style": -3.0, "bogus": 9.0])
    let book = HubBook(instances: [inst])
    let r = book.resolved(known)
    XCTAssertEqual(r.active.count, 1)
    let values = r.active[0].values
    XCTAssertEqual(values["swing"], 1.0)
    XCTAssertEqual(values["style"], 0.0)
    XCTAssertEqual(values["vary"], 0.25)
    XCTAssertNil(values["bogus"])
    XCTAssertEqual(book.instances[0].params["bogus"], 9.0)
  }

  func testOffAndDuplicateAndBadHome() {
    let book = HubBook(instances: [
      HubInstance(id: "a", type: "atelier.ctl.xy", home: 0, on: false),
      HubInstance(id: "a", type: "atelier.ctl.xy", home: 1, on: true),
      HubInstance(id: "b", type: "atelier.ctl.xy", home: 7, on: true),
      HubInstance(id: "c", type: "atelier.ctl.xy", home: 1, on: true)
    ])
    let r = book.resolved(known)
    XCTAssertEqual(r.off.map { $0.id }, ["a"])
    XCTAssertEqual(r.active.map { $0.instance.id }, ["c"])
    XCTAssertEqual(r.rejected, ["a", "b"])
  }

  func testTargetsAndBindingsRoundTrip() throws {
    let book = HubBook(
      instances: [HubInstance(id: "e", type: "atelier.eff.punch", home: 3, target: .seat(3)),
                  HubInstance(id: "c", type: "atelier.ctl.xy", target: .everyone)],
      bindings: ["serialA": .plays(seat: 0), "serialB": .drives(instance: "c")]
    )
    let back = try JSONDecoder().decode(HubBook.self, from: try JSONEncoder().encode(book))
    XCTAssertEqual(back, book)
    XCTAssertEqual(back.instances[0].target, .seat(3))
    XCTAssertEqual(back.instances[1].target, .everyone)
    XCTAssertEqual(back.bindings["serialA"], .plays(seat: 0))
    XCTAssertEqual(back.bindings["serialB"], .drives(instance: "c"))
  }

  func testSwapStashesParams() {
    let a = HubType(id: "t.a", kind: .generator, rows: [HubRow(key: "style", index: 0, def: 0, min: 0, max: 4)])
    let b = HubType(id: "t.b", kind: .generator, rows: [HubRow(key: "style", index: 0, def: 1, min: 0, max: 4)])
    let known2 = ["t.a": a, "t.b": b]
    var book = HubBook(instances: [HubInstance(id: "g", type: "t.a", home: 1, target: .seat(1), params: ["style": 3])])
    XCTAssertTrue(book.swap(seat: 1, kind: .generator, to: "t.b", known: known2))
    XCTAssertEqual(book.instances[0].type, "t.b")
    XCTAssertTrue(book.instances[0].params.isEmpty)
    XCTAssertEqual(book.stash["1.generator.t.a"]?["style"], 3)
    XCTAssertTrue(book.swap(seat: 1, kind: .generator, to: "t.a", known: known2))
    XCTAssertEqual(book.instances[0].type, "t.a")
    XCTAssertEqual(book.instances[0].params["style"], 3)
    XCTAssertFalse(book.swap(seat: 2, kind: .generator, to: "t.b", known: known2))
    book.instances[0].params = [:]
    XCTAssertTrue(book.swap(seat: 1, kind: .generator, to: "t.b", known: known2))
    XCTAssertTrue(book.swap(seat: 1, kind: .generator, to: "t.a", known: known2))
    XCTAssertTrue(book.instances[0].params.isEmpty, "what was cleared stays cleared")
    XCTAssertFalse(book.swap(seat: 1, kind: .generator, to: "t.nowhere", known: known2))
  }
}
