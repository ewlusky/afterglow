// ATELIER for the iPad – the rack on the Modules page, without its look: where each player, each place for an effect and the whole
// stand in a room of any size, what a finger that carries a module may do where it is, and how modules stand on their shelves.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/DeskTests.swift). RackView.swift draws it.

import Foundation
import GlowKit

/// Each player has a row, and its sound runs along it from the left through four places; at the right the four climb to the top and
/// go down through the places of everything.
struct RackPlan: Equatable {
  struct Box: Equatable {
    let x: Double, y: Double, w: Double, h: Double
    var midX: Double { x + w / 2 }
    var midY: Double { y + h / 2 }
    var right: Double { x + w }
    var foot: Double { y + h }
  }
  static let least = 262.0
  static let edge = 12.0
  let width: Double, height: Double
  let players: [Box]
  /// By the number a place has in EffectChains.
  let places: [Box]
  let all: Box

  init(width: Double, height: Double) {
    self.width = width
    self.height = height
    let e = RackPlan.edge, inside = width - 2 * e, gap = 7.0, tall = (height - 2 * e - 3 * 2) / Double(GlowStage.tracks)
    let player = min(210, max(96, inside * 0.2)), whole = min(150, max(70, inside * 0.145)), climb = 50.0
    let step = (inside - player - whole - climb - 8) / Double(EffectChains.long), left = e + player + 8
    let rows = (0..<GlowStage.tracks).map { e + Double($0) * (tall + 2) }
    players = rows.map { Box(x: e, y: $0, w: player, h: tall) }
    let ax = width - e - whole
    self.all = Box(x: ax, y: e, w: whole, h: 48)
    let low = (height - 2 * e - 48) / Double(EffectChains.long)
    var all: [Box] = []
    for y in rows { for n in 0..<EffectChains.long { all.append(Box(x: left + Double(n) * step, y: y, w: step - gap, h: tall)) } }
    for n in 0..<EffectChains.long { all.append(Box(x: ax, y: e + 48 + Double(n) * low + 2, w: whole, h: low - 2)) }
    places = all
  }

  /// How high a player's strand lies: over the names.
  func line(_ t: Int) -> Double { players[t].y + players[t].h * 0.44 }
  /// Where the strands begin, and where they turn to climb.
  var start: Double { players[0].right - 9 }
  var turn: Double { places[EffectChains.long - 1].right + 14 }
}

/// What a finger carries: a module off its shelf, or an effect out of its place.
enum RackLoad: Equatable {
  case module(String), place(Int)

  private static let mark = "atelier-rack:"
  /// As a dragged thing's words. Words from elsewhere are no load.
  var words: String {
    switch self {
    case .module(let id): return RackLoad.mark + "m:" + id
    case .place(let p): return RackLoad.mark + "p:\(p)"
    }
  }
  init?(words: String) {
    guard words.hasPrefix(RackLoad.mark) else { return nil }
    let s = words.dropFirst(RackLoad.mark.count)
    if s.hasPrefix("m:") {
      self = .module(String(s.dropFirst(2)))
    } else if s.hasPrefix("p:"), let p = Int(s.dropFirst(2)), (0..<EffectChains.places).contains(p) {
      self = .place(p)
    } else { return nil }
  }
}

extension HubItem {
  /// What its effects do to a strand, in their order. (Nothing, for what makes the sound.)
  func turns(_ named: (String) -> HubItem?) -> [Strand.Turn] {
    if let c = chain { return c.effects.map { e in named(e.module).map { Strand.Turn(name: $0.name, about: $0.about) } ?? .bend } }
    return shelf == .effects ? [Strand.Turn(name: name, about: about)] : []
  }
  /// It can go into a place for an effect; it can be a player's.
  var fitsPlace: Bool { shelf == .effects || shelf == .chains }
  var fitsPlayer: Bool { !fitsPlace && !sounds.isEmpty }
}

/// One board of the shelves: what stands on it, and the names of the parts that begin there.
struct HubBoard: Identifiable, Equatable {
  struct Part: Equatable { let shelf: HubShelf, at: Int, long: Int }
  let id: Int
  let items: [HubItem]
  let parts: [Part]

  static func boards(_ all: [HubItem], across n: Int) -> [HubBoard] {
    let n = max(1, n)
    return stride(from: 0, to: all.count, by: n).map { from in
      let row = Array(all[from..<min(all.count, from + n)])
      var parts: [Part] = []
      for (i, m) in row.enumerated() where i == 0 || row[i - 1].shelf != m.shelf { parts.append(Part(shelf: m.shelf, at: i, long: row[i...].prefix { $0.shelf == m.shelf }.count)) }
      return HubBoard(id: from, items: row, parts: parts)
    }
  }
}
