// The look of both apps – an instrument's loops beside each other's: every instrument has twelve and plays one of them at a
// time; the same number of all of them is a part of the song. What a place among them is, when one comes in, and the loops
// that wait as they were heard.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: tested on Linux too (KitTests/LookTests.swift).

import Foundation

/// The loops of one instrument, as its engine tells them.
struct LoopSet: Equatable {
  /// Each one's bars; 0: none there.
  var bars = [Int](repeating: 0, count: Parts.most)
  /// The one it is at.
  var at = 0
  /// The one that comes in next; nil: none.
  var queued: Int?
  /// It is being recorded: what is to come in waits until that is done, not only for the bar line.
  var lays = false

  func filled(_ row: Int) -> Bool { row >= 0 && row < bars.count && bars[row] > 0 }
}

enum Parts {
  /// Loops an instrument has room for (the engine's AGL_SLOTS).
  static let most = 12

  /// A place among them.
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

  static func place(_ s: [LoopSet], _ t: Int, _ row: Int) -> Place {
    guard t >= 0, t < s.count else { return .free(first: false) }
    let one = s[t]
    if one.queued == row, row != one.at { return .comes(lays: !one.filled(row)) }
    if one.at == row { return .at }
    if one.filled(row) { return .waits }
    // (an instrument that is at an empty place is recorded there: no other place asks for it)
    return .free(first: one.filled(one.at) && !(0..<row).contains { !one.filled($0) })
  }

  /// The parts there are to see: those with a loop, or with an instrument in them, and one more to go on in.
  static func rows(_ s: [LoopSet]) -> Int {
    var last = -1
    for one in s { for r in 0..<most where one.filled(r) || one.queued == r || (one.at == r && r > 0) { last = max(last, r) } }
    return min(most, last + 2)
  }

  static func any(_ s: [LoopSet], in row: Int) -> Bool { s.contains { $0.filled(row) } }

  /// Every loop of the part is in: its number is lit.
  static func plays(_ s: [LoopSet], _ row: Int) -> Bool { any(s, in: row) && s.allSatisfy { !$0.filled(row) || $0.at == row } }

  /// The instruments that change to another loop on the next bar line. (Not one that is being recorded: that is done first.)
  static func turning(_ s: [LoopSet]) -> [Int] { s.indices.filter { s[$0].queued != nil && !s[$0].lays } }

  /// How much of the bar before the next line is over, 0 ... 1; nil: nothing comes in there. `toGo`: the engine's beats to it.
  static func near(_ s: [LoopSet], toGo: Double?) -> Double? {
    guard let b = toGo, b >= 0, !turning(s).isEmpty else { return nil }
    return min(1, max(0, 1 - b / 4))
  }

  /// The beats to go, as a player counts them: 4 3 2 1; 0: nothing comes in.
  static func beats(_ s: [LoopSet], toGo: Double?) -> Int {
    guard let b = toGo, b >= 0, !turning(s).isEmpty else { return 0 }
    return min(4, max(1, Int(b.rounded(.up))))
  }
}

/// The loops that wait, as they were heard, and the empty place where a finger asked for a new one.
struct LoopShelf {
  /// Each instrument's loops but the one it is at (that one's notes are its face's: FaceLife.ear); nil: nobody heard it yet.
  private(set) var drawn: [[[LoopEar.Step]?]]
  /// The one each instrument is at.
  private(set) var at: [Int]
  private var asked: (track: Int, row: Int, seen: Bool)?

  init(tracks: Int = 4) {
    drawn = [[[LoopEar.Step]?]](repeating: [[LoopEar.Step]?](repeating: nil, count: Parts.most), count: tracks)
    at = [Int](repeating: 0, count: tracks)
  }

  /// The instrument a new loop was asked for at an empty place, until it is recorded there; nil: none.
  var lays: Int? { asked?.track }

  /// A new loop is to be recorded there, as soon as its instrument is there.
  mutating func lay(_ t: Int, _ row: Int) { asked = (t, row, false) }
  /// It is not. `t`: only if it was for that one.
  mutating func drop(_ t: Int? = nil) { if t == nil || asked?.track == t { asked = nil } }

  /// With every picture of the engine: a face changes to the loop its instrument is at now. -> the instrument whose empty
  /// place is there: Record is pressed for it now.
  mutating func follow(_ s: [LoopSet], faces: inout [FaceLife]) -> Int? {
    guard s.count == at.count, faces.count == at.count else { return nil }
    for t in s.indices {
      for r in 0..<Parts.most where !s[t].filled(r) && r != s[t].at { drawn[t][r] = nil }
      guard s[t].at != at[t] else { continue }
      drawn[t][at[t]] = faces[t].change(to: drawn[t][s[t].at])
      at[t] = s[t].at
      drawn[t][at[t]] = nil
    }
    guard let a = asked else { return nil }
    if s[a.track].at == a.row, s[a.track].queued == nil {
      asked = nil
      return s[a.track].filled(a.row) || s[a.track].lays ? nil : a.track
    }
    if s[a.track].queued == a.row {
      asked?.seen = true
    } else if a.seen {
      asked = nil                                    // (called off, here or elsewhere)
    }
    return nil
  }
}
