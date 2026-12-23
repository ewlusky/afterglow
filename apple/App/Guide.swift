// AFTERGLOW for the iPhone – the one plain line that says what to do now. What is happening comes first and larger; what
// the player just did comes for a moment; else, how this sound is played.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: the words are tested on Linux too (KitTests/LookTests.swift).

import Foundation

struct Line: Equatable {
  enum Tone { case plain, strong, records }
  /// What is happening, large; nil: nothing is, and only the quiet words show.
  var big: String?
  var small: String
  var tone = Tone.plain
}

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

  static func bars(_ n: Int) -> String { n == 1 ? "1 bar" : "\(n) bars" }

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
    let t = arg & 3, n = arg >> 4, name = m.names[t]
    func strong(_ big: String, _ small: String) -> Line { Line(big: big, small: small, tone: .strong) }
    func plain(_ big: String, _ small: String) -> Line { Line(big: big, small: small) }
    switch code {
    case 6:
      if t != m.selected { return strong("\(name)’s loop is done", "Press Record again to record \(m.names[m.selected]).") }
      let free = m.transport.loops.contains { $0.state == .empty }
      return strong("That’s a loop", free ? "Tap another instrument above to add to it." : "All four are playing. Open Loops to mix them.")
    case 8: return strong("Layer added", "Undo takes it off again.")
    case 9: return n > 0 ? plain("Took the last layer off.", "\(name) keeps \(n == 1 ? "one layer" : "\(n) layers").") : plain("Took the loop off.", "Tap Record to lay a new one.")
    case 10: return plain("Nothing to undo yet.", "It takes back the last layer of \(name).")
    case 11: return plain("Not recording.", "Tap Record when you are ready.")
    case 12: return plain("\(name)’s loop is gone.", "Tap Record to lay a new one.")
    case 13: return plain("All loops are gone.", "Tap Record to lay the first one.")
    case 14: return plain("The loops are full.", "Clear one to make room.")
    case 15: return plain("Eight layers is the most.", "Undo takes the last one off.")
    case 16: return plain("Your loops are running.", "Play along, or tap Record to add one.")
    case 17: return plain("Stopped. Your loops are kept.", "Tap Play to hear them again.")
    case 18: return plain("\(name) has no loop yet.", "Tap Record to lay one.")
    case 19: return plain("Nothing was played.", "So there is no loop. Tap Record to try again.")
    case 21: return arg != 0 ? plain("\(m.names[m.selected]) by itself", "Tap Stop, then it is your turn.") : nil
    case 22: return plain("No loops yet.", "Tap Record to lay one.")
    default: return nil
    }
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
    if loading { return "Loading" }
    switch loop.state {
    case .armed: return "Get ready"
    case .rec: return "Recording"
    case .dub: return "Adding"
    case .empty: return muted ? "Muted" : "No loop"
    case .play:
      if muted { return "Muted" }
      if !running { return "Stopped" }
      return loop.bars <= 1 ? "1 bar" : "Bar \(min(loop.bars, max(1, bar))) of \(loop.bars)"
    }
  }

  /// The chord a finger plays with Smart Chords: its root and what kind the scale makes of it.
  static func chord(_ note: Int, name: String, inScale: (Int) -> Bool) -> String {
    let above = (1...24).filter { inScale(note + $0) }
    guard above.count >= 4 else { return name }
    let third = above[1], fifth = above[3]
    return name + (third == 3 ? (fifth == 6 ? "°" : "m") : third == 4 && fifth == 8 ? "+" : "")
  }
}
