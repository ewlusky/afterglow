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

  static let rectangle: Float = 0, glow: Float = 1, ring: Float = 2, dot: Float = 3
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
