// The look of both apps – keys on the glass: every finger a note of its own that glides to the keys beside it, slides and
// presses (HandSurface.swift), drawn by KeyLight.swift. With real keys on the table it shows what they play.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import UIKit

final class KeySurface: HandSurface {
  /// Room round the keys for the light that spills over them, points.
  static let margin: CGFloat = 9
  /// The least a white key is wide when fingers play it.
  static let least: CGFloat = 44

  var board = KeyBoard() {
    didSet {
      guard board != oldValue else { return }
      if board.low != oldValue.low || board.whites != oldValue.whites { releaseAll() }
      ground = board.ink.panel
      place()
      wake()
    }
  }
  /// The notes that sound on this track, whoever plays them, by how loud (0 ... 1). Read as it draws.
  var sounding: (() -> [Int: Double])?

  private var ghosts: [Int: Double] = [:]

  init() {
    super.init(room: KeyLight.room, rate: 120, ground: Ink.sky.panel)
    accessibilityLabel = "Keys"
    accessibilityHint = "The key with a cream bar is the home note. Press, hold, slide and let go."
  }

  required init(coder: NSCoder) { fatalError("made in code") }

  private var keys: CGRect { bounds.insetBy(dx: KeySurface.margin, dy: KeySurface.margin) }

  override func layoutSubviews() {
    place()
    super.layoutSubviews()
  }

  private func place() {
    let white = max(1, keys.width) / CGFloat(max(1, board.whites))
    semitone = white * 7 / 12
    reach = max(1, keys.height * 0.35)
    stride = max(3, white * 0.09)
  }

  override func spot(at p: CGPoint) -> (index: Int, note: Int)? {
    let k = keys
    guard bounds.contains(p), k.width > 1, k.height > 1 else { return nil }
    // (a finger in the margin plays the key beside it)
    let x = min(k.width - 0.5, max(0, p.x - k.minX)), y = min(k.height - 0.5, max(0, p.y - k.minY))
    return board.key(atX: Double(x), y: Double(y), width: Double(k.width), height: Double(k.height)).map { ($0.note, $0.note) }
  }

  private func middle(_ note: Int) -> CGPoint? {
    let k = keys
    return board.keys(width: Double(k.width), height: Double(k.height)).first { $0.note == note }.map {
      CGPoint(x: k.minX + CGFloat($0.middle), y: k.minY + CGFloat($0.y + $0.h * ($0.black ? 0.6 : 0.72)))
    }
  }
  override func home() -> (at: CGPoint, step: CGSize)? {
    let all = board.tiles.indices.filter { board.tiles[$0].kind == .home }.compactMap { middle(board.low + $0) }
    guard let p = all.min(by: { abs($0.x - bounds.midX) < abs($1.x - bounds.midX) }) else { return nil }
    let white = keys.width / CGFloat(max(1, board.whites))
    return (p, CGSize(width: p.x + white < keys.maxX ? white : -white, height: reach))
  }
  override func drum(_ n: Int) -> CGPoint? { middle(board.low + n) }

  /// A finger that rolls on its key stays in tune; a semitone on, it sounds what it is over.
  override func glided(_ f: Finger) -> Double {
    let k = keys, dead = 0.35
    guard k.width > 1 else { return 0 }
    let to = board.pitch(atX: Double(f.x - k.minX), width: Double(k.width)), from = board.pitch(atX: Double(f.x0 - k.minX), width: Double(k.width))
    return (to - Double(f.note)) * min(1, max(0, (abs(to - from) - dead) / (1 - dead)))
  }

  override func compose(now: CFTimeInterval, dt: Double) -> Bool {
    let k = keys, corner = CGPoint(x: k.minX, y: k.minY), held = Set(fingers.values.map { $0.note }), live = sounding?() ?? [:]
    for n in Set(ghosts.keys).union(live.keys) {
      let target = live[n] ?? 0, g = ghosts[n] ?? 0, v = target > g ? target : g * pow(0.82, dt * 60)
      ghosts[n] = v < 0.03 ? nil : v
    }
    let open = opened(now: now, from: corner)
    KeyLight.draw(board, width: Double(k.width), height: Double(k.height), touches: lights(now: now, from: corner), rings: open, lit: ghosts, held: held,
                  calm: UIAccessibility.isReduceMotionEnabled, at: (x: Double(k.minX), y: Double(k.minY)), in: &list)
    return fingers.isEmpty && ghosts.isEmpty && open.isEmpty
  }
}
