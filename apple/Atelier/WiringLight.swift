// ATELIER for the iPad – the wiring table's light: every line, dark face and glow of a frame goes into one list, in the order it
// is painted, and is drawn in one call (WiringLight.metal). A line is four corners that carry their own distance from it, so
// that it is sharp in the middle and glows at the edge at any size. Nothing here knows about a screen.
// This is the table's draft in Swift, number for number (its gl.js): WiringLightTests holds one against the other, so a
// change is made there first.
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).

import Foundation

/// What one frame of the table paints.
struct TableLight {
  /// A corner of a face that has a colour of its own.
  typealias Corner = (x: Double, y: Double, c: RGB, a: Double)

  /// How many words a corner is.
  static let words = 9
  /// The colour behind everything.
  static let ground = RGB(r: 0.016, g: 0.012, b: 0.035)
  /// What hides: the dark of a thing's faces.
  static let ink = RGB(r: 0.022, g: 0.014, b: 0.055)
  /// The bead that says "you can drag this": the only thing on the table of this colour, and it gives no light.
  static let amber = RGB(0xF7C14A)
  /// The draft's shader that WiringLight.metal was made from, by hand: the first half of its SHA-256, as
  /// apple/tools/table/gold.mjs writes it. When the draft's shader changes, WiringLightTests says so: the Metal follows
  /// first, then this.
  static let made = "57d38cae50affb2e55ab8bd53cecb2a9"

  /// Nine words a corner, as the GPU reads them: where it is (across and down, in points); how far along its line and across
  /// it this corner is, how long the line is and half its width (below 0: a flat face); how far the line glows and how hot
  /// its middle is (a face: 1 covers what is behind it, 0 only adds light); its colour and strength, a byte each. All but
  /// the last are the bits of a Float.
  private(set) var corners: [UInt32] = []
  /// Three corners for each triangle.
  private(set) var triangles: [UInt32] = []
  /// How many corners a frame may have: what comes after is left out.
  let room: Int

  init(room: Int = 48000) {
    self.room = room
  }

  var count: Int { corners.count / TableLight.words }

  /// An empty frame, with the room it had.
  mutating func clear() {
    corners.removeAll(keepingCapacity: true)
    triangles.removeAll(keepingCapacity: true)
  }

  /// A colour and a strength as one word. A line's strength may go over 1: what is over goes into its glow and its hot
  /// middle, not in here.
  static func word(_ c: RGB, _ a: Double) -> UInt32 {
    func byte(_ v: Double) -> UInt32 { v > 0 ? UInt32(min(v, 1) * 255) : 0 }
    return byte(c.r) | byte(c.g) << 8 | byte(c.b) << 16 | byte(a) << 24
  }

  private mutating func corner(_ x: Double, _ y: Double, _ along: Double, _ across: Double, _ long: Double, _ half: Double, _ glow: Double, _ hot: Double,
                               _ k: UInt32) -> UInt32 {
    let n = UInt32(count)
    corners.append(Float(x).bitPattern)
    corners.append(Float(y).bitPattern)
    corners.append(Float(along).bitPattern)
    corners.append(Float(across).bitPattern)
    corners.append(Float(long).bitPattern)
    corners.append(Float(half).bitPattern)
    corners.append(Float(glow).bitPattern)
    corners.append(Float(hot).bitPattern)
    corners.append(k)
    return n
  }

  /// How far a line of this strength glows, and how hot its middle is.
  private static func heat(_ a: Double, _ glow: Double) -> (glow: Double, hot: Double) {
    a > 1 ? (glow * (1 + (a - 1) * 0.35), min(0.62, (a - 1) * 0.7 + 0.12)) : (glow, a * 0.12)
  }

  /// A line from one place to another. `a`: its strength, and `a2` at its far end if that is another; `w`: its width;
  /// `glow`: how far its light reaches beside it.
  mutating func line(_ x: Double, _ y: Double, _ x2: Double, _ y2: Double, _ c: RGB, a: Double = 1, w: Double = 1.4, glow: Double = 7, a2: Double? = nil) {
    let far: Double = a2 ?? a
    if count > room - 8 || (a < 0.004 && far < 0.004) { return }
    let dx: Double = x2 - x, dy: Double = y2 - y
    let long: Double = hypot(dx, dy)
    let u: Double = long > 1e-4 ? dx / long : 1, v: Double = long > 1e-4 ? dy / long : 0
    let (g, hot) = TableLight.heat(a, glow)
    let e: Double = g + 1, half: Double = w / 2
    let k = TableLight.word(c, a), k2 = far == a ? k : TableLight.word(c, far)
    let one = corner(x - u * e + v * e, y - v * e - u * e, -e, -e, long, half, g, hot, k)
    let two = corner(x - u * e - v * e, y - v * e + u * e, -e, e, long, half, g, hot, k)
    let four = corner(x2 + u * e + v * e, y2 + v * e - u * e, long + e, -e, long, half, g, hot, k2)
    let three = corner(x2 + u * e - v * e, y2 + v * e + u * e, long + e, e, long, half, g, hot, k2)
    triangles += [one, two, three, one, three, four]
  }

  /// A piece of a ribbon: it shares its edges with the next piece (`n`, `m`: which way is across at either end), so a
  /// bend shows no seam.
  mutating func piece(_ x: Double, _ y: Double, n: (Double, Double), _ x2: Double, _ y2: Double, m: (Double, Double), _ c: RGB, a: Double, w: Double, glow: Double) {
    if count > room - 8 || a < 0.004 { return }
    let (g, hot) = TableLight.heat(a, glow)
    let e: Double = g + 1, half: Double = w / 2
    let k = TableLight.word(c, a)
    let one = corner(x - n.0 * e, y - n.1 * e, 0, -e, 1, half, g, hot, k)
    let two = corner(x + n.0 * e, y + n.1 * e, 0, e, 1, half, g, hot, k)
    let four = corner(x2 - m.0 * e, y2 - m.1 * e, 0, -e, 1, half, g, hot, k)
    let three = corner(x2 + m.0 * e, y2 + m.1 * e, 0, e, 1, half, g, hot, k)
    triangles += [one, two, three, one, three, four]
  }

  /// A round light: `r` is how far it reaches, `core` how wide its sharp middle is.
  mutating func dot(_ x: Double, _ y: Double, _ r: Double, _ c: RGB, a: Double = 1, core: Double = 0) {
    line(x, y, x, y, c, a: a, w: core, glow: r)
  }

  /// A flat face. `over`: 1 covers what is behind it, 0 only adds its light.
  mutating func face(_ points: [(Double, Double)], _ c: RGB, a: Double = 1, over: Double = 1) {
    face(points.map { (x: $0.0, y: $0.1, c: c, a: a) }, over: over)
  }

  /// A flat face whose corners have colours of their own: it shades from one to the next.
  mutating func face(_ points: [Corner], over: Double = 1) {
    if count + points.count > room { return }
    var first: UInt32 = 0, last: UInt32 = 0
    for (i, p) in points.enumerated() {
      let n = corner(p.x, p.y, 0, 0, 0, -1, 0, over, TableLight.word(p.c, p.a))
      if i == 0 { first = n } else if i > 1 { triangles += [first, last, n] }
      last = n
    }
  }

  /// A thing in line (WiringWire.swift), part by part, the farthest first: its faces dark, so that they hide what stands
  /// behind them, and lit in its colour where the shape says so; then its lines. `strength`: how bright a line of 1 is;
  /// `glow`: how far its lines glow where a unit is a point; `dim`: less than 1 when it stands far away or is not meant.
  mutating func paint(_ wire: Wire, _ c: RGB, strength: Double, glow: Double, dim: Double = 1) {
    let s: Double = wire.s
    let reach: Double = glow * min(max(s, 0.7), 1.4)
    for part in wire.parts {
      let wide: Double = min(max(1.35 * part.w * s.squareRoot(), 0.9), 3)
      let faces: [[(Double, Double)]] = part.fill.map { $0.map { ($0.x, $0.y) } }
      for f in faces { face(f, TableLight.ink, a: 0.93 * min(1, dim * 2.2)) }
      if part.face != 0 { for f in faces { face(f, c, a: 0.32 * part.face * dim, over: 0) } }
      for l in part.lines { line(l.x0, l.y0, l.x1, l.y1, c, a: l.a * strength, w: wide, glow: reach) }
    }
  }

  /// The amber bead: flat, with a dark edge.
  mutating func bead(_ x: Double, _ y: Double, _ r: Double, _ a: Double) {
    func disc(_ r: Double) -> [(Double, Double)] {
      (0..<14).map { i in
        let t: Double = Double(i) / 14 * 2 * Double.pi
        return (x + cos(t) * r, y + sin(t) * r)
      }
    }
    face(disc(r + 1.9), TableLight.ink, a: a)
    face(disc(r), TableLight.amber, a: a)
  }

  /// A soft round pool of light lying on the table.
  mutating func pool(_ x: Double, _ y: Double, _ rx: Double, _ ry: Double, _ c: RGB, _ a: Double) {
    let rim = 20
    if count + rim + 2 > room { return }
    let middle = corner(x, y, 0, 0, 0, -1, 0, 0, TableLight.word(c, a))
    var last: UInt32 = 0
    for i in 0...rim {
      let t: Double = Double(i) / Double(rim) * Double.pi * 2
      let n = corner(x + cos(t) * rx, y + sin(t) * ry, 0, 0, 0, -1, 0, 0, TableLight.word(c, 0))
      if i > 0 { triangles += [middle, last, n] }
      last = n
    }
  }
}
