// The look of both apps – a sound as a landscape of cut paper: time runs from left to right, the low tones lie in front and
// the high ones behind, and a layer is as high as they are loud. White is what a touch or a knob adds, a dark cut what it
// takes away. Measured on the sound itself (SoundPicture.swift).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here.

import Foundation

enum TerrainLight {
  static let layers = 9
  static let columns = SoundPicture.times
  /// Three sheets a layer (what is there, what is added or gone, its edge), the light where the sound is, the ground.
  static let room = 3 * layers * columns + 40

  /// How high each layer stands at each moment, 0 ... 1: `[layer * columns + moment]`, layer 0 the lowest tones.
  typealias Heights = [Double]

  static func heights(_ p: SoundPicture) -> Heights {
    var out = Heights(repeating: 0, count: layers * columns)
    let nb = SoundPicture.bands, nt = SoundPicture.times
    for l in 0..<layers {
      let from = l * nb / layers, to = max(from + 1, (l + 1) * nb / layers)
      var row = [Double](repeating: 0, count: nt)
      for t in 0..<nt {
        var most = 0.0, all = 0.0
        for b in from..<to {
          let v = 0.5 * Double(p.ink[b * nt + t] + p.ink[(nb + b) * nt + t])
          most = max(most, v)
          all += v
        }
        row[t] = 0.6 * most + 0.4 * all / Double(to - from)
      }
      // (cut with scissors, not with a needle)
      for t in 0..<nt { out[l * columns + t] = min(1.1, 0.25 * row[max(0, t - 1)] + 0.5 * row[t] + 0.25 * row[min(nt - 1, t + 1)]) }
    }
    return out
  }

  struct Scene {
    var width = 340.0
    var height = 262.0
    var margin = 20.0
    var before: Heights = []
    var after: Heights = []
    /// Where the sound is while it is heard (SoundPicture.place); nil: silent.
    var at: Double?
    var ink = Ink.sun
    var ground = Ink.ground
  }

  /// Where a layer's foot is, and how far a layer reaches up at most.
  private static func foot(_ l: Int, _ s: Scene) -> Double { s.height - s.margin - 2 - Double(l) * (s.height - 2 * s.margin) * 0.055 }
  private static func reach(_ s: Scene) -> Double { (s.height - 2 * s.margin) * 0.5 }
  /// Across: a moment of a layer; those behind lie a little to the right, and are a little shorter.
  static func x(_ t: Double, layer l: Int, width: Double, margin: Double) -> Double {
    let w = width - 2 * margin, k = Double(l) / Double(layers - 1)
    return margin + w * (0.05 * k + t * (1 - 0.1 * k))
  }

  /// A layer's paper: the instrument's own colour in front, towards its neighbour's far away, as hills are at dusk.
  static func paper(_ l: Int, _ ink: Ink) -> RGB {
    let k = Double(l) / Double(layers - 1)
    return ink.deep.mix(ink.rest, 0.3 + 0.55 * (1 - abs(2 * k - 0.7))).mix(ink.far, 0.12 + 0.5 * k * k)
  }

  static func draw(_ s: Scene, in list: inout LightList) {
    let n = layers * columns
    guard s.before.count == n, s.after.count == n, s.width > 2 * s.margin, s.height > 2 * s.margin else { return }
    let up = reach(s), at = s.at.flatMap { $0 < 1.05 ? $0 : nil }
    list.glow(s.width * 0.5, s.height * 0.42, s.width * 0.55, s.ink.far, alpha: 0.16 + (at.map { 0.22 * (1 - 0.7 * $0) } ?? 0))
    for l in stride(from: layers - 1, through: 0, by: -1) {
      let y = foot(l, s), own = paper(l, s.ink), edge = own.mix(s.ink.high, 0.6), base = s.height - s.margin
      for t in 1..<columns {
        let i = l * columns + t, u0 = Double(t - 1) / Double(columns - 1), u1 = Double(t) / Double(columns - 1)
        let x0 = x(u0, layer: l, width: s.width, margin: s.margin), x1 = x(u1, layer: l, width: s.width, margin: s.margin)
        let a0 = s.before[i - 1], a1 = s.before[i], b0 = s.after[i - 1], b1 = s.after[i]
        // (what is there in both)
        let k0 = y - up * min(a0, b0), k1 = y - up * min(a1, b1), m0 = y - up * max(a0, b0), m1 = y - up * max(a1, b1)
        if abs(k0 - m0) + abs(k1 - m1) > 1.2 {
          let more = b0 + b1 > a0 + a1
          list.paper(x0, m0, x1, m1, foot: base, more ? RGB.white.mix(s.ink.high, 0.12) : s.ground.mix(own, 0.28), shade: 0)
        }
        list.paper(x0, k0, x1, k1, foot: base, own, shade: 0.5)
        let near = at.map { max(0, 1 - abs($0 - u1) / 0.045) } ?? 0
        list.string(x0, k0, x1, k1, line: 1.5 + 1.2 * near, edge.mix(s.ink.hot, near))
      }
    }
    if let at = at { list.glow(x(at, layer: 2, width: s.width, margin: s.margin), s.height * 0.6, up * 0.8, s.ink.main, alpha: 0.4 * (1 - 0.6 * at)) }
  }
}
