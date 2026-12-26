// The look of both apps – an arp as rings: each of its three layers goes round in steps, the large dots are the notes it
// plays, and a hand of light says where it is.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here.

import Foundation

struct ArpRing: Equatable {
  var on = false
  var steps = 16
  /// Bit k: step k is played.
  var hits: UInt32 = 0
  /// How long a step is, in ticks of 96 a beat.
  var length = 24

  var played: Int { hits.nonzeroBitCount }
  func hit(_ k: Int) -> Bool { k >= 0 && k < 32 && hits >> UInt32(k) & 1 != 0 }

  /// "10 notes a bar"; where a round is no whole part of a bar, "about 7 notes a bar": every ring is counted the same way.
  var said: String {
    let round = steps * length, n = played * 384
    guard on, played > 0, round > 0 else { return "silent" }
    let bar = max(1, (n + round / 2) / round)
    return (n % round == 0 ? "" : "about ") + (bar == 1 ? "1 note a bar" : "\(bar) notes a bar")
  }
}

enum ArpLight {
  /// Three rings of 32 steps, their light, and the hand.
  static let room = 3 * 32 * 3 + 40
  static let radii = [0.92, 0.63, 0.36]

  static func colour(_ layer: Int, _ ink: Ink) -> RGB { layer == 0 ? ink.high : layer == 1 ? ink.main : ink.rest.mix(ink.main, 0.45) }

  /// `at`: the step each ring is at; empty: it does not play. `fresh`: how new each ring's step is, 1 ... 0.
  static func draw(_ rings: [ArpRing], at: [Int], fresh: [Double], radius: Double, ink: Ink, x: Double, y: Double, in list: inout LightList) {
    func place(_ layer: Int, _ k: Int, _ steps: Int) -> (x: Double, y: Double) {
      let turn = Double(k) / Double(max(1, steps)) * 2 * .pi, r = radius * radii[layer]
      return (x + r * sin(turn), y - r * cos(turn))
    }
    if let first = rings.first, first.on, let k = at.first, k >= 0, k < first.steps {
      let end = place(0, k, first.steps)
      for i in 0..<18 {
        let u = Double(i) / 18
        list.dot(x + (end.x - x) * u, y + (end.y - y) * u, 1.2, ink.high, alpha: 0.35 + 0.5 * u)
      }
    }
    for (l, ring) in rings.prefix(3).enumerated() {
      let big = radius * (l == 0 ? 0.062 : l == 1 ? 0.052 : 0.044)
      for k in 0..<ring.steps {
        let p = place(l, k, ring.steps), here = l < at.count && at[l] == k && ring.on
        guard ring.hit(k), ring.on else {
          list.dot(p.x, p.y, here ? 2.6 : 1.5, here ? ink.high : ink.panel.mix(ink.main, ring.on ? 0.42 : 0.2))
          continue
        }
        let heat = here && l < fresh.count ? fresh[l] : 0
        if heat > 0 { list.glow(p.x, p.y, big * 3.2, ink.main, alpha: 0.7 * heat) }
        list.dot(p.x, p.y, big * (1 + 0.35 * heat), colour(l, ink).mix(ink.hot, heat))
      }
    }
  }
}
