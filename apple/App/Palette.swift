// AFTERGLOW for the iPhone – its colours: NOISE's, as the iPad page and a Lightpad have them.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import SwiftUI

/// The app's name as its screens show it: here alone, so that it changes in one place.
enum Brand {
  static let name = "AFTERGLOW"
}

/// A colour as the engine gives it: 0xRRGGBB.
struct RGB: Equatable, Hashable {
  var r: Double
  var g: Double
  var b: Double

  init(_ hex: UInt32) {
    r = Double((hex >> 16) & 255) / 255
    g = Double((hex >> 8) & 255) / 255
    b = Double(hex & 255) / 255
  }

  init(r: Double, g: Double, b: Double) {
    self.r = r
    self.g = g
    self.b = b
  }

  /// The way from this colour to another, t of the way (0 ... 1).
  func mix(_ o: RGB, _ t: Double) -> RGB {
    RGB(r: r + (o.r - r) * t, g: g + (o.g - g) * t, b: b + (o.b - b) * t)
  }

  func darker(_ k: Double) -> RGB { RGB(r: r * k, g: g * k, b: b * k) }

  /// Bright enough for dark letters on it.
  var light: Bool { 0.2126 * r + 0.7152 * g + 0.0722 * b > 90.0 / 255 }

  var color: Color { Color(red: r, green: g, blue: b) }
  var simd: SIMD4<Float> { SIMD4(Float(r), Float(g), Float(b), 1) }

  static let white = RGB(0xFFFFFF)
  static let black = RGB(0x000000)
}

enum Palette {
  /// The page behind everything, the panels on it, their edges, and a little lighter than a panel (the iPad page's).
  static let ground = RGB(0x0B0A10)
  static let panel = RGB(0x15141C)
  static let line = RGB(0x26242F)
  static let raised = RGB(0x1E1D27)
  static let text = RGB(0xECEBF2)
  static let dim = RGB(0x8E8AA0)
  /// Recording, everywhere.
  static let rec = RGB(0xFF3B4F)
  static let recSoft = RGB(0xFF8A96)
  /// A switch that is on; CHORDS on; ARP on.
  static let on = RGB(0xFFBA41)
  static let pink = RGB(0xFF5FA8)
  static let yellow = RGB(0xFFC93C)
  /// A sound whose colours are not known yet.
  static let unknown = RGB(0x7199FF)
}

extension Color {
  static let ground = Palette.ground.color
  static let panel = Palette.panel.color
  static let raised = Palette.raised.color
  static let line = Palette.line.color
  static let ink = Palette.text.color
  static let faint = Palette.dim.color
  static let rec = Palette.rec.color
  static let switchOn = Palette.on.color
  static let chordPink = Palette.pink.color
  static let arpYellow = Palette.yellow.color
}
