// The look of both apps – an arp as rings: each of its three layers turns by its own steps under one line of light that stands
// still. The large dots are the notes, and each is heard as it comes under the line.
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
  /// Three rings of 32 steps, their light, and the line. (The outer one leaves room for the light of a note at the top.)
  static let room = 3 * 32 * 3 + 40
  static let radii = [0.86, 0.59, 0.34]

  static func colour(_ layer: Int, _ ink: Ink) -> RGB { layer == 0 ? ink.high : layer == 1 ? ink.main : ink.rest.mix(ink.main, 0.45) }

  /// How far a ring is turned, in steps, a moment later: it goes on to its step the short way, and stands there well before the
  /// next (the notes come in steps, swung ones too, so it does not turn evenly).
  static func turned(_ from: Double, to step: Int, of steps: Int, dt: Double) -> Double {
    let n = Double(max(1, steps))
    var way = (Double(step) - from).truncatingRemainder(dividingBy: n)
    if way > n / 2 { way -= n } else if way < -n / 2 { way += n }
    if abs(way) < 0.01 { return Double(step) }
    return from + way * (1 - pow(0.5, dt * 60))
  }

  /// `at`: the step each ring is at; empty: it does not play. `turn`: how far each is turned, in steps. `fresh`: how new each
  /// ring's step is, 1 ... 0.
  static func draw(_ rings: [ArpRing], at: [Int], turn: [Double], fresh: [Double], radius: Double, ink: Ink, x: Double, y: Double, in list: inout LightList) {
    func place(_ layer: Int, _ k: Int, _ steps: Int) -> (x: Double, y: Double) {
      let angle = (Double(k) - (layer < turn.count ? turn[layer] : 0)) / Double(max(1, steps)) * 2 * .pi, r = radius * radii[layer]
      return (x + r * sin(angle), y - r * cos(angle))
    }
    let plays = !at.isEmpty && rings.contains { $0.on }
    for i in 0..<18 {
      let u = Double(i) / 18
      list.dot(x, y - radius * radii[0] * u, 1.2, plays ? ink.high : ink.main, alpha: (plays ? 1 : 0.4) * (0.35 + 0.5 * u))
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
        // (each note has a little light of its own, so that none lies there flat)
        list.glow(p.x, p.y, big * (2.1 + 1.1 * heat), colour(l, ink), alpha: 0.3 + 0.4 * heat)
        list.dot(p.x, p.y, big * (1 + 0.35 * heat), colour(l, ink).mix(ink.hot, heat))
        list.glow(p.x, p.y - big * 0.25, big * 0.7, ink.hot, alpha: 0.35)
      }
    }
  }

  /// The same three layers as rows of steps, the first at the top: a large mark is a note, and the step that is played is lit.
  /// (Each row has its own number of steps, so their notes drift against each other as the layers do.)
  static func rows(_ rings: [ArpRing], at: [Int], fresh: [Double], width: Double, height: Double, ink: Ink, in list: inout LightList) {
    let high = height / 3
    for (l, ring) in rings.prefix(3).enumerated() {
      let n = max(1, ring.steps), step = width / Double(n), y = high * (Double(l) + 0.5), w = max(3, step - min(5, step * 0.3)), h = max(6, min(high - 8, 34))
      for k in 0..<min(32, n) {
        let x = step * (Double(k) + 0.5), here = l < at.count && at[l] == k && ring.on
        guard ring.hit(k), ring.on else {
          list.dot(x, y, here ? 3.2 : 2, here ? ink.high : ink.panel.mix(ink.main, ring.on ? 0.42 : 0.2))
          continue
        }
        let heat = here && l < fresh.count ? fresh[l] : 0
        if heat > 0 { list.glow(x, y, h, ink.main, alpha: 0.6 * heat) }
        list.box(x: x - w / 2, y: y - h / 2, width: w, height: h, corner: min(w, h) * 0.3, colour(l, ink).mix(ink.hot, here ? max(0.5, heat) : 0))
      }
    }
  }
}
