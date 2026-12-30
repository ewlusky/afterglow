// AFTERGLOW for the iPhone – the one plain line that says what to do now. What is happening comes first and larger; what
// the player just did comes for a moment; else, how this sound is played.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: the words are tested on Linux too (KitTests/LookTests.swift).

import Foundation

extension Ink { static let worn = InkCase.matte }

/// What stands where the pads are.
enum DeskPage { case pads, chords, arp, effects, beat }

enum Guide {
  /// What comes in on the next bar line: a loop of one instrument, or a whole row (`track` nil; `row` nil as well: some of
  /// several rows); or an empty place, to be recorded in. `beats` to go.
  struct Comes: Equatable {
    var track: Int?
    var row: Int?
    var beats = 0
    var lays = false
  }

  /// All the line depends on.
  struct Moment {
    var page = DeskPage.pads
    /// The loops and the mix are looked at.
    var mixer = false
    var transport = Transport()
    var selected = 0
    /// The instruments' sounds, as a screen says them.
    var names = ["", "", "", ""]
    var isKit = false
    /// The key's name.
    var home = "C"
    /// "A minor".
    var key = "C major"
    var chords = false
    /// The chords stand by their steps in the key, not on the circle.
    var inKey = false
    var arp = false
    /// Whose recording begins when the one being made closes (-1: nobody's).
    var next = -1
    var comes: Comes?
    /// Which of its loops each instrument is at, and how many rows of them there are to see.
    var slots = [0, 0, 0, 0]
    var rows = 1
    /// Its sound plays one note at a time, and no arp plays a chord's notes in turn.
    var single = false
    /// An instrument is connected: there is something to hold a chord on, whatever the glass shows.
    var connected = false
    /// Some notes were played since there was a loop, or since the app was opened: enough for a player to like what they hear.
    var played = false
    /// The effect in front: left on, and the one it takes turns with.
    var left = false
    var twin: String?
    /// The player's message (app/ag_play.h SAY_*) while it is new, or one of the app's own.
    var said: (code: Int, arg: Int)?
    var note: String?
  }

  static func bars(_ n: Int) -> String { LoopTalk.bars(n) }

  static func line(_ m: Moment) -> Line {
    if let l = making(m) { return l }
    if let c = m.comes { return coming(c, m) }
    if let note = m.note { return Line(small: note) }
    // (that the loops run or the sound plays is no news on the effects' page: a finger there starts them)
    if let s = m.said, !(m.page == .effects && [16, 21].contains(s.code)), let l = said(s.code, s.arg, m) { return l }
    if m.mixer && !m.transport.phrase { return loops(m) }
    switch m.page {
    case .pads: return rest(m)
    case .chords: return chords(m)
    case .arp: return arp(m)
    case .effects: return effects(m)
    case .beat: return Line(small: m.transport.groove ? "The higher a colour stands, the more that drum plays.\nHold the fill for a break." : "Start the beat, and slide each colour up or down.\nThe pads under them play along.")
    }
  }

  /// The way back that goes with the line, while that tells of a change to the loops. (Undo has no name on this screen: it
  /// stands here too.)
  static func offer(_ m: Moment) -> LineOffer? {
    guard m.transport.recording < 0, m.comes == nil, m.note == nil, let s = m.said else { return nil }
    return LoopTalk.offer(s.code, s.arg, before: m.transport.tempoBefore, undo: m.transport.canUndo, redo: m.transport.canRedo, near: false)
  }

  private static func loops(_ m: Moment) -> Line {
    if m.transport.loops.allSatisfy({ $0.state == .empty }) { return Line(small: "Tap a square and play: it becomes a loop.\nThe dots under it are how loud it is.") }
    if m.transport.memory >= 60 { return Line(small: "The loops have used \(m.transport.memory) % of their room.\nClear one you do not need.") }
    if m.rows > 2 { return Line(small: "Tap a loop to bring it in, hold it to clear it.\nA number brings in its whole row.") }
    return Line(small: "Tap a loop to add a layer or to clear it.\nTap a plus to record another one.")
  }

  private static func coming(_ c: Comes, _ m: Moment) -> Line {
    if c.lays, let t = c.track { return Line(big: "Recording in \(c.beats)", small: "Find your first note on \(m.names[t]).", tone: .strong) }
    guard let row = c.row else { return Line(big: "New loops in \(LoopTalk.beats(c.beats))", small: "They come in together on the bar.", tone: .strong) }
    guard let t = c.track else { return Line(big: "Row \(row + 1) in \(LoopTalk.beats(c.beats))", small: "Its loops come in together on the bar.", tone: .strong) }
    return Line(big: "Loop \(row + 1) in \(LoopTalk.beats(c.beats))", small: "Tap it again and \(m.names[t]) stays as it is.", tone: .strong)
  }

  static func chords(_ m: Moment) -> Line {
    if m.isKit || m.single { return Line(small: "") }   // (the page itself says why there are none)
    return Line(small: (m.inKey ? "Hold a chord of \(m.key), strum the strings.\n" : "Tap a chord to hear it. The big ones fit \(m.key).\n") + (m.chords ? "On the pads one finger plays a whole chord." : "Turn it on, and one pad plays a whole chord."))
  }

  private static func arp(_ m: Moment) -> Line {
    if m.isKit { return Line(small: "") }
    if !m.arp { return Line(small: "Notes play as you hold them.\nTurn it on, and they play in turn.") }
    return Line(small: m.connected ? "Hold a chord. Each ring plays it its own way." : "Hold the rings: a chord goes round. The outer one\nplays as you do, the middle lower, the inner higher.")
  }

  private static func effects(_ m: Moment) -> Line {
    if let twin = m.twin { return Line(big: "White is what it adds.", small: "It takes turns with \(twin): the last one touched is heard.", tone: .teaches) }
    return Line(big: "White is what it adds.", small: m.left ? "It stays on. Move your finger in the square to turn it." : "Move your finger in the square. Let go and it stops.", tone: .teaches)
  }

  /// A loop is being laid.
  private static func making(_ m: Moment) -> Line? {
    let t = m.transport, r = t.recording
    guard r >= 0, r < m.names.count else { return nil }
    let other = r != m.selected ? m.names[r] : nil
    // (Record in front of another instrument hands over: this one closes on its bar line, and that one's begins there)
    let then = m.next >= 0 && m.next < m.names.count ? "Then \(m.names[m.next]) records by itself." : nil
    let ends = other.map { "Tap Record: \($0) loops, then \(m.names[m.selected]) records." }
    switch t.recState {
    case .armed:
      return Line(big: t.count > 0 && t.count < 4 ? "Recording in \(t.count)" : "Get ready", small: "Find your first note. The pads count you in.", tone: .strong)
    case .rec:
      if t.target > 0 {
        let left = max(1, t.target - t.bar + 1)
        return Line(big: left == 1 ? "Recording, last bar" : "Recording, \(left) bars left",
                    small: then ?? "Then \(other ?? "it") loops by itself, \(bars(t.target)) long.", tone: .records)
      }
      return Line(big: "Recording, bar \(max(1, t.bar))", small: ends ?? "Tap Loop it and it goes round.", tone: .records)
    case .dub:
      return Line(big: "Adding layer \(t.loops[r].layers + 1)", small: then ?? ends ?? "Play over the loop. Tap Loop it when it is done.", tone: .records)
    default: return nil
    }
  }

  private static func said(_ code: Int, _ arg: Int, _ m: Moment) -> Line? {
    LoopTalk.said(code, arg, names: m.names, selected: m.selected, slots: m.slots, free: m.transport.loops.contains { $0.state == .empty },
                  more: (next: "Tap another instrument above to add to it.", mix: "All four are playing. Open Loops to mix them."))
  }

  /// Nothing is happening: how this is played.
  private static func rest(_ m: Moment) -> Line {
    if m.transport.phrase { return Line(big: "\(m.names[m.selected]) by itself", small: "Tap Stop, then it is your turn.") }
    if m.played && !m.transport.sustain && m.transport.loops.allSatisfy({ $0.state == .empty }) { return Line(small: LoopTalk.keepIt + "\nOr tap Record and play it again.") }
    if m.isKit { return Line(small: "Tap the pads. Harder is louder.\nLay a beat first, then play over it.") }
    let home = "The pads with a bright edge are \(m.home), your home note."
    if m.transport.sustain { return Line(small: "Notes stay when you let go.\nTap Hold again to release them.") }
    if m.arp { return Line(small: (m.chords ? "Hold a pad: its chord plays in turn." : "Hold some pads: they play in turn.") + "\n" + home) }
    if m.chords && m.single { return Line(small: "This sound plays one note at a time.\nWith the arp on it plays a chord in turn.") }
    if m.chords { return Line(small: "One finger plays a whole chord.\n" + home) }
    return Line(small: "Press a pad, then lean into it.\n" + home)
  }

  /// What a tab says of its instrument. `bar`: the bar of its loop it is in, from 1.
  static func state(_ loop: Snap.Loop, running: Bool, bar: Int, muted: Bool, loading: Bool) -> String {
    loading ? "Loading" : LoopTalk.state(loop.state.face, bars: loop.bars, bar: bar, running: running, muted: muted)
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
