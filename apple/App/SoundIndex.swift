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
