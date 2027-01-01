// AFTERGLOW for the iPhone – every knob a sound has, as a page shows it: its name, where it stands, where it was made to stand,
// and its value in words. What a person turned is kept by the sound's id and the knob's own name.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/LookTests.swift).

import Foundation
import GlowKit

struct SoundKnob: Equatable {
  /// Never changes: the song keeps what was turned by it.
  let key: String
  let name: String
  /// How far along its way it stands, and how far it did when the sound was made, 0 ... 1.
  let at: Double, made: Double
  let says: String
  var moved: Bool { abs(at - made) > 0.0005 }
}

enum SoundKnobs {
  struct Page: Equatable {
    let name: String
    let knobs: [SoundKnob]
  }

  /// The pages of a synth's sound, as its maker sorted its knobs. Every knob is on one of them.
  static func pages(_ i: GlowInstrument, sound n: Int, turned: [String: Double]) -> [Page] {
    guard i.sounds.indices.contains(n) else { return [] }
    return i.pages.map { p in
      Page(name: p.name, knobs: p.controls.flatMap { $0.rows }.map { r in
        let row = i.rows[r], made = row.held(i.sounds[n].knobs[r]), v = row.held(turned[row.key] ?? made)
        return SoundKnob(key: row.key, name: row.name, at: row.travel(v), made: row.travel(made), says: row.says(v))
      })
    }
  }

  /// What is kept once that knob was turned that far: nothing for one that stands where it was made to.
  static func turn(_ key: String, to p: Double, _ i: GlowInstrument, sound n: Int, turned: [String: Double]) -> [String: Double] {
    guard i.sounds.indices.contains(n), let r = i.rows.firstIndex(where: { $0.key == key }) else { return turned }
    let row = i.rows[r], v = row.value(at: p), made = row.held(i.sounds[n].knobs[r])
    var all = turned
    all[key] = abs(row.travel(v) - row.travel(made)) < 0.0005 ? nil : v
    return all
  }
}
