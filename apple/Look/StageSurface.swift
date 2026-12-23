// The look of both apps – the stage under the fingers: tap a player and it stands in front, drag it and it is mixed
// (sideways between the ears, towards you louder), hold it and it is silent.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import UIKit

final class StageSurface: LightSurface {
  struct Player {
    var level = 0.8
    var pan = 0.0
  }

  /// The four players as they are. Read as it draws.
  var players: (() -> [Player])?
  var tapped: ((Int) -> Void)?
  var held: ((Int) -> Void)?
  /// A player is dragged: its level and its place between the ears; `done`: the finger let go.
  var mixed: ((Int, _ level: Double, _ pan: Double, _ done: Bool) -> Void)?
  /// How they sound, and their loops.
  var band: Band?

  private var wardrobe = Wardrobe()
  /// Where each is on its way to its place (a mix changed elsewhere moves it softly).
  private var shown: [(level: Double, pan: Double)] = []

  private struct Hold {
    let touch: UITouch
    let player: Int
    let from: CGPoint
    let level: Double
    let pan: Double
    var moves = false
    var done = false
    var latest: (level: Double, pan: Double)
  }
  private var hold: Hold?
  private var timer: Timer?

  init() {
    super.init(room: StageLight.room, rate: 60, ground: nil)
    isMultipleTouchEnabled = false
    isAccessibilityElement = false               // (the words under the players carry what they do)
  }

  required init(coder: NSCoder) { fatalError("made in code") }

  private var plan: StagePlan { StagePlan(width: Double(bounds.width), height: Double(bounds.height)) }

  private func places(_ list: [Player]) -> [StagePlan.Place] {
    let p = plan
    return list.indices.map { t in
      let s = t < shown.count ? shown[t] : (level: list[t].level, pan: list[t].pan)
      return p.place(t, level: s.level, pan: s.pan)
    }
  }

  // MARK: touch

  override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
    guard hold == nil, let t = touches.first, let list = players?() else { return }
    let at = t.location(in: self)
    guard let who = plan.player(Double(at.x), Double(at.y), places: places(list)) else { return }
    hold = Hold(touch: t, player: who, from: at, level: list[who].level, pan: list[who].pan, latest: (list[who].level, list[who].pan))
    timer = Timer.scheduledTimer(withTimeInterval: 0.5, repeats: false) { [weak self] _ in
      guard let self = self, let h = self.hold, !h.moves else { return }
      self.hold?.done = true
      UIImpactFeedbackGenerator(style: .medium).impactOccurred()
      self.held?(h.player)
      self.wake()
    }
  }

  override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) {
    guard var h = hold, touches.contains(h.touch), !h.done else { return }
    let at = h.touch.location(in: self), dx = at.x - h.from.x, dy = at.y - h.from.y
    if !h.moves {
      guard hypot(dx, dy) > 9 else { return }
      h.moves = true
      timer?.invalidate()
    }
    h.latest = plan.moved(h.player, dx: Double(dx), dy: Double(dy), level: h.level, pan: h.pan)
    hold = h
    mixed?(h.player, h.latest.level, h.latest.pan, false)
    wake()
  }

  override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) { end(touches, cancelled: false) }
  override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) { end(touches, cancelled: true) }

  private func end(_ touches: Set<UITouch>, cancelled: Bool) {
    guard let h = hold, touches.contains(h.touch) else { return }
    timer?.invalidate()
    hold = nil
    if h.moves {
      mixed?(h.player, h.latest.level, h.latest.pan, true)
    } else if !h.done, !cancelled {
      tapped?(h.player)
    }
    wake()
  }

  // MARK: drawing

  override func compose(now: CFTimeInterval, dt: Double) -> Bool {
    guard let all = players?(), all.count == StagePlan.players, let band = band, bounds.width > 100, bounds.height > 60 else { return true }
    let calm = UIAccessibility.isReduceMotionEnabled, k = calm ? 1 : 1 - pow(0.72, dt * 60)
    var still = band.step(now)
    if shown.count != all.count { shown = all.map { ($0.level, $0.pan) } }
    for t in all.indices {
      let dl = all[t].level - shown[t].level, dp = all[t].pan - shown[t].pan
      if abs(dl) + abs(dp) < 0.002 {
        shown[t] = (all[t].level, all[t].pan)
      } else {
        shown[t] = (shown[t].level + dl * k, shown[t].pan + dp * k)
        still = false
      }
    }
    let at = places(all), pictures = band.pictures?() ?? []
    StageLight.floor(plan, all.indices.map { StageLight.Light(place: at[$0], ink: Ink.track($0), on: band.glow[$0]) }, in: &list)
    for t in all.indices.sorted(by: { at[$0].floor < at[$1].floor }) {
      let dots = wardrobe.dots(t, t < pictures.count ? pictures[t] : nil, radius: at[t].radius * FaceLife.inside)
      band.faces[t].draw(dots, in: &list, x: at[t].x, y: at[t].y, radius: at[t].radius, ink: Ink.track(t), muted: band.muted[t], calm: calm,
                    grain: at[t].radius > 60 ? 2 : 1)
    }
    return still && hold == nil
  }
}
