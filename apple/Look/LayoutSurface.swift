// The look of both apps – a touch layout on the glass (LayoutLight.swift draws it): what a finger does is decided by the
// layouts' own reader (Core/touch), which this only tells where the fingers are.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import UIKit

final class LayoutSurface: FingerSurface {
  static let margin: CGFloat = 9
  enum Phase { case down, move, up }

  var layout = TouchLayout() {
    didSet {
      guard layout != oldValue else { return }
      lamps = [:]
      wake()
    }
  }
  var ink = Ink.sun {
    didSet {
      guard ink != oldValue else { return }
      ground = ink.panel
      wake()
    }
  }
  /// A finger lands, moves or lifts: its number (0 ..< 16), its place in cells, and its strike or its pressure.
  var touch: ((Phase, Int, Double, Double, Double) -> Void)?
  /// Where the controls stand (three knobs of the sound, the hold pedal), 0 ... 1; the notes that sound. Read as it draws.
  var values: (() -> [Double])?
  var sounding: (() -> [Int: Double])?

  private var ghosts: [Int: Double] = [:]
  /// How strongly the pads under the fingers are lit, by their place in the layout (PadLamp).
  private var lamps: [Int: Double] = [:]
  private var free = Array(0..<16)
  private var shownValues: [Double] = []

  init() {
    super.init(room: LayoutLight.room, rate: 120, ground: Ink.sun.panel)
    accessibilityLabel = "Pads"
    accessibilityHint = "The pads with a cream edge are the home note. Press, hold, slide and let go."
  }

  required init(coder: NSCoder) { fatalError("made in code") }

  private var side: CGFloat { max(1, min(bounds.width, bounds.height) - 2 * LayoutSurface.margin) }
  private var corner: CGPoint { CGPoint(x: (bounds.width - side) / 2, y: (bounds.height - side) / 2) }

  private func cells(_ p: CGPoint) -> (x: Double, y: Double) {
    let u = Double(side) / TouchLayout.cells, most = TouchLayout.cells - 0.001
    return (min(most, max(0, Double(p.x - corner.x) / u)), min(most, max(0, Double(p.y - corner.y) / u)))
  }

  override func spot(at p: CGPoint) -> (index: Int, note: Int)? {
    guard CGRect(origin: corner, size: CGSize(width: side, height: side)).insetBy(dx: -LayoutSurface.margin, dy: -LayoutSurface.margin).contains(p) else { return nil }
    let c = cells(p)
    guard let i = layout.pad(c.x, c.y) else { return (-1, -1) }
    return layout.pads[i].note >= 0 ? (i, layout.pads[i].note) : nil
  }

  private func middle(_ p: TouchLayout.Pad) -> CGPoint {
    let u = side / CGFloat(TouchLayout.cells)
    return CGPoint(x: corner.x + CGFloat(p.x + p.w / 2) * u, y: corner.y + CGFloat(p.y + p.h / 2) * u)
  }
  override func home() -> (at: CGPoint, step: CGSize)? {
    let c = CGPoint(x: bounds.midX, y: bounds.midY), u = side / CGFloat(TouchLayout.cells)
    func far(_ p: TouchLayout.Pad) -> CGFloat { hypot(middle(p).x - c.x, middle(p).y - c.y) }
    guard let p = layout.pads.filter({ $0.tile.kind == .home }).min(by: { far($0) < far($1) }) else { return nil }
    let w = CGFloat(p.w) * u, right = p.x + p.w < TouchLayout.cells - 0.5
    return (middle(p), CGSize(width: right ? w : -w, height: min(CGFloat(p.h) * u * 0.4, side * 0.2)))
  }
  override func drum(_ n: Int) -> CGPoint? { layout.pads.first { $0.note == 36 + n }.map(middle) }

  override func begins(_ f: Finger) -> Bool {
    guard !free.isEmpty else { return false }
    f.voice = free.removeFirst()
    let from = cells(CGPoint(x: f.x0, y: f.y0))
    touch?(.down, f.voice, from.x, from.y, max(0.14, pow(strike(f), 0.8)))
    // (and what it weighs, at once: a finger that lies still sends nothing more, and the engine would take the first
    // word of its weight, whenever that comes, for a finger that leans in)
    touch?(.move, f.voice, from.x, from.y, pressure(f))
    return true
  }

  override func moves(_ f: Finger) {
    let c = cells(CGPoint(x: f.x, y: f.y))
    touch?(.move, f.voice, c.x, c.y, pressure(f))
  }

  override func ends(_ f: Finger) {
    let c = cells(CGPoint(x: f.x, y: f.y))
    // (0: how it lifts is left to the engine, which knows how hard it pressed just before)
    touch?(.up, f.voice, c.x, c.y, 0)
    free.append(f.voice)
  }

  override func compose(now: CFTimeInterval, dt: Double) -> Bool {
    let live = sounding?() ?? [:], v = values?() ?? [], u = Double(side) / TouchLayout.cells
    for n in Set(ghosts.keys).union(live.keys) {
      let target = live[n] ?? 0, g = ghosts[n] ?? 0, x = target > g ? target : g * pow(0.82, dt * 60)
      ghosts[n] = x < 0.03 ? nil : x
    }
    // (a finger on a control moves it: it leaves no light there)
    let on = Set(fingers.values.filter { $0.index >= 0 }.map { $0.note }), all = lights(now: now, from: corner)
    let touches = all.filter { layout.pad($0.x / u, $0.y / u) != nil }
    let open = opened(now: now, from: corner), rings = open.filter { layout.pad($0.x / u, $0.y / u) != nil }
    // the pad under each finger lights as a whole (a drum: the one that was struck), and goes out when it is left
    let calm = UIAccessibility.isReduceMotionEnabled
    var want: [Int: Double] = [:]
    for f in fingers.values where f.index >= 0 && f.index < layout.pads.count {
      let c = cells(CGPoint(x: f.x, y: f.y)), i = layout.pads[f.index].tile.isDrum ? f.index : layout.pad(c.x, c.y) ?? f.index
      want[i] = max(want[i] ?? 0, PadLamp.finger(press: pressure(f), age: now - f.started, calm: calm))
    }
    for i in Set(lamps.keys).union(want.keys) {
      let v = PadLamp.next(lamps[i] ?? 0, to: want[i] ?? 0, dt: dt)
      lamps[i] = v > 0 ? v : nil
    }
    LayoutLight.draw(layout, values: v, touches: touches, rings: rings, lit: ghosts.filter { !on.contains($0.key) }, lamps: lamps, calm: calm,
                     size: Double(side), ink: ink, at: (x: Double(corner.x), y: Double(corner.y)), in: &list)
    let same = v == shownValues
    shownValues = v
    return fingers.isEmpty && ghosts.isEmpty && lamps.isEmpty && open.isEmpty && same
  }
}
