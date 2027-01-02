// The look of both apps – the pads you play: a square of them (a melodic sound's 5 x 5, a kit's 4 x 4), every finger a note
// of its own (HandSurface.swift), and the light it makes (PadLight.swift).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import UIKit

/// The pads as they are: what each plays and how it looks at rest.
struct PadBoard: Equatable {
  var side = 5
  /// Row 0 at the bottom: `notes[row * side + column]`, -1 none.
  var notes: [Int] = Array(repeating: -1, count: 25)
  var tiles: [PadTile] = Array(repeating: PadTile(), count: 25)
  var ink = Ink.sun
}

final class PadSurface: HandSurface {
  /// Room round the pads for the light that spills over them, points.
  static let margin: CGFloat = 13

  /// What the pads show; a change is drawn at once.
  var board = PadBoard() {
    didSet {
      guard board != oldValue else { return }
      if board.side != oldValue.side { releaseAll() }
      ground = bare ? nil : board.ink.panel
      place()
      wake()
    }
  }
  /// Room for what a guide draws.
  private static let guided = 700
  /// Nothing is painted behind the pads: what they stand on shows through.
  let bare: Bool
  /// How strongly each pad sounds (0 ... 1), whoever plays it. Read as it draws.
  var sounding: (() -> [Float])?
  /// Beats to go before a loop is laid, and how far into this beat it is. Read as it draws.
  var counting: (() -> (count: Int, beat: Double))?
  /// What is drawn over the pads while it stands: their square's side and place, and seconds. Read as it draws.
  var guide: ((_ size: Double, _ at: (x: Double, y: Double), _ now: Double, inout LightList) -> Void)? { didSet { wake() } }
  /// The notes one finger adds (a chord's) are rings, not fingers of light.
  var chords = false

  private var ghosts: [Double] = Array(repeating: 0, count: 25)
  /// How strongly each pad is lit (PadLamp).
  private var lamps: [Double] = Array(repeating: 0, count: 25)
  private var dim = 0.0

  // where the pads are: a square as large as the view allows inside its margin, in its middle
  private var gx: CGFloat = 0
  private var gy: CGFloat = 0
  private var side: CGFloat = 0
  private var cell: CGFloat = 1

  init(bare: Bool = false) {
    self.bare = bare
    super.init(room: PadLight.room + PadSurface.guided, rate: 120, ground: bare ? nil : Ink.sun.panel)
    accessibilityLabel = "Pads"
    accessibilityHint = "The pads with a bright edge are the home note. Press, hold, slide and let go."
  }

  required init(coder: NSCoder) { fatalError("made in code") }

  override func layoutSubviews() {
    place()
    super.layoutSubviews()
  }

  private func place() {
    let w = bounds.width, h = bounds.height
    side = max(1, min(w, h) - 2 * PadSurface.margin)
    gx = (w - side) / 2
    gy = (h - side) / 2
    cell = side / CGFloat(max(1, board.side))
    semitone = cell
    reach = cell
    stride = cell * 0.085
  }

  override func spot(at p: CGPoint) -> (index: Int, note: Int)? {
    // (a finger in the margin plays the pad beside it)
    let m = PadSurface.margin
    guard p.x >= gx - m, p.x < gx + side + m, p.y >= gy - m, p.y < gy + side + m else { return nil }
    let last = board.side - 1
    let c = min(last, max(0, Int(floor((p.x - gx) / cell)))), r = min(last, max(0, Int(floor((gy + side - p.y) / cell))))
    let i = r * board.side + c
    return i < board.notes.count && board.notes[i] >= 0 ? (i, board.notes[i]) : nil
  }

  /// A finger of the app's own (`show(point:press:)`): on the pads at a place, 0 ... 1 of their square, from the top left.
  func show(_ at: CGPoint?, press: CGFloat) {
    show(point: at.map { CGPoint(x: gx + $0.x * side, y: gy + $0.y * side) }, press: press)
  }

  /// The finger that landed on a pad last: how hard it presses, how far it went to the right and up since (in pads), and when
  /// it landed. nil: none is there.
  func hand(on i: Int) -> (press: Double, right: Double, up: Double, since: CFTimeInterval)? {
    fingers.values.filter { $0.index == i }.max { $0.started < $1.started }.map {
      (pressure($0), Double(($0.x - $0.x0) / cell), Double(($0.y0 - $0.y) / cell), $0.started)
    }
  }

  private func middle(_ i: Int) -> CGPoint {
    CGPoint(x: gx + (CGFloat(i % board.side) + 0.5) * cell, y: gy + side - (CGFloat(i / board.side) + 0.5) * cell)
  }
  override func home() -> (at: CGPoint, step: CGSize)? {
    let c = CGPoint(x: gx + side / 2, y: gy + side / 2)
    func far(_ i: Int) -> CGFloat { hypot(middle(i).x - c.x, middle(i).y - c.y) }
    let homes = board.tiles.indices.filter { board.tiles[$0].kind == .home }
    guard let i = homes.min(by: { far($0) < far($1) }) else { return nil }
    return (middle(i), CGSize(width: i % board.side < board.side - 1 ? cell : -cell, height: cell))
  }
  override func drum(_ n: Int) -> CGPoint? { n >= 0 && n < board.side * board.side ? middle(n) : nil }

  // MARK: drawing

  override func compose(now: CFTimeInterval, dt: Double) -> Bool {
    let frames = dt * 60, corner = CGPoint(x: gx, y: gy)
    var scene = PadScene()
    scene.side = board.side
    scene.tiles = board.tiles
    scene.ink = board.ink
    scene.size = Double(side)
    scene.calm = UIAccessibility.isReduceMotionEnabled
    let c: (count: Int, beat: Double) = counting?() ?? (count: 0, beat: 0)
    scene.count = c.count
    scene.beat = c.beat

    var touches = lights(now: now, from: corner), rings: [PadRing] = []
    let held = Set(fingers.values.map { $0.index }), most = touches.map { $0.press }.max() ?? 0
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
    let open = opened(now: now, from: corner)
    rings += open

    // the pad under each finger lights as a whole (a drum: the one that was struck), and goes out when it is left
    if lamps.count != n { lamps = Array(repeating: 0, count: n) }
    var want = ghosts.map { $0 > 0 ? PadLamp.other(sounds: $0) : 0 }
    for f in fingers.values {
      let i = f.index < board.tiles.count && board.tiles[f.index].isDrum ? f.index : spot(at: CGPoint(x: f.x, y: f.y))?.index ?? f.index
      if want.indices.contains(i) { want[i] = max(want[i], PadLamp.finger(press: pressure(f), age: now - f.started, calm: scene.calm)) }
    }
    for i in 0..<n { lamps[i] = PadLamp.next(lamps[i], to: want[i], dt: dt) }
    scene.lit = lamps

    let target = held.isEmpty ? guide == nil ? 0.0 : 0.3 : 0.42
    dim += (target - dim) * (1 - pow(0.82, frames))
    if abs(dim - target) < 0.004 { dim = target }
    scene.dim = dim
    PadLight.draw(scene, touches: touches, rings: rings, at: (x: Double(gx), y: Double(gy)), in: &list)
    guide?(Double(side), (x: Double(gx), y: Double(gy)), now, &list)
    return guide == nil && fingers.isEmpty && !glows && lamps.allSatisfy { $0 == 0 } && open.isEmpty && dim == target && c.count == 0
  }
}
