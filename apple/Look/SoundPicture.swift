// The look of both apps – what a sound looks like: dots measured from its own sound (Core/include/glow_picture.h).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Time runs from the top down both sides, the left ear on the left; low tones are in the middle, high ones at the rim; a
// bigger dot is louder. What every sound has in common (half of the built-in sounds' mean) is taken off first: else
// they all look like one another.

import Foundation

/// A sound's loudness by ear, band and moment, 0 ... 1 and a little over.
struct SoundPicture: Equatable {
  static let bands = 24
  static let times = 48
  static let count = 2 * bands * times
  /// The seconds a picture tells, and how they lie on it: seconds = 2.6 * place ^ 1.8.
  static let seconds = 2.6
  static let curve = 1.8

  /// `[(ear * bands + band) * times + moment]`, ear 0 the left one.
  let ink: [Float]

  init?(_ ink: [Float]) {
    guard ink.count == SoundPicture.count else { return nil }
    self.ink = ink
  }

  /// For an effect, which is silent by itself, so that nothing can be measured of it: petals that turn as they go out. How many
  /// and how far they turn comes from its id, so each has its own, always the same.
  static func effect(_ id: String) -> SoundPicture {
    var h: UInt32 = 2_166_136_261
    for c in id.utf8 { h = (h ^ UInt32(c)) &* 16_777_619 }
    let petals = Double(2 + h % 4), turn = 0.5 + Double((h >> 8) % 5) * 0.4, rings = Double(3 + (h >> 16) % 4)
    var ink = [Float](repeating: 0, count: count)
    for ear in 0..<2 { for b in 0..<bands { for t in 0..<times {
      let out = Double(t) / Double(times - 1), round = Double(b) / Double(bands)
      let petal: Double = cos(2 * .pi * (petals * round + turn * out)), ring: Double = cos(2 * .pi * rings * out)
      let v: Double = petal * (0.75 + 0.25 * ring) * (1 - 0.6 * out)
      ink[(ear * bands + b) * times + t] = Float(max(0, v))
    } } }
    return SoundPicture(ink)!
  }

  /// The mean of some pictures: what they have in common.
  static func mean(of all: [SoundPicture]) -> [Float] {
    var m = [Float](repeating: 0, count: count)
    guard !all.isEmpty else { return m }
    for p in all { for i in 0..<count { m[i] += p.ink[i] } }
    return m.map { $0 / Float(all.count) }
  }

  /// This one with that turned down, so that what is its own stands out. `like`: brought to the strength another picture
  /// is brought to (one it will be compared with), else to its own.
  func own(without common: [Float], like: SoundPicture? = nil) -> SoundPicture {
    func less(_ v: [Float]) -> [Float] { (0..<SoundPicture.count).map { max(0, v[$0] - 0.5 * common[$0]) } }
    func top(_ v: [Float]) -> Float {
      let z = v.sorted()[Int(Double(SoundPicture.count) * 0.965)]
      return z > 0 ? z : 1
    }
    let mine = less(ink)
    let k = like.map { top(less($0.ink)) } ?? top(mine)
    return SoundPicture(mine.map { Float(pow(Double(min(1.12, $0 / k * 0.95)), 0.9)) })!
  }

  /// How loud it is at a place between the bands (0 ... 1, low to high) and the moments (0 ... 1).
  func value(ear: Int, band u: Double, time t: Double) -> Double {
    let x = min(1, max(0, u)) * Double(SoundPicture.bands - 1), y = min(1, max(0, t)) * Double(SoundPicture.times - 1)
    let i = Int(x), j = Int(y), i2 = min(i + 1, SoundPicture.bands - 1), j2 = min(j + 1, SoundPicture.times - 1)
    let a = x - Double(i), b = y - Double(j)
    func v(_ band: Int, _ time: Int) -> Double { Double(ink[(ear * SoundPicture.bands + band) * SoundPicture.times + time]) }
    return (v(i, j) * (1 - a) + v(i2, j) * a) * (1 - b) + (v(i, j2) * (1 - a) + v(i2, j2) * a) * b
  }

  /// The most of it between two places: a dot stands for all the bands and moments it lies over, and a pure tone or a
  /// short hit is one of them only.
  func most(ear: Int, bands u: ClosedRange<Double>, times t: ClosedRange<Double>) -> Double {
    func places(_ r: ClosedRange<Double>, _ n: Int) -> [Double] {
      let k = Double(n - 1), a = min(1, max(0, r.lowerBound)), b = min(1, max(0, r.upperBound)), i = Int((a * k).rounded(.up)), j = Int(b * k)
      return [a, b] + (i <= j ? (i...j).map { Double($0) / k } : [])
    }
    let us = places(u, SoundPicture.bands), ts = places(t, SoundPicture.times)
    var m = 0.0
    for x in us { for y in ts { m = max(m, value(ear: ear, band: x, time: y)) } }
    return m
  }

  /// A dot of the picture, in a circle of radius 1 about the middle.
  struct Dot: Equatable {
    let x: Double
    let y: Double
    let r: Double
    /// Which ring, 0 (the middle) ... 1 (the rim); which moment, 0 ... 1.
    let ring: Double
    let time: Double
    let value: Double
    /// It sounds at all (else it only marks its place).
    var on: Bool { value > 0.06 }

    /// This dot on its way to what it is in another picture, `t` of the way.
    func toward(_ o: Dot, _ t: Double) -> Dot { Dot(x: o.x, y: o.y, r: r + (o.r - r) * t, ring: o.ring, time: o.time, value: value + (o.value - value) * t) }
  }

  func dots(rings: Int, gain: Double = 1.1) -> [Dot] {
    let inner = 0.16, d = (1 - inner) / Double(rings), wide = 0.5 / Double(max(1, rings - 1))
    var out: [Dot] = []
    for i in 0..<rings {
      let r = inner + d * (Double(i) + 0.5), u = rings > 1 ? Double(i) / Double(rings - 1) : 0
      let n = max(4, Int((Double.pi * r / d).rounded())), long = 0.5 / Double(n)
      for ear in [1, 0] {
        for k in 0..<n {
          let t = (Double(k) + 0.5) / Double(n), th = Double.pi * t
          // (half the value right there, which keeps the picture's grain, half the most of what the dot stands for)
          let v = 0.5 * (value(ear: ear, band: u, time: t) + most(ear: ear, bands: (u - wide)...(u + wide), times: (t - long)...(t + long)))
          let q = d * 0.5 * max(0.1, pow(v, 1.25) * gain)
          out.append(Dot(x: (ear == 1 ? 1 : -1) * r * sin(th), y: -r * cos(th), r: min(q, d * 0.56), ring: u, time: t, value: v))
        }
      }
    }
    return out
  }

  /// How many rings a picture of this radius (in points) is told in: dots a finger's width can still tell apart.
  static func rings(radius: Double) -> Int { max(5, min(13, Int((radius / 5.2).rounded()))) }

  /// What it is like in two words, read from the picture as it was measured (before anything is turned down): how high
  /// its sound lies, and what a held note does.
  var character: String {
    let nb = SoundPicture.bands, nt = SoundPicture.times
    func second(_ j: Int) -> Double { SoundPicture.seconds * pow(Double(j) / Double(nt - 1), SoundPicture.curve) }
    // (ink is loudness over 48 dB: back to power, and how long each moment lasts)
    var level = [Double](repeating: 0, count: nt), band = [Double](repeating: 0, count: nb)
    for e in 0..<2 { for c in 0..<nb { for j in 0..<nt {
      let p = max(0, pow(10, Double(ink[(e * nb + c) * nt + j]) * 4.8) - 1)
      level[j] += p
      band[c] += p * (second(min(nt - 1, j + 1)) - second(max(0, j - 1)))
    } } }
    let all = band.reduce(0, +), most = level.max() ?? 0
    guard all > 0, most > 0 else { return "silent" }
    func under(_ p: Double) -> Double { 10 * log10((p + 1) / (most + 1)) }
    var height = 0.0, high = 0.0
    for c in 0..<nb {
      height += band[c] / all * Double(c)
      if c >= 14 { high += band[c] / all }
    }
    let starts = second(level.firstIndex { under($0) > -6 } ?? 0), ends = second(level.lastIndex { under($0) > -20 } ?? 0)
    let late = (0..<nt).filter { second($0) > 1.0 && second($0) < 1.35 }.map { under(level[$0]) }
    let held = late.isEmpty ? 0 : late.reduce(0, +) / Double(late.count)
    let tone = height < 5.5 ? "deep" : high > 0.5 || height > 14 ? "bright" : high < 0.045 ? "warm" : "clear"
    let shape = held < -20 ? "short" : starts > 0.09 ? "swelling" : held < -6.5 ? "fading" : ends > 1.9 ? "ringing" : "steady"
    return tone + ", " + shape
  }

  /// Where in a picture the sound is so many seconds after it started (over 1: past its end).
  static func place(seconds: Double) -> Double { pow(max(0, seconds) / SoundPicture.seconds, 1 / curve) }
}

/// Draws a sound's picture into a list of shapes.
enum PictureLight {
  /// At rest, matte; while it sounds, white-hot where the sound is now, lit behind it. `at`: where the sound is
  /// (SoundPicture.place), nil when it is silent. `swell`: a little larger under a pressing finger (1: as it is).
  static func draw(_ dots: [SoundPicture.Dot], in list: inout LightList, x: Double, y: Double, radius: Double, ink: Ink,
                   at: Double? = nil, swell: Double = 1, muted: Bool = false) {
    let lit = at.map { $0 < 1.05 } ?? false
    if lit, let at = at { list.glow(x, y, radius * 1.45, ink.main, alpha: 0.4 * (1 - at * 0.7)) }
    for d in dots {
      var c: RGB
      if !d.on {
        c = ink.faint
      } else if muted {
        c = ink.deep.mix(ink.rest, 0.35)
      } else {
        c = ink.rest.mix(ink.main, d.ring)
        if lit, let at = at {
          let behind = at - d.time
          if behind > -0.03 {
            c = behind < 0.06 ? ink.hot : behind < 0.17 ? ink.hot.mix(ink.main, 0.5) : ink.main.mix(ink.high, d.ring)
          }
        }
      }
      list.dot(x + d.x * radius * swell, y + d.y * radius * swell, d.r * radius, c)
    }
  }

  /// What another picture has more of than this one, in white over it: `with` is the same sound touched otherwise.
  /// `at`: where it is while it plays.
  static func compare(_ base: [SoundPicture.Dot], with: [SoundPicture.Dot], in list: inout LightList, x: Double, y: Double, radius: Double, ink: Ink,
                      at: Double? = nil) {
    func here(_ time: Double) -> Bool { at.map { abs($0 - time) < 0.035 } ?? false }
    if let at = at, at < 1.05 { list.glow(x, y, radius * 1.4, ink.main, alpha: 0.3 * (1 - at * 0.7)) }
    for (a, b) in zip(base, with) where b.r > a.r + 0.0045 && b.value > 0.08 {
      list.dot(x + b.x * radius, y + b.y * radius, b.r * radius, .white)
    }
    for a in base {
      let c = !a.on ? ink.faint : here(a.time) ? ink.hot : ink.rest.mix(ink.main, a.ring)
      list.dot(x + a.x * radius, y + a.y * radius, a.r * radius, c)
    }
  }
}
