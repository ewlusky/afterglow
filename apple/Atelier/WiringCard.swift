// ATELIER for the iPad – the card that shows whether the app's light is the draft's: every shape of the wiring table in the
// table's light, and a row of what that light is made of. The draft draws the same card with its own files
// (apple/tools/table/card.html), and a picture of one is a picture of the other when the shader and the view are right:
// that is the only way to see it, because nothing but a Mac runs them. This is apple/tools/table/card.js in Swift, and
// WiringLightTests holds one against the other: change them together.
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).

import Foundation

enum WiringCard {
  /// The colours the things take in turn: the four instruments'.
  private static let colours: [RGB] = [RGB(0xF7A92B), RGB(0x45CEF2), RGB(0x9478FF), RGB(0xF0509F)]

  /// The card for a view of so many points.
  static func draw(into light: inout TableLight, w: Double, h: Double) {
    let k: Double = min(w / 744, h / 1133), lv = 0.6, hit = 0.7
    var life = WireLife()
    (life.t, life.l, life.on, life.h, life.n, life.p) = (1.234, lv, true, hit, 5, 0.4)
    life.f = [WireLife.Finger(x: 0.3, y: -0.2, z: 0.8), WireLife.Finger(x: -0.6, y: 0.5, z: 0.3)]
    life.keys = [0: 1, 4: 1, 7: 0, 13: 1]
    life.str = [0, 0.5, 1, 0, 0.2, 0]
    life.b = (0..<24).map { i in
      let v: Double = (0.5 + 0.5 * sin(Double(i) * 1.7 + 0.3)) * 1000
      return (v + 0.5).rounded(.down) / 1000
    }
    // a thing as the table stands one: a pool of its light under it, its shape in line, its bead
    func stand(_ shape: WireShape, _ x: Double, _ y: Double, _ s: Double, _ yaw: Double, _ hx: Double, _ hy: Double, _ c: RGB) {
      light.pool(x, y, hx * s * 1.35, hy * s * 0.68 * 1.45, c, 0.15 + lv * 0.6 + hit * 0.12)
      var wire = Wire(x: x, y: y, s: s, yaw: yaw)
      shape.draw(&wire, life)
      let v: Double = (0.74 + lv * 0.34 + hit * 0.18) * min(max(0.5 + s * 0.62, 0.6), 1)
      light.paint(wire, c, strength: v, glow: 5 + lv * 6 + hit * 2)
      let g = wire.at(shape.grip)
      light.bead(g.x, g.y, min(max(4.7 * s, 3.4), 9), 1)
    }
    stand(.pad, w * 0.14, h * 0.2, k, 0, 54, 54, colours[0])
    stand(.keys, w * 0.5, h * 0.2, k, 0, 130, 44, colours[1])
    stand(.screen, w * 0.86, h * 0.2, k, 0, 76, 46, colours[2])
    for (i, shape) in WireShape.allCases.dropFirst(3).enumerated() {
      stand(shape, (Double(i % 6) + 0.5) * w / 6, h * 0.37 + Double(i / 6) * h * 0.118, k * 0.95, -0.35, 46, 46, colours[i % 4])
    }
    // what the light is made of: lines from faint to far too bright, one that fades, a ribbon, dots, a face that hides,
    // one that only adds light, and one that shades
    let y: Double = h * 0.945
    for (i, a) in [0.25, 0.5, 1, 1.6, 2.6].enumerated() {
      let n = Double(i)
      light.line(w * (0.04 + n * 0.07), y - 14 * k, w * (0.09 + n * 0.07), y + 14 * k, colours[1], a: a, w: 1.4 + n * 0.4, glow: 7)
    }
    light.line(w * 0.4, y - 12 * k, w * 0.56, y - 12 * k, colours[0], a: 1.4, w: 2, glow: 8, a2: 0.05)
    let p: [(Double, Double)] = (0..<25).map { i in
      let n = Double(i)
      return (w * 0.4 + n * w * 0.16 / 24, y + 10 * k + sin(n * 0.5) * 7 * k)
    }
    let across: [(Double, Double)] = p.indices.map { i in
      let a = p[max(0, i - 1)], b = p[min(24, i + 1)]
      let dx: Double = b.0 - a.0, dy: Double = b.1 - a.1
      let long: Double = hypot(dx, dy)
      return (-dy / long, dx / long)
    }
    for i in 0..<24 { light.piece(p[i].0, p[i].1, n: across[i], p[i + 1].0, p[i + 1].1, m: across[i + 1], colours[3], a: 0.6 + Double(i) * 0.05, w: 2.4, glow: 6) }
    light.dot(w * 0.62, y, 14 * k, colours[2], a: 0.8)
    light.dot(w * 0.67, y, 14 * k, colours[2], a: 1, core: 4 * k)
    light.dot(w * 0.72, y, 14 * k, colours[0], a: 1.9, core: 3 * k)
    func box(_ x0: Double, _ x1: Double) -> [(Double, Double)] { [(x0, y - 16 * k), (x1, y - 16 * k), (x1, y + 16 * k), (x0, y + 16 * k)] }
    light.line(w * 0.76, y, w * 0.97, y, colours[1], a: 1, w: 2, glow: 7)
    light.face(box(w * 0.79, w * 0.83), TableLight.ink, a: 0.93)
    light.face(box(w * 0.85, w * 0.89), colours[3], a: 0.32, over: 0)
    let far = RGB(r: 0.17, g: 0.045, b: 0.25), near = RGB(r: 0.058, g: 0.024, b: 0.125)
    light.face(box(w * 0.91, w * 0.95).enumerated().map { (x: $0.element.0, y: $0.element.1, c: $0.offset < 2 ? far : near, a: 1) }, over: 1)
  }
}
