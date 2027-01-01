// AFTERGLOW for the iPhone – how many bars a loop gets, chosen before it is recorded: which lengths there are, and which
// of them go with the loops there are already.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/LookTests.swift).

import Foundation

enum LoopLength {
  /// 0: as long as it is played, closed by "Loop it" on the nearest bar.
  static let all = [0, 1, 2, 4, 8, 16]

  /// A loop of so many bars goes round together with a first loop of `first` bars (0: there is none). The engine's own rule
  /// (app/ag_loops.h lp_fits): it has to go a whole number of times into eight times the first loop, or into twice, four or
  /// eight times that, as long as the first would be no longer than eight bars.
  static func fits(_ bars: Int, first: Int) -> Bool {
    if bars == 0 || first <= 0 { return true }
    var m = first
    while m <= 8 {
      if 8 * m % bars == 0 { return true }
      m *= 2
    }
    return false
  }

  /// Whether it can be chosen now. `laid`: the bar that is being recorded, from 1 (0: nothing is): what has gone by is no choice.
  static func open(_ bars: Int, first: Int, laid: Int) -> Bool { fits(bars, first: first) && (bars == 0 || bars >= laid) }

  static func word(_ bars: Int) -> String { bars == 0 ? "Auto" : "\(bars)" }
  static func says(_ bars: Int) -> String { bars == 0 ? "Loop length, as long as you play" : "Loop length, \(bars) bar\(bars == 1 ? "" : "s")" }

  /// What the bars under the choices show: so many of them, how far the one it is in has come (0 ... 1), and which that is.
  struct Meter: Equatable {
    var bars = 0
    var at = -1
    var part = 0.0
    var records = false
  }

  /// `loop`: of the instrument in front; `lays`: it is the one being recorded. `asked`: the length chosen.
  static func meter(_ loop: Snap.Loop, _ s: Snap, lays: Bool, asked: Int) -> Meter {
    let beat = Double(max(1, min(4, s.beat)) - 1) / 4
    if lays, loop.state == .rec {
      let bar = max(1, s.bar)
      return Meter(bars: max(bar, s.target > 0 ? s.target : bar), at: bar - 1, part: beat + 0.25, records: true)
    }
    if loop.bars > 0 {
      let p = loop.pos * Double(loop.bars), at = min(loop.bars - 1, Int(p))
      return Meter(bars: loop.bars, at: s.running ? at : -1, part: p - Double(at), records: loop.state == .dub)
    }
    return Meter(bars: asked)
  }
}
