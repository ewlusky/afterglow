// ATELIER for the iPad – the punch-ins under the fingers: sixteen pads, any of them at once, each for as long as a finger
// is there. Sliding up, or pressing a Pencil harder, takes one a step further. What it looks like: Look/PunchLight.swift.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// It knows nothing of the page it is on: whoever puts it up says where its fingers go, and what is held (a loop or an
// instrument may hold a pad too).

import GlowKit
import UIKit

final class PunchSurface: FingerSurface {
  /// A finger on a pad leans in so far, 0 ... 1; nil: the last one has left it.
  var punched: ((Int, Double?) -> Void)?
  /// What the engine holds, and how loud the music is, 0 ... 1. Read as it draws.
  var holds: (() -> GlowStage.Punches)?
  var loud: (() -> Double)?
  /// Which of the dice's patterns SHUFFLE and GLITCH play.
  var deal = 0 { didSet { if deal != oldValue { wake() } } }

  private var strings = Punch.Strings()
  private var lit = [Double](repeating: 0, count: Punch.count)

  init() {
    super.init(room: Punch.room, rate: 120, ground: nil)
    // (a punch-in starts when the finger lands, not when it is known how hard)
    waits = 0
    accessibilityLabel = "Punch-ins"
    accessibilityHint = "Hold one and it works on all that plays. Slide up for more of it."
  }

  required init(coder: NSCoder) { fatalError("made in code") }

  private var board: Punch.Board { Punch.Board(width: Double(bounds.width), height: Double(bounds.height)) }

  override func spot(at p: CGPoint) -> (index: Int, note: Int)? { board.pad(Double(p.x), Double(p.y)).map { ($0, Punch.note + $0) } }
  override func drum(_ n: Int) -> CGPoint? {
    guard (0..<Punch.count).contains(n) else { return nil }
    let m = board.middle(n)
    return CGPoint(x: m.x, y: m.y)
  }

  private func lean(_ f: Finger) -> Double { board.lean(up: Double(f.y0 - f.y), force: force(f)) }
  /// A pad is leaned into as far as the finger that leans the most.
  private func tell(_ pad: Int, but gone: Finger? = nil) {
    punched?(pad, fingers.values.filter { $0.index == pad && $0 !== gone }.map { lean($0) }.max())
  }

  override func begins(_ f: Finger) -> Bool {
    tell(f.index)
    return true
  }
  override func moves(_ f: Finger) { tell(f.index) }
  override func ends(_ f: Finger) { tell(f.index, but: f) }

  override func compose(now: CFTimeInterval, dt: Double) -> Bool {
    let engine = holds?() ?? GlowStage.Punches()
    var s = Punch.Scene(), mine = [Int: Double]()
    for f in fingers.values { mine[f.index] = max(mine[f.index] ?? 0, lean(f)) }
    for p in 0..<Punch.count {
      let own = mine[p], held = own != nil || engine.held(p), plays = p == engine.now || p == Punch.gate || p >= Punch.effects
      if held { s.held |= 1 << p }
      let told = p == engine.now || (p == Punch.gate && engine.now < 0 && engine.held(p))
      s.step[p] = told ? engine.step : own.map { Punch.step($0) } ?? 0
      let to = held ? (plays || engine.now < 0 ? 1.0 : 0.55) : 0
      lit[p] += (to - lit[p]) * (1 - pow(held ? 0.4 : 0.86, dt * 60))
      if abs(lit[p] - to) < 0.01 { lit[p] = to }
    }
    s.width = Double(bounds.width)
    s.height = Double(bounds.height)
    s.lit = lit
    s.loud = loud?() ?? 0
    s.deal = deal
    // (a day in seconds is too long a number for a sine that should not jump)
    s.time = now.truncatingRemainder(dividingBy: 600)
    s.calm = UIAccessibility.isReduceMotionEnabled
    Punch.draw(s, &strings, in: &list)
    return s.held == 0 && lit.allSatisfy { $0 == 0 }
  }
}
