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

/// The knobs every sound has, whoever plays it: the engine's own (app/ag_engine.h AGK_*), each from less over as it was made to more.
/// A synth has its own beside the few of these that work on it.
enum ShapeKnobs {
  struct Row: Equatable {
    /// The engine's number, and the name the song keeps it by: both never change.
    let number: Int, key: String
    let name: String
  }
  private static let all: [(page: String, rows: [Row])] = [
    ("Sound", rows(0, ["bright": "Brightness", "res": "Ring", "drive": "Drive", "sub": "Sub", "air": "Air", "detune": "Detune"], ["bright", "res", "drive", "sub", "air", "detune"])),
    ("Shape", rows(6, ["attack": "Attack", "decay": "Decay", "hold": "Hold", "release": "Release", "vibrato": "Vibrato", "tremolo": "Tremolo"],
                   ["attack", "decay", "hold", "release", "vibrato", "tremolo"])),
    ("Space", rows(12, ["chorus": "Chorus", "echo": "Echo", "room": "Room"], ["chorus", "echo", "room"])),
    ("Hand", rows(15, ["strike": "Strike", "press": "Press", "slide": "Slide", "glide": "Glide", "lift": "Lift"], ["strike", "press", "slide", "glide", "lift"])),
  ]
  private static func rows(_ from: Int, _ names: [String: String], _ order: [String]) -> [Row] {
    order.enumerated().map { i, k in Row(number: from + i, key: "shape." + k, name: names[k] ?? k) }
  }
  static let count = 20
  static func number(_ key: String) -> Int? { all.lazy.flatMap { $0.rows }.first { $0.key == key }?.number }
  static func key(_ number: Int) -> String? { all.lazy.flatMap { $0.rows }.first { $0.number == number }?.key }

  /// Those of them that do something on a sound. `has`: 1 when less of it changes the sound, 2 when more does (GS_SHAPE_HAS).
  /// `made`: what the song gives a sound that nothing was turned on (Song.strike).
  static func pages(turned: [String: Double], made: [String: Double] = [:], has: (Int) -> Int) -> [SoundKnobs.Page] {
    all.compactMap { page in
      let knobs = page.rows.compactMap { r -> SoundKnob? in
        let ways = has(r.number)
        guard ways & 3 != 0 else { return nil }
        let m = held(made[r.key] ?? 0, ways), v = held(turned[r.key] ?? m, ways)
        return SoundKnob(key: r.key, name: r.name, at: travel(v, ways), made: travel(m, ways), says: says(v))
      }
      return knobs.isEmpty ? nil : SoundKnobs.Page(name: page.page, knobs: knobs)
    }
  }

  /// What is kept once one was turned that far along its way: nothing where it stands as the sound was made.
  static func turn(_ key: String, to p: Double, ways: Int, turned: [String: Double], made: [String: Double] = [:]) -> [String: Double] {
    var new = turned
    let v = value(min(max(p, 0), 1), ways)
    new[key] = abs(v - held(made[key] ?? 0, ways)) < 0.005 ? nil : v
    return new
  }

  /// A knob that only adds begins at nothing added; one that only takes away ends at nothing taken.
  private static func travel(_ v: Double, _ ways: Int) -> Double { ways & 3 == 2 ? v : ways & 3 == 1 ? 1 + v : (1 + v) / 2 }
  private static func value(_ p: Double, _ ways: Int) -> Double { ways & 3 == 2 ? p : ways & 3 == 1 ? p - 1 : 2 * p - 1 }
  private static func held(_ v: Double, _ ways: Int) -> Double { min(max(v, ways & 1 != 0 ? -1 : 0), ways & 2 != 0 ? 1 : 0) }
  private static func says(_ v: Double) -> String {
    let n = Int((abs(v) * 100).rounded())
    return n == 0 ? "As made" : v > 0 ? "+\(n)" : "−\(n)"
  }
}
