// The look of both apps – what an effect does, told by a line drawing: a bird on a fence that ends where the filter
// cuts, frogs on lily pads that repeat what the first one says, a cat that calls in a room. Every knob moves the part of the drawing it
// stands for, so that the drawing can be read, and it lives only while the effect is on: the one that calls does so when
// something is played. Nothing flashes.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here.

import Foundation

enum EffectScene {
  /// The most shapes a scene is made of.
  static let room = 4200

  struct Now {
    /// The effect's number in the engine (Effects), and its three knobs, 0 ... 1.
    var kind = 0
    var x = 0.5
    var y = 0.5
    var z = 0.5
    /// How far it is on, 0 ... 1.
    var on = 0.0
    /// Seconds that it has been on; it stands still while it is off.
    var time = 0.0
    /// How far what has a speed of its own has come (`pace`, added up as the seconds went by), so that another speed goes on from
    /// where it is and nothing jumps.
    var gone = 0.0
    /// Seconds since something was last played into it (many: nothing was).
    var called = 60.0
    var ink = Ink.bone
  }

  /// How much further `gone` gets in a second with the second knob there: the filter's wobble, the wind, the record.
  static func pace(_ kind: Int, _ y: Double) -> Double {
    switch kind {
    case 3: return 0.25 + 0.9 * y
    case 11: return 0.035 + 0.13 * y
    case 12: return 0.3 + 0.6 * y
    default: return 0
    }
  }

  /// Into a field of this size, `margin` away from its edges.
  static func draw(_ s: Now, width: Double, height: Double, margin: Double, in list: inout LightList) {
    var p = Pen(cx: width / 2, cy: height / 2, hw: max(1, width / 2 - margin), hh: max(1, height / 2 - margin), ink: s.ink, on: s.on)
    swap(&p.list, &list)
    p.list.glow(p.cx, p.cy, max(width, height) * 0.62, s.ink.deep, alpha: 0.5 + 0.4 * s.on)
    switch s.kind {
    case 0...3: fence(s, &p)
    case 4, 5: stairs(s, &p)
    case 6, 7: press(s, &p)
    case 8: pond(s, &p)
    case 9: cassette(s, &p)
    case 10: frogs(s, &p)
    case 11: dandelion(s, &p)
    case 12: moon(s, &p)
    default: cat(s, &p)
    }
    swap(&p.list, &list)
  }

  typealias Spot = (x: Double, y: Double)

  /// Draws lines of light: a place on the field is -1 ... 1 across and down, a figure is as large as `k` says.
  struct Pen {
    let cx: Double, cy: Double, hw: Double, hh: Double
    let ink: Ink
    let on: Double
    var list = LightList(room: 0)
    var k: Double { min(hw, hh) }
    /// A line's width, points.
    var thick: Double { max(1.6, min(3, k * 0.017)) }

    init(cx: Double, cy: Double, hw: Double, hh: Double, ink: Ink, on: Double) {
      (self.cx, self.cy, self.hw, self.hh, self.ink, self.on) = (cx, cy, hw, hh, ink, on)
    }

    func at(_ x: Double, _ y: Double) -> Spot { (cx + x * hw, cy + y * hh) }

    // what is quiet, what the effect is, who lives in it: each darker while it is off
    var quiet: RGB { tone(ink.rest) }
    var main: RGB { tone(ink.main) }
    var cream: RGB { tone(Ink.cream) }
    func tone(_ c: RGB) -> RGB { Ink.board.mix(c, 0.5 + 0.5 * on) }

    /// (a fainter line is a darker one: see-through pieces would show where they meet)
    mutating func line(_ a: Spot, _ b: Spot, _ c: RGB, _ w: Double? = nil, alpha: Double = 1) { list.string(a.x, a.y, b.x, b.y, line: w ?? thick, alpha < 1 ? Ink.board.mix(ink.deep, 0.35).mix(c, max(0, alpha)) : c) }

    mutating func path(_ all: [Spot], _ c: RGB, _ w: Double? = nil, alpha: Double = 1, closed: Bool = false) {
      guard all.count > 1 else { return }
      for i in 1..<all.count { line(all[i - 1], all[i], c, w, alpha: alpha) }
      if closed { line(all[all.count - 1], all[0], c, w, alpha: alpha) }
    }

    /// Part of an ellipse, from one angle to another (0: right, a quarter: down), in turns.
    mutating func arc(_ m: Spot, _ rx: Double, _ ry: Double, _ from: Double, _ to: Double, _ n: Int, _ c: RGB, _ w: Double? = nil, alpha: Double = 1) {
      path((0...n).map { i in
        let a = 2 * Double.pi * (from + (to - from) * Double(i) / Double(n))
        return (m.x + rx * cos(a), m.y + ry * sin(a))
      }, c, w, alpha: alpha)
    }

    mutating func eye(_ m: Spot, _ r: Double, shut: Bool, _ c: RGB) {
      if shut { arc(m, r * 1.3, r * 0.9, 0.04, 0.46, 3, c, thick * 0.8) } else { list.dot(m.x, m.y, r, c) }
    }
  }

  /// A number of its own for each of many, 0 ... 1, always the same.
  static func own(_ i: Int, _ salt: Int) -> Double {
    let v = sin(Double(i) * 127.1 + Double(salt) * 311.7) * 43758.5453
    return v - v.rounded(.down)
  }

  /// How far a mouth is open, so long after it began to call: open and shut within half a second.
  static func mouth(_ seconds: Double) -> Double { seconds < 0 || seconds > 0.5 ? 0 : pow(sin(Double.pi * seconds / 0.5), 0.7) }
  /// Everybody blinks, now and then.
  private static func blinks(_ t: Double, _ i: Int = 0) -> Bool { let u = (t + own(i, 9) * 4).truncatingRemainder(dividingBy: 4.3); return u > 4.12 }

  // MARK: the filters: a fence, as long as what they let through

  private static func fence(_ s: Now, _ p: inout Pen) {
    let n = 15, foot = 0.8, high = s.kind == 2 || (s.kind == 0 && s.x > 0.5)
    var cut = s.kind == 0 ? (high ? 2 * s.x - 1 : 2 * s.x) : s.x
    if s.kind == 3 { cut = min(1, max(0, cut + 0.32 * s.z * sin(2 * Double.pi * s.gone))) }
    let peak = s.kind == 3 ? 0.35 : s.y, bite = s.kind == 3 ? 0 : s.z, w = p.hw * 2 / Double(n) * 0.32
    // (how far through a slat is: past the cut they sink into the ground)
    func stands(_ u: Double) -> Double { min(1, max(0, 1 - (high ? cut - u : u - cut) / 0.16)) }
    func top(_ u: Double) -> Double { foot - (0.1 + 0.62 * stands(u) + 0.5 * peak * exp(-pow((u - cut) / 0.055, 2)) * (stands(u) > 0 ? 1 : 0)) }
    p.line(p.at(-1, 0.62), p.at(1, 0.62), p.quiet, alpha: 0.6)
    p.line(p.at(-1, foot), p.at(1, foot), p.quiet)
    for i in 0..<n {
      let u = (Double(i) + 0.5) / Double(n), k = stands(u), m = p.at(2 * u - 1, top(u)), b = p.at(2 * u - 1, foot), c = p.quiet.mix(p.main, k)
      let lean = bite * w * 1.1 * (i % 2 == 0 ? 1 : -1), tip = m.y - w * (0.9 + 1.4 * bite)
      p.path([(b.x - w, b.y), (m.x - w, m.y), (m.x + lean, tip), (m.x + w, m.y), (b.x + w, b.y)], c, alpha: 0.35 + 0.65 * k)
    }
    // (the bird sits on the last slat that stands, and goes to the next one in a small hop)
    let held = min(Double(n - 1), max(0, cut * Double(n) + (high ? 0 : -1))), last = held.rounded(.down), hop = mouth(s.called)
    let over = min(1, max(0, (held - last - 0.2) / 0.6)), e = over * over * (3 - 2 * over)
    func perch(_ i: Double) -> Spot { let u = (min(Double(n - 1), i) + 0.5) / Double(n); return p.at(2 * u - 1, top(u)) }
    let here = perch(last), next = perch(last + 1)
    let at: Spot = (here.x + (next.x - here.x) * e, here.y + (next.y - here.y) * e - p.k * 0.05 * sin(Double.pi * e))
    bird((at.x, at.y - w * (0.9 + 1.4 * bite) - p.k * 0.05 * hop), p.k * 0.12, faces: high ? 1 : -1, open: hop, shut: blinks(s.time), &p)
  }

  private static func bird(_ f: Spot, _ r: Double, faces d: Double, open: Double, shut: Bool, _ p: inout Pen) {
    let m: Spot = (f.x, f.y - r * 1.35)
    p.line((f.x - r * 0.25, f.y), (f.x - r * 0.2, m.y + r * 0.8), p.cream)
    p.line((f.x + r * 0.25, f.y), (f.x + r * 0.2, m.y + r * 0.8), p.cream)
    p.list.dot(m.x, m.y, r, Ink.board)
    p.list.ring(m.x, m.y, r, line: p.thick, p.cream)
    for t in [0.0, 0.32] { p.line((m.x - d * r * 0.95, m.y - r * 0.1 + r * t), (m.x - d * r * 1.5, m.y - r * 0.5 + r * t), p.cream) }
    p.arc((m.x - d * r * 0.25, m.y + r * 0.1), r * 0.42, r * 0.34, 0, 0.5, 5, p.main)
    p.path([(m.x + d * r * 0.98, m.y - r * 0.3), (m.x + d * r * 1.65, m.y - r * (0.12 + 0.4 * open)), (m.x + d * r * 1.02, m.y - r * 0.08)], p.main, p.thick * 1.5, closed: true)
    if open > 0.05 { p.line((m.x + d * r * 1.0, m.y), (m.x + d * r * 1.5, m.y + r * 0.35 * open), p.main) }
    p.eye((m.x + d * r * 0.42, m.y - r * 0.35), r * 0.14, shut: shut, p.cream)
  }

  // MARK: the crushers: a hill made of steps, and a snail that has to climb them

  private static func stairs(_ s: Now, _ p: inout Pen) {
    let n = Int((26 - 20 * s.z).rounded()), levels = (14 - 12 * s.x).rounded(), foot = 0.8, low = s.kind == 4
    func step(_ i: Int) -> Double { (exp(-pow(((Double(i) + 0.5) / Double(n) - 0.5) / 0.24, 2)) * levels).rounded() / levels }
    func y(_ i: Int) -> Double { foot - 1.05 * step(i) }
    // (what the filter behind it takes: the high side, or the low one)
    func kept(_ u: Double) -> Double { min(1, max(0, low ? (0.3 + 0.75 * s.y - u) / 0.12 : (u - 0.7 * s.y + 0.05) / 0.12)) }
    for i in 0..<n {
      let a = 2 * Double(i) / Double(n) - 1, b = 2 * Double(i + 1) / Double(n) - 1, k = kept((a + b) / 4 + 0.5), c = p.quiet.mix(p.main, k), f = 0.3 + 0.7 * k
      let l = p.at(a, y(i)), r = p.at(b, y(i)), g = p.at(a, foot)
      p.list.box(x: l.x, y: l.y, width: r.x - l.x, height: g.y - l.y, corner: 0, p.ink.deep, alpha: 0.75 * f)
      p.line(l, r, c, alpha: f)
      if i > 0 { p.line(p.at(a, y(i - 1)), l, c, alpha: f) }
    }
    p.line(p.at(-1, foot), p.at(1, foot), p.quiet)
    let u = 0.4 + 0.22 * sin(s.time * 0.3), i = min(n - 1, max(0, Int(u * Double(n)))), f = p.at(2 * u - 1, y(i))
    snail((f.x, f.y - p.thick), p.k * 0.13, up: 1 - 0.55 * mouth(s.called), shut: blinks(s.time), &p)
  }

  private static func snail(_ f: Spot, _ r: Double, up: Double, shut: Bool, _ p: inout Pen) {
    p.path([(f.x - r * 1.5, f.y), (f.x + r * 1.1, f.y), (f.x + r * 1.55, f.y - r * 0.6), (f.x + r * 1.45, f.y - r * 1.0)], p.cream, p.thick * 1.2)
    p.list.dot(f.x - r * 0.1, f.y - r * 0.95, r * 0.95, Ink.board)
    p.path((0...36).map { i in
      let a = Double(i) / 36 * 2.1 * 2 * Double.pi + 1.4, q = r * (1 - 0.0233 * Double(i))
      return (f.x - r * 0.1 + q * cos(a), f.y - r * 0.95 + q * sin(a))
    }, p.main)
    for d in [-0.3, 0.35] {
      let e: Spot = (f.x + r * (1.5 + d), f.y - r * (1.0 + 0.95 * up))
      p.line((f.x + r * 1.45, f.y - r * 0.95), e, p.cream, p.thick * 0.8)
      p.eye(e, r * 0.16, shut: shut, p.cream)
    }
  }

  // MARK: the drives: a worm between two plates

  private static func press(_ s: Now, _ p: inout Pen) {
    let gap = 0.56 - 0.4 * s.x, loud = 0.22 + 0.9 * s.x + 0.12 * mouth(s.called), fat = p.thick * (4.2 - 2 * s.z), soft = s.kind == 6
    for d in [-1.0, 1.0] {
      let y = d * (gap + 0.07), a = p.at(-0.94, y), b = p.at(0.94, y), h = p.hh * 0.07
      for x in [-0.55, 0, 0.55] {
        p.path((0...8).map { i in
          let q = p.at(x, y + d * (0.05 + (0.95 - abs(y) - 0.05) * Double(i) / 8))
          return (q.x + (i == 0 || i == 8 ? 0 : (i % 2 == 0 ? 1 : -1) * p.k * 0.055), q.y)
        }, p.quiet)
      }
      p.list.box(x: a.x, y: a.y - h / 2, width: b.x - a.x, height: h, corner: h / 2, p.main.mix(p.quiet, 0.35), lift: 0.12, rim: 0.3)
    }
    func body(_ u: Double) -> Spot {
      let v = loud * sin(2 * Double.pi * (2.25 * u - 0.35 * s.time)) + 0.09 * s.y * sin(2 * Double.pi * 11 * u), g = gap - 0.05
      return p.at(1.66 * u - 0.92, soft ? g * tanh(v / g) : min(g, max(-g, v)))
    }
    let worm = (0...110).map { body(Double($0) / 110) }
    p.path(worm, p.ink.deep.mix(p.cream, 0.25), fat + 3)
    p.path(worm, p.cream, fat)
    let h = worm[110], r = max(p.k * 0.075, fat * 0.95)
    p.list.dot(h.x, h.y, r, p.cream)
    let shut = s.x > 0.75 || blinks(s.time)
    for e in [-0.35, 0.4] { p.eye((h.x + r * e, h.y - r * 0.15), r * 0.17, shut: shut, Ink.onLight) }
    p.arc((h.x + r * 0.05, h.y + r * (s.x > 0.75 ? 0.6 : 0.25)), r * 0.3, r * 0.22, s.x > 0.75 ? 0.5 : 0, s.x > 0.75 ? 1 : 0.5, 4, Ink.onLight, p.thick * 0.7)
  }

  // MARK: Emulsion: a fish and its two copies

  private static func pond(_ s: Now, _ p: inout Pen) {
    for l in 0..<4 {
      let y = -0.62 + 0.42 * Double(l)
      p.path((0...44).map { i in
        let u = Double(i) / 44, sway = (0.03 + 0.1 * s.x) * sin(2 * Double.pi * (1.5 * u + 0.12 * s.time) + Double(l) * 1.3)
        // (an old one is uneven)
        return p.at(2 * u - 1, y + sway + 0.09 * s.y * sin(2 * Double.pi * 4.3 * u + Double(l) * 2 + s.time * 0.7))
      }, l % 2 == 0 ? p.main : p.quiet)
    }
    let far = 0.12 + 0.55 * s.z, r = p.k * 0.17, go = 0.05 + 0.16 * s.x
    for d in [-1.0, 1.0] {
      let m = p.at(d * far, 0.02 + d * go * sin(1.1 * s.time + 0.8))
      fish(m, r * 0.86, p.main, open: 0, shut: true, alpha: 0.35 + 0.6 * s.x, &p)
    }
    fish(p.at(0, 0.02), r, p.cream, open: mouth(s.called), shut: blinks(s.time), alpha: 1, &p)
  }

  private static func fish(_ m: Spot, _ r: Double, _ c: RGB, open: Double, shut: Bool, alpha: Double, _ p: inout Pen) {
    p.arc(m, r * 1.2, r * 0.62, 0.03 + 0.04 * open, 0.97 - 0.04 * open, 28, c, alpha: alpha)
    p.path([(m.x - r * 1.15, m.y), (m.x - r * 1.85, m.y - r * 0.55), (m.x - r * 1.7, m.y), (m.x - r * 1.85, m.y + r * 0.55), (m.x - r * 1.15, m.y)], c, alpha: alpha)
    p.arc((m.x - r * 0.1, m.y + r * 0.05), r * 0.28, r * 0.24, 0.05, 0.45, 4, c, alpha: alpha)
    if alpha > 0.3 { p.eye((m.x + r * 0.62, m.y - r * 0.14), r * 0.12, shut: shut, c) }
  }

  // MARK: Wobbler: a cassette that has seen better days

  private static func cassette(_ s: Now, _ p: inout Pen) {
    let h = min(p.hh * 0.78, p.hw * 0.6), w = h * 1.5, x = p.cx - w, y = p.cy - h, edge = p.thick
    p.list.box(x: x, y: y, width: 2 * w, height: 2 * h, corner: h * 0.16, p.main)
    p.list.box(x: x + edge, y: y + edge, width: 2 * (w - edge), height: 2 * (h - edge), corner: h * 0.15, Ink.board.mix(p.ink.deep, 0.5), lift: 0.14)
    for d in [-1.0, 1.0] { for v in [-1.0, 1.0] { p.list.dot(p.cx + d * w * 0.92, p.cy + v * h * 0.88, p.thick, p.quiet) } }
    p.path([(p.cx - w * 0.66, p.cy + h), (p.cx - w * 0.58, p.cy + h * 0.78), (p.cx + w * 0.58, p.cy + h * 0.78), (p.cx + w * 0.66, p.cy + h)], p.main)
    // (the reels stop now and then, the more so the more it stops, and it looks sleepy)
    let turned = s.time * 0.7 + 0.7 * s.z / 1.6 * sin(1.6 * s.time), lid = 0.15 + 0.6 * s.z, r = h * 0.36
    for d in [-1.0, 1.0] {
      let m: Spot = (p.cx + d * w * 0.45, p.cy - h * 0.25)
      p.list.dot(m.x, m.y, r, Ink.ground)
      p.list.ring(m.x, m.y, r, line: p.thick, p.cream)
      for i in 0..<3 {
        let a = 2 * Double.pi * (Double(i) / 3 + turned)
        p.line((m.x + r * 0.3 * cos(a), m.y + r * 0.3 * sin(a)), (m.x + r * 0.62 * cos(a), m.y + r * 0.62 * sin(a)), p.main)
      }
      p.list.dot(m.x, m.y, r * 0.3, p.cream)
      let drop = m.y - r + 2 * r * min(0.95, lid + (blinks(s.time) ? 1 : 0))
      let step = r / 9
      for j in 0..<18 {
        let v = m.y - r + step * (Double(j) + 0.5)
        if v < drop { let q = max(0, r * r - (v - m.y) * (v - m.y)).squareRoot(); p.line((m.x - q, v), (m.x + q, v), p.quiet, step * 1.5) }
      }
      p.arc((m.x, m.y), r * 1.08, r * 1.08, 0.5, 1, 20, p.main, p.thick * 1.4)
      p.line((m.x - r * 1.02, drop), (m.x + r * 1.02, drop), p.main, p.thick * 1.4)
    }
    // (its mouth is the tape)
    let open = mouth(s.called)
    p.path((0...22).map { i in
      let u = Double(i) / 22, bend = sin(Double.pi * u)
      return (p.cx + (2 * u - 1) * w * 0.55, p.cy + h * (0.42 + 0.12 * open * bend + (0.03 + 0.17 * s.x) * bend * sin(2 * Double.pi * (2.5 * u - 0.6 * s.time))))
    }, p.cream, p.thick * 1.3)
    for i in 0..<Int((16 * s.y).rounded()) {
      let a: Spot = (p.cx + (1.8 * own(i, 1) - 0.9) * w, p.cy + (1.7 * own(i, 2) - 0.85) * h), l = h * (0.05 + 0.1 * own(i, 3))
      p.line(a, (a.x + l, a.y - l * 0.7), p.quiet, p.thick * 0.7)
    }
  }

  // MARK: Dub Delay: one frog says it, the others say it after

  /// Seconds between two of the frogs.
  static func between(_ y: Double) -> Double { 0.12 + 0.33 * y }

  /// On lily pads in a pond, the next one always further away: more cutoff and the far ones are brighter, more time and they sit
  /// further apart, more feedback and there are more of them.
  private static func frogs(_ s: Now, _ p: inout Pen) {
    let far = -0.42, left = p.cx - p.hw, right = p.cx + p.hw
    // (the moon goes down behind it, in stripes)
    let m = p.at(-0.3, far), big = p.k * 0.36, rose = p.tone(RGB(0xFF7AC8)), violet = p.tone(RGB(0x7A5CFF))
    p.list.glow(m.x, m.y - big * 0.3, big * 2, violet, alpha: 0.32 * (0.3 + 0.7 * s.on))
    for i in 0..<22 {
      let v = (Double(i) + 0.5) / 22, half = big * max(0, 1 - (1 - v) * (1 - v)).squareRoot(), y = m.y - big * (1 - v)
      if v > 0.45 && i % 3 == 2 { continue }
      p.line((m.x - half, y), (m.x + half, y), rose.mix(violet, v), big / 22 * 0.9, alpha: 0.6)
    }
    for i in 0..<16 {
      let q = p.at(own(i, 31) * 1.9 - 0.95, -0.97 + own(i, 32) * 0.5)
      p.line(q, (q.x + 0.02, q.y), p.cream, 1.2 + 1.2 * own(i, 33), alpha: 0.75)
    }
    for i in 0..<9 {
      let v = pow(Double(i) / 8, 1.7), y = far + (1 - far) * v * 0.98, high = 0.004 + 0.014 * v, waves = 3.4 - 1.6 * v
      p.path((0...16).map { j -> Spot in
        let u = Double(j) / 16, turn = 2 * Double.pi * (u * waves + 0.1 * s.time) + Double(i) * 1.9
        return p.at(2 * u - 1, y + high * sin(turn))
      }, i == 0 ? p.main : p.quiet.mix(p.main, 0.15), p.thick * (i == 0 ? 0.8 : 0.55), alpha: i == 0 ? 0.95 : 0.5 - 0.12 * v)
    }
    let n = 2 + Int((5 * s.z).rounded()), wide = 0.66 + 0.55 * s.y
    var x = p.cx - 0.49 * p.hw, r = p.k * 0.255, all: [(Spot, Double)] = []
    for i in 0..<n {
      let up = (1 - pow(0.74, Double(i))) * 1.16 * (0.66 - far)
      all.append(((x, p.cy + p.hh * (0.76 - up)), r))
      x += r * 2.35 * wide * (1 + 0.02 * Double(i))
      r *= 0.76
    }
    // (the far ones first; one that would not fit is not there)
    for (i, f) in all.enumerated().reversed() where f.0.x + f.1 * 1.95 < right + 26 {
      let (m, r) = f, since = s.called - Double(i) * between(s.y), open = NeonCat.call(since), on = s.on * (0.25 + 0.75 * pow(0.62 + 0.36 * s.x, Double(i)))
      let thick = max(1.1, p.thick * min(1, r / (p.k * 0.2)))
      // (its voice goes out over the water)
      for j in 0..<2 {
        let u = (since - Double(j) * 0.22) / 1.1
        if u < 0 || u >= 1 { continue }
        let ring = (0...26).map { a -> Spot in
          let t = Double(a) / 13 * Double.pi
          return (m.x + r * (1.9 + 1.5 * u) * cos(t), m.y + r * 0.06 + r * (0.5 + 0.42 * u) * sin(t))
        }
        for a in 1...26 where min(ring[a].x, ring[a - 1].x) > left && max(ring[a].x, ring[a - 1].x) < right && ring[a].y < p.cy + p.hh {
          p.line(ring[a - 1], ring[a], NeonLine.colour(0.5 + 0.5 * cos(Double(a) / 13 * Double.pi), of: NeonLine.lime), thick * 0.8, alpha: (1 - u) * on)
        }
      }
      NeonFrog.draw(at: NeonLine.Point(m.x, m.y), size: r, open: open, shut: blinks(s.time, i) || i % 4 == 3, breath: sin(s.time * 2 + Double(i)), flower: i == 1, thick: thick, on: on, in: &p.list)
    }
  }

  // MARK: Fragments: a dandelion, and what the wind makes of it

  private static func dandelion(_ s: Now, _ p: inout Pen) {
    let sway = 0.03 * sin(s.time * 0.8), h = p.at(-0.42 + sway, -0.08), foot = p.at(-0.5, 0.92), r = p.k * 0.15, long = p.k * 0.34, seeds = 28
    p.path((0...8).map { i in
      let u = Double(i) / 8
      return (foot.x + (h.x - foot.x) * u * u, foot.y + (h.y - foot.y) * u)
    }, p.main)
    p.arc((foot.x + p.k * 0.2, foot.y), p.k * 0.2, p.k * 0.2, 0.5, 0.8, 5, p.quiet)
    let c = p.main.mix(p.cream, s.x), light = 0.05 + 0.4 * s.x
    for i in 0..<seeds {
      let a = 2 * Double.pi * (Double(i) + 0.5) / Double(seeds)
      if own(i, 4) >= 0.2 + 0.65 * s.z {
        seed((h.x + (r + long * 0.1) * cos(a), h.y + (r + long * 0.1) * sin(a)), a, long * 0.75, c, 1, light * 0.5, &p)
      } else {
        // (it drifts off, slowly in and slowly out; more chaos, further apart)
        let u = (own(i, 5) + s.gone).truncatingRemainder(dividingBy: 1), off = own(i, 6) - 0.5
        let m = p.at(-0.3 + 1.2 * u, -0.12 + off * (0.5 + 0.95 * s.z) * pow(u, 0.7) - 0.1 * u + 0.04 * sin(2 * s.time * (0.4 + own(i, 7)) + Double(i)))
        seed(m, -0.35 + (0.6 + 1.6 * s.z) * off + 0.2 * sin(s.time * 0.9 + Double(i)), long * 0.62, c, min(1, 5 * u, 4 * (1 - u)), light, &p)
      }
    }
    p.list.dot(h.x, h.y, r, Ink.board.mix(p.ink.deep, 0.8))
    p.list.ring(h.x, h.y, r, line: p.thick, p.cream)
    let blow = mouth(s.called)
    for d in [-1.0, 1.0] { p.eye((h.x + d * r * 0.38, h.y - r * 0.12), r * 0.11, shut: blow > 0.1 || blinks(s.time), p.cream) }
    p.arc((h.x, h.y + r * 0.3), r * (0.28 - 0.12 * blow), r * (0.16 + 0.05 * blow), 0, blow > 0.1 ? 1 : 0.5, 6, p.cream, p.thick * 0.8)
  }

  private static func seed(_ m: Spot, _ a: Double, _ long: Double, _ c: RGB, _ alpha: Double, _ light: Double, _ p: inout Pen) {
    let e: Spot = (m.x + long * cos(a), m.y + long * sin(a))
    if alpha < 0.02 { return }
    p.list.glow(e.x, e.y, long * 0.7, p.ink.main, alpha: light * alpha * (0.4 + 0.6 * p.on))
    p.line(m, e, p.quiet, p.thick * 0.6, alpha: alpha)
    for d in [-0.7, 0, 0.7] { p.line(e, (e.x + long * 0.3 * cos(a + d), e.y + long * 0.3 * sin(a + d)), c, p.thick * 0.7, alpha: alpha) }
  }

  // MARK: Strange Dream: a record that is the moon, asleep, and stops again and again

  /// How far it has turned: fast at first, then it runs down and stands, once a round.
  static func dreamt(_ u: Double) -> Double {
    let n = u.rounded(.down), f = min(1, (u - n) / 0.8)
    return n + 1 - pow(1 - f, 2.2)
  }

  private static func moon(_ s: Now, _ p: inout Pen) {
    let r = p.k * 0.66, m = p.at(-0.12, 0.12), a = 0.35 * sin(2 * Double.pi * dreamt(s.gone))
    for i in 0..<10 {
      let q = p.at(1.9 * own(i, 11) - 0.95, 1.7 * own(i, 12) - 0.95)
      p.list.glow(q.x, q.y, p.k * 0.1, p.ink.high, alpha: 0.7 * s.x * (0.4 + 0.6 * s.on))
      p.list.dot(q.x, q.y, p.thick * (0.5 + 0.5 * s.x), p.cream, alpha: 0.25 + 0.75 * s.x)
    }
    p.list.glow(m.x, m.y, r * 1.5, p.ink.main, alpha: 0.28 * s.x * (0.4 + 0.6 * s.on))
    p.list.dot(m.x, m.y, r, Ink.board.mix(p.ink.deep, 0.7))
    p.list.ring(m.x, m.y, r, line: p.thick, p.main)
    let turn = dreamt(s.gone)
    for (i, k) in [0.88, 0.77, 0.66].enumerated() {
      p.list.ring(m.x, m.y, r * k, line: p.thick * 0.6, p.quiet)
      // (a light on each groove shows that it turns)
      for d in [0.0, 0.5] { p.arc(m, r * k, r * k, turn + d + 0.06 * Double(i), turn + d + 0.06 * Double(i) + 0.08, 4, p.main) }
    }
    let f = r * 0.5
    p.list.dot(m.x, m.y, f, p.main.mix(p.cream, 0.55))
    func face(_ x: Double, _ y: Double) -> Spot { (m.x + f * (x * cos(a) - y * sin(a)), m.y + f * (x * sin(a) + y * cos(a))) }
    for d in [-1.0, 1.0] { p.arc(face(d * 0.38, -0.08), f * 0.2, f * 0.14, 0.02 + a / 6.3, 0.48 + a / 6.3, 4, Ink.onLight) }
    let o = mouth(s.called)
    p.arc(face(0, 0.36), f * (0.1 + 0.04 * o), f * (0.08 + 0.1 * o), 0, 1, 7, Ink.onLight)
    for d in [-0.62, 0.62] { let c = face(d, 0.22); p.list.dot(c.x, c.y, f * 0.1, Ink.onLight, alpha: 0.18) }
    // (the arm, and what it snores: the more it feeds back)
    let e: Spot = (m.x + r * 0.62, m.y - r * 0.42), b = p.at(0.92, -0.88)
    p.path([b, (b.x - p.k * 0.05, e.y - p.k * 0.2), e], p.cream)
    p.list.dot(b.x, b.y, p.k * 0.06, p.cream)
    for i in 0..<(1 + Int((4 * s.z).rounded())) {
      let u = (Double(i) * 0.2 + 0.1 * s.time).truncatingRemainder(dividingBy: 1), z = p.k * (0.05 + 0.1 * u), q = p.at(-0.15 - 0.6 * u, -0.45 - 0.45 * u)
      p.path([(q.x - z, q.y - z), (q.x + z, q.y - z), (q.x - z, q.y + z), (q.x + z, q.y + z)], p.main, alpha: min(1, 6 * u, 4 * (1 - u)) * 0.9 + 0.1)
    }
  }

  // MARK: Variverb: the cat calls, the room answers

  private static func cat(_ s: Now, _ p: inout Pen) {
    // (a long room is a long decay: its far wall is small)
    let deep = 0.68 - 0.46 * s.x
    func wall(_ u: Double) -> (Double, Double) { let k = 1 / (1 + (1 / deep - 1) * u); return (k, k) }
    func corners(_ k: Double) -> [Spot] { [p.at(-k, -k), p.at(k, -k), p.at(k, k), p.at(-k, k)] }
    for (a, b) in zip(corners(1), corners(deep)) { p.line(a, b, p.main) }
    for i in 1..<5 { p.path(corners(wall(Double(i) / 5).0), p.quiet, p.thick * 0.6, alpha: 0.6, closed: true) }
    p.path(corners(1), p.main, closed: true)
    p.path(corners(deep), p.main, closed: true)
    // (what hangs on the walls swallows the high tones)
    let folds = 2 + Int((6 * s.y).rounded()), long = 0.25 + 1.2 * s.y
    for i in 0..<folds {
      let k = wall((Double(i) + 0.6) / Double(folds + 1)).0
      for d in [-1.0, 1.0] {
        p.path((0...14).map { j in
          let v = Double(j) / 14
          return p.at(d * k * (0.985 - 0.03 * sin(2 * Double.pi * 1.5 * v + s.time * 0.8 + Double(i))), k * (-0.97 + long * v))
        }, p.ink.high.mix(p.quiet, 0.45), p.thick * (0.5 + 0.5 * k))
      }
    }
    let c = NeonCat.place(s.time, deep: deep, halfWidth: p.hw, halfHeight: p.hh), f = p.at(c.x, c.y)
    // (what comes back: a ring for each time it does, as far as the room goes)
    func within(_ m: Spot) -> Bool { abs(m.x - p.cx) <= p.hw && abs(m.y - p.cy) <= p.hh }
    let rings = 1 + Int((4 * s.z).rounded())
    for i in 0..<rings {
      let age = s.called - 0.16 * Double(i), u = age < 0 ? 0 : min(1, age / (0.7 + 1.6 * s.x)), quiet = age < 0 || u >= 1
      let q = quiet ? 0.32 + 0.17 * Double(i) : 0.2 + 0.85 * u, lit = 1 - u
      let ring = (0...40).map { j -> Spot in
        let a = 2 * Double.pi * Double(j) / 40
        return (f.x + p.hw * q * cos(a), f.y - c.size * 0.2 + p.hh * q * 0.3 * sin(a))
      }
      for j in 1...40 where within(ring[j - 1]) && within(ring[j]) {
        if quiet { p.line(ring[j - 1], ring[j], p.cream, p.thick * 0.8, alpha: 0.13) } else {
          let g = NeonLine.colour(0.5 + (ring[j].x - f.x) / (2 * p.hw * q))
          p.list.glow(ring[j].x, ring[j].y, 9, g, alpha: 0.22 * lit * s.on)
          p.line(ring[j - 1], ring[j], p.tone(g), p.thick * (0.8 + 0.3 * lit), alpha: 0.13 + 0.87 * lit)
        }
      }
    }
    NeonCat.draw(c, foot: NeonLine.Point(f.x, f.y), open: NeonCat.call(s.called), shut: blinks(s.time), wag: sin(s.time * 1.7), thick: p.thick, on: s.on, in: &p.list)
  }
}
