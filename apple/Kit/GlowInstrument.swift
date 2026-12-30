// GlowKit – what a module's own files say of it (modules/CONTRACT.md: module.json and sounds.json), as far as an instrument in
// the list of sounds goes. Nothing of Apple's here: it is tested on Linux too (KitTests/InstrumentTests.swift).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import Foundation
import GlowCore

/// A module of kind "sound": an instrument with sounds of its own, built into the app.
public struct GlowInstrument {
  public struct Row: Decodable {
    public let key: String
    public let name: String
    public let def: Double, min: Double, max: Double
    public let unit: String
    public let curve: String?
    public let choices: [String]?
    public let main: Bool?
    /// Whole numbers only.
    public var steps: Bool { ["bool", "enum", "count"].contains(unit) }
    public var isLog: Bool { curve == "log" }
  }
  public struct Sound {
    public let name: String
    public let family: String
    public let tags: [String]
    /// A value for every row, in their order.
    public let knobs: [Double]
  }
  private struct Port: Decodable { let kind: String, dir: String }
  private struct Look: Decodable { let colors: [String: String]? }
  private struct File: Decodable {
    let id: String, kind: String, family: String, name: String, about: String
    let tags: [String]?
    let rows: [Row], ports: [Port]
    let look: Look?
  }
  private struct Sounds: Decodable {
    struct One: Decodable { let name: String, family: String?, tags: [String]?, knobs: [String: Double]? }
    let sounds: [One]
  }

  /// "atelier.syn.example": never changes.
  public let id: String
  public let name: String
  public let about: String
  public let rows: [Row]
  public let sounds: [Sound]
  /// Its two colours, each 0xRRGGBB.
  public let colours: [UInt32]
  let soundIn: Int, soundOut: Int, controlOut: Int

  /// Nil: it is no instrument, or its files do not read.
  public init?(module: Data, sounds list: Data) {
    let d = JSONDecoder()
    guard let m = try? d.decode(File.self, from: module), let l = try? d.decode(Sounds.self, from: list), m.kind == "sound", !l.sounds.isEmpty else { return nil }
    func ports(_ kind: String, _ dir: String) -> Int { m.ports.filter { $0.kind == kind && $0.dir == dir }.count }
    guard ports("notes", "in") > 0, ports("sound", "out") > 0 else { return nil }
    (id, name, about, rows) = (m.id, m.name, m.about, m.rows)
    (soundIn, soundOut, controlOut) = (ports("sound", "in"), ports("sound", "out"), ports("control", "out"))
    sounds = l.sounds.map { s in
      Sound(name: s.name, family: s.family ?? m.family, tags: (m.tags ?? []) + (s.tags ?? []), knobs: m.rows.map { s.knobs?[$0.key] ?? $0.def })
    }
    func colour(_ k: String, _ or: UInt32) -> UInt32 { (m.look?.colors?[k]).flatMap { UInt32($0.dropFirst(), radix: 16) } ?? or }
    colours = [colour("accent", 0x5AA9E6), colour("glow", 0xE6C35A)]
  }

  /// The knobs that a track's own three move: the first of its best ones that turn smoothly. (-1: none)
  public var macros: [Int] {
    let some = rows.indices.filter { rows[$0].main == true && !rows[$0].steps }.prefix(3)
    return Array(some) + Array(repeating: -1, count: 3 - some.count)
  }

  /// The engine's category that a family of the browser's belongs to.
  public static func category(of family: String) -> Int {
    switch family {
    case "pluck": return Int(GLOW_CAT_PLUCK)
    case "bass": return Int(GLOW_CAT_BASS)
    case "lead", "winds", "voice": return Int(GLOW_CAT_LEAD)
    case "pad", "strings": return Int(GLOW_CAT_PAD)
    case "drums": return Int(GLOW_CAT_DRUMS)
    case "loops", "texture": return Int(GLOW_CAT_FX)
    default: return Int(GLOW_CAT_KEYS)
    }
  }
}
