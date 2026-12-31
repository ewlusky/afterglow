// ATELIER for the iPad – which effect modules stand where: a chain of four for each player, and one for everything. A song has
// them (SongBody.swift).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/DeskTests.swift). Kit/GlowPlaces.swift puts them on the engine.

import Foundation
import GlowKit

struct EffectChains: Codable, Equatable {
  static let long = 4
  /// The chain of everything comes after the players'.
  static let everything = GlowStage.tracks
  static let places = long * (GlowStage.tracks + 1)
  static func chain(of place: Int) -> Int { place / long }

  struct One: Codable, Equatable {
    /// The module's sound (GlowPackSound.id).
    var sound: String
    /// No other in the song has it: what it is turned to is kept by it, wherever it moves.
    let tag: Int
    /// It is passed by.
    var off: Bool
    /// Its name among the knobs that were turned (SynthKnobs).
    var key: String { "fx/\(tag)/" + sound }
  }

  /// By the place: `long` x the chain, and how far along it.
  private(set) var of: [Int: One] = [:]

  init() {}
  init(from decoder: Decoder) throws {
    let all = try decoder.singleValueContainer().decode([Int: One].self)
    // (what makes no sense is left out; two of one tag would share their knobs)
    var had = Set<Int>()
    for (p, o) in all.sorted(by: { $0.key < $1.key }) where (0..<EffectChains.places).contains(p) && had.insert(o.tag).inserted { of[p] = o }
  }
  func encode(to encoder: Encoder) throws {
    var c = encoder.singleValueContainer()
    try c.encode(of)
  }

  var isEmpty: Bool { of.isEmpty }
  subscript(_ place: Int) -> One? { of[place] }
  func inChain(_ c: Int) -> [One?] { (0..<EffectChains.long).map { of[c * EffectChains.long + $0] } }
  /// The first empty place of a chain.
  func room(in c: Int) -> Int? {
    guard (0...EffectChains.everything).contains(c) else { return nil }
    return (0..<EffectChains.long).map { c * EffectChains.long + $0 }.first { of[$0] == nil }
  }

  /// Into a place, in place of what is there; nil: the place is none.
  mutating func put(_ sound: String, at place: Int) {
    guard (0..<EffectChains.places).contains(place) else { return }
    of[place] = One(sound: sound, tag: (of.values.map { $0.tag }.max() ?? 0) + 1, off: false)
  }
  /// A whole chain at once, in place of what it had. The names the knobs of each are kept by.
  mutating func fill(_ c: Int, with sounds: [String]) -> [String] {
    guard (0...EffectChains.everything).contains(c) else { return [] }
    // (counted from the highest there was: what was turned for one that goes is not another's)
    let last = of.values.map { $0.tag }.max() ?? 0
    for n in 0..<EffectChains.long { of[c * EffectChains.long + n] = n < sounds.count ? One(sound: sounds[n], tag: last + 1 + n, off: false) : nil }
    return inChain(c).compactMap { $0?.key }
  }
  /// Another sound for the one that is there: it stays as it was, on or off.
  mutating func exchange(_ place: Int, for sound: String) { of[place]?.sound = sound }
  mutating func clear(_ place: Int) { of[place] = nil }
  mutating func pass(_ place: Int, _ off: Bool) { of[place]?.off = off }
  /// One place back or on in its chain; what is there comes here.
  mutating func move(_ place: Int, by n: Int) {
    let to = place + n
    guard canMove(place, by: n) else { return }
    (of[place], of[to]) = (of[to], of[place])
  }
  /// What stands in two places changes sides, also from one chain to another: each keeps its knobs.
  mutating func trade(_ a: Int, _ b: Int) {
    guard (0..<EffectChains.places).contains(a), (0..<EffectChains.places).contains(b) else { return }
    (of[a], of[b]) = (of[b], of[a])
  }
  func canMove(_ place: Int, by n: Int) -> Bool {
    let to = place + n
    return of[place] != nil && to >= 0 && to / EffectChains.long == place / EffectChains.long
  }

  private static let name = "desk.chains.v1"
  static func kept(in store: UserDefaults) -> EffectChains? { store.data(forKey: name).flatMap { try? JSONDecoder().decode(EffectChains.self, from: $0) } }
  func keep(in store: UserDefaults) { if let data = try? JSONEncoder().encode(self) { store.set(data, forKey: EffectChains.name) } }
}

/// A chain that is ready to use (modules/chains.json, which tools/modules.py checks and puts into the app).
struct ReadyChain: Decodable, Identifiable, Equatable {
  struct Effect: Decodable, Equatable {
    let module: String
    let sound: String
    /// What differs from that sound, by the rows' keys.
    let knobs: [String: Double]?
    /// The sound's own name (GlowPackSound.id).
    var id: String { "/module/" + module + "/" + sound }
  }
  let id: String
  let name: String
  let about: String
  /// What it was made for: drums, bass, any or everything. It can stand anywhere.
  let `for`: String
  let effects: [Effect]

  static func read(_ data: Data) -> [ReadyChain] {
    struct File: Decodable { let chains: [ReadyChain] }
    return ((try? JSONDecoder().decode(File.self, from: data))?.chains ?? []).filter { (1...EffectChains.long).contains($0.effects.count) }
  }
}
