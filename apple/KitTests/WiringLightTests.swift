// ATELIER's tests – the wiring table's light (Atelier/WiringLight.swift), held against the table's draft as its shapes are
// (WiringWireTests.swift). The draft's own light and the loop in which its table paints a thing lie in
// parked/wiring-table/draft/; apple/tools/table/gold.mjs makes a row of lines, dots, ribbon pieces, faces, pools and painted
// things through them, and light.expect is what came out. Here the Swift makes the same calls and must come to the same
// corners: the light is changed in the draft first, then here.
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).

import Foundation
import XCTest
@testable import Atelier

final class WiringLightTests: XCTestCase {
  // MARK: what the draft made

  /// A call as light.expect has it (gold.mjs says how it reads), and what the draft made of it: its corners and
  /// triangles, or for a painted thing and for the card how many there are and three sums over them.
  private struct Call {
    var words: String
    var name: String
    var names: [String] = []
    var n: [Double]
    var corners: [(numbers: [Double], colour: UInt32)] = []
    var triangles: [UInt32] = []
    var summed: (corners: Int, triangles: Int, sums: [Double])?
  }
  private struct Said {
    var ground: [Double] = []
    var ink: [Double] = []
    var room = 0
    var shader = ""
    var calls: [Call] = []
  }
  private static func said() throws -> Said {
    var said = Said()
    for line in try TableDraft.lines(of: "light.expect") {
      let words = line.split(separator: " ").map(String.init)
      let numbers = words.dropFirst().compactMap(Double.init)
      if line.hasPrefix(" c ") {
        guard words.count == 10, let colour = UInt32(words[9], radix: 16), !said.calls.isEmpty else { throw TableDraft.Unread(line: String(line)) }
        let eight = words[1..<9].compactMap(Double.init)
        guard eight.count == 8 else { throw TableDraft.Unread(line: String(line)) }
        said.calls[said.calls.count - 1].corners.append((eight, colour))
      } else if line.hasPrefix(" t ") {
        let corners = words.dropFirst().compactMap { UInt32($0) }
        guard corners.count == words.count - 1, corners.count % 3 == 0, !said.calls.isEmpty else { throw TableDraft.Unread(line: String(line)) }
        said.calls[said.calls.count - 1].triangles = corners
      } else if line.hasPrefix(" n ") {
        guard numbers.count == 5, !said.calls.isEmpty else { throw TableDraft.Unread(line: String(line)) }
        said.calls[said.calls.count - 1].summed = (Int(numbers[0]), Int(numbers[1]), Array(numbers[2...]))
      } else if words[0] == "ground" {
        said.ground = numbers
      } else if words[0] == "ink" {
        said.ink = numbers
      } else if words[0] == "room", numbers.count == 1 {
        said.room = Int(numbers[0])
      } else if words[0] == "shader", words.count == 2 {
        said.shader = words[1]
      } else if words[0] == "paint", words.count == 10 {
        said.calls.append(Call(words: String(line), name: words[0], names: Array(words[1...3]), n: words[4...].compactMap(Double.init)))
      } else {
        guard numbers.count == words.count - 1 else { throw TableDraft.Unread(line: String(line)) }
        said.calls.append(Call(words: String(line), name: words[0], n: numbers))
      }
    }
    return said
  }

  /// Makes a call as gold.mjs makes it. False: no such call.
  private static func make(_ call: Call, in light: inout TableLight) -> Bool {
    let v = call.n
    func colour(_ i: Int) -> RGB { RGB(r: v[i], g: v[i + 1], b: v[i + 2]) }
    switch (call.name, v.count) {
    case ("line", 7): light.line(v[0], v[1], v[2], v[3], colour(4))
    case ("line", 8): light.line(v[0], v[1], v[2], v[3], colour(4), a: v[7])
    case ("line", 10): light.line(v[0], v[1], v[2], v[3], colour(4), a: v[7], w: v[8], glow: v[9])
    case ("line", 11): light.line(v[0], v[1], v[2], v[3], colour(4), a: v[7], w: v[8], glow: v[9], a2: v[10])
    case ("dot", 6): light.dot(v[0], v[1], v[2], colour(3))
    case ("dot", 8): light.dot(v[0], v[1], v[2], colour(3), a: v[6], core: v[7])
    case ("piece", 14): light.piece(v[0], v[1], n: (v[2], v[3]), v[4], v[5], m: (v[6], v[7]), colour(8), a: v[11], w: v[12], glow: v[13])
    case ("pool", 8): light.pool(v[0], v[1], v[2], v[3], colour(4), v[7])
    case ("card", 2):
      // (a frame of its own)
      light.clear()
      WiringCard.draw(into: &light, w: v[0], h: v[1])
    case ("paint", 6):
      guard let shape = WireShape(rawValue: call.names[0]), let life = TableDraft.life(call.names[1]), var wire = TableDraft.wire(call.names[2]) else { return false }
      shape.draw(&wire, life)
      light.paint(wire, colour(0), strength: v[3], glow: v[4], dim: v[5])
    case ("face", _):
      let n = Int(v[0]), after = 1 + 2 * n
      let points: [(Double, Double)] = (0..<n).map { (v[1 + 2 * $0], v[2 + 2 * $0]) }
      switch v.count - after {
      case 3: light.face(points, colour(after))
      case 4: light.face(points, colour(after), a: v[after + 3])
      case 5: light.face(points, colour(after), a: v[after + 3], over: v[after + 4])
      default: return false
      }
    case ("shade", _):
      let n = Int(v[0])
      guard v.count == 1 + 6 * n || v.count == 2 + 6 * n else { return false }
      let corners: [TableLight.Corner] = (0..<n).map { (x: v[1 + 6 * $0], y: v[2 + 6 * $0], c: colour(3 + 6 * $0), a: v[6 + 6 * $0]) }
      if v.count == 2 + 6 * n { light.face(corners, over: v[1 + 6 * n]) } else { light.face(corners) }
    default: return false
    }
    return true
  }

  // MARK: the light

  /// The three sums that gold.mjs writes of a painted thing and of the card (its `summed` says what they are), over the
  /// corners from `first` on and the triangles from `from` on.
  private static func sums(of light: TableLight, first: Int, from: Int, card: Bool) -> [Double] {
    var one = 0.0, two = 0.0, three = 0.0, at = 0
    var mixed: [Double] = []
    for i in first..<light.count {
      let words = light.corners[i * TableLight.words..<(i + 1) * TableLight.words]
      let k: UInt32 = words.last ?? 0
      var twelve: [Double] = words.dropLast().map { Double(Float(bitPattern: $0)) }
      twelve += [Double(k & 255) / 255, Double(k >> 8 & 255) / 255, Double(k >> 16 & 255) / 255, Double(k >> 24) / 255]
      var b = 0.0
      for (j, v) in twelve.enumerated() {
        at += 1
        one += v * TableDraft.weight(card ? j + 1 : at)
        b += v * TableDraft.weight(j + 21)
      }
      mixed.append(b)
      two += b * b
    }
    let triangles = Array(light.triangles[from...])
    var j = 0
    for t in stride(from: 0, to: triangles.count - 2, by: 3) {
      if card {
        let b: Double = mixed[Int(triangles[t]) - first] + mixed[Int(triangles[t + 1]) - first] + mixed[Int(triangles[t + 2]) - first]
        three += b * b
      } else {
        for q in 0..<3 {
          j += 1
          three += Double(Int(triangles[t + q]) - first) * TableDraft.weight(j)
        }
      }
    }
    return [one, two, three]
  }

  func testEveryCallMakesTheCornersTheDraftMakes() throws {
    let said = try WiringLightTests.said()
    XCTAssertGreaterThan(said.calls.count, 30)
    XCTAssertEqual(said.calls.filter { $0.name == "card" }.count, 3)
    var light = TableLight()
    for call in said.calls {
      // (a card is a frame of its own: it begins an empty one)
      let corners = call.name == "card" ? 0 : light.count, triangles = call.name == "card" ? 0 : light.triangles.count
      guard WiringLightTests.make(call, in: &light) else {
        XCTFail("\(call.words): no such call here")
        continue
      }
      if let summed = call.summed {
        XCTAssertEqual(light.count - corners, summed.corners, "\(call.words): corners")
        XCTAssertEqual(light.triangles.count - triangles, summed.triangles * 3, "\(call.words): triangles")
        XCTAssertLessThanOrEqual(light.count, light.room - 8, "\(call.words): more than a frame has room for")
        guard light.count - corners == summed.corners, light.triangles.count - triangles == summed.triangles * 3 else { continue }
        let mine = WiringLightTests.sums(of: light, first: corners, from: triangles, card: call.name == "card")
        // How near. Here and now the Swift's corners are the draft's to the last bit: the sums differ by no more than
        // the six places they are written with. But a corner's numbers are Floats, and the draft's sine is not every
        // machine's to the last digit, so one of them may fall to the other side of a Float's rounding one day. That
        // moves the first sum by less than a thousandth, the second by less than a half or one in a hundred thousand
        // million, and the third, where a corner counts in every triangle it is in, by less than one in a thousand
        // million.
        let near: [Double] = [1e-3, max(0.5, abs(summed.sums[1]) * 1e-11), max(1e-5, abs(summed.sums[2]) * 1e-9)]
        for (i, what) in ["its corners in their order", "its corners each by itself", "its triangles"].enumerated() {
          XCTAssertEqual(mine[i], summed.sums[i], accuracy: near[i], "\(call.words): \(what)")
        }
        continue
      }
      XCTAssertEqual(light.count - corners, call.corners.count, "\(call.words): corners")
      XCTAssertEqual(Array(light.triangles[triangles...]), call.triangles, "\(call.words): triangles")
      guard light.count - corners == call.corners.count else { continue }
      for (i, theirs) in call.corners.enumerated() {
        let words = light.corners[(corners + i) * TableLight.words..<(corners + i + 1) * TableLight.words]
        let mine: [Double] = words.dropLast().map { Double(Float(bitPattern: $0)) }
        let same = zip(mine, theirs.numbers).allSatisfy { abs($0 - $1) <= 1e-5 * max(1, abs($1)) }
        XCTAssertTrue(same, "\(call.words): corner \(i) is \(mine), the draft's \(theirs.numbers)")
        XCTAssertEqual(String(words.last ?? 0, radix: 16), String(theirs.colour, radix: 16), "\(call.words): the colour of corner \(i)")
      }
    }
  }

  func testTheGroundTheInkTheRoomAndTheShaderAreTheDrafts() throws {
    let said = try WiringLightTests.said()
    XCTAssertEqual(said.ground, [TableLight.ground.r, TableLight.ground.g, TableLight.ground.b])
    XCTAssertEqual(said.ink, [TableLight.ink.r, TableLight.ink.g, TableLight.ink.b])
    XCTAssertEqual(said.room, TableLight().room, "how many corners a frame has room for")
    XCTAssertEqual(said.shader, TableLight.made, "the draft's shader is no longer the one WiringLight.metal was made from")
  }

  func testAColourAndAStrengthAreOneWord() {
    XCTAssertEqual(TableLight.word(RGB(r: 1, g: 0.5, b: 0.25), 1), 0xff3f_7fff)
    XCTAssertEqual(TableLight.word(RGB(r: 0, g: 0, b: 1), 0.5), 0x7fff_0000)
    // "a line's strength may go over 1: what is over goes into its glow and its hot middle"
    XCTAssertEqual(TableLight.word(RGB(r: 0, g: 0, b: 0), 1.8), 0xff00_0000)
    XCTAssertEqual(TableLight.word(RGB(r: 0, g: 0, b: 0), -1), 0)
    XCTAssertEqual(TableLight.word(RGB(r: 2, g: -1, b: .nan), .nan), 0x0000_00ff, "what is no colour stops nothing")
  }

  func testAFrameTakesNoMoreThanItHasRoomFor() {
    let white = RGB(r: 1, g: 1, b: 1)
    var light = TableLight(room: 12)
    light.line(0, 0, 10, 0, white)
    light.line(0, 0, 10, 0, white)
    XCTAssertEqual(light.count, 8)
    light.line(0, 0, 10, 0, white)
    light.piece(0, 0, n: (0, 1), 10, 0, m: (0, 1), white, a: 1, w: 1, glow: 3)
    light.dot(5, 5, 4, white)
    light.pool(5, 5, 4, 4, white, 1)
    light.face([(0, 0), (1, 0), (1, 1), (0, 1), (0, 0.5)], white)
    XCTAssertEqual(light.count, 8, "no room for four corners more and the line after them, nor for five")
    XCTAssertEqual(light.triangles.count, 12)
    light.face([(0, 0), (1, 0), (1, 1), (0, 1)], white)
    XCTAssertEqual(light.count, 12)
    XCTAssertEqual(light.triangles.count, 18)
    XCTAssertEqual(light.triangles.max(), 11, "no triangle has a corner that is not there")

    var pool = TableLight(room: 22)
    pool.pool(5, 5, 4, 4, white, 1)
    XCTAssertEqual(pool.count, 22)
    XCTAssertEqual(pool.triangles.count, 60)
    pool.pool(5, 5, 4, 4, white, 1)
    XCTAssertEqual(pool.count, 22)
    var tight = TableLight(room: 21)
    tight.pool(5, 5, 4, 4, white, 1)
    XCTAssertEqual(tight.count, 0, "a pool is a middle and twenty-one corners round it: one too many here")

    // "a line or a piece of ribbon is four corners, and is left out when fewer than eight are free" (so that what
    // comes after it in the same thing is left out with it)
    var ribbon = TableLight(room: 12)
    ribbon.piece(0, 0, n: (0, 1), 10, 0, m: (0, 1), white, a: 1, w: 1, glow: 3)
    ribbon.piece(0, 0, n: (0, 1), 10, 0, m: (0, 1), white, a: 1, w: 1, glow: 3)
    XCTAssertEqual(ribbon.count, 8, "the second piece finds eight free")
    ribbon.piece(0, 0, n: (0, 1), 10, 0, m: (0, 1), white, a: 1, w: 1, glow: 3)
    XCTAssertEqual(ribbon.count, 8)
    var edge = TableLight(room: 11)
    edge.piece(0, 0, n: (0, 1), 10, 0, m: (0, 1), white, a: 1, w: 1, glow: 3)
    edge.piece(0, 0, n: (0, 1), 10, 0, m: (0, 1), white, a: 1, w: 1, glow: 3)
    XCTAssertEqual(edge.count, 4, "the second finds seven free, and is left out")
    edge.line(0, 0, 10, 0, white)
    XCTAssertEqual(edge.count, 4, "and so is a line")
  }

  func testAFrameBeginsEmpty() {
    var light = TableLight()
    light.line(0, 0, 10, 0, RGB(r: 1, g: 1, b: 1))
    light.clear()
    XCTAssertEqual(light.count, 0)
    XCTAssertEqual(light.corners.count, 0)
    XCTAssertEqual(light.triangles.count, 0)
    light.line(0, 0, 10, 0, RGB(r: 1, g: 1, b: 1))
    XCTAssertEqual(light.triangles, [0, 1, 3, 0, 3, 2], "and its corners count from nothing again")
  }
}
