// ATELIER – the letters and the arrangement on the loops' page: what stands where, and what it says.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// A column of loops is a letter (app/ag_letters.h). Its foot brings it in, or begins it: a new letter is a copy of what plays,
// so that one changes a part instead of starting from silence. Over the rows stands the arrangement, letters in a row. While it
// is being written the feet write: A, A, B, A is four taps.
// Nothing of Apple's here: tested on Linux too (KitTests/ArrangeTests.swift).

import Foundation
import GlowKit

enum Arranging {
  static let strip = 48.0, over = 10.0, chip = 44.0
  /// How much of the page's height the arrangement takes; 0: there is too little for it (a small module of the bench).
  static func room(_ height: Double) -> Double {
    let need = LoopsLayout.foot + LoopsLayout.over + 4 * 56 + 3 * LoopsLayout.gap
    return height - strip - over >= need ? strip + over : 0
  }

  /// What a column's foot is.
  enum Foot: Equatable {
    case letter(plays: Bool, comes: Bool)
    /// A letter with nothing in it, to begin. `copy`: with what plays now.
    case begin(copy: Bool)
  }
  static func foot(_ l: GlowLetters, _ sets: [LoopSet], _ row: Int) -> Foot {
    if Parts.any(sets, in: row) || row == l.now || row == l.next { return .letter(plays: row == l.now, comes: row == l.next) }
    return .begin(copy: l.bars > 0)
  }
  /// The same for a screen reader.
  static func says(_ f: Foot, asked: GlowLetters.Asked) -> (value: String, hint: String) {
    switch f {
    case .letter(plays: _, comes: true): return (asked == .no ? "Next in the arrangement" : asked == .end ? "Comes in at the end of this one" : "Comes in on the next bar", asked == .no ? "Brings its loops in together" : "Calls it off")
    case .letter(plays: true, comes: _): return ("Plays", "")
    case .letter: return ("", "Brings its loops in together")
    case .begin(let copy): return ("Empty", copy ? "Begins it as a copy of what plays" : "Begins it")
    }
  }

  /// A tap on a letter: it comes in on the next bar line. The one that was asked for already is called off, and for that it is
  /// asked for once more just as it was: on the bar, or at the end.
  static func tap(_ l: GlowLetters, _ letter: Int) -> (atEnd: Bool, off: Bool) {
    let off = l.next == letter && l.asked != .no
    return (off && l.asked == .end, off)
  }

  /// The button that plays the arrangement.
  static func play(_ l: GlowLetters) -> (words: String, on: Bool) {
    switch l.song {
    case .off: return ("Play it", false)
    case .on: return ("Playing", true)
    case .paused: return ("Back to it", false)
    }
  }

  /// The place in the arrangement that comes next, while it plays; nil: none does (it stays, or a letter was asked for by hand).
  static func comes(_ l: GlowLetters) -> Int? {
    guard l.song == .on, l.asked == .no, let next = l.next else { return nil }
    let n = l.order.count, from = (l.step ?? -1) + 1
    return (0..<n).map { (from + $0) % n }.first { l.order[$0] == next }
  }

  /// The words under the rows. `parts`: how many columns there are to see.
  static func words(_ l: GlowLetters, any: Bool, parts: Int, writes: Bool) -> String {
    if writes { return any ? "Tap the letters in the order you want." : "Record a loop first." }
    if !any { return "Every loop you record shows its notes here." }
    return parts > 2 ? "Hold a letter or a loop for more." : "Tap + for a new part: a copy to change."
  }
  /// What stands where the arrangement will be.
  static func empty(writes: Bool) -> String { writes ? "Tap the letters below, like A A B A." : "Tap Write to put the letters in a row." }
}
