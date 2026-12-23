// The look of both apps – the one plain line that says what to do now, and the player's own messages in plain words.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: the words are tested on Linux too (KitTests/LookTests.swift).

import Foundation

struct Line: Equatable {
  /// `teaches`: the first line is no larger than the second one, only whiter.
  enum Tone { case plain, strong, records, teaches }
  /// What is happening, large; nil: nothing is, and only the quiet words show.
  var big: String?
  var small: String
  var tone = Tone.plain
}

enum LoopTalk {
  static func bars(_ n: Int) -> String { n == 1 ? "1 bar" : "\(n) bars" }
  static func beats(_ n: Int) -> String { n == 1 ? "1 beat" : "\(n) beats" }

  /// What an instrument's loop does, under its name. `bar`: the bar it is in, from 1.
  static func state(_ loop: FaceLife.Loop.State, bars: Int, bar: Int, running: Bool, muted: Bool) -> String {
    switch loop {
    case .armed: return "Get ready"
    case .rec: return "Recording"
    case .dub: return "Adding"
    case .empty: return muted ? "Muted" : "No loop"
    case .play:
      if muted { return "Muted" }
      if !running { return "Stopped" }
      return bars <= 1 ? "1 bar" : "Bar \(min(bars, max(1, bar))) of \(bars)"
    }
  }

  /// One of an instrument's twelve loops, for a screen reader: what it does, and what a tap does. `now`: what the one its
  /// instrument is at does.
  static func place(_ p: Parts.Place, bars n: Int, now: String) -> String {
    switch p {
    case .at: return now
    case .waits: return "Waits, " + bars(n)
    case .comes(let lays): return lays ? "Records on the next bar" : "Comes in on the next bar"
    case .free: return "No loop"
    }
  }
  static func hint(_ p: Parts.Place, bars n: Int) -> String {
    switch p {
    case .at: return n > 0 ? "" : "Records a loop"
    case .waits: return "Brings it in on the next bar"
    case .comes: return "Calls it off"
    case .free: return "Records a loop here from the next bar on"
    }
  }

  /// The player's message (app/ag_play.h SAY_*) in words. `names`: the instruments; `selected`: the one Record is for;
  /// `slots`: which of its loops each one is at; `free`: some of them have no loop yet; `more`: how another one is picked, and where the loops are mixed.
  static func said(_ code: Int, _ arg: Int, names: [String], selected: Int, slots: [Int] = [], free: Bool, more: (next: String, mix: String)) -> Line? {
    let t = min(max(0, arg & 3), names.count - 1), n = arg >> 4, name = names[t]
    func strong(_ big: String, _ small: String) -> Line { Line(big: big, small: small, tone: .strong) }
    func plain(_ big: String, _ small: String) -> Line { Line(big: big, small: small) }
    switch code {
    case 6:
      if t != selected { return strong("\(name)’s loop is done", "Tap Record to record \(names[selected]).") }
      return strong("That’s a loop", free ? more.next : more.mix)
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
    case 19: return plain("Nothing was played.", "So there is no loop. Play something, then try again.")
    case 21: return arg != 0 ? plain("\(names[selected]) by itself", "Tap Stop, then it is your turn.") : nil
    case 22: return plain("No loops yet.", "Tap Record to lay one.")
    case 23:
      let slot = arg >> 4 & 15
      // (where the instrument had no loop it plays on at once; else it waits beside the one that plays)
      return strong("Kept: \(bars(arg >> 8))", t < slots.count && slots[t] != slot ? "It waits in Loops as \(name)’s loop \(slot + 1)." : "\(name) goes round. Undo lets it go again.")
    case 24: return plain("\(name) has twelve loops, and that is all.", "Clear one to keep another.")
    default: return nil
    }
  }
}
