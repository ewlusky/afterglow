// AFTERGLOW for the iPhone – the sounds by what they are: thirteen shelves for the built-in ones, the synths' and the picked ones of
// a person's own packs. What is picked is a list beside the zips in the app's folder, roster.csv: it is the person's own, and
// nothing of it is ever in the app or its repository.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/LookTests.swift).

import Foundation

/// What a sound is, in the order the shelves stand in. The names are the list's own words.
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

/// One line of the list: a sound that was picked, and where it is.
struct Pick: Equatable {
  /// The zip's file name, the sound's id in it as the reader gives it, and its name there.
  let zip: String, id: String, name: String
  let shelf: Shelf
  /// Which engine plays it: "Equator2", "Samples".
  let engine: String
  let tags: [String]
}

struct Roster: Equatable {
  /// The list's file name.
  static let file = "roster.csv"
  private(set) var picks: [Pick] = []
  /// How many lines could not be used: no zip, no sound, or a kind nobody knows.
  private(set) var left = 0

  init() {}
  /// From the file's text: a line of names first, then a sound a line, in any order of columns. Columns it does not know are passed over.
  init(_ text: String) {
    var rows = Roster.rows(text)
    guard !rows.isEmpty else { return }
    let names = rows.removeFirst().map { $0.trimmingCharacters(in: .whitespaces).lowercased() }
    for row in rows where row.contains(where: { !$0.isEmpty }) {
      func of(_ column: String) -> String {
        guard let i = names.firstIndex(of: column), row.indices.contains(i) else { return "" }
        return row[i].trimmingCharacters(in: .whitespaces)
      }
      guard !of("zip").isEmpty, !(of("id") + of("name")).isEmpty, let shelf = Shelf(said: of("category")) else {
        left += 1
        continue
      }
      picks.append(Pick(zip: of("zip"), id: of("id"), name: of("name"), shelf: shelf, engine: of("engine"),
                        tags: of("tags").split(separator: ";").map { $0.trimmingCharacters(in: .whitespaces) }.filter { !$0.isEmpty }))
    }
  }

  /// A text of parts with commas between them, as spreadsheets write it: a part in quotes may have commas, quotes (two for one)
  /// and ends of lines in it.
  static func rows(_ text: String) -> [[String]] {
    var all: [[String]] = [], row: [String] = [], part = "", quoted = false
    var rest = Substring(text.hasPrefix("\u{FEFF}") ? String(text.dropFirst()) : text)
    while let c = rest.popFirst() {
      if quoted {
        if c != "\"" { part.append(c) } else if rest.first == "\"" { part.append(c); rest.removeFirst() } else { quoted = false }
      } else if c == "\"" { quoted = true } else if c == "," {
        row.append(part)
        part = ""
      } else if c.isNewline {
        row.append(part)
        all.append(row)
        (row, part) = ([], "")
      } else { part.append(c) }
    }
    if !part.isEmpty || !row.isEmpty { all.append(row + [part]) }
    return all
  }

  /// The picks with the sounds they mean, and those whose sound is not here, each zip once with how many wait for it. `by` are
  /// the sounds there are: each with its zip's file name, its id in that zip and its name.
  func meet<Sound>(_ by: [(zip: String, id: String, name: String, sound: Sound)]) -> (here: [(pick: Pick, sound: Sound)], waiting: [(zip: String, sounds: Int)]) {
    func key(_ zip: String, _ s: String) -> String { zip.lowercased() + "\u{1F}" + s.lowercased() }
    let ids = Dictionary(by.map { (key($0.zip, $0.id), $0.sound) }, uniquingKeysWith: { a, _ in a })
    let names = Dictionary(by.map { (key($0.zip, $0.name), $0.sound) }, uniquingKeysWith: { a, _ in a })
    var here: [(pick: Pick, sound: Sound)] = [], missing: [String: Int] = [:]
    for p in picks {
      if let s = ids[key(p.zip, p.id)] ?? names[key(p.zip, p.name)] { here.append((p, s)) } else { missing[p.zip, default: 0] += 1 }
    }
    return (here, missing.sorted { $0.key < $1.key }.map { (zip: $0.key, sounds: $0.value) })
  }
}
