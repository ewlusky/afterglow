// ATELIER for the iPad – what makes a song but for its loops (Look/SongShelf.swift keeps it): the four players with their
// sounds and the mixer, every setting of the desk, the shapes of the chords, and the wiring table as the hands left it. Who
// sits where is the table's, and how a pad is laid out goes with its sound: no song has them.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/DeskTests.swift).

import Foundation
import GlowKit

/// The knobs of modules' sounds that a person turned: by the sound's id, then by the row's key. What is not here is as the
/// sound came. (By the sound, not the player: two players with the same sound play the same copy of it.)
struct SynthKnobs: Codable, Equatable {
  private(set) var of: [String: [String: Double]] = [:]

  /// `v` nil: as it came.
  mutating func set(_ sound: String, _ key: String, _ v: Double?) {
    of[sound, default: [:]][key] = v
    if of[sound]?.isEmpty ?? false { of[sound] = nil }
  }
  mutating func reset(_ sound: String) { of[sound] = nil }

  private static let name = "desk.turned.v1"
  static func kept(in store: UserDefaults) -> SynthKnobs? { store.data(forKey: name).flatMap { try? JSONDecoder().decode(SynthKnobs.self, from: $0) } }
  func keep(in store: UserDefaults) { if let data = try? JSONEncoder().encode(self) { store.set(data, forKey: SynthKnobs.name) } }
}

struct SongBody: Codable, Equatable {
  var stage: GlowStage.Kept
  var dials: Dials
  var book: ChordBook
  /// (nothing, in a song from before there was this)
  var turned = SynthKnobs()
  /// The arrangement, and what each letter of the loops has of its own. (Nothing, in a song from before there was this.)
  var jams: JamBook?
  var chains = EffectChains()
  var cables = Cables()
  /// The pads that have Steer behind their notes, by their seats (-1: those that sit nowhere); the others have the chord pad.
  var steers: [Int] = []
  /// The wiring table as the hands left it: what waits on it, and where things lie (WiringSong.swift). (None, in a song
  /// whose table nobody saw.)
  var wiring: Wiring.Kept? = nil

  init(stage: GlowStage.Kept, dials: Dials, book: ChordBook, turned: SynthKnobs = SynthKnobs(), jams: JamBook? = nil, chains: EffectChains = EffectChains(), cables: Cables = Cables(), steers: [Int] = [], wiring: Wiring.Kept? = nil) {
    self.steers = steers
    self.wiring = wiring
    (self.stage, self.dials, self.book, self.turned, self.jams, self.chains, self.cables) = (stage, dials, book, turned, jams, chains, cables)
  }

  init(from decoder: Decoder) throws {
    let c = try decoder.container(keyedBy: CodingKeys.self)
    stage = try c.decode(GlowStage.Kept.self, forKey: .stage)
    // (the loops and the sounds are the song: with dials that make no sense it still opens, with plain ones)
    let d = try? c.decode(Dials.self, forKey: .dials), b = try? c.decode(ChordBook.self, forKey: .book)
    dials = d.flatMap { $0.sane ? $0 : nil } ?? .plain
    book = b.flatMap { $0.tracks.count == ChordBook.count ? $0 : nil } ?? ChordBook()
    turned = (try? c.decode(SynthKnobs.self, forKey: .turned)) ?? SynthKnobs()
    jams = try? c.decode(JamBook.self, forKey: .jams)
    chains = (try? c.decode(EffectChains.self, forKey: .chains)) ?? EffectChains()
    cables = (try? c.decode(Cables.self, forKey: .cables)) ?? Cables()
    steers = ((try? c.decode([Int].self, forKey: .steers)) ?? []).filter { $0 >= -1 && $0 < GlowStage.tracks }
    // (a table that makes no sense is none: the song opens with the table it says itself)
    wiring = try? c.decode(Wiring.Kept.self, forKey: .wiring)
  }

  func encode(to encoder: Encoder) throws {
    var c = encoder.container(keyedBy: CodingKeys.self)
    try c.encode(stage, forKey: .stage)
    try c.encode(dials, forKey: .dials)
    try c.encode(book, forKey: .book)
    try c.encode(turned, forKey: .turned)
    try c.encodeIfPresent(jams, forKey: .jams)
    try c.encode(chains, forKey: .chains)
    try c.encode(cables, forKey: .cables)
    // (a song without Steer is what it was before there was any)
    if !steers.isEmpty { try c.encode(steers, forKey: .steers) }
    try c.encodeIfPresent(wiring, forKey: .wiring)
  }

  private enum CodingKeys: String, CodingKey { case stage, dials, book, turned, jams, chains, cables, steers, wiring }
}
