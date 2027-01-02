// ATELIER for the iPad – what the pads and the keys on the glass are laid out as: the seven touch layouts
// (Core/touch/glow_made.c) in words and as shapes to draw, and how a note looks in the key.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/DeskTests.swift): what is drawn is what plays.

import Foundation
import GlowKit
import GlowCore

/// How the notes of a track look: in the scale or not, how near home; or a kit's drums.
struct NoteLook {
  let engine: GlowEngine
  let sound: Int
  let kit: Bool
  let key: Int
  let minor: Bool
  /// The semitones over the key that are in the scale.
  let scale: [Int]

  init(engine: GlowEngine, track: Int) {
    self.engine = engine
    sound = Int(engine.get(GS_NOW_SOUND, track))
    kit = engine.soundIsKit(sound)
    let k = Int(engine.get(GS_KEY))
    key = k
    let own = (0..<12).filter { engine.inScale(note: 60 + k + $0) }
    scale = own
    minor = !own.contains(4) && own.contains(3)
  }

  /// A kit's first drum.
  static let drums = 36

  func tile(_ note: Int) -> PadTile {
    if kit {
      let pad = note - NoteLook.drums
      guard pad >= 0, pad < 16 else { return PadTile() }
      let name = engine.kitPadName(sound, pad: pad)
      return PadTile(kind: .drum(PadTile.weight(ofDrum: name)), label: name)
    }
    guard note >= 0, note < 128 else { return PadTile() }
    let over = (((note - key) % 12) + 12) % 12
    return PadTile(kind: over == 0 ? .home : scale.contains(over) ? .scale : .outside, strength: Home.strength(over, minor: minor))
  }
}

enum Layouts {
  static let count = Int(GLOW_MADE_N)
  static let drums = Int(GLOW_MADE_DRUMS)
  static let names = ["Keys", "Harp", "Bass neck", "Ribbons", "Chord columns", "Square", "Drums"]
  static let says = ["Rows a fourth apart", "Drag to strum", "Four strings, firm pitch", "Long slides, in tune", "Any three up are a chord", "Notes, and two knobs at once", "Sixteen drums"]

  /// A layout's zones as Core/touch/glow_made.c has them.
  static func zones(_ layout: Int) -> [TouchLayout.Zone] {
    guard layout >= 0, layout < count else { return [] }
    var made = withUnsafeBytes(of: GLOW_MADE) { $0.bindMemory(to: glow_layout.self)[layout] }
    return withUnsafeBytes(of: &made.zone) { raw in
      raw.bindMemory(to: glow_zone.self).compactMap { z -> TouchLayout.Zone? in
        let kind: TouchLayout.Zone.Kind
        switch Int(z.kind) {
        case Int(GLOW_Z_GRID): kind = .grid
        case Int(GLOW_Z_STRIP): kind = .strip
        case Int(GLOW_Z_XY): kind = .square
        case Int(GLOW_Z_BUTTON): kind = .button
        default: return nil
        }
        return TouchLayout.Zone(kind: kind, x: Double(z.x), y: Double(z.y), w: Double(z.w), h: Double(z.h), columns: Int(z.cols), rows: Int(z.rows),
                                degrees: z.degrees != 0, rowStep: Int(z.row_step), base: Int(z.base), control: Int(z.control), control2: Int(z.control2), springs: z.spring != 0)
      }
    }
  }

  /// A layout on a track, as it looks and plays.
  static func layout(_ n: Int, look: NoteLook) -> TouchLayout {
    // (a kit's drums start at 36; the others count from the key over the C in the middle of the pads: glow_play.c)
    let home = look.kit ? NoteLook.drums : 48 + look.key
    return TouchLayout(zones(n), home: home, scale: look.kit ? Array(0..<12) : look.scale) { note, _ in look.tile(note) }
  }
}

/// How a person wants the keys on the glass: on every page, and in every song.
struct KeyLook: Codable, Equatable {
  var colours = KeyColours.octave
  var names = KeyNames.homes
  /// How many rows stand over each other, and how many octaves are in one.
  var rows = 2
  var octaves = 2

  static let mostRows = 3
  /// How many octaves fit in a row so wide: no white key is narrower than a fingertip needs.
  static func most(width: Double, rows: Int) -> Int { min(rows > 2 ? 2 : rows > 1 ? 3 : 4, max(1, Int(width / 7 / 34))) }

  private static let name = "desk.keylook.v1"
  static func kept(in store: UserDefaults) -> KeyLook? { store.data(forKey: name).flatMap { try? JSONDecoder().decode(KeyLook.self, from: $0) } }
  func keep(in store: UserDefaults) { if let data = try? JSONEncoder().encode(self) { store.set(data, forKey: KeyLook.name) } }
}

/// The keys on the glass: from which C, and how many.
enum Keys {
  /// A LUMI's own: two octaves.
  static let lumi = 14
  static let lowest = 24, highest = 84

  static func board(low: Int, whites: Int, ink: Ink, look: NoteLook, as keys: KeyLook = KeyLook(colours: .player, names: .none), rows: Int = 1, chords: Bool = false) -> KeyBoard {
    var b = KeyBoard()
    b.rows = look.kit ? 1 : rows
    b.low = look.kit ? NoteLook.drums : rows > 1 ? Keys.start(low, whites: whites, rows: rows) : low
    b.whites = look.kit ? 10 : whites
    (b.colours, b.names, b.home, b.chords) = (keys.colours, keys.names, look.key, chords)
    b.ink = ink
    b.tiles = (b.low...max(b.low, b.high)).map { look.tile($0) }
    return b
  }

  /// The C that so many rows can start from, so that they end at C8 at the latest.
  static func start(_ low: Int, whites: Int, rows: Int) -> Int { max(lowest, min(low, 108 - 12 * (whites / 7) * rows)) }

  /// How many white keys fingers can play in so much width.
  static func whites(width: Double) -> Int { min(29, max(8, Int(width / 46))) }

  /// The C to start from so that a note that sounds is in sight; as it is when it is already.
  static func follow(_ note: Int, low: Int, whites: Int) -> Int {
    var b = KeyBoard()
    b.low = low
    b.whites = whites
    if note >= low && note <= b.high { return low }
    let to = note < low ? note / 12 * 12 : (note / 12 - max(0, (whites - 1) / 7 - 1)) * 12
    return min(highest, max(lowest, to))
  }
}

extension Keys {
  static func high(low: Int, whites: Int) -> Int {
    var b = KeyBoard()
    b.low = low
    b.whites = whites
    return b.high
  }
}
