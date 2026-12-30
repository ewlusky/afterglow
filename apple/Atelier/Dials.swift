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
  /// What a player's effect works on, when its sound is an effect module's: 0 everything, 1 ... 4 that player. (Nil: everything,
  /// for each of them, as in a song from before there was this.)
  private var aims: [Int]?
  func aim(_ t: Int) -> Int { aims.flatMap { $0.indices.contains(t) ? $0[t] : nil } ?? 0 }
  mutating func aim(_ t: Int, at what: Int) {
    var all = (0..<GlowStage.tracks).map { aim($0) }
    guard all.indices.contains(t) else { return }
    all[t] = (0...GlowStage.tracks).contains(what) ? what : 0
    aims = all.allSatisfy { $0 == 0 } ? nil : all
  }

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
    for t in 0..<GlowStage.tracks { aim(t, at: number(GS_FX_AIM, t)) }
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
    for t in 0..<GlowStage.tracks { set(GS_FX_AIM, t, aim(t), old?.aim(t), Float(aim(t))) }
  }

  /// A song's onto the engine, all of them; as the engine then has them.
  static func wear(_ song: Dials, _ engine: GlowEngine) -> Dials {
    var d = song
    for i in d.slots.indices where d.slots[i].stays { d.slots.leave(i, on: true) { Effects.shares($0, $1, engine) } }
    d.put(on: engine)
    return Dials(reading: engine)
  }

  /// A launch: what a new song has (an engine as it starts, with the four effects and their knobs as they come), and what is
  /// on the engine from now on, which is what was kept, if anything was.
  static func begin(_ engine: GlowEngine, _ store: UserDefaults) -> (new: Dials, now: Dials) {
    for (i, kind) in Effects.first.enumerated() { engine.set(GS_FX_KIND, i, Float(kind)) }
    let new = Dials(reading: engine)
    return (new, kept(in: store).map { wear($0, engine) } ?? new)
  }

  /// In place of what makes no sense: nothing turned, and the four effects.
  static var plain: Dials {
    var d = Dials()
    d.slots = Effects.first.map { Card(kind: $0) }
    return d
  }

  var sane: Bool { tracks.count == GlowStage.tracks && slots.count == Dials.cards && tracks.allSatisfy { $0.knobs.count == 3 } }

  // MARK: kept between launches

  private static let name = "desk.dials.v1"

  /// What was kept; nil: nothing was, or it is not sane.
  static func kept(in store: UserDefaults) -> Dials? {
    guard let data = store.data(forKey: name), let d = try? JSONDecoder().decode(Dials.self, from: data) else { return nil }
    return d.sane ? d : nil
  }

  func keep(in store: UserDefaults) {
    if let data = try? JSONEncoder().encode(self) { store.set(data, forKey: Dials.name) }
  }
}
