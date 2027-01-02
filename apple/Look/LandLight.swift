// The look of both apps – the land of a sound while it is played: across is pitch, low at the left, a place for every key; back is time,
// now in front. Warm light is the sound, an octave a colour; cool light is what a hand adds to it, each touch in its own.
// Heard by Core/glow_land.c, which plays what the player plays and leaves out a touch.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/LandTests.swift).

import Foundation
import GlowKit

enum LandColour {
  /// An octave each, from the land's left edge up.
  static let warm = [0x7B52F5, 0xB04BE8, 0xF0509A, 0xFF6B5B, 0xFF9A3D, 0xFFC94F, 0xFFE08A, 0xFFF0C4, 0xFFF8E4].map { RGB($0) }
  /// The five touches: strike, press, glide, slide, lift.
  static let cool = [0xD6F7FF, 0x3AD8FF, 0x5C93FF, 0x3FF0B4, 0xBDFF6E].map { RGB($0) }
  /// What is far away; the land's own ground, near and far; letters on light; letters on the dark; what can be dragged.
  static let haze = RGB(0x5B2A86), near = RGB(0x100726), far = RGB(0x341454), night = RGB(0x150A33), cream = RGB(0xFFF1DE), amber = RGB(0xF7C14A)
  /// The sky from its top down to the horizon, and the floor from there to the front.
  static let sky: [(at: Double, colour: RGB)] = [(0, RGB(0x120735)), (0.4, RGB(0x33126A)), (0.74, RGB(0x8A2A8C)), (0.94, RGB(0xE5527F)), (1, RGB(0xFF9262))]
  static let floor = (RGB(0x3A1358), RGB(0x10072A)), page = RGB(0x120829)

  static func at(octave o: Double) -> RGB {
    let u = min(Double(warm.count) - 1.001, max(0, o)), i = Int(u)
    return warm[i].mix(warm[i + 1], u - Double(i))
  }
  static func of(note n: Double) -> RGB { at(octave: (n - Double(GlowLand.low)) / 12) }
}

/// What the keys are coloured by.
enum KeyColours: String, Codable, CaseIterable {
  /// The player's own colour, as its pads; each octave its own, as in the land; the home note stands out; every note its own; one for all.
  case player, octave, roots, rainbow, one

  static let plain = RGB(0xB65CF0), root = RGB(0xFFC94F)
  /// nil: as the player is.
  func colour(_ note: Int, home: Int) -> RGB? {
    switch self {
    case .player: return nil
    case .octave: return LandColour.of(note: Double(note))
    case .roots: return (note - home) % 12 == 0 ? KeyColours.root : KeyColours.plain
    case .rainbow: return KeyColours.hue(Double((note % 12 + 12) % 12) * 30 + 330)
    case .one: return KeyColours.plain
    }
  }
  /// A full colour of this hue, in degrees.
  static func hue(_ h: Double, saturation s: Double = 0.85, light l: Double = 0.6) -> RGB {
    func f(_ n: Double) -> Double {
      let k = (n + h / 30).truncatingRemainder(dividingBy: 12)
      return l - s * min(l, 1 - l) * max(-1, min(k - 3, 9 - k, 1))
    }
    return RGB(r: f(0), g: f(8), b: f(4))
  }
}

/// Where everything of the land is, points from its view's top left.
struct LandLayout: Equatable {
  let width: Double, height: Double
  /// The land's sides; where time goes away to, and where now is.
  let left: Double, right: Double
  let back: Double, front: Double
  /// How high it can stand in front.
  let tall: Double
  /// Under this is room for the pitch's names.
  static let foot = 30.0

  init(width: Double, height: Double) {
    (self.width, self.height) = (width, height)
    let small = width < 620
    left = small ? 6 : 14
    right = width - (small ? 6 : 48)
    front = max(40, height - LandLayout.foot)
    back = front * (height < 260 ? 0.56 : 0.5)
    tall = front * 0.52
  }

  /// How near a row is that is so many rows old: 1 in front, 0 at the back.
  static func near(_ age: Double) -> Double {
    let e = 1 / (1 + Double(LandPicture.deep) * 0.105)
    return (1 / (1 + age * 0.105) - e) / (1 - e)
  }
  func y(_ k: Double) -> Double { back + (front - back) * k }
  /// Across, u 0 ... 1 from its left edge.
  func x(_ u: Double, _ k: Double = 1) -> Double { left + (right - left) * (0.5 + (u - 0.5) * (0.64 + 0.36 * k)) }
  func x(note n: Double) -> Double { x((n - Double(GlowLand.low)) / Double(12 * GlowLand.octaves)) }
  func note(at x: Double) -> Double { Double(GlowLand.low) + Double(12 * GlowLand.octaves) * (x - left) / max(1, right - left) }
  /// Its three knobs hang in the sky: between these heights, higher is more.
  var sky: (high: Double, low: Double) { (max(24, skyRadius + 4) + (narrow ? 42 : 0), back + 2) }
  /// The name of the sound stands over them, and their words under them: there is no room beside.
  var narrow: Bool { width < 800 }
  var skyRadius: Double { min(32, max(17, front * 0.115)) }
  /// (where there is room the name of the sound is at their left)
  func skyX(_ i: Int) -> Double { left + (right - left) * (narrow ? [0.16, 0.48, 0.8][i] : [0.42, 0.63, 0.83][i]) }
  func skyY(_ v: Double) -> Double { sky.low + (sky.high - sky.low) * min(1, max(0, v)) }
}

/// The land as it is seen: now in front, and the last seconds behind it. Time stands still while nothing sounds.
struct LandPicture {
  static let deep = 30, perSecond = 11.0
  private(set) var front = GlowLand.Row()
  /// The newest first.
  private(set) var rows = [GlowLand.Row](repeating: GlowLand.Row(), count: LandPicture.deep)
  /// How far the newest row is on its way to the next place.
  private(set) var part = 0.0
  private var silent = 9.0
  private var moving = 0.0

  /// Where in the land a touch does the most now: how far across 0 ... 1, how high the land is there, how clearly it is said 0 ... 1.
  struct Flag: Equatable {
    var at = 0.0
    var high = 0.0
    var seen = 0.0
  }
  private(set) var flags = [Flag](repeating: Flag(), count: GlowLand.touches)

  /// The sound before anybody played it.
  mutating func lay(_ portrait: [GlowLand.Row]) {
    guard portrait.count == LandPicture.deep else { return }
    rows = portrait
    front = portrait[0]
    (silent, moving, part) = (9, 0, 0)
    flags = [Flag](repeating: Flag(), count: GlowLand.touches)
  }

  /// The next picture, `dt` seconds after the last one. `top`: how high it is.
  mutating func step(_ now: GlowLand.Row, top: Double, dt: Double) {
    // (what was laid stays until something is played)
    if top <= 0.004, moving < 0.02, silent > 0.5 { return hush(dt) }
    front = now
    silent = top > 0.03 ? 0 : silent + dt
    moving += ((silent < 0.5 ? 1 : 0) - moving) * min(1, dt * 5)
    part += dt * LandPicture.perSecond * moving
    while part >= 1 {
      part -= 1
      rows.removeLast()
      rows.insert(front, at: 0)
    }
    hush(dt)
  }

  private mutating func hush(_ dt: Double) {
    let quick = min(1, 0.16 * dt * 60), slow = min(1, 0.12 * dt * 60), last = GlowLand.columns - 1
    for t in flags.indices {
      var most = 0.0, at = 0
      if silent < 0.5 {
        for c in 0...last where front.who[c] == t + 1 {
          let d = Double(front.high[c] - front.less[c])
          if d > most { (most, at) = (d, c) }
        }
      }
      let want = most > 0.07, u = Double(at) / Double(last)
      if want { flags[t].at = flags[t].seen < 0.05 ? u : flags[t].at + (u - flags[t].at) * slow }
      flags[t].high += (Double(front.high[min(last, Int((flags[t].at * Double(last)).rounded()))]) - flags[t].high) * min(1, 0.3 * dt * 60)
      flags[t].seen += ((want ? 1 : 0) - flags[t].seen) * quick
      if flags[t].seen < 0.01, !want { flags[t].seen = 0 }
    }
  }

  /// Nothing in it moves.
  var still: Bool { silent > 0.5 && moving < 0.02 && flags.allSatisfy { $0.seen == 0 } }
}

enum LandLight {
  /// Four pieces a column and row at most, and the lights.
  static let room = 4 * GlowLand.columns * (LandPicture.deep + 1) / 2 + 2400

  static func draw(_ p: LandPicture, _ l: LandLayout, in list: inout LightList) {
    for d in stride(from: LandPicture.deep - 1, through: -1, by: -1) {
      let age = d < 0 ? 0 : Double(d) + p.part
      guard age < Double(LandPicture.deep) - 0.5 else { continue }
      row(d < 0 ? p.front : p.rows[d], age: age, l, in: &list)
    }
  }

  private static func row(_ r: GlowLand.Row, age: Double, _ l: LandLayout, in list: inout LightList) {
    let k = LandLayout.near(age), y = l.y(k), up = l.tall * (0.34 + 0.66 * k), seen = min(1, (Double(LandPicture.deep) - age) / 5)
    let ground = LandColour.near.mix(LandColour.far, 1 - k), dark = min(1, 0.72 * (1 - k)), last = GlowLand.columns - 1
    let thick = 1.1 + 1.3 * k, foot = y + 2
    // (far away two columns are one: they would be as narrow as a line)
    let step = k < 0.3 ? 2 : 1
    var c = 0
    while c < last {
      var e = min(last, c + step)
      // (where nothing stands the ground goes on in one piece, as far as its colour does)
      if r.high[c] < 0.004 { while e < last, e - c < 9, r.high[e] < 0.004 { e += 1 } }
      let u0 = Double(c) / Double(last), u1 = Double(e) / Double(last), x0 = l.x(u0, k), x1 = l.x(u1, k)
      let h0 = Double(r.high[c]), h1 = Double(r.high[e]), b0 = Double(r.less[c]), b1 = Double(r.less[e])
      let own = LandColour.at(octave: Double(GlowLand.octaves) * (u0 + u1) / 2).mix(LandColour.haze, dark)
      let who = Int(r.who[c]), more = max(h0 - b0, h1 - b1)
      let body = ground.mix(own, (0.1 + 0.3 * k) * min(1, 2.5 * max(h0, h1)))
      if who > 0, who <= LandColour.cool.count, more > 0.018 {
        // what the hand adds: from where the land would be without it up to where it is
        let cool = LandColour.cool[who - 1]
        list.paper(x0, y - up * h0, x1, y - up * h1, foot: foot, ground.mix(cool, 0.2 + 0.4 * k), shade: 0.35, alpha: seen)
        list.paper(x0, y - up * b0, x1, y - up * b1, foot: foot, body, shade: 0.7)
        if more > 0.045 {
          list.string(x0, y - up * h0, x1, y - up * h1, line: 1.3 + 1.7 * k, cool.mix(.white, 0.35).mix(LandColour.haze, 0.5 * dark), alpha: seen)
        } else { list.string(x0, y - up * h0, x1, y - up * h1, line: thick, own, alpha: seen) }
      } else {
        list.paper(x0, y - up * h0, x1, y - up * h1, foot: foot, body, shade: 0.7, alpha: seen)
        list.string(x0, y - up * h0, x1, y - up * h1, line: thick, own, alpha: seen)
      }
      c = e
    }
  }

  /// The pitch's marks under it: a tick for each C, and which part of it the keys have.
  static func ruler(_ l: LandLayout, keys: ClosedRange<Int>?, in list: inout LightList) {
    let y = l.front + 8
    for n in stride(from: 36, through: 120, by: 12) {
      list.box(x: l.x(note: Double(n)) - 1, y: y - 3, width: 2, height: 9, corner: 1, LandColour.of(note: Double(n)))
    }
    guard let keys = keys else { return }
    let a = Double(max(GlowLand.low, keys.lowerBound)), b = Double(min(GlowLand.low + 12 * GlowLand.octaves, keys.upperBound))
    guard b > a else { return }
    for i in 0..<12 {
      let n0 = a + (b - a) * Double(i) / 12, n1 = a + (b - a) * Double(i + 1) / 12
      list.box(x: l.x(note: n0), y: y + 15, width: l.x(note: n1) - l.x(note: n0) + 0.5, height: 3, corner: 0, LandColour.of(note: (n0 + n1) / 2))
    }
  }

  /// A note that is held: a ray that stands in the land where it is, and a finger's own light when one is on it.
  static func ray(_ l: LandLayout, pitch: Double, in list: inout LightList) {
    let x = l.x(note: pitch), c = LandColour.of(note: pitch)
    guard x > l.left - 2, x < l.right + 2 else { return }
    for i in 0..<6 {
      let y0 = l.front - l.tall * Double(i + 1) / 6
      list.box(x: x - 1.5, y: y0, width: 3, height: l.tall / 6, corner: 0, c.mix(.white, 0.4), alpha: 0.5 * (1 - Double(i) / 6))
    }
  }
  static func finger(x: Double, y: Double, press: Double, pitch: Double, in list: inout LightList) {
    let c = LandColour.of(note: pitch), r = 30 + 70 * press
    list.glow(x, y, r * 1.5, c, alpha: 0.7)
    list.glow(x, y, r, c.mix(.white, 0.5), alpha: 0.9)
    list.dot(x, y, 5 + 6 * press, .white, alpha: 0.95)
  }
}

/// What each touch did in the last seconds: one line for each, up to where it can go.
struct TouchTraces {
  static let length = 150, perSecond = 50.0
  private(set) var of = [[Float]](repeating: [Float](repeating: 0, count: TouchTraces.length), count: GlowLand.touches)
  private(set) var now = [Double](repeating: 0, count: GlowLand.touches)
  private var part = 0.0
  /// Seconds since the last note began; how many were held.
  private var since = 9.0
  private var held = 0
  private var struck = 0.0

  /// `hand`: what it does now (GlowLand.hand).
  mutating func step(_ hand: [Double], held n: Int, dt: Double) {
    guard hand.count == GlowLand.touches else { return }
    if n > held || (n > 0 && hand[0] > struck + 0.05) { since = 0 }
    (held, struck) = (n, n > 0 ? hand[0] : 0)
    since += dt
    // (a strike is a moment, a lift is one; a glide of an octave is all of it)
    let want: [Double] = [n > 0 ? hand[0] * exp(-since * 1.6) : 0, hand[1], min(1, max(-1, hand[2] / 7)), hand[3], hand[4]]
    for t in want.indices {
      now[t] += (want[t] - now[t]) * (t == 0 && want[t] > now[t] ? 1 : 1 - pow(0.55, dt * 60))
      if abs(now[t]) < 0.004, want[t] == 0 { now[t] = 0 }
    }
    part += dt * TouchTraces.perSecond
    while part >= 1 {
      part -= 1
      for t in of.indices {
        of[t].removeFirst()
        of[t].append(Float(now[t]))
      }
    }
  }
  var still: Bool { now.allSatisfy { $0 == 0 } && of.allSatisfy { $0.allSatisfy { abs($0) < 0.004 } } }
}

/// Where the parts of one touch's cell are, points.
struct TouchCell: Equatable {
  let x: Double, y: Double, width: Double, height: Double
  /// It has room for its words beside the finger; else they stand over each other.
  var roomy: Bool { width >= 172 }
  /// Where its line may be: under its words, left of the bead.
  var top: Double { y + (roomy ? 44 : 60) }
  var base: Double { y + height - 12 }
  var right: Double { x + width - 19 }
  /// The bead's height, v 0 ... 1.
  func bead(_ v: Double) -> Double { base - (base - top) * min(1, max(0, v)) }

  static func row(_ n: Int, width: Double, height: Double, gap: Double = 6) -> [TouchCell] {
    let w = (width - gap * Double(n - 1)) / Double(max(1, n))
    return (0..<n).map { TouchCell(x: Double($0) * (w + gap), y: 0, width: w, height: height) }
  }

  static let room = 5 * (2 * TouchTraces.length + 60)

  /// The cell and its line. `touch`: its place among the five. `limit`: where its bead stands, 0 ... 1.
  func draw(_ traces: TouchTraces, touch t: Int, limit: Double, in list: inout LightList) {
    let c = LandColour.cool[t], now = min(1, abs(traces.now[t])), both = t == 2 || t == 3, line = traces.of[t], n = line.count
    let fill = RGB(0x180C36).mix(c, 0.07 + 0.16 * now)
    list.box(x: x, y: y, width: width, height: height, corner: 12, LandColour.page.mix(c, 0.38 + 0.62 * now))
    list.box(x: x + 1.5, y: y + 1.5, width: width - 3, height: height - 3, corner: 10.5, fill)
    let roof = bead(limit), all = base - roof, zero = both ? base - all / 2 : base, x0 = x + 6
    func at(_ k: Int) -> Double { both ? zero - Double(line[k]) * all / 2 : base - Double(line[k]) * all }
    let dx = (right - x0) / Double(n - 1)
    // (silent stretches are one piece)
    var k = 0
    while k < n - 1 {
      var e = k + 1
      if abs(line[k]) < 0.004 { while e < n - 1, abs(line[e]) < 0.004 { e += 1 } }
      let u = Double(k) / Double(n - 1), xa = x0 + dx * Double(k), xb = x0 + dx * Double(e), ya = at(k), yb = at(e)
      if abs(ya - zero) > 0.7 || abs(yb - zero) > 0.7 {
        let high = min(ya, yb), low = max(ya, yb)
        if low <= zero { list.paper(xa, ya, xb, yb, foot: zero, fill.mix(c, 0.55 * u), shade: 0) } else { list.box(x: xa, y: min(zero, high), width: dx, height: max(0.5, low - min(zero, high)), corner: 0, fill.mix(c, 0.55 * u)) }
      }
      list.string(xa, ya, xb, yb, line: 2, fill.mix(c.mix(.white, 0.5 * u), 0.15 + 0.85 * u))
      k = e
    }
    // how far it can go
    var dash = x0 + 6
    // (up to where the bead says how much)
    while dash < right - 58 {
      list.box(x: dash, y: roof - 0.75, width: 5, height: 1.5, corner: 0.7, fill.mix(c, 0.55))
      if both { list.box(x: dash, y: base - 0.75, width: 5, height: 1.5, corner: 0.7, fill.mix(c, 0.55)) }
      dash += 10
    }
  }
}
