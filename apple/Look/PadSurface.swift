// The look of both apps – the pads you play: a square of them (a melodic sound's 5 x 5, a kit's 4 x 4), every finger a note
// of its own that bends, slides and presses as on a Lightpad (MPE), and the light it makes (PadLight.swift).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// The touch is read as the iPad page reads it (ipad/core/surface.js), so the two play alike:
//   STRIKE  a Pencil: its force at the start; a finger: how wide it lands (iOS reports a touch's size in coarse steps,
//           so the pads learn the smallest and the largest they see), read over the first 20 ms.
//   PRESS   the Pencil's force, or the finger's size against what it landed with.
//   GLIDE   sideways from where it landed: one pad across is one semitone, with a small dead zone (a rolling finger stays
//           in tune). Pitch bend, 48 semitones a full bend (MPE's own).
//   SLIDE   up and down from where it landed (CC 74, 64 there, a pad away all the way), as a Lightpad sends it.
//   LIFT    left to the engine, which reads it from how hard the finger still pressed just before it left.
// A light tap always sounds: the velocity never falls under 18. An iPhone follows five fingers; a sixth cancels all of
// them, and each lets its note go.

import UIKit

/// The pads as they are: what each plays and how it looks at rest.
struct PadBoard: Equatable {
  var side = 5
  /// Row 0 at the bottom: `notes[row * side + column]`, -1 none.
  var notes: [Int] = Array(repeating: -1, count: 25)
  var tiles: [PadTile] = Array(repeating: PadTile(), count: 25)
  var ink = Ink.sun
}

final class PadSurface: LightSurface {
  static let velocityFloor = 18.0
  static let strikeWait = 0.020
  static let glideDead = 0.18
  static let bendRange = 48.0
  /// Room round the pads for the light that spills over them, points.
  static let margin: CGFloat = 13

  /// What the pads show; a change is drawn at once.
  var board = PadBoard() {
    didSet {
      guard board != oldValue else { return }
      if board.side != oldValue.side { releaseAll() }
      ground = board.ink.panel
      place()
      wake()
    }
  }
  /// How strongly each pad sounds (0 ... 1), whoever plays it. Read as it draws.
  var sounding: (() -> [Float])?
  /// Beats to go before a loop is laid, and how far into this beat it is. Read as it draws.
  var counting: (() -> (count: Int, beat: Double))?
  /// The notes one finger adds (a chord's) are rings, not fingers of light.
  var chords = false
  /// A MIDI message for the engine: status, data 1, data 2.
  var emit: ((Int, Int, Int) -> Void)?
  /// The notes the fingers hold, in the order they landed, and how far the last one has glided (semitones).
  var onHeld: (([Int], Double) -> Void)?

  private final class Finger {
    let id: ObjectIdentifier
    let column: Int
    let row: Int
    let note: Int
    let x0: CGFloat
    let y0: CGFloat
    var x: CGFloat
    var y: CGFloat
    let r0: CGFloat
    var r: CGFloat
    var rMax: CGFloat
    var force: CGFloat
    var forceMax: CGFloat
    let started: CFTimeInterval
    var on = true
    var sounding = false
    var channel = 0
    var bend = 8192
    var cc = 64
    var press = 0
    var dirty = false
    var trail: [(x: CGFloat, y: CGFloat, at: CFTimeInterval)] = []

    init(id: ObjectIdentifier, column: Int, row: Int, note: Int, x: CGFloat, y: CGFloat, r: CGFloat, force: CGFloat) {
      self.id = id
      self.column = column
      self.row = row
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

  private struct Channel {
    let number: Int
    var busy: Finger?
    var freed: CFTimeInterval = 0
  }

  private var fingers: [ObjectIdentifier: Finger] = [:]
  private var channels = (1...15).map { Channel(number: $0) }
  private var smallest = CGFloat.infinity
  private var largest: CGFloat = 0
  private var lifted: [(x: CGFloat, y: CGFloat, at: CFTimeInterval)] = []
  private var ghosts: [Double] = Array(repeating: 0, count: 25)
  private var dim = 0.0
  /// The finger that shows how a sound is played (`touch(at:press:)`): it has no UITouch.
  private let shown = NSObject()

  // where the pads are: a square as large as the view allows inside its margin, in its middle
  private var gx: CGFloat = 0
  private var gy: CGFloat = 0
  private var side: CGFloat = 0
  private var cell: CGFloat = 1

  init() {
    super.init(room: PadLight.room, rate: 120, ground: Ink.sun.panel)
    isMultipleTouchEnabled = true
    isExclusiveTouch = false
    isAccessibilityElement = true
    accessibilityLabel = "Pads"
    accessibilityHint = "The big light dots are the home note. Press, hold, slide and let go."
    accessibilityTraits = .allowsDirectInteraction
  }

  required init(coder: NSCoder) { fatalError("made in code") }

  override func layoutSubviews() {
    place()
    super.layoutSubviews()
  }

  override func willMove(toWindow newWindow: UIWindow?) {
    super.willMove(toWindow: newWindow)
    if newWindow == nil { releaseAll() }
  }

  private func place() {
    let w = bounds.width, h = bounds.height
    side = max(1, min(w, h) - 2 * PadSurface.margin)
    gx = (w - side) / 2
    gy = (h - side) / 2
    cell = side / CGFloat(max(1, board.side))
  }

  // MARK: touch

  private func pad(at p: CGPoint) -> (column: Int, row: Int)? {
    // (a finger in the margin plays the pad beside it)
    let m = PadSurface.margin
    guard p.x >= gx - m, p.x < gx + side + m, p.y >= gy - m, p.y < gy + side + m else { return nil }
    let last = board.side - 1
    let c = min(last, max(0, Int(floor((p.x - gx) / cell)))), r = min(last, max(0, Int(floor((gy + side - p.y) / cell))))
    return (c, r)
  }

  private static func force(of t: UITouch) -> CGFloat {
    t.type == .pencil && t.maximumPossibleForce > 0 ? t.force / t.maximumPossibleForce : 0
  }

  private func land(_ id: ObjectIdentifier, at p: CGPoint, r: CGFloat, force: CGFloat) {
    guard let at = pad(at: p) else { return }
    let i = at.row * board.side + at.column
    guard i < board.notes.count else { return }
    let note = board.notes[i]
    guard note >= 0, note <= 127 else { return }
    let f = Finger(id: id, column: at.column, row: at.row, note: note, x: p.x, y: p.y, r: r, force: force)
    fingers[f.id] = f
    // (the strike is read over its first moments: a finger's size grows as it lands)
    DispatchQueue.main.asyncAfter(deadline: .now() + PadSurface.strikeWait) { [weak self, weak f] in
      guard let self = self, let f = f else { return }
      self.sound(f)
    }
  }

  private func shift(_ f: Finger, to p: CGPoint) {
    if hypot(p.x - f.x, p.y - f.y) > cell * 0.085 {
      f.trail.append((f.x, f.y, CACurrentMediaTime()))
      if f.trail.count > 24 { f.trail.removeFirst(f.trail.count - 24) }
    }
    f.x = p.x
    f.y = p.y
    if f.sounding { f.dirty = true }
  }

  override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
    for t in touches {
      learn(t.majorRadius)
      land(ObjectIdentifier(t), at: t.location(in: self), r: t.majorRadius, force: PadSurface.force(of: t))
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
      let force = PadSurface.force(of: t)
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
      if !f.sounding { sound(f) }                    // (a very quick tap still plays)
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

  /// A finger of the app's own that shows how the sound is played: on the pads at a place (0 ... 1 of their square, from
  /// the top left), pressing so hard (0 ... 1); nil: it lifts.
  func show(_ at: CGPoint?, press: CGFloat) {
    let id = ObjectIdentifier(shown)
    guard let at = at else {
      if let f = fingers[id] {
        if !f.sounding { sound(f) }
        release(f)
      }
      tell()
      wake()
      return
    }
    let p = CGPoint(x: gx + at.x * side, y: gy + at.y * side)
    if let f = fingers[id] {
      f.force = max(0.01, press)
      f.forceMax = max(f.forceMax, press)
      shift(f, to: p)
      flush()
    } else {
      land(id, at: p, r: 0, force: max(0.01, press))
      if let f = fingers[id] { f.forceMax = max(0.55, press) }
    }
    tell()
    wake()
  }

  /// Fingers of a person are on the pads (not the app's own).
  var played: Bool { fingers.keys.contains { $0 != ObjectIdentifier(shown) } }

  private func tell() {
    guard let onHeld = onHeld else { return }
    let held = fingers.values.sorted { $0.started < $1.started }
    onHeld(held.map { $0.note }, held.last.map { glided($0) } ?? 0)
  }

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

  private func velocity(_ f: Finger) -> Int {
    let s = f.forceMax > 0 ? Double(f.forceMax) : size01(max(f.r0, f.rMax))
    let v = PadSurface.velocityFloor + (127 - PadSurface.velocityFloor) * pow(min(1, max(0, s)), 0.8)
    return min(127, max(1, Int(v.rounded())))
  }

  private func pressure(_ f: Finger) -> Int {
    if f.force > 0 { return min(127, max(0, Int((f.force * 127).rounded()))) }
    guard f.r > 0 else { return 40 }
    return min(127, max(0, Int((127 * size01(f.r)).rounded())))
  }

  /// Semitones sideways from where it landed.
  private func glided(_ f: Finger) -> Double {
    let d = Double((f.x - f.x0) / cell), a = abs(d)
    if a <= PadSurface.glideDead { return 0 }
    return a < 1 ? (d < 0 ? -1 : 1) * (a - PadSurface.glideDead) / (1 - PadSurface.glideDead) : d
  }

  private func bend(_ f: Finger) -> Int {
    min(16383, max(0, Int((8192 + glided(f) * 8192 / PadSurface.bendRange).rounded())))
  }

  private func slide(_ f: Finger) -> Int {
    min(127, max(0, Int((64 + Double((f.y0 - f.y) / cell) * 63).rounded())))
  }

  private func takeChannel() -> Int? {
    let now = CACurrentMediaTime()
    var k = channels.firstIndex { $0.busy == nil && now - $0.freed > 0.03 } ?? channels.firstIndex { $0.busy == nil }
    if k == nil {                                    // (all fifteen held: the oldest finger gives its channel up)
      if let old = fingers.values.filter({ $0.sounding }).min(by: { $0.started < $1.started }) { release(old) }
      k = channels.firstIndex { $0.busy == nil }
    }
    return k
  }

  private func sound(_ f: Finger) {
    guard !f.sounding, f.on, let k = takeChannel() else { return }
    channels[k].busy = f
    f.channel = channels[k].number
    f.bend = bend(f)
    f.cc = slide(f)
    f.press = pressure(f)
    let ch = f.channel
    // (bend, slide and pressure before the note, as MPE asks: the note starts where the finger is)
    emit?(0xE0 | ch, f.bend & 127, f.bend >> 7)
    emit?(0xB0 | ch, 74, f.cc)
    emit?(0xD0 | ch, f.press, 0)
    emit?(0x90 | ch, f.note, velocity(f))
    f.sounding = true
  }

  /// At most one bend, slide and pressure a finger for each report of the screen.
  private func flush() {
    for f in fingers.values where f.sounding && f.dirty {
      f.dirty = false
      let b = bend(f), c = slide(f), p = pressure(f), ch = f.channel
      if b != f.bend { emit?(0xE0 | ch, b & 127, b >> 7); f.bend = b }
      if c != f.cc { emit?(0xB0 | ch, 74, c); f.cc = c }
      if p != f.press { emit?(0xD0 | ch, p, 0); f.press = p }
    }
  }

  private func release(_ f: Finger) {
    if f.sounding { emit?(0x80 | f.channel, f.note, 0) }
    if let k = channels.firstIndex(where: { $0.busy === f }) {
      channels[k].busy = nil
      channels[k].freed = CACurrentMediaTime()
    }
    f.on = false
    f.sounding = false
    fingers[f.id] = nil
    lifted.append((f.x, f.y, CACurrentMediaTime()))
    if lifted.count > 16 { lifted.removeFirst() }
  }

  // MARK: drawing

  override func compose(now: CFTimeInterval, dt: Double) -> Bool {
    let frames = dt * 60
    var scene = PadScene()
    scene.side = board.side
    scene.tiles = board.tiles
    scene.ink = board.ink
    scene.size = Double(side)
    scene.calm = UIAccessibility.isReduceMotionEnabled
    let c: (count: Int, beat: Double) = counting?() ?? (count: 0, beat: 0)
    scene.count = c.count
    scene.beat = c.beat

    var touches: [PadTouch] = [], rings: [PadRing] = []
    let held = Set(fingers.values.map { $0.row * board.side + $0.column })
    var most = 0.0
    for f in fingers.values {
      let press = Double(pressure(f)) / 127
      most = max(most, press)
      f.trail.removeAll { now - $0.at > 0.5 }
      touches.append(PadTouch(x: Double(f.x - gx), y: Double(f.y - gy), press: press, age: now - f.started,
                              trail: f.trail.map { PadTouch.Step(x: Double($0.x - gx), y: Double($0.y - gy), age: now - $0.at) }))
    }
    // what sounds without a finger on its pad: a loop, the arp, an instrument, or what a finger's chord adds
    let live = sounding?() ?? []
    let n = board.side * board.side
    if ghosts.count != n { ghosts = Array(repeating: 0, count: n) }
    var glows = false
    for i in 0..<n {
      let target = i < live.count && !held.contains(i) ? Double(live[i]) : 0
      ghosts[i] = target > ghosts[i] ? target : ghosts[i] * pow(0.8, frames)
      if ghosts[i] < 0.03 { ghosts[i] = 0 }
      guard ghosts[i] > 0 else { continue }
      glows = true
      let m = scene.middle(i)
      if chords && !held.isEmpty {
        if target > 0 { rings.append(PadRing(x: m.x, y: m.y, age: nil, press: most)) }
      } else {
        touches.append(PadTouch(x: m.x, y: m.y, press: 0.12 + 0.5 * ghosts[i], age: 1, weight: 0.35 + 0.4 * ghosts[i]))
      }
    }
    lifted.removeAll { now - $0.at > PadRing.life }
    for l in lifted { rings.append(PadRing(x: Double(l.x - gx), y: Double(l.y - gy), age: now - l.at)) }

    let target = held.isEmpty ? 0.0 : 0.42
    dim += (target - dim) * (1 - pow(0.82, frames))
    if abs(dim - target) < 0.004 { dim = target }
    scene.dim = dim
    PadLight.draw(scene, touches: touches, rings: rings, at: (x: Double(gx), y: Double(gy)), in: &list)
    return fingers.isEmpty && !glows && lifted.isEmpty && dim == target && c.count == 0
  }
}
