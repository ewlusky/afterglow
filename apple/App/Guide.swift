// AFTERGLOW for the iPhone – the one plain line that says what to do now. What is happening comes first and larger; what
// the player just did comes for a moment; else, how this sound is played.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: the words are tested on Linux too (KitTests/LookTests.swift).

import Foundation

enum Guide {
  /// All the line depends on.
  struct Moment {
    var transport = Transport()
    var selected = 0
    /// The instruments' sounds, as a screen says them.
    var names = ["", "", "", ""]
    var isKit = false
    /// The key's name.
    var home = "C"
    var chords = false
    var arp = false
    /// The player's message (app/ag_play.h SAY_*) while it is new, or one of the app's own.
    var said: (code: Int, arg: Int)?
    var note: String?
  }

  static func bars(_ n: Int) -> String { LoopTalk.bars(n) }

  static func line(_ m: Moment) -> Line {
    if let l = making(m) { return l }
    if let note = m.note { return Line(small: note) }
    if let s = m.said, let l = said(s.code, s.arg, m) { return l }
    return rest(m)
  }

  /// A loop is being laid.
  private static func making(_ m: Moment) -> Line? {
    let t = m.transport, r = t.recording
    guard r >= 0, r < m.names.count else { return nil }
    let other = r != m.selected ? m.names[r] : nil
    switch t.recState {
    case .armed:
      return Line(big: t.count > 0 && t.count < 4 ? "Recording in \(t.count)" : "Get ready", small: "Find your first note. The pads count you in.", tone: .strong)
    case .rec:
      if t.target > 0 {
        let left = max(1, t.target - t.bar + 1)
        return Line(big: left == 1 ? "Recording, last bar" : "Recording, \(left) bars left",
                    small: "Then \(other ?? "it") loops by itself, \(bars(t.target)) long.", tone: .records)
      }
      return Line(big: "Recording, bar \(max(1, t.bar))", small: "Tap Loop it and \(other ?? "it") goes round.", tone: .records)
    case .dub:
      return Line(big: "Adding layer \(t.loops[r].layers + 1)", small: "Play over \(other ?? "the loop"). Tap Loop it when it is done.", tone: .records)
    default: return nil
    }
  }

  private static func said(_ code: Int, _ arg: Int, _ m: Moment) -> Line? {
    LoopTalk.said(code, arg, names: m.names, selected: m.selected, free: m.transport.loops.contains { $0.state == .empty },
                  more: (next: "Tap another instrument above to add to it.", mix: "All four are playing. Open Loops to mix them."))
  }

  /// Nothing is happening: how this is played.
  private static func rest(_ m: Moment) -> Line {
    if m.transport.phrase { return Line(big: "\(m.names[m.selected]) by itself", small: "Tap Stop, then it is your turn.") }
    if m.isKit { return Line(small: "Tap the pads. Harder is louder.\nLay a beat first, then play over it.") }
    let home = "The big dots are \(m.home), your home note."
    if m.transport.sustain { return Line(small: "Notes stay when you let go.\nTap Hold again to release them.") }
    if m.arp { return Line(small: (m.chords ? "Hold a pad: its chord plays in turn." : "Hold some pads: they play in turn.") + "\n" + home) }
    if m.chords { return Line(small: "One finger plays a whole chord.\n" + home) }
    return Line(small: "Press a pad, then lean into it.\n" + home)
  }

  /// What a tab says of its instrument. `bar`: the bar of its loop it is in, from 1.
  static func state(_ loop: Snap.Loop, running: Bool, bar: Int, muted: Bool, loading: Bool) -> String {
    loading ? "Loading" : LoopTalk.state(loop.state.face, bars: loop.bars, bar: bar, running: running, muted: muted)
  }

  /// The chord a finger plays with Smart Chords: its root and what kind the scale makes of it.
  static func chord(_ note: Int, name: String, inScale: (Int) -> Bool) -> String {
    let above = (1...24).filter { inScale(note + $0) }
    guard above.count >= 4 else { return name }
    let third = above[1], fifth = above[3]
    return name + (third == 3 ? (fifth == 6 ? "°" : "m") : third == 4 && fifth == 8 ? "+" : "")
  }
}

extension LoopState {
  /// The same for the loops' faces (Look/FaceLife.swift).
  var face: FaceLife.Loop.State {
    switch self {
    case .empty: return .empty
    case .armed: return .armed
    case .rec: return .rec
    case .play: return .play
    case .dub: return .dub
    }
  }
}
