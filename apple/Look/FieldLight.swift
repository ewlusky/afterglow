// The look of both apps – an effect as a field to touch: across is one of its knobs, up is another. The field is a drawing of
// what the effect does (EffectScene.swift), which the finger moves; small in its corner is what it does to a sound, measured
// (white: what it adds; dark: what it takes away).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here.

import Foundation

enum FieldLight {
  /// The drawing, two pictures, the finger.
  static let room = max(EffectScene.room, 30 * 30) + 2900 + 20
  static let margin = 26.0

  struct Scene {
    var width = 264.0
    var height = 264.0
    /// The effect, its knobs (the finger stands at x and y, 0 ... 1 across and up), and how it lives.
    var now = EffectScene.Now()
    var before: [SoundPicture.Dot] = []
    var after: [SoundPicture.Dot] = []
  }

  static func spot(_ s: Scene) -> (x: Double, y: Double) {
    (margin + min(1, max(0, s.now.x)) * (s.width - 2 * margin), margin + (1 - min(1, max(0, s.now.y))) * (s.height - 2 * margin))
  }
  /// The knobs under a place, points from the field's top left.
  static func knobs(_ x: Double, _ y: Double, width: Double, height: Double) -> (x: Double, y: Double) {
    (min(1, max(0, (x - margin) / max(1, width - 2 * margin))), min(1, max(0, 1 - (y - margin) / max(1, height - 2 * margin))))
  }

  static func draw(_ s: Scene, in list: inout LightList) {
    if s.now.kind < 0 { return sound(s, in: &list) }
    let p = spot(s), on = s.now.on, ink = s.now.ink
    if on > 0.02 { list.glow(p.x, p.y, 70, ink.main, alpha: 0.4 * on) }
    EffectScene.draw(s.now, width: s.width, height: s.height, margin: margin, in: &list)
    // (the picture has its corner to itself: the knobs' names have the two others)
    let r = min(34, min(s.width, s.height) * 0.13)
    if !s.before.isEmpty {
      list.dot(s.width - 14 - r, 14 + r, r * 1.12, Ink.board, alpha: 0.8)
      PictureLight.changed(s.before, to: s.after, in: &list, x: s.width - 14 - r, y: 14 + r, radius: r, ink: ink, strength: 0.55 + 0.45 * on)
    }
    // where the two knobs stand, along the edges, and a light under the finger
    let mark = ink.rest.mix(ink.high, on)
    list.box(x: margin, y: s.height - 6, width: s.width - 2 * margin, height: 2, corner: 1, ink.deep)
    list.box(x: 4, y: margin, width: 2, height: s.height - 2 * margin, corner: 1, ink.deep)
    list.box(x: p.x - 12, y: s.height - 7, width: 24, height: 4, corner: 2, mark)
    list.box(x: 3, y: p.y - 12, width: 4, height: 24, corner: 2, mark)
    list.glow(p.x, p.y, 26, ink.hot, alpha: 0.06 + 0.26 * on)
  }

  /// No effect (a kind below 0): two knobs of a sound, and the sound itself behind the finger, as large as the field lets it be.
  private static func sound(_ s: Scene, in list: inout LightList) {
    let step = max(12, max(s.width, s.height) / 30), nx = Int(s.width / step), ny = Int(s.height / step), p = spot(s), on = s.now.on
    for i in 0..<nx { for j in 0..<ny {
      let x = (Double(i) + 0.5) * s.width / Double(nx), y = (Double(j) + 0.5) * s.height / Double(ny)
      let near = on > 0.01 ? on * exp(-(pow(x - p.x, 2) + pow(y - p.y, 2)) / 2600) : 0
      list.dot(x, y, 0.6 + 1.5 * near, Ink.edge.mix(.white, 0.1).mix(Ink.cream, near))
    } }
    let r = min(s.width, s.height) * 0.41
    PictureLight.changed(s.before, to: s.after, in: &list, x: s.width / 2, y: s.height / 2 + r * 0.1, radius: r, ink: s.now.ink, strength: 0.42 + 0.58 * on)
    if on > 0.02 { list.glow(p.x, p.y, 54, .white, alpha: 0.35 * on) }
    list.dot(p.x, p.y, 17, Ink.ground, alpha: 0.35 + 0.3 * on)
    list.ring(p.x, p.y, 17, line: 3.4, Ink.cream.mix(Ink.bone.rest, 1 - on))
    list.dot(p.x, p.y, 5, Ink.cream.mix(Ink.bone.rest, 1 - on))
  }
}

extension PictureLight {
  /// A sound (`before`) and what became of it (`after`): what is left of it in its colour, what was added in white, what
  /// was taken away as its shadow, or (`hollow`) as an empty ring, which is seen on a dark page too. `strength`: 1 lit, less:
  /// it stands ready.
  static func changed(_ before: [SoundPicture.Dot], to after: [SoundPicture.Dot], in list: inout LightList, x: Double, y: Double, radius: Double, ink: Ink,
                      strength: Double, at: Double? = nil, hollow: Bool = false) {
    let dark = ink.deep.mix(Ink.ground, 0.45)
    func tone(_ c: RGB) -> RGB { strength >= 1 ? c : dark.mix(c, strength) }
    func here(_ time: Double) -> Bool { at.map { abs($0 - time) < 0.035 } ?? false }
    guard before.count == after.count else {
      draw(before, in: &list, x: x, y: y, radius: radius, ink: ink)
      return
    }
    for (a, b) in zip(before, after) {
      let px = x + a.x * radius, py = y + a.y * radius
      if b.r > a.r + 0.0045 && b.value > 0.08 { list.dot(px, py, b.r * radius, tone(.white)) }
      if b.r < a.r - 0.0045 && a.value > 0.08 {
        if hollow { list.ring(px, py, max(1.6, a.r * radius), line: 1.1, ink.main.mix(ink.panel, 0.25)) } else { list.dot(px, py, a.r * radius, dark) }
      }
      let c = !a.on ? ink.faint : here(a.time) ? ink.hot : ink.rest.mix(ink.main, a.ring)
      list.dot(px, py, min(a.r, b.r) * radius, tone(c))
    }
  }
}
