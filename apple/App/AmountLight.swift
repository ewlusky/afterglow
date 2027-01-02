// AFTERGLOW for the iPhone – how much each touch does to a sound, as a control that is drawn as the touch feels: a strike as bars
// that stand taller, pressing as a wedge that widens, gliding as a wave that swings further, sliding as dots that pile up,
// lifting as rings that spread. What is on runs from one of the player's two colours into the other.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/LookTests.swift).

import Foundation

enum AmountLight {
  static let room = 420
  /// The ends of the way, points from the sides.
  static let margin = 6.0

  static func colour(_ t: Double, _ ink: Ink) -> RGB { ink.far.mix(ink.high, t) }

  /// `at`: how far it is turned, `made`: where it stood when the sound was made, both 0 ... 1. `on`: it is the one turned last.
  static func draw(_ g: PadLight.Gesture, at v: Double, made: Double, ink: Ink, on: Bool, width w: Double, height h: Double, in list: inout LightList) {
    let long = max(1, w - 2 * margin), cy = h / 2 - 1, rest = Ink.ground.mix(ink.main, 0.3)
    func x(_ t: Double) -> Double { margin + long * t }
    func c(_ t: Double) -> RGB { t <= v ? colour(t, ink) : rest }
    switch g {
    case .strike:
      let n = max(2, Int(long / 11.7))
      for i in 0...n {
        let t = Double(i) / Double(n), high = 1 + 19 * pow(t, 1.15)
        list.string(x(t), cy + 10 - high, x(t), cy + 10, line: 4.4, c(t))
      }
    case .press:
      // (strips of whole points, so that no seam shows)
      for i in 0..<Int(long / 2) {
        let t = (2 * Double(i) + 1) / long, half = 1.5 + 10 * pow(t, 1.3)
        list.box(x: margin + 2 * Double(i), y: cy - half, width: 2, height: 2 * half, corner: 0, c(t))
      }
    case .glide:
      let n = 150
      func y(_ t: Double) -> Double { cy + (1 + 10 * pow(t, 1.1)) * sin(t * 58) }
      for i in 0..<n {
        let a = Double(i) / Double(n), b = Double(i + 1) / Double(n)
        list.string(x(a), y(a), x(b), y(b), line: 3, c((a + b) / 2))
      }
    case .slide:
      let n = max(2, Int(long / 11.7))
      for i in 0...n {
        let t = Double(i) / Double(n), up = 1 + Int((4 * t).rounded())
        for k in 0..<up { list.dot(x(t), cy + 11 - 5.4 * Double(k), k == up - 1 ? 2.25 : 1.5, c(t)) }
      }
    case .lift:
      let n = max(2, Int(long / 22))
      for i in 0...n {
        let t = Double(i) / Double(n), r = 3 + 8.5 * t, m = x(t) - 0.6 * r
        func p(_ k: Int) -> (Double, Double) { let a = -1.05 + 2.1 * Double(k) / 6; return (m + r * cos(a), cy + r * sin(a)) }
        for k in 0..<6 { list.string(p(k).0, p(k).1, p(k + 1).0, p(k + 1).1, line: 2.6, c(t)) }
      }
    }
    if abs(made - v) > 0.03 { list.string(x(made), cy + 16, x(made), cy + 19, line: 2, Ink.dim) }
    if on { list.glow(x(v), cy, 28, ink.high, alpha: 0.35) }
    list.box(x: x(v) - 4.5, y: cy - 15, width: 9, height: 30, corner: 4.5, Ink.cream)
  }
}
