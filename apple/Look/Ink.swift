// The look of both apps – its colours. Dark at rest; only what sounds glows.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// A colour is an instrument: the first (the stage's left pad) sun, the second (its keys) sky, the third (its right
// pad) orchid, the fourth (the extra one) iris. Cream is the home note, a value, or the whole mix. White is what a
// touch, a knob or an effect adds. Red is recording and nothing else.
//
// Nothing of Apple's is needed here, so that all that decides how things look runs and is tested on Linux too
// (apple/KitTests/LookTests.swift); LookViews.swift has what is SwiftUI's.

import Foundation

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

  var simd: SIMD4<Float> { SIMD4(Float(r), Float(g), Float(b), 1) }

  /// How bright it is to the eye (WCAG's relative luminance), and how far two stand apart (1 ... 21).
  var luminance: Double {
    func f(_ v: Double) -> Double { v <= 0.04045 ? v / 12.92 : pow((v + 0.055) / 1.055, 2.4) }
    return 0.2126 * f(r) + 0.7152 * f(g) + 0.0722 * f(b)
  }
  func contrast(_ o: RGB) -> Double {
    let a = luminance, b = o.luminance
    return (max(a, b) + 0.05) / (min(a, b) + 0.05)
  }
  /// The least of another colour mixed into this one that stands out from it so far.
  func lifted(to c: RGB, _ want: Double) -> RGB {
    for k in 1...100 {
      let m = mix(c, Double(k) / 100)
      if m.contrast(self) >= want { return m }
    }
    return c
  }

  static let white = RGB(0xFFFFFF)
  static let black = RGB(0x000000)
}

/// What an app is made of round its instruments' colours: the page, what stands on it, and the words. Each app wears one
/// (`Ink.worn`, in a file of its own); the instruments' colours, and what red and white mean, are the same in both.
struct InkCase {
  let ground: RGB, table: RGB, board: RGB, raised: RGB, edge: RGB
  let cream: RGB, quiet: RGB, dim: RGB, onLight: RGB
  /// The whole mix's own colour, from its ground to its hottest.
  let bone: (UInt32, UInt32, UInt32, UInt32, UInt32)

  /// Matte, a little violet, with cream words.
  static let matte = InkCase(ground: RGB(0x0B0A0D), table: RGB(0x121016), board: RGB(0x17151B), raised: RGB(0x2A2632), edge: RGB(0x35313D),
                             cream: RGB(0xF4ECDD), quiet: RGB(0xCFC7BC), dim: RGB(0xA79F98), onLight: RGB(0x17120A), bone: (0x2B2822, 0x8F877A, 0xD9CFBE, 0xF4ECDD, 0xFFFFFF))
  /// Dark glass, blue as a console's in a dark room, with white words.
  static let glass = InkCase(ground: RGB(0x05090E), table: RGB(0x070D13), board: RGB(0x0D1922), raised: RGB(0x1A2E3B), edge: RGB(0x2C4858),
                             cream: RGB(0xF2F8FB), quiet: RGB(0xC0D0D9), dim: RGB(0x93A8B4), onLight: RGB(0x06131B), bone: (0x1A2C36, 0x6E8794, 0xBFD3DD, 0xE6F1F6, 0xFFFFFF))
}

/// An instrument's colour in its five strengths, and what is made of them.
struct Ink: Equatable {
  /// A tile's ground; its matte self; lit; its rim or a lit word; white-hot.
  let deep: RGB
  let rest: RGB
  let main: RGB
  let high: RGB
  let hot: RGB
  /// The panel an instrument's page stands on, a switch on that panel, a line of words on it, and a dot that is silent.
  let panel: RGB
  let button: RGB
  let say: RGB
  let faint: RGB

  init(_ deep: UInt32, _ rest: UInt32, _ main: UInt32, _ high: UInt32, _ hot: UInt32) {
    self.deep = RGB(deep)
    self.rest = RGB(rest)
    self.main = RGB(main)
    self.high = RGB(high)
    self.hot = RGB(hot)
    panel = Ink.board.mix(self.deep, 0.55)
    button = panel.lifted(to: self.main, 1.36)
    say = self.high.mix(Ink.cream, 0.55)
    faint = self.rest.mix(Ink.ground, 0.62)
  }

  static let sun = Ink(0x4A2C08, 0xB96F12, 0xF7A92B, 0xFFD56B, 0xFFF3D0)
  static let sky = Ink(0x0A3745, 0x1B86A6, 0x45CEF2, 0xA5F0FF, 0xEDFCFF)
  static let orchid = Ink(0x43122F, 0x93286B, 0xD0429B, 0xFF9FD6, 0xFFF0FA)
  static let iris = Ink(0x24174F, 0x5534C4, 0x8160FF, 0xB9A6FF, 0xF1EDFF)
  /// What belongs to the whole mix.
  static let bone = Ink(worn.bone.0, worn.bone.1, worn.bone.2, worn.bone.3, worn.bone.4)

  /// The instruments' colours, in the order of the tracks.
  static let of: [Ink] = [sun, sky, orchid, iris]
  static func track(_ t: Int) -> Ink { of[((t % of.count) + of.count) % of.count] }

  /// Its neighbour among the colours, for what lies far behind (TerrainLight): a picture of one sound has more than one.
  var far: RGB {
    switch self {
    case .sun: return RGB(0xD8456B)
    case .sky: return RGB(0x6A5CFF)
    case .orchid: return RGB(0xFF7A4D)
    case .iris: return RGB(0x2FB4DC)
    default: return main
    }
  }

  /// The effects', none of them an instrument's: a filter, what bites, what sways, what repeats, a room.
  static let effects = [Ink(0x0C3B2A, 0x1F8A63, 0x3FD69C, 0x9DF5CE, 0xE9FFF6), Ink(0x4A1A12, 0xA8432F, 0xF27A5E, 0xFFB8A3, 0xFFF0EB),
                        Ink(0x3C3A0C, 0x8C871F, 0xD9D145, 0xF5F0A0, 0xFFFEEB), Ink(0x122B55, 0x2E62B8, 0x5C9BF5, 0xB3D2FF, 0xEEF5FF),
                        Ink(0x3A1C48, 0x81479E, 0xC27FE3, 0xE6C2F7, 0xFBF2FF)]
  /// By an effect's number in the engine (Effects).
  static func effect(_ kind: Int) -> Ink { effects[kind < 4 ? 0 : kind < 8 ? 1 : kind < 10 ? 2 : kind < 13 ? 3 : 4] }

  /// The parts of a drum kit (DrumPart), from the darkest to the lightest: told apart by how light they are as well as by hue.
  /// None is an instrument's own, and none is the red of recording.
  static let parts = [Ink(0x3F1A10, 0x9E4428, 0xE0714E, 0xFFB59B, 0xFFF0EA), Ink(0x281B52, 0x6D53CB, 0x9277F0, 0xC6B6FF, 0xF2EEFF),
                      Ink(0x0B3A34, 0x1C8C7A, 0x3FCDB4, 0x9DF2E2, 0xE9FFFA), Ink(0x1F3A12, 0x579033, 0x86CC58, 0xC4F2A4, 0xF4FFEC),
                      Ink(0x40390C, 0xA08A18, 0xE3CF45, 0xF7EDA0, 0xFFFDEB), Ink(0x2F3D47, 0x7799AD, 0xCFE3EE, 0xEAF5FB, 0xFFFFFF)]
  static func part(_ p: DrumPart) -> Ink { parts[p.rawValue] }

  // the page and what stands on it
  /// The iPhone's page; the iPad's.
  static let ground = worn.ground
  static let table = worn.table
  static let board = worn.board
  /// A button that belongs to no instrument.
  static let raised = worn.raised
  static let edge = worn.edge
  /// The home note, a value, a word.
  static let cream = worn.cream
  /// A quieter word; a word of something that is not there.
  static let quiet = worn.quiet
  static let dim = worn.dim
  /// Letters on a switch that is lit.
  static let onLight = worn.onLight
  /// Recording, and a word that says so.
  static let red = RGB(0xFF3A2B)
  static let redWord = RGB(0xFF9A8C)
}
