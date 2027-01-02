// ATELIER for the iPad – the wiring table's wireframes: each module and instrument as a few solid parts drawn in line. A part
// hides what stands behind it, and its own far edges show faintly, like on an old vector screen. Nothing here knows about a
// screen: it gives back faces to darken and lines to light (WiringShapes.swift has the shapes themselves).
// This is the table's draft in Swift, number for number (its wire.js): WiringWireTests holds one against the other.
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).

import Foundation

/// One drawing of one thing: where it stands on the glass, how large a unit is, how far it is turned and how it leans.
struct Wire {
  /// A place in a shape: across, away from the eye, up.
  typealias V = SIMD3<Double>

  /// The eye looks down at the table at 43 degrees: what lies flat is this much as tall, and what stands this much.
  static let flat = 0.68, tall = 0.733

  /// A place on the glass, and how near the eye it is.
  struct Seen: Equatable {
    var x: Double, y: Double, near: Double
  }
  /// A line on the glass and how bright it is: over 1 goes into its glow.
  struct Stroke: Equatable {
    var x0: Double, y0: Double, x1: Double, y1: Double, a: Double
  }
  /// Some faces that hide what is behind them, and the lines over them.
  struct Part: Equatable {
    var near: Double
    var fill: [[Seen]]
    var lines: [Stroke]
    /// How wide its lines are, in a line's own width.
    var w: Double
    /// How much its faces are lit in the thing's colour; 0: they are only dark.
    var face: Double
  }

  let x: Double, y: Double, s: Double
  private let c: Double, n: Double, lx: Double, ly: Double, lift: Double
  private var made: [Part] = []

  init(x: Double, y: Double, s: Double, yaw: Double = 0, lx: Double = 0, ly: Double = 0, lift: Double = 0) {
    (self.x, self.y, self.s) = (x, y, s)
    (c, n) = (cos(yaw), sin(yaw))
    (self.lx, self.ly, self.lift) = (lx, ly, lift)
  }

  /// Where a place of the shape is on the glass.
  func at(_ p: V) -> Seen {
    let across: Double = p.x * c - p.y * n + p.z * lx
    let away: Double = p.x * n + p.y * c + p.z * ly
    let up: Double = p.z + lift
    let down: Double = (away * Wire.flat + up * Wire.tall) * s
    return Seen(x: x + across * s, y: y - down, near: up * Wire.flat - away * Wire.tall)
  }
  func at(_ x: Double, _ y: Double, _ z: Double) -> Seen { at(V(x, y, z)) }

  /// The parts, the farthest first: each is painted over those before it.
  var parts: [Part] {
    // (two that are as near as each other stay in the order they were made)
    made.enumerated().sorted { $0.element.near != $1.element.near ? $0.element.near < $1.element.near : $0.offset < $1.offset }.map { $0.element }
  }

  private func middle(_ p: [Seen]) -> Double {
    var sum = 0.0
    for q in p { sum += q.near }
    return sum / Double(p.count)
  }

  /// A solid from its corners and its faces (each a ring of corners, turned so that it is seen from outside). `a`: how bright,
  /// `near`: nearer than its middle by this much.
  mutating func solid(_ v: [V], _ faces: [[Int]], a: Double = 1, w: Double = 1, near: Double = 0, face: Double = 0) {
    let p = v.map { at($0) }
    // (an edge is kept once, in the order the faces name it, and is bright when a face that shows has it)
    var edges: [(one: Int, two: Int, shows: Bool)] = [], place: [Int: Int] = [:], fill: [[Seen]] = []
    for f in faces {
      var area = 0.0
      for i in f.indices {
        let one = p[f[i]], two = p[f[(i + 1) % f.count]]
        area += one.x * two.y - two.x * one.y
      }
      let front = area < -0.01
      if front { fill.append(f.map { p[$0] }) }
      for i in f.indices {
        let one = min(f[i], f[(i + 1) % f.count]), two = max(f[i], f[(i + 1) % f.count])
        if let at = place[one * v.count + two] {
          if front { edges[at].shows = true }
        } else {
          place[one * v.count + two] = edges.count
          edges.append((one, two, front))
        }
      }
    }
    // (an edge that no face shows is seen through the solid, faintly)
    let lines = edges.map { Stroke(x0: p[$0.one].x, y0: p[$0.one].y, x1: p[$0.two].x, y1: p[$0.two].y, a: $0.shows ? a : a * 0.13) }
    made.append(Part(near: middle(p) + near, fill: fill, lines: lines, w: w, face: face))
  }

  /// A line through places, drawn over what stands before it in the list. `shut`: its end goes back to its start; `sheet`: it
  /// hides what is behind it.
  mutating func line(_ points: [V], a: Double = 1, w: Double = 1, near: Double = 0, face: Double = 0, shut: Bool = false, sheet: Bool = false) {
    let p = points.map { at($0) }
    var lines: [Stroke] = []
    for i in p.indices.dropFirst(shut ? 0 : 1) {
      let one = p[(i == 0 ? p.count : i) - 1], two = p[i]
      lines.append(Stroke(x0: one.x, y0: one.y, x1: two.x, y1: two.y, a: a))
    }
    made.append(Part(near: middle(p) + near, fill: sheet ? [p] : [], lines: lines, w: w, face: face))
  }

  /// A line that is brighter where it is raised: `hot` for each place, 0 to 1.
  mutating func warm(_ points: [V], _ hot: [Double], _ a: Double, near: Double) {
    let p = points.map { at($0) }
    var lines: [Stroke] = []
    for i in p.indices.dropFirst() {
      lines.append(Stroke(x0: p[i - 1].x, y0: p[i - 1].y, x1: p[i].x, y1: p[i].y, a: a + max(hot[i], hot[i - 1]) * 1.5))
    }
    made.append(Part(near: near, fill: [], lines: lines, w: 1, face: 0))
  }

  mutating func box(_ x: Double, _ y: Double, _ z: Double, _ a: Double, _ b: Double, _ c: Double, bright: Double = 1, w: Double = 1, near: Double = 0, face: Double = 0) {
    let X = x + a, Y = y + b, Z = z + c
    let v: [V] = [V(x, y, z), V(X, y, z), V(X, Y, z), V(x, Y, z), V(x, y, Z), V(X, y, Z), V(X, Y, Z), V(x, Y, Z)]
    solid(v, [[3, 2, 1, 0], [4, 5, 6, 7], [0, 1, 5, 4], [1, 2, 6, 5], [2, 3, 7, 6], [3, 0, 4, 7]], a: bright, w: w, near: near, face: face)
  }

  /// How a lathe's rings stand: on the table, lying along x, or facing the eye.
  enum Lathe { case stands, lies, faces }

  /// Turned on a lathe: rings of (radius, height). `at`: its middle, `sides`: how many, `turn`: where the first side is.
  mutating func lathe(_ rings: [(Double, Double)], sides: Int, at: V = V(0, 0, 0), turn: Double = 0, how: Lathe = .stands,
                      a: Double = 1, w: Double = 1, near: Double = 0, face: Double = 0) {
    let n = sides
    var v: [V] = [], f: [[Int]] = []
    for (q, h) in rings {
      for i in 0..<n {
        let angle: Double = turn + Double(i) / Double(n) * 2 * Double.pi
        let c: Double = cos(angle) * q, s: Double = sin(angle) * q
        switch how {
        case .lies: v.append(V(at.x + h, at.y + c, at.z + s))
        case .faces: v.append(V(at.x + c, at.y - h, at.z + s))
        case .stands: v.append(V(at.x + c, at.y + s, at.z + h))
        }
      }
    }
    for j in rings.indices.dropFirst() {
      for i in 0..<n {
        let k = (i + 1) % n, low = (j - 1) * n, high = j * n
        f.append([low + i, low + k, high + k, high + i])
      }
    }
    f.append(Array((0..<n).reversed()))
    f.append((0..<n).map { $0 + (rings.count - 1) * n })
    solid(v, f, a: a, w: w, near: near, face: face)
  }

  /// A flat shape stood up (across, up) and made deep from `from` to `to`, or lying (across, away) and made tall.
  mutating func slab(_ shape: [(Double, Double)], _ from: Double, _ to: Double, lying: Bool = false, a: Double = 1, w: Double = 1, near: Double = 0, face: Double = 0) {
    let n = shape.count
    var v: [V] = []
    for d in [from, to] { for (x, y) in shape { v.append(lying ? V(x, y, d) : V(x, d, y)) } }
    var f: [[Int]] = [Array(0..<n), (0..<n).map { $0 + n }.reversed()]
    for i in 0..<n {
      let k = (i + 1) % n
      f.append([k, i, i + n, k + n])
    }
    var area = 0.0
    for i in 0..<n {
      let one = shape[i], two = shape[(i + 1) % n]
      area += one.0 * two.1 - two.0 * one.1
    }
    if (area > 0) == lying { f = f.map { $0.reversed() } }
    solid(v, f, a: a, w: w, near: near, face: face)
  }

  /// A ring lying at the height z, or standing (`up`) with its middle there.
  mutating func ring(_ r: Double, _ z: Double, sides: Int = 28, at: (Double, Double) = (0, 0), up: Bool = false, a: Double = 1, w: Double = 1, near: Double = 0) {
    var p: [V] = []
    for i in 0..<sides {
      let angle: Double = Double(i) / Double(sides) * 2 * Double.pi
      p.append(up ? V(at.0 + cos(angle) * r, at.1, z + sin(angle) * r) : V(at.0 + cos(angle) * r, at.1 + sin(angle) * r, z))
    }
    line(p, a: a, w: w, near: near, shut: true)
  }
}
