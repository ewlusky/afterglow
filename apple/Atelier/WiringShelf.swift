// ATELIER for the iPad – what the wiring page has of the app's modules, with nothing of a screen in it: the list at the
// left of the table, and what a word of the song is on the table (its name, what it gives, where it usually stands).
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/WiringShelfTests.swift).

import Foundation
import GlowKit

enum WiringShelf {
  /// A module in the list.
  struct Entry: Equatable {
    /// "atelier.eff.chorus"
    let id: String
    let name: String
    /// What stands on the table when it is dropped there: its first sound.
    let def: Wiring.Def
    var isEffect: Bool { def.kind == .effect }
  }

  /// The id of a module's sound, as the library has it (Kit/GlowLibrary.swift, `GlowPackSound.ofModule`).
  static func word(_ of: GlowInstrument, sound n: Int) -> String? { of.sounds.indices.contains(n) ? "/module/" + of.id + "/" + of.sounds[n].name : nil }

  /// One of a module's sounds as a thing of the table, by the word the song has for it (an effect's is its key in its
  /// chain). A sound is called as the sound is: that is what a player's name on the stage says. An effect is called as
  /// its module is: its sounds are settings of it.
  static func def(_ of: GlowInstrument, sound n: Int, word: String) -> Wiring.Def? {
    guard of.sounds.indices.contains(n) else { return nil }
    return Wiring.Def(kind: of.isEffect ? .effect : .sound, type: word, name: of.isEffect ? of.name : of.sounds[n].name,
                      gives: of.gives.map { $0.name }, family: of.isEffect ? of.sounds[n].family : nil)
  }

  /// The list at the left of the table: what plays first, then the effects in the order a row usually has them (what
  /// works on the playing first, what makes room last), each kind by its name.
  static func list(_ modules: [GlowInstrument]) -> [Entry] {
    func usual(_ e: Entry) -> Int { e.isEffect ? 1 + (e.def.family.flatMap { Wiring.stands.firstIndex(of: $0) } ?? Wiring.stands.count) : 0 }
    let all: [Entry] = modules.compactMap { m in
      guard let word = word(m, sound: 0), let def = def(m, sound: 0, word: word) else { return nil }
      return Entry(id: m.id, name: m.name, def: def)
    }
    return all.sorted { a, b in (usual(a), a.name.lowercased(), a.name, a.id) < (usual(b), b.name.lowercased(), b.name, b.id) }
  }

  /// What a word of the song is on the table (`Wiring.init(song:seats:says:)`): one of the engine's own sounds by its
  /// number (`own` has its name), a module's sound or effect (`module` has it by its id), or a sound of a pack. What
  /// is not found (a module that was taken off this iPad) still has a name: the last of its id.
  static func says(_ word: String, own: (Int) -> String?, module: (String) -> GlowInstrument?) -> Wiring.Def {
    // (an effect's word is its key in its chain, "fx/<tag>/<its sound's id>": Chains.swift)
    let e = Wiring.effect(of: word), isEffect = word.hasPrefix("fx/")
    if let s = Wiring.sound(of: word), s.pack.isEmpty {
      return Wiring.Def(kind: .sound, type: word, name: own(s.sound) ?? "Sound \(s.sound + 1)")
    }
    let last = String(e.sound.split(separator: "/").last ?? "")
    if let id = Wiring.module(of: word), let m = module(id) {
      // (an effect in a chain and a sound on a player are told apart by the word, not by the module: the song decides)
      if let n = m.sounds.firstIndex(where: { $0.name == last }) {
        return Wiring.Def(kind: isEffect ? .effect : .sound, type: word, name: isEffect ? m.name : m.sounds[n].name, gives: m.gives.map { $0.name }, family: isEffect ? m.sounds[n].family : nil)
      }
      // (a sound the module no longer has: the module's name is truer than a sound's that is gone)
      return Wiring.Def(kind: isEffect ? .effect : .sound, type: word, name: isEffect ? m.name : last.isEmpty ? m.name : last, gives: m.gives.map { $0.name }, family: isEffect ? m.sounds.first?.family : nil)
    }
    return Wiring.Def(kind: isEffect ? .effect : .sound, type: word, name: last.isEmpty ? (isEffect ? "Effect" : "Sound") : last)
  }
}
