// The look of both apps – fingers on the glass, as an instrument needs them: where each landed, how hard it struck, how
// hard it presses, where it is. What it lands on, what it plays and what is drawn belong to the surface (HandSurface
// for pads and keys, LayoutSurface for the touch layouts).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// The touch is read as the iPad page reads it (ipad/core/surface.js), so the two play alike:
//   STRIKE  a Pencil: its force at the start; a finger: how wide it lands (iOS reports a touch's size in coarse steps,
//           so the surface learns the smallest and the largest it sees), read over the first 20 ms.
//   PRESS   the Pencil's force, or the finger's size against what it landed with.
// An iPhone follows five fingers; a sixth cancels all of them, and each lets its note go.

import UIKit

class FingerSurface: LightSurface {
  static let strikeWait = 0.020

  /// The notes the fingers hold, in the order they landed, and how far the last one has glided (semitones).
  var onHeld: (([Int], Double) -> Void)?
  /// A finger's way that leaves a dot of its trail, points.
  var stride: CGFloat = 6

  final class Finger {
    let id: ObjectIdentifier
    /// Which pad or key it landed on, and its note.
    let index: Int
    let note: Int
    let x0: CGFloat
    let y0: CGFloat
    fileprivate(set) var x: CGFloat
    fileprivate(set) var y: CGFloat
    fileprivate let r0: CGFloat
    fileprivate var r: CGFloat
    fileprivate var rMax: CGFloat
    fileprivate var force: CGFloat
    fileprivate var forceMax: CGFloat
    let started: CFTimeInterval
    fileprivate var on = true
    fileprivate(set) var sounding = false
    fileprivate var dirty = false
    fileprivate(set) var trail: [(x: CGFloat, y: CGFloat, at: CFTimeInterval)] = []
    /// The surface's own: which channel or slot it plays on, and the bend, slide and pressure sent last.
    var voice = 0
    var bend = 8192
    var cc = 64
    var press = 0

    fileprivate init(id: ObjectIdentifier, index: Int, note: Int, x: CGFloat, y: CGFloat, r: CGFloat, force: CGFloat) {
      self.id = id
      self.index = index
      self.note = note
      x0 = x
      y0 = y
      self.x = x
      self.y = y
      r0 = r
      self.r = r
      rMax = r
      self.force = force
      forceMax = force
      started = CACurrentMediaTime()
    }
  }

  // MARK: what a surface says of itself

  /// What a finger lands on: which pad or key, and its note (-1: something that has none). nil: nothing.
  func spot(at p: CGPoint) -> (index: Int, note: Int)? { nil }
  /// A finger starts to play (false: it cannot), moves, and lets go.
  func begins(_ f: Finger) -> Bool { false }
  func moves(_ f: Finger) {}
  func ends(_ f: Finger) {}
  /// Where the home note nearest the middle is, and how far it is to the next note sideways and up ("Show me");
  /// where one of a kit's drums is. nil: there is none.
  func home() -> (at: CGPoint, step: CGSize)? { nil }
  func drum(_ n: Int) -> CGPoint? { nil }
  /// Semitones it has glided from where it landed, for the words on the screen.
  func glided(_ f: Finger) -> Double { 0 }

  private(set) var fingers: [ObjectIdentifier: Finger] = [:]
  private var lifted: [(x: CGFloat, y: CGFloat, at: CFTimeInterval)] = []
  private var smallest = CGFloat.infinity
  private var largest: CGFloat = 0
  /// The finger that shows how a sound is played (`show(point:press:)`): it has no UITouch.
  private let shown = NSObject()

  override init(room: Int, rate: Int, ground: RGB?) {
    super.init(room: room, rate: rate, ground: ground)
    isMultipleTouchEnabled = true
    isExclusiveTouch = false
    isAccessibilityElement = true
    accessibilityTraits = .allowsDirectInteraction
  }

  required init(coder: NSCoder) { fatalError("made in code") }

  override func willMove(toWindow newWindow: UIWindow?) {
    super.willMove(toWindow: newWindow)
    if newWindow == nil { releaseAll() }
  }

  // MARK: touch

  private static func force(of t: UITouch) -> CGFloat {
    t.type == .pencil && t.maximumPossibleForce > 0 ? t.force / t.maximumPossibleForce : 0
  }

  private func land(_ id: ObjectIdentifier, at p: CGPoint, r: CGFloat, force: CGFloat) {
    guard let at = spot(at: p), at.note <= 127 else { return }
    let f = Finger(id: id, index: at.index, note: at.note, x: p.x, y: p.y, r: r, force: force)
    fingers[f.id] = f
    // (the strike is read over its first moments: a finger's size grows as it lands)
    DispatchQueue.main.asyncAfter(deadline: .now() + FingerSurface.strikeWait) { [weak self, weak f] in
      guard let self = self, let f = f else { return }
      self.start(f)
    }
  }

  private func start(_ f: Finger) {
    if !f.sounding, f.on, begins(f) { f.sounding = true }
  }

  private func shift(_ f: Finger, to p: CGPoint) {
    if hypot(p.x - f.x, p.y - f.y) > stride {
      f.trail.append((f.x, f.y, CACurrentMediaTime()))
      if f.trail.count > 24 { f.trail.removeFirst(f.trail.count - 24) }
    }
    f.x = p.x
    f.y = p.y
    if f.sounding { f.dirty = true }
  }

  /// Every finger that moved tells it once for each report of the screen.
  private func flush() {
    for f in fingers.values where f.sounding && f.dirty {
      f.dirty = false
      moves(f)
    }
  }

  /// A finger lets go: a person lifted it, or the surface needs its voice for another.
  func release(_ f: Finger) {
    if f.sounding { ends(f) }
    f.on = false
    f.sounding = false
    fingers[f.id] = nil
    lifted.append((f.x, f.y, CACurrentMediaTime()))
    if lifted.count > 16 { lifted.removeFirst() }
  }

  override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
    for t in touches {
      learn(t.majorRadius)
      land(ObjectIdentifier(t), at: t.location(in: self), r: t.majorRadius, force: FingerSurface.force(of: t))
    }
    tell()
    wake()
  }

  override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) {
    for t in touches {
      guard let f = fingers[ObjectIdentifier(t)], f.on else { continue }
      let r = t.majorRadius
      if r > 0 {
        f.r = r
        f.rMax = max(f.rMax, r)
        learn(r)
      }
      let force = FingerSurface.force(of: t)
      if force > 0 || f.force > 0 {
        f.force = force
        f.forceMax = max(f.forceMax, force)
      }
      shift(f, to: t.location(in: self))
    }
    flush()
    tell()
    wake()
  }

  override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) { end(touches) }
  override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) { end(touches) }

  private func end(_ touches: Set<UITouch>) {
    for t in touches {
      guard let f = fingers[ObjectIdentifier(t)] else { continue }
      start(f)                                       // (a very quick tap still plays)
      release(f)
    }
    tell()
    wake()
  }

  /// Every finger lets its note go (the track or its sound changed, another page came up, the app went away).
  func releaseAll() {
    guard !fingers.isEmpty else { return }
    for f in Array(fingers.values) { release(f) }
    tell()
    wake()
  }

  /// A finger of the app's own that shows how the sound is played: at a place, pressing so hard (0 ... 1); nil: it lifts.
  func show(point: CGPoint?, press: CGFloat) {
    let id = ObjectIdentifier(shown)
    if let p = point {
      if let f = fingers[id] {
        f.force = max(0.01, press)
        f.forceMax = max(f.forceMax, press)
        shift(f, to: p)
        flush()
      } else {
        land(id, at: p, r: 0, force: max(0.01, press))
        if let f = fingers[id] { f.forceMax = max(0.55, press) }
      }
    } else if let f = fingers[id] {
      start(f)
      release(f)
    }
    tell()
    wake()
  }

  /// Fingers of a person are on the surface (not the app's own).
  var played: Bool { fingers.keys.contains { $0 != ObjectIdentifier(shown) } }

  private func tell() {
    guard let onHeld = onHeld else { return }
    let held = fingers.values.filter { $0.note >= 0 }.sorted { $0.started < $1.started }
    onHeld(held.map { $0.note }, held.last.map { glided($0) } ?? 0)
  }

  // MARK: how hard

  /// A touch's size as 0 ... 1 between the smallest and largest seen so far.
  private func size01(_ r: CGFloat) -> Double {
    guard r > 0 else { return 0.5 }
    guard largest - smallest >= 2 else { return 0.55 }
    return min(1, max(0, Double((r - smallest) / max(2, largest - smallest))))
  }

  private func learn(_ r: CGFloat) {
    guard r > 0 else { return }
    smallest = min(smallest, r)
    largest = max(largest, r)
  }

  /// How hard it struck, and how hard it presses now, 0 ... 1.
  func strike(_ f: Finger) -> Double { min(1, max(0, f.forceMax > 0 ? Double(f.forceMax) : size01(max(f.r0, f.rMax)))) }
  func pressure(_ f: Finger) -> Double {
    if f.force > 0 { return min(1, max(0, Double(f.force))) }
    return f.r > 0 ? size01(f.r) : 40.0 / 127
  }

  // MARK: for drawing

  /// The fingers as light, seen from a place of the view; their trails older than half a second are forgotten.
  func lights(now: CFTimeInterval, from o: CGPoint) -> [PadTouch] {
    fingers.values.map { f in
      f.trail.removeAll { now - $0.at > 0.5 }
      return PadTouch(x: Double(f.x - o.x), y: Double(f.y - o.y), press: pressure(f), age: now - f.started,
                      trail: f.trail.map { PadTouch.Step(x: Double($0.x - o.x), y: Double($0.y - o.y), age: now - $0.at) })
    }
  }

  /// The rings where fingers lifted, while they open.
  func opened(now: CFTimeInterval, from o: CGPoint) -> [PadRing] {
    lifted.removeAll { now - $0.at > PadRing.life }
    return lifted.map { PadRing(x: Double($0.x - o.x), y: Double($0.y - o.y), age: now - $0.at) }
  }
}
