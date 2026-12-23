// AFTERGLOW for the iPhone – what the song does not keep: each instrument's chords and arp beyond on and off, and the four
// effects. The engine holds them; this is how they are read, set and kept.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/LookTests.swift).

import Foundation
import GlowKit

struct Extras: Equatable, Codable {
  static let tracks = 4, cards = 4

  var tracks = [PlayerDials](repeating: PlayerDials(), count: Extras.tracks)
  var cards = [EffectDial](repeating: EffectDial(), count: Extras.cards)

  init() {}

  init(reading engine: GlowEngine) {
    tracks = tracks.indices.map { PlayerDials(reading: engine, track: $0) }
    cards = cards.indices.map { EffectDial(reading: engine, card: $0) }
  }

  func put(on engine: GlowEngine, over old: Extras? = nil) {
    for (t, n) in tracks.enumerated() { n.put(on: engine, track: t, over: old?.tracks[t]) }
    for (i, n) in cards.enumerated() { n.put(on: engine, card: i, over: old?.cards[i]) }
  }

  /// A launch: what was kept goes back onto the engine, but for what the song has put there already (the knobs, and
  /// whether chords and arp are on). With nothing kept, the four effects a new song comes with.
  static func begin(_ engine: GlowEngine, _ store: UserDefaults) -> Extras {
    let now = Extras(reading: engine)
    if var was = kept(in: store) {
      for t in was.tracks.indices { was.tracks[t].song(from: now.tracks[t]) }
      for i in was.cards.indices where was.cards[i].stays { was.cards.leave(i, on: true) { Effects.shares($0, $1, engine) } }
      was.put(on: engine, over: now)
    } else {
      for (i, kind) in Effects.first.enumerated() { EffectDial(kind: kind).put(on: engine, card: i) }
    }
    return Extras(reading: engine)
  }

  // MARK: kept between launches

  private static let name = "afterglow.extras.v1"

  /// What was kept; nil: nothing was, or it is not sane.
  static func kept(in store: UserDefaults) -> Extras? {
    guard let data = store.data(forKey: name), let e = try? JSONDecoder().decode(Extras.self, from: data) else { return nil }
    guard e.tracks.count == tracks, e.cards.count == cards, e.tracks.allSatisfy({ $0.knobs.count == 3 }) else { return nil }
    return e
  }

  func keep(in store: UserDefaults) {
    if let data = try? JSONEncoder().encode(self) { store.set(data, forKey: Extras.name) }
  }
}

extension PlayerDials {
  /// What the song keeps of an instrument (App/Song.swift), taken from another.
  mutating func song(from o: PlayerDials) {
    knobs = o.knobs
    chords = o.chords
    arp = o.arp
  }
}
