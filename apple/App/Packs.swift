// AFTERGLOW for the iPhone – the sounds by what they are, on thirteen shelves, and a person's packs as their page shows them: each
// with what it says of itself (Kit/GlowPackFile.swift), on, off, or on its way.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/LookTests.swift).

import Foundation
import GlowKit

/// What a sound is, in the order the shelves stand in. The names are the lists' own words.
enum Shelf: String, CaseIterable {
  case bass = "Bass", leads = "Leads", pads = "Pads", keys = "Keys", plucks = "Plucks", strings = "Strings", brass = "Brass", winds = "Winds",
       voices = "Voices", mallets = "Mallets", world = "World", textures = "Textures", drums = "Drums"

  init?(said: String) {
    let plain = said.trimmingCharacters(in: .whitespaces).lowercased()
    guard let one = Shelf.allCases.first(where: { $0.rawValue.lowercased() == plain || $0.rawValue.lowercased() == plain + "s" }) else { return nil }
    self = one
  }
  /// The engine's kinds (GLOW_CAT_*: keys, pluck, bass, lead, pad, fx, drums).
  init(category: Int) {
    let all: [Shelf] = [.keys, .plucks, .bass, .leads, .pads, .textures, .drums]
    self = all.indices.contains(category) ? all[category] : .textures
  }
  /// A built-in sound by the engine's name for it: a few are more than their kind says.
  static func own(_ name: String, category: Int) -> Shelf {
    ["STRINGS": .strings, "BRASS SWELL": .brass, "WHISTLE": .winds, "VOX": .voices, "CHOIR": .voices, "MUSIC BOX": .mallets, "KALIMBA": .mallets, "JAWARI": .world][name] ?? Shelf(category: category)
  }
  /// A synth's sound: what each synth is for says it better than the kind of its sounds.
  static func synth(_ id: String, category: Int) -> Shelf {
    switch id.split(separator: ".").last {
    case "bellows": return .winds
    case "larynx": return .voices
    case "knell", "tine": return .mallets
    default: return Shelf(category: category)
    }
  }
}

enum PackState: Equatable {
  case off, loading, on
  /// It is off, but the song plays a sound of it.
  case lent
  /// Why it does not go on, in words.
  case cannot(String)
}

/// A sound of a pack, as the pack tells of it: there also while the pack is off.
struct PackLine: Identifiable, Equatable {
  /// The sound's id, as a song keeps it.
  let id: String
  let name: String, engine: String
  let shelf: Shelf
  let tags: [String]
  /// How one note of it goes, for its picture (GlowPackFile.Sound).
  let shape: [[UInt8]]?
}

/// A pack of recordings that another one plays.
struct PackNeed: Identifiable, Equatable {
  let id: String
  let name: String
  let bytes: Int
  /// It is in the folder.
  let here: Bool
}

struct PackCard: Identifiable, Equatable {
  /// The pack's id; a plain zip's file name.
  let id: String
  let name: String, line: String
  /// Two, 0xRRGGBB.
  let colours: [UInt32]
  let version: Int
  let sounds: [PackLine]
  let file: String
  let bytes: Int
  let needs: [PackNeed]
  let state: PackState
  /// Who of the four plays a sound of it now.
  let players: [Int]
  /// Where its picture comes from (GlowLibrary.Card.picture); nil: it has none.
  let picture: String?
  /// A zip without a pack file: always on.
  let plain: Bool
}

/// The packs there are, put together from what the library found, what is turned on and what the song plays.
struct PackRack {
  struct Here {
    let pack: GlowPackFile, file: String, bytes: Int, isOpen: Bool, why: String?, picture: String?, colours: [UInt32]
  }
  struct Plain {
    let file: String, bytes: Int, sounds: [PackLine]
  }
  var here: [Here] = [], plain: [Plain] = []
  /// The ids of the packs that are on, and of those that are being read or put away now.
  var on = Set<String>(), moving = Set<String>()
  /// The sound of each player that is from a pack: its id, or the one it waits for.
  var players: [String?] = []

  /// Every pack but those of recordings, by name.
  var cards: [PackCard] {
    let byId = Dictionary(here.map { ($0.pack.id, $0) }, uniquingKeysWith: { a, _ in a })
    let own = here.filter { !$0.pack.isSamples }.map { h -> PackCard in
      let p = h.pack, who = players.indices.filter { players[$0].flatMap { GlowPackFile.pack(of: $0) } == p.id }
      let state: PackState = moving.contains(p.id) ? .loading : h.why.map { PackState.cannot($0) } ?? (on.contains(p.id) ? (h.isOpen ? .on : .loading) : who.isEmpty ? .off : .lent)
      return PackCard(id: p.id, name: p.name, line: p.line, colours: h.colours, version: p.version, sounds: p.sounds.map(PackRack.line), file: h.file, bytes: h.bytes,
                      needs: p.needs.map { n in PackNeed(id: n, name: byId[n]?.pack.name ?? n, bytes: byId[n]?.bytes ?? 0, here: byId[n] != nil) },
                      state: state, players: who, picture: h.picture, plain: false)
    }
    let zips = plain.map { z in
      PackCard(id: z.file, name: z.file.lowercased().hasSuffix(".zip") ? String(z.file.dropLast(4)) : z.file, line: "", colours: PackRack.grey, version: 1, sounds: z.sounds, file: z.file, bytes: z.bytes,
               needs: [], state: .on, players: players.indices.filter { players[$0]?.hasPrefix(z.file + "/") ?? false }, picture: nil, plain: true)
    }
    return (own + zips).sorted { $0.name.localizedStandardCompare($1.name) == .orderedAscending }
  }
  /// What is said while zips are being added: which, and the how manieth. (`before` are in already.)
  static func says(adding file: String, _ before: Int, of all: Int) -> String {
    let name = file.lowercased().hasSuffix(".zip") ? String(file.dropLast(4)) : file
    return all < 2 ? "Adding \(name)" : "Adding \(before + 1) of \(all): \(name)"
  }

  private static let grey: [UInt32] = [0xF2E8D5, 0x8A7F70]

  static func line(_ s: GlowPackFile.Sound) -> PackLine {
    PackLine(id: GlowPackFile.shelf + s.id, name: s.name, engine: s.engine, shelf: Shelf(said: s.category) ?? .textures, tags: s.tags, shape: s.shape)
  }

  /// What is known of a sound by the pack file it is in, on or off.
  func line(of id: String) -> PackLine? {
    let base = String(id.prefix { $0 != "\u{1F}" })
    return here.lazy.filter { $0.pack.id == GlowPackFile.pack(of: base) }.flatMap { $0.pack.sounds }.first { GlowPackFile.shelf + $0.id == base }.map(PackRack.line)
  }
  /// The pack a sound is from, by the name a person knows it by: a plain zip's file where there is no such pack.
  func name(of id: String) -> String {
    guard let p = GlowPackFile.pack(of: id) else { return String(id.split(separator: "/").first ?? "") }
    return here.first { $0.pack.id == p }?.pack.name ?? p
  }
}
