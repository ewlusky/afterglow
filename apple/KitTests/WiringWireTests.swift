// ATELIER's tests – the wiring table's shapes in line (Atelier/WiringWire.swift, WiringShapes.swift), held against the
// table's draft. The draft is a page outside this repository. Its own file of wireframes lies in
// parked/wiring-table/draft (wire.js), apple/tools/table/gold.mjs has it draw every shape in a few lives and places, and
// wire.expect beside that is what it drew. Here the Swift draws the same and must come to the same numbers: a shape is
// changed in the draft first, then here.
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).

import Foundation
import XCTest
@testable import Atelier

/// What both tests of the table's draft need: the lives and places of apple/tools/table/gold.mjs (change them in both),
/// the weight of a number in a sum, and where what the draft drew is written.
enum TableDraft {
  static let bands: [Double] = (0..<24).map { i in
    let v: Double = (0.5 + 0.5 * sin(Double(i) * 1.7 + 0.3)) * 1000
    return (v + 0.5).rounded(.down) / 1000
  }
  static func life(_ name: String) -> WireLife? {
    var a = WireLife()
    switch name {
    case "rest": break
    case "idle": (a.t, a.l) = (3.21, 0.008)
    case "live":
      (a.t, a.l, a.on, a.h, a.n, a.p) = (1.234, 0.6, true, 0.7, 5, 0.4)
      a.f = [WireLife.Finger(x: 0.3, y: -0.2, z: 0.8), WireLife.Finger(x: -0.6, y: 0.5, z: 0.3)]
      a.keys = [0: 1, 4: 1, 7: 0, 13: 1]
      a.str = [0, 0.5, 1, 0, 0.2, 0]
      a.b = bands
    case "late":
      (a.t, a.l, a.on, a.h, a.n, a.p) = (6.4, 0.14, true, 0.06, 67, -0.8)
      a.f = [WireLife.Finger(x: 0, y: 0, z: 1)]
      a.keys = [23: 1]
      a.str = [1, 0, 0, 0, 0, 0.3]
      a.b = bands.map { 1 - $0 }
    case "early":
      (a.t, a.l, a.on, a.h, a.n, a.p) = (0.3, 0.35, true, 0.3, 2, 0.15)
      a.f = [WireLife.Finger(x: -0.4, y: 0.3, z: 0.1)]
      a.keys = [10: 0.5]
      a.str = [0, 0, 0.6, 0, 0, 0]
      a.b = bands
    case "lull": (a.t, a.l, a.on) = (2.7, 0.2, true)
    default: return nil
    }
    return a
  }
  static func wire(_ place: String) -> Wire? {
    switch place {
    case "plain": return Wire(x: 100, y: 200, s: 1)
    case "turned": return Wire(x: 333.5, y: 120.25, s: 0.77, yaw: -0.35, lx: 0.1, ly: -0.05, lift: 4)
    case "other": return Wire(x: 212, y: 90.5, s: 1.31, yaw: 0.6, lx: -0.07, ly: 0.04)
    // (for the painter alone: a thing far away and a thing close by)
    case "small": return Wire(x: 60, y: 40, s: 0.4, yaw: 0.2)
    case "big": return Wire(x: 200, y: 150, s: 1.9, yaw: -0.5, lx: 0.05, ly: 0.02, lift: 2)
    default: return nil
    }
  }
  /// The weight of the i-th number of a row, from 1: between 1 and 2, and no two alike.
  static func weight(_ i: Int) -> Double {
    1 + Double(UInt32(truncatingIfNeeded: i) &* 0x9E37_79B1) / 4_294_967_296
  }
  /// The lines of a file that gold.mjs wrote, without its first words.
  static func lines(of name: String) throws -> [Substring] {
    let apple = URL(fileURLWithPath: #filePath).deletingLastPathComponent().deletingLastPathComponent()
    let text = try String(contentsOf: apple.appendingPathComponent("tools/table/" + name), encoding: .utf8)
    return text.split(separator: "\n").filter { !$0.hasPrefix("#") }
  }
  struct Unread: Error {
    var line: String
  }
}

final class WiringWireTests: XCTestCase {
  private typealias V = Wire.V

  // MARK: what the draft drew

  /// A part as wire.expect says it: gold.mjs says how a line reads.
  private struct Said {
    var near: Double, w: Double, face: Double
    var faces: Int, lines: Int
    var sum: Double
  }
  private struct Drawing {
    var shape: String, life: String, place: String
    var grip: [Double]
    var count: Int
    var parts: [Said] = []
  }
  private static func drawings() throws -> [Drawing] {
    var all: [Drawing] = []
    for line in try TableDraft.lines(of: "wire.expect") {
      let words = line.split(separator: " ").map(String.init)
      if line.hasPrefix(" ") {
        let n = words.compactMap(Double.init)
        guard n.count == 6, !all.isEmpty else { throw TableDraft.Unread(line: String(line)) }
        all[all.count - 1].parts.append(Said(near: n[0], w: n[1], face: n[2], faces: Int(n[3]), lines: Int(n[4]), sum: n[5]))
      } else {
        let n = words.dropFirst(3).compactMap(Double.init)
        guard words.count == 7, n.count == 4 else { throw TableDraft.Unread(line: String(line)) }
        all.append(Drawing(shape: words[0], life: words[1], place: words[2], grip: Array(n[0..<3]), count: Int(n[3])))
      }
    }
    return all
  }

  private static func sum(_ part: Wire.Part) -> Double {
    var i = 0, sum = 0.0
    func add(_ v: Double) {
      i += 1
      sum += v * TableDraft.weight(i)
    }
    for face in part.fill {
      add(Double(face.count))
      for corner in face {
        add(corner.x)
        add(corner.y)
      }
    }
    for l in part.lines {
      add(l.x0)
      add(l.y0)
      add(l.x1)
      add(l.y1)
      add(l.a)
    }
    return sum
  }
  private static func far(_ a: Double, _ b: Double, by: Double = 2e-6) -> Bool { !(abs(a - b) <= by) }
  /// Parts that are as near as each other to a billionth, by their sums: which of them is painted first is the luck of a
  /// last digit (gold.mjs, `settled`).
  private static func settled(_ parts: [Wire.Part]) -> [Wire.Part] {
    var out: [Wire.Part] = [], from = 0
    while from < parts.count {
      var to = from + 1
      while to < parts.count && parts[to].near - parts[to - 1].near < 1e-9 { to += 1 }
      out += parts[from..<to].map { (part: $0, sum: sum($0)) }.sorted { $0.sum < $1.sum }.map { $0.part }
      from = to
    }
    return out
  }

  /// What the kit can do that no shape asks of it yet, asked of it directly as gold.mjs asks the draft's (its KIT).
  private static func kit(_ name: String, _ wire: inout Wire) -> Bool {
    let rings: [(Double, Double)] = [(5, 0), (9, 12), (4, 20)]
    switch name {
    case "lathe-lying": wire.lathe(rings, sides: 7, at: V(3, -4, 6), turn: 0.4, how: .lies, a: 0.8, w: 1.1, near: 2)
    case "lathe-facing": wire.lathe(rings, sides: 7, at: V(3, -4, 6), turn: 0.4, how: .faces, a: 0.8, w: 1.1, near: 2)
    default: return false
    }
    return true
  }

  /// What is not as the draft drew it, in words; nil: nothing.
  private static func wrong(_ d: Drawing) -> String? {
    guard var wire = TableDraft.wire(d.place) else { return "stands in a place that is not known here" }
    var at = V(0, 0, 0)
    if d.life == "kit" {
      guard kit(d.shape, &wire) else { return "is not asked of the kit here" }
    } else {
      guard let shape = WireShape(rawValue: d.shape), let life = TableDraft.life(d.life) else { return "is not known here" }
      shape.draw(&wire, life)
      at = shape.grip
    }
    let grip = wire.at(at), parts = settled(wire.parts)
    if far(grip.x, d.grip[0]) || far(grip.y, d.grip[1]) || far(grip.near, d.grip[2]) {
      return "its grip is at \(grip.x), \(grip.y), \(grip.near), the draft's at \(d.grip)"
    }
    guard parts.count == d.count, d.parts.count == d.count else { return "has \(parts.count) parts, the draft's \(d.count) (\(d.parts.count) of them written)" }
    for (i, part) in parts.enumerated() {
      let said = d.parts[i]
      let here = "part \(i) of \(d.count) (\(said.lines) lines, \(said.faces) faces)"
      if far(part.near, said.near) { return "\(here) is \(part.near) near, the draft's \(said.near)" }
      if far(part.w, said.w) { return "\(here) has lines \(part.w) wide, the draft's \(said.w)" }
      if far(part.face, said.face) { return "\(here) has faces lit \(part.face), the draft's \(said.face)" }
      if part.fill.count != said.faces || part.lines.count != said.lines { return "\(here) has \(part.lines.count) lines and \(part.fill.count) faces" }
      if far(sum(part), said.sum, by: 1e-5) { return "\(here) has other numbers: their sum is \(sum(part)), the draft's \(said.sum)" }
    }
    return nil
  }

  // MARK: the shapes

  func testEveryShapeDrawsWhatTheDraftDraws() throws {
    let all = try WiringWireTests.drawings()
    XCTAssertEqual(all.filter { $0.life != "kit" }.count, WireShape.allCases.count * 9, "nine drawings of each shape")
    XCTAssertEqual(all.filter { $0.life == "kit" }.map { $0.shape }, ["lathe-lying", "lathe-facing"])
    var bad = 0
    for d in all {
      guard let what = WiringWireTests.wrong(d) else { continue }
      bad += 1
      // (a kit that is wrong is wrong in every drawing: the first few say it)
      if bad <= 12 { XCTFail("\(d.shape), \(d.life), \(d.place): \(what)") }
    }
    XCTAssertEqual(bad, 0, "drawings that are not the draft's, of \(all.count)")
  }

  func testEveryShapeOfTheDraftIsHereAndNoOther() throws {
    var drawn: [String] = []
    for d in try WiringWireTests.drawings() where d.life != "kit" && drawn.last != d.shape { drawn.append(d.shape) }
    XCTAssertEqual(drawn, WireShape.allCases.map { $0.rawValue })
  }

  func testNoShapeDrawsANumberThatIsNone() {
    for shape in WireShape.allCases {
      for name in ["rest", "idle", "live", "late", "early", "lull"] {
        guard let life = TableDraft.life(name), var wire = TableDraft.wire("turned") else { return XCTFail("no such life or place") }
        shape.draw(&wire, life)
        XCTAssertFalse(wire.parts.isEmpty, "\(shape), \(name)")
        for part in wire.parts {
          let numbers: [Double] = [part.near, part.w, part.face] + part.fill.flatMap { $0.flatMap { [$0.x, $0.y] } } + part.lines.flatMap { [$0.x0, $0.y0, $0.x1, $0.y1, $0.a] }
          XCTAssertTrue(numbers.allSatisfy { $0.isFinite }, "\(shape), \(name)")
          XCTAssertTrue(part.lines.allSatisfy { $0.a >= 0 }, "\(shape), \(name): a line darker than dark")
        }
      }
    }
  }

  func testALifeThatNothingWasSaidOfIsAtRest() {
    let a = WireLife()
    XCTAssertEqual([a.t, a.l, a.h, a.p], [0, 0, 0, 0])
    XCTAssertEqual(a.n, 0)
    XCTAssertFalse(a.on)
    XCTAssertTrue(a.f.isEmpty && a.keys.isEmpty && a.str.isEmpty)
    XCTAssertNil(a.b)
  }

  // MARK: the kit

  // "the eye looks down at the table at 43 degrees: what lies flat is .68 as tall, what stands is .73"
  func testTheEyeLooksDownAtTheTable() {
    let wire = Wire(x: 100, y: 200, s: 2)
    XCTAssertEqual(wire.at(V(10, 0, 0)), Wire.Seen(x: 120, y: 200, near: 0))
    XCTAssertEqual(wire.at(V(0, 10, 0)).x, 100)
    XCTAssertEqual(wire.at(V(0, 10, 0)).y, 200 - 2 * 6.8, accuracy: 1e-12)
    XCTAssertEqual(wire.at(V(0, 0, 10)).y, 200 - 2 * 7.33, accuracy: 1e-12)
    // what is farther away is less near, what is higher is nearer
    XCTAssertLessThan(wire.at(V(0, 10, 0)).near, 0)
    XCTAssertGreaterThan(wire.at(V(0, 0, 10)).near, 0)
  }

  // "A part hides what stands behind it, its own far edges show faintly, like on an old vector screen."
  func testABoxShowsTheSidesThatFaceTheEyeAndItsFarEdgesFaintly() {
    var wire = Wire(x: 0, y: 0, s: 1)
    wire.box(-10, -10, 0, 20, 20, 20)
    let straight = wire.parts[0]
    XCTAssertEqual(straight.fill.count, 2, "from straight ahead: the front and the top")
    XCTAssertEqual(straight.lines.count, 12)
    XCTAssertEqual(straight.lines.filter { $0.a == 1 }.count, 7)
    XCTAssertEqual(straight.lines.filter { $0.a == 0.13 }.count, 5)

    var turned = Wire(x: 0, y: 0, s: 1, yaw: -0.35)
    turned.box(-10, -10, 0, 20, 20, 20, bright: 0.5)
    XCTAssertEqual(turned.parts[0].fill.count, 3, "turned: a side as well")
    XCTAssertEqual(turned.parts[0].lines.filter { $0.a == 0.5 }.count, 9)
    XCTAssertEqual(turned.parts[0].lines.filter { $0.a == 0.5 * 0.13 }.count, 3, "the three edges that meet at the far corner below")

    var other = Wire(x: 0, y: 0, s: 1, yaw: 0.35)
    other.box(-10, -10, 0, 20, 20, 20)
    XCTAssertEqual(other.parts[0].fill.count, 3, "turned the other way: the other side")
    XCTAssertNotEqual(other.parts[0].fill.map { $0.map { $0.near } }, turned.parts[0].fill.map { $0.map { $0.near } })
  }

  func testPartsArePaintedFarthestFirstAndStayInTheirOrderWhereTheyAreAsNear() {
    var wire = Wire(x: 0, y: 0, s: 1)
    wire.box(-5, -40, 0, 10, 10, 10, w: 1)      // near the eye
    wire.box(-5, 30, 0, 10, 10, 10, w: 2)       // far away
    wire.line([V(0, 0, 0), V(1, 0, 0)], w: 3)
    wire.line([V(0, 0, 0), V(1, 0, 0)], w: 4)   // as near as the one before
    wire.line([V(0, 0, 0), V(1, 0, 0)], w: 5, near: 100)
    XCTAssertEqual(wire.parts.map { $0.w }, [2, 3, 4, 1, 5])
    XCTAssertEqual(wire.parts.map { $0.near }, wire.parts.map { $0.near }.sorted())
  }

  func testALineIsOpenOrShutAndHidesOnlyAsASheet() {
    var wire = Wire(x: 0, y: 0, s: 1)
    let three: [V] = [V(0, 0, 0), V(10, 0, 0), V(10, 0, 10)]
    wire.line(three, near: 100)
    wire.line(three, near: 200, shut: true)
    wire.line(three, near: 300, sheet: true)
    wire.line([V(0, 0, 0)], near: 400)
    let parts = wire.parts
    XCTAssertEqual(parts.map { $0.lines.count }, [2, 3, 2, 0], "a line of one place draws nothing, and stops nothing")
    XCTAssertEqual(parts.map { $0.fill.count }, [0, 0, 1, 0])
    // shut: from its last place back to its first
    let back = parts[1].lines[0]
    XCTAssertEqual([back.x0, back.y0, back.x1, back.y1, back.a], [10, -7.33, 0, 0, 1])
  }

  func testALineIsBrighterWhereItIsRaised() {
    var wire = Wire(x: 0, y: 0, s: 1)
    wire.warm([V(0, 0, 0), V(1, 0, 0), V(2, 0, 0), V(3, 0, 0)], [0, 0, 0.5, 0.2], 0.3, near: 7)
    XCTAssertEqual(wire.parts[0].lines.map { $0.a }, [0.3, 0.3 + 0.75, 0.3 + 0.75])
    XCTAssertEqual(wire.parts[0].near, 7)
    var none = Wire(x: 0, y: 0, s: 1)
    none.warm([], [], 0.3, near: 7)
    XCTAssertEqual(none.parts[0].lines.count, 0)
  }
}
