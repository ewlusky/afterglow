// The look of both apps – Steer (Core/include/glow_steer.h): a pad that moves knobs. It is a weave of light threads pinned in
// the pad's frame. The finger takes them along, so the whole pad shows how far it has gone and from where; let go, they swing
// back. A knob's name stands on the side that turns it up, with its travel under it. Drawn first in docs/steer.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/DeskTests.swift).

import Foundation
import GlowKit

enum Steering {
  /// A colour for each way, the same as on the Lightpad (glow_steer.c, its lights): sideways, up and down, press.
  static let across = RGB(0x4FD8FF), up = RGB(0xFF6FB0), press = RGB(0xFFD27A), held = RGB(0xF0A030)
  static let night = RGB(0x0B0914)

  // MARK: the names

  /// Which side of the pad a knob's name stands on: the one that turns it up.
  enum Side: Int, CaseIterable {
    case right, left, top, foot, deep
    var ink: RGB { self == .deep ? Steering.press : self == .right || self == .left ? Steering.across : Steering.up }
    /// How far a finger has gone that way, -1 ... 1.
    func gone(_ s: GlowSteer.State) -> Double {
      switch self {
      case .right: return s.across
      case .left: return -s.across
      case .top: return s.up
      case .foot: return -s.up
      case .deep: return s.press
      }
    }
  }
  struct Knob: Equatable {
    let name: String
    let side: Side
    /// Where it stands by itself, 0 ... 1 of its travel; nil: its module is not here now.
    var stands: Double?
    /// How far the whole way to its side turns it, -1 ... 1 (less than 0 only for a press that turns it down).
    var far: Double
    /// Where it is now.
    func now(_ s: GlowSteer.State) -> Double? { stands.map { min(1, max(0, $0 + far * side.gone(s))) } }
  }
  struct Box: Equatable {
    var x: Double, y: Double, width: Double, height: Double
    func meets(_ o: Box) -> Bool { x < o.x + o.width && o.x < x + width && y < o.y + o.height && o.y < y + height }
  }
  /// Where each knob's name stands: along the top and the foot side by side, down the middle at the left and the right. Names
  /// that find no room are left out (the panel has them all). In the knobs' order, nil: left out.
  static func boxes(_ knobs: [Knob], width: Double, height: Double) -> [Box?] {
    let gap = 6.0, edge = 10.0, wide = min(96, max(56, (width - 2 * edge - 2 * gap) / 3)), high = 34.0
    var out = [Box?](repeating: nil, count: knobs.count), used: [Box] = []
    func row(_ sides: [Side], y: Double) {
      let fits = max(0, Int((width - 2 * edge + gap) / (wide + gap))), who = knobs.indices.filter { sides.contains(knobs[$0].side) }.prefix(fits)
      let all = Double(who.count) * (wide + gap) - gap
      for (n, i) in who.enumerated() { out[i] = Box(x: (width - all) / 2 + Double(n) * (wide + gap), y: y, width: wide, height: high) }
    }
    row([.top], y: edge)
    row([.foot, .deep], y: height - edge - high)
    used = out.compactMap { $0 }
    for side in [Side.right, .left] {
      let who = knobs.indices.filter { knobs[$0].side == side }, all = Double(who.count) * (high + gap) - gap
      for (n, i) in who.enumerated() {
        let b = Box(x: side == .left ? edge : width - edge - wide, y: max(edge, (height - all) / 2) + Double(n) * (high + gap), width: wide, height: high)
        if b.y + high <= height - edge, !used.contains(where: { $0.meets(b) }) { out[i] = b; used.append(b) }
      }
    }
    return out
  }

  // MARK: the weave

  struct Scene {
    var width = 300.0
    var height = 300.0
    var state = GlowSteer.State()
    var knobs: [Knob] = []
    /// Where a name's box is, for each knob (`boxes`).
    var boxes: [Box?] = []
    /// The player's colour.
    var ink = RGB(0x8160FF)
    /// No swing (Reduce Motion): it is where it is asked to be at once.
    var calm = false
    /// How far the weave has swung sideways and up, and how fast it goes; how far it is drawn together.
    fileprivate(set) var sway = (0.0, 0.0)
    private var speed = (0.0, 0.0)
    fileprivate(set) var pressed = 0.0
    fileprivate(set) var lit = 0.0
    init() {}

    /// `dt` seconds on. True when nothing moves.
    mutating func step(_ dt: Double) -> Bool {
      let s = state, dt = min(0.1, max(0, dt))
      if calm { (sway, speed) = ((s.across, s.up), (0, 0)) } else {
        // (a finger holds it tight, let go it swings. In small steps: in one long one a spring runs away)
        let w: Double = s.on ? 26 : 15, d: Double = s.on ? 0.62 : 0.16, n = max(1, Int((dt / 0.004).rounded(.up))), h = dt / Double(n)
        for _ in 0..<n {
          speed.0 += h * (w * w * (s.across - sway.0) - 2 * d * w * speed.0)
          speed.1 += h * (w * w * (s.up - sway.1) - 2 * d * w * speed.1)
          sway.0 += h * speed.0
          sway.1 += h * speed.1
        }
      }
      let soon = 1 - exp(-dt / 0.03), to: Double = s.on || s.holds ? 1 : 0
      pressed += (s.press - pressed) * soon
      lit += (to - lit) * soon
      let still = abs(sway.0 - s.across) + abs(sway.1 - s.up) < 0.002 && abs(speed.0) + abs(speed.1) < 0.02 && abs(pressed - s.press) + abs(lit - to) < 0.004
      if still { (sway, speed, pressed, lit) = ((s.across, s.up), (0, 0), s.press, to) }
      return still
    }

    /// The finger, or where it was left, 0 ... 1.
    fileprivate var spot: (x: Double, y: Double) { state.on ? (state.x, state.y) : (0.5 + 0.5 * sway.0, 0.5 - 0.5 * sway.1) }

    /// Where a point of the weave stands, 0 ... 1 each way from the top left, and how near it is to what pulls, 0 ... 1. The
    /// frame holds the edges.
    func bent(_ u: Double, _ v: Double) -> (x: Double, y: Double, near: Double) {
      func pinned(_ u: Double, _ v: Double) -> Double { pow(max(0, sin(Double.pi * u) * sin(Double.pi * v)), 0.75) }
      let cx = state.on ? state.x0 : 0.5, cy = state.on ? state.y0 : 0.5
      let gx = sway.0 * (sway.0 > 0 ? 1 - cx : cx), gy = -sway.1 * (sway.1 > 0 ? cy : 1 - cy)
      let r2 = (u - cx) * (u - cx) + (v - cy) * (v - cy), k = min(1, exp(-r2 / 0.15) * pinned(u, v) / max(0.25, pinned(cx, cy)))
      var x = u + gx * k, y = v + gy * k, near = k * k * min(1, 1.6 * hypot(gx, gy) + 0.25 * (state.on ? lit : 0))
      // (pressing draws the threads together round the finger)
      let pull = (state.on ? 0.16 * lit : 0) + 0.62 * pressed
      if pull > 0.01 {
        let at = spot, dx = x - at.x, dy = y - at.y, k = exp(-(dx * dx + dy * dy) / (0.012 + 0.03 * pressed)) * pull
        x -= dx * k
        y -= dy * k
        near = max(near, k)
      }
      return (min(1, max(0, x)), min(1, max(0, y)), min(1, near))
    }
  }

  private static let threads = 19, pieces = 32, inset = 8.0, most = 48
  /// The most shapes a picture comes to.
  static let room = 8 + 2 * threads * pieces * 2 + 24 + 4 * most

  static func draw(_ s: Scene, in list: inout LightList) {
    let w = s.width, h = s.height, small = min(w, h), base = night.mix(s.ink, 0.07)
    list.box(x: 0, y: 0, width: w, height: h, corner: 0, base)
    list.glow(w / 2, h / 2, small * 0.75, s.ink, alpha: 0.12)
    // the side it leans to fills with that way's light
    for (gone, ink, x, y) in [(s.sway.0, across, w, h / 2), (-s.sway.0, across, 0, h / 2), (s.sway.1, up, w / 2, 0), (-s.sway.1, up, w / 2, h)] where gone > 0.01 {
      list.glow(x, y, small * 0.95, ink, alpha: 0.5 * min(1, gone))
    }
    let spot = s.spot, sx = spot.x * w, sy = spot.y * h, warm = s.ink.mix(press, s.pressed)
    if s.lit > 0.01 { list.glow(sx, sy, small * (0.2 + 0.24 * s.pressed), warm, alpha: s.lit * (0.5 + 0.35 * s.pressed)) }
    for upright in [false, true] {
      let ink = upright ? up : across, lean = min(1, abs(upright ? s.sway.1 : s.sway.0)), quiet = ink.mix(s.ink, 0.45 * (1 - lean))
      for i in 0..<threads {
        let along = (Double(i) + 0.5) / Double(threads)
        var was = (x: 0.0, y: 0.0, near: 0.0)
        for p in 0...pieces {
          let t = Double(p) / Double(pieces), b = upright ? s.bent(along, t) : s.bent(t, along)
          let now = (x: inset + b.x * (w - 2 * inset), y: inset + b.y * (h - 2 * inset), near: b.near)
          if p > 0 {
            let near = max(was.near, now.near)
            if near > 0.3 { list.glow((was.x + now.x) / 2, (was.y + now.y) / 2, small * 0.03, ink, alpha: 0.22 * near) }
            // (each piece in one full colour: a clear one would show a bead where it meets the next)
            list.string(was.x, was.y, now.x, now.y, line: 1.4 + 1.5 * near, base.mix(quiet.mix(.white, 0.55 * near), min(1, 0.36 + 0.24 * lean + 0.4 * near)))
          }
          was = now
        }
      }
    }
    if s.state.holds { list.pin(sx, sy, small * 0.026) }
    if s.state.hold { for x in [0.045, 0.955] { for y in [0.045, 0.955] { list.pin(x * w, y * h, small * 0.014) } } }
    // the names' plates, and how far each knob has gone
    for (k, b) in zip(s.knobs, s.boxes).prefix(most) {
      guard let b = b else { continue }
      list.box(x: b.x - 1, y: b.y - 1, width: b.width + 2, height: b.height + 2, corner: 10, base.mix(k.side.ink, 0.4 + 0.5 * min(1, max(0, k.side.gone(s.state)))))
      list.box(x: b.x, y: b.y, width: b.width, height: b.height, corner: 9, night)
      guard let stands = k.stands, let now = k.now(s.state) else { continue }
      let x = b.x + 9, y = b.y + b.height - 8, long = b.width - 18
      list.string(x, y, x + long, y, line: 3, night.mix(.white, 0.2))
      if abs(now - stands) > 0.004 { list.string(x + long * stands, y, x + long * now, y, line: 3, k.side.ink) }
      list.dot(x + long * now, y, 3.6, .white)
    }
  }
}

private extension LightList {
  /// A brass pin.
  mutating func pin(_ x: Double, _ y: Double, _ r: Double) {
    dot(x, y + r * 0.35, r * 1.15, .black, alpha: 0.5)
    dot(x, y, r, RGB(0x9A6218))
    dot(x - r * 0.12, y - r * 0.14, r * 0.78, Steering.held)
    glow(x - r * 0.3, y - r * 0.35, r * 0.8, RGB(0xFFF3D0), alpha: 0.95)
  }
}
