// The look of both apps – a sound as a landscape of cut paper: time runs from left to right, the low tones lie in front and
// the high ones behind, and a layer is as high as they are loud. A white rim is what a touch or a knob adds, a thin
// line shows where it was before. Measured on the sound itself (SoundPicture.swift).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here.

import Foundation

enum TerrainLight {
  static let layers = 9
  static let columns = SoundPicture.times
  /// Three pieces a layer and moment (the paper, its edge, where it stood before), the front one's dots, and light.
  static let room = 3 * layers * columns + across * down + 40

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
  private static func foot(_ l: Int, _ s: Scene) -> Double { s.height - s.margin - 2 - Double(l) * (s.height - 2 * s.margin) * 0.068 }
  private static func reach(_ s: Scene) -> Double { (s.height - 2 * s.margin) * 0.38 }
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

  static func white(_ ink: Ink) -> RGB { RGB.white.mix(ink.high, 0.12) }

  /// The front layer's dots, as in a printed picture: large under its edge, gone at its foot.
  private static func grain(_ s: Scene, _ up: Double, _ c: RGB, in list: inout LightList) {
    let y = foot(0, s), base = s.height - s.margin, w = s.width - 2 * s.margin, step = w / Double(across)
    for i in 0..<across {
      let u = (Double(i) + 0.5) / Double(across), t = u * Double(columns - 1), k = min(columns - 2, Int(t))
      let top = y - up * (s.after[k] + (s.after[k + 1] - s.after[k]) * (t - Double(k)))
      for j in 0..<down {
        let v = base - (Double(j) + (i % 2 == 0 ? 0.5 : 1)) * step, r = step * 0.36 * (base - v) / max(step, base - top)
        if v - r > top + 8, r > 0.4 { list.dot(x(u, layer: 0, width: s.width, margin: s.margin), v, r, c, alpha: 0.5) }
      }
    }
  }
  private static let across = 48, down = 22

  static func draw(_ s: Scene, in list: inout LightList) {
    let n = layers * columns
    guard s.before.count == n, s.after.count == n, s.width > 2 * s.margin, s.height > 2 * s.margin else { return }
    let up = reach(s), at = s.at.flatMap { $0 < 1.05 ? $0 : nil }
    list.glow(s.width * 0.5, s.height * 0.42, s.width * 0.55, s.ink.far, alpha: 0.16 + (at.map { 0.22 * (1 - 0.7 * $0) } ?? 0))
    for l in stride(from: layers - 1, through: 0, by: -1) {
      // (each stands on the foot of the one before it, so that no gap shows where that one is silent)
      let y = foot(l, s), own = paper(l, s.ink), edge = own.mix(s.ink.high, 0.6), base = l == 0 ? s.height - s.margin : foot(l - 1, s) + 1
      for t in 1..<columns {
        let i = l * columns + t, u0 = Double(t - 1) / Double(columns - 1), u1 = Double(t) / Double(columns - 1)
        let x0 = x(u0, layer: l, width: s.width, margin: s.margin), x1 = x(u1, layer: l, width: s.width, margin: s.margin)
        let a0 = y - up * s.before[i - 1], a1 = y - up * s.before[i], b0 = y - up * s.after[i - 1], b1 = y - up * s.after[i]
        let near = at.map { max(0, 1 - abs($0 - u1) / 0.045) } ?? 0, more = a0 + a1 - b0 - b1
        // (what it is now; where something was added its rim is white, as deep as that is much, and never so deep that it hides
        // the hills behind)
        list.paper(x0, b0, x1, b1, foot: base, own, shade: 0.55)
        if more > 1.2 {
          let rim = 1.5 + min(5, more * 0.09)
          list.string(x0, a0, x1, a1, line: 1, edge)
          list.paper(x0, b0, x1, b1, foot: max(b0, b1) + rim, white(s.ink), shade: 0)
        } else {
          // (what was taken away: where it stood before)
          if more < -1.2 { list.string(x0, a0, x1, a1, line: 1, s.ground.mix(edge, 0.45)) }
          list.string(x0, b0, x1, b1, line: 1.5 + 1.2 * near, edge.mix(s.ink.hot, near))
        }
      }
      if l == 0 { grain(s, up, edge, in: &list) }
    }
    if let at = at { list.glow(x(at, layer: 2, width: s.width, margin: s.margin), s.height * 0.6, up * 0.8, s.ink.main, alpha: 0.4 * (1 - 0.6 * at)) }
  }
}
