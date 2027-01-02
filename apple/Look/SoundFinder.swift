// The look of both apps – finding a sound among thousands: by its name, among the ones a person loves, or among those it
// stayed with last; and the scales in groups, so that nineteen of them can be read.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/DeskTests.swift).

import Foundation

enum SoundFinder {
  /// As many as are shown: whoever sees more types another letter.
  static let most = 120

  private static func plain(_ s: String) -> String { s.folding(options: [.caseInsensitive, .diacriticInsensitive], locale: nil) }

  /// Which of the names fit what was typed, the best first: every word of it is somewhere in the name or in what is said of the
  /// sound (its pack, its kind). First the names that begin with it, then those that have it, then the rest.
  static func find(_ typed: String, in all: [(name: String, about: String)]) -> [Int] { Ready(all).find(typed) }

  /// The names and what is said of them, made ready to be looked through many times.
  struct Ready {
    private let all: [(name: String, about: String)]
    init(_ all: [(name: String, about: String)]) { self.all = all.map { (plain($0.name), plain($0.about)) } }
    func find(_ typed: String) -> [Int] { SoundFinder.look(typed, in: all) }
  }

  private static func look(_ typed: String, in all: [(name: String, about: String)]) -> [Int] {
    let words = plain(typed).split(whereSeparator: { $0.isWhitespace }).map(String.init)
    guard !words.isEmpty else { return [] }
    let whole = words.joined(separator: " ")
    var ranks: [[Int]] = [[], [], []]
    for (i, s) in all.enumerated() {
      let name = s.name
      if name.hasPrefix(whole) { ranks[0].append(i) } else if words.allSatisfy({ name.contains($0) }) { ranks[1].append(i) } else {
        if words.allSatisfy({ name.contains($0) || s.about.contains($0) }) { ranks[2].append(i) }
      }
    }
    return Array(ranks.joined().prefix(most))
  }
}

/// The sounds a person loves and those it stayed with last, the newest first. A sound is kept by a name that is the same from
/// one version of the app to the next.
struct SoundShelf: Equatable, Codable {
  static let remembers = 24
  private(set) var loved: [String] = []
  private(set) var recent: [String] = []

  static func own(_ engineName: String) -> String { "own/" + engineName }
  static func mine(_ id: String) -> String { "mine/" + id }
  /// The sound's own id again.
  static func id(_ mine: String) -> String { mine.hasPrefix("mine/") ? String(mine.dropFirst(5)) : mine }

  mutating func love(_ s: String) { if let i = loved.firstIndex(of: s) { loved.remove(at: i) } else { loved.insert(s, at: 0) } }
  mutating func stayed(with s: String) { recent = Array(([s] + recent.filter { $0 != s }).prefix(SoundShelf.remembers)) }

  private static let name = "sounds.shelf.v1"
  static func kept(in store: UserDefaults) -> SoundShelf? { store.data(forKey: name).flatMap { try? JSONDecoder().decode(SoundShelf.self, from: $0) } }
  func keep(in store: UserDefaults) { if let data = try? JSONEncoder().encode(self) { store.set(data, forKey: SoundShelf.name) } }
}

/// The scales of the engine's menu in three groups, each in the menu's own order.
enum ScaleGroups {
  private static let common: Set = ["MAJOR", "MINOR", "DORIAN", "PHRYGIAN", "LYDIAN", "MIXOLYD", "LOCRIAN", "HARM MIN"]
  private static let few: Set = ["PENTA MAJ", "PENTA MIN", "PENTA NEUT", "BLUES", "JAPANESE", "RYUKYU"]

  static func of(_ menu: [Int], name: (Int) -> String) -> [(title: String, scales: [Int])] {
    let first = menu.filter { common.contains(name($0)) }, second = menu.filter { few.contains(name($0)) }
    let rest = menu.filter { !first.contains($0) && !second.contains($0) }
    return [("Common", first), ("Five or six notes", second), ("Further afield", rest)].filter { !$0.scales.isEmpty }
  }
}
