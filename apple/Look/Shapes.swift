// The look of both apps – light as a list of shapes: what a picture is made of before the GPU draws it (Light.metal).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import Foundation

/// One shape for the GPU (Look/Light.metal Shape: the same layout, 48 bytes). Points, from the view's top left.
struct LightShape {
  var centre: SIMD2<Float>
  var extent: SIMD2<Float>
  var colour: SIMD4<Float>
  /// A rectangle's corners.
  var radius: Float = 0
  var kind: Float = 0
  /// A ring's width; how light a rectangle's upper rim is, 0 ... 1.
  var line: Float = 0
  /// How much lighter a rectangle's top is than its middle, and darker its foot, 0 ... 1.
  var lift: Float = 0

  /// (paper: a strip with upright sides whose upper edge goes from `radius` under its box's top at the left to `line` at the
  /// right, as much darker at its foot as `lift` says)
  /// (a string: a line from one end of its box to the other, `radius` half as thick as it is, `lift` 1 falling to the
  /// right, -1 rising. A tile: a rectangle of two colours, the second in `line` as 0xRRGGBB, which a Float holds exactly)
  static let rectangle: Float = 0, glow: Float = 1, ring: Float = 2, dot: Float = 3, string: Float = 4, tile: Float = 5, paper: Float = 6
}

/// The shapes of one picture, in the order they are drawn.
struct LightList {
  private(set) var shapes: [LightShape] = []
  /// Never more than the GPU's buffer has room for.
  let room: Int

  init(room: Int) {
    self.room = room
    shapes.reserveCapacity(room)
  }

  mutating func clear() { shapes.removeAll(keepingCapacity: true) }

  private mutating func add(_ s: LightShape) { if shapes.count < room { shapes.append(s) } }

  /// `lift` and `rim`: it stands a little off its ground, lighter at the top, with light along its upper edge (0: flat).
  mutating func box(x: Double, y: Double, width: Double, height: Double, corner: Double, _ c: RGB, alpha: Double = 1, lift: Double = 0, rim: Double = 0) {
    var col = c.simd
    col.w = Float(alpha)
    add(LightShape(centre: SIMD2(Float(x + width / 2), Float(y + height / 2)), extent: SIMD2(Float(width / 2), Float(height / 2)),
                   colour: col, radius: Float(corner), kind: LightShape.rectangle, line: Float(rim), lift: Float(lift)))
  }

  mutating func dot(_ x: Double, _ y: Double, _ r: Double, _ c: RGB, alpha: Double = 1) {
    guard r > 0.05 else { return }
    var col = c.simd
    col.w = Float(alpha)
    add(LightShape(centre: SIMD2(Float(x), Float(y)), extent: SIMD2(repeating: Float(r)), colour: col, kind: LightShape.dot))
  }

  /// A rectangle that goes from one colour at its foot on the left to another at its head on the right.
  mutating func tile(x: Double, y: Double, width: Double, height: Double, corner: Double, foot: RGB, head: RGB) {
    func part(_ v: Double) -> UInt32 { UInt32(min(255, max(0, (v * 255).rounded()))) }
    let packed = part(head.r) << 16 | part(head.g) << 8 | part(head.b)
    add(LightShape(centre: SIMD2(Float(x + width / 2), Float(y + height / 2)), extent: SIMD2(Float(width / 2), Float(height / 2)),
                   colour: foot.simd, radius: Float(corner), kind: LightShape.tile, line: Float(packed)))
  }

  /// A straight piece of a string, round at both ends.
  mutating func string(_ x0: Double, _ y0: Double, _ x1: Double, _ y1: Double, line: Double, _ c: RGB, alpha: Double = 1) {
    let r = line / 2
    var col = c.simd
    col.w = Float(min(1, max(0, alpha)))
    add(LightShape(centre: SIMD2(Float((x0 + x1) / 2), Float((y0 + y1) / 2)), extent: SIMD2(Float(abs(x1 - x0) / 2 + r), Float(abs(y1 - y0) / 2 + r)),
                   colour: col, radius: Float(r), kind: LightShape.string, lift: (x1 - x0) * (y1 - y0) < 0 ? -1 : 1))
  }

  /// A strip of cut paper: its upper edge from one point to the next, straight down to `foot`. Strips side by side join
  /// without a seam.
  mutating func paper(_ x0: Double, _ y0: Double, _ x1: Double, _ y1: Double, foot: Double, _ c: RGB, shade: Double, alpha: Double = 1) {
    let top = min(y0, y1)
    guard x1 > x0, foot > top else { return }
    var col = c.simd
    col.w = Float(min(1, max(0, alpha)))
    add(LightShape(centre: SIMD2(Float((x0 + x1) / 2), Float((top + foot) / 2)), extent: SIMD2(Float((x1 - x0) / 2), Float((foot - top) / 2)),
                   colour: col, radius: Float(y0 - top), kind: LightShape.paper, line: Float(y1 - top), lift: Float(shade)))
  }

  /// Light that falls off to nothing at its rim.
  mutating func glow(_ x: Double, _ y: Double, _ r: Double, _ c: RGB, alpha: Double) {
    guard alpha > 0.004, r > 0 else { return }
    var col = c.simd
    col.w = Float(min(1, alpha))
    add(LightShape(centre: SIMD2(Float(x), Float(y)), extent: SIMD2(repeating: Float(r)), colour: col, kind: LightShape.glow))
  }

  mutating func ring(_ x: Double, _ y: Double, _ r: Double, line: Double, _ c: RGB, alpha: Double = 1) {
    var col = c.simd
    col.w = Float(alpha)
    add(LightShape(centre: SIMD2(Float(x), Float(y)), extent: SIMD2(repeating: Float(r)), colour: col, kind: LightShape.ring, line: Float(line)))
  }
}
