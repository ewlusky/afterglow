// The look of both apps – a touch layout on the glass: the pads, strips, square and button that a kind of sound brings
// (Core/include/glow_layout.h), drawn as the plain pads are: a bigger dot is closer to home.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here. Places are cells of the square, 15 a side, from its top left.

import Foundation

struct TouchLayout: Equatable {
  static let cells = 15.0

  /// A zone of a layout as Core/touch/glow_made.c writes it (its rules: Core/touch/layouts.md).
  struct Zone: Equatable {
    enum Kind { case grid, strip, square, button }
    var kind: Kind
    var x: Double, y: Double, w: Double, h: Double
    // a grid's
    var columns = 0, rows = 0
    var degrees = false
    var rowStep = 0
    var base = 0
    // a strip's, a square's (across, then up) or a button's
    var control = 0, control2 = 0
    var springs = false
  }

  struct Pad: Equatable {
    let x: Double, y: Double, w: Double, h: Double
    /// -1: none.
    let note: Int
    let tile: PadTile
  }

  private(set) var pads: [Pad] = []
  private(set) var controls: [Zone] = []

  init() {}

  /// `home`: the MIDI note the pads count from; `scale`: the semitones over it that are in the scale; `tile`: how a note
  /// looks (its index is its pad's, for a kit).
  init(_ zones: [Zone], home: Int, scale: [Int], tile: (_ note: Int, _ index: Int) -> PadTile) {
    let steps = scale.isEmpty ? Array(0..<12) : scale
    for z in zones {
      guard z.kind == .grid, z.columns > 0, z.rows > 0 else {
        controls.append(z)
        continue
      }
      let w = z.w / Double(z.columns), h = z.h / Double(z.rows)
      for r in 0..<z.rows {
        for c in 0..<z.columns {
          var note = home + z.base
          if z.degrees {
            let d = c + r * (z.rowStep > 0 ? z.rowStep : steps.count)
            note += 12 * (d / steps.count) + steps[d % steps.count]
          } else {
            note += c + r * (z.rowStep > 0 ? z.rowStep : 12)
          }
          if note < 0 || note > 127 { note = -1 }
          let i = pads.count
          pads.append(Pad(x: z.x + Double(c) * w, y: z.y + z.h - Double(r + 1) * h, w: w, h: h, note: note, tile: note < 0 ? PadTile() : tile(note, i)))
        }
      }
    }
  }

  /// The pad under a place; nil: none, or a control.
  func pad(_ x: Double, _ y: Double) -> Int? { pads.firstIndex { x >= $0.x && x < $0.x + $0.w && y >= $0.y && y < $0.y + $0.h } }

  /// Where a control stands along a zone: its ends are easy to reach (layouts.md 4.2).
  static func along(_ value: Double, _ length: Double) -> Double { 0.6 + min(1, max(0, value)) * (length - 1.2) }
}

enum LayoutLight {
  /// The lights of the square the halftone stands on, a side; the most shapes it all comes to.
  static let lattice = 40
  static let room = lattice * lattice + 400

  /// `lit`: the notes that sound without a finger, by how loud. `lamps`: how strongly a pad is lit by the finger on it
  /// (PadLamp), by its place in `pads`.
  /// `values`: the four controls (three knobs of the sound, the hold pedal). `size`: the square, points.
  static func draw(_ l: TouchLayout, values: [Double], touches: [PadTouch], rings: [PadRing], lit: [Int: Double] = [:], lamps: [Int: Double] = [:], dim: Double = 0, calm: Bool = false,
                   size: Double, ink: Ink, at o: (x: Double, y: Double), in list: inout LightList) {
    let u = size / TouchLayout.cells, gap = max(2, u * 0.22)
    func low(_ c: RGB) -> RGB { dim > 0.01 ? c.mix(ink.panel, min(1, dim * 1.15)) : c }
    for (i, p) in l.pads.enumerated() {
      let x = o.x + p.x * u + gap / 2, y = o.y + p.y * u + gap / 2, w = p.w * u - gap, h = p.h * u - gap, q = min(w, h)
      let face = p.tile.face(ink), sounds = p.note >= 0 ? lit[p.note] ?? 0 : 0
      list.box(x: x, y: y, width: w, height: h, corner: min(9, q * 0.2), low(face.fill).mix(ink.main, max(0.55 * sounds, lamps[i] ?? 0)),
               lift: PadLamp.lift, rim: PadLamp.rim)
      list.dot(x + w / 2, y + h * (p.tile.isDrum ? 0.61 : 0.5), q * face.radius, dim > 0.01 && p.tile.kind != .home ? face.dot.mix(ink.panel, dim * 0.35) : face.dot)
    }
    let bed = ink.deep.mix(Ink.ground, 0.35)
    for z in l.controls {
      let x = o.x + z.x * u + gap / 2, y = o.y + z.y * u + gap / 2, w = z.w * u - gap, h = z.h * u - gap
      func value(_ c: Int) -> Double { c < values.count ? min(1, max(0, values[c])) : 0.5 }
      switch z.kind {
      case .grid: break
      case .button:
        let on = value(z.control) > 0.5
        list.box(x: x, y: y + h * 0.12, width: w, height: h * 0.76, corner: min(9, h * 0.2), on ? ink.high : ink.deep.mix(ink.rest, 0.5))
      case .strip:
        let v = value(z.control), tall = h * 0.72, cy = y + h / 2
        list.box(x: x, y: cy - tall / 2, width: w, height: tall, corner: tall / 2, bed)
        let n = max(5, Int(z.w)), at = o.x + (z.x + TouchLayout.along(v, z.w)) * u
        for i in 0..<n {
          let f = Double(i) / Double(n - 1), px = o.x + (z.x + TouchLayout.along(f, z.w)) * u
          // (one that springs back is told from its middle outwards, else from its end: how far it has been pushed)
          let on = z.springs ? (f - 0.5) * (f - v) <= 0 && abs(v - 0.5) > 0.02 : f <= v
          let r = z.springs ? u * (0.16 + 0.3 * abs(f - 0.5) * 2) : u * (0.16 + 0.32 * f)
          list.dot(px, cy, r, on ? ink.main : ink.deep.mix(ink.rest, 0.45))
        }
        list.dot(at, cy, u * 0.78, Ink.cream)
      case .square:
        list.box(x: x, y: y, width: w, height: h, corner: u * 0.7, bed)
        for j in 0..<5 { for i in 0..<11 { list.dot(x + w * (Double(i) + 0.5) / 11, y + h * (Double(j) + 0.5) / 5, u * 0.13, ink.rest) } }
        let px = o.x + (z.x + TouchLayout.along(value(z.control), z.w)) * u, py = o.y + (z.y + z.h - TouchLayout.along(value(z.control2), z.h)) * u
        list.ring(px, py, u * 1.05, line: u * 0.28, Ink.cream)
      }
    }
    // (fingers on a control move it: only those on the pads leave their light)
    let pitch = size / Double(lattice)
    PadLight.light(touches, rings, columns: lattice, rows: lattice, pitch: pitch, z: size / 414, ink: ink, calm: calm, at: o, in: &list)
  }
}
