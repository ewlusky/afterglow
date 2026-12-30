// The look of both apps – an effect as a field to touch: across is one of its knobs, up is another, and behind the finger
// is what it does to a sound, measured (white: what it adds; dark: what it takes away).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here.

import Foundation

enum FieldLight {
  /// The lattice and two pictures.
  static let room = 24 * 24 + 2900
  static let margin = 26.0

  struct Scene {
    var width = 264.0
    var height = 264.0
    /// Where the finger stands, 0 ... 1 across and up.
    var x = 0.5
    var y = 0.5
    /// How far it is on, 0 ... 1.
    var on = 0.0
    var ink = Ink.bone
    var before: [SoundPicture.Dot] = []
    var after: [SoundPicture.Dot] = []
    /// Where the sound is while it is heard (SoundPicture.place); nil: silent.
    var at: Double?
  }

  static func spot(_ s: Scene) -> (x: Double, y: Double) {
    (margin + min(1, max(0, s.x)) * (s.width - 2 * margin), margin + (1 - min(1, max(0, s.y))) * (s.height - 2 * margin))
  }
  /// The knobs under a place, points from the field's top left.
  static func knobs(_ x: Double, _ y: Double, width: Double, height: Double) -> (x: Double, y: Double) {
    (min(1, max(0, (x - margin) / max(1, width - 2 * margin))), min(1, max(0, 1 - (y - margin) / max(1, height - 2 * margin))))
  }

  static func draw(_ s: Scene, in list: inout LightList) {
    let step = 12.0, nx = Int(s.width / step), ny = Int(s.height / step), p = spot(s)
    for i in 0..<nx { for j in 0..<ny {
      let x = (Double(i) + 0.5) * s.width / Double(nx), y = (Double(j) + 0.5) * s.height / Double(ny)
      let near = s.on > 0.01 ? s.on * exp(-(pow(x - p.x, 2) + pow(y - p.y, 2)) / 2600) : 0
      list.dot(x, y, 0.6 + 1.5 * near, Ink.edge.mix(.white, 0.1).mix(Ink.cream, near))
    } }
    // (as large as the field lets it be, and out of the way of nothing: the finger's ring lies over it)
    let r = min(s.width, s.height) * 0.41, x = s.width / 2, y = s.height / 2 + r * 0.1
    let ink = s.ink, k = 0.42 + 0.58 * s.on
    PictureLight.changed(s.before, to: s.after, in: &list, x: x, y: y, radius: r, ink: ink, strength: k, at: s.at)
    if s.on > 0.02 { list.glow(p.x, p.y, 54, .white, alpha: 0.35 * s.on) }
    list.dot(p.x, p.y, 17, Ink.ground, alpha: 0.35 + 0.3 * s.on)
    list.ring(p.x, p.y, 17, line: 3.4, Ink.cream.mix(Ink.bone.rest, 1 - s.on))
    list.dot(p.x, p.y, 5, Ink.cream.mix(Ink.bone.rest, 1 - s.on))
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
