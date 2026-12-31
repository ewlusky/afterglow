// ATELIER for the iPad – what the Modules page lists: every module there is, whatever it is made of, in one kind of entry. The
// synths, drum machines and effects that are built in, the app's own sounds, a person's packs, and the bench's tools.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/DeskTests.swift). HubPage.swift draws it.

import Foundation

/// The parts of the list, in their order.
enum HubShelf: String, CaseIterable {
  case synths, drums, effects, chains, house, packs, tools

  var title: String {
    switch self {
    case .synths: return "Synths"
    case .drums: return "Drum machines"
    case .effects: return "Effects"
    case .chains: return "Ready-made chains"
    case .house: return "Atelier’s own sounds"
    case .packs: return "Your packs"
    case .tools: return "Bench tools"
    }
  }
}

/// One module: something a player can have, or a tool for the bench.
struct HubItem: Identifiable, Equatable {
  struct Sound: Identifiable, Equatable {
    /// Its name on the shelf of loved sounds (SoundShelf).
    let id: String
    let name: String
    /// Words it is found by: its kind and its tags.
    let words: String
    /// The engine's number for one of the app's own; nil: `id` says which it is.
    var number: Int?
  }
  let id: String
  let shelf: HubShelf
  let name: String
  let about: String
  var sounds: [Sound] = []
  /// What the bench calls it.
  var tool: BenchModule?
  /// Up to four effects at once, for a chain.
  var chain: ReadyChain?

  /// The sound that is put on when nobody picked one: the first that is loved, else the first there is.
  func first(loved: [String]) -> Sound? {
    let has = Set(loved)
    return sounds.first { has.contains($0.id) } ?? sounds.first
  }
  /// The sounds to show while something is searched for: the ones that fit, or all when it was the module that fitted.
  func sounds(for typed: String) -> [Sound] {
    let fit = SoundFinder.find(typed, in: sounds.map { ($0.name, $0.words) })
    return fit.isEmpty ? sounds : fit.map { sounds[$0] }
  }

  static func chains(_ all: [ReadyChain]) -> [HubItem] { all.map { HubItem(id: "chain/" + $0.id, shelf: .chains, name: $0.name, about: $0.about, chain: $0) } }
  static func tools(_ all: [BenchModule]) -> [HubItem] {
    all.map { HubItem(id: "tool/" + $0.rawValue, shelf: .tools, name: $0.title, about: $0.says.prefix(1).uppercased() + $0.says.dropFirst() + ".", tool: $0) }
  }
}

/// All of them, and what a person asked to see.
struct HubList {
  let items: [HubItem]
  /// Which module each sound is of. (Thousands of sounds: looked up while things are drawn, so it is made once.)
  private let homes: [String: Int]

  init(items: [HubItem] = []) {
    self.items = items
    homes = Dictionary(items.enumerated().flatMap { i, m in m.sounds.map { ($0.id, i) } }, uniquingKeysWith: { a, _ in a })
  }

  /// The shelves that have something on them.
  var shelves: [HubShelf] { HubShelf.allCases.filter { s in items.contains { $0.shelf == s } } }
  func item(_ id: String?) -> HubItem? { items.first { $0.id == id } }
  /// The module a sound is of.
  func item(with sound: String) -> HubItem? { homes[sound].map { items[$0] } }
  /// Which of the four players have a sound of it. (`now`: each player's sound by its name on the shelf; `other`: its other one)
  func players(with item: HubItem, _ now: [String], _ other: [String?] = []) -> [Int] {
    now.indices.filter { t in self.item(with: now[t])?.id == item.id || t < other.count && other[t].flatMap(self.item(with:))?.id == item.id }
  }
  /// And whose chains of effects have one: a player's, or everything's (the last).
  func chains(with item: HubItem, _ all: EffectChains) -> [Int] {
    (0...EffectChains.everything).filter { c in all.inChain(c).contains { $0.map { self.item(with: SoundShelf.mine($0.sound))?.id == item.id } ?? false } }
  }

  /// Those on a shelf (nil: on all), with a loved sound if that was asked for, that fit what was typed: first the ones whose
  /// own name or description fits, then the ones with a sound that does.
  func shown(on shelf: HubShelf? = nil, loved: [String]? = nil, typed: String = "") -> [HubItem] {
    let has = loved.map { Set($0) }
    let from = items.filter { i in (shelf == nil || i.shelf == shelf) && (has.map { l in i.sounds.contains { l.contains($0.id) } } ?? true) }
    guard !typed.trimmingCharacters(in: .whitespaces).isEmpty else { return HubShelf.allCases.flatMap { s in from.filter { $0.shelf == s } } }
    let named = SoundFinder.find(typed, in: from.map { ($0.name, $0.about + " " + $0.shelf.title) }), had = Set(named)
    return named.map { from[$0] } + from.indices.filter { i in !had.contains(i) && !SoundFinder.find(typed, in: from[i].sounds.map { ($0.name, $0.words) }).isEmpty }.map { from[$0] }
  }
}
