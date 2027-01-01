// AFTERGLOW for the iPhone – what the sounds page knows of every sound there is: a library may hold thousands, so what they
// are found by is made ready once, when the library changes, and not with every letter that is typed.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/LookTests.swift).

import Foundation

final class SoundIndex<Sound> {
  struct Entry {
    /// Its name on the shelf (SoundShelf).
    let id: String
    let name: String
    /// Its kind, its pack and its tags: words it is found by.
    let about: String
    let sound: Sound
  }

  private var age: Int?
  private var all: [Entry] = []
  private var ready = SoundFinder.Ready([])
  private var byId: [String: Int] = [:]

  /// The sounds as they are at `age`: `make` is called only when that is another age than the last.
  func read(at age: Int, _ make: () -> [Entry]) {
    guard self.age != age else { return }
    self.age = age
    all = make()
    ready = SoundFinder.Ready(all.map { ($0.name, $0.about) })
    byId = Dictionary(all.indices.map { (all[$0].id, $0) }, uniquingKeysWith: { a, _ in a })
  }

  func find(_ typed: String) -> [Entry] { ready.find(typed).map { all[$0] } }
  func of(_ ids: [String]) -> [Entry] { ids.compactMap { byId[$0] }.map { all[$0] } }
}

/// Many sounds on shelves, one for each kind they are of: in the engine's own order of kinds, each shelf by name.
enum SoundKinds {
  static func shelves<Sound>(_ sounds: [Sound], kind: (Sound) -> Int, name: (Sound) -> String) -> [(kind: Int, sounds: [Sound])] {
    Dictionary(grouping: sounds, by: kind).sorted { $0.key < $1.key }.map { (kind: $0.key, sounds: $0.value.sorted { name($0).localizedStandardCompare(name($1)) == .orderedAscending }) }
  }
  /// A pack's own look: as many of its sounds' colours as there is room for, taken evenly from all of them.
  static func colours(_ all: [UInt32], most: Int) -> [UInt32] {
    guard all.count > most, most > 0 else { return all }
    return (0..<most).map { all[$0 * all.count / most] }
  }
}
