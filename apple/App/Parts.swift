// AFTERGLOW for the iPhone – the loops of every instrument as rows: a column is an instrument, a row is a part of the
// song. What a place in it is, what a finger on it does, and how much of the page the rows get.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: tested on Linux too (KitTests/LookTests.swift).

import Foundation

enum Parts {
  /// Loops an instrument has room for (the engine's AGL_SLOTS).
  static let most = 12

  /// A place in the rows.
  enum Place: Equatable {
    /// The one its instrument is at: with a loop it goes round, else Record lays one here.
    case at
    /// Another loop of its, waiting to be brought in.
    case waits
    /// It comes in on the next bar line; `lays`: there is no loop in it, and one is recorded there.
    case comes(lays: Bool)
    /// No loop; `first`: where its next one goes.
    case free(first: Bool)
  }

  static func filled(_ s: Snap, _ t: Int, _ row: Int) -> Bool { s.slotBars[t][row] > 0 }

  static func place(_ s: Snap, _ t: Int, _ row: Int) -> Place {
    if s.queued[t] == row, row != s.slot[t] { return .comes(lays: !filled(s, t, row)) }
    if s.slot[t] == row { return .at }
    if filled(s, t, row) { return .waits }
    // (an instrument that is at an empty place is recorded there: no other place asks for it)
    return .free(first: filled(s, t, s.slot[t]) && !(0..<row).contains { !filled(s, t, $0) })
  }

  /// The rows there are to see: those with a loop, or with an instrument in them, and one more to go on in.
  static func rows(_ s: Snap) -> Int {
    var last = -1
    for t in s.slot.indices { for r in 0..<most where filled(s, t, r) || s.queued[t] == r || (s.slot[t] == r && r > 0) { last = max(last, r) } }
    return min(most, last + 2)
  }

  static func any(_ s: Snap, in row: Int) -> Bool { s.slot.indices.contains { filled(s, $0, row) } }

  /// Every loop of the row is in: its number is lit.
  static func plays(_ s: Snap, _ row: Int) -> Bool {
    any(s, in: row) && s.slot.indices.allSatisfy { !filled(s, $0, row) || s.slot[$0] == row }
  }

  /// How much of the bar before the next line is over, 0 ... 1; nil: nothing comes in there.
  static func near(_ s: Snap) -> Double? { s.toSwitch >= 0 ? min(1, max(0, 1 - s.toSwitch / 4)) : nil }

  /// The beats to go, as a player counts them: 4 3 2 1.
  static func beats(_ s: Snap) -> Int { s.toSwitch >= 0 ? min(4, max(1, Int(s.toSwitch.rounded(.up)))) : 0 }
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
