// AFTERGLOW for the iPhone – the loops of every instrument as rows: a column is an instrument, a row is a part of the
// song (Look/LoopParts.swift). How much of the page the rows get.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: tested on Linux too (KitTests/LookTests.swift).

import Foundation

extension Snap {
  /// Every instrument's loops, for what both apps know about them (Look/LoopParts.swift).
  var sets: [LoopSet] {
    slot.indices.map { LoopSet(bars: slotBars[$0], at: slot[$0], queued: queued[$0] >= 0 ? queued[$0] : nil, lays: recording == $0) }
  }
}

extension Parts {
  static func place(_ s: Snap, _ t: Int, _ row: Int) -> Place { place(s.sets, t, row) }
  static func rows(_ s: Snap) -> Int { rows(s.sets) }
  static func any(_ s: Snap, in row: Int) -> Bool { any(s.sets, in: row) }
  static func plays(_ s: Snap, _ row: Int) -> Bool { plays(s.sets, row) }
  static func near(_ s: Snap) -> Double? { near(s.sets, toGo: s.toSwitch) }
  static func beats(_ s: Snap) -> Int { beats(s.sets, toGo: s.toSwitch) }
}

/// The loops' page: the rows, and under them how loud each instrument is. The more rows, the lower they are; the faders
/// keep a hand's reach, and then the rows are pushed up and down.
struct PartsLayout: Equatable {
  static let gap = 8.0, last = 52.0, line = 66.0, clear = 44.0, mute = 44.0
  let tile: Double
  let high: Double
  /// The room of the rows on the page, and of all of them with what is under them.
  let shown: Double
  let whole: Double
  /// A fader's.
  let fader: Double

  /// `width`: between the margins.
  init(width: Double, height: Double, rows: Int, clears: Bool) {
    let gap = PartsLayout.gap, n = Double(max(1, rows))
    tile = min(120, (width - PartsLayout.last - 4 * gap) / 4)
    high = rows <= 1 ? tile : max(46, (tile * 0.72).rounded())
    whole = n * (high + gap) - gap + (clears ? gap + PartsLayout.clear : 0)
    let free = height - PartsLayout.line - gap - 2 * 12 - gap - PartsLayout.mute, least = min(150, max(96, free * 0.36))
    var room = min(whole, free - least)
    if room < whole {
      // (a row cut in its middle says that there is more)
      let k = ((room - high * 0.35) / (high + gap)).rounded(.down)
      room = max(high, min(room, k * (high + gap) + high * 0.55))
    }
    shown = room
    fader = min(288, free - room)
  }

  func y(_ row: Int) -> Double { Double(row) * (high + PartsLayout.gap) }
  func x(_ t: Int) -> Double { Double(t) * (tile + PartsLayout.gap) }
}
