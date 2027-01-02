// AFTERGLOW for the iPhone – what a player's sound goes through before it meets the others: four effects in a row, its own. Each
// kind of sound has a strip made for it, which leaves room for the other kinds: a bass keeps the bottom and gives up the boxy
// middle, a pad opens up above and steps back where the keys speak. A strip follows the player's sound until a hand changes it.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/LookTests.swift). Kit/GlowPlaces.swift puts them on the engine.

import Foundation
import GlowKit

struct PlayerStrip: Codable, Equatable {
  /// As many as the engine has places for a player (GlowPlaces.chain).
  static let long = 4

  /// What it is made for.
  enum Kind: String, Codable, CaseIterable {
    case low, middle, front, wide, drums

    init(_ shelf: Shelf) {
      switch shelf {
      case .bass: self = .low
      case .keys, .plucks, .mallets, .world: self = .middle
      case .leads, .brass, .winds: self = .front
      case .pads, .strings, .voices, .textures: self = .wide
      case .drums: self = .drums
      }
    }
    /// What it has turned on its effects, among all that is turned in a song.
    func wear(_ track: Int, _ turned: inout [String: [String: Double]]) {
      for (k, v) in PlayerStrip.knobs(self, track: track) where !v.isEmpty { turned[k] = v }
    }
    var name: String {
      switch self {
      case .low: return "Bass"
      case .middle: return "Keys and plucks"
      case .front: return "Leads"
      case .wide: return "Pads and strings"
      case .drums: return "Drums"
      }
    }
  }

  struct One: Codable, Equatable {
    /// The effect's sound (GlowPackSound.id).
    var sound: String
    /// It is passed by.
    var off = false
  }

  var kind: Kind
  /// A hand changed it: it stays as it is when the player gets another sound.
  var own = false
  private(set) var effects: [One?]

  init(_ kind: Kind) {
    self.kind = kind
    effects = PlayerStrip.made(kind).map { One(sound: $0.sound) }
    effects += Array(repeating: nil, count: PlayerStrip.long - effects.count)
  }
  init(from decoder: Decoder) throws {
    let c = try decoder.container(keyedBy: CodingKeys.self)
    kind = try c.decode(Kind.self, forKey: .kind)
    own = try c.decodeIfPresent(Bool.self, forKey: .own) ?? false
    let all = try c.decodeIfPresent([One?].self, forKey: .effects) ?? []
    effects = (0..<PlayerStrip.long).map { all.indices.contains($0) ? all[$0] : nil }
  }

  mutating func pass(_ n: Int, _ off: Bool) {
    guard effects.indices.contains(n) else { return }
    effects[n]?.off = off
    own = true
  }
  /// Another effect there; nil: none.
  mutating func put(_ sound: String?, at n: Int) {
    guard effects.indices.contains(n) else { return }
    effects[n] = sound.map { One(sound: $0) }
    own = true
  }

  /// What is turned on the effect in one place of a player's is kept by this name (Song.turned).
  static func key(_ track: Int, _ n: Int, _ sound: String) -> String { root(track) + "\(n)" + sound }
  static func root(_ track: Int) -> String { "strip/\(track)/" }

  /// What a strip that was just made has turned on it, by the names it is kept by.
  static func knobs(_ kind: Kind, track: Int) -> [String: [String: Double]] {
    Dictionary(made(kind).enumerated().map { (key(track, $0, $1.sound), $1.knobs) }, uniquingKeysWith: { a, _ in a })
  }

  // MARK: as they are made

  /// The levels are set so that a sound is as loud through its strip as it was without. Measured with the song a new one starts with
  /// and with two others: of each player's own sound, the part that lies where it is the loudest of the four went from 52 to 61,
  /// from 40 to 46 and from 39 to 44 of a hundred.
  static func made(_ kind: Kind) -> [(sound: String, knobs: [String: Double])] {
    switch kind {
    case .low:
      return [eq((65, 2, 0.9), (300, -5, 0.8), (1000, 0, 0.8), (3000, -4, 0.6), (8000, -8, 0.5)), effect("compressor", "Bass on Rails", ["makeup": 7])]
    case .middle:
      return [eq((120, -9, 0.5), (350, -5, 0.7), (1100, 2, 0.8), (2600, 4, 0.8), (9000, 0, 0.7)),
              effect("compressor", "Gentle Glue", ["attack": 12, "release": 160, "threshold": -16, "ratio": 2.2, "makeup": 0.5]),
              effect("chorus", "Subtle Width"), effect("room-reverb", "Small Room", ["mix": 0.12, "low": 250])]
    case .front:
      return [eq((150, -8, 0.5), (400, -3, 0.7), (1500, 1, 0.8), (3000, 3, 0.8), (9000, 1, 0.7)),
              effect("compressor", "Gentle Glue", ["attack": 12, "release": 160, "threshold": -16, "ratio": 2.2, "makeup": 0.5]),
              effect("model-delay", "Room for You", ["mix": 0.14]), effect("room-reverb", "Small Room", ["mix": 0.1, "low": 300])]
    case .wide:
      return [eq((110, -9, 0.5), (400, 2, 0.7), (1300, -2, 0.7), (2600, -4, 0.8), (8000, 5, 0.5)), effect("chorus", "Wide Slow"),
              effect("compressor", "Breathing Pad", ["pump": 0, "makeup": 5]), effect("room-reverb", "Velvet Cave", ["mix": 0.24, "low": 300])]
    case .drums:
      return [effect("compressor", "Drum Punch", ["makeup": 6.5]), eq((62, 3, 0.9), (380, -6, 0.7), (1500, -2, 0.8), (5000, 4, 0.7), (11000, 3, 0.6)),
              effect("room-reverb", "Tight Booth", ["mix": 0.1])]
    }
  }
  private static func effect(_ module: String, _ sound: String, _ knobs: [String: Double] = [:]) -> (sound: String, knobs: [String: Double]) {
    ("/module/atelier.eff." + module + "/" + sound, knobs)
  }
  /// Five bands, each with its middle in Hz, what it adds in dB and how narrow it is.
  private static func eq(_ bands: (Double, Double, Double)...) -> (sound: String, knobs: [String: Double]) {
    var k: [String: Double] = [:]
    for (n, b) in bands.enumerated() { (k["band\(n + 1).freq"], k["band\(n + 1).gain"], k["band\(n + 1).q"]) = (b.0, b.1, b.2) }
    return effect("eq", "Flat", k)
  }
}
