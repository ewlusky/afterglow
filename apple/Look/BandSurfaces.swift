// The look of both apps – the players beside a page (the rail), their loops as wide tiles in rows, an arp's rings, and an
// effect's field: what of them is light that moves (their drawing: Band.swift, LoopRing.swift, ArpLight.swift,
// FieldLight.swift).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import UIKit

/// The four players one under the other (or side by side), each with its loop round it.
final class RailSurface: LightSurface {
  var band: Band?
  /// How high a player's place is with the gap under it, where in it the face is, and the ring's radius, points.
  var step = 138.0
  /// Side by side, each in a quarter of the width.
  var across = false { didSet { if across != oldValue { wake() } } }
  var middle = 46.0
  var radius = 37.0
  private var wardrobe = Wardrobe()

  init() {
    super.init(room: Band.players * (900 + 80), rate: 60, ground: nil)
    isUserInteractionEnabled = false
  }

  required init(coder: NSCoder) { fatalError("made in code") }

  override func compose(now: CFTimeInterval, dt: Double) -> Bool {
    guard let band = band else { return true }
    let still = band.step(now), pictures = band.pictures?() ?? [], calm = UIAccessibility.isReduceMotionEnabled
    for t in 0..<Band.players {
      let dots = wardrobe.dots(t, t < pictures.count ? pictures[t] : nil, radius: radius * FaceLife.inside)
      let w = Double(bounds.width), x = across ? w * (Double(t) + 0.5) / 4 : w / 2, y = across ? middle : step * Double(t) + middle
      band.faces[t].draw(dots, in: &list, x: x, y: y, radius: radius, ink: Ink.track(t), muted: band.muted[t], calm: calm)
    }
    return still
  }
}

/// The four loops, a wide tile each, with the player's face before it.
final class LoopRows: LightSurface {
  var band: Band?
  /// Beats of count-in still to go. Read as it draws.
  var counting: (() -> Int)?
  /// The room for the faces at the left, and the gap between two rows, points.
  var left = 112.0
  var gap = 9.0
  private var wardrobe = Wardrobe()

  init() {
    super.init(room: Band.players * (900 + TileLight.wide * TileLight.rows + 12), rate: 60, ground: nil)
    isUserInteractionEnabled = false
  }

  required init(coder: NSCoder) { fatalError("made in code") }

  /// A row's height when four of them fill so much.
  static func row(_ height: Double, gap: Double) -> Double { max(40, (height - 3 * gap) / 4) }

  /// In a row so high: a face's radius, and how far down it begins, so that it and the two rows of words under it (40
  /// points) stand in the middle together.
  static func face(_ height: Double) -> (radius: Double, top: Double) {
    let r = max(16, min(38, (height - 42) / 2))
    return (r, max(2, (height - 2 * r - 44) / 2))
  }
  /// The foot of a row, where the words about its loop stand: no notes are drawn there.
  static let foot = 24.0

  override func compose(now: CFTimeInterval, dt: Double) -> Bool {
    guard let band = band, Double(bounds.width) > left + 60 else { return true }
    let still = band.step(now), pictures = band.pictures?() ?? [], h = LoopRows.row(Double(bounds.height), gap: gap), w = Double(bounds.width)
    let (r, top) = LoopRows.face(h), count = counting?() ?? 0
    for t in 0..<Band.players {
      let y = Double(t) * (h + gap), ink = Ink.track(t)
      let dots = wardrobe.dots(t, t < pictures.count ? pictures[t] : nil, radius: r)
      PictureLight.draw(dots, in: &list, x: left / 2 - 4, y: y + top + r, radius: r, ink: ink, at: band.faces[t].at, muted: band.muted[t])
      let tile = band.tile(t, count: count)
      TileLight.draw(tile.state, tile.ring, in: &list, x: left, y: y, width: w - left, height: h, ink: ink, columns: TileLight.wide, foot: LoopRows.foot)
    }
    return still
  }
}

/// The players' twelve loops beside each other: a row is a player, a column a part of the song.
final class LoopPlaces: LightSurface {
  var band: Band?
  /// Beats of count-in still to go; beats to the bar line where others come in. Read as it draws.
  var counting: (() -> Int)?
  var toGo: (() -> Double?)?
  /// A tile's width, and the gaps beside it and under it, points.
  var tile = 68.0
  var column = 8.0
  var gap = 12.0

  init() {
    super.init(room: Band.players * Parts.most * (TileLight.columns * TileLight.rows + 12), rate: 60, ground: nil)
    isUserInteractionEnabled = false
  }

  required init(coder: NSCoder) { fatalError("made in code") }

  override func compose(now: CFTimeInterval, dt: Double) -> Bool {
    guard let band = band else { return true }
    let still = band.step(now), h = LoopRows.row(Double(bounds.height), gap: gap), count = counting?() ?? 0, near = Parts.near(band.parts, toGo: toGo?())
    for row in 0..<Parts.rows(band.parts) {
      for t in 0..<Band.players {
        let one = band.place(t, row, near: near, count: count)
        TileLight.draw(one.state, one.ring, in: &list, x: Double(row) * (tile + column), y: Double(t) * (h + gap), width: tile, height: h, ink: Ink.track(t),
                       bars: t < band.parts.count ? band.parts[t].bars[row] : 0)
      }
    }
    return still && near == nil
  }
}

/// An arp's rings, and where they are.
final class ArpSurface: LightSurface {
  var rings: [ArpRing] = [] { didSet { if rings != oldValue { wake() } } }
  var ink = Ink.sky { didSet { if ink != oldValue { wake() } } }
  /// As rows of steps, not as rings.
  var rows = false { didSet { if rows != oldValue { wake() } } }
  /// The step each ring is at; empty: it does not play. Read as it draws.
  var at: (() -> [Int])?
  private var last: [Int] = []
  private var fresh = [0.0, 0.0, 0.0]
  private var turn = [0.0, 0.0, 0.0]

  init() {
    super.init(room: ArpLight.room, rate: 60, ground: nil)
    isUserInteractionEnabled = false
  }

  required init(coder: NSCoder) { fatalError("made in code") }

  override func compose(now: CFTimeInterval, dt: Double) -> Bool {
    let steps = at?() ?? [], still = UIAccessibility.isReduceMotionEnabled
    var rests = true
    for l in 0..<3 {
      // (stopped, it stands as it starts: the first step under the line)
      let to = l < steps.count ? max(0, steps[l]) : 0
      turn[l] = still ? Double(to) : ArpLight.turned(turn[l], to: to, of: l < rings.count ? rings[l].steps : 16, dt: dt)
      if turn[l] != Double(to) { rests = false }
      let moved = l < steps.count && (l >= last.count || last[l] != steps[l])
      fresh[l] = moved ? 1 : fresh[l] * pow(0.86, dt * 60)
      if fresh[l] < 0.01 { fresh[l] = 0 }
    }
    last = steps
    if rows {
      ArpLight.rows(rings, at: steps, fresh: still ? [0, 0, 0] : fresh, width: Double(bounds.width), height: Double(bounds.height), ink: ink, in: &list)
      return steps.isEmpty && fresh.allSatisfy { $0 == 0 }
    }
    ArpLight.draw(rings, at: steps, turn: turn, fresh: still ? [0, 0, 0] : fresh, radius: Double(min(bounds.width, bounds.height)) / 2, ink: ink,
                  x: Double(bounds.width) / 2, y: Double(bounds.height) / 2, in: &list)
    return steps.isEmpty && rests && fresh.allSatisfy { $0 == 0 }
  }
}

/// An effect under a finger: across and up are its two knobs, and it is on while it is touched.
final class FieldSurface: LightSurface {
  /// Where its knobs stand, 0 ... 1, and whether it is on without a finger.
  var knobs = (x: 0.5, y: 0.5) { didSet { if knobs != oldValue { wake() } } }
  var stays = false { didSet { if stays != oldValue { wake() } } }
  /// The effect's number in the engine (below 0: none, it is a sound's own two knobs), its third knob, and its colour.
  var kind = 0 { didSet { if kind != oldValue { wake() } } }
  var third = 0.5 { didSet { if third != oldValue { wake() } } }
  var ink = Ink.bone { didSet { if ink != oldValue { wake() } } }
  /// How loud the sound is now, 0 ... 1. Read as it draws.
  var level: (() -> Double)?
  /// A sound without it and with it.
  var answer: SoundPictures.Answer? { didSet { if answer != oldValue { dress() } } }
  /// The finger is on the field at these knobs; nil: it left.
  var touched: (((x: Double, y: Double)?) -> Void)?

  private var before: [SoundPicture.Dot] = []
  private var after: [SoundPicture.Dot] = []
  private var finger: UITouch?
  private var on = 0.0
  private var time = 0.0
  private var gone = 0.0
  /// The knobs as they are drawn: on their way to where they are.
  private var drawn: (x: Double, y: Double)?
  private var called = 60.0
  private var ear = 0.0

  init() {
    super.init(room: FieldLight.room, rate: 60, ground: Ink.board)
    isMultipleTouchEnabled = false
    isAccessibilityElement = true
    accessibilityTraits = .allowsDirectInteraction
  }

  required init(coder: NSCoder) { fatalError("made in code") }

  private func dress() {
    before = answer?.before.dots(rings: 7) ?? []
    after = answer?.after.dots(rings: 7) ?? []
    wake()
  }

  private func place(_ t: UITouch) {
    let p = t.location(in: self), k = FieldLight.knobs(Double(p.x), Double(p.y), width: Double(bounds.width), height: Double(bounds.height))
    knobs = k
    touched?(k)
    wake()
  }

  override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
    guard finger == nil, let t = touches.first else { return }
    finger = t
    place(t)
  }
  override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) { if let t = finger, touches.contains(t) { place(t) } }
  override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) { end(touches) }
  override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) { end(touches) }

  private func end(_ touches: Set<UITouch>) {
    guard let t = finger, touches.contains(t) else { return }
    finger = nil
    touched?(nil)
    wake()
  }

  override func willMove(toWindow newWindow: UIWindow?) {
    super.willMove(toWindow: newWindow)
    if newWindow == nil, finger != nil {
      finger = nil
      touched?(nil)
    }
  }

  override func compose(now: CFTimeInterval, dt: Double) -> Bool {
    let target = finger != nil || stays ? 1.0 : 0.0
    on += (target - on) * (1 - pow(0.75, dt * 60))
    if abs(on - target) < 0.01 { on = target }
    // (its life: it hears a note begin, and answers at most twice a second)
    let still = UIAccessibility.isReduceMotionEnabled, loud = min(1, level?() ?? 0)
    called = min(60, called + dt)
    if on > 0.5, !still {
      time += dt
      gone += dt * EffectScene.pace(kind, knobs.y)
      if loud > 0.02, loud > ear * 1.35 + 0.01, called > 0.55 { called = 0 }
    }
    ear = max(loud, ear * pow(0.93, dt * 60))
    // (a knob that is somewhere else at once: the drawing gets there within a few frames, and nothing in it leaps)
    let near = 1 - pow(0.72, dt * 60), from = drawn ?? knobs
    var to = (x: from.x + (knobs.x - from.x) * near, y: from.y + (knobs.y - from.y) * near)
    if still || kind < 0 || abs(knobs.x - to.x) + abs(knobs.y - to.y) < 0.002 { to = knobs }
    drawn = to
    var s = FieldLight.Scene()
    s.width = Double(bounds.width)
    s.height = Double(bounds.height)
    s.now = EffectScene.Now(kind: kind, x: to.x, y: to.y, z: third, on: on, time: time, gone: gone, called: still ? 60 : called, ink: ink)
    s.before = before
    s.after = after
    grain = kind == 13 || kind == 10 ? 0.11 : 0
    list.box(x: 0, y: 0, width: s.width, height: s.height, corner: 0, Ink.board.mix(Ink.raised, 0.35 * on))
    FieldLight.draw(s, in: &list)
    // (one that is left on goes on living; one that is off stands still)
    return on == target && to == knobs && (on == 0 || still)
  }
}
