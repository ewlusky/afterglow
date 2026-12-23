// The look of both apps – the stage: who plays where, and the floor that lights up under whoever sounds.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// A mixer to look at instead of to read: every player has a place of its own; sideways from its middle is where it is heard
// between the ears, and the closer it stands (lower, and larger) the louder it is. Nothing of Apple's here.

import Foundation

/// Where everything on the stage stands, for a stage so wide and high (points).
struct StagePlan: Equatable {
  static let seats = 3, players = 4
  var width = 1093.0
  var height = 290.0

  /// A player's place: the middle of its ring, the ring's radius, and where it touches the floor.
  struct Place: Equatable {
    var x: Double
    var y: Double
    var radius: Double
    var floor: Double
  }

  /// The largest a ring comes to (its instrument all the way up): the keys, in the middle, a little larger.
  private func most(_ t: Int) -> Double {
    let r = min(height * 0.415, width / 3 * 0.33)
    return t == 3 ? r * 0.46 : t == 1 ? r * 1.08 : r
  }

  /// The middle of a player's place. The fourth stands at the back, between the keys and the right pad.
  func middle(_ t: Int) -> Double { t == 3 ? width * 0.682 : width * (0.5 + 0.34 * Double(min(2, max(0, t)) - 1)) }
  /// How far to a side all of one ear is.
  func side(_ t: Int) -> Double { t == 3 ? width * 0.035 : min(width * 0.075, width * 0.16 - most(0) * 1.03 - 2) }

  func place(_ t: Int, level: Double, pan: Double) -> Place {
    let l = min(1, max(0, level)), p = min(1, max(-1, pan)), big = most(t), r = big * (0.6 + 0.4 * l)
    // (its foot moves over the floor from the back to the front)
    let back = t == 3 ? height * 0.44 : height * 0.8, front = t == 3 ? height * 0.6 : height * 0.985
    let floor = back + (front - back) * l
    return Place(x: middle(t) + side(t) * p, y: floor - r * 1.12, radius: r, floor: floor)
  }

  /// The player under a place, the ones in front first; nil: the floor.
  func player(_ x: Double, _ y: Double, places: [Place]) -> Int? {
    let order = places.indices.sorted { places[$0].floor > places[$1].floor }
    return order.first { t in
      let p = places[t], reach = max(30, p.radius * 1.12)
      return hypot(x - p.x, y - p.y) <= reach
    }
  }

  /// What a drag from a player's place comes to: its level and its place between the ears. The middle holds it a little.
  func moved(_ t: Int, dx: Double, dy: Double, level: Double, pan: Double) -> (level: Double, pan: Double) {
    let travel = max(90, height * 0.45)
    let p = min(1, max(-1, pan + dx / side(t) * 0.5))
    return (min(1, max(0, level + dy / travel)), abs(p) < 0.08 ? 0 : p)
  }

  /// How a mix is said: "a little left, 80 %".
  static func said(level: Double, pan: Double) -> String {
    let much = abs(pan) < 0.01 ? "in the middle" : (abs(pan) < 0.34 ? "a little " : abs(pan) > 0.96 ? "all " : "") + (pan < 0 ? "left" : "right")
    return "\(Int((level * 100).rounded())) %, " + much
  }
}

enum StageLight {
  /// The most shapes: the floor, and four players of a picture and a ring.
  static let room = 900 + 4 * (900 + 200)
  static let rest = RGB(0x3A3542)

  struct Light {
    var place: StagePlan.Place
    var ink: Ink
    /// How strongly it sounds now, 0 ... 1.
    var on: Double
  }

  /// The floor in dots, larger and wider apart towards the front; light falls on it from whoever sounds.
  static func floor(_ plan: StagePlan, _ lights: [Light], in list: inout LightList, at o: (x: Double, y: Double) = (0, 0)) {
    let rows = 17, top = plan.height * 0.42, bottom = plan.height
    for j in 0...rows {
      let u = pow(Double(j) / Double(rows), 1.45), y = top + (bottom - top) * u, s = 0.42 + 0.58 * u, step = 33 * s
      let n = Int(plan.width / 2 / step)
      for i in -n...n {
        let x = plan.width / 2 + Double(i) * step
        // (not through a player: it stands in front of what is behind it)
        if lights.contains(where: { hypot(x - $0.place.x, y - $0.place.y) < $0.place.radius + 9 }) { continue }
        var best = 0.0, whose: Ink?
        for l in lights where l.on > 0.01 {
          let d = hypot((x - l.place.x) / (l.place.radius * 1.55), (y - l.place.floor) / (l.place.radius * 0.6)), v = l.on * exp(-d * d * 1.1)
          if v > best {
            best = v
            whose = l.ink
          }
        }
        let c = whose.map { best < 0.06 ? rest : rest.mix($0.main, min(1, best * 1.3)).mix($0.hot, max(0, best - 0.62)) } ?? rest
        list.dot(o.x + x, o.y + y, 1.7 * s * (1 + 2.5 * best), c)
      }
    }
  }
}
