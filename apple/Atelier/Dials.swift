// ATELIER for the iPad – every setting the stage itself does not keep: each player's knobs, chords and arp, the four
// effects (Look/PlayerDials.swift), and what is one for the whole mix. The engine holds them; this is how they are read,
// set and kept.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/DeskTests.swift).

import Foundation
import GlowKit
import GlowCore

struct Dials: Equatable, Codable {
  static let cards = 4

  typealias Track = PlayerDials
  typealias Card = EffectDial

  var tracks = [Track](repeating: Track(), count: GlowStage.tracks)
  var slots = [Card](repeating: Card(), count: Dials.cards)
  var key = 0
  var scale = 1
  var volume = 0.8
  var tone = 0.5
  var space = 0.5
  var tempo = 100.0
  var click = 0

  init() {}

  /// As the engine has them.
  init(reading engine: GlowEngine) {
    func number<W: BinaryInteger>(_ what: W, _ a: Int = 0) -> Int { Int(engine.get(what, a)) }
    func real<W: BinaryInteger>(_ what: W, _ a: Int = 0) -> Double { Double(engine.get(what, a)) }
    tracks = tracks.indices.map { PlayerDials(reading: engine, track: $0) }
    slots = slots.indices.map { EffectDial(reading: engine, card: $0) }
    key = number(GS_KEY)
    scale = number(GS_SCALE)
    volume = real(GS_VOLUME)
    tone = real(GS_TONE)
    space = real(GS_SPACE)
    tempo = real(GS_TEMPO)
    click = number(GS_CLICK)
  }

  /// Onto the engine: all of it, or only what is not as it was.
  func put(on engine: GlowEngine, over old: Dials? = nil) {
    func set<W: BinaryInteger, V: Equatable>(_ what: W, _ a: Int, _ v: V, _ was: V?, _ told: Float) { if v != was { engine.set(what, a, told) } }
    for (t, n) in tracks.prefix(GlowStage.tracks).enumerated() { n.put(on: engine, track: t, over: old?.tracks[t]) }
    for (i, n) in slots.prefix(Dials.cards).enumerated() { n.put(on: engine, card: i, over: old?.slots[i]) }
    set(GS_KEY, 0, key, old?.key, Float(key))
    set(GS_SCALE, 0, scale, old?.scale, Float(scale))
    set(GS_VOLUME, 0, volume, old?.volume, Float(volume))
    set(GS_TONE, 0, tone, old?.tone, Float(tone))
    set(GS_SPACE, 0, space, old?.space, Float(space))
    set(GS_TEMPO, 0, tempo, old?.tempo, Float(tempo))
    set(GS_CLICK, 0, click, old?.click, Float(click))
  }

  // MARK: kept between launches

  private static let name = "desk.dials.v1"

  /// What was kept; nil: nothing was, or it is not sane.
  static func kept(in store: UserDefaults) -> Dials? {
    guard let data = store.data(forKey: name), let d = try? JSONDecoder().decode(Dials.self, from: data) else { return nil }
    guard d.tracks.count == GlowStage.tracks, d.slots.count == cards, d.tracks.allSatisfy({ $0.knobs.count == 3 }) else { return nil }
    return d
  }

  func keep(in store: UserDefaults) {
    if let data = try? JSONEncoder().encode(self) { store.set(data, forKey: Dials.name) }
  }
}
