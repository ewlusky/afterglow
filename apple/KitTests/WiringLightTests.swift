// ATELIER's tests – the wiring table's light (Atelier/WiringLight.swift), held against the table's draft as its shapes are
// (WiringWireTests.swift). apple/tools/table/gl.js is the draft's own file, gold.mjs beside it makes a row of lines, dots,
// ribbon pieces, faces and pools through it, and light.expect is what came out, corner by corner. Here the Swift makes
// the same calls and must come to the same corners: the light is changed in the draft first, then here.
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).

import Foundation
import XCTest
@testable import Atelier

final class WiringLightTests: XCTestCase {
  // MARK: what the draft made

  /// A call as light.expect has it (gold.mjs says how it reads), and what the draft made of it: its corners and
  /// triangles, or for a painted thing how many there are and the two sums over them.
  private struct Call {
    var words: String
    var name: String
    var names: [String] = []
    var n: [Double]
    var corners: [(numbers: [Double], colour: UInt32)] = []
    var triangles: [UInt32] = []
    var summed: (corners: Int, triangles: Int, sum: Double, order: Double)?
  }
  private struct Said {
    var ground: [Double] = []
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
        guard numbers.count == 4, !said.calls.isEmpty else { throw TableDraft.Unread(line: String(line)) }
        said.calls[said.calls.count - 1].summed = (Int(numbers[0]), Int(numbers[1]), numbers[2], numbers[3])
      } else if words[0] == "ground" {
        said.ground = numbers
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
    case ("bead", 4): light.bead(v[0], v[1], v[2], v[3])
    case ("card", 2): WiringCard.draw(into: &light, w: v[0], h: v[1])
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
      guard v.count == 2 + 6 * n else { return false }
      let corners: [TableLight.Corner] = (0..<n).map { (x: v[1 + 6 * $0], y: v[2 + 6 * $0], c: colour(3 + 6 * $0), a: v[6 + 6 * $0]) }
      light.face(corners, over: v[1 + 6 * n])
    default: return false
    }
    return true
  }

  // MARK: the light

  func testEveryCallMakesTheCornersTheDraftMakes() throws {
    let said = try WiringLightTests.said()
    XCTAssertGreaterThan(said.calls.count, 20)
    var light = TableLight()
    for call in said.calls {
      let corners = light.count, triangles = light.triangles.count
      guard WiringLightTests.make(call, in: &light) else {
        XCTFail("\(call.words): no such call here")
        continue
      }
      if let summed = call.summed {
        // (a painted thing: how many corners and triangles, and the sums over them)
        XCTAssertEqual(light.count - corners, summed.corners, "\(call.words): corners")
        XCTAssertEqual(light.triangles.count - triangles, summed.triangles * 3, "\(call.words): triangles")
        // (the card's rings come in an order that is luck: its sum has a weight for each of a corner's words instead)
        let card = call.name == "card"
        var sum = 0.0, order = 0.0
        for (i, word) in light.corners[(corners * TableLight.words)...].enumerated() {
          let v: Double = i % TableLight.words == TableLight.words - 1 ? Double(word) / 4_294_967_296 : Double(Float(bitPattern: word))
          sum += v * TableDraft.weight(card ? i % TableLight.words + 1 : i + 1)
        }
        if !card { for (i, corner) in light.triangles[triangles...].enumerated() { order += Double(Int(corner) - corners) * TableDraft.weight(i + 1) } }
        XCTAssertEqual(sum, summed.sum, accuracy: card ? 0.05 : 5e-3, "\(call.words): its corners")
        XCTAssertEqual(order, summed.order, accuracy: 1e-5, "\(call.words): its triangles")
        XCTAssertLessThanOrEqual(light.count, light.room - 8, "\(call.words): more than a frame has room for")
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

  func testTheGroundAndTheShaderAreTheDrafts() throws {
    let said = try WiringLightTests.said()
    XCTAssertEqual(said.ground, [TableLight.ground.r, TableLight.ground.g, TableLight.ground.b])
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
