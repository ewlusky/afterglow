// The look of both apps – a sound as a strand of light, and what each kind of effect visibly does to it: an echo leaves threads
// behind it, a crusher cuts it into steps, a gate lets only parts of it through. It is a drawing of what one hears, not a
// measurement. ATELIER's Modules page draws every player's sound this way as it goes through its effects.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/DeskTests.swift).

import Foundation

struct Strand {
  /// One line of it: how far it swings at a place (0 at the strand's beginning, about 1 at its end) and a time in seconds, about
  /// -1 to 1; not a number where there is nothing to see.
  struct Thread {
    var alpha: Double
    var width: Double
    var y: (_ x: Double, _ t: Double) -> Double
  }
  /// How much it glows round its line.
  var halo = 0.0
  var threads: [Thread]
  /// More are not told apart, and each costs time to draw.
  static let most = 6

  /// As it leaves its player: notes that run along it, as high as it is loud (0 to about 1), and a little life when it is silent.
  static func sound(_ seed: Int, loud: Double) -> Strand {
    let s = Double(seed), k = 30 + 10 * s
    return Strand(threads: [Thread(alpha: 1, width: 1) { x, t in
      let u = t * 0.42 - x * 1.15 - s * 0.37, n = floor(u), b = u - n
      let swell = min(1, b * 14) * exp(-b * 2.6) * (0.55 + 0.45 * chance(n + s * 9))
      return loud * swell * sin(k * x - t * 5 + n) + (0.03 + 0.07 * loud) * sin(5 * x - t * 1.4 + s)
    }])
  }

  /// What an effect does to it.
  enum Turn: String, CaseIterable {
    case echo, grain, hall, room, crush, weave, squeeze, hills, flange, gate, phase, cut, bite, gain, bend

    /// The words a module may use for itself. (The first that fits: a grain delay is more grain than delay.)
    private static let words: [(Turn, [String])] = [
      (.cut, ["punch", "stutter", "glitch"]), (.grain, ["grain", "granular"]), (.room, ["room"]), (.hall, ["reverb", "hall", "plate", "shimmer"]), (.echo, ["delay", "echo"]),
      (.crush, ["crush", "bit"]), (.weave, ["chorus", "ensemble", "doubler"]), (.squeeze, ["compress", "limit", "glue"]), (.flange, ["flang"]), (.phase, ["phas"]),
      (.gate, ["gate", "tremolo", "chop"]), (.bite, ["dist", "drive", "satur", "fuzz", "amp"]), (.hills, ["eq", "equal", "filter", "tone"]), (.gain, ["gain", "pan", "width", "utility", "level"])
    ]
    /// By what a module calls itself, else by what it says of itself: so one that comes later has a shape too.
    init(name: String, about: String) {
      func fit(_ s: String) -> Turn? {
        let all = s.lowercased().split { !$0.isLetter }
        return Turn.words.first { _, w in w.contains { x in all.contains { $0.hasPrefix(x) } } }?.0
      }
      self = fit(name) ?? fit(about) ?? .bend
    }
  }

  func through(_ turn: Turn) -> Strand {
    guard let one = threads.first else { return self }
    let f = one.y
    switch turn {
    case .echo:
      return also(0.1, (1...3).map { i in
        let d = Double(i)
        return Thread(alpha: pow(0.62, d), width: 0.8) { x, t in f(x + 0.11 * d, t) * (1 - 0.12 * d) + 0.10 * d }
      })
    case .grain:
      return also(0.3, (1...2).map { i in
        let d = Double(i)
        return Thread(alpha: 0.55 / d, width: 0.8) { x, t in
          let c = floor((x - t * 0.05) * 22 + d * 0.5)
          return Strand.chance(c + d * 31) > 0.5 ? f(2 * c / 22 - x + 0.1 * d, t) * 0.8 + (Strand.chance(c) - 0.5) * 1.3 : .nan
        }
      })
    case .hall:
      return also(1.1, (1...3).map { i in
        let d = Double(i)
        return Thread(alpha: 0.3 / d, width: 1.6) { x, t in f(x + 0.05 * d, t - 0.1 * d) * (1 + 0.45 * d) }
      })
    case .room: return also(0.6, [Thread(alpha: 0.34, width: 1.2) { x, t in f(x + 0.025, t) * -0.8 }, Thread(alpha: 0.17, width: 1.2) { x, t in f(x + 0.05, t) * 1.2 }])
    case .crush: return each { g in { x, t in (g(floor(x * 34) / 34, t) * 3.2).rounded() / 3.2 } }
    case .weave:
      return also(0.1, [-1.0, 1.0].map { d in Thread(alpha: 0.7, width: 0.9) { x, t in f(x + 0.012 * d, t) * 0.9 + 0.34 * d * sin(x * 9 + t * 1.3 + d * 1.6) } })
    case .squeeze:
      return each { g in { x, t in
        let y = g(x, t)
        return y < 0 ? -pow(-y, 0.42) * 0.62 : pow(y, 0.42) * 0.62
      } }
    case .hills:
      return each { g in { x, t in
        let s = sin(x * 13)
        return g(x, t) * (0.45 + s * s)
      } }
    case .flange: return also(0.1, [Thread(alpha: 0.75, width: 1) { x, t in f(x + 0.05 * sin(t * 0.9), t) * cos(x * 20 - t * 2) + 0.2 * sin(x * 6 - t) }])
    case .gate:
      return each { g in { x, t in
        let c = (x - t * 0.05) * 11
        return c - floor(c) < 0.55 ? g(x, t) * 1.1 : g(x, t) * 0      // (nothing stays nothing)
      } }
    case .phase: return also(0.1, [Thread(alpha: 0.7, width: 1) { x, t in 0.42 * sin(x * 12 - t * 1.6) - f(x, t) * 0.8 }])
    case .cut:
      return each { g in { x, t in
        let c = floor((x - t * 0.03) * 12)
        return g(x + Strand.chance(c) * 0.4, t) * (Strand.chance(c + 5) > 0.22 ? 1.15 : 0) + (Strand.chance(c + 2) - 0.5) * 0.5
      } }
    case .bite:
      return each { g in { x, t in
        let y = max(-0.72, min(0.72, g(x, t) * 3.2)), s = x * 46
        if g(x, t).isNaN { return .nan }        // (min and max would make a line of nothing)
        return y + (y < 0 ? -0.1 : 0.1) * (s - floor(s) - 0.5)
      } }
    case .gain:
      var s = each { g in { x, t in g(x, t) * 1.25 } }
      for i in s.threads.indices { s.threads[i].width *= 1.5 }
      s.halo += 0.15
      return s
    case .bend: return each { g in { x, t in g(x, t) * 0.9 + 0.22 * sin(x * 10 - t) } }
    }
  }
  func through(_ all: [Turn]) -> Strand { all.reduce(self) { $0.through($1) } }

  private func also(_ glow: Double, _ more: [Thread]) -> Strand { Strand(halo: min(2.4, halo + glow), threads: Array((threads + more).prefix(Strand.most))) }
  private func each(_ how: (@escaping (Double, Double) -> Double) -> (Double, Double) -> Double) -> Strand {
    var s = self
    for i in s.threads.indices { s.threads[i].y = how(threads[i].y) }
    return s
  }
  /// The same for the same number, from 0 to 1, with no pattern one sees.
  private static func chance(_ n: Double) -> Double {
    let v = sin(n * 127.1 + 3.7) * 43758.5
    return v - floor(v)
  }
}
