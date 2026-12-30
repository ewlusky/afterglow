// The look of both apps – the chord pad (Core/include/glow_quads.h): four quadrants that alter the chords the other hand
// plays. COLOUR is a joystick, SHAPE a small field, STRUM six strings, EFFECT a field of an effect; HOLD is the round one in
// the middle. Where each stands, what a place on it is on a Lightpad, and how it is lit.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/DeskTests.swift).

import Foundation
import GlowKit

enum Quad {
  static let colour = 0, shape = 1, strum = 2, effect = 3, hold = 4, count = 5
  /// The same colours as on the Lightpad (glow_quads.c, its lights).
  static let warm = RGB(0xFFA94D), blue = RGB(0x4D9DFF), green = RGB(0x5CE08A)

  /// What each direction of the joystick makes of a chord, clockwise from up; the first: none.
  static let colours = ["Colour", "Maj/min", "Aug", "7", "7sus4", "Sus4", "Sus2", "Add", "Dim"]
  static func colour(_ c: Int) -> String { colours.indices.contains(c) ? colours[c] : colours[0] }
  static func shape(turn: Int, wide: Int) -> String {
    let open = ["", "low voice", "wide"][min(2, max(0, wide))]
    let turned = turn == 0 ? "" : (turn > 0 ? "up " : "down ") + "\(abs(turn))"
    let said = [turned, open].filter { !$0.isEmpty }.joined(separator: ", ")
    return said.isEmpty ? "As played" : said.prefix(1).uppercased() + said.dropFirst()
  }

  // MARK: where they stand

  struct Board: Equatable {
    let width: Double
    let height: Double
    let gap: Double
    init(width: Double, height: Double) {
      self.width = max(1, width)
      self.height = max(1, height)
      gap = min(self.width, self.height) < 420 ? 6 : 10
    }
    var cell: (w: Double, h: Double) { ((width - gap) / 2, (height - gap) / 2) }
    func corner(_ q: Int) -> (x: Double, y: Double) { (Double(q & 1) * (cell.w + gap), Double(q >> 1) * (cell.h + gap)) }
    /// HOLD's own radius.
    var middle: Double { min(width, height) * 0.115 }
    var letters: Double { max(11, min(18, min(cell.w, cell.h) * 0.1)) }

    func onHold(_ x: Double, _ y: Double) -> Bool { hypot(x - width / 2, y - height / 2) <= middle * 1.1 }
    /// The quadrant or HOLD under a place.
    func quad(_ x: Double, _ y: Double) -> Int { onHold(x, y) ? Quad.hold : (x >= width / 2 ? 1 : 0) + (y >= height / 2 ? 2 : 0) }

    /// A place as a Lightpad tells it. Its quadrants are two lights of five wide and have a row of lights between them: here
    /// they fill the view, and what is between them on the pad is the gap.
    private func along(_ v: Double, _ long: Double) -> Int {
      let side = (long - gap) / 2, at = min(long, max(0, v))
      let p = at <= side ? at / side * 800 : at < side + gap ? 800 + (at - side) / gap * 400 : 1200 + (at - side - gap) / side * 800
      return Int(p.rounded())
    }
    func pad(_ x: Double, _ y: Double) -> (x: Int, y: Int) { (along(x, width), along(y, height)) }

    /// How far the joystick is drawn from its middle; the ring round it has a dot for every way.
    var stick: Double { min(cell.w, cell.h) * 0.16 }
    var ring: Double { stick * 1.25 }
    static func way(_ c: Int) -> (x: Double, y: Double) {
      guard c > 0 else { return (0, 0) }
      let a = Double(c - 1) * Double.pi / 4
      return (sin(a), -cos(a))
    }
    /// All eight words are there; on a smaller one (what is on the glass while a Lightpad is played) only the one that counts.
    var words: Bool { min(cell.w, cell.h) >= 110 }
    var small: Double { max(10, min(15, min(cell.w, cell.h) * 0.08)) }
    /// How wide one of the joystick's words is, about, and where its middle stands: along the quadrant's edges, where there is
    /// more room than on a circle, and the one towards HOLD above that.
    func wide(_ c: Int) -> Double { Double(Quad.colour(c).count) * 0.6 * small }
    func word(_ c: Int) -> (x: Double, y: Double) {
      let w = Board.way(c), left = wide(c) / 2 + small * 0.35, high = small * 0.95
      let x = abs(w.x) < 0.1 ? cell.w / 2 : w.x < 0 ? left : cell.w - left
      if c == 4 { return (x, cell.h - middle * 1.1 - small * 0.8) }
      return (x, abs(w.y) < 0.1 ? cell.h / 2 : w.y < 0 ? high : cell.h - high)
    }
  }

  // MARK: drawing

  struct Scene {
    var width = 300.0
    var height = 300.0
    var state = GlowQuads.State()
    /// How strongly each quadrant and HOLD is lit, 0 ... 1, and how much each string still swings.
    var lit = [Double](repeating: 0, count: Quad.count)
    var ring = [Double](repeating: 0, count: GlowQuads.strings)
    /// The effect's colour.
    var ink = RGB(0xC58CFF)
    var time = 0.0
    var calm = false
  }

  private static let pieces = 24, field = 7
  /// The most shapes a picture comes to.
  static let room = 4 + (2 + 8 + 2) + 3 * 7 + GlowQuads.strings * pieces + (field * field + 3) + 4
  static let night = RGB(0x17141D)

  static func draw(_ s: Scene, in list: inout LightList) {
    let b = Board(width: s.width, height: s.height), (w, h) = b.cell, small = min(w, h), corner = min(20, small * 0.14)
    let inks = [warm, blue, green, s.ink], st = s.state
    for q in 0..<4 {
      let at = b.corner(q), on = min(1, max(0, s.lit[q]))
      list.tile(x: at.x, y: at.y, width: w, height: h, corner: corner, foot: night.mix(inks[q], 0.1 + 0.14 * on), head: night.mix(inks[q], 0.26 + 0.24 * on))
    }
    // COLOUR: a stick that leans the way the chord is altered
    let c = b.corner(colour), cx = c.x + w / 2, cy = c.y + h / 2, way = Board.way(st.colour), on = s.lit[colour]
    list.ring(cx, cy, b.ring, line: 2, night.mix(warm, 0.55))
    for i in 1...8 {
      let d = Board.way(i), mine = i == st.colour
      list.dot(cx + d.x * b.ring, cy + d.y * b.ring, mine ? small * 0.034 : small * 0.018, mine ? .white : night.mix(warm, 0.8))
    }
    if st.colour > 0 { list.glow(cx + way.x * b.stick, cy + way.y * b.stick, b.stick * 1.7, warm, alpha: 0.5) }
    list.dot(cx + way.x * b.stick * 0.5, cy + way.y * b.stick * 0.5, b.stick * 0.82, night.mix(warm, 0.62 + 0.38 * on))
    // SHAPE: turned over upwards and downwards, and opened to the right
    let sh = b.corner(shape), sw = w / 3, sy = h / 7
    for col in 0..<3 { for row in 0..<7 {
      let here = col == st.wide && row == 3 - st.turn, x = sh.x + (Double(col) + 0.5) * sw, y = sh.y + (Double(row) + 0.5) * sy
      list.dot(x, y, here ? sy * 0.42 : sy * 0.16, here ? .white : night.mix(blue, row == 3 || col == 0 ? 0.75 : 0.5))
    } }
    // STRUM: six strings, the low one on the left
    let g = b.corner(strum)
    for i in 0..<GlowQuads.strings {
      let x = g.x + (Double(i) + 0.5) * w / Double(GlowQuads.strings), swing: Double = s.calm ? 0 : s.ring[i] * w * 0.035
      let ink = night.mix(green, 0.7).mix(.white, s.ring[i]), thick: Double = 3.4 - Double(i) * 0.36
      var was = (x: x, y: g.y + 4)
      for p in 1...pieces {
        let k = Double(p) / Double(pieces), off: Double = sin(Double.pi * k) * swing * sin(s.time * (70 + 11 * Double(i)))
        let now = (x: x + off, y: g.y + 4 + k * (h - 8))
        list.string(was.x, was.y, now.x, now.y, line: thick, ink)
        was = now
      }
    }
    // EFFECT: across is one knob, up another
    let f = b.corner(effect), ex = f.x + (0.06 + 0.88 * st.x) * w, ey = f.y + (0.94 - 0.88 * st.y) * h
    for i in 0..<field { for j in 0..<field {
      let x = f.x + (Double(i) + 0.5) * w / Double(field), y = f.y + (Double(j) + 0.5) * h / Double(field)
      let far = (pow(x - ex, 2) + pow(y - ey, 2)) / (small * small * 0.06), near = s.lit[effect] * exp(-far)
      list.dot(x, y, small * (0.012 + 0.022 * near), night.mix(s.ink, 0.55).mix(.white, near))
    } }
    if s.lit[effect] > 0.02 {
      list.glow(ex, ey, small * 0.3, s.ink, alpha: 0.6 * s.lit[effect])
      list.ring(ex, ey, small * 0.09, line: 3, .white, alpha: s.lit[effect])
    }
    // HOLD
    let mx = s.width / 2, my = s.height / 2, r = b.middle, held = s.lit[hold]
    list.dot(mx, my, r + b.gap, Ink.ground)
    if held > 0.02 { list.glow(mx, my, r * 1.7, .white, alpha: 0.3 * held) }
    list.dot(mx, my, r, RGB(0x35303B).mix(Ink.cream, held))
    list.ring(mx, my, r, line: 2, RGB(0x9C93A8).mix(.white, held))
  }
}
